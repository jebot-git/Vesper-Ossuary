#include "dungeon_traversal.hpp"
#include <iostream>

namespace {
using namespace vesper;
using namespace vesper::dungeon;
using Inputs=std::array<hands::Input,2>;
constexpr float dt=1.f/90;
void require(bool condition,const char* error){if(!condition)throw std::runtime_error(error);}

BodyObstacle obstacle(BodyMove move){
    const int district=move==BodyMove::Duck?0:move==BodyMove::Hop?1:2;
    auto o=BodyObstacle::generate(0,district,12,{{0,0,-.5f},{0,0,.5f}},.40f);
    require(o.kind==move,"wrong movement generated");
    return o;
}
void duckAndJump(BodyMove move){
    const auto o=obstacle(move);
    BodyTraversal body;
    for(bool reverse:{false,true}){
        body.enter(reverse,o);
        Vec3 start=o.center+o.forward*(reverse?.33f:-.33f),end=o.center*2-start;
        body.step(o,start,start,1.6f,dt,{});
        auto held=body.step(o,start,end,1.6f,dt,{});
        require(o.side(held)*(reverse?-1:1)<0,"ordinary walk passed the obstacle");
        if(move==BodyMove::Hop){
            body.step(o,held,end,1.45f,dt,{});
            held=body.step(o,held,end,1.6f,dt,{});
            require(body.farSide==reverse,"straightening after crouch faked jump");
            held=body.step(o,held,end,1.64f,dt,{});
            held=body.step(o,held,end,1.68f,dt,{});
        }else held=body.step(o,held,end,o.clearance-.08f,dt,{});
        require(iron::length(held-end)<.001f && body.farSide!=reverse,"gesture did not unblock tracked sweep");
        require(reverse?body.allowsEntry(o):body.allowsExit(o),"wrong portal permission after crossing");
    }
}
// Track a takeoff before reaching the sill, then stop on top long enough for
// the flight window to expire before stepping down the other side.
void measuredHop(float tick,bool reverse){
    const auto o=obstacle(BodyMove::Hop);
    BodyTraversal body;body.enter(reverse,o);
    const float direction=reverse?-1.f:1.f;
    const auto at=[&](float station){return o.center+o.forward*(station*direction);};
    Vec3 feet=at(-.60f);
    auto frame=[&](float height,float target){
        feet=body.step(o,feet,at(target),height,tick,{});
        return o.side(feet)*direction;
    };
    constexpr float standing=1.54f;
    for(int n=0;n<30;++n)frame(standing+.003f*std::sin(.15f*n),-.60f);
    require(!body.airborne,"head jitter triggered a hop");
    for(float t=0;t<.12f;t+=tick)frame(standing+.48f*t,-.60f);
    require(body.airborne,"missed small tracked takeoff");
    float peak=0;
    for(float t=0;t<.46f;t+=tick){
        const float rise=std::max(0.f,.055f-t*.30f);
        frame(standing+rise,std::min(0.f,-.60f+t*1.7f));
        peak=std::max(peak,body.jumpOffset+rise);
    }
    require(peak>.18f && peak<.29f,"assisted jump missing or counted physical height twice");
    for(int i=0;i<100;++i)frame(standing,0);
    require(!body.airborne && std::abs(o.side(feet))<.001f && std::abs(body.jumpOffset-o.clearance)<.002f,
        "landing on sill returned player to near side");
    frame(standing,.22f);
    require(body.farSide!=reverse,"could not step down after landing on blocker");
    for(int i=0;i<30;++i)frame(standing,.25f);
    require(body.jumpOffset==0,"floor height retained the sill offset");
    require(frame(standing,-.3f)>0,"ordinary return step bypassed uncleared sill");
    body.interrupt();
    frame(standing+.18f,-.3f);
    require(!body.airborne && body.farSide!=reverse,"tracking reacquisition faked a hop");
}
void ladder(bool reverse,bool optical){
    const auto o=obstacle(BodyMove::Ladder);
    require(o.rise>=2.40f && o.rungCount()>=11,"taller ladder did not meet >= 2.4 m rise and dynamic rung count");
    BodyTraversal body;
    body.enter(reverse,o);
    const int direction=reverse?-1:1;
    const Vec3 start=o.center-o.forward*(.26f*direction),end=o.center+o.forward*(.26f*direction);
    auto feet=start;
    Inputs hands{};
    auto frame=[&](Vec3 p,bool grip,Vec3 target){
        auto& hand=hands[0];
        if(optical){
            hand.optical[hands::Palm].positionValid=true;
            hand.optical[hands::Palm].pose.p=p;
            for(int i:{hands::ThumbTip,hands::MiddleTip}){
                hand.optical[i].positionValid=true;
                hand.optical[i].pose.p=p+Vec3{i==hands::ThumbTip?0.f:(grip?.012f:.082f),0,0};
            }
        }else {hand.grip=hands::Pose{p,{}};hand.squeeze=grip?1:0;}
        feet=body.step(o,feet,target,1.63f,dt,hands);
    };
    const float begin=body.lift;
    auto rail=o.rung(reverse?6:3);
    frame(rail,true,start);
    require(!body.gripping[0] && body.lift==begin,"tracking acquisition grabbed a rung");
    frame(rail+Vec3{.4f,0,0},false,start);frame(rail+Vec3{.4f,0,0},true,start);
    require(!body.gripping[0],"gripped empty air");
    const Vec3 stance=start+o.rungAxis()*.12f;
    bool checkedPause=false;
    const int maxStrokes=std::max(12,int(std::ceil(o.rise/.18f))+4);
    for(int stroke=0;stroke<maxStrokes && std::abs(body.lift-(reverse?0:o.rise))>.001f;++stroke){
        // Alternate between a rung and the rail halfway between two rungs.
        rail=o.rung(reverse?5:4);
        if(stroke%2)rail=rail+o.rungAxis()*o.rungHalfWidth()+Vec3{0,.135f,0};
        frame(rail,false,stance);
        frame(rail,true,stance);
        require(body.gripping[0],"missed reachable ladder grip");
        const float height=body.lift;
        for(int i=1;i<=14;++i){
            const auto hand=rail+Vec3{0,-direction*.018f*i+body.lift-height,0};
            const auto lean=stance+o.rungAxis()*(i*.004f);
            frame(hand,true,lean);
            require(iron::length(feet-lean)<.0002f,"climbing forced eye to the ladder or snapped lateral movement");
            const float expected=std::clamp(height+direction*.018f*i,0.f,o.rise);
            require(std::abs(body.lift-expected)<.0002f,"climb height did not follow tracked hand displacement");
        }
        if(!checkedPause && body.lift>.06f && body.lift<o.rise-.06f){
            require(!body.allowsEntry(o) && !body.allowsExit(o),"escaped a mid-climb checkpoint");
            const auto held=body.step(o,feet,end+Vec3{3,0,4},1.63f,0,{});
            require(iron::length(held-feet)<.0002f,"pause moved the rider");
            require(!body.gripping[0],"pause retained tracked grip");
            BodyTraversal restored;
            restored.restore(o,body.farSide,body.lift);
            require(!restored.gripping[0] && restored.lift==body.lift,"mid-climb restore lost height or restored grip");
            body=restored;
            checkedPause=true;
        }
    }
    require(body.farSide==reverse,"reaching landing height advanced the rider");
    frame(rail,false,end);
    require(checkedPause,"never suspended between landings");
    require(body.farSide!=reverse && std::abs(body.lift-(reverse?0:o.rise))<.001f,"climb did not reach destination dock");
}
// A player may lean through the lip while it is still blocking forward travel.
// Completing a pull in that pose must move the eye vertically only.
void loadedLean(){
    const auto o=obstacle(BodyMove::Ladder);
    require(o.rise>=2.40f && o.rungCount()>=11,"taller ladder did not meet >= 2.4 m rise and dynamic rung count");
    BodyTraversal body;body.restore(o,false,o.rise-.05f);
    const Vec3 approach=o.center-o.forward*.30f;
    const Vec3 tracked=o.center+o.forward*.24f;
    Inputs hands{};
    auto rail=o.rung(5);
    hands[0].grip=hands::Pose{rail,{}};
    auto feet=body.step(o,approach,approach,1.65f,dt,hands);
    feet=body.step(o,feet,tracked,1.65f,dt,hands);
    const auto stop=feet;
    require(o.side(stop)<o.side(rail)-.12f,"head entered ladder face before topping out");
    hands[0].squeeze=1;
    feet=body.step(o,feet,tracked,1.65f,dt,hands);
    hands[0].grip->p.y-=.065f;
    feet=body.step(o,feet,tracked,1.65f,dt,hands);
    require(body.lift==o.rise && iron::length(stop-feet)<.0002f && !body.farSide,
            "stationary head swept across ladder on completing pull");
    hands[0].squeeze=0;
    feet=body.step(o,feet,tracked-o.forward*.02f,1.65f,dt,hands);
    require(iron::length(stop-feet)<.0002f,"leaning back after a climb towed the rider forward");
    const auto step=body.step(o,feet,tracked,1.65f,dt,hands);
    require(o.side(step)>o.side(feet) && o.side(step)-o.side(feet)<.041f,"first landing step teleported the player");
}

}
int main()try{
    loadedLean();
    duckAndJump(BodyMove::Duck);duckAndJump(BodyMove::Hop);
    for(bool reverse:{false,true})for(float hz:{72.f,90.f,120.f})measuredHop(1.f/hz,reverse);
    for(bool reverse:{false,true})for(bool optical:{false,true})ladder(reverse,optical);
    std::cout<<"Bidirectional duck, hop, controller and optical ladder strokes passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
