#pragma once
#include "xr_hands.hpp"
#include <deque>
#include <utility>
#include <vector>

namespace vesper::vr {
using hands::Pose;
using iron::Vec3;
using iron::Quaternion;

struct Platform {
    float minX,maxX,minZ,maxZ,top;
    bool contains(Vec3 p,float margin=0) const {
        return p.x>minX-margin && p.x<maxX+margin && p.z>minZ-margin && p.z<maxZ+margin;
    }
};

struct MotionRoom {
    float minX=-2, maxX=2, minZ=-2, maxZ=2, floorY=0, ceilingY=3.8f;
    float bodyRadius=.14f, gripRadius=.12f;
    std::vector<Platform> platforms{{-.65f,.65f,-2.f,-1.60f,1.05f}};
    float floorAt(Vec3 point) const {
        float floor=floorY;
        for (const auto& platform:platforms)
            if (platform.contains(point) && point.y>=platform.top-.012f) floor=std::max(floor,platform.top);
        return floor;
    }
    Vec3 contactPoint(Vec3 p) const {
        p.x=std::clamp(p.x,minX,maxX); p.z=std::clamp(p.z,minZ,maxZ);
        p.y=std::clamp(p.y,floorY,ceilingY);
        for (const auto& block:platforms) {
            if (!block.contains(p) || p.y>=block.top) continue;
            const std::array<float,5> distances{p.x-block.minX,block.maxX-p.x,
                                                p.z-block.minZ,block.maxZ-p.z,block.top-p.y};
            switch (std::min_element(distances.begin(),distances.end())-distances.begin()) {
                case 0:p.x=block.minX;break;
                case 1:p.x=block.maxX;break;
                case 2:p.z=block.minZ;break;
                case 3:p.z=block.maxZ;break;
                default:p.y=block.top;
            }
        }
        return p;
    }
    // Each position represents a climbable grip in the same world as the floor.
    std::vector<Vec3> holds{{-.18f,.8f,-1.53f},{.18f,1.1f,-1.53f},{-.18f,1.4f,-1.53f},
                            {.18f,1.7f,-1.53f},{-.18f,2.f,-1.53f},{.18f,2.3f,-1.53f},
                            {-.18f,2.6f,-1.53f},{.18f,2.9f,-1.53f}};
    bool canGrab(Vec3 point) const {
        return std::any_of(holds.begin(),holds.end(),[&](Vec3 hold){return length(hold-point)<=gripRadius;});
    }
};

enum class Posture { Standing, Crouching, Prone };

class Locomotion {
    std::array<std::optional<Vec3>,2> anchors{};
    std::array<bool,2> priorGrip{};
    std::optional<Vec3> priorStageHead;
    float fallSpeed=0;
    bool jumping=false,calibrated=false;
public:
    Vec3 offset{};
    Pose head{};
    float yaw=0, standingEyeHeight=1.66f;
    Posture posture=Posture::Standing;
    bool climbing=false,airborne=false;
    std::array<bool,2> attached() const {return {anchors[0].has_value(),anchors[1].has_value()};}

    void calibrateStanding(float height) {
        standingEyeHeight=std::clamp(height,.8f,2.3f);
        calibrated=true;
    }
    // Never keep pulling a frozen hand when the runtime loses tracking or focus.
    void interrupt() {
        anchors={}; priorGrip={true,true}; priorStageHead.reset();
        jumping=false; climbing=false; airborne=false; fallSpeed=0;
    }

