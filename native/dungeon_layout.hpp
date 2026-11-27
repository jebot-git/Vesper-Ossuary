// The headset walks a bounded physical circuit. A doorway loads a new Euclidean
// chart onto the next portion of that circuit, preserving metre-scale tracking.
#pragma once
#include "xr_hands.hpp"
#include "dungeon_traversal.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <vector>

namespace vesper::dungeon {
using iron::Vec3;
constexpr float seamTolerance=.00005f;
struct Playspace {
    float width=2.4f,depth=2.4f;
    bool valid() const {
        return std::isfinite(width)&&std::isfinite(depth)&&width>=.60f&&depth>=.60f&&width<=64.f&&depth<=64.f;
    }
};
enum class Surface { Stone, Stairs, Bridge, Carrier };
struct Carrier {
    Vec3 center{},incoming{},outgoing{};
    float halfWidth=0,lowY=0,highY=2.4f,deckY=0,progress=0;
    bool moving=false,aboard=false,targetUpper=false;
    bool contains(Vec3 p,float margin=0) const {
        return std::abs(p.x-center.x)<=halfWidth+margin+seamTolerance && std::abs(p.z-center.z)<=halfWidth+margin+seamTolerance;
    }
    bool upperLanding(Vec3 p) const {return iron::dot(p-center,outgoing)>halfWidth-seamTolerance;}
    Vec3 clampToDeck(Vec3 p) const {
        return {std::clamp(p.x,center.x-halfWidth,center.x+halfWidth),deckY,
                std::clamp(p.z,center.z-halfWidth,center.z+halfWidth)};
    }
};
// The tracked chord between the two branch doors drives the crossing.
struct MovingPlatform {
    bool sideways=false;
    Vec3 start{},end{},center{};
    float halfWidth=0,halfLength=0,progress=0,riderFraction=0;
    bool waitingForRider=false;
};
struct WalkRect {
    float minX=0,maxX=0,minZ=0,maxZ=0;
    float base=0,slopeX=0,slopeZ=0;
    Surface surface=Surface::Stone;
    float height(float x,float z) const {return base+slopeX*x+slopeZ*z;}
    bool contains(Vec3 p) const {
        return p.x>=minX-seamTolerance&&p.x<=maxX+seamTolerance&&
               p.z>=minZ-seamTolerance&&p.z<=maxZ+seamTolerance;
    }
};
struct WallEdge {
    Vec3 a,b; // Inward horizontal normal is unit({-(b.z-a.z),0,b.x-a.x}).
    Surface surface;
};
struct Gate {Vec3 center,forward;float halfWidth;int destination=-1;};
// Counterclockwise convex sectors form the floor of a swept gallery. The
// renderer, wall collision and sightlines all use the same unbroken strip.
struct FloorSector {
    std::array<Vec3,4> corners;
    bool clip(Vec3 a,Vec3 b,float& lo,float& hi)const{
        for(int i=0;i<4;++i){
            auto start=corners[i],edge=corners[(i+1)%4]-start;
            auto side=[&](Vec3 p){return edge.x*(p.z-start.z)-edge.z*(p.x-start.x);};
            float first=side(a),change=side(b)-first;
            const float tol=seamTolerance*iron::length(edge);
            if(std::abs(change)<1.e-9f){if(first < -tol)return false;continue;}
            const float t=(-tol-first)/change;
            if(change>0)lo=std::max(lo,t);else hi=std::min(hi,t);
            if(lo>hi)return false;
        }
        return true;
    }
    bool contains(Vec3 p)const{float lo=0,hi=1;return clip(p,p,lo,hi);}
};
struct DungeonRoom {
    int index=0,level=0,part=0;
    float halfWidth=0;
    // Physical travel through a folded corner, +1 right and -1 left.
    int entryTurn=0,exitTurn=0;
    bool roundGallery=false,roundEntry=false,roundExit=false;
    std::vector<Vec3> path;
    BodyObstacle obstacle{};
    Gate entry{},exit{};
    std::optional<Gate> branch;
    std::vector<Vec3> branchPath,patrolPosts;
    std::optional<Carrier> carrier;
    std::optional<MovingPlatform> platform;
    std::vector<WalkRect> floors;
    std::vector<FloorSector> sectors;
    std::vector<WallEdge> edges;

