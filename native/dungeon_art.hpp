#pragma once

#include "dungeon_layout.hpp"
#include "dungeon_light.hpp"
#include "simulation.hpp"
#include "matrix.hpp"
#include <string_view>

namespace vesper::vr {

// Atmospheric distant fog-of-war curve shared between shader setup and run audits:
// immediate adjacent rooms (<= startDist) remain crisp and clear, while distant
// multi-hop corridor views smoothly shroud into dark dungeon mist.
struct DistantFogConfig {
    static constexpr float startDist=5.5f;
    static constexpr float falloffRate=0.22f;
    static constexpr float maxOpacity=0.78f;
    static float hazeAt(float dist) noexcept {
        const float farDist=std::max(0.f,dist-startDist);
        return farDist>0.f?(1.f-std::exp(-farDist*falloffRate))*maxOpacity:0.f;
    }
};

inline constexpr std::array<const char*,8> districtNames{
    "Quarantine Close","Anatomical Theatre","Cinder Pumpworks","Winter Conservatory",
    "Flooded Chancel","Astral Scriptorium","Mourning Viaduct","Inverted Reliquary"
};
inline const char* dungeonStyleName(int level) { return districtNames.at(level); }

struct ChestMount {iron::Vec3 latch,inward,along,sill{};};
struct FoldDoor {iron::Vec3 center,outward;float halfWidth;bool sealed;float height=2.35f;};
struct LookingGlass {iron::Vec3 center,inward;float halfWidth;};
// Reachable window apertures and silvered mirrors. Index zero is the mirror;
 // one and two are the primary X/Z wall windows, stable across art rebuilds.
struct BreakablePane {
    int index;
    iron::Vec3 center,inward;
    float halfWidth,halfHeight;
    bool broken;
    bool isWindow() const noexcept { return index > 0; }
    iron::Vec3 outward() const noexcept { return inward * -1.f; }
    float sillY() const noexcept { return center.y - halfHeight; }
    iron::Vec3 sillCenter() const noexcept { return {center.x, center.y - halfHeight, center.z}; }
    iron::Vec3 outsidePoint(float offsetMeters = .72f) const noexcept { return sillCenter() + outward() * offsetMeters; }
    iron::Vec3 insidePoint(float offsetMeters = .85f) const noexcept { return sillCenter() + inward * offsetMeters; }
    std::optional<float> intercept(iron::Vec3 a,iron::Vec3 b)const{
        if(broken)return {};
        const auto travel=b-a;
        const float start=dot(a-center,inward),end=dot(b-center,inward);
        if(start<-.005f || end>start-.00001f || end>0)return {};
        const float t=std::clamp(start/(start-end),0.f,1.f);
        const auto delta=a+travel*t-center;
        const float x=std::abs(dot(delta,iron::Vec3{inward.z,0,-inward.x}))/halfWidth;
        if(x>1 || delta.y< -halfHeight)return {};
        // The collision crown follows the same paired circular arcs as the mesh.
        const float crown=index?halfHeight*(.28f+.72f*std::sqrt(std::max(0.f,1.f-.25f*(1+x)*(1+x)))/.8660254f):halfHeight;
        return delta.y<=crown?std::optional<float>(t):std::nullopt;
    }
};
struct GateVista {
    iron::Vec3 center,outward;
    float halfWidth,height;
    int destination;
    size_t first,count;
    uint32_t seed;
    std::vector<DungeonFixture> fixtures;
    bool outdoors=false;
    size_t electricFirst=0,electricCount=0;
    size_t volumetricFirst=0,volumetricCount=0;
    struct Scissor {int x,y,width,height;};
    bool portalUnobstructed(const dungeon::DungeonRoom& cell,iron::Vec3 eye)const{
        const float facing=iron::dot(center-eye,outward);
        if(facing<=-.045f)return false;
        const iron::Vec3 sideDir{outward.z,0,-outward.x};
        const iron::Vec3 eyeFlat{eye.x,0,eye.z};
        for(float frac:{0.f,-.65f,.65f}){
            const iron::Vec3 probe=center+sideDir*(halfWidth*frac)-outward*.04f;
            if(cell.lineOfSight(eyeFlat,{probe.x,0,probe.z}))return true;
        }
        return false;
    }
    std::optional<Scissor> scissor(iron::Vec3 eye,const avp::Matrix& vp,int width,int pixelsHigh)const{
        const float facing=iron::dot(center-eye,outward);
        const iron::Vec3 sideDir{outward.z,0,-outward.x};
        if(facing<=.0001f){
            // A stereo eye can straddle z=0 by a few centimetres right before
            // the head center triggers room crossing. Keep the portal open when
            // the eye is physically inside the open doorway throat.
            const auto rel=eye-center;
            if(facing>-.045f && std::abs(iron::dot(rel,sideDir))<halfWidth &&
               rel.y>=-.015f && rel.y<=height)
                return Scissor{0,0,width,pixelsHigh};
            return {};
        }
        const iron::Vec3 side=sideDir*halfWidth,up{0,height,0};
        std::array<iron::Vec3,4> clip;
        const std::array points{center-side,center+side,center+side+up,center-side+up};
        for(int i=0;i<4;++i){
            const auto p=points[i];
            auto row=[&](int k){return vp[k]*p.x+vp[k+4]*p.y+vp[k+8]*p.z+vp[k+12];};
            clip[i]={row(0),row(1),row(3)};
        }
        // Clip against the eye plane before perspective division. A doorway
        // inside the projection near distance still reveals the room beyond.
        float left=1,right=-1,bottom=1,top=-1;
        auto include=[&](iron::Vec3 v){
            const float x=v.x/v.z,y=v.y/v.z;
            left=std::min(left,x);right=std::max(right,x);
            bottom=std::min(bottom,y);top=std::max(top,y);
        };
        constexpr float front=.0001f;
        for(int i=0;i<4;++i){
            const auto a=clip[i],b=clip[(i+1)%4];
            if(a.z>=front)include(a);
            if((a.z>=front)!=(b.z>=front)){
                auto edge=a+(b-a)*((front-a.z)/(b.z-a.z));
                edge.z=front;include(edge);
            }
        }
        left=std::max(-1.f,left);right=std::min(1.f,right);
        bottom=std::max(-1.f,bottom);top=std::min(1.f,top);
        if(left>=right || bottom>=top)return {};
        const int x=int(std::floor((left+1)*.5f*width)),y=int(std::floor((bottom+1)*.5f*pixelsHigh));
        return GateVista::Scissor{x,y,int(std::ceil((right+1)*.5f*width))-x,int(std::ceil((top+1)*.5f*pixelsHigh))-y};
    }
};
// Localized exterior view portal behind a broken indoor window: strictly masks
// the real full-scale 3D roofscape() gothic cityscape to the pointed-arch opening.
struct WindowPortal {
    iron::Vec3 sillCenter,outward;
    float halfWidth,spring,rise,height;
    float archHeightAt(float u) const noexcept {
        const float q=.5f+.5f*std::min(1.f,std::abs(u));
        return spring+rise*std::sqrt(std::max(0.f,1.f-q*q))/.8660254f;
    }
    std::optional<GateVista::Scissor> scissor(iron::Vec3 eye,const avp::Matrix& vp,int width,int pixelsHigh) const {
        const float facing=iron::dot(sillCenter-eye,outward);
        const iron::Vec3 sideDir{outward.z,0,-outward.x};
        if(facing<=.0001f){
            const auto rel=eye-sillCenter;
            if(facing>-.045f && std::abs(iron::dot(rel,sideDir))<halfWidth &&
               rel.y>=-.015f && rel.y<=height)
                return GateVista::Scissor{0,0,width,pixelsHigh};
            return {};
        }
        const iron::Vec3 side=sideDir*(halfWidth+.02f),up{0,height+.02f,0};
        std::array<iron::Vec3,4> clip;
        const std::array points{sillCenter-side-iron::Vec3{0,.01f,0},sillCenter+side-iron::Vec3{0,.01f,0},
                                sillCenter+side+up,sillCenter-side+up};
        for(int i=0;i<4;++i){
            const auto p=points[i];
            auto row=[&](int k){return vp[k]*p.x+vp[k+4]*p.y+vp[k+8]*p.z+vp[k+12];};
            clip[i]={row(0),row(1),row(3)};
        }
        float left=1,right=-1,bottom=1,top=-1;
        auto include=[&](iron::Vec3 v){
            const float x=v.x/v.z,y=v.y/v.z;
            left=std::min(left,x);right=std::max(right,x);
            bottom=std::min(bottom,y);top=std::max(top,y);
        };
        constexpr float front=.0001f;
        for(int i=0;i<4;++i){
            const auto a=clip[i],b=clip[(i+1)%4];
            if(a.z>=front)include(a);
            if((a.z>=front)!=(b.z>=front)){
                auto edge=a+(b-a)*((front-a.z)/(b.z-a.z));
                edge.z=front;include(edge);
            }
        }
        left=std::max(-1.f,left);right=std::min(1.f,right);
        bottom=std::max(-1.f,bottom);top=std::min(1.f,top);
        if(left>=right || bottom>=top)return {};
        const int x=int(std::floor((left+1)*.5f*width)),y=int(std::floor((bottom+1)*.5f*pixelsHigh));
        return GateVista::Scissor{x,y,int(std::ceil((right+1)*.5f*width))-x,int(std::ceil((top+1)*.5f*pixelsHigh))-y};
    }
};
struct InscriptionMount { iron::Vec3 center,inward; float halfWidth; };
struct ServiceMount {
    dungeon::Service kind;
    iron::Vec3 foot,inward;
    iron::Vec3 point(float x,float y,float z)const{
        return foot+iron::Vec3{-inward.z*x,y,inward.x*x}+inward*z;
    }
    iron::Vec3 work()const{
        return kind==dungeon::Service::Smithy
            ? point(.08f,.92f,-.095f)
            : point(.14f,.87f,-.10f);
    }
    iron::Vec3 tool()const{
        return kind==dungeon::Service::Smithy
            ? point(-.28f,.94f,-.08f)
            : point(-.292f,1.055f,-.073f);
    }
    iron::Vec3 serving(bool water)const{return point(water?-.25f:.22f,water?.91f:.85f,-.012f);}
};
struct DungeonArt {
    std::optional<ServiceMount> service;
    std::optional<InscriptionMount> inscription;
    std::optional<LookingGlass> mirror;
    std::vector<BreakablePane> panes;
    std::vector<FoldDoor> doors;
    std::vector<GateVista> vistas;
    std::vector<WindowPortal> windowPortals;
    iron::WorldMesh beyond;
    iron::WorldMesh electricAir,beyondElectric;
    iron::WorldMesh volumetric,beyondVolumetric;
    iron::WorldMesh windowSky;
    std::optional<ChestMount> chest,secondChest;
    iron::WorldMesh mesh;
    size_t outdoorSkyStart=0; // When room.outdoors, vertex offset of roofscape() in mesh.
    OutdoorWeather weather=OutdoorWeather::MoonlitNight;
    std::vector<DungeonFixture> fixtures;
};

inline bool chestRoom(int id){
    if(dungeon::DungeonLayout::isBossArena(id))return false;
    if(dungeon::DungeonLayout::junction(id))return (id-dungeon::DungeonLayout::junctionBase)%4==2;
    if(dungeon::DungeonLayout::parallel(id))return dungeon::DungeonLayout::ordinal(dungeon::DungeonLayout::primaryPassage(id))%4==1;
    if(dungeon::DungeonLayout::isAnnex(id))return (id-dungeon::DungeonLayout::annexBase)%dungeon::DungeonLayout::annexesPerFloor>=2;
    const int slot=dungeon::DungeonLayout::slot(id);
    if(id>=dungeon::DungeonLayout::landmarkCount)return dungeon::DungeonLayout::ordinal(id)%12==5;
    return slot==0 || slot==7 || slot==11 || slot==14;
}

namespace masonry {
using iron::Vec3;
constexpr Vec3 up{0,1,0};
constexpr float pi=iron::pi;

enum Tile { Ashlar,Brick,Inlay,Oak,Iron,Copper,Linen,Marble,Lancet,Lozenge,Star,Water,Slate,Tilework,Reeding,Gilt };
struct Paint { Tile tile; Vec3 color; bool lit=false; };
constexpr Paint soot{Brick,{.19f,.112f,.094f}}, stone{Ashlar,{.43f,.39f,.37f}},
    pale{Marble,{.71f,.67f,.57f}}, ironwork{Iron,{.18f,.204f,.228f}}, brass{Copper,{.63f,.37f,.136f}},
    oak{Oak,{.27f,.134f,.081f}}, water{Water,{.087f,.27f,.29f}}, slate{Slate,{.13f,.16f,.21f}},
    cloth{Linen,{.44f,.12f,.15f}}, green{Copper,{.19f,.38f,.32f}}, gilding{Gilt,{.77f,.48f,.16f}};
constexpr std::array<Paint,8> deck{{
    {Brick,{.54f,.39f,.33f}}, {Tilework,{.59f,.54f,.48f}}, {Iron,{.35f,.29f,.25f}}, {Inlay,{.35f,.46f,.36f}},
    {Marble,{.43f,.50f,.49f}}, {Oak,{.45f,.28f,.19f}}, {Slate,{.57f,.57f,.56f}}, {Inlay,{.47f,.36f,.45f}}
}};

// Local +Z looks toward the principal elevation. Real geometry opens into the
// flanking vistas. All unit conversions happen at vertex emission.
class Workshop {
    DungeonArt data;
    Vec3 origin, right, forward;
    bool galleryUV;
    unsigned brokenGlass;
    struct WallChart {
        Vec3 origin,axis,outerStart,outerEnd;
        float length,start,total,sign,depth;
    };
    std::optional<WallChart> wallChart;
    dungeon::GalleryAspect aspect=dungeon::GalleryAspect::Street;
    Vec3 foldVector(Vec3 p) const{
        if(aspect==dungeon::GalleryAspect::Inverted)return {-p.x,-p.y,p.z};
        if(aspect==dungeon::GalleryAspect::Transverse)return {-p.y,p.x,p.z};
        return p;
    }
public:
    Workshop(Vec3 o,Vec3 f,bool anchorGallery=false,unsigned broken=0):origin(o),right(iron::unit({-f.z,0,f.x})),forward(iron::unit({f.x,0,f.z})),galleryUV(anchorGallery),brokenGlass(broken) {
        data.mesh.reserve(36000);
    }
    void mountService(dungeon::Service kind,Vec3 foot,Vec3 inward){
        data.service=ServiceMount{kind,world(foot),world(foot+inward)-world(foot)};
    }
    void mountInscription(Vec3 foot,Vec3 inward,float width){
        data.inscription=InscriptionMount{world(foot+up*1.39f+inward*.026f),world(foot+inward)-world(foot),width};
    }
    void addDoor(FoldDoor gate){data.doors.push_back(gate);}
    void setChest(ChestMount mount,bool second){(second?data.secondChest:data.chest)=mount;}
    const std::optional<ChestMount>& chestMount(bool second)const{return second?data.secondChest:data.chest;}
    const std::vector<BreakablePane>& panes()const{return data.panes;}
    void addMirror(Vec3 foot,Vec3 inward,float halfWidth){
        const Vec3 axis{inward.z,0,-inward.x};
        const auto center=foot+up*1.25f+inward*.025f;
        const bool broken=brokenGlass&1u;
        const auto c=center+inward*.006f;
        const auto normal=world(center+inward)-world(center);
        data.panes.push_back({0,world(c),normal,halfWidth,.55f,broken});
        quad(center-axis*(halfWidth+.033f)-up*.583f,center+axis*(halfWidth+.033f)-up*.583f,
             center+axis*(halfWidth+.033f)+up*.583f,center-axis*(halfWidth+.033f)+up*.583f,brass);
        const Paint silver{Iron,{.21f,.33f,.38f}};
        quad(c-axis*halfWidth-up*.55f,c+axis*halfWidth-up*.55f,c+axis*halfWidth+up*.55f,c-axis*halfWidth+up*.55f,
             broken?Paint{Slate,{.045f,.038f,.047f}}:silver);
        if(broken){
            for(int side:{-1,1}){
                auto corner=c+inward*.006f+axis*(side*halfWidth);
                tri(corner-up*.55f,corner-up*.24f,corner-axis*(side*.12f)-up*.55f,silver);
                tri(corner+up*.55f,corner-axis*(side*.16f)+up*.55f,corner+up*.38f,silver);
            }
        }else data.mirror=LookingGlass{world(center),normal,halfWidth};
    }
    void traceWall(Vec3 origin,Vec3 axis,Vec3 outerStart,Vec3 outerEnd,float span,
                   float start,float total,float sign,float depth){
        wallChart=WallChart{origin,axis,outerStart,outerEnd,span,start,total,sign,depth};
    }
    void endWall(){wallChart.reset();}
    void setVistaAspect(dungeon::GalleryAspect mode){aspect=mode;}
    Vec3 world(Vec3 p) const {
        // Roll the outside world about a horizontal viewing axis at eye level.
        if(aspect!=dungeon::GalleryAspect::Street)p=foldVector(p-up*1.55f)+up*1.55f;
        return origin+right*p.x+up*p.y+forward*p.z;
    }
    Vec3 local(Vec3 p) const {auto d=p-origin;return {iron::dot(d,right),d.y,iron::dot(d,forward)};}
    void vertex(Vec3 p,Paint m,float u,float v) {
        int tile=int(m.tile);
        data.mesh.push_back({world(p),m.color,((tile%4)*128+6.5f+115*u)/512,
                                      ((tile/4)*128+6.5f+115*v)/512,m.lit?3.f:2.f});
    }
    void reliefVertex(Vec3 p,Paint m,float u,float v,bool luminous=false) {
        int tile=int(m.tile);
        data.mesh.push_back({world(p),m.color,((tile%4)*128+6.5f+115*u)/512,
                                      ((tile/4)*128+6.5f+115*v)/512,luminous?7.f:(m.lit?3.f:2.f)});
    }
    void reliefQuad(Vec3 a,Vec3 b,Vec3 c,Vec3 d,Paint m,bool luminous=false) {
        reliefVertex(a,m,0,1,luminous);reliefVertex(b,m,1,1,luminous);reliefVertex(c,m,1,0,luminous);
        reliefVertex(a,m,0,1,luminous);reliefVertex(c,m,1,0,luminous);reliefVertex(d,m,0,0,luminous);
    }
    // Weather-tagged exterior vertex: 10 = dynamic lightning bolt, 11 = slanted storm rain, 12 = misty day horizon veil.
    void weatherVertex(Vec3 p,Vec3 col,float u,float v,float materialTag) {
        data.mesh.push_back({world(p),col,u,v,materialTag});
    }
    // Delicate airborne electrical micro-arc filament & ionized mote suspended
    // in gravity-shifted air volumes (stored in data.electricAir, never walls).
    void electricSpark(Vec3 a,Vec3 b,float r,Vec3 col,float uPhase=.5f){
        const Vec3 dir=b-a;
        const float len=length(dir);
        if(len<1e-4f)return;
        const Vec3 axis=dir*(1.f/len);
        const Vec3 ref=std::abs(axis.y)<.9f?up:Vec3{1,0,0};
        const Vec3 u=iron::unit(cross(axis,ref));
        const Vec3 v=iron::unit(cross(axis,u));
        const float pu=std::clamp(uPhase,0.f,1.f);
        auto push=[&](Vec3 p,float vt){
            data.electricAir.push_back({world(p),col,pu,std::clamp(vt,0.f,1.f),9.f});
        };
        constexpr int sides=3;
        for(int i=0;i<sides;++i){
            const float a0=2.f*pi*i/sides,a1=2.f*pi*(i+1)/sides;
            const Vec3 d0=(u*std::cos(a0)+v*std::sin(a0))*r;
            const Vec3 d1=(u*std::cos(a1)+v*std::sin(a1))*r;
            push(a+d0,0.f);push(a+d1,0.f);push(b+d1,1.f);
            push(a+d0,0.f);push(b+d1,1.f);push(b+d0,1.f);
        }
    }
    void electricMote(Vec3 c,float r,Vec3 col,float uPhase=.5f){
        const float pu=std::clamp(uPhase,0.f,1.f);
        auto push=[&](Vec3 p,float vt){
            data.electricAir.push_back({world(p),col,pu,std::clamp(vt,0.f,1.f),9.f});
        };
        const Vec3 top=c+up*(r*1.35f),bot=c-up*(r*1.35f);
        const std::array<Vec3,4> ring{{c+Vec3{r,0,0},c+Vec3{0,0,r},c+Vec3{-r,0,0},c+Vec3{0,0,-r}}};
        for(int i=0;i<4;++i){
            const Vec3& p0=ring[i],p1=ring[(i+1)%4];
            push(top,1.f);push(p0,.5f);push(p1,.5f);
            push(bot,0.f);push(p1,.5f);push(p0,.5f);
        }
    }
    // Volumetric light primitives stored in data.volumetric (drawn after opaque world
    // with glDepthMask(GL_FALSE) via controls_gl.hpp material codes 13/14/15):
    //   13.0 = Directional gothic window volumetric god-ray (weather/lightning-reactive)
    //   14.0 = Omnidirectional 360-deg radial volumetric glow halo (zero directional beams)
    //   15.0 = Spectral / portal vertical volumetric column
    // Closed frustums/cones pass uv.x = 0.5 (smooth 360-deg Fresnel silhouette fade);
    // crossed ribbons pass uv.x = 0 -> 0.5 -> 1 across width. uv.y = 0 at source -> 1 at far tip.
    // Radial halos pass uv in [0, 1]^2 centered at (0.5, 0.5) on 6 icosahedral symmetry planes.
    void volumetricHalo(Vec3 center,Vec3 radii,Vec3 col,float materialTag=14.f){
        if(radii.x<=1e-4f || radii.y<=1e-4f || radii.z<=1e-4f)return;
        // 6 icosahedral symmetry normals form a spherical 5-design: sum_k |n_k . V|^2.5 is
        // isotropic within ±2% across all 3D angles, and |n_i . n_j| = 0.447 < 0.75 keeps
        // every plane's Gouraud normal crisp without cross-plane merging.
        static constexpr std::array<Vec3,6> kIcoNormals{{
            { 0.f,  0.52573111f,  0.85065081f},
            { 0.f,  0.52573111f, -0.85065081f},
            { 0.52573111f,  0.85065081f,  0.f},
            {-0.52573111f,  0.85065081f,  0.f},
            { 0.85065081f,  0.f,  0.52573111f},
            { 0.85065081f,  0.f, -0.52573111f},
        }};
        auto push=[&](Vec3 p,float uvX,float uvY){
            data.volumetric.push_back({world(p),col,uvX,uvY,materialTag});
        };
        for(const Vec3& n:kIcoNormals){
            const Vec3 ref=std::abs(n.y)<.9f?up:Vec3{1.f,0.f,0.f};
            const Vec3 u=iron::unit(cross(n,ref));
            const Vec3 v=cross(n,u);
            const Vec3 du{u.x*radii.x,u.y*radii.y,u.z*radii.z};
            const Vec3 dv{v.x*radii.x,v.y*radii.y,v.z*radii.z};
            const Vec3 c00=center-du-dv,c10=center+du-dv,c11=center+du+dv,c01=center-du+dv;
            push(c00,0.f,0.f);push(c10,1.f,0.f);push(c11,1.f,1.f);
            push(c00,0.f,0.f);push(c11,1.f,1.f);push(c01,0.f,1.f);
        }
    }
    void volumetricHalo(Vec3 center,float radius,Vec3 col,float materialTag=14.f){
        volumetricHalo(center,{radius,radius,radius},col,materialTag);
    }
    void volumetricCone(Vec3 top,Vec3 bottom,float rTop,float rBot,Vec3 col,float materialTag=15.f,int sides=12){
        const Vec3 dir=bottom-top;
        const float len=length(dir);
        if(len<1e-3f || (rTop<=1e-4f && rBot<=1e-4f))return;
        const Vec3 axis=dir*(1.f/len);
        const Vec3 ref=std::abs(axis.y)<.94f?up:Vec3{1,0,0};
        const Vec3 u=iron::unit(cross(axis,ref));
        const Vec3 v=iron::unit(cross(axis,u));
        auto push=[&](Vec3 p,float uvY){
            data.volumetric.push_back({world(p),col,.5f,uvY,materialTag});
        };
        for(int i=0;i<sides;++i){
            const float a0=2.f*pi*float(i)/float(sides),a1=2.f*pi*float(i+1)/float(sides);
            const Vec3 d0=u*std::cos(a0)+v*std::sin(a0);
            const Vec3 d1=u*std::cos(a1)+v*std::sin(a1);
            const Vec3 t0=top+d0*rTop,t1=top+d1*rTop;
            const Vec3 b0=bottom+d0*rBot,b1=bottom+d1*rBot;
            push(t0,0.f);push(t1,0.f);push(b1,1.f);
            push(t0,0.f);push(b1,1.f);push(b0,1.f);
        }
    }
    void volumetricEllipticalFrustum(Vec3 startCenter,Vec3 axisX,Vec3 axisY,Vec3 endCenter,
                                     float rx0,float ry0,float rx1,float ry1,Vec3 col,
                                     float materialTag=13.f,int sides=12){
        if(length(endCenter-startCenter)<1e-3f)return;
        auto push=[&](Vec3 p,float uvY){
            data.volumetric.push_back({world(p),col,.5f,uvY,materialTag});
        };
        for(int i=0;i<sides;++i){
            const float a0=2.f*pi*float(i)/float(sides),a1=2.f*pi*float(i+1)/float(sides);
            const float c0=std::cos(a0),s0=std::sin(a0),c1=std::cos(a1),s1=std::sin(a1);
            const Vec3 p0=startCenter+axisX*(rx0*c0)+axisY*(ry0*s0);
            const Vec3 p1=startCenter+axisX*(rx0*c1)+axisY*(ry0*s1);
            const Vec3 q0=endCenter+axisX*(rx1*c0)+axisY*(ry1*s0);
            const Vec3 q1=endCenter+axisX*(rx1*c1)+axisY*(ry1*s1);
            push(p0,0.f);push(p1,0.f);push(q1,1.f);
            push(p0,0.f);push(q1,1.f);push(q0,1.f);
        }
    }
    void volumetricRibbon(Vec3 a0,Vec3 b0,Vec3 a1,Vec3 b1,Vec3 col,float materialTag=13.f){
        const Vec3 m0=(a0+b0)*.5f,m1=(a1+b1)*.5f;
        auto push=[&](Vec3 p,float uvX,float uvY){
            data.volumetric.push_back({world(p),col,uvX,uvY,materialTag});
        };
        // Split along centerline (u = 0 -> 0.5 -> 1) so sin(u*pi) peaks crisply down the core.
        push(a0,0.f,0.f);push(m0,.5f,0.f);push(m1,.5f,1.f);
        push(a0,0.f,0.f);push(m1,.5f,1.f);push(a1,0.f,1.f);
        push(m0,.5f,0.f);push(b0,1.f,0.f);push(b1,1.f,1.f);
        push(m0,.5f,0.f);push(b1,1.f,1.f);push(m1,.5f,1.f);
    }
    void volumetricWindowShaft(Vec3 sillCenter,Vec3 axis,Vec3 inward,float width,float height,
                               OutdoorWeather weather,bool broken,
                               float maxHorizReach=2.40f,float floorDrop=-1.00f){
        const Vec3 baseCol=(weather==OutdoorWeather::MistyDay)
            ? Vec3{.92f,.94f,.96f}
            : (weather==OutdoorWeather::RainyStorm)
                ? Vec3{.54f,.70f,.94f}
                : Vec3{.58f,.78f,1.00f};
        const Vec3 col=baseCol*(broken?1.18f:0.96f);
        const Vec3 rayHoriz=iron::unit({inward.x,0.f,inward.z},{0,0,1});
        const float horizSpan=std::clamp(maxHorizReach,.65f,3.40f);
        const float mouthY=height*.56f;
        const Vec3 mouth=sillCenter+up*mouthY+rayHoriz*.06f;
        const float targetFloorY=sillCenter.y+floorDrop+.04f;
        // Slant cleanly inward & downward (~36-42 deg) toward the corridor floor.
        const float dropY=std::max(.55f,mouth.y-targetFloorY);
        const float reach=std::min(horizSpan,std::max(.70f,dropY*1.28f));
        const Vec3 endCenter=mouth+rayHoriz*reach-up*std::min(dropY,reach*.88f);
        const Vec3 rayDir=iron::unit(endCenter-mouth);
        const Vec3 sideAxis=iron::unit(axis,{1,0,0});
        const Vec3 perpUp=iron::unit(cross(sideAxis,rayDir),up);
        const float rx0=std::max(.16f,width*.42f);
        const float ry0=std::max(.20f,height*.34f);
        const float expand=1.36f;
        // 1. Smooth 12-sided slanted elliptical god-ray sheath (360-deg Fresnel fade).
        volumetricEllipticalFrustum(mouth,sideAxis,perpUp,endCenter,rx0,ry0,rx0*expand,ry0*expand,col*.84f,13.f,12);
        // 2. Inner luminous core shaft for atmospheric depth.
        volumetricEllipticalFrustum(mouth,sideAxis,perpUp,endCenter,rx0*.48f,ry0*.46f,rx0*.72f,ry0*.68f,col*1.08f,13.f,10);
        // 3. Crossed slanted god-ray planes across the lancet bays so side corridor views
        //    read unmistakable diagonal sunbeam/moonbeam shafts!
        for(float angDeg:{-32.f,0.f,32.f}){
            const float rad=angDeg*(pi/180.f);
            const Vec3 span=sideAxis*std::cos(rad)+perpUp*std::sin(rad);
            const float w0=rx0*1.02f,w1=rx0*expand*1.06f;
            volumetricRibbon(mouth-span*w0,mouth+span*w0,endCenter-span*w1,endCenter+span*w1,col*.78f,13.f);
        }
    }
    void volumetricPortalColumn(Vec3 baseCenter,Vec3 outward,float halfWidth,float height,
                                Vec3 primaryCol,Vec3 goldCol){
        const Vec3 out=iron::unit({outward.x,0.f,outward.z},{0,0,1});
        const Vec3 side{-out.z,0.f,out.x};
        const float rOuter=std::clamp(halfWidth*.86f,.26f,.95f);
        const float rInner=rOuter*.46f;
        const Vec3 topCenter=baseCenter+up*height;
        // Outer shimmering spectral column + brighter golden inner spire (materialTag 15.0).
        volumetricCone(baseCenter,topCenter,rOuter,rOuter*.82f,primaryCol,15.f,14);
        volumetricCone(baseCenter,topCenter,rInner,rInner*.68f,goldCol,15.f,10);
        // Arch-spanning crossed spectral portal veils.
        const float w=std::max(.22f,halfWidth*.92f);
        volumetricRibbon(baseCenter-side*w,baseCenter+side*w,topCenter-side*(w*.72f),topCenter+side*(w*.72f),primaryCol*.85f,15.f);
        volumetricRibbon(baseCenter-out*(rOuter*.55f),baseCenter+out*(rOuter*.55f),
                         topCenter-out*(rOuter*.40f),topCenter+out*(rOuter*.40f),goldCol*.72f,15.f);
    }
    void tri(Vec3 a,Vec3 b,Vec3 c,Paint m) {
        vertex(a,m,0,1);vertex(b,m,1,1);vertex(c,m,.5f,0);
    }
    void quad(Vec3 a,Vec3 b,Vec3 c,Vec3 d,Paint m) {
        vertex(a,m,0,1);vertex(b,m,1,1);vertex(c,m,1,0);
        vertex(a,m,0,1);vertex(c,m,1,0);vertex(d,m,0,0);
    }
    // Unwrapped coordinates are in repeats. The architecture shader wraps
    // inside the selected swatch, keeping the phase across collision cells.
    void tiledVertex(Vec3 p,Paint paint,float u,float v){
        data.mesh.push_back({world(p),paint.color,u,v,float(16+int(paint.tile))});
    }
    void tiledQuad(Vec3 a,Vec3 b,Vec3 c,Vec3 d,Paint paint,float metres){
        // Ring charts have different origins and rotations at the two ends
        // of a diameter. Keep the texture grid on the shared rotunda.
        auto uvPoint=[&](Vec3 p){return galleryUV?p:world(p);};
        const auto normal=cross(uvPoint(b)-uvPoint(a),uvPoint(d)-uvPoint(a));
        const bool horizontal=std::abs(normal.y)>=std::max(std::abs(normal.x),std::abs(normal.z));
        // Project along the wall, preserving stone widths on oblique sections.
        Vec3 tangent=iron::unit(Vec3{-normal.z,0,normal.x},Vec3{1,0,0});
        if((std::abs(tangent.x)>=std::abs(tangent.z)?tangent.x:tangent.z)<0)tangent=tangent*(-1.f);
        if(!horizontal && paint.tile==Tilework)metres*=.5f;
        const auto localNormal=iron::unit(cross(b-a,d-a));
        const bool alongWall=wallChart && !horizontal && std::abs(iron::dot(localNormal,wallChart->axis))<.12f;
        for(auto p:{a,b,c,a,c,d}){
            const auto at=uvPoint(p);
            float u=(horizontal?at.x:iron::dot(at,tangent))/metres;
            if(alongWall){
                const auto& chart=*wallChart;
                const Vec3 outward{-chart.axis.z,0,chart.axis.x};
                const float depth=std::clamp(iron::dot(p-chart.origin,outward)/chart.depth,0.f,1.f);
                // Interpolate between the inner and mitred outer rails. Their
                // common vertices must land on the same course from either bay.
                const float left=iron::dot(chart.outerStart,chart.axis)*depth;
                const float right=chart.length+iron::dot(chart.outerEnd,chart.axis)*depth;
                const float t=(iron::dot(p-chart.origin,chart.axis)-left)/std::max(.001f,right-left);
                const float repeats=std::max(1.f,std::round(chart.total/metres));
                u=(chart.start+chart.sign*t*chart.length)*repeats/chart.total;
            }
            tiledVertex(p,paint,u,(horizontal?at.z:-at.y)/metres);
        }
    }
    // Floor polygons cut around inlays use the same world-anchored paving UVs.
    void tiledFloorTriangle(Vec3 a,Vec3 b,Vec3 c,Paint paint,float metres){
        for(auto p:{a,b,c}){
            const auto at=galleryUV?p:world(p);
            tiledVertex(p,paint,at.x/metres,at.z/metres);
        }
    }
    void panel(Vec3 o,Vec3 width,Vec3 height,Paint p,float tileM) {
        tiledQuad(o,o+width,o+width+height,o+height,p,tileM);
    }
    void block(Vec3 c,Vec3 half,Paint p,float tileMetres=0) {
        auto a=c-half,b=c+half;
        std::array<Vec3,8> pts{{a,{b.x,a.y,a.z},{b.x,b.y,a.z},{a.x,b.y,a.z},
                                {a.x,a.y,b.z},{b.x,a.y,b.z},b,{a.x,b.y,b.z}}};
        constexpr int faces[][4]={{0,1,2,3},{5,4,7,6},{4,0,3,7},{1,5,6,2},{3,2,6,7},{4,5,1,0}};
        for(auto& f:faces){
            if(tileMetres>0)tiledQuad(pts[f[0]],pts[f[1]],pts[f[2]],pts[f[3]],p,tileMetres);
            else quad(pts[f[0]],pts[f[1]],pts[f[2]],pts[f[3]],p);
        }
    }
    void shaft(Vec3 a,Vec3 b,float r1,float r2,Paint p,int sides=8) {
        Vec3 along=iron::unit(b-a);
        auto x=iron::unit(cross(along,std::fabs(along.y)>.95f?Vec3{0,0,1}:up));
        auto z=iron::unit(cross(along,x));
        for(int i=0;i<sides;++i) {
            const float t=2*pi*i/sides,s=2*pi*(i+1)/sides;
            auto v=x*std::cos(t)+z*std::sin(t), w=x*std::cos(s)+z*std::sin(s);
            if(r2>.0001f) quad(a+v*r1,a+w*r1,b+w*r2,b+v*r2,p);
            else tri(a+v*r1,a+w*r1,b,p);
            if(i>0 && i<sides-1) {
                tri(a+x*r1,a+w*r1,a+v*r1,p);
                if(r2>.0001f) tri(b+x*r2,b+v*r2,b+w*r2,p);
            }
        }
    }
    void rod(Vec3 a,Vec3 b,float r,Paint p){shaft(a,b,r,r,p,4);}
    void hoop(Vec3 o,Vec3 x,Vec3 y,float r,float width,Paint p,int n=20) {
        for(int i=0;i<n;++i) {
            float a=2*pi*i/n,b=2*pi*(i+1)/n;
            auto v=x*std::cos(a)+y*std::sin(a),w=x*std::cos(b)+y*std::sin(b);
            quad(o+v*(r-width),o+w*(r-width),o+w*r,o+v*r,p);
        }
    }
    static Vec3 archPoint(Vec3 center,Vec3 axis,float width,float spring,float rise,float t){
        const float q=.5f+.5f*std::abs(t);
        return center+axis*(width*.5f*t)+up*(spring+rise*std::sqrt(std::max(0.f,1.f-q*q))/.8660254f);
    }
    // Build a pointed arch using two circular arcs meeting at a cusp. The
    // spandrel and jamb leave the full opening below the intrados empty.
    void arch(Vec3 center,Vec3 x,float width,float spring,float rise,float rim,Paint surround,
              bool spandrel=false,float wallTop=0,const Paint* masonry=nullptr,float wallTileM=1.f) {
        const float r=width*.5f;
        for(int side:{-1,1}) {
            auto bottom=center+x*(r*side),top=bottom+up*spring;
            quad(bottom,top,top+x*(rim*side),bottom+x*(rim*side),surround);
        }
        for(int i=0;i<12;++i) {
            float t0=-1+i/6.f,t1=-1+(i+1)/6.f;
            auto a=archPoint(center,x,width,spring,rise,t0),b=archPoint(center,x,width,spring,rise,t1);
            auto c=a+x*(t0*rim)+up*(rim*(1-std::abs(t0)));
            auto d=b+x*(t1*rim)+up*(rim*(1-std::abs(t1)));
            quad(a,b,d,c,surround);
            if(spandrel) {
                // Project the brick course continuously across the arch crown.
                auto upperC=Vec3{c.x,center.y+wallTop,c.z},upperD=Vec3{d.x,center.y+wallTop,d.z};
                tiledQuad(c,d,upperD,upperC,masonry?*masonry:surround,wallTileM);
            }
        }
    }
    static constexpr float windowRim=.085f;
    void window(Vec3 o,Vec3 x,Vec3 inward,float w,float h,Paint frame,Paint glass,bool actualLight,
                const Paint* masonry=nullptr,float wallTop=0,int paneIndex=-1,float thickness=0,float wallTileM=1.f,int district=0) {
        const float r=w*.5f,spring=h*.64f,rise=h-spring;
        const auto recess=inward*(-(thickness>0?std::min(.06f,thickness*.5f):.06f)),face=o+recess;
        const auto outer=thickness>0?inward*(-thickness):recess;
        const bool broken=paneIndex>=0 && (brokenGlass&(1u<<paneIndex));
        if(paneIndex>=0){
            const auto c=o+up*(h*.5f)+inward*.012f;
            data.panes.push_back({paneIndex,world(c),world(c+inward)-world(c),r,h*.5f,broken});
        }
        arch(o,x,w,spring,rise,windowRim,frame,masonry!=nullptr,wallTop,masonry,wallTileM);
        if(thickness>0){
            arch(o+outer,x,w,spring,rise,windowRim,frame,true,wallTop,masonry,wallTileM);
            const auto top=o+up*wallTop,side=x*(r+windowRim);
            tiledQuad(top-side,top+side,top+side+outer,top-side+outer,frame,.8f);
        }
        // Each pane, jamb and recessed arch return shares the very same
        // outline. A grazing view down a corridor cannot see behind the glass.
        for(int i=0;i<12;++i){
            const float l=-1+i/6.f,t=-1+(i+1)/6.f;
            const auto crownL=archPoint(o,x,w,spring,rise,l),crownR=archPoint(o,x,w,spring,rise,t);
            quad(crownL,crownR,crownR+outer,crownL+outer,frame);
            const auto a=face+x*(l*r),b=face+x*(t*r),c=crownR+recess,d=crownL+recess;
            const float u0=(l+1)*.5f,u1=(t+1)*.5f,v0=1-(d.y-face.y)/h,v1=1-(c.y-face.y)/h;
            if(broken){
                // Pointed broken-glass fangs clinging to the upper arch lead & bottom sill.
                if(i%2==0){
                    const float fang=.075f+.018f*float((i*5)%4);
                    const auto tip=(d+c)*.5f-up*fang+inward*.006f;
                    vertex(d,glass,u0,v0);vertex(c,glass,u1,v1);vertex(tip,glass,.5f*(u0+u1),std::min(1.f,.5f*(v0+v1)+fang/h));
                }
                if(i%3==1){
                    const float tooth=.065f+.022f*float((i*3)%3);
                    const auto tip=(a+b)*.5f+up*tooth+inward*.005f;
                    vertex(a,glass,u0,1);vertex(b,glass,u1,1);vertex(tip,glass,.5f*(u0+u1),std::max(0.f,1.f-tooth/h));
                }
                continue;
            }
            vertex(a,glass,u0,1);vertex(b,glass,u1,1);vertex(c,glass,u1,v1);
            vertex(a,glass,u0,1);vertex(c,glass,u1,v1);vertex(d,glass,u0,v0);
        }
        if(broken){
            (void)district;
            // Register a localized exterior view portal just behind the outer
            // jamb reveal so ControlsGL projects the real full-scale 3D
            // roofscape() gothic cityscape strictly through this pointed arch,
            // preserving jagged glass fangs, muntin stubs & reveals in front.
            if(paneIndex>=0){
                const Vec3 portalSill=world(o+outer-inward*.010f);
                const Vec3 portalOut=iron::unit(world(o-inward)-world(o));
                data.windowPortals.push_back({portalSill,portalOut,r,spring,rise,h});
            }
            for(int s:{-1,1}){
                // Side-jamb jagged glass slivers jutting inward into the breach.
                for(int k=0;k<3;++k){
                    const float y0=spring*(.16f+.28f*k),y1=y0+.15f;
                    const float jut=.085f+.025f*float((k+1)%2);
                    const auto p0=face+x*(s*r)+up*y0,p1=face+x*(s*r)+up*y1;
                    const auto tip=face+x*(s*(r-jut))+up*(.5f*(y0+y1))+inward*.008f;
                    const float us=s<0?0.f:1.f,ut=s<0?jut/w:1.f-jut/w;
                    vertex(p0,glass,us,1.f-y0/h);vertex(p1,glass,us,1.f-y1/h);vertex(tip,glass,ut,1.f-.5f*(y0+y1)/h);
                }
            }
            // Scattered fallen glass shards resting along the window sill ledge.
            for(int k=0;k<4;++k){
                const float u=-.62f+.42f*k;
                const auto p=face+x*(u*r)+up*.020f+inward*.018f;
                const auto p1=p+x*.052f-inward*.016f,p2=p+x*.018f+inward*.036f+up*.012f;
                vertex(p,glass,.5f+.5f*u,.92f);vertex(p1,glass,.55f+.5f*u,.96f);vertex(p2,glass,.52f+.5f*u,.88f);
            }
        }
        if(thickness<=0)quad(o-x*r,o+x*r,face+x*r,face-x*r,frame);
        for(int s:{-1,1}) {
            auto at=o+x*(s*r);
            quad(at,at+outer,at+outer+up*spring,at+up*spring,frame);
            if(broken){
                // Splintered muntin stubs anchored cleanly to the sill & upper arch stone.
                const float archTopY=archPoint(o,x,w,spring,rise,s*.35f).y-o.y;
                rod(face+x*(s*r*.35f)+up*.020f,face+x*(s*r*.35f)+up*(.14f+.03f*(s>0)),.024f,frame);
                rod(face+x*(s*r*.35f)+up*(archTopY-.13f),face+x*(s*r*.35f)+up*(archTopY+.015f),.024f,frame);
            }else{
                rod(face+x*(s*r*.35f)+up*.035f,face+x*(s*r*.35f)+up*(h*.82f),.025f,frame);
            }
        }
        const auto sillRail=face+up*.012f;
        rod(sillRail-x*(r+windowRim),sillRail+x*(r+windowRim),.067f,frame);
        if(broken){
            // Snapped transom stubs jutting from left and right jambs.
            rod(face-x*r+up*spring+inward*.02f,face-x*(r*.62f)+up*(spring-.03f)+inward*.02f,.025f,frame);
            rod(face+x*(r*.66f)+up*(spring+.02f)+inward*.02f,face+x*r+up*spring+inward*.02f,.025f,frame);
        }else{
            rod(face-x*r+up*spring+inward*.02f,face+x*r+up*spring+inward*.02f,.027f,frame);
        }
        if(actualLight) fixture(FixtureKind::Window,face+up*(h*.56f),iron::unit(inward-up*.22f),broken);
    }
    void fixture(FixtureKind kind,Vec3 p,Vec3 dir,bool broken=false){
        dir=foldVector(dir);
        if(data.fixtures.size()<6)data.fixtures.push_back({kind,world(p),right*dir.x+up*dir.y+forward*dir.z,broken});
    }
    void lantern(Vec3 foot,FixtureKind kind,float h,bool burn) {
        const bool ember=kind==FixtureKind::Ember;
        Paint glow{ember?Copper:Lancet,ember?Vec3{.99f,.27f,.045f}:
            kind==FixtureKind::Gas?Vec3{.37f,.91f,.77f}:Vec3{1.f,.78f,.40f},true};
        shaft(foot,foot+up*h,.060f,.033f,ironwork,6);
        auto a=foot+up*h;
        shaft(a,a+up*.08f,.038f,.135f,brass,6);
        shaft(a+up*.08f,a+up*.29f,.115f,.143f,glow,6);
        shaft(a+up*.29f,a+up*.38f,.172f,.018f,ironwork,6);
        for(int i=0;i<4;++i) {
            auto dx=Vec3{std::cos(i*pi/2),0,std::sin(i*pi/2)};
            rod(a+up*.08f+dx*.118f,a+up*.29f+dx*.145f,.014f,ironwork);
        }
        if(burn){
            fixture(kind,a+up*.20f,{0,-1,0});
            const Vec3 haloCol=ember?Vec3{1.0f,.46f,.16f}:
                kind==FixtureKind::Gas?Vec3{.36f,.94f,.80f}:Vec3{1.0f,.84f,.50f};
            // Centered 360-degree radial volumetric glow halo around the glass lantern cage (zero downward beam).
            volumetricHalo(a+up*.185f,.62f,haloCol*.90f);
        }
    }
    void skyline(float distance,float shift,int seed) {
        for(int i=-5;i<=5;++i) {
            float x=i*2.4f+shift;
            int v=((i+6)*17+seed*13)%9;
            float h=2.8f+v*.48f,z=distance+float(v%4)*.85f;
            block({x,-5+h*.5f,z},{1.12f,h*.5f,.9f},soot);
            shaft({x,-5+h,z},{x,-5+h+1.5f+v*.28f,z},1.62f,0,slate,4);
            if(v%2) {block({x+.6f,h-5,z+.25f},{.17f,1.24f,.20f},soot);}
        }
    }
    size_t vertexCount() const{return data.mesh.size();}