    void step(float dt,Pose stageHead,const std::array<std::optional<Pose>,2>& stageHands,
              const std::array<bool,2>& climbGrip,const MotionRoom& room) {
        if (!std::isfinite(dt) || dt<0 || !iron::valid(stageHead.q)) {interrupt();return;}
        if (dt>.15f || (priorStageHead && length(stageHead.p-*priorStageHead)>.55f)) interrupt();
        const float tick=dt<=.15f?dt:0;
        const Vec3 previous=head.p;
        if (!priorStageHead && !calibrated && stageHead.p.y>=1.24f) calibrateStanding(stageHead.p.y);
        // Use tracked positions directly. A climb anchor translates the play space
        // by the inverse hand motion and leaves the HMD orientation untouched.
        Vec3 pull{};
        int count=0;
        for (int i=0;i<2;++i) {
            if (!stageHands[i] || !climbGrip[i]) anchors[i].reset();
            if (anchors[i]) {pull=pull+(*anchors[i]-(stageHands[i]->p+offset));++count;}
        }
        if (count) offset=offset+pull*(1.f/count);
        for (int i=0;i<2;++i) {
            if (stageHands[i] && climbGrip[i] && !priorGrip[i]) {
                Vec3 p=stageHands[i]->p+offset;
                if (room.canGrab(p)) anchors[i]=p;
            }
        }
        priorGrip=climbGrip;
        climbing=anchors[0].has_value() || anchors[1].has_value();
        if (climbing) {fallSpeed=0; jumping=false;}
        const float physicalRise=std::max(0.f,stageHead.p.y-standingEyeHeight);
        auto foot=stageHead.p+offset;
        foot.y=offset.y+physicalRise;
        float floor=room.floorAt(foot);
        const float standingOrigin=std::max(room.floorY,floor-physicalRise);
        if (!climbing && offset.y>standingOrigin) {
            offset.y+=fallSpeed*tick-.5f*9.81f*tick*tick;
            fallSpeed-=9.81f*tick;
        }
        offset.y=std::max(standingOrigin,offset.y);
        if (offset.y<=standingOrigin) fallSpeed=0;

        head=stageHead;
        head.p=head.p+offset;
        auto collide=[](float& p,float& shift,float low,float high) {
            const auto resolved=std::clamp(p,low,high);
            shift+=resolved-p; p=resolved;
        };
        collide(head.p.x,offset.x,room.minX+room.bodyRadius,room.maxX-room.bodyRadius);
        collide(head.p.z,offset.z,room.minZ+room.bodyRadius,room.maxZ-room.bodyRadius);
        for (const auto& platform:room.platforms) {
            if (foot.y>=platform.top-.012f || !platform.contains(head.p,room.bodyRadius)) continue;
            const float left=platform.minX-room.bodyRadius,right=platform.maxX+room.bodyRadius;
            const float front=platform.maxZ+room.bodyRadius,back=platform.minZ-room.bodyRadius;
            // Preserve sliding along the face we approached.
            if (previous.z>=front || (previous.x>left && previous.x<right && previous.z>back)) {
                offset.z+=front-head.p.z; head.p.z=front;
            } else if (previous.z<=back) {offset.z+=back-head.p.z; head.p.z=back;}
            else if (previous.x<=left) {offset.x+=left-head.p.x; head.p.x=left;}
            else {offset.x+=right-head.p.x; head.p.x=right;}
        }
        if (head.p.y>room.ceilingY-.10f) {
            const auto excess=head.p.y-(room.ceilingY-.10f);
            offset.y-=excess; head.p.y-=excess;
        }
        if (head.p.y<room.floorY+.08f) {
            offset.y+=room.floorY+.08f-head.p.y; head.p.y=room.floorY+.08f;
        }
        const Vec3 gaze=rotate(head.q,{0,0,-1});
        if (std::hypot(gaze.x,gaze.z)>.12f) yaw=std::atan2(-gaze.x,-gaze.z);
        const float h=stageHead.p.y/standingEyeHeight;
        // Hysteresis prevents head tracking noise from oscillating the collision stance.
        if (h<(posture==Posture::Prone?.35f:.30f)) posture=Posture::Prone;
        else if (h<(posture==Posture::Standing?.78f:.83f)) posture=Posture::Crouching;
        else posture=Posture::Standing;

        // The measured HMD already describes the jump arc. Detect liftoff from a
        // rise above calibrated standing height and do not add that rise twice.
        if (!climbing && priorStageHead && dt>0 && stageHead.p.y>standingEyeHeight+.045f &&
            (stageHead.p.y-priorStageHead->y)/dt>.5f) jumping=true;
        if (stageHead.p.y<standingEyeHeight+.018f) jumping=false;
        airborne=!climbing && (jumping || offset.y>floor+.015f);
        priorStageHead=stageHead.p;
    }
};

using Support=std::optional<std::pair<Vec3,Vec3>>;
struct Swing {
    Pose pose{};
    Vec3 from{},to{};
    bool started=false,active=false;
    Vec3 direction{};
    float followThrough=0;
    bool tracked=false,parrying=false;
};

class WeightedWeapon {
    Pose simulated{},lastGrip{};
    Vec3 velocity{},angularVelocity{},tip{},strokeAxis{},strokeOrigin{},peakPalm{};
    bool ready=false,engaged=false,wasSupported=false,thrusting=false;
    // The blade end has its own damped mass. Bend is transverse to the shaft,
    // stored in world metres so the shaft can lag behind a turning wrist.
    Vec3 flexMass{},flexVelocity{},bend{},localAxis{0,0,-1};
    float flexStart=0,flexSpan=1;
    float bendWeight(Vec3 local)const{
        const float t=std::max(0.f,(dot(local,localAxis)-flexStart)/flexSpan);
        return t<=1.f?t*t*(1.5f-.5f*t):1.f+1.5f*(t-1.f);
    }
    float clock=0,quiet=0,strokeLength=0,strokeStart=0;
    struct Sample { float at; Vec3 p,tracked,palm; };
    std::deque<Sample> path;
    static Vec3 rotationError(Quaternion target,Quaternion current) {
        const auto q=iron::normalized(compose(target,hands::inverse(current)));
        const Vec3 xyz{q.x,q.y,q.z};
        const float n=length(xyz);
        if (n<.00001f) return {};
        return xyz*((q.w<0?-1.f:1.f)*2.f*std::atan2(n,std::abs(q.w))/n);
    }
    void deflect(Vec3 localTip,const MotionRoom& room) {
        // Pivot the tool around its simulated grip when its striking end meets
        // a solid. Remove velocity toward the surface so it can slide along it.
        for (int pass=0;pass<3;++pass) {
            const Vec3 arm=point(localTip)-simulated.p;
            const Vec3 contact=simulated.p+arm;
            const Vec3 correction=room.contactPoint(contact)-contact;
            const float depth=length(correction),reach=length(arm);
            if (depth<.0001f) break;
            const Vec3 normal=correction*(1.f/depth);
            if (reach>.001f) {
                const float along=std::min(reach,dot(arm,normal)+depth);
                const auto surfaceAxis=unit(arm-normal*dot(arm,normal),
                    unit(cross(normal,std::abs(normal.y)<.9f?Vec3{0,1,0}:Vec3{1,0,0})));
                const auto wanted=normal*along+surfaceAxis*std::sqrt(std::max(0.f,reach*reach-along*along));
                const auto pivot=hands::align(arm,wanted);
                simulated.q=iron::normalized(compose(pivot,simulated.q));
                bend=rotate(pivot,bend);
            }
            const auto after=point(localTip);
            const float remaining=dot(room.contactPoint(after)-after,normal);
            if (remaining>0) simulated.p=simulated.p+normal*remaining;
            flexMass=point(localTip);
            flexVelocity=flexVelocity-normal*std::min(0.f,dot(flexVelocity,normal));
            velocity=velocity-normal*std::min(0.f,dot(velocity,normal));
            const Vec3 swingAxis=cross(rotate(simulated.q,localTip),normal);
            if (length(swingAxis)>.001f) {
                const Vec3 axis=unit(swingAxis);
                angularVelocity=angularVelocity-axis*std::min(0.f,dot(angularVelocity,axis));
            }
        }
    }
public:
    float minTravel=.13f,minSpeed=.32f,quietSeconds=.10f,resetSpeed=.18f,sampleWindow=.28f;
    float idealTravel=.51f,idealSeconds=.24f;
    void reset() {
        ready=false;engaged=false;quiet=clock=0;path.clear();
        velocity={};angularVelocity={};flexVelocity={};bend={};
    }
    Vec3 point(Vec3 local)const{
        return hands::apply(simulated,local)+bend*bendWeight(local);
    }
    Vec3 direction(Vec3 socket,Vec3 ray)const{
        return unit(point(socket+ray*.005f)-point(socket));
    }
    bool initialized()const{return ready;}
    // Carry an existing stroke through a change of the player's tracking frame.
    // World positions move with the origin, directions and velocities only rotate.
    void reframe(Pose change) {
        if(!ready)return;
        auto move=[&](Vec3& p){p=hands::apply(change,p);};
        auto turn=[&](Vec3& v){v=rotate(change.q,v);};
        move(simulated.p);move(lastGrip.p);move(tip);move(flexMass);move(strokeOrigin);move(peakPalm);
        simulated.q=compose(change.q,simulated.q);
        lastGrip.q=compose(change.q,lastGrip.q);
        turn(velocity);turn(angularVelocity);turn(flexVelocity);turn(bend);turn(strokeAxis);
        for(auto& sample:path){move(sample.p);move(sample.tracked);move(sample.palm);}
    }
    float strokeSeconds()const{return engaged?std::max(.001f,clock-strokeStart):0.f;}
    float strokeSpeed()const{return engaged?strokeLength/strokeSeconds():0.f;}
    void strikeRecoil(Vec3 travel,bool guard){
        if(!ready || length(travel)<.001f)return;
        // The leading section rebounds first when a guard catches the edge.
        // A soft hit transfers less energy; the same spring carries its ring-down.
        const auto axis=rotate(simulated.q,localAxis);
        const Vec3 incoming=unit(travel);
        const float speed=std::clamp(length(velocity)+length(angularVelocity)*flexSpan,.4f,4.f);
        flexVelocity=flexVelocity-(incoming-axis*dot(incoming,axis))*(speed*(guard?1.15f:.38f));
        angularVelocity=angularVelocity*(guard?.45f:.80f);
    }