    bool walkable(Vec3 p) const {
        for(const auto& sector:sectors)if(sector.contains(p))return true;
        return std::any_of(floors.begin(),floors.end(),[&](const WalkRect& r){return r.contains(p);});
    }
    Vec3 closest(Vec3 p) const {
        Vec3 best=p;float distance=std::numeric_limits<float>::infinity();
        for(const auto& sector:sectors){
            if(sector.contains(p))return {p.x,0,p.z};
            for(int i=0;i<4;++i){
                auto a=sector.corners[i],edge=sector.corners[(i+1)%4]-a;
                auto q=a+edge*std::clamp(iron::dot(p-a,edge)/iron::dot(edge,edge),0.f,1.f);
                const float gap=(q.x-p.x)*(q.x-p.x)+(q.z-p.z)*(q.z-p.z);
                if(gap<distance){best=q;distance=gap;}
            }
        }
        for(const auto& r:floors){
            float x=std::clamp(p.x,r.minX,r.maxX),z=std::clamp(p.z,r.minZ,r.maxZ);
            float d=(x-p.x)*(x-p.x)+(z-p.z)*(z-p.z);
            if(d<distance){distance=d;best={x,r.height(x,z),z};}
        }
        return best;
    }
    float height(float x,float z) const {
        if(!sectors.empty())return 0;
        if(carrier && carrier->contains({x,0,z}))return carrier->deckY;
        for(const auto& r:floors) if(r.contains({x,0,z}))return r.height(x,z);
        return closest({x,0,z}).y;
    }
    // Liang-Barsky clipping against the floor cells. The union must cover the
    // entire sightline; endpoints on separate arms of a U cannot see through stone.
    float traversableFraction(Vec3 a,Vec3 b) const {
        for(const auto& r:floors)if(r.contains(a)&&r.contains(b))return 1.f;
        std::vector<std::pair<float,float>> spans;
        for(const auto& sector:sectors){
            float lo=0,hi=1;
            if(sector.clip(a,b,lo,hi))spans.emplace_back(lo,hi);
        }
        const Vec3 d=b-a;
        for(const auto& r:floors){
            float lo=0,hi=1;
            auto clip=[&](float origin,float delta,float min,float max){
                if(std::abs(delta)<1e-8f)return origin>=min-seamTolerance&&origin<=max+seamTolerance;
                float p=(min-seamTolerance-origin)/delta,q=(max+seamTolerance-origin)/delta;
                if(p>q)std::swap(p,q);
                lo=std::max(lo,p);hi=std::min(hi,q);
                return lo<=hi;
            };
            if(clip(a.x,d.x,r.minX,r.maxX)&&clip(a.z,d.z,r.minZ,r.maxZ))spans.emplace_back(lo,hi);
        }
        std::sort(spans.begin(),spans.end());
        float reach=0;
        for(auto [lo,hi]:spans){if(lo>reach+.000001f)break;reach=std::max(reach,hi);}
        return reach;
    }
    bool lineOfSight(Vec3 a,Vec3 b) const {return traversableFraction(a,b)>=.999999f;}
    Vec3 walk(Vec3 from,Vec3 to) const {
        float t=traversableFraction(from,to);
        if(t>=1)return closest(to);
        Vec3 hit=closest(from+(to-from)*t);
        auto slide=[&](Vec3 end){return hit+(end-hit)*traversableFraction(hit,end);};
        Vec3 alongX=slide({to.x,hit.y,hit.z}),alongZ=slide({hit.x,hit.y,to.z});
        return closest(iron::length(alongX-hit)>iron::length(alongZ-hit)?alongX:alongZ);
    }
};

class DungeonLayout {
public:
    // Keep the original arrival, resident and landmark identifiers in the first
    // 24 slots so that saved loose equipment and denizen wounds stay associated.
    static constexpr int roomsPerDistrict=16,landmarkCount=8*roomsPerDistrict,finalRoom=23;
    static constexpr int maxPasses=128,roomIdLimit=landmarkCount+16*maxPasses;
    using WingCounts=std::array<int,16>;
    static constexpr int district(int id){return id>=landmarkCount?((id-landmarkCount)%16)/2:id<24?id/3:(id-24)/13;}
    static constexpr int passage(int wing,int ordinal){return landmarkCount+16*ordinal+wing;}
    static constexpr int ordinal(int id){return (id-landmarkCount)/16;}
    static constexpr int roomId(int level,int slot){
        if(slot==0 || slot==5 || slot==9)return level*3+(slot==0?0:slot==5?1:2);
        return 24+level*13+slot-(slot>9?3:slot>5?2:1);
    }
    static constexpr int slot(int id){
        if(id>=landmarkCount)return 16+ordinal(id);
        if(id<24)return id%3==0?0:id%3==1?5:9;
        const int offset=(id-24)%13;
        return offset<4?offset+1:offset<7?offset+2:offset+3;
    }
    static constexpr int part(int id){
        const int n=slot(id);
        return n==5?1:n==9?2:0;
    }
    static constexpr bool platformRoom(int id){
        return slot(id)==2 || slot(id)==10 || slot(id)==13;
    }
    static constexpr bool residentRoom(int id){
        if(id>=landmarkCount)return ordinal(id)%3==1;
        const int n=slot(id);
        return n==5 || n==11 || n==14;
    }
    // The side loops rejoin the same main route and inherit its station numbers.
    std::pair<int,int> floorStation(int id)const{
        const int d=district(id), first=counts[2*d], last=counts[2*d+1];
        const int total=10+first+last;
        if(id>=landmarkCount){
            const bool outbound=(id-landmarkCount)%2;
            return {(outbound?first+10:2)+ordinal(id),total};
        }
        const int n=slot(id);
        if(n==0)return {1,total};
        if(n==9)return {total,total};
        constexpr int equivalent[]{1,2,3,6,7,8};
        return {first+1+(n>=10?equivalent[n-10]:n),total};
    }
    int nextRoom(int id)const{
        if(id>=landmarkCount){
            const int wing=(id-landmarkCount)%16;
            return ordinal(id)+1<counts[wing]?id+16:roomId(district(id),wing%2?9:1);
        }
        const int n=slot(id),d=district(id);
        if(n==0 || n==8)return passage(2*d+(n==8),0);
        if(n==9)return d==7?-1:roomId(d+1,0);
        if(n==12 || n==15)return roomId(d,n==12?3:8);
        return roomId(d,n+1);
    }
    int previousRoom(int id)const{
        if(id>=landmarkCount)return ordinal(id)?id-16:roomId(district(id),(id-landmarkCount)%2?8:0);
        const int n=slot(id),d=district(id);
        if(n==1 || n==9){const int wing=2*d+(n==9);return passage(wing,counts[wing]-1);}
        if(n==0)return d?roomId(d-1,9):-1;
        if(n==10 || n==13)return roomId(d,n==10?1:6);
        return roomId(d,n-1);
    }
    static constexpr int branchRoom(int id){
        const int n=slot(id),d=district(id);
        switch(n){case 1:return roomId(d,10);case 3:return roomId(d,12);
            case 6:return roomId(d,13);case 8:return roomId(d,15);default:return -1;}
    }
    explicit DungeonLayout(uint32_t seed=1,Playspace bounds={},bool expand=false):key(seed),expanded(expand){setBounds(bounds);}
    void setBounds(Playspace bounds){
        if(!bounds.valid())throw std::invalid_argument("Dungeon playspace axes must be between 0.60 and 64 metres");
        auto car=active.carrier;
        const auto deck=active.platform;
        const auto priorKind=active.obstacle.kind;
        const bool farSide=body.farSide;
        const float lift=body.lift;
        area=bounds;
        const float extra=expanded?.5f:0.f;
        visual={bounds.width+extra,bounds.depth+extra};
        gainX=visual.width/bounds.width;gainZ=visual.depth/bounds.depth;
        generate();
        // The ladder has a lower and an upper landing. Give obstacle routes a
        // monotone final approach so their entrance cannot open above the sill.
        for(int d=0;d<8;++d)for(int n:{12,15}){
            auto& path=routes[roomId(d,n)];
            const auto a=path.front(),b=path.back();
            const auto elbow=std::abs(a.x-b.x)>std::abs(a.z-b.z)?Vec3{a.x,0,b.z}:Vec3{b.x,0,a.z};
            path={a};
            if(iron::length(elbow-a)>.001f && iron::length(b-elbow)>.001f)path.push_back(elbow);
            else path.push_back((a+b)*.5f);
            path.push_back(b);
        }
        generateWings();
        for(int d=0;d<8;++d)for(int slot:{2,10,13}){
            auto& route=routes[roomId(d,slot)];
            const auto a=route.front(),b=route.back(),chord=b-a;
            route={a,a+chord*.20f,a+chord*.5f,a+chord*.80f,b};
        }
        load(current);
        if(deck)restorePlatform(deck->riderFraction);
        if(car)restoreCarrier(car->progress,car->targetUpper,car->aboard);
        if(priorKind!=BodyMove::Walk && priorKind==active.obstacle.kind)
            body.restore(active.obstacle,farSide,std::min(lift,active.obstacle.rise));
    }
    const WingCounts& wingCounts() const{return counts;}
    void restoreWings(const WingCounts& saved){
        for(int n:saved)if(n<2 || n>maxPasses || n%2)throw std::invalid_argument("Invalid floor passage count");
        for(size_t i=0;i<counts.size();++i)counts[i]=std::max(counts[i],saved[i]);
        generateWings();load(current);
    }
    bool containsRoom(int id)const{return id>=0 && id<int(routes.size()) && !routes[id].empty();}
    void enter(int roomIndex,bool completed=false){
        if(!containsRoom(roomIndex))throw std::out_of_range("Unknown dungeon chamber");
        if(completed&&roomIndex!=finalRoom)throw std::invalid_argument("Only the final chamber can hold a completed descent");
        finished=completed;load(roomIndex);
    }
    const BodyTraversal& traversal()const{return body;}
    void restoreTraversal(bool far,float lift){
        if(active.obstacle.kind==BodyMove::Walk)throw std::invalid_argument("No traversal obstacle in saved room");
        body.restore(active.obstacle,far,lift);
    }
    void restorePlatform(float fraction){
        if(!active.platform || !std::isfinite(fraction) || fraction<0 || fraction>1)
            throw std::invalid_argument("Invalid moving platform checkpoint");
        const auto& path=routes[current];
        feet=chart(path.front()+(path.back()-path.front())*fraction);
        placePlatform(fraction);
        active.platform->waitingForRider=true;
        previous.reset();canAdvance=canRetreat=false;
    }
    void interrupt(){
        if(previous && active.platform)active.platform->waitingForRider=true;
        body.interrupt();previous.reset();canAdvance=false;canRetreat=false;canBranch=false;
    }
    const DungeonRoom& room() const{return active;}
    const std::vector<Vec3>& stagePath(int roomIndex) const{return routes.at(roomIndex);}
    int sideDoor(int id)const{
        const int n=slot(id),d=district(id);
        if((n==11 || n==14) && (mix(key+unsigned(d)*197u)&1))return roomId(d,n==11?14:11);
        return branchRoom(id);
    }
    const std::vector<Vec3>& stageBranchPath(int roomIndex) const{return spurs.at(roomIndex);}
    int index() const{return current;}
    bool complete() const{return finished;}
    uint64_t revision() const{return version;}
    const Carrier* carrier() const{return active.carrier?&*active.carrier:nullptr;}
    void restoreCarrier(float progress,bool targetUpper,bool aboard) {
        if(!active.carrier||!std::isfinite(progress)||progress<0||progress>1)
            throw std::invalid_argument("Invalid pump cage checkpoint");
        auto& c=*active.carrier;
        c.progress=progress;c.targetUpper=targetUpper;c.aboard=aboard;
        c.moving=targetUpper?progress<1.f:progress>0.f;
        c.deckY=c.lowY+(c.highY-c.lowY)*progress;
        cabinArmed=!aboard;dockDelay=0;restoredCar=true;
        updateDeck(c);
    }
    Vec3 platformReturnStep(Vec3 stage)const{
        if(!active.platform || !active.platform->waitingForRider)return {};
        return spin((routes[current].back()-origin)*(active.platform->riderFraction-chordFraction(bound(stage))));
    }
    // Invert the walking translation for physical gallery distance measurements.
    Vec3 galleryStageDelta(Vec3 chartDelta)const{
        const auto v=iron::rotate(iron::angles(-yaw()),chartDelta);
        return {v.x/(gainX*routeGainX),v.y,v.z/(gainZ*routeGainZ)};
    }
    bool expandedFootprint() const{return expanded;}
    float yaw() const{return movingBay()?platformYaw:turn*iron::pi*.5f;}
    Vec3 translation() const{return offset;}
    Vec3 world(Vec3 stage) const{return offset+spin(stage);}
    hands::Pose world(hands::Pose stage) const{
        return {world(stage.p),iron::compose(iron::angles(yaw()),stage.q)};
    }

