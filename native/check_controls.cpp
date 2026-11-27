#include "controls_scene.hpp"
#include "controls_art.hpp"
#include "save_slot.hpp"
#include <iostream>
using namespace vesper;
using namespace vesper::vr;
namespace {
void require(bool ok,const char* message){if(!ok) throw std::runtime_error(message);}
struct Trace {
    ControlsScene scene;
    hands::Pose head{{0,1.66f,0},{}};
    std::array<hands::Input,2> input{};
    explicit Trace(const char* root):scene(root){
        input[0].grip=hands::Pose{{-.3f,1.29f,-.4f},{}};
        input[1].grip=hands::Pose{{.3f,1.29f,-.4f},{}};
        tick();
    }
    void tick(int n=1,bool menu=false){while(n--)scene.frame(1.f/90,head,input,menu);}
    void hand(int h,iron::Vec3 p,bool down){input[h].grip->p=p;input[h].squeeze=down;tick();}
    Json item(const std::string& key){
        auto snapshot=scene.checkpoint();
        for(const auto& x:snapshot.at("items"))if(x.at("key")==key)return x;
        throw std::runtime_error("missing "+key);
    }
    void where(const std::string& key,const std::string& place,int slot){
        auto i=item(key);
        require(i.at("place")==place && i.at("slot")==slot,"wrong physical item location");
    }
};
}
int main(int argc,char** argv) try {
    if(argc!=2)throw std::runtime_error("Usage: check_controls ROOT");
    {
        Trace menu(argv[1]);
        auto& scene=menu.scene;scene.startDungeon(137,1,2);menu.tick();menu.tick(1,true);menu.tick();
        auto select=[&](int row){
            // Controller aim is independent of the equipped grip pose.
            menu.input[1].aim=hands::Pose{menu.head.p+iron::Vec3{0,.126f-.05f*row,0},{}};
            menu.input[1].trigger=0;menu.tick();
            menu.input[1].trigger=1;menu.tick();
        };
        require(!scene.batches()[menuBatch].empty(),"pause menu was not drawn");
        select(2);select(0);require(scene.soundGain()==.75f,"volume adjustment");
        select(2);require(scene.soundMuted(),"sound option did not mute");
        menu.tick(8);require(scene.soundMuted(),"held trigger repeated menu action");
        select(3);select(3);require(scene.takeMenuAction()==MenuAction::Save,"save option");
        auto slot=std::filesystem::temp_directory_path()/("vesper-menu-"+std::to_string(getpid())+".json");
        require(!readSlot(slot,scene),"expected empty slot");
        writeSlot(slot,scene);
        select(1);select(1);menu.tick();require(scene.chamber()==3 && !scene.soundPaused(),"next floor");
        menu.input[1].trigger=0;menu.tick();menu.tick(1,true);menu.tick();
        select(4);require(scene.takeMenuAction()==MenuAction::Load,"load option");
        require(readSlot(slot,scene) && scene.chamber()==0,"load did not restore saved floor");
        menu.tick();writeSlot(slot,scene);require(readSlot(slot,scene),"slot overwrite");
        const auto before=scene.checkpoint();
        std::ofstream(slot)<<"{";
        bool rejected=false;
        try{readSlot(slot,scene);}catch(const Json::parse_error&){rejected=true;}
        require(rejected && scene.checkpoint()==before,"corrupt slot changed the live run");
        std::filesystem::remove(slot);
        menu.tick();select(1);select(2);require(scene.takeMenuAction()==MenuAction::Redraw,"define floor option");
        select(3);select(5);require(scene.takeMenuAction()==MenuAction::Quit,"quit option");
    }
    {
        Trace crossing(argv[1]);
        auto& scene=crossing.scene;
        scene.startDungeon(137,2,1.5f);crossing.tick(2);
        const auto eye=scene.worldView(crossing.head);
        const auto hipOffset=iron::rotate(hands::inverse(eye.q),scene.hipPosition(1)-eye.p);
        crossing.hand(1,crossing.head.p+hipOffset,true);
        crossing.hand(1,crossing.head.p+iron::Vec3{.19f,-.14f,.11f},false);
        crossing.where("baroness_glass","hand",1);
        const auto route=scene.physicalRoute();
        for(auto next:route){
            if(scene.chamber()!=0)break;
            next.y=crossing.head.p.y;
            const auto from=crossing.head.p;
            const int steps=std::max(1,int(std::ceil(iron::length(next-from)/.06f)));
            for(int j=1;j<=steps && scene.chamber()==0;++j){
                crossing.head.p=from+(next-from)*(float(j)/steps);
                crossing.hand(1,crossing.head.p+iron::Vec3{.19f,-.14f,.11f},false);
            }
        }
        crossing.tick(4);
        require(scene.chamber()!=0,"equipped grip test never crossed a gate");
        crossing.where("baroness_glass","hand",1);
    }
    {
        Trace armour(argv[1]);
        const auto original=armour.scene.checkpoint();
        ControlsArt art(argv[1]);
        for(const auto part:{"head","body","arms","legs"}){
            const std::string key="rook_courier/"+std::string(part);
            auto snapshot=original;
            for(auto& item:snapshot["items"])if(item["key"]=="rook_courier/body"){
                item["key"]=key;item["place"]="ground";item["slot"]=0;item["position"]={.7f,0.f,-.72f};
            }
            armour.scene.restore(snapshot);armour.input[1].squeeze=0;armour.tick(3);
            const std::string asset="armour/assets/"+key+".glb";
            const auto pose=art.onGround(asset,{.7f,0,-.72f},true);
            iron::WorldMesh visible;
            art.drawAtSize(visible,asset,pose);
            auto edge=std::max_element(visible.begin(),visible.end(),[&](const auto& a,const auto& b){
                return iron::length(a.position-pose.p)<iron::length(b.position-pose.p);
            });
            armour.hand(1,edge->position,true);
            armour.where(key,"hand",1);
        }
    }
    {
        Trace blade(argv[1]);
        ControlsArt art(argv[1]);
        const auto original=blade.scene.checkpoint();
        for(int h=0;h<2;++h){
            auto saved=original;
            for(auto& i:saved["items"])if(i["key"]=="baroness_glass"){
                i["key"]="sainted_sabre";i["place"]="hand";i["slot"]=h;
            }
            blade.scene.restore(saved);
            auto& hand=*blade.input[h].grip;
            hand.q=iron::angles(.4f,-.1f,.3f);
            blade.tick(3);blade.tick(1,true);
            // In the neutral sabre grip the negative-X edge faces forward.
            // Pausing leaves the real tracked mount visible without spring lag.
            const float pitch=44*iron::pi/180;
            const auto roll=hands::axisAngle({0,std::cos(pitch),-std::sin(pitch)},-iron::pi/2);
            iron::WorldMesh expected;
            art.draw(expected,"assets/weapons/sainted_sabre.glb",{hand.p,iron::compose(hand.q,roll)});
            const auto& batch=blade.scene.batches()[0];
            bool found=false;
            for(size_t i=0;i+expected.size()<=batch.size() && !found;++i){
                found=true;
                for(size_t j=0;j<expected.size();j+=13)
                    if(iron::length(batch[i+j].position-expected[j].position)>.0002f){found=false;break;}
            }
            require(found,"sabre cutting edge sideways in tracked hand");
            blade.tick();blade.tick(1,true);blade.tick();
        }
    }
    Trace t(argv[1]);
    {
        Trace carry(argv[1]);
        auto damaged=carry.scene.checkpoint();damaged["champion"]["health"]["current"]=20;
        carry.scene.restore(damaged);carry.tick();
        const auto shoulder=carry.scene.shoulderPosition(0);
        carry.hand(0,shoulder,true);carry.hand(0,{-.21f,1.43f,-.44f},true);
        auto vial=carry.scene.slotPosition(0);
        carry.hand(1,vial,true);carry.where("mercy_phial","hand",1);
        carry.hand(1,{.32f,1.70f,.25f},true);carry.where("mercy_phial","pack",0);
        carry.hand(1,vial,false);carry.hand(1,vial,true);
        const iron::Vec3 mouth={0,1.51f,-.075f};
        carry.hand(1,mouth,true);carry.where("mercy_phial","hand",1);
        carry.hand(1,{.22f,1.34f,-.45f},true);
        carry.input[1].trigger=1;carry.tick();carry.where("mercy_phial","hand",1);
        carry.input[1].trigger=0;carry.tick();carry.hand(1,mouth,true);
        const auto used=carry.scene.checkpoint();
        for(const auto& item:used.at("items"))require(item.at("key")!="mercy_phial","prepared dose not swallowed");
        require(used.at("champion").at("health").at("current")==38,"dose not applied exactly once");
        carry.hand(0,{-.30f,1.71f,.28f},true);
        require(!carry.scene.backpackOpen(),"sack did not reseat while carried over shoulder");
        carry.tick(1,true);require(carry.scene.soundPaused(),"menu failed to pause");
        carry.scene.trackingLost();carry.tick(4,true);
        require(carry.scene.soundPaused(),"held menu escaped pause on focus regain");
    }
    auto& s=t.scene;
    t.hand(0,s.shoulderPosition(0),false);t.input[0].trigger=1;t.tick();
    require(!s.backpackOpen(),"trigger grabbed backpack");t.input[0].trigger=0;t.tick();
    t.hand(0,s.shoulderPosition(0),true);
    t.hand(0,{-.19f,1.48f,-.46f},true);t.tick(3);
    t.hand(0,{-.19f,1.48f,-.46f},false);
    require(s.backpackOpen(),"shoulder draw failed");
    require(s.batches()[3].size()>1000 && s.batches()[3].size()%3==0,"bare skin layer lost");
    require(s.batches()[4].size()>300,"textured sack missing");
    t.hand(1,s.slotPosition(1),true);
    t.where("gilded_scarab/arms","hand",1);
    t.hand(1,s.dollPosition(BodyPart::Arms),false);t.where("gilded_scarab/arms","worn",2);
    require(!s.batches()[1].empty(),"no armour in scene");
    t.hand(1,s.slotPosition(0),true);t.hand(1,{.4f,.22f,-.58f},false);
    t.where("mercy_phial","ground",0);t.tick(60);
    auto loc=t.item("mercy_phial").at("position").get<std::array<float,3>>();
    require(loc[1]<.06f,"drop did not fall");
    t.hand(1,{loc[0],loc[1],loc[2]},true);t.hand(1,s.shoulderPosition(1),false);
    t.where("mercy_phial","pack",0);
    // Exchange a packed two-handed weapon with the doll's occupied holster.
    t.hand(1,s.slotPosition(3),true);t.hand(1,s.dollHolsterPosition(0),false);
    t.where("bone_ladder","hip",0);t.where("sainted_sabre","hand",1);
    t.hand(1,s.dollHolsterPosition(0),true);t.where("sainted_sabre","hip",0);
    t.hand(1,s.slotPosition(3),false);
    t.hand(1,s.slotPosition(3),true);t.where("bone_ladder","pack",3);
    t.hand(1,{.3f,1.22f,-.45f},false);
    auto save=s.checkpoint();
    s.restore(save);t.tick();
    require(s.checkpoint()==save && !s.backpackOpen(),"checkpoint lost a physical item");
    for(int h=0;h<2;++h){t.hand(h,s.hipPosition(h),true);t.hand(h,{h?.27f:-.27f,1.1f,-.39f},false);}
    t.where("sainted_sabre","hand",0);t.where("baroness_glass","hand",1);
    auto hp=s.targetHealth();
    // Aim the pistol's grip-local muzzle at the Warden. Held trigger fires once.
    constexpr iron::Vec3 aim{-.84f,1.021f,-.55f};
    t.hand(1,aim,true);t.tick(45);require(s.targetHealth()==hp,"grip fired weapon");
    t.hand(1,aim,false);t.input[1].trigger=1;
    bool visibleShot=false;
    for(int frame=0;frame<41;++frame){
        t.tick();
        const auto& shot=s.batches()[playerEffectBatch];
        if(shot.empty())continue;
        require(shot.size()==6,"pistol projectile must draw one sprite");
        const auto edge=shot[1].position-shot[0].position;
        require(std::abs(iron::length(edge)-.24f)<.001f && shot[0].u<shot[1].u,"pistol sprite size or atlas coordinates");
        visibleShot=true;
    }
    require(visibleShot && s.batches()[playerEffectBatch].empty(),"pistol sprite lifetime did not follow projectile");
    require(s.targetHealth()<hp,"no damage from trigger shot");
    hp=s.targetHealth();t.tick(140);require(s.targetHealth()==hp,"held trigger repeated");
    s.trackingLost();t.tick(18);require(s.targetHealth()==hp,"tracking reacquisition fired");
    t.input[1].trigger=0;t.tick();t.tick(1,true);t.tick();
    t.input[1].trigger=1;t.tick();t.tick(45);require(s.targetHealth()==hp,"menu leaked a shot");
    t.tick(1,true);t.tick();
    int guard=s.targetGuard();
    // Move into physical reach, settle the blade beside the target, then sweep.
    t.head.p={-.48f,1.66f,-.55f};
    t.hand(0,{-1.18f,.65f,-.86f},false);t.tick(50);
    for(int frame=1;frame<=24;++frame)
        t.hand(0,{-1.18f+.7f*frame/24,.65f,-.86f},false);
    t.tick(14);
    require(s.targetGuard()<guard,"deliberate sword sweep failed to engage guard");
    Trace climb(argv[1]);
    climb.head.p={0,1.66f,-1.04f};
    const iron::Vec3 rung{.18f,1.7f,-1.53f};
    climb.hand(1,rung,false);climb.hand(1,rung,true);climb.tick();
    for(int i=1;i<=18;++i) climb.hand(1,rung-iron::Vec3{0,.012f*i,0},true);
    require(climb.scene.offset().y>.18f,"empty-hand grip did not engage climb");
    climb.input[1].squeeze=0;climb.tick(90);
    require(std::abs(climb.scene.offset().y)<.015f,"did not land after release");
    // Switch from Touch to an optical hand already pinched at a holster.
    // Only a subsequent open-and-pinch may draw its weapon.
    Trace optical(argv[1]);hands::Skeleton rig((std::filesystem::path(argv[1])/"player/rig.json").string());
    auto& left=optical.input[0];left.grip.reset();
    for(int i=0;i<hands::XrJoints;++i)
        left.optical[i]={{rig.rest[0][i],rig.opticalBind[0][i]},true,true};
    auto wrist=hands::solve(rig,hands::Side::Left,left,optical.head.p,0).weaponGrip.p;
    auto shift=optical.scene.hipPosition(0)-wrist;
    for(auto& j:left.optical)j.pose.p=j.pose.p+shift;
    auto& thumb=left.optical[hands::ThumbTip].pose.p;
    auto& index=left.optical[hands::MiddleTip].pose.p;
    thumb=index;optical.tick();optical.where("sainted_sabre","hip",0);
    thumb=index+iron::Vec3{.06f,0,0};optical.tick();
    thumb=index;optical.tick();optical.where("sainted_sabre","hand",0);
    Trace rifle(argv[1]);
    auto rifleKit=rifle.scene.checkpoint();
    for(auto& item:rifleKit["items"])if(item["key"]=="baroness_glass"){
        item["key"]="abbey_positive";item["place"]="hand";item["slot"]=1;
    }
    rifle.scene.restore(rifleKit);rifle.tick(3);
    const auto manifest=Json::parse(std::ifstream(std::filesystem::path(argv[1])/"audio/combat/index.json"));
    const std::string shot=manifest.at("weapons").at("abbey_positive").at("fire");
    auto fired=[&]{
        rifle.scene.takeSounds();
        rifle.input[1].trigger=1;rifle.tick(34);
        rifle.input[1].trigger=0;rifle.tick(90);
        const auto sounds=rifle.scene.takeSounds();
        return std::any_of(sounds.begin(),sounds.end(),[&](const auto& e){return e.path==shot;});
    };
    // This rifle's socket is 33 cm forward of the grip. Its unbraced barrel
    // hangs below the pointing axis, so take the fore-end where it is drawn.
    const auto fore=rifle.input[1].grip->p+iron::Vec3{0,-.085f,-.31f};
    rifle.hand(0,fore,false);require(!fired(),"proximity alone braced long gun");
    rifle.hand(0,fore,true);require(fired(),"held fore-end did not steady long gun");
    rifle.hand(0,fore,false);require(!fired(),"released forward grip stayed stable");
    std::cout<<"Backpack draw, doll equip, drop, pickup, shoulder stash, dual draw, firing and focus gates passed\n";
    return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
