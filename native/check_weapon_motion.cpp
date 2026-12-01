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
            require(motion.hasClip(asset,"breech_open") && motion.hasClip(asset,"rearm"),key+" missing pistol mechanisms");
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
    // Actual fitted pistols: index the physical rotor once around the
    // authored pivot; the carriage must move independently while opening.
    for(const auto& [key,cap]:std::vector<std::pair<std::string,int>>{
        {"condemned_visage",4},{"pilgrims_compass",5},{"baroness_glass",6},
        {"sigil_fingers",8},{"borrowed_minute",10},{"vesper_bellows",12}}){
        const auto& w=profiles.at("weapons").at(key);const auto asset=w.at("asset").get<std::string>();
        const auto& p=w.at("contacts").at("cylinderPivot");const Vec3 pivot{p[0],p[1],p[2]};
        WorldMesh raw;art.draw(raw,asset,{});require(!raw.empty(),key+" missing fitted mesh");
        const auto& joints=motion.cornerJoints(asset);require(joints.size()==raw.size(),key+" cooked joint topology mismatch");
        float minX=100,maxX=-100,minZ=100,maxZ=-100;size_t cradleCount=0,guideCount=0;
        for(size_t i=0;i<raw.size();++i){
            if(joints[i]==2){const auto p=raw[i].position;++cradleCount;minX=std::min(minX,p.x);maxX=std::max(maxX,p.x);minZ=std::min(minZ,p.z);maxZ=std::max(maxZ,p.z);}
            if(joints[i]==5)++guideCount;
        }
        require(cradleCount && guideCount && maxZ-minZ>2*(maxX-minX),key+" cradle must run fore-aft rather than sideways");
        float restAnchor=100;for(size_t i=0;i<raw.size();++i)if(joints[i]==5)restAnchor=std::min(restAnchor,raw[i].position.x);
        for(float fraction:{0.f,.5f,1.f}){
            auto posed=raw;motion.apply(posed,0,asset,"",0,{},0,cap,pivot,fraction,-1.f);
            float anchor=100,guideEnd=-100,cradleEnd=-100;
            for(size_t i=0;i<raw.size();++i){
                if(joints[i]==5){
                    anchor=std::min(anchor,posed[i].position.x);guideEnd=std::max(guideEnd,posed[i].position.x);
                    if(raw[i].position.x<restAnchor+.0001f)require(iron::length(posed[i].position-raw[i].position)<.001f,key+" guide receiver end drifted");
                }
                if(joints[i]==2 && raw[i].position.z>maxZ-.004f)cradleEnd=std::max(cradleEnd,posed[i].position.x);
            }
            float nearest=100;
            for(size_t i=0;i<raw.size();++i)if(joints[i]==5 && posed[i].position.x>guideEnd-.002f)
                for(size_t j=0;j<raw.size();++j)if(joints[j]==2 && raw[j].position.z>maxZ-.004f)
                    nearest=std::min(nearest,iron::length(posed[i].position-posed[j].position));
            require(std::abs(anchor)<.003f && std::abs(cradleEnd-guideEnd)<.006f && nearest<.010f,key+" guide must stay anchored and connected to cradle");
        }

        auto opened=raw,indexed=raw,openedIndexed=raw,wrapped=raw,half=raw,rearming=raw;
        motion.apply(opened,0,asset,"",0,{},0,cap,pivot,1.f,-1.f);
        motion.apply(indexed,0,asset,"",0,{},1,cap,pivot,0.f,-1.f);
        motion.apply(openedIndexed,0,asset,"",0,{},1,cap,pivot,1.f,-1.f);
        motion.apply(wrapped,0,asset,"",0,{},cap,cap,pivot,0.f,-1.f);
        motion.apply(half,0,asset,"",0,{},.5f,cap,pivot,0.f,-1.f);
        motion.apply(rearming,0,asset,"rearm",motion.duration(asset,"rearm")*.5f,{},.5f,cap,pivot,0.f,-1.f);
        size_t rotor=0,carriage=0,fixed=0;const auto q=vesper::hands::axisAngle({0,0,1},-2*iron::pi/cap);
        for(size_t i=0;i<raw.size();++i){
            const float shift=iron::length(opened[i].position-raw[i].position);
            const float turn=iron::length(indexed[i].position-raw[i].position);
            require(iron::length(wrapped[i].position-raw[i].position)<.0001f,key+" index does not wrap");
            if(turn>.0001f){
                ++rotor;require(iron::length(indexed[i].position-(pivot+iron::rotate(q,raw[i].position-pivot)))<.0001f,key+" rotor index/pivot mismatch");
                const auto halfTurn=vesper::hands::axisAngle({0,0,1},-iron::pi/cap);
                require(iron::length(half[i].position-(pivot+iron::rotate(halfTurn,raw[i].position-pivot)))<.0001f,key+" rotor did not move smoothly at mid-cock");
                require(iron::length(rearming[i].position-half[i].position)<.0001f,key+" rearm double-applied cylinder motion");
                require(iron::length((openedIndexed[i].position-indexed[i].position)-(opened[i].position-raw[i].position))<.0001f,key+" indexed opening mismatches rotor travel");
            }else if(shift>.0001f)++carriage;else ++fixed;
        }
        require(rotor && carriage && fixed,key+" missing independent rotor, carriage or receiver");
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
