// Desktop OpenGL and standalone GLES renderer. Upload the simulation once and share it across both eyes.
#pragma once
#include "dungeon_light.hpp"
#include "organic_wrap.hpp"
#include "organic_sheen.hpp"
#include "membrane_light.hpp"
#include "tissue_paint.hpp"
#include "material_response.hpp"
#include <string>
#ifndef VESPER_CONTROLS_GL_SHADERS_ONLY
#include "controls_scene.hpp"
#include "dungeon_art.hpp"
#include "looking_glass_glsl.hpp"
#include "gouraud_normals.hpp"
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
#include "mipmap_gl.hpp"
#include "relic_tga.hpp"
#include "relic_weapons.hpp"
#include <filesystem>
#include <map>
#include <stdexcept>
#include <vector>
#endif

namespace vesper::vr {
enum class OrganicShading { Gouraud, Wrap, Sheen, Reference, Damp, Membrane, Paint };

struct ControlsShaderSources {
    std::string vertex;
    std::string fragment;
};
inline ControlsShaderSources buildControlsShaderSources(bool gles,int study,int treatments) {
    const char* preamble=gles
        ? "#version 300 es\nprecision highp float;\nprecision highp int;\n"
        : "#version 330 core\n";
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
        uniform mat4 vp; uniform int painted,dungeon,architecture,firstHand;
        uniform float uRoomLightScale;
        uniform vec4 uWeather;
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
            float cn2=dot(cornerNormal,cornerNormal);
            normal=cn2>1e-12?cornerNormal*inversesqrt(cn2):vec3(0.,1.,0.);
            if(dot(normal,viewDir)<0.)normal=-normal;
            specular=vec3(0);
            #if ORGANIC_MODE
            lightMoment=vec3(0);organicEnergy=vec3(0);
            #endif
            if(material>=12.5 && material<=15.5){
                illumination=vec3(0);
                return;
            }
            if(painted==0 && architecture==0 && abs(material-16.)<.5){
                illumination=vec3(0);
                return;
            }
            if((painted==9 || painted==0) && architecture==0 && abs(material-17.)<.5){
                illumination=vec3(0);
                return;
            }
            if(dungeon==0){
                illumination=vec3(.70+.30*abs(dot(normal,normalize(vec3(-.4,.8,.5)))));
                return;
            }
            float flashScale=mix(uRoomLightScale,max(uRoomLightScale,.88),clamp(uWeather.x,0.,1.));
            illumination=dlAmbient*flashScale*(.68+.32*max(0.,normal.y));
            if(uWeather.x>.001 && abs(uWeather.y-1.)<.5 && uWeather.w>.5){
                illumination+=vec3(.45,.58,.86)*uWeather.x*(.45+.55*max(0.,normal.y));
            }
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
                float lightScale=(i<firstHand)?flashScale:1.;
                vec3 light=dlColour[i].xyz*(sourceWeight(i,world,ray)*lightScale);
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
        uniform float uMistDensity, uRoomLightScale;
        uniform vec4 uDistantFog;
        uniform vec4 uWeather;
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
            float localMist=max(0.,uMistDensity);
            if(shaftIndex<0 || localMist<=.0001)return vec3(0);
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
            float stormSurge=(abs(uWeather.y-1.)<.5)?(1.+1.8*clamp(uWeather.x,0.,1.)):1.;
            return dlColour[shaftIndex].xyz*(shaft*.22+mist*.08)*length(airRay)*min(.10,localMist*.25)*max(uRoomLightScale,.45)*stormSurge;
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
            float localMist=max(0.,uMistDensity);
            if(beamIndex<0 || localMist<=.0001)return vec3(0);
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
            // Keep volumetric glare ultra-subtle even inside damp pockets so
            // the Pilgrim Lantern illuminates cleanly instead of blinding.
            return dlColour[beamIndex].xyz*(fraction*length(ray)*localMist*.025);
        }
        uniform vec3 skinCondition;
        uniform vec4 vistaPlane[4],vistaAxis[4],seamAir[4];
        uniform vec3 seamField[16];
        uniform int firstHand;
        uniform int vistaPass,vistaCount,hideWorldText;
        uniform vec4 windowPlane[4],windowAxis[4];
        uniform float windowRise[4];
        uniform int windowPass,windowCount;
        uniform float uDesaturate;
        out vec4 frag;
        // Smooth, unmistakable bullet-time desaturation with slight cool slate tint
        // and preserved bright warm/golden weakpoint & spark pop.
        vec3 applyBulletTimeGrade(vec3 col,float amount,bool preserveWarmPop){
            float amt=clamp(amount,0.,1.);
            if(amt<=.001)return col;
            float strength=clamp(pow(amt,.68)*.92,0.,.92);
            float luma=dot(col,vec3(.2126,.7152,.0722));
            vec3 slate=vec3(luma)*vec3(.86,.94,1.06);
            float eff=strength;
            if(preserveWarmPop){
                float warmGold=clamp((min(col.r,col.g*1.15)-col.b)*2.2,0.,1.)
                              *smoothstep(.58,.92,max(col.r,col.g));
                eff*=(1.-.55*warmGold);
            }
            return clamp(mix(col,slate,eff),0.,1.);
        }
        bool rayInWindow(vec4 plane,vec4 axis,float rise){
            vec3 d=point-plane.xyz;
            float depth=dot(d,axis.xyz);
            if(depth<=.003)return false;
            vec3 across=vec3(axis.z,0.,-axis.x);
            float eyeSide=dot(plane.xyz-eye,axis.xyz);
            vec3 crossing;
            if(eyeSide>.001){
                float t=eyeSide/(eyeSide+depth);
                crossing=mix(eye,point,t)-plane.xyz;
            }else if(eyeSide>-.045){
                crossing=eye-plane.xyz;
            }else{
                return false;
            }
            float u=abs(dot(crossing,across))/max(plane.w,.001);
            if(u>1.005 || crossing.y<-.005)return false;
            float q=.5+.5*min(1.,u);
            float archH=axis.w+rise*sqrt(max(0.,1.-q*q))/.8660254;
            return crossing.y<=archH+.008;
        }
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
                        if(eyeSide>.001){
                            float t=eyeSide/(eyeSide+depth);
                            vec3 crossing=mix(eye,point,t)-plane.xyz;
                            if(t>=0. && t<first && abs(dot(crossing,across))<=plane.w &&
                               crossing.y>=-.015 && crossing.y<=axis.w){
                                owner=i;first=t;
                            }
                        }else if(eyeSide>-.045){
                            vec3 eyeRel=eye-plane.xyz;
                            if(abs(dot(eyeRel,across))<=plane.w &&
                               eyeRel.y>=-.015 && eyeRel.y<=axis.w && 0.<first){
                                owner=i;first=0.;
                            }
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
            if(windowPass!=0 && !(glow>=12.5 && glow<=15.5) && !(architecture==0 && (painted==9 || painted==0) && abs(glow-17.)<.5)){
                bool inWin=false;
                for(int i=0;i<4;++i){
                    if(i>=windowCount)break;
                    if(windowPass==1){
                        if(rayInWindow(windowPlane[i],windowAxis[i],windowRise[i])){inWin=true;break;}
                    }else if(windowPass==2+i){
                        inWin=rayInWindow(windowPlane[i],windowAxis[i],windowRise[i]);
                        break;
                    }
                }
                if((windowPass==1 && inWin) || (windowPass>=2 && !inWin))discard;
            }
            if(glow>=12.5 && glow<=15.5){
                // Dedicated volumetric light pass:
                //   glow == 13 : Directional gothic window god-ray shaft (weather & lightning reactive)
                //   glow == 14 : Crisp Saturn/PSX tight flame-core corona + subtle ember flecks (zero room haze)
                //   glow == 15 : Spectral / Return Portal / Tombstone vertical light aura
                // Immune to uRoomLightScale dark-room crushing and windowPass indoor discard.
                bool isWindowBeam=glow<13.5;
                bool isSpectralBeam=glow>14.5;
                vec3 viewVec=eye-point;
                float viewDist=length(viewVec);
                vec3 viewDir=viewVec*inversesqrt(max(viewDist*viewDist,1e-8));
                vec3 nDir=normal*inversesqrt(max(dot(normal,normal),1e-12));
                float ndotv=abs(dot(nDir,viewDir));
                vec3 beamCol=tint;
                float intensity=0.;
                float maxAlpha=.62;
                float coreBoost=0.;
                if(!isWindowBeam && !isSpectralBeam){
                    // Crisp Saturn/PSX tight flame-core corona + delicate 4-point star glint
                    // + 3 tiny rising ember flecks centered at uv = (0.5, 0.5).
                    // Zero broad milky fog skirt: steep quartic/Gaussian core drops cleanly to 0.0
                    // well before quad edges so lamps glow crisply without hazing the room.
                    vec2 p=(uv-vec2(.5))*2.;
                    float rDist=length(p);
                    if(rDist>=.88)discard;
                    float outerCut=smoothstep(.88,.48,rDist);
                    float coreTight=exp(-rDist*rDist*11.5);
                    float innerHalo=exp(-rDist*rDist*5.2)*.34;
                    // Crisp thin 4-point Saturn/PSX star glint extending cleanly past the glass cage.
                    float armH=exp(-abs(p.y)*22.)*exp(-abs(p.x)*4.8);
                    float armV=exp(-abs(p.x)*22.)*exp(-abs(p.y)*4.8);
                    float starGlint=(armH+armV)*.46*smoothstep(.76,.14,rDist);
                    // 3 tiny crisp rising warm ember flecks near the flame (continuous phase, zero seams).
                    float lampPhase=point.x*.85+point.z*1.15+point.y*.65;
                    float tFlame=mistClock*2.85714286;
                    float emberSum=0.;
                    for(int k=0;k<3;++k){
                        float fk=float(k);
                        float age=fract(tFlame*(.26+.07*fk)+lampPhase*.19+fk*.3333);
                        vec2 ePos=vec2(
                            (.18+.09*fk)*sin(age*6.2831853+lampPhase+fk*2.1),
                            .04+age*.66
                        );
                        vec2 dE=p-ePos;
                        float sparkLife=smoothstep(0.,.14,age)*smoothstep(1.,.65,age);
                        emberSum+=exp(-dot(dE,dE)*620.)*sparkLife;
                    }
                    emberSum*=smoothstep(.84,.42,rDist);
                    // Spherical-5-design isotropic view softness (6 icosahedral planes stay
                    // uniform across all 3D angles while edge-on planes vanish smoothly).
                    float viewSoft=pow(clamp(ndotv,0.,1.),2.5);
                    // Gentle near-eye comfort fade when a lantern is brought right against the VR lens.
                    float eyeFade=smoothstep(.05,.22,viewDist);
                    // Subtle living flame breathing flicker.
                    float breathe=.90+.10*sin(tFlame*4.2+lampPhase*3.1+sin(tFlame*1.9+lampPhase));
                    float coronaShape=(coreTight*.88+innerHalo+starGlint+emberSum*.72)*outerCut;
                    intensity=coronaShape*viewSoft*eyeFade*breathe*.78;
                    maxAlpha=.62;
                    coreBoost=clamp(coreTight+starGlint*.45+emberSum*.55,0.,1.);
                }else{
                    // Smooth view-angle Fresnel edge falloff removes hard polygon knife-edges
                    // on closed frustums/cylinders and softens grazing crossed planes.
                    float fresnelExp=isWindowBeam?2.75:1.80;
                    float fresnel=pow(clamp(ndotv,0.,1.),fresnelExp);
                    // Transverse cross-section softness: uv.x == 0.5 is bright core (1.0),
                    // uv.x == 0.0 / 1.0 fades smoothly to 0.0 (closed frustums pass uv.x = 0.5).
                    float crossEdge=sin(clamp(uv.x,0.,1.)*3.14159265);
                    float radial=smoothstep(0.,1.,crossEdge*crossEdge);
                    // Axial source-to-floor fade: soft entry near aperture, graceful decay to tip.
                    float axialT=clamp(uv.y,0.,1.);
                    float entryFade=smoothstep(0.,isWindowBeam?.16:.075,axialT);
                    float tailFade=pow(1.-axialT,isWindowBeam?1.55:1.30);
                    // Near-eye comfort fade so walking through a shaft in VR never blinds the player.
                    float eyeFade=smoothstep(.08,.44,viewDist);
                    // Subtle animated drifting dust motes and soft volumetric shimmer inside the shaft.
                    vec3 motePos=point*vec3(4.2,3.4,4.2)+vec3(mistClock*.18,isSpectralBeam?-mistClock*.85:mistClock*.22,-mistClock*.14);
                    float waveA=sin(motePos.x*1.7+sin(motePos.z*1.3+mistClock*.4));
                    float waveB=sin(motePos.y*2.1-cos(motePos.x*1.5-mistClock*.35));
                    float waveC=sin(motePos.z*1.9+sin(motePos.y*1.4+mistClock*.3));
                    float moteSpark=pow(clamp(.5+.5*waveA*waveB*waveC,0.,1.),6.);
                    float moteField=.84+.16*sin(point.y*3.2+mistClock*(isSpectralBeam?-3.2:.9)+point.x*1.7-point.z*1.5)+.42*moteSpark;
                    intensity=fresnel*radial*entryFade*tailFade*eyeFade*moteField;
                    if(isWindowBeam){
                        // Calibrated for multi-layer additive window shafts (outer sheath + inner core
                        // + crossed ribbons) so stained glass, jagged shards & skyline stay crisp behind rays.
                        float weatherBoost=(uWeather.y<.5)?1.02:(abs(uWeather.y-1.)<.5?(.82+.68*clamp(uWeather.x,0.,1.)):.96);
                        if(abs(uWeather.y-1.)<.5 && uWeather.x>.001){
                            beamCol=mix(beamCol,vec3(.82,.92,1.),clamp(uWeather.x*.75,0.,1.));
                        }
                        intensity*=weatherBoost*.14;
                        maxAlpha=.20;
                    }else{
                        float band=.78+.22*sin(axialT*18.849556-mistClock*4.6+point.x*2.4+point.z*2.4);
                        intensity*=band*.44;
                        maxAlpha=.36;
                    }
                }
                float distSoft=exp(-max(0.,viewDist-14.)*.06);
                float alpha=clamp(intensity*distSoft,0.,maxAlpha);
                if(alpha<.004)discard;
                vec3 coronaCol=mix(beamCol,vec3(1.,.96,.84),clamp(coreBoost*.58,0.,.58));
                vec3 litBeam=isWindowBeam
                    ? beamCol*(.55+.35*intensity)
                    : (isSpectralBeam ? beamCol*(.66+.55*intensity) : coronaCol*(.94+.42*coreBoost));
                vec3 display=applyBulletTimeGrade(pow(clamp(litBeam,0.,1.),vec3(1./2.2)),uDesaturate*.75,true);
                frag=vec4(display,alpha);
                return;
            }
            if(architecture==0 && (painted==9 || painted==0) && abs(glow-17.)<.5){
                // Pronounced single-eye expanding crimson anime/JRPG star flare for enemy melee telegraphs.
                // Rendered in the unlit additive volumetricBatch pass (SRC_ALPHA, ONE, glDepthMask(GL_FALSE)):
                //   - Intense pinpoint scarlet-hot core + razor-sharp tapering horizontal & vertical spikes
                //     + delicate 45-deg diagonal glint ticks centered at uv = (0.5, 0.5).
                //   - Smooth taper to zero before quad edges (no edge clipping, no circular ring,
                //     no milky room haze, no fire embers).
                //   - Crisp anime sparkle shimmer from mistClock; peak opacity up to 0.88 scaled cleanly
                //     by vertex color intensity so early windup starts subtle and peaks in the parry window.
                vec2 p=(uv-vec2(.5))*2.;
                float dx=p.x;
                float dy=p.y;
                float r2=dx*dx+dy*dy;
                float r=sqrt(r2);
                if(r>=.98)discard;
                float outerCut=smoothstep(.98,.72,r);
                float tGlint=mistClock*2.85714286;
                float phase=point.x*1.7+point.y*2.3+point.z*1.3;
                float flashWave=.5+.5*sin(tGlint*18.5+phase);
                float flashSnap=flashWave*flashWave*flashWave;
                float shimmer=.88+.18*flashSnap;
                float diagAng=.055*sin(tGlint*15.0+phase);
                float ca=cos(diagAng);
                float sa=sin(diagAng);
                vec2 dp=vec2(dx*ca-dy*sa,dx*sa+dy*ca);
                float d1=abs(dp.x+dp.y)*.70710678;
                float d2=abs(dp.x-dp.y)*.70710678;
                float core=exp(-r2*55.0);
                float streakH=exp(-dy*dy*320.0-dx*dx*2.4)*1.15;
                float streakV=exp(-dx*dx*320.0-dy*dy*3.6)*.92;
                float diag1=exp(-d1*d1*420.0-d2*d2*18.0)*.42;
                float diag2=exp(-d2*d2*420.0-d1*d1*18.0)*.42;
                float diagSpark=.88+.24*flashSnap;
                float shape=(core*1.10+streakH+streakV+(diag1+diag2)*diagSpark)*outerCut;
                float starMask=clamp(shape,0.,1.);
                float tintStrength=clamp(max(tint.r,max(tint.g,tint.b)),0.,1.);
                vec3 baseHue=tintStrength>1e-4?(tint/tintStrength):vec3(1.0,.08,.06);
                float viewDist=length(eye-point);
                float eyeFade=smoothstep(.06,.22,viewDist);
                float distSoft=exp(-max(0.,viewDist-12.)*.15);
                float alpha=clamp(starMask*shimmer*tintStrength*eyeFade*distSoft*.88,0.,.88);
                if(alpha<.004)discard;
                vec3 armCrimson=vec3(baseHue.r,baseHue.g*.58,baseHue.b*.52);
                vec3 midCrimson=baseHue;
                vec3 pinholeCol=vec3(1.0,.58,.44);
                float innerBlend=clamp(core*.65+max(streakH,streakV)*.35,0.,1.);
                float pinhole=smoothstep(.65,.96,core);
                vec3 glintCol=mix(armCrimson,midCrimson,innerBlend);
                glintCol=mix(glintCol,pinholeCol,pinhole)*(.86+.26*core);
                vec3 display=applyBulletTimeGrade(pow(clamp(glintCol,0.,1.),vec3(1./2.2)),uDesaturate*.28,true);
                frag=vec4(display,alpha);
                return;
            }
            if(architecture==0 && painted==0 && abs(glow-16.)<.5){
                // Rich, organic, bloody pulsating directional wound-like scar/gash guide
                // for surgical dismemberment (drawn with standard alpha blend):
                //   uv.x (u in [0, 1]) : strict cut direction from entry (0) -> exit (1)
                //   uv.y (v in [0, 1]) : transverse across scar width (0.5 = central incision cleft)
                //   tint               : arterial blood-crimson wound tint (or viridian when bile-softened)
                float u=clamp(uv.x,0.,1.);
                float vSigned=(uv.y-.5)*2.;
                float taperProd=smoothstep(0.,.17,u)*smoothstep(1.,.79,u);
                if(taperProd<=1e-4)discard;
                float endTaper=pow(taperProd,.68);
                float tSec=mistClock*2.85714286;
                // Organic meandering scar fissure & uneven bruised tissue edges (zero flat solid bar).
                float wobble=.14*sin(u*12.56637+.7)+.075*sin(u*28.27433-1.4);
                float tissueRough=.84+.16*sin(u*37.7+vSigned*3.1)*cos(u*19.3-vSigned*2.4);
                float dRaw=vSigned-wobble*endTaper;
                float halfWidth=max(.04,endTaper*tissueRough*.86);
                float dNorm=abs(dRaw)/halfWidth;
                if(dNorm>=1.)discard;
                float outerFeather=pow(max(0.,1.-dNorm),1.65);
                float cleft=exp(-dNorm*dNorm*7.8)*endTaper;
                float wetSheen=exp(-dNorm*dNorm*22.)*endTaper;
                float grain=.88+.12*sin(u*62.83185+dRaw*14.);
                // Slow biological lub-dub heartbeat pulsation (~48 BPM, seamless across mistClock wrap).
                float beatPhase=fract(tSec*.79577472);
                float dLub=(beatPhase-.16)/.085;
                float lub=exp(-dLub*dLub);
                float dDub=(beatPhase-.34)/.10;
                float dub=.60*exp(-dDub*dDub);
                float breath=.5+.5*sin(tSec*1.5);
                float heartbeat=clamp(.14*breath+.86*max(lub,dub),0.,1.);
                // Vivid travelling crimson cut-direction pulse moving strictly from u=0 (entry) -> u=1 (exit).
                float flowHead=fract(tSec*.63661977);
                float lag=fract(flowHead-u);
                float flowSheen=smoothstep(0.,.045,lag)*exp(-lag*4.8)*endTaper;
                // Crisp dark-red / scarlet directional suture & cut-flow chevrons (>>>) along +u.
                float chevCoord=fract(u*5.5-abs(dRaw)*.65);
                float chevLine=(1.-smoothstep(.045,.145,abs(chevCoord-.5)))
                              *smoothstep(.07,.22,abs(dRaw))
                              *smoothstep(.90,.38,dNorm)
                              *smoothstep(.07,.19,u)*smoothstep(.95,.78,u);
                // Directional wet-crimson exit accent near u=0.84 so frozen frames clearly read cut flow.
                float dExit=(u-.84)/.072;
                float exitAccent=exp(-dExit*dExit)*exp(-dNorm*dNorm*5.5)*.62;
                // Deep arterial blood-crimson outer tissue bruise (0.55, 0.03, 0.03) pulsing up to
                // vivid luminous wet-blood scarlet/vermilion core (1.0, 0.14, 0.09) at Phase A peak,
                // relaxing to a fainter dark-crimson smoldering wound at Phase B trough.
                float isBile=step(tint.x*1.1,tint.y);
                vec3 bruiseBase=mix(vec3(.55,.03,.03),tint*vec3(.35,.55,.28),isBile);
                vec3 smolderCore=mix(vec3(.58,.04,.035),tint*vec3(.38,.68,.30),isBile);
                vec3 peakCore=mix(vec3(1.0,.14,.09),tint*vec3(.75,1.25,.65),isBile);
                vec3 pulseBlood=mix(vec3(1.0,.22,.12),vec3(.65,1.0,.48),isBile);
                vec3 darkWound=bruiseBase*mix(.50,1.0,heartbeat);
                vec3 rawCore=mix(smolderCore,peakCore,heartbeat);
                vec3 scarCol=mix(darkWound,rawCore,clamp(cleft*.88+.12,0.,1.));
                scarCol=mix(scarCol,pulseBlood,clamp(wetSheen*.36*heartbeat+chevLine*.48+flowSheen*.76+exitAccent*.52,0.,.92));
                scarCol*=grain;
                // Readable against shadowed dungeon enemies: ~0.72..0.80 peak alpha at heartbeat peak (Phase A),
                // dropping cleanly to ~0.28..0.34 at heartbeat trough (Phase B) for unmistakable lub-dub pulse.
                float bodyAlpha=(outerFeather*.22+cleft*.28)*mix(.62,1.46,heartbeat);
                float dirAlpha=(chevLine*.18+flowSheen*.28+exitAccent*.14)*mix(.50,1.35,heartbeat);
                float alphaCap=mix(.34,.80,heartbeat);
                float alpha=clamp((bodyAlpha+dirAlpha)*endTaper,0.,alphaCap);
                if(alpha<.012)discard;
                vec3 display=applyBulletTimeGrade(pow(clamp(scarCol,0.,1.),vec3(1./2.2)),uDesaturate*.35,true);
                frag=vec4(display,alpha);
                return;
            }
            if(architecture!=0 && abs(glow-9.)<.5){
                // Subtle atmospheric electrical charge suspended in gravity-shifted air:
                // delicate crackling pale-blue/teal micro-arcs and drifting ionized motes.
                float phase=uv.x*6.2831853;
                float cell=floor(point.x*3.1)+floor(point.y*3.7)*13.+floor(point.z*3.1)*29.;
                float t=mistClock*12.+phase+cell*1.17;
                float wave=.5+.5*sin(t);
                float crackle=pow(max(0.,sin(t*2.1+sin(t*.73)*2.1)),5.);
                float sparkle=.36+.28*wave+.78*crackle;
                float distFade=exp(-length(point-eye)*.08);
                vec3 charge=tint*sparkle*distFade;
                vec3 display=applyBulletTimeGrade(pow(clamp(charge,0.,1.),vec3(1./2.2)),uDesaturate*.70,false);
                frag=vec4(display,clamp((.24+.48*crackle+.14*wave)*distFade,0.,.88));
                return;
            }
            if(architecture!=0 && abs(glow-10.)<.5){
                // Active forked sky lightning bolt (RainyStorm only, flashes on strike).
                if(uWeather.x<=.02 || abs(uWeather.y-1.)>.5)discard;
                float boltParity=step(.5,uv.x);
                float strikeParity=mod(floor(uWeather.z+.5),2.);
                if(abs(boltParity-strikeParity)>.25)discard;
                float core=step(.5,uv.y);
                float alpha=clamp(uWeather.x*(core>.5?1.35:.62),0.,1.);
                vec3 boltCol=mix(vec3(.56,.78,1.),vec3(1.,1.,1.),core)*(core>.5?(1.25+1.65*uWeather.x):(.68+.95*uWeather.x));
                vec3 display=applyBulletTimeGrade(pow(clamp(boltCol,0.,1.),vec3(1./2.2)),uDesaturate*.60,false);
                frag=vec4(display,alpha);
                return;
            }
            if(architecture!=0 && abs(glow-11.)<.5){
                // Fine high-altitude multi-layer slanting rain needles (RainyStorm only, brightens on lightning flash).
                if(abs(uWeather.y-1.)>.5)discard;
                float ringPhase=tint.r*37.;
                float lane1=uv.x*56.+ringPhase;
                float colId1=floor(lane1);
                float h1=fract(sin(colId1*127.1+31.7)*43758.5453);
                float h2=fract(sin(colId1*269.5+18.3)*43758.5453);
                float yCoord1=uv.y*(18.+10.*h2)+mistClock*(9.5+6.5*h1)+h1*17.3;
                float dropY1=fract(yCoord1);
                float cellY1=floor(yCoord1);
                float gate1=step(.30,fract(sin(colId1*91.7+cellY1*43.3)*43758.5453));
                float jitter1=(fract(sin(colId1*53.1+cellY1*19.7)*43758.5453)-.5)*.48;
                float streak1=smoothstep(0.,.045,dropY1)*(1.-smoothstep(.18,.44,dropY1));
                float thin1=1.-smoothstep(.022,.075,abs(fract(lane1)-.5-jitter1));

                float lane2=uv.x*92.+ringPhase*1.7+13.7;
                float colId2=floor(lane2);
                float h3=fract(sin(colId2*193.3+47.1)*43758.5453);
                float h4=fract(sin(colId2*311.7+11.9)*43758.5453);
                float yCoord2=uv.y*(26.+12.*h4)+mistClock*(12.5+7.5*h3)+h3*29.1;
                float dropY2=fract(yCoord2);
                float cellY2=floor(yCoord2);
                float gate2=step(.38,fract(sin(colId2*71.3+cellY2*59.1)*43758.5453));
                float jitter2=(fract(sin(colId2*37.9+cellY2*23.3)*43758.5453)-.5)*.44;
                float streak2=smoothstep(0.,.04,dropY2)*(1.-smoothstep(.16,.38,dropY2));
                float thin2=1.-smoothstep(.020,.072,abs(fract(lane2)-.5-jitter2));

                float vFade=smoothstep(0.,.06,uv.y)*smoothstep(1.,.78,uv.y);
                float rain=clamp(streak1*thin1*gate1+.52*streak2*thin2*gate2,0.,1.);
                float alpha=rain*vFade*(.30+.44*uWeather.x);
                if(alpha<.025)discard;
                vec3 rainCol=mix(tint,vec3(.86,.93,1.),clamp(.15+uWeather.x*.95,0.,1.));
                vec3 display=applyBulletTimeGrade(pow(clamp(rainCol,0.,1.),vec3(1./2.2)),uDesaturate*.75,false);
                frag=vec4(display,clamp(alpha,0.,.72));
                return;
            }
            if(architecture!=0 && abs(glow-12.)<.5){
                // Soft atmospheric horizon mist veil (MistyDay only).
                if(uWeather.y>.5)discard;
                float vFade=smoothstep(0.,.22,uv.y)*(1.-smoothstep(.45,1.,uv.y));
                float drift=.85+.15*sin(uv.x*18.849556+mistClock*.75+uv.y*4.);
                float alpha=vFade*drift*.38;
                if(alpha<.02)discard;
                vec3 display=applyBulletTimeGrade(pow(clamp(tint,0.,1.),vec3(1./2.2)),uDesaturate*.70,false);
                frag=vec4(display,clamp(alpha,0.,.62));
                return;
            }
            if(glow<0.){
                if(hideWorldText!=0)discard;
                if(architecture!=0 && gl_FrontFacing)discard;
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
                vec3 spectral=applyBulletTimeGrade(tint*(.85+.40*rib)*shimmer,uDesaturate*.70,false);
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
                vec3 fxColor=applyBulletTimeGrade(texel.rgb*tint,uDesaturate,true);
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
            float flashScale=mix(uRoomLightScale,max(uRoomLightScale,.88),clamp(uWeather.x,0.,1.));
            float emissionScale=uWeather.w>.5?1.:flashScale;
            float emission=sprite?glow*texture(emissionAtlas,uv).r:
                glow==3.0?(architecture!=0?texture(emissionAtlas,uv).r*emissionScale:1.):0.;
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
                    for(int c=0;c<3;++c)if(base+c<bakedCount)energy+=weights[c]*stoneFacing[base/3][c]*dlColour[base+c].xyz*flashScale;
                }
                // The two charts share four fixture samples on the opening.
                // Fade to this field before adding the head-tracked lamps.
                // Narrow moving cones can fall entirely inside a long wall triangle.
                for(int i=bakedCount;i<firstHand;++i){
                    vec3 ray;
                    float weight=sourceWeight(i,point,ray);
                    energy+=dlColour[i].xyz*(weight*stoneFacing[i/3][i%3]*flashScale);
                }
                if(seam>0.){
                    vec3 sill=mix(seamField[seamIndex*4+0],seamField[seamIndex*4+1],probeUV.x);
                    vec3 lintel=mix(seamField[seamIndex*4+2],seamField[seamIndex*4+3],probeUV.x);
                    energy=mix(energy,mix(sill,lintel,probeUV.y)*flashScale*(.68+.32*max(0.,normalize(normal).y)),seam);
                }
                for(int i=firstHand;i<dlCount;++i){
                    vec3 ray;
                    float weight=sourceWeight(i,point,ray);
                    float facing=mix(stoneFacing[i/3][i%3],diffuseFacing(normalize(normal),ray),seam);
                    energy+=dlColour[i].xyz*(weight*facing);
                }
            }
            vec3 lit=surface*(energy+emission);
            if(dungeon!=0 && uWeather.w>.5){
                vec3 toPt=point-eye;
                float dist=length(toPt);
                vec3 skyDir=toPt*inversesqrt(max(dist*dist,1e-8));
                if(abs(uWeather.y-1.)<.5 && uWeather.x>.001){
                    // RainyStorm sheet-lightning cloud flash & cool-white skyline surge.
                    float elev=clamp(skyDir.y*1.5+.28,0.,1.);
                    float flashAz=uWeather.z*1.5707963+.45;
                    vec2 horiz=skyDir.xz;
                    float hLen=length(horiz);
                    vec2 hDir=hLen>1e-4?horiz/hLen:vec2(1.,0.);
                    float dirGlow=.58+.42*max(0.,dot(hDir,vec2(cos(flashAz),sin(flashAz))));
                    if(abs(glow-3.)<.5){
                        lit+=vec3(.50,.66,.95)*uWeather.x*(.48+.72*elev)*dirGlow;
                    }else{
                        lit+=surface*vec3(.78,.94,1.25)*uWeather.x*(.45+.55*dirGlow);
                    }
                }else if(uWeather.y<.5){
                    // MistyDay atmospheric horizon haze shrouding mid and far gothic spires.
                    float mistT=clamp((dist-5.5)/24.,0.,.74);
                    float horizonBand=1.-smoothstep(.16,.60,skyDir.y);
                    vec3 dayMist=vec3(.58,.64,.70);
                    lit=mix(lit,dayMist,mistT*(.32+.68*horizonBand));
                }
            }
            if((pistol || (painted>=3 && painted<=5 && glow<16.)) && dungeon!=0){
                vec2 finish=pistol?textureGrad(pistolORM,pistolUV(uv,glow),
                                  dFdx(uv)*pistolUvScale(),dFdy(uv)*pistolUvScale()).gb:texture(surfaceORM,uv).gb;
                lit+=specular*mix(vec3(.075),surface,finish.y);
                vec3 viewDir=normalize(eye-point);
                vec3 reflected=reflect(-viewDir,normalize(normal));
                float fresnel=pow(1.-max(dot(normalize(normal),viewDir),0.),5.);
                vec3 f0=mix(vec3(.04),surface,finish.y);
                lit+=probeReflection(reflected,finish.x)*mix(f0,vec3(1.),fresnel)*(.35*(1.-.65*finish.x))*uRoomLightScale;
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
                float localMist=max(0.,uMistDensity);
                // Dry rooms (uMistDensity == 0) have ZERO mist, ZERO fog washout,
                // and ZERO volumetric lantern glare so the Pilgrim Lantern cuts crisp clear air.
                // Rare damp/flooded pockets (uMistDensity > 0) keep subtle floor-hugging mist.
                if(localMist>.0001){
                    vec3 ray=point-eye;
                    float dist=length(ray);
                    float base=mix(fogBase,vistaPlane[seamIndex].y,seam);
                    float opticalDepth=localMist*(.04+.14*lowMist(base))*dist;
                    vec3 fogTint=mix(dlFog,seamAir[seamIndex].rgb,seam)*clamp(uRoomLightScale,.02,1.25);
                    vec3 mistColor=mix(fogTint,max(fogTint,vec3(.04,.06,.08)*clamp(uRoomLightScale,.02,1.0)),
                                       clamp(localMist*1.8,0.,1.));
                    lit=mix(mistColor,lit,exp(-opticalDepth))
                        +windowAir(ray)+beamAir(ray);
                }
                // Atmospheric distant fog-of-war: immediate adjacent rooms stay
                // crisp and clear while distant multi-hop vistas smoothly shroud
                // into dark dungeon mist instead of ending at a sudden black wall.
                if(uDistantFog.w>.5){
                    float dist=length(point-eye);
                    float farDist=max(0.,dist-uDistantFog.x);
                    if(farDist>0.){
                        float haze=(1.-exp(-farDist*uDistantFog.y))*uDistantFog.z;
                        vec3 baseFog=mix(dlFog,seamAir[seamIndex].rgb,seam);
                        vec3 mistTone=max(baseFog*1.55,vec3(.018,.024,.034))*clamp(uRoomLightScale,.22,1.15);
                        lit=mix(lit,mistTone,haze);
                    }
                }
            }
            vec3 display=applyBulletTimeGrade(pow(clamp(lit,0.,1.),vec3(1./2.2)),uDesaturate,true);
            // RGB555 output with ordered dithering in display space.
            const int bayer[16]=int[16](0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5);
            ivec2 pixel=ivec2(gl_FragCoord.xy)&ivec2(3);
            float threshold=(float(bayer[pixel.y*4+pixel.x])+.5)/16.;
            frag=vec4(floor(display*31.+threshold)/31.,sprite?texel.a:1.);
        })";
    return {vertex,fragment};
}

