#include "retro_vfx.hpp"
#include "redesigned_sfx.hpp"
#include "pistol_chambers.hpp"
#include "controls_scene.hpp"
#include "combat_fx.hpp"
#include "combat_cadence.hpp"
#include "melee_cue.hpp"
#include "dungeon_layout.hpp"
#include "dungeon_run.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <set>

namespace {
using namespace vesper;
using namespace vesper::vr;
using iron::Vec3;
using hands::Pose;
constexpr float interval=.05f;

void require(bool condition,const std::string& reason) {
    if(!condition)throw std::runtime_error(reason);
}
bool near(Vec3 a,Vec3 b) {return iron::length(a-b)<.0005f;}
struct Walkthrough {
    ControlsScene scene;
    std::filesystem::path root;
    std::map<std::string,int> cues;
    Pose head{{0,1.66f,0},{}};
    std::array<hands::Input,2> inputs{};
    std::array<Vec3,2> offsets{{{-.27f,-.37f,-.33f},{.28f,-.32f,-.40f}}};

    explicit Walkthrough(const char* path):scene(path),root(path) {
        inputs[0].grip=Pose{}; inputs[1].grip=Pose{};
    }
    void tick(int frames=1) {
        for(int i=0;i<2;++i)inputs[i].grip->p=head.p+offsets[i];
        while(frames-->0){
            scene.frame(interval,head,inputs,false);
            for(const auto& e:scene.takeSounds()){
                require(std::filesystem::is_regular_file(root/e.path),"Missing scene audio "+e.path);
                require(std::isfinite(e.position.x+e.position.y+e.position.z) && e.gain>0,"Invalid emitter");
                ++cues[e.path];
            }
            require(scene.takeSounds().empty(),"A sound was delivered twice");
        }
    }
    void handWorld(int h,Vec3 world,bool down) {
        const auto eye=scene.worldView(head);
        const auto toStage=hands::inverse(eye.q); // stage head orientation is identity
        offsets[h]=iron::rotate(toStage,world-eye.p);
        inputs[h].squeeze=down;tick();
    }
    const LightPoint* lamp(LampKind k) const {
        const auto l=scene.lighting();
        require(l!=nullptr,"missing light snapshot");
        for(unsigned i=0;i<l->count;++i)
            if(l->points[i].handKind==static_cast<int>(k))return &l->points[i];
        return nullptr;
    }
    void checkEmitter(int h,LampKind k) const {
        const auto* beam=lamp(k);
        if(!beam)throw std::runtime_error("Missing hand "+std::to_string(h)+" lamp in chamber "+
            std::to_string(scene.chamber())+" at health "+scene.checkpoint().at("champion").at("health").at("current").dump());
        auto pose=scene.worldView(*inputs[h].grip);
        require(near(beam->direction,iron::rotate(pose.q,{0,0,-1})),"hand and eyes disagree on chamber yaw");
        require(iron::length(beam->position-pose.p)<.17f,"lamp diverged from physical hand");
        const auto eye=scene.worldView(head);
        require(near(pose.p-eye.p,iron::rotate(eye.q,offsets[h])),"tracking scale or hand translation changed");
    }
    void closeHandleWith(int hand,Vec3 handle) {
        handWorld(hand,handle,true);
        handWorld(hand,scene.shoulderPosition(hand),false);
        require(!scene.backpackOpen(),"bag did not stow");
    }
    void lampGestures() {
        checkEmitter(0,LampKind::WatchBeam);
        inputs[0].trigger=1;tick();require(!lamp(LampKind::WatchBeam),"lantern toggle off");
        tick(4);require(!lamp(LampKind::WatchBeam),"held trigger restarted lantern");
        inputs[0].trigger=0;tick();inputs[0].trigger=1;tick();
        checkEmitter(0,LampKind::WatchBeam);inputs[0].trigger=0;tick();
        handWorld(1,scene.shoulderPosition(1),true);
        auto eye=scene.worldView(head);
        const auto handle=hands::apply(eye,{.20f,-.10f,-.57f});
        handWorld(1,handle,true);handWorld(1,handle,false);
        require(scene.backpackOpen(),"shoulder did not open pack");
        handWorld(1,scene.slotPosition(0),true);
        handWorld(1,hands::apply(eye,{0,-.26f,-.18f}),false); // latch phial to grip
        checkEmitter(1,LampKind::BlueSalt);checkEmitter(0,LampKind::WatchBeam);
        handWorld(0,scene.shoulderPosition(0),true);inputs[0].squeeze=0;tick();
        require(!lamp(LampKind::WatchBeam),"stashed oil lantern still shines");
        closeHandleWith(0,handle);
        handWorld(1,hands::apply(eye,{.27f,-.36f,-.44f}),false);inputs[1].trigger=1;tick();
        require(!lamp(LampKind::BlueSalt),"phial did not latch and toggle");
        inputs[1].trigger=0;tick();inputs[1].trigger=1;tick();inputs[1].trigger=0;tick();
        checkEmitter(1,LampKind::BlueSalt);
        for(const char* id:{"lamp_watch_off","lamp_watch_on","pack_open","pack_close","stash_pocket","item_glass_phial_pickup"})
            require(cues[sfx::foley(id)]==1,std::string("Unexpected cue count for ")+id);
        for(const char* id:{"salt_off","salt_on"})
            require(cues["audio/foley/"+std::string(id)+".wav"]==1,std::string("Unexpected cue count for ")+id);
    }
    void climbRoute(const dungeon::DungeonLayout& plan,float width,float depth,float& highest,bool inspectLamp=true) {
        const auto& room=plan.room();
        const int chamber=room.index;
        auto points=scene.physicalRoute();
        if(room.needles){
            const auto& n=*room.needles;
            const auto safe=n.center+n.across()*n.safeOffset;
            const auto station=points.front()+plan.galleryStageDelta(safe-room.path.front());
            size_t slot=1;float closest=std::numeric_limits<float>::max();
            for(size_t i=1;i<points.size();++i){
                const auto delta=points[i]-points[i-1];const float length2=iron::dot(delta,delta);
                if(length2<1e-8f)continue;
                const float t=std::clamp(iron::dot(station-points[i-1],delta)/length2,0.f,1.f);
                const float distance=length(points[i-1]+delta*t-station);
                if(distance<closest){closest=distance;slot=i;}
            }
            points.insert(points.begin()+slot,station);
        }
        require(points.size()>=2,"no walking route");
        size_t deckStop=points.size();
        if(chamber==8){
            const auto* cage=plan.carrier();
            require(cage!=nullptr,"pump room lacks carrier geometry");
            const auto target=plan.stagePath(chamber).front()+
                plan.galleryStageDelta(cage->center-room.path.front());
            float best=std::numeric_limits<float>::max();
            Vec3 stagePoint{};
            for(size_t i=1;i<points.size();++i){
                auto delta=points[i]-points[i-1];delta.y=0;
                auto offset=target-points[i-1];offset.y=0;
                const float length2=iron::dot(delta,delta);
                if(length2<1e-10f)continue;
                const float t=std::clamp(iron::dot(offset,delta)/length2,0.f,1.f);
                const float distance=length(offset-delta*t);
                if(distance<best){best=distance;deckStop=i;stagePoint=points[i-1]+(points[i]-points[i-1])*t;}
            }
            require(deckStop<points.size() && best<.001f,"route misses pump deck centre");
            points.insert(points.begin()+deckStop,stagePoint);
        }
        for(size_t i=0;i<points.size();++i){
            auto dest=points[i];
            require(std::abs(dest.x)<width*.5f && std::abs(dest.z)<depth*.5f,"route outside measured playspace");
            dest.y=1.66f;
            auto from=head.p;
            // A scaled chart can map a short tracked step across the whole
            // ladder interaction zone. Sample its approach finely enough to
            // stop and climb before taking the remaining physical steps.
            const float stride=room.obstacle.kind==dungeon::BodyMove::Ladder?.01f:.09f;
            int steps=std::max(1,int(std::ceil(iron::length(dest-from)/stride)));
            for(int k=1;k<=steps;++k) {
                head.p=k==steps?dest:from+(dest-from)*(float(k)/steps);
                const auto& obstacle=room.obstacle;
                const auto eye=scene.worldView(head);
                if(obstacle.kind!=dungeon::BodyMove::Walk && std::abs(obstacle.side(eye.p))<.34f){
                    if(obstacle.kind==dungeon::BodyMove::Hop){tick();head.p.y+=.12f;}
                    if(obstacle.kind==dungeon::BodyMove::Ladder){
                        const auto rest=offsets[0];
                        for(int stroke=0;stroke<6;++stroke){
                            const auto lift=scene.checkpoint()["dungeon"]["obstacle"]["lift"].get<float>();
                            if(lift>=obstacle.rise-.001f)break;
                            const auto rung=obstacle.rung(int(std::round((1.2f+lift-.30f)/.27f)));
                            handWorld(0,rung,false);handWorld(0,rung,true);
                            for(int pull=0;pull<6;++pull){offsets[0].y-=.047f;tick();}
                            inputs[0].squeeze=0;tick();
                        }
                        offsets[0]=rest;
                    }
                }
                tick();
                if(scene.chamber()!=chamber || scene.dungeonComplete())return;
                highest=std::max(highest,scene.worldView(head).p.y-head.p.y);
            }
            if(i==deckStop) {
                const auto low=scene.worldView(head);
                tick(85); // the rider's measured stage pose stays fixed during the lift
                require(scene.worldView(head).p.y-low.p.y>.8f,"pump cage did not carry the tracked view");
            } else tick();
            if(scene.chamber()!=chamber || scene.dungeonComplete())return;
            if(inspectLamp)checkEmitter(1,LampKind::BlueSalt);
        }
    }
};
void serviceRooms(const char* root){
    using Layout=dungeon::DungeonLayout;
    std::set<dungeon::Service> found;
    for(int slot=2;slot<5;++slot){
        const auto id=Layout::annex(0,slot);
        Layout layout(137,{2,1.5f});layout.enter(id);
        auto art=buildDungeonArt(layout.room());
        require(art.chest && art.service && layout.room().walkable(art.service->foot+art.service->inward*.30f),
            "unreachable service alcove or missing vault chest");
        const auto site=*art.service;found.insert(site.kind);
        Walkthrough w(root);w.scene.startDungeon(137,2,1.5f,id);
        auto doc=w.scene.checkpoint();
        doc["champion"]["food"]=500;doc["champion"]["water"]=500;
        const auto key=site.kind==dungeon::Service::Smithy?"sainted_sabre":"candle_novice/arms";
        for(auto& row:doc.at("items")){
            if(row["key"]=="pilgrim_lantern"){row["place"]="lantern_hook";row["slot"]=0;}
            if(site.kind!=dungeon::Service::Dining && row["key"]==key){
                row["place"]="hand";row["slot"]=1;row["durability"]=21;
            }
        }
        w.scene.restore(doc);w.tick(2);
        if(site.kind==dungeon::Service::Dining){
            for(int serving=0;serving<2;++serving){
                const auto at=site.serving(serving==1);
                w.handWorld(0,at,false);w.handWorld(0,at,true);w.handWorld(0,at,false);
                w.scene.restore(w.scene.checkpoint());w.tick(2);
                w.handWorld(0,at,true);w.handWorld(0,at,false);
            }
            const auto after=w.scene.checkpoint();
            require(after["champion"]["food"]==650 && after["champion"]["water"]==660 &&
                after["dungeon"]["servedMeals"]==Json::array({Json::array({id,3})}),"table servings respawned or missed");
        }else{
            w.handWorld(1,site.work(),false);
            w.handWorld(0,site.tool(),false);w.handWorld(0,site.tool(),true);w.handWorld(0,site.tool(),false);
            const auto after=w.scene.checkpoint();
            const auto& items=after.at("items");
            require(std::any_of(items.begin(),items.end(),[&](const auto& row){
                return row.at("key")==key && row.at("place")=="hand" && row.value("durability",100)==100;
            }),"station failed to repair the held instance");
        }
    }
    require(found.size()==3,"missing seeded service");
}
void backpackLantern(const char* root){
    Walkthrough w(root);
    w.scene.startDungeon(137,2,1.5f);w.tick(2);
    auto place=[&](){
        const auto doc=w.scene.checkpoint();
        for(const auto& row:doc.at("items"))if(row.at("key")=="pilgrim_lantern")
            return row.at("place").get<std::string>();
        return std::string{};
    };
    auto hook=w.scene.lanternHookPosition();
    w.handWorld(0,hook,true);w.handWorld(0,hook,false);
    const auto* beam=w.lamp(LampKind::WatchBeam);
    require(place()=="lantern_hook" && beam && iron::length(beam->position-hook)<.10f,"worn lantern hook or beam");
    w.handWorld(1,w.scene.shoulderPosition(1),true);
    auto handle=hands::apply(w.scene.worldView(w.head),{.22f,-.1f,-.55f});
    w.handWorld(1,handle,true);w.handWorld(1,handle,false);
    auto forwardHook=w.scene.lanternHookPosition();
    beam=w.lamp(LampKind::WatchBeam);
    require(w.scene.backpackOpen() && iron::length(hook-forwardHook)>.3f && beam &&
            iron::length(beam->position-forwardHook)<.10f,"lamp did not travel with the pack");
    w.handWorld(0,forwardHook,true);w.handWorld(0,forwardHook,false);
    require(place()=="hand","open sack draw failed");
    w.inputs[0].trigger=1;w.tick();w.inputs[0].trigger=0;w.tick();
    require(!w.lamp(LampKind::WatchBeam),"drawn watch lamp switch failed");
    w.handWorld(0,forwardHook,true);w.handWorld(0,forwardHook,false);
    auto saved=w.scene.checkpoint();w.scene.restore(saved);w.tick(2);
    require(place()=="lantern_hook" && !w.lamp(LampKind::WatchBeam),"checkpoint lost unlit mounted lantern");
    hook=w.scene.lanternHookPosition();
    w.handWorld(1,hook,true);w.handWorld(1,hook,false);
    require(place()=="hand" && !w.lamp(LampKind::WatchBeam),"worn draw reset lantern switch");
}
void continuousThreshold(const char* root){
    using Layout=dungeon::DungeonLayout;
    Layout layout(137,{2,1.5f});
    Walkthrough w(root);
    w.scene.startDungeon(137,2,1.5f,0);
    w.head.p=w.scene.physicalRoute().front();
    w.head.p.y=1.66f;
    // Keep looking away from the path during and after crossing.
    w.head.q=iron::angles(iron::pi);
    w.tick(2);
    const auto oldYaw=layout.yaw();
    const auto outward=layout.room().exit.forward;
    const auto next=layout.nextRoom(0);
    Layout destination=layout;
    destination.enter(next);
    const auto& receiving=destination.room();
    const dungeon::Gate* gate=&receiving.entry;
    if(receiving.exit.destination==0)gate=&receiving.exit;
    else if(receiving.branch && receiving.branch->destination==0)gate=&*receiving.branch;
    else if(receiving.crossroad && receiving.crossroad->destination==0)gate=&*receiving.crossroad;
    const auto inward=gate->forward*(gate==&receiving.entry?1.f:-1.f);
    const float initialYaw=oldYaw+std::atan2(inward.x,inward.z)-std::atan2(outward.x,outward.z);
    float height=0;
    w.climbRoute(layout,2,1.5f,height,false);
    require(w.scene.chamber()==next,"crossing depended on gaze heading");
    auto forward=iron::rotate(w.scene.worldView(w.head).q,{0,0,-1});
    auto expected=iron::rotate(iron::angles(initialYaw),iron::rotate(w.head.q,{0,0,-1}));
    require(iron::dot(forward,expected)>.999f,"arrival view disagrees with receiving portal vista");
    const auto seconds=w.scene.checkpoint().at("dungeon").at("seconds").get<float>();
    w.tick(24);
    const auto stopped=iron::rotate(w.scene.worldView(w.head).q,{0,0,-1});
    require(iron::dot(forward,stopped)>.99999f,"portal yaw moved while standing still");
    require(w.scene.checkpoint().at("dungeon").at("seconds").get<float>()>seconds,
            "dungeon time stopped after crossing with averted gaze");
    require(w.scene.architecture() && !w.scene.architecture()->empty() && w.scene.lighting(),
            "crossing hid the destination scene");
    const auto path=w.scene.physicalRoute();
    const auto direction=iron::unit(path[1]-path[0]);
    for(int i=0;i<24;++i){w.head.p=w.head.p+direction*.015f;w.tick();}
    require(w.scene.chamber()==next,"settling walk left the receiving room");
    forward=iron::rotate(w.scene.worldView(w.head).q,{0,0,-1});
    expected=iron::rotate(iron::angles(destination.yaw()),iron::rotate(w.head.q,{0,0,-1}));
    require(iron::dot(forward,expected)>.999f,"portal yaw failed to settle");
}
void incenseLantern(const char* root){
    for(int start:{0,dungeon::DungeonLayout::roomId(0,9)}){
        dungeon::DungeonLayout map(137,{2,1.5f});map.enter(start);
        Walkthrough crossing(root);
        crossing.scene.startDungeon(137,2,1.5f,start,LampKind::Tallow);
        crossing.head.p=crossing.scene.physicalRoute().front();crossing.head.p.y=1.66f;
        crossing.tick(2);crossing.checkEmitter(0,LampKind::Tallow);
        float height=0;crossing.climbRoute(map,2,1.5f,height,false);
        require(crossing.scene.chamber()==map.nextRoom(start),"incense fixture failed to cross the forward gate");
        crossing.checkEmitter(0,start==0?LampKind::Tallow:LampKind::WatchBeam);
    }
    for(bool hooked:{false,true}){
        Walkthrough w(root);
        w.scene.startDungeon(137,2,1.5f);w.tick(2);
        auto loadout=w.scene.checkpoint();
        for(auto& item:loadout["items"]){
            if(item["key"]=="incense_cone"){item["place"]="hand";item["slot"]=1;}
            if(hooked && item["key"]=="pilgrim_lantern"){item["place"]="lantern_hook";item["slot"]=0;}
        }
        // Legacy lamps have no fuel field. A cone held alone emits no tallow light.
        w.scene.restore(loadout);w.tick(2);
        require(w.lamp(LampKind::WatchBeam) && !w.lamp(LampKind::Tallow),"legacy lantern or loose cone light");
        auto smoke=[&]{
            std::vector<Vec3> points;
            for(auto& v:w.scene.batches()[flatBatch])if(v.textured==3 && v.color.x==.44f && v.color.y==.35f)
                points.push_back(v.position);
            return points;
        };
        require(smoke().empty(),"loose cone emitted an exit trail");
        const auto lamp=w.lamp(LampKind::WatchBeam)->position;
        if(hooked){
            // A clipped lantern leaves ordinary over-shoulder stashing available.
            w.inputs[1].squeeze=1;w.tick();
            w.handWorld(1,w.scene.shoulderPosition(0),true);
            auto packed=w.scene.checkpoint();
            for(const auto& item:packed.at("items"))if(item.at("key")=="incense_cone")
                require(item.at("place")=="pack","clipped lantern intercepted ordinary cone stashing");
            w.inputs[1].squeeze=0;w.offsets[1]={.20f,-.26f,-.29f};
            w.scene.restore(loadout);w.tick(2);
            w.inputs[1].squeeze=1;w.tick();
            w.handWorld(1,lamp+Vec3{0,.03f,0},true);
            w.handWorld(1,lamp+Vec3{0,.03f,0},false);
        }else{
            w.handWorld(1,lamp+Vec3{0,.03f,0},false);
            w.inputs[1].trigger=1;w.tick();w.inputs[1].trigger=0;w.tick();
        }
        require(w.lamp(LampKind::Tallow) && !w.lamp(LampKind::WatchBeam),"seated cone did not warm lantern light");
        auto charged=w.scene.checkpoint();bool found=false;
        for(auto& item:charged["items"]){
            require(item["key"]!="incense_cone","loaded cone stayed in the inventory");
            if(item["key"]=="pilgrim_lantern")found=item.value("incensed",false);
        }
        require(found,"incense did not stay with its lantern");
        w.scene.restore(charged);w.tick(2);
        require(w.lamp(LampKind::Tallow),"save/restore lost loaded lamp");
        if(hooked){require(smoke().empty(),"hooked lamp emitted a guiding trail");continue;}
        const auto points=smoke();
        require(points.size()==84,"held incense smoke missing");
        dungeon::DungeonLayout layout(137,{2,1.5f});
        Vec3 exit=layout.room().exit.center-points.front();exit.y=0;
        require(iron::dot(points.back()-points.front(),iron::unit(exit))>.24f,"incense trail did not drift toward the exit");
        w.inputs[0].trigger=1;w.tick();w.inputs[0].trigger=0;w.tick();
        require(!w.lamp(LampKind::Tallow) && smoke().empty(),"shuttered lantern still emitted smoke");
        w.inputs[0].trigger=1;w.tick();w.inputs[0].trigger=0;w.tick();
        w.scene.frame(interval,w.head,w.inputs,true);w.tick();
        auto select=[&](int row){
            w.inputs[1].aim=Pose{w.head.p+Vec3{0,.126f-.05f*row,0},{}};
            w.inputs[1].trigger=0;w.tick();w.inputs[1].trigger=1;w.tick();
        };
        select(1);select(1);w.tick();
        require(w.scene.chamber()==3 && w.lamp(LampKind::WatchBeam) && !w.lamp(LampKind::Tallow) && smoke().empty(),
                "incense survived leaving its floor");
    }
}
void defeatAndReturn(const char* root) {
    Walkthrough w(root);
    w.scene.startDungeon(72391,2.8f,2.15f,1,std::nullopt);
    auto route=w.scene.physicalRoute();
    w.head.p=route.front();w.head.p.y=1.66f;w.tick(2);
    w.handWorld(1,w.scene.hipPosition(1),true);
    w.inputs[1].squeeze=0;w.offsets[1]={.20f,-.26f,-.29f};w.tick();
    // Walk into the resident's bay and aim at its actual animated, rendered hull.
    for(size_t i=1;i<route.size();++i) {
        auto dest=route[i];
        if(i==route.size()-1)dest=route[i-1]+(dest-route[i-1])*.42f;
        dest.y=1.66f;
        auto from=w.head.p;
        const int count=std::max(1,int(std::ceil(iron::length(dest-from)/.10f)));
        for(int j=1;j<=count;++j){w.head.p=from+(dest-from)*(float(j)/count);w.tick();}
        w.tick();
    }

    // Park the lamp so the free hand can take the subsequent cartridges.
    auto hook=w.scene.lanternHookPosition();
    w.handWorld(0,hook,true);w.handWorld(0,hook,false);
    const auto beforeItems=w.scene.checkpoint().at("items").size();
    const int before=w.scene.targetHealth();
    bool checkedInjury=false;
    for(int shot=0;shot<35 && w.scene.targetHealth()>0;++shot) {
        const auto aim=w.scene.residentCenter();
        const auto eye=w.scene.worldView(w.head);
        w.offsets[1]={.12f,-.45f,-.09f};
        const auto grip=eye.p+iron::rotate(eye.q,w.offsets[1]);
        const auto direction=iron::unit(aim-grip);
        auto rotation=hands::align({0,0,-1},direction);
        const auto barrelOffset=iron::rotate(rotation,{0,.074f,0});
        rotation=hands::align({0,0,-1},iron::unit(aim-grip-barrelOffset));
        w.inputs[1].grip->q=iron::compose(hands::inverse(eye.q),rotation);
        w.inputs[1].trigger=0;w.tick(12);
        if(shot){
            const auto q=w.inputs[1].grip->q;
            const auto breech=w.offsets[1]+rotate(q,{0,.058f,-.0625f});
            const auto cylinder=breech+rotate(q,{.063175f,0,0});
            if(shot%6==0){
                w.offsets[0]=breech;w.tick();w.inputs[0].trigger=1;w.tick();
                w.offsets[0]=breech+rotate(q,{.085f,0,0});w.tick();w.inputs[0].trigger=0;w.tick(6);
                for(int round=0;round<6;++round){
                    const auto saved=w.scene.checkpoint();
                    int index=0;bool ahead=false;for(const auto& item:saved.at("items"))if(item.at("key")=="baroness_glass"){
                        index=item.value("cylinderIndex",0);ahead=item.value("headAhead",false);
                    }
                    const int slot=pistol::loadSlot(index,ahead,round,6);
                    const auto mouth=pistol::rearOffset(float(index),slot,6,.016f);
                    w.handWorld(0,w.scene.shoulderPosition(0),false);
                    w.inputs[0].trigger=1;w.tick();w.offsets[0]=cylinder+rotate(q,mouth);w.tick();
                    w.inputs[0].trigger=0;w.tick();
                }
                w.offsets[0]=cylinder;w.inputs[0].trigger=1;w.tick();
                w.offsets[0]=cylinder+rotate(q,{-.085f,0,0});w.tick();w.inputs[0].trigger=0;w.tick(6);
            }
            w.offsets[0]=breech;w.tick();
            w.offsets[0]=breech+rotate(w.inputs[1].grip->q,{0,0,.10f});w.tick();
        }
        w.inputs[1].trigger=1;w.tick();w.inputs[1].trigger=0;w.tick(19);
        if(!checkedInjury && w.scene.residentInjury()>0 && w.scene.targetHealth()>0){
            const int hp=w.scene.targetHealth(),stage=w.scene.residentInjury();
            const auto wound=w.scene.checkpoint();
            Walkthrough resumed(root);resumed.head=w.head;
            resumed.scene.startDungeon(72391,2.8f,2.15f,1);resumed.scene.restore(wound);resumed.tick(2);
            require(resumed.scene.targetHealth()==hp && resumed.scene.residentInjury()==stage,"Wounded resident lost injury on resume");
            checkedInjury=true;
        }
    }
    require(checkedInjury,"no living injury persisted");
    require(before>0 && w.scene.targetHealth()==0,"tracked shots failed to clear the resident");
    require(w.cues[sfx::combat("pistol_fire")]>0,"Tracked weapon emitted no shot");
    require(w.cues[sfx::enemy("enemy_defeat_collapse")]==1,"Expected one positioned death cue");
    auto save=w.scene.checkpoint();
    require(save.at("items").size()==beforeItems+1,"missing resident drop");
    require(save.at("dungeon").at("cleared")==Json::array({1}),"resident clearance was not recorded");
    w.scene.restore(save);w.tick(2);
    require(w.scene.checkpoint().at("items").size()==save.at("items").size(),"corpse duplicated loot");
    require(w.scene.targetHealth()==0 && w.scene.residentInjury()==4,"defeated resident revived on restore");
    require(save.at("dungeon").at("wounds").at(0).contains("detached"),"missing severed part in corpse record");
    auto old=save;old.at("dungeon").erase("wounds");w.scene.restore(old);w.tick();
    require(w.scene.residentInjury()==4,"legacy clearance did not restore a corpse");
    require(w.scene.checkpoint().at("dungeon").at("cleared")==Json::array({1}),"clearance changed on resume");
}
void protectedArrival(const char* root){
    {
        constexpr int deep=dungeon::DungeonLayout::passage(0,23);
        Walkthrough walker(root);
        walker.scene.startDungeon(137,1,.8f,deep);walker.tick();
        walker.scene.resizeDungeon(4,4);walker.tick();
        const auto chart=walker.scene.checkpoint();
        require(chart.at("dungeon").at("explored")==Json::array({deep}),"Map lost charted wing on bounds change");
        walker.scene.restore(chart);walker.tick();
        require(walker.scene.checkpoint().at("dungeon").at("explored")==Json::array({deep}),"Saved wing vanished on map");
        auto old=chart;old.at("dungeon").erase("explored");walker.scene.restore(old);walker.tick();
        require(walker.scene.checkpoint().at("dungeon").at("explored")==Json::array({deep}),"Legacy map missing current wing");
    }
    Walkthrough w(root);w.scene.startDungeon(137,5.f,5.f,1);
    w.head.p={0,1.66f,0};w.tick();
    auto eye=w.scene.worldView(w.head);
    auto centre=w.scene.residentCenter();
    require(w.scene.residentPresent() && std::hypot(eye.p.x-centre.x,eye.p.z-centre.z)>=2.149f,"resident overlaps initial tracked pose");
    auto save=w.scene.checkpoint();
    save["dungeon"]["wounds"]=Json::array({{{"room",1},{"hp",12},{"x",eye.p.x},{"z",eye.p.z},{"yaw",0}}});
    w.scene.restore(save);w.tick();centre=w.scene.residentCenter();
    require(w.scene.targetHealth()==12 && w.scene.residentPresent() && std::hypot(eye.p.x-centre.x,eye.p.z-centre.z)>=2.149f,"unsafe resident checkpoint restored over player");
    Walkthrough narrow(root);narrow.scene.startDungeon(137,.8f,.8f,1);narrow.tick(2);
    auto gap=[&](){
        const auto delta=narrow.scene.residentCenter()-narrow.scene.worldView(narrow.head).p;
        return std::hypot(delta.x,delta.z);
    };
    require(narrow.scene.residentPresent() && gap()>=2.149f,"missing safe approach on compact floor");
    const auto initial=narrow.scene.residentCenter();
    const auto health=narrow.scene.checkpoint().at("champion").at("health").at("current");
    narrow.tick(100);
    require(iron::length(narrow.scene.residentCenter()-initial)<.001f &&
        narrow.scene.checkpoint().at("champion").at("health").at("current")==health,
        "stationary arrival provoked an attack");
}
void mimicIncense(const char* root){
    const int id=dungeon::DungeonLayout::roomId(0,14);
    Walkthrough w(root);w.scene.startDungeon(139,2,1.5f,id);w.tick();
    DungeonRun room(root,139,2,1.5f,id,false);ControlsArt assets(root);room.refresh(assets);
    const auto mount=*buildDungeonArt(room.layout.room()).chest;
    auto save=w.scene.checkpoint();
    for(auto& item:save["items"])if(item["key"]=="pilgrim_lantern")item["incensed"]=false;
    w.scene.restore(save);w.tick();
    const auto lampPosition=mount.latch+mount.inward*.35f-Vec3{0,.115f,0};
    auto eyes=[&]{const auto& mesh=w.scene.batches()[flatBatch];return std::count_if(mesh.begin(),mesh.end(),[](const auto& v){return v.textured==3 && v.color.x==1.f && v.color.y==.12f && v.color.z==.035f;});};
    w.handWorld(0,lampPosition,false);w.tick(2);
    require(eyes()==0,"ordinary lantern revealed mimic eyes");
    save=w.scene.checkpoint();for(auto& item:save["items"])if(item["key"]=="pilgrim_lantern")item["incensed"]=true;
    w.scene.restore(save);w.tick(3);w.handWorld(0,lampPosition,false);w.tick(2);
    require(eyes()>0,"burning incensed lantern did not reveal mimic eyes");
    require(!w.scene.checkpoint().at("dungeon").contains("mimics"),"incense awakened or damaged mimic");
}
void mimicChests(const char* root){
    const int id=dungeon::DungeonLayout::roomId(0,14);
    for(const auto [seed,second]:{std::pair{139u,false},std::pair{142u,true}}){
        require(mimicRoll(seed,id,second),"mimic test seed lost selected slot");
        Walkthrough w(root);w.scene.startDungeon(seed,2,1.5f,id);w.tick();
        DungeonRun room(root,seed,2,1.5f,id,false);ControlsArt assets(root);room.refresh(assets);
        const auto fixture=buildDungeonArt(room.layout.room());
        require(fixture.chest && fixture.secondChest,"mimic test requires two chests");
        auto save=w.scene.checkpoint();const auto count=save.at("items").size();
        const auto mount=second?*fixture.secondChest:*fixture.chest;
        w.handWorld(1,mount.latch,false);w.handWorld(1,mount.latch,true);w.tick(2);
        const auto queued=w.scene.checkpoint();const int key=MimicState::key(id,second);
        require(queued.at("dungeon").at("mimics").at("awakened")==Json::array({key}),"selected chest failed to awaken mimic");
        require(queued.at("items").size()==count,"mimic dispensed before defeat");
        w.scene.restore(queued);w.tick(2);
        const auto resumed=w.scene.checkpoint();
        require(resumed.at("dungeon").at("mimics").at("awakened")==Json::array({key}),"queued mimic lost on restore");
        require(resumed.at("items").size()==count,"queued mimic duplicated reward on restore");
        auto cleared=resumed;cleared["dungeon"]["cleared"]={id,DungeonRun::secondResidentBase+id};
        w.scene.restore(cleared);w.tick(3);
        require(w.scene.residentPresent(),"queued mimic did not become active after resident defeat");
        const auto active=w.scene.checkpoint();
        require(active.at("dungeon").at("mimics").at("health").get<std::map<int,int>>().contains(key),"active mimic health not persisted");
        const auto hp=active.at("dungeon").at("mimics").at("health").get<std::map<int,int>>().at(key);
        w.scene.restore(active);w.tick(3);
        require(w.scene.checkpoint().at("dungeon").at("mimics").at("health").get<std::map<int,int>>().at(key)==hp,"active mimic health changed on restore");


    }
}
void pairedDispensary(const char* root){
    using Layout=dungeon::DungeonLayout;
    const int id=Layout::roomId(0,14),second=DungeonRun::secondResidentBase+id;
    ControlsArt assets(root);DungeonRun room(root,137,2,1.5f,id,false);
    room.refresh(assets);
    auto head=room.layout.room().entry.center+Vec3{0,1.65f,0};
    room.separateArrival(head,{});room.placePartner(head);
    require(room.enemyPresent() && room.partner && iron::length(*room.partner-room.denizen)>1.2f,
            "paired sentries share an arrival or patrol position");
    Walkthrough w(root);w.scene.startDungeon(137,2,1.5f,id);w.tick();
    auto save=w.scene.checkpoint();auto& run=save["dungeon"];
    run["cleared"]={id};
    run["wounds"]=Json::array({{{"room",id},{"hp",0},{"x",room.denizen.x},{"z",room.denizen.z},{"yaw",0}},
                               {{"room",second},{"hp",7},{"x",room.partner->x},{"z",room.partner->z},{"yaw",0}}});
    w.scene.restore(save);w.tick();
    require(w.scene.residentPresent() && w.scene.targetHealth()==7,"partner wound did not survive primary sentry death");
    const auto fixture=buildDungeonArt(room.layout.room());
    require(fixture.chest && fixture.secondChest && iron::length(fixture.chest->latch-fixture.secondChest->latch)>2.f,
            "missing paired dispensary loot cabinets");
    const auto count=w.scene.checkpoint()["items"].size();
    for(const auto& chest:{*fixture.chest,*fixture.secondChest}){
        w.handWorld(1,chest.latch,false);w.handWorld(1,chest.latch,true);
    }
    auto opened=w.scene.checkpoint();
    require(opened["items"].size()>=count+2 && opened["items"].size()<=count+4 && opened["dungeon"]["openedChests"]==Json::array({id}) &&
            opened["dungeon"]["openedSecondChests"]==Json::array({id}),"second latch shares primary loot state");
    w.scene.restore(opened);w.tick();
    w.handWorld(1,fixture.secondChest->latch,false);w.handWorld(1,fixture.secondChest->latch,true);
    require(w.scene.checkpoint()["items"].size()==opened["items"].size(),"second cabinet rerolled on restore");
}
void queuedDispensary(const char* root){
    using Layout=dungeon::DungeonLayout;
    const int id=Layout::roomId(0,14),second=DungeonRun::secondResidentBase+id;
    Walkthrough w(root);w.scene.startDungeon(137,2.8f,2.15f,id);
    const auto path=w.scene.physicalRoute();
    w.head.p=path.front();w.head.p.y=1.66f;w.tick(2);
    auto save=w.scene.checkpoint();
    // Give the two residents different health signatures, then record each
    // actual tell from the native sound event stream with its current owner.
    save["dungeon"]["wounds"]=Json::array({
        {{"room",id},{"species",0},{"hp",25},{"x",1},{"z",-2},{"yaw",0}},
        {{"room",second},{"species",0},{"hp",23},{"x",-1},{"z",-2},{"yaw",0}}});
    w.scene.restore(save);w.tick();
    const auto tell=sfx::combat("cue_dodge_tell");
    std::vector<int> order;std::vector<double> tellTimes;
    auto listen=[&]{
        const int before=w.cues[tell];w.tick();
        if(w.cues[tell]>before){
            order.push_back(w.scene.targetHealth());
            const double t=w.scene.checkpoint().at("dungeon").at("seconds").get<double>();
            const double phase=std::fmod(t,cadence::beat);
            require(phase<interval+.002 || phase>cadence::beat-.002,"paired attack started away from a beat");
            tellTimes.push_back(t);
        }
    };
    // Walk up to the first patrol and face it. Once a prompt has fired
    // the champion holds position while both attackers take their turns.
    for(int i=0;i<900 && order.size()<3;++i){
        const auto eye=w.scene.worldView(w.head).p;
        const auto foe=w.scene.residentCenter();
        const auto direction=iron::unit(Vec3{foe.x-eye.x,0,foe.z-eye.z},{});
        if(order.empty() && std::hypot(eye.x-foe.x,eye.z-foe.z)>.98f){
            const auto x=w.scene.worldView(Pose{w.head.p+Vec3{1,0,0},{}}).p-eye;
            const auto z=w.scene.worldView(Pose{w.head.p+Vec3{0,0,1},{}}).p-eye;
            w.head.p.x+=.045f*dot(direction,x)/dot(x,x);
            w.head.p.z+=.045f*dot(direction,z)/dot(z,z);
        }
        w.head.q=iron::compose(hands::inverse(w.scene.worldView(Pose{}).q),
                               iron::angles(std::atan2(-direction.x,-direction.z)));
        listen();
    }
    require(order.size()>=3 && order[0]!=order[1] && order[0]==order[2],
            "two living residents failed to alternate three attack prompts");
    require(tellTimes[1]-tellTimes[0]>=1.2-interval && tellTimes[2]-tellTimes[1]>=1.2-interval,
            "paired attacks did not leave the minimum response time");
}
void foldedLoot(const char* root){
    using Layout=dungeon::DungeonLayout;
    const int id=Layout::passage(0,5);
    Layout plan(137,{2.f,1.5f});
    Walkthrough w(root);w.scene.startDungeon(137,2,1.5f,id);
    w.head.p=plan.stagePath(id).front();w.head.p.y=1.66f;w.tick(2);
    const auto latch=w.scene.chestLatch().value();
    const auto before=w.scene.checkpoint().at("items").size();
    w.handWorld(1,latch,false);w.handWorld(1,latch,true);w.tick(30);
    auto save=w.scene.checkpoint();
    require(save.at("items").size()>=before+1 && save.at("items").size()<=before+2,"folded aisle chest failed to dispense");
    const auto item=save.at("items").at(before);
    auto xyz=item.at("position").get<std::array<float,3>>();
    const auto lootId=item.at("id").get<uint64_t>();
    require(save.at("dungeon").at("levitatingLoot").get<std::set<uint64_t>>().contains(lootId),"chest reward not marked levitating");
    require(xyz[1]>.9f,"chest reward did not remain above the floor");
    w.tick(60);require(w.scene.checkpoint().at("items").at(before).at("position")==item.at("position"),"levitating reward drifted or fell");
    require(std::abs(xyz[2])<6 && plan.processionalStation(id)>6,"checkpoint failed to store room-relative loot");
    w.scene.restore(save);
    w.scene.resizeDungeon(2.2f,1.6f);
    const auto resized=w.scene.checkpoint().at("items").at(before).at("position").get<std::array<float,3>>();
    require(std::abs(xyz[2]-resized[2])<.0001f,"resized hall moved saved loot into another station");
    w.scene.resizeDungeon(2,1.5f);w.tick(2);
    const auto at=Vec3{xyz[0],xyz[1]+.035f,xyz[2]-plan.processionalStation(id)};
    w.handWorld(1,at,false);w.handWorld(1,at,true);
    const auto picked=w.scene.checkpoint();
    require(picked.at("items").at(before).at("place")=="hand","restored cloister loot was outside its aisle");
    require(!picked.at("dungeon").value("levitatingLoot",std::set<uint64_t>{}).contains(lootId),"pickup retained floating state");
    w.handWorld(1,at,false);w.tick(60);
    require(w.scene.checkpoint().at("items").at(before).at("position").at(1).get<float>()<xyz[1]-.2f,"manually released reward did not fall");
}
void patrolCorners(const char* root){
    using Layout=dungeon::DungeonLayout;
    DungeonRun run(root,137,2.8f,2.6f,1,false);
    for(int id=0;id<Layout::roomIdLimit;++id){
        if(!run.layout.containsRoom(id) || !Layout::residentRoom(id))continue;
        run.layout.enter(id);
        const auto& cell=run.layout.room();
        const auto head=cell.path.front()+Vec3{0,1.6f,0};
        const auto post=cell.path.back();
        if(cell.lineOfSight(post,head) || std::hypot(post.x-head.x,post.z-head.z)<2.15f)continue;
        run.inhabited=true;run.denizen=post;run.separateArrival(head,{});
        run.updateEnemy(.05f,head,{});
        require(near(post,run.denizen),"patrol left the post during stationary arrival");
        bool walkedInCover=false;
        for(int i=0;i<1200;++i){
            const auto from=run.denizen;
            run.updateEnemy(.05f,head,{.25f,0,0});
            require(cell.lineOfSight(from,run.denizen) && cell.walkable(run.denizen),"patrol crossed a wall");
            if(run.reaction.mode==LightBehaviour::Idle && !cell.lineOfSight(from,head) && run.gait>.1f)
                walkedInCover=true;
            if(run.reaction.mode==LightBehaviour::Pursue){
                require(walkedInCover,"resident failed to walk its route before encountering the player");
                return;
            }
        }
        throw std::runtime_error("resident stalled around a generated corner in room "+std::to_string(id));
    }
    throw std::runtime_error("corner patrol fixture found no occluded resident room");
}
void combatSpacing(const char* root){
    DungeonRun run(root,824,8,8,19,false);
    const auto& room=run.layout.room();
    // Use a clear section of an actual generated room so a volley can be read at range.
    Vec3 start{},end{};
    for(auto a:room.path)for(auto b:room.path)
        if(room.lineOfSight(a,b) && iron::length(b-a)>iron::length(end-start)){start=a;end=b;}
    const auto lane=iron::unit(Vec3{end.x-start.x,0,end.z-start.z});
    require(iron::length(end-start)>3.6f,"spacing fixture has insufficient straight floor");
    const auto player=start+lane*.55f+Vec3{0,1.60f,0};
    auto place=[&](float gap){
        run.inhabited=true;run.awaitingSpawn=false;run.awaitingApproach=false;
        run.attack={};run.reaction={};run.awareness={};
        run.light.ambient={2,2,2};run.light.fogDensity=0;
        run.previousPlayer=player;run.enemyHeight=1.65f;
        run.denizen=room.closest(player+lane*gap);
        run.enemyYaw=std::atan2(-lane.x,-lane.z);
    };
    auto gap=[&](Vec3 head){return std::hypot(run.denizen.x-head.x,run.denizen.z-head.z);};
    place(.96f);
    auto head=player;
    for(int i=0;i<8;++i){
        head=head+lane*.045f;
        run.updateEnemy(.05f,head,{},false,false);
        require(gap(head)>.79f,"resident did not yield to tracked forward movement");
    }
    require(iron::dot(Vec3{std::sin(run.enemyYaw),0,std::cos(run.enemyYaw)},lane)<-.9f,
            "resident turned its back while yielding");
    const auto planted=run.denizen;
    for(int i=0;i<12;++i)run.updateEnemy(.05f,head,{},false,true);
    require(near(run.denizen,planted),"resident moved the directional counter opening away");
    place(.86f);
    run.attack.released=true;run.attack.rest=1.f;
    for(int i=0;i<20;++i)run.updateEnemy(.05f,player,{},false,false);
    require(gap(player)>1.09f,"resident failed to back off between committed strikes");
    run.attack.rest=0;
    for(int i=0;i<36;++i)run.updateEnemy(.05f,player,{},false,false);
    require(gap(player)<1.1f && gap(player)>.72f,"melee resident failed to regain strike range");
    place(1.215f);run.bodyClearance=1.11f;
    for(int i=0;i<10;++i)run.updateEnemy(.05f,player,{},false,false);
    require(gap(player)<1.20f,"large resident stopped outside melee attack range");
    place(.96f);
    for(int i=0;i<80;++i)run.updateEnemy(.05f,player,{},true,false);
    require(gap(player)>1.9f && gap(player)<2.3f,"caster crowded the melee zone");
    place(.70f);
    run.enemyHeight=.4f;run.bodyClearance=1.04f;
    run.light.ambient={};run.light.fogDensity=1.5f;
    run.patrolEntry=room.closest(player);run.patrolPost=run.denizen;
    for(int i=0;i<120;++i)run.updateEnemy(.05f,player,{});
    const auto idlePost=run.denizen;
    for(int i=0;i<80;++i)run.updateEnemy(.05f,player,{});
    require(run.reaction.mode==LightBehaviour::Idle && gap(player)>=run.bodyClearance &&
            near(idlePost,run.denizen),"idle patrol crowded the player or oscillated at the edge of its silhouette");
    bool sidestepped=false;
    for(const auto& wall:room.edges){
        const auto edge=wall.b-wall.a;
        if(iron::length(edge)<.90f)continue;
        const auto inward=iron::unit(Vec3{-edge.z,0,edge.x});
        run.denizen=(wall.a+wall.b)*.5f+inward*.015f;
        if(!room.walkable(run.denizen) || room.lineOfSight(run.denizen,run.denizen-inward*.20f))continue;
        const auto next=run.yieldStep(inward*-1.f,.07f);
        const auto travel=next-run.denizen;
        require(room.lineOfSight(run.denizen,next) && std::abs(iron::dot(travel,iron::unit(edge)))>.04f,
                "resident failed to sidestep a blocked backward step");
        sidestepped=true;break;
    }
    require(sidestepped,"spacing fixture did not exercise a wall");
}
void galleryEncounters(const char* root){
    using Layout=dungeon::DungeonLayout;
    Walkthrough w(root);
    for(const auto [width,depth]:{dungeon::Playspace{1,2},dungeon::Playspace{2,1.5f},
                                 dungeon::Playspace{2.4f,2.4f},dungeon::Playspace{5,5}}){
        Layout layout(137,{width,depth});
        for(int district=0;district<8;++district){
            int previous=0,priorRoom=-1;
            for(int room=Layout::roomId(district,0);room>=0 && Layout::district(room)==district;room=layout.nextRoom(room)){
                const auto [station,total]=layout.floorStation(room);
                if(!Layout::sameHall(priorRoom,room))++previous;
                priorRoom=room;
                require(station==previous && station<=total,"forward threshold numbering skipped a station");
                if(Layout::slot(room)==9)require(station==total,"floor exit has wrong station");
            }
            const int lastPatrol=width==2.f || width==2.4f?7:1;
            for(int n=1;n<=lastPatrol;n+=3){
                const int room=Layout::passage(2*district,n);
                layout.enter(room);
                for(bool returning:{false,true}){
                    w.scene.startDungeon(137,width,depth,room);
                    const auto route=w.scene.physicalRoute();
                    w.head.p=returning?route.back():route.front();
                    w.head.p.y=1.66f;
                    w.scene.frame(0.f,w.head,w.inputs,false);
                    require(w.scene.residentPresent(),"gallery resident missing in room "+std::to_string(room));
                    auto gap=[&](){
                        const auto delta=w.scene.residentCenter()-w.scene.worldView(w.head).p;
                        return std::hypot(delta.x,delta.z);
                    };
                    require(gap()>=2.1499f,"gallery resident inside arrival clearance in "+std::to_string(room));
                    require(layout.room().walkable(w.scene.residentCenter()),"gallery resident outside the walkable room");
                    w.tick(2);
                    require(gap()>=2.149f,"gallery patrol closed on the arrival in "+std::to_string(room)+
                        " at width "+std::to_string(width)+(returning?" returning":" entering")+", gap "+std::to_string(gap()));
                }
            }
        }
    }
}
void deckCargo(const char* root){
    using Layout=dungeon::DungeonLayout;
    for(const int slot:{10,2}){
    Walkthrough w(root);
    const int room=Layout::roomId(0,slot);
    w.scene.startDungeon(137,2.f,1.5f,room);
    const auto route=w.scene.physicalRoute();
    auto stand=[&](float fraction){
        w.head.p=route.front()+(route.back()-route.front())*fraction;
        w.head.p.y=1.66f;w.tick(2);
    };
    stand(.42f);
    const auto eye=w.scene.worldView(w.head);
    auto at=eye.p+Vec3{.06f,-.78f,0};
    w.handWorld(0,at,false);w.handWorld(0,at,true);w.handWorld(0,at,false);w.tick(30);
    auto lampPosition=[&](){
        const auto saved=w.scene.checkpoint();
        for(const auto& item:saved.at("items"))if(item["key"]=="pilgrim_lantern"){
            require(item["place"]=="ground" && saved["dungeon"].contains("deckCargo"),"lantern failed to drop on moving deck");
            const auto v=item.at("position").get<std::array<float,3>>();return Vec3{v[0],v[1],v[2]};
        }
        throw std::runtime_error("missing deck cargo");
    };
    const auto first=lampPosition();
    const float firstEye=w.scene.worldView(w.head).p.y;
    stand(.54f);
    const auto second=lampPosition();
    if(slot==2){
        const float rise=w.scene.worldView(w.head).p.y-firstEye;
        require(std::abs(rise)>.01f && std::abs((second.y-first.y)-rise)<.01f,
                "cargo failed to follow the stair wheel elevation");
    }
    require(iron::length(second-first)>.3f,"loose item did not ride the roller");
    const auto saved=w.scene.checkpoint();
    w.scene.restore(saved);w.tick(2);
    require(near(second,lampPosition()),"checkpoint moved cargo");
    w.handWorld(0,second+Vec3{0,.045f,0},false);
    w.handWorld(0,second+Vec3{0,.045f,0},true);
    require(!w.scene.checkpoint()["dungeon"].contains("deckCargo"),"could not retrieve cargo");
    }
}
void ladderCheckpoint(const char* root){
    using Layout=dungeon::DungeonLayout;
    const int chamber=Layout::roomId(0,12);
    Layout plan(137,{2.f,1.5f});plan.enter(chamber);
    const auto obstacle=plan.room().obstacle;
    require(obstacle.kind==dungeon::BodyMove::Ladder,"unexpected ladder fixture");
    Walkthrough w(root);
    w.scene.startDungeon(137,2.f,1.5f,chamber);
    const auto path=w.scene.physicalRoute();
    // Approach the actual lower landing, including its generated corners.
    w.head.p=path.front();w.head.p.y=1.66f;w.tick(2);
    bool atLadder=false;
    for(size_t i=1;i<path.size() && !atLadder;++i){
        const auto leg=path[i]-path[i-1];
        const int steps=std::max(1,int(std::ceil(length(leg)/.009f)));
        for(int j=1;j<=steps && !atLadder;++j){
            w.head.p=path[i-1]+leg*(float(j)/steps);
            w.head.p.y=1.66f;w.tick();
            const auto p=w.scene.worldView(w.head).p;
            const float side=obstacle.side(p);
            atLadder=side>-.29f && side<0 &&
                std::abs(iron::dot(p-obstacle.center,obstacle.rungAxis()))<.16f;
        }
    }
    require(atLadder && w.scene.chamber()==chamber,"cannot walk to lower ladder landing");
    const auto eye=w.scene.worldView(w.head);
    const auto rung=obstacle.rung(4);
    w.handWorld(1,rung,false);w.handWorld(1,rung,true);
    for(int i=0;i<4;++i){w.offsets[1].y-=.06f;w.tick();}
    const auto snapshot=w.scene.checkpoint();
    const auto lift=snapshot.at("dungeon").at("obstacle").at("lift").get<float>();
    require(lift>.18f && lift<.30f,"controller did not pull avatar up the ladder");
    require(std::abs(w.scene.worldView(w.head).p.y-eye.p.y-lift)<.001f,"tracked view lost ladder elevation");
    w.scene.restore(snapshot);w.tick(3);
    require(std::abs(w.scene.worldView(w.head).p.y-eye.p.y-lift)<.001f,"checkpoint lost mid-rung height");
    w.offsets[1].y-=.12f;w.tick();
    require(w.scene.checkpoint()["dungeon"]["obstacle"]["lift"]==lift,"restored a stale hand anchor");
}
void rangedTell(const char* root){
    Walkthrough w(root);
    w.scene.startDungeon(824,2.8f,2.6f,16); // Lamp Medusa in the scriptorium.
    const auto route=w.scene.physicalRoute();
    w.head.p=route.front();w.head.p.y=1.66f;w.tick(2);
    auto dry=w.scene.checkpoint();
    for(auto& item:dry["items"])if(item["key"]=="baroness_glass"){
        item["place"]="hand";item["slot"]=1;item["chambered"]=false;
    }
    w.scene.restore(dry);w.tick(3);
    const auto catchSound=sfx::combat("intercept_catch");
    bool crown=false,projectile=false,markedVisible=false;
    retrofx::Library vfx(w.root);
    WorldMesh catchPalette,hazardPalette;
    vfx.draw(catchPalette,"proj_catch_diamond",{},{1,0,0},{0,1,0},{0,0,1},{1,1,1});
    vfx.draw(hazardPalette,"proj_hazard_cross",{},{1,0,0},{0,1,0},{0,0,1},{1,1,1});
    auto observe=[&]{
        w.tick();
        if(!w.scene.batches()[meleeCueBatch].empty())crown=true;
        const auto& flat=w.scene.batches()[flatBatch];
        for(const auto& bolt:w.scene.hostileProjectiles()){
            require(crown,"volley fired before its tell");projectile=true;
            const auto& palette=bolt.catchable?catchPalette:hazardPalette;
            const auto corners=std::count_if(flat.begin(),flat.end(),[&](const auto& v){
                return v.textured==3 && iron::length(v.position-bolt.position)<.35f &&
                    std::any_of(palette.begin(),palette.end(),[&](const auto& p){return iron::length(v.color-p.color)<.001f;});
            });
            const bool shown=corners>=12;
            require(shown,"released projectile has no nearby world-space marker");
            if(bolt.catchable){
                markedVisible=true;const auto eye=w.scene.worldView(w.head);
                const auto local=rotate(hands::inverse(eye.q),bolt.position-eye.p);
                const Vec3 chest{0,-.26f,0};const auto outward=iron::unit(local-chest);
                const auto q=hands::align({0,0,-1},outward);w.inputs[1].grip->q=q;
                w.offsets[1]=chest+outward*.46f-rotate(q,{0,.139f,-.035f});
            }
        }
    };
    for(size_t i=1;i<route.size();++i){
        const auto from=w.head.p;
        auto to=i+1==route.size()?route[i-1]+(route[i]-route[i-1])*.57f:route[i];
        to.y=from.y;
        const int n=std::max(1,int(std::ceil(iron::length(to-from)/.08f)));
        for(int j=1;j<=n;++j){w.head.p=from+(to-from)*(float(j)/n);observe();}
    }
    for(int i=0;i<180 && !w.cues[catchSound];++i)observe();
    require(crown && projectile && markedVisible,"missing volley tell or marked projectile in live scene");
    require(w.cues[catchSound]>0,"empty pistol failed to catch the marked bolt in its aperture");
    w.inputs[1].trigger=1;w.tick(4);
    require(w.cues[sfx::combat("riposte_return")]>0,"earned return failed to fire");
    const auto caught=w.scene.checkpoint();
    for(const auto& item:caught.at("items"))if(item["key"]=="baroness_glass")
        require(item.value("chambered",true),"timed catch and return left the pistol empty");
}
void newDescent(const char* root){
    ControlsScene scene(root);
    scene.startDungeon(2823,2.f,1.5f,0,LampKind::BlueSalt,true);
    Pose head{{0,1.6f,0},{}};
    std::array<hands::Input,2> hands{};
    // Aim at RESTART DESCENT, the first selection, from the head's tracked frame.
    hands[1].aim=Pose{head.p,hands::align({0,0,-1},iron::unit(Vec3{0,.126f,-.66f}))};
    hands[1].grip=hands[1].aim;
    scene.frame(interval,head,hands,false);
    const auto kit=scene.checkpoint();
    for(int i=0;i<2;++i){
        auto dead=scene.checkpoint();
        const uint32_t lastSeed=dead["dungeon"]["seed"];
        dead["champion"]["health"]["current"]=0;
        dead["dungeon"]["seconds"]=44;
        scene.restore(dead);
        hands[1].trigger=1;
        for(int frame=0;frame<3;++frame)scene.frame(interval,head,hands,false);
        require(scene.soundBed().empty() && !scene.batches()[menuBatch].empty(),"death screen missing");
        require(scene.checkpoint()["dungeon"]["seed"]==lastSeed,"held trigger selected restart");
        const auto revision=scene.geometryRevision();
        hands[1].trigger=0;scene.frame(interval,head,hands,false);
        hands[1].trigger=1;scene.frame(interval,head,hands,false);
        const auto fresh=scene.checkpoint();
        require(!scene.soundPaused() && scene.chamber()==0 && scene.geometryRevision()>revision &&
            fresh["dungeon"]["seed"]!=lastSeed && fresh["dungeon"]["seconds"]==0,"restart did not create a new dungeon");
        require(fresh["champion"]==kit["champion"] && fresh["items"]==kit["items"],"new descent lost its starting champion or loadout");
    }
}
void lethalEncounter(const char* root) {
    Walkthrough w(root);
    w.scene.startDungeon(824,2.8f,2.6f,19); // Warden in the viaduct
    auto route=w.scene.physicalRoute();
    w.head.p=route.front();w.head.p.y=1.66f;w.tick(2);
    auto save=w.scene.checkpoint();
    save["champion"]["health"]["current"]=1;
    for(auto& item:save["items"])if(item["key"]=="sainted_sabre"){item["place"]="hand";item["slot"]=1;}
    w.scene.restore(save);w.tick(2);
    const auto weapon=Json::parse(std::ifstream(w.root/"combat/player-weapons.json")).at("weapons").at("sainted_sabre");
    const auto& segment=weapon.at("contacts").at("guardSegment");
    auto vector=[](const Json& p){return Vec3{p[0],p[1],p[2]};};
    const auto a=(vector(segment[0])+vector(segment[1]))*.5f,b=vector(weapon.at("contacts").at("strikeFace").at("center"));
    const auto& rot=weapon.at("gripRotation");
    const iron::Quaternion mount{rot[0],rot[1],rot[2],rot[3]};
    const std::string guarded=sfx::combat("contact_parry_steel");
    const auto attacks=Json::parse(std::ifstream(w.root/"combat/attacks.json"));
    const auto guardAxis=vector(attacks.at("actors").at("warden").at("attack").at("guardAxisByInjuryStage").at(0));
    unsigned tellFrames=0;bool contactFlash=false;
    auto combatTick=[&]{
        w.tick();
        const auto& batch=w.scene.batches()[meleeCueBatch];
        const auto line=std::find_if(batch.begin(),batch.end(),[](const auto& v){
            return v.textured==3 && v.color.x==melee::amber.x && v.color.y==melee::amber.y && v.color.z==melee::amber.z;
        });
        const auto eye=w.scene.worldView(w.head);
        const melee::Plane plane(eye);
        const auto center=melee::guideCenter(eye);
        if(w.cues[guarded]){
            const auto& effects=w.scene.batches()[retroEffectBatch];
            // Hit strip occupies row 0; a real parry emits its billboard at
            // the physical contact. Do not depend on baked RGB or guard art.
            contactFlash |= std::any_of(effects.begin(),effects.end(),[&](const auto& v){
                return v.v>=0.f && v.v<.25f && iron::length(v.position-center)<.35f;
            });
            w.offsets[1]={.2f,-.65f,0};return;
        }
        if(line==batch.end())return;
        ++tellFrames;
        // Aim the real tracked blade from the authored guard direction and
        // shared reachable contact plane, independent of decorative geometry.
        const auto axis=iron::unit(plane.direction(guardAxis));
        const auto orientation=hands::align(iron::unit(b-a),axis);
        const auto stage=hands::inverse(eye.q);
        w.offsets[1]=iron::rotate(stage,center-iron::rotate(orientation,(a+b)*.5f)-eye.p);
        w.inputs[1].grip->q=iron::compose(stage,iron::compose(orientation,hands::inverse(mount)));
    };
    // Approach the resident along the chart without crossing its exit.
    for(size_t i=1;i<route.size();++i){
        auto to=route[i];
        if(i+1==route.size())to=route[i-1]+(to-route[i-1])*.57f;
        to.y=1.66f;auto from=w.head.p;
        int n=std::max(1,int(std::ceil(iron::length(from-to)/.08f)));
        for(int j=1;j<=n;++j){w.head.p=from+(to-from)*(float(j)/n);combatTick();}
    }
    for(int i=0;i<240;++i)combatTick();
    require(tellFrames>=6,"Warden struck without a sustained visible guard cue in the stereo scene");
    require(w.cues[guarded]==1,"Matching the visible parry line did not block once");
    require(contactFlash,"confirmed parry lacked its 3D contact marker");
    auto dead=w.scene.checkpoint();
    require(dead.at("champion").at("health").at("current")==0,"A committed unguarded Warden attack failed to kill the injured player");
    require(w.cues[sfx::foley("player_hurt")]>0,"Lethal damage emitted no player cue");
    for(const auto& item:dead.at("items"))require(item.at("place")!="hand","Dead player retained a held item");
    w.scene.restore(dead);w.tick(6);
    require(w.scene.checkpoint().at("champion").at("health").at("current")==0,"Dead checkpoint revived player");
}
void dodgeEncounter(const char* root,bool armed=false){
    Walkthrough w(root);w.scene.startDungeon(72391,2.8f,2.15f,1);
    const auto path=w.scene.physicalRoute();
    w.head.p=path.front();w.head.p.y=1.66f;w.tick(2);
    if(armed){
        auto kit=w.scene.checkpoint();
        for(auto& item:kit["items"])if(item["key"]=="sainted_sabre"){item["place"]="hand";item["slot"]=1;}
        kit["champion"]["stamina"]["current"]=0;
        w.scene.restore(kit);w.tick(2);
    }
    for(size_t i=1;i<path.size();++i){
        auto dest=path[i];
        // Leave room for the physical sidestep before the exit threshold.
        if(i+1==path.size())dest=path[i-1]+(dest-path[i-1])*.10f;
        dest.y=w.head.p.y;
        const auto start=w.head.p;
        const int count=std::max(1,int(std::ceil(iron::length(dest-start)/.08f)));
        for(int j=1;j<=count;++j){
            w.head.p=start+(dest-start)*(float(j)/count);
            const auto toward=w.scene.residentCenter()-w.scene.worldView(w.head).p;
            const auto face=iron::angles(std::atan2(-toward.x,-toward.z),-.04f);
            w.head.q=iron::compose(hands::inverse(w.scene.worldView(Pose{}).q),face);
            w.tick();
        }
    }
    const auto origin=w.head.p;
    const auto right=rotate(w.head.q,{1,0,0});
    const auto initial=w.scene.checkpoint().at("champion").at("health").at("current");
    int shown=0;bool earned=false;
    for(int i=0;i<450;++i){
        w.tick();
        if(armed && w.scene.targetGuard()==0 && earned)break;
        const auto& cue=w.scene.batches()[meleeCueBatch];
        if(cue.empty()){if(shown)break;continue;}
        ++shown;
        if(shown>=2 && shown<=6)w.head.p=origin+right*(.042f*(shown-1));
        if(shown==8)w.head.p=origin; // Straighten before the tackle releases.
        if(shown>8 && std::any_of(cue.begin(),cue.end(),[](auto& vertex){
            return vertex.color.x==melee::ice.x && vertex.color.y==melee::ice.y && vertex.color.z==melee::ice.z;
        }))earned=true;
    }
    require(earned && w.scene.checkpoint().at("champion").at("health").at("current")==initial,
            "visible dodge and early return failed to protect against the Bridle Hound");
    if(armed){
        require(w.scene.targetGuard()==0,"evading with a sabre failed to stun the hound");
        const auto sabre=Json::parse(std::ifstream(w.root/"combat/player-weapons.json"))["weapons"]["sainted_sabre"];
        const auto tip=sabre["contacts"]["strikeFace"]["center"].get<std::array<float,3>>();
        const auto rot=sabre["gripRotation"].get<std::array<float,4>>();
        const iron::Quaternion mount{rot[0],rot[1],rot[2],rot[3]};
        const Vec3 localTip{tip[0],tip[1],tip[2]};
        const auto forward=rotate(w.head.q,{0,0,-1});
        const auto downRight=rotate(w.head.q,iron::unit(Vec3{1,-1,0}));
        const auto blade=hands::align(iron::unit(localTip),forward);
        w.inputs[1].grip->q=iron::compose(blade,hands::inverse(mount));
        const auto center=rotate(w.head.q,{0,-.015f,-.60f});
        const int hp=w.scene.targetHealth();
        w.offsets[1]=center-downRight*.37f-rotate(blade,localTip);w.tick(9);
        for(int step=0;step<12;++step){
            w.offsets[1]=center+downRight*(step*.07f-.37f)-rotate(blade,localTip);
            w.tick();
        }
        require(w.scene.targetHealth()<hp && w.scene.checkpoint()["champion"]["health"]["current"]==initial,
                "tracked sabre counter failed to damage the stunned hound safely");
        const auto guardSound=sfx::combat("contact_parry_steel");
        // Aim at the authored jaw guard, independent of decorative mesh order.
        const auto& guard=sabre["contacts"]["guardSegment"];
        auto point=[](const Json& p){return Vec3{p[0],p[1],p[2]};};
        const Vec3 heel=(point(guard[0])+point(guard[1]))*.5f;
        const auto attacks=Json::parse(std::ifstream(w.root/"combat/attacks.json"));
        const auto guardAxes=attacks["actors"]["bridle_hound"]["counter"]["guardAxisByInjuryStage"];
        bool visibleEndpoints=false;
        for(int i=0;i<200 && !w.cues[guardSound];++i){
            w.tick();
            const auto& batch=w.scene.batches()[meleeCueBatch];
            if(batch.empty())continue;
            const auto eye=w.scene.worldView(w.head);
            const auto axis=iron::unit(melee::Plane(eye).direction(point(guardAxes[std::min(3,w.scene.residentInjury())])));
            const auto center=melee::guideCenter(eye);
            auto nearEnd=[&](float sign){return std::any_of(batch.begin(),batch.end(),[&](const auto& v){
                return v.textured==3 && v.color.x>v.color.y*1.1f && v.color.y>v.color.z*1.2f && iron::length(v.position-(center+axis*(sign*.22f)))<.025f;
            });};
            visibleEndpoints |= nearEnd(-1.f) && nearEnd(1.f);
            const auto q=hands::align(iron::unit(localTip-heel),axis);
            const auto basis=w.scene.worldView(Pose{});
            const auto stage=hands::inverse(basis.q);
            w.offsets[1]=rotate(stage,melee::guideCenter(eye)-rotate(q,(localTip+heel)*.5f)-basis.p)-w.head.p;
            w.inputs[1].grip->q=iron::compose(stage,iron::compose(q,hands::inverse(mount)));
        }
        require(visibleEndpoints,"hound guard cue lacks endpoints at the physical guard axis");
        require(w.cues[guardSound]==1 && w.scene.targetGuard()==0 &&
                w.scene.checkpoint()["champion"]["health"]["current"]==initial,
                "hound snap could not be parried into a second opening");
        return;
    }
    for(int i=0;i<200 && !w.cues[sfx::foley("player_hurt")];++i)w.tick();
    require(w.scene.checkpoint().at("champion").at("health").at("current")<initial,
            "standing through the next tackle retained dodge immunity");
}
void run(const char* root) {
    constexpr uint32_t routeSeed=72391;
    constexpr float width=2.8f,depth=2.15f;
    Walkthrough walker(root);
    walker.scene.startDungeon(routeSeed,width,depth);walker.tick(2);
    // This route fixture carries two lamps and never fights. Resume a run whose
    // new patrols were already cleared. Combat and new arrivals run separately.
    auto explored=walker.scene.checkpoint();
    // This deliberately traverses the entire generated world in one session;
    // keep normal metabolism from ending the navigation-only fixture.
    explored["champion"]["food"]=2048;
    explored["champion"]["water"]=2048;
    explored["champion"]["health"]={{"current",999},{"maximum",999}};
    dungeon::DungeonLayout layout(routeSeed,{width,depth});
    for(int i=0;i<dungeon::DungeonLayout::roomIdLimit;++i){
        // Double encounters can inhabit rooms outside residentRoom(). Keep
        // this checkpoint within the validator's actual generated graph.
        if(!layout.containsRoom(i))continue;
        explored["dungeon"]["cleared"].push_back(i);
        if(DungeonRun::pairedRoom(i))explored["dungeon"]["cleared"].push_back(i+DungeonRun::secondResidentBase);
    }
    walker.scene.restore(explored);walker.tick(2);walker.lampGestures();
    walker.scene.frame(interval,walker.head,walker.inputs,true);
    require(walker.scene.soundPaused() && walker.scene.soundBed().empty() && walker.scene.takeSounds().empty(),"Pause left audible work");
    walker.scene.frame(interval,walker.head,walker.inputs,false);
    walker.scene.frame(interval,walker.head,walker.inputs,true);
    walker.tick();
    require(!walker.scene.soundPaused() && !walker.scene.soundBed().empty(),"Resume did not restore ambience");
    walker.inputs[1].grip->q=iron::angles(.45f,-.18f,.16f);walker.tick();
    std::set<std::string> styles;
    std::set<int> chartYaws;
    float highest=0;
    for(int i=0;i>=0;i=layout.nextRoom(i)){
        auto& scene=walker.scene;
        require(scene.chamber()==i,"did not enter chamber "+std::to_string(i));
        require(scene.architecture() && scene.architecture()->size()>250,"empty architecture");
        require(scene.lighting()->count<=9,"light budget exceeded");
        require(scene.soundBed()==sfx::environment(sfx::studyForLevel(dungeon::DungeonLayout::district(i)).bed),"Wrong district bed");
        styles.insert(scene.districtName());
        const auto fwd=iron::rotate(scene.worldView(walker.head).q,{0,0,-1});
        chartYaws.insert(static_cast<int>(std::lround(std::atan2(-fwd.x,-fwd.z)/(iron::pi*.5f))));
        walker.checkEmitter(1,LampKind::BlueSalt);
        auto rev=scene.geometryRevision();
        layout.enter(i);walker.climbRoute(layout,width,depth,highest);
        if(i!=dungeon::DungeonLayout::finalRoom)require(scene.geometryRevision()>rev,"geometry did not update after portal in room "+std::to_string(i));
        if(i==10){
            auto saved=scene.checkpoint();
            require(saved.at("dungeon").at("seed")==routeSeed && saved.at("dungeon").at("chamber")==layout.nextRoom(i),"seed/chamber checkpoint mismatch");
            auto path=scene.physicalRoute();
            scene.startDungeon(91,width,depth,3);walker.tick(2);
            scene.restore(saved);walker.tick(2);
            require(scene.chamber()==layout.nextRoom(i),"resume did not restore chamber");
            auto restored=scene.physicalRoute();
            require(restored.size()==path.size() && std::equal(restored.begin(),restored.end(),path.begin(),near),"resume regenerated a different route");
            walker.checkEmitter(1,LampKind::BlueSalt);
        }
    }
    require(styles.size()==8 && chartYaws.size()>1 && highest>.7f,"district, non-Euclidean turn or elevation missing");
    require(walker.scene.dungeonComplete(),"final gate missed");
    for(const char* cue:{"gate_heavy_iron","lift_ratchet_start","lift_cage_dock","descent_complete_chime"})
        require(walker.cues[sfx::environment(cue)]>0,std::string("No route cue ")+cue);
    for(const char* cue:{"step_wood_1","step_iron_2","step_stone_3"})
        require(walker.cues[sfx::foley(cue)]>0,std::string("No route cue ")+cue);
    auto completed=walker.scene.checkpoint();
    walker.scene.startDungeon(91,width,depth);walker.tick();
    walker.scene.restore(completed);walker.tick();
    require(walker.scene.dungeonComplete() && walker.scene.chamber()==23,"completion lost after restore");
}
}
namespace {
void rosterAndDoorways(const char* root){
    using Layout=dungeon::DungeonLayout;
    DungeonRun run(root,137,2,1.5f,0,false);
    for(int floor=0;floor<8;++floor){
        std::set<unsigned> species;
        for(int room=0;room<Layout::roomIdLimit;++room)
            if(run.layout.containsRoom(room) && Layout::residentRoom(room) && Layout::district(room)==floor){
                const auto primary=run.speciesAt(room);
                require(activeDenizen(dungeonDenizen(primary)),"retired primary selected for new encounter");
                species.insert(primary);
                if(DungeonRun::pairedRoom(room)){
                    const auto partner=run.speciesAt(DungeonRun::secondResidentBase+room);
                    require(activeDenizen(dungeonDenizen(partner)),"retired partner selected for new encounter");
                    species.insert(partner);
                }
            }
        require(species.size()==activeDungeonSpecies.size(),"Floor patrols cannot encounter the active roster");
    }
    // Archived species are legal saved identities for either member of a
    // paired encounter, even though they cannot spawn in a new encounter.
    const int paired=Layout::roomId(0,14),second=DungeonRun::secondResidentBase+paired;
    for(unsigned species=0;species<dungeonSpecies.size();++species){
        if(activeDenizen(dungeonDenizen(species)))continue;
        Walkthrough saved(root);saved.scene.startDungeon(137,2.8f,2.15f,paired);
        auto checkpoint=saved.scene.checkpoint();
        checkpoint["dungeon"]["wounds"]=Json::array({
            {{"room",paired},{"species",species},{"hp",1},{"x",1},{"z",-2},{"yaw",0}},
            {{"room",second},{"species",species},{"hp",1},{"x",-1},{"z",-2},{"yaw",0}}});
        saved.scene.restore(checkpoint);
        auto roundtrip=saved.scene.checkpoint()["dungeon"]["wounds"];
        for(int id:{paired,second}){
            auto found=std::find_if(roundtrip.begin(),roundtrip.end(),[&](const auto& w){return w.at("room")==id;});
            require(found!=roundtrip.end() && found->at("species")==species && found->at("hp")==1,
                    "archived paired species or wound changed on restore");
        }
    }
    // The Quest F2 checkpoint is at ordinal 32. Audit the following physical
    // route at the compact playspace, including stereo roll on the receiving side.
    Layout floor(137,{2,1.5f});
    const auto gallery=[](int n){return Layout::passage(2,n);};
    floor.enter(gallery(34));
    require(floor.room().obstacle.kind==dungeon::BodyMove::Hop,"F2 jump absent");
    floor.enter(gallery(37));
    require(floor.room().obstacle.kind==dungeon::BodyMove::Ladder,"F2 ladder absent");
    Walkthrough climber(root);
    climber.scene.startDungeon(137,2,1.5f,gallery(37),std::nullopt);
    climber.head.p=floor.stagePath(gallery(37)).front();climber.head.p.y=1.66f;climber.tick(3);
    float rise=0;climber.climbRoute(floor,2,1.5f,rise,false);
    require(climber.scene.chamber()==gallery(38),"F2 ladder did not deliver player to portal");
    const auto rolled=climber.scene.worldView(climber.head);
    require(rotate(rolled.q,{0,1,0}).y>.99f,"gravity gate changed tracked view orientation");
    const auto left=climber.scene.worldView(Pose{climber.head.p+Vec3{-.032f,0,0},{}});
    const auto rightEye=climber.scene.worldView(Pose{climber.head.p+Vec3{.032f,0,0},{}});
    require(std::abs(length(rightEye.p-left.p)-.064f)<.0002f,"gravity transition changed IPD");
    climber.tick(26);
    require(rotate(climber.scene.worldView(climber.head).q,{0,1,0}).y>.99f,"arrival view did not remain upright");
    floor.enter(gallery(38));
    require(floor.room().escherFlight && floor.room().exit.center.y>floor.room().entry.center.y+.10f,"F2 ascending flight missing");
    for(bool safe:{false,true}){
        floor.enter(gallery(40));const auto& n=floor.room().needles.value();
        Walkthrough crossing(root);crossing.scene.startDungeon(137,2,1.5f,gallery(40),std::nullopt);
        crossing.head.p=floor.stagePath(gallery(40)).front();crossing.head.p.y=1.66f;crossing.tick(3);
        const auto pos=[&](float along){
            const auto mid=n.center+n.across()*(safe?n.safeOffset:0)+n.forward*along;
            auto p=floor.stagePath(gallery(40)).front()+floor.galleryStageDelta(mid-floor.room().path.front());
            p.y=1.66f;return p;
        };
        auto walk=[&](Vec3 to){
            const auto from=crossing.head.p;
            for(int i=1;i<=16;++i){crossing.head.p=from+(to-from)*(i/16.f);crossing.tick();}
        };
        // Reach the plate along the authored route. A direct chord can cut a
        // visible dogleg and cross a different threshold before the hazard.
        const auto route=floor.stagePath(gallery(40));
        const auto approach=pos(-.28f);
        size_t segment=1;float closest=std::numeric_limits<float>::max();
        for(size_t i=1;i<route.size();++i){
            const auto delta=route[i]-route[i-1];
            const auto length2=iron::dot(delta,delta);
            if(length2<1e-8f)continue;
            const auto t=std::clamp(iron::dot(approach-route[i-1],delta)/length2,0.f,1.f);
            const auto distance=length(route[i-1]+delta*t-approach);
            if(distance<closest){closest=distance;segment=i;}
        }
        for(size_t i=1;i<segment;++i){auto waypoint=route[i];waypoint.y=1.66f;walk(waypoint);}
        walk(approach);
        require(crossing.scene.chamber()==gallery(40),"needle approach crossed another threshold");
        const auto before=crossing.scene.checkpoint()["champion"]["health"]["current"].get<int>();
        walk(pos(.28f));crossing.tick(4);
        require(crossing.scene.chamber()==gallery(40),"needle crossing left its chamber");
        require(crossing.scene.checkpoint()["champion"]["health"]["current"].get<int>()==before-(safe?0:4),
                "brass lane or toothed plate applied the wrong damage");
    }
    require(Layout::exposureId(gallery(43))==-2,"F2 crypt is lit");
    run.refreshArt();
    const auto& gate=run.layout.room().exit;
    auto it=std::find_if(run.art.vistas.begin(),run.art.vistas.end(),[&](auto& v){return v.destination==gate.destination;});
    require(it!=run.art.vistas.end() && it->count>0,"No receiving bay visible beyond the entrance fog");
    run.layout.enter(gate.destination);
    const auto& room=run.layout.room();
    const auto receiving=buildDungeonArt(room,false,false,true);
    const Vec3 inward=room.entry.forward,right{inward.z,0,-inward.x},out=it->outward,side{out.z,0,-out.x};
    // The destination's emissive window should land at exactly the same point
    // when crossing. A generic corridor cannot supply this landmark.
    bool window=false;
    for(size_t i=it->first;i<it->first+it->count && !window;++i){
        const auto& v=run.art.beyond[i];if(v.textured!=3)continue;
        const auto d=v.position-it->center;
        const auto received=room.entry.center+inward*iron::dot(out,d)+right*iron::dot(side,d)+Vec3{0,d.y,0};
        window=std::any_of(receiving.mesh.begin(),receiving.mesh.end(),[&](const auto& vertex){
            return vertex.textured==3 && near(received,vertex.position);
        });
    }
    require(window,"Visible landmark did not survive the actual doorway transform");
}
void shatteredGlass(const char* root){
    constexpr int chamber=11;
    auto shoot=[&](Walkthrough& w,const BreakablePane& pane){
        const auto eye=w.scene.worldView(w.head);
        const auto q=hands::align({0,0,-1},pane.inward*-1.f);
        w.inputs[1].grip->q=iron::compose(hands::inverse(eye.q),q);
        // Exercise the actual firing action with the aperture inside the bay.
        const auto start=pane.center+pane.inward*.26f-rotate(q,{0,.139f,-.39f});
        w.handWorld(1,start,false);w.tick(6);
        w.inputs[1].trigger=1;w.tick(7);w.inputs[1].trigger=0;w.tick();
    };
    for(bool mirror:{false,true}){
        Walkthrough w(root);
        w.scene.startDungeon(4,2,1.5f,chamber);w.tick();
        auto kit=w.scene.checkpoint();
        for(auto& item:kit["items"])if(item["key"]=="baroness_glass"){item["place"]="hand";item["slot"]=1;}
        w.scene.restore(kit);w.tick(2);
        auto findPane=[&]()->BreakablePane{
            for(const auto& p:w.scene.architectureArt()->panes)if((p.index==0)==mirror)return p;
            throw std::runtime_error("glass fixture missing");
        };
        const auto pane=findPane();
        require(!pane.broken && pane.intercept(pane.center+pane.inward,pane.center-pane.inward),"intact glass has no contact");
        const auto before=w.scene.geometryRevision();
        const auto ambient=w.scene.lighting()->ambient,fog=w.scene.lighting()->fogColor;
        shoot(w,pane);
        const auto after=w.scene.checkpoint();
        require(findPane().broken && w.scene.geometryRevision()>before,"pistol shot failed to shatter pane");
        require(!findPane().intercept(pane.center+pane.inward,pane.center-pane.inward),"broken glass accepts another hit");
        if(mirror)require(w.scene.residentPresent() && !w.scene.lookingGlass(),"shattered false mirror did not release its double");
        else require((w.scene.lighting()->ambient.x>ambient.x || w.scene.lighting()->fogColor.x>fog.x) &&
                     w.scene.lighting()->shaft>=0,"breaking the window did not admit outside light");
        w.scene.restore(after);w.tick();
        require(findPane().broken && after["dungeon"]["brokenGlass"]==w.scene.checkpoint()["dungeon"]["brokenGlass"],
                "shattered pane regrew on reload");
    }
    {
        Walkthrough blade(root);blade.scene.startDungeon(4,2,1.5f,chamber);blade.tick();
        auto kit=blade.scene.checkpoint();
        for(auto& item:kit["items"])if(item["key"]=="sainted_sabre"){item["place"]="hand";item["slot"]=1;}
        blade.scene.restore(kit);blade.tick(2);
        const auto mirror=*blade.scene.lookingGlass();
        const auto sabre=Json::parse(std::ifstream(blade.root/"combat/player-weapons.json"))["weapons"]["sainted_sabre"];
        const auto tip=sabre["contacts"]["strikeFace"]["center"].get<std::array<float,3>>();
        const auto r=sabre["gripRotation"].get<std::array<float,4>>();
        const Vec3 edge{tip[0],tip[1],tip[2]};
        const auto mounted=hands::align(iron::unit(edge),mirror.inward*-1.f);
        const auto controller=iron::compose(mounted,hands::inverse({r[0],r[1],r[2],r[3]}));
        blade.inputs[1].grip->q=iron::compose(hands::inverse(blade.scene.worldView(blade.head).q),controller);
        const auto contact=mirror.center-rotate(mounted,edge);
        blade.handWorld(1,contact+mirror.inward*.51f,false);blade.tick(6);
        for(int i=1;i<=14;++i)blade.handWorld(1,contact+mirror.inward*(.51f-i*.05f),false);
        require(!blade.scene.lookingGlass() && blade.scene.residentPresent(),"weighted sabre stroke did not break mirror");
    }
    Walkthrough w(root);
    w.scene.startDungeon(4,2,1.5f,chamber);w.tick();
    auto charged=w.scene.checkpoint();
    charged["champion"]["witchlight"]=15;
    w.scene.restore(charged);w.tick();
    const auto path=w.scene.physicalRoute();
    dungeon::DungeonLayout layout(4,{2,1.5f});layout.enter(chamber);
    const auto towardSilver=layout.galleryStageDelta(w.scene.lookingGlass()->inward*-.48f);
    for(size_t i=1;i<path.size() && w.scene.lookingGlass();++i){
        for(int k=0;k<12 && w.scene.lookingGlass();++k){
            w.head.p=towardSilver+path[i-1]+(path[i]-path[i-1])*(k/12.f);w.head.p.y=1.66f;w.tick();
        }
    }
    require(w.scene.residentPresent() && !w.scene.lookingGlass() &&
            w.scene.targetHealth()<=Balance(root).enemy("warden").at("health").get<int>()/3,
            "witchlight did not shatter and wound the false reflection");
}
// Annex chamber IDs follow the complete legacy bank of paired-resident IDs.
void annexMirrorSave(const char* root){
    constexpr int vault=dungeon::DungeonLayout::annex(0,2);
    unsigned seed=0;
    while(seed<1024 && !falseGlassRoll(seed,vault))++seed;
    require(seed<1024,"missing annex mirror seed");
    ControlsScene scene(root);scene.startDungeon(seed,2,1.5f,vault);
    auto save=scene.checkpoint();
    auto& run=save["dungeon"];
    run["awakenedMirrors"]={vault};
    run["cleared"]={vault};
    run["wounds"]=Json::array({{{"room",vault},{"x",0},{"z",0},{"yaw",0},{"hp",0}}});
    scene.restore(save);
    const auto roundTrip=scene.checkpoint().at("dungeon");
    require(roundTrip["wounds"][0]["room"]==vault && roundTrip["cleared"]==run["cleared"],
        "annex reflection lost its chamber in the checkpoint");
}
void falseMirrorEncounter(const char* root){
    int rolls=0;
    for(unsigned seed=0;seed<1000;++seed)rolls+=falseGlassRoll(seed,11);
    require(rolls>50 && rolls<120,"false glass roll lost rarity");
    constexpr int chamber=11;
    DungeonRun r(root,4,2,1.5f,chamber,false);
    ControlsArt art(root);r.refresh(art);
    require(r.art.mirror && !r.inhabited && falseGlassRoll(4,chamber),"false mirror fixture missing");
    const auto m=*r.art.mirror;
    const Vec3 p=m.center+m.inward*1.55f;
    const auto d=m.center-p;
    const Pose head{p,iron::angles(std::atan2(-d.x,-d.z),std::atan2(d.y,std::hypot(d.x,d.z)))};
    const auto& room=r.layout.room();
    GlassAmbush ambush;
    auto reveal=[&](LampKind lamp,Vec3 forward){
        DungeonLighting l;l.addHand(lamp,p,forward);
        ambush={};
        require(!ambush.step(.1f,m,l,room,head),"glass gave no warning before emerging");
        return ambush.warning;
    };
    require(reveal(LampKind::Tallow,d)==0 && reveal(LampKind::WatchBeam,d*-1.f)==0 &&
            reveal(LampKind::WatchBeam,d)>0 && reveal(LampKind::BlueSalt,d)>0,"false mirror light tell");
    require(!r.awakenMirror(.05f,head) && !r.enemyPresent(),"brief glance triggered false mirror");
    for(int i=0;i<29;++i)r.awakenMirror(.05f,head);
    require(r.isDouble() && r.enemyPresent() && r.attack.rest>1.5f &&
            std::hypot(r.denizen.x-p.x,r.denizen.z-p.z)>=1.05f,"glass failed to produce a spaced, telegraphed combatant");
    require(!r.awakenMirror(3,head),"mirror spawned twice");
    ControlsScene scene(root);scene.startDungeon(4,2,1.5f,chamber);
    auto saved=scene.checkpoint();auto& run=saved.at("dungeon");
    run["awakenedMirrors"]={chamber};
    run["wounds"]=Json::array({{{"room",chamber},{"x",r.denizen.x},{"z",r.denizen.z},{"yaw",r.enemyYaw},{"hp",0}}});
    run["cleared"]={chamber};
    scene.restore(saved);
    scene.frame(.01f,{{0,1.66f,0},{}},{},false);
    require(!scene.lookingGlass() && !scene.residentPresent() && scene.targetHealth()==0 &&
            scene.checkpoint()["dungeon"]["awakenedMirrors"]==run["awakenedMirrors"],"dead glass double respawned after reload");
}
}
// The entry notice must be real rendered lettering for a real, occluded
// destination, not just a predicate that duplicates the visibility check.
void hiddenJunctionNotice(const char* root){
    using L=dungeon::DungeonLayout;
    const int id=L::junctionRoom(0,0,0);
    DungeonRun run(root,137,.6f,.6f,id,false);
    const auto& room=run.layout.room();
    require(room.branch && room.crossroad,"junction notice fixture lacks both routes");
    require(L::junction(room.branch->destination),"junction branch does not lead to a side gallery");
    const Vec3 entry=room.entry.center+room.entry.forward*.12f;
    require(!room.lineOfSight(entry,room.branch->center),"junction notice fixture no longer has a hidden branch");
    const int prior=!room.lineOfSight(entry,room.crossroad->center)?1:0;
    const std::string label="SIDE GALLERY AHEAD";
    const float px=std::min(.0075f,room.entry.halfWidth*1.75f/(8.f*label.size()));
    const Pose frame{room.entry.center+room.entry.forward*.185f+Vec3{0,1.98f-.13f*prior,0},
                     iron::angles(std::atan2(-room.entry.forward.x,-room.entry.forward.z))};
    WorldMesh expected;
    gothicLine(expected,frame,label,4.5f*px,.007f,px);
    require(!expected.empty(),"junction notice fixture made no glyphs");
    run.refreshArt();
    const auto it=std::search(run.art.mesh.begin(),run.art.mesh.end(),expected.begin(),expected.end(),
        [](const auto& a,const auto& b){return near(a.position,b.position);});
    require(it!=run.art.mesh.end(),"hidden side gallery has no rendered approach notice");
}

