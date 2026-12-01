// A beat-driven rigid transform layered over the frozen exploration chart.
#pragma once
#include "dungeon_layout.hpp"
#include <span>

namespace vesper::vr::rhythm {

enum class Maneuver { Teleport, Zoom, Backflip, Cartwheel, WallRun, Slide, WallKick };

class CombatMotion {
    using Pose = hands::Pose;
    using Vec3 = iron::Vec3;

    bool running=false, travelling=false, jumped=false, hasLanding=false;
    bool airborneApex=false;
    bool counterSlingshot=false;
    int64_t lastTravelBeat=-1;
    unsigned count=0;
    Maneuver maneuver=Maneuver::Teleport;
    Pose anchor{}, transform{}, delta{};
    Vec3 start{}, landing{};
    float eyeHeight=0, initialYaw=0, fromYaw=0, toYaw=0, side=1;

    static float bearing(Vec3 direction,float fallback) {
        return std::hypot(direction.x,direction.z)>.001f?
            std::atan2(-direction.x,-direction.z):fallback;
    }

    bool clearsBody(Vec3 foot,Vec3 enemy) const {
        constexpr float radius=.39f;
        const Vec3 leg{foot.x-start.x,0,foot.z-start.z};
        const Vec3 toward{enemy.x-start.x,0,enemy.z-start.z};
        const float along=iron::dot(toward,leg);
        if(iron::length(toward-leg)<radius)return false;
        // A blink has no swept path. A player who starts inside a moving
        // resident's clearance can still move directly out of it.
        if(maneuver==Maneuver::Teleport || along<=0)return true;
        const float u=std::min(1.f,along/std::max(.000001f,iron::dot(leg,leg)));
        return iron::length(toward-leg*u)>=radius;
    }

    bool followsWall(const dungeon::DungeonRoom& room,Vec3 from,Vec3 to)const{
        const Vec3 motion{to.x-from.x,0,to.z-from.z};
        const float distance=iron::length(motion);
        if(distance<.12f)return false;
        for(const auto& edge:room.edges){
            Vec3 axis{edge.b.x-edge.a.x,0,edge.b.z-edge.a.z};
            const float length=iron::length(axis);
            if(length<.1f)continue;
            axis=axis*(1.f/length);
            auto gap=[&](Vec3 p){
                const Vec3 delta{p.x-edge.a.x,0,p.z-edge.a.z};
                return iron::length(delta-axis*std::clamp(iron::dot(delta,axis),0.f,length));
            };
            if(gap(from)<=.85f && gap(to)<=.85f && std::abs(iron::dot(axis,motion*(1.f/distance)))>=.5f)return true;
        }
        return false;
    }

    // Corners and narrow halls can remove the preferred flank, so try both
    // sides and the near face of the target.
    std::optional<Vec3> chooseLanding(const dungeon::DungeonRoom& room,Vec3 enemy,float yaw,
                                      std::span<const Vec3> residents) const {
        const auto radial=iron::unit(Vec3{start.x-enemy.x,0,start.z-enemy.z},
                                     iron::rotate(iron::angles(yaw),{0,0,1}));
        const float angle=maneuver==Maneuver::Backflip?.50f:
                          maneuver==Maneuver::Cartwheel?1.45f:1.05f;
        const float radius=maneuver==Maneuver::Backflip?1.14f:.86f;
        for(float turn:{angle*side,-angle*side,0.f,2.2f*side,-2.2f*side,iron::pi}){
            const Vec3 foot=enemy+iron::rotate(iron::angles(turn),radial)*radius;
            constexpr float clearance=.12f;
            if(!room.lineOfSight(start,foot) || !room.lineOfSight(foot,enemy))continue;
            // Trace both sides of the head so a turn around a concave wall
            // cannot put one eye inside the masonry.
            constexpr std::array<Vec3,4> margins{{{clearance,0,0},{-clearance,0,0},
                                                  {0,0,clearance},{0,0,-clearance}}};
            const auto from=maneuver==Maneuver::Teleport?foot:start;
            if(std::any_of(margins.begin(),margins.end(),[&](Vec3 offset){
                return !room.lineOfSight(from+offset,foot+offset);
            }))continue;
            const auto& obstacle=room.obstacle;
            if(obstacle.kind==dungeon::BodyMove::Duck || obstacle.kind==dungeon::BodyMove::Ladder){
                dungeon::Hazard barrier;
                barrier.center=obstacle.center;
                barrier.forward=obstacle.forward;
                if(barrier.crossesBox(from,foot,obstacle.halfDepth+clearance,0,
                                      obstacle.halfWidth+clearance))continue;
            }
            if(!clearsBody(foot,enemy) || std::any_of(residents.begin(),residents.end(),
                [&](Vec3 resident){return !clearsBody(foot,resident);}))continue;
            return Vec3{foot.x,room.height(foot.x,foot.z)+eyeHeight,foot.z};
        }
        return std::nullopt;
    }

