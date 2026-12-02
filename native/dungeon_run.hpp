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
    std::set<int> cleared,openedChests,openedSecondChests,explored;
    std::map<int,ResidentWound> wounds;
    std::set<int> awakenedMirrors;
    std::map<int,unsigned> servedMeals; // bit 0 bread, bit 1 water
    std::map<int,unsigned> brokenGlass;
    unsigned brokenIn(int room)const{
        const auto entry=brokenGlass.find(room);
        return entry==brokenGlass.end()?0u:entry->second;
    }
    GlassAmbush glass;
    MimicState mimic;
    // Two sentries share the dispensary, each with independent guard, wounds
    // and spoils. Only one telegraphs a strike at once.
    static constexpr int secondResidentBase=dungeon::DungeonLayout::roomIdLimit;
    static bool pairedRoom(int id){
        using Layout=dungeon::DungeonLayout;
        if(id<0 || Layout::parallel(id) || Layout::junction(id) || !Layout::residentRoom(id))return false;
        if(id>=Layout::landmarkCount)return Layout::ordinal(id)%15==7;
        return Layout::slot(id)==11 || Layout::slot(id)==14;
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
    bool rhythmGroups=false;
    bool hasPair()const{return !rhythmGroups && mimic.active<0 && pairedRoom(layout.index()) && !legacySolo.contains(layout.index());}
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
        if(!art.mirror || inhabited || !falseGlassRoll(seed,cell.index) ||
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
        :seed(routeSeed),bounds{width,depth},layout(seed,bounds,expanded),motion(root) { if(savedWings)layout.restoreWings(*savedWings);layout.enter(chamber); }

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
            floorBands.push_back({gate.destination,result.solidReturn?gate.center:result.sourceCenter,
                                  result.solidReturn?gate.halfWidth:result.halfWidth});
        };
        prepare(cell.entry,cell.entry.forward*-1.f);
        prepare(cell.exit,cell.exit.forward);
        if(cell.branch)prepare(*cell.branch,cell.branch->forward);
        if(cell.crossroad)prepare(*cell.crossroad,cell.crossroad->forward);
        art=buildDungeonArt(cell,openedChests.contains(cell.index),openedSecondChests.contains(cell.index),false,-1,brokenIn(cell.index),floorBands,
            rhythmGroups || mimic.active==MimicState::key(cell.index,false),rhythmGroups || mimic.active==MimicState::key(cell.index,true));
        auto inscribe=[&](DungeonArt& shell,int level){
            if(!shell.inscription)return;
            const auto& m=*shell.inscription;
            const Pose face{m.center,iron::angles(std::atan2(m.inward.x,m.inward.z))};
            inscription::draw(shell.mesh,face,m.halfWidth,seed,level);
        };
        auto furnish=[&](DungeonArt& shell,int chamber){
            const auto used=servedMeals.find(chamber);
            service::furnish(shell,used==servedMeals.end()?0:used->second);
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
            const float viewHalf=aperture.halfWidth;
            const Vec3 viewCenter=aperture.sourceCenter;
            float ribHeight=2.20f;
            for(int i=0;i<=40;++i){const float u=-edges[0]+(edges[0]+edges[1])*i/40;
                for(float z:{-.15f,0.f,.15f}){
                    const auto p=gate.center+across*u+outward*z,q=landing->center+right*u+inward*z;
                    if(cell.walkable(p))ribHeight=std::max(ribHeight,cell.height(p.x,p.z)-gate.center.y+2.12f);
                    if(room.walkable(q))ribHeight=std::max(ribHeight,room.height(q.x,q.z)-landing->center.y+2.12f);
                }
            }
            masonry::Workshop frame(gate.center,outward);
            const auto iron=masonry::Paint{masonry::Iron,{.45f,.47f,.49f}};
            // Workshop's local right is opposite the renderer's across axis.
            bool hasFallbackJamb=false;
            if(!aperture.solidReturn){
                // The two edges can have different clearance. A blocked side
                // must not suppress a safe jamb on the other side.
                for(int side=0;side<2;++side){
                    const float x=side?-edges[1]:edges[0];
                    const auto p=frame.world({x,0,0});
                    const auto delta=p-gate.center;
                    const auto q=landing->center+right*iron::dot(delta,across);
                    if(aperturePathClearance(cell,p)>=.48f && aperturePathClearance(room,q)>=.48f){
                        frame.rod({x,0,0},{x,ribHeight,0},.035f,iron);
                        hasFallbackJamb=true;
                    }
                }
            }
            frame.rod({edges[0],ribHeight,0},{-edges[1],ribHeight,0},.07f,iron);
            frame.rod({edges[0],ribHeight+.12f,0},{-edges[1],ribHeight+.12f,0},.035f,iron);
            // Short braces give the threshold depth from either approach. Place
            // them above the shared headroom, including on split-level landings.
            const auto binding=((cell.branch && &gate==&*cell.branch) || (cell.crossroad && &gate==&*cell.crossroad))
                ?masonry::green:masonry::brass;
            const float brace=std::min(.28f,viewHalf*.48f);
            for(float flank:{-1.f,1.f}){
                const float jamb=flank<0?-edges[1]:edges[0];
                const Vec3 joint{jamb,ribHeight+.036f,0};
                for(float direction:{-1.f,1.f}){
                    const Vec3 tip=joint+Vec3{-flank*brace,.17f,direction*.15f};
                    frame.rod(joint,tip,.031f,binding);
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
            if(aperture.solidReturn || !hasFallbackJamb){
                const int trimLevel=std::min(cell.level,room.level);
                const auto fascia=trimLevel==5?masonry::oak:trimLevel==2?masonry::soot:masonry::stone;
                // The underside remains above the 2.12m sampled headroom.
                // Asymmetric apertures need their own center and half-width.
                frame.block({(edges[0]-edges[1])*.5f,ribHeight+.14f,0},
                            {(edges[0]+edges[1])*.5f,.085f,.16f},fascia,1.f);
            }
            {
                for(float flank:{-1.f,1.f}){
                    if(!aperture.solidReturn)continue;
                    const float edge=flank<0?-edges[1]:edges[0];
                    const float inside=edge;
                    const float outside=edge+flank*.43f;
                    const int side=flank<0?1:0;
                    const float nearZ=-aperture.sourceDepth[side],farZ=aperture.receiverDepth[side];
                    if(safeDivider(inside,outside,nearZ,farZ)){
                        const float center=(inside+outside)*.5f;
                        const float half=std::abs(outside-inside)*.5f;
                        const float zCenter=(nearZ+farZ)*.5f,zHalf=(farZ-nearZ)*.5f;
                        // Both directions select the same district-pair finish.
                        const int trimLevel=std::min(cell.level,room.level);
                        const auto base=trimLevel==5?masonry::oak:trimLevel==2?masonry::soot:masonry::stone;
                        const float bottom=.15f,top=ribHeight-.14f;
                        const int courses=std::max(1,int(std::ceil((top-bottom)/.30f)));
                        const float course=(top-bottom)/courses;
                        const auto returnFinish=trimLevel==5?masonry::oak:masonry::brass;
                        auto mortar=base;mortar.color=mortar.color*.68f;
                        frame.block({center,(bottom+top)*.5f,zCenter},{half-.012f,(top-bottom)*.5f,std::max(.001f,zHalf-.012f)},mortar,1.f);
                        for(int i=0;i<courses;++i){
                            auto paint=base;
                            paint.color=paint.color*(i%2?.92f:1.10f);
                            const float inset=i%2?.008f:0.f;
                            frame.block({center,bottom+(i+.5f)*course,zCenter},
                                        {half-inset,course*.486f,std::max(.001f,zHalf-inset)},paint,1.f);
                        }
                        frame.block({center,.075f,zCenter},{half,.075f,zHalf},base,1.f);
                        frame.block({center,ribHeight-.07f,zCenter},{half,.07f,zHalf},returnFinish,1.f);
                        frame.block({center,ribHeight+.055f,zCenter},{half+.035f,.055f,zHalf+.035f},returnFinish,1.f);
                    }
                }
            }
            auto moulding=frame.take();art.mesh.insert(art.mesh.end(),moulding.mesh.begin(),moulding.mesh.end());
            const bool solidReturn=aperture.solidReturn;
            const std::vector<masonry::FloorGateBand> receivingBand{{cell.index,solidReturn?landing->center:aperture.receiverCenter,solidReturn?landing->halfWidth:aperture.halfWidth}};
            auto next=buildDungeonArt(room,openedChests.contains(room.index),openedSecondChests.contains(room.index),true,cell.index,brokenIn(room.index),receivingBand,rhythmGroups,rhythmGroups);
            inscribe(next,room.level);
            furnish(next,room.index);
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
            // space masonry in both passes so each pass keeps its own fragments.
            art.beyond.insert(art.beyond.end(),moulding.mesh.begin(),moulding.mesh.end());
            // Size the streamed enclosure from real traversable surfaces in
            // its depth range, rather than cutting an aisle with a fixed wall.
            float radius=std::max(6.2f,gate.halfWidth+.5f);
            auto includeFloor=[&](const dungeon::DungeonRoom& source,bool mapped){
                auto include=[&](const std::array<Vec3,4>& corners){
                    float lo=1e8f,hi=-1e8f,lateral=0;
                    for(auto p:corners){if(mapped)p=pointToGate(p);const auto d=p-gate.center;
                        const float z=iron::dot(d,outward);lo=std::min(lo,z);hi=std::max(hi,z);
                        lateral=std::max(lateral,std::abs(iron::dot(d,across)));}
                    if(hi>=0 && lo<=8.f)radius=std::max(radius,lateral+.25f);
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
                if(hi>=0 && lo<=8.f)radius=std::max(radius,lateral+.25f);
            }
            for(size_t i=0;i<next.mesh.size();i+=3){
                // Bound draw cost to the first bay. Preserve any large floor
                // triangle that actually crosses the preview volume.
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
                if(far<=.004f || near>8.f || left>radius || rightmost< -radius)continue;
                art.beyond.insert(art.beyond.end(),face.begin(),face.end());
            }
            if(art.beyond.size()==first)return;
            // Close the clipped preview volume. A steep look through an arch
            // can clear both the nearby vault and the last streamed floor bay.
            masonry::Workshop recess(gate.center,outward);
            const auto far=masonry::Paint{masonry::Ashlar,{.20f,.19f,.23f}};
            const float end=8.15f;
            recess.tiledQuad({-radius,-radius,end},{radius,-radius,end},{radius,radius,end},{-radius,radius,end},far,1.4f);
            for(float side:{-radius,radius}){
                recess.tiledQuad({side,-radius,0},{side,-radius,end},{side,radius,end},{side,radius,0},far,1.4f);
                recess.tiledQuad({-radius,side,0},{-radius,side,end},{radius,side,end},{radius,side,0},far,1.4f);
            }
            if(room.outdoors){
                // Keep the distant skyline in the receiving chart, behind the
                // actual parapets. A stone end cap here would mask the sky.
                for(auto& vertex:next.beyond)vertex.position=pointToGate(vertex.position);
                art.beyond.insert(art.beyond.end(),next.beyond.begin(),next.beyond.end());
            }
            const auto backing=recess.take();
            if(!room.outdoors)art.beyond.insert(art.beyond.end(),backing.mesh.begin(),backing.mesh.end());
            for(auto& fixture:next.fixtures){
                fixture.position=pointToGate(fixture.position);
                fixture.inward=vectorToGate(fixture.inward);
            }
            const bool hall=(&gate==&cell.entry && cell.hallEntry) || (&gate==&cell.exit && cell.hallExit);
            float maxFloor=gate.center.y;
            if(cell.carrier)maxFloor=std::max(maxFloor,cell.carrier->highY);
            for(const auto& floor:cell.floors){
                maxFloor=std::max({maxFloor,floor.height(floor.minX,floor.minZ),
                                  floor.height(floor.maxX,floor.maxZ)});
            }
            for(const auto& sector:cell.sectors)
                for(const auto p:sector.corners)maxFloor=std::max(maxFloor,p.y);
            const float height=hall?2.30f:2.46f+maxFloor-gate.center.y;
            art.vistas.push_back({viewCenter,outward,viewHalf,height,gate.destination,first,
                                  art.beyond.size()-first,seed,std::move(next.fixtures),room.outdoors});
        };
        vista(cell.entry,cell.entry.forward*-1.f);
        vista(cell.exit,cell.exit.forward);
        if(cell.branch)vista(*cell.branch,cell.branch->forward);
        if(cell.crossroad)vista(*cell.crossroad,cell.crossroad->forward);
        const float glass=roomExposure(seed,lightRoom()).glass;
        for(auto& v:art.mesh)if(v.textured==3)v.color=v.color*glass;
        const auto [station,total]=layout.floorStation(cell.index);
        auto sign=[&](const dungeon::Gate& gate,Vec3 outward,const std::string& label,float height=1.98f){
            // Centre the inscription on the room side of its own lintel.
            const float px=std::min(.0075f,gate.halfWidth*1.75f/(8.f*label.size()));
            const Pose frame{gate.center-outward*.095f+Vec3{0,height,0},
                iron::angles(std::atan2(-outward.x,-outward.z))};
            gothicLine(art.mesh,frame,label,4.5f*px,.007f,px);
        };
        const auto floor="F"+std::to_string(cell.level+1)+" ";
        const auto stationOf=[&](int id){return std::to_string(layout.floorStation(id).first);};
        const auto sideLoop=[](int id){
            return id>=0 && id<dungeon::DungeonLayout::landmarkCount && dungeon::DungeonLayout::slot(id)>=10;
        };
        // A folded junction can hide its destination lintel around a real
        // bend. Repeat the actual route name at the visible entry, without
        // prescribing a physical turn or inventing another destination.
        int advanceNoticeCount=0;
        auto advanceNotice=[&](const dungeon::Gate& destination,const std::string& label){
            if(!dungeon::DungeonLayout::junction(cell.index))return;
            const Vec3 entry=cell.entry.center+cell.entry.forward*.12f;
            if(cell.lineOfSight(entry,destination.center))return;
            auto notice=cell.entry;
            notice.center=cell.entry.center+cell.entry.forward*.28f;
            sign(notice,cell.entry.forward,label+" AHEAD",1.98f-.13f*advanceNoticeCount++);
        };
        const int previous=cell.entry.destination;
        std::string back="ENTRANCE";
        if(previous>=0){
            if(dungeon::DungeonLayout::district(previous)!=cell.level)
                back="ASCEND F"+std::to_string(cell.level);
            else back=(sideLoop(cell.index) && !sideLoop(previous)?"REJOIN ":"BACK ")+stationOf(previous);
        }
        if(dungeon::DungeonLayout::gravityGate(cell.index,previous))sign(cell.entry,cell.entry.forward*-1.f,"GRAVITY GATE");
        else if(!cell.hallEntry)sign(cell.entry,cell.entry.forward*-1.f,back);
        const std::string ahead=station==total?(cell.level==7?"FINAL EXIT":"DESCEND F"+std::to_string(cell.level+2)):
            floor+"FORWARD "+std::to_string(station)+" OF "+std::to_string(total);
        if(dungeon::DungeonLayout::gravityGate(cell.index,cell.exit.destination))sign(cell.exit,cell.exit.forward,"GRAVITY GATE");
        else if(dungeon::DungeonLayout::junction(cell.index) && !dungeon::DungeonLayout::blindEnd(cell.index)){
            const int port=(cell.index-dungeon::DungeonLayout::junctionBase)%4;
            sign(cell.exit,cell.exit.forward,port==0?"GREAT HALL":port==1?"ONWARD GALLERY":port==2?"REJOIN HALL":"OUTER WALK");
        }else if(!cell.hallExit && !dungeon::DungeonLayout::blindEnd(cell.index))sign(cell.exit,cell.exit.forward,sideLoop(cell.index) && !sideLoop(cell.exit.destination)?
             "REJOIN "+stationOf(cell.exit.destination):ahead);
        if(cell.crossroad && cell.crossroad->destination!=dungeon::DungeonLayout::annex(cell.level,0)){
            const int dest=cell.crossroad->destination;
            const auto serviceRoom=dungeon::DungeonLayout::serviceFor(seed,dest);
            const std::string label=dungeon::DungeonLayout::junction(dest)?"OUTER WALK":serviceRoom!=dungeon::Service::Vacant?service::name(serviceRoom):dungeon::DungeonLayout::blindEnd(dest)?"SIDE VAULT":
                dungeon::DungeonLayout::isAnnex(dest)?"TRANSEPT":"CROSS TO "+stationOf(dest);
            sign(*cell.crossroad,cell.crossroad->forward,label);
            advanceNotice(*cell.crossroad,label);
        }
        if(cell.branch){
            const int dest=cell.branch->destination;
            // The middle bay of each optional loop houses its dispensary.
            // A crossover goes straight to the other dispensary. At a main
            // junction, show the transport or obstacle and the rejoining station.
            std::string label;
            if(dungeon::DungeonLayout::junction(dest))label="SIDE GALLERY";
            else if(dest==dungeon::DungeonLayout::reliquary(cell.level))label="RELIQUARY";
            else if(sideLoop(cell.index))label="DISPENSARY "+stationOf(dest);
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
            advanceNotice(*cell.branch,label);
        }
    }
    bool breachHintShown=false;
    bool refresh(const ControlsArt& library) {
        if(generation==layout.revision() && builtRoom==layout.index()) return false;
        const auto& cell=layout.room();
        explored.insert(cell.index);
        refreshArt();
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
        denizen=cell.closest(path[path.size()-2]*.35f+endpoint*.65f);
        denizen.y=cell.height(denizen.x,denizen.z);
        refreshBody(library);
        auto toward=path.front()-denizen;
        enemyYaw=std::atan2(toward.x,toward.z);
        glass={};awareness={};reaction={};gait=0;phase=0;
        attack.interrupt();spray.clear();
        if(auto it=wounds.find(residentKey());it!=wounds.end()){
            denizen=cell.closest({it->second.x,0,it->second.z});enemyYaw=it->second.yaw;
        }
        inhabited=isDouble() || dungeon::DungeonLayout::residentRoom(layout.index());awaitingSpawn=inhabited;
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
