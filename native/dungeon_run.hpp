// A run owns a deterministic route and the transient state of its current chamber.
#pragma once
#include "dungeon_layout.hpp"
#include "dungeon_light.hpp"
#include "dungeon_art.hpp"
#include "dungeon_motion.hpp"
#include "injury_encounter.hpp"
#include <set>

namespace vesper::vr {
struct DungeonRun {
    uint32_t seed;
    dungeon::Playspace bounds;
    dungeon::DungeonLayout layout;
    DungeonMotion motion;
    DungeonArt art;
    DungeonLighting light;
    DungeonAwareness awareness;
    LightReaction reaction;
    uint64_t generation=0;
    std::set<int> cleared,openedChests;
    std::map<int,ResidentWound> wounds;
    InjuryAttack attack;
    WoundSpray spray;
    std::map<uint64_t,int> groundRooms;
    std::array<bool,2> burning{true,true};
    Vec3 denizen{};
    float enemyYaw=0,gait=0,enemyHeight=1;
    double time=0,phase=0;
    int builtRoom=-1;
    bool inhabited=false,awaitingSpawn=false;
    float clearance=1.25f;
    DungeonRun(const std::filesystem::path& root,uint32_t routeSeed,float width,float depth,int chamber,bool expanded,const dungeon::DungeonLayout::WingCounts* savedWings=nullptr)
        :seed(routeSeed),bounds{width,depth},layout(seed,bounds,expanded),motion(root) { if(savedWings)layout.restoreWings(*savedWings);layout.enter(chamber); }

    std::string enemyAsset() const {
        const std::string name=dungeonDenizen(layout.room().level);
        return name=="warden"?"assets/warden.glb":"assets/enemies/"+name+".glb";
    }
    Vec3 enemyCenter() const {return denizen+Vec3{0,enemyHeight*.56f,0};}
    bool enemyPresent() const {return inhabited && !awaitingSpawn && !cleared.contains(layout.index());}
    bool inRoom(uint64_t id) const {
        const auto i=groundRooms.find(id);
        return (i==groundRooms.end()?0:i->second)==layout.index();
    }
    void separateArrival(Vec3 head){
        if(!inhabited || cleared.contains(layout.index()))return;
        auto distance=[&](Vec3 p){return std::hypot(p.x-head.x,p.z-head.z);};
        if(distance(denizen)>=clearance){awaitingSpawn=false;return;}
        const auto& cell=layout.room();
        Vec3 best=denizen;float bestScore=-1;
        for(size_t i=1;i<cell.path.size();++i)for(float t:{.18f,.5f,.82f}){
            auto candidate=cell.closest(cell.path[i-1]*(1-t)+cell.path[i]*t);
            const float gap=distance(candidate);
            if(gap<clearance)continue;
            const float score=gap+(cell.lineOfSight(head,candidate)?0.f:2.f);
            if(score>bestScore){best=candidate;bestScore=score;}
        }
        awaitingSpawn=bestScore<0;
        if(!awaitingSpawn){
            denizen=best;enemyYaw=std::atan2(head.x-best.x,head.z-best.z);
            attack.interrupt();awareness={};reaction={};
        }
    }
    bool refresh(const ControlsArt& library) {
        if(generation==layout.revision() && builtRoom==layout.index()) return false;
        const auto& cell=layout.room();
        art=buildDungeonArt(cell,openedChests.contains(cell.index));
        if(builtRoom==layout.index()){
            denizen=cell.closest(denizen);
            generation=layout.revision();
            return true;
        }
        const auto& path=cell.path;
        auto endpoint=path.back();
        denizen=cell.closest(path[path.size()-2]*.35f+endpoint*.65f);
        denizen.y=cell.height(denizen.x,denizen.z);
        enemyHeight=library.height(enemyAsset());clearance=std::max(1.25f,.85f+library.footprint(enemyAsset()));
        auto toward=path.front()-denizen;
        enemyYaw=std::atan2(toward.x,toward.z);
        awareness={};reaction={};gait=0;phase=0;
        attack.interrupt();spray.clear();
        if(auto it=wounds.find(layout.index());it!=wounds.end()){
            denizen=cell.closest({it->second.x,0,it->second.z});enemyYaw=it->second.yaw;
        }
        inhabited=dungeon::DungeonLayout::residentRoom(layout.index());awaitingSpawn=inhabited;
        builtRoom=layout.index();generation=layout.revision();
        return true;
    }
    void updateEnemy(float dt,Vec3 head){
        if(!enemyPresent())return;
        const auto& cell=layout.room();
        const auto eye=enemyCenter();
        reaction=awareness.step(dt,cell.level,light,eye,head-Vec3{0,.24f,0},cell.lineOfSight(eye,head));
        auto next=denizen+reaction.heading*(attack.seconds>=0?0.f:dt*reaction.speed);
        const float oldGap=std::hypot(head.x-denizen.x,head.z-denizen.z);
        const float newGap=std::hypot(head.x-next.x,head.z-next.z);
        if(newGap<.56f && newGap<oldGap)next=denizen;
        next=cell.walk(denizen,next);
        next.y=cell.height(next.x,next.z);
        const auto dx=next.x-denizen.x,dz=next.z-denizen.z;
        const auto travel=std::hypot(dx,dz);
        if(travel>.00005f){
            const float heading=std::atan2(dx,dz);
            enemyYaw+=std::clamp(iron::wrap(heading-enemyYaw),-dt*4,dt*4);
        }
        gait=dt>0?std::clamp(travel/(dt*.52f),0.f,1.f):0;
        phase+=dt*(.8+.3*gait);denizen=next;
    }
};
inline std::optional<LampKind> lampFor(const std::string& key) {
    if(key=="pilgrim_lantern")return LampKind::WatchBeam;
    if(key=="incense_cone")return LampKind::Tallow;
    if(key=="mercy_phial")return LampKind::BlueSalt;
    return {};
}
} // namespace vesper::vr