    // Carve a clearance volume from the district backdrop. Some set pieces
    // (catwalks, choir ribs, hanging pipes) span the entire building. Moving
    // their origin outside the aisle does not keep their triangles outside.
    void clearScenery(size_t first,Vec3 lo,Vec3 hi,const dungeon::Gate* opening=nullptr){
        auto& mesh=data.mesh;
        iron::WorldMesh clipped;
        clipped.reserve(mesh.size()-first);
        using Vertex=iron::WorldVertex;
        for(size_t i=first;i<mesh.size();i+=3){
            std::array<Vertex,12> inside{mesh[i],mesh[i+1],mesh[i+2]};
            auto distance=[&](Vec3 p,int side){
                if(opening){
                    p=p-opening->center;
                    p={p.x*opening->forward.z-p.z*opening->forward.x,p.y,iron::dot(p,opening->forward)};
                }
                switch(side){case 0:return p.x-lo.x;case 1:return hi.x-p.x;
                    case 2:return p.y-lo.y;case 3:return hi.y-p.y;
                    case 4:return p.z-lo.z;default:return hi.z-p.z;}
            };
            auto emit=[&](const auto& polygon,int n){
                for(int j=1;j+1<n;++j)clipped.insert(clipped.end(),{polygon[0],polygon[j],polygon[j+1]});
            };
            bool outside=false;
            for(int side=0;side<6;++side){
                if(distance(inside[0].position,side)<=0 && distance(inside[1].position,side)<=0 &&
                   distance(inside[2].position,side)<=0){outside=true;break;}
            }
            if(outside){emit(inside,3);continue;}
            int count=3;
            for(int side=0;side<6 && count>0;++side){
                std::array<Vertex,12> keep{},discard{};
                int n=0,m=0;
                for(int j=0;j<count;++j){
                    const auto& a=inside[j];const auto& b=inside[(j+1)%count];
                    const float da=distance(a.position,side),db=distance(b.position,side);
                    if(da>=0)keep[n++]=a;
                    if(da<=0)discard[m++]=a;
                    if((da>0 && db<0)||(da<0 && db>0)){
                        const float t=da/(da-db);
                        auto v=a;v.position=a.position+(b.position-a.position)*t;
                        v.color=a.color+(b.color-a.color)*t;
                        v.u=a.u+(b.u-a.u)*t;v.v=a.v+(b.v-a.v)*t;
                        keep[n++]=v;discard[m++]=v;
                    }
                }
                emit(discard,m);inside=keep;count=n;
            }
        }
        mesh.resize(first);
        mesh.insert(mesh.end(),clipped.begin(),clipped.end());
    }
    DungeonArt take(){return std::move(data);}
};

inline constexpr Vec3 across{1,0,0}, depth{0,0,1}, front{0,0,-1};
constexpr Paint rose{Lancet,{.92f,.85f,.81f},true}, fern{Lozenge,{.66f,.91f,.76f},true},
                night{Star,{.69f,.69f,.90f},true}, emberGlow{Copper,{1,.24f,.055f},true};

// Buttressed bays have masonry beside and above each aperture. Repeating
// textured quads preserve the mortar scale even on clerestory-sized walls.
inline void lancetWall(Workshop& w,Vec3 start,Vec3 axis,Vec3 inward,int bays,float span,
                       float bottom,float sill,float h,Paint wall,Paint frame,Paint glass) {
    float width=span*.60f,top=sill+h+.46f;
    for(int i=0;i<bays;++i) {
        Vec3 p=start+axis*(span*(i+.5f));
        float pier=(span-width)*.5f-Workshop::windowRim;
        w.panel(p-axis*(span*.5f)+up*bottom,axis*span,up*(sill-bottom),wall,1.4f);
        for(int s:{-1,1}) {
            w.panel(p+axis*(s<0?-span*.5f:width*.5f+Workshop::windowRim)+up*sill,axis*pier,up*(top-sill),wall,1.4f);
        }
        auto o=p+up*sill;
        w.window(o,axis,inward,width,h,frame,glass,i==bays/2,&wall,h+.46f,-1,0,1.4f);
        w.rod(p-axis*(span*.5f)+up*top,p+axis*(span*.5f)+up*top,.11f,frame);
    }
}

inline void quarantine(Workshop& w,float x,float z,int part) {
    for(int i=-1;i<=1;++i) {
        const float cx=i*2.4f, back=z+.20f*(i!=0), cornice=3.55f+.42f*((i+part+2)%3);
        const float sill=.67f;
        w.panel({cx-1.19f,-2.1f,back},across*2.38f,up*2.77f,soot,.94f);
        for(int s:{-1,1}) {
            w.panel({cx+(s<0?-1.19f:.61f),sill,back},across*.58f,up*(cornice-sill),soot,1);
            w.block({cx+s*1.12f,1.15f,back-.07f},{.10f,1.88f,.10f},stone);
        }
        // Projecting three-light oriel with an ogee hood and narrow sash bars.
        auto o=Vec3{cx,sill,back};
        w.panel(o-across*.62f+up*1.85f,across*1.24f,up*(cornice-sill-1.85f),soot,1.1f);
        std::array<Vec3,4> footprint{{o-across*.61f,o-across*.37f+front*.32f,
                                      o+across*.37f+front*.32f,o+across*.61f}};
        for(int k=0;k<3;++k) {
            auto a=footprint[k],b=footprint[k+1];
            w.quad(a,b,b+up*1.83f,a+up*1.83f,{Lozenge,{.97f,.79f,.46f},i==0});
            for(float h:{.50f,1.04f,1.58f,1.84f})w.rod(a+up*h,b+up*h,.029f,oak);
            w.rod(a,a+up*1.85f,.04f,stone);
            w.quad(a+up*1.85f,b+up*1.85f,(b-o)*.86f+o+up*2.10f,(a-o)*.86f+o+up*2.10f,slate);
        }
        w.rod(footprint.back(),footprint.back()+up*1.85f,.04f,stone);
        for(int s:{-1,1}){
            auto bracket=o+across*(s*.38f);
            w.rod(bracket-up*.32f,bracket+front*.29f,.06f,stone);
            w.block({cx+s*.88f,sill+1.04f,back-.035f},{.13f,.69f,.048f},oak);
        }
        if(i==0)w.fixture(FixtureKind::Window,o+up*1.05f+front*.34f,front);
        w.tri({cx-1.3f,cornice,back},{cx+1.3f,cornice,back},{cx,cornice+1.68f,back},soot);
        for(int s:{-1,1}) {
            w.rod({cx+s*1.38f,cornice-.04f,back-.06f},{cx,cornice+1.78f,back-.06f},.09f,slate);
            w.block({cx+s*.88f,cornice+.55f,back+.4f},{.13f,.93f,.19f},soot);
            w.block({cx+s*.88f,cornice+1.46f,back+.4f},{.19f,.075f,.24f},stone);
        }
        w.block({cx,sill-.06f,back-.13f},{.83f,.09f,.23f},stone);
        if(i==0) {
            Vec3 seal{cx,cornice+.26f,back-.07f};
            w.hoop(seal,across,up,.31f,.09f,brass,12);
            w.rod(seal-up*.3f,seal+up*.3f,.025f,brass);
        }
    }
    // A wrought sign projects from a side wing above the entry causeway.
    w.rod({-x,.43f,z*.15f},{-x,2.52f,z*.15f},.055f,ironwork);
    w.rod({-x,2.48f,z*.15f},{-x+.97f,2.48f,z*.15f},.042f,ironwork);
    w.rod({-x,2.10f,z*.15f},{-x+.52f,2.48f,z*.15f},.028f,ironwork);
    w.block({-x+.64f,2.17f,z*.15f},{.27f,.21f,.033f},{Gilt,{.78f,.52f,.24f}});
    w.skyline(z+2.2f,.6f,part);
}

inline void theatre(Workshop& w,float x,float z,int part,float aisleRadius) {
    constexpr Paint porcelain{Tilework,{.67f,.76f,.66f}};
    lancetWall(w,{-4.2f,0,z+.66f},across,front,3,2.8f,-2.1f,1.65f,2.75f,porcelain,oak,fern);
    // Three concentric horseshoe tiers, broken at the central demonstration aisle.
    const float radius=std::max(std::min(x,z)*.74f,aisleRadius+.42f);
    for(int tier=0;tier<3;++tier) {
        float r=radius+tier*.37f,y=.28f+tier*.32f;
        for(int i=0;i<16;++i) {
            if(i==7 || i==8)continue;
            float a=pi*(i/16.f-.5f),b=pi*((i+1)/16.f-.5f);
            auto v=Vec3{std::sin(a),0,std::cos(a)},q=Vec3{std::sin(b),0,std::cos(b)};
            auto seat=up*y, rail=seat+up*.33f;
            w.quad(seat+v*r,seat+q*r,seat+q*(r+.33f),seat+v*(r+.33f),oak);
            w.quad(seat+v*r,seat+q*r,seat+q*r-up*.24f,seat+v*r-up*.24f,porcelain);
            w.rod(rail+v*(r+.32f),rail+q*(r+.32f),.035f,brass);
            w.rod(seat+v*(r+.32f),rail+v*(r+.32f),.023f,ironwork);
        }
    }
    float side=part%2?-1.f:1.f;
    Vec3 slab{side*.67f,.64f,z-.62f};
    w.block(slab,{.38f,.10f,.89f},porcelain);
    for(int sign:{-1,1})w.shaft(slab+depth*(sign*.58f)-up*1.5f,slab+depth*(sign*.58f),.14f,.11f,ironwork);
    // A lowered six-light theatre fitting has a surgical mirror under its rim.
    auto pivot=Vec3{-.38f,2.68f,z-.66f};
    w.rod(pivot,pivot+up*2.8f,.04f,ironwork);
    w.hoop(pivot,across,depth,.94f,.10f,brass);
    for(int i=0;i<6;++i) {
        float a=2*pi*i/6;auto rim=pivot+Vec3{std::cos(a)*.89f,0,std::sin(a)*.89f};
        w.rod(pivot+up*.57f,rim,.038f,brass);
        w.shaft(rim-up*.31f,rim,.15f,.07f,porcelain);
        w.shaft(rim-up*.32f,rim-up*.28f,.12f,.13f,{Lozenge,{.88f,.90f,.63f},true});
    }
    w.fixture(FixtureKind::Gas,pivot-up*.32f,{0,-1,0});
}

inline void pumpworks(Workshop& w,float x,float z,int part) {
    lancetWall(w,{-4.5f,0,z+.8f},across,front,5,1.8f,-2.2f,2.6f,1.45f,soot,ironwork,fern);
    constexpr Paint furnace{Copper,{.50f,.244f,.13f}};
    for(int s:{-1,1}) {
        auto o=Vec3{s*1.46f,.63f,z-.66f};
        w.shaft(o-depth*1.25f,o+depth*1.25f,.71f,.73f,furnace,12);
        for(float dz:{-.76f,.78f})w.block(o+depth*dz-up*.87f,{.55f,.29f,.18f},soot);
        for(float dz:{-1.25f,-.68f,0.f,.68f,1.25f})
            w.shaft(o+depth*dz,o+depth*(dz+.065f),.758f,.758f,ironwork,12);
        w.hoop(o-depth*1.30f,across,up,.54f,.09f,brass,12);
        w.block(o-depth*1.29f,{.36f,.21f,.025f},emberGlow);
        for(int i=-2;i<=2;++i)w.rod(o-depth*1.33f+across*(i*.13f)-up*.23f,
                                     o-depth*1.33f+across*(i*.13f)+up*.23f,.025f,ironwork);
        w.shaft(o+up*.67f,o+up*(2.88f+s*.34f),.23f,.19f,furnace);
        w.shaft(o+up*(2.88f+s*.34f),o+up*(2.88f+s*.34f)+depth*2.3f,.20f,.20f,green);
        if(s==(part%2?1:-1))w.fixture(FixtureKind::Ember,o-depth*1.34f,front);
    }
    Vec3 hub{-.73f,2.58f,z+.09f};
    w.hoop(hub,across,up,1.14f,.14f,ironwork,20);
    w.hoop(hub+front*.025f,across,up,.84f,.045f,brass,20);
    for(int k=0;k<8;++k){float a=k*pi/4;w.rod(hub,hub+Vec3{std::sin(a),std::cos(a),0}*1.02f,.044f,ironwork);}
    w.shaft(hub+front*.1f,hub+depth*.55f,.14f,.19f,brass,8);
    for(int s:{-1,1}) w.rod({s*x,3.6f,-z},{s*x,3.6f,z},.13f,furnace);
}

inline void conservatory(Workshop& w,float x,float z,int part) {
    constexpr Paint leaves{Linen,{.33f,.59f,.27f}};
    auto glazed=Paint{Lozenge,{.52f,.63f,.56f}};
    for(int i=0;i<6;++i) {
        float a=-z+2*z*i/6,b=-z+2*z*(i+1)/6;
        for(int s:{-1,1}) {
            w.block({s*x,.02f,(a+b)/2},{.13f,.35f,(b-a)/2},stone);
            w.rod({s*x,.3f,a},{s*x,2.7f,a},.049f,green);
            w.rod({s*x,2.7f,a},{s*x*.52f,4.05f,a},.065f,green);
            w.rod({s*x*.52f,4.05f,a},{0,4.58f,a},.045f,green);
            if((i+part)%3!=1) {
                w.quad({s*x,2.72f,a+.03f},{s*x,2.72f,b-.03f},
                       {s*x*.52f,4.04f,b-.03f},{s*x*.52f,4.04f,a+.03f},glazed);
                w.quad({s*x,.33f,a+.04f},{s*x,.33f,b-.04f},
                       {s*x,2.64f,b-.04f},{s*x,2.64f,a+.04f},glazed);
            }
        }
    }
    lancetWall(w,{-x,0,z},across,front,3,2*x/3,-1,.34f,2.65f,green,brass,fern);
    for(int s:{-1,1}) {
        Vec3 vase{s*(x-1.15f),.12f,z-.80f+(part%2?.30f:0)};
        w.shaft(vase-up*.68f,vase,.38f,.26f,stone,8);
        w.shaft(vase,vase+up*.58f,.29f,.47f,stone);
        auto stem=vase+up*.52f;
        for(int i=0;i<4;++i){
            auto tip=stem+Vec3{.11f*s,.46f,-.09f};w.shaft(stem,tip,.105f-i*.020f,.091f-i*.02f,oak,6);
            for(int j:{-1,1}){
                auto end=tip+Vec3{j*(.29f+i*.07f),.30f,.12f*j};
                w.rod(stem+up*.23f,end,.029f,oak);
                w.quad(end,end+Vec3{-.15f,.08f,.10f},end+Vec3{-.05f,.32f,.04f},end+Vec3{.09f,.13f,-.08f},leaves);
            }stem=tip;
        }
    }
    w.skyline(z+3,0,part+8);
}

inline void chancel(Workshop& w,float x,float z,int part) {
    // Three real openings: a tall central choir window with stone wheel and
    // narrower flanking lights. Mirrors of its columns descend into the water.
    Vec3 roseCenter{0,2.64f,z+.16f};
    float radius=1.36f;const int petals=10;
    // A great wheel replaces the central wall. Each wedge connects a circular
    // aperture to the rectangular masonry surround, leaving the glass recessed.
    for(int i=0;i<40;++i) {
        auto radial=[](int t) {float a=t*2*pi/40;return Vec3{std::cos(a),std::sin(a),0};};
        auto v=radial(i),q=radial(i+1);
        auto outer=[](Vec3 d){return d*(1.98f/std::max(std::abs(d.x),std::abs(d.y)));};
        w.quad(roseCenter+v*radius,roseCenter+q*radius,roseCenter+outer(q),roseCenter+outer(v),stone);
        auto back=roseCenter+depth*.17f;
        w.quad(roseCenter+v*radius,roseCenter+q*radius,back+q*radius,back+v*radius,stone);
        w.tri(back,back+v*radius,back+q*radius,(i/4)%2?rose:night);
    }
    w.hoop(roseCenter+front*.04f,across,up,radius+.04f,.085f,pale,40);
    w.hoop(roseCenter+front*.05f,across,up,radius*.68f,.046f,pale,30);
    w.hoop(roseCenter+front*.07f,across,up,.34f,.060f,brass,20);
    for(int i=0;i<petals;++i) {
        float a=i*2*pi/petals; auto v=Vec3{std::cos(a),std::sin(a),0};
        w.rod(roseCenter+v*.31f+front*.04f,roseCenter+v*(radius-.045f)+front*.04f,.032f,pale);
        auto petal=Vec3{std::cos(a+pi/petals),std::sin(a+pi/petals),0};
        w.hoop(roseCenter+petal*.82f+front*.065f,across,up,.235f,.045f,pale,12);
    }
    w.fixture(FixtureKind::Window,roseCenter+front*.18f,{0,-.18f,-1});
    for(int side:{-1,1}) {
        auto light=Vec3{side*2.60f,.06f,z+.20f};
        w.window(light,across,front,.80f,3.84f,stone,rose,false);
        w.shaft(light+across*(side*.64f)-up*1.2f,light+across*(side*.64f)+up*4.52f,.24f,.18f,pale,8);
        w.block(light+up*.03f,{.65f,.55f,.30f},stone);
    }
    w.arch({0,-1.04f,z+.16f},across,1.86f,.58f,1.05f,.15f,stone,true,1.74f);
    for(int i=-1;i<=1;++i) {
        float dz=i*z*.78f;
        for(int s:{-1,1}) {
            Vec3 col{s*(x-.36f),-2.65f,dz};
            w.shaft(col,col+up*5.8f,.28f,.26f,pale,8);
            w.shaft(col+up*5.65f,col+up*5.95f,.27f,.42f,pale,8);
        }
        w.arch({0,3.2f,dz},across,2*(x-.36f),.08f,2.0f,.18f,pale);
    }
    w.panel({-x-1,-1.05f,-z-2},across*(2*x+2),depth*(2*z+4),water,1.6f);
    // Reflected strips below the chancel break up the flooded foundation.
    for(int i=0;i<10;++i) {
        float xx=(i%3-1)*x*.58f, dz=((i*11+part*3)%13-6)*.34f;
        w.quad({xx-.11f,-1.043f,dz},{xx+.32f,-1.043f,dz+.014f},
               {xx+.25f,-1.043f,dz+.036f},{xx-.21f,-1.043f,dz+.030f},{Water,{.25f,.42f,.39f}});
    }
}

inline void scriptorium(Workshop& w,float x,float z,int part) {
    lancetWall(w,{-3.6f,0,z+.20f},across,front,3,2.4f,-3.2f,1.0f,3.9f,soot,brass,night);
    const std::array<Paint,4> books{{cloth,green,oak,{Linen,{.30f,.25f,.38f}}}};
    for(int side:{-1,1}) {
        float edge=side*(x-.13f);
        w.block({edge,1.25f,0},{.14f,2.3f,z},oak);
        for(int tier=0;tier<6;++tier) {
            float y=-.48f+tier*.62f;
            w.block({edge-side*.18f,y,0},{.21f,.04f,z},oak);
            for(int k=0;k<16;++k){
                float pos=-z+(k+.5f)*z/8;
                float h=.14f+((k*17+tier*9+part)%6)*.033f;
                w.block({edge-side*.18f,y+h,pos},{.13f,h,std::min(.14f,z*.05f)},books[(k*7+tier+part)%4]);
                if(k%3==0)w.block({edge-side*.312f,y+h*1.42f,pos},{.005f,.014f,.078f},brass);
            }
        }
    }
    Vec3 planet{.46f,2.58f,z-.66f};
    w.rod(planet+up*.81f,planet+up*2.52f,.05f,brass);
    w.hoop(planet,across,up,.83f,.055f,brass,24);
    w.hoop(planet,{.85f,0,.53f},{-.18f,.94f,.29f},1.09f,.054f,gilding,24);
    w.hoop(planet,{.95f,.30f,0},depth,.97f,.05f,green,24);
    w.shaft(planet-up*.34f,planet,.10f,.36f,{Star,{.59f,.49f,.35f},true},10);
    w.shaft(planet,planet+up*.34f,.36f,.075f,{Star,{.59f,.49f,.35f},true},10);
}

inline void viaduct(Workshop& w,float x,float z,int part) {
    // A double-storey aqueduct can be seen through the railings on three sides.
    for(int row=0;row<2;++row) {
        float back=z+1.45f+row*1.15f;
        float y=-5.65f+row*3.2f;
        for(int i=-2;i<=2;++i) {
            float cx=i*2.75f;
            w.arch({cx,y,back},across,2.2f,1.95f,.95f,.24f,stone,true,3.04f);
            w.block({cx-1.37f,y+1.50f,back+.16f},{.26f,1.52f,.38f},soot);
        }
        w.panel({-6.85f,y+3.04f,back},across*13.72f,up*.29f,soot,1.4f);
        if(row)for(int i=-10;i<=10;++i) {
            float cx=i*.62f;
            w.rod({cx,y+3.30f,back},{cx,y+3.93f,back},.026f,ironwork);
            w.rod({cx,y+3.91f,back},{cx+.62f,y+3.91f,back},.034f,ironwork);
        }
    }
    for(int s:{-1,1}) {
        Vec3 p{s*(x-.20f),-4.2f,z*.78f};
        w.block(p+up*2.38f,{.50f,2.38f,.54f},soot);
        w.block(p+up*4.83f,{.59f,.12f,.64f},stone);
        w.shaft(p+up*4.93f,p+up*6.84f,.44f,.30f,{Reeding,{.39f,.35f,.32f}},8);
        w.shaft(p+up*6.78f,p+up*8.18f,.42f,0,slate,6);
    }
    w.skyline(z+4.0f,.35f,part+11);
    w.lantern({x-.20f,.85f,z*.8f},FixtureKind::Gas,1.1f,true);
}

inline void reliquary(Workshop& w,float x,float z,int part) {
    // Upside-down apse: lower pinnacles point into the well and the reliquary
    // hangs at eye level from crossed chains. The route stays on the upper lip.
    // A wall of tall red funeral cloths frames the suspended shrine. The high
    // windows are interrupted by inverted baldachins and a black open apse.
    for(int side:{-1,1}) {
        float wall=side*(x-.54f);
        Vec3 o{wall,.27f,z+.36f};
        w.window(o,across,front,.72f,3.28f,brass,night,side>0);
        auto clothTop=Vec3{side*1.55f,4.50f,z+.19f};
        w.rod(clothTop-across*.47f,clothTop+across*.47f,.055f,brass);
        auto low=clothTop-up*2.35f;
        w.quad(low-across*.38f,low+across*.38f,clothTop+across*.38f,clothTop-across*.38f,cloth);
        w.tri(low-across*.38f,low+across*.38f,low-up*.43f,cloth);
        w.hoop(low+up*.64f+front*.014f,across,up,.21f,.028f,gilding,12);
        w.rod(low+up*.28f+front*.02f,low+up*.99f+front*.02f,.018f,brass);
    }
    w.arch({0,-4.60f,z+.52f},across,3.01f,6.25f,2.37f,.21f,{Marble,{.32f,.24f,.32f}},true,9.7f);
    for(int i=-1;i<=1;++i)for(int s:{-1,1}) {
        Vec3 capital{s*(x-.52f),2.46f,i*z*.69f};
        w.shaft(capital,capital+up*2.36f,.38f,.21f,stone,6);
        w.shaft(capital-up*1.6f,capital,.09f,.46f,{Reeding,{.46f,.37f,.38f}},6);
        w.shaft(capital-up*3.08f,capital-up*1.6f,0,.20f,brass,6);
        w.rod(capital+up,{-capital.x,5.82f,capital.z},.092f,stone);
    }
    Vec3 c{0,1.92f,z-.8f};
    for(int i=0;i<8;++i) {
        float a=2*pi*i/8; Vec3 d{std::sin(a),0,std::cos(a)};
        w.rod(c+d*.56f+up*.55f,c+d*.37f-up*.43f,.042f,brass);
        if(i%2==0)w.rod(c+d*.56f+up*.60f,c+d*1.9f+up*2.9f,.020f,ironwork);
    }
    w.hoop(c+up*.55f,across,depth,.63f,.14f,gilding,8);
    w.shaft(c+up*.55f,c+up*1.06f,.64f,.17f,gilding,8);
    w.shaft(c-up*.44f,c-up*.17f,.38f,.47f,green,8);
    w.shaft(c-up*.72f,c-up*.42f,.025f,.37f,gilding,8);
    w.shaft(c-up*.23f,c+up*.07f,.035f,.24f,{Lancet,{.84f,.27f,.16f},true},6);
    w.shaft(c+up*.07f,c+up*.41f,.24f,0,{Lancet,{.84f,.27f,.16f},true},6);
    w.fixture(FixtureKind::Ember,c,{0,-1,0});
    w.skyline(z+4.5f,.7f,part+20);
}

// Side aisles and foundations continue around the chart. Turning around a
// physical corner reveals another elevation rather than the edge of a set.
inline void envelope(Workshop& w,float x,float z,int level,int part) {
    if(level==0) {
        w.panel({-x-3,-.57f,-z-3},across*(2*x+6),depth*(2*z+6),{Brick,{.28f,.26f,.26f}},.8f);
        const int halfBays=std::max(2,int(std::ceil((z+1.5f)/2.2f)));
        const Paint warmWindow{Lozenge,{.94f,.72f,.36f},true};
        for(int side:{-1,1}) {
            float wall=side*(x+.68f);
            for(int bay=-halfBays;bay<=halfBays;++bay) {
                float cz=bay*2.2f,top=2.68f+.45f*(((bay+part+8)%3+3)%3);
                w.panel({wall,-.57f,cz-1.06f},depth*2.12f,up*(top+.57f),soot,1.1f);
                // Projecting stone buttress pier between bays for crisp 3D relief.
                w.block({wall-side*.12f,top*.42f,cz-1.08f},{.14f,top*.52f,.14f},stone,.9f);
                auto door=Vec3{wall-side*.025f,-.55f,cz};
                w.block(door+up*.79f,{.05f,.79f,.39f},oak);
                w.arch(door-across*(side*.08f),depth,.82f,1.20f,.43f,.083f,stone);
                // Upper lit lancet dormer window set into the facade.
                if((bay+part+8)%2==0){
                    const Vec3 win{wall-side*.06f,1.88f,cz};
                    w.block(win,{.05f,.34f,.24f},stone);
                    w.block(win-across*(side*.045f),{.015f,.28f,.17f},warmWindow);
                }
                w.block(door+up*(top+.34f),{.15f,.12f,1.12f},stone);
                w.tri({wall,top,cz-1.08f},{wall,top,cz+1.08f},{wall,top+1.14f,cz},slate);
                w.rod({wall-side*.14f,top,cz-1.08f},{wall-side*.14f,top+1.15f,cz},.065f,stone);
                if(bay==0)w.lantern(door-across*(side*.26f)+depth*.52f,FixtureKind::Sconce,.93f,true);
            }
            // Second deeper building row behind the front street wall for real
            // multi-plane architectural parallax when viewed from Escher flights.
            const float backWall=side*(x+3.8f);
            for(int bay=-halfBays;bay<=halfBays;++bay){
                const float cz=bay*2.5f+.9f;
                const float h=3.8f+.65f*(((bay*3+part+12)%4+4)%4);
                w.block({backWall,h*.5f-1.2f,cz},{.95f,h*.5f+1.2f,1.08f},soot,1.4f);
                w.tri({backWall-side*.96f,h,cz-1.12f},{backWall-side*.96f,h,cz+1.12f},{backWall-side*.96f,h+1.45f,cz},slate);
                if((bay+part+12)%3==0)
                    w.block({backWall-side*.98f,h-.85f,cz},{.02f,.36f,.22f},warmWindow);
            }
        }
        for(int side:{-1,1})w.block({side*(x-.15f),-.30f,-z-.36f},{.70f,.27f,.24f},stone);
        w.panel({-x-1.2f,-.57f,-z-.55f},across*(2*x+2.4f),up*2.8f,soot,1.1f);
        w.arch({0,-.57f,-z-.47f},across,1.12f,1.56f,.67f,.12f,stone);
        return;
    }
    if(level==6) {
        for(int side:{-1,1}) {
            auto axis=depth,center=Vec3{side*(x+1.15f),-3.8f,0};
            for(int i=-1;i<=1;++i)w.arch(center+axis*(i*2.65f),axis,2.26f,2.1f,1.0f,.15f,soot,true,3.45f);
            w.rod(center+up*3.53f-axis*3.9f,center+up*3.53f+axis*3.9f,.12f,stone);
        }
        // A causeway disappearing obliquely behind the route.
        for(int i=-2;i<=2;++i) {
            Vec3 o{i*1.62f,-3.58f,-z-1.25f-i*.65f};
            w.arch(o,iron::unit({1,0,-.4f}),1.52f,1.72f,.70f,.15f,stone,true,2.64f);
        }
        return;
    }
    const bool glass=level==3;
    const float baseline=level==4?-1.02f:level==7?-4.60f:-1.20f;
    Paint lower=level==1?Paint{Tilework,{.52f,.57f,.46f}}:(level==5?oak:level==3?green:soot);
    Paint pier=level==2?ironwork:(level==7?gilding:(level==3?green:stone));
    float h=level==4?4.75f:(level==7?4.2f:3.5f);
    // Ceiling ribs at walking-scale intervals reveal the volume above the route.
    if(!glass) {
        float crown=h+(level==2?.42f:1.26f);
        for(int side:{-1,1}) {
            for(int i=0;i<3;++i) {
                float a=-z+i*2*z/3,b=-z+(i+1)*2*z/3;
                const auto roof=level==5?oak:slate;
                const float ridge=crown+.29f;
                w.tiledQuad({side*x,h,a},{side*x,h,b},{side*x*.38f,crown,b},{side*x*.38f,crown,a},roof,1.f);
                w.tiledQuad({side*x*.38f,crown,a},{side*x*.38f,crown,b},{0,ridge,b},{0,ridge,a},roof,1.f);
                // Close the eave return and the two gable ends at this roof,
                // including when the surrounding district is drawn inverted.
                w.tiledQuad({side*x,h,a},{side*x,h,b},{side*(x+.18f),h,b},{side*(x+.18f),h,a},pier,1.f);
                if(i==0 || i==2){
                    const float end=i==0?a:b;
                    w.tri({side*x,h,end},{side*x*.38f,h,end},{side*x*.38f,crown,end},roof);
                    w.tiledQuad({side*x*.38f,h,end},{0,h,end},{0,ridge,end},{side*x*.38f,crown,end},roof,1.f);
                }
                if(level!=2) {
                    w.rod({side*x,h-.53f,a},{side*x*.41f,crown-.08f,a},.074f,pier);
                    w.rod({side*x*.41f,crown-.08f,a},{0,crown+.21f,a},.058f,pier);
                }
            }
        }
    }
    if(level!=3 && level!=5) {
        for(int side:{-1,1}) {
            auto in=across*(-side),ax=depth;float wall=side*(x+.18f);
            for(int i=0;i<3;++i) {
                Vec3 o{wall,baseline,-z+i*2*z/3};float span=z*2/3;
                // Stone or wood wainscoting, spaced pilasters, and an upper gallery.
                w.panel(o,ax*span,up*(1.04f-baseline),lower,1.0f);
                w.panel(o+up*(h-baseline-.50f),ax*span,up*.53f,lower,1.1f);
                w.shaft(o+in*.12f,o+in*.12f+up*(h-baseline),.16f,.115f,pier,6);
                w.rod(o+up*(1.06f-baseline),o+ax*span+up*(1.06f-baseline),.087f,pier);
                auto ctr=o+ax*(span*.5f)+up*(1.08f-baseline);
                if(level==2) {
                    w.rod(ctr-ax*span*.50f+up*.89f,ctr+ax*span*.50f+up*.89f,.17f,green);
                    w.quad(ctr-ax*(span*.43f),ctr+ax*(span*.43f),ctr+ax*(span*.43f)+up*1.24f,ctr-ax*(span*.43f)+up*1.24f,{Iron,{.28f,.33f,.34f}});
                } else {
                    w.arch(ctr,ax,span*.81f,h-2.72f,1.06f,.093f,pier);
                    if(level==1) {
                        w.panel(ctr-ax*span*.32f,ax*span*.64f,up*(h-1.65f),{Linen,{.20f,.092f,.098f}},1.5f);
                    }
                }
            }
        }
    }
    // Rear entrance is also a composed elevation when the next physical turn reverses the view.
    for(int side:{-1,1}) {
        float xx=side*(x*.5f+.39f);
        w.panel({xx-(x-.78f)*.5f,baseline,-z-.35f},across*(x-.78f),up*(h-baseline),lower,1.3f);
    }
    w.arch({0,baseline,-z-.35f},across,1.55f,1.48f-baseline,1.13f,.14f,pier,true,h-baseline);
    if(level==1 || level==2 || level==3 || level==5)
        w.panel({-x,-.48f,-z},across*(2*x),depth*(2*z),level==1?lower:deck[level],1.2f);
}

// Optional display aperture override, in this room's chart coordinates.
// Gate identity remains the destination; traversal retains the physical gate.
struct FloorGateBand { int destination; Vec3 center; float halfWidth; };

// Cut the existing floor into non-overlapping material polygons. The inlay
// lives in the paving plane itself, including the reciprocal room's half.
inline void floorWithThresholds(Workshop& w,const dungeon::DungeonRoom& room,
                                std::array<Vec3,4> quad,Paint material,
                                const std::vector<FloorGateBand>& floorBands){
    // Most tiles are nowhere near a threshold. Keep their exact original
    // two triangles and UVs, and allocate nothing for their paving geometry.
    std::array<dungeon::Gate,4> resolved{};
    std::array<bool,4> exists{true,true,bool(room.branch),bool(room.crossroad)};
    resolved[0]=room.entry;resolved[1]=room.exit;
    if(room.branch)resolved[2]=*room.branch;
    if(room.crossroad)resolved[3]=*room.crossroad;
    for(size_t i=0;i<resolved.size();++i)if(exists[i])
        for(const auto& override:floorBands)if(override.destination==resolved[i].destination){
            if(override.halfWidth>0 && std::isfinite(override.halfWidth) &&
               std::isfinite(override.center.x) && std::isfinite(override.center.y) &&
               std::isfinite(override.center.z)){
                resolved[i].center=override.center;resolved[i].halfWidth=override.halfWidth;
            }
            break;
        }
    struct FloorCut {
        Vec3 center,forward;
        float halfWidth,halfDepth;
        bool opening;
    };
    std::array<FloorCut,5> cuts{};
    size_t count=0;
    for(size_t i=0;i<resolved.size();++i){
        const auto& gate=resolved[i];
        if(exists[i] && gate.destination>=0)
            cuts[count++]={gate.center,gate.forward,gate.halfWidth,.09f,false};
    }
    if(room.hazard && room.hazard->hasPit()){
        const auto& h=*room.hazard;
        cuts[count++]={h.center,h.forward,h.halfWidth,h.halfLength,true};
    }
    std::array<Vec3,4> world;
    for(size_t i=0;i<quad.size();++i)world[i]=w.world(quad[i]);
    auto touches=[&](const FloorCut& cut){
        const Vec3 horizontal{cut.forward.x,0,cut.forward.z};
        if(iron::length(horizontal)<.001f)return false;
        const auto f=iron::unit(horizontal);const Vec3 side{-f.z,0,f.x};
        float fmin=1e9f,fmax=-1e9f,smin=1e9f,smax=-1e9f,ymin=1e9f,ymax=-1e9f;
        for(const auto point:world){
            const auto d=point-cut.center;const float along=iron::dot(d,f),across=iron::dot(d,side);
            fmin=std::min(fmin,along);fmax=std::max(fmax,along);
            smin=std::min(smin,across);smax=std::max(smax,across);
            ymin=std::min(ymin,d.y);ymax=std::max(ymax,d.y);
        }
        return fmin<cut.halfDepth && fmax>-cut.halfDepth && smin<cut.halfWidth &&
               smax>-cut.halfWidth && ymin<.20f && ymax>-.20f;
    };
    if(std::none_of(cuts.begin(),cuts.begin()+count,touches)){
        w.tiledQuad(quad[0],quad[1],quad[2],quad[3],material,.8f);
        return;
    }
    using Polygon=std::vector<Vec3>;
    struct Piece { Polygon points; Paint paint; };
    std::vector<Piece> pieces{{Polygon(quad.begin(),quad.end()),material}};
    const Paint band{Reeding,{.40f,.285f,.15f}};
    auto cut=[](const Polygon& p,auto distance,bool inside){
        Polygon result;
        if(p.empty())return result;
        auto previous=p.back();float old=distance(previous);bool oldIn=inside?old>=0:old<0;
        for(auto current:p){
            const float value=distance(current);const bool in=inside?value>=0:value<0;
            if(in!=oldIn){
                const float denom=old-value;
                if(std::abs(denom)>1e-9f)result.push_back(previous+(current-previous)*(old/denom));
            }
            if(in)result.push_back(current);
            previous=current;old=value;oldIn=in;
        }
        return result;
    };
    for(size_t i=0;i<count;++i){
        const auto& gate=cuts[i];
        if(!touches(gate))continue;
        const Vec3 horizontal{gate.forward.x,0,gate.forward.z};
        if(iron::length(horizontal)<.001f)continue;
        const auto f=iron::unit(horizontal);
        const Vec3 side{-f.z,0,f.x};
        const auto center=gate.center;
        const float depth=gate.halfDepth;
        auto signedDistance=[&](Vec3 local,int plane){
            const auto d=w.world(local)-center;
            switch(plane){
                case 0:return depth+iron::dot(d,f);
                case 1:return depth-iron::dot(d,f);
                case 2:return gate.halfWidth+iron::dot(d,side);
                default:return gate.halfWidth-iron::dot(d,side);
            }
        };
        std::vector<Piece> next;
        for(auto& piece:pieces){
            Polygon inside=std::move(piece.points);
            for(int plane=0;plane<4 && !inside.empty();++plane){
                auto distance=[&](Vec3 p){return signedDistance(p,plane);};
                auto outside=cut(inside,distance,false);
                if(outside.size()>=3)next.push_back({std::move(outside),piece.paint});
                inside=cut(inside,distance,true);
            }
            if(inside.size()>=3){
                float floorY=0;
                for(const auto point:inside)floorY+=w.world(point).y;
                floorY/=inside.size();
                // A winding room can contain another storey at the same XZ.
                const bool sameDeck=std::abs(floorY-gate.center.y)<.20f;
                if(sameDeck && gate.opening)continue;
                const auto paint=sameDeck?band:piece.paint;
                next.push_back({std::move(inside),paint});
            }
        }
        pieces=std::move(next);
    }
    for(const auto& piece:pieces)for(size_t i=1;i+1<piece.points.size();++i){
        const auto a=piece.points[0],b=piece.points[i],c=piece.points[i+1];
        if(iron::length(iron::cross(b-a,c-a))>1e-8f)
            w.tiledFloorTriangle(a,b,c,piece.paint,.8f);
    }
}

inline void paving(Workshop& w,const dungeon::DungeonRoom& room,
                   const std::vector<FloorGateBand>& floorBands={}) {
    auto surface=deck[room.level];
    float minFloorY=1e8f;
    for(const auto& f:room.floors)
        minFloorY=std::min({minFloorY,f.height(f.minX,f.minZ),f.height(f.maxX,f.maxZ)});
    for(const auto& s:room.sectors)
        for(const auto& p:s.corners)minFloorY=std::min(minFloorY,p.y);
    if(!std::isfinite(minFloorY) || minFloorY>1e7f)minFloorY=0.f;
    // Compute global stair step grids along X and Z so side-by-side stair
    // WalkRects always share identical tread heights and riser planes.
    float stairMinX=1e9f,stairMaxX=-1e9f,stairMinZ=1e9f,stairMaxZ=-1e9f;
    for(const auto& f:room.floors){
        if(f.surface!=dungeon::Surface::Stairs)continue;
        if(std::abs(f.slopeX)>.0001f){stairMinX=std::min(stairMinX,f.minX);stairMaxX=std::max(stairMaxX,f.maxX);}
        if(std::abs(f.slopeZ)>.0001f){stairMinZ=std::min(stairMinZ,f.minZ);stairMaxZ=std::max(stairMaxZ,f.maxZ);}
    }
    const int globalStepsX=(stairMaxX>stairMinX+1e-4f)?std::max(1,int(std::ceil((stairMaxX-stairMinX)/.16f))):0;
    const int globalStepsZ=(stairMaxZ>stairMinZ+1e-4f)?std::max(1,int(std::ceil((stairMaxZ-stairMinZ)/.16f))):0;
    auto buildStairCuts=[](float lo,float hi,float gLo,float gHi,int gSteps){
        std::vector<float> cuts{lo};
        if(gSteps>0 && gHi>gLo+1e-4f){
            for(int s=1;s<gSteps;++s){
                const float c=gLo+(gHi-gLo)*float(s)/gSteps;
                if(c>lo+1e-4f && c<hi-1e-4f)cuts.push_back(c);
            }
        }
        cuts.push_back(hi);
        return cuts;
    };
    auto hasSameSlopeStairAt=[&](Vec3 probe,const dungeon::WalkRect& self){
        for(const auto& other:room.floors){
            if(&other==&self || other.surface!=self.surface)continue;
            if(std::abs(other.slopeX-self.slopeX)>.001f || std::abs(other.slopeZ-self.slopeZ)>.001f)continue;
            if(other.contains(probe) && std::abs(other.height(probe.x,probe.z)-self.height(probe.x,probe.z))<.02f)
                return true;
        }
        return false;
    };
    for(auto& floor:room.floors) {
        if(floor.surface==dungeon::Surface::Carrier)continue;
        if(room.platform){
            const auto& car=*room.platform;
            const float near=car.start.z+car.halfLength,far=car.end.z-car.halfLength;
            const float top=floor.height(floor.minX,floor.minZ),bottom=top-1.42f;
            const float left=car.start.x-car.halfWidth,right=car.start.x+car.halfWidth;
            const float x0=std::max(floor.minX,left),x1=std::min(floor.maxX,right);
            const float z0=std::max(floor.minZ,far),z1=std::min(floor.maxZ,near);
            auto panel=[&](float a,float b,float c,float d,float y,Paint material){
                if(b<=a || d<=c)return;
                const std::array<Vec3,4> points{w.local({a,y,c}),w.local({b,y,c}),w.local({b,y,d}),w.local({a,y,d})};
                if(std::abs(y-top)<.001f)floorWithThresholds(w,room,points,material,floorBands);
                else w.tiledQuad(points[0],points[1],points[2],points[3],material,.8f);
            };
            if(x0>=x1 || z0>=z1){
                panel(floor.minX,floor.maxX,floor.minZ,floor.maxZ,top,surface);
                continue;
            }
            panel(floor.minX,floor.maxX,floor.minZ,z0,top,surface);
            panel(floor.minX,floor.maxX,z1,floor.maxZ,top,surface);
            panel(floor.minX,x0,z0,z1,top,surface);
            panel(x1,floor.maxX,z0,z1,top,surface);
            panel(x0,x1,z0,z1,bottom,room.level==2?ironwork:water);
            auto retainingWall=[&](Vec3 a,Vec3 b){
                w.tiledQuad(w.local(a),w.local(b),w.local({b.x,bottom,b.z}),
                            w.local({a.x,bottom,a.z}),stone,.8f);
                if(length(a-b)>.002f)w.rod(w.local(a),w.local(b),.009f,brass);
            };
            if(z0==far)retainingWall({x0,top,z0},{x1,top,z0});
            if(z1==near)retainingWall({x0,top,z1},{x1,top,z1});
            if(x0==left)retainingWall({x0,top,z0},{x0,top,z1});
            if(x1==right)retainingWall({x1,top,z0},{x1,top,z1});
            continue;
        }
        bool stairs=floor.surface==dungeon::Surface::Stairs;
        bool ramp=floor.surface==dungeon::Surface::Ramp;
        bool bridge=floor.surface==dungeon::Surface::Bridge;
        const bool alongX=(stairs || ramp) && std::abs(floor.slopeX)>.0001f;
        const bool alongZ=(stairs || ramp) && !alongX && std::abs(floor.slopeZ)>.0001f;
        std::vector<float> xCuts,zCuts;
        if(stairs && alongX){
            xCuts=buildStairCuts(floor.minX,floor.maxX,stairMinX,stairMaxX,globalStepsX);
        }else{
            const int n=std::max(1,int(std::ceil((floor.maxX-floor.minX)/(ramp?.65f:.78f))));
            for(int i=0;i<=n;++i)xCuts.push_back(floor.minX+(floor.maxX-floor.minX)*i/n);
        }
        if(stairs && alongZ){
            zCuts=buildStairCuts(floor.minZ,floor.maxZ,stairMinZ,stairMaxZ,globalStepsZ);
        }else{
            const int n=std::max(1,int(std::ceil((floor.maxZ-floor.minZ)/(ramp?.65f:.78f))));
            for(int k=0;k<=n;++k)zCuts.push_back(floor.minZ+(floor.maxZ-floor.minZ)*k/n);
        }
        const int nx=int(xCuts.size())-1,nz=int(zCuts.size())-1;
        auto corner=[&](int i,int k) {
            const float x=xCuts[i],z=zCuts[k];
            return w.local({x,floor.height(x,z),z});
        };
        const float y00=floor.height(floor.minX,floor.minZ),y10=floor.height(floor.maxX,floor.minZ);
        const float y11=floor.height(floor.maxX,floor.maxZ),y01=floor.height(floor.minX,floor.maxZ);
        const float stairBaseWorldY=std::min({minFloorY,y00,y10,y11,y01})-.42f;
        const float stairBaseLocalY=w.local({0,stairBaseWorldY,0}).y;
        const bool exposeMinZ=alongX && !hasSameSlopeStairAt({.5f*(floor.minX+floor.maxX),0,floor.minZ-.01f},floor);
        const bool exposeMaxZ=alongX && !hasSameSlopeStairAt({.5f*(floor.minX+floor.maxX),0,floor.maxZ+.01f},floor);
        const bool exposeMinX=alongZ && !hasSameSlopeStairAt({floor.minX-.01f,0,.5f*(floor.minZ+floor.maxZ)},floor);
        const bool exposeMaxX=alongZ && !hasSameSlopeStairAt({floor.maxX+.01f,0,.5f*(floor.minZ+floor.maxZ)},floor);
        for(int k=0;k<nz;++k)for(int i=0;i<nx;++i){
            Vec3 a=corner(i,k),b=corner(i+1,k),c=corner(i+1,k+1),d=corner(i,k+1);
            Paint p=surface;
            if(bridge && (room.level==1 || room.level==5))p=oak;
            if(stairs && (alongX || alongZ)) {
                // Actual treads and vertical risers follow the collision ramp.
                // Keep deviation <= half a riser and seal both lower/upper
                // risers and stepped side cheeks down to stairBaseLocalY so
                // zero void holes can ever appear around treads or landings.
                const float yLo=std::min(a.y,c.y),yHi=std::max(a.y,c.y);
                const float y=(yLo+yHi)*.5f;
                const float rise=yHi-yLo;
                const bool upperFirst=alongX?b.y<a.y:d.y<a.y;
                a.y=b.y=c.y=d.y=y;
                const auto p0=alongX?(upperFirst?b:a):(upperFirst?d:a);
                const auto p1=alongX?(upperFirst?c:d):(upperFirst?c:b);
                const auto q0=alongX?(upperFirst?a:b):(upperFirst?a:d);
                const auto q1=alongX?(upperFirst?d:c):(upperFirst?b:c);
                const bool isLowestStep=alongX?(upperFirst?i==nx-1:i==0):(upperFirst?k==nz-1:k==0);
                const bool isHighestStep=alongX?(upperFirst?i==0:i==nx-1):(upperFirst?k==0:k==nz-1);
                const float riserBottom=isLowestStep?std::min(y-rise-.015f,stairBaseLocalY):y-rise-.015f;
                w.quad(p0,p1,{p1.x,riserBottom,p1.z},{p0.x,riserBottom,p0.z},stone);
                w.rod(p0+up*.002f,p1+up*.002f,.008f,brass);
                if(isHighestStep){
                    // Close the upper half-riser meeting the flat upper landing
                    // and seal the full-depth back face beneath the top tread.
                    const float topSeal=yHi+.002f;
                    w.quad(q0,q1,{q1.x,topSeal,q1.z},{q0.x,topSeal,q0.z},stone);
                    w.quad(q0,q1,{q1.x,stairBaseLocalY,q1.z},{q0.x,stairBaseLocalY,q0.z},stone);
                    w.rod({q0.x,topSeal,q0.z},{q1.x,topSeal,q1.z},.008f,brass);
                }
                // Stepped side cheeks flush to each tread's exact elevation.
                if(alongX){
                    if(k==0 && exposeMinZ)
                        w.tiledQuad({a.x,stairBaseLocalY,a.z},{b.x,stairBaseLocalY,b.z},b,a,stone,.8f);
                    if(k==nz-1 && exposeMaxZ)
                        w.tiledQuad({c.x,stairBaseLocalY,c.z},{d.x,stairBaseLocalY,d.z},d,c,stone,.8f);
                }else if(alongZ){
                    if(i==0 && exposeMinX)
                        w.tiledQuad({d.x,stairBaseLocalY,d.z},{a.x,stairBaseLocalY,a.z},a,d,stone,.8f);
                    if(i==nx-1 && exposeMaxX)
                        w.tiledQuad({b.x,stairBaseLocalY,b.z},{c.x,stairBaseLocalY,c.z},c,b,stone,.8f);
                }
            }
            floorWithThresholds(w,room,{a,b,c,d},p,floorBands);
        }
        if((stairs || ramp) && (alongX || alongZ)){
            // Close the solid soffit beneath the stair flight or stone ramp so
            // even steep upward rays from below cannot escape into void.
            w.tiledQuad(w.local({floor.minX,stairBaseWorldY,floor.minZ}),
                        w.local({floor.maxX,stairBaseWorldY,floor.minZ}),
                        w.local({floor.maxX,stairBaseWorldY,floor.maxZ}),
                        w.local({floor.minX,stairBaseWorldY,floor.maxZ}),stone,.8f);
        }
        if(ramp && (alongX || alongZ)){
            // Sloped Stone Ramp architectural trim: dressed chamfered stone kerbs
            // hugging both edges + subtle transverse grip ribs & brass tie cleats
            // so the long smooth incline reads unmistakably in lantern light.
            constexpr std::array<Paint,8> rampTrims{stone,oak,ironwork,green,pale,brass,slate,gilding};
            const auto rTrim=rampTrims[room.level];
            const float kerbW=std::min(.11f,.12f*(alongX?(floor.maxZ-floor.minZ):(floor.maxX-floor.minX)));
            const float kerbH=.072f;
            auto slopedKerb=[&](Vec3 a0,Vec3 b0,Vec3 inDir){
                const Vec3 a1=a0+inDir*kerbW,b1=b0+inDir*kerbW;
                const Vec3 a0T=a0+up*kerbH,b0T=b0+up*kerbH;
                const Vec3 a1T=a1+up*(kerbH*.82f),b1T=b1+up*(kerbH*.82f);
                w.tiledQuad(a1,b1,b1T,a1T,rTrim,.7f);
                w.tiledQuad(a0T,b0T,b1T,a1T,rTrim,.7f);
                w.tiledQuad(a0,a1,a1T,a0T,rTrim,.7f);
                w.tiledQuad(b1,b0,b0T,b1T,rTrim,.7f);
                w.rod(a1T+up*.003f,b1T+up*.003f,.009f,ironwork);
            };
            if(alongX){
                const Vec3 p00=w.local({floor.minX,floor.height(floor.minX,floor.minZ),floor.minZ});
                const Vec3 p10=w.local({floor.maxX,floor.height(floor.maxX,floor.minZ),floor.minZ});
                const Vec3 p01=w.local({floor.minX,floor.height(floor.minX,floor.maxZ),floor.maxZ});
                const Vec3 p11=w.local({floor.maxX,floor.height(floor.maxX,floor.maxZ),floor.maxZ});
                const Vec3 inMinZ=iron::unit(p01-p00,{0,0,1});
                if(exposeMinZ)slopedKerb(p00,p10,inMinZ);
                if(exposeMaxZ)slopedKerb(p11,p01,inMinZ*-1.f);
                // Transverse dressed stone traction ribs continuous across interior seams.
                const float zLo=floor.minZ+(exposeMinZ?kerbW:0.f);
                const float zHi=floor.maxZ-(exposeMaxZ?kerbW:0.f);
                for(int i=1;i<nx;++i){
                    const float x=xCuts[i];
                    const Vec3 l=w.local({x,floor.height(x,zLo)+.006f,zLo});
                    const Vec3 r=w.local({x,floor.height(x,zHi)+.006f,zHi});
                    w.rod(l,r,.011f,(i%2==0)?brass:stone);
                }
            }else{
                const Vec3 p00=w.local({floor.minX,floor.height(floor.minX,floor.minZ),floor.minZ});
                const Vec3 p01=w.local({floor.minX,floor.height(floor.minX,floor.maxZ),floor.maxZ});
                const Vec3 p10=w.local({floor.maxX,floor.height(floor.maxX,floor.minZ),floor.minZ});
                const Vec3 p11=w.local({floor.maxX,floor.height(floor.maxX,floor.maxZ),floor.maxZ});
                const Vec3 inMinX=iron::unit(p10-p00,{1,0,0});
                if(exposeMinX)slopedKerb(p00,p01,inMinX);
                if(exposeMaxX)slopedKerb(p11,p10,inMinX*-1.f);
                const float xLo=floor.minX+(exposeMinX?kerbW:0.f);
                const float xHi=floor.maxX-(exposeMaxX?kerbW:0.f);
                for(int k=1;k<nz;++k){
                    const float z=zCuts[k];
                    const Vec3 l=w.local({xLo,floor.height(xLo,z)+.006f,z});
                    const Vec3 r=w.local({xHi,floor.height(xHi,z)+.006f,z});
                    w.rod(l,r,.011f,(k%2==0)?brass:stone);
                }
            }
        }
    }
    // Close any vertical elevation step between adjacent floor slabs (such as
    // wide ladder landings) so no dark void opens beneath a raised floor.
    for(size_t i=0;i<room.floors.size();++i){
        const auto& a=room.floors[i];
        if(a.surface==dungeon::Surface::Carrier)continue;
        for(size_t j=i+1;j<room.floors.size();++j){
            const auto& b=room.floors[j];
            if(b.surface==dungeon::Surface::Carrier)continue;
            auto closeStep=[&](Vec3 p0,Vec3 p1,float y0a,float y1a,float y0b,float y1b,Vec3 shift){
                const float lo0=std::min(y0a,y0b),hi0=std::max(y0a,y0b);
                const float lo1=std::min(y1a,y1b),hi1=std::max(y1a,y1b);
                if(std::max(hi0-lo0,hi1-lo1)<=.02f)return;
                const bool aHigher=(y0a+y1a)>(y0b+y1b);
                const Vec3 inset=shift*(aHigher?.005f:-.005f);
                const Vec3 b0=w.local({p0.x+inset.x,lo0,p0.z+inset.z});
                const Vec3 b1=w.local({p1.x+inset.x,lo1,p1.z+inset.z});
                const Vec3 t1=w.local({p1.x+inset.x,hi1,p1.z+inset.z});
                const Vec3 t0=w.local({p0.x+inset.x,hi0,p0.z+inset.z});
                w.tiledQuad(b0,b1,t1,t0,stone,.8f);
            };
            const float z0=std::max(a.minZ,b.minZ),z1=std::min(a.maxZ,b.maxZ);
            if(z1-z0>.01f){
                if(std::abs(a.maxX-b.minX)<.01f){
                    const float x=(a.maxX+b.minX)*.5f;
                    closeStep({x,0,z0},{x,0,z1},a.height(a.maxX,z0),a.height(a.maxX,z1),b.height(b.minX,z0),b.height(b.minX,z1),{-1,0,0});
                }else if(std::abs(b.maxX-a.minX)<.01f){
                    const float x=(b.maxX+a.minX)*.5f;
                    closeStep({x,0,z0},{x,0,z1},a.height(a.minX,z0),a.height(a.minX,z1),b.height(b.maxX,z0),b.height(b.maxX,z1),{1,0,0});
                }
            }
            const float x0=std::max(a.minX,b.minX),x1=std::min(a.maxX,b.maxX);
            if(x1-x0>.01f){
                if(std::abs(a.maxZ-b.minZ)<.01f){
                    const float z=(a.maxZ+b.minZ)*.5f;
                    closeStep({x0,0,z},{x1,0,z},a.height(x0,a.maxZ),a.height(x1,a.maxZ),b.height(x0,b.minZ),b.height(x1,b.minZ),{0,0,-1});
                }else if(std::abs(b.maxZ-a.minZ)<.01f){
                    const float z=(b.maxZ+a.minZ)*.5f;
                    closeStep({x0,0,z},{x1,0,z},a.height(x0,a.minZ),a.height(x1,a.minZ),b.height(x0,b.maxZ),b.height(x1,b.maxZ),{0,0,1});
                }
            }
        }
    }
    if(const auto& car=room.platform){
        // The return ferry hangs from a pair of catenary cables. The
        // near and far pylons sit outside the swept width of its carriage.
        if(car->sideways){
            for(float sign:{-1.f,1.f}){
                const auto side=Vec3{sign*(car->halfWidth+.28f),0,0};
                const auto a=car->start+side,b=car->end+side;
                for(auto end:{a,b})w.rod(w.local(end+up*2.84f),w.local(end+up*3.3f),.065f,ironwork);
                Vec3 last=a+up*3.2f;
                for(int i=1;i<=8;++i){
                    const float t=i/8.f;
                    const auto next=a+(b-a)*t+up*(3.2f-1.7f*t*(1-t));
                    w.rod(w.local(last),w.local(next),.026f,brass);
                    last=next;
                }
            }
        }
        // Twin iron runners under the carriage make its path across the sump
        // visible from either dock and give a stationary reference for motion.
        for(float sign:{-1.f,1.f}){
            const auto offset=Vec3{sign*car->halfWidth*.73f,-.26f,0};
            w.rod(w.local(car->start+offset),w.local(car->end+offset),.026f,ironwork);
            for(int i=0;i<=4;++i){
                const auto p=car->start+(car->end-car->start)*(float(i)/4)+offset;
                w.rod(w.local(p),w.local({p.x,-1.42f,p.z}),.028f,brass);
            }
        }
    }
    // Finish the exposed edge of the deck below the corridor walls.
    const float localMinFloorY=w.local({0,minFloorY,0}).y;
    for(const auto& edge:room.edges) {
        if(edge.surface==dungeon::Surface::Carrier)continue;
        auto a=w.local(edge.a),b=w.local(edge.b);
        if(length(a-b)<.025f)continue;
        const bool isBridge=edge.surface==dungeon::Surface::Bridge;
        const float bottomY=isBridge?std::min(a.y,b.y)-.18f:std::min(std::min(a.y,b.y)-.38f,localMinFloorY-.38f);
        w.quad(a,b,{b.x,bottomY,b.z},{a.x,bottomY,a.z},isBridge?ironwork:stone);
        w.rod(a+up*.031f,b+up*.031f,.034f,isBridge?brass:stone);
        // Each edge is already a full-height wall. Freestanding rails at
        // those same coordinates crossed chest latches and window reveals.

    }
}

// Offset the back of each chart edge into solid space. Neighbouring wall
// ends share a mitred corner; a freestanding end at a gate gets a reveal.
struct WallBacking {
    Vec3 normal{},first{},last{};
    float depth=.18f;
    bool openFirst=true,openLast=true;
};
inline std::vector<WallBacking> wallBackings(const dungeon::DungeonRoom& room){
    std::vector<WallBacking> result(room.edges.size());
    auto horizontal=[](Vec3 v){v.y=0;return v;};
    for(size_t i=0;i<room.edges.size();++i){
        const auto& e=room.edges[i];
        const auto side=horizontal(e.b-e.a);
        const float span=length(side);
        if(span<1e-5f)continue;
        const auto axis=side*(1.f/span);
        auto& wall=result[i];
        wall.normal={axis.z,0,-axis.x}; // outward in chart coordinates
        // Two neighbouring walks can share a very thin sliver of masonry.
        // Intersect opposing edges with this edge's longitudinal interval.
        for(const auto& other:room.edges){
            const auto d=horizontal(other.b-other.a);
            if(dot(d,axis)>=0)continue;
            const float u=dot(other.a-e.a,axis),du=dot(d,axis);
            const float t0=std::max(0.f,(span-u)/du),t1=std::min(1.f,-u/du);
            if(t0>=t1-1e-5f)continue;
            const float gap=std::min(dot(other.a+d*t0-e.a,wall.normal),dot(other.a+d*t1-e.a,wall.normal));
            if(gap>.0001f)wall.depth=std::min(wall.depth,.46f*gap);
        }
    }
    for(size_t i=0;i<room.edges.size();++i){
        auto& wall=result[i];const auto& e=room.edges[i];
        auto join=[&](bool first,bool& open){
            const auto point=first?e.a:e.b;
            for(size_t j=0;j<room.edges.size();++j){
                if(j==i)continue;
                const auto& other=room.edges[j];
                if(length(horizontal(point-(first?other.b:other.a)))>.0001f)continue;
                const auto sum=wall.normal+result[j].normal;
                const float divisor=dot(sum,wall.normal);
                if(divisor<.1f)continue;
                open=false;
                const float depth=std::min({wall.depth,result[j].depth,
                    .4f*length(horizontal(e.b-e.a)),.4f*length(horizontal(other.b-other.a))});
                return sum*(depth/divisor);
            }
            return wall.normal*wall.depth;
        };
        wall.first=join(true,wall.openFirst);wall.last=join(false,wall.openLast);
    }
    return result;
}

// The roof is one height field over the floor union. Shared cell boundaries
// sample the same eave, ribs and vault, including where a side passage joins.
inline void corridorShell(Workshop& w,const dungeon::DungeonRoom& room,Vec3 lo,Vec3 hi,bool chestOpen=false,bool secondOpen=false,bool hideChest=false,bool hideSecondChest=false,
                          const std::vector<masonry::FloorGateBand>& floorBands={},int viewedFrom=-1,
                          OutdoorWeather weather=OutdoorWeather::MoonlitNight) {
    constexpr std::array<Paint,8> walls{soot,{Tilework,{.46f,.55f,.49f}},soot,green,
                                        stone,oak,stone,{Marble,{.36f,.28f,.36f}}};
    constexpr std::array<Paint,8> trims{stone,oak,ironwork,green,pale,brass,slate,gilding};
    const auto masonry=walls[room.level],trim=trims[room.level];
    const float spring=room.bossArena
        ?(hi.y+std::max(4.10f,room.ceilingHeight-.95f))
        :(std::max(hi.y,room.carrier?room.carrier->highY+.45f:hi.y)+2.32f);
    const float rise=room.bossArena
        ?std::max(.75f,room.ceilingHeight-(spring-hi.y))
        :std::clamp(room.halfWidth*.84f,.24f,.70f);
    const float winSillH=room.bossArena?1.55f:1.00f;
    const auto ceiling=room.level==2?ironwork:room.level==5?oak:slate;

    // Check whether an edge lies on any open gate plane of this room (facing
    // inward from that portal). Such walls must never extrude an outward
    // backing slab into the neighbouring room's volume or place a window
    // colliding with the doorway frame.
    auto onOpenGate=[&](const dungeon::WallEdge& e){
        const Vec3 worldInward=iron::unit(Vec3{-(e.b.z-e.a.z),0,e.b.x-e.a.x});
        auto matches=[&](const dungeon::Gate& gate,Vec3 gateInward){
            if(gate.destination<0)return false;
            const float za=iron::dot(e.a-gate.center,gateInward);
            const float zb=iron::dot(e.b-gate.center,gateInward);
            return std::abs(za)<.005f && std::abs(zb)<.005f && iron::dot(worldInward,gateInward)>.99f;
        };
        if(matches(room.entry,room.entry.forward))return true;
        if(matches(room.exit,room.exit.forward*-1.f))return true;
        if(room.branch && matches(*room.branch,room.branch->forward*-1.f))return true;
        if(room.crossroad && matches(*room.crossroad,room.crossroad->forward*-1.f))return true;
        return false;
    };

    // Only outside-facing walls open onto the larger district. Interior elbow
    // walls, walls on an open gate plane, and spans whose window aperture
    // would be sliced by a perpendicular gate jamb/plane remain opaque.
    auto windowHitsGate=[&](const dungeon::WallEdge& e,float span){
        const auto mid=(e.a+e.b)*.5f;
        auto axis=e.b-e.a;axis.y=0;
        axis=axis*(1.f/std::max(span,1e-5f));
        const float halfW=std::min(1.36f,span*.63f)*.5f+Workshop::windowRim+.14f;
        const auto p0=mid-axis*halfW,p1=mid+axis*halfW;
        auto hits=[&](const dungeon::Gate& gate,Vec3 gateOutward){
            if(gate.destination<0)return false;
            const Vec3 right{-gateOutward.z,0,gateOutward.x};
            const float z0=iron::dot(p0-gate.center,gateOutward);
            const float z1=iron::dot(p1-gate.center,gateOutward);
            const float x0=iron::dot(p0-gate.center,right);
            const float x1=iron::dot(p1-gate.center,right);
            const float minZ=std::min(std::abs(z0),std::abs(z1));
            const bool straddles=(z0*z1<=0.f);
            const float minX=(x0*x1<=0.f)?0.f:std::min(std::abs(x0),std::abs(x1));
            return (straddles || minZ<.22f) && minX<gate.halfWidth+.32f;
        };
        if(hits(room.entry,room.entry.forward*-1.f))return true;
        if(hits(room.exit,room.exit.forward))return true;
        if(room.branch && hits(*room.branch,room.branch->forward))return true;
        if(room.crossroad && hits(*room.crossroad,room.crossroad->forward))return true;
        return false;
    };
    std::array<int,2> windows{-1,-1};
    std::array<float,2> best{.76f,.76f};
    for(size_t i=0;i<room.edges.size();++i) {
        const auto& e=room.edges[i];
        if(onOpenGate(e))continue;
        const bool alongX=std::abs(e.a.x-e.b.x)>std::abs(e.a.z-e.b.z);
        const float at=alongX?e.a.z:e.a.x;
        if(std::abs(at-(alongX?e.b.z:e.b.x))>.001f)continue;
        if(std::abs(at-(alongX?lo.z:lo.x))>.001f && std::abs(at-(alongX?hi.z:hi.x))>.001f)continue;
        const int axis=alongX?0:1;
        float span=alongX?std::abs(e.a.x-e.b.x):std::abs(e.a.z-e.b.z);
        if(windowHitsGate(e,span))continue;
        if(span>best[axis]){windows[axis]=static_cast<int>(i);best[axis]=span;}
    }

    auto overlooksDistrict=[&](const dungeon::WallEdge& edge){
        if(!room.roundGallery || onOpenGate(edge))return false;
        // Four open bays face the surrounding district. Evaluate the same
        // directions on the incoming half and its visible continuation.
        const Vec3 radial=(edge.a+edge.b-room.entry.center-room.exit.center)*.5f;
        const auto along=edge.b-edge.a;
        const bool outer=iron::dot(radial,Vec3{-along.z,0,along.x})<0;
        return outer && std::min(std::abs(radial.x),std::abs(radial.z))>.22f*length(radial);
    };
    const auto chestEdges=room.roundGallery?room.edges.begin()+std::min(room.edges.size(),2*room.sectors.size()):room.edges.end();
    // A long wall can end at, or run along, an open gate. Reserve the
    // entire recess footprint outside every entry, exit and side doorway.
    auto clearChestWall=[&](const dungeon::WallEdge& edge){
        if(room.outdoors || overlooksDistrict(edge) || edge.surface==dungeon::Surface::Carrier || onOpenGate(edge))return false;
        auto horizontal=edge.b-edge.a;horizontal.y=0;
        const float span=length(horizontal);
        if(span<.00001f)return false;
        const auto axis=horizontal*(1.f/span);
        const Vec3 normal{-axis.z,0,axis.x};
        const auto centre=(edge.a+edge.b)*.5f;
        const float half=std::min(.325f,span*.39f);
        // Require navigable, reachable floor directly in front of the chest
        // (never over a pit, moving-platform sump, or outside playspace).
        if(!room.floors.empty() || !room.sectors.empty()){
            const auto frontPt=centre+normal*.08f,standPt=centre+normal*.24f;
            if(!room.walkable(frontPt) || !room.walkable(standPt))return false;
            if(room.hazard && room.hazard->hasPit() &&
               (room.hazard->inside(frontPt,.14f) || room.hazard->inside(standPt,.14f)))return false;
            if(room.platform){
                const auto& car=*room.platform;
                const float near=car.start.z+car.halfLength+.05f,far=car.end.z-car.halfLength-.05f;
                const float left=car.start.x-car.halfWidth-.05f,right=car.start.x+car.halfWidth+.05f;
                auto inSump=[&](Vec3 p){return p.x>=left && p.x<=right && p.z>=far && p.z<=near;};
                if(inSump(frontPt) || inSump(standPt))return false;
            }
            if(!room.path.empty() && !room.reachableFromRoute(standPt))return false;
            if(!room.inNavigablePlayspace(standPt,.04f) || !room.inNavigablePlayspace(frontPt,.22f) ||
               !room.inNavigablePlayspace(centre,.28f))return false;
            if(std::abs(room.height(standPt.x,standPt.z)-centre.y)>.12f)return false;
            // Reject any chest wall within 0.90m of a ladder or elevation step drop
            // so no chest ever spawns stranded beside a climb or ledge drop.
            constexpr float climbClearance=.90f;
            if(room.obstacle.kind==dungeon::BodyMove::Ladder){
                const auto& o=room.obstacle;
                auto nearLadder=[&](Vec3 p){
                    return std::hypot(p.x-o.center.x,p.z-o.center.z)<climbClearance;
                };
                if(nearLadder(centre) || nearLadder(centre-axis*half) || nearLadder(centre+axis*half) ||
                   nearLadder(frontPt) || nearLadder(standPt))return false;
            }
            auto segDist2D=[](Vec3 p,Vec3 s0,Vec3 s1){
                const float dx=s1.x-s0.x,dz=s1.z-s0.z,len2=dx*dx+dz*dz;
                const float t=len2>1e-8f?std::clamp(((p.x-s0.x)*dx+(p.z-s0.z)*dz)/len2,0.f,1.f):0.f;
                return std::hypot(p.x-(s0.x+dx*t),p.z-(s0.z+dz*t));
            };
            for(size_t fi=0;fi<room.floors.size();++fi){
                const auto& fa=room.floors[fi];
                if(fa.surface==dungeon::Surface::Carrier)continue;
                for(size_t fj=fi+1;fj<room.floors.size();++fj){
                    const auto& fb=room.floors[fj];
                    if(fb.surface==dungeon::Surface::Carrier)continue;
                    const float z0=std::max(fa.minZ,fb.minZ),z1=std::min(fa.maxZ,fb.maxZ);
                    if(z1-z0>.01f && (std::abs(fa.maxX-fb.minX)<.01f || std::abs(fb.maxX-fa.minX)<.01f)){
                        const float sx=std::abs(fa.maxX-fb.minX)<.01f?(fa.maxX+fb.minX)*.5f:(fb.maxX+fa.minX)*.5f;
                        const float dy0=std::abs(fa.height(sx,z0)-fb.height(sx,z0));
                        const float dy1=std::abs(fa.height(sx,z1)-fb.height(sx,z1));
                        if(std::max(dy0,dy1)>.15f){
                            const Vec3 s0{sx,0,z0},s1{sx,0,z1};
                            if(segDist2D(centre,s0,s1)<climbClearance || segDist2D(standPt,s0,s1)<climbClearance)return false;
                        }
                    }
                    const float x0=std::max(fa.minX,fb.minX),x1=std::min(fa.maxX,fb.maxX);
                    if(x1-x0>.01f && (std::abs(fa.maxZ-fb.minZ)<.01f || std::abs(fb.maxZ-fa.minZ)<.01f)){
                        const float sz=std::abs(fa.maxZ-fb.minZ)<.01f?(fa.maxZ+fb.minZ)*.5f:(fb.maxZ+fa.minZ)*.5f;
                        const float dy0=std::abs(fa.height(x0,sz)-fb.height(x0,sz));
                        const float dy1=std::abs(fa.height(x1,sz)-fb.height(x1,sz));
                        if(std::max(dy0,dy1)>.15f){
                            const Vec3 s0{x0,0,sz},s1{x1,0,sz};
                            if(segDist2D(centre,s0,s1)<climbClearance || segDist2D(standPt,s0,s1)<climbClearance)return false;
                        }
                    }
                }
            }
        }
        // Recess extends .38m behind the wall; account for this and
        // the raised chest/latch volume on either side of the wall plane.
        constexpr float depthHalf=.39f;
        auto clear=[&](const dungeon::Gate& gate,Vec3 gateOutward){
            const Vec3 right{-gateOutward.z,0,gateOutward.x};
            const auto delta=centre-gate.center;
            const float depth=std::abs(iron::dot(delta,gateOutward));
            const float lateral=std::abs(iron::dot(delta,right));
            const float depthRadius=half*std::abs(iron::dot(axis,gateOutward))+depthHalf*std::abs(iron::dot(normal,gateOutward));
            const float lateralRadius=half*std::abs(iron::dot(axis,right))+depthHalf*std::abs(iron::dot(normal,right));
            if(!(depth-depthRadius>=.48f || lateral-lateralRadius>=gate.halfWidth+.20f))return false;
            if(gate.destination<0)return true;
            // Open gates project a shared vista plane whose shader discards
            // source-room geometry behind the plane (depth > 0.003). Keep
            // every 0.34m chest recess laterally clear of any vista plane it
            // would straddle from a viewer standing in front of the wall.
            const Vec3 recessOut{-normal.x,0,-normal.z};
            const float frontDepth=iron::dot(delta,gateOutward);
            const float backDepth=frontDepth+half*std::abs(iron::dot(axis,gateOutward))+
                                  depthHalf*std::max(0.f,iron::dot(recessOut,gateOutward));
            const float eyeDepth=frontDepth+std::min(0.f,iron::dot(normal,gateOutward)*1.5f)-
                                 half*std::abs(iron::dot(axis,gateOutward));
            if(backDepth>0.f && eyeDepth<0.f){
                auto hitsVista=[&](Vec3 vCenter,float vHalf){
                    const float c0=iron::dot(centre-vCenter,right);
                    const float c1=iron::dot(centre+normal*1.5f-vCenter,right);
                    const float minLat=(c0*c1<=0.f)?0.f:std::min(std::abs(c0),std::abs(c1));
                    return minLat-lateralRadius<vHalf;
                };
                if(hitsVista(gate.center,std::max(gate.halfWidth+1.f,1.65f)+.25f))return false;
                for(const auto& band:floorBands){
                    if(band.destination!=gate.destination)continue;
                    if(hitsVista(band.center,band.halfWidth+.25f))return false;
                }
            }
            return true;
        };
        if(!(span>.24f && clear(room.entry,room.entry.forward*-1.f) && clear(room.exit,room.exit.forward) &&
             (!room.branch || clear(*room.branch,room.branch->forward)) &&
             (!room.crossroad || clear(*room.crossroad,room.crossroad->forward))))return false;
        // Ensure the 0.38m-deep recess behind the wall stays inside solid stone,
        // never punching through a thin interior wall into an adjacent aisle.
        const Vec3 outward{-normal.x,0,-normal.z};
        for(float s:{-half,0.f,half})for(float d:{.05f,.18f,.39f})
            if(room.walkable(centre+axis*s+outward*d))return false;
        for(const auto& other:room.edges){
            auto d=other.b-other.a;d.y=0;
            const float du=iron::dot(d,axis);
            if(du>=-1e-5f)continue;
            const float u0=iron::dot(other.a-centre,axis);
            const float t0=std::max(0.f,(half-u0)/du),t1=std::min(1.f,(-half-u0)/du);
            if(t0>=t1-1e-5f)continue;
            const float gap=std::min(iron::dot(other.a+d*t0-centre,outward),
                                     iron::dot(other.a+d*t1-centre,outward));
            if(gap>.0001f && gap-std::min(.18f,.46f*gap)<.40f)return false;
        }
        return true;
    };
    auto chestEdgeScore=[&](const dungeon::WallEdge& edge){
        auto horizontal=edge.b-edge.a;horizontal.y=0;
        const float span=length(horizontal);
        float marginBonus=0.f;
        if(room.hasNavigableBounds && span>1e-5f){
            const auto axis=horizontal*(1.f/span);
            const Vec3 normal{-axis.z,0,axis.x};
            const auto stand=(edge.a+edge.b)*.5f+normal*.24f;
            const auto& nb=room.navigableBounds;
            const float clearance=std::min({stand.x-nb.minX,nb.maxX-stand.x,stand.z-nb.minZ,nb.maxZ-stand.z});
            // Prefer walls comfortably inside the physical Guardian boundary
            // over walls hugging the outer edge, then break ties by wall span.
            marginBonus=std::clamp(clearance,0.f,1.2f)*4.f;
        }
        return span+marginBonus;
    };
    auto chestWall=chestEdges;
    for(auto edge=room.edges.begin();edge!=chestEdges;++edge){
        if(!clearChestWall(*edge))continue;
        auto hSpan=[](const dungeon::WallEdge& e){return std::hypot(e.b.x-e.a.x,e.b.z-e.a.z);};
        const bool fits=hSpan(*edge)>=.72f;
        const bool bestFits=chestWall!=chestEdges && hSpan(*chestWall)>=.72f;
        if(chestWall==chestEdges || (fits && !bestFits) ||
           (fits==bestFits && chestEdgeScore(*edge)>chestEdgeScore(*chestWall)))
            chestWall=edge;
    }
    const dungeon::WallEdge* secondWall=nullptr;
    if(chestRoom(room.index) && room.index<dungeon::DungeonLayout::landmarkCount && chestWall!=chestEdges){
        const auto first=chestWall->a+chestWall->b;
        float best=2.4f;
        for(const auto& candidate:room.edges){
            if(&candidate==&*chestWall || length(candidate.b-candidate.a)<.72f || !clearChestWall(candidate))continue;
            const float separation=.5f*length(candidate.a+candidate.b-first);
            if(separation>best){secondWall=&candidate;best=separation;}
        }
    }
    struct SconceSite { Vec3 foot, inward; float score; };
    std::optional<SconceSite> sconce,mirrorSite;
    auto nearGate=[&](Vec3 at,const dungeon::Gate& gate){
        const auto d=w.world(at)-gate.center;
        const Vec3 lateral{-gate.forward.z,0,gate.forward.x};
        return std::abs(iron::dot(d,gate.forward))<.26f &&
               std::abs(iron::dot(d,lateral))<gate.halfWidth+.26f;
    };
    // Reserve one uninterrupted panel for the readable side of the reliquary.
    const dungeon::WallEdge* scriptWall=nullptr;
    if(room.index==dungeon::DungeonLayout::reliquary(room.level)){
        float best=0;
        for(const auto& edge:room.edges){
            const auto middle=(edge.a+edge.b)*.5f;
            if(nearGate(w.local(middle),room.entry))continue;
            const float span=length(edge.b-edge.a);
            const float score=std::min(span,1.8f)+.1f*length(middle-room.entry.center);
            if(span>.45f && score>best){scriptWall=&edge;best=score;}
        }
    }
    const dungeon::WallEdge* serviceWall=nullptr;
    if(room.service!=dungeon::Service::Vacant){
        float best=0;
        for(const auto& edge:room.edges){
            const auto mid=(edge.a+edge.b)*.5f;
            if((chestWall!=chestEdges && &edge==&*chestWall) || nearGate(w.local(mid),room.entry))continue;
            const float span=length(edge.b-edge.a);
            const float score=std::min(span,2.f)+.15f*length(mid-room.entry.center);
            if(span>1.55f && score>best){serviceWall=&edge;best=score;}
        }
    }
    const auto backing=wallBackings(room);
    std::vector<bool> edgeOnGate(room.edges.size(),false);
    for(size_t i=0;i<room.edges.size();++i)edgeOnGate[i]=onOpenGate(room.edges[i]);
    const dungeon::Gate* viewedGate=nullptr;
    Vec3 viewedInward{};
    if(viewedFrom>=0){
        if(room.entry.destination==viewedFrom && !room.hallEntry && !room.roundEntry){viewedGate=&room.entry;viewedInward=room.entry.forward;}
        else if(room.exit.destination==viewedFrom && !room.hallExit && !room.roundExit){viewedGate=&room.exit;viewedInward=room.exit.forward*-1.f;}
        else if(room.branch && room.branch->destination==viewedFrom){viewedGate=&*room.branch;viewedInward=room.branch->forward*-1.f;}
        else if(room.crossroad && room.crossroad->destination==viewedFrom){viewedGate=&*room.crossroad;viewedInward=room.crossroad->forward*-1.f;}
    }
    auto clampCornerToGates=[&](Vec3 p,Vec3 off){
        auto clampOne=[&](const dungeon::Gate& gate,Vec3 gateOutward){
            if(gate.destination<0)return;
            if(iron::dot(p-gate.center,gateOutward)>.005f)return;
            const float over=iron::dot(p+off-gate.center,gateOutward);
            if(over>0.f)off=off-gateOutward*over;
        };
        clampOne(room.entry,room.entry.forward*-1.f);
        clampOne(room.exit,room.exit.forward);
        if(room.branch)clampOne(*room.branch,room.branch->forward);
        if(room.crossroad)clampOne(*room.crossroad,room.crossroad->forward);
        return off;
    };
    // Each swept floor sector contributes a forward right edge and a
    // backward left edge. Unroll their separate rail lengths across the bend.
    std::array<float,2> railLength{},railCursor{};
    const bool swept=!room.sectors.empty() && room.edges.size()==room.sectors.size()*2;
    if(swept)for(size_t i=0;i<room.edges.size();++i){
        const auto delta=room.edges[i].b-room.edges[i].a;
        railLength[i%2]+=std::hypot(delta.x,delta.z);
    }
    for(size_t i=0;i<room.edges.size();++i){
        const auto& edge=room.edges[i];
        const auto a=w.local(edge.a),b=w.local(edge.b);
        auto axis=b-a;axis.y=0;
        const float span=length(axis);
        if(span<.00001f)continue;
        axis=axis*(1.f/span);
        const Vec3 inward{axis.z,0,-axis.x}; // Workshop reverses horizontal winding.
        const bool bossInteriorPillarEdge=room.bossArena && room.bossArenaTransition<.999f &&
            std::abs(edge.a.x-lo.x)>.05f && std::abs(edge.a.x-hi.x)>.05f &&
            std::abs(edge.a.z-lo.z)>.05f && std::abs(edge.a.z-hi.z)>.05f &&
            std::abs(edge.b.x-lo.x)>.05f && std::abs(edge.b.x-hi.x)>.05f &&
            std::abs(edge.b.z-lo.z)>.05f && std::abs(edge.b.z-hi.z)>.05f;
        const float transT=std::clamp(room.bossArenaTransition,0.f,1.f);
        const float riseEase=transT*transT*(3.f-2.f*transT);
        const float edgeBaseY=std::max(edge.a.y,edge.b.y);
        const float edgeSpring=bossInteriorPillarEdge
            ?(edgeBaseY+.86f+std::max(0.f,spring-edgeBaseY-.86f)*riseEase)
            :spring;
        const float top=w.local({0,edgeSpring,0}).y;
        auto point=[&](float t){return a+(b-a)*t;};
        const auto& back=backing[i];
        // Vista rooms (viewedFrom >= 0) and walls lying on an open gate plane
        // render as a single clean double-sided surface so no wall backside
        // ever shows a double-layer slab or protruding 18cm endcap.
        const bool suppressBacking=(viewedFrom>=0) || edgeOnGate[i];
        // When a normal side wall meets an onOpenGate wall at a corner, its
        // clamped outer backing stops flush on the gate plane; seal that
        // vertical 18cm corner endcap so no hollow wall cavity is ever exposed.
        bool capFirst=back.openFirst,capLast=back.openLast;
        if(!suppressBacking && (!capFirst || !capLast)){
            for(size_t j=0;j<room.edges.size();++j){
                if(j==i || !edgeOnGate[j])continue;
                const auto& other=room.edges[j];
                if(!capFirst && std::hypot(edge.a.x-other.b.x,edge.a.z-other.b.z)<.002f)capFirst=true;
                if(!capLast && std::hypot(edge.b.x-other.a.x,edge.b.z-other.a.z)<.002f)capLast=true;
            }
        }
        auto offset=[&](float t){
            if(t<=0)return w.local(edge.a+clampCornerToGates(edge.a,back.first))-a;
            if(t>=1)return w.local(edge.b+clampCornerToGates(edge.b,back.last))-b;
            return inward*(-back.depth);
        };
        if(swept){
            const auto side=i%2;
            const float start=railCursor[side]+(side?span:0.f);
            w.traceWall(a,axis,offset(0),offset(1),span,start,railLength[side],side?-1.f:1.f,std::max(.001f,back.depth));
            railCursor[side]+=span;
        }
        // The detailed inner masonry is already present. Finish its outside
        // face, coping and exposed gate ends once per uninterrupted span.
        auto backingPanel=[&](float t0,float t1,Vec3 l,Vec3 r,Vec3 highL,Vec3 highR,bool coping=true){
            if(suppressBacking)return;
            const auto dl=offset(t0),dr=offset(t1);
            const float sepL=iron::dot(dl,inward*-1.f),sepR=iron::dot(dr,inward*-1.f);
            if(std::max(sepL,sepR)>=.006f){
                w.tiledQuad(r+dr,l+dl,highL+dl,highR+dr,masonry,1.f);
                if(coping)w.tiledQuad(highL,highR,highR+dr,highL+dl,trim,.8f);
            }
            if(t0==0 && capFirst && iron::length(dl)>=.006f)w.tiledQuad(l,highL,highL+dl,l+dl,trim,.8f);
            if(t1==1 && capLast && iron::length(dr)>=.006f)w.tiledQuad(r,r+dr,highR+dr,highR,trim,.8f);
        };
        auto wall=[&](float t0,float t1,bool windowSill){
            // Seat the whole fitting on an uninterrupted stretch of masonry.
            // Half-height sills, the chest recess and the open gallery never
            // submit a site. Leave space for arch mouldings and corner returns.
            if(!windowSill){
                const float width=(t1-t0)*span;
                for(float u:{.5f,.25f,.75f}){
                    const float clearance=width*std::min(u,1.f-u);
                    if(clearance<.14f)continue;
                    auto foot=point(t0+(t1-t0)*u);
                    if(nearGate(foot,room.entry) || nearGate(foot,room.exit) ||
                       (room.branch && nearGate(foot,*room.branch)) || (room.crossroad && nearGate(foot,*room.crossroad)))continue;
                    if(&edge!=scriptWall && !room.bossArena && !room.safeRoom && !room.outdoors &&
                       !dungeon::DungeonLayout::isAnnex(room.index) &&
                       (room.index%7==4 || room.doppelgangerEligible) &&
                       clearance>.21f && (!mirrorSite || clearance>mirrorSite->score))
                        mirrorSite=SconceSite{foot,inward,clearance};
                    const float score=room.roundGallery?foot.z+.27f*foot.x:clearance;
                    if(!sconce || score>sconce->score)sconce=SconceSite{foot,inward,score};
                }
            }
            auto capL=point(t0),capR=point(t1);
            capL.y=capR.y=windowSill?std::max(a.y,b.y)+winSillH:top;
            backingPanel(t0,t1,point(t0),point(t1),capL,capR);
            const int bays=std::max(1,int(std::ceil((t1-t0)*span/1.6f)));
            for(int n=0;n<bays;++n) {
                Vec3 l=point(t0+(t1-t0)*n/bays),r=point(t0+(t1-t0)*(n+1)/bays);
                Vec3 beltL=l+up*.78f,beltR=r+up*.78f;
                // Keep dado, chamfered belt moulding and upper masonry strictly
                // non-overlapping in Y so any horizontal ray hits one surface.
                const Vec3 dadoL=beltL-up*.052f,dadoR=beltR-up*.052f;
                // Below the rail an iron bridge gets a solid riveted parapet.
                w.tiledQuad(l,r,dadoR,dadoL,edge.surface==dungeon::Surface::Bridge?ironwork:deck[room.level],.8f);
                const Vec3 left=beltL+inward*.009f,right=beltR+inward*.009f;
                w.tiledQuad(left-up*.042f,right-up*.042f,right,left,trim,.8f);
                w.tiledQuad(dadoL,dadoR,right-up*.042f,left-up*.042f,trim,.8f);
                w.tiledQuad(left,right,beltR+up*.011f,beltL+up*.011f,trim,.8f);
                if(n==0)w.quad(dadoL,left-up*.042f,left,beltL+up*.011f,trim);
                if(n==bays-1)w.quad(right-up*.042f,dadoR,beltR+up*.011f,right,trim);
                const Vec3 mBaseL=beltL+up*.011f,mBaseR=beltR+up*.011f;
                auto highL=l,highR=r;
                highL.y=highR.y=windowSill?std::max(a.y,b.y)+winSillH:top;
                const int courses=std::max(1,int(std::ceil(std::max(highL.y-mBaseL.y,highR.y-mBaseR.y)/1.15f)));
                for(int k=0;k<courses;++k){
                    const float low=float(k)/courses,high=float(k+1)/courses;
                    w.tiledQuad(mBaseL+(highL-mBaseL)*low,mBaseR+(highR-mBaseR)*low,
                           mBaseR+(highR-mBaseR)*high,mBaseL+(highL-mBaseL)*high,masonry,1.f);
                }
            }
        };
        if(viewedGate){
            const float za=iron::dot(edge.a-viewedGate->center,viewedInward);
            const float zb=iron::dot(edge.b-viewedGate->center,viewedInward);
            const Vec3 worldInward=iron::unit(Vec3{-(edge.b.z-edge.a.z),0,edge.b.x-edge.a.x});
            if(std::abs(za)<.005f && std::abs(zb)<.005f && iron::dot(worldInward,viewedInward)>.99f){
                // When this room is streamed as a vista behind a widened shared
                // aperture, walls lying on the viewed gate plane (z <= 0.004) and
                // their outward backings (z < 0) are culled by the vista clip
                // plane. Emit ONE single flush wall surface 5mm inside the room
                // (opaque from both sides, matching the room's dado/belt/masonry
                // elevation with zero protruding moulding or double-layer slab).
                const Vec3 vistaBack=inward*std::max(.005f,.005f-std::min(za,zb));
                auto flushFace=[&](Vec3 loL,Vec3 loR,Vec3 hiL,Vec3 hiR){
                    const float baseY=std::max(loL.y,loR.y);
                    const float dadoTop=std::min(hiL.y,baseY+.74f);
                    const float beltTop=std::min(hiL.y,baseY+.78f);
                    const auto dadoPaint=edge.surface==dungeon::Surface::Bridge?ironwork:deck[room.level];
                    if(dadoTop>loL.y+1e-4f){
                        Vec3 dL=loL,dR=loR;dL.y=dR.y=dadoTop;
                        w.tiledQuad(loR+vistaBack,loL+vistaBack,dL+vistaBack,dR+vistaBack,dadoPaint,.8f);
                    }
                    if(beltTop>dadoTop+1e-4f){
                        Vec3 b0L=loL,b0R=loR,b1L=loL,b1R=loR;
                        b0L.y=b0R.y=dadoTop;b1L.y=b1R.y=beltTop;
                        w.tiledQuad(b0R+vistaBack,b0L+vistaBack,b1L+vistaBack,b1R+vistaBack,trim,.8f);
                    }
                    if(hiL.y>beltTop+1e-4f){
                        Vec3 mL=loL,mR=loR;mL.y=mR.y=beltTop;
                        const int courses=std::max(1,int(std::ceil(std::max(hiL.y-mL.y,hiR.y-mR.y)/1.15f)));
                        for(int k=0;k<courses;++k){
                            const float f0=float(k)/courses,f1=float(k+1)/courses;
                            w.tiledQuad(mR+(hiR-mR)*f0+vistaBack,mL+(hiL-mL)*f0+vistaBack,
                                        mL+(hiL-mL)*f1+vistaBack,mR+(hiR-mR)*f1+vistaBack,masonry,1.f);
                        }
                    }
                };
                if(room.outdoors){
                    auto sillL=a,sillR=b;sillL.y=sillR.y=std::max(a.y,b.y)+1.f;
                    flushFace(a,b,sillL,sillR);
                    // Emit a matching 4cm dressed stone coping cap on vista outdoor
                    // parapets, staying strictly on the vista side (z >= +5mm) so it
                    // never straddles z=0 or z-fights with indoor solidReturn piers.
                    const Vec3 capIn=inward*.024f,capOut=inward*0.f,capH=up*.040f;
                    w.tiledQuad(sillL+vistaBack+capIn,sillR+vistaBack+capIn,
                                sillR+vistaBack+capIn+capH,sillL+vistaBack+capIn+capH,trim,.8f);
                    w.tiledQuad(sillR+vistaBack+capOut,sillL+vistaBack+capOut,
                                sillL+vistaBack+capOut+capH,sillR+vistaBack+capOut+capH,trim,.8f);
                    w.tiledQuad(sillL+vistaBack+capIn+capH,sillR+vistaBack+capIn+capH,
                                sillR+vistaBack+capOut+capH,sillL+vistaBack+capOut+capH,trim,.8f);
                }else if(overlooksDistrict(edge)){
                    auto sillL=a,sillR=b;sillL.y=sillR.y=std::max(a.y,b.y)+1.f;
                    auto highL=a,highR=b;highL.y=highR.y=top;
                    flushFace(a,b,sillL,sillR);
                    w.tiledQuad(highR-up*.22f+vistaBack,highL-up*.22f+vistaBack,highL+vistaBack,highR+vistaBack,masonry,1.f);
                }else{
                    auto capL=a,capR=b;capL.y=capR.y=top;
                    flushFace(a,b,capL,capR);
                }
                w.endWall();
                continue;
            }
        }
        if(&edge==serviceWall){
            // The whole bench sits in a recess. The physical walking boundary
            // remains the front lip of the furniture, clear of the return door.
            const float half=.735f,t0=.5f-half/span,t1=.5f+half/span;
            wall(0,t0,false);wall(t1,1,false);
            const auto foot=point(.5f),side=axis*half,back=inward*-.60f;
            const auto lintel=foot+up*1.71f;
            auto cap=foot;cap.y=top;
            backingPanel(t0,t1,lintel-side,lintel+side,cap-side,cap+side);
            w.tiledQuad(lintel-side,lintel+side,cap+side,cap-side,masonry,1.f);
            w.quad(foot-side,foot+side,foot+side+back,foot-side+back,slate);
            w.quad(foot-side+back,foot+side+back,lintel+side+back,lintel-side+back,soot);
            w.quad(foot-side,foot-side+back,lintel-side+back,lintel-side,trim);
            w.quad(foot+side+back,foot+side,lintel+side,lintel+side+back,trim);
            w.quad(lintel-side,lintel-side+back,lintel+side+back,lintel+side,trim);
            w.mountService(room.service,foot,inward);
        }else if(&edge==scriptWall){
            wall(0,1,false);
            w.mountInscription(point(.5f),inward,std::min(.48f,span*.45f));
        }else if(chestRoom(room.index) && chestWall!=chestEdges && (&edge==&*chestWall || &edge==secondWall) && span>.24f){
            const bool opened=&edge==secondWall?secondOpen:chestOpen;
            // Recess the box and hinged lid behind the corridor wall. Only
            // the pull ring sits on the walking side of the stone face.
            const float wide=std::min(.65f,span*.78f);
            const float t0=.5f-wide/(2*span),t1=1-t0;
            wall(0,t0,false);wall(t1,1,false);
            auto l=point(t0),r=point(t1),c=point(.5f);
            auto sill=c+up*.68f,lintel=c+up*1.42f;
            // Seat the masonry corbel top 8mm below the nominal chest sill so
            // full-depth PSX chests (+4mm) have 12mm clearance with zero z-fighting.
            const auto sillTop=sill-up*.008f;
            auto side=axis*(wide*.5f),back=inward*-.38f;
            backingPanel(t0,t1,l,r,sillTop-side,sillTop+side,false);
            w.tiledQuad(l,r,sillTop+side,sillTop-side,masonry,1);
            auto cap=l;cap.y=top;
            backingPanel(t0,t1,lintel-side,lintel+side,cap,cap+axis*((t1-t0)*span));
            w.tiledQuad(lintel-side,lintel+side,cap+axis*((t1-t0)*span),cap,masonry,1);
            // Extend the stone sill 4.5cm forward into a compact corbel nose so
            // full-depth PSX chests rest solidly on masonry without intruding on narrow aisles.
            const auto ledge=inward*.045f,drop=up*.045f;
            w.quad(sillTop-side+ledge,sillTop+side+ledge,sillTop+side+back,sillTop-side+back,stone);
            w.quad(sillTop-side+ledge-drop,sillTop+side+ledge-drop,sillTop+side+ledge,sillTop-side+ledge,trim);
            w.quad(sillTop-side-drop,sillTop-side+ledge-drop,sillTop-side+ledge,sillTop-side,trim);
            w.quad(sillTop+side+ledge-drop,sillTop+side-drop,sillTop+side,sillTop+side+ledge,trim);
            w.quad(sillTop-side-drop,sillTop+side-drop,sillTop+side+ledge-drop,sillTop-side+ledge-drop,trim);
            // Close the recess with district masonry. The architecture pass
            // renders both faces; a single surface avoids coplanar depth fights.
            const auto backL=sillTop-side+back,backR=sillTop+side+back;
            const auto backTopL=lintel-side+back,backTopR=lintel+side+back;
            w.tiledQuad(backL,backR,backTopR,backTopL,masonry,1.f);
            w.quad(sillTop-side,sillTop-side+back,lintel-side+back,lintel-side,stone);
            w.quad(sillTop+side+back,sillTop+side,lintel+side,lintel+side+back,stone);
            w.quad(lintel-side,lintel-side+back,lintel+side+back,lintel+side,stone);
            const bool hidden=(&edge==secondWall)?hideSecondChest:hideChest;
            if(!hidden){
            auto front=sill+up*.024f-inward*.012f,topFront=front+up*.21f;
            side=axis*(wide*.43f);const auto rear=inward*-.23f;
            w.quad(front-side,front+side,topFront+side,topFront-side,oak);
            w.quad(front+side,front+side+rear,topFront+side+rear,topFront+side,oak);
            w.quad(front-side+rear,front-side,topFront-side,topFront-side+rear,oak);
            w.quad(topFront-side+rear,topFront+side+rear,front+side+rear,front-side+rear,oak);
            w.quad(front-side,front+side,front+side+rear,front-side+rear,soot);
            const auto hinge=topFront+rear,lip=opened?hinge+up*.225f+inward*.038f:topFront;
            w.quad(hinge-side,hinge+side,lip+side,lip-side,oak);
            for(float sign:{-.67f,.67f}){
                auto strap=side*sign;
                w.rod(front+strap+inward*.004f,topFront+strap+inward*.004f,.010f,ironwork);
                w.rod(hinge+strap+up*.009f,lip+strap+up*.009f,.009f,ironwork);
            }
            auto latch=topFront-up*.032f+inward*.012f;
            w.hoop(latch,axis,up,.027f,.008f,opened?ironwork:Paint{Gilt,{.87f,.61f,.16f},true});
            }
            const auto latch=sill+up*(.024f+.21f-.032f);
            w.setChest({w.world(latch),iron::unit(w.world(c+inward)-w.world(c)),iron::unit(w.world(c+axis)-w.world(c)),w.world(sill)},&edge==secondWall);
        }else if(room.outdoors){
            wall(0,1,true);
            // Continuous 4cm dressed stone coping cap across every outdoor parapet
            // with mitred corner joins so inner, outer and bevel corners stay 100%
            // watertight with zero hollow tops. Skip protruding coping on vista edges
            // coplanar with the viewer's shared z=0 wall plane (prevents z-fighting
            // against solidReturn piers).
            if(!(viewedFrom>=0 && edgeOnGate[i])){
            auto capL=a,capR=b;
            capL.y=capR.y=std::max(a.y,b.y)+1.0f;
            const Vec3 capH=up*.040f;
            auto cornerBisector=[&](bool first,float dist){
                const Vec3 pt=first?edge.a:edge.b;
                for(size_t j=0;j<room.edges.size();++j){
                    if(j==i)continue;
                    const auto& other=room.edges[j];
                    const Vec3 oPt=first?other.b:other.a;
                    if(std::hypot(pt.x-oPt.x,pt.z-oPt.z)>.002f)continue;
                    const Vec3 oa=w.local(other.a),ob=w.local(other.b);
                    Vec3 oAxis=ob-oa;oAxis.y=0;
                    const float oLen=length(oAxis);
                    if(oLen<1e-5f)continue;
                    oAxis=oAxis*(1.f/oLen);
                    const Vec3 oIn{oAxis.z,0,-oAxis.x};
                    const Vec3 sum=inward+oIn;
                    const float denom=iron::dot(sum,inward);
                    if(denom>.25f)return sum*(dist/denom);
                }
                return inward*dist;
            };
            const Vec3 capInL=cornerBisector(true,.018f);
            const Vec3 capInR=cornerBisector(false,.018f);
            const Vec3 rawOutL=suppressBacking?cornerBisector(true,-.018f):(offset(0)+cornerBisector(true,-.012f));
            const Vec3 rawOutR=suppressBacking?cornerBisector(false,-.018f):(offset(1)+cornerBisector(false,-.012f));
            const Vec3 dL=iron::dot(rawOutL,inward*-1.f)<.018f?cornerBisector(true,-.018f):rawOutL;
            const Vec3 dR=iron::dot(rawOutR,inward*-1.f)<.018f?cornerBisector(false,-.018f):rawOutR;
            auto clearVistaPlane=[&](Vec3 p){
                if(viewedFrom>=0 && viewedGate){
                    const Vec3 wp=w.world(p);
                    const float z=iron::dot(wp-viewedGate->center,viewedInward);
                    if(z<.008f)return w.local(wp+viewedInward*(.008f-z));
                }
                return p;
            };
            const Vec3 pInL=clearVistaPlane(capL+capInL),pInR=clearVistaPlane(capR+capInR);
            const Vec3 pOutL=clearVistaPlane(capL+dL),pOutR=clearVistaPlane(capR+dR);
            w.tiledQuad(pInL,pInR,pInR+capH,pInL+capH,trim,.8f);
            w.tiledQuad(pOutR,pOutL,pOutL+capH,pOutR+capH,trim,.8f);
            w.tiledQuad(pInL+capH,pInR+capH,pOutR+capH,pOutL+capH,trim,.8f);
            w.tiledQuad(pOutL,pInL,pInL+capH,pOutL+capH,trim,.8f);
            w.tiledQuad(pInR,pOutR,pOutR+capH,pInR+capH,trim,.8f);
            // Seal any vertical corner step or micro-sliver at edge.a where two
            // outdoor parapet edges meet (including 0.38m annex elevation steps).
            const bool nearViewedPlane=viewedFrom>=0 && viewedGate &&
                iron::dot(edge.a-viewedGate->center,viewedInward)<.04f;
            if(!back.openFirst && !nearViewedPlane){
                const Vec3 cBase{a.x,a.y,a.z};
                const Vec3 cOut=cornerBisector(true,-.022f);
                const Vec3 cIn=cornerBisector(true,.016f);
                const float pillarH=capL.y+0.042f-cBase.y;
                if(pillarH>.10f){
                    const Vec3 cMid=cBase+(cIn+cOut)*.5f+up*(pillarH*.5f);
                    w.block(cMid,{.024f,pillarH*.5f,.024f},trim,.8f);
                }
            }
            }

        }else if(overlooksDistrict(edge)){
            wall(0,1,true);
            // Frame the open district overlook with a moulded stone sill,
            // gothic colonnade piers and pointed arcade arches instead of a
            // raw unframed rectangular cutout in the wall.
            auto left=a,right=b;
            left.y=right.y=std::max(a.y,b.y)+1.f;
            const auto inset=inward*.035f;
            w.quad(left-inset*.5f,right-inset*.5f,right+inset,left+inset,trim);
            w.quad(left+inset-up*.04f,right+inset-up*.04f,right+inset,left+inset,trim);
            auto highL=a,highR=b;
            highL.y=highR.y=top;
            backingPanel(0,1,highL-up*.22f,highR-up*.22f,highL,highR);
            if(!suppressBacking)w.tiledQuad(highL-up*.22f,highR-up*.22f,highR-up*.22f+offset(1),highL-up*.22f+offset(0),trim,.8f);
            w.tiledQuad(highL-up*.22f,highR-up*.22f,highR,highL,masonry,1.f);
            w.quad(highL-up*.22f,highR-up*.22f,highR-up*.22f+inset,highL-up*.22f+inset,trim);
            const float openH=(highL.y-.22f)-left.y;
            if(openH>.45f && span>.55f){
                const int arcBays=std::max(1,int(std::round(span/1.15f)));
                const float bayW=span/arcBays;
                for(int k=0;k<=arcBays;++k){
                    const auto post=left+axis*(bayW*k);
                    w.shaft(post,post+up*openH,.045f,.038f,trim,6);
                    w.shaft(post+up*(openH-.08f),post+up*openH,.065f,.045f,trim,6);
                }
                for(int k=0;k<arcBays;++k){
                    const auto bayMid=left+axis*(bayW*(k+.5f));
                    const float archW=std::max(.24f,bayW-.10f);
                    const float rise=std::min(.34f,openH*.34f);
                    const float archSpring=std::max(.08f,openH-rise-.05f);
                    w.arch(bayMid+inward*.008f,axis,archW,archSpring,rise,.045f,trim,false);
                }
            }
        }else if(static_cast<int>(i)==windows[0] || static_cast<int>(i)==windows[1]){
            const float width=std::min(1.36f,span*.63f);
            const float start=.5f-(width*.5f+Workshop::windowRim)/span,finish=1.f-start;
            wall(0,start,false);wall(start,finish,true);wall(finish,1,false);
            auto sill=point(.5f);
            sill.y=std::max(a.y,b.y)+winSillH;
            const float height=room.bossArena?std::min(2.25f,top-sill.y-.14f):std::min(1.55f,top-sill.y-.11f);
            auto glass=room.level==3?fern:room.level==5||room.level==7?night:rose;
            const int paneIdx=static_cast<int>(i)==windows[0]?1:2;
            w.window(sill,axis,inward,width,height,trim,glass,true,&masonry,top-sill.y,paneIdx,suppressBacking?0.f:back.depth,1.f,room.level);
            // Emit slanting volumetric god-rays streaming inward & downward from every
            // indoor gothic window (intact stained glass AND broken breaches) into data.volumetric,
            // bounded strictly to walkable room width so shafts never poke through opposite walls.
            const Vec3 sillW=w.world(sill);
            const Vec3 inwardW=iron::unit(w.world(sill+inward)-sillW,{0,0,1});
            const float maxProbe=room.bossArena?3.80f:2.55f;
            float clearDist=.75f;
            for(float d=.25f;d<=maxProbe;d+=.15f){
                if(!room.walkable(sillW+inwardW*d))break;
                clearDist=d;
            }
            const float floorAtReach=room.height(sillW.x+inwardW.x*std::min(clearDist,.65f),
                                                 sillW.z+inwardW.z*std::min(clearDist,.65f));
            bool paneBroken=false;
            for(const auto& p:w.panes())if(p.index==paneIdx){paneBroken=p.broken;break;}
            w.volumetricWindowShaft(sill,axis,inward,width,height,weather,paneBroken,
                                    std::max(.70f,clearDist-.08f),floorAtReach-sillW.y);
        } else wall(0,1,false);
        w.endWall();
    }

    const float vaultSpan=room.bossArena?2.40f:room.halfWidth;
    auto crown=[&](float x,float z){
        float distance2=vaultSpan*vaultSpan;
        for(const auto& edge:room.edges){
            const float dx=edge.b.x-edge.a.x,dz=edge.b.z-edge.a.z;
            const float t=std::clamp(((x-edge.a.x)*dx+(z-edge.a.z)*dz)/std::max(dx*dx+dz*dz,1e-10f),0.f,1.f);
            const float ex=x-(edge.a.x+dx*t),ez=z-(edge.a.z+dz*t);
            distance2=std::min(distance2,ex*ex+ez*ez);
        }
        const float depth=std::sqrt(distance2)/vaultSpan;
        return w.local({x,spring+rise*std::sqrt(depth),z});
    };
    if(!room.outdoors)for(const auto& r:room.floors){
        const int nx=std::max(1,int(std::ceil((r.maxX-r.minX)/1.8f)));
        const int nz=std::max(1,int(std::ceil((r.maxZ-r.minZ)/1.8f)));
        // Sample the middle of each edge as well as the bay's keystone so
        // the ridge continues down the corridor and forks across junctions.
        for(int iz=0;iz<nz;++iz)for(int ix=0;ix<nx;++ix){
            const float x0=r.minX+(r.maxX-r.minX)*ix/nx,x1=r.minX+(r.maxX-r.minX)*(ix+1)/nx;
            const float z0=r.minZ+(r.maxZ-r.minZ)*iz/nz,z1=r.minZ+(r.maxZ-r.minZ)*(iz+1)/nz;
            const float xm=(x0+x1)*.5f,zm=(z0+z1)*.5f;
            std::array<Vec3,8> ring{crown(x0,z0),crown(xm,z0),crown(x1,z0),crown(x1,zm),
                                    crown(x1,z1),crown(xm,z1),crown(x0,z1),crown(x0,zm)};
            auto key=crown(xm,zm);
            for(int j=0;j<8;++j){
                const auto k=(j+1)%8;
                for(auto p:{ring[j],ring[k],key}){auto at=w.world(p);w.tiledVertex(p,ceiling,at.x,at.z);}
            }
        }
    }
    if(room.outdoors && !room.edges.empty()){
        const dungeon::WallEdge* lanternEdge=nullptr;
        auto isChestEdge=[&](const dungeon::WallEdge& e){
            return chestRoom(room.index) && chestWall!=chestEdges && (&e==&*chestWall || &e==secondWall);
        };
        for(const auto& e:room.edges)
            if(!isChestEdge(e) && (!lanternEdge || length(e.b-e.a)>length(lanternEdge->b-lanternEdge->a)))
                lanternEdge=&e;
        if(!lanternEdge)lanternEdge=&*std::max_element(room.edges.begin(),room.edges.end(),[](const auto& a,const auto& b){
            return length(a.b-a.a)<length(b.b-b.a);
        });
        const auto axis=iron::unit(lanternEdge->b-lanternEdge->a);
        const auto outward=Vec3{axis.z,0,-axis.x};
        const float offset=isChestEdge(*lanternEdge)?.42f:.21f;
        const auto base=w.local((lanternEdge->a+lanternEdge->b)*.5f+outward*offset+up*.90f);
        w.lantern(base,FixtureKind::Gas,.52f,true);
    }
    if(mirrorSite)w.addMirror(mirrorSite->foot,mirrorSite->inward,std::min(.46f,mirrorSite->score-.04f));
    if(sconce){
        auto inward=sconce->inward;
        auto mount=sconce->foot+up*2.13f+inward*.012f;
        const float protrusion=std::min(.13f,room.halfWidth*.34f);
        auto lamp=mount+inward*protrusion;
        w.rod(mount,lamp,.020f,trim);
        w.shaft(lamp,lamp+up*.12f,.035f,.057f,room.level==2||room.level==7?emberGlow:fern,6);
        w.shaft(lamp+up*.12f,lamp+up*.17f,.064f,.021f,trim,6);
        const auto kind=room.level==2||room.level==7?FixtureKind::Ember:room.level==3?FixtureKind::Gas:FixtureKind::Sconce;
        w.fixture(kind,lamp+up*.06f,inward-up*.35f);
        // Centered 360-degree radial volumetric haze halo around every indoor wall gas sconce / ember lamp.
        const Vec3 sconceCol=kind==FixtureKind::Ember?Vec3{1.0f,.46f,.16f}
                            :kind==FixtureKind::Gas?Vec3{.36f,.94f,.80f}
                            :Vec3{1.0f,.84f,.50f};
        w.volumetricHalo(lamp+up*.06f+inward*.03f,.54f,sconceCol*.88f);
    }
}

// Brass nosing follows the floor itself around an elbow. Its curve starts
// on the approach so the change of direction reads before reaching the bend.
inline void elbowInlays(Workshop& w,const dungeon::DungeonRoom& room,const std::vector<Vec3>& path,float){
    if(room.platform || room.carrier || room.obstacle.kind!=dungeon::BodyMove::Walk)return;
    for(size_t i=1;i+1<path.size();++i){
        auto incoming=path[i]-path[i-1],outgoing=path[i+1]-path[i];
        incoming.y=outgoing.y=0;
        const float lead=std::min({length(incoming)*.45f,length(outgoing)*.45f,room.halfWidth*.82f});
        if(lead<.06f)continue;
        incoming=iron::unit(incoming);outgoing=iron::unit(outgoing);
        const float alignment=iron::dot(incoming,outgoing);
        if(alignment>.88f || alignment<-.98f)continue;
        const auto corner=path[i],start=corner-incoming*lead,end=corner+outgoing*lead;
        Vec3 last=start;
        for(int step=1;step<=8;++step){
            const float t=step/8.f,u=1.f-t;
            const auto current=start*(u*u)+corner*(2.f*u*t)+end*(t*t);
            const auto d=current-last;
            const auto edge=iron::unit(Vec3{-d.z,0,d.x})*.012f;
            std::array<Vec3,4> corners{last+edge,current+edge,current-edge,last-edge};
            if(std::all_of(corners.begin(),corners.end(),[&](Vec3 p){return room.walkable(p);})){
                const bool overPit=room.hazard && room.hazard->hasPit() &&
                    std::any_of(corners.begin(),corners.end(),[&](Vec3 p){return room.hazard->inside(p,.02f);});
                if(!overPit){
                    for(auto& p:corners){p.y=room.height(p.x,p.z)+.008f;p=w.local(p);}
                    w.quad(corners[0],corners[1],corners[2],corners[3],brass);
                }
            }
            last=current;
        }
    }
}

// Multi-plane 3D outdoor gothic skyline beyond the parapet with three distinct
// atmospheric modes (MistyDay, RainyStorm with active lightning bolts + slanted
// rain, and calm MoonlitNight with moon, halo & stars):
//  Plane 1 (near):  aqueduct piers, flying buttress arches & terrace lanterns
//  Plane 2 (mid):   angled 3D gabled houses, windows & skybridges
//  Plane 3 (outer): multi-tiered belfries, cathedral spires & buttress towers
//  Plane 4 (far):   atmospheric horizon ramparts, distant spires & weather sky
inline void roofscape(Workshop& w,float x,float z,int district,
                      OutdoorWeather weather=OutdoorWeather::MoonlitNight,
                      uint32_t weatherSeed=0){
    const bool isMisty=(weather==OutdoorWeather::MistyDay);
    const bool isStorm=(weather==OutdoorWeather::RainyStorm);
    const bool isNight=(weather==OutdoorWeather::MoonlitNight);
    const float baseR=std::hypot(x,z);
    const float nearR=baseR+3.6f;
    const float midR=baseR+9.8f;
    const float outerR=baseR+17.2f;
    const float farR=baseR+25.0f;
    const float skyR=baseR+31.0f;
    // Weather-driven sky dome gradient & architectural palettes.
    const Paint horizon=isMisty?Paint{Slate,{.78f,.82f,.86f},true}
                       :isStorm?Paint{Slate,{.36f,.40f,.46f},true}
                               :Paint{Slate,{.22f,.27f,.40f},true};
    const Paint midSky =isMisty?Paint{Slate,{.63f,.69f,.75f},true}
                       :isStorm?Paint{Slate,{.18f,.21f,.28f},true}
                               :Paint{Slate,{.082f,.115f,.215f},true};
    const Paint zenith =isMisty?Paint{Slate,{.49f,.56f,.64f},true}
                       :isStorm?Paint{Slate,{.092f,.114f,.168f},true}
                               :Paint{Slate,{.028f,.044f,.108f},true};
    const Paint amberPane=isStorm?Paint{Lozenge,{.84f,.62f,.30f},true}:Paint{Lozenge,{.96f,.74f,.36f},true};
    const Paint tealPane =isStorm?Paint{Lozenge,{.34f,.76f,.70f},true}:Paint{Lozenge,{.38f,.86f,.78f},true};
    const Paint rosePane =isStorm?Paint{Lancet,{.78f,.38f,.30f},true}:Paint{Lancet,{.88f,.44f,.34f},true};
    const Paint dayPane{Slate,{.24f,.28f,.34f},true};
    const Paint mainGlow=isMisty?dayPane:((district==3||district==4)?tealPane:(district==7?rosePane:amberPane));
    const Paint altGlow =isMisty?dayPane:((district%2)?amberPane:tealPane);
    // Volumetric front/side shading contrast adapted per weather mode.
    const Paint midFront=isMisty?Paint{Brick,{.49f,.50f,.53f},true}
                        :isStorm?Paint{Brick,{.29f,.27f,.30f},true}
                                :Paint{Brick,{.34f,.27f,.27f},true};
    const Paint midSide =isMisty?Paint{Brick,{.39f,.42f,.46f},true}
                        :isStorm?Paint{Brick,{.16f,.17f,.21f},true}
                                :Paint{Brick,{.17f,.14f,.17f},true};
    const Paint midStoneFront=isMisty?Paint{Ashlar,{.55f,.57f,.60f},true}
                             :isStorm?Paint{Ashlar,{.33f,.35f,.40f},true}
                                     :Paint{Ashlar,{.38f,.38f,.43f},true};
    const Paint midStoneSide =isMisty?Paint{Ashlar,{.44f,.47f,.51f},true}
                             :isStorm?Paint{Ashlar,{.19f,.21f,.26f},true}
                                     :Paint{Ashlar,{.21f,.22f,.27f},true};
    const Paint midRoof   =isMisty?Paint{Slate,{.40f,.45f,.50f},true}
                          :isStorm?Paint{Slate,{.17f,.21f,.27f},true}
                                  :Paint{Slate,{.19f,.23f,.30f},true};
    const Paint outerFront=isMisty?Paint{Ashlar,{.57f,.61f,.66f},true}
                          :isStorm?Paint{Ashlar,{.23f,.26f,.33f},true}
                                  :Paint{Ashlar,{.25f,.27f,.35f},true};
    const Paint outerSide =isMisty?Paint{Ashlar,{.49f,.54f,.59f},true}
                          :isStorm?Paint{Ashlar,{.14f,.17f,.23f},true}
                                  :Paint{Ashlar,{.14f,.16f,.23f},true};
    const Paint outerRoof =isMisty?Paint{Slate,{.50f,.55f,.61f},true}
                          :isStorm?Paint{Slate,{.15f,.19f,.26f},true}
                                  :Paint{Slate,{.15f,.19f,.27f},true};
    const Paint spireCopper=isMisty?Paint{Copper,{.45f,.57f,.58f},true}
                           :isStorm?Paint{Copper,{.18f,.33f,.35f},true}
                                   :Paint{Copper,{.20f,.38f,.36f},true};
    const Paint farSilhouette=isMisty?Paint{Linen,{.67f,.71f,.75f},true}
                             :isStorm?Paint{Linen,{.18f,.21f,.28f},true}
                                     :Paint{Linen,{.12f,.15f,.23f},true};
    const Paint farSilhouetteDark=isMisty?Paint{Linen,{.61f,.66f,.71f},true}
                                 :isStorm?Paint{Linen,{.13f,.16f,.22f},true}
                                         :Paint{Linen,{.085f,.108f,.175f},true};
    const Paint nearPier=isMisty?Paint{Ashlar,{.54f,.55f,.56f}}
                        :isStorm?Paint{Ashlar,{.36f,.37f,.40f}}
                                :Paint{Ashlar,{.40f,.39f,.41f}};
    const Paint nearTrim=isMisty?Paint{Ashlar,{.64f,.65f,.66f}}
                        :isStorm?Paint{Ashlar,{.46f,.48f,.51f}}
                                :Paint{Ashlar,{.50f,.49f,.50f}};

    // Helper: emit a true 3D gabled gothic building with contrasting front/side
    // facades, overhanging pitched slate roof, and recessed glowing windows.
    auto building3D=[&](Vec3 centerBase,Vec3 fwd,float halfW,float halfD,float wallH,float roofH,
                        Paint frontM,Paint sideM,Paint roofM,bool litWindows,int winCols,int winRows,Paint glow){
        const Vec3 side{-fwd.z,0,fwd.x};
        const Vec3 W=side*halfW,D=fwd*halfD,H=up*wallH;
        const Vec3 bFL=centerBase-W-D,bFR=centerBase+W-D,bBL=centerBase-W+D,bBR=centerBase+W+D;
        const Vec3 tFL=bFL+H,tFR=bFR+H,tBL=bBL+H,tBR=bBR+H;
        // Four walls: inward-facing front uses moonlit shade; flanks use deeper shadow.
        w.tiledQuad(bFL,bFR,tFR,tFL,frontM,1.6f);
        w.tiledQuad(bBR,bBL,tBL,tBR,sideM,1.6f);
        w.tiledQuad(bFR,bBR,tBR,tFR,sideM,1.6f);
        w.tiledQuad(bBL,bFL,tFL,tBL,sideM,1.6f);
        // Projecting cornice eave and pitched gable roof.
        const Vec3 eaveW=side*(halfW+.18f),eaveD=fwd*(halfD+.16f);
        const Vec3 eFL=centerBase+H-eaveW-eaveD,eFR=centerBase+H+eaveW-eaveD;
        const Vec3 eBL=centerBase+H-eaveW+eaveD,eBR=centerBase+H+eaveW+eaveD;
        const Vec3 rL=centerBase+H-eaveW+up*roofH,rR=centerBase+H+eaveW+up*roofH;
        w.tiledQuad(eFL,eFR,rR,rL,roofM,1.4f);
        w.tiledQuad(eBR,eBL,rL,rR,roofM,1.4f);
        w.tri(tFL,tBL,centerBase+H-W+up*roofH,sideM);
        w.tri(tFR,tBR,centerBase+H+W+up*roofH,sideM);
        // Mullioned gothic windows on the inward-facing facade.
        if(litWindows && winCols>0 && winRows>0){
            const float winW=std::min(.44f,(halfW*1.35f)/winCols);
            const float winH=std::min(.78f,(wallH*.42f)/std::max(1,winRows));
            for(int r=0;r<winRows;++r){
                const float wy=centerBase.y+wallH-(r+1.f)*(winH+.65f);
                if(wy<centerBase.y+1.4f)continue;
                for(int c=0;c<winCols;++c){
                    const float u=winCols==1?0.f:(-1.f+2.f*float(c)/(winCols-1));
                    const Vec3 wc=centerBase+side*(u*halfW*.58f)-fwd*(halfD+.03f)+up*(wy-centerBase.y);
                    const Vec3 hw=side*(winW*.5f),hh=up*(winH*.5f);
                    w.quad(wc-hw*1.28f-hh*1.16f,wc+hw*1.28f-hh*1.16f,wc+hw*1.28f+hh*1.22f,wc-hw*1.28f+hh*1.22f,sideM);
                    const Vec3 gf=wc-fwd*.02f;
                    w.quad(gf-hw-hh,gf+hw-hh,gf+hw+hh,gf-hw+hh,glow);
                    w.tri(gf-hw+hh,gf+hw+hh,gf+hh*1.45f,glow);
                }
            }
        }
    };

    // 0. Sky dome, canal, quay and stepped lower street terrain.
    constexpr int skySegs=24;
    const float quayR=std::max(baseR+1.2f,nearR-1.4f);
    const Vec3 foot=up*-7.6f,waterline=up*-6.3f,street=up*-4.7f,upperStreet=up*-3.6f;
    for(int i=0;i<skySegs;++i){
        const float a=2*pi*i/skySegs,b=2*pi*(i+1)/skySegs;
        const Vec3 u{std::cos(a),0,std::sin(a)},v{std::cos(b),0,std::sin(b)};
        const auto crown=up*(skyR*1.08f);
        const auto lowA=u*skyR-up*8.f,midA=u*skyR+up*(skyR*.22f),hiA=u*skyR+up*(skyR*.58f);
        const auto lowB=v*skyR-up*8.f,midB=v*skyR+up*(skyR*.22f),hiB=v*skyR+up*(skyR*.58f);
        for(auto p:{lowA,lowB,midB,lowA,midB,midA})w.vertex(p,p.y<0?horizon:midSky,.5f,.5f);
        for(auto p:{midA,midB,hiB,midA,hiB,hiA})w.vertex(p,p.y<skyR*.35f?midSky:zenith,.5f,.5f);
        for(auto p:{hiA,hiB,crown})w.vertex(p,zenith,.5f,.5f);
        w.tri(waterline,u*quayR+waterline,v*quayR+waterline,water);
        w.tiledQuad(u*quayR+foot,v*quayR+foot,v*quayR+street,u*quayR+street,stone,2.f);
        w.tiledQuad(u*quayR+street,v*quayR+street,v*midR+street,u*midR+street,slate,3.f);
        w.tiledQuad(u*midR+street,v*midR+street,v*midR+upperStreet,u*midR+upperStreet,stone,2.4f);
        w.tiledQuad(u*midR+upperStreet,v*midR+upperStreet,v*skyR+upperStreet,u*skyR+upperStreet,slate,4.f);
    }

    // Weather-specific celestial / cloud canopy features:
    if(isNight){
        // Pale moon disc + double silvery-blue lunar halo + subtle stars (MoonlitNight ONLY).
        const float moonAz=float(district)*0.78f+0.55f;
        const Vec3 moonDir=iron::unit({std::cos(moonAz)*.84f,.48f,std::sin(moonAz)*.84f});
        const Vec3 moonPos=moonDir*(skyR*.92f);
        const Vec3 mRight=iron::unit(iron::cross(up,moonDir),across);
        const Vec3 mUp=iron::unit(iron::cross(moonDir,mRight),up);
        const Paint moonOuterHalo{Slate,{.24f,.31f,.46f},true};
        const Paint moonHalo{Slate,{.46f,.54f,.68f},true};
        const Paint moonCore{Marble,{.94f,.93f,.86f},true};
        for(int i=0;i<14;++i){
            const float t0=2*pi*i/14,t1=2*pi*(i+1)/14;
            const Vec3 d0=mRight*std::cos(t0)+mUp*std::sin(t0);
            const Vec3 d1=mRight*std::cos(t1)+mUp*std::sin(t1);
            for(auto p:{moonPos,moonPos+d0*1.45f,moonPos+d1*1.45f})w.vertex(p,moonCore,.5f,.5f);
            for(auto p:{moonPos+d0*1.45f,moonPos+d1*1.45f,moonPos+d1*2.45f,
                        moonPos+d0*1.45f,moonPos+d1*2.45f,moonPos+d0*2.45f})w.vertex(p,moonHalo,.5f,.5f);
            for(auto p:{moonPos+d0*2.45f,moonPos+d1*2.45f,moonPos+d1*3.75f,
                        moonPos+d0*2.45f,moonPos+d1*3.75f,moonPos+d0*3.75f})w.vertex(p,moonOuterHalo,.5f,.5f);
        }
        // Subtle deterministic starfield high across the indigo dome.
        auto starHash=[](uint32_t s){
            s^=s>>16;s*=0x7feb352du;s^=s>>15;s*=0x846ca68bu;s^=s>>16;
            return float(s&0xffffu)/65535.f;
        };
        const uint32_t starBase=weatherSeed^uint32_t(district*0x9e3779b9u)^0x53544152u;
        for(int s=0;s<48;++s){
            const float az=starHash(starBase+uint32_t(s)*13u+1u)*2.f*pi;
            const float el=.24f+starHash(starBase+uint32_t(s)*13u+2u)*.68f;
            const float cEl=std::cos(el);
            const Vec3 sDir{std::cos(az)*cEl,std::sin(el),std::sin(az)*cEl};
            if(iron::dot(sDir,moonDir)>.955f)continue; // keep clear of lunar halo
            const Vec3 sPos=sDir*(skyR*.94f);
            const Vec3 sR=iron::unit(iron::cross(up,sDir),across);
            const Vec3 sU=iron::unit(iron::cross(sDir,sR),up);
            const float rad=.11f+.09f*starHash(starBase+uint32_t(s)*13u+3u);
            const float bright=.68f+.30f*starHash(starBase+uint32_t(s)*13u+4u);
            const Paint starPaint{Marble,{(s%5==0)?bright*.96f:bright*.86f,bright*.91f,bright},true};
            const Vec3 a=sPos-sR*rad,b=sPos+sR*rad,c=sPos+sU*rad,d=sPos-sU*rad;
            for(auto p:{a,b,c,a,c,d})w.vertex(p,starPaint,.5f,.5f);
        }
    }else if(isStorm){
        // Continuous brooding thundercloud canopy hanging high across the storm sky.
        const Paint cloudDark{Slate,{.10f,.12f,.17f},true};
        const Paint cloudRim{Slate,{.18f,.21f,.27f},true};
        for(int band=0;band<2;++band){
            const float cR=skyR*(band==0?.84f:.70f);
            const float cY=skyR*(band==0?.36f:.56f);
            constexpr int puffs=12;
            const float halfArc=cR*(pi/float(puffs))*1.18f;
            for(int i=0;i<puffs;++i){
                const float a=2.f*pi*(float(i)+.35f*band)/puffs;
                const Vec3 dir{std::cos(a),0,std::sin(a)},side{-dir.z,0,dir.x};
                const Vec3 center=dir*cR+up*(cY+float((i*5+district+band*3)%4)*1.0f);
                const float pw=halfArc+float((i+district)%3)*.9f;
                const float ph=2.8f+float((i*3+band)%3)*.85f;
                // Subtle slate cloud underbelly + darker brooding thunderhead crown.
                const Vec3 bL=center-side*pw,bR=center+side*pw;
                const Vec3 mL=bL+up*(ph*.42f)+dir*.7f,mR=bR+up*(ph*.42f)+dir*.7f;
                const Vec3 tL=bL*.82f+up*(ph*1.45f),tR=bR*.82f+up*(ph*1.45f);
                for(auto p:{bL,bR,mR,bL,mR,mL})w.vertex(p,cloudRim,.5f,.5f);
                for(auto p:{mL,mR,tR,mL,tR,tL})w.vertex(p,cloudDark,.5f,.5f);
            }
        }
    }else if(isMisty){
        // Soft pearl-grey overcast daylight cloud swells overhead (NO moon, NO stars).
        const Paint mistCloudHi{Slate,{.72f,.77f,.82f},true};
        const Paint mistCloudLo{Slate,{.64f,.70f,.76f},true};
        constexpr int puffs=12;
        const float cR=skyR*.86f;
        const float halfArc=cR*(pi/float(puffs))*1.18f;
        for(int i=0;i<puffs;++i){
            const float a=2.f*pi*(float(i)+.2f)/float(puffs);
            const Vec3 dir{std::cos(a),0,std::sin(a)},side{-dir.z,0,dir.x};
            const Vec3 center=dir*cR+up*(skyR*.38f+float((i*3+district)%3)*1.2f);
            const float pw=halfArc+.8f,ph=2.8f;
            const Vec3 bL=center-side*pw,bR=center+side*pw;
            const Vec3 tL=bL+up*ph,tR=bR+up*ph;
            for(auto p:{bL,bR,tR,bL,tR,tL})w.vertex(p,(i%2==0)?mistCloudHi:mistCloudLo,.5f,.5f);
        }
    }

    // 1. Depth Plane 1 (Near): stone aqueduct piers, buttress arches & lanterns.
    constexpr int nearCount=12;
    for(int i=0;i<nearCount;++i){
        const float a=2*pi*(i+.35f)/nearCount;
        const Vec3 dir{std::cos(a),0,std::sin(a)},tan{-dir.z,0,dir.x};
        const float r=nearR+((i+district)%2?.9f:0.f);
        const float pierTop=-.25f+.55f*((i*5+district)%3);
        const Vec3 pBase=dir*r+street;
        const float h=pierTop-street.y;
        // Tapered stone buttress pier with moulded capstone.
        w.block(pBase+up*(h*.5f),{.52f,h*.5f,.52f},nearPier,1.2f);
        w.block(dir*r+up*(pierTop+.08f),{.64f,.10f,.64f},nearTrim,.9f);
        // Connecting arched viaduct parapet to adjacent near pier every other bay.
        if((i+district)%2==0){
            const float aNext=2*pi*(i+1.35f)/nearCount;
            const Vec3 dirN{std::cos(aNext),0,std::sin(aNext)};
            const float rN=nearR+(((i+1)+district)%2?.9f:0.f);
            const Vec3 mid=(dir*r+dirN*rN)*.5f;
            const Vec3 spanVec=dirN*rN-dir*r;
            const float spanLen=length(spanVec);
            const Vec3 spanAxis=spanVec*(1.f/std::max(spanLen,.01f));
            const float archY=pierTop-.85f;
            w.arch(mid+up*(archY-1.1f),spanAxis,std::max(.8f,spanLen-.95f),.85f,.75f,.18f,nearPier,true,1.85f,&nearPier,1.4f);
            w.rod(dir*r+up*(pierTop+.12f),dirN*rN+up*(pierTop+.12f),.09f,nearTrim);
        }
        // Terrace lantern post (glowing in night/storm, unlit lead-glass during misty day).
        if((i+district)%3==0){
            const Vec3 lampFoot=dir*r+up*(pierTop+.18f);
            w.shaft(lampFoot,lampFoot+up*.72f,.055f,.035f,ironwork,6);
            w.shaft(lampFoot+up*.72f,lampFoot+up*.98f,.11f,.13f,isMisty?Paint{Slate,{.36f,.40f,.44f}}:altGlow,6);
            w.shaft(lampFoot+up*.98f,lampFoot+up*1.12f,.16f,.02f,ironwork,6);
        }
    }

    // 2. Depth Plane 2 (Midground): angled 3D gothic houses, gables & windows.
    constexpr int midCount=16;
    for(int i=0;i<midCount;++i){
        const float a=2*pi*(i+.5f)/midCount;
        const float skew=((i%2)?1.f:-1.f)*(.22f+.10f*((i+district)%3));
        const Vec3 dir{std::cos(a),0,std::sin(a)};
        const Vec3 bFwd{std::cos(a+skew),0,std::sin(a+skew)};
        const float r=midR+float((i*5+district*3)%4)*1.05f;
        const float halfW=1.35f+.35f*((i+district)%3);
        const float halfD=1.15f+.30f*((i*3+district)%3);
        const float wallH=5.4f+.85f*((i*7+district*5)%5);
        const float roofH=1.45f+.35f*((i*3+district)%4);
        const bool stoneStyle=(i+district)%3==0;
        const Paint glow=(i%3==0)?altGlow:mainGlow;
        const bool showWins=isMisty?((i+district)%3==0):isStorm?((i+district)%2==0):((i+district)%4!=3);
        building3D(dir*r+street,bFwd,halfW,halfD,wallH,roofH,
                   stoneStyle?midStoneFront:midFront,stoneStyle?midStoneSide:midSide,midRoof,
                   showWins,2+(i%2),1+(wallH>7.2f?1:0),glow);
        // Stone chimney stack on alternating midground rooftops.
        if((i+district)%2==0){
            const Vec3 side{-bFwd.z,0,bFwd.x};
            const Vec3 chim=dir*r+side*(halfW*.55f)+up*(street.y+wallH+roofH*.55f);
            w.shaft(chim-up*.4f,chim+up*1.15f,.24f,.22f,midStoneFront,4);
            w.shaft(chim+up*1.15f,chim+up*1.32f,.31f,.31f,nearTrim,4);
        }
        // High arched skybridge linking pairs of midground houses.
        if((i+district)%5==1){
            const float aNext=2*pi*(i+1.5f)/midCount;
            const Vec3 dirN{std::cos(aNext),0,std::sin(aNext)};
            const float rN=midR+float(((i+1)*5+district*3)%4)*1.05f;
            const float bridgeY=1.25f+.55f*((i+district)%3);
            const Vec3 pA=dir*r+up*bridgeY,pB=dirN*rN+up*bridgeY;
            w.rod(pA,pB,.14f,midStoneFront);
            w.rod(pA+up*.38f,pB+up*.38f,.045f,ironwork);
        }
    }

    // 3. Depth Plane 3 (Outer Skyline): tall belfries, spires & cathedral wings.
    constexpr int outerCount=18;
    for(int i=0;i<outerCount;++i){
        const float a=2*pi*i/outerCount+.12f;
        const float skew=((i%2)?-.18f:.18f);
        const Vec3 dir{std::cos(a),0,std::sin(a)};
        const Vec3 bFwd{std::cos(a+skew),0,std::sin(a+skew)};
        const float r=outerR+float((i*7+district*11)%5)*1.05f;
        const int type=(i*5+district)%6;
        const float halfW=1.85f+.45f*((i+district)%3);
        const float halfD=1.65f+.40f*((i*3+district)%3);
        const float wallH=type==0?11.8f:type==4?9.6f:7.2f+.95f*((i*7+district*3)%5);
        const float roofH=type==0?1.8f:2.1f+.4f*(i%4);
        const bool showWins=isMisty?false:isStorm?((i+district)%3==0):((i+district)%3!=2);
        building3D(dir*r+upperStreet,bFwd,halfW,halfD,wallH,roofH,
                   outerFront,outerSide,outerRoof,showWins,2,2,mainGlow);
        if(type==0 || type==4){
            // Stepped cathedral belfry + tall verdigris copper spire.
            const Vec3 baseTop=dir*r+upperStreet+up*(wallH+roofH*.35f);
            const float belfryH=type==0?4.8f:3.2f;
            const float spireH=type==0?5.4f:3.1f;
            w.shaft(baseTop,baseTop+up*belfryH,type==0?1.08f:.82f,type==0?.90f:.70f,outerFront,6);
            // Belfry slit facing inward (glowing at night/storm, shadowed arch in misty day).
            const Vec3 slit=baseTop-dir*(type==0?.96f:.74f)+up*(belfryH*.52f);
            const Vec3 side{-dir.z,0,dir.x};
            w.quad(slit-side*.20f-up*.65f,slit+side*.20f-up*.65f,slit+side*.20f+up*.65f,slit-side*.20f+up*.65f,mainGlow);
            w.shaft(baseTop+up*belfryH,baseTop+up*(belfryH+spireH),type==0?1.18f:.92f,0.f,spireCopper,6);
        }
    }

    // 4. Depth Plane 4 (Far Horizon): atmospheric 3D citadel ramparts & spires.
    constexpr int farCount=16;
    for(int i=0;i<farCount;++i){
        const float a=2*pi*(i+.25f)/farCount;
        const Vec3 dir{std::cos(a),0,std::sin(a)},side{-dir.z,0,dir.x};
        const float r=farR+float((i*11+district*5)%4)*.95f;
        const float wHalf=2.8f+.65f*(i%3);
        const float h=9.5f+1.8f*((i*7+district)%5);
        const Vec3 base=dir*r+upperStreet;
        auto flatQuad=[&](Vec3 p0,Vec3 p1,Vec3 p2,Vec3 p3,Paint m){
            for(auto p:{p0,p1,p2,p0,p2,p3})w.vertex(p,m,.5f,.5f);
        };
        const Vec3 dBack=dir*2.2f;
        flatQuad(base-side*wHalf,base+side*wHalf,base+side*wHalf+up*h,base-side*wHalf+up*h,farSilhouette);
        flatQuad(base+side*wHalf,base+side*wHalf+dBack,base+side*wHalf+dBack+up*h,base+side*wHalf+up*h,farSilhouetteDark);
        flatQuad(base-side*wHalf+dBack,base-side*wHalf,base-side*wHalf+up*h,base-side*wHalf+dBack+up*h,farSilhouetteDark);
        if((i+district)%3==0){
            const Vec3 spireBase=base+up*h;
            const Vec3 apex=spireBase+up*(4.6f+float(i%3)*1.4f)+dir*.5f;
            for(auto p:{spireBase-side*1.1f,spireBase+side*1.1f,apex})w.vertex(p,farSilhouette,.5f,.5f);
            for(auto p:{spireBase+side*1.1f,spireBase+dir*1.4f,apex})w.vertex(p,farSilhouetteDark,.5f,.5f);
            for(auto p:{spireBase-side*1.1f,apex,spireBase+dir*1.4f})w.vertex(p,farSilhouetteDark,.5f,.5f);
        }
    }

    // 5. Dynamic Weather Overlays (emitted at the tail so blending overlays the skyline cleanly).
    if(isStorm){
        // 5a. Dramatic 3D jagged forked lightning bolts (material tag 10.0) placed
        //     around all 4 cardinal quadrants (2 alternating parities per quadrant)
        //     so every outdoor view and every broken window sees real sky strikes!
        auto boltRibbon=[&](Vec3 p0,Vec3 p1,Vec3 side,float halfW,Vec3 col,float parityU,float coreV){
            const Vec3 s=side*halfW;
            const Vec3 q0=p0-s,q1=p0+s,q2=p1+s,q3=p1-s;
            w.weatherVertex(q0,col,parityU,coreV,10.f);
            w.weatherVertex(q1,col,parityU,coreV,10.f);
            w.weatherVertex(q2,col,parityU,coreV,10.f);
            w.weatherVertex(q0,col,parityU,coreV,10.f);
            w.weatherVertex(q2,col,parityU,coreV,10.f);
            w.weatherVertex(q3,col,parityU,coreV,10.f);
        };
        auto stormHash=[](uint32_t s){
            s^=s>>16;s*=0x7feb352du;s^=s>>15;s*=0x846ca68bu;s^=s>>16;
            return float(s&0xffffu)/65535.f;
        };
        const Vec3 boltCore{.94f,.97f,1.0f};
        const Vec3 boltHalo{.52f,.74f,1.0f};
        constexpr int boltCount=8;
        for(int k=0;k<boltCount;++k){
            const float parityU=(k%2==0)?.25f:.75f;
            const float az=2.f*pi*(float(k)+.18f+.14f*stormHash(weatherSeed+uint32_t(k)*23u))/float(boltCount);
            const Vec3 dir{std::cos(az),0,std::sin(az)},side{-dir.z,0,dir.x};
            const float r=outerR+3.4f+2.6f*stormHash(weatherSeed+uint32_t(k)*31u+5u);
            Vec3 cur=dir*r+up*15.8f;
            const float endY=1.2f+1.4f*stormHash(weatherSeed+uint32_t(k)*37u+7u);
            constexpr int segs=7;
            for(int s=1;s<=segs;++s){
                const float frac=float(s)/float(segs);
                const float jitter=(stormHash(weatherSeed+uint32_t(k)*97u+uint32_t(s)*13u)*2.f-1.f)*1.35f;
                const float y=15.8f+(endY-15.8f)*frac;
                const Vec3 nxt=dir*(r-.15f*s)+side*(jitter*(1.f-.25f*frac))+up*y;
                boltRibbon(cur,nxt,side,.78f,boltHalo,parityU,.20f);
                boltRibbon(cur,nxt,side,.21f,boltCore,parityU,.85f);
                // Forked side branches at mid-altitude.
                if(s==2 || s==4){
                    const float bSign=(s==2?1.f:-1.f)*((k%2)?-1.f:1.f);
                    const Vec3 bMid=nxt+side*(bSign*1.35f)-up*1.55f;
                    const Vec3 bEnd=bMid+side*(bSign*1.15f)-up*1.85f;
                    boltRibbon(nxt,bMid,side,.42f,boltHalo,parityU,.20f);
                    boltRibbon(nxt,bMid,side,.12f,boltCore,parityU,.85f);
                    boltRibbon(bMid,bEnd,side,.26f,boltHalo,parityU,.20f);
                    boltRibbon(bMid,bEnd,side,.08f,boltCore,parityU,.85f);
                }
                cur=nxt;
            }
        }
        // 5b. Three concentric high-altitude wind-slanted rain curtains (material tag 11.0),
        //     rising well into the overhead storm canopy (yTop >= 34 m) and gently converging
        //     overhead so looking upward never hits a low cutoff edge, while staying strictly
        //     outside all walkable rooms/facades near street level (r >= nearR + 0.65 m).
        //     Each 4-panel span maps u in [0, 1] (~10.4 m physical arc length) so rain streaks
        //     stay identically fine & slender in both dungeon terraces and wide city plazas.
        for(int ring=0;ring<3;++ring){
            const float r=nearR+(ring==0?.65f:ring==1?3.60f:7.40f);
            const float yBot=-4.2f;
            const float yTop=std::max(34.0f,skyR*.88f);
            const float rTop=r*(ring==0?.58f:ring==1?.66f:.74f);
            const float slant=(yTop-yBot)*(ring==0?.13f:ring==1?.15f:.17f);
            const Vec3 rainTint=ring==0?Vec3{.64f,.73f,.84f}
                               :ring==1?Vec3{.52f,.62f,.75f}
                                       :Vec3{.42f,.52f,.66f};
            const int rainSegs=std::clamp(int(std::round((2.f*pi*r)/2.6f)),24,64);
            for(int i=0;i<rainSegs;++i){
                const float a0=2.f*pi*float(i)/float(rainSegs),a1=2.f*pi*float(i+1)/float(rainSegs);
                const Vec3 d0{std::cos(a0),0,std::sin(a0)},d1{std::cos(a1),0,std::sin(a1)};
                const Vec3 t0{-d0.z,0,d0.x},t1{-d1.z,0,d1.x};
                const Vec3 b0=d0*r+up*yBot,b1=d1*r+up*yBot;
                const Vec3 top0=d0*rTop+t0*slant+up*yTop,top1=d1*rTop+t1*slant+up*yTop;
                const float u0=float(i%4)*.25f;
                const float u1=float((i%4)+1)*.25f;
                w.weatherVertex(b0,rainTint,u0,0.f,11.f);
                w.weatherVertex(b1,rainTint,u1,0.f,11.f);
                w.weatherVertex(top1,rainTint,u1,1.f,11.f);
                w.weatherVertex(b0,rainTint,u0,0.f,11.f);
                w.weatherVertex(top1,rainTint,u1,1.f,11.f);
                w.weatherVertex(top0,rainTint,u0,1.f,11.f);
            }
        }
    }else if(isMisty){
        // 5c. Atmospheric misty daylight horizon veil rings (material tag 12.0),
        //     shrouding the lower streets and midground/outer spire bases in soft pale fog.
        constexpr int mistSegs=24;
        for(int ring=0;ring<2;++ring){
            const float r=ring==0?(nearR+2.6f):(midR+4.2f);
            const float yBot=-5.2f,yTop=ring==0?4.2f:8.6f;
            const Vec3 mistCol=ring==0?Vec3{.72f,.77f,.81f}:Vec3{.78f,.82f,.86f};
            for(int i=0;i<mistSegs;++i){
                const float a0=2.f*pi*float(i)/mistSegs,a1=2.f*pi*float(i+1)/mistSegs;
                const Vec3 d0{std::cos(a0),0,std::sin(a0)},d1{std::cos(a1),0,std::sin(a1)};
                const Vec3 b0=d0*r+up*yBot,b1=d1*r+up*yBot;
                const Vec3 top0=d0*r+up*yTop,top1=d1*r+up*yTop;
                const float u0=float(i)/mistSegs+float(ring)*.25f;
                const float u1=float(i+1)/mistSegs+float(ring)*.25f;
                w.weatherVertex(b0,mistCol,u0,0.f,12.f);
                w.weatherVertex(b1,mistCol,u1,0.f,12.f);
                w.weatherVertex(top1,mistCol,u1,1.f,12.f);
                w.weatherVertex(b0,mistCol,u0,0.f,12.f);
                w.weatherVertex(top1,mistCol,u1,1.f,12.f);
                w.weatherVertex(top0,mistCol,u0,1.f,12.f);
            }
        }
    }
}
// Street furniture is authored on the far side of the walking chart and
// participates in the same scenery clipping as the district beyond it.
inline void peripheralDressing(Workshop& w,const dungeon::DungeonRoom& room,float x,float z){
    const float side=room.part%2?1.f:-1.f;
    const Vec3 foot{side*x,-.24f,-z*.29f};
    const auto peak=foot+up*1.67f;
    switch(room.level%4){
    case 0: // Funerary monument, visible between the arches.
        w.block(foot,{.49f,.21f,.58f},stone);
        w.shaft(foot+up*.21f,peak,.32f,.17f,pale,4);
        w.shaft(peak,peak+up*.56f,.24f,0,slate,4);
        break;
    case 1: // Wrought sign with a suspended seal.
        w.rod(foot,peak+up*.64f,.065f,ironwork);
        w.rod(peak+up*.59f,peak+up*.59f+depth*.74f,.037f,brass);
        w.rod(peak+up*.23f,peak+up*.59f+depth*.47f,.026f,ironwork);
        w.hoop(peak+up*.29f+depth*.57f,depth,up,.28f,.066f,brass,12);
        break;
    case 2: // Flanged iron drain rising from the masonry.
        w.shaft(foot,peak,.14f,.14f,ironwork,8);
        w.shaft(peak,peak+across*(side*.82f),.14f,.14f,ironwork,8);
        for(float h:{.29f,1.28f})w.shaft(foot+up*h,foot+up*(h+.07f),.18f,.18f,brass,8);
        break;
    default: // Open iron cloche over a stone urn.
        w.shaft(foot,foot+up*.39f,.18f,.34f,stone,8);
        for(float d:{-.28f,.28f})
            w.rod(foot+up*.39f+depth*d,peak,.028f,green);
        w.hoop(foot+up*.82f,across,depth,.20f,.033f,green,10);
        break;
    }
    if(room.hangingVotive){
        const Vec3 top{side*x,2.64f,z*.26f};
        w.rod(top,top+across*(side*.49f),.035f,ironwork);
        w.shaft(top+across*(side*.49f)-up*2.68f,top+across*(side*.49f),.085f,.056f,stone,6);
        const auto base=top-up*.47f;
        for(int i=0;i<3;++i){
            const float a=2*pi*i/3;
            const Vec3 rim{std::cos(a)*.20f,0,std::sin(a)*.20f};
            w.rod(top+rim*.27f,base+rim,.011f,brass);
        }
        w.shaft(base-up*.13f,base,.061f,.24f,ironwork,8);
        w.shaft(base,base+up*.025f,.24f,.24f,brass,8);
        for(int i=0;i<3;++i){
            const float a=2*pi*i/3;
            auto wick=base+Vec3{.09f*std::cos(a),.025f,.09f*std::sin(a)};
            w.shaft(wick,wick+up*.085f,.028f,.027f,pale,5);
            w.shaft(wick+up*.085f,wick+up*.126f,.012f,0,{Gilt,{1,.51f,.18f},true},5);
        }
    }
}

inline void threshold(Workshop& w,const dungeon::DungeonRoom& room,const dungeon::Gate& gate,float roofY,bool next,bool sidePassage=false) {
    auto o=w.local(gate.center);
    auto f=iron::unit(w.local(gate.center+gate.forward)-o);
    auto x=iron::unit(Vec3{-f.z,0,f.x});
    const float r=gate.halfWidth;
    auto frame=sidePassage?green:next?Paint{Reeding,{.32f,.255f,.17f}}:ironwork;
    const auto out=next?f:f*-1.f;
    const float lip=gate.halfWidth;
    // A short ladder bay can raise the ground at one jamb of the return
    // arch. Leave headroom above the highest point across the opening.
    // An approach may climb beside a lower portal on its way around
    // the bay. Hang the shared lintel from the room vault so it clears
    // both the portal landing and the neighbouring raised walk.
    float extraHeadroom=room.bossArena?0.f:std::max(0.f,roofY-gate.center.y-2.32f-
                                      std::clamp(room.halfWidth*.84f,.24f,.70f));
    if(room.obstacle.kind==dungeon::BodyMove::Ladder){
        for(float u:{-.99f,.99f}){
            const auto p=w.world(o+x*(lip*u));
            extraHeadroom=std::max(extraHeadroom,room.height(p.x,p.z)-gate.center.y);
        }
    }
    const bool tornJamb=!room.outdoors && (room.brokenWall || (dungeon::DungeonLayout::isAnnex(gate.destination) &&
                                              !dungeon::DungeonLayout::blindEnd(gate.destination)));
    if(tornJamb){
        const bool flankNeg=!room.walkable(w.world(o-x*(lip+.16f))) && !room.walkable(w.world(o-x*(lip+.30f)));
        const bool flankPos=!room.walkable(w.world(o+x*(lip+.16f))) && !room.walkable(w.world(o+x*(lip+.30f)));
        if(!flankNeg || !flankPos)return;
        for(float flank:{-1.f,1.f}){
            const int rows=flank<0?6:4;
            for(int i=0;i<rows;++i){
                const float sway=i%2?.04f:0.f;
                const auto at=o+x*(flank*(lip+.18f+sway))+up*(.14f+i*.28f);
                w.shaft(at-up*.138f,at+up*.138f,.19f,.175f,i%3?stone:pale,5);
            }
        }
        // The surviving springer and its fallen pieces outline the breach in
        // silhouette. Keep the sill and the full tracked opening unobstructed.
        const auto springer=o-x*(lip+.19f)+up*1.68f;
        w.shaft(springer,springer+x*.13f+up*.19f,.17f,.14f,pale,5);
        for(int i=0;i<3;++i){
            const auto foot=o+x*(lip+.22f+.15f*i)-out*(.19f+.085f*(i%2));
            w.shaft(foot,foot+up*(.16f-.035f*i)+out*.045f,.12f-.017f*i,.105f-.014f*i,stone,5);
        }
        return;
    }
    const bool internal=!sidePassage && (next?room.hallExit:room.hallEntry);
    const bool continuous=!sidePassage && (next?room.roundExit:room.roundEntry);
    // A connected opening shows the reciprocal shell from refreshArt().
    // Only the sealed entrance has a solid reveal and door behind its jambs.
    if(gate.destination<0 && !continuous){
        const auto end=o+out*.28f;
        bool clear=true;
        for(float d:{.03f,.08f,.12f,.20f,.28f})for(float u:{-.99f,-.5f,0.f,.5f,.99f})
            if(room.walkable(w.world(o+out*d+x*(lip*u))))clear=false;
        if(clear){
            if(!internal && !(room.bossArena && next))w.addDoor({gate.center,next?gate.forward:gate.forward*-1.f,lip,!next && gate.destination<0,2.35f+extraHeadroom});
            const auto l=o-x*lip,r=o+x*lip,back=end-o,top=up*(2.35f+extraHeadroom);
            w.tiledQuad(l,r,r+back,l+back,deck[room.level],.8f);
            w.quad(l,l+back,l+back+top,l+top,frame);
            w.quad(r,r+back,r+back+top,r+top,frame);
            // The passage beyond an opening folded door recedes into shadow.
            // A plain dark surface avoids the texture of a wall in the opening.
            const Paint dark{Linen,{.003f,.005f,.009f}};
            w.quad(l+back,r+back,r+back+top,l+back+top,dark);
            w.quad(l+top,r+top,r+top+back,l+top+back,slate);
        }
    }
    // An archway or header MUST ONLY be emitted when physically anchored to
    // solid non-walkable flanking walls on BOTH sides (never freestanding or
    // one-sided in open floor).
    auto solidFlank=[&](float sign){
        if(!room.walkable(w.world(o+x*(sign*(r+.035f)))))return true;
        const Vec3 jambW=w.world(o+x*(r*sign));
        for(const auto& e:room.edges){
            if(std::hypot(e.a.x-jambW.x,e.a.z-jambW.z)<.06f ||
               std::hypot(e.b.x-jambW.x,e.b.z-jambW.z)<.06f)return true;
        }
        return false;
    };
    const bool solidNeg=solidFlank(-1.f);
    const bool solidPos=solidFlank(1.f);
    const bool floatingOpen=(gate.destination>=0 && (!solidNeg || !solidPos));
    if(dungeon::DungeonLayout::gravityGate(room.index,gate.destination)){
        // Subtle atmospheric electrical charge suspended in the gravity-gate air
        // volume: delicate pale-blue/teal micro-arcs and faint ionized motes
        // hovering strictly clear of jamb walls and floor (zero wall decorations).
        const Vec3 arcCore{.64f,.92f,1.0f};
        const Vec3 arcTeal{.28f,.84f,.95f};
        const float spanLat=std::max(.18f,lip-.18f);
        auto hashf=[](uint32_t s){
            s^=s>>16;s*=0x7feb352du;s^=s>>15;s*=0x846ca68bu;s^=s>>16;
            return float(s&0xffffu)/65535.f;
        };
        const uint32_t baseSeed=uint32_t(room.index*73856093u)^uint32_t(gate.destination*19349663u);
        for(int k=0;k<7;++k){
            const float fx=(hashf(baseSeed+k*17u+1u)*2.f-1.f)*spanLat;
            const float fy=.48f+hashf(baseSeed+k*17u+2u)*1.48f;
            const float fz=-.10f-hashf(baseSeed+k*17u+3u)*.32f;
            const Vec3 p0=o+x*fx+up*fy+out*fz;
            if(!room.walkable(w.world(p0)))continue;
            const float phaseU=hashf(baseSeed+k*17u+4u);
            w.electricMote(p0,.0085f,(k%2==0)?arcCore:arcTeal,phaseU);
            // Jagged 3-segment ionized micro-arc drifting upward/diagonally in mid-air.
            Vec3 cur=p0;
            for(int seg=0;seg<3;++seg){
                const float dx=(hashf(baseSeed+k*31u+seg*5u+1u)*2.f-1.f)*.055f;
                const float dy=.045f+hashf(baseSeed+k*31u+seg*5u+2u)*.065f;
                const float dz=(hashf(baseSeed+k*31u+seg*5u+3u)*2.f-1.f)*.045f;
                const Vec3 nxt=cur+x*dx+up*dy+out*dz;
                w.electricSpark(cur,nxt,.0034f,(seg==1)?arcCore:arcTeal,phaseU);
                cur=nxt;
            }
            w.electricMote(cur,.0065f,arcCore,std::fmod(phaseU+.37f,1.f));
        }
    }
    // Open-air parapet rooms have no roof or full-height enclosing walls; frame
    // their thresholds with parapet-height stone gate piers anchored to solid
    // parapet flanks instead of a tall floating arch sticking into open sky.
    if(room.outdoors){
        for(int s:{-1,1}){
            const auto base=o+x*s*(r+.078f);
            bool crowding=false;
            for(int i=0;i<8;++i){
                const float angle=i*pi*.25f;
                const auto rim=base+Vec3{.09f*std::cos(angle),0,.09f*std::sin(angle)};
                if(room.walkable(w.world(rim)))crowding=true;
            }
            if(crowding || room.walkable(w.world(base)) || room.walkable(w.world(o+x*s*(r+.20f))))continue;
            w.shaft(base,base+up*1.04f,.075f,.062f,stone,6);
            w.shaft(base+up*1.04f,base+up*1.14f,.095f,.070f,frame,6);
            if(next){
                const auto gem=base+up*1.22f;
                w.shaft(gem-up*.05f,gem,.015f,.035f,{Gilt,{.98f,.73f,.27f},true},4);
                w.shaft(gem,gem+up*.05f,.035f,.012f,{Gilt,{.98f,.73f,.27f},true},4);
            }
        }
        return;
    }
    // The cloister vault and the flat ceiling of a folded bay can meet at
    // different heights. Close the entire gable down to the doorway lintel.
    // A continuous rotunda already has the other half of its vault here.
    constexpr std::array<Paint,8> wallPaints{soot,{Tilework,{.46f,.55f,.49f}},soot,green,
                                             stone,oak,stone,{Marble,{.36f,.28f,.36f}}};
    const auto wallMasonry=wallPaints[room.level];
    const float wallTop=std::max(2.53f,roofY-gate.center.y);
    if(!internal){
        if(!floatingOpen){
        // Seat the face on the room side so its trim can overlap the adjoining
        // wall in silhouette without sharing the masonry depth plane.
        // Keep apex (spring + 0.25 = 2.30m) strictly below the 2.32m ceiling
        // springline so the next room's vault never hangs inside the arch.
        const auto face=o-out*.018f;
        const float spring=2.05f+extraHeadroom;
        constexpr float archRise=.25f;
        w.arch(face+up*(spring-.01f),x,2*r,.01f,archRise,.055f,frame,true,wallTop-spring+.01f,&wallMasonry);
        // Close the 18mm curved intrados return between the room-side arch face
        // and the gate plane so oblique upward views show solid arch thickness.
        for(int i=0;i<12;++i){
            const float t0=-1.f+i/6.f,t1=-1.f+(i+1)/6.f;
            const auto a0=Workshop::archPoint(o,x,2*r,spring,archRise,t0);
            const auto b0=Workshop::archPoint(o,x,2*r,spring,archRise,t1);
            const auto a1=Workshop::archPoint(face,x,2*r,spring,archRise,t0);
            const auto b1=Workshop::archPoint(face,x,2*r,spring,archRise,t1);
            w.quad(a0,b0,b1,a1,frame);
        }
        // Project alternating voussoirs into the room. Their soffits and
        // top edges show the thickness of the arch at a glancing angle.
        for(int i=0;i<8;++i){
            const float l=-1.f+i*.25f+.012f,h=l+.226f;
            const auto a=Workshop::archPoint(face,x,2*r,spring,archRise,l);
            const auto b=Workshop::archPoint(face,x,2*r,spring,archRise,h);
            const auto upper=[&](Vec3 p,float t){return p+x*(t*.064f)+up*(.072f*(1.f-std::abs(t)));};
            const auto c=upper(b,h),d=upper(a,l);
            const auto relief=out*(-.038f);
            const Paint cutStone=(i==3 || i==4)?frame:stone;
            w.quad(a+relief,b+relief,c+relief,d+relief,cutStone);
            w.quad(a,b,b+relief,a+relief,frame);
            w.quad(c,d,d+relief,c+relief,cutStone);
            w.quad(a,d,d+relief,a+relief,frame);
            w.quad(b,c,c+relief,b+relief,frame);
        }
        for(int sign:{-1,1}){
            const auto jamb=o+x*(r*sign),front=face+x*(r*sign);
            const auto edge=x*(.055f*sign);
            // Seal the upper spandrel side thickness from gate plane to arch face.
            if(wallTop>spring){
                const auto spOuter0=jamb+edge,spOuter1=front+edge;
                w.quad(spOuter0+up*spring,spOuter1+up*spring,spOuter1+up*wallTop,spOuter0+up*wallTop,frame);
            }
            w.quad(jamb,front,front+up*spring,jamb+up*spring,frame);
            w.quad(front,front+up*spring,front+edge+up*spring,front+edge,frame);
        }
        }
    }else if(!continuous && !floatingOpen){
        // Offset internal hall lintels 12mm into their own chamber to avoid
        // coplanar overlap with the reciprocal hall, and close soffit + jambs.
        const auto face=o-out*.012f;
        const auto l0=o-x*lip,r0=o+x*lip,l1=face-x*lip,r1=face+x*lip;
        w.tiledQuad(l1+up*2.30f,r1+up*2.30f,r1+up*wallTop,l1+up*wallTop,wallMasonry,1.f);
        w.quad(l0+up*2.30f,r0+up*2.30f,r1+up*2.30f,l1+up*2.30f,frame);
        for(int sign:{-1,1}){
            const auto jamb=o+x*(lip*sign),front=face+x*(lip*sign);
            const auto edge=x*(.055f*sign);
            w.quad(jamb,front,front+up*2.30f,jamb+up*2.30f,frame);
            w.quad(front,front+up*2.30f,front+edge+up*2.30f,front+edge,frame);
        }
    }
    if(!floatingOpen)for(int s:{-1,1}) {
        auto base=o+x*s*(r+.078f);
        // On tiny layouts the neighbouring return path can touch a jamb. Keep
        // the wayfinding arch overhead in that case.
        bool crowding=false;
        for(int i=0;i<8;++i){
            const float angle=i*pi*.25f;
            const auto rim=base+Vec3{.09f*std::cos(angle),0,.09f*std::sin(angle)};
            if(room.walkable(w.world(rim)))crowding=true;
        }
        if(crowding || room.walkable(w.world(base)))continue;
        const Vec3 baseW=w.world(base);
        bool inChestRecess=false;
        for(bool sec:{false,true}){
            if(const auto& cm=w.chestMount(sec)){
                const Vec3 d=baseW-cm->sill;
                const float intoWall=-iron::dot(d,cm->inward);
                if(intoWall>-.08f && intoWall<.44f && std::abs(iron::dot(d,cm->along))<.40f)inChestRecess=true;
            }
        }
        if(inChestRecess)continue;
        w.shaft(base,base+up*(1.94f+extraHeadroom),.065f,.048f,frame,6);
        w.shaft(base+up*(1.86f+extraHeadroom),base+up*(2.04f+extraHeadroom),.085f,.055f,frame,6);
        if(next) {
            auto gem=base+up*1.44f;
            w.shaft(gem-up*.08f,gem,.015f,.042f,{Gilt,{.98f,.73f,.27f},true},4);
            w.shaft(gem,gem+up*.08f,.042f,.012f,{Gilt,{.98f,.73f,.27f},true},4);
        }
    }
    if(sidePassage && !floatingOpen){
        // A split teal keystone identifies a lateral connection from either side.
        auto stone=o+up*(2.22f+extraHeadroom)-out*.035f;
        for(int sign:{-1,1})w.rod(stone,stone+up*.11f+x*(sign*.095f),.022f,fern);
    }
    if(next) {
        // Three small brass chevrons inlaid on the correct approach.
        for(int i=0;i<3;++i) {
            auto p=o-f*(.075f+i*.095f);
            auto at=w.world(p);
            if(!room.walkable(at))continue;
            p.y=w.local({at.x,room.height(at.x,at.z),at.z}).y+.014f;
            w.rod(p-x*.044f-f*.027f,p,.008f,brass);
            w.rod(p+x*.044f-f*.027f,p,.008f,brass);
        }
    }
}

// Carved architectural lintel/keystone relief glyph marking ONLY the 4 special
// rooms (Smithy, Sewing, Reliquary, NextFloor). All other doorways stay completely
// unmarked (zero text, zero glyph).
// Assumes `w` is framed at (gate.center, outward) where +X = viewer right, +Y = up,
// -Z = toward viewer on the current-room side of the doorway.
inline void specialRoomDoorwayGlyph(Workshop& w,dungeon::SpecialRoomGlyph glyph,
                                    float yCenter,float zBase,float halfWidth,
                                    bool outdoorGatehouse=false){
    if(glyph==dungeon::SpecialRoomGlyph::None)return;
    const float s=std::clamp(halfWidth/.48f,.68f,1.05f);
    const float tabletW=.165f*s;
    const float tabletH=.136f*s;
    const float R=.104f*s;
    const Paint frameStone{Ashlar,{.35f,.32f,.29f}};
    const Paint recessSlate{Slate,{.075f,.080f,.095f}};
    const Paint trimBrass{Copper,{.58f,.38f,.16f}};
    // Carved stone keystone boss anchoring the tablet cleanly to the arch masonry.
    if(!outdoorGatehouse){
        const float anchorZ=.5f*(zBase-.018f);
        const float anchorHalfZ=std::max(.010f,.5f*std::abs(zBase+.018f));
        w.block({0.f,yCenter+tabletH+.014f*s,anchorZ},{.046f*s,.024f*s,anchorHalfZ},frameStone);
    }
    // Outer stone escutcheon tablet + dark carved recess + thin brass inlay frame.
    w.block({0.f,yCenter,zBase-.008f},{tabletW,tabletH,.008f},frameStone);
    const float innerW=tabletW-.017f*s,innerH=tabletH-.016f*s;
    w.block({0.f,yCenter,zBase-.014f},{innerW,innerH,.004f},recessSlate);
    const float rimZ=zBase-.019f,rimT=.0055f*s;
    w.block({0.f,yCenter+innerH-rimT,rimZ},{innerW,rimT,.003f},trimBrass);
    w.block({0.f,yCenter-innerH+rimT,rimZ},{innerW,rimT,.003f},trimBrass);
    w.block({-innerW+rimT,yCenter,rimZ},{rimT,innerH,.003f},trimBrass);
    w.block({innerW-rimT,yCenter,rimZ},{rimT,innerH,.003f},trimBrass);

    const float zBack=zBase-.019f;
    const float zFace=zBase-.031f;
    auto pt=[&](float gx,float gy,float z)->Vec3{return {gx*R,yCenter+gy*R,z};};
    auto reliefQuad2D=[&](float x0,float y0,float x1,float y1,float x2,float y2,float x3,float y3,
                          Paint m,float extraDepth=0.f){
        const float zf=zFace-extraDepth;
        const Vec3 b0=pt(x0,y0,zBack),b1=pt(x1,y1,zBack),b2=pt(x2,y2,zBack),b3=pt(x3,y3,zBack);
        const Vec3 f0=pt(x0,y0,zf),   f1=pt(x1,y1,zf),   f2=pt(x2,y2,zf),   f3=pt(x3,y3,zf);
        Paint side=m;side.color=m.color*.58f;
        w.reliefQuad(f0,f1,f2,f3,m,true);
        w.reliefQuad(b0,b1,f1,f0,side,false);
        w.reliefQuad(b1,b2,f2,f1,side,false);
        w.reliefQuad(b2,b3,f3,f2,side,false);
        w.reliefQuad(b3,b0,f0,f3,side,false);
    };
    auto reliefBox=[&](float cx,float cy,float hx,float hy,Paint m,float extraDepth=0.f){
        reliefQuad2D(cx-hx,cy-hy,cx+hx,cy-hy,cx+hx,cy+hy,cx-hx,cy+hy,m,extraDepth);
    };
    auto reliefBar=[&](float x0,float y0,float x1,float y1,float halfT,Paint m,float extraDepth=0.f){
        const float dx=x1-x0,dy=y1-y0;
        const float len=std::hypot(dx,dy);
        if(len<1e-5f)return;
        const float nx=-dy/len*halfT,ny=dx/len*halfT;
        reliefQuad2D(x0-nx,y0-ny,x1-nx,y1-ny,x1+nx,y1+ny,x0+nx,y0+ny,m,extraDepth);
    };

    switch(glyph){
        case dungeon::SpecialRoomGlyph::Smithy:{
            // Anvil silhouette + poised forge hammer above.
            const Paint forgeBrass{Gilt,{.94f,.67f,.26f}};
            const Paint forgeSteel{Marble,{.88f,.86f,.82f}};
            reliefBox(-.08f,-.74f,.56f,.11f,forgeBrass);
            reliefQuad2D(-.36f,-.63f,.20f,-.63f,.14f,-.25f,-.30f,-.25f,forgeBrass);
            reliefBox(-.14f,-.08f,.50f,.18f,forgeBrass);
            reliefBox(-.78f,.00f,.15f,.10f,forgeBrass);
            reliefQuad2D(.35f,-.22f,.98f,.01f,.98f,.09f,.35f,.10f,forgeBrass);
            reliefBar(-.68f,.34f,.24f,.68f,.068f,forgeBrass);
            reliefBar(.10f,.88f,.42f,.48f,.115f,forgeSteel,.003f);
            break;
        }
        case dungeon::SpecialRoomGlyph::Sewing:{
            // Diagonal tailor's needle with hollow eye + flowing crimson thread + stitch dashes.
            const Paint needleBone{Marble,{.94f,.91f,.84f}};
            const Paint threadCrimson{Linen,{.90f,.24f,.22f}};
            reliefQuad2D(-.89f,-.79f,-.43f,-.41f,-.53f,-.31f,-.91f,-.77f,needleBone);
            reliefBar(-.48f,-.36f,.26f,.38f,.068f,needleBone);
            reliefBar(.24f,.36f,.35f,.61f,.048f,needleBone);
            reliefBar(.35f,.61f,.62f,.74f,.048f,needleBone);
            reliefBar(.24f,.36f,.49f,.47f,.048f,needleBone);
            reliefBar(.49f,.47f,.62f,.74f,.048f,needleBone);
            reliefBar(.43f,.55f,.84f,.48f,.056f,threadCrimson,.003f);
            reliefBar(.84f,.48f,.90f,.10f,.056f,threadCrimson,.003f);
            reliefBar(.90f,.10f,.48f,-.18f,.056f,threadCrimson,.003f);
            reliefBar(.48f,-.18f,.24f,-.52f,.056f,threadCrimson,.003f);
            reliefBar(.24f,-.52f,.64f,-.76f,.056f,threadCrimson,.003f);
            reliefBar(.64f,-.76f,.96f,-.60f,.056f,threadCrimson,.003f);
            reliefBar(-.96f,.46f,-.56f,.46f,.052f,threadCrimson);
            reliefBar(-.96f,.14f,-.56f,.14f,.052f,threadCrimson);
            reliefBar(-.34f,-.72f,.04f,-.72f,.052f,threadCrimson);
            break;
        }
        case dungeon::SpecialRoomGlyph::Reliquary:{
            // Pointed gothic shrine niche framing a sacred reliquary cross & lozenge jewel.
            const Paint relicGold{Gilt,{.96f,.80f,.32f}};
            const Paint relicBone{Marble,{.94f,.91f,.84f}};
            reliefBar(-.88f,-.78f,.88f,-.78f,.072f,relicGold);
            reliefBar(-.76f,-.78f,-.76f,.14f,.068f,relicGold);
            reliefBar(.76f,-.78f,.76f,.14f,.068f,relicGold);
            reliefBar(-.76f,.14f,0.f,.84f,.068f,relicGold);
            reliefBar(.76f,.14f,0.f,.84f,.068f,relicGold);
            reliefBox(0.f,-.58f,.28f,.08f,relicBone);
            reliefBar(0.f,-.54f,0.f,.46f,.078f,relicBone);
            reliefBar(-.44f,.06f,.44f,.06f,.078f,relicBone);
            reliefQuad2D(0.f,-.14f,.20f,.06f,0.f,.26f,-.20f,.06f,relicGold,.004f);
            break;
        }
        case dungeon::SpecialRoomGlyph::NextFloor:{
            // Three descending staircase steps + bold downward chevron arrow.
            const Paint stepStone{Marble,{.92f,.89f,.80f}};
            const Paint descentTeal{Copper,{.46f,.88f,.82f}};
            reliefBox(-.72f,.42f,.28f,.085f,stepStone);
            reliefBox(-.48f,.18f,.075f,.24f,stepStone);
            reliefBox(-.22f,-.04f,.30f,.085f,stepStone);
            reliefBox(.04f,-.28f,.075f,.24f,stepStone);
            reliefBox(.46f,-.50f,.46f,.085f,stepStone);
            reliefBox(0.f,-.78f,.92f,.065f,stepStone);
            reliefBar(.48f,.82f,.48f,.10f,.078f,descentTeal,.003f);
            reliefBar(.12f,.38f,.48f,-.02f,.082f,descentTeal,.003f);
            reliefBar(.84f,.38f,.48f,-.02f,.082f,descentTeal,.003f);
            break;
        }
        case dungeon::SpecialRoomGlyph::None:
        default:
            break;
    }
}

// Dressed gothic low stone wall / vaulting ledge matching the room's dado
// masonry, chamfered stone coping cap, engaged wall-bond pilasters, and
// forged wrought-iron plinth and coping straps (zero coplanar floor faces).
inline void drawGothicSill(Workshop& w,const dungeon::DungeonRoom& room){
    const auto& o=room.obstacle;
    if(o.kind!=dungeon::BodyMove::Hop || o.rise>0.f || room.brokenWall)return;
    constexpr std::array<Paint,8> trims{stone,oak,ironwork,green,pale,brass,slate,gilding};
    const auto dado=deck[room.level];
    const auto trim=trims[room.level];
    const Vec3 f=iron::unit({o.forward.x,0,o.forward.z},{0,0,1});
    const Vec3 r{-f.z,0,f.x};
    const float hw=o.halfWidth,hd=std::max(.11f,o.halfDepth),H=o.clearance;
    auto pt=[&](float x,float y,float z){return w.local(o.center+r*x+up*y+f*z);};
    auto bandQuad=[&](float x0,float x1,float y0,float y1,float z0,float z1,Paint p,float tileM){
        if(x1<=x0+1e-5f)return;
        w.tiledQuad(pt(x0,y0,z0),pt(x1,y0,z0),pt(x1,y1,z1),pt(x0,y1,z1),p,tileM);
    };
    const float plinthTop=std::min(.080f,H*.16f);
    const float plinthBevel=std::min(.112f,H*.22f);
    const float ironTrimBot=std::max(plinthBevel+.02f,H-.082f);
    const float copingBot=std::max(ironTrimBot+.010f,H-.068f);
    const float copingFlare=std::max(copingBot+.012f,H-.048f);
    const float copingChamfer=std::max(copingFlare+.014f,H-.018f);
    const float plinthZ=hd+.022f,ironZ=hd+.010f,copingZ=hd+.028f,crownZ=hd+.004f;
    // Front & back elevations (symmetric about z = 0) + end caps.
    for(float s:{-1.f,1.f}){
        const float xA=s>0?-hw:hw,xB=s>0?hw:-hw;
        auto face=[&](float y0,float y1,float z0,float z1,Paint p,float tileM){
            w.tiledQuad(pt(xA,y0,s*z0),pt(xB,y0,s*z0),pt(xB,y1,s*z1),pt(xA,y1,s*z1),p,tileM);
        };
        // 1. Wrought-iron base plinth + chamfered stone plinth ledge.
        face(.002f,plinthTop,plinthZ,plinthZ,ironwork,.6f);
        face(plinthTop,plinthBevel,plinthZ,hd,trim,.8f);
        // 2. Room-matching dressed dado masonry body.
        face(plinthBevel,ironTrimBot,hd,hd,dado,.8f);
        // 3. Recessed wrought-iron shadow trim under coping.
        face(ironTrimBot,copingBot,ironZ,ironZ,ironwork,.6f);
        // 4. Chamfered stone coping cap (lower flare, vertical fascia, upper bevel).
        face(copingBot,copingFlare,ironZ,copingZ,trim,.8f);
        face(copingFlare,copingChamfer,copingZ,copingZ,trim,.8f);
        face(copingChamfer,H,copingZ,crownZ,trim,.8f);
    }
    // End closures at x = ±hw so no open interior is ever visible at oblique angles.
    for(float side:{-1.f,1.f}){
        const float ex=side*hw;
        auto endCap=[&](float y0,float y1,float z0,float z1,Paint p,float tileM){
            const float a0=side>0?-z0:z0,b0=-a0,a1=side>0?-z1:z1,b1=-a1;
            w.tiledQuad(pt(ex,y0,a0),pt(ex,y0,b0),pt(ex,y1,b1),pt(ex,y1,a1),p,tileM);
        };
        endCap(.002f,plinthTop,plinthZ,plinthZ,ironwork,.6f);
        endCap(plinthTop,plinthBevel,plinthZ,hd,trim,.8f);
        endCap(plinthBevel,ironTrimBot,hd,hd,dado,.8f);
        endCap(ironTrimBot,copingBot,ironZ,ironZ,ironwork,.6f);
        endCap(copingBot,copingFlare,ironZ,copingZ,trim,.8f);
        endCap(copingFlare,copingChamfer,copingZ,copingZ,trim,.8f);
        endCap(copingChamfer,H,copingZ,crownZ,trim,.8f);
    }
    // Crown top stone coping slab (world-tiled).
    w.tiledQuad(pt(-hw,H,-crownZ),pt(hw,H,-crownZ),pt(hw,H,crownZ),pt(-hw,H,crownZ),trim,.7f);
    // Engaged gothic stone end pilasters bonding both ends into the corridor walls.
    const float pilW=std::min(.10f,hw*.24f);
    const float pilZ=hd+.024f,pilTop=copingBot,pilShoulder=std::max(plinthBevel+.02f,pilTop-.022f);
    for(float side:{-1.f,1.f}){
        const float x0=side<0?-hw:hw-pilW,x1=side<0?-hw+pilW:hw;
        for(float s:{-1.f,1.f}){
            bandQuad(x0,x1,.002f,pilShoulder,s*pilZ,s*pilZ,trim,.8f);
            bandQuad(x0,x1,pilShoulder,pilTop,s*pilZ,s*ironZ,trim,.8f);
        }
        const float innerX=side<0?x1:x0;
        w.tiledQuad(pt(innerX,.002f,-pilZ),pt(innerX,.002f,pilZ),pt(innerX,pilShoulder,pilZ),pt(innerX,pilShoulder,-pilZ),trim,.8f);
        w.tiledQuad(pt(innerX,pilShoulder,-pilZ),pt(innerX,pilShoulder,pilZ),pt(innerX,pilTop,ironZ),pt(innerX,pilTop,-ironZ),trim,.8f);
    }
    // Forged wrought-iron cramp straps wrapping over the stone coping cap with
    // subtle brass rivets so the ledge reads crisply in dim lantern light.
    const float strapHalf=std::min(.015f,hw*.04f);
    const float strapY=H+.003f,strapZ=copingZ+.003f;
    for(float frac:{-.50f,0.f,.50f}){
        const float cx=frac*hw;
        const float sx0=cx-strapHalf,sx1=cx+strapHalf;
        w.tiledQuad(pt(sx0,strapY,-crownZ),pt(sx1,strapY,-crownZ),pt(sx1,strapY,crownZ),pt(sx0,strapY,crownZ),ironwork,.5f);
        for(float s:{-1.f,1.f}){
            bandQuad(sx0,sx1,copingChamfer,strapY,s*strapZ,s*crownZ,ironwork,.5f);
            bandQuad(sx0,sx1,copingFlare,copingChamfer,s*strapZ,s*strapZ,ironwork,.5f);
            const float rivY=.5f*(copingFlare+copingChamfer);
            w.quad(pt(cx-.007f,rivY-.007f,s*(strapZ+.002f)),pt(cx+.007f,rivY-.007f,s*(strapZ+.002f)),
                   pt(cx+.007f,rivY+.007f,s*(strapZ+.002f)),pt(cx-.007f,rivY+.007f,s*(strapZ+.002f)),brass);
        }
    }
}

// Seamless architectural weathered-stone crawl-under archway (BodyMove::Duck):
// solid ashlar spandrel wall descending from the vaulted ceiling ridge all the
// way to the carved low segmental/pointed stone archway opening, anchored flush
// into both corridor side walls with bevelled stone voussoirs, proud keystone,
// solid dado cheeks, and curved stone intrados soffit (zero floating beams).
inline void drawCrawlArch(Workshop& w,const dungeon::DungeonRoom& room,float springY,float roofY){
    const auto& o=room.obstacle;
    if(o.kind!=dungeon::BodyMove::Duck)return;
    constexpr std::array<Paint,8> walls{soot,{Tilework,{.46f,.55f,.49f}},soot,green,
                                        stone,oak,stone,{Marble,{.36f,.28f,.36f}}};
    constexpr std::array<Paint,8> trims{stone,oak,ironwork,green,pale,brass,slate,gilding};
    const auto masonry=walls[room.level];
    const auto dado=deck[room.level];
    const auto trim=trims[room.level];
    const Vec3 f=iron::unit({o.forward.x,0,o.forward.z},{0,0,1});
    const Vec3 r{-f.z,0,f.x};
    const float baseY=o.center.y;
    const float hw=o.halfWidth;
    const float wallHW=hw+.025f; // Bury 2.5cm flush into both corridor side walls.
    const float hd=std::clamp(o.halfDepth,.16f,.22f);
    const float crownY=baseY+o.clearance;
    const float topY=std::max(roofY+.06f,springY+.30f);
    const float cheekW=std::clamp(hw*.26f,.15f,.34f);
    const float openHW=std::max(.44f,hw-cheekW);
    const float archSpring=baseY+std::max(.72f,o.clearance-.22f);
    const float dadoTop=std::min(archSpring-.06f,baseY+.73f);
    const float beltTop=std::min(archSpring-.01f,dadoTop+.052f);
    auto pt=[&](float x,float y,float z){return w.local(Vec3{o.center.x,0.f,o.center.z}+r*x+up*y+f*z);};
    auto archCurve=[&](float u){
        const float a=std::abs(u);
        return archSpring+(crownY-archSpring)*(1.f-a*a*(.62f+.38f*a));
    };
    // 1. Solid left & right stone jamb cheeks anchored flush into both corridor walls,
    //    matching room dado, belt trim, stone impost cap, and upper ashlar spandrel.
    for(float side:{-1.f,1.f}){
        const float xIn=side*openHW,xOut=side*wallHW;
        const float xLo=std::min(xIn,xOut),xHi=std::max(xIn,xOut);
        for(float s:{-1.f,1.f}){
            const float xA=s>0?xLo:xHi,xB=s>0?xHi:xLo;
            auto band=[&](float y0,float y1,float z0,float z1,Paint p,float tileM){
                if(y1<=y0+1e-4f)return;
                w.tiledQuad(pt(xA,y0,s*z0),pt(xB,y0,s*z0),pt(xB,y1,s*z1),pt(xA,y1,s*z1),p,tileM);
            };
            // Wrought-iron plinth base + room-matched dado + chamfered belt + impost + full spandrel.
            band(baseY+.002f,baseY+.075f,hd+.014f,hd+.014f,ironwork,.6f);
            band(baseY+.075f,dadoTop,hd,hd,dado,.8f);
            band(dadoTop,beltTop,hd+.012f,hd+.012f,trim,.8f);
            band(beltTop,archSpring-.045f,hd,hd,masonry,1.f);
            band(archSpring-.045f,archSpring,hd,hd+.022f,trim,.8f);
            // Upper ashlar spandrel columns rising continuously to the vaulted ceiling ridge.
            const int courses=std::max(1,int(std::ceil((topY-archSpring)/1.10f)));
            for(int c=0;c<courses;++c){
                const float y0=archSpring+(topY-archSpring)*float(c)/courses;
                const float y1=archSpring+(topY-archSpring)*float(c+1)/courses;
                band(y0,y1,hd,hd,masonry,1.f);
            }
        }
        // Solid inner jamb reveals facing the crawl-under throat (-hd to +hd).
        const float zA=side<0?-hd:hd,zB=-zA;
        w.tiledQuad(pt(xIn,baseY+.002f,zA),pt(xIn,baseY+.002f,zB),pt(xIn,baseY+.075f,zB),pt(xIn,baseY+.075f,zA),ironwork,.6f);
        w.tiledQuad(pt(xIn,baseY+.075f,zA),pt(xIn,baseY+.075f,zB),pt(xIn,dadoTop,zB),pt(xIn,dadoTop,zA),dado,.8f);
        w.tiledQuad(pt(xIn,dadoTop,zA),pt(xIn,dadoTop,zB),pt(xIn,archSpring,zB),pt(xIn,archSpring,zA),trim,.8f);
        // Protruding stone impost corbel cap at arch springline.
        const float impZ=hd+.024f;
        const float impX=xIn-side*.022f;
        w.tiledQuad(pt(xLo,archSpring-.045f,impZ),pt(xHi,archSpring-.045f,impZ),pt(xHi,archSpring,impZ),pt(xLo,archSpring,impZ),trim,.8f);
        w.tiledQuad(pt(xHi,archSpring-.045f,-impZ),pt(xLo,archSpring-.045f,-impZ),pt(xLo,archSpring,-impZ),pt(xHi,archSpring,-impZ),trim,.8f);
        w.tiledQuad(pt(impX,archSpring-.045f,zA),pt(impX,archSpring-.045f,zB),pt(impX,archSpring,zB),pt(impX,archSpring,zA),trim,.8f);
    }
    // 2. Curved stone intrados soffit + full ceiling-to-arch weathered ashlar spandrel wall
    //    + sculpted bevelled stone voussoirs framing the arch on both faces.
    constexpr int segs=12;
    const float vThick=.115f;
    const float vOut=hd+.024f;
    for(int i=0;i<segs;++i){
        const float u0=-1.f+2.f*float(i)/segs;
        const float u1=-1.f+2.f*float(i+1)/segs;
        const float x0=u0*openHW,x1=u1*openHW;
        const float y0=archCurve(u0),y1=archCurve(u1);
        // Curved stone intrados soffit spanning the full archway thickness [-hd, +hd].
        w.tiledQuad(pt(x0,y0,-hd),pt(x1,y1,-hd),pt(x1,y1,hd),pt(x0,y0,hd),trim,.7f);
        // Outward unit normal in (x, y) for bevelled voussoir extrados.
        const float tx=x1-x0,ty=y1-y0,tLen=std::max(1e-4f,std::hypot(tx,ty));
        const float nx=-ty/tLen,ny=tx/tLen; // points upward/outward from arch curve
        const float ex0=std::clamp(x0+nx*vThick,-wallHW,wallHW);
        const float ey0=y0+ny*vThick;
        const float ex1=std::clamp(x1+nx*vThick,-wallHW,wallHW);
        const float ey1=y1+ny*vThick;
        // Solid weathered ashlar spandrel wall above the arch curve all the way to roofY+0.06!
        for(float s:{-1.f,1.f}){
            const float zFace=s*hd;
            if(s>0){
                w.tiledQuad(pt(x0,y0,zFace),pt(x1,y1,zFace),pt(x1,topY,zFace),pt(x0,topY,zFace),masonry,1.f);
            }else{
                w.tiledQuad(pt(x1,y1,zFace),pt(x0,y0,zFace),pt(x0,topY,zFace),pt(x1,topY,zFace),masonry,1.f);
            }
            // Proud bevelled stone voussoir block (extruding 2.4cm from spandrel wall).
            const Paint vPaint=(i%2==0)?trim:stone;
            const float zV=s*vOut;
            if(s>0){
                w.tiledQuad(pt(x0,y0,zV),pt(x1,y1,zV),pt(ex1,ey1,zV),pt(ex0,ey0,zV),vPaint,.65f);
                // Extrados bevel returning to spandrel wall.
                w.tiledQuad(pt(ex0,ey0,zV),pt(ex1,ey1,zV),pt(ex1,ey1,zFace),pt(ex0,ey0,zFace),trim,.65f);
                // Intrados bevel returning to soffit edge.
                w.tiledQuad(pt(x0,y0,zFace),pt(x1,y1,zFace),pt(x1,y1,zV),pt(x0,y0,zV),trim,.65f);
            }else{
                w.tiledQuad(pt(x1,y1,zV),pt(x0,y0,zV),pt(ex0,ey0,zV),pt(ex1,ey1,zV),vPaint,.65f);
                w.tiledQuad(pt(ex1,ey1,zV),pt(ex0,ey0,zV),pt(ex0,ey0,zFace),pt(ex1,ey1,zFace),trim,.65f);
                w.tiledQuad(pt(x1,y1,zFace),pt(x0,y0,zFace),pt(x0,y0,zV),pt(x1,y1,zV),trim,.65f);
            }
        }
    }
    // 3. Proud trapezoidal carved stone keystone at the crown (x = 0, y = crownY).
    const float kBotW=.075f,kTopW=.112f,kTopY=crownY+vThick+.042f,kZ=hd+.036f;
    for(float s:{-1.f,1.f}){
        const float zF=s*hd,zK=s*kZ;
        if(s>0){
            w.tiledQuad(pt(-kBotW,crownY,zK),pt(kBotW,crownY,zK),pt(kTopW,kTopY,zK),pt(-kTopW,kTopY,zK),trim,.6f);
            w.tiledQuad(pt(-kTopW,kTopY,zK),pt(kTopW,kTopY,zK),pt(kTopW,kTopY,zF),pt(-kTopW,kTopY,zF),trim,.6f);
            w.tiledQuad(pt(-kBotW,crownY,zF),pt(kBotW,crownY,zF),pt(kBotW,crownY,zK),pt(-kBotW,crownY,zK),trim,.6f);
            w.tiledQuad(pt(-kBotW,crownY,zF),pt(-kBotW,crownY,zK),pt(-kTopW,kTopY,zK),pt(-kTopW,kTopY,zF),trim,.6f);
            w.tiledQuad(pt(kBotW,crownY,zK),pt(kBotW,crownY,zF),pt(kTopW,kTopY,zF),pt(kTopW,kTopY,zK),trim,.6f);
        }else{
            w.tiledQuad(pt(kBotW,crownY,zK),pt(-kBotW,crownY,zK),pt(-kTopW,kTopY,zK),pt(kTopW,kTopY,zK),trim,.6f);
            w.tiledQuad(pt(kTopW,kTopY,zK),pt(-kTopW,kTopY,zK),pt(-kTopW,kTopY,zF),pt(kTopW,kTopY,zF),trim,.6f);
            w.tiledQuad(pt(kBotW,crownY,zF),pt(-kBotW,crownY,zF),pt(-kBotW,crownY,zK),pt(kBotW,crownY,zK),trim,.6f);
            w.tiledQuad(pt(kBotW,crownY,zF),pt(kBotW,crownY,zK),pt(kTopW,kTopY,zK),pt(kTopW,kTopY,zF),trim,.6f);
            w.tiledQuad(pt(-kBotW,crownY,zK),pt(-kBotW,crownY,zF),pt(-kTopW,kTopY,zF),pt(-kTopW,kTopY,zK),trim,.6f);
        }
        // Subtle forged brass medallion stud in the keystone center.
        const float mY=.5f*(crownY+kTopY);
        w.quad(pt(-.012f,mY-.012f,s*(kZ+.002f)),pt(.012f,mY-.012f,s*(kZ+.002f)),
               pt(.012f,mY+.012f,s*(kZ+.002f)),pt(-.012f,mY+.012f,s*(kZ+.002f)),brass);
    }
}

// Spiraling stone turret staircase: solid carved central stone newel column,
// stepped radial wedge stone treads with risers, brass nosings & closed soffit,
// helical wrought-iron inner handrail, and radiating gothic turret vault ribs.
inline void drawSpiralStairTurret(Workshop& w,const dungeon::DungeonRoom& room,
                                  const std::vector<FloorGateBand>& floorBands,float springY,float roofY){
    if(!room.spiralStair)return;
    const auto& sp=*room.spiralStair;
    constexpr std::array<Paint,8> walls{soot,{Tilework,{.46f,.55f,.49f}},soot,green,
                                        stone,oak,stone,{Marble,{.36f,.28f,.36f}}};
    constexpr std::array<Paint,8> trims{stone,oak,ironwork,green,pale,brass,slate,gilding};
    const auto treadPaint=deck[room.level];
    const auto masonry=walls[room.level];
    const auto trim=trims[room.level];
    const int steps=std::max(12,sp.stepCount);
    const float rIn=std::max(.26f,sp.innerRadius-.015f);
    const float rOut=sp.outerRadius+.025f;
    // 1. Stepped radial wedge stone treads spanning the full helical turn.
    auto radialPt=[&](float radius,float ang,float y){
        return w.local({sp.center.x+radius*std::cos(ang),y,sp.center.z+radius*std::sin(ang)});
    };
    const float yMin=std::min(sp.lowY,sp.highY),yMax=std::max(sp.lowY,sp.highY);
    const float aStart=sp.startAngle+sp.sweepAngle*sp.marginFrac;
    const float aSpan=sp.sweepAngle*(1.f-2.f*sp.marginFrac);
    const float stepRise=(sp.highY-sp.lowY)/float(steps);
    for(int k=0;k<steps;++k){
        const float t0=float(k)/float(steps),t1=float(k+1)/float(steps);
        const float a0=aStart+aSpan*t0;
        const float a1=aStart+aSpan*t1;
        const float y0=sp.descending?(sp.highY-(sp.highY-sp.lowY)*t0):(sp.lowY+(sp.highY-sp.lowY)*t0);
        const float y1=sp.descending?(sp.highY-(sp.highY-sp.lowY)*t1):(sp.lowY+(sp.highY-sp.lowY)*t1);
        const float yTread=.5f*(y0+y1);
        const float yRiserBot=std::min(y0,y1)-std::abs(stepRise)-.06f;
        const float ySoffit=yTread-.34f;
        const Vec3 i0=radialPt(rIn,a0,yTread),o0=radialPt(rOut,a0,yTread);
        const Vec3 o1=radialPt(rOut,a1,yTread),i1=radialPt(rIn,a1,yTread);
        floorWithThresholds(w,room,{i0,o0,o1,i1},treadPaint,floorBands);
        // Vertical carved stone riser + gleaming brass step nosing on the ascending edge.
        const float rEdgeAng=sp.descending?a1:a0;
        const Vec3 rInTop=radialPt(rIn,rEdgeAng,yTread),rOutTop=radialPt(rOut,rEdgeAng,yTread);
        const Vec3 rInBot=radialPt(rIn,rEdgeAng,yRiserBot),rOutBot=radialPt(rOut,rEdgeAng,yRiserBot);
        w.tiledQuad(rInBot,rOutBot,rOutTop,rInTop,stone,.75f);
        w.rod(rInTop+up*.003f,rOutTop+up*.003f,.009f,brass);
        // Close the final top half-riser to the upper vestibule landing.
        if(k==steps-1){
            const float topAng=sp.descending?a0:a1;
            const float yCap=sp.descending?sp.lowY:sp.highY;
            const Vec3 cIn0=radialPt(rIn,topAng,yTread),cOut0=radialPt(rOut,topAng,yTread);
            const Vec3 cIn1=radialPt(rIn,topAng,yCap+.003f),cOut1=radialPt(rOut,topAng,yCap+.003f);
            w.tiledQuad(cIn0,cOut0,cOut1,cIn1,stone,.75f);
            w.rod(cIn1,cOut1,.009f,brass);
        }
        // Solid stone spiral soffit beneath every wedge tread so zero void shows from below.
        w.tiledQuad(radialPt(rIn,a0,ySoffit),radialPt(rOut,a0,ySoffit),
                    radialPt(rOut,a1,ySoffit),radialPt(rIn,a1,ySoffit),masonry,.85f);
    }
    // 2. Massive carved central stone newel column (16-sided drum, plinth base & Gothic capital).
    const float newelR=std::max(.24f,sp.innerRadius-.025f);
    const Vec3 colBase=w.local({sp.center.x,yMin-.48f,sp.center.z});
    const Vec3 colTop=w.local({sp.center.x,roofY+.12f,sp.center.z});
    w.shaft(colBase,colTop,newelR,newelR,masonry,16);
    w.shaft(w.local({sp.center.x,yMin-.04f,sp.center.z}),w.local({sp.center.x,yMin+.26f,sp.center.z}),
            newelR+.045f,newelR+.015f,trim,16);
    w.shaft(w.local({sp.center.x,springY-.28f,sp.center.z}),w.local({sp.center.x,springY+.06f,sp.center.z}),
            newelR+.015f,newelR+.095f,trim,16);
    // 3. Helical carved stone-and-iron spiral handrail winding up the central newel column.
    const float railR=sp.innerRadius+.042f;
    for(int k=0;k<steps;++k){
        const float t0=float(k)/float(steps),t1=float(k+1)/float(steps);
        const float a0=sp.startAngle+sp.sweepAngle*t0,a1=sp.startAngle+sp.sweepAngle*t1;
        const float y0=(sp.descending?(sp.highY-(sp.highY-sp.lowY)*t0):(sp.lowY+(sp.highY-sp.lowY)*t0))+.88f;
        const float y1=(sp.descending?(sp.highY-(sp.highY-sp.lowY)*t1):(sp.lowY+(sp.highY-sp.lowY)*t1))+.88f;
        const Vec3 p0=radialPt(railR,a0,y0),p1=radialPt(railR,a1,y1);
        w.rod(p0,p1,.024f,brass);
        if(k%2==0){
            w.rod(radialPt(sp.innerRadius-.01f,a0,y0-.08f),p0,.014f,ironwork);
        }
    }
    // 4. Radial gothic stone vault ribs arching from outer turret wall piers to the newel capital.
    for(int k=0;k<=4;++k){
        const float a=sp.startAngle+sp.sweepAngle*(float(k)/4.f);
        const Vec3 innerCap=radialPt(newelR+.06f,a,springY);
        const Vec3 outerPier=radialPt(sp.outerRadius-.02f,a,springY-.06f);
        const Vec3 midCrown=radialPt(.5f*(newelR+sp.outerRadius),a,roofY-.04f);
        w.rod(innerCap,midCrown,.045f,trim);
        w.rod(midCrown,outerPier,.045f,trim);
    }
}

// Dramatic sheer one-way masonry drop-off ledge: overhanging chamfered stone
// cornice supported by carved corbels, flanking broken stone parapet spurs
// framing the unobstructed central drop opening, and vertical buttresses below.
inline void drawDropLedge(Workshop& w,const dungeon::DungeonRoom& room){
    if(!room.dropLedge)return;
    const auto& dl=*room.dropLedge;
    constexpr std::array<Paint,8> trims{stone,oak,ironwork,green,pale,brass,slate,gilding};
    const auto trim=trims[room.level];
    const auto dado=deck[room.level];
    const Vec3 f=iron::unit({dl.forward.x,0,dl.forward.z},{1,0,0});
    const Vec3 r{-f.z,0,f.x};
    const float hw=dl.halfWidth;
    auto pt=[&](float x,float y,float z){return w.local(Vec3{dl.center.x,0.f,dl.center.z}+r*x+up*y+f*z);};
    // 1. Overhanging chamfered stone cornice lip along the upper drop edge.
    const float lipY=dl.highY;
    w.tiledQuad(pt(-hw,lipY-.09f,.045f),pt(hw,lipY-.09f,.045f),pt(hw,lipY,.045f),pt(-hw,lipY,.045f),trim,.7f);
    w.tiledQuad(pt(-hw,lipY-.14f,.005f),pt(hw,lipY-.14f,.005f),pt(hw,lipY-.09f,.045f),pt(-hw,lipY-.09f,.045f),trim,.7f);
    w.tiledQuad(pt(-hw,lipY,-.06f),pt(hw,lipY,-.06f),pt(hw,lipY,.045f),pt(-hw,lipY,.045f),trim,.7f);
    w.rod(pt(-hw,lipY+.004f,.038f),pt(hw,lipY+.004f,.038f),.010f,brass);
    // 2. Carved stone corbels + vertical cliff buttress pilasters along the sheer drop wall.
    const int corbels=std::max(3,int(std::round(hw*2.f/.65f)));
    for(int i=0;i<=corbels;++i){
        const float x=-hw+2.f*hw*(float(i)/float(corbels));
        const float cw=.055f;
        w.tiledQuad(pt(x-cw,lipY-.28f,.006f),pt(x+cw,lipY-.28f,.006f),pt(x+cw,lipY-.12f,.042f),pt(x-cw,lipY-.12f,.042f),trim,.6f);
        if(i==0 || i==corbels){
            // Full-height flanking stone cliff pilasters rising from lower floor to drop cornice.
            const float px=(i==0)?(-hw+.08f):(hw-.08f);
            w.tiledQuad(pt(px-.08f,dl.lowY,.055f),pt(px+.08f,dl.lowY,.055f),pt(px+.08f,lipY-.09f,.055f),pt(px-.08f,lipY-.09f,.055f),trim,.8f);
        }
    }
    // 3. Flanking low stone parapet cheek stubs (outer 16% on each side only — central 68% drop opening 100% clear!).
    const float stubW=std::min(.36f,hw*.18f);
    for(float side:{-1.f,1.f}){
        const float x0=side<0?-hw:hw-stubW,x1=side<0?-hw+stubW:hw;
        const float stubH=lipY+.68f;
        w.tiledQuad(pt(x0,lipY,.03f),pt(x1,lipY,.03f),pt(x1,stubH,.03f),pt(x0,stubH,.03f),dado,.8f);
        w.tiledQuad(pt(x1,lipY,-.14f),pt(x0,lipY,-.14f),pt(x0,stubH,-.14f),pt(x1,stubH,-.14f),dado,.8f);
        w.tiledQuad(pt(x0,stubH,-.15f),pt(x1,stubH,-.15f),pt(x1,stubH,.04f),pt(x0,stubH,.04f),trim,.7f);
        const float innerX=side<0?x1:x0;
        w.tiledQuad(pt(innerX,lipY,-.14f),pt(innerX,lipY,.03f),pt(innerX,stubH,.03f),pt(innerX,stubH,-.14f),trim,.7f);
        w.rod(pt(innerX,stubH,.03f),pt(innerX,stubH+.18f,.03f),.018f,ironwork);
    }
    // 4. Lower landing plinth base trim along the sheer drop wall foot.
    w.tiledQuad(pt(-hw,dl.lowY,.025f),pt(hw,dl.lowY,.025f),pt(hw,dl.lowY+.14f,.006f),pt(-hw,dl.lowY+.14f,.006f),ironwork,.6f);
}

// Tall dressed-stone gothic mechanical lift shaft: deep sump, vertical forged-iron
// guide rails, overhead oak-and-iron pulley headframe & spoked sheaves, hanging
// counterweight track, and lower/upper landing brass call-lever posts.
inline void drawElevatorShaft(Workshop& w,const dungeon::DungeonRoom& room,float springY,float roofY){
    if(!room.carrier)return;
    const auto& car=*room.carrier;
    constexpr std::array<Paint,8> trims{stone,oak,ironwork,green,pale,brass,slate,gilding};
    const auto trim=trims[room.level];
    const Vec3 fwd=iron::unit({car.outgoing.x,0,car.outgoing.z},{0,0,1});
    const Vec3 right{-fwd.z,0,fwd.x};
    const float r=car.halfWidth;
    const float sumpY=car.lowY-.82f;
    const float headY=car.highY+2.58f;
    auto pt=[&](float x,float y,float z){return w.local(Vec3{car.center.x,0.f,car.center.z}+right*x+up*y+fwd*z);};
    // 1. Axis-aligned recessed stone lift sump matching Carrier::contains() bounds + iron shock buffers.
    const float rWall=r+.006f; // Offset 6mm outside carrier contains() seam so centerline floor rays clear cleanly.
    auto axPt=[&](float dx,float y,float dz){return w.local({car.center.x+dx,y,car.center.z+dz});};
    w.tiledQuad(axPt(-rWall,sumpY,-rWall),axPt(rWall,sumpY,-rWall),axPt(rWall,sumpY,rWall),axPt(-rWall,sumpY,rWall),slate,.8f);
    const bool axialShaft=std::min(std::abs(fwd.x),std::abs(fwd.z))<.01f;
    const float yMinZ=(axialShaft && fwd.z<-.5f)?car.highY:car.lowY;
    const float yMaxZ=(axialShaft && fwd.z>.5f)?car.highY:car.lowY;
    const float yMinX=(axialShaft && fwd.x<-.5f)?car.highY:car.lowY;
    const float yMaxX=(axialShaft && fwd.x>.5f)?car.highY:car.lowY;
    w.tiledQuad(axPt(-rWall,sumpY,-rWall),axPt(rWall,sumpY,-rWall),axPt(rWall,yMinZ,-rWall),axPt(-rWall,yMinZ,-rWall),stone,.8f);
    w.tiledQuad(axPt(rWall,sumpY,rWall),axPt(-rWall,sumpY,rWall),axPt(-rWall,yMaxZ,rWall),axPt(rWall,yMaxZ,rWall),stone,.8f);
    w.tiledQuad(axPt(-rWall,sumpY,rWall),axPt(-rWall,sumpY,-rWall),axPt(-rWall,yMinX,-rWall),axPt(-rWall,yMinX,rWall),stone,.8f);
    w.tiledQuad(axPt(rWall,sumpY,-rWall),axPt(rWall,sumpY,rWall),axPt(rWall,yMaxX,rWall),axPt(rWall,yMaxX,-rWall),stone,.8f);
    for(float sx:{-.55f,.55f})for(float sz:{-.55f,.55f}){
        w.shaft(axPt(sx*r,sumpY,sz*r),axPt(sx*r,car.lowY-.16f,sz*r),.045f,.038f,ironwork,6);
    }
    // 2. Full-height forged-iron vertical guide rails & bolted masonry tie brackets
    //    mounted flush against the corridor shaft side walls (never obstructing narrow shafts).
    const float railWall=std::max(r,room.halfWidth);
    const float railR=std::min(.028f,railWall*.08f);
    for(float sx:{-1.f,1.f}){
        const float gx=sx*(railWall-.018f);
        w.rod(pt(gx,sumpY,0.f),pt(gx,headY+.12f,0.f),railR,ironwork);
        w.rod(pt(gx-sx*.018f,sumpY,0.f),pt(gx-sx*.018f,headY+.12f,0.f),railR*.48f,brass);
        for(float y=car.lowY;y<=headY;y+=.68f){
            w.rod(pt(gx,y,-.08f),pt(gx,y,.08f),railR*.55f,ironwork);
        }
    }
    // 3. Heavy overhead oak-and-iron pulley headframe crossbeams & spoked winding sheaves.
    for(float sz:{-.38f,.38f}){
        w.rod(pt(-railWall-.04f,headY,sz*r),pt(railWall+.04f,headY,sz*r),.062f,oak);
        w.rod(pt(-railWall-.04f,headY-.050f,sz*r),pt(railWall+.04f,headY-.050f,sz*r),.020f,ironwork);
    }
    w.rod(pt(-railWall*.85f,headY+.10f,0.f),pt(railWall*.85f,headY+.10f,0.f),.034f,ironwork);
    for(float sx:{-.62f,0.f,.62f}){
        const Vec3 hub=pt(sx*railWall*.82f,headY+.10f,0.f);
        const float sr=(sx==0.f)?.22f:.15f;
        for(int k=0;k<8;++k){
            const float a0=2.f*iron::pi*k/8.f,a1=2.f*iron::pi*(k+1)/8.f;
            const Vec3 p0=pt(sx*railWall*.82f,headY+.10f+sr*std::cos(a0),sr*std::sin(a0));
            const Vec3 p1=pt(sx*railWall*.82f,headY+.10f+sr*std::cos(a1),sr*std::sin(a1));
            w.rod(p0,p1,.016f,ironwork);
            w.rod(hub,p0,.009f,brass);
        }
    }
    // 4. Cast-iron counterweight stack riding flush along the left shaft wall track.
    if(railWall>=.52f){
        const float cwY=.5f*(car.lowY+car.highY)+.45f;
        const float cwX=-(railWall-.042f);
        w.rod(pt(cwX,sumpY+.15f,.42f*r),pt(cwX,headY,.42f*r),.011f,ironwork);
        w.block(pt(cwX,cwY,.42f*r),{.034f,.34f,.10f},ironwork,.6f);
        w.block(pt(cwX,cwY+.35f,.42f*r),{.038f,.022f,.11f},brass,.6f);
    }
    // 5. Lower & upper landing threshold brass plates + wall-mounted pull-chain call sconces.
    for(bool upper:{false,true}){
        const float ly=upper?car.highY:car.lowY;
        const float edgeZ=upper?r:-r;
        w.rod(pt(-r,ly+.005f,edgeZ),pt(r,ly+.005f,edgeZ),.016f,brass);
        if(railWall>=.52f){
            const float postZ=upper?(r+.22f):-(r+.22f);
            const Vec3 mount=pt(railWall-.024f,ly,postZ);
            w.rod(mount+up*.75f,mount+up*1.32f,.016f,ironwork);
            w.block(mount+up*1.12f,{.022f,.065f,.042f},brass,.5f);
            w.rod(mount+up*.82f,mount+up*1.10f,.008f,brass);
        }
    }
    (void)springY;(void)roofY;(void)trim;
}

// Dressed stone coping & wrought-iron lip trim at the upper landing brink of tall ladders.
inline void drawLadderLandingLip(Workshop& w,const dungeon::DungeonRoom& room){
    const auto& o=room.obstacle;
    if(o.kind!=dungeon::BodyMove::Ladder || o.rise<1.5f)return;
    const Vec3 f=iron::unit({o.forward.x,0,o.forward.z},{0,0,1});
    const Vec3 r{-f.z,0,f.x};
    const float hw=o.halfWidth;
    auto pt=[&](float x,float y,float z){return w.local(Vec3{o.center.x,0.f,o.center.z}+r*x+up*y+f*z);};
    w.rod(pt(-hw,o.rise+.004f,.005f),pt(hw,o.rise+.004f,.005f),.014f,brass);
    w.tiledQuad(pt(-hw,o.rise-.075f,-.018f),pt(hw,o.rise-.075f,-.018f),pt(hw,o.rise,-.018f),pt(-hw,o.rise,-.018f),stone,.7f);
}

// Subtle atmospheric electrical charge suspended in the air volume of gravity-
// shifted rooms (Escher flights & non-Street aspects): delicate crackling pale-
// blue/teal micro-arcs and faint ionized spark motes floating strictly inside
// the walkable air volume (zero wall chevron strips or painted floor inlays).
inline void drawGravityMarkings(Workshop& w,const dungeon::DungeonRoom& room,float springY,float){
    const bool shifted=room.escherFlight || room.aspect!=dungeon::GalleryAspect::Street;
    if(!shifted || room.outdoors)return;
    const Vec3 arcCore{.62f,.92f,1.0f};
    const Vec3 arcCyan{.24f,.82f,.94f};
    const Vec3 arcPale{.44f,.76f,.98f};
    const bool inverted=(room.aspect==dungeon::GalleryAspect::Inverted);
    auto hashf=[](uint32_t s){
        s^=s>>16;s*=0x7feb352du;s^=s>>15;s*=0x846ca68bu;s^=s>>16;
        return float(s&0xffffu)/65535.f;
    };
    auto clearOfWalls=[&](Vec3 pW,float minDist){
        if(!room.walkable(pW))return false;
        for(const auto& e:room.edges){
            const float dx=e.b.x-e.a.x,dz=e.b.z-e.a.z,len2=dx*dx+dz*dz;
            const float t=len2>1e-8f?std::clamp(((pW.x-e.a.x)*dx+(pW.z-e.a.z)*dz)/len2,0.f,1.f):0.f;
            const float dist=std::hypot(pW.x-(e.a.x+dx*t),pW.z-(e.a.z+dz*t));
            if(dist<minDist)return false;
        }
        return true;
    };
    const float ceilClear=springY-.22f;
    uint32_t idxSeed=uint32_t(room.index*2654435761u)^0x454c4543u;
    for(size_t i=1;i<room.path.size();++i){
        const Vec3 aW=room.path[i-1],bW=room.path[i];
        Vec3 delta=bW-aW;delta.y=0;
        const float len=length(delta);
        if(len<.22f)continue;
        const Vec3 fwdW=delta*(1.f/len);
        const Vec3 latW{-fwdW.z,0,fwdW.x};
        const float maxLat=std::max(.12f,room.halfWidth-.22f);
        const int clusters=std::max(2,int(std::ceil(len/.75f)));
        for(int c=0;c<clusters;++c){
            const uint32_t s=idxSeed+uint32_t(i*97+c*29);
            const float t=(float(c)+.25f+.50f*hashf(s+1u))/float(clusters);
            const float latOff=(hashf(s+2u)*2.f-1.f)*maxLat;
            const Vec3 baseW=aW+delta*t+latW*latOff;
            if(!clearOfWalls(baseW,.18f))continue;
            const float floorY=room.height(baseW.x,baseW.z);
            const float ySpan=std::max(.50f,std::min(1.65f,ceilClear-floorY-.42f));
            const float yBase=floorY+.42f+hashf(s+3u)*ySpan;
            const Vec3 p0=w.local({baseW.x,yBase,baseW.z});
            const Vec3 fwdL=iron::unit(w.local(baseW+fwdW)-w.local(baseW));
            const Vec3 latL=iron::unit(w.local(baseW+latW)-w.local(baseW));
            const float phaseU=hashf(s+4u);
            // Delicate 3-to-4-segment crackling micro-arc floating in mid-air.
            const float vSign=inverted?-1.f:1.f;
            Vec3 cur=p0;
            w.electricMote(cur,.008f,arcCore,phaseU);
            const int segs=3+int(s&1u);
            for(int k=0;k<segs;++k){
                const float df=(hashf(s+10u+k*4u)*2.f-1.f)*.070f;
                const float dl=(hashf(s+11u+k*4u)*2.f-1.f)*.070f;
                const float dy=vSign*(.040f+hashf(s+12u+k*4u)*.065f);
                const Vec3 cand=cur+fwdL*df+latL*dl+up*dy;
                const Vec3 candW=w.world(cand);
                if(!clearOfWalls(candW,.16f) || candW.y<floorY+.30f || candW.y>ceilClear)break;
                w.electricSpark(cur,cand,.0032f,(k==1)?arcCore:arcCyan,phaseU);
                // Occasional delicate side fork filament.
                if(k==1 && (s%3u)==0u){
                    const Vec3 fork=cand+latL*((hashf(s+30u)>.5f?1.f:-1.f)*.065f)+up*(vSign*.045f);
                    const Vec3 forkW=w.world(fork);
                    if(clearOfWalls(forkW,.16f) && forkW.y>=floorY+.30f && forkW.y<=ceilClear)
                        w.electricSpark(cand,fork,.0024f,arcPale,std::fmod(phaseU+.23f,1.f));
                }
                cur=cand;
            }
            // Companion faint drifting ionized motes around the micro-arc.
            for(int m=0;m<2;++m){
                const float mf=(hashf(s+40u+m*5u)*2.f-1.f)*.24f;
                const float ml=(hashf(s+41u+m*5u)*2.f-1.f)*.22f;
                const float my=(hashf(s+42u+m*5u)*2.f-1.f)*.32f;
                const Vec3 mote=p0+fwdL*mf+latL*ml+up*my;
                const Vec3 moteW=w.world(mote);
                if(clearOfWalls(moteW,.16f) && moteW.y>=floorY+.32f && moteW.y<=ceilClear)
                    w.electricMote(mote,.0065f,(m==0)?arcCyan:arcPale,hashf(s+43u+m*5u));
            }
        }
    }
}

// Grand vaulted gothic Boss Arena interior dressings supporting 3 live-rearrangeable
// Souls/Monster-Hunter combat stages and smooth rising/sinking transitions:
// - Stage 0 (Opening Cathedral Nave): 4 carved gothic columns, solemn twilight chandelier, intact brass ring.
// - Stage 1 (Shifted Monolith / Escalation): twin elongated central monoliths + diagonal obelisks,
//   warm ember-amber braziers, fractured Stage 0 rubble sockets, cracked glowing amber floor sigil ring.
// - Stage 2 (Shattered Climax Pit): 4 iron-shackled perimeter buttress plinths with intense crimson-gold
//   climax braziers, collapsed inner rubble drums, glowing fractured crimson-gold central ossuary ring,
//   and energized double-tiered overhead chandelier.
inline void drawBossArenaArchitecture(Workshop& w,const dungeon::DungeonRoom& room,float springY,float roofY){
    if(!room.bossArena)return;
    constexpr std::array<Paint,8> trims{stone,oak,ironwork,green,pale,brass,slate,gilding};
    const auto trim=trims[room.level];
    const auto dado=deck[room.level];
    const int stage=std::clamp(room.bossArenaStage,0,2);
    const float trans=std::clamp(room.bossArenaTransition,0.f,1.f);
    const float riseEase=trans*trans*(3.f-2.f*trans);
    const bool transitioning=(trans<.999f);
    const float eruptPulse=transitioning?std::sin(pi*trans):0.f;
    const float baseY=room.bossSpawnPoint.y;
    const Vec3 bossL=w.local({room.bossSpawnPoint.x,baseY,room.bossSpawnPoint.z});
    const Vec3 keystoneL=w.local({room.bossSpawnPoint.x,roofY-.06f,room.bossSpawnPoint.z});
    const float fullColTop=springY-baseY;
    const Paint amberGlow{Gilt,{1.0f,.60f,.18f},true};
    const Paint crimsonGlow{Linen,{1.0f,.24f,.12f},true};
    const Paint goldGlow{Gilt,{1.0f,.80f,.28f},true};
    const Paint stageRunePaint=(stage>=2)?crimsonGlow:(stage==1)?amberGlow:brass;
    const Paint stageFlamePaint=(stage>=2)?crimsonGlow
        :(stage==1)?amberGlow
        :(room.level==3?fern:room.level==5||room.level==7?Paint{Lancet,{.82f,.72f,1.0f},true}:Paint{Gilt,{1.f,.74f,.30f},true});
    const Vec3 stageHaloCol=(stage>=2)?Vec3{1.0f,.36f,.14f}
        :(stage==1)?Vec3{1.0f,.58f,.20f}
        :(room.level==3?Vec3{.42f,.94f,.80f}:(room.level==5||room.level==7)?Vec3{.78f,.72f,1.0f}:Vec3{1.0f,.82f,.46f});

    auto localHalfExtents=[&](const dungeon::BossObstaclePillar& col,Vec3 cL){
        const Vec3 wxL=w.local({col.center.x+1.f,baseY,col.center.z})-cL;
        const bool swapped=std::abs(wxL.z)>std::abs(wxL.x);
        return std::pair<float,float>{swapped?col.halfDepth:col.halfWidth,swapped?col.halfWidth:col.halfDepth};
    };

    // Helper: emit erupting seismic rubble chunks & radial dust/ember pulse around a shifting pillar base.
    auto drawEruptionBurst=[&](Vec3 cL,float rx,float rz,int seedSalt,bool rising){
        if(!transitioning || eruptPulse<.04f)return;
        const float maxR=std::max(rx,rz);
        const Paint shardGlow=(stage>=2)?crimsonGlow:amberGlow;
        for(int k=0;k<6;++k){
            const float ang=2.f*pi*(float(k)+.25f*float(seedSalt%4))/6.f;
            const float dirSign=rising?1.f:-1.f;
            const float rad=maxR+.10f+.20f*(rising?trans:(1.f-trans));
            const float yOff=.14f+eruptPulse*(.65f+.28f*float((k+seedSalt)%3));
            const Vec3 p=cL+Vec3{std::cos(ang)*rad,yOff,std::sin(ang)*rad};
            const float sz=.055f+.022f*float(k%3);
            w.block(p,{sz,sz*.82f,sz*.92f},(k%2==0)?dado:trim,.7f);
            if(k%2==0){
                const Vec3 s0=cL+Vec3{std::cos(ang)*(maxR+.06f),.06f,std::sin(ang)*(maxR+.06f)};
                const Vec3 s1=s0+Vec3{std::cos(ang)*.12f*dirSign,.22f+eruptPulse*.95f,std::sin(ang)*.12f*dirSign};
                w.shaft(s0,s1,.028f,.004f,shardGlow,4);
            }
        }
        w.hoop(cL+up*.018f,across,depth,maxR+.16f,.045f,shardGlow,12);
        if(eruptPulse>.22f){
            w.volumetricHalo(cL+up*(.45f+eruptPulse*.55f),.48f,stageHaloCol*(.68f+.26f*eruptPulse));
        }
    };

    // 1. Dress each active Boss Arena obstacle pier (respecting non-square monolith dimensions,
    //    stage-specific silhouette, mounted braziers, and rising animation during stage shifts).
    for(size_t ci=0;ci<room.bossObstacles.size();++ci){
        const auto& col=room.bossObstacles[ci];
        const Vec3 cL=w.local({col.center.x,baseY,col.center.z});
        const auto [rx,rz]=localHalfExtents(col,cL);
        const float colTop=transitioning?(.86f+std::max(0.f,fullColTop-.86f)*riseEase):fullColTop;
        const bool isElongated=std::abs(rx-rz)>.06f;

        if(stage<=0){
            // Stage 0: Classic cathedral nave gothic column.
            w.block(cL+up*.09f,{rx+.052f,.09f,rz+.052f},dado,.8f);
            w.block(cL+up*.21f,{rx+.032f,.032f,rz+.032f},trim,.8f);
            w.block(cL+up*.255f,{rx+.016f,.014f,rz+.016f},ironwork,.6f);
            if(!transitioning){
                const float capBot=std::max(.8f,colTop-.34f);
                w.block(cL+up*(capBot+.04f),{rx+.024f,.04f,rz+.024f},brass,.6f);
                w.block(cL+up*(capBot+.14f),{rx+.058f,.06f,rz+.058f},trim,.8f);
                w.block(cL+up*(capBot+.26f),{rx+.092f,.068f,rz+.092f},trim,.8f);
                for(float sx:{-1.f,1.f})for(float sz:{-1.f,1.f}){
                    const Vec3 corner=cL+Vec3{sx*(rx+.008f),0.f,sz*(rz+.008f)};
                    w.shaft(corner+up*.24f,corner+up*(capBot+.04f),.048f,.042f,trim,6);
                }
            }
        }else if(stage==1){
            // Stage 1: Shifted Monolith / Diagonal Obelisk with glowing ember-amber rune collars & warm braziers!
            w.block(cL+up*.11f,{rx+.062f,.11f,rz+.062f},ironwork,.8f);
            w.block(cL+up*.26f,{rx+.040f,.042f,rz+.040f},dado,.8f);
            w.block(cL+up*.315f,{rx+.022f,.018f,rz+.022f},amberGlow,.6f);
            if(colTop>1.45f){
                const float bandY=std::min(1.78f,colTop-.32f);
                w.block(cL+up*bandY,{rx+.026f,.034f,rz+.026f},ironwork,.6f);
                w.block(cL+up*(bandY+.042f),{rx+.018f,.014f,rz+.018f},amberGlow,.5f);
            }
            // Heavy chamfered corner iron-stone ribs; elongated twin monoliths carry vertical amber rune channels.
            const float shaftHi=std::max(.45f,colTop-(transitioning?.08f:.36f));
            for(float sx:{-1.f,1.f})for(float sz:{-1.f,1.f}){
                const Vec3 corner=cL+Vec3{sx*(rx+.014f),0.f,sz*(rz+.014f)};
                w.shaft(corner+up*.26f,corner+up*shaftHi,isElongated?.058f:.048f,.040f,isElongated?ironwork:trim,6);
            }
            if(isElongated && shaftHi>1.1f){
                const float faceOff=(rx>rz)?(rz+.012f):(rx+.012f);
                for(float s:{-1.f,1.f}){
                    const Vec3 r0=cL+(rx>rz?Vec3{0.f,.36f,s*faceOff}:Vec3{s*faceOff,.36f,0.f});
                    const Vec3 r1=cL+(rx>rz?Vec3{0.f,shaftHi-.12f,s*faceOff}:Vec3{s*faceOff,shaftHi-.12f,0.f});
                    w.rod(r0,r1,.016f,amberGlow);
                }
            }
            if(!transitioning){
                const float capBot=std::max(.9f,colTop-.36f);
                w.block(cL+up*(capBot+.05f),{rx+.036f,.048f,rz+.036f},ironwork,.6f);
                w.block(cL+up*(capBot+.16f),{rx+.072f,.064f,rz+.072f},trim,.8f);
                w.block(cL+up*(capBot+.28f),{rx+.098f,.068f,rz+.098f},brass,.8f);
            }
        }else{
            // Stage 2: Shattered Climax Pit perimeter buttress plinths — iron-shackled haunches,
            // molten crimson-gold rune rings, and dramatic chains rising toward the vault!
            w.block(cL+up*.14f,{rx+.078f,.14f,rz+.078f},dado,.8f);
            w.block(cL+up*.34f,{rx+.058f,.065f,rz+.058f},ironwork,.8f);
            w.block(cL+up*.42f,{rx+.030f,.022f,rz+.030f},crimsonGlow,.6f);
            if(colTop>1.35f){
                // Stepped fractured buttress shoulder collar.
                const float haunchY=std::min(1.42f,colTop-.24f);
                w.block(cL+up*haunchY,{rx+.048f,.055f,rz+.048f},trim,.8f);
                w.block(cL+up*(haunchY+.068f),{rx+.034f,.022f,rz+.034f},goldGlow,.6f);
            }
            const float shaftHi=std::max(.48f,colTop-(transitioning?.08f:.32f));
            for(float sx:{-1.f,1.f})for(float sz:{-1.f,1.f}){
                const Vec3 corner=cL+Vec3{sx*(rx+.022f),0.f,sz*(rz+.022f)};
                w.shaft(corner+up*.30f,corner+up*std::min(shaftHi,1.65f),.064f,.044f,ironwork,6);
                if(!transitioning && shaftHi>1.8f){
                    w.shaft(corner+up*1.65f,corner+up*shaftHi,.040f,.032f,trim,6);
                }
            }
            if(!transitioning){
                const float capBot=std::max(.9f,colTop-.30f);
                w.block(cL+up*(capBot+.06f),{rx+.055f,.055f,rz+.055f},ironwork,.7f);
                w.block(cL+up*(capBot+.18f),{rx+.088f,.065f,rz+.088f},brass,.8f);
            }
        }

        // Seal the top of a rising column during stage transition and emit erupting rubble/embers.
        if(transitioning){
            w.block(cL+up*(colTop-.04f),{rx+.038f,.052f,rz+.038f},trim,.8f);
            w.block(cL+up*(colTop+.02f),{rx+.018f,.020f,rz+.018f},stageRunePaint,.6f);
            drawEruptionBurst(cL,rx,rz,int(ci)+stage*7,true);
        }

        // Mounted Stage 1 warm ember-amber braziers & Stage 2 intense crimson-gold climax braziers
        // facing inward toward the arena center (always clear of path & bossSpawnPoint).
        if(stage>=1 && colTop>=2.10f){
            const Vec3 toCenter=iron::unit(Vec3{bossL.x-cL.x,0.f,bossL.z-cL.z},{0.f,0.f,1.f});
            const float faceDist=(std::abs(toCenter.x)>=std::abs(toCenter.z)?rx:rz);
            const float bY=(stage>=2)?2.16f:2.06f;
            const Vec3 mount=cL+toCenter*(faceDist+.01f)+up*bY;
            const Vec3 cup=mount+toCenter*.17f+up*.08f;
            w.rod(mount,cup,.022f,ironwork);
            w.rod(mount-up*.22f,cup,.016f,ironwork);
            w.shaft(cup-up*.04f,cup+up*.075f,.068f,.115f,ironwork,6);
            w.shaft(cup+up*.06f,cup+up*.090f,.122f,.122f,brass,6);
            w.shaft(cup+up*.09f,cup+up*(stage>=2?.30f:.24f),stage>=2?.092f:.078f,0.f,stageFlamePaint,6);
            if(stage>=2){
                w.shaft(cup+up*.09f,cup+up*.20f,.052f,0.f,goldGlow,5);
            }
            const float haloR=(stage>=2)?.54f:.50f;
            w.volumetricHalo(cup+up*.18f,haloR,stageHaloCol*.92f);
            w.fixture(FixtureKind::Ember,cup+up*.14f,toCenter);
        }

        // Soaring pointed gothic diagonal vault rib from column capital to central ceiling keystone.
        if(!transitioning){
            const Vec3 springPt=w.local({col.center.x,springY-.04f,col.center.z});
            const Vec3 midRib=(springPt+keystoneL)*.5f+up*.26f;
            w.rod(springPt,midRib,.068f,trim);
            w.rod(midRib,keystoneL,.062f,trim);
            w.rod(springPt-up*.04f,midRib-up*.04f,.022f,stage>=2?brass:ironwork);
            w.rod(midRib-up*.04f,keystoneL-up*.04f,.022f,stage>=2?brass:ironwork);
            if(stage>=2){
                // Dramatic forged-iron shackle chain swooping from shattered perimeter plinth up into vault rib.
                const Vec3 anchor=cL+up*1.58f;
                const Vec3 chainMid=(anchor+midRib)*.5f-up*.32f;
                w.rod(anchor,chainMid,.018f,ironwork);
                w.rod(chainMid,midRib,.018f,ironwork);
            }
        }
    }

    // 1b. During a live stage transition (0 <= t < 1), render outgoing prior-stage columns
    //     sinking and shattering smoothly into the arena floor with erupting dust/rubble!
    if(transitioning && !room.bossPrevObstacles.empty()){
        const float sinkFrac=1.f-riseEase;
        if(sinkFrac>.03f){
            for(size_t pi=0;pi<room.bossPrevObstacles.size();++pi){
                const auto& old=room.bossPrevObstacles[pi];
                const Vec3 cL=w.local({old.center.x,baseY,old.center.z});
                const auto [rx,rz]=localHalfExtents(old,cL);
                const float sinkH=.16f+std::max(0.f,fullColTop-.16f)*sinkFrac;
                w.block(cL+up*(sinkH*.5f),{rx,sinkH*.5f,rz},dado,.8f);
                w.block(cL+up*.10f,{rx+.045f,.10f,rz+.045f},ironwork,.7f);
                w.block(cL+up*(sinkH-.04f),{rx+.030f,.045f,rz+.030f},trim,.8f);
                drawEruptionBurst(cL,rx,rz,int(pi)+19,false);
            }
        }
    }

    // 1c. Collapsed low fractured rubble plinths where previous-stage columns shattered (Stages 1 & 2).
    for(size_t ri=0;ri<room.bossRubblePlinths.size();++ri){
        const auto& rb=room.bossRubblePlinths[ri];
        const Vec3 cL=w.local({rb.center.x,baseY,rb.center.z});
        const auto [rx,rz]=localHalfExtents(rb,cL);
        const float maxR=std::max(rx,rz);
        w.block(cL+up*.045f,{rx*.90f,.045f,rz*.90f},dado,.8f);
        w.block(cL+up*.105f,{rx*.62f,.032f,rz*.62f},trim,.8f);
        w.hoop(cL+up*.012f,across,depth,maxR*1.04f,.030f,stageRunePaint,12);
        for(int k=0;k<4;++k){
            const float ang=.45f+pi*.5f*float(k)+.25f*float(ri%3);
            const Vec3 chunk=cL+Vec3{std::cos(ang)*(maxR*.76f),.055f+.020f*float(k%2),std::sin(ang)*(maxR*.76f)};
            w.block(chunk,{.11f,.055f,.09f},(k&1)?trim:dado,.7f);
        }
    }

    // 2. Transverse gothic ceiling ribs pairing adjacent columns cleanly overhead.
    if(!transitioning && room.bossObstacles.size()>=2){
        for(size_t i=0;i<room.bossObstacles.size();++i){
            const auto& a=room.bossObstacles[i];
            const auto& b=room.bossObstacles[(i+1)%room.bossObstacles.size()];
            const Vec3 pA=w.local({a.center.x,springY-.04f,a.center.z});
            const Vec3 pB=w.local({b.center.x,springY-.04f,b.center.z});
            const Vec3 mid=(pA+pB)*.5f+up*(roofY-springY-.10f);
            w.rod(pA,mid,.060f,trim);
            w.rod(mid,pB,.060f,trim);
        }
    }
    // 3. Central carved ceiling keystone boss + suspended wrought-iron cathedral
    //    brazier chandelier hung high at y = 3.75 m (clear above 3.40 m bosses!),
    //    evolving across Stage 0 (twilight) -> Stage 1 (ember-amber) -> Stage 2 (energized climax)!
    w.shaft(keystoneL-up*.14f,keystoneL+up*.06f,.26f,.34f,trim,8);
    w.shaft(keystoneL-up*.18f,keystoneL-up*.12f,.18f,.24f,stage>=2?goldGlow:brass,8);
    const float wheelY=std::max(3.68f,springY-.52f);
    const Vec3 wheelCenter=w.local({room.bossSpawnPoint.x,wheelY,room.bossSpawnPoint.z});
    w.rod(keystoneL-up*.14f,wheelCenter,.026f,ironwork);
    const float wheelR=(stage>=2)?1.02f:.92f;
    w.hoop(wheelCenter,across,depth,wheelR,.065f,ironwork,16);
    w.hoop(wheelCenter+up*.035f,across,depth,wheelR-.02f,.022f,stage>=2?goldGlow:brass,16);
    if(stage>=2){
        // Energized outer crimson-gold crown ring + elevated inner ember ring.
        w.hoop(wheelCenter+up*.06f,across,depth,wheelR*1.16f,.032f,crimsonGlow,16);
        w.hoop(wheelCenter-up*.05f,across,depth,wheelR*.56f,.028f,goldGlow,12);
    }
    for(int k=0;k<8;++k){
        const float ang=2.f*pi*float(k)/8.f;
        const Vec3 rim=wheelCenter+Vec3{std::cos(ang)*wheelR,0.f,std::sin(ang)*wheelR};
        w.rod(wheelCenter+up*.48f,rim,.014f,stage>=2?brass:ironwork);
        w.shaft(rim,rim+up*.055f,.062f,.048f,brass,6);
        w.shaft(rim+up*.055f,rim+up*.19f,.026f,.022f,pale,5);
        w.shaft(rim+up*.19f,rim+up*(stage>=2?.34f:.26f),stage>=2?.036f:.022f,0.f,stageFlamePaint,5);
    }
    const auto lightKind=(stage>=1 || room.level==2 || room.level==7)?FixtureKind::Ember:room.level==3?FixtureKind::Gas:FixtureKind::Sconce;
    w.fixture(lightKind,wheelCenter-up*.06f,{0,-1,0});
    // Soft 360-degree omnidirectional radial glow halo enveloping the chandelier candle ring (zero downward cone).
    const Vec3 chandExt=(stage>=2)?Vec3{wheelR*1.48f,1.06f,wheelR*1.48f}:Vec3{wheelR*1.45f,.96f,wheelR*1.45f};
    w.volumetricHalo(wheelCenter+up*.16f,chandExt,stageHaloCol*.94f);

    // 4. Evolving ceremonial inlaid floor battle ring around the boss center:
    //    - Stage 0: Intact inlaid brass battle ring (r = 1.95 m).
    //    - Stage 1: Cracked glowing ember-amber sigil ring (r = 2.18 m) + inner cracked ring (1.38 m) + 6 radial fissures.
    //    - Stage 2: Fractured glowing crimson-gold central ossuary double-ring (2.38 m & 1.56 m) + 8 molten fracture veins!
    auto drawFloorRing=[&](float radius,int segs,float thickness,const Paint& paint,int skipMod,int skipRem){
        for(int k=0;k<segs;++k){
            if(skipMod>0 && (k%skipMod)==skipRem)continue;
            const float a0=2.f*pi*float(k)/float(segs),a1=2.f*pi*float(k+1)/float(segs);
            const Vec3 p0=w.local({room.bossSpawnPoint.x+std::cos(a0)*radius,baseY+.007f,room.bossSpawnPoint.z+std::sin(a0)*radius});
            const Vec3 p1=w.local({room.bossSpawnPoint.x+std::cos(a1)*radius,baseY+.007f,room.bossSpawnPoint.z+std::sin(a1)*radius});
            if(room.walkable(w.world(p0)) && room.walkable(w.world(p1))){
                w.rod(p0,p1,thickness,paint);
            }
        }
    };
    if(stage<=0){
        drawFloorRing(1.95f,16,.014f,brass,0,-1);
    }else if(stage==1){
        drawFloorRing(2.18f,18,.020f,amberGlow,3,2);
        drawFloorRing(1.95f,16,.014f,brass,4,1);
        drawFloorRing(1.38f,12,.016f,amberGlow,0,-1);
        for(int k=0;k<6;++k){
            const float ang=2.f*pi*float(k)/6.f+.22f;
            const Vec3 p0=w.local({room.bossSpawnPoint.x+std::cos(ang)*.95f,baseY+.008f,room.bossSpawnPoint.z+std::sin(ang)*.95f});
            const Vec3 p1=w.local({room.bossSpawnPoint.x+std::cos(ang)*2.55f,baseY+.008f,room.bossSpawnPoint.z+std::sin(ang)*2.55f});
            if(room.walkable(w.world(p0)) && room.walkable(w.world(p1)))w.rod(p0,p1,.015f,amberGlow);
        }
    }else{
        drawFloorRing(2.38f,20,.024f,crimsonGlow,5,4);
        drawFloorRing(2.26f,20,.016f,goldGlow,5,1);
        drawFloorRing(1.56f,16,.020f,crimsonGlow,0,-1);
        drawFloorRing(1.46f,16,.013f,goldGlow,0,-1);
        for(int k=0;k<8;++k){
            const float ang=2.f*pi*float(k)/8.f+.18f;
            const Vec3 p0=w.local({room.bossSpawnPoint.x+std::cos(ang)*.78f,baseY+.009f,room.bossSpawnPoint.z+std::sin(ang)*.78f});
            const Vec3 p1=w.local({room.bossSpawnPoint.x+std::cos(ang)*2.95f,baseY+.009f,room.bossSpawnPoint.z+std::sin(ang)*2.95f});
            if(room.walkable(w.world(p0)) && room.walkable(w.world(p1))){
                w.rod(p0,p1,.018f,(k&1)?goldGlow:crimsonGlow);
            }
        }
    }
    if(transitioning && eruptPulse>.15f){
        // Expanding seismic shockwave ring across the arena floor during transition!
        const float waveR=1.25f+2.35f*trans;
        drawFloorRing(waveR,20,.026f,stageRunePaint,0,-1);
    }
}

// Heavy wrought-iron ossuary Next-Floor Descent Gate with crimson-brass seal emblem:
// emitted AFTER openConnections() so the barred portcullis stays physically & visually
// intact while room.bossGateSealed == true, and retracts cleanly overhead once unlocked!
inline void drawBossDescentGate(Workshop& w,const dungeon::DungeonRoom& room,int viewedFrom){
    if(!room.bossArena)return;
    const auto& gate=room.exit;
    if(viewedFrom>=0 && gate.destination==viewedFrom)return;
    const Vec3 o=w.local(gate.center);
    const Vec3 out=iron::unit(w.local(gate.center+gate.forward)-o);
    const Vec3 x=iron::unit(Vec3{-out.z,0,out.x});
    const float hw=gate.halfWidth;
    const float zFace=-.055f; // Room-side offset strictly inside the Boss Arena
    auto pt=[&](float u,float y,float z){return o+x*u+up*y+out*z;};
    // Twin forged-iron wall braziers flanking the descent archway (crimson while sealed, teal-gold once unlocked).
    const Paint brazierFlame=room.bossGateSealed
        ?Paint{Linen,{.98f,.18f,.12f},true}
        :Paint{Copper,{.42f,.94f,.82f},true};
    for(float s:{-1.f,1.f}){
        const float bx=s*(hw+.34f);
        const Vec3 mount=pt(bx,1.52f,-.02f);
        const Vec3 cup=pt(bx,1.62f,-.16f);
        w.rod(mount,cup,.024f,ironwork);
        w.rod(pt(bx,1.34f,-.02f),cup,.018f,ironwork);
        w.shaft(cup-up*.04f,cup+up*.08f,.068f,.115f,ironwork,6);
        w.shaft(cup+up*.06f,cup+up*.09f,.120f,.120f,brass,6);
        w.shaft(cup+up*.09f,cup+up*.26f,.082f,0.f,brazierFlame,6);
        const Vec3 bCol=room.bossGateSealed?Vec3{1.0f,.30f,.16f}:Vec3{.38f,.96f,.84f};
        w.volumetricHalo(cup+up*.18f,.52f,bCol*.88f);
    }
    w.fixture(room.bossGateSealed?FixtureKind::Ember:FixtureKind::Sconce,
              pt(0.f,1.88f,-.24f),out*-1.f-up*.25f);

    if(!room.bossGateSealed){
        // UNLOCKED RETURN PORTAL BACK TO THE CITY:
        // Retracted wrought-iron portcullis teeth overhead, open brass jamb clasps,
        // inlaid luminous teal-gold threshold floor sigil, swirling arch portal backdrop,
        // and dramatic shimmering vertical volumetric light column (materialTag 15.0)!
        const int bars=std::max(5,int(std::round(2.f*hw/.16f)));
        for(int k=0;k<=bars;++k){
            const float u=-hw+.06f+(2.f*hw-.12f)*float(k)/float(bars);
            const float normU=std::clamp(u/std::max(.1f,hw),-1.f,1.f);
            const float archY=Workshop::archPoint({0,0,0},{1,0,0},2.f*hw,2.05f,.25f,normU).y;
            const float tipY=std::max(2.05f,archY-.12f);
            w.shaft(pt(u,tipY,zFace),pt(u,archY,zFace),.004f,.022f,ironwork,4);
        }
        w.rod(pt(-hw+.04f,2.09f,zFace),pt(hw-.04f,2.09f,zFace),.020f,ironwork);
        for(float s:{-1.f,1.f}){
            w.block(pt(s*(hw+.055f),1.28f,zFace),{.028f,.075f,.032f},brass,.5f);
        }
        // Luminous inlaid brass & teal-gold Return Portal floor sigil right in front of the open arch.
        const Paint portalTeal{Lozenge,{.38f,.96f,.86f},true};
        const Paint portalGold{Gilt,{1.0f,.84f,.42f},true};
        const Vec3 sigilC=pt(0.f,.010f,-.18f);
        const float sigilR=std::clamp(hw*.72f,.36f,.72f);
        w.hoop(sigilC,x,out,sigilR,.048f,portalGold,16);
        w.hoop(sigilC+up*.003f,x,out,sigilR*.72f,.036f,portalTeal,16);
        w.hoop(sigilC+up*.005f,x,out,sigilR*.34f,.030f,portalGold,12);
        // Glowing Return Portal veil recessed cleanly behind the arch jambs (z = +0.20 m).
        const float pZ=.20f;
        const float pW=std::max(.26f,hw-.06f);
        w.quad(pt(-pW,.04f,pZ),pt(pW,.04f,pZ),pt(pW,2.02f,pZ),pt(-pW,2.02f,pZ),portalTeal);
        w.hoop(pt(0.f,1.22f,pZ-.015f),x,up,std::min(.52f,pW*.72f),.055f,portalGold,16);
        // Dramatic shimmering vertical volumetric light column rising from the Return Portal!
        w.volumetricPortalColumn(pt(0.f,.02f,-.04f),out,hw*.84f,2.34f,{.36f,.96f,.86f},{1.0f,.86f,.48f});
        return;
    }

    // SEALED STATE: Heavy wrought-iron ossuary gate bars + locking chains + crimson-brass seal emblem!
    const int bars=std::max(7,int(std::round(2.f*hw/.15f)));
    for(int k=0;k<=bars;++k){
        const float u=-hw+.05f+(2.f*hw-.10f)*float(k)/float(bars);
        const float normU=std::clamp(u/std::max(.1f,hw),-1.f,1.f);
        const float archY=Workshop::archPoint({0,0,0},{1,0,0},2.f*hw,2.05f,.25f,normU).y;
        w.shaft(pt(u,.012f,zFace),pt(u,archY,zFace),.022f,.022f,ironwork,6);
        // Forged iron spear-finials near lower rail & arch collar.
        w.shaft(pt(u,.76f,zFace),pt(u,.86f,zFace),.028f,.004f,brass,4);
    }
    // Two heavy horizontal forged-iron crossbars with brass rivet plates.
    for(float yBar:{.32f,.76f,1.58f,1.98f}){
        w.rod(pt(-hw-.03f,yBar,zFace),pt(hw+.03f,yBar,zFace),.030f,ironwork);
        w.rod(pt(-hw-.02f,yBar,zFace-.024f),pt(hw+.02f,yBar,zFace-.024f),.010f,brass);
    }
    // Diagonal wrought-iron locking chains anchored from both stone jambs into the central seal.
    const Vec3 sealC=pt(0.f,1.26f,zFace-.032f);
    for(float s:{-1.f,1.f}){
        w.rod(pt(s*(hw-.02f),.42f,zFace-.018f),sealC,.018f,ironwork);
        w.rod(pt(s*(hw-.02f),1.92f,zFace-.018f),sealC,.018f,ironwork);
        w.block(pt(s*(hw+.045f),1.26f,zFace-.010f),{.034f,.095f,.038f},brass,.5f);
    }
    // Central Crimson-Brass Seal Emblem (unmistakable locked boss-seal silhouette at eye level).
    const Paint crimsonSeal{Linen,{.96f,.14f,.11f},true};
    const Paint darkPlate{Iron,{.10f,.11f,.13f}};
    // Solid octagonal forged-iron backing disc + gleaming brass outer ring.
    w.shaft(sealC+out*.018f,sealC-out*.018f,.25f,.25f,brass,8);
    w.shaft(sealC-out*.014f,sealC-out*.032f,.205f,.205f,darkPlate,8);
    // Luminous crimson-oxblood seal core + brass cross-key lock + center diamond.
    w.shaft(sealC-out*.028f,sealC-out*.042f,.155f,.155f,crimsonSeal,8);
    w.rod(sealC-x*.18f-out*.046f,sealC+x*.18f-out*.046f,.022f,brass);
    w.rod(sealC-up*.18f-out*.046f,sealC+up*.18f-out*.046f,.022f,brass);
    w.shaft(sealC-out*.042f,sealC-out*.060f,.068f,.010f,crimsonSeal,4);
}

} // namespace masonry

// The paired oak leaves retract into the jambs. Clip their visible width
// as they slide so the next panel, chest or adjacent doorway stays clear.
// Swatches here address the moving props' ward atlas (wood, iron and brass).
inline void drawFoldDoors(const DungeonArt& art,iron::Vec3 eye,iron::WorldMesh& mesh){
    using iron::Vec3;
    for(const auto& door:art.doors){
        const auto f=door.outward,x=Vec3{-f.z,0,f.x};
        const float w=door.halfWidth;
        auto delta=eye-door.center;delta.y=0;
        const float lateral=std::max(0.f,std::abs(iron::dot(delta,x))-w);
        const float distance=std::hypot(iron::dot(delta,f),lateral);
        const float t=door.sealed?0.f:std::clamp((.85f-distance)/.62f,0.f,1.f);
        const float rest=!door.sealed && art.vistas.size()>=3?.56f:0.f;
        const float slide=w*(rest+(1.f-rest)*t*t*(3-2*t));
        if(slide+.006f>=w)continue;
        for(float sign:{-1.f,1.f}){
            auto panel=[&](float x0,float x1,float y0,float y1,float recess,int swatch,Vec3 tint){
                const float right=std::min(x1,w-slide);
                if(right<=x0)return;
                for(int k:{0,1,2,0,2,3}){
                    const bool far=k==1||k==2,high=k==2||k==3;
                    const float u=far?(right-x0)/(x1-x0):0.f;
                    const auto p=door.center+x*(sign*(slide+(far?right:x0)))+f*recess+
                        Vec3{0,high?y1:y0,0};
                    mesh.push_back({p,tint,(128*(swatch%4)+6.5f+115*u)/512.f,
                        (128*(swatch/4)+6.5f+115*!high)/512.f,2.f});
                }
            };
            constexpr Vec3 wood{.34f,.17f,.08f},iron{.14f,.16f,.18f},brass{.80f,.50f,.19f};
            panel(.006f,w,0,door.height,.055f,8,wood);
            panel(w*.07f,w*.92f,.18f,.94f,.049f,8,Vec3{.19f,.083f,.04f});
            panel(w*.07f,w*.92f,1.21f,2.12f,.049f,8,Vec3{.19f,.083f,.04f});
            for(float y:{.14f,1.06f,2.13f})panel(.011f,w,y,y+.037f,.043f,1,iron);
            panel(w*.08f,w*.17f,.99f,1.21f,.037f,3,brass);
            panel(w*.104f,w*.15f,1.035f,1.17f,.031f,1,iron);
        }
    }
}

inline DungeonArt buildDungeonArt(const dungeon::DungeonRoom& room,bool chestOpen=false,bool secondOpen=false,bool interiorOnly=false,int viewedFrom=-1,unsigned brokenGlass=0,
                                  const std::vector<masonry::FloorGateBand>& floorBands={},bool hideChest=false,bool hideSecondChest=false,
                                  uint32_t weatherSeed=0,std::optional<OutdoorWeather> weatherOverride=std::nullopt) {
    using namespace masonry;
    const OutdoorWeather weather=weatherOverride.value_or(outdoorWeatherFor(room.level,weatherSeed));
    Vec3 lo{1e8f,1e8f,1e8f},hi{-1e8f,-1e8f,-1e8f};
    for(const auto& sector:room.sectors)for(auto p:sector.corners){
        lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
        hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
    }
    for(auto& cell:room.floors){
        lo={std::min(lo.x,cell.minX),std::min({lo.y,cell.height(cell.minX,cell.minZ),cell.height(cell.maxX,cell.maxZ)}),std::min(lo.z,cell.minZ)};
        hi={std::max(hi.x,cell.maxX),std::max({hi.y,cell.height(cell.minX,cell.minZ),cell.height(cell.maxX,cell.maxZ)}),std::max(hi.z,cell.maxZ)};
    }
    if(room.platform && room.platform->stairWheel)hi.y+=.74f; // Crown clearance over the tread wheel.
    Vec3 center=(lo+hi)*.5f;
    // Register the exterior to the tracked floor throughout a gallery wing.
    // Successive halves face opposite ways at their entrances.
    const auto primary=dungeon::DungeonLayout::primaryPassage(room.index);
    const bool flip=!dungeon::DungeonLayout::junction(room.index) && dungeon::DungeonLayout::gallery(primary) &&
        !(dungeon::DungeonLayout::ordinal(primary)%2);
    Workshop w(center,room.entry.forward*(flip?-1.f:1.f),room.roundGallery,brokenGlass);
    float x=std::abs(w.local(hi).x)+2.23f,z=std::abs(w.local(hi).z)+2.4f;
    auto gallerySector=[&](const std::array<Vec3,4>& q){
        auto a=w.local(q[0]),b=w.local(q[1]),c=w.local(q[2]),d=w.local(q[3]);
        bool skipForSpiral=false;
        if(room.spiralStair){
            const auto& sp=*room.spiralStair;
            float pMin=1.f,pMax=0.f;
            Vec3 mid{};
            for(const auto& pt:q){
                const float pr=sp.progressAt(pt.x,pt.z);
                pMin=std::min(pMin,pr);pMax=std::max(pMax,pr);
                mid=mid+pt*.25f;
            }
            const float rMid=std::hypot(mid.x-sp.center.x,mid.z-sp.center.z);
            // Keep smooth vestibule/fillet/threshold floors 100% solid; only
            // swap to radial wedge stone treads strictly inside the turret annulus.
            skipForSpiral=(pMin>.001f && pMax<.999f && rMid>=sp.innerRadius && rMid<=sp.outerRadius);
        }
        if(!skipForSpiral)
            floorWithThresholds(w,room,{a,b,c,d},deck[room.level],floorBands);
        if(room.outdoors)return;
        const auto eave=up*2.32f,crown=eave+up*std::clamp(room.halfWidth*.84f,.24f,.70f);
        a.y=b.y=c.y=d.y=w.local({0,hi.y,0}).y;
        const auto m=(a+d)*.5f+crown,n=(b+c)*.5f+crown;
        w.tiledQuad(a+eave,b+eave,n,m,slate,1.f);
        w.tiledQuad(m,n,c+eave,d+eave,slate,1.f);
    };
    for(size_t i=0;i<room.sectors.size();++i){
        const auto& q=room.sectors[i].corners;
        gallerySector(q);
        if(i && !room.spiralStair){
            const auto& before=room.sectors[i-1].corners;
            if(std::abs(q[0].y-before[1].y)>.001f)
                w.tiledQuad(w.local(q[0]),w.local(q[3]),w.local(before[2]),w.local(before[1]),stone,.8f);
        }
    }
    if(room.hazard && room.hazard->hasPit()){
        const auto& h=*room.hazard;
        const auto r=h.right()*h.halfWidth,f=h.forward*h.halfLength;
        const std::array lip{w.local(h.center-r-f),w.local(h.center+r-f),
                             w.local(h.center+r+f),w.local(h.center-r+f)};
        const auto drop=up*1.45f;
        for(size_t i=0;i<4;++i){
            auto a=lip[i],b=lip[(i+1)%4];
            w.tiledQuad(a,b,b-drop,a-drop,soot,.72f);
        }
        w.tiledQuad(lip[0]-drop,lip[1]-drop,lip[2]-drop,lip[3]-drop,slate,.8f);
    }
    const float springY=room.bossArena
        ?(hi.y+std::max(4.10f,room.ceilingHeight-.95f))
        :(std::max(hi.y,room.carrier?room.carrier->highY+.45f:hi.y)+2.32f);
    const float roofY=room.bossArena
        ?(springY+std::max(.75f,room.ceilingHeight-(springY-hi.y)))
        :(springY+std::clamp(room.halfWidth*.84f,.24f,.70f));
    paving(w,room,floorBands);
    drawSpiralStairTurret(w,room,floorBands,springY,roofY);
    const size_t pavingEnd=w.vertexCount();
    corridorShell(w,room,lo,hi,chestOpen,secondOpen,hideChest,hideSecondChest,floorBands,viewedFrom,weather);
    drawBossArenaArchitecture(w,room,springY,roofY);
    drawGothicSill(w,room);
    drawCrawlArch(w,room,springY,roofY);
    drawDropLedge(w,room);
    drawElevatorShaft(w,room,springY,roofY);
    drawLadderLandingLip(w,room);
    elbowInlays(w,room,room.path,roofY);
    elbowInlays(w,room,room.branchPath,roofY);
    elbowInlays(w,room,room.crossroadPath,roofY);
    drawGravityMarkings(w,room,springY,roofY);
    // The same opening serves both the collision chart and the rendered
    // approach. Cut its throat through any overlapping walls or district
    // dressings after assembly without ever punching holes in floor/stair paving.
    auto openConnections=[&](){
        auto carve=[&](const dungeon::Gate& gate,bool isEntry){
            if(gate.destination<0)return;
            const float width=gate.halfWidth-.001f;
            // Clear outward overlapping backings/scenery (up to 0.23m) while
            // strictly preserving every solid room wall/parapet on the inward
            // side so no parapet edge is ever carved open into an invisible wall.
            const Vec3 gFwd=iron::unit(Vec3{gate.forward.x,0,gate.forward.z},{0,0,1});
            const Vec3 gSide{-gFwd.z,0,gFwd.x};
            const float inSign=isEntry?1.f:-1.f; // gate.forward points inward on entry, outward on exit/branch/crossroad
            float inDepth=room.outdoors?.055f:.23f;
            float outDepth=.23f;
            for(const auto& e:room.edges){
                for(float f:{.05f,.25f,.50f,.75f,.95f}){
                    const Vec3 p=e.a+(e.b-e.a)*f;
                    const Vec3 d{p.x-gate.center.x,0,p.z-gate.center.z};
                    if(std::abs(iron::dot(d,gSide))>=width-.004f)continue;
                    const float z=iron::dot(d,gFwd);
                    const float zIn=z*inSign;
                    if(zIn>.012f && zIn<inDepth+.015f)inDepth=std::max(.010f,zIn-.015f);
                }
            }
            const float zMin=isEntry?-outDepth:-inDepth;
            const float zMax=isEntry?inDepth:outDepth;
            w.clearScenery(pavingEnd,{-width,.035f,zMin},{width,2.045f,zMax},&gate);
        };
        carve(room.entry,true);carve(room.exit,false);
        if(room.branch)carve(*room.branch,false);
        if(room.crossroad)carve(*room.crossroad,false);
    };
    if(interiorOnly){
        if(room.entry.destination!=viewedFrom)threshold(w,room,room.entry,roofY,false);
        if(!dungeon::DungeonLayout::blindEnd(room.index) && room.exit.destination!=viewedFrom)threshold(w,room,room.exit,roofY,true);
        if(room.crossroad && room.crossroad->destination!=viewedFrom)threshold(w,room,*room.crossroad,roofY,true,true);
        if(room.branch && room.branch->destination!=viewedFrom)threshold(w,room,*room.branch,roofY,true,true);
        openConnections();
        drawBossDescentGate(w,room,viewedFrom);
        auto shell=w.take();
        shell.weather=weather;
        if(room.outdoors){
            Workshop sky(center,room.entry.forward*(flip?-1.f:1.f),room.roundGallery,brokenGlass);
            roofscape(sky,x,z,room.level,weather,weatherSeed);
            shell.beyond=sky.take().mesh;
        }
        return shell;
    }
    const auto sceneryStart=w.vertexCount();
    if(room.outdoors){
        // Roofscape is appended at the tail (finished.outdoorSkyStart) after
        // thresholds so outdoor->outdoor portals share one unbroken sky dome.
    }else{
        w.setVistaAspect(room.aspect);
        // The bottom of the well remains visible through the route railings.
        if(room.level!=4)
            w.panel({-x-2,-5.72f,-z-2},across*(2*x+4),depth*(2*z+4),
                    room.level==2?Paint{Brick,{.37f,.11f,.055f}}:Paint{Ashlar,{.25f,.24f,.27f}},2.3f);
        peripheralDressing(w,room,x,z);
        envelope(w,x,z,room.level,room.part);
        switch(room.level) {
            case 0: quarantine(w,x,z,room.part);break;
            case 1: theatre(w,x,z,room.part,std::hypot(hi.x-center.x,hi.z-center.z));break;
            case 2: pumpworks(w,x,z,room.part);break;
            case 3: conservatory(w,x,z,room.part);break;
            case 4: chancel(w,x,z,room.part);break;
            case 5: scriptorium(w,x,z,room.part);break;
            case 6: viaduct(w,x,z,room.part);break;
            case 7: reliquary(w,x,z,room.part);break;
        }
        // A distant six-sided night-stone enclosure surrounds the district dressing.
        // Looking up past a broken roof, or under an inverted gallery, always
        // reveals a deep architectural backdrop beyond the opening.
        const auto well=Paint{Ashlar,{.14f,.15f,.20f}};
        const float rx=x+12.f,rz=z+12.f,ry=std::max(rx,11.f);
        for(float side:{-1.f,1.f}){
            w.tiledQuad({-rx,side*ry,-rz},{rx,side*ry,-rz},{rx,side*ry,rz},{-rx,side*ry,rz},well,2.1f);
            w.tiledQuad({side*rx,-ry,-rz},{side*rx,-ry,rz},{side*rx,ry,rz},{side*rx,ry,-rz},well,1.8f);
            w.tiledQuad({-rx,-ry,side*rz},{rx,-ry,side*rz},{rx,ry,side*rz},{-rx,ry,side*rz},well,1.8f);
        }
        w.setVistaAspect(dungeon::GalleryAspect::Street);
    }
    const float clearBelow=(room.platform || (room.hazard && room.hazard->hasPit()))?1.50f:room.carrier?.95f:.08f;
    w.clearScenery(sceneryStart,lo-Vec3{.18f,clearBelow,.18f},{hi.x+.18f,roofY+.08f,hi.z+.18f});
    // Chest recesses extend 0.38m behind their wall; clear district scenery
    // from each recess volume so backdrop panels never clip inside.
    for(bool second:{false,true}){
        if(const auto& chest=w.chestMount(second)){
            const auto sill=chest->latch-up*(.024f+.21f-.032f);
            const dungeon::Gate recess{sill,chest->inward*-1.f,.33f};
            w.clearScenery(sceneryStart,{-.35f,-.03f,-.02f},{.35f,.76f,.40f},&recess);
        }
    }
    // Clear any stray indoor district scenery immediately behind broken window
    // reveals; the localized WindowPortal shader pass clips all deeper indoor
    // scenery and renders the full-scale 3D roofscape() strictly through the arch.
    for(const auto& pane:w.panes()){
        if(!pane.isWindow() || !pane.broken)continue;
        const dungeon::Gate recess{pane.sillCenter(),pane.outward(),pane.halfWidth+.04f};
        w.clearScenery(sceneryStart,{-(pane.halfWidth+.04f),-.06f,-.04f},
                       {pane.halfWidth+.04f,pane.halfHeight*2.f+.10f,.45f},&recess);
    }
    // District set pieces must also clear each visible adjoining aisle.
    auto clearVista=[&](const dungeon::Gate& gate,Vec3 out,float distance){
        if(distance<=0)return;
        const auto end=gate.center+out*distance;
        const auto span=Vec3{std::abs(out.z)*gate.halfWidth+.02f,.02f,std::abs(out.x)*gate.halfWidth+.02f};
        const auto a=gate.center;
        w.clearScenery(sceneryStart,Vec3{std::min(a.x,end.x),a.y,std::min(a.z,end.z)}-span,
                       Vec3{std::max(a.x,end.x),a.y+2.68f,std::max(a.z,end.z)}+span);
    };
    clearVista(room.entry,room.entry.forward*-1.f,room.entryVista);
    clearVista(room.exit,room.exit.forward,room.exitVista);
    threshold(w,room,room.entry,roofY,false);
    if(!dungeon::DungeonLayout::blindEnd(room.index))threshold(w,room,room.exit,roofY,true);
    if(room.crossroad)threshold(w,room,*room.crossroad,roofY,true,true);
    if(room.branch)threshold(w,room,*room.branch,roofY,true,true);
    openConnections();
    drawBossDescentGate(w,room,viewedFrom);
    auto finished=w.take();
    finished.weather=weather;
    if(room.outdoors){
        // Re-emit roofscape cleanly at the tail of finished.mesh (after thresholds
        // and openConnections) so outdoor->outdoor portals can draw Room A's
        // unbroken 360-degree skyline & weather sky behind Room B's parapets
        // via standard depth testing with zero rectangular portal seam.
        finished.outdoorSkyStart=finished.mesh.size();
        Workshop skyOnly(center,room.entry.forward*(flip?-1.f:1.f),room.roundGallery,brokenGlass);
        roofscape(skyOnly,x,z,room.level,weather,weatherSeed);
        auto skyMesh=skyOnly.take().mesh;
        finished.mesh.insert(finished.mesh.end(),skyMesh.begin(),skyMesh.end());
    }else if(!finished.windowPortals.empty()){
        // Build the real full-scale 3D roofscape() gothic cityscape for localized
        // view-portal rendering behind broken indoor windows (true 10-40 m parallax,
        // strictly masked to each broken window's pointed-arch aperture).
        Workshop skyOnly(center,room.entry.forward*(flip?-1.f:1.f),room.roundGallery,brokenGlass);
        roofscape(skyOnly,x,z,room.level,weather,weatherSeed);
        finished.windowSky=skyOnly.take().mesh;
    }
    return finished;
}

} // namespace vesper::vr
