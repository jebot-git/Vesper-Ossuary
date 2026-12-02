#include "weapon_motion.hpp"
#include "controls_scene.hpp"
#include "relic_weapons.hpp"
#include "combat_fx.hpp"
#include "combat_cadence.hpp"
#include "controls_art.hpp"
#include "room_feature_art.hpp"
#include "melee_cue.hpp"
#include "injury_encounter.hpp"
#include "save_slot.hpp"
#include "ranged_workings.hpp"
#include "polearm_spin.hpp"
#include "rifle_handling.hpp"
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
        using namespace cadence;
        require(!crossed(.59,.01) && crossed(.60,.01) && !crossed(.60,0),"beat crossing or paused clock");
        for(float frame:{6.f,18.f,42.f,75.f}){
            const double windup=frame/30./attackRate(frame);
            require(windup>=1.2-1e-5 && std::abs(windup/beat-std::round(windup/beat))<1e-4,"attack windup is not beat aligned");
        }
        require(answerWindow(.3)>=1.2 && answerWindow(1.3)>=1.3,"counter window shortened");
        require(volleyDelay(.31f)>=.31f && volleyDelay(.31f)<.61f,"volley subdivision");
        iron::WorldMesh catchMesh,hazardMesh,moved;
        const iron::Vec3 pos{1,2,3},shift{.4f,.2f,-.3f};
        combatfx::projectile(catchMesh,pos,{0,0,-1},.3f,.1f,true,"catch");
        combatfx::projectile(hazardMesh,pos,{0,0,-1},.3f,.1f,false,"hazard");
        combatfx::projectile(moved,pos+shift,{0,0,-1},.3f,.1f,true,"catch");
        require(!catchMesh.empty() && !hazardMesh.empty() && catchMesh.size()==moved.size(),"missing 3D projectile geometry");
        require(catchMesh.size()!=hazardMesh.size() || catchMesh.front().color.y!=hazardMesh.front().color.y,"catch and hazard look identical");
        bool volume=false;
        for(size_t i=2;i<catchMesh.size() && !volume;++i){
            const auto normal=iron::cross(catchMesh[1].position-catchMesh[0].position,catchMesh[i].position-catchMesh[0].position);
            if(iron::length(normal)<1e-8f)continue;
            for(const auto& v:catchMesh)if(std::abs(iron::dot(normal,v.position-catchMesh[0].position))>1e-8f){volume=true;break;}
        }
        require(volume,"projectile is flat rather than volumetric");
        for(size_t i=0;i<catchMesh.size();++i){
            require(catchMesh[i].textured==3 && iron::length(moved[i].position-catchMesh[i].position-shift)<1e-4f,"projectile is not fixed in world space");
        }
        iron::WorldMesh angled;
        combatfx::projectile(angled,pos,{1,0,0},.3f,.1f,true,"catch",12.f,{0,0,1});
        require(angled.size()>=216,"grazing projectile missing outline or tail");
        float minX=1e9f,maxX=-1e9f,minY=1e9f,maxY=-1e9f,maxDepth=0;
        for(size_t i=0;i<144;++i){const auto d=angled[i].position-pos;
            minX=std::min(minX,d.x);maxX=std::max(maxX,d.x);minY=std::min(minY,d.y);maxY=std::max(maxY,d.y);maxDepth=std::max(maxDepth,std::abs(d.z));}
        require(minX<-.1f && maxX>.1f && minY<-.1f && maxY>.1f && maxDepth<.03f,"grazing projectile outline not facing viewer around its true centre");
        float tailX=1e9f;for(size_t i=144;i<angled.size();++i)tailX=std::min(tailX,angled[i].position.x-pos.x);
        require(tailX<-.15f,"grazing projectile tail does not trail flight");
        iron::WorldMesh close;
        combatfx::projectile(close,pos,{1,0,0},.3f,.1f,true,"catch",12.f,{0,0,.10f});
        require(close.size()>=144,"near-eye projectile missing outline geometry");
        float closeRadius=0;for(size_t i=0;i<144;++i){const auto d=close[i].position-pos;closeRadius=std::max(closeRadius,std::hypot(d.x,d.y));}
        require(closeRadius<.04f && closeRadius>.02f,"near-eye incoming marker is not bounded around its collision center");
        iron::WorldMesh impact;
        combatfx::impact(impact,pos,{1,0,0},.1f,.5f,"player_parry");
        require(!impact.empty() && impact.size()<1000,"missing or unbounded parry geometry");
        impact.clear();combatfx::impact(impact,pos,{1,0,0},.5f,.5f,"player_parry");
        require(impact.empty(),"impact outlived its duration");
    }

    {
        Trace honing(argv[1]);
        auto save=honing.scene.checkpoint();
        auto& rows=save["items"];
        for(auto& item:rows){
            if(item["place"]=="hand"){item["place"]="ground";item["slot"]=0;}
            if(item["key"]=="sainted_sabre"){
                item["place"]="hand";item["slot"]=0;item["durability"]=27;
            }
        }
        rows.push_back({{"id",9091},{"key","sharpening_stone"},{"place","hand"},
                        {"slot",1},{"position",{0,0,0}}});
        honing.scene.restore(save);
        honing.hand(0,{-.20f,1.35f,-.45f},false);
        honing.hand(1,{-.13f,1.35f,-.45f},false);
        honing.input[1].trigger=1;honing.tick(3);
        require(honing.item("sainted_sabre").at("durability")==67,"physical sharpening failed");
        const auto result=honing.scene.checkpoint();
        for(const auto& item:result["items"])require(item["id"]!=9091,"spent stone survived");
    }
    {
        PhysicalRoom room{{},{{"TABLE",{{1,0,0},{1.5f,0,0},{1.5f,0,1},{1,0,1}},0,.72f}}};
        Vec3 center{-.4f,0,.1f};
        auto anchors=roomFeatureArt(room,center);
        Trace player(argv[1]);
        player.scene.startDungeon(137,2,1.5f);
        player.scene.setPhysicalRoom(room,center);
        require(!anchors.empty(),"Mapped tabletop disappeared");
        for(float x:{0.f,.12f}){
            player.head.p.x=x;player.tick();
            auto& batch=player.scene.batches()[wardBatch];
            require(batch.size()>=anchors.size(),"Mapped surfaces missing from dungeon");
            for(size_t i=0;i<anchors.size();++i){
                const auto tracked=player.scene.worldView({anchors[i].position,{}}).p;
                require(length(tracked-batch[i].position)<.0001f,"Physical feature drifted from tracked pose");
            }
        }
        player.scene.clearPhysicalRoom();
    }
    {
        // Looking east after a portal, right is +Z and an inward thrust is +X.
        const melee::Plane plane({4,1,-2},{6,1,-2});
        const Vec3 center{4.36f,1,-2},axis=plane.direction({1,0,0});
        require(iron::dot(axis,{0,0,1})>.999f && iron::dot(plane.direction({0,0,1}),{1,0,0})>.999f,
                "marks kept the original chamber heading");
        require(melee::meetsGuard(center,axis,center+axis*.1f,center-axis*.1f,.08f,32),
                "reversed blade did not parry the displayed line");
        require(!melee::meetsGuard(center,axis,center-Vec3{0,.1f,0},center+Vec3{0,.1f,0},.08f,32),
                "wrong guard direction blocked");
        auto away=center+Vec3{.25f,0,0};
        require(!melee::meetsGuard(center,axis,away-axis*.1f,away+axis*.1f,.08f,32),
                "parallel blade outside the indicated position blocked");
        const auto tuning=Json::parse(std::ifstream(std::filesystem::path(argv[1])/"combat/player-weapons.json"))
            .at("actionSets").at("melee");
        const float angle=tuning.at("guardToleranceDeg"),radius=tuning.at("guardContactRadiusM");
        for(float offset:{-.5f,.5f}){
            const float radians=(angle+offset)*iron::pi/180;
            const auto blade=axis*std::cos(radians)+Vec3{0,std::sin(radians),0};
            require(melee::meetsGuard(center,axis,center-blade*.23f,center+blade*.23f,radius,angle)==(offset<0),
                    "indicated blade angle boundary mismatch");
            const auto grip=center+plane.forward*(radius+offset*.01f);
            require(melee::meetsGuard(center,axis,grip-axis*.1f,grip+axis*.1f,radius,angle)==(offset<0),
                    "indicated blade position boundary mismatch");
        }
        WorldMesh mesh;
        melee::guard(mesh,center,axis,plane,1,false);
        melee::counter(mesh,center,axis,plane);
        melee::counter(mesh,center,plane.forward,plane);
        melee::evade(mesh,center,plane,.5f,0,false,plane.right);
        melee::volley(mesh,center,plane,.5f);
        WorldMesh sight;
        melee::weakpoint(sight,center,plane,0);
        require(!sight.empty() && std::all_of(sight.begin(),sight.end(),[&](const auto& v){
            return iron::length(v.position-center)>.10f;
        }),"weak-point tracery occluded the central aim aperture");
        require(!mesh.empty() && std::all_of(mesh.begin(),mesh.end(),[](const auto& v){
            return (v.textured==3 || v.textured<0) && std::isfinite(v.position.x+v.position.y+v.position.z);
        }),"dark-room cues lost emission or contain invalid vertices");
    }
    {
        for(float yaw:{0.f,2.1f,-2.85f})for(float pitch:{0.f,-1.50f,1.49f}){
            const hands::Pose head{{2,.68f,-3},iron::angles(yaw,pitch,.33f)};
            const melee::Plane plane(head);
            const auto center=melee::guideCenter(head);
            const auto reachable=melee::contactCenter(head,0.f);
            require(reachable.y>=.48f && length(reachable-head.p)<.70f,"low guard outside physical reach or floor clearance");
            WorldMesh cues;
            for(Vec3 local: {Vec3{0,1,0},Vec3{1,0,0},Vec3{.707f,.707f,0}}){
                melee::guard(cues,center,plane.direction(local),plane,.9f,false,false,true);
                melee::counter(cues,center,plane.direction(local),plane,true);
            }
            melee::counter(cues,center,plane.forward,plane,true);
            for(auto axis:{plane.forward,plane.right,plane.up})
                melee::evade(cues,center,plane,.3f,.7f,false,axis);
            for(float eye:{-.034f,.034f})for(const auto& v:cues){
                const auto p=rotate(hands::inverse(head.q),v.position-head.p)-Vec3{eye,0,0};
                require(-p.z>.43f && std::abs(p.x)<-.69f*p.z && std::abs(p.y)<-.69f*p.z,
                    "instruction clipped the inner 35 degrees of a stereo eye during a head turn");
            }
        }
        for(int hz:{60,72,90,120})for(float sign:{-1.f,1.f}){
            DodgeLean lean;lean.begin({0,1.66f,0},{1,0,0});
            lean.sample({0,1.38f,-.4f});
            require(lean.progress==0,"vertical or forward movement qualified a sideways dodge");
            for(int frame=0;frame<hz/2;++frame)
                lean.sample({sign*frame*.44f/hz,1.66f,-.02f});
            lean.sample({0,1.66f,0}); // Return before impact.
            require(lean.clear() && lean.progress==sign,"physical lean lost on the way back from the dodge");
        }
    }
    {
        Trace menu(argv[1]);
        auto& scene=menu.scene;scene.startDungeon(137,1,2);menu.tick();menu.tick(1,true);menu.tick();
        auto select=[&](int row){
            // Controller aim is independent of the equipped grip pose.
            menu.input[1].aim=hands::Pose{menu.head.p+iron::Vec3{0,.126f-.05f*row,0},{}};
            menu.input[1].trigger=0;menu.tick();
            menu.input[1].trigger=1;menu.tick();
        };
        const auto& pause=scene.batches()[menuBatch];
        require(!pause.empty() && std::all_of(pause.begin(),pause.end(),[](const auto& v){
            return v.textured<0 && v.textured>=-lettering::layers;
        }),"pause menu must contain only transparent Gothic glyphs");
        menu.input[1].aim=hands::Pose{menu.head.p+iron::Vec3{0,.126f,0},{}};
        menu.tick();
        const auto hasCaret=[&](char sign){
            return std::any_of(pause.begin(),pause.end(),[&](const auto& v){
                return v.textured==-1-lettering::index(sign) && v.color.x<v.color.y;
            });
        };
        require(hasCaret('>') && hasCaret('<'),"pointing at a menu row lost the illuminated focus marks");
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
        scene.startDungeon(137,2,1.5f,0,std::nullopt);crossing.tick(2);
        const auto eye=scene.worldView(crossing.head);
        const auto hipOffset=iron::rotate(hands::inverse(eye.q),scene.hipPosition(1)-eye.p);
        crossing.hand(1,crossing.head.p+hipOffset,true);
        crossing.hand(1,crossing.head.p+iron::Vec3{.19f,-.14f,.11f},false);
        crossing.where("baroness_glass","hand",1);
        const auto bagEye=scene.worldView(crossing.head);
        const auto shoulderOffset=iron::rotate(hands::inverse(bagEye.q),scene.shoulderPosition(0)-bagEye.p);
        crossing.hand(0,crossing.head.p+shoulderOffset,false);
        crossing.hand(0,crossing.head.p+shoulderOffset,true);
        require(scene.backpackOpen(),"dungeon shoulder draw did not open the backpack");
        const auto dropPoint=crossing.head.p+iron::Vec3{-.25f,-.35f,-.45f};
        crossing.hand(0,dropPoint,true);
        crossing.hand(0,dropPoint,false);
        require(scene.backpackOpen(),"putting down the backpack closed it before the gate");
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
        require(!scene.backpackOpen(),"crossing left the dropped backpack behind");
        crossing.where("baroness_glass","hand",1);
    }
    {
        Trace armour(argv[1]);
        const auto original=armour.scene.checkpoint();
        ControlsArt art(argv[1]);
        for(const auto part:{"head","body","arms","legs"}){
            const std::string key="gutter_lamplighter/"+std::string(part);
            auto snapshot=original;
            for(auto& item:snapshot["items"])if(item["key"]=="candle_novice/body"){
                item["key"]=key;item["place"]="ground";item["slot"]=0;item["position"]={.7f,0.f,-.72f};
            }
            armour.scene.restore(snapshot);armour.input[1].squeeze=0;armour.tick(3);
            const std::string asset="armour/assets/"+key+".glb";
            const auto pose=art.onGround(asset,{.7f,0,-.72f},true);
            iron::WorldMesh visible;
            art.drawAtSize(visible,asset,pose);
            auto hasArmourSurface=[&]{
                const auto& batch=armour.scene.batches()[armourBatch];
                return std::search(batch.begin(),batch.end(),visible.begin(),visible.end(),[](const auto& a,const auto& b){
                    return a.u==b.u && a.v==b.v && a.color.x==b.color.x && a.color.y==b.color.y && a.color.z==b.color.z;
                })!=batch.end();
            };
            require(hasArmourSurface(),"dropped armour lost its atlas");
            auto edge=std::max_element(visible.begin(),visible.end(),[&](const auto& a,const auto& b){
                return iron::length(a.position-pose.p)<iron::length(b.position-pose.p);
            });
            armour.hand(1,edge->position,true);
            armour.where(key,"hand",1);
            require(hasArmourSurface(),"held armour lost its atlas");
        }
    }
    {
        Trace blade(argv[1]);
        blade.scene.setRhythmEnabled(true);
        RelicWeapons library(argv[1]);
        const auto* model=library.get("sainted_sabre");
        require(model,"missing PSX sabre");
        RelicBatches local;
        model->draw(local,0,[](Vec3 p){return p;},[](Vec3,Vec3 n){return n;});
        require(local.meshes.size()==1,"unexpected sabre surface layout");
        const auto& [skin,mesh]=*local.meshes.begin();
        auto edge=mesh.end();
        for(auto it=mesh.begin();it!=mesh.end();++it){
            const auto p=it->position;
            if(p.z<-.25f && p.z>-.40f && (edge==mesh.end() || p.y>edge->position.y))edge=it;
        }
        require(edge!=mesh.end() && edge->position.y>.025f,"sabre cutting-edge landmark missing");
        const auto original=blade.scene.checkpoint();
        for(int h=0;h<2;++h){
            auto save=original;
            for(auto& item:save["items"])if(item["key"]=="baroness_glass"){
                item["key"]="sainted_sabre";item["place"]="hand";item["slot"]=h;
            }
            blade.scene.restore(save);
            auto& hand=*blade.input[h].grip;
            hand.q=iron::angles(h?.4f:-.5f,-.1f,.3f);
            blade.tick(3);blade.tick(1,true);
            const auto& batches=blade.scene.relicBatches();
            auto it=batches.find(skin);require(it!=batches.end(),"held PSX sabre missing");
            require(it->second.size()>=mesh.size(),"held sabre mesh truncated");
            const auto base=it->second.size()-mesh.size();
            const auto edgeIndex=std::size_t(edge-mesh.begin());
            auto spine=mesh.end();
            for(auto v=mesh.begin();v!=mesh.end();++v){const auto p=v->position;
                if(p.z<-.25f && p.z>-.40f && (spine==mesh.end() || p.y<spine->position.y))spine=v;
            }
            require(spine!=mesh.end(),"sabre spine landmark missing");
            const auto spineIndex=std::size_t(spine-mesh.begin());
            const auto observed=rotate(hands::inverse(hand.q),it->second[base+edgeIndex].position-it->second[base+spineIndex].position);
            const auto localDelta=edge->position-spine->position;
            require(localDelta.y>.03f && observed.z<-.03f && std::abs(observed.z+localDelta.y)<.003f,
                    "PSX sabre cutting edge does not face forward");
            blade.tick();blade.tick(1,true);blade.tick();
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
            // Pause to inspect the actual held mesh without spring deflection.
            // The +X belly and -X spine landmarks come from the cooked sabre
            // at 39 and 36 cm up its hilt. Its bent tip is on the spine side.
            const float pitch=44*iron::pi/180;
            const Vec3 hilt{0,std::cos(pitch),-std::sin(pitch)};
            const auto file=std::filesystem::path(argv[1])/"combat/player-weapons.json";
            const auto sabre=Json::parse(std::ifstream(file)).at("weapons").at("sainted_sabre");
            const auto rot=sabre.at("gripRotation");
            const auto mount=iron::compose(hand.q,{rot[0],rot[1],rot[2],rot[3]});
            iron::WorldMesh local,expected;
            art.draw(local,"assets/weapons/sainted_sabre.glb",{});
            art.draw(expected,"assets/weapons/sainted_sabre.glb",{hand.p,mount});
            auto sideExtreme=[&](bool maximum){
                size_t best=local.size();
                for(size_t i=0;i<local.size();++i){
                    const auto& p=local[i].position;const float along=iron::dot(p,hilt);
                    if(along<.30f || along>.48f)continue;
                    if(best==local.size() || (maximum?p.x>local[best].position.x:p.x<local[best].position.x))best=i;
                }
                require(best!=local.size(),"cooked sabre blade landmark missing");return best;
            };
            const auto belly=sideExtreme(true),spine=sideExtreme(false);
            const auto& batch=blade.scene.batches()[0];
            const auto held=std::search(batch.begin(),batch.end(),expected.begin(),expected.end(),
                [](const auto& a,const auto& b){return iron::length(a.position-b.position)<.0002f;});
            require(held!=batch.end(),"sabre mesh diverges from contact mount");
            const auto forward=iron::rotate(hand.q,{0,0,-1});
            const auto shaft=iron::rotate(hand.q,hilt);
            const auto outward=iron::unit(forward-shaft*iron::dot(forward,shaft));
            require(iron::dot(held[belly].position-held[spine].position,outward)>.06f,
                    "sabre cutting belly faces back toward the wrist");
            blade.tick();blade.tick(1,true);blade.tick();
        }
    }
    {
        // Exercise the actual held meshes on both controllers. The bounds
        // come from the authored strike landmarks in neutral hand space.
        struct Fit {const char* key;float minForward,minBelow,minOutside;};
        constexpr Fit cases[]={{"sainted_sabre",-10,0,0},{"hourhand_rapier",-10,0,0}};
        Trace trace(argv[1]);ControlsArt art(argv[1]);
        const auto saved=trace.scene.checkpoint();
        const auto profiles=Json::parse(std::ifstream(std::filesystem::path(argv[1])/"combat/player-weapons.json"));
        for(const auto& fit:cases)for(int h=0;h<2;++h){
            auto state=saved;
            for(auto& item:state["items"])if(item["key"]=="baroness_glass"){
                item["key"]=fit.key;item["place"]="hand";item["slot"]=h;
            }
            trace.scene.restore(state);
            auto& tracked=*trace.input[h].grip;
            tracked.q=iron::angles(h?.4f:-.5f,-.12f,.3f);
            trace.tick(3);trace.tick(1,true);
            const auto& w=profiles.at("weapons").at(fit.key);
            const auto& rot=w.at(h==0 && w.contains("leftGripRotation")?"leftGripRotation":"gripRotation");
            const iron::Quaternion q{rot[0],rot[1],rot[2],rot[3]};
            iron::WorldMesh local,expected;
            art.draw(local,w.at("asset"),{});
            art.draw(expected,w.at("asset"),{tracked.p,iron::compose(tracked.q,q)});
            const auto& geometry=trace.scene.batches()[wardBatch];
            auto held=std::search(geometry.begin(),geometry.end(),expected.begin(),expected.end(),
                [](const auto& a,const auto& b){return length(a.position-b.position)<.0002f;});
            require(held!=geometry.end(),"held weapon and tracked contact mounts differ");
            const auto point=w.at("contacts").at("strikeFace").at("center").get<std::array<float,3>>();
            const Vec3 strike{point[0],point[1],point[2]};
            const auto nearest=std::min_element(local.begin(),local.end(),[&](const auto& a,const auto& b){
                return length(a.position-strike)<length(b.position-strike);
            });
            const auto tip=rotate(hands::inverse(tracked.q),held[nearest-local.begin()].position-tracked.p);
            // Faces can fall a few millimetres inside the nearest rendered corner.
            require(-tip.z>fit.minForward-.015f,"working edge faces the wrist");
            if(fit.minBelow)require(-tip.y>fit.minBelow-.015f,"reverse blade rose above the fist");
            if(fit.minOutside)require((h?tip.x:-tip.x)>fit.minOutside-.015f,"shield crosses the opposite wrist");
            trace.tick();trace.tick(1,true);trace.tick();
        }
    }
    for(int h:{0,1}){
        Trace fittings(argv[1]);
        auto& scene=fittings.scene;
        const auto waist=scene.ammoPocketPosition(Ammo::Cinder);
        const Vec3 handle{0,1.45f,-.50f};
        fittings.hand(h,scene.shoulderPosition(h),true);
        fittings.hand(h,handle,true);fittings.tick(12);
        auto mapTop=[&]{
            float y=-10;
            for(const auto& v:scene.batches()[sackBatch])if(v.textured==7)y=std::max(y,v.position.y);
            return y;
        };
        const float folded=mapTop();
        require(scene.dollPosition(BodyPart::Body).x<handle.x-.25f &&
                scene.lanternHookPosition().x>handle.x+.18f,"equipment doll crossed the lantern hook");
        require(length(scene.ammoPocketPosition(Ammo::Cinder)-waist)<.001f,"ammo pocket followed the sack");
        fittings.hand(h,handle,false);fittings.tick(120);
        require(mapTop()>folded+.08f,"survey failed to unfold after releasing the handle");
        const auto idle=scene.grimoirePosition();
        fittings.hand(1-h,idle,true);
        const Vec3 raised=idle+Vec3{.08f,.18f,0};
        fittings.hand(1-h,raised,true);
        require(length(scene.grimoirePosition()-raised)<.002f,"held grimoire did not follow the reader");
        fittings.hand(1-h,raised,false);
        require(length(scene.grimoirePosition()-idle)>.1f,"released grimoire snapped to its mount");
        fittings.tick(210);
        require(length(scene.grimoirePosition()-raised)<.007f,"released grimoire did not remain floating");
        fittings.hand(1-h,raised,true);
        const Vec3 far=idle+Vec3{1.1f,.2f,0};
        fittings.hand(1-h,far,true);
        require(length(scene.grimoirePosition()-far)<.005f,"grimoire could not be moved beyond old tether");
        fittings.hand(1-h,far,false);fittings.tick(60);
        require(length(scene.grimoirePosition()-far)<.005f,"distant grimoire did not remain floating");
        fittings.hand(h,handle,true);fittings.hand(h,scene.shoulderPosition(h),false);
        require(!scene.backpackOpen(),"sack failed to close while grimoire was floating");
        fittings.tick(30);
        require(length(scene.grimoirePosition()-far)<.005f,"closing sack moved floating grimoire");
        fittings.hand(h,scene.shoulderPosition(h),true);fittings.hand(h,handle,true);fittings.hand(h,handle,false);
        require(scene.backpackOpen(),"sack failed to reopen for docking");
        fittings.hand(1-h,far,true);fittings.hand(1-h,idle,true);fittings.hand(1-h,idle,false);
        require(length(scene.grimoirePosition()-idle)<.007f,"grimoire did not return near open pack");
        fittings.hand(h,handle,true);
        const auto docked=scene.grimoirePosition();
        fittings.hand(h,handle+Vec3{.14f,0,0},true);
        require(length(scene.grimoirePosition()-docked)>.10f,"docked grimoire did not follow moving sack");
        require(mapTop()<folded+.005f,"survey stayed open in hand");
    }
    {
        Trace floorLoot(argv[1]);
        auto kit=floorLoot.scene.checkpoint();
        const Vec3 foot{.14f,0,-.40f};
        for(auto& item:kit["items"])if(item["key"]=="cinder_cartridges"){
            item["place"]="ground";item["slot"]=0;item["position"]={foot.x,foot.y,foot.z};
        }
        floorLoot.scene.restore(kit);
        const auto lowered=foot+Vec3{0,.44f,0};
        floorLoot.input[0].grip->q=hands::align({0,0,-1},{0,-1,0});
        floorLoot.hand(0,lowered,false);floorLoot.hand(0,lowered,true);
        floorLoot.where("cinder_cartridges","hand",0);
        floorLoot.hand(0,floorLoot.scene.shoulderPosition(0),true);
        floorLoot.tick(3);
        auto after=floorLoot.scene.checkpoint();
        require(after["shotPouch"]["stock"][2]==6 && std::none_of(after["items"].begin(),after["items"].end(),
                [](const auto& row){return row["key"]=="cinder_cartridges";}),
                "shoulder stashing a floor casket lost or duplicated ammunition");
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
    {
        Trace patient(argv[1]);
        auto injured=patient.scene.checkpoint();
        injured["champion"]["wounds"]={true,true,true,true};
        for(auto& item:injured["items"])if(item["key"]=="mercy_phial"){
            item["key"]="suture_spool";item["place"]="hand";item["slot"]=1;
        }
        patient.scene.restore(injured);patient.tick();
        patient.hand(0,patient.scene.shoulderPosition(0),true);
        patient.hand(0,{-.19f,1.45f,-.45f},true);
        patient.hand(0,{-.19f,1.45f,-.45f},false);
        auto marked=[&](BodyPart part){
            const auto center=patient.scene.dollPosition(part);
            const auto& mesh=patient.scene.batches()[menuBatch];
            return std::any_of(mesh.begin(),mesh.end(),[&](const auto& v){
                return v.color.x==.96f && v.color.y==.08f && iron::length(v.position-center)<.055f;
            });
        };
        for(auto part:{BodyPart::Head,BodyPart::Body,BodyPart::Arms,BodyPart::Legs})
            require(marked(part),"Missing suture mark on injured region");
        for(auto part:{BodyPart::Arms,BodyPart::Body,BodyPart::Legs,BodyPart::Head}){
            patient.input[1].trigger=1;patient.tick();
            require(!marked(part),"Treated wound still marked");
            patient.input[1].trigger=0;patient.tick();
        }
    }
    for(const bool pour:{false,true}){
        Trace remedy(argv[1]);
        auto afflicted=remedy.scene.checkpoint();
        afflicted["champion"]["burnPulses"]=3;
        afflicted["champion"]["venomPulses"]=5;
        afflicted["champion"]["health"]["current"]=40;
        const std::string medicine=pour?"mercy_phial":"salt_purse";
        for(auto& item:afflicted["items"])if(item["key"]=="mercy_phial"){
            item["key"]=medicine;item["place"]="hand";item["slot"]=1;
        }
        remedy.scene.restore(afflicted);remedy.tick();
        remedy.input[1].trigger=1;remedy.tick();remedy.input[1].trigger=0;
        if(pour){
            // An upright bottle near the chest cannot spill by accident.
            remedy.hand(1,{0,1.40f,-.15f},false);remedy.where(medicine,"hand",1);
            remedy.input[1].grip->q=iron::angles(0,iron::pi,0);remedy.tick();
        }else remedy.hand(1,{0,1.51f,-.075f},false);
        const auto used=remedy.scene.checkpoint();
        const auto& c=used.at("champion");
        require(c.at("burnPulses")== (pour?0:3) && c.at("venomPulses")== (pour?5:0),
                "consumable failed to cure its matching affliction");
        require(c.at("health").at("current")==40 && c.at("water")==1500,
                "surface dousing or salt awarded drinking benefits");
        for(const auto& item:used.at("items"))require(item.at("key")!=medicine,"remedy was reusable");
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
    {
        const auto right=iron::unit(s.slotPosition(1)-s.slotPosition(0));
        const auto yaw=iron::angles(std::atan2(-right.z,right.x));
        const auto pocket=s.slotPosition(0);
        const hands::Pose sack{pocket+iron::rotate(yaw,{.099f,-.105f,-.027f}),yaw};
        auto hasText=[&](hands::Pose pose,std::string_view text,float y,float z,float px){
            iron::WorldMesh glyphs;
            gothicLine(glyphs,pose,text,y,z,px);
            const auto& geometry=s.batches()[menuBatch];
            return std::search(geometry.begin(),geometry.end(),glyphs.begin(),glyphs.end(),[](const auto& a,const auto& b){
                return a.textured==b.textured && a.u==b.u && a.v==b.v && iron::length(a.position-b.position)<.0001f;
            })!=geometry.end();
        };
        auto facing=[&](iron::Vec3 p){
            const auto sight=t.head.p-p;
            return hands::Pose{p,iron::angles(std::atan2(sight.x,sight.z),-std::atan2(sight.y,std::hypot(sight.x,sight.z)))};
        };
        const auto hem=facing(hands::apply(sack,{0,-.239f,.052f}));
        auto vialLabel=[&]{return hasText(hem,"MERCY PHIAL",0,0,.00235f);};
        t.hand(1,pocket+iron::rotate(yaw,{0,.010f,.10f}),false);
        require(vialLabel() && hasText(hem,"BLUE LIGHT. DRINK TO",-.027f,0,.00185f),
                "hover did not show the pocket name and effect on the sack");
        t.hand(1,pocket+iron::rotate(yaw,{0,0,-.10f}),false);
        require(!vialLabel(),"hover leaked through the back of the sack");
        const auto hp=s.checkpoint().at("champion").at("health");
        const auto vital=s.dollPosition(BodyPart::Head)+iron::rotate(yaw,{0,-.304f,.021f});
        const auto label="HEALTH "+std::to_string(hp.at("current").get<int>())+" OF "+std::to_string(hp.at("maximum").get<int>());
        require(hasText(facing(vital),label,0,0,.00193f),"paper doll did not show current and maximum health");
    }
    t.hand(1,s.slotPosition(1),true);
    t.where("candle_novice/arms","hand",1);
    t.hand(1,s.dollPosition(BodyPart::Arms)+Vec3{0,.08f,0},false);t.where("candle_novice/arms","worn",2);
    require(!s.batches()[1].empty(),"no armour in scene");
    t.hand(1,s.slotPosition(0),true);t.hand(1,{.4f,.22f,-.58f},false);
    t.where("mercy_phial","ground",0);t.tick(60);
    auto loc=t.item("mercy_phial").at("position").get<std::array<float,3>>();
    require(loc[1]<.06f,"drop did not fall");
    t.hand(1,{loc[0],loc[1],loc[2]},true);t.hand(1,s.shoulderPosition(1),false);
    t.where("mercy_phial","pack",0);
    auto save=s.checkpoint();
    s.restore(save);t.tick();
    require(s.checkpoint()==save && !s.backpackOpen(),"checkpoint lost a physical item");
    for(int h=0;h<2;++h){t.hand(h,s.hipPosition(h),true);t.hand(h,{h?.27f:-.27f,1.1f,-.39f},false);}
    t.where("sainted_sabre","hand",0);t.where("baroness_glass","hand",1);
    auto hp=s.targetHealth();
    // Aim the pistol's grip-local muzzle at the Warden. Held trigger fires once.
    constexpr iron::Vec3 aim{-.84f,1.021f,-.55f};
    t.hand(1,aim,true);t.tick(45);require(s.targetHealth()==hp,"grip fired weapon");
    t.hand(1,aim,false);
    auto nearbyEffect=[&]{
        const auto gun=s.worldView(*t.input[1].grip).p;const auto& flat=s.batches()[flatBatch];
        return std::count_if(flat.begin(),flat.end(),[&](const auto& v){
            return v.textured==3 && iron::length(v.position-gun)<.65f;
        });
    };
    const auto baselineEffect=nearbyEffect();t.input[1].trigger=1;
    bool visibleEffect=false;
    for(int frame=0;frame<41;++frame){
        t.tick();visibleEffect |= nearbyEffect()>baselineEffect;
        require(s.batches()[playerEffectBatch].empty(),"obsolete sprite effect batch used");
    }
    require(visibleEffect,"pistol produced no nearby 3D effect");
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
    {
        Trace throwing(argv[1]);
        auto& game=throwing.scene;
        throwing.hand(0,game.hipPosition(0),true);
        throwing.hand(0,{-1.18f,1.16f,-.25f},false);
        throwing.where("sainted_sabre","hand",0);
        throwing.tick(50);
        const auto before=throwing.item("sainted_sabre");
        const int health=game.targetHealth(),guard=game.targetGuard();
        throwing.hand(0,{-1.18f,1.16f,-.25f},true);
        for(int frame=1;frame<=24;++frame)
            throwing.hand(0,{-1.18f+.7f*frame/24,1.16f,-.25f},true);
        throwing.tick(85);
        const auto after=throwing.item("sainted_sabre");
        require(after.at("id")==before.at("id") && after.at("place")=="hand" && after.at("slot")==0,
                "thrown sabre was not retained in its original hand");
        require(game.targetHealth()<health && game.targetGuard()==guard,
                "held grip sword throw failed to damage from range without draining guard");
        const int firstHealth=game.targetHealth();
        throwing.hand(0,{-1.18f,1.16f,-.25f},false);
        throwing.tick(50);
        throwing.hand(0,{-1.18f,1.16f,-.25f},true);
        for(int frame=1;frame<=24;++frame)
            throwing.hand(0,{-1.18f+.7f*frame/24,1.16f,-.25f},true);
        throwing.tick(85);
        require(game.targetHealth()<firstHealth,"returned sword could not be thrown again");
        const auto twice=throwing.item("sainted_sabre");
        require(twice.at("id")==before.at("id") && twice.at("place")=="hand" && twice.at("slot")==0,
                "second throw changed the original hand item");
    }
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
    {
        const auto crossing=nearestBoltToBlade({0,1,0},{0,-1,0},{-1,0,0},{1,0,0});
        require(length(crossing)<.00001f,"bolt crossed the middle of a horizontal guard");
        const BladeGuard left{{-.35f,.1f,0},{-.35f,-.1f,0},{-.35f,0,-.45f}};
        const BladeGuard right{{.35f,.1f,0},{.35f,-.1f,0},{.35f,0,-.45f}};
        require(boltContact({0,0,-.5f},{0,0,.1f},.04f,left,right,.02f).has_value(),
                "fast cut and bolt crossed between two tracked samples");
        require(!boltContact({0,0,-.5f},{0,0,.1f},.04f,right,right,.02f),
                "stationary blade blocked a bolt outside its edge");
        {
            Trace purse(argv[1]);
            auto kit=purse.scene.checkpoint();
            for(auto& item:kit["items"])if(item["key"]=="cinder_cartridges"){
                item["place"]="hand";item["slot"]=1;
            }
            purse.scene.restore(kit);purse.tick(3);
            const auto mouth=(purse.scene.hipPosition(0)+purse.scene.hipPosition(1))*.5f+Vec3{0,.058f,-.205f};
            purse.hand(1,mouth,false);purse.input[1].trigger=1;purse.tick();
            auto filled=purse.scene.checkpoint();
            require(filled["shotPouch"]["stock"][2]==6 && filled["shotPouch"]["selected"]=="plain" &&
                std::none_of(filled["items"].begin(),filled["items"].end(),[](const auto& i){return i["key"]=="cinder_cartridges";}),
                "casket at the worn purse was not emptied");
            purse.tick(6);
            require(purse.scene.checkpoint()["shotPouch"]==filled["shotPouch"],"casket dispensed twice");
        }
        // Each waist pocket supplies its own live round. While carried and
        // seated it remains in the pouch until the loading trigger releases.
        for(size_t kind=0;kind<loads.size();++kind){
            Trace belt(argv[1]);auto saved=belt.scene.checkpoint();
            saved["shotPouch"]["stock"]={3,3,3,3,3};
            for(auto& item:saved["items"])if(item["key"]=="baroness_glass"){
                item["place"]="hand";item["slot"]=1;item["rounds"]=0;
                item["chambered"]=false;item["breechOpen"]=true;
            }
            belt.scene.restore(saved);const Vec3 gun{.15f,1.15f,-.35f};
            const Vec3 extended=gun+Vec3{.063175f,.074f,-.0605f};
            belt.hand(1,gun,false);belt.tick(30);
            belt.hand(0,belt.scene.ammoPocketPosition(Ammo(kind)),false);
            belt.input[0].trigger=1;belt.tick();
            require(belt.scene.checkpoint()["shotPouch"]["stock"][kind]==3,"pouch draw consumed carried round");
            belt.hand(0,extended,false);belt.tick();
            require(belt.scene.checkpoint()["shotPouch"]["stock"][kind]==3,"held cartridge consumed before release");
            belt.input[0].trigger=0;belt.tick();
            const auto loaded=belt.item("baroness_glass");
            require(belt.scene.checkpoint()["shotPouch"]["stock"][kind]==2 && loaded.value("rounds",0)==1,
                    "release failed to seat selected cartridge");
            if(kind>0)require(loaded.at("loads").at(0)==loads[kind].name,"wrong selected cartridge seated");
        }
        // Each fitted pistol accepts a held cartridge at its actual authored
        // open chamber, with either gun hand.
        for(const auto* key:{"condemned_visage","pilgrims_compass","baroness_glass","sigil_fingers","borrowed_minute","vesper_bellows"})
            for(int gunHand=0;gunHand<2;++gunHand){
                Trace probe(argv[1]);auto save=probe.scene.checkpoint();
                for(auto& item:save["items"])if(item["key"]=="baroness_glass"){
                    item["key"]=key;item["place"]="hand";item["slot"]=gunHand;
                    item["rounds"]=0;item["chambered"]=false;item["breechOpen"]=true;item.erase("loads");
                }
                save["shotPouch"]["stock"]={0,0,2,0,0};probe.scene.restore(save);
                const auto profiles=Json::parse(std::ifstream(std::filesystem::path(argv[1])/"combat/player-weapons.json"));
                const auto& w=profiles.at("weapons").at(key);const auto& face=w.at("contacts").at("cylinderFace");
                WeaponMotion motions(argv[1]);const auto travel=motions.cylinderTravel(w.at("asset"),1,1.f);
                const Vec3 local{face[0],face[1],face[2]};const float radius=w.at("feed").at("chamberRadius");
                const Vec3 gun{gunHand?.15f:-.15f,1.15f,-.35f};const int off=1-gunHand;
                probe.hand(gunHand,gun,false);probe.tick(30);
                const Vec3 closed=gun+local,opened=closed+travel;
                auto drag=[&](Vec3 start,Vec3 finish){
                    probe.hand(off,start,false);probe.input[off].trigger=1;probe.tick();
                    probe.input[off].grip->p=finish;probe.input[off].trigger=0;probe.tick(30);
                };
                drag(opened,opened-travel*.95f);
                require(probe.item(key).value("breechOpen",false),"95 percent close unexpectedly latched");
                drag(opened,closed);
                require(!probe.item(key).value("breechOpen",false),"physical endpoint failed to close cylinder");
                drag(closed,closed+travel*.95f);
                require(!probe.item(key).value("breechOpen",false),"95 percent open unexpectedly latched");
                drag(closed,opened);
                require(probe.item(key).value("breechOpen",false),"physical endpoint failed to open cylinder");
                probe.hand(off,probe.scene.ammoPocketPosition(Ammo::Cinder),false);probe.input[off].trigger=1;probe.tick();
                probe.hand(off,gun+local+travel+Vec3{0,radius,.002f},false);probe.tick();
                require(probe.scene.checkpoint()["shotPouch"]["stock"][2]==2,"cartridge consumed before release");
                probe.input[off].trigger=0;probe.tick();
                require(probe.item(key).value("rounds",0)==1 && probe.scene.checkpoint()["shotPouch"]["stock"][2]==1,
                        "fitted pistol failed to load from physical chamber");
            }
        {
            Trace pinch(argv[1]);
            auto save=pinch.scene.checkpoint();
            for(auto& item:save["items"])if(item["key"]=="baroness_glass"){
                item["place"]="hand";item["slot"]=1;item["breechOpen"]=false;
            }
            pinch.scene.restore(save);
            const Vec3 gun{.15f,1.15f,-.35f},breech=gun+Vec3{0,.058f,-.0625f};
            pinch.hand(1,gun,false);pinch.tick(30);
            // The optical palm is outside the old 7.5cm controller-centre
            // radius while the actual fingertip pinch reaches the breech.
            auto optical=[&](Vec3 tip){
                auto& in=pinch.input[0];
                in.grip->p=tip+Vec3{.12f,0,0};
                auto& palm=in.optical[hands::Palm];palm.positionValid=true;palm.orientationValid=true;
                palm.pose={tip+Vec3{.12f,0,0},{}};
                for(auto joint:{hands::ThumbTip,hands::IndexTip}){
                    in.optical[joint].positionValid=true;in.optical[joint].pose.p=tip;
                }
            };
            optical(breech);
            pinch.input[0].optical[hands::IndexTip].pose.p.x+=.06f;
            pinch.tick(); // establish an open optical pinch before the edge
            pinch.input[0].optical[hands::IndexTip].pose.p=breech;pinch.tick();
            optical(breech+Vec3{.085f,0,0});pinch.tick();
            pinch.input[0].optical[hands::IndexTip].pose.p.x+=.06f;pinch.tick();
            require(pinch.item("baroness_glass").value("breechOpen",false),
                    "fingertip pinch failed to open breech without controller overlap");
        }
        for(const auto* key:{"condemned_visage","pilgrims_compass","baroness_glass","sigil_fingers","borrowed_minute","vesper_bellows"}){
            Trace restoreHD(argv[1]);auto save=restoreHD.scene.checkpoint();
            for(auto& item:save["items"])if(item["key"]=="baroness_glass"){
                item["key"]=key;item["place"]="hand";item["slot"]=1;item["rounds"]=1;
                item["chambered"]=false;item["breechOpen"]=true;
            }
            restoreHD.scene.restore(save);restoreHD.tick();
            require(restoreHD.item(key).value("breechOpen",false),"cylinder pistol lost open breech on restore");
        }
        {
            Trace rifle(argv[1]);auto save=rifle.scene.checkpoint();
            for(auto& item:save["items"])if(item["place"]=="hand" && item["slot"]==0){item["place"]="ground";item["slot"]=0;}
            for(auto& item:save["items"])if(item["key"]=="baroness_glass"){
                item["key"]="abbey_positive";item["place"]="hand";item["slot"]=1;
                item["rounds"]=0;item["chambered"]=false;item.erase("loads");item.erase("breechOpen");
            }
            save["shotPouch"]["stock"]={0,0,2,0,0};rifle.scene.restore(save);
            const Vec3 gun{.15f,1.15f,-.35f},window=gun+Vec3{.053f,-.044f,-.062f};
            rifle.hand(1,gun,false);rifle.tick(30);
            rifle.hand(0,rifle.scene.ammoPocketPosition(Ammo::Cinder),false);rifle.input[0].trigger=1;rifle.tick();
            rifle.hand(0,window,false);rifle.tick();
            require(rifle.scene.checkpoint()["shotPouch"]["stock"][2]==2,"rifle consumed round before release");
            rifle.input[0].trigger=0;rifle.tick();
            require(rifle.item("abbey_positive").value("rounds",0)==1 && rifle.scene.checkpoint()["shotPouch"]["stock"][2]==1,"rifle side port failed to seat selected round");
            auto loaded=rifle.scene.checkpoint();rifle.scene.restore(loaded);
            require(rifle.item("abbey_positive").value("rounds",0)==1,"rifle loaded state lost on restore");
        }
        Trace pistol(argv[1]);
        pistol.hand(1,pistol.scene.hipPosition(1),true);
        const Vec3 gun{.15f,1.15f,-.35f},breech=gun+Vec3{0,.058f,-.0625f};
        pistol.hand(1,gun,false);pistol.tick(30);
        const auto loaded=[&]{return pistol.item("baroness_glass").value("chambered",true);};
        auto trigger=[&](int hand,bool pressed){pistol.input[hand].trigger=pressed;pistol.tick();};
        trigger(1,true);pistol.tick(50);trigger(1,false);
        require(!loaded(),"shot did not consume the chamber");
        const auto rounds=[&]{return pistol.item("baroness_glass").value("rounds",6);};
        require(rounds()==5,"shot lost the reserve");
        const auto spent=pistol.scene.checkpoint();
        pistol.scene.restore(spent);pistol.tick(5);
        require(!loaded(),"restoring slot refilled the pistol");
        const Vec3 extended=breech+Vec3{.063175f,0,0};
        const Vec3 loadMouth=extended+Vec3{0,.016f,.002f};
        auto slide=[&](Vec3 from,Vec3 to){
            pistol.hand(0,from,false);trigger(0,true);
            pistol.hand(0,to,false);trigger(0,false);pistol.tick(30);
        };
        slide(breech,breech+Vec3{.025f,0,0});
        require(!pistol.item("baroness_glass").value("breechOpen",false) && rounds()==5,"released partial stroke opened the cylinder");
        slide(breech,breech+Vec3{.085f,0,0});
        require(pistol.item("baroness_glass").value("breechOpen",false),"cylinder failed to open");
        pistol.hand(0,pistol.scene.shoulderPosition(0),false);trigger(0,true);
        trigger(0,false);pistol.hand(0,breech,false);
        require(!loaded(),"dropping the round away from the breech reloaded");
        pistol.hand(0,pistol.scene.shoulderPosition(0),false);trigger(0,true);
        pistol.hand(0,loadMouth,false);trigger(0,false);
        slide(extended,extended-Vec3{.085f,0,0});
        require(!loaded() && rounds()==6,"unprimed round can fire or a partial top-off lost ammunition");
        pistol.hand(0,breech+Vec3{0,0,.10f},false);
        require(loaded(),"shoulder round, breech and hammer sequence failed");
        trigger(1,true);pistol.tick(30);
        require(!loaded() && rounds()==5,"reloaded pistol failed to fire");
        trigger(1,false);
        // An occupied support hand cannot insert ammunition. The gun hand can
        // still cock this pistol by completing a vertical spin with a fixed aim.
        auto dual=pistol.scene.checkpoint();
        for(auto& i:dual["items"])if(i["key"]=="sainted_sabre"){i["place"]="hand";i["slot"]=0;}
        pistol.scene.restore(dual);pistol.tick(4);
        pistol.hand(0,pistol.scene.shoulderPosition(0),false);trigger(0,true);
        pistol.hand(0,breech,false);trigger(0,false);
        require(rounds()==5,"armed offhand inserted ammunition");
        for(int i=0;i<=12;++i){
            pistol.input[1].grip->q=hands::axisAngle({1,0,0},.5f*i/12.f);pistol.tick();
        }
        require(loaded() && rounds()==5,"wrist cock failed with occupied offhand");
        const auto cockedSave=pistol.scene.checkpoint();
        for(int i=1;i<=50;++i){pistol.input[1].grip->q=hands::axisAngle({1,0,0},.5f+.006f*i);pistol.tick();}
        trigger(1,true);trigger(1,false);
        for(int i=1;i<=25;++i){pistol.input[1].grip->q=hands::axisAngle({1,0,0},.8f+.025f*i);pistol.tick();}
        require(!loaded() && rounds()==4,"continued pitch did not fire or recocked without quiet rearm");
        pistol.tick(20);
        for(int i=1;i<=12;++i){pistol.input[1].grip->q=hands::axisAngle({1,0,0},1.425f+.04f*i);pistol.tick();}
        require(loaded() && rounds()==4,"quiet then fresh wrist pitch failed to cock");
        pistol.scene.restore(cockedSave);pistol.input[1].grip->q={};pistol.tick(30);
        auto one=pistol.scene.checkpoint();
        for(auto& i:one["items"])if(i["key"]=="sainted_sabre"){i["place"]="hip";i["slot"]=0;}
        one["shotPouch"]["stock"][2]=6;one["shotPouch"]["selected"]="cinder";
        pistol.scene.restore(one);pistol.hand(1,gun,false);pistol.tick(30);
        slide(breech,breech+Vec3{.085f,0,0});
        const auto reserve=pistol.scene.checkpoint()["shotPouch"];
        pistol.hand(1,gun+Vec3{.14f,0,0},false);
        require(rounds()==5,"one-way motion emptied cylinder");
        pistol.hand(1,gun,false);pistol.tick(30);
        require(rounds()==5 && pistol.scene.checkpoint()["shotPouch"]==reserve,"shake changed ammunition");
        slide(extended,extended-Vec3{.085f,0,0});
        auto empty=pistol.scene.checkpoint();
        for(auto& item:empty["items"])if(item["key"]=="baroness_glass"){
            item["rounds"]=0;item["chambered"]=false;item.erase("loads");
        }
        pistol.scene.restore(empty);pistol.tick(4);
        auto loadRound=[&]{
            pistol.hand(0,pistol.scene.shoulderPosition(0),false);trigger(0,true);
            pistol.hand(0,loadMouth,false);trigger(0,false);
        };
        loadRound();require(rounds()==0,"closed empty gun accepted round");
        slide(breech,breech+Vec3{.085f,0,0});loadRound();
        require(rounds()==1 && !pistol.item("baroness_glass").contains("loads"),"shoulder draw skipped plain ammunition");
        auto invalid=pistol.scene.checkpoint();
        for(auto& i:invalid["items"])if(i["key"]=="baroness_glass")i["rounds"]=9;
        bool rejected=false;try{pistol.scene.restore(invalid);}catch(const std::invalid_argument&){rejected=true;}
        require(rejected && rounds()==1,"invalid saved reserve accepted");
        {
            RifleLeverGesture lever;hands::Pose hand{{0,1,-.4f},{}};
            const std::optional<std::pair<Vec3,Vec3>> brace=std::pair{Vec3{0,1,-.5f},Vec3{0,1,-.5f}};
            const auto drive=[&](bool trigger,bool chambered,const auto& support,float dt){return lever.sample(hand,{0,1.6f,0},dt,trigger,chambered,support,{});};
            require(!drive(true,false,brace,.01f),"rifle lever fired at rest");
            hand.p.y-=.09f;require(!drive(true,false,brace,.01f),"rifle cocked on outward stroke");
            hand.p.y+=.09f;require(drive(true,false,brace,.01f),"rifle lever failed out-and-back");
            hand.p.y-=.09f;drive(true,false,brace,.01f);hand.p.y+=.09f;
            require(!drive(true,false,brace,.01f),"held trigger repeated lever cycle");
            drive(false,false,brace,.01f);require(!drive(true,false,brace,.01f),"rifle lever did not reset");
            hand.p.y-=.09f;drive(true,false,brace,.01f);drive(true,false,std::nullopt,.01f);hand.p.y+=.09f;
            require(!drive(true,false,brace,.01f),"lost brace completed lever");
            hand.p.y-=.09f;drive(true,false,brace,.01f);drive(false,false,brace,.01f);hand.p.y+=.09f;
            require(!drive(true,false,brace,.01f),"released trigger completed lever");
            hand.p.y-=.09f;drive(true,false,brace,.01f);drive(true,false,brace,.2f);hand.p.y+=.09f;
            require(!drive(true,false,brace,.01f),"tracking gap completed lever");
        }
        for(int hz:{60,90,120}){
            BreechFlick flick;const float dt=1.f/hz;
            auto yaw=[](float a){return hands::axisAngle({0,1,0},a);};
            require(!flick.sample(yaw(0),dt),"flick armed on initial pose");
            int opened=0;for(int i=1;i<=12;++i)opened+=flick.sample(yaw(.5f*i/12),dt);
            require(opened==1,"gun-hand yaw failed to generate one signed flick");
            for(int i=0;i<hz/2;++i)require(!flick.sample(yaw(.5f),dt),"stationary hand repeated flick");
            int closed=0;for(int i=1;i<=12;++i)closed+=flick.sample(yaw(.5f-.5f*i/12),dt);
            require(closed==-1,"opposite yaw failed to generate opposite flick");
            flick={};flick.sample(yaw(0),dt);require(!flick.sample(yaw(1.2f),dt),"tracking rotation jump toggled breech");
        }
        for(int hz:{60,90,120}){
            CylinderFlick flick;
            const float dt=1.f/hz;
            auto yaw=[](float a){return hands::axisAngle({0,1,0},a);};
            auto turn=[&](float start,float end,int frames,bool handMoves){
                int events=0;
                for(int i=1;i<=frames;++i){
                    const auto q=yaw(start+(end-start)*i/frames);
                    events+=flick.sample(q,handMoves?q:yaw(0),dt);
                }
                return events;
            };
            flick.sample(yaw(0),yaw(0),dt);
            require(!turn(0,.55f,hz/2,true),"slow aiming opened the cylinder");
            require(!turn(.55f,0,hz/6,false),"moving the head alone opened the cylinder");
            require(turn(0,.32f,hz/6,true)==1,"swift inward flick missed");
            for(int i=0;i<hz/4;++i)flick.sample(yaw(.32f),yaw(.32f),dt);
            require(turn(.32f,0,hz/6,true)==-1,"swift outward flick missed");
        }
        for(int h=0;h<2;++h){
            Trace gunHand(argv[1]);
            auto state=gunHand.scene.checkpoint();
            constexpr int reserve=3;
            for(auto& row:state["items"]){
                if(row["key"]=="sainted_sabre")row["slot"]=1-h;
                if(row["key"]=="baroness_glass"){
                    row["place"]="hand";row["slot"]=h;
                    row["rounds"]=reserve;
                    row["loads"]={"heavy","cinder","plain"};
                }
            }
            gunHand.scene.restore(state);
            gunHand.tick(20);
            const float inward=h==int(hands::Side::Right)?1.f:-1.f;
            // A free-hand turn never opens the cylinder.
            for(int i=1;i<=16;++i){
                gunHand.input[h].grip->q=hands::axisAngle({0,1,0},inward*.32f*i/16);
                gunHand.tick();
            }
            require(!gunHand.item("baroness_glass").value("breechOpen",false),"released grip opened cylinder");
            gunHand.input[h].grip->q={};gunHand.tick(25);
            gunHand.input[h].squeeze=1.f;gunHand.tick(2);
            for(int i=1;i<=16;++i){
                gunHand.input[h].grip->q=hands::axisAngle({0,1,0},inward*.32f*i/16);
                gunHand.tick();
            }
            const auto openGun=gunHand.item("baroness_glass");
            require(openGun.value("breechOpen",false) && openGun.at("rounds")==reserve && openGun.at("loads")==Json::array({"heavy","cinder","plain"}),
                "inward flick did not open and retain the cylinder load");
            gunHand.tick(24);
            for(int i=1;i<=16;++i){
                gunHand.input[h].grip->q=hands::axisAngle({0,1,0},inward*.32f*(16-i)/16);
                gunHand.tick();
            }
            const auto shutGun=gunHand.item("baroness_glass");
            require(!shutGun.value("breechOpen",false) && shutGun.at("rounds")==reserve && shutGun.at("loads")==openGun.at("loads"),
                "outward flick did not close and retain the cylinder load");
            gunHand.tick(24);
            for(int i=1;i<=16;++i){
                gunHand.input[h].grip->q=hands::axisAngle({0,1,0},-inward*.32f*i/16);
                gunHand.tick();
            }
            require(gunHand.item("baroness_glass").value("breechOpen",false),"either flick direction must toggle open");
            gunHand.input[h].squeeze=0;gunHand.tick(25);
            for(int i=1;i<=16;++i){
                gunHand.input[h].grip->q=hands::axisAngle({0,1,0},-inward*.32f*(16-i)/16);
                gunHand.tick();
            }
            require(gunHand.item("baroness_glass").value("breechOpen",false),"released grip toggled open cylinder");
        }
        {
            PolearmSpin spin;hands::Pose head{{0,1.6f,0},{}};const Vec3 centre{0,1.3f,-.5f};
            for(int i=0;i<100;++i)require(!spin.step(1.f/90,centre+Vec3{-.2f,0,0},centre+Vec3{.2f,0,0},head,0,1.2f),"stationary shaft spun");
            bool attack=false;for(int i=0;i<=100;++i){const float a=2*iron::pi*i/100;Vec3 shaft{.2f*std::cos(a),.2f*std::sin(a),0};attack|=spin.step(1.f/90,centre-shaft,centre+shaft,head,0,1.2f);}
            require(!attack && spin.shield,"vertical shaft turn failed to make guard-only shield");
            require(spin.intercept(centre+Vec3{0,0,-1},centre+Vec3{0,0,1},.02f).has_value(),"forward incoming projectile missed guard");
            require(!spin.intercept(centre+Vec3{0,0,1},centre+Vec3{0,0,-1},.02f),"rear projectile hit front-only guard");
            spin.step(.2f,centre,centre,head,0,1.2f);require(!spin.shield && !spin.winding,"tracking loss left spin active");
            for(int direction:{-1,1}){
                PolearmSpin slash;const Vec3 overhead{0,1.8f,-.5f};int strikes=0;
                for(int i=0;i<=200;++i){const float a=direction*4*iron::pi*i/200;Vec3 shaft{.2f*std::cos(a),0,.2f*std::sin(a)};strikes+=slash.step(1.f/90,overhead-shaft,overhead+shaft,head,0,1.2f);}
                require(strikes>=2,"repeated bidirectional overhead spins did not strike");
                slash={};for(int i=0;i<80;++i){float a=(i%2?.12f:-.12f);Vec3 shaft{.2f*std::cos(a),0,.2f*std::sin(a)};require(!slash.step(1.f/90,overhead-shaft,overhead+shaft,head,0,1.2f),"alternating shaft motions made a strike");}
            }
        }
        for(int hz:{60,90,120}){
            CockGesture motion;
            for(int i=0;i<hz;++i)require(!motion.gunHand({gun,{}},{},1.f/hz,true),"idle hand cocked gun");
            bool cocked=false;
            for(int i=0;i<=hz/2;++i){
                const float pitch=.85f*std::sin(2*iron::pi*i/hz);
                cocked|=motion.gunHand({gun,hands::axisAngle({1,0,0},pitch)},{},1.f/hz,false);
            }
            require(cocked,"one-handed cocking failed at tracking rate");
        }
        for(bool lever:{false,true}){
            CockGesture working;
            require(!working.work({},lever,!lever,.10f),"stationary working cocked");
            require(!working.work(lever?Vec3{0,-.11f,0}:Vec3{0,0,.11f},lever,!lever,.10f),"unfinished cycle cocked");
            require(working.work({},lever,!lever,.10f),"return stroke failed to cock");
        }
    }
    std::cout<<"Backpack draw, doll equip, drop, pickup, shoulder stash, dual draw, firing and focus gates passed\n";
    return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
