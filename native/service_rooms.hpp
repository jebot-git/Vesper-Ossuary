// Furniture uses the same atlas swatches and world-space mount as its hand contacts.
#pragma once
#include "dungeon_art.hpp"
#include "gothic_label.hpp"

namespace vesper::vr::service {
using dungeon::Service;
inline const char* name(Service type){
    switch(type){
        case Service::Smithy:return "SMITHY";
        case Service::Sewing:return "SEWING ROOM";
        case Service::Dining:return "REFECTORY";
        default:return "";
    }
}
inline void furnish(DungeonArt& art,unsigned used){
    if(!art.service)return;
    using namespace masonry;
    const auto& site=*art.service;
    Workshop w(site.foot,site.inward);
    if(site.kind==Service::Smithy){
        // Narrow waist, flared feet and a tapered horn carry the anvil silhouette.
        w.block({0,.32f,-.17f},{.46f,.32f,.21f},oak);
        for(float y:{.09f,.55f})w.block({0,y,-.17f},{.464f,.028f,.215f},ironwork);
        w.block({.08f,.675f,-.095f},{.23f,.035f,.12f},ironwork);
        w.shaft({.08f,.69f,-.095f},{.08f,.80f,-.095f},.14f,.078f,ironwork,4);
        w.shaft({.08f,.80f,-.095f},{.08f,.87f,-.095f},.078f,.145f,ironwork,4);
        w.block({.08f,.88f,-.095f},{.235f,.029f,.11f},slate);
        w.shaft({.31f,.865f,-.095f},{.48f,.886f,-.095f},.073f,.008f,ironwork,6);
        // The short hand hammer lies on a horseshoe rest beside the working face.
        w.rod({-.28f,.66f,-.10f},{-.28f,.91f,-.10f},.018f,brass);
        w.rod({-.28f,.92f,.036f},{-.28f,.96f,-.19f},.025f,oak);
        w.block({-.28f,.96f,-.19f},{.082f,.043f,.043f},slate);
        for(int i=0;i<6;++i){
            const float x=(i%3-1)*.093f;
            w.shaft({x,1.10f,-.49f+.047f*(i/3)},{x,1.15f,-.49f+.047f*(i/3)},.05f,.029f,
                {Brick,{.83f,.19f,.042f},true},5);
        }
        w.block({0,1.07f,-.48f},{.21f,.026f,.072f},ironwork);
    }else{
        const bool dining=site.kind==Service::Dining;
        w.block({0,.764f,-.223f},{.63f,.035f,.252f},oak);
        for(float x:{-.52f,.52f})for(float z:{-.40f,-.05f}){
            w.shaft({x,.025f,z},{x,.733f,z},.025f,.04f,dining?oak:ironwork,5);
        }
        if(dining){
            w.block({0,.801f,-.22f},{.19f,.003f,.246f},cloth);
            w.shaft({.23f,.804f,-.045f},{.23f,.816f,-.045f},.127f,.145f,pale,10);
            w.hoop({-.25f,.812f,-.064f},{1,0,0},{0,0,1},.086f,.012f,brass,10);
            if(!(used&1)){
                w.shaft({.22f,.818f,-.050f},{.22f,.878f,-.050f},.103f,.084f,{Oak,{.81f,.52f,.24f}},8);
                for(float x:{.182f,.227f,.266f})
                    w.rod({x,.878f,-.094f},{x+.017f,.878f,-.015f},.005f,pale);
            }
            if(!(used&2)){
                w.shaft({-.25f,.804f,-.055f},{-.25f,.83f,-.055f},.047f,.018f,brass,7);
                w.shaft({-.25f,.83f,-.055f},{-.25f,.945f,-.055f},.019f,.059f,brass,8);
                w.shaft({-.25f,.945f,-.055f},{-.25f,.948f,-.055f},.050f,.050f,water,8);
            }
            w.shaft({.39f,.80f,-.34f},{.39f,.99f,-.34f},.079f,.067f,green,8);
            w.shaft({.39f,.99f,-.34f},{.39f,1.05f,-.34f},.067f,.035f,green,8);
        }else{
            // Treadle frame, C-shaped cast-iron arm, drive belt and spoked flywheel.
            w.block({0,.23f,-.16f},{.17f,.020f,.073f},ironwork);
            w.rod({-.45f,.14f,-.20f},{-.23f,.26f,-.17f},.012f,brass);
            w.block({0,.818f,-.13f},{.38f,.018f,.136f},ironwork);
            w.shaft({-.17f,.84f,-.14f},{-.20f,1.12f,-.14f},.103f,.065f,ironwork,8);
            w.rod({-.20f,1.12f,-.14f},{.075f,1.12f,-.14f},.064f,ironwork);
            w.rod({.075f,1.12f,-.14f},{.14f,1.055f,-.14f},.062f,ironwork);
            w.shaft({.14f,1.055f,-.14f},{.14f,.932f,-.14f},.053f,.024f,ironwork,6);
            w.rod({.14f,.935f,-.14f},{.14f,.842f,-.14f},.004f,pale);
            w.rod({-.20f,1.146f,-.082f},{.062f,1.146f,-.082f},.006f,gilding);
            const Vec3 wheel{-.292f,1.055f,-.073f};
            // Angle the hand wheel across the bench so its open spokes can
            // be read from the doorway as well as from the needle plate.
            const Vec3 spoke{.68f,0,.733f};
            w.hoop(wheel,spoke,up,.117f,.016f,brass,14);
            for(int i=0;i<6;++i){
                const float a=2*pi*i/6;
                w.rod(wheel,wheel+up*(.104f*std::sin(a))+spoke*(.104f*std::cos(a)),.005f,ironwork);
            }
            w.rod(wheel+Vec3{0,.02f,.113f},{-.32f,.245f,-.05f},.005f,soot);
            w.rod(wheel+Vec3{0,-.02f,-.113f},{-.32f,.242f,-.17f},.005f,soot);
            w.quad({.06f,.838f,-.06f},{.25f,.838f,-.08f},{.27f,.838f,.012f},{.10f,.838f,.019f},cloth);
            w.quad({.10f,.838f,.019f},{.27f,.838f,.012f},{.26f,.72f,.031f},{.12f,.70f,.036f},cloth);
            w.shaft({-.11f,1.17f,-.14f},{-.11f,1.244f,-.14f},.026f,.027f,cloth,7);
        }
    }
    auto props=w.take();
    art.mesh.insert(art.mesh.end(),props.mesh.begin(),props.mesh.end());
    const Pose plaque{site.point(0,1.57f,-.57f),iron::angles(std::atan2(site.inward.x,site.inward.z))};
    gothicLine(art.mesh,plaque,name(site.kind),0,.018f,.005f);
    const char* instruction=site.kind==Service::Dining?"TAKE A SERVING":site.kind==Service::Smithy?"REST BLADE   GRIP HAMMER":"REST ARMOUR   GRIP WHEEL";
    gothicLine(art.mesh,plaque,instruction,-.102f,.018f,.00275f);
}
// A handful of depth-tested flecks share the selected shaft and eye orientation
// across both views. The room's window light controls their brightness.
inline void drawDust(iron::WorldMesh& mesh,const DungeonLighting& light,const dungeon::DungeonRoom& room,
                     hands::Pose eye){
    if(light.shaft<0 || light.fogDensity<.005f)return;
    const auto& source=light.points[light.shaft];
    const auto axis=iron::unit(source.direction+iron::Vec3{0,-.46f,0});
    const iron::Vec3 side=iron::unit({axis.z,0,-axis.x});
    const auto up=iron::cross(side,axis);
    const auto rightEye=iron::rotate(eye.q,{1,0,0}),upEye=iron::rotate(eye.q,{0,1,0});
    const float t=float(std::fmod(light.seconds,2.0*iron::pi/.19))*.19f;
    const auto colour=source.color*(.37f*std::clamp(light.fogDensity*14.f,.35f,1.f));
    for(unsigned i=0;i<9;++i){
        const float phase=t+2.39996f*i;
        const auto pos=source.position+axis*(.49f+.18f*i+.09f*std::sin(phase))
            +side*(.17f*std::sin(2*phase)) +up*(.28f*std::cos(phase));
        if(!room.walkable(pos) || iron::length(pos-eye.p)>4.5f)continue;
        const float size=.0025f+.0011f*(i%3);
        const auto x=rightEye*size,y=upEye*(size*1.28f);
        for(auto corner:{pos-x,pos-y,pos+x,pos-x,pos+x,pos+y})mesh.push_back({corner,colour,0,0,3.f});
    }
}
} // namespace vesper::vr::service