    void pose(const dungeon::DungeonRoom& room,float t) {
        // Reserve the end of the travelling beat for lining up a physical hit.
        t=!hasLanding || maneuver==Maneuver::Teleport?1.f:std::clamp(t/.72f,0.f,1.f);
        const float smooth=t*t*(3-2*t);
        const auto yaw=fromYaw+std::remainder(toYaw-fromYaw,2*iron::pi)*smooth;
        auto head=start+(landing-start)*smooth;
        head.y=room.height(head.x,head.z)+eyeHeight;
        iron::Quaternion spin{};
        if(t>0 && t<1 && (maneuver==Maneuver::Cartwheel || maneuver==Maneuver::Backflip)){
            const bool cart=maneuver==Maneuver::Cartwheel;
            // Leave clearance below the 2.32 m spring of the corridor vault.
            // Tall and seated players retain their measured eye height.
            const float lift=std::clamp(2.22f-eyeHeight,0.f,cart?.27f:.39f);
            head.y+=lift*std::sin(iron::pi*t);
            spin=hands::axisAngle(cart?Vec3{0,0,side}:Vec3{1,0,0},2*iron::pi*smooth);
        }else if(t>0 && t<1 && (maneuver==Maneuver::WallRun || maneuver==Maneuver::Slide || maneuver==Maneuver::WallKick)){
            const float arc=std::sin(iron::pi*t);
            if(maneuver==Maneuver::WallRun){
                head.y+=std::clamp(2.22f-eyeHeight,0.f,.22f)*arc;
                spin=hands::axisAngle({0,0,side},.32f*arc);
            }else if(maneuver==Maneuver::WallKick){
                head.y+=std::clamp(2.22f-eyeHeight,0.f,.30f)*arc;
                spin=hands::axisAngle({0,0,side},.16f*arc);
            }else head.y-=std::min(.12f,std::max(0.f,eyeHeight-.55f))*arc;
        }
        transform.q=iron::compose(iron::angles(yaw),iron::compose(spin,iron::angles(-initialYaw)));
        transform.p=head-iron::rotate(transform.q,anchor.p);
        travelling=t<1;
    }

public:
    void begin(Pose worldHead) {
        *this={};
        running=true;
        anchor=worldHead;
        initialYaw=bearing(iron::rotate(anchor.q,{0,0,-1}),0);
        start=landing=anchor.p;
        fromYaw=toYaw=initialYaw;
    }

