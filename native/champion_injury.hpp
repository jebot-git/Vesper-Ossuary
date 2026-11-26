#pragma once
#include "champion.hpp"
#include "xr_hands.hpp"
#include "simulation.hpp"

namespace vesper::injury {
using iron::Vec3;
using iron::WorldMesh;
enum class Stage { Whole, Bruised, Split, Avulsed, Dead };

inline Stage stage(const Champion& champion) {
    if(!champion.alive())return Stage::Dead;
    const float health=float(champion.health.current)/std::max(1,champion.health.maximum);
    if(health<=.25f)return Stage::Avulsed;
    if(health<=.5f || champion.wounded(BodyPart::Arms))return Stage::Split;
    if(health<=.8f || champion.wounded(BodyPart::Body))return Stage::Bruised;
    return Stage::Whole;
}

struct Section {
    int side, joint;
    float along, dorsal, palmHeight, palmWidth;
};
struct ForearmFrame {
    Vec3 elbow, axis, across, up, palm;
    float span;
    ForearmFrame(const hands::Skeleton& rig,int side){
        elbow=rig.rest[side][hands::Forearm];palm=rig.rest[side][hands::Palm];
        auto delta=rig.rest[side][hands::Wrist]-elbow;
        span=length(delta);axis=delta*(1.f/span);
        across=unit(cross(Vec3{0,1,0},axis));up=cross(axis,across);
    }
    Vec3 point(float t,float x,float y)const{return elbow+axis*(t*span)+across*x+up*y;}
    Section section(Vec3 p,int side,int joint) const {
        auto offset=p-elbow;
        return {side,joint,dot(offset,axis)/span,dot(offset,up),p.y-palm.y,p.x-palm.x};
    }
};
enum class Region { Exterior, Bruise, Opening, Detached };
inline Region region(Section s,Stage stage){
    if(stage==Stage::Whole || s.side<0)return Region::Exterior;
    const bool hand=s.joint!=hands::UpperArm && s.joint!=hands::Forearm;
    if(stage>=Stage::Avulsed && s.side==1 &&
       ((s.joint>=hands::RingMid && s.joint<=hands::RingTip) ||
        (s.joint>=hands::LittleProx && s.joint<=hands::LittleTip)))return Region::Opening;
    if(s.side==1 && (s.joint==hands::Palm || s.joint==hands::Wrist) && s.palmHeight>.002f &&
       std::abs(s.palmWidth)<.032f)return stage>=Stage::Avulsed?Region::Opening:Region::Bruise;
    if(stage==Stage::Dead && s.side==1 && (hand || s.along>.751f))return Region::Detached;
    if(hand || s.along<.16f || s.along>.89f)return Region::Exterior;
    if(s.side==0 && stage<Stage::Avulsed)return Region::Exterior;
    if(stage>=Stage::Split && s.dorsal>.013f && s.along<.76f)return Region::Opening;
    return Region::Bruise;
}

// The four tissue materials occupy the unused gutter between the arm and palm tiles.
enum class Tissue { Muscle, Tendon, Bone, Blood };
inline void triangle(WorldMesh& mesh,Vec3 a,Vec3 b,Vec3 c,Tissue tile,Vec3 tint={1,1,1}){
    const float u=(int(tile)*128+2.f)/512;
    mesh.push_back({a,tint,u,255.5f/512,2});
    mesh.push_back({b,tint,u+122.f/512,256.5f/512,2});
    mesh.push_back({c,tint,u+71.f/512,259.5f/512,2});
}
inline void tube(WorldMesh& mesh,Vec3 a,Vec3 b,float r0,float r1,Tissue tile){
    const auto delta=b-a;
    if(length(delta)<.00001f)return;
    auto axis=unit(delta);
    auto x=unit(cross(axis,std::abs(axis.y)<.85f?Vec3{0,1,0}:Vec3{0,0,1}));
    auto y=cross(axis,x);
    constexpr int sides=5;
    Vec3 previous=x;
    for(int i=1;i<=sides;++i){
        const float angle=iron::pi*2*i/sides;
        auto radial=x*std::cos(angle)+y*std::sin(angle);
        triangle(mesh,a+previous*r0,a+radial*r0,b+radial*r1,tile);
        if(r1>0)triangle(mesh,a+previous*r0,b+radial*r1,b+previous*r1,tile);
        previous=radial;
    }
}

// Wound strips follow the posed forearm bone. Drops subsequently point toward world gravity.
inline void exposedArm(WorldMesh& mesh,const hands::Skeleton& rig,const hands::ArmPose& arm,
                       int side,Stage stage,float clock,float floorY){
    if(arm.source==hands::Source::Lost || stage<Stage::Split || (!side && stage<Stage::Avulsed))return;
    const ForearmFrame frame(rig,side);
    const auto at=[&](float t,float x,float h){
        return arm.bones[hands::Forearm].transform(frame.point(t,x,h),frame.elbow);
    };
    const bool severed=stage==Stage::Dead && side==1;
    const float end=severed?.74f:.82f;
    // A trough of dark muscle has a peeled lip on either side. One lip curls outward.
    for(int strip=-2;strip<=2;++strip){
        const float x=strip*.009f;
        auto start=at(.15f+.023f*std::abs(strip),x,.032f);
        auto middle=at(.44f,x*1.2f,.027f+.0017f*strip);
        auto tip=at(end,x*.65f,.023f);
        tube(mesh,start,middle,.007f,.009f,Tissue::Muscle);
        tube(mesh,middle,tip,.009f,.003f,Tissue::Muscle);
    }
    auto lip=at(.46f,.043f,.066f);
    triangle(mesh,at(.19f,.019f,.031f),lip,at(end,.012f,.022f),Tissue::Muscle);
    tube(mesh,at(.17f,-.016f,.037f),at(.52f,-.018f,.036f),.003f,.004f,Tissue::Tendon);
    tube(mesh,at(.52f,-.018f,.036f),at(end,-.011f,.030f),.004f,.002f,Tissue::Tendon);
    if(stage>=Stage::Avulsed){
        const float pulse=.002f*std::sin(clock*5.3f);
        tube(mesh,at(.32f,-.005f,.027f),at(severed?.85f:.72f,-.004f,.032f+pulse),.007f,.004f,Tissue::Bone);
        if(side==1 && !severed){
            for(int finger:{hands::RingMid,hands::LittleProx}){
                const auto first=arm.bones[finger].pose.p;
                const auto next=arm.bones[finger+1].pose.p;
                tube(mesh,first,first+(next-first)*.74f,.006f,.0025f,Tissue::Bone);
            }
        }
    }
    if(severed){
        const auto centre=at(.747f,0,0);
        Vec3 prev=at(.747f,.035f,0);
        for(int i=1;i<=10;++i){
            const float a=i*iron::pi*.2f;
            auto next=at(.747f,.035f*std::cos(a),.033f*std::sin(a));
            triangle(mesh,centre,prev,next,Tissue::Muscle);
            prev=next;
        }
        tube(mesh,at(.73f,.008f,-.008f),at(.87f,.012f,-.009f),.008f,.003f,Tissue::Bone);
        tube(mesh,at(.74f,-.009f,.002f),at(.92f,-.012f,.006f),.006f,.001f,Tissue::Tendon);
    }
    const int streams=stage>=Stage::Avulsed?3:1;
    for(int i=0;i<streams;++i){
        auto root=at(severed?.74f:.29f+i*.13f,-.021f+i*.013f,.024f);
        auto endOfThread=root-Vec3{.002f*i,.033f+.012f*i,0};
        endOfThread.y=std::max(endOfThread.y,floorY);
        if(root.y>floorY)tube(mesh,root,endOfThread,.0039f,.0013f,Tissue::Blood);
        const float phase=std::fmod(clock*1.46f+i*.32f,1.f);
        auto drop=endOfThread-Vec3{0,.49f*phase*phase,0};
        if(drop.y>floorY+.01f)
            tube(mesh,drop,drop-Vec3{0,.006f+phase*.010f,0},.0023f,0,Tissue::Blood);
    }
}

inline void exposedPalm(WorldMesh& mesh,const hands::Skeleton& rig,const hands::ArmPose& arm,float clock){
    if(arm.source==hands::Source::Lost)return;
    const auto palm=rig.rest[1][hands::Palm];
    const auto at=[&](float x,float y,float z){
        return arm.bones[hands::Palm].transform(palm+Vec3{x,y,z},palm);
    };
    // A sleeve of skin splits along the metacarpals, leaving their tendons splayed.
    for(int i=-2;i<=2;++i){
        const auto from=at(i*.006f,.012f,.035f);
        const auto belly=at(i*.009f,.015f,-.001f);
        const auto knuckle=at(i*.0105f,.014f,-.031f+std::abs(i)*.004f);
        tube(mesh,from,belly,.0044f,.007f,Tissue::Muscle);
        tube(mesh,belly,knuckle,.007f,.0038f,Tissue::Muscle);
        if(i%2==0)tube(mesh,at(i*.006f,.018f,.032f),knuckle,.0026f,.0012f,Tissue::Tendon);
    }
    auto flap=at(.038f,.035f,-.018f);
    triangle(mesh,at(.018f,.014f,.030f),flap,at(.020f,.014f,-.026f),Tissue::Muscle);
    auto cut=at(.021f,.018f,-.023f);
    const auto tip=cut-Vec3{.004f,.046f+.004f*std::sin(clock*8),.001f};
    tube(mesh,cut,tip,.003f,.0013f,Tissue::Blood);
}
struct Remains {
    WorldMesh skin,armour;
    Vec3 pivot{};
    float elapsed=0;
    void clear(){skin.clear();armour.clear();elapsed=0;}
    void pool(WorldMesh& mesh,float floorY)const{
        if(skin.empty() || elapsed<.58f)return;
        auto centre=Vec3{pivot.x+.079f,floorY+.003f,pivot.z-.073f};
        const float growth=std::clamp((elapsed-.58f)/1.9f,.01f,1.f);
        Vec3 prev=centre+Vec3{.145f*growth,0,0};
        for(int i=1;i<=18;++i){
            const float a=i*iron::pi/9;
            float ripple=.81f+.19f*std::cos(a*5)+.09f*std::sin(a*3);
            auto next=centre+Vec3{.145f*std::cos(a),0,.094f*std::sin(a)}*(growth*ripple);
            triangle(mesh,centre,prev,next,Tissue::Blood,{.46f,.38f,.43f});
            prev=next;
        }
    }
    void append(WorldMesh& out,const WorldMesh& source,float floorY)const{
        if(source.empty())return;
        const float spin=std::min(elapsed,.52f);
        const auto q=hands::axisAngle({.85f,.18f,-.28f},spin*2.9f);
        auto offset=Vec3{.16f*spin,-4.905f*elapsed*elapsed,-.15f*spin};
        // Both meshes rest on the same plane and keep their capture-time relative position.
        float lowest=pivot.y;
        for(const auto* batch:{&skin,&armour})
            for(const auto& v:*batch)lowest=std::min(lowest,(pivot+rotate(q,v.position-pivot)).y);
        offset.y=std::max(offset.y,floorY+.002f-lowest);
        for(auto v:source){
            v.position=pivot+rotate(q,v.position-pivot)+offset;
            out.push_back(v);
        }
    }
};
} // namespace vesper::injury
