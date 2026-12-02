#include "dungeon_hazard_art.hpp"
#include "mimic_art.hpp"
#include "weapon_motion.hpp"
#include "rune_casting.hpp"
#include <sstream>
#include "controls_scene.hpp"
#include "spell_aim.hpp"
#include <random>
#include "room_feature_art.hpp"
#include "pack_parchment.hpp"
#include "chained_spellbook.hpp"
#include "controls_art.hpp"
#include "relic_weapons.hpp"
#include "psx_mirror.hpp"
#include "nocte_chain.hpp"
#include "psx_assets.hpp"
#include "melee_cue.hpp"
#include "combat_cadence.hpp"
#include "polearm_spin.hpp"
#include "pistol_chambers.hpp"
#include "vr_inventory.hpp"
#include "vr_motion.hpp"
#include "dungeon_run.hpp"
#include "dungeon_traversal_art.hpp"
#include "injury_art.hpp"
#include "gothic_label.hpp"
#include "combat_recipes.hpp"
#include "combat_fx.hpp"
#include "redesigned_sfx.hpp"
#include "retro_vfx.hpp"
#include "retro_flipbook.hpp"
#include "rhythm_group.hpp"
#include "rhythm_motion.hpp"
#include "rhythm_sentence.hpp"
#include "nocte_modes.hpp"
#include "rhythm_targets.hpp"
#include "ranged_workings.hpp"
#include "rifle_handling.hpp"
#include "save_slot.hpp"

namespace vesper::vr {
namespace {
constexpr Vec3 brass{.58f,.32f,.12f}, ghost{.095f,.57f,.53f}, chalk{.82f,.72f,.45f};
constexpr Vec3 practiceBase{-.84f,0,-1.38f}, practiceCenter{-.84f,1.16f,-1.38f};
Vec3 vec(const Json& value) {return {value.at(0),value.at(1),value.at(2)};}
bool touches(Vec3 p,Vec3 a,Vec3 b,float radius) {
    auto line=b-a;
    const auto t=std::clamp(iron::dot(p-a,line)/std::max(.000001f,iron::dot(line,line)),0.f,1.f);
    return length(a+line*t-p)<=radius;
}
struct ThrownWeapon {
    uint64_t item;
    Pose pose; // Flight position is the tip. Draw the mesh relative to it.
    Vec3 localTip;
    float seconds;
};
struct Grip {
    std::optional<ThrownWeapon> thrown;
    bool throwArmed=false;
    hands::Source source=hands::Source::Lost;
    bool triggerPressed=false,triggerArmed=false,pressed=false,armed=false,drag=false,climb=false,cutting=false,returning=false;
    uint64_t weapon=0,ticket=0,bracing=0;
    uint64_t lostBrace=0;
    float braceGrace=0;
    WeightedWeapon spring;
    PolearmSpin spin;
    ReloadGesture reload;
    Ammo carriedRound=Ammo::Plain;
    CockGesture cock;
    RifleLeverGesture rifleLever;
    CylinderFlick flick;
    BreechFlick pistolCock;
    float breechVisual=0,spinTime=0,indexAnimation=-1;
    std::optional<Vec3> cylinderTouch;
    bool cylinderUsesPinch=false;
    float cylinderTravel=0;
    std::optional<BladeGuard> blade;
    std::optional<Vec3> disk,previousDisk;
    BladeGuard previousBlade{};
    Pose displayed{};
    float release=-1,cooldown=0,clipTime=0;
    std::string clip;
};
struct RhythmStamp {bool onBeat=false;std::optional<rhythm::Note> note;};
struct Bolt {Vec3 p,velocity; float remaining,radius; uint64_t ticket; std::string weapon; bool returned; DamageType element; AttackDynamics fx; float age=0;RhythmStamp rhythm;Ammo ammo=Ammo::Plain;int throwHand=-1;};
struct Target { Location location; Vec3 p; float radius; uint64_t groundId=0; };
}
struct ControlsScene::State {
    Balance balance;
    Adventurer player;
    Inventory inv;
    Avatar avatar;
    ControlsArt art;
    WeaponMotion weaponMotion;
    InjuryArt injuries;
    CombatRecipes sprites;
    retrofx::Library retroEffects;
    rhythm::Score rhythmScore;
    rhythm::Conductor rhythmClock;
    bool rhythmEnabled=false;
    nocte::State nocteState;
    nocte::ChainPhrase chainPerformance;
    sentence::Controller sentence;
    double worldAnimTime=0.0;
    std::array<bool,2> chainGrip{};
    std::optional<RelicWeapons> relicSet;
    std::optional<PsxAssets> psx;
    RelicBatches relicGeometry;
    std::optional<PsxMirror> psxMirror;
    const RelicWeapon* psxWearable(const std::string& asset) const {
        if(!psx || !asset.starts_with("armour/assets/"))return nullptr;
        const auto id=psxArmourId(asset);
        return psx->hasProp(id)?&psx->prop(id):nullptr;
    }
    const RelicWeapon* psxPickup(const std::string& id) const {
        return psx && psx->hasPickup(id)?&psx->pickup(id):nullptr;
    }
    const RelicWeapon* psxPickupForItem(const std::string& key) const {
        if(const auto ammo=boxLoad(key))return psxPickup("casket_"+std::string(loadType(*ammo).name));
        if(key=="mercy_phial" || key=="pilgrim_lantern" || key=="incense_cone" ||
           key=="suture_spool" || key=="salt_purse" || key=="armour_patchwork" ||
           key=="sharpening_stone")return psxPickup(key);
        return nullptr;
    }
    void drawPickupRound(Ammo ammo,Pose pose,float scale=1.f){
        if(const auto* round=psxPickup("round_"+std::string(loadType(ammo).name)))
            round->place(relicGeometry,pose,0,scale);
        else art.draw(meshes[wardBatch],loadType(ammo).roundAsset,pose,scale);
    }
    void drawPickupLantern(const RelicWeapon& lantern,Pose pose,Vec3 gripPoint,
                           const std::string& asset,bool lit){
        const float scale=art.extent(asset)/lantern.extent;
        const auto grip=lantern.tag("tag_grip").value_or(lantern.centre);
        pose.p=gripPoint-rotate(pose.q,grip*scale);
        lantern.place(relicGeometry,pose,lit?15.f:0.f,scale);
    }
    const RelicWeapon* relic(const std::string& key) const {
        return rhythmEnabled && relicSet ? relicSet->get(key) : nullptr;
    }
    std::string psxEnemyId(int key,unsigned variant=0)const {
        if(!rhythmEnabled || !psx || !dungeon)return {};
        const auto room=DungeonRun::woundRoom(key);
        const auto floor=dungeon::DungeonLayout::district(room);
        if(floor<0 || floor>=8)return {};
        // A room/slot identity is deterministic across visits and checkpoint
        // restores, while the saved encounter ID still owns combat and wounds.
        const std::string id=variant ? rhythmFlanks.at(variant-1).id : dungeonDenizen(dungeon->speciesAt(key));
        const auto response=attacks.at("actors").at(id).at("attack").value("response",std::string{});
        const unsigned roll=chamberNoise(dungeon->seed, key+int(variant)*7919);
        // Both roster roamers can appear in any district, but only rarely.
        if((roll&63u)==0)return psx->enemyId(floor,4u+((roll>>6)&1u));
        // Visiting patrols stay close to the connecting end of the district.
        const auto [station,total]=dungeon->layout.floorStation(room);
        int sourceFloor=floor;
        if((roll&31u)==1u){
            if(station<=2 && floor>0)sourceFloor=floor-1;
            else if(station>=total-1 && floor<7)sourceFloor=floor+1;
        }
        static constexpr unsigned guard[8][2]={{0,3},{0,1},{0,3},{0,2},{2,3},{2,3},{0,1},{1,2}};
        static constexpr unsigned dodge[8][2]={{1,2},{1,3},{0,3},{2,0},{2,3},{0,2},{2,3},{1,2}};
        static constexpr unsigned ranged[8][2]={{1,2},{2,3},{1,2},{1,3},{0,1},{0,1},{2,3},{0,3}};
        const auto& candidates=response=="intercept_and_return"?ranged[sourceFloor]:response=="evade_sideways"?dodge[sourceFloor]:guard[sourceFloor];
        return psx->enemyId(sourceFloor,candidates[(roll>>8)&1u]);
    }
    const RelicWeapon* psxEnemy(int key,unsigned variant=0)const {
        const auto id=psxEnemyId(key,variant);
        return id.empty()?nullptr:&psx->enemyById(id);
    }
    float psxFrame(const RelicWeapon& model,int stage,double attack,double stagger,bool lead=true,float gait=0.f)const {
        if(stage>=4)return model.clipFrame("stagger",1.f);
        if(stagger>=0)return model.clipFrame("stagger",std::clamp(float(stagger),0.f,1.f));
        if(attack>=0)return model.clipFrame("tell_strike",std::clamp(float(attack/.8),0.f,1.f));
        if(lead && threatArmed && (threatAction==rhythm::Action::Block || threatAction==rhythm::Action::Intercept))
            return model.clipFrame("tell_strike",1.f-std::clamp(float(rhythmClock.secondsTo(threatBeat)/.65),0.f,1.f));
        const double cadence=gait>.08f?.52:.8;
        return model.clipFrame("idle",float(std::fmod(std::max(0.,worldAnimTime),cadence)/cadence));
    }
    float psxScale(const RelicWeapon& model,float height)const {
        return model.half.y>.001f?height/(2.f*model.half.y):1.f;
    }
    float psxScale(const RelicWeapon& model)const {
        return psxScale(model,dungeon->enemyHeight);
    }
    Pose psxPose(Vec3 foot,float yaw)const {return {foot,iron::angles(yaw+iron::pi)};}
    std::map<int,double> psxChestStart;
    static std::string psxFloorProp(const char* type,int floor){
        return std::string(type)+"_floor_0"+std::to_string(floor+1);
    }
    void drawPsxChests(){
        if(!rhythmEnabled || !psx || !dungeon)return;
        auto& run=*dungeon;const int room=run.layout.index(),floor=run.layout.room().level;
        for(bool second:{false,true}){
            const auto& mount=second?run.art.secondChest:run.art.chest;
            if(!mount || run.mimic.active==MimicState::key(room,second))continue;
            const auto& model=psx->prop(psxFloorProp("chest",floor));
            const bool opened=(second?run.openedSecondChests:run.openedChests).contains(room);
            float frame=0;
            if(opened){
                const auto started=psxChestStart.find(MimicState::key(room,second));
                frame=started==psxChestStart.end()?model.clipFrame("opened_idle",0):
                    model.clipFrame("open",std::clamp(float((run.time-started->second)/.8),0.f,1.f));
            }
            const float scale=std::min(.66f,.55f/std::max(.01f,2*model.half.x));
            const auto q=iron::angles(std::atan2(-mount->inward.x,-mount->inward.z));
            const auto lid=model.tag("tag_lid").value_or(Vec3{0,2*model.half.y,0});
            const Pose pose{mount->latch-rotate(q,lid*scale)-mount->inward*.045f,q};
            model.place(relicGeometry,pose,frame,scale);
        }
    }
    rhythm::CombatMotion combatMotion;
    int retreatedRoom=-1;
    bool retreatHeld=false;
    Vec3 springBodyDelta{};
    int64_t rhythmConsumed=-1,guardedBeat=-1;
    int rhythmBonus=0;
    float rhythmFeedback=0;
    void showBeatBonus(int amount){rhythmBonus=amount;rhythmFeedback=.42f;}
    int64_t threatBeat=-1;
    int threatRoom=-1;
    rhythm::Action threatAction=rhythm::Action::Rest;
    bool threatArmed=false;
    Vec3 threatAim{};
    bool reviewRecovery=false;
    struct RhythmFlank {
        std::unique_ptr<Encounter> foe;
        std::string id,asset;
        Vec3 foot{},aim{},source{};
        float yaw=0,flashTime=0,replan=0,gait=0;
        std::vector<Vec3> approach;
        double animation=-1;
        int64_t due=-1,lastStrike=-1;
    };
    std::array<RhythmFlank,2> rhythmFlanks{};
    std::optional<int> rhythmGroup;
    std::map<int,std::array<int,2>> flankHealth;
    std::vector<Vec3> rhythmApproachRoute;
    float rhythmApproachReplan=0;
    mutable std::array<std::optional<Vec3>,4> rhythmTargets{};
    rhythm::Kit rhythmKit()const{
        bool blade=false,gun=false;
        for(int h=0;h<2;++h){
            const auto& id=player.weapon(h);if(id.empty())continue;
            const auto& def=inv.definition(id);
            if(def.twoHanded)return def.magazineCapacity>0?rhythm::Kit::HeavyGun:rhythm::Kit::HeavyBlade;
            if(def.magazineCapacity>0)gun=true;else blade=true;
        }
        return blade?(gun?rhythm::Kit::Mixed:rhythm::Kit::Blade):(gun?rhythm::Kit::Gun:rhythm::Kit::Empty);
    }
    int performingFlank(const rhythm::Note& note,Vec3 chest)const{
        for(unsigned i=0;i<rhythmFlanks.size();++i)
            if(note.beat>=0 && liveRhythmFlank(i) &&
               (rhythmFlanks[i].due==note.beat || rhythmFlanks[i].lastStrike==note.beat))return int(i);
        int lane=rhythm::flankLane(rhythmClock.performanceAt(note.beat),note);
        if(lane<0)return -1;
        for(int i:{lane,1-lane})
            if(liveRhythmFlank(i) && dungeon->layout.room().lineOfSight(rhythmFlankCenter(i),chest))return i;
        return -1;
    }
    std::optional<rhythm::Note> rhythmNote()const{
        if(!rhythmEnabled || !dungeon || !combatMotion.active() || !rhythmClock.engaged() || !hasTarget() || !target->health())return {};
        auto b=rhythmClock.beatIndex();
        const double elapsed=-rhythmClock.secondsTo(b);
        if(b<0 || b%2 || elapsed>.125 || b==rhythmConsumed){++b;if(b%2)++b;}
        auto n=rhythmClock.challenge(dungeon->seed,b,rhythmKit());
        if(performingFlank(n,body({0,-.26f,0}))>=0)return {};
        if(n.action==rhythm::Action::Counter && guardedBeat!=b-2 && !target->counterOpening())n.action=rhythm::Action::Slash;
        if(n.action==rhythm::Action::Riposte && !target->charged(0) && !target->charged(1))n.action=rhythm::Action::Shot;
        if(n.action==rhythm::Action::Rest)return {};
        if(n.action==rhythm::Action::Block || n.action==rhythm::Action::Slash || n.action==rhythm::Action::Stab || n.action==rhythm::Action::Counter){
            const auto to=targetCenter()-motion.head.p;
            if(std::hypot(to.x,to.z)>1.40f || !dungeon->layout.room().lineOfSight(targetCenter(),motion.head.p))return {};
        }
        return n;
    }
    Vec3 rhythmTarget(rhythm::Zone zone)const{
        if(!dungeon || !hasTarget())return targetCenter();
        const auto index=static_cast<size_t>(zone);
        if(rhythmTargets[index])return *rhythmTargets[index];
        const auto& run=*dungeon;
        if(run.mimic.active>=0 || run.isDouble())return targetCenter();
        const auto stage=residentStage();
        WorldMesh skin;
        if(const auto* model=psxEnemy(run.residentKey())){
            RelicBatches sampled;
            model->place(sampled,psxPose(run.denizen,run.enemyYaw),psxFrame(*model,stage,run.attack.seconds,target->staggerSeconds()),psxScale(*model));
            for(const auto& [_,part]:sampled.meshes)skin.insert(skin.end(),part.begin(),part.end());
        }else motionFor(run,run.enemyAsset(),stage).draw(skin,art,
            run.enemyAsset(),{run.denizen,iron::angles(run.enemyYaw)},1.f,run.time,run.gait,stage,
            run.attack.seconds,run.attack.counter,target->staggerSeconds());
        return *(rhythmTargets[index]=rhythm::surfaceTarget(skin,targetCenter(),motion.head.p,static_cast<int>(zone)));
    }
    RhythmStamp rhythmStamp()const{
        RhythmStamp stamp;
        if(!rhythmEnabled || !dungeon || !rhythmClock.onBeat())return stamp;
        stamp.onBeat=true;stamp.note=rhythmNote();
        if(stamp.note){
            const auto nearest=rhythmClock.beatIndex()+(rhythmClock.untilBeat()<=.125?1:0);
            if(stamp.note->beat!=nearest)stamp.note.reset();
        }
        return stamp;
    }
    void emitRhythmHit(rhythm::Action action,bool onBeat,Vec3 at){
        if(!rhythmEnabled || !dungeon)return;
        const bool ranged=action==rhythm::Action::Shot || action==rhythm::Action::Riposte;
        const bool melee=action==rhythm::Action::Slash || action==rhythm::Action::Stab || action==rhythm::Action::Counter;
        if(!ranged && !melee)return;
        const char* cue=ranged?(onBeat?"rhythm_gunshot_on_beat":"rhythm_gunshot_off_beat"):
                               (onBeat?"rhythm_melee_on_beat":"rhythm_melee_off_beat");
        emit(sfx::combat(cue),at,1.f,onBeat?SoundPriority::Foreground:SoundPriority::Normal);
    }
    void emitRhythmMiss(bool ranged,Vec3 at){
        if(!rhythmEnabled || !dungeon || !combatMotion.active())return;
        emit(sfx::combat(ranged?"rhythm_gunshot_miss":"rhythm_melee_miss"),at,1.f,SoundPriority::Normal);
    }
    void rhythmGrade(rhythm::Action action,const std::string& weapon,Vec3 at,
                     std::optional<RhythmStamp> stored={},std::optional<Vec3> movement={}){
        const auto stamp=stored.value_or(rhythmStamp());
        if(rhythmEnabled && dungeon && !weapon.empty()){
            emitRhythmHit(action,stamp.onBeat,at);
            const int chain=nocteState.act(action,stamp.onBeat);
            if(nocteState.mode==nocte::Mode::Wallrun && stamp.onBeat &&
               (action==rhythm::Action::Counter || action==rhythm::Action::Riposte))combatMotion.slingshot();
            if(chain>0)hint("CHAIN "+std::to_string(chain));
        }
        if(!stamp.onBeat || weapon.empty())return;
        const auto& actions=balance.weapon(weapon).at("actions");
        const char* key=action==rhythm::Action::Block?"guard":action==rhythm::Action::Intercept?"intercept":
            action==rhythm::Action::Shot?"fire":action==rhythm::Action::Riposte?"riposte":
            action==rhythm::Action::Counter?"counter":"strike";
        if(!actions.contains(key))return;
        const auto& entry=actions.at(key);
        player.champion.train(practiceSkill(entry),1);showBeatBonus(1);
        const auto& n=stamp.note;
        if(!n || n->action!=action || n->beat<=rhythmConsumed)return;
        if((action==rhythm::Action::Slash || action==rhythm::Action::Counter) && movement &&
           iron::dot(iron::unit(*movement),rhythmAxis(n->direction))<.55f)return;
        if(action==rhythm::Action::Slash || action==rhythm::Action::Stab || action==rhythm::Action::Shot || action==rhythm::Action::Counter || action==rhythm::Action::Riposte){
            if(length(at-rhythmTarget(n->zone))>.32f)return;
        }
        const auto bonus=std::max(1,entry.at("practice").get<int>()/2);
        player.champion.train(practiceSkill(entry),bonus);showBeatBonus(1+bonus);
        rhythmConsumed=n->beat;
        if(nocteState.mode==nocte::Mode::Fury)hint("FURY X"+std::to_string(nocteState.multiplier()));
        else hint("ON BEAT");
    }
    struct Flash {const CombatRecipe* sprite;Vec3 at,axis;float age;AttackDynamics dynamics;std::string kind;};
    std::vector<Flash> flashes;
    struct RuneTrail {Vec3 start,end;DamageType element;float age,duration;AttackDynamics dynamics;};
    std::optional<RuneTrail> runeTrail;
    void flash(bool playerFx,const std::string& name,Vec3 at,Vec3 axis={},AttackDynamics dynamics={}){
        if(flashes.size()>=32)flashes.erase(flashes.begin());
        const auto& sprite=(playerFx?sprites.player:sprites.combat).at(name);
        flashes.push_back({&sprite,at,axis,0,dynamics,name});
    }
    struct RoomEffect {
        std::string_view model;
        Vec3 at,axis;
        double start;
        float duration,diameter;
        int room;
    };
    std::vector<RoomEffect> roomEffects;
    void roomEffect(std::string_view model,Vec3 at,Vec3 axis,float duration,float diameter){
        const int roomIndex=dungeon->layout.index();
        const double now=dungeon->time;
        std::erase_if(roomEffects,[&](const RoomEffect& e){
            return e.room!=roomIndex || now<e.start || now-e.start>=e.duration;
        });
        if(roomEffects.size()>=8)roomEffects.erase(roomEffects.begin());
        roomEffects.push_back({model,at,axis,now,duration,diameter,roomIndex});
    }
    void districtBurst(Vec3 at){
        // Use the art study of each district's signature denizen.
        constexpr std::string_view model[]{
            "fx_05_velvet_stage_moth","fx_04_glaze_kiln_shatter","fx_04_glaze_kiln_shatter",
            "fx_03_orchard_dental_spore","fx_01_caisson_brine_vent","fx_02_meridian_aurora_arc",
            "fx_02_meridian_aurora_arc","fx_06_carbon_ink_duplication"
        };
        roomEffect(model[dungeon->layout.room().level],at,{0,0,1},.68f,.39f);
    }
    void rupture(Vec3 at,Vec3 axis,float floor,int severity,AttackDynamics dynamics={}){
        dungeon->spray.burst(at,axis,floor,severity,dynamics);
        roomEffect("fx_rupture_spray",at,axis,.50f*dynamics.persistence(),.18f*dynamics.width());
        emit(sfx::enemy("arterial_rupture"),at,.7f,SoundPriority::Normal);
    }
    void drawRoomEffects(WorldMesh& mesh){
        for(const auto& e:roomEffects){
            const float age=float(dungeon->time-e.start);
            if(e.room!=dungeon->layout.index() || age<0 || age>=e.duration)continue;
            const float t=age/e.duration;
            Vec3 f,r,u;combatfx::basis(e.axis,f,r,u);
            const float size=e.diameter*(.35f+.65f*std::sin(t*iron::pi*.7f));
            if(e.model=="fx_rupture_spray")
                retroflip::draw(meshes[retroEffectBatch],motion.head,e.at,size,age,retroflip::Kind::Ichor);
            retroEffects.draw(mesh,e.model,e.at+f*(.08f*t),r*-1.f,u,f,{size,size,size},1.f-t);
        }
    }
    void weaponFlash(const Json& action,const char* event,Vec3 at,Vec3 axis={},AttackDynamics dynamics={}){
        for(const auto& e:action.at("events"))if(e.at("on")==event)
            flash(true,e.at("effect").at("preset").get<std::string>(),at,axis,dynamics);
    }
    void retroProjectile(WorldMesh& mesh,Vec3 at,Vec3 velocity,float diameter,float age,
                         std::string_view kind,Vec3 viewer={})const {
        Vec3 f,r,u;combatfx::basis(velocity,f,r,u);
        const float distance=length(viewer);
        const bool incoming=(kind=="catch" || kind=="hazard") && distance>.0001f;
        if(incoming)combatfx::basis(viewer,f,r,u);
        // combatfx::basis uses a camera-style right/up/-forward frame;
        // authored GLBs use a right-handed local +Z forward frame.
        r=r*-1.f;
        const float original=std::clamp(diameter*.5f,.045f,.24f);
        const float size=incoming?std::min(original,std::max(.028f,distance*.18f)):original;
        const char* id=kind=="catch"?"proj_catch_diamond":kind=="hazard"?"proj_hazard_cross":
                       kind=="return"?"proj_return_chevron":kind=="rune"?"proj_rune_lance":"proj_shot_bolt";
        // A bounded pulse animates the baked faceted shape without altering its collision.
        const float pulse=.95f+.05f*std::sin(age*8.f);
        retroEffects.draw(mesh,id,at,r,u,f,{2*size*pulse,2*size*pulse,2*size},1.f);
    }
    void retroImpact(WorldMesh& mesh,const Flash& effect) {
        const float duration=effect.sprite->duration*effect.dynamics.persistence();
        if(duration<=0 || effect.age>=duration)return;
        const float t=std::clamp(effect.age/duration,0.f,1.f);
        const auto shape=combatfx::accent(effect.kind);
        const char* id=shape==combatfx::Accent::Parry?"impact_parry_catch":
                       shape==combatfx::Accent::Blunt?"impact_blunt_stagger":
                       shape==combatfx::Accent::Point?"impact_point_weakpoint":
                       shape==combatfx::Accent::Counter?"impact_counter":
                       shape==combatfx::Accent::Cast?"impact_cast_rune":"impact_edge";
        if(effect.kind=="tackle_dust")id="fx_tackle_shockwave";
        Vec3 f,r,u;combatfx::basis(effect.axis,f,r,u);r=r*-1.f;
        const float size=(.10f+.20f*std::sin(t*iron::pi*.8f))*std::clamp(.8f+effect.dynamics.power*.015f,.8f,1.4f);
        const auto strip=effect.kind=="tackle_dust" || shape==combatfx::Accent::Blunt?retroflip::Kind::Smoke:
                         shape==combatfx::Accent::Cast?retroflip::Kind::Rune:retroflip::Kind::Hit;
        retroflip::draw(meshes[retroEffectBatch],motion.head,effect.at,size*.72f,effect.age,strip);
        retroEffects.draw(mesh,id,effect.at,r,u,f,{size,size,size},1.f-.55f*t);
        if(shape==combatfx::Accent::Edge || shape==combatfx::Accent::Parry)
            retroEffects.draw(mesh,shape==combatfx::Accent::Edge?"trail_edge_slash":"trail_parry_arc",
                              effect.at,r,u,f,{size*.8f,size*.8f,size*.35f},.65f*(1.f-t));
    }
    Json profiles, soundIndex, attacks;
    uint64_t contactSerial=0;
    std::vector<SoundEvent> sounds;
    float stride=0, enemyStride=0, exertionDelay=0;
    unsigned foot=0;
    void emit(std::string path,Vec3 p,float gain,SoundPriority priority){
        if(sounds.size()<64)sounds.push_back({std::move(path),p,gain,priority});
    }
    void foley(const std::string& cue,Vec3 p,float gain=1,SoundPriority priority=SoundPriority::Normal){
        static const std::map<std::string,std::string,std::less<>> replacement{
            {"climb","climb_grip"},{"hurt","player_hurt"},{"exert","player_exert"},
            {"stash","stash_pocket"},{"watch_on","lamp_watch_on"},{"watch_off","lamp_watch_off"},
            {"tallow_on","tallow_ignite"},{"item_mercy_phial_pickup","item_glass_phial_pickup"},
            {"item_mercy_phial_drop","item_glass_phial_drop"},
            {"item_salt_purse_drop","item_coin_purse_drop"}
        };
        static const std::array<std::string_view,15> direct{
            "step_stone_1","step_stone_2","step_stone_3","step_iron_1","step_iron_2","step_iron_3",
            "step_wood_1","step_wood_2","step_wood_3","jump","land","pack_open","pack_close","holster_draw","holster_seat"
        };
        static const std::map<std::string,std::string,std::less<>> environment{
            {"gate","gate_heavy_iron"},{"lift_start","lift_ratchet_start"},{"lift_dock","lift_cage_dock"},
            {"thunder","storm_thunder_crack"},{"descent_complete","descent_complete_chime"}
        };
        if(const auto found=environment.find(cue);found!=environment.end())emit(sfx::environment(found->second),p,gain,priority);
        else if(const auto found=replacement.find(cue);found!=replacement.end())emit(sfx::foley(found->second),p,gain,priority);
        else if(std::find(direct.begin(),direct.end(),cue)!=direct.end() || cue=="armour_equip" || cue=="inventory_full")emit(sfx::foley(cue),p,gain,priority);
        else emit("audio/foley/"+cue+".wav",p,gain,priority);
    }
    std::string itemCue(const std::string& key,const char* event) const{
        if(boxLoad(key))return std::string("item_")+event;
        return (inv.definition(key).kind==Kind::Item?"item_"+key:"item")+"_"+event;
    }
    void combat(const char* group,const std::string& id,const char* cue,Vec3 p,float gain=1,bool overhead=false,
                const std::string& psxId={}){
        const std::string_view action=cue;
        const auto priority=action=="step"?SoundPriority::Background:
            (action=="tell" || action=="counter_tell" || action=="counter" || action=="weakpoint" || action=="alert" || action=="open" || action=="death")?
                SoundPriority::Foreground:SoundPriority::Normal;
        std::string replacement;
        if(std::string_view(group)=="weapons"){
            const auto& weapon=profiles.at("weapons").at(id);
            const auto family=weapon.at("family").get<std::string>();
            if(action=="guard")replacement="contact_parry_steel";
            else if(action=="intercept")replacement="intercept_catch";
            else if(action=="riposte")replacement="riposte_return";
            else if(action=="counter")replacement="contact_counter_strike";
            else if(action=="weakpoint")replacement="contact_point_weakpoint";
            else if(action=="hit")replacement="contact_edge";
            else if(action=="rearm" && family=="rifle")replacement="rifle_lever_cycle";
            else if(action=="swing"){
                const auto stroke=weapon.at("technique").value("stroke",std::string{});
                replacement=weapon.at("contacts").at("supportGrip").is_null()?
                    (stroke=="point"?"sword_estoc_thrust":"sword_sabre_swing"):(overhead?"polearm_overhead":"polearm_sweep");
            }
            if(!replacement.empty()){emit(sfx::combat(replacement),p,gain,priority);return;}
        }else if(std::string_view(group)=="enemies"){
            const bool mimic=dungeon && dungeon->mimic.active>=0 && id==dungeon->actorId();
            const bool mirror=dungeon && dungeon->isDouble() && id==dungeon->actorId();
            if(mimic){
                if(action=="alert")return; // the sealed chest already creaked when awakened
                if(action=="attack" || action=="counter")replacement="mimic_jaw_snap";
                else if(action=="death")replacement="mimic_defeat";
            }else if(mirror){
                if(action=="alert")replacement="doppelganger_whisper";
                else if(action=="attack" || action=="counter")replacement="doppelganger_mirror_strike";
                else if(action=="death")replacement="doppelganger_shatter";
            }else if(!psxId.empty() && psx){
                const auto arch=psx->enemyArchetype(psxId);
                if(action=="alert")replacement="psx_"+psxId+"_alert";
                else if(action=="attack" || action=="counter")replacement="psx_"+psxId+"_attack";
                else if(action=="death")replacement=arch.empty()?"enemy_defeat_collapse":"psx_arch_"+arch+"_death";
                else if(action=="stagger" || action=="open")replacement=arch.empty()?"enemy_stagger_open":"psx_arch_"+arch+"_stagger";
            }else if(dungeon && (action=="alert" || action=="attack" || action=="counter")){
                replacement="study"+std::string(sfx::studyForLevel(dungeon->layout.room().level).family)+
                            (action=="alert"?"_alert":"_attack");
            }else if(action=="death"){
                replacement="enemy_defeat_collapse";
            }
            if((action=="tell" || action=="counter_tell") && attacks.at("actors").contains(id)){
                const auto& actor=attacks.at("actors").at(id);
                const auto& move=actor.at(action=="tell"?"attack":"counter");
                const char* kind=move.contains("pattern")?"cue_volley_tell":
                    move.value("response",std::string{})=="evade_sideways"?"cue_dodge_tell":"cue_block_tell";
                emit(sfx::combat(kind),p,gain,priority);return;
            }
            if(action=="open" && replacement.empty())replacement="enemy_stagger_open";
            if(!replacement.empty()){emit(sfx::enemy(replacement),p,gain,priority);return;}
        }
        emit(soundIndex.at(group).at(id).at(cue).get<std::string>(),p,gain,priority);
    }
    void enemySound(const char* cue,float gain=1){
        combat("enemies",dungeon?dungeon->actorId():"warden",cue,targetCenter(),gain,false,
               dungeon?psxEnemyId(dungeon->residentKey()):std::string{});
    }
    int residentStage()const{return injuryStage(target->health(),target->maximumHealth());}
    Vec3 enemySocket(const DungeonRun& run,Pose pose,int stage,double seconds,bool counter,
                     const std::string& name,double phase=0,float gait=0,double stagger=-1)const{
        if(run.mimic.active<0 && !run.isDouble())if(const auto* model=psxEnemy(run.residentKey())){
            const auto frame=psxFrame(*model,stage,seconds,stagger);
            const auto tag=model->tag(name=="weakpoint"?"tag_weakpoint":"tag_weapon",frame);
            if(tag)return hands::apply(psxPose(run.denizen,run.enemyYaw),*tag*psxScale(*model));
        }
        if(run.mimic.active>=0){
            // Native chest-local anchors match the visible mouth and centre;
            // mimics do not require an entry in the canonical denizen bank.
            const float opening=seconds>=0?.20f+.16f*std::sin(float(seconds)*5.f):.08f;
            return hands::apply(pose,name=="weakpoint"?Vec3{0,.42f,.14f}:Vec3{0,.34f+opening*.08f,.20f});
        }
        return motionFor(run,run.enemyAsset(),stage).socket(run.enemyAsset(),pose,stage,seconds,counter,name,1.f,phase,gait,stagger);
    }
    void rememberWound(bool other=false){
        if(!dungeon || !dungeon->inhabited)return;
        if(dungeon->mimic.active>=0){if(!other)dungeon->mimic.health[dungeon->mimic.active]=target->health();return;}
        auto& wound=dungeon->wounds[dungeon->residentKey(other)];
        const Vec3 foot=other?*dungeon->partner:dungeon->denizen;
        const auto& enemy=other?*partnerTarget:*target;
        wound.health=enemy.health();wound.x=foot.x;wound.z=foot.z;
        wound.yaw=other?dungeon->partnerYaw:dungeon->enemyYaw;
        if(injuryStage(wound.health,enemy.maximumHealth())>=3 && !wound.severedAt)
            wound.severedAt=Pose{foot,iron::angles(wound.yaw)};
    }
    int receiveBlow(uint64_t contact,BodyPart region,bool counter){
        int absorbed=0;
        const int loss=target->receive(contact,region,counter?"counter":"attack",Defence::Exposed,0,false,&absorbed);
        inv.abrade(inv.at(Place::Worn,int(region)),absorbed);
        return loss;
    }
    void dropResidentLoot(bool other){
        if(dungeon->mimic.active>=0){
            if(other)return;
            const int key=dungeon->mimic.active;
            if(dungeon->mimic.defeated.insert(key).second){
                dungeon->mimic.health[key]=0;
                dungeon->mimic.active=-1;
                resolveChest(MimicState::second(key));
            }
            dungeon->mimic.active=-1;dungeon->inhabited=false;
            return;
        }
        if(!dungeon->cleared.insert(dungeon->residentKey(other)).second)return;
        constexpr std::array spoils{"mercy_phial","suture_spool","salt_purse","incense_cone","armour_patchwork","sharpening_stone"};
        const Vec3 foot=other?*dungeon->partner:dungeon->denizen;
        loot(supplyDrop(lootRoll(),spoils[lootRoll()%spoils.size()]),foot+Vec3{0,.22f,0});
    }
    melee::Plane counterPlane()const{return {motion.head.p,targetCenter()};}
    Vec3 meleeContact()const{
        const float floor=dungeon?motion.head.p.y-dungeonHipHeight:motion.offset.y;
        return melee::contactCenter(motion.head,floor);
    }
    Vec3 counterCenter()const{return meleeContact();}
    Vec3 counterDirection()const{
        const auto& marks=profiles.at("weapons").at(counterWeapon).at("actions").at("counter").at("marks");
        const auto& key=marks.at(mark%marks.size()).get_ref<const std::string&>();
        return melee::Plane(motion.head).direction(vec(profiles.at("actionSets").at("melee").at("markDirections").at(key)));
    }
    std::optional<Vec3> alignedGuard(int hand,Vec3 contact,Vec3 axis)const{
        if(grip[hand].spin.winding || !hands[hand] || player.weapon(hand).empty() || !grip[hand].spring.initialized() || !supportReady(hand))return {};
        const auto& w=profile(hand);
        const auto& contacts=w.at("contacts");
        if(!contacts.contains("guardSegment"))return {};
        const auto& segment=contacts.at("guardSegment");
        const auto& spring=grip[hand].spring;
        const auto a=spring.point(vec(segment[0])),b=spring.point(vec(segment[1]));
        const auto& rules=profiles.at("actionSets").at("melee");
        const float radius=rules.at("guardContactRadiusM"),degrees=rules.at("guardToleranceDeg");
        const auto stroke=w.at("technique").at("stroke").get_ref<const std::string&>();
        if(stroke=="edge" || stroke=="long_edge" || stroke=="point" || stroke=="long_point" || stroke=="hook"){
            const auto heel=(a+b)*.5f,tip=spring.point(vec(contacts.at("strikeFace").at("center")));
            if(melee::meetsGuard(contact,axis,heel,tip,radius,degrees))return tip-heel;
        }
        if(melee::meetsGuard(contact,axis,a,b,radius,degrees))return b-a;
        return {};
    }
    static const char* threatSide(Pose viewer,Vec3 threat){
        const auto local=rotate(hands::inverse(viewer.q),threat-viewer.p);
        if(local.z>std::abs(local.x)*.75f)return "BEHIND";
        if(std::abs(local.x)<std::max(.16f,-local.z*.38f))return "AHEAD";
        return local.x<0?"LEFT":"RIGHT";
    }
    void rewardDefence(int firstHand){
        for(int h:{firstHand,1-firstHand}){
            if(!target->openForCounter(h))continue;
            counterWeapon=player.weapon(h);mark=0;
            flash(false,"stagger_break",targetCenter());
            enemySound("open");
            break;
        }
    }
    Vec3 rhythmAxis(int direction)const{
        static constexpr std::array<Vec3,4> axes{{{1,0,0},{0,1,0},{.7071f,.7071f,0},{-.7071f,.7071f,0}}};
        return melee::Plane(motion.head).direction(axes[direction%4]*(direction>=4?-1.f:1.f));
    }
    static const char* flankActor(uint32_t seed,int key,unsigned lane){
        const size_t first=chamberNoise(seed^0x72687974u,key)%activeDungeonSpecies.size();
        return dungeonDenizen(activeDungeonSpecies[(first+lane)%activeDungeonSpecies.size()]);
    }
    bool rhythmEnemiesAlive()const{
        return dungeon && dungeon->inhabited &&
            ((hasTarget() && target->health()>0) || liveRhythmFlank(0) || liveRhythmFlank(1));
    }
    void syncRhythmFlanks(Vec3 head){
        if(!rhythmEnabled || !dungeon->inhabited){
            rhythmGroup.reset();rhythmFlanks={};return;
        }
        auto& run=*dungeon;
        const int key=run.mimic.active<0?run.layout.index():-1-run.mimic.active;
        if(rhythmGroup==key)return;
        rhythmGroup.reset();rhythmFlanks={};
        const auto saved=flankHealth.find(key);
        if(saved==flankHealth.end() && (!run.enemyPresent() || !target->health()))return;
        if(run.awaitingSpawn && !run.cleared.contains(run.residentKey()))return;
        const auto& room=run.layout.room();
        const melee::Plane plane(head,run.denizen);
        for(unsigned i=0;i<rhythmFlanks.size();++i){
            auto& f=rhythmFlanks[i];
            f.id=flankActor(run.seed,key,i);
            f.asset=f.id=="warden"?"assets/warden.glb":"assets/enemies/"+f.id+".glb";
            f.foe=std::make_unique<Encounter>(player,f.id);
            if(saved!=flankHealth.end())f.foe->restoreHealth(saved->second[i]);
            const float side=i?1.f:-1.f;
            const Vec3 preferred=run.denizen+plane.right*(1.3f*side)-plane.forward*.42f;
            float best=-std::numeric_limits<float>::infinity();
            const auto gap=[](Vec3 a,Vec3 b){return std::hypot(a.x-b.x,a.z-b.z);};
            auto consider=[&](Vec3 candidate){
                auto p=room.closest(candidate);
                const float separation=i?std::min(gap(p,run.denizen),gap(p,rhythmFlanks[0].foot)):gap(p,run.denizen);
                if(separation<.60f || gap(p,head)<.70f)return;
                const auto chest=p+Vec3{0,art.height(f.asset)*.56f,0};
                const float score=(room.lineOfSight(head,chest)?4.f:0.f)+std::min(1.4f,separation)-gap(preferred,p);
                if(score>best){best=score;f.foot=p;}
            };
            consider(preferred);
            for(float across:{-1.6f,0.f,1.6f})for(float ahead:{-2.f,-1.f,1.f,2.f})
                consider(run.denizen+plane.right*across+plane.forward*ahead);
            for(auto p:room.path)consider(p);
            if(!std::isfinite(best))f.foot=room.closest(preferred);
            f.yaw=std::atan2(head.x-f.foot.x,head.z-f.foot.z);
        }
        rhythmGroup=key;
        flankHealth[key]={rhythmFlanks[0].foe->health(),rhythmFlanks[1].foe->health()};
    }
    std::array<bool,3> livingSentenceSlots()const{
        return {
            bool(dungeon && dungeon->enemyPresent() && target && target->health()>0),
            liveRhythmFlank(0),
            liveRhythmFlank(1)
        };
    }
    sentence::Bounds currentEncounterBounds()const{
        sentence::Bounds bounds{};
        if(!dungeon)return bounds;
        const auto& edges=dungeon->layout.room().edges;
        if(edges.empty())return bounds;
        bounds.minX=bounds.minZ=std::numeric_limits<float>::infinity();
        bounds.maxX=bounds.maxZ=-std::numeric_limits<float>::infinity();
        for(const auto& e:edges){
            bounds.minX=std::min({bounds.minX,e.a.x,e.b.x});
            bounds.maxX=std::max({bounds.maxX,e.a.x,e.b.x});
            bounds.minZ=std::min({bounds.minZ,e.a.z,e.b.z});
            bounds.maxZ=std::max({bounds.maxZ,e.a.z,e.b.z});
        }
        bounds.valid=std::isfinite(bounds.minX) && std::isfinite(bounds.maxX) &&
                     std::isfinite(bounds.minZ) && std::isfinite(bounds.maxZ);
        return bounds;
    }
    bool reloadActionActive()const{
        for(int h=0;h<2;++h){
            const auto id=inv.at(Place::Hand,h);
            if(!id)continue;
            const auto& item=inv.items().at(id);
            const auto& def=inv.definition(item.key);
            if(def.magazineCapacity<=0)continue;
            if(item.breechOpen || grip[h].cylinderTouch.has_value() ||
               grip[h].reload.stage!=ReloadGesture::Empty ||
               grip[h].rifleLever.progress()>.01f)return true;
        }
        return false;
    }
    void drawPhantomWalls(WorldMesh& out)const{
        if(!dungeon || sentence.wallAlpha<=.001f)return;
        const auto& room=dungeon->layout.room();
        constexpr Vec3 spectral{.16f,.76f,.72f};
        auto emitCurtain=[&](Vec3 a,Vec3 b,float baseY,float height){
            const Vec3 span{b.x-a.x,0,b.z-a.z};
            const float width=length(span);
            if(width<.08f)return;
            const Vec3 p0{a.x,baseY,a.z},p1{b.x,baseY,b.z};
            const Vec3 p2{b.x,baseY+height,b.z},p3{a.x,baseY+height,a.z};
            const float uMax=std::max(1.f,width/1.2f);
            // Emit double-sided translucent barrier quad; textured carries wallAlpha.
            auto quad=[&](Vec3 v0,Vec3 v1,Vec3 v2,Vec3 v3){
                out.push_back({v0,spectral,0.f,0.f,sentence.wallAlpha});
                out.push_back({v1,spectral,uMax,0.f,sentence.wallAlpha});
                out.push_back({v2,spectral,uMax,1.f,sentence.wallAlpha});
                out.push_back({v0,spectral,0.f,0.f,sentence.wallAlpha});
                out.push_back({v2,spectral,uMax,1.f,sentence.wallAlpha});
                out.push_back({v3,spectral,0.f,1.f,sentence.wallAlpha});
            };
            quad(p0,p1,p2,p3);
            quad(p1,p0,p3,p2);
        };
        auto sealGate=[&](const dungeon::Gate& g){
            const Vec3 across{g.forward.z,0,-g.forward.x};
            const float hw=std::max(.55f,g.halfWidth);
            const float h=2.4f;
            const float y=room.height(g.center.x,g.center.z);
            emitCurtain(g.center-across*hw,g.center+across*hw,y,h);
        };
        sealGate(room.entry);
        sealGate(room.exit);
        if(room.branch)sealGate(*room.branch);
        if(room.crossroad)sealGate(*room.crossroad);
    }
    void hurtRhythmFlank(size_t slot,Vec3 point,const HitResult& hit,const AttackDynamics& fx){
        auto& f=rhythmFlanks.at(slot);
        if(!f.foe || !rhythmGroup)return;
        auto& hp=flankHealth.at(*rhythmGroup)[slot];
        hp=f.foe->health();
        const auto direction=iron::unit(point-motion.head.p);
        if(hit.guardLoss)
            flash(false,hit.opened?"stagger_break":"intercept_spark",point,direction,fx);
        if(hit.healthLoss)
            rupture(point,direction,f.foot.y,injuryStage(hp,f.foe->maximumHealth()),fx);
        if(!hp || hit.opened){f.due=-1;f.animation=-1;f.flashTime=0;}
        if(hit.healthLoss)sentence.onComboHit(int(slot)+1,livingSentenceSlots());
        combat("enemies",f.id,!hp?"death":hit.opened?"open":hit.healthLoss?"stagger":"hit",point,1,false,
               dungeon?psxEnemyId(dungeon->residentKey(),unsigned(slot)+1):std::string{});
    }
    Vec3 flankEmitter(const RhythmFlank& f,int stage,double seconds,Vec3 aim)const{
        const auto& run=*dungeon;
        Vec3 socket;
        const auto slot=unsigned(&f-rhythmFlanks.data());
        if(const auto* model=psxEnemy(run.residentKey(),slot+1)){
            const auto frame=psxFrame(*model,stage,seconds,f.foe->staggerSeconds(),false);
            socket=hands::apply(psxPose(f.foot,f.yaw),model->tag("tag_weapon",frame).value_or(Vec3{0,.8f,0})*psxScale(*model,art.height(f.asset)));
        }else socket=motionFor(run,f.asset,stage).socket(f.asset,{f.foot,iron::angles(f.yaw)},
            stage,seconds,false,"weapon",1.f,run.time,0.f,f.foe->staggerSeconds());
        const auto& room=run.layout.room();
        if(room.lineOfSight(socket,aim))return socket;
        // On a narrow bend a long fitting can extend through the wall.
        // Release from the visible part of its reach, towards the fixed aim.
        const auto torso=f.foot+Vec3{0,.56f*art.height(f.asset),0};
        for(float reach:{.75f,.5f,.25f}){
            const auto inside=torso+(socket-torso)*reach;
            if(room.lineOfSight(inside,aim))return inside;
        }
        return torso;
    }
    void stepRhythmFlanks(float dt){
        const auto& room=dungeon->layout.room();
        const auto chest=body({0,-.26f,0});
        for(unsigned i=0;i<rhythmFlanks.size();++i){
            auto& f=rhythmFlanks[i];
            if(!liveRhythmFlank(i))continue;
            if(!open)f.foe->advance(dt);
            if(open || !combatMotion.active() || !rhythmClock.engaged() || !player.champion.alive()){
                f.due=-1;f.animation=-1;f.flashTime=0;continue;
            }
            f.flashTime=std::max(0.f,f.flashTime-dt);
            f.gait=0;
            if(reviewRecovery && f.due<0 && f.animation>=0){
                f.animation+=dt*rhythmClock.rate();
                const double end=attacks.at("actors").at(f.id).at("attack").at("recoveryFrames")[1].get<double>()/30.;
                if(f.animation>end)f.animation=-1;
            }
            if(f.due<0 && !room.lineOfSight(rhythmFlankCenter(i),chest)){
                f.replan-=dt;
                if(f.replan<=0){
                    f.approach.clear();
                    dungeon->planRoute(f.foot,room.closest(chest),f.approach);
                    f.replan=.5f;
                }
                if(!f.approach.empty()){
                    auto delta=f.approach.back()-f.foot;delta.y=0;
                    if(length(delta)<.07f)f.approach.pop_back();
                    else{
                        const auto previous=f.foot;
                        f.foot=room.walk(f.foot,f.foot+iron::unit(delta)*std::min(dt*.70f,length(delta)));
                        if(sentence.wallsLocked)f.foot=room.walk(previous,sentence.arena.clamp(f.foot,.40f));
                        if(dt>0)
                            f.gait=std::clamp(length(f.foot-previous)/(.70f*dt),0.f,1.f);
                        f.foot.y=room.height(f.foot.x,f.foot.z);
                        f.yaw=std::atan2(delta.x,delta.z);
                    }
                }
                continue;
            }
            // Living, moving, animated flankers circle and reposition inside the locked arena
            // whenever world time is advancing (freezing cleanly during 0.00x final-rune time stop).
            if(dt>0.f && f.due<0 && f.foe->staggerSeconds()<0){
                const Vec3 anchor=(dungeon->enemyPresent() && target && target->health()>0)?dungeon->denizen:chest;
                const Vec3 radial{f.foot.x-anchor.x,0,f.foot.z-anchor.z};
                const float dist=length(radial);
                const Vec3 out=dist>.05f?radial*(1.f/dist):Vec3{i==0?-1.f:1.f,0,0};
                const float sideSign=i==0?-1.f:1.f;
                const Vec3 tangent{-out.z*sideSign,0,out.x*sideSign};
                const float desiredDist=.95f+.10f*std::sin(float(worldAnimTime)*1.1f+float(i)*2.1f);
                const float radialPull=std::clamp((desiredDist-dist)*1.8f,-1.f,.65f);
                const float tangentWeight=dist>1.25f?.25f:.70f;
                const Vec3 moveDir=iron::unit(tangent*tangentWeight+out*radialPull);
                const float speed=dist>1.25f?.55f:.34f;
                const auto previous=f.foot;
                Vec3 candidate=room.walk(f.foot,f.foot+moveDir*(dt*speed));
                if(sentence.wallsLocked)candidate=room.walk(previous,sentence.arena.clamp(candidate,.30f));
                candidate.y=room.height(candidate.x,candidate.z);
                if(room.lineOfSight(candidate+Vec3{0,.56f*art.height(f.asset),0},chest)){
                    f.foot=candidate;
                    f.gait=std::clamp(length(f.foot-previous)/std::max(.0001f,dt*speed),0.f,1.f);
                }
                f.yaw=std::atan2(chest.x-f.foot.x,chest.z-f.foot.z);
            }
            if(f.due<0){
                if(!sentence.canPresentCue(int(i)+1))continue;
                // Lock aim over the preceding beat. Starting late in a beat
                // skips the attack instead of hitting without its warning.
                const auto due=rhythmClock.beatIndex()+1;
                if(due<=f.lastStrike)continue;
                const auto kit=rhythmKit();
                // With both hands free the player can still evade the group.
                // Treat a dodge as occupying the gun arrangement's shot slot.
                const auto note=rhythmClock.challenge(dungeon->seed,due,kit==rhythm::Kit::Empty?rhythm::Kit::Gun:kit);
                if(performingFlank(note,chest)!=int(i))continue;
                const double until=rhythmClock.secondsTo(due);
                if(until<.20 || until>1.08*rhythmClock.period()/rhythmClock.rate())continue;
                f.yaw=std::atan2(chest.x-f.foot.x,chest.z-f.foot.z);
                const int stage=injuryStage(f.foe->health(),f.foe->maximumHealth());
                f.source=flankEmitter(f,stage,0,chest);
                if(!room.lineOfSight(f.source,chest))continue;
                f.aim=chest;f.due=due;
                sentence.onCuePrepared(int(i)+1);
                const bool blade=kit==rhythm::Kit::Blade || kit==rhythm::Kit::HeavyBlade || kit==rhythm::Kit::Mixed;
                emit(sfx::combat(blade?"cue_block_tell":"cue_dodge_tell"),f.source,.8f,SoundPriority::Foreground);
            }
            const double until=rhythmClock.secondsTo(f.due);
            const double contact=attacks.at("actors").at(f.id).at("attack").at("activeFrames")[0].get<double>()/30.;
            f.animation=std::clamp(contact-until,0.,contact);
            const int stage=injuryStage(f.foe->health(),f.foe->maximumHealth());
            f.source=flankEmitter(f,stage,f.animation,f.aim);
            if(until>0)continue;
            f.lastStrike=f.due;f.due=-1;f.flashTime=.13f;
            combat("enemies",f.id,"attack",f.source,1,false,psxEnemyId(dungeon->residentKey(),unsigned(i)+1));
            if(!touches(chest,f.source,f.aim,.23f) || !room.lineOfSight(f.source,chest)){
                // Player dodged cleanly -> skip Same-Enemy Combo, advance to next enemy.
                sentence.onCueResolved(int(i)+1,false,true,livingSentenceSlots());
                continue;
            }
            const auto axis=rhythmAxis(int(i));
            bool guarded=false;
            for(int h=0;h<2;++h)if(auto held=alignedGuard(h,meleeContact(),axis)){
                f.foe->receive(++contactSerial,BodyPart::Arms,"attack",Defence::MatchedGuard,h,false,nullptr,true);
                combat("weapons",player.weapon(h),"guard",meleeContact());
                const bool onBeat=rhythmClock.onBeat();
                rhythmGrade(rhythm::Action::Block,player.weapon(h),meleeContact());
                sentence.onCueResolved(int(i)+1,onBeat,false,livingSentenceSlots());
                if(onBeat)hint("COMBO WINDOW");
                flash(true,"player_parry",meleeContact(),*held);guarded=true;break;
            }
            if(!guarded){
                int absorbed=0;
                f.foe->receive(++contactSerial,BodyPart::Body,"attack",Defence::Exposed,0,false,&absorbed);
                inv.abrade(inv.at(Place::Worn,int(BodyPart::Body)),absorbed);
                sentence.onCueEndedWithoutClear(int(i)+1,livingSentenceSlots());
            }
        }
    }
    void drawRhythmFlanks(){
        for(unsigned i=0;i<rhythmFlanks.size();++i){
            const auto& f=rhythmFlanks[i];
            if(!f.foe || !dungeon)continue;
            const int stage=injuryStage(f.foe->health(),f.foe->maximumHealth());
            const Pose pose{f.foot,iron::angles(f.yaw)};
            const auto begin=meshes[0].size();
            const auto clip=reviewRecovery || f.due>=0 || f.flashTime>0?f.animation:-1.;
            const auto* psxModel=psxEnemy(dungeon->residentKey(),i+1);
            if(psxModel)psxModel->place(relicGeometry,psxPose(f.foot,f.yaw),psxFrame(*psxModel,stage,clip,f.foe->staggerSeconds(),false,f.gait),psxScale(*psxModel,art.height(f.asset)));
            else motionFor(*dungeon,f.asset,stage).draw(meshes[0],art,
                f.asset,pose,1.f,worldAnimTime,f.gait,std::min(3,stage),clip,false,f.foe->staggerSeconds());
            if(!psxModel)
                injuries.apply(meshes[0],begin,f.id,pose,stage,dungeon->time,0,nullptr);
            if(!paused && !open && combatMotion.active() && (f.due>=0 || f.flashTime>0)){
                auto& cue=meshes[meleeCueBatch];
                const melee::Plane plane(motion.head.p,f.source);
                if(f.due>=0){
                    const float seconds=std::clamp(float(rhythmClock.secondsTo(f.due)),0.f,1.f);
                    melee::volley(cue,f.source,plane,seconds);
                    const melee::Plane view(motion.head);
                    const auto centre=melee::guideCenter(motion.head);
                    const auto kit=rhythmKit();
                    const bool blade=kit==rhythm::Kit::Blade || kit==rhythm::Kit::HeavyBlade || kit==rhythm::Kit::Mixed;
                    if(blade)melee::guard(cue,centre,rhythmAxis(int(i)),view,seconds,false);
                    melee::word(cue,centre-view.up*.15f,view,blade?"LEAN OR GUARD":"LEAN CLEAR",.0048f);
                }
                melee::stroke(cue,f.source,f.aim,f.flashTime>0?.024f:.006f,f.flashTime>0?melee::white:melee::amber);
            }
        }
    }
    void rhythmThreatStep(float dt,float clockDt){
        auto& run=*dungeon;
        auto& clock=run.attack;
        const auto step=rhythmNote();
        if(!step || !player.champion.alive() || open){
            if(sentence.cueOwner==0)sentence.onCueEndedWithoutClear(0,livingSentenceSlots());
            clock.interrupt();threatArmed=false;threatBeat=-1;return;
        }
        const auto seconds=rhythmClock.secondsTo(step->beat);
        const auto chest=body({0,-.26f,0});
        const auto& room=run.layout.room();
        if(!room.lineOfSight(targetCenter(),chest)){
            if(sentence.cueOwner==0)sentence.onCueEndedWithoutClear(0,livingSentenceSlots());
            clock.interrupt();threatArmed=false;threatBeat=-1;return;
        }
        if(threatRoom!=run.layout.index() || threatBeat!=step->beat || threatAction!=step->action){
            if(sentence.cueOwner==0)sentence.onCueEndedWithoutClear(0,livingSentenceSlots());
            threatRoom=run.layout.index();threatBeat=step->beat;threatAction=step->action;
            threatArmed=seconds>=.20 && sentence.canPresentCue(0);
            threatAim=chest;
            if(threatAction==rhythm::Action::Counter && !target->counterOpening())
                for(int h=0;h<2;++h)if(target->openForCounter(h)){counterWeapon=player.weapon(h);mark=0;break;}
            if(threatArmed && (threatAction==rhythm::Action::Block || threatAction==rhythm::Action::Intercept)){
                clock.seconds=0;clock.released=false;clock.counter=false;
                sentence.onCuePrepared(0);
                emit(sfx::combat(threatAction==rhythm::Action::Intercept?"cue_volley_tell":"cue_block_tell"),targetCenter(),1.f,SoundPriority::Foreground);
            }
        }
        // Launch on the preceding beat so the aperture reaches the hands on
        // the charted intercept. Entering range midway through a beat can
        // produce a tell but must never produce an off-beat release.
        const auto launchIn=rhythmClock.secondsTo(step->beat-1);
        if(threatArmed && threatAction==rhythm::Action::Intercept && !clock.released &&
           launchIn<=0 && launchIn>=-clockDt-1e-4f && seconds>0){
            clock.released=true;
            const auto from=enemySocket(run,{run.denizen,iron::angles(run.enemyYaw)},residentStage(),0,false,"weapon");
            const auto line=chest-from;
            const float dist=length(line);
            if(dist>.15f){
                const auto dir=line*(1.f/dist);
                const float aperture=std::max(.12f,dist-std::min(.45f,dist*.55f));
                const auto end=chest+dir*.35f;
                const float travel=float(seconds*rhythmClock.rate())*(dist+.35f)/aperture;
                clock.bolts.push_back({from,end,from,0,travel,0,.09f,true,false,++contactSerial});
                combat("enemies",run.actorId(),"attack",from,1,false,psxEnemyId(run.residentKey()));
            }
        }
        if(clock.seconds>=0){
            const auto release=attacks.at("actors").at(run.actorId()).at("attack").at("activeFrames")[0].get<float>()/30.f;
            clock.seconds=std::clamp(release-seconds,0.,double(release+.22f));
            if(seconds<=0)clock.released=true;
        }
        if(threatArmed && threatAction==rhythm::Action::Block && seconds<=.085){
            const auto axis=rhythmAxis(step->direction);
            for(int h=0;h<2;++h)if(auto held=alignedGuard(h,meleeContact(),axis)){
                target->receive(++contactSerial,BodyPart::Arms,"attack",Defence::MatchedGuard,h,false,nullptr,true);
                guardedBeat=step->beat;
                inv.abrade(inv.at(Place::Hand,h),1);grip[h].clip="guard_impact";grip[h].clipTime=0;
                enemySound("attack");
                combat("weapons",player.weapon(h),"guard",meleeContact());
                flash(true,"player_parry",meleeContact(),*held);
                const bool onBeat=rhythmClock.onBeat();
                rhythmGrade(rhythm::Action::Block,player.weapon(h),meleeContact());
                sentence.onCueResolved(0,onBeat,false,livingSentenceSlots());
                if(onBeat)hint("COMBO WINDOW");
                threatArmed=false;break;
            }
            if(threatArmed && seconds<=0){
                if(length(chest-threatAim)<.30f){
                    receiveBlow(++contactSerial,BodyPart::Body,false);
                    sentence.onCueEndedWithoutClear(0,livingSentenceSlots());
                }else{
                    // Dodged cleanly -> skip combo, advance to next enemy.
                    sentence.onCueResolved(0,false,true,livingSentenceSlots());
                }
                threatArmed=false;enemySound("attack");
            }
        }
        if(threatArmed && threatAction==rhythm::Action::Intercept && seconds<=0){
            if(sentence.cueOwner==0)sentence.onCueEndedWithoutClear(0,livingSentenceSlots());
            threatArmed=false;
        }
        advanceIncoming(dt*float(rhythmClock.rate()),true);
    }
    void drawRhythmNote(WorldMesh& cue){
        const auto step=rhythmNote();
        if(!step || paused || open || !dungeon->layout.room().lineOfSight(targetCenter(),motion.head.p))return;
        const melee::Plane plane(motion.head);
        const auto centre=melee::guideCenter(motion.head);
        const float until=std::clamp(float(rhythmClock.secondsTo(step->beat)*rhythmClock.rate()/rhythmClock.period()),0.f,2.f);
        melee::beatAccent(cue,centre,plane,until,rhythmClock.pulse());
        if(step->action==rhythm::Action::Block){
            const auto axis=iron::unit(rhythmAxis(step->direction),plane.up);
            const auto across=iron::unit(iron::cross(plane.forward,axis),plane.right);
            // The authored rail runs along local X, the same unsigned axis
            // used by the guard intersection; its brackets close with the beat.
            retroEffects.draw(cue,"cue_block_rail",centre,axis,across,iron::unit(iron::cross(axis,across),plane.forward),{.44f,.14f+.05f*std::min(until,1.f),.06f},1.f);
            melee::word(cue,centre-plane.up*(.073f+std::abs(iron::dot(axis,plane.up))*.235f),plane,"BLOCK",.0045f);
            return;
        }
        if(step->action==rhythm::Action::Intercept){
            const float radius=.057f+.026f*until;
            for(float side:{-1.f,1.f}){
                melee::stroke(cue,centre+plane.up*radius,centre+plane.right*(side*radius),.005f,melee::ice);
                melee::stroke(cue,centre+plane.right*(side*radius),centre-plane.up*radius,.005f,melee::ice);
            }
            melee::word(cue,centre-plane.up*.14f,plane,"INTERCEPT",.0048f);
            return;
        }
        const auto pos=rhythmTarget(step->zone);
        constexpr const char* zones[]{"HEAD","TORSO","LEFT LIMB","RIGHT LIMB"};
        const char* verb=step->action==rhythm::Action::Stab?"STAB":
            step->action==rhythm::Action::Shot?"SHOOT":step->action==rhythm::Action::Riposte?"RETURN":
            step->action==rhythm::Action::Counter?"COUNTER":"SLASH";
        // A bracketing mark stays on the animated surface. Its closing corners
        // give the due time without masking the contact point or bullet path.
        const float radius=.055f+.038f*until;
        for(float x:{-1.f,1.f})for(float y:{-1.f,1.f}){
            const auto corner=pos+plane.right*(x*radius)+plane.up*(y*radius);
            melee::stroke(cue,corner,corner-plane.right*(x*.025f),.005f,melee::white);
            melee::stroke(cue,corner,corner-plane.up*(y*.025f),.005f,melee::white);
        }
        melee::word(cue,centre-plane.up*.15f,plane,std::string(verb)+"  "+zones[int(step->zone)],.0048f);
        if(step->action==rhythm::Action::Slash || step->action==rhythm::Action::Counter){
            const auto axis=rhythmAxis(step->direction);
            const auto across=iron::unit(iron::cross(plane.forward,axis),plane.right);
            // The ribbon progresses toward +X; its finial tangent is 68°
            // from +X. Rotate that tangent onto the accepted signed stroke.
            const auto ribbonX=axis*.3746066f-across*.9271839f;
            const auto ribbonY=axis*.9271839f+across*.3746066f;
            const float size=.20f+.025f*std::min(until,1.f);
            retroEffects.draw(cue,"cue_cut_ribbon",pos,ribbonX,ribbonY,iron::unit(iron::cross(ribbonX,ribbonY),plane.forward),{size,size,.035f},.65f);
            melee::arrow(cue,pos,axis,iron::unit(iron::cross(plane.forward,axis)),.115f,melee::ice);
        }
        if(step->action==rhythm::Action::Stab){
            retroEffects.draw(cue,"cue_thrust_arches",pos,plane.right,plane.up,plane.forward*-1.f,{.16f,.16f,.24f},.7f);
            for(int i=1;i<=3;++i){
                const auto ring=pos+plane.forward*(-.09f*i);
                melee::stroke(cue,ring-plane.right*.020f,ring+plane.up*.018f,.003f,melee::ice);
                melee::stroke(cue,ring+plane.up*.018f,ring+plane.right*.020f,.003f,melee::ice);
            }
        }
    }
    void enemyAttacks(float dt){
        auto& run=*dungeon;
        auto& clock=run.attack;
        if(!run.enemyPresent() || !player.champion.alive()){clock.interrupt();return;}
        const std::string id=run.actorId();
        const auto& actor=attacks.at("actors").at(id);
        const Vec3 chest=motion.head.p-Vec3{0,.26f,0};
        const auto& room=run.layout.room();
        const bool visible=room.lineOfSight(run.denizen,chest);
        const float range=std::hypot(chest.x-run.denizen.x,chest.z-run.denizen.z);
        bool began=false;
        if(clock.seconds<0){
            clock.rest-=dt;
            const bool nextCounter=(id=="bridle_hound" || residentStage()>=2) && clock.serial%2==1;
            const auto& next=actor.at(nextCounter?"counter":"attack");
            const float reach=next.contains("pattern")?attacks.at("maxCastRangeM").get<float>():1.20f;
            const bool passingTurn=run.yieldAttackTurn && run.partner && partnerTarget && partnerTarget->health()>0 &&
                (room.lineOfSight(chest,*run.partner) || clock.rest>-5.f);
            if(clock.rest<=0 && cadence::crossed(run.time,dt) && !passingTurn && !target->exposed() && visible && range<=reach &&
               (run.reaction.mode==LightBehaviour::Pursue || run.reaction.mode==LightBehaviour::Investigate)){
                clock.dodge.begin(previousStageHead,rotate(iron::angles(-run.layout.yaw()),rotate(motion.head.q,{1,0,0})));
                began=true;clock.preparedHand=-1;clock.preparedWeapon=0;clock.guardAligned=false;
                clock.seconds=0;clock.rate=cadence::attackRate(next.at("activeFrames")[0].get<float>());clock.counter=nextCounter;clock.aim=chest;clock.locked=next.contains("pattern") || next.at("response")=="evade_sideways";clock.released=false;clock.meleeResolved=false;clock.blocked=false;clock.damage=0;
                clock.element=damageType(balance.enemy(id).at("actions").at(clock.counter?"counter":"attack").at("damageType"));
                run.enemyYaw=std::atan2(chest.x-run.denizen.x,chest.z-run.denizen.z);
                if(next.contains("pattern")){
                    const auto& safe=attacks.at("patterns").at(next.at("pattern").get<std::string>()).at("safeOffsetM");
                    const auto side=rotate(iron::angles(run.enemyYaw),{1,0,0})*safe[0].get<float>();
                    // Mirror the complete score when its nominated aisle faces a wall.
                    clock.patternSide=room.traversableFraction(chest,chest+side)<room.traversableFraction(chest,chest-side)?-1.f:1.f;
                    clock.safeLane=side*clock.patternSide+Vec3{0,safe[1].get<float>(),0};
                }
                combat("enemies",id,clock.counter?"counter_tell":"tell",enemySocket(run,{run.denizen,iron::angles(run.enemyYaw)},residentStage(),0,clock.counter,"weapon"));
            }
        }
        if(clock.seconds>=0){
            const auto& move=actor.at(clock.counter?"counter":"attack");
            const float previousFrame=began?-1.f:float(clock.seconds*30);
            // A newly started phrase begins at the crossed beat, not at the
            // beginning of this simulation step.
            const float elapsed=began?float(std::max(0.,run.time-std::floor((run.time+1e-7)/cadence::beat)*cadence::beat)):dt;
            const float frame=static_cast<float>((clock.seconds+=elapsed*clock.rate)*30);
            for(const auto& e:move.at("events")){
                const float onset=e.at("frame");
                if(onset<=previousFrame || onset>frame)continue;
                const auto pose=Pose{run.denizen,iron::angles(run.enemyYaw)};
                auto at=enemySocket(run,pose,residentStage(),onset/30.,clock.counter,e.at("socket"));
                if(e.value("projectToFloor",false))at.y=room.height(at.x,at.z)+.08f;
                const auto& fx=e.at("fx").get_ref<const std::string&>();
                if(fx=="tackle_dust")emit(sfx::enemy("enemy_tackle_scuff"),at,.65f,SoundPriority::Normal);
                auto direction=clock.aim-at;
                if(fx=="tell_dodge"){
                    direction=rotate(iron::angles(run.enemyYaw),{1,0,0});
                }else if(move.contains("guardAxisByInjuryStage")){
                    const melee::Plane plane(clock.aim,run.denizen);
                    const auto guard=plane.direction(vec(move.at("guardAxisByInjuryStage").at(std::min(3,residentStage()))));
                    direction=fx=="melee_arc"?iron::cross(plane.forward,guard):guard;
                }
                const float activeSeconds=(move.at("activeFrames")[1].get<float>()-
                    move.at("activeFrames")[0].get<float>()+1.f)/(30.f*clock.rate);
                const float span=fx.starts_with("tell_")?move.at("activeFrames")[0].get<float>()/(30.f*clock.rate):activeSeconds;
                const auto next=enemySocket(run,pose,residentStage(),(onset+1.f)/30.f,clock.counter,e.at("socket"));
                const auto here=enemySocket(run,pose,residentStage(),onset/30.f,clock.counter,e.at("socket"));
                // The continuous guard, dodge and volley guides already own
                // the warning. Avoid a competing transient at tell onset.
                if(!fx.starts_with("tell_"))
                    flash(false,fx,at,direction,{length(next-here)*30.f*clock.rate,
                        balance.enemy(id).at("actions").at(clock.counter?"counter":"attack").at("power"),span});
            }
            const float release=move.at("activeFrames")[0];
            if(!clock.locked){
                clock.aim=chest;run.enemyYaw=std::atan2(chest.x-run.denizen.x,chest.z-run.denizen.z);
                clock.locked=frame>=move.value("aimLockFrame",int(release*.57f));
            }
            if(!clock.released && frame>=release){
                clock.released=true;++clock.serial;run.yieldAttackTurn=true;
                combat("enemies",id,clock.counter?"counter":"attack",enemySocket(run,{run.denizen,iron::angles(run.enemyYaw)},residentStage(),clock.seconds,clock.counter,"weapon"));
                if(move.contains("pattern")){
                    const Vec3 side=rotate(iron::angles(run.enemyYaw),{1,0,0});
                    const auto& shots=attacks.at("patterns").at(move.at("pattern").get<std::string>()).at("shots");
                    std::vector<int> waveFrames;
                    double longestFlight=0;
                    for(const auto& shot:shots){
                        waveFrames.push_back(shot.at("delayFrames").get<int>());
                        longestFlight=std::max(longestFlight,shot.at("flightSeconds").get<double>());
                    }
                    std::sort(waveFrames.begin(),waveFrames.end());
                    waveFrames.erase(std::unique(waveFrames.begin(),waveFrames.end()),waveFrames.end());
                    std::vector<float> waveDelays;
                    for(int f:waveFrames){
                        float delay=cadence::volleyDelay(f/30.f);
                        if(!waveDelays.empty())delay=std::max(delay,waveDelays.back()+float(cadence::subdivision));
                        waveDelays.push_back(delay);
                    }
                    // All waves spend at least their authored flight time to
                    // the aim plane, arriving on successive rhythmic divisions.
                    const double arrival=std::ceil((run.time+longestFlight-1e-7)/cadence::subdivision)*cadence::subdivision;
                    const float travel=float(arrival-run.time);
                    for(const auto& shot:shots){
                        const auto& offset=shot.at("targetOffsetM");
                        const bool marked=shot.at("projectile")=="catch";
                        const float r=attacks.at("projectiles").at(marked?"catch":"hazard").at("radiusM");
                        const Vec3 origin=enemySocket(run,{run.denizen,iron::angles(run.enemyYaw)},residentStage(),clock.seconds,clock.counter,shot.at("source").get<std::string>());
                        const auto destination=clock.aim+side*(offset[0].get<float>()*clock.patternSide)+Vec3{0,offset[1].get<float>(),0};
                        const auto line=destination-origin;
                        const float distance=length(line);
                        if(distance<.001f)continue;
                        // Keep going through the locked aim plane so a passing
                        // bolt can be side-stepped or caught beside the body.
                        const auto end=destination+line*(.85f/distance);
                        const float duration=travel*(distance+.85f)/distance;
                        const auto wave=std::lower_bound(waveFrames.begin(),waveFrames.end(),shot.at("delayFrames").get<int>())-waveFrames.begin();
                        // The common bolt update below advances the whole step;
                        // these bolts were created at its end.
                        clock.bolts.push_back({origin,end,origin,waveDelays[wave],
                            duration,-dt,r,marked,clock.counter,++contactSerial,clock.element,
                            balance.enemy(id).at("actions").at(clock.counter?"counter":"attack").at("power")});
                    }
                }
            }
            if(!move.contains("pattern") && !clock.meleeResolved){
                const bool inLine=visible && range<=1.35f && length(chest-clock.aim)<move.value("sweptRadiusM",.32f);
                const melee::Plane plane(motion.head);
                const auto contact=meleeContact();
                const bool dodge=move.at("response")=="evade_sideways";
                if(dodge){
                    clock.dodge.sample(previousStageHead);
                    if(clock.dodge.clear() && frame>=release){
                        target->receive(++contactSerial,BodyPart::Body,clock.counter?"counter":"attack",Defence::Dodge);
                        rewardDefence(1);
                        clock.meleeResolved=true;
                    }
                }
                if(inLine && move.contains("guardAxisByInjuryStage")){
                    const auto axis=plane.direction(vec(move.at("guardAxisByInjuryStage").at(std::min(3,residentStage()))));
                    clock.guardAligned=false;
                    for(int h=0;h<2;++h){
                        auto direction=alignedGuard(h,contact,axis);
                        if(direction){
                            clock.guardAligned=true;
                            if(frame>=release-3.f){
                                clock.preparedHand=h;clock.preparedWeapon=inv.at(Place::Hand,h);
                            }
                        }
                        if(grip[h].spin.winding || frame<release || h!=clock.preparedHand || !hands[h] ||
                           !clock.preparedWeapon || inv.at(Place::Hand,h)!=clock.preparedWeapon || !supportReady(h))continue;
                        target->receive(++contactSerial,BodyPart(clock.serial%4),clock.counter?"counter":"attack",Defence::MatchedGuard,h);
                        inv.abrade(inv.at(Place::Hand,h),2);
                        grip[h].clip="guard_impact";grip[h].clipTime=0;
                        combat("weapons",player.weapon(h),"guard",contact);
                        flash(true,"player_parry",contact,direction.value_or(axis),
                              {grip[h].spring.strokeSpeed(),balance.enemy(id).at("actions").at(clock.counter?"counter":"attack").at("power"),
                               (move.at("activeFrames")[1].get<float>()-release+1.f)/30.f});
                        rewardDefence(h);
                        clock.blocked=true;clock.meleeResolved=true;break;
                    }
                }
                // Leave the dodge guide live for three extra animation frames to accept a late lean.
                const float lastContact=move.at("activeFrames")[1].get<float>()+(dodge?3.f:0.f);
                if(!clock.meleeResolved && frame>=lastContact){
                    clock.meleeResolved=true;
                    if(inLine)clock.damage=receiveBlow(++contactSerial,BodyPart(clock.serial%4),clock.counter);
                }
            }
            if(frame>=move.at("recoveryFrames")[1].get<float>()){
                clock.seconds=-1;clock.rest=cadence::recovery(residentStage()>=2);
            }
        }
        advanceIncoming(dt,false);
    }
    void advanceIncoming(float dt,bool charted){
        auto& run=*dungeon;
        auto& clock=run.attack;
        const auto& room=run.layout.room();
        const auto chest=body({0,-.26f,0});
        for(auto it=clock.bolts.begin();it!=clock.bolts.end();){
            auto& b=*it;b.age+=dt;
            if(b.age<b.delay){++it;continue;}
            const Vec3 previous=b.position;
            const auto intended=b.from+(b.to-b.from)*std::min(1.f,(b.age-b.delay)/b.duration);
            const float clear=room.traversableFraction(previous,intended);
            const Vec3 next=previous+(intended-previous)*clear;
            // Compare both tracked bodies at the same instants as the visible bolt.
            const float start=dt>0?std::clamp(1.f-(b.age-b.delay)/dt,0.f,1.f):0.f;
            const float finish=dt>0?std::clamp(1.f-(b.age-b.delay-b.duration)/dt,start,1.f):1.f;
            const float end=start+(finish-start)*clear;
            bool ended=false;
            if(clear>0){
                for(int h=0;h<2;++h){
                    auto& g=grip[h];
                    if(!hands[h] || player.weapon(h).empty() || !g.spring.initialized() || !supportReady(h) || g.drag || open)continue;
                    const auto& contacts=profile(h).at("contacts");
                    if(g.blade){
                        const float radius=contacts.at("strikeFace").at("radius");
                        const auto hit=g.spin.winding?g.spin.intercept(previous,next,b.radius):
                            boltContact(previous,next,b.radius,g.previousBlade.toward(*g.blade,start),
                                        g.previousBlade.toward(*g.blade,end),radius);
                        if(!hit)continue;
                        const auto contact=*hit;
                        const AttackDynamics intercepted{length(b.to-b.from)/b.duration,b.power,b.duration};
                        inv.abrade(inv.at(Place::Hand,h),1);
                        const auto token=target->deflectBolt(b.contact,h,g.cutting && b.marked);
                        if(charted)rhythmGrade(rhythm::Action::Block,player.weapon(h),contact);
                        flash(true,"player_parry",contact,g.blade->tip-(g.blade->left+g.blade->right)*.5f,intercepted);
                        g.clip=token?"counter":"guard_impact";g.clipTime=0;
                        combat("weapons",player.weapon(h),token?"counter":"guard",contact);
                        if(token){
                            const auto& stats=profiles.at("projectiles").at("return");
                            bolts.push_back({contact,iron::unit(weakpointCenter()-contact)*stats.at("speedMps").get<float>(),
                                stats.at("maxRangeM"),stats.at("radiusM"),token,player.weapon(h),true,
                                damageType(balance.weapon(player.weapon(h)).at("actions").at("counter").at("damageType")),
                                {stats.at("speedMps"),balance.weapon(player.weapon(h)).at("actions").at("counter").at("power"),
                                 stats.at("maxRangeM").get<float>()/stats.at("speedMps").get<float>()}});
                            hint("RETURN");
                        }else hint("BLOCK");
                        ended=true;break;
                    }
                    if(inv.items().at(inv.at(Place::Hand,h)).breechOpen || !b.marked || !contacts.contains("interceptDisk") || target->charged(h))continue;
                    const auto& disk=contacts.at("interceptDisk");
                    if(!g.disk || !g.previousDisk)continue;
                    const auto centre=*g.disk;
                    const auto normal=g.spring.direction(vec(disk.at("center")),vec(disk.at("normal")));
                    const float angle=profiles.at("actionSets").at("ranged").at("incomingFaceMaxAngleDeg");
                    if(dot(normal,iron::unit(b.from-b.to))<std::cos(angle*iron::pi/180) ||
                       !touches({},previous-(*g.previousDisk+(centre-*g.previousDisk)*start),
                                next-(*g.previousDisk+(centre-*g.previousDisk)*end),b.radius+disk.at("radius").get<float>()))continue;
                    double returnWindow=0;
                    if(charted && threatBeat>=0){
                        const auto reply=threatAction==rhythm::Action::Intercept?threatBeat+2:threatBeat;
                        const auto speed=profiles.at("projectiles").at("return").at("speedMps").get<float>();
                        // The returned bolt resolves on contact. Keep the charge
                        // valid through the late hit window and its flight.
                        returnWindow=rhythmClock.secondsTo(reply)+.125+length(targetCenter()-centre)/speed+.15;
                    }
                    target->receive(b.contact,BodyPart::Arms,b.counter?"counter":"attack",Defence::Catch,h,true,nullptr,charted,returnWindow);
                    if(target->charged(h)){
                        if(charted)rhythmGrade(rhythm::Action::Intercept,player.weapon(h),centre);
                        const auto caught=inv.at(Place::Hand,h);
                        const int priorIndex=inv.items().at(caught).cylinderIndex;
                        inv.insertRound(caught,Ammo::Plain);
                        if(inv.cock(caught) && inv.items().at(caught).cylinderIndex!=priorIndex &&
                           profile(h).at("contacts").contains("cylinderOpenSide"))g.indexAnimation=0;
                        grip[h].cock={};grip[h].reload={};grip[h].cooldown=0;grip[h].release=-1;
                        flash(true,"player_catch",centre,b.from-b.to,{length(b.to-b.from)/b.duration,b.power,b.duration});
                        g.clip="intercept";g.clipTime=0;
                        combat("weapons",player.weapon(h),"intercept",centre);hint("AIM RETURN");ended=true;break;
                    }
                }
            }
            const auto oldChest=chest-bodyDelta;
            if(!ended && clear>0 && touches({},previous-(oldChest+bodyDelta*start),next-(oldChest+bodyDelta*end),.13f+b.radius)){
                receiveBlow(b.contact,BodyPart::Body,b.counter);
                ended=true;
            }
            b.position=next;
            if(ended || clear<.99999f || b.age>=b.delay+b.duration)it=clock.bolts.erase(it);else ++it;
        }
    }
    void impact(const std::string& weapon,Vec3 contact,const HitResult& result,bool precision,AttackDynamics fx={}){
        if(!result.healthLoss && !result.guardLoss)return;
        hitSignal=.2f;
        if(result.opened || precision)
            flash(false,result.opened?"stagger_break":"weakpoint_hit",contact,contact-motion.head.p,fx);

        if(dungeon)dungeon->awaitingApproach=false;
        if(dungeon && result.opened){
            districtBurst(contact);
            dungeon->yieldAttackTurn=true;
            dungeon->attack.interrupt();
        }
        if(dungeon && result.healthLoss){
            rememberWound();
            rupture(contact,iron::unit(contact-motion.head.p),dungeon->denizen.y,residentStage(),fx);
            if(target->health()==0)dungeon->attack.interrupt();
        }
        if(!weapon.empty() && !(rhythmEnabled && dungeon))combat("weapons",weapon,precision?"weakpoint":"hit",contact);
        if(target->health()==0)enemySound("death");
        else if(result.opened)enemySound("open");
        else if(result.healthLoss)enemySound("stagger",.65f);
    }
    MotionRoom room;
    Locomotion motion;
    std::unique_ptr<Encounter> target,partnerTarget;
    std::unique_ptr<DungeonRun> dungeon;
    uint64_t meshSerial=0;
    WorldMesh mappedFeatures;
    std::filesystem::path assetsRoot;
    Vec3 targetCenter()const{return dungeon?dungeon->enemyCenter():practiceCenter;}
    Vec3 weakpointCenter()const{
        if(!dungeon)return practiceCenter;
        const auto& r=*dungeon;
        if(r.mimic.active>=0)return r.enemyCenter()+Vec3{0,.06f,0};
        if(r.isDouble())return hands::apply({r.denizen,iron::angles(r.enemyYaw)},
            {0,avatar.skeleton().eyeHeight-.15f,.12f});
        if(const auto* model=psxEnemy(r.residentKey())){
            const auto frame=psxFrame(*model,residentStage(),r.attack.seconds,target->staggerSeconds());
            if(const auto tag=model->tag("tag_weakpoint",frame))return hands::apply(psxPose(r.denizen,r.enemyYaw),*tag*psxScale(*model));
        }
        return r.motion.socket(r.enemyAsset(),{r.denizen,iron::angles(r.enemyYaw)},
            residentStage(),r.attack.seconds,r.attack.counter,"weakpoint",1.f,r.phase,r.gait,target->staggerSeconds());
    }
    bool hasTarget()const{return !dungeon || dungeon->enemyPresent();}
    runes::Caster runeCaster;
    SceneBatches meshes;
    std::array<Grip,2> grip;
    std::array<std::optional<Pose>,2> hands;
    std::vector<Bolt> bolts;
    std::map<uint64_t,float> falling;
    Pose pack;
    bool mountedLampLit=true;
    std::array<std::optional<Pose>,2> carryGrips;
    std::array<bool,2> shoulderInside{},practiceBurning{true,true};
    std::array<bool,2>& switches(){return dungeon?dungeon->burning:practiceBurning;}
    struct Dose {uint64_t item=0;bool outsideMouth=false;float opening=0;};
    std::array<Dose,2> doses{};
    std::string useMessage;
    float messageTime=0;
    bool menuReady=false,floorAnnouncement=false;
    void hint(std::string text,bool announceFloor=false){
        useMessage=std::move(text);messageTime=2.f;floorAnnouncement=announceFloor;
    }
    Pose upright(Vec3 p)const{
        const auto frame=combatMotion.map(Pose{}).q;
        const auto toward=rotate(hands::inverse(frame),motion.head.p-p);
        const float yaw=std::hypot(toward.x,toward.z)>.14f?std::atan2(toward.x,toward.z):torsoYaw;
        return {p,iron::compose(frame,iron::angles(yaw))};
    }
    Pose heldProp(int h,const std::string& key)const{
        Pose pose=carryGrips[h].value_or(*hands[h]);
        if(key=="pilgrim_lantern"){
            // Suspend the body below the bail. The front shutter follows hand yaw.
            auto ray=rotate(hands[h]->q,{0,0,-1});
            pose.q=iron::angles(std::hypot(ray.x,ray.z)>.1f?std::atan2(-ray.x,-ray.z):torsoYaw);
            pose.p.y-=.212f;
        }else{
            const auto& definition=inv.definition(key);
            const auto center=definition.kind==Kind::Item?art.centre(definition.asset):Vec3{};
            pose.p=hands::apply(pose,Vec3{0,.028f,-.012f}-center);
        }
        return pose;
    }
    bool open=false,paused=false,menuHeld=false,muted=false;
    int volume=100;
    PauseMenu pauseMenu;
    ChainedSpellbook spellbook;
    float readingTime=0;
    bool deathMenu=false;
    std::optional<LampKind> starterLamp=LampKind::WatchBeam;
    MenuAction pendingMenu=MenuAction::None;
    std::optional<int> requestedFloor;
    int packHand=-1,mark=0;
    float psxPackUnfold=0;
    int obscuredPackHand=-1;float reacquirePack=0;
    bool motionContinuous=false;
    float walked=0;
    float torsoYaw=0,metabolic=0,errorSignal=0,hitSignal=0;
    std::string counterWeapon;
    explicit State(const std::filesystem::path& root):balance(root),player(balance),inv(root,player),avatar(root),art(root),weaponMotion(root),injuries(root),sprites(root),retroEffects(root),rhythmScore(root),rhythmClock(rhythmScore),
        profiles(Json::parse(std::ifstream(root/"combat/player-weapons.json"))),soundIndex(Json::parse(std::ifstream(root/"audio/combat/index.json"))),attacks(Json::parse(std::ifstream(root/"combat/attacks.json"))),target(std::make_unique<Encounter>(player,"warden")),assetsRoot(root) {
        auto give=[&](std::string key,Place place,int slot) {
            if (!inv.move(inv.spawn(key,{}),{place,slot})) throw std::runtime_error("Cannot place starter "+key);
        };
        give("sainted_sabre",Place::Hip,0); give("baroness_glass",Place::Hip,1);
        give("mercy_phial",Place::Pack,0); give("candle_novice/arms",Place::Pack,1);
        give("candle_novice/body",Place::Pack,2);
        give("cinder_cartridges",Place::Pack,4);

    }
    const DungeonMotion& motionFor(const DungeonRun& run,const std::string&,int)const {
        return run.motion;
    }
    iron::Quaternion bodyRotation()const{return iron::compose(combatMotion.map(Pose{}).q,iron::angles(torsoYaw));}
    Vec3 body(Vec3 p) const {return motion.head.p+rotate(bodyRotation(),p);}
    Vec3 shoulder(int h) const {return body({h?.19f:-.19f,-.14f,.11f});}
    Vec3 hip(int h) const {
        const float height=std::max(.12f,dungeon?dungeonHipHeight:motion.head.p.y-motion.offset.y);
        return body({h?.215f:-.215f,-std::min(.70f,height*.46f),.015f});
    }
    Vec3 cell(int i) const {
        constexpr int rows[]{0,2,4,1,3,5};
        return hands::apply(pack,{(i%4-1.5f)*.066f,.105f-rows[i/4]*.061f,.027f});
    }
    Pose sackPose() const {
        if(open)return pack;
        return {body({0,-.375f,.254f}),bodyRotation()};
    }
    Pose lanternHook() const {
        const auto sack=sackPose();
        return {hands::apply(sack,{.237f,.095f,-.064f}),sack.q};
    }
    Pose legacyBeltPocket(Ammo ammo)const{
        const float angle=(int(ammo)-2)*.44f;
        const auto q=bodyRotation();
        const auto waist=(hip(0)+hip(1))*.5f;
        return {waist+rotate(q,{.235f*std::sin(angle),.058f,-.205f*std::cos(angle)}),
                iron::compose(q,iron::angles(-angle))};
    }
    Pose beltPocket(Ammo ammo)const{
        const auto* model=psxPickup("bullet_pouch");
        if(!model)return legacyBeltPocket(ammo);
        const auto waist=legacyBeltPocket(Ammo::Cinder);
        const std::string tag="tag_slot_"+std::string(loadType(ammo).name);
        if(const auto slot=model->tag(tag)){
            // Pouch is centred and fitted to .35 m in the draw path. Keep the
            // existing interaction convention (.030 m above pocket origin).
            const auto local=(*slot-model->centre)*(.35f/model->extent)-Vec3{0,.030f,0};
            return {hands::apply(waist,local),waist.q};
        }
        return legacyBeltPocket(ammo);
    }
    std::optional<Ammo> pouchSlot(Vec3 hand)const{
        std::optional<Ammo> found;
        float nearest=.058f;
        for(size_t i=0;i<loads.size();++i){
            const float d=length(hand-hands::apply(beltPocket(Ammo(i)),{0,.030f,0}));
            if(d<nearest){nearest=d;found=Ammo(i);}
        }
        return found;
    }
    bool casketAtPouch(int h)const{
        const auto id=inv.at(Place::Hand,h);
        if(!id || !hands[h])return false;
        const auto ammo=boxLoad(inv.items().at(id).key);
        return ammo && pouchSlot(heldProp(h,inv.items().at(id).key).p)==ammo;
    }
    bool pourCasket(int h){
        if(!casketAtPouch(h))return false;
        if(inv.emptyCasket(h))foley("holster_seat",hands[h]->p,.7f);
        else hint("AMMO BELT FULL");
        grip[h].drag=false;return true;
    }
    Pose mountedLamp() const {
        auto pose=lanternHook();pose.p.y-=.212f;return pose;
    }
    uint64_t incenseCup(int hand)const{
        if(!hands[hand])return 0;
        const auto cone=inv.at(Place::Hand,hand);
        if(!cone || inv.items().at(cone).key!="incense_cone")return 0;
        auto atCup=[&](Pose lamp){return length(heldProp(hand,"incense_cone").p-
            hands::apply(lamp,{0,.175f,0}))<.092f;};
        const auto other=inv.at(Place::Hand,1-hand);
        if(other && hands[1-hand] && inv.items().at(other).key=="pilgrim_lantern" &&
           atCup(heldProp(1-hand,"pilgrim_lantern")))return other;
        const auto hook=inv.at(Place::LanternHook,0);
        return hook && atCup(mountedLamp())?hook:0;
    }
    bool offerIncense(int hand){
        const auto lamp=incenseCup(hand);
        if(!lamp)return false;
        if(inv.loadIncense(lamp,inv.at(Place::Hand,hand))){
            foley("holster_seat",hands[hand]->p,.6f);hint("INCENSE SEATED");
        }else hint("INCENSE ALREADY SEATED");
        grip[hand].drag=false;
        return true;
    }
    void incenseSmoke(WorldMesh& mesh,Vec3 origin)const{
        if(!dungeon || dungeon->layout.complete())return;
        const auto& room=dungeon->layout.room();
        const auto& gate=dungeon::DungeonLayout::blindEnd(room.index)?room.entry:room.exit;
        auto toward=gate.center-origin;
        toward.y=0;
        toward=iron::unit(toward,dungeon::DungeonLayout::blindEnd(room.index)?gate.forward*-1.f:gate.forward);
        const Vec3 cross{-toward.z,0,toward.x},up{0,1,0};
        auto curl=[&](float t){
            const float phase=t*9.f-float(std::fmod(dungeon->time,2.0*iron::pi/3.0))*3.f;
            return origin+up*(.12f*t+.008f*t*std::sin(phase))+toward*(.32f*t*t)+
                   cross*(.015f*t*std::sin(phase));
        };
        for(int i=0;i<14;++i){
            const float t=i/14.f,end=(i+1)/14.f;
            const auto a=curl(t),b=curl(end);
            const auto side=iron::unit(iron::cross(b-a,motion.head.p-a),cross);
            const auto left=side*(.0032f*(1-t)+.0009f),right=side*(.0032f*(1-end)+.0009f);
            const Vec3 ash{.44f,.35f,.27f};
            for(auto p:{a-left,b-right,b+right,a-left,b+right,a+left})mesh.push_back({p,ash,0,0,3});
        }
    }
    bool useLanternHook(int h,Vec3 p,bool canDraw) {
        if(length(p-lanternHook().p)>(open?.065f:.085f))return false;
        const auto held=inv.at(Place::Hand,h);
        const auto hanging=inv.at(Place::LanternHook,0);
        if(held){
            if(!inv.definition(inv.items().at(held).key).hasLanternBail)return false;
            if(hanging || !inv.move(held,{Place::LanternHook,0})){
                inventoryFeedback(false,Place::LanternHook,p);return true;
            }
            mountedLampLit=switches()[h];grip[h].drag=false;
            foley("holster_seat",p);return true;
        }
        if(!canDraw || !hanging)return false;
        if(inv.move(hanging,{Place::Hand,h})){
            switches()[h]=mountedLampLit;grip[h].drag=false;
            foley("holster_draw",p);
        }
        return true;
    }
    Vec3 handle() const {return hands::apply(pack,{0,.177f,0});}
    Vec3 doll(Vec3 p) const {return hands::apply(pack,{-.32f+p.x,.003f+p.y,.04f+p.z});}
    Vec3 armourSpot(int slot) const {
        constexpr Vec3 points[]={{0,.135f,0},{0,.052f,0},{-.075f,.030f,0},{0,-.076f,0}};
        return doll(points[slot]);
    }
    int bookHand=-1;
    std::optional<Pose> folio;
    Pose folioGrip{};
    // The closed folio sits beneath the sack's bottom edge, centred on it;
    // its face has the same outward orientation as the sack's front.
    Pose bookRest()const{return {hands::apply(pack,{0,-.330f,.040f}),pack.q};}
    Pose bookPose()const{return folio.value_or(bookRest());}
    void dockBook(){bookHand=-1;folio.reset();spellbook.close();}
    void moveBook(float){
        if(bookHand>=0 && hands[bookHand]){
            if(!folio)folio=bookRest();
            folio->p=hands::apply(*hands[bookHand],folioGrip.p);
            folio->q=iron::compose(hands[bookHand]->q,folioGrip.q);
        }else bookHand=-1;
    }
    Vec3 rack(int i) const {return doll({i?.097f:-.097f,-.077f,0});}
    bool overShoulder(Vec3 p) const {
        const auto local=rotate(hands::inverse(bodyRotation()),p-motion.head.p);
        const float x=std::abs(local.x);
        return local.z>-.035f && local.z<.54f && local.y>-.35f && local.y<.25f &&
            x<.46f && (x>.09f || local.z>.13f);
    }
    std::vector<Target> targets(bool ground,Vec3 hand) const {
        std::vector<Target> out;
        if (open) {
            for (int i=0;i<Inventory::maxSlots;++i)
                if (i<inv.capacity()||inv.at(Place::Pack,i)) out.push_back({{Place::Pack,i},cell(i),.041f});
            for(int i=0;i<4;++i) out.push_back({{Place::Worn,i},armourSpot(i),.044f});
            out.push_back({{Place::Worn,static_cast<int>(BodyPart::Arms)},doll({.075f,.030f,0}),.044f});
            for(int i=0;i<2;++i) out.push_back({{Place::Hip,i},rack(i),.043f});
        }
        for(int i=0;i<2;++i) out.push_back({{Place::Hip,i},hip(i),.105f});
        if (ground) for(const auto& [id,item]:inv.items())
            if(item.location.place==Place::Ground && (!dungeon || dungeon->inRoom(id))) {
                const auto& def=inv.definition(item.key);
                const auto* replacement=def.kind==Kind::Armour?psxWearable(def.asset):relic(item.key);
                auto contact=replacement?replacement->closestOnGround(item.location.position,hand):
                    art.closestOnGround(def.asset,item.location.position,def.kind!=Kind::Item,hand);
                out.push_back({item.location,contact,.12f,id});
            }
        return out;
    }
    std::optional<Target> nearest(Vec3 p,bool pickUp) const {
        std::optional<Target> best;
        float score=1;
        for (const auto& t:targets(pickUp,p)) {
            if (pickUp && t.location.place!=Place::Ground && !inv.at(t.location.place,t.location.slot)) continue;
            float d=length(t.p-p)/t.radius;
            if(d<score){best=t; score=d;}
        }
        return best;
    }
    std::optional<Target> placement(Vec3 p,uint64_t id) const {
        const auto& def=inv.definition(inv.items().at(id).key);
        auto exact=nearest(p,false);
        if(!open || !def.body || (exact && exact->location.place==Place::Pack))return exact;
        // Match the piece's body region before comparing against neighbouring
        // regions. Allow a full hand's width for the placement motion.
        constexpr float dressingReach=.11f;
        const int slot=int(*def.body);
        auto spot=armourSpot(slot);
        if(*def.body==BodyPart::Arms){
            const auto other=doll({.075f,.030f,0});
            if(length(p-other)<length(p-spot))spot=other;
        }
        if(length(p-spot)<=dressingReach)return Target{{Place::Worn,slot},spot,dressingReach};
        // Preserve the item in hand when the attempted slot rejects it.
        return exact;
    }
    // A short downward reach lets a tracked controller collect small floor
    // props before its tracking ring meets the player's real floor.
    std::optional<Target> floorReach(Pose hand)const{
        const auto aim=rotate(hand.q,{0,0,-1});
        if(aim.y>-.48f)return {};
        std::optional<Target> best;
        float bestDepth=.62f;
        for(const auto& t:targets(true,hand.p)){
            if(!t.groundId || inv.provisionFull(inv.items().at(t.groundId).key))continue;
            const auto ray=t.p-hand.p;
            const float depth=dot(ray,aim);
            if(depth<=0 || depth>bestDepth || length(ray-aim*depth)>.075f)continue;
            if(dungeon && !dungeon->layout.room().lineOfSight(hand.p,t.p))continue;
            best=t;bestDepth=depth;
        }
        return best;
    }
    void resetWeapon(int h) {
        auto& g=grip[h]; if(g.ticket) target->miss(g.ticket);
        g.thrown.reset();g.throwArmed=false;
        g.ticket=0; g.bracing=0;g.lostBrace=0;g.braceGrace=0; g.cylinderTouch.reset();g.flick={};g.pistolCock={};g.breechVisual=0;g.spinTime=0;g.indexAnimation=-1; g.disk.reset();g.previousDisk.reset();g.reload={}; g.cock={}; g.rifleLever={}; g.spin={}; g.blade.reset(); g.cutting=false; g.release=-1; g.cooldown=0; g.clip.clear();g.clipTime=0;g.spring.reset(); g.weapon=0;
    }
    void interrupt() {
        chainPerformance={};chainGrip={};
        runeCaster.reset();
        bookHand=-1;readingTime=0;
        runeTrail.reset();flashes.clear();roomEffects.clear();doses={};shoulderInside={};messageTime=0;obscuredPackHand=-1;reacquirePack=0;
        motion.interrupt(); motionContinuous=false;stride=0;enemyStride=0; packHand=-1;
        for(int h=0;h<2;++h){resetWeapon(h); grip[h].triggerArmed=false;grip[h].armed=false;grip[h].drag=false;grip[h].climb=false;}
    }
    void inventoryFeedback(bool success,Place destination,Vec3 p){
        if(!success){errorSignal=.38f;foley("inventory_full",p);return;}
        const char* cue=destination==Place::Hip?"holster_seat":destination==Place::Worn?"armour_equip":"stash";
        foley(cue,p);
    }
    struct GlassHit {int pane;Vec3 point;float distance;};
    std::optional<GlassHit> hitGlass(Vec3 from,Vec3 to)const{
        if(!dungeon)return {};
        const auto travel=to-from;
        std::optional<GlassHit> hit;
        for(const auto& pane:dungeon->art.panes)if(auto t=pane.intercept(from,to)){
            const auto at=from+travel*(*t);
            const float distance=length(at-from);
            if(hit && hit->distance<=distance)continue;
            if(!dungeon->layout.room().lineOfSight(from,at))continue;
            if(distance>.001f && spellRayLimit(dungeon->art.mesh,from,travel*(1.f/length(travel)),distance)<distance-.005f)continue;
            hit=GlassHit{pane.index,at,distance};
        }
        return hit;
    }
    void emergeDouble(bool exorcised){
        roomEffect("fx_doppelganger_shatter",dungeon->enemyCenter(),motion.head.p-dungeon->enemyCenter(),.62f,.60f);
        for(int h=0;h<2;++h)resetWeapon(h);
        target=std::make_unique<Encounter>(player,dungeon->actorId());
        if(exorcised){
            target->restoreHealth(std::max(1,target->maximumHealth()/3));
            rupture(dungeon->enemyCenter(),dungeon->denizen-motion.head.p,dungeon->denizen.y,2);
        }
        rememberWound();
        enemySound(exorcised?"stagger":"alert");
        hint(exorcised?"THE SILVER BURNS":"THE SILVER STEPS THROUGH");
    }
    void shatterGlass(GlassHit hit,bool witchlight=false){
        auto& run=*dungeon;
        auto& mask=run.brokenGlass[run.layout.index()];
        if(mask&(1u<<hit.pane))return;
        const bool wakes=hit.pane==0 && run.awakenMirror(0,motion.head,true);
        mask|=1u<<hit.pane;
        run.refreshArt();++meshSerial;
        flash(false,"intercept_spark",hit.point);
        emit(wakes?sfx::enemy("doppelganger_mirror_strike"):"audio/combat/enemy/glass-hit.wav",hit.point,.85f,SoundPriority::Normal);
        if(wakes)emergeDouble(witchlight);
    }
    void studyInscription(float dt){
        const auto& mount=dungeon->art.inscription;
        if(open || !mount){readingTime=0;return;}
        const auto spell=RuneSpell(inscription::working(dungeon->seed,dungeon->layout.room().level));
        if(player.champion.knowsRune(spell))return;
        const auto sight=mount->center-motion.head.p;
        if(length(sight)>1.8f || dot(sight,mount->inward)>-.05f ||
           dot(iron::unit(sight),rotate(motion.head.q,{0,0,-1}))<.93f ||
           !dungeon->layout.room().lineOfSight(motion.head.p,mount->center)){
            readingTime=0;return;
        }
        readingTime+=dt;
        if(readingTime>=1.f){
            player.champion.learnRune(spell);readingTime=0;
            hint("COPIED TO GRIMOIRE");
        }
    }
    bool liveRhythmFlank(size_t slot)const{
        const auto& flank=rhythmFlanks[slot];
        return rhythmEnabled && dungeon && flank.foe && flank.foe->health()>0;
    }
    Vec3 rhythmFlankCenter(size_t slot)const{
        const auto& flank=rhythmFlanks[slot];
        return flank.foot+Vec3{0,.56f*art.height(flank.asset),0};
    }
    void castRuneSpell(const runes::Cast& cast){
        const auto [spell,power,hand,origin,ray,release,timedStrokes]=cast;
        const int index=static_cast<int>(spell);
        if(hand<0 || hand>1 || (!release && !hands[hand]) || index<0 || index>=8 ||
           !hands::usablePosition(origin) || !hands::usablePosition(ray) || length(ray)<.001f)return;
        if(!release){
            const auto result=player.champion.prepareRune(spell,power);
            if(result==CastResult::Cast){
                runeCaster.approve(cast);
                emit(sfx::combat("contact_cast_rune"),origin,.42f,SoundPriority::Normal);
                if(timedStrokes>0){
                    player.champion.train(Champion::runeSchool(spell).skill,4*timedStrokes);showBeatBonus(4*timedStrokes);
                }
            }
            if(result==CastResult::InsufficientMana)hint("NEED MORE MANA");
            if(result==CastResult::Fizzled){
                hint("THE WORD FALTERS");
                errorSignal=.28f;
                foley("inventory_full",origin,.32f);
            }
            return;
        }
        player.champion.applyRune(spell,power);
        auto direction=iron::unit(ray);
        flash(true,"player_cast",origin,direction,{8.f,6.f+5.f*power,.20f+.06f*power});
        emit(sfx::combat("relic_cast"),origin,.42f,SoundPriority::Normal);
        static constexpr const char* names[]{"WITCHLIGHT","CINDER LANCE","VENOM NEEDLE","ARCANE HAMMER",
            "QUENCHED","VENOM PURGED","FLESH KNIT","SECOND WIND"};
        hint(names[index]);
        if(index<1 || index>3)return;
        float range=(spell==RuneSpell::ArcaneHammer?2.f:4.f)+.5f*power;
        if(dungeon){
            const auto& room=dungeon->layout.room();
            // A hand poked through a jamb cannot cast from the other side.
            if(!room.lineOfSight(motion.head.p,origin))return;
            WorldMesh obstacles;
            traversal_art::drawObstacle(obstacles,room.obstacle);
            drawFoldDoors(dungeon->art,motion.head.p,obstacles);
            const auto handReach=origin-motion.head.p;
            const auto handDistance=length(handReach);
            if(handDistance>.001f){
                const auto axis=handReach*(1.f/handDistance);
                if(spellRayLimit(dungeon->art.mesh,motion.head.p,axis,handDistance)<handDistance-.002f ||
                   spellRayLimit(obstacles,motion.head.p,axis,handDistance)<handDistance-.002f)return;
            }
            range*=room.traversableFraction(origin,origin+direction*range);
            range=spellRayLimit(dungeon->art.mesh,origin,direction,range);
            range=spellRayLimit(obstacles,origin,direction,range);
        }
        const auto pane=hitGlass(origin,origin+direction*(range+.001f));
        if(pane)range=std::min(range,pane->distance);
        const float width=spell==RuneSpell::ArcaneHammer?.19f:.055f;
        bool other=false,weak=false,found=false;
        auto testBody=[&](bool partner){
            const auto& foe=partner?*partnerTarget:*target;
            if(!foe.health())return;
            const auto centre=partner?*dungeon->partner+Vec3{0,.56f*art.height(dungeon->enemyAsset(true)),0}:targetCenter();
            auto socket=weakpointCenter();
            if(partner){
                const auto& run=*dungeon;
                const int stage=injuryStage(foe.health(),foe.maximumHealth());
                if(const auto* model=psxEnemy(run.residentKey(true))){
                    const float frame=psxFrame(*model,stage,-1,foe.staggerSeconds(),false);
                    socket=hands::apply(psxPose(*run.partner,run.partnerYaw),
                        model->tag("tag_weakpoint",frame).value_or(Vec3{0,.8f,0})*psxScale(*model,art.height(run.enemyAsset(true))));
                }else socket=motionFor(run,run.enemyAsset(true),stage).socket(run.enemyAsset(true),
                    {*run.partner,iron::angles(run.partnerYaw)},stage,0,false,"weakpoint");
            }
            const auto body=spellRaySphere(origin,direction,centre,.28f+width,range);
            const auto mark=foe.exposed()?spellRaySphere(origin,direction,socket,.12f+width,range):std::nullopt;
            if(!body && !mark)return;
            range=std::min(body.value_or(range),mark.value_or(range));
            found=true;other=partner;weak=mark.has_value();
        };
        if(hasTarget())testBody(false);
        if(dungeon && dungeon->partner && partnerTarget)testBody(true);
        std::optional<size_t> flankHit;
        for(size_t i=0;i<rhythmFlanks.size();++i)if(liveRhythmFlank(i)){
            if(auto distance=spellRaySphere(origin,direction,rhythmFlankCenter(i),.28f+width,range)){
                range=*distance;flankHit=i;found=true;weak=false;
            }
        }
        const auto end=origin+direction*range;
        const auto element=spell==RuneSpell::CinderLance?DamageType::Fire:
            spell==RuneSpell::VenomNeedle?DamageType::Poison:DamageType::Magic;
        runeTrail=RuneTrail{origin,end,element,0,std::clamp(range/15.f,.06f,.30f),
            {range/std::clamp(range/15.f,.06f,.30f),6.f+5.f*power,std::clamp(range/15.f,.06f,.30f)}};
        flash(true,spell==RuneSpell::ArcaneHammer?"player_blunt":"player_point",end,direction,runeTrail->dynamics);
        if(!found){if(pane)shatterGlass(*pane);return;}
        auto& foe=flankHit?*rhythmFlanks[*flankHit].foe:other?*partnerTarget:*target;
        const auto hit=foe.spellImpact(spell,power,weak);
        if(hit.healthLoss || hit.guardLoss)
            emit(sfx::combat(spell==RuneSpell::ArcaneHammer?"contact_blunt_stagger":"contact_point_weakpoint"),
                 end,.8f,SoundPriority::Normal);
        if(rhythmEnabled && dungeon && rhythmClock.onBeat() && (hit.healthLoss || hit.guardLoss)){
            player.champion.train(Champion::runeSchool(spell).skill,1);showBeatBonus(1);
        }
        if(flankHit){
            if(hit.healthLoss || hit.guardLoss)hurtRhythmFlank(*flankHit,end,hit,runeTrail->dynamics);
        }else if(!other){
            if(hit.opened && foe.counterOpening()){
                for(int h:{0,1})if(!player.weapon(h).empty() && balance.weapon(player.weapon(h)).contains("counterMarks")){
                    counterWeapon=player.weapon(h);mark=0;break;
                }
            }
            impact("",end,hit,weak,runeTrail->dynamics);
        }else{
            rememberWound(true);
            rupture(end,direction,dungeon->partner->y,injuryStage(foe.health(),foe.maximumHealth()),runeTrail->dynamics);
            combat("enemies",dungeon->actorId(true),foe.health()?"stagger":"death",end,1,false,
                   psxEnemyId(dungeon->residentKey(true)));
            if(!foe.health())dropResidentLoot(true);
        }
    }
    std::optional<Vec3> chainPoint(int slot)const{
        if(!slot){
            if(hasTarget() && target->health())return targetCenter();
        }else if(liveRhythmFlank(slot-1))return rhythmFlankCenter(slot-1);
        return {};
    }
    bool chainReady()const{
        return nocteState.mode==nocte::Mode::Chain && dungeon && !paused && !open &&
               rhythmClock.engaged() && combatMotion.active();
    }
    int chainAim(int h)const{
        if(!hands[h])return -1;
        const auto origin=hands[h]->p,ray=rotate(hands[h]->q,{0,0,-1});
        float range=8.f;
        int slot=-1;
        for(int i=0;i<3;++i)if(auto p=chainPoint(i)){
            if(!dungeon->layout.room().lineOfSight(origin,*p))continue;
            if(auto t=spellRaySphere(origin,ray,*p,.32f,range)){slot=i;range=*t;}
        }
        return slot;
    }
    bool spendChain(int h){
        if(!chainReady() || chainPerformance.active() ||
           nocteState.links<nocte::ChainPhrase::threshold(rhythmClock.noctePhase()) ||
           (player.weapon(0).empty() && player.weapon(1).empty()) || !rhythmClock.onBeat())return false;
        const int slot=chainAim(h);
        if(slot<0)return false;
        const auto beat=rhythmClock.beatIndex()+(rhythmClock.untilBeat() < std::abs(rhythmClock.secondsTo(rhythmClock.beatIndex())));
        chainPerformance.begin(dungeon->residentKey(),h,std::exchange(nocteState.links,0),beat,slot);
        hint("POINT TO MARK");return true;
    }
    void tickChain(float dt){
        auto& phrase=chainPerformance;
        if(!phrase.active())return;
        if(!chainReady() || dungeon->residentKey()!=phrase.room){phrase={};return;}
        const auto beat=rhythmClock.beatIndex();
        const float period=std::max(.05f,float(rhythmClock.period()));
        const float elapsed=std::max(0.f,float(-rhythmClock.secondsTo(phrase.start))/period);
        phrase.advanceRate(dt,elapsed,float(rhythmClock.secondsTo(phrase.start+phrase.length)));
        if(beat<=phrase.start){phrase.tag(chainAim(phrase.hand));return;}
        if(!phrase.steps && rhythmClock.noctePhase()==2){
            for(int i=0;i<3;++i)if(auto p=chainPoint(i);p && dungeon->layout.room().lineOfSight(motion.head.p,*p) &&
                std::find(phrase.tags.begin(),phrase.tags.begin()+phrase.tagCount,i)==phrase.tags.begin()+phrase.tagCount){
                nocteState.links=std::min(6,nocteState.links+phrase.length);phrase={};hint("MARK EVERY FOE");return;
            }
        }
        if(beat<phrase.start+phrase.steps+1)return;
        // A tracking interruption must never dump several missed strikes at once.
        if(beat>phrase.start+phrase.steps+1){phrase={};return;}
        const bool last=phrase.steps+1==phrase.length;
        int hand=(phrase.hand+phrase.steps)%2;
        if(player.weapon(hand).empty())hand=1-hand;
        for(int i=0;i<phrase.tagCount;++i){
            const int slot=phrase.tags[(phrase.steps+i)%phrase.tagCount];
            auto p=chainPoint(slot);
            if(!p || !dungeon->layout.room().lineOfSight(motion.head.p,*p))continue;
            auto& foe=slot?*rhythmFlanks[slot-1].foe:*target;
            const auto hit=foe.chainImpact(hand,last);
            if(!hit.healthLoss)break;
            const auto from=hands[hand]?hands[hand]->p:motion.head.p;
            const auto dir=iron::unit(*p-from);
            AttackDynamics fx{6.f,last?20.f:10.f,.18f};
            flash(true,last?"player_blunt":"player_point",*p,dir,fx);
            if(slot)hurtRhythmFlank(slot-1,*p,hit,fx);
            else impact(player.weapon(hand),*p,hit,false,fx);
            emit(sfx::combat(last?"contact_blunt_stagger":"contact_point_weakpoint"),*p,.8f,SoundPriority::Foreground);
            break;
        }
        ++phrase.steps;
        if(last){hint("CHAIN FINISHER");phrase={};}
    }
    void drawChainMarks(WorldMesh& cue)const{
        if(!chainReady())return;
        const auto& phrase=chainPerformance;
        if(!phrase.active() && nocteState.links<nocte::ChainPhrase::threshold(rhythmClock.noctePhase()))return;
        const melee::Plane plane(motion.head);
        if(!phrase.active())melee::word(cue,melee::guideCenter(motion.head)+plane.up*.235f,plane,"AIM AND SQUEEZE ON BEAT",.0022f);
        for(int i=0;i<3;++i)if(auto pos=chainPoint(i)){
            if(!dungeon->layout.room().lineOfSight(motion.head.p,*pos))continue;
            const bool marked=std::find(phrase.tags.begin(),phrase.tags.begin()+phrase.tagCount,i)!=phrase.tags.begin()+phrase.tagCount;
            const auto color=marked?chalk:ghost;
            const Vec3 r=plane.right*.072f,u=plane.up*.11f;
            const Vec3 corners[]={*pos+u,*pos+r,*pos-u,*pos-r};
            for(int j=0;j<4;++j)rod(cue,corners[j],corners[(j+1)%4],marked?.006f:.003f,color);
        }
    }
    void useRepairSupply(int h,bool patch){
        const auto kind=patch?Kind::Armour:Kind::Weapon;
        const auto other=inv.at(Place::Hand,1-h);
        const auto tool=inv.at(Place::Hand,h);
        const auto p=heldProp(h,inv.items().at(tool).key).p;
        uint64_t recipient=0;
        if(hands[1-h] && inv.repairable(other,kind)){
            const auto& g=grip[1-h];
            const bool againstBlade=g.blade && touches(p,(g.blade->left+g.blade->right)*.5f,g.blade->tip,.12f);
            if(length(p-hands[1-h]->p)<.19f || againstBlade)recipient=other;
        }
        if(!recipient){
            // A drawn sack occupies the offhand. Its doll and occupied pockets
            // therefore serve as physical repair targets alongside loose gear.
            float nearest=1.f;
            for(const auto& place:targets(true,p)){
                const auto id=place.groundId?place.groundId:inv.at(place.location.place,place.location.slot);
                if(!inv.repairable(id,kind))continue;
                const float d=length(p-place.p)/place.radius;
                if(d<nearest){nearest=d;recipient=id;}
            }
        }
        if(!recipient){hint(patch?"TOUCH PATCH TO ARMOUR":"TOUCH STONE TO MELEE WEAPON");return;}
        if(!inv.fieldRepair(h,recipient)){hint("ALREADY SOUND");return;}
        grip[h].drag=false;
        foley(patch?"armour_equip":"holster_seat",p,.72f);
        hint(patch?"SEAM MENDED":"EDGE HONED");
    }
    void activate(int h){
        if(bookHand==h){spellbook.turn(player.champion);return;}
        const auto held=inv.at(Place::Hand,h);
        if(!held)return;
        auto& g=grip[h];const auto p=hands[h]->p;
        const auto& def=inv.definition(inv.items().at(held).key);
        const auto& key=inv.items().at(held).key;
        if(def.kind==Kind::Item){
            if(key=="armour_patchwork" || key=="sharpening_stone"){useRepairSupply(h,key=="armour_patchwork");return;}
            if(boxLoad(key)){
                if(!pourCasket(h))hint("POUR INTO MATCHING BELT POCKET");
                return;
            }
            if(key=="incense_cone"){
                if(!offerIncense(h))hint("SEAT CONE IN LANTERN CUP");
                return;
            }
            if(auto kind=lampFor(key,inv.items().at(held).incensed)){
                switches()[h]=!switches()[h];
                const std::string lamp=*kind==LampKind::Tallow?"tallow":*kind==LampKind::BlueSalt?"salt":"watch";
                foley(lamp+(switches()[h]?"_on":"_off"),p);
            }else foley(itemCue(key,"pickup"),p,.65f);
            if(key=="mercy_phial" || key=="salt_purse"){
                doses[h]={held,false};
                hint(key=="mercy_phial" && player.champion.burning()?"TIP OVER CHEST TO DOUSE":"BRING TO MOUTH");
            }else if(key=="suture_spool"){
                auto& c=player.champion;
                for(auto part:{BodyPart::Arms,BodyPart::Body,BodyPart::Legs,BodyPart::Head})if(c.wounded(part)){
                    c.heal(part,1);hint("WOUND BOUND");return;
                }
                hint("NO OPEN WOUNDS");
            }else if(lampFor(key)){
                hint(switches()[h]?"LIGHT ON":"LIGHT OFF");
            }
            return;
        }
        if (def.kind!=Kind::Weapon || inv.items().at(held).carriedOnly || open || g.drag)return;
        if (profiles["weapons"].at(inv.items().at(held).key)["role"]=="ranged" && g.cooldown<=0) {
            if(Inventory::leverRifle(inv.items().at(held).key) && !inv.items().at(held).chambered){
                g.triggerArmed=false;foley("holster_draw",p,.23f);return;
            }
            if(g.cylinderTouch || g.spinTime>0 || inv.items().at(held).breechOpen || (def.pistol && std::abs(g.breechVisual-float(inv.items().at(held).breechOpen))>.01f) || (!inv.items().at(held).chambered && !target->charged(h))){
                foley("holster_draw",p,.23f);return;
            }
            if(!supportReady(h))return;
            const auto& actions=profile(h).at("actions");
            g.returning=target->charged(h);
            const auto& shot=actions.at(g.returning?"riposte":"fire");
            g.clip=g.returning?"riposte":"fire";g.clipTime=0;
            g.release=rhythmEnabled && dungeon?0.f:shot.at("releaseFrame").get<float>()/30;
            g.cooldown=profile(h).at("feed").at("spinCock").get<bool>()?.16f:shot.at("durationFrames").get<float>()/30;
        }
    }
    void loot(const std::string& key,Vec3 p){
        auto& run=*dungeon;
        auto floor=run.layout.room().closest(p);
        floor.y=run.layout.room().height(floor.x,floor.z)+.74f*motion.standingEyeHeight;
        const auto id=inv.spawn(key,floor);
        run.groundDrop(id,floor);
        run.deckCargo.erase(id);run.levitatingLoot.insert(id);
        inv.move(id,{Place::Ground,0,floor});
    }
    uint32_t lootRoll()const{
        uint32_t roll=dungeon->seed ^ (uint32_t(dungeon->layout.index()+1)*0x9e3779b9u);
        roll^=roll>>16;roll*=0x7feb352du;return roll^(roll>>15);
    }
    static const char* supplyDrop(uint32_t roll,const char* ordinary){
        return (roll>>8)%4==0?loads[(roll>>12)%loads.size()].casket:ordinary;
    }
    // Shared by ordinary chests and a defeated mimic; idempotent per chest.
    void resolveChest(bool second){
        if(!dungeon || !dungeon->art.chest || (second && !dungeon->art.secondChest))return;
        auto& run=*dungeon;
        auto& opened=second?run.openedSecondChests:run.openedChests;
        if(opened.contains(run.layout.index()))return;
        const auto mount=second?*run.art.secondChest:*run.art.chest;
        const auto roll=lootRoll()^(second?0x85ebca6bu:0u);
        const auto p=mount.latch+mount.inward*.38f;
        constexpr std::array supplies{"mercy_phial","salt_purse","suture_spool","incense_cone","armour_patchwork","sharpening_stone"};
        const bool armour=bool(lootRoll()&1u)!=second;
        loot(supplyDrop(roll,supplies[roll%supplies.size()]),p-mount.along*.21f);
        // A quarter of chests carry equipment in addition to their supply.
        if(((roll>>5)&3u)==0)loot(inv.chestEquipment(roll>>1,armour),p+mount.along*.21f);
        opened.insert(run.layout.index());
        if(rhythmEnabled)psxChestStart[MimicState::key(run.layout.index(),second)]=run.time;
        if(rhythmEnabled)psxChestStart[MimicState::key(run.layout.index(),second)]=run.time;
        run.refreshArt();++meshSerial;
        districtBurst(mount.latch);
        foley("pack_open",mount.latch);hint("CHEST OPEN");
    }
    // Returns true for a mimic chest, including one already queued behind a
    // living resident. Ordinary loot stays sealed until its mimic is defeated.
    bool wakeMimic(bool second,bool witchlight){
        if(!dungeon)return false;
        auto& run=*dungeon;const int room=run.layout.index();
        const auto& opened=second?run.openedSecondChests:run.openedChests;
        const int key=MimicState::key(room,second);
        if(opened.contains(room) || run.mimic.defeated.contains(key) || !mimicRoll(run.seed,room,second))return false;
        const bool first=run.mimic.awakened.insert(key).second;
        if(witchlight && run.mimic.witchlightHit.insert(key).second){
            if(run.mimic.active==key){
                target->restoreHealth(std::max(1,target->health()-target->maximumHealth()*2/3));
                run.mimic.health[key]=target->health();
            }else if(auto it=run.mimic.health.find(key);it!=run.mimic.health.end() && it->second>0){
                const int maximum=balance.enemy("reliquary_snail").at("health").get<int>();
                it->second=std::max(1,it->second-maximum*2/3);
            }else run.mimic.health[key]=-1;
        }
        if(first){
            const auto mount=second?run.art.secondChest:run.art.chest;
            if(mount)emit(sfx::enemy("mimic_creak_lure"),mount->latch,.8f,SoundPriority::Foreground);
            hint(witchlight?"THE CHEST BURNS":"THE CHEST STIRS");
        }
        return true;
    }
    void beginQueuedMimic(){
        if(!dungeon || dungeon->mimic.active>=0)return;
        auto& run=*dungeon;const int room=run.layout.index();
        if(rhythmEnabled && (liveRhythmFlank(0) || liveRhythmFlank(1)))return;
        if(run.inhabited && (target->health()>0 || (partnerTarget && partnerTarget->health()>0)))return;
        for(bool second:{false,true}){
            const int key=MimicState::key(room,second);
            if(!run.mimic.awakened.contains(key) || run.mimic.defeated.contains(key))continue;
            const auto mount=second?run.art.secondChest:run.art.chest;
            if(!mount)continue;
            roomEffect("fx_mimic_snap",mount->latch,mount->inward,.45f,.40f);
            run.mimic.active=key;run.inhabited=true;run.awaitingSpawn=false;run.awaitingApproach=false;
            run.refreshArt();++meshSerial;
            run.partner.reset();partnerTarget.reset();
            run.denizen=run.layout.room().closest(mount->latch+mount->inward*.40f);
            run.denizen.y=run.layout.room().height(run.denizen.x,run.denizen.z);
            run.enemyYaw=std::atan2(motion.head.p.x-run.denizen.x,motion.head.p.z-run.denizen.z);
            run.enemyHeight=.65f;run.bodyClearance=.60f;run.clearance=1.5f;
            run.previousPlayer=motion.head.p;run.patrolEntry=motion.head.p;run.patrolPost=run.denizen;
            run.awareness.lastSeen=motion.head.p;run.awareness.remembered=LightBehaviour::Pursue;run.awareness.memory=2;
            run.attack.interrupt();run.attack.rest=1.4f;
            for(int h=0;h<2;++h)resetWeapon(h);
            target=std::make_unique<Encounter>(player,run.actorId());
            if(auto it=run.mimic.health.find(key);it!=run.mimic.health.end()){
                const int hp=it->second<0?std::max(1,target->maximumHealth()/3):it->second;
                target->restoreHealth(hp);
            }
            rememberWound();enemySound("alert");hint("THE CHEST HAS TEETH");return;
        }
    }
    bool openChest(Vec3 hand){
        if(!dungeon || !dungeon->art.chest)return false;
        auto& run=*dungeon;
        const bool second=run.art.secondChest && length(hand-run.art.secondChest->latch)<length(hand-run.art.chest->latch);
        const auto mount=second?*run.art.secondChest:*run.art.chest;
        const auto& opened=second?run.openedSecondChests:run.openedChests;
        if(length(hand-mount.latch)>.16f || iron::dot(hand-mount.latch,mount.inward)<-.04f ||
           opened.contains(run.layout.index()))return false;
        if(wakeMimic(second,false))return true;
        resolveChest(second);
        return true;
    }
    bool useWorkroom(int h){
        if(!dungeon || open || !dungeon->art.service || inv.at(Place::Hand,h))return false;
        const auto site=*dungeon->art.service;
        const auto pos=hands[h]->p;
        if(site.kind==dungeon::Service::Dining){
            for(int serving=0;serving<2;++serving){
                if(length(pos-site.serving(serving==1))>.145f)continue;
                auto& used=dungeon->servedMeals[dungeon->layout.index()];
                if(used&(1u<<serving))return false;
                used|=1u<<serving;
                player.champion.nourish(serving==0?150:0,serving==1?160:0);
                dungeon->refreshArt();++meshSerial;
                foley("stash",pos,.5f);
                hint(serving==0?"BREAD EATEN":"WATER DRUNK");return true;
            }
            return false;
        }
        if(length(pos-site.tool())>.18f)return false;
        auto item=inv.at(Place::Hand,1-h);
        const bool smith=site.kind==dungeon::Service::Smithy;
        if(!item || !hands[1-h] || length(hands[1-h]->p-site.work())>.245f){
            hint(smith?"REST BLADE ON ANVIL":"REST ARMOUR UNDER NEEDLE");return true;
        }
        if(inv.repair(item,smith?Kind::Weapon:Kind::Armour)){
            foley(smith?"holster_seat":"armour_equip",site.work(),.85f);
            flash(false,smith?"intercept_spark":"stagger_break",site.work());
            hint(smith?"EDGE RESTORED":"SEAMS RESTORED");
        }else hint("NO REPAIR NEEDED HERE");
        return true;
    }
    void press(int h) {
        auto& g=grip[h]; auto p=hands[h]->p;
        if(g.thrown)return;
        auto held=inv.at(Place::Hand,h);
        if((open || folio) && !held && h!=packHand){
            const auto cover=bookPose();
            if(spellbook.grip(rotate(hands::inverse(cover.q),p-cover.p),player.champion,bookHand<0)){
                if(bookHand<0){
                    bookHand=h;
                    const auto invHand=hands::inverse(hands[h]->q);
                    folioGrip={rotate(invHand,cover.p-p),iron::compose(invHand,cover.q)};
                    emit(sfx::foley("item_register_book_pickup"),p,.35f,SoundPriority::Normal);
                }
                return;
            }
        }
        if(casketAtPouch(h) || incenseCup(h)){g.drag=true;return;}
        if(useLanternHook(h,p,true))return;
        if (held) {
            if ((inv.definition(inv.items().at(held).key).kind!=Kind::Weapon || inv.items().at(held).carriedOnly) && overShoulder(p)) {inventoryFeedback(inv.stash(held),Place::Pack,p); return;}
            auto to=placement(p,held);
            if (to) {
                inventoryFeedback(inv.move(held,to->location),to->location.place,p);
                return;
            }
            const auto& def=inv.definition(inv.items().at(held).key);
            if (open || def.kind!=Kind::Weapon || inv.items().at(held).carriedOnly) g.drag=true;
            else if(!def.twoHanded && !def.magazineCapacity)g.throwArmed=true;
            return;
        }
        if(useWorkroom(h) || (!open && openChest(p)))return;
        if(!open && inv.at(Place::Hand,1-h) && !player.weapon(1-h).empty() && !grip[1-h].drag){
            const auto& forwardGrip=profile(1-h).at("contacts").at("supportGrip");
            if(!forwardGrip.is_null() && grip[1-h].spring.initialized() &&
               length(grip[1-h].spring.point(vec(forwardGrip))-p)<.155f){
                g.bracing=inv.at(Place::Hand,1-h);return;
            }
        }
        if(open && packHand<0 && overShoulder(p)){
            open=false;obscuredPackHand=-1;foley("pack_close",p);return;
        }
        if ((!open && overShoulder(p)) || (open && packHand<0 && length(p-handle())<.068f)) {
            if (!open) {if(!folio)spellbook.close();foley("pack_open",p);open=true;pack.q=bodyRotation();}

            packHand=h;return;
        }
        auto t=nearest(p,true);
        if(t && t->groundId && inv.provisionFull(inv.items().at(t->groundId).key)){
            // A ration at the carry limit must not conceal another pickup.
            float best=.12f;
            for(const auto& nearby:targets(true,p)){
                const float d=length(nearby.p-p);
                if(nearby.groundId && d<best && !inv.provisionFull(inv.items().at(nearby.groundId).key)){
                    best=d;t=nearby;
                }
            }
        }
        if(!t)t=floorReach(*hands[h]);
        if(t) {
            auto loc=t->location;
            const auto id=t->groundId?t->groundId:inv.at(loc.place,loc.slot);
            if (id && (loc.place==Place::Ground?inv.pickUp(id,h):inv.move(id,{Place::Hand,h}))) {
                foley(loc.place==Place::Hip?"holster_draw":itemCue(inv.items().at(id).key,"pickup"),p);
                falling.erase(id);
                if(dungeon){dungeon->groundRooms.erase(id);dungeon->deckCargo.erase(id);dungeon->levitatingLoot.erase(id);}
                switches()[h]=true;
                // Hip draws latch the weapon. All inventory picks are held for drag and drop.
                g.drag=!(loc.place==Place::Hip && length(p-hip(loc.slot))<.105f);
            } else {
                errorSignal=.38f;foley("inventory_full",p);
                if(id && loc.place==Place::Ground && inv.provisionFull(inv.items().at(id).key))
                    hint(inv.items().at(id).key=="salt_purse"?"FOOD LIMIT REACHED":"PHIAL LIMIT REACHED");
            }
            return;
        }
        if (!dungeon && packHand!=h && room.canGrab(p)){g.climb=true;foley("climb",p);}
    }
    void release(int h) {
        auto& g=grip[h]; g.climb=false;g.bracing=0;g.throwArmed=false;
        if(g.thrown)return;
        Vec3 p=hands[h]->p;
        if(bookHand==h){
            if(open && folio && length(folio->p-bookRest().p)<.10f){folio.reset();spellbook.close();foley("stash",p,.35f);}
            bookHand=-1;return;
        }
        if(packHand==h){if(overShoulder(p)){open=false;foley("pack_close",p);}packHand=-1;return;}
        bool dragged=g.drag;g.drag=false;
        if(dragged && (pourCasket(h) || offerIncense(h) || useLanternHook(h,p,false)))return;
        auto id=inv.at(Place::Hand,h);
        if(!id) return;
        if(!dragged)return;
        if(overShoulder(p)){inventoryFeedback(inv.stash(id),Place::Pack,p);return;}
        if(auto to=placement(p,id)) {inventoryFeedback(inv.move(id,to->location),to->location.place,p);return;}
        if(length(p-body({0,-.26f,-.18f}))<.17f)return;
        if(dungeon){
            auto walk=dungeon->layout.room().closest(p);
            p.x=walk.x;p.z=walk.z;p.y=std::max(p.y,dungeon->layout.room().height(p.x,p.z));
            dungeon->groundDrop(id,p);
        }else{
        p.x=std::clamp(p.x,room.minX+.04f,room.maxX-.04f);
        p.z=std::clamp(p.z,room.minZ+.04f,room.maxZ-.04f);
        for(const auto& ledge:room.platforms) if(ledge.contains(p)) p.y=std::max(p.y,ledge.top);
        }
        inv.move(id,{Place::Ground,0,p}); falling[id]=0;
    }
    mutable std::map<std::string,Json> relicProfiles;
    const Json& profileFor(const std::string& key) const {
        const auto& original=profiles.at("weapons").at(key);
        const auto* model=relic(key);
        if(!model)return original;
        auto found=relicProfiles.find(key);
        if(found!=relicProfiles.end())return found->second;
        Json adapted=original;
        auto& contacts=adapted["contacts"];
        auto arr=[](Vec3 v){return Json::array({v.x,v.y,v.z});};
        const auto muzzle=model->tag("tag_muzzle").value_or(model->tip);
        if(adapted.at("role")=="ranged"){
            contacts["returnSocket"]["center"]=arr(muzzle);
            contacts["returnSocket"]["direction"]=Json::array({0,0,-1});
            contacts["interceptDisk"]["center"]=arr(muzzle*.55f);
            contacts["interceptDisk"]["normal"]=Json::array({0,0,-1});
            if(adapted.at("family")=="pistol"){
                auto cylinder=model->tag("tag_cylinder").value_or(model->centre);
                auto opened=model->tag("tag_cylinder",model->clipFrame("breech_open",1)).value_or(cylinder);
                const auto& mechanism=model->entry.at("mechanism");
                const float scale=mechanism.at("cylinder_scale");
                const float drumRadius=mechanism.at("drum_radius_m");
                // tag_cylinder is the drum centre; the authored rear bore
                // face extends behind the half-length cap in native +Z.
                contacts["cylinderFace"]=arr(cylinder+Vec3{0,0,(.024f+.0028f)*scale});
                contacts["cylinderPivot"]=arr(cylinder);
                contacts["cylinderOpenSide"]=(opened.x-cylinder.x)<0?-1:1;
                adapted["feed"]["chamberRadius"]=.61f*drumRadius;
            }else{
                const auto lever=model->tag("tag_lever").value_or(model->centre);
                const float scale=model->entry.at("mechanism").at("lever_scale");
                // The authored side bolt extends toward native +X from the
                // receiver; its height is the same as the muzzle tag.
                const Vec3 port{.032f*scale,muzzle.y,lever.z+.014f*scale};
                contacts["loadWindow"]=arr(port);
                contacts["glyphMount"]=arr(port+Vec3{0,.025f,0});
                contacts["leverGrip"]=arr(lever);
            }
        }else{
            contacts["strikeFace"]["center"]=arr(model->tip);
            contacts["strikeFace"]["normal"]=Json::array({1,0,0});
            const auto tip=model->tip;
            contacts["guardSegment"]=Json::array({arr(tip*.25f),arr(tip*.75f)});
        }
        if(!contacts.at("supportGrip").is_null())
            contacts["supportGrip"]=arr(model->tag("tag_support_grip").value_or(model->tip*.36f));
        return relicProfiles.emplace(key,std::move(adapted)).first->second;
    }
    bool mirrorRelicPistol(int hand,const std::string& key)const{
        return hand==0 && relic(key) && profiles.at("weapons").at(key).at("family")=="pistol";
    }
    static Vec3 mirrorLocal(Vec3 v,bool mirror){if(mirror)v.x=-v.x;return v;}
    const Json& profile(int h) const {
        const auto key=player.weapon(h);
        const auto& original=profileFor(key);
        if(!mirrorRelicPistol(h,key))return original;
        const auto cacheKey=key+"#left";
        if(auto it=relicProfiles.find(cacheKey);it!=relicProfiles.end())return it->second;
        Json reflected=original;
        auto& contacts=reflected["contacts"];
        for(const auto* name:{"cylinderFace","cylinderPivot","supportGrip"})
            if(contacts.contains(name) && contacts[name].is_array())contacts[name][0]=-contacts[name][0].get<float>();
        for(const auto* name:{"returnSocket","interceptDisk"}){
            auto& field=contacts[name];
            for(const auto* part:{"center","direction","normal"})
                if(field.contains(part) && field[part].is_array())field[part][0]=-field[part][0].get<float>();
        }
        if(contacts.contains("cylinderOpenSide"))contacts["cylinderOpenSide"]=-contacts["cylinderOpenSide"].get<int>();
        return relicProfiles.emplace(cacheKey,std::move(reflected)).first->second;
    }
    Vec3 cylinderTravel(const std::string& key,const Json& weapon,int hand,float fraction)const {
        if(const auto* model=relic(key)){
            const auto rest=model->tag("tag_cylinder");
            const auto moved=model->tag("tag_cylinder",model->clipFrame("breech_open",fraction));
            if(rest && moved)return mirrorLocal(*moved-*rest,mirrorRelicPistol(hand,key));
        }
        return weaponMotion.cylinderTravel(inv.definition(key).asset,pistolTravelHand(weapon,hand),fraction);
    }
    std::optional<std::pair<Vec3,Vec3>> support(int h) const {
        const auto& slot=profile(h).at("contacts").at("supportGrip");
        const auto& other=grip[1-h];
        if(slot.is_null() || !hands[1-h] || !other.pressed || !other.bracing ||
           other.bracing!=inv.at(Place::Hand,h) || inv.at(Place::Hand,1-h) || packHand==1-h || other.climb)return {};
        const auto local=vec(slot);
        return std::make_pair(local,hands[1-h]->p);
    }
    Pose weaponPose(int h)const{
        Pose pose=*hands[h];
        const auto& key=inv.items().at(inv.at(Place::Hand,h)).key;
        const auto& w=profiles.at("weapons").at(key);
        if(const auto* model=relic(key);model && model->entry.value("class",std::string{})=="sword"){
            // All six relic swords extend along -Z with their edges along Y.
            // Keep the shaft through the curled fingers (+Y of the controller)
            // and point the sabre's +Y cutting edge away from the wrist (-Z).
            const auto acrossFingers=hands::axisAngle({1,0,0},iron::pi*.5f);
            const auto edgeForward=hands::axisAngle({0,0,1},iron::pi);
            pose.q=iron::compose(pose.q,iron::compose(acrossFingers,edgeForward));
        }
        const char* rotation=h==0 && w.contains("leftGripRotation")?"leftGripRotation":"gripRotation";
        if(auto it=w.find(rotation);!relic(key) && it!=w.end())
            pose.q=iron::compose(pose.q,{(*it)[0],(*it)[1],(*it)[2],(*it)[3]});
        return pose;
    }
    bool supportReady(int h) const {return profile(h).at("contacts").at("supportGrip").is_null() || support(h).has_value();}
    // Default rear face of the authored cylinder in library/ranged.py, in grip space.
    static constexpr Vec3 defaultCylinderFace{0,.088f,.002f};
    static Vec3 pistolCylinderFace(const Json& weapon){
        const auto& contacts=weapon.at("contacts");
        return contacts.contains("cylinderFace")?vec(contacts.at("cylinderFace")):defaultCylinderFace;
    }
    static Vec3 pistolCylinderPivot(const Json& weapon){
        const auto& contacts=weapon.at("contacts");
        return contacts.contains("cylinderPivot")?vec(contacts.at("cylinderPivot")):Vec3{0,.088f,-.015f};
    }
    static int pistolTravelHand(const Json& weapon,int hand){
        // A model with an authored opening side must not mirror its mechanism
        // when moved between hands. Legacy models retain their old mirroring.
        return weapon.at("contacts").contains("cylinderOpenSide")?1:hand;
    }
    static float pistolChamberRadius(const Json& weapon,int capacity){
        if(capacity<=1)return 0.f;
        if(weapon.contains("feed") && weapon.at("feed").contains("chamberRadius"))
            return weapon.at("feed").at("chamberRadius").get<float>();
        return .017f;
    }
    float visibleCylinderIndex(const Item& item,const Grip& hand,const ItemDef& definition)const{
        if(hand.indexAnimation<0 || definition.magazineCapacity<=1)return float(item.cylinderIndex);
        const auto duration=weaponMotion.duration(definition.asset,"rearm");
        const float phase=duration>0?std::clamp(hand.indexAnimation/duration,0.f,1.f):1.f;
        return float((item.cylinderIndex+definition.magazineCapacity-1)%definition.magazineCapacity)+phase;
    }
    void applyPistolPose(WorldMesh& mesh,size_t start,const ItemDef& definition,const Json& profile,
                         std::string_view clip,float time,Vec3 offset,float travel,float index)const{
        const bool authored=profile.at("contacts").contains("cylinderOpenSide");
        weaponMotion.apply(mesh,start,definition.asset,std::string(clip),time,authored?Vec3{}:offset,
                           index,definition.magazineCapacity,pistolCylinderPivot(profile),
                           authored?travel:-1.f,authored?-1.f:1.f);
    }
    static Vec3 cartridgePinch(const hands::ArmPose& hand){
        return (hand.bones[hands::ThumbTip].pose.p+hand.bones[hands::IndexTip].pose.p)*.5f;
    }
    void drawHeldCartridge(Ammo ammo,const hands::ArmPose& hand,std::optional<iron::Quaternion> seating={}){
        const auto pinch=cartridgePinch(hand);
        const auto wrist=hand.bones[hands::Wrist].pose.q;
        const auto direction=hand.bones[hands::IndexTip].pose.p-hand.bones[hands::IndexDist].pose.p;
        const auto axis=iron::unit(direction,rotate(wrist,{0,1,0}));
        if(const auto* round=psxPickup("round_"+std::string(loadType(ammo).name))){
            // MD3 cartridges point along local +Y. Seat their noses along
            // the weapon's -Z axis when the pinch reaches the loading port.
            const auto q=seating
                ? iron::compose(*seating,hands::axisAngle({1,0,0},-iron::pi*.5f))
                : iron::compose(hands::align(rotate(wrist,{0,1,0}),axis),wrist);
            const auto anchor=round->tag("tag_grip").value_or(round->centre);
            round->place(relicGeometry,{pinch-rotate(q,anchor),q},0);
        }else drawPickupRound(ammo,{pinch,seating.value_or(wrist)});
    }
    static Vec3 legacyChamberOffset(float index,int capacity,float radius=.017f){
        if(capacity<=1 || radius<=0.f)return {0,0,.002f};
        const float angle=2*iron::pi*index/capacity;
        return {radius*std::sin(angle),-radius*std::cos(angle),.002f};
    }
    Vec3 breech(int h)const{
        const auto& w=profile(h);
        return w.at("family")=="pistol"?pistolCylinderFace(w):vec(w.at("contacts").at("interceptDisk").at("center"));
    }
    void reloadWeapon(int h,bool held,bool pressed,float dt,const hands::Input& loadingHand){
        const int other=1-h;
        auto& g=grip[h];auto& action=g.reload;
        const auto id=inv.at(Place::Hand,h);
        if(!id || !hands[h] || player.weapon(h).empty() || open || packHand>=0 ||
           g.drag || !g.spring.initialized() || profile(h).at("role")!="ranged"){
            action={};g.cock={};g.rifleLever={};g.flick={};g.pistolCock={};g.cylinderTouch.reset();return;
        }
        const auto& item=inv.items().at(id);
        const auto& weapon=profile(h);
        const bool pistol=weapon.at("family")=="pistol";
        // Sample while loaded and during firing so a single uninterrupted
        // motion cannot cock the next round after the release frame.
        const bool pitchFlick=pistol && g.pistolCock.sample(hands[h]->q,dt,0)!=0;
        if(g.release>=0){action={};g.cock={};g.rifleLever={};g.flick={};g.cylinderTouch.reset();return;}
        const auto& feed=weapon.at("feed");
        const int capacity=inv.definition(item.key).magazineCapacity;
        const auto& working=feed.at("working");
        const auto centre=g.spring.point(breech(h));
        // Loading is separate from cocking. A cartridge stays seated through
        // interruptions, holstering and saving, including a partial top-off.
        const bool free=hands[other] && !inv.at(Place::Hand,other) && !grip[other].pressed;
        const bool cylinder=inv.definition(item.key).pistol;
        const bool rifle=Inventory::leverRifle(item.key);
        if(rifle && g.rifleLever.sample(*hands[h],motion.head.p,dt,g.triggerPressed,item.chambered,support(h),g.displayed.q)){
            // The trigger press that requests a physical lever cycle must not
            // also release a newly chambered round. A fresh release/press fires.
            g.triggerArmed=false;
            if(inv.cycleStack(id))combat("weapons",player.weapon(h),"rearm",centre);
            g.cock={};
            return;
        }

        const auto& contacts=weapon.at("contacts");
        const float side=contacts.contains("cylinderOpenSide")?contacts.at("cylinderOpenSide").get<float>():(h==1?-1.f:1.f);
        const auto face=pistolCylinderFace(weapon);
        const float chRadius=pistolChamberRadius(weapon,capacity);
        const auto loadingPoint=rifle?g.spring.point(vec(weapon.at("contacts").at("loadWindow"))):
            cylinder?g.spring.point(face+cylinderTravel(item.key,weapon,h,item.breechOpen?1.f:0.f)):centre;
        // Grip is the cylinder lock. With it held, either sideways stroke
        // toggles the breech; an ordinary aiming turn leaves it alone.
        if(cylinder && g.armed && g.pressed && !chainGrip[h] && !chainPerformance.active() &&
           !g.cylinderTouch && action.stage==ReloadGesture::Empty){
            const auto relative=iron::compose(hands::inverse(motion.head.q),hands[h]->q);
            const int flick=g.flick.sample(relative,hands[h]->q,dt);
            if(flick){
                if(item.breechOpen)inv.closeFeed(id);
                else inv.openFeed(id);
                g.cock={};emit(sfx::combat("pistol_cylinder_flick"),centre,.8f,SoundPriority::Normal);
                return;
            }
        }else g.flick={};
        if(cylinder && !g.cylinderTouch && std::abs(g.breechVisual-float(item.breechOpen))>.01f)return;
        if(!free)g.cylinderTouch.reset();
        // The release frame can also contain the final tracked movement.
        // Measure it before dropping the existing contact.
        if(cylinder && free && (held || g.cylinderTouch) && action.stage==ReloadGesture::Empty){
            // Either the tracked grip or the thumb/index pinch can reach the
            // mechanism. This lets a fingertip operate the breech without
            // forcing the controller body through the weapon mesh.
            const auto hand=hands::solve(avatar.skeleton(),static_cast<hands::Side>(other),loadingHand,motion.head.p,bodyRotation());
            const auto pinch=cartridgePinch(hand);
            if(!g.cylinderTouch)g.cylinderUsesPinch=length(pinch-loadingPoint)<length(hands[other]->p-loadingPoint);
            const auto cursor=g.cylinderUsesPinch?pinch:hands[other]->p;
            const auto offset=rotate(hands::inverse(g.displayed.q),cursor-loadingPoint);
            if(pressed && length(offset)<.075f)g.cylinderTouch=offset;
            if(g.cylinderTouch){
                const auto delta=offset-*g.cylinderTouch;
                const bool authored=contacts.contains("cylinderOpenSide");
                const float actual=authored?std::abs(cylinderTravel(item.key,weapon,h,1.f).x):.065f;
                const float distance=actual>.001f?actual:.065f;
                g.cylinderTravel=std::clamp((item.breechOpen?1.f:0.f)+delta.x*side/distance,0.f,1.f);
                if(std::hypot(delta.y,delta.z)>.10f)g.cylinderTouch.reset();
                else if(delta.x*side*(item.breechOpen?-1.f:1.f)>=(authored?.97f:1.f)*distance){
                    if(item.breechOpen)inv.closeFeed(id);else inv.openFeed(id);
                    g.cylinderTouch.reset();g.flick={};g.cock={};
                    emit(sfx::combat("pistol_cylinder_flick"),centre,.8f,SoundPriority::Normal);
                }
                if(!held)g.cylinderTouch.reset();
                return;
            }
        }
        if(!free || !inv.loadAccessible(id,cylinder) || int(item.magazine.size())>=capacity)action={};
        else if(pressed){
            const auto slot=pouchSlot(hands[other]->p);
            if(slot || overShoulder(hands[other]->p)){
                const auto type=slot?slot:inv.shoulderLoad();
                if(type && inv.stock(*type)){
                    g.carriedRound=*type;action.stage=ReloadGesture::Carry;g.cock={};
                    foley("holster_draw",hands[other]->p,.65f);
                }
            }
        }
        if(action.stage!=ReloadGesture::Empty){
            const auto before=action.stage;
            const auto hand=hands::solve(avatar.skeleton(),static_cast<hands::Side>(other),loadingHand,motion.head.p,bodyRotation());
            const int slot=pistol::loadSlot(item.cylinderIndex,item.headAhead,int(item.magazine.size()),capacity);
            const bool topOrigin=contacts.contains("cylinderOpenSide");
            auto delta=topOrigin?pistol::rearOffset(visibleCylinderIndex(item,g,inv.definition(item.key)),slot,capacity,chRadius):legacyChamberOffset(float(slot),capacity,chRadius);
            if(cylinder){
                if(const auto* model=relic(item.key)){
                    const float angle=-2*iron::pi*float(slot)/capacity;
                    const float opening=g.cylinderTouch?g.cylinderTravel:g.breechVisual;
                    const float frame=model->clipFrame("breech_open",opening);
                    const auto base=model->cylinderBaseIndex(frame,item.cylinderIndex);
                    const auto turn=hands::axisAngle({0,0,-1},base*2*iron::pi/capacity);
                    delta=rotate(turn,model->tagDirection("tag_cylinder",frame,
                                              {-chRadius*std::cos(angle),chRadius*std::sin(angle),0}));
                    delta=mirrorLocal(delta,mirrorRelicPistol(h,item.key));
                }
            }
            const auto mouth=cylinder?loadingPoint+rotate(g.displayed.q,delta):loadingPoint;
            if(action.insert(held,cartridgePinch(hand)-mouth) && inv.seatFromPouch(id,g.carriedRound,cylinder)){
                foley("holster_seat",centre,.68f);
                if(rhythmEnabled && dungeon && combatMotion.active()){
                    const bool timed=rhythmClock.onBeat();
                    nocteState.reload(timed);
                    if(nocteState.mode==nocte::Mode::Fury)hint(timed?"ACTIVE RELOAD":"RELOAD OFF BEAT");
                }

            }else if(action.stage!=before && action.stage==ReloadGesture::Seat)foley("holster_draw",centre,.25f);
            if(action.stage!=ReloadGesture::Empty)return;
        }
        const bool stack=working=="pump" || working=="lever";
        if(!stack && (item.breechOpen || item.chambered || item.magazine.empty())){g.cock={};return;}
        // A one-way up OR down flick of roughly 22 degrees within .45 s
        // cocks a pistol. The detector requires .16 s quiet before rearming.
        bool ready=!rifle && !item.breechOpen && !item.chambered && !item.magazine.empty() &&
            (pistol?pitchFlick:
             (capacity>1 && g.cock.gunHand(*hands[h],motion.head.p,dt,feed.at("spinCock"))));
        const bool wristCock=ready;
        if(hands[other]){
            const bool pump=working=="pump",lever=working=="lever" && !rifle;
            const auto seat=pump?g.spring.point(vec(weapon.at("contacts").at("supportGrip"))):
                lever?hands::apply(g.displayed,{0,-.035f,.015f}):centre;
            const auto offset=rotate(hands::inverse(g.displayed.q),hands[other]->p-seat);
            if(!rifle && g.cock.work(offset,lever,pump,weapon.at("actions").at("rearm").at("pullM"))){
                if(stack){
                    inv.cycleStack(id);g.cock={};
                    g.cock.work(offset,lever,pump,weapon.at("actions").at("rearm").at("pullM"));
                    combat("weapons",player.weapon(h),"rearm",centre);
                    return;
                }
                ready=true;
            }
        }else g.cock.touching=false;
        const int previousCylinderIndex=item.cylinderIndex;
        if(ready && inv.cock(id)){
            g.cock={};
            if(pistol && item.cylinderIndex!=previousCylinderIndex && weapon.at("contacts").contains("cylinderOpenSide"))g.indexAnimation=0;
            if(wristCock && weapon.at("family")=="pistol")g.spinTime=.48f;
            g.clip="rearm";g.clipTime=0;
            combat("weapons",player.weapon(h),"rearm",centre);
            weaponFlash(weapon.at("actions").at("rearm"),"clip_frame",centre);

        }
    }
    void throwBlade(int h,uint64_t id,Vec3 tip,const Json& strike,float speed){
        constexpr float lifetime=.75f,range=4.5f;
        auto& g=grip[h];
        const auto key=player.weapon(h);
        const auto aim=rotate(hands[h]->q,{0,0,-1});
        const float velocity=std::clamp(speed*2.7f,8.f,12.f);
        const auto q=iron::compose(hands::align(rotate(g.displayed.q,iron::unit(tip,{0,0,-1})),aim),g.displayed.q);
        // Sweep from the grip so nearby targets and walls cannot be skipped.
        const auto start=hands[h]->p;
        if(g.ticket){target->miss(g.ticket);g.ticket=0;}
        const auto ticket=target->begin(h,"strike",Ammo::Plain,true,true);
        const auto element=damageType(strike.at("damageType"));
        const AttackDynamics flight{velocity,strike.at("power"),range/velocity};
        g.thrown=ThrownWeapon{id,{start,q},tip,lifetime};
        g.throwArmed=false;
        g.spring.reset();g.blade.reset();g.cutting=false;
        bolts.push_back({start,aim*velocity,range,.065f,ticket,key,false,element,flight});
        bolts.back().throwHand=h;
        bolts.back().rhythm=rhythmStamp();
        combat("weapons",key,"swing",start);
    }
    void weapon(int h,float dt) {
        auto& g=grip[h]; const auto id=inv.at(Place::Hand,h);
        if(id!=g.weapon){
            if(grip[1-h].bracing==g.weapon)grip[1-h].bracing=0;
            resetWeapon(h);g.weapon=id;
            if(id)g.breechVisual=inv.items().at(id).breechOpen?1.f:0.f;
        }
        if(g.thrown){
            if((g.thrown->seconds-=dt)>0)return;
            g.thrown.reset();
        }
        if(!hands[h] || player.weapon(h).empty()){g.spin={};return;}
        if(!paused && dt>0){
            const auto& item=inv.items().at(id);
            const float target=item.breechOpen?1.f:0.f;
            g.breechVisual+=std::clamp(target-g.breechVisual,-dt*4.f,dt*4.f);
            g.spinTime=std::max(0.f,g.spinTime-dt);
            if(g.indexAnimation>=0){
                g.indexAnimation+=dt;
                if(g.indexAnimation>=weaponClipDuration(item.key,"rearm"))g.indexAnimation=-1;
            }
        }
        if(!paused && !g.clip.empty()){
            g.clipTime+=dt;
            if(g.clipTime>weaponClipDuration(player.weapon(h),g.clip))g.clip.clear();
        }
        const Pose mounted=weaponPose(h);
        g.displayed=mounted;g.cutting=false;
        if(g.drag || open || paused){g.spin={};g.spring.reset(); g.blade.reset();g.disk.reset();g.previousDisk.reset(); if(g.ticket) target->miss(g.ticket);g.ticket=0;g.release=-1;return;}
        auto& w=profile(h); auto& contacts=w.at("contacts");
        const bool needsBrace=!contacts.at("supportGrip").is_null();
        auto secondary=support(h); bool ready=!needsBrace || secondary.has_value();
        if(grip[1-h].bracing && grip[1-h].bracing!=id)grip[1-h].bracing=0;
        g.cooldown=std::max(0.f,g.cooldown-dt);
        if(w.at("role")=="ranged") {
            const auto& socket=contacts.at("returnSocket");
            g.displayed=g.spring.step(dt,mounted,vec(socket.at("center")),
                                      inv.definition(player.weapon(h)).kg,secondary,springBodyDelta,dungeon?nullptr:&room,needsBrace,.22f).pose;
            const auto centre=g.spring.point(vec(contacts.at("interceptDisk").at("center")));
            g.previousDisk=g.disk && length(centre-*g.disk)<.50f?*g.disk:centre;
            g.disk=centre;
            if(g.release>=0 && (!ready || (g.release-=dt)<=0)) {
                g.release=-1;
                const bool returning=g.returning;
                const auto& magazine=inv.items().at(id).magazine;
                const auto ammo=!returning && !magazine.empty()?magazine.front():Ammo::Plain;
                auto token=ready && (returning || inv.items().at(id).chambered)?target->begin(h,returning?"riposte":"fire",ammo):0;
                if(token) {
                    if(!returning)inv.discharge(id);
                    g.cock={};

                    const auto shotPoint=g.spring.point(vec(socket.at("center")));
                    if(returning)combat("weapons",player.weapon(h),"riposte",shotPoint);
                    else{
                        constexpr const char* shots[]{"ammo_ball_shot","ammo_heavy_shot","ammo_cinder_shot","ammo_bile_shot","ammo_aether_shot"};
                        const auto family=w.at("family").get<std::string>();
                        const char* report=ammo==Ammo::Plain && family=="pistol"?"pistol_fire":
                                           ammo==Ammo::Plain && family=="rifle"?"rifle_fire":
                                           ammo==Ammo::Plain && family=="crossbow"?"crossbow_loose":shots[int(ammo)];
                        emit(sfx::combat(report),shotPoint,1.f,SoundPriority::Normal);
                    }
                    const auto& stats=profiles.at("projectiles").at(w.at("actions").at(returning?"riposte":"fire").at("projectile").get<std::string>());
                    const auto& shotAction=w.at("actions").at(returning?"riposte":"fire");
                    const float speed=stats.at("speedMps");
                    const float power=balance.weapon(player.weapon(h)).at("actions").at(returning?"riposte":"fire").at("power").get<float>()*(ammo==Ammo::Heavy?1.5f:1.f);
                    const AttackDynamics flight{speed,power,stats.at("maxRangeM").get<float>()/speed};
                    weaponFlash(shotAction,"clip_frame",g.spring.point(vec(socket.at("center"))),
                                g.spring.direction(vec(socket.at("center")),vec(socket.at("direction"))),
                                {speed,power,shotAction.at("durationFrames").get<float>()/30.f});
                    bolts.push_back({g.spring.point(vec(socket.at("center"))),
                        g.spring.direction(vec(socket.at("center")),vec(socket.at("direction")))*stats.at("speedMps").get<float>(),
                        stats.at("maxRangeM").get<float>(),stats.at("radiusM").get<float>(),token,player.weapon(h),returning,
                        damageType(loadType(ammo).element?std::string(loadType(ammo).element):balance.weapon(player.weapon(h)).at("actions").at(returning?"riposte":"fire").at("damageType").get<std::string>()),flight});
                    bolts.back().rhythm=rhythmStamp();
                    bolts.back().ammo=ammo;
                }
            }
            return;
        }
        auto& rules=profiles.at("actionSets").at("melee");
        auto& limits=rules.at("strokeThresholds").at(w.at("technique").at("stroke").get<std::string>());
        g.spring.minSpeed=limits.at("minSpeedMps");g.spring.minTravel=limits.at("minTravelM");
        const auto& face=contacts.at("strikeFace");
        const auto& stroke=w.at("technique").at("stroke");
        const bool thrustable=stroke=="point" || stroke=="long_point" || stroke=="edge" || stroke=="long_edge" || stroke=="knuckle";
        const auto& family=w.at("family");
        const float soundCompliance=family=="reliquary flail" || family=="braided scourge"?1.65f:1.f;
        // Long cuts build momentum over a longer lever. Point weapons keep
        // a firmer tip, while chipped steel increases flex for either style.
        const float reach=length(vec(face.at("center")));
        const float strokeLoad=stroke=="point" || stroke=="long_point"?1.15f:
            std::clamp(1.35f+.75f*reach+.90f*g.spring.minTravel,1.45f,2.85f);
        const float mass=inv.definition(player.weapon(h)).kg;
        const float strokeWeight=std::clamp((strokeLoad-1.f)*.60f+mass*.10f,0.f,1.25f);
        g.spring.idealTravel=.36f+.30f*strokeWeight;
        g.spring.idealSeconds=.18f+.17f*strokeWeight;
        const float compliance=soundCompliance*strokeLoad*(1.f+.018f*(100-player.bladeCondition(h)));
        auto swing=g.spring.step(dt,mounted,vec(face.at("center")),mass,
                                 secondary,springBodyDelta,dungeon?nullptr:&room,needsBrace,compliance,thrustable);
        g.displayed=swing.pose;
        const auto& segment=contacts.at("guardSegment");
        const BladeGuard blade{g.spring.point(vec(segment[0])),g.spring.point(vec(segment[1])),swing.to};
        // A spring reinitialisation reports a stationary tip. Start a new
        // sample there so a tracking jump cannot parry across the room.
        g.previousBlade=g.blade && swing.tracked?*g.blade:blade;
        g.blade=blade;
        if(needsBrace && secondary && swing.tracked){
            const auto trackingRotation=dungeon?trackedWorld(Pose{}).q:iron::Quaternion{};
            const bool sweep=g.spin.step(dt,mounted.p,secondary->second,motion.head,torsoYaw,reach,trackingRotation,combatMotion.map(Pose{}).q);
            if(g.spin.winding || sweep){
                if(g.ticket){target->miss(g.ticket);g.ticket=0;}
                g.cutting=false;
                if(sweep){
                    const auto& strike=balance.weapon(player.weapon(h)).at("actions").at("strike");
                    player.champion.spendStamina(std::min(player.champion.stamina.current,strike.at("stamina").get<int>()));
                    const auto center=motion.head.p;
                    auto pressure=[&](Encounter& foe,Vec3 position){
                        if(std::hypot(position.x-center.x,position.z-center.z)>reach+.38f ||
                           std::abs(position.y-center.y) > 1.45f ||
                           (dungeon && !dungeon->layout.room().lineOfSight(center,position)))return;
                        auto hit=foe.sweepGuard(h);
                        if(hit.guardLoss){
                            if(rhythmEnabled && dungeon){
                                const bool onBeat=rhythmClock.onBeat();
                                emitRhythmHit(rhythm::Action::Slash,onBeat,position);
                                if(onBeat){
                                    player.champion.train(practiceSkill(balance.weapon(player.weapon(h)).at("actions").at("strike")),1);
                                    showBeatBonus(1);
                                }
                            }
                            flash(false,hit.opened?"stagger_break":"intercept_spark",position,position-center,
                                  {g.spring.strokeSpeed(),strike.at("power"),g.spring.strokeSeconds()});
                            if(hit.opened && &foe==target.get()){
                                counterWeapon=player.weapon(h);mark=0;
                                if(dungeon)dungeon->attack.interrupt();
                            }
                        }
                    };
                    if(hasTarget())pressure(*target,targetCenter());
                    for(size_t i=0;i<rhythmFlanks.size();++i)if(liveRhythmFlank(i))
                        pressure(*rhythmFlanks[i].foe,rhythmFlankCenter(i));
                    if(dungeon && dungeon->partner && partnerTarget)pressure(*partnerTarget,*dungeon->partner+Vec3{0,1.f,0});
                    combat("weapons",player.weapon(h),"swing",mounted.p);
                }
                return;
            }
        }else g.spin={};
        g.cutting=ready && (swing.parrying || (swing.active && length(swing.to-swing.from)>.25f*dt));
        if(!ready || !swing.active) {if(g.ticket){emitRhythmMiss(false,swing.to); target->miss(g.ticket);} g.ticket=0;return;}
        if(swing.started && !needsBrace && g.pressed && g.throwArmed && !chainGrip[h] &&
           !chainPerformance.active()){
            throwBlade(h,id,vec(face.at("center")),balance.weapon(player.weapon(h)).at("actions").at("strike"),
                       g.spring.strokeSpeed());
            return;
        }
        if(auto glass=hitGlass(swing.from,swing.to)){
            if(g.ticket){target->miss(g.ticket);g.ticket=0;}
            inv.abrade(id,1);shatterGlass(*glass);g.spring.strikeRecoil(swing.to-swing.from,true);return;
        }
        const float force=balance.weapon(player.weapon(h)).at("actions").at(target->counterOpening()?"counter":"strike").at("power").get<float>();
        const AttackDynamics strokeFx{g.spring.strokeSpeed(),force*(1.f+.5f*swing.followThrough),g.spring.strokeSeconds()};
        if(swing.started) {
            if(g.ticket){emitRhythmMiss(false,swing.to); target->miss(g.ticket);}
            g.clip=target->exposed()?"counter":"strike";g.clipTime=0;
            g.ticket=target->begin(h,target->exposed()?"counter":"strike",Ammo::Plain,liveRhythmFlank(0) || liveRhythmFlank(1));
            weaponFlash(w.at("actions").at(target->counterOpening()?"counter":"strike"),"stroke_qualified",swing.to,swing.to-swing.from,strokeFx);
            const auto travel=swing.to-swing.from;
            combat("weapons",player.weapon(h),"swing",swing.to,1.f,
                   travel.y<0 && -travel.y>std::hypot(travel.x,travel.z));
        }
        if(!g.ticket)return;
        const bool exposed=target->counterOpening() && !counterWeapon.empty();
        const auto contact=exposed?counterCenter():targetCenter();
        auto cuts=[&](Vec3 point,float hull){
            const float radius=hull+face.at("radius").get<float>();
            if(touches(point,swing.from,swing.to,radius))return true;
            if(stroke!="edge" && stroke!="long_edge" && stroke!="point" && stroke!="long_point")return false;
            const auto& heel=contacts.at("guardSegment");
            return touches(point,g.spring.point((vec(heel[0])+vec(heel[1]))*.5f),swing.to,radius);
        };
        std::optional<size_t> struckFlank;
        float closest=hasTarget() && target->health() && cuts(targetCenter(),.33f)?
            length(targetCenter()-swing.from):std::numeric_limits<float>::max();
        for(size_t i=0;i<rhythmFlanks.size();++i)if(liveRhythmFlank(i)){
            const auto centre=rhythmFlankCenter(i);
            const float distance=length(centre-swing.from);
            if(distance<closest && cuts(centre,.33f) && dungeon->layout.room().lineOfSight(hands[h]->p,centre)){
                struckFlank=i;closest=distance;
            }
        }
        if(struckFlank){
            const auto result=target->hitOther(g.ticket,*rhythmFlanks[*struckFlank].foe,swing.followThrough);
            g.ticket=0;
            if(result.guardLoss || result.healthLoss){
                inv.abrade(id,result.guardLoss?2:1);
                g.spring.strikeRecoil(swing.to-swing.from,result.guardLoss>0);
                rhythmGrade(rhythm::Action::Slash,player.weapon(h),swing.to,RhythmStamp{rhythmClock.onBeat(),{}});
                hurtRhythmFlank(*struckFlank,swing.to,result,strokeFx);
            }
            return;
        }
        if(!hasTarget() || (dungeon && !dungeon->layout.room().lineOfSight(hands[h]->p,targetCenter())))return;
        const auto chartNote=rhythmNote();
        const bool chartContact=chartNote && cuts(rhythmTarget(chartNote->zone),.16f);
        const bool onBody=cuts(targetCenter(),.33f) || chartContact ||
            (dungeon && std::string_view(dungeon->actorId())=="bridle_hound" && cuts(weakpointCenter(),.23f));
        const bool chartCounter=chartNote && chartNote->action==rhythm::Action::Counter && chartContact &&
            iron::dot(swing.direction,rhythmAxis(chartNote->direction))>=.55f;
        const bool matched=exposed && (chartCounter || (!rhythmEnabled && cuts(contact,.205f) &&
            iron::dot(swing.direction,counterDirection())>=std::cos(iron::pi/180*rules.at("counterMarkToleranceDeg").get<float>())));
        if(onBody || matched){
            auto result=target->hit(g.ticket,matched,onBody,swing.followThrough);g.ticket=0;
            if(result.guardLoss || result.healthLoss){
                const auto toward=iron::unit(targetCenter()-motion.head.p,{0,0,-1});
                const bool thrust=iron::dot(swing.direction,toward)>.68f;
                const auto action=matched?rhythm::Action::Counter:
                    (thrust?rhythm::Action::Stab:rhythm::Action::Slash);
                rhythmGrade(action,player.weapon(h),chartContact?rhythmTarget(chartNote->zone):swing.to,{},swing.direction);
                inv.abrade(id,result.guardLoss?2:1);
                g.spring.strikeRecoil(swing.to-swing.from,result.guardLoss>0);
            }
            // The collision target is inside the resident. Emit on the body surface
            // facing the incoming cut so the opaque torso cannot bury the sparks.
            const auto surface=exposed?targetCenter()-counterPlane().forward*.20f:contact+iron::unit(swing.from-contact,counterPlane().forward*(-1.f))*.33f;
            if(result.guardLoss && !result.opened)flash(false,"intercept_spark",surface,swing.to-swing.from,strokeFx);
            if(result.opened){counterWeapon=player.weapon(h);mark=0;}
            if(result.healthLoss && exposed){++mark;if(dungeon){dungeon->yieldAttackTurn=true;dungeon->answeredCounter=true;}}
            impact(player.weapon(h),surface,result,false,strokeFx);
            if(matched && result.healthLoss){
                flash(true,"player_counter",contact,swing.to-swing.from,strokeFx);
                combat("weapons",player.weapon(h),"counter",contact,.72f);
            }
        }
    }
    bool needleArmed=true;
    void resetCrossing(){needleArmed=true;}

    Pose trackedWorld(Pose stage)const{return combatMotion.map(dungeon->layout.world(stage));}
    void endCombatMotion(){
        if(!combatMotion.active())return;
        const int heldBook=bookHand>=0 && hands[bookHand]?bookHand:-1;
        combatMotion.end();
        sentence.endEncounter(!rhythmEnemiesAlive());
        for(auto& bolt:bolts)target->miss(bolt.ticket);
        bolts.clear();
        dungeon->attack.interrupt();threatArmed=false;threatBeat=-1;
        // Reacquire the current stage station without sweeping across portals
        // or treating the return trip as a weapon stroke.
        interrupt();
        if(heldBook>=0)bookHand=heldBook;
    }
    float explorationProgress(Vec3 trackedHead,bool changed)const{
        const auto walkedDelta=trackedHead-previousStageHead;
        // Find the nearest authored tracked-floor leg across the main and
        // side paths. Movement in either direction counts, independently
        // of head gaze; vertical head bob and tracking jumps do not.
        float best=std::numeric_limits<float>::infinity();Vec3 tangent{};
        const Vec3 midpoint=(trackedHead+previousStageHead)*.5f;
        const int roomId=dungeon->layout.index();
        auto consider=[&](const std::vector<Vec3>& path){
            for(size_t i=1;i<path.size();++i){
                Vec3 leg=path[i]-path[i-1];leg.y=0;
                const float square=iron::dot(leg,leg);if(square<.000001f)continue;
                Vec3 offset=midpoint-path[i-1];offset.y=0;
                const float along=std::clamp(iron::dot(offset,leg)/square,0.f,1.f);
                const auto error=offset-leg*along;const float distance=iron::dot(error,error);
                if(distance<best){best=distance;tangent=leg*(1.f/std::sqrt(square));}
            }
        };
        consider(dungeon->layout.stagePath(roomId));
        consider(dungeon->layout.stageBranchPath(roomId));
        consider(dungeon->layout.stageCrossroadPath(roomId));
        const float horizontal=std::hypot(walkedDelta.x,walkedDelta.z);
        const auto& traversal=dungeon->layout.traversal();
        if(!motionContinuous || changed || horizontal>=.55f || traversal.gripping[0] ||
           traversal.gripping[1] || traversal.airborne)return 0.f;
        return std::abs(walkedDelta.x*tangent.x+walkedDelta.z*tangent.z);
    }
    void reframeCombatHands(Pose change){
        // Carry physical gesture history through the same rigid transform as
        // the eyes and hands. A flip alone must never score a swing or reload.
        runeCaster.reframe(change);
        auto turn=[&](std::optional<iron::Quaternion>& q){if(q)q=iron::compose(change.q,*q);};
        auto cock=[&](CockGesture& gesture){
            turn(gesture.lastQ);
            for(auto& sample:gesture.path)sample.p=rotate(change.q,sample.p);
        };
        for(auto& g:grip){
            g.spring.reframe(change);
            if(g.blade)g.blade=BladeGuard{hands::apply(change,g.blade->left),
                hands::apply(change,g.blade->right),hands::apply(change,g.blade->tip)};
            if(g.disk)*g.disk=hands::apply(change,*g.disk);
            turn(g.flick.previousWorld);turn(g.pistolCock.previous);cock(g.cock);cock(g.rifleLever.wrist);
            if(g.rifleLever.startRelative){
                *g.rifleLever.startRelative=rotate(change.q,*g.rifleLever.startRelative);
                g.rifleLever.frame=iron::compose(change.q,g.rifleLever.frame);
            }
        }
    }
    float dungeonHipHeight=1.66f;
    Vec3 bodyDelta{},previousStageHead{};
    void step(float dt,Pose head,std::array<hands::Input,2> input,bool menu) {
        rhythmTargets={};
        if (!std::isfinite(dt)||dt<0||dt>.15f){interrupt();dt=0;}
        if(!menu)menuReady=true;
        const bool dead=dungeon && !player.champion.alive();
        const bool pressedMenu=menuReady && menu && !menuHeld;
        const bool openedMenu=dead?(!deathMenu || pressedMenu):(!paused && pressedMenu);
        if(dead){
            runeCaster.reset();deathMenu=true;paused=true;
        }else if(pressedMenu){
            paused=!paused;sounds.clear();interrupt();if(dungeon)dungeon->attack.interrupt();
        }
        menuHeld=menu;
        bool changed=false;
        const int healthAtStart=player.champion.health.current;
        const bool living=player.champion.alive();
        if(!paused)rhythmFeedback=std::max(0.f,rhythmFeedback-dt);
        const Pose trackedPose=head;
        const Vec3 trackedHead=head.p;
        const float physicalHeight=trackedHead.y;
        Pose combatFrameChange{};
        if(dungeon){
            const auto& thumb=input[0].optical[hands::ThumbTip];
            const auto& ring=input[0].optical[hands::RingTip];
            const bool retreat=input[0].yDown || (thumb.positionValid && ring.positionValid &&
                length(thumb.pose.p-ring.pose.p)<(retreatHeld?.043f:.024f));
            const bool retreatPressed=retreat && !retreatHeld && !paused;
            retreatHeld=retreat;
            bool returned=false;
            if(combatMotion.active() && (requestedFloor || !living || !rhythmEnemiesAlive() || retreatPressed)){
                if(retreatPressed)retreatedRoom=dungeon->layout.index();
                dungeon->layout.resumeWalking(head.p);
                endCombatMotion();returned=true;
                if(retreatPressed)hint("RETREAT");
            }
            if(requestedFloor){resetCrossing();dungeon->layout.enter(dungeon::DungeonLayout::roomId(*requestedFloor,0));requestedFloor.reset();}
            const int oldRoom=dungeon->builtRoom;
            const bool wasComplete=dungeon->layout.complete();
            const auto* previousCar=dungeon->layout.carrier();
            const bool wasMoving=previousCar && previousCar->moving;
            const auto wasGripping=dungeon->layout.traversal().gripping;
            auto traversalHands=input;
            // A sack set down behind the player must not disable climbing
            // through the next passage. Nearby hands still operate its UI.
            const bool nearOpenPack=open && (packHand>=0 ||
                length(dungeon->layout.world(head.p)-pack.p)<.80f);
            for(int h=0;h<2;++h)
                if(nearOpenPack || packHand==h || bookHand==h || grip[h].bracing || inv.at(Place::Hand,h))traversalHands[h]={};
            const auto oldEye=dungeon->layout.world(previousStageHead);
            if(!combatMotion.active())
                dungeon->layout.step(head.p,paused || !living || returned?0.f:dt,!paused && living && !returned,traversalHands);
            const bool entered=dungeon->builtRoom!=dungeon->layout.index();
            if(!combatMotion.active() && !entered && !paused && living && motionContinuous && dt>0 &&
               length(trackedHead-previousStageHead)<.65f){
                const auto& trap=dungeon->layout.room().needles;
                const auto eye=dungeon->layout.world(trackedHead);
                const auto& cell=dungeon->layout.room();
                if(cell.brokenWall && !dungeon->breachHintShown){
                    const auto& sill=cell.obstacle;
                    if(std::abs(sill.side(eye))<.8f && std::abs(iron::dot(eye-sill.center,sill.rungAxis()))<sill.halfWidth+.08f){
                        hint("HOP OVER THE SILL");dungeon->breachHintShown=true;
                    }
                }
                if(trap){
                    if(std::abs(iron::dot(eye-trap->center,trap->forward))>trap->depth+.12f)needleArmed=true;
                    if(needleArmed && trap->strikes(oldEye,eye)){
                        needleArmed=false;
                        int absorbed=0;
                        player.champion.takeHit(BodyPart::Legs,DamageType::Physical,4,player.defence(BodyPart::Legs,"physical"),&absorbed);
                        inv.abrade(inv.at(Place::Worn,int(BodyPart::Legs)),absorbed);
                        hint("NEEDLES  CROSS ON BRASS");
                    }
                }
            }
            if(!combatMotion.active() && !entered && !paused && living && motionContinuous && dt>0 && length(trackedHead-previousStageHead)<.65f){
                if(const auto& hazard=dungeon->layout.room().hazard){
                    if(dungeon->layout.hazardHit()){
                        const bool fire=hazard->kind==dungeon::HazardKind::FlameJets;
                        int absorbed=0;player.champion.takeHit(BodyPart::Legs,fire?DamageType::Fire:DamageType::Physical,
                            4,player.defence(BodyPart::Legs,fire?"fire":"physical"),&absorbed);
                        inv.abrade(inv.at(Place::Worn,int(BodyPart::Legs)),absorbed);
                        hint(fire?"FLAME JETS":"WATCH THE FLOOR");
                    }
                }
            }
            if((entered && oldRoom>=0 && dungeon::DungeonLayout::district(oldRoom)!=dungeon->layout.room().level) ||
               (!wasComplete && dungeon->layout.complete()))inv.expireIncense();
            if(entered){
                resetCrossing();
                if(retreatedRoom!=dungeon->layout.index())retreatedRoom=-1;
            }
            changed=dungeon->refresh(art);
            if(changed){
                // A restored slot can use different measured bounds. Return
                // loose objects to the new floor before offering grip targets.
                for(const auto& [id,item]:inv.items()){
                    if(item.location.place!=Place::Ground || !dungeon->inRoom(id))continue;
                    const auto p=item.location.position;
                    auto floor=dungeon->layout.room().closest(p);
                    floor.y=std::max(floor.y,p.y);
                    if(length(floor-p)>.0001f){
                        inv.move(id,{Place::Ground,0,floor});
                        if(!dungeon->levitatingLoot.contains(id))falling[id]=0;
                    }
                }
                const int heldBook=bookHand>=0 && hands[bookHand]?bookHand:-1;
                const bool recallPack=entered && open && packHand<0;
                ++meshSerial;interrupt();open=false;bolts.clear();counterWeapon.clear();mark=0;torsoYaw=0;
                if(recallPack)foley("pack_close",dungeon->layout.world(head.p));
                if(heldBook>=0)bookHand=heldBook;
                else if(entered)dockBook();
                if(entered){
                    rhythmApproachRoute.clear();rhythmApproachReplan=0;
                    if(oldRoom<0 || dungeon::DungeonLayout::district(oldRoom)!=dungeon->layout.room().level){
                        const int floor=dungeon->layout.room().level;
                        std::string title=dungeonStyleName(floor);
                        for(char& c:title)if(c>='a' && c<='z')c=char(c-'a'+'A');
                        hint("FLOOR "+std::to_string(floor+1)+"  "+title,true);
                    }
                    const auto& room=dungeon->layout.room();
                    if(room.needles)hint("NEEDLES  CROSS ON BRASS");
                    else if(room.escherFlight)hint("GRAVITY TURNS  ASCEND THE WALL");
                    else if(dungeon->lightRoom()==-2)hint("SEALED CRYPT  LIGHT YOUR LAMP");
                    else if(room.platform)hint(room.platform->sideways?"FACE THE DOCK  STEP SIDEWAYS":"FACE THE DOCK  WALK BACKWARDS");
                    else switch(room.obstacle.kind){
                    case dungeon::BodyMove::Duck:hint("CROUCH UNDER THE BEAM");break;
                    case dungeon::BodyMove::Hop:if(!room.brokenWall)hint("HOP OVER THE SILL");break;
                    case dungeon::BodyMove::Ladder:hint("GRIP THE RUNGS WITH A FREE HAND");break;
                    default:break;
                    }
                    target=std::make_unique<Encounter>(player,dungeon->actorId());
                    partnerTarget.reset();
                    if(dungeon->hasPair() && !rhythmEnabled){
                        partnerTarget=std::make_unique<Encounter>(player,dungeon->actorId(true));
                        if(auto i=dungeon->wounds.find(dungeon->residentKey(true));i!=dungeon->wounds.end())partnerTarget->restoreHealth(i->second.health);
                        else if(dungeon->cleared.contains(dungeon->residentKey(true)))partnerTarget->restoreHealth(0);
                    }
                    if(auto it=dungeon->wounds.find(dungeon->residentKey());it!=dungeon->wounds.end())
                        target->restoreHealth(it->second.health);
                    else if(dungeon->cleared.contains(dungeon->residentKey()))target->restoreHealth(0);
                }
            }
            if(const auto& deck=dungeon->layout.room().platform){
                for(const auto& [id,local]:dungeon->deckCargo){
                    if(!dungeon->inRoom(id))continue;
                    auto loc=inv.items().at(id).location;
                    const Vec3 p=deck->center+Vec3{std::clamp(local[0],-deck->halfWidth,deck->halfWidth),0,
                        std::clamp(local[1],-deck->halfLength,deck->halfLength)};
                    const float y=falling.contains(id)?std::max(loc.position.y,p.y):p.y;
                    if(loc.position.x!=p.x || loc.position.y!=y || loc.position.z!=p.z){
                        loc.position={p.x,y,p.z};inv.move(id,loc);
                    }
                }
            }
            head=dungeon->layout.world(head);
            if(!combatMotion.active() && !returned && (changed || !motionContinuous || dungeon->awaitingSpawn))dungeon->separateArrival(head.p,trackedHead);
            syncRhythmFlanks(head.p);
            if(!paused && partnerTarget && partnerTarget->health()>0){
                dungeon->placePartner(head.p);
                if(auto& other=dungeon->partner;other){
                    auto distance=[&](Vec3 at){return std::hypot(at.x-head.p.x,at.z-head.p.z);};
                    if(dungeon->reaction.mode!=LightBehaviour::Idle || dungeon->yieldAttackTurn)
                        dungeon->flankPartner(dt,head.p);
                    const bool visible=dungeon->layout.room().lineOfSight(head.p,*other);
                    const bool overdue=dungeon->attack.rest<-.90f;
                    const bool nearer=distance(*other)+.80f<distance(dungeon->denizen) &&
                        !dungeon->attack.serial && !dungeon->partnerAttackSerial && overdue;
                    const bool available=dungeon->attack.seconds<0 && dungeon->attack.bolts.empty() &&
                        (!target->exposed() || dungeon->answeredCounter) && bolts.empty() &&
                        grip[0].release<0 && grip[1].release<0;
                    if(target->health()==0 || (visible && available && !dungeon->awaitingApproach &&
                                               (dungeon->yieldAttackTurn || nearer))){
                        rememberWound();
                        for(auto& hand:grip){target->miss(hand.ticket);hand.ticket=0;}
                        for(const auto& bolt:bolts)target->miss(bolt.ticket);
                        bolts.clear();counterWeapon.clear();mark=0;
                        std::swap(target,partnerTarget);
                        std::swap(dungeon->denizen,*other);std::swap(dungeon->enemyYaw,dungeon->partnerYaw);
                        dungeon->secondActive=!dungeon->secondActive;
                        dungeon->refreshBody(art);
                        dungeon->yieldAttackTurn=false;dungeon->answeredCounter=false;dungeon->flankRoute.clear();dungeon->flankReplan=0;
                        std::swap(dungeon->attack.serial,dungeon->partnerAttackSerial);
                        dungeon->awareness={};dungeon->reaction={};dungeon->patrolRoute.clear();
                        dungeon->awareness.lastSeen=head.p;
                        // The previous attack identifies the player's position to its
                        // ally, including enough time to cross a wide chamber.
                        dungeon->awareness.memory=std::clamp(distance(dungeon->denizen)/.28f,1.6f,18.f);
                        dungeon->awareness.remembered=LightBehaviour::Pursue;
                        dungeon->patrolEntry=dungeon->layout.room().closest(head.p);dungeon->patrolPost=dungeon->denizen;
                        dungeon->attack.interrupt();dungeon->attack.rest=float(2*cadence::beat);
                        dungeon->awaitingApproach=false;dungeon->awaitingSpawn=false;
                        enemySound("alert");
                        hint(std::string("THREAT ")+threatSide(head,dungeon->enemyCenter()));
                    }
                }
            }
            if(!paused){
                if(entered && oldRoom>=0){
                    sounds.clear();
                    const auto& room=dungeon->layout.room();
                    const dungeon::Gate* arrival=&room.entry;
                    if(room.exit.destination==oldRoom)arrival=&room.exit;
                    if(room.branch && room.branch->destination==oldRoom)arrival=&*room.branch;
                    if(room.crossroad && room.crossroad->destination==oldRoom)arrival=&*room.crossroad;
                    if(!dungeon->layout.sameHall(oldRoom,room.index))foley("gate",arrival->center);
                }
                if(!changed)for(int h=0;h<2;++h)
                    if(!wasGripping[h] && dungeon->layout.traversal().gripping[h])
                        foley("climb",dungeon->layout.world(trackedHead));
                if(!wasComplete && dungeon->layout.complete())foley("descent_complete",dungeon->layout.room().exit.center);
                auto car=dungeon->layout.carrier();
                if(!entered && car && car->moving!=wasMoving)
                    foley(car->moving?"lift_start":"lift_dock",Vec3{car->center.x,car->deckY,car->center.z});
            }
            if(rhythmEnabled && !paused && !open && living){
                const auto& room=dungeon->layout.room();
                std::array<Vec3,3> feet{};
                size_t count=0;
                if(dungeon->enemyPresent() && target->health()>0)feet[count++]=dungeon->denizen;
                for(size_t i=0;i<rhythmFlanks.size();++i)
                    if(liveRhythmFlank(i))feet[count++]=rhythmFlanks[i].foot;
                if(!combatMotion.active() && !returned && retreatedRoom!=room.index){
                    for(size_t i=0;i<count;++i){
                        const auto enemy=feet[i];
                        if(std::hypot(head.p.x-enemy.x,head.p.z-enemy.z)>3.6f ||
                           !room.lineOfSight(head.p,enemy))continue;
                        combatMotion.begin(head);
                        dungeon->awaitingApproach=false;
                        {
                            const auto alive=livingSentenceSlots();
                            int first=0;
                            for(int s=0;s<3;++s)if(alive[size_t(s)]){first=s;break;}
                            sentence.beginEncounter(first,currentEncounterBounds());
                        }
                        hint("COMBAT   Y TO RETREAT");
                        break;
                    }
                }
                const bool bulletTimeClock=combatMotion.active() &&
                    (sentence.bulletMode==sentence::BulletTimeMode::Reload ||
                     sentence.bulletMode==sentence::BulletTimeMode::Spellcast);
                const float clockDt=bulletTimeClock?dt*sentence.timeScale:dt;
                rhythmClock.tick(clockDt,combatMotion.active()?0.f:explorationProgress(trackedHead,changed),true,combatMotion.active());
                nocteState.beat(rhythmClock.beatIndex());
                nocteState.phase=rhythmClock.noctePhase();
                if(combatMotion.active() && count){
                    const auto alive=livingSentenceSlots();
                    sentence.ensureLivingAttacker(alive);
                    const auto beat=rhythmClock.beatIndex();
                    const float phase=std::clamp(float(1.-rhythmClock.untilBeat()*rhythmClock.rate()/rhythmClock.period()),0.f,1.f);
                    const auto station=beat<0?0:beat+(beat%2);
                    auto kit=rhythmKit();
                    const auto note=rhythmClock.challenge(dungeon->seed,station,kit==rhythm::Kit::Empty?rhythm::Kit::Gun:kit);
                    const auto eye=combatMotion.map(head).p;
                    const int flank=performingFlank(note,eye-Vec3{0,.26f,0});
                    const bool lead=dungeon->enemyPresent() && target->health()>0;
                    const bool paired=note.action==rhythm::Action::Block || note.action==rhythm::Action::Counter ||
                                      note.action==rhythm::Action::Intercept || note.action==rhythm::Action::Riposte;
                    const bool nearLead=lead && std::hypot(eye.x-feet[0].x,eye.z-feet[0].z)<=1.35f &&
                                        room.lineOfSight(eye,feet[0]);
                    const bool inCombo=sentence.phase==sentence::Phase::SameEnemyCombo &&
                        sentence.comboTarget>=0 && sentence.comboTarget<3 && alive[size_t(sentence.comboTarget)];
                    const bool travel=!inCombo && flank<0 && note.action!=rhythm::Action::Rest && (!paired || !nearLead);
                    auto slotFeet=[&](int slot)->std::optional<Vec3>{
                        if(slot==0 && lead)return dungeon->denizen;
                        if(slot==1 && liveRhythmFlank(0))return rhythmFlanks[0].foot;
                        if(slot==2 && liveRhythmFlank(1))return rhythmFlanks[1].foot;
                        return {};
                    };
                    Vec3 focus=lead?feet[0]:feet[size_t(station/2)%count];
                    if(inCombo){if(auto p=slotFeet(sentence.comboTarget))focus=*p;}
                    else if(sentence.cueActive){if(auto p=slotFeet(sentence.cueOwner))focus=*p;}
                    combatMotion.step(room,focus,beat,phase,std::span<const Vec3>(feet.data(),count),travel,head.p,static_cast<int>(nocteState.mode));
                    combatFrameChange=combatMotion.frameChange();
                    reframeCombatHands(combatFrameChange);
                }
            }
            head=trackedWorld(trackedPose);
            const auto q=trackedWorld(Pose{}).q;
            for(auto& hand:input){
                if(hand.aim)hand.aim=trackedWorld(*hand.aim);
                if(hand.grip)hand.grip=trackedWorld(*hand.grip);
                for(auto& joint:hand.optical){
                    if(joint.positionValid)joint.pose.p=trackedWorld(joint.pose).p;
                    if(joint.orientationValid)joint.pose.q=iron::compose(q,joint.pose.q);
                }
            }
        }
        reacquirePack=std::max(0.f,reacquirePack-dt);
        const bool packUnfolded=open && packHand<0 && !(obscuredPackHand>=0 && reacquirePack>0);
        psxPackUnfold=std::clamp(psxPackUnfold+(packUnfolded?dt:-dt)*2.5f,0.f,1.f);
        std::array<bool,2> down{},fire{},fireEdge{},climbing{};
        std::array<std::optional<Pose>,2> stageHands;
        for(int h=0;h<2;++h) {
            auto pose=hands::solve(avatar.skeleton(),static_cast<hands::Side>(h),input[h],head.p,bodyRotation());
            if(pose.source!=hands::Source::Lost) stageHands[h]=pose.weaponGrip;
            const auto pinch=[&](int finger,bool held){
                const auto& thumb=input[h].optical[hands::ThumbTip];
                const auto& tip=input[h].optical[finger];
                const float releaseGap=finger==hands::MiddleTip && grip[h].bracing?.060f:.042f;
                return thumb.positionValid && tip.positionValid && length(thumb.pose.p-tip.pose.p)<(held?releaseGap:.026f);
            };
            const bool optical=pose.source==hands::Source::Optical;
            down[h]=optical?pinch(hands::MiddleTip,grip[h].pressed):input[h].squeeze>(grip[h].bracing?.16f:grip[h].pressed?.32f:.68f);
            fire[h]=optical?pinch(hands::IndexTip,grip[h].triggerPressed):input[h].trigger>(grip[h].triggerPressed?.32f:.68f);
            auto& latch=grip[h];
            latch.braceGrace=std::max(0.f,latch.braceGrace-dt);
            if(latch.braceGrace==0)latch.lostBrace=0;
            if(latch.source!=pose.source) {
                const auto priorBrace=latch.bracing;
                const auto resume=latch.lostBrace;

                if(bookHand==h)bookHand=-1;
                if(packHand==h){
                    packHand=-1;obscuredPackHand=h;reacquirePack=.75f;
                }
                grip[h].triggerArmed=false;grip[h].armed=false;grip[h].drag=false;grip[h].climb=false;resetWeapon(h);
                grip[h].source=pose.source;
                if(pose.source==hands::Source::Lost && priorBrace){
                    latch.lostBrace=priorBrace;latch.braceGrace=.20f;
                }else if(resume && down[h] && resume==inv.at(Place::Hand,1-h) && !open && !paused){
                    latch.bracing=resume;latch.armed=true;latch.pressed=true;
                }
            }
            climbing[h]=grip[h].climb && down[h] && !paused;
        }
        auto previous=motion.head.p;
        const bool continuous=motionContinuous,wasAirborne=motion.airborne;
        if(dungeon){
            motion.head=head;motion.offset={};
            const auto& attached=dungeon->layout.traversal().gripping;
            motion.climbing=attached[0] || attached[1];
            motion.airborne=dungeon->layout.traversal().airborne;
            const auto look=iron::rotate(dungeon->layout.world(trackedPose).q,{0,0,-1});
            if(std::hypot(look.x,look.z)>.1f)motion.yaw=std::atan2(-look.x,-look.z);
            if(changed)torsoYaw=motion.yaw;
            dungeonHipHeight=physicalHeight;
        }else motion.step(dt,head,stageHands,climbing,room);
        bodyDelta=motionContinuous?motion.head.p-previous:Vec3{};
        springBodyDelta=motionContinuous?motion.head.p-hands::apply(combatFrameChange,previous):Vec3{};
        if(combatMotion.active() && combatMotion.discontinuity())bodyDelta={};
        // Moving decks can carry the player several metres per physical step.
        // Spring compensation uses world displacement, while footsteps and
        // stamina use the distance actually walked on the tracked floor.
        const Vec3 walkedDelta=dungeon?trackedHead-previousStageHead:bodyDelta;
        previousStageHead=trackedHead;
        motionContinuous=true;
        if(!combatMotion.active() && continuous && !paused && living && length(walkedDelta)<.55f){
            if(motion.airborne!=wasAirborne)
                foley(motion.airborne?"jump":"land",motion.head.p-Vec3{0,physicalHeight,0});
            if(continuous && !motion.climbing && !motion.airborne){
                stride+=std::hypot(walkedDelta.x,walkedDelta.z);
                if(stride>=.60f){
                    stride-=.60f;
                    const char* surface="stone";
                    auto feet=motion.head.p;
                    feet.y=dungeon?dungeon->layout.room().height(feet.x,feet.z):room.floorAt(feet);
                    if(dungeon){
                        const auto& cell=dungeon->layout.room();
                        if(cell.carrier && cell.carrier->contains(feet))surface="iron";
                        else for(const auto& floor:cell.floors)if(floor.contains(feet)){
                            if(floor.surface==dungeon::Surface::Bridge && (cell.level==1||cell.level==5))surface="wood";
                            else if(cell.level==2)surface="iron";
                            break;
                        }
                    }
                    feet=feet+rotate(iron::angles(torsoYaw),{foot%2?.085f:-.085f,0,0});
                    foley("step_"+std::string(surface)+"_"+std::to_string(1+(foot++%3)),feet,.82f,SoundPriority::Background);
                }
            }
            walked+=motion.climbing?length(bodyDelta):std::hypot(walkedDelta.x,walkedDelta.z);
            while(walked>=2.f){
                const bool fighting=dungeon && dungeon->enemyPresent() &&
                    (dungeon->attack.seconds>=0 || target->exposed() || dungeon->reaction.mode==LightBehaviour::Pursue);
                player.champion.walk(inv.carriedKg(),fighting);walked-=2.f;
            }
        }
        float delta=iron::wrap(motion.yaw-torsoYaw);
        const bool carrying=packHand>=0 || inv.at(Place::Hand,0) || inv.at(Place::Hand,1);
        torsoYaw+=std::copysign(std::max(0.f,std::abs(delta)-(carrying?.85f:.35f)),delta);
        hands=stageHands;
        for(int h=0;h<2;++h)carryGrips[h]=input[h].grip;
        for(int h=0;h<2;++h) {
            if(carryGrips[h])carryGrips[h]->p=carryGrips[h]->p+motion.offset;
            if(hands[h]) hands[h]->p=hands[h]->p+motion.offset;
            if(input[h].grip) input[h].grip->p=input[h].grip->p+motion.offset;
            if(input[h].aim) input[h].aim->p=input[h].aim->p+motion.offset;
            for(auto& joint:input[h].optical) if(joint.positionValid) joint.pose.p=joint.pose.p+motion.offset;
        }
        if(paused){
            if(openedMenu)pauseMenu.open(motion.head,dead);
            else if(changed){pauseMenu.anchor=motion.head;pauseMenu.resetInput();}
            auto action=pauseMenu.sample(input,fire,bool(dungeon),rhythmEnabled);
            if(action==MenuAction::RhythmStyle){
                if(!rhythmEnabled)pauseMenu.report("RHYTHM MODE DISABLED");
                else{
                    const auto selected=nocte::next(nocteState.mode);
                    try{
                        rhythmClock.useNocte(selected!=nocte::Mode::Default);
                        endCombatMotion();nocteState.mode=selected;nocteState.reset();
                        pauseMenu.report(nocte::name(nocteState.mode));
                    }catch(const std::exception&){pauseMenu.report("NOCTE TRACKS UNAVAILABLE");}
                }
            }
            else if(action==MenuAction::Mute)muted=!muted;
            else if(action==MenuAction::Quieter || action==MenuAction::Louder){
                volume=std::clamp(volume+(action==MenuAction::Louder?25:-25),0,100);muted=false;
            }
            else if(action==MenuAction::Resume){paused=false;interrupt();}
            else if(action==MenuAction::Previous || action==MenuAction::Next){
                int level=dungeon->layout.room().level+(action==MenuAction::Next?1:-1);
                if(level>=0 && level<8){
                    requestedFloor=level;paused=false;interrupt();return;
                }
                pauseMenu.report(level<0?"FIRST FLOOR":"LAST FLOOR");
            }else if(action!=MenuAction::None)pendingMenu=action;
        }
        if(reacquirePack>0 && obscuredPackHand>=0 && hands[obscuredPackHand] && open && !paused){
            auto h=obscuredPackHand;obscuredPackHand=-1;
            if(overShoulder(hands[h]->p)){open=false;foley("pack_close",hands[h]->p);}
            else if(down[h]){packHand=h;grip[h].armed=true;grip[h].pressed=true;}
        }
        auto movePack=[&] {
            if(packHand>=0 && hands[packHand]) {
                pack.q=upright(hands[packHand]->p).q;
                pack.p=hands[packHand]->p-rotate(pack.q,{0,.177f,0});
            }
        };
        movePack();
        float tacticalDt=dt;
        if(!paused && living) {
            messageTime=std::max(0.f,messageTime-dt);
            if(dungeon)studyInscription(dt);
            metabolic+=dt;
            while(metabolic>=Champion::metabolicPeriodSeconds){player.champion.tick(false);metabolic-=Champion::metabolicPeriodSeconds;}
            errorSignal=std::max(0.f,errorSignal-dt);hitSignal=std::max(0.f,hitSignal-dt);
            for(int h=0;h<2;++h) {
                auto& g=grip[h];
                if(!hands[h])continue;
                const bool behind=overShoulder(hands[h]->p);
                bool stowed=false;
                const bool enteredShoulder=behind && !shoulderInside[h] && g.armed;
                if(enteredShoulder && packHand==h){
                    stowed=true;open=false;packHand=-1;obscuredPackHand=-1;foley("pack_close",hands[h]->p);
                }else if(enteredShoulder && g.drag){
                    const auto carried=inv.at(Place::Hand,h);
                    if(carried && (inv.definition(inv.items().at(carried).key).kind!=Kind::Weapon || inv.items().at(carried).carriedOnly) &&
                       inv.items().at(carried).key!="pilgrim_lantern" &&
                       !incenseCup(h) && !casketAtPouch(h)){
                        stowed=true;
                        inventoryFeedback(inv.stash(carried),Place::Pack,hands[h]->p);
                        g.drag=false;
                    }
                }
                if(!g.armed){if(!down[h])g.armed=true;}
                else if(down[h]!=g.pressed){
                    if(down[h]){
                        chainGrip[h]=!stowed && spendChain(h);
                        if(!stowed && !chainGrip[h] && !(dungeon && dungeon->layout.traversal().gripping[h]))press(h);
                    }else if(chainGrip[h])chainGrip[h]=false;
                    else release(h);
                }
                if(!g.triggerArmed){if(!fire[h])g.triggerArmed=true;}
                else if(fire[h] && !g.triggerPressed && !(down[h] && !g.pressed)){fireEdge[h]=true;activate(h);}
                g.triggerPressed=fire[h];g.pressed=down[h];shoulderInside[h]=behind;movePack();
                auto& dose=doses[h];
                if(dose.item){
                    if(inv.at(Place::Hand,h)!=dose.item){dose={};continue;}
                    const auto key=inv.items().at(dose.item).key;
                    dose.opening=std::min(1.f,dose.opening+dt/.25f);
                    const auto lip=hands::apply(heldProp(h,key),{0,key=="mercy_phial"?.154f:.14f,0});
                    const float distance=length(lip-hands::apply(motion.head,{0,-.095f,-.08f}));
                    if(distance>.15f)dose.outsideMouth=true;
                    auto& c=player.champion;
                    const bool pour=key=="mercy_phial" && c.burning() &&
                        length(lip-body({0,-.29f,-.15f}))<.16f && rotate(heldProp(h,key).q,{0,1,0}).y<-.30f;
                    // The authored neck is above the hand; require the actual lip to
                    // approach the mouth rather than drinking near the chest.
                    const bool swallow=dose.outsideMouth && distance<.095f;
                    if((pour || swallow) && inv.consumeHeld(h,dose.item)){
                        const char* result;
                        if(pour){c.extinguish();result="FIRE DOUSED";}
                        else if(key=="mercy_phial"){c.heal(BodyPart::Body,18);c.nourish(0,160);result="DOSE TAKEN";}
                        else{result=c.poisoned()?"VENOM PURGED":"SALT TAKEN";c.purgeVenom();c.nourish(150,0);}
                        if(dungeon)dungeon->groundRooms.erase(dose.item);
                        foley("stash",lip,.45f);hint(result);dose={};g.drag=false;
                    }
                }
            }
            moveBook(dt);
            std::array<bool,2> writingHands{};
            for(int h=0;h<2;++h){
                writingHands[h]=!open && hands[h] && h!=bookHand && !inv.at(Place::Hand,h) && !grip[h].bracing &&
                    !grip[h].climb && !(dungeon && dungeon->layout.traversal().gripping[h]);
            }
            const bool wasAiming=runeCaster.aiming();
            if(auto cast=runeCaster.step(dt,motion.head,input,writingHands,rhythmEnabled && dungeon && rhythmClock.onBeat()))castRuneSpell(*cast);
            if(!wasAiming && runeCaster.aiming())hint("POINT TO AIM");
            bool focusAction=runeCaster.aiming() || grip[0].reload.stage!=ReloadGesture::Empty || grip[1].reload.stage!=ReloadGesture::Empty;
            if(nocteState.mode==nocte::Mode::Wallrun && combatMotion.apex())focusAction=true;
            for(int h=0;h<2;++h)if(const auto id=inv.at(Place::Hand,h))focusAction|=inv.items().at(id).breechOpen;
            if(!rhythmEnabled || !dungeon || !combatMotion.active()){
                nocteState.focus=false;nocteState.worldRate=1;
            }
            tickChain(dt);
            const bool reloadNow=reloadActionActive();
            const bool spellNow=runeCaster.active();
            sentence.updateBulletTime(dt,rhythmEnabled && dungeon && combatMotion.active(),
                                      reloadNow,spellNow,runeCaster.completedRunes());
            const float focusRate=nocteState.tickFocus(dt,rhythmEnabled && dungeon && combatMotion.active() && focusAction,rhythmClock.onBeat());
            const float worldScale=chainPerformance.active()?std::min(chainPerformance.rate,sentence.timeScale):std::min(focusRate,sentence.timeScale);
            tacticalDt=dt*worldScale;
            worldAnimTime+=tacticalDt;
            if(runeTrail && (runeTrail->age+=tacticalDt)>runeTrail->duration)runeTrail.reset();
            for(auto& effect:flashes)effect.age+=tacticalDt;
            std::erase_if(flashes,[](const Flash& effect){return effect.age>=effect.sprite->duration*effect.dynamics.persistence();});
            if(!rhythmEnabled || !open){
                if(partnerTarget)partnerTarget->advance(tacticalDt);
                target->advance(tacticalDt);
            }
            if(rhythmEnabled && dungeon)stepRhythmFlanks(tacticalDt);
            const float threatClockDt=(sentence.bulletMode==sentence::BulletTimeMode::Reload ||
                                       sentence.bulletMode==sentence::BulletTimeMode::Spellcast)?dt*sentence.timeScale:dt;
            if(rhythmEnabled && dungeon && !open)rhythmThreatStep(tacticalDt,threatClockDt);
            else if(rhythmEnabled && dungeon && open){dungeon->attack.interrupt();threatArmed=false;threatBeat=-1;}
            for(int h=0;h<2;++h) weapon(h,dt);
            for(int h=0;h<2;++h)reloadWeapon(h,fire[1-h],fireEdge[1-h],dt,input[1-h]);
            for(auto i=bolts.begin();i!=bolts.end();) {
                auto* thrown=i->throwHand<0?nullptr:&grip[i->throwHand].thrown;
                if(thrown && (!*thrown || (*thrown)->seconds<=.18f)){
                    emitRhythmMiss(false,i->p);
                    target->miss(i->ticket);i=bolts.erase(i);continue;
                }
                const auto action=thrown?rhythm::Action::Stab:rhythm::Action::Shot;
                auto travel=i->velocity*tacticalDt;
                if(length(travel)>i->remaining) travel=iron::unit(travel)*i->remaining;
                const float fraction=dungeon?dungeon->layout.room().traversableFraction(i->p,i->p+travel):1.f;
                auto next=i->p+travel*fraction;
                const auto pane=hitGlass(i->p,next);
                if(pane)next=pane->point;
                if(thrown)(*thrown)->pose.p=next;
                const bool chartContact=hasTarget() && i->rhythm.note &&
                    touches(rhythmTarget(i->rhythm.note->zone),i->p,next,.16f+i->radius);
                const bool weakpoint=hasTarget() && target->exposed() &&
                    (touches(weakpointCenter(),i->p,next,.12f+i->radius) || (i->returned && chartContact));
                if(!i->returned && (liveRhythmFlank(0) || liveRhythmFlank(1))){
                    const auto axis=iron::unit(i->velocity);
                    float closest=length(next-i->p);
                    if(hasTarget() && target->health()){
                        auto limit=[&](Vec3 point,float radius){
                            if(auto depth=spellRaySphere(i->p,axis,point,radius+i->radius,closest))closest=*depth;
                        };
                        limit(targetCenter(),.28f);
                        if(weakpoint)limit(weakpointCenter(),.12f);
                        if(chartContact)limit(rhythmTarget(i->rhythm.note->zone),.16f);
                    }
                    std::optional<size_t> struck;
                    for(size_t f=0;f<rhythmFlanks.size();++f)if(liveRhythmFlank(f)){
                        if(auto depth=spellRaySphere(i->p,axis,rhythmFlankCenter(f),.28f+i->radius,closest)){
                            struck=f;closest=*depth;
                        }
                    }
                    if(struck){
                        const auto at=i->p+axis*closest;
                        const auto hit=target->hitOther(i->ticket,*rhythmFlanks[*struck].foe);
                        if(hit.healthLoss){
                            if(thrown){(*thrown)->pose.p=at;inv.abrade((*thrown)->item,1);}
                            rhythmGrade(action,i->weapon,at,RhythmStamp{i->rhythm.onBeat,{}});
                            hurtRhythmFlank(*struck,at,hit,i->fx);
                        }
                        i=bolts.erase(i);continue;
                    }
                }
                if(weakpoint || (!i->returned && hasTarget() && (chartContact || touches(targetCenter(),i->p,next,.28f+i->radius)))) {
                    const auto result=target->hit(i->ticket,weakpoint);
                    if(result.guardLoss || result.healthLoss){
                        rhythmGrade(i->returned?rhythm::Action::Riposte:action,i->weapon,
                            chartContact?rhythmTarget(i->rhythm.note->zone):next,i->rhythm,iron::unit(i->velocity));
                        sentence.onComboHit(0,livingSentenceSlots());
                    }
                    if(thrown && result.healthLoss)inv.abrade((*thrown)->item,1);
                    const auto at=weakpoint?weakpointCenter():targetCenter();
                    if(!weakpoint && !result.opened)flash(true,"player_blunt",at,iron::unit(i->velocity)*-1.f,i->fx);
                    impact(i->weapon,at,result,weakpoint && result.healthLoss,i->fx);
                    i=bolts.erase(i);continue;
                }
                if(pane){
                    if(thrown)inv.abrade((*thrown)->item,1);
                    target->miss(i->ticket);i=bolts.erase(i);shatterGlass(*pane);continue;
                }
                i->p=next;i->age+=tacticalDt;i->remaining-=length(travel);
                if(fraction<1.f || i->remaining<=.001f || (dungeon?!dungeon->layout.room().walkable(next) ||
                    next.y<dungeon->layout.room().height(next.x,next.z):
                    next.y<room.floorAt(next) || next.x<room.minX || next.x>room.maxX || next.z<room.minZ || next.z>room.maxZ)){
                    if(fraction<1.f)flash(false,"intercept_spark",next,iron::unit(i->velocity)*-1.f,i->fx);
                    emitRhythmMiss(thrown==nullptr,next);
                    target->miss(i->ticket);i=bolts.erase(i);
                }
                else ++i;
            }
            if(dungeon && dungeon->inhabited && target->health()==0 && (!rhythmEnabled || !open)){
                // Ordinary residents leave their own wound and loot records.
                // A mimic chest unlocks after its complete group falls.
                if(!rhythmEnabled || dungeon->mimic.active<0 || !rhythmEnemiesAlive())dropResidentLoot(false);
            }
            if(dungeon && player.champion.alive())beginQueuedMimic();
            if(!dungeon && target->health()==0) {
                // End the defeated target's outstanding tickets before the next trial.
                bolts.clear();
                for(int h=0;h<2;++h) resetWeapon(h);
                target->restart();
                counterWeapon.clear();mark=0;
            }
            if(dungeon){
                if(const auto* car=dungeon->layout.carrier();car && car->moving){
                    for(const auto& [id,item]:inv.items()){
                        if(item.location.place!=Place::Ground || !dungeon->inRoom(id) ||
                           dungeon->levitatingLoot.contains(id) || falling.contains(id) || !car->contains(item.location.position))continue;
                        auto p=item.location.position;p.y=car->deckY;
                        inv.move(id,{Place::Ground,0,p});
                    }
                }
            }
            for(auto it=falling.begin();it!=falling.end();) {
                const auto& item=inv.items().at(it->first);
                if(item.location.place!=Place::Ground){it=falling.erase(it);continue;}
                auto pos=item.location.position;
                if(dungeon && !dungeon->inRoom(it->first)){++it;continue;}
                float floor=dungeon?dungeon->layout.room().height(pos.x,pos.z):room.floorAt(pos);
                it->second+=9.81f*dt;pos.y=std::max(floor,pos.y-it->second*dt);
                const auto priorY=item.location.position.y;
                inv.move(it->first,{Place::Ground,0,pos});
                if(pos.y<=floor){
                    if(priorY>floor+.001f || it->second>1.f)foley(itemCue(item.key,"drop"),pos,.8f);
                    it=falling.erase(it);
                }else ++it;
            }
        }
        if(dungeon){
            const float oldFlash=dungeon->light.flash;
            if(!paused)dungeon->time+=dt;
            auto& l=dungeon->light;
            l=dungeonLighting(dungeon->layout.room().level,dungeon->seed,dungeon->time,dungeon->lightRoom());
            const auto& chamber=dungeon->layout.room();
            if(chamber.outdoors)l.openSky();
            l.roomAnchor=(chamber.entry.center+chamber.exit.center)*.5f;
            l.roomAnchor.y=chamber.height(l.roomAnchor.x,l.roomAnchor.z);
            for(const auto& f:dungeon->art.fixtures)l.addFixture(f);
            for(int h=0;h<2;++h){
                auto id=inv.at(Place::Hand,h);
                if(!id || !hands[h] || !dungeon->burning[h])continue;
                if(auto kind=lampFor(inv.items().at(id).key,inv.items().at(id).incensed))
                    l.addHand(*kind,hands::apply(heldProp(h,inv.items().at(id).key),{0,.115f,0}),iron::rotate(hands[h]->q,{0,0,-1}));
            }
            if(mountedLampLit && inv.at(Place::LanternHook,0)){
                auto pose=mountedLamp();
                l.addHand(inv.items().at(inv.at(Place::LanternHook,0)).incensed?LampKind::Tallow:LampKind::WatchBeam,hands::apply(pose,{0,.115f,0}),rotate(pose.q,{0,0,-1}));
            }
            // Only a burning incensed Pilgrim Lantern exposes mimic eyes.
            for(bool second:{false,true}){
                const auto mount=second?dungeon->art.secondChest:dungeon->art.chest;
                const int room=dungeon->layout.index(),key=MimicState::key(room,second);
                const auto& opened=second?dungeon->openedSecondChests:dungeon->openedChests;
                bool reveal=false;
                if(mount && !opened.contains(room) && !dungeon->mimic.defeated.contains(key) && mimicRoll(dungeon->seed,room,second)){
                    auto shines=[&](Vec3 lamp){return length(lamp-mount->latch)<2.1f && chamber.lineOfSight(lamp,mount->latch+mount->inward*.04f);};
                    for(int h=0;h<2;++h){const auto id=inv.at(Place::Hand,h);
                        if(id && hands[h] && dungeon->burning[h] && inv.items().at(id).key=="pilgrim_lantern" && inv.items().at(id).incensed)
                            reveal|=shines(hands::apply(heldProp(h,"pilgrim_lantern"),{0,.115f,0}));
                    }
                    const auto id=inv.at(Place::LanternHook,0);
                    if(id && mountedLampLit && inv.items().at(id).incensed)reveal|=shines(hands::apply(mountedLamp(),{0,.115f,0}));
                }
                dungeon->mimic.revealed[int(second)]=reveal;
            }
            if(player.champion.witchlight())
                l.addHand(LampKind::BlueSalt,body({.12f,.08f,-.12f}),{0,-1,0});
            if(!paused){
                dungeon->spray.step(dt);
                if(!changed && l.flash>0 && oldFlash<=0){
                    auto source=dungeon->layout.room().exit.center+Vec3{0,3,0};
                    for(const auto& f:dungeon->art.fixtures)if(f.kind==FixtureKind::Window){source=f.position-f.inward*3.6f;break;}
                    foley("thunder",source);
                }
                if(living && player.champion.witchlight())for(bool second:{false,true}){
                    const auto mount=second?dungeon->art.secondChest:dungeon->art.chest;
                    if(!mount)continue;
                    const auto& witch=l.points[l.count-1];const auto delta=witch.position-mount->latch;
                    if(dot(delta,mount->inward)>.015f && lightWeight(witch,mount->latch)*l.transmission(length(delta))>.17f &&
                       chamber.lineOfSight(witch.position,mount->latch+mount->inward*.035f))wakeMimic(second,true);
                }
                if(living && player.champion.witchlight() && dungeon->art.mirror &&
                   !dungeon->inhabited && falseGlassRoll(dungeon->seed,dungeon->layout.index())){
                    const auto& mirror=*dungeon->art.mirror;
                    const auto& witch=l.points[l.count-1];
                    const auto delta=witch.position-mirror.center;
                    if(dot(delta,mirror.inward)>.015f &&
                       lightWeight(witch,mirror.center)*l.transmission(length(delta))>.17f &&
                       dungeon->layout.room().lineOfSight(witch.position,mirror.center+mirror.inward*.035f))
                        shatterGlass({0,mirror.center,length(delta)},true);
                }
                if(living && dungeon->awakenMirror(dt,motion.head))emergeDouble(false);
                const auto previousMode=dungeon->reaction.mode;
                const auto previousPos=dungeon->denizen;
                const double previousPhase=dungeon->phase;
                if(living && dungeon->enemyPresent()){
                    const auto& actor=attacks.at("actors").at(dungeon->actorId());
                    if(rhythmEnabled && dungeon->mimic.active<0 && !dungeon->isDouble()){
                        auto& run=*dungeon;const auto& room=run.layout.room();
                        const Vec3 delta{motion.head.p.x-run.denizen.x,0,motion.head.p.z-run.denizen.z};
                        const float gap=length(delta);
                        rhythmApproachReplan-=tacticalDt;
                        if(tacticalDt>0.f && !open && run.attack.seconds<0 && !target->exposed()){
                            if(gap>1.28f){
                                if(rhythmApproachReplan<=0 || rhythmApproachRoute.empty()){
                                    rhythmApproachRoute.clear();
                                    run.planRoute(run.denizen,room.closest(motion.head.p),rhythmApproachRoute);
                                    rhythmApproachReplan=.5f;
                                }
                                if(!rhythmApproachRoute.empty()){
                                    const auto dest=rhythmApproachRoute.back();
                                    Vec3 step{dest.x-run.denizen.x,0,dest.z-run.denizen.z};
                                    if(length(step)<.06f)rhythmApproachRoute.pop_back();
                                    else{
                                        const auto previous=run.denizen;
                                        auto next=room.walk(run.denizen,run.denizen+iron::unit(step)*std::min(length(step),tacticalDt*.55f));
                                        if(sentence.wallsLocked)next=room.walk(previous,sentence.arena.clamp(next,.40f));
                                        const auto moved=next-run.denizen;run.denizen=next;
                                        run.denizen.y=room.height(next.x,next.z);
                                        run.enemyYaw=std::atan2(delta.x,delta.z);
                                        run.gait=std::clamp(length(moved)/(tacticalDt*.52f),0.f,1.f);
                                        run.phase+=tacticalDt*std::max(run.gait,.35f);
                                    }
                                }
                            }else{
                                // Continuous living footwork: circle/strafe at combat spacing inside the locked arena.
                                rhythmApproachRoute.clear();
                                const Vec3 toPlayer=gap>.05f?delta*(1.f/gap):Vec3{0,0,-1};
                                const Vec3 tangent{-toPlayer.z,0,toPlayer.x};
                                const float desiredGap=1.08f+.14f*std::sin(float(worldAnimTime)*1.2f);
                                const float radialPush=std::clamp((gap-desiredGap)*1.2f,-.45f,.45f);
                                const Vec3 moveDir=iron::unit(tangent*.75f+toPlayer*radialPush);
                                const auto previous=run.denizen;
                                auto next=room.walk(run.denizen,run.denizen+moveDir*(tacticalDt*.26f));
                                if(sentence.wallsLocked)next=room.walk(previous,sentence.arena.clamp(next,.30f));
                                const auto moved=next-run.denizen;run.denizen=next;
                                run.denizen.y=room.height(next.x,next.z);
                                run.enemyYaw=std::atan2(delta.x,delta.z);
                                run.gait=std::clamp(length(moved)/std::max(.0001f,tacticalDt*.26f),0.f,1.f);
                                run.phase+=tacticalDt*std::max(run.gait,.35f);
                            }
                        }else {rhythmApproachRoute.clear();run.gait=0;}
                    }else dungeon->updateEnemy(tacticalDt,motion.head.p,trackedHead,actor.at("attack").contains("pattern"),target->exposed());
                }
                if(dungeon->enemyPresent() && dungeon->wounds.contains(dungeon->residentKey()))rememberWound();
                if(dungeon->enemyPresent() && living){
                    const auto& run=*dungeon;const auto id=run.actorId();
                    const auto& actor=attacks.at("actors").at(id);
                    const auto& animator=motionFor(run,run.enemyAsset(),residentStage());
                    const Pose pose{run.denizen,iron::angles(run.enemyYaw)};
                    const float speed=dt>0?length(run.denizen-previousPos)/dt:0.f;
                    const float power=balance.enemy(id).at("actions").at("attack").at("power").get<float>();
                    const double period=run.mimic.active>=0?.8:animator.advancePeriod(run.enemyAsset());
                    if(run.gait>.10f && run.attack.seconds<0 && target->staggerSeconds()<0 && period>0){
                        for(const auto& event:actor.at("movement").at("events")){
                            const double onset=std::fmod(event.at("frame").get<double>()/30.,period);
                            const auto before=std::floor((previousPhase-onset)/period);
                            const auto after=std::floor((run.phase-onset)/period);
                            if(after<=before)continue;
                            const auto point=run.mimic.active>=0?run.enemyCenter():animator.socket(run.enemyAsset(),pose,residentStage(),-1,false,event.at("socket"),1.f,run.phase,run.gait);
                            flash(false,event.at("fx").get<std::string>(),point,run.denizen-previousPos,{speed,power,float(period)});
                        }
                    }
                    // The immediate guard-break path already emits stagger_break.
                    // Dispatch only the remaining authored stagger events once.
                    const double stagger=target->staggerSeconds();
                    if(stagger>=0)for(const auto& event:actor.at("stagger").at("events")){
                        const auto fx=event.at("fx").get<std::string>();
                        const double onset=event.at("frame").get<double>()/30.;
                        if(fx=="stagger_break" || stagger<onset || stagger-dt>=onset)continue;
                        const auto point=run.mimic.active>=0?run.enemyCenter():animator.socket(run.enemyAsset(),pose,residentStage(),-1,false,event.at("socket"),1.f,run.phase,run.gait,stagger);
                        flash(false,fx,point,point-motion.head.p,{speed,power,float(onset)});
                    }
                }
                if(!rhythmEnabled && !dungeon->awaitingApproach)enemyAttacks(tacticalDt);
                if(dungeon->enemyPresent()){
                    const auto mode=dungeon->reaction.mode;
                    if(mode!=previousMode && mode!=LightBehaviour::Idle)
                        enemySound(mode==LightBehaviour::Retreat?"retreat":"alert",.78f);
                    enemyStride+=length(dungeon->denizen-previousPos);
                    if(enemyStride>=.65f){enemyStride-=.65f;enemySound("step",.58f);}
                }
            }
        }
        if(!paused){
            if(player.champion.health.current<healthAtStart){
                const bool wasSpell=runeCaster.active();
                sentence.onPlayerDamaged(reloadActionActive(),wasSpell);
                if(wasSpell)runeCaster.reset();
                foley("hurt",motion.head.p,.85f,SoundPriority::Foreground);
                if(dungeon)rupture(body({0,-.28f,-.16f}),{0,0,0},dungeon->layout.room().height(motion.head.p.x,motion.head.p.z),2);
                if(!player.champion.alive()){
                    for(int h=0;h<2;++h)if(auto id=inv.at(Place::Hand,h)){
                        auto drop=hands[h]?hands[h]->p:motion.head.p;
                        if(dungeon){
                            drop=dungeon->layout.room().closest(drop);
                            dungeon->groundDrop(id,drop);
                        }else drop.y=room.floorAt(drop);
                        inv.move(id,{Place::Ground,0,drop});
                        foley(itemCue(inv.items().at(id).key,"drop"),drop,.65f);
                    }
                    interrupt();dockBook();open=false;bolts.clear();
                }
            }
            exertionDelay=std::max(0.f,exertionDelay-dt);
            const auto& stamina=player.champion.stamina;
            if(!exertionDelay && stamina.current<stamina.maximum*.3f && length(bodyDelta)>.018f){
                foley("exert",motion.head.p,.65f);exertionDelay=3.5f;
            }
        }
        // The physical second hand steers the shaft. Render its palm on the
        // authored foregrip as the two tracked hands change their spacing.
        for(int h=0;h<2;++h){
            const int other=1-h;
            if(!grip[other].bracing || player.weapon(h).empty() || !grip[h].spring.initialized())continue;
            const auto brace=support(h);
            if(!brace)continue;
            auto socket=grip[h].spring.point(brace->first);
            const auto& weapon=profile(h);
            if(weapon.contains("feed") && weapon.at("feed").at("working")=="pump")
                socket=socket+rotate(grip[h].displayed.q,{0,0,.10f*grip[h].cock.progress});
            const auto adjustment=socket-hands[other]->p;
            if(input[other].grip)input[other].grip->p=input[other].grip->p+adjustment;
            if(input[other].aim)input[other].aim->p=input[other].aim->p+adjustment;
            for(auto& joint:input[other].optical)if(joint.positionValid)joint.pose.p=joint.pose.p+adjustment;
        }
        avatar.update(player,input,motion.head.p,bodyRotation(),paused && !deathMenu?0.f:dt,dungeon?dungeon->layout.room().height(motion.head.p.x,motion.head.p.z):room.floorAt(motion.head.p));
        draw();
    }
    float weaponClipDuration(const std::string& key,const std::string& clip)const{
        if(const auto* model=relic(key)){
            const auto& clips=model->entry.at("clips");
            if(auto it=clips.find(clip=="riposte"?"fire":clip);it!=clips.end())
                return (it->at("count").get<int>()-1)/model->entry.at("fps").get<float>();
        }
        return weaponMotion.duration(inv.definition(key).asset,clip);
    }
    float relicFrame(const RelicWeapon& weapon,const Item& item,int holding=-1)const{
        const auto opened=holding>=0?(grip[holding].cylinderTouch?grip[holding].cylinderTravel:
                                      grip[holding].breechVisual):float(item.breechOpen);
        if(opened>0 && weapon.entry.at("clips").contains("breech_open"))return weapon.clipFrame("breech_open",opened);
        if(holding>=0){
            const auto& g=grip[holding];
            if(!g.clip.empty()){
                const auto clip=g.clip=="riposte"?"fire":g.clip;
                const auto& clips=weapon.entry.at("clips");
                if(const auto it=clips.find(clip);it!=clips.end()){
                    const int length=it->at("count");
                    return weapon.clipFrame(clip,length>1?g.clipTime*weapon.entry.at("fps").get<float>()/(length-1):0.f);
                }
            }
            if(g.rifleLever.progress()>0)return weapon.clipFrame("rearm",.5f*g.rifleLever.progress());
        }
        return weapon.clipFrame("rest",0);
    }
    template<class Point,class Normal>
    void drawHeldRelic(const RelicWeapon& weapon,int h,const Item& item,float frame,
                       Point worldPoint,Normal worldNormal,bool reflected,Vec3 tint){
        const auto& g=grip[h];
        const bool rigid=paused || item.carriedOnly || g.drag || !g.spring.initialized();
        const auto pose=weaponPose(h);
        const auto finger=avatar.poses()[h].bones[hands::IndexProx].pose.p;
        const float t=1.f-g.spinTime/.48f;
        const auto spin=hands::axisAngle(rotate(g.displayed.q,{1,0,0}),
                                         g.spinTime>0?2*iron::pi*t*t*(3-2*t):0);
        const bool mirror=mirrorRelicPistol(h,item.key);
        auto position=[&](Vec3 p){
            p=mirrorLocal(p,mirror);
            auto v=rigid?hands::apply(pose,p):g.spring.point(p);
            return g.spinTime>0?finger+rotate(spin,v-finger):v;
        };
        weapon.draw(relicGeometry,frame,[&](Vec3 p){return worldPoint(position(p));},
            [&](Vec3 p,Vec3 n){
                p=mirrorLocal(p,mirror);n=mirrorLocal(n,mirror);
                auto v=rigid?rotate(pose.q,n):g.spring.direction(p,n);
                if(g.spinTime>0)v=rotate(spin,v);
                return worldNormal(p,v);
            },reflected!=mirror,tint,item.cylinderIndex);
    }
    void drawDouble(){
        const auto& run=*dungeon;
        const int damage=residentStage();
        const auto pose=Pose{run.denizen,iron::angles(run.enemyYaw+iron::pi,
            damage==4?-iron::pi*.49f:0.f)};
        const auto eyeHeight=avatar.skeleton().eyeHeight;
        const auto eye=motion.head.p;
        const auto undo=hands::inverse(bodyRotation());
        float swing=0;
        if(run.attack.seconds>=0){
            const auto& move=attacks.at("actors").at("warden").at(run.attack.counter?"counter":"attack");
            const float contact=move.at("activeFrames")[0].get<float>();
            const float end=move.at("recoveryFrames")[1].get<float>();
            const float frame=float(run.attack.seconds*30);
            if(frame<contact-5)swing=-.48f*frame/(contact-5);
            else if(frame<contact)swing=-.48f+1.80f*(frame-contact+5)*.20f;
            else swing=1.32f*std::clamp((end-frame)/(end-contact),0.f,1.f);
        }
        // Reflect the tracked arm mesh in sagittal space around the impostor's
        // shoulder. Its committed attack twists the copied pose independently.
        auto copy=[&](Vec3 world){
            Vec3 p=iron::rotate(undo,world-eye);
            p.x=-p.x;
            const Vec3 shoulder{p.x<0?-.18f:.18f,-.17f,0};
            const float turn=p.x<0?swing*.85f:-swing*.34f;
            p=shoulder+iron::rotate(iron::angles(0,turn),p-shoulder);
            return hands::apply(pose,p+Vec3{0,eyeHeight,0});
        };
        auto tarnish=[&](WorldMesh& batch,size_t first){
            for(size_t i=first;i<batch.size();++i){
                auto& c=batch[i].color;
                c={c.x*(.68f+.09f*damage),c.y*(.86f-.10f*damage),c.z*.98f};
            }
        };
        auto& armour=meshes[armourBatch];
        const auto first=armour.size();
        const Vec3 tint{.68f+.09f*damage,.86f-.10f*damage,.98f};
        if(psx){
            if(!psxMirror)psxMirror.emplace(assetsRoot);
            const auto& mirror=psx->prop("doppelganger_candle_novice");
            const float frame=psxFrame(mirror,damage,run.attack.seconds,target?target->staggerSeconds():-1.);
            psxMirror->draw(relicGeometry,*psx,player,pose,frame,tint);
        }
        for(auto part:{BodyPart::Head,BodyPart::Body,BodyPart::Legs}){
            auto asset=player.armourMesh(part);
            if(psx && (asset.empty() || psxWearable(asset)))continue;
            if(asset.empty()){
                const auto piece=part==BodyPart::Head?"head":part==BodyPart::Body?"body":"legs";
                asset=std::string("armour/assets/candle_novice/")+piece+".glb";
            }
            art.draw(armour,asset,pose,1,false,player.fabricCondition(part));
        }
        tarnish(armour,first);
        const auto& skin=avatar.mesh();
        const auto* sleeves=psxWearable(player.armourMesh(BodyPart::Arms));
        if(sleeves)drawPsxSleeves(relicGeometry,*sleeves,avatar,copy,true,tint);
        const size_t count=sleeves?avatar.bareVertexCount():skin.size();
        for(size_t i=0;i<count;i+=3){
            auto& batch=meshes[i<avatar.bareVertexCount()?skinBatch:armourBatch];
            const auto begin=batch.size();
            for(auto j:{0,2,1}){
                auto v=skin[i+j];v.position=copy(v.position);batch.push_back(v);
            }
            tarnish(batch,begin);
        }
        for(int h=0;h<2 && damage<4;++h){
            if(!hands[h])continue;
            const auto item=inv.at(Place::Hand,h);
            if(!item)continue;
            const auto& key=inv.items().at(item).key;
            const auto& def=inv.definition(key);
            if(def.kind!=Kind::Weapon)continue;
            if(const auto* model=relic(key)){
                const auto& held=inv.items().at(item);
                drawHeldRelic(*model,h,held,relicFrame(*model,held,h),copy,
                    [&](Vec3 local,Vec3 direction){
                        // Mirror each normal on the same side of the body as its vertex.
                        const auto world=hands::apply(weaponPose(h),local);
                        const float side=rotate(undo,world-eye).x>0?swing*.85f:-swing*.34f;
                        auto n=rotate(undo,direction);n.x=-n.x;
                        return rotate(pose.q,rotate(iron::angles(0,side),n));
                    },true,{.68f+.09f*damage,.86f-.10f*damage,.98f});
                continue;
            }
            auto& batch=meshes[wardBatch];const auto start=batch.size();
            art.draw(batch,def.asset,weaponPose(h));
            for(size_t i=start;i<batch.size();i+=3){
                for(int j=0;j<3;++j)batch[i+j].position=copy(batch[i+j].position);
                std::swap(batch[i+1],batch[i+2]);
            }
            tarnish(batch,start);
        }
    }
    void drawPackReadout() {
        auto& labels=meshes[menuBatch];
        // Inspect through the front of the pocket, from the same tracked grip
        // point used for picking. Projection onto the bag keeps stacked rows distinct.
        float best=1.f;
        uint64_t hovered=0;
        for(const auto& [id,item]:inv.items()){
            if(item.location.place!=Place::Pack)continue;
            const auto socket=cell(item.location.slot);
            for(int h=0;h<2;++h){
                if(!hands[h] || h==packHand || grip[h].drag)continue;
                const Vec3 local=rotate(hands::inverse(pack.q),hands[h]->p-socket);
                if(local.z<-.016f || local.z>.17f)continue;
                const float dx=local.x/.034f,dy=(local.y-.010f)/.033f;
                const float score=dx*dx+dy*dy+.045f*local.z/.17f;
                if(score<best){best=score;hovered=id;}
            }
        }
        const auto& hp=player.champion.health;
        auto facingEye=[&](Vec3 p){
            const auto sight=motion.head.p-p;
            return Pose{p,iron::angles(std::atan2(sight.x,sight.z),-std::atan2(sight.y,std::hypot(sight.x,sight.z)))};
        };
        const auto vital=facingEye(doll({0,-.169f,.021f}));
        gothicLine(labels,vital,"HEALTH "+std::to_string(hp.current)+" OF "+std::to_string(hp.maximum),
                   0,0,.00193f);
        box(labels,vital,{0,-.026f,0},{.085f,.0045f,.001f},{.18f,.095f,.075f});
        const float fraction=float(hp.current)/std::max(1,hp.maximum);
        if(fraction>0)
            box(labels,vital,{-.082f*(1-fraction),-.026f,.0015f},{.082f*fraction,.0028f,.001f},{.91f,.20f,.13f});
        if(hovered){
            const auto& item=inv.items().at(hovered);
            const auto& info=inv.definition(item.key);
            const auto pocket=Pose{cell(item.location.slot),pack.q};
            box(meshes[flatBatch],pocket,{0,-.021f,.021f},{.024f,.0018f,.0018f},brass);
            const auto hem=facingEye(hands::apply(pack,{0,-.239f,.052f}));
            float y=0;
            auto line=[&](std::string text,float pixel){
                for(char& c:text)if(c>='a' && c<='z')c=char(c-'a'+'A');
                gothicLine(labels,hem,text,y,0,pixel);
                y-=.027f;
            };
            line(info.name,std::min(.00235f,.345f/(8*info.name.size())));
            if(item.durability<100){
                const char* condition=item.durability==0?"RUINED":item.durability<35?"FAILING":"WORN";
                line(std::string(condition)+" - BASE RATINGS",.00185f);
            }
            // Wrap on words at the width of the sack. Even long weapon family
            // names and added armour pockets stay legible at hand-held scale.
            std::istringstream words(info.description);
            std::string row,word;
            while(words>>word){
                if(!row.empty() && row.size()+1+word.size()>24){line(row,.00185f);row.clear();}
                if(!row.empty())row+=" ";
                row+=word;
            }
            if(!row.empty())line(row,.00185f);
        }
    }
    static void drawChambers(WorldMesh& mesh,Pose receiver,const Item& item,int capacity,bool cylinder,bool exposed,float chamberRadius=.017f,bool topOrigin=false,float indexPhase=0.f){
        const Vec3 blued{.112f,.135f,.146f},iron{.22f,.245f,.25f};
        if(cylinder){
            if(!exposed)return;
            receiver.q=iron::compose(receiver.q,hands::axisAngle({1,0,0},iron::pi*.5f));
        }else{
            const float half=.010f*capacity;
            box(mesh,receiver,{-.020f,.018f,.031f-half},{.015f,.015f,half+.003f},blued);
            box(mesh,receiver,{-.013f,0,.01f},{.025f,.015f,.025f},iron);
        }
        const float r=(capacity<=1 || chamberRadius<=0.f)?0.f:chamberRadius;
        const float rimScale=cylinder?(capacity<=1?.66f:std::min(.66f,(.42f*2.f*iron::pi*r/float(capacity))/.011f)):1.f;
        for(int i=0;i<capacity;++i){
            const float angle=topOrigin?pistol::slotAngle(item.cylinderIndex+indexPhase,i,capacity):
                              capacity>1?2*iron::pi*(i+indexPhase)/capacity:0.f;
            Vec3 center=cylinder?Vec3{r*std::sin(angle),.00045f,(topOrigin?-1.f:1.f)*r*std::cos(angle)}:
                Vec3{-.020f,.0338f,.021f-.020f*i};
            // The queue head is the presented chamber; after firing it moves
            // to the next physical slot only when the pistol is cocked again.
            const int first=cylinder?pistol::headSlot(item.cylinderIndex,item.headAhead,capacity):0;
            const int ordinal=(i-first+capacity)%capacity;
            const bool loaded=ordinal<int(item.magazine.size());
            const int behind=(first-i-1+capacity)%capacity;
            const bool spent=!loaded && (cylinder?behind<item.spent:i<int(item.magazine.size())+item.spent);
            const Vec3 primer=loaded?loadType(item.magazine[ordinal]).colour:spent?Vec3{.25f,.17f,.09f}:Vec3{.024f,.018f,.016f};
            const auto raised=center+Vec3{0,.0015f,0};
            for(int side=0;side<8;++side){
                auto rim=[&](int n){const float a=n*(iron::pi/4);return Vec3{std::cos(a),0,-std::sin(a)};};
                const auto a=rim(side)*rimScale,b=rim(side+1)*rimScale;
                for(auto p:{center+a*.011f,center+b*.011f,center+b*.0083f,center+a*.011f,center+b*.0083f,center+a*.0083f})
                    mesh.push_back({hands::apply(receiver,p),brass});
                for(auto p:{raised,raised+a*.0082f,raised+b*.0082f})
                    mesh.push_back({hands::apply(receiver,p),primer,0,0,loaded?3.f:0.f});
            }
            if(loaded)box(mesh,receiver,raised+Vec3{0,.0008f,0},{.0020f*rimScale/.66f,.0008f,.0020f*rimScale/.66f},brass);
        }
    }
    void drawRelicLoads(int hand,Pose pose,const Item& item,const ItemDef& definition,float frame,bool active){
        const auto* model=relic(item.key);
        if(!model || !definition.magazineCapacity)return;
        auto& mesh=meshes[flatBatch];
        const auto& gun=profileFor(item.key);
        // Held relic vertices are drawn through the spring, so seat markers in
        // that same deformed space instead of the undistorted controller pose.
        if(active && hand>=0)pose.p=grip[hand].spring.point({});
        if(definition.pistol){
            const bool exposed=item.breechOpen || (hand>=0 && grip[hand].breechVisual>.15f);
            if(exposed){
                const auto cylinder=model->tag("tag_cylinder",frame).value_or(pistolCylinderPivot(gun));
                const auto& mechanism=model->entry.at("mechanism");
                const float scale=mechanism.at("cylinder_scale");
                const float outer=mechanism.at("drum_radius_m");
                const float radius=.61f*outer;
                const int capacity=definition.magazineCapacity;
                const float bore=std::min(.23f*outer,.72f*iron::pi*radius/capacity)*.78f;
                const int first=pistol::headSlot(item.cylinderIndex,item.headAhead,capacity);
                const auto base=model->cylinderBaseIndex(frame,item.cylinderIndex);
                const auto turn=hands::axisAngle({0,0,-1},base*2*iron::pi/capacity);
                const bool mirror=mirrorRelicPistol(hand,item.key) ||
                    (hand<0 && item.location.place==Place::Hip && item.location.slot==0 && mirrorRelicPistol(0,item.key));
                auto point=[&](Vec3 local){
                    const auto p=mirrorLocal(cylinder+rotate(turn,model->tagDirection("tag_cylinder",frame,local)),mirror);
                    return active && hand>=0?grip[hand].spring.point(p):hands::apply(pose,p);
                };
                for(int slot=0;slot<capacity;++slot){
                    const int ordinal=(slot-first+capacity)%capacity;
                    if(ordinal>=int(item.magazine.size()))continue;
                    const float angle=-2*iron::pi*float(slot)/capacity;
                    const Vec3 center{-radius*std::cos(angle),radius*std::sin(angle),(.024f+.0030f)*scale};
                    const auto colour=loadType(item.magazine[ordinal]).colour;
                    for(int j=0;j<8;++j){
                        const float a=2*iron::pi*j/8,b=2*iron::pi*(j+1)/8;
                        const Vec3 edgeA{bore*std::cos(a),bore*std::sin(a),0};
                        const Vec3 edgeB{bore*std::cos(b),bore*std::sin(b),0};
                        for(const auto p:{center,center+(mirror?edgeB:edgeA),center+(mirror?edgeA:edgeB)})
                            mesh.push_back({point(p),colour,0,0,3.f});
                    }
                }
            }
        }else if(Inventory::leverRifle(item.key)){
            drawRifleLoads(mesh,pose,vec(gun.at("contacts").at("glyphMount")),item.magazine);
        }
        if(active && hand>=0 && grip[hand].reload.stage!=ReloadGesture::Empty && hands[1-hand]){
            const auto& carrying=avatar.poses()[1-hand];
            drawHeldCartridge(grip[hand].carriedRound,carrying,
                grip[hand].reload.stage==ReloadGesture::Seat?std::optional<iron::Quaternion>{pose.q}:std::nullopt);
        }
    }
    void drawRestingChambers(WorldMesh& mesh,Pose pose,const Item& item,const ItemDef& definition,Vec3 offset,float indexPhase=0.f)const{
        if(!definition.magazineCapacity)return;
        const auto& gun=profileFor(item.key);
        pose.p=hands::apply(pose,definition.pistol?pistolCylinderFace(gun)+offset:vec(gun.at("contacts").at("interceptDisk").at("center")));
        drawChambers(mesh,pose,item,definition.magazineCapacity,definition.pistol,length(offset)>.03f,
                     definition.pistol?pistolChamberRadius(gun,definition.magazineCapacity):.017f,
                     definition.pistol && gun.at("contacts").contains("cylinderOpenSide"),indexPhase);
    }
    void drawRangedAction(int h,bool chambered,WorldMesh& mesh){
        const auto id=inv.at(Place::Hand,h);
        if(id && Inventory::leverRifle(inv.items().at(id).key)){
            drawRifleLoads(mesh,grip[h].displayed,vec(profile(h).at("contacts").at("glyphMount")),inv.items().at(id).magazine);
            return;
        }

        const auto& g=grip[h];
        const auto& action=g.reload;
        const auto& family=profile(h).at("family");
        const auto receiver=g.spring.point(breech(h));
        const auto q=g.displayed.q;
        auto at=[&](Vec3 local){return receiver+rotate(q,local);};
        const float workingTravel=std::max(g.cock.progress,g.cock.wristTravel);
        const float tension=chambered?1.f:workingTravel;
        const auto steel=Vec3{.39f,.42f,.46f};
        if(family=="crossbow"){
            // String and nock follow the support hand through the draw.
            const auto ends=vec(profile(h).at("contacts").at("returnSocket").at("center"))-breech(h);
            const float span=std::clamp(length(ends)*.38f,.08f,.20f);
            const auto centre=at({0,.012f,ends.z*.48f+tension*.16f});
            for(float sign:{-1.f,1.f})rod(mesh,at({sign*span,0,ends.z*.48f}),centre,.003f,brass);
        }else if(family=="pistol"){
            if(!profile(h).at("contacts").contains("cylinderOpenSide")){
                const auto pivot=at({.020f,.010f,.025f});
                const auto thumb=at({.020f,.045f,.018f+tension*.032f});
                rod(mesh,pivot,thumb,.006f,brass);
                rod(mesh,thumb,thumb+rotate(q,{0,0,.012f}),.005f,steel);
            }
        }else if(profile(h).at("feed").at("working")=="pump"){
            const auto support=g.spring.point(vec(profile(h).at("contacts").at("supportGrip")));
            const auto off=rotate(q,{0,-.023f,.10f*workingTravel});
            box(mesh,{support+off,q},{},{.026f,.018f,.045f},brass);
        }else if(profile(h).at("feed").at("working")=="lever"){
            const auto pivot=hands::apply(g.displayed,{0,-.035f,.015f});
            const auto leverQ=iron::compose(q,hands::axisAngle({1,0,0},-1.f*workingTravel));
            const auto front=pivot+rotate(leverQ,{0,-.03f,-.09f});
            rod(mesh,pivot,front,.006f,brass);
            rod(mesh,front,front+rotate(leverQ,{0,.03f,0}),.005f,brass);
        }else{
            // The breech stands open on an empty chamber, then slides home.
            const auto bolt=at({.030f,.012f,.045f*(1.f-tension)});
            rod(mesh,bolt,bolt+rotate(q,{.031f,-.008f,0}),.006f,steel);
            box(mesh,{bolt,q},{},{.008f,.009f,.022f},brass);
        }
        const auto& item=inv.items().at(inv.at(Place::Hand,h));
        const int capacity=inv.definition(item.key).magazineCapacity;
        Pose feedPose{receiver,q};
        bool exposed=item.breechOpen;
        if(family=="pistol"){
            const float travel=g.cylinderTouch?g.cylinderTravel:g.breechVisual;
            feedPose.p=g.spring.point(pistolCylinderFace(profile(h))+weaponMotion.cylinderTravel(inv.definition(item.key).asset,pistolTravelHand(profile(h),h),travel));
            exposed=length(feedPose.p-receiver)>.03f;
            if(travel>0 && !profile(h).at("contacts").contains("cylinderOpenSide")){
                const auto pivot=at({0,-.082f,-.032f});
                rod(mesh,pivot,feedPose.p+rotate(q,{0,0,-.032f}),.004f,steel);
            }
        }else if(item.breechOpen){
            feedPose.p=at({0,.012f,.045f});
            rod(mesh,receiver,feedPose.p,.007f,steel);
        }
        drawChambers(mesh,feedPose,item,capacity,family=="pistol",exposed,
                         family=="pistol"?pistolChamberRadius(profile(h),capacity):.017f,
                         family=="pistol" && profile(h).at("contacts").contains("cylinderOpenSide"),
                         family=="pistol"?visibleCylinderIndex(item,g,inv.definition(item.key))-item.cylinderIndex:0.f);
        if(action.stage!=ReloadGesture::Empty && hands[1-h]){
            const auto& carrying=avatar.poses()[1-h];
            drawHeldCartridge(g.carriedRound,carrying,
                action.stage==ReloadGesture::Seat?std::optional<iron::Quaternion>{q}:std::nullopt);
        }else if(chambered && family=="crossbow"){
            const auto tail=at({0,.018f,0});
            rod(mesh,tail,tail+rotate(q,{0,0,-.14f}),.0035f,loadType(item.magazine.front()).colour);
        }
    }
    void drawPackModel(Pose pose,bool unfolded){
        if(rhythmEnabled && psx && psx->hasPickup("trail_sack")){
            const auto& model=psx->pickup("trail_sack");
            pose.q=iron::compose(pose.q,iron::angles(iron::pi));
            const float frame=unfolded ? model.clipFrame("unfold",psxPackUnfold) : model.clipFrame("held_folded",0.f);
            model.place(relicGeometry,pose,frame);
        }else art.drawSack(meshes[sackBatch],pose,unfolded);
    }
    struct ParchmentInk {
        WorldMesh local;
        int room=-1;
        uint64_t geometry=0;
        size_t explored=0;
        std::string_view progress,discipline;
    } parchmentInk;
    void drawChart(WorldMesh& flat){
        const auto& layout=dungeon->layout;
        auto& ink=parchmentInk;
        const auto progress=parchment::progressNote(layout);
        const auto discipline=parchment::calling(player.champion);
        if(ink.room!=layout.index() || ink.geometry!=meshSerial ||
           ink.explored!=dungeon->explored.size() || ink.progress!=progress || ink.discipline!=discipline){
            ink.local.clear();
            parchment::draw(ink.local,{},layout,dungeon->explored,player.champion,
                            dungeonStyleName(layout.room().level));
            ink.room=layout.index();
            ink.geometry=meshSerial;
            ink.explored=dungeon->explored.size();
            ink.progress=progress;
            ink.discipline=discipline;
        }
        for(auto mark:ink.local){
            mark.position=hands::apply(pack,mark.position);
            flat.push_back(mark);
        }
    }
    void drawPack() {
        auto& flat=meshes[2];
        const bool unfolded=packHand<0 && !(obscuredPackHand>=0 && reacquirePack>0);
        drawPackModel(pack,unfolded);
        // The map's animated panel is tilted until the unfold clip ends.
        const bool panelReady=unfolded && (!rhythmEnabled || !psx || psxPackUnfold>=.999f);
        if(panelReady && dungeon)drawChart(flat);
        else if(panelReady)gothicLine(flat,pack,"UNCHARTED",.267f,.018f,.0021f,{.16f,.074f,.022f});
        const int limit=inv.capacity();
        for(int i=0;i<Inventory::maxSlots;++i) {
            if(i>=limit && !inv.at(Place::Pack,i))continue;
            // A stitched leather keeper stands proud of the lining. Both ends turn
            // back into the fabric so the cell reads as a loop from the side.
            Pose loop{cell(i),pack.q};
            constexpr Vec3 edge[]={{-.028f,-.002f,-.021f},{-.024f,-.010f,.001f},
                                   {-.017f,-.015f,.010f},{.017f,-.015f,.010f},
                                   {.024f,-.010f,.001f},{.028f,-.002f,-.021f}};
            const Vec3 tint=i>=limit?Vec3{.79f,.24f,.12f}:Vec3{1,1,1};
            for(int j=0;j<5;++j) {
                for(int k:{0,1,2,0,2,3}) {
                    auto v=edge[j+(k==1 || k==2)];
                    const bool top=k>=2;
                    v.y+=top?.003f:-.006f;
                    auto& out=meshes[sackBatch];
                    out.push_back({hands::apply(loop,v),tint,top?.519f:.732f,.392f+(j+(k==1||k==2))*.043f,2});
                }
            }
            for(int sign:{-1,1})
                box(flat,loop,{sign*.026f,-.002f,-.018f},{.0026f,.0026f,.002f},brass);
        }
        // The projection stands beside the bag. Separate articulated contours keep the
        // arm, chest and belt targets distinguishable even in monochrome.
        auto bone=[&](Vec3 a,Vec3 b,float r){rod(flat,doll(a),doll(b),r,ghost);};
        auto block=[&](Vec3 pos,Vec3 half){box(flat,{doll(pos),pack.q},{},half,ghost);};
        block({0,.135f,0},{.026f,.030f,.018f});
        bone({0,.111f,0},{0,.079f,0},.009f);
        bone({-.044f,.082f,0},{.044f,.082f,0},.009f);
        for(int s:{-1,1}) {
            bone({s*.043f,.080f,0},{s*.028f,.003f,0},.006f);
            bone({s*.043f,.08f,0},{s*.075f,.030f,0},.008f);
            bone({s*.075f,.030f,0},{s*.088f,-.002f,.006f},.009f);
            bone({s*.019f,-.004f,0},{s*.027f,-.070f,0},.011f);
            bone({s*.027f,-.070f,0},{s*.032f,-.133f,0},.008f);
            box(flat,{rack(s>0),pack.q},{},{.019f,.026f,.008f},brass);
        }
        bone({-.027f,.001f,0},{.027f,.001f,0},.01f);
        auto& a=meshes[armourBatch]; Pose origin{doll({0,-.142f,0}),pack.q};
        for(int i=0;i<4;++i) {
            auto key=player.armourMesh(static_cast<BodyPart>(i));
            const int wear=player.fabricCondition(static_cast<BodyPart>(i));
            if(auto piece=psxWearable(key))piece->placeArmour(relicGeometry,origin,.151f,false,true,wear);
            else if(!key.empty()) art.draw(a,key,origin,.151f,false,wear);
            box(flat,{armourSpot(i),pack.q},{0,0,.021f},{.008f,.008f,.004f},chalk);
        }
        // A split red cut with bright stitch guides stays legible through worn
        // armour. Only the four actual suture targets can produce this mark.
        auto& wounds=meshes[menuBatch];
        for(int i=0;i<4;++i){
            const auto part=static_cast<BodyPart>(i);
            if(!player.champion.wounded(part))continue;
            const Pose site{armourSpot(i),pack.q};
            auto cut=[&](Vec3 a,Vec3 b,float width,Vec3 color){parchment::stroke(wounds,site,a,b,width,color);};
            cut({-.016f,-.018f,.041f},{.001f,-.001f,.041f},.009f,{.96f,.08f,.06f});
            cut({.001f,-.001f,.041f},{.016f,.018f,.041f},.009f,{.96f,.08f,.06f});
            for(float t:{-.009f,0.f,.009f})for(float side:{-1.f,1.f})
                cut({t+side*.008f,t-side*.007f,.042f},{t+side*.004f,t-side*.003f,.042f},
                    .0028f,{1.f,.83f,.53f});
        }
        if(std::any_of(player.champion.wounds.begin(),player.champion.wounds.end(),[](bool cut){return cut;}))
            gothicLine(wounds,{doll({0,-.217f,.04f}),pack.q},"SUTURE",0,0,.0016f,{1.f,.65f,.54f});
        drawPackReadout();
    }
    void draw() {
        relicGeometry.clear();
        for(auto& batch:meshes)batch.clear();
        if(dungeon && !mappedFeatures.empty()){
            auto& batch=meshes[wardBatch];
            // Use the same rigid pose as both tracked eyes each frame, including aboard a moving deck.
            const auto frame=trackedWorld(Pose{});
            for(auto vertex:mappedFeatures){
                vertex.position=hands::apply(frame,vertex.position);
                batch.push_back(vertex);
            }
        }
        auto& flat=meshes[2];
        if(dungeon && !paused){
            service::drawDust(flat,dungeon->light,dungeon->layout.room(),motion.head);
            drawRoomEffects(flat);
            // The legacy lantern uses a separate effect mesh. The PSX lantern
            // has an animated shutter and only needs the actual light.
            for(int h=0;h<2;++h){
                const auto id=inv.at(Place::Hand,h);
                if(!id || !hands[h] || !dungeon->burning[h])continue;
                const auto& item=inv.items().at(id);
                if(item.key!="pilgrim_lantern" || item.incensed || psxPickup(item.key))continue;
                const auto lamp=heldProp(h,item.key);
                Vec3 f,r,u;combatfx::basis(rotate(hands[h]->q,{0,0,-1}),f,r,u);
                const auto wick=hands::apply(lamp,{0,.115f,0});
                const float flicker=.88f+.12f*std::sin(float(std::fmod(dungeon->time,2*iron::pi))*7.f);
                retroEffects.draw(flat,"fx_lantern_cone",wick+f*.08f,r*-1.f,u,f,{.10f,.10f,.16f},flicker);
            }
        }
        if(dungeon)drawPsxChests();
        if(dungeon)for(bool second:{false,true})if(dungeon->mimic.revealed[int(second)]){
            const auto mount=second?dungeon->art.secondChest:dungeon->art.chest;if(!mount)continue;
            const auto start=flat.size();const auto center=mount->latch+mount->inward*.025f+Vec3{0,.06f,0};
            for(float side:{-.11f,.11f})rod(flat,center+mount->along*side,center+mount->along*side+Vec3{0,.035f,0},.012f,{1.f,.12f,.035f});
            for(size_t i=start;i<flat.size();++i)flat[i].textured=3;
        }
        if(!paused && !open)runeCaster.draw(meshes[playerRuneBatch],rhythmEnabled && dungeon?rhythmClock.pulse():0.f);
        if(dungeon)drawPhantomWalls(meshes[phantomWallBatch]);
        if(!dungeon){
        for(int x=-2;x<2;++x)for(int z=-2;z<2;++z)
            box(flat,{}, {x+.5f,-.03f,z+.5f},{.495f,.03f,.495f},
                (x+z)%2?Vec3{.105f,.105f,.111f}:Vec3{.14f,.137f,.13f});
        box(flat,{}, {0,.15f,room.minZ},{2,.15f,.025f},{.15f,.135f,.12f});
        box(flat,{}, {0,.15f,room.maxZ},{2,.15f,.025f},{.15f,.135f,.12f});
        for(float x:{room.minX,room.maxX}) box(flat,{}, {x,.15f,0},{.025f,.15f,2},{.15f,.135f,.12f});
        for(const auto& p:room.platforms)
            box(flat,{}, {(p.minX+p.maxX)/2,p.top/2,(p.minZ+p.maxZ)/2},
                {(p.maxX-p.minX)/2,p.top/2,(p.maxZ-p.minZ)/2},{.18f,.165f,.16f});
        for(auto p:room.holds) box(flat,{},p,{.070f,.026f,.047f},brass);
        art.draw(meshes[0],"assets/warden.glb",{practiceBase,{}});
        }else if(dungeon->inhabited && (!dungeon->awaitingSpawn || dungeon->cleared.contains(dungeon->residentKey()))){
            const auto& run=*dungeon;
            const int stage=residentStage();
            const Pose pose{run.denizen,iron::angles(run.enemyYaw)};
            const auto start=meshes[0].size();
            const bool psxMimic=rhythmEnabled && psx && run.mimic.active>=0;
            const auto* psxModel=run.mimic.active<0 && !run.isDouble()?psxEnemy(run.residentKey()):nullptr;
            if(psxMimic){
                const auto& model=psx->prop(psxFloorProp("mimic",run.layout.room().level));
                float frame=model.clipFrame("awaken",1.f);
                if(stage>=4 || target->staggerSeconds()>=0)frame=model.clipFrame("stagger",stage>=4?1.f:std::clamp(float(target->staggerSeconds()),0.f,1.f));
                else if(run.attack.seconds>=0)frame=model.clipFrame("bite_lunge",std::clamp(float(run.attack.seconds/.8),0.f,1.f));
                model.place(relicGeometry,psxPose(run.denizen,run.enemyYaw),frame,.75f);
            }else if(run.mimic.active>=0){
                mimic_art::draw(meshes[0],pose,run.attack.seconds);
            }else if(run.isDouble())drawDouble();
            else if(psxModel)psxModel->place(relicGeometry,psxPose(run.denizen,run.enemyYaw),psxFrame(*psxModel,stage,run.attack.seconds,target->staggerSeconds(),true,run.gait),psxScale(*psxModel));
            else motionFor(run,run.enemyAsset(),stage).draw(meshes[0],art,run.enemyAsset(),pose,1.f,stage==4?0:run.phase,stage==4?0:run.gait,std::min(3,stage),run.attack.seconds,run.attack.counter,target->staggerSeconds());
            const auto found=run.wounds.find(run.residentKey());
            const Pose* detached=found!=run.wounds.end() && found->second.severedAt?&*found->second.severedAt:nullptr;
            const float peak=run.attack.counter?20.f:28.f;
            const float reach=std::max(0.f,1.f-std::abs(float(run.attack.seconds*30)-peak)/8.f);
            if(!psxModel && run.mimic.active<0 && !run.isDouble())injuries.apply(meshes[0],start,run.actorId(),pose,stage,run.time,reach,detached);
            if(!rhythmEnabled && !paused && run.attack.seconds>=0 && run.enemyPresent() && player.champion.alive()){
                const auto& move=attacks.at("actors").at(run.actorId()).at(run.attack.counter?"counter":"attack");
                const float frame=float(run.attack.seconds*30);
                const auto& active=move.at("activeFrames");
                const float until=std::clamp(1.f-frame/active[0].get<float>(),0.f,1.f);
                const melee::Plane plane(motion.head);
                const auto center=melee::guideCenter(motion.head);
                if(!run.attack.released){
                    const float beatsLeft=(active[0].get<float>()-frame)/float(30.*run.attack.rate*cadence::beat);
                    melee::beatAccent(meshes[meleeCueBatch],center,plane,beatsLeft,cadence::pulse(run.time));
                    const auto element=run.attack.element;
                    const char* tell=element==DamageType::Fire?"FLAME":element==DamageType::Poison?"VENOM":element==DamageType::Magic?"ARCANE":"";
                    if(*tell)melee::word(meshes[meleeCueBatch],center+plane.up*.22f,plane,tell,.0048f);
                }
                if(run.partner && partnerTarget && partnerTarget->health()>0 && !run.attack.released){
                    std::string label=run.actorId();
                    for(char& ch:label)ch=ch=='_'?' ':char(std::toupper(static_cast<unsigned char>(ch)));
                    label+="  ";label+=threatSide(motion.head,run.enemyCenter());
                    melee::word(meshes[meleeCueBatch],center+plane.up*.26f,plane,label,.0035f);
                }
                const bool dodged=move.at("response")=="evade_sideways" && run.attack.meleeResolved && run.attack.dodge.clear();
                if(run.attack.damage && frame<active[1].get<float>()+12)
                    melee::word(meshes[meleeCueBatch],center,plane,"HIT "+std::to_string(run.attack.damage)+" HP",.007f);
                if(!run.attack.meleeResolved || ((run.attack.blocked || dodged) && frame<active[1].get<float>()+8)){
                    if(move.contains("pattern") && !run.attack.released){
                        const auto origin=enemySocket(run,pose,stage,run.attack.seconds,run.attack.counter,"weapon");
                        auto& cue=meshes[meleeCueBatch];
                        melee::volley(cue,origin,melee::Plane(run.attack.aim,run.denizen),until);
                        retroEffects.draw(cue,"emitter_tell_ring",origin,plane.right,plane.up,plane.forward*-1.f,{.20f,.20f,.05f},.7f);
                        const auto lane=iron::unit(run.attack.safeLane);
                        melee::arrow(cue,center,lane,iron::unit(iron::cross(plane.forward,lane),plane.up),.15f,melee::ice);
                        melee::word(cue,center-plane.up*.17f,plane,"EVADE OR PARRY",.0045f);
                    }else if(move.contains("guardAxisByInjuryStage")){
                        const auto axis=plane.direction(vec(move.at("guardAxisByInjuryStage").at(std::min(stage,3))));
                        const auto along=iron::unit(axis,plane.up);
                        const auto across=iron::unit(iron::cross(plane.forward,along),plane.right);
                        retroEffects.draw(meshes[meleeCueBatch],"cue_block_rail",center,along,across,iron::unit(iron::cross(along,across),plane.forward),{.44f,.14f+.05f*std::clamp(until,0.f,1.f),.06f},.65f);
                        melee::guard(meshes[meleeCueBatch],center,axis,plane,until,run.attack.blocked,run.attack.guardAligned,length(center-meleeContact())>.01f);
                    }else if(move.at("response")=="evade_sideways"){
                        const auto physicalSide=rotate(iron::angles(run.layout.yaw()),run.attack.dodge.axis);
                        auto axis=plane.right*iron::dot(physicalSide,plane.right)+plane.up*iron::dot(physicalSide,plane.up);
                        const bool depth=iron::length(axis)<.55f;
                        axis=depth?plane.up*(iron::dot(physicalSide,plane.forward)>=0?1.f:-1.f):iron::unit(axis);
                        const auto across=iron::unit(iron::cross(axis,plane.forward),plane.up);
                        retroEffects.draw(meshes[meleeCueBatch],"cue_dodge_arrows",center,axis,across,iron::unit(iron::cross(axis,across),plane.forward),{.33f+.02f*(1.f-std::clamp(until,0.f,1.f)),.16f,.04f},.7f);
                        melee::evade(meshes[meleeCueBatch],center,plane,until,run.attack.dodge.progress,dodged,physicalSide);
                    }
                }
            }
            for(const auto& b:run.attack.bolts)if(b.age>=b.delay){
                const auto& sprite=sprites.combat.at(b.marked?"bolt_catch":"bolt_hazard");
                const auto velocity=(b.to-b.from)*(1.f/b.duration);
                const AttackDynamics fx{length(velocity),b.power,b.duration};
                retroProjectile(flat,b.position,velocity,sprite.diameter*fx.width(),b.age-b.delay,b.marked?"catch":"hazard",motion.head.p-b.position);
            }
        }
        drawRhythmFlanks();
        if(dungeon && dungeon->partner && partnerTarget){
            const auto& run=*dungeon;
            const int stage=injuryStage(partnerTarget->health(),partnerTarget->maximumHealth());
            const Pose pose{*run.partner,iron::angles(run.partnerYaw)};
            const auto start=meshes[0].size();
            const auto* psxModel=psxEnemy(run.residentKey(true));
            if(psxModel)psxModel->place(relicGeometry,psxPose(*run.partner,run.partnerYaw),psxFrame(*psxModel,stage,-1,partnerTarget->staggerSeconds(),false),psxScale(*psxModel,art.height(run.enemyAsset(true))));
            else motionFor(run,run.enemyAsset(true),stage).draw(meshes[0],art,run.enemyAsset(true),pose,1.f,stage==4?0:run.time,.0f,std::min(stage,3));
            const auto wound=run.wounds.find(run.residentKey(true));
            const Pose* detached=wound!=run.wounds.end() && wound->second.severedAt?&*wound->second.severedAt:nullptr;
            if(!psxModel)injuries.apply(meshes[0],start,run.actorId(true),pose,stage,run.time,0,detached);
        }
        if(dungeon){
            const auto& chamber=dungeon->layout.room();
            if(dungeon->art.mirror && !dungeon->isDouble())
                markFalseGlass(flat,*dungeon->art.mirror,dungeon->glass.warning);
            traversal_art::drawObstacle(meshes[0],chamber.obstacle);
            if(chamber.needles)traversal_art::drawNeedles(meshes[0],*chamber.needles);
            if(chamber.hazard)traversal_art::drawHazard(meshes[0],*chamber.hazard,dungeon->layout.hazardMotion());
            if(chamber.platform)traversal_art::drawPlatform(meshes[0],*chamber.platform);
            drawFoldDoors(dungeon->art,motion.head.p,meshes[0]);
            dungeon->spray.draw(flat,motion.head);
        }
        if(hasTarget() && target->health()>0 && (!dungeon || target->exposed() || hitSignal>0)){
            if(target->counterOpening() && !counterWeapon.empty()){
                if(!rhythmEnabled && !paused && meshes[meleeCueBatch].empty()){
                    const melee::Plane plane(motion.head);
                    const auto direction=counterDirection();
                    const bool thrust=iron::dot(direction,plane.forward)>.95f;
                    const auto across=iron::unit(iron::cross(plane.forward,direction),plane.right);
                    const auto ribbonX=direction*.3746066f-across*.9271839f;
                    const auto ribbonY=direction*.9271839f+across*.3746066f;
                    retroEffects.draw(meshes[meleeCueBatch],thrust?"cue_thrust_arches":"cue_cut_ribbon",melee::guideCenter(motion.head),
                                      thrust?plane.right:ribbonX,thrust?plane.up:ribbonY,
                                      thrust?plane.forward*-1.f:iron::unit(iron::cross(ribbonX,ribbonY),plane.forward),{.20f,.20f,.08f},.65f);
                    melee::word(meshes[meleeCueBatch],melee::guideCenter(motion.head)+plane.up*.20f,plane,"STUNNED",.0058f);
                    melee::counter(meshes[meleeCueBatch],melee::guideCenter(motion.head),counterDirection(),melee::Plane(motion.head),
                        length(melee::guideCenter(motion.head)-counterCenter())>.01f);
                }
            }else{
                if(target->exposed()){
                    const auto point=weakpointCenter();
                    if(!rhythmEnabled && !paused && (!dungeon || dungeon->layout.room().lineOfSight(motion.head.p,point)))
                        melee::weakpoint(meshes[meleeCueBatch],point,counterPlane(),dungeon?std::sin(dungeon->time*8):0);

                }else if(dungeon && hitSignal>0 && meshes[meleeCueBatch].empty()){
                    melee::word(meshes[meleeCueBatch],melee::guideCenter(motion.head),melee::Plane(motion.head),
                                "GUARD "+std::to_string(target->guard()),.0055f);
                }else if(!dungeon || hitSignal>0)
                    box(flat,{},targetCenter()+Vec3{0,0,.19f},{.06f,.06f,.013f},hitSignal>0?chalk:ghost);
            }
        }
        if(dungeon){
            if(const auto* car=dungeon->layout.carrier()){
                const float r=car->halfWidth;
                const Vec3 deck{car->center.x,car->deckY,car->center.z};
                traversal_art::drawCarrier(meshes[wardBatch],*car);
                const auto first=flat.size();
                box(flat,{},deck+Vec3{r*.93f,1.27f,r*.93f},{.031f,.057f,.031f},car->moving?brass:ghost);
                for(size_t i=first;i<flat.size();++i)flat[i].textured=3;
            }
            if(dungeon->light.flash>.35f){
                for(const auto& fixture:dungeon->art.fixtures)if(fixture.kind==FixtureKind::Window){
                    const auto end=fixture.position-fixture.inward*3.6f;
                    const auto start=end+Vec3{.19f,3.6f,.16f};
                    auto from=start;const auto first=flat.size();
                    for(int i=1;i<=6;++i){
                        auto to=start+(end-start)*(i/6.f)+Vec3{(i%2?.24f:-.17f),0,.08f*(i%3)};
                        rod(flat,from,to,.018f,{1,.94f,1});
                        if(i==3)rod(flat,to,to+Vec3{.55f,-.62f,.18f},.011f,{.73f,.83f,1});
                        from=to;
                    }
                    for(auto i=first;i<flat.size();++i)flat[i].textured=3;
                    break;
                }
            }
        }
        if(dungeon && dungeon->layout.complete()){
            const auto p=dungeon->layout.room().exit.center;
            const auto first=flat.size();
            for(int i=0;i<8;++i){
                const float a=i*iron::pi/4;
                auto q=p+Vec3{.19f*std::cos(a),1.14f+.19f*std::sin(a),0};
                box(flat,{},q,{.025f,.025f,.025f},chalk);
            }
            for(auto i=first;i<flat.size();++i)flat[i].textured=3;
        }
        if(dungeon && !paused && dungeon->layout.room().platform && dungeon->layout.room().platform->waitingForRider){
            const auto returnStep=dungeon->layout.platformReturnStep(previousStageHead);
            const auto local=rotate(iron::angles(-motion.yaw),returnStep);
            const char* dir=std::abs(local.x)>std::abs(local.z)?(local.x>0?"RIGHT":"LEFT"):(local.z>0?"BACK":"FORWARD");
            gothicLine(flat,motion.head,"REJOIN DECK  "+std::string(dir)+" "+std::to_string(int(std::lround(length(returnStep)*100)))+" CM",-.15f);
        }
        if(rhythmEnabled && dungeon){
            auto& cue=meshes[meleeCueBatch];
            drawRhythmNote(cue);
            drawChainMarks(cue);
            if(!paused && !open && rhythmFeedback>0){
                const melee::Plane plane(motion.head);
                melee::word(cue,melee::guideCenter(motion.head)+plane.up*.18f,plane,
                            "ON BEAT  +"+std::to_string(rhythmBonus)+" XP",.0037f);
            }
        }
        if(!paused && messageTime>0 && meshes[meleeCueBatch].empty()){
            auto& label=floorAnnouncement?meshes[meleeCueBatch]:flat;
            gothicLine(label,motion.head,useMessage,-.20f,-.90f,std::min(.0036f,.135f/std::max<size_t>(1,useMessage.size())));
        }
        if(!paused && player.champion.alive() && (player.champion.burning() || player.champion.poisoned())){
            const auto status=player.champion.burning()?(player.champion.poisoned()?"BURNING AND POISONED":"BURNING"):"POISONED";
            gothicLine(meshes[meleeCueBatch],motion.head,status,-.28f,-.98f,.0035f);
        }

        if(open)drawPack();
        if(open || folio)spellbook.draw(meshes[2],bookPose());
        if(!open)drawPackModel(sackPose(),false);
        const auto* psxPouch=psxPickup("bullet_pouch");
        if(psxPouch){
            Pose waist=legacyBeltPocket(Ammo::Cinder);
            psxPouch->place(relicGeometry,waist,0,.35f,true);
        }
        for(size_t i=0;i<loads.size();++i){
            const auto type=Ammo(i);
            const auto pocket=beltPocket(type);
            if(!psxPouch)art.draw(meshes[wardBatch],"player/bullet-pouch.glb",pocket);
            box(flat,pocket,{0,.007f,-.025f},{.017f,.009f,.004f},loads[i].colour);
            const int count=std::min(3,inv.stock(type));
            const auto upright=iron::compose(pocket.q,hands::axisAngle({1,0,0},iron::pi*.5f));
            for(int n=0;n<count;++n){
                Pose round{hands::apply(pocket,{(n-1)*.016f,.028f,0}),upright};
                drawPickupRound(type,round,.85f);
            }
        }
        auto hook=lanternHook();
        box(flat,hook,{-.027f,-.010f,0},{.034f,.009f,.018f},brass);
        box(flat,hook,{.005f,0,0},{.006f,.014f,.018f},brass);
        for(int i=0;i<2;++i)box(flat,{hip(i),bodyRotation()},{},{.050f,.058f,.040f},{.23f,.103f,.061f});
        for(const auto& [id,item]:inv.items()){
            const auto& d=inv.definition(item.key);
            const size_t baseBatch=modelBatch(d.asset);
            const size_t itemBatch=(item.location.place==Place::Hand && baseBatch==wardBatch && sentence.worldDesaturate>.001f)?playerHeldBatch:baseBatch;
            auto& out=meshes[itemBatch];
            const int h=item.location.slot;
            const auto itemBegin=out.size();
            const int fabric=d.kind==Kind::Armour?item.durability:100;
            const bool inHand=item.location.place==Place::Hand;
            const int swingHand=(inHand || item.location.place==Place::Hip)?h:1;
            const float travel=inHand?(grip[h].cylinderTouch?grip[h].cylinderTravel:grip[h].breechVisual):float(item.breechOpen);
            const auto* model=relic(item.key);
            const auto* garment=d.kind==Kind::Armour?psxWearable(d.asset):nullptr;
            const auto* pickup=d.kind==Kind::Item?psxPickupForItem(item.key):nullptr;
            const Json* pistolProfile=d.pistol && !model?&profiles.at("weapons").at(item.key):nullptr;
            const Vec3 offset=pistolProfile?weaponMotion.cylinderTravel(d.asset,pistolTravelHand(*pistolProfile,swingHand),travel):Vec3{};
            const float frame=model?relicFrame(*model,item,inHand?h:-1):0.f;
            auto drawRest=[&](Pose pose,float scale,bool centered){
                if(garment){garment->placeArmour(relicGeometry,pose,scale,centered,false,fabric);return;}
                if(model){
                    const bool mirror=item.location.place==Place::Hip && mirrorRelicPistol(h,item.key);
                    const float factor=centered?scale/model->extent:scale;
                    model->draw(relicGeometry,frame,
                        [&](Vec3 p){return hands::apply(pose,mirrorLocal(centered?p-model->centre:p,mirror)*factor);},
                        [&](Vec3,Vec3 n){return rotate(pose.q,mirrorLocal(n,mirror));},
                        mirror,{1,1,1},item.cylinderIndex);
                    return;
                }
                if(pickup){pickup->place(relicGeometry,pose,0,scale,centered);return;}
                if(!d.pistol){art.draw(out,d.asset,pose,scale,centered,fabric,offset);return;}
                const auto start=out.size();art.draw(out,d.asset,{},1,false,100,{});
                applyPistolPose(out,start,d,*pistolProfile,"",0,offset,travel,float(item.cylinderIndex));
                for(size_t i=start;i<out.size();++i){
                    auto p=out[i].position;
                    if(centered)p=(p-art.centre(d.asset))*(scale/art.extent(d.asset));else p=p*scale;
                    out[i].position=hands::apply(pose,p);
                }
            };
            switch(item.location.place) {
            case Place::Pack:
                if(open){const Pose pose{cell(h)+rotate(pack.q,{0,0,.025f}),pack.q};
                    drawRest(pose,.054f,true); }
                break;
            case Place::Hand:
                if(const auto& thrown=grip[h].thrown;thrown && thrown->item==id){
                    auto pose=thrown->pose;
                    pose.p=pose.p-rotate(pose.q,thrown->localTip);
                    if(hands[h] && thrown->seconds<.18f){
                        const auto home=weaponPose(h);
                        const float t=1.f-thrown->seconds/.18f;
                        pose.p=pose.p+(home.p-pose.p)*t;
                        auto q=home.q;
                        const float dot=pose.q.x*q.x+pose.q.y*q.y+pose.q.z*q.z+pose.q.w*q.w;
                        if(dot<0)q={-q.x,-q.y,-q.z,-q.w};
                        pose.q=iron::normalized({pose.q.x+(q.x-pose.q.x)*t,pose.q.y+(q.y-pose.q.y)*t,
                                                 pose.q.z+(q.z-pose.q.z)*t,pose.q.w+(q.w-pose.q.w)*t});
                    }
                    drawRest(pose,1,false);
                    break;
                }
                if(hands[h]) {
                    if(model){
                        drawHeldRelic(*model,h,item,frame,[](Vec3 p){return p;},
                                      [](Vec3,Vec3 n){return n;},false,{1,1,1});
                        const bool active=!paused && !item.carriedOnly && !grip[h].drag && grip[h].spring.initialized();
                        if(d.magazineCapacity && grip[h].spinTime<=0)
                            drawRelicLoads(h,active?grip[h].displayed:weaponPose(h),item,d,frame,active);
                        break;
                    }
                    if(d.kind==Kind::Weapon){
                        const float t=1.f-grip[h].spinTime/.48f;
                        const float angle=grip[h].spinTime>0?2*iron::pi*(t*t*(3.f-2.f*t)):0.f;
                        const Vec3 finger=avatar.poses()[h].bones[hands::IndexProx].pose.p;
                        const auto axis=rotate(grip[h].displayed.q,{1,0,0});
                        const auto spin=hands::axisAngle(axis,angle);
                        const auto spun=[&](Vec3 p){return grip[h].spinTime>0?finger+rotate(spin,p-finger):p;};
                        if(paused || item.carriedOnly || grip[h].drag || !grip[h].spring.initialized()){
                            const auto pose=weaponPose(h);
                            if(!grip[h].clip.empty()){
                                const auto start=out.size();art.draw(out,d.asset,{},1,false,100,{});
                                if(d.pistol)applyPistolPose(out,start,d,*pistolProfile,grip[h].clip,grip[h].clipTime,offset,travel,visibleCylinderIndex(item,grip[h],d));
                                else weaponMotion.apply(out,start,d.asset,grip[h].clip,grip[h].clipTime,offset);
                                for(size_t i=start;i<out.size();++i)out[i].position=spun(hands::apply(pose,out[i].position));
                            }else if(d.pistol){
                                const auto start=out.size();art.draw(out,d.asset,{},1,false,100,{});
                                applyPistolPose(out,start,d,*pistolProfile,"",0,offset,travel,visibleCylinderIndex(item,grip[h],d));
                                for(size_t i=start;i<out.size();++i)out[i].position=hands::apply(pose,out[i].position);
                            }else art.draw(out,d.asset,pose,1,false,100,offset);
                            drawRestingChambers(flat,pose,item,d,offset,d.pistol?visibleCylinderIndex(item,grip[h],d)-item.cylinderIndex:0.f);
                        }
                        else{
                            const auto start=out.size();
                            const bool animated=!grip[h].clip.empty();
                            const bool rifleStroke=Inventory::leverRifle(item.key) && !animated && grip[h].rifleLever.progress()>0;
                            art.draw(out,d.asset,{},1,false,100,(animated || rifleStroke || d.pistol)?Vec3{}:offset);
                            if(d.pistol)applyPistolPose(out,start,d,*pistolProfile,animated?grip[h].clip:"",animated?grip[h].clipTime:0,offset,travel,visibleCylinderIndex(item,grip[h],d));
                            else if(animated)weaponMotion.apply(out,start,d.asset,grip[h].clip,grip[h].clipTime,offset);
                            else if(rifleStroke)weaponMotion.apply(out,start,d.asset,"rearm",weaponMotion.duration(d.asset,"rearm")*(13.f/24.f)*grip[h].rifleLever.progress(),offset);
                            for(size_t i=start;i<out.size();++i)
                                out[i].position=spun(grip[h].spring.point(out[i].position));
                            if(profile(h).at("role")=="ranged" && grip[h].spinTime<=0)drawRangedAction(h,item.chambered,flat);
                        }
                    }
                    else if(auto kind=lampFor(item.key,item.incensed)){
                        auto pose=heldProp(h,item.key);
                        if(pickup)drawPickupLantern(*pickup,pose,hands[h]->p,d.asset,switches()[h]);
                        else art.draw(out,d.asset,pose,1,false);
                        if(switches()[h]){
                            auto color=(*kind==LampKind::Tallow)?Vec3{1,.34f,.06f}:
                                (*kind==LampKind::BlueSalt)?Vec3{.15f,.62f,1}:Vec3{1,.91f,.58f};
                            auto begin=flat.size();
                            box(flat,pose,{0,.115f,0},{.014f,.020f,.013f},color);
                            for(auto i=begin;i<flat.size();++i)flat[i].textured=3;
                            if(item.incensed)incenseSmoke(flat,hands::apply(pose,{0,.185f,0}));
                        }
                    }else if(d.kind==Kind::Item){
                        const auto pose=heldProp(h,item.key);const auto first=out.size();
                        const bool phial=item.key=="mercy_phial";
                        if(pickup){
                            const float scale=art.extent(d.asset)/pickup->extent;
                            Pose fitted=pose;
                            const auto grip=pickup->tag("tag_grip").value_or(pickup->centre);
                            fitted.p=hands::apply(pose,art.centre(d.asset))-rotate(pose.q,grip*scale);
                            const float frame=phial?15.f*doses[h].opening:
                                (boxLoad(item.key) && casketAtPouch(h)?15.f:0.f);
                            pickup->place(relicGeometry,fitted,frame,scale);
                        }else art.draw(out,d.asset,pose,1,false,fabric,{},phial);
                        if(phial && !pickup)for(size_t i=first;i<out.size();++i)if(out[i].textured==9){
                            out[i].position=out[i].position+rotate(pose.q,{0,.04f*doses[h].opening,0});out[i].textured=2;
                        }
                    }else drawRest(heldProp(h,item.key),.18f,true);
                }break;
            case Place::Ground:{
                if(dungeon && !dungeon->inRoom(id))break;
                const auto* replacement=model?model:garment;
                auto pose=replacement?replacement->groundPose(item.location.position):
                    art.onGround(d.asset,item.location.position,d.kind!=Kind::Item);
                drawRest(pose,replacement?replacement->extent:art.extent(d.asset),true);
                if(dungeon && dungeon->levitatingLoot.contains(id)){
                    // Small glints surround the exact same pose used by picking.
                    const auto first=flat.size();
                    const float angle=float(dungeon->time)*1.2f+float(id%17);
                    const auto side=Vec3{std::cos(angle)*.11f,0,std::sin(angle)*.11f};
                    for(float sign:{-1.f,1.f}){
                        const Vec3 c=pose.p+side*sign+Vec3{0,.05f*sign,0};
                        rod(flat,c-Vec3{0,.026f,0},c+Vec3{0,.026f,0},.0025f,{1,.79f,.32f});
                        rod(flat,c-Vec3{.018f,0,0},c+Vec3{.018f,0,0},.0025f,{1,.79f,.32f});
                    }
                    for(size_t i=first;i<flat.size();++i)flat[i].textured=3;
                }
                if(d.magazineCapacity){
                    pose.p=pose.p-rotate(pose.q,model?model->centre:art.centre(d.asset));
                    if(model)drawRelicLoads(-1,pose,item,d,frame,false);
                    else drawRestingChambers(flat,pose,item,d,offset);
                }
                break;
            }
            case Place::Hip:
                {
                    const Pose pose{hip(h),iron::compose(bodyRotation(),iron::angles(0,-iron::pi/2))};
                    drawRest(pose,1,false);
                    if(model && d.magazineCapacity)drawRelicLoads(-1,pose,item,d,frame,false);
                    else drawRestingChambers(flat,pose,item,d,offset);
                }
                if(open){const Pose pose{rack(h),pack.q};drawRest(pose,.066f,true);}
                break;
            case Place::LanternHook:{
                auto pose=mountedLamp();
                if(pickup)drawPickupLantern(*pickup,pose,lanternHook().p,d.asset,mountedLampLit);
                else art.draw(out,d.asset,pose,1,false);
                if(mountedLampLit){
                    const auto first=flat.size();
                    box(flat,pose,{0,.115f,0},{.014f,.020f,.013f},item.incensed?Vec3{1,.34f,.06f}:Vec3{1,.91f,.58f});
                    for(auto i=first;i<flat.size();++i)flat[i].textured=3;
                }
                break;
            }
            case Place::Worn:break;
            }
            if(auto ammo=boxLoad(item.key)){
                for(size_t i=itemBegin;i<out.size();++i)
                    if(int(out[i].u*4)+4*int(out[i].v*4)==10)out[i].color=loadType(*ammo).colour;
            }
        }
        if(runeTrail){
            const auto& trail=*runeTrail;
            const Vec3 travel=trail.end-trail.start,at=trail.start+travel*(trail.age/trail.duration);
            const auto& sprite=sprites.player.at("player_shot");
            retroProjectile(flat,at,travel,sprite.diameter*trail.dynamics.width(),trail.age,"rune");
        }
        for(const auto& bolt:bolts){
            if(bolt.throwHand>=0)continue;
            const auto& sprite=bolt.returned?sprites.combat.at("bolt_return"):sprites.player.at("player_shot");
            retroProjectile(flat,bolt.p,bolt.velocity,sprite.diameter*bolt.fx.width(),bolt.age,bolt.returned?"return":"shot");
            if(!bolt.returned){
                constexpr const char* ammoFX[]{"ammo_ball","ammo_heavy","ammo_cinder","ammo_bile","ammo_aether"};
                Vec3 f,r,u;combatfx::basis(bolt.velocity,f,r,u);r=r*-1.f;
                // Cartridge artwork points along local +Y. Show the marked nose
                // just ahead of the bolt so it remains visible downrange.
                retroEffects.draw(flat,ammoFX[int(bolt.ammo)],bolt.p+f*.027f,r,f,u*-1.f,
                                  {.045f,.055f,.045f},.85f);
            }
        }
        for(const auto& effect:flashes)
            retroImpact(flat,effect);
        for(int h=0;h<2;++h) if(hands[h] && errorSignal>0)
            box(flat,*hands[h],{0,.025f,-.04f},{.013f,.013f,.013f},{.95f,.16f,.06f});
        if(paused){
            // The pause choices take over the foreground text layer.
            meshes[menuBatch].clear();
            pauseMenu.draw(meshes[menuBatch],bool(dungeon),dungeon?dungeon->layout.room().level:0,muted,volume,rhythmEnabled?nocte::name(nocteState.mode):nullptr);
        }
        auto& skinned=avatar.mesh();auto split=skinned.begin()+avatar.bareVertexCount();
        meshes[skinBatch].insert(meshes[skinBatch].end(),skinned.begin(),split);
        if(const auto* piece=psxWearable(player.armourMesh(BodyPart::Arms)))
            drawPsxSleeves(relicGeometry,*piece,avatar,[](Vec3 v){return v;},false,{1,1,1});
        else meshes[armourBatch].insert(meshes[armourBatch].end(),split,skinned.end());
    }
};
ControlsScene::ControlsScene(const std::filesystem::path& root):state(std::make_unique<State>(root)){}
ControlsScene::~ControlsScene()=default;
void ControlsScene::frame(float dt,Pose head,const std::array<hands::Input,2>& inputs,bool menu){
    state->step(dt,head,inputs,menu);
    if(state->pendingMenu!=MenuAction::Restart)return;
    const auto& run=*state->dungeon;
    // Never re-use the dead run's seed, even if the system entropy source repeats it.
    uint32_t seed=std::random_device{}();
    if(seed==run.seed)++seed;
    ControlsScene fresh(state->assetsRoot);
    fresh.setRhythmEnabled(state->rhythmEnabled);
    fresh.state->nocteState.mode=state->nocteState.mode;
    fresh.state->rhythmClock.useNocte(state->nocteState.mode!=nocte::Mode::Default);
    fresh.startDungeon(seed,run.bounds.width,run.bounds.depth,0,state->starterLamp,run.layout.expandedFootprint());
    fresh.state->mappedFeatures=std::move(state->mappedFeatures);
    fresh.state->meshSerial=state->meshSerial;
    fresh.state->volume=state->volume;fresh.state->muted=state->muted;
    fresh.state->menuHeld=menu;
    state.swap(fresh.state);
    // Release-to-arm input rules also apply to the trigger that selected restart.
    state->step(0,head,inputs,menu);
}
std::vector<SoundEvent> ControlsScene::takeSounds(){std::vector<SoundEvent> out;out.swap(state->sounds);return out;}
void ControlsScene::finishRoomSetup(){state->paused=false;state->menuReady=false;state->menuHeld=true;state->interrupt();}
float ControlsScene::soundGain()const{return state->muted?0.f:state->volume*.01f;}
bool ControlsScene::soundMuted()const{return state->muted;}
const ControlsArt& ControlsScene::modelArt()const{return state->art;}
MenuAction ControlsScene::takeMenuAction(){return std::exchange(state->pendingMenu,MenuAction::None);}
void ControlsScene::menuFeedback(std::string text){state->pauseMenu.report(std::move(text));}
bool ControlsScene::menuOpen()const{return state->paused;}
bool ControlsScene::soundPaused()const{return state->paused && !state->deathMenu;}
std::string ControlsScene::soundBed()const{
    if(!inDungeon() || state->dungeon->builtRoom<0 || state->paused) return {};
    return sfx::environment(sfx::studyForLevel(state->dungeon->layout.room().level).bed);
}
void ControlsScene::trackingLost(){
    state->endCombatMotion();
    state->deathMenu=false;
    state->menuReady=false;state->pauseMenu.resetInput();
    state->sounds.clear();
    state->interrupt();
    state->avatar.resetInjuryMotion();
    if(state->dungeon){state->dungeon->layout.interrupt();state->dungeon->attack.interrupt();}
}
Vec3 ControlsScene::offset()const{return state->motion.offset;}
const SceneBatches& ControlsScene::batches() const{return state->meshes;}
const std::map<std::string,WorldMesh>& ControlsScene::relicBatches() const{return state->relicGeometry.meshes;}
const std::map<std::string,std::vector<Vec3>>& ControlsScene::relicNormals() const{return state->relicGeometry.normals;}
void ControlsScene::startDungeon(uint32_t seed,float width,float depth,int chamber,std::optional<LampKind> startingLamp,bool expanded){
    state->endCombatMotion();state->guardedBeat=-1;state->retreatedRoom=-1;state->retreatHeld=false;
    state->sentence.reset();state->worldAnimTime=0.0;
    state->dockBook();state->open=false;
    state->psxChestStart.clear();
    state->flankHealth.clear();state->rhythmGroup.reset();state->rhythmFlanks={};state->rhythmClock.reset();state->rhythmConsumed=-1;
    state->resetCrossing();
    state->starterLamp=startingLamp;
    state->dungeon=std::make_unique<DungeonRun>(state->assetsRoot,seed,width,depth,chamber,expanded);
    state->dungeon->rhythmGroups=state->rhythmEnabled;
    if(state->rhythmEnabled)state->dungeon->refreshArt();
    auto& bag=state->inv;
    bool lamp=false,incense=false;
    for(const auto& [id,item]:bag.items()){lamp|=item.key=="pilgrim_lantern";incense|=item.key=="incense_cone";}
    if(!lamp){
        auto id=bag.spawn("pilgrim_lantern",{});
        if(bag.at(Place::Hand,0) || !bag.move(id,{Place::Hand,0}))bag.stash(id);
    }
    if(!incense)bag.stash(bag.spawn("incense_cone",{}));
    auto left=bag.at(Place::Hand,0);
    if(left && startingLamp==LampKind::Tallow && bag.items().at(left).key=="pilgrim_lantern"){
        uint64_t fuel=0;
        for(const auto& [id,item]:bag.items())if(item.key=="incense_cone"){fuel=id;break;}
        bag.loadIncense(left,fuel);
    }else if(left && bag.items().at(left).key=="pilgrim_lantern" && startingLamp!=LampKind::WatchBeam){
        if(bag.stash(left) && startingLamp){
            for(const auto& [id,item]:bag.items())if(lampFor(item.key)==startingLamp){
                bag.move(id,{Place::Hand,0});break;
            }
        }
    }
    state->interrupt();
}
void ControlsScene::startNavigation(uint32_t seed,float width,float depth,int chamber){
    state->endCombatMotion();state->guardedBeat=-1;state->retreatedRoom=-1;state->retreatHeld=false;
    state->sentence.reset();state->worldAnimTime=0.0;
    state->dockBook();state->open=false;
    state->dungeon=std::make_unique<DungeonRun>(state->assetsRoot,seed,width,depth,chamber,false);
    state->paused=false;
    state->interrupt();
}
#ifndef __ANDROID__
void ControlsScene::previewFlankRecovery(){state->reviewRecovery=true;}
void ControlsScene::previewSpecial(std::string_view name){
    // Studio-only scene: the actual actor drawing functions and standard
    // startup loadout, posed without recording or changing any saved game.
    state->dungeon=std::make_unique<DungeonRun>(state->assetsRoot,137,2.f,1.5f,0,false);
    auto& run=*state->dungeon;
    run.denizen={0,0,0};run.enemyYaw=0;run.attack.seconds=-1;
    state->motion.head={{0,1.66f,0},{}};state->torsoYaw=0;
    std::array<hands::Input,2> inputs{};
    for(int h=0;h<2;++h){
        inputs[h].grip=Pose{{h?.46f:-.46f,1.08f,-.12f},{}};
        state->hands[h]=inputs[h].grip;
    }
    state->avatar.update(state->player,inputs,state->motion.head.p,0,.016f,0);
    for(auto& batch:state->meshes)batch.clear();
    if(name=="mimic")mimic_art::draw(state->meshes[wardBatch],{{0,0,0},iron::angles(.35f)},.25);
    else if(name=="doppelganger")state->drawDouble();
    else throw std::invalid_argument("Unknown special portrait");
}
#endif
void ControlsScene::navigationFrame(float dt,Pose head,const std::array<hands::Input,2>& inputs){
    if(!state->dungeon)return;
    auto& run=*state->dungeon;
    const auto before=run.layout.index();
    run.layout.step(head.p,dt,true,inputs);
    if(before!=run.layout.index())state->resetCrossing();
    if(run.refresh(state->art))++state->meshSerial;
    state->relicGeometry.clear();
    for(auto& mesh:state->meshes)mesh.clear();
    if(const auto& hazard=run.layout.room().hazard){
        traversal_art::drawHazard(state->meshes[0],*hazard,run.layout.hazardMotion());
    }
    state->previousStageHead=head.p;
    // Survey illumination remains readable without a game inventory lamp.
    run.light.survey();
    for(const auto& hand:inputs){
        auto pose=hand.grip;
        if(!pose && hand.optical[hands::Palm].positionValid)pose=hand.optical[hands::Palm].pose;
        if(pose)box(state->meshes[flatBatch],run.layout.world(*pose),{},
                    {.025f,.018f,.035f},{.48f,.62f,.66f});
    }
}
const dungeon::DungeonLayout* ControlsScene::navigationLayout()const{
    return state->dungeon?&state->dungeon->layout:nullptr;
}
void ControlsScene::setPhysicalRoom(const PhysicalRoom& room,Vec3 stageCenter){
    state->mappedFeatures=roomFeatureArt(room,stageCenter);
}
void ControlsScene::clearPhysicalRoom(){state->mappedFeatures.clear();}
void ControlsScene::resizeDungeon(float w,float d){
    auto& run=*state->dungeon;
    if(std::abs(run.bounds.width-w)<.001f && std::abs(run.bounds.depth-d)<.001f)return;
    std::map<int,float> previousStations;
    for(const auto& [room,wound]:run.wounds)previousStations.emplace(DungeonRun::woundRoom(room),run.layout.processionalStation(DungeonRun::woundRoom(room)));
    for(const auto& [item,room]:run.groundRooms)previousStations.emplace(room,run.layout.processionalStation(room));
    state->resetCrossing();
    state->endCombatMotion();state->guardedBeat=-1;state->retreatedRoom=-1;
    run.layout.setBounds({w,d});run.bounds={w,d};
    for(auto& [room,delta]:previousStations)delta-=run.layout.processionalStation(room);
    for(auto& [room,wound]:run.wounds){
        const auto delta=previousStations.at(DungeonRun::woundRoom(room));
        wound.z+=delta;
        if(wound.severedAt)wound.severedAt->p.z+=delta;
    }
    for(const auto& [id,room]:run.groundRooms){
        auto it=state->inv.items().find(id);
        if(it==state->inv.items().end() || it->second.location.place!=Place::Ground)continue;
        auto loc=it->second.location;
        loc.position.z+=previousStations.at(room);
        state->inv.move(id,loc);
    }
    state->interrupt();
}
bool ControlsScene::inDungeon()const{return bool(state->dungeon);}
int ControlsScene::chamber()const{return inDungeon()?state->dungeon->layout.index():-1;}
bool ControlsScene::dungeonComplete()const{return inDungeon() && state->dungeon->layout.complete();}
const char* ControlsScene::districtName()const{return inDungeon()?dungeonStyleName(state->dungeon->layout.room().level):"Controls room";}
std::vector<Vec3> ControlsScene::physicalRoute()const{return state->dungeon->layout.stagePath(chamber());}
Pose ControlsScene::worldView(Pose stageEye)const{
    if(inDungeon())return state->trackedWorld(stageEye);
    stageEye.p=stageEye.p+offset();return stageEye;
}
const LookingGlass* ControlsScene::lookingGlass()const{
    return inDungeon() && !state->dungeon->isDouble() && state->dungeon->art.mirror?&*state->dungeon->art.mirror:nullptr;
}
const DungeonLighting* ControlsScene::lighting()const{return inDungeon() && state->dungeon->builtRoom>=0?&state->dungeon->light:nullptr;}
const DungeonArt* ControlsScene::architectureArt()const{return inDungeon()?&state->dungeon->art:nullptr;}
const WorldMesh* ControlsScene::architecture()const{return inDungeon()?&state->dungeon->art.mesh:nullptr;}
std::span<const DungeonFixture> ControlsScene::architectureFixtures()const{
    if(!inDungeon())return {};
    return state->dungeon->art.fixtures;
}
uint64_t ControlsScene::geometryRevision()const{return state->meshSerial;}
// Keep on-disk positions relative to their room, as in pre-cloister saves.
// A different physical footprint can change every earlier aisle's length.
static void shiftGroundStations(Json& doc,const DungeonRun& run,float sign){
    if(!doc.contains("items"))return;
    for(auto& item:doc.at("items")){
        if(item.at("place")!="ground")continue;
        const auto it=run.groundRooms.find(item.at("id").get<uint64_t>());
        if(it==run.groundRooms.end())continue;
        auto& z=item.at("position").at(2);
        z=z.get<float>()+sign*run.layout.processionalStation(it->second);
    }
}
Json ControlsScene::checkpoint()const{
    auto doc=state->inv.save();
    doc["mountedLampLit"]=state->mountedLampLit;
    if(inDungeon()){
        const auto& run=*state->dungeon;
        shiftGroundStations(doc,run,1.f);
        doc["dungeon"]={{"seed",run.seed},{"chamber",chamber()},{"wings",run.layout.wingCounts()},{"complete",dungeonComplete()},
            {"cleared",run.cleared},{"openedChests",run.openedChests},{"openedSecondChests",run.openedSecondChests},{"groundRooms",run.groundRooms},{"burning",run.burning},{"seconds",run.time}};
        doc["dungeon"]["explored"]=run.explored;
        if(state->rhythmEnabled){
            doc["dungeon"]["nocteMode"]=nocteMode();
            doc["dungeon"]["soundtrack"]=state->rhythmClock.checkpoint();
            if(state->retreatedRoom==chamber())doc["dungeon"]["retreated"]=true;
        }
        doc["dungeon"]["legacySolo"]=run.legacySolo;
        if(!state->flankHealth.empty())doc["dungeon"]["rhythmFlanks"]=state->flankHealth;
        if(!run.levitatingLoot.empty())doc["dungeon"]["levitatingLoot"]=run.levitatingLoot;
        if(!run.servedMeals.empty())doc["dungeon"]["servedMeals"]=run.servedMeals;
        if(!run.brokenGlass.empty())doc["dungeon"]["brokenGlass"]=run.brokenGlass;
        if(!run.awakenedMirrors.empty())doc["dungeon"]["awakenedMirrors"]=run.awakenedMirrors;
        if(!run.mimic.awakened.empty())doc["dungeon"]["mimics"]={{"awakened",run.mimic.awakened},{"defeated",run.mimic.defeated},{"health",run.mimic.health},{"witchlightHit",run.mimic.witchlightHit}};
        auto& wounds=doc["dungeon"]["wounds"]=Json::array();
        for(const auto& [room,w]:run.wounds){
            const float station=run.layout.processionalStation(DungeonRun::woundRoom(room));
            Json row={{"species",run.speciesAt(room)},{"room",room},{"hp",w.health},{"x",w.x},{"z",w.z+station},{"yaw",w.yaw}};
            if(w.severedAt){
                const auto& pose=*w.severedAt;auto forward=iron::rotate(pose.q,{0,0,1});
                row["detached"]={pose.p.x,pose.p.y,pose.p.z+station,std::atan2(forward.x,forward.z)};
            }
            wounds.push_back(row);
        }
        if(!run.deckCargo.empty())doc["dungeon"]["deckCargo"]=run.deckCargo;
        if(const auto& deck=run.layout.room().platform)
            doc["dungeon"]["platformFraction"]=deck->riderFraction;
        if(run.layout.room().obstacle.kind!=dungeon::BodyMove::Walk){
            const auto& crossing=run.layout.traversal();
            doc["dungeon"]["obstacle"]={{"farSide",crossing.farSide},{"lift",crossing.lift}};
        }
        if(auto c=run.layout.carrier())
            doc["dungeon"]["carrier"]={{"progress",c->progress},{"upper",c->targetUpper},{"aboard",c->aboard}};
    }
    return doc;
}
void ControlsScene::restore(const Json& saved){
    std::unique_ptr<DungeonRun> resume;
    int savedStyle=nocteMode();
    decltype(state->flankHealth) restoredFlanks;
    if(inDungeon() && saved.contains("dungeon")){
        const auto& d=saved.at("dungeon");
        savedStyle=d.value("nocteMode",savedStyle);
        if(savedStyle<0 || savedStyle>4)throw std::invalid_argument("Invalid saved rhythm style");
        restoredFlanks=d.value("rhythmFlanks",decltype(restoredFlanks){});
        auto size=state->dungeon->bounds;
        std::optional<dungeon::DungeonLayout::WingCounts> savedWings;
        if(d.contains("wings"))savedWings=d.at("wings").get<dungeon::DungeonLayout::WingCounts>();
        resume=std::make_unique<DungeonRun>(state->assetsRoot,d.at("seed"),size.width,size.depth,d.at("chamber"),state->dungeon->layout.expandedFootprint(),savedWings?&*savedWings:nullptr);
        resume->rhythmGroups=state->rhythmEnabled;
        resume->layout.enter(d.at("chamber"),d.at("complete"));
        if(d.contains("carrier")){
            const auto& c=d.at("carrier");resume->layout.restoreCarrier(c.at("progress"),c.at("upper"),c.at("aboard"));
        }
        if(d.contains("platformFraction"))resume->layout.restorePlatform(d.at("platformFraction").get<float>());
        if(d.contains("obstacle")){
            const auto& savedObstacle=d.at("obstacle");
            resume->layout.restoreTraversal(savedObstacle.at("farSide").get<bool>(),savedObstacle.at("lift").get<float>());
        }
        resume->cleared=d.at("cleared").get<std::set<int>>();
        if(d.contains("legacySolo")){
            resume->legacySolo=d.at("legacySolo").get<std::set<int>>();
            for(int room:resume->legacySolo)
                if(!resume->layout.containsRoom(room) || !DungeonRun::pairedRoom(room) ||
                   !resume->cleared.contains(room))throw std::invalid_argument("Invalid cleared solo encounter");
        }else for(int room:resume->cleared){
            if(room<DungeonRun::secondResidentBase && DungeonRun::pairedRoom(room) &&
               dungeon::DungeonLayout::slot(room)!=14)resume->legacySolo.insert(room);
        }
        resume->servedMeals=d.value("servedMeals",decltype(resume->servedMeals){});
        for(auto [id,used]:resume->servedMeals){
            if(!used || used>3 || dungeon::DungeonLayout::serviceFor(resume->seed,id)!=dungeon::Service::Dining)
                throw std::invalid_argument("Invalid refectory checkpoint");
        }
        resume->openedChests=d.value("openedChests",std::set<int>{});
        resume->openedSecondChests=d.value("openedSecondChests",std::set<int>{});
        for(int id:resume->openedSecondChests)if(id<0 || id>=dungeon::DungeonLayout::landmarkCount || !chestRoom(id))
            throw std::invalid_argument("Invalid second chest checkpoint");
        for(int id:resume->openedChests)if(!resume->layout.containsRoom(id) || !chestRoom(id))throw std::invalid_argument("Invalid chest checkpoint");
        resume->groundRooms=d.at("groundRooms").get<std::map<uint64_t,int>>();
        std::set<uint64_t> retiredIds;
        if(saved.contains("items"))for(const auto& row:saved.at("items")){
            if(Inventory::retired(row.at("key").get_ref<const std::string&>())){
                auto id=row.at("id").get<uint64_t>();
                retiredIds.insert(id);
                resume->groundRooms.erase(id);
            }
        }
        resume->levitatingLoot=d.value("levitatingLoot",std::set<uint64_t>{});
        for(auto id:retiredIds)resume->levitatingLoot.erase(id);
        for(auto id:resume->levitatingLoot){
            const auto& items=saved.at("items");
            if(!resume->groundRooms.contains(id) ||
               std::none_of(items.begin(),items.end(),[&](const auto& row){return row.at("id")==id && row.at("place")=="ground";}))
                throw std::invalid_argument("Invalid levitating loot");
        }
        if(d.contains("deckCargo")){
            resume->deckCargo=d.at("deckCargo").get<decltype(resume->deckCargo)>();
            for(auto id:retiredIds)resume->deckCargo.erase(id);
            for(const auto& [id,local]:resume->deckCargo){
                const auto it=resume->groundRooms.find(id);
                const auto& items=saved.at("items");
                if(it==resume->groundRooms.end() || resume->levitatingLoot.contains(id) || !resume->layout.containsRoom(it->second) ||
                   !resume->layout.platformRoom(it->second) ||
                   !std::isfinite(local[0]) || !std::isfinite(local[1]) ||
                   std::none_of(items.begin(),items.end(),[&](const auto& row){return row.at("id")==id && row.at("place")=="ground";}))
                    throw std::invalid_argument("Invalid deck cargo");
            }
        }
        resume->burning=d.at("burning").get<std::array<bool,2>>();
        resume->time=d.at("seconds");
        auto valid=[&](int i){return resume->layout.containsRoom(i);};
        resume->explored=d.value("explored",std::set<int>{});
        if(!d.contains("explored")){
            // Earlier saves prove visits through persistent encounters and loot.
            for(int id:resume->cleared)resume->explored.insert(DungeonRun::woundRoom(id));
            resume->explored.insert(resume->openedChests.begin(),resume->openedChests.end());
            resume->explored.insert(resume->openedSecondChests.begin(),resume->openedSecondChests.end());
        }
        resume->explored.insert(resume->layout.index());
        for(int id:resume->explored)if(!valid(id))throw std::invalid_argument("Unknown charted chamber");
        auto validResident=[&](int id){
            return valid(DungeonRun::woundRoom(id)) && (!DungeonRun::secondResident(id) || DungeonRun::pairedRoom(DungeonRun::woundRoom(id)));
        };
        resume->brokenGlass=d.value("brokenGlass",decltype(resume->brokenGlass){});
        for(const auto& [room,mask]:resume->brokenGlass)
            if(!valid(room) || !mask || mask>7)throw std::invalid_argument("Invalid shattered glass");
        if(d.contains("mimics")){
            const auto& saved=d.at("mimics");
            resume->mimic.awakened=saved.at("awakened").get<std::set<int>>();
            resume->mimic.defeated=saved.at("defeated").get<std::set<int>>();
            resume->mimic.witchlightHit=saved.value("witchlightHit",std::set<int>{});
            resume->mimic.health=saved.at("health").get<std::map<int,int>>();
            for(int key:resume->mimic.awakened){
                const int room=MimicState::room(key);const bool second=MimicState::second(key);
                if(key<0 || !valid(room) || !chestRoom(room) || (second && room>=dungeon::DungeonLayout::landmarkCount) || !mimicRoll(resume->seed,room,second))throw std::invalid_argument("Invalid mimic checkpoint");
            }
            for(const auto& [key,hp]:resume->mimic.health)if(hp==-1){
                // Older checkpoints used the pending sentinel without a set.
                if(!saved.contains("witchlightHit"))resume->mimic.witchlightHit.insert(key);
                else if(!resume->mimic.witchlightHit.contains(key))throw std::invalid_argument("Invalid pending mimic spell");
            }
            for(int key:resume->mimic.awakened){
                const int room=MimicState::room(key);
                const bool opened=(MimicState::second(key)?resume->openedSecondChests:resume->openedChests).contains(room);
                if(opened!=resume->mimic.defeated.contains(key))throw std::invalid_argument("Invalid mimic chest resolution");
            }
            for(int key:resume->mimic.witchlightHit)if(!resume->mimic.awakened.contains(key))throw std::invalid_argument("Invalid mimic spell state");
            for(int key:resume->mimic.defeated)if(!resume->mimic.awakened.contains(key))throw std::invalid_argument("Invalid defeated mimic");
            for(const auto& [key,hp]:resume->mimic.health){
                const auto group=restoredFlanks.find(-1-key);
                const bool defending=group!=restoredFlanks.end() && (group->second[0]>0 || group->second[1]>0);
                if(!resume->mimic.awakened.contains(key) || hp< -1 ||
                   hp>state->balance.enemy("reliquary_snail").at("health").get<int>() ||
                   (resume->mimic.defeated.contains(key)?hp!=0:hp==0 && !defending))
                    throw std::invalid_argument("Invalid mimic health");
            }
        }
        resume->awakenedMirrors=d.value("awakenedMirrors",std::set<int>{});
        for(int id:resume->awakenedMirrors)
            if(!valid(id) || !falseGlassRoll(resume->seed,id))throw std::invalid_argument("Invalid awakened mirror");
        if(d.contains("wounds"))for(const auto& row:d.at("wounds")){
            const int room=row.at("room");
            const float station=resume->layout.processionalStation(DungeonRun::woundRoom(room));
            ResidentWound w{row.at("hp"),row.at("x"),row.at("z").get<float>()-station,row.at("yaw"),{}};
            const int location=DungeonRun::woundRoom(room);
            if(!validResident(room))throw std::invalid_argument("Unknown wounded resident");
            const unsigned species=row.value("species",unsigned(dungeon::DungeonLayout::district(location)));
            if(species>=dungeonSpecies.size())throw std::invalid_argument("Invalid resident species");
            resume->savedSpecies[room]=species;
            if((!dungeon::DungeonLayout::residentRoom(location) && !resume->awakenedMirrors.contains(room)) || w.health<0 || w.health>state->balance.enemy(resume->awakenedMirrors.contains(room)?"warden":dungeonDenizen(species)).at("health").get<int>() ||
               !std::isfinite(w.x+w.z+w.yaw) || (w.health==0)!=(resume->cleared.contains(room) ||
                   (d.contains("rhythmWaves") && std::any_of(d.at("rhythmWaves").begin(),d.at("rhythmWaves").end(),
                       [&](const Json& wave){return wave.at("room")==location && wave.at("pending").get<bool>();}))))
                throw std::invalid_argument("Invalid resident wound");
            if(row.contains("detached")){
                const auto a=row.at("detached").get<std::array<float,4>>();
                if(!std::isfinite(a[0]+a[1]+a[2]+a[3]))throw std::invalid_argument("Invalid severance pose");
                w.severedAt=Pose{{a[0],a[1],a[2]-station},iron::angles(a[3])};
            }
            if(!resume->wounds.emplace(room,w).second)throw std::invalid_argument("Duplicate wound record");
        }
        if(!std::isfinite(resume->time) || resume->time<0 ||
           std::any_of(resume->cleared.begin(),resume->cleared.end(),[&](int i){return !validResident(i);}) ||
           std::any_of(resume->groundRooms.begin(),resume->groundRooms.end(),[&](auto pair){return !valid(pair.second);}))
            throw std::invalid_argument("Invalid dungeon checkpoint");
    }
    if(resume){
        const auto& doc=saved.at("dungeon");
        for(const auto& [key,hp]:restoredFlanks){
            if(key==std::numeric_limits<int>::min() ||
               (key<0 && !resume->mimic.awakened.contains(-1-key)) ||
               (key>=0 && (!resume->layout.containsRoom(key) ||
                (!dungeon::DungeonLayout::residentRoom(key) && !resume->awakenedMirrors.contains(key)))))
                throw std::invalid_argument("Invalid rhythm encounter");
            for(unsigned i=0;i<hp.size();++i)
                if(hp[i]<0 || hp[i]>state->balance.enemy(state->flankActor(resume->seed,key,i)).at("health").get<int>())
                    throw std::invalid_argument("Invalid rhythm flank health");
        }
        // A pending member in an earlier serial wave already earned its kill.
        // Respawn its replacement as the lead of the new group.
        if(doc.contains("rhythmWaves")){
            std::set<int> seen;
            for(const auto& wave:doc.at("rhythmWaves")){
                const int room=wave.at("room"),total=wave.at("total"),defeated=wave.at("defeated");
                const float delay=wave.at("delay");const bool pending=wave.at("pending");
                if(!seen.insert(room).second || !resume->layout.containsRoom(room) ||
                   !dungeon::DungeonLayout::residentRoom(room) || total<1 || total>6 ||
                   defeated<0 || defeated>total || !std::isfinite(delay) || delay<-.2f || delay>1.f ||
                   (pending && (defeated<1 || defeated>=total)))
                    throw std::invalid_argument("Invalid rhythm wave checkpoint");
                if(pending && !resume->cleared.contains(room))resume->wounds.erase(room);
            }
        }
    }
    const int retreatedRoom=resume && saved.at("dungeon").value("retreated",false)?resume->layout.index():-1;
    const bool mountedLampLit=saved.value("mountedLampLit",true);
    if(resume){
        auto positioned=saved;
        shiftGroundStations(positioned,*resume,-1.f);
        state->inv.restore(positioned);
    }else state->inv.restore(saved);
    state->rhythmFlanks={};state->rhythmGroup.reset();state->flankHealth=std::move(restoredFlanks);
    state->psxChestStart.clear();
    state->mountedLampLit=mountedLampLit;
    if(state->deathMenu){
        state->deathMenu=false;
        state->paused=false;
        state->pauseMenu.resetInput();
    }
    if(resume){
        state->endCombatMotion();state->guardedBeat=-1;state->retreatedRoom=retreatedRoom;state->retreatHeld=false;
        state->dungeon=std::move(resume);
        if(state->rhythmEnabled)setNocteMode(savedStyle);
        state->rhythmClock.restore(saved.at("dungeon").value("soundtrack",Json{}));
        state->rhythmConsumed=state->threatBeat=-1;state->threatArmed=false;
    }
    state->resetCrossing();
    state->avatar.resetInjuryMotion();state->interrupt();state->dockBook();state->open=false;state->falling.clear();
    state->parchmentInk.room=-1;
    for(auto& b:state->bolts)state->target->miss(b.ticket);
    state->bolts.clear();state->target->restart();state->counterWeapon.clear();
    state->sounds.clear();state->exertionDelay=0;
    state->metabolic=0;state->walked=0;
    for(const auto& [id,item]:state->inv.items())
        if(item.location.place==Place::Ground && (!state->dungeon || !state->dungeon->levitatingLoot.contains(id)))state->falling[id]=0;
}
void ControlsScene::setRhythmEnabled(bool enabled){
    if(enabled && !state->relicSet)state->relicSet.emplace(state->assetsRoot);
    if(enabled && !state->psx)state->psx.emplace(state->assetsRoot);
    state->avatar.usePsxSleeves(state->assetsRoot,enabled);
    if(!enabled){
        state->psx.reset();state->relicGeometry={};
        state->chainPerformance={};state->chainGrip={};
    }
    state->endCombatMotion();state->guardedBeat=-1;state->retreatedRoom=-1;
    if(state->dungeon){state->dungeon->rhythmGroups=enabled;state->dungeon->refreshArt();}
    state->rhythmEnabled=enabled;state->rhythmFlanks={};state->rhythmGroup.reset();
    state->rhythmClock.reset();state->rhythmConsumed=-1;
    state->sentence.reset();
}
void ControlsScene::setNocteMode(int mode){
    if(mode<0 || mode>4)throw std::invalid_argument("Invalid Nocte mode");
    if(mode && !state->rhythmEnabled)throw std::invalid_argument("Nocte requires rhythm combat");
    const auto selected=static_cast<nocte::Mode>(mode);
    state->rhythmClock.useNocte(selected!=nocte::Mode::Default);
    state->endCombatMotion();state->nocteState.mode=selected;state->nocteState.reset();
}
int ControlsScene::nocteMode()const{return static_cast<int>(state->nocteState.mode);}
bool ControlsScene::rhythmCombatActive()const{return state->combatMotion.active();}
float ControlsScene::worldTimeScale()const{return state->sentence.timeScale;}
float ControlsScene::worldDesaturate()const{return state->sentence.worldDesaturate;}
bool ControlsScene::phantomWallsLocked()const{return state->sentence.wallsLocked;}
float ControlsScene::phantomWallAlpha()const{return state->sentence.wallAlpha;}
int ControlsScene::sentenceActiveAttacker()const{return state->sentence.activeAttacker;}
int ControlsScene::sentenceComboTarget()const{return state->sentence.comboTarget;}
int ControlsScene::sentenceComboHits()const{return state->sentence.comboHits;}
bool ControlsScene::sentenceCueActive()const{return state->sentence.cueActive;}
rhythm::Playback ControlsScene::rhythmPlayback()const{
    if(!state->rhythmEnabled || !state->dungeon || state->paused || state->open)return {};
    return state->rhythmClock.playback();
}
bool ControlsScene::backpackOpen()const{return state->open;}
Vec3 ControlsScene::slotPosition(int i)const{return state->cell(i);}
Vec3 ControlsScene::dollPosition(BodyPart part)const{return state->armourSpot(static_cast<int>(part));}
Vec3 ControlsScene::dollHolsterPosition(int h)const{return state->rack(h);}
Vec3 ControlsScene::hipPosition(int h)const{return state->hip(h);}
Vec3 ControlsScene::ammoPocketPosition(Ammo type)const{return hands::apply(state->beltPocket(type),{0,.030f,0});}
Vec3 ControlsScene::grimoirePosition()const{return state->bookPose().p;}
Vec3 ControlsScene::lanternHookPosition()const{return state->lanternHook().p;}
Vec3 ControlsScene::shoulderPosition(int h)const{return state->shoulder(h);}
int ControlsScene::targetGuard()const{return state->target->guard();}
std::optional<Vec3> ControlsScene::chestLatch()const{
    if(inDungeon() && state->dungeon->art.chest)return state->dungeon->art.chest->latch;
    return {};
}
std::vector<HostileProjectile> ControlsScene::hostileProjectiles()const{
    std::vector<HostileProjectile> out;
    if(state->dungeon)for(const auto& bolt:state->dungeon->attack.bolts)
        if(bolt.age>=bolt.delay)out.push_back({bolt.position,bolt.marked});
    return out;
}
std::vector<Vec3> ControlsScene::rhythmFlankCenters()const{
    std::vector<Vec3> centers;
    for(size_t i=0;i<state->rhythmFlanks.size();++i)
        if(state->liveRhythmFlank(i))centers.push_back(state->rhythmFlankCenter(i));
    return centers;
}
bool ControlsScene::residentPresent()const{return state->hasTarget();}
int ControlsScene::residentInjury()const{return state->residentStage();}
Vec3 ControlsScene::residentCenter()const{return state->targetCenter();}
iron::Vec3 ControlsScene::skinCondition()const{return state->avatar.skinCondition();}
int ControlsScene::targetHealth()const{return state->target->health();}
} // namespace vesper::vr
