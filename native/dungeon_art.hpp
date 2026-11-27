#pragma once

#include "dungeon_layout.hpp"
#include "dungeon_light.hpp"
#include "simulation.hpp"
#include <string_view>

namespace vesper::vr {

inline constexpr std::array<const char*,8> districtNames{
    "Quarantine Close","Anatomical Theatre","Cinder Pumpworks","Winter Conservatory",
    "Flooded Chancel","Astral Scriptorium","Mourning Viaduct","Inverted Reliquary"
};
inline const char* dungeonStyleName(int level) { return districtNames.at(level); }

struct ChestMount {iron::Vec3 latch,inward,along;};
struct FoldDoor {iron::Vec3 center,outward;float halfWidth;bool sealed;float height=2.35f;};
struct DungeonArt {
    std::vector<FoldDoor> doors;
    std::optional<ChestMount> chest;
    iron::WorldMesh mesh;
    std::vector<DungeonFixture> fixtures;
};

inline bool chestRoom(int id){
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
public:
    Workshop(Vec3 o,Vec3 f,bool anchorGallery=false):origin(o),right(iron::unit({-f.z,0,f.x})),forward(iron::unit({f.x,0,f.z})),galleryUV(anchorGallery) {
        data.mesh.reserve(36000);
    }
    void addDoor(FoldDoor gate){data.doors.push_back(gate);}
    void setChest(ChestMount mount){data.chest=mount;}
    Vec3 world(Vec3 p) const {return origin+right*p.x+up*p.y+forward*p.z;}
    Vec3 local(Vec3 p) const {auto d=p-origin;return {iron::dot(d,right),d.y,iron::dot(d,forward)};}
    void vertex(Vec3 p,Paint m,float u,float v) {
        int tile=int(m.tile);
        data.mesh.push_back({world(p),m.color,((tile%4)*128+6.5f+115*u)/512,
                                      ((tile/4)*128+6.5f+115*v)/512,m.lit?3.f:2.f});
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
        for(auto p:{a,b,c,a,c,d}){
            const auto at=uvPoint(p);
            const float u=horizontal || std::abs(normal.z)>std::abs(normal.x)?at.x:at.z;
            tiledVertex(p,paint,u/metres,(horizontal?at.z:-at.y)/metres);
        }
    }
    void panel(Vec3 o,Vec3 width,Vec3 height,Paint p,float tileM) {
        tiledQuad(o,o+width,o+width+height,o+height,p,tileM);
    }
    void block(Vec3 c,Vec3 half,Paint p) {
        auto a=c-half,b=c+half;
        std::array<Vec3,8> pts{{a,{b.x,a.y,a.z},{b.x,b.y,a.z},{a.x,b.y,a.z},
                                {a.x,a.y,b.z},{b.x,a.y,b.z},b,{a.x,b.y,b.z}}};
        constexpr int faces[][4]={{0,1,2,3},{5,4,7,6},{4,0,3,7},{1,5,6,2},{3,2,6,7},{4,5,1,0}};
        for(auto& f:faces)quad(pts[f[0]],pts[f[1]],pts[f[2]],pts[f[3]],p);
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
              bool spandrel=false,float wallTop=0,const Paint* masonry=nullptr) {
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
                float u0=(t0+1)*.5f,u1=(t1+1)*.5f;
                auto upperC=Vec3{c.x,center.y+wallTop,c.z},upperD=Vec3{d.x,center.y+wallTop,d.z};
                float v0=1.f-(c.y-center.y)/wallTop,v1=1.f-(d.y-center.y)/wallTop;
                const Paint fill=masonry?*masonry:surround;
                vertex(c,fill,u0,v0);vertex(d,fill,u1,v1);vertex(upperD,fill,u1,0);
                vertex(c,fill,u0,v0);vertex(upperD,fill,u1,0);vertex(upperC,fill,u0,0);
            }
        }
    }
    static constexpr float windowRim=.085f;
    void window(Vec3 o,Vec3 x,Vec3 inward,float w,float h,Paint frame,Paint glass,bool actualLight,
                const Paint* masonry=nullptr,float wallTop=0) {
        const float r=w*.5f,spring=h*.64f,rise=h-spring;
        const auto recess=inward*-.06f,face=o+recess;
        arch(o,x,w,spring,rise,windowRim,frame,masonry!=nullptr,wallTop,masonry);
        // Each pane, jamb and recessed arch return shares the very same
        // outline. A grazing view down a corridor cannot see behind the glass.
        for(int i=0;i<12;++i){
            const float l=-1+i/6.f,t=-1+(i+1)/6.f;
            const auto crownL=archPoint(o,x,w,spring,rise,l),crownR=archPoint(o,x,w,spring,rise,t);
            quad(crownL,crownR,crownR+recess,crownL+recess,frame);
            const auto a=face+x*(l*r),b=face+x*(t*r),c=crownR+recess,d=crownL+recess;
            const float u0=(l+1)*.5f,u1=(t+1)*.5f,v0=1-(d.y-face.y)/h,v1=1-(c.y-face.y)/h;
            vertex(a,glass,u0,1);vertex(b,glass,u1,1);vertex(c,glass,u1,v1);
            vertex(a,glass,u0,1);vertex(c,glass,u1,v1);vertex(d,glass,u0,v0);
        }
        quad(o-x*r,o+x*r,face+x*r,face-x*r,frame);
        for(int s:{-1,1}) {
            auto at=o+x*(s*r);
            quad(at,at+recess,at+recess+up*spring,at+up*spring,frame);
            rod(face+x*(s*r*.35f)+up*.035f,face+x*(s*r*.35f)+up*(h*.82f),.025f,frame);
        }
        const auto sillRail=face+up*.012f;
        rod(sillRail-x*(r+windowRim),sillRail+x*(r+windowRim),.067f,frame);
        rod(face-x*r+up*spring+inward*.02f,face+x*r+up*spring+inward*.02f,.027f,frame);
        if(actualLight) fixture(FixtureKind::Window,face+up*(h*.56f),iron::unit(inward-up*.22f));
    }
    void fixture(FixtureKind kind,Vec3 p,Vec3 dir){
        if(data.fixtures.size()<6)data.fixtures.push_back({kind,world(p),right*dir.x+up*dir.y+forward*dir.z});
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
        if(burn)fixture(kind,a+up*.20f,{0,-1,0});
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
    void clearScenery(size_t first,Vec3 lo,Vec3 hi){
        auto& mesh=data.mesh;
        iron::WorldMesh clipped;
        clipped.reserve(mesh.size()-first);
        using Vertex=iron::WorldVertex;
        for(size_t i=first;i<mesh.size();i+=3){
            std::array<Vertex,12> inside{mesh[i],mesh[i+1],mesh[i+2]};
            auto distance=[&](Vec3 p,int side){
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
        w.window(o,axis,inward,width,h,frame,glass,i==bays/2,&wall,h+.46f);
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
        w.panel({-x-1,-.57f,-z-1},across*(2*x+2),depth*(2*z+2),{Brick,{.36f,.34f,.33f}},.8f);
        for(int side:{-1,1}) {
            float wall=side*(x+.52f);
            for(int bay=-1;bay<=1;++bay) {
                float cz=bay*2.2f,top=2.68f+.45f*((bay+part+2)%3);
                w.panel({wall,-.57f,cz-1.06f},depth*2.12f,up*(top+.57f),soot,1.1f);
                auto door=Vec3{wall-side*.025f,-.55f,cz};
                w.block(door+up*.79f,{.03f,.79f,.39f},oak);
                w.arch(door-across*(side*.08f),depth,.82f,1.20f,.43f,.083f,stone);
                w.block(door+up*(top+.34f),{.11f,.12f,1.1f},stone);
                w.tri({wall,top,cz-1.08f},{wall,top,cz+1.08f},{wall,top+1.14f,cz},slate);
                w.rod({wall-side*.11f,top,cz-1.08f},{wall-side*.11f,top+1.15f,cz},.065f,stone);
                if(bay==0)w.lantern(door-across*(side*.26f)+depth*.52f,FixtureKind::Sconce,.93f,true);
            }
        }
        for(int side:{-1,1})w.block({side*(x-.15f),-.30f,-z-.36f},{.70f,.27f,.24f},stone);
        w.panel({-x,-.57f,-z-.55f},across*(2*x),up*2.2f,soot,1.1f);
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
                if(level!=7 && (level!=2 || i!=1)) {
                    w.quad({side*x,h,a},{side*x,h,b},{side*x*.38f,crown,b},{side*x*.38f,crown,a},level==5?oak:slate);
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

inline void paving(Workshop& w,const dungeon::DungeonRoom& room) {
    auto surface=deck[room.level];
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
                w.tiledQuad(w.local({a,y,c}),w.local({b,y,c}),w.local({b,y,d}),w.local({a,y,d}),material,.8f);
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
        bool bridge=floor.surface==dungeon::Surface::Bridge;
        int nx=std::max(1,int(std::ceil((floor.maxX-floor.minX)/(stairs && std::abs(floor.slopeX)>.0001f?.16f:.78f))));
        int nz=std::max(1,int(std::ceil((floor.maxZ-floor.minZ)/(stairs && std::abs(floor.slopeZ)>.0001f?.16f:.78f))));
        auto corner=[&](int i,int k) {
            float x=floor.minX+(floor.maxX-floor.minX)*i/nx;
            float z=floor.minZ+(floor.maxZ-floor.minZ)*k/nz;
            return w.local({x,floor.height(x,z),z});
        };
        for(int k=0;k<nz;++k)for(int i=0;i<nx;++i){
            Vec3 a=corner(i,k),b=corner(i+1,k),c=corner(i+1,k+1),d=corner(i,k+1);
            Paint p=surface;
            if(bridge && (room.level==1 || room.level==5))p=oak;
            if(stairs) {
                // Actual treads and vertical risers follow the collision ramp.
                // Keep deviation below half a riser for the pressure-plate handoff.
                float y=(a.y+c.y)*.5f;const float rise=std::abs(a.y-c.y);
                bool alongX=std::abs(floor.slopeX)>.0001f;
                bool upperFirst=alongX?b.y<a.y:d.y<a.y;
                a.y=b.y=c.y=d.y=y;
                auto p0=alongX?(upperFirst?b:a):(upperFirst?d:a);
                auto p1=alongX?(upperFirst?c:d):(upperFirst?c:b);
                w.quad(p0,p1,p1-up*rise,p0-up*rise,stone);
                w.rod(p0+up*.002f,p1+up*.002f,.008f,brass);
            }
            w.tiledQuad(a,b,c,d,p,.8f);
        }
    }
    if(const auto& car=room.platform){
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
    for(const auto& edge:room.edges) {
        if(edge.surface==dungeon::Surface::Carrier)continue;
        auto a=w.local(edge.a),b=w.local(edge.b);
        if(length(a-b)<.025f)continue;
        const float drop=edge.surface==dungeon::Surface::Bridge?.18f:.38f;
        w.quad(a,b,b-up*drop,a-up*drop,edge.surface==dungeon::Surface::Bridge?ironwork:stone);
        w.rod(a+up*.031f,b+up*.031f,.034f,edge.surface==dungeon::Surface::Bridge?brass:stone);
        // Each edge is already a full-height wall. Freestanding rails at
        // those same coordinates crossed chest latches and window reveals.

    }
}

// The roof is one height field over the floor union. Shared cell boundaries
// sample the same eave, ribs and vault, including where a side passage joins.
inline void corridorShell(Workshop& w,const dungeon::DungeonRoom& room,Vec3 lo,Vec3 hi,bool chestOpen=false) {
    constexpr std::array<Paint,8> walls{soot,{Tilework,{.46f,.55f,.49f}},soot,green,
                                        stone,oak,stone,{Marble,{.36f,.28f,.36f}}};
    constexpr std::array<Paint,8> trims{stone,oak,ironwork,green,pale,brass,slate,gilding};
    const auto masonry=walls[room.level],trim=trims[room.level];
    const auto spring=std::max(hi.y,room.carrier?room.carrier->highY:hi.y)+2.32f;
    const float rise=std::clamp(room.halfWidth*.84f,.24f,.70f);
    const auto ceiling=room.level==2?ironwork:room.level==5?oak:slate;

    // Only outside-facing walls open onto the larger district. Interior elbow
    // walls remain opaque along their entire run, even when aisles run parallel.
    std::array<int,2> windows{-1,-1};
    std::array<float,2> best{.88f,.88f};
    for(size_t i=0;i<room.edges.size();++i) {
        const auto& e=room.edges[i];
        const bool alongX=std::abs(e.a.x-e.b.x)>std::abs(e.a.z-e.b.z);
        const float at=alongX?e.a.z:e.a.x;
        if(std::abs(at-(alongX?e.b.z:e.b.x))>.001f)continue;
        if(std::abs(at-(alongX?lo.z:lo.x))>.001f && std::abs(at-(alongX?hi.z:hi.x))>.001f)continue;
        const int axis=alongX?0:1;
        float span=alongX?std::abs(e.a.x-e.b.x):std::abs(e.a.z-e.b.z);
        if(span>best[axis]){windows[axis]=static_cast<int>(i);best[axis]=span;}
    }

    const auto chestEdges=room.roundGallery?room.edges.begin()+std::min(room.edges.size(),2*room.sectors.size()):room.edges.end();
    const auto chestWall=std::max_element(room.edges.begin(),chestEdges,[](const auto& a,const auto& b){
        return length(a.b-a.a)<length(b.b-b.a);
    });
    auto overlooksDistrict=[&](const dungeon::WallEdge& edge){
        if(!room.roundGallery)return false;
        // Four open bays face the surrounding district. Evaluate the same
        // directions on the incoming half and its visible continuation.
        const Vec3 radial=(edge.a+edge.b-room.entry.center-room.exit.center)*.5f;
        const auto along=edge.b-edge.a;
        const bool outer=iron::dot(radial,Vec3{-along.z,0,along.x})<0;
        return outer && std::min(std::abs(radial.x),std::abs(radial.z))>.22f*length(radial);
    };
    struct SconceSite { Vec3 foot, inward; float score; };
    std::optional<SconceSite> sconce;
    auto nearGate=[&](Vec3 at,const dungeon::Gate& gate){
        const auto d=w.world(at)-gate.center;
        const Vec3 lateral{-gate.forward.z,0,gate.forward.x};
        return std::abs(iron::dot(d,gate.forward))<.26f &&
               std::abs(iron::dot(d,lateral))<gate.halfWidth+.26f;
    };
    for(size_t i=0;i<room.edges.size();++i){
        const auto& edge=room.edges[i];
        const auto a=w.local(edge.a),b=w.local(edge.b);
        auto axis=b-a;axis.y=0;
        const float span=length(axis);
        if(span<.00001f)continue;
        axis=axis*(1.f/span);
        const Vec3 inward{axis.z,0,-axis.x}; // Workshop reverses horizontal winding.
        const float top=w.local({0,spring,0}).y;
        auto point=[&](float t){return a+(b-a)*t;};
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
                       (room.branch && nearGate(foot,*room.branch)))continue;
                    const float score=room.roundGallery?foot.z+.27f*foot.x:clearance;
                    if(!sconce || score>sconce->score)sconce=SconceSite{foot,inward,score};
                }
            }
            const int bays=std::max(1,int(std::ceil((t1-t0)*span/1.6f)));
            for(int n=0;n<bays;++n) {
                Vec3 l=point(t0+(t1-t0)*n/bays),r=point(t0+(t1-t0)*(n+1)/bays);
                Vec3 beltL=l+up*.78f,beltR=r+up*.78f;
                // Below the rail an iron bridge gets a solid riveted parapet.
                w.tiledQuad(l-up*.05f,r-up*.05f,beltR,beltL,edge.surface==dungeon::Surface::Bridge?ironwork:deck[room.level],.8f);
                const Vec3 left=beltL+inward*.009f,right=beltR+inward*.009f;
                w.quad(left-up*.042f,right-up*.042f,right,left,trim);
                auto highL=l,highR=r;
                highL.y=highR.y=windowSill?std::max(a.y,b.y)+1.00f:top;
                const int courses=std::max(1,int(std::ceil(std::max(highL.y-beltL.y,highR.y-beltR.y)/1.15f)));
                for(int k=0;k<courses;++k){
                    const float low=float(k)/courses,high=float(k+1)/courses;
                    w.tiledQuad(beltL+(highL-beltL)*low,beltR+(highR-beltR)*low,
                           beltR+(highR-beltR)*high,beltL+(highL-beltL)*high,masonry,1.f);
                }
            }
        };
        if(chestRoom(room.index) && &edge==&*chestWall && span>.24f){
            // Recess the box and hinged lid behind the corridor wall. Only
            // the pull ring sits on the walking side of the stone face.
            const float wide=std::min(.65f,span*.78f);
            const float t0=.5f-wide/(2*span),t1=1-t0;
            wall(0,t0,false);wall(t1,1,false);
            auto l=point(t0),r=point(t1),c=point(.5f);
            auto sill=c+up*.68f,lintel=c+up*1.38f;
            auto side=axis*(wide*.5f),back=inward*-.34f;
            w.tiledQuad(l,r,sill+side,sill-side,masonry,1);
            auto cap=l;cap.y=top;
            w.tiledQuad(lintel-side,lintel+side,cap+axis*((t1-t0)*span),cap,masonry,1);
            w.quad(sill-side,sill+side,sill+side+back,sill-side+back,stone);
            w.quad(sill-side+back,sill+side+back,lintel+side+back,lintel-side+back,soot);
            w.quad(sill-side,sill-side+back,lintel-side+back,lintel-side,stone);
            w.quad(sill+side+back,sill+side,lintel+side,lintel+side+back,stone);
            w.quad(lintel-side,lintel+side,lintel+side+back,lintel-side+back,stone);
            auto front=sill+up*.024f-inward*.012f,topFront=front+up*.21f;
            side=axis*(wide*.43f);const auto rear=inward*-.23f;
            w.quad(front-side,front+side,topFront+side,topFront-side,oak);
            w.quad(front+side,front+side+rear,topFront+side+rear,topFront+side,oak);
            w.quad(front-side+rear,front-side,topFront-side,topFront-side+rear,oak);
            w.quad(topFront-side+rear,topFront+side+rear,front+side+rear,front-side+rear,oak);
            w.quad(front-side,front+side,front+side+rear,front-side+rear,soot);
            const auto hinge=topFront+rear,lip=chestOpen?hinge+up*.225f+inward*.038f:topFront;
            w.quad(hinge-side,hinge+side,lip+side,lip-side,oak);
            for(float sign:{-.67f,.67f}){
                auto strap=side*sign;
                w.rod(front+strap+inward*.004f,topFront+strap+inward*.004f,.010f,ironwork);
                w.rod(hinge+strap+up*.009f,lip+strap+up*.009f,.009f,ironwork);
            }
            auto latch=topFront-up*.032f+inward*.012f;
            w.hoop(latch,axis,up,.027f,.008f,chestOpen?ironwork:Paint{Gilt,{.87f,.61f,.16f},true});
            w.setChest({w.world(latch),iron::unit(w.world(c+inward)-w.world(c)),iron::unit(w.world(c+axis)-w.world(c))});
        }else if(overlooksDistrict(edge)){
            wall(0,1,true);
            // A continuous stone sill and lintel frame a long view from head
            // height. The solid piers mark the ends of the bay as you walk.
            auto left=a,right=b;
            left.y=right.y=std::max(a.y,b.y)+1.f;
            const auto inset=inward*.025f;
            w.quad(left,right,right+inset,left+inset,trim);
            auto highL=a,highR=b;
            highL.y=highR.y=top;
            w.tiledQuad(highL-up*.22f,highR-up*.22f,highR,highL,masonry,1.f);
            w.quad(highL-up*.22f,highR-up*.22f,highR-up*.22f+inset,highL-up*.22f+inset,trim);
        }else if(static_cast<int>(i)==windows[0] || static_cast<int>(i)==windows[1]){
            const float width=std::min(1.36f,span*.63f);
            const float start=.5f-(width*.5f+Workshop::windowRim)/span,finish=1.f-start;
            wall(0,start,false);wall(start,finish,true);wall(finish,1,false);
            auto sill=point(.5f);
            sill.y=std::max(a.y,b.y)+1.f;
            const float height=std::min(1.55f,top-sill.y-.11f);
            auto glass=room.level==3?fern:room.level==5||room.level==7?night:rose;
            w.window(sill,axis,inward,width,height,trim,glass,true,&masonry,top-sill.y);
        } else wall(0,1,false);
    }

    auto crown=[&](float x,float z){
        float distance2=room.halfWidth*room.halfWidth;
        for(const auto& edge:room.edges){
            const float dx=edge.b.x-edge.a.x,dz=edge.b.z-edge.a.z;
            const float t=std::clamp(((x-edge.a.x)*dx+(z-edge.a.z)*dz)/std::max(dx*dx+dz*dz,1e-10f),0.f,1.f);
            const float ex=x-(edge.a.x+dx*t),ez=z-(edge.a.z+dz*t);
            distance2=std::min(distance2,ex*ex+ez*ez);
        }
        const float depth=std::sqrt(distance2)/room.halfWidth;
        return w.local({x,spring+rise*std::sqrt(depth),z});
    };
    for(const auto& r:room.floors){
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
    }
}

inline void threshold(Workshop& w,const dungeon::DungeonRoom& room,const dungeon::Gate& gate,float roofY,bool next,bool sidePassage=false) {
    auto o=w.local(gate.center);
    auto f=iron::unit(w.local(gate.center+gate.forward)-o);
    auto x=iron::unit(Vec3{-f.z,0,f.x});
    float r=std::max(gate.halfWidth+.075f,.34f);
    auto frame=sidePassage?green:next?Paint{Reeding,{.32f,.255f,.17f}}:ironwork;
    // Folded charts can put the next strip back over the current aisle.
    // Mark the seam with a shallow dark reveal. A blind modelled corridor or
    // side turning here would promise floor that disappears on crossing.
    const auto out=next?f:f*-1.f;
    const float lip=gate.halfWidth;
    // A short ladder bay can raise the ground at one jamb of the return
    // arch. Leave headroom above the highest point across the opening.
    float extraHeadroom=0;
    if(room.obstacle.kind==dungeon::BodyMove::Ladder){
        for(float u:{-.99f,.99f}){
            const auto p=w.world(o+x*(lip*u));
            extraHeadroom=std::max(extraHeadroom,room.height(p.x,p.z)-gate.center.y);
        }
    }
    const bool continuous=!sidePassage && (next?room.roundExit:room.roundEntry);
    if(!continuous){
        const auto end=o+out*.12f;
        bool clear=true;
        for(float d:{.03f,.08f,.12f})for(float u:{-.99f,-.5f,0.f,.5f,.99f})
            if(room.walkable(w.world(o+out*d+x*(lip*u))))clear=false;
        if(clear){
            w.addDoor({gate.center,next?gate.forward:gate.forward*-1.f,lip,!next && gate.destination<0,2.35f+extraHeadroom});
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
    w.arch(o,x,2*r,1.94f+extraHeadroom,.41f,.055f,frame,true,std::max(2.53f,roofY-gate.center.y));
    const int turn=sidePassage?0:next?room.exitTurn:room.entryTurn;
    if(turn){
        // The figure on the lintel traces the next physical quarter turn.
        // Workshop's local +Z points forward, so +X is right when facing +Z.
        const auto toward=Vec3{out.z,0,-out.x}*float(turn);
        const auto center=o+up*(2.44f+extraHeadroom)-out*.013f;
        auto plate=[&](float u,float v){return center+toward*u+up*v;};
        w.quad(plate(-.12f,-.080f),plate(.12f,-.080f),plate(.12f,.080f),plate(-.12f,.080f),ironwork);
        auto arrow=[&](float u,float v){return plate(u,v)-out*.003f;};
        const Paint enamel{Gilt,{.98f,.77f,.39f},true};
        w.quad(arrow(-.079f,-.056f),arrow(-.055f,-.056f),arrow(-.055f,.031f),arrow(-.079f,.031f),enamel);
        w.quad(arrow(-.055f,.007f),arrow(.042f,.007f),arrow(.042f,.031f),arrow(-.055f,.031f),enamel);
        w.tri(arrow(.042f,-.019f),arrow(.094f,.019f),arrow(.042f,.057f),enamel);
    }
    for(int s:{-1,1}) {
        auto base=o+x*s*(r+.078f);
        // On tiny layouts the neighbouring return path can touch a jamb. Keep
        // the wayfinding arch overhead in that case.
        if(room.walkable(w.world(base)))continue;
        w.shaft(base,base+up*(1.94f+extraHeadroom),.065f,.048f,frame,6);
        w.shaft(base+up*(1.86f+extraHeadroom),base+up*(2.04f+extraHeadroom),.085f,.055f,frame,6);
        if(next) {
            auto gem=base+up*1.44f;
            w.shaft(gem-up*.08f,gem,.015f,.042f,{Gilt,{.98f,.73f,.27f},true},4);
            w.shaft(gem,gem+up*.08f,.042f,.012f,{Gilt,{.98f,.73f,.27f},true},4);
        }
    }
    if(sidePassage){
        // A split teal keystone identifies a lateral connection from either side.
        auto stone=o+up*2.28f;
        for(int sign:{-1,1})w.rod(stone,stone+up*.13f+x*(sign*.11f),.024f,fern);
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
        const float slide=w*t*t*(3-2*t);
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
            panel(w*.07f,w*.92f,.18f,.94f,.052f,8,Vec3{.19f,.083f,.04f});
            panel(w*.07f,w*.92f,1.21f,2.12f,.052f,8,Vec3{.19f,.083f,.04f});
            for(float y:{.14f,1.06f,2.13f})panel(.011f,w,y,y+.037f,.047f,1,iron);
            panel(w*.08f,w*.17f,.99f,1.21f,.041f,3,brass);
            panel(w*.104f,w*.15f,1.035f,1.17f,.031f,1,iron);
        }
    }
}

inline DungeonArt buildDungeonArt(const dungeon::DungeonRoom& room,bool chestOpen=false) {
    using namespace masonry;
    Vec3 lo{1e8f,1e8f,1e8f},hi{-1e8f,-1e8f,-1e8f};
    const Vec3 diameter=room.entry.center+room.exit.center;
    for(const auto& sector:room.sectors)for(auto p:sector.corners){
        if(room.roundEntry || room.roundExit){
            auto far=diameter-p;
            lo={std::min(lo.x,far.x),0,std::min(lo.z,far.z)};
            hi={std::max(hi.x,far.x),0,std::max(hi.z,far.z)};
        }
        lo={std::min(lo.x,p.x),0,std::min(lo.z,p.z)};
        hi={std::max(hi.x,p.x),0,std::max(hi.z,p.z)};
    }
    for(auto& cell:room.floors){
        lo={std::min(lo.x,cell.minX),std::min({lo.y,cell.height(cell.minX,cell.minZ),cell.height(cell.maxX,cell.maxZ)}),std::min(lo.z,cell.minZ)};
        hi={std::max(hi.x,cell.maxX),std::max({hi.y,cell.height(cell.minX,cell.minZ),cell.height(cell.maxX,cell.maxZ)}),std::max(hi.z,cell.maxZ)};
    }
    Vec3 center=(lo+hi)*.5f;
    // Register the exterior to the tracked floor throughout a gallery wing.
    // Successive halves face opposite ways at their entrances.
    const bool flip=room.index>=dungeon::DungeonLayout::landmarkCount &&
        !(dungeon::DungeonLayout::ordinal(room.index)%2);
    Workshop w(center,room.entry.forward*(flip?-1.f:1.f),room.roundGallery);
    float x=std::abs(w.local(hi).x)+2.23f,z=std::abs(w.local(hi).z)+2.4f;
    auto gallerySector=[&](const std::array<Vec3,4>& q){
        auto a=w.local(q[0]),b=w.local(q[1]),c=w.local(q[2]),d=w.local(q[3]);
        w.tiledQuad(a,b,c,d,deck[room.level],.8f);
        const auto eave=up*2.32f,crown=eave+up*std::clamp(room.halfWidth*.84f,.24f,.70f);
        const auto m=(a+d)*.5f+crown,n=(b+c)*.5f+crown;
        w.tiledQuad(a+eave,b+eave,n,m,slate,1.f);
        w.tiledQuad(m,n,c+eave,d+eave,slate,1.f);
    };
    // Draw both visible halves with the same wall profile, trim and swatches.
    // Keep the collision mask restricted to the section that owns this gate.
    dungeon::DungeonRoom visual;
    const bool mirror=room.roundExit || room.roundEntry;
    if(mirror)visual=room;
    for(size_t i=0;i<room.sectors.size();++i){
        const auto& q=room.sectors[i].corners;
        gallerySector(q);
        if((room.roundExit && i<room.sectors.size()/2) || (room.roundEntry && i>=room.sectors.size()/2)){
            std::array<Vec3,4> beyond;
            for(size_t k=0;k<4;++k)beyond[k]=diameter-q[k];
            gallerySector(beyond);
            visual.edges.push_back({beyond[0],beyond[1],dungeon::Surface::Stone});
            visual.edges.push_back({beyond[2],beyond[3],dungeon::Surface::Stone});
        }
    }
    paving(w,mirror?visual:room);
    corridorShell(w,mirror?visual:room,lo,hi,chestOpen);
    const auto sceneryStart=w.vertexCount();
    // The bottom of the well remains visible through the route railings.
    if(room.level!=4)
        w.panel({-x-2,-5.72f,-z-2},across*(2*x+4),depth*(2*z+4),
                room.level==2?Paint{Brick,{.37f,.11f,.055f}}:Paint{Ashlar,{.25f,.24f,.27f}},2.3f);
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
    const float roofY=std::max(hi.y,room.carrier?room.carrier->highY:hi.y)+2.32f+
                      std::clamp(room.halfWidth*.84f,.24f,.70f);
    w.clearScenery(sceneryStart,lo-Vec3{.18f,room.platform?1.50f:.08f,.18f},{hi.x+.18f,roofY+.08f,hi.z+.18f});
    threshold(w,room,room.entry,roofY,false);
    threshold(w,room,room.exit,roofY,true);
    if(room.branch)threshold(w,room,*room.branch,roofY,true,true);
    return w.take();
}

} // namespace vesper::vr
