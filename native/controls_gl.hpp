// Desktop OpenGL and standalone GLES renderer. Upload the simulation once and share it across both eyes.
#pragma once
#include "controls_scene.hpp"
#include "dungeon_art.hpp"
#include "looking_glass_glsl.hpp"
#include "gouraud_normals.hpp"
#include "organic_wrap.hpp"
#include "organic_sheen.hpp"
#include "membrane_light.hpp"
#include "tissue_paint.hpp"
#include "dungeon_lightmap.hpp"
#include "material_response.hpp"
#include "math.hpp"
#ifdef __ANDROID__
#include <GLES3/gl3.h>
#include "quest_atlas.hpp"
#else
#include <GL/gl.h>
#include <GL/glext.h>
#include <png.h>
#endif
#include "mipmap_gl.hpp"
#include "relic_tga.hpp"
#include "relic_weapons.hpp"
#include <filesystem>
#include <map>
#include <stdexcept>
#include <vector>

namespace vesper::vr {
enum class OrganicShading { Gouraud, Wrap, Sheen, Reference, Damp, Membrane, Paint };

class ControlsGL {
    GLuint program{}, vao{}, buffer{};
    // Slots match ControlsScene::batches. A zero texture selects flat vertex colour.
    std::array<GLuint,std::tuple_size_v<SceneBatches>> textures{};
    std::array<GLsizei,std::tuple_size_v<SceneBatches>> count{};
    struct RelicDraw { GLuint texture; GLint first; GLsizei count; bool isPlayer=false; };
    std::map<std::string,GLuint> relicTextures;
    std::vector<RelicDraw> relicDraws;
    float worldDesaturate=0.f;
    GLint desaturateLocation{-1};
    GLuint stoneVao{},stoneBuffer{},stoneTexture{},stoneEmission{};
    std::array<GLuint,3> finishMaps{}; // Ward and armour share the first map. Skin and sack have their own.
    GLuint pistolDetail{},pistolFinish{};
    GLuint normalsBuffer{},stoneNormals{},stoneUvs{},stoneLightmap{};
    GouraudNormals normals;
    GLuint glassProgram{},glyphAtlas{};
    bool menuOpen=false;
    GLint hideInscriptions{};
    GLint glassVp{},glassEye{},glassPlane{},glassNormal{};
    std::optional<LookingGlass> mirror;

    DungeonLightmapBaker baker;
    GLsizei stoneCount=0;
    std::vector<GateVista> vistas;
    static constexpr int maxVistas=4; // entry, exit, branch, crossroad
    iron::Vec3 skinCondition{};
    GLint skinConditionLocation{};
    GLint gatePlane{},gateAxis{},gatePass{},gateCount{},seamFixed{},seamFog{},handStart{};
    GLint shaftLocation{},mistClockLocation{},fogBaseLocation{},beamLocation{};
    GLint bakedCount=0,architectureLocation{},bakedCountLocation{};
    uint64_t revision=0;
    GLint vpLocation{},textureLocation{},dungeonLocation{},eyeLocation{};
    GLint ambientLocation{},fogLocation{},densityLocation{},countLocation{},probeLocation{};
    GLint positionsLocation{},directionsLocation{},coloursLocation{};
    const DungeonLighting* lighting=nullptr;
    std::filesystem::path root;
    static void attributes(GLuint array,GLuint data,GLuint normalData) {
        glBindVertexArray(array);glBindBuffer(GL_ARRAY_BUFFER,data);
        using V=iron::WorldVertex;
        for(GLuint i=0;i<4;++i)glEnableVertexAttribArray(i);
        glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(V),(void*)offsetof(V,position));
        glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,sizeof(V),(void*)offsetof(V,color));
        glVertexAttribPointer(2,2,GL_FLOAT,GL_FALSE,sizeof(V),(void*)offsetof(V,u));
        glVertexAttribPointer(3,1,GL_FLOAT,GL_FALSE,sizeof(V),(void*)offsetof(V,textured));
        glBindBuffer(GL_ARRAY_BUFFER,normalData);
        glEnableVertexAttribArray(4);
        glVertexAttribPointer(4,3,GL_FLOAT,GL_FALSE,sizeof(iron::Vec3),nullptr);
    }

    static GLuint shader(GLenum type,const char* source) {
        GLuint id=glCreateShader(type);
        glShaderSource(id,1,&source,nullptr);
        glCompileShader(id);
        GLint success=0;
        glGetShaderiv(id,GL_COMPILE_STATUS,&success);
        if (!success) {
            char log[1024]{};
            glGetShaderInfoLog(id,sizeof(log),nullptr,log);
            glDeleteShader(id);
            throw std::runtime_error(log);
        }
        return id;
    }
    static void atlas(GLuint id,const std::filesystem::path& path,bool mask=false) {
#ifdef __ANDROID__
        const auto image=decodeQuestAtlas(path,mask);
        const auto& pixels=image.pixels;
#else
        png_image image{};
        image.version=PNG_IMAGE_VERSION;
        if (!png_image_begin_read_from_file(&image,path.string().c_str())) throw std::runtime_error("Missing atlas "+path.string());
        image.format=mask?PNG_FORMAT_GRAY:PNG_FORMAT_RGBA;
        std::vector<unsigned char> pixels(PNG_IMAGE_SIZE(image));
        if (!png_image_finish_read(&image,nullptr,pixels.data(),0,nullptr)) throw std::runtime_error(image.message);
#endif
        glBindTexture(GL_TEXTURE_2D,id);
        glTexImage2D(GL_TEXTURE_2D,0,mask?GL_R8:GL_RGBA8,image.width,image.height,0,mask?GL_RED:GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
        filterMipmaps(GL_TEXTURE_2D,3,GL_NEAREST,path.filename().string());
#ifndef __ANDROID__
        png_image_free(&image);
#endif
    }
    GLuint relicTexture(const std::string& name) {
        if(const auto found=relicTextures.find(name);found!=relicTextures.end())return found->second;
        const auto relative=std::filesystem::path(name).lexically_normal();
        const auto allowed=[&](const std::filesystem::path& prefix){
            const auto within=relative.lexically_relative(prefix);
            return !within.empty() && *within.begin()!="..";
        };
        const bool package=allowed("prototypes/cc0_weapon_studies") ||
            allowed("prototypes/cc0_enemy_roster_psx") || allowed("prototypes/psx_props_armour") ||
            allowed("prototypes/psx_backpack_pickups");
        if(relative.is_absolute() || !package || relative.parent_path().filename()!="skins" || relative.extension()!=".tga")
            throw std::runtime_error("Invalid relic skin path: "+name);
        const auto image=decodeRelicTga(root/relative);
        GLuint id=0;glGenTextures(1,&id);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,id);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,image.width,image.height,0,GL_RGBA,GL_UNSIGNED_BYTE,image.pixels.data());
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);
        filterMipmaps(GL_TEXTURE_2D,3,GL_NEAREST,name);
        relicTextures.emplace(name,id);return id;
    }
