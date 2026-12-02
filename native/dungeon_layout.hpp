// The headset walks a bounded physical circuit. A doorway loads a new Euclidean
// chart onto the next portion of that circuit, preserving metre-scale tracking.
#pragma once
#include "xr_hands.hpp"
#include "dungeon_traversal.hpp"
#include "dungeon_route_repair.hpp"
#include "dungeon_hazards.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <set>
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
    bool stairWheel=false;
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
struct Gate {Vec3 center,forward;float halfWidth;int destination=-1,walkingTurn=0;};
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
// The walking surface retains its gravity while successive closed circuits
// expose the same district from its street, inverted vault and transverse wall.
enum class GalleryAspect { Street, Inverted, Transverse };
enum class Service { Vacant, Smithy, Sewing, Dining };
struct DungeonRoom {
    Service service=Service::Vacant;
    GalleryAspect aspect=GalleryAspect::Street;
    int index=0,level=0,part=0;
    float halfWidth=0;
    // Physical travel through a folded corner, +1 right and -1 left.
    int entryTurn=0,exitTurn=0;
    float entryVista=0,exitVista=0;
    bool roundGallery=false,roundEntry=false,roundExit=false;
    bool hallEntry=false,hallExit=false;
    std::vector<Vec3> path;
    BodyObstacle obstacle{};
    std::optional<NeedleCrossing> needles;
    std::optional<Hazard> hazard;
    std::optional<Vec3> hangingVotive;
    bool escherFlight=false,outdoors=false,brokenWall=false;
    Gate entry{},exit{};
    std::optional<Gate> branch,crossroad;
    std::vector<Vec3> branchPath,crossroadPath,patrolPosts;
    std::optional<Carrier> carrier;
    std::optional<MovingPlatform> platform;
    std::vector<WalkRect> floors;
    std::vector<FloorSector> sectors;
    std::vector<WallEdge> edges;

