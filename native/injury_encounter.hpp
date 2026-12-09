#pragma once
#include "combat_recipes.hpp"

namespace vesper::vr {
inline int injuryStage(int health,int maximum){
    if(health<=0)return 4;
    if(4*health<=maximum)return 3;
    if(2*health<=maximum)return 2;
    return 4*health<=3*maximum?1:0;
}

struct ResidentWound {
    int health;
    float x,z,yaw;
    std::optional<Pose> severedAt;
};
struct OrganBolt {
    Vec3 from,to,position;
    float delay,duration,age,radius;
    bool marked,counter;
    uint64_t contact;
    DamageType element=DamageType::Physical;
    float power=12.f;
};
struct DodgeLean {
    static constexpr float clearance=.16f;
    Vec3 origin{},axis{1,0,0};
    float progress=0;
    void begin(Vec3 stageHead,Vec3 stageRight){
        origin=stageHead;progress=0;
        stageRight.y=0;
        axis=iron::unit(stageRight,{1,0,0});
    }
    void sample(Vec3 stageHead){
        if(std::abs(progress)>=1.f)return; // A quick return from a successful lean keeps the dodge.
        progress=std::clamp(iron::dot(stageHead-origin,axis)/clearance,-1.f,1.f);
    }
    bool clear()const{return std::abs(progress)>=1.f;}
};
// A single resident owns one attack clock. Lock the direction before the release;
// walking out of the committed line really avoids the hit.
struct InjuryAttack {
    double seconds=-1;
    float rest=1.3f;
    float rate=1.f; // Authored clip time advanced per real second.
    bool counter=false, released=false, locked=false, meleeResolved=false, blocked=false;
    int damage=0;
    DamageType element=DamageType::Physical;
    Vec3 aim{},safeLane{};
    float patternSide=1;
    DodgeLean dodge;
    // Remember blades/guards presented just before impact independently per hand.
    std::array<uint64_t,2> preparedWeapon{0,0};
    std::array<float,2> preparedGuardHeld{0.f,0.f};
    bool guardAligned=false;
    uint64_t serial=0;
    std::vector<OrganBolt> bolts;
    void interrupt(){
        preparedWeapon={0,0};preparedGuardHeld={0.f,0.f};guardAligned=false;
        seconds=-1;rest=1.3f;rate=1.f;released=false;locked=false;meleeResolved=false;blocked=false;bolts.clear();
    }
};
struct FluidDrop {Vec3 position,velocity;float floor,life,radius,angle;bool settled=false;};
class WoundSpray {
    std::vector<FluidDrop> drops;
    unsigned serial=0;
public:
    void clear(){drops.clear();}
    void burst(Vec3 origin,Vec3 direction,float floor,int severity,AttackDynamics impact={}){
        const auto axis=length(direction)>.001f?iron::unit(direction):Vec3{};
        for(int n=0;n<5+severity*3;++n){
            const float a=(serial++%977)*2.39996f;
            const float spread=.18f+.08f*(serial%7);
            Vec3 v{std::cos(a)*spread,.22f+.12f*(serial%8),std::sin(a)*spread};
            if(drops.size()==96)drops.erase(drops.begin());
            drops.push_back({origin,(v+axis*.55f)*impact.scatter(),floor,
                (1.65f+.17f*(serial%5))*impact.persistence(),
                (.013f+.003f*(serial%4))*impact.width(),a});
        }
    }
    void step(float dt){
        for(auto& d:drops){
            d.life-=dt;
            if(d.settled)continue;
            d.velocity.y-=4.8f*dt; d.position=d.position+d.velocity*dt;
            if(d.position.y<=d.floor+.008f){d.position.y=d.floor+.008f;d.settled=true;}
        }
        std::erase_if(drops,[](const auto& d){return d.life<=0;});
    }
    void draw(WorldMesh& mesh,Pose head={})const{
        for(const auto& d:drops){
            const float r=d.radius*std::clamp(d.life*3,.08f,1.f);
            Vec3 axis,width;
            if(d.settled){
                axis={r*2.6f*std::cos(d.angle),0,r*2.6f*std::sin(d.angle)};
                width={-.55f*axis.z,0,.55f*axis.x};
            }else{
                const auto view=iron::unit(head.p-d.position,{0,0,1});
                const auto tangent=d.velocity-view*iron::dot(d.velocity,view);
                const auto horizontal=iron::unit(iron::cross({0,1,0},view),{1,0,0});
                axis=iron::unit(tangent,iron::cross(view,horizontal));
                width=iron::cross(axis,view)*r;
                axis=axis*(r*std::clamp(1.6f+length(tangent),1.6f,4.5f));
            }
            const auto tip=d.position+axis,tail=d.position-axis*1.35f;
            const Vec3 dark{.24f,.012f,.037f},red{.65f,.04f,.075f},gleam{.98f,.34f,.29f};
            mesh.push_back({tail,dark});
            mesh.push_back({d.position+width,d.settled?dark:red});
            mesh.push_back({tip,d.settled?red:gleam});
            mesh.push_back({tail,dark});
            mesh.push_back({tip,d.settled?red:gleam});
            mesh.push_back({d.position-width,dark});
        }
    }
};
}
