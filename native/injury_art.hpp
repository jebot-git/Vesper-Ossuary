// Anatomy is attached to the posed, indexed GLB surface; authored UVs survive separation.
#pragma once
#include "controls_art.hpp"

namespace vesper::vr {
class InjuryArt {
    enum class Organ { Mandible, Bellows, Lancet, Crown, Siphon, Harp, Bloom, Sail };
    struct Anatomy {
        Organ organ;
        size_t corners,core,weapon,stump,wound;
        float size,side,height;
        std::vector<std::pair<size_t,size_t>> runs;
    };
    std::map<std::string,Anatomy> roster;

    struct Material {Vec3 colour; int tile; float marker;};
    static constexpr Material bone{{.83f,.69f,.43f},2,2}, ivory{{.95f,.84f,.65f},2,2},
        muscle{{.49f,.043f,.058f},5,4}, cut{{.21f,.012f,.021f},5,4},
        tendon{{.73f,.36f,.27f},4,4}, membrane{{.52f,.21f,.28f},4,5},
        pearl{{.66f,.48f,.40f},10,2}, fluid{{.24f,.017f,.039f},5,2}, shine{{.59f,.115f,.12f},5,2};

    // The atlas uses guttered 128px tiles with PNG/glTF UV orientation.
    using UV=std::array<float,2>;
    static void tri(WorldMesh& out,Vec3 a,Vec3 b,Vec3 c,Material m,float shade=1.f,
                    UV ua={.05f,.06f},UV ub={.94f,.15f},UV uc={.41f,.93f}){
        const float u=.25f*(m.tile%4)+.015f,v=.25f*(m.tile/4)+.015f;
        if(m.marker>2){
            auto add=[&](Vec3 p,UV uv){out.push_back({p,m.colour*shade,u+.22f*uv[0],v+.22f*uv[1],m.marker});};
            add(a,ua);add(b,ub);add(c,uc);
            return;
        }
        out.push_back({a,m.colour*shade,u+.011f,v+.012f,2});
        out.push_back({b,m.colour*shade,u+.212f,v+.031f,2});
        out.push_back({c,m.colour*shade,u+.093f,v+.21f,2});
    }
    // Tapered, often curved structures: two joined tubes provide a bent rib,
    // while unequal end radii give the siphons, fluids and broken bones a tip.
    static void tube(WorldMesh& out,Vec3 a,Vec3 b,float ra,float rb,Material material,int sides=5){
        const auto axis=b-a;
        if(iron::length(axis)<.00001f)return;
        const auto d=iron::unit(axis);
        const auto x=iron::unit(iron::cross(d,std::abs(d.y)>.88f?Vec3{1,0,0}:Vec3{0,1,0}));
        const auto z=iron::cross(d,x);
        for(int i=0;i<sides;++i){
            const float t=2*iron::pi*i/sides,n=2*iron::pi*(i+1)/sides;
            auto r=x*std::cos(t)+z*std::sin(t),s=x*std::cos(n)+z*std::sin(n);
            const float shade=.84f+.16f*std::abs(std::cos(t));
            const float u=float(i)/sides,next=float(i+1)/sides;
            if(ra>0)tri(out,a+r*ra,a+s*ra,b+r*rb,material,shade,{u,1},{next,1},{u,0});
            if(rb>0)tri(out,a+s*ra,b+s*rb,b+r*rb,material,shade,{next,1},{next,0},{u,0});
        }
    }
    struct Frame {
        Vec3 origin,x,y,z;
        float size;
        Vec3 p(float a,float b,float c)const{return origin+(x*a+y*b+z*c)*size;}
    };
    static void bulb(WorldMesh& out,const Frame& f,Vec3 center,Vec3 radii,Material m){
        // Asymmetric pear, two belts and pole caps rather than a uniformly scaled sphere.
        for(int i=0;i<7;++i){
            auto ring=[&](int k,float y,float radius){
                float t=2*iron::pi*k/7;
                return f.p(center.x+radii.x*radius*std::cos(t),center.y+radii.y*y,
                           center.z+radii.z*radius*std::sin(t));
            };
            auto a=ring(i,-.34f,.77f),b=ring(i+1,-.34f,.77f);
            auto c=ring(i,.38f,1),d=ring(i+1,.38f,1);
            const float shade=.83f+.17f*(i%3)/2;
            const float u=float(i)/7,next=float(i+1)/7,mid=(u+next)*.5f;
            tri(out,f.p(center.x,center.y-radii.y,center.z),a,b,m,shade,{mid,1},{u,.67f},{next,.67f});
            tri(out,a,c,b,m,shade,{u,.67f},{u,.31f},{next,.67f});
            tri(out,b,c,d,m,shade,{next,.67f},{u,.31f},{next,.31f});
            tri(out,c,f.p(center.x,center.y+radii.y,center.z),d,m,shade,{u,.31f},{mid,0},{next,.31f});
        }
    }
    static void drawCore(WorldMesh& out,const Frame& f,Organ organ,int stage,float pulse,float side){
        // Two folds and a dark recess keep the split readable in silhouette and dim light.
        const float g=.67f+.16f*stage;
        bulb(out,f,{0,.01f,.01f},{.49f*g,.64f,.19f},cut);
        for(int s:{-1,1}){
            tube(out,f.p(s*.12f,-.70f,-.04f),f.p(s*.47f*g,0,.15f),f.size*.095f,f.size*.13f,muscle);
            tube(out,f.p(s*.47f*g,0,.15f),f.p(s*.20f,.63f,0),f.size*.13f,f.size*.03f,tendon);
        }
        // A split mantle, a paired air sac and a visceral coil each occupy a
        // different silhouette; only the ossified species grow a rib ladder.
        if(organ==Organ::Sail){
            for(int sign:{-1,1}){
                const float k=sign*g;
                const auto hinge=f.p(k*.11f,-.49f,.15f),elbow=f.p(k*.67f,.04f,.23f);
                const auto point=f.p(k*(.28f+.12f*stage),.61f,.30f+.07f*stage);
                tri(out,hinge,elbow,point,membrane);
                tri(out,hinge,point,f.p(k*.10f,.14f,.36f),muscle);
                tube(out,hinge,elbow,f.size*.066f,f.size*.034f,tendon);
                tube(out,elbow,point,f.size*.047f,f.size*.009f,ivory);
                tube(out,hinge,point,f.size*.036f,f.size*.012f,tendon);
            }
            bulb(out,f,{0,-.19f,.27f},{.13f,.28f+stage*.04f,.13f},pearl);
            return;
        }
        if(organ==Organ::Bellows || organ==Organ::Bloom){
            for(int sign:{-1,1}){
                bulb(out,f,{sign*.21f,sign*.083f,.20f},{.245f+pulse*.02f,.40f+stage*.047f,.245f},muscle);
                for(int j=0;j<(stage?3:2);++j){
                    const float y=.29f-j*.22f;
                    tube(out,f.p(sign*.07f,y+.07f,.42f),f.p(sign*.37f,y-.09f,.27f),
                         f.size*.043f,f.size*.017f,organ==Organ::Bloom?pearl:tendon);
                }
            }
            tube(out,f.p(0,.55f,.12f),f.p(side*.13f,-.28f,.36f),f.size*.085f,f.size*.043f,bone);
            return;
        }
        if(organ==Organ::Siphon){
            Vec3 prev=f.p(0,.44f,.22f);
            for(int i=1;i<=12;++i){
                float t=i/12.f,angle=t*iron::pi*3.35f;
                auto next=f.p(std::sin(angle)*.29f*g,.44f-.91f*t,
                              .20f+std::cos(angle)*.13f+t*.18f);
                tube(out,prev,next,f.size*(.102f+.014f*pulse),f.size*.106f,i%4?muscle:tendon);
                prev=next;
            }
            return;
        }
        const int count=stage==0?2:4;
        for(int i=0;i<count;++i){
            const float y=.42f-.24f*i;
            for(int s:{-1,1}){
                const auto root=f.p(s*(.45f+.03f*i)*g,y,0);
                const auto arch=f.p(s*.39f*g,y+.10f,.25f+.05f*i);
                const auto tip=f.p(s*(.10f+.033f*i)*g,y-.07f,.24f+(stage>1?.15f:0));
                tube(out,root,arch,f.size*.087f,f.size*.065f,bone);
                tube(out,arch,tip,f.size*.065f,f.size*.015f,ivory);
            }
        }
        if(stage>0){
            bulb(out,f,{side*.085f,-.13f,.29f},{.22f+pulse*.032f,.34f,.18f+pulse*.034f},muscle);
            tube(out,f.p(0,.35f,.25f),f.p(side*.09f,-.19f,.46f),f.size*.043f,f.size*.025f,pearl);
        }
    }
    static void drawWeapon(WorldMesh& out,const Frame& f,Organ form,float spread,float beat){
        const float s=f.size;
        auto rod=[&](Vec3 a,Vec3 b,float r,float end,Material m){
            tube(out,f.p(a.x,a.y,a.z),f.p(b.x,b.y,b.z),s*r,s*end,m);
        };
        switch(form){
        case Organ::Mandible:
            for(int sign:{-1,1}){
                float k=sign;
                rod({k*.10f,0,0},{k*.47f,.05f,.38f},.19f,.15f,muscle);
                rod({k*.47f,.05f,.38f},{k*(.35f+.28f*spread),.30f,.90f+spread*.5f},.15f,.027f,bone);
                for(int j=0;j<3;++j)rod({k*.44f,.09f,.45f+j*.13f},{k*.24f,.23f,.54f+j*.13f},.056f,0,ivory);
            }
            break;
        case Organ::Bellows:
            for(int sign:{-1,1}){
                bulb(out,f,{sign*.29f,-.02f,.25f},{.32f,.40f+beat*.09f,.39f},muscle);
                for(int j=0;j<3;++j)
                    rod({sign*.13f,.23f-j*.16f,.42f},{sign*.46f,.12f-j*.11f,.46f},.049f,.021f,tendon);
            }
            rod({0,.14f,.28f},{0,.08f,.81f+spread*.46f},.21f,.095f,pearl);
            rod({0,.08f,.77f+spread*.46f},{0,.1f,1.05f+spread*.55f},.13f,.18f,cut);
            break;
        case Organ::Lancet:
            rod({0,0,-.14f},{.07f,.25f,.42f},.18f,.16f,muscle);
            rod({.07f,.25f,.42f},{.24f,.22f,1.12f+spread*.54f},.13f,.043f,bone);
            rod({.24f,.22f,1.12f+spread*.54f},{.10f,-.08f,1.46f+spread*.58f},.075f,0,ivory);
            for(int j=0;j<3;++j)rod({.11f,.24f,.56f+j*.13f},{.08f,.42f,.40f+j*.13f},.055f,0,tendon);
            break;
        case Organ::Crown:
            bulb(out,f,{0,.04f,.32f},{.29f,.28f,.32f},muscle);
            for(int i=0;i<5;++i){
                const float t=(i-2)*.49f,a=std::sin(t),b=std::cos(t);
                rod({a*.13f,.03f,.36f},{a*.55f,.26f+b*.16f,.66f},.09f,.064f,bone);
                rod({a*.55f,.26f+b*.16f,.66f},{a*(.72f+.18f*spread),.16f+b*.20f,1.06f+spread*.58f},.064f,0,ivory);
            }
            break;
        case Organ::Siphon:{
            Vec3 prev{0,0,-.1f};
            for(int i=1;i<=7;++i){
                float t=i/7.f;
                Vec3 next{std::sin(t*6.2f+beat*.25f)*(.35f-.12f*spread),-std::sin(t*3.f)*.43f,
                          t*(1.28f+.84f*spread)};
                rod(prev,next,.145f-.049f*(t-1/7.f),.145f-.049f*t,i%2?tendon:muscle);
                prev=next;
            }
            rod(prev,prev+Vec3{0,.10f,.27f},.10f,.18f,cut);break;
        }
        case Organ::Harp:
            for(int i=0;i<4;++i){
                const float x=(i-1.5f)*.2f;
                rod({0,0,0},{x*1.5f,.13f+std::abs(x),.43f},.082f,.074f,bone);
                rod({x*1.5f,.13f+std::abs(x),.43f},{x*1.95f,.52f+2*x,.96f+spread*.5f},.074f,0,ivory);
                if(i<3)rod({x*1.69f,.30f+x,.7f},{(x+.2f)*1.69f,.35f+x,.71f},.033f,.026f,muscle);
            }
            break;
        case Organ::Bloom:
            for(int i=0;i<5;++i){
                float t=i*2*iron::pi/5,c=std::cos(t),d=std::sin(t);
                Vec3 a{c*.20f,d*.20f,.15f},b{c*.54f-d*.19f,d*.54f+c*.19f,.6f},
                     e{c*(.47f+.18f*spread),d*(.47f+.18f*spread),1.04f+.3f*spread};
                rod(a,b,.17f,.12f,muscle);rod(b,e,.12f,.023f,tendon);
                rod(b,{b.x*.71f,b.y*.71f,b.z+.19f},.045f,0,ivory);
            }
            bulb(out,f,{0,0,.45f},{.20f,.20f,.28f},pearl);break;
        case Organ::Sail:{
            auto a=f.p(-.04f,0,.04f);
            for(int i=0;i<4;++i){
                float t=i/3.f;
                auto b=f.p(.21f+.76f*t,.52f-t*.69f,1.1f-t*.55f+spread*.41f);
                auto c=f.p(.21f+.76f*(t-.29f),.50f-(t-.29f)*.69f,1.05f-(t-.29f)*.55f+spread*.41f);
                if(i)tri(out,a,b,c,membrane,.70f+.07f*i);
                tube(out,a,b,.062f*s,.010f*s,bone);
            }
            break;
        }}
    }

public:
    explicit InjuryArt(const std::filesystem::path& root){
        static const std::map<std::string,Organ> forms{{"mandible",Organ::Mandible},{"bellows",Organ::Bellows},
            {"lancet",Organ::Lancet},{"crown",Organ::Crown},{"siphon",Organ::Siphon},{"harp",Organ::Harp},
            {"bloom",Organ::Bloom},{"sail",Organ::Sail}};
        const auto doc=Json::parse(std::ifstream(root/"combat/anatomy.json"));
        for(const auto& [name,d]:doc.items()){
            Anatomy a{forms.at(d.at("form")),d.at("corners"),d.at("core"),d.at("weapon"),d.at("stump"),d.at("wound"),
                d.at("size"),d.at("side"),d.at("height"),d.at("runs")};
            if(a.corners%3 || std::max({a.core,a.weapon,a.stump,a.wound})>=a.corners || a.runs.empty())
                throw std::runtime_error("Invalid anatomical sockets for "+name);
            size_t previous=0;
            for(auto [first,count]:a.runs){
                if(first<previous || !count || first+count>a.corners/3)throw std::runtime_error("Invalid severance range for "+name);
                previous=first+count;
            }
            roster.emplace(name,std::move(a));
        }
    }