    bool step(Vec3 stageHead,float dt=0,bool allowCrossing=true,const std::array<hands::Input,2>& trackedHands={}){
        if(!std::isfinite(stageHead.x)||!std::isfinite(stageHead.y)||!std::isfinite(stageHead.z)){
            interrupt();return false;
        }
        dt=std::isfinite(dt)&&dt>=0&&dt<=.25f?dt:0;
        Vec3 stage=bound(stageHead);
        Vec3 next=chart(stage);
        // Tracking loss and reference-space jumps re-establish the pose without
        // interpreting the discontinuity as passage through a portal.
        if(previous && iron::length(stageHead-*previous)>.65f)interrupt();
        if(auto& deck=active.platform;deck && (!allowCrossing || deck->waitingForRider)){
            // A tracking rebase or a paused headset must not drive the ferry.
            // Rejoin the saved physical station before accepting displacement.
            const float physicalLength=iron::length(routes[current].back()-origin);
            const bool joined=std::abs(chordFraction(stage)-deck->riderFraction)*physicalLength<.045f;
            deck->waitingForRider=!allowCrossing || !joined;
            previous.reset();canAdvance=canRetreat=false;
            if(deck->waitingForRider){
                const auto rotated=spin(stageHead);
                offset={feet.x-rotated.x,feet.y,feet.z-rotated.z};
                return false;
            }
        }
        bool changed=false;
        Vec3 oldFeet=feet;
        const bool acquiring=!previous;
        auto obstacleTarget=[&](Vec3 desired){
            if(active.obstacle.kind==BodyMove::Walk)return desired;
            auto inputs=trackedHands;
            for(auto& hand:inputs){
                if(hand.grip)hand.grip=world(*hand.grip);
                for(auto& joint:hand.optical)if(joint.positionValid)joint.pose.p=world(joint.pose.p);
            }
            return body.step(active.obstacle,feet,desired,stageHead.y,allowCrossing?dt:0.f,inputs);
        };
        if(!previous) {
            if(active.obstacle.kind==BodyMove::Walk && !active.walkable(next) && !(active.carrier && active.carrier->aboard)) {
                build(next);++version;
            }
            feet=active.closest(obstacleTarget(next));
        } else {
            next=obstacleTarget(next);
            auto old=chart(bound(*previous));
            // Test the actual head sweep against the jamb. Clipping points
            // outside the floor rectangle could put an outboard crossing on
            // the very edge of the doorway and advance the player through stone.
            const auto rawOld=chart(*previous),rawNext=chart(stageHead);
            // In a compact bay one physical step can cross the dry landing
            // and its gate. Resolve that sweep from the docked deck as well.
            const auto& car=active.carrier;
            const bool dismount=car && car->aboard && !car->moving && cabinArmed &&
                !car->contains(next,.003f) && car->upperLanding(next)==car->targetUpper;
            const bool floorExit=!car || (!car->aboard && car->upperLanding(feet)) || (dismount && car->targetUpper);
            const bool floorEntry=!car || (!car->aboard && !car->upperLanding(feet)) || (dismount && !car->targetUpper);
            // While a body gate holds the avatar, the tracked head can already
            // be at the door. Releasing the obstacle completes that same sweep.
            const auto sweepFrom=active.obstacle.kind==BodyMove::Walk?rawOld:feet;
            const bool forward=allowCrossing&&body.allowsExit(active.obstacle)&&floorExit&&canAdvance&&crossed(active.exit,sweepFrom,rawNext,1,stageHead.y);
            const bool reverse=allowCrossing&&body.allowsEntry(active.obstacle)&&floorEntry&&canRetreat&&crossed(active.entry,sweepFrom,rawNext,-1,stageHead.y);
            const bool branch=allowCrossing && canBranch && active.branch && crossed(*active.branch,rawOld,rawNext,1,stageHead.y);
            const int target=forward?nextRoom(current):reverse?previousRoom(current):branch?active.branch->destination:-1;
            if(target>=0){
                finished=false;
                load(target,reverse || (branch && (slot(current)==3 || slot(current)==8)));
                next=chart(stage);
                feet=active.closest(next);
                changed=true;
            }else{
                if(forward && current==finalRoom)finished=true;
                if(next.x!=old.x||next.z!=old.z || active.obstacle.kind!=BodyMove::Walk)feet=active.walk(feet,next);
            }
        }
        if(auto& deck=active.platform){
            const float t=std::clamp(chordFraction(stage),0.f,1.f);
            placePlatform(t);
            if(deck->sideways)
                feet.z=std::clamp(feet.z,deck->center.z-width,deck->center.z+width);
            else feet.x=std::clamp(feet.x,-width,width);
        }
        if(active.carrier)ride(oldFeet,next,dt,acquiring||changed);
        // Only arm a door from its approach side. Resting on the threshold,
        // looking around or reversing head orientation does not retrigger it.
        const float band=std::min(.08f,active.halfWidth*.44f);
        if(iron::dot(feet-active.exit.center,active.exit.forward)<-band)canAdvance=true;
        if(iron::dot(feet-active.entry.center,active.entry.forward)>band)canRetreat=true;
        if(active.branch && iron::dot(feet-active.branch->center,active.branch->forward)<-band)canBranch=true;
        previous=stageHead;
        // Apply walking gain through the shared origin. Eye separation, hand reach
        // and every other offset from this tracked head stay at physical scale.
        auto rotated=spin(stageHead);
        const float rideHeight=active.obstacle.kind==BodyMove::Ladder?body.lift:feet.y;
        offset={feet.x-rotated.x,rideHeight+std::max(0.f,.045f-stageHead.y),feet.z-rotated.z};
        return changed;
    }
private:
    uint32_t key;
    const bool expanded;
    Playspace area,visual;
    float gainX=1,gainZ=1;
    int current=0,turn=0;
    uint64_t version=0;
    bool finished=false,canAdvance=false,canRetreat=false,canBranch=false;
    float width=0,margin=0,dockDelay=0;
    bool cabinArmed=true,restoredCar=false,approachUpper=false;
    Vec3 feet{},offset{},origin{};
    std::optional<Vec3> previous;
    WingCounts counts{};
    std::array<float,16> galleryWidths{};
    std::array<bool,16> cloisters{};
    std::vector<std::vector<Vec3>> routes=std::vector<std::vector<Vec3>>(landmarkCount),spurs=routes;
    DungeonRoom active;
    BodyTraversal body;

