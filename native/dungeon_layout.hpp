// The headset walks a bounded physical circuit. A doorway loads a new Euclidean
// chart onto the next portion of that circuit, preserving metre-scale tracking.
#pragma once
#include "xr_hands.hpp"
#include "dungeon_traversal.hpp"
#include "dungeon_route_repair.hpp"
#include "dungeon_hazards.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <stdexcept>
#include <vector>

namespace vesper::dungeon {
using iron::Vec3;
constexpr float seamTolerance=.00005f;

// Generate a fresh, non-zero per-run dungeon seed from OS entropy, high-res
// clocks, and a monotonic counter. Guaranteed distinct from both `avoid` and
// the immediately preceding unseeded call.
inline uint32_t generateRunSeed(uint32_t avoid=0){
    static std::atomic<uint64_t> counter{1};
    static std::atomic<uint32_t> lastSeed{0};
    uint64_t x=0;
    try{
        std::random_device rd;
        x=(uint64_t(rd())<<32)^uint64_t(rd());
    }catch(...){
        x=0x243f6a8885a308d3ull;
    }
    x^=uint64_t(std::chrono::high_resolution_clock::now().time_since_epoch().count());
    x^=uint64_t(std::chrono::steady_clock::now().time_since_epoch().count())<<17;
    const uint64_t seq=counter.fetch_add(1,std::memory_order_relaxed);
    x+=seq*0x9e3779b97f4a7c15ull;
    x^=reinterpret_cast<uintptr_t>(&counter);
    x=(x^(x>>30))*0xbf58476d1ce4e5b9ull;
    x=(x^(x>>27))*0x94d049bb133111ebull;
    x=x^(x>>31);
    uint32_t seed=uint32_t(x^(x>>32));
    const uint32_t prev=lastSeed.load(std::memory_order_relaxed);
    if(seed==0 || seed==avoid || seed==prev){
        seed=uint32_t((x+0x9e3779b9u)^((avoid^prev)*0x85ebca6bu))|1u;
        if(seed==0 || seed==avoid || seed==prev)seed=((avoid^prev)+0x9e3779b9u)|1u;
        if(seed==0)seed=1u;
    }
    lastSeed.store(seed,std::memory_order_relaxed);
    return seed;
}
struct Playspace {
    float width=2.4f,depth=2.4f;
    bool valid() const {
        return std::isfinite(width)&&std::isfinite(depth)&&width>=.60f&&depth>=.60f&&width<=64.f&&depth<=64.f;
    }
};
enum class Surface { Stone, Stairs, Bridge, Carrier, Ramp };
struct Carrier {
    Vec3 center{},incoming{},outgoing{};
    float halfWidth=0,lowY=0,highY=2.4f,deckY=0,progress=0;
    bool moving=false,aboard=false,targetUpper=false;
    float travelTime=3.0f,easedProgress=0.f;
    bool callRequested=false;
    static float ease(float t){
        t=std::clamp(t,0.f,1.f);
        const float s=t*t*(3.f-2.f*t);
        return .5f*s+.5f*t;
    }
    float travelSpan() const { return highY-lowY; }
    bool contains(Vec3 p,float margin=0) const {
        return std::abs(p.x-center.x)<=halfWidth+margin+seamTolerance && std::abs(p.z-center.z)<=halfWidth+margin+seamTolerance;
    }
    bool upperLanding(Vec3 p) const {return iron::dot(p-center,outgoing)>halfWidth-seamTolerance;}
    Vec3 clampToDeck(Vec3 p) const {
        return {std::clamp(p.x,center.x-halfWidth,center.x+halfWidth),deckY,
                std::clamp(p.z,center.z-halfWidth,center.z+halfWidth)};
    }
    Vec3 callPost(bool upper) const {
        const Vec3 dir=upper?outgoing:(incoming*-1.f);
        const Vec3 side{-dir.z,0,dir.x};
        return center+dir*(halfWidth+.28f)+side*(halfWidth*.78f)+Vec3{0,upper?highY:lowY,0};
    }
    void requestCall(bool toUpper) {
        targetUpper=toUpper;
        callRequested=true;
        const bool already=toUpper?(progress>=1.f-1e-4f):(progress<=1e-4f);
        if(!already)moving=true;
    }
};
struct SpiralStair {
    Vec3 center{};
    float innerRadius=.48f,outerRadius=1.80f;
    float lowY=0.f,highY=2.65f;
    float startAngle=0.f,sweepAngle=iron::pi;
    float marginFrac=.04f; // Flat level vestibule margin at both ends of sweep.
    int stepCount=16;
    bool descending=false;
    float rise() const { return std::abs(highY-lowY); }
    float rawAngleFrac(float x,float z) const {
        const float ang=std::atan2(z-center.z,x-center.x);
        const float dir=sweepAngle>=0.f?1.f:-1.f;
        const float span=std::max(.05f,std::abs(sweepAngle));
        const float mid=span*.5f;
        float d=(ang-startAngle)*dir;
        while(d-mid>iron::pi)d-=2.f*iron::pi;
        while(d-mid<-iron::pi)d+=2.f*iron::pi;
        return d/span;
    }
    float progressAt(float x,float z) const {
        const float u=rawAngleFrac(x,z);
        const float lo=marginFrac,hi=1.f-marginFrac;
        return std::clamp((u-lo)/std::max(.05f,hi-lo),0.f,1.f);
    }
    float heightAt(float x,float z) const {
        const float t=progressAt(x,z);
        return descending?(highY-(highY-lowY)*t):(lowY+(highY-lowY)*t);
    }
};
struct SlopedRamp {
    Vec3 start{},end{},forward{};
    float halfWidth=0.f,lowY=0.f,highY=1.60f;
    bool descending=false;
    float rise() const { return std::abs(highY-lowY); }
};
struct DropLedge {
    Vec3 center{},forward{};
    float halfWidth=0.f,lowY=0.f,highY=2.20f;
    bool oneWay=true;
    float dropHeight() const { return highY-lowY; }
    float side(Vec3 p) const { return iron::dot({p.x-center.x,0.f,p.z-center.z},forward); }
    bool onUpperLedge(Vec3 p) const { return side(p)<0.f; }
};
// The tracked chord between the two branch doors drives the crossing.
struct MovingPlatform {
    bool sideways=false;
    bool stairWheel=false;
    Vec3 start{},end{},center{};
    float halfWidth=0,halfLength=0,progress=0,riderFraction=0;
    bool waitingForRider=false;
    Vec3 travelDirection() const { return iron::unit(end-start,{0,0,-1}); }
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
#ifdef None
#undef None
#endif
enum class SpecialRoomGlyph : uint8_t { None = 0, Smithy = 1, Sewing = 2, Reliquary = 3, NextFloor = 4 };
enum class BossCoverMaterial : uint8_t {
    StonePlinth = 0,
    IronBarricade = 1,
    TimberReliquary = 2,
    BoneOssuary = 3
};
struct BossCoverSlot {
    int index=0;
    Vec3 position{};
    float yaw=0.f;
    float halfWidth=.62f;
    float halfDepth=.30f;
    float height=1.32f;
    uint8_t materialKind=0;
};
struct BossObstaclePillar {
    int index=0;
    Vec3 center{};
    float halfWidth=.38f;
    float halfDepth=.38f;
    float height=4.40f;
    bool tallColumn=true; // true: full nave column / monolith; false: shattered perimeter plinth
};
struct DungeonRoom {
    Service service=Service::Vacant;
    SpecialRoomGlyph specialGlyph=SpecialRoomGlyph::None;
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
    bool safeRoom=false,windowAmbushEligible=false,doppelgangerEligible=false;
    // Spacious Floor Boss Arena metadata (populated when bossArena == true).
    bool bossArena=false;
    int bossFloor=-1;
    bool bossGateSealed=false;
    int bossArenaStage=0;      // 0: Opening Nave, 1: Shifted Monolith, 2: Shattered Climax Pit
    int bossArenaPrevStage=0;  // Previous stage during animated rearrangement
    float bossArenaTransition=1.f; // 0..1: 0 = stage shift erupting, 1 = settled
    float ceilingHeight=2.65f;
    Vec3 bossSpawnPoint{};
    std::vector<BossObstaclePillar> bossObstacles;
    std::vector<BossObstaclePillar> bossPrevObstacles;
    std::vector<BossObstaclePillar> bossRubblePlinths;
    std::vector<BossCoverSlot> bossCoverSlots;
    Gate entry{},exit{};
    std::optional<Gate> branch,crossroad;
    std::vector<Vec3> branchPath,crossroadPath,patrolPosts;
    std::optional<Carrier> carrier;
    std::optional<MovingPlatform> platform;
    std::optional<SpiralStair> spiralStair;
    std::optional<SlopedRamp> slopedRamp;
    std::optional<DropLedge> dropLedge;
    bool oneWayDrop=false;
    std::vector<WalkRect> floors;
    std::vector<FloorSector> sectors;
    std::vector<WallEdge> edges;
    WalkRect navigableBounds{};
    bool hasNavigableBounds=false;