public:
    explicit ControlsGL(const std::filesystem::path& root,OrganicShading mode=OrganicShading::Gouraud):root(root) {
#ifdef __ANDROID__
        constexpr char preamble[]="#version 300 es\nprecision highp float;\nprecision highp int;\n";
#else
        constexpr char preamble[]="#version 330 core\n";
#endif
        // Keep the historical fragment studies and an untreated Gouraud comparison available.
        int study=mode==OrganicShading::Wrap?1:mode==OrganicShading::Sheen?2:0;
        int treatments=0;
        switch(mode){
            case OrganicShading::Gouraud: treatments=7; break;
            case OrganicShading::Damp: treatments=1; break;
            case OrganicShading::Membrane: treatments=2; break;
            case OrganicShading::Paint: treatments=4; break;
            default: break;
        }
        const auto shaderBase=std::string(preamble)+"#define ORGANIC_MODE "+std::to_string(study)
            +"\n#define TISSUE_GOURAUD "+std::to_string(treatments)+"\n"+dungeonLightingGLSL;
        // Final pistol VCR materials start at 64; keep the original repeating
        // UVs in each 256-pixel tile with 16 pixels of wrap padding per edge.
        const std::string pistolMaterials=R"(
            uniform sampler2D pistolAlbedo,pistolORM;
            vec2 pistolUvScale(){
                vec2 size=vec2(textureSize(pistolORM,0));
                return (256./288.)/vec2(8.,8.*size.y/size.x);
            }
            vec2 pistolUV(vec2 st,float material){
                int slot=int(material)-64;
                vec2 tile=vec2(slot%8,slot/8);
                return (tile*(288./256.)+(16./256.)+fract(st))*pistolUvScale();
            }
        )";
        const std::string vertex=shaderBase+pistolMaterials+membraneLightGLSL+R"(
            layout(location=0) in vec3 world;
            layout(location=1) in vec3 color;
            layout(location=2) in vec2 texcoord;
            layout(location=3) in float material;
            layout(location=4) in vec3 cornerNormal;
            layout(location=5) in vec2 lightmapCoord;
            flat out float glow;
            uniform mat4 vp; uniform int painted,dungeon,architecture;
            uniform vec3 eye; uniform sampler2D surfaceORM;
            out vec3 tint,point,illumination,specular,normal;
            out vec2 uv,bakeUV;
            out vec3 stoneFacing[4];
            #if ORGANIC_MODE
            out vec3 lightMoment,organicEnergy;
            #endif
            void main(){
                glow=material;tint=color;point=world;uv=texcoord;bakeUV=lightmapCoord;
                gl_Position=vp*vec4(world,1);
                if(material<0.)return; // Bitmap lettering has its own unlit fragment path.
                vec3 viewLine=eye-world;
                vec3 viewDir=viewLine*inversesqrt(max(dot(viewLine,viewLine),1e-8));
                normal=normalize(cornerNormal);
                if(dot(normal,viewDir)<0.)normal=-normal;
                specular=vec3(0);
                #if ORGANIC_MODE
                lightMoment=vec3(0);organicEnergy=vec3(0);
                #endif
                if(dungeon==0){
                    illumination=vec3(.70+.30*abs(dot(normal,normalize(vec3(-.4,.8,.5)))));
                    return;
                }
                illumination=dlAmbient*(.68+.32*max(0.,normal.y));
                if(architecture!=0){
                    // The shadow atlas carries visibility and range. Interpolate
                    // the angular response across shallow bends in ribs and arches.
                    for(int i=0;i<dlCount;++i){
                        vec3 delta=world-dlPosition[i].xyz;
                        vec3 ray=delta*inversesqrt(max(dot(delta,delta),1e-8));
                        stoneFacing[i/3][i%3]=diffuseFacing(normal,ray);
                    }
                    return;
                }
                bool pistol=material>=64.;
                bool hasFinish=pistol || (painted>=3 && painted<=5 && material<16.);
                float gloss=pistol?1.-textureLod(pistolORM,pistolUV(texcoord,material),0.).g:
                            hasFinish?1.-textureLod(surfaceORM,texcoord,0.).g:0.;
                float exponent=mix(5.,80.,gloss*gloss);
                for(int i=0;i<dlCount;++i){
                    vec3 ray;
                    vec3 light=dlColour[i].xyz*sourceWeight(i,world,ray);
                    #if ORGANIC_MODE
                    if(hasFinish){
                        lightMoment-=ray*dot(light,vec3(.2126,.7152,.0722));
                        organicEnergy+=light;
                    }
                    #endif
                    illumination+=light*diffuseFacing(normal,ray);
                    #if (TISSUE_GOURAUD & 2)
                    if(painted==3 && material==5.)
                        illumination+=membraneTransmission(normal,viewDir,-ray,light);
                    #endif
                    if(hasFinish){
                        vec3 h=viewDir-ray;
                        float peak=max(0.,dot(normal,h)*inversesqrt(max(dot(h,h),1e-8)));
                        float facing=max(0.,dot(normal,-ray));
                        float highlight=gloss*facing*pow(peak,exponent);
                        #if (TISSUE_GOURAUD & 1)
                        // A broad dielectric reflection remains visible across sparse flesh vertices.
                        if(painted==3 && (material==4. || material==6.)){
                            float grazing=1.-clamp(dot(normal,viewDir),0.,1.);
                            highlight+=facing*(.80+.60*grazing*grazing)*pow(peak,6.);
                        }
                        #endif
                        specular+=light*highlight;
                    }
                }
            })";
        const auto vs=shader(GL_VERTEX_SHADER,vertex.c_str());
        const std::string fragment=shaderBase+pistolMaterials+organicWrapGLSL+organicSheenGLSL+tissuePaintGLSL+materialResponseGLSL+R"(
            in vec3 tint,point,illumination,specular,normal;
            in vec2 uv,bakeUV; flat in float glow;
            in vec3 stoneFacing[4];
            #if ORGANIC_MODE
            in vec3 lightMoment,organicEnergy;
            // ward_detail.png and ward_orm.png share this 4x4 material layout.
            float organicMask(vec2 st){
                ivec2 cell=clamp(ivec2(floor(st*4.)),ivec2(0),ivec2(3));
                int tile=cell.x+4*cell.y;
                if(tile==2 || tile==4 || tile==5 || tile==10 || tile==11)return 1.; // bone, hide, blood, wax, scales
                return tile==13?.55:0.; // tanned leather
            }
            #endif
            uniform sampler2D atlas, emissionAtlas, surfaceORM;
            uniform highp sampler2DArray transferAtlas, glyphAtlas;
            uniform int painted,dungeon,architecture; uniform vec3 eye;
            uniform int shaftIndex, beamIndex;
            uniform float fogBase;
            uniform float mistClock;
            // Analytic line integral of a soft ellipsoid's density (1-r²).
            // Clip at opaque scene depth; both eyes see the same world volume.
            float airChord(vec3 start,vec3 travel){
                float a=max(.000001,dot(travel,travel));
                float mid=-dot(start,travel)/a;
                vec3 nearest=start+travel*mid;
                float density=1.-dot(nearest,nearest);
                if(density<=0.)return 0.;
                float radius=sqrt(density/a);
                float lo=clamp(mid-radius,0.,1.)-mid;
                float hi=clamp(mid+radius,0.,1.)-mid;
                return max(0.,(hi-lo)*(density-a*(hi*hi+lo*hi+lo*lo)/3.));
            }
            vec3 windowAir(vec3 airRay){
                if(shaftIndex<0 || dlDensity<.0001)return vec3(0);
                vec3 source=dlPosition[shaftIndex].xyz;
                vec3 axis=normalize(dlDirection[shaftIndex].xyz+vec3(0,-.46,0));
                vec3 side=abs(axis.y)>.999 ? vec3(1,0,0) : normalize(vec3(axis.z,0.,-axis.x));
                vec3 up=cross(side,axis);
                mat3 basis=transpose(mat3(side/.31,up/.48,axis/1.48));
                vec3 centre=source+axis*1.52;
                float shaft=airChord(basis*(eye-centre),basis*airRay);
                vec3 low=source+axis*2.36+side*(.12*sin(mistClock+source.x));
                vec3 scales=vec3(1.05,.19,1.12);
                float mist=airChord((eye-low)/scales,airRay/scales);
                return dlColour[shaftIndex].xyz*(shaft*.32+mist*.13)*length(airRay)*min(.19,dlDensity);
            }
            // Integrate a knee-high bank along the visible segment, including
            // horizontal sightlines and stairs that pass through the layer.
            float layerPrimitive(float h){
                float t=clamp(h,0.,1.);
                return min(h,0.)+t*(1.-.5*t);
            }
            float lowMist(float base){
                float a=(eye.y-base)/.85;
                float b=(point.y-base)/.85;
                if(abs(b-a)<.001)return clamp(1.-.5*(a+b),0.,1.);
                return clamp((layerPrimitive(b)-layerPrimitive(a))/(b-a),0.,1.);
            }
            vec3 beamAir(vec3 ray){
                if(beamIndex<0 || dlDensity<.0001)return vec3(0);
                vec3 axis=dlDirection[beamIndex].xyz;
                vec3 origin=dlPosition[beamIndex].xyz;
                float reach=dlPosition[beamIndex].w*.61;
                vec3 relative=eye-origin-axis*(reach*.51);
                float along=dot(relative,axis),advance=dot(ray,axis);
                // Stretch the ellipsoid down the shutter axis. Keep the
                // near quarter narrow so the lamp does not put a halo on the hand.
                float width=.13*reach;
                vec3 start=(relative-axis*along)/width+axis*(along/(reach*.50));
                vec3 travel=(ray-axis*advance)/width+axis*(advance/(reach*.50));
                float fraction=airChord(start,travel);
                return dlColour[beamIndex].xyz*(fraction*length(ray)*dlDensity*.22);
            }
            uniform vec3 skinCondition;
            uniform vec4 vistaPlane[4],vistaAxis[4],seamAir[4];
            uniform vec3 seamField[16];
            uniform int firstHand;
            uniform int vistaPass,vistaCount,hideWorldText;
            uniform float uDesaturate;
            out vec4 frag;
            void main(){
                float seam=0.;
                vec2 probeUV=vec2(0.);
                int seamIndex=0;
                if(vistaPass!=0){
                    int owner=-1;
                    float first=2.;
                    for(int i=0;i<vistaCount;++i){
                        vec4 plane=vistaPlane[i],axis=vistaAxis[i];
                        vec3 d=point-plane.xyz;
                        float depth=dot(d,axis.xyz);
                        vec3 across=vec3(axis.z,0.,-axis.x);
                        if(depth>.003){
                            float eyeSide=dot(plane.xyz-eye,axis.xyz);
                            float t=eyeSide/(eyeSide+depth);
                            vec3 crossing=mix(eye,point,t)-plane.xyz;
                            if(t<first && abs(dot(crossing,across))<=plane.w &&
                               crossing.y>=-.015 && crossing.y<=axis.w){
                                owner=i;first=t;
                            }
                        }
                        if(vistaPass==1 || vistaPass==2+i){
                            float lateral=dot(d,across);
                            float weight=(1.-smoothstep(0.,1.4,abs(depth)))*(1.-smoothstep(plane.w,plane.w+.45,abs(lateral)));
                            if(weight>seam){
                                seam=weight;seamIndex=i;
                                probeUV=clamp(vec2(.5+.5*lateral/plane.w,d.y/axis.w),0.,1.);
                            }
                        }
                    }
                    // A ray belongs to the first crossed doorway. The nearer
                    // jamb and all source geometry before that plane keep depth.
                    if((vistaPass==1 && owner>=0) || (vistaPass>=2 && owner!=vistaPass-2))discard;
                }
                if(glow<0.){
                    if(hideWorldText!=0)discard;
                    float layer=-1.-glow;
                    vec2 cover=texture(glyphAtlas,vec3(uv,layer)).rg;
                    if(cover.g<.004)discard;
                    vec3 face=tint*mix(vec3(1.,.97,.84),vec3(1.,.81,.48),smoothstep(.16,.50,uv.y));
                    // Coverage and opaque fill were filtered together. Keep the
                    // outline and face in one sample, on the same depth plane.
                    frag=vec4(mix(vec3(.055,.025,.04),face,cover.r/cover.g),cover.g);
                    return;
                }
                vec4 texel=vec4(1);
                if(painted==8){
                    // Gothic translucent spectral phantom wall locking the encounter perimeter.
                    float shimmer=.78+.22*sin(point.y*7.5-mistClock*4.2+point.x*2.1+point.z*2.1);
                    float verticalFade=smoothstep(0.,.16,uv.y)*(1.-smoothstep(.74,1.,uv.y));
                    float rib=smoothstep(.82,.96,abs(sin(uv.x*3.14159265*6.)));
                    vec3 spectral=tint*(.85+.40*rib)*shimmer;
                    if(uDesaturate>.001){
                        float luma=dot(spectral,vec3(.2126,.7152,.0722));
                        spectral=mix(spectral,vec3(luma),uDesaturate*.35);
                    }
                    float alpha=clamp(glow*(.24+.32*rib)*(.45+.55*verticalFade),0.,.72);
                    frag=vec4(spectral,alpha);
                    return;
                }
                if(painted==6){
                    texel=texture(atlas,uv);
                    if(texel.a<.025)discard;
                    // The spark and rune rows emit light. Ichor and smoke
                    // attenuate the scene behind them using regular coverage.
                    bool additive=uv.y<.25 || uv.y>=.75;
                    vec3 fxColor=texel.rgb*tint;
                    if(uDesaturate>.001){
                        float luma=dot(fxColor,vec3(.2126,.7152,.0722));
                        fxColor=mix(fxColor,vec3(luma),uDesaturate);
                    }
                    frag=vec4(fxColor*texel.a,additive?0.:texel.a);
                    return;
                }
                bool pistol=glow>=64.;
                if(pistol){
                    vec2 scale=pistolUvScale();
                    texel=textureGrad(pistolAlbedo,pistolUV(uv,glow),dFdx(uv)*scale,dFdy(uv)*scale);
                }else if(glow>=16. && (painted==1 || painted==3)){
                    int tile=int(glow)-16;
                    vec2 cell=vec2(tile%4,tile/4)*128.;
                    vec2 wrapped=(cell+6.+fract(uv)*116.)/512.;
                    texel=textureGrad(atlas,wrapped,dFdx(uv)*(116./512.),dFdy(uv)*(116./512.));
                }else if(painted!=0)texel=texture(atlas,uv);
                bool sprite=painted==2;
                if((sprite && texel.a<.025) || (painted==7 && texel.a<.5))discard;
                float emission=sprite?glow*texture(emissionAtlas,uv).r:
                    glow==3.0?(architecture!=0?texture(emissionAtlas,uv).r:1.):0.;
                #if (TISSUE_GOURAUD & 4)
                if(painted==3 && (glow==4. || glow==5.))texel.rgb=tissuePaint(texel.rgb,texel.a);
                #endif
                if(painted==5 && (uv.y<255./512. || uv.y>260./512.)){
                    float relief=(texture(surfaceORM,uv).a-128./255.)*2.;
                    float vein=max(relief,0.);
                    float crease=max(-relief,0.);
                    texel.rgb*=mix(vec3(1.),vec3(1.03,.86,.56),skinCondition.y);
                    texel.rgb=mix(texel.rgb,vec3(.84,.80,.78),skinCondition.z*.46);
                    texel.rgb*=1.-skinCondition.z*crease*vec3(.45,.55,.51);
                    texel.rgb=mix(texel.rgb,vec3(.22,.12,.34),vein*skinCondition.x*.94);
                }
                vec3 surface=tint*pow(texel.rgb,vec3(2.2));
                vec3 energy=illumination;
                // Vellum catches a little of its own luminous writing dye.
                // This keeps both ink tones readable when the pack lamp is off.
                if(glow==7.)energy=max(energy,vec3(.43,.40,.34));
                if(architecture!=0){
                    // Each RGB layer holds three fixture transfer values. A lightning
                    // flash or a flickering candle can change colour after the bake.
                    for(int base=0;base<bakedCount;base+=3){
                        vec3 weights=texture(transferAtlas,vec3(bakeUV,float(base/3))).rgb;
                        for(int c=0;c<3;++c)if(base+c<bakedCount)energy+=weights[c]*stoneFacing[base/3][c]*dlColour[base+c].xyz;
                    }
                    // The two charts share four fixture samples on the opening.
                    // Fade to this field before adding the head-tracked lamps.
                    // Narrow moving cones can fall entirely inside a long wall triangle.
                    for(int i=bakedCount;i<firstHand;++i){
                        vec3 ray;
                        float weight=sourceWeight(i,point,ray);
                        energy+=dlColour[i].xyz*(weight*stoneFacing[i/3][i%3]);
                    }
                    if(seam>0.){
                        vec3 sill=mix(seamField[seamIndex*4+0],seamField[seamIndex*4+1],probeUV.x);
                        vec3 lintel=mix(seamField[seamIndex*4+2],seamField[seamIndex*4+3],probeUV.x);
                        energy=mix(energy,mix(sill,lintel,probeUV.y)*(.68+.32*max(0.,normalize(normal).y)),seam);
                    }
                    for(int i=firstHand;i<dlCount;++i){
                        vec3 ray;
                        float weight=sourceWeight(i,point,ray);
                        float facing=mix(stoneFacing[i/3][i%3],diffuseFacing(normalize(normal),ray),seam);
                        energy+=dlColour[i].xyz*(weight*facing);
                    }
                }
                vec3 lit=surface*(energy+emission);
                if((pistol || (painted>=3 && painted<=5 && glow<16.)) && dungeon!=0){
                    vec2 finish=pistol?textureGrad(pistolORM,pistolUV(uv,glow),
                                      dFdx(uv)*pistolUvScale(),dFdy(uv)*pistolUvScale()).gb:texture(surfaceORM,uv).gb;
                    lit+=specular*mix(vec3(.075),surface,finish.y);
                    vec3 viewDir=normalize(eye-point);
                    vec3 reflected=reflect(-viewDir,normalize(normal));
                    float fresnel=pow(1.-max(dot(normalize(normal),viewDir),0.),5.);
                    vec3 f0=mix(vec3(.04),surface,finish.y);
                    lit+=probeReflection(reflected,finish.x)*mix(f0,vec3(1.),fresnel)*(.35*(1.-.65*finish.x));
                    #if ORGANIC_MODE
                    float mask=painted==3 && !pistol?organicMask(uv):0.;
                    float magnitude=length(lightMoment);
                    if(mask>0. && magnitude>.0001){
                        // Conflicting lights cancel smoothly instead of switching highlights.
                        vec3 keyColor=organicEnergy*min(1.,magnitude/max(.0001,dot(organicEnergy,vec3(.2126,.7152,.0722))));
                        vec3 viewLine=eye-point;
                        vec3 viewDir=viewLine*inversesqrt(max(dot(viewLine,viewLine),1e-8));
                        #if ORGANIC_MODE==1
                        lit=organicWrap(lit,surface,normalize(normal),viewDir,lightMoment/magnitude,keyColor,finish.x,finish.y,mask);
                        #else
                        lit=organicSheen(lit,surface,normalize(normal),viewDir,lightMoment/magnitude,keyColor,finish.x,finish.y,mask);
                        #endif
                    }
                    #endif
                }
                if(dungeon!=0){
                    vec3 ray=point-eye;
                    float base=mix(fogBase,vistaPlane[seamIndex].y,seam);
                    float opticalDepth=mix(dlDensity,seamAir[seamIndex].a,seam)*length(ray)
                                      *(1.+1.35*lowMist(base));
                    lit=mix(mix(dlFog,seamAir[seamIndex].rgb,seam),lit,exp(-opticalDepth))
                        +windowAir(ray)+beamAir(ray);
                }
                vec3 display=pow(clamp(lit,0.,1.),vec3(1./2.2));
                if(uDesaturate>.001){
                    float luma=dot(display,vec3(.2126,.7152,.0722));
                    display=mix(display,vec3(luma),uDesaturate);
                }
                // RGB555 output with ordered dithering in display space.
                const int bayer[16]=int[16](0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5);
                ivec2 pixel=ivec2(gl_FragCoord.xy)&ivec2(3);
                float threshold=(float(bayer[pixel.y*4+pixel.x])+.5)/16.;
                frag=vec4(floor(display*31.+threshold)/31.,sprite?texel.a:1.);
            })";
        const auto fs=shader(GL_FRAGMENT_SHADER,fragment.c_str());
        program=glCreateProgram();
        glAttachShader(program,vs); glAttachShader(program,fs); glLinkProgram(program);
        glDeleteShader(vs); glDeleteShader(fs);
        GLint linked=0;
        glGetProgramiv(program,GL_LINK_STATUS,&linked);
        if (!linked) throw std::runtime_error("Cannot link controls shader");
        const auto silverVS=shader(GL_VERTEX_SHADER,(std::string(preamble)+glassVertex).c_str());
        const auto silverFS=shader(GL_FRAGMENT_SHADER,(std::string(preamble)+glassFragment).c_str());
        glassProgram=glCreateProgram();
        glAttachShader(glassProgram,silverVS);glAttachShader(glassProgram,silverFS);
        glLinkProgram(glassProgram);glDeleteShader(silverVS);glDeleteShader(silverFS);
        glGetProgramiv(glassProgram,GL_LINK_STATUS,&linked);
        if(!linked)throw std::runtime_error("Cannot link looking glass shader");
        glassVp=glGetUniformLocation(glassProgram,"vp");glassEye=glGetUniformLocation(glassProgram,"eye");
        glassPlane=glGetUniformLocation(glassProgram,"glass");glassNormal=glGetUniformLocation(glassProgram,"inward");
        glUseProgram(program);
        glUniform1i(glGetUniformLocation(program,"emissionAtlas"),1);
        glUniform1i(glGetUniformLocation(program,"surfaceORM"),2);
        glUniform1i(glGetUniformLocation(program,"transferAtlas"),3);
        glUniform1i(glGetUniformLocation(program,"glyphAtlas"),4);
        glUniform1i(glGetUniformLocation(program,"pistolAlbedo"),5);
        glUniform1i(glGetUniformLocation(program,"pistolORM"),6);
        glGenTextures(1,&pistolDetail);glGenTextures(1,&pistolFinish);
        glActiveTexture(GL_TEXTURE5);atlas(pistolDetail,root/"textures/pistol_detail.png");
        glActiveTexture(GL_TEXTURE6);atlas(pistolFinish,root/"textures/pistol_orm.png");
        glGenTextures(1,&glyphAtlas);
        glActiveTexture(GL_TEXTURE4);glBindTexture(GL_TEXTURE_2D_ARRAY,glyphAtlas);
        const auto glyphPixels=lettering::coverage();
        glTexImage3D(GL_TEXTURE_2D_ARRAY,0,GL_RG8,lettering::size,lettering::size,lettering::layers,
                     0,GL_RG,GL_UNSIGNED_BYTE,glyphPixels.data());
        glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        filterMipmaps(GL_TEXTURE_2D_ARRAY,6,GL_LINEAR,"bitmap glyph layers");
        glActiveTexture(GL_TEXTURE0);
        skinConditionLocation=glGetUniformLocation(program,"skinCondition");
        gatePlane=glGetUniformLocation(program,"vistaPlane");
        gateAxis=glGetUniformLocation(program,"vistaAxis");
        seamFixed=glGetUniformLocation(program,"seamField");
        handStart=glGetUniformLocation(program,"firstHand");
        seamFog=glGetUniformLocation(program,"seamAir");
        gateCount=glGetUniformLocation(program,"vistaCount");
        gatePass=glGetUniformLocation(program,"vistaPass");
        hideInscriptions=glGetUniformLocation(program,"hideWorldText");
        desaturateLocation=glGetUniformLocation(program,"uDesaturate");
        architectureLocation=glGetUniformLocation(program,"architecture");
        bakedCountLocation=glGetUniformLocation(program,"bakedCount");
        vpLocation=glGetUniformLocation(program,"vp");
        textureLocation=glGetUniformLocation(program,"painted");
        dungeonLocation=glGetUniformLocation(program,"dungeon");eyeLocation=glGetUniformLocation(program,"eye");
        fogBaseLocation=glGetUniformLocation(program,"fogBase");
        beamLocation=glGetUniformLocation(program,"beamIndex");
        shaftLocation=glGetUniformLocation(program,"shaftIndex");mistClockLocation=glGetUniformLocation(program,"mistClock");
        ambientLocation=glGetUniformLocation(program,"dlAmbient");fogLocation=glGetUniformLocation(program,"dlFog");
        densityLocation=glGetUniformLocation(program,"dlDensity");countLocation=glGetUniformLocation(program,"dlCount");
        probeLocation=glGetUniformLocation(program,"reflectionProbe[0]");
        positionsLocation=glGetUniformLocation(program,"dlPosition[0]");
        directionsLocation=glGetUniformLocation(program,"dlDirection[0]");
        coloursLocation=glGetUniformLocation(program,"dlColour[0]");
        glGenBuffers(1,&normalsBuffer);glGenBuffers(1,&stoneNormals);glGenBuffers(1,&stoneUvs);
        glGenVertexArrays(1,&vao);glGenBuffers(1,&buffer);attributes(vao,buffer,normalsBuffer);
        glGenVertexArrays(1,&stoneVao);glGenBuffers(1,&stoneBuffer);attributes(stoneVao,stoneBuffer,stoneNormals);
        glBindBuffer(GL_ARRAY_BUFFER,stoneUvs);
        glVertexAttribPointer(5,2,GL_FLOAT,GL_FALSE,sizeof(std::array<float,2>),nullptr);
        glActiveTexture(GL_TEXTURE0);
        constexpr std::array<const char*,5> names{
            "ward_detail.png","armour_detail.png",nullptr,"player_skin.png","trail_sack_detail.png"};
        for (size_t i=0;i<names.size();++i) {
            if (!names[i]) continue;
            const auto file=root/"textures"/names[i];
            glGenTextures(1,&textures[i]);
            atlas(textures[i],file);
        }
        textures[playerHeldBatch]=textures[wardBatch];
        glGenTextures(1,&textures[retroEffectBatch]);
        atlas(textures[retroEffectBatch],root/"effects/retro-flipbooks.png");
        glBindTexture(GL_TEXTURE_2D,textures[retroEffectBatch]);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        constexpr std::array<const char*,3> finishes{"ward_orm.png","player_skin_orm.png","trail_sack_orm.png"};
        glGenTextures(finishMaps.size(),finishMaps.data());
        for(size_t i=0;i<finishes.size();++i)atlas(finishMaps[i],root/"textures"/finishes[i]);
    }
    ~ControlsGL() {
        for(const auto& [name,id]:relicTextures)glDeleteTextures(1,&id);
        glDeleteBuffers(1,&normalsBuffer);glDeleteBuffers(1,&stoneNormals);glDeleteBuffers(1,&stoneUvs);
        glDeleteTextures(1,&glyphAtlas);
        glDeleteTextures(1,&pistolDetail);glDeleteTextures(1,&pistolFinish);
        glDeleteTextures(stoneLightmap?1:0,&stoneLightmap);glDeleteTextures(finishMaps.size(),finishMaps.data());
        glDeleteTextures(1,&stoneTexture);glDeleteTextures(1,&stoneEmission);glDeleteBuffers(1,&stoneBuffer);glDeleteVertexArrays(1,&stoneVao);
        textures[playerHeldBatch]=0;
        glDeleteTextures(textures.size(),textures.data());
        glDeleteBuffers(1,&buffer); glDeleteVertexArrays(1,&vao); glDeleteProgram(program);glDeleteProgram(glassProgram);
    }
    void uploadSingleMesh(const iron::WorldMesh& mesh,const DungeonLighting* modelLights=nullptr){
        uploadSingleMesh(mesh,modelLights,modelLights?wardBatch:flatBatch);
    }
    void uploadSingleMesh(const iron::WorldMesh& mesh,const DungeonLighting* modelLights,size_t batch){
        relicDraws.clear();
        mirror.reset();vistas.clear();skinCondition={};menuOpen=false;
        const auto& list=normals.build(mesh,modelLights!=nullptr);
        glBindBuffer(GL_ARRAY_BUFFER,normalsBuffer);
        glBufferData(GL_ARRAY_BUFFER,list.size()*sizeof(iron::Vec3),list.data(),GL_STREAM_DRAW);
        lighting=modelLights;count.fill(0);count.at(batch)=GLsizei(mesh.size());
        if(modelLights){stoneCount=0;bakedCount=0;revision=0;}
        glBindBuffer(GL_ARRAY_BUFFER,buffer);
        glBufferData(GL_ARRAY_BUFFER,mesh.size()*sizeof(iron::WorldVertex),mesh.data(),GL_STREAM_DRAW);
    }