#ifndef VESPER_CONTROLS_GL_SHADERS_ONLY
class ControlsGL {
    GLuint program{}, vao{}, buffer{};
    // Slots match ControlsScene::batches. A zero texture selects flat vertex colour.
    std::array<GLuint,std::tuple_size_v<SceneBatches>> textures{};
    std::array<GLsizei,std::tuple_size_v<SceneBatches>> count{};
    struct RelicDraw { GLuint texture; GLint first; GLsizei count; bool isPlayer=false; int vistaDestination=-1; };
    std::map<std::string,GLuint> relicTextures;
    std::vector<RelicDraw> relicDraws;
    float worldDesaturate=0.f;
    float mistDensity=0.f;
    float roomLightScale=1.f;
    float distantFogStart=DistantFogConfig::startDist;
    float distantFogRate=DistantFogConfig::falloffRate;
    float distantFogMax=DistantFogConfig::maxOpacity;
    float worldRollAngle=0.f;
    iron::Vec3 worldRollAxis{0.f,0.f,-1.f};
    iron::Vec3 worldRollAnchor{};
    GLint desaturateLocation{-1};
    GLint mistDensityLocation{-1}, roomLightScaleLocation{-1}, distantFogLocation{-1}, weatherLocation{-1};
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
    GLsizei stoneCount=0,stoneSolidCount=0,electricCount=0,windowSkyCount=0,volumetricCount=0;
    GLint electricStart=0,beyondElectricStart=0,windowSkyStart=0,volumetricStart=0,beyondVolumetricStart=0;
    std::vector<GateVista> vistas;
    std::vector<WindowPortal> windowPortals;
    static constexpr int maxVistas=4; // entry, exit, branch, crossroad
    static constexpr int maxWindowPortals=4;
    iron::Vec3 skinCondition{};
    GLint skinConditionLocation{};
    GLint gatePlane{},gateAxis{},gatePass{},gateCount{},seamFixed{},seamFog{},handStart{};
    GLint winPlane{},winAxis{},winRise{},winPass{},winCount{};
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
            allowed("prototypes/psx_backpack_pickups") || allowed("prototypes/psx_decorations") ||
            allowed("prototypes/psx_boss_roster") || allowed("prototypes/psx_city_decor") ||
            allowed("prototypes/psx_player_arms") || allowed("prototypes/psx_holsters");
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
    using ShaderSources = ControlsShaderSources;
    static ShaderSources buildShaderSources(bool gles,int study,int treatments) {
        return buildControlsShaderSources(gles,study,treatments);
    }
    explicit ControlsGL(const std::filesystem::path& root,OrganicShading mode=OrganicShading::Gouraud):root(root) {
#ifdef __ANDROID__
        constexpr bool kUseGles=true;
        constexpr char preamble[]="#version 300 es\nprecision highp float;\nprecision highp int;\n";
#else
        constexpr bool kUseGles=false;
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
        const auto sources=buildShaderSources(kUseGles,study,treatments);
        const auto vs=shader(GL_VERTEX_SHADER,sources.vertex.c_str());
        const auto fs=shader(GL_FRAGMENT_SHADER,sources.fragment.c_str());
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
        winPlane=glGetUniformLocation(program,"windowPlane");
        winAxis=glGetUniformLocation(program,"windowAxis");
        winRise=glGetUniformLocation(program,"windowRise");
        winCount=glGetUniformLocation(program,"windowCount");
        winPass=glGetUniformLocation(program,"windowPass");
        hideInscriptions=glGetUniformLocation(program,"hideWorldText");
        desaturateLocation=glGetUniformLocation(program,"uDesaturate");
        mistDensityLocation=glGetUniformLocation(program,"uMistDensity");
        roomLightScaleLocation=glGetUniformLocation(program,"uRoomLightScale");
        distantFogLocation=glGetUniformLocation(program,"uDistantFog");
        weatherLocation=glGetUniformLocation(program,"uWeather");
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
    void setMistDensity(float density) noexcept {
        mistDensity=std::clamp(density,0.f,1.5f);
    }
    float getMistDensity() const noexcept { return mistDensity; }
    void setRoomLightScale(float scale) noexcept {
        roomLightScale=std::clamp(scale,0.02f,2.0f);
    }
    float getRoomLightScale() const noexcept { return roomLightScale; }
    void setWorldDesaturate(float amount) noexcept {
        worldDesaturate=std::clamp(amount,0.f,1.f);
    }
    float getWorldDesaturate() const noexcept { return worldDesaturate; }
    struct DistantFogParams { float startDist, falloffRate, maxOpacity; };
    DistantFogParams distantFogParams() const noexcept {
        return {distantFogStart, distantFogRate, distantFogMax};
    }
    void setDistantFog(float startDist, float falloffRate, float maxOpacity) noexcept {
        distantFogStart=std::clamp(startDist,1.0f,24.0f);
        distantFogRate=std::clamp(falloffRate,0.0f,1.5f);
        distantFogMax=std::clamp(maxOpacity,0.0f,0.95f);
    }
    void uploadSingleMesh(const iron::WorldMesh& mesh,const DungeonLighting* modelLights=nullptr){
        uploadSingleMesh(mesh,modelLights,modelLights?wardBatch:flatBatch);
    }
    void uploadSingleMesh(const iron::WorldMesh& mesh,const DungeonLighting* modelLights,size_t batch){
        relicDraws.clear();
        mirror.reset();vistas.clear();windowPortals.clear();windowSkyCount=0;volumetricCount=0;skinCondition={};menuOpen=false;worldRollAngle=0.f;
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
        relicDraws.clear();mirror.reset();vistas.clear();windowPortals.clear();windowSkyCount=0;volumetricCount=0;skinCondition={};menuOpen=false;worldRollAngle=0.f;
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
        mirror.reset();vistas.clear();windowPortals.clear();windowSkyCount=0;volumetricCount=0;skinCondition={};menuOpen=false;worldRollAngle=0.f;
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
        {
            const float rawDesat=std::clamp(scene.worldDesaturate(),0.f,1.f);
            const float timeSlow=std::clamp((1.f-scene.worldTimeScale())/.65f,0.f,1.f);
            const float btFloor=scene.bulletTimeActive()?std::max(.62f,timeSlow*.85f):0.f;
            worldDesaturate=std::clamp(std::max(rawDesat,btFloor),0.f,1.f);
        }
        worldRollAngle=scene.gravityWorldRollRad();
        worldRollAxis=scene.gravityWorldRollAxis();
        worldRollAnchor=scene.gravityWorldRollAnchor();
        const auto& batches=scene.batches();
        lighting=scene.lighting();
        if(lighting && revision!=scene.geometryRevision()) {
            const auto& mesh=*scene.architecture();
            if(!stoneTexture){
                glGenTextures(1,&stoneTexture);atlas(stoneTexture,root/"textures/dungeon_detail.png");
                glGenTextures(1,&stoneEmission);atlas(stoneEmission,root/"textures/dungeon_emission.png",true);
            }
            const auto& other=scene.architectureArt()->beyond;
            const auto& elec=scene.architectureArt()->electricAir;
            const auto& otherElec=scene.architectureArt()->beyondElectric;
            const auto& winSky=scene.architectureArt()->windowSky;
            static const iron::WorldMesh emptyVolumetric;
            const iron::WorldMesh* volPtr=&emptyVolumetric;
            const iron::WorldMesh* beyondVolPtr=&emptyVolumetric;
            if constexpr (requires(const DungeonArt& a){ a.volumetric; a.beyondVolumetric; }){
                volPtr=&scene.architectureArt()->volumetric;
                beyondVolPtr=&scene.architectureArt()->beyondVolumetric;
            }
            const auto& vol=*volPtr;
            const auto& otherVol=*beyondVolPtr;
            vistas=scene.architectureArt()->vistas;
            windowPortals=scene.architectureArt()->windowPortals;
            auto uploadSeven=[](GLuint buffer,const auto& a,const auto& b,const auto& c,const auto& d,
                                const auto& e,const auto& f,const auto& g){
                using Value=typename std::decay_t<decltype(a)>::value_type;
                const auto ba=a.size()*sizeof(Value),bb=b.size()*sizeof(Value),
                           bc=c.size()*sizeof(Value),bd=d.size()*sizeof(Value),
                           be=e.size()*sizeof(Value),bf=f.size()*sizeof(Value),
                           bg=g.size()*sizeof(Value);
                glBindBuffer(GL_ARRAY_BUFFER,buffer);
                glBufferData(GL_ARRAY_BUFFER,ba+bb+bc+bd+be+bf+bg,nullptr,GL_STATIC_DRAW);
                GLintptr off=0;
                auto sub=[&](const auto& src,size_t bytes){
                    if(bytes)glBufferSubData(GL_ARRAY_BUFFER,off,bytes,src.data());
                    off+=GLintptr(bytes);
                };
                sub(a,ba);sub(b,bb);sub(c,bc);sub(d,bd);sub(e,be);sub(f,bf);sub(g,bg);
            };
            uploadSeven(stoneBuffer,mesh,other,elec,otherElec,winSky,vol,otherVol);
            // Build each normal vector sequentially into its own copy because
            // GouraudNormals::build() reuses a single internal vector (avoids
            // C++ argument-evaluation-order aliasing on ARM64 Clang / Quest 3!).
            const auto localNormals=normals.build(mesh,true);
            const auto beyondNormals=normals.build(other,true);
            const auto elecNormals=normals.build(elec,false);
            const auto beyondElecNormals=normals.build(otherElec,false);
            const auto winSkyNormals=normals.build(winSky,true);
            const auto volNormals=normals.build(vol,true);
            const auto beyondVolNormals=normals.build(otherVol,true);
            uploadSeven(stoneNormals,localNormals,beyondNormals,elecNormals,beyondElecNormals,
                        winSkyNormals,volNormals,beyondVolNormals);
            baker.submit(scene.geometryRevision(),mesh,scene.architectureFixtures());
            glBindVertexArray(stoneVao);
            glDisableVertexAttribArray(5);
            bakedCount=0;
            stoneCount=GLsizei(mesh.size());
            const size_t skyOff=scene.architectureArt()->outdoorSkyStart;
            stoneSolidCount=(skyOff>0 && skyOff<=mesh.size())?GLsizei(skyOff):stoneCount;
            electricStart=GLint(mesh.size()+other.size());
            electricCount=GLsizei(elec.size());
            beyondElectricStart=electricStart+electricCount;
            windowSkyStart=beyondElectricStart+GLint(otherElec.size());
            windowSkyCount=GLsizei(winSky.size());
            volumetricStart=windowSkyStart+windowSkyCount;
            volumetricCount=GLsizei(vol.size());
            beyondVolumetricStart=volumetricStart+volumetricCount;
            revision=scene.geometryRevision();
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
        const auto vistaRelics=scene.vistaRelicBatches();
        for(const auto& [skin,mesh]:scene.relicBatches())bytes+=mesh.size()*sizeof(iron::WorldVertex);
        for(const auto& vr:vistaRelics)bytes+=vr.mesh->size()*sizeof(iron::WorldVertex);
        glBindBuffer(GL_ARRAY_BUFFER,buffer);
        glBufferData(GL_ARRAY_BUFFER,bytes,nullptr,GL_STREAM_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER,normalsBuffer);
        glBufferData(GL_ARRAY_BUFFER,bytes/sizeof(iron::WorldVertex)*sizeof(iron::Vec3),nullptr,GL_STREAM_DRAW);
        GLintptr normalsOffset=0;
        for(size_t i=0;i<batches.size();++i){
            if(batches[i].empty())continue;
            const bool smooth=i<=sackBatch || i==playerHeldBatch || i>playerHeldBatch;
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
        for(const auto& vr:vistaRelics){
            if(vr.normals->size()!=vr.mesh->size())throw std::runtime_error("Vista relic normal count mismatch: "+vr.skin);
            const auto size=vr.normals->size()*sizeof(iron::Vec3);
            glBufferSubData(GL_ARRAY_BUFFER,normalsOffset,size,vr.normals->data());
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
                skin.starts_with("prototypes/psx_decorations/") ||
                skin.starts_with("prototypes/psx_boss_roster/") ||
                skin.starts_with("prototypes/psx_city_decor/") ||
                skin.find("chest_")!=std::string::npos || skin.find("mimic_")!=std::string::npos;
            relicDraws.push_back({relicTexture(skin),GLint(offset/sizeof(iron::WorldVertex)),GLsizei(mesh.size()),!isWorldRelic,-1});
            offset+=size;
        }
        for(const auto& vr:vistaRelics){
            const auto size=vr.mesh->size()*sizeof(iron::WorldVertex);
            glBufferSubData(GL_ARRAY_BUFFER,offset,size,vr.mesh->data());
            relicDraws.push_back({relicTexture(vr.skin),GLint(offset/sizeof(iron::WorldVertex)),GLsizei(vr.mesh->size()),false,vr.destination});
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
        const iron::Vec3 playerEye{view.pose.position.x,view.pose.position.y,view.pose.position.z};
        const bool hasWorldRoll=lighting!=nullptr && std::abs(worldRollAngle)>1e-4f;
        auto vpWorld=vp;
        iron::Vec3 worldEye=playerEye;
        if(hasWorldRoll){
            const auto q=hands::axisAngle(iron::unit(worldRollAxis,{0.f,0.f,-1.f}),worldRollAngle);
            const auto t=worldRollAnchor-iron::rotate(q,worldRollAnchor);
            const XrPosef rollPose{{q.x,q.y,q.z,q.w},{t.x,t.y,t.z}};
            vpWorld=avp::multiply(vp,avp::poseMatrix(rollPose));
            worldEye=worldRollAnchor+iron::rotate(hands::inverse(q),playerEye-worldRollAnchor);
        }
        auto setCamera=[&](bool playerSpace){
            const auto& m=playerSpace?vp:vpWorld;
            const auto& e=playerSpace?playerEye:worldEye;
            glUniformMatrix4fv(vpLocation,1,GL_FALSE,m.data());
            glUniform3f(eyeLocation,e.x,e.y,e.z);
        };
        glViewport(0,0,w,h);
        if(lighting){
            const float lightTint=std::clamp(roomLightScale,.02f,1.25f);
            auto c=lighting->fogColor*lightTint;
            float cr=std::pow(std::clamp(c.x,0.f,1.f),1.f/2.2f);
            float cg=std::pow(std::clamp(c.y,0.f,1.f),1.f/2.2f);
            float cb=std::pow(std::clamp(c.z,0.f,1.f),1.f/2.2f);
            if(worldDesaturate>.001f){
                const float strength=std::clamp(std::pow(worldDesaturate,.68f)*.92f,0.f,.92f);
                const float luma=.2126f*cr+.7152f*cg+.0722f*cb;
                cr=std::clamp(cr+(luma*.86f-cr)*strength,0.f,1.f);
                cg=std::clamp(cg+(luma*.94f-cg)*strength,0.f,1.f);
                cb=std::clamp(cb+(luma*1.06f-cb)*strength,0.f,1.f);
            }
            glClearColor(cr,cg,cb,1);
        }else glClearColor(.045f,.052f,.060f,1.f);
        glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
        glEnable(GL_DEPTH_TEST); glUseProgram(program); glBindVertexArray(vao);
        glUniform1i(hideInscriptions,menuOpen);
        glUniform1f(desaturateLocation,worldDesaturate);
        glUniform1f(mistDensityLocation,mistDensity);
        glUniform1f(roomLightScaleLocation,roomLightScale);
        glUniform4f(distantFogLocation,distantFogStart,distantFogRate,distantFogMax,lighting!=nullptr?1.f:0.f);
        glUniform4f(weatherLocation,0.f,static_cast<float>(OutdoorWeather::MoonlitNight),0.f,0.f);
        glUniform3f(skinConditionLocation,skinCondition.x,skinCondition.y,skinCondition.z);
        glActiveTexture(GL_TEXTURE0);
        setCamera(false);
        glUniform1i(dungeonLocation,lighting!=nullptr);
        glUniform1i(architectureLocation,0);
        glUniform1i(winPass,0);
        glUniform1i(winCount,0);
        struct PortalPass {const GateVista* gate; GateVista::Scissor rect; DungeonLighting lights;};
        std::array<PortalPass,maxVistas> passes{};
        int n=0;
        auto setWeather=[&](const DungeonLighting& lt,bool exteriorPass){
            glUniform4f(weatherLocation,lt.flash,static_cast<float>(lt.weather),
                        static_cast<float>(lt.stormStrikeId%4u),exteriorPass?1.f:0.f);
        };
        if(lighting){
            const auto& l=*lighting;
            glUniform1i(architectureLocation,1);glUniform1i(bakedCountLocation,bakedCount);
            glActiveTexture(GL_TEXTURE3);glBindTexture(GL_TEXTURE_2D_ARRAY,stoneLightmap);glActiveTexture(GL_TEXTURE0);
            auto illuminate=[&](const DungeonLighting& l){
                setWeather(l,false);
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
            const iron::Vec3 eye=worldEye;
            std::array<float,4*maxVistas> planes{},axes{},air{};
            std::array<float,12*maxVistas> field{};
            for(const auto& g:vistas){
                auto rect=g.scissor(eye,vpWorld,w,h);
                if(!rect || n==maxVistas)continue;
                using Layout=dungeon::DungeonLayout;
                auto& pass=passes[n];pass.gate=&g;pass.rect=*rect;
                auto& next=pass.lights;
                next=vistaLighting(l,Layout::district(g.destination),g.seed,Layout::exposureId(g.destination));
                if(g.outdoors)next.openSky();
                // Keep adjacent rooms readable through open doorways even if an
                // extinguished exposure band rolled, avoiding pitch-black apertures.
                const iron::Vec3 minAmbient{
                    std::max(l.ambient.x*.35f,.018f),
                    std::max(l.ambient.y*.35f,.020f),
                    std::max(l.ambient.z*.35f,.026f)};
                next.ambient={std::max(next.ambient.x,minAmbient.x),
                              std::max(next.ambient.y,minAmbient.y),
                              std::max(next.ambient.z,minAmbient.z)};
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
            struct WindowPass {const WindowPortal* portal; GateVista::Scissor rect;};
            std::array<WindowPass,maxWindowPortals> wPasses{};
            std::array<float,4*maxWindowPortals> wPlanes{},wAxes{};
            std::array<float,maxWindowPortals> wRises{};
            int wn=0;
            if(windowSkyCount>0){
                for(const auto& wp:windowPortals){
                    auto rect=wp.scissor(eye,vpWorld,w,h);
                    if(!rect || wn==maxWindowPortals)continue;
                    wPasses[wn]={&wp,*rect};
                    wPlanes[4*wn+0]=wp.sillCenter.x;wPlanes[4*wn+1]=wp.sillCenter.y;
                    wPlanes[4*wn+2]=wp.sillCenter.z;wPlanes[4*wn+3]=wp.halfWidth;
                    wAxes[4*wn+0]=wp.outward.x;wAxes[4*wn+1]=wp.outward.y;
                    wAxes[4*wn+2]=wp.outward.z;wAxes[4*wn+3]=wp.spring;
                    wRises[wn]=wp.rise;
                    ++wn;
                }
            }
            glUniform1i(gateCount,n);glUniform1i(gatePass,n?1:0);
            if(n){
                glUniform3fv(seamFixed,4*n,field.data());glUniform4fv(seamFog,n,air.data());
                glUniform4fv(gatePlane,n,planes.data());glUniform4fv(gateAxis,n,axes.data());
            }
            glUniform1i(winCount,wn);glUniform1i(winPass,wn?1:0);
            if(wn){
                glUniform4fv(winPlane,wn,wPlanes.data());
                glUniform4fv(winAxis,wn,wAxes.data());
                glUniform1fv(winRise,wn,wRises.data());
            }
            const bool roomIsOutdoors=stoneSolidCount<stoneCount;
            auto setOutdoorFog=[&](const DungeonLighting& lt){
                if(lt.weather==OutdoorWeather::MistyDay)
                    glUniform4f(distantFogLocation,7.0f,.12f,.45f,1.f);
                else
                    glUniform4f(distantFogLocation,std::max(distantFogStart,10.5f),distantFogRate*.28f,std::min(distantFogMax,.32f),1.f);
            };
            if(roomIsOutdoors)setOutdoorFog(l);
            glUniform1f(desaturateLocation,worldDesaturate);
            glUniform1i(textureLocation,1);glDrawArrays(GL_TRIANGLES,0,stoneSolidCount);
            glUniform1i(winPass,0);
            if(n){
                glUniform1i(bakedCountLocation,0);glDisableVertexAttribArray(5);
                glEnable(GL_SCISSOR_TEST);
                for(int i=0;i<n;++i){
                    const auto& pass=passes[i];const auto r=pass.rect;
                    glScissor(r.x,r.y,r.width,r.height);
                    illuminate(pass.lights);glUniform1i(gatePass,2+i);
                    glUniform1f(desaturateLocation,worldDesaturate);
                    if(pass.gate->outdoors)setOutdoorFog(pass.lights);
                    else
                        glUniform4f(distantFogLocation,distantFogStart,distantFogRate,distantFogMax,1.f);
                    glDrawArrays(GL_TRIANGLES,stoneCount+pass.gate->first,pass.gate->count);
                    // Draw vista-owned PSX chests strictly inside their owning
                    // portal scissor + vistaPass clip so they never float in mid-air
                    // outside an outdoor parapet or bleed through walls.
                    bool drewVistaRelic=false;
                    for(const auto& item:relicDraws){
                        if(item.vistaDestination!=pass.gate->destination)continue;
                        if(!drewVistaRelic){
                            drewVistaRelic=true;
                            glUniform1i(architectureLocation,0);
                            glUniform1i(textureLocation,7);
                            glUniform1f(desaturateLocation,worldDesaturate);
                            glBindVertexArray(vao);
                            glActiveTexture(GL_TEXTURE0);
                        }
                        glBindTexture(GL_TEXTURE_2D,item.texture);
                        glDrawArrays(GL_TRIANGLES,item.first,item.count);
                    }
                    if(drewVistaRelic){
                        glBindVertexArray(stoneVao);
                        glUniform1i(architectureLocation,1);
                        glUniform1i(textureLocation,1);
                        glUniform1f(desaturateLocation,worldDesaturate);
                        glBindTexture(GL_TEXTURE_2D,stoneTexture);
                    }
                }
                glDisable(GL_SCISSOR_TEST);
                if(bakedCount)glEnableVertexAttribArray(5);
                glUniform1i(gatePass,0);illuminate(l);
            }
            // Render the real full-scale 3D roofscape() gothic exterior strictly
            // through each broken window's localized pointed-arch portal (scissor +
            // ray-arch clip + depth test so glass fangs, muntins & nearer walls occlude cleanly).
            if(wn>0 && windowSkyCount>0){
                DungeonLighting skyLight=l;
                skyLight.count=0;skyLight.shaft=-1;
                skyLight.ambient={std::max(l.ambient.x,.032f),std::max(l.ambient.y,.040f),std::max(l.ambient.z,.062f)};
                skyLight.openSky();
                glUniform1i(gatePass,0);
                glUniform1i(bakedCountLocation,0);glDisableVertexAttribArray(5);
                glUniform1f(desaturateLocation,worldDesaturate);
                glUniform1f(mistDensityLocation,0.f);
                glUniform1f(roomLightScaleLocation,std::max(roomLightScale,.90f));
                glUniform4f(distantFogLocation,0.f,0.f,0.f,0.f);
                illuminate(skyLight);
                setWeather(skyLight,true);
                glEnable(GL_SCISSOR_TEST);
                for(int i=0;i<wn;++i){
                    const auto r=wPasses[i].rect;
                    glScissor(r.x,r.y,r.width,r.height);
                    glUniform1i(winPass,2+i);
                    glDrawArrays(GL_TRIANGLES,windowSkyStart,windowSkyCount);
                }
                glDisable(GL_SCISSOR_TEST);
                glUniform1i(winPass,0);
                glUniform1f(roomLightScaleLocation,roomLightScale);
                glUniform1f(mistDensityLocation,mistDensity);
                glUniform4f(distantFogLocation,distantFogStart,distantFogRate,distantFogMax,1.f);
                if(bakedCount)glEnableVertexAttribArray(5);
                illuminate(l);
            }
            // Draw Room A's unbroken 360-degree outdoor roofscape sky & gothic
            // skyline after vista geometry with standard depth test (vistaPass=0)
            // so outdoor->outdoor portals have zero rectangular sky seam!
            if(stoneSolidCount<stoneCount){
                glUniform1i(gatePass,0);
                glUniform1f(desaturateLocation,worldDesaturate);
                glUniform4f(distantFogLocation,0.f,0.f,0.f,0.f);
                glUniform1i(bakedCountLocation,0);glDisableVertexAttribArray(5);
                setWeather(l,true);
                glDrawArrays(GL_TRIANGLES,stoneSolidCount,stoneCount-stoneSolidCount);
                setWeather(l,false);
                if(bakedCount)glEnableVertexAttribArray(5);
            }
            glUniform4f(distantFogLocation,distantFogStart,distantFogRate,distantFogMax,1.f);
            // Translucent airborne electrical charge in gravity-shifted rooms & vistas.
            if(electricCount>0 || n>0){
                bool anyBeyondElec=false;
                for(int i=0;i<n;++i)if(passes[i].gate->electricCount>0)anyBeyondElec=true;
                if(electricCount>0 || anyBeyondElec){
                    glDepthMask(GL_FALSE);
                    glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
                    glUniform1i(bakedCountLocation,0);glDisableVertexAttribArray(5);
                    glUniform1f(desaturateLocation,worldDesaturate);
                    if(electricCount>0){
                        glUniform1i(gatePass,n?1:0);
                        glDrawArrays(GL_TRIANGLES,electricStart,electricCount);
                    }
                    if(anyBeyondElec){
                        glEnable(GL_SCISSOR_TEST);
                        for(int i=0;i<n;++i){
                            const auto& pass=passes[i];
                            if(pass.gate->electricCount==0)continue;
                            const auto r=pass.rect;
                            glScissor(r.x,r.y,r.width,r.height);
                            glUniform1i(gatePass,2+i);
                            glDrawArrays(GL_TRIANGLES,beyondElectricStart+GLint(pass.gate->electricFirst),
                                         GLsizei(pass.gate->electricCount));
                        }
                        glDisable(GL_SCISSOR_TEST);
                    }
                    glUniform1i(gatePass,0);
                    glDepthMask(GL_TRUE);
                    glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
                    if(bakedCount)glEnableVertexAttribArray(5);
                }
            }
            glUniform1i(architectureLocation,0);glBindVertexArray(vao);
        }
        if(mirror){
            const auto& m=*mirror;
            const iron::Vec3 eye=worldEye;
            if(iron::dot(eye-m.center,m.inward)>.015f && iron::length(eye-m.center)<6.f){
                glUseProgram(glassProgram);
                glUniformMatrix4fv(glassVp,1,GL_FALSE,vpWorld.data());glUniform3f(glassEye,eye.x,eye.y,eye.z);
                glUniform4f(glassPlane,m.center.x,m.center.y,m.center.z,m.halfWidth);
                glUniform3f(glassNormal,m.inward.x,m.inward.y,m.inward.z);
                GLint start=0;
                for(size_t i=0;i<=sackBatch;++i){
                    if(i!=flatBatch && count[i])glDrawArrays(GL_TRIANGLES,start,count[i]);
                    start+=count[i];
                }
                for(const auto& item:relicDraws){
                    if(item.vistaDestination>=0)continue;
                    glDrawArrays(GL_TRIANGLES,item.first,item.count);
                }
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
                if(item.vistaDestination>=0)continue;
                setCamera(item.isPlayer);
                glUniform1f(desaturateLocation,item.isPlayer?0.f:worldDesaturate);
                glBindTexture(GL_TEXTURE_2D,item.texture);
                glDrawArrays(GL_TRIANGLES,item.first,item.count);
            }
        }
        GLint first=0;
        std::array<GLint,std::tuple_size_v<SceneBatches>> batchFirst{};
        for (size_t i=0;i<count.size();++i) {
            batchFirst[i]=first;
            first+=count[i];
            if(!count[i] || i==meleeCueBatch || i==menuBatch || i==retroEffectBatch ||
               i==phantomWallBatch || i>playerHeldBatch)continue;
            const bool playerColor=i==armourBatch || i==skinBatch || i==sackBatch ||
                i==playerHeldBatch || i==playerRuneBatch;
            setCamera(playerColor);
            glUniform1f(desaturateLocation,playerColor?0.f:worldDesaturate);
            glUniform1i(dungeonLocation,lighting!=nullptr);
            int painted=int(textures[i]!=0);
            if(i==wardBatch || i==armourBatch || i==skinBatch || i==sackBatch || i==playerHeldBatch){
                const size_t finish=i==skinBatch?1:i==sackBatch?2:0;
                glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,finishMaps[finish]);glActiveTexture(GL_TEXTURE0);
                painted=(i==wardBatch || i==playerHeldBatch)?3:i==skinBatch?5:4;
            }
            glUniform1i(textureLocation,painted);
            glBindTexture(GL_TEXTURE_2D,textures[i]);
            glDrawArrays(GL_TRIANGLES,batchFirst[i],count[i]);
        }
        // Dedicated translucent depth-tested additive volumetric lightbeams pass
        // AFTER all opaque architecture, vistas, relics, enemies and hands so shafts
        // depth-occlude cleanly against solid geometry with zero depth-write artifacts.
        {
            bool anyBeyondVol=false;
            if constexpr (requires(const GateVista& g){ g.volumetricFirst; g.volumetricCount; }){
                for(int i=0;i<n;++i)if(passes[i].gate->volumetricCount>0)anyBeyondVol=true;
            }
            bool anyDynamicVol=false;
            for(size_t i=playerHeldBatch+1;i<count.size();++i)if(count[i]>0)anyDynamicVol=true;
            if((lighting && (volumetricCount>0 || anyBeyondVol)) || anyDynamicVol){
                setCamera(false);
                glDepthMask(GL_FALSE);
                glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
                glUniform1i(winPass,0);
                glUniform1f(desaturateLocation,worldDesaturate);
                glUniform1i(dungeonLocation,lighting!=nullptr);
                if(lighting && (volumetricCount>0 || anyBeyondVol)){
                    glBindVertexArray(stoneVao);
                    glUniform1i(architectureLocation,1);
                    glUniform1i(bakedCountLocation,0);
                    glDisableVertexAttribArray(5);
                    setWeather(*lighting,false);
                    if(volumetricCount>0){
                        glUniform1i(gatePass,n?1:0);
                        glDrawArrays(GL_TRIANGLES,volumetricStart,volumetricCount);
                    }
                    if constexpr (requires(const GateVista& g){ g.volumetricFirst; g.volumetricCount; }){
                        if(anyBeyondVol){
                            glEnable(GL_SCISSOR_TEST);
                            for(int i=0;i<n;++i){
                                const auto& pass=passes[i];
                                if(pass.gate->volumetricCount==0)continue;
                                const auto r=pass.rect;
                                glScissor(r.x,r.y,r.width,r.height);
                                setWeather(pass.lights,false);
                                glUniform1i(gatePass,2+i);
                                glDrawArrays(GL_TRIANGLES,beyondVolumetricStart+GLint(pass.gate->volumetricFirst),
                                             GLsizei(pass.gate->volumetricCount));
                            }
                            glDisable(GL_SCISSOR_TEST);
                            setWeather(*lighting,false);
                        }
                    }
                    glUniform1i(gatePass,0);
                    if(bakedCount)glEnableVertexAttribArray(5);
                    glUniform1i(architectureLocation,0);
                    glBindVertexArray(vao);
                }
                if(anyDynamicVol){
                    if(lighting)setWeather(*lighting,false);
                    glUniform1i(architectureLocation,0);
                    glUniform1i(gatePass,0);
                    glUniform1i(textureLocation,9);
                    for(size_t i=playerHeldBatch+1;i<count.size();++i){
                        if(!count[i])continue;
                        glDrawArrays(GL_TRIANGLES,batchFirst[i],count[i]);
                    }
                }
                glDepthMask(GL_TRUE);
                glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
            }
        }
        // Translucent retro flipbook particles and encounter phantom walls after volumetrics.
        for(size_t i:{retroEffectBatch, phantomWallBatch}){
            if(!count[i])continue;
            setCamera(false);
            glUniform1f(desaturateLocation,worldDesaturate);
            glUniform1i(dungeonLocation,lighting!=nullptr);
            glDepthMask(GL_FALSE);
            if(i==retroEffectBatch){
                glUniform1i(textureLocation,6);
                glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
            }else{
                glUniform1i(textureLocation,8);
                glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
            }
            glBindTexture(GL_TEXTURE_2D,textures[i]);
            glDrawArrays(GL_TRIANGLES,batchFirst[i],count[i]);
            glDepthMask(GL_TRUE);
            glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
        }
        // Dedicated depth-disabled overlay pass AFTER all world geometry, enemies,
        // phantom walls, runes and held weapons so combat cues & menus are never obstructed.
        if(count[meleeCueBatch] || count[menuBatch]){
            setCamera(true);
            glDisable(GL_DEPTH_TEST);
            glDepthMask(GL_FALSE);
            glUniform1i(dungeonLocation,0);
            glUniform1f(desaturateLocation,0.f);
            for(size_t idx : {meleeCueBatch, menuBatch}){
                if(!count[idx])continue;
                if(idx==menuBatch && menuOpen)glUniform1i(hideInscriptions,0);
                glUniform1i(textureLocation,int(textures[idx]!=0));
                glBindTexture(GL_TEXTURE_2D,textures[idx]);
                glDrawArrays(GL_TRIANGLES,batchFirst[idx],count[idx]);
            }
            glDepthMask(GL_TRUE);
            glEnable(GL_DEPTH_TEST);
        }
        glDisable(GL_BLEND);
    }
};
#endif // VESPER_CONTROLS_GL_SHADERS_ONLY
}
