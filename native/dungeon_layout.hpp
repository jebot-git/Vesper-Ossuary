// The headset walks a bounded physical circuit. A doorway loads a new Euclidean
// chart onto the next portion of that circuit, preserving metre-scale tracking.
#pragma once
#include "xr_hands.hpp"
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
struct Gate {Vec3 center,forward;float halfWidth;};
struct DungeonRoom {
    int index=0,level=0,part=0;
    float halfWidth=0;
    std::vector<Vec3> path;
    Gate entry{},exit{};
    std::optional<Carrier> carrier;
    std::vector<WalkRect> floors;
    std::vector<WallEdge> edges;

    bool walkable(Vec3 p) const {
        return std::any_of(floors.begin(),floors.end(),[&](const WalkRect& r){return r.contains(p);});
    }
    Vec3 closest(Vec3 p) const {
        Vec3 best=p;float distance=std::numeric_limits<float>::infinity();
        for(const auto& r:floors){
            float x=std::clamp(p.x,r.minX,r.maxX),z=std::clamp(p.z,r.minZ,r.maxZ);
            float d=(x-p.x)*(x-p.x)+(z-p.z)*(z-p.z);
            if(d<distance){distance=d;best={x,r.height(x,z),z};}
        }
        return best;
    }
    float height(float x,float z) const {
        if(carrier && carrier->contains({x,0,z}))return carrier->deckY;
        for(const auto& r:floors) if(r.contains({x,0,z}))return r.height(x,z);
        return closest({x,0,z}).y;
    }
    // Liang-Barsky clipping against the floor cells. The union must cover the
    // entire sightline; endpoints on separate arms of a U cannot see through stone.
    float traversableFraction(Vec3 a,Vec3 b) const {
        for(const auto& r:floors)if(r.contains(a)&&r.contains(b))return 1.f;
        std::vector<std::pair<float,float>> spans;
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
    static constexpr int roomCount=24;
    explicit DungeonLayout(uint32_t seed=1,Playspace bounds={}):key(seed){setBounds(bounds);}
    void setBounds(Playspace bounds){
        if(!bounds.valid())throw std::invalid_argument("Dungeon playspace axes must be between 0.60 and 64 metres");
        auto car=active.carrier;
        area=bounds;
        generate();
        load(current);
        if(car)restoreCarrier(car->progress,car->targetUpper,car->aboard);
    }
    void enter(int roomIndex,bool completed=false){
        if(roomIndex<0||roomIndex>=roomCount)throw std::out_of_range("Unknown dungeon chamber");
        if(completed&&roomIndex!=roomCount-1)throw std::invalid_argument("Only the final chamber can hold a completed descent");
        finished=completed;load(roomIndex);
    }
    void interrupt(){previous.reset();canAdvance=false;canRetreat=false;}
    const DungeonRoom& room() const{return active;}
    const std::vector<Vec3>& stagePath(int roomIndex) const{return routes.at(roomIndex);}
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
    float yaw() const{return turn*iron::pi*.5f;}
    Vec3 translation() const{return offset;}
    Vec3 world(Vec3 stage) const{return offset+spin(stage);}
    hands::Pose world(hands::Pose stage) const{
        return {world(stage.p),iron::compose(iron::angles(yaw()),stage.q)};
    }

    bool step(Vec3 stageHead,float dt=0,bool allowCrossing=true){
        if(!std::isfinite(stageHead.x)||!std::isfinite(stageHead.y)||!std::isfinite(stageHead.z)){
            interrupt();return false;
        }
        dt=std::isfinite(dt)&&dt>=0&&dt<=.25f?dt:0;
        Vec3 stage=bound(stageHead);
        Vec3 next=chart(stage);
        // Tracking loss and reference-space jumps re-establish the pose without
        // interpreting the discontinuity as passage through a portal.
        if(previous && iron::length(stageHead-*previous)>.65f)interrupt();
        bool changed=false;
        Vec3 oldFeet=feet;
        const bool acquiring=!previous;
        if(!previous) {
            if(!active.walkable(next) && !(active.carrier && active.carrier->aboard)) {
                build(next);++version;
            }
            feet=active.closest(next);
        } else {
            auto old=chart(bound(*previous));
            const bool floorExit=!active.carrier||(!active.carrier->aboard && active.carrier->upperLanding(feet));
            const bool floorEntry=!active.carrier||(!active.carrier->aboard && !active.carrier->upperLanding(feet));
            const bool forward=allowCrossing&&floorExit&&canAdvance&&crossed(active.exit,old,next,1,stageHead.y);
            const bool reverse=allowCrossing&&floorEntry&&canRetreat&&crossed(active.entry,old,next,-1,stageHead.y);
            if((forward&&current+1<roomCount)||(reverse&&current>0)){
                if(reverse)finished=false;
                load(current+(forward?1:-1),reverse);
                next=chart(stage);
                feet=active.closest(next);
                changed=true;
            }else{
                if(forward&&current+1==roomCount)finished=true;
                if(next.x!=old.x||next.z!=old.z)feet=active.walk(feet,next);
            }
        }
        if(active.carrier)ride(oldFeet,next,dt,acquiring||changed);
        // Only arm a door from its approach side. Resting on the threshold,
        // looking around or reversing head orientation does not retrigger it.
        const float band=std::min(.08f,active.halfWidth*.44f);
        if(iron::dot(feet-active.exit.center,active.exit.forward)<-band)canAdvance=true;
        if(iron::dot(feet-active.entry.center,active.entry.forward)>band)canRetreat=true;
        previous=stageHead;
        auto rotated=spin(stageHead);
        offset={feet.x-rotated.x,feet.y+std::max(0.f,.045f-stageHead.y),feet.z-rotated.z};
        return changed;
    }
private:
    uint32_t key;
    Playspace area;
    int current=0,turn=0;
    uint64_t version=0;
    bool finished=false,canAdvance=false,canRetreat=false;
    float width=0,margin=0,dockDelay=0;
    bool cabinArmed=true,restoredCar=false,approachUpper=false;
    Vec3 feet{},offset{},origin{};
    std::optional<Vec3> previous;
    std::array<std::vector<Vec3>,roomCount> routes;
    DungeonRoom active;

    Vec3 spin(Vec3 p) const {
        switch(turn){case 1:return {p.z,p.y,-p.x};case 2:return {-p.x,p.y,-p.z};
        case 3:return {-p.z,p.y,p.x};default:return p;}
    }
    Vec3 chart(Vec3 stage) const{return spin(Vec3{stage.x-origin.x,0,stage.z-origin.z});}
    Vec3 bound(Vec3 p) const {
        return {std::clamp(p.x,-area.width*.5f+margin,area.width*.5f-margin),0,
                std::clamp(p.z,-area.depth*.5f+margin,area.depth*.5f-margin)};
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
    void generate(){
        const float size=std::min(area.width,area.depth);
        margin=std::min(.16f,size*.07f);
        width=std::min(.6f,size*.109f);
        float x=area.width*.5f-margin-width,z=area.depth*.5f-margin-width;
        std::array<Vec3,4> gates{{{0,0,-z},{x,0,0},{0,0,z},{-x,0,0}}};
        int side=0,dir=(mix(key)&1)?1:3;
        for(int i=0;i<roomCount;++i){
            auto& path=routes[i];path.clear();
            const uint32_t bits=mix(key+0x9e3779b9u*unsigned(i+1));
            if(i==0)path.push_back({});
            path.push_back(gates[side]);
            int legs=i==8?1:1+int((bits>>5)&1);
            for(int leg=0;leg<legs;++leg){
                int next=(side+dir)%4;
                Vec3 a=gates[side],b=gates[next],corner=a+b;
                if(i!=8 && ((bits>>(leg+1))&1) && size>1.4f) {
                    // A dogleg through a side chapel changes the path inside the
                    // same tracking rectangle while retaining both gate normals.
                    Vec3 arm=corner-a,cross=b-corner;
                    float t=.43f+float((bits>>12)&15)*.009f;
                    path.push_back(a+arm*t);
                    path.push_back(a+arm*t+cross*.53f);
                    path.push_back(corner+cross*.53f);
                }else path.push_back(corner);
                path.push_back(b);
                side=next;
            }
            // Adjacent spans share a straight crossing midway down the gallery.
            for(size_t j=1;j+1<path.size();){
                Vec3 a=path[j]-path[j-1],b=path[j+1]-path[j];
                if(iron::dot(a,b)>0&&std::abs(a.x*b.z-a.z*b.x)<.000001f)path.erase(path.begin()+j);
                else ++j;
            }
        }
    }
    void load(int i,bool fromExit=false){
        current=i;origin=routes[i].front();
        Vec3 f=routes[i][1]-origin;
        turn=std::abs(f.x)>std::abs(f.z)?(f.x>0?1:3):(f.z>0?2:0);
        offset=spin(origin)*-1.f; build(std::nullopt);
        dockDelay=0;cabinArmed=true;restoredCar=false;
        if(active.carrier && fromExit)restoreCarrier(1,true,false);
        feet=fromExit?active.path.back():active.path.front();offset.y=feet.y;
        interrupt();++version;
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
        active={};active.index=current;active.level=current/3;active.part=current%3;
        const float h=active.halfWidth=width*(active.part==2?.76f:1.f);
        for(auto stage:routes[current])active.path.push_back(chart(stage));
        auto& path=active.path;
        active.entry={path.front(),iron::unit(path[1]-path.front()),h};
        active.exit={path.back(),iron::unit(path.back()-path[path.size()-2]),h};
        if(current==8){
            active.carrier=previousCar.value_or(Carrier{path[1],active.entry.forward,active.exit.forward,h});
        }
        std::vector<WalkRect> mask;
        auto tile=[&](float x0,float x1,float z0,float z1){
            if(x1-x0>seamTolerance && z1-z0>seamTolerance)mask.push_back({x0,x1,z0,z1});
        };
        for(size_t i=0;i+1<path.size();++i){
            auto a=path[i],b=path[i+1];
            // A square landing at each elbow joins the straight corridors. Keep
            // the terminal caps on the threshold planes for both portal mouths.
            const Vec3 tangent=iron::unit(b-a);
            if(i>0)a=a-tangent*h;
            if(i+2<path.size())b=b+tangent*h;
            if(tangent.x!=0)tile(std::min(a.x,b.x),std::max(a.x,b.x),a.z-h,a.z+h);
            else tile(a.x-h,a.x+h,std::min(a.z,b.z),std::max(a.z,b.z));
        }
        float left=mask.front().minX,right=mask.front().maxX,nearZ=mask.front().minZ,farZ=mask.front().maxZ;
        for(const auto& r:mask){
            left=std::min(left,r.minX);right=std::max(right,r.maxX);
            nearZ=std::min(nearZ,r.minZ);farZ=std::max(farZ,r.maxZ);
        }
        if(arrival){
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
        const float slope=std::min(.63f,2.4f/(high-low));
        auto gateCuts=[&](Gate g){
            if(std::abs(g.forward.x)>.5f){xs.push_back(g.center.x);zs.insert(zs.end(),{g.center.z-h,g.center.z+h});}
            else{zs.push_back(g.center.z);xs.insert(xs.end(),{g.center.x-h,g.center.x+h});}
        };
        gateCuts(active.entry);gateCuts(active.exit);
        if(auto c=active.carrier){
            xs.insert(xs.end(),{c->center.x-h,c->center.x+h});
            zs.insert(zs.end(),{c->center.z-h,c->center.z+h});
        }
        if(active.part==1){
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
            if(active.part==1){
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
                if(!isOpening(middle,active.entry)&&!isOpening(middle,active.exit))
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
