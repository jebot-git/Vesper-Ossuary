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
    float clearance=2.15f,bodyClearance=.78f;
    Vec3 arrivalHead{},previousPlayer{};
    float arrivalTravel=0;
    bool awaitingApproach=false;
    Vec3 patrolEntry{},patrolPost{};
    std::vector<Vec3> patrolRoute;
    bool patrolReturning=false;
    float patrolRest=0;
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
    void separateArrival(Vec3 head,Vec3 tracked){
        if(!inhabited || cleared.contains(layout.index()))return;
        arrivalHead=tracked;previousPlayer=head;
        patrolEntry=layout.room().closest(head);
        patrolRoute.clear();patrolReturning=false;patrolRest=0;
        arrivalTravel=std::min(.22f,.18f*std::min(bounds.width,bounds.depth));
        awaitingApproach=true;
        attack.interrupt();
        auto distance=[&](Vec3 p){return std::hypot(p.x-head.x,p.z-head.z);};
        const bool patrol=layout.index()>=dungeon::DungeonLayout::landmarkCount;
        if(distance(denizen)>=clearance){
            awaitingSpawn=false;patrolPost=denizen;return;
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
        for(size_t i=1;i<cell.path.size();++i)for(float t:{.04f,.5f,.96f})
            consider(cell.path[i-1]*(1-t)+cell.path[i]*t);
        for(const auto& post:cell.patrolPosts)consider(post);
        awaitingSpawn=bestScore<0;
        if(!awaitingSpawn){
            denizen=best;patrolPost=denizen;enemyYaw=std::atan2(head.x-best.x,head.z-best.z);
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
        enemyHeight=library.height(enemyAsset());
        const float footprint=library.footprint(enemyAsset());
        clearance=std::max(2.15f,1.3f+footprint);
        // Include the resident's horizontal silhouette and room for the player's head.
        bodyClearance=std::clamp(.18f+footprint,.69f,1.11f);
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
    // Connect the generated centerlines at visible waypoints. Both the graph
    // edges and the actual footstep use the same walked floor union as the player.
    void planPatrol(Vec3 goal){
        const auto& room=layout.room();
        if(room.lineOfSight(denizen,goal)){patrolRoute.push_back(goal);return;}
        std::vector<Vec3> nodes{denizen,goal};
        nodes.insert(nodes.end(),room.path.begin(),room.path.end());
        nodes.insert(nodes.end(),room.branchPath.begin(),room.branchPath.end());
        for(const auto& floor:room.floors)
            nodes.push_back({(floor.minX+floor.maxX)*.5f,0,(floor.minZ+floor.maxZ)*.5f});
        const size_t n=nodes.size();
        std::vector<float> distance(n,std::numeric_limits<float>::infinity());
        std::vector<size_t> previous(n,n);
        std::vector<bool> visited(n);
        distance[0]=0;
        for(;;){
            size_t from=n;
            for(size_t i=0;i<n;++i)if(!visited[i] && (from==n || distance[i]<distance[from]))from=i;
            if(from==n || !std::isfinite(distance[from]))return;
            if(from==1)break;
            visited[from]=true;
            for(size_t i=1;i<n;++i){
                if(visited[i])continue;
                const float step=std::hypot(nodes[from].x-nodes[i].x,nodes[from].z-nodes[i].z);
                if(distance[from]+step<distance[i] && room.lineOfSight(nodes[from],nodes[i])){
                    distance[i]=distance[from]+step;previous[i]=from;
                }
            }
        }
        for(size_t i=1;i!=0;i=previous[i])patrolRoute.push_back(nodes[i]);
    }
    Vec3 patrolStep(float dt){
        if(attack.seconds>=0 || dt<=0)return denizen;
        patrolRest=std::max(0.f,patrolRest-dt);
        if(patrolRest>0)return denizen;
        if(patrolRoute.empty()){
            planPatrol(patrolReturning?patrolPost:patrolEntry);
            if(patrolRoute.empty()){patrolRest=1.f;return denizen;}
        }
        const auto dest=patrolRoute.back();
        const Vec3 delta{dest.x-denizen.x,0,dest.z-denizen.z};
        const float distance=iron::length(delta);
        const float step=dt*dungeonSight.at(layout.room().level).speed*.83f;
        if(distance>step)return denizen+delta*(step/distance);
        patrolRoute.pop_back();
        if(patrolRoute.empty()){patrolReturning=!patrolReturning;patrolRest=.80f;}
        return dest;
    }
    // Look far enough ahead to choose a side-step before a backward step runs
    // into a jamb. Limit each actual footstep to the visible floor along its ray.
    Vec3 yieldStep(Vec3 away,float travel)const{
        if(travel<=0)return denizen;
        const auto& cell=layout.room();
        const float sign=(seed+cell.index)%2?1.f:-1.f;
        const Vec3 side{-away.z*sign,0,away.x*sign};
        constexpr float probe=.44f;
        float best=0;
        Vec3 next=denizen;
        for(const auto [back,lateral]:std::array<std::pair<float,float>,11>{{
            {1,0},{.80f,.60f},{.80f,-.60f},{.38f,.925f},{.38f,-.925f},{0,1},{0,-1},
            {-.38f,.925f},{-.38f,-.925f},{-.7071f,.7071f},{-.7071f,-.7071f}}}){
            const auto direction=away*back+side*lateral;
            const float reach=probe*cell.traversableFraction(denizen,denizen+direction*probe);
            const float score=reach*(.65f+.35f*back);
            if(score<=best || reach<.008f)continue;
            best=score;next=denizen+direction*std::min(travel,reach);
            if(reach>=probe)break; // Later candidates have less backward clearance at full reach.
        }
        return next;
    }
    void updateEnemy(float dt,Vec3 head,Vec3 tracked,bool ranged=false,bool opening=false){
        if(!enemyPresent())return;
        const Vec3 playerStep{head.x-previousPlayer.x,0,head.z-previousPlayer.z};
        previousPlayer=head;
        if(awaitingApproach){
            if(std::hypot(tracked.x-arrivalHead.x,tracked.z-arrivalHead.z)<arrivalTravel)return;
            awaitingApproach=false;
        }
        const auto& cell=layout.room();
        const auto eye=enemyCenter();
        const bool visible=cell.lineOfSight(eye,head);
        reaction=awareness.step(dt,cell.level,light,eye,head-Vec3{0,.24f,0},visible);
        const Vec3 toPlayer{head.x-denizen.x,0,head.z-denizen.z};
        const float gap=iron::length(toPlayer);
        const auto toward=iron::unit(toPlayer,{std::sin(enemyYaw),0,std::cos(enemyYaw)});
        const float closing=dt>0?std::clamp(-iron::dot(playerStep,toward)/dt,0.f,2.f):0.f;
        const bool engaged=visible && reaction.mode!=LightBehaviour::Idle;
        // Between blows a melee resident gives the player a short step of room.
        // A caster leaves enough flight distance to read and intercept its volley.
        const bool recovering=attack.released && attack.rest>.55f;
        const float distance=ranged?(recovering?2.55f:2.05f):std::max(bodyClearance+.03f,recovering?1.24f:.91f);
        const float approachRange=!ranged && !recovering?std::min(1.18f,distance+.08f):distance+.08f;
        const bool planted=opening || attack.seconds>=0;
        Vec3 next=denizen;
        if(reaction.mode!=LightBehaviour::Idle){
            patrolRoute.clear();patrolRest=0;patrolReturning=false;
        }
        if(visible && gap<bodyClearance-.20f){
            // A tracked body can advance even during an enemy's committed strike.
            next=yieldStep(toward*-1.f,dt*std::clamp(closing+.6f,.8f,1.8f));
        }else if(!planted){
            if(reaction.mode==LightBehaviour::Retreat)
                next=yieldStep(reaction.heading,dt*reaction.speed);
            else if(engaged && gap<distance-.07f+std::min(closing*.19f,.24f)){
                const float travel=std::min(dt*std::max(.68f,closing+.26f),distance+.18f-gap);
                next=yieldStep(toward*-1.f,travel);
            }else if(reaction.mode==LightBehaviour::Idle){
                // Foot clearance does not grant a sighting or change light memory.
                if(visible && gap<bodyClearance+std::min(closing*.16f,.16f))
                    next=yieldStep(toward*-1.f,std::min(dt*std::max(.68f,closing+.26f),bodyClearance+.17f-gap));
                else{
                    next=patrolStep(dt);
                    const float nextGap=std::hypot(head.x-next.x,head.z-next.z);
                    if(visible && nextGap<gap && nextGap<bodyClearance+.13f)next=denizen;
                }
            }else if(!engaged || gap>approachRange)
                next=denizen+reaction.heading*(dt*reaction.speed);
        }
        next=cell.walk(denizen,next);
        next.y=cell.height(next.x,next.z);
        const auto dx=next.x-denizen.x,dz=next.z-denizen.z;
        const auto travel=std::hypot(dx,dz);
        if(attack.seconds<0 && (engaged || travel>.00005f)){
            const float heading=engaged?std::atan2(toward.x,toward.z):std::atan2(dx,dz);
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