    float routeStation(Vec3 at) const {
        at.y=0;
        float travelled=0,station=0,best=std::numeric_limits<float>::infinity();
        for(size_t i=1;i<path.size();++i){
            auto start=path[i-1],end=path[i];start.y=end.y=0;
            const auto delta=end-start;
            const float len=length(delta);
            if(len<.0001f)continue;
            const float along=std::clamp(iron::dot(at-start,delta)/len,0.f,len);
            const auto difference=at-(start+delta*(along/len));
            const float distance=iron::dot(difference,difference);
            if(distance<best){best=distance;station=travelled+along;}
            travelled+=len;
        }
        return station;
    }
    bool walkable(Vec3 p) const {
        for(const auto& sector:sectors)if(sector.contains(p))return true;
        return std::any_of(floors.begin(),floors.end(),[&](const WalkRect& r){return r.contains(p);});
    }
    Vec3 closest(Vec3 p) const {
        Vec3 best=p;float distance=std::numeric_limits<float>::infinity();
        for(const auto& sector:sectors){
            if(sector.contains(p))return {p.x,sector.corners[0].y,p.z};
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
        if(!sectors.empty())return closest({x,0,z}).y;
        if(carrier && carrier->contains({x,0,z}))return carrier->deckY;
        if(platform && platform->stairWheel && std::abs(x-platform->center.x)<=platform->halfWidth+seamTolerance &&
           std::abs(z-platform->center.z)<=platform->halfLength+seamTolerance)return platform->center.y;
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
    static constexpr int maxPasses=192,roomIdLimit=landmarkCount+16*maxPasses;
    // The second 3,200-ID bank is already used by paired residents in legacy saves.
    static constexpr int annexBase=2*roomIdLimit,annexesPerFloor=5;
    static constexpr int annex(int floor,int number){return annexBase+floor*annexesPerFloor+number;}
    static constexpr int reliquary(int floor){return annex(floor,1);}
    static constexpr bool isAnnex(int id){return id>=annexBase && id<annexBase+8*annexesPerFloor;}
    // Side streets keep their own persistent addresses beyond the legacy room,
    // paired-resident and annex banks. Each street belongs to one walking wing.
    static constexpr int junctionBase=annexBase+8*annexesPerFloor;
    static constexpr int parallelBase=junctionBase+16*maxPasses;
    static constexpr int addressLimit=parallelBase+16*maxPasses;
    static constexpr bool junction(int id){return id>=junctionBase && id<parallelBase;}
    static constexpr bool parallel(int id){return id>=parallelBase && id<addressLimit;}
    static constexpr int junctionRoom(int wing,int group,int port){return junctionBase+(group*16+wing)*4+port;}
    static constexpr int parallelRoom(int wing,int n){return parallelBase+16*n+wing;}
    static constexpr int primaryPassage(int id){
        if(parallel(id))return landmarkCount+id-parallelBase;
        if(junction(id)){
            const int block=(id-junctionBase)/4,group=block/16;
            return passage(block%16,group==1?7:group*4);
        }
        return id;
    }
    static Service serviceFor(uint32_t seed,int id){
        if(!isAnnex(id))return Service::Vacant;
        const int slot=(id-annexBase)%annexesPerFloor-2;
        if(slot<0)return Service::Vacant;
        const int floor=(id-annexBase)/annexesPerFloor;
        const auto roll=mix(seed+0xa723u*unsigned(floor+1));
        const int service=(int(roll%3)+slot*(1+int((roll>>8)&1)))%3;
        // Leave some side rooms as ordinary vaults. Rotating the omitted
        // service makes all three accessible within each three-floor stretch.
        if(service==(floor+int(seed%3))%3 && (roll>>9)%4)return Service::Vacant;
        return static_cast<Service>(1+service);
    }
    static constexpr bool blindEnd(int id){return isAnnex(id) && (id-annexBase)%annexesPerFloor!=0;}
    static constexpr bool gallery(int id){return id>=landmarkCount && id<roomIdLimit;}
    using WingCounts=std::array<int,16>;
    static constexpr int district(int id){id=primaryPassage(id);return isAnnex(id)?(id-annexBase)/annexesPerFloor:id>=landmarkCount?((id-landmarkCount)%16)/2:id<24?id/3:(id-24)/13;}
    static constexpr int passage(int wing,int ordinal){return landmarkCount+16*ordinal+wing;}
    static constexpr int ordinal(int id){return (id-landmarkCount)/16;}
    static constexpr int roomId(int level,int slot){
        if(slot==0 || slot==5 || slot==9)return level*3+(slot==0?0:slot==5?1:2);
        return 24+level*13+slot-(slot>9?3:slot>5?2:1);
    }
    static constexpr int slot(int id){
        if(junction(id) || isAnnex(id))return -1;
        id=primaryPassage(id);
        if(id>=landmarkCount)return 16+ordinal(id);
        if(id<24)return id%3==0?0:id%3==1?5:9;
        const int offset=(id-24)%13;
        return offset<4?offset+1:offset<7?offset+2:offset+3;
    }
    static constexpr int hallId(int id){
        // Archive IDs still address individual patrols and loot caches. One hall
        // spans up to sixteen streaming sections between architectural thresholds.
        id=primaryPassage(id);
        return !gallery(id)?id:passage((id-landmarkCount)%16,ordinal(id)/16*16);
    }
    static constexpr bool sameHall(int a,int b){return a>=0 && b>=0 && hallId(a)==hallId(b);}
    // A reciprocal quarter-turn threshold joins a floor to a neighbouring wall.
    static constexpr bool gravityGate(int a,int b){
        if(!gallery(a) || !gallery(b) || std::abs(a-b)!=16)return false;
        return ordinal(std::min(a,b))%16==5;
    }
    static constexpr int exposureId(int id){
        if(gallery(id) && ordinal(id)%16==11)return -2;
        return hallId(id);
    }
    static constexpr int part(int id){
        const int n=slot(id);
        return n==5?1:n==9?2:0;
    }
    static constexpr bool platformRoom(int id){
        return slot(id)==2 || slot(id)==10 || slot(id)==13;
    }
    static constexpr bool residentRoom(int id){
        if(junction(id))return (id-junctionBase)%4==2 && ((id-junctionBase)/64)%2==1;
        id=primaryPassage(id);
        if(isAnnex(id))return false;
        if(gallery(id))return ordinal(id)%3==1;
        const int n=slot(id);
        return n==5 || n==11 || n==14;
    }
    // Side loops rejoin the same station as their main-room counterpart.
    std::pair<int,int> floorStation(int id)const{
        const int d=district(id);
        const int first=(counts[2*d]+15)/16,last=(counts[2*d+1]+15)/16;
        const int total=10+first+last;
        if(parallel(id) || junction(id))return floorStation(primaryPassage(id));
        if(isAnnex(id))return floorStation(annexParent.at(id));
        if(gallery(id)){
            const bool outbound=(id-landmarkCount)%2;
            return {(outbound?first+10:2)+ordinal(id)/16,total};
        }
        const int n=slot(id);
        if(n==0)return {1,total};
        if(n==9)return {total,total};
        constexpr int equivalent[]{1,2,3,6,7,8};
        return {first+1+(n>=10?equivalent[n-10]:n),total};
    }
    int nextRoom(int id)const{
        if(auto it=streetNext.find(id);it!=streetNext.end())return it->second;
        if(isAnnex(id))return blindEnd(id)?-1:annexExit.at(id);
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
        if(auto it=streetBack.find(id);it!=streetBack.end())return it->second;
        if(isAnnex(id))return annexParent.at(id);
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
        returnAnchor.reset();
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
        for(int d=0;d<8;++d)for(int n:{4,7,12,15}){
            auto& path=routes[roomId(d,n)];
            const auto a=path.front(),b=path.back();
            const auto elbow=std::abs(a.x-b.x)>std::abs(a.z-b.z)?Vec3{a.x,0,b.z}:Vec3{b.x,0,a.z};
            path={a};
            if(iron::length(elbow-a)>.001f && iron::length(b-elbow)>.001f)path.push_back(elbow);
            else path.push_back((a+b)*.5f);
            path.push_back(b);
        }
        generateWings();generateAnnexes();generateStreets();shapeWalkingAisles();
        for(int d=0;d<8;++d)for(int slot:{2,10,13}){
            auto& route=routes[roomId(d,slot)];
            const auto a=route.front(),b=route.back(),chord=b-a;
            route={a,a+chord*.20f,a+chord*.5f,a+chord*.80f,b};
        }
        alignSeams();
        removeCusps();
        erasePathLoops();repairRetracedAisles();
        load(current);
        if(deck)restorePlatform(deck->riderFraction);
        if(car)restoreCarrier(car->progress,car->targetUpper,car->aboard);
        if(priorKind!=BodyMove::Walk && priorKind==active.obstacle.kind)
            body.restore(active.obstacle,farSide,std::min(lift,active.obstacle.rise));
    }
    float processionalStation(int id)const{
        id=primaryPassage(id);
        if(!gallery(id) || !containsRoom(id))return 0;
        const int wing=(id-landmarkCount)%16;
        if(!cloisters[wing] || ordinal(id)+1>=counts[wing])return 0;
        float station=0;
        for(int n=1;n<ordinal(id);++n)station+=aisleLength(passage(wing,n));
        return station;
    }
    const WingCounts& wingCounts() const{return counts;}
    void restoreWings(const WingCounts& saved){
        for(int n:saved)if(n<2 || n>maxPasses || n%2)throw std::invalid_argument("Invalid floor passage count");
        for(size_t i=0;i<counts.size();++i)counts[i]=std::max(counts[i],saved[i]);
        // Rebuild the landmark graph from the seed before deriving its wings.
        // Re-running seam repair on already repaired landmarks is not idempotent.
        setBounds(area);
    }
    bool containsRoom(int id)const{return id>=0 && id<int(routes.size()) && !routes[id].empty();}
    void enter(int roomIndex,bool completed=false){
        if(!containsRoom(roomIndex))throw std::out_of_range("Unknown dungeon chamber");
        if(completed&&roomIndex!=finalRoom)throw std::invalid_argument("Only the final chamber can hold a completed descent");
        returnAnchor.reset();finished=completed;load(roomIndex);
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
        feet.y=active.platform->center.y;
        active.platform->waitingForRider=true;
        previous.reset();canAdvance=canRetreat=false;
    }
    void interrupt(){
        if(previous && active.platform)active.platform->waitingForRider=true;
        body.interrupt();previous.reset();canAdvance=false;canRetreat=false;canBranch=false;canCrossroad=false;
    }
    const DungeonRoom& room() const{return active;}
    const std::vector<Vec3>& stagePath(int roomIndex) const{return routes.at(roomIndex);}
    int sideDoor(int id)const{
        if(auto it=extraSides.find(id);it!=extraSides.end())return it->second;
        const int n=slot(id),d=district(id);
        if((n==11 || n==14) && (mix(key+unsigned(d)*197u)&1))return roomId(d,n==11?14:11);
        return branchRoom(id);
    }
    const std::vector<Vec3>& stageCrossroadPath(int id)const{static const std::vector<Vec3> empty;
        const auto it=crossPaths.find(id);return it!=crossPaths.end()?it->second:empty;}
    int crossroadDoor(int id)const{auto it=crossLinks.find(id);return it==crossLinks.end()?-1:it->second;}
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
        const auto target=origin+(routes[current].back()-origin)*active.platform->riderFraction;
        return spin({target.x-stage.x,0,target.z-stage.z});
    }
    // Invert the walking translation for physical gallery distance measurements.
    Vec3 galleryStageDelta(Vec3 chartDelta)const{
        const auto v=iron::rotate(iron::angles(-yaw()),chartDelta);
        return {v.x/(gainX*routeGainX),v.y,v.z/(gainZ*routeGainZ)};
    }
    bool expandedFootprint() const{return expanded;}
    float yaw() const{return movingBay()?platformYaw:turn*iron::pi*.5f;}
    Vec3 translation() const{return offset;}
    const HazardState& hazardMotion()const{return hazardState;}
    bool hazardHit()const{return hazardTriggered;}
    Vec3 boundedTrackedPosition(Vec3 stage) const {auto p=bound(stage);p.y=stage.y;return p;}
    Vec3 world(Vec3 stage) const{return offset+spin(stage);}
    hands::Pose world(hands::Pose stage) const{
        return {world(stage.p),iron::compose(iron::angles(yaw()),stage.q)};
    }

    // Bind the player's current physical station to the station where the
    // encounter suspended navigation. Keep the edges of the STAGE rectangle
    // fixed, so either end of a narrow aisle remains reachable afterwards.
    void resumeWalking(Vec3 stageHead){
        if(!previous)return;
        const Vec3 shift{previous->x-stageHead.x,0,previous->z-stageHead.z};
        if(std::abs(shift.x)+std::abs(shift.z)<.0001f)returnAnchor.reset();
        else returnAnchor=ReturnAnchor{stageHead,shift,stageHead};
    }
    bool step(Vec3 stageHead,float dt=0,bool allowCrossing=true,const std::array<hands::Input,2>& trackedHands={}){
        if(!std::isfinite(stageHead.x)||!std::isfinite(stageHead.y)||!std::isfinite(stageHead.z)){
            returnAnchor.reset();interrupt();return false;
        }
        if(!returnAnchor)return stepChart(stageHead,dt,allowCrossing,trackedHands);
        auto& anchor=*returnAnchor;
        auto axis=[](float real,float from,float last,float& shift,float halfSpan){
            auto weight=[&](float p){
                const float remaining=p<from?halfSpan+from:halfSpan-from;
                return 1.f-std::clamp(std::abs(p-from)/std::max(.001f,remaining),0.f,1.f);
            };
            const float w=weight(real);
            const float travel=real-last+(w-weight(last))*shift;
            // Release only a fraction of this axis's charted step so returning
            // from near a boundary cannot ever reverse the walking direction.
            const float release=.35f*std::abs(travel);
            shift-=std::clamp(shift,-release,release);
            return real+w*shift;
        };
        auto chartHead=stageHead;
        chartHead.x=axis(stageHead.x,anchor.actual.x,anchor.last.x,anchor.shift.x,area.width*.5f);
        chartHead.z=axis(stageHead.z,anchor.actual.z,anchor.last.z,anchor.shift.z,area.depth*.5f);
        anchor.last=stageHead;
        if(std::abs(anchor.shift.x)+std::abs(anchor.shift.z)<.0001f)returnAnchor.reset();
        const bool crossed=stepChart(chartHead,dt,allowCrossing,trackedHands);
        // Keep stereo separation and reach rigid around the actual tracked
        // head while the walking chart absorbs the change of station.
        offset=offset+spin(chartHead-stageHead);
        return crossed;
    }
private:
    struct ReturnAnchor {Vec3 actual,shift,last;};
    std::optional<ReturnAnchor> returnAnchor;
    bool stepChart(Vec3 stageHead,float dt,bool allowCrossing,const std::array<hands::Input,2>& trackedHands){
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
            const Vec3 deckStation=origin+(routes[current].back()-origin)*deck->riderFraction;
            const auto along=iron::unit(routes[current].back()-origin);
            const Vec3 across{-along.z,0,along.x};
            const float sideSpan=deck->sideways?deck->halfLength:deck->halfWidth;
            const float stageScale=std::hypot(across.x*gainX,across.z*gainZ);
            const bool joined=std::abs(chordFraction(stageHead)-deck->riderFraction)*physicalLength<.045f &&
                std::abs(iron::dot(stageHead-deckStation,across))*stageScale<=sideSpan+.025f;
            deck->waitingForRider=!allowCrossing || !joined;
            previous.reset();canAdvance=canRetreat=false;
            if(deck->waitingForRider){
                const auto rotated=spin(stageHead);
                offset={feet.x-rotated.x,feet.y,feet.z-rotated.z};
                return false;
            }
        }
        if(auto& deck=active.platform;deck && allowCrossing){
            // The bay's floor mesh contains a sump beneath the moving deck.
            // Do not let a tracked path outside its width advance the ferry
            // through that void. A rider who steps off must return to the last
            // supported station before motion resumes, including in reverse.
            const float t=std::clamp(chordFraction(stage),0.f,1.f);
            const float dock=deck->sideways?.20f:
                std::clamp(-deck->start.z/virtualSpan,0.f,.49f);
            const float lo=std::min(t,deck->riderFraction),hi=std::max(t,deck->riderFraction);
            const bool overSump=hi>dock+seamTolerance && lo<1.f-dock-seamTolerance;
            const Vec3 v{(stage.x-origin.x)*gainX,0,(stage.z-origin.z)*gainZ};
            const float lateral=v.x*trackedAxis.z-v.z*trackedAxis.x;
            const float span=deck->sideways?deck->halfLength:deck->halfWidth;
            if(overSump && std::abs(lateral)>span+seamTolerance){
                deck->waitingForRider=true;
                previous=stageHead;canAdvance=canRetreat=false;
                const auto rotated=spin(stageHead);
                offset={feet.x-rotated.x,feet.y,feet.z-rotated.z};
                return false;
            }
        }
        bool changed=false;
        Vec3 oldFeet=feet;
        const bool acquiring=!previous;
        auto obstacleTarget=[&](Vec3 desired){
            const float tick=allowCrossing?dt:0.f;
            if(active.obstacle.kind==BodyMove::Ladder){
                // The same ladder plane can intersect several folded aisles.
                // Only its own landing accepts grabs and constrains movement.
                const float station=active.routeStation(active.obstacle.center);
                const float from=active.routeStation(feet)-station,to=active.routeStation(desired)-station;
                if(std::min(from,to)>.70f || std::max(from,to)<-.70f){
                    body.leaveLadder();
                    return desired;
                }
            }
            if(active.obstacle.kind!=BodyMove::Ladder)
                return body.step(active.obstacle,feet,desired,stageHead.y,tick,trackedHands);
            auto inputs=trackedHands;
            for(auto& hand:inputs){
                if(hand.grip)hand.grip=world(*hand.grip);
                for(auto& joint:hand.optical)if(joint.positionValid)joint.pose.p=world(joint.pose.p);
            }
            return body.step(active.obstacle,feet,desired,stageHead.y,tick,inputs);
        };
        if(!previous) {
            if(active.obstacle.kind==BodyMove::Walk && !active.walkable(next) && !(active.carrier && active.carrier->aboard)) {
                build(next);markWalkingTurns();++version;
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
            const auto sweepTo=active.obstacle.kind==BodyMove::Ladder?rawNext+(next-chart(stage)):rawNext;
            // Recomputing a constrained body position after a chart handoff
            // must not count as a new step across the reciprocal threshold.
            const Vec3 trackedDelta{stageHead.x-previous->x,0,stageHead.z-previous->z};
            const bool walking=iron::length(trackedDelta)>.00001f;
            const bool forward=allowCrossing&&walking&&body.allowsExit(active.obstacle)&&floorExit&&canAdvance&&crossed(active.exit,sweepFrom,sweepTo,1,stageHead.y);
            const bool reverse=allowCrossing&&walking&&body.allowsEntry(active.obstacle)&&floorEntry&&canRetreat&&crossed(active.entry,sweepFrom,sweepTo,-1,stageHead.y);
            const bool branch=allowCrossing && walking && canBranch && active.branch && crossed(*active.branch,rawOld,rawNext,1,stageHead.y);
            const bool cross=allowCrossing && walking && canCrossroad && active.crossroad && crossed(*active.crossroad,rawOld,rawNext,1,stageHead.y);
            const int target=cross?active.crossroad->destination:forward?nextRoom(current):reverse?previousRoom(current):branch?active.branch->destination:-1;
            if(target>=0){
                finished=false;
                // The receiving end, rather than the source port's label,
                // determines which end of its main route we enter.
                load(target,nextRoom(target)==current);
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
            feet.y=deck->center.y;
            if(deck->sideways)
                feet.z=std::clamp(feet.z,deck->center.z-width,deck->center.z+width);
            else feet.x=std::clamp(feet.x,-width,width);
        }
        if(active.carrier)ride(oldFeet,next,dt,acquiring||changed);
        // Only arm a door from its approach side. Resting on the threshold,
        // looking around or reversing head orientation does not retrigger it.
        const float band=std::min(.08f,active.halfWidth*.44f);
        auto approachBand=[&](const std::vector<Vec3>& path,bool front){
            if(path.size()<2)return band;
            const auto delta=front?path[1]-path.front():path.back()-path[path.size()-2];
            return std::min(band,iron::length(delta)*.25f);
        };
        if(iron::dot(feet-active.exit.center,active.exit.forward)<-approachBand(active.path,false))canAdvance=true;
        if(iron::dot(feet-active.entry.center,active.entry.forward)>approachBand(active.path,true))canRetreat=true;
        if(active.crossroad && iron::dot(feet-active.crossroad->center,active.crossroad->forward)<-approachBand(active.crossroadPath,false))canCrossroad=true;
        if(active.branch && iron::dot(feet-active.branch->center,active.branch->forward)<-approachBand(active.branchPath,false))canBranch=true;
        hazardTriggered=false;
        if(active.hazard && dt>0){
            const auto before=previous?chart(bound(*previous)):feet;
            const Vec3 physical=previous?Vec3{stageHead.x-previous->x,0,stageHead.z-previous->z}:Vec3{};
            hazardTriggered=hazardState.step(*active.hazard,before,feet,dt,iron::length(physical)/dt);
        }else if(!active.hazard)hazardState.reset();
        previous=stageHead;
        // Apply walking gain through the shared origin. Eye separation, hand reach
        // and every other offset from this tracked head stay at physical scale.
        auto rotated=spin(stageHead);
        const float rideHeight=active.obstacle.kind==BodyMove::Ladder?body.lift:feet.y;
        offset={feet.x-rotated.x,rideHeight+body.jumpOffset+std::max(0.f,.045f-stageHead.y),feet.z-rotated.z};
        if(active.hazard){
            if(hazardState.carry!=0){
                // Resolve the deck's lateral motion against this chart before
                // sampling support height, including at a ramp or aisle edge.
                const auto carried=active.walk(feet,feet+active.hazard->right()*hazardState.carry);
                offset=offset+(carried-feet);
            }
            offset.y-=hazardState.drop;
        }
        return changed;
    }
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
    HazardState hazardState{};
    bool hazardTriggered=false;
    std::optional<Vec3> previous;
    WingCounts counts{};
    std::array<float,16> galleryWidths{};
    std::array<bool,16> cloisters{},beveledCorners{};
    std::vector<std::vector<Vec3>> routes=std::vector<std::vector<Vec3>>(landmarkCount),spurs=routes;
    std::map<int,std::vector<Vec3>> crossPaths;
    std::map<int,int> crossLinks,extraSides,annexParent,annexExit,streetNext,streetBack;
    bool canCrossroad=false;
    DungeonRoom active;
    BodyTraversal body;

    // Scale each wing as one piece. Both the curved floor and its collision
    // strip widen together, leaving the path on the surveyed floor unchanged.
    float galleryScale(int wing)const{
        const float shortSpan=std::min(visual.width,visual.depth)-2*margin;
        return std::max({1.f,4.8f/shortSpan,1.20f/galleryWidths[wing]});
    }
    float aisleLength(int id)const{
        const auto& path=routes[id];
        const auto delta=path.back()-path.front();
        const float length=std::hypot(delta.x*gainX,delta.z*gainZ)*galleryScale((id-landmarkCount)%16);
        return residentRoom(id)?std::max(length,residentAisleLength):length;
    }
    bool grandBay(int id)const{
        const int n=slot(id);
        return (junction(id) && (sideDoor(id)>=0 || crossroadDoor(id)>=0)) || isAnnex(id) || (id<landmarkCount && id!=8 && !platformRoom(id) && n!=4 && n!=7 && n!=12 && n!=15);
    }
    bool movingBay()const{return platformRoom(current);}
    bool sideFerry()const{return slot(current)==13 || (slot(current)==2 && ((district(current)+key)%2)==0);}
    // Start distance of the current straight aisle in a folded cloister.
    // X and Z remain metres, independent of the headset's tracking origin.
    static constexpr float residentAisleLength=4.8f;
    float aisleStation=0;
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
        if(deck.stairWheel){
            // The tread chain lifts the rider over its axle and lays flat at both docks.
            const float rise=std::sin(iron::pi*deck.progress);
            deck.center.y+=.74f*rise*rise;
        }
    }
    float chordFraction(Vec3 stage)const{
        const Vec3 v{(stage.x-origin.x)*gainX,0,(stage.z-origin.z)*gainZ};
        if(stage.x==routes[current].back().x && stage.z==routes[current].back().z)return 1;
        return iron::dot(v,trackedAxis)/trackedSpan;
    }
    Vec3 chart(Vec3 stage) const{
        const Vec3 v{(stage.x-origin.x)*gainX,0,(stage.z-origin.z)*gainZ};
        if(!movingBay())return spin({v.x*routeGainX,0,v.z*routeGainZ})+Vec3{0,0,-aisleStation};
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
        const float progress=b-a;
        Vec3 travel=next-old;travel.y=0;
        if(a>=0 || b< -seamTolerance || progress<1e-6f || progress<iron::length(travel)*.01f)return false;
        auto at=old+(next-old)*std::clamp(-a/progress,0.f,1.f);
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
        std::array<int,4> unusedGate;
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
        // Match the fourth mouth of two junctions at the same tracked position.
        for(int d=0;d<8;++d){
            unusedGate.fill(-1);
            for(int n:{1,3,6,8}){
                const int id=roomId(d,n),i=d*10+n;
                int gate=0;
                while(gate==mainGate(i) || gate==mainGate(i+1) || gate==branchGate(i))++gate;
                if(unusedGate[gate]<0){unusedGate[gate]=id;continue;}
                const int other=unusedGate[gate];unusedGate[gate]=-1;
                crossLinks[id]=other;crossLinks[other]=id;
                crossPaths[id]=crossPaths[other]={{},port(gate)};
            }
        }
    }
    void generate(){
        crossLinks.clear();crossPaths.clear();extraSides.clear();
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
                    // The fourth portal is opposite the branch, beyond the far
                    // wall of the ambulatory. Both rooms end at the same port.
                    const float outer=1.f+std::min(.16f,width*.4f)/longitudinal;
                    crossPaths[id]={point(.47f,sign*reach),point(.47f,sign*outer)};
                    crossLinks[id]=roomId(d,n==1?3:n==3?1:n==6?8:6);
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
            // On a roomy stage, arrive through the rotunda and leave by the
            // straight processional hall wound around its physical perimeter.
            const bool processional=(wing%2)==1 && shortAxis>=2.8f;
            const float adjustedRadius=radius-connectorLead()*std::max(gainX,gainZ);
            const float availableInner=adjustedRadius*.996f-aisle;
            const bool circular=radius>=1.5f*aisle && !processional &&
                iron::pi*availableInner/std::max(gainX,gainZ)>=75.f/(maxPasses-2);
            const float cornerClearance=std::min({.18f,aisle,.12f*shortAxis});
            const float inset=margin+cornerClearance;
            const float rx=(visual.width*.5f-inset)/gainX,rz=(visual.depth*.5f-inset)/gainZ;
            // Each complete lap crosses both X planes, then crosses them in
            // the same order on the next lap. The Z crossings alternate too.
            // Over L laps each axis accumulates at least (2L-1) full spans.
            // The norm of those two totals bounds total horizontal walking
            // from below, even when every corner is cut at the inside jamb.
            const float diagonal=2*std::hypot(rx,rz);
            const float oldX=(visual.width*.5f-margin-aisle)/gainX,oldZ=(visual.depth*.5f-margin-aisle)/gainZ;
            const float oldDiagonal=2*std::hypot(oldX,oldZ);
            const bool hadCircuit=oldX>0 && oldZ>0 && 2+4*std::ceil((75./oldDiagonal+1)*.5)<=maxPasses;
            const double oldLength=hadCircuit?4*(oldX+oldZ)*std::ceil((75./oldDiagonal+1)*.5):0.;
            const int laps=diagonal>0 && rx>0 && rz>0?int(std::max({2.,std::ceil((75.0/double(diagonal)+1)*.5),
                std::ceil(oldLength/(4*(rx+rz)))})):0;
            const bool cloister=!circular && laps>0 && 2+4*laps<=maxPasses;
            galleryWidths[wing]=circular || cloister?aisle:width;
            cloisters[wing]=cloister;
            const bool acrossX=std::abs(gate.x)>std::abs(gate.z);
            const float alongGain=acrossX?gainX:gainZ;
            const int arcSteps=std::clamp(int(std::ceil(iron::pi*radius/.35f)),18,144);
            // An unbroken polygonal island excludes this entire inner disk.
            // A half lap outside it sweeps pi radians, even at the inner rail.
            const float inside=adjustedRadius*std::cos(iron::pi/(2*arcSteps))-aisle;
            const float span=circular?std::max(2*(adjustedRadius-aisle)/alongGain,
                iron::pi*inside/std::max(gainX,gainZ)):2*(iron::length(gate)-connectorLead());
            // Adapter galleries do not contribute to the distance guarantee.
            const int pairs=std::max(4,int(std::ceil(37.5/double(span))));
            // Cutting the corner moves its gate inward. Reserve one extra lap
            // per four before beveling, so the shorter walk still spans a floor.
            const int turningLaps=laps+(laps+3)/4;
            beveledCorners[wing]=cloister && 2+4*turningLaps<=maxPasses;
            counts[wing]=std::max(counts[wing],cloister?2+4*(beveledCorners[wing]?turningLaps:laps):2+2*pairs);
            if(counts[wing]>maxPasses)throw std::logic_error("Passage ID bank exhausted");
            const int last=passage(wing,counts[wing]-1);
            if(last>=int(routes.size())){routes.resize(last+1);spurs.resize(last+1);}
            const Vec3 axis=iron::unit(anchor);
            const Vec3 side=Vec3{-axis.z,0,axis.x}*((mix(key+wing)&1u)?1.f:-1.f);
            auto stage=[&](Vec3 v){return Vec3{v.x/gainX,0,v.z/gainZ};};
            if(cloister){
                generateCloister(wing,landmarkGate,rx,rz,cornerClearance);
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
    // Add a four-way crossing between the main ward and one of its old side loops.
    // Each doorway meets its reciprocal at the same tracked position. Peripheral
    // closets never bypass the mandatory walking wings.
    void generateAnnexes(){
        // Boundary refreshes can rebuild the same seed with different gallery counts.
        for(auto it=crossLinks.begin();it!=crossLinks.end();){
            if(junction(it->first) || junction(it->second)){
                crossPaths.erase(it->first);it=crossLinks.erase(it);
            }else ++it;
        }
        routes.resize(annex(7,4)+1);spurs.resize(routes.size());
        for(const auto& [room,parent]:annexParent){
            crossLinks.erase(parent);crossPaths.erase(parent);
        }
        for(const auto& [hub,side]:annexExit){crossLinks.erase(side);crossPaths.erase(side);}
        extraSides.clear();annexParent.clear();annexExit.clear();
        const float x=(visual.width*.5f-margin)/gainX,z=(visual.depth*.5f-margin)/gainZ;
        const std::array<Vec3,4> ports{{{x,0,0},{0,0,z},{-x,0,0},{0,0,-z}}};
        // Select a free face by separation from the existing thresholds.
        auto throat=[&](int host,int excluded){
            const auto& way=routes[host];
            int chosen=-1;float best=-1;
            for(int face=0;face<4;++face){
                if(face==excluded)continue;
                const auto p=ports[face];
                float score=std::min(iron::length(p-way.front()),iron::length(p-way.back()));
                if(!spurs[host].empty())score=std::min(score,iron::length(p-spurs[host].back()));
                if(score>best){chosen=face;best=score;}
            }
            return chosen;
        };
        auto connect=[&](int host,int room,int face){
            // Grand bays include their centre even when their authored centreline
            // follows the perimeter. Gallery branches begin on the main aisle.
            auto start=Vec3{};
            if(gallery(host)){
                const auto& way=routes[host];
                start=(way.front()+way.back())*.5f;
            }
            // A straight spur perpendicular to the face leaves the entire throat open.
            const auto end=ports[face];
            if(face%2==0)start.z=end.z;else start.x=end.x;
            crossPaths[host]={start,end};crossLinks[host]=room;
        };
        for(int d=0;d<8;++d){
            const int hub=annex(d,0),relic=reliquary(d),vault=annex(d,2);
            const int ward=roomId(d,5),side=roomId(d,(mix(key+unsigned(d)*53u)&1)?11:14);
            const int exit=throat(side,-1),entry=throat(ward,exit);
            connect(ward,hub,entry);connect(side,hub,exit);
            routes[hub]={ports[entry],{},ports[exit]};annexParent[hub]=ward;annexExit[hub]=side;
            int free=-1;
            for(int f=0;f<4;++f)if(f!=entry && f!=exit){
                if(free<0){free=f;continue;}
                spurs[hub]={{},ports[free]};extraSides[hub]=relic;
                connect(hub,vault,f);
                for(auto [id,face]:{std::pair{relic,free},std::pair{vault,f}}){
                    routes[id]={ports[face],{},ports[(face+2)%4]};annexParent[id]=hub;
                }
            }
            for(int w=0;w<2;++w){
                const int wing=2*d+w;
                int host=roomId(d,w?9:0);
                // On a cloister an early side chapel opens along its inner wall.
                // Other gallery types retain the uninterrupted swept walking surface.
                if(cloisters[wing])host=passage(wing,3);
                if(host==8)host=roomId(d,11)==side?roomId(d,14):roomId(d,11); // Preserve the pump lift.
                int face=throat(host,-1);
                if(gallery(host)){
                    const auto mid=(routes[host].front()+routes[host].back())*.5f;
                    const auto delta=routes[host].back()-routes[host].front();
                    face=std::abs(delta.x)>std::abs(delta.z)?(mid.z>0?3:1):(mid.x>0?2:0);
                }
                const int end=annex(d,3+w);
                connect(host,end,face);
                routes[end]={ports[face],{},ports[(face+2)%4]};annexParent[end]=host;
            }
        }
    }
    void generateStreets(){
        // Insert a junction at the first threshold and at frequent intervals
        // thereafter. Door centres are shared in tracking space in both directions.
        // The outer street crosses every intervening physical gate as well, so
        // an alternate route cannot collapse a floor's walking distance.
        streetNext.clear();streetBack.clear();
        routes.resize(addressLimit);spurs.resize(addressLimit);
        const float x=(visual.width*.5f-margin)/gainX,z=(visual.depth*.5f-margin)/gainZ;
        const std::array<Vec3,4> ports{{{x,0,0},{0,0,z},{-x,0,0},{0,0,-z}}};
        auto faceOf=[&](Vec3 p){return std::abs(p.x/x)>std::abs(p.z/z)?(p.x>0?0:2):(p.z>0?1:3);};
        auto lane=[&](Vec3 a,int entry,Vec3 b,int exit){
            std::vector<Vec3> path{a};
            auto append=[&](Vec3 p){if(length(p-path.back())>.001f)path.push_back(p);};
            append(entry%2?Vec3{a.x,0,0}:Vec3{0,0,a.z});append({});
            append(exit%2?Vec3{b.x,0,0}:Vec3{0,0,b.z});append(b);
            return path;
        };
        for(int wing=0;wing<16;++wing){
            int previous=-1;
            for(int group=0;;++group){
                const int n=group==1?7:4*group;
                if(n+1>=counts[wing])break;
                const int host=passage(wing,n),next=host+16;
                const int four=junctionRoom(wing,group,0),merge=four+1,detour=four+2,outer=four+3;
                const Vec3 anchor=routes[host].back();
                const int in=faceOf(anchor),straight=(in+2)%4;
                int left=(in+((mix(key+host)&1)?1:3))%4,right=(left+2)%4;
                const int foyer=roomId(wing/2,0);
                int foyerDoor=-1;
                if(group==0 && wing%2==0 && crossroadDoor(foyer)<0){
                    const auto& path=routes[foyer];
                    float best=-1;
                    for(int f=0;f<4;++f)if(f!=in){
                        const float d=std::min(length(ports[f]-path.front()),length(ports[f]-path.back()));
                        if(d>best){foyerDoor=f;best=d;}
                    }
                    if(foyerDoor==right)std::swap(left,right);
                }
                routes[four]=lane(anchor,in,ports[straight],straight);
                routes[merge]=lane(ports[straight],straight,anchor,in);
                routes[detour]=lane(ports[left],left,ports[right],right);
                routes[outer]=lane(ports[right],right,anchor,in);
                spurs[four]={{},ports[left]};extraSides[four]=detour;
                crossPaths[four]={{},ports[right]};crossLinks[four]=outer;
                spurs[merge]={{},ports[right]};extraSides[merge]=detour;
                streetNext[host]=four;streetBack[four]=host;
                streetNext[four]=merge;streetBack[merge]=four;
                streetNext[merge]=next;streetBack[next]=merge;
                streetBack[detour]=four;streetNext[detour]=merge;
                streetBack[outer]=four;streetNext[outer]=-1;
                if(group%2 && previous>=0){
                    const int priorHost=primaryPassage(previous);
                    int predecessor=previous;
                    for(int i=ordinal(priorHost)+1;i<=n;++i){
                        const int id=parallelRoom(wing,i);
                        routes[id]=routes[passage(wing,i)];
                        streetNext[predecessor]=id;streetBack[id]=predecessor;
                        predecessor=id;
                    }
                    std::reverse(routes[outer].begin(),routes[outer].end());
                    streetNext[predecessor]=outer;streetBack[outer]=predecessor;streetNext[outer]=four;
                }
                if(foyerDoor>=0){
                    crossLinks[foyer]=outer;crossPaths[foyer]={{},ports[foyerDoor]};
                    extraSides[outer]=foyer;spurs[outer]={{},ports[foyerDoor]};
                }
                if(group%2==0 && (group==0?7:4*(group+1))+1>=counts[wing]){
                    crossPaths[detour]={{},ports[straight]};crossLinks[detour]=outer;
                    routes[outer]=lane(ports[right],right,ports[straight],straight);
                    streetNext[outer]=detour;
                }
                previous=outer;
            }
        }
    }
    void shapeWalkingAisles(){
        // Turn inward around a pier, then return to the original aisle.
        // Both ends keep their shared physical position and approach tangent.
        for(int wing=0;wing<16;++wing){
            if(!cloisters[wing])continue;
            // Split a bevel across two adjoining aisles. The walker turns
            // before the portal and finishes the bend after crossing it;
            // the two sides of the actual seam have an identical tangent.
            for(int n=5;beveledCorners[wing] && n+2<counts[wing];++n){
                const int a=passage(wing,n),b=passage(wing,n+1);
                auto plain=[&](int id){
                    const int beat=ordinal(primaryPassage(id))%16;
                    return containsRoom(id) && routes[id].size()==2 && !residentRoom(id) &&
                        sideDoor(id)<0 && crossroadDoor(id)<0 && beat!=2 && beat!=5 && beat!=6 && beat!=8;
                };
                if(nextRoom(a)!=b || previousRoom(b)!=a || !plain(a) || !plain(b))continue;
                const int outerA=parallelRoom(wing,n),outerB=parallelRoom(wing,n+1);
                const bool outer=containsRoom(outerA) || containsRoom(outerB);
                if(outer && (!plain(outerA) || !plain(outerB) || nextRoom(outerA)!=outerB))continue;
                const Vec3 start=routes[a].front(),corner=routes[a].back(),end=routes[b].back();
                const Vec3 before=corner-start,after=end-corner;
                const float cut=.42f*std::min(length(before),length(after));
                if(cut<.71f*galleryWidths[wing] || std::abs(iron::dot(iron::unit(before),iron::unit(after)))>.01f)continue;
                const auto left=corner-iron::unit(before)*cut,right=corner+iron::unit(after)*cut;
                const auto seam=(left+right)*.5f;
                routes[a]={start,left,seam};routes[b]={seam,right,end};
                if(outer){routes[outerA]=routes[a];routes[outerB]=routes[b];}
            }
            for(int n=2;n+1<counts[wing];++n){
                if(n%16!=9 && n%16!=12)continue;
                for(int id:{passage(wing,n),parallelRoom(wing,n)}){
                    if(!containsRoom(id) || residentRoom(id) || sideDoor(id)>=0 || crossroadDoor(id)>=0)continue;
                    auto& path=routes[id];
                    if(path.size()!=2)continue;
                    const Vec3 a=path.front(),b=path.back(),span=b-a;
                    const bool alongX=std::abs(span.x)>std::abs(span.z);
                    const float edge=alongX?a.z:a.x;
                    const float alongGain=alongX?gainX:gainZ,acrossGain=alongX?gainZ:gainX;
                    const float run=length(span)*alongGain;
                    // At each bend the inside wall loses h*tan(angle/2).
                    // Both mitres must fit the central 16% landing, including
                    // on a narrow, expanded playspace.
                    const float bend=std::min({std::abs(edge)*.7f,run*.19f/acrossGain,
                        .028f*run*run/(galleryWidths[wing]*acrossGain)});
                    if(bend<.05f)continue;
                    Vec3 inward=alongX?Vec3{0,0,1}:Vec3{1,0,0};
                    inward=inward*(edge>0?-bend:bend);
                    path={a,a+span*.18f,a+span*.42f+inward,
                          a+span*.58f+inward,a+span*.82f,b};
                }
            }
        }
    }
    // Tangents in tracked space describe what the walker actually does.
    // The virtual corridor beyond a folding doorway may face anywhere.
    Vec3 approachTo(int id,int neighbour)const{
        const auto& path=stagePath(id);
        if(previousRoom(id)==neighbour)return iron::unit(path.front()-path[1]);
        const auto& arm=sideDoor(id)==neighbour?stageBranchPath(id):
                        crossroadDoor(id)==neighbour?stageCrossroadPath(id):path;
        return iron::unit(arm.back()-arm[arm.size()-2]);
    }
    // Give the two ends of every reciprocal doorway one shared tracked-space
    // plane and a short collinear approach on each side. Any redirection then
    // happens on the room floor, where it is visible and physically walked.
    std::map<int,float> trackedGateLimit;
    void repairRetracedAisles(){
        trackedGateLimit.clear();
        const float bx=area.width*.5f-margin/gainX,bz=area.depth*.5f-margin/gainZ;
        for(int id=0;id<int(routes.size());++id){
            if(!containsRoom(id) || platformRoom(id))continue;
            auto& main=routes[id];auto& branch=spurs[id];
            const auto cross=crossPaths.find(id);
            std::vector<routing::Path*> aisles{&main};
            if(branch.size()>1)aisles.push_back(&branch);
            if(cross!=crossPaths.end() && cross->second.size()>1)aisles.push_back(&cross->second);
            std::vector<routing::Aperture> doors;
            auto door=[&](Vec3 center,Vec3 next){
                const auto d=iron::unit(next-center);
                doors.push_back({center,{-d.z,0,d.x}});
            };
            if(previousRoom(id)>=0)door(main.front(),main[1]);
            if(nextRoom(id)>=0)door(main.back(),main[main.size()-2]);
            for(size_t i=1;i<aisles.size();++i){
                const auto& p=*aisles[i];door(p.back(),p[p.size()-2]);
            }
            for(auto p:aisles)routing::repair(*p,bx,bz);
            const float maxRadius=junction(id)?1.20f:width;
            if(std::all_of(aisles.begin(),aisles.end(),[&](auto p){return routing::clearsDoors(*p,doors,maxRadius);}))continue;
            const float nominal=std::min(.24f,.38f*std::min(bx,bz));
            for(float scale:{1.f,.7f,.45f,.25f}){
                const float radius=nominal*scale;
                bool clear=true;
                for(auto p:aisles)if(!routing::repair(*p,bx,bz,doors,radius))clear=false;
                trackedGateLimit[id]=radius;
                if(clear)break;
            }
        }
    }
    float connectorLead()const{
        const float halfSpan=std::min(area.width*.5f-margin/gainX,area.depth*.5f-margin/gainZ);
        return std::min(.15f,halfSpan*.22f);
    }
    void alignSeams(){
        struct End {std::vector<Vec3>* path;bool front;};
        auto endpoint=[&](int id,int neighbour)->std::optional<End>{
            if(!containsRoom(id))return {};
            if(previousRoom(id)==neighbour)return End{&routes[id],true};
            if(nextRoom(id)==neighbour)return End{&routes[id],false};
            if(sideDoor(id)==neighbour && spurs[id].size()>=2)return End{&spurs[id],false};
            if(crossroadDoor(id)==neighbour){auto it=crossPaths.find(id);if(it!=crossPaths.end() && it->second.size()>=2)return End{&it->second,false};}
            return {};
        };
        const float bx=area.width*.5f-margin/gainX,bz=area.depth*.5f-margin/gainZ;
        const float leg=connectorLead();
        if(leg<=.015f)return;
        // A platform's control mapping follows its straight tracked chord.
        // Reserve a real landing beyond each endpoint before fitting the
        // neighbouring walking rooms; never dogleg the platform rail itself.
        for(int id=0;id<int(routes.size());++id){
            if(!containsRoom(id) || !platformRoom(id))continue;
            auto& path=routes[id];
            const auto start=path.front(),end=path.back(),delta=end-start;
            const float span=iron::length(delta);
            if(span<=.05f)continue;
            const float inset=std::min(leg*2.f,span*.20f);
            const auto a=start+delta*(inset/span),b=end-delta*(inset/span);
            // The ferry chart changes direction exactly at 20% and 80% of
            // the tracked chord. Keep those breakpoints in the rendered and
            // collision centerline rather than cutting diagonally across a
            // board-to-deck corner.
            constexpr float station[]{0.f,.20f,.50f,.80f,1.f};
            for(size_t i=0;i<path.size();++i){
                const float t=path.size()==5?station[i]:float(i)/float(path.size()-1);
                path[i]=a+(b-a)*t;
            }
        }
        auto point=[](const End& e){return e.front?e.path->front():e.path->back();};
        auto outward=[](const End& e){const auto& p=*e.path;return e.front?p.front()-p[1]:p.back()-p[p.size()-2];};
        auto place=[&](End e,Vec3 gate,Vec3 inside){
            auto& path=*e.path;
            const Vec3 next=e.front?path[1]:path[path.size()-2];
            const auto incoming=inside-gate,remaining=next-inside;
            Vec3 offset{};
            // A connector followed by the old reverse leg would be a cusp.
            // Give the walker a distinct parallel lane and two visible bends.
            if(iron::length(remaining)>.001f &&
               iron::dot(iron::unit(incoming),iron::unit(remaining))<-.84f){
                const Vec3 side{-incoming.z,0,incoming.x};
                const auto unit=iron::unit(side);
                auto room=[&](Vec3 v){
                    float available=1e6f;
                    if(v.x>0)available=std::min(available,std::min(bx-inside.x,bx-next.x)/v.x);
                    if(v.x<0)available=std::min(available,std::min(bx+inside.x,bx+next.x)/-v.x);
                    if(v.z>0)available=std::min(available,std::min(bz-inside.z,bz-next.z)/v.z);
                    if(v.z<0)available=std::min(available,std::min(bz+inside.z,bz+next.z)/-v.z);
                    return std::max(0.f,available);
                };
                const float plus=room(unit),minus=room(unit*-1.f);
                const auto chosen=plus>=minus?unit:unit*-1.f;
                const float clearance=std::max(plus,minus);
                if(clearance>.015f)offset=chosen*std::min(.20f,clearance*.8f);
            }
            if(e.front){
                path.front()=gate;
                auto at=path.begin()+1;
                at=path.insert(at,inside);++at;
                if(iron::length(offset)>.001f){at=path.insert(at,inside+offset);++at;path.insert(at,next+offset);}
            }else{
                path.back()=gate;
                auto at=path.end()-1;
                if(iron::length(offset)>.001f){at=path.insert(at,next+offset);++at;at=path.insert(at,inside+offset);++at;}
                path.insert(at,inside);
            }
        };
        std::set<std::pair<int,int>> visited;
        for(int id=0;id<int(routes.size());++id){
            if(!containsRoom(id))continue;
            const int neighbours[]{previousRoom(id),nextRoom(id),sideDoor(id),crossroadDoor(id)};
            for(int other:neighbours){
                if(other<0 || other==id || !containsRoom(other))continue;
                const auto edge=std::minmax(id,other);
                if(!visited.emplace(edge.first,edge.second).second)continue;
                auto a=endpoint(id,other),b=endpoint(other,id);
                if(!a || !b)continue;
                const auto av=outward(*a),bv=outward(*b);
                const auto an=iron::unit(av),bn=iron::unit(bv);
                const bool aPlatform=platformRoom(id) && a->path==&routes[id];
                const bool bPlatform=platformRoom(other) && b->path==&routes[other];
                const bool ladderExit=(!a->front && a->path==&routes[id] &&
                    BodyObstacle::moveFor(key,district(id),slot(id))==BodyMove::Ladder) ||
                    (!b->front && b->path==&routes[other] &&
                    BodyObstacle::moveFor(key,district(other),slot(other))==BodyMove::Ladder);
                // A climber needs tracked distance after reaching the top to
                // walk through the exit. Reserve it in the actual straight
                // landing, rather than moving the player automatically.
                const float landing=ladderExit && !aPlatform && !bPlatform
                    ? std::max(leg,std::min(.35f,std::min(bx,bz)*.45f)) : leg;
                if(!ladderExit && iron::length(point(*a)-point(*b))<.001f && iron::dot(an,bn)<-.999f)continue;
                if(aPlatform && !bPlatform){
                    const auto gate=point(*a),direction=iron::unit(av);
                    place(*b,gate,gate+direction*leg);continue;
                }
                if(bPlatform && !aPlatform){
                    const auto gate=point(*b),direction=iron::unit(bv);
                    place(*a,gate,gate+direction*leg);continue;
                }
                // Keep the original departure direction, moved far enough
                // inside the tracked rectangle to walk through the seam.
                Vec3 direction=std::abs(av.x)>std::abs(av.z)?Vec3{av.x>=0?1.f:-1.f,0,0}:Vec3{0,0,av.z>=0?1.f:-1.f};
                auto gate=(point(*a)+point(*b))*.5f;
                gate.x=std::clamp(gate.x,-bx+landing,bx-landing);
                gate.z=std::clamp(gate.z,-bz+landing,bz-landing);
                place(*a,gate,gate-direction*landing);
                place(*b,gate,gate+direction*landing);
            }
        }
    }
    void removeCusps(){
        const float bx=area.width*.5f-margin/gainX,bz=area.depth*.5f-margin/gainZ;
        auto round=[&](std::vector<Vec3>& path){
            for(size_t i=1;i+1<path.size();++i){
                const auto incoming=path[i]-path[i-1],outgoing=path[i+1]-path[i];
                const float length=iron::length(outgoing);
                if(iron::length(incoming)<.001f || length<.001f ||
                   iron::dot(iron::unit(incoming),iron::unit(outgoing))>-.995f)continue;
                const auto direction=iron::unit(outgoing);
                const auto tail=path[i+1]-direction*std::min(.08f,length*.4f);
                const Vec3 side{-direction.z,0,direction.x};
                auto room=[&](Vec3 v){
                    float available=1e6f;
                    if(v.x>0)available=std::min(available,std::min(bx-path[i].x,bx-tail.x)/v.x);
                    if(v.x<0)available=std::min(available,std::min(bx+path[i].x,bx+tail.x)/-v.x);
                    if(v.z>0)available=std::min(available,std::min(bz-path[i].z,bz-tail.z)/v.z);
                    if(v.z<0)available=std::min(available,std::min(bz+path[i].z,bz+tail.z)/-v.z);
                    return std::max(0.f,available);
                };
                const float plus=room(side),minus=room(side*-1.f);
                const auto chosen=plus>=minus?side:side*-1.f;
                const float clearance=std::max(plus,minus);
                if(clearance<=.015f)continue;
                const auto offset=chosen*std::min(.20f,clearance*.8f);
                const auto p=path[i];
                path.insert(path.begin()+i+1,{p+offset,tail+offset,tail});
                i+=3;
            }
        };
        for(auto& path:routes)if(path.size()>=3)round(path);
        for(auto& path:spurs)if(path.size()>=3)round(path);
        for(auto& [_,path]:crossPaths)if(path.size()>=3)round(path);
    }
    // Remove closed centerline excursions at actual intersections, retaining
    // the original terminal directions. This does not certify floor width;
    // room construction and traversal still validate the resulting route.
    void erasePathLoops(){
        auto cross=[](Vec3 a,Vec3 b){return a.x*b.z-a.z*b.x;};
        auto erase=[&](std::vector<Vec3>& path){
            bool changed=true;
            while(changed){
                changed=false;
                for(size_t i=0;i+3<path.size() && !changed;++i){
                    const auto a=path[i],r=path[i+1]-a;
                    const float rr=iron::dot(r,r);
                    if(rr<1e-8f)continue;
                    for(size_t j=i+2;j+1<path.size();++j){
                        const auto c=path[j],s=path[j+1]-c;
                        const float ss=iron::dot(s,s),den=cross(r,s);
                        if(ss<1e-8f)continue;
                        float t=0,u=0;
                        if(std::abs(den)>1e-7f){
                            t=cross(c-a,s)/den;u=cross(c-a,r)/den;
                        }else{
                            if(std::abs(cross(c-a,r))>1e-6f)continue;
                            const float t0=iron::dot(c-a,r)/rr,t1=iron::dot(c+s-a,r)/rr;
                            const float lo=std::max(0.f,std::min(t0,t1)),hi=std::min(1.f,std::max(t0,t1));
                            if((hi-lo)*std::sqrt(rr)<.001f)continue;
                            t=(lo+hi)*.5f;
                            u=iron::dot(a+r*t-c,s)/ss;
                        }
                        if(t<=.0001f || t>=.9999f || u<=.0001f || u>=.9999f)continue;
                        const auto intersection=a+r*t;
                        path.erase(path.begin()+i+1,path.begin()+j+1);
                        path.insert(path.begin()+i+1,intersection);
                        changed=true;break;
                    }
                }
            }
        };
        for(auto& path:routes)if(path.size()>=4)erase(path);
        for(auto& path:spurs)if(path.size()>=4)erase(path);
        for(auto& [_,path]:crossPaths)if(path.size()>=4)erase(path);
    }
    void markWalkingTurns(){
        auto mark=[&](Gate& gate){
            if(gate.destination<0)return;
            const auto in=approachTo(current,gate.destination);
            const auto out=approachTo(gate.destination,current)*-1.f;
            const float dot=iron::dot(in,out);
            const int side=iron::cross(in,out).y<0?1:-1;
            gate.walkingTurn=dot<-.84f?side*2:dot<.80f?side:0;
        };
        mark(active.entry);mark(active.exit);
        if(active.branch)mark(*active.branch);
        if(active.crossroad)mark(*active.crossroad);
    }
    void load(int i,bool fromExit=false){
        hazardState.reset();hazardTriggered=false;
        current=i;origin=routes[i].front();
        Vec3 f=routes[i][1]-origin;
        turn=std::abs(f.x)>std::abs(f.z)?(f.x>0?1:3):(f.z>0?2:0);
        aisleStation=processionalStation(i);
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
        const int source=primaryPassage(i);
        if(gallery(source))routeGainX=routeGainZ=galleryScale((source-landmarkCount)%16);
        if(junction(i)){
            routeGainX=std::max(routeGainX,8.f/(visual.width-2*margin));
            routeGainZ=std::max(routeGainZ,8.f/(visual.depth-2*margin));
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

            if(spanX>=spanZ && spanX>.001f)routeGainX=std::max(routeGainX,residentAisleLength/spanX);
            else if(spanZ>.001f)routeGainZ=std::max(routeGainZ,residentAisleLength/spanZ);
            if(!junction(i) && gallery(source) && !cloisters[(source-landmarkCount)%16] && routes[i].size()>3){
                // Preserve the bend radius and the inner wall of a swept gallery.
                routeGainX=routeGainZ=std::max(routeGainX,routeGainZ);
            }
        }
        // These bays use the entire surveyed rectangle as a room, keeping
        // head-relative reach and stereo rigid as in the resident patrols.
        if(grandBay(i)){
            routeGainX=std::max(routeGainX,4.8f/(visual.width-2*margin));
            routeGainZ=std::max(routeGainZ,4.8f/(visual.depth-2*margin));
        }
        if(!movingBay())if(auto limit=trackedGateLimit.find(i);limit!=trackedGateLimit.end()){
            // Keep a real aperture in metres while opening up close tracked
            // lanes uniformly in chart space; hands and IPD remain 1:1.
            const int wing=gallery(source) && !junction(i)?(source-landmarkCount)%16:-1;
            const float half=junction(i)?1.20f:wing>=0?galleryWidths[wing]*galleryScale(wing):width;
            if(!std::isfinite(limit->second) || limit->second<=0)throw std::logic_error("Invalid tracked gate clearance");
            const float gain=half/(std::min(gainX,gainZ)*limit->second);
            routeGainX=routeGainZ=std::max({routeGainX,routeGainZ,gain});
        }
        // Separate a ladder's upper exit landing from earlier lower aisles.
        // Scale both chart axes together; tracked positions and head offsets stay 1:1.
        if(BodyObstacle::moveFor(key,district(i),slot(i))==BodyMove::Ladder){
            const auto& track=routes[i];
            auto scaled=[&](Vec3 p){return Vec3{p.x*gainX*routeGainX,0,p.z*gainZ*routeGainZ};};
            const auto end=scaled(track.back());
            float clearance=std::numeric_limits<float>::infinity();
            for(size_t n=1;n+2<track.size();++n){
                const auto a=scaled(track[n-1]),d=scaled(track[n])-a;
                const float square=iron::dot(d,d);if(square<1e-8f)continue;
                const auto closest=a+d*std::clamp(iron::dot(end-a,d)/square,0.f,1.f);
                clearance=std::min(clearance,length(end-closest));
            }
            if(clearance>.001f && clearance<2*width+.05f){
                const float scale=(2*width+.05f)/clearance;
                routeGainX*=scale;routeGainZ*=scale;
            }
        }
        if(movingBay()){
            const Vec3 chord=routes[i].back()-origin;
            const Vec3 scaled{chord.x*gainX,0,chord.z*gainZ};
            trackedSpan=iron::length(scaled);trackedAxis=scaled*(1.f/trackedSpan);
            platformYaw=(sideFerry()?iron::pi*.5f:0.f)-std::atan2(chord.x,chord.z);
            virtualSpan=std::max(4.5f,1.6f*std::max(visual.width,visual.depth));
        }
        offset=spin(origin)*-1.f; build(std::nullopt);markWalkingTurns();
        body.enter(fromExit,active.obstacle);
        dockDelay=0;cabinArmed=true;restoredCar=false;
        if(active.carrier && fromExit)restoreCarrier(1,true,false);
        feet=fromExit?active.path.back():active.path.front();offset.y=feet.y;offset.z-=aisleStation;
        interrupt();
        if(active.platform){placePlatform(fromExit?1.f:0.f);active.platform->waitingForRider=false;}
        ++version;
    }
    void updateDeck(const Carrier& c) {
        for(auto& r:active.floors)if(r.surface==Surface::Carrier)r.base=c.deckY;
        for(auto& point:active.path)if(c.contains(point))point.y=c.deckY;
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
        active={};active.service=serviceFor(key,current);active.index=current;active.level=district(current);active.part=part(current);
        const int source=primaryPassage(current);
        active.brokenWall=isAnnex(current) && !blindEnd(current);
        // Three contiguous stations share a rooftop walk. Parallel streets
        // carry the same weather through their adjoining crossroads.
        const int streetBeat=gallery(source)?ordinal(source)%16:-1;
        active.outdoors=active.brokenWall || (gallery(source) && streetBeat>=9 && streetBeat<=11);
        const int wing=gallery(source) && !junction(current)?(source-landmarkCount)%16:-1;
        if(wing>=0){
            const int n=ordinal(source);
            if(n>0 && n+1<counts[wing]){
                const int circuit=(n-1)/(cloisters[wing]?4:2);
                constexpr GalleryAspect aspects[]{GalleryAspect::Street,GalleryAspect::Inverted,GalleryAspect::Transverse};
                active.aspect=aspects[circuit%3];
            }
        }
        active.hallEntry=!junction(current) && !junction(previousRoom(current)) && sameHall(current,previousRoom(current));
        active.hallExit=!junction(current) && !junction(nextRoom(current)) && sameHall(current,nextRoom(current));
        const float h=active.halfWidth=junction(current)?1.20f:wing>=0?galleryWidths[wing]*galleryScale(wing):width;
        for(auto stage:routes[current])active.path.push_back(chart(stage));
        auto& path=active.path;
        active.entry={path.front(),iron::unit(path[1]-path.front()),h,previousRoom(current)};
        active.exit={path.back(),iron::unit(path.back()-path[path.size()-2]),h,nextRoom(current)};
        if(wing>=0 && cloisters[wing]){
            auto bend=[](Vec3 a,Vec3 b){return a.x*b.z-a.z*b.x>0?1:-1;};
            const auto direction=routes[current].back()-routes[current].front();
            const int n=ordinal(source);
            if(n>1 && n<counts[wing]-1 && !junction(previousRoom(current))){
                const auto& prior=routes[source-16];
                if(prior.size()==2 && routes[current].size()==2)active.entryVista=aisleLength(source-16);
                active.entryTurn=bend(direction*-1.f,prior.front()-prior.back());
            }
            if(n>0 && n+2<counts[wing] && !junction(nextRoom(current))){
                const auto& next=routes[source+16];
                if(next.size()==2 && routes[current].size()==2)active.exitVista=aisleLength(source+16);
                active.exitTurn=bend(direction,next.back()-next.front());
            }
        }
        if(movingBay()){
            const bool side=sideFerry();
            MovingPlatform deck;
            deck.sideways=side;
            deck.stairWheel=!side && slot(current)==2;
            deck.halfLength=side?h+.08f:std::max(.26f,h*.72f);
            deck.halfWidth=side?trackedSpan*.30f+.02f:h+.04f;
            const float dock=deck.halfLength+.12f;
            deck.start=side?Vec3{boardingRun()+trackedSpan*.30f,0,0}:Vec3{0,0,-dock};
            deck.end=side?deck.start+Vec3{0,0,-virtualSpan}:Vec3{0,0,-virtualSpan+dock};
            deck.center=deck.start;
            active.platform=deck;
            active.entry.forward=active.exit.forward=side?Vec3{1,0,0}:Vec3{0,0,-1};
        }
        const int beat=wing>=0?ordinal(source)%16:-1;
        active.escherFlight=beat==6;
        if(beat==8){
            std::vector<Gate> doors{active.entry,active.exit};
            auto addDoor=[&](const std::vector<Vec3>& stage,int destination){
                if(destination<0 || stage.size()<2)return;
                const auto end=chart(stage.back()),before=chart(stage[stage.size()-2]);
                doors.push_back({end,iron::unit(end-before),h,destination});
            };
            addDoor(spurs[current],sideDoor(current));
            if(auto it=crossPaths.find(current);it!=crossPaths.end())addDoor(it->second,crossroadDoor(current));
            auto crossesDoor=[&](Vec3 a,Vec3 b,const Gate& gate){
                if(gate.destination<0)return false;
                const float x=iron::dot(a-gate.center,gate.forward),y=iron::dot(b-gate.center,gate.forward);
                if((x<0)==(y<0) || std::abs(y-x)<1e-6f)return false;
                const auto at=a+(b-a)*(-x/(y-x));
                const Vec3 side{-gate.forward.z,0,gate.forward.x};
                return std::abs(iron::dot(at-gate.center,side))<=gate.halfWidth+.04f;
            };
            float best=-1;
            for(size_t i=1;i<path.size();++i){
                const auto a=path[i-1],b=path[i],delta=b-a;
                const float span=length(delta);
                if(span<.70f)continue;
                const auto f=iron::unit(delta),side=Vec3{-f.z,0,f.x};
                for(float t:{.25f,.35f,.50f,.65f,.75f}){
                    if(t*span<.31f || (1.f-t)*span<.31f)continue;
                    const auto mid=a+delta*t;
                    for(float sign:{-1.f,1.f}){
                        const float offset=sign*.33f*h;
                        const auto approach=mid+side*offset-f*.28f,depart=mid+side*offset+f*.28f;
                        const auto trackedSafe=routes[current].front()+galleryStageDelta(mid+side*offset-path.front());
                        if(std::abs(trackedSafe.x)>=area.width*.5f-margin ||
                           std::abs(trackedSafe.z)>=area.depth*.5f-margin)continue;
                        bool safe=true;
                        for(const auto& gate:doors)
                            if(crossesDoor(a,approach,gate) || crossesDoor(approach,depart,gate) || crossesDoor(depart,b,gate) ||
                               crossesDoor(mid-f*.28f,mid+f*.28f,gate)){safe=false;break;}
                        if(!safe)continue;
                        const float score=std::min(t,1.f-t)*span;
                        if(score>best){best=score;active.needles=NeedleCrossing{mid,f,h,offset,.26f*h,std::min(.10f,span*.15f)};}
                    }
                }
            }
        }
        const bool shapedAisle=wing>=0 && cloisters[wing] && ordinal(source)>0 &&
            ordinal(source)+1<counts[wing] && path.size()>2;
        // Junction geometry needs the union of all aisles. A newly bent main
        // path alone is insufficient to classify this chamber as an unbranched sweep.
        const bool hasSideAisle=!spurs[current].empty() || crossroadDoor(current)>=0;
        if(wing>=0 && !hasSideAisle && ((!cloisters[wing] && path.size()>3) || shapedAisle)){
            const auto axis=iron::unit(path.back()-path.front());
            const bool arc=!shapedAisle && std::abs(iron::dot(active.entry.forward,axis))<.35f;
            active.roundGallery=arc;
            active.roundEntry=arc && ordinal(source)>1 && !junction(previousRoom(current));
            active.roundExit=arc && ordinal(source)+2<counts[wing] && !junction(nextRoom(current));
            const auto mid=path.size()/2;
            if(beat==2 || beat==5){
                const auto f=iron::unit(path[mid+1]-path[mid-1]);
                active.obstacle={beat==2?BodyMove::Hop:BodyMove::Ladder,path[mid],f,h,.06f,.10f,beat==5?.92f:0.f};
            }
            Vec3 lastLeft{},lastRight{};
            for(size_t i=0;i<path.size();++i){
                Vec3 direction=i==0?active.entry.forward:i+1==path.size()?active.exit.forward:
                    iron::unit(iron::unit(path[i]-path[i-1])+iron::unit(path[i+1]-path[i]));
                // Mitred strips keep the perpendicular clearance through a bend.
                const float scale=(i==0 || i+1==path.size())?h:h/iron::dot(direction,iron::unit(path[i]-path[i-1]));
                const Vec3 side=Vec3{-direction.z,0,direction.x}*scale;
                auto left=path[i]+side,right=path[i]-side;
                if(i){
                    const float y=beat==5 && i>mid?.92f:active.escherFlight?1.12f*float(i-1)/(path.size()-2):0;
                    lastLeft.y=lastRight.y=left.y=right.y=y;
                    active.sectors.push_back({{lastRight,right,left,lastLeft}});
                    active.edges.push_back({lastRight,right,Surface::Stone});
                    active.edges.push_back({left,lastLeft,Surface::Stone});
                }
                lastRight=right;lastLeft=left;
            }
            // A short leg between two corners can be narrower than its
            // mitres. Such a quad is not a convex walking cell. Use the
            // swept aisle union below for these compound bends.
            bool validStrip=true;
            for(size_t i=0;i<active.sectors.size();++i){
                const auto& sector=active.sectors[i];
                for(int k=0;k<4;++k){
                    const auto a=sector.corners[(k+1)%4]-sector.corners[k];
                    const auto b=sector.corners[(k+2)%4]-sector.corners[(k+1)%4];
                    if(!(a.x*b.z-a.z*b.x>1e-7f))validStrip=false;
                }
                if(!sector.contains(path[i]) || !sector.contains(path[i+1]))validStrip=false;
            }
            if(validStrip){
                for(auto& p:path)p.y=active.height(p.x,p.z);
                active.exit.center.y=path.back().y;
                if(active.escherFlight || beat==5)active.roundEntry=active.roundExit=false;
                return;
            }
            active.sectors.clear();active.edges.clear();
            active.roundGallery=active.roundEntry=active.roundExit=false;
        }
        for(auto point:spurs[current])active.branchPath.push_back(chart(point));
        if(!active.branchPath.empty()){
            auto& arm=active.branchPath;
            active.branch=Gate{arm.back(),iron::unit(arm.back()-arm[arm.size()-2]),h,sideDoor(current)};
        }
        if(crossroadDoor(current)>=0){
            for(auto point:crossPaths.at(current))active.crossroadPath.push_back(chart(point));
            const auto& arm=active.crossroadPath;
            active.crossroad=Gate{arm.back(),iron::unit(arm.back()-arm[arm.size()-2]),h,crossroadDoor(current)};
        }
        if(current==8){
            // Fit the cage to a real straight section with dry floor on both
            // sides. The first interior vertex may now be a short seam lead.
            size_t leg=1;
            for(size_t i=2;i<path.size();++i)
                if(length(path[i]-path[i-1])>length(path[leg]-path[leg-1]))leg=i;
            const auto axis=iron::unit(path[leg]-path[leg-1]);
            const float cageHalf=std::min(h,length(path[leg]-path[leg-1])*.30f);
            active.carrier=previousCar.value_or(Carrier{(path[leg]+path[leg-1])*.5f,axis,axis,cageHalf});
        }
        if(active.obstacle.kind==BodyMove::Walk){
            size_t legEnd=path.size()-1;
            const auto& tracked=routes[current];
            const auto move=BodyObstacle::moveFor(key,active.level,slot(current));
            if(move!=BodyMove::Walk && length(tracked.back()-tracked[legEnd-1])<.55f){
                // Leave a real approach and dismount on each side. A short
                // door connector is unsuitable even if its chart is enlarged.
                auto usableLength=[&](size_t i){
                    const auto leg=tracked[i]-tracked[i-1];
                    // A rectangular raised landing needs an axis-aligned
                    // lip so neither rail intersects its upper floor.
                    if(move==BodyMove::Ladder && std::min(std::abs(leg.x),std::abs(leg.z))>.001f)
                        return 0.f;
                    return length(leg);
                };
                for(size_t i=1;i<tracked.size();++i)
                    if(usableLength(i)>usableLength(legEnd))legEnd=i;
            }
            active.obstacle=BodyObstacle::generate(key,active.level,slot(current),path,h,legEnd);
        }
        if(active.brokenWall){
            // The four-way hub puts the side spokes between its main doors.
            // The landing occupies the exit face, beyond both spokes and their
            // jambs. The authored main aisle can dogleg past the centre here.
            const auto axis=iron::unit(path.back()-chart({}));
            const auto forward=std::abs(axis.x)>std::abs(axis.z)?
                Vec3{std::copysign(1.f,axis.x),0,0}:Vec3{0,0,std::copysign(1.f,axis.z)};
            auto along=[&](Vec3 p){return iron::dot(p,forward);};
            float lower=along(path.front());
            for(const auto* arm:{&active.branchPath,&active.crossroadPath})
                for(auto p:*arm)lower=std::max(lower,along(p)+h);
            const float upper=along(path.back()),station=(upper+lower)*.5f;
            for(size_t j=path.size()-1;j>0;--j){
                const float a=along(path[j-1]),b=along(path[j]);
                if(a>=station || b<=station)continue;
                const auto center=path[j-1]+(path[j]-path[j-1])*((station-a)/(b-a));
                active.obstacle={BodyMove::Hop,center,forward,h,std::min(.09f,(upper-lower)*.12f),.23f,.38f};
                break;
            }
        }
        std::vector<WalkRect> mask;
        auto tile=[&](float x0,float x1,float z0,float z1){
            if(x1-x0>seamTolerance && z1-z0>seamTolerance)mask.push_back({x0,x1,z0,z1});
        };
        auto layAisle=[&](const std::vector<Vec3>& line,bool joinsAisle){
            for(size_t i=1;i<line.size();++i){
                auto a=line[i-1],b=line[i];
                const auto direction=iron::unit(b-a);
                if(i>1 || joinsAisle)a=a-direction*h;
                if(i+1<line.size())b=b+direction*h;
                // Project the complete aisle width onto both partition axes.
                // A bevel also has width along its longitudinal grid axis.
                const float dx=h*std::abs(direction.z),dz=h*std::abs(direction.x);
                tile(std::min(a.x,b.x)-dx,std::max(a.x,b.x)+dx,
                     std::min(a.z,b.z)-dz,std::max(a.z,b.z)+dz);
            }
        };
        if(active.platform){
            if(active.platform->sideways)
                tile(0,path.back().x,-virtualSpan-h-.15f,h+.15f);
            else tile(-h-.12f,h+.12f,-virtualSpan,0);
        }else layAisle(path,false);
        if(wing>=0 && cloisters[wing] && ordinal(source)>0 && ordinal(source)+1<counts[wing]){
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
            const float sideScale=alongX?routeGainZ:routeGainX;
            const float shoulder=lateral+inward*(h+.04f)/(sideGain*sideScale);
            const float far=inward*sideLimit;
            auto point=[&](float u,float v){return chart(alongX?Vec3{u,0,v}:Vec3{v,0,u});};
            auto bay=[&](Vec3 p,Vec3 q){
                tile(std::min(p.x,q.x),std::max(p.x,q.x),std::min(p.z,q.z),std::max(p.z,q.z));
            };
            bay(point(alongX?a.x:a.z,lateral),point(alongX?b.x:b.z,shoulder));
            if(residentRoom(current))
                bay(point(-alongLimit,shoulder),point(alongLimit,far));
            else bay(point(alongX?a.x:a.z,shoulder),point(alongX?b.x:b.z,far));
            constexpr float patrolInset=.30f;
            for(float sign:{-1.f,1.f})
                active.patrolPosts.push_back(point(sign*(alongLimit-patrolInset/alongGain),far-inward*patrolInset/sideGain));
        }
        if(grandBay(current) && !trackedGateLimit.contains(current) && active.obstacle.kind==BodyMove::Walk){
            // Open the existing central aisles into a single hall. Clip the
            // expansion at gate planes so no new floor appears behind a door.
            auto a=chart(bound({-area.width,0,-area.depth})),b=chart(bound({area.width,0,area.depth}));
            float x0=std::min(a.x,b.x),x1=std::max(a.x,b.x),z0=std::min(a.z,b.z),z1=std::max(a.z,b.z);
            auto trim=[&](const Gate& gate,Vec3 out){
                if(out.x>.9f)x1=std::min(x1,gate.center.x);
                if(out.x<-.9f)x0=std::max(x0,gate.center.x);
                if(out.z>.9f)z1=std::min(z1,gate.center.z);
                if(out.z<-.9f)z0=std::max(z0,gate.center.z);
            };
            trim(active.entry,active.entry.forward*-1);trim(active.exit,active.exit.forward);
            if(active.branch)trim(*active.branch,active.branch->forward);
            if(active.crossroad)trim(*active.crossroad,active.crossroad->forward);
            tile(x0,x1,z0,z1);
        }
        layAisle(active.branchPath,true);
        layAisle(active.crossroadPath,true);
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
        // Give a district doorway an actual stone shoulder at the edge of
        // its landing. Keep the entire crossing and all adjoining aisles.
        // Rooms on the other side of a fold may turn parallel to this plane.
        std::vector<WalkRect> shoulders;
        auto reserveShoulders=[&](const Gate& gate,Vec3 towardRoom){
            if(active.platform || active.carrier || gate.destination<0 || district(gate.destination)==active.level)return;
            if(std::min(std::abs(towardRoom.x),std::abs(towardRoom.z))>.0001f)return;
            const Vec3 side{towardRoom.z,0,-towardRoom.x};
            const float radius=gate.halfWidth+.02f;
            for(float sign:{-1.f,1.f}){
                auto first=gate.center+side*(sign*radius)-towardRoom*.012f;
                auto last=first+side*(sign*.84f)+towardRoom*.26f;
                WalkRect cut{std::min(first.x,last.x),std::max(first.x,last.x),
                             std::min(first.z,last.z),std::max(first.z,last.z)};
                // Keep half a metre of body clearance along all authored
                // routes, including recenter arrivals and branch approaches.
                constexpr float clearance=.48f;
                WalkRect buffer{cut.minX-clearance,cut.maxX+clearance,
                                cut.minZ-clearance,cut.maxZ+clearance};
                auto crosses=[&](Vec3 a,Vec3 b){
                    float enter=0,leave=1;
                    auto clip=[&](float base,float delta,float low,float high){
                        if(std::abs(delta)<1e-6f)return base>=low && base<=high;
                        float lo=(low-base)/delta,hi=(high-base)/delta;
                        if(lo>hi)std::swap(lo,hi);
                        enter=std::max(enter,lo);leave=std::min(leave,hi);
                        return enter<=leave;
                    };
                    return clip(a.x,b.x-a.x,buffer.minX,buffer.maxX) &&
                           clip(a.z,b.z-a.z,buffer.minZ,buffer.maxZ);
                };
                bool occupied=arrival && buffer.contains(*arrival);
                for(const auto* route:{&path,&active.branchPath,&active.crossroadPath})
                    for(size_t j=1;j<route->size();++j)
                        if(crosses((*route)[j-1],(*route)[j]))occupied=true;
                if(occupied || cut.maxX<left || cut.minX>right || cut.maxZ<nearZ || cut.minZ>farZ)continue;
                shoulders.push_back(cut);
                xs.insert(xs.end(),{cut.minX,cut.maxX});
                zs.insert(zs.end(),{cut.minZ,cut.maxZ});
            }
        };
        reserveShoulders(active.entry,active.entry.forward);
        reserveShoulders(active.exit,active.exit.forward*-1.f);
        // Derive the stair plane from the canonical route, including at a
        // recentered arrival. Adding a vestibule must never turn a staircase.
        auto pathRange=[&](bool x){
            const auto [low,high]=std::minmax_element(path.begin(),path.end(),[&](Vec3 a,Vec3 b){return x?a.x<b.x:a.z<b.z;});
            return x?high->x-low->x:high->z-low->z;
        };
        const bool riseX=pathRange(true)>pathRange(false)+seamTolerance;
        const float min=riseX?left:nearZ,max=riseX?right:farZ;
        const float low=min+(max-min)*.16f,high=max-(max-min)*.16f;
        const uint32_t detail=mix(key+unsigned(current)*193u);
        const bool stair=!junction(current) && (active.escherFlight || wing<0 || !cloisters[wing]) && !active.platform && active.obstacle.kind==BodyMove::Walk && (active.escherFlight || active.part==1 || (current>=24 && (slot(current)==4 || slot(current)==11 || detail%4==0)));
        const float slope=std::min(.37f+.035f*float(detail%7),2.4f/(high-low));
        auto gateCuts=[&](Gate g){
            if(std::abs(g.forward.x)>.5f){xs.push_back(g.center.x);zs.insert(zs.end(),{g.center.z-h,g.center.z+h});}
            else{zs.push_back(g.center.z);xs.insert(xs.end(),{g.center.x-h,g.center.x+h});}
        };
        gateCuts(active.entry);gateCuts(active.exit);if(active.branch)gateCuts(*active.branch);if(active.crossroad)gateCuts(*active.crossroad);
        if(auto c=active.carrier){
            xs.insert(xs.end(),{c->center.x-c->halfWidth,c->center.x+c->halfWidth});
            zs.insert(zs.end(),{c->center.z-c->halfWidth,c->center.z+c->halfWidth});
        }
        const auto& obstruction=active.obstacle;
        const bool raisedLanding=obstruction.rise>0;
        if(raisedLanding){
            xs.push_back(obstruction.center.x);zs.push_back(obstruction.center.z);
        }
        // The upper landing follows the route beyond the ladder. Parallel
        // aisles can lie on the same side of its plane on different storeys.
        float ladderStation=0;
        if(obstruction.kind==BodyMove::Ladder)ladderStation=active.routeStation(obstruction.center);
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
            if(std::any_of(shoulders.begin(),shoulders.end(),[&](const WalkRect& cut){
                return cut.contains({midX,0,midZ});
            }))continue;
            WalkRect r{xs[x],xs[x+1],zs[z],zs[z+1]};
            if(auto c=active.carrier){
                const Vec3 mid{midX,0,midZ};
                if(c->contains(mid)){r.surface=Surface::Carrier;r.base=c->deckY;}
                else r.base=c->upperLanding(mid)?c->highY:c->lowY;
            }else if(active.part==2){r.base=1.15f+.16f*(active.level%3);r.surface=Surface::Bridge;}
            if((active.brokenWall && obstruction.side({midX,0,midZ})>0) ||
               (obstruction.kind==BodyMove::Ladder && active.routeStation({midX,0,midZ})>ladderStation))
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
            if(active.escherFlight && (riseX?path.back().x<path.front().x:path.back().z<path.front().z)){
                r.base=(high-low)*slope-r.base;r.slopeX=-r.slopeX;r.slopeZ=-r.slopeZ;
            }
            occupied[z*nx+x]=int(active.floors.size());active.floors.push_back(r);
        }
        for(auto& p:path)p.y=active.height(p.x,p.z);
        active.entry.center=path.front();active.exit.center=path.back();
        if(!junction(current) && grandBay(current) && (right-left)>3.3f && (farZ-nearZ)>3.3f){
            const auto middle=active.closest((path.front()+path.back())*.5f);
            const auto direction=iron::unit(path.back()-path[path.size()-2]);
            // Trap and votive are mutually exclusive. Leave the inscription's
            // sightline clear and the entry landing safe in every chamber.
            if((detail%7)==0 && current!=reliquary(active.level) && !active.obstacle.rise &&
               length(middle-path.front())>1.0f && length(middle-path.back())>1.0f)
                active.needles=NeedleCrossing{middle,direction,std::min(.95f,h),.22f,.23f,.10f};
            else if(detail%3==1 && current!=reliquary(active.level))
                active.hangingVotive=middle;
        }
        if(active.needles){auto& n=*active.needles;n.center.y=active.height(n.center.x,n.center.z);}
        // Keep machinery off junctions, ladders, transport and annex crossings.
        // A straight level stretch gives every hazard visible approach and escape.
        if(current>=24 && !junction(current) && !isAnnex(current) && !active.platform &&
           !active.carrier && !active.needles && active.obstacle.kind==BodyMove::Walk && detail%4==2){
            float longest=0;Vec3 a{},b{};
            for(size_t i=1;i<path.size();++i){
                Vec3 delta=path[i]-path[i-1];delta.y=0;const float span=length(delta);
                if(span>longest && std::abs(path[i].y-path[i-1].y)<.05f){longest=span;a=path[i-1];b=path[i];}
            }
            if(longest>2.2f){
                const auto center=(a+b)*.5f;
                const auto direction=iron::unit(Vec3{b.x-a.x,0,b.z-a.z});
                const auto kind=static_cast<HazardKind>((detail/4)%6);
                active.hazard=Hazard{kind,center,direction,std::min(.62f,h*.72f),.35f,float(detail%4)*.37f};
            }
        }

        for(auto& p:active.branchPath)p.y=active.height(p.x,p.z);
        if(active.branch)active.branch->center=active.branchPath.back();
        if(active.crossroad)active.crossroad->center.y=active.height(active.crossroad->center.x,active.crossroad->center.z);
        auto isOpening=[&](Vec3 p,const Gate& gate){
            auto d=p-gate.center;d.y=0;
            // Near-coincident floor cuts can land on opposite sides of the
            // coalescing tolerance. Keep a millimetre of masonry clearance
            // around the portal plane, including tall scaled galleries.
            constexpr float jambTolerance=.001f;
            return std::abs(iron::dot(d,gate.forward))<jambTolerance && iron::length(d)<h+jambTolerance;
        };
        for(int z=0;z<nz;++z)for(int x=0;x<nx;++x){
            const int i=cell(x,z);
            if(i<0)continue;
            auto& r=active.floors[i];
            auto edge=[&](float ax,float az,float bx,float bz){
                Vec3 a{ax,r.height(ax,az),az},b{bx,r.height(bx,bz),bz};
                auto middle=(a+b)*.5f;
                if(!isOpening(middle,active.entry)&&(blindEnd(current) || !isOpening(middle,active.exit)) && (!active.branch || !isOpening(middle,*active.branch)) && (!active.crossroad || !isOpening(middle,*active.crossroad)))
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
        if(blindEnd(current)){
            // A blind landing ends at its real masonry wall. The waypoint
            // stays inside the landing, where a player can inspect the vault.
            auto& end=active.exit;
            const auto side=Vec3{-end.forward.z,0,end.forward.x};
            float distance=std::numeric_limits<float>::infinity();
            for(const auto& e:active.edges){
                const float a=iron::dot(e.a-end.center,side),b=iron::dot(e.b-end.center,side);
                if(a*b>0 || std::abs(a-b)<1e-6f)continue;
                const auto hit=e.a+(e.b-e.a)*(a/(a-b));
                const float t=iron::dot(hit-end.center,end.forward);
                if(t>=-seamTolerance)distance=std::min(distance,std::max(0.f,t));
            }
            if(std::isfinite(distance)){
                end.center=end.center+end.forward*distance;
                end.center.y=active.height(end.center.x,end.center.z);
            }
        }
    }
};
} // namespace vesper::dungeon
