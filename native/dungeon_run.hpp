// A run owns a deterministic route and the transient state of its current chamber.
#pragma once
#include "dungeon_layout.hpp"
#include "bitmap_label.hpp"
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
    // Drops on traveling decks retain a local position as the deck moves.
    std::map<uint64_t,std::array<float,2>> deckCargo;
    void groundDrop(uint64_t id,Vec3& p){
        groundRooms[id]=layout.index();
        const auto& deck=layout.room().platform;
        if(!deck)return;
        const auto delta=p-deck->center;
        const bool overPit=std::abs(delta.x)<=deck->halfWidth &&
            p.z>=deck->end.z-deck->halfLength && p.z<=deck->start.z+deck->halfLength;
        if(overPit){
            const float x=std::clamp(delta.x,-deck->halfWidth,deck->halfWidth);
            const float z=std::clamp(delta.z,-deck->halfLength,deck->halfLength);
            deckCargo[id]={x,z};
            p.x=deck->center.x+x;p.z=deck->center.z+z;
        }
    }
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
        const bool patrol=layout.index()>=dungeon::DungeonLayout::landmarkCount;
        if(distance(denizen)>=clearance){
            if(awaitingSpawn && patrol)attack.rest=.30f;
            awaitingSpawn=false;return;
        }
        const auto& cell=layout.room();
        Vec3 best=denizen;float bestScore=-1;
        auto consider=[&](Vec3 point){
            const auto candidate=cell.closest(point);
            const float gap=distance(candidate);
            if(gap<clearance)return;
            const float score=gap+(cell.lineOfSight(head,candidate)==patrol?2.f:0.f);
            if(score>bestScore){best=candidate;bestScore=score;}
        };
        for(size_t i=1;i<cell.path.size();++i)for(float t:{.06f,.5f,.94f})
            consider(cell.path[i-1]*(1-t)+cell.path[i]*t);
        for(const auto& post:cell.patrolPosts)consider(post);
        awaitingSpawn=bestScore<0;
        if(!awaitingSpawn){
            denizen=best;enemyYaw=std::atan2(head.x-best.x,head.z-best.z);
            attack.interrupt();
            if(patrol)attack.rest=.30f;
            awareness={};reaction={};
        }
    }
    void refreshArt(){
        const auto& cell=layout.room();
        art=buildDungeonArt(cell,openedChests.contains(cell.index));
        const auto [station,total]=layout.floorStation(cell.index);
        auto sign=[&](const dungeon::Gate& gate,Vec3 outward,const std::string& label){
            // Stand the enamel plate on the room side of its own lintel.
            const float px=std::min(.009f,gate.halfWidth*1.75f/(6.f*label.size()));
            const Pose frame{gate.center-outward*.095f+Vec3{0,1.98f,0},
                iron::angles(std::atan2(-outward.x,-outward.z))};
            box(art.mesh,frame,{0,0,0},{px*(3.f*label.size()+2),px*4,.006f},{.07f,.09f,.09f});
            const auto first=art.mesh.size();
            bitmapLine(art.mesh,frame,label,2.5f*px,.007f,px);
            for(size_t i=first;i<art.mesh.size();++i)art.mesh[i].textured=3;
        };
        const auto floor="F"+std::to_string(cell.level+1)+" ";
        const auto stationOf=[&](int id){return std::to_string(layout.floorStation(id).first);};
        const auto sideLoop=[](int id){
            return id>=0 && id<dungeon::DungeonLayout::landmarkCount && dungeon::DungeonLayout::slot(id)>=10;
        };
        const int previous=cell.entry.destination;
        std::string back="ENTRANCE";
        if(previous>=0){
            if(dungeon::DungeonLayout::district(previous)!=cell.level)
                back="ASCEND F"+std::to_string(cell.level);
            else back=(sideLoop(cell.index) && !sideLoop(previous)?"REJOIN ":"BACK ")+stationOf(previous);
        }
        sign(cell.entry,cell.entry.forward*-1.f,back);
        const std::string ahead=station==total?(cell.level==7?"FINAL EXIT":"DESCEND F"+std::to_string(cell.level+2)):
            floor+"FORWARD "+std::to_string(station)+" OF "+std::to_string(total);
        sign(cell.exit,cell.exit.forward,sideLoop(cell.index) && !sideLoop(cell.exit.destination)?
             "REJOIN "+stationOf(cell.exit.destination):ahead);
        if(cell.branch){
            const int dest=cell.branch->destination;
            // The middle bay of each optional loop houses its dispensary.
            // A crossover goes straight to the other dispensary. At a main
            // junction, show the transport or obstacle and the rejoining station.
            std::string label;
            if(sideLoop(cell.index))label="DISPENSARY "+stationOf(dest);
            else {
                const bool outward=layout.previousRoom(dest)==cell.index;
                int landing=dest;
                while(sideLoop(landing))landing=outward?layout.nextRoom(landing):layout.previousRoom(landing);
                const int slot=dungeon::DungeonLayout::slot(dest);
                std::string via;
                if(slot==10 || slot==13)via=slot==10?"ROLLERS":"FERRY";
                else switch(dungeon::BodyObstacle::moveFor(seed,cell.level,slot)){
                    case dungeon::BodyMove::Ladder:via="LADDER";break;
                    case dungeon::BodyMove::Duck:via="LOW ARCH";break;
                    case dungeon::BodyMove::Hop:via="SILL";break;
                    default:via="SIDE";break;
                }
                label=via+" TO "+stationOf(landing);
            }
            sign(*cell.branch,cell.branch->forward,label);
        }
    }
    bool refresh(const ControlsArt& library) {
        if(generation==layout.revision() && builtRoom==layout.index()) return false;
        const auto& cell=layout.room();
        refreshArt();
        if(builtRoom==layout.index()){
            denizen=cell.closest(denizen);
            generation=layout.revision();
            return true;
        }
        const auto& path=cell.path;
        auto endpoint=path.back();
        denizen=cell.closest(path[path.size()-2]*.35f+endpoint*.65f);
        denizen.y=cell.height(denizen.x,denizen.z);
        enemyHeight=library.height(enemyAsset());clearance=std::max(1.25f,.35f+library.footprint(enemyAsset()));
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
