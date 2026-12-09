// Spatial magazine and projectile contact geometry for the ward's ranged weapons.
#pragma once
#include "vr_motion.hpp"
#include <vector>

namespace vesper::vr {
struct ReloadGesture {
    enum Stage { Empty, Carry, Seat } stage=Empty;
    bool insert(bool held,Vec3 offset){
        const bool near=length(offset)<=.130f;
        if(held){stage=near?Seat:Carry;return false;}
        stage=Empty;return near;
    }
};

// A short sideways wrist flick requests one finite breech movement.
// Accumulation expires quickly and a quiet period rearms it, preventing a
// held orientation or tracking discontinuity from toggling the mechanism.
struct BreechFlick {
    std::optional<iron::Quaternion> previous;
    float travel=0,elapsed=0,quiet=0;
    bool armed=true;
    int sample(iron::Quaternion q,float dt,int axis=1){
        if(dt<=0 || dt>.12f){*this={};return 0;}
        if(!previous){previous=q;return 0;}
        const auto step=iron::compose(hands::inverse(*previous),q);previous=q;
        const float component=axis==0?step.x:step.y;
        const float angle=2*std::atan2(step.w<0?-component:component,std::abs(step.w));
        if(std::abs(angle)>.75f){*this={};return 0;}
        if(!armed){
            quiet=std::abs(angle)<.40f*dt?quiet+dt:0;
            if(quiet>.16f){armed=true;travel=elapsed=quiet=0;}
            return 0;
        }
        if(std::abs(angle)<.002f && std::abs(travel)<.04f){travel=elapsed=0;return 0;}
        elapsed+=dt;travel+=angle;
        if(elapsed>.45f){elapsed=dt;travel=angle;}
        if(std::abs(travel)>.38f){const int direction=travel>0?1:-1;armed=false;travel=elapsed=quiet=0;return direction;}
        return 0;
    }
};
// Body-relative yaw and hand-local lateral X translation keep ordinary aiming,
// forward thrusts and vertical raises out of the cylinder gesture while making
// sideways wrist/forearm flicks responsive and effortless.
struct CylinderFlick {
    std::optional<iron::Quaternion> previous,previousWorld;
    std::optional<Vec3> previousPos;
    float travel=0,elapsed=0,latTravel=0,latElapsed=0,rollTravel=0,rollElapsed=0,quiet=0;
    bool armed=true;
    // One-flick-per-grip-press latch: once a flick toggles the cylinder while
    // grip is held, ignore further flicks until grip is completely released.
    bool gripLatched=false;
    void releaseGrip(){*this={};}
    int sampleLatched(bool gripHeld,iron::Quaternion relative,iron::Quaternion world,float dt,
                      std::optional<Vec3> handPos=std::nullopt){
        if(!gripHeld){*this={};return 0;}
        if(gripLatched){
            previous=relative;previousWorld=world;previousPos=handPos;
            travel=elapsed=latTravel=latElapsed=rollTravel=rollElapsed=quiet=0;
            return 0;
        }
        const int dir=sample(relative,world,dt,handPos);
        if(dir!=0)gripLatched=true;
        return dir;
    }
    int sample(iron::Quaternion relative,iron::Quaternion world,float dt,
               std::optional<Vec3> handPos=std::nullopt){
        if(dt<=0 || dt>.08f){*this={};return 0;}
        if(!previous){previous=relative;previousWorld=world;previousPos=handPos;return 0;}
        const auto step=iron::compose(relative,hands::inverse(*previous));
        const auto physical=iron::compose(world,hands::inverse(*previousWorld));
        previous=relative;
        previousWorld=world;
        Vec3 localDelta{};
        float linearSpeed=0.f;
        if(handPos && previousPos){
            const Vec3 worldDelta=*handPos-*previousPos;
            const float dist=length(worldDelta);
            if(dist>.35f){*this={};return 0;}
            localDelta=rotate(hands::inverse(world),worldDelta);
            linearSpeed=dist/dt;
        }
        previousPos=handPos;
        const float lateral=std::hypot(step.x,step.z);
        const float angle=2*std::atan2(step.w<0?-step.y:step.y,std::abs(step.w));
        const float rollAngle=2*std::atan2(step.w<0?-step.z:step.z,std::abs(step.w));
        if(std::hypot(angle,2*lateral)>.85f){*this={};return 0;}
        if(!armed){
            const bool rotQuiet=std::hypot(angle,2*lateral)<.65f*dt;
            const bool posQuiet=linearSpeed<.28f;
            quiet=(rotQuiet && posQuiet)?quiet+dt:0;
            if(quiet>=.08f){armed=true;quiet=0;}
            return 0;
        }
        // 1. Hand-local lateral X translation flick (effortless sideways wrist/arm flick).
        if(handPos){
            const float vLat=localDelta.x/dt;
            const float vOther=std::hypot(localDelta.y,localDelta.z)/dt;
            if(std::abs(vLat)>=.28f && std::abs(vLat)>=1.35f*vOther){
                if(latTravel*localDelta.x<0 || latElapsed+dt>.42f)latTravel=latElapsed=0;
                latTravel+=localDelta.x;
                latElapsed+=dt;
                if(std::abs(latTravel)>=.035f){
                    const int direction=latTravel>0?1:-1;
                    armed=false;
                    travel=elapsed=latTravel=latElapsed=rollTravel=rollElapsed=0;
                    return direction;
                }
            }else{
                latTravel=latElapsed=0;
            }
        }
        // 2. Natural revolver forearm roll-snap flick (twisting wrist to swing/snap cylinder).
        if(std::abs(rollAngle)>=1.35f*dt && std::abs(step.z)>=1.30f*std::abs(step.x)){
            if(rollTravel*rollAngle<0 || rollElapsed+dt>.42f)rollTravel=rollElapsed=0;
            rollTravel+=rollAngle;
            rollElapsed+=dt;
            if(std::abs(rollTravel)>=.18f){
                const int direction=rollTravel>0?1:-1;
                armed=false;
                travel=elapsed=latTravel=latElapsed=rollTravel=rollElapsed=0;
                return direction;
            }
        }else{
            rollTravel=rollElapsed=0;
        }
        // 3. Responsive body-relative yaw flick (stays strictly above slow aiming <= 1.10 rad/s
        //    while requiring significantly less travel than before).
        const float handMotion=2*std::hypot(physical.y,std::hypot(physical.x,physical.z));
        if(std::abs(angle)<1.18f*dt || std::abs(step.y)<1.35f*lateral || handMotion<.80f*dt){
            travel=elapsed=0;
            return 0;
        }
        if(travel*angle<0 || elapsed+dt>.42f)travel=elapsed=0;
        travel+=angle;
        elapsed+=dt;
        if(std::abs(travel)<.13f)return 0;
        const int direction=travel>0?1:-1;
        armed=false;
        travel=elapsed=latTravel=latElapsed=rollTravel=rollElapsed=0;
        return direction;
    }
};
// Workings are sampled from physical tracking, independently of the simulated
// weapon recoil. No shot timer or held button can chamber a subsequent round.
struct CockGesture {
    bool touching=false,extended=false;
    Vec3 start{};
    float progress=0;
    bool work(Vec3 offset,bool lever,bool pump,float draw){
        if(!touching){
            if(length(offset)>.095f)return false;
            touching=true;start=offset;extended=false;
        }
        const auto delta=offset-start;
        const float axial=lever?-delta.y:delta.z;
        const float lateral=lever?std::hypot(delta.x,delta.z):std::hypot(delta.x,delta.y);
        if(lateral>.14f || axial<-.10f || axial>draw+.20f){touching=extended=false;progress=0;return false;}
        progress=std::clamp(axial/draw,0.f,1.f);
        if(progress>=.995f)extended=true;
        return extended && (!(lever || pump) || axial<draw*.25f);
    }