    static Pose supported(Pose primary,const Support& support) {
        if (!support) return primary;
        const Vec3 worldAxis=support->second-primary.p;
        if (length(worldAxis)<.045f || length(support->first)<.02f) return primary;
        const auto correction=hands::align(rotate(primary.q,support->first),worldAxis);
        primary.q=iron::normalized(compose(correction,primary.q));
        return primary;
    }
    Swing step(float dt,Pose grip,Vec3 strikeCenter,float massKg,const Support& support={},Vec3 bodyDelta={},
               const MotionRoom* room=nullptr,bool needsBrace=false,float compliance=1.f,bool allowThrust=false) {
        // Transport existing weapon and gesture history alongside the wearer. A
        // steady hand during walking, jumping or climbing earns no stroke.
        if (ready) {
            simulated.p=simulated.p+bodyDelta;
            tip=tip+bodyDelta;flexMass=flexMass+bodyDelta;
            strokeOrigin=strokeOrigin+bodyDelta;peakPalm=peakPalm+bodyDelta;
            lastGrip.p=lastGrip.p+bodyDelta;
            for (auto& sample:path) {sample.p=sample.p+bodyDelta;sample.tracked=sample.tracked+bodyDelta;sample.palm=sample.palm+bodyDelta;}
        }
        Pose target=supported(grip,support);
        const float mass=std::clamp(massKg,.15f,20.f);
        const float reach=std::max(.04f,length(strikeCenter));
        localAxis=strikeCenter*(1.f/reach);
        // Handle and supported fore-end form one rigid span. The distal blade
        // follows a cantilever curve whose value and slope vanish at the span.
        flexStart=support?std::clamp(dot(support->first,localAxis),0.f,reach*.9f):std::min(.075f,reach*.32f);
        flexSpan=std::max(.025f,reach-flexStart);
        if(needsBrace && !support){
            const auto axis=rotate(target.q,localAxis);
            const Vec3 gravity{0,-1,0};
            const float sag=std::clamp(.18f+.08f*mass*reach,.18f,.68f);
            target.q=iron::normalized(compose(hands::align(axis,axis+(gravity-axis*dot(axis,gravity))*sag),target.q));
        }
        const float softness=std::clamp(compliance,.05f,5.f);
        const float bendRate=std::clamp(21.f/(std::sqrt(mass*softness)*flexSpan),9.f,65.f)*(support?1.55f:1.f);
        const Vec3 gravity{0,-9.81f*softness,0};
        auto restBend=[&](Pose pose){
            const auto axis=rotate(pose.q,localAxis);
            return (gravity-axis*dot(gravity,axis))*(1.f/(bendRate*bendRate));
        };
        // Reacquisition, switching grip and runtime discontinuities must not attack
        // through the space between the stale pose and the new one.
        if (!ready || !(dt>0 && dt<=.15f) || length(grip.p-lastGrip.p)>.55f ||
            length(rotationError(grip.q,lastGrip.q))>2.f || wasSupported!=bool(support)) {
            reset(); ready=true; lastGrip=grip; simulated=target; wasSupported=bool(support);
            bend=restBend(simulated);
            if (room) deflect(strikeCenter,*room);
            tip=point(strikeCenter);flexMass=tip;
            path.push_back({0,tip,hands::apply(target,strikeCenter),grip.p});
            return {simulated,tip,tip,false,false};
        }
        clock+=dt;
        // Critically damped translation and rotation. Inertia rises with weapon
        // mass and distance of its strike surface from the primary grip.
        const float leverage=std::clamp(length(strikeCenter),.12f,1.6f);
        const float rate=std::clamp(36.f/std::sqrt(mass*(.65f+leverage)),9.f,45.f)*(support?1.45f:needsBrace?.73f:1.f);
        const int steps=std::max(1,int(std::ceil(dt*240.f)));
        const float h=dt/steps;
        for (int i=0;i<steps;++i) {
            velocity=velocity+((target.p-simulated.p)*(rate*rate)-velocity*(2.f*rate))*h;
            simulated.p=simulated.p+velocity*h;
            const Vec3 handleOffset=simulated.p-target.p;
            if(length(handleOffset)>.055f)simulated.p=target.p+unit(handleOffset)*.055f;
            const auto error=rotationError(target.q,simulated.q);
            angularVelocity=angularVelocity+(error*(rate*rate)-angularVelocity*(2.f*rate))*h;
            const float omega=length(angularVelocity);
            if (omega>.0001f)
                simulated.q=iron::normalized(compose(hands::axisAngle(angularVelocity,omega*h),simulated.q));
            const Vec3 rigidTip=hands::apply(simulated,strikeCenter);
            const Vec3 axis=rotate(simulated.q,localAxis);
            const float damping=support?1.65f:.84f;
            flexVelocity=flexVelocity+((rigidTip-flexMass)*(bendRate*bendRate)+gravity-flexVelocity*(damping*bendRate))*h;
            flexMass=flexMass+flexVelocity*h;
            const Vec3 delta=flexMass-rigidTip;
            bend=delta-axis*dot(delta,axis);
            const float limit=flexSpan*std::min(.56f,.38f*softness);
            if(length(bend)>limit){
                bend=unit(bend)*limit;
                flexMass=rigidTip+bend;
                const Vec3 out=unit(bend);
                flexVelocity=flexVelocity-out*std::max(0.f,dot(flexVelocity,out));
            }
        }
        if (room) deflect(strikeCenter,*room);
        lastGrip=grip;
        const Vec3 start=tip;
        tip=point(strikeCenter);
        const Vec3 trackedTip=hands::apply(target,strikeCenter);
        while (!path.empty() && clock-path.front().at>sampleWindow) path.pop_front();
        bool started=false,parrying=false;
        Vec3 sweepFrom=start;
        // Match a contiguous arc of both the controller and the weighted edge.
        // A flick followed by spring oscillation has too little moving-hand time.
        if(engaged && thrusting){
            const float extension=dot(grip.p-peakPalm,strokeAxis);
            if(extension>0)peakPalm=grip.p;
            if(extension<-.060f){engaged=false;path.clear();}
        }
        float edgeTravel=0,handTravel=0,movingSeconds=0;
        float palmTravel=0,palmSeconds=0;
        unsigned palmSteps=0;
        const auto shaft=rotate(target.q,localAxis);
        Sample newer{clock,tip,trackedTip,grip.p};
        for(auto it=path.rbegin();it!=path.rend();++it){
            const float interval=newer.at-it->at;
            const float handStep=length(newer.tracked-it->tracked);
            edgeTravel+=length(newer.p-it->p);
            handTravel+=handStep;
            if(handStep>=interval*resetSpeed)movingSeconds+=interval;
            const float palmStep=length(newer.palm-it->palm);
            palmTravel+=palmStep;
            if(palmStep>=interval*resetSpeed){palmSeconds+=interval;++palmSteps;}
            newer=*it;
            const Vec3 edge=tip-it->p,hand=trackedTip-it->tracked;
            const float travel=length(edge);
            // A timed deflection needs enough tracked movement to distinguish
            // it from holding a guard, even early in a longer attack.
            if(clock-it->at<=.14f && movingSeconds>=.040f && travel>=.045f &&
               length(hand)>=.065f && length(hand)>=.82f*handTravel && dot(hand,edge)>.65f*length(hand)*travel)
                parrying=true;
            const Vec3 palm=grip.p-it->palm;
            const float forward=dot(palm,shaft);
            // A jab is driven by the grip. Small wrist adjustments on a long
            // weapon can describe a much larger arc at the tracked tip.
            if(allowThrust && -forward>palmTravel*.82f && -forward>.055f && dot(edge,shaft)<-travel*.75f)continue;
            const bool thrust=allowThrust && palmSteps>=3 && palmSeconds>=.055f &&
                forward>=.095f && forward>=palmTravel*.78f &&
                forward>=minSpeed*(clock-it->at) && dot(edge,shaft)>=.055f;
            if(!thrust && (movingSeconds<.095f || travel<minTravel ||
               travel<minSpeed*(clock-it->at) || travel<.80f*edgeTravel ||
               length(hand)<.80f*handTravel || dot(hand,edge)<travel*travel*.62f))continue;
            if(engaged && dot(edge,strokeAxis)>-travel*.42f)continue;
            started=engaged=true;quiet=0;sweepFrom=strokeOrigin=it->p;
            thrusting=thrust;peakPalm=grip.p;
            strokeAxis=thrust?unit(palm):unit(edge);
            strokeStart=it->at;strokeLength=edgeTravel;
            // Reversal detection starts from the new stroke and cannot recycle
            // the previous stroke's arc or its wind-up time.
            path.clear();
            break;
        }
        if(engaged && !started){
            strokeLength+=length(tip-start);
            quiet=length(tip-start)<resetSpeed*dt ? quiet+dt : 0;
            if(quiet>=quietSeconds){engaged=false;path.clear();}
        }
        Vec3 heading=tip-sweepFrom;
        if(engaged && !started){
            for(const auto& sample:path)if(clock-sample.at<=.065f){
                heading=tip-sample.p;break;
            }
        }
        const float reachTravel=length(tip-strokeOrigin);
        const float distanceCredit=std::clamp((reachTravel-.17f)/(idealTravel-.17f),0.f,1.f);
        const float durationCredit=std::clamp((clock-strokeStart-.09f)/(idealSeconds-.09f),0.f,1.f);
        const float continuity=std::clamp((reachTravel/std::max(strokeLength,.001f)-.55f)/.32f,0.f,1.f);
        const float followThrough=std::min(distanceCredit,durationCredit)*continuity;
        path.push_back({clock,tip,trackedTip,grip.p});
        return {simulated,sweepFrom,tip,started,engaged,thrusting && dot(heading,strokeAxis)>0?strokeAxis:unit(heading,{}),followThrough,true,parrying};
    }
};
} // namespace vesper::vr
