#include "controls_scene.hpp"
#include "controls_art.hpp"
#include "melee_cue.hpp"
#include "vr_inventory.hpp"
#include "vr_motion.hpp"
#include "dungeon_run.hpp"
#include "dungeon_traversal_art.hpp"
#include "injury_art.hpp"
#include "bitmap_label.hpp"
#include "projectile_sprite.hpp"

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
struct Grip {
    hands::Source source=hands::Source::Lost;
    bool triggerPressed=false,triggerArmed=false,pressed=false,armed=false,drag=false,climb=false,rearming=false,returning=false;
    uint64_t weapon=0,ticket=0,bracing=0;
    WeightedWeapon spring;
    Pose displayed{};
    float release=-1,cooldown=0;
};
struct Bolt {Vec3 p,velocity; float remaining,radius; uint64_t ticket; std::string weapon; bool returned; float age=0;};
struct Target { Location location; Vec3 p; float radius; uint64_t groundId=0; };
}
struct ControlsScene::State {
    Balance balance;
    Adventurer player;
    Inventory inv;
    Avatar avatar;
    ControlsArt art;
    InjuryArt injuries;
    ProjectileSprites sprites;
    struct Flash {const ProjectileSprite* sprite;size_t batch;Vec3 at,axis;float age;};
    std::vector<Flash> flashes;
    void flash(bool playerFx,const std::string& name,Vec3 at,Vec3 axis={}){
        if(flashes.size()>=32)flashes.erase(flashes.begin());
        const auto& sprite=(playerFx?sprites.player:sprites.combat).at(name);
        flashes.push_back({&sprite,playerFx?playerEffectBatch:combatEffectBatch,at,axis,0});
    }
    void weaponFlash(const Json& action,const char* event,Vec3 at,Vec3 axis={}){
        for(const auto& e:action.at("events"))if(e.at("on")==event)
            flash(true,e.at("effect").at("preset").get<std::string>(),at,axis);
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
        emit("audio/foley/"+cue+".wav",p,gain,priority);
    }
    std::string itemCue(const std::string& key,const char* event) const{
        return (inv.definition(key).kind==Kind::Item?"item_"+key:"item")+"_"+event;
    }
    void combat(const char* group,const std::string& id,const char* cue,Vec3 p,float gain=1){
        const std::string_view action=cue;
        const auto priority=action=="step"?SoundPriority::Background:
            (action=="tell" || action=="counter_tell" || action=="counter" || action=="weakpoint" || action=="alert" || action=="open" || action=="death")?
                SoundPriority::Foreground:SoundPriority::Normal;
        emit(soundIndex.at(group).at(id).at(cue).get<std::string>(),p,gain,priority);
    }
    void enemySound(const char* cue,float gain=1){
        combat("enemies",dungeon?dungeonDenizen(dungeon->layout.room().level):"warden",cue,targetCenter(),gain);
    }
    int residentStage()const{return injuryStage(target->health(),target->maximumHealth());}
    void rememberWound(){
        if(!dungeon || !dungeon->inhabited)return;
        auto& wound=dungeon->wounds[dungeon->layout.index()];
        wound.health=target->health();wound.x=dungeon->denizen.x;wound.z=dungeon->denizen.z;wound.yaw=dungeon->enemyYaw;
        if(residentStage()>=3 && !wound.severedAt)
            wound.severedAt=Pose{dungeon->denizen,iron::angles(dungeon->enemyYaw)};
    }
    melee::Plane counterPlane()const{return {motion.head.p,targetCenter()};}
    Vec3 counterCenter()const{return targetCenter()-counterPlane().forward*.20f;}
    Vec3 counterDirection()const{
        const auto& marks=profiles.at("weapons").at(counterWeapon).at("actions").at("counter").at("marks");
        const auto& key=marks.at(mark%marks.size()).get_ref<const std::string&>();
        return counterPlane().direction(vec(profiles.at("actionSets").at("melee").at("markDirections").at(key)));
    }
    void enemyAttacks(float dt){
        auto& run=*dungeon;
        auto& clock=run.attack;
        if(!run.enemyPresent() || !player.champion.alive()){clock.interrupt();return;}
        const std::string id=dungeonDenizen(run.layout.room().level);
        const auto& actor=attacks.at("actors").at(id);
        const Vec3 chest=motion.head.p-Vec3{0,.26f,0};
        const auto& room=run.layout.room();
        const bool visible=room.lineOfSight(run.denizen,chest);
        const float range=std::hypot(chest.x-run.denizen.x,chest.z-run.denizen.z);
        if(clock.seconds<0){
            clock.rest-=dt;
            const bool nextCounter=residentStage()>=2 && clock.serial%2==1;
            const auto& next=actor.at(nextCounter?"counter":"attack");
            const float reach=next.contains("pattern")?attacks.at("maxCastRangeM").get<float>():1.20f;
            if(clock.rest<=0 && !target->exposed() && visible && range<=reach &&
               (run.reaction.mode==LightBehaviour::Pursue || run.reaction.mode==LightBehaviour::Investigate)){
                clock.seconds=0;clock.counter=nextCounter;clock.aim=chest;clock.locked=false;clock.released=false;clock.meleeResolved=false;clock.blocked=false;
                run.enemyYaw=std::atan2(chest.x-run.denizen.x,chest.z-run.denizen.z);
                combat("enemies",id,clock.counter?"counter_tell":"tell",run.motion.socket(run.enemyAsset(),
                    {run.denizen,iron::angles(run.enemyYaw)},residentStage(),0,clock.counter,"weapon"));
            }
        }
        if(clock.seconds>=0){
            const auto& move=actor.at(clock.counter?"counter":"attack");
            const float previousFrame=float(clock.seconds*30);
            const float frame=static_cast<float>((clock.seconds+=dt)*30);
            for(const auto& e:move.at("events")){
                const float onset=e.at("frame");
                if(onset<=previousFrame || onset>frame)continue;
                const auto pose=Pose{run.denizen,iron::angles(run.enemyYaw)};
                auto at=run.motion.socket(run.enemyAsset(),pose,residentStage(),onset/30.,clock.counter,e.at("socket"));
                if(e.value("projectToFloor",false))at.y=room.height(at.x,at.z)+.08f;
                flash(false,e.at("fx").get<std::string>(),at,clock.aim-at);
            }
            const float release=move.at("activeFrames")[0];
            if(!clock.locked){
                clock.aim=chest;run.enemyYaw=std::atan2(chest.x-run.denizen.x,chest.z-run.denizen.z);
                clock.locked=frame>=move.value("aimLockFrame",int(release*.57f));
            }
            if(!clock.released && frame>=release){
                clock.released=true;++clock.serial;
                combat("enemies",id,clock.counter?"counter":"attack",run.motion.socket(run.enemyAsset(),
                    {run.denizen,iron::angles(run.enemyYaw)},residentStage(),clock.seconds,clock.counter,"weapon"));
                if(move.contains("pattern")){
                    const Vec3 side=rotate(iron::angles(run.enemyYaw),{1,0,0});
                    for(const auto& shot:attacks.at("patterns").at(move.at("pattern").get<std::string>()).at("shots")){
                        const auto& offset=shot.at("targetOffsetM");
                        const bool marked=shot.at("projectile")=="catch";
                        const float r=attacks.at("projectiles").at(marked?"catch":"hazard").at("radiusM");
                        const Vec3 origin=run.motion.socket(run.enemyAsset(),{run.denizen,iron::angles(run.enemyYaw)},
                            residentStage(),clock.seconds,clock.counter,shot.at("source").get<std::string>());
                        const auto destination=clock.aim+side*offset[0].get<float>()+Vec3{0,offset[1].get<float>(),0};
                        clock.bolts.push_back({origin,destination,origin,shot.at("delayFrames").get<float>()/30,
                            shot.at("flightSeconds"),0,r,marked,clock.counter,++contactSerial});
                    }
                }
            }
            if(!move.contains("pattern") && !clock.meleeResolved && frame>=release){
                const bool inLine=visible && range<=1.35f && length(chest-clock.aim)<.32f;
                const melee::Plane plane(clock.aim,run.denizen);
                const auto contact=clock.aim+plane.forward*.36f;
                if(inLine && move.contains("guardAxisByInjuryStage")){
                    const auto axis=plane.direction(vec(move.at("guardAxisByInjuryStage").at(std::min(3,residentStage()))));
                    const auto& rules=profiles.at("actionSets").at("melee");
                    for(int h=0;h<2;++h){
                        if(!hands[h] || player.weapon(h).empty() || !grip[h].spring.initialized() || !supportReady(h) ||
                           !profile(h).at("contacts").contains("guardSegment"))continue;
                        const auto& guard=profile(h).at("contacts").at("guardSegment");
                        const auto a=grip[h].spring.point(vec(guard[0])),b=grip[h].spring.point(vec(guard[1]));
                        if(!melee::meetsGuard(contact,axis,a,b,.055f+rules.at("guardContactRadiusM").get<float>(),
                                             rules.at("guardToleranceDeg")))continue;
                        target->receive(++contactSerial,BodyPart(clock.serial%4),clock.counter?"counter":"attack",Defence::MatchedGuard,h);
                        combat("weapons",player.weapon(h),"guard",contact);
                        flash(true,"player_parry",contact,b-a);
                        clock.blocked=true;clock.meleeResolved=true;break;
                    }
                }
                if(!clock.meleeResolved && frame>=move.at("activeFrames")[1].get<float>()){
                    clock.meleeResolved=true;
                    if(inLine)target->receive(++contactSerial,BodyPart(clock.serial%4),clock.counter?"counter":"attack",Defence::Exposed);
                }
            }
            if(frame>=move.at("recoveryFrames")[1].get<float>()){
                clock.seconds=-1;clock.rest=residentStage()>=2?1.25f:1.85f;
            }
        }
        for(auto it=clock.bolts.begin();it!=clock.bolts.end();){
            auto& b=*it;b.age+=dt;
            if(b.age<b.delay){++it;continue;}
            const Vec3 previous=b.position;
            const Vec3 next=b.from+(b.to-b.from)*std::min(1.f,(b.age-b.delay)/b.duration);
            bool ended=!room.lineOfSight(previous,next);
            if(!ended && b.marked){
                for(int h=0;h<2;++h){
                    if(!hands[h] || player.weapon(h).empty() || !grip[h].spring.initialized() || !supportReady(h) ||
                       !profile(h).at("contacts").contains("interceptDisk"))continue;
                    const auto& disk=profile(h).at("contacts").at("interceptDisk");
                    const auto centre=grip[h].spring.point(vec(disk.at("center")));
                    if(!touches(centre,previous,next,b.radius+disk.at("radius").get<float>()))continue;
                    if(target->charged(h))continue;
                    target->receive(b.contact,BodyPart::Arms,b.counter?"counter":"attack",Defence::Catch,h,true);
                    if(target->charged(h)){
                        flash(true,"player_catch",centre);
                        combat("weapons",player.weapon(h),"intercept",centre);ended=true;break;
                    }
                }
            }
            if(!ended && touches(chest,previous,next,.18f+b.radius)){
                target->receive(b.contact,BodyPart::Body,b.counter?"counter":"attack",Defence::Exposed);
                ended=true;
            }
            b.position=next;
            if(ended || b.age>=b.delay+b.duration)it=clock.bolts.erase(it);else ++it;
        }
    }
    void impact(const std::string& weapon,Vec3 contact,const HitResult& result,bool precision){
        if(!result.healthLoss && !result.guardLoss)return;
        hitSignal=.2f;
        if(result.opened || precision)
            flash(false,result.opened?"stagger_break":"weakpoint_hit",contact);

        if(dungeon)dungeon->awaitingApproach=false;
        if(dungeon && result.opened)dungeon->attack.interrupt();
        if(dungeon && result.healthLoss){
            rememberWound();
            dungeon->spray.burst(contact,iron::unit(contact-motion.head.p),dungeon->denizen.y,residentStage());
            if(target->health()==0)dungeon->attack.interrupt();
        }
        combat("weapons",weapon,precision?"weakpoint":"hit",contact);
        if(target->health()==0)enemySound("death");
        else if(result.opened)enemySound("open");
        else if(result.healthLoss)enemySound("stagger",.65f);
    }
    MotionRoom room;
    Locomotion motion;
    std::optional<Encounter> target;
    std::unique_ptr<DungeonRun> dungeon;
    uint64_t meshSerial=0;
    std::filesystem::path assetsRoot;
    Vec3 targetCenter()const{return dungeon?dungeon->enemyCenter():practiceCenter;}
    Vec3 weakpointCenter()const{
        if(!dungeon)return practiceCenter;
        const auto& r=*dungeon;
        return r.motion.socket(r.enemyAsset(),{r.denizen,iron::angles(r.enemyYaw)},
            residentStage(),r.attack.seconds,r.attack.counter,"weakpoint",1.f,r.phase,r.gait);
    }
    bool hasTarget()const{return !dungeon || dungeon->enemyPresent();}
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
    struct Dose {uint64_t item=0;bool outsideMouth=false;};
    std::array<Dose,2> doses{};
    std::string useMessage;
    float messageTime=0,guideTime=0;
    bool menuReady=false;
    void hint(std::string text){useMessage=std::move(text);messageTime=2.f;}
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
            pose.p.y-=.075f;
        }else if(key=="wake_register" || key=="wax_pass"){
            pose=upright(hands::apply(pose,{0,.045f,-.025f}));
        }else if(key=="lancet_key"){
            pose.q=iron::compose(pose.q,iron::angles(0,-iron::pi/2));
            pose.p=hands::apply(pose,{0,.047f,0});
        }else{
            pose.p=hands::apply(pose,{0,.028f,-.012f});
        }
        return pose;
    }
    bool open=false,paused=false,menuHeld=false,muted=false;
    int volume=100;
    PauseMenu pauseMenu;
    MenuAction pendingMenu=MenuAction::None;
    std::optional<int> requestedFloor;
    int packHand=-1,packFace=1,mark=0;
    int obscuredPackHand=-1;float reacquirePack=0;
    bool motionContinuous=false;
    float walked=0;
    float torsoYaw=0,metabolic=0,errorSignal=0,hitSignal=0;
    std::string counterWeapon;
    explicit State(const std::filesystem::path& root):balance(root),player(balance),inv(root,player),avatar(root),art(root),injuries(root),sprites(root),
        profiles(Json::parse(std::ifstream(root/"combat/player-weapons.json"))),soundIndex(Json::parse(std::ifstream(root/"audio/combat/index.json"))),attacks(Json::parse(std::ifstream(root/"combat/attacks.json"))),target(std::in_place,player,"warden"),assetsRoot(root) {
        auto give=[&](std::string key,Place place,int slot) {
            if (!inv.move(inv.spawn(key,{}),{place,slot})) throw std::runtime_error("Cannot place starter "+key);
        };
        give("sainted_sabre",Place::Hip,0); give("baroness_glass",Place::Hip,1);
        give("mercy_phial",Place::Pack,0); give("gilded_scarab/arms",Place::Pack,1);
        give("rook_courier/body",Place::Pack,2); give("bone_ladder",Place::Pack,3);
        inv.spawn("lancet_key",{.31f,0,-.4f});
    }
    Vec3 body(Vec3 p) const {return motion.head.p+rotate(iron::angles(torsoYaw),p);}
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
        return {body({0,-.375f,.254f}),iron::angles(torsoYaw)};
    }
    Pose lanternHook() const {
        const auto sack=sackPose();
        return {hands::apply(sack,{.237f,.095f,-.064f}),sack.q};
    }
    Pose mountedLamp() const {
        auto pose=lanternHook();pose.p.y-=.075f;return pose;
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
    Vec3 doll(Vec3 p) const {return hands::apply(pack,{packFace*.30f+p.x,.003f+p.y,.04f+p.z});}
    Vec3 armourSpot(int slot) const {
        constexpr Vec3 points[]={{0,.135f,0},{0,.052f,0},{-.075f,.030f,0},{0,-.076f,0}};
        return doll(points[slot]);
    }
    Vec3 rack(int i) const {return doll({i?.097f:-.097f,-.077f,0});}
    bool overShoulder(Vec3 p) const {
        const auto local=rotate(iron::angles(-torsoYaw),p-motion.head.p);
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
                auto contact=art.closestOnGround(def.asset,item.location.position,def.kind!=Kind::Item,hand);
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
    void resetWeapon(int h) {
        auto& g=grip[h]; if(g.ticket) target->miss(g.ticket);
        g.ticket=0; g.bracing=0; g.rearming=false; g.release=-1; g.cooldown=0; g.spring.reset(); g.weapon=0;
    }
    void interrupt() {
        flashes.clear();doses={};shoulderInside={};messageTime=guideTime=0;obscuredPackHand=-1;reacquirePack=0;
        motion.interrupt(); motionContinuous=false;stride=0;enemyStride=0; packHand=-1;
        for(int h=0;h<2;++h){resetWeapon(h); grip[h].triggerArmed=false;grip[h].armed=false;grip[h].drag=false;grip[h].climb=false;}
    }
    void inventoryFeedback(bool success,Place destination,Vec3 p){
        if(!success){errorSignal=.38f;foley("inventory_full",p);return;}
        const char* cue=destination==Place::Hip?"holster_seat":destination==Place::Worn?"armour_equip":"stash";
        foley(cue,p);
    }
    void activate(int h){
        const auto held=inv.at(Place::Hand,h);
        if(!held)return;
        auto& g=grip[h];const auto p=hands[h]->p;
        const auto& def=inv.definition(inv.items().at(held).key);
        const auto& key=inv.items().at(held).key;
        if(def.kind==Kind::Item){
            if(auto kind=lampFor(key)){
                switches()[h]=!switches()[h];
                const std::string lamp=*kind==LampKind::Tallow?"tallow":*kind==LampKind::BlueSalt?"salt":"watch";
                foley(lamp+(switches()[h]?"_on":"_off"),p);
            }else foley(itemCue(key,"pickup"),p,.65f);
            if(key=="mercy_phial" || key=="salt_purse"){
                doses[h]={held,false};hint("BRING TO MOUTH");
            }else if(key=="suture_spool"){
                auto& c=player.champion;
                for(auto part:{BodyPart::Arms,BodyPart::Body,BodyPart::Legs,BodyPart::Head})if(c.wounded(part)){
                    c.heal(part,1);hint("WOUND BOUND");return;
                }
                hint("NO OPEN WOUNDS");
            }else if(key=="wake_register"){
                hint("HEALTH "+std::to_string(player.champion.health.current)+"  STAMINA "+std::to_string(player.champion.stamina.current));
            }else if(key=="mourning_coin"){
                emit("audio/ward_bell.wav",p,.56f,SoundPriority::Normal);
            }else if(key=="lancet_key" || key=="wax_pass"){
                guideTime=3.f;hint(dungeon?"WARD EXIT":"WARD TOKEN");
            }else if(lampFor(key)){
                hint(switches()[h]?"LIGHT ON":"LIGHT OFF");
            }
            return;
        }
        if (def.kind!=Kind::Weapon || open || g.drag)return;
        if (profiles["weapons"].at(inv.items().at(held).key)["role"]=="ranged" && g.cooldown<=0 && supportReady(h)) {
            const auto& actions=profile(h).at("actions");
            g.returning=target->charged(h);
            const auto& shot=actions.at(g.returning?"riposte":"fire");
            g.release=shot.at("releaseFrame").get<float>()/30;
            g.cooldown=(shot.at("durationFrames").get<float>()+
                        actions.at("rearm").at("durationFrames").get<float>())/30;
        }
    }
    void loot(const std::string& key,Vec3 p){
        auto& run=*dungeon;
        auto floor=run.layout.room().closest(p);
        floor.y=std::max(floor.y+.035f,p.y);
        const auto id=inv.spawn(key,floor);
        run.groundDrop(id,floor);falling[id]=0;
    }
    uint32_t lootRoll()const{
        uint32_t roll=dungeon->seed ^ (uint32_t(dungeon->layout.index()+1)*0x9e3779b9u);
        roll^=roll>>16;roll*=0x7feb352du;return roll^(roll>>15);
    }
    bool openChest(Vec3 hand){
        if(!dungeon || !dungeon->art.chest)return false;
        auto& run=*dungeon;
        const auto mount=*run.art.chest;
        if(length(hand-mount.latch)>.16f || iron::dot(hand-mount.latch,mount.inward)<-.04f ||
           run.openedChests.contains(run.layout.index()))return false;
        const auto roll=lootRoll();
        const auto p=mount.latch+mount.inward*.22f;
        constexpr std::array supplies{"mercy_phial","salt_purse","suture_spool","incense_cone"};
        constexpr std::array goods{"sainted_sabre","baroness_glass","rook_courier/body","gilded_scarab/arms","bone_ladder","wax_pass"};
        loot(supplies[roll%supplies.size()],p-mount.along*.10f);
        loot(goods[(roll>>8)%goods.size()],p+mount.along*.10f);
        run.openedChests.insert(run.layout.index());
        run.refreshArt();++meshSerial;
        foley("pack_open",mount.latch);hint("CHEST OPEN");return true;
    }
    void press(int h) {
        auto& g=grip[h]; auto p=hands[h]->p;
        auto held=inv.at(Place::Hand,h);
        if(useLanternHook(h,p,true))return;
        if (held) {
            if (inv.definition(inv.items().at(held).key).kind!=Kind::Weapon && overShoulder(p)) {inventoryFeedback(inv.stash(held),Place::Pack,p); return;}
            auto to=nearest(p,false);
            if (to) {
                inventoryFeedback(inv.move(held,to->location),to->location.place,p);
                return;
            }
            const auto& def=inv.definition(inv.items().at(held).key);
            if (open || def.kind!=Kind::Weapon) g.drag=true;
            return;
        }
        if(!open && openChest(p))return;
        if(!open && inv.at(Place::Hand,1-h) && !player.weapon(1-h).empty() && !grip[1-h].drag){
            const auto& forwardGrip=profile(1-h).at("contacts").at("supportGrip");
            if(!forwardGrip.is_null() && grip[1-h].spring.initialized() &&
               length(grip[1-h].spring.point(vec(forwardGrip))-p)<.13f){
                g.bracing=inv.at(Place::Hand,1-h);return;
            }
        }
        if(open && packHand<0 && overShoulder(p)){
            open=false;obscuredPackHand=-1;foley("pack_close",p);return;
        }
        if ((!open && overShoulder(p)) || (open && packHand<0 && length(p-handle())<.068f)) {
            if (!open) {foley("pack_open",p);open=true;packFace=h==0?1:-1;pack.q=iron::angles(torsoYaw);}

            packHand=h;return;
        }
        auto t=nearest(p,true);
        if(t) {
            auto loc=t->location;
            const auto id=t->groundId?t->groundId:inv.at(loc.place,loc.slot);
            if (id && inv.move(id,{Place::Hand,h})) {
                foley(loc.place==Place::Hip?"holster_draw":itemCue(inv.items().at(id).key,"pickup"),p);
                falling.erase(id);
                if(dungeon){dungeon->groundRooms.erase(id);dungeon->deckCargo.erase(id);}
                switches()[h]=true;
                // Hip draws latch the weapon. All inventory picks are held for drag and drop.
                g.drag=!(loc.place==Place::Hip && length(p-hip(loc.slot))<.105f);
            } else {errorSignal=.38f;foley("inventory_full",p);}
            return;
        }
        if (!dungeon && packHand!=h && room.canGrab(p)){g.climb=true;foley("climb",p);}
    }
    void release(int h) {
        auto& g=grip[h]; g.climb=false;g.bracing=0;
        Vec3 p=hands[h]->p;
        if(packHand==h){if(overShoulder(p)){open=false;foley("pack_close",p);}packHand=-1;return;}
        bool dragged=g.drag;g.drag=false;
        if(dragged && useLanternHook(h,p,false))return;
        auto id=inv.at(Place::Hand,h);
        if(!id) return;
        if(!dragged)return;
        if(overShoulder(p)){inventoryFeedback(inv.stash(id),Place::Pack,p);return;}
        if(auto to=nearest(p,false)) {inventoryFeedback(inv.move(id,to->location),to->location.place,p);return;}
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
    const Json& profile(int h) const {return profiles.at("weapons").at(player.weapon(h));}
    std::optional<std::pair<Vec3,Vec3>> support(int h) const {
        const auto& slot=profile(h).at("contacts").at("supportGrip");
        const auto& other=grip[1-h];
        if(slot.is_null() || !hands[1-h] || !other.pressed || !other.bracing ||
           other.bracing!=inv.at(Place::Hand,h) || inv.at(Place::Hand,1-h) || packHand==1-h || other.climb)return {};
        const auto local=vec(slot);
        const float spacing=length(hands[h]->p-hands[1-h]->p);
        if(spacing<.065f || spacing>length(local)+.21f)return {};
        return std::make_pair(local,hands[1-h]->p);
    }
    Pose weaponPose(int h)const{
        Pose pose=*hands[h];
        const auto& w=profile(h);
        if(auto it=w.find("gripRotation");it!=w.end())
            pose.q=iron::compose(pose.q,{(*it)[0],(*it)[1],(*it)[2],(*it)[3]});
        return pose;
    }
    bool supportReady(int h) const {return profile(h).at("contacts").at("supportGrip").is_null() || support(h).has_value();}
    void weapon(int h,float dt) {
        auto& g=grip[h]; const auto id=inv.at(Place::Hand,h);
        if(id!=g.weapon){resetWeapon(h);g.weapon=id;}
        if(!hands[h] || player.weapon(h).empty()) return;
        const Pose mounted=weaponPose(h);
        g.displayed=mounted;
        if(g.drag || open || paused){g.spring.reset(); if(g.ticket) target->miss(g.ticket);g.ticket=0;g.release=-1;return;}
        auto& w=profile(h); auto& contacts=w.at("contacts");
        const bool needsBrace=!contacts.at("supportGrip").is_null();
        auto secondary=support(h); bool ready=!needsBrace || secondary.has_value();
        if(!secondary)grip[1-h].bracing=0;
        g.cooldown=std::max(0.f,g.cooldown-dt);
        if(w.at("role")=="ranged") {
            if(g.rearming && g.cooldown<=w.at("actions").at("rearm").at("durationFrames").get<float>()/30){
                combat("weapons",player.weapon(h),"rearm",g.displayed.p,.7f);g.rearming=false;
            }
            const auto& socket=contacts.at("returnSocket");
            g.displayed=g.spring.step(dt,mounted,vec(socket.at("center")),
                                      inv.definition(player.weapon(h)).kg,secondary,bodyDelta,dungeon?nullptr:&room,needsBrace,.22f).pose;
            if(g.release>=0 && (!ready || (g.release-=dt)<=0)) {
                g.release=-1;
                const bool returning=g.returning;
                auto token=ready?target->begin(h,returning?"riposte":"fire"):0;
                if(token) {
                    g.rearming=true;
                    weaponFlash(w.at("actions").at(returning?"riposte":"fire"),"clip_frame",g.spring.point(vec(socket.at("center"))));
                    combat("weapons",player.weapon(h),returning?"riposte":"fire",g.spring.point(vec(socket.at("center"))));
                    const auto& stats=profiles.at("projectiles").at(w.at("actions").at(returning?"riposte":"fire").at("projectile").get<std::string>());
                    bolts.push_back({g.spring.point(vec(socket.at("center"))),
                        g.spring.direction(vec(socket.at("center")),vec(socket.at("direction")))*stats.at("speedMps").get<float>(),
                        stats.at("maxRangeM").get<float>(),stats.at("radiusM").get<float>(),token,player.weapon(h),returning});
                }
            }
            return;
        }
        auto& rules=profiles.at("actionSets").at("melee");
        auto& limits=rules.at("strokeThresholds").at(w.at("technique").at("stroke").get<std::string>());
        g.spring.minSpeed=limits.at("minSpeedMps");g.spring.minTravel=limits.at("minTravelM");
        const auto& face=contacts.at("strikeFace");
        const auto& family=w.at("family");
        const float compliance=family=="reliquary flail" || family=="braided scourge"?1.65f:1.f;
        auto swing=g.spring.step(dt,mounted,vec(face.at("center")),inv.definition(player.weapon(h)).kg,
                                 secondary,bodyDelta,dungeon?nullptr:&room,needsBrace,compliance);
        g.displayed=swing.pose;
        if(!ready || !swing.active) {if(g.ticket) target->miss(g.ticket); g.ticket=0;return;}
        if(swing.started) {
            if(g.ticket) target->miss(g.ticket);
            g.ticket=target->begin(h,target->exposed()?"counter":"strike");
            if(g.ticket){
                weaponFlash(w.at("actions").at(target->exposed()?"counter":"strike"),"stroke_qualified",swing.to,swing.to-swing.from);
                combat("weapons",player.weapon(h),"swing",swing.to);
            }
        }
        if(!g.ticket)return;
        const bool exposed=target->counterOpening() && !counterWeapon.empty();
        const auto contact=exposed?counterCenter():targetCenter();
        float radius=(exposed?.16f:.33f)+face.at("radius").get<float>();
        if(hasTarget() && (!dungeon || dungeon->layout.room().lineOfSight(hands[h]->p,targetCenter())) && touches(contact,swing.from,swing.to,radius)) {
            bool matched=false;
            if(exposed && !counterWeapon.empty()) {
                const auto direction=counterDirection();
                matched=iron::dot(iron::unit(swing.to-swing.from),direction)>=std::cos(iron::pi/180*rules.at("counterMarkToleranceDeg").get<float>());
            }
            auto result=target->hit(g.ticket,matched);g.ticket=0;
            if(result.guardLoss || result.healthLoss)g.spring.strikeRecoil(swing.to-swing.from,result.guardLoss>0);
            if(result.opened){counterWeapon=player.weapon(h);mark=0;}
            if(result.healthLoss && exposed)++mark;
            impact(player.weapon(h),contact,result,false);
            if(matched && result.healthLoss){
                flash(true,"player_counter",contact,swing.to-swing.from);
                combat("weapons",player.weapon(h),"counter",contact,.72f);
            }
        }
    }
    float dungeonHipHeight=1.66f;
    Vec3 bodyDelta{},previousStageHead{};
    void step(float dt,Pose head,std::array<hands::Input,2> input,bool menu) {
        if (!std::isfinite(dt)||dt<0||dt>.15f){interrupt();dt=0;}
        if(!menu)menuReady=true;
        const bool openedMenu=!paused && menuReady && menu && !menuHeld;
        if(menuReady && menu && !menuHeld){paused=!paused;sounds.clear();interrupt();if(dungeon)dungeon->attack.interrupt();}
        menuHeld=menu;
        bool changed=false;
        const int healthAtStart=player.champion.health.current;
        const bool living=player.champion.alive();
        const Vec3 trackedHead=head.p;
        const float physicalHeight=trackedHead.y;
        if(dungeon){
            if(requestedFloor){dungeon->layout.enter(dungeon::DungeonLayout::roomId(*requestedFloor,0));requestedFloor.reset();}
            const int oldRoom=dungeon->builtRoom;
            const bool wasComplete=dungeon->layout.complete();
            const auto* previousCar=dungeon->layout.carrier();
            const bool wasMoving=previousCar && previousCar->moving;
            const auto wasGripping=dungeon->layout.traversal().gripping;
            auto traversalHands=input;
            for(int h=0;h<2;++h)
                if(open || packHand==h || inv.at(Place::Hand,h))traversalHands[h]={};
            dungeon->layout.step(head.p,paused || !living?0.f:dt,!paused && living,traversalHands);
            const bool entered=dungeon->builtRoom!=dungeon->layout.index();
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
                        inv.move(id,{Place::Ground,0,floor});falling[id]=0;
                    }
                }
                ++meshSerial;interrupt();open=false;bolts.clear();counterWeapon.clear();mark=0;torsoYaw=0;
                if(entered){
                    if(oldRoom<0 || dungeon::DungeonLayout::district(oldRoom)!=dungeon->layout.room().level){
                        const int floor=dungeon->layout.room().level;
                        std::string title=dungeonStyleName(floor);
                        for(char& c:title)if(c>='a' && c<='z')c=char(c-'a'+'A');
                        hint("FLOOR "+std::to_string(floor+1)+"  "+title);
                    }
                    const auto& room=dungeon->layout.room();
                    if(room.platform)hint(room.platform->sideways?"FACE THE DOCK  STEP SIDEWAYS":"FACE THE DOCK  WALK BACKWARDS");
                    else switch(room.obstacle.kind){
                    case dungeon::BodyMove::Duck:hint("CROUCH UNDER THE BEAM");break;
                    case dungeon::BodyMove::Hop:hint("HOP OVER THE SILL");break;
                    case dungeon::BodyMove::Ladder:hint("GRIP THE RUNGS WITH A FREE HAND");break;
                    default:break;
                    }
                    target.emplace(player,dungeonDenizen(dungeon->layout.room().level));
                    if(auto it=dungeon->wounds.find(dungeon->layout.index());it!=dungeon->wounds.end())
                        target->restoreHealth(it->second.health);
                    else if(dungeon->cleared.contains(dungeon->layout.index()))target->restoreHealth(0);
                }
            }
            if(const auto& deck=dungeon->layout.room().platform){
                for(const auto& [id,local]:dungeon->deckCargo){
                    if(!dungeon->inRoom(id))continue;
                    auto loc=inv.items().at(id).location;
                    const Vec3 p=deck->center+Vec3{std::clamp(local[0],-deck->halfWidth,deck->halfWidth),0,
                        std::clamp(local[1],-deck->halfLength,deck->halfLength)};
                    if(loc.position.x!=p.x || loc.position.z!=p.z){
                        loc.position.x=p.x;loc.position.z=p.z;inv.move(id,loc);
                    }
                }
            }
            head=dungeon->layout.world(head);
            if(changed || !motionContinuous || dungeon->awaitingSpawn)dungeon->separateArrival(head.p,trackedHead);
            if(!paused){
                if(entered && oldRoom>=0){
                    sounds.clear();
                    const auto& room=dungeon->layout.room();
                    const auto& arrival=room.branch && room.branch->destination==oldRoom?*room.branch:room.entry.destination==oldRoom?room.entry:room.exit;
                    foley("gate",arrival.center);
                }
                if(!changed)for(int h=0;h<2;++h)
                    if(!wasGripping[h] && dungeon->layout.traversal().gripping[h])
                        foley("climb",dungeon->layout.world(trackedHead));
                if(!wasComplete && dungeon->layout.complete())foley("descent_complete",dungeon->layout.room().exit.center);
                auto car=dungeon->layout.carrier();
                if(!entered && car && car->moving!=wasMoving)
                    foley(car->moving?"lift_start":"lift_dock",Vec3{car->center.x,car->deckY,car->center.z});
            }
            const auto q=iron::angles(dungeon->layout.yaw());
            for(auto& hand:input){
                if(hand.aim)hand.aim=dungeon->layout.world(*hand.aim);
                if(hand.grip)hand.grip=dungeon->layout.world(*hand.grip);
                for(auto& joint:hand.optical){
                    if(joint.positionValid)joint.pose.p=dungeon->layout.world(joint.pose.p);
                    if(joint.orientationValid)joint.pose.q=iron::compose(q,joint.pose.q);
                }
            }
        }
        reacquirePack=std::max(0.f,reacquirePack-dt);
        std::array<bool,2> down{},fire{},climbing{};
        std::array<std::optional<Pose>,2> stageHands;
        for(int h=0;h<2;++h) {
            auto pose=hands::solve(avatar.skeleton(),static_cast<hands::Side>(h),input[h],head.p,torsoYaw);
            if(pose.source!=hands::Source::Lost) stageHands[h]=pose.weaponGrip;
            const auto pinch=[&](int finger,bool held){
                const auto& thumb=input[h].optical[hands::ThumbTip];
                const auto& tip=input[h].optical[finger];
                return thumb.positionValid && tip.positionValid && length(thumb.pose.p-tip.pose.p)<(held?.042f:.026f);
            };
            const bool optical=pose.source==hands::Source::Optical;
            down[h]=optical?pinch(hands::MiddleTip,grip[h].pressed):input[h].squeeze>(grip[h].pressed?.32f:.68f);
            fire[h]=optical?pinch(hands::IndexTip,grip[h].triggerPressed):input[h].trigger>(grip[h].triggerPressed?.32f:.68f);
            if(grip[h].source!=pose.source) {
                if(packHand==h){
                    packHand=-1;obscuredPackHand=h;reacquirePack=.75f;
                }
                grip[h].triggerArmed=false;grip[h].armed=false;grip[h].drag=false;grip[h].climb=false;resetWeapon(h);
                grip[h].source=pose.source;
            }
            climbing[h]=grip[h].climb && down[h] && !paused;
        }
        auto previous=motion.head.p;
        const bool continuous=motionContinuous,wasAirborne=motion.airborne;
        if(dungeon){
            motion.head=head;motion.offset={};
            const auto& attached=dungeon->layout.traversal().gripping;
            motion.climbing=attached[0] || attached[1];
            const auto look=iron::rotate(head.q,{0,0,-1});
            if(std::hypot(look.x,look.z)>.1f)motion.yaw=std::atan2(-look.x,-look.z);
            if(changed)torsoYaw=motion.yaw;
            dungeonHipHeight=physicalHeight;
        }else motion.step(dt,head,stageHands,climbing,room);
        bodyDelta=motionContinuous?motion.head.p-previous:Vec3{};
        // Moving decks can carry the player several metres per physical step.
        // Spring compensation uses world displacement, while footsteps and
        // stamina use the distance actually walked on the tracked floor.
        const Vec3 walkedDelta=dungeon?trackedHead-previousStageHead:bodyDelta;
        previousStageHead=trackedHead;
        motionContinuous=true;
        if(continuous && !paused && living && length(walkedDelta)<.55f){
            if(continuous && !dungeon && motion.airborne!=wasAirborne)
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
            while(walked>=2.f){player.champion.walk(inv.carriedKg());walked-=2.f;}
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
            for(auto& joint:input[h].optical) if(joint.positionValid) joint.pose.p=joint.pose.p+motion.offset;
        }
        if(paused){
            if(openedMenu)pauseMenu.open(motion.head);
            else if(changed){pauseMenu.anchor=motion.head;pauseMenu.resetInput();}
            auto pointers=input;
            if(!dungeon)for(auto& hand:pointers)if(hand.aim)hand.aim->p=hand.aim->p+motion.offset;
            auto action=pauseMenu.sample(pointers,fire,bool(dungeon));
            if(action==MenuAction::Mute)muted=!muted;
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
        if(!paused && living) {
            messageTime=std::max(0.f,messageTime-dt);guideTime=std::max(0.f,guideTime-dt);
            for(auto& effect:flashes)effect.age+=dt;
            std::erase_if(flashes,[](const Flash& effect){return effect.age>=effect.sprite->life;});
            target->advance(dt);metabolic+=dt;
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
                    if(carried && inv.definition(inv.items().at(carried).key).kind!=Kind::Weapon &&
                       inv.items().at(carried).key!="pilgrim_lantern"){
                        stowed=true;
                        inventoryFeedback(inv.stash(carried),Place::Pack,hands[h]->p);
                        g.drag=false;
                    }
                }
                if(!g.armed){if(!down[h])g.armed=true;}
                else if(down[h]!=g.pressed){
                    if(down[h]){
                        if(!stowed && !(dungeon && dungeon->layout.traversal().gripping[h]))press(h);
                    }else release(h);
                }
                if(!g.triggerArmed){if(!fire[h])g.triggerArmed=true;}
                else if(fire[h] && !g.triggerPressed && !(down[h] && !g.pressed))activate(h);
                g.triggerPressed=fire[h];g.pressed=down[h];shoulderInside[h]=behind;movePack();
                auto& dose=doses[h];
                if(dose.item){
                    if(inv.at(Place::Hand,h)!=dose.item){dose={};continue;}
                    const auto key=inv.items().at(dose.item).key;
                    const auto lip=hands::apply(heldProp(h,key),{0,.046f,0});
                    const float distance=length(lip-hands::apply(motion.head,{0,-.095f,-.08f}));
                    if(distance>.15f)dose.outsideMouth=true;
                    if(dose.outsideMouth && distance<.115f && inv.consumeHeld(h,dose.item)){
                        if(key=="mercy_phial"){player.champion.heal(BodyPart::Body,18);player.champion.nourish(0,160);}
                        else player.champion.nourish(150,0);
                        if(dungeon)dungeon->groundRooms.erase(dose.item);
                        foley("stash",lip,.45f);hint(key=="mercy_phial"?"DOSE TAKEN":"SALT TAKEN");dose={};g.drag=false;
                    }
                }
            }
            for(int h=0;h<2;++h) weapon(h,dt);
            for(auto i=bolts.begin();i!=bolts.end();) {
                auto travel=i->velocity*dt;
                if(length(travel)>i->remaining) travel=iron::unit(travel)*i->remaining;
                const float fraction=dungeon?dungeon->layout.room().traversableFraction(i->p,i->p+travel):1.f;
                auto next=i->p+travel*fraction;
                const bool weakpoint=hasTarget() && target->exposed() && touches(weakpointCenter(),i->p,next,.12f+i->radius);
                if(weakpoint || (hasTarget() && touches(targetCenter(),i->p,next,.28f+i->radius))) {
                    const auto result=target->hit(i->ticket,weakpoint);
                    impact(i->weapon,weakpoint?weakpointCenter():targetCenter(),result,weakpoint && result.healthLoss);
                    i=bolts.erase(i);continue;
                }
                i->p=next;i->age+=dt;i->remaining-=length(travel);
                if(fraction<1.f || i->remaining<=.001f || (dungeon?!dungeon->layout.room().walkable(next) ||
                    next.y<dungeon->layout.room().height(next.x,next.z):
                    next.y<room.floorAt(next) || next.x<room.minX || next.x>room.maxX || next.z<room.minZ || next.z>room.maxZ)){target->miss(i->ticket);i=bolts.erase(i);}
                else ++i;
            }
            if(dungeon && dungeon->inhabited && target->health()==0 && dungeon->cleared.insert(dungeon->layout.index()).second){
                constexpr std::array spoils{"mercy_phial","suture_spool","salt_purse","mourning_coin"};
                loot(spoils[lootRoll()%spoils.size()],dungeon->denizen+Vec3{0,.22f,0});
            }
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
                           falling.contains(id) || !car->contains(item.location.position))continue;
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
            l=dungeonLighting(dungeon->layout.room().level,dungeon->seed,dungeon->time);
            for(const auto& f:dungeon->art.fixtures)l.addFixture(f);
            for(int h=0;h<2;++h){
                auto id=inv.at(Place::Hand,h);
                if(!id || !hands[h] || !dungeon->burning[h])continue;
                if(auto kind=lampFor(inv.items().at(id).key))
                    l.addHand(*kind,hands::apply(heldProp(h,inv.items().at(id).key),{0,.033f,-.026f}),iron::rotate(hands[h]->q,{0,0,-1}));
            }
            if(mountedLampLit && inv.at(Place::LanternHook,0)){
                auto pose=mountedLamp();
                l.addHand(LampKind::WatchBeam,hands::apply(pose,{0,.033f,-.026f}),rotate(pose.q,{0,0,-1}));
            }
            if(!paused){
                dungeon->spray.step(dt);
                if(!changed && l.flash>0 && oldFlash<=0){
                    auto source=dungeon->layout.room().exit.center+Vec3{0,3,0};
                    for(const auto& f:dungeon->art.fixtures)if(f.kind==FixtureKind::Window){source=f.position-f.inward*3.6f;break;}
                    foley("thunder",source);
                }
                const auto previousMode=dungeon->reaction.mode;
                const auto previousPos=dungeon->denizen;
                if(living && dungeon->enemyPresent()){
                    const auto& actor=attacks.at("actors").at(dungeonDenizen(dungeon->layout.room().level));
                    dungeon->updateEnemy(dt,motion.head.p,trackedHead,actor.at("attack").contains("pattern"),target->exposed());
                }
                if(dungeon->enemyPresent() && dungeon->wounds.contains(dungeon->layout.index()))rememberWound();
                if(!dungeon->awaitingApproach)enemyAttacks(dt);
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
                foley("hurt",motion.head.p,.85f,SoundPriority::Foreground);
                if(dungeon)dungeon->spray.burst(body({0,-.28f,-.16f}),{0,0,0},dungeon->layout.room().height(motion.head.p.x,motion.head.p.z),2);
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
                    interrupt();open=false;bolts.clear();
                }
            }
            exertionDelay=std::max(0.f,exertionDelay-dt);
            const auto& stamina=player.champion.stamina;
            if(!exertionDelay && stamina.current<stamina.maximum*.3f && length(bodyDelta)>.018f){
                foley("exert",motion.head.p,.65f);exertionDelay=3.5f;
            }
        }
        avatar.update(player,input,motion.head.p,torsoYaw,paused?0.f:dt,dungeon?dungeon->layout.room().height(motion.head.p.x,motion.head.p.z):room.floorAt(motion.head.p));
        draw();
    }
    void drawPack() {
        auto& flat=meshes[2];
        art.draw(meshes[4],"player/trail-sack.glb",pack);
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
                    auto& out=meshes[4];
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
        auto& a=meshes[1]; Pose origin{doll({0,-.142f,0}),pack.q};
        for(int i=0;i<4;++i) {
            auto key=player.armourMesh(static_cast<BodyPart>(i));
            if(!key.empty()) art.draw(a,key,origin,.151f);
            box(flat,{armourSpot(i),pack.q},{0,0,.021f},{.008f,.008f,.004f},chalk);
        }
    }
    void draw() {
        for(auto& batch:meshes)batch.clear();
        auto& flat=meshes[2];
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
        }else if(dungeon->inhabited && (!dungeon->awaitingSpawn || dungeon->cleared.contains(dungeon->layout.index()))){
            const auto& run=*dungeon;
            const int stage=residentStage();
            const Pose pose{run.denizen,iron::angles(run.enemyYaw)};
            const auto start=meshes[0].size();
            run.motion.draw(meshes[0],art,run.enemyAsset(),pose,1.f,stage==4?0:run.phase,stage==4?0:run.gait,std::min(3,stage),run.attack.seconds,run.attack.counter);
            const auto found=run.wounds.find(run.layout.index());
            const Pose* detached=found!=run.wounds.end() && found->second.severedAt?&*found->second.severedAt:nullptr;
            const float peak=run.attack.counter?20.f:28.f;
            const float reach=std::max(0.f,1.f-std::abs(float(run.attack.seconds*30)-peak)/8.f);
            injuries.apply(meshes[0],start,dungeonDenizen(run.layout.room().level),pose,stage,run.time,reach,detached);
            if(!paused && run.attack.seconds>=0 && run.enemyPresent() && player.champion.alive() &&
               run.layout.room().lineOfSight(motion.head.p,run.denizen)){
                const auto& move=attacks.at("actors").at(dungeonDenizen(run.layout.room().level)).at(run.attack.counter?"counter":"attack");
                const float frame=float(run.attack.seconds*30);
                const auto& active=move.at("activeFrames");
                const float until=std::clamp(1.f-frame/active[0].get<float>(),0.f,1.f);
                const melee::Plane plane(run.attack.aim,run.denizen);
                const auto center=run.attack.aim+plane.forward*.36f;
                if(!run.attack.meleeResolved || (run.attack.blocked && frame<active[1].get<float>()+5)){
                    if(move.contains("pattern") && !run.attack.released){
                        const auto origin=run.motion.socket(run.enemyAsset(),pose,stage,run.attack.seconds,run.attack.counter,"weapon");
                        melee::volley(meshes[meleeCueBatch],origin,plane,until);
                    }else if(move.contains("guardAxisByInjuryStage")){
                        const auto axis=plane.direction(vec(move.at("guardAxisByInjuryStage").at(std::min(stage,3))));
                        melee::guard(meshes[meleeCueBatch],center,axis,plane,until,run.attack.blocked);
                    }else if(move.at("response")=="evade_sideways")melee::evade(meshes[meleeCueBatch],center,plane,until);
                }
            }
            for(const auto& b:run.attack.bolts)if(b.age>=b.delay){
                const auto& sprite=sprites.combat.at(b.marked?"bolt_catch":"bolt_hazard");
                sprite.draw(meshes[combatEffectBatch],motion.head,b.position,b.to-b.from,b.age-b.delay);
            }
        }
        if(dungeon){
            const auto& chamber=dungeon->layout.room();
            traversal_art::drawObstacle(meshes[0],chamber.obstacle);
            if(chamber.platform)traversal_art::drawPlatform(meshes[0],*chamber.platform);
            drawFoldDoors(dungeon->art,motion.head.p,meshes[0]);
            dungeon->spray.draw(flat);
        }
        if(hasTarget() && target->health()>0 && (!dungeon || target->exposed() || hitSignal>0)){
            if(target->counterOpening() && !counterWeapon.empty()){
                if(!paused && (!dungeon || dungeon->layout.room().lineOfSight(motion.head.p,targetCenter())))
                    melee::counter(meshes[meleeCueBatch],counterCenter(),counterDirection(),counterPlane());
            }else{
                if(target->exposed()){
                    const auto point=weakpointCenter();
                    if(!paused && (!dungeon || dungeon->layout.room().lineOfSight(motion.head.p,point)))
                        melee::weakpoint(meshes[meleeCueBatch],point,counterPlane(),dungeon?std::sin(dungeon->time*8):0);

                }else if(!dungeon || hitSignal>0)
                    box(flat,{},targetCenter()+Vec3{0,0,.19f},{.06f,.06f,.013f},hitSignal>0?chalk:ghost);
            }
        }
        if(dungeon){
            if(const auto* car=dungeon->layout.carrier()){
                const float r=car->halfWidth;
                const Vec3 deck{car->center.x,car->deckY,car->center.z};
                box(flat,{},deck-Vec3{0,.06f,0},{r,.06f,r},{.16f,.15f,.13f});
                for(int i=-3;i<=3;++i){
                    box(flat,{},deck+Vec3{0,.005f,r*i*.25f},{r*.97f,.005f,r*.065f},brass);
                }
                for(int x:{-1,1})for(int z:{-1,1}){
                    auto foot=deck+Vec3{x*r*.93f,0,z*r*.93f};
                    rod(flat,foot,foot+Vec3{0,2.02f,0},.018f,brass);
                    auto top=foot+Vec3{0,2.02f,0};
                    rod(flat,top,{top.x,car->highY+2.8f,top.z},.009f,{.19f,.18f,.17f});
                }
                for(const auto& axis:{car->incoming,car->outgoing*-1.f}){
                    auto edge=deck+axis*r;
                    auto side=iron::Vec3{-axis.z,0,axis.x}*r;
                    rod(flat,edge-side+Vec3{0,.76f,0},edge+side+Vec3{0,.76f,0},.017f,brass);
                }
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
            bitmapLine(flat,motion.head,"REJOIN DECK  "+std::string(dir)+" "+std::to_string(int(std::lround(length(returnStep)*100)))+" CM",-.15f);
        }
        if(messageTime>0)bitmapLine(flat,motion.head,useMessage,-.20f);
        if(guideTime>0 && dungeon){
            auto tip=dungeon->layout.room().exit.center+Vec3{0,1.55f,0};
            box(flat,{},tip,{.06f,.12f,.06f},chalk);
        }
        if(open)drawPack();
        else art.draw(meshes[4],"player/trail-sack.glb",sackPose());
        auto hook=lanternHook();
        box(flat,hook,{-.027f,-.010f,0},{.034f,.009f,.018f},brass);
        box(flat,hook,{.005f,0,0},{.006f,.014f,.018f},brass);
        for(int i=0;i<2;++i)box(flat,{hip(i),iron::angles(torsoYaw)},{},{.050f,.058f,.040f},{.23f,.103f,.061f});
        for(const auto& [id,item]:inv.items()){
            const auto& d=inv.definition(item.key);
            auto& out=meshes[d.kind==Kind::Armour?1:0];
            const int h=item.location.slot;
            switch(item.location.place) {
            case Place::Pack:
                if(open)art.draw(out,d.asset,{cell(h)+rotate(pack.q,{0,0,.025f}),pack.q},.054f,true);
                break;
            case Place::Hand:
                if(hands[h]) {
                    if(d.kind==Kind::Weapon){
                        if(paused || grip[h].drag || !grip[h].spring.initialized())art.draw(out,d.asset,weaponPose(h));
                        else{
                            const auto start=out.size();
                            art.draw(out,d.asset,{});
                            for(size_t i=start;i<out.size();++i)
                                out[i].position=grip[h].spring.point(out[i].position);
                        }
                    }
                    else if(lampFor(item.key)){
                        auto pose=heldProp(h,item.key);
                        art.draw(out,d.asset,pose,item.key=="pilgrim_lantern"?.19f:.09f,true);
                        if(switches()[h]){
                            auto color=(*lampFor(item.key)==LampKind::Tallow)?Vec3{1,.34f,.06f}:
                                (*lampFor(item.key)==LampKind::BlueSalt)?Vec3{.15f,.62f,1}:Vec3{1,.91f,.58f};
                            auto begin=flat.size();
                            box(flat,pose,{0,.033f,-.026f},{.014f,.020f,.013f},color);
                            for(auto i=begin;i<flat.size();++i)flat[i].textured=3;
                        }
                    }else art.draw(out,d.asset,heldProp(h,item.key),d.kind==Kind::Item?.105f:.18f,true);
                }break;
            case Place::Ground:
                if(dungeon && !dungeon->inRoom(id))break;
                art.drawAtSize(out,d.asset,art.onGround(d.asset,item.location.position,d.kind!=Kind::Item));break;
            case Place::Hip:
                art.draw(out,d.asset,{hip(h),iron::angles(torsoYaw,-iron::pi/2)});
                if(open)art.draw(out,d.asset,{rack(h),pack.q},.066f,true);
                break;
            case Place::LanternHook:{
                auto pose=mountedLamp();
                art.draw(out,d.asset,pose,.19f,true);
                if(mountedLampLit){
                    const auto first=flat.size();
                    box(flat,pose,{0,.033f,-.026f},{.014f,.020f,.013f},{1,.91f,.58f});
                    for(auto i=first;i<flat.size();++i)flat[i].textured=3;
                }
                break;
            }
            case Place::Worn:break;
            }
        }
        for(const auto& bolt:bolts){
            const auto& sprite=bolt.returned?sprites.combat.at("bolt_return"):sprites.player.at("player_shot");
            sprite.draw(meshes[bolt.returned?combatEffectBatch:playerEffectBatch],motion.head,bolt.p,bolt.velocity,bolt.age);
        }
        for(const auto& effect:flashes)
            effect.sprite->draw(meshes[effect.batch],motion.head,effect.at,effect.axis,effect.age);
        for(int h=0;h<2;++h) if(hands[h] && errorSignal>0)
            box(flat,*hands[h],{0,.025f,-.04f},{.013f,.013f,.013f},{.95f,.16f,.06f});
        if(paused)pauseMenu.draw(meshes[menuBatch],bool(dungeon),dungeon?dungeon->layout.room().level:0,muted,volume);
        auto& skinned=avatar.mesh();auto split=skinned.begin()+avatar.bareVertexCount();
        meshes[3].insert(meshes[3].end(),skinned.begin(),split);
        meshes[1].insert(meshes[1].end(),split,skinned.end());
    }
};
ControlsScene::ControlsScene(const std::filesystem::path& root):state(std::make_unique<State>(root)){}
ControlsScene::~ControlsScene()=default;
void ControlsScene::frame(float dt,Pose head,const std::array<hands::Input,2>& inputs,bool menu){state->step(dt,head,inputs,menu);}
std::vector<SoundEvent> ControlsScene::takeSounds(){std::vector<SoundEvent> out;out.swap(state->sounds);return out;}
void ControlsScene::finishRoomSetup(){state->paused=false;state->menuReady=false;state->menuHeld=true;state->interrupt();}
float ControlsScene::soundGain()const{return state->muted?0.f:state->volume*.01f;}
bool ControlsScene::soundMuted()const{return state->muted;}
MenuAction ControlsScene::takeMenuAction(){return std::exchange(state->pendingMenu,MenuAction::None);}
void ControlsScene::menuFeedback(std::string text){state->pauseMenu.report(std::move(text));}
bool ControlsScene::soundPaused()const{return state->paused;}
std::string ControlsScene::soundBed()const{
    if(!inDungeon() || state->dungeon->builtRoom<0 || soundPaused()) return {};
    return "audio/foley/district_"+std::to_string(state->dungeon->layout.room().level)+".wav";
}
void ControlsScene::trackingLost(){
    state->menuReady=false;state->pauseMenu.resetInput();
    state->sounds.clear();
    state->interrupt();
    state->avatar.resetInjuryMotion();
    if(state->dungeon){state->dungeon->layout.interrupt();state->dungeon->attack.interrupt();}
}
Vec3 ControlsScene::offset()const{return state->motion.offset;}
const SceneBatches& ControlsScene::batches() const{return state->meshes;}
void ControlsScene::startDungeon(uint32_t seed,float width,float depth,int chamber,std::optional<LampKind> startingLamp,bool expanded){
    state->dungeon=std::make_unique<DungeonRun>(state->assetsRoot,seed,width,depth,chamber,expanded);
    auto& bag=state->inv;
    bool lamp=false,incense=false;
    for(const auto& [id,item]:bag.items()){lamp|=item.key=="pilgrim_lantern";incense|=item.key=="incense_cone";}
    if(!lamp){
        auto id=bag.spawn("pilgrim_lantern",{});
        if(bag.at(Place::Hand,0) || !bag.move(id,{Place::Hand,0}))bag.stash(id);
    }
    if(!incense)bag.stash(bag.spawn("incense_cone",{}));
    auto left=bag.at(Place::Hand,0);
    if(left && bag.items().at(left).key=="pilgrim_lantern" && startingLamp!=LampKind::WatchBeam){
        if(bag.stash(left) && startingLamp){
            for(const auto& [id,item]:bag.items())if(lampFor(item.key)==startingLamp){
                bag.move(id,{Place::Hand,0});break;
            }
        }
    }
    state->interrupt();
}
void ControlsScene::resizeDungeon(float w,float d){
    auto& run=*state->dungeon;
    if(std::abs(run.bounds.width-w)<.001f && std::abs(run.bounds.depth-d)<.001f)return;
    run.layout.setBounds({w,d});run.bounds={w,d};state->interrupt();
}
bool ControlsScene::inDungeon()const{return bool(state->dungeon);}
int ControlsScene::chamber()const{return inDungeon()?state->dungeon->layout.index():-1;}
bool ControlsScene::dungeonComplete()const{return inDungeon() && state->dungeon->layout.complete();}
const char* ControlsScene::districtName()const{return inDungeon()?dungeonStyleName(state->dungeon->layout.room().level):"Controls room";}
std::vector<Vec3> ControlsScene::physicalRoute()const{return state->dungeon->layout.stagePath(chamber());}
Pose ControlsScene::worldView(Pose stageEye)const{
    if(inDungeon())return state->dungeon->layout.world(stageEye);
    stageEye.p=stageEye.p+offset();return stageEye;
}
const DungeonLighting* ControlsScene::lighting()const{return inDungeon() && state->dungeon->builtRoom>=0?&state->dungeon->light:nullptr;}
const WorldMesh* ControlsScene::architecture()const{return inDungeon()?&state->dungeon->art.mesh:nullptr;}
std::span<const DungeonFixture> ControlsScene::architectureFixtures()const{
    if(!inDungeon())return {};
    return state->dungeon->art.fixtures;
}
uint64_t ControlsScene::geometryRevision()const{return state->meshSerial;}
Json ControlsScene::checkpoint()const{
    auto doc=state->inv.save();
    doc["mountedLampLit"]=state->mountedLampLit;
    if(inDungeon()){
        const auto& run=*state->dungeon;
        doc["dungeon"]={{"seed",run.seed},{"chamber",chamber()},{"wings",run.layout.wingCounts()},{"complete",dungeonComplete()},
            {"cleared",run.cleared},{"openedChests",run.openedChests},{"groundRooms",run.groundRooms},{"burning",run.burning},{"seconds",run.time}};
        auto& wounds=doc["dungeon"]["wounds"]=Json::array();
        for(const auto& [room,w]:run.wounds){
            Json row={{"room",room},{"hp",w.health},{"x",w.x},{"z",w.z},{"yaw",w.yaw}};
            if(w.severedAt){
                const auto& pose=*w.severedAt;auto forward=iron::rotate(pose.q,{0,0,1});
                row["detached"]={pose.p.x,pose.p.y,pose.p.z,std::atan2(forward.x,forward.z)};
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
    if(inDungeon() && saved.contains("dungeon")){
        const auto& d=saved.at("dungeon");
        auto size=state->dungeon->bounds;
        std::optional<dungeon::DungeonLayout::WingCounts> savedWings;
        if(d.contains("wings"))savedWings=d.at("wings").get<dungeon::DungeonLayout::WingCounts>();
        resume=std::make_unique<DungeonRun>(state->assetsRoot,d.at("seed"),size.width,size.depth,d.at("chamber"),state->dungeon->layout.expandedFootprint(),savedWings?&*savedWings:nullptr);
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
        resume->openedChests=d.value("openedChests",std::set<int>{});
        for(int id:resume->openedChests)if(!resume->layout.containsRoom(id) || !chestRoom(id))throw std::invalid_argument("Invalid chest checkpoint");
        resume->groundRooms=d.at("groundRooms").get<std::map<uint64_t,int>>();
        if(d.contains("deckCargo")){
            resume->deckCargo=d.at("deckCargo").get<decltype(resume->deckCargo)>();
            for(const auto& [id,local]:resume->deckCargo){
                const auto it=resume->groundRooms.find(id);
                const auto& items=saved.at("items");
                if(it==resume->groundRooms.end() || !resume->layout.containsRoom(it->second) ||
                   !resume->layout.platformRoom(it->second) ||
                   !std::isfinite(local[0]) || !std::isfinite(local[1]) ||
                   std::none_of(items.begin(),items.end(),[&](const auto& row){return row.at("id")==id && row.at("place")=="ground";}))
                    throw std::invalid_argument("Invalid deck cargo");
            }
        }
        resume->burning=d.at("burning").get<std::array<bool,2>>();
        resume->time=d.at("seconds");
        auto valid=[&](int i){return resume->layout.containsRoom(i);};
        if(d.contains("wounds"))for(const auto& row:d.at("wounds")){
            const int room=row.at("room");
            ResidentWound w{row.at("hp"),row.at("x"),row.at("z"),row.at("yaw"),{}};
            if(!valid(room) || !dungeon::DungeonLayout::residentRoom(room) || w.health<0 || w.health>state->balance.enemy(dungeonDenizen(dungeon::DungeonLayout::district(room))).at("health").get<int>() ||
               !std::isfinite(w.x+w.z+w.yaw) || (w.health==0)!=resume->cleared.contains(room))
                throw std::invalid_argument("Invalid resident wound");
            if(row.contains("detached")){
                const auto a=row.at("detached").get<std::array<float,4>>();
                if(!std::isfinite(a[0]+a[1]+a[2]+a[3]))throw std::invalid_argument("Invalid severance pose");
                w.severedAt=Pose{{a[0],a[1],a[2]},iron::angles(a[3])};
            }
            if(!resume->wounds.emplace(room,w).second)throw std::invalid_argument("Duplicate wound record");
        }
        if(!std::isfinite(resume->time) || resume->time<0 ||
           std::any_of(resume->cleared.begin(),resume->cleared.end(),[&](int i){return !valid(i);}) ||
           std::any_of(resume->groundRooms.begin(),resume->groundRooms.end(),[&](auto pair){return !valid(pair.second);}))
            throw std::invalid_argument("Invalid dungeon checkpoint");
    }
    const bool mountedLampLit=saved.value("mountedLampLit",true);
    state->inv.restore(saved);
    state->mountedLampLit=mountedLampLit;
    if(resume)state->dungeon=std::move(resume);
    state->avatar.resetInjuryMotion();state->interrupt();state->open=false;state->falling.clear();
    for(auto& b:state->bolts)state->target->miss(b.ticket);
    state->bolts.clear();state->target->restart();state->counterWeapon.clear();
    state->sounds.clear();state->exertionDelay=0;
    state->metabolic=0;state->walked=0;
    for(const auto& [id,item]:state->inv.items())
        if(item.location.place==Place::Ground)state->falling[id]=0;
}
bool ControlsScene::backpackOpen()const{return state->open;}
Vec3 ControlsScene::slotPosition(int i)const{return state->cell(i);}
Vec3 ControlsScene::dollPosition(BodyPart part)const{return state->armourSpot(static_cast<int>(part));}
Vec3 ControlsScene::dollHolsterPosition(int h)const{return state->rack(h);}
Vec3 ControlsScene::hipPosition(int h)const{return state->hip(h);}
Vec3 ControlsScene::lanternHookPosition()const{return state->lanternHook().p;}
Vec3 ControlsScene::shoulderPosition(int h)const{return state->shoulder(h);}
int ControlsScene::targetGuard()const{return state->target->guard();}
std::optional<Vec3> ControlsScene::chestLatch()const{
    if(inDungeon() && state->dungeon->art.chest)return state->dungeon->art.chest->latch;
    return {};
}
bool ControlsScene::residentPresent()const{return state->hasTarget();}
int ControlsScene::residentInjury()const{return state->residentStage();}
Vec3 ControlsScene::residentCenter()const{return state->targetCenter();}
int ControlsScene::targetHealth()const{return state->target->health();}
} // namespace vesper::vr