    void step(const dungeon::DungeonRoom& room,Vec3 enemyFeet,int64_t beat,float phase,
              std::span<const Vec3> residents={},bool allowTravel=true,std::optional<Vec3> trackedEye={},int style=0) {
        jumped=false;
        airborneApex=false;
        delta={};
        if(!running || beat<0 || !std::isfinite(phase))return;
        airborneApex=travelling && (maneuver==Maneuver::WallRun || maneuver==Maneuver::WallKick || maneuver==Maneuver::Backflip || maneuver==Maneuver::Cartwheel) && phase>.28f && phase<.44f;
        const Pose previous=transform;
        if(!count)eyeHeight=anchor.p.y-room.height(anchor.p.x,anchor.p.z);

        // The first contact is an immediate blink into reach. After that each
        // odd beat carries a move and each even beat holds its landing.
        const int64_t travelBeat=(beat%2)?beat:beat-1;
        if(count && travelBeat>lastTravelBeat && !allowTravel && !travelling){
            lastTravelBeat=travelBeat;
            return;
        }
        if(!count || travelBeat>lastTravelBeat){
            start=landing;
            if(trackedEye){
                // A physical dodge can leave the eye offset from the last
                // planned landing. Sweep and rotate about the actual eye.
                start=hands::apply(previous,*trackedEye);
                anchor.p=*trackedEye;
                eyeHeight=start.y-room.height(start.x,start.z);
            }
            fromYaw=toYaw;
            constexpr Maneuver standard[]{Maneuver::Teleport,Maneuver::Zoom,Maneuver::Backflip,Maneuver::Cartwheel};
            constexpr Maneuver corridor[]{Maneuver::Zoom,Maneuver::Slide,Maneuver::WallRun,Maneuver::Zoom};
            constexpr Maneuver fury[]{Maneuver::Teleport,Maneuver::Zoom,Maneuver::Backflip,Maneuver::Zoom};
            constexpr Maneuver wallrun[]{Maneuver::WallRun,Maneuver::WallKick,Maneuver::WallRun,Maneuver::Slide};
            constexpr Maneuver chain[]{Maneuver::Zoom,Maneuver::WallRun,Maneuver::Zoom,Maneuver::Cartwheel};
            const auto* sequence=style==1?corridor:style==2?fury:style==3?wallrun:style==4?chain:standard;
            const bool leavingWall=maneuver==Maneuver::WallRun && hasLanding;
            maneuver=sequence[count%4];
            if(maneuver==Maneuver::WallKick && !leavingWall)maneuver=Maneuver::Zoom;
            if(style==3 && counterSlingshot){maneuver=Maneuver::WallRun;counterSlingshot=false;}
            side=(count/2)%2?-1.f:1.f;
            auto next=chooseLanding(room,enemyFeet,fromYaw,residents);
            // Engagement can begin on sight of a flanker while the lead is
            // still around a corner. Land beside a visible member of the
            // group when the requested station has no clear approach.
            if(!next){
                float nearest=std::numeric_limits<float>::infinity();
                for(Vec3 other:residents){
                    const auto distance=std::hypot(other.x-start.x,other.z-start.z);
                    if(distance>=nearest || !room.lineOfSight(start,other))continue;
                    if(auto flank=chooseLanding(room,other,fromYaw,residents)){
                        enemyFeet=other;next=flank;nearest=distance;
                    }
                }
            }
            // A wall-run must actually follow a nearby wall in the generated
            // room. Use an ordinary swept move when a doorway or broad hall
            // cannot supply that contact.
            if(maneuver==Maneuver::WallRun && next && !followsWall(room,start,*next)){
                maneuver=Maneuver::Zoom;
                next=chooseLanding(room,enemyFeet,fromYaw,residents);
            }
            hasLanding=next.has_value();
            landing=next.value_or(start);
            toYaw=hasLanding?bearing(enemyFeet-landing,fromYaw):fromYaw;
            lastTravelBeat=travelBeat;
            jumped=hasLanding && maneuver==Maneuver::Teleport;
            ++count;
        }else if(!travelling)return;
        pose(room,beat%2?phase:1.f);
        delta.q=iron::compose(transform.q,hands::inverse(previous.q));
        delta.p=transform.p-iron::rotate(delta.q,previous.p);
    }

    Pose map(Pose explorationWorldPose) const {
        if(!running)return explorationWorldPose;
        return {hands::apply(transform,explorationWorldPose.p),iron::compose(transform.q,explorationWorldPose.q)};
    }
    Pose frameChange() const {return delta;}
    bool moving() const {return travelling;}
    bool apex() const {return airborneApex;}
    void slingshot() {if(running)counterSlingshot=true;}
    bool discontinuity() const {return jumped;}
    bool active() const {return running;}
    void end() {*this={};}
};
}