#ifndef __ANDROID__
    void uploadRelicPreview(const RelicBatches& batches,const DungeonLighting* modelLights){
        relicDraws.clear();mirror.reset();vistas.clear();skinCondition={};menuOpen=false;
        lighting=modelLights;stoneCount=0;bakedCount=0;revision=0;count.fill(0);
        std::vector<iron::WorldVertex> vertices;
        std::vector<iron::Vec3> normalData;
        for(const auto& [skin,mesh]:batches.meshes){
            if(mesh.empty())continue;
            const auto& directions=batches.normals.at(skin);
            if(directions.size()!=mesh.size())throw std::runtime_error("Relic normal count mismatch: "+skin);
            relicDraws.push_back({relicTexture(skin),GLint(vertices.size()),GLsizei(mesh.size())});
            vertices.insert(vertices.end(),mesh.begin(),mesh.end());
            normalData.insert(normalData.end(),directions.begin(),directions.end());
        }
        glBindBuffer(GL_ARRAY_BUFFER,normalsBuffer);
        glBufferData(GL_ARRAY_BUFFER,normalData.size()*sizeof(iron::Vec3),normalData.data(),GL_STREAM_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER,buffer);
        glBufferData(GL_ARRAY_BUFFER,vertices.size()*sizeof(iron::WorldVertex),vertices.data(),GL_STREAM_DRAW);
    }
    // Studio portraits retain the same per-material batches as gameplay.
    void uploadPreviewBatches(const SceneBatches& batches,const DungeonLighting* modelLights){
        relicDraws.clear();
        mirror.reset();vistas.clear();skinCondition={};menuOpen=false;
        lighting=modelLights;stoneCount=0;bakedCount=0;revision=0;
        std::vector<iron::WorldVertex> vertices;
        std::vector<iron::Vec3> normalData;
        for(size_t i=0;i<batches.size();++i){
            count[i]=GLsizei(batches[i].size());
            vertices.insert(vertices.end(),batches[i].begin(),batches[i].end());
            const auto& list=normals.build(batches[i],i<=sackBatch);
            normalData.insert(normalData.end(),list.begin(),list.end());
        }
        glBindBuffer(GL_ARRAY_BUFFER,normalsBuffer);
        glBufferData(GL_ARRAY_BUFFER,normalData.size()*sizeof(iron::Vec3),normalData.data(),GL_STREAM_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER,buffer);
        glBufferData(GL_ARRAY_BUFFER,vertices.size()*sizeof(iron::WorldVertex),vertices.data(),GL_STREAM_DRAW);
    }
