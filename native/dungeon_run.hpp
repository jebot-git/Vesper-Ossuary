// A run owns a deterministic route and the transient state of its current chamber.
#pragma once
#include "dungeon_layout.hpp"
#include "gothic_label.hpp"
#include "dungeon_light.hpp"
#include "dungeon_art.hpp"
#include "dungeon_aperture.hpp"
#include "ward_inscription.hpp"
#include "service_rooms.hpp"
#include "dungeon_traversal_art.hpp"
#include "dungeon_hazard_art.hpp"
#include "dungeon_motion.hpp"
#include "injury_encounter.hpp"
#include "mirror_encounter.hpp"
#include "mimic_encounter.hpp"
#include <atomic>
#include <chrono>
#include <random>
#include <set>

namespace vesper::vr {
struct DungeonRun {
    uint32_t seed;
    uint64_t chestLootNonce=0;
    static uint64_t nextChestLootNonce() noexcept {
        static std::atomic<uint64_t> counter{1u};
        uint64_t rdVal=0u;
        try{
            std::random_device rd;
            rdVal=(uint64_t(rd())<<32)^uint64_t(rd());
        }catch(...){
            rdVal=0x9e3779b97f4a7c15ull;
        }
        const uint64_t ticks=uint64_t(std::chrono::high_resolution_clock::now().time_since_epoch().count());
        const uint64_t seq=counter.fetch_add(1u,std::memory_order_relaxed);
        uint64_t x=rdVal ^ (ticks*0xbf58476d1ce4e5b9ull) ^ (seq*0x9e3779b97f4a7c15ull);
        x^=x>>30;x*=0xbf58476d1ce4e5b9ull;
        x^=x>>27;x*=0x94d049bb133111ebull;
        x^=x>>31;
        return x?x:seq;
    }
    dungeon::Playspace bounds;
    dungeon::DungeonLayout layout;
    DungeonMotion motion;
    DungeonArt art;
    DungeonLighting light;
    DungeonAwareness awareness;
    LightReaction reaction;
    uint64_t generation=0;
    uint64_t artBuiltRevision=0;
    int artBuiltRoom=-1;
    std::set<int> cleared,openedChests,openedSecondChests,explored;
    std::map<int,ResidentWound> wounds;
    std::set<int> awakenedMirrors;
    std::map<int,unsigned> servedMeals; // bit 0 bread, bit 1 water
    std::map<int,unsigned> brokenGlass;
    unsigned brokenIn(int room)const{
        const auto entry=brokenGlass.find(room);
        return entry==brokenGlass.end()?0u:entry->second;
    }
    unsigned brokenWindowMask(int room)const{
        return brokenIn(room)&~1u;
    }
    bool isWindowBroken(int room,int windowIndex=-1)const{
        const unsigned mask=brokenWindowMask(room);
        if(windowIndex<=0)return mask!=0u;
        return (mask&(1u<<windowIndex))!=0u;
    }
    // Break a room's window pane (1 or 2; <=0 picks the first unbroken window
    // in the room). Rebuilds current-room art immediately when targeting the
    // active chamber so the intact stained-glass pane becomes a jagged open breach.
    bool breakWindow(int room,int windowIndex=-1){
        int pane=windowIndex;
        if(pane<=0){
            if(room==layout.index()){
                for(const auto& p:art.panes){
                    if(p.index>0 && !p.broken){pane=p.index;break;}
                }
                if(pane<=0){
                    for(const auto& p:art.panes){
                        if(p.index>0){pane=p.index;break;}
                    }
                }
            }
            if(pane<=0)pane=(brokenIn(room)&2u)?2:1;
        }
        if(pane<1 || pane>2)return false;
        const unsigned bit=1u<<pane;
        const bool already=(brokenIn(room)&bit)!=0u;
        brokenGlass[room]|=bit;
        if(room==layout.index())refreshArt();
        return !already;
    }
    // Break the window pane closest to a world-space fixture/ambush position.
    bool breakWindowAt(int room,Vec3 worldPos){
        int bestPane=-1;
        float bestDist=1e9f;
        if(room==layout.index()){
            for(const auto& p:art.panes){
                if(p.index<=0)continue;
                const float d=iron::length(p.center-worldPos);
                if(!p.broken && d<bestDist){bestDist=d;bestPane=p.index;}
            }
            if(bestPane<0){
                for(const auto& p:art.panes){
                    if(p.index<=0)continue;
                    const float d=iron::length(p.center-worldPos);
                    if(d<bestDist){bestDist=d;bestPane=p.index;}
                }
            }
        }
        return breakWindow(room,bestPane);
    }
    std::vector<BreakablePane> windowPanes()const{
        std::vector<BreakablePane> out;
        for(const auto& p:art.panes)if(p.isWindow())out.push_back(p);
        return out;
    }
    std::optional<BreakablePane> nearestWindowPane(Vec3 worldPos,bool unbrokenOnly=true)const{
        const BreakablePane* best=nullptr;
        float bestDist=1e9f;
        for(const auto& p:art.panes){
            if(!p.isWindow() || (unbrokenOnly && p.broken))continue;
            const float d=iron::length(p.center-worldPos);
            if(d<bestDist){bestDist=d;best=&p;}
        }
        return best?std::optional<BreakablePane>(*best):std::nullopt;
    }
    // Rigidly map a position & direction across the shared portal connecting fromRoom -> toRoom
    // (delegates to DungeonLayout::transformAcrossGate).
    std::optional<dungeon::DungeonLayout::CrossGateResult> transformAcrossGate(
        int fromRoom,int toRoom,Vec3 pos,Vec3 dir={0,0,1},float minInwardOffset=.65f) const {
        return layout.transformAcrossGate(fromRoom,toRoom,pos,dir,minInwardOffset);
    }
    // Authoritative solid-wall surface query for the active chamber: verifies a
    // real indoor non-gate masonry wall AND excludes stained-glass windows
    // (intact or broken) and open vista portals. Returns false whenever no solid
    // masonry wall supports `pos` within `maxDist`.
    bool solidWallSurface(Vec3 pos,Vec3& outPoint,Vec3& outInwardNormal,
                          float maxDist=.55f,float gateMargin=.50f,float minEdgeLength=.85f) const {
        return layout.room().solidWallSurfaceFiltered(
            pos,outPoint,outInwardNormal,maxDist,gateMargin,minEdgeLength,
            [&](Vec3 wallPt,Vec3 inward){
                for(const auto& pane:art.panes){
                    if(!pane.isWindow())continue;
                    const Vec3 d{wallPt.x-pane.center.x,0.f,wallPt.z-pane.center.z};
                    const Vec3 paneIn=iron::unit({pane.inward.x,0.f,pane.inward.z},{0.f,0.f,1.f});
                    const Vec3 paneSide{-paneIn.z,0.f,paneIn.x};
                    if(iron::dot(inward,paneIn)>.5f &&
                       std::abs(iron::dot(d,paneIn))<.35f &&
                       std::abs(iron::dot(d,paneSide))<pane.halfWidth+.25f)
                        return false;
                }
                for(const auto& v:art.vistas){
                    const Vec3 d{wallPt.x-v.center.x,0.f,wallPt.z-v.center.z};
                    const Vec3 vOut=iron::unit({v.outward.x,0.f,v.outward.z},{0.f,0.f,1.f});
                    const Vec3 vSide{-vOut.z,0.f,vOut.x};
                    if(std::abs(iron::dot(d,vOut))<std::max(.36f,gateMargin) &&
                       std::abs(iron::dot(d,vSide))<v.halfWidth+gateMargin)
                        return false;
                }
                return true;
            });
    }
    bool isAnchoredToSolidWall(Vec3 pos,float maxDist=.48f,float gateMargin=.50f) const {
        Vec3 pt{},n{};
        return solidWallSurface(pos,pt,n,maxDist,gateMargin);
    }
    GlassAmbush glass;
    MimicState mimic;
    // Two sentries share the dispensary, each with independent guard, wounds
    // and spoils. Only one telegraphs a strike at once.
    static constexpr int secondResidentBase=dungeon::DungeonLayout::roomIdLimit;
    static bool pairedRoom(int id){
        using Layout=dungeon::DungeonLayout;
        if(id<0 || Layout::parallel(id) || Layout::junction(id) || !Layout::residentRoom(id))return false;
        if(id>=Layout::landmarkCount)return Layout::ordinal(id)%3!=0;
        const int s=Layout::slot(id);
        return s==3 || s==6 || s==8 || s==11 || s==12 || s==14 || s==15;
    }
    bool yieldAttackTurn=false,answeredCounter=false;
    uint64_t partnerAttackSerial=0;
    std::vector<Vec3> flankRoute;
    float flankReplan=0;
    static constexpr bool secondResident(int id){
        return id>=secondResidentBase && id<dungeon::DungeonLayout::annexBase;
    }
    static int woundRoom(int id){return secondResident(id)?id-secondResidentBase:id;}
    bool secondActive=false;
    std::optional<Vec3> partner;
    float partnerYaw=0;
    int residentKey(bool other=false)const{return layout.index()+((secondActive!=other)?secondResidentBase:0);}
    bool isDouble()const{return mimic.active<0 && awakenedMirrors.contains(layout.index());}
    // Older checkpoints carry wounds against the original floor resident. Keep
    // those identities until the run ends so damage and severance still match.
    std::map<int,unsigned> savedSpecies;
    std::set<int> legacySolo;
    bool usePsxChests=false;
    struct VistaChest {
        ChestMount mount;
        int roomIndex=-1;
        int level=0;
        bool second=false;
        bool opened=false;
    };
    std::vector<VistaChest> vistaChests;
    bool hasPair()const{return mimic.active<0 && pairedRoom(layout.index()) && !legacySolo.contains(layout.index());}
    unsigned speciesAt(int key) const {
        if(auto i=savedSpecies.find(key);i!=savedSpecies.end())return i->second;
        using Layout=dungeon::DungeonLayout;
        const int room=woundRoom(key),floor=Layout::district(room);
        const unsigned stride=1+2*(chamberNoise(seed,floor)%4);
        unsigned patrol=0;
        const int primary=Layout::primaryPassage(room);
        if(Layout::gallery(primary))
            patrol=Layout::ordinal(primary)/3+((primary-Layout::landmarkCount)%2?4:1)+(primary!=room?2:0);
        else if(Layout::slot(room)==11)patrol=2;
        else if(Layout::slot(room)==14)patrol=3;
        if(secondResident(key))++patrol;
        const unsigned original=(floor+stride*patrol)%dungeonSpecies.size();
        if(activeDenizen(dungeonSpecies[original]))return original;
        // Replace only a retired draw. Preserve every other seeded encounter
        // and avoid duplicating the other guard in a two-resident room.
        const unsigned other=(original+(secondResident(key)?dungeonSpecies.size()-stride:stride))%dungeonSpecies.size();
        const unsigned avoid=secondResident(key)?speciesAt(woundRoom(key)):other;
        const unsigned start=chamberNoise(seed,room)%activeDungeonSpecies.size();
        for(unsigned i=0;i<activeDungeonSpecies.size();++i){
            const unsigned id=activeDungeonSpecies[(start+i)%activeDungeonSpecies.size()];
            if(id!=avoid)return id;
        }
        throw std::logic_error("No active dungeon resident");
    }
    const char* actorId(bool other=false) const {
        return mimic.active>=0?"reliquary_snail":isDouble()?"warden":dungeonDenizen(speciesAt(residentKey(other)));
    }
    bool awakenMirror(float dt,Pose head,bool shattered=false){
        const auto& cell=layout.room();
        if(!art.mirror || inhabited || cell.safeRoom ||
           (!falseGlassRoll(seed,cell.index) && !cell.doppelgangerEligible) ||
           (!shattered && !glass.step(dt,*art.mirror,light,cell,head)))return false;
        const auto& m=*art.mirror;
        auto base=cell.closest(m.center+m.inward*.30f);
        auto gap=[&](Vec3 p){return std::hypot(p.x-head.p.x,p.z-head.p.z);};
        if(gap(base)<1.05f){
            if(!shattered)return false;
            // A hand can shatter the glass at point-blank range. Let the
            // reflection land at the nearest spaced position on walked floor.
            float best=1e8f;
            for(auto post:cell.path)if(gap(post)>=1.05f && length(post-m.center)<best){
                best=length(post-m.center);base=post;
            }
            if(best==1e8f)for(auto post:cell.path)if(gap(post)>gap(base))base=post;
        }
        awakenedMirrors.insert(cell.index);
        denizen=base;denizen.y=cell.height(base.x,base.z);
        enemyYaw=std::atan2(head.p.x-base.x,head.p.z-base.z);
        inhabited=true;awaitingSpawn=false;awaitingApproach=false;
        enemyHeight=1.68f;bodyClearance=.76f;clearance=1.8f;
        previousPlayer=head.p;patrolEntry=head.p;patrolPost=base;
        awareness.lastSeen=head.p;awareness.remembered=LightBehaviour::Pursue;awareness.memory=2;
        attack.interrupt();attack.rest=1.8f;return true;
    }
    InjuryAttack attack;
    WoundSpray spray;
    std::map<uint64_t,int> groundRooms;
    // Generated rewards remain suspended until picked up; manual drops fall.
    std::set<uint64_t> levitatingLoot;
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
        :seed(routeSeed?routeSeed:dungeon::generateRunSeed()),chestLootNonce(nextChestLootNonce()),bounds{width,depth},layout(seed,bounds,expanded),motion(root) { if(savedWings)layout.restoreWings(*savedWings);layout.enter(chamber); }
    DungeonRun(const std::filesystem::path& root,float width,float depth,int chamber=0,bool expanded=false)
        :DungeonRun(root,dungeon::generateRunSeed(),width,depth,chamber,expanded,nullptr) {}
    DungeonRun(const std::filesystem::path& root,int floor,uint32_t floorSeed,dungeon::Playspace area,bool expanded=false,const dungeon::DungeonLayout::WingCounts* savedWings=nullptr)
        :DungeonRun(root,floorSeed,area.width,area.depth,dungeon::DungeonLayout::startingRoomForFloor(floor),expanded,savedWings) {}
    static DungeonRun forFloor(const std::filesystem::path& root,int floor,uint32_t floorSeed,dungeon::Playspace area,bool expanded=false,const dungeon::DungeonLayout::WingCounts* savedWings=nullptr){
        return DungeonRun(root,floor,floorSeed,area,expanded,savedWings);
    }
    static uint32_t nextRunSeed(uint32_t avoid=0){return dungeon::generateRunSeed(avoid);}
    int currentFloor() const noexcept {return layout.currentFloor();}
    float gravityShiftCooldownRemaining() const noexcept {return layout.gravityShiftCooldownRemaining();}
    int gravityShiftLockTarget() const noexcept {return layout.gravityShiftLockTarget();}
    bool returnToCityRequested() const noexcept {return layout.returnToCityRequested();}
    void clearReturnToCityRequest() noexcept {layout.clearReturnToCityRequest();}
    bool bossReturnPortalActive() const noexcept {return layout.bossReturnPortalActive();}
    Vec3 bossReturnPortalCenter() const noexcept {return layout.bossReturnPortalCenter();}
    Vec3 bossReturnPortalOutward() const noexcept {return layout.bossReturnPortalOutward();}
    dungeon::SpecialRoomGlyph specialRoomGlyph(int roomIndex) const {return layout.specialRoomGlyph(roomIndex);}
    dungeon::SpecialRoomGlyph doorwayGlyph(int fromRoom,int destRoom,bool isExitGate=false) const {
        return layout.doorwayGlyph(fromRoom,destRoom,isExitGate);
    }
    bool isBossArena(int room) const {return dungeon::DungeonLayout::isBossArena(room);}
    bool isBossArena() const {return layout.room().bossArena;}
    int bossFloor() const {return layout.room().bossFloor;}
    Vec3 bossSpawnPoint() const {return layout.room().bossSpawnPoint;}
    const std::vector<dungeon::BossCoverSlot>& bossCoverSlots() const {return layout.room().bossCoverSlots;}
    const std::vector<dungeon::BossObstaclePillar>& bossObstacles() const {return layout.room().bossObstacles;}
    bool bossGateSealed(int floor) const {return layout.bossGateSealed(floor);}
    bool bossGateSealed() const {return layout.bossGateSealed();}
    bool unlockBossGate(int floor){
        const bool unlocked=layout.unlockBossGate(floor);
        if(unlocked && layout.room().bossArena && layout.room().bossFloor==floor){
            // Immediately rebuild active arena art so the iron gate opens on this frame;
            // leave `generation` behind `layout.revision()` so ControlsScene::frame()'s
            // refresh() also detects the revision change and bumps geometryRevision().
            refreshArt();
        }
        return unlocked;
    }
    int bossArenaStage(int floor) const {return layout.bossArenaStage(floor);}
    int bossArenaStage() const {return layout.bossArenaStage();}
    float bossArenaStageTransition(int floor) const {return layout.bossArenaStageTransition(floor);}
    float bossArenaStageTransition() const {return layout.bossArenaStageTransition();}
    bool setBossArenaStage(int floor,int stage,float transitionProgress=1.f){
        const bool changed=layout.setBossArenaStage(floor,stage,transitionProgress);
        if(changed && layout.room().bossArena && layout.room().bossFloor==floor){
            refreshArt();
        }
        return changed;
    }
    bool setBossArenaTransition(int floor,float t){
        const bool changed=layout.setBossArenaTransition(floor,t);
        if(changed && layout.room().bossArena && layout.room().bossFloor==floor){
            refreshArt();
        }
        return changed;
    }
    bool setBossArenaTransition(float t){
        return isBossArena()?setBossArenaTransition(bossFloor(),t):false;
    }
    Vec3 safeArenaSpotNear(Vec3 pos,float clearance=.42f) const {
        return layout.safeArenaSpotNear(pos,clearance);
    }
    void resetBossArenaStages(){
        const uint64_t before=layout.revision();
        layout.resetBossArenaStages();
        if(layout.revision()!=before && layout.room().bossArena)refreshArt();
    }

