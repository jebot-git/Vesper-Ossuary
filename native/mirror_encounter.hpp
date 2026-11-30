// A false glass wakes once per run when the player deliberately faces it.
// Light reaches the silver through the same room geometry as resident sight.
#pragma once
#include "dungeon_art.hpp"
#include "controls_art.hpp"

namespace vesper::vr {
inline bool falseGlassRoll(uint32_t seed,int room) {
    return room%7==4 && !dungeon::DungeonLayout::residentRoom(room) &&
        chamberNoise(seed^0x676c6173u,room)%12==0;
}
struct GlassAmbush {
    float gaze=0,warning=0;
    bool step(float dt,const LookingGlass& mirror,const DungeonLighting& lights,const dungeon::DungeonRoom& cell,
              Pose head){
        const auto delta=mirror.center-head.p;
        const float distance=iron::length(delta);
        const bool inView=distance<4.0f && iron::dot(delta,mirror.inward)<-.08f &&
            cell.lineOfSight(head.p,mirror.center+mirror.inward*.08f);
        bool revealed=false;
        for(unsigned i=0;inView && i<lights.count;++i){
            const auto& l=lights.points[i];
            if(l.handKind!=int(LampKind::BlueSalt) && l.handKind!=int(LampKind::WatchBeam))continue;
            if(iron::dot(l.position-mirror.center,mirror.inward)>.015f &&
               lightWeight(l,mirror.center)*lights.transmission(iron::length(l.position-mirror.center))>.17f &&
               cell.lineOfSight(l.position,mirror.center+mirror.inward*.08f)){revealed=true;break;}
        }
        warning=revealed?1.f:std::max(0.f,warning-2.f*dt);
        const bool looking=inView && distance<2.15f &&
            iron::dot(iron::unit(delta),iron::rotate(head.q,{0,0,-1}))>.86f;
        gaze=looking?std::min(1.4f,gaze+dt):std::max(0.f,gaze-2.f*dt);
        return gaze>=1.4f;
    }
};
inline void markFalseGlass(WorldMesh& mesh,const LookingGlass& m,float warning){
    if(warning<=0)return;
    const auto side=Vec3{m.inward.z,0,-m.inward.x};
    auto point=[&](float x,float y){return m.center+m.inward*.012f+side*(x*m.halfWidth)+Vec3{0,y,0};};
    const auto start=mesh.size();
    const Vec3 tint=Vec3{.25f,.96f,.90f}*warning;
    // Asymmetric fractures and two fixed pupils betray the moving reflection.
    rod(mesh,point(-.90f,.50f),point(-.33f,.25f),.008f,tint);
    rod(mesh,point(-.33f,.25f),point(-.47f,.04f),.008f,tint);
    rod(mesh,point(-.47f,.04f),point(.06f,-.26f),.008f,tint);
    for(float x:{-.33f,.33f})rod(mesh,point(x,.18f),point(x,.25f),.014f,tint);
    for(size_t i=start;i<mesh.size();++i)mesh[i].textured=3;
}
}
