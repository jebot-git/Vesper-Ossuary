// Both grips define the shaft. Measure signed arcs so alternating wrist
// motions cancel and a moving tracking origin cannot complete a turn.
#pragma once
#include "xr_hands.hpp"

namespace vesper::vr {
struct PolearmSpin {
    struct Arc {
        iron::Vec3 last{};
        float radians=0,quiet=0,delta=0;
        void observe(iron::Vec3 vector,iron::Vec3 normal,float dt,float minimumRadius){
            vector=vector-normal*iron::dot(vector,normal);
            if(iron::length(vector)<minimumRadius){*this={};return;}
            vector=iron::unit(vector);
            delta=iron::length(last)>.5f?std::atan2(iron::dot(normal,iron::cross(last,vector)),iron::dot(last,vector)):0;
            last=vector;
            if(std::abs(delta)>1.25f){radians=quiet=delta=0;return;}
            quiet=std::abs(delta)<dt*.48f?quiet+dt:0;
            if(quiet>.16f)radians=0;
            else if(delta*radians<0 && std::abs(delta)>.045f)radians=delta;
            else radians+=delta;
        }
    };
    Arc overhead,orbit,front;
    iron::Vec3 center{},normal{},frontPivot{};
    float shieldRadius=0;
    bool winding=false,shield=false,continuingSweep=false;
    bool step(float dt,iron::Vec3 grip,iron::Vec3 support,hands::Pose head,float yaw,float reach,
              iron::Quaternion trackingRotation={},iron::Quaternion bodyFrame={}){
        if(dt<=0 || dt>.15f){*this={};return false;}
        // Measure gestures in tracking space. Rotation supplied by a moving
        // platform can move a guard through the room but cannot wind a spin.
        const auto toTracking=hands::inverse(trackingRotation);
        const iron::Vec3 up{0,1,0},shaft=iron::rotate(toTracking,support-grip);
        normal=iron::rotate(iron::compose(bodyFrame,iron::angles(yaw)),{0,0,-1});
        center=(grip+support)*.5f;
        const auto relative=iron::rotate(toTracking,center-head.p);
        const auto facing=iron::rotate(toTracking,normal);
        const float forward=iron::dot(relative,facing);
        const bool inFront=forward>.18f && relative.y<.12f &&
            std::abs(iron::dot(shaft,facing))<.65f*iron::length(shaft);
        // A pinwheel revolves about the hands. Translating the pivot across
        // the chest is an ordinary cut and should retain its damage ticket.
        if(iron::length(front.last)<.5f || iron::length(relative-frontPivot)>.16f){
            front={};
            frontPivot=relative;
        }
        front.observe(inFront?shaft:iron::Vec3{},facing,dt,.09f);
        overhead.observe(relative.y>-.10f?shaft:iron::Vec3{},up,dt,.09f);
        orbit.observe(relative.y>-.60f?relative:iron::Vec3{},up,dt,.22f);
        const float bodyArc=std::abs(orbit.radians);
        const float overheadArc=std::abs(overhead.radians);
        const float horizontal=std::max(bodyArc,overheadArc);
        const float vertical=std::abs(front.radians);
        // A body sweep wraps around the torso. Movement confined to the
        // forward sector can still start a regular diagonal or lateral cut.
        const bool aroundSide=forward<.25f*std::hypot(relative.x,relative.z);
        const bool wrapping=bodyArc>(aroundSide?.22f:1.45f);
        continuingSweep=continuingSweep && horizontal>.04f;
        winding=continuingSweep || wrapping || overheadArc>.20f || vertical>.28f;
        shield=vertical>1.95f && vertical>horizontal;
        shieldRadius=std::clamp(reach-.5f*iron::length(shaft),.30f,.85f);
        if(horizontal>4.7f && horizontal>=vertical){
            // Keep the action classified through the next revolution, but
            // require another broad sweep before spending stamina and pulsing.
            orbit.radians=std::copysign(std::min(.08f,bodyArc),orbit.radians);
            overhead.radians=std::copysign(std::min(.08f,overheadArc),overhead.radians);
            continuingSweep=true;
            return true;
        }
        return false;
    }
    std::optional<iron::Vec3> intercept(iron::Vec3 a,iron::Vec3 b,float radius)const{
        if(!shield)return {};
        const float z=iron::dot(a-center,normal),end=iron::dot(b-center,normal);
        if(z < -radius || end>radius || end>=z)return {};
        const auto p=a+(b-a)*std::clamp(z/(z-end),0.f,1.f);
        return iron::length(p-center)<=shieldRadius+radius?std::optional(p):std::nullopt;
    }
};
}
