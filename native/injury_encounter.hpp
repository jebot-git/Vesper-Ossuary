#pragma once
#include "controls_art.hpp"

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
};
// A single resident owns one attack clock. Lock the direction before the release;
// walking out of the committed line really avoids the hit.
struct InjuryAttack {
    double seconds=-1;
    float rest=1.3f;
    bool counter=false, released=false, locked=false, meleeResolved=false, blocked=false;
    Vec3 aim{};
    uint64_t serial=0;
    std::vector<OrganBolt> bolts;
    void interrupt(){
        seconds=-1;rest=1.3f;released=false;locked=false;meleeResolved=false;blocked=false;bolts.clear();
    }
};
struct FluidDrop {Vec3 position,velocity;float floor,life;bool settled=false;};
class WoundSpray {
    std::vector<FluidDrop> drops;
    unsigned serial=0;
public:
    void clear(){drops.clear();}
    void burst(Vec3 origin,Vec3 direction,float floor,int severity){
        for(int n=0;n<5+severity*3;++n){
            const float a=(serial++%977)*2.39996f;
            const float spread=.18f+.08f*(serial%7);
            Vec3 v{std::cos(a)*spread,.22f+.12f*(serial%8),std::sin(a)*spread};
            if(drops.size()==96)drops.erase(drops.begin());
            drops.push_back({origin,v+direction*.55f,floor,2.4f+.17f*(serial%5)});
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
    void draw(WorldMesh& mesh)const{
        for(const auto& d:drops){
            const float r=.012f*std::clamp(d.life*3,.15f,1.f);
            const Vec3 shape=d.settled?Vec3{r*3,.003f,r*2}:Vec3{r,r*1.5f,r};
            box(mesh,{},d.position,shape,d.settled?Vec3{.19f,.012f,.025f}:Vec3{.5f,.024f,.052f});
        }
    }
};
}
