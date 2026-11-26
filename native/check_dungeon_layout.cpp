#include "dungeon_layout.hpp"
#include "room_definition.hpp"
#include <iostream>
#include <set>

using namespace vesper::dungeon;
namespace {
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
bool near(Vec3 a,Vec3 b,float eps=.0005f){return iron::length(a-b)<eps;}
void sample(DungeonLayout& layout,Vec3 a,Vec3 b){
    int count=std::max(1,int(std::ceil(iron::length(b-a)/.035f)));
    for(int i=1;i<=count;i++){
        auto point=i==count?b:a+(b-a)*(float(i)/count);
        point.y=1.66f;
        layout.step(point,1.f/90);
        const auto world=layout.world(point);
        require(layout.room().walkable(world),"view left rendered floor");
        require(std::abs(world.y-layout.room().height(world.x,world.z)-point.y)<.0005f,"floor missed camera");
        const auto hand=point+Vec3{.17f,-.34f,-.32f};
        require(near(layout.world(hand)-world,iron::rotate(iron::angles(layout.yaw()),hand-point)),"tracking scale or hand rotation changed");
        auto pose=layout.world(vesper::hands::Pose{hand,iron::angles(.7f,-.8f,.15f)});
        require(near(pose.p,layout.world(hand)),"position did not match hand pose");
    }
}
void follow(DungeonLayout& layout,int n,bool reverse){
    auto path=layout.stagePath(n);
    if(reverse)std::reverse(path.begin(),path.end());
    for(size_t i=1;i<path.size();++i){
        sample(layout,path[i-1],path[i]);
        if(n==8 && i==1){
            auto onDeck=path[i];onDeck.y=1.66f;
            for(int frame=0;frame<310;++frame)layout.step(onDeck,1.f/90);
            const auto* c=layout.carrier();
            require(c && !c->moving && c->aboard && (reverse?c->progress==0:c->progress==1),"pump cage failed to dock");
        }
    }
}
void pumpCage(){
    DungeonLayout lift(11,{3,2.5f});
    lift.enter(8);
    auto path=lift.stagePath(8);
    Vec3 center=path[1];center.y=1.63f;
    auto entrance=path.front();entrance.y=1.63f;
    lift.step(entrance,0);sample(lift,path[0],path[1]);
    for(int i=0;i<100;++i)lift.step(center,.01f);
    const auto ride=*lift.carrier();
    require(ride.moving && ride.aboard && ride.deckY>.4f && ride.deckY<1.3f,"stationary rider did not rise");
    auto eye=lift.world(center);
    require(std::abs(eye.y-1.63f-ride.deckY)<.001f,"cage lost tracked head");
    auto revision=lift.revision();
    lift.interrupt();
    for(int i=0;i<30;++i)lift.step(center,0);
    require(near(lift.world(center),eye) && lift.revision()==revision,"paused or recentered cage jumped");
    DungeonLayout resumed(11,{3,2.5f});
    resumed.enter(8);resumed.restoreCarrier(ride.progress,ride.targetUpper,ride.aboard);
    resumed.step(center,0);
    require(near(resumed.world(center),eye)&&resumed.carrier()->moving,"mid-stroke save lost rider");
    resumed.setBounds({3.4f,2.9f});
    center=resumed.stagePath(8)[1];center.y=1.63f;
    resumed.step(center,0);
    require(std::abs(resumed.world(center).y-eye.y)<.001f && resumed.carrier()->aboard,"resized cage lost stroke");
    // Stepping into the destination shaft before the car docks holds the rider
    // inside the cage. It takes a fresh physical step after docking to leave.
    sample(lift,path[1],path[2]);
    auto outside=path[2];outside.y=1.63f;
    for(int i=0;i<320;++i)lift.step(outside,.01f);
    require(lift.index()==8 && lift.carrier()->aboard && lift.carrier()->progress==1.f,"escaped a moving cage");
    require(lift.carrier()->contains(lift.world(outside)),"early dismount entered upper landing");
    sample(lift,path[2],path[1]);sample(lift,path[1],path[2]);
    require(lift.index()==9,"could not dismount after a fresh physical step");
}
void run(Playspace area,uint32_t seed){
    DungeonLayout layout(seed,area),same(seed,area);
    layout.step({0,1.66f,0});
    std::set<int> styles;
    int folds=0,stairRooms=0,bridges=0;
    for(int i=0;i<DungeonLayout::roomCount;++i){
        require(layout.index()==i,"missed forward gate");
        auto& room=layout.room();styles.insert(room.level);
        auto path=layout.stagePath(i);
        require(path.size()==same.stagePath(i).size(),"bad repeatability");
        for(size_t j=0;j<path.size();++j){
            require(near(path[j],same.stagePath(i)[j]),"seed changed geometry");
            require(std::abs(path[j].x)<area.width*.5f && std::abs(path[j].z)<area.depth*.5f,"physical path outside rectangle");
            if(j)require(room.lineOfSight(room.path[j-1],room.path[j]),"route crosses obstacle");
        }
        if(room.part==1){
            float hi=-1000,lo=1000;
            for(const auto& p:room.path){hi=std::max(hi,p.y);lo=std::min(lo,p.y);}
            require(hi-lo>.035f,"stairs did not change player elevation");++stairRooms;
        }
        if(room.part==2 && i!=8){
            require(room.floors.front().surface==Surface::Bridge && room.path.front().y>1.f,"bridge deck missing");++bridges;
        }
        require(!room.edges.empty(),"no collision boundaries");
        for(const auto& e:room.edges){
            auto m=(e.a+e.b)*.5f;
            Vec3 along=e.b-e.a;
            auto n=iron::unit(Vec3{-along.z,0,along.x});
            require(room.walkable(m+n*.001f) && !room.walkable(m-n*.001f),"edge orientation disagrees with floor");
        }
        auto yaw=layout.yaw();
        follow(layout,i,false);
        if(layout.yaw()!=yaw)++folds;
        auto end=path.back();end.y=1.66f;
        auto before=layout.index();
        for(int n=0;n<12;++n)layout.step(end);
        require(layout.index()==before,"standing on portal retriggered");
    }
    require(layout.complete()&&styles.size()==8&&bridges==7&&stairRooms==8&&folds>=8,"incomplete descent");
    for(int i=DungeonLayout::roomCount-1;i>0;--i){
        follow(layout,i,true);require(layout.index()==i-1,"missed return gate");
    }
}
}
int main() try {
    {
        vesper::vr::RoomDefinition setup;
        std::array<vesper::hands::Input,2> hands{};
        hands[1].grip=vesper::hands::Pose{};
        auto mark=[&](Vec3 p){
            hands[1].grip->p=p;hands[1].trigger=0;setup.sample(hands);
            hands[1].trigger=1;setup.sample(hands);setup.sample(hands);
        };
        mark({4,1,2});mark({4,1,2});require(setup.count==1,"reject tiny width");
        mark({4,1,5});mark({4,1,3});require(setup.count==2,"reject collinear third mark");
        mark({2,1,5});require(setup.count==3 && !setup.result,"wait for explicit confirmation");
        mark({});auto r=setup.result.value();
        require(near(r.origin.p,{3,0,3.5f}) && r.area.width==3 && r.area.depth==2,"translated room calibration");
        require(near(iron::rotate(r.origin.q,{1,0,0}),{0,0,1}),"rotated room calibration");
        hands[0].menuDown=true;setup.sample(hands);require(!setup.result && setup.count==0,"redraw");
    }

    for(auto area:{Playspace{.60f,.60f},Playspace{1.5f,2.25f},Playspace{2.4f,2.4f},Playspace{3.6f,2.f},Playspace{3.f,5.f}})
        for(auto seed:{0u,27u,35028u})run(area,seed);
    pumpCage();
    DungeonLayout d(47,{3,3});
    d.enter(4);const auto rev=d.revision();
    d.step({1.39f,1.71f,1.34f});
    require(d.room().walkable(d.world(Vec3{1.39f,1.71f,1.34f}))&&d.index()==4,"spawn outside foyer");
    d.interrupt();auto revision=d.revision();auto ex=d.stagePath(4).back();ex.y=1.71f;d.step(ex);
    require(d.index()==4&&d.revision()>=revision&&revision>=rev,"recenter crossed a portal");
    d.setBounds({2.3f,3.1f});require(d.index()==4&&d.revision()>revision,"boundary update lost chamber");
    auto p=d.stagePath(4).front();p.y=1.7f;d.step(p);
    revision=d.revision();
    require(!d.step(p)&&d.revision()==revision,"stationary frame rebuilt geometry");

    d.enter(23,true);d.setBounds({2.8f,2.1f});
    require(d.index()==23 && d.complete(),"lost completed checkpoint on resize");
    bool invalid=false;try{d.enter(11,true);}catch(const std::invalid_argument&){invalid=true;}
    require(invalid&&d.index()==23&&d.complete(),"accepted impossible checkpoint");

    // Cross the exit plane past a jamb and above its arch, then approach it
    // normally. Neither clipping nor aerial tracking jitter may advance a room.
    DungeonLayout gate(41,{3.f,3.f});gate.enter(3);
    const auto guide=gate.stagePath(3);
    auto dir=iron::unit(guide.back()-guide[guide.size()-2]);
    auto side=Vec3{-dir.z,0,dir.x};
    auto end=guide.back();auto approach=end-dir*.22f;
    gate.step(approach+Vec3{0,1.66f,0});
    auto wide=approach+side*(gate.room().halfWidth+.11f);
    sample(gate,approach,wide);sample(gate,wide,wide+dir*.32f);
    require(gate.index()==3,"passed portal outside arch");
    gate.interrupt();gate.step(approach+Vec3{0,3.1f,0});gate.step(end+dir*.04f+Vec3{0,3.1f,0});
    require(gate.index()==3,"passed above portal arch");
    gate.interrupt();gate.step(approach+Vec3{0,-.18f,0});
    auto constrained=gate.world(approach+Vec3{0,-.18f,0});
    require(constrained.y>=gate.room().height(constrained.x,constrained.z)+.04f,"underground headset");
    gate.step(approach+Vec3{0,1.66f,0});sample(gate,approach,end+dir*.02f);
    require(gate.index()==4,"valid approach failed after rejected crossings");

    DungeonRoom u;u.floors={{0,.3f,0,2},{0,1.1f,1.7f,2},{.8f,1.1f,0,2}};
    Vec3 a{.15f,0,.2f},b{.95f,0,.2f};
    require(!u.lineOfSight(a,b)&&u.walk(a,b).x<.31f,"crossed the void between disconnected edges");
    require(u.lineOfSight({.15f,0,1.85f},{.95f,0,1.85f}),"overlapping ground blocked LOS");
    std::cout<<"All 24 forward and backward rooms across 15 seed/playspace combinations passed\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