    std::string enemyAsset(bool other=false) const {
        const std::string name=actorId(other);
        return name=="warden"?"assets/warden.glb":"assets/enemies/"+name+".glb";
    }
    void refreshBody(const ControlsArt& library){
        enemyHeight=library.height(enemyAsset());
        const float footprint=library.footprint(enemyAsset());
        clearance=std::max(2.15f,1.3f+footprint);
        // Include the resident's horizontal silhouette and room for the player's head.
        bodyClearance=std::clamp(.18f+footprint,.69f,1.11f);
        if(isDouble()){enemyHeight=1.68f;bodyClearance=.76f;clearance=1.8f;}
    }
    Vec3 enemyCenter() const {return denizen+Vec3{0,enemyHeight*.56f,0};}
    bool enemyPresent() const {return inhabited && !awaitingSpawn && (mimic.active>=0?!mimic.defeated.contains(mimic.active):!cleared.contains(residentKey()));}
    bool inRoom(uint64_t id) const {
        const auto i=groundRooms.find(id);
        return (i==groundRooms.end()?0:i->second)==layout.index();
    }
    void separateArrival(Vec3 head,Vec3 tracked){
        if(!inhabited || cleared.contains(residentKey()))return;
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
    void placePartner(Vec3 head){
        if(!hasPair() || awaitingSpawn || cleared.contains(residentKey(true)))return;
        const auto distance=[](Vec3 a,Vec3 b){return std::hypot(a.x-b.x,a.z-b.z);};
        const auto& room=layout.room();
        if(partner)return;
        float best=-1;std::optional<Vec3> next;
        auto candidate=[&](Vec3 p){
            const float d=distance(p,head),separation=distance(p,denizen);
            if(d<clearance || separation<std::max(1.2f,bodyClearance*2))return;
            const float score=(room.lineOfSight(head,p)?6.f:0.f)-std::abs(d-clearance-.55f)+std::min(separation,2.6f)*.30f;
            if(score>best){next=p;best=score;}
        };
        if(!partner){
            if(auto it=wounds.find(residentKey(true));it!=wounds.end()){
                candidate(room.closest({it->second.x,0,it->second.z}));
                if(next){partner=next;partnerYaw=it->second.yaw;return;}
            }
        }
        for(const auto& r:room.floors)for(float x:{.14f,.86f})for(float z:{.14f,.86f}){
            const auto px=r.minX+x*(r.maxX-r.minX),pz=r.minZ+z*(r.maxZ-r.minZ);
            candidate({px,r.height(px,pz),pz});
        }
        for(const auto& sector:room.sectors){
            Vec3 center{};
            for(auto p:sector.corners)center=center+p*.25f;
            candidate(center);
            for(auto p:sector.corners)candidate(center*.33f+p*.67f);
        }
        partner=next;
        if(partner)partnerYaw=std::atan2(head.x-partner->x,head.z-partner->z);
    }
    // The waiting resident takes up a flank. Both feet and approach stay on
    // walked floor. Only the resident with the turn runs an attack clock.
    void flankPartner(float dt,Vec3 head){
        if(!partner || awaitingApproach || dt<=0)return;
        const auto& room=layout.room();

        const Vec3 delta{partner->x-head.x,0,partner->z-head.z};
        const auto away=iron::unit(delta,{1,0,0});
        const auto active=iron::unit(Vec3{denizen.x-head.x,0,denizen.z-head.z},away);
        const Vec3 side{-active.z,0,active.x};
        const auto flank=iron::unit(active*.28f+side*(iron::dot(side,away)<0?-1.f:1.f));
        const float radius=1.65f;
        auto step=length(delta)<bodyClearance?away:flank*radius-delta;
        if(!room.lineOfSight(head,*partner)){
            flankReplan-=dt;
            if(flankReplan<=0){
                flankRoute.clear();planRoute(*partner,room.closest(head),flankRoute);
                flankReplan=1.f;
            }
            while(!flankRoute.empty() && std::hypot(flankRoute.back().x-partner->x,
                  flankRoute.back().z-partner->z)<.06f)flankRoute.pop_back();
            if(flankRoute.empty())return;
            step=flankRoute.back()-*partner;step.y=0;
        }else {flankRoute.clear();flankReplan=0;}
        const float speed=length(delta)>2.8f?1.3f:length(delta)<bodyClearance?.95f:.54f;
        const Vec3 next=room.walk(*partner,*partner+iron::unit(step,{})*std::min(dt*speed,length(step)));
        partner->x=next.x;partner->z=next.z;partner->y=room.height(next.x,next.z);
        partnerYaw=std::atan2(head.x-next.x,head.z-next.z);
        if(auto wound=wounds.find(residentKey(true));wound!=wounds.end()){
            wound->second.x=next.x;wound->second.z=next.z;wound->second.yaw=partnerYaw;
        }
    }
    int lightRoom() const {
        return dungeon::DungeonLayout::exposureId(layout.index());
    }
    void refreshArt(){
        const auto& cell=layout.room();
        artBuiltRevision=layout.revision();
        artBuiltRoom=cell.index;
        auto neighbour=layout;
        std::map<int,SharedAperture> apertures;
        std::vector<masonry::FloorGateBand> floorBands;
        auto prepare=[&](const dungeon::Gate& gate,Vec3 outward){
            if(gate.destination<0)return;
            neighbour.enter(gate.destination);
            const auto& room=neighbour.room();
            const dungeon::Gate* landing=&room.entry;
            if(room.exit.destination==cell.index)landing=&room.exit;
            else if(room.branch && room.branch->destination==cell.index)landing=&*room.branch;
            else if(room.crossroad && room.crossroad->destination==cell.index)landing=&*room.crossroad;
            if(landing->destination!=cell.index)return;
            const auto inward=landing->forward*(landing==&room.entry?1.f:-1.f);
            const auto result=sharedAperture(cell,gate,outward,room,*landing,inward);
            apertures.insert_or_assign(gate.destination,result);
            const bool mixed=(cell.outdoors != room.outdoors);
            floorBands.push_back({gate.destination,(result.solidReturn || mixed)?gate.center:result.sourceCenter,
                                  (result.solidReturn || mixed)?gate.halfWidth:result.halfWidth});
        };
        prepare(cell.entry,cell.entry.forward*-1.f);
        prepare(cell.exit,cell.exit.forward);
        if(cell.branch)prepare(*cell.branch,cell.branch->forward);
        if(cell.crossroad)prepare(*cell.crossroad,cell.crossroad->forward);
        vistaChests.clear();
        const bool skipClassicChest=usePsxChests;
        art=buildDungeonArt(cell,openedChests.contains(cell.index),openedSecondChests.contains(cell.index),false,-1,brokenIn(cell.index),floorBands,
            skipClassicChest || mimic.active==MimicState::key(cell.index,false),skipClassicChest || mimic.active==MimicState::key(cell.index,true),seed);
        auto inscribe=[&](DungeonArt& shell,int level){
            if(!shell.inscription)return;
            const auto& m=*shell.inscription;
            const Pose face{m.center,iron::angles(std::atan2(m.inward.x,m.inward.z))};
            inscription::draw(shell.mesh,face,m.halfWidth,seed,level);
        };
        auto furnish=[&](DungeonArt& shell,int chamber){
            const auto used=servedMeals.find(chamber);
            const size_t before=shell.mesh.size();
            service::furnish(shell,used==servedMeals.end()?0:used->second);
            // Strip legacy room-name / instruction wall plaque text; special rooms
            // are identified purely by carved doorway glyphs and diegetic props.
            auto tail=shell.mesh.begin()+ptrdiff_t(before);
            shell.mesh.erase(std::remove_if(tail,shell.mesh.end(),
                                            [](const auto& v){return v.textured<0.f;}),
                             shell.mesh.end());
        };
        inscribe(art,cell.level);
        furnish(art,cell.index);
        // Each doorway looks into its actual reciprocal entrance. Transform the
        // neighbour's collision-derived shell rigidly, including its floor height,
        // instead of guessing the shape of a passage from the source door.
        auto vista=[&](const dungeon::Gate& gate,Vec3 outward){
            if(gate.destination<0)return;
            neighbour.enter(gate.destination);
            const auto& room=neighbour.room();
            const dungeon::Gate* landing=&room.entry;
            if(room.exit.destination==cell.index)landing=&room.exit;
            else if(room.branch && room.branch->destination==cell.index)landing=&*room.branch;
            else if(room.crossroad && room.crossroad->destination==cell.index)landing=&*room.crossroad;
            if(landing->destination!=cell.index)return;
            const Vec3 inward=landing->forward*(landing==&room.entry?1.f:-1.f);
            const Vec3 right{inward.z,0,-inward.x},across{outward.z,0,-outward.x};
            const auto found=apertures.find(gate.destination);
            if(found==apertures.end())return;
            const auto& aperture=found->second;
            const auto& edges=aperture.edges;
            const bool openAirJoin=cell.outdoors && room.outdoors;
            const bool mixedOutdoor=cell.outdoors != room.outdoors;
            // On mixed indoor<->outdoor and outdoor<->outdoor transitions keep
            // the vista aperture tightly bound to the physical doorway throat
            // so adjoining rooms never slice past outdoor parapets into open sky.
            const float viewHalf=mixedOutdoor?gate.halfWidth:
                                 openAirJoin?std::min(aperture.halfWidth,gate.halfWidth+.04f):
                                 aperture.halfWidth;
            const Vec3 viewCenter=(mixedOutdoor || openAirJoin)?gate.center:aperture.sourceCenter;
            float ribHeight=2.20f;
            for(int i=0;i<=40;++i){const float u=-edges[0]+(edges[0]+edges[1])*i/40;
                for(float z:{-.15f,0.f,.15f}){
                    const auto p=gate.center+across*u+outward*z,q=landing->center+right*u+inward*z;
                    if(cell.walkable(p))ribHeight=std::max(ribHeight,cell.height(p.x,p.z)-gate.center.y+2.12f);
                    if(room.walkable(q))ribHeight=std::max(ribHeight,room.height(q.x,q.z)-landing->center.y+2.12f);
                }
            }
            masonry::Workshop frame(gate.center,outward);
            masonry::Workshop beyondOnly(gate.center,outward);
            masonry::Workshop sourceOnly(gate.center,outward);
            const auto iron=masonry::Paint{masonry::Iron,{.45f,.47f,.49f}};
            const int trimLevel=std::min(cell.level,room.level);
            const auto baseStone=trimLevel==5?masonry::oak:trimLevel==2?masonry::soot:masonry::stone;
            const auto capFinish=trimLevel==5?masonry::oak:masonry::brass;
            const auto ironTrim=masonry::ironwork;
            // Verify that a jamb/pier flank is physically anchored into solid
            // non-walkable wall mass (never standing freestanding in open floor
            // or sticking above 1.0m outdoor parapets).
            auto cellSideAnchored=[&](float sign,float dist,bool allowOutdoor=false){
                if(cell.outdoors && !allowOutdoor)return false;
                for(float off:{.08f,.24f,.42f}){
                    if(cell.walkable(frame.world({sign*(dist+off),0,-.06f})))return false;
                }
                if(cell.walkable(frame.world({sign*(dist+.08f),0,-.18f})))return false;
                return true;
            };
            auto roomSideAnchored=[&](float sign,float dist,bool allowOutdoor=false){
                if(room.outdoors && !allowOutdoor)return false;
                auto toRoom=[&](Vec3 p){
                    const auto d=p-gate.center;
                    return landing->center+right*iron::dot(d,across)+inward*iron::dot(d,outward);
                };
                for(float off:{.08f,.24f,.42f}){
                    if(room.walkable(toRoom(frame.world({sign*(dist+off),0,.06f}))))return false;
                }
                if(room.walkable(toRoom(frame.world({sign*(dist+.08f),0,.18f}))))return false;
                return true;
            };
            // Workshop's local right is opposite the renderer's across axis.
            bool hasJamb[2]{false,false};
            bool hasPilaster[2]{false,false};
            float pilasterX[2]{edges[0],-edges[1]};
            const float pierTop=openAirJoin?1.00f:ribHeight;
            if(!aperture.solidReturn){
                // Seat subtle iron boundary markers where route-safe, and only
                // emit a dressed stone pilaster when grounded into solid walls
                // on BOTH sides of the threshold (never freestanding mid-room).
                for(int side=0;side<2;++side){
                    const float sign=side?-1.f:1.f;
                    const float edgeDist=edges[side];
                    auto seatClear=[&](float dist){
                        const auto p=frame.world({sign*dist,0,0});
                        const auto delta=p-gate.center;
                        const auto q=landing->center+right*iron::dot(delta,across);
                        return aperturePathClearance(cell,p)>=.48f && aperturePathClearance(room,q)>=.48f;
                    };
                    if(!openAirJoin && !mixedOutdoor && seatClear(edgeDist)){
                        // Never emit a freestanding vertical pole in the middle of
                        // open walkable floor; require at least one side of the
                        // doorway boundary to meet a real non-walkable wall.
                        const auto rodP=frame.world({sign*edgeDist,0,-.04f});
                        const auto rodD=rodP-gate.center;
                        const auto rodQ=landing->center+right*iron::dot(rodD,across)+inward*.04f;
                        if(!cell.walkable(rodP) || !room.walkable(rodQ)){
                            frame.rod({sign*edgeDist,0,0},{sign*edgeDist,pierTop,0},.035f,iron);
                            hasJamb[side]=true;
                        }
                    }
                    if(openAirJoin || mixedOutdoor)continue;
                    for(float dist=edgeDist;dist<=edgeDist+.12f;dist+=.04f){
                        if(!seatClear(dist) || !seatClear(dist+.12f))continue;
                        if(!cellSideAnchored(sign,dist) || !roomSideAnchored(sign,dist))continue;
                        bool clearVol=true;
                        for(float z:{-.065f,.065f}){
                            const auto p=frame.world({sign*(dist+.06f),0,z});
                            const auto d=p-gate.center;
                            const auto q=landing->center+right*iron::dot(d,across)+inward*iron::dot(d,outward);
                            if((z<0 && aperturePathClearance(cell,p)<.48f) ||
                               (z>0 && aperturePathClearance(room,q)<.48f)){clearVol=false;break;}
                        }
                        if(!clearVol)continue;
                        hasPilaster[side]=true;
                        pilasterX[side]=sign*dist;
                        break;
                    }
                    if(hasPilaster[side]){
                        const float pilHalfW=.065f,pilHalfZ=.068f;
                        const float pilCenter=pilasterX[side]+sign*pilHalfW;
                        float baseY=0.f;
                        for(float z:{-.08f,.08f}){
                            const auto p=frame.world({pilCenter,0,z});
                            const auto d=p-gate.center;
                            const auto q=landing->center+right*iron::dot(d,across)+inward*iron::dot(d,outward);
                            if(z<0 && cell.walkable(p))baseY=std::min(baseY,cell.height(p.x,p.z)-gate.center.y);
                            if(z>0 && room.walkable(q))baseY=std::min(baseY,room.height(q.x,q.z)-landing->center.y);
                        }
                        const float plinthH=.14f,capH=.14f;
                        const float shaftLo=baseY+plinthH,shaftHi=std::max(shaftLo+.06f,pierTop-capH);
                        frame.block({pilCenter,baseY+plinthH*.5f,0},{pilHalfW+.016f,plinthH*.5f,pilHalfZ+.016f},baseStone,.8f);
                        frame.block({pilCenter,.5f*(shaftLo+shaftHi),0},{pilHalfW,.5f*(shaftHi-shaftLo),pilHalfZ},baseStone,.9f);
                        frame.block({pilasterX[side]+sign*.008f,.5f*(shaftLo+shaftHi),0},{.008f,.5f*(shaftHi-shaftLo),pilHalfZ+.004f},ironTrim,.6f);
                        frame.block({pilCenter,pierTop-capH*.5f,0},{pilHalfW+.020f,capH*.5f,pilHalfZ+.020f},capFinish,.8f);
                    }
                }
            }
            // Emit overhead iron lintel rods ONLY on narrow non-solidReturn
            // gates that have symmetric wall-anchored jambs on BOTH sides.
            if(!openAirJoin && !mixedOutdoor && !aperture.solidReturn && hasJamb[0] && hasJamb[1] &&
               cellSideAnchored(1.f,edges[0]) && cellSideAnchored(-1.f,edges[1])){
                frame.rod({edges[0],ribHeight,0},{-edges[1],ribHeight,0},.055f,iron);
                frame.rod({edges[0],ribHeight+.10f,0},{-edges[1],ribHeight+.10f,0},.030f,iron);
            }
            // Emit a continuous dressed stone cornice/lintel whenever BOTH sides
            // have grounded pilaster support anchored into solid walls.
            if(!openAirJoin && !mixedOutdoor && !aperture.solidReturn && hasPilaster[0] && hasPilaster[1]){
                const float xLo=pilasterX[1]-.13f,xHi=pilasterX[0]+.13f;
                if(xHi>xLo+.10f){
                    frame.block({.5f*(xLo+xHi),ribHeight+.135f,0},{.5f*(xHi-xLo),.080f,.13f},baseStone,1.f);
                    frame.block({.5f*(xLo+xHi),ribHeight+.045f,0},{.5f*(xHi-xLo)+.012f,.016f,.145f},ironTrim,.6f);
                }
            }
            // Emit a flush-beveled stone & brass floor threshold kerb across every
            // level walkable segment of the room transition so floor boundaries are
            // always legible without stepping jaggedly over stairs.
            {
                const float xRight=aperture.solidReturn?-std::min(edges[1],gate.halfWidth+.02f):(hasPilaster[1]?pilasterX[1]:-edges[1]);
                const float xLeft=aperture.solidReturn?std::min(edges[0],gate.halfWidth+.02f):(hasPilaster[0]?pilasterX[0]:edges[0]);
                const float span=xLeft-xRight;
                if(span>.08f){
                    const int segs=std::max(4,int(std::ceil(span/.14f)));
                    for(int i=0;i<segs;++i){
                        const float xa=xRight+span*float(i)/segs,xb=xRight+span*float(i+1)/segs;
                        const float xm=.5f*(xa+xb);
                        const auto p=frame.world({xm,0,-.04f});
                        const auto d=p-gate.center;
                        const auto q=landing->center+right*iron::dot(d,across)+inward*.04f;
                        const bool wCell=cell.walkable(p),wRoom=room.walkable(q);
                        if(!wCell && !wRoom)continue;
                        float y=0.f;
                        if(wCell && wRoom){
                            const float yC=cell.height(p.x,p.z)-gate.center.y;
                            const float yR=room.height(q.x,q.z)-landing->center.y;
                            if(std::abs(yC-yR)>.06f)continue;
                            y=std::max(yC,yR);
                        }else if(wCell)y=cell.height(p.x,p.z)-gate.center.y;
                        else y=room.height(q.x,q.z)-landing->center.y;
                        if(std::abs(y)>1.25f)continue;
                        const float halfSeg=.5f*(xb-xa);
                        // Keep strictly below 0.035m (openConnections carve floor) and above 0.002m (zero floor z-fight).
                        frame.block({xm,y+.0085f,0},{halfSeg,.0055f,.050f},baseStone,.7f);
                        frame.block({xm,y+.0148f,0},{halfSeg,.0016f,.010f},ironTrim,.5f);
                        for(float s:{-1.f,1.f})
                            frame.block({xm,y+.0080f,s*.054f},{halfSeg,.0040f,.005f},capFinish,.5f);
                    }
                }
            }
            // These walls form a deep reveal instead of a free-standing line.
            // Check the entire volume against every route in both charts; a
            // side passage or a tight dogleg may run immediately beside a gate.
            auto safeDivider=[&](float inner,float outer,float nearZ,float farZ){
                for(int ix=0;ix<=6;++ix)for(int iz=0;iz<=6;++iz){
                    const float x=inner+(outer-inner)*ix/6.f;
                    const float z=nearZ+(farZ-nearZ)*iz/6.f;
                    const Vec3 p=frame.world({x,0,z});
                    const auto d=p-gate.center;
                    const Vec3 q=landing->center+right*iron::dot(d,across)+inward*iron::dot(d,outward);
                    if((z<0 || (z==0 && nearZ<0)) && (aperturePathClearance(cell,p)<.48f || cell.walkable(p)))return false;
                    if((z>0 || (z==0 && farZ>0)) && (aperturePathClearance(room,q)<.48f || room.walkable(q)))return false;
                }
                return true;
            };
            bool pierOnCell[2]{false,false},pierOnRoom[2]{false,false};
            {
                const float wideGate=std::max(gate.halfWidth,landing->halfWidth);
                for(float flank:{-1.f,1.f}){
                    if(!aperture.solidReturn)continue;
                    const float edge=flank<0?-edges[1]:edges[0];
                    float outside=edge+flank*.43f;
                    const int side=flank<0?1:0;
                    const bool cAnc=cellSideAnchored(flank,edges[side],openAirJoin);
                    const bool rAnc=roomSideAnchored(flank,edges[side],openAirJoin);
                    const bool useSrc=aperture.sourceDepth[side]>0.f && cAnc;
                    const bool useDst=aperture.receiverDepth[side]>0.f && rAnc;
                    if(!useSrc && !useDst)continue;
                    // Never allow a source-side return pier to protrude into any
                    // wall-recessed chest niche in the current chamber.
                    auto pierHitsChest=[&](float inX,float outX,float z0,float z1){
                        for(const auto* cm:{art.chest?&*art.chest:nullptr,art.secondChest?&*art.secondChest:nullptr}){
                            if(!cm)continue;
                            for(int ix=0;ix<=4;++ix)for(int iz=0;iz<=4;++iz){
                                const float px=inX+(outX-inX)*ix/4.f;
                                const float pz=z0+(z1-z0)*iz/4.f;
                                const Vec3 pw=frame.world({px,0,pz});
                                const Vec3 d=pw-cm->sill;
                                const float intoWall=-iron::dot(d,cm->inward);
                                const float along=std::abs(iron::dot(d,cm->along));
                                if(intoWall>-.06f && intoWall<.42f && along<.38f)return true;
                            }
                        }
                        return false;
                    };
                    if(useSrc && pierHitsChest(edge,outside,-aperture.sourceDepth[side],0.f)){
                        float shrunk=edge;
                        for(float wTry=.38f;wTry>=.08f;wTry-=.04f){
                            if(!pierHitsChest(edge,edge+flank*wTry,-aperture.sourceDepth[side],0.f)){
                                shrunk=edge+flank*wTry;break;
                            }
                        }
                        outside=shrunk;
                    }
                    if(std::abs(outside-edge)<.06f && !useDst)continue;
                    const float rawNearZ=useSrc?-aperture.sourceDepth[side]:0.f;
                    const float rawFarZ=useDst?aperture.receiverDepth[side]:0.f;
                    // Seal the 5cm wall-to-pier margin cleanly ONLY when both
                    // sides of the crack are solid non-walkable wall masonry
                    // (preserving open parallel aisles that pass beside edge).
                    float inside=edge;
                    const float flushInside=flank*(wideGate+.004f);
                    if(std::abs(flushInside)<std::abs(edge)){
                        const float midX=.5f*(flushInside+edge);
                        const Vec3 pNear=frame.world({midX,0,-.02f}),pFar=frame.world({midX,0,.02f});
                        const auto dFar=pFar-gate.center;
                        const Vec3 qFar=landing->center+right*iron::dot(dFar,across)+inward*iron::dot(dFar,outward);
                        if(!cell.walkable(pNear) && !room.walkable(qFar) &&
                           safeDivider(flushInside,outside,rawNearZ,rawFarZ))
                            inside=flushInside;
                    }
                    if(safeDivider(inside,outside,rawNearZ,rawFarZ)){
                        // Keep pier faces at least 8mm clear of the z=0 wall plane
                        // on any side that has zero depth, and clear of any parallel
                        // room wall at nearZ/farZ, eliminating coplanar z-fighting.
                        float nearZ=useSrc?rawNearZ:.008f;
                        float farZ=useDst?rawFarZ:-.008f;
                        const float xLo=std::min(inside,outside)-.01f,xHi=std::max(inside,outside)+.01f;
                        auto clearParallelWall=[&](const dungeon::DungeonRoom& r,Vec3 rOrigin,Vec3 rRight,Vec3 rFwd,float& zFace,float pullDir){
                            for(const auto& e:r.edges){
                                const auto da=e.a-rOrigin,db=e.b-rOrigin;
                                const float za=iron::dot(da,rFwd),zb=iron::dot(db,rFwd);
                                if(std::abs(za-zb)>.005f)continue;
                                const float zw=.5f*(za+zb);
                                if(std::abs(zw-zFace)>=.006f)continue;
                                const float xa=-iron::dot(da,rRight),xb=-iron::dot(db,rRight);
                                if(std::max(xa,xb)>xLo && std::min(xa,xb)<xHi){
                                    zFace+=pullDir*.008f;
                                    break;
                                }
                            }
                        };
                        if(useSrc)clearParallelWall(cell,gate.center,across,outward,nearZ,1.f);
                        if(useDst)clearParallelWall(room,landing->center,right,inward,farZ,-1.f);
                        if(farZ-nearZ<.02f)continue;
                        auto& target=(!useSrc && useDst)?beyondOnly:frame;
                        if(useSrc)pierOnCell[side]=true;
                        if(useDst)pierOnRoom[side]=true;
                        const float center=(inside+outside)*.5f;
                        const float half=std::abs(outside-inside)*.5f;
                        const float zCenter=(nearZ+farZ)*.5f,zHalf=(farZ-nearZ)*.5f;
                        // Both directions select the same district-pair finish.
                        const auto& base=baseStone;
                        const float bottom=.15f,top=pierTop-.14f;
                        const int courses=std::max(1,int(std::ceil((top-bottom)/.30f)));
                        const float course=(top-bottom)/courses;
                        const auto& returnFinish=capFinish;
                        auto mortar=base;mortar.color=mortar.color*.68f;
                        target.block({center,(bottom+top)*.5f,zCenter},{half-.014f,std::max(.005f,(top-bottom)*.5f-.005f),std::max(.001f,zHalf-.014f)},mortar,1.f);
                        for(int i=0;i<courses;++i){
                            auto paint=base;
                            paint.color=paint.color*(i%2?.92f:1.10f);
                            const float inset=i%2?.008f:0.f;
                            target.block({center,bottom+(i+.5f)*course,zCenter},
                                         {half-inset,course*.486f,std::max(.001f,zHalf-inset)},paint,1.f);
                        }
                        target.block({center,.075f,zCenter},{half,.075f,zHalf},base,1.f);
                        target.block({center,pierTop-.07f,zCenter},{half,.07f,zHalf},base,1.f);
                        if(openAirJoin){
                            // Match the exact 1.00m -> 1.04m dressed stone parapet coping
                            // so outdoor->outdoor piers never look taller or hollow on top.
                            target.block({center,pierTop+.020f,zCenter},{half+.018f,.020f,zHalf+.018f},base,.8f);
                        }
                    }
                }
            }
            // Close every non-walkable lateral cheek inside the shared vista
            // aperture with flush Room-B-matched masonry so no ray through a
            // portal can ever bypass Room B's side walls into the dark recess.
            auto roomCeilingInfo=[](const dungeon::DungeonRoom& r,float refY){
                float hiY=-1e8f;
                for(const auto& f:r.floors)hiY=std::max({hiY,f.height(f.minX,f.minZ),f.height(f.maxX,f.maxZ)});
                for(const auto& s:r.sectors)for(auto p:s.corners)hiY=std::max(hiY,p.y);
                if(r.platform && r.platform->stairWheel)hiY+=.74f;
                if(hiY<-1e7f)hiY=refY;
                if(r.bossArena){
                    const float spring=hiY+std::max(4.10f,r.ceilingHeight-.95f);
                    const float rise=std::max(.75f,r.ceilingHeight-(spring-hiY));
                    return std::pair{spring-refY,spring+rise-refY};
                }
                const float spring=std::max(hiY,r.carrier?r.carrier->highY:hiY)+2.32f;
                const float rise=std::clamp(r.halfWidth*.84f,.24f,.70f);
                return std::pair{spring-refY,spring+rise-refY};
            };
            const auto [roomSpringH,roomRoofH]=roomCeilingInfo(room,landing->center.y);
            // Outdoor -> Indoor Transition: emit a grounded Gothic Stone Gatehouse
            // Portal on the exterior face so entering an indoor chamber from an
            // open-air rooftop reads as a real stone building doorway rather than
            // a paper-thin floating room slice hanging in open sky.
            if(cell.outdoors && !room.outdoors){
                constexpr std::array<masonry::Paint,8> wallPaints{
                    masonry::soot,{masonry::Tilework,{.46f,.55f,.49f}},masonry::soot,masonry::green,
                    masonry::stone,masonry::oak,masonry::stone,{masonry::Marble,{.36f,.28f,.36f}}};
                constexpr std::array<masonry::Paint,8> trimPaints{
                    masonry::stone,masonry::oak,masonry::ironwork,masonry::green,
                    masonry::pale,masonry::brass,masonry::slate,masonry::gilding};
                const auto ghWall=wallPaints[room.level];
                const auto ghTrim=trimPaints[room.level];
                const auto ghDado=masonry::deck[room.level];
                const float hw=gate.halfWidth;
                const float archSpring=2.05f;
                constexpr float archRise=.24f;
                const float gateTop=std::max(roomSpringH+.30f,2.66f);
                const float zFront=-.18f,zBack=.02f;
                // Measure safe non-walkable lateral flank widths for each stone pier
                // so piers ground solidly onto the flanking parapets without ever
                // encroaching on a walkable side aisle.
                float flankW[2]{.18f,.18f};
                for(int side=0;side<2;++side){
                    const float sign=side?-1.f:1.f;
                    float best=.14f;
                    for(float wTry=.14f;wTry<=.42f;wTry+=.04f){
                        const Vec3 probe=frame.world({sign*(hw+wTry),0,-.08f});
                        if(cell.walkable(probe))break;
                        best=wTry;
                    }
                    flankW[side]=best;
                    const float xInner=sign*hw,xOuter=sign*(hw+best);
                    const float cx=.5f*(xInner+xOuter),hx=.5f*std::abs(xOuter-xInner);
                    const float cz=.5f*(zFront+zBack),hz=.5f*(zBack-zFront);
                    // Lower dado plinth + dressed upper stone pier + moulded capital.
                    frame.block({cx,.38f,cz},{hx,.38f,hz},ghDado,.8f);
                    frame.block({cx,.78f,cz},{hx+.016f,.035f,hz+.016f},ghTrim,.8f);
                    frame.block({cx,.5f*(.815f+gateTop),cz},{hx,.5f*(gateTop-.815f),hz},ghWall,1.f);
                    frame.block({cx,gateTop+.045f,cz},{hx+.024f,.045f,hz+.024f},ghTrim,.8f);
                }
                const float xLo=-(hw+flankW[1]),xHi=(hw+flankW[0]);
                // Pointed gothic stone arch & spandrel wall above the opening
                // (front facade + back return + curved intrados soffit + battlement cap).
                frame.arch({0,archSpring-.01f,zFront},{1,0,0},2.f*hw,.01f,archRise,.055f,ghTrim,true,gateTop-archSpring+.01f,&ghWall);
                // Side spandrel extensions connecting arch top to pier outer edges.
                for(int side=0;side<2;++side){
                    const float aX=side?xLo:hw,bX=side?-hw:xHi;
                    const float cx=.5f*(aX+bX),hx=.5f*std::abs(bX-aX);
                    const float cz=.5f*(zFront+zBack),hz=.5f*(zBack-zFront);
                    if(hx>.005f)frame.block({cx,.5f*(archSpring+gateTop),cz},{hx,.5f*(gateTop-archSpring),hz},ghWall,1.f);
                }
                // Solid overhead lintel slab above the arch apex + crenellated battlement merlons.
                const float apexY=archSpring+archRise;
                const float cz=.5f*(zFront+zBack),hz=.5f*(zBack-zFront);
                frame.block({.5f*(xLo+xHi),.5f*(apexY+gateTop),cz},{.5f*(xHi-xLo),.5f*(gateTop-apexY),hz},ghWall,1.f);
                frame.block({.5f*(xLo+xHi),gateTop+.045f,cz},{.5f*(xHi-xLo)+.028f,.045f,hz+.028f},ghTrim,.8f);
                const int merlons=std::max(3,int(std::round((xHi-xLo)/.48f)));
                const float merlonSpan=(xHi-xLo)/float(merlons);
                for(int m=0;m<merlons;++m){
                    const float mx=xLo+merlonSpan*(float(m)+.5f);
                    frame.block({mx,gateTop+.17f,cz},{merlonSpan*.30f,.085f,hz+.012f},ghWall,.8f);
                    frame.block({mx,gateTop+.265f,cz},{merlonSpan*.34f,.022f,hz+.020f},ghTrim,.8f);
                }
                // Close the deep curved stone intrados soffit from zFront to zBack.
                for(int i=0;i<12;++i){
                    const float t0=-1.f+i/6.f,t1=-1.f+(i+1)/6.f;
                    const auto a0=masonry::Workshop::archPoint({0,0,zFront},{1,0,0},2.f*hw,archSpring,archRise,t0);
                    const auto b0=masonry::Workshop::archPoint({0,0,zFront},{1,0,0},2.f*hw,archSpring,archRise,t1);
                    const auto a1=masonry::Workshop::archPoint({0,0,zBack},{1,0,0},2.f*hw,archSpring,archRise,t0);
                    const auto b1=masonry::Workshop::archPoint({0,0,zBack},{1,0,0},2.f*hw,archSpring,archRise,t1);
                    frame.quad(a0,b0,b1,a1,ghTrim);
                }
                // Exterior back-face masonry panel just behind the gate plane
                // (z = +0.025, source-mesh only). Looking INTO the gate from the
                // room side (eyeSide > -0.045) discards it via vistaPass==1 so
                // the indoor room shows cleanly; viewing the gatehouse from
                // behind across an outdoor courtyard renders a solid stone
                // gatehouse wall instead of a paper-thin hollow arch in mid-air.
                const float zWallBack=.025f;
                sourceOnly.tiledQuad({hw,0,zWallBack},{-hw,0,zWallBack},{-hw,.76f,zWallBack},{hw,.76f,zWallBack},ghDado,.8f);
                sourceOnly.tiledQuad({hw,.76f,zWallBack},{-hw,.76f,zWallBack},{-hw,.815f,zWallBack},{hw,.815f,zWallBack},ghTrim,.8f);
                sourceOnly.tiledQuad({hw,.815f,zWallBack},{-hw,.815f,zWallBack},{-hw,gateTop,zWallBack},{hw,gateTop,zWallBack},ghWall,1.f);
            }
            // Close every non-walkable lateral cheek inside the shared vista
            // aperture (full height for indoor Room B; 1.00m + 4cm coping for
            // outdoor Room B so outdoor->outdoor parapets never leave gaps).
            {
                constexpr std::array<masonry::Paint,8> wallPaints{
                    masonry::soot,{masonry::Tilework,{.46f,.55f,.49f}},masonry::soot,masonry::green,
                    masonry::stone,masonry::oak,masonry::stone,{masonry::Marble,{.36f,.28f,.36f}}};
                constexpr std::array<masonry::Paint,8> trimPaints{
                    masonry::stone,masonry::oak,masonry::ironwork,masonry::green,
                    masonry::pale,masonry::brass,masonry::slate,masonry::gilding};
                const auto roomWall=wallPaints[room.level];
                const auto roomTrim=trimPaints[room.level];
                const auto roomDado=masonry::deck[room.level];
                auto hasViewedGateEdge=[&](float u){
                    for(const auto& e:room.edges){
                        const auto da=e.a-landing->center,db=e.b-landing->center;
                        const float za=iron::dot(da,inward),zb=iron::dot(db,inward);
                        // Only count edges that survive zClip=0.0025 and lie near z=0.
                        if(za<.003f || zb<.003f || za>.012f || zb>.012f)continue;
                        auto d=e.b-e.a;d.y=0;
                        if(iron::length(d)<1e-5f)continue;
                        const Vec3 eIn=iron::unit(Vec3{-d.z,0,d.x});
                        if(iron::dot(eIn,inward)<.99f)continue;
                        const float ua=iron::dot(da,right),ub=iron::dot(db,right);
                        if(u>=std::min(ua,ub)+.004f && u<=std::max(ua,ub)-.004f)return true;
                    }
                    return false;
                };
                const float throatHW=std::min(gate.halfWidth,landing->halfWidth);
                const float xMin=-std::max(edges[1],viewHalf)-.20f;
                const float xMax=std::max(edges[0],viewHalf)+.20f;
                const int samples=std::max(24,int(std::ceil((xMax-xMin)/.010f)));
                const float step=(xMax-xMin)/samples;
                const float zWall=.0065f;
                const float topH=room.outdoors?1.00f:(roomRoofH+.25f);
                auto emitCheekWall=[&](float xa,float xb){
                    // Slightly overlap adjacent masonry without encroaching into the walkable throat.
                    xa-=0.004f;xb+=0.004f;
                    if(xa<throatHW && xb>throatHW)xa=throatHW;
                    if(xa<-throatHW && xb>-throatHW)xb=-throatHW;
                    if(xb-xa<.006f)return;
                    // Flush wall facing back toward the viewer (-Z in local frame).
                    beyondOnly.tiledQuad({xb,-.20f,zWall},{xa,-.20f,zWall},{xa,.74f,zWall},{xb,.74f,zWall},roomDado,.8f);
                    beyondOnly.tiledQuad({xb,.74f,zWall},{xa,.74f,zWall},{xa,.78f,zWall},{xb,.78f,zWall},roomTrim,.8f);
                    const int courses=std::max(1,int(std::ceil((topH-.78f)/1.15f)));
                    for(int k=0;k<courses;++k){
                        const float y0=.78f+(topH-.78f)*float(k)/courses;
                        const float y1=.78f+(topH-.78f)*float(k+1)/courses;
                        beyondOnly.tiledQuad({xb,y0,zWall},{xa,y0,zWall},{xa,y1,zWall},{xb,y1,zWall},roomWall,1.f);
                    }
                    if(room.outdoors){
                        // Matching 4cm stone coping cap on outdoor cheek parapet.
                        beyondOnly.block({.5f*(xa+xb),1.020f,zWall+.010f},{.5f*(xb-xa),.020f,.022f},roomTrim,.8f);
                    }
                };
                bool inClosed=false;
                float runStart=xMin;
                for(int i=0;i<=samples;++i){
                    const float x=xMin+step*i;
                    bool needClose=false;
                    if(i<samples){
                        const float xm=x+step*.5f;
                        const float u=-xm; // frame local +X is -across
                        const Vec3 q=landing->center+right*u+inward*.04f;
                        const bool insideThroat=std::abs(u)<throatHW-.002f;
                        needClose=!insideThroat && !room.walkable(q) && !hasViewedGateEdge(u);
                    }
                    if(needClose && !inClosed){runStart=x;inClosed=true;}
                    else if(!needClose && inClosed){emitCheekWall(runStart,x);inClosed=false;}
                }
            }
            {
                const bool isExitGate=(&gate==&cell.exit);
                const auto glyph=layout.doorwayGlyph(cell.index,gate.destination,isExitGate);
                if(glyph!=dungeon::SpecialRoomGlyph::None){
                    const bool outdoorGatehouse=cell.outdoors && !room.outdoors;
                    const bool hasCornice=!openAirJoin && !mixedOutdoor && !aperture.solidReturn &&
                                          hasPilaster[0] && hasPilaster[1];
                    const float glyphY=outdoorGatehouse?2.43f:(ribHeight-.07f);
                    const float glyphZ=outdoorGatehouse?-.184f:(hasCornice?-.152f:-.068f);
                    masonry::specialRoomDoorwayGlyph(sourceOnly,glyph,glyphY,glyphZ,gate.halfWidth,outdoorGatehouse);
                }
            }
            auto moulding=frame.take();
            auto sourceBack=sourceOnly.take();
            auto appendToMain=[&](const iron::WorldMesh& part){
                if(part.empty())return;
                if(art.outdoorSkyStart>0 && art.outdoorSkyStart<=art.mesh.size()){
                    art.mesh.insert(art.mesh.begin()+ptrdiff_t(art.outdoorSkyStart),part.begin(),part.end());
                    art.outdoorSkyStart+=part.size();
                }else{
                    art.mesh.insert(art.mesh.end(),part.begin(),part.end());
                }
            };
            appendToMain(moulding.mesh);
            appendToMain(sourceBack.mesh);
            auto beyondMoulding=beyondOnly.take();
            const bool solidReturn=aperture.solidReturn;
            const std::vector<masonry::FloorGateBand> receivingBand{{cell.index,solidReturn?landing->center:aperture.receiverCenter,solidReturn?landing->halfWidth:aperture.halfWidth}};
            auto next=buildDungeonArt(room,openedChests.contains(room.index),openedSecondChests.contains(room.index),true,cell.index,brokenIn(room.index),receivingBand,skipClassicChest,skipClassicChest,seed);
            inscribe(next,room.level);
            furnish(next,room.index);
            // Mirror special-room doorway glyphs on Room B's own outgoing gates
            // so approaching doorways in the streamed vista match with zero pop.
            auto emitVistaGlyph=[&](const dungeon::Gate& og,Vec3 ogOut,bool isOgExit){
                if(&og==landing)return;
                const auto ogGlyph=layout.doorwayGlyph(room.index,og.destination,isOgExit);
                if(ogGlyph==dungeon::SpecialRoomGlyph::None)return;
                const bool ogOutdoorGh=room.outdoors && (og.destination<0 || !dungeon::DungeonLayout::isOutdoors(og.destination));
                masonry::Workshop gw(og.center,ogOut);
                masonry::specialRoomDoorwayGlyph(gw,ogGlyph,ogOutdoorGh?2.43f:2.13f,
                                                 ogOutdoorGh?-.184f:-.068f,og.halfWidth,ogOutdoorGh);
                const auto gm=gw.take().mesh;
                next.mesh.insert(next.mesh.end(),gm.begin(),gm.end());
            };
            emitVistaGlyph(room.entry,room.entry.forward*-1.f,false);
            if(!dungeon::DungeonLayout::blindEnd(room.index))emitVistaGlyph(room.exit,room.exit.forward,true);
            if(room.branch)emitVistaGlyph(*room.branch,room.branch->forward,false);
            if(room.crossroad)emitVistaGlyph(*room.crossroad,room.crossroad->forward,false);
            const auto architecture=next.mesh.size();
            traversal_art::drawObstacle(next.mesh,room.obstacle);
            if(room.hazard)traversal_art::drawHazard(next.mesh,*room.hazard,dungeon::HazardState{});
            if(room.needles)traversal_art::drawNeedles(next.mesh,*room.needles);
            if(room.platform){
                auto deck=*room.platform;
                if(landing==&room.exit)deck.center=deck.end;
                traversal_art::drawPlatform(next.mesh,deck);
            }
            const float glass=roomExposure(seed,dungeon::DungeonLayout::exposureId(room.index)).glass;
            auto vectorToGate=[&](Vec3 d){
                const float x=iron::dot(d,right),z=iron::dot(d,inward);
                return outward*z+across*x+Vec3{0,d.y,0};
            };
            auto pointToGate=[&](Vec3 p){
                return gate.center+vectorToGate(p-landing->center);
            };
            if(room.carrier){
                auto lift=*room.carrier;
                if(landing==&room.exit)lift.deckY=lift.highY;
                traversal_art::drawCarrier(next.mesh,lift);
            }
            const size_t first=art.beyond.size();
            // The reveal straddles the ownership plane. Draw the same source-
            // space masonry in both passes so each pass keeps its own fragments,
            // plus any receiver-only wall returns clipped strictly to the portal.
            art.beyond.insert(art.beyond.end(),moulding.mesh.begin(),moulding.mesh.end());
            art.beyond.insert(art.beyond.end(),beyondMoulding.mesh.begin(),beyondMoulding.mesh.end());
            // Size the streamed enclosure from real traversable surfaces in
            // its depth range, rather than cutting an aisle with a fixed wall.
            constexpr float vistaMaxDepth=16.f;
            float radius=std::max(6.2f,gate.halfWidth+.5f);
            auto includeFloor=[&](const dungeon::DungeonRoom& source,bool mapped){
                auto include=[&](const std::array<Vec3,4>& corners){
                    float lo=1e8f,hi=-1e8f,lateral=0;
                    for(auto p:corners){if(mapped)p=pointToGate(p);const auto d=p-gate.center;
                        const float z=iron::dot(d,outward);lo=std::min(lo,z);hi=std::max(hi,z);
                        lateral=std::max(lateral,std::abs(iron::dot(d,across)));}
                    if(hi>=0 && lo<=vistaMaxDepth)radius=std::max(radius,lateral+.25f);
                };
                for(const auto& f:source.floors)include({Vec3{f.minX,0,f.minZ},Vec3{f.maxX,0,f.minZ},Vec3{f.maxX,0,f.maxZ},Vec3{f.minX,0,f.maxZ}});
                for(const auto& f:source.sectors)include(f.corners);
            };
            includeFloor(cell,false);includeFloor(room,true);
            for(size_t i=0;i+2<architecture;i+=3){
                float lo=1e8f,hi=-1e8f,lateral=0;
                for(int k=0;k<3;++k){const auto d=pointToGate(next.mesh[i+k].position)-gate.center;
                    const float z=iron::dot(d,outward);lo=std::min(lo,z);hi=std::max(hi,z);
                    lateral=std::max(lateral,std::abs(iron::dot(d,across)));}
                if(hi>=0 && lo<=vistaMaxDepth)radius=std::max(radius,lateral+.25f);
            }
            for(size_t i=0;i<next.mesh.size();i+=3){
                // Stream the full visible chamber depth so far walls never pop
                // when crossing a threshold. Preserve straddling floor/wall triangles.
                std::array<iron::WorldVertex,3> face;
                float near=1e8f,far=-1e8f,left=1e8f,rightmost=-1e8f;
                for(int j=0;j<3;++j){
                    auto& v=face[j]=next.mesh[i+j];
                    const auto delta=v.position-landing->center;
                    const auto z=iron::dot(delta,inward),x=iron::dot(delta,right);
                    near=std::min(near,z);far=std::max(far,z);
                    left=std::min(left,x);rightmost=std::max(rightmost,x);
                    v.position=pointToGate(v.position);
                    if(v.textured==3)v.color=v.color*glass;
                    if(i>=architecture){
                        const int swatch=int(4*v.u)+4*int(4*v.v);
                        const int tile=swatch==8?masonry::Oak:swatch==3?masonry::Gilt:
                            swatch==6?masonry::Ashlar:masonry::Iron;
                        v.u=(128*(tile%4)+std::fmod(v.u*512.f,128.f))/512.f;
                        v.v=(128*(tile/4)+std::fmod(v.v*512.f,128.f))/512.f;
                    }
                }
                if(far<=.0025f || near>vistaMaxDepth || left>radius || rightmost< -radius)continue;
                // Clip straddling triangles cleanly to the vista gate plane (z >= 0.0025)
                // just before the shader's 0.003 handoff so floor and walls join seamlessly
                // without any millimeter crack or protrusion into the current room.
                if(near<.0025f){
                    constexpr float zClip=.0025f;
                    std::array<iron::WorldVertex,4> poly{};
                    int polyN=0;
                    for(int j=0;j<3;++j){
                        const auto& a=face[j];
                        const auto& b=face[(j+1)%3];
                        const float za=iron::dot(a.position-gate.center,outward)-zClip;
                        const float zb=iron::dot(b.position-gate.center,outward)-zClip;
                        if(za>=0.f)poly[polyN++]=a;
                        if((za>=0.f)!=(zb>=0.f)){
                            const float t=za/(za-zb);
                            auto v=a;
                            v.position=a.position+(b.position-a.position)*t;
                            v.color=a.color+(b.color-a.color)*t;
                            v.u=a.u+(b.u-a.u)*t;
                            v.v=a.v+(b.v-a.v)*t;
                            poly[polyN++]=v;
                        }
                    }
                    for(int k=1;k+1<polyN;++k)
                        art.beyond.insert(art.beyond.end(),{poly[0],poly[k],poly[k+1]});
                }else{
                    art.beyond.insert(art.beyond.end(),face.begin(),face.end());
                }
            }
            if(art.beyond.size()==first)return;
            // Extend every 2nd-hop doorway visible inside Room B with a real
            // continuing stone corridor alcove (floor + dado + walls + vaulted
            // ceiling) matching Room C's district palette so distant doorways
            // read as continuous dungeon architecture rather than pitch-black holes.
            {
                constexpr std::array<masonry::Paint,8> wallPaints{
                    masonry::soot,{masonry::Tilework,{.46f,.55f,.49f}},masonry::soot,masonry::green,
                    masonry::stone,masonry::oak,masonry::stone,{masonry::Marble,{.36f,.28f,.36f}}};
                constexpr std::array<masonry::Paint,8> trimPaints{
                    masonry::stone,masonry::oak,masonry::ironwork,masonry::green,
                    masonry::pale,masonry::brass,masonry::slate,masonry::gilding};
                auto extendFarGate=[&](const dungeon::Gate& og,Vec3 ogOutRoom){
                    if(og.destination<0 || og.destination==cell.index)return;
                    const Vec3 ogCenterA=pointToGate(og.center);
                    const Vec3 ogOutA=iron::unit(vectorToGate(ogOutRoom));
                    const float zDepth=iron::dot(ogCenterA-gate.center,outward);
                    if(zDepth<.05f || zDepth>vistaMaxDepth-.2f)return;
                    const int cLevel=dungeon::DungeonLayout::district(og.destination);
                    const bool cOutdoors=dungeon::DungeonLayout::isOutdoors(og.destination);
                    const float hw=og.halfWidth;
                    const float runLen=2.45f;
                    const float ceilY=2.32f;
                    const float vaultY=ceilY+std::clamp(hw*.84f,.24f,.65f);
                    const float topWallY=std::max(vaultY,(roomRoofH+landing->center.y-og.center.y)+.60f);
                    masonry::Workshop hop(ogCenterA,ogOutA);
                    const auto cFloor=masonry::deck[cLevel];
                    const auto cWall=wallPaints[cLevel];
                    const auto cTrim=trimPaints[cLevel];
                    const auto cCeil=cLevel==2?masonry::ironwork:cLevel==5?masonry::oak:masonry::slate;
                    // Floor slab starting cleanly at z = 0.008 beyond the far gate.
                    hop.tiledQuad({-hw,0,.008f},{hw,0,.008f},{hw,0,runLen},{-hw,0,runLen},cFloor,.8f);
                    if(cOutdoors){
                        // Low parapet + matching 4cm stone coping + weather-matched sky enclosure.
                        const auto hopWeather=outdoorWeatherFor(cLevel,seed);
                        const masonry::Paint sky=hopWeather==OutdoorWeather::MistyDay
                            ? masonry::Paint{masonry::Slate,{.68f,.73f,.78f},true}
                            : hopWeather==OutdoorWeather::RainyStorm
                            ? masonry::Paint{masonry::Slate,{.24f,.28f,.34f},true}
                            : masonry::Paint{masonry::Slate,{.16f,.20f,.30f},true};
                        const float skyTop=std::max(8.5f,topWallY+2.5f);
                        const float skyW=hw+.8f;
                        auto skyQuad=[&](Vec3 p0,Vec3 p1,Vec3 p2,Vec3 p3){
                            for(auto p:{p0,p1,p2,p0,p2,p3})hop.vertex(p,sky,.5f,.5f);
                        };
                        for(float s:{-1.f,1.f}){
                            const float x=s*hw;
                            hop.tiledQuad({x,0,.008f},{x,0,runLen},{x,1.0f,runLen},{x,1.0f,.008f},cFloor,.8f);
                            hop.block({x,1.020f,.5f*(.008f+runLen)},{.022f,.020f,.5f*(runLen-.008f)},cTrim,.8f);
                            skyQuad({s*skyW,1.0f,.008f},{s*skyW,1.0f,runLen},{s*skyW,skyTop,runLen},{s*skyW,skyTop,.008f});
                        }
                        skyQuad({-skyW,1.0f,runLen},{skyW,1.0f,runLen},{skyW,skyTop,runLen},{-skyW,skyTop,runLen});
                        skyQuad({-skyW,skyTop,.008f},{skyW,skyTop,.008f},{skyW,skyTop,runLen},{-skyW,skyTop,runLen});
                    }else{
                        for(float s:{-1.f,1.f}){
                            const float x=s*hw;
                            const float z0=s>0?.008f:runLen,z1=s>0?runLen:.008f;
                            hop.tiledQuad({x,0,z0},{x,0,z1},{x,.74f,z1},{x,.74f,z0},cFloor,.8f);
                            hop.tiledQuad({x,.74f,z0},{x,.74f,z1},{x,.78f,z1},{x,.78f,z0},cTrim,.8f);
                            hop.tiledQuad({x,.78f,z0},{x,.78f,z1},{x,ceilY,z1},{x,ceilY,z0},cWall,1.f);
                        }
                        // Close any overhead gap between this 2nd-hop doorway's
                        // ceiling and a taller hosting chamber's vault (e.g. stairs).
                        if(topWallY>ceilY+.02f){
                            hop.tiledQuad({-hw-.05f,ceilY,.012f},{hw+.05f,ceilY,.012f},
                                          {hw+.05f,topWallY,.012f},{-hw-.05f,topWallY,.012f},wallPaints[room.level],1.f);
                        }
                        // Vaulted ceiling continuation.
                        hop.tiledQuad({-hw,ceilY,.008f},{0,vaultY,.008f},{0,vaultY,runLen},{-hw,ceilY,runLen},cCeil,1.f);
                        hop.tiledQuad({0,vaultY,.008f},{hw,ceilY,.008f},{hw,ceilY,runLen},{0,vaultY,runLen},cCeil,1.f);
                        // Recessed architectural shadow wall closing the 2nd-hop tunnel.
                        auto backWall=cWall;backWall.color=backWall.color*.62f;
                        auto backDado=cFloor;backDado.color=backDado.color*.62f;
                        hop.tiledQuad({-hw,0,runLen},{hw,0,runLen},{hw,.76f,runLen},{-hw,.76f,runLen},backDado,.8f);
                        hop.tiledQuad({-hw,.76f,runLen},{hw,.76f,runLen},{hw,vaultY,runLen},{-hw,vaultY,runLen},backWall,1.f);
                    }
                    auto hopMesh=hop.take().mesh;
                    // Clip any 2nd-hop vertex strictly to the primary vista plane (z >= 0.004)
                    // so a side-angled 2nd-hop corridor never pokes back into Room A.
                    for(size_t hi=0;hi+2<hopMesh.size();hi+=3){
                        float minZ=1e8f,maxZ=-1e8f;
                        for(int k=0;k<3;++k){
                            const float z=iron::dot(hopMesh[hi+k].position-gate.center,outward);
                            minZ=std::min(minZ,z);maxZ=std::max(maxZ,z);
                        }
                        if(maxZ<=.004f)continue;
                        if(minZ<.004f){
                            constexpr float zClip=.004f;
                            std::array<iron::WorldVertex,4> poly{};int polyN=0;
                            for(int k=0;k<3;++k){
                                const auto& a=hopMesh[hi+k];const auto& b=hopMesh[hi+(k+1)%3];
                                const float za=iron::dot(a.position-gate.center,outward)-zClip;
                                const float zb=iron::dot(b.position-gate.center,outward)-zClip;
                                if(za>=0.f)poly[polyN++]=a;
                                if((za>=0.f)!=(zb>=0.f)){
                                    const float t=za/(za-zb);
                                    auto v=a;v.position=a.position+(b.position-a.position)*t;
                                    v.color=a.color+(b.color-a.color)*t;v.u=a.u+(b.u-a.u)*t;v.v=a.v+(b.v-a.v)*t;
                                    poly[polyN++]=v;
                                }
                            }
                            for(int k=1;k+1<polyN;++k)
                                art.beyond.insert(art.beyond.end(),{poly[0],poly[k],poly[k+1]});
                        }else{
                            art.beyond.insert(art.beyond.end(),hopMesh.begin()+hi,hopMesh.begin()+hi+3);
                        }
                    }
                };
                extendFarGate(room.entry,room.entry.forward*-1.f);
                if(!dungeon::DungeonLayout::blindEnd(room.index))extendFarGate(room.exit,room.exit.forward);
                if(room.branch)extendFarGate(*room.branch,room.branch->forward);
                if(room.crossroad)extendFarGate(*room.crossroad,room.crossroad->forward);
            }
            // Close the clipped preview volume with darkened district-matched
            // masonry so distant openings recede into architectural shadow.
            masonry::Workshop recess(gate.center,outward);
            constexpr std::array<masonry::Paint,8> recessPaints{
                masonry::soot,{masonry::Tilework,{.46f,.55f,.49f}},masonry::soot,masonry::green,
                masonry::stone,masonry::oak,masonry::stone,{masonry::Marble,{.36f,.28f,.36f}}};
            auto far=recessPaints[room.level];
            far.color=far.color*.42f;
            const float end=vistaMaxDepth+.15f;
            recess.tiledQuad({-radius,-radius,end},{radius,-radius,end},{radius,radius,end},{-radius,radius,end},far,1.4f);
            for(float side:{-radius,radius}){
                recess.tiledQuad({side,-radius,0},{side,-radius,end},{side,radius,end},{side,radius,0},far,1.4f);
                recess.tiledQuad({-radius,side,0},{-radius,side,end},{radius,side,end},{radius,side,0},far,1.4f);
            }
            if(room.outdoors && !cell.outdoors){
                // Looking from indoors out into an outdoor courtyard: include Room B's
                // distant skyline behind its parapets. On outdoor->outdoor joins, Room A's
                // unbroken 360-degree roofscape renders behind Room B's parapets via depth
                // test so there is zero brightness jump or rectangular sky cutout seam.
                for(auto& vertex:next.beyond)vertex.position=pointToGate(vertex.position);
                art.beyond.insert(art.beyond.end(),next.beyond.begin(),next.beyond.end());
            }
            const auto backing=recess.take();
            if(!room.outdoors)art.beyond.insert(art.beyond.end(),backing.mesh.begin(),backing.mesh.end());
            for(auto& fixture:next.fixtures){
                fixture.position=pointToGate(fixture.position);
                fixture.inward=vectorToGate(fixture.inward);
            }
            auto recordVistaChest=[&](const std::optional<ChestMount>& src,bool second){
                if(!src)return;
                ChestMount mapped=*src;
                mapped.latch=pointToGate(src->latch);
                mapped.sill=pointToGate(src->sill);
                mapped.inward=iron::unit(vectorToGate(src->inward),outward);
                mapped.along=iron::unit(vectorToGate(src->along),across);
                const float depth=iron::dot(mapped.latch-gate.center,outward);
                const float lateral=std::abs(iron::dot(mapped.latch-gate.center,across));
                if(depth<=.004f || depth>vistaMaxDepth || lateral>radius)return;
                const bool opened=(second?openedSecondChests:openedChests).contains(room.index);
                vistaChests.push_back({mapped,room.index,room.level,second,opened});
            };
            recordVistaChest(next.chest,false);
            recordVistaChest(next.secondChest,true);
            // Stream Room B's airborne electrical charge (clipped strictly beyond the portal plane).
            const size_t electricFirst=art.beyondElectric.size();
            for(size_t ei=0;ei+2<next.electricAir.size();ei+=3){
                std::array<iron::WorldVertex,3> tri;
                float minZ=1e8f,maxZ=-1e8f;
                for(int k=0;k<3;++k){
                    tri[k]=next.electricAir[ei+k];
                    tri[k].position=pointToGate(tri[k].position);
                    const float z=iron::dot(tri[k].position-gate.center,outward);
                    minZ=std::min(minZ,z);maxZ=std::max(maxZ,z);
                }
                if(minZ>.004f && maxZ<vistaMaxDepth)
                    art.beyondElectric.insert(art.beyondElectric.end(),tri.begin(),tri.end());
            }
            const size_t electricCount=art.beyondElectric.size()-electricFirst;
            // Stream Room B's volumetric lightbeams (clipped strictly beyond the portal plane).
            const size_t volumetricFirst=art.beyondVolumetric.size();
            for(size_t vi=0;vi+2<next.volumetric.size();vi+=3){
                std::array<iron::WorldVertex,3> tri;
                float minZ=1e8f,maxZ=-1e8f;
                for(int k=0;k<3;++k){
                    tri[k]=next.volumetric[vi+k];
                    tri[k].position=pointToGate(tri[k].position);
                    const float z=iron::dot(tri[k].position-gate.center,outward);
                    minZ=std::min(minZ,z);maxZ=std::max(maxZ,z);
                }
                if(minZ>.004f && maxZ<vistaMaxDepth)
                    art.beyondVolumetric.insert(art.beyondVolumetric.end(),tri.begin(),tri.end());
            }
            const size_t volumetricCount=art.beyondVolumetric.size()-volumetricFirst;
            const bool hall=(&gate==&cell.entry && cell.hallEntry) || (&gate==&cell.exit && cell.hallExit);
            // Keep the portal scissor strictly below Room B's ceiling springline
            // (and strictly inside the gothic gatehouse arch on outdoor->indoor portals).
            const float rawHeight=(cell.outdoors && !room.outdoors)?2.28f:
                                  hall?std::min(2.30f,ribHeight+.06f):std::min(2.46f,ribHeight+.06f);
            const float height=room.outdoors?rawHeight:std::min(rawHeight,std::max(2.18f,roomSpringH-.01f));
            art.vistas.push_back({viewCenter,outward,viewHalf,height,gate.destination,first,
                                  art.beyond.size()-first,seed,std::move(next.fixtures),room.outdoors,
                                  electricFirst,electricCount,volumetricFirst,volumetricCount});
        };
        vista(cell.entry,cell.entry.forward*-1.f);
        vista(cell.exit,cell.exit.forward);
        if(cell.branch)vista(*cell.branch,cell.branch->forward);
        if(cell.crossroad)vista(*cell.crossroad,cell.crossroad->forward);
        const float glass=roomExposure(seed,lightRoom()).glass;
        const size_t glassLimit=(art.outdoorSkyStart>0 && art.outdoorSkyStart<=art.mesh.size())
            ? art.outdoorSkyStart : art.mesh.size();
        for(size_t i=0;i<glassLimit;++i)if(art.mesh[i].textured==3)art.mesh[i].color=art.mesh[i].color*glass;
        // Final descent doorway at the end of floor 8 (destination < 0, no vista).
        if(cell.exit.destination<0){
            const auto exitGlyph=layout.doorwayGlyph(cell.index,cell.exit.destination,true);
            if(exitGlyph!=dungeon::SpecialRoomGlyph::None){
                masonry::Workshop gw(cell.exit.center,cell.exit.forward);
                masonry::specialRoomDoorwayGlyph(gw,exitGlyph,2.13f,-.068f,cell.exit.halfWidth,false);
                const auto gm=gw.take().mesh;
                if(art.outdoorSkyStart>0 && art.outdoorSkyStart<=art.mesh.size()){
                    art.mesh.insert(art.mesh.begin()+ptrdiff_t(art.outdoorSkyStart),gm.begin(),gm.end());
                    art.outdoorSkyStart+=gm.size();
                }else{
                    art.mesh.insert(art.mesh.end(),gm.begin(),gm.end());
                }
            }
        }
    }
    bool breachHintShown=false;
    bool refresh(const ControlsArt& library) {
        for(int f=0;f<dungeon::DungeonLayout::bossArenaCount;++f){
            if(cleared.contains(dungeon::DungeonLayout::bossArenaRoom(f)) && layout.bossGateSealed(f))
                layout.unlockBossGate(f);
        }
        if(generation==layout.revision() && builtRoom==layout.index()) return false;
        const auto& cell=layout.room();
        explored.insert(cell.index);
        if(artBuiltRoom!=cell.index || artBuiltRevision!=layout.revision())refreshArt();
        if(builtRoom==layout.index()){
            denizen=cell.closest(denizen);
            generation=layout.revision();
            return true;
        }
        mimic.active=-1;
        breachHintShown=false;
        partner.reset();flankRoute.clear();flankReplan=0;yieldAttackTurn=false;answeredCounter=false;partnerAttackSerial=0;
        secondActive=hasPair() && cleared.contains(cell.index);
        const auto& path=cell.path;
        auto endpoint=path.back();
        const Vec3 prevNode=path.size()>=2?path[path.size()-2]:path.front();
        denizen=cell.closest(prevNode*.35f+endpoint*.65f);
        denizen.y=cell.height(denizen.x,denizen.z);
        refreshBody(library);
        auto toward=path.front()-denizen;
        enemyYaw=std::atan2(toward.x,toward.z);
        glass={};awareness={};reaction={};gait=0;phase=0;
        attack.interrupt();spray.clear();
        if(auto it=wounds.find(residentKey());it!=wounds.end()){
            denizen=cell.closest({it->second.x,0,it->second.z});enemyYaw=it->second.yaw;
        }
        inhabited=!cell.safeRoom && !cell.bossArena && (isDouble() || dungeon::DungeonLayout::residentRoom(layout.index()));awaitingSpawn=inhabited;
        builtRoom=layout.index();generation=layout.revision();
        return true;
    }
    // Connect the generated centerlines at visible waypoints. Both the graph
    // edges and the actual footstep use the same walked floor union as the player.
    void planRoute(Vec3 origin,Vec3 goal,std::vector<Vec3>& route) const{
        const auto& room=layout.room();
        if(room.lineOfSight(origin,goal)){route.push_back(goal);return;}
        std::vector<Vec3> nodes{origin,goal};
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
        for(size_t i=1;i!=0;i=previous[i])route.push_back(nodes[i]);
    }
    Vec3 patrolStep(float dt){
        if(attack.seconds>=0 || dt<=0)return denizen;
        patrolRest=std::max(0.f,patrolRest-dt);
        if(patrolRest>0)return denizen;
        if(patrolRoute.empty()){
            planRoute(denizen,patrolReturning?patrolPost:patrolEntry,patrolRoute);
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
        // A low crawler can see the player's lower body at close range.
        // Sample the nearest point on the tracked torso, between hip and chest.
        const float torsoY=std::clamp(eye.y,head.y-.82f,head.y-.24f);
        reaction=awareness.step(dt,isDouble()?6:speciesAt(residentKey()),light,eye,{head.x,torsoY,head.z},visible);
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
            }else if(!engaged || gap>approachRange){
                // The incoming attacker closes across a large hall, then slows
                // to its own footwork before the wind-up enters reach.
                float speed=reaction.speed;
                if(partner && partnerAttackSerial && engaged && gap>1.7f)
                    speed=std::max(speed,std::min(1.75f,.52f+(gap-1.7f)*.70f));
                next=denizen+reaction.heading*(dt*speed);
            }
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
inline std::optional<LampKind> lampFor(const std::string& key,bool incensed=false) {
    if(key=="pilgrim_lantern")return incensed?LampKind::Tallow:LampKind::WatchBeam;
    if(key=="mercy_phial")return LampKind::BlueSalt;
    return {};
}
} // namespace vesper::vr