void reciprocalVistaFixture(const char* root){
    using L=dungeon::DungeonLayout;
    const int a=L::passage(0,2),b=L::passage(0,3);
    for(auto pair:{std::pair{a,b},std::pair{b,a}}){
        DungeonRun run(root,137,5,5,pair.first,false);run.refreshArt();
        const auto vista=std::find_if(run.art.vistas.begin(),run.art.vistas.end(),
            [&](const auto& v){return v.destination==pair.second;});
        require(vista!=run.art.vistas.end() && vista->count>0,"missing reciprocal rotunda vista");
        require(vista->first+vista->count<=run.art.beyond.size(),"vista slice exceeds mesh");
        auto rayHits=[](const iron::WorldMesh& mesh,size_t first,size_t count,Vec3 from,Vec3 to){
            const auto travel=to-from;
            for(size_t i=first;i+2<first+count;i+=3){
                const auto a=mesh[i].position,e=mesh[i+1].position-a,f=mesh[i+2].position-a;
                const auto p=iron::cross(travel,f);const float det=iron::dot(e,p);
                if(std::abs(det)<1e-9f)continue;
                const auto offset=from-a,q=iron::cross(offset,e);
                const float u=iron::dot(offset,p)/det,v=iron::dot(travel,q)/det,t=iron::dot(f,q)/det;
                if(u>=0 && v>=0 && u+v<=1 && t>=0 && t<=1)return true;
            }
            return false;
        };
        const auto eye=vista->center+Vec3{0,1.6f,0};
        require(!rayHits(run.art.mesh,0,run.art.mesh.size(),eye-vista->outward*.04f,eye+vista->outward*.10f),"source occludes linked vista");
        require(!rayHits(run.art.beyond,vista->first,vista->count,eye-vista->outward*.04f,eye+vista->outward*.10f),"destination occludes linked vista");
        const auto floor=vista->center+vista->outward*.10f;
        require(rayHits(run.art.beyond,vista->first,vista->count,floor+Vec3{0,.1f,0},floor-Vec3{0,.1f,0}),"linked vista lacks receiving floor");

        run.layout.enter(pair.second);const auto& receiving=run.layout.room();
        const dungeon::Gate* landing=&receiving.entry;
        if(receiving.exit.destination==pair.first)landing=&receiving.exit;
        else if(receiving.branch && receiving.branch->destination==pair.first)landing=&*receiving.branch;
        else if(receiving.crossroad && receiving.crossroad->destination==pair.first)landing=&*receiving.crossroad;
        require(landing->destination==pair.first,"missing reciprocal gate");
        const auto art=buildDungeonArt(receiving,false,false,true,pair.first);
        require(!art.fixtures.empty() && art.fixtures.size()==vista->fixtures.size(),"vista fixture count changed");
        const auto inward=landing->forward*(landing==&receiving.entry?1.f:-1.f);
        const Vec3 right{inward.z,0,-inward.x},out=vista->outward,side{out.z,0,-out.x};
        auto vector=[&](Vec3 v){return out*iron::dot(v,inward)+side*iron::dot(v,right)+Vec3{0,v.y,0};};
        std::vector<bool> used(vista->fixtures.size());
        for(const auto& f:art.fixtures){
            const auto p=vista->center+vector(f.position-landing->center);
            const auto dir=vector(f.inward);bool found=false;
            for(size_t i=0;i<vista->fixtures.size();++i){const auto& v=vista->fixtures[i];
                if(!used[i] && v.kind==f.kind && v.broken==f.broken &&
                   iron::length(v.position-p)<.001f && iron::length(v.inward-dir)<.001f){used[i]=true;found=true;break;}}
            require(found,"reciprocal vista light moved or changed direction");
        }
    }
}
// Recorded Quest view: an artificial six-metre side closure used to cut
// through the traversable floor and hide the real receiving wall.
void recordedVistaClearance(const char* root){
    DungeonRun run(root,137,1.4024894f,1.8f,9544,false);run.refreshArt();
    const auto gate=run.layout.room().entry;
    require(gate.destination==9528,"recorded entry changed");
    const auto vista=std::find_if(run.art.vistas.begin(),run.art.vistas.end(),[&](const auto& v){return v.destination==9528;});
    require(vista!=run.art.vistas.end() && vista->first+vista->count<=run.art.beyond.size(),"recorded vista missing");
    const Vec3 eye{-.8255336f,1.608816f,-6.132017f};
    const Vec3 ray=iron::unit(Vec3{-.620047f,-.00642237f,.784538f});
    float nearest=100;size_t face=0;
    for(size_t i=vista->first;i+2<vista->first+vista->count;i+=3){
        const auto a=run.art.beyond[i].position,e=run.art.beyond[i+1].position-a,f=run.art.beyond[i+2].position-a;
        const auto p=iron::cross(ray,f);const float det=iron::dot(e,p);if(std::abs(det)<1e-8f)continue;
        const auto t=eye-a,q=iron::cross(t,e);const float u=iron::dot(t,p)/det,v=iron::dot(ray,q)/det,d=iron::dot(f,q)/det;
        if(u>=0&&v>=0&&u+v<=1&&d>0&&d<nearest){nearest=d;face=i;}
    }
    require(nearest>9.f && nearest<12.f,"recorded ray hit synthetic cap or escaped to void");
    require(run.art.beyond[face].textured==float(16+masonry::Brick),"recorded ray missed actual brick wall");
    require(run.art.beyond.size()<1000000,"vista geometry unexpectedly large");
    DungeonRun reverse(root,137,1.4024894f,1.8f,9528,false);reverse.refreshArt();
    const auto rv=std::find_if(reverse.art.vistas.begin(),reverse.art.vistas.end(),[](const auto& v){return v.destination==9544 && v.count>0;});
    require(rv!=reverse.art.vistas.end(),"reciprocal vista missing");
    const Vec3 side{rv->outward.z,0,-rv->outward.x};
    for(float lateral:{-.8f,0.f,.8f}){
        const auto from=rv->center-rv->outward*.1f+side*lateral+Vec3{0,1.6f,0};
        const auto direction=rv->outward;
        auto clear=[&](const iron::WorldMesh& mesh,size_t first,size_t count){
            for(size_t i=first;i+2<first+count;i+=3){
                const auto a=mesh[i].position,e=mesh[i+1].position-a,f=mesh[i+2].position-a,p=iron::cross(direction,f);
                const float det=iron::dot(e,p);if(std::abs(det)<1e-8f)continue;
                const auto t=from-a,q=iron::cross(t,e);const float u=iron::dot(t,p)/det,v=iron::dot(direction,q)/det,d=iron::dot(f,q)/det;
                if(u>=0&&v>=0&&u+v<=1&&d>=0&&d<=.25f)return false;
            }return true;
        };
        require(clear(reverse.art.mesh,0,reverse.art.mesh.size()) && clear(reverse.art.beyond,rv->first,rv->count),"reciprocal mouth is blocked");
    }
}
void sharedApertureRegression(const char* root){
    using L=dungeon::DungeonLayout;
    auto inspect=[&](int id,int dest){
        L l(137,{1.4024894f,1.8f});l.enter(id);const auto source=l.room();
        const dungeon::Gate* g=&source.entry;
        if(source.exit.destination==dest)g=&source.exit;
        else if(source.branch && source.branch->destination==dest)g=&*source.branch;
        else if(source.crossroad && source.crossroad->destination==dest)g=&*source.crossroad;
        require(g->destination==dest,"shared aperture source gate missing");
        const Vec3 outward=g==&source.entry?g->forward*-1.f:g->forward;
        l.enter(dest);const auto receiving=l.room();const dungeon::Gate* to=&receiving.entry;
        if(receiving.exit.destination==id)to=&receiving.exit;
        else if(receiving.branch && receiving.branch->destination==id)to=&*receiving.branch;
        else if(receiving.crossroad && receiving.crossroad->destination==id)to=&*receiving.crossroad;
        require(to->destination==id,"shared aperture reciprocal gate missing");
        const auto inward=to->forward*(to==&receiving.entry?1.f:-1.f);
        return sharedAperture(source,*g,outward,receiving,*to,inward);
    };
    auto unequalA=inspect(0,128),unequalB=inspect(128,0);
    require(near(unequalA.sourceCenter,unequalB.receiverCenter)&&near(unequalA.receiverCenter,unequalB.sourceCenter)&&std::abs(unequalA.halfWidth-unequalB.halfWidth)<.001f&&unequalA.safeJambs==unequalB.safeJambs,"unequal physical openings lost symmetric display aperture");
    auto a=inspect(9544,9528),b=inspect(9528,9544);
    require(a.safeJambs && b.safeJambs,"recorded portal lost clear jambs");
    require(near(a.sourceCenter,b.receiverCenter)&&near(a.receiverCenter,b.sourceCenter)&&std::abs(a.halfWidth-b.halfWidth)<.001f,"aperture moved across reciprocal charts");
    // Marker vertices on the two chart sides must register at handoff.
    DungeonRun left(root,137,1.4024894f,1.8f,9544,false),rightRun(root,137,1.4024894f,1.8f,9528,false);
    left.refreshArt();rightRun.refreshArt();
    const auto source=left.layout.room().entry;const auto target=rightRun.layout.room().exit;
    require(target.destination==9544,"recorded reciprocal marker gate missing");
    const Vec3 out=source.forward*-1.f,inward=target.forward*-1.f;
    const Vec3 across{out.z,0,-out.x},side{inward.z,0,-inward.x};
    auto marker=[&](const auto& mesh,const dungeon::Gate& g,Vec3 axis){
        std::vector<Vec3> found;
        for(const auto& v:mesh){const auto d=v.position-g.center;
            if(std::abs(v.color.x-.45f)<1e-5f && std::abs(v.color.y-.47f)<1e-5f && std::abs(v.color.z-.49f)<1e-5f &&
               std::abs(iron::dot(d,g.forward))<.15f && std::abs(iron::dot(d,axis))<a.halfWidth+1.f && d.y>-.1f && d.y<3.5f)
                found.push_back(v.position);
        }return found;
    };
    const auto l=marker(left.art.mesh,source,across),r=marker(rightRun.art.mesh,target,side);
    require(!l.empty() && l.size()==r.size(),"reciprocal boundary marker missing or duplicated");
    for(const auto& p:l){const auto d=p-source.center;
        const auto mapped=target.center+side*iron::dot(d,across)+inward*iron::dot(d,out)+Vec3{0,d.y,0};
        require(std::any_of(r.begin(),r.end(),[&](Vec3 q){return iron::length(q-mapped)<.003f;}),"boundary marker shifts at handoff");
    }
    auto previous=inspect(1,27),previousReverse=inspect(27,1);
    require(near(previous.sourceCenter,previousReverse.receiverCenter) && near(previous.receiverCenter,previousReverse.sourceCenter) && std::abs(previous.halfWidth-previousReverse.halfWidth)<.001f,"former fallback lost reciprocal aperture");
    auto fallback=inspect(58,59);
    require(!fallback.safeJambs,"no-jamb fallback fixture no longer exercises fallback");
    DungeonRun run(root,137,1.4024894f,1.8f,58,false);run.refreshArt();
    auto vista=std::find_if(run.art.vistas.begin(),run.art.vistas.end(),[](const auto& v){return v.destination==59;});
    require(vista!=run.art.vistas.end()&&near(vista->center,fallback.sourceCenter)&&std::abs(vista->halfWidth-fallback.halfWidth)<.001f,"fallback changed physical aperture");
    const auto sourceRoom=run.layout.room();
    const auto sourceGate=sourceRoom.exit;
    auto receiverLayout=run.layout;receiverLayout.enter(59);
    const auto receiverRoom=receiverLayout.room();
    const auto receiverGate=receiverRoom.entry;
    require(sourceGate.destination==59 && receiverGate.destination==58,"fallback gate pair changed");
    const Vec3 outward=sourceGate.forward,receiverInward=receiverGate.forward;
    const Vec3 fallbackAcross{outward.z,0,-outward.x},right{receiverInward.z,0,-receiverInward.x};
    for(const auto& v:run.art.mesh){const auto d=v.position-sourceGate.center;
        if(!(std::abs(v.color.x-.45f)<1e-5f && std::abs(v.color.y-.47f)<1e-5f && std::abs(v.color.z-.49f)<1e-5f &&
             std::abs(iron::dot(d,outward))<.12f && std::abs(iron::dot(d,fallbackAcross))<vista->halfWidth+.1f && d.y<1.95f))continue;
        // Rod vertices have thickness; evaluate the center of the actual side.
        const float lateral=iron::dot(d,fallbackAcross)<0?-fallback.edges[0]:fallback.edges[1];
        const auto p=sourceGate.center+fallbackAcross*lateral;
        const auto q=receiverGate.center+right*lateral;
        require(aperturePathClearance(sourceRoom,p)>=.48f && aperturePathClearance(receiverRoom,q)>=.48f,
                "fallback jamb blocks a route");
    }
}
int main(int argc,char** argv) try {
    if(argc!=2)throw std::runtime_error("Usage: check_dungeon_run ROOT");
    reciprocalVistaFixture(argv[1]);
    recordedVistaClearance(argv[1]);
    sharedApertureRegression(argv[1]);
    {
        Walkthrough w(argv[1]);w.scene.startDungeon(137,1,2);w.tick(2);
        const auto latch=w.scene.chestLatch().value();const auto before=w.scene.checkpoint();
        w.handWorld(1,latch,false);w.handWorld(1,latch,true);w.tick(30);
        const auto opened=w.scene.checkpoint();
        require(opened.at("items").size()>=before.at("items").size()+1 && opened.at("items").size()<=before.at("items").size()+2 && opened["dungeon"]["openedChests"]==Json::array({0}),"chest failed to release loot");
        w.scene.restore(opened);w.tick(2);w.handWorld(1,latch,false);w.handWorld(1,latch,true);
        require(w.scene.checkpoint().at("items").size()==opened.at("items").size(),"reloaded chest rerolled loot");
        const auto loot=opened.at("items").at(before.at("items").size());
        auto p=loot.at("position").get<std::array<float,3>>();
        w.handWorld(1,{p[0],p[1]+.035f,p[2]},false);w.handWorld(1,{p[0],p[1]+.035f,p[2]},true);
        auto taken=w.scene.checkpoint();
        bool picked=false;for(const auto& item:taken.at("items"))
            if(item.at("id")==loot.at("id") && item.at("place")=="hand" && item.at("slot")==1)picked=true;
        require(picked,"chest loot could not be collected");
    }
    hiddenJunctionNotice(argv[1]);continuousThreshold(argv[1]);serviceRooms(argv[1]);rosterAndDoorways(argv[1]);newDescent(argv[1]);mimicIncense(argv[1]);mimicChests(argv[1]);pairedDispensary(argv[1]);queuedDispensary(argv[1]);falseMirrorEncounter(argv[1]);annexMirrorSave(argv[1]);shatteredGlass(argv[1]);foldedLoot(argv[1]);backpackLantern(argv[1]);incenseLantern(argv[1]);deckCargo(argv[1]);ladderCheckpoint(argv[1]);protectedArrival(argv[1]);galleryEncounters(argv[1]);patrolCorners(argv[1]);combatSpacing(argv[1]);run(argv[1]);defeatAndReturn(argv[1]);lethalEncounter(argv[1]);dodgeEncounter(argv[1]);dodgeEncounter(argv[1],true);rangedTell(argv[1]);
    std::cout<<"Eight extended districts, chest and enemy loot, physical lamp handling, lift, checkpoints and combat clearance passed\n";
    return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