    void apply(WorldMesh& batch,size_t start,const std::string& slug,Pose pose,int stage,double seconds,
               float attackReach=0,const Pose* severedAt=nullptr) const {
        const Anatomy& a=roster.at(slug);
        if(batch.size()-start!=a.corners)throw std::runtime_error("Anatomy GLB topology mismatch for "+slug);
        stage=std::clamp(stage,0,4);
        const float phase=std::fmod(std::max(0.,seconds),300.)*3.1f;
        auto at=[&](size_t i){return batch[start+i].position;};
        Vec3 up{0,1,0},side=iron::rotate(pose.q,{1,0,0}),forward=iron::rotate(pose.q,{0,0,1});
        const auto stump=at(a.stump);
        auto core=at(a.core),emitter=at(a.weapon),wound=at(a.wound);
        // Move the actual textured section clear of the body. Put the lowest
        // surface of the separated piece on the recorded severance floor.
        if(stage>=3){
            for(auto [first,count]:a.runs)
                if(a.weapon/3>=first && a.weapon/3<first+count)emitter=wound;
            const Pose deposit=severedAt?*severedAt:pose;
            const auto turn=iron::compose(deposit.q,iron::compose(iron::angles(.35f,.53f,1.23f),hands::inverse(pose.q)));
            const auto landing=hands::apply(deposit,{a.side*a.size*2.25f,0,a.size*.76f});
            float floor=std::numeric_limits<float>::max();
            for(auto [first,count]:a.runs)for(size_t i=first*3;i<(first+count)*3;++i){
                auto& p=batch[start+i].position;
                p=landing+iron::rotate(turn,p-stump);floor=std::min(floor,p.y);
            }
            for(auto [first,count]:a.runs)for(size_t i=first*3;i<(first+count)*3;++i)
                batch[start+i].position.y+=landing.y-floor+.002f;
        }
        // Roll the carcass onto a side and ground the surviving mesh. Detached
        // triangles keep their distinct landing and are excluded from the tilt.
        if(stage==4){
            auto turn=iron::compose(pose.q,iron::compose(iron::angles(.08f,.18f,1.24f*a.side),hands::inverse(pose.q)));
            auto rotatePoint=[&](Vec3 p){return pose.p+iron::rotate(turn,p-pose.p);};
            auto attached=[&](auto visit){
                size_t i=0;
                for(auto [first,count]:a.runs){
                    while(i<first*3)visit(batch[start+i++].position);
                    i=(first+count)*3;
                }
                while(i<a.corners)visit(batch[start+i++].position);
            };
            float low=std::numeric_limits<float>::max();
            attached([&](Vec3& p){p=rotatePoint(p);low=std::min(low,p.y);});
            const Vec3 lift{0,pose.p.y-low,0};
            auto settle=[&](Vec3 p){
                p=p+lift;
                p.y=pose.p.y+(p.y-pose.p.y)*.58f;
                return p;
            };
            attached([&](Vec3& p){p=settle(p);});
            core=settle(rotatePoint(core));emitter=settle(rotatePoint(emitter));wound=settle(rotatePoint(wound));
            up=iron::rotate(turn,up);side=iron::rotate(turn,side);forward=iron::rotate(turn,forward);
        }
        Frame chest{core,side,up,forward,a.size};
        const float pulse=stage==4?0:std::sin(phase);
        drawCore(batch,chest,a.organ,stage,pulse,a.side);
        Frame weapon{emitter,side,up,forward,a.size*(stage<2?.51f:.99f)};
        drawWeapon(batch,weapon,a.organ,std::clamp(attackReach,0.f,1.f)+(stage>=2?.28f:0),pulse);
        if(stage>=3){
            Frame torn{wound,side,up,forward,a.size};
            bulb(batch,torn,{0,0,0},{.21f,.16f,.20f},cut);
            tube(batch,wound,torn.p(a.side*.27f,-.14f,.15f),a.size*.13f,a.size*.069f,bone);
            tube(batch,wound,torn.p(-a.side*.11f,-.39f,.20f),a.size*.068f,a.size*.012f,tendon);
        }
        if(stage<1)return;
        // A falling strand, heavy drops, a broad floor pool and a few separated
        // satellite spatters. Geometry stays opaque for the standalone renderer.
        auto lip=chest.p(a.side*.18f,-.33f,.33f);
        auto ground=lip;ground.y=pose.p.y+.0045f;
        const float stream=std::max(0.f,lip.y-ground.y);
        if(stage<4 && stream>.02f){
            auto trail=lip+Vec3{a.side*.025f,-stream*.42f,0};
            tube(batch,lip,trail,a.size*(.024f+.008f*stage),a.size*.010f,fluid,4);
            for(int i=0;i<stage+1;++i){
                float t=std::fmod(phase*.36f+i*.29f,1.f);
                auto drop=trail+(ground-trail)*(t*t);
                tube(batch,drop,drop+Vec3{0,a.size*.10f,0},a.size*.032f,a.size*.004f,shine,4);
            }
        }
        const float radius=a.size*(.34f+stage*.23f);
        const auto sx=iron::rotate(pose.q,{1,0,0}),sz=iron::rotate(pose.q,{0,0,1});
        auto pool=[&](Vec3 centre,float r,int n){
            auto rim=[&](int j){float t=2*iron::pi*(j%n)/n;
                float k=r*(.91f+.14f*std::sin(3*t+.33f)+.11f*std::cos(5*t+.21f));
                return centre+sx*(std::cos(t)*k)+sz*(std::sin(t)*k*.71f);};
            for(int j=0;j<n;++j)tri(batch,centre,rim(j+1),rim(j),j==2?shine:fluid);
        };
        pool(ground,radius,11);
        if(stage>=3){
            const float size=a.size*(stage==4?.93f:.73f);
            Frame spill{ground,sx,{0,1,0},sz,size};
            auto last=spill.p(-a.side*.17f,.07f,.09f);
            for(int j=1;j<=9;++j){
                const float t=j/9.f;
                auto next=spill.p(a.side*(t*.95f+std::sin(t*9.f)*.23f),
                    .10f+std::sin(t*iron::pi)*.14f,.18f+std::sin(t*8.f)*.20f);
                tube(batch,last,next,size*.097f,size*(.10f-.052f*t),j%3?muscle:tendon);
                last=next;
            }
            if(stage==4)bulb(batch,spill,{a.side*.77f,.15f,.02f},{.29f,.16f,.21f},muscle);
        }
        for(int i=0;i<stage;++i)pool(ground+sx*(radius*(.66f+.21f*i))+sz*(radius*(i%2?.53f:-.41f)),radius*(.25f-.036f*i),6);
    }
};
}