#endif
    void upload(const ControlsScene& scene) {
        relicDraws.clear();
        if(const auto* m=scene.lookingGlass())mirror=*m;else mirror.reset();
        menuOpen=scene.menuOpen();
        skinCondition=scene.skinCondition();
        worldDesaturate=scene.worldDesaturate();
        const auto& batches=scene.batches();
        lighting=scene.lighting();
        if(lighting && revision!=scene.geometryRevision()) {
            const auto& mesh=*scene.architecture();
            if(!stoneTexture){
                glGenTextures(1,&stoneTexture);atlas(stoneTexture,root/"textures/dungeon_detail.png");
                glGenTextures(1,&stoneEmission);atlas(stoneEmission,root/"textures/dungeon_emission.png",true);
            }
            const auto& other=scene.architectureArt()->beyond;
            vistas=scene.architectureArt()->vistas;
            auto uploadBoth=[](GLuint buffer,const auto& local,const auto& extra){
                using Value=typename std::decay_t<decltype(local)>::value_type;
                const auto bytes=local.size()*sizeof(Value);
                glBindBuffer(GL_ARRAY_BUFFER,buffer);
                glBufferData(GL_ARRAY_BUFFER,bytes+extra.size()*sizeof(Value),nullptr,GL_STATIC_DRAW);
                glBufferSubData(GL_ARRAY_BUFFER,0,bytes,local.data());
                if(!extra.empty())glBufferSubData(GL_ARRAY_BUFFER,bytes,extra.size()*sizeof(Value),extra.data());
            };
            uploadBoth(stoneBuffer,mesh,other);
            const auto localNormals=normals.build(mesh,true);
            uploadBoth(stoneNormals,localNormals,normals.build(other,true));
            baker.submit(scene.geometryRevision(),mesh,scene.architectureFixtures());
            glBindVertexArray(stoneVao);
            glDisableVertexAttribArray(5);
            bakedCount=0;
            stoneCount=mesh.size();revision=scene.geometryRevision();
        }
        if(auto bake=lighting?baker.take(revision):std::nullopt){
            glBindBuffer(GL_ARRAY_BUFFER,stoneUvs);
            glBufferData(GL_ARRAY_BUFFER,bake->uv.size()*sizeof(bake->uv[0]),bake->uv.data(),GL_STATIC_DRAW);
            glBindVertexArray(stoneVao);
            glEnableVertexAttribArray(5);
            if(!stoneLightmap)glGenTextures(1,&stoneLightmap);
            glActiveTexture(GL_TEXTURE3);glBindTexture(GL_TEXTURE_2D_ARRAY,stoneLightmap);
            glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            glPixelStorei(GL_UNPACK_ALIGNMENT,1);
            glTexImage3D(GL_TEXTURE_2D_ARRAY,0,GL_RGB8,bake->size,bake->size,bake->layers,0,GL_RGB,GL_UNSIGNED_BYTE,bake->pixels.data());
            filterMipmaps(GL_TEXTURE_2D_ARRAY,bake->size>1?1:0,GL_LINEAR,"fixture transfer");
            glPixelStorei(GL_UNPACK_ALIGNMENT,4);
            glActiveTexture(GL_TEXTURE0);
            bakedCount=static_cast<GLint>(scene.architectureFixtures().size());
        }
        GLsizeiptr bytes=0;
        for (size_t i=0;i<batches.size();++i) {
            count[i]=static_cast<GLsizei>(batches[i].size());
            bytes+=count[i]*sizeof(iron::WorldVertex);
        }
        for(const auto& [skin,mesh]:scene.relicBatches())bytes+=mesh.size()*sizeof(iron::WorldVertex);
        glBindBuffer(GL_ARRAY_BUFFER,buffer);
        glBufferData(GL_ARRAY_BUFFER,bytes,nullptr,GL_STREAM_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER,normalsBuffer);
        glBufferData(GL_ARRAY_BUFFER,bytes/sizeof(iron::WorldVertex)*sizeof(iron::Vec3),nullptr,GL_STREAM_DRAW);
        GLintptr normalsOffset=0;
        for(size_t i=0;i<batches.size();++i){
            if(batches[i].empty())continue;
            const bool smooth=i<=sackBatch || i==playerHeldBatch;
            const auto& list=normals.build(batches[i],smooth);
            const auto size=list.size()*sizeof(iron::Vec3);
            glBufferSubData(GL_ARRAY_BUFFER,normalsOffset,size,list.data());
            normalsOffset+=size;
        }
        for(const auto& [skin,mesh]:scene.relicBatches()){
            if(mesh.empty())continue;
            const auto& list=scene.relicNormals().at(skin);
            if(list.size()!=mesh.size())throw std::runtime_error("Relic normal count mismatch: "+skin);
            const auto size=list.size()*sizeof(iron::Vec3);
            glBufferSubData(GL_ARRAY_BUFFER,normalsOffset,size,list.data());
            normalsOffset+=size;
        }
        glBindBuffer(GL_ARRAY_BUFFER,buffer);
        GLintptr offset=0;
        for (const auto& batch:batches) {
            auto size=batch.size()*sizeof(iron::WorldVertex);
            if (size) glBufferSubData(GL_ARRAY_BUFFER,offset,size,batch.data());
            offset+=size;
        }
        for(const auto& [skin,mesh]:scene.relicBatches()){
            if(mesh.empty())continue;
            const auto size=mesh.size()*sizeof(iron::WorldVertex);
            glBufferSubData(GL_ARRAY_BUFFER,offset,size,mesh.data());
            const bool isWorldRelic=skin.starts_with("prototypes/cc0_enemy_roster_psx/") ||
                skin.find("chest_")!=std::string::npos || skin.find("mimic_")!=std::string::npos;
            relicDraws.push_back({relicTexture(skin),GLint(offset/sizeof(iron::WorldVertex)),GLsizei(mesh.size()),!isWorldRelic});
            offset+=size;
        }
    }
    // Still-image captures can wait for the current architecture. Headset frames
    // display the live fixture solution while the new chamber is being baked.
    void finishLightmap(const ControlsScene& scene){
        if(!lighting)return;
        baker.wait(revision);
        upload(scene);
    }
    void draw(XrView view,iron::Vec3 offset,int w,int h) const {
        view.pose.position.x+=offset.x;
        view.pose.position.y+=offset.y;
        view.pose.position.z+=offset.z;
        const auto vp=avp::multiply(avp::projection(view.fov,.025f,80.f),avp::inverseRigid(avp::poseMatrix(view.pose)));
        glViewport(0,0,w,h);
        if(lighting){
            auto c=lighting->fogColor;
            glClearColor(std::pow(c.x,1/2.2f),std::pow(c.y,1/2.2f),std::pow(c.z,1/2.2f),1);
        }else glClearColor(.045f,.052f,.060f,1.f);
        glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
        glEnable(GL_DEPTH_TEST); glUseProgram(program); glBindVertexArray(vao);
        glUniform1i(hideInscriptions,menuOpen);
        glUniform1f(desaturateLocation,worldDesaturate);
        glUniform3f(skinConditionLocation,skinCondition.x,skinCondition.y,skinCondition.z);
        glActiveTexture(GL_TEXTURE0);
        glUniformMatrix4fv(vpLocation,1,GL_FALSE,vp.data());
        glUniform1i(dungeonLocation,lighting!=nullptr);
        glUniform3f(eyeLocation,view.pose.position.x,view.pose.position.y,view.pose.position.z);
        glUniform1i(architectureLocation,0);
        if(lighting){
            const auto& l=*lighting;
            glUniform1i(architectureLocation,1);glUniform1i(bakedCountLocation,bakedCount);
            glActiveTexture(GL_TEXTURE3);glBindTexture(GL_TEXTURE_2D_ARRAY,stoneLightmap);glActiveTexture(GL_TEXTURE0);
            auto illuminate=[&](const DungeonLighting& l){
                glUniform1f(fogBaseLocation,l.roomAnchor.y);
                int beam=-1;
                for(unsigned i=0;i<l.count;++i){
                    if(l.points[i].handKind==int(LampKind::WatchBeam)){
                        beam=int(i);
                        break;
                    }
                }
                glUniform1i(beamLocation,beam);
                glUniform1i(shaftLocation,l.shaft);
                unsigned first=l.count;
                while(first && l.points[first-1].handKind>=0)--first;
                glUniform1i(handStart,first);
                glUniform1f(mistClockLocation,float(std::fmod(l.seconds,40.*iron::pi))*.35f);
                const auto probe=roomReflectionProbe(l,l.roomAnchor+iron::Vec3{0,1.2f,0});
                std::array<float,18> probeValues{};
                for(size_t i=0;i<probe.size();++i){
                    probeValues[3*i]=probe[i].x;probeValues[3*i+1]=probe[i].y;probeValues[3*i+2]=probe[i].z;
                }
                glUniform3fv(probeLocation,6,probeValues.data());
                glUniform3f(ambientLocation,l.ambient.x,l.ambient.y,l.ambient.z);
                glUniform3f(fogLocation,l.fogColor.x,l.fogColor.y,l.fogColor.z);
                glUniform1f(densityLocation,l.fogDensity);glUniform1i(countLocation,l.count);
                std::array<float,4 * std::tuple_size_v<decltype(l.points)>> positions{},directions{},colours{};
                for(unsigned i=0;i<l.count;++i){
                    const auto& a=l.points[i];
                    const std::array<float,4> p{a.position.x,a.position.y,a.position.z,a.radius};
                    const std::array<float,4> d{a.direction.x,a.direction.y,a.direction.z,a.outerCos};
                    const std::array<float,4> c{a.color.x,a.color.y,a.color.z,a.innerCos};
                    std::copy(p.begin(),p.end(),positions.begin()+4*i);
                    std::copy(d.begin(),d.end(),directions.begin()+4*i);
                    std::copy(c.begin(),c.end(),colours.begin()+4*i);
                }
                glUniform4fv(positionsLocation,l.count,positions.data());glUniform4fv(directionsLocation,l.count,directions.data());
                glUniform4fv(coloursLocation,l.count,colours.data());
            };
            illuminate(l);
            glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,stoneEmission);glActiveTexture(GL_TEXTURE0);
            glBindVertexArray(stoneVao);glBindTexture(GL_TEXTURE_2D,stoneTexture);
            const iron::Vec3 eye{view.pose.position.x,view.pose.position.y,view.pose.position.z};
            struct PortalPass {const GateVista* gate; GateVista::Scissor rect; DungeonLighting lights;};
            std::array<PortalPass,maxVistas> passes{};
            std::array<float,4*maxVistas> planes{},axes{},air{};
            std::array<float,12*maxVistas> field{};
            int n=0;
            for(const auto& g:vistas){
                auto rect=g.scissor(eye,vp,w,h);
                if(!rect || n==maxVistas)continue;
                using Layout=dungeon::DungeonLayout;
                auto& pass=passes[n];pass.gate=&g;pass.rect=*rect;
                auto& next=pass.lights;
                next=vistaLighting(l,Layout::district(g.destination),g.seed,Layout::exposureId(g.destination));
                if(g.outdoors)next.openSky();
                next.roomAnchor=g.center+g.outward*1.2f;
                for(const auto& fixture:g.fixtures)next.addFixture(fixture);
                for(unsigned i=0;i<l.count;++i)if(l.points[i].handKind>=0)next.add(l.points[i]);
                const iron::Vec3 across{g.outward.z,0,-g.outward.x};
                for(int i=0;i<4;++i){
                    const auto p=g.center+across*((i%2?1.f:-1.f)*g.halfWidth)+iron::Vec3{0,i<2?.02f:g.height,0};
                    const auto energy=(l.fixedSample(p)+next.fixedSample(p))*.5f;
                    const auto at=12*n+3*i;
                    field[at]=energy.x;field[at+1]=energy.y;field[at+2]=energy.z;
                }
                auto set=[n](auto& values,iron::Vec3 xyz,float last){
                    const std::array<float,4> entry{xyz.x,xyz.y,xyz.z,last};
                    std::copy(entry.begin(),entry.end(),values.begin()+4*n);
                };
                set(planes,g.center,g.halfWidth);set(axes,g.outward,g.height);
                set(air,(l.fogColor+next.fogColor)*.5f,(l.fogDensity+next.fogDensity)*.5f);
                ++n;
            }
            glUniform1i(gateCount,n);glUniform1i(gatePass,n?1:0);
            if(n){
                glUniform3fv(seamFixed,4*n,field.data());glUniform4fv(seamFog,n,air.data());
                glUniform4fv(gatePlane,n,planes.data());glUniform4fv(gateAxis,n,axes.data());
            }
            glUniform1i(textureLocation,1);glDrawArrays(GL_TRIANGLES,0,stoneCount);
            if(n){
                glUniform1i(bakedCountLocation,0);glDisableVertexAttribArray(5);
                glEnable(GL_SCISSOR_TEST);
                for(int i=0;i<n;++i){
                    const auto& pass=passes[i];const auto r=pass.rect;
                    glScissor(r.x,r.y,r.width,r.height);
                    illuminate(pass.lights);glUniform1i(gatePass,2+i);
                    glDrawArrays(GL_TRIANGLES,stoneCount+pass.gate->first,pass.gate->count);
                }
                glDisable(GL_SCISSOR_TEST);
                if(bakedCount)glEnableVertexAttribArray(5);
                glUniform1i(gatePass,0);illuminate(l);
            }
            glUniform1i(architectureLocation,0);glBindVertexArray(vao);
        }
        if(mirror){
            const auto& m=*mirror;
            const auto& e=view.pose.position;
            iron::Vec3 eye{e.x,e.y,e.z};
            if(iron::dot(eye-m.center,m.inward)>.015f && iron::length(eye-m.center)<6.f){
                glUseProgram(glassProgram);
                glUniformMatrix4fv(glassVp,1,GL_FALSE,vp.data());glUniform3f(glassEye,e.x,e.y,e.z);
                glUniform4f(glassPlane,m.center.x,m.center.y,m.center.z,m.halfWidth);
                glUniform3f(glassNormal,m.inward.x,m.inward.y,m.inward.z);
                GLint start=0;
                for(size_t i=0;i<=sackBatch;++i){
                    if(i!=flatBatch && count[i])glDrawArrays(GL_TRIANGLES,start,count[i]);
                    start+=count[i];
                }
                for(const auto& item:relicDraws)
                    glDrawArrays(GL_TRIANGLES,item.first,item.count);
                glUseProgram(program);
            }
        }
        // Draw world-space relics before overlay batches so menus and combat
        // guides remain visible even when the held weapon is close to the eye.
        if(!relicDraws.empty()){
            glUniform1i(dungeonLocation,lighting!=nullptr);
            glUniform1i(textureLocation,7);
            glActiveTexture(GL_TEXTURE0);
            for(const auto& item:relicDraws){
                glUniform1f(desaturateLocation,item.isPlayer?0.f:worldDesaturate);
                glBindTexture(GL_TEXTURE_2D,item.texture);
                glDrawArrays(GL_TRIANGLES,item.first,item.count);
            }
        }
        GLint first=0;
        for (size_t i=0;i<count.size();++i) {
            if(!count[i])continue;
            // Project the real contact point separately in each eye. A close weapon,
            // sleeve or resident can cover that point while a block is still possible.
            const bool overlay=i==menuBatch || i==meleeCueBatch;
            const bool playerColor=i==armourBatch || i==skinBatch || i==sackBatch ||
                i==playerHeldBatch || i==playerRuneBatch || i==meleeCueBatch || i==menuBatch;
            glUniform1f(desaturateLocation,playerColor?0.f:worldDesaturate);
            if(i==menuBatch && menuOpen)glUniform1i(hideInscriptions,0);
            if(overlay){glDisable(GL_DEPTH_TEST);glUniform1i(dungeonLocation,0);}
            else glUniform1i(dungeonLocation,lighting!=nullptr);
            int painted=int(textures[i]!=0);
            if(i==retroEffectBatch){
                painted=6;
                glDepthMask(GL_FALSE);
                glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
            }else if(i==phantomWallBatch){
                painted=8;
                glDepthMask(GL_FALSE);
                glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
            }
            if(i==wardBatch || i==armourBatch || i==skinBatch || i==sackBatch || i==playerHeldBatch){
                const size_t finish=i==skinBatch?1:i==sackBatch?2:0;
                glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,finishMaps[finish]);glActiveTexture(GL_TEXTURE0);
                painted=(i==wardBatch || i==playerHeldBatch)?3:i==skinBatch?5:4;
            }
            glUniform1i(textureLocation,painted);
            glBindTexture(GL_TEXTURE_2D,textures[i]);
            glDrawArrays(GL_TRIANGLES,first,count[i]);
            if(i==retroEffectBatch || i==phantomWallBatch){
                glDepthMask(GL_TRUE);
                glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
            }
            first+=count[i];
            if(overlay)glEnable(GL_DEPTH_TEST);
        }
        glDisable(GL_BLEND);
    }
};
}
