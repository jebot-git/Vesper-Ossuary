#include "controls_scene.hpp"
#include "dungeon_layout.hpp"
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
        for(const char* id:{"watch_off","watch_on","salt_off","salt_on","pack_open","pack_close","stash","item_mercy_phial_pickup"})
            require(cues["audio/foley/"+std::string(id)+".wav"]==1,std::string("Unexpected cue count for ")+id);
    }
    void climbRoute(int chamber,float width,float depth,float& highest) {
        auto points=scene.physicalRoute();
        require(points.size()>=2,"no walking route");
        for(size_t i=0;i<points.size();++i){
            auto dest=points[i];
            require(std::abs(dest.x)<width*.5f && std::abs(dest.z)<depth*.5f,"route outside measured playspace");
            dest.y=1.66f;
            auto from=head.p;
            int steps=std::max(1,int(std::ceil(iron::length(dest-from)/.09f)));
            for(int k=1;k<=steps;++k) {
                head.p=k==steps?dest:from+(dest-from)*(float(k)/steps);tick();
                if(scene.chamber()!=chamber || scene.dungeonComplete())return;
                highest=std::max(highest,scene.worldView(head).p.y-head.p.y);
            }
            if(chamber==8 && i==1) {
                const auto low=scene.worldView(head);
                tick(85); // the rider's measured stage pose stays fixed during the lift
                require(scene.worldView(head).p.y-low.p.y>.8f,"pump cage did not carry the tracked view");
            } else tick();
            if(scene.chamber()!=chamber || scene.dungeonComplete())return;
            checkEmitter(1,LampKind::BlueSalt);
        }
    }
};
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
void defeatAndReturn(const char* root) {
    Walkthrough w(root);
    w.scene.startDungeon(72391,2.8f,2.15f,1);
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
        const auto barrelOffset=iron::rotate(rotation,{0,.139f,0});
        rotation=hands::align({0,0,-1},iron::unit(aim-grip-barrelOffset));
        w.inputs[1].grip->q=iron::compose(hands::inverse(eye.q),rotation);
        w.inputs[1].trigger=0;w.tick(12);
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
    const auto sound=Json::parse(std::ifstream(std::filesystem::path(root)/"audio/combat/index.json"));
    require(w.cues[sound.at("weapons").at("baroness_glass").at("fire").get<std::string>()]>0,"Tracked weapon emitted no shot");
    require(w.cues[sound.at("enemies").at("bridle_hound").at("death").get<std::string>()]==1,"Expected one positioned death cue");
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
    Walkthrough w(root);w.scene.startDungeon(137,5.f,5.f,1);
    w.head.p={0,1.66f,0};w.tick();
    auto eye=w.scene.worldView(w.head);
    auto centre=w.scene.residentCenter();
    require(w.scene.residentPresent() && std::hypot(eye.p.x-centre.x,eye.p.z-centre.z)>=1.24f,"resident overlaps initial tracked pose");
    auto save=w.scene.checkpoint();
    save["dungeon"]["wounds"]=Json::array({{{"room",1},{"hp",12},{"x",eye.p.x},{"z",eye.p.z},{"yaw",0}}});
    w.scene.restore(save);w.tick();centre=w.scene.residentCenter();
    require(w.scene.targetHealth()==12 && w.scene.residentPresent() && std::hypot(eye.p.x-centre.x,eye.p.z-centre.z)>=1.24f,"unsafe resident checkpoint restored over player");
    Walkthrough narrow(root);narrow.scene.startDungeon(137,.8f,.8f,1);narrow.tick(2);
    require(!narrow.scene.residentPresent(),"resident appeared inside the player on a narrow floor");
}
void galleryEncounters(const char* root){
    using Layout=dungeon::DungeonLayout;
    Walkthrough w(root);
    for(const auto [width,depth]:{dungeon::Playspace{1,2},dungeon::Playspace{2,1.5f},
                                 dungeon::Playspace{2.4f,2.4f},dungeon::Playspace{5,5}}){
        Layout layout(137,{width,depth});
        for(int district=0;district<8;++district){
            int previous=0;
            for(int room=Layout::roomId(district,0);room>=0 && Layout::district(room)==district;room=layout.nextRoom(room)){
                const auto [station,total]=layout.floorStation(room);
                require(station==++previous && station<=total,"forward threshold numbering skipped a station");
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
                    require(gap()>=1.2499f,"gallery resident inside arrival clearance in "+std::to_string(room));
                    require(layout.room().walkable(w.scene.residentCenter()),"gallery resident outside the walkable room");
                    w.tick(2);
                    require(gap()>=1.24f,"gallery patrol closed on the arrival in "+std::to_string(room)+
                        " at width "+std::to_string(width)+(returning?" returning":" entering")+", gap "+std::to_string(gap()));
                }
            }
        }
    }
}
void deckCargo(const char* root){
    using Layout=dungeon::DungeonLayout;
    Walkthrough w(root);
    const int room=Layout::roomId(0,10);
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
    stand(.54f);
    const auto second=lampPosition();
    require(iron::length(second-first)>.3f,"loose item did not ride the roller");
    const auto saved=w.scene.checkpoint();
    w.scene.restore(saved);w.tick(2);
    require(near(second,lampPosition()),"checkpoint moved cargo");
    w.handWorld(0,second+Vec3{0,.045f,0},false);
    w.handWorld(0,second+Vec3{0,.045f,0},true);
    require(!w.scene.checkpoint()["dungeon"].contains("deckCargo"),"could not retrieve cargo");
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
    // Start just short of the sill. The right hand is free in a fresh run.
    w.head.p=path[path.size()-2]+(path.back()-path[path.size()-2])*.48f;
    w.head.p.y=1.66f;w.tick(2);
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
void lethalEncounter(const char* root) {
    Walkthrough w(root);
    w.scene.startDungeon(824,2.8f,2.6f,19); // Warden in the viaduct
    auto route=w.scene.physicalRoute();
    w.head.p=route.front();w.head.p.y=1.66f;w.tick(2);
    auto save=w.scene.checkpoint();
    save["champion"]["health"]["current"]=1;
    w.scene.restore(save);w.tick(2);
    // Approach the resident along the chart without crossing its exit.
    for(size_t i=1;i<route.size();++i){
        auto to=route[i];
        if(i+1==route.size())to=route[i-1]+(to-route[i-1])*.57f;
        to.y=1.66f;auto from=w.head.p;
        int n=std::max(1,int(std::ceil(iron::length(from-to)/.08f)));
        for(int j=1;j<=n;++j){w.head.p=from+(to-from)*(float(j)/n);w.tick();}
    }
    w.tick(190);
    auto dead=w.scene.checkpoint();
    require(dead.at("champion").at("health").at("current")==0,"A committed unguarded Warden attack failed to kill the injured player");
    require(w.cues["audio/foley/hurt.wav"]>0,"Lethal damage emitted no player cue");
    for(const auto& item:dead.at("items"))require(item.at("place")!="hand","Dead player retained a held item");
    w.scene.restore(dead);w.tick(6);
    require(w.scene.checkpoint().at("champion").at("health").at("current")==0,"Dead checkpoint revived player");
}
void run(const char* root) {
    constexpr uint32_t routeSeed=72391;
    constexpr float width=2.8f,depth=2.15f;
    Walkthrough walker(root);
    walker.scene.startDungeon(routeSeed,width,depth);walker.tick(2);
    // This route fixture carries two lamps and never fights. Resume a run whose
    // new patrols were already cleared. Combat and new arrivals run separately.
    auto explored=walker.scene.checkpoint();
    dungeon::DungeonLayout layout(routeSeed,{width,depth});
    for(int i=0;i<dungeon::DungeonLayout::roomIdLimit;++i)
        if(layout.containsRoom(i) && i>=24 && layout.residentRoom(i))explored["dungeon"]["cleared"].push_back(i);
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
        require(scene.soundBed()=="audio/foley/district_"+std::to_string(dungeon::DungeonLayout::district(i))+".wav","Wrong district bed");
        styles.insert(scene.districtName());
        const auto fwd=iron::rotate(scene.worldView(walker.head).q,{0,0,-1});
        chartYaws.insert(static_cast<int>(std::lround(std::atan2(-fwd.x,-fwd.z)/(iron::pi*.5f))));
        walker.checkEmitter(1,LampKind::BlueSalt);
        auto rev=scene.geometryRevision();
        walker.climbRoute(i,width,depth,highest);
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
    for(const char* cue:{"gate","lift_start","lift_dock","descent_complete","step_wood_1","step_iron_2","step_stone_3"})
        require(walker.cues["audio/foley/"+std::string(cue)+".wav"]>0,std::string("No route cue ")+cue);
    auto completed=walker.scene.checkpoint();
    walker.scene.startDungeon(91,width,depth);walker.tick();
    walker.scene.restore(completed);walker.tick();
    require(walker.scene.dungeonComplete() && walker.scene.chamber()==23,"completion lost after restore");
}
}
int main(int argc,char** argv) try {
    if(argc!=2)throw std::runtime_error("Usage: check_dungeon_run ROOT");
    {
        Walkthrough w(argv[1]);w.scene.startDungeon(137,1,2);w.tick(2);
        const auto latch=w.scene.chestLatch().value();const auto before=w.scene.checkpoint();
        w.handWorld(1,latch,false);w.handWorld(1,latch,true);w.tick(30);
        const auto opened=w.scene.checkpoint();
        require(opened.at("items").size()==before.at("items").size()+2 && opened["dungeon"]["openedChests"]==Json::array({0}),"chest failed to release two items");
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
    backpackLantern(argv[1]);deckCargo(argv[1]);ladderCheckpoint(argv[1]);protectedArrival(argv[1]);galleryEncounters(argv[1]);run(argv[1]);defeatAndReturn(argv[1]);lethalEncounter(argv[1]);
    std::cout<<"Eight extended districts, chest and enemy loot, physical lamp handling, lift, checkpoints and combat clearance passed\n";
    return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