    bool inNavigablePlayspace(Vec3 p,float margin=0.f) const {
        if(!hasNavigableBounds)return walkable(p);
        return p.x>=navigableBounds.minX-margin && p.x<=navigableBounds.maxX+margin &&
               p.z>=navigableBounds.minZ-margin && p.z<=navigableBounds.maxZ+margin;
    }
    bool reachableFromRoute(Vec3 target) const {
        if(!walkable(target))return false;
        auto checkPath=[&](const std::vector<Vec3>& route){
            for(size_t i=0;i<route.size();++i){
                if(lineOfSight(route[i],target))return true;
                if(iron::length(walk(route[i],target)-target)<.15f)return true;
                if(i>0){
                    const Vec3 mid=(route[i-1]+route[i])*.5f;
                    if(lineOfSight(mid,target) || iron::length(walk(mid,target)-target)<.15f)return true;
                }
            }
            return false;
        };
        if(checkPath(path) || checkPath(branchPath) || checkPath(crossroadPath))return true;
        // Two-hop via floor cell centers for L-shaped alcoves.
        for(const auto& r:floors){
            const Vec3 c{(r.minX+r.maxX)*.5f,0,(r.minZ+r.maxZ)*.5f};
            if(!lineOfSight(c,target))continue;
            for(const auto& p:path)if(lineOfSight(p,c))return true;
            for(const auto& p:branchPath)if(lineOfSight(p,c))return true;
            for(const auto& p:crossroadPath)if(lineOfSight(p,c))return true;
        }
        return false;
    }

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
            if(sector.contains(p))return {p.x,spiralStair?spiralStair->heightAt(p.x,p.z):sector.corners[0].y,p.z};
            for(int i=0;i<4;++i){
                auto a=sector.corners[i],edge=sector.corners[(i+1)%4]-a;
                auto q=a+edge*std::clamp(iron::dot(p-a,edge)/iron::dot(edge,edge),0.f,1.f);
                if(spiralStair)q.y=spiralStair->heightAt(q.x,q.z);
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
        if(!sectors.empty()){
            if(spiralStair){
                const auto c=closest({x,0,z});
                return spiralStair->heightAt(c.x,c.z);
            }
            return closest({x,0,z}).y;
        }
        if(carrier && carrier->contains({x,0,z}))return carrier->deckY;
        if(platform && platform->stairWheel && std::abs(x-platform->center.x)<=platform->halfWidth+seamTolerance &&
           std::abs(z-platform->center.z)<=platform->halfLength+seamTolerance)return platform->center.y;
        for(const auto& r:floors) if(r.contains({x,0,z}))return r.height(x,z);
        return closest({x,0,z}).y;
    }
    bool blocksClimbUp(Vec3 from,Vec3 to) const {
        if(!dropLedge || !dropLedge->oneWay)return false;
        return height(to.x,to.z)-height(from.x,from.z)>.65f;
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
        if(dropLedge && dropLedge->oneWay && height(from.x,from.z)<dropLedge->highY-.50f){
            const float sTo=dropLedge->side(to);
            if(sTo<.06f)to=to+dropLedge->forward*(.06f-sTo);
        }
        float t=traversableFraction(from,to);
        if(t>=1){
            Vec3 dest=closest(to);
            if(blocksClimbUp(from,dest))return closest(from);
            return dest;
        }
        Vec3 hit=closest(from+(to-from)*t);
        auto slide=[&](Vec3 end){return hit+(end-hit)*traversableFraction(hit,end);};
        Vec3 alongX=slide({to.x,hit.y,hit.z}),alongZ=slide({hit.x,hit.y,to.z});
        Vec3 best=iron::length(alongX-hit)>iron::length(alongZ-hit)?alongX:alongZ;
        if(!sectors.empty()){
            Vec3 alongC=slide(closest(to));
            if(iron::length(alongC-hit)>iron::length(best-hit))best=alongC;
        }
        // When sliding flush along a wall into a shallow protruding jamb shoulder
        // (up to ~0.32m deep), step gently around the pilaster face along open
        // walkable floor rather than wedging the avatar behind the corner.
        const Vec3 rem{to.x-hit.x,0.f,to.z-hit.z};
        const float remLen=iron::length(rem);
        const bool blockZ=std::abs(rem.z)>=std::abs(rem.x) && std::abs(rem.z)>.01f && std::abs(alongZ.z-hit.z)<.005f;
        const bool blockX=std::abs(rem.x)>std::abs(rem.z) && std::abs(rem.x)>.01f && std::abs(alongX.x-hit.x)<.005f;
        if(remLen>.01f && (blockX || blockZ)){
            const Vec3 dir=blockZ?Vec3{0.f,0.f,rem.z>0?1.f:-1.f}:Vec3{rem.x>0?1.f:-1.f,0.f,0.f};
            const Vec3 perp{-dir.z,0.f,dir.x};
            const float stepFwd=std::min(blockZ?std::abs(rem.z):std::abs(rem.x),.08f);
            for(float off:{.06f,.12f,.20f,.28f,.32f}){
                bool cleared=false;
                for(float s:{1.f,-1.f}){
                    const Vec3 sidestep=hit+perp*(s*off);
                    if(traversableFraction(hit,sidestep)<.999f)continue;
                    const Vec3 probe=sidestep+dir*stepFwd;
                    if(traversableFraction(sidestep,probe)>=.999f){
                        const float nudge=std::min(off,std::max(.03f,remLen));
                        best=hit+perp*(s*nudge);
                        cleared=true;
                        break;
                    }
                }
                if(cleared)break;
            }
        }
        Vec3 out=closest(best);
        if(blocksClimbUp(from,out)){
            const float sOut=dropLedge->side(out);
            if(sOut<.06f)out=closest(out+dropLedge->forward*(.06f-sOut));
            if(blocksClimbUp(from,out))return closest(from);
        }
        return out;
    }
    // Verify a ladder has unobstructed two-sided navigable floor clearance (not
    // walled-off, diagonal on rectangular slabs, or pinched against a corner).
    bool ladderClearTwoSided(float minApproach=.60f,float minSide=.24f) const {
        if(obstacle.kind!=BodyMove::Ladder)return true;
        const auto& o=obstacle;
        const Vec3 f=iron::unit({o.forward.x,0,o.forward.z},{0,0,1});
        if(sectors.empty() && std::min(std::abs(f.x),std::abs(f.z))>.01f)return false;
        const Vec3 side{-f.z,0,f.x};
        auto clearAlong=[&](Vec3 start,Vec3 dir,float dist,float expectedY){
            if(!walkable(start))return false;
            constexpr int steps=10;
            for(int k=1;k<=steps;++k){
                const Vec3 p=start+dir*(dist*float(k)/float(steps));
                if(!walkable(p) || !lineOfSight(start,p))return false;
                if(std::abs(height(p.x,p.z)-expectedY)>.08f)return false;
            }
            return true;
        };
        if(!clearAlong(o.center-f*.05f,f*-1.f,minApproach,0.f))return false;
        if(!clearAlong(o.center+f*.05f,f,minApproach,o.rise))return false;
        const float sideProbe=std::min(minSide,std::max(.18f,halfWidth-.06f));
        for(float s:{-1.f,1.f}){
            const Vec3 fMid=o.center-f*.20f,bMid=o.center+f*.20f;
            if(!walkable(fMid+side*(s*sideProbe)) || !lineOfSight(fMid,fMid+side*(s*sideProbe)))return false;
            if(!walkable(bMid+side*(s*sideProbe)) || !lineOfSight(bMid,bMid+side*(s*sideProbe)))return false;
        }
        for(const auto& e:edges){
            Vec3 ab=e.b-e.a;ab.y=0;
            const float l2=iron::dot(ab,ab);
            const float t=l2>1e-8f?std::clamp(iron::dot(Vec3{o.center.x-e.a.x,0,o.center.z-e.a.z},ab)/l2,0.f,1.f):0.f;
            const Vec3 q=e.a+ab*t;
            if(std::hypot(o.center.x-q.x,o.center.z-q.z)<sideProbe-.01f)return false;
        }
        return true;
    }
    // Unobstructed standing pose on either the front/lower (upperSide=false) or
    // back/upper (upperSide=true) side of the ladder.
    Vec3 ladderApproachPoint(bool upperSide,float standOff=.38f) const {
        if(obstacle.kind!=BodyMove::Ladder)return closest({});
        const Vec3 f=iron::unit({obstacle.forward.x,0,obstacle.forward.z},{0,0,1});
        Vec3 p=closest(obstacle.center+f*(upperSide?standOff:-standOff));
        p.y=upperSide?obstacle.rise:0.f;
        return p;
    }
    // Symmetric two-sided reach envelope query for climbing/latching a ladder
    // from EITHER the front (-forward) or back (+forward) side.
    bool ladderLatchReachable(Vec3 feetPos,Vec3 handPos,float maxHandDist=.22f) const {
        if(obstacle.kind!=BodyMove::Ladder)return false;
        const auto& o=obstacle;
        const Vec3 across=o.rungAxis();
        if(std::abs(o.side(feetPos))>1.05f || std::abs(iron::dot(feetPos-o.center,across))>o.halfWidth+.24f)
            return false;
        const int i=std::clamp(int(std::lround((handPos.y-o.rung(0).y)/.27f)),0,std::max(0,o.rungCount()-1));
        const Vec3 rungFront=o.rung(i);
        const Vec3 bottom=o.rung(0),top=o.rung(std::max(0,o.rungCount()-1));
        for(float faceOff:{0.f,.085f,.17f}){
            const Vec3 rung=rungFront+o.forward*faceOff;
            const float s=std::clamp(iron::dot(handPos-rung,across),-o.rungHalfWidth(),o.rungHalfWidth());
            Vec3 rail=(bottom+o.forward*faceOff)+across*(iron::dot(handPos-rung,across)<0?-o.rungHalfWidth():o.rungHalfWidth());
            rail.y=std::clamp(handPos.y,bottom.y-.18f,top.y+.18f);
            if(iron::length(handPos-(rung+across*s))<maxHandDist || iron::length(handPos-rail)<maxHandDist*.80f)
                return true;
        }
        return false;
    }
    struct GateFrame {
        const Gate* gate=nullptr;
        Vec3 center{};
        Vec3 outward{}; // Points OUT of this room through the gate toward gate->destination.
        Vec3 inward{};  // Points INTO this room from the gate (-outward).
        Vec3 right{};   // Horizontal right axis when looking along inward: {inward.z, 0, -inward.x}.
        float halfWidth=0.f;
        explicit operator bool() const noexcept { return gate!=nullptr; }
    };
    // Resolve the oriented portal frame for the doorway connecting this room to `destination`.
    // Handles entry (+forward is inward) vs exit/branch/crossroad (+forward is outward) uniformly.
    std::optional<GateFrame> gateTo(int destination) const {
        if(destination<0)return std::nullopt;
        auto make=[&](const Gate& g,bool isEntry)->GateFrame{
            const Vec3 in=iron::unit(g.forward*(isEntry?1.f:-1.f),{0,0,1});
            return GateFrame{&g,g.center,in*-1.f,in,{in.z,0,-in.x},g.halfWidth};
        };
        if(entry.destination==destination)return make(entry,true);
        if(exit.destination==destination)return make(exit,false);
        if(branch && branch->destination==destination)return make(*branch,false);
        if(crossroad && crossroad->destination==destination)return make(*crossroad,false);
        return std::nullopt;
    }
    // Find the nearest genuine solid indoor masonry wall plane within `maxDist`
    // horizontal metres of `pos` (excluding outdoor rooms/parapets, open gates,
    // carrier shafts, open round-gallery overlooks, and short jamb slivers).
    // Returns false whenever no solid masonry wall supports `pos`.
    template <class AllowFn>
    bool solidWallSurfaceFiltered(Vec3 pos,Vec3& outPoint,Vec3& outInwardNormal,
                                  float maxDist,float gateMargin,float minEdgeLength,
                                  AllowFn&& allowWallPoint) const {
        if(outdoors || brokenWall || edges.empty() || maxDist<=0.f ||
           !std::isfinite(pos.x) || !std::isfinite(pos.z))
            return false;
        auto nearOpenGate=[&](Vec3 pt,float margin){
            auto hit=[&](const Gate& g,bool isEntry){
                if(g.destination<0)return false;
                const Vec3 d{pt.x-g.center.x,0.f,pt.z-g.center.z};
                if(std::hypot(d.x,d.z)<g.halfWidth+margin)return true;
                const Vec3 out=iron::unit(g.forward*(isEntry?-1.f:1.f),{0.f,0.f,1.f});
                const Vec3 side{-out.z,0.f,out.x};
                return std::abs(iron::dot(d,out))<std::max(.36f,margin) &&
                       std::abs(iron::dot(d,side))<g.halfWidth+margin;
            };
            if(hit(entry,true) || hit(exit,false))return true;
            if(branch && hit(*branch,false))return true;
            if(crossroad && hit(*crossroad,false))return true;
            return false;
        };
        float bestDist=maxDist;
        bool found=false;
        Vec3 bestPt{},bestNormal{0.f,0.f,1.f};
        for(const auto& e:edges){
            if(e.surface==Surface::Carrier)continue;
            const Vec3 span{e.b.x-e.a.x,0.f,e.b.z-e.a.z};
            const float len=std::hypot(span.x,span.z);
            if(len<minEdgeLength)continue;
            if(roundGallery){
                const Vec3 radial=(e.a+e.b-entry.center-exit.center)*.5f;
                const Vec3 along=e.b-e.a;
                const bool outer=iron::dot(radial,Vec3{-along.z,0.f,along.x})<0.f;
                if(outer && std::min(std::abs(radial.x),std::abs(radial.z))>.22f*iron::length(radial))
                    continue;
            }
            const Vec3 tan=span*(1.f/len);
            const Vec3 inward=iron::unit(Vec3{-tan.z,0.f,tan.x},{0.f,0.f,1.f});
            const float proj=iron::dot(Vec3{pos.x-e.a.x,0.f,pos.z-e.a.z},tan);
            const float endPad=std::min(.25f,len*.25f);
            if(proj<endPad || proj>len-endPad)continue;
            const float frac=proj/len;
            const Vec3 wallPt{e.a.x+tan.x*proj,e.a.y+(e.b.y-e.a.y)*frac,e.a.z+tan.z*proj};
            if(nearOpenGate(wallPt,gateMargin))continue;
            const float signedIn=iron::dot(Vec3{pos.x-wallPt.x,0.f,pos.z-wallPt.z},inward);
            if(signedIn<-.08f || signedIn>maxDist)continue;
            const float dist=std::hypot(pos.x-wallPt.x,pos.z-wallPt.z);
            if(dist>bestDist)continue;
            const Vec3 inNear=wallPt+inward*.18f,inFar=wallPt+inward*.34f,outBack=wallPt-inward*.14f;
            if(!walkable(inNear) || !walkable(inFar) || walkable(outBack))continue;
            const float flankStep=std::min(.22f,std::min(proj,len-proj));
            bool flanksSolid=true;
            for(float s:{-1.f,1.f}){
                const Vec3 fp=wallPt+tan*(s*flankStep);
                if(nearOpenGate(fp,gateMargin*.75f) || !walkable(fp+inward*.22f) || walkable(fp-inward*.14f)){
                    flanksSolid=false;break;
                }
            }
            if(!flanksSolid)continue;
            if(!allowWallPoint(wallPt,inward))continue;
            bestDist=dist;bestPt=wallPt;bestNormal=inward;found=true;
        }
        if(!found)return false;
        outPoint=bestPt;
        outInwardNormal=bestNormal;
        return true;
    }
    bool solidWallSurface(Vec3 pos,Vec3& outPoint,Vec3& outInwardNormal,
                          float maxDist=.55f,float gateMargin=.50f,float minEdgeLength=.85f) const {
        return solidWallSurfaceFiltered(pos,outPoint,outInwardNormal,maxDist,gateMargin,minEdgeLength,
                                        [](Vec3,Vec3){return true;});
    }
    bool isAnchoredToSolidWall(Vec3 pos,float maxDist=.48f,float gateMargin=.50f) const {
        Vec3 pt{},n{};
        return solidWallSurface(pos,pt,n,maxDist,gateMargin);
    }
    bool arenaSpotSafe(Vec3 p,float clearance=.42f) const {
        if(!walkable(p))return false;
        const float c=std::max(.08f,clearance);
        for(const auto& col:bossObstacles){
            if(std::abs(p.x-col.center.x)<col.halfWidth+c &&
               std::abs(p.z-col.center.z)<col.halfDepth+c)
                return false;
        }
        return true;
    }
    // Guarantee a valid walkable arena position strictly outside all raised
    // Boss Arena pillars. Leaves already-safe positions untouched.
    Vec3 safeArenaSpotNear(Vec3 pos,float clearance=.42f) const {
        auto finalize=[&](Vec3 p){
            p.y=height(p.x,p.z);
            return p;
        };
        const float c=std::max(.08f,clearance);
        auto wallClear=[&](Vec3 p,float margin){
            if(!arenaSpotSafe(p,c))return false;
            return walkable({p.x+margin,p.y,p.z}) && walkable({p.x-margin,p.y,p.z}) &&
                   walkable({p.x,p.y,p.z+margin}) && walkable({p.x,p.y,p.z-margin});
        };
        if(arenaSpotSafe(pos,c))return finalize(pos);
        Vec3 best{};
        float bestDist=std::numeric_limits<float>::infinity();
        auto consider=[&](Vec3 cand,bool needWallPad){
            if(needWallPad?!wallClear(cand,.16f):!arenaSpotSafe(cand,c))return;
            const float d=std::hypot(cand.x-pos.x,cand.z-pos.z);
            if(d<bestDist){bestDist=d;best=cand;}
        };
        for(const auto& col:bossObstacles){
            if(std::abs(pos.x-col.center.x)<col.halfWidth+c+.06f &&
               std::abs(pos.z-col.center.z)<col.halfDepth+c+.06f){
                const float rx=col.halfWidth+c+.08f,rz=col.halfDepth+c+.08f;
                for(int k=0;k<8;++k){
                    const float ang=iron::pi*.25f*float(k);
                    consider({col.center.x+std::cos(ang)*rx,pos.y,col.center.z+std::sin(ang)*rz},true);
                }
                consider({col.center.x+rx,pos.y,pos.z},true);
                consider({col.center.x-rx,pos.y,pos.z},true);
                consider({pos.x,pos.y,col.center.z+rz},true);
                consider({pos.x,pos.y,col.center.z-rz},true);
            }
        }
        if(std::isfinite(bestDist))return finalize(best);
        for(float r=.16f;r<=4.5f;r+=.18f){
            constexpr int spokes=16;
            for(int k=0;k<spokes;++k){
                const float ang=2.f*iron::pi*float(k)/float(spokes);
                consider({pos.x+std::cos(ang)*r,pos.y,pos.z+std::sin(ang)*r},true);
            }
            if(std::isfinite(bestDist))return finalize(best);
        }
        for(float r=.16f;r<=4.5f;r+=.22f){
            constexpr int spokes=16;
            for(int k=0;k<spokes;++k){
                const float ang=2.f*iron::pi*float(k)/float(spokes);
                consider({pos.x+std::cos(ang)*r,pos.y,pos.z+std::sin(ang)*r},false);
            }
            if(std::isfinite(bestDist))return finalize(best);
        }
        for(const auto& wp:path)consider(wp,false);
        consider(entry.center+entry.forward*1.1f,false);
        if(std::isfinite(bestDist))return finalize(best);
        return finalize(closest(pos));
    }
};

class DungeonLayout {
public:
    // Keep the original arrival, resident and landmark identifiers in the first
    // 24 slots so that saved loose equipment and denizen wounds stay associated.
    static constexpr int roomsPerDistrict=16,landmarkCount=8*roomsPerDistrict;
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
    // Dedicated spacious Boss Arena bank at the end of every floor (0..7).
    static constexpr int bossArenaBase=parallelBase+16*maxPasses;
    static constexpr int bossArenaCount=8;
    static constexpr int bossArenaStageCount=3;
    static constexpr int addressLimit=bossArenaBase+bossArenaCount;
    static constexpr int finalRoom=bossArenaBase+7;
    static constexpr int bossArenaRoom(int floor){return bossArenaBase+floor;}
    static constexpr int startingRoomForFloor(int floor){return roomId(floor<0?0:(floor>=bossArenaCount?bossArenaCount-1:floor),0);}
    static constexpr bool isBossArena(int id){return id>=bossArenaBase && id<bossArenaBase+bossArenaCount;}
    static constexpr int bossFloor(int id){return isBossArena(id)?(id-bossArenaBase):-1;}
    static constexpr bool junction(int id){return id>=junctionBase && id<parallelBase;}
    static constexpr bool parallel(int id){return id>=parallelBase && id<bossArenaBase;}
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
    static constexpr int district(int id){if(isBossArena(id))return id-bossArenaBase;id=primaryPassage(id);return isAnnex(id)?(id-annexBase)/annexesPerFloor:id>=landmarkCount?((id-landmarkCount)%16)/2:id<24?id/3:(id-24)/13;}
    static constexpr int passage(int wing,int ordinal){return landmarkCount+16*ordinal+wing;}
    static constexpr int ordinal(int id){return (id-landmarkCount)/16;}
    static constexpr int roomId(int level,int slot){
        if(slot==0 || slot==5 || slot==9)return level*3+(slot==0?0:slot==5?1:2);
        return 24+level*13+slot-(slot>9?3:slot>5?2:1);
    }
    static constexpr int slot(int id){
        if(junction(id) || isAnnex(id) || isBossArena(id))return -1;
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
    static constexpr float gravityEdgeLeewayM=.32f;   // Spatial dead-band past gravity boundary before opposite flip
    static constexpr float gravityFlipCooldownS=.75f; // Temporal hysteresis cooldown after a gravity orientation flip
    static constexpr bool isEscherFlightRoom(int id) noexcept {
        if(id<0 || junction(id) || isAnnex(id))return false;
        const int src=primaryPassage(id);
        return gallery(src) && (ordinal(src)%16)==6;
    }
    static constexpr bool gravityTransition(int a,int b) noexcept {
        if(a<0 || b<0 || a==b)return false;
        return gravityGate(a,b) || (isEscherFlightRoom(a) != isEscherFlightRoom(b));
    }
    static constexpr int exposureId(int id){
        if(gallery(id) && ordinal(id)%16==11)return -2;
        return hallId(id);
    }
    static constexpr bool isOutdoors(int id){
        if(id<0 || isBossArena(id))return false;
        if(isAnnex(id) && !blindEnd(id))return true;
        const int source=primaryPassage(id);
        const int streetBeat=gallery(source)?ordinal(source)%16:-1;
        return gallery(source) && streetBeat>=9 && streetBeat<=11;
    }
    static constexpr int part(int id){
        const int n=slot(id);
        return n==5?1:n==9?2:0;
    }
    static constexpr bool platformRoom(int id){
        return slot(id)==2 || slot(id)==10 || slot(id)==13;
    }
    static constexpr bool isSafeStart(int id){
        if(id<0 || junction(id) || isAnnex(id) || isBossArena(id) || gallery(primaryPassage(id)))return false;
        return id==0 || slot(id)==0;
    }
    static constexpr bool residentRoom(int id){
        if(id<=0 || isSafeStart(id) || isBossArena(id))return false;
        if(junction(id))return (id-junctionBase)%2==0;
        id=primaryPassage(id);
        if(isAnnex(id))return false;
        if(gallery(id)){const int b=ordinal(id)%16;return b!=11 && b!=12 && b!=14 && b!=15;}
        const int n=slot(id);
        return n==1 || n==3 || n==4 || n==5 || n==6 || n==8 || n==11 || n==12 || n==14 || n==15;
    }
    // Side loops rejoin the same station as their main-room counterpart.
    std::pair<int,int> floorStation(int id)const{
        const int d=district(id);
        const int first=(counts[2*d]+15)/16,last=(counts[2*d+1]+15)/16;
        const int total=11+first+last;
        if(isBossArena(id))return {total,total};
        if(parallel(id) || junction(id))return floorStation(primaryPassage(id));
        if(isAnnex(id))return floorStation(annexParent.at(id));
        if(gallery(id)){
            const bool outbound=(id-landmarkCount)%2;
            return {(outbound?first+10:2)+ordinal(id)/16,total};
        }
        const int n=slot(id);
        if(n==0)return {1,total};
        if(n==9)return {total-1,total};
        constexpr int equivalent[]{1,2,3,6,7,8};
        return {first+1+(n>=10?equivalent[n-10]:n),total};
    }
    int nextRoom(int id)const{
        // Boss Arenas terminate each single-floor delve with a Return Portal back to the City
        // (never direct floor-to-floor descent into floor + 1).
        if(isBossArena(id))return -1;
        if(auto it=streetNext.find(id);it!=streetNext.end())return it->second;
        if(isAnnex(id))return blindEnd(id)?-1:annexExit.at(id);
        if(id>=landmarkCount){
            const int wing=(id-landmarkCount)%16;
            return ordinal(id)+1<counts[wing]?id+16:roomId(district(id),wing%2?9:1);
        }
        const int n=slot(id),d=district(id);
        if(n==0 || n==8)return passage(2*d+(n==8),0);
        if(n==9)return bossArenaRoom(d);
        if(n==12 || n==15)return roomId(d,n==12?3:8);
        return roomId(d,n+1);
    }
    int previousRoom(int id)const{
        if(isBossArena(id))return roomId(id-bossArenaBase,9);
        if(auto it=streetBack.find(id);it!=streetBack.end())return it->second;
        if(isAnnex(id))return annexParent.at(id);
        if(id>=landmarkCount)return ordinal(id)?id-16:roomId(district(id),(id-landmarkCount)%2?8:0);
        const int n=slot(id),d=district(id);
        if(n==1 || n==9){const int wing=2*d+(n==9);return passage(wing,counts[wing]-1);}
        if(n==0)return -1;
        if(n==10 || n==13)return roomId(d,n==10?1:6);
        return roomId(d,n-1);
    }
    static constexpr int branchRoom(int id){
        const int n=slot(id),d=district(id);
        switch(n){case 1:return roomId(d,10);case 3:return roomId(d,12);
            case 6:return roomId(d,13);case 8:return roomId(d,15);default:return -1;}
    }
    static SpecialRoomGlyph specialRoomGlyphFor(uint32_t seed,int roomIndex){
        if(roomIndex<0)return SpecialRoomGlyph::None;
        if(isBossArena(roomIndex))return SpecialRoomGlyph::NextFloor;
        if(isAnnex(roomIndex)){
            if(roomIndex==reliquary(district(roomIndex)))return SpecialRoomGlyph::Reliquary;
            const auto svc=serviceFor(seed,roomIndex);
            if(svc==Service::Smithy)return SpecialRoomGlyph::Smithy;
            if(svc==Service::Sewing)return SpecialRoomGlyph::Sewing;
            return SpecialRoomGlyph::None;
        }
        if(slot(roomIndex)==9)return SpecialRoomGlyph::NextFloor;
        return SpecialRoomGlyph::None;
    }
    SpecialRoomGlyph specialRoomGlyph(int roomIndex) const {
        return specialRoomGlyphFor(key,roomIndex);
    }
    SpecialRoomGlyph doorwayGlyph(int fromRoom,int destRoom,bool isExitGate=false) const {
        if(destRoom<0){
            return (isExitGate && isBossArena(fromRoom))?SpecialRoomGlyph::NextFloor:SpecialRoomGlyph::None;
        }
        if(fromRoom>=0){
            const int fromFloor=district(fromRoom),destFloor=district(destRoom);
            if(destFloor>fromFloor)return SpecialRoomGlyph::NextFloor;
            if(destFloor<fromFloor)return SpecialRoomGlyph::None;
            if(isBossArena(fromRoom) && destRoom==roomId(fromFloor,9))return SpecialRoomGlyph::None;
        }
        return specialRoomGlyph(destRoom);
    }
    bool bossGateSealed(int floor) const {
        if(floor<0 || floor>=bossArenaCount)return false;
        return !unlockedBossGates[size_t(floor)];
    }
    bool bossGateSealed() const {
        return active.bossArena && bossGateSealed(active.bossFloor);
    }
    bool unlockBossGate(int floor){
        if(floor<0 || floor>=bossArenaCount)return false;
        if(unlockedBossGates[size_t(floor)])return false;
        unlockedBossGates[size_t(floor)]=true;
        if(active.bossArena && active.bossFloor==floor)active.bossGateSealed=false;
        ++version;
        return true;
    }
    void setBossGateUnlocked(int floor,bool unlocked){
        if(floor<0 || floor>=bossArenaCount)return;
        if(unlockedBossGates[size_t(floor)]==unlocked)return;
        unlockedBossGates[size_t(floor)]=unlocked;
        if(active.bossArena && active.bossFloor==floor)active.bossGateSealed=!unlocked;
        ++version;
    }
    uint8_t unlockedBossGateMask() const {
        uint8_t mask=0;
        for(int f=0;f<bossArenaCount;++f)if(unlockedBossGates[size_t(f)])mask|=uint8_t(1u<<f);
        return mask;
    }
    void restoreUnlockedBossGateMask(uint8_t mask){
        bool changed=false;
        for(int f=0;f<bossArenaCount;++f){
            const bool u=(mask&(1u<<f))!=0;
            if(unlockedBossGates[size_t(f)]!=u){unlockedBossGates[size_t(f)]=u;changed=true;}
        }
        if(active.bossArena && active.bossFloor>=0 && active.bossFloor<bossArenaCount)
            active.bossGateSealed=!unlockedBossGates[size_t(active.bossFloor)];
        if(changed)++version;
    }
    int bossArenaStage(int floor) const {
        if(floor<0 || floor>=bossArenaCount)return 0;
        return bossArenaStages[size_t(floor)];
    }
    int bossArenaStage() const {
        return active.bossArena?active.bossArenaStage:0;
    }
    float bossArenaStageTransition(int floor) const {
        if(floor<0 || floor>=bossArenaCount)return 1.f;
        return bossArenaTransitions[size_t(floor)];
    }
    float bossArenaStageTransition() const {
        return active.bossArena?active.bossArenaTransition:1.f;
    }
    bool setBossArenaStage(int floor,int stage,float transitionProgress=1.f){
        if(floor<0 || floor>=bossArenaCount)return false;
        const int clampedStage=std::clamp(stage,0,bossArenaStageCount-1);
        const float clampedT=std::clamp(transitionProgress,0.f,1.f);
        const int prevStage=bossArenaStages[size_t(floor)];
        const float prevT=bossArenaTransitions[size_t(floor)];
        if(prevStage==clampedStage && std::abs(prevT-clampedT)<1e-4f)return false;
        if(prevStage!=clampedStage)bossArenaPrevStages[size_t(floor)]=prevStage;
        bossArenaStages[size_t(floor)]=clampedStage;
        bossArenaTransitions[size_t(floor)]=clampedT;
        if(active.bossArena && active.bossFloor==floor){
            if(prevStage!=clampedStage){
                const Vec3 savedFeet=feet;
                build(std::nullopt);
                feet=active.safeArenaSpotNear(savedFeet);
            }else{
                active.bossArenaTransition=clampedT;
            }
        }
        ++version;
        return true;
    }
    bool setBossArenaTransition(int floor,float t){
        if(floor<0 || floor>=bossArenaCount)return false;
        const float clampedT=std::clamp(t,0.f,1.f);
        const float prevT=bossArenaTransitions[size_t(floor)];
        const bool endpoint=(clampedT<=0.f && prevT>0.f) || (clampedT>=1.f && prevT<1.f);
        if(!endpoint && std::abs(clampedT-prevT)<.02f)return false;
        bossArenaTransitions[size_t(floor)]=clampedT;
        if(active.bossArena && active.bossFloor==floor)active.bossArenaTransition=clampedT;
        ++version;
        return true;
    }
    bool setBossArenaTransition(float t){
        return active.bossArena?setBossArenaTransition(active.bossFloor,t):false;
    }
    Vec3 safeArenaSpotNear(Vec3 pos,float clearance=.42f) const {
        return active.safeArenaSpotNear(pos,clearance);
    }
    void resetBossArenaStages(){
        bool changed=false;
        for(int f=0;f<bossArenaCount;++f){
            if(bossArenaStages[size_t(f)]!=0 || bossArenaPrevStages[size_t(f)]!=0 || bossArenaTransitions[size_t(f)]<1.f-1e-4f){
                bossArenaStages[size_t(f)]=0;
                bossArenaPrevStages[size_t(f)]=0;
                bossArenaTransitions[size_t(f)]=1.f;
                changed=true;
            }
        }
        if(changed){
            if(active.bossArena){
                const Vec3 savedFeet=feet;
                build(std::nullopt);
                feet=active.safeArenaSpotNear(savedFeet);
            }
            ++version;
        }
    }
    uint32_t seed() const {return key;}
    explicit DungeonLayout(uint32_t seed,Playspace bounds={},bool expand=false):key(seed),expanded(expand){setBounds(bounds);}
    explicit DungeonLayout(Playspace bounds={},bool expand=false):DungeonLayout(generateRunSeed(),bounds,expand){}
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
        generateWings();generateAnnexes();generateStreets();generateBossArenas();shapeWalkingAisles();
        for(int d=0;d<8;++d)for(int slot:{2,10,13}){
            auto& route=routes[roomId(d,slot)];
            const auto a=route.front(),b=route.back(),chord=b-a;
            route={a,a+chord*.20f,a+chord*.5f,a+chord*.80f,b};
        }
        alignSeams();
        shapeSpiralTurrets();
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
        returnAnchor.reset();finished=completed;returnToCity=false;arrivedFromRoom=-1;gravityCooldown=0.f;gravityLockTarget=-1;load(roomIndex);
    }
    float gravityShiftCooldownRemaining() const noexcept { return gravityCooldown; }
    int gravityShiftLockTarget() const noexcept { return gravityLockTarget; }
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
        body.interrupt();previous.reset();canAdvance=false;canRetreat=false;canBranch=false;canCrossroad=false;crossingDeferred=false;jambDeferredGate=-1;arrivedFromRoom=-1;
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
    int currentFloor() const noexcept{return district(current);}
    bool complete() const{return finished;}
    bool returnToCityRequested() const noexcept{return returnToCity;}
    void clearReturnToCityRequest() noexcept{returnToCity=false;}
    bool bossReturnPortalActive() const noexcept{return active.bossArena && !bossGateSealed(active.bossFloor);}
    Vec3 bossReturnPortalCenter() const noexcept{return active.exit.center;}
    Vec3 bossReturnPortalOutward() const noexcept{return active.exit.forward;}
    uint64_t revision() const{return version;}
    static constexpr bool isSpiralStairRoom(int id){
        if(junction(id) || isAnnex(id) || parallel(id) || !gallery(id))return false;
        const int wing=(id-landmarkCount)%16;
        return (wing%2)==0 && ordinal(id)==3;
    }
    static constexpr bool isElevatorRoom(int id){
        if(id==8)return true;
        if(junction(id) || isAnnex(id) || parallel(id) || !gallery(id))return false;
        const int wing=(id-landmarkCount)%16;
        return (wing%2)==1 && ordinal(id)==2;
    }
    static constexpr bool isOneWayDropRoom(int id){
        if(!junction(id))return false;
        const int block=(id-junctionBase)/4,port=(id-junctionBase)%4;
        const int group=block/16,wing=block%16;
        return group==0 && (wing%2)==0 && port==2;
    }
    bool isSlopedRampRoom(int id) const {
        if(junction(id) || isAnnex(id) || parallel(id) || !gallery(id))return false;
        const int wing=(id-landmarkCount)%16;
        if((wing%2)==0 && ordinal(id)==4 && cloisters[wing])return true;
        if((wing%2)==1 && ordinal(id)==4 && !cloisters[wing-1] && cloisters[wing])return true;
        // Fallback when both wings of a district are circular (e.g. 2.8x2.6 m playspace):
        // the secondary wing's straight unbranched exit adapter becomes the sloped stone ramp.
        if((wing%2)==1 && !cloisters[wing-1] && !cloisters[wing] && counts[wing]>=2 && ordinal(id)==counts[wing]-1)return true;
        return false;
    }
    bool isCrawlArchBeat(int id) const {
        if(junction(id) || isAnnex(id) || parallel(id) || !gallery(id))return false;
        const int wing=(id-landmarkCount)%16;
        if((wing%2)==1 && ordinal(id)==1 && cloisters[wing])return true;
        if((wing%2)==1 && ordinal(id)==0 && !cloisters[wing])return true;
        return false;
    }
    const Carrier* carrier() const{return active.carrier?&*active.carrier:nullptr;}
    bool callCarrier(bool toUpper){
        if(!active.carrier)return false;
        auto& c=*active.carrier;
        if(c.aboard && c.moving)return false;
        c.requestCall(toUpper);
        return true;
    }
    void restoreCarrier(float progress,bool targetUpper,bool aboard) {
        if(!active.carrier||!std::isfinite(progress)||progress<0||progress>1)
            throw std::invalid_argument("Invalid pump cage checkpoint");
        auto& c=*active.carrier;
        c.progress=progress;c.easedProgress=Carrier::ease(progress);
        c.targetUpper=targetUpper;c.aboard=aboard;c.callRequested=false;
        c.moving=targetUpper?progress<1.f:progress>0.f;
        c.deckY=c.lowY+(c.highY-c.lowY)*c.easedProgress;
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
    struct CrossGateResult {
        Vec3 position{};       // Exact rigid-mapped position in toRoom coordinates.
        Vec3 direction{};      // Exact rigid-mapped direction in toRoom coordinates.
        Vec3 thresholdPos{};   // Walkable arrival position inside toRoom right past the crossed doorway.
        Vec3 inward{};         // Unit vector pointing INTO toRoom from the crossed doorway.
        Vec3 right{};          // Horizontal right axis when facing inward into toRoom.
        float halfWidth=0.f;   // Half-width of the crossed doorway in toRoom.
        float yawDelta=0.f;    // Horizontal yaw rotation (radians) from fromRoom frame to toRoom frame.
    };
    // Rigidly map a position and direction across the shared portal connecting fromRoom -> toRoom
    // (handles folded/rotated gates and entry vs exit/branch/crossroad sign flips identically to
    // the vista renderer). Returns std::nullopt if the rooms do not share a reciprocal doorway.
    std::optional<CrossGateResult> transformAcrossGate(int fromRoom,int toRoom,Vec3 pos,
                                                       Vec3 dir={0,0,1},float minInwardOffset=.65f) const {
        if(!containsRoom(fromRoom) || !containsRoom(toRoom) || fromRoom==toRoom)return std::nullopt;
        std::optional<DungeonLayout> fromScratch,toScratch;
        const DungeonRoom* fromPtr=(fromRoom==current)?&active:nullptr;
        if(!fromPtr){fromScratch.emplace(*this);fromScratch->enter(fromRoom);fromPtr=&fromScratch->room();}
        const DungeonRoom* toPtr=(toRoom==current)?&active:nullptr;
        if(!toPtr){toScratch.emplace(*this);toScratch->enter(toRoom);toPtr=&toScratch->room();}
        const auto src=fromPtr->gateTo(toRoom);
        const auto dst=toPtr->gateTo(fromRoom);
        if(!src || !dst)return std::nullopt;
        const Vec3 srcAcross{src->outward.z,0,-src->outward.x};
        const Vec3 delta=pos-src->center;
        const float lateral=iron::dot(delta,srcAcross);
        const float depth=iron::dot(delta,src->outward);
        const Vec3 mappedPos=dst->center+dst->right*lateral+dst->inward*depth+Vec3{0,delta.y,0};
        const Vec3 mappedDir=dst->right*iron::dot(dir,srcAcross)+dst->inward*iron::dot(dir,src->outward)+Vec3{0,dir.y,0};
        const float safeLat=std::clamp(lateral,-std::max(0.f,dst->halfWidth-.18f),std::max(0.f,dst->halfWidth-.18f));
        const float inwardDist=std::max(minInwardOffset,depth);
        Vec3 arrival=dst->center+dst->right*safeLat+dst->inward*inwardDist;
        arrival=toPtr->closest(arrival);
        arrival.y=toPtr->height(arrival.x,arrival.z);
        const float srcYaw=std::atan2(src->outward.x,src->outward.z);
        const float dstYaw=std::atan2(dst->inward.x,dst->inward.z);
        float yawDelta=dstYaw-srcYaw;
        while(yawDelta>iron::pi)yawDelta-=2.f*iron::pi;
        while(yawDelta<-iron::pi)yawDelta+=2.f*iron::pi;
        return CrossGateResult{mappedPos,mappedDir,arrival,dst->inward,dst->right,dst->halfWidth,yawDelta};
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
        if(dt>0.f && gravityCooldown>0.f)gravityCooldown=std::max(0.f,gravityCooldown-dt);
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
            const float lateral=v.z*trackedAxis.x-v.x*trackedAxis.z;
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
                // Allow generous two-sided approach before releasing the climb plane.
                const float station=active.routeStation(active.obstacle.center);
                const float from=active.routeStation(feet)-station,to=active.routeStation(desired)-station;
                if(std::min(from,to)>.85f || std::max(from,to)<-.85f){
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
            if(!allowCrossing && walking)crossingDeferred=true;
            const bool oneWayBlocksEntry=active.oneWayDrop && active.dropLedge && !active.dropLedge->onUpperLedge(feet);
            const bool bossBlocksExit=active.bossArena && bossGateSealed(active.bossFloor);
            const bool forward=!bossBlocksExit&&allowCrossing&&walking&&body.allowsExit(active.obstacle)&&floorExit&&crossed(active.exit,sweepFrom,sweepTo,1,stageHead.y,canAdvance,next);
            const bool reverse=!oneWayBlocksEntry&&allowCrossing&&walking&&body.allowsEntry(active.obstacle)&&floorEntry&&crossed(active.entry,sweepFrom,sweepTo,-1,stageHead.y,canRetreat,next);
            const bool branch=allowCrossing && walking && active.branch && crossed(*active.branch,rawOld,rawNext,1,stageHead.y,canBranch,next);
            const bool cross=allowCrossing && walking && active.crossroad && crossed(*active.crossroad,rawOld,rawNext,1,stageHead.y,canCrossroad,next);
            const int target=cross?active.crossroad->destination:forward?nextRoom(current):reverse?previousRoom(current):branch?active.branch->destination:-1;
            if(target>=0){
                const int fromRoom=current;
                const bool gravityFlip=gravityTransition(fromRoom,target);
                finished=false;
                returnToCity=false;
                // The receiving end, rather than the source port's label,
                // determines which end of its main route we enter.
                load(target,nextRoom(target)==current);
                arrivedFromRoom=fromRoom;
                if(gravityFlip){
                    gravityCooldown=gravityFlipCooldownS;
                    gravityLockTarget=fromRoom;
                }else if(gravityLockTarget>=0 && target!=gravityLockTarget){
                    gravityLockTarget=-1;
                }
                next=chart(stage);
                feet=active.closest(next);
                changed=true;
            }else{
                if(forward && active.bossArena && !bossGateSealed(active.bossFloor)){
                    returnToCity=true;
                    if(current==finalRoom)finished=true;
                }else if(forward && current==finalRoom){
                    finished=true;
                }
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
        // Gravity-shift return boundaries enforce BOTH a >= 0.75 s temporal cooldown
        // AND a >= 0.32 m physical stage-space dead-band radius from the threshold
        // (working cleanly across straight, corner-bent, and circular galleries!).
        const float band=std::min(.08f,active.halfWidth*.44f);
        auto approachBand=[&](const std::vector<Vec3>& path,bool front){
            if(path.size()<2)return band;
            const auto delta=front?path[1]-path.front():path.back()-path[path.size()-2];
            return std::min(band,iron::length(delta)*.25f);
        };
        auto gravityLeewayCleared=[&](int dest,Vec3 gateCenter){
            if(dest<0 || dest!=gravityLockTarget || !gravityTransition(current,dest))return true;
            if(gravityCooldown>0.f)return false;
            const Vec3 ds=galleryStageDelta(feet-gateCenter);
            return std::hypot(ds.x,ds.z)>=gravityEdgeLeewayM;
        };
        if(gravityLeewayCleared(active.exit.destination,active.exit.center) &&
           iron::dot(feet-active.exit.center,active.exit.forward)<-approachBand(active.path,false))
            canAdvance=true;
        if(gravityLeewayCleared(active.entry.destination,active.entry.center) &&
           iron::dot(feet-active.entry.center,active.entry.forward)>approachBand(active.path,true))
            canRetreat=true;
        if(active.crossroad && gravityLeewayCleared(active.crossroad->destination,active.crossroad->center) &&
           iron::dot(feet-active.crossroad->center,active.crossroad->forward)<-approachBand(active.crossroadPath,false))
            canCrossroad=true;
        if(active.branch && gravityLeewayCleared(active.branch->destination,active.branch->center) &&
           iron::dot(feet-active.branch->center,active.branch->forward)<-approachBand(active.branchPath,false))
            canBranch=true;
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
    int current=0,turn=0,arrivedFromRoom=-1,gravityLockTarget=-1;
    float gravityCooldown=0.f;
    uint64_t version=0;
    bool finished=false,returnToCity=false,canAdvance=false,canRetreat=false,canBranch=false,crossingDeferred=false;
    mutable int jambDeferredGate=-1;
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
    std::array<bool,bossArenaCount> unlockedBossGates{};
    std::array<int,bossArenaCount> bossArenaStages{};
    std::array<int,bossArenaCount> bossArenaPrevStages{};
    std::array<float,bossArenaCount> bossArenaTransitions{1.f,1.f,1.f,1.f,1.f,1.f,1.f,1.f};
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
        const float lateral=v.z*trackedAxis.x-v.x*trackedAxis.z;
        if(!sideFerry())return {lateral,0,-t*virtualSpan};
        // Board and disembark from the sides. Stepping across the deck
        // translates the ferry down its shaft. Fore/aft leaning stays 1:1.
        const float dock=boardingRun(),run=trackedSpan*.60f;
        const float x=t<.20f?dock*t/.20f:t>.80f?dock+run+dock*(t-.80f)/.20f:dock+run*ferryFraction(t);
        return {x,0,-virtualSpan*ferryFraction(t)+lateral};
    }
    Vec3 bound(Vec3 p) const {
        return {std::clamp(p.x,-area.width*.5f+margin/gainX,area.width*.5f-margin/gainX),0,
                std::clamp(p.z,-area.depth*.5f+margin/gainZ,area.depth*.5f-margin/gainZ)};
    }
    bool crossed(const Gate& gate,Vec3 old,Vec3 next,float sign,float eyeHeight,bool armed=true,std::optional<Vec3> boundedNext=std::nullopt) const{
        if(eyeHeight<.06f || eyeHeight>2.75f)return false;
        const Vec3 out=gate.forward*sign;
        const Vec3 side{-gate.forward.z,0,gate.forward.x};
        const float a=iron::dot(old-gate.center,out),b=iron::dot(next-gate.center,out);
        const float progress=b-a;
        Vec3 travel=next-old;travel.y=0;
        const float travelLen=iron::length(travel);
        if(travelLen<=1e-6f)return false;
        const bool gravEdge=gate.destination>=0 && gravityTransition(current,gate.destination);
        const bool gravReturnLock=gravEdge && gate.destination==gravityLockTarget;
        // Temporal hysteresis cooldown: strictly suppress opposite-direction gravity
        // re-triggers until gravityFlipCooldownS (>= 0.75 s) elapses after a flip.
        if(gravReturnLock && gravityCooldown>0.f)return false;
        // Hysteresis for freshly-entered (unarmed) thresholds: resting, head-sway,
        // or small threshold jitter never retriggers; plain walking doorways allow
        // deliberate retreat past 0.14m, while gravity-shift boundaries require a
        // full >= 0.32m spatial dead-band past the threshold before re-triggering.
        if(!armed){
            if(active.platform || active.carrier || gate.destination<0 || gate.destination!=arrivedFromRoom)return false;
            float deepBack=std::max(.14f,std::min(.24f,active.halfWidth*.22f));
            if(gravEdge){
                const Vec3 stageUnit=galleryStageDelta(out);
                const float stageLen=iron::length({stageUnit.x,0.f,stageUnit.z});
                const float chartPerStage=stageLen>1e-4f?(1.f/stageLen):1.f;
                deepBack=gravityEdgeLeewayM*std::max(1.f,chartPerStage);
            }
            if(b<deepBack || progress<=1e-5f)return false;
        }
        auto throatReachable=[&](Vec3 at){
            const float fOut=iron::dot(feet-gate.center,out);
            const float fLat=std::abs(iron::dot(feet-gate.center,side));
            const float maxBack=std::max(.55f,travelLen+.20f);
            if(fOut<-maxBack || fLat>gate.halfWidth+.45f)return false;
            if(active.lineOfSight(feet,at))return true;
            const float safeLat=std::clamp(iron::dot(at-gate.center,side),
                                           -std::max(0.f,gate.halfWidth-.02f),
                                            std::max(0.f,gate.halfWidth-.02f));
            const Vec3 inset=gate.center+side*safeLat-out*.02f;
            if(active.walkable(inset) && active.lineOfSight(feet,inset))return true;
            const Vec3 reached=active.walk(feet,inset);
            return std::hypot(reached.x-inset.x,reached.z-inset.z)<=.08f;
        };
        // 1. Standard plane crossing (including slow & diagonal crossings).
        const float jambBand=std::min(.42f,gate.halfWidth*.45f);
        if(a<seamTolerance && b>=-seamTolerance && progress>1e-6f){
            const float t=std::clamp(-a/progress,0.f,1.f);
            const Vec3 at=old+(next-old)*t;
            const float lat=std::abs(iron::dot(at-gate.center,side));
            if(lat<=gate.halfWidth+seamTolerance && throatReachable(at))
                return true;
        }
        const float maxOver=std::max(1.45f,.55f*std::max(gainX*routeGainX,gainZ*routeGainZ));
        if(gate.destination>=0 && b>=-seamTolerance && b<=maxOver){
            const float latNow=std::abs(iron::dot(next-gate.center,side));
            if(latNow>gate.halfWidth+seamTolerance && latNow<=gate.halfWidth+jambBand &&
               std::abs(iron::dot(feet-gate.center,side))<=gate.halfWidth+jambBand &&
               iron::dot(feet-gate.center,out)>=-.45f){
                const Vec3 hitWall=active.walk(feet,boundedNext.value_or(next));
                if(std::hypot(next.x-hitWall.x,next.z-hitWall.z)>=.005f)
                    jambDeferredGate=gate.destination;
            }
        }
        if(gate.destination>=0 && jambDeferredGate==gate.destination && b<-.12f)
            jambDeferredGate=-1;
        // 2. Recovery crossing when the tracked head already leaned past the gate
        //    plane (e.g. bumped a jamb shoulder off-center and slid sideways into
        //    the doorway opening, or paused/unpaused while resting at the threshold).
        //    Require `feet` itself to be seated right at this doorway throat so a
        //    folded interior corridor arm passing behind the gate plane can never
        //    falsely trigger a transition.
        if(b>=-seamTolerance && a<=maxOver){
            const float latOld=iron::dot(old-gate.center,side);
            const float latNext=iron::dot(next-gate.center,side);
            const float fOut=iron::dot(feet-gate.center,out);
            const float fLat=std::abs(iron::dot(feet-gate.center,side));
            if(std::abs(latNext)<=gate.halfWidth+seamTolerance && fLat<=gate.halfWidth+.25f){
                const Vec3 walked=active.walk(feet,boundedNext.value_or(next));
                const float wOut=iron::dot(walked-gate.center,out);
                const bool clampedPush=wOut>=-.35f && wOut<=maxOver && b>=wOut+.005f;
                const bool deferredPush=(crossingDeferred || !armed) && progress>1e-5f && progress>=travelLen*.25f &&
                    fOut>=-.35f && fOut<=maxOver;
                const bool movingIntoDoor=progress>1e-5f || std::abs(latOld)>gate.halfWidth+seamTolerance ||
                    (std::abs(latNext)<std::abs(latOld)-1e-5f && b>.005f);
                const bool jambSlide=gate.destination>=0 && jambDeferredGate==gate.destination &&
                    fOut>=-.35f && fOut<=maxOver && movingIntoDoor;
                const bool clampedSlide=clampedPush && movingIntoDoor;
                if(deferredPush || jambSlide || clampedSlide){
                    const Vec3 at=gate.center+side*std::clamp(latNext,-gate.halfWidth,gate.halfWidth);
                    if(throatReachable(at))return true;
                }
            }
        }
        return false;
    }
    static uint32_t mix(uint32_t n){
        n^=n>>16;n*=0x7feb352d;n^=n>>15;n*=0x846ca68b;return n^(n>>16);
    }
    // A narrow floor fits one broad turning bay. Neighbouring charts share a
    // physical threshold. Each gate is on a different side of the bay so the
    // two jambs and the third (branch) door cannot overlap.
    void generateBays(){
        const int rotation=int(mix(key)&3u);
        const unsigned pBits=mix(key^0x517cc1b7u)^mix(137u^0x517cc1b7u);
        // Four distinct 4-cycles x 2 foyer-turn phases x 2 branch chiralities
        // give varied starting rooms (left vs right turns, mirrored cross-links
        // and side loops) for every seed while keeping every district foyer on
        // a 90-degree turn so generateStreets() always has a free third face.
        constexpr int patterns[4][4]={{0,1,3,2},{0,2,1,3},{0,2,3,1},{0,3,1,2}};
        constexpr int phaseBase[4]={0,1,1,0};
        // Side never returned by branchGate for each (patternIdx, branchFlip).
        constexpr int unusedCrossSide[2][4]={{3,2,1,0},{0,3,2,1}};
        const int patternIdx=int(pBits&3u);
        const int phase=phaseBase[patternIdx]+int((pBits>>2)&1u)*2;
        const int branchFlip=int((pBits>>3)&1u);
        const int branchStep=branchFlip?3:1;
        const int crossSide=unusedCrossSide[branchFlip][patternIdx];
        const auto& pattern=patterns[patternIdx];
        std::array<int,4> unusedGate;
        auto port=[&](int side,int floor){
            const float x=(visual.width*.5f-margin)/gainX;
            const float z=(visual.depth*.5f-margin)/gainZ;
            const std::array<Vec3,4> points{{{0,0,-z},{x,0,0},{0,0,z},{-x,0,0}}};
            return points[(side+rotation+2*floor)%4];
        };
        auto mainGate=[&](int n){
            return pattern[(n+phase)%4];
        };
        auto branchGate=[&](int n){
            int side=(mainGate(n+1)+branchStep)%4;
            while(side==mainGate(n) || side==mainGate(n+1))side=(side+branchStep)%4;
            return side;
        };
        for(int id=0;id<landmarkCount;++id){
            const int d=district(id);
            int local=slot(id),base=d*10;
            int entry,exit,side=-1;
            if(local<10){
                entry=mainGate(base+local);exit=mainGate(base+local+1);
                if(branchRoom(id)>=0)side=branchGate(base+local);
            }else{
                int hub=base+(local<13?1:6);
                int a=branchGate(hub),b=branchGate(hub+2);
                int first=0;
                while(first==crossSide || first==a)++first;
                int second=0;
                while(second==crossSide || second==first || second==b)++second;
                const int gates[]{a,first,second,b};
                int section=(local-10)%3;
                entry=gates[section];exit=gates[section+1];
                if(sideDoor(id)>=0)side=crossSide;
            }
            routes[id]={port(entry,d),{},port(exit,d)};
            spurs[id].clear();
            if(side>=0)spurs[id]={{},port(side,d)};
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
                crossPaths[id]=crossPaths[other]={{},port(gate,d)};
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
        const bool mirror=((mix(key^0x517cc1b7u)^mix(137u^0x517cc1b7u))&1u)!=0;
        // Main corridors alternate between the two sides of the physical floor.
        // Their end tangents match across portals. Two independently reversible
        // circuits per district meet the main passage through its centre, with
        // their own turns and galleries on the very same tracked rectangle.
        for(int id=0;id<landmarkCount;++id){
            const int n=slot(id),d=district(id);
            const unsigned bits=mix(key+0x9e3779b9u*unsigned(id+1));
            auto& path=routes[id];auto& spur=spurs[id];path.clear();spur.clear();
            int rotation=int(mix(key)&3u)+(d>2?(mirror?3:1):0)+2*d;
            auto point=[&](float u,float v){
                if(mirror)u=-u;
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
                    // The level's pump cage turns one clean axial corner and aligns
                    // directly with floor 2's Boss Arena nave.
                    path.back()=point(0,0);path.push_back(point(0,-1));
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
            // Compact floors to ~50-80 m main-path travel (down from ~150-650 m)
            // while preserving all gallery beats (jump sill, gravity gate, escher,
            // needles, and outdoor rooftops) and street loops.
            constexpr double targetFloorMain=58.0;
            double landmarkMain=0.;
            for(int s=0;s<10;++s){
                const auto& lp=routes[roomId(wing/2,s)];
                for(size_t i=1;i<lp.size();++i)landmarkMain+=iron::length(lp[i]-lp[i-1]);
            }
            const bool primaryWing=(wing%2)==0;
            const bool circular=radius>=1.5f*aisle && !processional &&
                iron::pi*availableInner/std::max(gainX,gainZ)>=75.f/(maxPasses-2);
            const float cornerClearance=std::min({.18f,aisle,.12f*shortAxis});
            const float inset=margin+cornerClearance;
            const float rx=(visual.width*.5f-inset)/gainX,rz=(visual.depth*.5f-inset)/gainZ;
            const float diagonal=2*std::hypot(rx,rz);
            // Cloister average leg is (rx + rz). Including 2 adapters, seam leads,
            // and street junction groups (group 0 at n=0, group 1 at n=7 when N>=9),
            // a wing of N passages spans roughly (N + (N>=9 ? 6.5 : 3.5)) * (rx + rz).
            const double legAvg=std::max(.25,double(rx+rz));
            const int minWingCount=primaryWing && shortAxis<=3.0f?12:8;
            const double primaryBudget=std::max(double(minWingCount+6.5)*legAvg,
                std::clamp((targetFloorMain-landmarkMain)*.56,14.0,32.0));
            const double wingMainGoal=primaryWing
                ?primaryBudget
                :std::clamp(targetFloorMain-landmarkMain-primaryBudget,8.0,26.0);
            auto solveEvenCount=[&](double goal,double step,int minN){
                int n=int(std::lround(goal/step-6.5));
                if(n<9)n=int(std::lround(goal/step-3.5));
                n=((n+1)/2)*2;
                return std::clamp(n,minN,maxPasses);
            };
            const int maxCompactCount=solveEvenCount(wingMainGoal,legAvg,minWingCount);
            const int laps=diagonal>0 && rx>0 && rz>0?std::max(1,(maxCompactCount-2)/4):0;
            const bool cloister=!circular && diagonal>0 && rx>0 && rz>0 && maxCompactCount<=maxPasses;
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
            const double nonCloisterStep=circular?(iron::pi*radius/std::max(gainX,gainZ)):double(2.f*iron::length(gate));
            const int nonCloisterCount=solveEvenCount(wingMainGoal,std::max(.25,nonCloisterStep),minWingCount);
            beveledCorners[wing]=cloister && maxCompactCount>=8 && maxCompactCount<=maxPasses;
            const int chosenCount=cloister?maxCompactCount:nonCloisterCount;
            counts[wing]=std::max(counts[wing],chosenCount);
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
                if(cloisters[wing])host=passage(wing,1);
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
        const float shortAxis=std::min(visual.width,visual.depth);
        for(int wing=0;wing<16;++wing){
            if((wing%2)==1 && shortAxis>=2.1f && shortAxis<=3.0f)continue;
            int previous=-1;
            // Keep four-way entry junction + parallel outer-street loop (groups 0..1);
            // on 2.2-3.0 m room-scale playspaces keep group 0 on primary wing so
            // compacted floor main-path travel stays strictly within [50 m, 80 m].
            const int maxGroups=(shortAxis>=2.1f && shortAxis<=3.0f)?1:2;
            for(int group=0;group<maxGroups;++group){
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
                    float best=.01f;
                    for(int f=0;f<4;++f)if(f!=in && f!=straight){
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
                if(group%2==0 && ((group+1>=maxGroups) || (group==0?7:4*(group+1))+1>=counts[wing])){
                    crossPaths[detour]={{},ports[straight]};crossLinks[detour]=outer;
                    routes[outer]=lane(ports[right],right,ports[straight],straight);
                    streetNext[outer]=detour;
                }
                previous=outer;
            }
        }
    }
    void generateBossArenas(){
        if(int(routes.size())<addressLimit){routes.resize(addressLimit);spurs.resize(addressLimit);}
        for(int d=0;d<bossArenaCount;++d){
            const int id=bossArenaRoom(d);
            const Vec3 pIn=routes[roomId(d,9)].back();
            const Vec3 pOut=(d<bossArenaCount-1)?routes[roomId(d+1,0)].front():Vec3{-pIn.x,0.f,-pIn.z};
            routes[id]={pIn,Vec3{0.f,0.f,0.f},pOut};
            spurs[id].clear();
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
            for(int n=3;beveledCorners[wing] && n+2<counts[wing];++n){
                const int a=passage(wing,n),b=passage(wing,n+1);
                auto plain=[&](int id){
                    if(isSpiralStairRoom(id) || isSlopedRampRoom(id) || isElevatorRoom(id) || isCrawlArchBeat(id))return false;
                    const int beat=ordinal(primaryPassage(id))%16;
                    const bool bevelBeat=(!residentRoom(id)) || beat==3 || beat==4;
                    return containsRoom(id) && routes[id].size()==2 && bevelBeat && !isOutdoors(id) &&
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
                // Give Boss Arenas a straight axial nave into/out of both portals.
                const Vec3 prefDir=isBossArena(other)?(bv*-1.f):av;
                Vec3 direction=std::abs(prefDir.x)>std::abs(prefDir.z)?Vec3{prefDir.x>=0?1.f:-1.f,0,0}:Vec3{0,0,prefDir.z>=0?1.f:-1.f};
                auto gate=(point(*a)+point(*b))*.5f;
                gate.x=std::clamp(gate.x,-bx+landing,bx-landing);
                gate.z=std::clamp(gate.z,-bz+landing,bz-landing);
                place(*a,gate,gate-direction*landing);
                place(*b,gate,gate+direction*landing);
            }
        }
    }
    // Shape primary-wing spiral staircase turrets (ordinal 3) AFTER alignSeams()
    // so both reciprocal doorway endpoints and inward seam leads stay 100% locked,
    // with zero acute hairpins on any rectangular or square playspace.
    void shapeSpiralTurrets(){
        const float bx=area.width*.5f-margin/gainX,bz=area.depth*.5f-margin/gainZ;
        for(int wing=0;wing<16;wing+=2){
            if(!cloisters[wing] || counts[wing]<=4)continue;
            const int id=passage(wing,3);
            if(!containsRoom(id) || sideDoor(id)>=0 || crossroadDoor(id)>=0)continue;
            auto& route=routes[id];
            if(route.size()<2)continue;
            const Vec3 p0=route.front(),pLast=route.back();
            const Vec3 p1=route.size()>=3?route[1]:p0;
            const Vec3 pPrev=route.size()>=4?route[route.size()-2]:pLast;
            const Vec3 span=pLast-p0;
            const bool alongX=std::abs(span.x)>std::abs(span.z);
            const float gAlong=alongX?gainX:gainZ,gPerp=alongX?gainZ:gainX;
            const Vec3 T=alongX?Vec3{span.x>=0?1.f:-1.f,0,0}:Vec3{0,0,span.z>=0?1.f:-1.f};
            const float edge=alongX?p0.z:p0.x;
            const Vec3 N=alongX?Vec3{0,0,edge>0?-1.f:1.f}:Vec3{edge>0?-1.f:1.f,0,0};
            // Place the baseline at the outer-most perpendicular coordinate of p1/pPrev
            // so neither seam lead ever makes an acute (>90 deg) hairpin back toward the edge.
            const float vBase=std::min(iron::dot(p1,N),iron::dot(pPrev,N));
            const float u0=iron::dot(p1,T),u1=iron::dot(pPrev,T);
            const float uSpan=u1-u0;
            if(uSpan<=.15f)continue;
            const float lVis=uSpan*gAlong;
            const float limPerp=alongX?bz:bx;
            const float availStage=std::max(0.f,limPerp-vBase-.04f);
            const float availVis=availStage*gPerp;
            const float halfCore=std::min(.30f*lVis,availVis*.90f);
            if(halfCore<=.08f)continue;
            const float r1Vis=.45f*halfCore,rTurretVis=.55f*halfCore;
            const float uMid=.5f*(u0+u1);
            auto pt=[&](float uVis,float vVis){
                return T*(uMid+uVis/gAlong)+N*(vBase+vVis/gPerp);
            };
            std::vector<Vec3> curve;
            auto append=[&](Vec3 q){if(curve.empty() || iron::length(q-curve.back())>.025f)curve.push_back(q);};
            append(p0);
            if(route.size()>=3)append(p1);
            if(std::abs(iron::dot(p1,N)-vBase)>.03f)append(T*u0+N*vBase);
            append(pt(-(r1Vis+rTurretVis),0.f));
            for(int k=1;k<=4;++k){
                const float ang=-iron::pi*.5f+iron::pi*.5f*float(k)/4.f;
                append(pt(-(r1Vis+rTurretVis)+r1Vis*std::cos(ang),r1Vis+r1Vis*std::sin(ang)));
            }
            for(int k=1;k<=16;++k){
                const float ang=iron::pi-iron::pi*float(k)/16.f;
                append(pt(rTurretVis*std::cos(ang),r1Vis+rTurretVis*std::sin(ang)));
            }
            for(int k=1;k<=4;++k){
                const float ang=iron::pi+iron::pi*.5f*float(k)/4.f;
                append(pt((r1Vis+rTurretVis)+r1Vis*std::cos(ang),r1Vis+r1Vis*std::sin(ang)));
            }
            if(std::abs(iron::dot(pPrev,N)-vBase)>.03f)append(T*u1+N*vBase);
            if(route.size()>=4 && iron::length(pPrev-curve.back())>.025f)curve.push_back(pPrev);
            if(iron::length(pLast-curve.back())>.002f)curve.push_back(pLast);
            else curve.back()=pLast;
            route=std::move(curve);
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
            auto stretchLeg=[&](Vec3 leg,float minLeg){
                if(std::abs(leg.x)>std::abs(leg.z) && std::abs(leg.x*gainX)>.001f)
                    routeGainX=std::max(routeGainX,minLeg/std::abs(leg.x*gainX));
                else if(std::abs(leg.z*gainZ)>.001f)
                    routeGainZ=std::max(routeGainZ,minLeg/std::abs(leg.z*gainZ));
            };
            const auto lastLeg=path.back()-path[path.size()-2];
            stretchLeg(lastLeg,2*width+.65f);
            // Also guarantee any fallback axis-aligned ladder leg (e.g. gallery beat==5)
            // has generous two-sided landing clearance (>= 1.85 m).
            if(std::min(std::abs(lastLeg.x),std::abs(lastLeg.z))>.001f || length(lastLeg)<.55f){
                size_t bestLeg=path.size()-1;
                float bestLen=-1.f;
                for(size_t k=1;k<path.size();++k){
                    const auto leg=path[k]-path[k-1];
                    if(std::min(std::abs(leg.x),std::abs(leg.z))>.001f)continue;
                    if(length(leg)>bestLen){bestLen=length(leg);bestLeg=k;}
                }
                stretchLeg(path[bestLeg]-path[bestLeg-1],std::max(2*width+.65f,1.85f));
            }
        }
        const int source=primaryPassage(i);
        if(gallery(source)){
            const float gs=galleryScale((source-landmarkCount)%16);
            routeGainX=std::max(routeGainX,gs);
            routeGainZ=std::max(routeGainZ,gs);
        }
        if(isSpiralStairRoom(i)){
            const int wing=(source-landmarkCount)%16;
            const float rawH=galleryWidths[wing]*galleryScale(wing);
            const float hRoom=cloisters[wing]?std::min(.80f,rawH):rawH;
            const auto& track=routes[i];
            if(track.size()>4){
                const Vec3 a=track.front(),b=track.back();
                const Vec3 aVis{a.x*gainX,0,a.z*gainZ},bVis{b.x*gainX,0,b.z*gainZ};
                const Vec3 chord=bVis-aVis;
                const float cLen=iron::length(chord);
                const Vec3 T=cLen>1e-4f?chord*(1.f/cLen):Vec3{1,0,0};
                const Vec3 N{-T.z,0,T.x};
                float maxPerp=0.f;
                for(const auto& p:track){
                    const Vec3 pVis{p.x*gainX,0,p.z*gainZ};
                    maxPerp=std::max(maxPerp,std::abs(iron::dot(pVis-aVis,N)));
                }
                if(maxPerp>.05f){
                    float needed=cloisters[wing]
                        ?std::max((hRoom*1.28f)/(.45f*maxPerp),(hRoom+.54f)/(.55f*maxPerp))
                        :(hRoom+.54f)/maxPerp;
                    // Guarantee EVERY mitred sector along the spiral polyline stays
                    // strictly convex regardless of seam-lead length or playspace aspect.
                    auto vis=[&](Vec3 p){return Vec3{p.x*gainX,0,p.z*gainZ};};
                    std::vector<float> tanHalf(track.size(),0.f);
                    for(size_t k=1;k+1<track.size();++k){
                        const Vec3 d0=iron::unit(vis(track[k])-vis(track[k-1]));
                        const Vec3 d1=iron::unit(vis(track[k+1])-vis(track[k]));
                        const float c=std::clamp(iron::dot(d0,d1),-.95f,1.f);
                        const float half=std::acos(c)*.5f;
                        tanHalf[k]=std::tan(half);
                    }
                    for(size_t k=1;k<track.size();++k){
                        const float segLen=iron::length(vis(track[k])-vis(track[k-1]));
                        const float mitreNeed=hRoom*(tanHalf[k-1]+tanHalf[k]);
                        if(segLen>.005f && mitreNeed>.001f){
                            needed=std::max(needed,(mitreNeed*1.18f)/segLen);
                        }
                    }
                    routeGainX=routeGainZ=std::max({routeGainX,routeGainZ,needed});
                }
            }
        }
        if(isSlopedRampRoom(i)){
            const auto& track=routes[i];
            const Vec3 delta=track.back()-track.front();
            const float spanX=std::abs(delta.x)*gainX,spanZ=std::abs(delta.z)*gainZ;
            const float minRampSpan=5.6f;
            if(spanX>=spanZ && spanX>.01f)routeGainX=std::max(routeGainX,minRampSpan/spanX);
            else if(spanZ>.01f)routeGainZ=std::max(routeGainZ,minRampSpan/spanZ);
        }
        if(isElevatorRoom(i)){
            const auto& track=routes[i];
            size_t bestLeg=1;float bestSpan=0.f;
            for(size_t k=1;k<track.size();++k){
                const Vec3 d=track[k]-track[k-1];
                if(i==8 && std::min(std::abs(d.x),std::abs(d.z))>=.01f)continue;
                const float s=std::hypot(d.x*gainX,d.z*gainZ);
                if(s>bestSpan){bestSpan=s;bestLeg=k;}
            }
            const Vec3 d=track[bestLeg]-track[bestLeg-1];
            const float minShaftRun=(i==8)?std::max(2.6f,width*4.4f):4.8f;
            if(std::abs(d.x)>=std::abs(d.z) && std::abs(d.x)*gainX>.01f)
                routeGainX=std::max(routeGainX,minShaftRun/(std::abs(d.x)*gainX));
            else if(std::abs(d.z)*gainZ>.01f)
                routeGainZ=std::max(routeGainZ,minShaftRun/(std::abs(d.z)*gainZ));
        }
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
            if(isSpiralStairRoom(i) || (!junction(i) && gallery(source) && !cloisters[(source-landmarkCount)%16] && routes[i].size()>3)){
                // Preserve the bend radius and the inner wall of a swept gallery or spiral turret.
                routeGainX=routeGainZ=std::max(routeGainX,routeGainZ);
            }
        }
        // These bays use the entire surveyed rectangle as a room, keeping
        // head-relative reach and stereo rigid as in the resident patrols.
        if(grandBay(i)){
            routeGainX=std::max(routeGainX,4.8f/(visual.width-2*margin));
            routeGainZ=std::max(routeGainZ,4.8f/(visual.depth-2*margin));
        }
        if(isBossArena(i)){
            // Map the full calibrated playspace onto a grand vaulted arena (~11.6 m span)
            // so flanking aisles, stone columns, destructible cover and towering floor bosses
            // stay continuously navigable across all playspaces (2.0x1.5 through 4.0x4.0+).
            routeGainX=std::max(routeGainX,11.6f/std::max(.1f,visual.width-2*margin));
            routeGainZ=std::max(routeGainZ,11.6f/std::max(.1f,visual.depth-2*margin));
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
            // Align the rolling floor's stage-to-world yaw with entry.forward (-Z)
            // and the side ferry's yaw with entry.forward (+X) so crossing the
            // entry/exit thresholds has zero 180-degree yaw snap and walking forward
            // moves naturally along the corridor in the player's facing direction.
            platformYaw=(sideFerry()?iron::pi*.5f:iron::pi)-std::atan2(chord.x,chord.z);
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
            c.easedProgress=Carrier::ease(c.progress);
            c.targetUpper=c.progress==1.f;c.deckY=c.lowY+(c.highY-c.lowY)*c.easedProgress;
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
            // Automatic recall if player approaches the shaft from the opposite landing.
            const float distToShaft=iron::dot(feet-c.center,axis)-c.halfWidth;
            const bool dockedHere=!c.moving && (landingUpper?c.progress>=1.f-1e-4f:c.progress<=1e-4f);
            if(!dockedHere && !c.moving && distToShaft>=0.f && distToShaft<.95f){
                c.requestCall(landingUpper);
            }
            if(c.contains(feet)||(!acquiring && c.upperLanding(feet)!=wasUpper)){
                const bool here=!c.moving && (landingUpper?c.progress==1.f:c.progress==0.f);
                if(!here){
                    if(!c.moving){c.targetUpper=landingUpper;c.moving=true;c.callRequested=true;}
                    feet=c.clampToDeck(feet)+axis*(.008f+c.halfWidth-
                        iron::dot(c.clampToDeck(feet)-c.center,axis));
                    feet.y=landingUpper?c.highY:c.lowY;
                    dockDelay=0;
                }else if(c.contains(raw,-c.halfWidth*.20f)){
                    feet=c.clampToDeck(feet);
                    dockDelay+=dt;
                    if(dockDelay>=.20f){
                        c.aboard=true;c.targetUpper=!landingUpper;c.moving=true;c.callRequested=false;
                        cabinArmed=true;dockDelay=0;
                    }
                }else{
                    feet=c.clampToDeck(feet);dockDelay=0;
                }
            }else dockDelay=0;
        }
        if(c.moving && dt>0){
            const float dur=std::max(1.5f,c.travelTime);
            c.progress=std::clamp(c.progress+(c.targetUpper?dt:-dt)/dur,0.f,1.f);
            if(c.progress==0.f||c.progress==1.f){c.moving=false;c.callRequested=false;}
        }
        c.easedProgress=Carrier::ease(c.progress);
        c.deckY=c.lowY+(c.highY-c.lowY)*c.easedProgress;
        updateDeck(c);
        if(c.aboard||c.contains(feet))feet.y=c.deckY;
        else feet.y=c.upperLanding(feet)?c.highY:c.lowY;
    }
    void build(std::optional<Vec3> arrival){
        auto previousCar=arrival?active.carrier:std::nullopt;
        active={};active.service=serviceFor(key,current);active.specialGlyph=specialRoomGlyph(current);active.index=current;active.level=district(current);active.part=part(current);
        active.bossArena=isBossArena(current);
        active.bossFloor=bossFloor(current);
        active.bossGateSealed=active.bossArena && bossGateSealed(active.bossFloor);
        if(active.bossArena && active.bossFloor>=0 && active.bossFloor<bossArenaCount){
            active.bossArenaStage=bossArenaStages[size_t(active.bossFloor)];
            active.bossArenaPrevStage=bossArenaPrevStages[size_t(active.bossFloor)];
            active.bossArenaTransition=bossArenaTransitions[size_t(active.bossFloor)];
        }
        const int source=primaryPassage(current);
        active.safeRoom=isSafeStart(current);
        active.brokenWall=isAnnex(current) && !blindEnd(current);
        // Three contiguous stations share a rooftop walk. Parallel streets
        // carry the same weather through their adjoining crossroads.
        const int streetBeat=gallery(source)?ordinal(source)%16:-1;
        active.outdoors=active.brokenWall || (gallery(source) && streetBeat>=9 && streetBeat<=11);
        // Keep window-ambush and doppelganger eligibility curated & non-overlapping
        // (3-4 window-ambush rooms and 1-3 doppelganger rooms per compacted floor)
        // so both setpieces stay memorable without firing constantly.
        const bool isLandmarkAmbush=current<landmarkCount &&
            (slot(current)==3 || slot(current)==7 || slot(current)==12);
        const bool isGalleryAmbush=gallery(current) && !parallel(current) && streetBeat==2 && !isElevatorRoom(current);
        active.windowAmbushEligible=!active.bossArena && !active.safeRoom && !active.outdoors && !isAnnex(current) &&
            !platformRoom(current) && !isElevatorRoom(current) && !isSpiralStairRoom(current) && !isOneWayDropRoom(current) &&
            (isLandmarkAmbush || isGalleryAmbush);
        // Keep 1-3 doppelganger-eligible mirror rooms per compacted floor
        // (port-1 merge junctions + occasional quiet gallery chamber),
        // keeping chamber 0 safe and chamber 11 controlled purely by falseGlassRoll.
        const bool isDoppelJunction=junction(current) && (((current-junctionBase)%4)==1);
        const bool isQuietGallery=gallery(current) && !parallel(current) && streetBeat==14;
        active.doppelgangerEligible=!active.bossArena && !active.safeRoom && !active.outdoors && !isAnnex(current) &&
            !residentRoom(current) && !platformRoom(current) && current!=11 &&
            (isDoppelJunction || isQuietGallery);
        const int wing=gallery(source) && !junction(current)?(source-landmarkCount)%16:-1;
        auto roomHalfWidth=[&](int id){
            if(id<0)return width;
            if(isBossArena(id))return std::max(width,.92f);
            const int src=primaryPassage(id);
            const int w=gallery(src) && !junction(id)?(src-landmarkCount)%16:-1;
            if(junction(id))return 1.20f;
            if(w>=0){
                const float gw=galleryWidths[w]*galleryScale(w);
                return (isSpiralStairRoom(id) && cloisters[w])?std::min(.80f,gw):gw;
            }
            return width;
        };
        auto gateHalfWidth=[&](int dest){
            const float own=roomHalfWidth(current);
            if(dest<0 || !containsRoom(dest))return own;
            return std::min(own,roomHalfWidth(dest));
        };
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
        const float h=active.halfWidth=roomHalfWidth(current);
        if(active.bossArena){
            const int f=active.bossFloor;
            const float springOff=4.15f+.08f*float(f%5);
            const float vaultRise=.85f+.06f*float((f+2)%4);
            active.ceilingHeight=springOff+vaultRise; // 5.00..5.50 m tall vaulted cathedral hall
        }else{
            active.ceilingHeight=2.32f+std::clamp(h*.84f,.24f,.70f);
        }
        for(auto stage:routes[current])active.path.push_back(chart(stage));
        auto& path=active.path;
        active.entry={path.front(),iron::unit(path[1]-path.front()),gateHalfWidth(previousRoom(current)),previousRoom(current)};
        active.exit={path.back(),iron::unit(path.back()-path[path.size()-2]),gateHalfWidth(nextRoom(current)),nextRoom(current)};
        if(movingBay()){
            if(sideFerry())active.navigableBounds={0.f,path.back().x,-virtualSpan-h,h};
            else active.navigableBounds={-width,width,-virtualSpan,0.f};
        }else{
            const auto nbA=chart({-area.width*.5f,0,-area.depth*.5f});
            const auto nbB=chart({area.width*.5f,0,area.depth*.5f});
            active.navigableBounds={std::min(nbA.x,nbB.x),std::max(nbA.x,nbB.x),
                                    std::min(nbA.z,nbB.z),std::max(nbA.z,nbB.z)};
        }
        active.hasNavigableBounds=true;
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
        // Junction geometry needs the union of all aisles. A newly bent main
        // path alone is insufficient to classify this chamber as an unbranched sweep.
        const bool hasSideAisle=!spurs[current].empty() || crossroadDoor(current)>=0;
        const bool spiralRoom=isSpiralStairRoom(current) && !hasSideAisle && path.size()>4;
        const bool shapedAisle=wing>=0 && cloisters[wing] && ordinal(source)>0 &&
            ordinal(source)+1<counts[wing] && path.size()>2;
        if(wing>=0 && !hasSideAisle && !isElevatorRoom(current) && !isSlopedRampRoom(current) &&
           (spiralRoom || (!cloisters[wing] && path.size()>3) || shapedAisle)){
            const auto axis=iron::unit(path.back()-path.front());
            const bool arc=!spiralRoom && !shapedAisle && std::abs(iron::dot(active.entry.forward,axis))<.35f;
            active.roundGallery=arc;
            active.roundEntry=arc && ordinal(source)>1 && !junction(previousRoom(current));
            active.roundExit=arc && ordinal(source)+2<counts[wing] && !junction(nextRoom(current));
            const auto mid=path.size()/2;
            if(spiralRoom){
                // Derive the exact circular turret parameters in world space so
                // central newel column, radial wedge treads and heightAt() match 1:1.
                const Vec3 a=path.front(),b=path.back(),chord=b-a;
                const float cLen=iron::length(chord);
                const Vec3 T=cLen>1e-4f?chord*(1.f/cLen):Vec3{1,0,0};
                Vec3 N{-T.z,0,T.x};
                float bestSigned=0.f;
                Vec3 apex=path[mid];
                for(const auto& p:path){
                    const float s=iron::dot(p-a,N);
                    if(std::abs(s)>std::abs(bestSigned)){bestSigned=s;apex=p;}
                }
                if(bestSigned<0.f){N=N*-1.f;bestSigned=-bestSigned;}
                float minS=1e9f,maxS=-1e9f;
                for(const auto& p:path){
                    const float s=iron::dot(p-a,N);
                    minS=std::min(minS,s);maxS=std::max(maxS,s);
                }
                const float totalSpan=maxS-minS;
                if(totalSpan>.20f){
                    const Vec3 midAB=(a+b)*.5f;
                    const float rW=cloisters[wing]?(.55f*totalSpan):bestSigned;
                    // Derive turret center directly from the exact 90-degree arc apex
                    // so innerRadius/outerRadius match the circular strip to < 0.1 mm.
                    const Vec3 cTurret=cloisters[wing]?(apex-N*rW):midAB;
                    const Vec3 pStart=cloisters[wing]?(cTurret-T*rW):a;
                    const float startAng=std::atan2(pStart.z-cTurret.z,pStart.x-cTurret.x);
                    const float midAng=std::atan2(apex.z-cTurret.z,apex.x-cTurret.x);
                    float dAng=midAng-startAng;
                    while(dAng>iron::pi)dAng-=2.f*iron::pi;
                    while(dAng<-iron::pi)dAng+=2.f*iron::pi;
                    const float dir=dAng>=0.f?1.f:-1.f;
                    const float riseH=2.40f+.12f*float((unsigned(active.level)+(key%5u))%6u);
                    SpiralStair sp;
                    sp.center={cTurret.x,0.f,cTurret.z};
                    sp.innerRadius=std::max(.34f,rW-h);
                    sp.outerRadius=rW+h;
                    sp.lowY=0.f;
                    sp.highY=riseH;
                    sp.startAngle=startAng;
                    sp.sweepAngle=dir*iron::pi;
                    sp.stepCount=16;
                    sp.descending=false;
                    active.spiralStair=sp;
                }
            }else if(beat==2 || beat==5 || beat==7){
                const auto prevDir=iron::unit(path[mid]-path[mid-1]);
                const auto nextDir=iron::unit(path[mid+1]-path[mid]);
                const auto f=iron::unit(path[mid+1]-path[mid-1]);
                const bool straightMid=iron::dot(prevDir,nextDir)>.995f &&
                    length(path[mid]-path[mid-1])>=.70f && length(path[mid+1]-path[mid])>=.70f;
                if(beat==5 && straightMid){
                    const float riseL=BodyObstacle::ladderRiseFor(key,active.level,slot(current));
                    active.obstacle={BodyMove::Ladder,path[mid],f,h,.06f,.10f,riseL};
                }else if(isCrawlArchBeat(current) && !arc && !active.escherFlight && !active.outdoors && straightMid &&
                         length(path[mid]-path.front())>=.85f && length(path[mid]-path.back())>=.85f){
                    active.obstacle={BodyMove::Duck,path[mid],f,h,.18f,1.22f,0.f};
                }else if(beat!=5 && !arc && !active.escherFlight && !active.outdoors && straightMid &&
                         length(path[mid]-path.front())>=.85f && length(path[mid]-path.back())>=.85f){
                    // Low masonry vault wall (~0.62m high) on a clear straight single-aisle span.
                    active.obstacle={BodyMove::Hop,path[mid],f,h,.12f,.62f,0.f};
                }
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
                    if(active.spiralStair){
                        const auto& sp=*active.spiralStair;
                        lastLeft.y=sp.heightAt(lastLeft.x,lastLeft.z);
                        lastRight.y=sp.heightAt(lastRight.x,lastRight.z);
                        left.y=sp.heightAt(left.x,left.z);
                        right.y=sp.heightAt(right.x,right.z);
                    }else{
                        const float y=(active.obstacle.kind==BodyMove::Ladder && i>mid)?active.obstacle.rise:active.escherFlight?1.12f*float(i-1)/(path.size()-2):0;
                        lastLeft.y=lastRight.y=left.y=right.y=y;
                    }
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
                active.entry.center.y=path.front().y;
                active.exit.center.y=path.back().y;
                if(active.escherFlight || active.obstacle.kind==BodyMove::Ladder || active.spiralStair)active.roundEntry=active.roundExit=false;
                // Seal end-wall shoulders whenever a swept sector corridor meets a
                // narrower doorway (e.g. 1.51m gallery meeting a 1.20m junction).
                auto capEndCheeks=[&](const Gate& g,Vec3 inwardDir,float y){
                    if(g.halfWidth>=h-.005f)return;
                    const Vec3 leftDir{-inwardDir.z,0,inwardDir.x};
                    Vec3 c=g.center;c.y=y;
                    // Inward horizontal normal of edge (a->b) is unit({-(b.z-a.z),0,b.x-a.x}).
                    // Running from +leftDir toward -leftDir gives inward normal == +inwardDir.
                    active.edges.push_back({c+leftDir*h,c+leftDir*g.halfWidth,Surface::Stone});
                    active.edges.push_back({c-leftDir*g.halfWidth,c-leftDir*h,Surface::Stone});
                };
                capEndCheeks(active.entry,active.entry.forward,active.sectors.front().corners[0].y);
                if(!blindEnd(current))
                    capEndCheeks(active.exit,active.exit.forward*-1.f,active.sectors.back().corners[1].y);
                return;
            }
            active.sectors.clear();active.edges.clear();
            active.obstacle={};
            active.spiralStair.reset();
            active.roundGallery=active.roundEntry=active.roundExit=false;
        }
        for(auto point:spurs[current])active.branchPath.push_back(chart(point));
        if(!active.branchPath.empty()){
            auto& arm=active.branchPath;
            const int dest=sideDoor(current);
            active.branch=Gate{arm.back(),iron::unit(arm.back()-arm[arm.size()-2]),gateHalfWidth(dest),dest};
        }
        if(crossroadDoor(current)>=0){
            for(auto point:crossPaths.at(current))active.crossroadPath.push_back(chart(point));
            const auto& arm=active.crossroadPath;
            const int dest=crossroadDoor(current);
            active.crossroad=Gate{arm.back(),iron::unit(arm.back()-arm[arm.size()-2]),gateHalfWidth(dest),dest};
        }
        if(isElevatorRoom(current)){
            // Fit the cage to a real straight section with dry floor on both
            // sides. The first/last interior vertices may be short seam leads.
            size_t leg=0;float bestLegLen=-1.f;
            if(current==8){
                for(size_t i=1;i<path.size();++i){
                    const Vec3 d=path[i]-path[i-1];
                    const float l=length(d);
                    const bool axial=std::min(std::abs(d.x),std::abs(d.z))<.01f;
                    if(axial && l>bestLegLen){bestLegLen=l;leg=i;}
                }
            }
            if(leg==0){
                leg=1;
                for(size_t i=2;i<path.size();++i)
                    if(length(path[i]-path[i-1])>length(path[leg]-path[leg-1]))leg=i;
            }
            const auto axis=iron::unit(path[leg]-path[leg-1]);
            const float legLen=length(path[leg]-path[leg-1]);
            Vec3 carCenter=(path[leg]+path[leg-1])*.5f;
            float cageHalf=current==8?std::min(h,legLen*.25f):std::min({h,1.05f,legLen*.26f});
            if(current==8){
                // Keep both entry (lower) and exit (upper) landings strictly outside
                // the cage footprint so upperLanding(exit) & elevator docking always hold.
                const float exitAlong=iron::dot(path.back()-carCenter,axis);
                const float entryAlong=iron::dot(carCenter-path.front(),axis);
                const float minClear=std::min(exitAlong,entryAlong);
                if(minClear>0.f)cageHalf=std::min(cageHalf,std::max(.14f,minClear-.06f));
            }
            Carrier car{carCenter,axis,axis,cageHalf};
            if(current==8){
                car.highY=2.40f;
                car.travelTime=3.0f;
            }else{
                car.highY=2.65f+.14f*float((unsigned(active.level)+(key%5u))%6u);
                car.travelTime=std::clamp(car.highY/.85f,3.0f,4.1f);
            }
            active.carrier=previousCar.value_or(car);
        }
        if(isOneWayDropRoom(current) && !active.carrier && !active.platform){
            // Place a dramatic sheer one-way stone drop-off ledge across the longest
            // main axis of detour junction rooms so entry is ALWAYS strictly on the
            // upper ledge (side < 0, highY) and exit (+ crossroad if present) are
            // ALWAYS strictly on the lower chamber floor (side > 0, lowY), even when
            // alignSeams() folds a short entry lead on rectangular/circular playspaces.
            size_t bestLeg=1;float bestLen=0.f;
            for(size_t i=1;i<path.size();++i){
                Vec3 d=path[i]-path[i-1];d.y=0;
                const float l=length(d);
                if(l>bestLen && std::min(std::abs(d.x),std::abs(d.z))<.01f){bestLen=l;bestLeg=i;}
            }
            Vec3 fwd=bestLen>.1f?iron::unit(Vec3{path[bestLeg].x-path[bestLeg-1].x,0,path[bestLeg].z-path[bestLeg-1].z},{1,0,0})
                                :iron::unit({active.entry.forward.x,0,active.entry.forward.z},{1,0,0});
            float sEntry=iron::dot(active.entry.center,fwd);
            float sExit=iron::dot(active.exit.center,fwd);
            if(sEntry>sExit){fwd=fwd*-1.f;sEntry=-sEntry;sExit=-sExit;}
            float sLowerMin=sExit;
            if(active.crossroad){
                const float sCross=iron::dot(active.crossroad->center,fwd);
                if(sCross>sEntry+.75f)sLowerMin=std::min(sLowerMin,sCross);
            }
            const float span=sLowerMin-sEntry;
            if(span>.70f){
                const float lipS=sEntry+std::clamp(span*.45f,std::min(.85f,span*.45f),std::max(.35f,span-.85f));
                const Vec3 legA=path[bestLeg-1];
                const Vec3 lipCenter=legA+fwd*(lipS-iron::dot(legA,fwd));
                const float dropH=1.95f+.12f*float((unsigned(active.level)+(key%5u))%6u);
                active.dropLedge=DropLedge{lipCenter,fwd,h,0.f,dropH,true};
                active.oneWayDrop=true;
            }
        }
        if(active.obstacle.kind==BodyMove::Walk && !active.bossArena && !active.safeRoom && !active.carrier && !active.dropLedge){
            size_t legEnd=path.size()-1;
            const auto& tracked=routes[current];
            const bool crawlBeat=(!active.outdoors && !active.escherFlight && !active.platform && isCrawlArchBeat(current));
            const bool extraJumpBeat=(!crawlBeat && !active.outdoors && !active.escherFlight && !active.platform &&
                                      (wing>=0 && beat==1 && (wing%2)==1));
            const auto move=crawlBeat?BodyMove::Duck:extraJumpBeat?BodyMove::Hop:BodyObstacle::moveFor(key,active.level,slot(current));
            bool foundLadderLeg=true;
            if(move==BodyMove::Ladder){
                // Keep the exit leg whenever it is axis-aligned and meets the
                // tracked length threshold; otherwise pick the longest axis-aligned leg
                // so no ladder ever lands diagonally or pinched against a wall.
                const auto lastTracked=tracked.back()-tracked[legEnd-1];
                const auto lastWorld=path.back()-path[legEnd-1];
                const bool lastOk=std::min(std::abs(lastTracked.x),std::abs(lastTracked.z))<=.001f &&
                    std::min(std::abs(lastWorld.x),std::abs(lastWorld.z))<=.001f &&
                    length(lastTracked)>=.55f;
                if(!lastOk){
                    foundLadderLeg=false;
                    float bestLen=0.f;
                    for(size_t i=1;i<tracked.size();++i){
                        const auto tLeg=tracked[i]-tracked[i-1];
                        const auto wLeg=path[i]-path[i-1];
                        if(std::min(std::abs(tLeg.x),std::abs(tLeg.z))>.001f ||
                           std::min(std::abs(wLeg.x),std::abs(wLeg.z))>.001f)continue;
                        const float tLen=length(tLeg);
                        if(tLen>bestLen){bestLen=tLen;legEnd=i;foundLadderLeg=length(wLeg)>=1.20f;}
                    }
                }
            }else if(move!=BodyMove::Walk && length(tracked.back()-tracked[legEnd-1])<.55f){
                // Leave a real approach and dismount on each side. A short
                // door connector is unsuitable even if its chart is enlarged.
                for(size_t i=1;i<tracked.size();++i)
                    if(length(tracked[i]-tracked[i-1])>length(tracked[legEnd]-tracked[legEnd-1]))legEnd=i;
            }
            active.obstacle=(move==BodyMove::Ladder && !foundLadderLeg)
                ?BodyObstacle{}
                :crawlBeat
                ?BodyObstacle{BodyMove::Duck,(path.front()+path.back())*.5f,iron::unit(path.back()-path.front()),h,.18f,1.22f,0.f}
                :extraJumpBeat
                ?BodyObstacle{BodyMove::Hop,path.front(),iron::unit(path.back()-path.front()),h,.12f,.62f,0.f}
                :BodyObstacle::generate(key,active.level,slot(current),path,h,legEnd);
            if(active.obstacle.kind==BodyMove::Ladder && gallery(source) && legEnd>0 && legEnd<path.size()){
                // On compact playspaces (e.g. 0.6x0.6), gallery legs are heavily scaled;
                // seating the ladder at 38% along the straight leg preserves >= 0.70 m
                // front clearance while leaving generous upper landing runway before exit.
                Vec3 wLeg=path[legEnd]-path[legEnd-1];wLeg.y=0;
                const float wLen=length(wLeg);
                if(wLen>=1.80f)active.obstacle.center=path[legEnd-1]+wLeg*.38f;
            }
            if(active.obstacle.kind==BodyMove::Hop){
                // Reserve jump sills strictly for clean straight single-aisle corridors
                // (never grand bays, open rooms, corners, or doorways). Final exact
                // single-aisle choke verification runs once floor slabs are built below.
                if(grandBay(current)){
                    active.obstacle={};
                }else{
                    auto clearOfGates=[&](Vec3 p){
                        auto farFrom=[&](const Gate& g){
                            Vec3 d=p-g.center;d.y=0;
                            return length(d)>=std::max(.68f,g.halfWidth+.14f);
                        };
                        return farFrom(active.entry) && farFrom(active.exit) &&
                               (!active.branch || farFrom(*active.branch)) &&
                               (!active.crossroad || farFrom(*active.crossroad));
                    };
                    float bestSpan=0.f;Vec3 bestCenter{},bestForward{};
                    for(size_t i=1;i<path.size();++i){
                        Vec3 delta=path[i]-path[i-1];delta.y=0;
                        const float span=length(delta);
                        if(span<1.45f || span<=bestSpan)continue;
                        const Vec3 mid=path[i-1]+delta*.50f;
                        if(!clearOfGates(mid))continue;
                        bestSpan=span;bestCenter=mid;bestForward=delta*(1.f/span);
                    }
                    if(bestSpan>=1.45f){
                        active.obstacle={BodyMove::Hop,bestCenter,bestForward,h,
                                         std::clamp(bestSpan*.12f,.11f,.14f),.62f,0.f};
                    }else{
                        active.obstacle={};
                    }
                }
            }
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
                const bool collinearNext=joinsAisle && i+1<line.size() &&
                    iron::dot(direction,iron::unit(line[i+1]-line[i]))>.999f;
                if(i>1 || joinsAisle)a=a-direction*h;
                if(i+1<line.size() && !collinearNext)b=b+direction*h;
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
        auto clipToGates=[&](float& x0,float& x1,float& z0,float& z1){
            auto trim=[&](const Gate& gate,Vec3 out){
                if(gate.destination<0)return;
                if(out.x>.9f)x1=std::min(x1,gate.center.x);
                if(out.x<-.9f)x0=std::max(x0,gate.center.x);
                if(out.z>.9f)z1=std::min(z1,gate.center.z);
                if(out.z<-.9f)z0=std::max(z0,gate.center.z);
            };
            trim(active.entry,active.entry.forward*-1.f);
            trim(active.exit,active.exit.forward);
            if(active.branch)trim(*active.branch,active.branch->forward);
            if(active.crossroad)trim(*active.crossroad,active.crossroad->forward);
        };
        if(wing>=0 && cloisters[wing] && ordinal(source)>0 && ordinal(source)+1<counts[wing] &&
           active.obstacle.kind==BodyMove::Walk && !active.escherFlight && !active.carrier &&
           !isSlopedRampRoom(current) && !isCrawlArchBeat(current)){
            // Open the inner wall into a recessed, naturally proportioned watch
            // bay strictly inside the room's gate planes (never spilling past
            // doorways or stretching unboundedly on huge playspaces).
            const auto a=routes[current].front(),b=routes[current].back();
            const bool alongX=std::abs(b.x-a.x)>std::abs(b.z-a.z);
            const float lateral=alongX?a.z:a.x;
            const float sideGain=alongX?gainZ:gainX;
            const float sideLimit=((alongX?visual.depth:visual.width)*.5f-margin)/sideGain;
            const float inward=lateral>0?-1.f:1.f;
            const float rawFar=inward*sideLimit;
            const float far=(std::max(visual.width,visual.depth)>3.2f)
                ?(lateral+std::clamp(rawFar-lateral,-2.60f/sideGain,2.60f/sideGain))
                :rawFar;
            auto point=[&](float u,float v){return chart(alongX?Vec3{u,0,v}:Vec3{v,0,u});};
            const float uA=alongX?a.x:a.z,uB=alongX?b.x:b.z;
            const float uMin=std::min(uA,uB),uMax=std::max(uA,uB);
            auto clipBayGates=[&](float& x0,float& x1,float& z0,float& z1){
                auto trim=[&](const Gate& gate,Vec3 out){
                    if(gate.destination<0)return;
                    if(out.x>.9f)x1=std::min(x1,gate.center.x);
                    if(out.x<-.9f)x0=std::max(x0,gate.center.x);
                    if(out.z>.9f)z1=std::min(z1,gate.center.z);
                    if(out.z<-.9f)z0=std::max(z0,gate.center.z);
                };
                if(active.branch)trim(*active.branch,active.branch->forward);
                if(active.crossroad)trim(*active.crossroad,active.crossroad->forward);
                // Keep outdoor watch bays strictly on the room side of every
                // open portal plane so bay floors never wrap behind entry/exit
                // thresholds (where vista clipping would hide the room's own
                // parapets and doorway shoulder cuts would notch mid-corridor).
                if(active.outdoors){
                    trim(active.entry,active.entry.forward*-1.f);
                    trim(active.exit,active.exit.forward);
                }
            };
            auto bay=[&](Vec3 p,Vec3 q){
                float x0=std::min(p.x,q.x),x1=std::max(p.x,q.x),z0=std::min(p.z,q.z),z1=std::max(p.z,q.z);
                clipBayGates(x0,x1,z0,z1);
                tile(x0,x1,z0,z1);
            };
            bay(point(uMin,lateral),point(uMax,far));
            const Vec3 p0=point(uMin,far),p1=point(uMax,far);
            float x0=std::min(p0.x,p1.x),x1=std::max(p0.x,p1.x);
            float z0=std::min(p0.z,p1.z),z1=std::max(p0.z,p1.z);
            clipBayGates(x0,x1,z0,z1);
            if(x1-x0>.60f || z1-z0>.60f){
                const Vec3 c0{std::clamp(p0.x,x0+.30f,std::max(x0+.30f,x1-.30f)),0,
                              std::clamp(p0.z,z0+.30f,std::max(z0+.30f,z1-.30f))};
                const Vec3 c1{std::clamp(p1.x,x0+.30f,std::max(x0+.30f,x1-.30f)),0,
                              std::clamp(p1.z,z0+.30f,std::max(z0+.30f,z1-.30f))};
                active.patrolPosts.push_back(c0);
                active.patrolPosts.push_back(c1);
            }
        }
        if(active.bossArena){
            // Spacious continuous vaulted cathedral hall spanning the full mapped
            // playspace, clipped cleanly flush to both entry and descent exit gates
            // (including floor 8's final descent archway where destination < 0).
            auto a=chart(bound({-area.width,0,-area.depth})),b=chart(bound({area.width,0,area.depth}));
            float x0=std::min(a.x,b.x),x1=std::max(a.x,b.x),z0=std::min(a.z,b.z),z1=std::max(a.z,b.z);
            auto clipBossGate=[&](const Gate& gate,Vec3 out){
                if(out.x>.9f)x1=std::min(x1,gate.center.x);
                if(out.x<-.9f)x0=std::max(x0,gate.center.x);
                if(out.z>.9f)z1=std::min(z1,gate.center.z);
                if(out.z<-.9f)z0=std::max(z0,gate.center.z);
            };
            clipBossGate(active.entry,active.entry.forward*-1.f);
            clipBossGate(active.exit,active.exit.forward);
            float px0=1e9f,px1=-1e9f,pz0=1e9f,pz1=-1e9f;
            for(const auto& p:path){
                px0=std::min(px0,p.x);px1=std::max(px1,p.x);
                pz0=std::min(pz0,p.z);pz1=std::max(pz1,p.z);
            }
            const float cxG=.5f*(x0+x1),czG=.5f*(z0+z1);
            const float maxHalf=6.2f;
            x0=std::max(x0,std::min(px0-1.5f,cxG-maxHalf));
            x1=std::min(x1,std::max(px1+1.5f,cxG+maxHalf));
            z0=std::max(z0,std::min(pz0-1.5f,czG-maxHalf));
            z1=std::min(z1,std::max(pz1+1.5f,czG+maxHalf));
            clipBossGate(active.entry,active.entry.forward*-1.f);
            clipBossGate(active.exit,active.exit.forward);
            if(x1-x0>2.f*h && z1-z0>2.f*h){
                mask.clear();
                tile(x0,x1,z0,z1);
            }
        }
        if(grandBay(current) && !trackedGateLimit.contains(current) && active.obstacle.kind==BodyMove::Walk){
            // Enclose grand bays to natural chamber proportions around their
            // routes (never stretching unboundedly to fill huge playspaces)
            // and clip strictly at every gate plane so doors keep solid masonry.
            auto a=chart(bound({-area.width,0,-area.depth})),b=chart(bound({area.width,0,area.depth}));
            float x0=std::min(a.x,b.x),x1=std::max(a.x,b.x),z0=std::min(a.z,b.z),z1=std::max(a.z,b.z);
            float px0=1e9f,px1=-1e9f,pz0=1e9f,pz1=-1e9f;
            for(const auto* r:{&path,&active.branchPath,&active.crossroadPath})
                for(const auto& p:*r){
                    px0=std::min(px0,p.x);px1=std::max(px1,p.x);
                    pz0=std::min(pz0,p.z);pz1=std::max(pz1,p.z);
                }
            const float pad=(std::max(visual.width,visual.depth)>5.f)?std::max(h+.95f,1.85f):std::max(h+1.25f,2.55f);
            x0=std::max(x0,px0-pad);x1=std::min(x1,px1+pad);
            z0=std::max(z0,pz0-pad);z1=std::min(z1,pz1+pad);
            if(std::max(visual.width,visual.depth)>5.f){
                const float cx=.5f*(px0+px1),cz=.5f*(pz0+pz1);
                const float maxHalf=std::max(h+2.2f,3.1f);
                x0=std::max(x0,cx-maxHalf);x1=std::min(x1,cx+maxHalf);
                z0=std::max(z0,cz-maxHalf);z1=std::min(z1,cz+maxHalf);
            }
            clipToGates(x0,x1,z0,z1);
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
        // Give every connected doorway solid masonry shoulders at its landing
        // and trim any floor overshoot protruding past the doorway plane, while
        // preserving full >= 0.48m body clearance along every authored route.
        std::vector<WalkRect> shoulders;
        auto reserveShoulders=[&](const Gate& gate,Vec3 towardRoom,const std::vector<Vec3>* ownRoute,bool ownFront){
            if(active.platform || active.carrier || gate.destination<0)return;
            if(std::min(std::abs(towardRoom.x),std::abs(towardRoom.z))>.0001f)return;
            const Vec3 side{towardRoom.z,0,-towardRoom.x};
            const Vec3 outward=towardRoom*-1.f;
            const float radius=gate.halfWidth;
            auto addCutIfClear=[&](WalkRect cut,bool outwardOnly,float lateralClearance=.48f,float roomFacePad=-.002f){
                if(cut.maxX<left || cut.minX>right || cut.maxZ<nearZ || cut.minZ>farZ)return false;
                const float padMinX=(outwardOnly && outward.x>.9f)?roomFacePad:lateralClearance;
                const float padMaxX=(outwardOnly && outward.x<-.9f)?roomFacePad:lateralClearance;
                const float padMinZ=(outwardOnly && outward.z>.9f)?roomFacePad:lateralClearance;
                const float padMaxZ=(outwardOnly && outward.z<-.9f)?roomFacePad:lateralClearance;
                WalkRect buffer{cut.minX-padMinX,cut.maxX+padMaxX,
                                cut.minZ-padMinZ,cut.maxZ+padMaxZ};
                auto crosses=[&](Vec3 a,Vec3 b){
                    float enter=0,leave=1;
                    auto clip=[&](float base,float delta,float loB,float hiB){
                        if(std::abs(delta)<1e-6f)return base>=loB && base<=hiB;
                        float lo=(loB-base)/delta,hi=(hiB-base)/delta;
                        if(lo>hi)std::swap(lo,hi);
                        enter=std::max(enter,lo);leave=std::min(leave,hi);
                        return enter<=leave;
                    };
                    return clip(a.x,b.x-a.x,buffer.minX,buffer.maxX) &&
                           clip(a.z,b.z-a.z,buffer.minZ,buffer.maxZ);
                };
                // Never let one gate's outward cut slice through another gate's
                // open doorway throat.
                auto cutsOtherGate=[&](){
                    auto hitsGate=[&](const Gate& other){
                        if(other.destination<0)return false;
                        if(iron::length(other.center-gate.center)<.01f &&
                           std::abs(iron::dot(other.forward,gate.forward))>.99f)return false;
                        const Vec3 os{other.forward.z,0,-other.forward.x};
                        const float hw=std::max(.01f,other.halfWidth-.01f);
                        const Vec3 a=other.center-os*hw,b=other.center+os*hw;
                        float enter=0,leave=1;
                        auto clip=[&](float base,float delta,float loB,float hiB){
                            if(std::abs(delta)<1e-6f)return base>=loB && base<=hiB;
                            float lo=(loB-base)/delta,hi=(hiB-base)/delta;
                            if(lo>hi)std::swap(lo,hi);
                            enter=std::max(enter,lo);leave=std::min(leave,hi);
                            return enter<=leave;
                        };
                        return clip(a.x,b.x-a.x,cut.minX-.005f,cut.maxX+.005f) &&
                               clip(a.z,b.z-a.z,cut.minZ-.005f,cut.maxZ+.005f);
                    };
                    if(hitsGate(active.entry) || hitsGate(active.exit))return true;
                    if(active.branch && hitsGate(*active.branch))return true;
                    if(active.crossroad && hitsGate(*active.crossroad))return true;
                    return false;
                };
                if(outwardOnly && cutsOtherGate())return false;
                bool occupied=arrival && buffer.contains(*arrival);
                for(const auto* route:{&path,&active.branchPath,&active.crossroadPath})
                    for(size_t j=1;j<route->size();++j){
                        if(outwardOnly && route==ownRoute &&
                           ((ownFront && j==1) || (!ownFront && j+1==route->size()))){
                            // Only ignore the gate's own terminal approach leg
                            // on the room side; every other route segment keeps
                            // full clearance.
                            const float da=iron::dot((*route)[j-1]-gate.center,outward)-.002f;
                            const float db=iron::dot((*route)[j]-gate.center,outward)-.002f;
                            if(da<=0.f && db<=0.f)continue;
                        }
                        if(crosses((*route)[j-1],(*route)[j]))occupied=true;
                    }
                if(occupied)return false;
                shoulders.push_back(cut);
                xs.insert(xs.end(),{cut.minX,cut.maxX});
                zs.insert(zs.end(),{cut.minZ,cut.maxZ});
                return true;
            };
            // 1. Reserve solid masonry jamb shoulders inside the room on both sides
            //    (keep parallel outer-street sightlines open where parallel aisles meet,
            //    and skip protruding indoor doorway fins on outdoor->outdoor terraces).
            const bool openAirJoin=active.outdoors && isOutdoors(gate.destination);
            if(!(parallel(current) && parallel(gate.destination)) && !openAirJoin){
                for(float sign:{-1.f,1.f}){
                    auto first=gate.center+side*(sign*radius)-towardRoom*.012f;
                    auto last=first+side*(sign*.84f)+towardRoom*.26f;
                    WalkRect cut{std::min(first.x,last.x),std::max(first.x,last.x),
                                 std::min(first.z,last.z),std::max(first.z,last.z)};
                    addCutIfClear(cut,false);
                }
            }
            // 2. Trim any floor tile spilling past the doorway plane into the
            //    adjoining room's portal throat (adapt outward depth and allow
            //    tight elbows so outdoor/annex portals never wrap floor pockets
            //    or solid parapets behind an open threshold).
            auto outBox=[&](float halfSpan,float depth){
                const auto a=gate.center-side*halfSpan;
                const auto b=gate.center+side*halfSpan+outward*depth;
                return WalkRect{std::min(a.x,b.x),std::max(a.x,b.x),
                                std::min(a.z,b.z),std::max(a.z,b.z)};
            };
            bool trimmedWide=false;
            if(!openAirJoin){
                const float wideRoomPad=active.outdoors?-.002f:.48f;
                for(float depth:{2.20f,1.20f,.70f,.40f,.28f}){
                    if(addCutIfClear(outBox(radius+.84f,depth),true,.48f,wideRoomPad)){
                        trimmedWide=true;break;
                    }
                }
            }
            if(!trimmedWide){
                const float narrowRoomPad=active.outdoors?-.002f:.402f;
                for(float depth:{2.20f,1.20f,.70f,.40f,.28f,.18f}){
                    if(addCutIfClear(outBox(gate.halfWidth+.01f,depth),true,.48f,narrowRoomPad))
                        break;
                }
            }
            if(active.outdoors){
                // Guarantee the exact open doorway throat [-hw, +hw] never has
                // floor spilling past gate.center (prevents sealed-off exits in
                // tight annexes and carved parapet gaps).
                for(float depth:{2.20f,1.20f,.70f,.40f,.28f,.18f}){
                    if(addCutIfClear(outBox(gate.halfWidth-.001f,depth),true,.02f,-.002f))break;
                }
            }
        };
        if(!active.bossArena){
            reserveShoulders(active.entry,active.entry.forward,&path,true);
            reserveShoulders(active.exit,active.exit.forward*-1.f,&path,false);
            if(active.branch)reserveShoulders(*active.branch,active.branch->forward*-1.f,&active.branchPath,false);
            if(active.crossroad)reserveShoulders(*active.crossroad,active.crossroad->forward*-1.f,&active.crossroadPath,false);
        }else{
            // Rearrangeable 3-stage Boss Arena carved stone obstacles:
            // - Stage 0 (Opening Cathedral Nave): 4 flanking nave stone columns.
            // - Stage 1 (Shifted Monolith / Escalation): 2 elongated central twin monolith
            //   piers + 2 opposing diagonal obelisks, opening sweeping diagonal charge lanes!
            // - Stage 2 (Shattered Climax Pit): 4 wide-set broken perimeter plinth buttresses,
            //   opening a huge central showdown pit while preserving the 360-deg outer loop!
            const float cx=.5f*(left+right),cz=.5f*(nearZ+farZ);
            const float hx=.5f*(right-left),hz=.5f*(farZ-nearZ);
            const float springH=std::max(4.10f,active.ceilingHeight-.95f);
            Vec3 arenaFwd=iron::unit(Vec3{active.exit.center.x-active.entry.center.x,0.f,
                                          active.exit.center.z-active.entry.center.z},active.entry.forward);
            if(std::abs(arenaFwd.x)>=std::abs(arenaFwd.z))arenaFwd={arenaFwd.x>=0.f?1.f:-1.f,0.f,0.f};
            else arenaFwd={0.f,0.f,arenaFwd.z>=0.f?1.f:-1.f};
            const Vec3 arenaLat{-arenaFwd.z,0.f,arenaFwd.x};
            const bool fwdAlongX=std::abs(arenaFwd.x)>.5f;
            const float alongHalf=fwdAlongX?hx:hz;
            const float latHalf=fwdAlongX?hz:hx;
            const float offAlong0=std::clamp(alongHalf*.50f,1.85f,2.75f);
            const Vec3 bossSpawnRef=Vec3{cx,0.f,cz}+arenaFwd*std::min(1.00f,offAlong0*.26f);
            auto distToPath=[&](Vec3 p){
                float best=1e9f;
                for(size_t i=1;i<path.size();++i){
                    const Vec3 a=path[i-1],d=path[i]-a;
                    const float l2=d.x*d.x+d.z*d.z;
                    const float t=l2>1e-8f?std::clamp(((p.x-a.x)*d.x+(p.z-a.z)*d.z)/l2,0.f,1.f):0.f;
                    best=std::min(best,std::hypot(p.x-(a.x+d.x*t),p.z-(a.z+d.z*t)));
                }
                return best;
            };
            auto pillarClear=[&](Vec3 p,float hw,float hd,const std::vector<BossObstaclePillar>& placed,bool honorArrival){
                const float maxR=std::max(hw,hd);
                if(p.x-hw-left<1.05f || right-(p.x+hw)<1.05f ||
                   p.z-hd-nearZ<1.05f || farZ-(p.z+hd)<1.05f)return false;
                if(distToPath(p)<maxR+.85f)return false;
                if(std::hypot(p.x-active.entry.center.x,p.z-active.entry.center.z)<active.entry.halfWidth+maxR+1.05f)return false;
                if(std::hypot(p.x-active.exit.center.x,p.z-active.exit.center.z)<active.exit.halfWidth+maxR+1.05f)return false;
                if(std::hypot(p.x-bossSpawnRef.x,p.z-bossSpawnRef.z)<maxR+1.02f)return false;
                if(honorArrival && arrival && std::hypot(p.x-arrival->x,p.z-arrival->z)<maxR+.65f)return false;
                for(const auto& o:placed){
                    if(std::abs(p.x-o.center.x)<hw+o.halfWidth+.82f &&
                       std::abs(p.z-o.center.z)<hd+o.halfDepth+.82f)return false;
                }
                return true;
            };
            auto computeStageObstacles=[&](int stage,bool honorArrival){
                std::vector<BossObstaclePillar> out;
                if(stage<=0){
                    const float colR=.38f;
                    const float baseOffX=std::clamp(hx*.50f,1.85f,2.75f);
                    const float baseOffZ=std::clamp(hz*.50f,1.85f,2.75f);
                    const std::array<std::pair<float,float>,4> quads{{{-1.f,-1.f},{1.f,-1.f},{1.f,1.f},{-1.f,1.f}}};
                    for(const auto [sx,sz]:quads){
                        for(float scale:{1.0f,1.12f,1.22f,.88f}){
                            const float ox=std::min(hx-colR-1.08f,baseOffX*scale);
                            const float oz=std::min(hz-colR-1.08f,baseOffZ*scale);
                            const Vec3 cand{cx+sx*ox,0.f,cz+sz*oz};
                            if(pillarClear(cand,colR,colR,out,honorArrival)){
                                out.push_back({int(out.size()),cand,colR,colR,springH,true});
                                break;
                            }
                        }
                    }
                }else if(stage==1){
                    // Pair A: Central twin elongated monolith piers flanking the nave.
                    const float mAlong=.54f,mLat=.36f;
                    const float mHw=fwdAlongX?mAlong:mLat;
                    const float mHd=fwdAlongX?mLat:mAlong;
                    for(float sLat:{-1.f,1.f}){
                        bool ok=false;
                        for(float alongF:{-.12f,0.f,-.22f,.16f}){
                            for(float latF:{.36f,.42f,.48f,.32f,.54f}){
                                const float maxLat=std::max(1.52f,latHalf-mLat-1.08f);
                                const float latOff=sLat*std::clamp(latHalf*latF,1.52f,maxLat);
                                const float alongOff=alongHalf*alongF;
                                const Vec3 cand=Vec3{cx,0.f,cz}+arenaFwd*alongOff+arenaLat*latOff;
                                if(pillarClear(cand,mHw,mHd,out,honorArrival)){
                                    out.push_back({int(out.size()),cand,mHw,mHd,springH,true});
                                    ok=true;break;
                                }
                            }
                            if(ok)break;
                        }
                    }
                    // Pair B: Opposing diagonal obelisks opening a sweeping diagonal charge lane!
                    const float obR=.40f;
                    const float diagSign=(active.bossFloor%2==0)?1.f:-1.f;
                    for(float s:{-1.f,1.f}){
                        const std::array<std::pair<float,float>,5> tries{{
                            {.68f,.64f},{.62f,.68f},{.72f,.58f},{.58f,.58f},{.75f,.70f}
                        }};
                        for(const auto [aS,lS]:tries){
                            const float maxA=std::max(1.80f,alongHalf-obR-1.08f);
                            const float maxL=std::max(1.80f,latHalf-obR-1.08f);
                            const float aOff=s*std::min(maxA,std::max(2.05f,alongHalf*aS));
                            const float lOff=s*diagSign*std::min(maxL,std::max(2.05f,latHalf*lS));
                            const Vec3 cand=Vec3{cx,0.f,cz}+arenaFwd*aOff+arenaLat*lOff;
                            if(pillarClear(cand,obR,obR,out,honorArrival)){
                                out.push_back({int(out.size()),cand,obR,obR,springH,true});
                                break;
                            }
                        }
                    }
                }else{
                    // Stage 2 (Shattered Climax Pit): 4 wide-set broken perimeter plinth buttresses
                    // framing a sweeping unobstructed central showdown pit!
                    const float pR=.44f;
                    const float oxMax=std::max(1.90f,hx-pR-1.08f);
                    const float ozMax=std::max(1.90f,hz-pR-1.08f);
                    const std::array<std::pair<float,float>,4> quads{{{-1.f,-1.f},{1.f,-1.f},{1.f,1.f},{-1.f,1.f}}};
                    for(const auto [sx,sz]:quads){
                        for(float frac:{.98f,.92f,.86f,.80f}){
                            const Vec3 cand{cx+sx*(oxMax*frac),0.f,cz+sz*(ozMax*frac)};
                            if(pillarClear(cand,pR,pR,out,honorArrival)){
                                out.push_back({int(out.size()),cand,pR,pR,springH,false});
                                break;
                            }
                        }
                    }
                }
                return out;
            };
            active.bossObstacles=computeStageObstacles(active.bossArenaStage,true);
            for(const auto& col:active.bossObstacles){
                shoulders.push_back({col.center.x-col.halfWidth,col.center.x+col.halfWidth,
                                     col.center.z-col.halfDepth,col.center.z+col.halfDepth});
                xs.insert(xs.end(),{col.center.x-col.halfWidth,col.center.x+col.halfWidth});
                zs.insert(zs.end(),{col.center.z-col.halfDepth,col.center.z+col.halfDepth});
            }
            if(active.bossArenaPrevStage!=active.bossArenaStage){
                active.bossPrevObstacles=computeStageObstacles(active.bossArenaPrevStage,false);
            }
            // Record collapsed low stone rubble sockets where prior-stage inner columns stood.
            if(active.bossArenaStage>0){
                auto addRubbleFrom=[&](const std::vector<BossObstaclePillar>& src){
                    for(const auto& old:src){
                        if(active.bossRubblePlinths.size()>=4)break;
                        if(distToPath(old.center)<.95f)continue;
                        if(std::hypot(old.center.x-bossSpawnRef.x,old.center.z-bossSpawnRef.z)<1.25f)continue;
                        bool clash=false;
                        for(const auto& cur:active.bossObstacles){
                            if(std::hypot(old.center.x-cur.center.x,old.center.z-cur.center.z)<std::max(cur.halfWidth,cur.halfDepth)+.95f){
                                clash=true;break;
                            }
                        }
                        for(const auto& rb:active.bossRubblePlinths){
                            if(std::hypot(old.center.x-rb.center.x,old.center.z-rb.center.z)<1.10f){
                                clash=true;break;
                            }
                        }
                        if(!clash){
                            BossObstaclePillar r=old;
                            r.index=int(active.bossRubblePlinths.size());
                            r.height=.22f;
                            r.tallColumn=false;
                            active.bossRubblePlinths.push_back(r);
                        }
                    }
                };
                addRubbleFrom(computeStageObstacles(0,false));
                if(active.bossArenaStage>=2)addRubbleFrom(computeStageObstacles(1,false));
            }
        }
        // Derive the stair plane from the canonical route, including at a
        // recentered arrival. Adding a vestibule must never turn a staircase.
        auto pathSpan=[&](bool x){
            const auto [loIt,hiIt]=std::minmax_element(path.begin(),path.end(),[&](Vec3 a,Vec3 b){return x?a.x<b.x:a.z<b.z;});
            return std::pair<float,float>{x?loIt->x:loIt->z,x?hiIt->x:hiIt->z};
        };
        const auto [pxLo,pxHi]=pathSpan(true);
        const auto [pzLo,pzHi]=pathSpan(false);
        bool riseX=(pxHi-pxLo)>(pzHi-pzLo)+seamTolerance;
        const uint32_t detail=mix(key+unsigned(current)*193u);
        const bool rampRoom=isSlopedRampRoom(current) && !active.platform && !active.carrier && !active.dropLedge && active.obstacle.kind==BodyMove::Walk;
        bool stair=!active.bossArena && (rampRoom || (!junction(current) && (active.escherFlight || wing<0 || !cloisters[wing]) && !active.platform && !active.carrier && !active.dropLedge && active.obstacle.kind==BodyMove::Walk && (active.escherFlight || active.part==1 || (current>=24 && (slot(current)==4 || slot(current)==11 || detail%4==0)))));
        float low=0,high=0,slope=0;
        if(stair){
            // Find the longest gate-free span along a candidate stair axis so
            // EVERY doorway throat (entry, exit, branch, crossroad) lies on a
            // flat level landing with zero cross-slope step against its neighbour.
            auto findClearSpan=[&](bool axisX){
                const float pLo=axisX?pxLo:pzLo,pHi=axisX?pxHi:pzHi;
                const float aMin=((active.escherFlight || rampRoom) && pHi-pLo>.10f)?pLo:(axisX?left:nearZ);
                const float aMax=((active.escherFlight || rampRoom) && pHi-pLo>.10f)?pHi:(axisX?right:farZ);
                const float pad=(aMax-aMin)*(rampRoom?.12f:.16f);
                const float prefLo=aMin+pad,prefHi=aMax-pad;
                std::vector<std::pair<float,float>> blocked;
                auto blockGate=[&](const Gate& g,Vec3 gOut){
                    const Vec3 side{gOut.z,0,-gOut.x};
                    const float hw=g.halfWidth+.02f;
                    float lo=1e9f,hi=-1e9f;
                    for(float s:{-1.f,1.f})for(float d:{0.f,-.08f}){
                        const Vec3 p=g.center+side*(s*hw)+gOut*d;
                        const float v=axisX?p.x:p.z;
                        lo=std::min(lo,v);hi=std::max(hi,v);
                    }
                    blocked.push_back({lo-.02f,hi+.02f});
                };
                blockGate(active.entry,active.entry.forward*-1.f);
                if(!blindEnd(current))blockGate(active.exit,active.exit.forward);
                if(active.branch)blockGate(*active.branch,active.branch->forward);
                if(active.crossroad)blockGate(*active.crossroad,active.crossroad->forward);
                std::vector<std::pair<float,float>> spans{{aMin,aMax}};
                for(auto [b0,b1]:blocked){
                    std::vector<std::pair<float,float>> next;
                    for(auto [s0,s1]:spans){
                        if(b1<=s0 || b0>=s1){next.push_back({s0,s1});continue;}
                        if(b0>s0+.005f)next.push_back({s0,b0});
                        if(b1<s1-.005f)next.push_back({b1,s1});
                    }
                    spans=std::move(next);
                }
                float bestLo=0,bestHi=0,bestScore=0;
                for(auto [s0,s1]:spans){
                    // Keep natural landing setbacks where room permits.
                    const float lo=std::max(s0,std::min(prefLo,s1));
                    const float hi=std::min(s1,std::max(prefHi,s0));
                    const float useLo=(hi-lo>=.24f)?lo:s0;
                    const float useHi=(hi-lo>=.24f)?hi:s1;
                    const float len=useHi-useLo;
                    if(len<.18f)continue;
                    // Measure how much of room.path actually climbs across [useLo, useHi].
                    float pathMin=1e9f,pathMax=-1e9f;
                    for(const auto& pt:path){
                        const float v=std::clamp(axisX?pt.x:pt.z,useLo,useHi);
                        pathMin=std::min(pathMin,v);pathMax=std::max(pathMax,v);
                    }
                    const float pathClimb=pathMax-pathMin;
                    const float score=(pathClimb>.10f?10.f:0.f)+pathClimb+len*.25f;
                    if(score>bestScore){bestScore=score;bestLo=useLo;bestHi=useHi;}
                }
                return std::tuple{bestScore,bestLo,bestHi};
            };
            const auto [scPref,loPref,hiPref]=findClearSpan(riseX);
            const auto [scAlt,loAlt,hiAlt]=findClearSpan(!riseX);
            if(scPref>=10.f || (scPref>0.f && scPref>=scAlt)){
                low=loPref;high=hiPref;
            }else if(scAlt>0.f){
                riseX=!riseX;low=loAlt;high=hiAlt;
            }else{
                stair=false;
            }
            if(stair){
                if(rampRoom){
                    const float targetRise=1.45f+.10f*float((unsigned(active.level)+(key%5u))%6u);
                    slope=std::clamp(targetRise/std::max(.50f,high-low),.26f,.46f);
                }else{
                    slope=std::min(.37f+.035f*float(detail%7),2.4f/std::max(.18f,high-low));
                }
            }
        }
        auto gateCuts=[&](Gate g){
            const float gh=g.halfWidth;
            if(std::abs(g.forward.x)>.5f){xs.push_back(g.center.x);zs.insert(zs.end(),{g.center.z-gh,g.center.z+gh});}
            else{zs.push_back(g.center.z);xs.insert(xs.end(),{g.center.x-gh,g.center.x+gh});}
        };
        gateCuts(active.entry);gateCuts(active.exit);if(active.branch)gateCuts(*active.branch);if(active.crossroad)gateCuts(*active.crossroad);
        if(auto c=active.carrier){
            xs.insert(xs.end(),{c->center.x-c->halfWidth,c->center.x+c->halfWidth});
            zs.insert(zs.end(),{c->center.z-c->halfWidth,c->center.z+c->halfWidth});
        }
        if(auto d=active.dropLedge){
            if(std::abs(d->forward.x)>.5f)xs.push_back(d->center.x);
            else zs.push_back(d->center.z);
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
            if(auto d=active.dropLedge){
                if(d->onUpperLedge({midX,0,midZ}))r.base=d->highY;
                else r.base=d->lowY;
            }
            if((active.brokenWall && obstruction.side({midX,0,midZ})>0) ||
               (obstruction.kind==BodyMove::Ladder && active.routeStation({midX,0,midZ})>ladderStation))
                r.base=obstruction.rise;
            if(stair){
                const float mid=riseX?midX:midZ;
                if(mid>=high)r.base=(high-low)*slope;
                else if(mid>low){
                    r.base=-low*slope;
                    (riseX?r.slopeX:r.slopeZ)=slope;
                    r.surface=rampRoom?Surface::Ramp:Surface::Stairs;
                }
            }
            if(active.escherFlight && (riseX?path.back().x<path.front().x:path.back().z<path.front().z)){
                r.base=(high-low)*slope-r.base;r.slopeX=-r.slopeX;r.slopeZ=-r.slopeZ;
            }
            occupied[z*nx+x]=int(active.floors.size());active.floors.push_back(r);
        }
        if(stair && rampRoom){
            const float rampRise=(high-low)*slope;
            const bool desc=(riseX?path.back().x<path.front().x:path.back().z<path.front().z);
            const float midOther=riseX?.5f*(nearZ+farZ):.5f*(left+right);
            const Vec3 pLo=riseX?Vec3{low,0.f,midOther}:Vec3{midOther,0.f,low};
            const Vec3 pHi=riseX?Vec3{high,rampRise,midOther}:Vec3{midOther,rampRise,high};
            const Vec3 fwd=riseX?Vec3{desc?-1.f:1.f,0,0}:Vec3{0,0,desc?-1.f:1.f};
            active.slopedRamp=SlopedRamp{desc?pHi:pLo,desc?pLo:pHi,fwd,h,0.f,rampRise,desc};
        }
        for(auto& p:path)p.y=active.height(p.x,p.z);
        active.entry.center=path.front();active.exit.center=path.back();
        if(!active.safeRoom && !junction(current) && grandBay(current) && (right-left)>3.3f && (farZ-nearZ)>3.3f){
            const auto middle=active.closest((path.front()+path.back())*.5f);
            const auto direction=iron::unit(path.back()-path[path.size()-2]);
            // Trap and votive are mutually exclusive. Leave the inscription's
            // sightline clear and the entry landing safe in every chamber.
            if((detail%7)==0 && current!=reliquary(active.level) && !active.obstacle.rise &&
               !active.outdoors &&
               length(middle-path.front())>1.0f && length(middle-path.back())>1.0f)
                active.needles=NeedleCrossing{middle,direction,std::min(.95f,h),.22f,.23f,.10f};
            else if(detail%3==1 && current!=reliquary(active.level))
                active.hangingVotive=middle;
        }
        if(active.safeRoom){active.needles.reset();active.hazard.reset();}
        if(active.needles){auto& n=*active.needles;n.center.y=active.height(n.center.x,n.center.z);}
        // Restrict non-breach jump sills and low masonry crawl-under archways
        // to clean straight single-aisle corridor chokes and seat them wall-to-wall.
        if(((active.obstacle.kind==BodyMove::Hop && !active.brokenWall) || active.obstacle.kind==BodyMove::Duck) && active.sectors.empty()){
            const bool isDuck=(active.obstacle.kind==BodyMove::Duck);
            auto wallSpanAt=[&](Vec3 base,Vec3 dir){
                float lo=0.f,hi=0.f;
                constexpr float maxReach=12.f,step=.04f;
                for(float d=step;d<=maxReach;d+=step){
                    const Vec3 p=base+dir*d;
                    if(!active.walkable(p) || active.traversableFraction(base,p)<.999f ||
                       std::abs(active.height(p.x,p.z)-base.y)>.05f){
                        hi=d;break;
                    }
                    lo=d;hi=d;
                }
                if(hi>lo){
                    for(int it=0;it<8;++it){
                        const float mid=.5f*(lo+hi);
                        const Vec3 p=base+dir*mid;
                        if(active.walkable(p) && active.traversableFraction(base,p)>=.999f &&
                           std::abs(active.height(p.x,p.z)-base.y)<=.05f)lo=mid;
                        else hi=mid;
                    }
                }
                return lo;
            };
            auto gateClearance=[&](Vec3 c,Vec3 right,Vec3 fwd,float halfW,float halfD)->float{
                float minDist=1e9f;
                auto check=[&](const Gate& g){
                    const float minCenter=std::max(.68f,g.halfWidth+.14f);
                    const float minEnd=std::max(.58f,g.halfWidth+.06f);
                    const Vec3 dc=c-g.center;
                    const float dCenter=std::hypot(dc.x,dc.z);
                    if(dCenter<minCenter)return false;
                    minDist=std::min(minDist,dCenter);
                    for(float s:{-1.f,1.f}){
                        const Vec3 e=c+right*(s*halfW)-g.center;
                        if(std::hypot(e.x,e.z)<minEnd)return false;
                    }
                    // Never allow the sill/arch footprint (plus 26cm landing buffer)
                    // to straddle a doorway opening plane.
                    const Vec3 gRight{-g.forward.z,0,g.forward.x};
                    const float zA=iron::dot(c-fwd*(halfD+.26f)-g.center,g.forward);
                    const float zB=iron::dot(c+fwd*(halfD+.26f)-g.center,g.forward);
                    if(zA*zB<=0.f){
                        const float latC=std::abs(iron::dot(c-g.center,gRight));
                        if(latC-halfW<g.halfWidth+.20f)return false;
                    }
                    return true;
                };
                if(!check(active.entry) || !check(active.exit))return -1.f;
                if(active.branch && !check(*active.branch))return -1.f;
                if(active.crossroad && !check(*active.crossroad))return -1.f;
                return minDist;
            };
            struct ChokeFit {
                bool valid=false;
                float score=-1.f;
                BodyObstacle obs{};
            };
            auto evaluateChoke=[&](Vec3 c,Vec3 fwd,float segSpan)->ChokeFit{
                if(!active.walkable(c))return {};
                c.y=active.height(c.x,c.z);
                const Vec3 right{fwd.z,0,-fwd.x};
                const float neg=wallSpanAt(c,right*-1.f),pos=wallSpanAt(c,right);
                const float totalW=neg+pos;
                const float maxSingleAisleW=std::max(2.f*h+.95f,2.65f*h);
                if(neg<h*.65f || pos<h*.65f || totalW>maxSingleAisleW || std::abs(neg-pos)>.30f)
                    return {};
                // Verify both approach (-0.32m) and landing (+0.32m) share the
                // same tight straight corridor enclosure (not a corner or open bay).
                for(float ds:{-.32f,.32f}){
                    const Vec3 probe=c+fwd*ds;
                    if(!active.walkable(probe) || active.traversableFraction(c,probe)<.999f ||
                       std::abs(active.height(probe.x,probe.z)-c.y)>.04f)return {};
                    const float nP=wallSpanAt(probe,right*-1.f),pP=wallSpanAt(probe,right);
                    if(nP+pP>maxSingleAisleW+.08f || std::abs(nP-pP)>.34f ||
                       std::abs(nP-neg)>.16f || std::abs(pP-pos)>.16f)return {};
                }
                const Vec3 fitCenter=c+right*((pos-neg)*.5f);
                const float fitHalfW=std::max(h*.85f,totalW*.5f);
                const float fitHalfD=isDuck?std::clamp(segSpan*.12f,.16f,.20f):std::clamp(segSpan*.12f,.11f,.14f);
                const float clearance=gateClearance(fitCenter,right,fwd,fitHalfW,fitHalfD);
                if(clearance<0.f)return {};
                ChokeFit fit;
                fit.valid=true;
                fit.score=clearance+segSpan*.25f;
                fit.obs={isDuck?BodyMove::Duck:BodyMove::Hop,fitCenter,fwd,fitHalfW,fitHalfD,isDuck?1.22f:.62f,0.f};
                fit.obs.center.y=active.height(fit.obs.center.x,fit.obs.center.z);
                return fit;
            };
            ChokeFit best;
            if(!grandBay(current)){
                for(size_t i=1;i<path.size();++i){
                    Vec3 delta=path[i]-path[i-1];delta.y=0;
                    const float span=length(delta);
                    if(span<1.35f)continue;
                    const Vec3 fwd=delta*(1.f/span);
                    for(float t:{.50f,.40f,.60f}){
                        if(t*span<.55f || (1.f-t)*span<.55f)continue;
                        const auto fit=evaluateChoke(path[i-1]+delta*t,fwd,span);
                        if(fit.valid && fit.score>best.score)best=fit;
                    }
                }
            }
            if(best.valid){
                active.obstacle=best.obs;
            }else if(isDuck){
                // Keep wall-to-wall seating on tight fallback Duck corridors.
                auto& o=active.obstacle;
                if(active.walkable(o.center)){
                    o.center.y=active.height(o.center.x,o.center.z);
                    const Vec3 fwd=iron::unit({o.forward.x,0,o.forward.z},{0,0,1});
                    const Vec3 right{fwd.z,0,-fwd.x};
                    const float neg=wallSpanAt(o.center,right*-1.f),pos=wallSpanAt(o.center,right);
                    if(neg>.25f && pos>.25f){
                        o.center=o.center+right*((pos-neg)*.5f);
                        o.halfWidth=(neg+pos)*.5f;
                        o.halfDepth=std::clamp(o.halfDepth,.15f,.20f);
                    }
                }
            }else{
                active.obstacle={};
            }
        }
        if(active.dropLedge){
            auto& dl=*active.dropLedge;
            const Vec3 right{dl.forward.z,0,-dl.forward.x};
            const Vec3 upperProbe=dl.center-dl.forward*.12f;
            auto spanDir=[&](Vec3 dir){
                float best=h;
                for(float d=.08f;d<=12.f;d+=.04f){
                    const Vec3 p=upperProbe+dir*d;
                    if(!active.walkable(p) || std::abs(active.height(p.x,p.z)-dl.highY)>.08f)break;
                    best=d;
                }
                return best;
            };
            const float neg=spanDir(right*-1.f),pos=spanDir(right);
            dl.center=dl.center+right*((pos-neg)*.5f);
            dl.center.y=dl.lowY;
            dl.halfWidth=std::max(h,(neg+pos)*.5f);
        }
        // Keep machinery off safe start rooms, junctions, ladders, transport and annex crossings.
        // A straight level stretch gives every hazard visible approach and escape,
        // with strict 4-corner gate/transition clearance, uniform wall-to-wall seating,
        // and zero ceiling-anchored traps in open-sky outdoor rooms.
        const bool preferNarrowLedge=(wing>=0 && (beat==7 || beat==9 || beat==10 || beat==13 ||
            (beat==0 && (wing%2)==1))) ||
            (current>=24 && current<landmarkCount && (slot(current)==3 || slot(current)==14));
        const bool hazardEligible=!active.bossArena && !active.safeRoom && current>=24 && !junction(current) && !isAnnex(current) &&
            !active.platform && !active.carrier && !active.dropLedge && !active.slopedRamp && !active.spiralStair && !active.needles &&
            active.obstacle.kind==BodyMove::Walk &&
            (detail%3==1 || detail%4==2 || preferNarrowLedge);
        if(hazardEligible){
            const bool nearOutdoorTransition=active.outdoors ||
                isOutdoors(active.entry.destination) || isOutdoors(active.exit.destination) ||
                (active.branch && isOutdoors(active.branch->destination)) ||
                (active.crossroad && isOutdoors(active.crossroad->destination));
            const float gateSetback=nearOutdoorTransition?.65f:.48f;
            auto lateralSpanAt=[&](Vec3 base,Vec3 right,float sign){
                float lo=0.f,hi=0.f;
                constexpr float maxReach=12.f,step=.04f;
                for(float d=step;d<=maxReach;d+=step){
                    const Vec3 p=base+right*(sign*d);
                    if(!active.walkable(p) || active.traversableFraction(base,p)<.999f ||
                       std::abs(active.height(p.x,p.z)-base.y)>.05f){
                        hi=d;break;
                    }
                    lo=d;hi=d;
                }
                if(hi>lo){
                    for(int it=0;it<8;++it){
                        const float mid=.5f*(lo+hi);
                        const Vec3 p=base+right*(sign*mid);
                        if(active.walkable(p) && active.traversableFraction(base,p)>=.999f &&
                           std::abs(active.height(p.x,p.z)-base.y)<=.05f)lo=mid;
                        else hi=mid;
                    }
                }
                return lo;
            };
            auto pointNearAnyGate=[&](Vec3 p,float extraSetback){
                auto check=[&](const Gate& g){
                    if(g.destination<0)return false;
                    const Vec3 d=p-g.center;
                    if(std::hypot(d.x,d.z)<std::max(g.halfWidth+.34f,extraSetback))return true;
                    const Vec3 gRight{-g.forward.z,0,g.forward.x};
                    const float zDist=std::abs(iron::dot(d,g.forward));
                    const float latDist=std::abs(iron::dot(d,gRight));
                    return zDist<extraSetback && latDist<g.halfWidth+.34f;
                };
                if(check(active.entry) || check(active.exit))return true;
                if(active.branch && check(*active.branch))return true;
                if(active.crossroad && check(*active.crossroad))return true;
                return false;
            };
            auto boxClearsGates=[&](Vec3 c,Vec3 dir,Vec3 right,float halfW,float halfL,float extraSetback){
                if(pointNearAnyGate(c,extraSetback))return false;
                for(float sx:{-1.f,0.f,1.f})for(float sz:{-1.f,0.f,1.f}){
                    const Vec3 pt=c+right*(sx*halfW)+dir*(sz*(halfL+.14f));
                    if(pointNearAnyGate(pt,extraSetback))return false;
                }
                auto straddles=[&](const Gate& g){
                    if(g.destination<0)return false;
                    const Vec3 gRight{-g.forward.z,0,g.forward.x};
                    const float zA=iron::dot(c-dir*(halfL+extraSetback)-g.center,g.forward);
                    const float zB=iron::dot(c+dir*(halfL+extraSetback)-g.center,g.forward);
                    if(zA*zB<=0.f){
                        const float latC=std::abs(iron::dot(c-g.center,gRight));
                        if(latC-halfW<g.halfWidth+.24f)return true;
                    }
                    return false;
                };
                if(straddles(active.entry) || straddles(active.exit))return false;
                if(active.branch && straddles(*active.branch))return false;
                if(active.crossroad && straddles(*active.crossroad))return false;
                return true;
            };
            // Find the best level straight segment that admits a clean uniform-width trap.
            float longest=0;Vec3 a{},b{};
            for(size_t i=1;i<path.size();++i){
                Vec3 delta=path[i]-path[i-1];delta.y=0;const float span=length(delta);
                if(span>longest && std::abs(path[i].y-path[i-1].y)<.05f){longest=span;a=path[i-1];b=path[i];}
            }
            if(longest>2.2f){
                const auto center=(a+b)*.5f;
                const auto direction=iron::unit(Vec3{b.x-a.x,0,b.z-a.z});
                const Vec3 right{direction.z,0,-direction.x};
                HazardKind kind=preferNarrowLedge
                    ?HazardKind::NarrowLedge
                    :static_cast<HazardKind>((detail/4)%6);
                // Outdoor rooms have open sky and 1.0m parapets: NEVER place
                // ceiling-anchored SwingingBlade or SpikePress traps outdoors.
                if(active.outdoors && (kind==HazardKind::SwingingBlade || kind==HazardKind::SpikePress)){
                    kind=(detail&1u)?HazardKind::NarrowLedge:HazardKind::FlameJets;
                }
                const float negSpan=lateralSpanAt(center,right,-1.f);
                const float posSpan=lateralSpanAt(center,right,1.f);
                Vec3 trapCenter=center+right*((posSpan-negSpan)*.5f);
                float trapHalfWidth=std::max(h,(negSpan+posSpan)*.5f);
                // Verify uniform straight wall-to-wall width across the trap's
                // longitudinal envelope so pits/grates never notch into corners
                // or spill past outdoor parapets.
                auto uniformRow=[&](Vec3 rowCenter,float halfW){
                    if(!active.walkable(rowCenter) || std::abs(active.height(rowCenter.x,rowCenter.z)-trapCenter.y)>.05f)
                        return false;
                    if(active.traversableFraction(trapCenter,rowCenter)<.999f)return false;
                    if(pointNearAnyGate(rowCenter,gateSetback))return false;
                    const float nRow=lateralSpanAt(rowCenter,right,-1.f);
                    const float pRow=lateralSpanAt(rowCenter,right,1.f);
                    if(std::abs(nRow-halfW)>.14f || std::abs(pRow-halfW)>.14f)return false;
                    const float innerW=std::max(.05f,halfW-.05f);
                    for(float s:{-innerW,0.f,innerW}){
                        const Vec3 p=rowCenter+right*s;
                        if(!active.walkable(p) || active.traversableFraction(rowCenter,p)<.999f ||
                           std::abs(active.height(p.x,p.z)-trapCenter.y)>.05f)
                            return false;
                    }
                    return true;
                };
                float trapHalfLength=.35f;
                bool placed=false;
                auto isPit=[](HazardKind k){
                    return k==HazardKind::ShiftingFloor || k==HazardKind::CrumblingFloor ||
                           k==HazardKind::NarrowLedge;
                };
                if(isPit(kind)){
                    auto alongSpan=[&](float sign){
                        float best=0.f;
                        constexpr float step=.04f;
                        const float limit=std::max(1.5f,longest*.5f);
                        for(float d=step;d<=limit;d+=step){
                            const Vec3 p=trapCenter+direction*(sign*d);
                            if(!uniformRow(p,trapHalfWidth))break;
                            best=d;
                        }
                        return best;
                    };
                    const float alongNeg=alongSpan(-1.f),alongPos=alongSpan(1.f);
                    const float maxSafeHalf=std::min(alongNeg,alongPos);
                    const float landingBuf=nearOutdoorTransition?.42f:.34f;
                    const float pitHalf=std::max(0.f,maxSafeHalf-landingBuf);
                    const float minPitHalf=.36f;
                    const float maxTry=std::min(pitHalf,1.15f);
                    for(float tryHalf=maxTry;tryHalf>=minPitHalf-.001f;tryHalf-=.06f){
                        const float hTry=std::max(minPitHalf,tryHalf);
                        if(boxClearsGates(trapCenter,direction,right,trapHalfWidth,hTry,gateSetback)){
                            trapHalfLength=hTry;
                            placed=true;
                            break;
                        }
                    }
                    if(!placed && !active.outdoors && maxSafeHalf>=.35f &&
                       boxClearsGates(trapCenter,direction,right,trapHalfWidth,.35f,gateSetback)){
                        trapHalfLength=.35f;
                        placed=true;
                    }
                    if(!placed){
                        // Downgrade cleanly: outdoors -> FlameJets (never ceiling SwingingBlade!).
                        kind=active.outdoors?HazardKind::FlameJets:HazardKind::SwingingBlade;
                    }
                }
                if(!placed){
                    const float checkLen=.35f;
                    if(uniformRow(trapCenter,trapHalfWidth) &&
                       uniformRow(trapCenter-direction*.22f,trapHalfWidth) &&
                       uniformRow(trapCenter+direction*.22f,trapHalfWidth) &&
                       boxClearsGates(trapCenter,direction,right,trapHalfWidth,checkLen,gateSetback)){
                        trapHalfLength=checkLen;
                        placed=true;
                    }
                }
                if(placed){
                    active.hazard=Hazard{kind,trapCenter,direction,trapHalfWidth,trapHalfLength,float(detail%4)*.37f};
                }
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
            return std::abs(iron::dot(d,gate.forward))<jambTolerance && iron::length(d)<gate.halfWidth+jambTolerance;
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
        if(active.bossArena){
            // Populate grounded Boss Spawn Point and stage-specific Destructible Cover Slots
            // strictly on walkable floor, clear of doorways, stone columns, and main sightline.
            // - Stage 0: 6 outer-ring / colonnade cover barricades.
            // - Stage 1: 5 fresh mid-arena tactical cover positions around diagonal charge lanes.
            // - Stage 2: 4 sturdy perimeter cover bulwarks ringing the shattered showdown pit.
            const float cx=.5f*(left+right),cz=.5f*(nearZ+farZ);
            const float hx=.5f*(right-left),hz=.5f*(farZ-nearZ);
            const float baseFloorY=active.height(cx,cz);
            for(auto& col:active.bossObstacles)col.center.y=baseFloorY;
            for(auto& col:active.bossPrevObstacles)col.center.y=baseFloorY;
            for(auto& rb:active.bossRubblePlinths)rb.center.y=baseFloorY;
            Vec3 arenaFwd=iron::unit(Vec3{active.exit.center.x-active.entry.center.x,0.f,
                                          active.exit.center.z-active.entry.center.z},active.entry.forward);
            if(std::abs(arenaFwd.x)>=std::abs(arenaFwd.z))arenaFwd={arenaFwd.x>=0.f?1.f:-1.f,0.f,0.f};
            else arenaFwd={0.f,0.f,arenaFwd.z>=0.f?1.f:-1.f};
            const Vec3 arenaLat{-arenaFwd.z,0.f,arenaFwd.x};
            const float alongHalf=std::abs(arenaFwd.x)>.5f?hx:hz;
            const float latHalf=std::abs(arenaFwd.x)>.5f?hz:hx;
            const float offAlong=std::clamp(alongHalf*.50f,1.85f,2.75f);
            const float offLat=std::clamp(latHalf*.50f,1.85f,2.75f);
            Vec3 spawnCand=Vec3{cx,baseFloorY,cz}+arenaFwd*std::min(1.00f,offAlong*.26f);
            if(!active.walkable(spawnCand))spawnCand={cx,baseFloorY,cz};
            spawnCand=active.closest(spawnCand);
            spawnCand.y=active.height(spawnCand.x,spawnCand.z);
            active.bossSpawnPoint=spawnCand;

            auto distToPath=[&](Vec3 p){
                float best=1e9f;
                for(size_t i=1;i<path.size();++i){
                    const Vec3 a=path[i-1],d=path[i]-a;
                    const float l2=d.x*d.x+d.z*d.z;
                    const float t=l2>1e-8f?std::clamp(((p.x-a.x)*d.x+(p.z-a.z)*d.z)/l2,0.f,1.f):0.f;
                    best=std::min(best,std::hypot(p.x-(a.x+d.x*t),p.z-(a.z+d.z*t)));
                }
                return best;
            };
            constexpr std::array<std::array<uint8_t,2>,8> floorCoverMats{{
                {uint8_t(BossCoverMaterial::StonePlinth),uint8_t(BossCoverMaterial::TimberReliquary)},
                {uint8_t(BossCoverMaterial::StonePlinth),uint8_t(BossCoverMaterial::TimberReliquary)},
                {uint8_t(BossCoverMaterial::IronBarricade),uint8_t(BossCoverMaterial::StonePlinth)},
                {uint8_t(BossCoverMaterial::IronBarricade),uint8_t(BossCoverMaterial::StonePlinth)},
                {uint8_t(BossCoverMaterial::StonePlinth),uint8_t(BossCoverMaterial::BoneOssuary)},
                {uint8_t(BossCoverMaterial::TimberReliquary),uint8_t(BossCoverMaterial::StonePlinth)},
                {uint8_t(BossCoverMaterial::StonePlinth),uint8_t(BossCoverMaterial::BoneOssuary)},
                {uint8_t(BossCoverMaterial::BoneOssuary),uint8_t(BossCoverMaterial::IronBarricade)}
            }};
            const int stage=active.bossArenaStage;
            const size_t maxCover=(stage<=0)?6u:(stage==1)?5u:4u;
            auto tryAddCover=[&](float alongOff,float latOff){
                if(active.bossCoverSlots.size()>=maxCover)return;
                const int idx=int(active.bossCoverSlots.size());
                Vec3 pos=Vec3{cx,baseFloorY,cz}+arenaFwd*alongOff+arenaLat*latOff;
                const float hw=(stage==2)?(.66f+.025f*float((active.bossFloor+idx)%3))
                                         :(.58f+.025f*float((active.bossFloor+idx)%3));
                const float hd=(stage==2)?(.32f+.015f*float((active.bossFloor+idx)%3))
                                         :(.28f+.015f*float((active.bossFloor+idx)%3));
                const float ch=(stage==2)?(1.34f+.04f*float((active.bossFloor+idx)%3))
                                         :(1.24f+.06f*float((active.bossFloor+idx)%4)); // 1.24..1.42 m
                const Vec3 toBoss{active.bossSpawnPoint.x-pos.x,0.f,active.bossSpawnPoint.z-pos.z};
                const float yaw=(toBoss.x*toBoss.x+toBoss.z*toBoss.z>1e-4f)?std::atan2(toBoss.x,toBoss.z):0.f;
                const Vec3 cFwd{std::sin(yaw),0.f,std::cos(yaw)};
                const Vec3 cRight{cFwd.z,0.f,-cFwd.x};
                const float rad=std::hypot(hw,hd);
                if(pos.x-rad<left+.52f || pos.x+rad>right-.52f ||
                   pos.z-rad<nearZ+.52f || pos.z+rad>farZ-.52f)return;
                if(!active.walkable(pos))return;
                for(float sx:{-1.f,1.f})for(float sz:{-1.f,1.f}){
                    const Vec3 corner=pos+cRight*(sx*hw)+cFwd*(sz*hd);
                    if(!active.walkable(corner) || !active.lineOfSight(pos,corner))return;
                }
                if(distToPath(pos)<.68f)return;
                if(std::hypot(pos.x-active.entry.center.x,pos.z-active.entry.center.z)<active.entry.halfWidth+rad+1.10f)return;
                if(std::hypot(pos.x-active.exit.center.x,pos.z-active.exit.center.z)<active.exit.halfWidth+rad+1.10f)return;
                if(std::hypot(pos.x-active.bossSpawnPoint.x,pos.z-active.bossSpawnPoint.z)<1.50f)return;
                for(const auto& col:active.bossObstacles){
                    if(std::hypot(pos.x-col.center.x,pos.z-col.center.z)<std::max(col.halfWidth,col.halfDepth)+rad+.42f)return;
                }
                for(const auto& other:active.bossCoverSlots){
                    if(std::hypot(pos.x-other.position.x,pos.z-other.position.z)<1.40f)return;
                }
                pos.y=active.height(pos.x,pos.z);
                uint8_t mat=floorCoverMats[size_t(std::clamp(active.bossFloor,0,7))][size_t(idx&1)];
                if(stage==2)mat=(idx&1)?uint8_t(BossCoverMaterial::StonePlinth):uint8_t(BossCoverMaterial::IronBarricade);
                active.bossCoverSlots.push_back({idx,pos,yaw,hw,hd,ch,mat});
            };
            const float outerLat=std::min(latHalf-1.15f,offLat*1.48f);
            if(stage<=0){
                // Stage 0: 6 outer-ring / colonnade cover slots.
                tryAddCover(-offAlong*.46f,-offLat*.55f);
                tryAddCover(-offAlong*.46f,+offLat*.55f);
                tryAddCover(-offAlong*.02f,-offLat*1.00f);
                tryAddCover(-offAlong*.02f,+offLat*1.00f);
                tryAddCover(+offAlong*.54f,-outerLat);
                tryAddCover(+offAlong*.54f,+outerLat);
                tryAddCover(-offAlong*.54f,-outerLat);
                tryAddCover(-offAlong*.54f,+outerLat);
                tryAddCover(+offAlong*.48f,-offLat*.62f);
                tryAddCover(+offAlong*.48f,+offLat*.62f);
            }else if(stage==1){
                // Stage 1: 5 fresh mid-arena tactical cover positions along diagonal charge lanes.
                const float diagSign=(active.bossFloor%2==0)?1.f:-1.f;
                const float midLat=std::min(latHalf-1.10f,std::max(1.55f,latHalf*.66f));
                tryAddCover(-alongHalf*.34f,-diagSign*latHalf*.36f);
                tryAddCover(+alongHalf*.36f,+diagSign*latHalf*.36f);
                tryAddCover(+alongHalf*.06f,+midLat);
                tryAddCover(+alongHalf*.06f,-midLat);
                tryAddCover(-alongHalf*.52f,+diagSign*latHalf*.30f);
                // Fallbacks for narrow aspect playspaces.
                tryAddCover(+alongHalf*.52f,-diagSign*latHalf*.30f);
                tryAddCover(-alongHalf*.28f,+midLat);
                tryAddCover(-alongHalf*.28f,-midLat);
                tryAddCover(+alongHalf*.42f,+midLat);
                tryAddCover(+alongHalf*.42f,-midLat);
            }else{
                // Stage 2: 4 sturdy perimeter cover bulwarks ringing the wide showdown pit.
                const float rimLat=std::min(latHalf-1.12f,std::max(2.15f,latHalf*.68f));
                const float rimAlong=std::min(alongHalf-1.35f,std::max(1.75f,alongHalf*.46f));
                tryAddCover(0.f,+rimLat);
                tryAddCover(0.f,-rimLat);
                tryAddCover(-rimAlong,+latHalf*.48f);
                tryAddCover(+rimAlong,-latHalf*.48f);
                // Symmetric perimeter fallbacks.
                tryAddCover(-rimAlong,-latHalf*.48f);
                tryAddCover(+rimAlong,+latHalf*.48f);
                tryAddCover(-alongHalf*.24f,+rimLat);
                tryAddCover(-alongHalf*.24f,-rimLat);
            }
        }
    }
};
} // namespace vesper::dungeon