    std::optional<iron::Quaternion> lastQ;
    float pitch=0,peak=0,turnTime=0,wristTravel=0;
    // A short circle in the gun's Y/Z plane is the tracked equivalent of
    // spinning it around the index finger while the controller stays strapped.
    struct CirclePoint {Vec3 p;float time;};
    std::vector<CirclePoint> path;
    float time=0;
    bool gunHand(Pose hand,Vec3 head,float dt,bool spin){
        if(dt<=0)return false;
        time+=dt;
        if(!lastQ)lastQ=hand.q;
        const auto step=iron::compose(hands::inverse(*lastQ),hand.q);
        lastQ=hand.q;
        float angle=2*std::atan2(step.w<0?-step.x:step.x,std::abs(step.w));
        if(std::abs(angle)>.95f || dt>.12f){pitch=peak=turnTime=wristTravel=0;path.clear();return false;}
        if(std::abs(angle)>.003f || turnTime>0){
            pitch+=angle;peak=std::max(peak,pitch);turnTime+=dt;
            wristTravel=std::clamp(std::abs(pitch)/.75f,0.f,1.f);
            if((spin && std::abs(pitch)>4.7f) || (peak>.67f && peak<1.65f && std::abs(pitch)<.20f))return true;
            if(turnTime>1.5f){pitch=peak=turnTime=wristTravel=0;}
        }
        if(!spin)return false;
        const auto p=hand.p-head;
        std::erase_if(path,[&](const CirclePoint& point){return time-point.time>1.1f;});
        if(!path.empty() && length(p-path.back().p)<.0015f)return false;
        path.push_back({p,time});
        const auto right=rotate(hand.q,{1,0,0});
        float travel=0,area=0,side=0;
        // Compare suffixes so standing still before a spin does not mask it.
        for(size_t j=path.size()-1;j>0;--j){
            const auto a=path[j].p-p,b=path[j-1].p-p;
            travel+=length(b-a);area+=dot(cross(a,b),right);
            side=std::max(side,std::abs(dot(b,right)));
            if(travel>.95f)break;
            if(travel>.27f && length(b)<.035f && side<.065f && time-path[j-1].time>.18f &&
               std::abs(area)*2*iron::pi>.68f*travel*travel)return true;
        }
        return false;
    }
};

// Closest points on two finite segments; covers a fast bolt passing straight
// through the middle of a held staff, where endpoint-only tests would miss.
inline Vec3 nearestBoltToBlade(Vec3 from,Vec3 to,Vec3 heel,Vec3 tip){
    const auto v=to-from,w=tip-heel,d=from-heel;
    const float a=dot(v,v),b=dot(v,w),c=dot(w,w),e=dot(w,d),f=dot(v,d);
    const float denom=a*c-b*b;
    float s=denom>1e-9f?std::clamp((b*e-c*f)/denom,0.f,1.f):0.f;
    const float t=c>1e-9f?std::clamp((e+b*s)/c,0.f,1.f):0.f;
    s=a>1e-9f?std::clamp((b*t-f)/a,0.f,1.f):0.f;
    return from+v*s;
}

struct BladeGuard {
    Vec3 left,right,tip;
    BladeGuard toward(const BladeGuard& next,float fraction)const{
        return {left+(next.left-left)*fraction,right+(next.right-right)*fraction,tip+(next.tip-tip)*fraction};
    }
};
inline std::optional<Vec3> boltContact(Vec3 from,Vec3 to,float boltRadius,
                                       BladeGuard old,BladeGuard current,float faceRadius){
    // Sweep the tracked weapon over the same fraction of the tick as the bolt.
    // Splitting at 3 cm keeps temporal error smaller than a projectile radius.
    const float travel=std::max({length(current.left-old.left),length(current.right-old.right),
                                 length(current.tip-old.tip)});
    const int steps=std::clamp(int(std::ceil(travel/.03f)),1,32);
    for(int i=0;i<steps;++i){
        const float t=(i+.5f)/steps;
        const auto a=old.left+(current.left-old.left)*t,b=old.right+(current.right-old.right)*t;
        const auto tip=old.tip+(current.tip-old.tip)*t;
        const auto p=from+(to-from)*(float(i)/steps),q=from+(to-from)*(float(i+1)/steps);
        auto contact=[&](Vec3 u,Vec3 v,float radius)->std::optional<Vec3>{
            const auto nearest=nearestBoltToBlade(p,q,u,v);
            const auto span=v-u;
            const float f=std::clamp(dot(nearest-u,span)/std::max(1e-9f,dot(span,span)),0.f,1.f);
            if(length(nearest-(u+span*f))<=radius+boltRadius)return nearest;
            return {};
        };
        if(auto c=contact((a+b)*.5f,tip,faceRadius))return c;
        if(auto c=contact(a,b,std::max(.035f,faceRadius)))return c;
    }
    return {};
}
}
