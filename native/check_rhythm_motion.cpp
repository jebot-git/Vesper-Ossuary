#include "rhythm_motion.hpp"
#include "vr_motion.hpp"
#include <iostream>

using namespace vesper;
using namespace vesper::vr;
using rhythm::CombatMotion;

static void require(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}

int main() try {
    dungeon::DungeonRoom room;
    room.floors.push_back({-5,5,-5,5});
    const Pose entry{{.3f,1.57f,2.6f},iron::angles(.32f)};
    const Pose grip{hands::apply(entry,{.24f,-.25f,-.42f}),entry.q};
    const Vec3 bladeTip{0,0,-.70f};
    CombatMotion motion;
    WeightedWeapon blade;
    blade.step(.01f,grip,bladeTip,.8f);
    motion.begin(entry);
    const std::array<Vec3,3> enemies{{{0,0,0},{1.6f,0,-1.f},{-1.f,0,-.6f}}};
    const auto relative=iron::rotate(hands::inverse(entry.q),grip.p-entry.p);
    for(int beat=0;beat<9;++beat){
        Pose beatStart{},middle{};
        const auto enemy=enemies[((beat+1)/2)%enemies.size()];
        for(int frame=0;frame<50;++frame){
            const auto before=motion.map(grip);
            motion.step(room,enemy,beat,frame/50.f);
            const auto change=motion.frameChange();
            const auto head=motion.map(entry),hand=motion.map(grip);
            require(length(hands::apply(change,before.p)-hand.p)<.0001f,"frame delta lost the tracked hand");
            require(length(iron::rotate(hands::inverse(head.q),hand.p-head.p)-relative)<.0001f,
                    "hand changed relative to head during maneuver");
            require(room.walkable(head.p),"choreography left the chamber");
            blade.reframe(change);
            const auto swing=blade.step(.01f,hand,bladeTip,.8f);
            require(!swing.started && !swing.parrying,"scripted travel counted as a physical stroke");
            if(frame==0)beatStart=head;
            if(frame==18)middle=head;
            if((beat==0 || beat==7) && !frame)require(motion.discontinuity(),"teleport missing on the entry beat");
            if(frame>=36)require(!motion.moving(),"travel continued into the strike window");
        }
        const auto landed=motion.map(entry);
        require(std::abs(landed.p.y-entry.p.y)<.0001f,"maneuver did not land at eye height");
        if(beat%2){
            const auto flat=Vec3{landed.p.x-enemy.x,0,landed.p.z-enemy.z};
            require(length(flat)<=1.15f,"arrived outside melee reach");
        }
        if(beat==1){
            require(length(landed.p-beatStart.p)>.5f && length(middle.p-(beatStart.p+landed.p)*.5f)<.001f,
                    "zoom did not travel between foes continuously");
        }
        if(beat==3 || beat==5){
            require(iron::rotate(middle.q,{0,1,0}).y<-.99f && middle.p.y>entry.p.y+.24f,
                    "acrobat missed its inverted airborne pose");
            const auto forward=iron::rotate(middle.q,{0,0,-1});
            const auto startForward=iron::rotate(beatStart.q,{0,0,-1});
            const auto endForward=iron::rotate(landed.q,{0,0,-1});
            const auto middleFacing=iron::unit(startForward+endForward,startForward);
            require(iron::dot(forward,middleFacing)*(beat==3?-1.f:1.f)>.98f,
                    "backflip and cartwheel used the wrong rotation axis");
        }
    }
    motion.end();
    require(!motion.active() && length(motion.map(entry).p-entry.p)<.0001f &&
            length(motion.map(grip).p-grip.p)<.0001f,"ending combat did not restore exploration");
    motion.begin(entry);motion.step(room,enemies[1],44,.3f);motion.end();
    require(!motion.active() && length(motion.map(entry).p-entry.p)<.0001f,"second engagement accumulated combat offsets");
    // Moving physically after the first landing must become the origin of
    // the next virtual sweep, including the hand's rigid head-relative pose.
    dungeon::DungeonRoom tight;
    tight.floors={{-.8f,.8f,-3.f,3.f}};
    const Pose tracked{{0,1.6f,2.4f},{}};
    Pose moved=tracked; moved.p.x+=.30f;
    Pose movedHand=moved; movedHand.p=movedHand.p+Vec3{.12f,-.25f,-.3f};
    motion.begin(tracked);
    motion.step(tight,{0,0,0},0,0.f,{},true,tracked.p);
    const auto before=motion.map(moved);
    motion.step(tight,{0,0,-.8f},1,0.f,{},false,moved.p);
    require(length(motion.map(moved).p-before.p)<.0001f,"disabled travel recentered physical head");
    motion.step(tight,{0,0,-.8f},3,0.f,{},true,moved.p);
    require(length(motion.map(moved).p-before.p)<.0001f,"maneuver snapped away from actual tracked head");
    const auto offset=movedHand.p-moved.p;
    for(int frame=0;frame<50;++frame){
        motion.step(tight,{0,0,-.8f},3,frame/50.f,{},true,moved.p);
        const auto eye=motion.map(moved),hand=motion.map(movedHand);
        require(tight.walkable(eye.p),"reanchored maneuver crossed wall");
        require(length(iron::rotate(hands::inverse(eye.q),hand.p-eye.p)-offset)<.0001f,
                "reanchored maneuver changed head-to-hand offset");
    }
    require(length(motion.map(moved).p-before.p)>.05f,"allowed reanchored maneuver did not move");
    motion.end();
    dungeon::DungeonRoom split;
    split.floors={{-1,1,-1,3},{2,4,-1,3}};
    motion.begin(entry);
    for(int beat=0;beat<10;++beat){
        motion.step(split,{3,0,1},beat,.35f);
        require(split.lineOfSight(entry.p,motion.map(entry).p),"motion crossed a wall toward an occluded enemy");
    }
    // Block the preferred flank with a second resident and check the whole
    // route, including both eye positions, down a one-metre aisle.
    dungeon::DungeonRoom aisle;
    aisle.floors={{-.5f,.5f,-3,3}};
    const std::array<Vec3,2> aisleFoes{{{0,0,0},{0,0,.86f}}};
    for(float height:{.85f,1.60f,2.18f}){
        Pose seated{{0,height,2.62f},{}};
        motion.begin(seated);
        motion.step(aisle,aisleFoes.front(),-1,.8f,aisleFoes);
        require(length(motion.map(seated).p-seated.p)<.0001f,"entry moved before first charted beat");
        for(int beat=0;beat<8;++beat)for(int frame=0;frame<50;++frame){
            motion.step(aisle,aisleFoes[(beat+1)/2%2],beat,frame/50.f,aisleFoes);
            const auto head=motion.map(seated);
            for(auto foe:aisleFoes)
                require(std::hypot(head.p.x-foe.x,head.p.z-foe.z)>.38f,"swept through another enemy");
            for(float ipd:{-.034f,.034f})
                require(aisle.walkable(hands::apply(head,{ipd,0,0})),"stereo eye clipped a narrow wall");
            require(head.p.y<=2.221f && head.p.y>=height-.001f,"clearance failed for measured eye height");
            if(!beat && !frame)
                require(length(head.p-seated.p)>.8f,"opening blink did not find a free flank");
        }
    }
    // Room 58 in this measured floor has a right-angle approach. The
    // flanker can see the arriving player before the lead becomes visible.
    dungeon::DungeonLayout bend(824,{2.f,1.5f});
    bend.enter(58);
    const auto& corridor=bend.room();
    const Pose arrival{corridor.path.front()+Vec3{0,1.66f,0},{}};
    const std::array<Vec3,3> group{corridor.path.back(),corridor.path[2],
                                   corridor.path.back()-Vec3{.65f,0,0}};
    require(!corridor.lineOfSight(arrival.p,group[0]) && corridor.lineOfSight(arrival.p,group[1]),
            "bent gallery no longer stages the visible-flanker case");
    motion.begin(arrival);
    motion.step(corridor,group[0],0,0,group);
    require(motion.discontinuity() && length(motion.map(arrival).p-arrival.p)>1.f &&
            corridor.lineOfSight(motion.map(arrival).p,group[1]),
            "opening blink stalled when only a flanker was reachable");
    std::cout<<"Combat choreography, tracked weapon history and exploration reset passed\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
