#include "dungeon_hazard_art.hpp"
#include "mimic_art.hpp"
#include "weapon_motion.hpp"
#include "rune_casting.hpp"
#include <sstream>
#include "controls_scene.hpp"
#include "spell_aim.hpp"
#include <atomic>
#include <chrono>
#include <random>
#include "room_feature_art.hpp"
#include "pack_parchment.hpp"
#include "chained_spellbook.hpp"
#include "controls_art.hpp"
#include "relic_weapons.hpp"
#include "psx_mirror.hpp"
#include "psx_assets.hpp"
#include "melee_cue.hpp"
#include "combat_cadence.hpp"
#include "polearm_spin.hpp"
#include "pistol_chambers.hpp"
#include "vr_inventory.hpp"
#include "vr_motion.hpp"
#include "dungeon_run.hpp"
#include "city_run.hpp"
#include "dungeon_traversal_art.hpp"
#include "injury_art.hpp"
#include "gothic_label.hpp"
#include "combat_recipes.hpp"
#include "combat_fx.hpp"
#include "redesigned_sfx.hpp"
#include "retro_vfx.hpp"
#include "retro_flipbook.hpp"
#include "ranged_workings.hpp"
#include "surgical_dismemberment.hpp"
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
    Pose pose; // Flight position is the blade center/tip reference.
    Pose basePose; // Initial flight orientation (before end-over-end spin).
    Vec3 localTip;
    float seconds;
    float elapsed=0.f;
    bool returning=false;
    Vec3 velocity{};
    float spinAngle=0.f;
    float duration=3.0f;
    bool autoAimed=false;
    int targetSlot=-1;
    Vec3 targetCore{};
    Vec3 returnStartPos{};
    float returnStartTime=0.f;
};
// Gorn-style blade-only inertia flex: locks the hilt/handle rigidly to the VR grip
// pose (zero loose handle drift or lag!) while bending strictly the distal blade/shaft
// smoothly (quadratic cantilever) with swing inertia and exact Jacobian normals.
struct BladeFlexState {
    bool ready=false;
    Pose rigidPose{};
    Vec3 localAxis{0,0,-1};
    Vec3 localStrike{0,0,-.5f};
    float hiltSpan=.10f;
    float bladeSpan=.55f;
    Vec3 tipPos{};
    Vec3 tipVel{};
    Vec3 bendWorld{};
    void reset(){ready=false;tipVel={};bendWorld={};}
    void reframe(Pose change){
        if(!ready)return;
        rigidPose.p=hands::apply(change,rigidPose.p);
        rigidPose.q=iron::compose(change.q,rigidPose.q);
        tipPos=hands::apply(change,tipPos);
        tipVel=iron::rotate(change.q,tipVel);
        bendWorld=iron::rotate(change.q,bendWorld);
    }
    float weight(Vec3 local)const{
        const float along=iron::dot(local,localAxis);
        if(along<=hiltSpan)return 0.f;
        const float u=(along-hiltSpan)/std::max(.05f,bladeSpan);
        return u<=1.25f?u*u:(1.5625f+2.5f*(u-1.25f));
    }
    Vec3 point(Vec3 local)const{
        return hands::apply(rigidPose,local)+bendWorld*weight(local);
    }
    // Exact inverse-transpose normal transform for transverse cantilever bend:
    // P(x) = R*x + B*w(x.a), B perp R*a => J^{-T} n = R*n - w'(s)*(B.(R*n))*(R*a).
    Vec3 normal(Vec3 local,Vec3 n)const{
        const Vec3 rn=iron::rotate(rigidPose.q,n);
        const float along=iron::dot(local,localAxis);
        if(along<=hiltSpan)return rn;
        const float invSpan=1.f/std::max(.05f,bladeSpan);
        const float u=(along-hiltSpan)*invSpan;
        const float dwDs=(u<=1.25f?(2.f*u):2.5f)*invSpan;
        const Vec3 worldAxis=iron::rotate(rigidPose.q,localAxis);
        return iron::unit(rn-worldAxis*(dwDs*iron::dot(bendWorld,rn)),rn);
    }
    void step(float dt,Pose targetRigid,Vec3 strikeCenter,float massKg,
              Vec3 bodyDelta,float compliance,bool twoHanded,float authoredHiltSpan=0.f,
              std::optional<Vec3> explicitAxis=std::nullopt){
        if(ready){
            rigidPose.p=rigidPose.p+bodyDelta;
            tipPos=tipPos+bodyDelta;
        }
        rigidPose=targetRigid;
        localStrike=strikeCenter;
        const float reach=std::max(.16f,iron::length(strikeCenter));
        localAxis=explicitAxis?iron::unit(*explicitAxis,{0,0,-1}):(strikeCenter*(1.f/reach));
        const float axialReach=explicitAxis?std::max(.16f,iron::dot(strikeCenter,localAxis)):reach;
        const float spanReach=explicitAxis?std::max(axialReach,reach):reach;
        // Handle & guard (plus 2H support grip) stay 100% rigid in hand; smooth quadratic bend begins distal of flex_start_m.
        if(authoredHiltSpan>0.f && std::isfinite(authoredHiltSpan)){
            hiltSpan=std::clamp(authoredHiltSpan,.05f,std::max(.06f,spanReach-.10f));
        }else{
            hiltSpan=twoHanded?std::clamp(spanReach*.28f,.12f,.28f):std::clamp(spanReach*.22f,.09f,.16f);
        }
        bladeSpan=std::max(.12f,spanReach-hiltSpan);
        const Vec3 rigidTip=hands::apply(rigidPose,strikeCenter);
        if(!ready || !(dt>0.f && dt<=.15f) || iron::length(rigidTip-tipPos)>1.4f){
            ready=true;tipPos=rigidTip;tipVel={};bendWorld={};return;
        }
        const float mass=std::clamp(massKg,.35f,6.0f);
        const float soft=std::clamp(compliance,.50f,2.6f);
        const float omega=std::clamp(22.f/std::sqrt(mass*soft*.55f),14.f,34.f);
        const float zeta=.66f;
        const Vec3 axisWorld=iron::rotate(rigidPose.q,localAxis);
        const int sub=std::max(1,int(std::ceil(dt*240.f)));
        const float h=dt/float(sub);
        for(int i=0;i<sub;++i){
            const Vec3 err=rigidTip-tipPos;
            const Vec3 acc=err*(omega*omega)-tipVel*(2.f*zeta*omega);
            tipVel=tipVel+acc*h;
            tipPos=tipPos+tipVel*h;
            const Vec3 delta=tipPos-rigidTip;
            bendWorld=delta-axisWorld*iron::dot(delta,axisWorld);
            const float maxBend=bladeSpan*std::clamp(.32f*soft,.20f,.44f);
            const float bLen=iron::length(bendWorld);
            if(bLen>maxBend){
                const Vec3 dir=bendWorld*(1.f/bLen);
                bendWorld=dir*maxBend;
                tipPos=rigidTip+bendWorld;
                tipVel=tipVel-dir*std::max(0.f,iron::dot(tipVel,dir));
            }
        }
    }
    void strikeRecoil(Vec3 travel,bool guard){
        if(!ready || iron::length(travel)<.001f)return;
        const Vec3 axisWorld=iron::rotate(rigidPose.q,localAxis);
        const Vec3 incoming=iron::unit(travel);
        const Vec3 perp=incoming-axisWorld*iron::dot(incoming,axisWorld);
        tipVel=tipVel-perp*(guard?3.2f:1.35f);
    }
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
    BladeFlexState bladeFlex;
    PolearmSpin spin;
    ReloadGesture reload;
    Ammo carriedRound=Ammo::Plain;
    CockGesture cock;
    RifleLeverGesture rifleLever;
    // Lever-action rifle pump, post-pump accidental-discharge safeguard, and
    // offhand-release full-open lever lock for cartridge loading.
    bool triggerBlockedUntilRelease=false;
    float postPumpGuardTimer=0.f;
    bool leverLockedOpen=false;
    float leverOpenProgress=0.f;
    bool leverReachedFullOpen=false;
    bool leverPumpConsumed=false;
    std::optional<Vec3> leverStartRel;
    iron::Quaternion leverFrame{};
    CylinderFlick flick;
    bool chamberFlickConsumed=false;
    BreechFlick pistolCock;
    float breechVisual=0,spinTime=0,indexAnimation=-1;
    uint32_t shotCounter=0;
    std::optional<Vec3> cylinderTouch;
    bool cylinderUsesPinch=false;
    float cylinderTravel=0;
    std::optional<BladeGuard> blade;
    std::optional<Vec3> disk,previousDisk;
    std::optional<Vec3> prevRiflePos;
    std::optional<Vec3> prevButtBase,prevButtEnd;
    std::optional<Vec3> prevBladeTip,prevBladeBase;
    float rifleMeleeCooldown=0.f,surgicalSlashSfxCooldown=0.f,flatSlapCooldown=0.f,whooshTravel=0.f;
    std::array<float,surgical::SurgicalEncounter::kMaxSlots> slotHitCooldown{};
    float vistaHitCooldown=0.f;
    float guardHeldTime=0.f;
    BladeGuard previousBlade{};
    Pose displayed{};
    float release=-1,cooldown=0,clipTime=0;
    std::string clip;
};
struct Bolt {Vec3 p,velocity; float remaining,radius; uint64_t ticket; std::string weapon; bool returned; DamageType element; AttackDynamics fx; float age=0;Ammo ammo=Ammo::Plain;int throwHand=-1;std::optional<Vec3> barrelStart;};
struct EjectedBrass {Vec3 p,velocity,spinAxis; float angle=0,spinRate=0,age=0,lifetime=1.15f; Vec3 colour;};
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
    bool surgicalEnabled=false;
    surgical::SurgicalEncounter surgicalEncounter;
    bool psxAssetsEnabled()const{return true;}
    size_t legacyAssetDraws=0;
    double worldAnimTime=0.0;
    std::vector<EjectedBrass> ejectedBrass;
    static constexpr float kCorpseGibDuration=0.80f;
    static constexpr float kCorpseEvapDuration=2.20f;
    float leadOrbitSign=1.f;
    float leadDeathTime=0.f;
    Vec3 leadDeathDir{0,0,-1};
    bool leadEvaporating=false,leadEvaporated=false;
    float leadEvapTime=0.f;
    float partnerDeathTime=0.f;
    bool partnerEvaporating=false,partnerEvaporated=false;
    float partnerEvapTime=0.f;
    std::optional<RelicWeapons> relicSet;
    std::optional<PsxAssets> psx;
    RelicBatches relicGeometry;
    std::map<int,RelicBatches> vistaRelicGeometry;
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
        else{++legacyAssetDraws;art.draw(meshes[wardBatch],loadType(ammo).roundAsset,pose,scale);}
    }
    static PsxAssets::PickupBounds psxPickupBounds(const std::string& key,const RelicWeapon& model){
        if(const auto b=PsxAssets::pickupBoundsForKey(key))return *b;
        return {model.extent,2.f*model.half.y,model.centre,model.half};
    }
    void drawPickupLantern(const RelicWeapon& lantern,Pose pose,Vec3 gripPoint,
                           const std::string&,bool lit){
        const auto bounds=psxPickupBounds("pilgrim_lantern",lantern);
        const float scale=bounds.extent/lantern.extent;
        const auto grip=lantern.tag("tag_grip").value_or(lantern.centre);
        pose.p=gripPoint-rotate(pose.q,grip*scale);
        lantern.place(relicGeometry,pose,lit?15.f:0.f,scale);
    }
    Vec3 lanternFlameWorldPos(Pose lampPose,Vec3 gripPoint)const{
        if(const auto* lantern=psxPickup("pilgrim_lantern")){
            const auto bounds=psxPickupBounds("pilgrim_lantern",*lantern);
            const float scale=bounds.extent/lantern->extent;
            const auto grip=lantern->tag("tag_grip").value_or(lantern->centre);
            const Vec3 base=gripPoint-rotate(lampPose.q,grip*scale);
            // Flame diamond sits inside the 4-sided glass lantern cage at y ~ 0.078 m above base.
            return base+rotate(lampPose.q,Vec3{0.f,.078f*scale,0.f});
        }
        return hands::apply(lampPose,{0.f,.115f,0.f});
    }
    const RelicWeapon* relic(const std::string& key) const {
        return psxAssetsEnabled() && relicSet ? relicSet->get(key) : nullptr;
    }
    std::string psxEnemyId(int key,unsigned variant=0)const {
        if(!psxAssetsEnabled() || !psx || !dungeon)return {};
        const auto room=DungeonRun::woundRoom(key);
        const auto floor=std::clamp(dungeon::DungeonLayout::district(room),0,7);
        const unsigned roll=chamberNoise(dungeon->seed, key+int(variant)*7919);
        // A room/slot identity is deterministic across visits and checkpoint
        // restores, while the saved encounter ID still owns combat and wounds.
        const std::string id=dungeonDenizen(dungeon->speciesAt(key));
        if(id.empty())return psx->enemyId(floor,roll&3u);
        const auto& actors=attacks.at("actors");
        const auto actorIt=actors.find(id);
        if(actorIt==actors.end() || !actorIt->contains("attack"))return psx->enemyId(floor,roll&3u);
        const auto response=actorIt->at("attack").value("response",std::string{});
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
        return (id.empty() || !psx || !psx->hasEnemy(id))?nullptr:&psx->enemyById(id);
    }
    static bool psxHasClip(const RelicWeapon& model,std::string_view clip){
        if(!model.entry.contains("clips"))return false;
        const auto& clips=model.entry.at("clips");
        return clips.is_object() && clips.contains(std::string(clip));
    }
    static float psxClipFrame(const RelicWeapon& model,std::string_view clip,float fraction,
                              std::string_view fallbackClip="rest",float fallbackFraction=0.f){
        const float maxFrame=std::max(0.f,float(model.entry.value("frames",1))-1.f);
        auto sampleClip=[&](std::string_view name,float frac)->std::optional<float>{
            if(!model.entry.contains("clips"))return std::nullopt;
            const auto& clips=model.entry.at("clips");
            const auto it=clips.find(std::string(name));
            if(it==clips.end() || !it->is_object())return std::nullopt;
            const int start=it->value("start",0);
            const int count=std::max(1,it->value("count",1));
            const float f=std::isfinite(frac)?std::clamp(frac,0.f,1.f):0.f;
            return std::clamp(float(start)+f*float(count-1),0.f,maxFrame);
        };
        if(const auto hit=sampleClip(clip,fraction))return *hit;
        if(const auto fb=sampleClip(fallbackClip,fallbackFraction))return *fb;
        return 0.f;
    }
    float psxFrame(const RelicWeapon& model,int stage,double attack,double stagger,bool lead=true,
                   float gait=0.f,bool injured=false,float deathTime=-1.f)const {
        if(stage>=4 || deathTime>=0.f){
            const float dtDead=deathTime>=0.f?deathTime:kCorpseGibDuration;
            if(dtDead<kCorpseGibDuration){
                const float frac=std::clamp(dtDead/kCorpseGibDuration,0.f,1.f);
                return psxClipFrame(model,"gibbing",frac,"stagger",frac);
            }
            const float settle=std::clamp((dtDead-kCorpseGibDuration)/.25f,0.f,1.f);
            return psxClipFrame(model,"corpse",settle,"stagger",1.f);
        }
        if(stagger>=0)return psxClipFrame(model,"stagger",std::clamp(float(stagger),0.f,1.f),"rest",0.f);
        if(attack>=0)return psxClipFrame(model,"tell_strike",std::clamp(float(attack/.8),0.f,1.f),"idle",0.f);
        (void)lead;
        if(injured){
            const double cadence=gait>.08f?.60:.95;
            const float phase=float(std::fmod(std::max(0.,worldAnimTime),cadence)/cadence);
            return psxClipFrame(model,"injured",phase,"idle",phase);
        }
        const double cadence=gait>.08f?.52:.8;
        const float phase=float(std::fmod(std::max(0.,worldAnimTime),cadence)/cadence);
        return psxClipFrame(model,"idle",phase,"rest",0.f);
    }
    float enemyHeightFor(int key,unsigned variant,float fallback)const {
        const auto id=psxEnemyId(key,variant);
        if(!id.empty())return surgical::psxTargetHeightM(id,fallback);
        return std::max(1.25f,fallback);
    }
    surgical::ArchetypeStats enemyArchetypeFor(int key,unsigned variant=0)const {
        const auto id=psxEnemyId(key,variant);
        bool hasRanged=false;
        if(dungeon && !surgical::isHoundOrBeastSpecies(id)){
            const std::string actor=(variant==0)?dungeon->actorId(false):dungeon->actorId(true);
            if(!actor.empty()){
                const auto& actors=attacks.at("actors");
                if(auto it=actors.find(actor);it!=actors.end() && it->contains("attack"))
                    hasRanged=it->at("attack").contains("pattern");
            }
        }
        return surgical::archetypeForEnemy(id.empty() && dungeon?std::string_view(dungeon->actorId()):std::string_view(id),hasRanged);
    }
    float psxScale(const RelicWeapon& model,float height)const {
        const float safeH=std::clamp(height,1.25f,2.55f);
        return model.half.y>.001f?safeH/(2.f*model.half.y):1.f;
    }
    float psxScale(const RelicWeapon& model)const {
        const float h=dungeon?enemyHeightFor(dungeon->residentKey(),0,dungeon->enemyHeight):1.86f;
        return psxScale(model,h);
    }
    Pose psxPose(Vec3 foot,float yaw)const {return {foot,iron::angles(yaw+iron::pi)};}
    std::map<int,double> psxChestStart;
    static std::string psxFloorProp(const char* type,int floor){
        return std::string(type)+"_floor_0"+std::to_string(floor+1);
    }
    struct PsxChestPlacement {
        const RelicWeapon* model=nullptr;
        Pose pose{};
        float scale=1.f;
        Vec3 lidWorld{};
    };
    std::optional<PsxChestPlacement> psxChestPlacementForLevel(const ChestMount& mount,int floor)const{
        if(!psxAssetsEnabled() || !psx || !dungeon)return {};
        const auto& model=psx->prop(psxFloorProp("chest",floor));
        const float scale=std::min(.66f,.55f/std::max(.01f,2*model.half.x));
        const auto q=iron::angles(std::atan2(-mount.inward.x,-mount.inward.z));
        const Vec3 sill=mount.latch-Vec3{0,.202f,0};
        const Pose pose{sill+Vec3{0,.004f,0}+mount.inward*.03f,q};
        const Vec3 lidLocal=model.tag("tag_lid").value_or(Vec3{0,model.half.y*1.5f,0});
        const Vec3 lidWorld=pose.p+rotate(pose.q,lidLocal*scale);
        return PsxChestPlacement{&model,pose,scale,lidWorld};
    }
    std::optional<PsxChestPlacement> psxChestPlacement(const ChestMount& mount)const{
        if(!dungeon)return {};
        return psxChestPlacementForLevel(mount,dungeon->layout.room().level);
    }
    Vec3 chestGrabPoint(const ChestMount& mount)const{
        if(const auto placed=psxChestPlacement(mount))return placed->lidWorld;
        return mount.latch;
    }
    bool isMimicSpawned(int key)const{
        if(!dungeon)return false;
        if(dungeon->mimic.active==key)return true;
        for(const auto& e:extraEnemies)
            if(e.isMimic && e.mimicKey==key && e.foe && e.foe->health()>0)return true;
        return false;
    }
    void drawPsxChests(){
        if(!psxAssetsEnabled() || !psx || !dungeon)return;
        auto& run=*dungeon;const int room=run.layout.index();
        for(bool second:{false,true}){
            const auto& mount=second?run.art.secondChest:run.art.chest;
            const int key=MimicState::key(room,second);
            if(!mount || isMimicSpawned(key))continue;
            const auto placed=psxChestPlacement(*mount);
            if(!placed)continue;
            const auto& model=*placed->model;
            const bool opened=(second?run.openedSecondChests:run.openedChests).contains(room);
            float frame=0;
            if(opened){
                const auto started=psxChestStart.find(key);
                frame=started==psxChestStart.end()?model.clipFrame("opened_idle",0):
                    model.clipFrame("open",std::clamp(float((run.time-started->second)/.8),0.f,1.f));
            }
            model.place(relicGeometry,placed->pose,frame,placed->scale);
        }
        for(const auto& vc:run.vistaChests){
            const auto placed=psxChestPlacementForLevel(vc.mount,vc.level);
            if(!placed)continue;
            const auto& model=*placed->model;
            const float frame=vc.opened?model.clipFrame("opened_idle",0):0.f;
            model.place(vistaRelicGeometry[vc.roomIndex],placed->pose,frame,placed->scale);
        }
    }
    struct RoomDecoration {
        enum class DecorMaterial : uint8_t { Stone, Wood, Metal, Ceramic };
        int roomIndex=-1;
        int slotIndex=0;
        std::string id;
        Vec3 foot{};
        float yaw=0.f;
        float scale=1.f;
        float height=1.f;
        float radius=.32f;
        bool shattered=false;
        float shatterTime=0.f;
        DecorMaterial material=DecorMaterial::Stone;
    };
    static constexpr float kDecorShatterDuration=14.f/15.f;
    static constexpr float kDecorRubbleDuration=5.f/15.f;
    std::vector<RoomDecoration> roomDecorations;
    std::map<int,uint32_t> shatteredDecorations;
    int roomDecorationsRoom=-1;
    float decorationFrame(const RoomDecoration& d,const RelicWeapon& model)const{
        if(!d.shattered)return psxClipFrame(model,"intact",0.f,"rest",0.f);
        if(d.shatterTime<kDecorShatterDuration){
            const float frac=std::clamp(d.shatterTime/kDecorShatterDuration,0.f,1.f);
            return psxClipFrame(model,"shatter",frac,"rest",0.f);
        }
        const float settle=std::clamp((d.shatterTime-kDecorShatterDuration)/kDecorRubbleDuration,0.f,1.f);
        return psxClipFrame(model,"rubble",settle,"shatter",1.f);
    }
    void rebuildRoomDecorations(){
        roomDecorations.clear();
        roomDecorationsRoom=dungeon?dungeon->layout.index():-1;
        if(!dungeon || !psxAssetsEnabled() || !psx || !psx->hasDecorations())return;
        const auto& run=*dungeon;
        const auto& room=run.layout.room();
        // Skip lift/moving-dock/spiral-stair chambers and very narrow passages so walkways stay 100% clear.
        if(room.carrier || room.platform || room.spiralStair || room.halfWidth<.50f || (room.floors.empty() && room.sectors.empty()))return;
        const int floorIdx=std::clamp(room.level,0,7);
        const auto& ids=psx->floorDecorations(floorIdx);
        if(ids.empty())return;

        auto distToPath=[&](const std::vector<Vec3>& path,Vec3 p){
            float best=1e9f;
            for(size_t i=0;i<path.size();++i){
                best=std::min(best,std::hypot(p.x-path[i].x,p.z-path[i].z));
                if(i+1<path.size()){
                    const Vec3 a=path[i],b=path[i+1];
                    const Vec3 ab{b.x-a.x,0.f,b.z-a.z};
                    const float len2=iron::dot(ab,ab);
                    if(len2>1e-6f){
                        const float t=std::clamp(iron::dot(Vec3{p.x-a.x,0.f,p.z-a.z},ab)/len2,0.f,1.f);
                        best=std::min(best,std::hypot(p.x-(a.x+ab.x*t),p.z-(a.z+ab.z*t)));
                    }
                }
            }
            return best;
        };
        auto clearOfWorldFeatures=[&](Vec3 p,float rad){
            if(!room.walkable(p))return false;
            const float y0=room.height(p.x,p.z);
            // Keep decorations strictly on flat level margins (never on stairs or ramps).
            for(const Vec3& off:{Vec3{.18f,0,0},Vec3{-.18f,0,0},Vec3{0,0,.18f},Vec3{0,0,-.18f}}){
                const Vec3 probe=p+off;
                if(room.walkable(probe) && std::abs(room.height(probe.x,probe.z)-y0)>.05f)return false;
            }
            const float pathMin=.36f+rad*.18f;
            if(distToPath(room.path,p)<pathMin)return false;
            if(!room.branchPath.empty() && distToPath(room.branchPath,p)<pathMin)return false;
            if(!room.crossroadPath.empty() && distToPath(room.crossroadPath,p)<pathMin)return false;
            auto gateTooClose=[&](const dungeon::Gate& g){
                return std::hypot(p.x-g.center.x,p.z-g.center.z)<std::max(.78f,g.halfWidth+.24f);
            };
            if(gateTooClose(room.entry) || gateTooClose(room.exit))return false;
            if(room.branch && gateTooClose(*room.branch))return false;
            if(room.crossroad && gateTooClose(*room.crossroad))return false;
            if(room.obstacle.kind!=dungeon::BodyMove::Walk && std::abs(room.obstacle.side(p))<.78f)return false;
            if(room.dropLedge && std::abs(room.dropLedge->side(p))<.72f)return false;
            if(room.needles && std::hypot(p.x-room.needles->center.x,p.z-room.needles->center.z)<.85f)return false;
            if(room.hazard && std::hypot(p.x-room.hazard->center.x,p.z-room.hazard->center.z)<
                std::max(.80f,std::hypot(room.hazard->halfWidth,room.hazard->halfLength)+.25f))return false;
            if(run.art.chest && std::hypot(p.x-run.art.chest->latch.x,p.z-run.art.chest->latch.z)<.68f)return false;
            if(run.art.secondChest && std::hypot(p.x-run.art.secondChest->latch.x,p.z-run.art.secondChest->latch.z)<.68f)return false;
            if(run.art.mirror && std::hypot(p.x-run.art.mirror->center.x,p.z-run.art.mirror->center.z)<.72f)return false;
            if(run.art.inscription && std::hypot(p.x-run.art.inscription->center.x,p.z-run.art.inscription->center.z)<.68f)return false;
            if(run.art.service && std::hypot(p.x-run.art.service->foot.x,p.z-run.art.service->foot.z)<.82f)return false;
            for(const Vec3& post:room.patrolPosts)
                if(std::hypot(p.x-post.x,p.z-post.z)<.52f)return false;
            return true;
        };

        struct Cand { Vec3 pos; Vec3 inward; uint32_t rank; };
        std::vector<Cand> candidates;
        uint32_t edgeIdx=0;
        for(const auto& e:room.edges){
            ++edgeIdx;
            const Vec3 ab{e.b.x-e.a.x,0.f,e.b.z-e.a.z};
            const float len=std::hypot(ab.x,ab.z);
            if(len<.60f)continue;
            const Vec3 dir=ab*(1.f/len);
            Vec3 inward{-dir.z,0.f,dir.x};
            const Vec3 mid=(e.a+e.b)*.5f;
            const bool posOk=room.walkable(mid+inward*.24f);
            const bool negOk=room.walkable(mid-inward*.24f);
            if(!posOk && negOk)inward=inward*-1.f;
            else if(!posOk && !negOk)continue;
            for(float frac:{.18f,.82f,.35f,.65f,.50f}){
                const Vec3 base=e.a+ab*frac;
                const Vec3 pos=base+inward*.24f;
                if(!clearOfWorldFeatures(pos,.24f))continue;
                const uint32_t rank=chamberNoise(run.seed^0x4445434Fu,room.index*97+int(edgeIdx)*7+int(frac*100.f));
                candidates.push_back({pos,inward,rank});
            }
        }
        std::sort(candidates.begin(),candidates.end(),[](const Cand& a,const Cand& b){return a.rank<b.rank;});
        const int targetCount=1+int(chamberNoise(run.seed^0x44434e54u,room.index)%2u); // 1 or 2 per suitable room
        const uint32_t brokenMask=shatteredDecorations.contains(room.index)?shatteredDecorations.at(room.index):0u;
        for(const auto& c:candidates){
            if(int(roomDecorations.size())>=targetCount)break;
            bool tooClose=false;
            for(const auto& existing:roomDecorations){
                if(std::hypot(c.pos.x-existing.foot.x,c.pos.z-existing.foot.z)<1.05f){tooClose=true;break;}
            }
            if(tooClose)continue;
            const int slotIdx=int(roomDecorations.size());
            const std::string& decorId=ids[(chamberNoise(run.seed^0x44494453u,room.index*13+slotIdx)+size_t(slotIdx))%ids.size()];
            const auto& model=psx->decoration(decorId);
            const float targetH=std::clamp(model.entry.value("height_m",1.10f),.55f,1.90f);
            const float scale=model.half.y>1e-3f?(targetH/(2.f*model.half.y)):1.f;
            const float rad=std::clamp(std::hypot(model.half.x,model.half.z)*scale,.18f,.42f);
            if(!clearOfWorldFeatures(c.pos,rad))continue;
            RoomDecoration d{};
            d.roomIndex=room.index;
            d.slotIndex=slotIdx;
            d.id=decorId;
            d.scale=scale;
            d.height=targetH;
            d.radius=rad;
            const float floorY=room.height(c.pos.x,c.pos.z);
            const float localMinY=model.centre.y-model.half.y;
            d.foot={c.pos.x,floorY-localMinY*scale,c.pos.z};
            d.yaw=std::atan2(c.inward.x,c.inward.z);
            const std::string matSound=model.entry.value("material_sound",std::string("stone"));
            const bool isCeramic=(d.id.find("urn")!=std::string::npos || d.id.find("vase")!=std::string::npos ||
                d.id.find("phial")!=std::string::npos || d.id.find("glass")!=std::string::npos ||
                d.id.find("vessel")!=std::string::npos || d.id.find("lantern")!=std::string::npos ||
                d.id.find("jar")!=std::string::npos || d.id.find("chalice")!=std::string::npos);
            if(matSound=="wood")d.material=RoomDecoration::DecorMaterial::Wood;
            else if(matSound=="metal")d.material=RoomDecoration::DecorMaterial::Metal;
            else if(isCeramic)d.material=RoomDecoration::DecorMaterial::Ceramic;
            else d.material=RoomDecoration::DecorMaterial::Stone;
            if((brokenMask & (1u<<slotIdx))!=0u){
                d.shattered=true;
                d.shatterTime=kDecorShatterDuration+kDecorRubbleDuration;
            }
            roomDecorations.push_back(std::move(d));
        }
    }
    void stepRoomDecorations(float dt){
        if(!dungeon || !psxAssetsEnabled() || !psx || !psx->hasDecorations()){
            roomDecorations.clear();
            roomDecorationsRoom=-1;
            return;
        }
        if(roomDecorationsRoom!=dungeon->layout.index())rebuildRoomDecorations();
        if(dt<=0.f)return;
        for(auto& d:roomDecorations){
            if(d.shattered && d.shatterTime<kDecorShatterDuration+kDecorRubbleDuration+.5f){
                d.shatterTime+=dt;
            }
        }
    }
    int totalDecorationDrops=0;
    std::set<uint64_t> decorDropRolled;
    bool shatterDecoration(size_t idx,Vec3 hitPos,Vec3 dir,int hand=-1,uint64_t weaponId=0){
        if(!dungeon || idx>=roomDecorations.size())return false;
        auto& d=roomDecorations[idx];
        if(d.shattered)return false;
        d.shattered=true;
        d.shatterTime=1.f/15.f; // Immediately advance to first shatter frame (f1)!
        shatteredDecorations[d.roomIndex]|=(1u<<d.slotIndex);
        // Melee edge blunting: shattering props with a blade/polearm dulls the edge
        // just like striking enemies or glass (stone/metal props wear slightly more).
        const uint64_t bluntId=weaponId?weaponId:((hand>=0 && hand<2)?inv.at(Place::Hand,hand):0);
        if(bluntId){
            const int wearPts=(d.material==RoomDecoration::DecorMaterial::Stone ||
                               d.material==RoomDecoration::DecorMaterial::Metal)?2:1;
            inv.abrade(bluntId,wearPts);
        }
        flash(false,"intercept_spark",hitPos,iron::unit(dir,{0,1,0}));
        // Strictly inanimate material break/shatter foley — ZERO enemy death/vocal audio!
        switch(d.material){
        case RoomDecoration::DecorMaterial::Ceramic:
            emit(sfx::environment("arch_03_orchard_glass"),hitPos,.82f,SoundPriority::Normal);
            emit(sfx::foley("item_glass_phial_drop"),hitPos,.88f,SoundPriority::Normal);
            break;
        case RoomDecoration::DecorMaterial::Metal:
            emit(sfx::combat("contact_parry_steel"),hitPos,.68f,SoundPriority::Normal);
            emit(sfx::foley("item_brass_key_drop"),hitPos,.88f,SoundPriority::Normal);
            break;
        case RoomDecoration::DecorMaterial::Wood:
            emit(sfx::foley("step_wood_1"),hitPos,.92f,SoundPriority::Normal);
            emit(sfx::foley("land"),hitPos,.78f,SoundPriority::Normal);
            break;
        case RoomDecoration::DecorMaterial::Stone:
        default:
            emit(sfx::environment("arch_04_glaze_kiln_crack"),hitPos,.88f,SoundPriority::Normal);
            emit(sfx::foley("land"),hitPos,.80f,SoundPriority::Normal);
            break;
        }
        // Low-chance (~15%, deterministic per seed+room+decor) grounded pickup drop
        // onto clean walkable floor near the broken prop (cartridges, phial, bandage/tincture).
        const uint64_t dropKey=(uint64_t(uint32_t(d.roomIndex))<<16)|uint64_t(uint32_t(d.slotIndex));
        if(decorDropRolled.insert(dropKey).second){
            const uint32_t dropRoll=chamberNoise(dungeon->seed^0x44454352u,
                d.roomIndex*131+d.slotIndex*37+19);
            if((dropRoll%100u)<15u){
                static constexpr std::array<const char*,7> decorSpoils{
                    "plain_cartridges","heavy_cartridges","cinder_cartridges",
                    "mercy_phial","suture_spool","salt_purse","incense_cone"
                };
                const char* pickKey=decorSpoils[(dropRoll>>8)%decorSpoils.size()];
                const auto& chamber=dungeon->layout.room();
                Vec3 floorSpot=clampLootToNavigablePlayspace(chamber,d.foot);
                floorSpot.y=chamber.height(floorSpot.x,floorSpot.z);
                const auto dropId=inv.spawn(pickKey,floorSpot);
                dungeon->groundDrop(dropId,floorSpot);
                dungeon->deckCargo.erase(dropId);
                inv.move(dropId,{Place::Ground,0,floorSpot});
                ++totalDecorationDrops;
                foley(itemCue(pickKey,"drop"),floorSpot,.72f,SoundPriority::Normal);
            }
        }
        return true;
    }
    std::optional<size_t> hitRoomDecoration(Vec3 segA,Vec3 segB,float pad)const{
        if(!dungeon || roomDecorations.empty())return std::nullopt;
        const int curRoom=dungeon->layout.index();
        for(size_t i=0;i<roomDecorations.size();++i){
            const auto& d=roomDecorations[i];
            if(d.roomIndex!=curRoom || d.shattered)continue;
            const Vec3 low=d.foot+Vec3{0.f,d.height*.28f,0.f};
            const Vec3 mid=d.foot+Vec3{0.f,d.height*.56f,0.f};
            const Vec3 top=d.foot+Vec3{0.f,d.height*.82f,0.f};
            const float rad=d.radius+pad;
            if(touches(low,segA,segB,rad) || touches(mid,segA,segB,rad) || touches(top,segA,segB,rad))
                return i;
        }
        return std::nullopt;
    }
    void drawRoomDecorations(){
        if(!dungeon || !psxAssetsEnabled() || !psx || !psx->hasDecorations())return;
        const int curRoom=dungeon->layout.index();
        for(const auto& d:roomDecorations){
            if(d.roomIndex!=curRoom || !psx->hasDecoration(d.id))continue;
            const auto& model=psx->decoration(d.id);
            const float frame=decorationFrame(d,model);
            model.place(relicGeometry,psxPose(d.foot,d.yaw),frame,d.scale);
        }
    }

    // =========================================================================
    // Destructible Boss Arena Cover & Multistage Floor Boss Runtime
    // =========================================================================
    struct ArenaCoverPiece {
        int roomIndex=-1;
        int slotIndex=0;
        Vec3 position{};
        float yaw=0.f;
        float halfWidth=.62f;
        float halfDepth=.30f;
        float height=1.32f;
        uint8_t materialKind=0; // 0=StonePlinth, 1=IronBarricade, 2=TimberReliquary, 3=BoneOssuary
        float maxHp=90.f;
        float hp=90.f;
        ControlsScene::CoverState state=ControlsScene::CoverState::Intact;
        float damageFlash=0.f;
        float shatterAge=0.f;
    };
    struct CoverDebrisChunk {
        Vec3 pos{},vel{},spinAxis{0.f,1.f,0.f},halfSize{.07f,.05f,.07f},color{.40f,.38f,.35f};
        float angle=0.f,floorY=0.f,age=0.f;
        bool settled=false;
    };
    struct CoverHit {
        size_t index=0;
        float t=1.f;
        Vec3 point{};
    };
    std::vector<ArenaCoverPiece> arenaCovers;
    std::map<int,std::vector<float>> savedCoverHp;
    std::vector<CoverDebrisChunk> coverDebris;
    int arenaCoversRoom=-1;
    int arenaCoversStage=-1;
    int totalCoverBlockedProjectiles=0;
    int totalCoverShattered=0;

    static ControlsScene::CoverState coverStateForHp(float hp,float maxHp)noexcept{
        if(hp<=0.f)return ControlsScene::CoverState::Shattered;
        if(hp<=maxHp*.50f)return ControlsScene::CoverState::Damaged;
        return ControlsScene::CoverState::Intact;
    }
    static Vec3 coverBaseColor(uint8_t matKind)noexcept{
        switch(matKind){
        case 1: return {.26f,.27f,.30f}; // IronBarricade
        case 2: return {.34f,.24f,.16f}; // TimberReliquary
        case 3: return {.66f,.61f,.52f}; // BoneOssuary
        case 0:
        default: return {.42f,.40f,.38f}; // StonePlinth
        }
    }
    static Vec3 coverAccentColor(uint8_t matKind)noexcept{
        switch(matKind){
        case 1: return {.58f,.47f,.26f}; // Tarnished brass rivets
        case 2: return {.54f,.42f,.22f}; // Brass bands
        case 3: return {.46f,.13f,.11f}; // Oxblood binding
        case 0:
        default: return {.28f,.27f,.26f}; // Recessed ashlar mortar
        }
    }
    void emitCoverMaterialFoley(uint8_t matKind,Vec3 at,bool shattered){
        const float gain=shattered?.96f:.74f;
        switch(matKind){
        case 1: // IronBarricade
            emit(sfx::combat("contact_parry_steel"),at,gain,SoundPriority::Foreground);
            if(shattered)emit(sfx::foley("item_brass_key_drop"),at,.90f,SoundPriority::Normal);
            break;
        case 2: // TimberReliquary
            emit(sfx::foley("step_wood_1"),at,gain,SoundPriority::Foreground);
            emit(sfx::foley("land"),at,shattered?.92f:.62f,SoundPriority::Normal);
            break;
        case 3: // BoneOssuary
            emit(sfx::environment("arch_04_glaze_kiln_crack"),at,gain,SoundPriority::Foreground);
            if(shattered)emit(sfx::foley("step_stone_1"),at,.85f,SoundPriority::Normal);
            break;
        case 0: // StonePlinth
        default:
            emit(sfx::environment("arch_04_glaze_kiln_crack"),at,gain,SoundPriority::Foreground);
            emit(sfx::foley("land"),at,shattered?.94f:.68f,SoundPriority::Normal);
            break;
        }
    }
    void spawnCoverDebris(const ArenaCoverPiece& c,Vec3 hitPos,Vec3 impulseDir,int count){
        const Vec3 baseCol=coverBaseColor(c.materialKind);
        const Vec3 accCol=coverAccentColor(c.materialKind);
        const Vec3 dir=iron::unit(Vec3{impulseDir.x,.35f,impulseDir.z},{0.f,.5f,1.f});
        const float floorY=dungeon?dungeon->layout.room().height(c.position.x,c.position.z):c.position.y;
        for(int k=0;k<count;++k){
            const uint32_t h=chamberNoise(dungeon?dungeon->seed:77u,c.slotIndex*97+k*31+int(coverDebris.size()*13));
            const float ang=float(h&255u)*(2.f*iron::pi/256.f);
            const float spd=1.4f+float((h>>8)&63u)*(2.4f/63.f);
            const Vec3 spread{std::cos(ang),0.55f+float((h>>14)&31u)*(0.85f/31.f),std::sin(ang)};
            const Vec3 vel=iron::unit(dir*.65f+spread*.85f,{0.f,1.f,0.f})*spd;
            const float sz=.055f+float((h>>19)&15u)*(.065f/15.f);
            CoverDebrisChunk ch{};
            ch.pos=hitPos+Vec3{std::cos(ang)*.14f,float(k%3)*.12f,std::sin(ang)*.14f};
            ch.vel=vel;
            ch.spinAxis=iron::unit(Vec3{std::sin(ang),.4f,std::cos(ang)},{1.f,0.f,0.f});
            ch.halfSize={sz,sz*.72f,sz*.88f};
            ch.color=(k%3==0)?accCol:baseCol*(.85f+.25f*float(k%2));
            ch.floorY=floorY;
            coverDebris.push_back(ch);
            if(coverDebris.size()>56)coverDebris.erase(coverDebris.begin());
        }
    }
    void rebuildArenaCover(bool forceFresh=false){
        arenaCovers.clear();
        arenaCoversRoom=dungeon?dungeon->layout.index():-1;
        arenaCoversStage=-1;
        if(!dungeon)return;
        const auto& room=dungeon->layout.room();
        if(!room.bossArena || room.bossCoverSlots.empty())return;
        arenaCoversStage=room.bossArenaStage;
        if(forceFresh)savedCoverHp.erase(room.index);
        const auto savedIt=savedCoverHp.find(room.index);
        const bool useSaved=(!forceFresh && savedIt!=savedCoverHp.end() &&
                             savedIt->second.size()==room.bossCoverSlots.size());
        for(size_t i=0;i<room.bossCoverSlots.size();++i){
            const auto& slot=room.bossCoverSlots[i];
            ArenaCoverPiece c{};
            c.roomIndex=room.index;
            c.slotIndex=slot.index;
            c.position=slot.position;
            c.position.y=room.height(slot.position.x,slot.position.z);
            c.yaw=slot.yaw;
            c.halfWidth=std::clamp(slot.halfWidth,.32f,1.15f);
            c.halfDepth=std::clamp(slot.halfDepth,.18f,.65f);
            c.height=std::clamp(slot.height,1.05f,1.65f);
            c.materialKind=slot.materialKind;
            c.maxHp=(slot.materialKind==1)?105.f:(slot.materialKind==0)?95.f:80.f;
            c.hp=useSaved?std::clamp(savedIt->second[i],0.f,c.maxHp):c.maxHp;
            c.state=coverStateForHp(c.hp,c.maxHp);
            if(c.state==ControlsScene::CoverState::Shattered)c.shatterAge=1.f;
            arenaCovers.push_back(c);
        }
    }
    bool damageArenaCover(size_t idx,float dmg,Vec3 hitPos,Vec3 impulseDir,int weaponHand=-1,uint64_t weaponId=0){
        if(!dungeon || idx>=arenaCovers.size() || dmg<=0.f)return false;
        auto& c=arenaCovers[idx];
        if(c.state==ControlsScene::CoverState::Shattered)return false;
        const auto prevState=c.state;
        c.hp=std::max(0.f,c.hp-dmg);
        c.state=coverStateForHp(c.hp,c.maxHp);
        c.damageFlash=.22f;
        const bool justShattered=(c.state==ControlsScene::CoverState::Shattered &&
                                  prevState!=ControlsScene::CoverState::Shattered);
        if(justShattered){
            c.shatterAge=0.f;
            ++totalCoverShattered;
        }
        auto& saved=savedCoverHp[c.roomIndex];
        if(saved.size()<arenaCovers.size())saved.assign(arenaCovers.size(),90.f);
        saved[idx]=c.hp;

        const uint64_t bluntId=weaponId?weaponId:((weaponHand>=0 && weaponHand<2)?inv.at(Place::Hand,weaponHand):0);
        if(bluntId)inv.abrade(bluntId,1);
        flash(false,"intercept_spark",hitPos,iron::unit(impulseDir,{0.f,1.f,0.f}));
        spawnCoverDebris(c,hitPos,impulseDir,justShattered?12:5);
        emitCoverMaterialFoley(c.materialKind,hitPos,justShattered);
        return true;
    }
    std::optional<CoverHit> hitArenaCover(Vec3 segA,Vec3 segB,float pad=0.f)const{
        if(!dungeon || arenaCovers.empty())return std::nullopt;
        const int curRoom=dungeon->layout.index();
        std::optional<CoverHit> best;
        for(size_t i=0;i<arenaCovers.size();++i){
            const auto& c=arenaCovers[i];
            if(c.roomIndex!=curRoom || c.state==ControlsScene::CoverState::Shattered)continue;
            const auto invQ=hands::inverse(iron::angles(c.yaw));
            auto toLocal=[&](Vec3 p)->Vec3{
                return iron::rotate(invQ,p-c.position);
            };
            const Vec3 a=toLocal(segA),b=toLocal(segB);
            const Vec3 d=b-a;
            const float effH=(c.state==ControlsScene::CoverState::Intact)?c.height:(c.height*.80f);
            const Vec3 lo{-c.halfWidth-pad,-pad,-c.halfDepth-pad};
            const Vec3 hi{c.halfWidth+pad,effH+pad,c.halfDepth+pad};
            float tMin=0.f,tMax=1.f;
            auto slab=[&](float a0,float d0,float mn,float mx)->bool{
                if(std::abs(d0)<1e-6f)return a0>=mn && a0<=mx;
                float t0=(mn-a0)/d0,t1=(mx-a0)/d0;
                if(t0>t1)std::swap(t0,t1);
                tMin=std::max(tMin,t0);
                tMax=std::min(tMax,t1);
                return tMin<=tMax;
            };
            if(!slab(a.x,d.x,lo.x,hi.x) || !slab(a.y,d.y,lo.y,hi.y) || !slab(a.z,d.z,lo.z,hi.z))
                continue;
            const float hitT=std::clamp(tMin,0.f,1.f);
            if(!best || hitT<best->t){
                best=CoverHit{i,hitT,segA+(segB-segA)*hitT};
            }
        }
        return best;
    }
    bool crushCoverNear(Vec3 center,float radiusM,float dmg,Vec3 impulseDir){
        if(!dungeon || arenaCovers.empty())return false;
        const int curRoom=dungeon->layout.index();
        bool hitAny=false;
        for(size_t i=0;i<arenaCovers.size();++i){
            const auto& c=arenaCovers[i];
            if(c.roomIndex!=curRoom || c.state==ControlsScene::CoverState::Shattered)continue;
            const float coverRad=std::hypot(c.halfWidth,c.halfDepth);
            const float dist=std::hypot(c.position.x-center.x,c.position.z-center.z);
            if(dist<=radiusM+coverRad){
                const Vec3 hitPt{c.position.x,c.position.y+c.height*.55f,c.position.z};
                if(damageArenaCover(i,dmg,hitPt,impulseDir))hitAny=true;
            }
        }
        return hitAny;
    }
    void stepCoverDebris(float dt){
        if(dt<=0.f)return;
        for(auto& c:arenaCovers){
            if(c.damageFlash>0.f)c.damageFlash=std::max(0.f,c.damageFlash-dt);
            if(c.state==ControlsScene::CoverState::Shattered)c.shatterAge+=dt;
        }
        for(auto it=coverDebris.begin();it!=coverDebris.end();){
            it->age+=dt;
            if(!it->settled){
                it->vel.y-=9.81f*dt;
                it->pos=it->pos+it->vel*dt;
                it->angle+=6.5f*dt;
                const float minY=it->floorY+it->halfSize.y;
                if(it->pos.y<=minY){
                    it->pos.y=minY;
                    it->vel.x*=.45f;it->vel.z*=.45f;
                    it->vel.y=-it->vel.y*.26f;
                    if(std::abs(it->vel.y)<.22f && std::hypot(it->vel.x,it->vel.z)<.16f){
                        it->settled=true;it->vel={};
                    }
                }
            }
            if(it->age>14.f)it=coverDebris.erase(it);
            else ++it;
        }
    }
    void drawArenaCover(){
        if(!dungeon)return;
        const int curRoom=dungeon->layout.index();
        auto& flat=meshes[flatBatch];
        for(const auto& c:arenaCovers){
            if(c.roomIndex!=curRoom)continue;
            const Pose pose{c.position,iron::angles(c.yaw)};
            const float flashBoost=c.damageFlash>0.f?(.35f*(c.damageFlash/.22f)):0.f;
            const Vec3 col=coverBaseColor(c.materialKind)+Vec3{flashBoost,flashBoost*.7f,flashBoost*.4f};
            const Vec3 acc=coverAccentColor(c.materialKind);
            const Vec3 crack{.09f,.085f,.08f};
            if(c.state==ControlsScene::CoverState::Intact){
                // Solid full-height tactical barricade with coping cap and vertical structural ribs
                const float h=c.height;
                box(flat,pose,{0.f,h*.48f,0.f},{c.halfWidth,h*.48f,c.halfDepth},col);
                box(flat,pose,{0.f,h*.97f,0.f},{c.halfWidth*1.06f,.045f,c.halfDepth*1.12f},acc);
                box(flat,pose,{0.f,.06f,0.f},{c.halfWidth*1.05f,.06f,c.halfDepth*1.10f},acc*.85f);
                for(float sx:{-1.f,0.f,1.f}){
                    box(flat,pose,{sx*c.halfWidth*.72f,h*.50f,c.halfDepth*1.02f},{.045f,h*.42f,.028f},acc);
                    box(flat,pose,{sx*c.halfWidth*.72f,h*.50f,-c.halfDepth*1.02f},{.045f,h*.42f,.028f},acc);
                }
            }else if(c.state==ControlsScene::CoverState::Damaged){
                // Cracked/chipped barricade (~78% height, missing top corner, dark fracture seams + base rubble)
                const float h=c.height*.78f;
                box(flat,pose,{-c.halfWidth*.14f,h*.48f,0.f},{c.halfWidth*.84f,h*.48f,c.halfDepth*.96f},col*.88f);
                box(flat,pose,{c.halfWidth*.48f,h*.32f,0.f},{c.halfWidth*.44f,h*.32f,c.halfDepth*.90f},col*.82f);
                // Jagged diagonal crack seams across front/back faces
                box(flat,Pose{c.position,iron::compose(iron::angles(c.yaw),hands::axisAngle({0,0,1},.38f))},
                    {.08f,h*.56f,c.halfDepth*.98f},{.028f,h*.34f,.032f},crack);
                box(flat,Pose{c.position,iron::compose(iron::angles(c.yaw),hands::axisAngle({0,0,1},-.42f))},
                    {-.14f,h*.42f,-c.halfDepth*.98f},{.028f,h*.30f,.032f},crack);
                // Chipped rubble wedges at foot
                box(flat,pose,{c.halfWidth*.62f,.09f,c.halfDepth*1.18f},{.14f,.09f,.11f},col*.78f);
                box(flat,pose,{-c.halfWidth*.54f,.07f,-c.halfDepth*1.15f},{.12f,.07f,.10f},acc*.80f);
            }else{
                // Shattered low rubble mound (<= 0.24 m tall — open sightline & passable!)
                box(flat,pose,{0.f,.085f,0.f},{c.halfWidth*.92f,.085f,c.halfDepth*1.18f},col*.68f);
                box(flat,Pose{c.position,iron::angles(c.yaw+.32f)},
                    {-.22f,.14f,.06f},{.18f,.08f,.13f},col*.75f);
                box(flat,Pose{c.position,iron::angles(c.yaw-.48f)},
                    {.25f,.11f,-.08f},{.16f,.07f,.12f},acc*.78f);
                box(flat,Pose{c.position,iron::angles(c.yaw+.85f)},
                    {.04f,.065f,.24f},{.14f,.065f,.10f},col*.62f);
            }
        }
        for(const auto& ch:coverDebris){
            box(flat,{ch.pos,hands::axisAngle(ch.spinAxis,ch.angle)},{},ch.halfSize,ch.color);
        }
    }

    // -------------------------------------------------------------------------
    // Multistage Floor Boss Combat State
    // -------------------------------------------------------------------------
    struct FloorBossState {
        bool active=false;
        int roomIndex=-1;
        int floor=-1;
        std::string bossId;
        Vec3 foot{};
        float yaw=0.f;
        float height=3.0f;
        float radius=.86f;
        float scale=1.f;
        float gait=0.f;
        float orbitSign=1.f;
        bool defeated=false;
        bool rewardDropped=false;
        float deathTime=0.f;

        surgical::BossMoveKind currentMove=surgical::BossMoveKind::PrimarySweep;
        surgical::BossPatternMove currentPattern{};
        uint32_t attackSerial=0;
        float attackTimer=-1.f;
        float attackDuration=1.22f;
        float attackWindup=.66f;
        float attackRest=.85f;
        bool attackImpactDone=false;
        bool attackParried=false;
        bool attackDodged=false;
        bool attackCoverBlocked=false;
        bool attackInterrupted=false;
        int comboBeatsRemaining=0;
        Vec3 attackAim{};
        Vec3 chargeDir{};
        Vec3 strikeStartHead{};
        float strikeStartEyeY=1.66f;
        bool strikeStartSeeded=false;

        // Per-boss short cinematic intro (~3.0 s)
        bool introActive=false;
        bool introCompleted=false;
        bool introPreviewPinned=false;
        float introTimer=0.f;
        float introDuration=3.0f;
        bool introBurstFired=false;

        // Souls / Monster-Hunter Stage Transition Sequence (~2.4 s)
        bool stageTransitionActive=false;
        bool stageTransitionPreviewPinned=false;
        float stageTransitionTimer=0.f;
        float stageTransitionDuration=2.40f;
        int stageTransitionTarget=0;
        bool stageTransitionBurstFired=false;

        // Armored chip feedback & sparks
        bool lastHitWasChip=false;
        float chipSparkTimer=0.f;
        Vec3 chipSparkPos{};
        Vec3 chipSparkNormal{0.f,0.f,1.f};

        uint32_t lastSurfaceMask=BossSurfaceAll;
        size_t lastRenderedTriangles=0;
        float lastFrame=0.f;
        bool lastCoreInDirectFov=false;

        struct BossBolt {
            Vec3 pos{},prev{},vel{};
            float radius=.14f;
            float age=0.f;
            float maxAge=3.6f;
            int damage=20;
            bool catchable=true;
            HostileProjectileStyle style=HostileProjectileStyle::Bile;
        };
        std::vector<BossBolt> bolts;

        void reset(){
            *this=FloorBossState{};
        }
    };
    FloorBossState floorBoss;
    std::set<int> defeatedBossFloors;

    static float smoothstep01(float edge0,float edge1,float x)noexcept{
        const float t=std::clamp((x-edge0)/std::max(1e-5f,edge1-edge0),0.f,1.f);
        return t*t*(3.f-2.f*t);
    }

    const PsxBossModel* activeBossModel()const{
        if(!floorBoss.active || !psx || floorBoss.bossId.empty() || !psx->hasBoss(floorBoss.bossId))
            return nullptr;
        return &psx->bossById(floorBoss.bossId);
    }
    float bossIntroElevationOffset()const{
        if(!floorBoss.introActive)return 0.f;
        const auto& prof=surgical::bossIntroProfileForFloor(floorBoss.floor);
        const float u=std::clamp(floorBoss.introTimer/std::max(.1f,floorBoss.introDuration),0.f,1.f);
        switch(std::clamp(floorBoss.floor,0,7)){
            case 0: { // Plague Chirurgeon: censer-drop slam leap then hard impact
                if(u<.46f){
                    const float p=u/.46f;
                    return prof.drop_start_elevation_m*std::sin(p*iron::pi);
                }
                return 0.f;
            }
            case 1: // Vivisection Colossus: hunched chain unfold rising erect
                return -prof.crouch_unfold_drop_m*(1.f-smoothstep01(.18f,.68f,u));
            case 2: // Boiler Juggernaut: pressurized stance brace -> steam surge rise
                return -prof.crouch_unfold_drop_m*(1.f-smoothstep01(.22f,.58f,u));
            case 3: // Frost-Glass Matriarch: poised crystalline petal glide step
                return prof.drop_start_elevation_m*(1.f-smoothstep01(.10f,.62f,u));
            case 4: // Drowned Choir Behemoth: rises from sunken nave mist
                return -prof.crouch_unfold_drop_m*(1.f-smoothstep01(.10f,.64f,u));
            case 5: // Clockwork Archon: astrolabe levitation lock-down
                return prof.drop_start_elevation_m*(1.f-smoothstep01(.20f,.72f,u));
            case 6: // Coffin-Palanquin Colossus: heaves upward out of bone dust
                return -prof.crouch_unfold_drop_m*(1.f-smoothstep01(.14f,.70f,u));
            case 7: // Winged Ossuary Sovereign: dramatic aerial descent from vault!
                return prof.drop_start_elevation_m*(1.f-smoothstep01(.04f,.58f,u));
            default:
                return 0.f;
        }
    }
    Pose bossDrawPose(float* outDropM=nullptr)const{
        const auto* st=surgicalEncounter.slotState(0);
        const float drop=(!floorBoss.defeated && st && st->is_boss)?st->bossPostureDropM():0.f;
        if(outDropM)*outDropM=drop;
        Vec3 p=floorBoss.foot;
        p.y=floorBoss.foot.y-drop+bossIntroElevationOffset();
        float yaw=floorBoss.yaw;
        float pitchTilt=0.f;
        if(floorBoss.introActive){
            const float u=std::clamp(floorBoss.introTimer/std::max(.1f,floorBoss.introDuration),0.f,1.f);
            if(floorBoss.floor==1 || floorBoss.floor==6){
                // Deep hunched crouch/unfold pitch straightening into towering roar
                pitchTilt=.24f*(1.f-smoothstep01(.20f,.68f,u));
            }else if(floorBoss.floor==3){
                // Graceful crystalline turn-in step
                yaw+=.42f*(1.f-smoothstep01(.05f,.55f,u));
            }else if(floorBoss.floor==5){
                // Astrolabe clockwork snap rotation
                yaw-=.36f*(1.f-smoothstep01(.15f,.62f,u));
            }else if(floorBoss.floor==7){
                // Winged Sovereign forward diving swoop flattening on touchdown
                pitchTilt=.18f*(1.f-smoothstep01(.35f,.62f,u));
            }
        }
        Pose pose=psxPose(p,yaw);
        if(std::abs(pitchTilt)>1e-4f){
            pose.q=iron::compose(pose.q,hands::axisAngle(Vec3{1.f,0.f,0.f},pitchTilt));
        }
        if(!floorBoss.defeated && st && st->is_boss && st->legs_crippled){
            // Grounded, desperate low-lunge forward tilt once legs_lower is severed!
            pose.q=iron::compose(pose.q,hands::axisAngle(Vec3{1.f,0.f,0.f},.10f));
        }
        return pose;
    }
    bool bossCinematicActive(float* outBlend=nullptr)const{
        if(!surgicalEnabled || !dungeon || !floorBoss.active || floorBoss.defeated)return false;
        if(floorBoss.introActive){
            const float u=std::clamp(floorBoss.introTimer/std::max(.1f,floorBoss.introDuration),0.f,1.f);
            const float w=floorBoss.introPreviewPinned
                ?1.f
                :((u<=.80f)?1.f:(1.f-smoothstep01(.80f,1.f,u)));
            if(outBlend)*outBlend=w;
            return w>1e-4f;
        }
        if(floorBoss.stageTransitionActive){
            const float u=std::clamp(floorBoss.stageTransitionTimer/std::max(.1f,floorBoss.stageTransitionDuration),0.f,1.f);
            const float w=floorBoss.stageTransitionPreviewPinned
                ?1.f
                :((u<.12f)?smoothstep01(0.f,.12f,u):((u>.82f)?(1.f-smoothstep01(.82f,1.f,u)):1.f));
            if(outBlend)*outBlend=w;
            return w>1e-4f;
        }
        return false;
    }
    std::optional<Pose> computeBossCinematicCamera()const{
        if(!dungeon || !floorBoss.active || floorBoss.defeated)return std::nullopt;
        if(!floorBoss.introActive && !floorBoss.stageTransitionActive)return std::nullopt;
        const auto& room=dungeon->layout.room();
        const Vec3 bossFoot=floorBoss.foot;
        const Vec3 rawToEntry{room.entry.center.x-bossFoot.x,0.f,room.entry.center.z-bossFoot.z};
        const Vec3 baseDir=iron::unit(rawToEntry,{0.f,0.f,1.f});
        const float elev=bossIntroElevationOffset();

        float dist=4.2f;
        float arcYaw=0.f;
        float eyeY=1.22f;
        Vec3 lookTarget=bossFoot+Vec3{0.f,floorBoss.height*.62f+elev*.75f,0.f};

        if(floorBoss.introActive){
            const auto& prof=surgical::bossIntroProfileForFloor(floorBoss.floor);
            const float u=std::clamp(floorBoss.introTimer/std::max(.1f,floorBoss.introDuration),0.f,1.f);
            const float sweep=smoothstep01(0.f,.76f,u);
            // Adapt intro sweep start/end cleanly to actual arena nave depth so the camera
            // never stalls clamped against the entry wall on towering bosses (e.g. Floor 7).
            const float entrySpan=std::hypot(rawToEntry.x,rawToEntry.z);
            const float startD=std::min(prof.cam_start_dist_m,std::max(3.9f,entrySpan-.35f));
            const float endD=std::max(2.35f,std::min(prof.cam_end_dist_m,startD-1.35f));
            dist=startD+(endD-startD)*sweep;
            arcYaw=prof.cam_arc_yaw_rad*std::sin(sweep*iron::pi*.88f);
            eyeY=prof.cam_start_eye_y+(prof.cam_end_eye_y-prof.cam_start_eye_y)*sweep;
            lookTarget=bossFoot+Vec3{0.f,floorBoss.height*prof.cam_look_height_frac+elev*.65f,0.f};
        }else{
            const float u=std::clamp(floorBoss.stageTransitionTimer/std::max(.1f,floorBoss.stageTransitionDuration),0.f,1.f);
            const float sweep=smoothstep01(.05f,.85f,u);
            // Wide dramatic 3/4 framing showing BOTH boss roar AND shifting monoliths/cover!
            dist=5.35f-.55f*std::sin(sweep*iron::pi);
            arcYaw=(floorBoss.stageTransitionTarget%2==1?.36f:-.36f)+.22f*(sweep-.5f);
            eyeY=1.42f-.14f*std::sin(sweep*iron::pi);
            lookTarget=bossFoot+Vec3{0.f,floorBoss.height*.52f,0.f};
        }

        auto candidatePos=[&](float d,float yawOff,float extraY=0.f){
            const float cs=std::cos(yawOff),sn=std::sin(yawOff);
            const Vec3 dir{baseDir.x*cs-baseDir.z*sn,0.f,baseDir.x*sn+baseDir.z*cs};
            Vec3 raw=bossFoot+dir*d;
            raw=dungeon->safeArenaSpotNear(raw,.46f);
            raw.y=std::min(room.height(raw.x,raw.z)+eyeY+extraY,roomCeilingYAt(room,raw.x,raw.z)-.45f);
            return raw;
        };

        auto coverClear=[&](const Vec3& camPos){
            const Vec3 seg{bossFoot.x-camPos.x,0.f,bossFoot.z-camPos.z};
            const float segLen2=seg.x*seg.x+seg.z*seg.z;
            for(const auto& c:arenaCovers){
                if(c.state==CoverState::Shattered)continue;
                const float dx=c.position.x-camPos.x;
                const float dz=c.position.z-camPos.z;
                const float dCam=std::hypot(dx,dz);
                if(dCam<1.28f)return false;
                if(segLen2>1e-4f){
                    const float t=(dx*seg.x+dz*seg.z)/segLen2;
                    if(t>0.04f && t<0.82f){
                        const float px=camPos.x+seg.x*t-c.position.x;
                        const float pz=camPos.z+seg.z*t-c.position.z;
                        if(std::hypot(px,pz)<.86f && camPos.y<c.position.y+1.80f)return false;
                    }
                }
            }
            return true;
        };

        Vec3 bestCam=candidatePos(dist,arcYaw);
        if(!room.lineOfSight(bestCam,lookTarget) || !coverClear(bestCam)){
            bool found=false;
            for(float extraY:{0.f,.45f,.85f}){
                for(float scaleD:{1.f,.86f,.72f,1.12f}){
                    for(float off:{0.f,.28f,-.28f,.56f,-.56f,.88f,-.88f}){
                        const Vec3 probe=candidatePos(dist*scaleD,arcYaw+off,extraY);
                        if(room.lineOfSight(probe,lookTarget) && coverClear(probe)){
                            bestCam=probe;
                            found=true;
                            break;
                        }
                    }
                    if(found)break;
                }
                if(found)break;
            }
            if(!found && !room.lineOfSight(bestCam,lookTarget)){
                for(float scaleD:{1.f,.84f,.68f}){
                    for(float off:{0.f,.32f,-.32f,.64f,-.64f,.96f,-.96f}){
                        const Vec3 probe=candidatePos(dist*scaleD,arcYaw+off,.35f);
                        if(room.lineOfSight(probe,lookTarget)){
                            bestCam=probe;
                            break;
                        }
                    }
                }
            }
        }
        return surgical::levelHorizonLookPose(bestCam,lookTarget);
    }
    std::optional<Vec3> bossTagWorld(std::string_view tagName)const{
        if(!floorBoss.active)return std::nullopt;
        const auto* bm=activeBossModel();
        if(bm){
            if(const auto local=bm->tag(tagName,floorBoss.lastFrame)){
                return hands::apply(bossDrawPose(),(*local)*floorBoss.scale);
            }
        }
        const auto* st=surgicalEncounter.slotState(0);
        if(!st || !st->is_boss)return floorBoss.foot+Vec3{0.f,floorBoss.height*.5f,0.f};
        if(tagName=="tag_weapon")  return st->zoneWorldPos(surgical::HitZone::WeaponArm);
        if(tagName=="tag_offhand") return st->zoneWorldPos(surgical::HitZone::OffhandArm);
        if(tagName=="tag_head")    return st->zoneWorldPos(surgical::HitZone::HeadBell);
        if(tagName=="tag_legs")    return st->zoneWorldPos(surgical::HitZone::LegsStilts);
        if(tagName=="tag_core" || tagName=="tag_weakpoint") return st->zoneWorldPos(surgical::HitZone::CoreSeal);
        return floorBoss.foot+Vec3{0.f,floorBoss.height*.52f,0.f};
    }
    void syncBossZonesToTags(){
        if(!floorBoss.active || floorBoss.defeated)return;
        auto* st=surgicalEncounter.slotStateMut(0);
        const auto* bm=activeBossModel();
        if(!st || !st->is_boss || !bm)return;
        st->boss_torso_min_y_m=bm->torsoBaseMinY*floorBoss.scale;
        const float s=st->heightScale();
        if(s<=1e-3f)return;
        auto alignZone=[&](surgical::HitZone z,std::string_view tagName){
            if(const auto t=bm->tag(tagName,floorBoss.lastFrame)){
                // psxPose rotates by yaw + pi, flipping X and Z relative to AnatomyState facing_yaw.
                const Vec3 scaled=(*t)*floorBoss.scale;
                st->zone(z).local_offset={-scaled.x/s,scaled.y/s,-scaled.z/s};
            }
        };
        alignZone(surgical::HitZone::HeadBell,"tag_head");
        alignZone(surgical::HitZone::WeaponArm,"tag_weapon");
        alignZone(surgical::HitZone::OffhandArm,"tag_offhand");
        alignZone(surgical::HitZone::CoreSeal,"tag_core");
        alignZone(surgical::HitZone::LegsStilts,"tag_legs");
    }
    void beginBossStageTransition(int newArenaStage,bool fromPreview=false){
        if(!dungeon || !floorBoss.active || floorBoss.defeated)return;
        const int clampedStage=std::clamp(newArenaStage,0,2);
        auto* st=surgicalEncounter.slotStateMut(0);
        floorBoss.introActive=false;
        floorBoss.introCompleted=true;
        floorBoss.introPreviewPinned=false;
        floorBoss.stageTransitionActive=true;
        floorBoss.stageTransitionPreviewPinned=fromPreview;
        floorBoss.stageTransitionTimer=0.f;
        floorBoss.stageTransitionDuration=2.40f;
        floorBoss.stageTransitionTarget=clampedStage;
        floorBoss.stageTransitionBurstFired=false;
        floorBoss.attackTimer=-1.f;
        floorBoss.attackImpactDone=false;
        floorBoss.comboBeatsRemaining=0;
        floorBoss.bolts.clear();
        floorBoss.attackRest=.78f;
        if(st && st->is_boss){
            st->phase_enrage_timer_s=std::max(st->phase_enrage_timer_s,floorBoss.stageTransitionDuration);
            st->closeBossWeakpointWindow();
        }
        // Trigger Souls / Monster-Hunter live arena rearrangement (shifting pillars,
        // refreshed destructible cover slots, evolving lighting & safe player footing)!
        if(dungeon->setBossArenaStage(floorBoss.floor,clampedStage,0.f)){
            ++meshSerial;
        }
        rebuildArenaCover(true);
        // Ensure boss stays safely grounded outside newly raised stage monoliths
        floorBoss.foot=dungeon->safeArenaSpotNear(floorBoss.foot,std::max(.65f,floorBoss.radius*.72f));
        floorBoss.foot.y=dungeon->layout.room().height(floorBoss.foot.x,floorBoss.foot.z);
        if(st && st->is_boss){
            surgicalEncounter.syncBossPose(0,floorBoss.foot,floorBoss.yaw,floorBoss.floor,floorBoss.height);
            syncBossZonesToTags();
        }
        const Vec3 corePos=bossTagWorld("tag_core").value_or(floorBoss.foot+Vec3{0.f,floorBoss.height*.55f,0.f});
        flash(false,"stagger_break",corePos,iron::unit(motion.head.p-corePos,{0.f,0.f,1.f}));
        emit(sfx::enemy("psx_ossuary_sovereign_alert"),corePos,1.f,SoundPriority::Foreground);
        emit(sfx::combat("contact_blunt_stagger"),corePos,.96f,SoundPriority::Foreground);
        foley("gate",floorBoss.foot,.88f,SoundPriority::Foreground);
    }
    void initBossArenaEncounter(){
        if(!dungeon){
            floorBoss.reset();
            arenaCovers.clear();
            arenaCoversRoom=-1;
            arenaCoversStage=-1;
            return;
        }
        const auto& room=dungeon->layout.room();
        if(!room.bossArena){
            if(floorBoss.active){
                if(!floorBoss.defeated){
                    if(const auto* s0=surgicalEncounter.slotState(0); s0 && s0->is_boss)
                        savedAnatomy[floorBoss.roomIndex]=*s0;
                }
                floorBoss.reset();
            }
            arenaCovers.clear();
            arenaCoversRoom=-1;
            arenaCoversStage=-1;
            return;
        }
        if(arenaCoversRoom!=room.index || arenaCoversStage!=room.bossArenaStage)rebuildArenaCover();
        if(floorBoss.active && floorBoss.roomIndex==room.index)return;

        floorBoss.reset();
        floorBoss.active=true;
        floorBoss.roomIndex=room.index;
        floorBoss.floor=std::clamp(room.bossFloor>=0?room.bossFloor:room.level,0,7);
        floorBoss.bossId=(psx && psx->hasBosses())
            ?psx->bossIdForFloor(floorBoss.floor)
            :("boss_floor_0"+std::to_string(floorBoss.floor+1));
        const auto* bm=activeBossModel();
        floorBoss.height=bm?std::clamp(bm->targetHeightM,2.65f,3.45f):3.00f;
        floorBoss.scale=(bm && bm->half.y>.001f)?(floorBoss.height/(2.f*bm->half.y)):1.f;
        floorBoss.radius=bm?std::clamp(std::max(bm->half.x,bm->half.z)*floorBoss.scale*.78f,.68f,1.25f):.86f;
        floorBoss.foot=dungeon->safeArenaSpotNear(room.bossSpawnPoint,std::max(.65f,floorBoss.radius*.72f));
        floorBoss.foot.y=room.height(floorBoss.foot.x,floorBoss.foot.z);
        const Vec3 lookPt=room.entry.center;
        floorBoss.yaw=std::atan2(lookPt.x-floorBoss.foot.x,lookPt.z-floorBoss.foot.z);

        const bool alreadyDead=defeatedBossFloors.contains(floorBoss.floor) ||
                               !dungeon->bossGateSealed(floorBoss.floor);
        if(alreadyDead){
            floorBoss.defeated=true;
            floorBoss.rewardDropped=true;
            floorBoss.deathTime=1.5f;
            floorBoss.introCompleted=true;
            surgicalEncounter.clearSlot(0);
            if(target)target->restoreHealth(0);
            return;
        }
        // Spawn live multistage boss into Slot 0!
        extraEnemies.clear();
        vistaEnemies.clear();
        cancelSwarmState(true);
        target=std::make_unique<Encounter>(player,"warden");
        bool restoredMidFight=false;
        if(auto it=savedAnatomy.find(room.index); it!=savedAnatomy.end() && it->second.is_boss && it->second.alive()){
            surgicalEncounter.restoreSlot(0,it->second,floorBoss.foot,floorBoss.yaw);
            restoredMidFight=it->second.boss_intro_played;
        }else{
            surgicalEncounter.resetBossSlot(0,floorBoss.foot,floorBoss.yaw,floorBoss.floor,floorBoss.height);
        }
        if(auto* st=surgicalEncounter.slotStateMut(0)){
            st->markEngaged(30.f);
            floorBoss.lastSurfaceMask=st->bossSurfaceMask();
            // Sync arena stage with boss stage & ensure cover matches cleanly
            const int desiredStage=st->bossStageIndex();
            if(room.bossArenaStage!=desiredStage){
                if(dungeon->setBossArenaStage(floorBoss.floor,desiredStage,1.f))++meshSerial;
                rebuildArenaCover(true);
            }
            floorBoss.currentPattern=st->chooseBossPatternMove(0u,3.f);
            floorBoss.currentMove=floorBoss.currentPattern.base_move;
            if(!restoredMidFight && surgicalEnabled){
                const auto& introProf=surgical::bossIntroProfileForFloor(floorBoss.floor);
                floorBoss.introActive=true;
                floorBoss.introCompleted=false;
                floorBoss.introTimer=0.f;
                floorBoss.introDuration=introProf.duration_s;
                floorBoss.introBurstFired=false;
                st->boss_intro_played=true;
                emit(sfx::enemy("psx_ossuary_sovereign_alert"),
                     floorBoss.foot+Vec3{0.f,floorBoss.height*.72f,0.f},.88f,SoundPriority::Foreground);
            }else{
                floorBoss.introCompleted=true;
            }
        }
        syncBossZonesToTags();
        floorBoss.attackRest=.90f;
    }
    void onBossLimbSevered(const surgical::SurgicalHitResult& res){
        if(!floorBoss.active)return;
        auto* st=surgicalEncounter.slotStateMut(0);
        if(!st || !st->is_boss)return;
        floorBoss.lastSurfaceMask=st->bossSurfaceMask();
        auto burstAtTag=[&](std::string_view tagName,int severity){
            const Vec3 pos=bossTagWorld(tagName).value_or(st->zoneWorldPos(res.zone));
            const Vec3 dir=iron::unit(pos-motion.head.p,{0.f,0.f,-1.f});
            flash(false,severity>=4?"stagger_break":"weakpoint_hit",pos,dir);
            if(dungeon)rupture(pos,dir,floorBoss.foot.y,severity);
        };
        if(res.disarmedPrimary)  burstAtTag("tag_weapon",4);
        if(res.disarmedOffhand)  burstAtTag("tag_offhand",4);
        if(res.shatteredBell)    burstAtTag("tag_head",4);
        if(res.crippledLegs)     burstAtTag("tag_legs",4);
        if(res.triggeredRupture) burstAtTag("tag_core",4);
        if(res.bossStageShifted){
            beginBossStageTransition(st->bossStageIndex(),false);
        }
    }
    void onFloorBossDefeated(){
        if(!floorBoss.active || floorBoss.defeated)return;
        floorBoss.defeated=true;
        floorBoss.deathTime=0.f;
        floorBoss.attackTimer=-1.f;
        floorBoss.comboBeatsRemaining=0;
        floorBoss.bolts.clear();
        if(target)target->restoreHealth(0);
        defeatedBossFloors.insert(floorBoss.floor);
        if(const auto* st=surgicalEncounter.slotState(0); st && st->is_boss){
            floorBoss.lastSurfaceMask=st->bossSurfaceMask();
            savedAnatomy[floorBoss.roomIndex]=*st;
        }
        const Vec3 deathPos=bossTagWorld("tag_core").value_or(floorBoss.foot+Vec3{0.f,1.2f,0.f});
        flash(false,"stagger_break",deathPos,{0.f,1.f,0.f});
        if(dungeon)rupture(deathPos,{0.f,1.f,0.f},floorBoss.foot.y,4);
        emit(sfx::enemy("psx_arch_biped_brute_death"),deathPos,1.f,SoundPriority::Foreground);
        emit(sfx::enemy("enemy_defeat_collapse"),deathPos,.92f,SoundPriority::Normal);

        // Immediately unseal the Boss Arena Return Portal back to the City,
        // unlock Floor F + 1, and rotate Floor F's persistent seed to a fresh seed
        // (clearing Floor F's persistent explored map ONLY on seed reset!).
        const int clearedFloor=std::clamp(floorBoss.floor,0,7);
        if(clearedFloor<7){
            hubLoop.unlockedFloorMask=uint8_t(hubLoop.unlockedFloorMask | (1u<<(clearedFloor+1)));
        }
        hubLoop.floorSeeds[size_t(clearedFloor)]=ControlsScene::generateRandomSeed(
            hubLoop.floorSeeds[size_t(clearedFloor)]?hubLoop.floorSeeds[size_t(clearedFloor)]:(dungeon?dungeon->seed:0u));
        hubLoop.exploredSeed[size_t(clearedFloor)]=hubLoop.floorSeeds[size_t(clearedFloor)];
        hubLoop.exploredRooms[size_t(clearedFloor)].clear();
        if(dungeon){
            const bool unlocked=dungeon->unlockBossGate(floorBoss.floor);
            if(unlocked){
                ++meshSerial;
                const Vec3 gatePos=dungeon->layout.room().exit.center;
                foley("gate",gatePos,1.f,SoundPriority::Foreground);
                foley("descent_complete",gatePos,.85f,SoundPriority::Normal);
            }
            // Drop rich Boss Reward Cache on clean navigable floor!
            if(!floorBoss.rewardDropped){
                floorBoss.rewardDropped=true;
                const auto& chamber=dungeon->layout.room();
                static constexpr std::array<const char*,4> ammoByMod{
                    "heavy_cartridges","cinder_cartridges","bile_cartridges","aether_cartridges"
                };
                const std::array<const char*,4> cache{
                    "mercy_phial",
                    "suture_spool",
                    ammoByMod[size_t(floorBoss.floor%4)],
                    "sharpening_stone"
                };
                for(size_t k=0;k<cache.size();++k){
                    const float ang=float(k)*(iron::pi*.5f)+.35f;
                    const Vec3 raw{floorBoss.foot.x+std::cos(ang)*.42f,floorBoss.foot.y,floorBoss.foot.z+std::sin(ang)*.42f};
                    Vec3 spot=clampLootToNavigablePlayspace(chamber,raw);
                    spot.y=chamber.height(spot.x,spot.z);
                    const auto dropId=inv.spawn(cache[k],spot);
                    dungeon->groundDrop(dropId,spot);
                    dungeon->deckCargo.erase(dropId);
                    inv.move(dropId,{Place::Ground,0,spot});
                    foley(itemCue(cache[k],"drop"),spot,.80f,SoundPriority::Normal);
                }
            }
        }
    }
    void applyBossBlowToPlayer(int rawDamage,Vec3 impactPos,Vec3 dir,HostileProjectileStyle style,bool isProjectile){
        if(!player.champion.alive())return;
        const BodyPart region=BodyPart((++contactSerial)%4);
        const int cappedDef=std::clamp(player.defence(region,"physical"),0,44);
        int absorbed=0;
        int loss=player.champion.takeHit(region,DamageType::Physical,rawDamage,cappedDef,&absorbed);
        const int minFloor=std::max(8,int(std::lround(float(rawDamage)*float(100-cappedDef)/100.f)));
        if(loss<minFloor && player.champion.alive()){
            const int extra=std::min(player.champion.health.current,minFloor-loss);
            player.champion.health.current-=extra;
            loss+=extra;
        }
        if(absorbed>0)inv.abrade(inv.at(Place::Worn,int(region)),absorbed);
        if(loss>0){
            totalDirectDamageTaken+=loss;
            surgicalBulletTime.onPlayerDamaged();
        }
        if(isProjectile)spawnThematicImpact(impactPos,dir,style);
        else flash(false,"weakpoint_hit",impactPos,dir);
    }
    void spawnBossProjectile(Vec3 targetChest,bool disruptedAim){
        const auto* st=surgicalEncounter.slotState(0);
        const std::string originTag=(st && !st->zone(surgical::HitZone::WeaponArm).severed)
            ?"tag_weapon"
            :((st && !st->zone(surgical::HitZone::OffhandArm).severed)?"tag_offhand":"tag_core");
        Vec3 origin=bossTagWorld(originTag).value_or(floorBoss.foot+Vec3{0.f,floorBoss.height*.58f,0.f});
        const Vec3 torsoAnchor=floorBoss.foot+Vec3{0.f,std::min(1.15f,floorBoss.height*.45f),0.f};
        // Never allow an extended boss weapon arm to clip through solid arena cover and spawn a bolt
        // on the player's side of the barricade — pull origin back to torso side of cover!
        if(const auto armClip=hitArenaCover(torsoAnchor,origin,.10f)){
            origin=torsoAnchor+(armClip->point-torsoAnchor)*std::max(0.f,armClip->t-.12f);
        }
        if(dungeon){
            const auto& room=dungeon->layout.room();
            if(!room.walkable(origin)){
                Vec3 c=room.closest(origin);
                origin={c.x,origin.y,c.z};
            }
        }
        Vec3 toAim=targetChest-origin;
        const float dist=std::max(.2f,length(toAim));
        Vec3 dir=toAim*(1.f/dist);
        if(disruptedAim){
            // Severing head_crown disrupts boss ranged aim with noticeable scatter!
            const float scatter=((floorBoss.attackSerial%2u)==0u?1.f:-1.f)*(.18f+float(floorBoss.attackSerial%3u)*.04f);
            const float cs=std::cos(scatter),sn=std::sin(scatter);
            dir=iron::unit(Vec3{dir.x*cs-dir.z*sn,dir.y+.05f,dir.x*sn+dir.z*cs},dir);
        }
        const int stNum=(st && st->is_boss)?int(st->boss_stage):1;
        const float speed=7.6f+float(stNum-1)*.75f;
        const int dmg=int(std::lround((18.f+float(floorBoss.floor)*.8f)*(st?st->attackDamageMultiplier():1.f)));
        const auto style=toHostileStyle(surgical::classifyEnemyProjectile(floorBoss.bossId,"warden","physical"));
        FloorBossState::BossBolt bolt{};
        bolt.pos=origin;
        bolt.prev=origin;
        bolt.vel=dir*speed;
        bolt.radius=.16f;
        bolt.maxAge=std::clamp((dist+4.f)/speed,1.2f,4.0f);
        bolt.damage=std::clamp(dmg,12,28);
        bolt.catchable=true;
        bolt.style=style;
        floorBoss.bolts.push_back(bolt);
        ++totalRangedShotsFired;
        emit(sfx::combat("cue_volley_tell"),origin,.90f,SoundPriority::Foreground);
    }
    int bossBlowParried(Vec3 enemyCenter,Vec3 chestPos)const{
        if(open || paused)return -1;
        // Horizontal bearing toward the boss/projectile so both upright vertical sword guards
        // and horizontal cross-chest blade/rifle guards cleanly parry towering bosses!
        const Vec3 horiz{enemyCenter.x-chestPos.x,0.f,enemyCenter.z-chestPos.z};
        const Vec3 toEnemy=length(horiz)>.08f
            ?iron::unit(horiz,{0,0,-1})
            :iron::unit(enemyCenter-chestPos,{0,0,-1});
        const Vec3 guardSpot=meleeContact();
        for(int h=0;h<2;++h){
            const auto& g=grip[h];
            if(g.spin.winding || !hands[h] || player.weapon(h).empty() || !g.spring.initialized())continue;
            if(const auto seg=rifleGuardSegment(h)){
                const Vec3 dir=iron::unit(seg->second-seg->first,{1,0,0});
                const Vec3 mid=(seg->first+seg->second)*.5f;
                const bool transverse=std::abs(iron::dot(dir,toEnemy))<.62f && mid.y>=chestPos.y-.16f;
                const bool nearChest=touches(guardSpot,seg->first,seg->second,.26f) ||
                    touches(chestPos+toEnemy*.38f,seg->first,seg->second,.26f);
                if(transverse && nearChest)return h;
            }
            if(!supportReady(h))continue;
            if(g.blade){
                const Vec3 bMid=(g.blade->left+g.blade->right)*.5f;
                const Vec3 bTip=g.blade->tip;
                const Vec3 dir=iron::unit(bTip-bMid,{0,1,0});
                const Vec3 segMid=(bMid+bTip)*.5f;
                const bool justSlashed=(g.slotHitCooldown[0]>0.f);
                const bool transverse=!justSlashed && std::abs(iron::dot(dir,toEnemy))<.58f && segMid.y>=chestPos.y-.16f;
                const bool nearChest=touches(guardSpot,bMid,bTip,.28f) || touches(chestPos+toEnemy*.38f,bMid,bTip,.28f);
                if(transverse && nearChest)return h;
            }
        }
        return -1;
    }
    void stepFloorBoss(float dt,Vec3 headWorld,float realDt=-1.f){
        if(!dungeon)return;
        const float wallDt=(realDt>=0.f)?realDt:dt;
        const auto& room=dungeon->layout.room();
        if(!room.bossArena){
            if(floorBoss.active)initBossArenaEncounter();
            return;
        }
        if(!floorBoss.active || floorBoss.roomIndex!=room.index)initBossArenaEncounter();
        if(!floorBoss.active)return;
        if(floorBoss.chipSparkTimer>0.f && wallDt>0.f){
            floorBoss.chipSparkTimer=std::max(0.f,floorBoss.chipSparkTimer-wallDt);
        }
        if(floorBoss.defeated){
            if(dt>0.f)floorBoss.deathTime+=dt;
            return;
        }
        auto* st=surgicalEncounter.slotStateMut(0);
        if(!st || !st->is_boss){
            surgicalEncounter.resetBossSlot(0,floorBoss.foot,floorBoss.yaw,floorBoss.floor,floorBoss.height);
            st=surgicalEncounter.slotStateMut(0);
        }
        if(!st)return;
        if(st->hp<=0.f || st->core_ruptured){
            onFloorBossDefeated();
            return;
        }
        st->markEngaged(30.f);
        // Keep boss weakpoint exposure window aligned to wall-clock seconds (~2.8-3.6 s)
        // even during 0.32x bullet-time bursts so the window reliably opens and expires!
        if(st->weakpoint_exposure_timer_s>0.f && wallDt>dt){
            st->weakpoint_exposure_timer_s=std::max(0.f,st->weakpoint_exposure_timer_s-(wallDt-dt));
        }

        // 0a. Per-Boss Short Intro Animation / Entree (~3.0 s)
        if(floorBoss.introActive){
            if(wallDt>0.f && !floorBoss.introPreviewPinned){
                floorBoss.introTimer+=wallDt;
            }
            const auto& introProf=surgical::bossIntroProfileForFloor(floorBoss.floor);
            const float u=std::clamp(floorBoss.introTimer/std::max(.1f,floorBoss.introDuration),0.f,1.f);
            if(u>=.42f && !floorBoss.introBurstFired){
                floorBoss.introBurstFired=true;
                const Vec3 burstPos=floorBoss.foot+Vec3{0.f,floorBoss.height*.52f,0.f};
                flash(false,"stagger_break",burstPos,iron::unit(headWorld-burstPos,{0.f,0.f,1.f}));
                emit(sfx::combat(std::string(introProf.sfx_burst_cue)),burstPos,.95f,SoundPriority::Foreground);
                if(floorBoss.floor==4 || floorBoss.floor==5){
                    foley("gate",burstPos,.75f,SoundPriority::Normal);
                }
            }
            const Vec3 toPlayer{headWorld.x-floorBoss.foot.x,0.f,headWorld.z-floorBoss.foot.z};
            if(length(toPlayer)>.05f){
                floorBoss.yaw=std::atan2(toPlayer.x,toPlayer.z);
            }
            floorBoss.gait=0.f;
            if(!floorBoss.introPreviewPinned && floorBoss.introTimer>=floorBoss.introDuration){
                floorBoss.introActive=false;
                floorBoss.introCompleted=true;
                floorBoss.attackRest=.82f;
            }
            surgicalEncounter.syncBossPose(0,floorBoss.foot,floorBoss.yaw,floorBoss.floor,floorBoss.height);
            syncBossZonesToTags();
            return;
        }

        // 0b. Souls / Monster-Hunter Stage Transition Sequence (~2.4 s) + Live Arena Rearrangement
        if(floorBoss.stageTransitionActive){
            if(wallDt>0.f && !floorBoss.stageTransitionPreviewPinned){
                floorBoss.stageTransitionTimer+=wallDt;
            }
            const float u=std::clamp(floorBoss.stageTransitionTimer/std::max(.1f,floorBoss.stageTransitionDuration),0.f,1.f);
            if(dungeon->setBossArenaTransition(floorBoss.floor,u)){
                ++meshSerial;
            }
            if(u>=.30f && !floorBoss.stageTransitionBurstFired){
                floorBoss.stageTransitionBurstFired=true;
                const Vec3 burstPos=bossTagWorld("tag_core").value_or(floorBoss.foot+Vec3{0.f,floorBoss.height*.55f,0.f});
                flash(false,"stagger_break",burstPos,iron::unit(headWorld-burstPos,{0.f,0.f,1.f}));
                // Erupt stone rubble debris from shifting arena columns!
                for(size_t ci=0;ci<arenaCovers.size() && ci<3;++ci){
                    spawnCoverDebris(arenaCovers[ci],arenaCovers[ci].position+Vec3{0,.5f,0},
                                     iron::unit(arenaCovers[ci].position-floorBoss.foot,{0,1,0})+Vec3{0,.9f,0},4);
                }
            }
            const Vec3 toPlayer{headWorld.x-floorBoss.foot.x,0.f,headWorld.z-floorBoss.foot.z};
            if(length(toPlayer)>.05f){
                floorBoss.yaw=std::atan2(toPlayer.x,toPlayer.z);
            }
            floorBoss.gait=0.f;
            if(!floorBoss.stageTransitionPreviewPinned &&
               floorBoss.stageTransitionTimer>=floorBoss.stageTransitionDuration){
                floorBoss.stageTransitionActive=false;
                if(dungeon->setBossArenaTransition(floorBoss.floor,1.f)){
                    ++meshSerial;
                }
                rebuildArenaCover(true);
                floorBoss.foot=dungeon->safeArenaSpotNear(floorBoss.foot,std::max(.65f,floorBoss.radius*.72f));
                floorBoss.foot.y=dungeon->layout.room().height(floorBoss.foot.x,floorBoss.foot.z);
                st->phase_enrage_timer_s=0.f;
                floorBoss.attackRest=.72f;
                floorBoss.currentPattern=st->chooseBossPatternMove(floorBoss.attackSerial,length(toPlayer));
                floorBoss.currentMove=floorBoss.currentPattern.base_move;
            }
            surgicalEncounter.syncBossPose(0,floorBoss.foot,floorBoss.yaw,floorBoss.floor,floorBoss.height);
            syncBossZonesToTags();
            return;
        }

        if(st->updateBossStage()){
            surgical::SurgicalHitResult shift{};
            shift.bossStageShifted=true;
            shift.newBossStage=st->boss_stage;
            onBossLimbSevered(shift);
            return;
        }
        floorBoss.lastSurfaceMask=st->bossSurfaceMask();
        if(target){
            const float r=std::clamp(st->hp/std::max(1.f,st->max_hp),0.f,1.f);
            target->restoreHealth(std::clamp(int(std::ceil(r*float(target->maximumHealth()))),1,target->maximumHealth()));
        }

        const Vec3 playerChest=headWorld-Vec3{0.f,.26f,0.f};
        const Vec3 toPlayer{headWorld.x-floorBoss.foot.x,0.f,headWorld.z-floorBoss.foot.z};
        const float dist=length(toPlayer);
        const Vec3 toDir=dist>.05f?toPlayer*(1.f/dist):Vec3{0.f,0.f,1.f};
        const float stageSpeedMult=(st->boss_stage==surgical::BossStage::Stage3)?1.28f:
                                   (st->boss_stage==surgical::BossStage::Stage2)?1.12f:1.0f;

        // 1. Advance live boss projectiles (Cover intercepts FIRST -> 0 player HP lost + opens weakpoint window!)
        for(auto it=floorBoss.bolts.begin();it!=floorBoss.bolts.end();){
            auto& b=*it;
            b.age+=dt;
            b.prev=b.pos;
            const Vec3 intended=b.pos+b.vel*dt;
            const float clear=room.traversableFraction(b.prev,intended);
            const Vec3 next=b.prev+(intended-b.prev)*clear;
            bool ended=false;
            // Real tactical cover interception: Intact/Damaged cover blocks projectile cleanly
            // AND rewards cover play by exposing the boss's active stage weakpoint window!
            if(const auto cov=hitArenaCover(b.prev,next,b.radius+.05f)){
                ++totalCoverBlockedProjectiles;
                damageArenaCover(cov->index,42.f,cov->point,b.vel);
                spawnThematicImpact(cov->point,b.vel*-1.f,b.style);
                floorBoss.attackCoverBlocked=true;
                st->tryApplyStagger(1.35f,true,1.6f);
                st->openBossWeakpointWindow(floorBoss.currentPattern.exposure_duration_s);
                surgicalBulletTime.triggerBurst(1.05f,.32f,.32f);
                ended=true;
            }
            if(!ended && clear>0.f && !paused && !open && player.champion.alive()){
                const int parryH=bossBlowParried(next,playerChest);
                if(parryH>=0 && length(next-playerChest)<=.72f){
                    ++totalParries;
                    inv.abrade(inv.at(Place::Hand,parryH),1);
                    combat("weapons",player.weapon(parryH),"guard",next,1.f);
                    spawnThematicImpact(next,b.vel*-1.f,b.style);
                    st->tryApplyStagger(1.50f,true,1.6f);
                    st->openBossWeakpointWindow(floorBoss.currentPattern.exposure_duration_s);
                    surgicalBulletTime.triggerBurst(1.15f,.32f,.34f);
                    ended=true;
                }else if(touches(playerChest,b.prev,next,.26f+b.radius) ||
                         touches(headWorld,b.prev,next,.20f+b.radius)){
                    applyBossBlowToPlayer(b.damage,next,b.vel*-1.f,b.style,true);
                    ended=true;
                }
            }
            b.pos=next;
            if(!ended && clear<.99999f){
                spawnThematicImpact(next,b.vel*-1.f,b.style);
                ended=true;
            }
            if(ended || b.age>=b.maxAge)it=floorBoss.bolts.erase(it);
            else ++it;
        }

        if(paused || open || !player.champion.alive())return;

        // 2. Pause movement & attacks during phase-enrage roar, sever recoil, or stagger
        const bool stunned=(st->phase_enrage_timer_s>0.f || st->sever_recoil_timer_s>0.f || st->stagger_timer_s>0.f);
        if(stunned){
            floorBoss.gait=0.f;
            if(st->parry_counter_timer_s>0.f || st->phase_enrage_timer_s>0.f || st->weakpoint_exposure_timer_s>0.f){
                floorBoss.attackTimer=-1.f;
                floorBoss.comboBeatsRemaining=0;
            }
            floorBoss.yaw=std::atan2(toDir.x,toDir.z);
            surgicalEncounter.syncBossPose(0,floorBoss.foot,floorBoss.yaw,floorBoss.floor,floorBoss.height);
            syncBossZonesToTags();
            return;
        }

        // 3. Multistage Boss Attack State Machine (Unique Per-Boss Choreography Profiles)
        const float standoffMin=std::max(1.45f,floorBoss.radius+.62f);
        if(floorBoss.attackTimer<0.f){
            floorBoss.attackRest-=dt*stageSpeedMult;
            // Stalk & flank player inside the spacious arena
            const float desiredDist=(st->boss_stage==surgical::BossStage::Stage3)?(standoffMin+.30f):(standoffMin+.95f);
            Vec3 moveDir{};
            float moveSpd=0.f;
            const Vec3 tangent{-toDir.z*floorBoss.orbitSign,0.f,toDir.x*floorBoss.orbitSign};
            if(dist>desiredDist+.25f){
                moveDir=iron::unit(toDir*1.35f+tangent*.35f,toDir);
                moveSpd=(st->legs_crippled?1.10f:1.75f)*stageSpeedMult;
            }else if(dist<standoffMin-.12f){
                moveDir=iron::unit(toDir*-1.2f+tangent*.4f,toDir*-1.f);
                moveSpd=1.25f;
            }else{
                moveDir=tangent;
                moveSpd=(st->legs_crippled?.55f:.95f)*stageSpeedMult;
            }
            if(moveSpd>0.f && dt>0.f){
                const Vec3 prev=floorBoss.foot;
                const Vec3 goal=prev+moveDir*(moveSpd*dt);
                // Gently steer around intact/damaged cover while stalking (charges smash through!)
                const bool blockedByCover=hitArenaCover(prev+Vec3{0,.5f,0},goal+Vec3{0,.5f,0},.58f).has_value();
                Vec3 next=blockedByCover?room.walk(prev,prev+tangent*(moveSpd*dt)):room.walk(prev,goal);
                next.y=room.height(next.x,next.z);
                const float moved=std::hypot(next.x-prev.x,next.z-prev.z);
                if(moved<moveSpd*dt*.20f)floorBoss.orbitSign=-floorBoss.orbitSign;
                floorBoss.foot=next;
                floorBoss.gait=std::clamp(moved/std::max(.001f,moveSpd*dt),0.f,1.f);
            }else{
                floorBoss.gait=0.f;
            }
            floorBoss.yaw=std::atan2(headWorld.x-floorBoss.foot.x,headWorld.z-floorBoss.foot.z);

            if(floorBoss.attackRest<=0.f){
                floorBoss.currentPattern=st->chooseBossPatternMove(floorBoss.attackSerial,dist);
                floorBoss.currentMove=floorBoss.currentPattern.base_move;
                ++floorBoss.attackSerial;
                floorBoss.attackTimer=0.f;
                floorBoss.attackImpactDone=false;
                floorBoss.attackParried=false;
                floorBoss.attackDodged=false;
                floorBoss.attackCoverBlocked=false;
                floorBoss.attackInterrupted=false;
                floorBoss.attackAim=playerChest;
                floorBoss.chargeDir=toDir;
                floorBoss.strikeStartHead=headWorld;
                floorBoss.strikeStartEyeY=previousStageHead.y>.3f?previousStageHead.y:1.66f;
                floorBoss.strikeStartSeeded=true;
                floorBoss.comboBeatsRemaining=(floorBoss.currentMove==surgical::BossMoveKind::Stage3Combo)?1:0;

                floorBoss.attackWindup=std::clamp(floorBoss.currentPattern.windup_s,.48f,.84f);
                floorBoss.attackDuration=floorBoss.attackWindup+.54f;
                emit(sfx::enemy("psx_ossuary_sovereign_attack"),floorBoss.foot+Vec3{0.f,floorBoss.height*.75f,0.f},.75f,SoundPriority::Normal);
            }
        }else{
            floorBoss.attackTimer+=dt;
            floorBoss.gait=0.f;
            const bool isRanged=(floorBoss.currentMove==surgical::BossMoveKind::RangedVolley);
            const bool isCharge=(floorBoss.currentMove==surgical::BossMoveKind::ChargeRush ||
                                 floorBoss.currentMove==surgical::BossMoveKind::LowLungeDrag);
            const bool isCoverCrusher=(floorBoss.currentMove==surgical::BossMoveKind::OverheadSlam ||
                                       floorBoss.currentMove==surgical::BossMoveKind::Stage3Combo || isCharge);

            if(floorBoss.attackTimer<floorBoss.attackWindup*.65f){
                floorBoss.attackAim=playerChest;
                floorBoss.chargeDir=toDir;
                floorBoss.yaw=std::atan2(toDir.x,toDir.z);
            }
            // ChargeRush & LowLungeDrag surge forward across the arena, crushing any cover in path!
            if(isCharge && floorBoss.attackTimer>=floorBoss.attackWindup*.55f &&
               floorBoss.attackTimer<=floorBoss.attackWindup+.22f && dt>0.f){
                const float surgeSpd=(floorBoss.currentMove==surgical::BossMoveKind::LowLungeDrag)?4.2f:5.6f;
                const Vec3 prev=floorBoss.foot;
                Vec3 next=room.walk(prev,prev+floorBoss.chargeDir*(surgeSpd*dt));
                if(std::hypot(next.x-headWorld.x,next.z-headWorld.z)<standoffMin){
                    next=prev;
                }
                next.y=room.height(next.x,next.z);
                floorBoss.foot=next;
                floorBoss.gait=1.f;
                if(crushCoverNear(floorBoss.foot+floorBoss.chargeDir*.85f,1.05f,68.f,floorBoss.chargeDir)){
                    floorBoss.attackCoverBlocked=true;
                }
            }

            if(!floorBoss.attackImpactDone && floorBoss.attackTimer>=floorBoss.attackWindup){
                floorBoss.attackImpactDone=true;
                if(isRanged){
                    spawnBossProjectile(floorBoss.attackAim,st->bell_shattered);
                }else{
                    const Vec3 impactPt=floorBoss.foot+floorBoss.chargeDir*std::min(dist,1.75f)+Vec3{0.f,1.05f,0.f};
                    // Check timed parry (0.32x bullet-time + ~3.0 s Exposed Weakpoint Window!)
                    const int parryH=bossBlowParried(floorBoss.foot+Vec3{0.f,1.25f,0.f},playerChest);
                    const bool dodged=floorBoss.strikeStartSeeded &&
                        physicalVrDodgeCleared(floorBoss.foot+Vec3{0.f,floorBoss.height*.55f,0.f},
                                               floorBoss.strikeStartHead,floorBoss.strikeStartEyeY);
                    if(parryH>=0){
                        floorBoss.attackParried=true;
                        floorBoss.comboBeatsRemaining=0;
                        ++totalParries;
                        inv.abrade(inv.at(Place::Hand,parryH),1);
                        combat("weapons",player.weapon(parryH),"guard",impactPt,1.f);
                        flash(true,"player_parry",impactPt,floorBoss.chargeDir);
                        st->tryApplyStagger(2.15f,true,1.6f);
                        st->openBossWeakpointWindow(floorBoss.currentPattern.exposure_duration_s);
                        surgicalBulletTime.triggerBurst(1.45f,.32f,.42f);
                    }else if(dodged){
                        floorBoss.attackDodged=true;
                        ++totalDodges;
                        emit(sfx::combat("sword_sabre_swing"),headWorld,.74f,SoundPriority::Foreground);
                        st->tryApplyStagger(1.75f,true,1.6f);
                        st->openBossWeakpointWindow(floorBoss.currentPattern.exposure_duration_s);
                        surgicalBulletTime.triggerBurst(1.25f,.32f,.38f);
                    }else{
                        // Check if intact/damaged arena cover shields the player from the slam/charge!
                        const auto coverShield=hitArenaCover(
                            floorBoss.foot+Vec3{0.f,.85f,0.f},playerChest,.18f);
                        if(coverShield || floorBoss.attackCoverBlocked){
                            floorBoss.attackCoverBlocked=true;
                            if(coverShield){
                                damageArenaCover(coverShield->index,isCoverCrusher?75.f:48.f,
                                                 coverShield->point,floorBoss.chargeDir);
                            }
                            // Boss crashes into destructible cover -> staggers & exposes active stage weakpoints!
                            st->tryApplyStagger(1.65f,true,1.6f);
                            st->openBossWeakpointWindow(floorBoss.currentPattern.exposure_duration_s);
                            surgicalBulletTime.triggerBurst(1.10f,.32f,.34f);
                        }else{
                            if(isCoverCrusher)crushCoverNear(impactPt,1.55f,72.f,floorBoss.chargeDir);
                            const float meleeStrikeReach=2.45f+(st->legs_crippled?.15f:0.f);
                            if(dist<=meleeStrikeReach && room.lineOfSight(floorBoss.foot+Vec3{0.f,1.1f,0.f},playerChest)){
                                const int baseDmg=std::max(16,floorBoss.currentPattern.base_damage);
                                const int scaledDmg=std::clamp(int(std::lround(float(baseDmg)*st->attackDamageMultiplier())),10,30);
                                applyBossBlowToPlayer(scaledDmg,playerChest,floorBoss.chargeDir,
                                                      HostileProjectileStyle::BloodSplat,false);
                            }
                        }
                    }
                }
            }
            if(floorBoss.attackTimer>=floorBoss.attackDuration){
                if(floorBoss.comboBeatsRemaining>0 && !floorBoss.attackParried){
                    // Stage 3 rapid multi-beat combo follow-up!
                    --floorBoss.comboBeatsRemaining;
                    floorBoss.attackTimer=0.f;
                    floorBoss.attackImpactDone=false;
                    floorBoss.attackWindup=.40f;
                    floorBoss.attackDuration=.84f;
                    floorBoss.attackAim=playerChest;
                    floorBoss.chargeDir=toDir;
                    floorBoss.strikeStartHead=headWorld;
                    floorBoss.strikeStartEyeY=previousStageHead.y>.3f?previousStageHead.y:1.66f;
                }else{
                    floorBoss.attackTimer=-1.f;
                    floorBoss.strikeStartSeeded=false;
                    const float baseRest=(st->boss_stage==surgical::BossStage::Stage3)?.58f:
                                         (st->boss_stage==surgical::BossStage::Stage2)?.76f:.98f;
                    floorBoss.attackRest=isRanged?(baseRest+1.15f):baseRest;
                }
            }
        }

        surgicalEncounter.syncBossPose(0,floorBoss.foot,floorBoss.yaw,floorBoss.floor,floorBoss.height);
        syncBossZonesToTags();
    }
    void drawBossIntroVfx(float u){
        const auto& prof=surgical::bossIntroProfileForFloor(floorBoss.floor);
        auto& fx=meshes[combatEffectBatch];
        const Vec3 c1=prof.vfx_primary;
        const Vec3 c2=prof.vfx_secondary;
        const Vec3 base=floorBoss.foot+Vec3{0.f,.06f,0.f};
        const Vec3 mid=floorBoss.foot+Vec3{0.f,floorBoss.height*.54f+bossIntroElevationOffset(),0.f};
        const Vec3 crown=bossTagWorld("tag_head").value_or(floorBoss.foot+Vec3{0.f,floorBoss.height*.85f,0.f});
        const float wave=smoothstep01(.25f,.95f,u);
        const Vec3 right{1.f,0.f,0.f},fwd{0.f,0.f,1.f},up{0.f,1.f,0.f};

        switch(std::clamp(floorBoss.floor,0,7)){
            case 0: { // Plague Chirurgeon: censer-drop toxic miasma shockwave + rising plague plumes
                const float r=.55f+2.35f*wave;
                melee::ring(fx,base+up*.06f,right,fwd,r,.045f*(1.f-.35f*wave),c1,20);
                melee::ring(fx,base+up*.22f,right,fwd,r*.68f,.032f,c2,16);
                for(int k=0;k<8;++k){
                    const float a=float(k)*(iron::pi*.25f)+u*1.4f;
                    const Vec3 p0=base+Vec3{std::cos(a)*r*.52f,.05f,std::sin(a)*r*.52f};
                    combatfx::stroke(fx,p0,p0+Vec3{std::cos(a)*.25f,.85f+1.1f*wave,std::sin(a)*.25f},.038f,k%2==0?c1:c2);
                }
                break;
            }
            case 1: { // Vivisection Colossus: taut surgical anchor chains snapping + arterial sparks
                const float tension=1.f-smoothstep01(.45f,.90f,u);
                for(int k=0;k<6;++k){
                    const float a=float(k)*(iron::pi/3.f)+.25f;
                    const Vec3 anchor=base+Vec3{std::cos(a)*2.25f,.08f,std::sin(a)*2.25f};
                    combatfx::chainLine(fx,anchor,mid+Vec3{std::cos(a)*.35f,.25f,std::sin(a)*.35f},.35f+.65f*tension,c2);
                    if(u>.40f){
                        combatfx::stroke(fx,mid,mid+Vec3{std::cos(a)*1.2f*wave,.45f+wave*.5f,std::sin(a)*1.2f*wave},.028f,c1);
                    }
                }
                melee::ring(fx,base+up*.08f,right,fwd,.75f+1.8f*wave,.036f,c1,18);
                break;
            }
            case 2: { // Boiler Juggernaut: twin pressurized steam jets + superheated floor ring
                const float jet=smoothstep01(.25f,.88f,u);
                for(float s:{-1.f,1.f}){
                    const Vec3 valve=mid+Vec3{s*.58f,.48f,0.f};
                    for(int j=0;j<4;++j){
                        const float spread=float(j-1.5f)*.22f;
                        const Vec3 tip=valve+Vec3{s*(.65f+1.35f*jet),.85f+1.25f*jet+spread,spread*.65f};
                        combatfx::stroke(fx,valve,tip,.048f*(1.f-.25f*jet),j%2==0?c1:c2);
                    }
                }
                melee::ring(fx,base+up*.07f,right,fwd,.65f+2.15f*jet,.042f,c1,20);
                break;
            }
            case 3: { // Frost-Glass Briar Matriarch: crystalline shard petals blooming radially
                const float bloom=smoothstep01(.18f,.92f,u);
                for(int k=0;k<10;++k){
                    const float a=float(k)*(iron::pi*.2f)+u*1.8f;
                    const Vec3 dir{std::cos(a),0.f,std::sin(a)};
                    const Vec3 perp{-dir.z,0.f,dir.x};
                    const Vec3 rootP=base+dir*(.45f+.75f*bloom)+up*.10f;
                    melee::lancet(fx,rootP,dir*(.85f+.95f*bloom)+up*(.55f+.65f*bloom),perp*.11f,k%2==0?c1:c2);
                }
                melee::ring(fx,crown,right,fwd,.42f+.75f*bloom,.024f,c2,16);
                break;
            }
            case 4: { // Drowned Choir Behemoth: swirling nave mist + expanding bell-toll sonic rings
                const float toll=smoothstep01(.22f,.95f,u);
                for(int ringIdx=0;ringIdx<3;++ringIdx){
                    const float frac=std::fmod(toll+float(ringIdx)*.33f,1.f);
                    melee::ring(fx,crown,right,fwd,.38f+2.35f*frac,.030f*(1.f-.4f*frac),ringIdx%2==0?c2:c1,20);
                    melee::ring(fx,base+up*(.12f+.18f*float(ringIdx)),right,fwd,.85f+1.95f*frac,.036f,c1,18);
                }
                break;
            }
            case 5: { // Pendular Clockwork Archon: 3 rotating golden brass astrolabe rings locking in
                const float spin=u*iron::pi*2.2f;
                const float rad=1.18f+.38f*(1.f-smoothstep01(.25f,.80f,u));
                const Vec3 u1{std::cos(spin),0.f,std::sin(spin)},v1{0.f,1.f,0.f};
                const Vec3 u2{std::cos(-spin*.8f),.45f,std::sin(-spin*.8f)},v2=iron::unit(iron::cross(u2,right),up);
                melee::ring(fx,mid,u1,v1,rad,.032f,c1,24);
                melee::ring(fx,mid,u2,v2,rad*.84f,.028f,c2,22);
                melee::ring(fx,mid,right,fwd,rad*1.12f,.026f,c1,24);
                break;
            }
            case 6: { // Coffin-Palanquin Colossus: billowing bone-dust spires + crimson marrow cracks
                const float heave=smoothstep01(.15f,.92f,u);
                melee::ring(fx,base+up*.06f,right,fwd,.80f+2.20f*heave,.048f,c1,20);
                for(int k=0;k<8;++k){
                    const float a=float(k)*(iron::pi*.25f);
                    const Vec3 p0=base+Vec3{std::cos(a)*(.70f+.85f*heave),.05f,std::sin(a)*(.70f+.85f*heave)};
                    combatfx::stroke(fx,p0,p0+Vec3{0.f,1.15f+1.25f*heave,0.f},.055f,k%2==0?c1:c2);
                }
                break;
            }
            case 7: { // Winged Ossuary Sovereign: aerial descent seraphic shockwave + sweeping wing ribbons
                const float td=smoothstep01(.42f,.96f,u);
                for(float s:{-1.f,1.f}){
                    const Vec3 sh=mid+Vec3{s*.45f,.55f,0.f};
                    for(int w=0;w<4;++w){
                        const float span=1.35f+float(w)*.42f;
                        const Vec3 tip=sh+Vec3{s*span,.65f-.25f*float(w)+.45f*(1.f-td),-.25f*float(w)};
                        combatfx::stroke(fx,sh,tip,.036f,w%2==0?c1:c2);
                    }
                }
                melee::ring(fx,base+up*.08f,right,fwd,.65f+2.75f*td,.048f,c2,24);
                melee::ring(fx,base+up*.26f,right,fwd,.45f+2.05f*td,.034f,c1,20);
                break;
            }
        }
    }
    void drawBossStageTransitionVfx(float u){
        auto& fx=meshes[combatEffectBatch];
        const Vec3 base=floorBoss.foot+Vec3{0.f,.08f,0.f};
        const Vec3 core=bossTagWorld("tag_core").value_or(floorBoss.foot+Vec3{0.f,floorBoss.height*.55f,0.f});
        const bool climax=(floorBoss.stageTransitionTarget>=2);
        const Vec3 cPrimary=climax?Vec3{1.00f,.24f,.18f}:Vec3{1.00f,.68f,.20f};
        const Vec3 cAccent=climax?Vec3{1.00f,.88f,.36f}:Vec3{.98f,.92f,.62f};
        const Vec3 right{1.f,0.f,0.f},fwd{0.f,0.f,1.f},up{0.f,1.f,0.f};
        const float wave=smoothstep01(.08f,.92f,u);
        // Expanding seismic shockwave rings around the roaring boss
        melee::ring(fx,base,right,fwd,.75f+3.60f*wave,.052f*(1.f-.30f*wave),cPrimary,24);
        melee::ring(fx,base+up*.28f,right,fwd,.45f+2.40f*wave,.036f,cAccent,20);
        melee::ring(fx,core,right,fwd,.32f+1.45f*wave,.030f,cAccent,18);
        // Rising dust/ember columns around newly shifting monoliths & cover
        for(int k=0;k<10;++k){
            const float a=float(k)*(iron::pi*.2f)+u*1.2f;
            const float rad=1.15f+2.10f*wave;
            const Vec3 p0=base+Vec3{std::cos(a)*rad,0.f,std::sin(a)*rad};
            combatfx::stroke(fx,p0,p0+Vec3{0.f,1.0f+1.65f*std::sin(wave*iron::pi),0.f},.042f,k%2==0?cPrimary:cAccent);
        }
    }
    void drawBossChipSparks(){
        if(floorBoss.chipSparkTimer<=0.f)return;
        auto& fx=meshes[combatEffectBatch];
        const float frac=1.f-std::clamp(floorBoss.chipSparkTimer/.42f,0.f,1.f);
        const Vec3 dullIron{.62f,.64f,.66f};
        const Vec3 boneGlint{.82f,.76f,.62f};
        const Vec3 n=iron::unit(floorBoss.chipSparkNormal,{0.f,0.f,1.f});
        Vec3 uAxis{},vAxis{},fwd{};
        combatfx::basis(n,fwd,uAxis,vAxis);
        const Vec3 sparkCenter=floorBoss.chipSparkPos+n*.22f;
        melee::ring(fx,sparkCenter,uAxis,vAxis,.09f+.18f*frac,.012f*(1.f-frac*.45f),dullIron,14);
        for(int k=0;k<8;++k){
            const float a=float(k)*(iron::pi*.25f)+.3f;
            const Vec3 dir=iron::unit(n*.45f+uAxis*std::cos(a)+vAxis*std::sin(a),n);
            const Vec3 p0=sparkCenter+dir*(.04f+.11f*frac);
            const Vec3 p1=sparkCenter+dir*(.18f+.34f*frac);
            combatfx::stroke(fx,p0,p1,.012f*(1.f-frac*.40f),k%2==0?dullIron:boneGlint);
        }
    }
    void drawFloorBoss(){
        if(!dungeon || !floorBoss.active)return;
        const auto* st=surgicalEncounter.slotState(0);
        const auto* bm=activeBossModel();
        const uint32_t mask=(!floorBoss.defeated && st && st->is_boss)
            ?st->bossSurfaceMask():floorBoss.lastSurfaceMask;
        floorBoss.lastSurfaceMask=mask;

        float frame=0.f;
        if(bm){
            if(floorBoss.defeated){
                const float frac=std::clamp(floorBoss.deathTime/.65f,0.f,1.f);
                frame=bm->clipFrame("corpse",frac);
            }else if(floorBoss.introActive){
                const float u=std::clamp(floorBoss.introTimer/std::max(.1f,floorBoss.introDuration),0.f,1.f);
                if(u<.44f){
                    frame=bm->clipFrame(floorBoss.floor==3?"stalk":"strike_heavy",u/.44f);
                }else{
                    frame=bm->clipFrame("phase_enrage",std::clamp((u-.44f)/.56f,0.f,1.f));
                }
            }else if(floorBoss.stageTransitionActive){
                const float u=std::clamp(floorBoss.stageTransitionTimer/std::max(.1f,floorBoss.stageTransitionDuration),0.f,1.f);
                frame=bm->clipFrame("phase_enrage",std::fmod(u*1.35f,1.f));
            }else if(st && st->phase_enrage_timer_s>0.f){
                const float frac=1.f-std::clamp(st->phase_enrage_timer_s/1.05f,0.f,1.f);
                frame=bm->clipFrame("phase_enrage",frac);
            }else if(st && st->sever_recoil_timer_s>0.f){
                const float frac=1.f-std::clamp(st->sever_recoil_timer_s/.55f,0.f,1.f);
                frame=bm->clipFrame("sever_recoil",frac);
            }else if(st && st->stagger_timer_s>0.f){
                const float frac=std::clamp(st->stagger_timer_s/1.2f,0.f,1.f);
                frame=bm->clipFrame("stagger",frac);
            }else if(floorBoss.attackTimer>=0.f){
                const float frac=std::clamp(floorBoss.attackTimer/std::max(.1f,floorBoss.attackDuration),0.f,1.f);
                frame=bm->clipFrame("strike_heavy",frac);
            }else if(floorBoss.gait>.08f){
                const float phase=float(std::fmod(std::max(0.,worldAnimTime),.78)/.78);
                frame=bm->clipFrame("stalk",phase);
            }else{
                const float phase=float(std::fmod(std::max(0.,worldAnimTime),1.05)/1.05);
                frame=bm->clipFrame("idle",phase);
            }
        }
        floorBoss.lastFrame=frame;

        const bool wpWindowOpen=(!floorBoss.defeated && st && st->is_boss && st->isBossWeakpointExposed());
        const bool coreExposed=(!floorBoss.defeated && st && st->is_boss && st->coreSealExposed());
        const Vec3 headFwd=iron::unit(rotate(motion.head.q,{0.f,0.f,-1.f}),{0.f,0.f,-1.f});
        const Vec3 coreWorld=bossTagWorld("tag_core").value_or(floorBoss.foot+Vec3{0.f,floorBoss.height*.56f,0.f});
        const bool coreInFov=coreExposed && surgical::isPointInDirectFovCone(motion.head.p,headFwd,coreWorld);
        floorBoss.lastCoreInDirectFov=coreInFov;

        const float pulse=.5f+.5f*std::sin(float(worldAnimTime)*8.5f);
        Vec3 bodyTint{1.f,1.f,1.f};
        if(floorBoss.defeated){
            const float d=std::clamp(floorBoss.deathTime/.65f,0.f,1.f);
            bodyTint={1.f-.46f*d,1.f-.52f*d,1.f-.54f*d};
        }else if(floorBoss.stageTransitionActive || (st && st->phase_enrage_timer_s>0.f)){
            bodyTint={1.28f,.84f,.78f};
        }else if(floorBoss.chipSparkTimer>.18f){
            // Brief metallic armor-deflection sheen when a chip hit clanks off armor
            bodyTint={.88f,.90f,.94f};
        }
        const Vec3 coreTint=(coreExposed || (wpWindowOpen && st->isBossActiveWeakpoint(surgical::HitZone::CoreSeal)))
            ?Vec3{2.25f+.55f*pulse,.78f+.42f*pulse,.24f+.28f*pulse}
            :bodyTint;

        const Pose pose=bossDrawPose();
        if(bm){
            floorBoss.lastRenderedTriangles=bm->placeMasked(
                relicGeometry,pose,frame,floorBoss.scale,mask,bodyTint,coreTint,coreExposed);
        }else{
            // Defensive fallback geometry respecting the exact 6-bit surface mask
            auto& flat=meshes[flatBatch];
            const size_t before=flat.size();
            const float h=floorBoss.height;
            if(mask & BossSurfaceTorsoBase)  box(flat,pose,{0.f,h*.54f,0.f},{.46f,h*.22f,.32f},{.38f,.22f,.20f});
            if(mask & BossSurfaceCoreSeal)   box(flat,pose,{0.f,h*.54f,-.34f},{.18f,.18f,.08f},coreExposed?Vec3{1.f,.45f,.20f}:Vec3{.55f,.48f,.30f});
            if(mask & BossSurfaceWeaponArm)  box(flat,pose,{-.68f,h*.56f,-.12f},{.18f,h*.26f,.18f},{.46f,.36f,.26f});
            if(mask & BossSurfaceOffhandArm) box(flat,pose,{.68f,h*.56f,-.10f},{.16f,h*.24f,.16f},{.34f,.30f,.28f});
            if(mask & BossSurfaceHeadCrown)  box(flat,pose,{0.f,h*.86f,0.f},{.26f,.24f,.26f},{.68f,.58f,.36f});
            if(mask & BossSurfaceLegsLower)  box(flat,pose,{0.f,h*.20f,0.f},{.34f,h*.20f,.24f},{.28f,.26f,.24f});
            floorBoss.lastRenderedTriangles=(flat.size()-before)/3;
        }

        // Per-boss unique intro VFX & Souls/MH stage transition shockwave VFX
        if(floorBoss.introActive){
            const float u=std::clamp(floorBoss.introTimer/std::max(.1f,floorBoss.introDuration),0.f,1.f);
            drawBossIntroVfx(u);
        }else if(floorBoss.stageTransitionActive){
            const float u=std::clamp(floorBoss.stageTransitionTimer/std::max(.1f,floorBoss.stageTransitionDuration),0.f,1.f);
            drawBossStageTransitionVfx(u);
        }
        drawBossChipSparks();

        // Vivid diegetic Core Seal halo inside player's 27 deg direct FOV cone when exposed!
        if(coreInFov && !paused && !open){
            const melee::Plane vp(motion.head);
            const float r=wpWindowOpen?(.18f+.045f*pulse):(.14f+.035f*pulse);
            const Vec3 glowCol=wpWindowOpen
                ?(pulse>.5f?Vec3{1.f,.96f,.68f}:Vec3{1.f,.82f,.22f})
                :(pulse>.5f?Vec3{1.f,.92f,.62f}:Vec3{1.f,.42f,.22f});
            auto& cue=meshes[meleeCueBatch];
            for(int k=0;k<8;++k){
                const float a0=float(k)*(iron::pi*.25f);
                const float a1=float(k+1)*(iron::pi*.25f);
                const Vec3 p0=coreWorld+vp.right*(std::cos(a0)*r)+vp.up*(std::sin(a0)*r);
                const Vec3 p1=coreWorld+vp.right*(std::cos(a1)*r)+vp.up*(std::sin(a1)*r);
                rod(cue,p0,p1,wpWindowOpen?.0115f:.0085f,glowCol);
            }
        }

        // Draw live boss projectiles with floor-matched thematic visuals!
        auto& flat=meshes[flatBatch];
        for(const auto& b:floorBoss.bolts){
            ControlsScene::drawThematicEnemyProjectile(
                flat,b.pos,b.vel,.28f,b.age,b.style,b.catchable,motion.head.p-b.pos);
        }
    }

    bool surgicalEncounterLive=false;

    // Free-climb VR ladder controller (Boneworks / Half-Life: Alyx / The Climb style):
    // - Grabbing a rung/rail with either hand anchors that hand and pulls 1:1.
    // - Releasing BOTH grips IMMEDIATELY disengages (zero sticky hold!) and smoothly
    //   drops/settles under gravity; player can catch another rung mid-fall.
    // - Reaching the top rung smoothly mantles onto the upper landing and releases cleanly.
    struct FreeLadderState {
        std::array<bool,2> gripping{};
        std::array<bool,2> released{true,true};
        std::array<hands::Source,2> source{};
        std::array<Vec3,2> anchors{};
        float lift=0.f;
        float fallVel=0.f;
        float fallDropM=0.f;
        float mantleSettle=0.f;
        bool farSide=false;
        bool initialized=false;
        int roomIndex=-1;

        void reset(){*this={};}

        void syncFromLayout(int room,const dungeon::BodyTraversal& t){
            roomIndex=room;
            lift=t.lift;
            farSide=t.farSide;
            gripping={};
            released={true,true};
            fallVel=0.f;
            fallDropM=0.f;
            mantleSettle=0.f;
            initialized=true;
        }

        // Returns true if layout traversal state needs syncing via restoreTraversal(farSide, lift).
        bool step(int room,const dungeon::DungeonRoom& cell,Vec3 feetWorld,float dt,
                  const std::array<hands::Input,2>& worldHands,bool& mantledOut,float& fellImpactM){
            const auto& o=cell.obstacle;
            mantledOut=false;
            fellImpactM=0.f;
            if(o.kind!=dungeon::BodyMove::Ladder){
                reset();
                return false;
            }
            if(!initialized || roomIndex!=room){
                roomIndex=room;
                gripping={};
                released={true,true};
                fallVel=0.f;
                fallDropM=0.f;
                mantleSettle=0.f;
                initialized=true;
            }
            if(!(dt>0.f && dt<=.25f)){
                gripping={};
                return false;
            }
            const Vec3 across{-o.forward.z,0.f,o.forward.x};
            // Generous two-sided reach envelope so the player can latch & climb
            // cleanly from EITHER the front (near) OR back (far) side of tall 2.6-3.4 m ladders.
            const bool withinReach=std::abs(o.side(feetWorld))<1.12f &&
                std::abs(iron::dot(feetWorld-o.center,across))<o.halfWidth+.26f;
            float pullSum=0.f;
            int anchorCount=0;
            for(int h=0;h<2;++h){
                const auto& hand=worldHands[h];
                const auto& palm=hand.optical[hands::Palm];
                const auto& thumb=hand.optical[hands::ThumbTip];
                const auto& middle=hand.optical[hands::MiddleTip];
                const bool optical=palm.positionValid && thumb.positionValid && middle.positionValid &&
                    hands::usablePosition(palm.pose.p) && hands::usablePosition(thumb.pose.p) && hands::usablePosition(middle.pose.p);
                const auto next=optical?hands::Source::Optical:
                    (hand.grip && hands::usablePosition(hand.grip->p)?hands::Source::Touch:hands::Source::Lost);
                if(next!=source[h] || !withinReach){
                    gripping[h]=false;
                    released[h]=true;
                    source[h]=next;
                }
                if(next==hands::Source::Lost || !withinReach)continue;
                const Vec3 p=optical?palm.pose.p:hand.grip->p;
                const bool down=optical
                    ?iron::length(thumb.pose.p-middle.pose.p)<(gripping[h]?.042f:.026f)
                    :hand.squeeze>(gripping[h]?.32f:.68f);
                if(!down){
                    // Immediate release! Never stick when grip is let go.
                    gripping[h]=false;
                    released[h]=true;
                    continue;
                }
                if(!gripping[h] && released[h]){
                    released[h]=false;
                    const int count=std::max(1,o.rungCount());
                    int bestIdx=0;
                    float bestDy=std::abs(p.y-o.rung(0).y);
                    for(int r=1;r<count;++r){
                        const float dy=std::abs(p.y-o.rung(r).y);
                        if(dy<bestDy){bestDy=dy;bestIdx=r;}
                    }
                    const Vec3 rungFront=o.rung(bestIdx);
                    const Vec3 axis=o.rungAxis();
                    const Vec3 bottom=o.rung(0),top=o.rung(count-1);
                    // Test BOTH front (-0.085*forward) and back (+0.085*forward) faces of the
                    // ladder plus center plane & DungeonRoom::ladderLatchReachable so latching
                    // succeeds symmetrically from either side across the entire shaft height!
                    bool latched=cell.ladderLatchReachable(feetWorld,p,.22f);
                    for(float faceOff:{0.f,.085f,.17f}){
                        if(latched)break;
                        const Vec3 rung=rungFront+o.forward*faceOff;
                        const float side=std::clamp(iron::dot(p-rung,axis),-o.rungHalfWidth(),o.rungHalfWidth());
                        Vec3 rail=(bottom+o.forward*faceOff)+axis*(iron::dot(p-rung,axis)<0?-o.rungHalfWidth():o.rungHalfWidth());
                        rail.y=std::clamp(p.y,bottom.y-.18f,top.y+.24f);
                        if(iron::length(p-(rung+axis*side))<.18f || iron::length(p-rail)<.13f){
                            latched=true;
                            break;
                        }
                    }
                    if(latched){
                        anchors[h]=p;
                        gripping[h]=true;
                        fallVel=0.f;
                        fallDropM=0.f;
                    }
                }
                if(gripping[h]){
                    const Vec3 drift=anchors[h]-p;
                    const float pull=drift.y;
                    if(std::abs(pull)>std::max(.28f,dt*6.0f) || std::hypot(drift.x,drift.z)>.55f){
                        gripping[h]=false;
                        continue;
                    }
                    pullSum+=pull;
                    ++anchorCount;
                }
            }
            const float prevLift=lift;
            const bool prevFar=farSide;
            if(anchorCount>0){
                fallVel=0.f;
                fallDropM=0.f;
                lift=std::clamp(lift+pullSum/float(anchorCount),0.f,o.rise);
                // Smooth top dismount onto upper landing when climbing up from near side.
                if(!farSide && lift>=o.rise-.08f){
                    farSide=true;
                    lift=o.rise;
                    gripping={};
                    released={false,false};
                    mantleSettle=.08f;
                    mantledOut=true;
                }else if(farSide && lift<=.08f){
                    // Smooth bottom dismount onto lower floor when climbing down from far/back side!
                    farSide=false;
                    lift=0.f;
                    gripping={};
                    released={false,false};
                    mantleSettle=.08f;
                    mantledOut=true;
                }
            }else{
                // ZERO sticky hold when both grips are released!
                if(!farSide && lift>0.f){
                    if(lift>=o.rise-.18f){
                        farSide=true;
                        lift=o.rise;
                        fallVel=0.f;
                        fallDropM=0.f;
                        mantleSettle=.08f;
                        mantledOut=true;
                    }else{
                        if(fallVel<=0.f)fallDropM=lift;
                        fallVel=std::min(14.f,fallVel+9.81f*dt);
                        lift=std::max(0.f,lift-fallVel*dt);
                        if(lift<=0.f){
                            if(fallDropM>=.35f)fellImpactM=fallDropM;
                            fallVel=0.f;
                            fallDropM=0.f;
                        }
                    }
                }else if(farSide && lift<o.rise){
                    // On tall 2.6-3.4 m ladders, only mantle back up if within the top lip (~0.24 m);
                    // releasing lower in the shaft drops cleanly under gravity so player can catch a rung or land below.
                    if(lift>=o.rise-.24f){
                        lift=std::min(o.rise,lift+2.6f*dt);
                        fallVel=0.f;
                        fallDropM=0.f;
                    }else{
                        farSide=false;
                        if(fallVel<=0.f)fallDropM=lift;
                        fallVel=std::min(14.f,fallVel+9.81f*dt);
                        lift=std::max(0.f,lift-fallVel*dt);
                        if(lift<=0.f){
                            if(fallDropM>=.35f)fellImpactM=fallDropM;
                            fallVel=0.f;
                            fallDropM=0.f;
                        }
                    }
                }else{
                    fallVel=0.f;
                    fallDropM=0.f;
                }
            }
            if(mantleSettle>0.f)mantleSettle=std::max(0.f,mantleSettle-dt*.45f);
            return farSide!=prevFar || std::abs(lift-prevLift)>1e-5f;
        }
    } freeLadder;

    // Gravity Well / Escher-Flight combines the main-branch upright VR walking plane
    // (1:1 navigation, zero viewpoint tilt) with a smooth world-rotation visual
    // transition when crossing a gravityGate / escherFlight / GalleryAspect shift:
    // the rendered dungeon world smoothly rolls 90 deg around the player's upright
    // foot anchor into the new floor orientation while the player's hands & head
    // stay strictly upright.
    struct GravityVisualTransition {
        bool active=false;
        float startAngle=0.f;
        float currentAngle=0.f;
        float elapsed=0.f;
        float duration=1.35f;
        float cooldown=0.f;
        float cueTimer=0.f;
        int cueRoom=-1;
        std::string cueText;
        Vec3 axis{0.f,0.f,-1.f};
        Vec3 anchor{};
        int lastRoom=-1;
        bool lastEscher=false;
        dungeon::GalleryAspect lastAspect=dungeon::GalleryAspect::Street;

        void reset(){*this={};}

        void trigger(float fromAngleRad,Vec3 corridorAxis,Vec3 pivotAnchor,
                     int targetRoom=-1,std::string label={}){
            if(std::abs(fromAngleRad)<1e-3f)return;
            active=true;
            startAngle=fromAngleRad;
            currentAngle=fromAngleRad;
            elapsed=0.f;
            duration=1.35f;
            cooldown=1.60f;
            axis=iron::unit({corridorAxis.x,0.f,corridorAxis.z},{0.f,0.f,-1.f});
            anchor=pivotAnchor;
            if(!label.empty() && (cueRoom!=targetRoom || cueTimer<=0.f)){
                cueRoom=targetRoom;
                cueTimer=1.80f;
                cueText=std::move(label);
            }
        }

        void step(float dt,Vec3 playerFootAnchor){
            anchor=playerFootAnchor;
            if(dt>0.f){
                cooldown=std::max(0.f,cooldown-dt);
                cueTimer=std::max(0.f,cueTimer-dt);
            }
            if(!active){currentAngle=0.f;return;}
            if(dt>0.f)elapsed+=dt;
            const float u=std::clamp(elapsed/std::max(.05f,duration),0.f,1.f);
            // Smoothstep cubic easing from startAngle -> 0 so the wall visibly rotates
            // beneath the player's feet to become the new walkable floor.
            const float ease=u*u*(3.f-2.f*u);
            currentAngle=startAngle*(1.f-ease);
            if(u>=1.f){
                active=false;
                currentAngle=0.f;
            }
        }
    } gravityVisual;

    // Crisp vaulting lift/arc viewpoint animation ONLY for deliberate physical jumps
    // over low vault walls (BodyMove::Hop, 0.62 m high). Debounced so normal walking
    // head-bob, stepping, or standing up from a crouch NEVER fires spurious jumps.
    struct JumpVaultAnim {
        bool active=false;
        bool seeded=false;
        bool prevAirborne=false;
        bool armed=true;
        int upwardFrames=0;
        float standingEyeY=1.66f;
        float prevStageEyeY=1.66f;
        float elapsed=0.f;
        float duration=.52f;
        float peakLift=0.f;
        float liftY=0.f;
        float cooldown=0.f;

        void reset(){*this={};}

        void step(float dt,float stageEyeY,float floorY,bool traversalAirborne,
                  float layoutJumpOffset,bool nearHopSill,bool suppress){
            if(!(dt>0.f && dt<=.25f) || !std::isfinite(stageEyeY)){
                if(!active)liftY=0.f;
                upwardFrames=0;
                return;
            }
            if(!seeded){
                standingEyeY=stageEyeY;
                prevStageEyeY=stageEyeY;
                prevAirborne=traversalAirborne;
                seeded=true;
                return;
            }
            cooldown=std::max(0.f,cooldown-dt);
            const float rise=stageEyeY-standingEyeY;
            const float velY=(stageEyeY-prevStageEyeY)/dt;
            prevStageEyeY=stageEyeY;

            const bool airborneEdge=traversalAirborne && !prevAirborne;
            prevAirborne=traversalAirborne;

            if(velY>=.65f)++upwardFrames;
            else upwardFrames=0;

            if(!active && cooldown<=0.f && rise<.035f && std::abs(velY)<.25f){
                armed=true;
            }

            // Deliberate physical jump requires BOTH sustained high upward velocity
            // AND clear rise above standing eye baseline near a BodyMove::Hop sill!
            const bool deliberateHop=nearHopSill && armed && upwardFrames>=2 && rise>=.075f && velY>=.72f;

            if(!suppress && !active && cooldown<=0.f && nearHopSill && (airborneEdge || deliberateHop)){
                // Ceiling-safe peak: lift eye height cleanly over the 0.62 m vault wall
                // while never exceeding 2.22 m above the floor!
                const float maxHeadroom=std::max(0.f,2.22f-std::max(.5f,standingEyeY));
                const float desiredPeak=std::min(.54f,maxHeadroom);
                if(desiredPeak>.04f){
                    active=true;
                    armed=false;
                    upwardFrames=0;
                    elapsed=0.f;
                    duration=.52f;
                    peakLift=desiredPeak;
                }
            }
            if(suppress){
                active=false;
                liftY=0.f;
                upwardFrames=0;
                return;
            }
            if(active){
                elapsed+=dt;
                if(elapsed>=duration){
                    active=false;
                    liftY=0.f;
                    cooldown=.55f;
                }else{
                    const float u=std::clamp(elapsed/duration,0.f,1.f);
                    // Smooth parabolic vault arc 4*u*(1-u), subtracting any jumpOffset already supplied by layout
                    const float arc=peakLift*(4.f*u*(1.f-u));
                    const float remaining=std::max(0.f,arc-std::max(0.f,layoutJumpOffset));
                    const float ceilingCap=std::max(0.f,2.22f-(stageEyeY+layoutJumpOffset));
                    liftY=std::min(remaining,ceilingCap);
                }
            }else{
                liftY=0.f;
                if(!nearHopSill && std::abs(velY)<.50f){
                    standingEyeY+=(stageEyeY-standingEyeY)*std::min(1.f,dt*3.0f);
                }else if(std::abs(velY)<.25f && rise<.055f){
                    standingEyeY+=(stageEyeY-standingEyeY)*std::min(1.f,dt*1.8f);
                }
            }
            (void)floorY;
        }
    } jumpVault;
    // Smooth Earth-gravity vertical descent & damped knee-absorb landing when stepping off
    // elevated ledges and one-way drops (~1.6–2.8 m). Keeps stereo camera, hands, held weapons,
    // lantern, and backpack rigidly coupled with zero unfair instant death.
    struct VerticalDropState {
        bool seeded=false;
        bool falling=false;
        int roomIndex=-1;
        float lastFloorY=0.f;
        float visualOffsetY=0.f;
        float velY=0.f;
        float dropStartHeight=0.f;
        float kneeDipY=0.f;
        float kneeDipTimer=0.f;
        float kneeDipDuration=.24f;
        float kneeDipPeak=0.f;
        int landingCount=0;
        float lastLandingDropM=0.f;

        void reset(){*this={};}

        void snap(int room,float floorY){
            seeded=true;
            falling=false;
            roomIndex=room;
            lastFloorY=floorY;
            visualOffsetY=0.f;
            velY=0.f;
            dropStartHeight=0.f;
            kneeDipY=0.f;
            kneeDipTimer=0.f;
            kneeDipPeak=0.f;
        }

        bool step(int room,float floorY,float dt,bool allowGravityDrop,float& landedDropM){
            landedDropM=0.f;
            if(!seeded || roomIndex!=room || !allowGravityDrop){
                snap(room,floorY);
                return false;
            }
            if(!(dt>0.f && dt<=.25f)){
                lastFloorY=floorY;
                return false;
            }
            const float deltaY=floorY-lastFloorY;
            if(deltaY<-.45f){
                const float addedDrop=-deltaY;
                visualOffsetY+=addedDrop;
                if(!falling){
                    falling=true;
                    velY=0.f;
                    dropStartHeight=visualOffsetY;
                }else{
                    dropStartHeight=std::max(dropStartHeight,visualOffsetY);
                }
                kneeDipY=0.f;
                kneeDipTimer=0.f;
            }else if(falling && deltaY>.01f){
                visualOffsetY=std::max(0.f,visualOffsetY-deltaY);
            }
            lastFloorY=floorY;

            bool landed=false;
            if(falling){
                velY=std::max(-14.f,velY-9.81f*dt);
                visualOffsetY+=velY*dt;
                if(visualOffsetY<=0.f){
                    visualOffsetY=0.f;
                    falling=false;
                    landed=true;
                    landedDropM=dropStartHeight;
                    lastLandingDropM=dropStartHeight;
                    ++landingCount;
                    kneeDipPeak=std::clamp(.045f+.022f*dropStartHeight,.05f,.11f);
                    kneeDipDuration=.24f;
                    kneeDipTimer=kneeDipDuration;
                    velY=0.f;
                    dropStartHeight=0.f;
                }
            }
            if(kneeDipTimer>0.f){
                kneeDipTimer=std::max(0.f,kneeDipTimer-dt);
                const float u=1.f-kneeDipTimer/std::max(.05f,kneeDipDuration);
                const float env=(u<.28f)
                    ?std::sin((u/.28f)*(iron::pi*.5f))
                    :std::cos(((u-.28f)/.72f)*(iron::pi*.5f));
                kneeDipY=-kneeDipPeak*std::clamp(env,0.f,1.f);
            }else{
                kneeDipY=0.f;
            }
            return landed;
        }

        float cameraOffsetY()const{return visualOffsetY+kneeDipY;}
    } verticalDrop;
    float elevatorChainTimer=0.f;
    std::array<bool,2> elevatorCallHeld{};
    int retreatedRoom=-1;
    bool retreatHeld=false;
    Vec3 springBodyDelta{};
    mutable std::map<const RelicWeapon*,float> psxMaxReachCache;
    enum class EnemyChoreo { Flanking, SweepingIn, Staggered, Retreating };
    struct ArenaBounds {
        float minX=0.f,maxX=0.f,minZ=0.f,maxZ=0.f;
        bool valid=false;
        Vec3 clamp(Vec3 p,float margin=0.f)const{
            if(!valid)return p;
            const float loX=minX+margin, hiX=maxX-margin;
            const float loZ=minZ+margin, hiZ=maxZ-margin;
            p.x=(loX<=hiX)?std::clamp(p.x,loX,hiX):(minX+maxX)*.5f;
            p.z=(loZ<=hiZ)?std::clamp(p.z,loZ,hiZ):(minZ+maxZ)*.5f;
            return p;
        }
    };
    // Persistent surgical anatomy & dismemberment state keyed by residentKey (survives room transitions).
    std::map<int,surgical::AnatomyState> savedAnatomy;
    // Single loot drop per encounter group (keyed by DungeonRun::woundRoom(residentKey)).
    std::set<int> groupLootDropped;
    // Item IDs spawned directly inside/above an open chest (kept at the chest,
    // separate from enemy death drops clamped to navigableBounds).
    std::set<uint64_t> chestLootIds;
    // Item IDs seated on a service bench (sewing bed / smithy anvil) so they never fall through the table.
    std::set<uint64_t> stationRestedItems;
    // Gear reinforced/tempered at a Sewing Machine or Smithy (absorbs wear & gives tactile feedback even at 100 durability).
    std::set<uint64_t> reinforcedItems;
    std::array<float,2> workroomHoldTimer{};
    std::array<uint64_t,2> workroomHoldItem{};
    std::array<float,2> workroomCooldown{};
    int workroomCrafts=0;
    int totalGroupLootDrops=0;
    struct ExtraEnemy {
        int roomIndex=-1;
        int originKey=-1;
        int groupKey=-1;
        std::string id;
        std::string asset;
        std::unique_ptr<Encounter> foe;
        surgical::AnatomyState anatomy{};
        Vec3 foot{};
        float yaw=0.f;
        float gait=0.f;
        float orbitSign=1.f;
        float height=1.45f;
        float radius=.34f;
        bool isPursuer=false;
        bool isSwarm=false;
        bool isWindowAmbush=false;
        bool isMimic=false;
        int mimicKey=-1;
        bool mimicSecond=false;
        float awakenAge=0.f;
        float pursuitLostTimer=0.f;
        float crawlTimer=0.f;
        float deathTime=0.f;
        bool evaporating=false;
        float evapTime=0.f;
        bool evaporated=false;
        // Real offensive AI for swarm, window ambusher, mimic, and pursuer combatants.
        float attackCooldown=.95f;
        float windupTimer=-1.f;
        float windupDuration=.65f;
        Vec3 strikeAim{};
        Vec3 strikeStartHead{};
        float strikeStartEyeY=1.60f;
        bool strikeTelegraphed=false;
        // Low-volume deliberate ranged attack with pre-shot windup tell (~0.60 s) & long cooldown (~2.6-3.8 s).
        float rangedCooldown=2.75f;
        float rangedWindupTimer=-1.f;
        float rangedWindupDuration=.62f;
        Vec3 rangedWindupAim{};
        // Pass-by window breach lunge animation (spawns OUTSIDE window plane and crashes inward across sill!)
        bool breachingWindow=false;
        float breachTimer=0.f;
        float breachDuration=.40f;
        Vec3 breachStart{};
        Vec3 breachSill{};
        Vec3 breachLanding{};
        Vec3 breachOutward{};
    };
    std::vector<ExtraEnemy> extraEnemies;
    struct ExtraProjectile {
        Vec3 from{},to{},position{};
        float age=0.f,duration=1.f,radius=.08f;
        int damage=15;
        HostileProjectileStyle style=HostileProjectileStyle::Magic;
        bool catchable=false;
    };
    std::vector<ExtraProjectile> extraProjectiles;
    struct ThematicImpactFx {
        Vec3 at{},axis{0.f,0.f,1.f};
        float age=0.f,duration=.42f;
        HostileProjectileStyle style=HostileProjectileStyle::Magic;
    };
    std::vector<ThematicImpactFx> thematicImpacts;
    float multiEnemyHitGrace=0.f;
    float surgicalIdleApproachTimer=0.f;
    float leadMimicAwakenAge=0.f;
    float gunfireAlertTimer=0.f;
    // Multi-enemy attack-token / staggered-aggression director (1v1 stays completely unthrottled!)
    int activeMeleeAttackerSlot=-1;
    float attackTokenCooldown=0.f;
    int lastAttackTokenSlot=-1;
    // Room-wide low-volume ranged shot coordinator (eliminates bullet-hell danmaku):
    // At most 1 ranged enemy winds up at a time, with >= 1.85 s gap between released shots!
    int activeRangedShooterSlot=-1; // 0=lead, 2+=extraEnemies, -100-idx=vistaEnemies
    float rangedTokenCooldown=0.f;
    int totalRangedShotsFired=0;
    Vec3 leadStrikeStartHead{};
    float leadStrikeStartEyeY=1.60f;
    bool leadStrikeStartSeeded=false;
    int totalDodges=0;
    std::array<bool,surgical::SurgicalEncounter::kMaxSlots> attackingLimbTelegraphFrame{};
    size_t lastVistaLimbTelegraphs=0;
    // Lenient surgical bullet-time dilation (slows enemies, enemy attacks & enemy projectiles
    // while keeping player VR hands, weapons, locomotion & player shots responsive at full speed!)
    struct SurgicalBulletTime {
        float timer=0.f;
        float targetScale=1.0f;
        float targetDesat=0.0f;
        float focusEnergy=1.0f;
        float focusCooldown=0.f;
        float currentScale=1.0f;
        float currentDesat=0.0f;
        float reloadTimer=0.f;
        float spellTimer=0.f;
        int spellRunes=0;
        bool active=false;
        void reset()noexcept{
            timer=0.f;targetScale=1.0f;targetDesat=0.0f;
            focusEnergy=1.0f;focusCooldown=0.f;
            currentScale=1.0f;currentDesat=0.0f;
            reloadTimer=0.f;spellTimer=0.f;spellRunes=0;active=false;
        }
        void triggerBurst(float durationS,float scale,float desat)noexcept{
            if(durationS<=0.f)return;
            // Ensure unmistakable bullet-time desaturation on EVERY active trigger!
            const float boostedDesat=std::clamp(std::max(desat*1.9f,0.68f),0.68f,0.92f);
            if(timer<=0.f || scale<=targetScale){
                targetScale=std::min(targetScale,scale);
                targetDesat=std::max(targetDesat,boostedDesat);
            }else{
                targetDesat=std::max(targetDesat,boostedDesat);
            }
            timer=std::max(timer,durationS);
            focusCooldown=0.f;
            currentScale=std::min(currentScale,std::clamp(targetScale,.22f,.70f));
            currentDesat=std::max(currentDesat,std::clamp(targetDesat,0.62f,.92f));
            active=true;
        }
        void onPlayerDamaged()noexcept{
            timer=0.f;targetScale=1.0f;targetDesat=0.0f;
            reloadTimer=0.f;spellTimer=0.f;spellRunes=0;
            focusCooldown=.65f;currentScale=1.0f;currentDesat=0.0f;active=false;
        }
        void step(float dt,bool enabled,bool combatActive,bool imminentThreat,bool multiEnemyClose,
                  bool reloading=false,bool castingSpell=false,int completedRunes=0)noexcept{
            if(!enabled){
                currentScale=1.0f;currentDesat=0.0f;active=false;
                timer=0.f;targetScale=1.0f;targetDesat=0.0f;
                reloadTimer=0.f;spellTimer=0.f;spellRunes=0;
                return;
            }
            if(dt<=0.f)return;
            focusCooldown=std::max(0.f,focusCooldown-dt);
            float desiredScale=1.0f;
            float desiredDesat=0.0f;
            bool slowNow=false;
            bool snapSlow=false;
            if(combatActive && castingSpell && focusCooldown<=0.f){
                if(completedRunes>spellRunes)spellTimer=0.f;
                spellRunes=completedRunes;
                spellTimer+=dt;
                if(spellTimer<=3.5f){
                    desiredScale=(completedRunes>=1)?0.02f:0.35f;
                    desiredDesat=0.88f;
                    slowNow=true;
                    snapSlow=true;
                }
            }else{
                spellTimer=0.f;spellRunes=0;
            }
            if(!slowNow && combatActive && reloading && focusCooldown<=0.f){
                reloadTimer+=dt;
                if(reloadTimer<=4.0f){
                    desiredScale=0.35f;
                    desiredDesat=0.78f;
                    slowNow=true;
                    snapSlow=true;
                }
            }else if(!reloading){
                reloadTimer=0.f;
            }
            if(!slowNow && timer>0.f){
                timer=std::max(0.f,timer-dt);
                desiredScale=std::clamp(targetScale,.22f,.70f);
                desiredDesat=std::clamp(std::max(targetDesat,0.68f),0.62f,.92f);
                slowNow=true;
                snapSlow=true;
                if(timer<=0.f){targetScale=1.0f;targetDesat=0.0f;}
                focusEnergy=std::min(1.0f,focusEnergy+dt*.25f);
            }else if(!slowNow && combatActive && focusCooldown<=0.f && (imminentThreat || multiEnemyClose) && focusEnergy>.08f){
                desiredScale=imminentThreat?.46f:.58f;
                desiredDesat=imminentThreat?.72f:.62f;
                const float drain=imminentThreat?.48f:.28f;
                focusEnergy=std::max(0.f,focusEnergy-dt*drain);
                slowNow=true;
                snapSlow=true;
            }else if(!slowNow){
                const float regen=combatActive?.34f:.65f;
                focusEnergy=std::min(1.0f,focusEnergy+dt*regen);
            }
            active=slowNow;
            if(snapSlow){
                currentScale=std::min(currentScale,desiredScale);
                currentDesat=std::max(currentDesat,desiredDesat);
            }else{
                const float blend=std::min(1.f,dt*(slowNow?18.f:10.f));
                currentScale+=(desiredScale-currentScale)*blend;
                currentDesat+=(desiredDesat-currentDesat)*blend;
            }
            // Hard invariant: every active bullet-time frame drives unmistakable world desaturation!
            if(active || currentScale<0.95f){
                currentDesat=std::max(currentDesat,0.60f);
            }
            if(!slowNow && std::abs(currentScale-1.f)<.01f){currentScale=1.f;currentDesat=0.f;}
        }
    } surgicalBulletTime;
    float effectiveWorldTimeScale()const noexcept{
        if(deathScreen.active)return 0.15f;
        return surgicalEnabled?surgicalBulletTime.currentScale:1.0f;
    }
    float effectiveWorldDesaturate()const noexcept{
        if(deathScreen.active)return 0.90f;
        return surgicalEnabled?surgicalBulletTime.currentDesat:0.0f;
    }
    int poisonPulsesCap=0;
    int totalDirectDamageTaken=0;
    int totalPoisonDamageTaken=0;
    std::array<size_t,surgical::SurgicalEncounter::kMaxSlots> lastWeakPointMarkers{};
    int totalParries=0;
    struct VistaEnemy {
        int destinationRoom=-1;
        int originKey=-1;
        int groupKey=-1;
        std::string id;
        std::string actorId;
        std::unique_ptr<Encounter> foe;
        surgical::AnatomyState anatomy{};
        Vec3 gateCenter{};
        Vec3 gateOutward{0.f,0.f,1.f};
        float gateHalfWidth=.6f;
        float gateHeight=2.3f;
        Vec3 landingCenter{};
        Vec3 landingRight{1.f,0.f,0.f};
        Vec3 landingInward{0.f,0.f,1.f};
        Vec3 adjFoot{};
        float adjYaw=0.f;
        Vec3 worldFoot{};
        float worldYaw=0.f;
        float height=1.85f;
        float radius=.34f;
        bool adjLosToGate=true;
        bool hasVirtualLos=false;
        float eyeSide=0.f;
        float deathTime=0.f;
        bool dead=false;
        // Immediate reaction & active doorway pursuit when shot from an adjacent room!
        bool aggroed=false;
        bool pursuingToGate=false;
        float gait=0.f;
        float flinchTimer=0.f;
        float rangedCooldown=2.85f;
        float rangedWindupTimer=-1.f;
        float rangedWindupDuration=.62f;
    };
    std::vector<VistaEnemy> vistaEnemies;
    int vistaEnemiesRoom=-1;
    std::array<float,surgical::SurgicalEncounter::kMaxSlots> enemyHazardCooldown{};
    std::array<float,surgical::SurgicalEncounter::kMaxSlots> surgicalDotCarry{};
    int totalEnemyTrapHits=0;
    bool swarmActive=false;
    int swarmRoom=-1;
    std::string swarmSpecies;
    float swarmReinforceTimer=0.f;
    int swarmWavesSpawned=0;
    static constexpr int kSwarmMaxWaves=1;
    static constexpr float kSwarmReinforceInterval=9.0f;
    static constexpr int kSwarmMaxActive=4;
    static bool isStartingChamber(int roomIndex)noexcept{
        return roomIndex==0 ||
               (roomIndex>=0 && roomIndex<dungeon::DungeonLayout::landmarkCount &&
                dungeon::DungeonLayout::slot(roomIndex)==0);
    }
    static bool isSafeChamber(const dungeon::DungeonRoom& room)noexcept{
        if constexpr(requires{room.safeRoom;}){
            if(room.safeRoom)return true;
        }
        return isStartingChamber(room.index);
    }
    static bool isWindowAmbushRoom(const dungeon::DungeonRoom& room)noexcept{
        if(isSafeChamber(room))return false;
        if constexpr(requires{room.windowAmbushEligible;}){
            return room.windowAmbushEligible;
        }
        return false;
    }
    static bool isDoppelgangerRoom(const dungeon::DungeonRoom& room,uint32_t seed)noexcept{
        if(isSafeChamber(room))return false;
        if constexpr(requires{room.doppelgangerEligible;}){
            if(room.doppelgangerEligible)return true;
        }
        return falseGlassRoll(seed,room.index);
    }
    struct WindowShatterFx {
        Vec3 center{};
        Vec3 inward{0.f,0.f,1.f};
        float age=0.f;
        uint32_t seed=1u;
    };
    std::vector<WindowShatterFx> windowShatters;
    std::set<int> windowAmbushRolled;
    std::set<int> windowBrokenRooms;
    int windowPassRoom=-1;
    int roomsSinceWindowAmbush=2;
    Vec3 roomEntryWorldPos{};
    float roomTimeElapsed=0.f;
    bool roomEntrySeeded=false;
    static HostileProjectileStyle toHostileStyle(surgical::EnemyProjectileStyle s)noexcept{
        return static_cast<HostileProjectileStyle>(static_cast<uint8_t>(s));
    }
    static std::string_view damageTypeLabel(DamageType t)noexcept{
        switch(t){
        case DamageType::Poison: return "poison";
        case DamageType::Fire:   return "fire";
        case DamageType::Magic:  return "magic";
        case DamageType::Physical:
        default:                 return "physical";
        }
    }
    HostileProjectileStyle leadProjectileStyle(DamageType elem)const{
        if(!dungeon)return toHostileStyle(surgical::classifyEnemyProjectile({}, {}, damageTypeLabel(elem)));
        const int key=dungeon->residentKey(false);
        const std::string psxId=psxEnemyId(key,0);
        const std::string actorId=dungeon->actorId(false);
        return toHostileStyle(surgical::classifyEnemyProjectile(psxId,actorId,damageTypeLabel(elem)));
    }
    void spawnThematicImpact(Vec3 at,Vec3 axis,HostileProjectileStyle style){
        if(thematicImpacts.size()>=24)thematicImpacts.erase(thematicImpacts.begin());
        thematicImpacts.push_back(ThematicImpactFx{at,iron::unit(axis,{0.f,0.f,1.f}),0.f,.44f,style});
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
    bool scoreAmbush=false, scoreTrap=false;
    float stride=0, enemyStride=0, exertionDelay=0;
    unsigned foot=0;
    std::array<unsigned,3> surfaceFoot{};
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
                else if(action=="stagger" || action=="open")replacement="enemy_stagger_open";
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
        if(soundIndex.contains(group) && soundIndex.at(group).contains(id) && soundIndex.at(group).at(id).contains(cue))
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
        if(run.isDouble()){
            // Native doppelganger anatomical anchors — zero legacy denizen-motion.bin dependency!
            const float lunge=seconds>=0?std::sin(std::clamp(float(seconds/.65),0.f,1.f)*iron::pi)*.24f:0.f;
            return hands::apply(pose,name=="weakpoint"?Vec3{0.f,1.34f,.18f}:Vec3{-.22f,1.16f,.30f+lunge});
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
    int receiveBlow(uint64_t contact,BodyPart region,bool counter,bool rangedBolt=false){
        const int livingNow=dungeon?activeLivingEnemyCount():1;
        if(surgicalEnabled && multiEnemyHitGrace>0.f && (livingNow>=2 || rangedBolt)){
            return 0;
        }
        const bool wasPoisoned=player.champion.poisoned();
        int absorbed=0;
        int loss=target->receive(contact,region,counter?"counter":"attack",Defence::Exposed,0,false,&absorbed);
        if(surgicalEnabled && player.champion.alive()){
            float mult=1.f;
            bool leadIsSwarmer=false;
            if(const auto* st=surgicalEncounter.slotState(0)){
                mult=std::max(.45f,st->attackDamageMultiplier());
                leadIsSwarmer=st->is_swarmer;
            }
            const bool isHeavyBoss=dungeon && (dungeon->mimic.active>=0 || dungeon->isDouble());
            // Real, unmistakable direct threat at every range while honoring limb-sever
            // mitigation AND honest armor softening (armor reduces up to ~42%, NEVER to 0!).
            // Low-volume dangerous ranged projectiles deal 16-22 HP unmitigated (rewarding dodge/cover/parry),
            // while multi-enemy swarm melee stays in the balanced 7-10 HP band and 1v1 melee stays crisp!
            const float baseRaw=rangedBolt?(isHeavyBoss?22.f:(leadIsSwarmer?17.f:19.f)):(leadIsSwarmer?10.f:(isHeavyBoss?24.f:19.f));
            const float maxRaw=rangedBolt?22.f:(leadIsSwarmer?10.f:26.f);
            const std::string dtype=(dungeon && balance.enemy(dungeon->actorId()).at("actions").contains(counter?"counter":"attack"))
                ?balance.enemy(dungeon->actorId()).at("actions").at(counter?"counter":"attack").at("damageType").get<std::string>()
                :std::string("physical");
            const int rawArmourDef=player.defence(region,dtype);
            const int cappedDef=std::clamp(rawArmourDef,0,42);
            const float desiredRaw=std::clamp(baseRaw*mult,leadIsSwarmer?7.f:(rangedBolt?7.f:9.f),maxRaw*std::max(.55f,mult));
            const int mitigatedTarget=leadIsSwarmer
                ?std::clamp(int(std::lround(desiredRaw*float(100-cappedDef)/100.f)),7,10)
                :std::max(5,int(std::lround(desiredRaw*float(100-cappedDef)/100.f)));
            const int ceilMax=leadIsSwarmer?10:std::max(mitigatedTarget,int(std::lround(maxRaw*std::max(.55f,mult))));
            const int scaled=std::clamp(loss>0?std::max(mitigatedTarget,int(std::lround(float(loss)*std::max(1.15f,mult*1.12f)))):mitigatedTarget,
                                        mitigatedTarget,ceilMax);
            const int diff=scaled-loss;
            if(diff>0){
                const int extra=std::min(player.champion.health.current,diff);
                player.champion.health.current-=extra;
                loss+=extra;
            }else if(diff<0){
                const int refund=std::min(player.champion.health.maximum-player.champion.health.current,-diff);
                player.champion.health.current+=refund;
                loss-=refund;
            }
            if(loss>0){
                if(livingNow>=2)multiEnemyHitGrace=std::max(multiEnemyHitGrace,.95f);
                else if(rangedBolt)multiEnemyHitGrace=std::max(multiEnemyHitGrace,.38f);
                surgicalBulletTime.onPlayerDamaged();
                flash(false,"melee_arc",motion.head.p-Vec3{0,.26f,0},motion.head.p-targetCenter());
                hint("HIT -"+std::to_string(loss)+" HP");
            }
        }
        // Tone down passive poison dominance: poison supplements direct combat
        // (capped to at most 2 brief ticks = 2 HP over ~8 s instead of 5 ticks / 20 s drain).
        if(player.champion.poisoned() && (!wasPoisoned || poisonPulsesCap<=0)){
            poisonPulsesCap=std::max(poisonPulsesCap,2);
        }
        if(loss>0)totalDirectDamageTaken+=loss;
        inv.abrade(inv.at(Place::Worn,int(region)),std::max(absorbed,loss>0 && player.defence(region,"physical")>0?2:0));
        return loss;
    }
    bool tryDropGroupLoot(int groupKey,Vec3 foot){
        if(!groupLootDropped.insert(groupKey).second)return false;
        ++totalGroupLootDrops;
        constexpr std::array spoils{"mercy_phial","suture_spool","salt_purse","incense_cone","armour_patchwork","sharpening_stone"};
        loot(supplyDrop(lootRoll(),spoils[lootRoll()%spoils.size()]),foot+Vec3{0,.22f,0});
        return true;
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
        const int key=dungeon->residentKey(other);
        if(!dungeon->cleared.insert(key).second)return;
        const Vec3 foot=other?*dungeon->partner:dungeon->denizen;
        tryDropGroupLoot(DungeonRun::woundRoom(key),foot);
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
    // Full physical rifle blocking span (buttstock -> receiver -> muzzle) usable 1H or 2H braced.
    std::optional<std::pair<Vec3,Vec3>> rifleGuardSegment(int hand)const{
        if(hand<0 || hand>1 || !hands[hand] || grip[hand].spin.winding || grip[hand].drag)return {};
        const auto key=player.weapon(hand);
        if(key.empty() || !grip[hand].spring.initialized())return {};
        const auto& w=profile(hand);
        const auto& contacts=w.at("contacts");
        const bool isRifle=Inventory::leverRifle(key) || w.value("family",std::string{})=="rifle" ||
            (inv.definition(key).twoHanded && contacts.contains("returnSocket"));
        if(!isRifle || !contacts.contains("returnSocket"))return {};
        const auto& spring=grip[hand].spring;
        const Vec3 buttLocal=contacts.contains("buttstock")
            ?vec(contacts.at("buttstock"))
            :(relic(key)?relic(key)->buttstockLocal():Vec3{0.f,-.02f,.26f});
        const Vec3 stock=spring.point(buttLocal);
        const Vec3 muzzle=spring.point(vec(contacts.at("returnSocket").at("center")));
        return std::make_pair(stock,muzzle);
    }
    std::optional<Vec3> alignedGuard(int hand,Vec3 contact,Vec3 axis)const{
        if(grip[hand].spin.winding || !hands[hand] || player.weapon(hand).empty() || !grip[hand].spring.initialized())return {};
        if(const auto seg=rifleGuardSegment(hand)){
            const auto& rules=profiles.at("actionSets").at("melee");
            const float radius=rules.at("guardContactRadiusM"),degrees=rules.at("guardToleranceDeg");
            const Vec3 stock=seg->first,muzzle=seg->second;
            if(melee::meetsGuard(contact,axis,stock,muzzle,std::max(radius,.24f),degrees))return muzzle-stock;
            return {};
        }
        if(!supportReady(hand))return {};
        const auto& w=profile(hand);
        const auto& contacts=w.at("contacts");
        const auto& spring=grip[hand].spring;
        const auto& rules=profiles.at("actionSets").at("melee");
        const float radius=rules.at("guardContactRadiusM"),degrees=rules.at("guardToleranceDeg");
        if(contacts.contains("guardSegment")){
            const auto& segment=contacts.at("guardSegment");
            const auto& flex=grip[hand].bladeFlex;
            const auto pt=[&](Vec3 local){return flex.ready?flex.point(local):spring.point(local);};
            const auto a=pt(vec(segment[0])),b=pt(vec(segment[1]));
            const auto stroke=w.at("technique").at("stroke").get_ref<const std::string&>();
            if(stroke=="edge" || stroke=="long_edge" || stroke=="point" || stroke=="long_point" || stroke=="hook"){
                const auto heel=(a+b)*.5f,tip=pt(vec(contacts.at("strikeFace").at("center")));
                if(melee::meetsGuard(contact,axis,heel,tip,radius,degrees))return tip-heel;
            }
            if(melee::meetsGuard(contact,axis,a,b,radius,degrees))return b-a;
            return {};
        }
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
    bool anyLivingCombatant()const{
        if(!dungeon || isSafeChamber(dungeon->layout.room()))return false;
        if(floorBoss.active && !floorBoss.defeated)return true;
        if(dungeon->inhabited && hasTarget() && target && target->health()>0)return true;
        if(dungeon->inhabited && dungeon->partner && partnerTarget && partnerTarget->health()>0)return true;
        const int curRoom=dungeon->layout.index();
        for(const auto& e:extraEnemies)
            if(e.roomIndex==curRoom && e.foe && e.foe->health()>0)return true;
        return false;
    }
    ArenaBounds enemyArenaBounds()const{
        ArenaBounds bounds{};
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
    // Compute true uncapped maximum horizontal + forward reach of a PSX enemy across
    // rest AND tell_strike (including f20 forward mesh extent!) so large enemies never enter FOV.
    float psxModelHorizontalReach(const RelicWeapon& model)const{
        if(auto it=psxMaxReachCache.find(&model);it!=psxMaxReachCache.end())return it->second;
        float maxHoriz=std::max(model.half.x,model.half.z);
        const std::array<float,5> sampleFrames{
            0.f,
            psxClipFrame(model,"tell_strike",0.f,"rest",0.f),
            psxClipFrame(model,"tell_strike",.5f,"rest",0.f),
            psxClipFrame(model,"tell_strike",.75f,"rest",0.f),
            psxClipFrame(model,"tell_strike",1.f,"rest",0.f)
        };
        RelicBatches dummy;
        for(float f:sampleFrames){
            dummy.clear();
            model.draw(
                dummy,f,
                [&](Vec3 p){
                    maxHoriz=std::max(maxHoriz,std::hypot(p.x,p.z));
                    return p;
                },
                [](Vec3,Vec3 n){return n;});
        }
        psxMaxReachCache.emplace(&model,maxHoriz);
        return maxHoriz;
    }
    float enemyHorizontalRadius(const RelicWeapon* model,float height)const{
        if(model){
            const float scale=psxScale(*model,height);
            return std::max(.35f,psxModelHorizontalReach(*model)*scale);
        }
        return .42f;
    }
    float enemyMinStandoff(bool closingForAttack,float enemyRadius)const{
        return (closingForAttack?.82f:1.18f)+std::min(enemyRadius,.36f);
    }
    // Place a living PSX enemy preserving 1:1 visual-to-hitbox alignment (only keeping torso out of face).
    void placePsxEnemy(const RelicWeapon& model,Vec3 foot,float yaw,float frame,float scale){
        Pose pose=psxPose(foot,yaw);
        const Vec3 toHead{motion.head.p.x-foot.x,0.f,motion.head.p.z-foot.z};
        const float headDist=length(toHead);
        if(headDist>.05f && headDist<.42f){
            const Vec3 fwdDir=toHead*(1.f/headDist);
            pose.p=pose.p-fwdDir*(.42f-headDist);
        }
        model.place(relicGeometry,pose,frame,scale);
    }
    double effectiveStaggerSeconds(int slot,double encounterStagger)const{
        if(encounterStagger>=0.)return encounterStagger;
        if(surgicalEnabled){
            if(const auto* st=surgicalEncounter.slotState(slot); st && st->stagger_timer_s>0.f)
                return double(std::clamp(st->stagger_timer_s/.55f,0.f,1.f));
        }
        return -1.;
    }
    // Hard post-step radial standoff invariant against the player's live tracked head XZ.
    // Guarantees no living enemy ever pushes into or fills the player's FOV, even when
    // backing into narrow corridor walls or when the player steps forward physically.
    void enforceEnemyStandoff(Vec3& foot,float& yaw,Vec3 headWorld,float minDist,
                              std::span<const Vec3> otherLiving){
        if(!dungeon)return;
        const auto& room=dungeon->layout.room();
        auto dist2D=[&](Vec3 p){return std::hypot(p.x-headWorld.x,p.z-headWorld.z);};
        const float curDist=dist2D(foot);
        if(curDist>=minDist-1e-3f)return;

        Vec3 away=curDist>.02f
            ?Vec3{(foot.x-headWorld.x)/curDist,0,(foot.z-headWorld.z)/curDist}
            :Vec3{std::sin(yaw+iron::pi),0,std::cos(yaw+iron::pi)};
        if(length(away)<.5f)away={0,0,-1};

        auto minSep=[&](Vec3 p){
            float s=10.f;
            for(const Vec3& o:otherLiving)s=std::min(s,std::hypot(p.x-o.x,p.z-o.z));
            return s;
        };

        Vec3 best=foot;
        float bestDist=curDist;
        float bestScore=-1e9f;
        bool foundValid=false;

        auto evaluate=[&](Vec3 cand,float anglePenalty){
            cand.y=room.height(cand.x,cand.z);
            const float d=dist2D(cand);
            const bool ok=d>=minDist-1e-3f;
            const float sep=std::min(.85f,minSep(cand));
            const bool los=room.lineOfSight(headWorld,cand+Vec3{0,.95f,0});
            if(ok){
                const float score=(los?3.f:0.f)+sep-anglePenalty*.45f-std::abs(d-minDist)*.25f;
                if(!foundValid || score>bestScore){
                    foundValid=true;bestScore=score;best=cand;bestDist=d;
                }
            }else if(!foundValid && d>bestDist+.001f){
                bestDist=d;best=cand;
            }
        };

        {
            const Vec3 goal{headWorld.x+away.x*(minDist+.04f),foot.y,headWorld.z+away.z*(minDist+.04f)};
            evaluate(room.walk(foot,goal),0.f);
        }
        if(!foundValid){
            constexpr std::array<float,13> angles{0.f,.35f,-.35f,.75f,-.75f,1.20f,-1.20f,1.65f,-1.65f,2.15f,-2.15f,2.70f,-2.70f};
            for(float r:{minDist+.04f,minDist+.45f,minDist+.90f,minDist+1.40f}){
                for(float a:angles){
                    const float ca=std::cos(a),sa=std::sin(a);
                    const Vec3 dir{away.x*ca-away.z*sa,0,away.x*sa+away.z*ca};
                    const Vec3 target{headWorld.x+dir.x*r,foot.y,headWorld.z+dir.z*r};
                    evaluate(room.walk(foot,target),std::abs(a));
                    evaluate(room.closest(target),std::abs(a)+.25f);
                }
                if(foundValid)break;
            }
        }
        // Corridor-aware fallback: sample subdivided corridor path legs and floor rects so a tight
        // corridor behind the enemy shifts it laterally/down the corridor away from the player.
        if(!foundValid){
            for(size_t i=0;i<room.path.size();++i){
                evaluate(room.closest(room.path[i]),1.8f);
                if(i>0){
                    const Vec3 a=room.path[i-1],b=room.path[i];
                    const float segLen=std::hypot(b.x-a.x,b.z-a.z);
                    const int steps=std::clamp(int(std::ceil(segLen/.25f)),1,24);
                    for(int s=1;s<steps;++s){
                        const float t=float(s)/float(steps);
                        evaluate(room.closest(a*(1.f-t)+b*t),1.8f);
                    }
                }
            }
            for(const auto& fl:room.floors){
                for(float fx:{.05f,.50f,.95f})for(float fz:{.05f,.50f,.95f}){
                    const float px=fl.minX+fx*(fl.maxX-fl.minX);
                    const float pz=fl.minZ+fz*(fl.maxZ-fl.minZ);
                    evaluate(room.closest({px,fl.height(px,pz),pz}),2.0f);
                }
            }
            for(const auto& sec:room.sectors){
                for(const Vec3& c:sec.corners)evaluate(room.closest(c),2.1f);
            }
        }

        foot=best;
        foot.y=room.height(foot.x,foot.z);
        yaw=std::atan2(headWorld.x-foot.x,headWorld.z-foot.z);
    }
    // Free-navigation interior steering for living enemies:
    // - Flanking ring (2.4-3.2 m, clamped cleanly inside room bounds) while non-attacking
    // - Active sweep-in from flanking distance into close combat range (enemyMinStandoff(true))
    //   when preparing/executing an oncoming melee attack
    // - Hold close in front of the player while Staggered in pain for combo follow-ups
    // - Smooth brisk retreat back out to flanking/circling distance (2.4-3.2 m) after combo/switch
    bool steerArenaEnemy(Vec3& foot,float& yaw,float& gait,float& orbitSign,
                         Vec3 playerPos,bool closingForAttack,float dt,float phaseOffset,
                         std::span<const Vec3> otherLiving,float enemyRadius=.38f,
                         EnemyChoreo choreo=EnemyChoreo::Flanking){
        if(!dungeon || dt<=0.f)return false;
        const auto& room=dungeon->layout.room();
        const auto arena=enemyArenaBounds();
        const Vec3 fromPlayer{foot.x-playerPos.x,0,foot.z-playerPos.z};
        const float dist=length(fromPlayer);
        const Vec3 outPlayer=dist>.05f?fromPlayer*(1.f/dist):Vec3{orbitSign,0,0};
        const Vec3 tangent{-outPlayer.z*orbitSign,0,outPlayer.x*orbitSign};

        // Inset interior repulsion so enemies steer cleanly away from room walls & corners
        Vec3 wallPush{};
        Vec3 interiorCenter{foot.x,0,foot.z};
        if(arena.valid){
            const float cx=(arena.minX+arena.maxX)*.5f;
            const float cz=(arena.minZ+arena.maxZ)*.5f;
            interiorCenter={cx,0,cz};
            const float insetX=std::min(.60f,(arena.maxX-arena.minX)*.26f);
            const float insetZ=std::min(.60f,(arena.maxZ-arena.minZ)*.26f);
            const float loX=arena.minX+insetX,hiX=arena.maxX-insetX;
            const float loZ=arena.minZ+insetZ,hiZ=arena.maxZ-insetZ;
            if(foot.x<loX)wallPush.x+=(loX-foot.x)*2.4f;
            else if(foot.x>hiX)wallPush.x-=(foot.x-hiX)*2.4f;
            if(foot.z<loZ)wallPush.z+=(loZ-foot.z)*2.4f;
            else if(foot.z>hiZ)wallPush.z-=(foot.z-hiZ)*2.4f;
        }
        // Short ray probes in 4 cardinal directions to steer away from local wall alcoves/pillars
        constexpr std::array<Vec3,4> probes{{{1,0,0},{-1,0,0},{0,0,1},{0,0,-1}}};
        const Vec3 probeOrigin{foot.x,foot.y+.45f,foot.z};
        for(const Vec3& dir:probes){
            const float clear=room.traversableFraction(probeOrigin,probeOrigin+dir*.55f);
            if(clear<.90f)wallPush=wallPush-dir*((.90f-clear)*1.8f);
        }
        // Gentle separation from other living enemies so they fan out cleanly
        Vec3 sepPush{};
        for(const Vec3& other:otherLiving){
            const Vec3 away{foot.x-other.x,0,foot.z-other.z};
            const float d=length(away);
            if(d>.02f && d<1.05f)sepPush=sepPush+away*((1.05f-d)/(d*1.05f));
        }

        const float kMinLunge=enemyMinStandoff(true,enemyRadius);
        const float kAttackTarget=kMinLunge+.10f;
        const float kMinStandoff=enemyMinStandoff(false,enemyRadius);
        const float kFlankMin=std::max(kMinStandoff+.06f,2.40f);
        const float kFlankMax=std::max(kFlankMin+.55f,3.15f);
        const float kFlankDesired=std::clamp(2.62f+.22f*std::sin(float(worldAnimTime)*.95f+phaseOffset),kFlankMin,kFlankMax);
        Vec3 moveDir{};
        float speed=.60f;
        if(choreo==EnemyChoreo::Staggered){
            if(dist<kMinLunge){
                moveDir=iron::unit(outPlayer*1.7f+wallPush*.5f,outPlayer);
                speed=1.45f;
            }else{
                gait=0.f;
                yaw=std::atan2(playerPos.x-foot.x,playerPos.z-foot.z);
                return false;
            }
        }else if(choreo==EnemyChoreo::Retreating){
            // Smoothly retreat back out to flanking/circling distance (2.4-3.2 m)
            moveDir=iron::unit(outPlayer*1.85f+tangent*.30f+wallPush*1.10f+sepPush*.45f,outPlayer);
            speed=1.85f;
        }else if(closingForAttack || choreo==EnemyChoreo::SweepingIn){
            const float targetRange=closingForAttack?kAttackTarget:(kMinStandoff+.01f);
            const float minRange=closingForAttack?kMinLunge:kMinStandoff;
            const float deadband=closingForAttack?.08f:.02f;
            if(dist<minRange){
                moveDir=iron::unit(outPlayer*1.7f+wallPush*.5f,outPlayer);
                speed=1.45f;
            }else if(dist>targetRange+deadband){
                moveDir=iron::unit(outPlayer*-1.55f+tangent*.22f+wallPush*.45f+sepPush*.25f,outPlayer*-1.f);
                speed=closingForAttack?3.20f:1.65f;
            }else{
                // Hold clean close combat range with subtle combat footwork
                const float corr=(targetRange-dist)*2.0f;
                moveDir=iron::unit(outPlayer*corr+tangent*.45f+wallPush*.6f,tangent);
                speed=.34f;
            }
        }else{
            // Flanking / circling ring (2.4-3.2 m)
            if(dist<kMinStandoff){
                moveDir=iron::unit(outPlayer*1.75f+tangent*.35f+wallPush*.95f+sepPush*.45f,outPlayer);
                speed=1.35f;
            }else if(dist<kFlankMin){
                moveDir=iron::unit(outPlayer*.95f+tangent*.75f+wallPush*1.35f+sepPush*.60f,outPlayer);
                speed=.68f;
            }else if(dist>kFlankMax){
                moveDir=iron::unit(outPlayer*-1.15f+tangent*.45f+wallPush*1.20f+sepPush*.55f,outPlayer*-1.f);
                speed=.80f;
            }else{
                const float radialPull=std::clamp((kFlankDesired-dist)*1.4f,-.70f,.75f);
                moveDir=iron::unit(tangent*.85f+outPlayer*radialPull+wallPush*1.35f+sepPush*.65f,tangent);
                speed=.58f;
            }
        }

        const Vec3 previous=foot;
        const Vec3 losEye{playerPos.x,playerPos.y-.28f,playerPos.z};
        const bool hadLos=room.lineOfSight(losEye,previous+Vec3{0,.90f,0});
        const float intended=dt*speed;
        const float minAllowed=closingForAttack?kMinLunge:kMinStandoff;
        Vec3 candidate=room.walk(previous,previous+moveDir*intended);
        if(arena.valid && dist>=minAllowed)candidate=room.walk(previous,arena.clamp(candidate,.35f));
        candidate.y=room.height(candidate.x,candidate.z);
        float moved=std::hypot(candidate.x-previous.x,candidate.z-previous.z);

        // Anti-stuck & LOS recovery: if clipped against an edge/corner or stepping behind
        // a pillar out of player view, flip orbit direction and steer cleanly into the open interior.
        if((intended>.004f && moved<intended*.30f) ||
           (hadLos && !room.lineOfSight(losEye,candidate+Vec3{0,.90f,0}))){
            orbitSign=-orbitSign;
            const Vec3 toInterior=iron::unit(Vec3{interiorCenter.x-previous.x,0,interiorCenter.z-previous.z}+wallPush,
                                             Vec3{-outPlayer.z*orbitSign,0,outPlayer.x*orbitSign});
            candidate=room.walk(previous,previous+toInterior*intended);
            if(arena.valid && dist>=minAllowed)candidate=room.walk(previous,arena.clamp(candidate,.35f));
            candidate.y=room.height(candidate.x,candidate.z);
            moved=std::hypot(candidate.x-previous.x,candidate.z-previous.z);
        }

        const float candDist=std::hypot(candidate.x-playerPos.x,candidate.z-playerPos.z);
        const bool respectsRange=(candDist>=minAllowed || candDist>=dist-.001f);
        if(moved>.0005f && respectsRange){
            foot=candidate;
            gait=std::clamp(moved/std::max(.0001f,intended),0.f,1.f);
            yaw=std::atan2(playerPos.x-foot.x,playerPos.z-foot.z);
            return true;
        }
        yaw=std::atan2(playerPos.x-foot.x,playerPos.z-foot.z);
        return false;
    }
    // Authored PSX MD3 gibbing -> corpse playback with darkened inert tint and
    // post-combat black ash charring/shrinking. Always routes through RelicWeapon::draw()
    // so relicGeometry.meshes and relicGeometry.normals stay 100% 1:1 in sync.
    void placePsxCorpse(const RelicWeapon& model,Vec3 foot,float yaw,float scale,
                        float deathTime,float evapProgress=0.f){
        if(evapProgress>=1.f)return;
        const float evap=std::clamp(evapProgress,0.f,1.f);
        const float evapEase=evap*evap*(3.f-2.f*evap);
        const float frame=psxFrame(model,4,-1.,-1.,false,0.f,false,std::max(0.f,deathTime));
        const float gibT=std::clamp(deathTime/kCorpseGibDuration,0.f,1.f);
        const float darken=gibT*gibT*(3.f-2.f*gibT);
        // Darkened inert corpse tint once dead, progressively charring to charcoal-black during evaporation.
        const Vec3 corpseTint{
            1.f-.48f*darken,
            1.f-.54f*darken,
            1.f-.56f*darken
        };
        const Vec3 charTint{.06f,.055f,.05f};
        const Vec3 tint{
            corpseTint.x+(charTint.x-corpseTint.x)*evapEase,
            corpseTint.y+(charTint.y-corpseTint.y)*evapEase,
            corpseTint.z+(charTint.z-corpseTint.z)*evapEase
        };
        const float scaleXZ=scale*(1.f-.55f*evapEase);
        const float scaleY=scale*std::max(.04f,1.f-.92f*evapEase);
        const float sinkY=-.10f*evapEase;
        const float floorY=dungeon?dungeon->layout.room().height(foot.x,foot.z):foot.y;
        Pose pose=psxPose(foot,yaw);
        if(!psxHasClip(model,"gibbing")){
            // Graceful fallback if a legacy 36-frame model without gibbing/corpse clips is loaded.
            pose.q=iron::compose(pose.q,hands::axisAngle(Vec3{1,0,0},1.45f*darken));
            pose.p.y+=.06f*darken;
        }
        pose.p.y+=sinkY;
        model.draw(
            relicGeometry,frame,
            [&](Vec3 p){
                Vec3 scaled{p.x*scaleXZ,p.y*scaleY,p.z*scaleXZ};
                Vec3 wp=hands::apply(pose,scaled);
                wp.y=std::max(floorY-.06f,wp.y);
                return wp;
            },
            [&](Vec3,Vec3 n){return iron::unit(rotate(pose.q,n),{0,1,0});},
            false,tint);
    }
    void triggerCorpseEvaporation(){
        if(dungeon && dungeon->inhabited && target && target->health()<=0 && !leadEvaporated)
            leadEvaporating=true;
        if(dungeon && dungeon->partner && partnerTarget && partnerTarget->health()<=0 && !partnerEvaporated)
            partnerEvaporating=true;
        for(auto& e:extraEnemies){
            if(e.foe && e.foe->health()<=0 && !e.evaporated)e.evaporating=true;
        }
    }
    surgical::LanternState activeLanternState()const{
        bool litPlain=false;
        for(int h=0;h<2;++h){
            const auto id=inv.at(Place::Hand,h);
            if(!id)continue;
            const auto& item=inv.items().at(id);
            if(item.key!="pilgrim_lantern")continue;
            const bool burning=dungeon?dungeon->burning[h]:practiceBurning[h];
            if(burning){
                if(item.incensed)return surgical::LanternState::LitIncense;
                litPlain=true;
            }
        }
        if(const auto hook=inv.at(Place::LanternHook,0)){
            const auto& item=inv.items().at(hook);
            if(item.key=="pilgrim_lantern" && mountedLampLit){
                if(item.incensed)return surgical::LanternState::LitIncense;
                litPlain=true;
            }
        }
        return litPlain?surgical::LanternState::LitPlain:surgical::LanternState::Unlit;
    }
    bool isCurrentRoomDark()const{
        if(!dungeon)return false;
        const auto& r=dungeon->layout.room();
        return ControlsScene::roomLightScaleFor(dungeon->seed,r.index,r.outdoors)<=.10f;
    }
    // Exact analytic vaulted ceiling height matching dungeon_art.hpp (`spring + rise * sqrt(depth)`).
    static float roomCeilingYAt(const dungeon::DungeonRoom& room,float x,float z){
        float hiY=0.f;
        bool any=false;
        for(const auto& f:room.floors){
            const float fy=std::max({f.height(f.minX,f.minZ),f.height(f.maxX,f.minZ),
                                     f.height(f.maxX,f.maxZ),f.height(f.minX,f.maxZ)});
            hiY=any?std::max(hiY,fy):fy;
            any=true;
        }
        if(room.spiralStair){hiY=any?std::max(hiY,room.spiralStair->highY):room.spiralStair->highY;any=true;}
        if(room.slopedRamp){hiY=any?std::max(hiY,room.slopedRamp->highY):room.slopedRamp->highY;any=true;}
        if(room.dropLedge){hiY=any?std::max(hiY,room.dropLedge->highY):room.dropLedge->highY;any=true;}
        if(room.obstacle.kind==dungeon::BodyMove::Ladder){hiY=any?std::max(hiY,room.obstacle.rise):room.obstacle.rise;any=true;}
        const float spring=std::max(hiY,room.carrier?room.carrier->highY+.45f:hiY)+2.32f;
        const float rise=std::clamp(room.halfWidth*.84f,.24f,.70f);
        float distance2=room.halfWidth*room.halfWidth;
        for(const auto& edge:room.edges){
            const float dx=edge.b.x-edge.a.x,dz=edge.b.z-edge.a.z;
            const float t=std::clamp(((x-edge.a.x)*dx+(z-edge.a.z)*dz)/std::max(dx*dx+dz*dz,1e-10f),0.f,1.f);
            const float ex=x-(edge.a.x+dx*t),ez=z-(edge.a.z+dz*t);
            distance2=std::min(distance2,ex*ex+ez*ez);
        }
        const float depth=room.halfWidth>1e-4f?std::sqrt(distance2)/room.halfWidth:0.f;
        return spring+rise*std::sqrt(std::clamp(depth,0.f,1.f));
    }
    // Strict anti-clipping collision: keeps every enemy strictly inside walkable room
    // floor space (`room.walk` / `traversable`) with enemy-radius clearance from walls,
    // pillars, and doorway jambs.
    Vec3 clampEnemyToRoom(const dungeon::DungeonRoom& room,Vec3 from,Vec3 desired,float radius=.34f)const{
        const float maxSafe=std::max(.34f,room.halfWidth-.24f);
        const float margin=std::clamp(radius,.34f,std::min(.56f,maxSafe));
        Vec3 safeFrom=room.walkable(from)?from:room.closest(from);
        Vec3 p=room.walk(safeFrom,desired);
        // Push away from any solid wall edge within enemy radius margin
        for(int iter=0;iter<2;++iter){
            Vec3 push{};
            for(const auto& e:room.edges){
                const Vec3 ab{e.b.x-e.a.x,0.f,e.b.z-e.a.z};
                const float len2=iron::dot(ab,ab);
                if(len2<1e-6f)continue;
                const float t=std::clamp(iron::dot(Vec3{p.x-e.a.x,0.f,p.z-e.a.z},ab)/len2,0.f,1.f);
                const Vec3 q{e.a.x+ab.x*t,0.f,e.a.z+ab.z*t};
                const Vec3 diff{p.x-q.x,0.f,p.z-q.z};
                const float d=std::hypot(diff.x,diff.z);
                if(d<margin){
                    const Vec3 perp=iron::unit(Vec3{-ab.z,0.f,ab.x},{1.f,0.f,0.f});
                    Vec3 n=(d>1e-4f)?(diff*(1.f/d)):perp;
                    push=push+n*(margin-d+.01f);
                }
            }
            // Also probe 8 horizontal rays via traversableFraction to catch pillar/alcove corners
            constexpr std::array<Vec3,8> dirs{{
                {1,0,0},{-1,0,0},{0,0,1},{0,0,-1},
                {.7071f,0,.7071f},{-.7071f,0,.7071f},{.7071f,0,-.7071f},{-.7071f,0,-.7071f}
            }};
            for(const Vec3& d:dirs){
                const float frac=room.traversableFraction(p,p+d*margin);
                if(frac<.99f){
                    push=push-d*((1.f-frac)*margin*.55f);
                }
            }
            const float pushLen=std::hypot(push.x,push.z);
            if(pushLen<1e-4f)break;
            const float clampedPush=std::min(pushLen,margin);
            const Vec3 next=room.walk(p,p+push*(clampedPush/pushLen));
            if(room.walkable(next))p=next;
        }
        if(!room.walkable(p))p=room.closest(p);
        p.y=room.height(p.x,p.z);
        return p;
    }
    int activeLivingEnemyCount()const{
        if(!dungeon)return 0;
        const auto& curRoom=dungeon->layout.room();
        if(isSafeChamber(curRoom))return 0;
        int count=0;
        if(floorBoss.active && !floorBoss.defeated)++count;
        if(dungeon->enemyPresent() && target && target->health()>0)++count;
        if(dungeon->partner && partnerTarget && partnerTarget->health()>0)++count;
        for(const auto& e:extraEnemies)
            if(e.roomIndex==curRoom.index && e.foe && e.foe->health()>0)++count;
        return count;
    }
    int liveSwarmEnemyCount()const{
        if(!dungeon)return 0;
        const auto& run=*dungeon;
        const auto& curRoom=run.layout.room();
        if(isSafeChamber(curRoom))return 0;
        int count=0;
        if(run.enemyPresent() && target && target->health()>0){
            const std::string leadPsx=psxEnemyId(run.residentKey(false),0);
            const std::string leadCheck=leadPsx.empty()?std::string(run.actorId(false)):leadPsx;
            if(surgical::isWeakSwarmSpecies(leadCheck))++count;
        }
        for(const auto& e:extraEnemies)
            if(e.roomIndex==curRoom.index && e.isSwarm && e.foe && e.foe->health()>0)++count;
        return count;
    }
    void cancelSwarmState(bool clearBanner=true){
        swarmActive=false;
        swarmRoom=-1;
        swarmSpecies.clear();
        swarmReinforceTimer=0.f;
        swarmWavesSpawned=0;
        if(clearBanner && useMessage=="SWARM REINFORCEMENTS"){
            useMessage.clear();
            messageTime=0.f;
        }
    }
    void saveCurrentAnatomy(int roomOverride=-1,int leadKeyOverride=-1,int partnerKeyOverride=-1){
        if(!dungeon)return;
        auto& run=*dungeon;
        const int curRoom=roomOverride>=0?roomOverride:run.layout.index();
        const int k0=leadKeyOverride>=0?leadKeyOverride:run.residentKey(false);
        const int k1=partnerKeyOverride>=0?partnerKeyOverride:run.residentKey(true);
        auto canPersistWound=[&](int key,int hp){
            if(run.mimic.active>=0)return false;
            const int loc=DungeonRun::woundRoom(key);
            if(!dungeon::DungeonLayout::residentRoom(loc) && !run.awakenedMirrors.contains(key))return false;
            if(hp<=0 && !run.cleared.contains(key))return false;
            return true;
        };
        auto saveWoundAt=[&](int key,const Encounter& foe,Vec3 foot,float yaw){
            auto& wound=run.wounds[key];
            wound.health=foe.health();wound.x=foot.x;wound.z=foot.z;wound.yaw=yaw;
            if(injuryStage(wound.health,foe.maximumHealth())>=3 && !wound.severedAt)
                wound.severedAt=Pose{foot,iron::angles(yaw)};
        };
        if(run.inhabited && target){
            if(const auto* s0=surgicalEncounter.slotState(0))savedAnatomy[k0]=*s0;
            if(canPersistWound(k0,target->health()) &&
               (target->health()<target->maximumHealth() || run.wounds.contains(k0)))
                saveWoundAt(k0,*target,run.denizen,run.enemyYaw);
        }
        if(run.inhabited && run.partner && partnerTarget){
            if(const auto* s1=surgicalEncounter.slotState(1))savedAnatomy[k1]=*s1;
            if(canPersistWound(k1,partnerTarget->health()) &&
               (partnerTarget->health()<partnerTarget->maximumHealth() || run.wounds.contains(k1)))
                saveWoundAt(k1,*partnerTarget,*run.partner,run.partnerYaw);
        }
        for(size_t i=0;i<extraEnemies.size();++i){
            auto& e=extraEnemies[i];
            if(const auto* st=surgicalEncounter.slotState(2+int(i)))e.anatomy=*st;
            if(e.isPursuer && e.originKey>=0){
                savedAnatomy[e.originKey]=e.anatomy;
                const int loc=DungeonRun::woundRoom(e.originKey);
                const bool validWoundKey=dungeon::DungeonLayout::residentRoom(loc) || run.awakenedMirrors.contains(e.originKey);
                if(e.foe && validWoundKey && (e.foe->health()<e.foe->maximumHealth() || run.wounds.contains(e.originKey))){
                    const int maxSpeciesHp=balance.enemy(run.awakenedMirrors.contains(e.originKey)?"warden":dungeonDenizen(run.speciesAt(e.originKey))).at("health").get<int>();
                    auto& w=run.wounds[e.originKey];
                    w.health=std::clamp(e.foe->health(),0,maxSpeciesHp);
                    // Only write foot coordinates into the pursuer's home-room wound when
                    // the pursuer is actually inside its home room (never warp across rooms!).
                    if(loc==curRoom){w.x=e.foot.x;w.z=e.foot.z;w.yaw=e.yaw;}
                    if(w.health<=0)run.cleared.insert(e.originKey);
                }
            }
        }
    }
    struct VerifiedWallAnchor {
        Vec3 wallPoint{};
        Vec3 inwardNormal{0.f,0.f,1.f};
        Vec3 tangent{1.f,0.f,0.f};
        float distM=0.f;
        float edgeLenM=0.f;
    };
    static bool pointNearAnyGate(const dungeon::DungeonRoom& room,Vec3 p,float extraClearance=.55f){
        auto nearGate=[&](const dungeon::Gate& g){
            if(g.destination<0)return false;
            return std::hypot(p.x-g.center.x,p.z-g.center.z)<=g.halfWidth+extraClearance;
        };
        if(nearGate(room.entry) || nearGate(room.exit))return true;
        if(room.branch && nearGate(*room.branch))return true;
        if(room.crossroad && nearGate(*room.crossroad))return true;
        return false;
    }
    std::optional<VerifiedWallAnchor> findVerifiedSolidWall(const dungeon::DungeonRoom& room,Vec3 pos,
                                                            float maxDistM=.55f)const{
        if(room.outdoors || room.edges.empty())return std::nullopt;
        const float floorY=room.height(pos.x,pos.z);
        const float ceilY=roomCeilingYAt(room,pos.x,pos.z);
        if(ceilY<floorY+1.85f)return std::nullopt;
        Vec3 wallPt{},inward{};
        const bool ok=dungeon
            ?dungeon->solidWallSurface(pos,wallPt,inward,maxDistM,.50f,.95f)
            :room.solidWallSurface(pos,wallPt,inward,maxDistM,.50f,.95f);
        if(!ok)return std::nullopt;
        inward=iron::unit({inward.x,0.f,inward.z},{0.f,0.f,1.f});
        const Vec3 tan=iron::unit({inward.z,0.f,-inward.x},{1.f,0.f,0.f});
        const float d=std::hypot(pos.x-wallPt.x,pos.z-wallPt.z);
        return VerifiedWallAnchor{Vec3{wallPt.x,floorY,wallPt.z},inward,tan,d,1.5f};
    }
    bool anchorCrawlerToVerifiedWall(const dungeon::DungeonRoom& room,Vec3& foot,float& yaw,
                                     surgical::AnatomyState& st,Vec3 lookAtWorld,float searchDistM=2.25f)const{
        if(room.outdoors || st.legs_crippled || st.bell_shattered)return false;
        auto wall=findVerifiedSolidWall(room,foot,searchDistM);
        if(!wall){
            for(const auto& pt:room.path){
                if(std::hypot(pt.x-foot.x,pt.z-foot.z)>2.8f)continue;
                wall=findVerifiedSolidWall(room,pt,searchDistM);
                if(wall)break;
            }
        }
        if(!wall)return false;
        // Seat foot strictly inside walkable floor flush against the verified solid masonry wall
        Vec3 snapped=wall->wallPoint+wall->inwardNormal*.18f;
        if(!room.walkable(snapped))snapped=wall->wallPoint+wall->inwardNormal*.26f;
        if(!room.walkable(snapped))return false;
        snapped.y=room.height(snapped.x,snapped.z);
        const float ceilY=roomCeilingYAt(room,snapped.x,snapped.z);
        const float elev=std::clamp(1.22f,.72f,std::max(.72f,ceilY-snapped.y-.65f));
        // Face along wall tangent toward the player so the solid wall sits cleanly on local left/right
        const Vec3 toLook{lookAtWorld.x-snapped.x,0.f,lookAtWorld.z-snapped.z};
        const Vec3 along=(iron::dot(toLook,wall->tangent)>=0.f)?wall->tangent:(wall->tangent*-1.f);
        const float wallYaw=std::atan2(along.x,along.z);
        foot=snapped;
        yaw=wallYaw;
        st.foot=snapped;
        st.facing_yaw=wallYaw;
        st.startCrawl(surgical::CrawlSurface::LeftWall,elev,snapped.y);
        const Vec3 upLeft=iron::rotate(st.orientation(),Vec3{0.f,1.f,0.f});
        if(iron::dot(upLeft,wall->inwardNormal)<0.f){
            st.startCrawl(surgical::CrawlSurface::RightWall,elev,snapped.y);
        }
        // Verify torso extends INWARD into walkable room space, never into solid masonry!
        const Vec3 torsoProbe=snapped+iron::rotate(st.orientation(),Vec3{0.f,st.height_m*.45f,0.f});
        if(!room.walkable({torsoProbe.x,snapped.y,torsoProbe.z})){
            st.groundToFloor(snapped.y);
            return false;
        }
        st.crawl_wall_point=wall->wallPoint;
        st.crawl_wall_normal=wall->inwardNormal;
        st.crawl_has_wall_anchor=true;
        return true;
    }
    bool validateCrawlerSurface(const dungeon::DungeonRoom& room,Vec3& foot,float& yaw,
                                surgical::AnatomyState& st,float maxWallDistM=.46f)const{
        if(!st.isWallOrCeilingCrawling())return true;
        const float floorY=room.height(foot.x,foot.z);
        if(room.outdoors || st.legs_crippled || st.bell_shattered || !room.walkable(foot)){
            st.groundToFloor(floorY);
            foot.y=floorY;
            return false;
        }
        if(st.crawl_surface==surgical::CrawlSurface::Ceiling){
            const float ceilY=roomCeilingYAt(room,foot.x,foot.z);
            if(ceilY<floorY+1.90f){
                st.groundToFloor(floorY);
                foot.y=floorY;
                return false;
            }
            st.crawl_floor_y=floorY;
            st.crawl_elevation_m=std::max(.5f,ceilY-floorY);
            st.foot={foot.x,ceilY,foot.z};
            st.crawl_has_wall_anchor=true;
            return true;
        }
        // LeftWall / RightWall MUST remain tightly anchored to a verified solid non-gate masonry wall!
        // `findVerifiedSolidWall` delegates to `dungeon->solidWallSurface(...)`, which excludes
        // outdoor parapets, doorways/gates, windows, vistas, carrier shafts, and wall ends.
        const auto wall=findVerifiedSolidWall(room,foot,maxWallDistM);
        if(!wall){
            st.groundToFloor(floorY);
            foot.y=floorY;
            return false;
        }
        // Keep foot hugged cleanly to the masonry surface and torso facing inward
        Vec3 hugged=wall->wallPoint+wall->inwardNormal*.18f;
        if(!room.walkable(hugged))hugged=wall->wallPoint+wall->inwardNormal*.26f;
        if(room.walkable(hugged)){
            hugged.y=room.height(hugged.x,hugged.z);
            foot=hugged;
        }
        const Vec3 curFwd{std::sin(yaw),0.f,std::cos(yaw)};
        const Vec3 along=(iron::dot(curFwd,wall->tangent)>=0.f)?wall->tangent:(wall->tangent*-1.f);
        yaw=std::atan2(along.x,along.z);
        st.facing_yaw=yaw;
        const float ceilY=roomCeilingYAt(room,foot.x,foot.z);
        const float elev=std::clamp(st.crawl_elevation_m,.72f,std::max(.72f,ceilY-foot.y-.65f));
        st.startCrawl(surgical::CrawlSurface::LeftWall,elev,foot.y);
        if(iron::dot(iron::rotate(st.orientation(),Vec3{0.f,1.f,0.f}),wall->inwardNormal)<0.f){
            st.startCrawl(surgical::CrawlSurface::RightWall,elev,foot.y);
        }
        st.foot={foot.x,foot.y+elev,foot.z};
        st.crawl_wall_point=wall->wallPoint;
        st.crawl_wall_normal=wall->inwardNormal;
        st.crawl_has_wall_anchor=true;
        return true;
    }
    bool physicalVrDodgeCleared(Vec3 attackerPos,Vec3 startHeadWorld,float startStageEyeY)const{
        const Vec3 toAttacker=iron::unit({attackerPos.x-startHeadWorld.x,0.f,attackerPos.z-startHeadWorld.z},{0.f,0.f,-1.f});
        const Vec3 side{-toAttacker.z,0.f,toAttacker.x};
        const Vec3 headDelta{motion.head.p.x-startHeadWorld.x,0.f,motion.head.p.z-startHeadWorld.z};
        const float lateralShift=std::abs(iron::dot(headDelta,side));
        const float backstepShift=std::max(0.f,-iron::dot(headDelta,toAttacker));
        const float duckShift=std::max(0.f,startStageEyeY-previousStageHead.y);
        return lateralShift>=.22f || duckShift>=.22f || backstepShift>=.36f;
    }
    void refreshActiveMeleeToken(){
        if(activeMeleeAttackerSlot<0)return;
        if(activeMeleeAttackerSlot==0){
            if(!dungeon || !dungeon->enemyPresent() || !target || target->health()<=0 || dungeon->attack.seconds<0){
                activeMeleeAttackerSlot=-1;
            }
            return;
        }
        const int ei=activeMeleeAttackerSlot-2;
        if(ei<0 || size_t(ei)>=extraEnemies.size() || !extraEnemies[size_t(ei)].foe ||
           extraEnemies[size_t(ei)].foe->health()<=0 || extraEnemies[size_t(ei)].windupTimer<0.f){
            activeMeleeAttackerSlot=-1;
        }
    }
    bool canClaimMeleeToken(int slot)const{
        if(!surgicalEnabled || activeLivingEnemyCount()<=1)return true;
        if(activeMeleeAttackerSlot==slot)return true;
        if(activeMeleeAttackerSlot>=0)return false;
        return attackTokenCooldown<=0.f;
    }
    void claimMeleeToken(int slot){
        if(!surgicalEnabled || activeLivingEnemyCount()<=1)return;
        activeMeleeAttackerSlot=slot;
    }
    void releaseMeleeToken(int slot,bool strikeCompleted){
        if(activeMeleeAttackerSlot==slot)activeMeleeAttackerSlot=-1;
        if(surgicalEnabled && strikeCompleted && activeLivingEnemyCount()>=2){
            attackTokenCooldown=std::max(attackTokenCooldown,.95f);
            lastAttackTokenSlot=slot;
        }
    }
    void refreshActiveRangedToken(){
        if(activeRangedShooterSlot==-1)return;
        if(activeRangedShooterSlot==0){
            if(!dungeon || !dungeon->enemyPresent() || !target || target->health()<=0 || dungeon->attack.seconds<0){
                activeRangedShooterSlot=-1;
            }
            return;
        }
        if(activeRangedShooterSlot<=-100){
            const int vi=-100-activeRangedShooterSlot;
            if(vi<0 || size_t(vi)>=vistaEnemies.size() || vistaEnemies[size_t(vi)].dead ||
               !vistaEnemies[size_t(vi)].foe || vistaEnemies[size_t(vi)].foe->health()<=0 ||
               vistaEnemies[size_t(vi)].rangedWindupTimer<0.f){
                activeRangedShooterSlot=-1;
            }
            return;
        }
        const int ei=activeRangedShooterSlot-2;
        if(ei<0 || size_t(ei)>=extraEnemies.size() || !extraEnemies[size_t(ei)].foe ||
           extraEnemies[size_t(ei)].foe->health()<=0 || extraEnemies[size_t(ei)].rangedWindupTimer<0.f){
            activeRangedShooterSlot=-1;
        }
    }
    bool canClaimRangedToken(int slot)const{
        if(activeRangedShooterSlot==slot)return true;
        if(activeRangedShooterSlot!=-1)return false;
        return rangedTokenCooldown<=0.f;
    }
    void claimRangedToken(int slot){
        activeRangedShooterSlot=slot;
    }
    void releaseRangedToken(int slot,bool fired){
        if(activeRangedShooterSlot==slot)activeRangedShooterSlot=-1;
        if(fired){
            rangedTokenCooldown=std::max(rangedTokenCooldown,1.90f);
            ++totalRangedShotsFired;
        }
    }
    // Helper: reclaim evaporated dead extraEnemies WITHOUT resetting living slots 0 and 1!
    void reclaimEvaporatedExtraEnemies(){
        const size_t beforeSz=extraEnemies.size();
        std::erase_if(extraEnemies,[](const ExtraEnemy& ex){
            return !ex.foe || (ex.foe->health()<=0 && ex.evaporated);
        });
        if(extraEnemies.size()!=beforeSz){
            for(int s=2;s<int(surgical::SurgicalEncounter::kMaxSlots);++s)surgicalEncounter.clearSlot(s);
            activeMeleeAttackerSlot=-1;
            if(activeRangedShooterSlot>=2)activeRangedShooterSlot=-1;
            syncSurgicalSlots();
        }
    }
    bool isLeadSwarmer()const{
        if(!dungeon || !swarmActive)return false;
        if(!dungeon->enemyPresent() || !target || target->health()<=0)return false;
        const std::string pid=psxEnemyId(dungeon->residentKey(false),0);
        const std::string check=pid.empty()?std::string(dungeon->actorId(false)):pid;
        return surgical::isWeakSwarmSpecies(check);
    }
    bool spawnExtraEnemy(const std::string& speciesId,Vec3 desiredFoot,Vec3 headWorld,
                         int originKey,int groupKey,bool isPursuer,bool isSwarm,bool isWindowAmbush,
                         const surgical::AnatomyState* restoredAnatomy=nullptr,int restoredHp=-1,
                         const std::string& actorOverride={}){
        if(!dungeon)return false;
        const auto& room=dungeon->layout.room();
        // Hard invariant: starting / safe entrance chambers MUST NEVER spawn enemies!
        if(isSafeChamber(room))return false;
        if(extraEnemies.size()>=surgical::SurgicalEncounter::kMaxSlots-2)return false;
        ExtraEnemy e{};
        e.roomIndex=room.index;
        e.originKey=originKey;
        e.groupKey=groupKey;
        e.id=speciesId;
        const std::string balanceActor=!actorOverride.empty()
            ?actorOverride
            :((dungeon && dungeon->actorId(false) && *dungeon->actorId(false))
                ?std::string(dungeon->actorId(false)):std::string("warden"));
        e.asset=(balanceActor=="warden")?"assets/warden.glb":("assets/enemies/"+balanceActor+".glb");
        e.foe=std::make_unique<Encounter>(player,balanceActor);
        if(restoredHp>=0)e.foe->restoreHealth(std::clamp(restoredHp,0,e.foe->maximumHealth()));
        const auto arch=surgical::archetypeForEnemy(speciesId,false);
        e.height=arch.targetHeightM;
        e.radius=isSwarm?std::clamp(e.height*.32f,.42f,.52f):std::clamp(e.height*.22f,.26f,.44f);
        e.foot=clampEnemyToRoom(room,room.closest(desiredFoot),desiredFoot,e.radius);
        e.yaw=std::atan2(headWorld.x-e.foot.x,headWorld.z-e.foot.z);
        e.orbitSign=(extraEnemies.size()%2==0)?1.f:-1.f;
        e.isPursuer=isPursuer;
        e.isSwarm=isSwarm;
        e.isWindowAmbush=isWindowAmbush;
        // Stagger initial attack & ranged cooldowns cleanly per spawned combatant.
        e.attackCooldown=(isWindowAmbush?.55f:(isPursuer?.75f:(isSwarm?(1.05f+.45f*float(extraEnemies.size())):.82f)));
        e.rangedCooldown=2.10f+float(extraEnemies.size())*.55f;
        e.rangedWindupTimer=-1.f;
        e.rangedWindupDuration=.62f;
        e.windupTimer=-1.f;
        e.windupDuration=isSwarm?.62f:.64f;
        if(restoredAnatomy){
            e.anatomy=*restoredAnatomy;
            e.anatomy.active=true;
            e.anatomy.is_swarmer=isSwarm;
            e.anatomy.foot=e.foot;
            e.anatomy.crawl_floor_y=e.foot.y;
            // Pursuers crossing doorways NEVER stay wall/ceiling-mounted!
            if(isPursuer || room.outdoors){
                e.anatomy.groundToFloor(e.foot.y);
            }else{
                validateCrawlerSurface(room,e.foot,e.yaw,e.anatomy,.46f);
            }
            e.anatomy.facing_yaw=e.yaw;
        }else{
            const float surgHp=isSwarm
                ?34.f
                :(surgicalEnabled
                    ?surgical::SurgicalEncounter::recommendedSurgicalHp(float(e.foe->maximumHealth()))
                    :float(e.foe->maximumHealth()));
            const int flIdx=std::clamp(room.level,0,7);
            const auto flScale=surgical::floorDifficultyFor(flIdx);
            const bool isEliteRoll=!isSwarm && (float(chamberNoise(dungeon->seed^0x454c4954u,
                room.index*31+originKey)%1000u)/1000.f < flScale.eliteChance);
            e.attackCooldown=std::max(0.45f,e.attackCooldown/flScale.aggressionMult);
            e.rangedCooldown=std::max(1.40f,e.rangedCooldown/flScale.aggressionMult);
            e.anatomy.reset(e.foot,e.yaw,surgHp,e.height,arch,isSwarm,flIdx,isEliteRoll);
            // Place wall/ceiling crawlers ONLY on verified solid indoor masonry walls or vaulted ceilings!
            if(!room.outdoors && surgical::isWallCrawlerSpecies(speciesId) && !isWindowAmbush){
                const uint32_t roll=chamberNoise(dungeon->seed^0x43524157u,
                    dungeon->layout.index()*17+int(extraEnemies.size())+1)%4u;
                const float ceilY=roomCeilingYAt(room,e.foot.x,e.foot.z);
                if(roll==3u && e.height<=1.65f && ceilY>=e.foot.y+1.90f){
                    e.anatomy.startCrawl(surgical::CrawlSurface::Ceiling,std::max(.5f,ceilY-e.foot.y),e.foot.y);
                    e.anatomy.crawl_has_wall_anchor=true;
                }else if(roll==1u || roll==2u){
                    anchorCrawlerToVerifiedWall(room,e.foot,e.yaw,e.anatomy,headWorld,2.0f);
                }
            }
        }
        extraEnemies.push_back(std::move(e));
        return true;
    }
    void initRoomSwarmAndCrawl(Vec3 headWorld){
        if(!dungeon)return;
        auto& run=*dungeon;
        const auto& room=run.layout.room();
        const int roomIdx=room.index;
        cancelSwarmState(true);
        activeMeleeAttackerSlot=-1;
        attackTokenCooldown=0.f;
        activeRangedShooterSlot=-1;
        rangedTokenCooldown=0.f;
        if(isSafeChamber(room))return;
        if(!run.inhabited || !target || target->health()<=0)return;
        const int leadKey=run.residentKey(false);
        const std::string psxId=psxEnemyId(leadKey,0);
        const std::string leadId=psxId.empty()?std::string(run.actorId(false)):psxId;
        // Clamp lead enemy strictly inside walkable room floor only when not in compact-room arrival separation
        const float leadRadius=enemyHorizontalRadius(psxEnemy(leadKey),enemyHeightFor(leadKey,0,run.enemyHeight));
        if(!run.awaitingSpawn && surgicalEnabled)
            run.denizen=clampEnemyToRoom(room,run.denizen,run.denizen,std::max(.34f,leadRadius*.65f));
        // Weak-enemy swarm: spawn 2-3 initially (lead + 1..2 companions), cap at kSwarmMaxActive (4)!
        if(surgical::isWeakSwarmSpecies(leadId) && !run.cleared.contains(leadKey)){
            swarmActive=true;
            swarmRoom=roomIdx;
            swarmSpecies=leadId;
            swarmReinforceTimer=0.f;
            swarmWavesSpawned=0;
            const int desiredInitial=2+int(chamberNoise(run.seed^0x53574152u,roomIdx)%2u); // 2 or 3
            const int existingSwarm=1+int(extraEnemies.size());
            const int toAdd=std::max(0,desiredInitial-existingSwarm);
            const melee::Plane plane(headWorld,run.denizen);
            for(int i=0;i<toAdd && activeLivingEnemyCount()<kSwarmMaxActive;++i){
                const float side=(i%2==0)?-1.f:1.f;
                const Vec3 cand=run.denizen+plane.right*(1.15f*side)-plane.forward*(.55f+float(i)*.35f);
                spawnExtraEnemy(leadId,cand,headWorld,-1000-roomIdx*8-i,
                                DungeonRun::woundRoom(leadKey),false,true,false);
            }
        }
        // Wall/ceiling crawling for crawler species ONLY on verified solid indoor masonry walls or vaulted ceilings!
        if(!room.outdoors && surgical::isWallCrawlerSpecies(leadId) && !savedAnatomy.contains(leadKey)){
            syncSurgicalSlots();
            if(auto* st=surgicalEncounter.slotStateMut(0)){
                const uint32_t roll=chamberNoise(run.seed^0x43524157u,roomIdx)%4u;
                const float ceilY=roomCeilingYAt(room,run.denizen.x,run.denizen.z);
                if(roll==3u && st->height_m<=1.65f && ceilY>=run.denizen.y+1.90f){
                    st->startCrawl(surgical::CrawlSurface::Ceiling,std::max(.5f,ceilY-run.denizen.y),run.denizen.y);
                    st->crawl_has_wall_anchor=true;
                }else if(roll==1u || roll==2u){
                    anchorCrawlerToVerifiedWall(room,run.denizen,run.enemyYaw,*st,headWorld,2.4f);
                }
            }
        }
    }
    struct WindowTargetInfo {
        Vec3 center{};
        Vec3 inward{0.f,0.f,1.f}; // horizontal unit normal into corridor
        float sillY=.85f;
        bool broken=false;
    };
    std::optional<WindowTargetInfo> findWindowForAmbush(const DungeonRun& run,Vec3 nearPos,bool intactOnly)const{
        std::optional<WindowTargetInfo> best;
        float bestDist=1e9f;
        // Prefer exact BreakablePane metadata (index > 0 => wall windows, 0 => mirror).
        for(const auto& p:run.art.panes){
            if(p.index<=0)continue;
            if(intactOnly && p.broken)continue;
            const float d=std::hypot(p.center.x-nearPos.x,p.center.z-nearPos.z);
            if(d<bestDist){
                bestDist=d;
                const Vec3 hIn=iron::unit({p.inward.x,0.f,p.inward.z},{0.f,0.f,1.f});
                best=WindowTargetInfo{p.center,hIn,p.center.y-p.halfHeight,p.broken};
            }
        }
        if(best)return best;
        // Fallback to Window fixture metadata when a room has a skylight/rose fixture without BreakablePane.
        for(const auto& f:run.art.fixtures){
            if(f.kind!=FixtureKind::Window)continue;
            if(intactOnly && f.broken)continue;
            const float d=std::hypot(f.position.x-nearPos.x,f.position.z-nearPos.z);
            if(d<bestDist){
                bestDist=d;
                const Vec3 hIn=iron::unit({f.inward.x,0.f,f.inward.z},{0.f,0.f,1.f});
                best=WindowTargetInfo{f.position,hIn,f.position.y-.55f,f.broken};
            }
        }
        return best;
    }
    float windowAmbushChanceForCurrentRoom()const{
        if(!dungeon)return 0.f;
        const auto& room=dungeon->layout.room();
        if(isSafeChamber(room))return 0.f;
        const auto lantern=activeLanternState();
        if(lantern==surgical::LanternState::Unlit)return 0.f;
        if(roomsSinceWindowAmbush<1)return 0.f;
        if(windowBrokenRooms.contains(room.index))return 0.f;
        if(!findWindowForAmbush(*dungeon,motion.head.p,true))return 0.f;
        const auto mods=surgical::lanternModifiersFor(lantern,"crest_stalker",isCurrentRoomDark());
        const float baseProb=isWindowAmbushRoom(room)?.52f:.22f;
        return std::clamp(baseProb*mods.ambushChanceMult,.16f,.72f);
    }
    bool spawnWindowBreakIn(bool forced=false,std::optional<WindowTargetInfo> specificWin=std::nullopt){
        if(!dungeon)return false;
        auto& run=*dungeon;
        const auto& room=run.layout.room();
        const int roomIdx=room.index;
        // Hard invariant: starting / safe entrance rooms NEVER trigger window ambushes!
        if(isSafeChamber(room))return false;
        auto win=specificWin?specificWin:findWindowForAmbush(run,motion.head.p,!forced);
        if(!win && forced)win=findWindowForAmbush(run,motion.head.p,false);
        if(!win)return false;
        if(!forced){
            if(windowAmbushRolled.contains(roomIdx) || windowBrokenRooms.contains(roomIdx))return false;
            if(activeLanternState()==surgical::LanternState::Unlit)return false;
            if(roomsSinceWindowAmbush<1)return false;
            if(activeLivingEnemyCount()>=4)return false;
            windowAmbushRolled.insert(roomIdx);
            const float prob=windowAmbushChanceForCurrentRoom();
            if(prob<=0.f)return false;
            const float roll=float(chamberNoise(run.seed^0x57494e44u,roomIdx)%1000u)/1000.f;
            if(roll>=prob)return false;
        }
        const Vec3 horizIn=iron::unit({win->inward.x,0.f,win->inward.z},{0.f,0.f,1.f});
        const Vec3 outwardNormal=horizIn*-1.f;
        const Vec3 land=clampEnemyToRoom(room,room.closest(win->center+horizIn*.78f),
                                         win->center+horizIn*1.05f,.34f);
        const float floorY=room.height(land.x,land.z);
        const float sillY=std::clamp(win->sillY,floorY+.25f,floorY+1.05f);
        // Spawn strictly OUTSIDE the window plane so the ambusher visibly crashes
        // INWARD through the shattering glass across the sill onto the corridor floor!
        const Vec3 outsideStart{
            win->center.x+outwardNormal.x*.65f,
            sillY,
            win->center.z+outwardNormal.z*.65f
        };
        const Vec3 sillApex{
            win->center.x+horizIn.x*.08f,
            sillY+.24f,
            win->center.z+horizIn.z*.08f
        };
        static constexpr std::array<const char*,3> ambushers{"crest_stalker","gutter_crawler","parapet_husk"};
        const std::string ambId=ambushers[chamberNoise(run.seed^0x414d4255u,roomIdx)%ambushers.size()];
        if(!spawnExtraEnemy(ambId,land,motion.head.p,-2000-roomIdx,
                            DungeonRun::woundRoom(run.residentKey()),false,false,true))return false;
        auto& spawned=extraEnemies.back();
        spawned.breachingWindow=true;
        spawned.breachTimer=0.f;
        spawned.breachDuration=.40f;
        spawned.breachStart=outsideStart;
        spawned.breachSill=sillApex;
        spawned.breachLanding=land;
        spawned.breachOutward=outwardNormal;
        spawned.foot=outsideStart;
        spawned.yaw=std::atan2(horizIn.x,horizIn.z);
        spawned.anatomy.foot=outsideStart;
        spawned.anatomy.crawl_floor_y=floorY;
        spawned.anatomy.facing_yaw=spawned.yaw;
        spawned.anatomy.markEngaged(8.f);
        spawned.attackCooldown=.55f;
        windowBrokenRooms.insert(roomIdx);
        roomsSinceWindowAmbush=0;
        // Visually shatter the window pane geometry in DungeonRun/DungeonArt into an open
        // jagged broken frame + 3D exterior vista, and burst flying stained-glass shards!
        run.breakWindowAt(roomIdx,win->center);
        ++meshSerial;
        windowShatters.push_back(WindowShatterFx{win->center,horizIn,0.f,
            run.seed^uint32_t(roomIdx*37+13)});
        emit(sfx::environment("arch_03_orchard_glass"),win->center,.95f,SoundPriority::Foreground);
        emit(sfx::foley("item_glass_phial_drop"),win->center,.85f,SoundPriority::Foreground);
        combat("enemies",run.actorId(),"alert",win->center,.92f,false,ambId);
        scoreAmbush=true;
        hint("WINDOW BREACH!");
        return true;
    }
    void stepExtraEnemies(float dt,Vec3 headWorld){
        if(!dungeon || dt<=0.f)return;
        auto& run=*dungeon;
        const auto& room=run.layout.room();
        const auto lantern=activeLanternState();
        const bool darkRoom=isCurrentRoomDark();
        multiEnemyHitGrace=std::max(0.f,multiEnemyHitGrace-dt);
        attackTokenCooldown=std::max(0.f,attackTokenCooldown-dt);
        rangedTokenCooldown=std::max(0.f,rangedTokenCooldown-dt);
        gunfireAlertTimer=std::max(0.f,gunfireAlertTimer-dt);
        refreshActiveMeleeToken();
        refreshActiveRangedToken();

        // Advance stained-glass window shatter VFX & thematic projectile impact splashes
        for(auto& fx:windowShatters)fx.age+=dt;
        std::erase_if(windowShatters,[](const WindowShatterFx& fx){return fx.age>=combatfx::kWindowShatterDuration;});
        for(auto& fx:thematicImpacts)fx.age+=dt;
        std::erase_if(thematicImpacts,[](const ThematicImpactFx& fx){return fx.age>=fx.duration;});

        // Track room entry position & time so pass-by window ambushes NEVER trigger
        // prematurely on room entry, only once the player walks near/passes an intact window!
        if(windowPassRoom!=room.index || !roomEntrySeeded){
            windowPassRoom=room.index;
            roomEntryWorldPos=headWorld;
            roomTimeElapsed=0.f;
            roomEntrySeeded=true;
            extraProjectiles.clear();
        }else{
            roomTimeElapsed+=dt;
        }

        // Hard invariant: safe/starting chambers MUST have zero enemies and zero swarm state!
        if(isSafeChamber(room)){
            extraEnemies.clear();
            extraProjectiles.clear();
            cancelSwarmState(true);
            return;
        }
        // Purge any stray extraEnemies belonging to a different room so zero cross-room bleed can occur.
        std::erase_if(extraEnemies,[&](const ExtraEnemy& ex){return ex.roomIndex!=room.index;});

        // Pass-by Window Ambush trigger: defer until player walks near/passes an intact
        // window (<= 1.85 m horizontal approach/passing zone) after stepping into the chamber!
        // Stealth rule: extinguished lantern (LanternState::Unlit) suppresses window ambushes to 0%.
        if(!paused && !open && player.champion.alive() &&
           lantern!=surgical::LanternState::Unlit &&
           !windowBrokenRooms.contains(room.index) && !windowAmbushRolled.contains(room.index) &&
           activeLivingEnemyCount()<4){
            const float movedFromEntry=std::hypot(headWorld.x-roomEntryWorldPos.x,headWorld.z-roomEntryWorldPos.z);
            if(movedFromEntry>=.20f || roomTimeElapsed>=.50f){
                if(const auto win=findWindowForAmbush(run,headWorld,true)){
                    const float winDist=std::hypot(headWorld.x-win->center.x,headWorld.z-win->center.z);
                    if(winDist<=1.85f){
                        spawnWindowBreakIn(false,win);
                    }
                }
            }
        }

        // Clamp primary lead & partner strictly inside walkable floor (anti-clipping!)
        // Note: wall-anchored crawlers hug their verified solid masonry wall (~0.18 m) instead of being pushed 0.55 m off it!
        if(run.enemyPresent() && !run.awaitingSpawn && surgicalEnabled && target && target->health()>0){
            auto* s0=surgicalEncounter.slotStateMut(0);
            const bool leadWallBound=s0 && (s0->crawl_surface==surgical::CrawlSurface::LeftWall ||
                                            s0->crawl_surface==surgical::CrawlSurface::RightWall);
            if(!leadWallBound){
                const float leadRad=enemyHorizontalRadius(psxEnemy(run.residentKey(false)),
                    enemyHeightFor(run.residentKey(false),0,run.enemyHeight));
                run.denizen=clampEnemyToRoom(room,run.denizen,run.denizen,std::max(.34f,leadRad*.65f));
            }
            if(s0){
                if(s0->crawl_surface==surgical::CrawlSurface::Ceiling){
                    validateCrawlerSurface(room,run.denizen,run.enemyYaw,*s0,.46f);
                }else if(s0->isWallOrCeilingCrawling()){
                    const float dist=std::hypot(run.denizen.x-headWorld.x,run.denizen.z-headWorld.z);
                    if(room.outdoors || dist<.50f){
                        s0->groundToFloor(run.denizen.y);
                    }else{
                        validateCrawlerSurface(room,run.denizen,run.enemyYaw,*s0,.46f);
                    }
                }
            }
        }
        if(run.partner && partnerTarget && partnerTarget->health()>0){
            *run.partner=clampEnemyToRoom(room,*run.partner,*run.partner,.36f);
        }

        // Weak-enemy swarm reinforcement timer (~6.5 s scaled by LanternState, cap 5 active, max 2 waves).
        // Immediately cancel pending timers & banners the moment the swarm or room is cleared!
        if(swarmActive){
            const int liveSwarm=liveSwarmEnemyCount();
            const bool roomCleared=(activeLivingEnemyCount()<=0);
            if(swarmRoom!=room.index || liveSwarm<=0 || roomCleared){
                cancelSwarmState(true);
            }else if(swarmWavesSpawned<kSwarmMaxWaves && activeLivingEnemyCount()<kSwarmMaxActive){
                const auto mods=surgical::lanternModifiersFor(lantern,swarmSpecies,darkRoom);
                const float interval=kSwarmReinforceInterval*mods.swarmReinforceTimeMult;
                swarmReinforceTimer+=dt;
                if(swarmReinforceTimer>=interval){
                    swarmReinforceTimer=0.f;
                    // Reclaim evaporated dead extraEnemy slots WITHOUT touching living slots 0 & 1!
                    reclaimEvaporatedExtraEnemies();
                    const int roomCap=std::max(0,kSwarmMaxActive-activeLivingEnemyCount());
                    const int slotCap=std::max(0,int(surgical::SurgicalEncounter::kMaxSlots-2)-int(extraEnemies.size()));
                    const int reinforceCount=std::min({roomCap,slotCap,1+int(chamberNoise(run.seed^0x5245494eu,
                        room.index+swarmWavesSpawned*7+int(extraEnemies.size()))%2u)});
                    const melee::Plane plane(headWorld,run.denizen);
                    int spawned=0;
                    for(int r=0;r<reinforceCount;++r){
                        const Vec3 anchor=room.path.empty()?run.denizen:room.path.back();
                        const Vec3 cand=anchor+plane.right*((r%2==0)?-1.1f:1.1f);
                        if(spawnExtraEnemy(swarmSpecies,cand,headWorld,-3000-room.index*16-swarmWavesSpawned*4-r,
                                           DungeonRun::woundRoom(run.residentKey()),false,true,false))
                            ++spawned;
                    }
                    if(spawned>0 && liveSwarmEnemyCount()>0 && activeLivingEnemyCount()>0){
                        ++swarmWavesSpawned;
                        hint("SWARM REINFORCEMENTS");
                    }else if(slotCap<=0){
                        swarmActive=false;
                    }
                }
            }
        }

        // Helper: test whether player is deliberately blocking/parrying an incoming blow
        // with a transversely raised blade or rifle across their chest guard zone (never a
        // passive chest bubble that auto-parries while aiming forward or mid-swing!).
        auto extraBlowParried=[&](Vec3 enemyCenter,Vec3 chestPos)->int{
            if(open || paused)return -1;
            const Vec3 toEnemy=iron::unit(enemyCenter-chestPos,{0,0,-1});
            const Vec3 guardSpot=meleeContact();
            for(int h=0;h<2;++h){
                const auto& g=grip[h];
                if(g.spin.winding || !hands[h] || player.weapon(h).empty() || !g.spring.initialized())continue;
                if(const auto seg=rifleGuardSegment(h)){
                    const Vec3 dir=iron::unit(seg->second-seg->first,{1,0,0});
                    const Vec3 mid=(seg->first+seg->second)*.5f;
                    const bool transverse=std::abs(iron::dot(dir,toEnemy))<.62f && mid.y>=chestPos.y-.16f;
                    const bool nearChest=touches(guardSpot,seg->first,seg->second,.26f) ||
                        touches(chestPos+toEnemy*.38f,seg->first,seg->second,.26f);
                    if(transverse && nearChest)return h;
                }
                if(!supportReady(h))continue;
                if(g.blade){
                    const Vec3 bLow=g.blade->left;
                    const Vec3 bTip=g.blade->tip;
                    const Vec3 dir=iron::unit(bTip-bLow,{0,1,0});
                    const Vec3 segMid=(bLow+bTip)*.5f;
                    const Vec3 toEnemyHoriz=iron::unit({toEnemy.x,0.f,toEnemy.z},toEnemy);
                    const bool transverse=std::abs(iron::dot(dir,toEnemyHoriz))<.60f && segMid.y>=chestPos.y-.16f;
                    const bool nearChest=touches(guardSpot,bLow,bTip,.28f) || touches(chestPos+toEnemy*.38f,bLow,bTip,.28f);
                    if(transverse && nearChest)return h;
                }
            }
            return -1;
        };

        // Step movement, wall/ceiling crawling, offensive melee attacks, anti-clipping, and corpse decay for extraEnemies
        const Vec3 playerChest=headWorld-Vec3{0.f,.26f,0.f};
        for(size_t i=0;i<extraEnemies.size();++i){
            auto& e=extraEnemies[i];
            if(!e.foe)continue;
            if(e.foe->health()<=0){
                if(e.windupTimer>=0.f)releaseMeleeToken(2+int(i),false);
                if(e.rangedWindupTimer>=0.f)releaseRangedToken(2+int(i),false);
                e.windupTimer=-1.f;e.strikeTelegraphed=false;
                e.rangedWindupTimer=-1.f;
                e.deathTime+=dt;
                if(e.evaporating && !e.evaporated){
                    e.evapTime+=dt;
                    if(e.evapTime>=kCorpseEvapDuration)e.evaporated=true;
                }
                continue;
            }
            e.foe->advance(dt);
            if(e.isMimic)e.awakenAge+=dt;
            // 1. Visceral crash-through-the-window inward lunge across the sill!
            if(e.breachingWindow){
                e.breachTimer+=dt;
                const float u=std::clamp(e.breachTimer/std::max(.10f,e.breachDuration),0.f,1.f);
                const float inv=1.f-u;
                e.foot=e.breachStart*(inv*inv)+e.breachSill*(2.f*inv*u)+e.breachLanding*(u*u);
                e.gait=1.f;
                const Vec3 rushDir=iron::unit(
                    (e.breachLanding-e.breachStart)+iron::unit({headWorld.x-e.foot.x,0.f,headWorld.z-e.foot.z},{0.f,0.f,1.f})*(u*.65f),
                    {0.f,0.f,1.f});
                e.yaw=std::atan2(rushDir.x,rushDir.z);
                e.anatomy.foot=e.foot;
                e.anatomy.crawl_floor_y=e.breachLanding.y;
                e.anatomy.facing_yaw=e.yaw;
                e.anatomy.markEngaged(8.f);
                if(u>=1.f){
                    e.breachingWindow=false;
                    e.foot=clampEnemyToRoom(room,e.breachLanding,e.breachLanding,e.radius);
                    e.anatomy.foot=e.foot;
                    e.anatomy.crawl_floor_y=e.foot.y;
                    e.attackCooldown=.38f;
                    foley("land",e.foot,.92f,SoundPriority::Foreground);
                    flash(false,"tackle_dust",e.foot+Vec3{0.f,.12f,0.f},rushDir);
                }
                continue;
            }
            const auto mods=surgical::lanternModifiersFor(lantern,e.id,darkRoom);
            const float dist=std::hypot(e.foot.x-headWorld.x,e.foot.z-headWorld.z);
            // Wall crawlers MUST stay anchored strictly to a verified solid non-gate masonry wall!
            // If they reach a wall end, open doorway, mid-room open space, or lunge range, drop cleanly to floorY.
            if(e.anatomy.crawl_surface==surgical::CrawlSurface::Ceiling){
                validateCrawlerSurface(room,e.foot,e.yaw,e.anatomy,.46f);
            }else if(e.anatomy.isWallOrCeilingCrawling()){
                e.crawlTimer+=dt;
                if(room.outdoors || (dist<1.65f && e.crawlTimer>1.6f)){
                    e.anatomy.groundToFloor(e.foot.y);
                }else{
                    validateCrawlerSurface(room,e.foot,e.yaw,e.anatomy,.46f);
                }
            }
            // Collect other living enemy feet for clean separation
            std::array<Vec3,6> others{};
            size_t otherCount=0;
            if(run.enemyPresent() && target && target->health()>0)others[otherCount++]=run.denizen;
            if(run.partner && partnerTarget && partnerTarget->health()>0)others[otherCount++]=*run.partner;
            for(size_t j=0;j<extraEnemies.size();++j)
                if(j!=i && extraEnemies[j].foe && extraEnemies[j].foe->health()>0 && otherCount<others.size())
                    others[otherCount++]=extraEnemies[j].foot;

            const bool staggered=e.anatomy.isStaggered();
            const bool disarmed=e.anatomy.primary_tell_disarmed;
            const bool houndExtra=surgical::isHoundOrBeastSpecies(e.id);
            const bool rangedExtra=e.anatomy.archetype.prefersRanged && !houndExtra;
            const bool wantsClose=!staggered && player.champion.alive() && !rangedExtra &&
                (e.windupTimer>=0.f || e.attackCooldown<=.65f || dist>1.55f || gunfireAlertTimer>0.f);
            // Aggressive all-range gap-closing sprint / pounce when player engages from mid/long range!
            float gapBoost=1.f;
            if(!rangedExtra && dist>2.1f && (gunfireAlertTimer>0.f || e.anatomy.isEngaged() || dist<11.f)){
                const bool fastPouncer=(e.anatomy.archetype.archetype==surgical::EnemyArchetype::Skirmisher ||
                                        e.isWindowAmbush || e.isSwarm || surgical::isWallCrawlerSpecies(e.id));
                gapBoost=fastPouncer?1.85f:1.60f;
            }
            const float effSpeed=std::clamp(e.anatomy.speedMultiplier()*mods.speedMult*gapBoost,.35f,2.85f);
            const EnemyChoreo choreo=staggered?EnemyChoreo::Staggered:
                (wantsClose?EnemyChoreo::SweepingIn:EnemyChoreo::Flanking);
            const Vec3 prevFoot=e.foot;
            if(e.anatomy.crawl_surface==surgical::CrawlSurface::LeftWall ||
               e.anatomy.crawl_surface==surgical::CrawlSurface::RightWall){
                // Wall-mounted crawler moves strictly along its verified solid masonry wall;
                // if advancing toward the player leaves the solid wall, smoothly drop to floor!
                if(auto wall=findVerifiedSolidWall(room,e.foot,.46f)){
                    const Vec3 toP{headWorld.x-e.foot.x,0.f,headWorld.z-e.foot.z};
                    const float alongSign=(iron::dot(toP,wall->tangent)>=0.f)?1.f:-1.f;
                    const float stepM=std::min(.26f,dt*1.35f*effSpeed);
                    const Vec3 cand=room.walk(prevFoot,prevFoot+wall->tangent*(alongSign*stepM));
                    if(auto nextWall=findVerifiedSolidWall(room,cand,.44f)){
                        e.foot=nextWall->wallPoint+nextWall->inwardNormal*.20f;
                        e.foot.y=room.height(e.foot.x,e.foot.z);
                        e.gait=1.f;
                        validateCrawlerSurface(room,e.foot,e.yaw,e.anatomy,.46f);
                    }else{
                        // Reached solid wall end or doorway — drop cleanly to grounded floor crawling!
                        e.anatomy.groundToFloor(room.height(e.foot.x,e.foot.z));
                    }
                }else{
                    e.anatomy.groundToFloor(room.height(e.foot.x,e.foot.z));
                }
            }else if(wantsClose && dist>2.2f && !staggered){
                // Direct sprint + diagonal flank cut across rooms (no slow walking into rifle fire!)
                const Vec3 toP{headWorld.x-e.foot.x,0.f,headWorld.z-e.foot.z};
                const Vec3 fwd=iron::unit(toP,{0.f,0.f,1.f});
                const Vec3 side{-fwd.z*e.orbitSign,0.f,fwd.x*e.orbitSign};
                const float sprintMps=std::clamp(1.60f*effSpeed,1.35f,2.95f);
                const Vec3 rush=iron::unit(fwd*1.45f+side*.42f,fwd);
                Vec3 cand=room.walk(e.foot,e.foot+rush*(dt*sprintMps));
                cand.y=room.height(cand.x,cand.z);
                e.foot=cand;
                e.gait=1.f;
                e.yaw=std::atan2(fwd.x,fwd.z);
            }else{
                steerArenaEnemy(e.foot,e.yaw,e.gait,e.orbitSign,headWorld,
                                wantsClose,dt*effSpeed,float(i)*1.3f,
                                {others.data(),otherCount},e.radius,choreo);
            }
            const bool extraWallBound=(e.anatomy.crawl_surface==surgical::CrawlSurface::LeftWall ||
                                       e.anatomy.crawl_surface==surgical::CrawlSurface::RightWall);
            if(!extraWallBound)e.foot=clampEnemyToRoom(room,prevFoot,e.foot,e.radius);
            e.anatomy.foot=e.foot;
            e.anatomy.crawl_floor_y=e.foot.y;
            if(e.anatomy.isWallOrCeilingCrawling()){
                validateCrawlerSurface(room,e.foot,e.yaw,e.anatomy,.46f);
            }
            e.anatomy.facing_yaw=e.yaw;

            // Real offensive melee, pounce, AND low-volume high-stakes ranged projectile AI for extra combatants!
            const int extraSlot=2+int(i);
            if(!paused && !open && player.champion.alive()){
                const Vec3 eCenter=e.anatomy.foot+iron::rotate(e.anatomy.orientation(),Vec3{0.f,e.height*.52f,0.f});
                const float strikeReach=e.anatomy.isWallOrCeilingCrawling()?2.28f:(e.isMimic?2.04f:(e.isSwarm?1.88f:2.04f));
                const float curDist=std::hypot(e.foot.x-headWorld.x,e.foot.z-headWorld.z);
                const bool hasLos=room.lineOfSight(playerChest,eCenter);
                if(curDist<=2.85f && hasLos)e.anatomy.markEngaged(3.5f);
                // Low-volume deliberate ranged shots (ZERO danmaku!):
                // - Room-wide ranged token enforces >= 1.90 s gap between shots across ALL ranged foes
                // - Crisp ~0.62 s pre-shot windup tell with audio cue & diegetic glint
                // - Long per-enemy cooldown (2.75-3.65 s) & dangerous single projectile (16-22 HP unmitigated)
                if(rangedExtra){
                    if(staggered || !hasLos || curDist<1.85f || curDist>11.5f){
                        if(e.rangedWindupTimer>=0.f){
                            e.rangedWindupTimer=-1.f;
                            releaseRangedToken(extraSlot,false);
                        }
                    }else if(e.rangedWindupTimer<0.f){
                        e.rangedCooldown=std::max(0.f,e.rangedCooldown-dt*std::clamp(mods.aggressionMult,.85f,1.25f)*(disarmed?.78f:1.f));
                        if(e.rangedCooldown<=0.f && curDist>=2.10f && canClaimRangedToken(extraSlot)){
                            claimRangedToken(extraSlot);
                            e.rangedWindupTimer=0.f;
                            e.rangedWindupDuration=(.60f+float(i%2)*.06f)*(disarmed?1.15f:1.f);
                            e.rangedWindupAim=playerChest;
                            e.anatomy.markEngaged(6.5f);
                            e.yaw=std::atan2(headWorld.x-e.foot.x,headWorld.z-e.foot.z);
                            emit(sfx::combat("cue_volley_tell"),eCenter,.82f,SoundPriority::Foreground);
                        }
                    }else{
                        e.rangedWindupTimer+=dt;
                        if(e.rangedWindupTimer<e.rangedWindupDuration*.68f){
                            e.rangedWindupAim=playerChest;
                            e.yaw=std::atan2(headWorld.x-e.foot.x,headWorld.z-e.foot.z);
                        }
                        if(e.rangedWindupTimer>=e.rangedWindupDuration){
                            e.rangedWindupTimer=-1.f;
                            releaseRangedToken(extraSlot,true);
                            e.rangedCooldown=2.75f+float(i%3)*.45f; // 2.75-3.65 s per-enemy cooldown
                            e.anatomy.markEngaged(6.5f);
                            const float speed=std::clamp(7.8f+curDist*.35f,7.8f,12.2f);
                            const float flight=std::clamp(curDist/speed,.34f,1.25f);
                            Vec3 pVel=dt>1e-4f?Vec3{bodyDelta.x/dt,0.f,bodyDelta.z/dt}:Vec3{};
                            const float vLen=std::hypot(pVel.x,pVel.z);
                            if(vLen>1.8f)pVel=pVel*(1.8f/vLen);
                            const Vec3 leadAim=e.rangedWindupAim+pVel*(flight*.22f);
                            const Vec3 line=leadAim-eCenter;
                            const float dLine=std::max(.01f,length(line));
                            const Vec3 endPt=leadAim+line*(.85f/dLine);
                            const float totalDur=flight*((dLine+.85f)/dLine);
                            const auto style=toHostileStyle(surgical::classifyEnemyProjectile(e.id,run.actorId()));
                            const float mult=std::max(.75f,e.anatomy.attackDamageMultiplier());
                            const int projDmg=std::clamp(int(std::lround(19.f*mult)),16,22);
                            extraProjectiles.push_back(ExtraProjectile{eCenter,endPt,eCenter,0.f,totalDur,.095f,projDmg,style,false});
                            combat("enemies",run.actorId(),"attack",eCenter,.94f,false,e.id);
                        }
                    }
                }
                if(staggered && (e.windupTimer<e.windupDuration*.35f || e.anatomy.parry_counter_timer_s>0.f)){
                    if(e.windupTimer>=0.f)releaseMeleeToken(extraSlot,false);
                    e.windupTimer=-1.f;e.strikeTelegraphed=false;
                }else if(e.windupTimer<0.f && !staggered){
                    e.attackCooldown=std::max(0.f,e.attackCooldown-dt*std::clamp(mods.aggressionMult,.85f,1.45f)*(disarmed?.75f:1.f));
                    if(e.attackCooldown<=0.f && curDist<=strikeReach && hasLos && canClaimMeleeToken(extraSlot)){
                        claimMeleeToken(extraSlot);
                        e.windupTimer=0.f;
                        e.windupDuration=(e.isSwarm?.58f:(e.isMimic||e.isWindowAmbush?.56f:.60f))*(disarmed?1.18f:1.f);
                        e.strikeAim=playerChest;
                        e.strikeStartHead=motion.head.p;
                        e.strikeStartEyeY=previousStageHead.y>.3f?previousStageHead.y:1.60f;
                        e.strikeTelegraphed=true;
                        e.anatomy.markEngaged(5.5f);
                        e.yaw=std::atan2(headWorld.x-e.foot.x,headWorld.z-e.foot.z);
                        emit(sfx::combat("cue_block_tell"),eCenter,.80f,SoundPriority::Foreground);
                    }
                }else{
                    e.windupTimer+=dt;
                    if(e.windupTimer>=e.windupDuration){
                        e.windupTimer=-1.f;
                        e.strikeTelegraphed=false;
                        releaseMeleeToken(extraSlot,true);
                        e.attackCooldown=(e.isMimic?.96f:(e.isSwarm?1.25f:1.05f))+float(i%3)*.18f;
                        if(e.isMimic)emit(sfx::enemy("mimic_jaw_snap"),eCenter,.95f,SoundPriority::Foreground);
                        else combat("enemies",dungeon->actorId(),"attack",eCenter,.92f,false,e.id);
                        const bool stillInRange=curDist<=strikeReach+.42f && hasLos;
                        const bool dodged=physicalVrDodgeCleared(eCenter,e.strikeStartHead,e.strikeStartEyeY);
                        if(stillInRange && dodged){
                            // Physical VR Dodge (>= 0.22 m sidestep/duck): 0 HP lost, air-whoosh,
                            // brief Counter Opening on overextended enemy + lenient bullet-time!
                            ++totalDodges;
                            emit(sfx::combat("sword_sabre_swing"),motion.head.p,.74f,SoundPriority::Foreground);
                            e.anatomy.tryApplyStagger(1.05f,true,1.6f);
                            e.anatomy.parry_counter_timer_s=std::max(e.anatomy.parry_counter_timer_s,
                                surgical::SurgicalEncounter::kDodgeCounterDurationS);
                            surgicalBulletTime.triggerBurst(1.35f,.36f,.38f);
                            hint("DODGED  COUNTER!");
                        }else if(stillInRange && !dodged){
                            const int parryHand=extraBlowParried(eCenter,playerChest);
                            if(parryHand>=0){
                                ++totalParries;
                                const bool timedParry=(grip[parryHand].guardHeldTime<=.72f);
                                player.champion.spendStamina(std::min(player.champion.stamina.current,2));
                                inv.abrade(inv.at(Place::Hand,parryHand),1);
                                grip[parryHand].clip="guard_impact";grip[parryHand].clipTime=0;
                                combat("weapons",player.weapon(parryHand),"guard",meleeContact(),1.f);
                                flash(true,"player_parry",meleeContact(),eCenter-playerChest);
                                if(timedParry){
                                    e.anatomy.tryApplyStagger(1.80f,true,2.0f);
                                    e.anatomy.parry_counter_timer_s=std::max(e.anatomy.parry_counter_timer_s,
                                        surgical::SurgicalEncounter::kParryCounterDurationS);
                                    surgicalBulletTime.triggerBurst(1.80f,.32f,.42f);
                                    hint("PARRY  COUNTER!");
                                }else{
                                    e.anatomy.tryApplyStagger(.60f,true,1.6f);
                                    surgicalBulletTime.triggerBurst(.45f,.58f,.20f);
                                    hint("BLOCKED");
                                }
                            }else if(multiEnemyHitGrace<=0.f){
                                const float mult=std::max(.45f,e.anatomy.attackDamageMultiplier());
                                const float baseRaw=e.isMimic?24.f:(e.isWindowAmbush?18.f:(e.isSwarm?9.f:17.f));
                                const int rawDmg=e.isSwarm
                                    ?std::clamp(int(std::lround(baseRaw*mult)),7,10)
                                    :std::max(8,int(std::lround(baseRaw*mult)));
                                const BodyPart region=BodyPart((++contactSerial)%4);
                                const int cappedDef=std::clamp(player.defence(region,"physical"),0,42);
                                int absorbed=0;
                                int loss=player.champion.takeHit(region,DamageType::Physical,rawDmg,cappedDef,&absorbed);
                                const int minAfterArmor=e.isSwarm
                                    ?std::clamp(int(std::lround(float(rawDmg)*float(100-cappedDef)/100.f)),7,10)
                                    :std::max(5,int(std::lround(float(rawDmg)*float(100-cappedDef)/100.f)));
                                if(loss<minAfterArmor && player.champion.alive()){
                                    const int extra=std::min(player.champion.health.current,minAfterArmor-loss);
                                    player.champion.health.current-=extra;
                                    loss+=extra;
                                }
                                if(e.isSwarm && loss>10){
                                    const int refund=loss-10;
                                    player.champion.health.current=std::min(player.champion.health.maximum,player.champion.health.current+refund);
                                    loss=10;
                                }
                                if(absorbed>0)inv.abrade(inv.at(Place::Worn,int(region)),absorbed);
                                if(loss>0){
                                    totalDirectDamageTaken+=loss;
                                    multiEnemyHitGrace=std::max(multiEnemyHitGrace,activeLivingEnemyCount()>=2?.95f:.28f);
                                    surgicalBulletTime.onPlayerDamaged();
                                    flash(false,"melee_arc",playerChest,playerChest-eCenter);
                                    hint("HIT -"+std::to_string(loss)+" HP");
                                }
                            }
                        }
                    }
                }
            }

            // Cross-room pursuer escape check: if player escapes far away without LOS
            if(e.isPursuer){
                if(dist>12.f && !room.lineOfSight(headWorld,e.foot+Vec3{0,1.f,0})){
                    e.pursuitLostTimer+=dt;
                }else{
                    e.pursuitLostTimer=0.f;
                }
            }
        }
        // Advance thematic projectiles fired by extra ranged enemies
        for(auto it=extraProjectiles.begin();it!=extraProjectiles.end();){
            auto& p=*it;
            p.age+=dt;
            const Vec3 prev=p.position;
            const Vec3 intended=p.from+(p.to-p.from)*std::min(1.f,p.age/std::max(.05f,p.duration));
            const float clear=room.traversableFraction(prev,intended);
            const Vec3 next=prev+(intended-prev)*clear;
            bool ended=false;
            if(clear>0.f && !paused && !open && player.champion.alive()){
                const int parryH=bossBlowParried(next,playerChest);
                if(parryH>=0 && length(next-playerChest)<=.65f){
                    ++totalParries;
                    inv.abrade(inv.at(Place::Hand,parryH),1);
                    combat("weapons",player.weapon(parryH),"guard",next,1.f);
                    spawnThematicImpact(next,p.from-p.to,p.style);
                    hint("BLOCK");
                    ended=true;
                }else if(touches(playerChest,prev,next,.26f+p.radius) || touches(headWorld,prev,next,.20f+p.radius)){
                    if(surgicalEnabled && multiEnemyHitGrace>0.f && activeLivingEnemyCount()>=2){
                        spawnThematicImpact(next,p.from-p.to,p.style);
                        ended=true;
                    }else{
                        const BodyPart region=BodyPart((++contactSerial)%4);
                        const int cappedDef=std::clamp(player.defence(region,"physical"),0,42);
                        int absorbed=0;
                        int loss=player.champion.takeHit(region,DamageType::Physical,p.damage,cappedDef,&absorbed);
                        const int minFloor=std::max(6,int(std::lround(float(p.damage)*float(100-cappedDef)/100.f)));
                        if(loss<minFloor && player.champion.alive()){
                            const int extra=std::min(player.champion.health.current,minFloor-loss);
                            player.champion.health.current-=extra;
                            loss+=extra;
                        }
                        if(absorbed>0)inv.abrade(inv.at(Place::Worn,int(region)),absorbed);
                        if(loss>0){
                            totalDirectDamageTaken+=loss;
                            if(activeLivingEnemyCount()>=2)multiEnemyHitGrace=std::max(multiEnemyHitGrace,.95f);
                            surgicalBulletTime.onPlayerDamaged();
                            hint("HIT -"+std::to_string(loss)+" HP");
                        }
                        spawnThematicImpact(next,p.from-p.to,p.style);
                        ended=true;
                    }
                }
            }
            p.position=next;
            if(!ended && clear<.99999f){
                spawnThematicImpact(next,p.from-p.to,p.style);
                ended=true;
            }
            if(ended || p.age>=p.duration)it=extraProjectiles.erase(it);
            else ++it;
        }
        std::erase_if(extraEnemies,[&](const ExtraEnemy& e){
            if(e.isPursuer && e.pursuitLostTimer>8.f){
                if(e.originKey>=0)savedAnatomy[e.originKey]=e.anatomy;
                return true;
            }
            return false;
        });
    }
    void drawExtraEnemiesAndWindows(){
        if(!dungeon)return;
        auto& flat=meshes[flatBatch];
        for(const auto& fx:windowShatters){
            combatfx::windowShatter(flat,fx.center,fx.inward,fx.age,fx.seed);
        }
        for(const auto& p:extraProjectiles){
            const Vec3 vel=(p.to-p.from)*(1.f/std::max(.05f,p.duration));
            ControlsScene::drawThematicEnemyProjectile(flat,p.position,vel,p.radius*2.6f,p.age,p.style,p.catchable,motion.head.p-p.position);
        }
        for(const auto& imp:thematicImpacts){
            ControlsScene::drawThematicProjectileImpact(flat,imp.at,imp.axis,imp.age,imp.duration,imp.style);
        }
        const auto& curRoom=dungeon->layout.room();
        if(!isSafeChamber(curRoom)){
            const float pulse=.5f+.5f*std::sin(float(worldAnimTime)*10.f);
            for(size_t i=0;i<extraEnemies.size();++i){
                const auto& e=extraEnemies[i];
                if(!e.foe || e.roomIndex!=curRoom.index)continue;
                if(e.isMimic){
                    const bool dead=(e.foe->health()<=0);
                    if(dead)continue;
                    const int level=std::clamp(curRoom.level,0,7);
                    const std::string propName=psxFloorProp("mimic",level);
                    if(psxAssetsEnabled() && psx && psx->hasProp(propName)){
                        const auto& model=psx->prop(propName);
                        float frame=model.clipFrame("awaken",std::clamp(e.awakenAge/.55f,0.f,1.f));
                        if(e.anatomy.isStaggered())frame=model.clipFrame("stagger",std::clamp(e.anatomy.stagger_timer_s,0.f,1.f));
                        else if(e.windupTimer>=0.f)frame=model.clipFrame("bite_lunge",std::clamp(e.windupTimer/std::max(.1f,e.windupDuration),0.f,1.f));
                        model.place(relicGeometry,psxPose(e.foot,e.yaw),frame,.82f);
                    }else{
                        ++legacyAssetDraws;
                        mimic_art::draw(meshes[0],{e.foot,iron::angles(e.yaw)},e.windupTimer>=0.f?double(e.windupTimer):-1.);
                    }
                    if(e.strikeTelegraphed && e.windupTimer>=0.f && !paused && !open){
                        const Vec3 threatPt=e.foot+Vec3{0.f,e.height*.55f,0.f};
                        const Vec3 loc=rotate(hands::inverse(motion.head.q),threatPt-motion.head.p);
                        const float offAxis=std::abs(std::atan2(loc.x,-loc.z));
                        // In surgical mode, frontal attacks use the diegetic attacking-limb telegraph
                        // (zero HUD chevrons cluttering enemies in front!); only show peripheral chevron for rear attacks.
                        if(!surgicalEnabled || offAxis>1.35f){
                            const float urgency=std::clamp(e.windupTimer/std::max(.1f,e.windupDuration),0.f,1.f);
                            melee::directionalThreat(meshes[meleeCueBatch],motion.head,threatPt,urgency,pulse);
                        }
                    }
                    continue;
                }
                const auto* psxModel=(psx && psx->hasEnemy(e.id))?&psx->enemyById(e.id):psxEnemy(dungeon->residentKey());
                const float scale=psxModel?psxScale(*psxModel,e.height):1.f;
                const bool dead=(e.foe->health()<=0);
                if(dead){
                    if(!curRoom.walkable(e.foot))continue;
                    if(psxModel && !e.evaporated){
                        const float evapProgress=e.evaporating?std::clamp(e.evapTime/kCorpseEvapDuration,0.f,1.f):0.f;
                        placePsxCorpse(*psxModel,e.foot,e.yaw,scale,e.deathTime,evapProgress);
                        if(e.evaporating && evapProgress>0.f && evapProgress<1.f)
                            combatfx::ashEvaporation(flat,e.foot,evapProgress,uint32_t(313+i*29));
                    }
                }else if(psxModel){
                    const int stage=injuryStage(e.foe->health(),e.foe->maximumHealth());
                    const bool injured=(e.foe->health()*2<=e.foe->maximumHealth()) || e.anatomy.isInjuredVisual();
                    const double atkSec=(e.windupTimer>=0.f)?double(e.windupTimer):
                        ((e.rangedWindupTimer>=0.f)?double(e.rangedWindupTimer):-1.);
                    const float frame=psxFrame(*psxModel,stage,atkSec,e.anatomy.isStaggered()?e.anatomy.stagger_timer_s:-1.,true,e.gait,injured);
                    Vec3 drawFoot=e.foot;
                    if(e.anatomy.crawl_surface==surgical::CrawlSurface::Ceiling && !curRoom.outdoors){
                        // Seat feet/claws flush against ceilingY so the inverted model hangs
                        // cleanly down from the vaulted ceiling (never floating mid-air).
                        const float ceilY=roomCeilingYAt(curRoom,e.foot.x,e.foot.z);
                        const float footLocalY=psxModel->centre.y-psxModel->half.y;
                        drawFoot.y=ceilY+footLocalY*scale;
                    }else if(e.anatomy.isWallOrCeilingCrawling()){
                        drawFoot.y=e.foot.y+e.anatomy.crawl_elevation_m;
                    }
                    Pose p=psxPose(drawFoot,e.yaw);
                    if(std::abs(e.anatomy.crawl_roll_rad)>1e-4f){
                        // Negate roll because psxPose rotates by yaw+pi (Ry(pi)*Rz(-r) == Rz(+r)*Ry(pi)),
                        // aligning the rendered wall/ceiling crawler 1:1 with AnatomyState::orientation()!
                        p.q=iron::compose(p.q,hands::axisAngle(Vec3{0,0,1},-e.anatomy.crawl_roll_rad));
                    }
                    psxModel->place(relicGeometry,p,frame,scale);
                    if(e.strikeTelegraphed && e.windupTimer>=0.f && !paused && !open){
                        const Vec3 threatPt=drawFoot+Vec3{0.f,e.height*.55f,0.f};
                        const Vec3 loc=rotate(hands::inverse(motion.head.q),threatPt-motion.head.p);
                        const float offAxis=std::abs(std::atan2(loc.x,-loc.z));
                        if(offAxis>1.35f){
                            const float urgency=std::clamp(e.windupTimer/std::max(.1f,e.windupDuration),0.f,1.f);
                            melee::directionalThreat(meshes[meleeCueBatch],motion.head,threatPt,urgency,pulse);
                        }
                    }
                }else if(!dead){
                    // Non-PSX fallback draw so living extraEnemies NEVER render invisible!
                    ++legacyAssetDraws;
                    const int stage=injuryStage(e.foe->health(),e.foe->maximumHealth());
                    const std::string fallbackAsset=e.asset.empty()?dungeon->enemyAsset():e.asset;
                    motionFor(*dungeon,fallbackAsset,stage).draw(
                        meshes[0],art,fallbackAsset,{e.foot,iron::angles(e.yaw)},1.f,
                        worldAnimTime,e.gait,std::min(3,stage),
                        e.windupTimer>=0.f?double(e.windupTimer):-1.,false,
                        e.anatomy.isStaggered()?double(e.anatomy.stagger_timer_s):-1.);
                }
            }
        }
        drawVistaEnemies();
    }
    void rebuildVistaEnemies(){
        vistaEnemies.clear();
        vistaEnemiesRoom=dungeon?dungeon->layout.index():-1;
        if(!dungeon)return;
        auto& run=*dungeon;
        const auto& cell=run.layout.room();
        auto findGateOutward=[&](int dest,const dungeon::Gate*& outGate,Vec3& outDir){
            if(cell.entry.destination==dest){outGate=&cell.entry;outDir=cell.entry.forward*-1.f;return true;}
            if(cell.exit.destination==dest){outGate=&cell.exit;outDir=cell.exit.forward;return true;}
            if(cell.branch && cell.branch->destination==dest){outGate=&*cell.branch;outDir=cell.branch->forward;return true;}
            if(cell.crossroad && cell.crossroad->destination==dest){outGate=&*cell.crossroad;outDir=cell.crossroad->forward;return true;}
            return false;
        };
        auto neighbour=run.layout;
        for(const auto& g:run.art.vistas){
            if(g.destination<0)continue;
            // Never stream enemies from starting/safe chambers, gravity-shifted portals, or other floors.
            if(isStartingChamber(g.destination) ||
               dungeon::DungeonLayout::gravityGate(cell.index,g.destination) ||
               dungeon::DungeonLayout::district(cell.index)!=dungeon::DungeonLayout::district(g.destination))continue;
            const bool inhabited=dungeon::DungeonLayout::residentRoom(g.destination) ||
                                 run.awakenedMirrors.contains(g.destination);
            if(!inhabited)continue;
            const dungeon::Gate* gate=nullptr;
            Vec3 outward{};
            if(!findGateOutward(g.destination,gate,outward) || !gate)continue;
            neighbour.enter(g.destination);
            const auto& adjRoom=neighbour.room();
            if(isSafeChamber(adjRoom))continue;
            const dungeon::Gate* landing=&adjRoom.entry;
            if(adjRoom.exit.destination==cell.index)landing=&adjRoom.exit;
            else if(adjRoom.branch && adjRoom.branch->destination==cell.index)landing=&*adjRoom.branch;
            else if(adjRoom.crossroad && adjRoom.crossroad->destination==cell.index)landing=&*adjRoom.crossroad;
            if(landing->destination!=cell.index)continue;
            const Vec3 inward=landing->forward*(landing==&adjRoom.entry?1.f:-1.f);
            const Vec3 right{inward.z,0.f,-inward.x},across{outward.z,0.f,-outward.x};
            auto vectorToGate=[&](Vec3 d){
                const float x=iron::dot(d,right),z=iron::dot(d,inward);
                return outward*z+across*x+Vec3{0.f,d.y,0.f};
            };
            auto pointToGate=[&](Vec3 p){return gate->center+vectorToGate(p-landing->center);};
            const bool hasPair=DungeonRun::pairedRoom(g.destination) && !run.legacySolo.contains(g.destination);
            for(bool other:{false,true}){
                if(other && !hasPair)continue;
                const int key=g.destination+(other?DungeonRun::secondResidentBase:0);
                if(run.cleared.contains(key))continue;
                bool alreadyPursuingHere=false;
                for(const auto& ex:extraEnemies){
                    if(ex.isPursuer && ex.originKey==key && ex.foe && ex.foe->health()>0){
                        alreadyPursuingHere=true;break;
                    }
                }
                if(alreadyPursuingHere)continue;
                const std::string actorId=run.awakenedMirrors.contains(g.destination)
                    ?std::string("warden"):std::string(dungeonDenizen(run.speciesAt(key)));
                auto foe=std::make_unique<Encounter>(player,actorId);
                Vec3 adjFoot{};
                float adjYaw=0.f;
                int restoredHp=-1;
                if(auto wit=run.wounds.find(key);wit!=run.wounds.end()){
                    if(wit->second.health<=0)continue;
                    adjFoot=adjRoom.closest({wit->second.x,0.f,wit->second.z});
                    adjYaw=wit->second.yaw;
                    restoredHp=wit->second.health;
                }else if(auto sit=savedAnatomy.find(key);sit!=savedAnatomy.end()){
                    if(sit->second.hp<=0.f)continue;
                    adjFoot=adjRoom.closest(sit->second.foot);
                    adjYaw=sit->second.facing_yaw;
                    restoredHp=int(std::ceil(sit->second.hp));
                }else{
                    // Exact match to DungeonRun::refresh() initial spawn so crossing the doorway
                    // never pops or teleports the enemy to a different position!
                    Vec3 fallback=adjRoom.entry.center;
                    if(!other){
                        if(!adjRoom.path.empty()){
                            const Vec3 endpoint=adjRoom.path.back();
                            const Vec3 prevNode=adjRoom.path.size()>=2?adjRoom.path[adjRoom.path.size()-2]:adjRoom.path.front();
                            fallback=prevNode*.35f+endpoint*.65f;
                        }else if(!adjRoom.patrolPosts.empty())fallback=adjRoom.patrolPosts.front();
                    }else{
                        if(adjRoom.patrolPosts.size()>=2)fallback=adjRoom.patrolPosts.back();
                        else if(!adjRoom.path.empty())fallback=adjRoom.path.back();
                    }
                    adjFoot=clampEnemyToRoom(adjRoom,adjRoom.closest(fallback),fallback,.36f);
                    adjYaw=std::atan2(landing->center.x-adjFoot.x,landing->center.z-adjFoot.z);
                }
                adjFoot.y=adjRoom.height(adjFoot.x,adjFoot.z);
                if(!adjRoom.walkable(adjFoot))continue;
                if(restoredHp>=0)foe->restoreHealth(std::clamp(restoredHp,0,foe->maximumHealth()));
                if(foe->health()<=0)continue;
                Vec3 worldFoot=pointToGate(adjFoot);
                const float depth=iron::dot(worldFoot-g.center,g.outward);
                // Strictly place vista enemies inside the connected adjacent room BEYOND
                // the open doorway plane so they never overlap current-room masonry/walls.
                if(depth<.25f || depth>11.5f)continue;
                const Vec3 worldFwd=vectorToGate({std::sin(adjYaw),0.f,std::cos(adjYaw)});
                const float worldYaw=std::atan2(worldFwd.x,worldFwd.z);
                const float probeLat=std::min(g.halfWidth,landing->halfWidth)*.35f;
                auto gateSeesAdj=[&](float latOff){
                    const Vec3 base=landing->center+right*latOff+inward*.08f;
                    return adjRoom.lineOfSight(base+Vec3{0.f,.55f,0.f},adjFoot+Vec3{0.f,.55f,0.f}) &&
                           adjRoom.lineOfSight(base+Vec3{0.f,1.25f,0.f},adjFoot+Vec3{0.f,1.25f,0.f});
                };
                const bool adjLos=gateSeesAdj(0.f) || gateSeesAdj(-probeLat) || gateSeesAdj(probeLat);
                const std::string psxId=psxEnemyId(key,0);
                const std::string speciesId=psxId.empty()?actorId:psxId;
                bool actorRanged=false;
                if(!surgical::isHoundOrBeastSpecies(speciesId)){
                    if(auto it=attacks.at("actors").find(actorId);it!=attacks.at("actors").end() && it->contains("attack"))
                        actorRanged=it->at("attack").contains("pattern");
                }
                const auto arch=surgical::archetypeForEnemy(speciesId,actorRanged);
                VistaEnemy ve{};
                ve.destinationRoom=g.destination;
                ve.originKey=key;
                ve.groupKey=DungeonRun::woundRoom(key);
                ve.id=speciesId;
                ve.actorId=actorId;
                ve.foe=std::move(foe);
                ve.gateCenter=g.center;
                ve.gateOutward=g.outward;
                ve.gateHalfWidth=g.halfWidth;
                ve.gateHeight=g.height;
                ve.landingCenter=landing->center;
                ve.landingRight=right;
                ve.landingInward=inward;
                ve.adjFoot=adjFoot;
                ve.adjYaw=adjYaw;
                ve.worldFoot=worldFoot;
                ve.worldYaw=worldYaw;
                ve.height=arch.targetHeightM;
                ve.radius=std::clamp(ve.height*.22f,.26f,.44f);
                ve.adjLosToGate=adjLos;
                ve.rangedCooldown=2.20f+float(vistaEnemies.size()%3)*.45f;
                if(auto sit=savedAnatomy.find(key);sit!=savedAnatomy.end()){
                    ve.anatomy=sit->second;
                    ve.anatomy.active=true;
                    ve.anatomy.foot=worldFoot;
                    ve.anatomy.facing_yaw=worldYaw;
                    ve.aggroed=ve.anatomy.struck_by_player || ve.anatomy.isEngaged();
                    ve.pursuingToGate=ve.aggroed;
                }else{
                    ve.anatomy.reset(worldFoot,worldYaw,float(ve.foe->maximumHealth()),ve.height,arch);
                }
                vistaEnemies.push_back(std::move(ve));
            }
        }
    }
    void stepVistaEnemies(float dt,Vec3 headWorld){
        if(!dungeon){vistaEnemies.clear();vistaEnemiesRoom=-1;return;}
        if(vistaEnemiesRoom!=dungeon->layout.index())rebuildVistaEnemies();
        std::erase_if(vistaEnemies,[&](const VistaEnemy& ve){
            for(const auto& ex:extraEnemies){
                if(ex.isPursuer && ex.originKey==ve.originKey && ex.foe && ex.foe->health()>0)return true;
            }
            return false;
        });
        const auto& room=dungeon->layout.room();
        const Vec3 playerChest=headWorld-Vec3{0.f,.26f,0.f};
        auto neighbour=dungeon->layout;
        int cachedAdjIdx=-1;
        std::vector<size_t> promotedIndices;
        for(size_t vi=0;vi<vistaEnemies.size();++vi){
            auto& ve=vistaEnemies[vi];
            const bool isDead=(ve.dead || !ve.foe || ve.foe->health()<=0);
            if(isDead){
                if(ve.rangedWindupTimer>=0.f){
                    ve.rangedWindupTimer=-1.f;
                    releaseRangedToken(-100-int(vi),false);
                }
                ve.dead=true;
                ve.gait=0.f;
                ve.deathTime+=dt;
            }
            const float targetH=isDead?std::min(.35f,ve.height*.22f):(ve.height*.52f);
            const Vec3 center=ve.worldFoot+Vec3{0.f,targetH,0.f};
            const Vec3 across{ve.gateOutward.z,0.f,-ve.gateOutward.x};
            const float eyeSide=iron::dot(ve.gateCenter-headWorld,ve.gateOutward);
            ve.eyeSide=eyeSide;
            const float headLat=std::abs(iron::dot(headWorld-ve.gateCenter,across));
            // Generous throat-straddle continuity & multi-point body fan so vista enemies NEVER
            // pop out when half-occluded by a doorway jamb (GPU portal scissor cleanly clips the edge!).
            const bool inOpenThroat=(headLat<=ve.gateHalfWidth+.22f);
            auto probePointVisible=[&](Vec3 pt)->bool{
                const Vec3 ray=pt-headWorld;
                const float denom=iron::dot(ray,ve.gateOutward);
                if(denom<=1e-4f)return false;
                if(inOpenThroat && eyeSide>-.35f && eyeSide<=.06f){
                    return room.lineOfSight(headWorld,ve.gateCenter-ve.gateOutward*.02f+Vec3{0.f,std::clamp(pt.y-ve.gateCenter.y,.2f,ve.gateHeight-.1f),0.f});
                }
                if(eyeSide>.06f){
                    const float t=std::clamp(eyeSide/denom,0.f,1.f);
                    const Vec3 crossPt=headWorld+ray*t;
                    const float lat=std::abs(iron::dot(crossPt-ve.gateCenter,across));
                    const float relY=crossPt.y-ve.gateCenter.y;
                    if(lat<=ve.gateHalfWidth+ve.radius+.28f && relY>=-.25f && relY<=ve.gateHeight+.25f){
                        const Vec3 clampedCross=ve.gateCenter+across*std::clamp(iron::dot(crossPt-ve.gateCenter,across),-std::max(.05f,ve.gateHalfWidth-.04f),std::max(.05f,ve.gateHalfWidth-.04f))+Vec3{0.f,std::clamp(relY,.15f,std::max(.20f,ve.gateHeight-.15f)),0.f};
                        const Vec3 nearGate=clampedCross-ve.gateOutward*.06f;
                        return room.lineOfSight(headWorld,nearGate);
                    }
                }
                return false;
            };
            bool los=false;
            if((ve.adjLosToGate || ve.aggroed) && ve.gateHalfWidth>.05f){
                const float bodyOff=std::max(.22f,ve.radius*.90f);
                los=probePointVisible(center) ||
                    probePointVisible(center+across*bodyOff) ||
                    probePointVisible(center-across*bodyOff) ||
                    probePointVisible(ve.worldFoot+Vec3{0.f,ve.height*.82f,0.f});
            }
            ve.hasVirtualLos=los;
            if(isDead)continue;

            ve.foe->advance(dt);
            if(ve.flinchTimer>0.f)ve.flinchTimer=std::max(0.f,ve.flinchTimer-dt);
            if(ve.anatomy.stagger_timer_s>0.f)ve.anatomy.stagger_timer_s=std::max(0.f,ve.anatomy.stagger_timer_s-dt);
            if(ve.hasVirtualLos || ve.aggroed){
                ve.worldYaw=std::atan2(headWorld.x-ve.worldFoot.x,headWorld.z-ve.worldFoot.z);
                ve.anatomy.facing_yaw=ve.worldYaw;
            }
            if(!ve.aggroed || dt<=0.f || paused || open || !player.champion.alive()){
                ve.gait=0.f;
                continue;
            }
            // Aggroed next-room enemy immediately reacts: flinches briefly on hit, then actively
            // charges through the open doorway into the player's room (or returns deliberate fire if ranged)!
            if(ve.anatomy.stagger_timer_s>0.f){
                ve.gait=0.f;
                if(ve.rangedWindupTimer>=0.f){
                    ve.rangedWindupTimer=-1.f;
                    releaseRangedToken(-100-int(vi),false);
                }
                continue;
            }
            if(cachedAdjIdx!=ve.destinationRoom){
                neighbour.enter(ve.destinationRoom);
                cachedAdjIdx=ve.destinationRoom;
            }
            const auto& adjRoom=neighbour.room();
            auto mapAdjToWorld=[&](Vec3 p){
                const Vec3 d=p-ve.landingCenter;
                const float x=iron::dot(d,ve.landingRight),z=iron::dot(d,ve.landingInward);
                return ve.gateCenter+ve.gateOutward*z+across*x+Vec3{0.f,d.y,0.f};
            };
            const bool houndVista=surgical::isHoundOrBeastSpecies(ve.id);
            const bool rangedVista=ve.anatomy.archetype.prefersRanged && !houndVista;
            const Vec3 veCenter=ve.worldFoot+Vec3{0.f,ve.height*.52f,0.f};
            const float distToPlayer=std::hypot(ve.worldFoot.x-headWorld.x,ve.worldFoot.z-headWorld.z);
            const int vistaSlot=-100-int(vi);

            // Ranged vista enemies can fire deliberate low-volume shots through the open doorway
            // obeying the exact same room-wide ranged shot token & windup tell!
            if(rangedVista && ve.hasVirtualLos && distToPlayer>=2.3f && distToPlayer<=10.5f){
                if(ve.rangedWindupTimer<0.f){
                    ve.rangedCooldown=std::max(0.f,ve.rangedCooldown-dt);
                    if(ve.rangedCooldown<=0.f && canClaimRangedToken(vistaSlot)){
                        claimRangedToken(vistaSlot);
                        ve.rangedWindupTimer=0.f;
                        ve.rangedWindupDuration=.62f;
                        emit(sfx::combat("cue_volley_tell"),veCenter,.82f,SoundPriority::Foreground);
                    }
                }else{
                    ve.rangedWindupTimer+=dt;
                    if(ve.rangedWindupTimer>=ve.rangedWindupDuration){
                        ve.rangedWindupTimer=-1.f;
                        releaseRangedToken(vistaSlot,true);
                        ve.rangedCooldown=2.95f+float(vi%3)*.40f;
                        const float speed=std::clamp(8.0f+distToPlayer*.30f,8.0f,12.2f);
                        const float flight=std::clamp(distToPlayer/speed,.36f,1.25f);
                        const Vec3 line=playerChest-veCenter;
                        const float dLine=std::max(.01f,length(line));
                        const Vec3 endPt=playerChest+line*(.85f/dLine);
                        const float totalDur=flight*((dLine+.85f)/dLine);
                        const auto style=toHostileStyle(surgical::classifyEnemyProjectile(ve.id,ve.actorId));
                        const int projDmg=std::clamp(int(std::lround(19.f*std::max(.75f,ve.anatomy.attackDamageMultiplier()))),16,22);
                        extraProjectiles.push_back(ExtraProjectile{veCenter,endPt,veCenter,0.f,totalDur,.095f,projDmg,style,false});
                        combat("enemies",ve.actorId,"attack",veCenter,.92f,false,ve.id);
                    }
                }
            }else if(ve.rangedWindupTimer>=0.f){
                ve.rangedWindupTimer=-1.f;
                releaseRangedToken(vistaSlot,false);
            }

            // Actively sprint/pursue toward the open doorway in adjRoom!
            const bool shouldAdvance=(!rangedVista) || !ve.hasVirtualLos || (distToPlayer>5.5f && ve.rangedWindupTimer<0.f);
            if(shouldAdvance){
                const Vec3 goalAdj=ve.landingCenter+ve.landingInward*.20f;
                const Vec3 toDoor{goalAdj.x-ve.adjFoot.x,0.f,goalAdj.z-ve.adjFoot.z};
                const float doorDist=length(toDoor);
                const float speedMps=houndVista?2.85f:
                    (ve.anatomy.archetype.archetype==surgical::EnemyArchetype::Skirmisher?2.55f:
                    (ve.anatomy.archetype.archetype==surgical::EnemyArchetype::Brute?1.75f:2.20f));
                if(doorDist>.05f){
                    const Vec3 dirAdj=toDoor*(1.f/doorDist);
                    const float stepM=std::min(doorDist,dt*speedMps);
                    Vec3 nextAdj=adjRoom.walk(ve.adjFoot,ve.adjFoot+dirAdj*stepM);
                    if(length(nextAdj-ve.adjFoot)<stepM*.25f){
                        // Try direct step toward landing center if corner-clipped
                        nextAdj=adjRoom.closest(ve.adjFoot+dirAdj*stepM);
                    }
                    nextAdj.y=adjRoom.height(nextAdj.x,nextAdj.z);
                    ve.adjFoot=nextAdj;
                    ve.adjYaw=std::atan2(dirAdj.x,dirAdj.z);
                    ve.worldFoot=mapAdjToWorld(ve.adjFoot);
                    ve.anatomy.foot=ve.worldFoot;
                    ve.anatomy.crawl_floor_y=ve.worldFoot.y;
                    ve.gait=1.f;
                    ve.adjLosToGate=true;
                    if(auto wit=dungeon->wounds.find(ve.originKey);wit!=dungeon->wounds.end()){
                        wit->second.x=ve.adjFoot.x;
                        wit->second.z=ve.adjFoot.z;
                        wit->second.yaw=ve.adjYaw;
                    }
                    savedAnatomy[ve.originKey]=ve.anatomy;
                }
                const float depthAfter=iron::dot(ve.worldFoot-ve.gateCenter,ve.gateOutward);
                if(!isSafeChamber(room) && depthAfter<=.72f){
                    // Seamless breach into player's current room as a live ExtraEnemy pursuer!
                    reclaimEvaporatedExtraEnemies();
                    Vec3 breachPos=ve.gateCenter-ve.gateOutward*.52f;
                    breachPos=clampEnemyToRoom(room,room.closest(breachPos),breachPos,ve.radius);
                    ve.anatomy.foot=breachPos;
                    ve.anatomy.crawl_floor_y=breachPos.y;
                    ve.anatomy.crawl_surface=surgical::CrawlSurface::Floor;
                    ve.anatomy.crawl_roll_rad=0.f;
                    ve.anatomy.crawl_elevation_m=0.f;
                    ve.anatomy.markEngaged(12.f);
                    if(spawnExtraEnemy(ve.id,breachPos,headWorld,ve.originKey,ve.groupKey,
                                       true,false,false,&ve.anatomy,ve.foe->health(),ve.actorId)){
                        if(ve.rangedWindupTimer>=0.f)releaseRangedToken(vistaSlot,false);
                        promotedIndices.push_back(vi);
                        combat("enemies",ve.actorId,"alert",breachPos,.95f,false,ve.id);
                        hint("ENEMY IN PURSUIT!");
                    }
                }
            }else{
                ve.gait=0.f;
            }
        }
        for(auto it=promotedIndices.rbegin();it!=promotedIndices.rend();++it){
            vistaEnemies.erase(vistaEnemies.begin()+ptrdiff_t(*it));
        }
    }
    void drawVistaEnemies(){
        if(!dungeon || vistaEnemies.empty())return;
        for(const auto& ve:vistaEnemies){
            // Never draw vista enemies or corpses without strict doorway LOS & portal clipping
            // (strictly portal-scissored vistaRelicGeometry, never unclipped world meshes!).
            if(!ve.hasVirtualLos)continue;
            if(ve.dead && ve.deathTime>kCorpseGibDuration+2.5f)continue;
            const auto* psxModel=(psx && psx->hasEnemy(ve.id))?&psx->enemyById(ve.id):psxEnemy(ve.originKey);
            if(psxModel){
                const float scale=psxScale(*psxModel,ve.height);
                const double atkSec=(ve.rangedWindupTimer>=0.f)?double(ve.rangedWindupTimer):-1.;
                const double stagSec=(ve.anatomy.isStaggered() || ve.flinchTimer>0.f)
                    ?double(std::max(ve.anatomy.stagger_timer_s,ve.flinchTimer)):-1.;
                const float frame=ve.dead
                    ?psxFrame(*psxModel,4,-1.,-1.,false,0.f,false,std::max(0.f,ve.deathTime))
                    :psxFrame(*psxModel,injuryStage(ve.foe->health(),ve.foe->maximumHealth()),atkSec,
                              stagSec,true,ve.aggroed?std::max(.65f,ve.gait):.15f,
                              (ve.foe->health()*2<=ve.foe->maximumHealth()) || ve.anatomy.isInjuredVisual());
                psxModel->place(vistaRelicGeometry[ve.destinationRoom],psxPose(ve.worldFoot,ve.worldYaw),frame,scale);
            }
            if(!ve.dead && ve.rangedWindupTimer>=0.f && !paused && !open){
                const melee::Plane viewerPlane(motion.head);
                const Vec3 castPt=ve.worldFoot+Vec3{0.f,ve.height*.72f,0.f};
                if(surgical::isPointInDirectFovCone(motion.head.p,viewerPlane.forward,castPt)){
                    const float u=std::clamp(ve.rangedWindupTimer/std::max(.10f,ve.rangedWindupDuration),0.f,1.f);
                    const float pulse=.5f+.5f*std::sin(float(worldAnimTime)*10.f);
                    const Vec3 toP=iron::unit((motion.head.p-Vec3{0,.26f,0})-castPt,{0,0,1});
                    melee::surgicalLimbTelegraph(meshes[meleeCueBatch],castPt,toP,viewerPlane,u,u>=.55f,false,pulse);
                    ++lastVistaLimbTelegraphs;
                }
            }
        }
    }
    bool boltInsideOpenVista(Vec3 a,Vec3 b,int* outDest=nullptr)const{
        if(!dungeon)return false;
        for(const auto& g:dungeon->art.vistas){
            if(g.destination<0)continue;
            const float dA=iron::dot(a-g.center,g.outward);
            const float dB=iron::dot(b-g.center,g.outward);
            if(dB<=.001f || dB>8.2f)continue;
            const Vec3 across{g.outward.z,0.f,-g.outward.x};
            Vec3 testPt=b;
            if(dA<=0.f && dB>0.f){
                const float t=std::clamp(-dA/std::max(1e-5f,dB-dA),0.f,1.f);
                testPt=a+(b-a)*t;
            }
            const float lat=std::abs(iron::dot(testPt-g.center,across));
            const float relY=testPt.y-g.center.y;
            if(lat<=g.halfWidth+.10f && relY>=-.10f && relY<=g.height+.10f){
                if(outDest)*outDest=g.destination;
                return true;
            }
        }
        return false;
    }
    bool hitVistaEnemy(VistaEnemy& ve,const std::string& weaponKey,bool isRanged,Vec3 hitPos,Vec3 dir,Ammo ammo,int baseDmg){
        if(!dungeon || ve.dead || !ve.foe || ve.foe->health()<=0)return false;
        const bool firstAggro=!ve.aggroed;
        const int dmg=std::max(8,baseDmg);
        ve.foe->restoreHealth(std::max(0,ve.foe->health()-dmg));
        ve.anatomy.hp=float(ve.foe->health());
        ve.anatomy.stagger_timer_s=std::max(ve.anatomy.stagger_timer_s,.38f);
        ve.flinchTimer=std::max(ve.flinchTimer,.42f);
        ve.aggroed=true;
        ve.pursuingToGate=true;
        ve.anatomy.struck_by_player=true;
        ve.anatomy.markEngaged(12.f);
        ve.worldYaw=std::atan2(motion.head.p.x-ve.worldFoot.x,motion.head.p.z-ve.worldFoot.z);
        ve.anatomy.facing_yaw=ve.worldYaw;
        if(ammo==Ammo::Cinder){
            ve.anatomy.cauterized_burning=true;
            ve.anatomy.burn_timer_s=std::max(ve.anatomy.burn_timer_s,3.5f);
        }
        // Alert sibling enemies in the same adjacent room so the entire vista group reacts!
        for(auto& other:vistaEnemies){
            if(&other!=&ve && !other.dead && other.destinationRoom==ve.destinationRoom){
                other.aggroed=true;
                other.pursuingToGate=true;
                other.anatomy.markEngaged(10.f);
            }
        }
        auto& w=dungeon->wounds[ve.originKey];
        w.health=ve.foe->health();
        w.x=ve.adjFoot.x;w.z=ve.adjFoot.z;w.yaw=ve.adjYaw;
        savedAnatomy[ve.originKey]=ve.anatomy;
        flash(true,isRanged?"player_shot":"player_blunt",hitPos,dir);
        flash(false,"weakpoint_hit",hitPos,iron::unit(dir,{0,0,-1})*-1.f);
        dungeon->spray.burst(hitPos,iron::unit(dir,{0,0,-1}),ve.worldFoot.y,
                             std::max(1,injuryStage(ve.foe->health(),ve.foe->maximumHealth())));
        if(!weaponKey.empty())combat("weapons",weaponKey,"hit",hitPos,.95f);
        combat("enemies",ve.actorId,ve.foe->health()?"stagger":"death",hitPos,1.f,false,ve.id);
        if(ve.foe->health()<=0){
            ve.dead=true;
            ve.deathTime=0.f;
            ve.aggroed=false;
            ve.pursuingToGate=false;
            dungeon->cleared.insert(ve.originKey);
            groupLootDropped.insert(ve.groupKey);
        }else if(firstAggro){
            combat("enemies",ve.actorId,"alert",hitPos,.92f,false,ve.id);
            hint("ENEMY ALERTED!");
        }
        return true;
    }
    // Active environmental traps (FlameJets, SpikePress, SwingingBlade) damage every
    // living enemy standing inside the active hazard volume (fire + Cinder burn DoT,
    // physical trauma + stagger/gibbing, zero out-of-playspace or off-screen phantom loot).
    void stepEnemyHazards(float dt,Vec3 headWorld){
        if(!dungeon || dt<=0.f)return;
        // NEVER tick room hazards on inactive/unentered rooms or before resident spawn settles!
        if(dungeon->builtRoom!=dungeon->layout.index() || dungeon->awaitingSpawn)return;
        for(float& cd:enemyHazardCooldown)if(cd>0.f)cd=std::max(0.f,cd-dt);
        const auto& room=dungeon->layout.room();
        if(!room.hazard)return;
        const auto& h=*room.hazard;
        if(h.kind!=dungeon::HazardKind::FlameJets &&
           h.kind!=dungeon::HazardKind::SpikePress &&
           h.kind!=dungeon::HazardKind::SwingingBlade)return;
        const float t=dungeon->layout.hazardMotion().time;
        const bool isFire=(h.kind==dungeon::HazardKind::FlameJets);
        const bool trapActive=(h.kind==dungeon::HazardKind::SwingingBlade)?true:h.active(t);
        if(!trapActive)return;

        auto hitsFoot=[&](Vec3 foot,float rad,bool crawling){
            if(h.kind==dungeon::HazardKind::SpikePress && crawling)return false;
            const float along=std::abs(h.longitudinal(foot));
            const float lat=h.lateral(foot);
            if(h.kind==dungeon::HazardKind::FlameJets){
                return along<=std::max(.22f,h.halfLength+rad*.45f) &&
                       std::abs(lat)<=h.halfWidth+rad*.35f;
            }
            if(h.kind==dungeon::HazardKind::SpikePress){
                return along<=std::max(.20f,h.halfLength+rad*.40f) &&
                       std::abs(lat)<=h.halfWidth+rad*.35f;
            }
            const float bobX=h.pendulumBobLocal(t).x;
            return along<=.24f+rad*.50f && std::abs(lat-bobX)<=.28f+rad*.55f;
        };

        auto applyToEnemy=[&](int slot,Encounter* foe,Vec3 foot,float height,float rad,
                              const std::string& actor,const std::string& psxId,
                              int originKey,int groupKey,bool isLead,bool isPartner,ExtraEnemy* extra){
            if(!foe || foe->health()<=0)return;
            if(extra && extra->roomIndex!=room.index)return;
            if(slot<0 || slot>=int(surgical::SurgicalEncounter::kMaxSlots))return;
            if(enemyHazardCooldown[size_t(slot)]>0.f)return;
            const Vec3 center=foot+Vec3{0.f,height*.52f,0.f};
            // Only damage enemies the player has engaged or can actually see in the active room
            // (never silently killing unseen enemies off-screen or up an unclimbed ladder!).
            const bool ladderBlocked=room.obstacle.kind==dungeon::BodyMove::Ladder &&
                !dungeon->layout.traversal().farSide && room.obstacle.side(foot)>.25f;
            if(ladderBlocked)return;
            const bool playerAware=surgicalEncounterLive || (foe->health()<foe->maximumHealth()) ||
                room.lineOfSight(headWorld,center);
            if(!playerAware)return;
            const auto* st=surgicalEncounter.slotState(slot);
            const bool crawling=(st && st->isWallOrCeilingCrawling()) ||
                                (extra && extra->anatomy.isWallOrCeilingCrawling());
            if(!hitsFoot(foot,rad,crawling))return;

            const int dmg=isFire?std::max(4,foe->maximumHealth()/4):std::max(6,foe->maximumHealth()/3);
            enemyHazardCooldown[size_t(slot)]=isFire?.85f:.95f;
            ++totalEnemyTrapHits;
            if(surgicalEnabled){
                // Sync BEFORE deducting HP so foe->health() and surgicalEncounter stay 1:1 in lockstep!
                syncSurgicalSlots();
                surgicalEncounter.applyTrapHazard(slot,isFire,float(dmg),3.5f,h.center);
            }
            foe->restoreHealth(std::max(0,foe->health()-dmg));
            if(surgicalEnabled){
                if(auto* updated=surgicalEncounter.slotStateMut(slot)){
                    if(foe->health()>0 && updated->hp<=0.f){
                        updated->hp=std::max(1.f,float(foe->health())*std::max(.25f,updated->archetype.hpMult));
                        updated->core_ruptured=false;
                    }
                    if(originKey>=0)savedAnatomy[originKey]=*updated;
                    if(extra)extra->anatomy=*updated;
                }
            }else if(extra){
                extra->anatomy.hp=float(foe->health());
                extra->anatomy.stagger_timer_s=std::max(extra->anatomy.stagger_timer_s,isFire?.55f:.70f);
                if(isFire){extra->anatomy.cauterized_burning=true;extra->anatomy.burn_timer_s=std::max(extra->anatomy.burn_timer_s,3.5f);}
                else extra->anatomy.bleed_timer_s=std::max(extra->anatomy.bleed_timer_s,4.0f);
            }

            flash(true,isFire?"player_shot":"player_blunt",center,iron::unit(foot-h.center,{0,1,0}));
            dungeon->spray.burst(center,iron::unit(center-h.center,{0,1,0}),foot.y,
                                 injuryStage(foe->health(),foe->maximumHealth()));
            combat("enemies",actor,foe->health()?"stagger":"death",center,1.f,false,psxId);

            if(isLead)rememberWound(false);
            else if(isPartner)rememberWound(true);
            else if(extra && extra->isPursuer && originKey>=0){
                auto& w=dungeon->wounds[originKey];
                w.health=foe->health();w.x=foot.x;w.z=foot.z;w.yaw=extra->yaw;
            }

            if(foe->health()<=0){
                if(isLead){
                    dungeon->attack.interrupt();
                    leadDeathTime=0.f;leadEvaporating=false;leadEvapTime=0.f;leadEvaporated=false;
                    leadDeathDir=iron::unit(Vec3{foot.x-h.center.x,0.f,foot.z-h.center.z},{0,0,-1});
                }else if(isPartner){
                    partnerDeathTime=0.f;partnerEvaporating=false;partnerEvapTime=0.f;partnerEvaporated=false;
                }else if(extra){
                    extra->deathTime=0.f;extra->evaporating=false;extra->evapTime=0.f;extra->evaporated=false;
                }
                if(originKey>=0)dungeon->cleared.insert(originKey);
                // Only drop reachable navigable loot if the player has LOS to this kill;
                // off-screen trap kills mark the group resolved so no unexplained phantom loot spawns!
                const bool visibleToPlayer=room.lineOfSight(headWorld,center);
                if(visibleToPlayer){
                    tryDropGroupLoot(groupKey,foot);
                }else if(groupKey>=0){
                    groupLootDropped.insert(groupKey);
                }
            }
        };

        if(dungeon->enemyPresent() && target && target->health()>0){
            const int k0=dungeon->residentKey(false);
            applyToEnemy(0,target.get(),dungeon->denizen,dungeon->enemyHeight,.34f,
                         dungeon->actorId(false),psxEnemyId(k0,0),k0,DungeonRun::woundRoom(k0),true,false,nullptr);
        }
        if(dungeon->partner && partnerTarget && partnerTarget->health()>0){
            const int k1=dungeon->residentKey(true);
            applyToEnemy(1,partnerTarget.get(),*dungeon->partner,enemyHeightFor(k1,0,1.80f),.34f,
                         dungeon->actorId(true),psxEnemyId(k1,0),k1,DungeonRun::woundRoom(k1),false,true,nullptr);
        }
        for(size_t ei=0;ei<extraEnemies.size();++ei){
            auto& ex=extraEnemies[ei];
            if(!ex.foe || ex.foe->health()<=0)continue;
            const std::string extraActor=(dungeon->actorId(false) && *dungeon->actorId(false))
                ?std::string(dungeon->actorId(false)):std::string("warden");
            applyToEnemy(2+int(ei),ex.foe.get(),ex.foot,ex.height,ex.radius,
                         extraActor,ex.id,ex.originKey,ex.groupKey,false,false,&ex);
        }
    }
    void syncSurgicalSlots(){
        if(!surgicalEnabled)return;
        auto scaledPool=[](const Encounter& foe,bool swarmer=false)->std::pair<float,float>{
            const float maxEnc=float(std::max(1,foe.maximumHealth()));
            const float surgMax=swarmer?34.f:std::clamp(maxEnc*1.70f,68.f,130.f);
            const float ratio=std::clamp(float(foe.health())/maxEnc,0.f,1.f);
            return {surgMax*ratio,surgMax};
        };
        if(!dungeon){
            if(target && target->health()>0){
                const auto [curHp,maxHp]=scaledPool(*target,false);
                surgicalEncounter.syncSlotPose(0,practiceBase,0.f,curHp,maxHp,1.80f);
            }else{
                surgicalEncounter.clearSlot(0);
            }
            for(int s=1;s<int(surgical::SurgicalEncounter::kMaxSlots);++s)surgicalEncounter.clearSlot(s);
            return;
        }
        auto& run=*dungeon;
        const int floorIdx=std::clamp(run.layout.room().level,0,7);
        const auto floorScale=surgical::floorDifficultyFor(floorIdx);
        auto rollElite=[&](int key,bool swarmer)->bool{
            if(swarmer || floorScale.eliteChance<=0.f)return false;
            return (float(chamberNoise(run.seed^0x454c4954u,run.layout.index()*37+key)%1000u)/1000.f)<floorScale.eliteChance;
        };
        if(floorBoss.active){
            if(!floorBoss.defeated){
                surgicalEncounter.syncBossPose(0,floorBoss.foot,floorBoss.yaw,floorBoss.floor,floorBoss.height);
                syncBossZonesToTags();
            }else{
                surgicalEncounter.clearSlot(0);
            }
        }else if(run.inhabited && target){
            const bool isMimicLead=(run.mimic.active>=0);
            const int k0=isMimicLead?(-10000-run.mimic.active):run.residentKey();
            const bool leadSwarm=!isMimicLead && isLeadSwarmer();
            const auto arch=isMimicLead
                ?surgical::ArchetypeStats{surgical::EnemyArchetype::Brute,1.15f,1.0f,1.45f,1.25f,2.05f,false,1.25f}
                :enemyArchetypeFor(k0,0);
            const float h=isMimicLead?1.25f:enemyHeightFor(k0,0,run.enemyHeight);
            if(!surgicalEncounter.slotState(0)){
                if(!isMimicLead){
                    if(auto it=savedAnatomy.find(k0);it!=savedAnatomy.end()){
                        surgicalEncounter.restoreSlot(0,it->second,run.denizen,run.enemyYaw);
                    }
                }
            }
            const auto [curHp,maxHp]=scaledPool(*target,leadSwarm);
            surgicalEncounter.syncSlotPose(0,run.denizen,run.enemyYaw,curHp,maxHp,h,arch,leadSwarm,floorIdx,rollElite(k0,leadSwarm));
            if(target->health()<=0){
                if(auto* deadSt=surgicalEncounter.slotStateMut(0); deadSt && deadSt->isWallOrCeilingCrawling()){
                    deadSt->groundToFloor(run.denizen.y);
                }
            }
        }else{
            surgicalEncounter.clearSlot(0);
        }
        if(run.inhabited && run.partner && partnerTarget){
            const int k1=run.residentKey(true);
            const auto pArch=enemyArchetypeFor(k1,0);
            const float ph=enemyHeightFor(k1,0,1.80f);
            if(!surgicalEncounter.slotState(1)){
                if(auto it=savedAnatomy.find(k1);it!=savedAnatomy.end()){
                    surgicalEncounter.restoreSlot(1,it->second,*run.partner,run.partnerYaw);
                }
            }
            const auto [curHp,maxHp]=scaledPool(*partnerTarget,false);
            surgicalEncounter.syncSlotPose(1,*run.partner,run.partnerYaw,curHp,maxHp,ph,pArch,false,floorIdx,rollElite(k1,false));
        }else{
            surgicalEncounter.clearSlot(1);
        }
        const auto& curRoom=run.layout.room();
        for(size_t i=0;i<surgical::SurgicalEncounter::kMaxSlots-2;++i){
            const int slot=2+int(i);
            if(i<extraEnemies.size() && extraEnemies[i].foe && extraEnemies[i].foe->health()>0){
                auto& e=extraEnemies[i];
                if(!surgicalEncounter.slotState(slot)){
                    surgicalEncounter.restoreSlot(slot,e.anatomy,e.foot,e.yaw);
                }else{
                    // Propagate ExtraEnemy's authoritative wall/floor crawl transition, stagger,
                    // parry counter window, and engagement state INTO surgicalEncounter BEFORE syncSlotPose
                    // so grounding a wall crawler in stepExtraEnemies is NEVER clobbered back into mid-air!
                    if(auto* stMut=surgicalEncounter.slotStateMut(slot)){
                        stMut->crawl_surface=e.anatomy.crawl_surface;
                        stMut->crawl_roll_rad=e.anatomy.crawl_roll_rad;
                        stMut->crawl_elevation_m=e.anatomy.crawl_elevation_m;
                        stMut->crawl_floor_y=e.foot.y;
                        stMut->crawl_wall_point=e.anatomy.crawl_wall_point;
                        stMut->crawl_wall_normal=e.anatomy.crawl_wall_normal;
                        stMut->crawl_has_wall_anchor=e.anatomy.crawl_has_wall_anchor;
                        stMut->fell_from_crawl=stMut->fell_from_crawl || e.anatomy.fell_from_crawl;
                        stMut->stagger_timer_s=std::max(stMut->stagger_timer_s,e.anatomy.stagger_timer_s);
                        stMut->poise_cooldown_s=std::max(stMut->poise_cooldown_s,e.anatomy.poise_cooldown_s);
                        stMut->parry_counter_timer_s=std::max(stMut->parry_counter_timer_s,e.anatomy.parry_counter_timer_s);
                        stMut->engaged_with_player=stMut->engaged_with_player || e.anatomy.engaged_with_player;
                        stMut->engagement_timer_s=std::max(stMut->engagement_timer_s,e.anatomy.engagement_timer_s);
                        if(stMut->isWallOrCeilingCrawling()){
                            validateCrawlerSurface(curRoom,e.foot,e.yaw,*stMut,.46f);
                        }
                    }
                    const auto arch=surgical::archetypeForEnemy(e.id,false);
                    const auto [curHp,maxHp]=scaledPool(*e.foe,e.isSwarm);
                    surgicalEncounter.syncSlotPose(slot,e.foot,e.yaw,curHp,maxHp,e.height,arch,e.isSwarm,floorIdx,e.anatomy.is_elite);
                }
                if(auto* stMut=surgicalEncounter.slotStateMut(slot)){
                    if(stMut->isWallOrCeilingCrawling()){
                        validateCrawlerSurface(curRoom,e.foot,e.yaw,*stMut,.46f);
                    }
                    e.anatomy=*stMut;
                }
            }else{
                surgicalEncounter.clearSlot(slot);
            }
        }
    }
    surgical::SurgicalHitResult applySurgicalStrike(int slot,const std::string& weaponKey,
                                                    bool isRanged,bool isThrust,
                                                    Vec3 segA,Vec3 segB,Vec3 weaponFwd,Vec3 weaponUp,
                                                    std::optional<Ammo> ammo,
                                                    float baseHpDmg,float baseSeverDmg,
                                                    Encounter& foe,
                                                    std::optional<Vec3> explicitCutDir=std::nullopt,
                                                    bool isBluntButtstock=false){
        surgical::SurgicalHitResult res{};
        if(!surgicalEnabled)return res;
        syncSurgicalSlots();
        auto* preMut=surgicalEncounter.slotStateMut(slot);
        // Even if the raw hit (e.g. target->hit()) already reduced HP to 0 before surgical
        // sync ran, ALWAYS detach any wall/ceiling-mounted crawler onto the floor!
        if(preMut && !preMut->alive() && preMut->isWallOrCeilingCrawling()){
            const float floorY=dungeon?dungeon->layout.room().height(preMut->foot.x,preMut->foot.z):preMut->crawl_floor_y;
            preMut->crawl_surface=surgical::CrawlSurface::Floor;
            preMut->crawl_roll_rad=0.f;
            preMut->crawl_elevation_m=0.f;
            preMut->foot.y=floorY;
            if(slot==0 && dungeon)dungeon->denizen.y=floorY;
            else if(slot>=2 && size_t(slot-2)<extraEnemies.size())extraEnemies[size_t(slot-2)].foot.y=floorY;
            foley("land",preMut->foot,.95f,SoundPriority::Foreground);
            hint("CRAWLER DISLODGED!");
            res.triggeredCrawlFall=true;
            res.enemyKilled=true;
            return res;
        }
        const auto* st=surgicalEncounter.slotState(slot);
        if(!st || !st->alive())return res;
        const bool twoHand=!weaponKey.empty() && inv.definition(weaponKey).twoHanded;
        const auto prof=isBluntButtstock
            ?surgical::buttstockBluntProfile()
            :surgical::profileForWeapon(weaponKey,isRanged,twoHand);
        const float eyeY=previousStageHead.y>.3f?previousStageHead.y:1.66f;
        const auto zone=isRanged
            ?surgical::SurgicalEncounter::pickRangedZone(*st,segA,segB,eyeY)
            :surgical::SurgicalEncounter::pickMeleeZone(*st,segA,segB,isThrust,eyeY,prof.preferred_zone);

        // Floor Boss Counter-Interrupt check (e.g. striking/shooting HeadBell or telegraphing
        // limb during an InterruptibleBellToll windup cancels the attack, triggers 0.32x bullet-time,
        // staggers the boss, and opens its short full-damage weakpoint exposure window!).
        if(slot==0 && floorBoss.active && !floorBoss.defeated &&
           floorBoss.attackTimer>=floorBoss.attackWindup*.15f && !floorBoss.attackImpactDone &&
           floorBoss.currentPattern.response==surgical::BossCounterResponse::CounterInterrupt){
            if(zone==floorBoss.currentPattern.telegraph_zone || zone==surgical::HitZone::HeadBell){
                if(auto* bossSt=surgicalEncounter.slotStateMut(0); bossSt && bossSt->is_boss){
                    floorBoss.attackTimer=-1.f;
                    floorBoss.attackImpactDone=true;
                    floorBoss.attackInterrupted=true;
                    floorBoss.comboBeatsRemaining=0;
                    floorBoss.attackRest=1.45f;
                    bossSt->tryApplyStagger(2.05f,true,1.6f);
                    bossSt->openBossWeakpointWindow(floorBoss.currentPattern.exposure_duration_s);
                    surgicalBulletTime.triggerBurst(1.40f,.32f,.40f);
                    const Vec3 intPos=bossSt->zoneWorldPos(zone);
                    flash(false,"stagger_break",intPos,iron::unit(motion.head.p-intPos,{0,0,1}));
                    emit(sfx::combat("contact_counter_strike"),intPos,1.f,SoundPriority::Foreground);
                }
            }
        }

        surgical::SurgicalHitInput in{};
        in.slot=slot;
        in.zone=zone;
        in.hitPoint=segB;
        in.cutDir=iron::unit(explicitCutDir.value_or(segB-segA),weaponFwd);
        in.weaponForward=iron::unit(weaponFwd,{0,0,-1});
        in.weaponUp=iron::unit(weaponUp,{0,1,0});
        in.playerHeadWorld=motion.head.p;
        in.playerEyeHeightM=eyeY;
        in.baseHpDamage=std::max(1.f,baseHpDmg);
        in.baseSeverDamage=isBluntButtstock?0.f:std::max(4.f,baseSeverDmg);
        in.isRanged=isRanged;
        in.isThrust=isThrust;
        in.isBluntButtstock=isBluntButtstock;
        in.ammo=ammo;
        in.profile=prof;
        res=surgicalEncounter.applyHit(in);
        auto* stMut=surgicalEncounter.slotStateMut(slot);
        if(slot==0 && floorBoss.active){
            floorBoss.lastHitWasChip=res.armoredChipHit;
            if(res.armoredChipHit){
                const Vec3 zp=stMut?stMut->zoneWorldPos(zone):segB;
                const Vec3 n=iron::unit(motion.head.p-zp,{0.f,0.f,1.f});
                floorBoss.chipSparkTimer=.42f;
                floorBoss.chipSparkPos=zp;
                floorBoss.chipSparkNormal=n;
                flash(false,"intercept_spark",zp,n);
                emit(sfx::combat("contact_parry_steel"),zp,.54f,SoundPriority::Normal);
            }
        }
        // Any hit (melee or ranged) on a wall/ceiling-mounted crawler IMMEDIATELY
        // detaches & drops it onto the floor so crawlers NEVER get stuck invincible on walls!
        if(stMut && stMut->isWallOrCeilingCrawling()){
            const float floorY=dungeon?dungeon->layout.room().height(stMut->foot.x,stMut->foot.z):stMut->crawl_floor_y;
            if(stMut->triggerCrawlFall(floorY)){
                res.triggeredCrawlFall=true;
                res.fallDamage=stMut->crawl_fall_damage;
                res.hpDamage+=res.fallDamage;
                if(stMut->hp<=0.f)res.enemyKilled=true;
            }
            if(slot==0 && dungeon)dungeon->denizen.y=floorY;
            else if(slot>=2 && size_t(slot-2)<extraEnemies.size())extraEnemies[size_t(slot-2)].foot.y=floorY;
        }
        if(res.triggeredCrawlFall){
            const Vec3 fallPos=stMut?stMut->foot:st->foot;
            foley("land",fallPos,.95f,SoundPriority::Foreground);
            hint("CRAWLER DISLODGED!");
        }
        if(res.disarmedPrimary && slot==0 && dungeon){
            if(dungeon->attack.seconds<.08)dungeon->attack.interrupt();
            hint("WEAPON ARM SEVERED");
        }else if(res.crippledLegs){
            hint("LEGS CRIPPLED  EXECUTE");
        }else if(res.shatteredBell){
            hint("HEAD BELL SHATTERED");
        }else if(res.triggeredRupture){
            hint(res.tag=="+COUP DE GRACE"?"COUP DE GRACE":"CORE SEAL RUPTURED");
        }
        if(slot==0 && floorBoss.active){
            onBossLimbSevered(res);
        }
        if(res.triggeredRupture || res.enemyKilled || (stMut && stMut->hp<=0.f)){
            res.enemyKilled=true;
            foe.restoreHealth(0);
            if(slot==0 && floorBoss.active){
                onFloorBossDefeated();
                return res;
            }
            if(stMut){
                const float floorY=dungeon?dungeon->layout.room().height(stMut->foot.x,stMut->foot.z):stMut->crawl_floor_y;
                stMut->crawl_surface=surgical::CrawlSurface::Floor;
                stMut->crawl_roll_rad=0.f;
                stMut->crawl_elevation_m=0.f;
                stMut->foot.y=floorY;
            }
            if(slot==0 && dungeon){
                dungeon->attack.interrupt();
                leadDeathTime=0.f;leadEvaporating=false;leadEvapTime=0.f;leadEvaporated=false;
                leadDeathDir=iron::unit(Vec3{dungeon->denizen.x-motion.head.p.x,0,dungeon->denizen.z-motion.head.p.z},{0,0,-1});
            }else if(slot==1 && dungeon){
                partnerDeathTime=0.f;partnerEvaporating=false;partnerEvapTime=0.f;partnerEvaporated=false;
                dropResidentLoot(true);
            }else if(slot>=2 && size_t(slot-2)<extraEnemies.size()){
                auto& ex=extraEnemies[size_t(slot-2)];
                ex.deathTime=0.f;ex.evaporating=false;ex.evapTime=0.f;ex.evaporated=false;
                if(ex.isMimic && dungeon){
                    if(dungeon->mimic.defeated.insert(ex.mimicKey).second){
                        dungeon->mimic.health[ex.mimicKey]=0;
                        emit(sfx::enemy("mimic_defeat"),ex.foot+Vec3{0,.5f,0},.95f,SoundPriority::Foreground);
                        resolveChest(ex.mimicSecond);
                    }
                }else{
                    if(ex.isPursuer && ex.originKey>=0 && dungeon)dungeon->cleared.insert(ex.originKey);
                    tryDropGroupLoot(ex.groupKey,ex.foot);
                }
            }
            if(liveSwarmEnemyCount()<=0 || activeLivingEnemyCount()<=0)cancelSwarmState(true);
        }else if(stMut && res.hpDamage>0.f){
            // Keep Encounter HP proportionally synced with SurgicalEncounter HP on every hit!
            const float ratio=std::clamp(stMut->hp/std::max(1.f,stMut->max_hp),0.f,1.f);
            int desiredHp=std::clamp(int(std::ceil(ratio*float(foe.maximumHealth()))),1,foe.maximumHealth());
            if(res.hpDamage>=1.f && foe.health()>1 && desiredHp>=foe.health())desiredHp=foe.health()-1;
            if(desiredHp<foe.health())foe.restoreHealth(desiredHp);
        }
        // Immediately persist anatomy & wound state so damage/severed limbs NEVER reset on room change!
        if(dungeon){
            if(slot==0){
                if(floorBoss.active){
                    if(const auto* cur=surgicalEncounter.slotState(0))savedAnatomy[floorBoss.roomIndex]=*cur;
                }else{
                    if(dungeon->mimic.active<0){
                        if(const auto* cur=surgicalEncounter.slotState(0))savedAnatomy[dungeon->residentKey(false)]=*cur;
                    }
                    rememberWound(false);
                }
            }else if(slot==1){
                if(const auto* cur=surgicalEncounter.slotState(1))savedAnatomy[dungeon->residentKey(true)]=*cur;
                rememberWound(true);
            }else if(slot>=2 && size_t(slot-2)<extraEnemies.size()){
                auto& ex=extraEnemies[size_t(slot-2)];
                if(const auto* cur=surgicalEncounter.slotState(slot))ex.anatomy=*cur;
                if(ex.isPursuer && ex.originKey>=0){
                    savedAnatomy[ex.originKey]=ex.anatomy;
                    const int loc=DungeonRun::woundRoom(ex.originKey);
                    if(dungeon::DungeonLayout::residentRoom(loc) || dungeon->awakenedMirrors.contains(ex.originKey)){
                        const int maxSpeciesHp=balance.enemy(dungeon->awakenedMirrors.contains(ex.originKey)?"warden":dungeonDenizen(dungeon->speciesAt(ex.originKey))).at("health").get<int>();
                        auto& w=dungeon->wounds[ex.originKey];
                        w.health=std::clamp(ex.foe->health(),0,maxSpeciesHp);
                        if(loc==dungeon->layout.index()){w.x=ex.foot.x;w.z=ex.foot.z;w.yaw=ex.yaw;}
                        if(w.health<=0)dungeon->cleared.insert(ex.originKey);
                    }
                }
            }
        }
        if(res.triggeredSever){
            const Vec3 zp=st->zoneWorldPos(zone);
            flash(false,res.triggeredRupture?"stagger_break":"weakpoint_hit",zp,zp-motion.head.p);
            if(dungeon)rupture(zp,iron::unit(zp-motion.head.p),st->foot.y,res.triggeredRupture?4:3);
            emit(sfx::combat(res.counterBonus?"contact_counter_strike":
                             (res.triggeredRupture?"contact_point_weakpoint":"contact_blunt_stagger")),
                 zp,1.f,SoundPriority::Foreground);
            // Limb sever / counter-dismemberment triggers crisp surgical follow-through bullet-time!
            surgicalBulletTime.triggerBurst(res.counterBonus?1.25f:1.05f,res.counterBonus?.36f:.42f,.30f);
        }else if(res.counterBonus){
            const Vec3 zp=st->zoneWorldPos(zone);
            emit(sfx::combat("contact_counter_strike"),zp,.95f,SoundPriority::Foreground);
            surgicalBulletTime.triggerBurst(.85f,.42f,.28f);
        }
        return res;
    }
    bool isEngagedWithPlayer(int slot)const{
        const auto* st=surgicalEncounter.slotState(slot);
        if(!st || !st->alive())return false;
        if(dungeon && isSafeChamber(dungeon->layout.room()))return false;
        const Vec3 center=st->foot+iron::rotate(st->orientation(),Vec3{0.f,st->height_m*.55f,0.f});
        const Vec3 delta=center-motion.head.p;
        const float dist=length(delta);
        const float maxEngageDist=(slot==0 && floorBoss.active && !floorBoss.defeated)?18.f:8.5f;
        if(dist>maxEngageDist)return false;
        if(dungeon && !dungeon->layout.room().lineOfSight(motion.head.p,center))return false;
        if(slot==0 && floorBoss.active && !floorBoss.defeated)return true;
        // Strict per-enemy engagement gate: an enemy shows weak points ONLY when actively
        // engaged with the player (struck/damaged, actively telegraphing/attacking, or locked
        // in active confrontation — NEVER on unengaged, distant, sleeping, or peripheral foes!).
        const bool struck=st->struck_by_player || st->detached_parts>0 ||
                          st->hp<st->max_hp-.5f || st->stagger_timer_s>0.f ||
                          st->parry_counter_timer_s>0.f;
        bool activelyAttacking=false;
        bool closeConfrontation=false;
        if(slot==0){
            if(!dungeon){
                activelyAttacking=(target && target->exposed());
                closeConfrontation=(dist<=2.65f);
            }else{
                activelyAttacking=(dungeon->attack.seconds>=0.f || (target && target->exposed()));
                closeConfrontation=(!dungeon->awaitingApproach &&
                    dungeon->reaction.mode!=LightBehaviour::Idle && dist<=2.75f);
            }
        }else if(slot==1){
            const bool pHurt=(partnerTarget && partnerTarget->health()<partnerTarget->maximumHealth());
            activelyAttacking=pHurt;
            closeConfrontation=(dungeon && !dungeon->awaitingApproach && dist<=2.75f);
        }else if(slot>=2 && size_t(slot-2)<extraEnemies.size()){
            const auto& ex=extraEnemies[size_t(slot-2)];
            activelyAttacking=(ex.windupTimer>=0.f || ex.breachingWindow ||
                               (ex.foe && ex.foe->health()<ex.foe->maximumHealth()));
            closeConfrontation=(dist<=2.75f);
        }
        if(struck || activelyAttacking || closeConfrontation)return true;
        // Timed engagement (e.g. triggered when entering active combat with THIS specific enemy)
        // requires the enemy to stay within active confrontation reach (<= 4.2 m) and in front!
        if(st->engaged_with_player && st->engagement_timer_s>0.f && dist<=4.2f){
            const Vec3 viewFwd=iron::unit(rotate(motion.head.q,{0.f,0.f,-1.f}),{0.f,0.f,-1.f});
            const Vec3 dir=delta*(1.f/std::max(1e-4f,dist));
            return iron::dot(dir,viewFwd)>0.10f;
        }
        return false;
    }
    bool isSlotInDismembermentFov(int slot)const{
        if(!dungeon || city)return false;
        const auto* st=surgicalEncounter.slotState(slot);
        if(!st || !st->alive())return false;
        const Vec3 headForward=iron::unit(rotate(motion.head.q,{0.f,0.f,-1.f}),{0.f,0.f,-1.f});
        return surgical::isEnemyInDirectFovCone(*st,motion.head.p,headForward);
    }
    void drawSurgicalOverlay(){
        lastWeakPointMarkers.fill(0);
        attackingLimbTelegraphFrame.fill(false);
        // Strictly suppress ALL surgical dismemberment guides & telegraphs in the City Hub,
        // when paused, when backpack is open, or during the atmospheric Death Screen!
        if(!surgicalEnabled || paused || open || !dungeon || city || deathScreen.active)return;
        syncSurgicalSlots();
        auto& cue=meshes[meleeCueBatch];
        auto& flat=meshes[flatBatch];
        const melee::Plane viewerPlane(motion.head);
        const Vec3 headPos=motion.head.p;
        const Vec3 headForward=viewerPlane.forward;
        const float pulse=.5f+.5f*std::sin(float(worldAnimTime)*7.f);
        for(int s=0;s<int(surgical::SurgicalEncounter::kMaxSlots);++s){
            const auto* st=surgicalEncounter.slotState(s);
            if(!st || !st->alive())continue;
            // Keep cinematic boss intro & stage transition framing clean of surgical overlay clutter
            if(s==0 && floorBoss.active && (floorBoss.introActive || floorBoss.stageTransitionActive))continue;
            if(!isEngagedWithPlayer(s))continue;
            // Strict direct central FOV cone gate: dismemberment guides & limb telegraphs render
            // ONLY on engaged enemies the player is directly looking toward (zero peripheral/behind clutter).
            if(!surgical::isEnemyInDirectFovCone(*st,headPos,headForward))continue;
            const bool isLiveBoss=(s==0 && floorBoss.active && !floorBoss.defeated && st->is_boss);
            const bool bossWpExposed=(isLiveBoss && st->isBossWeakpointExposed());
            const bool exposed=st->coreSealExposed();
            size_t drawnForSlot=0;
            for(size_t zi=0;zi<static_cast<size_t>(surgical::HitZone::Count);++zi){
                const auto z=static_cast<surgical::HitZone>(zi);
                const auto& zs=st->zone(z);
                if(!zs.enabled || zs.severed)continue;
                const Vec3 zonePos=st->zoneWorldPos(z);
                if(!surgical::isZoneInDirectFovCone(headPos,headForward,zonePos,st->zoneWorldRadius(z)))continue;
                if(isLiveBoss){
                    const bool activeStageWp=st->isBossActiveWeakpoint(z);
                    if(bossWpExposed && activeStageWp){
                        // Vivid golden weakpoint flare ONLY on current stage's active weakpoint(s)
                        // inside the player's 27 deg direct FOV cone!
                        const Vec3 strikeDir=iron::unit((motion.head.p-Vec3{0,.26f,0})-zonePos,{0,0,1});
                        melee::surgicalLimbTelegraph(cue,zonePos,strikeDir,viewerPlane,1.f,true,true,pulse);
                        melee::surgicalZoneMarker(
                            cue,zonePos,st->zonePlaneNormalWorld(z),viewerPlane,
                            (z==surgical::HitZone::OffhandArm)?1:int(zi),
                            zs.integrityFraction(),true,zs.bile_softened,
                            true,st->grounded_coup_de_grace_open,pulse);
                        ++drawnForSlot;
                    }else if(!bossWpExposed){
                        // Subtle muted armored reticle when weakpoint window is closed
                        const int markerKind=(z==surgical::HitZone::OffhandArm)?1:int(zi);
                        melee::surgicalZoneMarker(
                            cue,zonePos,st->zonePlaneNormalWorld(z),viewerPlane,
                            markerKind,zs.integrityFraction(),false,zs.bile_softened,
                            false,false,pulse*.25f);
                        ++drawnForSlot;
                    }
                    continue;
                }
                const int markerKind=(z==surgical::HitZone::OffhandArm)?1:int(zi);
                melee::surgicalZoneMarker(
                    cue,zonePos,st->zonePlaneNormalWorld(z),viewerPlane,
                    markerKind,zs.integrityFraction(),exposed,zs.bile_softened,
                    zs.seam_revealed,st->grounded_coup_de_grace_open,pulse);
                ++drawnForSlot;
            }
            lastWeakPointMarkers[size_t(s)]=drawnForSlot;
            // Diegetic Attacking-Limb Telegraph & Counter-Opening Golden Limb Glint
            // (replaces legacy rhythm BLOCK/CUT/DODGE HUD bars with world-anchored limb tells!)
            bool windingUp=false;
            float windupProgress=0.f;
            bool parryWindowOpen=false;
            if(isLiveBoss){
                if(floorBoss.attackTimer>=0.f && !floorBoss.attackImpactDone){
                    windingUp=true;
                    windupProgress=std::clamp(floorBoss.attackTimer/std::max(.10f,floorBoss.attackWindup),0.f,1.f);
                    parryWindowOpen=(windupProgress>=.48f);
                }
            }else if(s==0 && dungeon && dungeon->enemyPresent() && dungeon->attack.seconds>=0 &&
               (!dungeon->attack.meleeResolved || !dungeon->attack.released)){
                const auto& move=attacks.at("actors").at(dungeon->actorId()).at(dungeon->attack.counter?"counter":"attack");
                const float release=std::max(1.f,move.at("activeFrames")[0].get<float>());
                const float frame=float(dungeon->attack.seconds*30.);
                if(!move.contains("pattern") || !dungeon->attack.released){
                    windingUp=true;
                    windupProgress=std::clamp(frame/release,0.f,1.f);
                    parryWindowOpen=(windupProgress>=.52f);
                }
            }else if(s>=2 && size_t(s-2)<extraEnemies.size()){
                const auto& ex=extraEnemies[size_t(s-2)];
                if(ex.windupTimer>=0.f && ex.foe && ex.foe->health()>0){
                    windingUp=true;
                    windupProgress=std::clamp(ex.windupTimer/std::max(.10f,ex.windupDuration),0.f,1.f);
                    parryWindowOpen=(windupProgress>=.52f);
                }else if(ex.rangedWindupTimer>=0.f && ex.foe && ex.foe->health()>0){
                    windingUp=true;
                    windupProgress=std::clamp(ex.rangedWindupTimer/std::max(.10f,ex.rangedWindupDuration),0.f,1.f);
                    parryWindowOpen=(windupProgress>=.55f);
                }
            }
            const bool counterOpen=isLiveBoss?bossWpExposed:st->isCounterOpen();
            if(windingUp || (!isLiveBoss && counterOpen)){
                auto atkZone=isLiveBoss
                    ?floorBoss.currentPattern.telegraph_zone
                    :((!st->zone(surgical::HitZone::WeaponArm).severed)
                        ?surgical::HitZone::WeaponArm
                        :((st->zone(surgical::HitZone::OffhandArm).enabled && !st->zone(surgical::HitZone::OffhandArm).severed)
                            ?surgical::HitZone::OffhandArm
                            :(!st->zone(surgical::HitZone::HeadBell).severed?surgical::HitZone::HeadBell:surgical::HitZone::CoreSeal)));
                if(st->zone(atkZone).severed)atkZone=surgical::HitZone::CoreSeal;
                const Vec3 limbPos=st->zoneWorldPos(atkZone);
                const Vec3 strikeDir=iron::unit((motion.head.p-Vec3{0,.26f,0})-limbPos,{0,0,1});
                melee::surgicalLimbTelegraph(cue,limbPos,strikeDir,viewerPlane,
                                             windupProgress,parryWindowOpen,counterOpen,pulse);
                attackingLimbTelegraphFrame[size_t(s)]=true;
            }else if(isLiveBoss && bossWpExposed){
                attackingLimbTelegraphFrame[size_t(s)]=true;
            }
        }
        // Floating surgical text callouts are suppressed for a cleanly diegetic VR view.
        for(const auto& burst:surgicalEncounter.severBursts){
            combatfx::surgicalSeverBurst(flat,burst.pos,burst.planeNormal,burst.cutDir,
                                         burst.isRupture,burst.age,burst.duration);
        }
        for(const auto& part:surgicalEncounter.detachedParts){
            combatfx::detachedLimbPiece(flat,part.pos,part.spinAxis,part.angle,int(part.zone));
        }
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
               grip[h].rifleLever.progress()>.01f ||
               grip[h].leverOpenProgress>.01f ||
               grip[h].leverLockedOpen)return true;
        }
        return false;
    }
    void enemyAttacks(float dt){
        auto& run=*dungeon;
        auto& clock=run.attack;
        if(!run.enemyPresent() || !player.champion.alive() || isSafeChamber(run.layout.room())){clock.interrupt();return;}
        const surgical::AnatomyState* surg0=surgicalEnabled?surgicalEncounter.slotState(0):nullptr;
        // Committed attack poise: once a lead enemy has begun its strike tell in surgical mode,
        // non-parry staggers do NOT cancel its swing — the player must actively parry or dodge!
        const bool leadCommittedSwing=(clock.seconds>=.08);
        if(surgicalEnabled && surg0){
            if(surg0->stagger_timer_s>0.f && (!leadCommittedSwing || surg0->parry_counter_timer_s>0.f)){
                if(clock.seconds>=0){
                    releaseMeleeToken(0,false);
                    releaseRangedToken(0,false);
                }
                clock.interrupt();
                leadStrikeStartSeeded=false;
                return;
            }
        }
        const std::string id=run.actorId();
        const std::string leadPsxId=psxEnemyId(run.residentKey(false),0);
        const bool leadIsHound=surgicalEnabled && surgical::isHoundOrBeastSpecies(leadPsxId.empty()?std::string_view(id):std::string_view(leadPsxId));
        const bool leadPrefersRanged=surgicalEnabled && !leadIsHound && surg0 && surg0->archetype.prefersRanged;
        const auto& actor=attacks.at("actors").at(id);
        const Vec3 chest=motion.head.p-Vec3{0,.26f,0};
        const auto& room=run.layout.room();
        const Vec3 enemyEye=targetCenter();
        const bool visible=room.lineOfSight(enemyEye,chest) || room.lineOfSight(run.denizen+Vec3{0,.95f,0},chest);
        const float range=std::hypot(chest.x-run.denizen.x,chest.z-run.denizen.z);
        const bool leadCrawling=(surg0 && surg0->alive() && surg0->isWallOrCeilingCrawling());
        const float archHeight=surg0?surg0->height_m:run.enemyHeight;
        const float meleeReach=surgicalEnabled
            ?(leadCrawling?2.32f:std::clamp(1.88f+(archHeight-1.80f)*.35f,1.84f,2.20f))
            :1.35f;
        bool began=false;
        if(clock.seconds<0){
            const bool nextCounter=(id=="bridle_hound" || residentStage()>=2) && clock.serial%2==1;
            const auto& next=actor.at(nextCounter?"counter":"attack");
            const bool nextIsRanged=!leadIsHound && (next.contains("pattern") || leadPrefersRanged);
            // In surgical mode, an alert melee enemy already in strike range does not wait
            // passively for 1.5 s before its opening swing — cap initial melee rest cleanly!
            // Ranged enemies keep deliberate low-volume pacing (never instant frame-1 danmaku!).
            if(surgicalEnabled && !nextIsRanged && clock.serial==0 && visible && range<=meleeReach && clock.rest>.15f)
                clock.rest=.15f;
            clock.rest-=dt;
            const float castRange=surgicalEnabled
                ?std::max(11.5f,attacks.at("maxCastRangeM").get<float>())
                :attacks.at("maxCastRangeM").get<float>();
            const float reach=nextIsRanged?castRange:meleeReach;
            const bool passingTurn=run.yieldAttackTurn && run.partner && partnerTarget && partnerTarget->health()>0 &&
                (room.lineOfSight(chest,*run.partner) || clock.rest>-5.f);
            const bool beatReady=surgicalEnabled?true:cadence::crossed(run.time,dt);
            const bool closeOrStruck=surgicalEnabled && (range<=meleeReach ||
                (surg0 && (surg0->struck_by_player || surg0->engaged_with_player)) ||
                (target && target->health()<target->maximumHealth()));
            const bool modeReady=surgicalEnabled
                ?(closeOrStruck || run.reaction.mode!=LightBehaviour::Retreat)
                :(run.reaction.mode==LightBehaviour::Pursue || run.reaction.mode==LightBehaviour::Investigate);
            const bool notStunned=surgicalEnabled?true:!target->exposed();
            const bool tokenOk=nextIsRanged
                ?(!surgicalEnabled || canClaimRangedToken(0))
                :canClaimMeleeToken(0);
            if(clock.rest<=0 && beatReady && !passingTurn && notStunned && visible && range<=reach && modeReady && tokenOk){
                if(nextIsRanged){
                    if(surgicalEnabled)claimRangedToken(0);
                }else{
                    claimMeleeToken(0);
                }
                clock.dodge.begin(previousStageHead,rotate(iron::angles(-run.layout.yaw()),rotate(motion.head.q,{1,0,0})));
                leadStrikeStartHead=motion.head.p;
                leadStrikeStartEyeY=previousStageHead.y>.3f?previousStageHead.y:1.60f;
                leadStrikeStartSeeded=true;
                began=true;clock.preparedHand=-1;clock.preparedWeapon=0;clock.guardAligned=false;
                clock.seconds=0;
                if(auto* s0=surgicalEncounter.slotStateMut(0))s0->markEngaged(6.f);
                const float releaseFrame=std::max(1.f,next.at("activeFrames")[0].get<float>());
                float rate=cadence::attackRate(releaseFrame);
                if(surgicalEnabled){
                    if(nextIsRanged){
                        // Crisp pre-shot windup tell (~0.62 s) before releasing a single dangerous shot!
                        const float tellSeconds=(surg0 && surg0->primary_tell_disarmed)?.70f:.62f;
                        rate=std::clamp(releaseFrame/(30.f*tellSeconds),.55f,2.40f);
                    }else{
                        // Real-time surgical melee windup (~0.56-0.64 s tell)
                        const bool fastFoe=run.mimic.active>=0 || run.isDouble() ||
                            (surg0 && surg0->archetype.archetype==surgical::EnemyArchetype::Skirmisher);
                        rate=fastFoe?1.68f:1.48f;
                        if(surg0 && surg0->primary_tell_disarmed)rate*=.84f;
                    }
                }
                clock.rate=rate;
                clock.counter=nextCounter;clock.aim=chest;clock.locked=nextIsRanged || next.at("response")=="evade_sideways";clock.released=false;clock.meleeResolved=false;clock.blocked=false;clock.damage=0;
                clock.element=damageType(balance.enemy(id).at("actions").at(clock.counter?"counter":"attack").at("damageType"));
                run.enemyYaw=std::atan2(chest.x-run.denizen.x,chest.z-run.denizen.z);
                if(nextIsRanged){
                    if(next.contains("pattern")){
                        const auto& safe=attacks.at("patterns").at(next.at("pattern").get<std::string>()).at("safeOffsetM");
                        const auto side=rotate(iron::angles(run.enemyYaw),{1,0,0})*safe[0].get<float>();
                        // Mirror the complete score when its nominated aisle faces a wall.
                        clock.patternSide=room.traversableFraction(chest,chest+side)<room.traversableFraction(chest,chest-side)?-1.f:1.f;
                        clock.safeLane=side*clock.patternSide+Vec3{0,safe[1].get<float>(),0};
                    }
                    if(surgicalEnabled)emit(sfx::combat("cue_volley_tell"),enemyEye,.85f,SoundPriority::Foreground);
                }
                combat("enemies",id,clock.counter?"counter_tell":"tell",enemySocket(run,{run.denizen,iron::angles(run.enemyYaw)},residentStage(),0,clock.counter,"weapon"));
            }
        }
        if(clock.seconds>=0){
            const auto& move=actor.at(clock.counter?"counter":"attack");
            const float previousFrame=began?-1.f:float(clock.seconds*30);
            // A newly started phrase begins at the crossed beat (legacy) or current step (surgical).
            const float elapsed=(began && !surgicalEnabled)?float(std::max(0.,run.time-std::floor((run.time+1e-7)/cadence::beat)*cadence::beat)):dt;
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
            const bool moveIsRanged=!leadIsHound && (move.contains("pattern") || leadPrefersRanged);
            if(!clock.released && frame>=release){
                clock.released=true;++clock.serial;run.yieldAttackTurn=true;
                combat("enemies",id,clock.counter?"counter":"attack",enemySocket(run,{run.denizen,iron::angles(run.enemyYaw)},residentStage(),clock.seconds,clock.counter,"weapon"));
                if(moveIsRanged){
                    const Vec3 side=rotate(iron::angles(run.enemyYaw),{1,0,0});
                    auto safeShotOrigin=[&](Vec3 raw){
                        if(room.walkable(raw))return raw;
                        Vec3 clamped=room.closest(raw);
                        clamped.y=raw.y;
                        const Vec3 toAim{clock.aim.x-clamped.x,0.f,clock.aim.z-clamped.z};
                        const float len=length(toAim);
                        if(len>.001f){
                            const Vec3 nudged=clamped+toAim*(.08f/len);
                            if(room.walkable(nudged))return Vec3{nudged.x,raw.y,nudged.z};
                        }
                        return clamped;
                    };
                    if(surgicalEnabled){
                        // Eliminate ranged danmaku: release ONE deliberate, high-stakes projectile
                        // aimed cleanly toward the player (never a 4-5 shot bullet-hell spread!).
                        releaseRangedToken(0,true);
                        const float travel=std::clamp(range/8.8f,.44f,1.15f);
                        Vec3 playerVel{};
                        if(dt>1e-4f){
                            playerVel={bodyDelta.x/dt,0.f,bodyDelta.z/dt};
                            const float vLen=std::hypot(playerVel.x,playerVel.z);
                            if(vLen>1.8f)playerVel=playerVel*(1.8f/vLen);
                        }
                        const Vec3 predictiveAim=clock.aim+playerVel*(travel*.22f);
                        std::string srcSocket="weapon";
                        bool catchableShot=true;
                        if(move.contains("pattern")){
                            const auto& shots=attacks.at("patterns").at(move.at("pattern").get<std::string>()).at("shots");
                            if(!shots.empty()){
                                srcSocket=shots.front().at("source").get<std::string>();
                                catchableShot=std::any_of(shots.begin(),shots.end(),[](const auto& s){
                                    return s.value("projectile",std::string{})=="catch";
                                });
                            }
                        }
                        const Vec3 origin=safeShotOrigin(enemySocket(run,{run.denizen,iron::angles(run.enemyYaw)},residentStage(),clock.seconds,clock.counter,srcSocket));
                        const auto line=predictiveAim-origin;
                        const float distance=length(line);
                        if(distance>=.001f){
                            const auto end=predictiveAim+line*(.85f/distance);
                            const float duration=travel*(distance+.85f)/distance;
                            const float r=attacks.at("projectiles").at(catchableShot?"catch":"hazard").at("radiusM");
                            clock.bolts.push_back({origin,end,origin,0.f,
                                duration,-dt,r,catchableShot,clock.counter,++contactSerial,clock.element,
                                balance.enemy(id).at("actions").at(clock.counter?"counter":"attack").at("power")});
                        }
                    }else if(move.contains("pattern")){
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
                        const double arrival=std::ceil((run.time+longestFlight-1e-7)/cadence::subdivision)*cadence::subdivision;
                        const float travel=float(arrival-run.time);
                        for(const auto& shot:shots){
                            const auto& offset=shot.at("targetOffsetM");
                            const bool marked=shot.at("projectile")=="catch";
                            const float r=attacks.at("projectiles").at(marked?"catch":"hazard").at("radiusM");
                            const Vec3 origin=safeShotOrigin(enemySocket(run,{run.denizen,iron::angles(run.enemyYaw)},residentStage(),clock.seconds,clock.counter,shot.at("source").get<std::string>()));
                            const auto destination=clock.aim+side*(offset[0].get<float>()*clock.patternSide)+Vec3{0,offset[1].get<float>(),0};
                            const auto line=destination-origin;
                            const float distance=length(line);
                            if(distance<.001f)continue;
                            const auto end=destination+line*(.85f/distance);
                            const float duration=travel*(distance+.85f)/distance;
                            const auto wave=std::lower_bound(waveFrames.begin(),waveFrames.end(),shot.at("delayFrames").get<int>())-waveFrames.begin();
                            clock.bolts.push_back({origin,end,origin,waveDelays[wave],
                                duration,-dt,r,marked,clock.counter,++contactSerial,clock.element,
                                balance.enemy(id).at("actions").at(clock.counter?"counter":"attack").at("power")});
                        }
                    }
                }
            }
            if(!moveIsRanged && !clock.meleeResolved){
                const float strikeReach=meleeReach+.42f;
                const float sweepRad=surgicalEnabled?std::max(.72f,move.value("sweptRadiusM",.32f)+.36f):move.value("sweptRadiusM",.32f);
                const bool inLine=visible && range<=strikeReach && length(chest-clock.aim)<sweepRad;
                const melee::Plane plane(motion.head);
                const auto contact=meleeContact();
                const bool dodge=move.at("response")=="evade_sideways";
                if(dodge){
                    clock.dodge.sample(previousStageHead);
                    if(clock.dodge.clear() && frame>=release){
                        target->receive(++contactSerial,BodyPart::Body,clock.counter?"counter":"attack",Defence::Dodge);
                        rewardDefence(1);
                        if(surgicalEnabled){
                            ++totalDodges;
                            emit(sfx::combat("sword_sabre_swing"),motion.head.p,.74f,SoundPriority::Foreground);
                            if(auto* s0=surgicalEncounter.slotStateMut(0)){
                                s0->tryApplyStagger(1.05f,true,1.6f);
                                s0->parry_counter_timer_s=std::max(s0->parry_counter_timer_s,
                                    surgical::SurgicalEncounter::kDodgeCounterDurationS);
                            }
                            surgicalBulletTime.triggerBurst(1.35f,.36f,.38f);
                            hint("DODGED  COUNTER!");
                        }
                        releaseMeleeToken(0,true);
                        clock.meleeResolved=true;
                    }
                }
                // Surgical-native Physical VR Dodge: physically sidestepping or ducking >= 0.22 m
                // out of the strike lane cleanly dodges ANY melee blow with air-whoosh + counter window!
                if(surgicalEnabled && !clock.meleeResolved && frame>=release && leadStrikeStartSeeded &&
                   physicalVrDodgeCleared(enemyEye,leadStrikeStartHead,leadStrikeStartEyeY)){
                    target->receive(++contactSerial,BodyPart::Body,clock.counter?"counter":"attack",Defence::Dodge);
                    ++totalDodges;
                    emit(sfx::combat("sword_sabre_swing"),motion.head.p,.74f,SoundPriority::Foreground);
                    if(auto* s0=surgicalEncounter.slotStateMut(0)){
                        s0->tryApplyStagger(1.05f,true,1.6f);
                        s0->parry_counter_timer_s=std::max(s0->parry_counter_timer_s,
                            surgical::SurgicalEncounter::kDodgeCounterDurationS);
                    }
                    surgicalBulletTime.triggerBurst(1.35f,.36f,.38f);
                    hint("DODGED  COUNTER!");
                    releaseMeleeToken(0,true);
                    clock.meleeResolved=true;
                }
                if(!clock.meleeResolved && inLine && (move.contains("guardAxisByInjuryStage") || surgicalEnabled)){
                    const auto axis=move.contains("guardAxisByInjuryStage")
                        ?plane.direction(vec(move.at("guardAxisByInjuryStage").at(std::min(3,residentStage()))))
                        :plane.up;
                    const Vec3 toEnemy=iron::unit(enemyEye-chest,{0,0,-1});
                    clock.guardAligned=false;
                    for(int h=0;h<2;++h){
                        const auto rifleSeg=rifleGuardSegment(h);
                        auto direction=surgicalEnabled?std::optional<Vec3>{}:alignedGuard(h,contact,axis);
                        if(!direction && surgicalEnabled && rifleSeg){
                            const Vec3 dir=iron::unit(rifleSeg->second-rifleSeg->first,{1,0,0});
                            const Vec3 mid=(rifleSeg->first+rifleSeg->second)*.5f;
                            if(std::abs(iron::dot(dir,toEnemy))<.62f && mid.y>=chest.y-.18f &&
                               (touches(contact,rifleSeg->first,rifleSeg->second,.32f) ||
                                touches(chest+toEnemy*.40f,rifleSeg->first,rifleSeg->second,.32f)))
                                direction=rifleSeg->second-rifleSeg->first;
                        }
                        if(!direction && surgicalEnabled && grip[h].blade && !grip[h].spin.winding &&
                           hands[h] && !player.weapon(h).empty() && grip[h].spring.initialized() && supportReady(h)){
                            const Vec3 bLow=grip[h].blade->left;
                            const Vec3 bHigh=grip[h].blade->tip;
                            const Vec3 dir=iron::unit(bHigh-bLow,{0,1,0});
                            const Vec3 segMid=(bLow+bHigh)*.5f;
                            const Vec3 toEnemyHoriz=iron::unit({toEnemy.x,0.f,toEnemy.z},toEnemy);
                            if(std::abs(iron::dot(dir,toEnemyHoriz))<.60f && segMid.y>=chest.y-.16f &&
                               (touches(contact,bLow,bHigh,.28f) ||
                                touches(chest+toEnemy*.38f,bLow,bHigh,.28f)))
                                direction=bHigh-bLow;
                        }
                        if(direction){
                            clock.guardAligned=true;
                            if(frame>=release-4.f){
                                clock.preparedHand=h;clock.preparedWeapon=inv.at(Place::Hand,h);
                            }
                        }
                        if(grip[h].spin.winding || frame<release || h!=clock.preparedHand || !hands[h] ||
                           !clock.preparedWeapon || inv.at(Place::Hand,h)!=clock.preparedWeapon ||
                           player.weapon(h).empty() || (!rifleSeg && !supportReady(h)))continue;
                        const bool hasGuardAct=balance.weapon(player.weapon(h)).at("actions").contains("guard");
                        const Defence defKind=surgicalEnabled
                            ?Defence::Dodge
                            :(hasGuardAct?Defence::MatchedGuard:Defence::Dodge);
                        target->receive(++contactSerial,BodyPart(clock.serial%4),clock.counter?"counter":"attack",
                                        defKind,h);
                        if(surgicalEnabled || !hasGuardAct){
                            player.champion.spendStamina(std::min(player.champion.stamina.current,2));
                            player.champion.train(Skill::Defend,1);
                        }
                        const bool timedParry=!surgicalEnabled || (grip[h].guardHeldTime<=.72f);
                        if(surgicalEnabled){
                            if(auto* s0=surgicalEncounter.slotStateMut(0)){
                                if(timedParry){
                                    s0->tryApplyStagger(1.80f,true,2.0f);
                                    s0->parry_counter_timer_s=std::max(s0->parry_counter_timer_s,
                                        surgical::SurgicalEncounter::kParryCounterDurationS);
                                    surgicalBulletTime.triggerBurst(1.80f,.32f,.42f);
                                }else{
                                    s0->tryApplyStagger(.60f,true,1.6f);
                                    surgicalBulletTime.triggerBurst(.45f,.58f,.20f);
                                }
                            }
                        }
                        ++totalParries;
                        inv.abrade(inv.at(Place::Hand,h),1);
                        grip[h].clip="guard_impact";grip[h].clipTime=0;
                        combat("weapons",player.weapon(h),"guard",contact,1.f);
                        flash(true,"player_parry",contact,direction.value_or(axis),
                              {grip[h].spring.strokeSpeed(),balance.enemy(id).at("actions").at(clock.counter?"counter":"attack").at("power"),
                               (move.at("activeFrames")[1].get<float>()-release+1.f)/30.f});
                        rewardDefence(h);
                        hint(surgicalEnabled?(timedParry?"PARRY  COUNTER!":"BLOCKED"):"PARRIED");
                        releaseMeleeToken(0,true);
                        clock.blocked=true;clock.meleeResolved=true;break;
                    }
                }
                // Leave the dodge guide live for three extra animation frames to accept a late lean.
                const float lastContact=move.at("activeFrames")[1].get<float>()+(dodge?3.f:0.f);
                if(!clock.meleeResolved && frame>=lastContact){
                    clock.meleeResolved=true;
                    releaseMeleeToken(0,true);
                    if(inLine)clock.damage=receiveBlow(++contactSerial,BodyPart(clock.serial%4),clock.counter);
                }
            }
            if(frame>=move.at("recoveryFrames")[1].get<float>()){
                releaseMeleeToken(0,false);
                releaseRangedToken(0,false);
                leadStrikeStartSeeded=false;
                clock.seconds=-1;
                if(surgicalEnabled){
                    float restS=.64f;
                    if(moveIsRanged){
                        // Deliberate low-volume ranged fire cadence (2.85-3.65 s per enemy)!
                        restS=2.90f+float(clock.serial%3)*.30f;
                    }else if(run.isDouble() || run.mimic.active>=0)restS=.54f;
                    else if(surg0 && surg0->archetype.archetype==surgical::EnemyArchetype::Skirmisher)restS=.52f;
                    else if(surg0 && surg0->archetype.archetype==surgical::EnemyArchetype::Brute)restS=.82f;
                    if(surg0 && surg0->primary_tell_disarmed)restS*=1.22f;
                    const auto flScale=surgical::floorDifficultyFor(std::clamp(run.layout.room().level,0,7));
                    clock.rest=std::max(moveIsRanged?1.85f:.38f,restS/flScale.aggressionMult);
                }else{
                    clock.rest=cadence::recovery(residentStage()>=2);
                }
            }
        }
        advanceIncoming(dt);
    }
    void advanceIncoming(float dt){
        auto& run=*dungeon;
        auto& clock=run.attack;
        const auto& room=run.layout.room();
        const auto chest=body({0,-.26f,0});
        const float boltDt=surgicalEnabled?dt*1.15f:dt;
        for(auto it=clock.bolts.begin();it!=clock.bolts.end();){
            auto& b=*it;b.age+=boltDt;
            if(b.age<b.delay){++it;continue;}
            const Vec3 previous=b.position;
            const auto intended=b.from+(b.to-b.from)*std::min(1.f,(b.age-b.delay)/b.duration);
            const float clear=room.traversableFraction(previous,intended);
            const Vec3 next=previous+(intended-previous)*clear;
            // Compare both tracked bodies at the same instants as the visible bolt.
            const float start=boltDt>0?std::clamp(1.f-(b.age-b.delay)/boltDt,0.f,1.f):0.f;
            const float finish=boltDt>0?std::clamp(1.f-(b.age-b.delay-b.duration)/boltDt,start,1.f):1.f;
            const float end=start+(finish-start)*clear;
            bool ended=false;
            if(clear>0){
                for(int h=0;h<2;++h){
                    auto& g=grip[h];
                    if(!hands[h] || player.weapon(h).empty() || !g.spring.initialized() || g.drag || open)continue;
                    const auto rifleSeg=rifleGuardSegment(h);
                    if(!rifleSeg && !supportReady(h))continue;
                    const auto& contacts=profile(h).at("contacts");
                    if(g.blade){
                        const float radius=contacts.at("strikeFace").at("radius");
                        const auto hit=g.spin.winding?g.spin.intercept(previous,next,b.radius):
                            boltContact(previous,next,b.radius,g.previousBlade.toward(*g.blade,start),
                                        g.previousBlade.toward(*g.blade,end),radius);
                        if(!hit)continue;
                        const auto contact=*hit;
                        const AttackDynamics intercepted{length(b.to-b.from)/b.duration,b.power,b.duration};
                        ++totalParries;
                        inv.abrade(inv.at(Place::Hand,h),1);
                        const auto token=target->deflectBolt(b.contact,h,g.cutting && b.marked);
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
                    // Allow held rifles (1H or 2H) to deflect incoming hostile bolts physically across the stock+barrel!
                    if(rifleSeg && (!b.marked || !contacts.contains("interceptDisk") || target->charged(h) || inv.items().at(inv.at(Place::Hand,h)).breechOpen)){
                        const Vec3 nearest=nearestBoltToBlade(previous,next,rifleSeg->first,rifleSeg->second);
                        const Vec3 span=rifleSeg->second-rifleSeg->first;
                        const float f=std::clamp(dot(nearest-rifleSeg->first,span)/std::max(1e-9f,dot(span,span)),0.f,1.f);
                        const Vec3 onRifle=rifleSeg->first+span*f;
                        if(length(nearest-onRifle)<=b.radius+.11f){
                            ++totalParries;
                            target->receive(b.contact,BodyPart::Arms,b.counter?"counter":"attack",Defence::Dodge,h);
                            inv.abrade(inv.at(Place::Hand,h),1);
                            const AttackDynamics intercepted{length(b.to-b.from)/b.duration,b.power,b.duration};
                            flash(true,"player_parry",onRifle,span,intercepted);
                            g.clip="guard_impact";g.clipTime=0;
                            combat("weapons",player.weapon(h),"guard",onRifle,1.f);
                            hint("BLOCK");
                            ended=true;break;
                        }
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
                    target->receive(b.contact,BodyPart::Arms,b.counter?"counter":"attack",Defence::Catch,h,true,nullptr,false,0);
                    if(target->charged(h)){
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
            const auto headNow=motion.head.p;
            const auto oldHead=headNow-bodyDelta;
            const float bodyHitRad=(surgicalEnabled?.24f:.16f)+b.radius;
            const float headHitRad=(surgicalEnabled?.18f:.13f)+b.radius;
            const auto bStyle=leadProjectileStyle(b.element);
            if(!ended && clear>0 &&
               (touches({},previous-(oldChest+bodyDelta*start),next-(oldChest+bodyDelta*end),bodyHitRad) ||
                touches({},previous-(oldHead+bodyDelta*start),next-(oldHead+bodyDelta*end),headHitRad))){
                receiveBlow(b.contact,BodyPart::Body,b.counter,true);
                spawnThematicImpact(next,b.from-b.to,bStyle);
                ended=true;
            }
            b.position=next;
            if(!ended && clear<.99999f){
                spawnThematicImpact(next,b.from-b.to,bStyle);
            }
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
            if(!surgicalEnabled){
                dungeon->yieldAttackTurn=true;
                dungeon->attack.interrupt();
            }
        }
        if(dungeon && result.healthLoss){
            rememberWound();
            rupture(contact,iron::unit(contact-motion.head.p),dungeon->denizen.y,target->health()==0?4:residentStage(),fx);
            if(target->health()==0){
                dungeon->attack.interrupt();
                releaseMeleeToken(0,false);
                releaseRangedToken(0,false);
                leadDeathTime=0.f;leadEvaporating=false;leadEvapTime=0.f;leadEvaporated=false;
                leadDeathDir=iron::unit(Vec3{dungeon->denizen.x-motion.head.p.x,0,dungeon->denizen.z-motion.head.p.z},{0,0,-1});
                if(liveSwarmEnemyCount()<=0 || activeLivingEnemyCount()<=0)cancelSwarmState(true);
            }
        }
        if(!weapon.empty())combat("weapons",weapon,precision?"weakpoint":"hit",contact);
        if(target->health()==0)enemySound("death");
        else if(result.opened)enemySound("open");
        else if(result.healthLoss)enemySound("stagger",.65f);
    }
    MotionRoom room;
    Locomotion motion;
    std::unique_ptr<Encounter> target,partnerTarget;
    std::unique_ptr<DungeonRun> dungeon;
    std::unique_ptr<city::CityRun> city;
    DungeonLighting cityLighting{};
    uint64_t lastCityArtRevision=0;
    float cityChestOpen=0.f;
    float gateEntryCooldown=0.f;
    std::array<bool,2> gateTouchHeld{};

    struct StoredItemSnapshot {
        std::string key;
        std::string preferredPlace="pack";
        int preferredSlot=0;
        int durability=100;
        bool chambered=true;
        std::vector<Ammo> magazine;
        bool incensed=false;
        bool breechOpen=false;
        int cylinderIndex=0;
        int spent=0;
        bool headAhead=false;
        bool reinforced=false;

        Json toJson() const {
            Json j{{"key",key},{"preferredPlace",preferredPlace},{"preferredSlot",preferredSlot},
                   {"durability",durability},{"chambered",chambered},{"incensed",incensed},
                   {"breechOpen",breechOpen},{"cylinderIndex",cylinderIndex},{"spent",spent},
                   {"headAhead",headAhead},{"reinforced",reinforced}};
            Json mag=Json::array();
            for(Ammo a:magazine)mag.push_back(loadType(a).name);
            j["magazine"]=std::move(mag);
            return j;
        }
        static StoredItemSnapshot fromJson(const Json& j) {
            StoredItemSnapshot s{};
            s.key=j.at("key").get<std::string>();
            s.preferredPlace=j.value("preferredPlace",std::string("pack"));
            s.preferredSlot=j.value("preferredSlot",0);
            s.durability=std::clamp(j.value("durability",100),0,100);
            s.chambered=j.value("chambered",true);
            s.incensed=j.value("incensed",false);
            s.breechOpen=j.value("breechOpen",false);
            s.cylinderIndex=std::max(0,j.value("cylinderIndex",0));
            s.spent=std::max(0,j.value("spent",0));
            s.headAhead=j.value("headAhead",false);
            s.reinforced=j.value("reinforced",false);
            if(j.contains("magazine") && j.at("magazine").is_array()){
                for(const auto& r:j.at("magazine"))
                    s.magazine.push_back(readLoad(r.get_ref<const std::string&>()));
            }
            return s;
        }
        static const char* placeStr(Place p) noexcept {
            switch(p){
                case Place::Ground: return "ground";
                case Place::Pack: return "pack";
                case Place::Hand: return "hand";
                case Place::Hip: return "hip";
                case Place::Worn: return "worn";
                case Place::LanternHook: return "lantern_hook";
            }
            return "pack";
        }
        static StoredItemSnapshot fromItem(const Item& item,bool isReinforced) {
            StoredItemSnapshot s{};
            s.key=item.key;
            s.preferredPlace=placeStr(item.location.place);
            s.preferredSlot=item.location.slot;
            s.durability=item.durability;
            s.chambered=item.chambered;
            s.magazine=item.magazine;
            s.incensed=item.incensed;
            s.breechOpen=item.breechOpen;
            s.cylinderIndex=item.cylinderIndex;
            s.spent=item.spent;
            s.headAhead=item.headAhead;
            s.reinforced=isReinforced;
            return s;
        }
        Json toInventoryRow(uint64_t id,const ItemDef& def,const std::string& place,int slot,
                            Vec3 pos={},bool carriedOnly=false) const {
            Json row{{"id",id},{"key",key},{"place",place},{"slot",slot},
                     {"position",{pos.x,pos.y,pos.z}}};
            const bool isRepairable=(def.kind==Kind::Armour || (def.kind==Kind::Weapon && def.magazineCapacity==0));
            if(isRepairable && durability!=100)row["durability"]=std::clamp(durability,0,100);
            if(incensed && key=="pilgrim_lantern")row["incensed"]=true;
            if(def.magazineCapacity>0){
                const size_t cap=size_t(def.magazineCapacity);
                std::vector<Ammo> clamped=magazine;
                if(clamped.size()>cap)clamped.resize(cap);
                const bool effChambered=chambered && !clamped.empty() && !breechOpen;
                row["rounds"]=clamped.size();
                row["chambered"]=effChambered;
                if(std::any_of(clamped.begin(),clamped.end(),[](Ammo a){return a!=Ammo::Plain;})){
                    Json loadsArr=Json::array();
                    for(Ammo a:clamped)loadsArr.push_back(loadType(a).name);
                    row["loads"]=std::move(loadsArr);
                }
                if(breechOpen && !effChambered && (def.pistol || def.magazineCapacity>1))
                    row["breechOpen"]=true;
                if(def.pistol){
                    const int maxSpent=std::max(0,def.magazineCapacity-int(clamped.size()));
                    const int effSpent=std::clamp(spent,0,maxSpent);
                    if(effSpent>0)row["spent"]=effSpent;
                    if(cylinderIndex>0 && cylinderIndex<def.magazineCapacity)row["cylinderIndex"]=cylinderIndex;
                    row["headAhead"]=headAhead && !effChambered;
                }
            }
            if(carriedOnly && place=="hand" && def.kind==Kind::Weapon)row["carriedOnly"]=true;
            return row;
        }
    };

    struct GhostTombstone {
        bool active=false;
        int floor=0;
        uint32_t floorSeed=0;
        int roomIndex=0;
        Vec3 position{};
        std::vector<StoredItemSnapshot> items;
        std::array<int,loads.size()> ammoPouch{};
    };

    struct StorageSlot {
        bool occupied=false;
        StoredItemSnapshot item{};
    };

    struct HubLoopState {
        bool enabled=false;
        uint32_t citySeed=0;
        uint8_t unlockedFloorMask=0x01u;
        std::array<uint32_t,8> floorSeeds{};
        std::array<uint32_t,8> exploredSeed{};
        std::array<std::set<int>,8> exploredRooms{};
        int activeFloor=0;
        int selectedGateFloor=0;
        dungeon::Playspace playspace{2.4f,2.4f};
        bool expanded=false;
        GhostTombstone tombstone{};
        std::array<StorageSlot,ControlsScene::kCityStorageSlots> cityStorage{};
        // Pre-run inventory + discipline snapshot for premature entrance-door leave forfeit.
        Json preRunSnapshot;
        std::set<uint64_t> preRunReinforced;
        bool hasPreRunSnapshot=false;
    } hubLoop;

    struct DeathScreenState {
        bool active=false;
        float elapsed=0.f;
        float duration=3.0f;
        bool lostPreviousTombstone=false;
        bool earlyConfirmArmed=false;
        Pose anchor{};
        void reset() noexcept {
            active=false;elapsed=0.f;lostPreviousTombstone=false;earlyConfirmArmed=false;
        }
    } deathScreen;

    bool cityGateInThreshold=false;
    bool dungeonEntranceConfirmReady=false;
    float dungeonEntranceCooldown=0.f;
    int lastMeleeStrikeKindValue=0; // 0=none, 1=edge_slash, 2=point_stab, 3=flat_deflect

    void syncExploredMapToHub() {
        if(!dungeon)return;
        const int fl=std::clamp(hubLoop.activeFloor,0,7);
        const uint32_t sd=dungeon->seed;
        if(hubLoop.exploredSeed[size_t(fl)]!=sd){
            hubLoop.exploredSeed[size_t(fl)]=sd;
            hubLoop.exploredRooms[size_t(fl)].clear();
        }
        hubLoop.exploredRooms[size_t(fl)].insert(dungeon->explored.begin(),dungeon->explored.end());
        hubLoop.exploredRooms[size_t(fl)].insert(dungeon->layout.index());
    }

    static int disciplineRankMinXp(int rank) noexcept {
        return (rank<=0)?0:(500<<(std::clamp(rank,1,15)-1));
    }

    void applyLostTombstoneDisciplinePenalty() {
        // Deduct 50% of XP earned above the current rank threshold across all 4 disciplines,
        // strictly clamped >= currentRankMinXp so the player can NEVER regress a discipline level!
        for(size_t d=0;d<player.champion.experience.size();++d){
            const int curXp=player.champion.experience[d];
            const int curRank=player.champion.skillLevel(static_cast<Discipline>(d));
            const int minXp=disciplineRankMinXp(curRank);
            const int excess=std::max(0,curXp-minXp);
            const int newXp=std::max(minXp,curXp-(excess/2));
            player.champion.experience[d]=newXp;
            for(size_t s=d*4;s<d*4+4;++s){
                player.champion.practice[s]=std::min(player.champion.practice[s],newXp);
            }
        }
    }

    void beginDungeonDeathScreen() {
        if(!dungeon || deathScreen.active)return;
        syncExploredMapToHub();
        deathScreen.active=true;
        deathScreen.elapsed=0.f;
        deathScreen.duration=3.0f;
        deathScreen.lostPreviousTombstone=hubLoop.tombstone.active;
        deathScreen.earlyConfirmArmed=false;
        deathScreen.anchor=motion.head;
        endCombatMotion();
        dockBook();
        open=false;paused=false;deathMenu=false;
        bolts.clear();
        extraProjectiles.clear();
        runeCaster.reset();
        surgicalBulletTime.reset();
        emit("audio/ward_bell.wav",motion.head.p,1.0f,SoundPriority::Foreground);
        hint(deathScreen.lostPreviousTombstone?"TOMBSTONE LOST  XP SEVERED":"FALLEN  TOMBSTONE MARKED");
    }

    void drawDeathScreenOverlay() {
        if(!deathScreen.active)return;
        auto& overlay=meshes[menuBatch];
        overlay.clear();
        const float t=std::clamp(deathScreen.elapsed/std::max(0.1f,deathScreen.duration),0.f,1.f);
        const float fadeIn=std::clamp(t/0.22f,0.f,1.f);
        const Vec3 lookFwd=iron::unit(rotate(motion.head.q,{0.f,0.f,-1.f}),{0.f,0.f,-1.f});
        const float yaw=std::atan2(-lookFwd.x,-lookFwd.z);
        // Strictly level-horizon (roll == 0) VR-comfortable obsidian-oxblood backdrop & gravestone sigil.
        const Pose frame{motion.head.p+Vec3{-std::sin(yaw)*0.72f,-0.02f,-std::cos(yaw)*0.72f},iron::angles(yaw)};
        const Vec3 obsidian{0.014f*fadeIn,0.005f*fadeIn,0.008f*fadeIn};
        const Vec3 crimson{0.24f*fadeIn,0.016f*fadeIn,0.018f*fadeIn};
        const Vec3 crimsonText{0.52f*fadeIn,0.032f*fadeIn,0.028f*fadeIn};
        const Vec3 bone{0.78f*fadeIn,0.70f*fadeIn,0.58f*fadeIn};
        const Vec3 spectral{0.28f*fadeIn,0.68f*fadeIn,0.64f*fadeIn};
        // Obsidian-oxblood vignette perimeter & central shroud panel
        box(overlay,frame,{0.f,0.f,-0.015f},{0.58f,0.36f,0.002f},obsidian);
        box(overlay,frame,{0.f,0.34f,-0.008f},{0.59f,0.020f,0.003f},crimson);
        box(overlay,frame,{0.f,-0.34f,-0.008f},{0.59f,0.020f,0.003f},crimson);
        box(overlay,frame,{-0.57f,0.f,-0.008f},{0.020f,0.34f,0.003f},crimson);
        box(overlay,frame,{0.57f,0.f,-0.008f},{0.020f,0.34f,0.003f},crimson);
        // Diegetic gravestone & chalice-cross sigil (oxblood cracked when old tombstone lost, spectral when marked)
        const Vec3 sigilCol=deathScreen.lostPreviousTombstone?crimsonText:spectral;
        box(overlay,frame,{0.f,0.145f,0.002f},{0.048f,0.072f,0.003f},sigilCol*0.35f);
        box(overlay,frame,{0.f,0.155f,0.006f},{0.007f,0.048f,0.002f},sigilCol);
        box(overlay,frame,{0.f,0.168f,0.006f},{0.028f,0.007f,0.002f},sigilCol);
        gothicLine(overlay,frame,"YOU HAVE FALLEN",0.040f,0.008f,0.0052f,crimsonText);
        gothicLine(overlay,frame,
                   deathScreen.lostPreviousTombstone?"PRIOR TOMBSTONE LOST  PARTIAL XP SEVERED":"TOMBSTONE MARKED IN THE OSSUARY",
                   -0.055f,0.008f,0.0024f,bone);
        gothicLine(overlay,frame,
                   deathScreen.earlyConfirmArmed?"PULL TRIGGER TO RETURN TO SANCTUARY":"RETURNING TO SANCTUARY...",
                   -0.125f,0.008f,0.0020f,bone*0.85f);
        // Smooth progress bar showing remaining death screen fade
        box(overlay,frame,{0.f,-0.195f,0.005f},{0.24f,0.008f,0.002f},obsidian*2.f+Vec3{0.05f,0.01f,0.01f});
        const float barW=0.236f*t;
        if(barW>0.002f){
            box(overlay,frame,{-0.236f+barW,-0.195f,0.008f},{barW,0.006f,0.002f},crimsonText);
        }
        // Preserve negative glyph layer indices emitted by gothicLine() while marking solid panel quads unlit!
        for(auto& v:overlay)if(v.textured>=0.f)v.textured=3.f;
    }

    bool abandonDungeonToCity() {
        if(!dungeon || !hubLoop.enabled)return false;
        syncExploredMapToHub();
        // Premature entrance-door leave forfeits ALL inventory items AND ALL discipline XP/levels
        // gained during this run by restoring the pre-run snapshot cleanly!
        if(hubLoop.hasPreRunSnapshot && hubLoop.preRunSnapshot.is_object()){
            Json restored=hubLoop.preRunSnapshot;
            if(restored.contains("champion") && restored.at("champion").is_object()){
                auto& ch=restored.at("champion");
                if(ch.contains("health") && ch.at("health").is_object())
                    ch["health"]["current"]=ch["health"]["maximum"];
                if(ch.contains("stamina") && ch.at("stamina").is_object())
                    ch["stamina"]["current"]=ch["stamina"]["maximum"];
                if(ch.contains("mana") && ch.at("mana").is_object())
                    ch["mana"]["current"]=ch["mana"]["maximum"];
            }
            inv.restore(restored);
            reinforcedItems=hubLoop.preRunReinforced;
            player.champion.extinguish();
            player.champion.purgeVenom();
            stationRestedItems.clear();
            chestLootIds.clear();
            falling.clear();
        }
        dungeonEntranceConfirmReady=false;
        returnToCityFromDungeon(false);
        hint("RUN ABANDONED  LOOT AND XP FORFEITED");
        return true;
    }

    void ensureHubSeeds() {
        if(hubLoop.citySeed==0u)hubLoop.citySeed=dungeon::generateRunSeed();
        hubLoop.unlockedFloorMask=uint8_t(hubLoop.unlockedFloorMask | 0x01u);
        uint32_t prev=hubLoop.citySeed;
        for(size_t f=0;f<hubLoop.floorSeeds.size();++f){
            if(hubLoop.floorSeeds[f]==0u){
                uint32_t candidate=dungeon::generateRunSeed(prev);
                for(size_t k=0;k<f;++k){
                    if(hubLoop.floorSeeds[k]==candidate)candidate=dungeon::generateRunSeed(candidate);
                }
                hubLoop.floorSeeds[f]=candidate;
            }
            prev=hubLoop.floorSeeds[f];
        }
        if(hubLoop.selectedGateFloor<0 || hubLoop.selectedGateFloor>=8 ||
           (hubLoop.unlockedFloorMask & (1u<<hubLoop.selectedGateFloor))==0u){
            hubLoop.selectedGateFloor=0;
        }
    }

    static OutdoorWeather rollRandomCityWeather() {
        static std::atomic<uint64_t> serial{0};
        uint64_t x=uint64_t(std::chrono::steady_clock::now().time_since_epoch().count());
        x^=(serial.fetch_add(1u,std::memory_order_relaxed)+1u)*0x9e3779b97f4a7c15ull;
        try {
            std::random_device rd;
            x^=(uint64_t(rd())<<32) | uint64_t(rd());
        } catch (...) {}
        x=(x^(x>>30))*0xbf58476d1ce4e5b9ull;
        x=(x^(x>>27))*0x94d049bb133111ebull;
        x^=(x>>31);
        static constexpr std::array<OutdoorWeather,3> kWeathers{
            OutdoorWeather::MistyDay, OutdoorWeather::RainyStorm, OutdoorWeather::MoonlitNight
        };
        return kWeathers[size_t(x%kWeathers.size())];
    }

    void syncCityLightingAndArt() {
        if(!city)return;
        if(lastCityArtRevision!=city->artRevision()){
            lastCityArtRevision=city->artRevision();
            ++meshSerial;
        }
        cityLighting=city->lighting();
        // Add live player hand/hook Pilgrim Lantern lights in the City Hub too!
        for(int h=0;h<2;++h){
            const auto id=inv.at(Place::Hand,h);
            if(!id || !hands[h])continue;
            const auto& item=inv.items().at(id);
            if(auto kind=lampFor(item.key,item.incensed)){
                cityLighting.addHand(*kind,hands::apply(heldProp(h,item.key),{0,.115f,0}),
                                     iron::rotate(hands[h]->q,{0,0,-1}));
            }
        }
        if(mountedLampLit && inv.at(Place::LanternHook,0)){
            const auto pose=mountedLamp();
            const bool inc=inv.items().at(inv.at(Place::LanternHook,0)).incensed;
            cityLighting.addHand(inc?LampKind::Tallow:LampKind::WatchBeam,
                                 hands::apply(pose,{0,.115f,0}),rotate(pose.q,{0,0,-1}));
        }
    }

    void ensureStarterLantern(std::optional<LampKind> startingLamp) {
        auto& bag=inv;
        bool lamp=false,incense=false;
        for(const auto& [id,item]:bag.items()){lamp|=item.key=="pilgrim_lantern";incense|=item.key=="incense_cone";}
        if(!lamp){
            const auto id=bag.spawn("pilgrim_lantern",{});
            if(bag.at(Place::Hand,0) || !bag.move(id,{Place::Hand,0}))bag.stash(id);
        }
        if(!incense)bag.stash(bag.spawn("incense_cone",{}));
        const auto left=bag.at(Place::Hand,0);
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
    }

    void resetToBasicKit() {
        auto champDoc=player.champion.save();
        champDoc["health"]["current"]=champDoc["health"]["maximum"];
        champDoc["stamina"]["current"]=champDoc["stamina"]["maximum"];
        champDoc["mana"]["current"]=champDoc["mana"]["maximum"];
        champDoc["wounds"]=Json::array({false,false,false,false});
        Json rows=Json::array();
        uint64_t nextId=1;
        auto pushStarter=[&](const std::string& key,const std::string& place,int slot){
            const auto& def=inv.definition(key);
            Json row{{"id",nextId++},{"key",key},{"place",place},{"slot",slot},{"position",{0,0,0}}};
            if(def.magazineCapacity>0){
                row["rounds"]=def.magazineCapacity;
                row["chambered"]=true;
            }
            rows.push_back(std::move(row));
        };
        pushStarter("pilgrim_lantern","hand",0);
        pushStarter("sainted_sabre","hip",0);
        pushStarter("baroness_glass","hip",1);
        pushStarter("mercy_phial","pack",0);
        pushStarter("candle_novice/arms","pack",1);
        pushStarter("candle_novice/body","pack",2);
        pushStarter("incense_cone","pack",3);
        pushStarter("cinder_cartridges","pack",4);
        Json doc{{"version",2},{"champion",std::move(champDoc)},{"items",std::move(rows)},
                 {"shotPouch",{{"stock",{12,0,0,0,0}},{"selected","plain"}}}};
        inv.restore(doc);
        player.champion.extinguish();
        player.champion.purgeVenom();
        player.champion.nourish(2000,2000);
        reinforcedItems.clear();
        stationRestedItems.clear();
        chestLootIds.clear();
        falling.clear();
        mountedLampLit=true;
    }

    void stripGroundItems() {
        Json doc=inv.save();
        Json kept=Json::array();
        for(const auto& row:doc.at("items")){
            if(row.at("place")!="ground")kept.push_back(row);
        }
        if(kept.size()!=doc.at("items").size()){
            doc["items"]=std::move(kept);
            inv.restore(doc);
        }
        falling.clear();
    }

    bool ghostTombstoneVisibleInCurrentRoom() const {
        return dungeon && hubLoop.tombstone.active &&
               hubLoop.tombstone.floor==hubLoop.activeFloor &&
               hubLoop.tombstone.floorSeed==dungeon->seed &&
               hubLoop.tombstone.roomIndex==dungeon->layout.index();
    }

    void handleDungeonDeathToCity() {
        if(!dungeon)return;
        syncExploredMapToHub();
        const auto& curRoom=dungeon->layout.room();
        Vec3 dropFoot=curRoom.closest(motion.head.p);
        dropFoot.y=curRoom.height(dropFoot.x,dropFoot.z);

        // 1. If an unrecovered Ghost Tombstone existed, permanently delete it AND deduct
        //    50% of XP above the current discipline rank threshold (ZERO level regression!).
        const bool lostPreviousTombstone=hubLoop.tombstone.active;
        if(lostPreviousTombstone){
            applyLostTombstoneDisciplinePenalty();
        }
        hubLoop.tombstone=GhostTombstone{};
        hubLoop.tombstone.active=true;
        hubLoop.tombstone.floor=std::clamp(hubLoop.activeFloor,0,7);
        hubLoop.tombstone.floorSeed=dungeon->seed;
        hubLoop.tombstone.roomIndex=curRoom.index;
        hubLoop.tombstone.position=dropFoot;

        // 2. Snapshot ALL carried equipment/items (held, holstered, worn, packed, lantern-hooked) + ammo pouch!
        for(const auto& [id,item]:inv.items()){
            if(item.location.place==Place::Ground)continue;
            hubLoop.tombstone.items.push_back(StoredItemSnapshot::fromItem(item,reinforcedItems.contains(id)));
        }
        for(size_t i=0;i<loads.size();++i)hubLoop.tombstone.ammoPouch[i]=inv.stock(Ammo(i));

        // 3. Reset player to full HP & basic starter kit, preserving discipline progress (post-penalty if applicable).
        resetToBasicKit();
        deathScreen.reset();

        // 4. Return to City Hub rolling fresh random city weather!
        returnToCityFromDungeon(true);
    }

    bool recoverGhostTombstone() {
        if(!ghostTombstoneVisibleInCurrentRoom())return false;
        const auto& curRoom=dungeon->layout.room();
        const Vec3 tombPos=hubLoop.tombstone.position;

        Json doc=inv.save();
        auto& rows=doc.at("items");
        uint64_t nextId=1;
        std::set<std::pair<std::string,int>> occupied;
        std::map<std::string,int> provisionCount;
        int packUsed=0;
        bool handWeapon[2]{false,false};
        bool handTwoHanded[2]{false,false};
        for(const auto& row:rows){
            nextId=std::max(nextId,row.at("id").get<uint64_t>()+1);
            const std::string pl=row.at("place").get<std::string>();
            const int sl=row.at("slot").get<int>();
            const std::string k=row.at("key").get<std::string>();
            if(pl!="ground"){
                occupied.emplace(pl,sl);
                if(pl=="pack")++packUsed;
                if(k=="salt_purse" || k=="mercy_phial")++provisionCount[k];
                if(pl=="hand" && sl>=0 && sl<2 && !row.value("carriedOnly",false)){
                    const auto& d=inv.definition(k);
                    if(d.kind==Kind::Weapon){handWeapon[sl]=true;handTwoHanded[sl]=d.twoHanded;}
                }
            }
        }
        const int maxPackSlots=inv.capacity();
        std::vector<uint64_t> recoveredReinforced;
        std::vector<std::pair<uint64_t,Vec3>> groundedOverflow;
        int overflowIdx=0;

        auto handFits=[&](int h,const ItemDef& def,bool& outCarriedOnly)->bool{
            outCarriedOnly=false;
            if(occupied.contains({"hand",h}))return false;
            if(def.kind!=Kind::Weapon)return true;
            const int other=1-h;
            if(handWeapon[other] && (def.twoHanded || handTwoHanded[other])){
                outCarriedOnly=true;
            }
            return true;
        };

        for(const auto& snap:hubLoop.tombstone.items){
            if(!inv.itemDefinitions().contains(snap.key))continue;
            const auto& def=inv.definition(snap.key);
            const bool isProv=(snap.key=="salt_purse" || snap.key=="mercy_phial");
            const bool provBlocked=isProv && provisionCount[snap.key]>=Inventory::provisionLimit;

            std::string chosenPlace="ground";
            int chosenSlot=0;
            bool chosenCarriedOnly=false;

            auto tryAssign=[&](const std::string& pl,int sl)->bool{
                if(pl=="ground")return false;
                if(provBlocked)return false;
                if(pl=="worn"){
                    if(!def.body || sl!=int(*def.body) || occupied.contains({"worn",sl}))return false;
                    chosenPlace=pl;chosenSlot=sl;return true;
                }
                if(pl=="hip"){
                    if(def.kind!=Kind::Weapon || sl<0 || sl>=2 || occupied.contains({"hip",sl}))return false;
                    chosenPlace=pl;chosenSlot=sl;return true;
                }
                if(pl=="lantern_hook"){
                    if(!def.hasLanternBail || sl!=0 || occupied.contains({"lantern_hook",0}))return false;
                    chosenPlace=pl;chosenSlot=0;return true;
                }
                if(pl=="hand"){
                    if(sl<0 || sl>=2)return false;
                    bool co=false;
                    if(!handFits(sl,def,co))return false;
                    chosenPlace=pl;chosenSlot=sl;chosenCarriedOnly=co;return true;
                }
                if(pl=="pack"){
                    if(sl<0 || sl>=maxPackSlots || packUsed>=maxPackSlots || occupied.contains({"pack",sl}))return false;
                    chosenPlace=pl;chosenSlot=sl;return true;
                }
                return false;
            };

            // 1. Preferred original slot
            bool placed=tryAssign(snap.preferredPlace,snap.preferredSlot);
            // 2. Fallback matching worn/hip/lantern/hand/pack slot
            if(!placed && def.body)placed=tryAssign("worn",int(*def.body));
            if(!placed && def.kind==Kind::Weapon){
                placed=tryAssign("hip",0) || tryAssign("hip",1);
            }
            if(!placed && def.hasLanternBail)placed=tryAssign("lantern_hook",0);
            if(!placed){
                for(int sl=0;sl<maxPackSlots && !placed;++sl)placed=tryAssign("pack",sl);
            }
            if(!placed){
                placed=tryAssign("hand",1) || tryAssign("hand",0);
            }

            const uint64_t newId=nextId++;
            Vec3 groundPos{};
            if(placed){
                occupied.emplace(chosenPlace,chosenSlot);
                if(chosenPlace=="pack")++packUsed;
                if(isProv)++provisionCount[snap.key];
                if(chosenPlace=="hand" && def.kind==Kind::Weapon && !chosenCarriedOnly){
                    handWeapon[chosenSlot]=true;
                    handTwoHanded[chosenSlot]=def.twoHanded;
                }
            }else{
                // Overflow cleanly grounded right at player's feet on navigable floor so ZERO items vanish!
                const float ang=float(overflowIdx++)*1.15f;
                const float rad=0.14f+0.05f*float(overflowIdx/6);
                const Vec3 raw{tombPos.x+std::cos(ang)*rad,tombPos.y,tombPos.z+std::sin(ang)*rad};
                groundPos=curRoom.closest(raw);
                groundPos.y=curRoom.height(groundPos.x,groundPos.z);
                groundedOverflow.emplace_back(newId,groundPos);
            }
            rows.push_back(snap.toInventoryRow(newId,def,chosenPlace,chosenSlot,groundPos,chosenCarriedOnly));
            if(snap.reinforced)recoveredReinforced.push_back(newId);
        }

        // Restore waist shot pouch ammo (overflow spawned as cartridge caskets at feet!)
        auto& stock=doc.at("shotPouch").at("stock");
        int totalStock=0;
        for(size_t i=0;i<loads.size();++i)totalStock+=stock[i].get<int>();
        for(size_t i=0;i<loads.size();++i){
            int add=std::max(0,hubLoop.tombstone.ammoPouch[i]);
            const int roomLeft=std::max(0,Inventory::pouchLimit-totalStock);
            const int direct=std::min(add,roomLeft);
            stock[i]=stock[i].get<int>()+direct;
            totalStock+=direct;
            int spill=add-direct;
            while(spill>0){
                const int chunk=std::min(spill,Inventory::boxSize);
                spill-=chunk;
                const uint64_t cid=nextId++;
                const float ang=float(overflowIdx++)*1.15f;
                Vec3 gpos=curRoom.closest({tombPos.x+std::cos(ang)*.18f,tombPos.y,tombPos.z+std::sin(ang)*.18f});
                gpos.y=curRoom.height(gpos.x,gpos.z);
                const auto& cdef=inv.definition(loads[i].casket);
                StoredItemSnapshot cs{};cs.key=loads[i].casket;
                rows.push_back(cs.toInventoryRow(cid,cdef,"ground",0,gpos,false));
                groundedOverflow.emplace_back(cid,gpos);
            }
        }

        inv.restore(doc);
        for(uint64_t rid:recoveredReinforced)reinforcedItems.insert(rid);
        for(auto& [gid,gpos]:groundedOverflow){
            Vec3 p=gpos;
            dungeon->groundDrop(gid,p);
            dungeon->deckCargo.erase(gid);
            inv.move(gid,{Place::Ground,0,p});
        }

        hubLoop.tombstone.active=false;
        hubLoop.tombstone.items.clear();
        hubLoop.tombstone.ammoPouch.fill(0);
        foley("descent_complete",tombPos+Vec3{0,.6f,0},.92f,SoundPriority::Foreground);
        flash(false,"stagger_break",tombPos+Vec3{0,.55f,0},{0,1,0});
        return true;
    }

    void enterCityHubInternal(int district,bool rollWeather,std::optional<OutdoorWeather> forcedWeather=std::nullopt) {
        ensureHubSeeds();
        if(dungeon)syncExploredMapToHub();
        hubLoop.enabled=true;
        endCombatMotion();
        surgicalEncounter.resetAll();
        lastWeakPointMarkers.fill(0);
        attackingLimbTelegraphFrame.fill(false);
        lastVistaLimbTelegraphs=0;
        deathScreen.reset();
        cityGateInThreshold=false;
        dungeonEntranceConfirmReady=false;
        retreatedRoom=-1;retreatHeld=false;
        freeLadder.reset();jumpVault.reset();verticalDrop.reset();gravityVisual.reset();
        elevatorChainTimer=0.f;elevatorCallHeld={};
        extraEnemies.clear();extraProjectiles.clear();thematicImpacts.clear();vistaEnemies.clear();vistaEnemiesRoom=-1;
        roomDecorations.clear();shatteredDecorations.clear();decorDropRolled.clear();roomDecorationsRoom=-1;
        arenaCovers.clear();savedCoverHp.clear();coverDebris.clear();arenaCoversRoom=-1;
        floorBoss.reset();
        swarmActive=false;swarmRoom=-1;swarmSpecies.clear();
        windowShatters.clear();windowAmbushRolled.clear();windowBrokenRooms.clear();
        dockBook();open=false;paused=false;deathMenu=false;
        dungeon.reset();
        // City sanctuary never carries over dungeon stamina exhaustion or walking drain.
        player.champion.stamina.current=player.champion.stamina.maximum;
        player.champion.extinguish();
        player.champion.purgeVenom();
        walked=0.f;metabolic=0.f;exertionDelay=0.f;stride=0.f;
        const OutdoorWeather chosen=forcedWeather.value_or(
            rollWeather?rollRandomCityWeather():(city?city->weather():rollRandomCityWeather()));
        const int targetDistrict=std::clamp(district,0,city::cityDistrictCount-1);
        city=std::make_unique<city::CityRun>(assetsRoot,hubLoop.citySeed,hubLoop.playspace,chosen);
        city->setUnlockedFloorMask(hubLoop.unlockedFloorMask);
        city->setSelectedFloor(hubLoop.selectedGateFloor);
        if(targetDistrict!=city->layout().currentIndex())city->enterDistrict(targetDistrict);
        lastCityArtRevision=0;
        cityChestOpen=0.f;
        gateTouchHeld={};
        syncCityLightingAndArt();
        interrupt();
    }

    void returnToCityFromDungeon(bool fromDeath) {
        if(dungeon)syncExploredMapToHub();
        if(!fromDeath)stripGroundItems();
        gateEntryCooldown=1.25f;
        const int arrivalDistrict=fromDeath
            ?int(city::DistrictKind::HighStreet)
            :int(city::DistrictKind::OssuaryGate);
        enterCityHubInternal(arrivalDistrict,true);
        if(city){
            const Vec3 pos=city->layout().feet();
            if(fromDeath)emit("audio/ward_bell.wav",pos+Vec3{0,1.1f,0},.88f,SoundPriority::Foreground);
            else foley("descent_complete",pos+Vec3{0,1.1f,0},.88f,SoundPriority::Foreground);
        }
    }

    bool enterFloorFromCity(int floor) {
        ensureHubSeeds();
        if(floor<0 || floor>=8)return false;
        if((hubLoop.unlockedFloorMask & (1u<<floor))==0u)return false;
        hubLoop.enabled=true;
        hubLoop.activeFloor=floor;
        hubLoop.selectedGateFloor=floor;
        stripGroundItems();
        // Top off stamina & purge residual effects before entering the Ossuary so City walking
        // can NEVER trigger rapid stamina/HP loss right on dungeon entry!
        player.champion.stamina.current=player.champion.stamina.maximum;
        if(player.champion.food<1000)player.champion.food=1500;
        if(player.champion.water<1000)player.champion.water=1500;
        player.champion.extinguish();
        player.champion.purgeVenom();
        walked=0.f;metabolic=0.f;exertionDelay=0.f;stride=0.f;
        // Snapshot pre-run inventory + discipline XP/levels so premature entrance leave forfeits run gains cleanly!
        hubLoop.preRunSnapshot=inv.save();
        hubLoop.preRunReinforced=reinforcedItems;
        hubLoop.hasPreRunSnapshot=true;
        cityGateInThreshold=false;
        dungeonEntranceConfirmReady=false;
        dungeonEntranceCooldown=1.25f;
        deathScreen.reset();
        city.reset();
        lastCityArtRevision=0;
        endCombatMotion();retreatedRoom=-1;retreatHeld=false;
        freeLadder.reset();jumpVault.reset();verticalDrop.reset();gravityVisual.reset();
        elevatorChainTimer=0.f;elevatorCallHeld={};
        worldAnimTime=0.0;
        dockBook();open=false;paused=false;deathMenu=false;
        psxChestStart.clear();
        savedAnatomy.clear();groupLootDropped.clear();chestLootIds.clear();
        stationRestedItems.clear();workroomCrafts=0;
        workroomHoldTimer.fill(0.f);workroomHoldItem.fill(0);workroomCooldown.fill(0.f);
        totalGroupLootDrops=0;
        extraEnemies.clear();extraProjectiles.clear();thematicImpacts.clear();vistaEnemies.clear();vistaEnemiesRoom=-1;
        roomDecorations.clear();shatteredDecorations.clear();decorDropRolled.clear();totalDecorationDrops=0;roomDecorationsRoom=-1;
        arenaCovers.clear();savedCoverHp.clear();coverDebris.clear();arenaCoversRoom=-1;
        totalCoverBlockedProjectiles=0;totalCoverShattered=0;
        floorBoss.reset();defeatedBossFloors.clear();
        enemyHazardCooldown.fill(0.f);surgicalDotCarry.fill(0.f);totalEnemyTrapHits=0;
        swarmActive=false;swarmRoom=-1;swarmSpecies.clear();swarmReinforceTimer=0.f;swarmWavesSpawned=0;
        multiEnemyHitGrace=0.f;surgicalIdleApproachTimer=0.f;gunfireAlertTimer=0.f;
        activeMeleeAttackerSlot=-1;attackTokenCooldown=0.f;lastAttackTokenSlot=-1;
        activeRangedShooterSlot=-1;rangedTokenCooldown=0.f;totalRangedShotsFired=0;
        leadStrikeStartSeeded=false;totalDodges=0;
        attackingLimbTelegraphFrame.fill(false);lastVistaLimbTelegraphs=0;surgicalBulletTime.reset();
        poisonPulsesCap=0;totalDirectDamageTaken=0;totalPoisonDamageTaken=0;lastWeakPointMarkers.fill(0);
        windowShatters.clear();windowAmbushRolled.clear();windowBrokenRooms.clear();
        windowPassRoom=-1;roomsSinceWindowAmbush=2;roomTimeElapsed=0.f;roomEntrySeeded=false;
        resetCrossing();
        const uint32_t fSeed=hubLoop.floorSeeds[size_t(floor)];
        dungeon=std::make_unique<DungeonRun>(
            DungeonRun::forFloor(assetsRoot,floor,fSeed,hubLoop.playspace,hubLoop.expanded));
        dungeon->usePsxChests=psxAssetsEnabled();
        if(psxAssetsEnabled())dungeon->refreshArt();
        // Restore persistent explored map for this floor seed (survives death & premature leave,
        // resetting ONLY when floorSeeds[floor] changes after boss defeat!).
        if(hubLoop.exploredSeed[size_t(floor)]==fSeed){
            for(int rid:hubLoop.exploredRooms[size_t(floor)]){
                if(dungeon->layout.containsRoom(rid))dungeon->explored.insert(rid);
            }
        }else{
            hubLoop.exploredSeed[size_t(floor)]=fSeed;
            hubLoop.exploredRooms[size_t(floor)].clear();
        }
        syncExploredMapToHub();
        initBossArenaEncounter();
        ensureStarterLantern(starterLamp);
        ++meshSerial;
        interrupt();
        return true;
    }

    float cityStorageChestFrameFor(const RelicWeapon& chest) const {
        if(cityChestOpen<=1e-4f)return psxClipFrame(chest,"closed",0.f,"open",0.f);
        return psxClipFrame(chest,"open",std::clamp(cityChestOpen,0.f,1.f),"closed",0.f);
    }

    static constexpr float kCityStorageDaisTopY = 0.048f;

    Pose cityStorageChestPose() const {
        const Vec3 base=city->storageChestPos();
        const Vec3 fwd=iron::unit({city->storageChestForward().x,0.f,city->storageChestForward().z},{0.f,0.f,-1.f});
        const float yaw=std::atan2(-fwd.x,-fwd.z);
        return {base+Vec3{0.f,kCityStorageDaisTopY,0.f},iron::angles(yaw)};
    }

    // 20-Slot City Storage Chest spatial tray (4 rows x 5 columns above the open coffer,
    // anchored cleanly to city_storage_chest.md3's tag_tray so all 20 slots sit completely
    // unobstructed above the open rim and in front of the hinged arched lid!)
    std::optional<Vec3> cityStorageSlotPos(size_t slot) const {
        if(!city || slot>=ControlsScene::kCityStorageSlots)return std::nullopt;
        if(city->layout().currentIndex()!=city::CityRun::storageChestDistrict())return std::nullopt;
        const Pose chestPose=cityStorageChestPose();
        Vec3 trayLocal{0.f,0.830f,-0.035f};
        if(psx && psx->hasCityStorageChest()){
            const auto& chest=psx->cityStorageChest();
            const float openFrame=psxClipFrame(chest,"open",1.f,"closed",0.f);
            if(const auto tag=chest.tag("tag_tray",openFrame))trayLocal=*tag;
            else if(const auto tag0=chest.tag("tag_tray",0.f))trayLocal=*tag0;
        }
        const int row=int(slot/5);
        const int col=int(slot%5);
        const Vec3 slotLocal=trayLocal+Vec3{
            (float(col)-2.f)*0.155f,
            (float(row)-1.5f)*0.140f,
            (float(row)-1.5f)*0.020f
        };
        return hands::apply(chestPose,slotLocal);
    }

    bool cityStorageDeposit(int hand,int slot=-1) {
        if(hand<0 || hand>=2)return false;
        const uint64_t id=inv.at(Place::Hand,hand);
        if(!id)return false;
        size_t chosen=ControlsScene::kCityStorageSlots;
        if(slot>=0){
            if(size_t(slot)>=ControlsScene::kCityStorageSlots || hubLoop.cityStorage[size_t(slot)].occupied)return false;
            chosen=size_t(slot);
        }else{
            for(size_t i=0;i<ControlsScene::kCityStorageSlots;++i){
                if(!hubLoop.cityStorage[i].occupied){chosen=i;break;}
            }
        }
        if(chosen>=ControlsScene::kCityStorageSlots)return false;
        const auto& item=inv.items().at(id);
        hubLoop.cityStorage[chosen].occupied=true;
        hubLoop.cityStorage[chosen].item=StoredItemSnapshot::fromItem(item,reinforcedItems.contains(id));
        Json doc=inv.save();
        Json kept=Json::array();
        for(const auto& row:doc.at("items")){
            if(row.at("id").get<uint64_t>()!=id)kept.push_back(row);
        }
        doc["items"]=std::move(kept);
        inv.restore(doc);
        reinforcedItems.erase(id);
        falling.erase(id);
        grip[hand].drag=false;
        const Vec3 fxPos=cityStorageSlotPos(chosen).value_or(hands[hand]?hands[hand]->p:motion.head.p);
        foley("stash",fxPos,.72f,SoundPriority::Normal);
        return true;
    }

    bool cityStorageWithdraw(int hand,int slot) {
        if(hand<0 || hand>=2 || slot<0 || size_t(slot)>=ControlsScene::kCityStorageSlots)return false;
        if(inv.at(Place::Hand,hand)!=0)return false;
        auto& cellSlot=hubLoop.cityStorage[size_t(slot)];
        if(!cellSlot.occupied)return false;
        const auto& snap=cellSlot.item;
        if(!inv.itemDefinitions().contains(snap.key))return false;
        const auto& def=inv.definition(snap.key);
        if(inv.provisionFull(snap.key)){
            errorSignal=.38f;
            foley("inventory_full",hands[hand]?hands[hand]->p:motion.head.p);
            return false;
        }
        Json doc=inv.save();
        uint64_t nextId=1;
        bool otherHasWeapon=false,otherTwoHanded=false;
        for(const auto& row:doc.at("items")){
            nextId=std::max(nextId,row.at("id").get<uint64_t>()+1);
            if(row.at("place")=="hand" && row.at("slot").get<int>()==(1-hand) && !row.value("carriedOnly",false)){
                const auto& od=inv.definition(row.at("key").get<std::string>());
                if(od.kind==Kind::Weapon){otherHasWeapon=true;otherTwoHanded=od.twoHanded;}
            }
        }
        const bool carriedOnly=(def.kind==Kind::Weapon && otherHasWeapon && (def.twoHanded || otherTwoHanded));
        doc.at("items").push_back(snap.toInventoryRow(nextId,def,"hand",hand,{},carriedOnly));
        const std::string withdrawnKey=snap.key;
        inv.restore(doc);
        if(snap.reinforced)reinforcedItems.insert(nextId);
        cellSlot.occupied=false;
        cellSlot.item=StoredItemSnapshot{};
        switches()[hand]=true;
        grip[hand].drag=true;
        const Vec3 fxPos=cityStorageSlotPos(size_t(slot)).value_or(hands[hand]?hands[hand]->p:motion.head.p);
        foley(itemCue(withdrawnKey,"pickup"),fxPos,.75f,SoundPriority::Normal);
        return true;
    }

    void drawStoredItemMiniature(const StoredItemSnapshot& snap,Pose pose,float fitSize) {
        if(!inv.itemDefinitions().contains(snap.key))return;
        const auto& d=inv.definition(snap.key);
        const int fabric=(d.kind==Kind::Armour)?snap.durability:100;
        const auto* model=relic(snap.key);
        const auto* garment=(d.kind==Kind::Armour)?psxWearable(d.asset):nullptr;
        const auto* pickup=(d.kind==Kind::Item)?psxPickupForItem(snap.key):nullptr;
        if(garment){garment->placeArmour(relicGeometry,pose,fitSize,true,false,fabric);return;}
        if(model){
            const float factor=fitSize/std::max(0.05f,model->extent);
            Pose preview=pose;
            if(model->isPolearm())
                preview.q=iron::compose(pose.q,iron::compose(iron::angles(0.f,0.f,.70f),iron::angles(-iron::pi*.5f)));
            model->draw(relicGeometry,0.f,
                [&](Vec3 p){return hands::apply(preview,(p-model->centre)*factor);},
                [&](Vec3,Vec3 n){return rotate(preview.q,n);},
                false,{1,1,1},snap.cylinderIndex);
            return;
        }
        if(pickup){pickup->place(relicGeometry,pose,0.f,fitSize,true);return;}
        ++legacyAssetDraws;
        art.draw(meshes[modelBatch(d.asset)],d.asset,pose,fitSize,true,fabric,{});
    }

    // 6-plane icosahedral omnidirectional volumetric halo (12 tris / 36 verts)
    // matching controls_gl.hpp glow == 14 contract: UVs [0,1]x[0,1] centered at (0.5,0.5),
    // |n_i . n_j| = 0.447 < 0.75 so GouraudNormals preserves crisp per-plane normals.
    static void appendVolumetricHalo(WorldMesh& out,Vec3 center,float radius,Vec3 color,
                                     float materialCode=14.f) {
        if(!(radius>1e-4f))return;
        static constexpr std::array<Vec3,6> kIcoNormals{{
            { 0.f,         0.52573111f,  0.85065081f},
            { 0.f,         0.52573111f, -0.85065081f},
            { 0.52573111f, 0.85065081f,  0.f},
            {-0.52573111f, 0.85065081f,  0.f},
            { 0.85065081f, 0.f,          0.52573111f},
            { 0.85065081f, 0.f,         -0.52573111f},
        }};
        for(const Vec3& n:kIcoNormals){
            const Vec3 ref=(std::abs(n.y)<0.9f)?Vec3{0.f,1.f,0.f}:Vec3{1.f,0.f,0.f};
            const Vec3 u=iron::unit(iron::cross(n,ref),{1.f,0.f,0.f});
            const Vec3 v=iron::cross(n,u);
            const Vec3 du=u*radius;
            const Vec3 dv=v*radius;
            const iron::WorldVertex v00{center-du-dv,color,0.f,0.f,materialCode};
            const iron::WorldVertex v10{center+du-dv,color,1.f,0.f,materialCode};
            const iron::WorldVertex v11{center+du+dv,color,1.f,1.f,materialCode};
            const iron::WorldVertex v01{center-du+dv,color,0.f,1.f,materialCode};
            out.push_back(v00); out.push_back(v10); out.push_back(v11);
            out.push_back(v00); out.push_back(v11); out.push_back(v01);
        }
    }

    static void appendVolumetricTube(WorldMesh& out,Vec3 base,Vec3 tip,float rBase,float rTip,
                                     Vec3 color,float materialCode,int sides=12) {
        const Vec3 axis=tip-base;
        const float len=iron::length(axis);
        if(len<1e-4f || sides<4)return;
        const Vec3 dir=axis*(1.f/len);
        const Vec3 ref=(std::abs(dir.y)<0.92f)?Vec3{0.f,1.f,0.f}:Vec3{1.f,0.f,0.f};
        const Vec3 right=iron::unit(iron::cross(ref,dir),{1.f,0.f,0.f});
        const Vec3 upAxis=iron::cross(dir,right);
        for(int i=0;i<sides;++i){
            const float a0=(2.f*iron::pi*float(i))/float(sides);
            const float a1=(2.f*iron::pi*float(i+1))/float(sides);
            const Vec3 r0=right*std::cos(a0)+upAxis*std::sin(a0);
            const Vec3 r1=right*std::cos(a1)+upAxis*std::sin(a1);
            const Vec3 b0=base+r0*rBase, b1=base+r1*rBase;
            const Vec3 t0=tip+r0*rTip,   t1=tip+r1*rTip;
            // Closed cone/cylinder uses uv.x=0.5f so Fresnel edge falloff handles 360-deg softening!
            const iron::WorldVertex vb0{b0,color,0.5f,0.0f,materialCode};
            const iron::WorldVertex vb1{b1,color,0.5f,0.0f,materialCode};
            const iron::WorldVertex vt0{t0,color,0.5f,1.0f,materialCode};
            const iron::WorldVertex vt1{t1,color,0.5f,1.0f,materialCode};
            out.push_back(vb0); out.push_back(vb1); out.push_back(vt1);
            out.push_back(vb0); out.push_back(vt1); out.push_back(vt0);
        }
    }

    static void drawRomanGlyph(WorldMesh& out,Pose face,int floorIndex,float h,Vec3 color,bool emissive) {
        static constexpr std::array<const char*,8> kRomans{"I","II","III","IV","V","VI","VII","VIII"};
        const char* text=kRomans[size_t(std::clamp(floorIndex,0,7))];
        const size_t n=std::strlen(text);
        const float cw=h*0.52f;
        const float gap=h*0.18f;
        const float totalW=float(n)*cw+float(std::max<size_t>(1,n)-1)*gap;
        const float w=h*0.11f;
        const size_t first=out.size();
        for(size_t i=0;i<n;++i){
            const float cx=-totalW*0.5f+cw*0.5f+float(i)*(cw+gap);
            const float top=h*0.5f, bot=-h*0.5f;
            if(text[i]=='I'){
                parchment::stroke(out,face,{cx,bot,0},{cx,top,0},w,color);
                parchment::stroke(out,face,{cx-cw*.36f,top,0},{cx+cw*.36f,top,0},w*.75f,color);
                parchment::stroke(out,face,{cx-cw*.36f,bot,0},{cx+cw*.36f,bot,0},w*.75f,color);
            }else if(text[i]=='V'){
                parchment::stroke(out,face,{cx-cw*.42f,top,0},{cx,bot,0},w,color);
                parchment::stroke(out,face,{cx+cw*.42f,top,0},{cx,bot,0},w,color);
            }
        }
        if(emissive){
            for(size_t i=first;i<out.size();++i)out[i].textured=3.f;
        }
    }

    void drawCityStorageChest() {
        if(!city || city->layout().currentIndex()!=city::CityRun::storageChestDistrict())return;
        const Pose chestPose=cityStorageChestPose();
        auto& flat=meshes[flatBatch];
        const Vec3 gold{.78f,.56f,.22f};
        if(psx && psx->hasCityStorageChest()){
            const auto& chest=psx->cityStorageChest();
            const float frame=cityStorageChestFrameFor(chest);
            chest.place(relicGeometry,chestPose,frame,1.f,false);
        }else{
            ++legacyAssetDraws;
            const Vec3 oak{.23f,.13f,.08f}, darkOak{.16f,.09f,.05f}, ironCol{.19f,.21f,.24f};
            // Fallback procedural reliquary chest base (only if city_storage_chest.md3 is absent)
            box(flat,chestPose,{0.f,.22f,0.f},{.39f,.22f,.22f},oak);
            box(flat,chestPose,{0.f,.035f,0.f},{.41f,.035f,.24f},ironCol);
            box(flat,chestPose,{0.f,.42f,0.f},{.405f,.022f,.235f},ironCol);
            for(float sx:{-.34f,-.12f,.12f,.34f})
                box(flat,chestPose,{sx,.22f,0.f},{.018f,.225f,.232f},ironCol);
            box(flat,chestPose,{0.f,.33f,-.226f},{.055f,.068f,.012f},gold);
            box(flat,chestPose,{0.f,.31f,-.235f},{.014f,.026f,.010f},darkOak);
            const float openAngle=cityChestOpen*1.48f;
            const Pose lidHinge{hands::apply(chestPose,{0.f,.44f,.21f}),
                                iron::compose(chestPose.q,hands::axisAngle({1.f,0.f,0.f},openAngle))};
            box(flat,lidHinge,{0.f,.055f,-.21f},{.395f,.055f,.22f},darkOak);
            for(float sx:{-.34f,0.f,.34f})
                box(flat,lidHinge,{sx,.058f,-.21f},{.018f,.060f,.226f},ironCol);
        }

        // Clean 4x5 spatial storage tray (20 physical slots!) anchored to tag_tray,
        // unobstructed above the open MD3 chest cavity and clear of the hinged arched lid.
        if(cityChestOpen>0.15f){
            for(size_t s=0;s<ControlsScene::kCityStorageSlots;++s){
                const auto sp=cityStorageSlotPos(s);
                if(!sp)continue;
                bool hovered=false;
                for(int h=0;h<2;++h){
                    if(hands[h] && iron::length(hands[h]->p-*sp)<.11f){hovered=true;break;}
                }
                const auto& slot=hubLoop.cityStorage[s];
                const Vec3 frameCol=hovered?Vec3{.42f,.96f,.86f}:(slot.occupied?gold:Vec3{.34f,.27f,.18f});
                const Pose cellPose{*sp,chestPose.q};
                const size_t cellStart=flat.size();
                // Corner frame bars around each slot cell so every slot reads crisply at a glance
                const float hw=.064f, hh=.056f, th=.0045f;
                box(flat,cellPose,{0.f, hh,0.f},{hw,th,th},frameCol);
                box(flat,cellPose,{0.f,-hh,0.f},{hw,th,th},frameCol);
                box(flat,cellPose,{-hw,0.f,0.f},{th,hh,th},frameCol);
                box(flat,cellPose,{ hw,0.f,0.f},{th,hh,th},frameCol);
                if(hovered || slot.occupied){
                    for(size_t i=cellStart;i<flat.size();++i)flat[i].textured=3.f;
                }
                if(slot.occupied){
                    const float bob=0.006f*std::sin(float(worldAnimTime*2.1)+float(s)*0.6f);
                    const Pose itemPose{*sp+Vec3{0.f,bob,0.f},
                                        iron::compose(chestPose.q,iron::angles(0.28f))};
                    drawStoredItemMiniature(slot.item,itemPose,0.095f);
                }
            }
        }
    }

    void drawCityOssuaryGate() {
        if(!city || city->layout().currentIndex()!=int(city::DistrictKind::OssuaryGate))return;
        auto& flat=meshes[flatBatch];
        const auto& gates=city->floorGates();
        for(int f=0;f<8;++f){
            const auto& g=gates[size_t(f)];
            const Vec3 fwd=iron::unit({g.forward.x,0.f,g.forward.z},{1.f,0.f,0.f});
            const float yaw=std::atan2(fwd.x,fwd.z);
            const Pose face{g.glyphCenter+fwd*0.025f,iron::angles(yaw)};
            const bool unlocked=(hubLoop.unlockedFloorMask & (1u<<f))!=0u;
            const bool selected=(hubLoop.selectedGateFloor==f) && unlocked;
            const float pulse=0.82f+0.18f*std::sin(float(worldAnimTime*3.4)+float(f));
            // Carved stone plinth plaque (trimmed cleanly to sit inside each stele with crisp gaps)
            box(flat,face,{0.f,0.f,-.016f},{.082f,.105f,.014f},{.20f,.19f,.21f});
            if(unlocked){
                const Vec3 glyphCol=selected
                    ?Vec3{.98f,.84f,.40f}*pulse
                    :Vec3{.34f,.92f,.84f}*pulse;
                drawRomanGlyph(flat,face,f,0.086f,glyphCol,true);
                if(selected){
                    const size_t b0=flat.size();
                    const float hw=.086f, hh=.109f, th=.006f;
                    box(flat,face,{0.f, hh,.004f},{hw,th,th},Vec3{.98f,.80f,.34f});
                    box(flat,face,{0.f,-hh,.004f},{hw,th,th},Vec3{.98f,.80f,.34f});
                    box(flat,face,{-hw,0.f,.004f},{th,hh,th},Vec3{.98f,.80f,.34f});
                    box(flat,face,{ hw,0.f,.004f},{th,hh,th},Vec3{.98f,.80f,.34f});
                    for(size_t i=b0;i<flat.size();++i)flat[i].textured=3.f;
                }
            }else{
                drawRomanGlyph(flat,face,f,0.078f,{.28f,.27f,.30f},false);
                // Sealed wrought-iron bars over locked floor runes
                for(float bx:{-.044f,0.f,.044f})
                    box(flat,face,{bx,0.f,.010f},{.006f,.108f,.006f},{.14f,.15f,.18f});
            }
        }
        // Crisp pulsing diegetic secondary-confirmation ring & floor rune at the Ossuary Gate threshold!
        const Vec3 portalPos=city->dungeonEntryPortalPos();
        const float ringPulse=0.72f+0.28f*std::sin(float(worldAnimTime*5.2));
        const float ringRad=cityGateInThreshold?(0.50f+0.03f*ringPulse):0.42f;
        const Vec3 ringCol=cityGateInThreshold
            ?(Vec3{1.0f,.84f,.34f}*ringPulse)
            :(Vec3{.34f,.90f,.84f}*(0.70f+0.20f*ringPulse));
        const size_t ringStart=flat.size();
        constexpr int kRingSegs=20;
        const float ringY=portalPos.y+0.055f;
        for(int i=0;i<kRingSegs;++i){
            const float a0=2.f*iron::pi*float(i)/float(kRingSegs);
            const float a1=2.f*iron::pi*float(i+1)/float(kRingSegs);
            const Vec3 p0{portalPos.x+std::cos(a0)*ringRad,ringY,portalPos.z+std::sin(a0)*ringRad};
            const Vec3 p1{portalPos.x+std::cos(a1)*ringRad,ringY,portalPos.z+std::sin(a1)*ringRad};
            rod(flat,p0,p1,cityGateInThreshold?.016f:.010f,ringCol);
        }
        if(cityGateInThreshold){
            // Floating vertical confirm rune chevron at chest height inside the gate arch
            const Vec3 toHead{motion.head.p.x-portalPos.x,0.f,motion.head.p.z-portalPos.z};
            const float yaw=(iron::length(toHead)>0.05f)?std::atan2(toHead.x,toHead.z):0.f;
            const Pose runePose{portalPos+Vec3{0.f,1.22f,0.f},iron::angles(yaw)};
            drawRomanGlyph(flat,runePose,hubLoop.selectedGateFloor,0.14f,ringCol,true);
            gothicLine(flat,runePose,"PULL TRIGGER OR GRIP TO ENTER",-0.145f,0.01f,0.0028f,ringCol);
        }
        for(size_t i=ringStart;i<flat.size();++i)flat[i].textured=3.f;
    }

    void drawDungeonEntranceExitRing() {
        if(!dungeon || !hubLoop.enabled)return;
        const auto& curRoom=dungeon->layout.room();
        if(curRoom.entry.destination>=0)return; // Strictly Chamber 0 / entrance room!
        auto& flat=meshes[flatBatch];
        const Vec3 doorPos=curRoom.entry.center;
        const float pulse=0.72f+0.28f*std::sin(float(worldAnimTime*4.6));
        const Vec3 col=dungeonEntranceConfirmReady
            ?(Vec3{0.96f,0.34f,0.18f}*pulse)
            :(Vec3{0.62f,0.32f,0.22f}*(0.55f+0.25f*pulse));
        const float rad=dungeonEntranceConfirmReady?0.42f:0.30f;
        const float y=curRoom.height(doorPos.x,doorPos.z)+0.045f;
        const size_t start=flat.size();
        for(int i=0;i<16;++i){
            const float a0=2.f*iron::pi*float(i)/16.f;
            const float a1=2.f*iron::pi*float(i+1)/16.f;
            rod(flat,{doorPos.x+std::cos(a0)*rad,y,doorPos.z+std::sin(a0)*rad},
                {doorPos.x+std::cos(a1)*rad,y,doorPos.z+std::sin(a1)*rad},
                dungeonEntranceConfirmReady?.014f:.009f,col);
        }
        if(dungeonEntranceConfirmReady){
            const Vec3 inward=iron::unit({curRoom.entry.forward.x,0.f,curRoom.entry.forward.z},{0.f,0.f,1.f});
            const Pose face{doorPos+inward*0.18f+Vec3{0.f,1.28f,0.f},iron::angles(std::atan2(inward.x,inward.z))};
            gothicLine(flat,face,"ABANDON RUN  FORFEIT LOOT AND XP",0.04f,0.01f,0.0024f,col);
            gothicLine(flat,face,"PULL TRIGGER OR GRIP TO LEAVE",-0.04f,0.01f,0.0024f,Vec3{0.98f,0.82f,0.44f});
        }
        for(size_t i=start;i<flat.size();++i)flat[i].textured=3.f;
    }

    void drawGhostTombstone() {
        if(!ghostTombstoneVisibleInCurrentRoom())return;
        auto& flat=meshes[flatBatch];
        const Vec3 base=hubLoop.tombstone.position;
        const Vec3 toHead{motion.head.p.x-base.x,0.f,motion.head.p.z-base.z};
        const float yaw=(iron::length(toHead)>0.05f)?std::atan2(toHead.x,toHead.z):0.f;
        const Pose tombPose{base,iron::angles(yaw)};
        const float pulse=0.80f+0.20f*std::sin(float(worldAnimTime*2.8));
        const Vec3 spectralStone{.34f,.64f,.66f};
        const Vec3 boneGlow=Vec3{.62f,.98f,.92f}*pulse;

        const size_t first=flat.size();
        // Stepped ossuary plinth + gothic arched gravestone slab
        box(flat,tombPose,{0.f,.05f,0.f},{.24f,.05f,.14f},spectralStone*0.72f);
        box(flat,tombPose,{0.f,.44f,0.f},{.19f,.36f,.065f},spectralStone);
        box(flat,tombPose,{0.f,.84f,0.f},{.14f,.075f,.060f},spectralStone*1.08f);
        box(flat,tombPose,{0.f,.93f,0.f},{.075f,.045f,.052f},spectralStone*1.15f);
        // Luminous engraved chalice-cross sigil on both front and back faces
        for(float side:{-.068f,.068f}){
            box(flat,tombPose,{0.f,.52f,side},{.016f,.19f,.006f},boneGlow);
            box(flat,tombPose,{0.f,.58f,side},{.095f,.016f,.006f},boneGlow);
            box(flat,tombPose,{0.f,.36f,side},{.045f,.012f,.006f},boneGlow*0.85f);
        }
        // Drifting spectral motes spiraling upward around the gravestone
        for(int m=0;m<10;++m){
            const float phase=std::fmod(float(worldAnimTime)*0.45f+float(m)*0.1f,1.f);
            const float ang=phase*6.28318f*1.5f+float(m)*0.9f;
            const float rad=0.18f+0.14f*std::sin(phase*3.14159f);
            const Vec3 mp=base+Vec3{std::cos(ang)*rad,0.18f+phase*2.15f,std::sin(ang)*rad};
            box(flat,{mp,{}},{},{.015f,.015f,.015f},boneGlow*(1.f-0.55f*phase));
        }
        for(size_t i=first;i<flat.size();++i)flat[i].textured=3.f;
    }

    void drawDynamicVolumetricLights() {
        auto& vol=meshes[volumetricBatch];
        // 1. Pilgrim Lantern omnidirectional radial volumetric glow halo (glow == 14.f).
        //    pilgrim_lantern.md3 is a 4-sided glass-cage hanging lantern suspended from a top
        //    brass bail — both held and hooked states emit a centered 360-degree soft radial
        //    glow halo around the flame diamond (NEVER a directional spotlight cone!).
        auto emitLanternHalo=[&](Vec3 flameCenter,float radius,bool incensed){
            const float flicker=0.93f+0.07f*std::sin(float(worldAnimTime*5.8));
            const Vec3 tint=incensed?(Vec3{1.0f,.76f,.38f}*flicker):(Vec3{.96f,.88f,.64f}*flicker);
            appendVolumetricHalo(vol,flameCenter,radius,tint,14.f);
        };
        if(dungeon || city){
            for(int h=0;h<2;++h){
                const auto id=inv.at(Place::Hand,h);
                if(!id || !hands[h])continue;
                if(dungeon && !dungeon->burning[h])continue;
                const auto& item=inv.items().at(id);
                if(item.key!="pilgrim_lantern")continue;
                const auto lamp=heldProp(h,item.key);
                emitLanternHalo(lanternFlameWorldPos(lamp,hands[h]->p),0.45f,item.incensed);
            }
            if(mountedLampLit && inv.at(Place::LanternHook,0)){
                const auto& item=inv.items().at(inv.at(Place::LanternHook,0));
                if(item.key=="pilgrim_lantern"){
                    const auto pose=mountedLamp();
                    emitLanternHalo(lanternFlameWorldPos(pose,lanternHook().p),0.42f,item.incensed);
                }
            }
        }

        // 2. Ghost Tombstone spectral volumetric spirit beam (material=15.f)
        if(ghostTombstoneVisibleInCurrentRoom()){
            const Vec3 base=hubLoop.tombstone.position;
            const float pulse=0.84f+0.16f*std::sin(float(worldAnimTime*2.6));
            appendVolumetricTube(vol,base+Vec3{0.f,0.12f,0.f},base+Vec3{0.f,3.15f,0.f},
                                 0.22f,0.34f,Vec3{.36f,.96f,.88f}*pulse,15.f,14);
            appendVolumetricTube(vol,base+Vec3{0.f,0.20f,0.f},base+Vec3{0.f,2.60f,0.f},
                                 0.09f,0.14f,Vec3{.78f,.99f,.95f}*pulse,15.f,10);
        }

        // 3. Boss Arena Return Portal vertical volumetric column (material=15.f)
        if(dungeon && dungeon->bossReturnPortalActive()){
            const Vec3 pc=dungeon->bossReturnPortalCenter();
            const float pulse=0.86f+0.14f*std::sin(float(worldAnimTime*3.2));
            appendVolumetricTube(vol,pc+Vec3{0.f,0.04f,0.f},pc+Vec3{0.f,3.40f,0.f},
                                 0.34f,0.48f,Vec3{.42f,.96f,.86f}*pulse,15.f,14);
            appendVolumetricTube(vol,pc+Vec3{0.f,0.08f,0.f},pc+Vec3{0.f,2.95f,0.f},
                                 0.14f,0.20f,Vec3{.95f,.86f,.48f}*pulse,15.f,10);
        }

        // 4. City Ossuary Entry Gate volumetric shimmer column (material=15.f)
        if(city && city->layout().currentIndex()==int(city::DistrictKind::OssuaryGate)){
            const Vec3 pc=city->dungeonEntryPortalPos();
            const float pulse=0.85f+0.15f*std::sin(float(worldAnimTime*2.4));
            appendVolumetricTube(vol,pc+Vec3{0.f,0.04f,0.f},pc+Vec3{0.f,3.10f,0.f},
                                 0.32f,0.46f,Vec3{.32f,.88f,.82f}*pulse,15.f,12);
        }
    }

    void stepCityInteractions(float dt,const std::array<bool,2>& down,const std::array<bool,2>& fire,
                              const std::array<bool,2>& gripEdge,const std::array<bool,2>& fireEdge) {
        if(!city)return;
        gateEntryCooldown=std::max(0.f,gateEntryCooldown-dt);
        if(city->layout().currentIndex()==city::CityRun::storageChestDistrict()){
            const Vec3 chestPos=city->storageChestPos();
            const float distXZ=std::hypot(motion.head.p.x-chestPos.x,motion.head.p.z-chestPos.z);
            bool handNear=false;
            for(int h=0;h<2;++h){
                if(hands[h] && iron::length(hands[h]->p-(chestPos+Vec3{0.f,.55f,0.f}))<0.95f){
                    handNear=true;break;
                }
            }
            const float openThresh=(cityChestOpen>0.5f)?1.30f:1.15f;
            const float targetOpen=(distXZ<openThresh || handNear)?1.f:0.f;
            const float speed=2.4f;
            if(cityChestOpen<targetOpen){
                if(cityChestOpen<=1e-4f)foley("stash",chestPos+Vec3{0.f,.42f,0.f},.45f,SoundPriority::Normal);
                cityChestOpen=std::min(targetOpen,cityChestOpen+dt*speed);
            }else if(cityChestOpen>targetOpen){
                cityChestOpen=std::max(targetOpen,cityChestOpen-dt*speed);
            }
        }else{
            cityChestOpen=0.f;
        }
        if(paused || open || city->layout().currentIndex()!=int(city::DistrictKind::OssuaryGate))return;

        // 1. Diegetic Floor Gate Glyph selection (I..VIII)
        const auto& gates=city->floorGates();
        for(int h=0;h<2;++h){
            bool touchingAny=false;
            if(hands[h]){
                const Vec3 hp=hands[h]->p;
                for(int f=0;f<8;++f){
                    const auto& g=gates[size_t(f)];
                    if(iron::length(hp-g.glyphCenter)<=std::max(0.18f,g.interactRadius)){
                        touchingAny=true;
                        const bool act=(!gateTouchHeld[h] || gripEdge[h] || fireEdge[h]);
                        if(act){
                            if((hubLoop.unlockedFloorMask & (1u<<f))!=0u){
                                if(hubLoop.selectedGateFloor!=f){
                                    hubLoop.selectedGateFloor=f;
                                    city->setSelectedFloor(f);
                                    emit("audio/ward_bell.wav",g.glyphCenter,.55f,SoundPriority::Normal);
                                }else if(fireEdge[h] || gripEdge[h]){
                                    if(gateEntryCooldown<=0.f && enterFloorFromCity(f))return;
                                }
                            }else if(fireEdge[h] || gripEdge[h] || !gateTouchHeld[h]){
                                foley("inventory_full",g.glyphCenter,.60f,SoundPriority::Normal);
                            }
                        }
                        break;
                    }
                }
            }
            gateTouchHeld[h]=touchingAny && (down[h] || fire[h] || touchingAny);
        }

        // 2. Ossuary Entry Gate requires EXPLICIT secondary confirmation (trigger or grip
        //    while standing in the gate threshold) — NEVER launches on accidental proximity walk-in!
        cityGateInThreshold=false;
        if((hubLoop.unlockedFloorMask & (1u<<hubLoop.selectedGateFloor))!=0u){
            const Vec3 portalPos=city->dungeonEntryPortalPos();
            const float trigR=std::max(0.45f,city->dungeonEntryPortalTriggerRadius()+0.12f);
            const float dXZ=std::hypot(motion.head.p.x-portalPos.x,motion.head.p.z-portalPos.z);
            if(dXZ<=trigR){
                cityGateInThreshold=true;
                const bool confirmed=(fireEdge[0] || fireEdge[1] || gripEdge[0] || gripEdge[1]);
                if(gateEntryCooldown<=0.f && confirmed){
                    enterFloorFromCity(hubLoop.selectedGateFloor);
                    return;
                }
                if(messageTime<=0.05f){
                    hint("PULL TRIGGER OR GRIP TO ENTER OSSUARY");
                }
            }
        }
    }
    uint64_t meshSerial=0;
    WorldMesh mappedFeatures;
    std::filesystem::path assetsRoot;
    Vec3 targetCenter()const{
        if(!dungeon)return practiceCenter;
        if(floorBoss.active && !floorBoss.defeated){
            const auto* st=surgicalEncounter.slotState(0);
            const float drop=(st && st->is_boss)?st->bossPostureDropM():0.f;
            return floorBoss.foot+Vec3{0.f,std::max(.55f,floorBoss.height*.52f-drop),0.f};
        }
        if(surgicalEnabled){
            if(const auto* st=surgicalEncounter.slotState(0); st && st->alive() && st->isWallOrCeilingCrawling()){
                return st->foot+iron::rotate(st->orientation(),Vec3{0.f,st->height_m*.52f,0.f});
            }
        }
        return dungeon->enemyCenter();
    }
    Vec3 weakpointCenter()const{
        if(!dungeon)return practiceCenter;
        if(floorBoss.active && !floorBoss.defeated){
            return bossTagWorld("tag_core").value_or(targetCenter());
        }
        const auto& r=*dungeon;
        if(r.mimic.active>=0)return r.enemyCenter()+Vec3{0,.06f,0};
        if(r.isDouble())return hands::apply({r.denizen,iron::angles(r.enemyYaw)},
            {0,avatar.skeleton().eyeHeight-.15f,.12f});
        if(const auto* model=psxEnemy(r.residentKey())){
            const auto frame=psxFrame(*model,residentStage(),r.attack.seconds,target->staggerSeconds());
            if(const auto tag=model->tag("tag_weakpoint",frame)){
                const float scale=psxScale(*model);
                const auto* surg=surgicalEnabled?surgicalEncounter.slotState(0):nullptr;
                if(surg && surg->alive() && surg->isWallOrCeilingCrawling()){
                    Vec3 crawlFoot=r.denizen;
                    if(surg->crawl_surface==surgical::CrawlSurface::Ceiling && !r.layout.room().outdoors){
                        const float ceilY=roomCeilingYAt(r.layout.room(),r.denizen.x,r.denizen.z);
                        crawlFoot.y=ceilY+(model->centre.y-model->half.y)*scale;
                    }else{
                        crawlFoot.y=r.denizen.y+surg->crawl_elevation_m;
                    }
                    Pose p=psxPose(crawlFoot,r.enemyYaw);
                    p.q=iron::compose(p.q,hands::axisAngle(Vec3{0,0,1},-surg->crawl_roll_rad));
                    return hands::apply(p,*tag*scale);
                }
                return hands::apply(psxPose(r.denizen,r.enemyYaw),*tag*scale);
            }
        }
        return r.motion.socket(r.enemyAsset(),{r.denizen,iron::angles(r.enemyYaw)},
            residentStage(),r.attack.seconds,r.attack.counter,"weakpoint",1.f,r.phase,r.gait,target->staggerSeconds());
    }
    bool hasTarget()const{if(city)return false; return !dungeon || dungeon->enemyPresent() || (floorBoss.active && !floorBoss.defeated);}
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
    // Gameplay popup text guides, prompts, and floating status banners are suppressed for a purely diegetic VR view.
    void hint(std::string,bool=false){}
    struct ControlsPauseMenu {
        bool defeated=false;
        MenuAction page=MenuAction::None;
        std::array<bool,2> ready{};
        std::array<int,2> hover{-1,-1};
        std::string feedback;
        Pose anchor{};
        static constexpr float depth=-.66f, top=.126f, spacing=.05f;
        std::span<const MenuAction> rows(bool dungeon) const{
            using A=MenuAction;
            static constexpr A soundRows[]{A::Quieter,A::Louder,A::Mute,A::Back};
            static constexpr A dungeonRows[]{A::Resume,A::Sound,A::Save,A::Load,A::Redraw,A::Quit};
            static constexpr A practiceRows[]{A::Resume,A::Sound,A::Quit};
            static constexpr A deathRows[]{A::Restart,A::Load,A::Quit};
            if(defeated)return deathRows;
            if(page==A::Sound)return soundRows;
            if(dungeon)return dungeonRows;
            return practiceRows;
        }
        void open(Pose head,bool dead=false){defeated=dead;anchor=head;page=MenuAction::None;feedback.clear();resetInput();}
        void resetInput(){ready={};hover={-1,-1};}
        void report(std::string text){feedback=std::move(text);}
        MenuAction sample(const std::array<hands::Input,2>& input,const std::array<bool,2>& pressed,bool dungeon){
            const auto choices=rows(dungeon);
            auto inv=hands::inverse(anchor.q);
            MenuAction action=MenuAction::None;
            for(int h=0;h<2;++h){
                hover[h]=-1;
                auto ray=input[h].aim?input[h].aim:input[h].grip;
                const auto& tip=input[h].optical[hands::IndexTip];
                const auto& knuckle=input[h].optical[hands::IndexProx];
                if(!ray && tip.positionValid && knuckle.positionValid)
                    ray=Pose{tip.pose.p,hands::align({0,0,-1},iron::unit(tip.pose.p-knuckle.pose.p))};
                if(!ray){ready[h]=false;continue;}
                auto start=rotate(inv,ray->p-anchor.p);
                auto dir=rotate(inv,rotate(ray->q,{0,0,-1}));
                if(dir.z<-.001f){
                    const float t=(depth-start.z)/dir.z;
                    auto hit=start+dir*t;
                    int row=int(std::floor((top-hit.y)/spacing+.5f));
                    if(t>=0 && row>=0 && row<int(choices.size()) && std::abs(hit.x)<.17f &&
                       std::abs(hit.y-(top-row*spacing))<=.022f)hover[h]=row;
                }
                if(!pressed[h])ready[h]=true;
                else{
                    if(ready[h] && hover[h]>=0 && action==MenuAction::None)action=choices[hover[h]];
                    ready[h]=false;
                }
            }
            if(action==MenuAction::Sound || action==MenuAction::Back){
                page=action==MenuAction::Back?MenuAction::None:action;feedback.clear();resetInput();return MenuAction::None;
            }
            return action;
        }
        void draw(WorldMesh& mesh,bool dungeon,bool muted,int volume)const{
            const auto choices=rows(dungeon);
            std::string title=defeated?"YOU DIED":"PAUSED";
            if(page==MenuAction::Sound)title=muted?"SOUND MUTED":"VOLUME "+std::to_string(volume);
            gothicLine(mesh,anchor,title,top+.065f,depth,.0042f);
            for(size_t i=0;i<choices.size();++i){
                std::string text;
                switch(choices[i]){
                case MenuAction::Resume:text="RESUME";break;
                case MenuAction::Restart:text="RESTART DESCENT";break;
                case MenuAction::Sound:text="SOUND";break;
                case MenuAction::Quieter:text="VOLUME DOWN";break;
                case MenuAction::Louder:text="VOLUME UP";break;
                case MenuAction::Mute:text=muted?"UNMUTE":"MUTE";break;
                case MenuAction::Save:text="SAVE";break;
                case MenuAction::Load:text="LOAD";break;
                case MenuAction::Quit:text="QUIT";break;
                case MenuAction::Redraw:text="DEFINE ROOM";break;
                default:text="BACK";break;
                }
                const float y=top-i*spacing;
                const bool selected=hover[0]==int(i)||hover[1]==int(i);
                constexpr float px=.00305f;
                if(selected)text="> "+text+" <";
                gothicLine(mesh,anchor,text,y+4.5f*px,depth,px,selected?Vec3{.56f,1.f,1.f}:Vec3{1,1,1});
            }
            if(!feedback.empty())gothicLine(mesh,anchor,feedback,top-choices.size()*spacing-.006f,depth,.003f);
        }
    };
    Pose upright(Vec3 p)const{
        const auto toward=motion.head.p-p;
        const float yaw=std::hypot(toward.x,toward.z)>.14f?std::atan2(toward.x,toward.z):torsoYaw;
        return {p,iron::angles(yaw)};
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
            Vec3 center{};
            if(definition.kind==Kind::Item){
                if(const auto b=PsxAssets::pickupBoundsForKey(key))center=b->centre;
                else if(const auto* p=psxPickupForItem(key))center=p->centre;
                else center=art.centre(definition.asset);
            }
            pose.p=hands::apply(pose,Vec3{0,.028f,-.012f}-center);
        }
        return pose;
    }
    bool open=false,paused=false,menuHeld=false,muted=false;
    int volume=100;
    ControlsPauseMenu pauseMenu;
    ChainedSpellbook spellbook;
    struct GrimoireState {
        bool opened=false;
        int leaf=-1;
        float openAnim=0.f;
        int adjacent(const Champion& champion,int step)const{
            const int count=int(runes::recipes.size());
            for(int i=1;i<=count;++i){
                const int n=(leaf+step*i+2*count)%count;
                if(champion.knowsRune(RuneSpell(n)))return n;
            }
            return -1;
        }
        void close(){opened=false;leaf=-1;}
        void turn(const Champion& champion){opened=true;leaf=adjacent(champion,1);}
        bool grip(Vec3 local,const Champion& champion,bool reposition=false){
            if(std::abs(local.z)>.064f || std::abs(local.y)>.082f ||
               std::abs(local.x)>(opened?.140f:.084f))return false;
            if(!opened){opened=true;leaf=adjacent(champion,1);}
            else if(!reposition && std::abs(local.x)>=.034f)leaf=adjacent(champion,local.x<0?-1:1);
            return true;
        }
        void step(float dt,bool activeCasting){
            const float target=(opened || activeCasting)?1.f:0.f;
            if(dt>0.f)openAnim=std::clamp(openAnim+(target>openAnim?dt:-dt)*3.2f,0.f,1.f);
        }
    } grimoireState;
    float readingTime=0;
    bool deathMenu=false;
    std::optional<LampKind> starterLamp=LampKind::WatchBeam;
    MenuAction pendingMenu=MenuAction::None;
    int packHand=-1,mark=0;
    float psxPackUnfold=0;
    int obscuredPackHand=-1;float reacquirePack=0;
    bool motionContinuous=false;
    float walked=0;
    float torsoYaw=0,metabolic=0,errorSignal=0,hitSignal=0;
    std::string counterWeapon;
    explicit State(const std::filesystem::path& root):balance(root),player(balance),inv(root,player),avatar(root),art(root),weaponMotion(root),injuries(root),sprites(root),retroEffects(root),
        profiles(Json::parse(std::ifstream(root/"combat/player-weapons.json"))),soundIndex(Json::parse(std::ifstream(root/"audio/combat/index.json"))),attacks(Json::parse(std::ifstream(root/"combat/attacks.json"))),target(std::make_unique<Encounter>(player,"warden")),assetsRoot(root) {
        relicSet.emplace(root);
        psx.emplace(root);
        avatar.usePsxSleeves(root,true);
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
    iron::Quaternion bodyRotation()const{return iron::angles(torsoYaw);}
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
    std::optional<Ammo> pouchSlot(Vec3 hand,bool preferStocked=false,float* outDist=nullptr)const{
        std::optional<Ammo> found;
        const float maxHoriz=preferStocked?.155f:.135f;
        const float maxVert=preferStocked?.180f:.150f;
        float bestScore=1e9f;
        auto scan=[&](bool stockedOnly){
            for(size_t i=0;i<loads.size();++i){
                const Ammo a=Ammo(i);
                if(stockedOnly && !inv.stock(a))continue;
                const Vec3 pocket=hands::apply(beltPocket(a),{0,.030f,0});
                const float dx=hand.x-pocket.x,dz=hand.z-pocket.z,dy=hand.y-pocket.y;
                const float horiz=std::hypot(dx,dz);
                if(horiz<=maxHoriz && std::abs(dy)<=maxVert){
                    const float score=std::hypot(horiz,dy*.65f);
                    if(score<bestScore){bestScore=score;found=a;}
                }
            }
        };
        if(preferStocked)scan(true);
        if(!found)scan(false);
        // Broad front-belt forgiveness when drawing cartridges blindly at the waist:
        // if hand is inside the front belt zone (<= 22 cm horiz, <= 18 cm vert of belt center),
        // snap cleanly to the nearest stocked cartridge pouch.
        if(!found && preferStocked){
            const Vec3 beltMid=hands::apply(beltPocket(Ammo::Cinder),{0,.030f,0});
            const float bHoriz=std::hypot(hand.x-beltMid.x,hand.z-beltMid.z);
            const float bVert=std::abs(hand.y-beltMid.y);
            if(bHoriz<=.22f && bVert<=.18f){
                for(size_t i=0;i<loads.size();++i){
                    const Ammo a=Ammo(i);
                    if(!inv.stock(a))continue;
                    const Vec3 pocket=hands::apply(beltPocket(a),{0,.030f,0});
                    const float score=length(hand-pocket);
                    if(score<bestScore){bestScore=score;found=a;}
                }
            }
        }
        if(outDist)*outDist=bestScore;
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
    Vec3 lanternCup(Pose lamp,Vec3 gripPoint)const{
        if(const auto* pickup=psxPickup("pilgrim_lantern")){
            const auto bounds=psxPickupBounds("pilgrim_lantern",*pickup);
            const float scale=bounds.extent/pickup->extent;
            const auto grip=pickup->tag("tag_grip").value_or(pickup->centre);
            const Vec3 origin=gripPoint-rotate(lamp.q,grip*scale);
            const Vec3 cupLocal{0.f,pickup->centre.y+pickup->half.y*.55f,0.f};
            return origin+rotate(lamp.q,cupLocal*scale);
        }
        return hands::apply(lamp,{0,.175f,0});
    }
    uint64_t incenseCup(int hand)const{
        if(!hands[hand])return 0;
        const auto cone=inv.at(Place::Hand,hand);
        if(!cone || inv.items().at(cone).key!="incense_cone")return 0;
        const Vec3 conePos=psxPickup("incense_cone")
            ? hands::apply(carryGrips[hand].value_or(*hands[hand]),{0,.028f,-.012f})
            : heldProp(hand,"incense_cone").p;
        const Vec3 handPos=hands[hand]->p;
        constexpr float kLoadRadius=.125f;
        auto atCup=[&](Vec3 cup){
            return std::min(length(conePos-cup),length(handPos-cup))<kLoadRadius;
        };
        const auto other=inv.at(Place::Hand,1-hand);
        if(other && hands[1-hand] && inv.items().at(other).key=="pilgrim_lantern" &&
           atCup(lanternCup(heldProp(1-hand,"pilgrim_lantern"),hands[1-hand]->p)))return other;
        const auto hook=inv.at(Place::LanternHook,0);
        if(hook && inv.items().at(hook).key=="pilgrim_lantern" &&
           atCup(lanternCup(mountedLamp(),lanternHook().p)))return hook;
        return 0;
    }
    bool offerIncense(int hand){
        const auto lamp=incenseCup(hand);
        if(!lamp)return false;
        if(inv.loadIncense(lamp,inv.at(Place::Hand,hand))){
            if(lamp==inv.at(Place::Hand,1-hand))switches()[1-hand]=true;
            else if(lamp==inv.at(Place::LanternHook,0))mountedLampLit=true;
            foley("holster_seat",hands[hand]->p,.6f);
            foley("tallow_on",hands[hand]->p,.65f);
            hint("INCENSE LIT");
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
        const auto held=inv.at(Place::Hand,h);
        // Enlarged brass-hook snap radius so clipping the lantern never drops it,
        // while empty-hand draws stay clear of the nearest pack cell (.166 m away).
        const float radius=held?(open?.15f:.17f):(open?.115f:.15f);
        if(length(p-lanternHook().p)>radius)return false;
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
    Pose paperDollBasePose() const {return {doll({0,-.142f,0}),pack.q};}
    float paperDollScale(const RelicWeapon& model) const {
        const float h=std::max(0.05f,model.half.y*2.f);
        return (h>0.50f)?(0.28f/h):1.0f;
    }
    Vec3 armourSpot(int slot) const {
        if(psx && psx->hasPaperDoll()){
            const auto& pd=psx->paperDoll();
            static constexpr std::array<const char*,4> kSlotTags{
                "tag_slot_head","tag_slot_chest","tag_slot_arms","tag_slot_legs"
            };
            const int idx=std::clamp(slot,0,3);
            if(const auto tagPos=pd.tag(kSlotTags[size_t(idx)],0.f)){
                Vec3 local=*tagPos;
                // Keep the interactive arm grab/suture target cleanly outside the chest target
                // (so chest & arm grab spheres and wound suture marks never overlap in VR).
                if(idx==static_cast<int>(BodyPart::Arms)){
                    local.x=-std::max(0.075f,std::abs(local.x));
                }
                const float sc=paperDollScale(pd);
                return hands::apply(paperDollBasePose(),local*sc);
            }
        }
        constexpr Vec3 points[]={{0,.135f,0},{0,.052f,0},{-.075f,.030f,0},{0,-.076f,0}};
        return doll(points[slot]);
    }
    Vec3 armourRightArmSpot() const {
        if(psx && psx->hasPaperDoll()){
            const auto& pd=psx->paperDoll();
            if(const auto tagPos=pd.tag("tag_slot_arms",0.f)){
                Vec3 local=*tagPos;
                local.x=std::max(0.075f,std::abs(local.x));
                return hands::apply(paperDollBasePose(),local*paperDollScale(pd));
            }
        }
        return doll({.075f,.030f,0});
    }
    int bookHand=-1;
    std::optional<Pose> folio;
    Pose folioGrip{};
    // The closed folio sits beneath the sack's bottom edge, centred on it;
    // its face has the same outward orientation as the sack's front.
    Pose bookRest()const{return {hands::apply(pack,{0,-.330f,.040f}),pack.q};}
    Pose bookPose()const{return folio.value_or(bookRest());}
    void dockBook(){bookHand=-1;folio.reset();spellbook.close();grimoireState.close();}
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
            out.push_back({{Place::Worn,static_cast<int>(BodyPart::Arms)},armourRightArmSpot(),.044f});
            for(int i=0;i<2;++i) out.push_back({{Place::Hip,i},rack(i),.043f});
        }
        for(int i=0;i<2;++i) out.push_back({{Place::Hip,i},hip(i),.105f});
        if (ground) for(const auto& [id,item]:inv.items())
            if(item.location.place==Place::Ground && (!dungeon || itemInCurrentDungeonRoom(id))) {
                const auto& def=inv.definition(item.key);
                const auto* replacement=def.kind==Kind::Armour?psxWearable(def.asset):relic(item.key);
                Vec3 contact{};
                if(replacement){
                    contact=replacement->closestOnGround(item.location.position,hand);
                }else if(def.kind==Kind::Item){
                    const auto* pickup=psxPickupForItem(item.key);
                    const auto b=pickup?psxPickupBounds(item.key,*pickup)
                                       :PsxAssets::pickupBoundsForKey(item.key).value_or(PsxAssets::PickupBounds{.14f,.14f,{0,.07f,0},{.06f,.07f,.06f}});
                    const Vec3 itemCenter=item.location.position+Vec3{0.f,b.half.y,0.f};
                    const Vec3 local=hand-itemCenter;
                    contact=itemCenter+Vec3{std::clamp(local.x,-b.half.x,b.half.x),
                                            std::clamp(local.y,-b.half.y,b.half.y),
                                            std::clamp(local.z,-b.half.z,b.half.z)};
                    if(length(itemCenter-hand)<length(contact-hand))contact=itemCenter;
                }else{
                    contact=art.closestOnGround(def.asset,item.location.position,def.kind!=Kind::Item,hand);
                }
                const bool floatingLoot=chestLootIds.contains(id) ||
                    (dungeon && dungeon->levitatingLoot.contains(id));
                const float grabRad=floatingLoot?.20f:(stationRestedItems.contains(id)?.18f:.16f);
                out.push_back({item.location,contact,grabRad,id});
            }
        return out;
    }
    std::optional<Target> nearest(Vec3 p,bool pickUp) const {
        std::optional<Target> best;
        float score=1;
        for (const auto& t:targets(pickUp,p)) {
            if (pickUp && t.location.place!=Place::Ground && !inv.at(t.location.place,t.location.slot)) continue;
            float d=length(t.p-p)/t.radius;
            // Prioritize open chest rewards and station-rested gear over waist hip holsters
            // when the hand reaches directly onto the reward or bench item.
            if(pickUp && t.groundId && (chestLootIds.contains(t.groundId) || stationRestedItems.contains(t.groundId)))
                d*=.72f;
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
            const auto other=armourRightArmSpot();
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
        g.ticket=0; g.bracing=0;g.lostBrace=0;g.braceGrace=0; g.cylinderTouch.reset();g.flick={};g.chamberFlickConsumed=false;g.pistolCock={};g.breechVisual=0;g.spinTime=0;g.indexAnimation=-1; g.disk.reset();g.previousDisk.reset();g.prevRiflePos.reset();g.prevButtBase.reset();g.prevButtEnd.reset();g.prevBladeTip.reset();g.prevBladeBase.reset();g.surgicalSlashSfxCooldown=0.f;g.whooshTravel=0.f;g.slotHitCooldown.fill(0.f);g.vistaHitCooldown=0.f;g.guardHeldTime=0.f;g.reload={}; g.cock={}; g.rifleLever={}; g.triggerBlockedUntilRelease=false; g.postPumpGuardTimer=0.f; g.leverLockedOpen=false; g.leverOpenProgress=0.f; g.leverReachedFullOpen=false; g.leverPumpConsumed=false; g.leverStartRel.reset(); g.leverFrame={}; g.spin={}; g.blade.reset(); g.cutting=false; g.release=-1; g.cooldown=0; g.clip.clear();g.clipTime=0;g.spring.reset(); g.bladeFlex.reset(); g.weapon=0;
    }
    void interrupt() {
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
        scoreAmbush=true;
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
        const auto& cell=run.layout.room();
        auto& mask=run.brokenGlass[cell.index];
        if(mask&(1u<<hit.pane))return;
        bool wakes=false;
        if(hit.pane==0 && !isSafeChamber(cell)){
            wakes=run.awakenMirror(0,motion.head,true);
            if(!wakes && run.art.mirror && !run.inhabited && isDoppelgangerRoom(cell,run.seed)){
                // Awaken doppelganger when shattering an eligible mirror even if falseGlassRoll didn't fire.
                const auto& m=*run.art.mirror;
                auto base=cell.closest(m.center+m.inward*.30f);
                run.awakenedMirrors.insert(cell.index);
                run.denizen=base;run.denizen.y=cell.height(base.x,base.z);
                run.enemyYaw=std::atan2(motion.head.p.x-base.x,motion.head.p.z-base.z);
                run.inhabited=true;run.awaitingSpawn=false;run.awaitingApproach=false;
                run.enemyHeight=1.68f;run.bodyClearance=.76f;run.clearance=1.8f;
                run.previousPlayer=motion.head.p;run.patrolEntry=motion.head.p;run.patrolPost=base;
                run.awareness.lastSeen=motion.head.p;run.awareness.remembered=LightBehaviour::Pursue;run.awareness.memory=3.f;
                run.attack.interrupt();run.attack.rest=1.1f;
                wakes=true;
            }
        }
        mask|=1u<<hit.pane;
        run.refreshArt();++meshSerial;
        flash(false,"intercept_spark",hit.point);
        if(wakes){
            emit(sfx::enemy("doppelganger_mirror_strike"),hit.point,.85f,SoundPriority::Normal);
            emergeDouble(witchlight);
        }else{
            // Inanimate glass break foley (never enemy audio for ordinary window panes).
            emit(sfx::environment("arch_03_orchard_glass"),hit.point,.82f,SoundPriority::Normal);
            emit(sfx::foley("item_glass_phial_drop"),hit.point,.85f,SoundPriority::Normal);
        }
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
    void castRuneSpell(const runes::Cast& cast){
        const auto [spell,power,hand,origin,ray,release,timedStrokes]=cast;
        (void)timedStrokes;
        const int index=static_cast<int>(spell);
        if(hand<0 || hand>1 || (!release && !hands[hand]) || index<0 || index>=8 ||
           !hands::usablePosition(origin) || !hands::usablePosition(ray) || length(ray)<.001f)return;
        if(!release){
            const auto result=player.champion.prepareRune(spell,power);
            if(result==CastResult::Cast){
                runeCaster.approve(cast);
                emit(sfx::combat("contact_cast_rune"),origin,.42f,SoundPriority::Normal);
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
            const float partnerH=partner?enemyHeightFor(dungeon->residentKey(true),0,1.80f):1.80f;
            const auto centre=partner?*dungeon->partner+Vec3{0,.56f*partnerH,0}:targetCenter();
            auto socket=weakpointCenter();
            if(partner){
                const auto& run=*dungeon;
                const int stage=injuryStage(foe.health(),foe.maximumHealth());
                if(const auto* model=psxEnemy(run.residentKey(true))){
                    const float frame=psxFrame(*model,stage,-1,foe.staggerSeconds(),false);
                    socket=hands::apply(psxPose(*run.partner,run.partnerYaw),
                        model->tag("tag_weakpoint",frame).value_or(Vec3{0,.8f,0})*psxScale(*model,partnerH));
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
        const auto end=origin+direction*range;
        const auto element=spell==RuneSpell::CinderLance?DamageType::Fire:
            spell==RuneSpell::VenomNeedle?DamageType::Poison:DamageType::Magic;
        runeTrail=RuneTrail{origin,end,element,0,std::clamp(range/15.f,.06f,.30f),
            {range/std::clamp(range/15.f,.06f,.30f),6.f+5.f*power,std::clamp(range/15.f,.06f,.30f)}};
        flash(true,spell==RuneSpell::ArcaneHammer?"player_blunt":"player_point",end,direction,runeTrail->dynamics);
        if(!found){if(pane)shatterGlass(*pane);return;}
        auto& foe=other?*partnerTarget:*target;
        const auto hit=foe.spellImpact(spell,power,weak);
        if(hit.healthLoss || hit.guardLoss)
            emit(sfx::combat(spell==RuneSpell::ArcaneHammer?"contact_blunt_stagger":"contact_point_weakpoint"),
                 end,.8f,SoundPriority::Normal);
        if(!other){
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
        if(bookHand==h){spellbook.turn(player.champion);grimoireState.turn(player.champion);return;}
        const auto held=inv.at(Place::Hand,h);
        if(!held){
            useWorkroom(h);
            return;
        }
        auto& g=grip[h];const auto p=hands[h]->p;
        if(dungeon && !open && dungeon->art.service && dungeon->art.service->kind!=dungeon::Service::Dining){
            const auto site=*dungeon->art.service;
            if(stationAcceptsItem(site.kind,held) && handInServiceWorkZone(site,h)){
                performStationCraft(site,held,site.work());
                workroomHoldTimer[h]=0.f;
                workroomCooldown[h]=1.0f;
                return;
            }
        }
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
            if(Inventory::leverRifle(inv.items().at(held).key)){
                // Post-pump accidental-discharge safeguard + locked-open lever guard:
                // never fire while lever is open/pumping or before trigger release + guard window!
                if(g.triggerBlockedUntilRelease || g.postPumpGuardTimer>0.f || g.leverLockedOpen ||
                   g.leverOpenProgress>.05f){
                    g.triggerArmed=false;
                    return;
                }
                if(!inv.items().at(held).chambered){
                    g.triggerArmed=false;foley("holster_draw",p,.23f);return;
                }
            }
            if(g.cylinderTouch || g.spinTime>0 || inv.items().at(held).breechOpen || (def.cylinder && std::abs(g.breechVisual-float(inv.items().at(held).breechOpen))>.01f) || (!inv.items().at(held).chambered && !target->charged(h))){
                foley("holster_draw",p,.23f);return;
            }
            if(!Inventory::leverRifle(inv.items().at(held).key) && !supportReady(h))return;
            const auto& actions=profile(h).at("actions");
            g.returning=target->charged(h);
            const auto& shot=actions.at(g.returning?"riposte":"fire");
            g.clip=g.returning?"riposte":"fire";g.clipTime=0;
            g.release=surgicalEnabled && dungeon?0.f:shot.at("releaseFrame").get<float>()/30;
            g.cooldown=profile(h).at("feed").at("spinCock").get<bool>()?.16f:shot.at("durationFrames").get<float>()/30;
        }
    }
    bool itemInCurrentDungeonRoom(uint64_t id)const{
        return dungeon && dungeon->groundRooms.contains(id) && dungeon->inRoom(id);
    }
    Vec3 clampLootToNavigablePlayspace(const dungeon::DungeonRoom& room,Vec3 p)const{
        auto inPit=[&](Vec3 q){
            return room.hazard && room.hazard->hasPit() && room.hazard->inside(q,.16f);
        };
        auto validSpot=[&](Vec3 q){
            return room.walkable(q) && room.inNavigablePlayspace(q,0.f) &&
                   (room.path.empty() || room.reachableFromRoute(q)) && !inPit(q);
        };
        auto nearestOnPoly=[&](const std::vector<Vec3>& poly,Vec3 target,Vec3& bestPt,float& bestDist2){
            if(poly.empty())return;
            auto consider=[&](Vec3 q){
                const float d2=(q.x-target.x)*(q.x-target.x)+(q.z-target.z)*(q.z-target.z);
                if(d2<bestDist2){bestDist2=d2;bestPt=q;}
            };
            consider(poly.front());
            for(size_t i=1;i<poly.size();++i){
                const Vec3 a=poly[i-1],b=poly[i];
                const Vec3 ab{b.x-a.x,0.f,b.z-a.z};
                const float len2=ab.x*ab.x+ab.z*ab.z;
                if(len2<1e-6f){consider(b);continue;}
                const float t=std::clamp(((target.x-a.x)*ab.x+(target.z-a.z)*ab.z)/len2,0.f,1.f);
                consider({a.x+ab.x*t,a.y+(b.y-a.y)*t,a.z+ab.z*t});
            }
        };
        Vec3 cand=room.closest(p);
        if(room.hasNavigableBounds){
            const auto& nb=room.navigableBounds;
            const float ix=std::min(.18f,std::max(0.f,(nb.maxX-nb.minX)*.25f));
            const float iz=std::min(.18f,std::max(0.f,(nb.maxZ-nb.minZ)*.25f));
            cand.x=std::clamp(cand.x,nb.minX+ix,nb.maxX-ix);
            cand.z=std::clamp(cand.z,nb.minZ+iz,nb.maxZ-iz);
        }
        // Pull drop within comfortable arm reach (<= 0.45 m) of the physical walkable route
        // so loot never spawns outside the VR guardian boundary or wedged under a far wall!
        Vec3 routePt=cand;
        float bestRouteD2=std::numeric_limits<float>::infinity();
        nearestOnPoly(room.path,cand,routePt,bestRouteD2);
        nearestOnPoly(room.branchPath,cand,routePt,bestRouteD2);
        nearestOnPoly(room.crossroadPath,cand,routePt,bestRouteD2);
        if(std::isfinite(bestRouteD2)){
            const Vec3 delta{cand.x-routePt.x,0.f,cand.z-routePt.z};
            const float d=std::hypot(delta.x,delta.z);
            if(d>.45f)cand={routePt.x+delta.x*(.45f/d),routePt.y,routePt.z+delta.z*(.45f/d)};
            if(room.walkable(routePt))cand=room.walk(routePt,cand);
            if(room.hasNavigableBounds){
                const auto& nb=room.navigableBounds;
                cand.x=std::clamp(cand.x,nb.minX,nb.maxX);
                cand.z=std::clamp(cand.z,nb.minZ,nb.maxZ);
            }
        }
        if(!validSpot(cand)){
            Vec3 fallback=routePt;
            float bestScore=std::numeric_limits<float>::infinity();
            const Vec3 viewFwd=iron::unit({rotate(motion.head.q,{0,0,-1}).x,0.f,rotate(motion.head.q,{0,0,-1}).z},{0,0,-1});
            auto scorePt=[&](Vec3 q){
                const float d2=(q.x-p.x)*(q.x-p.x)+(q.z-p.z)*(q.z-p.z);
                // Prefer spots in front of the player over spots behind the player's back.
                const float ahead=iron::dot(Vec3{q.x-motion.head.p.x,0.f,q.z-motion.head.p.z},viewFwd);
                return d2+(ahead<-.10f?4.0f:0.f);
            };
            auto scanRoute=[&](const std::vector<Vec3>& poly){
                for(size_t i=0;i<poly.size();++i){
                    const Vec3 a=poly[i];
                    if(validSpot(a)){
                        const float sc=scorePt(a);
                        if(sc<bestScore){bestScore=sc;fallback=a;}
                    }
                    if(i+1<poly.size()){
                        for(float t:{.25f,.5f,.75f}){
                            const Vec3 m=a+(poly[i+1]-a)*t;
                            if(validSpot(m)){
                                const float sc=scorePt(m);
                                if(sc<bestScore){bestScore=sc;fallback=m;}
                            }
                        }
                    }
                }
            };
            scanRoute(room.path);
            scanRoute(room.branchPath);
            scanRoute(room.crossroadPath);
            if(std::isfinite(bestScore))cand=fallback;
            else{
                cand=room.closest(motion.head.p+viewFwd*.55f);
                if(!room.walkable(cand))cand=room.closest(motion.head.p);
                if(room.hasNavigableBounds){
                    cand.x=std::clamp(cand.x,room.navigableBounds.minX,room.navigableBounds.maxX);
                    cand.z=std::clamp(cand.z,room.navigableBounds.minZ,room.navigableBounds.maxZ);
                }
            }
        }
        // Final anti-behind-player safeguard for enemy drops: if clamping pulled an
        // in-front corpse drop behind the player's back, step forward onto a valid
        // navigable point in front of the player between head and corpse.
        const Vec3 viewFwd=iron::unit({rotate(motion.head.q,{0,0,-1}).x,0.f,rotate(motion.head.q,{0,0,-1}).z},{0,0,-1});
        const float origAhead=iron::dot(Vec3{p.x-motion.head.p.x,0.f,p.z-motion.head.p.z},viewFwd);
        const float candAhead=iron::dot(Vec3{cand.x-motion.head.p.x,0.f,cand.z-motion.head.p.z},viewFwd);
        if(origAhead>-.05f && candAhead<-.12f){
            for(float dist:{.55f,.75f,.35f,.95f}){
                Vec3 probe=motion.head.p+viewFwd*dist;
                if(room.hasNavigableBounds){
                    probe.x=std::clamp(probe.x,room.navigableBounds.minX,room.navigableBounds.maxX);
                    probe.z=std::clamp(probe.z,room.navigableBounds.minZ,room.navigableBounds.maxZ);
                }
                probe.y=room.height(probe.x,probe.z);
                if(validSpot(probe) && iron::dot(Vec3{probe.x-motion.head.p.x,0.f,probe.z-motion.head.p.z},viewFwd)>-.05f){
                    cand=probe;
                    break;
                }
            }
        }
        cand.y=room.height(cand.x,cand.z);
        return cand;
    }
    // Enemy death drop: strictly clamped inside navigableBounds near the corpse / in front of player.
    void loot(const std::string& key,Vec3 p){
        auto& run=*dungeon;
        const auto& chamber=run.layout.room();
        auto floor=clampLootToNavigablePlayspace(chamber,p);
        floor.y=chamber.height(floor.x,floor.z)+std::max(.96f,.66f*motion.standingEyeHeight);
        const auto id=inv.spawn(key,floor);
        run.groundDrop(id,floor);
        run.deckCargo.erase(id);run.levitatingLoot.insert(id);
        inv.move(id,{Place::Ground,0,floor});
    }
    // Chest reward drop: spawns openly reachable RIGHT in front of the open chest
    // interior, clear of chest lid, wall recess, and service stations, NEVER pulled
    // behind the player by clampLootToNavigablePlayspace().
    void chestLoot(const std::string& key,Vec3 chestSpot,const ChestMount* mount=nullptr){
        auto& run=*dungeon;
        const auto& chamber=run.layout.room();
        Vec3 spot=chestSpot;
        if(mount){
            // Guarantee horizontal clearance inside walkable room space in front of the chest.
            for(int step=0;step<4 && (!chamber.walkable(spot) || !chamber.inNavigablePlayspace(spot,0.f));++step)
                spot=spot+mount->inward*.05f;
            if(!chamber.walkable(spot)){
                const Vec3 nearWalk=chamber.closest(spot);
                if(std::hypot(nearWalk.x-chestSpot.x,nearWalk.z-chestSpot.z)<=.32f){
                    spot.x=nearWalk.x;spot.z=nearWalk.z;
                }
            }
            if(run.art.service){
                const Vec3 sf=run.art.service->foot;
                const float dx=spot.x-sf.x,dz=spot.z-sf.z,dist=std::hypot(dx,dz);
                if(dist<.55f && dist>1e-4f){
                    const float push=.55f-dist;
                    Vec3 nudged{spot.x+(dx/dist)*push,spot.y,spot.z+(dz/dist)*push};
                    if(chamber.walkable(nudged))spot=nudged;
                }
            }
        }
        const float floorY=chamber.height(spot.x,spot.z);
        spot.y=std::max(chestSpot.y,floorY+.90f);
        const auto id=inv.spawn(key,spot);
        run.groundDrop(id,spot);
        run.deckCargo.erase(id);run.levitatingLoot.insert(id);
        chestLootIds.insert(id);
        inv.move(id,{Place::Ground,0,spot});
    }
    uint32_t lootRoll()const{
        uint32_t roll=dungeon->seed ^ (uint32_t(dungeon->layout.index()+1)*0x9e3779b9u);
        roll^=roll>>16;roll*=0x7feb352du;return roll^(roll>>15);
    }
    const char* supplyDrop(uint32_t roll,const char* ordinary)const{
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
        const Vec3 grab=chestGrabPoint(mount);
        // Spawn openly above and cleanly forward of the open chest interior so
        // the chest lid, recess jamb, and nearby bench never obstruct pickup.
        const float grabInward=iron::dot(grab-mount.latch,mount.inward);
        const float pushInward=std::clamp(std::max(.14f,.22f-grabInward),.12f,.24f);
        const Vec3 p=grab+mount.inward*pushInward+Vec3{0.f,.15f,0.f};
        constexpr std::array supplies{"mercy_phial","salt_purse","suture_spool","incense_cone","armour_patchwork","sharpening_stone"};
        auto pickCollectibleSupply=[&](uint32_t r)->const char*{
            const char* primary=supplyDrop(r,supplies[r%supplies.size()]);
            if(!inv.provisionFull(primary))return primary;
            // Never dispense an un-grabbable capped provision from a chest.
            if(run.art.service){
                if(run.art.service->kind==dungeon::Service::Sewing)return "armour_patchwork";
                if(run.art.service->kind==dungeon::Service::Smithy)return "sharpening_stone";
            }
            for(size_t i=0;i<supplies.size();++i){
                const char* alt=supplies[(r+1+i)%supplies.size()];
                if(!inv.provisionFull(alt))return alt;
            }
            return loads[(r>>12)%loads.size()].casket;
        };
        const bool armour=bool(lootRoll()&1u)!=second;
        const bool hasEquip=(((roll>>5)&3u)==0);
        if(hasEquip){
            chestLoot(pickCollectibleSupply(roll),p-mount.along*.14f,&mount);
            chestLoot(inv.chestEquipment(roll>>1,armour),p+mount.along*.14f,&mount);
        }else{
            chestLoot(pickCollectibleSupply(roll),p,&mount);
        }
        opened.insert(run.layout.index());
        if(psxAssetsEnabled())psxChestStart[MimicState::key(run.layout.index(),second)]=run.time;
        run.refreshArt();++meshSerial;
        districtBurst(mount.latch);
        foley("pack_open",mount.latch);hint("CHEST OPEN");
    }
    // Spawn a live animated PSX mimic immediately out of a chest even when the
    // room's primary lead resident is still alive!
    bool spawnMimicExtra(int key,bool second,const ChestMount& mount){
        if(!dungeon)return false;
        auto& run=*dungeon;
        const auto& room=run.layout.room();
        if(isSafeChamber(room) || isMimicSpawned(key))return false;
        // Reclaim any evaporated dead extraEnemies so the mimic always has a slot.
        reclaimEvaporatedExtraEnemies();
        if(extraEnemies.size()>=surgical::SurgicalEncounter::kMaxSlots-2)return false;
        ExtraEnemy e{};
        e.roomIndex=room.index;
        e.originKey=-10000-key;
        e.groupKey=-10000-key;
        e.id=psxFloorProp("mimic",std::clamp(room.level,0,7));
        e.asset="assets/enemies/reliquary_snail.glb";
        e.foe=std::make_unique<Encounter>(player,"reliquary_snail");
        if(auto it=run.mimic.health.find(key);it!=run.mimic.health.end()){
            const int hp=it->second<0?std::max(1,e.foe->maximumHealth()/3):it->second;
            e.foe->restoreHealth(std::clamp(hp,1,e.foe->maximumHealth()));
        }
        const surgical::ArchetypeStats arch{surgical::EnemyArchetype::Brute,1.15f,1.0f,1.45f,1.25f,2.05f,false,1.25f};
        e.height=1.25f;
        e.radius=.42f;
        e.foot=clampEnemyToRoom(room,room.closest(mount.latch+mount.inward*.48f),mount.latch+mount.inward*.52f,e.radius);
        e.foot.y=room.height(e.foot.x,e.foot.z);
        e.yaw=std::atan2(motion.head.p.x-e.foot.x,motion.head.p.z-e.foot.z);
        e.orbitSign=(extraEnemies.size()%2==0)?1.f:-1.f;
        e.isMimic=true;
        e.mimicKey=key;
        e.mimicSecond=second;
        e.awakenAge=0.f;
        e.attackCooldown=.70f;
        e.windupTimer=-1.f;
        e.windupDuration=.58f;
        e.anatomy.reset(e.foot,e.yaw,float(e.foe->maximumHealth()),e.height,arch);
        if(e.foe->health()<e.foe->maximumHealth())e.anatomy.hp=float(e.foe->health());
        extraEnemies.push_back(std::move(e));
        roomEffect("fx_mimic_snap",mount.latch,mount.inward,.55f,.48f);
        emit(sfx::enemy("mimic_jaw_snap"),mount.latch,.90f,SoundPriority::Foreground);
        scoreAmbush=true;
        hint("THE CHEST HAS TEETH");
        return true;
    }
    // Returns true for a mimic chest and immediately bursts/spawns the live mimic out of it!
    bool wakeMimic(bool second,bool witchlight){
        if(!dungeon)return false;
        auto& run=*dungeon;const int room=run.layout.index();
        if(isSafeChamber(run.layout.room()))return false;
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
        const auto mount=second?run.art.secondChest:run.art.chest;
        if(first){
            if(mount)emit(sfx::enemy("mimic_creak_lure"),mount->latch,.85f,SoundPriority::Foreground);
            hint(witchlight?"THE CHEST BURNS":"THE CHEST STIRS");
        }
        // Immediately spawn the live animated mimic out of the chest (never leave audio-only!):
        // try primary slot 0 first when free; otherwise spawn as an immediate live ExtraEnemy mimic!
        if(!isMimicSpawned(key)){
            beginQueuedMimic();
            if(!isMimicSpawned(key) && mount){
                spawnMimicExtra(key,second,*mount);
            }
        }
        return true;
    }
    void beginQueuedMimic(){
        if(!dungeon || dungeon->mimic.active>=0)return;
        auto& run=*dungeon;const int room=run.layout.index();
        if(isSafeChamber(run.layout.room()))return;
        if(run.inhabited && target && (target->health()>0 || (partnerTarget && partnerTarget->health()>0)))return;
        for(bool second:{false,true}){
            const int key=MimicState::key(room,second);
            if(!run.mimic.awakened.contains(key) || run.mimic.defeated.contains(key) || isMimicSpawned(key))continue;
            const auto mount=second?run.art.secondChest:run.art.chest;
            if(!mount)continue;
            roomEffect("fx_mimic_snap",mount->latch,mount->inward,.55f,.48f);
            run.mimic.active=key;run.inhabited=true;run.awaitingSpawn=false;run.awaitingApproach=false;
            leadDeathTime=0.f;leadEvaporating=false;leadEvapTime=0.f;leadEvaporated=false;
            leadMimicAwakenAge=0.f;
            run.refreshArt();++meshSerial;
            run.partner.reset();partnerTarget.reset();
            run.denizen=clampEnemyToRoom(run.layout.room(),
                run.layout.room().closest(mount->latch+mount->inward*.48f),
                mount->latch+mount->inward*.52f,.42f);
            run.denizen.y=run.layout.room().height(run.denizen.x,run.denizen.z);
            run.enemyYaw=std::atan2(motion.head.p.x-run.denizen.x,motion.head.p.z-run.denizen.z);
            run.enemyHeight=1.25f;run.bodyClearance=.60f;run.clearance=1.5f;
            run.previousPlayer=motion.head.p;run.patrolEntry=motion.head.p;run.patrolPost=run.denizen;
            run.awareness.lastSeen=motion.head.p;run.awareness.remembered=LightBehaviour::Pursue;run.awareness.memory=3.f;
            run.attack.interrupt();run.attack.rest=.72f;
            for(int h=0;h<2;++h)resetWeapon(h);
            target=std::make_unique<Encounter>(player,run.actorId());
            if(auto it=run.mimic.health.find(key);it!=run.mimic.health.end()){
                const int hp=it->second<0?std::max(1,target->maximumHealth()/3):it->second;
                target->restoreHealth(std::clamp(hp,1,target->maximumHealth()));
            }
            if(surgicalEnabled){
                const surgical::ArchetypeStats mimicArch{surgical::EnemyArchetype::Brute,1.15f,1.0f,1.45f,1.25f,2.05f,false,1.25f};
                surgicalEncounter.resetSlot(0,run.denizen,run.enemyYaw,float(target->maximumHealth()),1.25f,mimicArch);
                if(auto* s0=surgicalEncounter.slotStateMut(0); s0 && target->health()<target->maximumHealth())
                    s0->hp=float(target->health());
            }
            rememberWound();
            emit(sfx::enemy("mimic_jaw_snap"),mount->latch,.90f,SoundPriority::Foreground);
            scoreAmbush=true;
            hint("THE CHEST HAS TEETH");return;
        }
    }
    bool openChest(Vec3 hand){
        if(!dungeon || !dungeon->art.chest)return false;
        auto& run=*dungeon;
        const Vec3 firstGrab=chestGrabPoint(*run.art.chest);
        const bool second=run.art.secondChest &&
            length(hand-chestGrabPoint(*run.art.secondChest))<length(hand-firstGrab);
        const auto mount=second?*run.art.secondChest:*run.art.chest;
        const Vec3 grab=second?chestGrabPoint(mount):firstGrab;
        const auto& opened=second?run.openedSecondChests:run.openedChests;
        if(length(hand-grab)>.18f || iron::dot(hand-grab,mount.inward)<-.12f ||
           opened.contains(run.layout.index()))return false;
        if(wakeMimic(second,false))return true;
        resolveChest(second);
        return true;
    }
    bool stationAcceptsItem(dungeon::Service kind,uint64_t id)const{
        const auto it=inv.items().find(id);
        if(it==inv.items().end())return false;
        const auto& def=inv.definition(it->second.key);
        if(kind==dungeon::Service::Sewing)
            return def.kind==Kind::Armour || it->second.key=="armour_patchwork" || it->second.key=="suture_spool";
        if(kind==dungeon::Service::Smithy)
            return def.kind==Kind::Weapon || def.kind==Kind::Armour || it->second.key=="sharpening_stone";
        return false;
    }
    bool inServiceWorkZone(const ServiceMount& site,Vec3 pos)const{
        if(site.kind==dungeon::Service::Dining)return false;
        const Vec3 d=pos-site.foot;
        const Vec3 right{-site.inward.z,0.f,site.inward.x};
        const float rx=iron::dot(d,right),ry=d.y,rz=iron::dot(d,site.inward);
        if(site.kind==dungeon::Service::Smithy){
            return length(pos-site.work())<=.42f ||
                (rx>=-.26f && rx<=.58f && ry>=.64f && ry<=1.34f && rz>=-.42f && rz<=.50f);
        }
        // Generous front-lip (+inward) reach over the sewing needle bed so VR hands
        // standing comfortably clear of the wall/Guardian boundary always register!
        return length(pos-site.work())<=.44f ||
            (rx>=-.26f && rx<=.52f && ry>=.62f && ry<=1.34f && rz>=-.44f && rz<=.54f);
    }
    bool handInServiceWorkZone(const ServiceMount& site,int h)const{
        if(!hands[h])return false;
        if(inServiceWorkZone(site,hands[h]->p))return true;
        if(grip[h].blade){
            const Vec3 mid=(grip[h].blade->left+grip[h].blade->right+grip[h].blade->tip)*(1.f/3.f);
            if(inServiceWorkZone(site,grip[h].blade->tip) || inServiceWorkZone(site,mid))return true;
        }
        if(grip[h].spring.initialized()){
            if(inServiceWorkZone(site,grip[h].spring.point({0.f,0.f,-.22f})))return true;
        }
        return false;
    }
    bool inServiceToolZone(const ServiceMount& site,Vec3 pos)const{
        if(length(pos-site.tool())<=.38f)return true;
        // Also cover the forward reach zone in front of the brass handwheel / hammer rest (+inward).
        const Vec3 d=pos-site.foot;
        const Vec3 right{-site.inward.z,0.f,site.inward.x};
        const float rx=iron::dot(d,right),ry=d.y,rz=iron::dot(d,site.inward);
        if(site.kind==dungeon::Service::Sewing){
            return rx>=-.62f && rx<=.06f && ry>=.68f && ry<=1.38f && rz>=-.40f && rz<=.50f;
        }
        if(site.kind==dungeon::Service::Smithy){
            return rx>=-.58f && rx<=.02f && ry>=.64f && ry<=1.32f && rz>=-.38f && rz<=.44f;
        }
        return false;
    }
    bool hasAnyOpenBodyWound()const{
        for(BodyPart part:{BodyPart::Head,BodyPart::Body,BodyPart::Arms,BodyPart::Legs}){
            if(player.champion.wounded(part))return true;
        }
        return false;
    }
    bool sutureAllBodyWoundsAtSewing(const ServiceMount& site,Vec3 fxPos){
        bool sutured=false;
        for(BodyPart part:{BodyPart::Head,BodyPart::Body,BodyPart::Arms,BodyPart::Legs}){
            if(player.champion.wounded(part)){
                player.champion.heal(part,10);
                sutured=true;
            }
        }
        if(!sutured)return false;
        ++workroomCrafts;
        foley("armour_equip",fxPos,.92f,SoundPriority::Foreground);
        foley("lift_start",site.tool(),.42f,SoundPriority::Normal);
        flash(false,"stagger_break",fxPos,{0.f,1.f,0.f});
        flash(false,"intercept_spark",fxPos+Vec3{0.f,.06f,0.f},site.inward);
        hint("WOUNDS SUTURED");
        return true;
    }
    bool performStationCraft(const ServiceMount& site,uint64_t id,Vec3 fxPos){
        const auto it=inv.items().find(id);
        if(it==inv.items().end() || !stationAcceptsItem(site.kind,id))return false;
        const auto& def=inv.definition(it->second.key);
        const bool smith=site.kind==dungeon::Service::Smithy;
        bool mended=false;
        bool suturedWounds=false;
        if(!smith){
            // Sewing Room ALWAYS sutures open player body wounds as well as mending/reinforcing armour!
            for(BodyPart part:{BodyPart::Head,BodyPart::Body,BodyPart::Arms,BodyPart::Legs}){
                if(player.champion.wounded(part)){
                    player.champion.heal(part,10);
                    suturedWounds=true;
                }
            }
        }
        if(def.kind==Kind::Armour){
            mended=inv.repair(id,Kind::Armour);
            reinforcedItems.insert(id);
        }else if(def.kind==Kind::Weapon){
            if(def.magazineCapacity==0)mended=inv.repair(id,Kind::Weapon);
            else if(!it->second.magazine.empty() && !it->second.breechOpen && !it->second.chambered)inv.cock(id);
            reinforcedItems.insert(id);
        }else if(it->second.key=="armour_patchwork" || it->second.key=="suture_spool"){
            // Bringing patchwork or suture spool to the Sewing Machine repairs & reinforces ALL worn armour!
            for(BodyPart part:{BodyPart::Arms,BodyPart::Body,BodyPart::Head,BodyPart::Legs}){
                if(const uint64_t wid=inv.at(Place::Worn,int(part))){
                    mended|=inv.repair(wid,Kind::Armour);
                    reinforcedItems.insert(wid);
                }
            }
        }else if(it->second.key=="sharpening_stone" && smith){
            for(int hh=0;hh<2;++hh){
                if(const uint64_t wid=inv.at(Place::Hand,hh); wid && inv.definition(inv.items().at(wid).key).kind==Kind::Weapon){
                    mended|=inv.repair(wid,Kind::Weapon);
                    reinforcedItems.insert(wid);
                }
            }
        }
        ++workroomCrafts;
        if(smith){
            emit(sfx::combat("contact_parry_steel"),fxPos,.92f,SoundPriority::Foreground);
            foley("holster_seat",fxPos,.65f,SoundPriority::Normal);
            flash(false,"intercept_spark",fxPos,{0.f,1.f,0.f});
            flash(false,"intercept_spark",fxPos+Vec3{0.f,.05f,0.f},site.inward);
            hint(mended?"EDGE RESTORED":"WEAPON TEMPERED");
        }else{
            foley("armour_equip",fxPos,.92f,SoundPriority::Foreground);
            foley("lift_start",site.tool(),.42f,SoundPriority::Normal);
            flash(false,"stagger_break",fxPos,{0.f,1.f,0.f});
            flash(false,"intercept_spark",fxPos+Vec3{0.f,.05f,0.f},site.inward);
            hint(suturedWounds?(mended?"WOUNDS AND SEAMS MENDED":"WOUNDS SUTURED  SEAMS REINFORCED"):
                 (mended?"SEAMS RESTORED":"SEAMS REINFORCED"));
        }
        return true;
    }
    bool consumeOverflowGroundProvision(int h,uint64_t groundId,Vec3 p){
        const auto it=inv.items().find(groundId);
        if(it==inv.items().end() || it->second.location.place!=Place::Ground)return false;
        const std::string key=it->second.key;
        if(key!="mercy_phial" && key!="salt_purse")return false;
        auto& c=player.champion;
        const bool useful=key=="mercy_phial"
            ?(c.health.current<c.health.maximum || c.burning() || c.water<950)
            :(c.poisoned() || c.food<950);
        if(!useful)return false;
        uint64_t packDonor=0;
        int packSlot=-1;
        for(const auto& [oid,oitem]:inv.items()){
            if(oitem.key==key && oitem.location.place==Place::Pack){
                packDonor=oid;packSlot=oitem.location.slot;break;
            }
        }
        if(!packDonor)return false;
        if(!inv.move(packDonor,{Place::Hand,h}))return false;
        if(!inv.consumeHeld(h,packDonor))return false;
        if(key=="mercy_phial"){
            if(c.burning())c.extinguish();
            c.heal(BodyPart::Body,18);c.nourish(0,160);
        }else{
            c.purgeVenom();c.nourish(150,0);
        }
        inv.move(groundId,{Place::Pack,packSlot});
        falling.erase(groundId);
        stationRestedItems.erase(groundId);
        chestLootIds.erase(groundId);
        if(dungeon){
            dungeon->groundRooms.erase(groundId);
            dungeon->deckCargo.erase(groundId);
            dungeon->levitatingLoot.erase(groundId);
        }
        foley("stash",p,.65f,SoundPriority::Foreground);
        flash(false,"stagger_break",p,{0.f,1.f,0.f});
        hint(key=="mercy_phial"?"DOSE TAKEN":"SALT TAKEN");
        return true;
    }
    bool useWorkroom(int h){
        if(!dungeon || open || !dungeon->art.service || inv.at(Place::Hand,h))return false;
        const auto site=*dungeon->art.service;
        const auto pos=hands[h]->p;
        if(site.kind==dungeon::Service::Dining){
            for(int serving=0;serving<2;++serving){
                if(length(pos-site.serving(serving==1))>.18f)continue;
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
        const bool inTool=inServiceToolZone(site,pos);
        const bool inSewingWork=(site.kind==dungeon::Service::Sewing && inServiceWorkZone(site,pos));
        if(!inTool && !inSewingWork)return false;
        // When squeezing grip directly over a rested item on the sewing bed or smithy anvil
        // (closer to the item than to the handwheel/hammer), let normal ground-pickup grab it!
        const float dTool=length(site.tool()-pos);
        for(const auto& [id,item]:inv.items()){
            if(item.location.place!=Place::Ground || !itemInCurrentDungeonRoom(id))continue;
            const float dItem=length(item.location.position-pos);
            if(dItem<=.22f && (!inTool || dItem<dTool))return false;
        }
        const bool smith=site.kind==dungeon::Service::Smithy;
        // 1. Accepted gear held in the opposite hand near the needle/anvil.
        if(auto item=inv.at(Place::Hand,1-h); item && hands[1-h] && stationAcceptsItem(site.kind,item) &&
           (handInServiceWorkZone(site,1-h) || length(hands[1-h]->p-site.work())<=.58f)){
            return performStationCraft(site,item,site.work());
        }
        // 2. Accepted gear rested directly on the sewing bed / smithy anvil.
        uint64_t rested=0;
        float bestDist=1e9f;
        for(const auto& [id,item]:inv.items()){
            if(item.location.place!=Place::Ground || !itemInCurrentDungeonRoom(id))continue;
            if(!stationAcceptsItem(site.kind,id))continue;
            if(!stationRestedItems.contains(id) && !inServiceWorkZone(site,item.location.position))continue;
            const float d=length(item.location.position-site.work());
            if(d<bestDist){bestDist=d;rested=id;}
        }
        if(rested)return performStationCraft(site,rested,site.work());
        // 3. Worn armour at the Sewing Machine (or Smithy) when no separate piece is held/rested.
        std::vector<uint64_t> wornDamaged;
        uint64_t primaryWorn=0;
        for(BodyPart part:{BodyPart::Arms,BodyPart::Body,BodyPart::Head,BodyPart::Legs}){
            const uint64_t wid=inv.at(Place::Worn,int(part));
            if(!wid || !stationAcceptsItem(site.kind,wid))continue;
            if(!primaryWorn)primaryWorn=wid;
            if(inv.items().at(wid).durability<100)wornDamaged.push_back(wid);
        }
        if(!wornDamaged.empty()){
            for(size_t i=1;i<wornDamaged.size();++i){
                inv.repair(wornDamaged[i],Kind::Armour);
                reinforcedItems.insert(wornDamaged[i]);
            }
            return performStationCraft(site,wornDamaged.front(),site.work());
        }
        if(!smith && hasAnyOpenBodyWound()){
            if(primaryWorn)return performStationCraft(site,primaryWorn,site.work());
            return sutureAllBodyWoundsAtSewing(site,site.work());
        }
        if(primaryWorn && !smith)return performStationCraft(site,primaryWorn,site.work());
        foley("holster_draw",site.tool(),.30f);
        hint(smith?"REST BLADE ON ANVIL":"REST ARMOUR UNDER NEEDLE");
        return true;
    }
    void press(int h) {
        auto& g=grip[h]; auto p=hands[h]->p;
        if(g.thrown)return;
        auto held=inv.at(Place::Hand,h);
        if((open || folio) && !held && h!=packHand){
            const auto cover=bookPose();
            const Vec3 bookLocal=rotate(hands::inverse(cover.q),p-cover.p);
            if(grimoireState.grip(bookLocal,player.champion,bookHand<0)){
                spellbook.grip(bookLocal,player.champion,bookHand<0);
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
            if(!open && dungeon && dungeon->art.service && dungeon->art.service->kind!=dungeon::Service::Dining){
                const auto site=*dungeon->art.service;
                if(stationAcceptsItem(site.kind,held) && handInServiceWorkZone(site,h)){
                    performStationCraft(site,held,site.work());
                    workroomHoldTimer[h]=0.f;
                    workroomCooldown[h]=1.0f;
                    g.drag=(inv.definition(inv.items().at(held).key).kind!=Kind::Weapon || inv.items().at(held).carriedOnly);
                    return;
                }
            }
            const auto& def=inv.definition(inv.items().at(held).key);
            if (open || def.kind!=Kind::Weapon || inv.items().at(held).carriedOnly) g.drag=true;
            else if(!def.twoHanded && !def.magazineCapacity)g.throwArmed=true;
            return;
        }
        if(useWorkroom(h) || (!open && openChest(p)))return;
        if(!open && inv.at(Place::Hand,1-h) && !player.weapon(1-h).empty() && !grip[1-h].drag){
            const auto& forwardGrip=profile(1-h).at("contacts").at("supportGrip");
            if(!forwardGrip.is_null() && (grip[1-h].bladeFlex.ready || grip[1-h].spring.initialized())){
                auto toWorld=[&](Vec3 local){
                    return grip[1-h].bladeFlex.ready?grip[1-h].bladeFlex.point(local):grip[1-h].spring.point(local);
                };
                const Vec3 supWorld=toWorld(vec(forwardGrip));
                const Vec3 breechWorld=toWorld(Vec3{0.f,vec(forwardGrip).y,vec(forwardGrip).z*.35f});
                const Vec3 foreTipWorld=toWorld(vec(forwardGrip)+Vec3{0.f,0.f,-.10f});
                if(length(supWorld-p)<.22f || touches(p,breechWorld,foreTipWorld,.15f)){
                    g.bracing=inv.at(Place::Hand,1-h);return;
                }
            }
        }
        if(open && packHand<0 && overShoulder(p)){
            open=false;obscuredPackHand=-1;foley("pack_close",p);return;
        }
        // When the opposite hand holds an open, loadable ranged weapon and this free hand
        // reaches into the waist pouch belt zone, let cartridge grab win cleanly over hip/floor!
        if(!open){
            const auto otherId=inv.at(Place::Hand,1-h);
            if(otherId && !player.weapon(1-h).empty() && profile(1-h).at("role")=="ranged"){
                const auto& otherItem=inv.items().at(otherId);
                const auto& otherDef=inv.definition(otherItem.key);
                if(inv.loadAccessible(otherId,otherDef.cylinder) &&
                   int(otherItem.magazine.size())<otherDef.magazineCapacity){
                    float pouchDist=1e9f;
                    if(const auto slot=pouchSlot(p,true,&pouchDist); slot && inv.stock(*slot)){
                        float nearestHip=1e9f;
                        for(int hi=0;hi<2;++hi)
                            if(inv.at(Place::Hip,hi))nearestHip=std::min(nearestHip,length(p-hip(hi)));
                        if(pouchDist<=nearestHip+.045f)return;
                    }
                }
            }
        }
        if ((!open && overShoulder(p)) || (open && packHand<0 && length(p-handle())<.068f)) {
            if (!open) {if(!folio){spellbook.close();grimoireState.close();}foley("pack_open",p);open=true;pack.q=bodyRotation();}

            packHand=h;return;
        }
        // Ghost Tombstone grab recovery in dungeon
        if(ghostTombstoneVisibleInCurrentRoom() &&
           length(p-(hubLoop.tombstone.position+Vec3{0.f,.55f,0.f}))<.52f){
            if(recoverGhostTombstone())return;
        }
        // 20-Slot City Storage Chest grab-to-withdraw in City Hub
        if(city && !open && cityChestOpen>0.15f && !inv.at(Place::Hand,h) &&
           city->layout().currentIndex()==city::CityRun::storageChestDistrict()){
            int bestSlot=-1;
            float bestDist=.115f;
            for(size_t s=0;s<ControlsScene::kCityStorageSlots;++s){
                if(!hubLoop.cityStorage[s].occupied)continue;
                if(const auto sp=cityStorageSlotPos(s)){
                    const float d=length(p-*sp);
                    if(d<bestDist){bestDist=d;bestSlot=int(s);}
                }
            }
            if(bestSlot>=0 && cityStorageWithdraw(h,bestSlot))return;
        }
        auto t=nearest(p,true);
        if(t && t->groundId && inv.provisionFull(inv.items().at(t->groundId).key)){
            // A ration at the carry limit must not conceal another pickup.
            float best=.20f;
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
                stationRestedItems.erase(id);
                chestLootIds.erase(id);
                if(dungeon){dungeon->groundRooms.erase(id);dungeon->deckCargo.erase(id);dungeon->levitatingLoot.erase(id);}
                switches()[h]=true;
                // Hip draws latch the weapon. All inventory picks are held for drag and drop.
                g.drag=!(loc.place==Place::Hip && length(p-hip(loc.slot))<.105f);
            } else if(id && loc.place==Place::Ground && inv.provisionFull(inv.items().at(id).key) &&
                      consumeOverflowGroundProvision(h,id,p)) {
                return;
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
        g.chamberFlickConsumed=false;g.flick.releaseGrip();
        if(g.thrown)return;
        Vec3 p=hands[h]->p;
        if(bookHand==h){
            if(open && folio && length(folio->p-bookRest().p)<.10f){folio.reset();spellbook.close();grimoireState.close();foley("stash",p,.35f);}
            bookHand=-1;return;
        }
        if(packHand==h){if(overShoulder(p)){open=false;foley("pack_close",p);}packHand=-1;return;}
        bool dragged=g.drag;g.drag=false;
        if(offerIncense(h))return;
        if(dragged && (pourCasket(h) || useLanternHook(h,p,false)))return;
        auto id=inv.at(Place::Hand,h);
        if(!id) return;
        // 20-Slot City Storage Chest release-to-deposit (works for any held weapon, armour, relic, or supply!)
        if(city && !open && cityChestOpen>0.15f &&
           city->layout().currentIndex()==city::CityRun::storageChestDistrict()){
            int bestSlot=-1;
            float bestDist=.125f;
            for(size_t s=0;s<ControlsScene::kCityStorageSlots;++s){
                if(hubLoop.cityStorage[s].occupied)continue;
                if(const auto sp=cityStorageSlotPos(s)){
                    const float d=length(p-*sp);
                    if(d<bestDist){bestDist=d;bestSlot=int(s);}
                }
            }
            if(bestSlot>=0 && cityStorageDeposit(h,bestSlot))return;
        }
        if(!dragged)return;
        if(overShoulder(p)){inventoryFeedback(inv.stash(id),Place::Pack,p);return;}
        if(auto to=placement(p,id)) {inventoryFeedback(inv.move(id,to->location),to->location.place,p);return;}
        if(dungeon && !open && dungeon->art.service && dungeon->art.service->kind!=dungeon::Service::Dining){
            const auto site=*dungeon->art.service;
            if(stationAcceptsItem(site.kind,id) && inServiceWorkZone(site,p)){
                Vec3 seat=site.work()+Vec3{0.f,.005f,0.f};
                dungeon->groundDrop(id,seat);
                dungeon->deckCargo.erase(id);
                inv.move(id,{Place::Ground,0,seat});
                falling.erase(id);
                stationRestedItems.insert(id);
                foley("stash",seat,.45f);
                performStationCraft(site,id,seat);
                return;
            }
        }
        if(length(p-body({0,-.26f,-.18f}))<.17f)return;
        if(dungeon){
            auto walk=dungeon->layout.room().closest(p);
            p.x=walk.x;p.z=walk.z;p.y=std::max(p.y,dungeon->layout.room().height(p.x,p.z));
            dungeon->groundDrop(id,p);
        }else if(city){
            const auto& cr=city->layout().current().room;
            auto walk=cr.closest(p);
            p.x=walk.x;p.z=walk.z;p.y=std::max(p.y,cr.height(p.x,p.z));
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
            const bool hasRevolvingCylinder=adapted.at("family")=="pistol" || model->hasTag("tag_cylinder");
            if(hasRevolvingCylinder){
                auto cylinder=model->tag("tag_cylinder").value_or(model->centre);
                auto opened=model->tag("tag_cylinder",model->clipFrame("breech_open",1)).value_or(cylinder);
                const auto& mechanism=model->entry.at("mechanism");
                const float drumRadius=mechanism.value("drum_radius_m",0.040f);
                const float defaultRear=mechanism.contains("drum_length_m")
                    ?(mechanism.at("drum_length_m").get<float>()*.5f+.0034f)
                    :((.024f+.0034f)*mechanism.value("cylinder_scale",1.f));
                const float rearOffset=mechanism.value("primer_offset_m",defaultRear);
                // tag_cylinder is the drum centre; the authored rear bore
                // face extends behind the half-length cap in native +Z.
                contacts["cylinderFace"]=arr(cylinder+Vec3{0,0,rearOffset});
                contacts["cylinderPivot"]=arr(cylinder);
                contacts["cylinderOpenSide"]=(opened.x-cylinder.x)<0?-1:1;
                if(auto loadSlot=model->tag("tag_load_slot"))
                    contacts["loadSlot"]=arr(*loadSlot);
                adapted["feed"]["chamberRadius"]=mechanism.value("chamber_ring_radius_m",.62f*drumRadius);
            }
            if(adapted.at("family")!="pistol"){
                const auto lever=model->tag("tag_lever").value_or(model->centre);
                const float scale=model->entry.contains("mechanism") && model->entry.at("mechanism").is_object()
                    ?model->entry.at("mechanism").value("lever_scale",1.f):1.f;
                const Vec3 fallbackMount{.032f*scale,muzzle.y,lever.z+.014f*scale};
                const Vec3 glyphR=model->tag("tag_glyph_mount_r")
                    .value_or(model->tag("tag_glyph_mount").value_or(fallbackMount));
                const Vec3 glyphL=model->tag("tag_glyph_mount_l")
                    .value_or(Vec3{-std::abs(glyphR.x),glyphR.y,glyphR.z});
                // Revolving lever rifles load exclusively through the swung-out cylinder (NO side window).
                contacts["loadWindow"]=contacts.contains("cylinderFace")?contacts["cylinderFace"]:arr(model->tag("tag_load_slot").value_or(fallbackMount));
                contacts["glyphMount"]=arr(glyphR);
                contacts["glyphMountRight"]=arr(glyphR);
                contacts["glyphMountLeft"]=arr(glyphL);
                contacts["leverGrip"]=arr(lever);
                contacts["buttstock"]=arr(model->buttstockLocal());
            }
        }else{
            const bool isPolearm=model->isPolearm();
            const Vec3 bladeTip=isPolearm?model->bladeTipLocal():model->tip;
            const Vec3 bladeHead=isPolearm?model->bladeHeadLocal():(bladeTip*.25f);
            contacts["strikeFace"]["center"]=arr(bladeTip);
            contacts["strikeFace"]["normal"]=arr(model->edgeDirNative());
            if(isPolearm){
                contacts["bladeHead"]=arr(bladeHead);
                contacts["bladeTip"]=arr(bladeTip);
                const Vec3 guardA=model->tag("tag_support")
                    .value_or(model->tag("tag_support_grip").value_or(Vec3{0,0,-.33f}));
                contacts["guardSegment"]=Json::array({arr(guardA),arr(bladeHead)});
            }else{
                contacts["guardSegment"]=Json::array({arr(bladeTip*.25f),arr(bladeTip*.75f)});
            }
        }
        if(!contacts.at("supportGrip").is_null())
            contacts["supportGrip"]=arr(model->tag("tag_support")
                .value_or(model->tag("tag_support_grip").value_or(model->tip*.36f)));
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
        for(const auto* name:{"cylinderFace","cylinderPivot","supportGrip","loadSlot"})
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
            // Relic swords extend along -Z with their blade edges along Y.
            // Promoted Protogun swords author cutting edges & knuckle bows on -Y
            // (and swept side-guards on +X dorsal), so rotX(+pi/2) puts the blade
            // up through the fist (+Y) with knuckle-bows forward (-Z) and curve back (+Z).
            const auto acrossFingers=hands::axisAngle({1,0,0},iron::pi*.5f);
            const bool protogunOrientation=model->hiltSpanM().has_value() || model->hasTag("tag_guard");
            pose.q=protogunOrientation
                ? iron::compose(pose.q,acrossFingers)
                : iron::compose(pose.q,iron::compose(acrossFingers,hands::axisAngle({0,0,1},iron::pi)));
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
        return (w.at("family")=="pistol" || w.at("contacts").contains("cylinderFace"))
            ?pistolCylinderFace(w):vec(w.at("contacts").at("interceptDisk").at("center"));
    }
    void ejectPistolBrass(int h,uint64_t id,Vec3 centre){
        const auto& item=inv.items().at(id);
        const auto& def=inv.definition(item.key);
        const int capacity=std::max(1,def.magazineCapacity);
        const int casings=item.spent>0?item.spent:(capacity-int(item.magazine.size()));
        if(casings<=0)return;
        const auto& g=grip[h];
        const auto& w=profile(h);
        const auto face=pistolCylinderFace(w);
        const float chRadius=pistolChamberRadius(w,capacity);
        const float side=w.at("contacts").contains("cylinderOpenSide")?w.at("contacts").at("cylinderOpenSide").get<float>():(h==1?-1.f:1.f);
        const Vec3 elemCol=gunElementColour(item.key);
        const Vec3 brassCol{0.88f*0.75f+elemCol.x*0.25f,0.70f*0.75f+elemCol.y*0.25f,0.28f*0.75f+elemCol.z*0.25f};
        for(int i=0;i<casings;++i){
            const float angle=2.f*iron::pi*float(i)/float(capacity);
            const Vec3 localOffset=face+Vec3{side*.045f+chRadius*std::cos(angle),chRadius*std::sin(angle),.010f};
            const Vec3 pos=g.spring.initialized()?g.spring.point(localOffset):centre;
            const Vec3 localVel{side*(.35f+.18f*float(i%3)),.28f+.14f*float((i+1)%3),.55f+.22f*float(i%2)};
            const Vec3 vel=rotate(g.displayed.q,localVel);
            const Vec3 spinAxis=iron::unit(Vec3{std::cos(angle+1.1f),std::sin(angle-.7f),.6f},{1,0,0});
            ejectedBrass.push_back({pos,vel,spinAxis,angle,9.f+4.f*float(i%3),0.f,1.15f,brassCol});
        }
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
        const bool free=hands[other] && !inv.at(Place::Hand,other) && !grip[other].bracing;
        const bool cylinder=inv.definition(item.key).cylinder;
        const bool rifle=Inventory::leverRifle(item.key);
        if(rifle){
            const auto brace=support(h);
            constexpr float kLeverThrowM=.08f;
            if(!g.triggerPressed)g.leverPumpConsumed=false;
            // Revolving lever rifles load exclusively via the hinged revolver cylinder
            // (NO side loading window or locked-open lever state).
            g.leverLockedOpen=false;

            if(!item.breechOpen && !item.chambered && !g.leverPumpConsumed){
                // Physical lever-action pump: requires closed cylinder, holding trigger, and
                // physically pumping the trigger hand down/forward (opening >= 0.85) and back (<= 0.25)
                // to rotate the closed cylinder +1 chamber (+360° / capacity) and chamber the next round!
                if(brace && g.triggerPressed && dt>0.f && dt<=.12f){
                    if(!g.leverStartRel){
                        g.leverStartRel=hands[h]->p-brace->second;
                        g.leverFrame=g.displayed.q;
                    }
                    const Vec3 worldDelta=(hands[h]->p-brace->second)-*g.leverStartRel;
                    const Vec3 delta=rotate(hands::inverse(g.leverFrame),worldDelta);
                    if(std::abs(delta.x)>.18f){
                        g.leverStartRel.reset();
                        g.leverOpenProgress=0.f;
                        g.leverReachedFullOpen=false;
                    }else{
                        const float openDist=std::max({-delta.y,-delta.z*.85f,-worldDelta.y*.92f});
                        g.leverOpenProgress=std::clamp(openDist/kLeverThrowM,0.f,1.f);
                        if(g.leverOpenProgress>=.85f)g.leverReachedFullOpen=true;
                        if(g.leverReachedFullOpen && g.leverOpenProgress<=.25f){
                            // Completed physical pump stroke -> rotate cylinder +1 & chamber safely!
                            g.leverOpenProgress=0.f;
                            g.leverReachedFullOpen=false;
                            g.leverStartRel.reset();
                            g.leverPumpConsumed=true;
                            g.triggerBlockedUntilRelease=true;
                            g.triggerArmed=false;
                            g.postPumpGuardTimer=.15f;
                            const int prevCylinderIndex=item.cylinderIndex;
                            if(inv.cycleStack(id)){
                                if(item.cylinderIndex!=prevCylinderIndex)g.indexAnimation=0;
                                g.clip="rearm";
                                g.clipTime=weaponClipDuration(item.key,"rearm")*(18.f/23.f);
                                combat("weapons",player.weapon(h),"rearm",centre);
                            }
                            g.cock={};
                            return;
                        }
                    }
                }else{
                    g.leverStartRel.reset();
                    g.leverOpenProgress=0.f;
                    g.leverReachedFullOpen=false;
                }
            }else{
                g.leverStartRel.reset();
                g.leverOpenProgress=0.f;
                g.leverReachedFullOpen=false;
            }
            // Keep legacy RifleLeverGesture cleared so only physical pumping cycles the lever.
            g.rifleLever={};
        }

        const auto& contacts=weapon.at("contacts");
        const float side=contacts.contains("cylinderOpenSide")?contacts.at("cylinderOpenSide").get<float>():(h==1?-1.f:1.f);
        const auto face=pistolCylinderFace(weapon);
        const float chRadius=pistolChamberRadius(weapon,capacity);
        const auto loadingPoint=cylinder
            ?g.spring.point(face+cylinderTravel(item.key,weapon,h,item.breechOpen?1.f:0.f))
            :centre;
        auto togglePistolBreech=[&](){
            if(item.breechOpen)inv.closeFeed(id);
            else{
                ejectPistolBrass(h,id,centre);
                inv.openFeed(id);
            }
            emit(sfx::combat("pistol_cylinder_flick"),centre,.8f,SoundPriority::Normal);
        };
        // Grip is the cylinder lock (unified across all pistols & revolving lever rifles).
        // With it held, a sideways/roll stroke toggles the hinged cylinder AT MOST ONCE per
        // grip press — releasing and re-pressing grip is required before a second flick can register.
        if(!g.pressed){g.chamberFlickConsumed=false;g.flick.releaseGrip();}
        if(cylinder && g.armed && g.pressed && !g.chamberFlickConsumed &&
           !g.cylinderTouch && action.stage==ReloadGesture::Empty && !(rifle && g.leverOpenProgress>.05f)){
            const auto relative=iron::compose(hands::inverse(motion.head.q),hands[h]->q);
            const int flick=g.flick.sampleLatched(true,relative,hands[h]->q,dt,hands[h]->p-motion.head.p);
            if(flick){
                g.chamberFlickConsumed=true;
                g.leverOpenProgress=0.f;
                g.leverReachedFullOpen=false;
                g.leverStartRel.reset();
                togglePistolBreech();
                g.cock={};
                return;
            }
        }else if(!g.pressed){
            g.flick={};
        }
        if(cylinder && !g.cylinderTouch && std::abs(g.breechVisual-float(item.breechOpen))>.01f)return;
        if(!free)g.cylinderTouch.reset();
        // Physical cylinder pull/push also toggles the hinged revolver breech on pistols & rifles.
        if(cylinder && free && (held || g.cylinderTouch) && action.stage==ReloadGesture::Empty){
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
                    togglePistolBreech();
                    g.cylinderTouch.reset();g.flick={};if(g.pressed)g.chamberFlickConsumed=true;g.cock={};
                }
                if(!held)g.cylinderTouch.reset();
                return;
            }
        }
        if(!free || !inv.loadAccessible(id,cylinder) || int(item.magazine.size())>=capacity)action={};
        else if(pressed){
            const auto slot=pouchSlot(hands[other]->p,true);
            if(slot || overShoulder(hands[other]->p)){
                const auto type=slot?slot:inv.shoulderLoad();
                if(type && inv.stock(*type)){
                    g.carriedRound=*type;action.stage=ReloadGesture::Carry;g.cock={};
                    foley("holster_draw",hands[other]->p,.72f);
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
                    // Chamber 0 sits at 12 o'clock (+Y native) matching build_pistols.py & build_rifles.py
                    // (ang_top = slot*2pi/cap + pi/2 => native x=+r*sin(a), y=+r*cos(a)).
                    const float angle=2*iron::pi*float(slot)/capacity;
                    const float opening=g.cylinderTouch?g.cylinderTravel:g.breechVisual;
                    const float frame=model->clipFrame("breech_open",opening);
                    const auto base=model->cylinderBaseIndex(frame,item.cylinderIndex);
                    const auto turn=hands::axisAngle({0,0,-1},base*2*iron::pi/capacity);
                    delta=rotate(turn,model->tagDirection("tag_cylinder",frame,
                                              {chRadius*std::sin(angle),chRadius*std::cos(angle),0}));
                    delta=mirrorLocal(delta,mirrorRelicPistol(h,item.key));
                }
            }
            const Vec3 mouth=cylinder?loadingPoint+rotate(g.displayed.q,delta):loadingPoint;
            const Vec3 pinch=cartridgePinch(hand);
            if(action.insert(held,pinch-mouth) && inv.seatFromPouch(id,g.carriedRound,cylinder)){
                foley("holster_seat",centre,.68f);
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
        constexpr float lifetime=3.0f,range=14.5f;
        auto& g=grip[h];
        const auto key=player.weapon(h);
        const auto start=hands[h]->p;
        Vec3 aim=iron::unit(rotate(hands[h]->q,{0,0,-1}),{0,0,-1});
        // Auto-aim thrown 1H sword cleanly toward the looked-at enemy's Core spot!
        const Vec3 headPos=motion.head.p;
        const Vec3 headFwd=iron::unit(rotate(motion.head.q,{0,0,-1}),{0,0,-1});
        bool foundTarget=false;
        int bestSlot=-1;
        Vec3 bestCore{};
        float bestScore=0.80f; // ~36 deg look cone
        auto considerCore=[&](int slot,Vec3 corePos,bool preferLos){
            const Vec3 toCore=corePos-headPos;
            const float dist=length(toCore);
            if(dist<0.25f || dist>14.0f)return;
            if(preferLos && dungeon && !dungeon->layout.room().lineOfSight(headPos,corePos))return;
            const float align=iron::dot(toCore*(1.f/dist),headFwd);
            if(align>bestScore){
                bestScore=align;
                bestSlot=slot;
                bestCore=corePos;
                foundTarget=true;
            }
        };
        if(surgicalEnabled)syncSurgicalSlots();
        if(hasTarget() && target && target->health()>0){
            Vec3 core=targetCenter();
            if(floorBoss.active && !floorBoss.defeated){
                core=bossTagWorld("tag_core").value_or(core);
            }else if(const auto* st0=surgicalEnabled?surgicalEncounter.slotState(0):nullptr; st0 && st0->alive()){
                core=st0->zoneWorldPos(surgical::HitZone::CoreSeal);
            }else{
                core=weakpointCenter();
            }
            considerCore(0,core,true);
        }
        if(dungeon && dungeon->inhabited && dungeon->partner && partnerTarget && partnerTarget->health()>0){
            Vec3 core=*dungeon->partner+Vec3{0.f,1.0f,0.f};
            if(const auto* st1=surgicalEnabled?surgicalEncounter.slotState(1):nullptr; st1 && st1->alive()){
                core=st1->zoneWorldPos(surgical::HitZone::CoreSeal);
            }
            considerCore(1,core,true);
        }
        if(dungeon){
            for(size_t ei=0;ei<extraEnemies.size();++ei){
                const auto& ex=extraEnemies[ei];
                if(!ex.foe || ex.foe->health()<=0)continue;
                const int slot=2+int(ei);
                const auto* st=surgicalEnabled?surgicalEncounter.slotState(slot):&ex.anatomy;
                const Vec3 core=(st && st->alive())
                    ?st->zoneWorldPos(surgical::HitZone::CoreSeal)
                    :(ex.foot+Vec3{0.f,ex.height*.56f,0.f});
                considerCore(slot,core,true);
            }
            for(const auto& ve:vistaEnemies){
                if(ve.dead || !ve.hasVirtualLos || !ve.foe || ve.foe->health()<=0)continue;
                considerCore(-2,ve.worldFoot+Vec3{0.f,ve.height*.56f,0.f},false);
            }
        }
        if(foundTarget){
            aim=iron::unit(bestCore-start,aim);
        }
        const float velocity=std::clamp(speed*2.7f,9.5f,13.5f);
        const auto q=iron::compose(hands::align(rotate(g.displayed.q,iron::unit(tip,{0,0,-1})),aim),g.displayed.q);
        if(g.ticket){target->miss(g.ticket);g.ticket=0;}
        const auto ticket=target->begin(h,"strike",Ammo::Plain,true,true);
        const auto element=damageType(strike.at("damageType"));
        const AttackDynamics flight{velocity,strike.at("power"),range/velocity};
        ThrownWeapon tw{};
        tw.item=id;
        tw.pose={start,q};
        tw.basePose={start,q};
        tw.localTip=tip;
        tw.seconds=lifetime;
        tw.elapsed=0.f;
        tw.returning=false;
        tw.velocity=aim*velocity;
        tw.spinAngle=0.f;
        tw.duration=lifetime;
        tw.autoAimed=foundTarget;
        tw.targetSlot=bestSlot;
        tw.targetCore=bestCore;
        g.thrown=tw;
        g.throwArmed=false;
        g.spring.reset();g.bladeFlex.reset();g.blade.reset();g.cutting=false;
        bolts.push_back({start,aim*velocity,range,.075f,ticket,key,false,element,flight});
        bolts.back().throwHand=h;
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
            auto& tw=*g.thrown;
            tw.elapsed+=dt;
            tw.seconds=std::max(0.f,tw.duration-tw.elapsed);
            constexpr float kSpinRate=24.f; // Crisp high-speed end-over-end spin in flight!
            tw.spinAngle+=kSpinRate*dt;
            // Transition to boomerang return arc after outbound apex (~1.35 s) or immediately after impact!
            if(!tw.returning && tw.elapsed>=1.35f){
                tw.returning=true;
                tw.returnStartPos=tw.pose.p;
                tw.returnStartTime=tw.elapsed;
            }
            if(tw.returning){
                if(tw.returnStartTime<=0.f){
                    tw.returnStartPos=tw.pose.p;
                    tw.returnStartTime=tw.elapsed;
                }
                if(tw.seconds<=0.f){
                    g.thrown.reset();
                }else{
                    const Vec3 handPos=hands[h]?hands[h]->p:motion.head.p;
                    const float span=std::max(0.20f,tw.duration-tw.returnStartTime);
                    const float u=std::clamp((tw.elapsed-tw.returnStartTime)/span,0.f,1.f);
                    const float eased=u*u*(3.f-2.f*u);
                    const Vec3 direct=handPos-tw.returnStartPos;
                    const Vec3 side=iron::unit(iron::cross(direct,Vec3{0.f,1.f,0.f}),{1.f,0.f,0.f});
                    const float bow=std::sin(iron::pi*u)*std::min(0.28f,length(direct)*0.16f)*(h==1?1.f:-1.f);
                    const Vec3 nextPos=tw.returnStartPos+direct*eased+side*bow;
                    if(dt>1e-5f)tw.velocity=(nextPos-tw.pose.p)*(1.f/dt);
                    tw.pose.p=nextPos;
                    tw.pose.q=iron::compose(tw.basePose.q,hands::axisAngle(Vec3{1.f,0.f,0.f},tw.spinAngle));
                    return;
                }
            }else{
                // Outbound flight: if auto-aimed at a moving enemy's Core spot, steer cleanly toward it.
                if(tw.autoAimed && tw.targetSlot>=0){
                    if(const auto* st=surgicalEnabled?surgicalEncounter.slotState(tw.targetSlot):nullptr; st && st->alive()){
                        tw.targetCore=st->zoneWorldPos(surgical::HitZone::CoreSeal);
                        const Vec3 toCore=tw.targetCore-tw.pose.p;
                        if(length(toCore)>0.12f){
                            const float spd=std::max(9.5f,length(tw.velocity));
                            tw.velocity=iron::unit(toCore)*spd;
                            for(auto& b:bolts){
                                if(b.throwHand==h)b.velocity=tw.velocity;
                            }
                        }
                    }
                }
                tw.pose.q=iron::compose(tw.basePose.q,hands::axisAngle(Vec3{1.f,0.f,0.f},tw.spinAngle));
                return;
            }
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
        if(g.drag || open || paused){g.spin={};g.spring.reset();g.bladeFlex.reset(); g.blade.reset();g.disk.reset();g.previousDisk.reset();g.prevButtBase.reset();g.prevButtEnd.reset();g.prevBladeTip.reset();g.prevBladeBase.reset();g.whooshTravel=0.f; if(g.ticket) target->miss(g.ticket);g.ticket=0;g.release=-1;return;}
        auto& w=profile(h); auto& contacts=w.at("contacts");
        const bool isLeverRifle=Inventory::leverRifle(player.weapon(h));
        const bool needsBrace=!contacts.at("supportGrip").is_null();
        auto secondary=support(h);
        // Lever rifles fire reliably BOTH 2H braced (full stability) AND 1H aimed/hip-fired!
        bool ready=!needsBrace || secondary.has_value() || isLeverRifle;
        if(grip[1-h].bracing && grip[1-h].bracing!=id)grip[1-h].bracing=0;
        g.cooldown=std::max(0.f,g.cooldown-dt);
        for(float& sc:g.slotHitCooldown)sc=std::max(0.f,sc-dt);
        g.vistaHitCooldown=std::max(0.f,g.vistaHitCooldown-dt);
        g.rifleMeleeCooldown=std::max(0.f,g.rifleMeleeCooldown-dt);
        g.surgicalSlashSfxCooldown=std::max(0.f,g.surgicalSlashSfxCooldown-dt);
        g.flatSlapCooldown=std::max(0.f,g.flatSlapCooldown-dt);
        if(w.at("role")=="ranged") {
            g.bladeFlex.reset();
            const auto& socket=contacts.at("returnSocket");
            g.displayed=g.spring.step(dt,mounted,vec(socket.at("center")),
                                      inv.definition(player.weapon(h)).kg,secondary,springBodyDelta,dungeon?nullptr:&room,needsBrace && !isLeverRifle,.22f).pose;
            const auto centre=g.spring.point(vec(contacts.at("interceptDisk").at("center")));
            g.previousDisk=g.disk && length(centre-*g.disk)<.50f?*g.disk:centre;
            g.disk=centre;
            const Vec3 muzzlePos=g.spring.point(vec(socket.at("center")));
            g.prevRiflePos=muzzlePos;
            if(g.release>=0 && (!ready || (g.release-=dt)<=0)) {
                g.release=-1;
                const bool returning=g.returning;
                const bool rifle=Inventory::leverRifle(inv.items().at(id).key);
                const auto& magazine=inv.items().at(id).magazine;
                const Ammo ammo=returning?Ammo::Plain:(!magazine.empty()?magazine.front():Ammo::Plain);
                const bool canDischarge=ready && (returning || inv.items().at(id).chambered);
                auto token=canDischarge?target->begin(h,returning?"riposte":"fire",ammo):0;
                const bool freeShot=!token && canDischarge && !returning && player.champion.alive();
                if(token || freeShot) {
                    if(!returning)inv.discharge(id);
                    g.cock={};

                    Vec3 muzzleLocal=vec(socket.at("center"));
                    if(const auto* model=relic(player.weapon(h));model && model->boreCount()>1){
                        const auto bores=model->boreCentersNative();
                        if(!bores.empty()){
                            const size_t boreIdx=size_t(g.shotCounter)%bores.size();
                            muzzleLocal=mirrorLocal(bores[boreIdx],mirrorRelicPistol(h,player.weapon(h)));
                        }
                    }
                    ++g.shotCounter;
                    const auto shotPoint=g.spring.point(muzzleLocal);
                    const auto breechPoint=g.spring.point(breech(h));
                    if(returning)combat("weapons",player.weapon(h),"riposte",shotPoint);
                    else{
                        constexpr const char* shots[]{"ammo_ball_shot","ammo_heavy_shot","ammo_cinder_shot","ammo_bile_shot","ammo_aether_shot"};
                        const auto family=w.at("family").get<std::string>();
                        const char* report=ammo==Ammo::Plain && family=="pistol"?"pistol_fire":
                                           ammo==Ammo::Plain && family=="rifle"?"rifle_fire":
                                           ammo==Ammo::Plain && family=="crossbow"?"crossbow_loose":shots[int(ammo)];
                        emit(sfx::combat(report),shotPoint,1.f,SoundPriority::Foreground);
                    }
                    const auto& stats=profiles.at("projectiles").at(w.at("actions").at(returning?"riposte":"fire").at("projectile").get<std::string>());
                    const auto& shotAction=w.at("actions").at(returning?"riposte":"fire");
                    const bool isRifleShot=rifle || w.value("family",std::string{})=="rifle";
                    const float baseSpeed=stats.at("speedMps").get<float>();
                    const float baseRange=stats.at("maxRangeM").get<float>();
                    const float speed=isRifleShot?std::max(baseSpeed,26.f):(surgicalEnabled?std::max(baseSpeed,14.f):baseSpeed);
                    const float maxRange=isRifleShot?std::max(baseRange,16.f):(surgicalEnabled?std::max(baseRange,10.f):baseRange);
                    const float boltRad=isRifleShot?std::max(stats.at("radiusM").get<float>(),.075f):stats.at("radiusM").get<float>();
                    const float power=balance.weapon(player.weapon(h)).at("actions").at(returning?"riposte":"fire").at("power").get<float>()*(ammo==Ammo::Heavy?1.5f:1.f);
                    const AttackDynamics flight{speed,power,maxRange/speed};
                    const Vec3 shotDir=g.spring.direction(vec(socket.at("center")),vec(socket.at("direction")));
                    gunfireAlertTimer=6.5f;
                    if(dungeon)dungeon->awaitingApproach=false;
                    weaponFlash(shotAction,"clip_frame",shotPoint,shotDir,
                                {speed,power,shotAction.at("durationFrames").get<float>()/30.f});
                    bolts.push_back({shotPoint,shotDir*speed,maxRange,boltRad,token,player.weapon(h),returning,
                        damageType(loadType(ammo).element?std::string(loadType(ammo).element):balance.weapon(player.weapon(h)).at("actions").at(returning?"riposte":"fire").at("damageType").get<std::string>()),flight});
                    bolts.back().ammo=ammo;
                    if(isRifleShot)bolts.back().barrelStart=breechPoint;
                }
            }

            // Rifle Buttstock Blunt Melee:
            // Strictly uses each rifle's rear buttstock segment [tag_grip -> tag_butt / buttstock_z_m]
            // along +Z behind grip (NEVER the forward -Z barrel/muzzle, so barrel-only pokes NEVER
            // falsely act like swords!). Deliberate close-range buttstock swings/bashes register a
            // crisp low-damage blunt hit (~4-10 HP, strictly < 1H sword slash), zero blade severing,
            // solid blunt stagger, heavy wood/iron impact SFX, and spark/dust VFX!
            if(isLeverRifle || w.value("family",std::string{})=="rifle"){
                const Vec3 buttBaseLocal{0.f,0.f,.08f};
                const Vec3 buttEndLocal=contacts.contains("buttstock")
                    ?vec(contacts.at("buttstock"))
                    :(relic(player.weapon(h))?relic(player.weapon(h))->buttstockLocal():Vec3{0.f,-.02f,.26f});
                const Vec3 buttBaseNow=g.spring.point(buttBaseLocal);
                const Vec3 buttEndNow=g.spring.point(buttEndLocal);
                const Vec3 buttMidNow=(buttBaseNow+buttEndNow)*.5f;
                const bool hadPrevButt=g.prevButtEnd.has_value() && g.prevButtBase.has_value();
                const Vec3 buttBasePrev=hadPrevButt?(*g.prevButtBase+springBodyDelta):buttBaseNow;
                const Vec3 buttEndPrev=hadPrevButt?(*g.prevButtEnd+springBodyDelta):buttEndNow;
                const Vec3 buttMidPrev=(buttBasePrev+buttEndPrev)*.5f;
                g.prevButtBase=buttBaseNow;
                g.prevButtEnd=buttEndNow;

                const Vec3 buttMove=buttEndNow-buttEndPrev;
                const Vec3 buttBaseMove=buttBaseNow-buttBasePrev;
                const float buttMoveLen=length(buttMove);
                const float buttBaseMoveLen=length(buttBaseMove);
                const float buttSpeed=(dt>1e-4f && hadPrevButt)?(buttMoveLen/dt):0.f;
                const float buttBaseSpeed=(dt>1e-4f && hadPrevButt)?(buttBaseMoveLen/dt):0.f;
                const bool buttTrackingJump=(buttMoveLen>.42f || buttBaseMoveLen>.36f);
                const Vec3 rawButtMove=buttMoveLen>=buttBaseMoveLen?buttMove:buttBaseMove;
                const Vec3 buttDir=iron::unit(buttEndNow-buttBaseNow,rotate(g.displayed.q,{0,0,1}));
                const Vec3 swingDir=iron::unit(rawButtMove,buttDir);
                // Reject forward-along-barrel pokes (where the stock trails directly opposite
                // its buttplate direction); accept sideways buttstock slashes & buttplate bashes!
                const bool isBarrelForwardPoke=(iron::dot(swingDir,buttDir)<-.45f);
                const bool deliberateButtSwing=hadPrevButt && !buttTrackingJump && !isBarrelForwardPoke &&
                    g.rifleMeleeCooldown<=0.f && (buttSpeed>=.70f || buttBaseSpeed>=.62f) &&
                    std::max(buttMoveLen,buttBaseMoveLen)>=.008f;

                if(deliberateButtSwing){
                    const Vec3 buttUp=rotate(g.displayed.q,{0,1,0});
                    const float effButtSpeed=std::max(buttSpeed,buttBaseSpeed);
                    const AttackDynamics bluntFx{effButtSpeed,7.f,.12f};
                    const float buttReach=std::max(.24f,length(buttEndLocal))+.12f;
                    const float buttPad=.10f;
                    const Vec3 buttAnchor=buttMidNow;

                    auto buttTouches=[&](Vec3 pt,float hull){
                        const float r=hull+buttPad;
                        return touches(pt,buttBaseNow,buttEndNow,r) ||
                               touches(pt,buttEndPrev,buttEndNow,r) ||
                               touches(pt,buttMidPrev,buttMidNow,r);
                    };
                    auto buttHasLos=[&](Vec3 pt,std::optional<Vec3> footOpt=std::nullopt){
                        if(!dungeon)return true;
                        const auto& rm=dungeon->layout.room();
                        if(rm.lineOfSight(buttBaseNow,pt) || rm.lineOfSight(buttEndNow,pt) ||
                           rm.lineOfSight(motion.head.p,pt))return true;
                        if(footOpt){
                            const Vec3 midPt=*footOpt+Vec3{0.f,.85f,0.f};
                            if(rm.lineOfSight(buttBaseNow,midPt) || rm.lineOfSight(buttEndNow,midPt))return true;
                        }
                        const float d=std::hypot(pt.x-buttBaseNow.x,pt.z-buttBaseNow.z);
                        return d<=1.10f && rm.traversableFraction(motion.head.p,pt)>=.65f;
                    };
                    auto testButtHit=[&](const surgical::AnatomyState& st,float bodyRad){
                        const float effRad=(!st.isWallOrCeilingCrawling() && (st.is_swarmer || st.height_m<=1.55f))
                            ?std::max(bodyRad,.44f):bodyRad;
                        surgical::MeleeReachCheck best{};
                        Vec3 segA=buttBaseNow,segB=buttEndNow;
                        auto consider=[&](Vec3 a,Vec3 b){
                            const auto r=surgical::SurgicalEncounter::checkMeleeReach(
                                st,a,b,buttAnchor,buttReach,effRad,buttPad);
                            if(r.inReach && (!best.inReach || r.closestDistM<best.closestDistM)){
                                best=r;segA=a;segB=b;
                            }
                        };
                        consider(buttBaseNow,buttEndNow);
                        consider(buttEndPrev,buttEndNow);
                        consider(buttMidPrev,buttMidNow);
                        return std::tuple{best,segA,segB};
                    };
                    auto emitButtFeedback=[&](Vec3 hitPos){
                        lastMeleeStrikeKindValue=4;
                        g.rifleMeleeCooldown=.34f;
                        g.spring.strikeRecoil(rawButtMove,true);
                        flash(true,"player_blunt",hitPos,swingDir,bluntFx);
                        flash(false,"intercept_spark",hitPos,swingDir,bluntFx);
                        emit(sfx::combat("contact_blunt_stagger"),hitPos,.92f,SoundPriority::Foreground);
                    };

                    // Destructible decorations can be bashed with the buttstock too.
                    if(!roomDecorations.empty()){
                        auto decorHit=hitRoomDecoration(buttBaseNow,buttEndNow,buttPad);
                        if(!decorHit)decorHit=hitRoomDecoration(buttEndPrev,buttEndNow,buttPad);
                        if(decorHit){
                            shatterDecoration(*decorHit,buttEndNow,rawButtMove,h,id);
                            emitButtFeedback(buttEndNow);
                            return;
                        }
                    }

                    bool bashedAny=false;
                    if(dungeon){
                        if(surgicalEnabled)syncSurgicalSlots();
                        for(size_t ei=0;ei<extraEnemies.size() && !bashedAny;++ei){
                            const int slot=2+int(ei);
                            if(surgicalEnabled && g.slotHitCooldown[size_t(slot)]>0.f)continue;
                            auto& ex=extraEnemies[ei];
                            if(!ex.foe || ex.foe->health()<=0)continue;
                            const auto* st=surgicalEnabled?surgicalEncounter.slotState(slot):&ex.anatomy;
                            const auto& poseAnat=(st && st->alive())?*st:ex.anatomy;
                            const Vec3 exCenter=poseAnat.foot+iron::rotate(poseAnat.orientation(),Vec3{0.f,ex.height*.52f,0.f});
                            const float exRad=ex.isSwarm?std::clamp(std::max(ex.radius,.44f),.44f,.88f):std::clamp(ex.radius,.34f,.88f);
                            bool hitEx=false;
                            Vec3 sA=buttBaseNow,sB=buttEndNow;
                            if(st && st->alive()){
                                auto [chk,a,b]=testButtHit(*st,exRad);
                                hitEx=chk.inReach;sA=a;sB=b;
                            }else{
                                hitEx=length(exCenter-buttAnchor)<=buttReach+exRad+buttPad && buttTouches(exCenter,exRad);
                            }
                            if(!hitEx || !buttHasLos(exCenter,ex.foot))continue;
                            g.slotHitCooldown[size_t(slot)]=.34f;
                            if(surgicalEnabled){
                                const float bluntHp=ex.isSwarm?9.0f:6.5f;
                                applySurgicalStrike(slot,player.weapon(h),false,false,sA,sB,
                                                    buttDir,buttUp,std::nullopt,bluntHp,0.f,*ex.foe,swingDir,true);
                            }else{
                                ex.foe->restoreHealth(std::max(0,ex.foe->health()-10));
                                ex.foe->sweepGuard(h);
                                if(ex.foe->health()<=0){
                                    if(ex.isMimic && dungeon && dungeon->mimic.defeated.insert(ex.mimicKey).second){
                                        dungeon->mimic.health[ex.mimicKey]=0;
                                        emit(sfx::enemy("mimic_defeat"),ex.foot+Vec3{0,.5f,0},.95f,SoundPriority::Foreground);
                                        resolveChest(ex.mimicSecond);
                                    }else{
                                        if(ex.isPursuer && ex.originKey>=0)dungeon->cleared.insert(ex.originKey);
                                        tryDropGroupLoot(ex.groupKey,ex.foot);
                                    }
                                }
                            }
                            emitButtFeedback(exCenter);
                            combat("enemies",dungeon->actorId(),ex.foe->health()<=0?"death":"stagger",exCenter,.78f,false,ex.id);
                            bashedAny=true;
                        }
                        if(!bashedAny && dungeon->inhabited && dungeon->partner && partnerTarget && partnerTarget->health()>0 &&
                           (!surgicalEnabled || g.slotHitCooldown[1]<=0.f)){
                            const float ph=enemyHeightFor(dungeon->residentKey(true),0,1.80f);
                            const float pRad=std::clamp(enemyHorizontalRadius(psxEnemy(dungeon->residentKey(true)),ph)*.82f,.34f,.88f);
                            const Vec3 pCenter=*dungeon->partner+Vec3{0.f,ph*.52f,0.f};
                            const auto* pst=surgicalEnabled?surgicalEncounter.slotState(1):nullptr;
                            bool hitPartner=false;
                            Vec3 sA=buttBaseNow,sB=buttEndNow;
                            if(pst && pst->alive()){
                                auto [chk,a,b]=testButtHit(*pst,pRad);
                                hitPartner=chk.inReach;sA=a;sB=b;
                            }else{
                                hitPartner=std::hypot(pCenter.x-buttAnchor.x,pCenter.z-buttAnchor.z)<=buttReach+pRad+buttPad &&
                                           buttTouches(pCenter,pRad);
                            }
                            if(hitPartner && buttHasLos(pCenter,*dungeon->partner)){
                                g.slotHitCooldown[1]=.34f;
                                if(surgicalEnabled){
                                    applySurgicalStrike(1,player.weapon(h),false,false,sA,sB,
                                                        buttDir,buttUp,std::nullopt,6.5f,0.f,*partnerTarget,swingDir,true);
                                }else{
                                    partnerTarget->restoreHealth(std::max(0,partnerTarget->health()-10));
                                    partnerTarget->sweepGuard(h);
                                    rememberWound(true);
                                    if(partnerTarget->health()<=0)dropResidentLoot(true);
                                }
                                emitButtFeedback(pCenter);
                                combat("enemies",dungeon->actorId(true),partnerTarget->health()<=0?"death":"stagger",pCenter,.78f,false,
                                       psxEnemyId(dungeon->residentKey(true)));
                                bashedAny=true;
                            }
                        }
                        if(!bashedAny && g.vistaHitCooldown<=0.f){
                            for(auto& ve:vistaEnemies){
                                if(ve.dead || !ve.hasVirtualLos || !ve.foe || ve.foe->health()<=0)continue;
                                const Vec3 veCenter=ve.worldFoot+Vec3{0.f,ve.height*.52f,0.f};
                                const float veRad=std::clamp(ve.radius,.34f,.88f);
                                if(std::hypot(veCenter.x-buttAnchor.x,veCenter.z-buttAnchor.z)>buttReach+veRad+buttPad)continue;
                                if(!buttTouches(veCenter,veRad))continue;
                                g.vistaHitCooldown=.34f;
                                hitVistaEnemy(ve,player.weapon(h),false,veCenter,swingDir,Ammo::Plain,10);
                                emitButtFeedback(veCenter);
                                bashedAny=true;
                                break;
                            }
                        }
                    }
                    if(!bashedAny && hasTarget() && target && target->health()>0 &&
                       (!surgicalEnabled || g.slotHitCooldown[0]<=0.f)){
                        const bool bossTarget=(dungeon && floorBoss.active && !floorBoss.defeated);
                        const Vec3 leadFoot=bossTarget?floorBoss.foot:(dungeon?dungeon->denizen:practiceBase);
                        const float enemyBodyRadius=bossTarget
                            ?std::clamp(floorBoss.radius,.62f,1.25f)
                            :(dungeon
                                ?std::clamp(enemyHorizontalRadius(psxEnemy(dungeon->residentKey()),
                                    enemyHeightFor(dungeon->residentKey(),0,dungeon->enemyHeight))*.82f,.34f,.88f)
                                :.38f);
                        bool hitLead=false;
                        Vec3 sA=buttBaseNow,sB=buttEndNow;
                        if(surgicalEnabled){
                            syncSurgicalSlots();
                            if(const auto* st0=surgicalEncounter.slotState(0); st0 && st0->alive()){
                                auto [chk,a,b]=testButtHit(*st0,enemyBodyRadius);
                                hitLead=chk.inReach;sA=a;sB=b;
                            }
                        }else{
                            const float hDist=std::hypot(targetCenter().x-buttAnchor.x,targetCenter().z-buttAnchor.z);
                            hitLead=(hDist<=buttReach+enemyBodyRadius+buttPad) && buttTouches(targetCenter(),enemyBodyRadius);
                        }
                        if(hitLead && buttHasLos(targetCenter(),leadFoot)){
                            g.slotHitCooldown[0]=.34f;
                            if(surgicalEnabled){
                                const float bluntHp=isLeadSwarmer()?9.0f:6.5f;
                                applySurgicalStrike(0,player.weapon(h),false,false,sA,sB,
                                                    buttDir,buttUp,std::nullopt,bluntHp,0.f,*target,swingDir,true);
                            }else{
                                target->restoreHealth(std::max(0,target->health()-10));
                                target->sweepGuard(h);
                            }
                            if(dungeon && dungeon->attack.seconds>=0 && dungeon->attack.seconds<.08){
                                dungeon->attack.interrupt();
                            }
                            emitButtFeedback(targetCenter());
                            if(dungeon){
                                combat("enemies",dungeon->actorId(),target->health()<=0?"death":"stagger",targetCenter(),.78f,false,
                                       psxEnemyId(dungeon->residentKey()));
                            }
                        }
                    }
                }
            }
            return;
        }
        auto& rules=profiles.at("actionSets").at("melee");
        auto& limits=rules.at("strokeThresholds").at(w.at("technique").at("stroke").get<std::string>());
        g.spring.minSpeed=limits.at("minSpeedMps");g.spring.minTravel=limits.at("minTravelM");
        if(surgicalEnabled){
            // Keep spring stroke qualification well above idle VR hand drift / walking bob
            // (crisp physical blade contact against enemies uses physicalSurgicalSwing below).
            g.spring.minSpeed=std::max(.85f,g.spring.minSpeed*.80f);
            g.spring.minTravel=std::max(.18f,g.spring.minTravel*.80f);
            g.spring.quietSeconds=.12f;
        }else{
            g.spring.quietSeconds=.10f;
        }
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
        float compliance=soundCompliance*strokeLoad*(1.f+.018f*(100-player.bladeCondition(h)));
        if(surgicalEnabled)compliance*=.62f;
        const auto* relicModel=relic(player.weapon(h));
        const bool isPolearmWeapon=relicModel && relicModel->isPolearm();
        const bool isHookedScythe=isPolearmWeapon && relicModel->bladeShape()=="hooked_scythe";
        const Vec3 strikeLocal=isPolearmWeapon?relicModel->bladeTipLocal():vec(face.at("center"));
        const Vec3 bladeHeadLocal=isPolearmWeapon?relicModel->bladeHeadLocal():Vec3{};
        const Vec3 flexAnchorLocal=isPolearmWeapon
            ?relicModel->tag("tag_muzzle").value_or(strikeLocal)
            :strikeLocal;
        const float tipFactor=isPolearmWeapon?1.f:((stroke=="edge" || stroke=="long_edge" || stroke=="point" || stroke=="long_point")?1.25f:1.15f);
        const Vec3 bladeTipLocal=isPolearmWeapon?strikeLocal:(strikeLocal*tipFactor);
        const Pose rigidMounted=WeightedWeapon::supported(mounted,secondary);
        const bool wasFlexReady=g.bladeFlex.ready;
        const Vec3 rigidTipPrev=wasFlexReady?(hands::apply(g.bladeFlex.rigidPose,bladeTipLocal)+springBodyDelta):hands::apply(rigidMounted,bladeTipLocal);
        const Vec3 rigidTipNow=hands::apply(rigidMounted,bladeTipLocal);
        const float rigidTipMove=length(rigidTipNow-rigidTipPrev);
        if(wasFlexReady && rigidTipMove>.35f){g.bladeFlex.reset();g.spring.reset();}
        float authoredHiltSpan=0.f;
        if(relicModel && relicModel->flexStartM())
            authoredHiltSpan=*relicModel->flexStartM();
        if(isPolearmWeapon && !contacts.at("supportGrip").is_null()){
            const float supportAlong=-vec(contacts.at("supportGrip")).z;
            authoredHiltSpan=std::max(authoredHiltSpan,supportAlong+.01f);
        }
        g.bladeFlex.step(dt,rigidMounted,flexAnchorLocal,mass,springBodyDelta,
                         std::clamp(compliance*.92f,.65f,2.2f),needsBrace && secondary.has_value(),
                         authoredHiltSpan,
                         isPolearmWeapon?std::optional<Vec3>{Vec3{0.f,0.f,-1.f}}:std::nullopt);
        auto swing=g.spring.step(dt,mounted,strikeLocal,mass,
                                 secondary,springBodyDelta,dungeon?nullptr:&room,needsBrace,compliance,thrustable);
        // Hilt & 2H support span stay rigidly locked to tracked VR grips while the distal blade bends with inertia!
        g.displayed=g.bladeFlex.rigidPose;
        const Vec3 flexedStrike=g.bladeFlex.point(strikeLocal);
        const Vec3 prevStrikeShift=swing.to-swing.from;
        swing.to=flexedStrike;
        swing.from=flexedStrike-prevStrikeShift;
        const auto& segment=contacts.at("guardSegment");
        const BladeGuard blade{g.bladeFlex.point(vec(segment[0])),g.bladeFlex.point(vec(segment[1])),flexedStrike};
        // A spring reinitialisation reports a stationary tip. Start a new
        // sample there so a tracking jump cannot parry across the room.
        g.previousBlade=g.blade && swing.tracked?*g.blade:blade;
        g.blade=blade;
        const Vec3 handPos=hands[h]->p;
        const float faceRad=face.at("radius").get<float>();
        const Vec3 bladeBase=g.bladeFlex.point(bladeHeadLocal);
        const Vec3 bladeTipNow=g.bladeFlex.point(bladeTipLocal);
        const Vec3 bladeCrownNow=isHookedScythe?g.bladeFlex.point(flexAnchorLocal):bladeTipNow;
        const Vec3 bladeMidNow=isHookedScythe?((bladeCrownNow+bladeTipNow)*.5f):((bladeBase+bladeTipNow)*.5f);
        const Vec3 bladeTipPrev=(swing.tracked && g.prevBladeTip)
            ?(*g.prevBladeTip+springBodyDelta)
            :(swing.tracked?(swing.from+(bladeTipNow-swing.to)):bladeTipNow);
        const Vec3 bladeBasePrev=(swing.tracked && g.prevBladeBase)
            ?(*g.prevBladeBase+springBodyDelta)
            :bladeBase;
        const Vec3 bladeMidPrev=(bladeBasePrev+bladeTipPrev)*.5f;
        g.prevBladeTip=bladeTipNow;
        g.prevBladeBase=bladeBase;
        const Vec3 tipDelta=bladeTipNow-bladeTipPrev;
        const Vec3 midDelta=bladeMidNow-bladeMidPrev;
        const float tipMoveLen=length(tipDelta);
        const float midMoveLen=length(midDelta);
        const float tipSpeedNow=(dt>1e-4f && swing.tracked)?(tipMoveLen/dt):0.f;
        const float midSpeedNow=(dt>1e-4f && swing.tracked)?(midMoveLen/dt):0.f;
        const float rigidTipSpeed=(dt>1e-4f && swing.tracked && wasFlexReady)?(rigidTipMove/dt):0.f;
        // Direct physical VR slash/thrust qualification for surgical combat:
        // requires genuine tracked hand/rigid-blade motion (so residual blade-tip flex ring-down
        // on a stationary hand NEVER deals phantom damage) while rejecting single-frame teleports!
        const bool trackingJump=(tipMoveLen>.35f || midMoveLen>.28f || rigidTipMove>.35f);
        if(surgicalEnabled && (trackingJump || rigidTipSpeed<.45f))swing.active=false;
        const bool physicalSurgicalSwing=surgicalEnabled && ready && swing.tracked && !trackingJump &&
            g.cooldown<=0.f && rigidTipSpeed>=.52f && (tipSpeedNow>=.78f || midSpeedNow>=.58f) &&
            (tipMoveLen>=.009f || midMoveLen>=.007f);
        // Track sustained deliberate high-speed swing arc travel for optional whoosh cue
        // (NEVER triggered by subtle/idle hand motion, walking bob, or wrist drift!).
        if(ready && swing.tracked && dt>0.f && tipSpeedNow>=2.10f){
            g.whooshTravel+=tipMoveLen;
        }else if(!swing.tracked || tipSpeedNow<1.35f){
            g.whooshTravel=0.f;
        }
        if(needsBrace && secondary && swing.tracked){
            const auto trackingRotation=dungeon?trackedWorld(Pose{}).q:iron::Quaternion{};
            const bool sweep=g.spin.step(dt,mounted.p,secondary->second,motion.head,torsoYaw,reach,trackingRotation,iron::Quaternion{});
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
                            flash(false,hit.opened?"stagger_break":"intercept_spark",position,position-center,
                                  {g.spring.strokeSpeed(),strike.at("power"),g.spring.strokeSeconds()});
                            if(hit.opened && &foe==target.get()){
                                counterWeapon=player.weapon(h);mark=0;
                                if(dungeon)dungeon->attack.interrupt();
                            }
                        }
                    };
                    if(hasTarget())pressure(*target,targetCenter());
                    if(dungeon && dungeon->partner && partnerTarget)pressure(*partnerTarget,*dungeon->partner+Vec3{0,1.f,0});
                    combat("weapons",player.weapon(h),"swing",mounted.p);
                }
                return;
            }
        }else g.spin={};
        // Clean 1H weapon throw-at-target detection (with boomerang/spectral return to hand):
        // triggers on any fast forward throw while holding grip, even if blade edge angle is neutral.
        if(!needsBrace && g.pressed && g.throwArmed && dt>0.f){
            const float throwSpeed=length(swing.to-swing.from)/dt;
            if(throwSpeed>=2.0f && length(swing.to-swing.from)>=.025f){
                throwBlade(h,id,vec(face.at("center")),balance.weapon(player.weapon(h)).at("actions").at("strike"),throwSpeed);
                return;
            }
        }
        // Any deliberate brisk physical blade sweep or poke shatters intact destructible floor decorations.
        if(ready && dt>0.f && !roomDecorations.empty()){
            const float tipSpeed=std::max(tipSpeedNow,length(swing.to-swing.from)/dt);
            if(swing.active || tipSpeed>=.85f){
                const float dPad=face.at("radius").get<float>()+.08f;
                const Vec3 dTip=g.bladeFlex.ready?g.bladeFlex.point(vec(face.at("center"))*1.25f):g.spring.point(vec(face.at("center"))*1.25f);
                const Vec3 dBase=hands[h]->p;
                auto decorHit=hitRoomDecoration(swing.from,swing.to,dPad);
                if(!decorHit)decorHit=hitRoomDecoration(dBase,dTip,dPad);
                if(decorHit){
                    if(g.ticket){target->miss(g.ticket);g.ticket=0;}
                    shatterDecoration(*decorHit,dTip,swing.to-swing.from,h,id);
                    g.spring.strikeRecoil(swing.to-swing.from,false);
                    g.bladeFlex.strikeRecoil(swing.to-swing.from,false);
                    return;
                }
            }
        }
        g.cutting=ready && (swing.parrying || physicalSurgicalSwing || (swing.active && length(swing.to-swing.from)>.25f*dt));
        if(!ready || (!swing.active && !physicalSurgicalSwing)) {if(g.ticket)target->miss(g.ticket); g.ticket=0;return;}
        if(swing.started && !needsBrace && (g.pressed && g.throwArmed)){
            throwBlade(h,id,vec(face.at("center")),balance.weapon(player.weapon(h)).at("actions").at("strike"),
                       g.spring.strokeSpeed());
            return;
        }
        if(auto glass=hitGlass(swing.from,swing.to)){
            if(g.ticket){target->miss(g.ticket);g.ticket=0;}
            inv.abrade(id,1);shatterGlass(*glass);g.spring.strikeRecoil(swing.to-swing.from,true);return;
        }
        const bool canCounter=target->counterOpening();
        const float force=balance.weapon(player.weapon(h)).at("actions").at(canCounter?"counter":"strike").at("power").get<float>();
        const Vec3 rawMove=(swing.active && length(swing.to-swing.from)>1e-4f)
            ?(swing.to-swing.from)
            :(tipMoveLen>1e-4f?tipDelta:midDelta);
        const Vec3 swingDir=(swing.active && length(swing.direction)>.1f)
            ?swing.direction
            :iron::unit(rawMove,rotate(g.displayed.q,{0,0,-1}));
        const float effSpeed=std::max({g.spring.strokeSpeed(),tipSpeedNow,midSpeedNow});
        const AttackDynamics strokeFx{effSpeed,force*(1.f+.5f*swing.followThrough),std::max(g.spring.strokeSeconds(),.08f)};
        const bool hasLiveExtra=dungeon && std::any_of(extraEnemies.begin(),extraEnemies.end(),
            [](const ExtraEnemy& ex){return ex.foe && ex.foe->health()>0;});
        const bool hasLivePartner=dungeon && dungeon->inhabited && dungeon->partner && partnerTarget && partnerTarget->health()>0;
        const bool hasLiveVista=dungeon && std::any_of(vistaEnemies.begin(),vistaEnemies.end(),
            [](const VistaEnemy& ve){return !ve.dead && ve.hasVirtualLos && ve.foe && ve.foe->health()>0;});
        const bool hasSecondaryTarget=hasLiveExtra || hasLivePartner || hasLiveVista;
        const bool rearmSurgicalStroke=surgicalEnabled && !g.ticket &&
            (physicalSurgicalSwing || (dt>0.f && length(swing.to-swing.from)>=.35f*dt));
        if(swing.started || rearmSurgicalStroke) {
            if(g.ticket)target->miss(g.ticket);
            g.clip=canCounter?"counter":"strike";g.clipTime=0;
            g.ticket=target->begin(h,canCounter?"counter":"strike",Ammo::Plain,hasSecondaryTarget);
            if(!g.ticket && canCounter){
                g.clip="strike";
                g.ticket=target->begin(h,"strike",Ammo::Plain,hasSecondaryTarget);
            }
            // NEVER spawn mid-air impact/slash spark VFX on empty air swings — impact/blood VFX
            // trigger strictly on real enemy/destructible contact below!
            // Any swing whoosh audio requires deliberate high-speed swing velocity (>= 2.40 m/s)
            // + sustained arc travel (>= 0.26 m) + cooldown (0.42 s), never idle wrist drift or bob.
            if(swing.tracked && g.surgicalSlashSfxCooldown<=0.f && tipSpeedNow>=2.40f && g.whooshTravel>=.26f){
                combat("weapons",player.weapon(h),"swing",bladeTipNow,.82f,
                       rawMove.y<0 && -rawMove.y>std::hypot(rawMove.x,rawMove.z));
                g.surgicalSlashSfxCooldown=.42f;
                g.whooshTravel=0.f;
            }
        }
        // In classic mode a qualified ticket is required; in surgical mode never let a dead lead
        // enemy or expired counter mark drop physical blade strikes against swarm, partner, or lead targets.
        // Per-slot cooldowns (`g.slotHitCooldown[slot]`) enable true multi-target melee cleave!
        if(!g.ticket && !surgicalEnabled)return;
        if(!surgicalEnabled && g.cooldown>0.f)return;
        const bool exposed=canCounter && !counterWeapon.empty();
        const auto contact=exposed?counterCenter():targetCenter();
        // Full visual blade reach from hilt to distal tip (for polearms: exact 3D tag_head/tag_tip/crown reach).
        const float visualBladeReach=isPolearmWeapon
            ?(std::max({length(bladeTipNow-handPos),length(bladeBase-handPos),
                        isHookedScythe?length(bladeCrownNow-handPos):0.f})+faceRad)
            :(std::max({reach*tipFactor,length(bladeTipNow-handPos),.78f})+faceRad);
        const float zonePad=std::max(.15f,faceRad+.13f);
        auto cuts=[&](Vec3 point,float hull){
            const float radius=hull+faceRad;
            if(touches(point,bladeBase,bladeTipNow,radius))return true;
            if(isHookedScythe && (touches(point,bladeBase,bladeCrownNow,radius) ||
                                  touches(point,bladeCrownNow,bladeTipNow,radius)))return true;
            if(touches(point,bladeTipPrev,bladeTipNow,radius))return true;
            if(touches(point,bladeMidPrev,bladeMidNow,radius))return true;
            return swing.active && touches(point,swing.from,swing.to,radius);
        };
        auto meleeHasLos=[&](Vec3 pt,std::optional<Vec3> footOpt=std::nullopt){
            if(!dungeon)return true;
            const auto& rm=dungeon->layout.room();
            if(rm.lineOfSight(handPos,pt) || rm.lineOfSight(motion.head.p,pt) ||
               rm.lineOfSight(bladeTipNow,pt) || rm.lineOfSight(bladeMidNow,pt))return true;
            if(footOpt){
                const Vec3 midPt=*footOpt+Vec3{0.f,.85f,0.f};
                const Vec3 lowPt=*footOpt+Vec3{0.f,.45f,0.f};
                if(rm.lineOfSight(handPos,midPt) || rm.lineOfSight(motion.head.p,midPt) ||
                   rm.lineOfSight(bladeTipNow,midPt) || rm.lineOfSight(handPos,lowPt) ||
                   rm.lineOfSight(bladeTipNow,lowPt))return true;
            }
            // Never let minor doorway jamb/corner grazes block point-blank melee strikes in the same room!
            const float ptDist=std::hypot(pt.x-handPos.x,pt.z-handPos.z);
            if(ptDist<=1.35f && (rm.traversableFraction(motion.head.p,pt)>=.65f ||
                                 rm.traversableFraction(handPos,pt)>=.65f))return true;
            return false;
        };
        struct BladeHitResult {
            surgical::MeleeReachCheck check{};
            Vec3 segA{},segB{};
        };
        auto testBladeHit=[&](const surgical::AnatomyState& st,float bodyRad)->BladeHitResult{
            const float swarmReachBonus=(!st.isWallOrCeilingCrawling() && (st.is_swarmer || st.height_m<=1.55f))?.14f:0.f;
            const float effReach=visualBladeReach+swarmReachBonus+(st.isWallOrCeilingCrawling()?st.height_m*.65f:0.f);
            const float effBodyRad=(!st.isWallOrCeilingCrawling() && (st.is_swarmer || st.height_m<=1.55f))
                ?std::max(bodyRad,.44f):bodyRad;
            BladeHitResult out{};
            auto consider=[&](Vec3 a,Vec3 b){
                const auto r=surgical::SurgicalEncounter::checkMeleeReach(
                    st,a,b,handPos,effReach,effBodyRad,zonePad);
                if(r.inReach && (!out.check.inReach || r.closestDistM<out.check.closestDistM)){
                    out.check=r;
                    out.segA=a;
                    out.segB=b;
                }
            };
            consider(bladeBase,bladeTipNow);
            if(isHookedScythe){
                consider(bladeBase,bladeCrownNow);
                consider(bladeCrownNow,bladeTipNow);
            }
            consider(bladeTipPrev,bladeTipNow);
            consider(bladeMidPrev,bladeMidNow);
            if(swing.active)consider(swing.from,swing.to);
            if(!out.check.inReach && st.isWallOrCeilingCrawling()){
                const auto orient=st.orientation();
                for(size_t zi=0;zi<static_cast<size_t>(surgical::HitZone::Count);++zi){
                    const auto z=static_cast<surgical::HitZone>(zi);
                    if(cuts(st.zoneWorldPos(z),st.zoneWorldRadius(z)+.10f)){
                        out.check.inReach=true;out.check.closestZone=z;
                        out.segA=bladeBase;out.segB=bladeTipNow;break;
                    }
                }
                if(!out.check.inReach){
                    for(float frac:{.25f,.50f,.75f}){
                        const Vec3 tp=st.foot+iron::rotate(orient,Vec3{0.f,st.height_m*frac,0.f});
                        if(cuts(tp,effBodyRad+.10f)){
                            out.check.inReach=true;
                            out.segA=bladeBase;out.segB=bladeTipNow;break;
                        }
                    }
                }
            }
            return out;
        };
        const Vec3 cutStart=length(rawMove)>1e-4f?(bladeTipNow-rawMove):(bladeTipNow-swingDir*.12f);
        const Vec3 cutEnd=bladeTipNow;
        // Sword & Polearm Cutting-Edge Slash & Point-Stab / Hook-Pierce Only Damage:
        // Require either a sharp-edge slash (swing motion aligned with the blade's authored
        // cutting edge normal) OR an aligned point stab / hook pierce into tag_tip!
        // Flat-of-blade slaps (±X) and dull back-of-single-edge strikes (+Y) produce a dull
        // metallic deflection clank with zero cut/damage.
        int swordStrikeKind=1; // 1=edge_slash, 2=point_stab, 3=flat_deflect
        bool swordStrikeIsPointStab=false;
        bool isSwordWeapon=false;
        if(relicModel && (relicModel->isSword() || relicModel->isPolearm())){
            isSwordWeapon=true;
            // Use live tracked rigidMounted.q (equals mounted.q for 1H swords and includes
            // 2H brace alignment for polearms) so rapid turns never suffer spring-lag rejects!
            const auto bladeQ=rigidMounted.q;
            const Vec3 tipAxisW=iron::unit(rotate(bladeQ,relicModel->tipStabDirNative()),rotate(bladeQ,{0,0,-1}));
            const Vec3 edgeAxisW=iron::unit(rotate(bladeQ,relicModel->edgeDirNative()),rotate(bladeQ,{0,-1,0}));
            const Vec3 flatAxisW=iron::unit(rotate(bladeQ,relicModel->bladeFlatNormalNative()),rotate(bladeQ,{1,0,0}));
            const Vec3 shaftAxisW=iron::unit(rotate(bladeQ,{0,0,-1}),{0,0,-1});
            // Always classify edge/tip alignment from the player's rigid tracked blade-tip
            // motion (rigidTipNow - rigidTipPrev) so elastic flex rebound from strikeRecoil
            // after a rejected flat/back-of-spine slap can NEVER invert into a false edge hit!
            const Vec3 rigidTipDelta=rigidTipNow-rigidTipPrev;
            const Vec3 gateMove=(wasFlexReady && length(rigidTipDelta)>0.004f)?rigidTipDelta:rawMove;
            const Vec3 vDir=iron::unit(gateMove,swingDir);
            const auto cls=surgical::classifyBladeStrike(
                vDir,edgeAxisW,tipAxisW,flatAxisW,shaftAxisW,
                relicModel->doubleEdged(),isHookedScythe);
            swordStrikeKind=static_cast<int>(cls.kind);
            swordStrikeIsPointStab=cls.isPointStab;
        }
        auto deflectFlatSlap=[&](Vec3 hitPos){
            // Never lock out real sharp-edge slashes or point stabs on g.cooldown / slotHitCooldown:
            // pulling a single-edged sabre backward to wind up near an enemy must never swallow
            // the immediately following forward sharp-edge slash! Rate-limit clank/spark FX via
            // dedicated flatSlapCooldown while still dealing 0 damage & 0 severing.
            lastMeleeStrikeKindValue=3;
            if(g.flatSlapCooldown<=0.f){
                g.flatSlapCooldown=.22f;
                g.spring.strikeRecoil(rawMove,true);
                g.bladeFlex.strikeRecoil(rawMove,true);
                flash(false,"intercept_spark",hitPos,swingDir);
                emit(sfx::combat("contact_parry_steel"),hitPos,.45f,SoundPriority::Normal);
                hint("FLAT SLAP  USE EDGE OR POINT");
            }
            if(g.ticket){target->miss(g.ticket);g.ticket=0;}
        };
        // True Multi-Target Melee Cleave against ALL overlapping combatants (swarmers, pursuers,
        // ambushers, paired partner slot 1, lead slot 0, and visible vista foes) using per-enemy
        // hit cooldowns so ONE wide slash cleaves cleanly through overlapping swarmers!
        bool cleavedAny=false;
        if(dungeon){
            if(surgicalEnabled)syncSurgicalSlots();
            for(size_t ei=0;ei<extraEnemies.size();++ei){
                const int slot=2+int(ei);
                if(surgicalEnabled && g.slotHitCooldown[size_t(slot)]>0.f)continue;
                auto& ex=extraEnemies[ei];
                if(!ex.foe || ex.foe->health()<=0)continue;
                const auto* st=surgicalEnabled?surgicalEncounter.slotState(slot):&ex.anatomy;
                const auto& poseAnat=(st && st->alive())?*st:ex.anatomy;
                const Vec3 exCenter=poseAnat.foot+iron::rotate(poseAnat.orientation(),Vec3{0.f,ex.height*.52f,0.f});
                const float exBodyRad=ex.isSwarm?std::clamp(std::max(ex.radius,.44f),.44f,.88f):std::clamp(ex.radius,.34f,.88f);
                BladeHitResult exHit{};
                bool hitEx=false;
                if(st && st->alive()){
                    exHit=testBladeHit(*st,exBodyRad);
                    hitEx=exHit.check.inReach;
                }else{
                    hitEx=length(exCenter-handPos)<=visualBladeReach+exBodyRad+.28f &&
                          cuts(exCenter,exBodyRad+.14f);
                    exHit.segA=bladeBase;exHit.segB=bladeTipNow;
                }
                if(!hitEx || !meleeHasLos(exCenter,ex.foot))continue;
                if(isSwordWeapon && swordStrikeKind==3){
                    deflectFlatSlap(exCenter);
                    return;
                }
                if(isSwordWeapon)lastMeleeStrikeKindValue=swordStrikeKind;
                g.slotHitCooldown[size_t(slot)]=surgicalEnabled?.24f:.16f;
                const bool thrust=isSwordWeapon?swordStrikeIsPointStab:(iron::dot(swingDir,iron::unit(exCenter-motion.head.p,{0,0,-1}))>.65f);
                bool severedEx=false;
                if(surgicalEnabled){
                    const float exHpDmg=ex.isSwarm?std::clamp(force*1.35f,17.f,24.f):std::clamp(force*1.05f,10.f,18.f);
                    const float exSeverDmg=ex.isSwarm?std::clamp(force*1.40f,20.f,28.f):std::clamp(force*1.20f,18.f,26.f);
                    const auto sres=applySurgicalStrike(slot,player.weapon(h),false,thrust,exHit.segA,exHit.segB,
                                        rotate(g.displayed.q,{0,0,-1}),rotate(g.displayed.q,{0,1,0}),
                                        std::nullopt,exHpDmg,exSeverDmg,*ex.foe,swingDir);
                    severedEx=sres.triggeredSever || sres.triggeredRupture;
                }else{
                    if(ex.anatomy.isWallOrCeilingCrawling()){
                        const float fy=dungeon->layout.room().height(ex.foot.x,ex.foot.z);
                        ex.anatomy.triggerCrawlFall(fy);
                        ex.foot.y=fy;
                        foley("land",ex.foot,.95f,SoundPriority::Foreground);
                        hint("CRAWLER DISLODGED!");
                    }
                    ex.foe->restoreHealth(std::max(0,ex.foe->health()-int(std::max(12.f,force*2.f))));
                    if(ex.foe->health()<=0){
                        if(ex.isMimic && dungeon){
                            if(dungeon->mimic.defeated.insert(ex.mimicKey).second){
                                dungeon->mimic.health[ex.mimicKey]=0;
                                emit(sfx::enemy("mimic_defeat"),ex.foot+Vec3{0,.5f,0},.95f,SoundPriority::Foreground);
                                resolveChest(ex.mimicSecond);
                            }
                        }else{
                            if(ex.isPursuer && ex.originKey>=0)dungeon->cleared.insert(ex.originKey);
                            tryDropGroupLoot(ex.groupKey,ex.foot);
                        }
                    }
                }
                if(!cleavedAny){
                    inv.abrade(id,1);
                    g.spring.strikeRecoil(rawMove,false);
                }
                cleavedAny=true;
                flash(!severedEx,severedEx?"weakpoint_hit":"player_blunt",exCenter,swingDir,strokeFx);
                rupture(exCenter,swingDir,ex.foot.y,ex.foe->health()<=0?3:1);
                combat("weapons",player.weapon(h),severedEx?"weakpoint":"hit",exCenter,.95f);
                combat("enemies",dungeon->actorId(),ex.foe->health()<=0?"death":"stagger",exCenter,.75f,false,ex.id);
                if(!surgicalEnabled){g.ticket=0;g.cooldown=std::max(g.cooldown,.16f);return;}
            }
            if(dungeon->inhabited && dungeon->partner && partnerTarget && partnerTarget->health()>0 &&
               (!surgicalEnabled || g.slotHitCooldown[1]<=0.f)){
                const float ph=enemyHeightFor(dungeon->residentKey(true),0,1.80f);
                const float pRad=std::clamp(enemyHorizontalRadius(psxEnemy(dungeon->residentKey(true)),ph)*.82f,.34f,.88f);
                const Vec3 pCenter=*dungeon->partner+Vec3{0.f,ph*.52f,0.f};
                const auto* pst=surgicalEnabled?surgicalEncounter.slotState(1):nullptr;
                BladeHitResult pHit{};
                bool hitPartner=false;
                if(pst && pst->alive()){
                    pHit=testBladeHit(*pst,pRad);
                    hitPartner=pHit.check.inReach;
                }else{
                    hitPartner=std::hypot(pCenter.x-handPos.x,pCenter.z-handPos.z)<=visualBladeReach+pRad+.18f &&
                               cuts(pCenter,pRad+.12f);
                    pHit.segA=bladeBase;pHit.segB=bladeTipNow;
                }
                if(hitPartner && meleeHasLos(pCenter,*dungeon->partner)){
                    if(isSwordWeapon && swordStrikeKind==3){
                        deflectFlatSlap(pCenter);
                        return;
                    }
                    if(isSwordWeapon)lastMeleeStrikeKindValue=swordStrikeKind;
                    g.slotHitCooldown[1]=surgicalEnabled?.24f:.16f;
                    const bool thrust=isSwordWeapon?swordStrikeIsPointStab:(iron::dot(swingDir,iron::unit(pCenter-motion.head.p,{0,0,-1}))>.65f);
                    bool severedP=false;
                    if(surgicalEnabled){
                        const float pHpDmg=std::clamp(force*1.25f,12.f,22.f);
                        const float pSeverDmg=std::clamp(force*1.55f,22.f,34.f);
                        const auto sres=applySurgicalStrike(1,player.weapon(h),false,thrust,pHit.segA,pHit.segB,
                                            rotate(g.displayed.q,{0,0,-1}),rotate(g.displayed.q,{0,1,0}),
                                            std::nullopt,pHpDmg,pSeverDmg,*partnerTarget,swingDir);
                        severedP=sres.triggeredSever || sres.triggeredRupture;
                    }else{
                        partnerTarget->restoreHealth(std::max(0,partnerTarget->health()-int(std::max(12.f,force*2.f))));
                        rememberWound(true);
                        if(partnerTarget->health()<=0)dropResidentLoot(true);
                    }
                    if(!cleavedAny){
                        inv.abrade(id,1);
                        g.spring.strikeRecoil(rawMove,false);
                    }
                    cleavedAny=true;
                    flash(!severedP,severedP?"weakpoint_hit":"player_blunt",pCenter,swingDir,strokeFx);
                    rupture(pCenter,swingDir,dungeon->partner->y,partnerTarget->health()<=0?3:1);
                    combat("weapons",player.weapon(h),severedP?"weakpoint":"hit",pCenter,.95f);
                    combat("enemies",dungeon->actorId(true),partnerTarget->health()<=0?"death":"stagger",pCenter,.75f,false,
                           psxEnemyId(dungeon->residentKey(true)));
                    if(!surgicalEnabled){g.ticket=0;g.cooldown=std::max(g.cooldown,.16f);return;}
                }
            }
            if(g.vistaHitCooldown<=0.f){
                for(auto& ve:vistaEnemies){
                    if(ve.dead || !ve.hasVirtualLos || !ve.foe || ve.foe->health()<=0)continue;
                    const Vec3 veCenter=ve.worldFoot+Vec3{0.f,ve.height*.52f,0.f};
                    const float veRad=std::clamp(ve.radius,.34f,.88f);
                    if(std::hypot(veCenter.x-handPos.x,veCenter.z-handPos.z)>visualBladeReach+veRad+.18f)continue;
                    if(!cuts(veCenter,veRad+.12f))continue;
                    if(isSwordWeapon && swordStrikeKind==3){
                        deflectFlatSlap(veCenter);
                        return;
                    }
                    if(isSwordWeapon)lastMeleeStrikeKindValue=swordStrikeKind;
                    g.vistaHitCooldown=.18f;
                    hitVistaEnemy(ve,player.weapon(h),false,veCenter,swingDir,Ammo::Plain,
                                  int(std::max(14.f,force*2.2f)));
                    if(!cleavedAny){
                        inv.abrade(id,1);
                        g.spring.strikeRecoil(rawMove,false);
                    }
                    cleavedAny=true;
                    combat("weapons",player.weapon(h),"hit",veCenter,.95f);
                    if(!surgicalEnabled){g.ticket=0;g.cooldown=std::max(g.cooldown,.16f);return;}
                    break;
                }
            }
        }
        if(surgicalEnabled && g.slotHitCooldown[0]>0.f){
            if(cleavedAny)g.ticket=0;
            return;
        }
        const auto* st0Preview=surgicalEnabled?surgicalEncounter.slotState(0):nullptr;
        const bool leadCrawling=st0Preview && st0Preview->alive() && st0Preview->isWallOrCeilingCrawling();
        const bool bossTarget=(dungeon && floorBoss.active && !floorBoss.defeated);
        // Allow player melee swings to chip/shatter destructible boss arena cover!
        if(dungeon && !arenaCovers.empty() && g.cooldown<=0.f){
            if(const auto covHit=hitArenaCover(bladeBase,bladeTipNow,.08f)){
                damageArenaCover(covHit->index,std::clamp(force*1.45f,18.f,34.f),covHit->point,swingDir,h,id);
                g.cooldown=std::max(g.cooldown,.18f);
                g.spring.strikeRecoil(rawMove,false);
            }
        }
        const Vec3 leadFoot=bossTarget?floorBoss.foot:(dungeon?dungeon->denizen:practiceBase);
        if(!hasTarget() || (dungeon && !meleeHasLos(targetCenter(),leadFoot) &&
           !(leadCrawling && meleeHasLos(leadFoot+Vec3{0.f,.85f,0.f},leadFoot)))){
            if(cleavedAny)g.ticket=0;
            return;
        }
        const float enemyBodyRadius=bossTarget
            ?std::clamp(floorBoss.radius,.62f,1.25f)
            :(dungeon
                ?std::clamp(enemyHorizontalRadius(psxEnemy(dungeon->residentKey()),
                    enemyHeightFor(dungeon->residentKey(),0,dungeon->enemyHeight))*.82f,.34f,.88f)
                :.38f);
        const float enemyHorizDist=dungeon
            ?std::min(std::hypot(targetCenter().x-handPos.x,targetCenter().z-handPos.z),
                      std::hypot(leadFoot.x-handPos.x,leadFoot.z-handPos.z))
            :std::hypot(targetCenter().x-handPos.x,targetCenter().z-handPos.z);
        const bool inMeleeReach=
            (enemyHorizDist<=visualBladeReach+enemyBodyRadius+(leadCrawling?.45f:.18f)) ||
            (leadCrawling && length(targetCenter()-handPos)<=visualBladeReach+enemyBodyRadius+.35f);
        const auto towardTarget=iron::unit(targetCenter()-motion.head.p,{0,0,-1});
        BladeHitResult leadHit{};
        bool surgicalZoneContact=false;
        if(surgicalEnabled && inMeleeReach){
            syncSurgicalSlots();
            if(const auto* st=surgicalEncounter.slotState(0); st && st->alive()){
                leadHit=testBladeHit(*st,enemyBodyRadius);
                surgicalZoneContact=leadHit.check.inReach;
            }
        }
        const bool onBody=surgicalEnabled
            ?(inMeleeReach && surgicalZoneContact)
            :(inMeleeReach && (cuts(targetCenter(),.33f) ||
                (dungeon && std::string_view(dungeon->actorId())=="bridle_hound" && cuts(weakpointCenter(),.23f))));
        const bool matched=inMeleeReach && exposed && cuts(contact,.205f) &&
            iron::dot(swingDir,counterDirection())>=std::cos(iron::pi/180*rules.at("counterMarkToleranceDeg").get<float>());
        if(onBody || matched){
            if(isSwordWeapon && swordStrikeKind==3){
                deflectFlatSlap(contact);
                return;
            }
            if(isSwordWeapon)lastMeleeStrikeKindValue=swordStrikeKind;
            if(!g.ticket && surgicalEnabled && target->health()>0){
                g.ticket=target->begin(h,canCounter?"counter":"strike",Ammo::Plain,hasSecondaryTarget);
                if(!g.ticket && canCounter)g.ticket=target->begin(h,"strike",Ammo::Plain,hasSecondaryTarget);
            }
            const int preHitLeadHp=target->health();
            auto result=g.ticket?target->hit(g.ticket,matched,onBody,swing.followThrough):HitResult{};g.ticket=0;
            const bool thrust=isSwordWeapon?swordStrikeIsPointStab:(iron::dot(swingDir,towardTarget)>.65f);
            if(surgicalEnabled && (result.guardLoss || result.healthLoss || surgicalZoneContact)){
                // Avoid double-dipping raw Encounter HP loss on top of surgical HP damage!
                if(preHitLeadHp>0 && target->health()<preHitLeadHp)
                    target->restoreHealth(preHitLeadHp);
                const bool leadSwarm=isLeadSwarmer();
                g.slotHitCooldown[0]=std::max(g.slotHitCooldown[0],leadSwarm?.22f:.28f);
                const float hpDmg=leadSwarm?std::clamp(force*1.35f,17.f,24.f):std::clamp(force*1.05f,10.f,18.f);
                const float severDmg=leadSwarm?std::clamp(force*1.40f,20.f,28.f):std::clamp(force*1.20f,18.f,26.f);
                const Vec3 segA=surgicalZoneContact?leadHit.segA:cutStart;
                const Vec3 segB=surgicalZoneContact?leadHit.segB:cutEnd;
                const auto sres=applySurgicalStrike(
                    0,player.weapon(h),false,thrust,segA,segB,
                    rotate(g.displayed.q,{0,0,-1}),rotate(g.displayed.q,{0,1,0}),
                    std::nullopt,hpDmg,severDmg,*target,swingDir);
                if(sres.hpDamage>0.f || sres.severDamage>0.f || sres.triggeredSever || sres.triggeredRupture || sres.enemyKilled){
                    result.healthLoss=std::max(result.healthLoss,std::max(1,int(std::lround(sres.hpDamage))));
                }
            }
            if(result.guardLoss || result.healthLoss){
                if(!cleavedAny){
                    inv.abrade(id,result.guardLoss?2:1);
                    g.spring.strikeRecoil(rawMove,result.guardLoss>0);
                }
            }
            // The collision target is inside the resident. Emit on the body surface
            // facing the incoming cut so the opaque torso cannot bury the sparks.
            const auto surface=exposed?targetCenter()-counterPlane().forward*.20f:contact+iron::unit(cutStart-contact,counterPlane().forward*(-1.f))*.33f;
            if(result.guardLoss && !result.opened)flash(false,"intercept_spark",surface,swingDir,strokeFx);
            if(result.opened){counterWeapon=player.weapon(h);mark=0;}
            if(result.healthLoss && exposed){++mark;if(dungeon){dungeon->yieldAttackTurn=true;dungeon->answeredCounter=true;}}
            impact(player.weapon(h),surface,result,false,strokeFx);
            if(matched && result.healthLoss){
                flash(true,"player_counter",contact,swingDir,strokeFx);
                combat("weapons",player.weapon(h),"counter",contact,.72f);
            }
        }
    }
    bool needleArmed=true;
    void resetCrossing(){needleArmed=true;}

    Pose trackedWorld(Pose stage)const{
        if(dungeon){
            Pose worldPose=dungeon->layout.world(stage);
            worldPose.p.y+=jumpVault.liftY+verticalDrop.cameraOffsetY();
            return worldPose;
        }
        if(city)return city->layout().stagePoseToWorld(stage);
        return stage;
    }
    void endCombatMotion(){
        if(!surgicalEncounterLive)return;
        const int heldBook=bookHand>=0 && hands[bookHand]?bookHand:-1;
        const bool allDefeated=!anyLivingCombatant();
        surgicalEncounterLive=false;
        if(allDefeated)triggerCorpseEvaporation();
        for(auto& bolt:bolts)target->miss(bolt.ticket);
        bolts.clear();
        if(dungeon)dungeon->attack.interrupt();
        releaseMeleeToken(0,false);
        releaseRangedToken(0,false);
        interrupt();
        if(heldBook>=0)bookHand=heldBook;
    }
    float dungeonHipHeight=1.66f;
    Vec3 bodyDelta{},previousStageHead{};
    void step(float dt,Pose head,std::array<hands::Input,2> input,bool menu) {
        if (!std::isfinite(dt)||dt<0||dt>.15f){interrupt();dt=0;}
        if(!menu)menuReady=true;
        if(hubLoop.enabled && dungeon && !player.champion.alive()){
            if(!deathScreen.active){
                beginDungeonDeathScreen();
            }else{
                deathScreen.elapsed+=dt;
                const bool f0=input[0].trigger>.55f;
                const bool f1=input[1].trigger>.55f;
                if(deathScreen.elapsed>=0.65f && !f0 && !f1)deathScreen.earlyConfirmArmed=true;
                const bool earlyConfirm=deathScreen.earlyConfirmArmed && (f0 || f1);
                if(deathScreen.elapsed>=deathScreen.duration || earlyConfirm){
                    handleDungeonDeathToCity();
                }
            }
        }
        const bool dead=dungeon && !player.champion.alive() && !deathScreen.active;
        const bool pressedMenu=menuReady && menu && !menuHeld;
        const bool openedMenu=dead?(!deathMenu || pressedMenu):(!paused && pressedMenu && !deathScreen.active);
        if(dead){
            runeCaster.reset();deathMenu=true;paused=true;
        }else if(pressedMenu && !deathScreen.active){
            paused=!paused;sounds.clear();interrupt();if(dungeon)dungeon->attack.interrupt();
        }
        menuHeld=menu;
        bool changed=false;
        const int healthAtStart=player.champion.health.current;
        const bool living=player.champion.alive();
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
            if(surgicalEncounterLive && (!living || !anyLivingCombatant() || retreatPressed)){
                if(retreatPressed)retreatedRoom=dungeon->layout.index();
                if(!surgicalEnabled)dungeon->layout.resumeWalking(head.p);
                endCombatMotion();returned=true;
            }
            const int oldRoom=dungeon->builtRoom;
            // Capture old-room coordinates, resident keys, and species BEFORE dungeon->layout.step()
            // mutates layout to the destination room (prevents pursuer despawning & wrong-room warping!).
            struct OldRoomSnapshot {
                int roomIndex=-1;
                Vec3 headWorld{};
                bool inhabited=false;
                bool awaitingApproach=false;
                bool mimicActive=false;
                bool combatWasActive=false;
                int leadKey=-1;
                std::string leadActorId;
                std::string leadPsxId;
                Vec3 leadFoot{};
                float leadYaw=0.f;
                bool hasPartner=false;
                int partnerKey=-1;
                std::string partnerActorId;
                std::string partnerPsxId;
                Vec3 partnerFoot{};
                float partnerYaw=0.f;
            };
            OldRoomSnapshot oldSnap{};
            if(oldRoom>=0 && dungeon->layout.index()==oldRoom){
                oldSnap.roomIndex=oldRoom;
                oldSnap.headWorld=dungeon->layout.world(trackedHead);
                oldSnap.inhabited=dungeon->inhabited;
                oldSnap.awaitingApproach=dungeon->awaitingApproach;
                oldSnap.mimicActive=(dungeon->mimic.active>=0);
                oldSnap.combatWasActive=surgicalEncounterLive;
                oldSnap.leadKey=dungeon->residentKey(false);
                oldSnap.leadActorId=dungeon->actorId(false);
                oldSnap.leadPsxId=psxEnemyId(oldSnap.leadKey,0);
                oldSnap.leadFoot=dungeon->denizen;
                oldSnap.leadYaw=dungeon->enemyYaw;
                oldSnap.hasPartner=bool(dungeon->partner);
                if(oldSnap.hasPartner){
                    oldSnap.partnerKey=dungeon->residentKey(true);
                    oldSnap.partnerActorId=dungeon->actorId(true);
                    oldSnap.partnerPsxId=psxEnemyId(oldSnap.partnerKey,0);
                    oldSnap.partnerFoot=*dungeon->partner;
                    oldSnap.partnerYaw=dungeon->partnerYaw;
                }
            }
            const bool wasComplete=dungeon->layout.complete();
            const auto* previousCar=dungeon->layout.carrier();
            const bool wasMoving=previousCar && previousCar->moving;
            const auto wasGripping=dungeon->layout.room().obstacle.kind==dungeon::BodyMove::Ladder
                ?freeLadder.gripping:dungeon->layout.traversal().gripping;
            auto traversalHands=input;
            // A sack set down behind the player must not disable climbing
            // through the next passage. Nearby hands still operate its UI.
            const bool nearOpenPack=open && (packHand>=0 ||
                length(dungeon->layout.world(head.p)-pack.p)<.80f);
            for(int h=0;h<2;++h)
                if(nearOpenPack || packHand==h || bookHand==h || grip[h].bracing || inv.at(Place::Hand,h))traversalHands[h]={};
            const auto oldEye=dungeon->layout.world(previousStageHead);
            const bool allowRoomWalk=!surgicalEncounterLive || surgicalEnabled;
            // Player is completely free to disengage or navigate past enemies through open doorways at any time!
            const bool allowGateCrossing=!paused && living && !returned;
            const bool isLadderRoom=dungeon->layout.room().obstacle.kind==dungeon::BodyMove::Ladder;
            bool ladderMantled=false;
            float ladderFellM=0.f;
            if(isLadderRoom && allowRoomWalk && !paused && living && !returned){
                auto worldHands=traversalHands;
                for(auto& hand:worldHands){
                    if(hand.grip)hand.grip=dungeon->layout.world(*hand.grip);
                    for(auto& joint:hand.optical)
                        if(joint.positionValid)joint.pose.p=dungeon->layout.world(joint.pose.p);
                }
                const Vec3 feetWorld=dungeon->layout.world(head.p);
                if(freeLadder.step(dungeon->layout.index(),dungeon->layout.room(),
                                   feetWorld,dt,worldHands,ladderMantled,ladderFellM)){
                    dungeon->layout.restoreTraversal(freeLadder.farSide,freeLadder.lift);
                }
            }else if(!isLadderRoom){
                freeLadder.reset();
            }
            // Vertical elevator pull-chain / call-plate interaction + opposite-level auto-recall
            // so players can call or ride any floor's lift smoothly and never get stranded!
            if(const auto* carPre=dungeon->layout.carrier();carPre && !paused && living && !returned){
                const Vec3 feetWorld=dungeon->layout.world(head.p);
                // Never auto-recall while the player is standing on/boarding the elevator deck itself!
                const bool onDeck=carPre->contains(feetWorld,.08f);
                const bool playerUpper=carPre->upperLanding(feetWorld);
                if(!carPre->aboard && !carPre->moving && !onDeck){
                    const bool atOpposite=playerUpper?(carPre->progress<.05f):(carPre->progress>.95f);
                    const float distToShaft=std::hypot(feetWorld.x-carPre->center.x,feetWorld.z-carPre->center.z);
                    if(atOpposite && distToShaft<=std::max(2.6f,carPre->halfWidth+2.1f)){
                        dungeon->layout.callCarrier(playerUpper);
                    }
                    const Vec3 post=carPre->callPost(playerUpper);
                    for(int h=0;h<2;++h){
                        const auto& hand=traversalHands[h];
                        const auto& palm=hand.optical[hands::Palm];
                        const auto& thumb=hand.optical[hands::ThumbTip];
                        const auto& middle=hand.optical[hands::MiddleTip];
                        const bool optical=palm.positionValid && thumb.positionValid && middle.positionValid &&
                            hands::usablePosition(palm.pose.p) && hands::usablePosition(thumb.pose.p) && hands::usablePosition(middle.pose.p);
                        std::optional<Vec3> hp;
                        if(optical)hp=dungeon->layout.world(palm.pose.p);
                        else if(hand.grip && hands::usablePosition(hand.grip->p))hp=dungeon->layout.world(hand.grip->p);
                        const bool pullDown=optical
                            ?(iron::length(thumb.pose.p-middle.pose.p)<.034f)
                            :(hand.squeeze>.58f || hand.trigger>.58f);
                        const bool nearChain=hp && std::hypot(hp->x-post.x,hp->z-post.z)<.52f &&
                            hp->y>=post.y+.45f && hp->y<=post.y+1.85f;
                        if(nearChain && pullDown && !elevatorCallHeld[h]){
                            dungeon->layout.callCarrier(playerUpper);
                            foley("lift_start",post+Vec3{0,1.1f,0},.80f,SoundPriority::Normal);
                        }
                        elevatorCallHeld[h]=pullDown && nearChain;
                    }
                }else{
                    elevatorCallHeld={};
                }
            }else{
                elevatorCallHeld={};
            }
            if(allowRoomWalk)
                dungeon->layout.step(head.p,paused || !living || returned?0.f:dt,allowGateCrossing,
                                     isLadderRoom?std::array<hands::Input,2>{}:traversalHands);
            if(dungeon->returnToCityRequested()){
                dungeon->clearReturnToCityRequest();
                returnToCityFromDungeon(false);
                changed=true;
            }
            if(dungeon){
            const bool entered=dungeon->builtRoom!=dungeon->layout.index();
            if(entered && surgicalEnabled && surgicalEncounterLive){
                endCombatMotion();
            }
            if(ladderMantled && !paused){
                foley("step_stone_1",dungeon->layout.world(trackedHead),.80f,SoundPriority::Normal);
            }
            if(ladderFellM>=.35f && !paused){
                const float g=std::clamp(.72f+.10f*ladderFellM,.75f,1.f);
                foley("land",dungeon->layout.world(trackedHead),g,SoundPriority::Normal);
            }
            if(!surgicalEncounterLive && !entered && !paused && living && motionContinuous && dt>0 &&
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
                        scoreTrap=true;
                        hint("NEEDLES  CROSS ON BRASS");
                    }
                }
            }
            if(!surgicalEncounterLive && !entered && !paused && living && motionContinuous && dt>0 && length(trackedHead-previousStageHead)<.65f){
                if(const auto& hazard=dungeon->layout.room().hazard){
                    if(dungeon->layout.hazardHit()){
                        bool allowHit=true;
                        if(hazard->kind==dungeon::HazardKind::NarrowLedge){
                            // Walking safely aligned on the narrow wooden plank MUST NEVER deal damage
                            // or emit hurt/enemy audio regardless of normal VR walking speed!
                            const Vec3 eyeWorld=dungeon->layout.world(trackedHead);
                            const float plankSafeHalf=std::max(0.28f,std::min(hazard->halfWidth,0.36f));
                            if(std::abs(hazard->lateral(eyeWorld))<=plankSafeHalf){
                                allowHit=false;
                            }
                        }
                        if(allowHit){
                            const bool fire=hazard->kind==dungeon::HazardKind::FlameJets;
                            int absorbed=0;player.champion.takeHit(BodyPart::Legs,fire?DamageType::Fire:DamageType::Physical,
                                4,player.defence(BodyPart::Legs,fire?"fire":"physical"),&absorbed);
                            inv.abrade(inv.at(Place::Worn,int(BodyPart::Legs)),absorbed);
                            scoreTrap=true;
                            hint(fire?"FLAME JETS":"WATCH THE FLOOR");
                        }
                    }
                }
            }
            if((entered && oldRoom>=0 && dungeon::DungeonLayout::district(oldRoom)!=dungeon->layout.room().level) ||
               (!wasComplete && dungeon->layout.complete()))inv.expireIncense();
            struct PendingPursuer {
                int originKey=-1;
                int groupKey=-1;
                std::string id;
                std::string actorId;
                int hp=0;
                Vec3 oldFoot{};
                float oldYaw=0.f;
                surgical::AnatomyState anatomy{};
            };
            std::vector<PendingPursuer> pendingPursuers;
            if(entered && oldRoom>=0 && oldSnap.roomIndex==oldRoom){
                // Persist all active anatomy & wound state under OLD room's keys BEFORE refreshing
                // to the new room (never under the new room's residentKey!).
                saveCurrentAnatomy(oldSnap.roomIndex,oldSnap.leadKey,oldSnap.partnerKey);
                const Vec3 oldHeadWorld=oldSnap.headWorld;
                const int newRoomIdx=dungeon->layout.index();
                const bool crossingGravityOrFloor=dungeon::DungeonLayout::gravityGate(oldRoom,newRoomIdx) ||
                    dungeon::DungeonLayout::district(oldRoom)!=dungeon->layout.room().level ||
                    isSafeChamber(dungeon->layout.room());
                // Only genuinely engaged floor-bound enemies pursue across an ordinary doorway;
                // wall/ceiling crawlers NEVER teleport across rooms or leak across gravity shifts!
                auto considerPursuer=[&](int key,const std::string& psxId,const std::string& balanceActor,
                                         Encounter* foe,Vec3 foot,float yaw,
                                         const surgical::AnatomyState* anat,bool alreadyPursuing){
                    if(crossingGravityOrFloor || !foe || foe->health()<=0)return;
                    if(anat && anat->isWallOrCeilingCrawling())return;
                    const float dist=std::hypot(foot.x-oldHeadWorld.x,foot.z-oldHeadWorld.z);
                    const bool engaged=(foe->health()<foe->maximumHealth() && dist<=8.5f) ||
                        (anat && anat->isEngaged() && dist<=8.0f) ||
                        (oldSnap.combatWasActive && dist<=6.5f) ||
                        (alreadyPursuing && dist<=8.0f) ||
                        (!oldSnap.awaitingApproach && dist<=5.0f);
                    if(!engaged)return;
                    PendingPursuer p{};
                    p.originKey=key;
                    p.groupKey=DungeonRun::woundRoom(key);
                    p.id=psxId.empty()?balanceActor:psxId;
                    p.actorId=balanceActor.empty()?std::string("warden"):balanceActor;
                    p.hp=foe->health();
                    p.oldFoot=foot;
                    p.oldYaw=yaw;
                    if(anat)p.anatomy=*anat;
                    else{
                        auto it=savedAnatomy.find(key);
                        if(it!=savedAnatomy.end())p.anatomy=it->second;
                        else{
                            const float surgHp=surgicalEnabled
                                ?surgical::SurgicalEncounter::recommendedSurgicalHp(float(foe->maximumHealth()))
                                :float(foe->maximumHealth());
                            p.anatomy.reset(foot,yaw,surgHp,
                                            surgical::psxTargetHeightM(p.id),
                                            surgical::archetypeForEnemy(p.id,false));
                        }
                    }
                    p.anatomy.crawl_surface=surgical::CrawlSurface::Floor;
                    p.anatomy.crawl_roll_rad=0.f;
                    p.anatomy.crawl_elevation_m=0.f;
                    p.anatomy.markEngaged(8.f);
                    pendingPursuers.push_back(std::move(p));
                };
                if(!oldSnap.mimicActive && oldSnap.inhabited && target && target->health()>0){
                    considerPursuer(oldSnap.leadKey,oldSnap.leadPsxId,oldSnap.leadActorId,
                                    target.get(),oldSnap.leadFoot,oldSnap.leadYaw,
                                    surgicalEncounter.slotState(0),false);
                }
                if(oldSnap.inhabited && oldSnap.hasPartner && partnerTarget && partnerTarget->health()>0){
                    considerPursuer(oldSnap.partnerKey,oldSnap.partnerPsxId,oldSnap.partnerActorId,
                                    partnerTarget.get(),oldSnap.partnerFoot,oldSnap.partnerYaw,
                                    surgicalEncounter.slotState(1),false);
                }
                for(const auto& ex:extraEnemies){
                    if(ex.foe && ex.foe->health()>0){
                        const std::string exActor=(ex.asset=="assets/warden.glb")
                            ?std::string("warden")
                            :(ex.asset.starts_with("assets/enemies/") && ex.asset.ends_with(".glb")
                                ?ex.asset.substr(15,ex.asset.size()-19):oldSnap.leadActorId);
                        considerPursuer(ex.originKey,ex.id,exActor,ex.foe.get(),ex.foot,ex.yaw,&ex.anatomy,true);
                    }
                }
            }
            if(entered){
                resetCrossing();
                if(retreatedRoom!=dungeon->layout.index())retreatedRoom=-1;
            }
            // Preserve exact continuity if the newly entered room's residents were ALREADY visible
            // or aggroed through the open doorway vista so they NEVER teleport or disappear across the threshold!
            std::optional<Vec3> prevVistaLeadFoot;
            std::optional<Vec3> prevVistaPartnerFoot;
            if(entered && dungeon){
                const int dstRoom=dungeon->layout.index();
                for(const auto& ve:vistaEnemies){
                    if(ve.destinationRoom!=dstRoom || ve.dead || !ve.foe || ve.foe->health()<=0)continue;
                    if(!ve.hasVirtualLos && !ve.aggroed && !ve.pursuingToGate)continue;
                    if(!DungeonRun::secondResident(ve.originKey)){
                        if(!prevVistaLeadFoot)prevVistaLeadFoot=ve.adjFoot;
                    }else{
                        if(!prevVistaPartnerFoot)prevVistaPartnerFoot=ve.adjFoot;
                    }
                }
            }
            bool returnedToEngaged=false;
            changed=dungeon->refresh(art);
            if(changed){
                const bool liveArenaTransitionOnly=(!entered && floorBoss.active &&
                    (floorBoss.stageTransitionActive || dungeon->bossArenaStageTransition()<1.f));
                if(liveArenaTransitionOnly){
                    ++meshSerial;
                }else{
                // A restored slot can use different measured bounds. Return
                // loose objects to the new floor before offering grip targets.
                for(const auto& [id,item]:inv.items()){
                    if(item.location.place!=Place::Ground || !itemInCurrentDungeonRoom(id))continue;
                    if(stationRestedItems.contains(id) || chestLootIds.contains(id))continue;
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
                    if(oldRoom<0 || dungeon::DungeonLayout::district(oldRoom)!=dungeon->layout.room().level){
                        const int floor=dungeon->layout.room().level;
                        std::string title=dungeonStyleName(floor);
                        for(char& c:title)if(c>='a' && c<='z')c=char(c-'a'+'A');
                        hint("FLOOR "+std::to_string(floor+1)+"  "+title,true);
                    }
                    const auto& room=dungeon->layout.room();
                    if(room.needles)hint("NEEDLES  CROSS ON BRASS");
                    else if(room.escherFlight && (gravityVisual.cueRoom!=room.index || gravityVisual.cueTimer<=0.f))
                        hint("GRAVITY SHIFT  ASCEND THE WALL");
                    else if(dungeon->lightRoom()==-2)hint("SEALED CRYPT  LIGHT YOUR LAMP");
                    else if(room.platform)hint(room.platform->sideways?"FACE THE DOCK  STEP SIDEWAYS":"WALK FORWARD ON THE ROLLERS");
                    else switch(room.obstacle.kind){
                    case dungeon::BodyMove::Duck:hint("CROUCH UNDER THE ARCH");break;
                    case dungeon::BodyMove::Hop:if(!room.brokenWall)hint("HOP OVER THE SILL");break;
                    case dungeon::BodyMove::Ladder:hint("GRIP THE RUNGS WITH A FREE HAND");break;
                    default:break;
                    }
                    target=std::make_unique<Encounter>(player,dungeon->actorId());
                    partnerTarget.reset();
                    const bool enteringSafeRoom=isSafeChamber(dungeon->layout.room());
                    if(enteringSafeRoom){
                        // Hard invariant: starting / safe entrance rooms NEVER populate enemies!
                        dungeon->inhabited=false;
                        dungeon->awaitingSpawn=false;
                        dungeon->awaitingApproach=false;
                        dungeon->partner.reset();
                        pendingPursuers.clear();
                    }else if(dungeon->hasPair()){
                        partnerTarget=std::make_unique<Encounter>(player,dungeon->actorId(true));
                        if(auto i=dungeon->wounds.find(dungeon->residentKey(true));i!=dungeon->wounds.end())partnerTarget->restoreHealth(i->second.health);
                        else if(dungeon->cleared.contains(dungeon->residentKey(true)))partnerTarget->restoreHealth(0);
                    }
                    if(auto it=dungeon->wounds.find(dungeon->residentKey());it!=dungeon->wounds.end())
                        target->restoreHealth(it->second.health);
                    else if(dungeon->cleared.contains(dungeon->residentKey()))target->restoreHealth(0);
                    leadOrbitSign=1.f;
                    surgicalIdleApproachTimer=0.f;
                    cancelSwarmState(true);
                    surgicalEncounter.resetAll();
                    extraEnemies.clear();
                    vistaEnemies.clear();
                    vistaEnemiesRoom=-1;
                    enemyHazardCooldown.fill(0.f);
                    surgicalDotCarry.fill(0.f);
                    activeRangedShooterSlot=-1;
                    rangedTokenCooldown=0.f;
                    if(prevVistaLeadFoot && !enteringSafeRoom && dungeon->inhabited && target && target->health()>0){
                        dungeon->denizen=dungeon->layout.room().closest(*prevVistaLeadFoot);
                        dungeon->denizen.y=dungeon->layout.room().height(dungeon->denizen.x,dungeon->denizen.z);
                        dungeon->awaitingSpawn=false;
                    }
                    if(prevVistaPartnerFoot && !enteringSafeRoom && dungeon->inhabited && partnerTarget && partnerTarget->health()>0){
                        Vec3 pf=dungeon->layout.room().closest(*prevVistaPartnerFoot);
                        pf.y=dungeon->layout.room().height(pf.x,pf.z);
                        dungeon->partner=pf;
                    }
                    // Restore persisted surgical anatomy (severed limbs, HP, bleed) for the new room's residents,
                    // guarding so a living uncleared resident is NEVER accidentally zeroed by stale anatomy!
                    const int newLeadKey=dungeon->residentKey(false);
                    if(auto it=savedAnatomy.find(newLeadKey);it!=savedAnatomy.end()){
                        if(it->second.hp>0.f || dungeon->cleared.contains(newLeadKey) || (target && target->health()<=0)){
                            surgicalEncounter.restoreSlot(0,it->second,dungeon->denizen,dungeon->enemyYaw);
                            if(target && it->second.hp<=0.f && dungeon->cleared.contains(newLeadKey))target->restoreHealth(0);
                        }
                    }
                    if(partnerTarget && dungeon->partner){
                        const int newPartnerKey=dungeon->residentKey(true);
                        if(auto it=savedAnatomy.find(newPartnerKey);it!=savedAnatomy.end()){
                            if(it->second.hp>0.f || dungeon->cleared.contains(newPartnerKey) || partnerTarget->health()<=0){
                                surgicalEncounter.restoreSlot(1,it->second,*dungeon->partner,dungeon->partnerYaw);
                                if(it->second.hp<=0.f && dungeon->cleared.contains(newPartnerKey))partnerTarget->restoreHealth(0);
                            }
                        }
                    }
                    // Compute already-dead corpse state AFTER savedAnatomy restoration so
                    // previously killed residents NEVER pop in and re-play death on re-entry!
                    const bool leadAlreadyDead=(target && target->health()==0);
                    leadDeathTime=leadAlreadyDead?1.5f:0.f;
                    leadEvaporating=false;leadEvapTime=0.f;leadEvaporated=leadAlreadyDead && psxAssetsEnabled();
                    const bool partnerAlreadyDead=(partnerTarget && partnerTarget->health()==0);
                    partnerDeathTime=partnerAlreadyDead?1.5f:0.f;
                    partnerEvaporating=false;partnerEvapTime=0.f;partnerEvaporated=partnerAlreadyDead && psxAssetsEnabled();
                    // If the room's resident was already dead before entering, ensure cleared +
                    // groupLootDropped are marked so frame() never spawns phantom loot on entry!
                    if(dungeon->inhabited && target && target->health()<=0){
                        dungeon->cleared.insert(newLeadKey);
                        groupLootDropped.insert(DungeonRun::woundRoom(newLeadKey));
                    }
                    if(partnerTarget && partnerTarget->health()<=0){
                        const int pk=dungeon->residentKey(true);
                        dungeon->cleared.insert(pk);
                        groupLootDropped.insert(DungeonRun::woundRoom(pk));
                    }
                    // Transfer engaged cross-room pursuers cleanly across the exact crossed doorway
                    // via DungeonRun::transformAcrossGate (strictly clamped inside newRoom, inward-facing!).
                    if(!pendingPursuers.empty()){
                        const auto& newRoom=dungeon->layout.room();
                        const int newRoomIdx=newRoom.index;
                        const auto fallbackGate=newRoom.gateTo(oldRoom);
                        const Vec3 newHeadWorld=dungeon->layout.world(trackedHead);
                        size_t spawnedSlotIdx=0;
                        for(size_t pi=0;pi<pendingPursuers.size();++pi){
                            const auto& pp=pendingPursuers[pi];
                            const Vec3 oldDir{std::sin(pp.oldYaw),0.f,std::cos(pp.oldYaw)};
                            const auto crossed=dungeon->transformAcrossGate(oldRoom,newRoomIdx,pp.oldFoot,oldDir,.72f);
                            Vec3 entryPos{};
                            if(crossed){
                                const float lat=spawnedSlotIdx==0?0.f:((spawnedSlotIdx%2==1?-.38f:.38f)*float((spawnedSlotIdx+1)/2));
                                const float clampedLat=std::clamp(lat,-std::max(.10f,crossed->halfWidth-.22f),std::max(.10f,crossed->halfWidth-.22f));
                                entryPos=crossed->thresholdPos+crossed->right*clampedLat;
                            }else if(fallbackGate){
                                const float lat=spawnedSlotIdx==0?0.f:((spawnedSlotIdx%2==1?-.38f:.38f)*float((spawnedSlotIdx+1)/2));
                                entryPos=fallbackGate->center+fallbackGate->inward*.72f+fallbackGate->right*lat;
                            }else{
                                entryPos=newRoom.entry.center+newRoom.entry.forward*.72f;
                            }
                            entryPos=clampEnemyToRoom(newRoom,newRoom.closest(entryPos),entryPos,.36f);
                            // If player stepped back into the pursuer's home room while being chased,
                            // place the resident right at the crossed threshold (never warp or vanish!).
                            if(pp.originKey==newLeadKey && target){
                                returnedToEngaged=true;
                                dungeon->inhabited=true;
                                dungeon->awaitingSpawn=false;
                                dungeon->awaitingApproach=false;
                                dungeon->denizen=entryPos;
                                dungeon->enemyYaw=std::atan2(newHeadWorld.x-entryPos.x,newHeadWorld.z-entryPos.z);
                                target->restoreHealth(std::clamp(pp.hp,1,target->maximumHealth()));
                                leadDeathTime=0.f;leadEvaporating=false;leadEvapTime=0.f;leadEvaporated=false;
                                surgicalEncounter.restoreSlot(0,pp.anatomy,dungeon->denizen,dungeon->enemyYaw);
                                continue;
                            }
                            if(partnerTarget && pp.originKey==dungeon->residentKey(true)){
                                returnedToEngaged=true;
                                dungeon->partner=entryPos;
                                dungeon->partnerYaw=std::atan2(newHeadWorld.x-entryPos.x,newHeadWorld.z-entryPos.z);
                                partnerTarget->restoreHealth(std::clamp(pp.hp,1,partnerTarget->maximumHealth()));
                                partnerDeathTime=0.f;partnerEvaporating=false;partnerEvapTime=0.f;partnerEvaporated=false;
                                surgicalEncounter.restoreSlot(1,pp.anatomy,*dungeon->partner,dungeon->partnerYaw);
                                continue;
                            }
                            ++spawnedSlotIdx;
                            spawnExtraEnemy(pp.id,entryPos,newHeadWorld,pp.originKey,pp.groupKey,
                                            true,false,false,&pp.anatomy,pp.hp,pp.actorId);
                        }
                        if(!extraEnemies.empty() || returnedToEngaged)hint("ENEMY IN PURSUIT!");
                    }
                    initRoomSwarmAndCrawl(dungeon->layout.world(trackedHead));
                    // Defer window ambush until player walks near/passes an intact window (never on room entry!).
                    windowPassRoom=dungeon->layout.index();
                    ++roomsSinceWindowAmbush;
                    roomEntryWorldPos=dungeon->layout.world(trackedHead);
                    roomTimeElapsed=0.f;
                    roomEntrySeeded=true;
                    extraProjectiles.clear();
                    rebuildVistaEnemies();
                    rebuildRoomDecorations();
                    initBossArenaEncounter();
                    if(dungeon->layout.room().obstacle.kind==dungeon::BodyMove::Ladder){
                        freeLadder.syncFromLayout(dungeon->layout.index(),dungeon->layout.traversal());
                    }else{
                        freeLadder.reset();
                    }
                    if(returnedToEngaged && dungeon->inhabited && target && target->health()>0){
                        dungeon->awaitingSpawn=false;
                        dungeon->awaitingApproach=false;
                    }
                    // Smooth world-rotation visual effect ONLY when crossing a genuine
                    // gravityGate or entering/leaving an escherFlight chamber (NEVER on
                    // ordinary flat doorways or same-aspect rooms!).
                    const auto& newRoom=dungeon->layout.room();
                    const int newIdx=newRoom.index;
                    const bool crossedGate=(oldRoom>=0 && dungeon::DungeonLayout::gravityGate(oldRoom,newIdx));
                    const bool enteredEscher=(newRoom.escherFlight && (gravityVisual.lastRoom<0 || !gravityVisual.lastEscher));
                    const bool exitedEscher=(!newRoom.escherFlight && gravityVisual.lastRoom>=0 && gravityVisual.lastEscher);
                    if((crossedGate || enteredEscher || exitedEscher) && gravityVisual.cooldown<=0.f){
                        float rollFrom=iron::pi*.5f;
                        if(exitedEscher)rollFrom=-iron::pi*.5f;
                        else if(crossedGate && !enteredEscher){
                            auto aspectAngle=[](dungeon::GalleryAspect a){
                                return a==dungeon::GalleryAspect::Transverse?iron::pi*.5f:
                                       a==dungeon::GalleryAspect::Inverted?iron::pi:0.f;
                            };
                            rollFrom=aspectAngle(newRoom.aspect)-aspectAngle(gravityVisual.lastAspect);
                            if(rollFrom>iron::pi)rollFrom-=2.f*iron::pi;
                            if(rollFrom<-iron::pi)rollFrom+=2.f*iron::pi;
                            if(std::abs(rollFrom)<.1f)rollFrom=iron::pi*.5f;
                        }
                        const Vec3 hw=dungeon->layout.world(trackedHead);
                        const Vec3 footAnchor{hw.x,newRoom.height(hw.x,hw.z),hw.z};
                        std::string cueLabel;
                        if(enteredEscher)cueLabel="GRAVITY SHIFT  ASCEND THE WALL";
                        else if(crossedGate)cueLabel="GRAVITY GATE  ORIENTATION SHIFT";
                        gravityVisual.trigger(rollFrom,newRoom.entry.forward,footAnchor,newIdx,std::move(cueLabel));
                    }
                    gravityVisual.lastRoom=newIdx;
                    gravityVisual.lastEscher=newRoom.escherFlight;
                    gravityVisual.lastAspect=newRoom.aspect;
                }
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
            {
                const auto& curRoom=dungeon->layout.room();
                const Vec3 footAnchor{head.p.x,curRoom.height(head.p.x,head.p.z),head.p.z};
                gravityVisual.step(dt,footAnchor);
            }
            // Anti-disappearance guard: NEVER hide or teleport an already-visible, vista-seen,
            // saved-anatomy, or actively engaged living enemy during close room entry or tracking hiccups!
            const bool livingLead=dungeon->inhabited && !isSafeChamber(dungeon->layout.room()) && target && target->health()>0;
            const bool keepEngagedVisible=livingLead &&
                (returnedToEngaged ||
                 prevVistaLeadFoot.has_value() ||
                 (changed && entered && oldRoom>=0 && savedAnatomy.contains(dungeon->residentKey(false))) ||
                 (surgicalEnabled && !changed && !dungeon->awaitingSpawn));
            if(!surgicalEncounterLive && !returned && !keepEngagedVisible &&
               (changed || (!surgicalEnabled && !motionContinuous) || dungeon->awaitingSpawn))
                dungeon->separateArrival(head.p,trackedHead);
            if(keepEngagedVisible){dungeon->awaitingSpawn=false;dungeon->awaitingApproach=false;}
            // In surgical mode, a living room resident must NEVER vanish into awaitingSpawn=true
            // (even in compact chambers where no floor spot exceeds dungeon->clearance)!
            if(surgicalEnabled && livingLead && dungeon->awaitingSpawn){
                const auto& curRoom=dungeon->layout.room();
                Vec3 bestPos=curRoom.closest(dungeon->denizen);
                float bestDist=std::hypot(bestPos.x-head.p.x,bestPos.z-head.p.z);
                for(const auto& pt:curRoom.path){
                    if(!curRoom.walkable(pt))continue;
                    const float d=std::hypot(pt.x-head.p.x,pt.z-head.p.z);
                    if(d>bestDist){bestDist=d;bestPos=pt;}
                }
                for(const auto& fl:curRoom.floors){
                    const float cx=(fl.minX+fl.maxX)*.5f, cz=(fl.minZ+fl.maxZ)*.5f;
                    const Vec3 center{cx,curRoom.height(cx,cz),cz};
                    if(!curRoom.walkable(center))continue;
                    const float d=std::hypot(center.x-head.p.x,center.z-head.p.z);
                    if(d>bestDist){bestDist=d;bestPos=center;}
                }
                bestPos.y=curRoom.height(bestPos.x,bestPos.z);
                dungeon->denizen=bestPos;
                dungeon->enemyYaw=std::atan2(head.p.x-bestPos.x,head.p.z-bestPos.z);
                dungeon->awaitingSpawn=false;
            }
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
                        std::swap(surgicalEncounter.slots[0],surgicalEncounter.slots[1]);
                        std::swap(leadDeathTime,partnerDeathTime);
                        std::swap(leadEvaporating,partnerEvaporating);
                        std::swap(leadEvapTime,partnerEvapTime);
                        std::swap(leadEvaporated,partnerEvaporated);
                        if(target && target->health()>0){
                            leadDeathTime=0.f;leadEvaporating=false;leadEvapTime=0.f;leadEvaporated=false;
                        }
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
                const auto nowGripping=dungeon->layout.room().obstacle.kind==dungeon::BodyMove::Ladder
                    ?freeLadder.gripping:dungeon->layout.traversal().gripping;
                if(!changed)for(int h=0;h<2;++h)
                    if(!wasGripping[h] && nowGripping[h])
                        foley("climb",dungeon->layout.world(trackedHead));
                if(!wasComplete && dungeon->layout.complete())foley("descent_complete",dungeon->layout.room().exit.center);
                auto car=dungeon->layout.carrier();
                if(!entered && car){
                    if(car->moving!=wasMoving){
                        foley(car->moving?"lift_start":"lift_dock",Vec3{car->center.x,car->deckY,car->center.z},.92f,SoundPriority::Normal);
                        elevatorChainTimer=0.f;
                    }else if(car->moving && dt>0.f){
                        elevatorChainTimer+=dt;
                        if(elevatorChainTimer>=.90f){
                            elevatorChainTimer-=.90f;
                            foley("lift_start",Vec3{car->center.x,car->deckY+1.4f,car->center.z},.28f,SoundPriority::Background);
                        }
                    }else{
                        elevatorChainTimer=0.f;
                    }
                }else{
                    elevatorChainTimer=0.f;
                }
            }
            if(surgicalEnabled && !paused && !open && living){
                const auto& room=dungeon->layout.room();
                std::array<Vec3,2> feet{};
                size_t count=0;
                if(dungeon->enemyPresent() && target->health()>0)feet[count++]=dungeon->denizen;
                if(dungeon->partner && partnerTarget && partnerTarget->health()>0)feet[count++]=*dungeon->partner;
                if(!surgicalEncounterLive && !returned && !entered && retreatedRoom!=room.index){
                    for(size_t i=0;i<count;++i){
                        const auto enemy=feet[i];
                        if(std::hypot(head.p.x-enemy.x,head.p.z-enemy.z)>3.6f ||
                           !room.lineOfSight(head.p,enemy))continue;
                        surgicalEncounterLive=true;
                        dungeon->awaitingApproach=false;
                        syncSurgicalSlots();
                        if(auto* engagedSlot=surgicalEncounter.slotStateMut(int(i)))
                            engagedSlot->markEngaged(6.0f);
                        hint("SURGICAL COMBAT   SEVER LIMBS OR CORE");
                        break;
                    }
                }
            }
            // Step Jump Vault viewpoint arc (ceiling-safe <= 2.22 m) over BodyMove::Hop
            // sills and smooth Earth-gravity descent over DropLedge / one-way drops.
            bool dropLandedThisFrame=false;
            {
                const auto& curRoom=dungeon->layout.room();
                const auto& trav=dungeon->layout.traversal();
                const Vec3 baseWorldHead=dungeon->layout.world(trackedHead);
                const float floorY=curRoom.height(baseWorldHead.x,baseWorldHead.z);
                const bool nearHop=curRoom.obstacle.kind==dungeon::BodyMove::Hop &&
                    std::abs(curRoom.obstacle.side(baseWorldHead))<1.35f;
                const bool climbingNow=curRoom.obstacle.kind==dungeon::BodyMove::Ladder
                    ?(freeLadder.gripping[0] || freeLadder.gripping[1])
                    :(trav.gripping[0] || trav.gripping[1]);
                const bool onElevator=curRoom.carrier &&
                    (curRoom.carrier->aboard || curRoom.carrier->moving || curRoom.carrier->contains(baseWorldHead,.12f));
                const bool allowDrop=!entered && curRoom.obstacle.kind!=dungeon::BodyMove::Ladder &&
                    !onElevator && !curRoom.platform;
                float landedDropM=0.f;
                dropLandedThisFrame=verticalDrop.step(curRoom.index,floorY,
                    (paused || !living || returned)?0.f:dt,allowDrop,landedDropM);
                if(dropLandedThisFrame && !paused){
                    const float impactGain=std::clamp(.76f+.10f*landedDropM,.78f,1.f);
                    const Vec3 landPos{baseWorldHead.x,floorY,baseWorldHead.z};
                    foley("land",landPos,impactGain,SoundPriority::Normal);
                    foley("step_stone_1",landPos,impactGain*.65f,SoundPriority::Normal);
                }
                const bool suppressVault=paused || !living || climbingNow || onElevator || verticalDrop.falling;
                jumpVault.step(dt,trackedHead.y,floorY,trav.airborne,trav.jumpOffset,nearHop,suppressVault);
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
            } // end if(dungeon) after returnToCityRequested check
        }
        if(!dungeon && city){
            if(!paused)worldAnimTime+=double(dt);
            const float oldCityFlash=cityLighting.flash;
            if(!paused && living){
                if(city->stepStage(trackedHead))changed=true;
            }
            city->update(paused?0.0:double(dt));
            syncCityLightingAndArt();
            if(!paused && !changed && city->weather()==OutdoorWeather::RainyStorm &&
               cityLighting.flash>0.f && oldCityFlash<=0.f){
                foley("thunder",city->layout().feet()+Vec3{0.f,4.5f,0.f},.85f,SoundPriority::Background);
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
        grimoireState.step(dt,runeCaster.active() && folio.has_value());
        std::array<bool,2> down{},fire{},fireEdge{},gripEdge{},climbing{};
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
            const auto& attached=dungeon->layout.room().obstacle.kind==dungeon::BodyMove::Ladder
                ?freeLadder.gripping:dungeon->layout.traversal().gripping;
            motion.climbing=attached[0] || attached[1];
            motion.airborne=dungeon->layout.traversal().airborne || jumpVault.active || verticalDrop.falling;
            const auto look=iron::rotate(dungeon->layout.world(trackedPose).q,{0,0,-1});
            if(std::hypot(look.x,look.z)>.1f)motion.yaw=std::atan2(-look.x,-look.z);
            if(changed)torsoYaw=motion.yaw;
            dungeonHipHeight=physicalHeight;
        }else if(city){
            motion.head=head;motion.offset={};
            motion.climbing=false;motion.airborne=false;
            const auto look=iron::rotate(trackedPose.q,{0,0,-1});
            if(std::hypot(look.x,look.z)>.1f)motion.yaw=std::atan2(-look.x,-look.z);
            if(changed)torsoYaw=motion.yaw;
            dungeonHipHeight=physicalHeight;
        }else motion.step(dt,head,stageHands,climbing,room);
        bodyDelta=motionContinuous?motion.head.p-previous:Vec3{};
        springBodyDelta=motionContinuous?motion.head.p-hands::apply(combatFrameChange,previous):Vec3{};
        // Moving decks can carry the player several metres per physical step.
        // Spring compensation uses world displacement, while footsteps and
        // stamina use the distance actually walked on the tracked floor.
        const Vec3 walkedDelta=(dungeon || city)?trackedHead-previousStageHead:bodyDelta;
        previousStageHead=trackedHead;
        motionContinuous=true;
        if(!surgicalEncounterLive && continuous && !paused && living && length(walkedDelta)<.55f){
            if(motion.airborne!=wasAirborne){
                if(motion.airborne && !verticalDrop.falling)
                    foley("jump",motion.head.p-Vec3{0,physicalHeight,0});
                else if(!motion.airborne && !(dungeon && verticalDrop.kneeDipTimer>=verticalDrop.kneeDipDuration-.02f))
                    foley("land",motion.head.p-Vec3{0,physicalHeight,0});
            }
            if(continuous && !motion.climbing && !motion.airborne){
                stride+=std::hypot(walkedDelta.x,walkedDelta.z);
                if(stride>=.60f){
                    stride-=.60f;
                    const char* surface="stone";
                    size_t surfaceIdx=0;
                    auto feet=motion.head.p;
                    feet.y=dungeon?dungeon->layout.room().height(feet.x,feet.z)
                          :city?city->layout().current().room.height(feet.x,feet.z)
                               :room.floorAt(feet);
                    if(dungeon){
                        const auto& cell=dungeon->layout.room();
                        if(cell.carrier && cell.carrier->contains(feet)){surface="iron";surfaceIdx=2;}
                        else for(const auto& floor:cell.floors)if(floor.contains(feet)){
                            if(floor.surface==dungeon::Surface::Bridge && (cell.level==1||cell.level==5)){surface="wood";surfaceIdx=1;}
                            else if(cell.level==2){surface="iron";surfaceIdx=2;}
                            break;
                        }
                    }
                    feet=feet+rotate(iron::angles(torsoYaw),{(foot++%2)?.085f:-.085f,0,0});
                    foley("step_"+std::string(surface)+"_"+std::to_string(1+(surfaceFoot[surfaceIdx]++%3)),feet,.82f,SoundPriority::Background);
                }
            }
            if(!city){
                walked+=motion.climbing?length(bodyDelta):std::hypot(walkedDelta.x,walkedDelta.z);
                while(walked>=2.f){
                    const bool fighting=dungeon && dungeon->enemyPresent() &&
                        (dungeon->attack.seconds>=0 || target->exposed() || dungeon->reaction.mode==LightBehaviour::Pursue);
                    player.champion.walk(inv.carriedKg(),fighting);walked-=2.f;
                }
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
            auto action=pauseMenu.sample(input,fire,bool(dungeon) || bool(city));
            if(action==MenuAction::Mute)muted=!muted;
            else if(action==MenuAction::Quieter || action==MenuAction::Louder){
                volume=std::clamp(volume+(action==MenuAction::Louder?25:-25),0,100);muted=false;
            }
            else if(action==MenuAction::Resume){paused=false;interrupt();}
            else if(action!=MenuAction::None)pendingMenu=action;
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
            if(!city){
                metabolic+=dt;
                while(metabolic>=Champion::metabolicPeriodSeconds){
                    const bool wasPoisoned=player.champion.poisoned();
                    const bool wasBurning=player.champion.burning();
                    const int hpBeforeTick=player.champion.health.current;
                    player.champion.tick(false);
                    metabolic-=Champion::metabolicPeriodSeconds;
                    if(wasPoisoned){
                        const int lost=std::max(0,hpBeforeTick-player.champion.health.current);
                        const int poisonShare=wasBurning?std::min(lost,1):lost;
                        totalPoisonDamageTaken+=poisonShare;
                        if(poisonPulsesCap>0)--poisonPulsesCap;
                        if(poisonPulsesCap<=0 && player.champion.poisoned())player.champion.purgeVenom();
                    }
                }
            }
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
                        gripEdge[h]=true;
                        const bool ladderGrab=dungeon && (dungeon->layout.room().obstacle.kind==dungeon::BodyMove::Ladder
                            ?freeLadder.gripping[h]:dungeon->layout.traversal().gripping[h]);
                        if(!stowed && !ladderGrab)press(h);
                    }else release(h);
                }
                g.postPumpGuardTimer=std::max(0.f,g.postPumpGuardTimer-dt);
                if(g.triggerBlockedUntilRelease){
                    if(!fire[h]){
                        g.triggerBlockedUntilRelease=false;
                        g.triggerArmed=true;
                    }
                }else if(!g.triggerArmed){
                    if(!fire[h])g.triggerArmed=true;
                }else if(fire[h] && !g.triggerPressed && !(down[h] && !g.pressed)){
                    fireEdge[h]=true;
                    if(g.postPumpGuardTimer<=0.f)activate(h);
                }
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
            if(city){
                stepCityInteractions(dt,down,fire,gripEdge,fireEdge);
                if(dungeon){
                    if(dungeon->builtRoom<0){
                        dungeon->refresh(art);
                        ++meshSerial;
                    }
                    // Immediately re-anchor head & hands to the new dungeon world frame and
                    // skip stale City-coordinate combat/hazard ticks on this transition frame!
                    head=trackedWorld(trackedPose);
                    motion.head=head;
                    previousStageHead=trackedHead;
                    motionContinuous=false;
                    const float transitionFloorY=dungeon->layout.room().height(motion.head.p.x,motion.head.p.z);
                    avatar.update(player,input,motion.head.p,bodyRotation(),dt,transitionFloorY);
                    draw();
                    return;
                }
            }
            if(dungeon){
                syncExploredMapToHub();
                dungeonEntranceCooldown=std::max(0.f,dungeonEntranceCooldown-dt);
                dungeonEntranceConfirmReady=false;
                if(hubLoop.enabled && !open && !paused && living && dungeon->layout.room().entry.destination<0){
                    const Vec3 doorPos=dungeon->layout.room().entry.center;
                    const float dXZ=std::hypot(motion.head.p.x-doorPos.x,motion.head.p.z-doorPos.z);
                    if(dXZ<=0.72f){
                        dungeonEntranceConfirmReady=true;
                        const bool confirmLeave=(fireEdge[0] || fireEdge[1] || gripEdge[0] || gripEdge[1]);
                        if(dungeonEntranceCooldown<=0.f && confirmLeave){
                            abandonDungeonToCity();
                            head=trackedWorld(trackedPose);
                            motion.head=head;
                            previousStageHead=trackedHead;
                            motionContinuous=false;
                            const float cityFloorY=city?city->layout().current().room.height(motion.head.p.x,motion.head.p.z):0.f;
                            avatar.update(player,input,motion.head.p,bodyRotation(),dt,cityFloorY);
                            draw();
                            return;
                        }
                    }
                }
            }
            if(ghostTombstoneVisibleInCurrentRoom()){
                const Vec3 tPos=hubLoop.tombstone.position;
                bool touched=std::hypot(motion.head.p.x-tPos.x,motion.head.p.z-tPos.z)<.44f;
                for(int h=0;h<2 && !touched;++h){
                    if(hands[h] && iron::length(hands[h]->p-(tPos+Vec3{0.f,.55f,0.f}))<.44f)touched=true;
                }
                if(touched)recoverGhostTombstone();
            }
            // Proximity hold ergonomics at Sewing Machine & Smithy: holding an accepted
            // armour piece (or worn sleeve/wounded arm at the Sewing Machine) under the
            // needle/anvil for 0.42s automatically stitches/forges it cleanly with SFX & VFX!
            if(dungeon && !open && dungeon->art.service && dungeon->art.service->kind!=dungeon::Service::Dining){
                const auto site=*dungeon->art.service;
                for(int h=0;h<2;++h){
                    workroomCooldown[h]=std::max(0.f,workroomCooldown[h]-dt);
                    const uint64_t hid=inv.at(Place::Hand,h);
                    const bool heldMatch=hid && hands[h] && stationAcceptsItem(site.kind,hid) && handInServiceWorkZone(site,h);
                    uint64_t wornFallback=0;
                    if(!heldMatch && !hid && hands[h] && site.kind==dungeon::Service::Sewing && inServiceWorkZone(site,hands[h]->p)){
                        for(BodyPart part:{BodyPart::Arms,BodyPart::Body,BodyPart::Head,BodyPart::Legs}){
                            if(const uint64_t wid=inv.at(Place::Worn,int(part)); wid && inv.items().at(wid).durability<100){
                                wornFallback=wid;break;
                            }
                        }
                        if(!wornFallback && hasAnyOpenBodyWound()){
                            for(BodyPart part:{BodyPart::Arms,BodyPart::Body,BodyPart::Head,BodyPart::Legs}){
                                if(const uint64_t wid=inv.at(Place::Worn,int(part))){wornFallback=wid;break;}
                            }
                        }
                    }
                    const bool bareWoundHold=!heldMatch && !hid && !wornFallback && hands[h] &&
                        site.kind==dungeon::Service::Sewing && inServiceWorkZone(site,hands[h]->p) && hasAnyOpenBodyWound();
                    if(heldMatch || wornFallback || bareWoundHold){
                        const uint64_t trackKey=heldMatch?hid:(wornFallback?wornFallback:0x574F554E44ULL);
                        if(workroomHoldItem[h]!=trackKey){workroomHoldItem[h]=trackKey;workroomHoldTimer[h]=0.f;}
                        if(workroomCooldown[h]<=0.f){
                            workroomHoldTimer[h]+=dt;
                            if(workroomHoldTimer[h]>=.42f){
                                if(heldMatch)performStationCraft(site,hid,site.work());
                                else if(wornFallback)performStationCraft(site,wornFallback,site.work());
                                else sutureAllBodyWoundsAtSewing(site,site.work());
                                workroomHoldTimer[h]=0.f;
                                workroomCooldown[h]=1.6f;
                            }
                        }
                    }else{
                        workroomHoldTimer[h]=0.f;workroomHoldItem[h]=0;workroomCooldown[h]=0.f;
                    }
                }
            }else{
                workroomHoldTimer.fill(0.f);workroomHoldItem.fill(0);workroomCooldown.fill(0.f);
            }
            std::array<bool,2> writingHands{};
            for(int h=0;h<2;++h){
                const bool handClimbing=dungeon && (dungeon->layout.room().obstacle.kind==dungeon::BodyMove::Ladder
                    ?freeLadder.gripping[h]:dungeon->layout.traversal().gripping[h]);
                const bool atWorkroom=dungeon && dungeon->art.service &&
                    dungeon->art.service->kind!=dungeon::Service::Dining && hands[h] &&
                    (inServiceToolZone(*dungeon->art.service,hands[h]->p) ||
                     inServiceWorkZone(*dungeon->art.service,hands[h]->p) ||
                     length(hands[h]->p-dungeon->art.service->tool())<=.48f ||
                     length(hands[h]->p-dungeon->art.service->work())<=.48f);
                writingHands[h]=!open && hands[h] && h!=bookHand && !inv.at(Place::Hand,h) && !grip[h].bracing &&
                    !grip[h].climb && !handClimbing && !atWorkroom;
            }
            const bool wasAiming=runeCaster.aiming();
            if(auto cast=runeCaster.step(dt,motion.head,input,writingHands,false))castRuneSpell(*cast);
            if(!wasAiming && runeCaster.aiming())hint("POINT TO AIM");
            const bool reloadNow=reloadActionActive();
            const bool spellNow=runeCaster.active();
            // Compute live surgical combat activity, imminent strike threat, and close multi-enemy pressure
            // so lenient bullet-time works smoothly across reloads, spellcasting, parries, dodges, severs & focus windows!
            bool surgicalCombatNow=false;
            bool surgicalImminentThreat=false;
            bool surgicalMultiClose=false;
            if(surgicalEnabled && dungeon && !isSafeChamber(dungeon->layout.room()) && !open){
                int closeLiving=0;
                if(dungeon->enemyPresent() && target && target->health()>0){
                    const float d0=std::hypot(dungeon->denizen.x-head.p.x,dungeon->denizen.z-head.p.z);
                    if(d0<=4.5f || isEngagedWithPlayer(0))surgicalCombatNow=true;
                    if(d0<=2.65f)++closeLiving;
                    if(dungeon->attack.seconds>=0 && !dungeon->attack.meleeResolved){
                        const auto& mv=attacks.at("actors").at(dungeon->actorId()).at(dungeon->attack.counter?"counter":"attack");
                        if(!mv.contains("pattern")){
                            const float rel=std::max(1.f,mv.at("activeFrames")[0].get<float>());
                            const float u=float(dungeon->attack.seconds*30.)/rel;
                            if(u>=.45f && u<=1.15f)surgicalImminentThreat=true;
                        }
                    }
                }
                if(dungeon->partner && partnerTarget && partnerTarget->health()>0){
                    const float d1=std::hypot(dungeon->partner->x-head.p.x,dungeon->partner->z-head.p.z);
                    if(d1<=4.5f)surgicalCombatNow=true;
                    if(d1<=2.65f)++closeLiving;
                }
                for(const auto& ex:extraEnemies){
                    if(!ex.foe || ex.foe->health()<=0)continue;
                    const float de=std::hypot(ex.foot.x-head.p.x,ex.foot.z-head.p.z);
                    if(de<=4.5f || ex.anatomy.isEngaged())surgicalCombatNow=true;
                    if(de<=2.65f)++closeLiving;
                    if(ex.windupTimer>=0.f && ex.windupDuration>.05f){
                        const float u=ex.windupTimer/ex.windupDuration;
                        if(u>=.45f)surgicalImminentThreat=true;
                    }
                }
                surgicalMultiClose=(closeLiving>=2);
                const bool playerDefending=(grip[0].guardHeldTime>0.f || grip[1].guardHeldTime>0.f ||
                                            previousStageHead.y<=1.28f);
                // Keep 1v1 enemy opening threat 100% crisp when the player ignores defense;
                // engage lenient automatic focus dilation when facing multi-enemy groups OR
                // actively raising guard / ducking during an incoming limb telegraph!
                surgicalImminentThreat=surgicalImminentThreat && (closeLiving>=2 || playerDefending);
            }
            surgicalBulletTime.step(dt,surgicalEnabled && !open,
                                    surgicalCombatNow || surgicalEncounterLive,
                                    surgicalImminentThreat,surgicalMultiClose && surgicalImminentThreat,
                                    reloadNow,spellNow,runeCaster.completedRunes());
            const float worldScale=effectiveWorldTimeScale();
            tacticalDt=dt*worldScale;
            worldAnimTime+=tacticalDt;
            if(surgicalEnabled){
                syncSurgicalSlots();
                const auto dot=surgicalEncounter.tick(tacticalDt);
                auto applyDotCarry=[&](size_t slot,Encounter* foe){
                    if(!foe || foe->health()<=1 || dot[slot]<=0.f)return;
                    surgicalDotCarry[slot]+=dot[slot];
                    if(surgicalDotCarry[slot]>=1.f){
                        const int whole=int(std::floor(surgicalDotCarry[slot]));
                        surgicalDotCarry[slot]-=float(whole);
                        foe->restoreHealth(std::max(1,foe->health()-whole));
                    }
                };
                applyDotCarry(0,target.get());
                applyDotCarry(1,partnerTarget.get());
                for(size_t ei=0;ei<extraEnemies.size() && ei+2<surgical::SurgicalEncounter::kMaxSlots;++ei){
                    applyDotCarry(ei+2,extraEnemies[ei].foe.get());
                }
            }
            if(dungeon && !open){
                stepFloorBoss(tacticalDt,head.p,dt);
                stepCoverDebris(tacticalDt);
                stepExtraEnemies(tacticalDt,head.p);
                stepVistaEnemies(tacticalDt,head.p);
                stepRoomDecorations(tacticalDt);
                stepEnemyHazards(tacticalDt,head.p);
            }
            // Step tumbling ejected brass casings (cinematic slow-mo during bullet-time).
            {
                const float brassDt=dt*std::max(.35f,worldScale);
                for(auto& c:ejectedBrass){
                    c.age+=brassDt;
                    c.velocity.y-=9.81f*brassDt;
                    c.p=c.p+c.velocity*brassDt;
                    c.angle+=c.spinRate*brassDt;
                    const float floorY=dungeon?dungeon->layout.room().height(c.p.x,c.p.z):room.floorAt(c.p);
                    if(c.p.y<floorY+.012f){
                        c.p.y=floorY+.012f;
                        c.velocity.y=std::abs(c.velocity.y)*.28f;
                        c.velocity.x*=.65f;c.velocity.z*=.65f;
                        c.spinRate*=.55f;
                    }
                }
                std::erase_if(ejectedBrass,[](const EjectedBrass& c){return c.age>=c.lifetime;});
            }
            if(runeTrail && (runeTrail->age+=tacticalDt)>runeTrail->duration)runeTrail.reset();
            for(auto& effect:flashes)effect.age+=tacticalDt;
            std::erase_if(flashes,[](const Flash& effect){return effect.age>=effect.sprite->duration*effect.dynamics.persistence();});
            if(partnerTarget)partnerTarget->advance(tacticalDt);
            target->advance(tacticalDt);
            for(int h=0;h<2;++h) weapon(h,dt);
            // Track active guard-held duration per hand so deliberate timed parries (raising weapon
            // into strike line during windup/active window) earn a 1.8 s Counter Opening while
            // passively camping in guard still cleanly Blocks (0 HP lost, small stamina cost).
            if(surgicalEnabled && !open){
                const Vec3 gChest=motion.head.p-Vec3{0.f,.26f,0.f};
                const Vec3 gSpot=meleeContact();
                const Vec3 gFwd=iron::unit(rotate(motion.head.q,{0.f,0.f,-1.f}),{0.f,0.f,-1.f});
                for(int h=0;h<2;++h){
                    bool heldGuard=false;
                    auto& g=grip[h];
                    if(!g.spin.winding && !g.cutting && hands[h] && !player.weapon(h).empty() && g.spring.initialized()){
                        if(const auto seg=rifleGuardSegment(h)){
                            const Vec3 dir=iron::unit(seg->second-seg->first,{1,0,0});
                            const Vec3 mid=(seg->first+seg->second)*.5f;
                            if(std::abs(iron::dot(dir,gFwd))<.68f && mid.y>=gChest.y-.18f &&
                               (touches(gSpot,seg->first,seg->second,.32f) || touches(gChest+gFwd*.38f,seg->first,seg->second,.32f)))
                                heldGuard=true;
                        }else if(g.blade && supportReady(h)){
                            const Vec3 bLow=g.blade->left;
                            const Vec3 bHigh=g.blade->tip;
                            const Vec3 dir=iron::unit(bHigh-bLow,{0,1,0});
                            const Vec3 segMid=(bLow+bHigh)*.5f;
                            const Vec3 gFwdHoriz=iron::unit({gFwd.x,0.f,gFwd.z},gFwd);
                            if(std::abs(iron::dot(dir,gFwdHoriz))<.68f && segMid.y>=gChest.y-.18f &&
                               (touches(gSpot,bLow,bHigh,.30f) || touches(gChest+gFwd*.38f,bLow,bHigh,.30f)))
                                heldGuard=true;
                        }
                    }
                    g.guardHeldTime=heldGuard?(g.guardHeldTime+dt):0.f;
                }
            }
            for(int h=0;h<2;++h)reloadWeapon(h,fire[1-h] || down[1-h],fireEdge[1-h] || gripEdge[1-h],dt,input[1-h]);
            for(auto i=bolts.begin();i!=bolts.end();) {
                auto* thrown=i->throwHand<0?nullptr:&grip[i->throwHand].thrown;
                if(thrown && (!*thrown || (*thrown)->returning)){
                    if(i->ticket)target->miss(i->ticket);i=bolts.erase(i);continue;
                }
                auto beginThrownReturn=[&](Vec3 at){
                    if(thrown && *thrown){
                        (*thrown)->pose.p=at;
                        (*thrown)->returning=true;
                        (*thrown)->returnStartPos=at;
                        (*thrown)->returnStartTime=(*thrown)->elapsed;
                    }
                };
                const bool isRifleBolt=Inventory::leverRifle(i->weapon);
                const float heavyMult=(i->ammo==Ammo::Heavy)?1.40f:1.f;
                const float boltStepDt=(!thrown && (isRifleBolt || surgicalEnabled))?std::max(tacticalDt,dt*.85f):tacticalDt;
                auto travel=i->velocity*boltStepDt;
                if(length(travel)>i->remaining) travel=iron::unit(travel)*i->remaining;
                // Sweep from receiver/breech on the spawn frame for rifles so point-blank shots
                // (even when the long rifle barrel overlaps the enemy) NEVER miss, while keeping
                // wall-fraction clipping anchored at the muzzle i->p!
                const Vec3 segStart=i->barrelStart.value_or(i->p);
                i->barrelStart.reset();
                int vistaDest=-1;
                const bool crossesVista=dungeon && boltInsideOpenVista(i->p,i->p+travel,&vistaDest);
                const float fraction=(dungeon && !crossesVista)?dungeon->layout.room().traversableFraction(i->p,i->p+travel):1.f;
                auto next=i->p+travel*fraction;
                const auto pane=hitGlass(i->p,next);
                if(pane)next=pane->point;
                const auto coverHit=hitArenaCover(segStart,next,i->radius+.02f);
                if(coverHit)next=coverHit->point;
                if(thrown)(*thrown)->pose.p=next;
                const bool weakpoint=hasTarget() && target->exposed() &&
                    touches(weakpointCenter(),segStart,next,.12f+i->radius);
                // Extra wall-slack segment end for wall/ceiling crawlers hugging room masonry.
                const Vec3 crawlProbeEnd=i->p+travel*std::min(1.f,fraction+.12f);
                if(surgicalEnabled)syncSurgicalSlots();
                // Evaluate ballistic ray contact against lead, partner, and all extraEnemies,
                // then resolve the CLOSEST intersecting combatant along the ray so bullets
                // never tunnel through a closer mimic/swarmer to hit a farther foe!
                bool surgicalBoltContact=false;
                bool leadBoltHit=weakpoint;
                if(!i->returned && hasTarget() && target->health()>0){
                    if(surgicalEnabled){
                        if(const auto* st=surgicalEncounter.slotState(0); st && st->alive()){
                            const Vec3 segEnd=st->isWallOrCeilingCrawling()?crawlProbeEnd:next;
                            for(size_t zi=0;zi<static_cast<size_t>(surgical::HitZone::Count);++zi){
                                const auto z=static_cast<surgical::HitZone>(zi);
                                if(!st->zone(z).enabled)continue;
                                if(touches(st->zoneWorldPos(z),segStart,segEnd,st->zoneWorldRadius(z)+i->radius+.10f)){
                                    surgicalBoltContact=true;break;
                                }
                            }
                            if(!surgicalBoltContact){
                                const auto orient=st->orientation();
                                const Vec3 spineLow=st->foot+iron::rotate(orient,Vec3{0.f,st->height_m*.18f,0.f});
                                const Vec3 spineHigh=st->foot+iron::rotate(orient,Vec3{0.f,st->height_m*.88f,0.f});
                                const float spineRad=(st->is_boss?floorBoss.radius:.38f)+i->radius+.08f;
                                if(surgical::SurgicalEncounter::distanceSegmentToSegment(spineLow,spineHigh,segStart,segEnd)<=spineRad){
                                    surgicalBoltContact=true;
                                }
                            }
                        }
                    }
                    const float leadHitRad=(floorBoss.active && !floorBoss.defeated)?(floorBoss.radius+.10f):.34f;
                    if(surgicalBoltContact || touches(targetCenter(),segStart,next,leadHitRad+i->radius))leadBoltHit=true;
                }
                const float leadDist=leadBoltHit?length((weakpoint?weakpointCenter():targetCenter())-segStart):1e9f;

                bool boltHitPartner=false;
                Vec3 pCenter{};
                if(!i->returned && dungeon && dungeon->inhabited && dungeon->partner && partnerTarget && partnerTarget->health()>0){
                    const float ph=enemyHeightFor(dungeon->residentKey(true),0,1.80f);
                    const float pRad=std::clamp(enemyHorizontalRadius(psxEnemy(dungeon->residentKey(true)),ph)*.85f,.34f,.88f);
                    pCenter=*dungeon->partner+Vec3{0.f,ph*.52f,0.f};
                    boltHitPartner=touches(pCenter,segStart,next,pRad+.14f+i->radius);
                    if(!boltHitPartner){
                        if(const auto* pst=surgicalEnabled?surgicalEncounter.slotState(1):nullptr; pst && pst->alive()){
                            for(size_t zi=0;zi<static_cast<size_t>(surgical::HitZone::Count);++zi){
                                const auto z=static_cast<surgical::HitZone>(zi);
                                if(touches(pst->zoneWorldPos(z),segStart,next,pst->zoneWorldRadius(z)+i->radius+.10f)){
                                    boltHitPartner=true;break;
                                }
                            }
                            if(!boltHitPartner){
                                const Vec3 spLo=pst->foot+Vec3{0.f,pst->height_m*.18f,0.f};
                                const Vec3 spHi=pst->foot+Vec3{0.f,pst->height_m*.88f,0.f};
                                if(surgical::SurgicalEncounter::distanceSegmentToSegment(spLo,spHi,segStart,next)<=pRad+i->radius+.08f)
                                    boltHitPartner=true;
                            }
                        }
                    }
                }
                const float partnerDist=boltHitPartner?length(pCenter-segStart):1e9f;

                int bestExtraIdx=-1;
                float bestExtraDist=1e9f;
                Vec3 bestExtraCenter{};
                Vec3 bestExtraSegEnd=next;
                if(!i->returned){
                    for(size_t ei=0;ei<extraEnemies.size();++ei){
                        auto& ex=extraEnemies[ei];
                        if(!ex.foe || ex.foe->health()<=0)continue;
                        const auto* st=surgicalEnabled?surgicalEncounter.slotState(2+int(ei)):&ex.anatomy;
                        const auto& anat=(st && st->alive())?*st:ex.anatomy;
                        const auto orient=anat.orientation();
                        const Vec3 segEnd=anat.isWallOrCeilingCrawling()?crawlProbeEnd:next;
                        const Vec3 exCenter=anat.foot+iron::rotate(orient,Vec3{0.f,ex.height*.52f,0.f});
                        bool boltHitEx=touches(exCenter,segStart,segEnd,ex.radius+.18f+i->radius);
                        if(!boltHitEx){
                            for(size_t zi=0;zi<static_cast<size_t>(surgical::HitZone::Count);++zi){
                                const auto z=static_cast<surgical::HitZone>(zi);
                                if(touches(anat.zoneWorldPos(z),segStart,segEnd,anat.zoneWorldRadius(z)+i->radius+.10f)){
                                    boltHitEx=true;break;
                                }
                            }
                        }
                        if(!boltHitEx){
                            const Vec3 spLo=anat.foot+iron::rotate(orient,Vec3{0.f,ex.height*.18f,0.f});
                            const Vec3 spHi=anat.foot+iron::rotate(orient,Vec3{0.f,ex.height*.88f,0.f});
                            if(surgical::SurgicalEncounter::distanceSegmentToSegment(spLo,spHi,segStart,segEnd)<=ex.radius+.14f+i->radius){
                                boltHitEx=true;
                            }
                        }
                        if(!boltHitEx)continue;
                        const float dEx=length(exCenter-segStart);
                        if(dEx<bestExtraDist){
                            bestExtraDist=dEx;
                            bestExtraIdx=int(ei);
                            bestExtraCenter=exCenter;
                            bestExtraSegEnd=segEnd;
                        }
                    }
                }

                if(leadBoltHit && (weakpoint || (leadDist<=partnerDist && leadDist<=bestExtraDist))) {
                    const int preHitTargetHp=target->health();
                    auto result=i->ticket?target->hit(i->ticket,weakpoint):HitResult{};
                    if(thrown){beginThrownReturn(next);}
                    if(surgicalEnabled && (result.guardLoss || result.healthLoss || surgicalBoltContact || isRifleBolt)){
                        // Avoid double-dipping raw Encounter HP loss before surgical hit resolution!
                        if(preHitTargetHp>0 && target->health()<preHitTargetHp)
                            target->restoreHealth(preHitTargetHp);
                        const float rifleHpDmg=42.f*heavyMult;
                        const float rifleSeverDmg=44.f*heavyMult;
                        const float hpDmg=isRifleBolt?rifleHpDmg:(18.f*heavyMult);
                        const float severDmg=isRifleBolt?rifleSeverDmg:(34.f*heavyMult);
                        const auto sres=applySurgicalStrike(
                            0,i->weapon,true,false,segStart,next,
                            iron::unit(i->velocity,{0,0,-1}),{0,1,0},
                            i->ammo,hpDmg,severDmg,*target);
                        if(sres.hpDamage>0.f || sres.triggeredRupture || sres.enemyKilled){
                            result.healthLoss=std::max(result.healthLoss,std::max(1,int(std::lround(sres.hpDamage))));
                        }
                        if(isRifleBolt){
                            const bool committedLead=dungeon && dungeon->attack.seconds>=.40;
                            if(!committedLead){
                                if(auto* s0=surgicalEncounter.slotStateMut(0))
                                    s0->tryApplyStagger(.34f,false,2.4f);
                            }
                        }
                    }else if(isRifleBolt && !i->returned && target->health()>0){
                        const int minRifleDmg=int(std::lround(26.f*heavyMult));
                        if(result.healthLoss<minRifleDmg){
                            const int extra=std::min(target->health(),minRifleDmg-result.healthLoss);
                            target->restoreHealth(target->health()-extra);
                            result.healthLoss+=extra;
                        }
                    }
                    if(thrown && result.healthLoss)inv.abrade((*thrown)->item,1);
                    const auto at=weakpoint?weakpointCenter():targetCenter();
                    if(!weakpoint && !result.opened)flash(true,isRifleBolt?"player_shot":"player_blunt",at,iron::unit(i->velocity)*-1.f,i->fx);
                    impact(i->weapon,at,result,weakpoint && result.healthLoss,i->fx);
                    i=bolts.erase(i);continue;
                }
                if(boltHitPartner && partnerDist<=bestExtraDist){
                    if(thrown){beginThrownReturn(pCenter);inv.abrade((*thrown)->item,1);}
                    bool severedP=false;
                    if(surgicalEnabled){
                        const auto sres=applySurgicalStrike(1,i->weapon,true,false,segStart,next,
                            iron::unit(i->velocity,{0,0,-1}),{0,1,0},i->ammo,
                            isRifleBolt?42.f*heavyMult:18.f*heavyMult,
                            isRifleBolt?44.f*heavyMult:34.f*heavyMult,*partnerTarget);
                        severedP=sres.triggeredSever || sres.triggeredRupture;
                        if(isRifleBolt)if(auto* s1=surgicalEncounter.slotStateMut(1))s1->tryApplyStagger(.34f,false,2.4f);
                    }else{
                        const int dmg=int(std::lround((isRifleBolt?28.f:22.f)*heavyMult));
                        partnerTarget->restoreHealth(std::max(0,partnerTarget->health()-dmg));
                        rememberWound(true);
                        if(partnerTarget->health()<=0)dropResidentLoot(true);
                    }
                    flash(!severedP,severedP?"weakpoint_hit":"player_shot",pCenter,i->velocity,i->fx);
                    rupture(pCenter,iron::unit(i->velocity,{0,0,-1}),dungeon->partner->y,partnerTarget->health()<=0?4:2,i->fx);
                    combat("weapons",i->weapon,severedP?"weakpoint":"hit",pCenter,.95f);
                    combat("enemies",dungeon->actorId(true),partnerTarget->health()<=0?"death":"stagger",pCenter,.85f,false,
                           psxEnemyId(dungeon->residentKey(true)));
                    if(i->ticket)target->miss(i->ticket);
                    i=bolts.erase(i);continue;
                }
                if(bestExtraIdx>=0){
                    const size_t ei=size_t(bestExtraIdx);
                    auto& ex=extraEnemies[ei];
                    const Vec3 exCenter=bestExtraCenter;
                    const Vec3 segEnd=bestExtraSegEnd;
                    if(thrown){beginThrownReturn(exCenter);inv.abrade((*thrown)->item,1);}
                    bool severedEx=false;
                    if(surgicalEnabled){
                        const auto sres=applySurgicalStrike(2+int(ei),i->weapon,true,false,segStart,segEnd,
                                            iron::unit(i->velocity,{0,0,-1}),{0,1,0},i->ammo,
                                            isRifleBolt?42.f*heavyMult:18.f*heavyMult,
                                            isRifleBolt?44.f*heavyMult:34.f*heavyMult,*ex.foe);
                        severedEx=sres.triggeredSever || sres.triggeredRupture;
                        const bool committedEx=(ex.windupTimer>=ex.windupDuration*.50f);
                        if(isRifleBolt && !committedEx)
                            if(auto* sex=surgicalEncounter.slotStateMut(2+int(ei)))sex->tryApplyStagger(.34f,false,2.4f);
                    }else{
                        if(ex.anatomy.isWallOrCeilingCrawling()){
                            const float fy=dungeon?dungeon->layout.room().height(ex.foot.x,ex.foot.z):0.f;
                            ex.anatomy.triggerCrawlFall(fy);
                            ex.foot.y=fy;
                            foley("land",ex.foot,.95f,SoundPriority::Foreground);
                            hint("CRAWLER DISLODGED!");
                        }
                        const int dmg=int(std::lround((isRifleBolt?32.f:22.f)*heavyMult));
                        ex.foe->restoreHealth(std::max(0,ex.foe->health()-dmg));
                        if(ex.foe->health()<=0){
                            if(ex.isMimic && dungeon){
                                if(dungeon->mimic.defeated.insert(ex.mimicKey).second){
                                    dungeon->mimic.health[ex.mimicKey]=0;
                                    emit(sfx::enemy("mimic_defeat"),ex.foot+Vec3{0,.5f,0},.95f,SoundPriority::Foreground);
                                    resolveChest(ex.mimicSecond);
                                }
                            }else{
                                if(ex.isPursuer && ex.originKey>=0 && dungeon)dungeon->cleared.insert(ex.originKey);
                                tryDropGroupLoot(ex.groupKey,ex.foot);
                            }
                        }
                    }
                    flash(!severedEx,severedEx?"weakpoint_hit":"player_shot",exCenter,i->velocity,i->fx);
                    rupture(exCenter,iron::unit(i->velocity,{0,0,-1}),ex.foot.y,ex.foe->health()<=0?4:2,i->fx);
                    combat("weapons",i->weapon,severedEx?"weakpoint":"hit",exCenter,.95f);
                    if(ex.isMimic){
                        if(ex.foe->health()>0)emit(sfx::enemy("mimic_jaw_snap"),exCenter,.75f,SoundPriority::Normal);
                    }else if(dungeon){
                        combat("enemies",dungeon->actorId(),ex.foe->health()<=0?"death":"stagger",exCenter,.85f,false,ex.id);
                    }
                    if(i->ticket)target->miss(i->ticket);
                    i=bolts.erase(i);continue;
                }
                // Check hit against adjacent-room vista enemies across an open doorway threshold!
                bool hitVista=false;
                for(auto& ve:vistaEnemies){
                    if(ve.dead || !ve.foe || ve.foe->health()<=0)continue;
                    if(!ve.hasVirtualLos && vistaDest!=ve.destinationRoom)continue;
                    const Vec3 veCenter=ve.worldFoot+Vec3{0.f,ve.height*.52f,0.f};
                    if(!touches(veCenter,segStart,next,ve.radius+.22f+i->radius))continue;
                    if(thrown){beginThrownReturn(veCenter);inv.abrade((*thrown)->item,1);}
                    hitVistaEnemy(ve,i->weapon,true,veCenter,i->velocity,i->ammo,int(std::lround((isRifleBolt?42.f:24.f)*heavyMult)));
                    if(i->ticket)target->miss(i->ticket);
                    i=bolts.erase(i);hitVista=true;break;
                }
                if(hitVista)continue;
                if(coverHit){
                    uint64_t thrownBladeId=0;
                    if(thrown){(*thrown)->returning=true;thrownBladeId=(*thrown)->item;}
                    const float coverDmg=(isRifleBolt?34.f:20.f)*heavyMult;
                    damageArenaCover(coverHit->index,coverDmg,coverHit->point,i->velocity,-1,thrownBladeId);
                    if(i->ticket)target->miss(i->ticket);
                    i=bolts.erase(i);continue;
                }
                if(auto decorHit=hitRoomDecoration(segStart,next,i->radius+.06f)){
                    uint64_t thrownBladeId=0;
                    if(thrown){(*thrown)->returning=true;thrownBladeId=(*thrown)->item;}
                    shatterDecoration(*decorHit,next,i->velocity,-1,thrownBladeId);
                    if(i->ticket)target->miss(i->ticket);
                    i=bolts.erase(i);continue;
                }
                if(pane){
                    if(thrown){(*thrown)->returning=true;inv.abrade((*thrown)->item,1);}
                    if(i->ticket)target->miss(i->ticket);i=bolts.erase(i);shatterGlass(*pane);continue;
                }
                i->p=next;i->age+=boltStepDt;i->remaining-=length(travel);
                const bool inCurrentFloor=dungeon && dungeon->layout.room().walkable(next) &&
                    next.y>=dungeon->layout.room().height(next.x,next.z);
                const bool inOpenVista=dungeon && crossesVista && next.y>=dungeon->layout.room().entry.center.y-.5f;
                if(fraction<1.f || i->remaining<=.001f || (dungeon?(!inCurrentFloor && !inOpenVista):
                    next.y<room.floorAt(next) || next.x<room.minX || next.x>room.maxX || next.z<room.minZ || next.z>room.maxZ)){
                    if(thrown)beginThrownReturn(next);
                    if(fraction<1.f)flash(false,"intercept_spark",next,iron::unit(i->velocity)*-1.f,i->fx);
                    if(i->ticket)target->miss(i->ticket);i=bolts.erase(i);
                }
                else ++i;
            }
            if(dungeon && dungeon->inhabited && target->health()==0){
                dropResidentLoot(false);
                if(surgicalEnabled && activeLivingEnemyCount()==0 && !surgicalEncounterLive)triggerCorpseEvaporation();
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
                float floor=dungeon?dungeon->layout.room().height(pos.x,pos.z)
                           :city?city->layout().current().room.height(pos.x,pos.z)
                                :room.floorAt(pos);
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
                if(living && !isSafeChamber(chamber) && player.champion.witchlight() && dungeon->art.mirror &&
                   !dungeon->inhabited && isDoppelgangerRoom(chamber,dungeon->seed)){
                    const auto& mirror=*dungeon->art.mirror;
                    const auto& witch=l.points[l.count-1];
                    const auto delta=witch.position-mirror.center;
                    if(dot(delta,mirror.inward)>.015f &&
                       lightWeight(witch,mirror.center)*l.transmission(length(delta))>.17f &&
                       dungeon->layout.room().lineOfSight(witch.position,mirror.center+mirror.inward*.035f))
                        shatterGlass({0,mirror.center,length(delta)},true);
                }
                if(living && !isSafeChamber(chamber)){
                    if(dungeon->awakenMirror(dt,motion.head)){
                        emergeDouble(false);
                    }else if(dungeon->art.mirror && !dungeon->inhabited &&
                             !dungeon->awakenedMirrors.contains(chamber.index) &&
                             isDoppelgangerRoom(chamber,dungeon->seed)){
                        // Deliberate doppelganger mirror awakening in curated eligible chambers
                        // (~1.55 s sustained gaze or close inspection facing the mirror).
                        const auto& m=*dungeon->art.mirror;
                        const Vec3 delta=m.center-motion.head.p;
                        const float d=length(delta);
                        const bool inView=d<3.6f && dot(delta,m.inward)<-.08f &&
                            chamber.lineOfSight(motion.head.p,m.center+m.inward*.08f);
                        const bool looking=inView && d<2.45f &&
                            dot(iron::unit(delta),rotate(motion.head.q,{0,0,-1}))>.84f;
                        const bool closeApproach=inView && d<1.55f;
                        if(dungeon->glass.step(dt*1.15f,m,dungeon->light,chamber,motion.head) ||
                           (looking && (dungeon->glass.gaze+=dt*.36f)>=1.55f) ||
                           (closeApproach && (dungeon->glass.gaze+=dt*.68f)>=1.55f)){
                            auto base=chamber.closest(m.center+m.inward*.35f);
                            auto gap=[&](Vec3 p){return std::hypot(p.x-motion.head.p.x,p.z-motion.head.p.z);};
                            if(gap(base)<1.05f){
                                float best=1e8f;
                                for(auto post:chamber.path)if(gap(post)>=1.05f && length(post-m.center)<best){
                                    best=length(post-m.center);base=post;
                                }
                            }
                            dungeon->awakenedMirrors.insert(chamber.index);
                            dungeon->denizen=base;dungeon->denizen.y=chamber.height(base.x,base.z);
                            dungeon->enemyYaw=std::atan2(motion.head.p.x-base.x,motion.head.p.z-base.z);
                            dungeon->inhabited=true;dungeon->awaitingSpawn=false;dungeon->awaitingApproach=false;
                            dungeon->enemyHeight=1.68f;dungeon->bodyClearance=.76f;dungeon->clearance=1.8f;
                            dungeon->previousPlayer=motion.head.p;dungeon->patrolEntry=motion.head.p;dungeon->patrolPost=base;
                            dungeon->awareness.lastSeen=motion.head.p;dungeon->awareness.remembered=LightBehaviour::Pursue;dungeon->awareness.memory=3.f;
                            dungeon->attack.interrupt();dungeon->attack.rest=1.05f;
                            emergeDouble(false);
                        }
                    }
                }
                const auto previousMode=dungeon->reaction.mode;
                const auto previousPos=dungeon->denizen;
                const double previousPhase=dungeon->phase;
                // Advance corpse gibbing -> corpse settle and post-combat black ash evaporation timers.
                if(dungeon->inhabited && target && target->health()==0){
                    leadDeathTime=std::min(4.f,leadDeathTime+dt);
                    if(leadEvaporating && !leadEvaporated){
                        leadEvapTime+=dt;
                        if(leadEvapTime>=kCorpseEvapDuration){
                            leadEvapTime=kCorpseEvapDuration;leadEvaporating=false;leadEvaporated=true;
                        }
                    }
                }else{
                    leadDeathTime=0.f;leadEvaporating=false;leadEvapTime=0.f;leadEvaporated=false;
                }
                if(dungeon->partner && partnerTarget && partnerTarget->health()==0){
                    partnerDeathTime=std::min(4.f,partnerDeathTime+dt);
                    if(partnerEvaporating && !partnerEvaporated){
                        partnerEvapTime+=dt;
                        if(partnerEvapTime>=kCorpseEvapDuration){
                            partnerEvapTime=kCorpseEvapDuration;partnerEvaporating=false;partnerEvaporated=true;
                        }
                    }
                }else{
                    partnerDeathTime=0.f;partnerEvaporating=false;partnerEvapTime=0.f;partnerEvaporated=false;
                }
                if(living && dungeon->enemyPresent()){
                    const auto& actor=attacks.at("actors").at(dungeon->actorId());
                    if(dungeon->mimic.active>=0)leadMimicAwakenAge+=tacticalDt;
                    float moveDt=tacticalDt;
                    const std::string leadPsxId=psxEnemyId(dungeon->residentKey(false),0);
                    const bool leadIsHound=surgical::isHoundOrBeastSpecies(
                        leadPsxId.empty()?std::string_view(dungeon->actorId(false)):std::string_view(leadPsxId));
                    const bool actorHasRanged=actor.at("attack").contains("pattern");
                    const bool leadUseRanged=surgicalEnabled?(!leadIsHound && actorHasRanged):actorHasRanged;
                    if(surgicalEnabled){
                        // In surgical mode, enemies respond immediately to gunfire or direct LOS
                        // across the full room (up to 14 m) — no slow walking or passive kiting!
                        if(dungeon->awaitingApproach && tacticalDt>0.f){
                            const auto& room=dungeon->layout.room();
                            const float hd=std::hypot(dungeon->denizen.x-motion.head.p.x,dungeon->denizen.z-motion.head.p.z);
                            const bool alerted=surgicalEncounterLive || gunfireAlertTimer>0.f ||
                                (target && target->health()<target->maximumHealth());
                            if(alerted || (hd<12.5f && room.lineOfSight(dungeon->denizen+Vec3{0,1.f,0},motion.head.p))){
                                surgicalIdleApproachTimer+=tacticalDt;
                                if(alerted || surgicalIdleApproachTimer>=.45f){
                                    dungeon->awaitingApproach=false;
                                }
                            }
                        }
                        if(auto* st=surgicalEncounter.slotStateMut(0); st && st->alive()){
                            const auto& arch=st->archetype;
                            moveDt*=st->speedMultiplier();
                            auto& run=*dungeon;
                            const auto& room=run.layout.room();
                            const Vec3 toEnemy{run.denizen.x-motion.head.p.x,0.f,run.denizen.z-motion.head.p.z};
                            const float dist=length(toEnemy);
                            const bool leadPrefersRanged=!leadIsHound && (arch.prefersRanged || actorHasRanged);
                            const bool preparingAttack=(run.attack.seconds>=0.f || run.attack.rest<=.95f);
                            const bool hasLos=room.lineOfSight(run.denizen+Vec3{0,1.f,0},motion.head.p);
                            const bool alertedByRanged=gunfireAlertTimer>0.f || st->struck_by_player ||
                                                       (target && target->health()<target->maximumHealth());
                            // All-range archetype steering in surgical mode (up to 14 m!):
                            // - Ranged/caster/spitter strafes & fires deliberately across 2.2-11.5 m
                            // - Hounds/beasts & Melee Duelists/Skirmishers/Brutes/Crawlers sprint,
                            //   flank-weave, or pounce across rooms to punish long-range kiting!
                            if(dist>.1f && dist<14.0f && (hasLos || alertedByRanged) &&
                               st->stagger_timer_s<=0.f && !target->exposed()){
                                // Always step awareness & reaction so enemyAttacks() sees Pursue and fires!
                                const Vec3 eye=run.enemyCenter();
                                const float torsoY=std::clamp(eye.y,motion.head.p.y-.82f,motion.head.p.y-.24f);
                                run.reaction=run.awareness.step(tacticalDt,run.isDouble()?6:run.speciesAt(run.residentKey()),
                                    run.light,eye,{motion.head.p.x,torsoY,motion.head.p.z},hasLos);
                                if(run.reaction.mode==LightBehaviour::Idle){
                                    run.reaction.mode=LightBehaviour::Pursue;
                                    run.awareness.remembered=LightBehaviour::Pursue;
                                    run.awareness.lastSeen=motion.head.p;
                                    run.awareness.memory=std::max(run.awareness.memory,3.5f);
                                }
                                const Vec3 outDir=toEnemy*(1.f/dist);
                                const Vec3 tangent{-outDir.z*leadOrbitSign,0.f,outDir.x*leadOrbitSign};
                                Vec3 desiredMove{};
                                float rushSpeed=1.42f;
                                bool overrideSteer=false;
                                if(st->crawl_surface==surgical::CrawlSurface::LeftWall ||
                                   st->crawl_surface==surgical::CrawlSurface::RightWall){
                                    // Wall-mounted lead crawler strictly clings to its verified solid masonry wall;
                                    // if advancing would leave the wall end or cross an open doorway, ground to floor!
                                    if(auto wall=findVerifiedSolidWall(room,run.denizen,.46f)){
                                        if(dist>1.35f && moveDt>0.f){
                                            const float alongSign=(iron::dot(toEnemy*-1.f,wall->tangent)>=0.f)?1.f:-1.f;
                                            const float stepLen=std::min(.26f,moveDt*1.45f);
                                            const Vec3 cand=room.walk(run.denizen,run.denizen+wall->tangent*(alongSign*stepLen));
                                            if(auto nextWall=findVerifiedSolidWall(room,cand,.44f)){
                                                run.denizen=nextWall->wallPoint+nextWall->inwardNormal*.18f;
                                                if(!room.walkable(run.denizen))run.denizen=nextWall->wallPoint+nextWall->inwardNormal*.26f;
                                                run.denizen.y=room.height(run.denizen.x,run.denizen.z);
                                                run.gait=1.f;
                                                run.phase+=moveDt;
                                                validateCrawlerSurface(room,run.denizen,run.enemyYaw,*st,.46f);
                                            }else if(dist>4.5f){
                                                // Beyond ambush range at a wall end -> drop cleanly to floor to pursue;
                                                // within ambush range hold perch strictly on the solid masonry wall!
                                                st->groundToFloor(room.height(run.denizen.x,run.denizen.z));
                                            }
                                        }
                                        moveDt=0.f;
                                    }else{
                                        st->groundToFloor(room.height(run.denizen.x,run.denizen.z));
                                    }
                                }else if(leadPrefersRanged){
                                    if(dist<2.20f){
                                        desiredMove=iron::unit(outDir*1.4f+tangent*.55f,outDir);
                                        rushSpeed=1.55f;
                                        overrideSteer=true;
                                    }else if(dist>8.5f){
                                        desiredMove=iron::unit(outDir*-1.3f+tangent*.55f,outDir*-1.f);
                                        rushSpeed=1.65f;
                                        overrideSteer=true;
                                    }else{
                                        desiredMove=tangent;
                                        rushSpeed=1.25f;
                                        overrideSteer=true;
                                    }
                                }else if(!preparingAttack && run.attack.rest>.95f && dist<1.35f &&
                                         (arch.archetype==surgical::EnemyArchetype::Duelist ||
                                          arch.archetype==surgical::EnemyArchetype::Skirmisher)){
                                    // Brief footwork step-back during post-strike recovery without fleeing out of combat
                                    desiredMove=iron::unit(outDir*.75f+tangent*.85f,tangent);
                                    rushSpeed=1.35f;
                                    overrideSteer=true;
                                }else if((dist>2.2f || preparingAttack) && dist>(st->isWallOrCeilingCrawling()?1.35f:arch.preferredMeleeDistM)+.06f){
                                    // Aggressive gap-closing sprint / pounce / flank cut at mid & long range (> 2.2 m),
                                    // and decisive melee close-in when preparing a close-quarters strike!
                                    const bool isSkirmishOrCrawler=
                                        leadIsHound ||
                                        arch.archetype==surgical::EnemyArchetype::Skirmisher ||
                                        st->isWallOrCeilingCrawling() ||
                                        surgical::isWallCrawlerSpecies(leadPsxId);
                                    const bool isBrute=(arch.archetype==surgical::EnemyArchetype::Brute);
                                    if(dist>2.2f){
                                        const float weave=(isSkirmishOrCrawler?.52f:(isBrute?.18f:.36f));
                                        desiredMove=iron::unit(outDir*-1.55f+tangent*weave,outDir*-1.f);
                                        // Fast leaper/hound/crawler pounce across 2.4-6.5 m, relentless sprint beyond!
                                        if(isSkirmishOrCrawler)rushSpeed=(dist>=2.4f && dist<=6.5f)?3.10f:2.55f;
                                        else if(isBrute)rushSpeed=1.78f;
                                        else rushSpeed=2.25f;
                                        if(alertedByRanged)rushSpeed*=1.12f;
                                    }else{
                                        desiredMove=iron::unit(outDir*-1.75f+tangent*.18f,outDir*-1.f);
                                        rushSpeed=1.48f;
                                    }
                                    overrideSteer=true;
                                }
                                if(overrideSteer && moveDt>0.f){
                                    const float stepLen=std::min(.34f,moveDt*rushSpeed);
                                    const Vec3 prev=run.denizen;
                                    Vec3 cand=room.walk(prev,prev+desiredMove*stepLen);
                                    cand.y=room.height(cand.x,cand.z);
                                    if(length(cand-prev)<stepLen*.25f)leadOrbitSign=-leadOrbitSign;
                                    run.denizen=cand;
                                    run.enemyYaw=std::atan2(motion.head.p.x-run.denizen.x,motion.head.p.z-run.denizen.z);
                                    run.gait=std::clamp(length(cand-prev)/std::max(.001f,stepLen),0.f,1.f);
                                    run.phase+=moveDt*std::max(run.gait,.35f);
                                    moveDt=0.f;
                                }
                            }
                        }
                    }
                    if(moveDt>0.f)
                        dungeon->updateEnemy(moveDt,motion.head.p,trackedHead,leadUseRanged,target->exposed());
                }
                if(dungeon->enemyPresent() && dungeon->wounds.contains(dungeon->residentKey()))rememberWound();
                if(dungeon->enemyPresent() && living){
                    const auto& run=*dungeon;const auto id=run.actorId();
                    const auto& actor=attacks.at("actors").at(id);
                    const Pose pose{run.denizen,iron::angles(run.enemyYaw)};
                    const float speed=dt>0?length(run.denizen-previousPos)/dt:0.f;
                    const float power=balance.enemy(id).at("actions").at("attack").at("power").get<float>();
                    const double period=0.8;
                    if(run.gait>.10f && run.attack.seconds<0 && target->staggerSeconds()<0 && period>0){
                        for(const auto& event:actor.at("movement").at("events")){
                            const double onset=std::fmod(event.at("frame").get<double>()/30.,period);
                            const auto before=std::floor((previousPhase-onset)/period);
                            const auto after=std::floor((run.phase-onset)/period);
                            if(after<=before)continue;
                            const auto point=enemySocket(run,pose,residentStage(),-1,false,event.at("socket"),run.phase,run.gait);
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
                        const auto point=enemySocket(run,pose,residentStage(),-1,false,event.at("socket"),run.phase,run.gait,stagger);
                        flash(false,fx,point,point-motion.head.p,{speed,power,float(onset)});
                    }
                }
                if(!dungeon->awaitingApproach)enemyAttacks(tacticalDt);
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
                surgicalBulletTime.onPlayerDamaged();
                if(wasSpell)runeCaster.reset();
                foley("hurt",motion.head.p,.85f,SoundPriority::Foreground);
                if(dungeon)rupture(body({0,-.28f,-.16f}),{0,0,0},dungeon->layout.room().height(motion.head.p.x,motion.head.p.z),2);
                if(!player.champion.alive()){
                    if(hubLoop.enabled && dungeon){
                        beginDungeonDeathScreen();
                    }else{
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
            if(!grip[other].bracing || player.weapon(h).empty() ||
               (!grip[h].bladeFlex.ready && !grip[h].spring.initialized()))continue;
            const auto brace=support(h);
            if(!brace)continue;
            auto socket=grip[h].bladeFlex.ready
                ?grip[h].bladeFlex.point(brace->first)
                :grip[h].spring.point(brace->first);
            const auto& weapon=profile(h);
            if(weapon.contains("feed") && weapon.at("feed").at("working")=="pump")
                socket=socket+rotate(grip[h].displayed.q,{0,0,.10f*grip[h].cock.progress});
            const auto adjustment=socket-hands[other]->p;
            if(input[other].grip)input[other].grip->p=input[other].grip->p+adjustment;
            if(input[other].aim)input[other].aim->p=input[other].aim->p+adjustment;
            for(auto& joint:input[other].optical)if(joint.positionValid)joint.pose.p=joint.pose.p+adjustment;
        }
        if(city)syncCityLightingAndArt();
        auto avatarInput=input;
        auto hasOpticalHand=[](const hands::Input& in){
            for(const auto& j:in.optical)if(j.positionValid)return true;
            return false;
        };
        for(int h=0;h<2;++h){
            if(hasOpticalHand(avatarInput[h]) || !avatarInput[h].grip)continue;
            const auto heldId=inv.at(Place::Hand,h);
            if(heldId && !grip[h].drag){
                const auto& key=inv.items().at(heldId).key;
                const auto& def=inv.definition(key);
                if(def.kind==Kind::Weapon){
                    const auto& w=profiles.at("weapons").at(key);
                    const float sign=h?1.f:-1.f;
                    const auto q=avatarInput[h].aim && iron::valid(avatarInput[h].aim->q)
                        ?iron::normalized(avatarInput[h].aim->q)
                        :iron::normalized(avatarInput[h].grip->q);
                    if(w.at("role")=="ranged"){
                        avatarInput[h].squeeze=std::max(avatarInput[h].squeeze,.96f);
                        avatarInput[h].thumbTouched=true;
                        avatarInput[h].triggerTouched=true;
                        if(w.at("family")=="pistol" || w.at("family")=="rifle"){
                            // Seat the curled PSX palm/fingers squarely around the revolver/rifle grip
                            // with the index pad aligned cleanly at the trigger (zero weaponPose drift).
                            const Vec3 shift=iron::rotate(q,{sign*.011f,-.002f,.011f});
                            avatarInput[h].grip->p=avatarInput[h].grip->p+shift;
                            if(avatarInput[h].aim)avatarInput[h].aim->p=avatarInput[h].aim->p+shift;
                        }
                    }else{
                        avatarInput[h].squeeze=std::max(avatarInput[h].squeeze,.96f);
                        avatarInput[h].trigger=std::max(avatarInput[h].trigger,.94f);
                        avatarInput[h].thumbTouched=true;
                        // 2H polearms extend along -Z (like rifles); 1H swords rotate +pi/2 through fist.
                        const Vec3 shift=def.twoHanded
                            ?iron::rotate(q,{sign*.011f,-.002f,.011f})
                            :iron::rotate(q,{sign*.013f,.004f,.016f});
                        avatarInput[h].grip->p=avatarInput[h].grip->p+shift;
                        if(avatarInput[h].aim)avatarInput[h].aim->p=avatarInput[h].aim->p+shift;
                    }
                }
            }else if(grip[h].bracing){
                avatarInput[h].squeeze=std::max(avatarInput[h].squeeze,.92f);
                avatarInput[h].trigger=std::max(avatarInput[h].trigger,.88f);
                avatarInput[h].thumbTouched=true;
            }
        }
        const float avatarFloorY=dungeon?dungeon->layout.room().height(motion.head.p.x,motion.head.p.z)
            :city?city->layout().current().room.height(motion.head.p.x,motion.head.p.z)
                 :room.floorAt(motion.head.p);
        avatar.update(player,avatarInput,motion.head.p,bodyRotation(),paused && !deathMenu?0.f:dt,avatarFloorY);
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
            const float leverFrac=std::max(g.rifleLever.progress(),g.leverOpenProgress);
            if(leverFrac>0.f){
                // f21..f32 (11/23): lever opens to peak throw;
                // f32..f44 (11/23..1.0): lever pulls closed while cylinder finishes +360/cap turn.
                const float rearmFrac=g.leverReachedFullOpen
                    ?((11.f/23.f)+(12.f/23.f)*std::clamp(1.f-leverFrac,0.f,1.f))
                    :((11.f/23.f)*std::clamp(leverFrac,0.f,1.f));
                return weapon.clipFrame("rearm",rearmFrac);
            }
        }
        return weapon.clipFrame("rest",0);
    }
    template<class Point,class Normal>
    void drawHeldRelic(const RelicWeapon& weapon,int h,const Item& item,float frame,
                       Point worldPoint,Normal worldNormal,bool reflected,Vec3 tint){
        const auto& g=grip[h];
        const bool rigid=paused || item.carriedOnly || g.drag || !g.spring.initialized();
        const bool useBladeFlex=!rigid && g.bladeFlex.ready;
        const auto pose=weaponPose(h);
        const auto finger=avatar.poses()[h].bones[hands::IndexProx].pose.p;
        const float t=1.f-g.spinTime/.48f;
        const auto spin=hands::axisAngle(rotate(g.displayed.q,{1,0,0}),
                                         g.spinTime>0?2*iron::pi*t*t*(3-2*t):0);
        const bool mirror=mirrorRelicPistol(h,item.key);
        const bool rearmCommitted=!(g.clip.empty() && std::max(g.rifleLever.progress(),g.leverOpenProgress)>0.f);
        auto position=[&](Vec3 p){
            p=mirrorLocal(p,mirror);
            auto v=rigid?hands::apply(pose,p):(useBladeFlex?g.bladeFlex.point(p):g.spring.point(p));
            return g.spinTime>0?finger+rotate(spin,v-finger):v;
        };
        weapon.draw(relicGeometry,frame,[&](Vec3 p){return worldPoint(position(p));},
            [&](Vec3 p,Vec3 n){
                p=mirrorLocal(p,mirror);n=mirrorLocal(n,mirror);
                auto v=rigid?rotate(pose.q,n):(useBladeFlex?g.bladeFlex.normal(p,n):g.spring.direction(p,n));
                if(g.spinTime>0)v=rotate(spin,v);
                return worldNormal(p,v);
            },reflected!=mirror,tint,item.cylinderIndex,rearmCommitted);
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
            ++legacyAssetDraws;
            art.draw(armour,asset,pose,1,false,player.fabricCondition(part));
        }
        tarnish(armour,first);
        const auto& skin=avatar.mesh();
        const auto* sleeves=psxWearable(player.armourMesh(BodyPart::Arms));
        if(sleeves)drawPsxSleeves(relicGeometry,*sleeves,avatar,copy,true,tint);
        const bool usePsxArms=psx && psx->hasPlayerArms();
        if(usePsxArms){
            auto copyNormal=[&](Vec3 world,Vec3 direction){
                const float sideTurn=iron::rotate(undo,world-eye).x>0?swing*.85f:-swing*.34f;
                auto n=iron::rotate(undo,direction);n.x=-n.x;
                return iron::unit(iron::rotate(pose.q,iron::rotate(iron::angles(0,sideTurn),n)),{0,1,0});
            };
            for(int side=0;side<2;++side){
                psx->playerArm(side).drawPosed(
                    relicGeometry,avatar.skeleton(),avatar.poses()[size_t(side)],
                    copy,copyNormal,true,tint);
            }
        }
        const size_t startIdx=usePsxArms?avatar.bareVertexCount():0u;
        const size_t count=sleeves?avatar.bareVertexCount():skin.size();
        for(size_t i=startIdx;i<count;i+=3){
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
            ++legacyAssetDraws;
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
        const auto vital=facingEye(armourSpot(int(BodyPart::Head))+rotate(pack.q,{0,-.304f,.021f}));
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
            const auto raised=center+Vec3{0,.0026f,0};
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
    // Engraved glowing runes seated STRICTLY FLUSH inside the physically carved receiver
    // bullet-glyph channels on both sides of lever-action rifles (depth-tested, zero floating overlay):
    // - Bright color-coded glowing letters + emissive underline pips for each loaded cartridge
    // - Dim/hollow engraved frame marks for empty niches (warmly highlighted when lever is locked open)
    static void drawRifleEngravedGlyphs(WorldMesh& mesh,Pose weapon,Vec3 mountRight,Vec3 mountLeft,
                                        const std::vector<Ammo>& magazine,int capacity,
                                        bool chambered,bool breechOpen,float authoredSpacing=0.f){
        static constexpr std::array<char,5> mark{'P','H','C','B','A'};
        const int slots=std::max(capacity,int(magazine.size()));
        if(slots<=0)return;
        const float spacing=authoredSpacing>.003f
            ?authoredSpacing
            :std::clamp(.110f/float(std::max(1,slots)),.0086f,.0145f);
        const float scale=std::clamp(spacing/.0145f,.62f,1.0f);
        const float px=.00135f*scale;
        const float letterCenterY=4.5f*px; // lettering::line draws [y+0.5*px .. y-9.5*px]
        const Vec3 emptyColor=breechOpen?Vec3{.56f,.42f,.20f}:Vec3{.26f,.22f,.18f};
        auto emitEmissiveQuad=[&](Pose frame,float cx,float cy,float hw,float hh,Vec3 col){
            const Vec3 p0=hands::apply(frame,{cx-hw,cy-hh,0.f});
            const Vec3 p1=hands::apply(frame,{cx+hw,cy-hh,0.f});
            const Vec3 p2=hands::apply(frame,{cx+hw,cy+hh,0.f});
            const Vec3 p3=hands::apply(frame,{cx-hw,cy+hh,0.f});
            for(const auto& v:{p0,p1,p2,p0,p2,p3})mesh.push_back({v,col,0.f,0.f,3.f});
        };
        for(float side:{-1.f,1.f}){
            // Use the exact MD3 receiver channel tags directly (flush +1.5 mm off solid receiver cheek walls).
            const Vec3 face=(side>0.f)?mountRight:mountLeft;
            // +side * pi/2 aligns frame +Z outward (+X right / -X left) and frame +X viewer-right,
            // so glyphs face outward and read cleanly left-to-right on BOTH receiver sides.
            const auto orientation=iron::compose(weapon.q,hands::axisAngle({0,1,0},side*iron::pi*.5f));
            const Pose frame{hands::apply(weapon,face),orientation};
            for(int i=0;i<slots;++i){
                const float xOff=(float(i)-.5f*float(slots-1))*spacing;
                Pose cell=frame;
                cell.p=hands::apply(frame,{xOff,0.f,0.f});
                if(i<int(magazine.size())){
                    const auto type=magazine[size_t(i)];
                    const char label[2]{mark.at(size_t(type)),0};
                    const Vec3 rawCol=loadType(type).colour;
                    const Vec3 glowCol{std::min(1.f,rawCol.x*1.18f+.08f),
                                       std::min(1.f,rawCol.y*1.18f+.08f),
                                       std::min(1.f,rawCol.z*1.18f+.08f)};
                    gothicLine(mesh,cell,label,letterCenterY,0.f,px,glowCol);
                    // Flush glowing underline bar seated below each rune.
                    emitEmissiveQuad(frame,xOff,-.0062f*scale,.0040f*scale,.0011f*scale,glowCol);
                    if(i==0 && chambered){
                        emitEmissiveQuad(frame,xOff,.0066f*scale,.0042f*scale,.0010f*scale,{1.f,.88f,.42f});
                    }
                }else{
                    // Dim/hollow engraved empty-slot frame seated flush on receiver side.
                    const float hw=.0040f*scale,hh=.0056f*scale,t=.00075f*scale;
                    emitEmissiveQuad(frame,xOff,-hh,hw,t,emptyColor);
                    emitEmissiveQuad(frame,xOff,+hh,hw,t,emptyColor);
                    emitEmissiveQuad(frame,xOff-hw,0.f,t,hh,emptyColor);
                    emitEmissiveQuad(frame,xOff+hw,0.f,t,hh,emptyColor);
                }
            }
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
        if(definition.cylinder){
            const bool exposed=item.breechOpen || (hand>=0 && grip[hand].breechVisual>.15f);
            if(exposed){
                const auto cylinder=model->tag("tag_cylinder",frame).value_or(pistolCylinderPivot(gun));
                const auto& mechanism=model->entry.at("mechanism");
                const float outer=mechanism.value("drum_radius_m",0.040f);
                const float defaultRear=mechanism.contains("drum_length_m")
                    ?(mechanism.at("drum_length_m").get<float>()*.5f+.0034f)
                    :((.024f+.0034f)*mechanism.value("cylinder_scale",1.f));
                const float rearOffset=mechanism.value("primer_offset_m",defaultRear);
                const float radius=mechanism.value("chamber_ring_radius_m",.62f*outer);
                const int capacity=definition.magazineCapacity;
                const float chord=2.f*radius*std::sin(iron::pi/float(std::max(1,capacity)));
                const float bore=std::min({.20f*outer,.28f*chord,.68f*iron::pi*radius/float(std::max(1,capacity))*.78f});
                const int first=pistol::headSlot(item.cylinderIndex,item.headAhead,capacity);
                const bool rearmCommitted=!(hand>=0 && grip[hand].clip.empty() &&
                    std::max(grip[hand].rifleLever.progress(),grip[hand].leverOpenProgress)>0.f);
                const auto base=model->cylinderBaseIndex(frame,item.cylinderIndex,rearmCommitted);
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
                    // Chamber 0 sits dead-center at 12 o'clock (+Y native), matching build_pistols.py
                    // & build_rifles.py for all 6 capacities {4, 5, 6, 8, 10, 12}.
                    const float angle=2*iron::pi*float(slot)/capacity;
                    const Vec3 center{radius*std::sin(angle),radius*std::cos(angle),rearOffset};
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
        }
        if(Inventory::leverRifle(item.key)){
            const auto& cs=gun.at("contacts");
            const Vec3 mR=cs.contains("glyphMountRight")?vec(cs.at("glyphMountRight")):vec(cs.at("glyphMount"));
            const Vec3 mL=cs.contains("glyphMountLeft")?vec(cs.at("glyphMountLeft")):Vec3{-std::abs(mR.x),mR.y,mR.z};
            drawRifleEngravedGlyphs(mesh,pose,mR,mL,
                                    item.magazine,definition.magazineCapacity,item.chambered,
                                    item.breechOpen,model->glyphChannelSpacingM());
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
        if(Inventory::leverRifle(item.key) && gun.at("contacts").contains("glyphMount")){
            const auto& cs=gun.at("contacts");
            const Vec3 mR=cs.contains("glyphMountRight")?vec(cs.at("glyphMountRight")):vec(cs.at("glyphMount"));
            const Vec3 mL=cs.contains("glyphMountLeft")?vec(cs.at("glyphMountLeft")):Vec3{-std::abs(mR.x),mR.y,mR.z};
            drawRifleEngravedGlyphs(mesh,pose,mR,mL,
                                    item.magazine,definition.magazineCapacity,item.chambered,false);
            return;
        }
        pose.p=hands::apply(pose,definition.pistol?pistolCylinderFace(gun)+offset:vec(gun.at("contacts").at("interceptDisk").at("center")));
        drawChambers(mesh,pose,item,definition.magazineCapacity,definition.pistol,length(offset)>.03f,
                     definition.pistol?pistolChamberRadius(gun,definition.magazineCapacity):.017f,
                     definition.pistol && gun.at("contacts").contains("cylinderOpenSide"),indexPhase);
    }
    void drawRangedAction(int h,bool chambered,WorldMesh& mesh){
        const auto id=inv.at(Place::Hand,h);
        if(id && Inventory::leverRifle(inv.items().at(id).key)){
            const auto& it=inv.items().at(id);
            const auto& cs=profile(h).at("contacts");
            const Vec3 mR=cs.contains("glyphMountRight")?vec(cs.at("glyphMountRight")):vec(cs.at("glyphMount"));
            const Vec3 mL=cs.contains("glyphMountLeft")?vec(cs.at("glyphMountLeft")):Vec3{-std::abs(mR.x),mR.y,mR.z};
            drawRifleEngravedGlyphs(mesh,grip[h].displayed,mR,mL,
                                    it.magazine,inv.definition(it.key).magazineCapacity,chambered,grip[h].leverLockedOpen);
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
    static Pose mapMountPose(Pose sack){
        return {hands::apply(sack,{0.f,.193f,.012f}),sack.q};
    }
    static void drawProceduralFoldingParchment(WorldMesh& flat,Pose mount,float unfold){
        // Clean 1:1 square (0.300 x 0.300 m) quarter-folding vellum fallback (zero static scribble!).
        // Stage 1 (0 -> 0.5): left/right wing flaps unfold from 180 deg -> 0 deg.
        // Stage 2 (0.5 -> 1.0): top half unfolds from 180 deg -> 0 deg around y = 0.150 m.
        const float u=std::clamp(unfold,0.f,1.f);
        const float sideAngle=iron::pi*(1.f-std::clamp(u*2.f,0.f,1.f));
        const float topAngle=iron::pi*(1.f-std::clamp((u-.5f)*2.f,0.f,1.f));
        constexpr float qSize=.150f;
        constexpr Vec3 vellum{.86f,.77f,.58f},vellumBack{.79f,.69f,.50f},crease{.67f,.56f,.38f};
        auto emitPanel=[&](Pose p,float x0,float x1,float y0,float y1,Vec3 col){
            const Vec3 a=hands::apply(p,{x0,y0,0.f}),b=hands::apply(p,{x1,y0,0.f});
            const Vec3 c=hands::apply(p,{x1,y1,0.f}),d=hands::apply(p,{x0,y1,0.f});
            for(const auto& v:{a,b,c, a,c,d})flat.push_back({v,col});
            for(const auto& v:{a,c,b, a,d,c})flat.push_back({v,vellumBack});
        };
        // Bottom-left core quadrant [ -0.150..0, 0..0.150 ] shifted so folded packet centers at x=0
        const float shiftX=(1.f-std::clamp(u*2.f,0.f,1.f))*.075f;
        const Pose base{hands::apply(mount,{shiftX,0.f,0.f}),mount.q};
        emitPanel(base,-qSize,0.f,0.f,qSize,vellum);
        // Bottom-right wing hinged at x=0
        const Pose rightWing{base.p,iron::compose(base.q,hands::axisAngle({0,1,0},-sideAngle))};
        emitPanel(rightWing,0.f,qSize,0.f,qSize,vellum*.98f);
        // Top half hinged along y = qSize
        const Pose topBase{hands::apply(base,{0.f,qSize,.0012f}),iron::compose(base.q,hands::axisAngle({1,0,0},topAngle))};
        emitPanel(topBase,-qSize,0.f,0.f,qSize,vellum*.99f);
        const Pose topRight{topBase.p,iron::compose(topBase.q,hands::axisAngle({0,1,0},-sideAngle))};
        emitPanel(topRight,0.f,qSize,0.f,qSize,vellum*.97f);
        if(u>.95f){
            // Subtle quarter-fold crease lines only (zero static scribble!)
            parchment::stroke(flat,mount,{-.148f,qSize,.0018f},{.148f,qSize,.0018f},.0014f,crease);
            parchment::stroke(flat,mount,{0.f,.002f,.0018f},{0.f,.298f,.0018f},.0014f,crease);
        }
    }
    void drawPackModel(Pose pose,bool unfolded){
        const float foldFrac=open ? psxPackUnfold : 0.f;
        if(psx && psx->hasPickup("trail_sack")){
            const auto& model=psx->pickup("trail_sack");
            Pose sackRender=pose;
            sackRender.q=iron::compose(sackRender.q,iron::angles(iron::pi));
            const float frame=unfolded ? model.clipFrame("unfold",foldFrac) : model.clipFrame("held_folded",0.f);
            model.place(relicGeometry,sackRender,frame);
            if(psx->hasParchmentMap()){
                const auto& mapModel=psx->parchmentMap();
                const float mapFrame=foldFrac<=.001f
                    ?mapModel.clipFrame("folded",0.f)
                    :mapModel.clipFrame("unfold",foldFrac);
                mapModel.place(relicGeometry,mapMountPose(pose),mapFrame);
            }else{
                drawProceduralFoldingParchment(meshes[flatBatch],mapMountPose(pose),foldFrac);
            }
        }else{
            ++legacyAssetDraws;
            art.drawSack(meshes[sackBatch],pose,unfolded);
            drawProceduralFoldingParchment(meshes[flatBatch],mapMountPose(pose),foldFrac);
        }
    }
    struct ParchmentInk {
        WorldMesh local;
        WorldMesh marginLocal;
        int room=-1;
        uint32_t seed=0;
        uint64_t geometry=0;
        size_t explored=0;
        Vec3 currentRoomPos{0.f,.150f,.0048f};
        float currentRoomRadius=.016f;
        bool marginValid=false;
        int marginDistM=-1;
        bool marginArrived=false;
        uint32_t marginSeed=0;
        std::array<int,4> marginXp{};
        bool marginInBounds=false;
        std::array<size_t,4> disciplineVerts{};
        mutable int distCacheFloor=-1;
        mutable uint32_t distCacheSeed=0;
        mutable uint64_t distCacheGeometry=0;
        mutable std::map<int,float> distThrough;
        void reset(){
            local.clear();marginLocal.clear();
            room=-1;marginValid=false;marginInBounds=false;
            disciplineVerts.fill(0);
            distCacheFloor=-1;distThrough.clear();
        }
    } parchmentInk;
    size_t lastMarginScribbleVerts=0;
    bool lastMarginScribblesInBounds=false;
    std::array<size_t,4> lastDisciplineScribbleVerts{};
    static void disciplineStats(const Champion& c,Discipline d,int& rank,int& xp,float& progress){
        xp=c.experience.at(static_cast<size_t>(d));
        rank=c.skillLevel(d);
        if(rank>=15){
            progress=1.f;
        }else if(rank<=0){
            progress=std::clamp(float(xp)/500.f,0.f,1.f);
        }else{
            const int lo=500<<(rank-1);
            const int hi=500<<rank;
            progress=std::clamp(float(xp-lo)/float(std::max(1,hi-lo)),0.f,1.f);
        }
    }
    static std::string_view romanNumeral(int rank){
        static constexpr std::array<std::string_view,16> romans{
            "","I","II","III","IV","V","VI","VII","VIII","IX","X","XI","XII","XIII","XIV","XV"
        };
        return romans.at(size_t(std::clamp(rank,0,15)));
    }
    static float polylineLengthXZ(const std::vector<Vec3>& pts){
        float sum=0.f;
        for(size_t i=1;i<pts.size();++i)
            sum+=std::hypot(pts[i].x-pts[i-1].x,pts[i].z-pts[i-1].z);
        return sum;
    }
    float computeNextFloorDistanceM()const{
        if(!dungeon)return 0.f;
        const auto& layout=dungeon->layout;
        if(layout.complete())return 0.f;
        const int cur=layout.index();
        const int floor=dungeon::DungeonLayout::district(cur);
        const int goal=dungeon::DungeonLayout::bossArenaRoom(floor);
        if(!layout.containsRoom(goal))return 0.f;
        if(cur==goal){
            const auto& ex=layout.room().exit.center;
            const float d=std::hypot(ex.x-motion.head.p.x,ex.z-motion.head.p.z);
            return std::max(0.f,d-.35f);
        }
        auto roomTraversalLen=[&](int id)->float{
            const float stageLen=polylineLengthXZ(layout.stagePath(id));
            const float minLen=(dungeon::DungeonLayout::gallery(id) && dungeon::DungeonLayout::residentRoom(id))?4.8f:1.5f;
            return std::max(stageLen,minLen);
        };
        auto& ink=parchmentInk;
        if(ink.distCacheFloor!=floor || ink.distCacheSeed!=dungeon->seed || ink.distCacheGeometry!=meshSerial){
            ink.distThrough.clear();
            std::map<int,std::vector<int>> adj;
            std::set<int> visited;
            std::queue<int> bfs;
            auto enqueue=[&](int id){
                if(layout.containsRoom(id) && dungeon::DungeonLayout::district(id)==floor && visited.insert(id).second)
                    bfs.push(id);
            };
            enqueue(goal);
            enqueue(cur);
            while(!bfs.empty()){
                const int u=bfs.front();bfs.pop();
                for(int v:{layout.previousRoom(u),layout.nextRoom(u),layout.sideDoor(u),layout.crossroadDoor(u)}){
                    if(v==u || !layout.containsRoom(v) || dungeon::DungeonLayout::district(v)!=floor)continue;
                    adj[u].push_back(v);
                    adj[v].push_back(u);
                    if(visited.insert(v).second)bfs.push(v);
                }
            }
            using Node=std::pair<float,int>;
            std::priority_queue<Node,std::vector<Node>,std::greater<Node>> pq;
            const float goalLen=roomTraversalLen(goal);
            ink.distThrough[goal]=goalLen;
            pq.push({goalLen,goal});
            while(!pq.empty()){
                const auto [d,u]=pq.top();pq.pop();
                if(auto it=ink.distThrough.find(u); it!=ink.distThrough.end() && d>it->second+1e-4f)continue;
                for(int v:adj[u]){
                    const float nd=d+roomTraversalLen(v);
                    auto it=ink.distThrough.find(v);
                    if(it==ink.distThrough.end() || nd<it->second){
                        ink.distThrough[v]=nd;
                        pq.push({nd,v});
                    }
                }
            }
            ink.distCacheFloor=floor;
            ink.distCacheSeed=dungeon->seed;
            ink.distCacheGeometry=meshSerial;
        }
        float best=std::numeric_limits<float>::infinity();
        for(int nb:{layout.previousRoom(cur),layout.nextRoom(cur),layout.sideDoor(cur),layout.crossroadDoor(cur)}){
            if(nb==cur || !layout.containsRoom(nb) || dungeon::DungeonLayout::district(nb)!=floor)continue;
            auto it=ink.distThrough.find(nb);
            if(it==ink.distThrough.end())continue;
            float toGate=roomTraversalLen(cur)*.5f;
            if(const auto gf=layout.room().gateTo(nb)){
                toGate=std::hypot(gf->center.x-motion.head.p.x,gf->center.z-motion.head.p.z);
            }
            best=std::min(best,toGate+it->second);
        }
        if(!std::isfinite(best)){
            if(auto it=ink.distThrough.find(cur); it!=ink.distThrough.end())return std::max(0.f,it->second);
            return 0.f;
        }
        return std::max(0.f,best);
    }
    static float scribbleNoise(uint32_t h){
        h^=h>>16;h*=0x7feb352du;h^=h>>15;h*=0x846ca68bu;h^=h>>16;
        return float(int32_t(h&0xffffu)-32768)/32768.f;
    }
    static void scribbleStroke(WorldMesh& mesh,Vec3 a,Vec3 b,float width,Vec3 ink,
                               uint32_t strokeSeed,float jitter=.0011f,float overshoot=.0016f,int segs=4){
        const Vec3 delta=b-a;
        const float len=std::hypot(delta.x,delta.y);
        if(len<1e-5f)return;
        const Vec3 dir{delta.x/len,delta.y/len,0.f};
        const Vec3 perp{-dir.y,dir.x,0.f};
        const float ovA=overshoot*(.45f+.55f*std::abs(scribbleNoise(strokeSeed^0x11u)));
        const float ovB=overshoot*(.45f+.55f*std::abs(scribbleNoise(strokeSeed^0x29u)));
        const Vec3 start=a-dir*ovA;
        const Vec3 end=b+dir*ovB;
        const int n=std::max(2,segs);
        Vec3 prev=start;
        for(int i=1;i<=n;++i){
            const float t=float(i)/float(n);
            const float env=std::sin(t*iron::pi);
            const float wobble=jitter*env*scribbleNoise(strokeSeed+uint32_t(i)*2654435761u);
            const Vec3 cur=start+(end-start)*t+perp*wobble;
            const float wVar=width*(.88f+.24f*std::abs(scribbleNoise(strokeSeed^uint32_t(i*97+7))));
            parchment::stroke(mesh,{},prev,cur,wVar,ink);
            prev=cur;
        }
    }
    static void scribbleGlyph(WorldMesh& mesh,dungeon::SpecialRoomGlyph glyph,Vec3 c,float r,uint32_t seed){
        using G=dungeon::SpecialRoomGlyph;
        if(glyph==G::None)return;
        const float w=std::clamp(r*.135f,.0011f,.0022f);
        const float j=r*.045f;
        const float ov=r*.055f;
        const auto pt=[&](float ux,float uy){return Vec3{c.x+ux*r,c.y+uy*r,c.z+.0005f};};
        if(glyph==G::Smithy){
            // Hand-sketched Anvil & Hammer in burnt-sienna/rust ink
            constexpr Vec3 rust{.56f,.15f,.07f};
            scribbleStroke(mesh,pt(-.78f,.12f),pt(.68f,.12f),w*1.15f,rust,seed^1u,j,ov,4);   // top face + beak
            scribbleStroke(mesh,pt(-.78f,.12f),pt(-.34f,-.12f),w,rust,seed^2u,j,ov,3);       // tapered horn
            scribbleStroke(mesh,pt(-.34f,-.12f),pt(.58f,-.12f),w,rust,seed^3u,j,ov,3);       // underside
            scribbleStroke(mesh,pt(.68f,.12f),pt(.58f,-.12f),w,rust,seed^4u,j,ov,2);         // heel
            scribbleStroke(mesh,pt(-.18f,-.12f),pt(-.30f,-.58f),w,rust,seed^5u,j,ov,3);      // left waist
            scribbleStroke(mesh,pt(.30f,-.12f),pt(.42f,-.58f),w,rust,seed^6u,j,ov,3);        // right waist
            scribbleStroke(mesh,pt(-.54f,-.58f),pt(.62f,-.58f),w*1.15f,rust,seed^7u,j,ov,4); // flared base
            // Angled smithing hammer hovering above the anvil face
            scribbleStroke(mesh,pt(-.26f,.68f),pt(.46f,.26f),w*.95f,rust,seed^8u,j,ov,3);    // handle
            scribbleStroke(mesh,pt(-.46f,.52f),pt(-.08f,.82f),w*1.35f,rust,seed^9u,j,ov,3);  // hammer head
        }else if(glyph==G::Sewing){
            // Hand-sketched Needle & Looped Thread in deep slate-indigo ink
            constexpr Vec3 indigo{.13f,.24f,.35f};
            scribbleStroke(mesh,pt(-.66f,-.56f),pt(.58f,.62f),w*1.15f,indigo,seed^11u,j,ov,4); // diagonal needle
            // Eye of the needle
            scribbleStroke(mesh,pt(.44f,.48f),pt(.68f,.54f),w*.85f,indigo,seed^12u,j*.7f,0.f,2);
            scribbleStroke(mesh,pt(.68f,.54f),pt(.62f,.72f),w*.85f,indigo,seed^13u,j*.7f,0.f,2);
            scribbleStroke(mesh,pt(.62f,.72f),pt(.44f,.48f),w*.85f,indigo,seed^14u,j*.7f,0.f,2);
            // Flowing S-curve thread tail
            scribbleStroke(mesh,pt(.62f,.56f),pt(.74f,.12f),w*.85f,indigo,seed^15u,j*1.4f,0.f,3);
            scribbleStroke(mesh,pt(.74f,.12f),pt(.20f,-.24f),w*.85f,indigo,seed^16u,j*1.4f,0.f,3);
            scribbleStroke(mesh,pt(.20f,-.24f),pt(.56f,-.64f),w*.85f,indigo,seed^17u,j*1.4f,0.f,3);
            // Two small stitch dashes
            scribbleStroke(mesh,pt(-.62f,.24f),pt(-.36f,.24f),w*.85f,indigo,seed^18u,j*.6f,0.f,2);
            scribbleStroke(mesh,pt(-.20f,.24f),pt(.04f,.24f),w*.85f,indigo,seed^19u,j*.6f,0.f,2);
        }else if(glyph==G::Reliquary){
            // Hand-sketched Pointed Reliquary Niche & Flared Cross in antique ochre-gold ink
            constexpr Vec3 ochre{.54f,.34f,.05f};
            // Pointed gothic arch frame
            scribbleStroke(mesh,pt(-.56f,-.64f),pt(-.56f,.16f),w,ochre,seed^21u,j,ov,3);
            scribbleStroke(mesh,pt(.56f,-.64f),pt(.56f,.16f),w,ochre,seed^22u,j,ov,3);
            scribbleStroke(mesh,pt(-.56f,.16f),pt(0.f,.76f),w,ochre,seed^23u,j,ov,3);
            scribbleStroke(mesh,pt(.56f,.16f),pt(0.f,.76f),w,ochre,seed^24u,j,ov,3);
            scribbleStroke(mesh,pt(-.64f,-.64f),pt(.64f,-.64f),w*1.1f,ochre,seed^25u,j,ov,3);
            // Central flared reliquary cross
            scribbleStroke(mesh,pt(0.f,.44f),pt(0.f,-.44f),w*1.25f,ochre,seed^26u,j*.8f,ov,3);
            scribbleStroke(mesh,pt(-.34f,.06f),pt(.34f,.06f),w*1.25f,ochre,seed^27u,j*.8f,ov,3);
        }else if(glyph==G::NextFloor){
            // Hand-sketched Descending Steps + Bold Down-Chevron in oxblood-crimson ink
            constexpr Vec3 crimson{.54f,.08f,.09f};
            // 3 descending stair risers
            scribbleStroke(mesh,pt(-.70f,.54f),pt(-.22f,.54f),w*1.1f,crimson,seed^31u,j,ov,2);
            scribbleStroke(mesh,pt(-.22f,.54f),pt(-.22f,.20f),w*1.1f,crimson,seed^32u,j,ov,2);
            scribbleStroke(mesh,pt(-.22f,.20f),pt(.24f,.20f),w*1.1f,crimson,seed^33u,j,ov,2);
            scribbleStroke(mesh,pt(.24f,.20f),pt(.24f,-.14f),w*1.1f,crimson,seed^34u,j,ov,2);
            scribbleStroke(mesh,pt(.24f,-.14f),pt(.70f,-.14f),w*1.1f,crimson,seed^35u,j,ov,2);
            // Bold downward descent chevron beneath the stairs
            scribbleStroke(mesh,pt(-.46f,-.30f),pt(0.f,-.74f),w*1.30f,crimson,seed^36u,j,ov,3);
            scribbleStroke(mesh,pt(.46f,-.30f),pt(0.f,-.74f),w*1.30f,crimson,seed^37u,j,ov,3);
        }
    }
    static void scribbleChar(WorldMesh& mesh,char ch,Vec3 c,float h,float strokeW,Vec3 ink,uint32_t seed){
        const float w=h*.62f;
        const float j=h*.026f;
        const float ov=h*.032f;
        uint32_t si=1u;
        auto seg=[&](float x0,float y0,float x1,float y1,float wm=1.f){
            const Vec3 a{c.x+x0*w,c.y+y0*h,c.z};
            const Vec3 b{c.x+x1*w,c.y+y1*h,c.z};
            scribbleStroke(mesh,a,b,strokeW*wm,ink,seed^(si++*131u),j,ov,2);
        };
        switch(ch){
        case '0':
            seg(-.38f,.44f,.38f,.44f);
            seg(.38f,.44f,.38f,-.44f);
            seg(.38f,-.44f,-.38f,-.44f);
            seg(-.38f,-.44f,-.38f,.44f);
            seg(-.26f,-.30f,.26f,.30f,.78f);
            break;
        case '1':
            seg(-.22f,.24f,.06f,.46f,.92f);
            seg(.06f,.46f,.06f,-.46f,1.08f);
            seg(-.24f,-.46f,.30f,-.46f,.90f);
            break;
        case '2':
            seg(-.38f,.34f,.36f,.44f);
            seg(.36f,.44f,.36f,.08f);
            seg(.36f,.08f,-.38f,-.44f);
            seg(-.38f,-.44f,.40f,-.44f);
            break;
        case '3':
            seg(-.36f,.44f,.36f,.44f);
            seg(.36f,.44f,-.10f,.04f);
            seg(-.10f,.04f,.38f,-.12f);
            seg(.38f,-.12f,-.36f,-.44f);
            break;
        case '4':
            seg(-.36f,.46f,-.36f,-.04f);
            seg(-.36f,-.04f,.42f,-.04f);
            seg(.24f,.46f,.24f,-.46f,1.08f);
            break;
        case '5':
            seg(.38f,.44f,-.34f,.44f);
            seg(-.34f,.44f,-.36f,.04f);
            seg(-.36f,.04f,.38f,-.04f);
            seg(.38f,-.04f,-.36f,-.44f);
            break;
        case '6':
            seg(.32f,.44f,-.36f,.34f);
            seg(-.36f,.34f,-.36f,-.44f);
            seg(-.36f,-.44f,.38f,-.44f);
            seg(.38f,-.44f,.38f,-.02f);
            seg(.38f,-.02f,-.34f,.02f);
            break;
        case '7':
            seg(-.40f,.44f,.40f,.44f);
            seg(.40f,.44f,-.18f,-.46f,1.08f);
            seg(-.06f,.02f,.28f,.02f,.82f);
            break;
        case '8':
            seg(-.34f,.44f,.34f,.44f);
            seg(.34f,.44f,-.36f,-.44f);
            seg(-.36f,-.44f,.36f,-.44f);
            seg(.36f,-.44f,-.34f,.44f);
            break;
        case '9':
            seg(.36f,.04f,-.36f,.04f);
            seg(-.36f,.04f,-.36f,.44f);
            seg(-.36f,.44f,.36f,.44f);
            seg(.36f,.44f,.36f,-.46f,1.08f);
            break;
        case '~':
            seg(-.44f,-.06f,-.14f,.15f,.95f);
            seg(-.14f,.15f,.14f,-.15f,.95f);
            seg(.14f,-.15f,.44f,.06f,.95f);
            break;
        case 'M':
            seg(-.42f,-.46f,-.42f,.46f);
            seg(-.42f,.46f,0.f,-.04f);
            seg(0.f,-.04f,.42f,.46f);
            seg(.42f,.46f,.42f,-.46f);
            break;
        case 'F':
            seg(-.36f,-.46f,-.36f,.46f,1.08f);
            seg(-.36f,.46f,.38f,.46f);
            seg(-.36f,.02f,.24f,.02f,.94f);
            break;
        case 'N':
            seg(-.38f,-.46f,-.38f,.46f);
            seg(-.38f,.46f,.38f,-.46f);
            seg(.38f,-.46f,.38f,.46f);
            break;
        case 'P':
            seg(-.36f,-.46f,-.36f,.46f,1.08f);
            seg(-.36f,.46f,.34f,.42f);
            seg(.34f,.42f,.34f,.04f);
            seg(.34f,.04f,-.36f,.02f);
            break;
        case 'W':
            seg(-.44f,.46f,-.24f,-.46f);
            seg(-.24f,-.46f,0.f,.08f);
            seg(0.f,.08f,.24f,-.46f);
            seg(.24f,-.46f,.44f,.46f);
            break;
        case 'I':
            seg(0.f,.46f,0.f,-.46f,1.06f);
            seg(-.22f,.46f,.22f,.46f,.85f);
            seg(-.22f,-.46f,.22f,-.46f,.85f);
            break;
        case 'V':
            seg(-.38f,.46f,0.f,-.46f,1.04f);
            seg(.38f,.46f,0.f,-.46f,1.04f);
            break;
        case 'X':
            seg(-.38f,.46f,.38f,-.46f,1.04f);
            seg(.38f,.46f,-.38f,-.46f,1.04f);
            break;
        case '-':
            seg(-.26f,0.f,.26f,0.f,.85f);
            break;
        case '.':
            seg(-.09f,-.36f,.09f,-.30f,1.1f);
            break;
        default: break;
        }
    }
    static float scribbleText(WorldMesh& mesh,std::string_view text,Vec3 leftCenter,
                              float h,float advance,float strokeW,Vec3 ink,uint32_t seed){
        float x=leftCenter.x;
        for(size_t i=0;i<text.size();++i){
            const char ch=text[i];
            if(ch!=' '){
                scribbleChar(mesh,ch,{x+advance*.45f,leftCenter.y,leftCenter.z},h,strokeW,ink,
                             seed^uint32_t((i+1)*2654435761u)^uint32_t(unsigned(ch)*97u));
            }
            x+=advance;
        }
        return x;
    }
    void buildParchmentMarginNotes(Vec3 surfaceCenter,float zInk,float distM){
        auto& ink=parchmentInk;
        const bool arrived=distM<=.5f;
        const int roundedM=arrived?0:std::max(1,int(std::lround(distM)));
        const uint32_t curSeed=dungeon?dungeon->seed:0u;
        if(ink.marginValid && ink.marginDistM==roundedM && ink.marginArrived==arrived &&
           ink.marginSeed==curSeed && ink.marginXp==player.champion.experience){
            return;
        }
        ink.marginLocal.clear();
        ink.disciplineVerts.fill(0);
        constexpr Vec3 charcoal{.14f,.085f,.048f};
        constexpr Vec3 dryNib{.26f,.17f,.10f};
        constexpr Vec3 hatchInk{.36f,.24f,.14f};
        constexpr Vec3 crimson{.54f,.08f,.09f};
        const float zNote=zInk+.0004f;
        const uint32_t mSeed=curSeed^0x4d415247u;

        // 1. Upper-right margin note: hand-sketched descending stairs + live distance to NextFloor
        {
            const float topY=surfaceCenter.y+.124f;
            const Vec3 stairCenter{surfaceCenter.x+.028f,topY,zNote};
            scribbleGlyph(ink.marginLocal,dungeon::SpecialRoomGlyph::NextFloor,stairCenter,.0096f,mSeed^0x100u);
            std::string label=arrived?std::string("0M"):("~"+std::to_string(roundedM)+"M");
            const float charH=.0132f;
            const float adv=.0106f;
            const float startX=surfaceCenter.x+.046f;
            const Vec3 textInk=arrived?crimson:charcoal;
            float endX=scribbleText(ink.marginLocal,label,{startX,topY,zNote},charH,adv,.00135f,textInk,mSeed^0x200u);
            if(arrived){
                // Crisp hand-sketched arrival check/cross mark beside "0M"
                const Vec3 chk{endX+.005f,topY,zNote};
                scribbleStroke(ink.marginLocal,chk+Vec3{-.004f,-.001f,0.f},chk+Vec3{0.f,-.005f,0.f},
                               .00145f,crimson,mSeed^0x211u,.0003f,.0004f,2);
                scribbleStroke(ink.marginLocal,chk+Vec3{0.f,-.005f,0.f},chk+Vec3{.007f,.006f,0.f},
                               .00145f,crimson,mSeed^0x212u,.00035f,.0005f,2);
                endX+=.015f;
            }
            // Subtle hand-sketched sepia underline & corner tick anchoring the distance note
            const float ruleY=surfaceCenter.y+.112f;
            const float ruleR=std::min(surfaceCenter.x+.136f,endX+.004f);
            scribbleStroke(ink.marginLocal,{surfaceCenter.x+.018f,ruleY,zNote},{ruleR,ruleY,zNote},
                           .00078f,hatchInk,mSeed^0x221u,.00045f,.0006f,4);
            scribbleStroke(ink.marginLocal,{ruleR,ruleY,zNote},{ruleR,ruleY+.0032f,zNote},
                           .00072f,hatchInk,mSeed^0x222u,.00025f,.0003f,2);
        }

        // 2. Lower margin strip: live champion discipline progression (Fighter, Ninja, Priest, Wizard)
        {
            const float divY=surfaceCenter.y-.100f;
            scribbleStroke(ink.marginLocal,{surfaceCenter.x-.130f,divY,zNote},{surfaceCenter.x-.006f,divY,zNote},
                           .00072f,hatchInk,mSeed^0x301u,.00055f,.0005f,4);
            scribbleStroke(ink.marginLocal,{surfaceCenter.x+.006f,divY,zNote},{surfaceCenter.x+.130f,divY,zNote},
                           .00072f,hatchInk,mSeed^0x302u,.00055f,.0005f,4);
            static constexpr std::array<char,4> monograms{'F','N','P','W'};
            static constexpr std::array<Vec3,4> inks{{
                {.48f,.11f,.08f}, // Fighter: oxblood iron-gall
                {.16f,.18f,.22f}, // Ninja: slate charcoal
                {.46f,.30f,.06f}, // Priest: antique ochre
                {.13f,.24f,.35f}  // Wizard: deep indigo-teal
            }};
            const float stripLeft=surfaceCenter.x-.132f;
            const float cellW=.066f;
            const float headY=surfaceCenter.y-.114f;
            const float barY=surfaceCenter.y-.131f;
            const float barHalfH=.0040f;
            for(size_t i=0;i<4;++i){
                const size_t beforeVerts=ink.marginLocal.size();
                const uint32_t ds=mSeed^uint32_t((i+1)*73856093u);
                int rank=0,xp=0;
                float prog=0.f;
                disciplineStats(player.champion,static_cast<Discipline>(i),rank,xp,prog);
                const bool trained=(xp>0 || rank>0);
                const Vec3 dInk=trained?inks[i]:dryNib;
                const float cx0=stripLeft+float(i)*cellW;
                // Discipline monogram letter (left side of cell)
                scribbleChar(ink.marginLocal,monograms[i],{cx0+.009f,headY,zNote},.0120f,
                             trained?.00135f:.00105f,dInk,ds^1u);
                // Rank numeral / pips beside monogram
                if(rank>0){
                    const auto rom=romanNumeral(rank);
                    const float romAdv=rom.size()>=4?.0068f:.0078f;
                    const float romEnd=scribbleText(ink.marginLocal,rom,{cx0+.019f,headY,zNote},
                                                    .0098f,romAdv,.00118f,dInk,ds^0x40u);
                    // Tiny hand-inked rank accent pips under/beside the Roman rank
                    const int pips=std::min(rank,3);
                    for(int p=0;p<pips;++p){
                        const float px=std::min(cx0+.058f,romEnd+.0025f+float(p)*.0034f);
                        scribbleStroke(ink.marginLocal,{px,headY-.0032f,zNote},{px+.0018f,headY+.0026f,zNote},
                                       .00095f,dInk,ds^uint32_t(0x60+p),.0002f,.0002f,2);
                    }
                }else if(xp>0){
                    // Nascent training dash
                    scribbleChar(ink.marginLocal,'-',{cx0+.024f,headY,zNote},.0095f,.00105f,dInk,ds^0x45u);
                }else{
                    // Quiet untrained dot
                    scribbleChar(ink.marginLocal,'.',{cx0+.022f,headY+.001f,zNote},.0090f,.00095f,hatchInk,ds^0x49u);
                }
                // Sketchy hand-inked progress track [====...]
                const float bx0=cx0+.003f;
                const float bx1=cx0+.058f;
                const float barLen=bx1-bx0;
                scribbleStroke(ink.marginLocal,{bx0,barY+barHalfH,zNote},{bx1,barY+barHalfH,zNote},
                               .00062f,hatchInk,ds^0x81u,.00032f,.0003f,3);
                scribbleStroke(ink.marginLocal,{bx0,barY-barHalfH,zNote},{bx1,barY-barHalfH,zNote},
                               .00062f,hatchInk,ds^0x82u,.00032f,.0003f,3);
                scribbleStroke(ink.marginLocal,{bx0,barY-barHalfH,zNote},{bx0,barY+barHalfH,zNote},
                               .00068f,hatchInk,ds^0x83u,.00020f,.0002f,2);
                scribbleStroke(ink.marginLocal,{bx1,barY-barHalfH,zNote},{bx1,barY+barHalfH,zNote},
                               .00068f,hatchInk,ds^0x84u,.00020f,.0002f,2);
                // Live XP fill bar + sketchy diagonal tally ticks inside the track
                const int fillTicks=(rank>=15)?10:(prog>=.01f?std::clamp(int(std::ceil(prog*10.f)),1,10):0);
                if(fillTicks>0){
                    const float fillFrac=std::max(float(fillTicks)/10.f,prog);
                    const float fx1=bx0+barLen*std::clamp(fillFrac,.08f,1.f);
                    scribbleStroke(ink.marginLocal,{bx0+.0015f,barY,zNote+.0001f},{fx1-.0012f,barY,zNote+.0001f},
                                   .00185f,dInk,ds^0x90u,.00035f,.0003f,3);
                    for(int t=0;t<fillTicks;++t){
                        const float tx=bx0+.0028f+(barLen-.0056f)*(float(t)+.5f)/10.f;
                        scribbleStroke(ink.marginLocal,{tx-.0016f,barY-barHalfH*.78f,zNote+.0002f},
                                       {tx+.0016f,barY+barHalfH*.78f,zNote+.0002f},
                                       .00095f,dInk,ds^uint32_t(0xa0+t),.00022f,.0002f,2);
                    }
                }
                ink.disciplineVerts[i]=ink.marginLocal.size()-beforeVerts;
            }
        }

        // Verify every emitted margin vertex sits strictly inside the 0.300 x 0.300 m parchment surface
        bool inBounds=!ink.marginLocal.empty();
        for(const auto& v:ink.marginLocal){
            if(v.position.x<surfaceCenter.x-.150f || v.position.x>surfaceCenter.x+.150f ||
               v.position.y<surfaceCenter.y-.150f || v.position.y>surfaceCenter.y+.150f){
                inBounds=false;
                break;
            }
        }
        ink.marginInBounds=inBounds;
        ink.marginDistM=roundedM;
        ink.marginArrived=arrived;
        ink.marginSeed=curSeed;
        ink.marginXp=player.champion.experience;
        ink.marginValid=true;
    }
    void drawChart(WorldMesh& flat){
        const auto& layout=dungeon->layout;
        auto& ink=parchmentInk;
        const Pose mount=mapMountPose(pack);
        Vec3 surfaceCenter{0.f,.150f,.002f};
        if(psx && psx->hasParchmentMap()){
            const auto& mapModel=psx->parchmentMap();
            surfaceCenter=mapModel.tag("tag_map_surface",mapModel.clipFrame("unfold",1.f)).value_or(surfaceCenter);
        }
        const float zInk=surfaceCenter.z+.0028f;
        if(ink.room!=layout.index() || ink.seed!=dungeon->seed ||
           ink.geometry!=meshSerial || ink.explored!=dungeon->explored.size()){
            ink.local.clear();
            const int floor=dungeon::DungeonLayout::district(layout.index());
            // BFS up to 32 explored rooms on this floor
            std::set<int> nearby;
            std::queue<int> q;
            nearby.insert(layout.index());q.push(layout.index());
            while(!q.empty() && nearby.size()<32){
                const int id=q.front();q.pop();
                for(int nb:{layout.previousRoom(id),layout.nextRoom(id),layout.sideDoor(id),layout.crossroadDoor(id)}){
                    if(nearby.size()>=32)break;
                    if(!layout.containsRoom(nb) || dungeon::DungeonLayout::district(nb)!=floor ||
                       !dungeon->explored.contains(nb) || !nearby.insert(nb).second)continue;
                    q.push(nb);
                }
            }
            // Root spatial layout at the earliest station explored room on this floor for map stability
            int rootId=layout.index();
            for(int id:nearby){
                const auto a=layout.floorStation(id).first,b=layout.floorStation(rootId).first;
                if(a<b || (a==b && id<rootId))rootId=id;
            }
            std::map<int,std::pair<int,int>> gridPos;
            std::set<std::pair<int,int>> used;
            auto claimCell=[&](int gx,int gy)->std::pair<int,int>{
                if(used.insert({gx,gy}).second)return {gx,gy};
                for(int rad=1;rad<=8;++rad){
                    for(int dx=-rad;dx<=rad;++dx){
                        for(int dy=-rad;dy<=rad;++dy){
                            if(std::abs(dx)!=rad && std::abs(dy)!=rad)continue;
                            if(used.insert({gx+dx,gy+dy}).second)return {gx+dx,gy+dy};
                        }
                    }
                }
                return {gx,gy};
            };
            std::queue<int> placeQ;
            gridPos[rootId]=claimCell(0,0);
            placeQ.push(rootId);
            while(!placeQ.empty()){
                const int id=placeQ.front();placeQ.pop();
                const auto [cx,cy]=gridPos[id];
                const std::array<std::pair<int,std::pair<int,int>>,4> dirs{{
                    {layout.nextRoom(id),{0,1}},
                    {layout.previousRoom(id),{0,-1}},
                    {layout.sideDoor(id),{1,0}},
                    {layout.crossroadDoor(id),{-1,0}}
                }};
                for(const auto& [nb,step]:dirs){
                    if(!nearby.contains(nb) || gridPos.contains(nb))continue;
                    gridPos[nb]=claimCell(cx+step.first,cy+step.second);
                    placeQ.push(nb);
                }
            }
            int minX=0,maxX=0,minY=0,maxY=0;
            bool first=true;
            for(const auto& [_,g]:gridPos){
                if(first){minX=maxX=g.first;minY=maxY=g.second;first=false;}
                else{minX=std::min(minX,g.first);maxX=std::max(maxX,g.first);minY=std::min(minY,g.second);maxY=std::max(maxY,g.second);}
            }
            const int spanX=std::max(3,maxX-minX+1);
            const int spanY=std::max(3,maxY-minY+1);
            // Fit central room map neatly between upper distance margin and lower discipline strip (zero overlap!)
            const float pitch=std::min({.054f,.236f/float(spanX),.180f/float(spanY)});
            const float plotCenterY=surfaceCenter.y+.005f;
            const float midGx=.5f*float(minX+maxX);
            const float midGy=.5f*float(minY+maxY);
            std::map<int,Vec3> centers;
            std::map<int,std::pair<float,float>> halfSizes;
            for(const auto& [id,g]:gridPos){
                const uint32_t rs=dungeon->seed^uint32_t(id*2654435761u);
                const float jx=pitch*.045f*scribbleNoise(rs^0x101u);
                const float jy=pitch*.045f*scribbleNoise(rs^0x202u);
                centers[id]={surfaceCenter.x+(float(g.first)-midGx)*pitch+jx,
                             plotCenterY+(float(g.second)-midGy)*pitch+jy,zInk};
                const float hx=pitch*(.315f+.028f*scribbleNoise(rs^0x303u));
                const float hy=pitch*(.315f+.028f*scribbleNoise(rs^0x404u));
                halfSizes[id]={hx,hy};
            }
            constexpr Vec3 charcoal{.14f,.085f,.048f};
            constexpr Vec3 dryNib{.25f,.16f,.092f};
            constexpr Vec3 hatchInk{.36f,.24f,.14f};
            constexpr Vec3 pathInk{.28f,.18f,.10f};
            // 1. Hand-scribbled corridor links between connected explored rooms
            std::set<std::pair<int,int>> drawnLinks;
            for(const auto& [id,cA]:centers){
                const auto [hxA,hyA]=halfSizes[id];
                const std::array<std::pair<int,Vec3>,4> doors{{
                    {layout.nextRoom(id),{0.f,1.f,0.f}},
                    {layout.previousRoom(id),{0.f,-1.f,0.f}},
                    {layout.sideDoor(id),{1.f,0.f,0.f}},
                    {layout.crossroadDoor(id),{-1.f,0.f,0.f}}
                }};
                for(const auto& [other,outDir]:doors){
                    if(!layout.containsRoom(other) || other==id)continue;
                    if(dungeon::DungeonLayout::district(other)!=floor)continue;
                    const uint32_t ls=dungeon->seed^uint32_t(std::min(id,other)*73856093u)^uint32_t(std::max(id,other)*19349663u);
                    if(auto it=centers.find(other); it!=centers.end()){
                        if(!drawnLinks.emplace(std::min(id,other),std::max(id,other)).second)continue;
                        const Vec3 cB=it->second;
                        const auto [hxB,hyB]=halfSizes[other];
                        Vec3 delta=cB-cA;
                        const float dLen=std::hypot(delta.x,delta.y);
                        if(dLen<1e-4f)continue;
                        const Vec3 dir{delta.x/dLen,delta.y/dLen,0.f};
                        const Vec3 perp{-dir.y,dir.x,0.f};
                        const float exitA=std::abs(dir.x)>std::abs(dir.y)?hxA/std::max(.2f,std::abs(dir.x)):hyA/std::max(.2f,std::abs(dir.y));
                        const float exitB=std::abs(dir.x)>std::abs(dir.y)?hxB/std::max(.2f,std::abs(dir.x)):hyB/std::max(.2f,std::abs(dir.y));
                        const Vec3 pA=cA+dir*std::min(exitA,dLen*.45f);
                        const Vec3 pB=cB-dir*std::min(exitB,dLen*.45f);
                        // Twin sketchy corridor rails
                        const float railOff=std::min(.0032f,pitch*.055f);
                        scribbleStroke(ink.local,pA+perp*railOff,pB+perp*railOff,.00095f,pathInk,ls^1u,.0010f,.0010f,4);
                        scribbleStroke(ink.local,pA-perp*railOff,pB-perp*railOff,.00095f,pathInk,ls^2u,.0010f,.0010f,4);
                    }else{
                        // Tiny hand-drawn doorway tick for an unexplored same-floor passage
                        const Vec3 wallPt=cA+Vec3{outDir.x*hxA,outDir.y*hyA,0.f};
                        const Vec3 tipPt=wallPt+outDir*(pitch*.13f);
                        scribbleStroke(ink.local,wallPt,tipPt,.00085f,hatchInk,ls^0x55u,.0007f,.0005f,2);
                    }
                }
            }
            // 2. Hand-scribbled room walls, sketchy diagonal hatching, and 4 special-room glyphs
            for(const auto& [id,c]:centers){
                const auto [hx,hy]=halfSizes[id];
                const uint32_t rs=dungeon->seed^uint32_t(id*83492791u);
                const std::array<Vec3,4> corners{{
                    c+Vec3{-hx,-hy,0.f},c+Vec3{hx,-hy,0.f},
                    c+Vec3{hx,hy,0.f},c+Vec3{-hx,hy,0.f}
                }};
                // Primary bold hand-sketched iron-gall walls + subtle offset charcoal dry-nib pass
                for(int n=0;n<4;++n){
                    const Vec3 a=corners[size_t(n)],b=corners[size_t((n+1)%4)];
                    scribbleStroke(ink.local,a,b,.00165f,charcoal,rs^uint32_t(n*17+3),.00115f,.0020f,5);
                    const Vec3 dryShift{.0007f*scribbleNoise(rs^uint32_t(n*31+5)),.0007f*scribbleNoise(rs^uint32_t(n*43+9)),-.0001f};
                    scribbleStroke(ink.local,a+dryShift,b+dryShift,.00080f,dryNib,rs^uint32_t(n*53+11),.00135f,.0016f,4);
                }
                // Light sketchy hand-drawn diagonal hatching along lower-right & upper-left edges
                const int hatchCount=4;
                for(int k=0;k<hatchCount;++k){
                    const float t=.18f+.20f*float(k);
                    const float len=std::min(hx,hy)*(.32f+.14f*std::abs(scribbleNoise(rs^uint32_t(k*19+7))));
                    const Vec3 hStart=c+Vec3{hx*.92f-t*hx*.95f,-hy*.92f,-.0001f};
                    const Vec3 hEnd=hStart+Vec3{len*.72f,len*.72f,0.f};
                    if(hEnd.x<c.x+hx*.94f && hEnd.y<c.y+hy*.94f)
                        scribbleStroke(ink.local,hStart,hEnd,.00068f,hatchInk,rs^uint32_t(0x900+k),.00045f,.0004f,2);
                }
                // Special-room hand-scribbled glyphs ONLY on Smithy, Sewing, Reliquary, NextFloor (ordinary rooms unmarked!)
                const auto glyph=layout.specialRoomGlyph(id);
                if(glyph!=dungeon::SpecialRoomGlyph::None){
                    scribbleGlyph(ink.local,glyph,c,std::min(hx,hy)*.68f,rs^0x7777u);
                }
            }
            if(auto it=centers.find(layout.index()); it!=centers.end()){
                ink.currentRoomPos=it->second;
                const auto [hx,hy]=halfSizes[layout.index()];
                ink.currentRoomRadius=std::min(hx,hy);
            }else{
                ink.currentRoomPos={surfaceCenter.x,surfaceCenter.y,zInk};
                ink.currentRoomRadius=.016f;
            }
            ink.room=layout.index();
            ink.seed=dungeon->seed;
            ink.geometry=meshSerial;
            ink.explored=dungeon->explored.size();
        }
        // Emit cached deterministic room/corridor/glyph ink transformed onto the unfolded square parchment
        for(auto mark:ink.local){
            mark.position=hands::apply(mount,mark.position);
            flat.push_back(mark);
        }
        // Organic hand-sketched inked player position & facing arrow (fixed seed -> zero frame shimmer!)
        const float relYaw=motion.yaw-layout.yaw();
        const Vec3 fwd{-std::sin(relYaw),std::cos(relYaw),0.f};
        const Vec3 right{fwd.y,-fwd.x,0.f};
        const Vec3 pPos=ink.currentRoomPos+Vec3{0.f,0.f,.0012f};
        const float ar=std::clamp(ink.currentRoomRadius*.56f,.0065f,.0135f);
        constexpr Vec3 playerInk{.78f,.09f,.05f};
        WorldMesh arrowLocal;
        const Vec3 tip=pPos+fwd*ar;
        const Vec3 tail=pPos-fwd*(ar*.75f);
        const Vec3 wingL=pPos-fwd*(ar*.20f)-right*(ar*.66f);
        const Vec3 wingR=pPos-fwd*(ar*.20f)+right*(ar*.66f);
        const uint32_t arrowSeed=0x504c4159u;
        scribbleStroke(arrowLocal,tail,tip,.00165f,playerInk,arrowSeed^1u,.00055f,.0008f,3);
        scribbleStroke(arrowLocal,wingL,tip,.00175f,playerInk,arrowSeed^2u,.00050f,.0009f,3);
        scribbleStroke(arrowLocal,wingR,tip,.00175f,playerInk,arrowSeed^3u,.00050f,.0009f,3);
        // Tiny hand-sketched ink ring around the player's tail/anchor point
        for(int s=0;s<6;++s){
            const float a0=float(s)*(2.f*iron::pi/6.f);
            const float a1=float(s+1)*(2.f*iron::pi/6.f);
            const Vec3 q0=pPos+Vec3{std::cos(a0)*ar*.34f,std::sin(a0)*ar*.34f,0.f};
            const Vec3 q1=pPos+Vec3{std::cos(a1)*ar*.34f,std::sin(a1)*ar*.34f,0.f};
            scribbleStroke(arrowLocal,q0,q1,.00105f,playerInk,arrowSeed^uint32_t(10+s),.00030f,.0003f,2);
        }
        for(auto mark:arrowLocal){
            mark.position=hands::apply(mount,mark.position);
            flat.push_back(mark);
        }
        // Compact hand-scribbled margin annotations (upper-right NextFloor distance + lower discipline progression)
        buildParchmentMarginNotes(surfaceCenter,zInk,computeNextFloorDistanceM());
        for(auto mark:ink.marginLocal){
            mark.position=hands::apply(mount,mark.position);
            flat.push_back(mark);
        }
        lastMarginScribbleVerts=ink.marginLocal.size();
        lastMarginScribblesInBounds=ink.marginInBounds;
        lastDisciplineScribbleVerts=ink.disciplineVerts;
    }
    void drawGrimoire(Pose frame){
        auto& flat=meshes[flatBatch];
        if(psx && psx->hasGrimoire()){
            const auto& model=psx->grimoire();
            const float animFrame=grimoireState.openAnim<=.001f
                ?model.clipFrame("closed",0.f)
                :model.clipFrame("open",grimoireState.openAnim);
            model.place(relicGeometry,frame,animFrame);
            if(grimoireState.openAnim>=.85f){
                const Vec3 pages=model.tag("tag_pages",animFrame).value_or(Vec3{0.f,0.f,.008f});
                const Vec3 pageL=model.tag("tag_page_l",animFrame).value_or(Vec3{-.067f,0.f,.008f});
                const Vec3 pageR=model.tag("tag_page_r",animFrame).value_or(Vec3{.067f,0.f,.008f});
                const float zInk=pages.z+.0022f;
                constexpr Vec3 ink{.17f,.062f,.030f};
                constexpr Vec3 ruleInk{.36f,.22f,.10f};
                auto emit=[&](Vec3 a,Vec3 b,Vec3 c,Vec3 col){
                    for(auto p:{a,b,c})flat.push_back({hands::apply(frame,p),col});
                };
                for(const Vec3& pc:{pageL,pageR}){
                    const float hw=.052f,hh=.056f;
                    parchment::stroke(flat,frame,{pc.x-hw,pc.y+hh,zInk},{pc.x+hw,pc.y+hh,zInk},.0007f,ruleInk);
                    parchment::stroke(flat,frame,{pc.x-hw,pc.y-hh,zInk},{pc.x+hw,pc.y-hh,zInk},.0007f,ruleInk);
                }
                if(grimoireState.leaf>=0){
                    const auto& recipe=runes::recipes[grimoireState.leaf];
                    std::string title(recipe.name);
                    for(char& c:title)if(c>='a' && c<='z')c=char(c-'a'+'A');
                    gothicLine(flat,frame,title,pages.y+.051f,zInk,.00155f,ink);
                    const std::array<int,4> seals{0,recipe.tail[0],recipe.tail[1],recipe.tail[2]};
                    const std::array<float,4> xs{pageL.x-.028f,pageL.x+.028f,pageR.x-.028f,pageR.x+.028f};
                    for(int i=0;i<4;++i){
                        const float x=xs[size_t(i)];
                        const float y=pages.y+(i%2?.003f:-.002f);
                        inscription::glyph(seals[size_t(i)],x,y,.017f,zInk+.0005f,[&](Vec3 a,Vec3 b,Vec3 c){emit(a,b,c,ink);});
                        Pose label=frame;
                        label.p=hands::apply(frame,{x,0.f,0.f});
                        gothicLine(flat,label,runes::glyphs[seals[size_t(i)]].name,pages.y-.036f,zInk+.0005f,.00125f,ink);
                    }
                }
            }
            return;
        }
        spellbook.draw(flat,frame);
    }
    void drawPack() {
        auto& flat=meshes[2];
        const bool unfolded=packHand<0 && !(obscuredPackHand>=0 && reacquirePack>0);
        drawPackModel(pack,unfolded);
        // Reveal the hand-scribbled dynamic map once the 1:1 square parchment unfolds flat.
        const bool panelReady=unfolded && psxPackUnfold>=.92f;
        if(panelReady && dungeon)drawChart(flat);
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
        // Saturn/PSX MD3 Paper Doll (`paper_doll.md3`) beside the backpack, anchoring
        // all 4 PSX armour preview/equip slots cleanly onto tag_slot_head/chest/arms/legs!
        const Pose origin=paperDollBasePose();
        if(psx && psx->hasPaperDoll()){
            const auto& pd=psx->paperDoll();
            const float sc=paperDollScale(pd);
            pd.place(relicGeometry,origin,0.f,sc,false);
            for(int s:{-1,1})
                box(flat,{rack(s>0),pack.q},{},{.019f,.026f,.008f},brass);
        }else{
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
        }
        auto& a=meshes[armourBatch];
        for(int i=0;i<4;++i) {
            auto key=player.armourMesh(static_cast<BodyPart>(i));
            const int wear=player.fabricCondition(static_cast<BodyPart>(i));
            if(auto piece=psxWearable(key))piece->placeArmour(relicGeometry,origin,.151f,false,true,wear);
            else if(!key.empty()){++legacyAssetDraws;art.draw(a,key,origin,.151f,false,wear);}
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
        drawPackReadout();
    }
    Vec3 effectiveSkinCondition()const noexcept{
        const auto& c=player.champion;
        const float stamFrac=float(c.stamina.current)/float(std::max(1,c.stamina.maximum));
        // More pronounced, responsive curves so moderate fatigue, hunger, and thirst
        // read unmistakably on the Saturn/PSX MD3 forearms & wrists!
        const float fatigue=std::clamp(std::pow(std::clamp((0.85f-stamFrac)/0.75f,0.f,1.f),0.72f),0.f,1.f);
        auto nutDepletion=[](int v){
            // Full is 1500..2048; begin showing clear markings below 1150, strong by 200, max by -400.
            return std::clamp(std::pow(std::clamp((1150.f-float(v))/1550.f,0.f,1.f),0.78f),0.f,1.f);
        };
        const float hunger=nutDepletion(c.food);
        const float thirst=nutDepletion(c.water);
        const Vec3 base=avatar.skinCondition();
        return {std::max(base.x,fatigue),std::max(base.y,hunger),std::max(base.z,thirst)};
    }
    void draw() {
        legacyAssetDraws=0;
        lastWeakPointMarkers.fill(0);
        attackingLimbTelegraphFrame.fill(false);
        lastVistaLimbTelegraphs=0;
        lastMarginScribbleVerts=0;
        lastMarginScribblesInBounds=false;
        lastDisciplineScribbleVerts.fill(0);
        relicGeometry.clear();
        vistaRelicGeometry.clear();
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
            const auto& curR=dungeon->layout.room();
            if(ControlsScene::roomMistDensityFor(dungeon->seed,curR.index,curR.outdoors)>0.f){
                service::drawDust(flat,dungeon->light,curR,motion.head);
            }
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
        if(dungeon){drawPsxChests();drawRoomDecorations();drawArenaCover();drawGhostTombstone();drawDungeonEntranceExitRing();}
        if(city){
            // Stream live-animated City Hub MD3 props + multi-hop GateVista props!
            const auto& cProps=city->activePropBatches();
            for(const auto& [skin,mesh]:cProps.meshes){
                auto& dstM=relicGeometry.meshes[skin];
                dstM.insert(dstM.end(),mesh.begin(),mesh.end());
                const auto& srcN=cProps.normals.at(skin);
                auto& dstN=relicGeometry.normals[skin];
                dstN.insert(dstN.end(),srcN.begin(),srcN.end());
            }
            for(const auto& vp:city->vistaPropBatches()){
                auto& dstB=vistaRelicGeometry[vp.destination];
                for(const auto& [skin,mesh]:vp.batches.meshes){
                    auto& dstM=dstB.meshes[skin];
                    dstM.insert(dstM.end(),mesh.begin(),mesh.end());
                    const auto& srcN=vp.batches.normals.at(skin);
                    auto& dstN=dstB.normals[skin];
                    dstN.insert(dstN.end(),srcN.begin(),srcN.end());
                }
            }
            drawCityStorageChest();
            drawCityOssuaryGate();
        }
        drawDynamicVolumetricLights();
        if(dungeon)for(bool second:{false,true})if(dungeon->mimic.revealed[int(second)]){
            const auto mount=second?dungeon->art.secondChest:dungeon->art.chest;if(!mount)continue;
            const auto start=flat.size();const auto center=mount->latch+mount->inward*.025f+Vec3{0,.06f,0};
            for(float side:{-.11f,.11f})rod(flat,center+mount->along*side,center+mount->along*side+Vec3{0,.035f,0},.012f,{1.f,.12f,.035f});
            for(size_t i=start;i<flat.size();++i)flat[i].textured=3;
        }
        if(!paused && !open)runeCaster.draw(meshes[playerRuneBatch],0.f);
        if(!dungeon && !city){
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
        if(psx){
            const auto& practiceModel=psx->enemy(0,0);
            const int pStage=target?injuryStage(target->health(),target->maximumHealth()):0;
            const bool pInjured=target && target->health()*2<=target->maximumHealth();
            const float pFrame=psxFrame(practiceModel,pStage,-1.,target?target->staggerSeconds():-1.,true,0.f,pInjured);
            placePsxEnemy(practiceModel,practiceBase,0.f,pFrame,psxScale(practiceModel,1.86f));
        }else{
            ++legacyAssetDraws;
            art.draw(meshes[0],"assets/warden.glb",{practiceBase,{}});
        }
        }else if(dungeon && !isSafeChamber(dungeon->layout.room()) && dungeon->inhabited && (!dungeon->awaitingSpawn || dungeon->cleared.contains(dungeon->residentKey()))){
            const auto& run=*dungeon;
            const int stage=residentStage();
            const Pose pose{run.denizen,iron::angles(run.enemyYaw)};
            const auto start=meshes[0].size();
            const bool psxMimic=psxAssetsEnabled() && psx && run.mimic.active>=0;
            const auto* psxModel=run.mimic.active<0 && !run.isDouble()?psxEnemy(run.residentKey()):nullptr;
            if(psxMimic){
                const int level=std::clamp(run.layout.room().level,0,7);
                const std::string propName=psxFloorProp("mimic",level);
                if(psx->hasProp(propName)){
                    const auto& model=psx->prop(propName);
                    float frame=model.clipFrame("awaken",std::clamp(leadMimicAwakenAge/.55f,0.f,1.f));
                    if(stage>=4 || target->staggerSeconds()>=0 || effectiveStaggerSeconds(0,-1.)>=0)
                        frame=model.clipFrame("stagger",stage>=4?1.f:std::clamp(float(std::max(target->staggerSeconds(),effectiveStaggerSeconds(0,0.))),0.f,1.f));
                    else if(run.attack.seconds>=0)
                        frame=model.clipFrame("bite_lunge",std::clamp(float(run.attack.seconds/.75),0.f,1.f));
                    model.place(relicGeometry,psxPose(run.denizen,run.enemyYaw),frame,.82f);
                }else{
                    ++legacyAssetDraws;
                    mimic_art::draw(meshes[0],pose,run.attack.seconds);
                }
            }else if(run.mimic.active>=0){
                ++legacyAssetDraws;
                mimic_art::draw(meshes[0],pose,run.attack.seconds);
            }else if(run.isDouble())drawDouble();
            else if(psxModel){
                const bool dead=(stage>=4 || target->health()<=0);
                if(dead){
                    if(!leadEvaporated){
                        const float evapProgress=leadEvaporating?std::clamp(leadEvapTime/kCorpseEvapDuration,0.f,1.f):0.f;
                        placePsxCorpse(*psxModel,run.denizen,run.enemyYaw,psxScale(*psxModel),leadDeathTime,evapProgress);
                        if(leadEvaporating && evapProgress>0.f && evapProgress<1.f)
                            combatfx::ashEvaporation(flat,run.denizen,evapProgress,17u);
                    }
                }else{
                    const auto* surg=surgicalEnabled?surgicalEncounter.slotState(0):nullptr;
                    const bool injured=(target->health()*2<=target->maximumHealth()) || (surg && surg->isInjuredVisual());
                    const float frame=psxFrame(*psxModel,stage,run.attack.seconds,effectiveStaggerSeconds(0,target->staggerSeconds()),true,run.gait,injured);
                    if(surg && surg->crawl_surface==surgical::CrawlSurface::Ceiling && !run.layout.room().outdoors){
                        // Seat ceiling crawler's feet/claws flush against ceilingY!
                        const float scale=psxScale(*psxModel);
                        const float ceilY=roomCeilingYAt(run.layout.room(),run.denizen.x,run.denizen.z);
                        const float footLocalY=psxModel->centre.y-psxModel->half.y;
                        Vec3 crawlFoot=run.denizen;
                        crawlFoot.y=ceilY+footLocalY*scale;
                        Pose p=psxPose(crawlFoot,run.enemyYaw);
                        p.q=iron::compose(p.q,hands::axisAngle(Vec3{0,0,1},-surg->crawl_roll_rad));
                        psxModel->place(relicGeometry,p,frame,scale);
                    }else if(surg && surg->isWallOrCeilingCrawling()){
                        Vec3 crawlFoot=run.denizen;
                        crawlFoot.y=run.denizen.y+surg->crawl_elevation_m;
                        Pose p=psxPose(crawlFoot,run.enemyYaw);
                        p.q=iron::compose(p.q,hands::axisAngle(Vec3{0,0,1},-surg->crawl_roll_rad));
                        psxModel->place(relicGeometry,p,frame,psxScale(*psxModel));
                    }else{
                        placePsxEnemy(*psxModel,run.denizen,run.enemyYaw,frame,psxScale(*psxModel));
                    }
                }
            }else{
                ++legacyAssetDraws;
                const bool dead=(stage>=4 || target->health()<=0);
                if(!dead || !leadEvaporated){
                    const float t=dead?std::clamp(leadDeathTime/.55f,0.f,1.f):0.f;
                    const float fall=t*t*(3.f-2.f*t);
                    const float evapProgress=(dead && leadEvaporating)?std::clamp(leadEvapTime/kCorpseEvapDuration,0.f,1.f):0.f;
                    const float evapEase=evapProgress*evapProgress*(3.f-2.f*evapProgress);
                    const Pose drawPose=dead
                        ?Pose{run.denizen+Vec3{0,.06f*fall-.08f*evapEase,0},iron::compose(iron::angles(run.enemyYaw),hands::axisAngle(Vec3{1,0,0},-1.48f*fall))}
                        :pose;
                    motionFor(run,run.enemyAsset(),stage).draw(meshes[0],art,run.enemyAsset(),drawPose,1.f-.45f*evapEase,stage==4?0:run.phase,stage==4?0:run.gait,std::min(3,stage),dead?-1.:run.attack.seconds,run.attack.counter,dead?-1.:effectiveStaggerSeconds(0,target->staggerSeconds()));
                    if(dead){
                        const float shade=(1.f-.62f*fall)*(1.f-.85f*evapEase);
                        for(size_t k=start;k<meshes[0].size();++k)meshes[0][k].color=meshes[0][k].color*shade;
                        if(leadEvaporating && evapProgress>0.f && evapProgress<1.f)
                            combatfx::ashEvaporation(flat,run.denizen,evapProgress,17u);
                    }
                }
            }
            const auto found=run.wounds.find(run.residentKey());
            const Pose* detached=found!=run.wounds.end() && found->second.severedAt?&*found->second.severedAt:nullptr;
            const float peak=run.attack.counter?20.f:28.f;
            const float reach=std::max(0.f,1.f-std::abs(float(run.attack.seconds*30)-peak)/8.f);
            if(!psxModel && run.mimic.active<0 && !run.isDouble() && meshes[0].size()>start)injuries.apply(meshes[0],start,run.actorId(),pose,stage,run.time,reach,detached);
            if(!surgicalEnabled && !paused && run.attack.seconds>=0 && run.enemyPresent() && player.champion.alive()){
                const auto& move=attacks.at("actors").at(run.actorId()).at(run.attack.counter?"counter":"attack");
                const float frame=float(run.attack.seconds*30);
                const auto& active=move.at("activeFrames");
                const float until=std::clamp(1.f-frame/active[0].get<float>(),0.f,1.f);
                const melee::Plane plane(motion.head);
                const auto center=melee::guideCenter(motion.head);
                const bool dodged=move.at("response")=="evade_sideways" && run.attack.meleeResolved && run.attack.dodge.clear();
                if(!run.attack.meleeResolved || ((run.attack.blocked || dodged) && frame<active[1].get<float>()+8)){
                    if(move.contains("pattern") && !run.attack.released){
                        const auto origin=enemySocket(run,pose,stage,run.attack.seconds,run.attack.counter,"weapon");
                        auto& cue=meshes[meleeCueBatch];
                        melee::volley(cue,origin,melee::Plane(run.attack.aim,run.denizen),until);
                        retroEffects.draw(cue,"emitter_tell_ring",origin,plane.right,plane.up,plane.forward*-1.f,{.20f,.20f,.05f},.7f);
                        const auto lane=iron::unit(run.attack.safeLane);
                        melee::arrow(cue,center,lane,iron::unit(iron::cross(plane.forward,lane),plane.up),.15f,melee::ice);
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
                const auto style=leadProjectileStyle(b.element);
                ControlsScene::drawThematicEnemyProjectile(flat,b.position,velocity,sprite.diameter*fx.width(),
                                                           b.age-b.delay,style,b.marked,motion.head.p-b.position);
            }
        }
        drawFloorBoss();
        drawExtraEnemiesAndWindows();
        if(dungeon && !isSafeChamber(dungeon->layout.room()) && dungeon->inhabited && dungeon->partner && partnerTarget){
            const auto& run=*dungeon;
            const int stage=injuryStage(partnerTarget->health(),partnerTarget->maximumHealth());
            const Pose pose{*run.partner,iron::angles(run.partnerYaw)};
            const auto start=meshes[0].size();
            const auto* psxModel=psxEnemy(run.residentKey(true));
            if(psxModel){
                const float pHeight=enemyHeightFor(run.residentKey(true),0,1.80f);
                const bool dead=(stage>=4 || partnerTarget->health()<=0);
                if(dead){
                    if(!partnerEvaporated){
                        const float evapProgress=partnerEvaporating?std::clamp(partnerEvapTime/kCorpseEvapDuration,0.f,1.f):0.f;
                        placePsxCorpse(*psxModel,*run.partner,run.partnerYaw,psxScale(*psxModel,pHeight),partnerDeathTime,evapProgress);
                        if(partnerEvaporating && evapProgress>0.f && evapProgress<1.f)
                            combatfx::ashEvaporation(flat,*run.partner,evapProgress,211u);
                    }
                }else{
                    const bool injured=(partnerTarget->health()*2<=partnerTarget->maximumHealth());
                    placePsxEnemy(*psxModel,*run.partner,run.partnerYaw,psxFrame(*psxModel,stage,-1,partnerTarget->staggerSeconds(),false,0.f,injured),psxScale(*psxModel,pHeight));
                }
            }
            else{++legacyAssetDraws;motionFor(run,run.enemyAsset(true),stage).draw(meshes[0],art,run.enemyAsset(true),pose,1.f,stage==4?0:run.time,.0f,std::min(stage,3));}
            const auto wound=run.wounds.find(run.residentKey(true));
            const Pose* detached=wound!=run.wounds.end() && wound->second.severedAt?&*wound->second.severedAt:nullptr;
            if(!psxModel && meshes[0].size()>start)injuries.apply(meshes[0],start,run.actorId(true),pose,stage,run.time,0,detached);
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
                if(!surgicalEnabled && !paused && meshes[meleeCueBatch].empty()){
                    const melee::Plane plane(motion.head);
                    const auto direction=counterDirection();
                    const bool thrust=iron::dot(direction,plane.forward)>.95f;
                    const auto across=iron::unit(iron::cross(plane.forward,direction),plane.right);
                    const auto ribbonX=direction*.3746066f-across*.9271839f;
                    const auto ribbonY=direction*.9271839f+across*.3746066f;
                    retroEffects.draw(meshes[meleeCueBatch],thrust?"cue_thrust_arches":"cue_cut_ribbon",melee::guideCenter(motion.head),
                                      thrust?plane.right:ribbonX,thrust?plane.up:ribbonY,
                                      thrust?plane.forward*-1.f:iron::unit(iron::cross(ribbonX,ribbonY),plane.forward),{.20f,.20f,.08f},.65f);
                    melee::counter(meshes[meleeCueBatch],melee::guideCenter(motion.head),counterDirection(),melee::Plane(motion.head),
                        length(melee::guideCenter(motion.head)-counterCenter())>.01f);
                }
            }else if(!surgicalEnabled){
                if(target->exposed()){
                    const auto point=weakpointCenter();
                    const Vec3 headFwd=iron::unit(rotate(motion.head.q,{0.f,0.f,-1.f}),{0.f,0.f,-1.f});
                    if(!paused &&
                       (!dungeon || dungeon->layout.room().lineOfSight(motion.head.p,point)) &&
                       surgical::isPointInDirectFovCone(motion.head.p,headFwd,point))
                        melee::weakpoint(meshes[meleeCueBatch],point,counterPlane(),dungeon?std::sin(dungeon->time*8):0);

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
        if(surgicalEnabled){
            drawSurgicalOverlay();
        }
        // All floating popup guides, prompts, gravity text, and status banners are suppressed.
        if(!paused && !open && dungeon && gravityVisual.cueTimer>0.f){
            const melee::Plane plane(motion.head);
            const Vec3 hudCenter=motion.head.p+plane.forward*1.12f+plane.up*.18f;
            const float fade=std::clamp(gravityVisual.cueTimer/.45f,0.f,1.f);
            const Vec3 barCol=brass*(.75f+.25f*fade)+ghost*(.35f*fade);
            rod(meshes[meleeCueBatch],hudCenter-plane.right*.22f-plane.up*.035f,hudCenter+plane.right*.22f-plane.up*.035f,.004f,barCol);
        }

        if(open)drawPack();
        if(open || folio)drawGrimoire(bookPose());
        if(!open)drawPackModel(sackPose(),false);
        {
            const auto* psxPouch=psxPickup("bullet_pouch");
            if(psxPouch){
                Pose waist=legacyBeltPocket(Ammo::Cinder);
                psxPouch->place(relicGeometry,waist,0,.35f,true);
            }
            for(size_t i=0;i<loads.size();++i){
                const auto type=Ammo(i);
                const auto pocket=beltPocket(type);
                if(!psxPouch){++legacyAssetDraws;art.draw(meshes[wardBatch],"player/bullet-pouch.glb",pocket);}
                box(flat,pocket,{0,.007f,-.025f},{.017f,.009f,.004f},loads[i].colour);
                const int count=std::min(3,inv.stock(type));
                const auto upright=iron::compose(pocket.q,hands::axisAngle({1,0,0},iron::pi*.5f));
                for(int n=0;n<count;++n){
                    Pose round{hands::apply(pocket,{(n-1)*.016f,.028f,0}),upright};
                    drawPickupRound(type,round,.85f);
                }
            }
        }
        // Draw tumbling ejected brass casings in flatBatch (textured=3 emissive brass).
        if(!ejectedBrass.empty()){
            for(const auto& c:ejectedBrass){
                const auto q=hands::axisAngle(c.spinAxis,c.angle);
                const Vec3 axis=rotate(q,{0,0,1});
                const Vec3 a=c.p-axis*.014f,b=c.p+axis*.014f;
                const auto first=flat.size();
                rod(flat,a,b,.0048f,c.colour);
                rod(flat,a-axis*.003f,a,.0060f,{.96f,.82f,.38f});
                for(size_t i=first;i<flat.size();++i)flat[i].textured=3;
            }
        }
        auto hook=lanternHook();
        box(flat,hook,{-.027f,-.010f,0},{.034f,.009f,.018f},brass);
        box(flat,hook,{.005f,0,0},{.006f,.014f,.018f},brass);
        for(int i=0;i<2;++i)box(flat,{hip(i),bodyRotation()},{},{.050f,.058f,.040f},{.23f,.103f,.061f});
        for(const auto& [id,item]:inv.items()){
            const auto& d=inv.definition(item.key);
            const size_t baseBatch=modelBatch(d.asset);
            const size_t itemBatch=(item.location.place==Place::Hand && baseBatch==wardBatch && effectiveWorldDesaturate()>.001f)?playerHeldBatch:baseBatch;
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
                ++legacyAssetDraws;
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
                if(open){
                    const auto packPreviewQ=(model && model->isPolearm())
                        ?iron::compose(pack.q,iron::compose(iron::angles(0.f,0.f,.70f),iron::angles(-iron::pi*.5f)))
                        :pack.q;
                    const Pose pose{cell(h)+rotate(pack.q,{0,0,.025f}),packPreviewQ};
                    drawRest(pose,.054f,true);
                }
                break;
            case Place::Hand:
                if(const auto& thrown=grip[h].thrown;thrown && thrown->item==id){
                    auto pose=thrown->pose;
                    const Vec3 spinCenter=model?model->centre:(thrown->localTip*.5f);
                    pose.p=pose.p-rotate(pose.q,spinCenter);
                    if(hands[h] && thrown->returning && thrown->seconds<.22f){
                        const auto home=weaponPose(h);
                        const float t=std::clamp(1.f-thrown->seconds/.22f,0.f,1.f);
                        const float smooth=t*t*(3.f-2.f*t);
                        pose.p=pose.p+(home.p-pose.p)*smooth;
                        auto q=home.q;
                        const float dot=pose.q.x*q.x+pose.q.y*q.y+pose.q.z*q.z+pose.q.w*q.w;
                        if(dot<0)q={-q.x,-q.y,-q.z,-q.w};
                        pose.q=iron::normalized({pose.q.x+(q.x-pose.q.x)*smooth,pose.q.y+(q.y-pose.q.y)*smooth,
                                                 pose.q.z+(q.z-pose.q.z)*smooth,pose.q.w+(q.w-pose.q.w)*smooth});
                    }
                    drawRest(pose,1,false);
                    const Vec3 accent=thrown->returning?Vec3{1.f,.78f,.32f}:combatfx::ice;
                    combatfx::thrownSword(flat,thrown->pose.p,thrown->velocity,thrown->spinAngle,accent);
                    // Crisp aerodynamic spin-glint arc around the spinning blade on outbound & return flight!
                    const size_t glintStart=flat.size();
                    const Vec3 tipW=hands::apply(pose,thrown->localTip);
                    const Vec3 hiltW=hands::apply(pose,{0.f,0.f,0.f});
                    const Vec3 trailDir=iron::unit(thrown->velocity,{0,0,-1});
                    rod(flat,tipW,tipW-trailDir*0.26f,0.008f,accent);
                    rod(flat,hiltW,hiltW-trailDir*0.18f,0.005f,accent*0.75f);
                    for(size_t gi=glintStart;gi<flat.size();++gi)flat[gi].textured=3.f;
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
                        ++legacyAssetDraws;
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
                            const float leverFrac=std::max(grip[h].rifleLever.progress(),grip[h].leverOpenProgress);
                            const bool rifleStroke=Inventory::leverRifle(item.key) && !animated && leverFrac>0.f;
                            art.draw(out,d.asset,{},1,false,100,(animated || rifleStroke || d.pistol)?Vec3{}:offset);
                            if(d.pistol)applyPistolPose(out,start,d,*pistolProfile,animated?grip[h].clip:"",animated?grip[h].clipTime:0,offset,travel,visibleCylinderIndex(item,grip[h],d));
                            else if(animated)weaponMotion.apply(out,start,d.asset,grip[h].clip,grip[h].clipTime,offset);
                            else if(rifleStroke)weaponMotion.apply(out,start,d.asset,"rearm",weaponMotion.duration(d.asset,"rearm")*(13.f/24.f)*leverFrac,offset);
                            const bool useBladeFlex=grip[h].bladeFlex.ready;
                            for(size_t i=start;i<out.size();++i)
                                out[i].position=spun(useBladeFlex?grip[h].bladeFlex.point(out[i].position):grip[h].spring.point(out[i].position));
                            if(profile(h).at("role")=="ranged" && grip[h].spinTime<=0)drawRangedAction(h,item.chambered,flat);
                        }
                    }
                    else if(auto kind=lampFor(item.key,item.incensed)){
                        auto pose=heldProp(h,item.key);
                        if(pickup)drawPickupLantern(*pickup,pose,hands[h]->p,d.asset,switches()[h]);
                        else{++legacyAssetDraws;art.draw(out,d.asset,pose,1,false);}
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
                            const auto bounds=psxPickupBounds(item.key,*pickup);
                            const float scale=bounds.extent/pickup->extent;
                            Pose fitted=pose;
                            const auto grip=pickup->tag("tag_grip").value_or(pickup->centre);
                            fitted.p=hands::apply(pose,bounds.centre)-rotate(pose.q,grip*scale);
                            const float frame=phial?15.f*doses[h].opening:
                                (boxLoad(item.key) && casketAtPouch(h)?15.f:0.f);
                            pickup->place(relicGeometry,fitted,frame,scale);
                        }else{++legacyAssetDraws;art.draw(out,d.asset,pose,1,false,fabric,{},phial);}
                        if(phial && !pickup)for(size_t i=first;i<out.size();++i)if(out[i].textured==9){
                            out[i].position=out[i].position+rotate(pose.q,{0,.04f*doses[h].opening,0});out[i].textured=2;
                        }
                    }else drawRest(heldProp(h,item.key),.18f,true);
                }break;
            case Place::Ground:{
                if(dungeon && !itemInCurrentDungeonRoom(id))break;
                const auto* replacement=model?model:garment;
                Pose pose{};
                float drawExtent=1.f;
                if(replacement){
                    pose=replacement->groundPose(item.location.position);
                    drawExtent=replacement->extent;
                }else if(pickup){
                    const auto bounds=psxPickupBounds(item.key,*pickup);
                    pose={item.location.position+Vec3{0.f,bounds.half.y,0.f},{}};
                    drawExtent=bounds.extent;
                }else{
                    pose=art.onGround(d.asset,item.location.position,d.kind!=Kind::Item);
                    drawExtent=art.extent(d.asset);
                }
                drawRest(pose,drawExtent,true);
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
                    // Polearms sling upright at the hip (+pi/2) so their 1.44-1.52 m shafts
                    // never clip underground and their cutting heads rise cleanly beside the shoulder.
                    const bool uprightPolearm=(model && model->isPolearm());
                    const Pose pose{hip(h),iron::compose(bodyRotation(),
                                    iron::angles(0,uprightPolearm?(iron::pi*.5f):(-iron::pi*.5f)))};
                    drawRest(pose,1,false);
                    if(model && d.magazineCapacity)drawRelicLoads(-1,pose,item,d,frame,false);
                    else drawRestingChambers(flat,pose,item,d,offset);
                }
                if(open){
                    const auto rackQ=(model && model->isPolearm())
                        ?iron::compose(pack.q,iron::compose(iron::angles(0.f,0.f,.70f),iron::angles(-iron::pi*.5f)))
                        :pack.q;
                    const Pose pose{rack(h),rackQ};
                    drawRest(pose,.066f,true);
                }
                break;
            case Place::LanternHook:{
                auto pose=mountedLamp();
                if(pickup)drawPickupLantern(*pickup,pose,lanternHook().p,d.asset,mountedLampLit);
                else{++legacyAssetDraws;art.draw(out,d.asset,pose,1,false);}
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
                // Show gun's innate elemental charge along the projectile trail & nose.
                retroEffects.draw(flat,ammoFX[int(bolt.ammo)],bolt.p+f*.027f,r,f,u*-1.f,
                                  {.052f,.064f,.052f},.95f);
                combatfx::projectile(flat,bolt.p,bolt.velocity,
                                     sprite.diameter*bolt.fx.width(),bolt.age,false,"shot",
                                     bolt.fx.power,{},loadType(bolt.ammo).colour);
            }
        }
        // Subtle elemental charge indicator on held ranged weapons (muzzle/sight accent).
        for(int h=0;h<2;++h){
            const auto id=inv.at(Place::Hand,h);
            if(!id || !hands[h] || !grip[h].spring.initialized())continue;
            const auto& item=inv.items().at(id);
            const auto& def=inv.definition(item.key);
            if(def.magazineCapacity<=0)continue;
            const Ammo elem=gunElement(item.key);
            if(elem==Ammo::Plain)continue;
            const auto& socket=profile(h).at("contacts").at("returnSocket");
            Vec3 muzzleLocal=vec(socket.at("center"));
            float rodRadius=.0055f;
            if(const auto* model=relic(item.key);model && model->boreCount()>1){
                const auto bores=model->boreCentersNative();
                if(!bores.empty()){
                    const size_t activeBore=size_t(grip[h].shotCounter)%bores.size();
                    muzzleLocal=mirrorLocal(bores[activeBore],mirrorRelicPistol(h,item.key));
                }
                float boreR=.0055f;
                if(model->entry.contains("muzzle_bore") && model->entry.at("muzzle_bore").is_object() &&
                   model->entry.at("muzzle_bore").contains("radius_m"))
                    boreR=model->entry.at("muzzle_bore").at("radius_m").get<float>();
                rodRadius=std::clamp(boreR*.58f,.0028f,.0042f);
            }
            const Vec3 muzzle=grip[h].spring.point(muzzleLocal);
            const Vec3 dir=grip[h].spring.direction(muzzleLocal,vec(socket.at("direction")));
            const Vec3 col=loadType(elem).colour;
            const auto first=flat.size();
            rod(flat,muzzle-dir*.034f,muzzle-dir*.007f,rodRadius,col);
            for(size_t i=first;i<flat.size();++i)flat[i].textured=3;
        }
        for(const auto& effect:flashes)
            retroImpact(flat,effect);
        for(int h=0;h<2;++h) if(hands[h] && errorSignal>0)
            box(flat,*hands[h],{0,.025f,-.04f},{.013f,.013f,.013f},{.95f,.16f,.06f});
        if(paused){
            // The pause choices take over the foreground text layer.
            meshes[menuBatch].clear();
            pauseMenu.draw(meshes[menuBatch],bool(dungeon) || bool(city),muted,volume);
        }else if(deathScreen.active){
            drawDeathScreenOverlay();
        }
        auto& skinned=avatar.mesh();auto split=skinned.begin()+avatar.bareVertexCount();
        const Vec3 skinCond=effectiveSkinCondition();
        if(psx && psx->hasPlayerArms()){
            for(int side=0;side<2;++side){
                psx->playerArm(side).drawPosed(
                    relicGeometry,avatar.skeleton(),avatar.poses()[size_t(side)],
                    [](Vec3 v){return v;},[](Vec3,Vec3 n){return n;},false,{1.f,1.f,1.f},skinCond);
            }
        }else{
            if(split!=skinned.begin())++legacyAssetDraws;
            meshes[skinBatch].insert(meshes[skinBatch].end(),skinned.begin(),split);
        }
        if(const auto* piece=psxWearable(player.armourMesh(BodyPart::Arms)))
            drawPsxSleeves(relicGeometry,*piece,avatar,[](Vec3 v){return v;},false,{1,1,1});
        else{
            if(split!=skinned.end())++legacyAssetDraws;
            meshes[armourBatch].insert(meshes[armourBatch].end(),split,skinned.end());
        }
    }
};
ControlsScene::ControlsScene(const std::filesystem::path& root):state(std::make_unique<State>(root)){}
ControlsScene::~ControlsScene()=default;
void ControlsScene::frame(float dt,Pose head,const std::array<hands::Input,2>& inputs,bool menu){
    state->step(dt,head,inputs,menu);
    if(state->pendingMenu!=MenuAction::Restart)return;
    if(state->hubLoop.enabled && !state->dungeon){
        const auto area=state->hubLoop.playspace;
        const bool exp=state->hubLoop.expanded;
        const uint32_t oldCitySeed=state->hubLoop.citySeed;
        ControlsScene fresh(state->assetsRoot);
        if(state->surgicalEnabled)fresh.setSurgicalEnabled(true);
        fresh.startCityHub(area.width,area.depth,ControlsScene::generateRandomSeed(oldCitySeed),state->starterLamp,exp,0);
        fresh.state->mappedFeatures=std::move(state->mappedFeatures);
        fresh.state->meshSerial=state->meshSerial+1;
        fresh.state->volume=state->volume;fresh.state->muted=state->muted;
        fresh.state->menuHeld=menu;
        state.swap(fresh.state);
        state->step(0,head,inputs,menu);
        return;
    }
    if(!state->dungeon)return;
    const auto& run=*state->dungeon;
    // Never re-use the previous run's seed on restart, even if system entropy repeats.
    const uint32_t seed=ControlsScene::generateRandomSeed(run.seed);
    ControlsScene fresh(state->assetsRoot);
    if(state->surgicalEnabled)fresh.setSurgicalEnabled(true);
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
SoundstageState ControlsScene::takeSoundstage(){
    SoundstageState score;
    const bool ambush=std::exchange(state->scoreAmbush,false);
    const bool trap=std::exchange(state->scoreTrap,false);
    if(!inDungeon() || state->paused || state->dungeon->builtRoom<0 ||
       !state->player.champion.alive())return score;
    const auto& run=*state->dungeon;
    const auto& room=run.layout.room();
    const auto& health=state->player.champion.health;
    score.floor=room.level;
    score.health=float(health.current)/std::max(1,health.maximum);
    score.outdoors=room.outdoors || run.light.isOpenSky;
    score.safe=State::isSafeChamber(room);
    score.gravity=gravityWellActive() || gravityShiftCueActive();
    score.ambush=ambush;
    score.trap=trap;
    if(score.safe)return score;

    const bool lead=run.enemyPresent() && state->target && state->target->health()>0 &&
        (run.attack.seconds>=0.f || run.reaction.mode==LightBehaviour::Pursue ||
         state->target->exposed() || state->isEngagedWithPlayer(0));
    const bool partner=run.partner && state->partnerTarget && state->partnerTarget->health()>0 &&
        state->isEngagedWithPlayer(1);
    const bool boss=state->floorBoss.active && !state->floorBoss.defeated;
    const bool extra=std::ranges::any_of(state->extraEnemies,[&](const auto& enemy){
        return enemy.roomIndex==room.index && enemy.foe && enemy.foe->health()>0 &&
            (enemy.breachingWindow || enemy.windupTimer>=0.f || enemy.rangedWindupTimer>=0.f ||
             (enemy.isPursuer && enemy.anatomy.isEngaged()));
    });
    const bool vista=std::ranges::any_of(state->vistaEnemies,[](const auto& enemy){
        return !enemy.dead && enemy.hasVirtualLos &&
            (enemy.rangedWindupTimer>=0.f || (enemy.aggroed && enemy.pursuingToGate));
    });
    score.combat=boss || lead || partner || extra || vista ||
        (state->surgicalEncounterLive && state->anyLivingCombatant()) || ambush;
    score.safe=!score.combat && room.service!=dungeon::Service::Vacant;
    return score;
}
void ControlsScene::finishRoomSetup(){state->paused=false;state->menuReady=false;state->menuHeld=true;state->interrupt();}
float ControlsScene::soundGain()const{return state->muted?0.f:state->volume*.01f;}
bool ControlsScene::soundMuted()const{return state->muted;}
const ControlsArt& ControlsScene::modelArt()const{return state->art;}
MenuAction ControlsScene::takeMenuAction(){return std::exchange(state->pendingMenu,MenuAction::None);}
std::vector<MenuAction> ControlsScene::menuRows()const{
    const auto span=state->pauseMenu.rows(bool(state->dungeon) || bool(state->city));
    return {span.begin(),span.end()};
}
void ControlsScene::menuFeedback(std::string text){state->pauseMenu.report(std::move(text));}
bool ControlsScene::menuOpen()const{return state->paused;}
bool ControlsScene::soundPaused()const{return state->paused && !state->deathMenu;}
std::string ControlsScene::soundBed()const{
    if(state->paused) return {};
    if(inCity()) return sfx::cityBed();
    if(!inDungeon() || state->dungeon->builtRoom<0) return {};
    return sfx::environment(sfx::studyForLevel(state->dungeon->layout.room().level).bed);
}
void ControlsScene::trackingLost(){
    state->endCombatMotion();
    state->deathMenu=false;
    state->menuReady=false;state->pauseMenu.resetInput();
    state->sounds.clear();
    state->scoreAmbush=state->scoreTrap=false;
    state->interrupt();
    state->avatar.resetInjuryMotion();
    if(state->dungeon){state->dungeon->layout.interrupt();state->dungeon->attack.interrupt();}
    if(state->city){state->city->layout().interruptTracking();}
}
Vec3 ControlsScene::offset()const{return state->motion.offset;}
const SceneBatches& ControlsScene::batches() const{return state->meshes;}
const std::map<std::string,WorldMesh>& ControlsScene::relicBatches() const{return state->relicGeometry.meshes;}
const std::map<std::string,std::vector<Vec3>>& ControlsScene::relicNormals() const{return state->relicGeometry.normals;}
std::vector<ControlsScene::VistaRelicBatch> ControlsScene::vistaRelicBatches() const{
    std::vector<VistaRelicBatch> out;
    for(const auto& [dest,batches]:state->vistaRelicGeometry){
        for(const auto& [skin,mesh]:batches.meshes){
            if(mesh.empty())continue;
            out.push_back({dest,skin,&mesh,&batches.normals.at(skin)});
        }
    }
    return out;
}
void ControlsScene::startDungeon(uint32_t seed,float width,float depth,int chamber,std::optional<LampKind> startingLamp,bool expanded){
    if(seed==0u)seed=dungeon::generateRunSeed();
    state->city.reset();state->lastCityArtRevision=0;
    state->hubLoop.playspace={width,depth};state->hubLoop.expanded=expanded;
    state->hubLoop.activeFloor=std::clamp(dungeon::DungeonLayout::district(chamber),0,7);
    state->endCombatMotion();state->retreatedRoom=-1;state->retreatHeld=false;
    state->freeLadder.reset();state->jumpVault.reset();state->verticalDrop.reset();state->gravityVisual.reset();
    state->elevatorChainTimer=0.f;state->elevatorCallHeld={};
    state->worldAnimTime=0.0;
    state->scoreAmbush=state->scoreTrap=false;
    state->dockBook();state->open=false;
    state->psxChestStart.clear();
    state->savedAnatomy.clear();state->groupLootDropped.clear();state->chestLootIds.clear();
    state->stationRestedItems.clear();state->reinforcedItems.clear();state->workroomCrafts=0;
    state->workroomHoldTimer.fill(0.f);state->workroomHoldItem.fill(0);state->workroomCooldown.fill(0.f);
    state->totalGroupLootDrops=0;
    state->extraEnemies.clear();state->extraProjectiles.clear();state->thematicImpacts.clear();state->vistaEnemies.clear();state->vistaEnemiesRoom=-1;
    state->roomDecorations.clear();state->shatteredDecorations.clear();state->decorDropRolled.clear();state->totalDecorationDrops=0;state->roomDecorationsRoom=-1;
    state->arenaCovers.clear();state->savedCoverHp.clear();state->coverDebris.clear();state->arenaCoversRoom=-1;
    state->totalCoverBlockedProjectiles=0;state->totalCoverShattered=0;
    state->floorBoss.reset();state->defeatedBossFloors.clear();
    state->enemyHazardCooldown.fill(0.f);state->surgicalDotCarry.fill(0.f);state->totalEnemyTrapHits=0;
    state->swarmActive=false;state->swarmRoom=-1;state->swarmSpecies.clear();state->swarmReinforceTimer=0.f;state->swarmWavesSpawned=0;
    state->multiEnemyHitGrace=0.f;state->surgicalIdleApproachTimer=0.f;state->gunfireAlertTimer=0.f;
    state->activeMeleeAttackerSlot=-1;state->attackTokenCooldown=0.f;state->lastAttackTokenSlot=-1;
    state->activeRangedShooterSlot=-1;state->rangedTokenCooldown=0.f;state->totalRangedShotsFired=0;
    state->leadStrikeStartSeeded=false;state->totalDodges=0;
    state->attackingLimbTelegraphFrame.fill(false);state->lastVistaLimbTelegraphs=0;state->surgicalBulletTime.reset();
    state->poisonPulsesCap=0;state->totalDirectDamageTaken=0;state->totalPoisonDamageTaken=0;state->lastWeakPointMarkers.fill(0);
    state->windowShatters.clear();state->windowAmbushRolled.clear();state->windowBrokenRooms.clear();
    state->windowPassRoom=-1;state->roomsSinceWindowAmbush=2;state->roomTimeElapsed=0.f;state->roomEntrySeeded=false;
    state->resetCrossing();
    state->starterLamp=startingLamp;
    state->dungeon=std::make_unique<DungeonRun>(state->assetsRoot,seed,width,depth,chamber,expanded);
    state->dungeon->usePsxChests=state->psxAssetsEnabled();
    if(state->psxAssetsEnabled())state->dungeon->refreshArt();
    state->initBossArenaEncounter();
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
    if(seed==0u)seed=dungeon::generateRunSeed();
    state->endCombatMotion();state->retreatedRoom=-1;state->retreatHeld=false;
    state->freeLadder.reset();state->jumpVault.reset();state->verticalDrop.reset();state->gravityVisual.reset();
    state->elevatorChainTimer=0.f;state->elevatorCallHeld={};
    state->worldAnimTime=0.0;
    state->savedAnatomy.clear();state->groupLootDropped.clear();state->chestLootIds.clear();
    state->stationRestedItems.clear();state->reinforcedItems.clear();state->workroomCrafts=0;
    state->workroomHoldTimer.fill(0.f);state->workroomHoldItem.fill(0);state->workroomCooldown.fill(0.f);
    state->totalGroupLootDrops=0;
    state->extraEnemies.clear();state->extraProjectiles.clear();state->thematicImpacts.clear();state->vistaEnemies.clear();state->vistaEnemiesRoom=-1;
    state->roomDecorations.clear();state->shatteredDecorations.clear();state->decorDropRolled.clear();state->totalDecorationDrops=0;state->roomDecorationsRoom=-1;
    state->arenaCovers.clear();state->savedCoverHp.clear();state->coverDebris.clear();state->arenaCoversRoom=-1;
    state->totalCoverBlockedProjectiles=0;state->totalCoverShattered=0;
    state->floorBoss.reset();state->defeatedBossFloors.clear();
    state->enemyHazardCooldown.fill(0.f);state->surgicalDotCarry.fill(0.f);state->totalEnemyTrapHits=0;
    state->swarmActive=false;state->swarmRoom=-1;state->swarmSpecies.clear();state->swarmReinforceTimer=0.f;state->swarmWavesSpawned=0;
    state->multiEnemyHitGrace=0.f;state->surgicalIdleApproachTimer=0.f;state->gunfireAlertTimer=0.f;
    state->activeMeleeAttackerSlot=-1;state->attackTokenCooldown=0.f;state->lastAttackTokenSlot=-1;
    state->activeRangedShooterSlot=-1;state->rangedTokenCooldown=0.f;state->totalRangedShotsFired=0;
    state->leadStrikeStartSeeded=false;state->totalDodges=0;
    state->attackingLimbTelegraphFrame.fill(false);state->lastVistaLimbTelegraphs=0;state->surgicalBulletTime.reset();
    state->poisonPulsesCap=0;state->totalDirectDamageTaken=0;state->totalPoisonDamageTaken=0;state->lastWeakPointMarkers.fill(0);
    state->windowShatters.clear();state->windowAmbushRolled.clear();state->windowBrokenRooms.clear();
    state->windowPassRoom=-1;state->roomsSinceWindowAmbush=2;state->roomTimeElapsed=0.f;state->roomEntrySeeded=false;
    state->dockBook();state->open=false;
    state->dungeon=std::make_unique<DungeonRun>(state->assetsRoot,seed,width,depth,chamber,false);
    state->dungeon->usePsxChests=state->psxAssetsEnabled();
    if(state->psxAssetsEnabled())state->dungeon->refreshArt();
    state->paused=false;
    state->interrupt();
}
#ifndef __ANDROID__
void ControlsScene::previewSpecial(std::string_view name){
    // Studio-only scene: the actual actor drawing functions and standard
    // startup loadout, posed without recording or changing any saved game.
    state->dungeon=std::make_unique<DungeonRun>(state->assetsRoot,dungeon::generateRunSeed(),2.f,1.5f,0,false);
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
    state->relicGeometry.clear();
    if(name=="mimic"){
        if(state->psx && state->psx->hasProp("mimic_floor_01")){
            const auto& model=state->psx->prop("mimic_floor_01");
            model.place(state->relicGeometry,state->psxPose({0,0,0},.35f),model.clipFrame("bite_lunge",.33f),.82f);
        }else mimic_art::draw(state->meshes[wardBatch],{{0,0,0},iron::angles(.35f)},.25);
    }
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
    state->vistaRelicGeometry.clear();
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
    state->hubLoop.playspace={w,d};
    if(state->city && !state->dungeon){
        const int curD=state->city->layout().currentIndex();
        const auto curW=state->city->weather();
        state->city->rebuildCity(state->hubLoop.citySeed,{w,d},curD);
        state->city->setWeather(curW);
        state->city->setUnlockedFloorMask(state->hubLoop.unlockedFloorMask);
        state->city->setSelectedFloor(state->hubLoop.selectedGateFloor);
        state->syncCityLightingAndArt();
        state->interrupt();
        return;
    }
    if(!state->dungeon)return;
    auto& run=*state->dungeon;
    if(std::abs(run.bounds.width-w)<.001f && std::abs(run.bounds.depth-d)<.001f)return;
    std::map<int,float> previousStations;
    for(const auto& [room,wound]:run.wounds)previousStations.emplace(DungeonRun::woundRoom(room),run.layout.processionalStation(DungeonRun::woundRoom(room)));
    for(const auto& [item,room]:run.groundRooms)previousStations.emplace(room,run.layout.processionalStation(room));
    state->resetCrossing();
    state->endCombatMotion();state->retreatedRoom=-1;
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
const char* ControlsScene::districtName()const{
    if(inDungeon())return dungeonStyleName(state->dungeon->layout.room().level);
    if(inCity())return city::districtName(state->city->layout().currentIndex());
    return "Controls room";
}
std::vector<Vec3> ControlsScene::physicalRoute()const{
    if(inDungeon())return state->dungeon->layout.stagePath(chamber());
    if(inCity())return state->city->layout().current().room.path;
    return {};
}
Pose ControlsScene::worldView(Pose stageEye)const{
    if(inDungeon() || inCity()){
        const Pose tracked=state->trackedWorld(stageEye);
        float cinWeight=0.f;
        const Vec3 eyeStageOff=stageEye.p-state->previousStageHead;
        const bool isEyePose=(state->previousStageHead.y<=.3f)
            ?(stageEye.p.y>.20f)
            :(stageEye.p.y>.20f && length(eyeStageOff)<.16f);
        if(isEyePose && state->bossCinematicActive(&cinWeight)){
            if(const auto cin=state->computeBossCinematicCamera()){
                Pose target=*cin;
                if(state->previousStageHead.y>.3f && length(eyeStageOff)<.14f && length(eyeStageOff)>1e-4f){
                    const Vec3 localEye=rotate(hands::inverse(stageEye.q),eyeStageOff);
                    target.p=target.p+rotate(target.q,localEye);
                }
                if(cinWeight>=.999f)return target;
                const Vec3 p=tracked.p+(target.p-tracked.p)*cinWeight;
                auto qa=tracked.q,qb=target.q;
                const float d=qa.x*qb.x+qa.y*qb.y+qa.z*qb.z+qa.w*qb.w;
                if(d<0.f)qb={-qb.x,-qb.y,-qb.z,-qb.w};
                iron::Quaternion q{
                    qa.x+(qb.x-qa.x)*cinWeight,
                    qa.y+(qb.y-qa.y)*cinWeight,
                    qa.z+(qb.z-qa.z)*cinWeight,
                    qa.w+(qb.w-qa.w)*cinWeight
                };
                const float qLen=std::sqrt(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w);
                if(qLen>1e-6f)q={q.x/qLen,q.y/qLen,q.z/qLen,q.w/qLen};
                return {p,q};
            }
        }
        return tracked;
    }
    stageEye.p=stageEye.p+offset();return stageEye;
}
const LookingGlass* ControlsScene::lookingGlass()const{
    return inDungeon() && !state->dungeon->isDouble() && state->dungeon->art.mirror?&*state->dungeon->art.mirror:nullptr;
}
const DungeonLighting* ControlsScene::lighting()const{
    if(inDungeon() && state->dungeon->builtRoom>=0)return &state->dungeon->light;
    if(inCity())return &state->cityLighting;
    return nullptr;
}
const DungeonArt* ControlsScene::architectureArt()const{
    if(inDungeon())return &state->dungeon->art;
    if(inCity())return &state->city->dungeonArt();
    return nullptr;
}
const WorldMesh* ControlsScene::architecture()const{
    if(inDungeon())return &state->dungeon->art.mesh;
    if(inCity())return &state->city->dungeonArt().mesh;
    return nullptr;
}
std::span<const DungeonFixture> ControlsScene::architectureFixtures()const{
    if(inDungeon())return state->dungeon->art.fixtures;
    if(inCity())return state->city->dungeonArt().fixtures;
    return {};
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
        if(const uint8_t bossMask=run.layout.unlockedBossGateMask(); bossMask!=0u)
            doc["dungeon"]["unlockedBossGates"]=int(bossMask);
        if(state->floorBoss.active){
            doc["dungeon"]["bossIntroPlayed"]=(state->floorBoss.introCompleted && !state->floorBoss.introActive);
            doc["dungeon"]["bossArenaStage"]=run.bossArenaStage();
        }
        if(state->retreatedRoom==chamber())doc["dungeon"]["retreated"]=true;
        doc["dungeon"]["legacySolo"]=run.legacySolo;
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
    if(state->hubLoop.enabled){
        const auto& h=state->hubLoop;
        Json hub{
            {"citySeed",h.citySeed},
            {"unlockedFloorMask",int(h.unlockedFloorMask)},
            {"floorSeeds",h.floorSeeds},
            {"activeFloor",h.activeFloor},
            {"selectedGateFloor",h.selectedGateFloor},
            {"inCity",inCity()},
            {"cityDistrict",inCity()?state->city->layout().currentIndex():0}
        };
        if(h.tombstone.active){
            Json tItems=Json::array();
            for(const auto& s:h.tombstone.items)tItems.push_back(s.toJson());
            hub["tombstone"]={
                {"active",true},
                {"floor",h.tombstone.floor},
                {"floorSeed",h.tombstone.floorSeed},
                {"roomIndex",h.tombstone.roomIndex},
                {"position",{h.tombstone.position.x,h.tombstone.position.y,h.tombstone.position.z}},
                {"items",std::move(tItems)},
                {"ammoPouch",h.tombstone.ammoPouch}
            };
        }else{
            hub["tombstone"]={{"active",false}};
        }
        Json storage=Json::array();
        for(size_t i=0;i<ControlsScene::kCityStorageSlots;++i){
            if(h.cityStorage[i].occupied){
                storage.push_back({{"occupied",true},{"item",h.cityStorage[i].item.toJson()}});
            }else{
                storage.push_back({{"occupied",false}});
            }
        }
        hub["cityStorage"]=std::move(storage);
        Json expSeeds=Json::array();
        Json expRooms=Json::array();
        for(size_t f=0;f<8;++f){
            expSeeds.push_back(h.exploredSeed[f]);
            expRooms.push_back(h.exploredRooms[f]);
        }
        hub["exploredSeed"]=std::move(expSeeds);
        hub["exploredRooms"]=std::move(expRooms);
        doc["hubLoop"]=std::move(hub);
    }
    return doc;
}
void ControlsScene::restore(const Json& saved){
    std::optional<State::HubLoopState> restoredHub;
    bool restoreIntoCity=false;
    int restoredCityDistrict=0;
    if(saved.contains("hubLoop")){
        const auto& hj=saved.at("hubLoop");
        if(!hj.is_object())throw std::invalid_argument("Invalid hubLoop record");
        State::HubLoopState h=state->hubLoop;
        h.enabled=true;
        h.citySeed=hj.at("citySeed").get<uint32_t>();
        if(h.citySeed==0u)throw std::invalid_argument("Invalid hubLoop citySeed");
        const int mask=hj.at("unlockedFloorMask").get<int>();
        if(mask<1 || mask>255)throw std::invalid_argument("Invalid unlockedFloorMask");
        h.unlockedFloorMask=uint8_t(mask | 0x01);
        const auto& fs=hj.at("floorSeeds");
        if(!fs.is_array() || fs.size()!=8)throw std::invalid_argument("Invalid floorSeeds");
        for(size_t i=0;i<8;++i){
            h.floorSeeds[i]=fs[i].get<uint32_t>();
            if(h.floorSeeds[i]==0u)throw std::invalid_argument("Invalid zero floorSeed");
        }
        h.activeFloor=std::clamp(hj.value("activeFloor",0),0,7);
        h.selectedGateFloor=std::clamp(hj.value("selectedGateFloor",0),0,7);
        if((h.unlockedFloorMask & (1u<<h.selectedGateFloor))==0u)h.selectedGateFloor=0;
        restoreIntoCity=hj.value("inCity",false);
        restoredCityDistrict=std::clamp(hj.value("cityDistrict",0),0,city::cityDistrictCount-1);
        h.tombstone={};
        if(hj.contains("tombstone") && hj.at("tombstone").value("active",false)){
            const auto& tj=hj.at("tombstone");
            h.tombstone.active=true;
            h.tombstone.floor=std::clamp(tj.at("floor").get<int>(),0,7);
            h.tombstone.floorSeed=tj.at("floorSeed").get<uint32_t>();
            h.tombstone.roomIndex=tj.at("roomIndex").get<int>();
            const auto& tp=tj.at("position");
            if(!tp.is_array() || tp.size()!=3)throw std::invalid_argument("Invalid tombstone position");
            h.tombstone.position={tp[0].get<float>(),tp[1].get<float>(),tp[2].get<float>()};
            if(tj.contains("items") && tj.at("items").is_array()){
                for(const auto& row:tj.at("items"))
                    h.tombstone.items.push_back(State::StoredItemSnapshot::fromJson(row));
            }
            if(tj.contains("ammoPouch") && tj.at("ammoPouch").is_array() && tj.at("ammoPouch").size()==loads.size()){
                for(size_t i=0;i<loads.size();++i)
                    h.tombstone.ammoPouch[i]=std::max(0,tj.at("ammoPouch")[i].get<int>());
            }
        }
        h.cityStorage={};
        if(hj.contains("cityStorage")){
            const auto& cs=hj.at("cityStorage");
            if(!cs.is_array() || cs.size()!=ControlsScene::kCityStorageSlots)
                throw std::invalid_argument("Invalid cityStorage slot count");
            for(size_t i=0;i<ControlsScene::kCityStorageSlots;++i){
                if(cs[i].value("occupied",false)){
                    h.cityStorage[i].occupied=true;
                    h.cityStorage[i].item=State::StoredItemSnapshot::fromJson(cs[i].at("item"));
                }
            }
        }
        if(hj.contains("exploredSeed") && hj.at("exploredSeed").is_array() && hj.at("exploredSeed").size()==8){
            for(size_t f=0;f<8;++f)h.exploredSeed[f]=hj.at("exploredSeed")[f].get<uint32_t>();
        }
        if(hj.contains("exploredRooms") && hj.at("exploredRooms").is_array() && hj.at("exploredRooms").size()==8){
            for(size_t f=0;f<8;++f)h.exploredRooms[f]=hj.at("exploredRooms")[f].get<std::set<int>>();
        }
        restoredHub=std::move(h);
    }
    std::unique_ptr<DungeonRun> resume;
    if((inDungeon() || inCity() || restoredHub.has_value()) && saved.contains("dungeon") && !restoreIntoCity){
        const auto& d=saved.at("dungeon");
        auto size=inDungeon()?state->dungeon->bounds:state->hubLoop.playspace;
        const bool exp=inDungeon()?state->dungeon->layout.expandedFootprint():state->hubLoop.expanded;
        std::optional<dungeon::DungeonLayout::WingCounts> savedWings;
        if(d.contains("wings"))savedWings=d.at("wings").get<dungeon::DungeonLayout::WingCounts>();
        resume=std::make_unique<DungeonRun>(state->assetsRoot,d.at("seed"),size.width,size.depth,d.at("chamber"),exp,savedWings?&*savedWings:nullptr);
        resume->usePsxChests=state->psxAssetsEnabled();
        resume->layout.enter(d.at("chamber"),d.at("complete"));
        if(d.contains("unlockedBossGates")){
            const uint8_t mask=uint8_t(d.at("unlockedBossGates").get<int>() & 0xFF);
            resume->layout.restoreUnlockedBossGateMask(mask);
            resume->refreshArt();
        }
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
                if(!resume->mimic.awakened.contains(key) || hp< -1 ||
                   hp>state->balance.enemy("reliquary_snail").at("health").get<int>() ||
                   (resume->mimic.defeated.contains(key)?hp!=0:hp==0))
                    throw std::invalid_argument("Invalid mimic health");
            }
        }
        resume->awakenedMirrors=d.value("awakenedMirrors",std::set<int>{});
        for(int id:resume->awakenedMirrors){
            bool ok=valid(id);
            if(ok && !falseGlassRoll(resume->seed,id)){
                auto probe=resume->layout;
                probe.enter(id);
                ok=State::isDoppelgangerRoom(probe.room(),resume->seed);
            }
            if(!ok)throw std::invalid_argument("Invalid awakened mirror");
        }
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
               !std::isfinite(w.x+w.z+w.yaw) || (w.health==0)!=resume->cleared.contains(room))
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
    const int retreatedRoom=resume && saved.at("dungeon").value("retreated",false)?resume->layout.index():-1;
    const bool mountedLampLit=saved.value("mountedLampLit",true);
    if(resume){
        auto positioned=saved;
        shiftGroundStations(positioned,*resume,-1.f);
        state->inv.restore(positioned);
    }else state->inv.restore(saved);
    state->psxChestStart.clear();
    state->mountedLampLit=mountedLampLit;
    if(state->deathMenu){
        state->deathMenu=false;
        state->paused=false;
        state->pauseMenu.resetInput();
    }
    if(restoredHub){
        state->hubLoop=std::move(*restoredHub);
    }
    if(resume){
        state->city.reset();state->lastCityArtRevision=0;
        state->endCombatMotion();state->retreatedRoom=retreatedRoom;state->retreatHeld=false;
        state->dungeon=std::move(resume);
        state->savedAnatomy.clear();state->extraEnemies.clear();
        state->vistaEnemies.clear();state->vistaEnemiesRoom=-1;
        state->roomDecorations.clear();state->shatteredDecorations.clear();state->roomDecorationsRoom=-1;
        state->arenaCovers.clear();state->savedCoverHp.clear();state->coverDebris.clear();state->arenaCoversRoom=-1;
        state->floorBoss.reset();state->defeatedBossFloors.clear();
        const uint8_t restoredBossMask=state->dungeon->layout.unlockedBossGateMask();
        for(int f=0;f<8;++f)if((restoredBossMask & (1u<<f))!=0u)state->defeatedBossFloors.insert(f);
        state->enemyHazardCooldown.fill(0.f);state->surgicalDotCarry.fill(0.f);state->totalEnemyTrapHits=0;
        state->groupLootDropped.clear();state->totalGroupLootDrops=0;
        for(int clearedKey:state->dungeon->cleared)
            state->groupLootDropped.insert(DungeonRun::woundRoom(clearedKey));
        for(uint64_t lid:state->dungeon->levitatingLoot){
            if(auto git=state->dungeon->groundRooms.find(lid);git!=state->dungeon->groundRooms.end())
                state->groupLootDropped.insert(git->second);
        }
    }else if(restoredHub && restoreIntoCity){
        // Loading a City Hub save ALWAYS rolls a fresh random City weather!
        state->enterCityHubInternal(restoredCityDistrict,true);
    }
    state->resetCrossing();
    state->verticalDrop.reset();state->elevatorChainTimer=0.f;state->elevatorCallHeld={};
    state->avatar.resetInjuryMotion();state->interrupt();state->dockBook();state->open=false;state->psxPackUnfold=0.f;state->falling.clear();
    state->parchmentInk.reset();
    state->lastMarginScribbleVerts=0;
    state->lastMarginScribblesInBounds=false;
    state->lastDisciplineScribbleVerts.fill(0);
    for(auto& b:state->bolts)state->target->miss(b.ticket);
    state->bolts.clear();state->target->restart();state->counterWeapon.clear();
    state->sounds.clear();state->exertionDelay=0;
    state->metabolic=0;state->walked=0;
    state->stationRestedItems.clear();state->reinforcedItems.clear();state->workroomCrafts=0;
    state->workroomHoldTimer.fill(0.f);state->workroomHoldItem.fill(0);state->workroomCooldown.fill(0.f);
    for(const auto& [id,item]:state->inv.items()){
        if(item.location.place==Place::Ground){
            if(state->dungeon && state->dungeon->art.service &&
               state->dungeon->art.service->kind!=dungeon::Service::Dining &&
               state->itemInCurrentDungeonRoom(id) &&
               state->stationAcceptsItem(state->dungeon->art.service->kind,id) &&
               state->inServiceWorkZone(*state->dungeon->art.service,item.location.position)){
                state->stationRestedItems.insert(id);
            }else if(!state->dungeon || !state->dungeon->levitatingLoot.contains(id)){
                state->falling[id]=0;
            }
        }
    }
    if(state->dungeon){
        state->initBossArenaEncounter();
        if(saved.contains("dungeon") && state->floorBoss.active){
            const auto& dj=saved.at("dungeon");
            if(dj.value("bossIntroPlayed",false)){
                state->floorBoss.introActive=false;
                state->floorBoss.introCompleted=true;
                state->floorBoss.introPreviewPinned=false;
                if(auto* st=state->surgicalEncounter.slotStateMut(0); st && st->is_boss)
                    st->boss_intro_played=true;
            }
            if(dj.contains("bossArenaStage")){
                const int stg=std::clamp(dj.at("bossArenaStage").get<int>(),0,2);
                if(state->dungeon->setBossArenaStage(state->floorBoss.floor,stg,1.f))++state->meshSerial;
                state->rebuildArenaCover(true);
            }
        }
    }
}
void ControlsScene::setSurgicalEnabled(bool enabled){
    state->surgicalEnabled=enabled;
    if(!state->relicSet)state->relicSet.emplace(state->assetsRoot);
    if(!state->psx)state->psx.emplace(state->assetsRoot);
    state->avatar.usePsxSleeves(state->assetsRoot,true);
    state->endCombatMotion();state->retreatedRoom=-1;
    if(state->dungeon){state->dungeon->usePsxChests=true;state->dungeon->refreshArt();}
    state->surgicalEncounter.resetAll();
    state->roomDecorations.clear();state->roomDecorationsRoom=-1;
    if(enabled && state->dungeon && state->dungeon->layout.room().bossArena){
        state->floorBoss.roomIndex=-1;
        state->initBossArenaEncounter();
    }
    if(enabled)state->syncSurgicalSlots();
}
bool ControlsScene::surgicalCombatEnabled()const{return state->surgicalEnabled;}
bool ControlsScene::surgicalEncounterActive()const{return state->surgicalEnabled && state->surgicalEncounterLive;}
float ControlsScene::surgicalZoneIntegrity(int slot,int zone)const{
    if(zone<0 || zone>=int(surgical::HitZone::Count))return 0.f;
    const auto* st=state->surgicalEncounter.slotState(slot);
    return st?st->zone(static_cast<surgical::HitZone>(zone)).integrityFraction():0.f;
}
bool ControlsScene::surgicalZoneSevered(int slot,int zone)const{
    if(zone<0 || zone>=int(surgical::HitZone::Count))return false;
    const auto* st=state->surgicalEncounter.slotState(slot);
    return st && st->zone(static_cast<surgical::HitZone>(zone)).severed;
}
std::optional<iron::Vec3> ControlsScene::surgicalZoneWorldPos(int slot,int zone)const{
    if(zone<0 || zone>=int(surgical::HitZone::Count))return {};
    const auto* st=state->surgicalEncounter.slotState(slot);
    if(!st || !st->alive())return {};
    return st->zoneWorldPos(static_cast<surgical::HitZone>(zone));
}
bool ControlsScene::surgicalEnemyDisarmed(int slot)const{
    const auto* st=state->surgicalEncounter.slotState(slot);
    return st && st->primary_tell_disarmed;
}
bool ControlsScene::surgicalEnemyCrippled(int slot)const{
    const auto* st=state->surgicalEncounter.slotState(slot);
    return st && st->legs_crippled;
}
bool ControlsScene::surgicalEnemyCoreRuptured(int slot)const{
    const auto* st=state->surgicalEncounter.slotState(slot);
    return st && st->core_ruptured;
}
size_t ControlsScene::surgicalDetachedPartsCount()const{
    return state->surgicalEncounter.detachedParts.size();
}
int ControlsScene::surgicalSeverCount()const{
    return state->surgicalEncounter.totalSevers;
}
size_t ControlsScene::ejectedBrassCount()const{return state->ejectedBrass.size();}
float ControlsScene::worldTimeScale()const{return state->effectiveWorldTimeScale();}
float ControlsScene::worldDesaturate()const{return state->effectiveWorldDesaturate();}
bool ControlsScene::ladderGripping()const{
    return state->freeLadder.gripping[0] || state->freeLadder.gripping[1];
}
float ControlsScene::ladderLift()const{
    if(state->dungeon && state->dungeon->layout.room().obstacle.kind==dungeon::BodyMove::Ladder)
        return state->dungeon->layout.traversal().lift;
    return 0.f;
}
bool ControlsScene::ladderFarSide()const{
    if(state->dungeon && state->dungeon->layout.room().obstacle.kind==dungeon::BodyMove::Ladder)
        return state->dungeon->layout.traversal().farSide;
    return false;
}
bool ControlsScene::elevatorActive()const{
    return state->dungeon && state->dungeon->layout.carrier()!=nullptr;
}
bool ControlsScene::elevatorAboard()const{
    const auto* c=state->dungeon?state->dungeon->layout.carrier():nullptr;
    return c && c->aboard;
}
bool ControlsScene::elevatorMoving()const{
    const auto* c=state->dungeon?state->dungeon->layout.carrier():nullptr;
    return c && c->moving;
}
float ControlsScene::elevatorDeckY()const{
    const auto* c=state->dungeon?state->dungeon->layout.carrier():nullptr;
    return c?c->deckY:0.f;
}
float ControlsScene::elevatorTravelSpanM()const{
    const auto* c=state->dungeon?state->dungeon->layout.carrier():nullptr;
    return c?c->travelSpan():0.f;
}
bool ControlsScene::callElevator(bool toUpper){
    if(!state->dungeon)return false;
    return state->dungeon->layout.callCarrier(toUpper);
}
bool ControlsScene::dropFalling()const{
    return state->verticalDrop.falling;
}
float ControlsScene::dropVisualOffsetM()const{
    return state->verticalDrop.visualOffsetY;
}
int ControlsScene::dropLandingCount()const{
    return state->verticalDrop.landingCount;
}
float ControlsScene::lastDropLandingM()const{
    return state->verticalDrop.lastLandingDropM;
}
float ControlsScene::gravityWellAngleRad()const{
    if(!state->dungeon)return 0.f;
    const auto& r=state->dungeon->layout.room();
    switch(r.aspect){
    case dungeon::GalleryAspect::Transverse: return iron::pi*.5f;
    case dungeon::GalleryAspect::Inverted:   return iron::pi;
    case dungeon::GalleryAspect::Street:     return r.escherFlight?iron::pi*.5f:0.f;
    }
    return 0.f;
}
bool ControlsScene::gravityWellActive()const{
    if(!state->dungeon)return false;
    const auto& r=state->dungeon->layout.room();
    return r.escherFlight || r.aspect!=dungeon::GalleryAspect::Street;
}
float ControlsScene::gravityWorldRollRad()const{return state->gravityVisual.currentAngle;}
iron::Vec3 ControlsScene::gravityWorldRollAxis()const{return state->gravityVisual.axis;}
iron::Vec3 ControlsScene::gravityWorldRollAnchor()const{return state->gravityVisual.anchor;}
bool ControlsScene::gravityShiftCueActive()const{return state->gravityVisual.cueTimer>0.f;}
size_t ControlsScene::roomDecorationCount()const{
    return state->roomDecorations.size();
}
std::optional<iron::Vec3> ControlsScene::roomDecorationCenter(size_t index)const{
    if(index>=state->roomDecorations.size())return std::nullopt;
    const auto& d=state->roomDecorations[index];
    return d.foot+iron::Vec3{0.f,d.height*.50f,0.f};
}
std::string ControlsScene::roomDecorationId(size_t index)const{
    if(index>=state->roomDecorations.size())return {};
    return state->roomDecorations[index].id;
}
bool ControlsScene::roomDecorationShattered(size_t index)const{
    if(index>=state->roomDecorations.size())return false;
    return state->roomDecorations[index].shattered;
}
float ControlsScene::roomDecorationFrame(size_t index)const{
    if(index>=state->roomDecorations.size() || !state->psx)return -1.f;
    const auto& d=state->roomDecorations[index];
    if(!state->psx->hasDecoration(d.id))return -1.f;
    return state->decorationFrame(d,state->psx->decoration(d.id));
}
float ControlsScene::roomCeilingY(iron::Vec3 at)const{
    if(!state->dungeon)return 2.60f;
    return State::roomCeilingYAt(state->dungeon->layout.room(),at.x,at.z);
}
std::vector<iron::Vec3> ControlsScene::currentRoomGroundLootPositions()const{
    std::vector<iron::Vec3> out;
    if(!state->dungeon)return out;
    for(const auto& [id,item]:state->inv.items()){
        if(item.location.place!=Place::Ground)continue;
        if(!state->itemInCurrentDungeonRoom(id))continue;
        out.push_back(item.location.position);
    }
    return out;
}
bool ControlsScene::rifleLeverLockedOpen(int hand)const{
    if(hand<0 || hand>1)return false;
    return state->grip[hand].leverLockedOpen;
}
float ControlsScene::rifleLeverProgress(int hand)const{
    if(hand<0 || hand>1)return 0.f;
    return std::max(state->grip[hand].rifleLever.progress(),state->grip[hand].leverOpenProgress);
}
bool ControlsScene::rifleTriggerBlocked(int hand)const{
    if(hand<0 || hand>1)return false;
    return state->grip[hand].triggerBlockedUntilRelease || state->grip[hand].postPumpGuardTimer>0.f;
}
std::optional<iron::Vec3> ControlsScene::rifleGlyphMountWorld(int hand)const{
    if(hand<0 || hand>1)return std::nullopt;
    const auto id=state->inv.at(Place::Hand,hand);
    if(!id)return std::nullopt;
    const auto& key=state->inv.items().at(id).key;
    if(!Inventory::leverRifle(key))return std::nullopt;
    const auto& gun=state->profileFor(key);
    if(!gun.at("contacts").contains("glyphMount"))return std::nullopt;
    const auto& g=state->grip[hand];
    Pose pose=g.spring.initialized()?g.displayed:(state->hands[hand]?state->weaponPose(hand):Pose{});
    if(g.spring.initialized())pose.p=g.spring.point({});
    return hands::apply(pose,vec(gun.at("contacts").at("glyphMount")));
}
std::optional<iron::Vec3> ControlsScene::rifleLoadPortWorld(int hand)const{
    if(hand<0 || hand>1)return std::nullopt;
    const auto id=state->inv.at(Place::Hand,hand);
    if(!id)return std::nullopt;
    const auto& item=state->inv.items().at(id);
    const auto& key=item.key;
    if(!Inventory::leverRifle(key))return std::nullopt;
    const auto& gun=state->profileFor(key);
    const auto& g=state->grip[hand];
    if(gun.at("contacts").contains("cylinderFace")){
        const float openFrac=g.cylinderTouch?g.cylinderTravel:(item.breechOpen?std::max(g.breechVisual,1.f):g.breechVisual);
        const Vec3 local=State::pistolCylinderFace(gun)+state->cylinderTravel(key,gun,hand,openFrac);
        if(g.spring.initialized())return g.spring.point(local);
        if(state->hands[hand])return hands::apply(state->weaponPose(hand),local);
    }
    if(auto slot=heldWeaponLoadSlotWorld(hand))return slot;
    return std::nullopt;
}
std::optional<iron::Vec3> ControlsScene::weaponSupportGripWorld(int hand)const{
    if(hand<0 || hand>1)return std::nullopt;
    const auto id=state->inv.at(Place::Hand,hand);
    if(!id)return std::nullopt;
    const auto& key=state->inv.items().at(id).key;
    const auto& gun=state->profileFor(key);
    const auto& slot=gun.at("contacts").at("supportGrip");
    if(slot.is_null())return std::nullopt;
    const auto& g=state->grip[hand];
    if(g.bladeFlex.ready)return g.bladeFlex.point(vec(slot));
    if(g.spring.initialized())return g.spring.point(vec(slot));
    if(state->hands[hand])return hands::apply(state->weaponPose(hand),vec(slot));
    return std::nullopt;
}
std::optional<iron::Vec3> ControlsScene::heldWeaponHiltWorld(int hand)const{
    if(hand<0 || hand>1 || !state->hands[hand] || state->player.weapon(hand).empty())return std::nullopt;
    const auto& g=state->grip[hand];
    if(g.bladeFlex.ready)return g.bladeFlex.point({});
    if(g.spring.initialized())return g.spring.point({});
    return state->weaponPose(hand).p;
}
std::optional<iron::Vec3> ControlsScene::heldWeaponHeadWorld(int hand)const{
    if(hand<0 || hand>1 || !state->hands[hand] || state->player.weapon(hand).empty())return std::nullopt;
    const auto& key=state->player.weapon(hand);
    const auto& contacts=state->profile(hand).at("contacts");
    Vec3 headLocal{};
    if(contacts.contains("bladeHead")){
        headLocal=vec(contacts.at("bladeHead"));
    }else if(const auto* model=state->relic(key)){
        headLocal=model->bladeHeadLocal();
    }else{
        return std::nullopt;
    }
    const auto& g=state->grip[hand];
    if(g.bladeFlex.ready)return g.bladeFlex.point(headLocal);
    if(g.spring.initialized())return g.spring.point(headLocal);
    return hands::apply(state->weaponPose(hand),headLocal);
}
std::optional<iron::Vec3> ControlsScene::heldWeaponTipWorld(int hand)const{
    if(hand<0 || hand>1 || !state->hands[hand] || state->player.weapon(hand).empty())return std::nullopt;
    const auto& g=state->grip[hand];
    const auto& contacts=state->profile(hand).at("contacts");
    if(!contacts.contains("strikeFace"))return std::nullopt;
    const Vec3 tipLocal=vec(contacts.at("strikeFace").at("center"));
    if(g.bladeFlex.ready)return g.bladeFlex.point(tipLocal);
    if(g.spring.initialized())return g.spring.point(tipLocal);
    return hands::apply(state->weaponPose(hand),tipLocal);
}
std::optional<iron::Vec3> ControlsScene::heldWeaponMuzzleWorld(int hand)const{
    if(hand<0 || hand>1 || !state->hands[hand] || state->player.weapon(hand).empty())return std::nullopt;
    const auto& g=state->grip[hand];
    const auto& contacts=state->profile(hand).at("contacts");
    if(!contacts.contains("returnSocket"))return std::nullopt;
    const Vec3 muzzleLocal=vec(contacts.at("returnSocket").at("center"));
    if(g.spring.initialized())return g.spring.point(muzzleLocal);
    return hands::apply(state->weaponPose(hand),muzzleLocal);
}
std::optional<iron::Vec3> ControlsScene::heldWeaponButtstockWorld(int hand)const{
    if(hand<0 || hand>1 || !state->hands[hand] || state->player.weapon(hand).empty())return std::nullopt;
    const auto& key=state->player.weapon(hand);
    const auto& contacts=state->profile(hand).at("contacts");
    Vec3 buttLocal{};
    if(contacts.contains("buttstock")){
        buttLocal=vec(contacts.at("buttstock"));
    }else if(const auto* model=state->relic(key)){
        buttLocal=model->buttstockLocal();
    }else{
        return std::nullopt;
    }
    const auto& g=state->grip[hand];
    if(g.spring.initialized())return g.spring.point(buttLocal);
    return hands::apply(state->weaponPose(hand),buttLocal);
}
std::optional<iron::Vec3> ControlsScene::heldWeaponLoadSlotWorld(int hand)const{
    if(hand<0 || hand>1 || !state->hands[hand] || state->player.weapon(hand).empty())return std::nullopt;
    const auto id=state->inv.at(Place::Hand,hand);
    if(!id)return std::nullopt;
    const auto& item=state->inv.items().at(id);
    const auto& g=state->grip[hand];
    if(const auto* model=state->relic(item.key)){
        const float frame=state->relicFrame(*model,item,hand);
        if(auto slot=model->tag("tag_load_slot",frame)){
            const Vec3 local=State::mirrorLocal(*slot,state->mirrorRelicPistol(hand,item.key));
            if(g.spring.initialized())return g.spring.point(local);
            return hands::apply(state->weaponPose(hand),local);
        }
    }
    return std::nullopt;
}
float ControlsScene::heldWeaponBladeFlexM(int hand)const{
    if(hand<0 || hand>1)return 0.f;
    const auto& g=state->grip[hand];
    return g.bladeFlex.ready?iron::length(g.bladeFlex.bendWorld):0.f;
}
bool ControlsScene::mimicActive()const{
    if(!state->dungeon)return false;
    if(state->dungeon->mimic.active>=0 && state->target && state->target->health()>0)return true;
    for(const auto& e:state->extraEnemies)
        if(e.isMimic && e.foe && e.foe->health()>0)return true;
    return false;
}
std::optional<iron::Vec3> ControlsScene::mimicCenterWorld()const{
    if(!state->dungeon)return std::nullopt;
    if(state->dungeon->mimic.active>=0 && state->target && state->target->health()>0)
        return state->targetCenter();
    for(const auto& e:state->extraEnemies)
        if(e.isMimic && e.foe && e.foe->health()>0)
            return e.foot+iron::Vec3{0.f,e.height*.50f,0.f};
    return std::nullopt;
}
int ControlsScene::mimicHealth()const{
    if(!state->dungeon)return 0;
    if(state->dungeon->mimic.active>=0 && state->target)return state->target->health();
    for(const auto& e:state->extraEnemies)
        if(e.isMimic && e.foe && e.foe->health()>0)return e.foe->health();
    return 0;
}
int ControlsScene::parryCount()const{
    return state->totalParries;
}
int ControlsScene::dodgeCount()const{
    return state->totalDodges;
}
bool ControlsScene::bulletTimeActive()const{
    return state->effectiveWorldTimeScale()<.90f;
}
bool ControlsScene::counterOpeningActive(int slot)const{
    if(const auto* st=state->surgicalEncounter.slotState(slot))return st->isCounterOpen();
    return false;
}
bool ControlsScene::attackingLimbTelegraphActive(int slot)const{
    if(slot<0){
        for(bool b:state->attackingLimbTelegraphFrame)if(b)return true;
        return false;
    }
    if(slot>=int(surgical::SurgicalEncounter::kMaxSlots))return false;
    return state->attackingLimbTelegraphFrame[size_t(slot)];
}
bool ControlsScene::enemyWallAnchored(int slot)const{
    if(!state->dungeon)return true;
    const auto* st=state->surgicalEncounter.slotState(slot);
    if(!st || !st->alive() || !st->isWallOrCeilingCrawling())return true;
    const auto& room=state->dungeon->layout.room();
    if(room.outdoors)return false;
    if(st->crawl_surface==surgical::CrawlSurface::Ceiling){
        const float fy=room.height(st->foot.x,st->foot.z);
        const float cy=State::roomCeilingYAt(room,st->foot.x,st->foot.z);
        return cy>=fy+1.90f && room.walkable(st->foot);
    }
    return state->findVerifiedSolidWall(room,st->foot,.50f).has_value();
}
float ControlsScene::enemyDistanceToSolidWall(int slot)const{
    if(!state->dungeon)return 0.f;
    const auto* st=state->surgicalEncounter.slotState(slot);
    if(!st || !st->alive())return 0.f;
    const auto& room=state->dungeon->layout.room();
    if(const auto wall=state->findVerifiedSolidWall(room,st->foot,12.f))return wall->distM;
    return 999.f;
}
float ControlsScene::jumpVaultLiftM()const{return state->jumpVault.liftY;}
int ControlsScene::activeEnemyCount()const{return state->activeLivingEnemyCount();}
int ControlsScene::swarmEnemyCount()const{
    int count=0;
    if(state->dungeon && state->dungeon->enemyPresent() && state->target && state->target->health()>0){
        const std::string pid=state->psxEnemyId(state->dungeon->residentKey(false),0);
        const std::string check=pid.empty()?std::string(state->dungeon->actorId(false)):pid;
        if(surgical::isWeakSwarmSpecies(check))++count;
    }
    for(const auto& e:state->extraEnemies)if(e.isSwarm && e.foe && e.foe->health()>0)++count;
    return count;
}
int ControlsScene::pursuingEnemyCount()const{
    int count=0;
    for(const auto& e:state->extraEnemies)if(e.isPursuer && e.foe && e.foe->health()>0)++count;
    return count;
}
std::vector<iron::Vec3> ControlsScene::pursuingEnemyPositions()const{
    std::vector<iron::Vec3> out;
    for(const auto& e:state->extraEnemies)
        if(e.isPursuer && e.foe && e.foe->health()>0)out.push_back(e.foot);
    return out;
}
std::optional<iron::Vec3> ControlsScene::gateToRoomCenter(int destRoom)const{
    if(!state->dungeon)return {};
    if(const auto gf=state->dungeon->layout.room().gateTo(destRoom))return gf->center;
    return {};
}
int ControlsScene::visibleVistaEnemyCount()const{
    int count=0;
    for(const auto& ve:state->vistaEnemies)
        if(!ve.dead && ve.hasVirtualLos && ve.foe && ve.foe->health()>0)++count;
    return count;
}
std::vector<iron::Vec3> ControlsScene::visibleVistaEnemyCenters()const{
    std::vector<iron::Vec3> out;
    for(const auto& ve:state->vistaEnemies){
        if(!ve.dead && ve.hasVirtualLos && ve.foe && ve.foe->health()>0)
            out.push_back(ve.worldFoot+iron::Vec3{0.f,ve.height*.52f,0.f});
    }
    return out;
}
bool ControlsScene::allGroundLootInsideNavigablePlayspace()const{
    if(!state->dungeon)return true;
    const auto& room=state->dungeon->layout.room();
    for(const auto& [id,item]:state->inv.items()){
        if(item.location.place!=Place::Ground)continue;
        if(!state->itemInCurrentDungeonRoom(id))continue;
        // Chest reward drops spawn directly above the open chest interior (not pulled away).
        if(state->chestLootIds.contains(id))continue;
        const Vec3 p=item.location.position;
        if(!room.walkable(p))return false;
        if(!room.inNavigablePlayspace(p,0.f))return false;
        if(!room.path.empty() && !room.reachableFromRoute(p))return false;
    }
    return true;
}
bool ControlsScene::enemyBurning(int slot)const{
    if(state->surgicalEncounter.isSlotBurning(slot))return true;
    if(slot>=2 && size_t(slot-2)<state->extraEnemies.size()){
        const auto& a=state->extraEnemies[size_t(slot-2)].anatomy;
        return a.cauterized_burning && a.burn_timer_s>0.f;
    }
    return false;
}
int ControlsScene::enemyTrapHitsTotal()const{
    return state->totalEnemyTrapHits;
}
bool ControlsScene::enemyCrawling(int slot)const{
    if(const auto* st=state->surgicalEncounter.slotState(slot))return st->isWallOrCeilingCrawling();
    if(slot>=2 && size_t(slot-2)<state->extraEnemies.size())
        return state->extraEnemies[size_t(slot-2)].anatomy.isWallOrCeilingCrawling();
    return false;
}
float ControlsScene::enemyCrawlRollRad(int slot)const{
    if(const auto* st=state->surgicalEncounter.slotState(slot))return st->crawl_roll_rad;
    if(slot>=2 && size_t(slot-2)<state->extraEnemies.size())
        return state->extraEnemies[size_t(slot-2)].anatomy.crawl_roll_rad;
    return 0.f;
}
float ControlsScene::enemyFootY(int slot)const{
    if(const auto* st=state->surgicalEncounter.slotState(slot))return st->foot.y;
    if(slot==0 && state->dungeon)return state->dungeon->denizen.y;
    if(slot>=2 && size_t(slot-2)<state->extraEnemies.size())
        return state->extraEnemies[size_t(slot-2)].anatomy.foot.y;
    return 0.f;
}
bool ControlsScene::windowBreakInTriggered()const{
    return state->dungeon && state->windowBrokenRooms.contains(state->dungeon->layout.index());
}
bool ControlsScene::brokenWindowGeometryActive()const{
    return state->dungeon && state->dungeon->isWindowBroken(state->dungeon->layout.index());
}
float ControlsScene::windowAmbushChanceForCurrentRoom()const{
    return state->windowAmbushChanceForCurrentRoom();
}
bool ControlsScene::triggerWindowBreakInAmbush(){
    return state->spawnWindowBreakIn(true);
}
bool ControlsScene::windowAmbushBreaching()const{
    if(!state->dungeon)return false;
    const int cur=state->dungeon->layout.index();
    for(const auto& e:state->extraEnemies){
        if(e.roomIndex==cur && e.isWindowAmbush && e.foe && e.foe->health()>0 && e.breachingWindow)return true;
    }
    return false;
}
std::optional<Vec3> ControlsScene::windowAmbushPosition()const{
    if(!state->dungeon)return std::nullopt;
    const int cur=state->dungeon->layout.index();
    for(const auto& e:state->extraEnemies){
        if(e.roomIndex==cur && e.isWindowAmbush && e.foe && e.foe->health()>0)return e.foot;
    }
    return std::nullopt;
}
std::optional<Vec3> ControlsScene::windowAmbushLandingPosition()const{
    if(!state->dungeon)return std::nullopt;
    const int cur=state->dungeon->layout.index();
    for(const auto& e:state->extraEnemies){
        if(e.roomIndex==cur && e.isWindowAmbush && e.foe && e.foe->health()>0)return e.breachLanding;
    }
    return std::nullopt;
}
int ControlsScene::heldWeaponDurability(int hand)const{
    if(hand<0 || hand>1)return -1;
    const auto id=state->inv.at(Place::Hand,hand);
    if(!id)return -1;
    return state->inv.items().at(id).durability;
}
int ControlsScene::decorationDropCount()const{
    return state->totalDecorationDrops;
}
bool ControlsScene::enemyEngagedWithPlayer(int slot)const{
    return state->isEngagedWithPlayer(slot);
}
size_t ControlsScene::renderedWeakPointMarkerCount(int slot)const{
    if(inCity() || state->deathScreen.active)return 0u;
    if(slot>=0 && slot<int(surgical::SurgicalEncounter::kMaxSlots))
        return state->lastWeakPointMarkers[size_t(slot)];
    size_t total=0;
    for(size_t n:state->lastWeakPointMarkers)total+=n;
    return total;
}
size_t ControlsScene::activeDismembermentGuideCount(int slot)const{
    if(inCity() || state->deathScreen.active)return 0u;
    if(slot>=0 && slot<int(surgical::SurgicalEncounter::kMaxSlots))
        return state->lastWeakPointMarkers[size_t(slot)]+
               (state->attackingLimbTelegraphFrame[size_t(slot)]?1u:0u);
    size_t total=state->lastVistaLimbTelegraphs;
    for(size_t i=0;i<surgical::SurgicalEncounter::kMaxSlots;++i){
        total+=state->lastWeakPointMarkers[i]+
               (state->attackingLimbTelegraphFrame[i]?1u:0u);
    }
    return total;
}
bool ControlsScene::dismembermentGuidesInFov(int slot)const{
    return state->isSlotInDismembermentFov(slot);
}
float ControlsScene::dismembermentGuideFovHalfAngleDeg()const{
    return surgical::kDismembermentGuideFovHalfAngleDeg;
}
int ControlsScene::combatDirectDamageTaken()const{
    return state->totalDirectDamageTaken;
}
int ControlsScene::combatPoisonDamageTaken()const{
    return state->totalPoisonDamageTaken;
}
void ControlsScene::drawThematicEnemyProjectile(iron::WorldMesh& mesh,iron::Vec3 at,iron::Vec3 velocity,
                                                float diameter,float age,HostileProjectileStyle style,
                                                bool catchable,iron::Vec3 towardViewer){
    Vec3 f,r,u;
    combatfx::basis(velocity,f,r,u);
    const float dist=length(towardViewer);
    const float baseRad=std::clamp(diameter*.46f,.045f,.19f);
    const float s=(dist>.001f)?std::min(baseRad,std::max(.032f,dist*.16f)):baseRad;

    auto emitOcta=[&](Vec3 c,float rx,float ry,float rz,Vec3 colTop,Vec3 colBot){
        const Vec3 px=r*rx, py=u*ry, pz=f*rz;
        const Vec3 top=c+py, bot=c-py;
        const Vec3 ring[4]{c+px,c+pz,c-px,c-pz};
        for(int i=0;i<4;++i){
            const Vec3& a=ring[i], &b=ring[(i+1)%4];
            for(const auto& v:{top,a,b, top,b,a})mesh.push_back({v,colTop,0.f,0.f,3.f});
            for(const auto& v:{bot,b,a, bot,a,b})mesh.push_back({v,colBot,0.f,0.f,3.f});
        }
    };
    auto emitShard=[&](Vec3 base,Vec3 tip,Vec3 sideVec,float halfW,Vec3 col){
        const Vec3 a=base-sideVec*halfW, b=base+sideVec*halfW;
        for(const auto& v:{a,b,tip, a,tip,b})mesh.push_back({v,col,0.f,0.f,3.f});
    };
    auto emitRod=[&](Vec3 a,Vec3 b,float rad,Vec3 col){
        const size_t start=mesh.size();
        rod(mesh,a,b,rad,col);
        for(size_t i=start;i<mesh.size();++i)mesh[i].textured=3.f;
    };

    switch(style){
    case HostileProjectileStyle::Bile:{
        // Bubbling sickly yellow-green multi-glob bile mass + trailing mucus droplets & strands
        const Vec3 bileHi{.86f,.94f,.24f};
        const Vec3 bileMid{.58f,.78f,.12f};
        const Vec3 bileDark{.30f,.44f,.06f};
        const float pulse=1.f+.14f*std::sin(age*14.f);
        emitOcta(at,s*1.05f*pulse,s*.92f*(2.f-pulse),s*1.15f,bileHi,bileDark);
        // 4 bubbling satellite blisters pulsing around the central glob
        for(int i=0;i<4;++i){
            const float ang=age*4.5f+float(i)*(iron::pi*.5f);
            const float bub=.36f+.14f*std::sin(age*11.f+float(i)*1.7f);
            const Vec3 off=r*(std::cos(ang)*s*.76f)+u*(std::sin(ang)*s*.70f)+f*(std::sin(ang*1.3f)*s*.30f);
            emitOcta(at+off,s*bub,s*bub,s*bub,bileHi,bileMid);
        }
        // Trailing mucus droplets & slimy strands behind -f
        Vec3 prev=at-f*(s*.65f);
        for(int i=1;i<=4;++i){
            const float t=float(i);
            const float wob=std::sin(age*10.f-t*1.4f)*s*.28f;
            const Vec3 drop=at-f*(s*(.85f+t*.82f))+r*wob-u*(s*.12f*t);
            const float dr=s*(.42f-.07f*t);
            emitRod(prev,drop,dr*.36f,bileMid);
            emitOcta(drop,dr*.82f,dr*.76f,dr*1.35f,bileHi,bileDark);
            prev=drop;
        }
        break;
    }
    case HostileProjectileStyle::BloodSplat:{
        // Jagged arterial dark-crimson blood clots & whipping spray ribbon droplets
        const Vec3 bloodBright{.92f,.10f,.12f};
        const Vec3 bloodDeep{.54f,.03f,.05f};
        const Vec3 bloodDark{.28f,.01f,.02f};
        emitOcta(at,s*.95f,s*.88f,s*1.22f,bloodBright,bloodDark);
        // 6 jagged radiating arterial clot spikes
        for(int i=0;i<6;++i){
            const float ang=age*6.2f+float(i)*(iron::pi/3.f);
            const Vec3 dir=iron::unit(r*std::cos(ang)+u*std::sin(ang)-f*.25f,r);
            const Vec3 side=iron::unit(iron::cross(dir,f),u);
            const float spikeLen=s*(1.15f+.35f*std::sin(age*13.f+float(i)*2.1f));
            emitShard(at+dir*(s*.30f),at+dir*spikeLen,side,s*.24f,(i%2==0)?bloodBright:bloodDeep);
        }
        // 5 trailing arterial blood-spray ribbons & droplets
        for(int i=1;i<=5;++i){
            const float t=float(i);
            const float phase=age*12.f-t*1.1f;
            const Vec3 pos=at-f*(s*(.70f+t*.76f))+r*(std::sin(phase)*s*.42f)+u*(std::cos(phase*1.2f)*s*.34f);
            const Vec3 tail=pos-f*(s*.55f);
            emitRod(pos,tail,s*(.18f-.022f*t),bloodDeep);
            emitOcta(pos,s*(.30f-.035f*t),s*(.24f-.025f*t),s*(.48f-.05f*t),bloodBright,bloodDark);
        }
        break;
    }
    case HostileProjectileStyle::Acid:{
        // Bright sizzling chartreuse-lime corrosive glob + rising acid mist wisps & corrosive droplets
        const Vec3 acidCore{.42f,1.00f,.14f};
        const Vec3 acidFizz{.86f,1.00f,.48f};
        const Vec3 acidDeep{.16f,.58f,.05f};
        const float sizz=1.f+.16f*std::sin(age*22.f);
        emitOcta(at,s*1.02f*sizz,s*.78f,s*1.12f,acidFizz,acidCore);
        // Sizzling outer caustic ring halo
        for(int i=0;i<6;++i){
            const float a0=age*7.f+float(i)*(iron::pi/3.f);
            const float a1=a0+iron::pi/3.f;
            const Vec3 p0=at+r*(std::cos(a0)*s*1.20f)+u*(std::sin(a0)*s*1.05f);
            const Vec3 p1=at+r*(std::cos(a1)*s*1.20f)+u*(std::sin(a1)*s*1.05f);
            emitRod(p0,p1,s*.11f,acidFizz);
        }
        // 6 drifting upward-curling acid mist wisps & trailing corrosive droplets
        for(int i=1;i<=6;++i){
            const float t=float(i);
            const float curl=std::sin(age*14.f+t*1.6f);
            const Vec3 mist=at-f*(s*(.55f+t*.68f))+r*(curl*s*.46f)+u*(s*(.26f*t+.12f*std::cos(age*10.f+t)));
            const float mr=s*(.26f-.025f*t);
            emitOcta(mist,mr,mr*1.35f,mr,acidFizz,acidCore);
            const Vec3 drop=at-f*(s*(.65f+t*.62f))-u*(s*.18f*t)+r*(-curl*s*.22f);
            emitOcta(drop,mr*.85f,mr*.85f,mr*1.2f,acidCore,acidDeep);
        }
        break;
    }
    case HostileProjectileStyle::RangedWeapon:{
        // Sleek metallic crossbow bolt / iron dart / harpoon slug with steel glint & bright spark trail
        const Vec3 steelGlint{.94f,.97f,1.00f};
        const Vec3 gunmetal{.46f,.50f,.58f};
        const Vec3 brassFletch{.88f,.68f,.26f};
        const Vec3 sparkGold{1.00f,.86f,.40f};
        // Tapered forged iron shaft & razor steel arrowhead aligned along f
        const Vec3 tip=at+f*(s*2.45f);
        const Vec3 neck=at+f*(s*1.15f);
        const Vec3 tail=at-f*(s*2.15f);
        emitRod(tail,neck,s*.22f,gunmetal);
        emitOcta((neck+tip)*.5f,s*.38f,s*.38f,s*.82f,steelGlint,gunmetal);
        // Bright specular arrowhead edge facets
        emitShard(neck,tip,r,s*.46f,steelGlint);
        emitShard(neck,tip,u,s*.46f,steelGlint);
        // Crossed tarnished-brass fletching vanes at the rear
        const Vec3 fletchFront=at-f*(s*1.05f);
        emitShard(tail,fletchFront,r,s*.68f,brassFletch);
        emitShard(tail,fletchFront,u,s*.68f,brassFletch);
        // Bright steel-gold spark streaks trailing behind the tail
        for(int i=1;i<=4;++i){
            const float t=float(i);
            const float jit=std::sin(age*26.f+t*2.7f)*s*.35f;
            const Vec3 spA=tail-f*(s*(.30f+t*.65f))+r*jit+u*(std::cos(age*21.f+t*1.9f)*s*.28f);
            const Vec3 spB=spA-f*(s*.65f);
            emitRod(spA,spB,s*.085f,(i%2==0)?steelGlint:sparkGold);
        }
        break;
    }
    case HostileProjectileStyle::Magic:
    default:{
        // Luminous teal-violet arcane sigil ember / ghostly censer fire wisp with orbiting rune sparks
        const Vec3 arcaneTeal{.16f,.96f,.88f};
        const Vec3 arcaneViolet{.78f,.34f,1.00f};
        const Vec3 arcaneWhite{.82f,1.00f,.98f};
        const float pulse=1.f+.12f*std::sin(age*12.f);
        // Inner luminous spectral teal flame crystal
        emitOcta(at,s*.78f*pulse,s*1.10f*pulse,s*1.15f,arcaneWhite,arcaneTeal);
        // 2 counter-rotating violet arcane sigil rings
        const float spinA=age*5.5f, spinB=-age*4.2f;
        const int segs=6;
        for(int i=0;i<segs;++i){
            const float a0=spinA+float(i)*(2.f*iron::pi/float(segs));
            const float a1=spinA+float(i+1)*(2.f*iron::pi/float(segs));
            const Vec3 p0=at+r*(std::cos(a0)*s*1.48f)+u*(std::sin(a0)*s*1.48f);
            const Vec3 p1=at+r*(std::cos(a1)*s*1.48f)+u*(std::sin(a1)*s*1.48f);
            emitRod(p0,p1,s*.095f,arcaneViolet);
        }
        for(int i=0;i<4;++i){
            const float b0=spinB+float(i)*(iron::pi*.5f);
            const float b1=spinB+float(i+1)*(iron::pi*.5f);
            const Vec3 q0=at+r*(std::cos(b0)*s*1.15f)+f*(std::sin(b0)*s*1.15f);
            const Vec3 q1=at+r*(std::cos(b1)*s*1.15f)+f*(std::sin(b1)*s*1.15f);
            emitRod(q0,q1,s*.075f,arcaneTeal);
        }
        // 4 orbiting rune spark motes spiralling around the ghostly censer fire trail
        for(int i=1;i<=4;++i){
            const float t=float(i);
            const float orb=age*7.5f+t*1.65f;
            const Vec3 mote=at-f*(s*(.55f+t*.78f))+r*(std::cos(orb)*s*.65f)+u*(std::sin(orb)*s*.65f);
            emitOcta(mote,s*.20f,s*.28f,s*.20f,(i%2==0)?arcaneViolet:arcaneTeal,arcaneWhite);
        }
        // Ghostly teal-violet wisp tail ribbon
        emitShard(at-f*(s*.25f),at-f*(s*3.4f),r,s*.48f,arcaneTeal);
        emitShard(at-f*(s*.25f),at-f*(s*3.4f),u,s*.48f,arcaneViolet);
        break;
    }
    }

    // Subtle catchable affordance glint ticks (preserves unmistakable thematic silhouette!)
    if(catchable){
        const Vec3 catchGlow{.95f,.98f,1.00f};
        const float cr=s*1.58f;
        const float tick=s*.34f;
        for(float sx:{-1.f,1.f})for(float sy:{-1.f,1.f}){
            const Vec3 corner=at+r*(sx*cr)+u*(sy*cr);
            emitRod(corner,corner-r*(sx*tick),s*.07f,catchGlow);
            emitRod(corner,corner-u*(sy*tick),s*.07f,catchGlow);
        }
    }
}
void ControlsScene::drawThematicProjectileImpact(iron::WorldMesh& mesh,iron::Vec3 at,iron::Vec3 axis,
                                                 float age,float duration,HostileProjectileStyle style){
    if(duration<=0.f || age<0.f || age>=duration)return;
    const float t=std::clamp(age/duration,0.f,1.f);
    const float fade=1.f-t;
    Vec3 f,r,u;
    combatfx::basis(axis,f,r,u);
    auto emitRod=[&](Vec3 a,Vec3 b,float rad,Vec3 col){
        const size_t start=mesh.size();
        rod(mesh,a,b,rad,col);
        for(size_t i=start;i<mesh.size();++i)mesh[i].textured=3.f;
    };
    auto emitGlob=[&](Vec3 c,float rad,Vec3 col){
        const Vec3 px{rad,0,0}, py{0,rad,0}, pz{0,0,rad};
        const Vec3 top=c+py, bot=c-py;
        const Vec3 ring[4]{c+px,c+pz,c-px,c-pz};
        for(int i=0;i<4;++i){
            const Vec3& a=ring[i], &b=ring[(i+1)%4];
            for(const auto& v:{top,a,b, top,b,a, bot,b,a, bot,a,b})mesh.push_back({v,col,0.f,0.f,3.f});
        }
    };
    const float spread=.08f+.34f*std::sin(t*iron::pi*.65f);
    switch(style){
    case HostileProjectileStyle::Bile:{
        // Wet yellow-green bile splash droplets & bubbling burst
        const Vec3 col{.74f,.88f,.18f};
        for(int i=0;i<8;++i){
            const float a=float(i)*(iron::pi*.25f);
            const Vec3 dir=r*std::cos(a)+u*std::sin(a)+f*.35f;
            const Vec3 p=at+dir*(spread*(.75f+.35f*(i%2)))-Vec3{0.f,.22f*t*t,0.f};
            emitGlob(p,.032f*fade,col);
        }
        break;
    }
    case HostileProjectileStyle::BloodSplat:{
        // Crimson blood-splat impact burst & arterial spray streaks
        const Vec3 col{.86f,.08f,.10f};
        for(int i=0;i<10;++i){
            const float a=float(i)*(iron::pi*.20f);
            const Vec3 dir=iron::unit(r*std::cos(a)+u*std::sin(a)+f*.42f,r);
            emitRod(at+dir*(spread*.25f),at+dir*(spread*1.25f),.010f*fade,col);
            emitGlob(at+dir*(spread*1.25f),.022f*fade,col);
        }
        break;
    }
    case HostileProjectileStyle::Acid:{
        // Sizzling chartreuse-lime splash ring + rising corrosive mist wisps
        const Vec3 col{.56f,1.00f,.24f};
        for(int i=0;i<8;++i){
            const float a=float(i)*(iron::pi*.25f);
            const Vec3 p=at+(r*std::cos(a)+u*std::sin(a))*spread+Vec3{0.f,.28f*t,0.f};
            emitGlob(p,.028f*fade,col);
        }
        break;
    }
    case HostileProjectileStyle::RangedWeapon:{
        // Bright steel-gold metallic ricochet spark shower
        const Vec3 col{1.00f,.88f,.44f};
        for(int i=0;i<8;++i){
            const float a=float(i)*(iron::pi*.25f)+.2f;
            const Vec3 dir=iron::unit(r*std::cos(a)+u*std::sin(a)+f*.65f,f);
            emitRod(at+dir*(spread*.35f),at+dir*(spread*1.45f),.007f*fade,col);
        }
        break;
    }
    case HostileProjectileStyle::Magic:
    default:{
        // Expanding teal-violet arcane sigil ring & rune sparks
        const Vec3 teal{.18f,.96f,.88f}, violet{.78f,.34f,1.00f};
        for(int i=0;i<8;++i){
            const float a0=float(i)*(iron::pi*.25f)+t*2.f;
            const float a1=a0+iron::pi*.25f;
            const Vec3 p0=at+(r*std::cos(a0)+u*std::sin(a0))*spread;
            const Vec3 p1=at+(r*std::cos(a1)+u*std::sin(a1))*spread;
            emitRod(p0,p1,.011f*fade,(i%2==0)?teal:violet);
        }
        break;
    }
    }
}
int ControlsScene::activeLanternStateCode()const{
    return int(state->activeLanternState());
}
int ControlsScene::groupLootDropCount()const{
    return state->totalGroupLootDrops;
}
bool ControlsScene::allEnemiesInsideWalkableRoom()const{
    if(!state->dungeon)return true;
    const auto& room=state->dungeon->layout.room();
    if(state->dungeon->enemyPresent() && state->target && state->target->health()>0){
        if(!room.walkable(state->dungeon->denizen))return false;
    }
    if(state->dungeon->partner && state->partnerTarget && state->partnerTarget->health()>0){
        if(!room.walkable(*state->dungeon->partner))return false;
    }
    for(const auto& e:state->extraEnemies){
        if(e.foe && e.foe->health()>0){
            // A window ambusher mid-breach is actively crashing inward from outside the glass
            // toward its validated walkable corridor landing position.
            const Vec3 checkPt=e.breachingWindow?e.breachLanding:e.foot;
            if(!room.walkable(checkPt))return false;
        }
    }
    return true;
}
float ControlsScene::enemyVisualHeightM(int slot)const{
    if(!state->dungeon)return 1.80f;
    if(slot==0 && state->floorBoss.active)return state->floorBoss.height;
    if(slot==0)return state->enemyHeightFor(state->dungeon->residentKey(),0,state->dungeon->enemyHeight);
    if(slot==1 && state->partnerTarget)
        return state->enemyHeightFor(state->dungeon->residentKey(true),0,1.80f);
    if(slot>=2 && size_t(slot-2)<state->extraEnemies.size())
        return state->extraEnemies[size_t(slot-2)].height;
    return 1.86f;
}
std::string ControlsScene::enemyArchetypeName(int slot)const{
    if(!state->dungeon)return "duelist";
    const auto arch=state->enemyArchetypeFor(state->dungeon->residentKey(),unsigned(std::max(0,slot)));
    return std::string(surgical::archetypeName(arch.archetype));
}
size_t ControlsScene::activeCorpseEvaporations()const{
    size_t n=0;
    if(state->leadEvaporating && !state->leadEvaporated)++n;
    if(state->partnerEvaporating && !state->partnerEvaporated)++n;
    for(const auto& e:state->extraEnemies)if(e.evaporating && !e.evaporated)++n;
    return n;
}
size_t ControlsScene::visibleCorpseCount()const{
    size_t n=0;
    if(state->dungeon && state->dungeon->inhabited && state->target &&
       state->target->health()<=0 && !state->leadEvaporated)++n;
    if(state->dungeon && state->dungeon->partner && state->partnerTarget &&
       state->partnerTarget->health()<=0 && !state->partnerEvaporated)++n;
    if(state->dungeon){
        const int curRoom=state->dungeon->layout.index();
        for(const auto& e:state->extraEnemies)
            if(e.roomIndex==curRoom && e.foe && e.foe->health()<=0 && !e.evaporated)++n;
    }
    return n;
}
float ControlsScene::enemyPsxFrame(int slot)const{
    if(!state->dungeon || !state->psxAssetsEnabled())return -1.f;
    if(slot==0){
        if(!state->dungeon->inhabited || !state->target)return -1.f;
        const auto* model=state->psxEnemy(state->dungeon->residentKey());
        if(!model)return -1.f;
        const int stage=state->residentStage();
        const bool dead=(stage>=4 || state->target->health()<=0);
        if(dead && state->leadEvaporated)return -1.f;
        const auto* surg=state->surgicalEnabled?state->surgicalEncounter.slotState(0):nullptr;
        const bool injured=!dead && ((state->target->health()*2<=state->target->maximumHealth()) || (surg && surg->isInjuredVisual()));
        return state->psxFrame(*model,stage,dead?-1.:state->dungeon->attack.seconds,
            dead?-1.:state->effectiveStaggerSeconds(0,state->target->staggerSeconds()),true,dead?0.f:state->dungeon->gait,
            injured,dead?state->leadDeathTime:-1.f);
    }
    if(slot==1 && state->dungeon->partner && state->partnerTarget){
        const auto* model=state->psxEnemy(state->dungeon->residentKey(true));
        if(!model)return -1.f;
        const int stage=injuryStage(state->partnerTarget->health(),state->partnerTarget->maximumHealth());
        const bool dead=(stage>=4 || state->partnerTarget->health()<=0);
        if(dead && state->partnerEvaporated)return -1.f;
        const bool injured=!dead && state->partnerTarget->health()*2<=state->partnerTarget->maximumHealth();
        return state->psxFrame(*model,stage,-1.,dead?-1.:state->effectiveStaggerSeconds(1,state->partnerTarget->staggerSeconds()),
            false,0.f,injured,dead?state->partnerDeathTime:-1.f);
    }
    return -1.f;
}
float ControlsScene::enemyTrueRadius(int slot)const{
    if(!state->dungeon)return .42f;
    if(slot==0){
        const float h=state->enemyHeightFor(state->dungeon->residentKey(),0,state->dungeon->enemyHeight);
        return state->enemyHorizontalRadius(state->psxEnemy(state->dungeon->residentKey()),h);
    }
    if(slot==1 && state->partnerTarget){
        const float h=state->enemyHeightFor(state->dungeon->residentKey(true),0,1.80f);
        return state->enemyHorizontalRadius(state->psxEnemy(state->dungeon->residentKey(true)),h);
    }
    if(slot>=2 && size_t(slot-2)<state->extraEnemies.size())
        return state->extraEnemies[size_t(slot-2)].radius;
    return .42f;
}
int ControlsScene::aggroedVistaEnemyCount()const{
    int count=0;
    for(const auto& ve:state->vistaEnemies)
        if(!ve.dead && ve.foe && ve.foe->health()>0 && (ve.aggroed || ve.pursuingToGate))++count;
    return count;
}
std::optional<int> ControlsScene::vistaEnemyHealth(size_t index)const{
    size_t seen=0;
    for(const auto& ve:state->vistaEnemies){
        if(!ve.dead && ve.hasVirtualLos && ve.foe && ve.foe->health()>0){
            if(seen==index)return ve.foe->health();
            ++seen;
        }
    }
    return std::nullopt;
}
int ControlsScene::rangedShotsFiredCount()const{
    return state->totalRangedShotsFired;
}
int ControlsScene::activeRangedWindupCount()const{
    int count=0;
    if(state->activeRangedShooterSlot>=0)++count;
    return count;
}
uint32_t ControlsScene::dungeonSeed()const{
    return state->dungeon?state->dungeon->seed:0u;
}
uint32_t ControlsScene::generateRandomSeed(uint32_t avoid){
    return dungeon::generateRunSeed(avoid);
}
float ControlsScene::roomLightScaleFor(uint32_t seed,int roomIndex,bool outdoors){
    if(outdoors)return 1.08f;
    if(roomIndex<=0)return 1.06f; // Entry hall stays normally lit.
    if(dungeon::DungeonLayout::isBossArena(roomIndex))return 1.06f; // Vaulted Boss Arenas keep dedicated brazier/chandelier stage lighting.
    // Alternate clearly between normal lit zones (1.00-1.12) and highly dark
    // minimal-illumination zones (0.05-0.08) where the Pilgrim Lantern is essential.
    const uint32_t h=chamberNoise(seed^0x4c494748u,roomIndex);
    const bool darkBand=((roomIndex+int(h&1u))%2)==1;
    if(darkBand)return .05f+.01f*float(h%4u); // Highly dark minimal-illumination area (0.05-0.08).
    return 1.00f+.03f*float(h%5u);            // Normal lit hall (1.00-1.12).
}
float ControlsScene::roomMistDensityFor(uint32_t seed,int roomIndex,bool outdoors){
    if(outdoors)return 0.f;     // Crisp open-air rooftop vistas (zero blinding fog).
    if(roomIndex<=0)return 0.f; // Entry hall is dry (zero mist).
    const unsigned roll=chamberNoise(seed^0x4d495354u,roomIndex)%5u;
    if(roll!=1u)return 0.f;     // ~80% of dungeon rooms are dry with strictly zero mist.
    const unsigned depthRoll=chamberNoise(seed^0x464f4753u,roomIndex)%3u;
    return .18f+.05f*float(depthRoll); // Subtle localized damp/flooded pocket (.18-.28).
}
float ControlsScene::roomLightScale()const{
    if(!state->dungeon)return 1.f;
    const auto& r=state->dungeon->layout.room();
    if(r.bossArena)return 1.00f+.06f*float(std::clamp(r.bossArenaStage,0,2));
    return roomLightScaleFor(state->dungeon->seed,r.index,r.outdoors);
}
float ControlsScene::roomMistDensity()const{
    if(!state->dungeon)return 0.f;
    const auto& r=state->dungeon->layout.room();
    return roomMistDensityFor(state->dungeon->seed,r.index,r.outdoors);
}
size_t ControlsScene::vistaPsxChestCount()const{
    return (state->dungeon && state->psxAssetsEnabled())?state->dungeon->vistaChests.size():0;
}
bool ControlsScene::classicChestsSkipped()const{
    return state->dungeon && state->dungeon->usePsxChests;
}
int ControlsScene::ammoStock(Ammo type)const{
    return state->inv.stock(type);
}
AudioTrackState ControlsScene::rhythmPlayback()const{
    return {};
}
bool ControlsScene::backpackOpen()const{return state->open;}
Vec3 ControlsScene::slotPosition(int i)const{return state->cell(i);}
Vec3 ControlsScene::dollPosition(BodyPart part)const{return state->armourSpot(static_cast<int>(part));}
Vec3 ControlsScene::dollHolsterPosition(int h)const{return state->rack(h);}
Vec3 ControlsScene::hipPosition(int h)const{return state->hip(h);}
Vec3 ControlsScene::ammoPocketPosition(Ammo type)const{return hands::apply(state->beltPocket(type),{0,.030f,0});}
Vec3 ControlsScene::grimoirePosition()const{return state->bookPose().p;}
bool ControlsScene::grimoireOpen()const{return state->grimoireState.opened;}
float ControlsScene::grimoireOpenProgress()const{return state->grimoireState.openAnim;}
bool ControlsScene::usesPsxGrimoire()const{return state->psx && state->psx->hasGrimoire();}
float ControlsScene::parchmentUnfoldProgress()const{return state->psxPackUnfold;}
bool ControlsScene::usesPsxParchmentMap()const{return state->psx && state->psx->hasParchmentMap();}
float ControlsScene::parchmentNextFloorDistanceM()const{return state->computeNextFloorDistanceM();}
size_t ControlsScene::parchmentMarginScribbleVerts()const{return state->lastMarginScribbleVerts;}
bool ControlsScene::parchmentMarginScribblesWithinBounds()const{return state->lastMarginScribblesInBounds;}
std::array<ControlsScene::ParchmentDisciplineSummary,4> ControlsScene::parchmentDisciplineProgressSummary()const{
    std::array<ParchmentDisciplineSummary,4> out{};
    for(size_t i=0;i<4;++i){
        State::disciplineStats(state->player.champion,static_cast<Discipline>(i),
                               out[i].rank,out[i].experience,out[i].progress);
        out[i].scribbleVerts=state->lastDisciplineScribbleVerts[i];
    }
    return out;
}
Vec3 ControlsScene::lanternHookPosition()const{return state->lanternHook().p;}
std::optional<Vec3> ControlsScene::lanternCupPosition()const{
    for(int h=0;h<2;++h){
        const auto id=state->inv.at(Place::Hand,h);
        if(id && state->hands[h] && state->inv.items().at(id).key=="pilgrim_lantern")
            return state->lanternCup(state->heldProp(h,"pilgrim_lantern"),state->hands[h]->p);
    }
    const auto hook=state->inv.at(Place::LanternHook,0);
    if(hook && state->inv.items().at(hook).key=="pilgrim_lantern")
        return state->lanternCup(state->mountedLamp(),state->lanternHook().p);
    return {};
}
Vec3 ControlsScene::shoulderPosition(int h)const{return state->shoulder(h);}
int ControlsScene::targetGuard()const{return state->target->guard();}
std::optional<Vec3> ControlsScene::chestLatch()const{
    if(inDungeon() && state->dungeon->art.chest)return state->chestGrabPoint(*state->dungeon->art.chest);
    return {};
}
std::optional<Vec3> ControlsScene::renderedPsxChestLid()const{
    if(inDungeon() && state->dungeon->art.chest){
        if(const auto placed=state->psxChestPlacement(*state->dungeon->art.chest))return placed->lidWorld;
    }
    return {};
}
std::string ControlsScene::serviceKindName()const{
    if(!inDungeon() || !state->dungeon->art.service)return {};
    switch(state->dungeon->art.service->kind){
        case dungeon::Service::Smithy:return "smithy";
        case dungeon::Service::Sewing:return "sewing";
        case dungeon::Service::Dining:return "dining";
        default:return {};
    }
}
std::optional<Vec3> ControlsScene::serviceWorkPoint()const{
    if(inDungeon() && state->dungeon->art.service)return state->dungeon->art.service->work();
    return {};
}
std::optional<Vec3> ControlsScene::serviceToolPoint()const{
    if(inDungeon() && state->dungeon->art.service)return state->dungeon->art.service->tool();
    return {};
}
int ControlsScene::workroomCraftCount()const{return state->workroomCrafts;}
bool ControlsScene::itemReinforced(uint64_t id)const{return state->reinforcedItems.contains(id);}
std::vector<HostileProjectile> ControlsScene::hostileProjectiles()const{
    std::vector<HostileProjectile> out;
    if(state->dungeon)for(const auto& bolt:state->dungeon->attack.bolts)
        if(bolt.age>=bolt.delay)out.push_back({bolt.position,bolt.marked,state->leadProjectileStyle(bolt.element)});
    for(const auto& p:state->extraProjectiles)
        out.push_back({p.position,p.catchable,p.style});
    for(const auto& b:state->floorBoss.bolts)
        out.push_back({b.pos,b.catchable,b.style});
    return out;
}
bool ControlsScene::residentPresent()const{return state->hasTarget();}
int ControlsScene::residentInjury()const{return state->residentStage();}
Vec3 ControlsScene::residentCenter()const{return state->targetCenter();}
iron::Vec3 ControlsScene::skinCondition()const{return state->effectiveSkinCondition();}
int ControlsScene::targetHealth()const{return state->target->health();}
int ControlsScene::playerHealth()const{return state->player.champion.health.current;}
int ControlsScene::playerMaxHealth()const{return state->player.champion.health.maximum;}
bool ControlsScene::swarmBannerActive()const{
    return state->messageTime>0.f && state->useMessage=="SWARM REINFORCEMENTS";
}
std::string ControlsScene::activeHintText()const{
    return state->messageTime>0.f?state->useMessage:std::string{};
}
size_t ControlsScene::activeFlashCount()const{return state->flashes.size();}
bool ControlsScene::doppelgangerActive()const{
    return state->dungeon && state->dungeon->isDouble() && state->dungeon->enemyPresent() &&
           state->target && state->target->health()>0;
}
bool ControlsScene::bossArenaActive()const{
    return state->dungeon && state->dungeon->layout.room().bossArena && state->floorBoss.active;
}
bool ControlsScene::bossAlive()const{
    if(!bossArenaActive() || state->floorBoss.defeated)return false;
    const auto* st=state->surgicalEncounter.slotState(0);
    return st && st->is_boss && st->alive();
}
int ControlsScene::bossFloor()const{
    return state->floorBoss.active?state->floorBoss.floor:-1;
}
std::string ControlsScene::bossId()const{
    return state->floorBoss.active?state->floorBoss.bossId:std::string{};
}
int ControlsScene::bossStage()const{
    if(!state->floorBoss.active || state->floorBoss.defeated)return 0;
    const auto* st=state->surgicalEncounter.slotState(0);
    return (st && st->is_boss)?int(st->boss_stage):0;
}
float ControlsScene::bossHealth()const{
    if(!state->floorBoss.active || state->floorBoss.defeated)return 0.f;
    const auto* st=state->surgicalEncounter.slotState(0);
    return (st && st->is_boss)?st->hp:0.f;
}
float ControlsScene::bossMaxHealth()const{
    if(!state->floorBoss.active)return 0.f;
    const auto* st=state->surgicalEncounter.slotState(0);
    return (st && st->is_boss)?st->max_hp:surgical::AnatomyState::bossMaxHpForFloor(state->floorBoss.floor);
}
bool ControlsScene::bossCoreSealExposed()const{
    if(!bossAlive())return false;
    const auto* st=state->surgicalEncounter.slotState(0);
    return st && st->is_boss && st->coreSealExposed();
}
uint32_t ControlsScene::bossSurfaceVisibilityMask()const{
    if(!state->floorBoss.active)return 0u;
    if(!state->floorBoss.defeated){
        if(const auto* st=state->surgicalEncounter.slotState(0); st && st->is_boss)
            return st->bossSurfaceMask();
    }
    return state->floorBoss.lastSurfaceMask;
}
size_t ControlsScene::bossLastRenderedTriangles()const{
    return state->floorBoss.active?state->floorBoss.lastRenderedTriangles:0u;
}
std::string ControlsScene::bossCurrentMoveName()const{
    return state->floorBoss.active?std::string(surgical::bossMoveName(state->floorBoss.currentMove)):std::string{};
}
bool ControlsScene::bossGateSealed(int floor)const{
    if(!state->dungeon)return false;
    if(floor<0)return state->dungeon->bossGateSealed();
    return state->dungeon->bossGateSealed(floor);
}
float ControlsScene::bossPostureDropM()const{
    if(!bossAlive())return 0.f;
    const auto* st=state->surgicalEncounter.slotState(0);
    return (st && st->is_boss)?st->bossPostureDropM():0.f;
}
std::optional<iron::Vec3> ControlsScene::bossWorldFoot()const{
    if(!state->floorBoss.active)return std::nullopt;
    return state->floorBoss.foot;
}
std::optional<iron::Vec3> ControlsScene::bossTagWorldPos(std::string_view tagName)const{
    return state->bossTagWorld(tagName);
}
bool ControlsScene::bossCoreInDirectFov()const{
    return bossAlive() && state->floorBoss.lastCoreInDirectFov;
}
std::optional<hands::Pose> ControlsScene::bossCinematicCameraPose()const{
    if(!state->bossCinematicActive())return std::nullopt;
    return state->computeBossCinematicCamera();
}
bool ControlsScene::bossCinematicCameraActive()const{
    return state->bossCinematicActive();
}
bool ControlsScene::bossIntroActive()const{
    return bossAlive() && state->floorBoss.introActive;
}
float ControlsScene::bossIntroProgress()const{
    if(!state->floorBoss.active)return 0.f;
    if(state->floorBoss.introCompleted && !state->floorBoss.introActive)return 1.f;
    if(!state->floorBoss.introActive)return 0.f;
    return std::clamp(state->floorBoss.introTimer/std::max(.1f,state->floorBoss.introDuration),0.f,1.f);
}
std::string ControlsScene::bossIntroName()const{
    if(!state->floorBoss.active)return {};
    return std::string(surgical::bossIntroProfileForFloor(state->floorBoss.floor).intro_name);
}
bool ControlsScene::bossStageTransitionActive()const{
    return bossAlive() && state->floorBoss.stageTransitionActive;
}
float ControlsScene::bossStageTransitionProgress()const{
    if(!state->floorBoss.active || !state->floorBoss.stageTransitionActive)return 1.f;
    return std::clamp(state->floorBoss.stageTransitionTimer/std::max(.1f,state->floorBoss.stageTransitionDuration),0.f,1.f);
}
int ControlsScene::bossArenaStage()const{
    if(!state->dungeon || !state->dungeon->layout.room().bossArena)return 0;
    return state->dungeon->bossArenaStage();
}
bool ControlsScene::bossWeakpointExposed()const{
    if(!bossAlive())return false;
    const auto* st=state->surgicalEncounter.slotState(0);
    return st && st->is_boss && st->isBossWeakpointExposed();
}
float ControlsScene::bossWeakpointExposureRemaining()const{
    if(!bossAlive())return 0.f;
    const auto* st=state->surgicalEncounter.slotState(0);
    return (st && st->is_boss)?st->weakpoint_exposure_timer_s:0.f;
}
uint8_t ControlsScene::bossActiveStageWeakpoints()const{
    if(!bossAlive())return 0u;
    const auto* st=state->surgicalEncounter.slotState(0);
    return (st && st->is_boss)?st->activeBossWeakpointMask():0u;
}
bool ControlsScene::bossLastHitWasChip()const{
    if(!state->floorBoss.active)return false;
    if(const auto* st=state->surgicalEncounter.slotState(0); st && st->is_boss){
        return st->last_hit_was_chip || state->floorBoss.lastHitWasChip;
    }
    return state->floorBoss.lastHitWasChip;
}
std::string ControlsScene::bossCurrentPatternName()const{
    if(!state->floorBoss.active)return {};
    return std::string(state->floorBoss.currentPattern.name);
}
std::string ControlsScene::bossCurrentCounterResponse()const{
    if(!state->floorBoss.active)return {};
    return std::string(surgical::bossCounterResponseName(state->floorBoss.currentPattern.response));
}
std::string ControlsScene::bossCurrentTelegraphKind()const{
    if(!state->floorBoss.active)return {};
    return std::string(surgical::bossTelegraphKindName(state->floorBoss.currentPattern.telegraph));
}
void ControlsScene::triggerBossIntroPreview(int floor,float normalizedTime){
    const int f=std::clamp(floor,0,7);
    const float u=std::clamp(normalizedTime,0.f,1.f);
    if(!surgicalCombatEnabled())setSurgicalEnabled(true);
    const int arenaRoom=dungeon::DungeonLayout::bossArenaRoom(f);
    state->defeatedBossFloors.erase(f);
    state->savedAnatomy.erase(arenaRoom);
    startDungeon(uint32_t(42+f*17),2.8f,2.6f,arenaRoom,LampKind::WatchBeam);
    if(!state->dungeon)return;
    const auto route=physicalRoute();
    hands::Pose head{route.empty()?Vec3{0.f,1.66f,0.f}:Vec3{route.front().x,1.66f,route.front().z},{}};
    std::array<hands::Input,2> inputs{};
    // Run one bootstrap frame so room-entry initialization completes BEFORE pinning preview state.
    frame(0.f,head,inputs,false);
    if(state->dungeon->setBossArenaStage(f,0,1.f))++state->meshSerial;
    state->rebuildArenaCover(true);
    state->floorBoss.stageTransitionActive=false;
    state->floorBoss.stageTransitionPreviewPinned=false;
    const auto& introProf=surgical::bossIntroProfileForFloor(f);
    state->floorBoss.introActive=true;
    state->floorBoss.introCompleted=false;
    state->floorBoss.introPreviewPinned=true;
    state->floorBoss.introDuration=introProf.duration_s;
    state->floorBoss.introTimer=u*introProf.duration_s;
    state->floorBoss.introBurstFired=(u>=.42f);
    state->worldAnimTime=double(state->floorBoss.introTimer)+.5;
    frame(0.f,head,inputs,false);
}
void ControlsScene::triggerBossStageTransitionPreview(int floor,int toStage,float normalizedTime){
    const int f=std::clamp(floor,0,7);
    const int stageIdx=std::clamp(toStage,0,2);
    const float u=std::clamp(normalizedTime,0.f,1.f);
    if(!surgicalCombatEnabled())setSurgicalEnabled(true);
    const int arenaRoom=dungeon::DungeonLayout::bossArenaRoom(f);
    state->defeatedBossFloors.erase(f);
    state->savedAnatomy.erase(arenaRoom);
    const bool needEnter=(!state->dungeon || state->dungeon->layout.index()!=arenaRoom);
    if(needEnter){
        startDungeon(uint32_t(42+f*17),2.8f,2.6f,arenaRoom,LampKind::WatchBeam);
    }
    if(!state->dungeon)return;
    const auto route=physicalRoute();
    hands::Pose head{route.empty()?Vec3{0.f,1.66f,0.f}:Vec3{route.front().x,1.66f,route.front().z},{}};
    std::array<hands::Input,2> inputs{};
    if(needEnter){
        frame(0.f,head,inputs,false);
    }
    if(auto* st=state->surgicalEncounter.slotStateMut(0); st && st->is_boss){
        st->boss_intro_played=true;
        st->boss_stage=(stageIdx==2)?surgical::BossStage::Stage3
                      :((stageIdx==1)?surgical::BossStage::Stage2:surgical::BossStage::Stage1);
        st->hp=(stageIdx==2)?(st->max_hp*.28f):((stageIdx==1)?(st->max_hp*.58f):st->max_hp);
        if(stageIdx>=2){
            st->zone(surgical::HitZone::CoreSeal).seam_revealed=true;
            st->zone(surgical::HitZone::CoreSeal).armor_plating=.12f;
        }
        st->phase_enrage_timer_s=(u<1.f)?(2.4f*(1.f-u)):0.f;
        st->closeBossWeakpointWindow();
        state->floorBoss.currentPattern=st->chooseBossPatternMove(0u,3.f);
        state->floorBoss.currentMove=state->floorBoss.currentPattern.base_move;
    }
    state->floorBoss.introActive=false;
    state->floorBoss.introCompleted=true;
    state->floorBoss.introPreviewPinned=false;
    const bool transitioning=(u<0.999f);
    if(state->dungeon->setBossArenaStage(f,stageIdx,u))++state->meshSerial;
    if(state->dungeon->setBossArenaTransition(f,u))++state->meshSerial;
    state->rebuildArenaCover(true);
    state->floorBoss.foot=state->dungeon->safeArenaSpotNear(
        state->dungeon->layout.room().bossSpawnPoint,std::max(.65f,state->floorBoss.radius*.72f));
    state->floorBoss.foot.y=state->dungeon->layout.room().height(state->floorBoss.foot.x,state->floorBoss.foot.z);
    state->floorBoss.stageTransitionActive=transitioning;
    state->floorBoss.stageTransitionPreviewPinned=transitioning;
    state->floorBoss.stageTransitionTarget=stageIdx;
    state->floorBoss.stageTransitionDuration=2.40f;
    state->floorBoss.stageTransitionTimer=u*2.40f;
    state->floorBoss.stageTransitionBurstFired=(u>=.30f);
    state->worldAnimTime=double(u)*2.4+1.2;
    frame(0.f,head,inputs,false);
}
void ControlsScene::triggerBossCounterLoopPreview(int floor,int mode,int bossStageIndex){
    const int f=std::clamp(floor,0,7);
    const int stageIdx=std::clamp(bossStageIndex,0,2);
    if(!surgicalCombatEnabled())setSurgicalEnabled(true);
    const int arenaRoom=dungeon::DungeonLayout::bossArenaRoom(f);
    state->defeatedBossFloors.erase(f);
    state->savedAnatomy.erase(arenaRoom);
    startDungeon(uint32_t(42+f*17),2.8f,2.6f,arenaRoom,LampKind::WatchBeam);
    if(!state->dungeon)return;
    {
        const auto route=physicalRoute();
        hands::Pose initHead{route.empty()?Vec3{0.f,1.66f,0.f}:Vec3{route.front().x,1.66f,route.front().z},{}};
        std::array<hands::Input,2> initInputs{};
        frame(0.f,initHead,initInputs,false);
    }
    if(state->dungeon->setBossArenaStage(f,stageIdx,1.f))++state->meshSerial;
    state->rebuildArenaCover(true);
    state->floorBoss.introActive=false;
    state->floorBoss.introCompleted=true;
    state->floorBoss.introPreviewPinned=false;
    state->floorBoss.stageTransitionActive=false;
    state->floorBoss.stageTransitionPreviewPinned=false;
    state->floorBoss.chipSparkTimer=0.f;
    state->floorBoss.lastHitWasChip=false;
    state->floorBoss.attackTimer=-1.f;
    state->floorBoss.attackImpactDone=false;

    auto* st=state->surgicalEncounter.slotStateMut(0);
    if(st && st->is_boss){
        st->boss_intro_played=true;
        st->boss_stage=(stageIdx==2)?surgical::BossStage::Stage3
                      :((stageIdx==1)?surgical::BossStage::Stage2:surgical::BossStage::Stage1);
        st->hp=(stageIdx==2)?(st->max_hp*.26f):((stageIdx==1)?(st->max_hp*.56f):st->max_hp);
        st->closeBossWeakpointWindow();
        if(stageIdx>=1 && mode>=3){
            st->zone(surgical::HitZone::WeaponArm).severed=true;
            st->zone(surgical::HitZone::WeaponArm).integrity=0.f;
            st->primary_tell_disarmed=true;
            st->detached_parts=std::max(st->detached_parts,1);
        }
        if(stageIdx>=2 && mode>=3){
            st->zone(surgical::HitZone::OffhandArm).severed=true;
            st->zone(surgical::HitZone::OffhandArm).integrity=0.f;
            st->offhand_disarmed=true;
            st->detached_parts=std::max(st->detached_parts,2);
            st->zone(surgical::HitZone::CoreSeal).seam_revealed=true;
            st->zone(surgical::HitZone::CoreSeal).armor_plating=.12f;
        }
        state->floorBoss.currentPattern=st->chooseBossPatternMove(0u,2.5f);
        state->floorBoss.currentMove=state->floorBoss.currentPattern.base_move;
    }

    // Place player at clean unobstructed 2.85 m combat sightline facing boss dead-center (inside 27 deg FOV!)
    const Vec3 bossFoot=state->floorBoss.foot;
    const Vec3 toEntry=iron::unit(
        Vec3{state->dungeon->layout.room().entry.center.x-bossFoot.x,0.f,
             state->dungeon->layout.room().entry.center.z-bossFoot.z},{0.f,0.f,1.f});
    Vec3 standW=state->dungeon->safeArenaSpotNear(bossFoot+toEntry*2.85f,.42f);
    standW.y=state->dungeon->layout.room().height(standW.x,standW.z)+1.66f;
    const auto origin=state->trackedWorld(hands::Pose{});
    const auto wToS=hands::inverse(origin.q);
    const Vec3 bossMid=bossFoot+Vec3{0.f,state->floorBoss.height*.52f,0.f};
    const auto lookWorld=surgical::levelHorizonLookPose(standW,bossMid);
    const Vec3 stagePos=state->dungeon->layout.galleryStageDelta(standW-origin.p);
    hands::Pose head{Vec3{stagePos.x,standW.y-origin.p.y,stagePos.z},iron::compose(wToS,lookWorld.q)};
    std::array<hands::Input,2> inputs{};
    const Vec3 lampW=standW+iron::rotate(lookWorld.q,Vec3{-.26f,-.18f,-.28f});
    const Vec3 lampStage=state->dungeon->layout.galleryStageDelta(lampW-origin.p);
    inputs[0].grip=hands::Pose{Vec3{lampStage.x,lampW.y-origin.p.y,lampStage.z},head.q};
    frame(1.f/60.f,head,inputs,false);

    if(st && st->is_boss){
        if(mode==0){
            // Armored chip hit: closed window -> dull deflection sparks + lastHitWasChip == true
            const Vec3 zp=st->zoneWorldPos(surgical::HitZone::WeaponArm);
            state->floorBoss.lastHitWasChip=true;
            st->last_hit_was_chip=true;
            state->floorBoss.chipSparkTimer=.36f;
            state->floorBoss.chipSparkPos=zp;
            state->floorBoss.chipSparkNormal=iron::unit(standW-zp,{0.f,0.f,1.f});
            state->flash(false,"intercept_spark",zp,state->floorBoss.chipSparkNormal);
        }else if(mode==1){
            // Telegraphed boss signature attack mid-windup
            state->floorBoss.attackWindup=state->floorBoss.currentPattern.windup_s;
            state->floorBoss.attackDuration=state->floorBoss.attackWindup+.54f;
            state->floorBoss.attackTimer=state->floorBoss.attackWindup*.72f;
            state->floorBoss.attackImpactDone=false;
        }else if(mode==2){
            // Direct Timed Parry Counter -> 0.32x bullet-time + steel parry sparks + opened weakpoint window
            const Vec3 parryDir=iron::unit(bossMid-standW,{0.f,0.f,-1.f});
            const Vec3 parryPt=standW+parryDir*1.32f-Vec3{0.f,.10f,0.f};
            state->flash(true,"player_parry",parryPt,parryDir);
            state->flash(false,"intercept_spark",parryPt,parryDir*(-1.f));
            state->floorBoss.chipSparkTimer=.30f;
            state->floorBoss.chipSparkPos=parryPt;
            state->floorBoss.chipSparkNormal=parryDir*(-1.f);
            state->surgicalBulletTime.triggerBurst(1.45f,.32f,.42f);
            state->surgicalBulletTime.step(.05f,true,true,false,false,false,0);
            st->tryApplyStagger(2.0f,true,1.6f);
            st->openBossWeakpointWindow(3.20f);
        }else{
            // Exposed Weakpoint Window -> vivid golden weakpoint glints (+ sever burst on Stage 2/3)
            st->tryApplyStagger(1.8f,true,1.6f);
            st->openBossWeakpointWindow(3.20f);
            if(stageIdx>=1){
                const Vec3 severPos=st->zoneWorldPos(stageIdx>=2?surgical::HitZone::CoreSeal:surgical::HitZone::WeaponArm);
                state->flash(false,"weakpoint_hit",severPos,iron::unit(standW-severPos,{0.f,0.f,1.f}));
            }
        }
    }
    // Pin animation phase so golden weakpoint flares render warm gold (pulse ~ 0.42) rather than white strobe peak.
    state->worldAnimTime=0.47;
    frame(0.f,head,inputs,false);
}
size_t ControlsScene::arenaCoverCount()const{
    return state->arenaCovers.size();
}
ControlsScene::CoverState ControlsScene::arenaCoverState(size_t index)const{
    if(index>=state->arenaCovers.size())return CoverState::Shattered;
    return state->arenaCovers[index].state;
}
float ControlsScene::arenaCoverHealth(size_t index)const{
    if(index>=state->arenaCovers.size())return 0.f;
    return state->arenaCovers[index].hp;
}
std::optional<iron::Vec3> ControlsScene::arenaCoverPosition(size_t index)const{
    if(index>=state->arenaCovers.size())return std::nullopt;
    return state->arenaCovers[index].position;
}
int ControlsScene::arenaCoverBlockedProjectiles()const{
    return state->totalCoverBlockedProjectiles;
}
int ControlsScene::arenaCoverShatteredCount()const{
    return state->totalCoverShattered;
}
size_t ControlsScene::arenaCoverDebrisCount()const{
    return state->coverDebris.size();
}

// ============================================================================
// Unified City Hub <-> Dungeon Delve Gameplay Loop Public API
// ============================================================================
void ControlsScene::startCityHub(float width,float depth,std::optional<uint32_t> explicitCitySeed,
                                 std::optional<LampKind> startingLamp,bool expanded,int district){
    state->hubLoop.playspace={width,depth};
    state->hubLoop.expanded=expanded;
    state->starterLamp=startingLamp;
    if(explicitCitySeed && *explicitCitySeed!=0u){
        state->hubLoop.citySeed=*explicitCitySeed;
    }else if(state->hubLoop.citySeed==0u){
        state->hubLoop.citySeed=dungeon::generateRunSeed();
    }
    state->ensureHubSeeds();
    state->ensureStarterLantern(startingLamp);
    state->enterCityHubInternal(district,true);
}
bool ControlsScene::inCity()const{return bool(state->city) && !state->dungeon;}
bool ControlsScene::hubLoopEnabled()const{return state->hubLoop.enabled;}
uint32_t ControlsScene::citySeed()const{return state->hubLoop.citySeed;}
OutdoorWeather ControlsScene::cityWeather()const{
    return state->city?state->city->weather():OutdoorWeather::MoonlitNight;
}
void ControlsScene::setCityWeather(OutdoorWeather weather){
    if(!state->city)return;
    state->city->setWeather(weather);
    state->syncCityLightingAndArt();
}
OutdoorWeather ControlsScene::rollCityWeather(){
    const OutdoorWeather chosen=State::rollRandomCityWeather();
    if(state->city){
        state->city->setWeather(chosen);
        state->syncCityLightingAndArt();
    }
    return chosen;
}
int ControlsScene::cityDistrict()const{
    return state->city?state->city->layout().currentIndex():-1;
}
void ControlsScene::enterCityDistrict(int district){
    if(!state->city)return;
    const int d=std::clamp(district,0,city::cityDistrictCount-1);
    state->city->enterDistrict(d);
    state->syncCityLightingAndArt();
}
size_t ControlsScene::cityPropCount()const{
    return state->city?state->city->catalog().size():0u;
}
uint8_t ControlsScene::unlockedFloorMask()const{
    return state->hubLoop.unlockedFloorMask;
}
bool ControlsScene::isFloorUnlocked(int floor)const{
    return floor>=0 && floor<8 && (state->hubLoop.unlockedFloorMask & (1u<<floor))!=0u;
}
int ControlsScene::selectedGateFloor()const{
    return state->hubLoop.selectedGateFloor;
}
bool ControlsScene::selectGateFloor(int floor){
    if(!isFloorUnlocked(floor))return false;
    state->hubLoop.selectedGateFloor=floor;
    if(state->city)state->city->setSelectedFloor(floor);
    return true;
}
bool ControlsScene::enterFloorFromCity(int floor){
    return state->enterFloorFromCity(floor);
}
uint32_t ControlsScene::floorSeed(int floor)const{
    if(floor<0 || floor>=8)return 0u;
    return state->hubLoop.floorSeeds[size_t(floor)];
}
int ControlsScene::currentDelveFloor()const{
    if(state->dungeon)return state->dungeon->currentFloor();
    return state->hubLoop.activeFloor;
}
std::optional<iron::Vec3> ControlsScene::cityFloorGatePosition(int floor)const{
    if(!state->city || floor<0 || floor>=8)return std::nullopt;
    return state->city->floorGates()[size_t(floor)].glyphCenter;
}
std::optional<iron::Vec3> ControlsScene::cityDungeonEntryPortalPosition()const{
    if(!state->city)return std::nullopt;
    return state->city->dungeonEntryPortalPos();
}
bool ControlsScene::bossReturnPortalActive()const{
    return state->dungeon && state->dungeon->bossReturnPortalActive();
}
std::optional<iron::Vec3> ControlsScene::bossReturnPortalPosition()const{
    if(!bossReturnPortalActive())return std::nullopt;
    return state->dungeon->bossReturnPortalCenter();
}
void ControlsScene::returnToCity(bool fromDeath){
    if(fromDeath && state->dungeon)state->handleDungeonDeathToCity();
    else state->returnToCityFromDungeon(fromDeath);
}
bool ControlsScene::ghostTombstoneActive()const{
    return state->hubLoop.tombstone.active;
}
int ControlsScene::ghostTombstoneFloor()const{
    return state->hubLoop.tombstone.active?state->hubLoop.tombstone.floor:-1;
}
uint32_t ControlsScene::ghostTombstoneSeed()const{
    return state->hubLoop.tombstone.active?state->hubLoop.tombstone.floorSeed:0u;
}
int ControlsScene::ghostTombstoneRoom()const{
    return state->hubLoop.tombstone.active?state->hubLoop.tombstone.roomIndex:-1;
}
std::optional<iron::Vec3> ControlsScene::ghostTombstonePosition()const{
    if(!state->hubLoop.tombstone.active)return std::nullopt;
    return state->hubLoop.tombstone.position;
}
size_t ControlsScene::ghostTombstoneItemCount()const{
    return state->hubLoop.tombstone.active?state->hubLoop.tombstone.items.size():0u;
}
std::vector<std::string> ControlsScene::ghostTombstoneItemKeys()const{
    std::vector<std::string> out;
    if(!state->hubLoop.tombstone.active)return out;
    out.reserve(state->hubLoop.tombstone.items.size());
    for(const auto& s:state->hubLoop.tombstone.items)out.push_back(s.key);
    return out;
}
bool ControlsScene::ghostTombstoneVisibleInCurrentRoom()const{
    return state->ghostTombstoneVisibleInCurrentRoom();
}
bool ControlsScene::recoverGhostTombstone(){
    return state->recoverGhostTombstone();
}
size_t ControlsScene::cityStorageSlotCount()const{
    return kCityStorageSlots;
}
size_t ControlsScene::cityStorageOccupiedCount()const{
    size_t count=0;
    for(const auto& s:state->hubLoop.cityStorage)if(s.occupied)++count;
    return count;
}
bool ControlsScene::cityStorageSlotOccupied(size_t slot)const{
    return slot<kCityStorageSlots && state->hubLoop.cityStorage[slot].occupied;
}
std::string ControlsScene::cityStorageSlotKey(size_t slot)const{
    return (slot<kCityStorageSlots && state->hubLoop.cityStorage[slot].occupied)
        ?state->hubLoop.cityStorage[slot].item.key:std::string{};
}
int ControlsScene::cityStorageSlotDurability(size_t slot)const{
    return (slot<kCityStorageSlots && state->hubLoop.cityStorage[slot].occupied)
        ?state->hubLoop.cityStorage[slot].item.durability:-1;
}
std::optional<iron::Vec3> ControlsScene::cityStorageChestPosition()const{
    if(!state->city || state->city->layout().currentIndex()!=city::CityRun::storageChestDistrict())
        return std::nullopt;
    return state->city->storageChestPos();
}
std::optional<iron::Vec3> ControlsScene::cityStorageSlotWorldPos(size_t slot)const{
    return state->cityStorageSlotPos(slot);
}
bool ControlsScene::cityStorageDeposit(int hand,int slot){
    return state->cityStorageDeposit(hand,slot);
}
bool ControlsScene::cityStorageWithdraw(int hand,int slot){
    return state->cityStorageWithdraw(hand,slot);
}
size_t ControlsScene::dynamicVolumetricVertexCount()const{
    return state->meshes[volumetricBatch].size();
}
size_t ControlsScene::legacyAssetDrawsLastFrame()const{
    return state->legacyAssetDraws;
}
bool ControlsScene::psxCityStorageChestLoaded()const{
    return state->psx && state->psx->hasCityStorageChest();
}
float ControlsScene::cityStorageChestOpenProgress()const{
    return state->cityChestOpen;
}
float ControlsScene::cityStorageChestFrame()const{
    if(!state->psx || !state->psx->hasCityStorageChest())return 0.f;
    return state->cityStorageChestFrameFor(state->psx->cityStorageChest());
}
bool ControlsScene::psxPlayerArmsLoaded()const{
    return state->psx && state->psx->hasPlayerArms();
}
std::optional<iron::Vec3> ControlsScene::psxPlayerArmSurfaceCentroid(int side,std::string_view surfaceName)const{
    if(side<0 || side>1 || !state->psx || !state->psx->hasPlayerArm(side))return std::nullopt;
    return state->psx->playerArm(side).surfaceCentroidPosed(
        surfaceName,state->avatar.skeleton(),state->avatar.poses()[size_t(side)]);
}
bool ControlsScene::usesPsxPaperDoll()const{
    return state->psx && state->psx->hasPaperDoll();
}
bool ControlsScene::cityGateConfirmReady()const{
    return inCity() && state->cityGateInThreshold;
}
bool ControlsScene::dungeonEntranceLeaveConfirmReady()const{
    return inDungeon() && state->dungeonEntranceConfirmReady;
}
bool ControlsScene::confirmPrematureDungeonLeave(){
    return state->abandonDungeonToCity();
}
size_t ControlsScene::exploredRoomCount()const{
    if(state->dungeon)return state->dungeon->explored.size();
    const int fl=std::clamp(state->hubLoop.activeFloor,0,7);
    return state->hubLoop.exploredRooms[size_t(fl)].size();
}
bool ControlsScene::isRoomExplored(int roomIndex)const{
    if(state->dungeon)return state->dungeon->explored.contains(roomIndex);
    const int fl=std::clamp(state->hubLoop.activeFloor,0,7);
    return state->hubLoop.exploredRooms[size_t(fl)].contains(roomIndex);
}
bool ControlsScene::deathScreenActive()const{
    return state->deathScreen.active;
}
float ControlsScene::deathScreenProgress()const{
    if(!state->deathScreen.active)return 0.f;
    return std::clamp(state->deathScreen.elapsed/std::max(0.1f,state->deathScreen.duration),0.f,1.f);
}
bool ControlsScene::deathScreenLostPreviousTombstone()const{
    return state->deathScreen.lostPreviousTombstone;
}
int ControlsScene::lastMeleeStrikeKind()const{
    return state->lastMeleeStrikeKindValue;
}
bool ControlsScene::weaponThrown(int hand)const{
    return hand>=0 && hand<2 && state->grip[hand].thrown.has_value();
}
float ControlsScene::thrownWeaponRemaining(int hand)const{
    if(hand<0 || hand>=2 || !state->grip[hand].thrown)return 0.f;
    return state->grip[hand].thrown->seconds;
}
float ControlsScene::thrownWeaponSpinAngle(int hand)const{
    if(hand<0 || hand>=2 || !state->grip[hand].thrown)return 0.f;
    return state->grip[hand].thrown->spinAngle;
}
bool ControlsScene::thrownWeaponAutoAimed(int hand)const{
    return hand>=0 && hand<2 && state->grip[hand].thrown && state->grip[hand].thrown->autoAimed;
}
float ControlsScene::floorEnemyHpScale(int floor)const{
    return surgical::floorDifficultyFor(floor).hpMult;
}
float ControlsScene::floorEnemyLimbScale(int floor)const{
    return surgical::floorDifficultyFor(floor).limbIntegrityMult;
}
float ControlsScene::floorEnemyDamageScale(int floor)const{
    return surgical::floorDifficultyFor(floor).damageMult;
}
float ControlsScene::floorEnemyAggressionScale(int floor)const{
    return surgical::floorDifficultyFor(floor).aggressionMult;
}
float ControlsScene::floorEnemyEliteChance(int floor)const{
    return surgical::floorDifficultyFor(floor).eliteChance;
}
int ControlsScene::playerStamina()const{
    return state->player.champion.stamina.current;
}
int ControlsScene::playerMaxStamina()const{
    return state->player.champion.stamina.maximum;
}
bool ControlsScene::playerWounded(BodyPart part)const{
    return state->player.champion.wounded(part);
}
int ControlsScene::disciplineExperience(int disciplineIndex)const{
    if(disciplineIndex<0 || disciplineIndex>=4)return 0;
    return state->player.champion.experience[size_t(disciplineIndex)];
}
int ControlsScene::disciplineLevel(int disciplineIndex)const{
    if(disciplineIndex<0 || disciplineIndex>=4)return 0;
    return state->player.champion.skillLevel(static_cast<Discipline>(disciplineIndex));
}
void ControlsScene::setPlayerConditionForPreview(int staminaCur,int foodVal,int waterVal){
    state->player.champion.stamina.current=std::clamp(staminaCur,0,state->player.champion.stamina.maximum);
    state->player.champion.food=std::clamp(foodVal,-1024,2048);
    state->player.champion.water=std::clamp(waterVal,-1024,2048);
}
} // namespace vesper::vr
