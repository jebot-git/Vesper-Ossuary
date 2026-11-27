// Desktop OpenGL and standalone GLES renderer. Upload the simulation once and share it across both eyes.
#pragma once
#include "controls_scene.hpp"
#include "gouraud_normals.hpp"
#include "organic_wrap.hpp"
#include "organic_sheen.hpp"
#include "membrane_light.hpp"
#include "tissue_paint.hpp"
#include "dungeon_lightmap.hpp"
#include "math.hpp"
#ifdef __ANDROID__
#include <GLES3/gl3.h>
#include "quest_atlas.hpp"
#else
#include <GL/gl.h>
#include <GL/glext.h>
#include <png.h>
#endif
#include <filesystem>
#include <stdexcept>
#include <vector>

namespace vesper::vr {
enum class OrganicShading { Gouraud, Wrap, Sheen, Reference, Damp, Membrane, Paint };

class ControlsGL {
    GLuint program{}, vao{}, buffer{};
    // Slots match ControlsScene::batches. A zero texture selects flat vertex colour.
    std::array<GLuint,std::tuple_size_v<SceneBatches>> textures{};
    std::array<GLuint,2> emissionMaps{};
    std::array<GLsizei,std::tuple_size_v<SceneBatches>> count{};
    GLuint stoneVao{},stoneBuffer{},stoneTexture{},wardFinish{};
    GLuint normalsBuffer{},stoneNormals{},stoneUvs{},stoneLightmap{};
    GouraudNormals normals;
    DungeonLightmapBaker baker;
    GLsizei stoneCount=0;
    GLint bakedCount=0,architectureLocation{},bakedCountLocation{};
    uint64_t revision=0;
    GLint vpLocation{},textureLocation{},dungeonLocation{},eyeLocation{};
    GLint ambientLocation{},fogLocation{},densityLocation{},countLocation{};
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
    static void atlas(GLuint id,const std::filesystem::path& path,bool mask=false,bool effect=false) {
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
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAX_LEVEL,effect?2:3);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST_MIPMAP_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
#ifndef __ANDROID__
        png_image_free(&image);
#endif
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
        const std::string vertex=shaderBase+membraneLightGLSL+R"(
            layout(location=0) in vec3 world;
            layout(location=1) in vec3 color;
            layout(location=2) in vec2 texcoord;
            layout(location=3) in float material;
            layout(location=4) in vec3 cornerNormal;
            layout(location=5) in vec2 lightmapCoord;
            flat out float glow;
            uniform mat4 vp; uniform int painted,dungeon,architecture;
            uniform vec3 eye; uniform sampler2D wardORM;
            out vec3 tint,point,illumination,specular,normal;
            out vec2 uv,bakeUV;
            out vec3 stoneFacing[3];
            #if ORGANIC_MODE
            out vec3 lightMoment,organicEnergy;
            #endif
            void main(){
                glow=material;tint=color;point=world;uv=texcoord;bakeUV=lightmapCoord;
                gl_Position=vp*vec4(world,1);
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
                bool hasFinish=painted==3 && material<16.;
                float gloss=hasFinish?1.-textureLod(wardORM,texcoord,0.).g:0.;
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
                        if(material==4.){
                            float grazing=1.-clamp(dot(normal,viewDir),0.,1.);
                            highlight+=facing*(.80+.60*grazing*grazing)*pow(peak,6.);
                        }
                        #endif
                        specular+=light*highlight;
                    }
                }
            })";
        const auto vs=shader(GL_VERTEX_SHADER,vertex.c_str());
        const std::string fragment=shaderBase+organicWrapGLSL+organicSheenGLSL+tissuePaintGLSL+R"(
            in vec3 tint,point,illumination,specular,normal;
            in vec2 uv,bakeUV; flat in float glow;
            in vec3 stoneFacing[3];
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
            uniform sampler2D atlas, emissionAtlas, wardORM;
            uniform highp sampler2DArray transferAtlas;
            uniform int painted,dungeon,architecture; uniform vec3 eye;
            out vec4 frag;
            void main(){
                vec4 texel=vec4(1);
                if(glow>=16. && (painted==1 || painted==3)){
                    int tile=int(glow)-16;
                    vec2 cell=vec2(tile%4,tile/4)*128.;
                    vec2 wrapped=(cell+6.+fract(uv)*116.)/512.;
                    texel=textureGrad(atlas,wrapped,dFdx(uv)*(116./512.),dFdy(uv)*(116./512.));
                }else if(painted!=0)texel=texture(atlas,uv);
                bool sprite=painted==2;
                if(sprite && texel.a<.24)discard;
                float emission=sprite?glow*texture(emissionAtlas,uv).r:float(glow==3.0);
                #if (TISSUE_GOURAUD & 4)
                if(painted==3 && (glow==4. || glow==5.))texel.rgb=tissuePaint(texel.rgb,texel.a);
                #endif
                vec3 surface=tint*pow(texel.rgb,vec3(2.2));
                vec3 energy=illumination;
                if(architecture!=0){
                    // Each RGB layer holds three fixture transfer values. A lightning
                    // flash or a flickering candle can change colour after the bake.
                    for(int base=0;base<bakedCount;base+=3){
                        vec3 weights=texture(transferAtlas,vec3(bakeUV,float(base/3))).rgb;
                        for(int c=0;c<3;++c)if(base+c<bakedCount)energy+=weights[c]*stoneFacing[base/3][c]*dlColour[base+c].xyz;
                    }
                    // Narrow moving cones can fall entirely inside a long wall triangle.
                    for(int i=bakedCount;i<dlCount;++i){
                        vec3 ray;
                        float weight=sourceWeight(i,point,ray);
                        energy+=dlColour[i].xyz*(weight*stoneFacing[i/3][i%3]);
                    }
                }
                vec3 lit=surface*(energy+emission);
                if(painted==3 && glow<16. && dungeon!=0){
                    vec2 finish=texture(wardORM,uv).gb;
                    lit+=specular*mix(vec3(.075),surface,finish.y);
                    #if ORGANIC_MODE
                    float mask=organicMask(uv);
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
                if(dungeon!=0)lit=mix(dlFog,lit,exp(-dlDensity*length(point-eye)));
                vec3 display=pow(clamp(lit,0.,1.),vec3(1./2.2));
                // RGB555 output with ordered dithering in display space.
                const int bayer[16]=int[16](0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5);
                ivec2 pixel=ivec2(gl_FragCoord.xy)&ivec2(3);
                float threshold=(float(bayer[pixel.y*4+pixel.x])+.5)/16.;
                frag=vec4(floor(display*31.+threshold)/31.,1);
            })";
        const auto fs=shader(GL_FRAGMENT_SHADER,fragment.c_str());
        program=glCreateProgram();
        glAttachShader(program,vs); glAttachShader(program,fs); glLinkProgram(program);
        glDeleteShader(vs); glDeleteShader(fs);
        GLint linked=0;
        glGetProgramiv(program,GL_LINK_STATUS,&linked);
        if (!linked) throw std::runtime_error("Cannot link controls shader");
        glUseProgram(program);
        glUniform1i(glGetUniformLocation(program,"emissionAtlas"),1);
        glUniform1i(glGetUniformLocation(program,"wardORM"),2);
        glUniform1i(glGetUniformLocation(program,"transferAtlas"),3);
        architectureLocation=glGetUniformLocation(program,"architecture");
        bakedCountLocation=glGetUniformLocation(program,"bakedCount");
        vpLocation=glGetUniformLocation(program,"vp");
        textureLocation=glGetUniformLocation(program,"painted");
        dungeonLocation=glGetUniformLocation(program,"dungeon");eyeLocation=glGetUniformLocation(program,"eye");
        ambientLocation=glGetUniformLocation(program,"dlAmbient");fogLocation=glGetUniformLocation(program,"dlFog");
        densityLocation=glGetUniformLocation(program,"dlDensity");countLocation=glGetUniformLocation(program,"dlCount");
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
        for(size_t i=0;i<emissionMaps.size();++i){
            const std::string prefix=i==0?"combat":"player";
            glGenTextures(1,&textures[combatEffectBatch+i]);glGenTextures(1,&emissionMaps[i]);
            atlas(textures[combatEffectBatch+i],root/"effects"/(prefix+"-atlas.png"),false,true);
            atlas(emissionMaps[i],root/"effects"/(prefix+"-emission.png"),true,true);
        }
        glGenTextures(1,&wardFinish);
        atlas(wardFinish,root/"textures/ward_orm.png");
    }
    ~ControlsGL() {
        glDeleteBuffers(1,&normalsBuffer);glDeleteBuffers(1,&stoneNormals);glDeleteBuffers(1,&stoneUvs);
        glDeleteTextures(1,&stoneLightmap);glDeleteTextures(1,&wardFinish);
        glDeleteTextures(1,&stoneTexture);glDeleteBuffers(1,&stoneBuffer);glDeleteVertexArrays(1,&stoneVao);
        glDeleteTextures(emissionMaps.size(),emissionMaps.data());
        glDeleteTextures(textures.size(),textures.data());
        glDeleteBuffers(1,&buffer); glDeleteVertexArrays(1,&vao); glDeleteProgram(program);
    }
    void uploadSingleMesh(const iron::WorldMesh& mesh,const DungeonLighting* modelLights=nullptr){
        const auto& list=normals.build(mesh,modelLights!=nullptr);
        glBindBuffer(GL_ARRAY_BUFFER,normalsBuffer);
        glBufferData(GL_ARRAY_BUFFER,list.size()*sizeof(iron::Vec3),list.data(),GL_STREAM_DRAW);
        lighting=modelLights;count.fill(0);count[modelLights?0:2]=GLsizei(mesh.size());
        if(modelLights){stoneCount=0;bakedCount=0;revision=0;}
        glBindBuffer(GL_ARRAY_BUFFER,buffer);
        glBufferData(GL_ARRAY_BUFFER,mesh.size()*sizeof(iron::WorldVertex),mesh.data(),GL_STREAM_DRAW);
    }
    void upload(const ControlsScene& scene) {
        const auto& batches=scene.batches();
        lighting=scene.lighting();
        if(lighting && revision!=scene.geometryRevision()) {
            const auto& mesh=*scene.architecture();
            if(!stoneTexture){glGenTextures(1,&stoneTexture);atlas(stoneTexture,root/"textures/dungeon_detail.png");}
            glBindBuffer(GL_ARRAY_BUFFER,stoneBuffer);
            glBufferData(GL_ARRAY_BUFFER,mesh.size()*sizeof(iron::WorldVertex),mesh.data(),GL_STATIC_DRAW);
            const auto& list=normals.build(mesh,true);
            glBindBuffer(GL_ARRAY_BUFFER,stoneNormals);
            glBufferData(GL_ARRAY_BUFFER,list.size()*sizeof(iron::Vec3),list.data(),GL_STATIC_DRAW);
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
            glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            glPixelStorei(GL_UNPACK_ALIGNMENT,1);
            glTexImage3D(GL_TEXTURE_2D_ARRAY,0,GL_RGB8,bake->size,bake->size,bake->layers,0,GL_RGB,GL_UNSIGNED_BYTE,bake->pixels.data());
            glPixelStorei(GL_UNPACK_ALIGNMENT,4);
            glActiveTexture(GL_TEXTURE0);
            bakedCount=static_cast<GLint>(scene.architectureFixtures().size());
        }
        GLsizeiptr bytes=0;
        for (size_t i=0;i<batches.size();++i) {
            count[i]=static_cast<GLsizei>(batches[i].size());
            bytes+=count[i]*sizeof(iron::WorldVertex);
        }
        glBindBuffer(GL_ARRAY_BUFFER,buffer);
        glBufferData(GL_ARRAY_BUFFER,bytes,nullptr,GL_STREAM_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER,normalsBuffer);
        glBufferData(GL_ARRAY_BUFFER,bytes/sizeof(iron::WorldVertex)*sizeof(iron::Vec3),nullptr,GL_STREAM_DRAW);
        GLintptr normalsOffset=0;
        for(size_t i=0;i<batches.size();++i){
            if(batches[i].empty())continue;
            const bool smooth=i==0 || i==1 || i==3 || i==4;
            const auto& list=normals.build(batches[i],smooth);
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
        glEnable(GL_DEPTH_TEST); glUseProgram(program); glBindVertexArray(vao);
        glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,wardFinish);
        glActiveTexture(GL_TEXTURE0);
        glUniformMatrix4fv(vpLocation,1,GL_FALSE,vp.data());
        glUniform1i(dungeonLocation,lighting!=nullptr);
        glUniform3f(eyeLocation,view.pose.position.x,view.pose.position.y,view.pose.position.z);
        glUniform1i(architectureLocation,0);
        if(lighting){
            const auto& l=*lighting;
            glUniform1i(architectureLocation,1);glUniform1i(bakedCountLocation,bakedCount);
            glActiveTexture(GL_TEXTURE3);glBindTexture(GL_TEXTURE_2D_ARRAY,stoneLightmap);glActiveTexture(GL_TEXTURE0);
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
            glBindVertexArray(stoneVao);glBindTexture(GL_TEXTURE_2D,stoneTexture);
            glUniform1i(textureLocation,1);glDrawArrays(GL_TRIANGLES,0,stoneCount);
            glUniform1i(architectureLocation,0);glBindVertexArray(vao);
        }
        GLint first=0;
        for (size_t i=0;i<count.size();++i) {
            if(!count[i])continue;
            const bool spriteBatch=i==combatEffectBatch || i==playerEffectBatch;
            // Project the real contact point separately in each eye. A close weapon,
            // sleeve or resident can cover that point while a block is still possible.
            const bool overlay=i==menuBatch || i==meleeCueBatch;
            if(overlay){glDisable(GL_DEPTH_TEST);glUniform1i(dungeonLocation,0);}
            if(spriteBatch){
                glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,emissionMaps[i-combatEffectBatch]);
                glActiveTexture(GL_TEXTURE0);
            }
            glUniform1i(textureLocation,spriteBatch?2:(i==0?3:int(textures[i]!=0)));
            glBindTexture(GL_TEXTURE_2D,textures[i]);
            glDrawArrays(GL_TRIANGLES,first,count[i]);
            first+=count[i];
            if(overlay)glEnable(GL_DEPTH_TEST);
        }
    }
};
}
