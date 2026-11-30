#include "weapon_motion.hpp"
#include <nlohmann/json.hpp>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace vesper::vr;
static void require(bool ok,const std::string& message){if(!ok)throw std::runtime_error(message);}
int main(int argc,char** argv){
    if(argc!=2)throw std::runtime_error("expected asset root");
    const std::filesystem::path root=argv[1];
    ControlsArt art(root);WeaponMotion motion(root);
    const auto profiles=nlohmann::json::parse(std::ifstream(root/"combat/player-weapons.json"));
    for(const auto& [key,weapon]:profiles.at("weapons").items()){
        const auto asset=weapon.at("asset").get<std::string>();
        if(weapon.at("family")=="pistol"){
            const auto right=motion.cylinderTravel(asset,1,1);
            const auto left=motion.cylinderTravel(asset,0,1);
            require(right.x<-.07f && right.y<-.04f && std::abs(right.x+left.x)<.00001f &&
                    std::abs(right.y-left.y)<.00001f && iron::length(motion.cylinderTravel(asset,1,0))<.0001f,
                    key+" invalid left/right breech poses");
            const auto latch=motion.cylinderTravel(asset,1,.1f);
            require(std::abs(latch.x)<.001f && latch.z>.002f,key+" missing initial unlatching motion");
        }
        const auto label=weapon.at("role")=="ranged"?"fire":"strike";
        const float duration=motion.duration(asset,label);
        require(duration>.1f,key+" missing authored action");
        WorldMesh rest;art.draw(rest,asset,{});
        auto first=rest,peak=rest;
        motion.apply(first,0,asset,label,0,{});
        motion.apply(peak,0,asset,label,duration*.35f,{});
        size_t fixed=0,moved=0;
        for(size_t i=0;i<rest.size();++i){
            const auto start=iron::length(first[i].position-rest[i].position);
            const auto change=iron::length(peak[i].position-first[i].position);
            require(start<.002f,key+" animation does not start at its bind mesh");
            if(change<.00001f)++fixed;
            if(change>.0002f)++moved;
        }
        require(fixed && moved,key+" action lacks both fixed grip and moving parts");
    }
    // Manual breech travel must work alone and add exactly once on a clip.
    {
        const std::string sigil="assets/weapons/sigil_fingers.glb";
        ControlsArt hdArt(root/"hd");WeaponMotion hdMotion(root/"hd");
        require(hdMotion.hasClip(sigil,"breech_open") && hdMotion.hasClip(sigil,"rearm"),"HD Sigil clips absent");
        WorldMesh raw;hdArt.draw(raw,sigil,{});require(!raw.empty(),"HD Sigil mesh absent");
        auto stepMask=raw;hdMotion.applyCylinderIndex(stepMask,0,sigil,1);
        size_t indexedVertices=0;
        for(size_t i=0;i<raw.size();++i)
            if(iron::length(stepMask[i].position-raw[i].position)>.0001f)++indexedVertices;
        require(indexedVertices>0,"HD Sigil index moves no vertices");
        for(int index=0;index<6;++index){
            auto initial=raw,finished=raw,next=raw,opened=raw;
            hdMotion.applyCylinderIndex(initial,0,sigil,index);
            hdMotion.applyCylinderIndex(finished,0,sigil,index);
            hdMotion.applyLayers(finished,0,sigil,{{"rearm",1.f}},true,true);
            hdMotion.applyCylinderIndex(next,0,sigil,(index+1)%6);
            hdMotion.applyCylinderIndex(opened,0,sigil,index);
            hdMotion.applyLayers(opened,0,sigil,{{"breech_open",1.f}},true,false);
            size_t cylinder=0;float worst=0;
            for(size_t i=0;i<raw.size();++i){
                if(iron::length(stepMask[i].position-raw[i].position)>.0001f)
                    worst=std::max(worst,iron::length(finished[i].position-next[i].position));
                if(iron::length(opened[i].position-initial[i].position)>.001f){
                    ++cylinder;require(iron::length(opened[i].position-hdMotion.cylinderPoint(sigil,1.f,raw[i].position,index))<.0001f,"Sigil open point disagrees with actual posed mesh");
                }
            }
            require(cylinder>0,"HD Sigil open clip moves no vertices");
            require(worst<.001f,"HD Sigil index changes at rearm completion");
        }
    }
    const std::string pistol="assets/weapons/baroness_glass.glb";
    const Vec3 travel{.038f,-.015f,0};
    WorldMesh raw,staticOpen;
    art.draw(raw,pistol,{});
    art.draw(staticOpen,pistol,{},1,false,100,travel);
    auto open=raw;
    motion.apply(open,0,pistol,"",0,travel);
    size_t movedCylinder=0;
    for(size_t i=0;i<raw.size();++i){
        require(iron::length(open[i].position-staticOpen[i].position)<.00001f,
                "idle cylinder travel disagrees with resting draw");
        if(iron::length(open[i].position-raw[i].position)>.0001f)++movedCylinder;
    }
    require(movedCylinder>0 && movedCylinder<raw.size(),"manual cylinder did not move separately");
    auto animated=raw,animatedOpen=raw;
    motion.apply(animated,0,pistol,"fire",.1f,{});
    motion.apply(animatedOpen,0,pistol,"fire",.1f,travel);
    for(size_t i=0;i<raw.size();++i){
        const auto expected=staticOpen[i].position-raw[i].position;
        require(iron::length(animatedOpen[i].position-animated[i].position-expected)<.00001f,
                "animation changed or doubled manual cylinder travel");
    }
    for(const auto* kind:{"plain","heavy","cinder","bile","aether"}){
        WorldMesh round;
        const auto asset=std::string("player/round-")+kind+".glb";
        art.draw(round,asset,{});
        require(round.size()>=36 && round.size()<=3*320,asset+" missing hand-sized cartridge art");
    }
    WorldMesh phial;art.draw(phial,"assets/mercy_phial.glb",{},1,false,100,{},true);
    size_t stopper=0,body=0;
    for(const auto& v:phial){if(v.textured==9)++stopper;else ++body;}
    require(stopper && body,"phial needs separately marked stopper and body");
    WorldMesh normal;art.draw(normal,"assets/mercy_phial.glb",{});
    for(const auto& v:normal)require(v.textured!=9,"stopper marker leaked into normal material");
    const float height=art.height("assets/items/pilgrim_lantern.glb");
    require(height>.20f && height<.27f,"lantern no longer has authored metre scale");
    std::cout<<"65 weapon actions and held supply markers verified\n";
}
