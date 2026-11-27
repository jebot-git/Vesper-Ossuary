#include "dungeon_layout.hpp"
#include "room_definition.hpp"
#include <iostream>
#include <set>

using namespace vesper::dungeon;
namespace {
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
bool near(Vec3 a,Vec3 b,float eps=.0005f){return iron::length(a-b)<eps;}
// Traverse the same grapple/pinch and physical head-motion path as the game.
void negotiate(DungeonLayout& layout,Vec3& head,Vec3 travel){
    const auto& obstacle=layout.room().obstacle;
    if(obstacle.kind==BodyMove::Walk)return;
    auto facing=iron::rotate(iron::angles(layout.yaw()),travel);
    const bool reverse=layout.traversal().farSide;
    if(iron::dot(facing,obstacle.forward)*(reverse?-1.f:1.f)<=0)return;
    auto eye=layout.world(head);
    if(std::abs(obstacle.side(eye))>.29f)return;
    if(obstacle.kind==BodyMove::Duck){head.y=1.08f;return;}
    if(obstacle.kind==BodyMove::Hop){
        layout.step(head,.02f);head.y+=.11f;return;
    }
    // Stroke from a reachable rung; release and reach again between pulls.
    for(int stroke=0;stroke<6;++stroke){
        const float y=layout.traversal().lift;
        if(reverse?y<.001f:y>=obstacle.rise-.001f)break;
        const auto i=int(std::lround((y+1.2f-.3f)/.27f));
        const auto rung=obstacle.rung(i);
        std::array<vesper::hands::Input,2> controls{};
        auto stageGrip=iron::rotate(iron::angles(-layout.yaw()),rung-layout.translation());
        controls[1].grip=vesper::hands::Pose{stageGrip,{}};
        layout.step(head,.02f,true,controls);
        controls[1].squeeze=1;layout.step(head,.02f,true,controls);
        for(int frame=0;frame<6;++frame){
            controls[1].grip->p.y+=reverse?.045f:-.045f;
            layout.step(head,.02f,true,controls);
        }
        controls[1].squeeze=0;layout.step(head,.02f,true,controls);
    }
}
void sample(DungeonLayout& layout,Vec3 a,Vec3 b){
    int count=std::max(1,int(std::ceil(iron::length(b-a)/.035f)));
    for(int i=1;i<=count;i++){
        auto point=i==count?b:a+(b-a)*(float(i)/count);
        point.y=1.66f;
        negotiate(layout,point,b-a);
        layout.step(point,1.f/90);
        const auto world=layout.world(point);
        require(layout.room().walkable(world),"view left rendered floor");
        require(layout.room().obstacle.kind==BodyMove::Ladder || std::abs(world.y-layout.room().height(world.x,world.z)-point.y)<.0005f,"floor missed camera");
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
void rollingCrossings(){
    using L=DungeonLayout;
    for(auto area:{Playspace{1,2},Playspace{2,1.5f},Playspace{5,5}})for(int slot:{10,13}){
        const int id=L::roomId(0,slot);
        L layout(137,area);layout.enter(id);
        const auto physical=layout.stagePath(id);
        const auto chord=physical.back()-physical.front();
        auto head=[&](float t){auto p=physical.front()+chord*t;p.y=1.64f;return p;};
        layout.step(head(.3f));
        const auto oldDeck=layout.room().platform.value();
        const auto oldEye=layout.world(head(.3f));
        sample(layout,head(.3f),head(.6f));
        const auto deck=layout.room().platform.value();
        const auto newEye=layout.world(head(.6f));
        const auto tracked=iron::rotate(iron::angles(layout.yaw()),chord*.30f);
        require(deck.progress>oldDeck.progress && deck.center.z<oldDeck.center.z,"platform stationary during measured step");
        require(layout.room().entry.center.z-layout.room().exit.center.z>std::max(area.width,area.depth),"platform chamber fits entirely inside stage");
        require(newEye.z<oldEye.z && (slot==10?tracked.z>0:tracked.x>0 && std::abs(tracked.z)<.001f),
            "backward or lateral step did not transport rider");
        const auto hand=head(.6f)+Vec3{.16f,-.33f,-.37f};
        require(near(layout.world(hand)-newEye,iron::rotate(iron::angles(layout.yaw()),hand-head(.6f))),"platform warped hand reach");
        L resumed(137,area);resumed.enter(id);resumed.restorePlatform(deck.riderFraction);
        resumed.step(head(.05f));require(resumed.room().platform->waitingForRider && near(resumed.room().platform->center,deck.center),"rebase drove platform");
        resumed.step(head(.6f));require(!resumed.room().platform->waitingForRider && near(resumed.world(head(.6f)),newEye),"lost restored moving platform position");
        resumed.step(head(.65f),.02f,false);
        require(near(resumed.room().platform->center,deck.center),"pause advanced moving platform");
        resumed.step(head(.6f));
        sample(resumed,head(.6f),head(0));
        require(resumed.index()==layout.previousRoom(id),"could not return across platform");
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
void run(Playspace area,uint32_t seed,bool expanded=false){
    DungeonLayout layout(seed,area,expanded),same(seed,area,expanded);
    layout.step({0,1.66f,0});
    std::set<int> styles;
    int folds=0,stairRooms=0,bridges=0;
    for(int i=0;i>=0;i=layout.nextRoom(i)){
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
    for(int i=DungeonLayout::finalRoom;i>0;i=layout.previousRoom(i)){
        follow(layout,i,true);require(layout.index()==layout.previousRoom(i),"missed return gate");
    }
}
void forks(Playspace area,unsigned seed,bool expanded=false){
    using L=DungeonLayout;
    L layout(seed,area,expanded);
    std::set<int> reached;
    float networkLength=0;
    for(int id=0;id<L::landmarkCount;++id){
        layout.enter(id);
        const auto main=layout.stagePath(id),arm=layout.stageBranchPath(id);
        for(size_t i=1;i<main.size();++i)networkLength+=iron::length(main[i]-main[i-1]);
        const int d=L::district(id);
        require(layout.room().level==d,"district id");
        if(arm.empty())continue;
        require(layout.room().branch && layout.room().branch->destination==layout.sideDoor(id),"wrong fork destination");
        for(auto p:arm)require(std::abs(p.x)<area.width*.5f && std::abs(p.z)<area.depth*.5f,"branch outside playspace");
        auto start=arm.front();start.y=1.65f;
        layout.step(start);sample(layout,arm.front(),arm.back());
        const int dest=layout.sideDoor(id);
        require(layout.index()==dest,"failed fork crossing");
        reached.insert(dest);
        if(!layout.stageBranchPath(dest).empty() && layout.sideDoor(dest)==id){
            const auto other=layout.stageBranchPath(dest);
            sample(layout,other.back(),other.front());sample(layout,other.front(),other.back());
            require(layout.index()==id,"failed side-passage crossover return");
        }else{
            const auto path=layout.stagePath(dest);
            bool reverse=L::slot(id)==3 || L::slot(id)==8;
            require(near(arm.back(),reverse?path.back():path.front()),"branch threshold failed to meet next corridor");
            auto from=reverse?path.back():path.front();
            auto inward=reverse?path[path.size()-2]:path[1];
            sample(layout,from,inward);sample(layout,inward,from);
            require(layout.index()==id,"failed return to branch threshold");
            // Walk the complete alternate circuit and rejoin the main spine.
            auto source=arm.back();source.y=1.65f;
            sample(layout,source,arm.front());sample(layout,arm.front(),arm.back());
            for(int step=0;step<3;++step){
                reached.insert(layout.index());follow(layout,layout.index(),reverse);
            }
            const int hub=reverse?L::slot(id)-2:L::slot(id)+2;
            require(layout.index()==L::roomId(d,hub),"side circuit missed reconnecting hub");
        }
    }
    require(reached.size()==48,"side network did not visit all 48 alternate corridors");
    require(networkLength>area.width*28,"district floors too short");
}

// Project the actual sequence of departure openings onto each tracking axis.
// A walker can cut every corner and choose a different point at each jamb.
// The shortest 1D walk through these intervals still bounds total variation.
double cloisterDistance(DungeonLayout& layout,int wing,Playspace area,bool expanded){
    using L=DungeonLayout;
    struct AxisWalk{
        double lo,hi,distance=0;
        void visit(double center,double radius){
            const double a=center-radius,b=center+radius;
            if(a>hi){distance+=a-hi;lo=hi=a;}
            else if(b<lo){distance+=lo-b;lo=hi=b;}
            else{lo=std::max(lo,a);hi=std::min(hi,b);}
        }
    };
    AxisWalk x{-area.width,area.width},z{-area.depth,area.depth};
    for(int n=1;n<layout.wingCounts()[wing]-1;++n){
        const int id=L::passage(wing,n);
        layout.enter(id);
        const auto& gate=layout.room().exit;
        const auto center=layout.stagePath(id).back();
        auto side=iron::rotate(iron::angles(-layout.yaw()),Vec3{-gate.forward.z,0,gate.forward.x}*gate.halfWidth);
        if(expanded){
            side.x*=area.width/(area.width+.5f);
            side.z*=area.depth/(area.depth+.5f);
        }
        x.visit(center.x,std::abs(side.x));
        z.visit(center.z,std::abs(side.z));
    }
    return std::hypot(x.distance,z.distance);
}

// The graph metric below charges only unavoidable gallery traversals and
// makes every landmark, adapter and branch free. Even a shortcut through a
// fully open doorway cannot beat the distance between its two gate segments.
void floorDistance(Playspace area,bool expanded,uint32_t seed,bool report=false){
    using L=DungeonLayout;
    L layout(seed,area,expanded);
    for(int district=0;district<8;++district){
        std::array<double,2> circuits{};
        for(int side=0;side<2;++side){
            const int wing=2*district+side;
            layout.enter(L::passage(wing,1));
            if(layout.room().exitTurn){
                circuits[side]=cloisterDistance(layout,wing,area,expanded);
                require(circuits[side]>=49.999,"corner-cutting bound below 50 physical metres in cloister wing");
            }
        }
        std::map<int,double> best;
        std::set<std::pair<double,int>> queue{{0,L::roomId(district,0)}};
        while(!queue.empty()){
            auto [cost,id]=*queue.begin();queue.erase(queue.begin());
            if(best.contains(id))continue;
            best[id]=cost;
            if(id==L::roomId(district,9))break;
            layout.enter(id);
            auto& r=layout.room();double guaranteed=0;
            const int side=id>=L::landmarkCount?(id-L::landmarkCount)%2:0;
            if(id>=L::landmarkCount && circuits[side]>0){
                // Every route through this wing crosses the first interior room.
                // Charge the sequence of physical gate planes once per wing.
                if(L::ordinal(id)==1)guaranteed=circuits[side];
            }else if(id>=L::landmarkCount){
                const auto& path=layout.stagePath(id);
                // Project gate endpoints into the physical width/depth frame.
                auto sideExtent=[&](const Gate& gate){
                    Vec3 side{-gate.forward.z,0,gate.forward.x};
                    side=iron::rotate(iron::angles(-layout.yaw()),side*gate.halfWidth);
                    if(expanded){side.x*=area.width/(area.width+.5f);side.z*=area.depth/(area.depth+.5f);}
                    return std::abs(iron::dot(side,iron::unit(path.back()-path.front())));
                };
                guaranteed=std::max(0.f,iron::length(path.back()-path.front())-sideExtent(r.entry)-sideExtent(r.exit));
                // Each convex sector must be crossed. Measure its narrowest
                // entrance-to-exit distance directly on the tracked floor.
                auto physical=[&](Vec3 p){
                    p=iron::rotate(iron::angles(-layout.yaw()),p);
                    if(expanded){p.x*=area.width/(area.width+.5f);p.z*=area.depth/(area.depth+.5f);}
                    return p;
                };
                auto toSegment=[](Vec3 p,Vec3 a,Vec3 b){
                    auto ab=b-a;
                    return iron::length(p-a-ab*std::clamp(iron::dot(p-a,ab)/iron::dot(ab,ab),0.f,1.f));
                };
                double sweep=0;
                for(auto& sector:r.sectors){
                    auto q=sector.corners;for(auto& p:q)p=physical(p);
                    sweep+=std::min({toSegment(q[0],q[1],q[2]),toSegment(q[3],q[1],q[2]),
                                     toSegment(q[1],q[0],q[3]),toSegment(q[2],q[0],q[3])});
                }
                guaranteed=std::max(guaranteed,sweep);
            }
            for(int next:{layout.nextRoom(id),layout.previousRoom(id),layout.sideDoor(id)})
                if(next>=0 && L::district(next)==district && !best.contains(next))queue.emplace(cost+guaranteed,next);
        }
        if(report){
            double main=0;
            for(int id=L::roomId(district,0);id>=0 && L::district(id)==district;id=layout.nextRoom(id)){
                const auto& path=layout.stagePath(id);
                for(size_t i=1;i<path.size();++i)main+=iron::length(path[i]-path[i-1]);
            }
            std::cout<<area.width<<"x"<<area.depth<<","<<expanded<<","<<seed<<","<<district+1<<","
                     <<best.at(L::roomId(district,9))<<","<<main<<"\n";
        }
        require(best.at(L::roomId(district,9))>=99.999,"floor shortcut under 100 physical metres");
    }
}
void circularWalk(){
    DungeonLayout ring(137,{5,5});int a=DungeonLayout::passage(0,1),b=ring.nextRoom(a);
    ring.enter(a);
    const auto first=ring.stagePath(a),second=ring.stagePath(b);
    require(!ring.room().sectors.empty() && first.size()>12 && near(first.back(),second.front()),"missing annular walk");
    require(!ring.room().lineOfSight(ring.room().path.front(),ring.room().path.back()),"ray cuts through rotunda island");
    float arc=0;for(size_t i=1;i<first.size();++i)arc+=iron::length(first[i]-first[i-1]);
    require(arc>1.5f*iron::length(first.front()-first.back()),"round gallery cut short");
    require(iron::dot(iron::unit(first.back()-first[first.size()-2]),iron::unit(second[1]-second.front()))>.97f,
            "half laps require a physical reversal");
    auto start=first.front();start.y=1.66f;ring.step(start);follow(ring,a,false);follow(ring,b,false);
    require(ring.index()==ring.nextRoom(b),"failed continuous lap");
    auto saved=ring.wingCounts();
    DungeonLayout large(137,{8,8});large.restoreWings(saved);
    large.enter(b);require(large.nextRoom(b)==ring.nextRoom(b),"saved wing became unreachable");
}

void compactGalleryCircuits(Playspace area,bool round,uint32_t seed){
    using L=DungeonLayout;
    L layout(seed,area),repeat(seed,area);
    for(int wing=0;wing<16;++wing){
        std::vector<Vec3> thresholds;
        for(int section=1;section<=4;++section){
            const int id=L::passage(wing,section);
            layout.enter(id);
            const auto& path=layout.stagePath(id);
            const auto& next=layout.stagePath(layout.nextRoom(id));
            const auto& replica=repeat.stagePath(id);
            require(path.size()==replica.size(),"compact gallery changed between identical seeds");
            for(size_t n=0;n<path.size();++n){
                require(near(path[n],replica[n]),"compact gallery path changed between identical seeds");
                require(std::abs(path[n].x)<area.width*.5f && std::abs(path[n].z)<area.depth*.5f,
                        "compact gallery path exceeds tracked floor");
            }
            require(near(path.back(),next.front()),"compact galleries have disconnected physical gates");
            const auto incoming=iron::unit(path.back()-path[path.size()-2]);
            const auto outgoing=iron::unit(next[1]-next.front());
            if(round){
                require(layout.room().roundGallery && !layout.room().sectors.empty(),
                        "room-scale square lost its rotunda");
                require(iron::dot(incoming,outgoing)>.95f,"rotunda seams broke walking tangent");
            }else{
                require(iron::dot(incoming,outgoing)>-.1f,"compact gallery requires a physical U-turn");
                const int forwardCue=layout.room().exitTurn;
                const float crossY=iron::cross(incoming,outgoing).y;
                if(std::abs(crossY)>.7f){
                    require(forwardCue==(crossY<0?1:-1),"cloister lintel points away from the next aisle");
                    layout.enter(layout.nextRoom(id));
                    require(layout.room().entryTurn==-forwardCue,"return lintel points away from the previous aisle");
                }
                if(std::none_of(thresholds.begin(),thresholds.end(),[&](Vec3 p){return near(p,path.front());}))
                    thresholds.push_back(path.front());
            }
        }
        if(!round)require(thresholds.size()>=3,"compact gallery walks back and forth between two gates");
    }
    const int first=L::passage(0,1);
    layout.enter(first);
    auto start=layout.stagePath(first).front();
    start.y=1.66f;
    layout.step(start);
    for(int section=1;section<=4;++section){
        const int id=L::passage(0,section);
        follow(layout,id,false);
        require(layout.index()==layout.nextRoom(id),"compact gallery forward crossing failed");
    }
    // Step inside the next section to arm its return threshold.
    auto turn=layout.stagePath(layout.index());
    if(turn.size()==2)turn.insert(turn.begin()+1,(turn.front()+turn.back())*.5f);
    const size_t middle=turn.size()/2;
    for(size_t n=1;n<=middle;++n)sample(layout,turn[n-1],turn[n]);
    for(size_t n=middle;n>0;--n)sample(layout,turn[n],turn[n-1]);
    for(int section=4;section>=1;--section){
        const int id=L::passage(0,section);
        require(layout.index()==id,"compact gallery return crossing failed");
        follow(layout,id,true);
    }
    require(layout.index()==layout.previousRoom(first),"compact gallery missed its return adapter");
}

}
int main(int argc,char** argv) try {
    if(argc==2 && std::string_view(argv[1])=="--distances"){
        std::cout<<"physical_m,expanded,seed,floor,shortest_lower_bound_m,main_centerline_m\n";
        for(auto area:{Playspace{1,2},Playspace{2,1.5f},Playspace{2.4f,2.4f},Playspace{5,5}})
            for(bool expanded:{false,true})floorDistance(area,expanded,137,true);
        return 0;
    }
    circularWalk();
    for(unsigned seed:{137u,824u}){
        compactGalleryCircuits({2.4f,2.4f},true,seed);
        compactGalleryCircuits({2.f,1.5f},false,seed);
    }
    floorDistance({1.f,1.5f},true,137);
    for(auto area:{Playspace{.6f,.6f},Playspace{1,2},Playspace{2,1.5f},Playspace{5,5},Playspace{8,8}})
        for(bool expanded:{false,true})for(unsigned seed:{137u,824u})floorDistance(area,expanded,seed);

    for(auto area:{Playspace{1,1},Playspace{1,2},Playspace{2,1}}){
        for(bool expand:{false,true}){
            run(area,137,expand);
            forks(area,137,expand);
        }
    }
    run({2,1.5f},137,true);
    forks({2,1.5f},137,true);
    DungeonLayout expanded(137,{2,1.5f},true),reference(137,{2.5f,2});
    for(int id=0;id<DungeonLayout::landmarkCount;++id){
        expanded.enter(id);reference.enter(id);
        const auto& tracked=expanded.stagePath(id);
        const auto& visual=reference.stagePath(id);
        require(tracked.size()==visual.size(),"expanded corridor topology");
        for(size_t i=0;i<tracked.size();++i){
            require(near({tracked[i].x*1.25f,0,tracked[i].z*(2.f/1.5f)},visual[i]),"walking gain mismatch");
            require(near(expanded.room().path[i],reference.room().path[i]),"expanded geometry mismatch");
        }
    }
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
        setup.rebase(XrPosef{{0,0,0,1},{.3f,0,-.4f}});
        require(setup.result && near(setup.result->origin.p,{2.7f,0,3.9f}) &&
                setup.result->area.width==3 && setup.result->area.depth==2,"reference shift lost calibrated corners");
        hands[0].menuDown=true;setup.sample(hands);require(setup.result.has_value(),"menu cleared the calibrated room");
        hands[0].grip=vesper::hands::Pose{};hands[0].squeeze=hands[1].squeeze=1;
        setup.sample(hands);require(!setup.result && setup.count==0,"redraw");
    }

    for(auto area:{Playspace{.60f,.60f},Playspace{1.5f,2.25f},Playspace{2.4f,2.4f},Playspace{3.6f,2.f},Playspace{3.f,5.f}})
        for(auto seed:{0u,27u,35028u})run(area,seed);
    for(auto size:{Playspace{.60f,.60f},Playspace{2.4f,2.4f},Playspace{2.f,3.3f}})
        for(auto seed:{101u,782u})forks(size,seed);
    rollingCrossings();pumpCage();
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
    require(gate.index()==gate.nextRoom(3),"valid approach failed after rejected crossings");

    DungeonRoom u;u.floors={{0,.3f,0,2},{0,1.1f,1.7f,2},{.8f,1.1f,0,2}};
    Vec3 a{.15f,0,.2f},b{.95f,0,.2f};
    require(!u.lineOfSight(a,b)&&u.walk(a,b).x<.31f,"crossed the void between disconnected edges");
    require(u.lineOfSight({.15f,0,1.85f},{.95f,0,1.85f}),"overlapping ground blocked LOS");
    std::cout<<"100 m floor minima, continuous rotunda laps, reciprocal forks and physical playspace checks passed\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
