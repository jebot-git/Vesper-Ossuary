#pragma once
#include "ranged_workings.hpp"
#include "vr_inventory.hpp"
#include "gothic_label.hpp"

namespace vesper::vr {
// A lever stroke is accepted only while the trigger remains held and the
// chamber is empty. One completed physical out-and-back stroke is permitted
// per trigger hold; release is required before firing the newly chambered round.
struct RifleLeverGesture {
    CockGesture wrist,lever;
    std::optional<Vec3> startRelative;
    iron::Quaternion frame{};
    bool consumed=false;
    bool sample(const Pose& hand,Vec3 head,float dt,bool triggerHeld,bool chambered,
                const std::optional<std::pair<Vec3,Vec3>>& brace,iron::Quaternion orientation){
        if(!triggerHeld || !brace || dt<=0 || dt>.12f){*this={};return false;}
        if(chambered || consumed){wrist={};lever={};startRelative.reset();return false;}
        if(!startRelative){startRelative=hand.p-brace->second;frame=orientation;}
        const auto travel=rotate(hands::inverse(frame),(hand.p-brace->second)-*startRelative);
        const bool physical=lever.work(travel,true,false,.08f);
        const bool angular=wrist.gunHand(hand,head,dt,false);
        if(!physical && !angular)return false;
        wrist={};lever={};startRelative.reset();consumed=true;return true;
    }
    float progress()const{return std::max(wrist.wristTravel,lever.progress);}
};

// Glyphs sit just outside both authored side plaques, with one coloured letter
// per loaded cartridge in firing order. The glyph renderer is emissive.
inline void drawRifleLoads(WorldMesh& mesh,Pose weapon,Vec3 mount,const std::vector<Ammo>& magazine){
    static constexpr std::array<char,5> mark{'P','H','C','B','A'};
    const float spacing=.012f;
    for(float side:{-1.f,1.f}){
        auto face=mount;face.x=side*(std::abs(mount.x)+.002f);
        const auto orientation=iron::compose(weapon.q,hands::axisAngle({0,1,0},-side*iron::pi*.5f));
        const Pose frame{hands::apply(weapon,face),orientation};
        if(magazine.empty())gothicLine(mesh,frame,"0",0,0,.00155f,{.35f,.25f,.17f});
        for(size_t i=0;i<magazine.size();++i){
            const auto type=magazine[i];const char label[2]{mark.at(size_t(type)),0};
            Pose cell=frame;cell.p=hands::apply(frame,{(float(i)-.5f*float(magazine.size()-1))*spacing,0,0});
            gothicLine(mesh,cell,label,0,0,.00155f,loadType(type).colour);
        }
    }
}
}
