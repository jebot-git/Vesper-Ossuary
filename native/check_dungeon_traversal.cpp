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
void ladder(bool reverse,bool optical){
    const auto o=obstacle(BodyMove::Ladder);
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
    frame(rail,true,end);
    require(!body.gripping[0] && body.lift==begin,"tracking acquisition grabbed a rung");
    frame(rail+Vec3{.4f,0,0},false,end);frame(rail+Vec3{.4f,0,0},true,end);
    require(!body.gripping[0],"gripped empty air");
    bool checkedPause=false;
    for(int stroke=0;stroke<6 && body.farSide==reverse;++stroke){
        // As the rider rises, a physical pull keeps the virtual hand on the
        // same iron rung. Releasing it lets the player reach for another one.
        rail=o.rung(reverse?5:4);
        frame(rail,false,end);
        frame(rail,true,end);
        require(body.gripping[0],"missed reachable rung");
        const float height=body.lift;
        for(int i=1;i<=14 && body.farSide==reverse;++i){
            const auto hand=rail+Vec3{0,-direction*.018f*i+body.lift-height,0};
            frame(hand,true,end);
        }
        if(!checkedPause && body.lift>.06f && body.lift<o.rise-.06f){
            require(!body.allowsEntry(o) && !body.allowsExit(o),"escaped a mid-climb checkpoint");
            const auto held=body.step(o,feet,end+Vec3{3,0,4},1.63f,0,{});
            require(std::abs(o.side(held))<o.halfDepth+.001f && std::abs(held.x)<.20f,"mid-climb drifted from ladder");
            require(!body.gripping[0],"pause retained tracked grip");
            BodyTraversal restored;
            restored.restore(o,body.farSide,body.lift);
            require(!restored.gripping[0] && restored.lift==body.lift,"mid-climb restore lost height or restored grip");
            body=restored;
            checkedPause=true;
        }
    }
    require(checkedPause,"never suspended between landings");
    require(body.farSide!=reverse && std::abs(body.lift-(reverse?0:o.rise))<.001f,"climb did not reach destination dock");
}
}
int main()try{
    duckAndJump(BodyMove::Duck);duckAndJump(BodyMove::Hop);
    for(bool reverse:{false,true})for(bool optical:{false,true})ladder(reverse,optical);
    std::cout<<"Bidirectional duck, hop, controller and optical ladder strokes passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
