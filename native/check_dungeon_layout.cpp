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
    const int maxStrokes=std::max(14,int(std::ceil(obstacle.rise/.18f))+6);
    for(int stroke=0;stroke<maxStrokes;++stroke){
        const float y=layout.traversal().lift;
        if(reverse?y<.001f:y>=obstacle.rise-.001f)break;
        const auto i=std::clamp(int(std::lround((y+1.2f-.3f)/.27f)),0,std::max(0,obstacle.rungCount()-1));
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
        require(layout.room().obstacle.kind==BodyMove::Ladder || std::abs(world.y-layout.room().height(world.x,world.z)-point.y-layout.traversal().jumpOffset+layout.hazardMotion().drop)<.0005f,"floor missed camera");
        const auto hand=point+Vec3{.17f,-.34f,-.32f};
        require(near(layout.world(hand)-world,iron::rotate(iron::angles(layout.yaw()),hand-point)),"tracking scale or hand rotation changed");
        auto pose=layout.world(vesper::hands::Pose{hand,iron::angles(.7f,-.8f,.15f)});
        require(near(pose.p,layout.world(hand)),"position did not match hand pose");
    }
}
void samplePath(DungeonLayout& layout,std::vector<Vec3> path,bool reverse=false){
    if(reverse)std::reverse(path.begin(),path.end());
    for(size_t i=1;i<path.size();++i)sample(layout,path[i-1],path[i]);
}
void follow(DungeonLayout& layout,int n,bool reverse){
    auto path=layout.stagePath(n);
    if(reverse)std::reverse(path.begin(),path.end());
    size_t deckSegment=0;
    Vec3 deckPoint{};
    if(layout.carrier()){
        const auto* cage=layout.carrier();
        require(cage!=nullptr,"elevator room lacks carrier geometry");
        // The cage is in chart space, which can be expanded relative to
        // tracked metres. Invert that mapping before projecting on the path.
        const auto target=layout.stagePath(n).front()+
            layout.galleryStageDelta(cage->center-layout.room().path.front());
        float best=std::numeric_limits<float>::max();
        for(size_t i=1;i<path.size();++i){
            auto delta=path[i]-path[i-1];delta.y=0;
            auto offset=target-path[i-1];offset.y=0;
            const float length2=iron::dot(delta,delta);
            if(length2<1e-10f)continue;
            const float t=std::clamp(iron::dot(offset,delta)/length2,0.f,1.f);
            const float distance=iron::length(offset-delta*t);
            if(distance<best){best=distance;deckSegment=i;deckPoint=path[i-1]+(path[i]-path[i-1])*t;}
        }
        require(deckSegment && best<.001f,"route misses elevator deck centre");
    }
    for(size_t i=1;i<path.size();++i){
        if(i==deckSegment){
            sample(layout,path[i-1],deckPoint);
            auto onDeck=deckPoint;onDeck.y=1.66f;
            const int rideFrames=layout.carrier()?std::max(310,int(std::ceil(layout.carrier()->travelTime*90.f))+45):310;
            for(int frame=0;frame<rideFrames;++frame)layout.step(onDeck,1.f/90);
            const auto* c=layout.carrier();
            require(c && !c->moving && c->aboard && (reverse?c->progress==0:c->progress==1),"elevator failed to dock");
            sample(layout,deckPoint,path[i]);
        }else sample(layout,path[i-1],path[i]);
    }
}
void trackedDungeonJump(){
    DungeonLayout layout(137,{2.f,1.5f});
    const auto path=layout.stagePath(layout.index());
    const Vec3 stage=path.front()+(path[1]-path.front())*.25f;
    constexpr float standing=1.57f,tick=1.f/90.f;
    float peak=0;
    for(int n=0;n<100;++n){
        const float seconds=std::max(0.f,(n-20)*tick);
        const float physical=std::max(0.f,1.2f*seconds-5.f*seconds*seconds);
        const auto head=stage+Vec3{0,standing+physical,0};
        layout.step(head,tick);
        const auto center=layout.world(head);
        peak=std::max(peak,center.y-layout.room().height(center.x,center.z)-standing);
        for(float x:{-.032f,.032f,.21f}){
            const auto child=head+Vec3{x,x>.1f?-.35f:0.f,-.01f};
            require(near(layout.world(child)-center,iron::rotate(iron::angles(layout.yaw()),child-head)),
                "jump separated eyes or hands from the stage transform");
        }
    }
    require(peak>.20f && peak<.29f,"small physical jump never raised the dungeon view");
    require(!layout.traversal().airborne && layout.traversal().jumpOffset==0,"did not land on the dungeon floor");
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
        require(newEye.z<oldEye.z && (slot==10?(tracked.z<0 && std::abs(tracked.x)<.001f):(tracked.x>0 && std::abs(tracked.z)<.001f)),
            "forward or lateral step did not transport rider in aligned corridor direction");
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
void platformRequiresBoarding(){
    using L=DungeonLayout;
    for(int slot:{10,13})for(bool reverse:{false,true}){
        const int id=L::roomId(0,slot);
        L layout(137,{5,5});layout.enter(id);
        const auto path=layout.stagePath(id);
        const auto chord=path.back()-path.front();
        const auto side=iron::unit(Vec3{-chord.z,0,chord.x});
        auto head=[&](float t,float lateral=0.f){
            auto p=path.front()+chord*t+side*lateral;p.y=1.66f;return p;
        };
        if(reverse)layout.restorePlatform(1.f);
        const float dock=reverse?1.f:0.f,approach=reverse?.98f:.02f;
        layout.step(head(dock),1.f/90);
        const auto platform=layout.room().platform.value();
        const float outside=(platform.sideways?platform.halfLength:platform.halfWidth)+.18f;
        layout.step(head(approach,outside),1.f/90);
        const auto before=layout.room().platform->progress;
        for(int i=1;i<=30;++i){
            const float t=approach+(.5f-approach)*i/30.f;
            layout.step(head(t,outside),1.f/90);
        }
        require(layout.room().platform->waitingForRider && std::abs(layout.room().platform->progress-before)<.0005f,
                "moving platform allowed a bypass outside the deck");
        const float dockStation=layout.room().platform->riderFraction;
        layout.step(head(dockStation),1.f/90);
        require(!layout.room().platform->waitingForRider,"platform failed to accept rider returning to dock");
        for(int i=1;i<=30;++i){
            const float t=dockStation+(.5f-dockStation)*i/30.f;
            layout.step(head(t),1.f/90);
        }
        require(!layout.room().platform->waitingForRider &&
                std::abs(layout.room().platform->progress-before)>.1f,
                "boarded moving platform failed to carry rider");
    }
}
void pumpCage(){
    DungeonLayout lift(11,{3,2.5f});
    lift.enter(8);
    auto path=lift.stagePath(8);
    auto cageStation=[](const DungeonLayout& map){
        auto p=map.stagePath(8).front()+map.galleryStageDelta(map.carrier()->center-map.room().path.front());
        p.y=1.63f;return p;
    };
    Vec3 center=cageStation(lift);
    size_t leg=1;float closest=1e9f;
    for(size_t i=1;i<path.size();++i){
        auto d=path[i]-path[i-1];const float l=iron::dot(d,d);
        if(l<1e-8f)continue;
        auto q=path[i-1]+d*std::clamp(iron::dot(center-path[i-1],d)/l,0.f,1.f);
        const float distance=std::hypot(center.x-q.x,center.z-q.z);
        if(distance<closest){closest=distance;leg=i;}
    }
    auto entrance=path.front();entrance.y=1.63f;
    lift.step(entrance,0);
    for(size_t i=1;i<leg;++i)sample(lift,path[i-1],path[i]);
    sample(lift,path[leg-1],center);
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
    center=cageStation(resumed);
    resumed.step(center,0);
    require(std::abs(resumed.world(center).y-eye.y)<.001f && resumed.carrier()->aboard,"resized cage lost stroke");
    // Stepping into the destination shaft before the car docks holds the rider
    // inside the cage. It takes a fresh physical step after docking to leave.
    // The visible exit may contain several bends and landing points.  Follow
    // all of them to the actual doorway rather than treating path[2] as exit.
    std::vector<Vec3> exitPath{cageStation(lift)};
    exitPath.insert(exitPath.end(),path.begin()+leg,path.end());
    samplePath(lift,exitPath);
    auto outside=path.back();outside.y=1.63f;
    for(int i=0;i<320;++i)lift.step(outside,.01f);
    require(lift.index()==8 && lift.carrier()->aboard && lift.carrier()->progress==1.f,"escaped a moving cage");
    require(lift.carrier()->contains(lift.world(outside)),"early dismount entered upper landing");
    samplePath(lift,exitPath,true);samplePath(lift,exitPath);
    require(lift.index()==DungeonLayout::bossArenaRoom(2),"could not dismount after a fresh physical step");
}
void run(Playspace area,uint32_t seed,bool expanded=false){
    DungeonLayout layout(seed,area,expanded),same(seed,area,expanded);
    std::set<int> styles;
    int folds=0,stairRooms=0,bridges=0,returnPortals=0;
    bool completedFinal=false;
    for(int floor=0;floor<DungeonLayout::bossArenaCount;++floor){
        const int startRoom=DungeonLayout::startingRoomForFloor(floor);
        require(layout.previousRoom(startRoom)<0,"floor start unexpectedly linked directly to previous floor");
        layout.enter(startRoom);
        auto initP=layout.stagePath(startRoom).front();initP.y=1.66f;
        layout.step(initP);
        for(int i=startRoom;i>=0;i=layout.nextRoom(i)){
            if(layout.index()!=i)throw std::runtime_error("missed forward gate: expected "+std::to_string(i)+" got "+std::to_string(layout.index())+" area="+std::to_string(area.width)+"x"+std::to_string(area.depth)+" exp="+std::to_string(expanded));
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
            if(room.bossArena){
                // Sealed Boss Return Portal blocks exit until boss defeat, then opens Return Portal to City
                // (never silently advancing into floor + 1!).
                require(layout.nextRoom(i)<0,"boss arena exit unexpectedly linked directly to next floor");
                require(layout.bossGateSealed(room.bossFloor),"boss arena exit gate did not start sealed");
                follow(layout,i,false);
                require(layout.index()==i && !layout.returnToCityRequested() && !layout.complete(),"sealed boss gate allowed exit");
                require(layout.unlockBossGate(room.bossFloor),"unlockBossGate failed on sealed arena");
                require(!layout.bossGateSealed(room.bossFloor) && layout.bossReturnPortalActive(),"boss return portal stayed sealed after unlock");
                layout.enter(i);
                auto startP=path.front();startP.y=1.66f;layout.step(startP);
                follow(layout,i,false);
                require(layout.index()==i,"boss return portal silently warped to another floor instead of requesting City return");
                require(layout.returnToCityRequested(),"walking into unlocked Boss Return Portal did not request return to City");
                if(i==DungeonLayout::finalRoom && layout.complete())completedFinal=true;
                ++returnPortals;
                break;
            }
            follow(layout,i,false);
            if(layout.yaw()!=yaw)++folds;
            auto end=path.back();end.y=1.66f;
            auto before=layout.index();
            for(int n=0;n<12;++n)layout.step(end);
            require(layout.index()==before,"standing on portal retriggered");
        }
        // Walk back from this floor's Boss Arena to its starting chamber.
        const int arena=DungeonLayout::bossArenaRoom(floor);
        layout.enter(arena);
        auto revStart=layout.stagePath(arena).back();revStart.y=1.66f;layout.step(revStart);
        for(int i=arena;i!=startRoom;i=layout.previousRoom(i)){
            follow(layout,i,true);require(layout.index()==layout.previousRoom(i),"missed return gate");
        }
    }
    require(completedFinal&&returnPortals==8&&styles.size()==8&&bridges==7&&stairRooms==8&&folds>=8,"incomplete single-floor delve audit");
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
        layout.step(start);samplePath(layout,arm);
        const int dest=layout.sideDoor(id);
        require(layout.index()==dest,"failed fork crossing");
        reached.insert(dest);
        if(!layout.stageBranchPath(dest).empty() && layout.sideDoor(dest)==id){
            const auto other=layout.stageBranchPath(dest);
            samplePath(layout,other,true);samplePath(layout,other);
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
            samplePath(layout,arm,true);samplePath(layout,arm);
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
double cloisterDistance(DungeonLayout& layout,int wing,Playspace area){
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
        auto side=layout.galleryStageDelta(Vec3{-gate.forward.z,0,gate.forward.x}*gate.halfWidth);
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
                circuits[side]=cloisterDistance(layout,wing,area);
                if(!report)require(circuits[side]>=2.0,"corner-cutting bound collapsed in compacted cloister wing");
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
            if((L::gallery(id) || L::parallel(id)) && circuits[side]>0){
                // Every route through this wing crosses the first interior room.
                // Charge the sequence of physical gate planes once per wing.
                if(L::ordinal(L::primaryPassage(id))==1)guaranteed=circuits[side];
            }else if(L::gallery(id) || L::parallel(id)){
                const auto& path=layout.stagePath(id);
                // Project gate endpoints into the physical width/depth frame.
                auto sideExtent=[&](const Gate& gate){
                    Vec3 side{-gate.forward.z,0,gate.forward.x};
                    side=layout.galleryStageDelta(side*gate.halfWidth);
                    return std::abs(iron::dot(side,iron::unit(path.back()-path.front())));
                };
                guaranteed=std::max(0.f,iron::length(path.back()-path.front())-sideExtent(r.entry)-sideExtent(r.exit));
                // Each convex sector must be crossed. Measure its narrowest
                // entrance-to-exit distance directly on the tracked floor.
                auto toSegment=[](Vec3 p,Vec3 a,Vec3 b){
                    auto ab=b-a;
                    return iron::length(p-a-ab*std::clamp(iron::dot(p-a,ab)/iron::dot(ab,ab),0.f,1.f));
                };
                double sweep=0;
                for(auto& sector:r.sectors){
                    auto q=sector.corners;for(auto& p:q)p=layout.galleryStageDelta(p);
                    sweep+=std::min({toSegment(q[0],q[1],q[2]),toSegment(q[3],q[1],q[2]),
                                     toSegment(q[1],q[0],q[3]),toSegment(q[2],q[0],q[3])});
                }
                guaranteed=std::max(guaranteed,sweep);
            }
            for(int next:{layout.nextRoom(id),layout.previousRoom(id),layout.sideDoor(id),layout.crossroadDoor(id)})
                if(next>=0 && L::district(next)==district && !best.contains(next))queue.emplace(cost+guaranteed,next);
        }
        double main=0,preBoss=0;
        for(int id=L::roomId(district,0);id>=0 && L::district(id)==district;id=layout.nextRoom(id)){
            const auto& path=layout.stagePath(id);
            double seg=0;
            for(size_t i=1;i<path.size();++i)seg+=iron::length(path[i]-path[i-1]);
            main+=seg;
            if(!L::isBossArena(id))preBoss+=seg;
        }
        if(report){
            std::cout<<area.width<<"x"<<area.depth<<","<<expanded<<","<<seed<<","<<district+1<<","
                     <<best.at(L::roomId(district,9))<<","<<main<<"\n";
            continue;
        }
        require(best.at(L::roomId(district,9))>=8.0,"compacted floor shortest lower bound collapsed");
        if(area.width>=1.0f && area.width<=2.6f && area.depth>=1.0f && area.depth<=2.6f && !expanded){
            require(preBoss>=50.0 && preBoss<=80.0,"compacted main-path floor travel drifted outside 50-80 m target");
            require(main>preBoss+.5,"boss arena did not extend floor main path");
        }
    }
}
void crossroads(){
    using L=DungeonLayout;
    for(auto area:{Playspace{2,1.5f},Playspace{5,5}}){
        L layout(137,area);
        for(int d=0;d<8;++d){
            int junctions=0;
            for(int n:{1,3,6,8}){
                const int id=L::roomId(d,n),dest=layout.crossroadDoor(id);
                if(dest<0)continue;
                ++junctions;layout.enter(id);
                auto arm=layout.stageCrossroadPath(id);
                require(layout.room().branch && layout.room().crossroad && layout.crossroadDoor(dest)==id,
                        "fourth mouth does not return to the same room");
                require(!L::sameHall(id,dest) && near(arm.back(),layout.stageCrossroadPath(dest).back()),
                        "crossroads did not preserve physical portal position");
                auto head=arm.front();head.y=1.66f;layout.step(head);
                samplePath(layout,arm);
                require(layout.index()==dest,"fourth portal did not cross");
                arm=layout.stageCrossroadPath(dest);samplePath(layout,arm,true);samplePath(layout,arm);
                require(layout.index()==id,"fourth portal did not return");
            }
            require(junctions>=2,"floor missing reciprocal four-way junctions");
        }
    }
}
void wardBranches(){
    using L=DungeonLayout;
    for(auto area:{Playspace{.6f,.6f},Playspace{1.f,2.f},Playspace{2.f,1.5f},Playspace{5.f,5.f}}){
        for(unsigned seed:{137u,824u}){
            L layout(seed,area);
            int traps=0,votives=0;
            for(int d=0;d<8;++d){
                const auto hub=L::annex(d,0);
                for(int n=0;n<L::annexesPerFloor;++n){
                    const auto id=L::annex(d,n);
                    require(layout.containsRoom(id) && L::district(id)==d,"annex bank");
                    const int parent=layout.previousRoom(id);
                    layout.enter(parent);
                    const auto branch=layout.sideDoor(parent)==id;
                    const auto arm=branch?layout.stageBranchPath(parent):layout.stageCrossroadPath(parent);
                    require(!arm.empty() && (branch || layout.crossroadDoor(parent)==id),"missing transept passage");
                    auto head=arm.front();head.y=1.6f;
                    layout.step(head);samplePath(layout,arm);
                    if(layout.index()!=id)throw std::runtime_error("missed annex "+std::to_string(id)+" from "+std::to_string(parent));
                    const auto path=layout.stagePath(id);
                    if(n){
                        require(layout.nextRoom(id)<0 && !layout.room().crossroad && !layout.room().branch,"dead end has onward portal");
                        require(std::any_of(layout.room().edges.begin(),layout.room().edges.end(),[&](const WallEdge& e){
                            const auto delta=e.b-e.a;
                            const auto q=e.a+delta*std::clamp(iron::dot(layout.room().exit.center-e.a,delta)/iron::dot(delta,delta),0.f,1.f);
                            return std::hypot(q.x-layout.room().exit.center.x,q.z-layout.room().exit.center.z)<.005f;
                        }),"blind end exposes doorway gap");
                    }else require(layout.room().crossroad && layout.room().branch && layout.nextRoom(hub)!=parent,"missing four-way transept");
                    sample(layout,path.front(),path[1]);sample(layout,path[1],path.front());
                    require(layout.index()==parent,"cannot return from vault");
                }
                layout.enter(hub);
                auto path=layout.stagePath(hub);auto head=path[1];head.y=1.6f;layout.step(head);
                for(size_t i=1;i+1<path.size() && layout.index()==hub;++i)sample(layout,path[i],path[i+1]);
                require(layout.index()==layout.nextRoom(hub),"transept does not reconnect side loop");
                for(int id:{L::roomId(d,0),L::roomId(d,1),L::roomId(d,3),L::roomId(d,5),L::roomId(d,6),L::roomId(d,9),hub,L::annex(d,2)}){
                    layout.enter(id);traps+=layout.room().needles.has_value();votives+=layout.room().hangingVotive.has_value();
                }
            }
            require(traps && votives,"large room trap and dressing variation");
        }
    }
}

// Use the actual grip/head traversal path through each new street mouth. The
// outer route must cross the same physical stations as the route it parallels.
void walkStreetNetwork(){
    using L=DungeonLayout;
    for(auto bounds:{Playspace{.6f,.6f},Playspace{1,2},Playspace{2,1.5f},Playspace{2.4f,2.4f},Playspace{5,5}}){
        L layout(137,bounds);
        layout.restoreWings(layout.wingCounts());
        for(int floor=0;floor<8;++floor){
            const int entry=L::roomId(floor,0);
            require(layout.crossroadDoor(entry)>=0 || layout.sideDoor(entry)>=0,"floor begins in a single corridor");
            for(int wing:{2*floor,2*floor+1}){
                for(int group=0;;++group){
                    const int crossing=L::junctionRoom(wing,group,0);
                    if(!layout.containsRoom(crossing))break;
                    for(int id=crossing;id<crossing+4;++id){
                        layout.enter(id);
                        const auto room=layout.room();
                        if(id==crossing)require(room.branch && room.crossroad,"missing four-way gallery crossing");
                        if(id==crossing+1)require(room.branch.has_value(),"missing joining T at the end of a side gallery");
                        if(id==crossing || id==crossing+1){
                            const auto entry=room.entry.center+room.entry.forward*.12f;
                            // A legitimate routed bend may hide the far lintel
                            // from the entry. Its advance notice must sit on a
                            // visible approach, and the final branch segment
                            // must offer a clear view of the real doorway.
                            const auto notice=room.entry.center+room.entry.forward*.185f;
                            require(room.lineOfSight(entry,notice),"junction approach notice is not visible");
                            auto visibleAtDoor=[&](const std::vector<Vec3>& path,const Gate& gate){
                                require(path.size()>=2,"junction branch lacks a decision approach");
                                const auto a=path[path.size()-2],b=path.back();
                                require(room.lineOfSight(a+(b-a)*.65f,gate.center),
                                        "junction doorway hidden from its final approach");
                            };
                            visibleAtDoor(room.branchPath,*room.branch);
                            if(room.crossroad)visibleAtDoor(room.crossroadPath,*room.crossroad);
                        }
                        for(int port=0;port<4;++port){
                            if((port==2 && !room.branch) || (port==3 && !room.crossroad))continue;
                            const int dest=port==0?room.entry.destination:port==1?room.exit.destination:
                                port==2?room.branch->destination:room.crossroad->destination;
                            require(layout.containsRoom(dest),"street gate lacks a receiving room");
                            auto arm=port<2?layout.stagePath(id):port==2?layout.stageBranchPath(id):layout.stageCrossroadPath(id);
                            if(port==0)std::reverse(arm.begin(),arm.end());
                            layout.enter(id);const auto a=arm[arm.size()-2],b=arm.back();
                            const auto approach=a+(b-a)*.60f;
                            layout.step(approach+Vec3{0,1.64f,0});
                            sample(layout,approach,b);
                            if(layout.index()!=dest)throw std::runtime_error("street threshold "+std::to_string(id)+
                                " port "+std::to_string(port)+" reached "+std::to_string(layout.index())+" instead of "+std::to_string(dest));
                            const auto& next=layout.room();
                            require(next.entry.destination==id || next.exit.destination==id || (next.branch && next.branch->destination==id) ||
                                (next.crossroad && next.crossroad->destination==id),"one-way gallery threshold");
                        }
                    }
                    if(group%2==1){
                        const int prior=L::junctionRoom(wing,group-1,3);
                        const int first=L::ordinal(L::primaryPassage(prior))+1,last=L::ordinal(L::primaryPassage(crossing));
                        require(layout.nextRoom(prior)==L::parallelRoom(wing,first),"outer street fails to leave its junction");
                        require(layout.nextRoom(L::parallelRoom(wing,last))==crossing+3,"outer street fails to rejoin ahead");
                        for(int n=first;n<=last;++n){
                            const auto& outer=layout.stagePath(L::parallelRoom(wing,n));
                            const auto& inner=layout.stagePath(L::passage(wing,n));
                            require(near(outer.front(),inner.front()) && near(outer.back(),inner.back()),"outer walk skips locomotion");
                        }
                    }
                }
            }
        }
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

void compactGalleryCircuits(Playspace area,uint32_t seed){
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
            require(iron::dot(incoming,outgoing)>.999f,
                    "compact gallery seams require a physical turn");
            if(std::none_of(thresholds.begin(),thresholds.end(),[&](Vec3 p){return near(p,path.front());}))
                thresholds.push_back(path.front());
        }
        require(thresholds.size()>=3,"compact gallery walks back and forth between two gates");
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
    if(turn.size()==2)turn.insert(turn.begin()+1,turn.front()+(turn.back()-turn.front())*.22f);
    const size_t middle=std::max<size_t>(1,turn.size()/4);
    for(size_t n=1;n<=middle;++n)sample(layout,turn[n-1],turn[n]);
    for(size_t n=middle;n>0;--n)sample(layout,turn[n],turn[n-1]);
    for(int section=4;section>=1;--section){
        const int id=L::passage(0,section);
        require(layout.index()==id,"compact gallery return crossing failed");
        follow(layout,id,true);
    }
    require(layout.index()==layout.previousRoom(first),"compact gallery missed its return adapter");
}

void authoredAisles(){
    using L=DungeonLayout;
    for(auto area:{Playspace{1,1},Playspace{1,2},Playspace{2,1.5f},Playspace{2.4f,2.4f}}){
        L layout(137,area);
        int smoothCorners=0;
        for(int wing=0;wing<16;++wing)for(int n=1;n+1<layout.wingCounts()[wing];++n){
            const int id=L::passage(wing,n);
            layout.enter(id);
            const auto& room=layout.room();
            for(const auto& sector:room.sectors){
                for(int i=0;i<4;++i){
                    const auto a=sector.corners[(i+1)%4]-sector.corners[i];
                    const auto b=sector.corners[(i+2)%4]-sector.corners[(i+1)%4];
                    require(a.x*b.z-a.z*b.x>0,"inside wall folded across a walking aisle");
                }
            }
            const auto& path=layout.stagePath(id);
            const auto& next=layout.stagePath(layout.nextRoom(id));
            if(!near(path.back(),next.front()))continue;
            const auto in=iron::unit(path.back()-path[path.size()-2]);
            const auto out=iron::unit(next[1]-next.front());
            if(std::abs(in.x)>.1f && std::abs(in.z)>.1f && iron::dot(in,out)>.999f)++smoothCorners;
        }
        if(area.width==2)require(smoothCorners>=8,"missing walk-through bevels on room-scale floors");
    }
}
void foldedStoreys(){
    using L=DungeonLayout;
    for(auto area:{Playspace{2,1.5f},Playspace{5,5}}){
        L layout(137,area);
        layout.enter(L::passage(0,2));
        // Rendering can fall back from sectors without changing the storey
        // cadence. Locate the first actual inverted district, not its mesh type.
        int lap=0;
        for(int n=2;n<16;++n){
            layout.enter(L::passage(0,n));
            if(layout.room().aspect==GalleryAspect::Inverted){lap=n-1;break;}
        }
        require(lap==2 || lap==4,"missing first inverted storey");
        const int first=L::passage(0,2),inverted=L::passage(0,2+lap);
        const auto path=layout.stagePath(first);
        const auto repeated=layout.stagePath(inverted);
        // Room-specific junctions may take different lanes on the next
        // storey, but both storeys must fit the same calibrated rectangle.
        for(const auto* route:{&path,&repeated}){
            require(route->size()>=2,"missing folded storey aisle");
            for(auto p:*route)require(std::abs(p.x)<area.width*.5f && std::abs(p.z)<area.depth*.5f,
                                       "fold moved the aisle outside tracking bounds");
        }
        if(lap==4){
            // Charts have independent origins. Compare both door frames in
            // tracking coordinates, including junctions inserted into a lap.
            float walked=0;
            int id=first;
            for(int link=0;id!=inverted && link<32;++link){
                layout.enter(id);
                const auto& outgoing=layout.stagePath(id);
                for(size_t i=1;i<outgoing.size();++i)walked+=length(outgoing[i]-outgoing[i-1]);
                const auto from=outgoing.back();
                const auto out=iron::unit(layout.galleryStageDelta(layout.room().exit.forward));
                id=layout.nextRoom(id);
                require(id>=0,"processional hall terminates before completing its lap");
                layout.enter(id);
                const auto in=iron::unit(layout.galleryStageDelta(layout.room().entry.forward));
                require(near(from,layout.stagePath(id).front()) && iron::dot(out,in)>.9999f,
                        "processional hall breaks the tracked walking direction");
            }
            require(id==inverted && walked>2*area.depth,"missing continuous processional lap");
        }
        const int boundary=L::passage(0,lap);
        layout.enter(boundary);
        auto head=layout.stagePath(boundary).front();head.y=1.66f;
        layout.step(head);
        follow(layout,boundary,false);
        const int arrival=layout.nextRoom(boundary);
        require(layout.index()==arrival && layout.room().aspect==GalleryAspect::Inverted,"physical portal failed to invert the district");
        L restored(137,area);restored.restoreWings(layout.wingCounts());restored.enter(arrival);
        auto incoming=restored.stagePath(arrival);
        head=incoming.front();head.y=1.66f;
        restored.step(head);
        for(int i=0;i<12;++i)require(!restored.step(head),"idle restored portal retriggered");
        auto middle=incoming.front()+(incoming[1]-incoming.front())*.22f;
        // The first approach leg arms the threshold without crossing a body
        // obstacle later in the room; this test exercises the restored portal.
        const auto station=size_t{1};
        for(size_t i=1;i<=station;++i)sample(restored,incoming[i-1],i==station && incoming.size()==2?middle:incoming[i]);
        for(size_t i=station;i>0;--i)sample(restored,i==station && incoming.size()==2?middle:incoming[i],incoming[i-1]);
        require(restored.index()==boundary && restored.room().aspect==GalleryAspect::Street,"return portal failed to restore street aspect");
    }
}

// Inspect the stored tracked-space graph itself, independently of the arrows
// and of the runtime's doorway-crossing state machine.  Every directed door
// must have one geometrically reciprocal door with a continuous tangent.
void reciprocalTrackedRoutes(){
    using L=DungeonLayout;
    struct End { int room,other,kind; Vec3 point,outward; };
    for(auto area:{Playspace{1,2},Playspace{2,1.5f},Playspace{5,5}}){
        for(bool expanded:{false,true}){
            L layout(137,area,expanded);
            std::map<std::pair<int,int>,std::vector<End>> endpoints;
            int entryCount=0,exitCount=0,branchCount=0,crossCount=0,platformCount=0;
            auto finite=[](Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);};
            auto checkPath=[&](const std::vector<Vec3>& path){
                require(path.size()>=2,"tracked route has fewer than two points");
                for(const auto p:path){
                    require(finite(p),"tracked route has a non-finite point");
                    require(std::abs(p.x)<=area.width*.5f+.001f &&
                            std::abs(p.z)<=area.depth*.5f+.001f,
                            "tracked route leaves surveyed bounds");
                }
                for(size_t i=1;i<path.size();++i){
                    const auto segment=path[i]-path[i-1];
                    const float length=iron::length(segment);
                    require(std::isfinite(length)&&length>.00001f,"tracked route has a zero or invalid segment");
                    if(i+1<path.size()){
                        const auto next=path[i+1]-path[i];
                        const float nextLength=iron::length(next);
                        require(std::isfinite(nextLength)&&nextLength>.00001f,"tracked route has a zero or invalid segment");
                        require(iron::dot(segment,next)/(length*nextLength)>-.999f,
                                "tracked route contains an interior cusp");
                    }
                }
            };
            auto add=[&](int room,int other,int kind,const std::vector<Vec3>& path,bool front){
                if(other<0)return;
                require(layout.containsRoom(other),"tracked door destination has no route");
                require(path.size()>=2,"tracked door has no approach path");
                const auto point=front?path.front():path.back();
                const auto delta=front?path.front()-path[1]:path.back()-path[path.size()-2];
                const float length=iron::length(delta);
                require(finite(point)&&finite(delta)&&std::isfinite(length)&&length>.00001f,
                        "tracked door has an invalid tangent");
                endpoints[{room,other}].push_back({room,other,kind,point,delta*(1.f/length)});
            };
            for(int id=0;id<L::addressLimit;++id){
                if(!layout.containsRoom(id))continue;
                const auto& main=layout.stagePath(id);
                const auto& branch=layout.stageBranchPath(id);
                const auto& cross=layout.stageCrossroadPath(id);
                checkPath(main);
                if(!branch.empty())checkPath(branch);
                if(!cross.empty())checkPath(cross);
                if(layout.previousRoom(id)>=0){add(id,layout.previousRoom(id),0,main,true);++entryCount;}
                if(layout.nextRoom(id)>=0){add(id,layout.nextRoom(id),1,main,false);++exitCount;}
                if(layout.sideDoor(id)>=0){add(id,layout.sideDoor(id),2,branch,false);++branchCount;}
                if(layout.crossroadDoor(id)>=0){add(id,layout.crossroadDoor(id),3,cross,false);++crossCount;}
                if(L::platformRoom(id))++platformCount;
            }
            require(entryCount&&exitCount&&branchCount&&crossCount&&platformCount,
                    "tracked graph did not exercise all door and platform categories");
            for(const auto& [edge,doors]:endpoints){
                const auto reverse=endpoints.find({edge.second,edge.first});
                require(reverse!=endpoints.end(),"tracked door is missing its reciprocal");
                require(doors.size()==reverse->second.size(),"tracked door reciprocal count differs");
                std::vector<bool> matched(reverse->second.size(),false);
                for(const auto& door:doors){
                    bool found=false;
                    for(size_t i=0;i<reverse->second.size();++i){
                        const auto& other=reverse->second[i];
                        if(matched[i] || !near(door.point,other.point,.0005f))continue;
                        if(iron::dot(door.outward,other.outward)>-.999f)continue;
                        matched[i]=true;found=true;break;
                    }
                    require(found,"tracked reciprocal doors differ in position or approach tangent");
                }
            }
        }
    }
}

void breachHopPaths(){
    using L=DungeonLayout;
    for(auto area:{Playspace{2,1.8f},Playspace{5,5}})for(int floor=0;floor<8;++floor){
        const int hub=L::annex(floor,0);L base(137,area);base.enter(hub);
        require(base.room().brokenWall && base.room().obstacle.kind==BodyMove::Hop && std::abs(base.room().obstacle.rise-.38f)<.0001f,"breach hop missing");
        auto path=base.stagePath(hub);require(path.size()>1,"breach path missing");
        auto blocked=base;auto head=path.front();head.y=1.66f;blocked.step(head);
        for(size_t i=1;i<path.size();++i){
            int n=std::max(1,int(std::ceil(iron::length(path[i]-path[i-1])/.02f)));
            for(int j=1;j<=n;++j){auto p=path[i-1]+(path[i]-path[i-1])*(float(j)/n);p.y=1.66f;blocked.step(p,1.f/90);}
        }
        require(blocked.index()==hub && !blocked.traversal().farSide,"breach crossing succeeded without tracked hop");
        auto walking=base;head=path.front();head.y=1.66f;walking.step(head);samplePath(walking,path);
        require(walking.index()==walking.nextRoom(hub),"tracked hop failed forward");
        auto reverse=walking.stageCrossroadPath(walking.index());require(reverse.size()>1 && walking.crossroadDoor(walking.index())==hub,"missing reciprocal breach portal");sample(walking,reverse.back(),reverse[reverse.size()-2]);sample(walking,reverse[reverse.size()-2],reverse.back());require(walking.index()==hub,"breach return did not enter hub");samplePath(walking,walking.stagePath(hub),true);
        require(walking.index()==walking.previousRoom(hub),"tracked hop failed reverse");
    }
}
void timedHazardState(){
    Hazard h;h.center={0,0,0};h.forward={0,0,1};h.halfWidth=.6f;h.halfLength=.35f;
    h.kind=HazardKind::CrumblingFloor;HazardState state;
    const Vec3 outside{0,0,1},inside{0,0,0};
    for(int n=0;n<20;++n)state.step(h,outside,outside,.1f);
    require(state.drop==0,"crumbling tile lowered an off-tile player");
    for(int n=0;n<20;++n)state.step(h,inside,inside,.1f);
    require(std::abs(state.drop-.38f)<.001f,"occupied crumbling tile did not lower");
    for(int n=0;n<20;++n)state.step(h,outside,outside,.1f);
    require(state.drop==0,"crumbling displacement persisted after departure");
    h.kind=HazardKind::ShiftingFloor;state.reset();
    for(int n=0;n<5;++n)state.step(h,inside,inside,.1f);
    require(std::abs(state.carry)>.01f,"occupied shifting tile did not carry");
    for(int n=0;n<20;++n)state.step(h,outside,outside,.1f);
    require(std::abs(state.carry)<.0001f,"shifting displacement persisted after departure");
    for(auto kind:{HazardKind::FlameJets,HazardKind::SpikePress}){
        h.kind=kind;
        for(bool reverse:{false,true}){
            state.reset();state.time=1.3f;
            const Vec3 a{0,0,reverse?2.f:-2.f},b{0,0,reverse?-3.f:3.f};
            require(state.step(h,a,b,.01f),"active hazard missed tracked swept crossing");
            state.reset();require(!state.step(h,a,b,.01f),"inactive hazard injured a crossing");
        }
    }
    h.kind=HazardKind::SwingingBlade;
    for(bool reverse:{false,true}){
        state.reset();state.time=1.f;
        const Vec3 a{reverse?.6f:-.6f,0,0},b{reverse?-.6f:.6f,0,0};
        require(state.step(h,a,b,.1f),"blade missed lateral sweep");
    }
    state.reset();require(state.step(h,{.4f,0,0},{.4f,0,0},1.f),"moving blade missed stationary player");
    state.reset();state.time=1.f;
    require(!state.step(h,{-.6f,0,0},{-.3f,0,0},.1f),"blade hit at a different time");
    state.reset();require(!state.step(h,{-.6f,0,1},{.6f,0,1},.1f),"blade hit outside longitudinal plane");
    for(float dt:{1.f/60,1.f/90,1.f/120}){
        state.reset();require(state.step(h,inside,inside,dt),"blade initial contact missed");
        require(!state.step(h,inside,inside,dt),"blade cooldown failed");
    }
    h.kind=HazardKind::NarrowLedge;state.reset();
    require(!state.step(h,{0,0,-.5f},{0,0,.5f},.1f,.5f),"slow centred ledge crossing injured");
    state.reset();require(state.step(h,{0,0,-.5f},{0,0,.5f},.1f,.9f),"fast ledge crossing did not trigger");
}

void timedHazardsFullNavigableWidth(){
    using L=DungeonLayout;
    int checked=0,flames=0,spikes=0,blades=0;
    for(auto seed:{1u,19u,137u}){
        for(auto area:{Playspace{2.4f,2.4f},Playspace{3.6f,2.f},Playspace{5.f,5.f}}){
            L layout(seed,area);
            for(int id=24;id<L::landmarkCount;++id){
                if(!layout.containsRoom(id))continue;
                layout.enter(id);
                const auto& room=layout.room();
                if(!room.hazard)continue;
                const auto& h=*room.hazard;
                const Vec3 right=h.right();
                // Verify every walkable lateral offset across the passage at
                // h.center falls inside [-h.halfWidth, +h.halfWidth].
                for(float sign:{-1.f,1.f}){
                    float wallDist=0.f;
                    for(float d=.04f;d<=12.f;d+=.04f){
                        const Vec3 p=h.center+right*(sign*d);
                        if(!room.walkable(p) || room.traversableFraction(h.center,p)<.999f ||
                           std::abs(room.height(p.x,p.z)-h.center.y)>.05f)break;
                        wallDist=d;
                    }
                    require(h.halfWidth>=wallDist-.045f,"timing hazard narrower than navigable passage width");
                    const float hug=std::max(0.f,wallDist-.03f);
                    const Vec3 a=h.center+right*(sign*hug)-h.forward*.6f;
                    const Vec3 b=h.center+right*(sign*hug)+h.forward*.6f;
                    if(h.kind==HazardKind::FlameJets || h.kind==HazardKind::SpikePress){
                        HazardState st;
                        st.time=std::fmod(4.f-h.phase+1.6f,4.f); // active window (cycle=0.40)
                        require(st.step(h,a,b,.02f),"active flame/spike trap could be sidestepped along wall");
                    }else if(h.kind==HazardKind::SwingingBlade){
                        HazardState st;
                        bool hit=false;
                        for(int n=0;n<400 && !hit;++n)hit=st.step(h,h.center+right*(sign*hug),h.center+right*(sign*hug),.01f);
                        require(hit,"swinging blade sweep missed player hugging wall");
                    }
                }
                ++checked;
                if(h.kind==HazardKind::FlameJets)++flames;
                if(h.kind==HazardKind::SpikePress)++spikes;
                if(h.kind==HazardKind::SwingingBlade)++blades;
            }
        }
    }
    require(checked>=20 && flames>0 && spikes>0 && blades>0,"full-width hazard regression covered too few traps");
    // Verify pit-crossing hazards (NarrowLedge / ShiftingFloor / CrumblingFloor)
    // expand across the full walking lane cleanly rather than a tiny 0.35m slit.
    int pits=0,expandedPits=0;
    for(auto seed:{1u,19u,137u}){
        for(auto area:{Playspace{2.4f,2.4f},Playspace{3.6f,2.f},Playspace{5.f,5.f}}){
            L layout(seed,area);
            for(int id=24;id<L::landmarkCount;++id){
                if(!layout.containsRoom(id))continue;
                layout.enter(id);
                const auto& room=layout.room();
                if(!room.hazard || !room.hazard->hasPit())continue;
                const auto& h=*room.hazard;
                ++pits;
                if(h.halfLength>=.55f)++expandedPits;
                const Vec3 r=h.right();
                // Every interior corner of the pit stays inside walkable floor.
                for(float sx:{-1.f,1.f})for(float sz:{-1.f,1.f}){
                    const Vec3 c=h.center+r*(sx*std::max(0.f,h.halfWidth-.05f))+h.forward*(sz*std::max(0.f,h.halfLength-.05f));
                    require(room.walkable(c),"crossing pit corner spilled outside walkable corridor");
                }
            }
        }
    }
    require(pits>=10 && expandedPits>=5,"crossing bridge/pit traps did not expand along the walking lane");
}

void auditLowWallJumpSillsAndPortalsAndDensity(){
    using L=DungeonLayout;
    // 1. Encounter density: landmarks >= 40%, galleries >= 45%.
    int landmarkTotal=0,landmarkResidents=0,galleryTotal=0,galleryResidents=0;
    for(int d=0;d<8;++d){
        for(int s=0;s<16;++s){
            ++landmarkTotal;
            if(L::residentRoom(L::roomId(d,s)))++landmarkResidents;
        }
    }
    require(landmarkResidents*100>=landmarkTotal*60,"landmark encounter density too low");
    L dense(137,{2.4f,2.4f});
    for(int wing=0;wing<16;++wing){
        for(int n=0;n<dense.wingCounts()[wing];++n){
            ++galleryTotal;
            if(L::residentRoom(L::passage(wing,n)))++galleryResidents;
        }
    }
    require(galleryResidents*100>=galleryTotal*70,"gallery encounter density too low");

    // 2. Logical low-wall jump sills (0.55-0.70m high, clear of doorways, wall-to-wall)
    //    and reciprocal portal alignment + solid doorway shoulders in grand bays.
    int hopChecked=0,portalShoulders=0;
    for(auto area:{Playspace{2.4f,2.4f},Playspace{4.f,4.f}}){
        L layout(137,area),neighbour(137,area);
        for(int id=0;id<L::landmarkCount;++id){
            if(!layout.containsRoom(id))continue;
            layout.enter(id);
            const auto& room=layout.room();
            if(room.obstacle.kind==BodyMove::Hop && !room.brokenWall){
                ++hopChecked;
                const auto& o=room.obstacle;
                require(o.clearance>=.55f && o.clearance<=.70f,"jump sill height outside 0.55-0.70m low-wall band");
                auto farFrom=[&](const Gate& g){
                    Vec3 d=o.center-g.center;d.y=0;
                    return iron::length(d)>=std::max(.40f,g.halfWidth*.50f);
                };
                require(farFrom(room.entry) && farFrom(room.exit),"jump sill crowds a doorway");
                if(room.branch)require(farFrom(*room.branch),"jump sill crowds a branch doorway");
                if(room.crossroad)require(farFrom(*room.crossroad),"jump sill crowds a crossroad doorway");
            }
            // Verify every connected exit has a reciprocal portal in the destination room
            // and check that same-district doorways reserve solid masonry shoulders.
            if(room.exit.destination>=0 && layout.containsRoom(room.exit.destination)){
                neighbour.enter(room.exit.destination);
                const auto& other=neighbour.room();
                const bool reciprocal=other.entry.destination==id || other.exit.destination==id ||
                    (other.branch && other.branch->destination==id) ||
                    (other.crossroad && other.crossroad->destination==id);
                require(reciprocal,"exit portal lacks reciprocal connection");
                const Vec3 side{-room.exit.forward.z,0,room.exit.forward.x};
                for(float s:{-1.f,1.f}){
                    const Vec3 shoulderPt=room.exit.center+side*(s*(room.exit.halfWidth+.15f))-room.exit.forward*.10f;
                    if(!room.walkable(shoulderPt))++portalShoulders;
                }
            }
        }
    }
    require(hopChecked>=4,"low-wall jump sill audit checked too few rooms");
    require(portalShoulders>=40,"same-district doorways missing solid masonry shoulders");
}

void chestRoomBoundariesClosed(){
    using L=DungeonLayout;
    for(auto area:{Playspace{1,1},Playspace{2,1.5f},Playspace{2.4f,2.4f},Playspace{5,5}}){
        L layout(137,area);
        for(int d=0;d<8;++d){
            std::vector<int> ids;
            for(int slot:{0,7,11,14})ids.push_back(L::roomId(d,slot));
            for(int a=2;a<L::annexesPerFloor;++a)ids.push_back(L::annex(d,a));
            for(int wing:{2*d,2*d+1}){
                if(layout.containsRoom(L::passage(wing,5)))ids.push_back(L::passage(wing,5));
                if(layout.containsRoom(L::junctionRoom(wing,0,2)))ids.push_back(L::junctionRoom(wing,0,2));
            }
            for(int id:ids){
                layout.enter(id);
                const auto& room=layout.room();
                auto isGate=[&](Vec3 p){
                    auto atGate=[&](const Gate& g){
                        auto delta=p-g.center;delta.y=0;
                        return std::abs(iron::dot(delta,g.forward))<.002f && iron::length(delta)<g.halfWidth+.002f;
                    };
                    return atGate(room.entry) || (!L::blindEnd(id) && atGate(room.exit)) ||
                           (room.branch && atGate(*room.branch)) || (room.crossroad && atGate(*room.crossroad));
                };
                auto coveredByEdge=[&](Vec3 mid,Vec3 outward){
                    for(const auto& e:room.edges){
                        Vec3 d=e.b-e.a;d.y=0;
                        const float l2=iron::dot(d,d);
                        if(l2<1e-10f)continue;
                        const Vec3 edgeOut=iron::unit(Vec3{d.z,0,-d.x});
                        if(iron::dot(edgeOut,outward)<.99f)continue;
                        const float t=std::clamp(iron::dot(mid-e.a,d)/l2,0.f,1.f);
                        const Vec3 q=e.a+d*t;
                        if(std::hypot(q.x-mid.x,q.z-mid.z)<.002f)return true;
                    }
                    return false;
                };
                for(const auto& f:room.floors){
                    const std::array<std::pair<Vec3,Vec3>,4> sides{{
                        {{(f.minX+f.maxX)*.5f,0,f.minZ},{0,0,-1}},
                        {{f.maxX,0,(f.minZ+f.maxZ)*.5f},{1,0,0}},
                        {{(f.minX+f.maxX)*.5f,0,f.maxZ},{0,0,1}},
                        {{f.minX,0,(f.minZ+f.maxZ)*.5f},{-1,0,0}},
                    }};
                    for(const auto& [mid,out]:sides){
                        if(room.walkable(mid+out*.002f) || isGate(mid))continue;
                        require(coveredByEdge(mid,out),"chest room non-passage boundary lacks closed wall edge");
                    }
                }
            }
        }
    }
}

void auditContinuousVisualFlowInvariant(){
    using L=DungeonLayout;
    int gatesVerified=0,perimeterChecked=0;
    for(uint32_t seed:{42u,137u,777u}){
        for(auto area:{Playspace{2.0f,1.5f},Playspace{2.4f,2.4f},Playspace{4.0f,4.0f}}){
            L layout(seed,area),nb(seed,area);
            std::vector<int> ids;
            for(int i=0;i<L::landmarkCount;++i)ids.push_back(i);
            for(int d=0;d<8;++d)for(int a=0;a<L::annexesPerFloor;++a)ids.push_back(L::annex(d,a));
            for(int w=0;w<4;++w){
                for(int n=0;n<std::min(12,layout.wingCounts()[w]);++n)ids.push_back(L::passage(w,n));
                for(int p=0;p<4;++p){
                    const int j=L::junctionRoom(w,0,p);
                    if(layout.containsRoom(j))ids.push_back(j);
                }
            }
            for(int id:ids){
                if(!layout.containsRoom(id))continue;
                layout.enter(id);
                const auto& cell=layout.room();
                auto checkGate=[&](const Gate& g,Vec3 out){
                    if(g.destination<0 || !layout.containsRoom(g.destination))return;
                    nb.enter(g.destination);
                    const auto& other=nb.room();
                    const Gate* landing=&other.entry;
                    if(other.exit.destination==id)landing=&other.exit;
                    else if(other.branch && other.branch->destination==id)landing=&*other.branch;
                    else if(other.crossroad && other.crossroad->destination==id)landing=&*other.crossroad;
                    require(landing->destination==id,"connected doorway missing reciprocal gate");
                    // 1. Exact doorway width symmetry (zero half-width step gap).
                    require(std::abs(g.halfWidth-landing->halfWidth)<.001f,
                            "navigation/visual flow failure: connected doorway width mismatch");
                    // 2. Continuous floor across the entire navigable throat with zero lateral snap.
                    const Vec3 in=landing->forward*(landing==&other.entry?1.f:-1.f);
                    const Vec3 across{out.z,0,-out.x},right{in.z,0,-in.x};
                    const float inner=std::max(0.f,g.halfWidth-.04f);
                    for(float f:{-.9f,-.45f,0.f,.45f,.9f}){
                        const float u=inner*f;
                        const Vec3 pA=g.center+across*u-out*.04f;
                        const Vec3 pB=landing->center+right*u+in*.04f;
                        if(!cell.walkable(pA))continue;
                        require(other.walkable(pB),
                                "navigation/visual flow failure: walkable threshold deviates into solid wall in neighbour");
                        const float dyA=cell.height(pA.x,pA.z)-g.center.y;
                        const float dyB=other.height(pB.x,pB.z)-landing->center.y;
                        require(std::abs(dyA-dyB)<.08f,
                                "navigation/visual flow failure: discontinuous floor elevation across doorway");
                    }
                    ++gatesVerified;
                };
                checkGate(cell.entry,cell.entry.forward*-1.f);
                checkGate(cell.exit,cell.exit.forward);
                if(cell.branch)checkGate(*cell.branch,cell.branch->forward);
                if(cell.crossroad)checkGate(*cell.crossroad,cell.crossroad->forward);
                // 3. Every non-navigable perimeter edge of a WalkRect room is sealed by a WallEdge.
                if(cell.sectors.empty()){
                    auto isGateEdge=[&](Vec3 mid){
                        auto at=[&](const Gate& g){
                            Vec3 d=mid-g.center;d.y=0;
                            return std::abs(iron::dot(d,g.forward))<.002f && iron::length(d)<g.halfWidth+.002f;
                        };
                        return at(cell.entry) || (!L::blindEnd(id) && at(cell.exit)) ||
                               (cell.branch && at(*cell.branch)) || (cell.crossroad && at(*cell.crossroad));
                    };
                    for(const auto& f:cell.floors){
                        const std::array<std::pair<Vec3,Vec3>,4> sides{{
                            {{(f.minX+f.maxX)*.5f,0,f.minZ},{0,0,-1}},
                            {{f.maxX,0,(f.minZ+f.maxZ)*.5f},{1,0,0}},
                            {{(f.minX+f.maxX)*.5f,0,f.maxZ},{0,0,1}},
                            {{f.minX,0,(f.minZ+f.maxZ)*.5f},{-1,0,0}},
                        }};
                        for(const auto& [mid,out]:sides){
                            if(cell.walkable(mid+out*.002f) || isGateEdge(mid))continue;
                            bool covered=false;
                            for(const auto& e:cell.edges){
                                Vec3 d=e.b-e.a;d.y=0;
                                const float l2=iron::dot(d,d);
                                if(l2<1e-10f)continue;
                                const Vec3 eOut=iron::unit(Vec3{d.z,0,-d.x});
                                if(iron::dot(eOut,out)<.99f)continue;
                                const float t=std::clamp(iron::dot(mid-e.a,d)/l2,0.f,1.f);
                                const Vec3 q=e.a+d*t;
                                if(std::hypot(q.x-mid.x,q.z-mid.z)<.002f){covered=true;break;}
                            }
                            require(covered,"navigation/visual flow failure: non-navigable perimeter lacks wall edge");
                            ++perimeterChecked;
                        }
                    }
                }
            }
        }
    }
    require(gatesVerified>=4000 && perimeterChecked>=10000,"continuous visual flow invariant covered too few rooms");
}

void auditCompactFloorsRareSetpiecesAndOutdoorTraps(){
    using L=DungeonLayout;
    int floorsChecked=0,outdoorTrapsAudited=0,totalTrapsAudited=0;
    for(uint32_t seed:{42u,137u,777u,999u}){
        for(auto area:{Playspace{2.0f,1.5f},Playspace{2.4f,2.4f}}){
            L layout(seed,area,false);
            for(int d=0;d<8;++d){
                // 1. Pre-boss main-path floor travel strictly within [50 m, 80 m].
                double mainM=0.;
                for(int id=L::roomId(d,0);id>=0 && L::district(id)==d && !L::isBossArena(id);id=layout.nextRoom(id)){
                    const auto& path=layout.stagePath(id);
                    for(size_t i=1;i<path.size();++i)mainM+=iron::length(path[i]-path[i-1]);
                }
                require(mainM>=50.0 && mainM<=80.0,"compacted floor main-path travel outside [50, 80] m");

                // 2. Starting room (Chamber 0 and every floor entrance slot 0) strictly safe.
                const int startId=L::roomId(d,0);
                layout.enter(startId);
                const auto& r0=layout.room();
                require(r0.safeRoom && !L::residentRoom(startId) && !r0.hazard && !r0.needles &&
                        !r0.windowAmbushEligible && !r0.doppelgangerEligible,
                        "starting chamber violated safe-room invariant");

                // 3. Collect all rooms on floor d and count rare setpieces + audit traps.
                std::vector<int> floorIds;
                for(int s=0;s<16;++s)floorIds.push_back(L::roomId(d,s));
                for(int a=0;a<L::annexesPerFloor;++a)floorIds.push_back(L::annex(d,a));
                for(int w:{2*d,2*d+1}){
                    for(int n=0;n<layout.wingCounts()[w];++n){
                        const int p=L::passage(w,n);
                        if(layout.containsRoom(p))floorIds.push_back(p);
                        const int par=L::parallelRoom(w,n);
                        if(layout.containsRoom(par))floorIds.push_back(par);
                    }
                    for(int g=0;g<2;++g)for(int pt=0;pt<4;++pt){
                        const int j=L::junctionRoom(w,g,pt);
                        if(layout.containsRoom(j))floorIds.push_back(j);
                    }
                }
                int jumpHoles=0,narrowLedges=0,windowAmbushes=0,doppelgangers=0;
                for(int id:floorIds){
                    layout.enter(id);
                    const auto& room=layout.room();
                    require(!(room.windowAmbushEligible && room.doppelgangerEligible),
                            "room marked both window-ambush and doppelganger eligible");
                    if(room.obstacle.kind==BodyMove::Hop)++jumpHoles;
                    if(room.windowAmbushEligible)++windowAmbushes;
                    if(room.doppelgangerEligible)++doppelgangers;
                    if(room.hazard){
                        ++totalTrapsAudited;
                        const auto& h=*room.hazard;
                        if(h.kind==HazardKind::NarrowLedge)++narrowLedges;
                        if(room.outdoors){
                            ++outdoorTrapsAudited;
                            require(h.kind!=HazardKind::SwingingBlade && h.kind!=HazardKind::SpikePress,
                                    "ceiling-anchored trap spawned in open-sky outdoor room");
                        }
                        // Every trap (indoor & outdoor) clears every doorway threshold.
                        const Vec3 rDir=h.right();
                        auto checkGateClear=[&](const Gate& g){
                            if(g.destination<0)return;
                            const Vec3 gRight{-g.forward.z,0,g.forward.x};
                            for(float sx:{-1.f,0.f,1.f})for(float sz:{-1.f,0.f,1.f}){
                                const Vec3 pt=h.center+rDir*(sx*h.halfWidth)+h.forward*(sz*h.halfLength);
                                const Vec3 dv=pt-g.center;
                                const float zDist=std::abs(iron::dot(dv,g.forward));
                                const float latDist=std::abs(iron::dot(dv,gRight));
                                require(!(zDist<.30f && latDist<g.halfWidth+.15f),
                                        "trap protrudes across doorway threshold");
                            }
                        };
                        checkGateClear(room.entry);
                        checkGateClear(room.exit);
                        if(room.branch)checkGateClear(*room.branch);
                        if(room.crossroad)checkGateClear(*room.crossroad);
                    }
                }
                require(jumpHoles>=2,"compacted floor has too few jump-through-the-hole shortcuts");
                require(narrowLedges>=2,"compacted floor has too few narrow ledges");
                require(windowAmbushes>=3 && windowAmbushes<=6,"compacted floor window-ambush quota out of balanced [3, 6] range");
                require(doppelgangers>=1 && doppelgangers<=4,"compacted floor doppelganger quota out of balanced [1, 4] range");
                ++floorsChecked;
            }
        }
    }
    require(floorsChecked==64 && totalTrapsAudited>=100,"compact floor & trap audit covered too few floors/traps");

    // 4. Cross-gate coordinate transform audit across entry/exit/branch/crossroad portals
    //    (including folded/rotated gates and reverse crossings for pursuing enemies).
    int gatesVerified=0;
    for(uint32_t seed:{42u,137u}){
        DungeonLayout layout(seed,{2.4f,2.4f},false);
        for(int fromId=0;fromId<L::landmarkCount;++fromId){
            if(!layout.containsRoom(fromId))continue;
            layout.enter(fromId);
            const auto fromRoom=layout.room();
            std::vector<int> neighbors;
            if(fromRoom.entry.destination>=0)neighbors.push_back(fromRoom.entry.destination);
            if(fromRoom.exit.destination>=0)neighbors.push_back(fromRoom.exit.destination);
            if(fromRoom.branch && fromRoom.branch->destination>=0)neighbors.push_back(fromRoom.branch->destination);
            if(fromRoom.crossroad && fromRoom.crossroad->destination>=0)neighbors.push_back(fromRoom.crossroad->destination);
            for(int toId:neighbors){
                const auto srcFrame=fromRoom.gateTo(toId);
                require(srcFrame.has_value(),"gateTo failed for known neighbor");
                require(iron::dot(srcFrame->inward,srcFrame->outward)<-.999f,"gateTo inward/outward not opposite");
                const Vec3 srcAcross{srcFrame->outward.z,0,-srcFrame->outward.x};
                const Vec3 behindPos=srcFrame->center-srcFrame->outward*.80f+srcAcross*.18f;
                const auto mapped=layout.transformAcrossGate(fromId,toId,behindPos,srcFrame->outward,.65f);
                require(mapped.has_value(),"transformAcrossGate failed for direct reciprocal gate");
                DungeonLayout checkTo=layout;
                checkTo.enter(toId);
                const auto dstFrame=checkTo.room().gateTo(fromId);
                require(dstFrame.has_value(),"reciprocal gate missing in destination room");
                require(iron::dot(mapped->direction,dstFrame->inward)>.999f,
                        "transformAcrossGate direction misaligned with destination inward axis");
                const float mappedDepth=iron::dot(mapped->position-dstFrame->center,dstFrame->inward);
                require(std::abs(mappedDepth-(-.80f))<1e-3f,"transformAcrossGate depth mismatch");
                require(checkTo.room().walkable(mapped->thresholdPos),
                        "transformAcrossGate thresholdPos not walkable inside destination room");
                const float arrInward=iron::dot(mapped->thresholdPos-dstFrame->center,dstFrame->inward);
                require(arrInward>=-.05f && arrInward<=1.5f,
                        "transformAcrossGate thresholdPos placed outside destination doorway zone");
                // Round-trip back from toId -> fromId must recover exact point & direction.
                const auto roundTrip=layout.transformAcrossGate(toId,fromId,mapped->position,mapped->direction*-1.f);
                require(roundTrip.has_value(),"reverse transformAcrossGate failed");
                require(iron::length(roundTrip->position-behindPos)<1e-3f,
                        "round-trip transformAcrossGate position drift");
                require(iron::dot(roundTrip->direction,srcFrame->inward)>.999f,
                        "round-trip transformAcrossGate direction drift");
                ++gatesVerified;
            }
        }
        // Non-adjacent rooms must return std::nullopt.
        require(!layout.transformAcrossGate(0,23,{0,0,0}).has_value(),
                "transformAcrossGate falsely matched non-adjacent rooms");
    }
    require(gatesVerified>=100,"cross-gate transform audit checked too few portals");
}

}
int main(int argc,char** argv) try {
    if(argc==2 && std::string_view(argv[1])=="--distances"){
        std::cout<<"physical_m,expanded,seed,floor,shortest_lower_bound_m,main_centerline_m\n";
        for(auto area:{Playspace{1,2},Playspace{2,1.5f},Playspace{2.4f,2.4f},Playspace{2.8f,2.6f},Playspace{4,4},Playspace{5,5}})
            for(bool expanded:{false,true})floorDistance(area,expanded,137,true);
        return 0;
    }
    reciprocalTrackedRoutes();
    wardBranches();crossroads();foldedStoreys();authoredAisles();
    circularWalk();
    for(unsigned seed:{137u,824u}){
        compactGalleryCircuits({2.4f,2.4f},seed);
        compactGalleryCircuits({2.f,1.5f},seed);
    }
    floorDistance({1.f,1.5f},true,137);
    for(auto area:{Playspace{.6f,.6f},Playspace{1,2},Playspace{2,1.5f},Playspace{2.4f,2.4f},Playspace{5,5},Playspace{8,8}})
        for(bool expanded:{false,true})for(unsigned seed:{137u,824u})floorDistance(area,expanded,seed);

    for(auto area:{Playspace{1,1},Playspace{1,2},Playspace{2,1}}){
        for(bool expand:{false,true}){
            run(area,137,expand);
            forks(area,137,expand);
        }
    }
    run({2,1.5f},137,true);
    forks({2,1.5f},137,true);
    DungeonLayout expanded(137,{2,1.5f},true);
    for(int id=0;id<DungeonLayout::landmarkCount;++id){
        expanded.enter(id);
        if(expanded.room().platform)continue; // Moving decks have their own tracking tests.
        const auto& tracked=expanded.stagePath(id);
        const auto& visual=expanded.room().path;
        require(tracked.size()==visual.size(),"expanded corridor topology");
        for(size_t i=1;i<tracked.size();++i){
            auto chartStep=visual[i]-visual[i-1];chartStep.y=0;
            const auto physical=tracked[i]-tracked[i-1];
            require(near(expanded.galleryStageDelta(chartStep),physical),"expanded aisle misses tracked leg");
            require(iron::length(chartStep)+.0005f>=1.25f*iron::length(physical),"missing walking gain");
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
    breachHopPaths();
    chestRoomBoundariesClosed();
    auditContinuousVisualFlowInvariant();
    auditCompactFloorsRareSetpiecesAndOutdoorTraps();
    timedHazardState();
    timedHazardsFullNavigableWidth();
    auditLowWallJumpSillsAndPortalsAndDensity();
    walkStreetNetwork();
    trackedDungeonJump();rollingCrossings();platformRequiresBoarding();pumpCage();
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

    d.enter(DungeonLayout::finalRoom,true);d.setBounds({2.8f,2.1f});
    require(d.index()==DungeonLayout::finalRoom && d.complete(),"lost completed checkpoint on resize");
    bool invalid=false;try{d.enter(11,true);}catch(const std::invalid_argument&){invalid=true;}
    require(invalid&&d.index()==DungeonLayout::finalRoom&&d.complete(),"accepted impossible checkpoint");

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
    // Verify navigable playspace bounds and route reachability across generated rooms.
    {
        DungeonRoom island;
        island.floors={{0,1,0,1},{3,4,0,1}};
        island.path={{.5f,0,.1f},{.5f,0,.9f}};
        require(island.reachableFromRoute({.5f,0,.5f}),"connected floor point not reachable");
        require(!island.reachableFromRoute({3.5f,0,.5f}),"disconnected floor island falsely reachable");
        for(auto area:{Playspace{1.5f,2.f},Playspace{2.4f,2.4f},Playspace{3.f,3.f}}){
            for(auto seed:{1u,137u}){
                DungeonLayout grid(seed,area);
                for(int d=0;d<8;++d){
                    for(int slot:{0,1,2,3,7,11,14}){
                        const int id=DungeonLayout::roomId(d,slot);
                        if(!grid.containsRoom(id))continue;
                        grid.enter(id);
                        const auto& r=grid.room();
                        require(r.hasNavigableBounds && r.navigableBounds.maxX>r.navigableBounds.minX &&
                                r.navigableBounds.maxZ>r.navigableBounds.minZ,"missing navigable bounds");
                        for(const auto& pt:r.path){
                            require(r.walkable(pt) && r.inNavigablePlayspace(pt,.06f) && r.reachableFromRoute(pt),
                                    "route waypoint outside navigable playspace");
                        }
                    }
                }
                // Quest rec7 regression: jump sills only sit in clean straight
                // single-aisle chokes (never slicing across wide watch bays or
                // corners) and gallery navigableBounds match physical bounds.
                for(int wing=0;wing<4;++wing){
                    for(int n:{2,5}){
                        const int gid=DungeonLayout::passage(wing,n);
                        if(!grid.containsRoom(gid))continue;
                        grid.enter(gid);
                        const auto& r=grid.room();
                        require(r.hasNavigableBounds,"gallery missing navigable bounds");
                        if(r.obstacle.kind==BodyMove::Hop && !r.brokenWall){
                            const auto& o=r.obstacle;
                            require(o.halfWidth<=std::max(r.halfWidth+.50f,r.halfWidth*1.35f),
                                    "jump sill stretched across open bay instead of single-aisle choke");
                            const Vec3 fwd=iron::unit({o.forward.x,0,o.forward.z});
                            for(float ds:{-.28f,.28f}){
                                const Vec3 probe=o.center+fwd*ds;
                                require(r.walkable(probe) && r.traversableFraction(o.center,probe)>=.999f,
                                        "jump sill lacks straight approach/landing corridor");
                            }
                        }
                    }
                }
            }
        }
        // Quest rec8 regression: natural enclosed room proportions (rooms do
        // not stretch unboundedly to fill huge playspaces), stair landings stay
        // level at escherFlight doorways, and escherFlight/ladder rooms keep
        // compact enclosed footprints without watch-bay blowout.
        {
            DungeonLayout huge(137,{8.f,8.f});
            huge.enter(0);
            float floorArea=0.f;
            for(const auto& f:huge.room().floors)
                floorArea+=(f.maxX-f.minX)*(f.maxZ-f.minZ);
            require(floorArea<8.f*8.f*.80f,"grandBay stretched to fill entire 8x8m playspace");
            for(auto area:{Playspace{2.0f,1.5f},Playspace{2.4f,2.4f},Playspace{2.8f,2.6f}}){
                DungeonLayout g(137,area);
                const int escherId=DungeonLayout::passage(0,6);
                if(g.containsRoom(escherId)){
                    g.enter(escherId);
                    const auto& r=g.room();
                    require(r.escherFlight,"expected escherFlight at passage(0,6)");
                    auto flatGate=[&](const Gate& gate,Vec3 out){
                        const Vec3 side{out.z,0,-out.x};
                        for(float u:{-.35f,0.f,.35f}){
                            const Vec3 p=gate.center+side*u-out*.05f;
                            if(r.walkable(p))
                                require(std::abs(r.height(p.x,p.z)-gate.center.y)<.025f,
                                        "escherFlight stair sloped across doorway landing");
                        }
                    };
                    flatGate(r.entry,r.entry.forward*-1.f);
                    flatGate(r.exit,r.exit.forward);
                }
            }
        }
        // Quest rec12 regression: rolling floor spatial alignment & facing direction
        // (zero 180-degree yaw snap, forward walking moves forward along corridor),
        // and 100% unobstructed two-sided ladder clearance across all seeds & playspaces.
        {
            int verifiedRollers=0,verifiedLadders=0;
            for(uint32_t seed:{42u,137u,777u,999u}){
                for(auto area:{Playspace{1.f,2.f},Playspace{2.f,1.5f},Playspace{2.f,2.f},Playspace{2.4f,2.4f}}){
                    DungeonLayout grid(seed,area);
                    // 1. Rolling floor & stair-wheel alignment + lateral facing consistency.
                    for(int slot:{2,10,13}){
                        const int id=DungeonLayout::roomId(0,slot);
                        grid.enter(id);
                        const auto& r=grid.room();
                        require(r.platform.has_value(),"expected moving platform room");
                        const auto sp=grid.stagePath(id);
                        const auto chord=iron::unit(sp.back()-sp.front());
                        const auto spunChord=iron::unit(iron::rotate(iron::angles(grid.yaw()),chord));
                        require(iron::dot(spunChord,r.entry.forward)>.999f,
                                "rolling floor yaw misaligned with entry threshold forward direction");
                        require(iron::dot(spunChord,r.exit.forward)>.999f,
                                "rolling floor yaw misaligned with exit threshold forward direction");
                        // Stepping right in physical stage must move right in world space.
                        const Vec3 stageRight{-chord.z,0,chord.x};
                        const Vec3 spunRight=iron::unit(iron::rotate(iron::angles(grid.yaw()),stageRight));
                        const Vec3 c0=sp.front()+(sp.back()-sp.front())*.5f;
                        grid.step(Vec3{c0.x,1.65f,c0.z});
                        const Vec3 w0=grid.world(Vec3{c0.x,1.65f,c0.z});
                        const Vec3 cR=c0+stageRight*.08f;
                        grid.step(Vec3{cR.x,1.65f,cR.z});
                        const Vec3 wR=grid.world(Vec3{cR.x,1.65f,cR.z});
                        const Vec3 deltaW{wR.x-w0.x,0,wR.z-w0.z};
                        require(iron::dot(deltaW,spunRight)>.01f,
                                "rolling floor lateral step inverted relative to player facing");
                        ++verifiedRollers;
                    }
                    // 2. All ladder rooms across the floor must have unobstructed two-sided
                    //    approach clearance and symmetric front/back latch reachability.
                    for(int id=0;id<DungeonLayout::addressLimit;++id){
                        if(!grid.containsRoom(id))continue;
                        grid.enter(id);
                        const auto& r=grid.room();
                        if(r.obstacle.kind!=BodyMove::Ladder)continue;
                        require(r.ladderClearTwoSided(.55f,.22f),
                                ("ladder blocked by wall or lacks two-sided clearance in room "+std::to_string(id)).c_str());
                        const Vec3 frontStand=r.ladderApproachPoint(false,.36f);
                        const Vec3 backStand=r.ladderApproachPoint(true,.36f);
                        require(r.walkable(frontStand) && r.walkable(backStand),
                                "ladder front/back approach standing point not walkable");
                        require(frontStand.y<.05f && backStand.y>r.obstacle.rise-.05f,
                                "ladder front/back approach points not at expected floor elevations");
                        const Vec3 rungFront=r.obstacle.rung(2);
                        const Vec3 rungBack=r.obstacle.rung(4)+r.obstacle.forward*.17f;
                        require(r.ladderLatchReachable(frontStand,rungFront),
                                "ladder failed front-side latch reach check");
                        require(r.ladderLatchReachable(backStand,rungBack),
                                "ladder failed back-side latch reach check");
                        ++verifiedLadders;
                    }
                }
            }
            require(verifiedRollers>=48 && verifiedLadders>=400,
                    "rec12 roller/ladder audit covered too few rooms");
        }
        // Quest rec15 regression: zero transition-stuck doorways under slow,
        // diagonal jamb-slide, pause-at-threshold, and back-and-forth/quick-retreat
        // crossings across all gate types and seeds (42, 137, 777, 999), zero floor
        // overshoot behind axis-aligned doorways, and strict solidWallSurface checks.
        {
            int testedGates=0,verifiedSolidWalls=0,verifiedOpenDoorRejects=0,verifiedMidAirRejects=0,verifiedOutdoorRejects=0;
            for(uint32_t seed:{42u,137u,777u,999u}){
                for(const auto& [area,exp]:std::array<std::pair<Playspace,bool>,2>{{{{2.4f,2.4f},false},{{2.0f,2.0f},true}}}){
                    DungeonLayout grid(seed,area,exp);
                    std::vector<int> rooms;
                    for(int s=0;s<16;++s){
                        const int id=DungeonLayout::roomId(0,s);
                        if(grid.containsRoom(id))rooms.push_back(id);
                    }
                    for(int w=0;w<2;++w){
                        for(int n=0;n<grid.wingCounts()[w];++n){
                            const int id=DungeonLayout::passage(w,n);
                            if(grid.containsRoom(id))rooms.push_back(id);
                        }
                        for(int g=0;g<2;++g)for(int p=0;p<4;++p){
                            const int id=DungeonLayout::junctionRoom(w,g,p);
                            if(grid.containsRoom(id))rooms.push_back(id);
                        }
                    }
                    for(int a=0;a<5;++a){
                        const int id=DungeonLayout::annex(0,a);
                        if(grid.containsRoom(id))rooms.push_back(id);
                    }
                    for(int rid:rooms){
                        grid.enter(rid);
                        const auto& r=grid.room();
                        // Verify solidWallSurface rejects outdoor rooms, open doorways, and mid-room air,
                        // while snapping cleanly onto solid indoor masonry walls.
                        if(r.outdoors || r.brokenWall){
                            Vec3 wp{},wn{};
                            for(const auto& e:r.edges){
                                const Vec3 mid=(e.a+e.b)*.5f;
                                require(!r.solidWallSurface(mid,wp,wn,.55f),
                                        "solidWallSurface accepted outdoor/brokenWall edge");
                            }
                            ++verifiedOutdoorRejects;
                        }else if(!r.edges.empty()){
                            Vec3 wp{},wn{};
                            auto rejectGate=[&](const Gate& g){
                                if(g.destination<0)return;
                                require(!r.solidWallSurface(g.center,wp,wn,.55f),
                                        "solidWallSurface accepted open doorway center");
                                ++verifiedOpenDoorRejects;
                            };
                            rejectGate(r.entry);rejectGate(r.exit);
                            if(r.branch)rejectGate(*r.branch);
                            if(r.crossroad)rejectGate(*r.crossroad);
                            for(const auto& e:r.edges){
                                if(e.surface==Surface::Carrier)continue;
                                const Vec3 span{e.b.x-e.a.x,0.f,e.b.z-e.a.z};
                                const float len=std::hypot(span.x,span.z);
                                if(len<1.4f)continue;
                                const Vec3 tan=span*(1.f/len);
                                const Vec3 in=iron::unit({-tan.z,0.f,tan.x},{0.f,0.f,1.f});
                                const Vec3 mid=(e.a+e.b)*.5f;
                                if(r.solidWallSurface(mid+in*.20f,wp,wn,.55f)){
                                    require(iron::length(wn)>.99f,"solidWallSurface returned degenerate normal");
                                    require(r.walkable(wp+wn*.20f) && !r.walkable(wp-wn*.14f),
                                            "solidWallSurface normal did not point from solid stone into walkable floor");
                                    ++verifiedSolidWalls;
                                }
                                // Far mid-room air probe (if deep inside room, must reject with maxDist=0.45m)
                                const Vec3 midAir=mid+in*1.40f;
                                if(r.walkable(midAir)){
                                    float minEdge=1e9f;
                                    for(const auto& oe:r.edges){
                                        const Vec3 os{oe.b.x-oe.a.x,0.f,oe.b.z-oe.a.z};
                                        const float ol2=iron::dot(os,os);
                                        const float t=ol2>1e-8f?std::clamp(iron::dot(Vec3{midAir.x-oe.a.x,0.f,midAir.z-oe.a.z},os)/ol2,0.f,1.f):0.f;
                                        const Vec3 q{oe.a.x+os.x*t,0.f,oe.a.z+os.z*t};
                                        minEdge=std::min(minEdge,std::hypot(midAir.x-q.x,midAir.z-q.z));
                                    }
                                    if(minEdge>.65f){
                                        require(!r.isAnchoredToSolidWall(midAir,.45f),
                                                "isAnchoredToSolidWall accepted mid-room open air");
                                        ++verifiedMidAirRejects;
                                    }
                                }
                            }
                        }
                        if(r.platform || r.carrier || r.obstacle.kind!=BodyMove::Walk)continue;
                        struct TG { Gate g; std::vector<Vec3> sp; bool isEntry; bool isSide; };
                        std::vector<TG> gates;
                        if(r.entry.destination>=0)gates.push_back({r.entry,grid.stagePath(rid),true,false});
                        if(r.exit.destination>=0)gates.push_back({r.exit,grid.stagePath(rid),false,false});
                        if(r.branch && r.branch->destination>=0)gates.push_back({*r.branch,grid.stageBranchPath(rid),false,true});
                        if(r.crossroad && r.crossroad->destination>=0)gates.push_back({*r.crossroad,grid.stageCrossroadPath(rid),false,true});
                        for(const auto& tg:gates){
                            if(tg.sp.size()<2)continue;
                            ++testedGates;
                            const Vec3 outWorld=tg.isEntry?tg.g.forward*-1.f:tg.g.forward;
                            if(tg.isSide && r.sectors.empty() && std::min(std::abs(outWorld.x),std::abs(outWorld.z))<.01f){
                                require(!r.walkable(tg.g.center+outWorld*.12f),
                                        ("phantom walkable floor overshoot behind side doorway in room "+std::to_string(rid)).c_str());
                            }
                            const Vec3 gStage=tg.isEntry?tg.sp.front():tg.sp.back();
                            const Vec3 prevStage=tg.isEntry?tg.sp[1]:tg.sp[tg.sp.size()-2];
                            const Vec3 outStage=iron::unit(gStage-prevStage);
                            const Vec3 sideStage{-outStage.z,0.f,outStage.x};
                            const float startBack=std::min(iron::length(gStage-prevStage)*.80f,.35f);
                            const Vec3 startP=gStage-outStage*startBack;
                            auto resetAt=[&](){
                                grid.enter(rid);
                                grid.step({startP.x,1.65f,startP.z},1.f/90.f);
                                grid.step({startP.x-outStage.x*.02f,1.65f,startP.z-outStage.z*.02f},1.f/90.f);
                                grid.step({startP.x,1.65f,startP.z},1.f/90.f);
                            };
                            // 1. Slow 1mm/frame crossing
                            resetAt();
                            bool crossedSlow=false;
                            for(int k=1;k<=600;++k){
                                const Vec3 q=startP+outStage*(.001f*k);
                                if(grid.step({q.x,1.65f,q.z},1.f/90.f)){
                                    crossedSlow=(grid.index()==tg.g.destination);
                                    break;
                                }
                            }
                            require(crossedSlow,("rec15 slow gate crossing stuck in room "+std::to_string(rid)).c_str());
                            // 2. Pause-at-threshold (allowCrossing=false past plane, then unpause & walk)
                            resetAt();
                            const Vec3 past=gStage+outStage*.08f;
                            for(int k=1;k<=30;++k){
                                const Vec3 q=startP+(past-startP)*(float(k)/30.f);
                                grid.step({q.x,1.65f,q.z},1.f/90.f,false);
                            }
                            bool crossedPostPause=false;
                            for(int k=1;k<=40;++k){
                                const Vec3 q=past+outStage*(.005f*k);
                                if(grid.step({q.x,1.65f,q.z},1.f/90.f,true)){
                                    crossedPostPause=(grid.index()==tg.g.destination);
                                    break;
                                }
                            }
                            require(crossedPostPause,("rec15 post-pause threshold stuck in room "+std::to_string(rid)).c_str());
                            // 3. Diagonal jamb-bump + lateral slide into open doorway
                            resetAt();
                            const Vec3 wA=grid.world(Vec3{startP.x,1.65f,startP.z});
                            grid.step({startP.x+sideStage.x*.05f,1.65f,startP.z+sideStage.z*.05f},1.f/90.f);
                            const Vec3 wB=grid.world(Vec3{startP.x+sideStage.x*.05f,1.65f,startP.z+sideStage.z*.05f});
                            const float chartScale=std::max(1.f,iron::length(wB-wA)/.05f);
                            resetAt();
                            // Pick a side & lateral offset that actually bumps a solid jamb wall
                            // (some beveled corner rooms open into the room itself on one side).
                            float jambSign=1.f,jambExtra=.12f;
                            bool hasJambWall=false;
                            {
                                const Vec3 sideW{-tg.g.forward.z,0.f,tg.g.forward.x};
                                resetAt();
                                grid.step({startP.x+sideStage.x*.05f,1.65f,startP.z+sideStage.z*.05f},1.f/90.f);
                                const Vec3 movedW=grid.world(Vec3{startP.x+sideStage.x*.05f,1.65f,startP.z+sideStage.z*.05f})-wA;
                                const bool posSideMapsToPosW=iron::dot(movedW,sideW)>0.f;
                                for(float extra:{.12f,.28f}){
                                    const Vec3 probePos=tg.g.center+outWorld*.20f+sideW*(tg.g.halfWidth+extra);
                                    const Vec3 probeNeg=tg.g.center+outWorld*.20f-sideW*(tg.g.halfWidth+extra);
                                    const bool posWall=posSideMapsToPosW?!r.walkable(probePos):!r.walkable(probeNeg);
                                    const bool negWall=posSideMapsToPosW?!r.walkable(probeNeg):!r.walkable(probePos);
                                    if(posWall || negWall){
                                        jambSign=posWall?1.f:-1.f;
                                        jambExtra=extra;
                                        hasJambWall=true;
                                        break;
                                    }
                                }
                                resetAt();
                            }
                            if(hasJambWall){
                                const float latOut=(tg.g.halfWidth+jambExtra)/chartScale;
                                Vec3 cur=startP;
                                bool crossedSlide=false,leftViaOther=false;
                                auto walkTo=[&](Vec3 dst,int steps){
                                    const Vec3 st=cur;
                                    for(int k=1;k<=steps && !crossedSlide && !leftViaOther;++k){
                                        cur=st+(dst-st)*(float(k)/steps);
                                        if(grid.step({cur.x,1.65f,cur.z},1.f/90.f)){
                                            if(grid.index()==tg.g.destination)crossedSlide=true;
                                            else leftViaOther=true;
                                        }
                                    }
                                };
                                walkTo(gStage-outStage*.12f+sideStage*(jambSign*latOut),25);
                                walkTo(gStage+outStage*.15f+sideStage*(jambSign*latOut),25);
                                walkTo(gStage+outStage*.15f,35);
                                walkTo(gStage+outStage*.48f,35);
                                require(crossedSlide || leftViaOther,
                                        ("rec15 diagonal jamb-slide stuck in room "+std::to_string(rid)).c_str());
                            }
                            // 4. Back-and-forth + immediate shallow-entry quick retreat (zero bounce-lock)
                            resetAt();
                            Vec3 hitStage=startP;
                            bool crossedFwd=false;
                            for(int k=1;k<=120;++k){
                                hitStage=startP+outStage*(.005f*k);
                                if(grid.step({hitStage.x,1.65f,hitStage.z},1.f/90.f)){
                                    crossedFwd=(grid.index()==tg.g.destination);
                                    break;
                                }
                            }
                            require(crossedFwd,"rec15 forward crossing failed before back-and-forth");
                            const bool plainDest=!grid.room().platform && !grid.room().carrier;
                            const bool isGravEdge=DungeonLayout::gravityTransition(rid,tg.g.destination);
                            // Slight +/-1.5cm jitter on newly entered threshold must NOT bounce back.
                            const Vec3 jitterA=hitStage+outStage*.015f;
                            const Vec3 jitterB=hitStage+outStage*.002f;
                            require(!grid.step({jitterA.x,1.65f,jitterA.z},1.f/90.f) &&
                                    !grid.step({jitterB.x,1.65f,jitterB.z},1.f/90.f),
                                    "rec15 threshold bounce-locked on tiny jitter");
                            if(plainDest && !isGravEdge){
                                // Immediate shallow-entry retreat (never stepped >8cm into destination)
                                bool retreated=false;
                                for(int k=1;k<=80;++k){
                                    const Vec3 q=jitterB-outStage*(.004f*k);
                                    if(grid.step({q.x,1.65f,q.z},1.f/90.f)){
                                        retreated=(grid.index()==rid);
                                        break;
                                    }
                                }
                                require(retreated,("rec15 shallow quick-retreat stuck returning to room "+std::to_string(rid)).c_str());
                            }else if(plainDest && isGravEdge){
                                // Gravity-shift edges intentionally suppress rapid oscillation during
                                // cooldown (>= 0.65 s) and inside the 0.32 m spatial dead-band!
                                for(int k=1;k<=30;++k){
                                    const Vec3 q=jitterB-outStage*(.005f*k);
                                    require(!grid.step({q.x,1.65f,q.z},1.f/90.f),
                                            ("rec18 gravity-shift edge oscillated back too early in room "+std::to_string(rid)).c_str());
                                }
                            }
                        }
                    }
                }
            }
            require(testedGates>=500 && verifiedSolidWalls>=200 && verifiedOpenDoorRejects>=200 &&
                    verifiedMidAirRejects>=100 && verifiedOutdoorRejects>=8,
                    "rec15 navigation & solidWallSurface stress test coverage too small");
        }
        // Quest rec16 regression: fresh per-run randomized seeds, varied
        // playspace-sized layouts across seeds, and zero outdoor floor pockets
        // or undelimited outdoor edges/corners across all seeds & playspaces.
        {
            std::set<uint32_t> freshSeeds;
            uint32_t prev=0;
            for(int k=0;k<16;++k){
                const uint32_t s=generateRunSeed(prev);
                require(s!=0 && s!=prev,"generateRunSeed returned zero or repeated previous seed");
                freshSeeds.insert(s);
                prev=s;
            }
            require(freshSeeds.size()>=14,"generateRunSeed failed to produce distinct fresh seeds");

            // Room-scale playspaces must vary Chamber 0 turn/topology across seeds
            // while remaining 100% deterministic for identical seeds and bounded
            // to the active playspace dimensions.
            bool sawLeftTurn=false,sawRightTurn=false;
            for(uint32_t s:{11u,42u,73u,137u,256u,512u,777u,999u}){
                DungeonLayout a(s,{2.4f,2.4f}),b(s,{2.4f,2.4f});
                const auto& ra=a.room();
                const auto& rb=b.room();
                require(near(ra.exit.center,rb.exit.center) && near(ra.exit.forward,rb.exit.forward),
                        "explicit seed was not deterministic");
                if(ra.exit.forward.x<-.5f)sawLeftTurn=true;
                if(ra.exit.forward.x>.5f)sawRightTurn=true;
                // Stage path must fit strictly inside the supplied playspace.
                for(const auto& p:a.stagePath(0))
                    require(std::abs(p.x)<1.201f && std::abs(p.z)<1.201f,
                            "room-0 stage path exceeded 2.4x2.4 playspace");
            }
            require(sawLeftTurn && sawRightTurn,
                    "room-scale generateBays failed to vary Chamber 0 turn direction across seeds");

            // Distinct playspaces produce layouts scaled to each playspace's dimensions.
            {
                DungeonLayout small(42u,{2.0f,1.5f}),wide(42u,{2.8f,2.2f});
                auto maxSpan=[](const std::vector<Vec3>& pts){
                    float mx=0.f,mz=0.f;
                    for(const auto& p:pts){mx=std::max(mx,std::abs(p.x));mz=std::max(mz,std::abs(p.z));}
                    return std::pair{mx,mz};
                };
                const auto [sx,sz]=maxSpan(small.stagePath(0));
                const auto [wx,wz]=maxSpan(wide.stagePath(0));
                require(sx<1.001f && sz<.751f && wx>sx+.15f && wz>sz+.15f && wx<1.401f && wz<1.101f,
                        "generated layout did not adapt to supplied playspace dimensions");
            }

            // Every outdoor room & annex across seeds 42, 137, 777, 999 and four
            // playspaces must have zero walkable floor pockets spilling past open
            // gate throats and complete non-gate WallEdge delimitation.
            int outdoorRoomsVerified=0;
            for(Playspace ps:{Playspace{2.0f,1.5f},Playspace{2.4f,2.4f},Playspace{2.8f,2.2f},Playspace{3.4f,2.8f}}){
                for(uint32_t seed:{42u,137u,777u,999u}){
                    DungeonLayout grid(seed,ps);
                    for(int rid=0;rid<DungeonLayout::addressLimit;++rid){
                        if(!grid.containsRoom(rid) || !grid.isOutdoors(rid))continue;
                        grid.enter(rid);
                        const auto& r=grid.room();
                        ++outdoorRoomsVerified;
                        auto checkThroat=[&](const Gate& g,bool isEntry){
                            if(g.destination<0)return;
                            const Vec3 out=isEntry?g.forward*-1.f:g.forward;
                            const Vec3 lat{-g.forward.z,0.f,g.forward.x};
                            const float safeLat=std::max(0.f,g.halfWidth-.06f);
                            for(float u:{-safeLat,0.f,safeLat}){
                                const Vec3 probe=g.center+lat*u+out*.10f;
                                require(!r.walkable(probe),
                                        ("rec16 outdoor floor pocket spilled past gate in room "+std::to_string(rid)).c_str());
                            }
                        };
                        checkThroat(r.entry,true);
                        checkThroat(r.exit,false);
                        if(r.branch)checkThroat(*r.branch,false);
                        if(r.crossroad)checkThroat(*r.crossroad,false);
                        require(!r.edges.empty(),"rec16 outdoor room has zero perimeter wall edges");
                    }
                }
            }
            require(outdoorRoomsVerified>=400,"rec16 outdoor delimitation check covered too few rooms");
        }
        // Special-room glyph classification & unseeded DungeonLayout entropy audit:
        {
            std::set<uint32_t> defaultSeeds;
            for(int k=0;k<8;++k){
                DungeonLayout fresh;
                require(fresh.seed()!=0 && fresh.seed()!=1u && fresh.seed()!=137u,
                        "default DungeonLayout fell back to static seed");
                defaultSeeds.insert(fresh.seed());
            }
            require(defaultSeeds.size()>=7,"default DungeonLayout failed to roll fresh entropy");

            for(uint32_t seed:{42u,137u,777u,999u}){
                DungeonLayout g(seed,{2.4f,2.4f});
                int smithyCount=0,sewingCount=0,reliquaryCount=0,nextFloorCount=0,diningNoneCount=0,ordinaryNoneCount=0;
                for(int d=0;d<8;++d){
                    require(g.specialRoomGlyph(DungeonLayout::reliquary(d))==SpecialRoomGlyph::Reliquary,
                            "reliquary missing Reliquary special glyph");
                    ++reliquaryCount;
                    const int exitRoom=DungeonLayout::roomId(d,9);
                    const int bossRoom=DungeonLayout::bossArenaRoom(d);
                    require(g.specialRoomGlyph(exitRoom)==SpecialRoomGlyph::NextFloor,
                            "floor vestibule missing NextFloor special glyph");
                    require(g.specialRoomGlyph(bossRoom)==SpecialRoomGlyph::NextFloor,
                            "boss arena missing NextFloor special glyph");
                    require(g.doorwayGlyph(exitRoom,bossRoom,true)==SpecialRoomGlyph::NextFloor,
                            "vestibule->boss arena doorway missing NextFloor glyph");
                    require(g.doorwayGlyph(bossRoom,exitRoom,false)==SpecialRoomGlyph::None,
                            "boss arena retreat doorway unexpectedly marked NextFloor");
                    ++nextFloorCount;
                    if(d<7){
                        const int nextStart=DungeonLayout::roomId(d+1,0);
                        require(g.doorwayGlyph(bossRoom,nextStart,true)==SpecialRoomGlyph::NextFloor,
                                "boss arena next-floor descent doorway missing NextFloor glyph");
                        require(g.doorwayGlyph(nextStart,bossRoom,false)==SpecialRoomGlyph::None,
                                "ascending doorway to previous floor unexpectedly marked NextFloor");
                    }else{
                        require(g.doorwayGlyph(bossRoom,-1,true)==SpecialRoomGlyph::NextFloor,
                                "final floor boss arena exit doorway missing NextFloor glyph");
                    }
                    require(g.specialRoomGlyph(DungeonLayout::roomId(d,0))==SpecialRoomGlyph::None,
                            "floor start room unexpectedly got a special glyph");
                    ++ordinaryNoneCount;
                    require(g.specialRoomGlyph(DungeonLayout::annex(d,0))==SpecialRoomGlyph::None,
                            "transept hub unexpectedly got a special glyph");
                    ++ordinaryNoneCount;
                    for(int s=2;s<DungeonLayout::annexesPerFloor;++s){
                        const int aid=DungeonLayout::annex(d,s);
                        const auto svc=DungeonLayout::serviceFor(seed,aid);
                        const auto glyph=g.specialRoomGlyph(aid);
                        g.enter(aid);
                        require(g.room().specialGlyph==glyph,"DungeonRoom::specialGlyph disagreed with layout");
                        if(svc==Service::Smithy){
                            require(glyph==SpecialRoomGlyph::Smithy,"Smithy room missing Smithy glyph");
                            ++smithyCount;
                        }else if(svc==Service::Sewing){
                            require(glyph==SpecialRoomGlyph::Sewing,"Sewing room missing Sewing glyph");
                            ++sewingCount;
                        }else{
                            require(glyph==SpecialRoomGlyph::None,"Dining/vacant annex must remain unmarked");
                            if(svc==Service::Dining)++diningNoneCount;
                            else ++ordinaryNoneCount;
                        }
                    }
                    const int gall=DungeonLayout::passage(2*d,1);
                    if(g.containsRoom(gall)){
                        require(g.specialRoomGlyph(gall)==SpecialRoomGlyph::None,"gallery room unexpectedly got a special glyph");
                        ++ordinaryNoneCount;
                    }
                }
                require(smithyCount>=2 && sewingCount>=2 && reliquaryCount==8 && nextFloorCount==8 &&
                        diningNoneCount>=2 && ordinaryNoneCount>=16,
                        "special-room glyph distribution missing one of the 4 special room types");
            }
        }
    }
    // Dramatic Dungeon Floor Verticality & Soft-Lock-Free Reachability Regression:
    // Across seeds {42, 137, 777, 999} and playspaces {2.0x1.5, 2.4x2.4, 5.0x5.0},
    // verify EVERY floor generates spiraling staircases (>= 2.0 m), sloped stone ramps
    // (>= 1.1 m), taller ladders (>= 2.4 m, two-sided clear), higher one-way drops
    // (>= 1.6 m, strictly non-climbable back up AND 100% soft-lock-free!), vertical
    // elevators (>= 2.2 m with smooth eased travel + opposite-landing recall), and
    // low masonry crawl-under archways.
    {
        using L=DungeonLayout;
        int floorsVerified=0;
        for(uint32_t seed:{42u,137u,777u,999u}){
            for(auto area:{Playspace{2.0f,1.5f},Playspace{2.4f,2.4f},Playspace{2.8f,2.6f},Playspace{5.0f,5.0f}}){
                L layout(seed,area,false);
                for(int d=0;d<8;++d){
                    std::vector<int> floorIds;
                    for(int s=0;s<16;++s)floorIds.push_back(L::roomId(d,s));
                    floorIds.push_back(L::bossArenaRoom(d));
                    for(int a=0;a<L::annexesPerFloor;++a)floorIds.push_back(L::annex(d,a));
                    for(int w:{2*d,2*d+1}){
                        for(int n=0;n<layout.wingCounts()[w];++n){
                            const int p=L::passage(w,n);
                            if(layout.containsRoom(p))floorIds.push_back(p);
                            const int par=L::parallelRoom(w,n);
                            if(layout.containsRoom(par))floorIds.push_back(par);
                        }
                        for(int g=0;g<2;++g)for(int pt=0;pt<4;++pt){
                            const int j=L::junctionRoom(w,g,pt);
                            if(layout.containsRoom(j))floorIds.push_back(j);
                        }
                    }
                    int spirals=0,ramps=0,tallLadders=0,oneWayDrops=0,elevators=0,crawlArches=0;
                    std::map<int,std::vector<int>> adj;
                    std::set<int> floorSet(floorIds.begin(),floorIds.end());
                    for(int id:floorIds){
                        layout.enter(id);
                        const auto& r=layout.room();
                        if(r.spiralStair){
                            require(r.spiralStair->rise()>=2.0f,"spiral staircase rise below 2.0 m");
                            require(!r.sectors.empty(),"spiral staircase missing convex sectors");
                            const float y0=r.height(r.entry.center.x,r.entry.center.z);
                            const float y1=r.height(r.exit.center.x,r.exit.center.z);
                            require(std::abs(y1-y0)>=2.0f,"spiral staircase endpoints did not climb >= 2.0 m");
                            ++spirals;
                        }
                        if(r.slopedRamp){
                            require(r.slopedRamp->rise()>=1.1f,"sloped stone ramp rise below 1.1 m");
                            const bool hasRampSurf=std::any_of(r.floors.begin(),r.floors.end(),
                                [](const WalkRect& f){return f.surface==Surface::Ramp;});
                            require(hasRampSurf,"sloped stone ramp missing Surface::Ramp floor cell");
                            ++ramps;
                        }
                        if(r.obstacle.kind==BodyMove::Ladder){
                            require(r.obstacle.rise>=2.4f,"tall ladder rise below 2.4 m");
                            require(r.obstacle.rungCount()>=11,"tall ladder missing scaled rung count");
                            require(r.ladderClearTwoSided(),"tall ladder failed two-sided latch clearance");
                            ++tallLadders;
                        }
                        if(r.obstacle.kind==BodyMove::Duck){
                            require(std::abs(r.obstacle.clearance-1.22f)<.02f,"crawl archway clearance drifted");
                            ++crawlArches;
                        }
                        if(r.dropLedge && r.oneWayDrop){
                            const auto& dl=*r.dropLedge;
                            require(dl.dropHeight()>=1.6f,"one-way drop height below 1.6 m");
                            require(dl.side(r.entry.center)<-.30f && dl.side(r.exit.center)>.30f,
                                    "one-way drop ledge did not separate entry (highY) from exit (lowY)");
                            require(std::abs(r.entry.center.y-dl.highY)<.05f && std::abs(r.exit.center.y-dl.lowY)<.05f,
                                    "one-way drop entry/exit elevations disagreed with DropLedge");
                            const Vec3 upper=r.closest(dl.center-dl.forward*.35f);
                            const Vec3 lower=r.closest(dl.center+dl.forward*.35f);
                            require(upper.y-lower.y>=1.6f,"one-way drop ledge elevation delta below 1.6 m");
                            // Stepping off upper -> lower succeeds cleanly.
                            const Vec3 dropped=r.walk(upper,lower);
                            require(dl.side(dropped)>.10f && dropped.y<dl.lowY+.15f,"could not step off one-way drop ledge");
                            // Trying to walk straight back up from lower -> upper is strictly blocked!
                            require(r.blocksClimbUp(lower,upper),"one-way drop failed blocksClimbUp check");
                            const Vec3 blocked=r.walk(lower,upper);
                            require(dl.side(blocked)>=.04f && blocked.y<dl.lowY+.15f,"walk() allowed climbing back up a one-way drop");
                            ++oneWayDrops;
                        }
                        if(r.carrier){
                            require(r.carrier->travelSpan()>=2.2f,"vertical elevator travel span below 2.2 m");
                            ++elevators;
                        }
                        // Build directed navigability graph (respecting one-way drops: from a one-way drop
                        // room's lower exit, entry cannot be reached back through the cliff!).
                        auto addEdge=[&](int to){
                            if(to>=0 && floorSet.count(to))adj[id].push_back(to);
                        };
                        if(!r.oneWayDrop)addEdge(r.entry.destination);
                        addEdge(r.exit.destination);
                        if(r.branch)addEdge(r.branch->destination);
                        if(r.crossroad)addEdge(r.crossroad->destination);
                    }
                    require(spirals>=1,"floor missing >= 2.0 m spiraling stone staircase");
                    require(ramps>=1,"floor missing >= 1.1 m sloped stone ramp");
                    require(tallLadders>=2,"floor missing >= 2.4 m taller ladders");
                    require(oneWayDrops>=1,"floor missing >= 1.6 m one-way drop");
                    require(elevators>=1,"floor missing >= 2.2 m vertical elevator");
                    require(crawlArches>=1,"floor missing masonry crawl-under archway");

                    // Directed BFS soft-lock check: every room reachable from floor start
                    // MUST be able to reach the floor exit (slot 9) AND return to floor start!
                    const int startId=L::roomId(d,0),exitId=L::roomId(d,9);
                    auto bfsFrom=[&](int src){
                        std::set<int> vis{src};
                        std::vector<int> q{src};
                        for(size_t qi=0;qi<q.size();++qi){
                            for(int nb:adj[q[qi]])if(vis.insert(nb).second)q.push_back(nb);
                        }
                        return vis;
                    };
                    const auto reachable=bfsFrom(startId);
                    require(reachable.count(exitId)>0,"floor exit unreachable from start under one-way drops");
                    for(int rid:reachable){
                        const auto fromR=bfsFrom(rid);
                        require(fromR.count(exitId)>0,"soft-lock detected: room cannot reach floor exit");
                        require(fromR.count(startId)>0,"soft-lock detected: room cannot loop back to floor start");
                    }
                    ++floorsVerified;
                }
                // Verify vertical elevator callCarrier() recall & full smooth eased ride.
                const int liftRoom=L::passage(1,2);
                layout.enter(liftRoom);
                require(layout.carrier()!=nullptr && layout.carrier()->travelSpan()>=2.4f,"floor 0 vertical elevator missing");
                layout.restoreCarrier(1.f,true,false); // Park empty elevator at upper landing.
                require(layout.callCarrier(false),"callCarrier(false) failed to recall idle elevator");
                require(layout.carrier()->moving && !layout.carrier()->targetUpper,"recalled elevator did not start descending");
                const auto p0=layout.stagePath(liftRoom).front();
                Vec3 head{p0.x,1.66f,p0.z};
                for(int f=0;f<450;++f)layout.step(head,1.f/90.f);
                require(!layout.carrier()->moving && layout.carrier()->progress<=1e-4f,"recalled elevator failed to arrive at lower landing");
            }
        }
        require(floorsVerified==128,"verticality regression audited unexpected floor count");
    }
    // Spacious Floor Boss Arena, Environmental Obstacles, Destructible Cover & Sealed Gate Regression:
    // Across seeds {42, 137, 777, 999} and playspaces {2.0x1.5, 2.4x2.4, 2.8x2.6, 4.0x4.0},
    // verify all 8 floors end in a spacious vaulted Boss Arena (ceiling >= 4.6 m),
    // with 4 carved indestructible columns (>= 0.95 m clear flanking aisles + continuous 360-deg loop),
    // 4-6 destructible cover slots (height 1.15..1.55 m, strictly clear of gates/columns/bossSpawnPoint),
    // and a Next-Floor Descent Gate that physically blocks crossing while sealed and opens cleanly on unlockBossGate().
    {
        using L=DungeonLayout;
        int arenasVerified=0;
        for(uint32_t seed:{42u,137u,777u,999u}){
            for(auto area:{Playspace{2.0f,1.5f},Playspace{2.4f,2.4f},Playspace{2.8f,2.6f},Playspace{4.0f,4.0f}}){
                L layout(seed,area,false);
                for(int d=0;d<8;++d){
                    const int vestibule=L::roomId(d,9);
                    const int arenaId=L::bossArenaRoom(d);
                    require(L::isBossArena(arenaId) && L::bossFloor(arenaId)==d && L::district(arenaId)==d,
                            "boss arena ID/floor classification mismatch");
                    require(layout.nextRoom(vestibule)==arenaId && layout.previousRoom(arenaId)==vestibule,
                            "floor vestibule did not link reciprocally to Boss Arena");
                    require(layout.nextRoom(arenaId)==-1,
                            "boss arena exit must open into City Return Portal (-1), not direct floor+1 warp");
                    require(layout.previousRoom(L::startingRoomForFloor(d))==-1,
                            "floor starting room must not link directly back into previous floor Boss Arena");
                    require(!L::residentRoom(arenaId),"boss arena unexpectedly flagged as generic residentRoom");
                    require(layout.bossGateSealed(d),"boss arena return gate did not start sealed");

                    layout.enter(arenaId);
                    const auto& room=layout.room();
                    require(room.bossArena && room.bossFloor==d && room.bossGateSealed,
                            "DungeonRoom missing bossArena/bossFloor/bossGateSealed metadata");
                    require(room.ceilingHeight>=4.6f && room.ceilingHeight<=5.8f,
                            "Boss Arena vaulted ceiling height outside grand 4.6-5.8 m range");
                    require(!room.floors.empty() && !room.edges.empty(),"Boss Arena missing walkable floor or walls");
                    float minX=1e9f,maxX=-1e9f,minZ=1e9f,maxZ=-1e9f;
                    for(const auto& f:room.floors){
                        minX=std::min(minX,f.minX);maxX=std::max(maxX,f.maxX);
                        minZ=std::min(minZ,f.minZ);maxZ=std::max(maxZ,f.maxZ);
                    }
                    require((maxX-minX)>=8.0f && (maxZ-minZ)>=8.0f,"Boss Arena footprint too cramped (< 8x8 m)");
                    // 1. Indestructible stone column obstacles & >= 0.95 m clear flanking aisles.
                    require(room.bossObstacles.size()==4,"Boss Arena missing 4 carved stone column obstacles");
                    for(const auto& col:room.bossObstacles){
                        require(!room.walkable(col.center),"stone column center unexpectedly walkable");
                        require(col.center.x-col.halfWidth-minX>=.95f && maxX-(col.center.x+col.halfWidth)>=.95f &&
                                col.center.z-col.halfDepth-minZ>=.95f && maxZ-(col.center.z+col.halfDepth)>=.95f,
                                "stone column pinched outer flanking aisle below 0.95 m");
                        require(std::hypot(col.center.x-room.entry.center.x,col.center.z-room.entry.center.z)>=room.entry.halfWidth+col.halfWidth+.90f,
                                "stone column crowded entry doorway");
                        require(std::hypot(col.center.x-room.exit.center.x,col.center.z-room.exit.center.z)>=room.exit.halfWidth+col.halfWidth+.90f,
                                "stone column crowded descent exit doorway");
                    }
                    // Verify continuous 360-degree flanking loop around the outer ambulatory ring.
                    const float ringPad=.60f;
                    const std::array<Vec3,4> ringPts{{
                        {minX+ringPad,0.f,minZ+ringPad},{maxX-ringPad,0.f,minZ+ringPad},
                        {maxX-ringPad,0.f,maxZ-ringPad},{minX+ringPad,0.f,maxZ-ringPad}
                    }};
                    for(int k=0;k<4;++k){
                        const Vec3 a=ringPts[k],b=ringPts[(k+1)%4];
                        require(room.walkable(a) && room.lineOfSight(a,b),
                                "Boss Arena continuous outer flanking loop obstructed");
                    }
                    // 2. Boss spawn point & 4-6 Destructible Cover Slots.
                    require(room.walkable(room.bossSpawnPoint),"bossSpawnPoint not on walkable floor");
                    require(std::hypot(room.bossSpawnPoint.x-room.entry.center.x,room.bossSpawnPoint.z-room.entry.center.z)>=2.0f,
                            "bossSpawnPoint too close to entry doorway");
                    require(room.bossCoverSlots.size()>=4 && room.bossCoverSlots.size()<=6,
                            "Boss Arena must expose 4-6 destructible cover slots");
                    for(const auto& slot:room.bossCoverSlots){
                        require(slot.height>=1.15f && slot.height<=1.55f,"BossCoverSlot height outside 1.15-1.55 m");
                        require(slot.halfWidth>=.45f && slot.halfDepth>=.20f,"BossCoverSlot footprint too small");
                        require(room.walkable(slot.position),"BossCoverSlot center not walkable");
                        const Vec3 cf{std::sin(slot.yaw),0.f,std::cos(slot.yaw)};
                        const Vec3 cr{cf.z,0.f,-cf.x};
                        for(float sx:{-1.f,1.f})for(float sz:{-1.f,1.f}){
                            const Vec3 corner=slot.position+cr*(sx*slot.halfWidth)+cf*(sz*slot.halfDepth);
                            require(room.walkable(corner),"BossCoverSlot corner outside walkable floor");
                        }
                        require(std::hypot(slot.position.x-room.entry.center.x,slot.position.z-room.entry.center.z)>=room.entry.halfWidth+1.0f,
                                "BossCoverSlot crowded entry doorway");
                        require(std::hypot(slot.position.x-room.exit.center.x,slot.position.z-room.exit.center.z)>=room.exit.halfWidth+1.0f,
                                "BossCoverSlot crowded descent doorway");
                        require(std::hypot(slot.position.x-room.bossSpawnPoint.x,slot.position.z-room.bossSpawnPoint.z)>=1.35f,
                                "BossCoverSlot overlapped bossSpawnPoint");
                    }
                    // 3. Sealed return portal blocks crossing; unlockBossGate() bumps revision & activates Return Portal to City!
                    auto path=layout.stagePath(arenaId);
                    auto startP=path.front();startP.y=1.66f;
                    layout.step(startP);
                    follow(layout,arenaId,false);
                    require(layout.index()==arenaId && !layout.returnToCityRequested() && !layout.complete(),
                            "sealed Boss Arena gate failed to block exit");
                    const uint64_t revBefore=layout.revision();
                    require(layout.unlockBossGate(d),"unlockBossGate returned false on sealed floor");
                    require(!layout.bossGateSealed(d) && !layout.room().bossGateSealed && layout.bossReturnPortalActive() && layout.revision()>revBefore,
                            "unlockBossGate did not clear bossGateSealed or activate Return Portal");
                    require(!layout.unlockBossGate(d),"unlockBossGate was not idempotent");
                    layout.enter(arenaId);
                    layout.step(startP);
                    follow(layout,arenaId,false);
                    require(layout.index()==arenaId,"unlocked Boss Arena Return Portal silently warped into another floor");
                    require(layout.returnToCityRequested(),"unlocked Boss Arena Return Portal failed to set returnToCityRequested()");
                    if(d==7)require(layout.complete(),"unlocked final Boss Arena Return Portal failed to mark final floor complete");
                    layout.clearReturnToCityRequest();
                    require(!layout.returnToCityRequested(),"clearReturnToCityRequest failed");
                    ++arenasVerified;
                }
                // Checkpoint mask round-trip check.
                require(layout.unlockedBossGateMask()==0xffu,"unlockedBossGateMask mismatch after unlocking all 8 floors");
                L fresh(seed,area,false);
                require(fresh.unlockedBossGateMask()==0u,"fresh layout did not start with all boss gates sealed");
                fresh.restoreUnlockedBossGateMask(0x55u);
                for(int d=0;d<8;++d)
                    require(fresh.bossGateSealed(d)==((d%2)!=0),"restoreUnlockedBossGateMask mismatch");
            }
        }
        require(arenasVerified==128,"Boss Arena layout regression audited unexpected arena count");
    }
    // 3-Stage Live Rearrangeable Boss Arena Audit across all 8 floors & playspaces (1.40x2.20..4.0x4.0 m):
    // Verify Stage 0 (Opening Nave), Stage 1 (Shifted Monolith / Escalation), and Stage 2 (Shattered Climax Pit)
    // produce genuinely distinct obstacle & cover layouts, preserve continuous 360-degree flanking loops,
    // keep safeArenaSpotNear() strictly walkable & outside raised pillars, and preserve sealed/unlocked Return Portal!
    {
        using L=DungeonLayout;
        int stageTriplesVerified=0;
        for(uint32_t seed:{42u,137u,777u}){
            for(auto area:{Playspace{1.40f,2.20f},Playspace{2.0f,1.5f},Playspace{2.4f,2.4f},Playspace{2.8f,2.6f},Playspace{4.0f,4.0f}}){
                L layout(seed,area,false);
                for(int d=0;d<8;++d){
                    const int arenaId=L::bossArenaRoom(d);
                    layout.enter(arenaId);
                    require(layout.bossArenaStage(d)==0 && layout.bossArenaStage()==0,"Boss Arena did not start in Stage 0");
                    require(std::abs(layout.bossArenaStageTransition(d)-1.f)<1e-4f,"Boss Arena initial transition not settled");

                    std::array<std::vector<BossObstaclePillar>,3> stageObs;
                    std::array<std::vector<BossCoverSlot>,3> stageCov;
                    std::array<float,3> meanRadius{};

                    auto auditStage=[&](int s){
                        const auto& room=layout.room();
                        require(room.bossArena && room.bossFloor==d && room.bossArenaStage==s,
                                "Boss Arena room stage metadata mismatch");
                        require(room.bossGateSealed,"Boss Arena sealed gate unexpectedly opened during stage shift");
                        float minX=1e9f,maxX=-1e9f,minZ=1e9f,maxZ=-1e9f;
                        for(const auto& f:room.floors){
                            minX=std::min(minX,f.minX);maxX=std::max(maxX,f.maxX);
                            minZ=std::min(minZ,f.minZ);maxZ=std::max(maxZ,f.maxZ);
                        }
                        const float cx=.5f*(minX+maxX),cz=.5f*(minZ+maxZ);
                        require(room.bossObstacles.size()==4,"Boss Arena stage missing 4 carved stone obstacles");
                        float sumR=0.f;
                        for(const auto& col:room.bossObstacles){
                            require(!room.walkable(col.center),"Stage stone obstacle center unexpectedly walkable");
                            require(col.center.x-col.halfWidth-minX>=.95f && maxX-(col.center.x+col.halfWidth)>=.95f &&
                                    col.center.z-col.halfDepth-minZ>=.95f && maxZ-(col.center.z+col.halfDepth)>=.95f,
                                    "Stage stone obstacle pinched outer flanking aisle below 0.95 m");
                            sumR+=std::hypot(col.center.x-cx,col.center.z-cz);
                            // safeArenaSpotNear must rescue any player trapped at/inside every raised pillar!
                            const Vec3 rescued=layout.safeArenaSpotNear(col.center);
                            require(room.walkable(rescued) && room.arenaSpotSafe(rescued,.40f),
                                    "safeArenaSpotNear failed to rescue player from raised pillar center");
                            const Vec3 rescuedOff=layout.safeArenaSpotNear(col.center+Vec3{col.halfWidth*.5f,0.f,0.f});
                            require(room.walkable(rescuedOff) && room.arenaSpotSafe(rescuedOff,.40f),
                                    "safeArenaSpotNear failed to rescue player from raised pillar flank");
                        }
                        meanRadius[size_t(s)]=sumR/float(room.bossObstacles.size());
                        // Continuous 360-degree outer flanking loop must stay open in all 3 stages!
                        const float ringPad=.60f;
                        const std::array<Vec3,4> ringPts{{
                            {minX+ringPad,0.f,minZ+ringPad},{maxX-ringPad,0.f,minZ+ringPad},
                            {maxX-ringPad,0.f,maxZ-ringPad},{minX+ringPad,0.f,maxZ-ringPad}
                        }};
                        for(int k=0;k<4;++k){
                            require(room.walkable(ringPts[k]) && room.lineOfSight(ringPts[k],ringPts[(k+1)%4]),
                                    "Boss Arena 360-degree outer flanking loop blocked after stage rearrangement");
                        }
                        // Already-safe position stays untouched; out-of-bounds wall spot maps to valid safe floor.
                        const Vec3 safeCorner=ringPts[0];
                        const Vec3 kept=layout.safeArenaSpotNear(safeCorner);
                        require(std::hypot(kept.x-safeCorner.x,kept.z-safeCorner.z)<1e-3f,
                                "safeArenaSpotNear unexpectedly moved an already-safe player position");
                        const Vec3 oob=layout.safeArenaSpotNear({minX-2.0f,0.f,minZ-2.0f});
                        require(room.walkable(oob) && room.arenaSpotSafe(oob,.40f),
                                "safeArenaSpotNear failed on out-of-bounds wall query");
                        // Stage-specific cover slot counts: Stage 0 = 6 (4..6), Stage 1 = 5 (4..5), Stage 2 = 4.
                        const size_t minCov=4u;
                        const size_t maxCov=(s==0)?6u:(s==1)?5u:4u;
                        require(room.bossCoverSlots.size()>=minCov && room.bossCoverSlots.size()<=maxCov,
                                "Boss Arena stage cover slot count out of range");
                        for(const auto& slot:room.bossCoverSlots){
                            require(room.walkable(slot.position),"Stage BossCoverSlot center not walkable");
                            const Vec3 cf{std::sin(slot.yaw),0.f,std::cos(slot.yaw)};
                            const Vec3 cr{cf.z,0.f,-cf.x};
                            for(float sx:{-1.f,1.f})for(float sz:{-1.f,1.f}){
                                const Vec3 corner=slot.position+cr*(sx*slot.halfWidth)+cf*(sz*slot.halfDepth);
                                require(room.walkable(corner),"Stage BossCoverSlot corner outside walkable floor");
                            }
                        }
                        require(room.walkable(room.bossSpawnPoint),"Boss spawn point became unwalkable after stage shift");
                        stageObs[size_t(s)]=room.bossObstacles;
                        stageCov[size_t(s)]=room.bossCoverSlots;
                    };

                    auditStage(0);
                    const uint64_t rev0=layout.revision();
                    require(layout.setBossArenaStage(d,1,0.f),"setBossArenaStage(d, 1, 0) returned false");
                    require(layout.revision()>rev0 && layout.bossArenaStage(d)==1 &&
                            std::abs(layout.bossArenaStageTransition(d))<1e-4f &&
                            !layout.room().bossPrevObstacles.empty(),
                            "Stage 0->1 transition metadata/revision invalid");
                    require(layout.setBossArenaTransition(.45f),"setBossArenaTransition(0.45) returned false");
                    require(layout.setBossArenaTransition(1.f),"setBossArenaTransition(1.0) returned false");
                    auditStage(1);

                    const uint64_t rev1=layout.revision();
                    require(layout.setBossArenaStage(d,2,0.f),"setBossArenaStage(d, 2, 0) returned false");
                    require(layout.revision()>rev1 && layout.bossArenaStage(d)==2 &&
                            !layout.room().bossPrevObstacles.empty() &&
                            !layout.room().bossRubblePlinths.empty(),
                            "Stage 1->2 transition metadata/rubble invalid");
                    require(layout.setBossArenaTransition(.50f),"setBossArenaTransition(0.50) returned false");
                    require(layout.setBossArenaTransition(1.f),"setBossArenaTransition(1.0) returned false");
                    auditStage(2);

                    // Verify genuinely distinct obstacle & cover geometry across Stage 0 vs 1 vs 2!
                    auto minPairDist=[](const std::vector<BossObstaclePillar>& a,const std::vector<BossObstaclePillar>& b){
                        float maxShift=0.f;
                        for(const auto& pa:a){
                            float nearest=1e9f;
                            for(const auto& pb:b)nearest=std::min(nearest,std::hypot(pa.center.x-pb.center.x,pa.center.z-pb.center.z));
                            maxShift=std::max(maxShift,nearest);
                        }
                        return maxShift;
                    };
                    auto coverShift=[](const std::vector<BossCoverSlot>& a,const std::vector<BossCoverSlot>& b){
                        float maxShift=0.f;
                        for(const auto& ca:a){
                            float nearest=1e9f;
                            for(const auto& cb:b)nearest=std::min(nearest,std::hypot(ca.position.x-cb.position.x,ca.position.z-cb.position.z));
                            maxShift=std::max(maxShift,nearest);
                        }
                        return maxShift;
                    };
                    require(minPairDist(stageObs[0],stageObs[1])>=.65f,"Stage 1 obstacles did not meaningfully shift from Stage 0");
                    require(minPairDist(stageObs[1],stageObs[2])>=.65f,"Stage 2 obstacles did not meaningfully shift from Stage 1");
                    require(minPairDist(stageObs[0],stageObs[2])>=.45f,"Stage 2 perimeter plinths did not open wider pit than Stage 0");
                    require(meanRadius[2]>meanRadius[0]+.35f,"Stage 2 climax pit did not widen central arena beyond Stage 0");
                    require(coverShift(stageCov[0],stageCov[1])>=.45f,"Stage 1 cover did not rearrange from Stage 0");
                    require(coverShift(stageCov[1],stageCov[2])>=.45f,"Stage 2 cover did not rearrange from Stage 1");
                    // Unlocking Boss Return Portal in Stage 2 must survive stage inspection cleanly!
                    require(layout.unlockBossGate(d) && layout.bossReturnPortalActive(),
                            "unlockBossGate failed in Stage 2 Boss Arena");
                    require(layout.setBossArenaStage(d,0,1.f) && !layout.bossGateSealed(d) && layout.bossReturnPortalActive(),
                            "Boss Return Portal unexpectedly re-sealed on stage change");
                    ++stageTriplesVerified;
                }
            }
        }
        require(stageTriplesVerified==120,"3-stage Boss Arena rearrangement regression covered unexpected count");
    }
    // Gravity-Well Edge Leeway & Temporal Hysteresis Regression (quest_rec18):
    // Standing, leaning, or stepping back-and-forth across a gravity-well edge
    // within spatial dead-band (0.32 m) or temporal cooldown (0.75 s) MUST trigger
    // at most 1 flip (0 rapid oscillation!).
    {
        int gravityEdgesChecked=0;
        for(Playspace area:std::array<Playspace,3>{{{1.40f,2.20f},{2.40f,2.40f},{3.20f,2.60f}}}){
            for(uint32_t seed:{42u,137u}){
                DungeonLayout g(seed,area);
                const int preId=DungeonLayout::passage(0,5);
                const int escherId=DungeonLayout::passage(0,6);
                if(!g.containsRoom(preId) || !g.containsRoom(escherId))continue;
                require(DungeonLayout::gravityGate(preId,escherId) &&
                        DungeonLayout::gravityTransition(preId,escherId),
                        "expected gravityTransition between passage(0,5) and passage(0,6)");
                g.enter(preId);
                const auto prePath=g.stagePath(preId);
                const auto eschPath=g.stagePath(escherId);
                require(prePath.size()>=2 && eschPath.size()>=2,"gravity edge paths too short");
                const Vec3 edge=prePath.back();
                const Vec3 fwdStage=iron::unit(prePath.back()-prePath[prePath.size()-2]);
                // 1. Approach, negotiate any ladder/sill, and cross preId -> escherId (exact 1 flip).
                const Vec3 startP=prePath.front()+Vec3{0.f,1.66f,0.f};
                g.step(startP,1.f/90.f);
                follow(g,preId,false);
                int flips=(g.index()==escherId)?1:0;
                int lastRoom=g.index();
                auto walkStep=[&](Vec3 stagePos,float dt){
                    stagePos.y=1.66f;
                    g.step(stagePos,dt);
                    if(g.index()!=lastRoom){++flips;lastRoom=g.index();}
                };
                require(g.index()==escherId && flips==1,
                        "gravity edge initial forward crossing failed");
                require(g.gravityShiftCooldownRemaining()>=0.65f &&
                        g.gravityShiftLockTarget()==preId,
                        "gravity shift did not arm >= 0.65 s cooldown & lock target");

                // 2. Rapidly oscillate back-and-forth across the gravity boundary during cooldown
                //    (5 full reversals inside 0.50 s) -> MUST trigger ZERO additional flips!
                const Vec3 inStage=iron::unit(eschPath[1]-eschPath.front());
                for(int cycle=0;cycle<5;++cycle){
                    for(float off:{-.18f,-.26f,-.10f,.06f,.16f,.04f}){
                        walkStep(edge+inStage*off,1.f/90.f);
                    }
                }
                require(flips==1 && g.index()==escherId,
                        "gravity well edge oscillated during temporal cooldown hysteresis");

                // 3. Wait out the full cooldown (>= 0.85 s) while micro-stepping +/- 0.20 m
                //    around the gravity boundary (staying strictly inside the 0.32 m spatial dead-band)
                //    -> STILL ZERO opposite flips!
                for(int f=0;f<80;++f){
                    const float sway=.14f*std::sin(float(f)*.35f);
                    walkStep(edge+inStage*sway,1.f/90.f);
                }
                require(g.gravityShiftCooldownRemaining()<=1e-4f,
                        "gravity shift cooldown failed to decay after 0.88 s");
                require(flips==1 && g.index()==escherId,
                        "gravity well edge oscillated within 0.32 m spatial dead-band after cooldown");

                // 4. Deliberately commit >= 0.45 m along escherId's route, then walk deliberately back
                //    along the entry path -> intentional return succeeds cleanly and re-locks!
                std::vector<Vec3> commitPath{eschPath.front()};
                float accum=0.f;
                for(size_t si=1;si<eschPath.size() && accum<.55f;++si){
                    const float seg=iron::length(eschPath[si]-eschPath[si-1]);
                    if(accum+seg>=.55f && seg>1e-4f){
                        commitPath.push_back(eschPath[si-1]+(eschPath[si]-eschPath[si-1])*((.55f-accum)/seg));
                        accum=.55f;
                    }else{
                        commitPath.push_back(eschPath[si]);
                        accum+=seg;
                    }
                }
                for(size_t si=1;si<commitPath.size();++si){
                    const int steps=std::max(1,int(std::ceil(iron::length(commitPath[si]-commitPath[si-1])/.03f)));
                    for(int i=1;i<=steps;++i){
                        walkStep(commitPath[si-1]+(commitPath[si]-commitPath[si-1])*(float(i)/float(steps)),1.f/90.f);
                    }
                }
                require(g.index()==escherId && flips==1,"committing inside escherId unexpectedly flipped");
                for(size_t si=commitPath.size();si-->1 && g.index()==escherId;){
                    const int steps=std::max(1,int(std::ceil(iron::length(commitPath[si]-commitPath[si-1])/.03f)));
                    for(int i=1;i<=steps && g.index()==escherId;++i){
                        walkStep(commitPath[si]+(commitPath[si-1]-commitPath[si])*(float(i)/float(steps)),1.f/90.f);
                    }
                }
                if(g.index()==escherId){
                    // Step slightly past entry threshold along -inStage in case exact endpoint sits on seam.
                    for(int i=1;i<=12 && g.index()==escherId;++i){
                        walkStep(edge-inStage*(.015f*float(i)),1.f/90.f);
                    }
                }
                require(g.index()==preId && flips==2 && g.gravityShiftLockTarget()==escherId &&
                        g.gravityShiftCooldownRemaining()>=0.65f,
                        (std::string("deliberate post-leeway return across gravity gate failed to transition & re-lock (area=")
                        +std::to_string(area.width)+"x"+std::to_string(area.depth)
                        +" seed="+std::to_string(seed)
                        +" idx="+std::to_string(g.index())
                        +" pre="+std::to_string(preId)
                        +" esch="+std::to_string(escherId)
                        +" flips="+std::to_string(flips)
                        +" lock="+std::to_string(g.gravityShiftLockTarget())
                        +" cd="+std::to_string(g.gravityShiftCooldownRemaining())+")").c_str());
                ++gravityEdgesChecked;
            }
        }
        require(gravityEdgesChecked==6,"gravity well hysteresis regression checked unexpected count");
    }
    std::cout<<"150 m floor minima, continuous rotunda laps, reciprocal forks, 3-stage boss arenas, gravity hysteresis and physical playspace checks passed\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
