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
    if(n==8){
        const auto* cage=layout.carrier();
        require(cage!=nullptr,"pump room lacks carrier geometry");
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
        require(deckSegment && best<.001f,"route misses pump deck centre");
    }
    for(size_t i=1;i<path.size();++i){
        if(i==deckSegment){
            sample(layout,path[i-1],deckPoint);
            auto onDeck=deckPoint;onDeck.y=1.66f;
            for(int frame=0;frame<310;++frame)layout.step(onDeck,1.f/90);
            const auto* c=layout.carrier();
            require(c && !c->moving && c->aboard && (reverse?c->progress==0:c->progress==1),"pump cage failed to dock");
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
                require(circuits[side]>=74.999,"corner-cutting bound below 75 physical metres in cloister wing");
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
        if(report){
            double main=0;
            for(int id=L::roomId(district,0);id>=0 && L::district(id)==district;id=layout.nextRoom(id)){
                const auto& path=layout.stagePath(id);
                for(size_t i=1;i<path.size();++i)main+=iron::length(path[i]-path[i-1]);
            }
            std::cout<<area.width<<"x"<<area.depth<<","<<expanded<<","<<seed<<","<<district+1<<","
                     <<best.at(L::roomId(district,9))<<","<<main<<"\n";
        }
        require(best.at(L::roomId(district,9))>=149.999,"floor shortcut under 150 physical metres");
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

}
int main(int argc,char** argv) try {
    if(argc==2 && std::string_view(argv[1])=="--distances"){
        std::cout<<"physical_m,expanded,seed,floor,shortest_lower_bound_m,main_centerline_m\n";
        for(auto area:{Playspace{1,2},Playspace{2,1.5f},Playspace{2.4f,2.4f},Playspace{5,5}})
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
    timedHazardState();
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
    std::cout<<"150 m floor minima, continuous rotunda laps, reciprocal forks and physical playspace checks passed\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