    bool movingBay()const{return platformRoom(current);}
    bool sideFerry()const{return slot(current)==13 || (slot(current)==2 && ((district(current)+key)%2)==0);}
    float routeGainX=1,routeGainZ=1;
    float platformYaw=0,trackedSpan=1,virtualSpan=1;
    Vec3 trackedAxis{};
    // Use the scaled chord for topology, and the physical chord for the rigid
    // yaw. Even anisotropic playspace expansion preserves a one-metre reach.
    Vec3 spin(Vec3 p) const {
        if(movingBay())return iron::rotate(iron::angles(platformYaw),p);
        switch(turn){case 1:return {p.z,p.y,-p.x};case 2:return {-p.x,p.y,-p.z};
        case 3:return {-p.z,p.y,p.x};default:return p;}
    }
    float boardingRun()const{return std::max(.50f,width+.06f);}
    static float ferryFraction(float t){return std::clamp((t-.20f)/.60f,0.f,1.f);}
    void placePlatform(float t){
        auto& deck=*active.platform;
        deck.riderFraction=t;
        deck.progress=deck.sideways?ferryFraction(t):
            std::clamp((-t*virtualSpan-deck.start.z)/(deck.end.z-deck.start.z),0.f,1.f);
        deck.center=deck.start+(deck.end-deck.start)*deck.progress;
    }
    float chordFraction(Vec3 stage)const{
        const Vec3 v{(stage.x-origin.x)*gainX,0,(stage.z-origin.z)*gainZ};
        if(stage.x==routes[current].back().x && stage.z==routes[current].back().z)return 1;
        return iron::dot(v,trackedAxis)/trackedSpan;
    }
    Vec3 chart(Vec3 stage) const{
        const Vec3 v{(stage.x-origin.x)*gainX,0,(stage.z-origin.z)*gainZ};
        if(!movingBay())return spin({v.x*routeGainX,0,v.z*routeGainZ});
        const float t=chordFraction(stage);
        const float lateral=v.x*trackedAxis.z-v.z*trackedAxis.x;
        if(!sideFerry())return {lateral,0,-t*virtualSpan};
        // Board and disembark from the sides. Side-stepping across the deck
        // translates the ferry down its shaft. Fore/aft leaning stays 1:1.
        const float dock=boardingRun(),run=trackedSpan*.60f;
        const float x=t<.20f?dock*t/.20f:t>.80f?dock+run+dock*(t-.80f)/.20f:dock+run*ferryFraction(t);
        return {x,0,-virtualSpan*ferryFraction(t)-lateral};
    }
    Vec3 bound(Vec3 p) const {
        return {std::clamp(p.x,-area.width*.5f+margin/gainX,area.width*.5f-margin/gainX),0,
                std::clamp(p.z,-area.depth*.5f+margin/gainZ,area.depth*.5f-margin/gainZ)};
    }
    bool crossed(const Gate& gate,Vec3 old,Vec3 next,float sign,float eyeHeight) const{
        if(eyeHeight<.06f || eyeHeight>2.75f)return false;
        const float a=iron::dot(old-gate.center,gate.forward)*sign,b=iron::dot(next-gate.center,gate.forward)*sign;
        if(a>=0 || b<0 || b-a<1e-6f)return false;
        auto at=old+(next-old)*(-a/(b-a));
        Vec3 side{-gate.forward.z,0,gate.forward.x};
        Vec3 approach=at-feet;approach.y=0;
        return std::abs(iron::dot(at-gate.center,side))<=gate.halfWidth &&
               iron::length(approach)<=iron::length(next-old)+.015f && active.lineOfSight(feet,at);
    }
    static uint32_t mix(uint32_t n){
        n^=n>>16;n*=0x7feb352d;n^=n>>15;n*=0x846ca68b;return n^(n>>16);
    }
    // A narrow floor fits one broad turning bay. Neighbouring charts share a
    // physical threshold. Each gate is on a different side of the bay so the
    // two jambs and the third (branch) door cannot overlap.
    void generateBays(){
        const int rotation=mix(key)%4;
        auto port=[&](int side){
            const float x=(visual.width*.5f-margin)/gainX;
            const float z=(visual.depth*.5f-margin)/gainZ;
            const std::array<Vec3,4> points{{{0,0,-z},{x,0,0},{0,0,z},{-x,0,0}}};
            return points[(side+rotation)%4];
        };
        auto mainGate=[](int n){
            constexpr int pattern[]{0,1,3,2};
            return pattern[n%4];
        };
        auto branchGate=[&](int n){
            int side=(mainGate(n+1)+1)%4;
            while(side==mainGate(n) || side==mainGate(n+1))side=(side+1)%4;
            return side;
        };
        for(int id=0;id<landmarkCount;++id){
            int local=slot(id),base=district(id)*10;
            int entry,exit,side=-1;
            if(local<10){
                entry=mainGate(base+local);exit=mainGate(base+local+1);
                if(branchRoom(id)>=0)side=branchGate(base+local);
            }else{
                int hub=base+(local<13?1:6);
                int a=branchGate(hub),b=branchGate(hub+2);
                int first=a==0?1:0,second=0;
                while(second==first || second==b)++second;
                const int gates[]{a,first,second,b};
                int section=(local-10)%3;
                entry=gates[section];exit=gates[section+1];
                if(sideDoor(id)>=0)side=3;
            }
            routes[id]={port(entry),{},port(exit)};
            spurs[id].clear();
            if(side>=0)spurs[id]={{},port(side)};
        }
    }
    void generate(){
        const float size=std::min(visual.width,visual.depth);
        margin=std::min(.16f,size*.07f);
        // Allow 5 cm per side for stone trim on a one-metre floor. Fold
        // several aisles into one chart only when three doors fit abreast.
        width=std::min(size*.45f,std::max(.68f,size*.15f));
        if(size*.5f-margin<width*3.1f){
            margin=std::min(.035f,size*.025f);
            width=std::min(width,size*.5f-margin-std::max(.02f,.075f-.05f*size)); // dry landing beyond the lift deck
            generateBays();
            return;
        }
        float x=visual.width*.5f-margin-width,z=visual.depth*.5f-margin-width;
        // Main corridors alternate between the two sides of the physical floor.
        // Their end tangents match across portals. Two independently reversible
        // circuits per district meet the main passage through its centre, with
        // their own turns and galleries on the very same tracked rectangle.
        for(int id=0;id<landmarkCount;++id){
            const int n=slot(id),d=district(id);
            const unsigned bits=mix(key+0x9e3779b9u*unsigned(id+1));
            auto& path=routes[id];auto& spur=spurs[id];path.clear();spur.clear();
            int rotation=int(mix(key)&3u)+(d>2?1:0);
            auto point=[&](float u,float v){
                for(int i=0;i<(rotation%4);++i){const float old=u;u=-v;v=old;}
                return Vec3{x*u/gainX,0,z*v/gainZ};
            };
            // A transverse corridor extends a half-width on each side of its
            // centreline. Leave the complete footprint behind the gate plane
            // plus a short jamb reveal, even on a long rectangular playspace.
            const float longitudinal=(rotation%2)?x:z;
            const float reveal=std::min(.12f,width*.32f);
            const float collar=(width+reveal)/longitudinal;
            const float reach=std::max(collar,.68f+.01f*float((bits>>8)%32));
            const float shortReach=std::max(collar,reach*.30f);
            const bool dogleg=(bits&1u) && size>1.4f && (reach-shortReach)*longitudinal>.10f;
            if(n<10){
                const float sign=n%2?-1.f:1.f;
                if(id==0)path.push_back(point(0,0));
                path.push_back(point(-sign,0));
                path.push_back(point(-sign,sign*reach));
                if(id==8){
                    // The level's pump cage turns exactly one corner. Use the
                    // full rectangle so the next district can leave the dock.
                    path.back()=point(1,-1);path.push_back(point(0,-1));
                    continue;
                }
                if(branchRoom(id)>=0){
                    spur={point(0,sign*reach),point(0,0)};
                }else if(dogleg){
                    // Stagger two halves of the transverse corridor and leave
                    // generous straight floor before both doorway throats.
                    const float bend=sign*(.84f-reach);
                    path.push_back(point(bend,sign*reach));
                    path.push_back(point(bend,sign*shortReach));
                    path.push_back(point(sign,sign*shortReach));
                    path.push_back(point(sign,0));continue;
                }
                path.push_back(point(sign,sign*reach));path.push_back(point(sign,0));
            }else{
                const int index=n<13?n-10:n-13;
                const float sign=n<13?1.f:-1.f;
                const float flank=(mix(key+unsigned(d*101+(n<13?11:19)))&1)?1.f:-1.f;
                if(index==1){
                    path={point(flank,0),point(flank,-sign*reach)};
                    if(sideDoor(id)>=0){
                        spur={point(0,-sign*reach),point(0,0)};
                        path.push_back(point(-flank,-sign*reach));
                    }else if(dogleg){
                        path.push_back(point(0,-sign*reach));
                        path.push_back(point(0,-sign*shortReach));
                        path.push_back(point(-flank,-sign*shortReach));
                    }else path.push_back(point(-flank,-sign*reach));
                    path.push_back(point(-flank,0));
                }else{
                    const float side=index==0?flank:-flank;
                    path={point(0,0),point(0,sign*reach),point(side,sign*reach),point(side,0)};
                    if(index==2)std::reverse(path.begin(),path.end());
                }
            }
        }
    }
    void generateCloister(int wing,Vec3 landmarkGate,float rx,float rz,float aisle){
        const bool gateOnX=std::abs(landmarkGate.x)>std::abs(landmarkGate.z);
        // Start the first patrol on the long side. Extend its approach
        // to the far wall so a resident can stand clear of the arrival.
        const bool longX=visual.width>=visual.depth;
        Vec3 along=longX?Vec3{rx,0,0}:Vec3{0,0,rz};
        Vec3 across=longX?Vec3{0,0,rz}:Vec3{rx,0,0};
        if(gateOnX==longX){
            if(iron::dot(landmarkGate,along)<0)along=along*-1.f;
        }else if(mix(key+wing)&1u)along=along*-1.f;
        if(mix(key+wing)&2u)across=across*-1.f;
        const std::array<Vec3,4> corner{{across-along,across+along,along-across,(along+across)*-1.f}};
        const Vec3 start=corner[0]-iron::unit(along)*(aisle/(longX?gainX:gainZ));
        auto adapter=[&](Vec3 end,bool extended){
            // Leave the boundary along its inward normal. The first
            // patrol starts at the opposite wall and needs an axial
            // approach there as well.
            std::vector<Vec3> path{landmarkGate};
            if(extended && gateOnX==longX)path.push_back({});
            const bool finishAlongX=extended?longX:!gateOnX;
            const auto elbow=finishAlongX?Vec3{path.back().x,0,end.z}:Vec3{end.x,0,path.back().z};
            if(iron::length(elbow-path.back())>.001f && iron::length(elbow-end)>.001f)path.push_back(elbow);
            path.push_back(end);
            return path;
        };
        routes[passage(wing,0)]=adapter(start,true);
        for(int n=1;n<counts[wing]-1;++n)
            routes[passage(wing,n)]={n==1?start:corner[(n-1)%4],corner[n%4]};
        auto& arrival=routes[passage(wing,counts[wing]-1)];
        arrival=adapter(corner[(counts[wing]-2)%4],false);
        std::reverse(arrival.begin(),arrival.end());
    }
    void generateWings(){
        // Both links are cut edges: every route, including the side-loop
        // crossover, must pass between 0/1 and 8/9. Opposite parallel gate
        // planes bound physical travel even when crossing at a jamb.
        for(int wing=0;wing<16;++wing){
            const Vec3 landmarkGate=routes[roomId(wing/2,wing%2?9:1)].front();
            Vec3 gate=landmarkGate;
            // A short-axis gateway can face an aisle too short to stage a
            // resident. Turn onto the longer axis for the walking galleries.
            const bool gateOnX=std::abs(gate.x)>std::abs(gate.z);
            const float reach=gateOnX?visual.depth*.5f-margin:visual.width*.5f-margin;
            const float spanAtGate=2*std::hypot(gate.x*gainX,gate.z*gainZ);
            const bool turnOntoLongAxis=std::min(visual.width,visual.depth)<1.5f && spanAtGate<1.30f && 2*reach>=1.48f;
            if(turnOntoLongAxis)gate=gateOnX?Vec3{0,0,reach/gainZ}:Vec3{reach/gainX,0,0};
            const Vec3 anchor{gate.x*gainX,0,gate.z*gainZ};
            // Landmark junctions need space for three doors. A walking aisle
            // can keep a 90 cm opening on a smaller rotunda.
            const float shortAxis=std::min(visual.width,visual.depth);
            const float standardRadius=std::min(shortAxis*.5f-width-margin,iron::length(anchor)-.18f);
            const float aisle=standardRadius>=1.5f*width?width:std::min(.45f,width);
            const float radius=std::min(shortAxis*.5f-aisle-margin,
                                        iron::length(anchor)-.18f);
            const bool circular=radius>=1.5f*aisle;
            const float inset=margin+aisle;
            const float rx=(visual.width*.5f-inset)/gainX,rz=(visual.depth*.5f-inset)/gainZ;
            // Each complete lap crosses both X planes, then crosses them in
            // the same order on the next lap. The Z crossings alternate too.
            // Over L laps each axis accumulates at least (2L-1) full spans.
            // The norm of those two totals bounds total horizontal walking
            // from below, even when every corner is cut at the inside jamb.
            const float diagonal=2*std::hypot(rx,rz);
            const int laps=diagonal>0?int(std::ceil((50.0/double(diagonal)+1)*.5)):0;
            const bool cloister=!circular && shortAxis>=1.45f && laps>0 && 2+4*laps<=maxPasses;
            galleryWidths[wing]=circular || cloister?aisle:width;
            cloisters[wing]=cloister;
            const bool acrossX=std::abs(gate.x)>std::abs(gate.z);
            const float alongGain=acrossX?gainX:gainZ;
            const int arcSteps=std::clamp(int(std::ceil(iron::pi*radius/.35f)),18,144);
            // An unbroken polygonal island excludes this entire inner disk.
            // A half lap outside it sweeps pi radians, even at the inner rail.
            const float inside=radius*std::cos(iron::pi/(2*arcSteps))-aisle;
            const float span=circular?std::max(2*(radius-aisle)/alongGain,
                iron::pi*inside/std::max(gainX,gainZ)):2*iron::length(gate);
            // Adapter galleries do not contribute to the distance guarantee.
            const int pairs=int(std::ceil(25.0/double(span)));
            counts[wing]=std::max(counts[wing],cloister?2+4*laps:2+2*pairs);
            if(counts[wing]>maxPasses)throw std::logic_error("Passage ID bank exhausted");
            const int last=passage(wing,counts[wing]-1);
            if(last>=int(routes.size())){routes.resize(last+1);spurs.resize(last+1);}
            const Vec3 axis=iron::unit(anchor);
            const Vec3 side=Vec3{-axis.z,0,axis.x}*((mix(key+wing)&1u)?1.f:-1.f);
            auto stage=[&](Vec3 v){return Vec3{v.x/gainX,0,v.z/gainZ};};
            if(cloister){
                generateCloister(wing,landmarkGate,rx,rz,aisle);
                continue;
            }
            for(int n=0;n<counts[wing];++n){
                auto& path=routes[passage(wing,n)];path.clear();
                if(turnOntoLongAxis && (n==0 || n==counts[wing]-1)){
                    path={landmarkGate,{},gate*-1.f};
                    if(n)std::reverse(path.begin(),path.end());
                    continue;
                }
                if(circular && (n==0 || n==counts[wing]-1)){
                    path={gate,stage(axis*radius)};
                    if(n)std::reverse(path.begin(),path.end());
                    continue;
                }
                const float sign=(n%2)?-1.f:1.f;
                if(circular){
                    const int steps=arcSteps;
                    for(int j=0;j<=steps;++j){
                        float angle=iron::pi*j/steps;
                        Vec3 radial=j==0?axis:j==steps?axis*-1.f:axis*std::cos(angle)+side*std::sin(angle);
                        path.push_back(stage(radial*(-sign*radius)));
                    }
                }else{
                    const float transverse=(acrossX?visual.depth:visual.width)*.5f-margin-width;
                    const float amplitude=std::min(transverse*.75f,.085f*iron::dot(anchor,anchor)/width);
                    if(amplitude<.045f){path={gate*sign,{},gate*(-sign)};continue;}
                    for(int j=0;j<=16;++j){
                        float t=j/16.f;
                        float bend=(j<=2 || j>=14)?0.f:std::sin(iron::pi*(j-2)/12.f);
                        path.push_back(stage((anchor*(1-2*t)+side*(amplitude*bend*bend))*sign));
                    }
                }
            }
        }
    }
    void load(int i,bool fromExit=false){
        current=i;origin=routes[i].front();
        Vec3 f=routes[i][1]-origin;
        turn=std::abs(f.x)>std::abs(f.z)?(f.x>0?1:3):(f.z>0?2:0);
        routeGainX=routeGainZ=1;
        if(BodyObstacle::moveFor(key,district(i),slot(i))==BodyMove::Ladder){
            // Separate the upper landing from the full width of the lower
            // approach at a corner, even on a sub-metre physical footprint.
            const auto& path=routes[i];
            const auto leg=path.back()-path[path.size()-2];
            const float minLeg=2*width+.65f;
            if(std::abs(leg.x)>std::abs(leg.z))
                routeGainX=std::max(1.f,minLeg/std::abs(leg.x*gainX));
            else routeGainZ=std::max(1.f,minLeg/std::abs(leg.z*gainZ));
        }
        if(residentRoom(i)){
            // Use the same chart translation as the ladder landings. Stretch only the
            // long axis of a short patrol route; eye separation and hand reach stay 1:1.
            float minX=origin.x,maxX=origin.x,minZ=origin.z,maxZ=origin.z;
            for(auto p:routes[i]){
                minX=std::min(minX,p.x);maxX=std::max(maxX,p.x);
                minZ=std::min(minZ,p.z);maxZ=std::max(maxZ,p.z);
            }
            const float spanX=(maxX-minX)*gainX,spanZ=(maxZ-minZ)*gainZ;
            constexpr float approachSpan=4.8f;
            if(spanX>=spanZ && spanX>.001f)routeGainX=std::max(1.f,approachSpan/spanX);
            else if(spanZ>.001f)routeGainZ=std::max(1.f,approachSpan/spanZ);
            if(i>=landmarkCount && !cloisters[(i-landmarkCount)%16] && routes[i].size()>3){
                // Preserve the bend radius and the inner wall of a swept gallery.
                routeGainX=routeGainZ=std::max(routeGainX,routeGainZ);
            }
        }
        if(movingBay()){
            const Vec3 chord=routes[i].back()-origin;
            const Vec3 scaled{chord.x*gainX,0,chord.z*gainZ};
            trackedSpan=iron::length(scaled);trackedAxis=scaled*(1.f/trackedSpan);
            platformYaw=(sideFerry()?iron::pi*.5f:0.f)-std::atan2(chord.x,chord.z);
            virtualSpan=std::max(4.5f,1.6f*std::max(visual.width,visual.depth));
        }
        offset=spin(origin)*-1.f; build(std::nullopt);
        body.enter(fromExit,active.obstacle);
        dockDelay=0;cabinArmed=true;restoredCar=false;
        if(active.carrier && fromExit)restoreCarrier(1,true,false);
        feet=fromExit?active.path.back():active.path.front();offset.y=feet.y;
        interrupt();
        if(active.platform){placePlatform(fromExit?1.f:0.f);active.platform->waitingForRider=false;}
        ++version;
    }
    void updateDeck(const Carrier& c) {
        for(auto& r:active.floors)if(r.surface==Surface::Carrier)r.base=c.deckY;
        active.path[1].y=c.deckY;
    }
    void ride(Vec3 oldFeet,Vec3 raw,float dt,bool acquiring){
        auto& c=*active.carrier;
        if(acquiring && !c.aboard && !c.moving && !restoredCar){
            // A fresh stage origin can place the player at either dry landing.
            // Place the empty cage at that landing for the first boarding.
            c.progress=c.upperLanding(feet)?1.f:0.f;
            c.targetUpper=c.progress==1.f;c.deckY=c.progress*c.highY;
        }
        restoredCar=false;
        // The solid deck is the sole connection between two vertically offset
        // approach corridors. A missed or premature step cannot skip the lift.
        if(acquiring)approachUpper=c.contains(feet)?c.progress>.5f:c.upperLanding(feet);
        else if(!c.aboard && !c.contains(oldFeet,.001f))approachUpper=c.upperLanding(oldFeet);
        const bool wasUpper=approachUpper;
        if(c.aboard){
            feet=c.clampToDeck(feet);
            if(c.moving && !c.contains(raw,.008f))cabinArmed=false;
            if(c.contains(raw,-c.halfWidth*.14f))cabinArmed=true;
            if(!c.moving && cabinArmed && !c.contains(raw,.003f)){
                if(c.upperLanding(raw)==c.targetUpper){
                    auto landing=active.closest(raw);
                    if(!c.contains(landing)&&active.lineOfSight(feet,landing)){
                        c.aboard=false;feet=landing;dockDelay=0;
                    }
                }
            }
        }else{
            // If tracking resumes with the empty car in flight, wait at the
            // threshold until it reaches the requested landing.
            bool landingUpper=wasUpper;
            auto axis=landingUpper?c.outgoing:c.incoming*-1.f;
            if(c.contains(feet)||(!acquiring && c.upperLanding(feet)!=wasUpper)){
                const bool here=!c.moving && (landingUpper?c.progress==1.f:c.progress==0.f);
                if(!here){
                    if(!c.moving){c.targetUpper=landingUpper;c.moving=true;}
                    feet=c.clampToDeck(feet)+axis*(.008f+c.halfWidth-
                        iron::dot(c.clampToDeck(feet)-c.center,axis));
                    feet.y=landingUpper?c.highY:c.lowY;
                    dockDelay=0;
                }else if(c.contains(raw,-c.halfWidth*.20f)){
                    feet=c.clampToDeck(feet);
                    dockDelay+=dt;
                    if(dockDelay>=.20f){
                        c.aboard=true;c.targetUpper=!landingUpper;c.moving=true;
                        cabinArmed=true;dockDelay=0;
                    }
                }else{
                    feet=c.clampToDeck(feet);dockDelay=0;
                }
            }else dockDelay=0;
        }
        if(c.moving && dt>0){
            // A complete 2.4 m pump stroke lasts three seconds.
            c.progress=std::clamp(c.progress+(c.targetUpper?dt:-dt)/3.f,0.f,1.f);
            if(c.progress==0.f||c.progress==1.f)c.moving=false;
        }
        c.deckY=c.lowY+(c.highY-c.lowY)*c.progress;
        updateDeck(c);
        if(c.aboard||c.contains(feet))feet.y=c.deckY;
        else feet.y=c.upperLanding(feet)?c.highY:c.lowY;
    }
    void build(std::optional<Vec3> arrival){
        auto previousCar=arrival?active.carrier:std::nullopt;
        active={};active.index=current;active.level=district(current);active.part=part(current);
        const int wing=current>=landmarkCount?(current-landmarkCount)%16:-1;
        const float h=active.halfWidth=wing>=0?galleryWidths[wing]:width;
        for(auto stage:routes[current])active.path.push_back(chart(stage));
        auto& path=active.path;
        active.entry={path.front(),iron::unit(path[1]-path.front()),h,previousRoom(current)};
        active.exit={path.back(),iron::unit(path.back()-path[path.size()-2]),h,nextRoom(current)};
        if(wing>=0 && cloisters[wing]){
            auto bend=[](Vec3 a,Vec3 b){return a.x*b.z-a.z*b.x>0?1:-1;};
            const auto direction=routes[current].back()-routes[current].front();
            const int n=ordinal(current);
            if(n>1 && n<counts[wing]-1){
                const auto& prior=routes[previousRoom(current)];
                active.entryTurn=bend(direction*-1.f,prior.front()-prior.back());
            }
            if(n>0 && n+2<counts[wing]){
                const auto& next=routes[nextRoom(current)];
                active.exitTurn=bend(direction,next.back()-next.front());
            }
        }
        if(movingBay()){
            const bool side=sideFerry();
            MovingPlatform deck;
            deck.sideways=side;
            deck.halfLength=side?h+.08f:std::max(.26f,h*.72f);
            deck.halfWidth=side?trackedSpan*.30f+.02f:h+.04f;
            const float dock=deck.halfLength+.12f;
            deck.start=side?Vec3{boardingRun()+trackedSpan*.30f,0,0}:Vec3{0,0,-dock};
            deck.end=side?deck.start+Vec3{0,0,-virtualSpan}:Vec3{0,0,-virtualSpan+dock};
            deck.center=deck.start;
            active.platform=deck;
            active.entry.forward=active.exit.forward=side?Vec3{1,0,0}:Vec3{0,0,-1};
        }
        if(wing>=0 && !cloisters[wing] && path.size()>3){
            const Vec3 axis=iron::unit(path.back()-path.front());
            const bool arc=std::abs(iron::dot(active.entry.forward,axis))<.35f;
            active.roundGallery=arc;
            active.roundEntry=arc && ordinal(current)>1;
            active.roundExit=arc && ordinal(current)+2<counts[(current-landmarkCount)%16];
            Vec3 tangent=arc?Vec3{-axis.z,0,axis.x}:axis;
            if(iron::dot(tangent,active.entry.forward)<0)tangent=tangent*-1.f;
            active.entry.forward=tangent;
            active.exit.forward=arc?tangent*-1.f:tangent;
            Vec3 lastLeft{},lastRight{};
            for(size_t i=0;i<path.size();++i){
                Vec3 direction=i==0?active.entry.forward:i+1==path.size()?active.exit.forward:
                    iron::unit(iron::unit(path[i]-path[i-1])+iron::unit(path[i+1]-path[i]));
                // Mitred strips keep the perpendicular clearance through a bend.
                const float scale=(i==0 || i+1==path.size())?h:h/iron::dot(direction,iron::unit(path[i]-path[i-1]));
                const Vec3 side=Vec3{-direction.z,0,direction.x}*scale;
                auto left=path[i]+side,right=path[i]-side;
                if(i){
                    active.sectors.push_back({{lastRight,right,left,lastLeft}});
                    active.edges.push_back({lastRight,right,Surface::Stone});
                    active.edges.push_back({left,lastLeft,Surface::Stone});
                }
                lastRight=right;lastLeft=left;
            }
            return;
        }
        for(auto point:spurs[current])active.branchPath.push_back(chart(point));
        if(!active.branchPath.empty()){
            auto& arm=active.branchPath;
            active.branch=Gate{arm.back(),iron::unit(arm.back()-arm.front()),h,sideDoor(current)};
        }
        if(current==8){
            active.carrier=previousCar.value_or(Carrier{path[1],active.entry.forward,active.exit.forward,h});
        }
        active.obstacle=BodyObstacle::generate(key,active.level,slot(current),path,h);
        std::vector<WalkRect> mask;
        auto tile=[&](float x0,float x1,float z0,float z1){
            if(x1-x0>seamTolerance && z1-z0>seamTolerance)mask.push_back({x0,x1,z0,z1});
        };
        if(active.platform){
            if(active.platform->sideways)
                tile(0,path.back().x,-virtualSpan-h-.15f,h+.15f);
            else tile(-h-.12f,h+.12f,-virtualSpan,0);
        }else for(size_t i=0;i+1<path.size();++i){
            auto a=path[i],b=path[i+1];
            // A square landing at each elbow joins the straight corridors. Keep
            // the terminal caps on the threshold planes for both portal mouths.
            const Vec3 tangent=iron::unit(b-a);
            if(i>0)a=a-tangent*h;
            if(i+2<path.size())b=b+tangent*h;
            if(std::abs(tangent.x)>std::abs(tangent.z))tile(std::min(a.x,b.x),std::max(a.x,b.x),a.z-h,a.z+h);
            else tile(a.x-h,a.x+h,std::min(a.z,b.z),std::max(a.z,b.z));
        }
        if(wing>=0 && cloisters[wing] && residentRoom(current) && ordinal(current)>0 && ordinal(current)+1<counts[wing]){
            // Open the inner wall into a recessed watch bay. Its wider back
            // corners extend past the jambs only behind the side wall, giving
            // a resident somewhere to stand clear of either arriving player.
            const auto a=routes[current].front(),b=routes[current].back();
            const bool alongX=std::abs(b.x-a.x)>std::abs(b.z-a.z);
            const float lateral=alongX?a.z:a.x;
            const float alongGain=alongX?gainX:gainZ,sideGain=alongX?gainZ:gainX;
            const float alongLimit=((alongX?visual.width:visual.depth)*.5f-margin)/alongGain;
            const float sideLimit=((alongX?visual.depth:visual.width)*.5f-margin)/sideGain;
            const float inward=lateral>0?-1.f:1.f;
            const float shoulder=lateral+inward*(h+.04f)/sideGain;
            const float far=inward*sideLimit;
            auto point=[&](float u,float v){return chart(alongX?Vec3{u,0,v}:Vec3{v,0,u});};
            auto bay=[&](Vec3 p,Vec3 q){
                tile(std::min(p.x,q.x),std::max(p.x,q.x),std::min(p.z,q.z),std::max(p.z,q.z));
            };
            bay(point(alongX?a.x:a.z,lateral),point(alongX?b.x:b.z,shoulder));
            bay(point(-alongLimit,shoulder),point(alongLimit,far));
            constexpr float patrolInset=.30f;
            for(float sign:{-1.f,1.f})
                active.patrolPosts.push_back(point(sign*(alongLimit-patrolInset/alongGain),far-inward*patrolInset/sideGain));
        }
        if(active.branch){
            auto first=active.branchPath.front(),last=active.branch->center;
            const auto tangent=active.branch->forward;
            first=first-tangent*h;
            if(std::abs(tangent.x)>.5f)tile(std::min(first.x,last.x),std::max(first.x,last.x),first.z-h,first.z+h);
            else tile(first.x-h,first.x+h,std::min(first.z,last.z),std::max(first.z,last.z));
        }
        float left=mask.front().minX,right=mask.front().maxX,nearZ=mask.front().minZ,farZ=mask.front().maxZ;
        for(const auto& r:mask){
            left=std::min(left,r.minX);right=std::max(right,r.maxX);
            nearZ=std::min(nearZ,r.minZ);farZ=std::max(farZ,r.maxZ);
        }
        if(arrival && !active.platform){
            // After a runtime recenter the user may stand anywhere on the floor.
            // Carve a bounded entrance passage from that position to the nearest
            // centreline point; the rest of the seeded geometry stays identical.
            Vec3 spawn=*arrival,nearest{};
            float best=std::numeric_limits<float>::infinity();
            for(size_t i=1;i<path.size();++i){
                auto d=path[i]-path[i-1];auto p=path[i-1]+d*std::clamp(iron::dot(spawn-path[i-1],d)/iron::dot(d,d),0.f,1.f);
                auto delta=p-spawn;float s=iron::dot(delta,delta);
                if(s<best){best=s;nearest=p;}
            }
            auto corner=Vec3{nearest.x,0,spawn.z};
            auto a=chart(bound({-area.width,0,-area.depth})),b=chart(bound({area.width,0,area.depth}));
            auto passage=[&](Vec3 first,Vec3 last){
                tile(std::max(std::min(a.x,b.x),std::min(first.x,last.x)-h),
                     std::min(std::max(a.x,b.x),std::max(first.x,last.x)+h),
                     std::max(std::min(a.z,b.z),std::min(first.z,last.z)-h),
                     std::min(std::max(a.z,b.z),std::max(first.z,last.z)+h));
            };
            passage(spawn,corner);passage(corner,nearest);
        }

        std::vector<float> xs,zs;
        for(const auto& r:mask){xs.insert(xs.end(),{r.minX,r.maxX});zs.insert(zs.end(),{r.minZ,r.maxZ});}
        // Derive the stair plane from the canonical route, including at a
        // recentered arrival. Adding a vestibule must never turn a staircase.
        const bool riseX=right-left>farZ-nearZ;
        const float min=riseX?left:nearZ,max=riseX?right:farZ;
        const float low=min+(max-min)*.16f,high=max-(max-min)*.16f;
        const uint32_t detail=mix(key+unsigned(current)*193u);
        const bool stair=(wing<0 || !cloisters[wing]) && !active.platform && active.obstacle.kind==BodyMove::Walk && (active.part==1 || (current>=24 && (slot(current)==4 || slot(current)==11 || detail%4==0)));
        const float slope=std::min(.37f+.035f*float(detail%7),2.4f/(high-low));
        auto gateCuts=[&](Gate g){
            if(std::abs(g.forward.x)>.5f){xs.push_back(g.center.x);zs.insert(zs.end(),{g.center.z-h,g.center.z+h});}
            else{zs.push_back(g.center.z);xs.insert(xs.end(),{g.center.x-h,g.center.x+h});}
        };
        gateCuts(active.entry);gateCuts(active.exit);if(active.branch)gateCuts(*active.branch);
        if(auto c=active.carrier){
            xs.insert(xs.end(),{c->center.x-h,c->center.x+h});
            zs.insert(zs.end(),{c->center.z-h,c->center.z+h});
        }
        const auto& obstruction=active.obstacle;
        if(obstruction.kind==BodyMove::Ladder){
            if(std::abs(obstruction.forward.x)>.5f)xs.push_back(obstruction.center.x);
            else zs.push_back(obstruction.center.z);
        }
        if(stair){
            auto& coords=riseX?xs:zs;coords.insert(coords.end(),{low,high});
        }
        auto sortCuts=[](auto& v){
            std::sort(v.begin(),v.end());
            v.erase(std::unique(v.begin(),v.end(),[](float a,float b){return std::abs(a-b)<seamTolerance;}),v.end());
        };
        sortCuts(xs);sortCuts(zs);
        const int nx=int(xs.size())-1,nz=int(zs.size())-1;
        std::vector<int> occupied(nx*nz,-1);
        auto cell=[&](int x,int z){return x<0||x>=nx||z<0||z>=nz?-1:occupied[z*nx+x];};
        for(int z=0;z<nz;++z)for(int x=0;x<nx;++x){
            const float midX=(xs[x]+xs[x+1])*.5f,midZ=(zs[z]+zs[z+1])*.5f;
            if(std::none_of(mask.begin(),mask.end(),[&](auto& r){return r.contains({midX,0,midZ});}))continue;
            WalkRect r{xs[x],xs[x+1],zs[z],zs[z+1]};
            if(auto c=active.carrier){
                const Vec3 mid{midX,0,midZ};
                if(c->contains(mid)){r.surface=Surface::Carrier;r.base=c->deckY;}
                else r.base=c->upperLanding(mid)?c->highY:c->lowY;
            }else if(active.part==2){r.base=1.15f+.16f*(active.level%3);r.surface=Surface::Bridge;}
            if(obstruction.kind==BodyMove::Ladder && obstruction.side({midX,0,midZ})>0)
                r.base=obstruction.rise;
            if(stair){
                const float mid=riseX?midX:midZ;
                if(mid>=high)r.base=(high-low)*slope;
                else if(mid>low){
                    r.base=-low*slope;
                    (riseX?r.slopeX:r.slopeZ)=slope;
                    r.surface=Surface::Stairs;
                }
            }
            occupied[z*nx+x]=int(active.floors.size());active.floors.push_back(r);
        }
        for(auto& p:path)p.y=active.height(p.x,p.z);
        active.entry.center=path.front();active.exit.center=path.back();
        for(auto& p:active.branchPath)p.y=active.height(p.x,p.z);
        if(active.branch)active.branch->center=active.branchPath.back();
        auto isOpening=[&](Vec3 p,const Gate& gate){
            auto d=p-gate.center;d.y=0;
            return std::abs(iron::dot(d,gate.forward))<seamTolerance&&iron::length(d)<h+seamTolerance;
        };
        for(int z=0;z<nz;++z)for(int x=0;x<nx;++x){
            const int i=cell(x,z);
            if(i<0)continue;
            auto& r=active.floors[i];
            auto edge=[&](float ax,float az,float bx,float bz){
                Vec3 a{ax,r.height(ax,az),az},b{bx,r.height(bx,bz),bz};
                auto middle=(a+b)*.5f;
                if(!isOpening(middle,active.entry)&&!isOpening(middle,active.exit) && (!active.branch || !isOpening(middle,*active.branch)))
                    active.edges.push_back({a,b,r.surface});
            };
            if(cell(x,z-1)<0)edge(r.minX,r.minZ,r.maxX,r.minZ);
            if(cell(x+1,z)<0)edge(r.maxX,r.minZ,r.maxX,r.maxZ);
            if(cell(x,z+1)<0)edge(r.maxX,r.maxZ,r.minX,r.maxZ);
            if(cell(x-1,z)<0)edge(r.minX,r.maxZ,r.minX,r.minZ);
        }
        // Merge collinear wall slivers after the union. Buttress placement can
        // now operate on architectural runs even where several floor tiles meet.
        for(size_t i=0;i<active.edges.size();++i){
            bool extended=true;
            while(extended){
                extended=false;
                for(size_t j=i+1;j<active.edges.size();++j){
                    auto& a=active.edges[i];auto& b=active.edges[j];
                    if(a.surface!=b.surface||iron::dot(iron::unit(a.b-a.a),iron::unit(b.b-b.a))<.99999f)continue;
                    if(iron::length(a.b-b.a)<seamTolerance)a.b=b.b;
                    else if(iron::length(b.b-a.a)<seamTolerance)a.a=b.a;
                    else continue;
                    active.edges.erase(active.edges.begin()+j);extended=true;break;
                }
            }
        }
    }
};
} // namespace vesper::dungeon
