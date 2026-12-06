// Time-based traversal hazards, placed on a clear straight stretch of a room.
#pragma once
#include "vector.hpp"
#include <algorithm>
#include <cmath>

namespace vesper::dungeon {
using iron::Vec3;
enum class HazardKind { ShiftingFloor, CrumblingFloor, SwingingBlade, FlameJets, SpikePress, NarrowLedge };
struct Hazard {
    HazardKind kind=HazardKind::SwingingBlade;
    Vec3 center{},forward{};
    float halfWidth=.6f,halfLength=.4f,phase=0;
    bool hasPit()const{
        return kind==HazardKind::ShiftingFloor || kind==HazardKind::CrumblingFloor || kind==HazardKind::NarrowLedge;
    }
    Vec3 right()const{return {forward.z,0,-forward.x};}
    float longitudinal(Vec3 p)const{return (p.x-center.x)*forward.x+(p.z-center.z)*forward.z;}
    float lateral(Vec3 p)const{return (p.x-center.x)*forward.z-(p.z-center.z)*forward.x;}
    bool inside(Vec3 p,float margin=0)const{
        return std::abs(longitudinal(p))<=halfLength+margin && std::abs(lateral(p))<=halfWidth+margin;
    }
    bool crossesBox(Vec3 a,Vec3 b,float alongHalf,float sideCenter,float sideHalf)const{
        const float from[]{longitudinal(a),lateral(a)-sideCenter},to[]{longitudinal(b),lateral(b)-sideCenter};
        const float extent[]{alongHalf,sideHalf};
        float lo=0,hi=1;
        for(int i=0;i<2;++i){
            const float d=to[i]-from[i];
            if(std::abs(d)<1e-6f){if(std::abs(from[i])>extent[i])return false;continue;}
            float x=(-extent[i]-from[i])/d,y=(extent[i]-from[i])/d;
            if(x>y)std::swap(x,y);lo=std::max(lo,x);hi=std::min(hi,y);
            if(lo>hi)return false;
        }
        return true;
    }
    bool crossed(Vec3 a,Vec3 b,float margin=0)const{
        return crossesBox(a,b,halfLength+margin,0,halfWidth+margin);
    }
    float cycle(float time)const{return std::fmod(std::max(0.f,time)+phase,4.f)/4.f;}
    float swing(float time)const{return std::sin((time+phase)*1.570796327f);}
    float bladeSweep()const{return std::max(0.f,halfWidth-.12f);}
    static constexpr float pendulumPivotY=2.25f;
    float pendulumLength()const{
        // True circular arm length: 1.32m on standard corridors, scaling up
        // in wide halls so the pendulum still sweeps wall-to-wall on one arc.
        return std::max(1.32f,bladeSweep()/.92f);
    }
    float pendulumAnchorY()const{
        // Anchor cleanly at y = 2.25m on standard passages; rise into the
        // higher vault crown in wide bays so bob stays at torso height (~0.85m).
        return std::max(pendulumPivotY,pendulumLength()+.85f);
    }
    float pendulumMaxAngle()const{
        return std::asin(std::clamp(bladeSweep()/pendulumLength(),.28f,.92f));
    }
    float pendulumAngle(float time)const{
        return swing(time)*pendulumMaxAngle();
    }
    Vec3 pendulumBobLocal(float time)const{
        const float a=pendulumAngle(time),L=pendulumLength();
        return {L*std::sin(a),pendulumAnchorY()-L*std::cos(a),0.f};
    }
    bool active(float time)const{
        const float t=cycle(time);
        return t>.28f && t<.64f;
    }
};
struct HazardState {
    float time=0,occupancy=0,cooldown=0,drop=0,carry=0;
    void reset(){*this={};}
    bool step(const Hazard& h,Vec3 from,Vec3 to,float dt,float physicalSpeed=0){
        if(dt<=0)return false;
        time+=dt;cooldown=std::max(0.f,cooldown-dt);
        const bool here=h.inside(to), crossed=h.crossed(from,to,.08f);
        occupancy=here?occupancy+dt:0;
        const float targetDrop=h.kind==HazardKind::CrumblingFloor && here && occupancy>1.25f?.38f:0.f;
        drop+=std::clamp(targetDrop-drop,-dt*.45f,dt*.65f);
        const float targetCarry=h.kind==HazardKind::ShiftingFloor && here?h.swing(time)*.07f:0.f;
        carry+=std::clamp(targetCarry-carry,-dt*.18f,dt*.18f);
        bool hit=false;
        switch(h.kind){
        case HazardKind::ShiftingFloor: hit=here && h.active(time) && std::abs(h.lateral(to))>h.halfWidth*.55f;break;
        case HazardKind::CrumblingFloor: hit=here && occupancy>1.25f;break;
        case HazardKind::SwingingBlade: {
            // Compare the moving player and moving blade at the same times.
            // Short intervals approximate the curved swing while a relative
            // segment test also catches a quick sideways player crossing.
            const int steps=std::max(1,int(std::ceil(dt/.01f)));
            const auto right=h.right();
            for(int i=0;i<steps && !hit;++i){
                const float a=float(i)/steps,b=float(i+1)/steps;
                const float start=time-dt;
                const auto playerA=from+(to-from)*a;
                const auto playerB=from+(to-from)*b;
                const float bladeA=h.pendulumBobLocal(start+dt*a).x;
                const float bladeB=h.pendulumBobLocal(start+dt*b).x;
                hit=h.crossesBox(playerA-right*bladeA,playerB-right*bladeB,.15f,0,.18f);
            }
            break;
        }
        case HazardKind::FlameJets:
            // Wall-to-wall fire curtain across the entire navigable width.
            if(h.active(time))hit=h.crossesBox(from,to,.17f,0,h.halfWidth);
            break;
        case HazardKind::SpikePress:
            // Wall-to-wall spike bed across the entire navigable width.
            if(h.active(time))hit=h.crossesBox(from,to,.15f,0,h.halfWidth);
            break;
        case HazardKind::NarrowLedge:
            hit=(here||crossed) && (std::abs(h.lateral(to))>.22f || physicalSpeed>.70f);
            break;
        }
        if(hit && cooldown<=0){cooldown=1.5f;return true;}
        return false;
    }
};
}
