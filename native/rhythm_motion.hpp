// A beat-driven rigid transform layered over the frozen exploration chart.
#pragma once
#include "dungeon_layout.hpp"
#include <span>

namespace vesper::vr::rhythm {

enum class Maneuver { Teleport, Zoom, Backflip, Cartwheel };

class CombatMotion {
    using Pose = hands::Pose;
    using Vec3 = iron::Vec3;

    bool running=false, travelling=false, jumped=false, hasLanding=false;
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
              std::span<const Vec3> residents={},bool allowTravel=true,std::optional<Vec3> trackedEye={}) {
        jumped=false;
        delta={};
        if(!running || beat<0 || !std::isfinite(phase))return;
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
            maneuver=static_cast<Maneuver>(count%4);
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
    bool discontinuity() const {return jumped;}
    bool active() const {return running;}
    void end() {*this={};}
};
}
