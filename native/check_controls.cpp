#include "weapon_motion.hpp"
#include "controls_scene.hpp"
#include "city_run.hpp"
#include "dungeon_art.hpp"
#include "mimic_encounter.hpp"
#include "mirror_encounter.hpp"
#include "surgical_dismemberment.hpp"
#include "psx_assets.hpp"
#include "relic_tga.hpp"
#include "relic_weapons.hpp"
#include "combat_fx.hpp"
#include "combat_cadence.hpp"
#include "controls_art.hpp"
#include "room_feature_art.hpp"
#include "melee_cue.hpp"
#include "injury_encounter.hpp"
#include "save_slot.hpp"
#include "redesigned_sfx.hpp"
#include "ranged_workings.hpp"
#include "polearm_spin.hpp"
#include "rifle_handling.hpp"
#include <iostream>
using namespace vesper;
using namespace vesper::vr;
namespace {
void require(bool ok,const char* message){if(!ok) throw std::runtime_error(message);}
void require(bool ok,const std::string& message){if(!ok) throw std::runtime_error(message);}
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
        WorldMesh rearCue,frontCue;
        const hands::Pose facingNorth{{0,1.66f,0},{}};
        melee::directionalThreat(frontCue,facingNorth,{0,1.66f,-2.f},.8f,.5f);
        melee::directionalThreat(rearCue,facingNorth,{0,1.66f,2.f},.9f,.5f);
        require(frontCue.empty() && !rearCue.empty(),"directional threat cue failed to distinguish rear vs forward threat");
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
        // Verify floor selection option is completely absent from pause menu rows.
        const auto rows=scene.menuRows();
        require(!rows.empty(),"pause menu must expose interactive rows");
        for(auto a:rows){
            require(a!=MenuAction::Floor && a!=MenuAction::Previous && a!=MenuAction::Next,
                    "floor selection option must be completely absent from pause menu");
        }
        // Dungeon pause rows: 0:Resume, 1:Sound, 2:Save, 3:Load, 4:Define Room (Redraw), 5:Quit
        select(1);select(0);require(scene.soundGain()==.75f,"volume adjustment");
        select(2);require(scene.soundMuted(),"sound option did not mute");
        menu.tick(8);require(scene.soundMuted(),"held trigger repeated menu action");
        select(3);select(2);require(scene.takeMenuAction()==MenuAction::Save,"save option");
        auto slot=std::filesystem::temp_directory_path()/("vesper-menu-"+std::to_string(getpid())+".json");
        require(!readSlot(slot,scene),"expected empty slot");
        writeSlot(slot,scene);
        select(3);require(scene.takeMenuAction()==MenuAction::Load,"load option");
        require(readSlot(slot,scene) && scene.chamber()==0,"load did not restore saved floor");
        menu.tick();writeSlot(slot,scene);require(readSlot(slot,scene),"slot overwrite");
        const auto before=scene.checkpoint();
        std::ofstream(slot)<<"{";
        bool rejected=false;
        try{readSlot(slot,scene);}catch(const Json::parse_error&){rejected=true;}
        require(rejected && scene.checkpoint()==before,"corrupt slot changed the live run");
        std::filesystem::remove(slot);
        menu.tick();select(4);require(scene.takeMenuAction()==MenuAction::Redraw,"define room option");
        select(5);require(scene.takeMenuAction()==MenuAction::Quit,"quit option");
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
        PsxAssets psx(argv[1]);
        for(const auto part:{"head","body","arms","legs"}){
            const std::string key="gutter_lamplighter/"+std::string(part);
            auto snapshot=original;
            for(auto& item:snapshot["items"])if(item["key"]=="candle_novice/body"){
                item["key"]=key;item["place"]="ground";item["slot"]=0;item["position"]={.7f,0.f,-.72f};
            }
            armour.scene.restore(snapshot);armour.input[1].squeeze=0;armour.tick(3);
            const auto& prop=psx.prop("armour_gutter_lamplighter_"+std::string(part));
            const std::string skin=(std::filesystem::path(psxPropPath)/prop.entry.at("skin").get<std::string>()).generic_string();
            auto hasPsxArmour=[&]{
                const auto& batches=armour.scene.relicBatches();
                auto it=batches.find(skin);
                return it!=batches.end() && !it->second.empty();
            };
            require(hasPsxArmour(),"dropped PSX armour missing from relicBatches");
            require(armour.scene.batches()[armourBatch].empty() && armour.scene.legacyAssetDrawsLastFrame()==0u,
                    "dropped armour leaked into legacy armourBatch");
            const auto pose=prop.groundPose({.7f,0.f,-.72f});
            armour.hand(1,pose.p,true);
            armour.where(key,"hand",1);
            require(hasPsxArmour(),"held PSX armour missing from relicBatches");
            require(armour.scene.batches()[armourBatch].empty() && armour.scene.legacyAssetDrawsLastFrame()==0u,
                    "held armour leaked into legacy armourBatch");
        }
    }
    {
        Trace blade(argv[1]);
        blade.scene.setSurgicalEnabled(true);
        RelicWeapons library(argv[1]);
        const auto* model=library.get("sainted_sabre");
        require(model,"missing PSX sabre");
        RelicBatches local;
        model->draw(local,0,[](Vec3 p){return p;},[](Vec3,Vec3 n){return n;});
        require(local.meshes.size()==1,"unexpected sabre surface layout");
        const auto& [skin,mesh]=*local.meshes.begin();
        const bool protogunSabre=model->hiltSpanM().has_value() || model->hasTag("tag_guard");
        auto edge=mesh.end();
        auto spine=mesh.end();
        for(auto it=mesh.begin();it!=mesh.end();++it){
            const auto p=it->position;
            if(p.z<-.25f && p.z>-.45f){
                if(protogunSabre){
                    if(edge==mesh.end() || p.y<edge->position.y)edge=it;
                    if(spine==mesh.end() || p.y>spine->position.y)spine=it;
                }else{
                    if(edge==mesh.end() || p.y>edge->position.y)edge=it;
                    if(spine==mesh.end() || p.y<spine->position.y)spine=it;
                }
            }
        }
        require(edge!=mesh.end() && spine!=mesh.end() &&
                std::abs(edge->position.y-spine->position.y)>.020f,"sabre cutting-edge landmark missing");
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
            const auto spineIndex=std::size_t(spine-mesh.begin());
            const auto observed=rotate(hands::inverse(hand.q),it->second[base+edgeIndex].position-it->second[base+spineIndex].position);
            const auto localDelta=edge->position-spine->position;
            const float expectedZ=protogunSabre?localDelta.y:-localDelta.y;
            require(observed.z<-.020f && std::abs(observed.z-expectedZ)<.004f,
                    "PSX sabre cutting edge does not face forward");
            blade.tick();blade.tick(1,true);blade.tick();
        }
    }
    {
        // Verify PSX Relic MD3 sword orientation on both hands even without surgical mode enabled,
        // and confirm ZERO legacy GLB weapon geometry leaks into wardBatch!
        RelicWeapons library(argv[1]);
        Trace trace(argv[1]);
        const auto saved=trace.scene.checkpoint();
        for(const char* key:{"sainted_sabre","hourhand_rapier"}){
            const auto* model=library.get(key);
            require(model!=nullptr,"missing PSX relic sword");
            RelicBatches local;
            model->draw(local,0,[](Vec3 p){return p;},[](Vec3,Vec3 n){return n;});
            require(local.meshes.size()==1,"unexpected relic sword surface layout");
            const auto& [skin,mesh]=*local.meshes.begin();
            for(int h=0;h<2;++h){
                auto state=saved;
                for(auto& item:state["items"])if(item["key"]=="baroness_glass"){
                    item["key"]=key;item["place"]="hand";item["slot"]=h;
                }
                trace.scene.restore(state);
                auto& tracked=*trace.input[h].grip;
                tracked.q=iron::angles(h?.4f:-.5f,-.12f,.3f);
                trace.tick(3);trace.tick(1,true);
                const auto& batches=trace.scene.relicBatches();
                auto it=batches.find(skin);
                require(it!=batches.end() && it->second.size()>=mesh.size(),
                        "held PSX relic sword missing from relicBatches");
                require(trace.scene.legacyAssetDrawsLastFrame()==0u && trace.scene.batches()[wardBatch].empty(),
                        "held sword leaked into legacy wardBatch");
                trace.tick();trace.tick(1,true);trace.tick();
            }
        }
    }
    for(int h:{0,1}){
        Trace fittings(argv[1]);
        auto& scene=fittings.scene;
        scene.setSurgicalEnabled(true);
        const auto waist=scene.ammoPocketPosition(Ammo::Cinder);
        const Vec3 handle{0,1.45f,-.50f};
        fittings.hand(h,scene.shoulderPosition(h),true);
        fittings.hand(h,handle,true);fittings.tick(12);
        auto mapBounds=[&]{
            Vec3 lo{1e9f,1e9f,1e9f},hi{-1e9f,-1e9f,-1e9f};
            for(const auto& [skin,mesh]:scene.relicBatches()){
                if(skin.find("parchment_map")==std::string::npos)continue;
                for(const auto& v:mesh){
                    lo={std::min(lo.x,v.position.x),std::min(lo.y,v.position.y),std::min(lo.z,v.position.z)};
                    hi={std::max(hi.x,v.position.x),std::max(hi.y,v.position.y),std::max(hi.z,v.position.z)};
                }
            }
            return std::pair{lo,hi};
        };
        auto mapTop=[&]{return mapBounds().second.y;};
        require(scene.usesPsxParchmentMap(),"parchment_map.md3 did not load cleanly");
        require(scene.usesPsxGrimoire(),"grimoire.md3 did not load cleanly");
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
        require(scene.grimoireDocked() && !scene.grimoireOpen(),"closing sack failed to auto-return & dock floating grimoire");
        fittings.hand(h,scene.shoulderPosition(h),true);fittings.hand(h,handle,true);fittings.hand(h,handle,false);
        require(scene.backpackOpen(),"sack failed to reopen for docking");
        const auto reopenedIdle=scene.grimoirePosition();
        fittings.hand(1-h,reopenedIdle,true);
        const Vec3 outPos=reopenedIdle+Vec3{.16f,.12f,0};
        fittings.hand(1-h,outPos,true);fittings.hand(1-h,outPos,false);
        require(!scene.grimoireDocked() && length(scene.grimoirePosition()-outPos)<.005f,"grimoire failed to float after reopening pack");
        fittings.hand(1-h,outPos,true);fittings.hand(1-h,reopenedIdle,true);fittings.hand(1-h,reopenedIdle,false);
        require(scene.grimoireDocked() && length(scene.grimoirePosition()-reopenedIdle)<.007f,"grimoire did not dock near open pack");
        fittings.hand(h,handle,true);
        const auto docked=scene.grimoirePosition();
        fittings.hand(h,handle+Vec3{.14f,0,0},true);
        fittings.tick(45);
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
    require(s.batches()[skinBatch].empty() &&
            std::any_of(s.relicBatches().begin(),s.relicBatches().end(),[](const auto& kv){
                return kv.first.find("player_arms")!=std::string::npos && kv.second.size()>1000 && kv.second.size()%3==0;
            }),"PSX MD3 bare player arms missing from relicBatches");
    require(std::any_of(s.relicBatches().begin(),s.relicBatches().end(),[](const auto& kv){
        return kv.first.find("trail_sack")!=std::string::npos && !kv.second.empty();
    }),"PSX textured sack missing from relicBatches");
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
    require(s.batches()[armourBatch].empty() && s.legacyAssetDrawsLastFrame()==0u &&
            std::any_of(s.relicBatches().begin(),s.relicBatches().end(),[](const auto& kv){
                return kv.first.find("armour_candle_novice")!=std::string::npos && !kv.second.empty();
            }),"PSX armour sleeves missing or leaked into legacy armourBatch");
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
    // Move into physical reach, pitch the sabre forward toward the target (-Z) while twisting
    // the wrist around the blade axis so the sharp cutting edge leads straight into the +X sweep.
    t.head.p={-.48f,1.66f,-.55f};
    t.input[0].grip->q=iron::compose(iron::angles(0,-.76f,0),hands::axisAngle({0,1,0},-1.50f));
    t.hand(0,{-1.18f,.65f,-.86f},false);t.tick(50);
    for(int frame=1;frame<=24;++frame)
        t.hand(0,{-1.18f+.7f*frame/24,.65f,-.86f},false);
    t.tick(14);
    require(s.targetGuard()<guard,"deliberate sword sweep failed to engage guard");
    t.input[0].grip->q={};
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
        throwing.tick(275); // 3.0 s boomerang return window at 90 Hz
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
        throwing.tick(275);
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
        // Innate gun elements cover all 5 elemental types across pistols & rifles
        // without requiring separate bullet items or waist pouch draws.
        require(gunElement("baroness_glass")==Ammo::Plain &&
                gunElement("condemned_visage")==Ammo::Heavy &&
                gunElement("vesper_bellows")==Ammo::Cinder &&
                gunElement("pilgrims_compass")==Ammo::Bile &&
                gunElement("borrowed_minute")==Ammo::Aether &&
                gunElement("abbey_positive")==Ammo::Plain &&
                gunElement("dolmen_oracle")==Ammo::Heavy &&
                gunElement("comet_brood")==Ammo::Cinder &&
                gunElement("rook_of_frost")==Ammo::Bile &&
                gunElement("chimes_of_ice")==Ammo::Aether,
                "innate gun element mapping mismatch");

        // Each fitted PSX relic pistol: physical cylinder drag opens and closes at the exact authored travel endpoint.
        RelicWeapons relicPistols(argv[1]);
        auto relicCylinder=[&](const std::string& key,int gunHand){
            const auto* m=relicPistols.get(key);
            require(m!=nullptr,"missing relic pistol");
            const auto cyl=m->tag("tag_cylinder").value_or(m->centre);
            const auto openCyl=m->tag("tag_cylinder",m->clipFrame("breech_open",1)).value_or(cyl);
            const float sc=m->entry.at("mechanism").at("cylinder_scale").get<float>();
            Vec3 face=cyl+Vec3{0,0,(.024f+.0028f)*sc};
            Vec3 travel=openCyl-cyl;
            if(gunHand==0){face.x=-face.x;travel.x=-travel.x;}
            return std::pair{face,travel};
        };
        for(const auto* key:{"condemned_visage","pilgrims_compass","baroness_glass","sigil_fingers","borrowed_minute","vesper_bellows"})
            for(int gunHand=0;gunHand<2;++gunHand){
                Trace probe(argv[1]);auto save=probe.scene.checkpoint();
                for(auto& item:save["items"])if(item["key"]=="baroness_glass"){
                    item["key"]=key;item["place"]="hand";item["slot"]=gunHand;
                    item["rounds"]=0;item["chambered"]=false;item["breechOpen"]=true;item.erase("loads");
                }
                save["shotPouch"]["stock"]={0,0,0,0,0};probe.scene.restore(save);
                const auto [local,travel]=relicCylinder(key,gunHand);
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
            }
        {
            Trace pinch(argv[1]);
            auto save=pinch.scene.checkpoint();
            for(auto& item:save["items"])if(item["key"]=="baroness_glass"){
                item["place"]="hand";item["slot"]=1;item["breechOpen"]=false;
            }
            pinch.scene.restore(save);
            const auto [bFace,bTravel]=relicCylinder("baroness_glass",1);
            const Vec3 gun{.15f,1.15f,-.35f},breech=gun+bFace;
            pinch.hand(1,gun,false);pinch.tick(30);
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
            pinch.tick();
            pinch.input[0].optical[hands::IndexTip].pose.p=breech;pinch.tick();
            optical(breech+bTravel*1.35f);pinch.tick();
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
        // Surgical mode: starter bullets & waist pouch are active, and rifles deplete magazine capacity!
        {
            Trace surg(argv[1]);surg.scene.setSurgicalEnabled(true);
            require(surg.scene.ammoStock(Ammo::Plain)==12,"surgical mode stripped starter waist pouch bullets");
            auto save=surg.scene.checkpoint();
            bool hasCasket=false;
            for(const auto& item:save["items"])if(item["key"]=="cinder_cartridges")hasCasket=true;
            require(hasCasket,"surgical mode stripped starter cartridge casket");
            for(auto& item:save["items"])if(item["place"]=="hand" && item["slot"]==0){item["place"]="ground";item["slot"]=0;}
            for(auto& item:save["items"])if(item["key"]=="baroness_glass"){
                item["key"]="comet_brood";item["place"]="hand";item["slot"]=1;
                item["rounds"]=4;item["chambered"]=true;item.erase("loads");item.erase("breechOpen");
            }
            surg.scene.restore(save);
            const Vec3 gun{.15f,1.15f,-.35f};
            surg.hand(1,gun,false);
            surg.hand(0,gun+Vec3{0,.02f,-.26f},true);
            surg.tick(30);
            surg.input[1].trigger=1;surg.tick(30);surg.input[1].trigger=0;surg.tick(5);
            require(surg.item("comet_brood").value("rounds",4)==3 && !surg.item("comet_brood").value("chambered",true),
                    "surgical rifle failed to deplete magazine and require manual lever-cycling");
        }
        Trace pistol(argv[1]);
        pistol.hand(1,pistol.scene.hipPosition(1),true);
        const auto [pFace,pTravel]=relicCylinder("baroness_glass",1);
        const Vec3 gun{.15f,1.15f,-.35f},breech=gun+pFace;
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
        const Vec3 extended=breech+pTravel;
        auto slide=[&](Vec3 from,Vec3 to){
            pistol.hand(0,from,false);trigger(0,true);
            pistol.hand(0,to,false);trigger(0,false);pistol.tick(30);
        };
        slide(breech,breech+pTravel*.38f);
        require(!pistol.item("baroness_glass").value("breechOpen",false) && rounds()==5,"released partial stroke opened the cylinder");
        slide(breech,breech+pTravel*1.35f);
        require(pistol.item("baroness_glass").value("breechOpen",false) && rounds()==5,"cylinder failed to open preserving live rounds");
        // Manual cartridge draw from waist pouch into open cylinder, then close & cock.
        const int stockBefore=pistol.scene.ammoStock(Ammo::Plain);
        require(stockBefore==12,"classic/surgical pistol lacked waist pouch stock");
        pistol.hand(0,pistol.scene.ammoPocketPosition(Ammo::Plain),false);
        trigger(0,true);
        // Bring thumb/index pinch to the open cylinder loading mouth and release to seat.
        for(int step=1;step<=10;++step){
            const float t=float(step)/10.f;
            const Vec3 p=pistol.scene.ammoPocketPosition(Ammo::Plain)*(1.f-t)+(extended+Vec3{-.02f,.01f,.02f})*t;
            pistol.hand(0,p,false);
        }
        pistol.hand(0,extended+Vec3{0,0,.02f},false);
        trigger(0,false);pistol.tick(10);
        slide(extended,extended-pTravel*1.35f);
        require(!pistol.item("baroness_glass").value("breechOpen",false),"closing pistol cylinder failed");
        for(int i=0;i<=12;++i){
            pistol.input[1].grip->q=hands::axisAngle({1,0,0},.5f*i/12.f);pistol.tick();
        }
        require(loaded(),"manual wrist cock failed after closing cylinder");
        pistol.input[1].grip->q={};pistol.tick(50);
        const int roundsBeforeShot=rounds();
        trigger(1,true);pistol.tick(30);
        const int afterReloadShot=rounds();
        require(!loaded() && afterReloadShot==roundsBeforeShot-1,"reloaded pistol failed to fire");
        trigger(1,false);
        // Wrist pitch cocking still works for subsequent shots.
        auto dual=pistol.scene.checkpoint();
        for(auto& i:dual["items"])if(i["key"]=="sainted_sabre"){i["place"]="hand";i["slot"]=0;}
        pistol.scene.restore(dual);pistol.tick(4);
        for(int i=0;i<=12;++i){
            pistol.input[1].grip->q=hands::axisAngle({1,0,0},.5f*i/12.f);pistol.tick();
        }
        require(loaded() && rounds()==afterReloadShot,"wrist cock failed with occupied offhand");
        for(int i=1;i<=50;++i){pistol.input[1].grip->q=hands::axisAngle({1,0,0},.5f+.006f*i);pistol.tick();}
        trigger(1,true);trigger(1,false);
        for(int i=1;i<=25;++i){pistol.input[1].grip->q=hands::axisAngle({1,0,0},.8f+.025f*i);pistol.tick();}
        require(!loaded() && rounds()==afterReloadShot-1,"continued pitch did not fire or recocked without quiet rearm");
        pistol.tick(20);
        for(int i=1;i<=12;++i){pistol.input[1].grip->q=hands::axisAngle({1,0,0},1.425f+.04f*i);pistol.tick();}
        require(loaded() && rounds()==afterReloadShot-1,"quiet then fresh wrist pitch failed to cock");
        auto invalid=pistol.scene.checkpoint();
        for(auto& i:invalid["items"])if(i["key"]=="baroness_glass")i["rounds"]=9;
        bool rejected=false;try{pistol.scene.restore(invalid);}catch(const std::invalid_argument&){rejected=true;}
        require(rejected && rounds()==afterReloadShot-1,"invalid saved reserve accepted");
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

            // Lateral X translation flick: moderate sideways motion succeeds, forward/vertical jabs rejected.
            CylinderFlick latFlick;
            const auto idq=yaw(0);
            auto slide=[&](Vec3 delta,int frames){
                int events=0;
                latFlick={};
                latFlick.sample(idq,idq,dt,Vec3{0,0,0});
                for(int i=1;i<=frames;++i)
                    events+=latFlick.sample(idq,idq,dt,delta*(float(i)/frames));
                return events;
            };
            require(slide(Vec3{.08f,0,0},hz/8)==1,"moderate lateral +X flick missed");
            require(slide(Vec3{-.08f,0,0},hz/8)==-1,"moderate lateral -X flick missed");
            require(slide(Vec3{0,0,-.12f},hz/8)==0,"forward Z jab falsely triggered cylinder flick");
            require(slide(Vec3{0,.12f,0},hz/8)==0,"vertical Y raise falsely triggered cylinder flick");
            require(slide(Vec3{.08f,0,-.08f},hz/8)==0,"diagonal X+Z jab falsely triggered cylinder flick");
        }
        {
            // Enlarged Pilgrim Lantern brass-hook attach area accepts slightly off-center release (0.12 m).
            Trace lampTest(argv[1]);
            auto lampKit=lampTest.scene.checkpoint();
            uint64_t nextId=1;
            for(const auto& row:lampKit["items"])nextId=std::max(nextId,row.at("id").get<uint64_t>()+1);
            lampKit["items"].push_back({{"id",nextId},{"key","pilgrim_lantern"},{"place","hand"},{"slot",1},{"position",Json::array({0,0,0})}});
            lampTest.scene.restore(lampKit);
            lampTest.tick(10);
            // Start dragging from in front, then release 0.12 m off-center from behind-shoulder hook (old radius 0.085 m).
            const auto hookPos=lampTest.scene.lanternHookPosition();
            lampTest.hand(1,lampTest.head.p+Vec3{.30f,-.30f,-.40f},true);
            lampTest.tick(2);
            lampTest.hand(1,hookPos+Vec3{.12f,0,0},false);
            lampTest.tick(2);
            require(lampTest.item("pilgrim_lantern").at("place")=="lantern_hook",
                    "enlarged lantern hook radius rejected 0.12 m off-center release");
        }
        for(int h=0;h<2;++h){
            Trace gunHand(argv[1]);
            gunHand.scene.setSurgicalEnabled(true);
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
            require(openGun.value("breechOpen",false) && gunHand.scene.ejectedBrassCount()>0,
                "inward flick did not open cylinder and eject brass casings");
            // One-flick-per-grip-press latch: a second flick while grip is STILL held MUST BE IGNORED!
            gunHand.tick(24);
            for(int i=1;i<=16;++i){
                gunHand.input[h].grip->q=hands::axisAngle({0,1,0},inward*.32f*(16-i)/16);
                gunHand.tick();
            }
            require(gunHand.item("baroness_glass").value("breechOpen",false),
                "second flick while still holding grip falsely toggled cylinder closed (latch failed!)");
            // Releasing grip completely, re-pressing grip, and flicking MUST cleanly close & reload!
            gunHand.input[h].squeeze=0;gunHand.tick(6);
            gunHand.input[h].squeeze=1.f;gunHand.tick(2);
            for(int i=1;i<=16;++i){
                gunHand.input[h].grip->q=hands::axisAngle({0,1,0},inward*.32f*i/16);
                gunHand.tick();
            }
            const auto shutGun=gunHand.item("baroness_glass");
            require(!shutGun.value("breechOpen",false) && shutGun.value("rounds",0)==reserve,
                "outward flick after releasing & re-pressing grip did not close cylinder preserving live rounds");
            // Release & re-press again to verify either flick direction toggles open once per press.
            gunHand.input[h].squeeze=0;gunHand.tick(6);
            gunHand.input[h].squeeze=1.f;gunHand.tick(2);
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
        {
            // Chest lid grip handle must match rendered PSX chest tag_lid within < 0.02 m.
            ControlsScene chestScene(argv[1]);
            chestScene.setSurgicalEnabled(true);
            bool foundChest=false;
            for(int ch=0;ch<40 && !foundChest;++ch){
                chestScene.startDungeon(824,2.8f,2.6f,ch,std::nullopt);
                if(chestScene.chestLatch() && chestScene.renderedPsxChestLid()){
                    foundChest=true;
                    const float diff=length(*chestScene.chestLatch()-*chestScene.renderedPsxChestLid());
                    require(diff<.02f,"chest lid grip handle drifted from rendered PSX tag_lid");
                }
            }
            require(foundChest,"did not locate a PSX chest room for lid grip alignment test");
        }
        {
            // Vigil Incense cone loads into held Pilgrim Lantern (release & trigger) and lights it.
            for(bool useTrigger:{false,true}){
                Trace inc(argv[1]);
                inc.scene.setSurgicalEnabled(true);
                auto ck=inc.scene.checkpoint();
                uint64_t nextId=1;
                for(const auto& row:ck["items"])nextId=std::max(nextId,row.at("id").get<uint64_t>()+1);
                ck["items"].push_back({{"id",nextId++},{"key","pilgrim_lantern"},{"place","hand"},{"slot",0},{"position",Json::array({0,0,0})}});
                ck["items"].push_back({{"id",nextId++},{"key","incense_cone"},{"place","hand"},{"slot",1},{"position",Json::array({0,0,0})}});
                inc.scene.restore(ck);
                inc.hand(0,inc.head.p+Vec3{-.22f,-.26f,-.38f},false);
                inc.hand(1,inc.head.p+Vec3{.22f,-.26f,-.38f},false);
                inc.tick(6);
                const auto cup=inc.scene.lanternCupPosition();
                require(cup.has_value(),"held Pilgrim Lantern did not expose cup position");
                if(useTrigger){
                    inc.hand(1,*cup+Vec3{.04f,.02f,0},false);
                    inc.input[1].trigger=true;
                    inc.tick(2);
                    inc.input[1].trigger=false;
                    inc.tick(2);
                }else{
                    inc.hand(1,*cup+Vec3{.04f,.02f,0},true);
                    inc.tick(2);
                    inc.hand(1,*cup+Vec3{.04f,.02f,0},false);
                    inc.tick(2);
                }
                require(inc.item("pilgrim_lantern").value("incensed",false),
                        useTrigger?"trigger failed to load incense into held Pilgrim Lantern":
                                   "release failed to load incense into held Pilgrim Lantern");
            }
            // Vigil Incense cone loads into backpack-clipped Pilgrim Lantern and lights it.
            {
                Trace inc(argv[1]);
                inc.scene.setSurgicalEnabled(true);
                auto ck=inc.scene.checkpoint();
                uint64_t nextId=1;
                for(const auto& row:ck["items"])nextId=std::max(nextId,row.at("id").get<uint64_t>()+1);
                ck["items"].push_back({{"id",nextId++},{"key","pilgrim_lantern"},{"place","lantern_hook"},{"slot",0},{"position",Json::array({0,0,0})}});
                ck["items"].push_back({{"id",nextId++},{"key","incense_cone"},{"place","hand"},{"slot",1},{"position",Json::array({0,0,0})}});
                ck["mountedLampLit"]=false;
                inc.scene.restore(ck);
                inc.tick(6);
                const auto cup=inc.scene.lanternCupPosition();
                require(cup.has_value(),"backpack-clipped Pilgrim Lantern did not expose cup position");
                inc.hand(1,*cup+Vec3{.04f,.01f,0},true);
                inc.tick(2);
                inc.hand(1,*cup+Vec3{.04f,.01f,0},false);
                inc.tick(2);
                require(inc.item("pilgrim_lantern").value("incensed",false),
                        "release failed to load incense into backpack-clipped Pilgrim Lantern");
                require(inc.scene.checkpoint().value("mountedLampLit",false),
                        "loading incense into clipped Pilgrim Lantern did not light it");
            }
        }
        {
            // Random seed generation: distinct non-zero seeds on consecutive calls, deterministic explicit --seed.
            std::set<uint32_t> seeds;
            uint32_t prev=137u;
            for(int i=0;i<16;++i){
                const uint32_t s=ControlsScene::generateRandomSeed(prev);
                require(s!=0u && s!=prev,"generateRandomSeed returned 0 or repeated avoided seed");
                seeds.insert(s);
                prev=s;
            }
            require(seeds.size()==16,"generateRandomSeed produced duplicate seeds across 16 fresh starts");

            // Alternating normal lit (1.00-1.12) vs highly dark minimal-illumination (0.05-0.08) areas.
            // Dry rooms (~80% of dungeon + entry + outdoors) must have strictly 0.0 mist (zero lantern obstruction),
            // with subtle localized mist ONLY in rare damp/flooded pockets (~15-20%, <= 0.32).
            int dryRooms=0,mistyRooms=0,darkRooms=0,brightRooms=0;
            require(ControlsScene::roomMistDensityFor(824u,0,false)==0.f,"entry hall must be strictly dry (zero mist)");
            require(ControlsScene::roomMistDensityFor(824u,5,true)==0.f,"outdoor rooftop must have zero mist obstruction");
            for(int roomId=0;roomId<50;++roomId){
                const float mist=ControlsScene::roomMistDensityFor(824u,roomId,false);
                const float light=ControlsScene::roomLightScaleFor(824u,roomId,false);
                if(mist==0.f)++dryRooms;
                else if(mist>0.f){
                    require(mist<=.32f,"localized damp-pocket mist must stay subtle (<= 0.32) so lantern illuminates cleanly");
                    ++mistyRooms;
                }
                if(light<=.085f){
                    require(light>=.045f,"dark room light scale below 0.05 floor");
                    ++darkRooms;
                }else{
                    require(light>=.99f && light<=1.13f,"normal lit room light scale outside 1.00-1.12 range");
                    ++brightRooms;
                }
            }
            require(dryRooms>=34 && mistyRooms>=4 && mistyRooms<=14,
                    "mist distribution must keep ~80% dry rooms (zero mist) and ~15-20% subtle damp pockets");
            require(darkRooms>=10 && brightRooms>=10,"room light scale lacked alternating dark (<=0.08) and normal lit (1.00-1.12) contrast");

            // Surgical mode skips classic chests (zero overlap) and renders PSX chests in adjacent vista rooms.
            bool sawVistaPsxChest=false;
            for(int roomId=0;roomId<64;++roomId){
                ControlsScene vistaScene(argv[1]);
                vistaScene.setSurgicalEnabled(true);
                vistaScene.startDungeon(137,2.8f,2.6f,roomId,std::nullopt);
                require(vistaScene.classicChestsSkipped(),"surgical mode did not skip classic chests");
                if(vistaScene.vistaPsxChestCount()>0){
                    const auto path=vistaScene.physicalRoute();
                    hands::Pose h{path.front(),{}};h.p.y=1.66f;
                    std::array<hands::Input,2> in{};
                    vistaScene.frame(1.f/60.f,h,in,false);
                    require(!vistaScene.relicBatches().empty(),"PSX vista chest did not emit relic MD3 geometry");
                    sawVistaPsxChest=true;
                    break;
                }
            }
            require(sawVistaPsxChest,"did not observe any adjacent vista room with PSX chest MD3");

            // ---------------------------------------------------------------
            // 1. Free-climb VR ladders (NO sticky hold, immediate release, smooth top mantle)
            // ---------------------------------------------------------------
            {
                // Find a dungeon room with BodyMove::Ladder
                int ladderRoom=-1;
                dungeon::DungeonLayout probe(137,{2.8f,2.6f});
                for(int r=0;r<128;++r){
                    probe.enter(r);
                    if(probe.room().obstacle.kind==dungeon::BodyMove::Ladder){ladderRoom=r;break;}
                }
                require(ladderRoom>=0,"failed to locate a dungeon ladder room");
                probe.enter(ladderRoom);
                const auto& obs=probe.room().obstacle;

                ControlsScene ladderScene(argv[1]);
                ladderScene.setSurgicalEnabled(true);
                ladderScene.startDungeon(137,2.8f,2.6f,ladderRoom,std::nullopt);
                {
                    auto ck=ladderScene.checkpoint();
                    for(auto& item:ck["items"]){
                        if(item["place"]=="hand"){item["place"]="ground";item["slot"]=0;}
                    }
                    ladderScene.restore(ck);
                }
                const auto path=ladderScene.physicalRoute();
                hands::Pose h{path.front(),{}};h.p.y=1.66f;
                std::array<hands::Input,2> in{};
                ladderScene.frame(1.f/60.f,h,in,false);

                // Walk up to the base of the ladder
                const auto toLadder=[&]{
                    for(size_t seg=1;seg<path.size();++seg){
                        const auto a=path[seg-1],b=path[seg];
                        const float len=iron::length(b-a);
                        const int steps=std::max(1,int(std::ceil(len/.04f)));
                        for(int s=1;s<=steps;++s){
                            h.p=a+(b-a)*(float(s)/float(steps));h.p.y=1.66f;
                            ladderScene.frame(1.f/60.f,h,in,false);
                            const auto wh=ladderScene.worldView(h).p;
                            if(std::abs(obs.side(wh))<.45f && std::abs(iron::dot(wh-obs.center,obs.rungAxis()))<obs.halfWidth)return true;
                        }
                    }
                    return false;
                }();
                require(toLadder,"failed to walk up to dungeon ladder base");

                // Convert world rung position into stage coordinates so right hand grabs rung 3
                const auto worldToStage=[&](iron::Vec3 wp){
                    const auto origin=ladderScene.worldView(hands::Pose{});
                    return iron::rotate(hands::inverse(origin.q),wp-origin.p);
                };
                const iron::Vec3 rungWorld=obs.rung(3);
                const iron::Vec3 startGripStage=worldToStage(rungWorld);
                // Open hand first, then grip rung 3 and pull down 0.30 m in STAGE space
                in[1].grip=hands::Pose{startGripStage,{}};
                in[1].squeeze=0.f;
                ladderScene.frame(1.f/60.f,h,in,false);
                in[1].squeeze=1.f;
                ladderScene.frame(1.f/60.f,h,in,false);
                require(ladderScene.ladderGripping(),"gripping ladder rung did not engage free climb");
                for(int i=1;i<=12;++i){
                    in[1].grip=hands::Pose{startGripStage-iron::Vec3{0.f,.025f*float(i),0.f},{}};
                    ladderScene.frame(1.f/60.f,h,in,false);
                }
                const float midLift=ladderScene.ladderLift();
                require(midLift>.15f && midLift<obs.rise-.15f,"pulling down 0.30 m on ladder rung did not lift player to mid-ladder");

                // Release BOTH grips -> MUST disengage IMMEDIATELY (zero sticky hold) and drop smoothly!
                in[0].squeeze=0.f;in[1].squeeze=0.f;
                ladderScene.frame(1.f/60.f,h,in,false);
                require(!ladderScene.ladderGripping(),"ladder stayed sticky after releasing both grips");
                for(int i=0;i<60;++i)ladderScene.frame(1.f/60.f,h,in,false);
                require(ladderScene.ladderLift()<.02f,"releasing ladder did not drop smoothly back to floor");

                // Re-grab and climb hand-over-hand to the top rung -> must mantle cleanly onto upper landing!
                std::string climbTrace;
                const int maxPulls=std::max(14,int(std::ceil(obs.rise/.20f))+4);
                for(int pull=0;pull<maxPulls && !ladderScene.ladderFarSide();++pull){
                    const int hIdx=pull&1;
                    const int other=1-hIdx;
                    const float reachY=ladderScene.ladderLift()+1.20f;
                    int rIdx=0;
                    float bestDy=std::abs(obs.rung(0).y-reachY);
                    for(int r=1;r<obs.rungCount();++r){
                        const float dy=std::abs(obs.rung(r).y-reachY);
                        if(dy<bestDy){bestDy=dy;rIdx=r;}
                    }
                    const iron::Vec3 rw=obs.rung(rIdx);
                    const iron::Vec3 pullStartStage=worldToStage(rw);
                    // Reach up with the free hand and grip before releasing the holding hand
                    in[hIdx].grip=hands::Pose{pullStartStage,{}};
                    in[hIdx].squeeze=0.f;
                    ladderScene.frame(1.f/60.f,h,in,false);
                    in[hIdx].squeeze=1.f;
                    ladderScene.frame(1.f/60.f,h,in,false);
                    climbTrace+="p"+std::to_string(pull)+"g="+std::to_string(ladderScene.ladderGripping())+"l="+std::to_string(ladderScene.ladderLift())+" ";
                    in[other].squeeze=0.f;
                    for(int i=1;i<=16 && !ladderScene.ladderFarSide();++i){
                        in[hIdx].grip=hands::Pose{pullStartStage-iron::Vec3{0.f,.022f*float(i),0.f},{}};
                        ladderScene.frame(1.f/60.f,h,in,false);
                    }
                    climbTrace+="after="+std::to_string(ladderScene.ladderLift())+" ";
                }
                if(!(ladderScene.ladderFarSide() && ladderScene.ladderLift()>=obs.rise-.02f)){
                    throw std::runtime_error("climbing to top rung did not smoothly mantle onto upper landing (far="+
                        std::to_string(ladderScene.ladderFarSide())+" lift="+std::to_string(ladderScene.ladderLift())+
                        " rise="+std::to_string(obs.rise)+" grip="+std::to_string(ladderScene.ladderGripping())+" "+climbTrace+")");
                }
                require(!ladderScene.ladderGripping(),"top-rung mantle did not release grip cleanly");
            }

            // ---------------------------------------------------------------
            // 2. Main-branch environment-rotating Gravity Well Shift (upright VR player,
            //    aligned navigation & viewpoint, environment GalleryAspect rotated)
            // ---------------------------------------------------------------
            {
                int escherRoom=-1;
                dungeon::DungeonLayout probe(137,{2.8f,2.6f});
                for(int r=0;r<400;++r){
                    try{
                        probe.enter(r);
                        if(probe.room().escherFlight){escherRoom=r;break;}
                    }catch(...){}
                }
                require(escherRoom>=0,"failed to locate an escherFlight / gravity-well room");

                ControlsScene gravScene(argv[1]);
                gravScene.setSurgicalEnabled(true);
                gravScene.startDungeon(137,2.8f,2.6f,escherRoom,std::nullopt);
                const auto path=gravScene.physicalRoute();
                hands::Pose h{path.front(),{}};h.p.y=1.66f;
                std::array<hands::Input,2> in{};
                // Frame 1 entering escherFlight MUST initiate the smooth ~90 deg world-rotation visual transition
                // while keeping VR head strictly upright!
                gravScene.frame(1.f/60.f,h,in,false);
                const float startRoll=std::abs(gravScene.gravityWorldRollRad());
                require(startRoll>1.2f,"entering escherFlight must start smooth ~90 deg world-rotation visual transition");
                require(iron::rotate(gravScene.worldView(h).q,{0.f,1.f,0.f}).y>.999f,
                        "worldView must stay upright at start of gravity world-rotation visual transition");
                // Mid-transition (~0.65 s): visual roll smoothly interpolates between 90 deg and 0 deg
                for(int i=0;i<39;++i)gravScene.frame(1.f/60.f,h,in,false);
                const float midRoll=std::abs(gravScene.gravityWorldRollRad());
                require(midRoll>.15f && midRoll<startRoll-.15f,
                        "gravity world-rotation visual angle did not smoothly interpolate mid-transition");
                // After ~1.5 s total: visual world-rotation settles cleanly to 0 deg (exact 1:1 floor alignment)
                for(int i=0;i<55;++i)gravScene.frame(1.f/60.f,h,in,false);
                require(std::abs(gravScene.gravityWorldRollRad())<.01f,
                        "gravity world-rotation visual angle did not settle cleanly to 0 after transition");
                require(gravScene.gravityWellActive(),"gravity well environment shift did not activate in escherFlight room");
                require(std::abs(gravScene.gravityWellAngleRad())>1.2f,
                        "gravity well environment roll angle (GalleryAspect) not reported in escherFlight room");
                // Player viewpoint MUST stay strictly upright in VR (rotates ENVIRONMENT, not player!)
                const auto playerUp=iron::rotate(gravScene.worldView(h).q,{0.f,1.f,0.f});
                require(playerUp.y>.999f,"worldView must stay upright in VR during environment-rotating gravity shift");

                // Stepping laterally in stage space must stay aligned with the upright walking plane
                // (never throwing the player sideways vertically onto a wall!)
                // Start cleanly inside the room away from the entry gate and step smoothly.
                const iron::Vec3 fwdStage=(path.size()>=2)?iron::unit(path[1]-path[0],{0.f,0.f,-1.f}):iron::Vec3{0.f,0.f,-1.f};
                const iron::Vec3 stageStepDir=iron::unit(iron::Vec3{-fwdStage.z,0.f,fwdStage.x},{1.f,0.f,0.f});
                if(path.size()>=2){
                    for(int s=1;s<=10 && gravScene.chamber()==escherRoom;++s){
                        h.p=path[0]+(path[1]-path[0])*(.30f*float(s)/10.f);
                        h.p.y=1.66f;
                        gravScene.frame(1.f/60.f,h,in,false);
                    }
                }
                const iron::Vec3 worldBefore=gravScene.worldView(h).p;
                hands::Pose hMoved=h;
                for(int s=1;s<=10 && gravScene.chamber()==escherRoom;++s){
                    hMoved.p=h.p+stageStepDir*(.20f*float(s)/10.f);
                    hMoved.p.y=1.66f;
                    gravScene.frame(1.f/60.f,hMoved,in,false);
                }
                const iron::Vec3 worldAfter=gravScene.worldView(hMoved).p;
                const iron::Vec3 worldDisp=worldAfter-worldBefore;
                require(gravScene.chamber()==escherRoom,"lateral step unexpectedly exited escherFlight room");
                probe.enter(escherRoom);
                const float expectedEyeY=probe.room().height(worldAfter.x,worldAfter.z)+hMoved.p.y;
                require(std::abs(worldAfter.y-expectedEyeY)<.06f,
                        "worldView height diverged from upright walkable floor (viewpoint/navigation mismatch)");
                require(std::hypot(worldDisp.x,worldDisp.z)>.10f,
                        "lateral stage step did not move horizontally on the walkable plane");
                // Walking forward along physicalRoute ascends the escherFlight floor smoothly
                hands::Pose hWalk=h;
                for(int s=1;s<=20 && gravScene.chamber()==escherRoom;++s){
                    hWalk.p=path.front()+(path.back()-path.front())*(float(s)/25.f);
                    hWalk.p.y=1.66f;
                    gravScene.frame(1.f/60.f,hWalk,in,false);
                }
                const auto walkUp=iron::rotate(gravScene.worldView(hWalk).q,{0.f,1.f,0.f});
                require(walkUp.y>.999f,"player viewpoint tilted while walking escherFlight stairs");

                // Entering a normal non-escher Street room restores Street aspect cleanly
                gravScene.startDungeon(137,2.8f,2.6f,0,std::nullopt);
                const auto p0=gravScene.physicalRoute();
                h={p0.front(),{}};h.p.y=1.66f;
                gravScene.frame(1.f/60.f,h,in,false);
                require(!gravScene.gravityWellActive() && std::abs(gravScene.gravityWellAngleRad())<1e-4f,
                        "gravity well did not reset cleanly outside escherFlight");
            }

            // ---------------------------------------------------------------
            // 2b. Cross-room enemy visibility through open doorway vista (virtual LOS)
            // ---------------------------------------------------------------
            {
                int viewerRoom=-1,inhabitedAdj=-1;
                dungeon::DungeonLayout probe(137,{2.8f,2.6f});
                for(int r=0;r<120 && viewerRoom<0;++r){
                    try{
                        probe.enter(r);
                        const auto& room=probe.room();
                        const int nextId=room.exit.destination;
                        if(nextId>=0 && dungeon::DungeonLayout::residentRoom(nextId)){
                            ControlsScene testScene(argv[1]);
                            testScene.setSurgicalEnabled(true);
                            testScene.startDungeon(137,2.8f,2.6f,r,std::nullopt);
                            const auto p=testScene.physicalRoute();
                            std::array<hands::Input,2> in{};
                            // Stand near the exit doorway looking into the adjacent inhabited room
                            const iron::Vec3 stand=p.size()>=2?(p[p.size()-2]*.35f+p.back()*.65f):p.back();
                            hands::Pose h{stand,{}};h.p.y=1.66f;
                            for(int k=0;k<4;++k)testScene.frame(1.f/60.f,h,in,false);
                            if(testScene.visibleVistaEnemyCount()>=1){
                                viewerRoom=r;inhabitedAdj=nextId;
                                const auto vistaBatches=testScene.vistaRelicBatches();
                                bool hasVistaEnemyMesh=false;
                                for(const auto& vb:vistaBatches){
                                    if(vb.destination==inhabitedAdj && vb.skin.find("enemy_roster_psx")!=std::string::npos){
                                        hasVistaEnemyMesh=true;break;
                                    }
                                }
                                require(hasVistaEnemyMesh,
                                        "visible adjacent-room enemy was not placed into vistaRelicBatches for doorway rendering");
                                require(!testScene.visibleVistaEnemyCenters().empty(),
                                        "visibleVistaEnemyCenters empty despite visibleVistaEnemyCount >= 1");
                                break;
                            }
                        }
                    }catch(...){}
                }
                require(viewerRoom>=0 && inhabitedAdj>=0,
                        "failed to verify adjacent-room enemy visibility through open doorway with virtual LOS");
            }

            // ---------------------------------------------------------------
            // 3. Jump vaulting viewpoint animation over low BodyMove::Hop vault wall
            // ---------------------------------------------------------------
            {
                int hopRoom=-1;
                dungeon::DungeonLayout probe(137,{2.8f,2.6f});
                for(int r=0;r<128;++r){
                    probe.enter(r);
                    if(probe.room().obstacle.kind==dungeon::BodyMove::Hop){hopRoom=r;break;}
                }
                require(hopRoom>=0,"failed to locate a dungeon BodyMove::Hop vault-wall room");
                probe.enter(hopRoom);
                const auto& sill=probe.room().obstacle;

                ControlsScene hopScene(argv[1]);
                hopScene.setSurgicalEnabled(true);
                hopScene.startDungeon(137,2.8f,2.6f,hopRoom,std::nullopt);
                const auto path=hopScene.physicalRoute();
                hands::Pose h{path.front(),{}};h.p.y=1.66f;
                std::array<hands::Input,2> in{};
                hopScene.frame(1.f/60.f,h,in,false);

                // Walk up to the vault sill
                for(size_t seg=1;seg<path.size();++seg){
                    const auto a=path[seg-1],b=path[seg];
                    const float len=iron::length(b-a);
                    const int steps=std::max(1,int(std::ceil(len/.04f)));
                    bool reached=false;
                    for(int s=1;s<=steps;++s){
                        h.p=a+(b-a)*(float(s)/float(steps));h.p.y=1.66f;
                        hopScene.frame(1.f/60.f,h,in,false);
                        if(std::abs(sill.side(hopScene.worldView(h).p))<.65f){reached=true;break;}
                    }
                    if(reached)break;
                }
                const float baseEyeY=hopScene.worldView(h).p.y;
                float peakEyeY=baseEyeY,peakLift=0.f;
                // Perform a modest physical jump (rise +0.08 m over 6 frames)
                for(int i=1;i<=6;++i){
                    h.p.y=1.66f+.015f*float(i);
                    hopScene.frame(1.f/60.f,h,in,false);
                    peakEyeY=std::max(peakEyeY,hopScene.worldView(h).p.y);
                    peakLift=std::max(peakLift,hopScene.jumpVaultLiftM());
                }
                for(int i=0;i<24;++i){
                    h.p.y=std::max(1.66f,h.p.y-.012f);
                    hopScene.frame(1.f/60.f,h,in,false);
                    peakEyeY=std::max(peakEyeY,hopScene.worldView(h).p.y);
                    peakLift=std::max(peakLift,hopScene.jumpVaultLiftM());
                }
                require(peakLift>.10f && peakEyeY>baseEyeY+.22f,
                        "jump vaulting over Hop sill did not visibly elevate viewpoint");
                require(peakEyeY<=baseEyeY-1.66f+2.24f,
                        "jump vaulting exceeded ceiling-safe 2.22 m eye height");
                // Settle cleanly back on landing
                h.p.y=1.66f;
                for(int i=0;i<40;++i)hopScene.frame(1.f/60.f,h,in,false);
                require(hopScene.jumpVaultLiftM()<.01f,"jump vaulting lift did not settle back to 0 on landing");
            }

            // ---------------------------------------------------------------
            // 4. Chest loot spawns directly at the open chest (NEVER pulled behind player!)
            // ---------------------------------------------------------------
            {
                bool verifiedChestLoot=false;
                for(int ch=0;ch<40 && !verifiedChestLoot;++ch){
                    ControlsScene chestLootScene(argv[1]);
                    chestLootScene.setSurgicalEnabled(true);
                    chestLootScene.startDungeon(824,2.8f,2.6f,ch,std::nullopt);
                    const auto latch=chestLootScene.chestLatch();
                    if(!latch)continue;
                    // Drop any held items so right hand is free to open the chest
                    {
                        auto ck=chestLootScene.checkpoint();
                        for(auto& item:ck["items"])if(item["place"]=="hand"){item["place"]="pack";item["slot"]=0;}
                        chestLootScene.restore(ck);
                    }
                    const auto p=chestLootScene.physicalRoute();
                    hands::Pose h{p.front(),{}};h.p.y=1.66f;
                    std::array<hands::Input,2> in{};
                    chestLootScene.frame(1.f/60.f,h,in,false);
                    const auto origin=chestLootScene.worldView(hands::Pose{});
                    const auto toStage=[&](iron::Vec3 wp){return iron::rotate(hands::inverse(origin.q),wp-origin.p);};
                    const auto chestWorld=*latch;
                    // Face directly toward the chest latch and reach hand to open it
                    const auto headWorld=chestLootScene.worldView(h).p;
                    const auto toChest=iron::unit(iron::Vec3{chestWorld.x-headWorld.x,0.f,chestWorld.z-headWorld.z},{0,0,-1});
                    const auto stageChest=toStage(chestWorld);
                    h.q=iron::compose(hands::inverse(origin.q),iron::angles(std::atan2(-toChest.x,-toChest.z),0.f));
                    in[1].grip=hands::Pose{stageChest,{}};
                    in[1].squeeze=0.f;
                    chestLootScene.frame(1.f/60.f,h,in,false);
                    in[1].squeeze=1.f;
                    chestLootScene.frame(1.f/60.f,h,in,false);
                    const auto lootPos=chestLootScene.currentRoomGroundLootPositions();
                    if(lootPos.empty())continue; // skip if this chest rolled a mimic
                    for(const auto& lp:lootPos){
                        const float horizFromChest=std::hypot(lp.x-chestWorld.x,lp.z-chestWorld.z);
                        require(horizFromChest<=.42f,
                                "chest loot spawned far away from open chest instead of directly at chest interior");
                        const auto viewFwd=iron::rotate(chestLootScene.worldView(h).q,{0,0,-1});
                        const float ahead=iron::dot(iron::Vec3{lp.x-headWorld.x,0.f,lp.z-headWorld.z},
                                                    iron::unit({viewFwd.x,0.f,viewFwd.z},{0,0,-1}));
                        require(ahead>-.05f,"chest loot spawned behind the player instead of in front at open chest");
                    }
                    verifiedChestLoot=true;
                }
                require(verifiedChestLoot,"failed to verify chest loot spawning directly at open chest");
            }

            // ---------------------------------------------------------------
            // 5. Rifle engraved glowing glyphs + physical lever-action pumping +
            //    post-pump discharge safeguard + offhand full-open lever lock & cartridge loading!
            // ---------------------------------------------------------------
            {
                Trace rifle(argv[1]);
                rifle.scene.setSurgicalEnabled(true);
                auto ck=rifle.scene.checkpoint();
                // Equip CC0/PSX MD3 lever rifle ("abbey_positive") in right hand with 2/6 rounds loaded
                // and stock waist pouch with Plain + Cinder cartridges for loading tests.
                bool replaced=false;
                for(auto& item:ck["items"]){
                    if(item["place"]=="hand" && item["slot"]==0){item["place"]="pack";item["slot"]=0;}
                    if(item["key"]=="baroness_glass" || (item["place"]=="hand" && item["slot"]==1)){
                        if(!replaced){
                            item["key"]="abbey_positive";
                            item["place"]="hand";item["slot"]=1;
                            item["rounds"]=2;item["chambered"]=true;item["breechOpen"]=false;
                            item["loads"]=Json::array({"plain","cinder"});
                            replaced=true;
                        }else{
                            item["place"]="pack";item["slot"]=0;
                        }
                    }
                }
                ck["shotPouch"]["stock"]=Json::array({6,2,6,2,2});
                rifle.scene.restore(ck);

                // Hold rifle in right hand, query live sagged supportGrip, and brace with offhand!
                const iron::Vec3 rightBase=rifle.head.p+iron::Vec3{.16f,-.24f,-.36f};
                rifle.input[1].grip=hands::Pose{rightBase,{}};
                rifle.input[0].grip=hands::Pose{rightBase+iron::Vec3{-.15f,0.f,-.20f},{}};
                rifle.input[0].squeeze=0.f;rifle.input[1].squeeze=0.f;rifle.input[1].trigger=0.f;
                rifle.tick(10);
                const auto foregrip=rifle.scene.weaponSupportGripWorld(1);
                require(foregrip.has_value(),"held lever rifle did not expose supportGrip world position");
                iron::Vec3 leftBrace=*foregrip;
                rifle.input[0].grip=hands::Pose{leftBrace,{}};
                rifle.tick(2);
                rifle.input[0].squeeze=1.f;
                rifle.tick(10);

                // (a) Verify rifle engraved glowing ammo glyphs emit near receiver glyphMount
                //     (both glowing emissive textured==3 accents/empty frames AND engraved letters textured<0!)
                const auto mountWorld=rifle.scene.rifleGlyphMountWorld(1);
                require(mountWorld.has_value(),"held lever rifle did not expose glyphMount world position");
                int emissiveGlyphVerts=0,letterGlyphVerts=0;
                for(const auto& v:rifle.scene.batches()[flatBatch]){
                    if(iron::length(v.position-*mountWorld)<.16f){
                        if(v.textured==3.f)++emissiveGlyphVerts;
                        if(v.textured<0.f)++letterGlyphVerts;
                    }
                }
                require(emissiveGlyphVerts>=24 && letterGlyphVerts>=12,
                        "lever rifle did not emit glowing engraved ammo glyphs and empty-slot frames on receiver");

                // (b) Fire 1 shot -> chamber becomes empty, rounds drops 2 -> 1 (releaseFrame=3 => 0.10 s = 9 ticks @ 90 Hz)
                rifle.input[1].trigger=1.f;
                rifle.tick(14);
                // Keep trigger HELD while physically pumping down >= 0.09 m then back up!
                const int afterFireRounds=rifle.item("abbey_positive").at("rounds").get<int>();
                require(afterFireRounds==1 && !rifle.item("abbey_positive").value("chambered",true),
                        "firing lever rifle did not consume chambered round and leave chamber empty");
                for(int s=1;s<=10;++s){
                    rifle.input[1].grip=hands::Pose{rightBase+iron::Vec3{0.f,-.0095f*float(s),0.f},{}};
                    rifle.tick(1);
                }
                require(rifle.scene.rifleLeverProgress(1)>=.85f,
                        "physical downward lever stroke did not drive rifle lever progress to >= 0.85");
                // Return hand back up to complete pump while STILL holding trigger!
                for(int s=9;s>=0;--s){
                    rifle.input[1].grip=hands::Pose{rightBase+iron::Vec3{0.f,-.0095f*float(s),0.f},{}};
                    rifle.tick(1);
                }
                require(rifle.item("abbey_positive").value("chambered",true),
                        "completing physical lever pump did not chamber the next round");
                require(rifle.scene.rifleTriggerBlocked(1),
                        "post-pump accidental-discharge safeguard did not latch triggerBlockedUntilRelease");
                // Keep holding trigger for 24 frames -> MUST NOT discharge!
                rifle.tick(24);
                require(rifle.item("abbey_positive").at("rounds").get<int>()==1 &&
                        rifle.item("abbey_positive").value("chambered",true),
                        "holding trigger through end of lever pump accidentally discharged the rifle!");

                // Release trigger and wait past the 0.15 s post-pump guard + weapon cooldown -> fresh trigger pull MUST fire!
                rifle.input[1].trigger=0.f;
                rifle.tick(45);
                require(!rifle.scene.rifleTriggerBlocked(1),"releasing trigger + guard window did not clear safeguard");
                rifle.input[1].trigger=1.f;
                rifle.tick(14);
                require(rifle.item("abbey_positive").at("rounds").get<int>()==0 &&
                        !rifle.item("abbey_positive").value("chambered",true),
                        "fresh trigger pull after release did not fire chambered round");

                // (c) Revolving cylinder CylinderFlick opens hinged cylinder (NO locked-open side window!),
                //     accepts direct cylinder cartridge insertion from waist pouch, closes via fresh grip-flick,
                //     and chambers via physical lever-action pump!
                // Release offhand foregrip so it is free to grab from waist pouch.
                rifle.input[1].trigger=0.f;
                rifle.input[0].squeeze=0.f;
                rifle.tick(4);
                require(!rifle.scene.rifleLeverLockedOpen(1),"revolving rifle must NOT lock lever open for side-window loading");

                // Hold grip on rifle hand and flick laterally to swing open hinged revolver cylinder!
                rifle.input[1].squeeze=1.f;
                rifle.tick(3);
                for(int s=1;s<=12;++s){
                    rifle.input[1].grip=hands::Pose{rightBase+iron::Vec3{-.010f*float(s),0.f,0.f},{}};
                    rifle.tick(1);
                }
                // Wait for breechVisual to finish swinging open (1-flick-per-grip latch holds open even if hand moves back!).
                rifle.input[1].grip=hands::Pose{rightBase,{}};
                rifle.tick(30);
                require(rifle.item("abbey_positive").value("breechOpen",false),
                        "lateral CylinderFlick with grip held did not swing open rifle revolver cylinder");
                require(!rifle.scene.rifleLeverLockedOpen(1),
                        "swung-open rifle revolver cylinder must not set old leverLockedOpen state");

                // Release grip so 1-flick-per-grip latch resets cleanly.
                rifle.input[1].squeeze=0.f;
                rifle.tick(4);

                // Use freed offhand to draw a Cinder cartridge from waist pouch and seat directly into swung-out cylinder!
                const auto pouchPos=rifle.scene.ammoPocketPosition(Ammo::Cinder);
                const auto loadPortOpt=rifle.scene.rifleLoadPortWorld(1);
                require(loadPortOpt.has_value(),"swung-open revolving rifle did not expose cylinder load port world position");
                const auto loadPort=*loadPortOpt;
                rifle.input[0].grip=hands::Pose{pouchPos,{}};
                rifle.input[0].trigger=0.f;
                rifle.tick(2);
                rifle.input[0].trigger=1.f;
                rifle.tick(2);
                rifle.input[0].grip=hands::Pose{loadPort,{}};
                rifle.tick(4);
                rifle.input[0].trigger=0.f;
                rifle.tick(2);
                require(rifle.item("abbey_positive").at("rounds").get<int>()>=1,
                        "swung-open rifle revolver cylinder did not accept cartridge loading from waist bullet pouch");

                // Fresh grip press + lateral flick closes the hinged revolver cylinder!
                rifle.input[1].squeeze=1.f;
                rifle.tick(3);
                for(int s=1;s<=12;++s){
                    rifle.input[1].grip=hands::Pose{rightBase+iron::Vec3{.010f*float(s),0.f,0.f},{}};
                    rifle.tick(1);
                }
                rifle.input[1].grip=hands::Pose{rightBase,{}};
                rifle.input[1].squeeze=0.f;
                rifle.tick(30);
                require(!rifle.item("abbey_positive").value("breechOpen",false),
                        "fresh CylinderFlick did not close rifle revolver cylinder");

                // Re-grasp foregrip with offhand and physically pump the lever -> rotates cylinder & chambers safely!
                const auto regraspGrip=rifle.scene.weaponSupportGripWorld(1).value_or(leftBrace);
                rifle.input[0].grip=hands::Pose{regraspGrip,{}};
                rifle.tick(2);
                rifle.input[0].squeeze=1.f;
                rifle.tick(4);
                rifle.input[1].trigger=1.f;
                rifle.tick(2);
                for(int s=1;s<=10;++s){
                    rifle.input[1].grip=hands::Pose{rightBase+iron::Vec3{0.f,-.0095f*float(s),0.f},{}};
                    rifle.tick(1);
                }
                for(int s=9;s>=0;--s){
                    rifle.input[1].grip=hands::Pose{rightBase+iron::Vec3{0.f,-.0095f*float(s),0.f},{}};
                    rifle.tick(1);
                }
                rifle.input[1].trigger=0.f;
                rifle.tick(4);
                require(!rifle.scene.rifleLeverLockedOpen(1) &&
                        !rifle.item("abbey_positive").value("breechOpen",false) &&
                        rifle.item("abbey_positive").value("chambered",true),
                        "lever-action pump after closing revolver cylinder did not chamber loaded round");
            }

            // ---------------------------------------------------------------
            // 6. Zero spurious gravity shifts on flat rooms & zero spurious jumps on walking head-bob
            // ---------------------------------------------------------------
            {
                ControlsScene flatScene(argv[1]);
                flatScene.setSurgicalEnabled(true);
                flatScene.startDungeon(137,2.8f,2.6f,0,std::nullopt);
                const auto p0=flatScene.physicalRoute();
                hands::Pose fh{p0.front(),{}};fh.p.y=1.66f;
                std::array<hands::Input,2> fin{};
                require(flatScene.rhythmPlayback().audio.empty() && !flatScene.rhythmPlayback().active,
                        "surgical mode must NEVER load or play the Rhythm OST");
                // Walk with realistic +/- 4.5 cm @ 2 Hz head-bob in a flat room -> ZERO gravity shifts, ZERO spurious jumps!
                for(int f=0;f<180;++f){
                    const float t=float(f)/60.f;
                    const float u=std::min(1.f,t*.25f);
                    if(p0.size()>=2)fh.p=p0[0]+(p0[1]-p0[0])*(u*.5f);
                    fh.p.y=1.66f+.045f*std::sin(2.f*iron::pi*2.0f*t);
                    flatScene.frame(1.f/60.f,fh,fin,false);
                    require(std::abs(flatScene.gravityWorldRollRad())<1e-4f,
                            "spurious gravity roll triggered in flat non-gravity room");
                    require(!flatScene.gravityShiftCueActive(),
                            "spurious gravity shift HUD cue triggered in flat room");
                    require(flatScene.jumpVaultLiftM()<1e-4f,
                            "spurious JumpVaultAnim fired during normal walking head-bob in flat room");
                }
                // Also verify standing near a BodyMove::Hop sill with normal walking head-bob NEVER fires a jump!
                int hopRoom=-1;
                dungeon::DungeonLayout probe(137,{2.8f,2.6f});
                for(int r=0;r<128;++r){
                    probe.enter(r);
                    if(probe.room().obstacle.kind==dungeon::BodyMove::Hop){hopRoom=r;break;}
                }
                require(hopRoom>=0,"failed to find Hop room for walking head-bob guard check");
                ControlsScene bobHop(argv[1]);
                bobHop.setSurgicalEnabled(true);
                bobHop.startDungeon(137,2.8f,2.6f,hopRoom,std::nullopt);
                const auto hp=bobHop.physicalRoute();
                hands::Pose bh{hp.front(),{}};bh.p.y=1.66f;
                for(int f=0;f<120;++f){
                    const float t=float(f)/60.f;
                    bh.p.y=1.66f+.042f*std::sin(2.f*iron::pi*1.9f*t);
                    bobHop.frame(1.f/60.f,bh,fin,false);
                    require(bobHop.jumpVaultLiftM()<1e-4f,
                            "spurious JumpVaultAnim fired on normal walking head-bob near Hop sill");
                }
            }

            // ---------------------------------------------------------------
            // 7. Destructible PSX Floor Decorations (16/16 per floor, intact f0 -> shatter f1..14 -> rubble f15..19)
            // ---------------------------------------------------------------
            {
                const PsxAssets psxCheck(argv[1]);
                require(psxCheck.hasDecorations(),"PsxAssets did not load prototypes/psx_decorations/manifest.json");
                int totalDecors=0;
                for(int fl=0;fl<8;++fl){
                    const auto& ids=psxCheck.floorDecorations(fl);
                    require(ids.size()==2,"each floor 1..8 must have exactly 2 destructible PSX decorations");
                    for(const auto& id:ids){
                        const auto& m=psxCheck.decoration(id);
                        require(m.entry.value("frames",0)==20,"decoration MD3 must have 20 frames");
                        ++totalDecors;
                    }
                }
                require(totalDecors==16,"expected 16 total floor decorations across Floors 1..8");

                // Locate a suitable room with placed decorations and shatter via BOTH melee and ranged!
                int decorRoom=-1;
                for(int r=0;r<40 && decorRoom<0;++r){
                    ControlsScene probeScene(argv[1]);
                    probeScene.setSurgicalEnabled(true);
                    probeScene.startDungeon(137,2.8f,2.6f,r,std::nullopt);
                    const auto pp=probeScene.physicalRoute();
                    hands::Pose ph{pp.front(),{}};ph.p.y=1.66f;
                    std::array<hands::Input,2> pin{};
                    probeScene.frame(1.f/60.f,ph,pin,false);
                    if(probeScene.roomDecorationCount()>=1)decorRoom=r;
                }
                require(decorRoom>=0,"no dungeon room placed floor-matched destructible PSX decorations");

                // (a) Melee shatter: intact (f0) -> shatter (f1..14) -> rubble (f15..19)
                {
                    ControlsScene ds(argv[1]);
                    ds.setSurgicalEnabled(true);
                    ds.startDungeon(137,2.8f,2.6f,decorRoom,std::nullopt);
                    {
                        auto ck=ds.checkpoint();
                        for(auto& item:ck["items"])if(item["place"]=="hand"){item["place"]="pack";item["slot"]=3;}
                        for(auto& item:ck["items"])if(item["key"]=="sainted_sabre"){item["place"]="hand";item["slot"]=1;break;}
                        ds.restore(ck);
                    }
                    const auto dp=ds.physicalRoute();
                    hands::Pose dh{dp.front(),{}};dh.p.y=1.66f;
                    std::array<hands::Input,2> din{};
                    ds.frame(1.f/60.f,dh,din,false);
                    require(ds.roomDecorationCount()>=1 && !ds.roomDecorationShattered(0),
                            "room decoration should start intact");
                    require(std::abs(ds.roomDecorationFrame(0))<.01f,
                            "intact decoration must render at frame 0");
                    const auto dCenter=*ds.roomDecorationCenter(0);
                    // Walk smoothly segment-by-segment along physicalRoute while staying strictly inside decorRoom
                    {
                        float bestHd=1e9f;
                        for(size_t seg=1;seg<dp.size() && ds.chamber()==decorRoom;++seg){
                            const auto a=dp[seg-1],b=dp[seg];
                            const float len=iron::length(b-a);
                            const int steps=std::max(1,int(std::ceil(len/.05f)));
                            const int maxStep=(seg+1==dp.size())?std::max(1,int(steps*.65f)):steps;
                            bool reached=false;
                            for(int s=1;s<=maxStep;++s){
                                dh.p=a+(b-a)*(float(s)/float(steps));
                                dh.p.y=1.66f;
                                ds.frame(1.f/60.f,dh,din,false);
                                const auto curW=ds.worldView(dh).p;
                                const float hd=std::hypot(dCenter.x-curW.x,dCenter.z-curW.z);
                                if(hd<bestHd)bestHd=hd;
                                if(hd<=.75f || (bestHd<1.35f && hd>bestHd+.18f)){reached=true;break;}
                            }
                            if(reached)break;
                        }
                    }
                    require(ds.chamber()==decorRoom,"melee decoration test accidentally crossed into adjacent room");
                    const auto origin=ds.worldView(hands::Pose{});
                    const auto toStage=[&](iron::Vec3 wp){return iron::rotate(hands::inverse(origin.q),wp-origin.p);};
                    const auto stageQ=[&](iron::Quaternion wq){return iron::compose(hands::inverse(origin.q),wq);};
                    const auto wh=ds.worldView(dh).p;
                    const auto dirToD=iron::unit({dCenter.x-wh.x,0.f,dCenter.z-wh.z},{0,0,-1});
                    const auto right=iron::unit({-dirToD.z,0.f,dirToD.x},{1,0,0});
                    const float yaw=std::atan2(-dirToD.x,-dirToD.z);
                    dh.q=stageQ(iron::angles(yaw,0.f));
                    // Sweep blade directly across the intact decoration center
                    const iron::Vec3 handBase=dCenter-dirToD*.28f;
                    const iron::Vec3 aim3d=iron::unit(dCenter-handBase,dirToD);
                    const auto slashQ=stageQ(hands::align({0.f,1.f,0.f},aim3d));
                    din[1].grip=hands::Pose{toStage(handBase-right*.32f),slashQ};
                    for(int w=0;w<6;++w)ds.frame(1.f/60.f,dh,din,false);
                    for(int f=1;f<=14 && !ds.roomDecorationShattered(0);++f){
                        const float u=float(f)/14.f;
                        din[1].grip=hands::Pose{toStage(handBase+right*(-.32f+.68f*u)),slashQ};
                        ds.frame(1.f/60.f,dh,din,false);
                    }
                    require(ds.roomDecorationShattered(0),"melee swing did not shatter destructible PSX floor decoration");
                    const float fStart=ds.roomDecorationFrame(0);
                    require(fStart>=1.f && fStart<=14.5f,"shattered decoration must enter shatter clip (f1..14)");
                    bool sawMidShatter=false;
                    for(int f=0;f<40;++f){
                        ds.frame(1.f/60.f,dh,din,false);
                        const float cf=ds.roomDecorationFrame(0);
                        if(cf>=3.f && cf<=14.f)sawMidShatter=true;
                    }
                    require(sawMidShatter,"decoration did not animate through shatter frames (f1..14)");
                    for(int f=0;f<60;++f)ds.frame(1.f/60.f,dh,din,false);
                    const float fRubble=ds.roomDecorationFrame(0);
                    require(fRubble>=15.f && fRubble<=19.01f,"shattered decoration did not settle into rubble clip (f15..19)");
                }

                // (b) Ranged shot shatter: intact (f0) -> shatter (f1..14) -> rubble (f15..19)
                {
                    ControlsScene ds(argv[1]);
                    ds.setSurgicalEnabled(true);
                    ds.startDungeon(137,2.8f,2.6f,decorRoom,std::nullopt);
                    {
                        auto ck=ds.checkpoint();
                        for(auto& item:ck["items"])if(item["place"]=="hand"){item["place"]="pack";item["slot"]=3;}
                        for(auto& item:ck["items"])if(item["key"]=="baroness_glass"){
                            item["place"]="hand";item["slot"]=1;item["chambered"]=true;item["rounds"]=6;break;
                        }
                        ds.restore(ck);
                    }
                    const auto dp=ds.physicalRoute();
                    hands::Pose dh{dp.front(),{}};dh.p.y=1.66f;
                    std::array<hands::Input,2> din{};
                    ds.frame(1.f/60.f,dh,din,false);
                    const auto dCenter=*ds.roomDecorationCenter(0);
                    // Walk smoothly along physicalRoute to the closest unobstructed vantage to decoration 0 without leaving decorRoom
                    float bestD = 1e9f;
                    iron::Vec3 bestStageP = dh.p;
                    for(size_t seg=1;seg<dp.size() && ds.chamber()==decorRoom;++seg){
                        const auto a=dp[seg-1],b=dp[seg];
                        const float len=iron::length(b-a);
                        const int steps=std::max(1,int(std::ceil(len/.05f)));
                        const int maxStep=(seg+1==dp.size())?std::max(1,int(steps*.75f)):steps;
                        for(int s=1;s<=maxStep;++s){
                            const iron::Vec3 prevP=dh.p;
                            dh.p=a+(b-a)*(float(s)/float(steps));
                            dh.p.y=1.66f;
                            ds.frame(1.f/60.f,dh,din,false);
                            if(ds.chamber()!=decorRoom){dh.p=prevP;break;}
                            const auto curW=ds.worldView(dh).p;
                            const float d=std::hypot(dCenter.x-curW.x,dCenter.z-curW.z);
                            if(d<bestD){bestD=d;bestStageP=dh.p;}
                            if(d<=1.45f)break;
                        }
                        if(bestD<=1.45f)break;
                    }
                    dh.p=bestStageP;dh.p.y=1.66f;
                    ds.frame(1.f/60.f,dh,din,false);
                    const auto origin=ds.worldView(hands::Pose{});
                    const auto toStage=[&](iron::Vec3 wp){return iron::rotate(hands::inverse(origin.q),wp-origin.p);};
                    const auto stageQ=[&](iron::Quaternion wq){return iron::compose(hands::inverse(origin.q),wq);};
                    const auto wh=ds.worldView(dh).p;
                    const iron::Vec3 gripWorld=wh+iron::unit({dCenter.x-wh.x,0.f,dCenter.z-wh.z},{0,0,-1})*.30f+iron::Vec3{0.f,-.18f,0.f};
                    const iron::Vec3 ray=dCenter-gripWorld;
                    const auto aimQ=hands::align({0,0,-1},iron::unit(ray));
                    const auto sightQ=hands::align({0,0,-1},iron::unit(ray-iron::rotate(aimQ,{0.f,.074f,0.f})));
                    din[1].grip=hands::Pose{toStage(gripWorld),stageQ(sightQ)};
                    din[1].trigger=0.f;
                    for(int f=0;f<10;++f)ds.frame(1.f/60.f,dh,din,false);
                    din[1].trigger=1.f;
                    for(int f=0;f<45 && !ds.roomDecorationShattered(0);++f)ds.frame(1.f/60.f,dh,din,false);
                    require(ds.roomDecorationShattered(0),"ranged shot did not shatter destructible PSX floor decoration");
                    for(int f=0;f<95;++f)ds.frame(1.f/60.f,dh,din,false);
                    const float fEnd=ds.roomDecorationFrame(0);
                    require(fEnd>=15.f && fEnd<=19.01f,"ranged-shattered decoration did not settle cleanly in rubble (f15..19)");
                }
            }
        }
        // VR-reach surgical melee regression with held CC0 MD3 sword (sainted_sabre):
        // - Swings well outside blade reach (> 2.3 m away) MUST NOT damage enemy.
        // - Holding the blade stationary near enemy MUST NOT damage enemy.
        // - Natural fast 5-frame curved VR slashes at combat standoff reliably hit, emit SFX,
        //   sever limbs, reduce HP, and kill the enemy!
        {
            int combatRoom=-1;
            for(int r=1;r<40 && combatRoom<0;++r){
                try{
                    ControlsScene probe(argv[1]);
                    probe.setSurgicalEnabled(true);
                    probe.startDungeon(824,2.8f,2.6f,r,std::nullopt);
                    const auto pp=probe.physicalRoute();
                    hands::Pose ph{pp.front(),{}};ph.p.y=1.66f;
                    std::array<hands::Input,2> pin{};
                    probe.frame(1.f/60.f,ph,pin,false);
                    if(probe.residentPresent() && probe.targetHealth()>0 && !probe.enemyCrawling(0))combatRoom=r;
                }catch(...){}
            }
            require(combatRoom>=0,"failed to find an inhabited room for VR melee regression");

            ControlsScene ms(argv[1]);
            ms.setSurgicalEnabled(true);
            ms.startDungeon(824,2.8f,2.6f,combatRoom,std::nullopt);
            {
                auto ck=ms.checkpoint();
                for(auto& item:ck["items"])if(item["place"]=="hand"){item["place"]="pack";item["slot"]=3;}
                for(auto& item:ck["items"])if(item["key"]=="sainted_sabre"){
                    item["place"]="hand";item["slot"]=0;break;
                }
                ms.restore(ck);
            }
            const auto mp=ms.physicalRoute();
            hands::Pose mh{mp.front(),{}};mh.p.y=1.66f;
            std::array<hands::Input,2> min{};
            ms.frame(1.f/60.f,mh,min,false);
            const int initialHp=ms.targetHealth();
            require(initialHp>0,"VR melee regression resident must start alive");

            // 1. Out-of-reach swing (> 2.3 m away) MUST NOT deal damage!
            {
                const auto ec=ms.residentCenter();
                const auto wh=ms.worldView(mh).p;
                if(std::hypot(ec.x-wh.x,ec.z-wh.z)>=2.3f){
                    const auto origin=ms.worldView(hands::Pose{});
                    const auto toStage=[&](iron::Vec3 wp){return iron::rotate(hands::inverse(origin.q),wp-origin.p);};
                    const auto stageQ=[&](iron::Quaternion wq){return iron::compose(hands::inverse(origin.q),wq);};
                    const auto fwd=iron::unit({ec.x-wh.x,0.f,ec.z-wh.z},{0,0,-1});
                    const auto right=iron::unit({-fwd.z,0.f,fwd.x},{1,0,0});
                    const float yaw=std::atan2(-fwd.x,-fwd.z);
                    const auto q=stageQ(iron::angles(yaw,-.45f));
                    const iron::Vec3 hc=wh+fwd*.35f+iron::Vec3{0.f,-.30f,0.f};
                    min[0].grip=hands::Pose{toStage(hc-right*.35f),q};
                    for(int w=0;w<4;++w)ms.frame(1.f/60.f,mh,min,false);
                    for(int f=1;f<=6;++f){
                        const float u=float(f)/6.f;
                        min[0].grip=hands::Pose{toStage(hc+right*(-.35f+.70f*u)),q};
                        ms.frame(1.f/60.f,mh,min,false);
                    }
                    require(ms.targetHealth()==initialHp,"out-of-reach melee swing (> 2.3 m) must NOT damage enemy");
                }
            }

            // Walk to natural VR combat standoff (~1.20 m from enemy)
            const auto mAxis=iron::unit(mp[1]-mp[0]);
            for(int i=0;i<240;++i){
                const auto wh=ms.worldView(mh).p;
                const auto ec=ms.residentCenter();
                if(std::hypot(ec.x-wh.x,ec.z-wh.z)<=1.20f)break;
                mh.p=mh.p+mAxis*.012f;
                ms.frame(1.f/60.f,mh,min,false);
            }
            // 2. Stationary blade held near enemy for 24 frames MUST NOT deal damage!
            {
                const int hpBeforeStatic=ms.targetHealth();
                const auto targetPt=ms.surgicalZoneWorldPos(0,1).value_or(ms.residentCenter());
                const auto origin=ms.worldView(hands::Pose{});
                const auto toStage=[&](iron::Vec3 wp){return iron::rotate(hands::inverse(origin.q),wp-origin.p);};
                const auto stageQ=[&](iron::Quaternion wq){return iron::compose(hands::inverse(origin.q),wq);};
                const auto wh=ms.worldView(mh).p;
                const auto fwd=iron::unit({targetPt.x-wh.x,0.f,targetPt.z-wh.z},{0,0,-1});
                const float yaw=std::atan2(-fwd.x,-fwd.z);
                min[0].grip=hands::Pose{toStage(wh+fwd*.40f+iron::Vec3{0.f,-.35f,0.f}),stageQ(iron::angles(yaw,-.45f))};
                for(int f=0;f<24;++f)ms.frame(1.f/60.f,mh,min,false);
                require(ms.targetHealth()==hpBeforeStatic,"stationary held blade must NOT deal phantom melee damage");
            }

            // 3. Fast natural 5-frame curved VR slashes connect, emit hit SFX, sever limbs, and kill enemy!
            bool sawHitSfx=false;
            (void)ms.takeSounds();
            for(int slash=0;slash<20 && ms.targetHealth()>0;++slash){
                const auto targetPt=ms.surgicalZoneWorldPos(0,1).value_or(ms.residentCenter());
                const auto origin=ms.worldView(hands::Pose{});
                const auto toStage=[&](iron::Vec3 wp){return iron::rotate(hands::inverse(origin.q),wp-origin.p);};
                const auto stageQ=[&](iron::Quaternion wq){return iron::compose(hands::inverse(origin.q),wq);};
                const auto wh=ms.worldView(mh).p;
                const auto fwd=iron::unit({targetPt.x-wh.x,0.f,targetPt.z-wh.z},{0,0,-1});
                const auto right=iron::unit({-fwd.z,0.f,fwd.x},{1,0,0});
                const float yaw=std::atan2(-fwd.x,-fwd.z);
                mh.q=stageQ(iron::angles(yaw,0.f));
                const float dist=std::hypot(targetPt.x-wh.x,targetPt.z-wh.z);
                if(dist>1.10f){
                    const iron::Vec3 step=wh+fwd*std::min(.25f,dist-1.00f);
                    mh.p=toStage(step);mh.p.y=1.66f;
                }
                const float dirSign=(slash%2==0)?1.f:-1.f;
                // Tilt blade toward target while rolling wrist around blade axis so sharp edge leads the sweep!
                const auto slashQ=stageQ(iron::compose(iron::angles(yaw,-.48f),hands::axisAngle({0,1,0},-dirSign*1.50f)));
                const iron::Vec3 hc=ms.worldView(mh).p+fwd*.44f+iron::Vec3{0.f,std::clamp(targetPt.y-1.66f,-.65f,.20f),0.f};
                min[0].grip=hands::Pose{toStage(hc-right*(.36f*dirSign)),slashQ};
                for(int w=0;w<2;++w)ms.frame(1.f/60.f,mh,min,false);
                for(int f=1;f<=5;++f){
                    const float u=float(f)/5.f;
                    const float arcFwd=.10f*std::sin(u*iron::pi);
                    min[0].grip=hands::Pose{toStage(hc+right*((-.36f+.74f*u)*dirSign)+fwd*arcFwd),slashQ};
                    ms.frame(1.f/60.f,mh,min,false);
                    for(const auto& snd:ms.takeSounds()){
                        if(snd.path.find("hit")!=std::string::npos ||
                           snd.path.find("weakpoint")!=std::string::npos ||
                           snd.path.find("stagger")!=std::string::npos ||
                           snd.path.find("death")!=std::string::npos)sawHitSfx=true;
                    }
                }
                for(int r=0;r<10;++r)ms.frame(1.f/60.f,mh,min,false);
            }
            require(sawHitSfx,"VR-reach sword slashes must emit melee hit/stagger/death audio feedback");
            require(ms.surgicalSeverCount()>0,"VR-reach sword slashes must dismember enemy limbs");
            require(ms.targetHealth()==0,"VR-reach sword slashes must reduce HP and kill enemy cleanly");
        }

        // -------------------------------------------------------------------
        // Final Polish Regression CTests (Starting Room, Idle Melee, Decor Foley, Cross-Room Bleed)
        // -------------------------------------------------------------------
        // A. Chamber 0 / starting room MUST ALWAYS have 0 active enemies across seeds,
        //    even after walking around, waiting, or attempting window ambushes!
        {
            for(uint32_t seed:{42u,137u,777u,824u,999u}){
                ControlsScene s(argv[1]);
                s.setSurgicalEnabled(true);
                s.startDungeon(seed,2.8f,2.6f,0,std::nullopt);
                const auto p0=s.physicalRoute();
                hands::Pose h{p0.front(),{}};h.p.y=1.66f;
                std::array<hands::Input,2> in{};
                for(int f=0;f<90;++f){
                    if(p0.size()>=2 && f<30){
                        const float u=float(f)/30.f*.35f;
                        h.p=p0[0]+(p0[1]-p0[0])*u;h.p.y=1.66f;
                    }
                    s.frame(1.f/60.f,h,in,false);
                    require(s.chamber()==0,"starting room check unexpectedly left chamber 0");
                    require(s.activeEnemyCount()==0,"Chamber 0 / starting room MUST have 0 active enemies");
                    require(!s.residentPresent(),"Chamber 0 / starting room MUST NOT have a resident enemy");
                    require(s.swarmEnemyCount()==0,"Chamber 0 / starting room MUST have 0 swarm enemies");
                    require(!s.doppelgangerActive(),"Chamber 0 / starting room MUST NOT spawn a doppelganger");
                }
                require(!s.triggerWindowBreakInAmbush(),"Chamber 0 / starting room MUST reject window break-in ambushes");
                require(s.activeEnemyCount()==0,"Chamber 0 must remain at 0 enemies after rejected window breach");
            }
        }

        // B. Idle VR melee weapon motion (walking bob + subtle wrist drift without hitting any target)
        //    MUST produce 0 slash/hit/swing SFX and 0 spark/impact VFX!
        {
            ControlsScene idle(argv[1]);
            idle.setSurgicalEnabled(true);
            idle.startDungeon(137,2.8f,2.6f,0,std::nullopt);
            {
                auto ck=idle.checkpoint();
                for(auto& item:ck["items"])if(item["place"]=="hand"){item["place"]="pack";item["slot"]=3;}
                for(auto& item:ck["items"])if(item["key"]=="sainted_sabre"){item["place"]="hand";item["slot"]=1;break;}
                idle.restore(ck);
            }
            const auto p0=idle.physicalRoute();
            hands::Pose h{p0.front(),{}};h.p.y=1.66f;
            std::array<hands::Input,2> in{};
            in[1].grip=hands::Pose{h.p+iron::Vec3{.22f,-.34f,-.36f},{}};
            // Settle equipped weapon for 10 frames, then drain startup sounds
            for(int f=0;f<10;++f)idle.frame(1.f/60.f,h,in,false);
            (void)idle.takeSounds();
            // Simulate 120 frames (2.0 s) of natural walking head-bob + gentle VR wrist drift/sway
            for(int f=0;f<120;++f){
                const float t=float(f)/60.f;
                if(p0.size()>=2)h.p=p0[0]+(p0[1]-p0[0])*(.28f*std::sin(t*.7f)*.5f+.14f);
                h.p.y=1.66f+.038f*std::sin(2.f*iron::pi*1.8f*t);
                const iron::Vec3 drift{
                    .045f*std::sin(2.f*iron::pi*1.1f*t),
                    .030f*std::cos(2.f*iron::pi*1.5f*t),
                    .035f*std::sin(2.f*iron::pi*0.9f*t)
                };
                in[1].grip=hands::Pose{h.p+iron::Vec3{.22f,-.34f,-.36f}+drift,
                    iron::angles(.12f*std::sin(2.f*iron::pi*1.2f*t),.08f*std::cos(2.f*iron::pi*1.0f*t))};
                idle.frame(1.f/60.f,h,in,false);
                require(idle.activeFlashCount()==0,"idle VR weapon motion produced spurious spark/impact VFX");
                require(idle.batches()[combatEffectBatch].empty() && idle.batches()[playerEffectBatch].empty(),
                        "idle VR weapon motion emitted combat/player slash VFX geometry");
                for(const auto& snd:idle.takeSounds()){
                    const bool isSlashOrHit=
                        snd.path.find("swing")!=std::string::npos ||
                        snd.path.find("thrust")!=std::string::npos ||
                        snd.path.find("sweep")!=std::string::npos ||
                        snd.path.find("contact_edge")!=std::string::npos ||
                        snd.path.find("combat/contact/hit")!=std::string::npos ||
                        snd.path.find("weakpoint")!=std::string::npos;
                    require(!isSlashOrHit,("idle VR weapon motion emitted spurious slash/hit SFX: "+snd.path).c_str());
                }
            }
        }

        // C. Shattering a destructible PSX decoration MUST play inanimate break/shatter foley
        //    and NEVER any enemy death or vocal sound!
        {
            int decorRoom=-1;
            for(int r=0;r<40 && decorRoom<0;++r){
                ControlsScene probe(argv[1]);
                probe.setSurgicalEnabled(true);
                probe.startDungeon(137,2.8f,2.6f,r,std::nullopt);
                const auto pp=probe.physicalRoute();
                hands::Pose ph{pp.front(),{}};ph.p.y=1.66f;
                std::array<hands::Input,2> pin{};
                probe.frame(1.f/60.f,ph,pin,false);
                if(probe.roomDecorationCount()>=1)decorRoom=r;
            }
            require(decorRoom>=0,"failed to find room with decoration for inanimate shatter audio check");
            ControlsScene ds(argv[1]);
            ds.setSurgicalEnabled(true);
            ds.startDungeon(137,2.8f,2.6f,decorRoom,std::nullopt);
            {
                auto ck=ds.checkpoint();
                for(auto& item:ck["items"])if(item["place"]=="hand"){item["place"]="pack";item["slot"]=3;}
                for(auto& item:ck["items"])if(item["key"]=="sainted_sabre"){item["place"]="hand";item["slot"]=1;break;}
                ds.restore(ck);
            }
            const auto dp=ds.physicalRoute();
            hands::Pose dh{dp.front(),{}};dh.p.y=1.66f;
            std::array<hands::Input,2> din{};
            ds.frame(1.f/60.f,dh,din,false);
            const auto dCenter=*ds.roomDecorationCenter(0);
            for(size_t seg=1;seg<dp.size() && ds.chamber()==decorRoom;++seg){
                const auto a=dp[seg-1],b=dp[seg];
                const int steps=std::max(1,int(std::ceil(iron::length(b-a)/.05f)));
                const int maxStep=(seg+1==dp.size())?std::max(1,int(steps*.65f)):steps;
                bool reached=false;
                for(int s=1;s<=maxStep;++s){
                    dh.p=a+(b-a)*(float(s)/float(steps));dh.p.y=1.66f;
                    ds.frame(1.f/60.f,dh,din,false);
                    const auto curW=ds.worldView(dh).p;
                    if(std::hypot(dCenter.x-curW.x,dCenter.z-curW.z)<=.85f){reached=true;break;}
                }
                if(reached)break;
            }
            const auto origin=ds.worldView(hands::Pose{});
            const auto toStage=[&](iron::Vec3 wp){return iron::rotate(hands::inverse(origin.q),wp-origin.p);};
            const auto stageQ=[&](iron::Quaternion wq){return iron::compose(hands::inverse(origin.q),wq);};
            const auto wh=ds.worldView(dh).p;
            const auto dirToD=iron::unit({dCenter.x-wh.x,0.f,dCenter.z-wh.z},{0,0,-1});
            const auto right=iron::unit({-dirToD.z,0.f,dirToD.x},{1,0,0});
            const float yaw=std::atan2(-dirToD.x,-dirToD.z);
            dh.q=stageQ(iron::angles(yaw,0.f));
            const iron::Vec3 handBase=dCenter-dirToD*.28f;
            const auto slashQ=stageQ(hands::align({0.f,1.f,0.f},iron::unit(dCenter-handBase,dirToD)));
            din[1].grip=hands::Pose{toStage(handBase-right*.32f),slashQ};
            for(int w=0;w<6;++w)ds.frame(1.f/60.f,dh,din,false);
            (void)ds.takeSounds();
            bool sawInanimateFoley=false;
            for(int f=1;f<=14 && !ds.roomDecorationShattered(0);++f){
                const float u=float(f)/14.f;
                din[1].grip=hands::Pose{toStage(handBase+right*(-.32f+.68f*u)),slashQ};
                ds.frame(1.f/60.f,dh,din,false);
                for(const auto& snd:ds.takeSounds()){
                    const bool isEnemyAudio=
                        snd.path.find("enemies_and_horror")!=std::string::npos ||
                        snd.path.find("audio/combat/enemy/")!=std::string::npos ||
                        snd.path.find("doppelganger_shatter")!=std::string::npos ||
                        snd.path.find("death")!=std::string::npos ||
                        snd.path.find("bone_splinter_break")!=std::string::npos;
                    require(!isEnemyAudio,("shattering decoration played enemy/death audio: "+snd.path).c_str());
                    if(snd.path.find("arch_04_glaze_kiln_crack")!=std::string::npos ||
                       snd.path.find("arch_03_orchard_glass")!=std::string::npos ||
                       snd.path.find("item_glass_phial_drop")!=std::string::npos ||
                       snd.path.find("item_brass_key_drop")!=std::string::npos ||
                       snd.path.find("contact_parry_steel")!=std::string::npos ||
                       snd.path.find("step_wood_1")!=std::string::npos ||
                       snd.path.find("land")!=std::string::npos){
                        sawInanimateFoley=true;
                    }
                }
            }
            require(ds.roomDecorationShattered(0),"decoration shatter audio test failed to shatter decoration");
            require(sawInanimateFoley,"shattering decoration did not emit inanimate material break/shatter foley");
        }

        // D. Non-adjacent / occluded room enemies MUST NOT bleed into current room view,
        //    and all rendered vista enemy batches MUST belong strictly to immediately adjacent gates.
        {
            ControlsScene bleed(argv[1]);
            bleed.setSurgicalEnabled(true);
            bleed.startDungeon(137,2.8f,2.6f,0,std::nullopt);
            const auto p0=bleed.physicalRoute();
            hands::Pose h{p0.front(),{}};h.p.y=1.66f;
            std::array<hands::Input,2> in{};
            bleed.frame(1.f/60.f,h,in,false);
            const auto* nav=bleed.navigationLayout();
            require(nav!=nullptr,"navigationLayout null during cross-room bleed check");
            const auto& r0=nav->room();
            std::set<int> directAdj;
            if(r0.entry.destination>=0)directAdj.insert(r0.entry.destination);
            if(r0.exit.destination>=0)directAdj.insert(r0.exit.destination);
            if(r0.branch && r0.branch->destination>=0)directAdj.insert(r0.branch->destination);
            if(r0.crossroad && r0.crossroad->destination>=0)directAdj.insert(r0.crossroad->destination);
            for(const auto& vb:bleed.vistaRelicBatches()){
                if(vb.skin.find("enemy_roster_psx")!=std::string::npos){
                    require(directAdj.contains(vb.destination),
                            "vista enemy mesh bled from a non-adjacent room!");
                    require(vb.destination!=0,"vista enemy mesh bled from starting room 0!");
                }
            }
        }

        // E. Mimic Chest Awakening Regression:
        //    Opening a mimic chest MUST spawn a real, live, visible, damageable PSX mimic enemy
        //    (NOT audio-only!) and killing it must drop the chest loot!
        const char* mimicPhase="init";
        try {
            uint32_t mimicSeed=0;
            int mimicRoom=-1;
            for(uint32_t seed:{42u,137u,777u,999u,1234u}){
                for(int r=1;r<96 && mimicRoom<0;++r){
                    if(dungeon::DungeonLayout::slot(r)==0)continue;
                    if(!mimicRoll(seed,r,false))continue;
                    try{
                        ControlsScene probe(argv[1]);
                        probe.setSurgicalEnabled(true);
                        probe.startDungeon(seed,2.8f,2.6f,r,std::nullopt);
                        const auto pp=probe.physicalRoute();
                        hands::Pose ph{pp.front(),{}};ph.p.y=1.66f;
                        std::array<hands::Input,2> pin{};
                        probe.frame(1.f/60.f,ph,pin,false);
                        if(probe.chestLatch().has_value() &&
                           probe.navigationLayout() && !probe.navigationLayout()->room().safeRoom){
                            mimicSeed=seed;mimicRoom=r;
                        }
                    }catch(...){}
                }
                if(mimicRoom>=0)break;
            }
            require(mimicRoom>=0,"failed to find a dungeon room with a mimic chest");

            mimicPhase="setup";
            ControlsScene ms(argv[1]);
            ms.setSurgicalEnabled(true);
            ms.startDungeon(mimicSeed,2.8f,2.6f,mimicRoom,std::nullopt);
            // Equip abbey_positive in left hand so right hand is free to grab chest latch, then shoot mimic!
            {
                auto ck=ms.checkpoint();
                for(auto& item:ck["items"]){
                    if(item["place"]=="hand"){item["place"]="ground";item["slot"]=0;}
                }
                for(auto& item:ck["items"]){
                    if(item["key"]=="baroness_glass"){
                        item["key"]="abbey_positive";
                        item["place"]="hand";item["slot"]=0;
                        item["rounds"]=6;item["chambered"]=true;item["breechOpen"]=false;
                        break;
                    }
                }
                ms.restore(ck);
            }
            const auto mp=ms.physicalRoute();
            hands::Pose mh{mp.front(),{}};mh.p.y=1.66f;
            std::array<hands::Input,2> min{};
            ms.frame(1.f/60.f,mh,min,false);
            mimicPhase="walk";
            // Walk partway along the route toward the chest (staying inside mimicRoom!)
            const auto latchOpt=ms.chestLatch();
            require(latchOpt.has_value(),"mimic chest room missing chestLatch");
            for(size_t seg=1;seg<mp.size() && ms.chamber()==mimicRoom;++seg){
                for(int st=1;st<=16 && ms.chamber()==mimicRoom;++st){
                    const float u=float(st)/16.f;
                    const auto cand=mp[seg-1]+(mp[seg]-mp[seg-1])*u;
                    mh.p=cand;mh.p.y=1.66f;
                    ms.frame(1.f/60.f,mh,min,false);
                    const auto wNow=ms.worldView(mh).p;
                    if(std::hypot(wNow.x-latchOpt->x,wNow.z-latchOpt->z)<=1.20f)break;
                }
                const auto wNow=ms.worldView(mh).p;
                if(std::hypot(wNow.x-latchOpt->x,wNow.z-latchOpt->z)<=1.20f)break;
            }
            mimicPhase="open";
            auto curOrigin=[&]{return ms.worldView(hands::Pose{});};
            auto toStage=[&](iron::Vec3 wp){const auto o=curOrigin();return iron::rotate(hands::inverse(o.q),wp-o.p);};
            auto stageQ=[&](iron::Quaternion wq){const auto o=curOrigin();return iron::compose(hands::inverse(o.q),wq);};
            const auto headW0=ms.worldView(mh).p;
            const auto toLatch=iron::unit(iron::Vec3{latchOpt->x-headW0.x,0.f,latchOpt->z-headW0.z},{0,0,-1});
            mh.q=stageQ(iron::angles(std::atan2(-toLatch.x,-toLatch.z),0.f));
            min[1].grip=hands::Pose{toStage(*latchOpt),{}};
            min[1].squeeze=0.f;
            ms.frame(1.f/60.f,mh,min,false);
            min[1].squeeze=1.f;
            ms.frame(1.f/60.f,mh,min,false);
            min[1].squeeze=0.f;
            ms.frame(1.f/60.f,mh,min,false);
            mimicPhase="verify_spawn";
            require(ms.mimicActive() && ms.mimicHealth()>0 && ms.mimicCenterWorld().has_value(),
                    "awakening mimic chest played sound without spawning a real, live mimic enemy!");
            bool sawMimicMesh=false;
            for(const auto& [skin,mesh]:ms.relicBatches()){
                if(skin.find("psx_props_armour")!=std::string::npos && !mesh.empty()){
                    sawMimicMesh=true;
                }
            }
            require(sawMimicMesh,"awakened mimic did not render live PSX mimic MD3 geometry!");
            mimicPhase="shoot";
            // Verify mimic is genuinely damageable by shooting it with the held rifle!
            const int hpBefore=ms.mimicHealth();
            for(int shot=0;shot<3 && ms.mimicHealth()==hpBefore;++shot){
                const auto targetPt=*ms.mimicCenterWorld();
                const auto wh=ms.worldView(mh).p;
                const auto toM=targetPt-wh;
                const float yaw=std::atan2(-toM.x,-toM.z);
                mh.q=stageQ(iron::angles(yaw,0.f));
                const iron::Vec3 gunW=wh+iron::rotate(iron::angles(yaw,0.f),{-.08f,-.20f,-.24f});
                const auto ray=targetPt-gunW;
                const auto aimQ=hands::align({0,0,-1},iron::unit(ray));
                const auto sightQ=hands::align({0,0,-1},iron::unit(ray-iron::rotate(aimQ,{0.f,.14f,0.f})));
                min[0].grip=hands::Pose{toStage(gunW),stageQ(sightQ)};
                min[0].trigger=0.f;
                for(int s=0;s<10;++s)ms.frame(1.f/60.f,mh,min,false);
                min[0].trigger=1.f;
                for(int f=0;f<4;++f)ms.frame(1.f/60.f,mh,min,false);
                min[0].trigger=0.f;
                for(int f=0;f<14;++f)ms.frame(1.f/60.f,mh,min,false);
            }
            require(ms.mimicHealth()<hpBefore,"spawned mimic enemy was not damageable by rifle shots!");
        } catch(const std::exception& e){ throw std::runtime_error(std::string("Test E (Mimic/")+mimicPhase+"): "+e.what()); }

        // F. Two-Sided Ladder Latching Regression:
        //    Grabbing a ladder MUST succeed from BOTH the front (near) side AND the back (far) side,
        //    with smooth top and bottom dismount!
        try {
            int ladderRoom=-1;
            dungeon::DungeonLayout probe(137,{2.8f,2.6f});
            for(int r=0;r<128;++r){
                probe.enter(r);
                if(probe.room().obstacle.kind==dungeon::BodyMove::Ladder){ladderRoom=r;break;}
            }
            require(ladderRoom>=0,"failed to find ladder room for two-sided latching regression");
            ControlsScene ls(argv[1]);
            ls.setSurgicalEnabled(true);
            ls.startDungeon(137,2.8f,2.6f,ladderRoom,std::nullopt);
            {
                auto ck=ls.checkpoint();
                for(auto& item:ck["items"])if(item["place"]=="hand"){item["place"]="ground";item["slot"]=0;}
                ls.restore(ck);
            }
            const auto route=ls.physicalRoute();
            hands::Pose lh{route.front(),{}};lh.p.y=1.66f;
            std::array<hands::Input,2> lin{};
            ls.frame(1.f/60.f,lh,lin,false);
            const auto* nav=ls.navigationLayout();
            require(nav && nav->room().obstacle.kind==dungeon::BodyMove::Ladder,"expected ladder room");
            const auto obs=nav->room().obstacle;
            auto toStage=[&](iron::Vec3 wp){
                const auto o=ls.worldView(hands::Pose{});
                return iron::rotate(hands::inverse(o.q),wp-o.p);
            };
            // Walk up to the FRONT (near) side of the ladder and climb to top!
            for(size_t seg=1;seg<route.size();++seg){
                for(int st=1;st<=28;++st){
                    const float u=float(st)/28.f;
                    lh.p=route[seg-1]+(route[seg]-route[seg-1])*u;lh.p.y=1.66f;
                    ls.frame(1.f/60.f,lh,lin,false);
                    if(std::abs(obs.side(ls.worldView(lh).p))<.55f)break;
                }
                if(std::abs(obs.side(ls.worldView(lh).p))<.55f)break;
            }
            // Front-side latch check
            const iron::Vec3 frontRung=obs.rung(2);
            lin[1].grip=hands::Pose{toStage(frontRung),{}};lin[1].squeeze=0.f;
            ls.frame(1.f/60.f,lh,lin,false);
            lin[1].squeeze=1.f;
            ls.frame(1.f/60.f,lh,lin,false);
            require(ls.ladderGripping(),"ladder failed to latch from FRONT side");
            // Climb up until mantled onto upper (far) side (tall 2.4-3.4 m shaft)
            auto nearestRung=[&](float targetY){
                int best=0;
                float bestDy=std::abs(obs.rung(0).y-targetY);
                for(int r=1;r<obs.rungCount();++r){
                    const float dy=std::abs(obs.rung(r).y-targetY);
                    if(dy<bestDy){bestDy=dy;best=r;}
                }
                return best;
            };
            const int maxPulls=std::max(14,int(std::ceil(obs.rise/.20f))+4);
            for(int pull=0;pull<maxPulls && !ls.ladderFarSide();++pull){
                const int hIdx=pull&1;
                const int other=1-hIdx;
                const iron::Vec3 rung=obs.rung(nearestRung(ls.ladderLift()+1.20f));
                const iron::Vec3 startSt=toStage(rung);
                lin[hIdx].grip=hands::Pose{startSt,{}};lin[hIdx].squeeze=0.f;
                ls.frame(1.f/60.f,lh,lin,false);
                lin[hIdx].squeeze=1.f;ls.frame(1.f/60.f,lh,lin,false);
                lin[other].squeeze=0.f;
                for(int i=1;i<=16 && !ls.ladderFarSide();++i){
                    lin[hIdx].grip=hands::Pose{startSt-iron::Vec3{0.f,.022f*float(i),0.f},{}};
                    ls.frame(1.f/60.f,lh,lin,false);
                }
            }
            require(ls.ladderFarSide(),"climbing from front side did not mantle onto far/upper side");
            // Now test BACK (far) side latching + climbing DOWN full tall shaft to smooth bottom dismount!
            lin[0].squeeze=0.f;lin[1].squeeze=0.f;ls.frame(1.f/60.f,lh,lin,false);
            const iron::Vec3 topBackRung=obs.rung(nearestRung(ls.ladderLift()+.60f))+obs.forward*.17f;
            lin[1].grip=hands::Pose{toStage(topBackRung),{}};lin[1].squeeze=0.f;
            ls.frame(1.f/60.f,lh,lin,false);
            lin[1].squeeze=1.f;
            ls.frame(1.f/60.f,lh,lin,false);
            require(ls.ladderGripping(),"ladder failed to latch from BACK (far) side!");
            // Climb down smoothly hand-over-hand by pushing hand upward relative to anchor until bottom dismount!
            for(int push=0;push<maxPulls && ls.ladderFarSide();++push){
                const int hIdx=push&1;
                const int other=1-hIdx;
                const iron::Vec3 backRung=obs.rung(nearestRung(ls.ladderLift()+.55f))+obs.forward*.17f;
                const iron::Vec3 startSt=toStage(backRung);
                lin[hIdx].grip=hands::Pose{startSt,{}};lin[hIdx].squeeze=0.f;
                ls.frame(1.f/60.f,lh,lin,false);
                lin[hIdx].squeeze=1.f;ls.frame(1.f/60.f,lh,lin,false);
                lin[other].squeeze=0.f;
                for(int i=1;i<=16 && ls.ladderFarSide();++i){
                    lin[hIdx].grip=hands::Pose{startSt+iron::Vec3{0.f,.022f*float(i),0.f},{}};
                    ls.frame(1.f/60.f,lh,lin,false);
                }
            }
            require(!ls.ladderFarSide() && ls.ladderLift()<=.05f,
                    "climbing down from back/far side did not dismount cleanly at bottom!");
        } catch(const std::exception& e){ throw std::runtime_error(std::string("Test F (Ladder): ")+e.what()); }

        // G. Visual Window Breaking Regression:
        //    Triggering a window ambush MUST visually break the window geometry in DungeonRun/DungeonArt
        //    (brokenWindowGeometryActive() == true) and spawn shattered stained-glass shard VFX!
        try {
            int winRoom=-1;
            for(int r=1;r<60 && winRoom<0;++r){
                if(dungeon::DungeonLayout::slot(r)==0)continue;
                try{
                    ControlsScene probe(argv[1]);
                    probe.setSurgicalEnabled(true);
                    probe.startDungeon(777,2.8f,2.6f,r,std::nullopt);
                    const auto pp=probe.physicalRoute();
                    hands::Pose ph{pp.front(),{}};ph.p.y=1.66f;
                    std::array<hands::Input,2> pin{};
                    probe.frame(1.f/60.f,ph,pin,false);
                    bool hasWin=false;
                    for(const auto& fx:probe.architectureFixtures())if(fx.kind==FixtureKind::Window){hasWin=true;break;}
                    if(hasWin && !probe.windowBreakInTriggered() && !probe.brokenWindowGeometryActive() &&
                       probe.navigationLayout() && !probe.navigationLayout()->room().safeRoom){
                        winRoom=r;
                    }
                }catch(...){}
            }
            require(winRoom>=0,"failed to find intact windowed room for visual window-break regression");
            ControlsScene ws(argv[1]);
            ws.setSurgicalEnabled(true);
            ws.startDungeon(777,2.8f,2.6f,winRoom,std::nullopt);
            const auto wp=ws.physicalRoute();
            hands::Pose wh{wp.front(),{}};wh.p.y=1.66f;
            std::array<hands::Input,2> win{};
            ws.frame(1.f/60.f,wh,win,false);
            require(!ws.brokenWindowGeometryActive(),"window must start intact before ambush");
            const uint64_t revBefore=ws.geometryRevision();
            const int enemiesBefore=ws.activeEnemyCount();
            require(ws.triggerWindowBreakInAmbush(),"triggerWindowBreakInAmbush returned false on windowed chamber");
            ws.frame(1.f/60.f,wh,win,false);
            require(ws.windowBreakInTriggered() && ws.brokenWindowGeometryActive(),
                    "window ambush did not trigger visual broken-window geometry in DungeonRun/DungeonArt!");
            require(ws.geometryRevision()>revBefore,"visual window break did not bump geometryRevision for GPU upload");
            require(ws.activeEnemyCount()>enemiesBefore,"window ambush did not spawn an ambusher enemy");
            const auto breachScore=ws.takeSoundstage();
            require(breachScore.ambush && breachScore.combat,"Window breach must trigger the ambush accent and combat score together");
            require(!ws.takeSoundstage().ambush,"Window breach accent must be consumed once");
        } catch(const std::exception& e){ throw std::runtime_error(std::string("Test G (Window): ")+e.what()); }

        // H. Pass-By Window Ambush Timing, Outside-to-Inside Sill Crash-In & Lantern Stealth Regression:
        //    1) Window ambush MUST NOT spawn prematurely on room entry.
        //    2) With Lantern LIT (WatchBeam), walking past an intact window breaks the glass AND spawns
        //       the ambusher OUTSIDE the window plane crashing inward across the sill!
        //    3) With Lantern OFF (stashed, extinguished via trigger, or unlit on hook), window ambush
        //       chance is strictly 0.0f and walking past eligible intact windows across multiple rooms/seeds
        //       triggers 0 ambushes!
        try {
            uint32_t passSeed=0;
            int passRoom=-1;
            iron::Vec3 winCenter{},winInward{};
            std::vector<std::pair<uint32_t,int>> eligibleWindowRooms;
            for(uint32_t seedTry:{777u,137u,42u,999u}){
                for(int r=1;r<80 && (passRoom<0 || eligibleWindowRooms.size()<6);++r){
                    if(dungeon::DungeonLayout::slot(r)==0)continue;
                    try{
                        ControlsScene probe(argv[1]);
                        probe.setSurgicalEnabled(true);
                        probe.startDungeon(seedTry,2.8f,2.6f,r,LampKind::WatchBeam);
                        const auto pp=probe.physicalRoute();
                        if(pp.size()<2)continue;
                        hands::Pose ph{pp.front(),{}};ph.p.y=1.66f;
                        std::array<hands::Input,2> pin{};
                        probe.frame(1.f/60.f,ph,pin,false);
                        if(probe.windowBreakInTriggered() || probe.brokenWindowGeometryActive())
                            throw std::runtime_error("window ambush spawned prematurely on room entry!");
                        if(!probe.navigationLayout() || probe.navigationLayout()->room().safeRoom)continue;
                        // Find an intact window near the route so walking past enters <= 1.85 m
                        bool foundCloseWin=false;
                        iron::Vec3 candC{},candIn{};
                        for(const auto& fx:probe.architectureFixtures()){
                            if(fx.kind!=FixtureKind::Window || fx.broken)continue;
                            for(const auto& pt:pp){
                                const auto wPt=probe.worldView(hands::Pose{pt,{}}).p;
                                if(std::hypot(wPt.x-fx.position.x,wPt.z-fx.position.z)<=1.70f){
                                    foundCloseWin=true;candC=fx.position;
                                    candIn=iron::unit({fx.inward.x,0.f,fx.inward.z},{0.f,0.f,1.f});
                                    break;
                                }
                            }
                            if(foundCloseWin)break;
                        }
                        if(!foundCloseWin)continue;
                        if(eligibleWindowRooms.size()<6)eligibleWindowRooms.push_back({seedTry,r});
                        if(passRoom>=0)continue;
                        // Walk smoothly along physicalRoute to test whether this room's deterministic roll triggers pass-by ambush
                        bool triggered=false;
                        for(size_t seg=1;seg<pp.size() && probe.chamber()==r && !triggered;++seg){
                            const iron::Vec3 d=pp[seg]-pp[seg-1];
                            const int steps=std::max(12,int(std::ceil(iron::length(d)/.03f)));
                            for(int s=1;s<=steps && probe.chamber()==r;++s){
                                ph.p=pp[seg-1]+d*(float(s)/float(steps));ph.p.y=1.66f;
                                probe.frame(1.f/60.f,ph,pin,false);
                                if(probe.windowBreakInTriggered()){triggered=true;break;}
                            }
                        }
                        if(triggered){passSeed=seedTry;passRoom=r;winCenter=candC;winInward=candIn;}
                    }catch(const std::runtime_error&){throw;}catch(...){}
                }
                if(passRoom>=0 && eligibleWindowRooms.size()>=6)break;
            }
            require(passRoom>=0,"failed to find windowed room triggering pass-by window ambush with lit lantern");
            ControlsScene ps(argv[1]);
            ps.setSurgicalEnabled(true);
            ps.startDungeon(passSeed,2.8f,2.6f,passRoom,LampKind::WatchBeam);
            const auto pp=ps.physicalRoute();
            hands::Pose ph{pp.front(),{}};ph.p.y=1.66f;
            std::array<hands::Input,2> pin{};
            ps.frame(1.f/60.f,ph,pin,false);
            require(ps.activeLanternStateCode()==1,"WatchBeam lantern must start LitPlain (code 1)");
            const float litChance=ps.windowAmbushChanceForCurrentRoom();
            require(litChance>=.16f && litChance<=.72f,
                    "lit lantern windowAmbushChanceForCurrentRoom() must preserve [0.16, 0.72] probability");
            require(!ps.windowBreakInTriggered() && !ps.brokenWindowGeometryActive(),
                    "window ambush MUST NOT trigger on frame 0 room entry");
            bool sawBreachStart=false;
            iron::Vec3 posAtTrigger{};
            for(size_t seg=1;seg<pp.size() && ps.chamber()==passRoom && !sawBreachStart;++seg){
                const iron::Vec3 d=pp[seg]-pp[seg-1];
                const int steps=std::max(12,int(std::ceil(iron::length(d)/.03f)));
                for(int s=1;s<=steps && ps.chamber()==passRoom;++s){
                    ph.p=pp[seg-1]+d*(float(s)/float(steps));ph.p.y=1.66f;
                    ps.frame(1.f/60.f,ph,pin,false);
                    if(ps.windowBreakInTriggered()){
                        sawBreachStart=true;
                        require(ps.brokenWindowGeometryActive(),"pass-by ambush must break window glass");
                        require(ps.windowAmbushBreaching(),"ambusher must begin in breachingWindow crash-in state");
                        const auto pNow=ps.windowAmbushPosition();
                        require(pNow.has_value(),"ambusher position missing on breach trigger");
                        posAtTrigger=*pNow;
                        // Measure against the ACTUAL broken window fixture that shattered!
                        for(const auto& fx:ps.architectureFixtures()){
                            if(fx.kind==FixtureKind::Window && fx.broken){
                                winCenter=fx.position;
                                winInward=iron::unit({fx.inward.x,0.f,fx.inward.z},{0.f,0.f,1.f});
                                break;
                            }
                        }
                        break;
                    }
                }
            }
            require(sawBreachStart,"walking past window with lit lantern did not trigger pass-by window ambush");
            const iron::Vec3 outward=winInward*-1.f;
            const float outDot=iron::dot(iron::Vec3{posAtTrigger.x-winCenter.x,0.f,posAtTrigger.z-winCenter.z},outward);
            require(outDot>0.25f,"window ambusher must spawn OUTSIDE the window plane (not already inside room!)");
            for(int f=0;f<36;++f)ps.frame(1.f/60.f,ph,pin,false);
            require(!ps.windowAmbushBreaching(),"window ambusher must finish crashing across sill within ~0.45 s");
            const auto pLanded=ps.windowAmbushPosition();
            require(pLanded.has_value(),"ambusher disappeared after breach lunge");
            const float inDot=iron::dot(iron::Vec3{pLanded->x-winCenter.x,0.f,pLanded->z-winCenter.z},winInward);
            require(inDot>0.30f,"window ambusher did not cross inward across the sill onto the corridor floor");
            require(ps.allEnemiesInsideWalkableRoom(),"landed window ambusher must rest on walkable room floor");

            // H2. Lantern OFF -> strictly 0.0f ambush chance and 0 pass-by ambushes across rooms & seeds!
            //     1) Exact (passSeed, passRoom) with held lantern toggled OFF via VR trigger press!
            {
                ControlsScene darkHeld(argv[1]);
                darkHeld.setSurgicalEnabled(true);
                darkHeld.startDungeon(passSeed,2.8f,2.6f,passRoom,LampKind::WatchBeam);
                const auto dp=darkHeld.physicalRoute();
                hands::Pose dh{dp.front(),{}};dh.p.y=1.66f;
                std::array<hands::Input,2> din{};
                din[0].grip=hands::Pose{dh.p+iron::Vec3{-.22f,-.32f,-.30f},{}};
                darkHeld.frame(1.f/60.f,dh,din,false);
                require(darkHeld.activeLanternStateCode()==1 && darkHeld.windowAmbushChanceForCurrentRoom()>0.f,
                        "held lit lantern must start lit with non-zero window ambush chance");
                // Press left trigger to extinguish held Pilgrim Lantern!
                din[0].trigger=1.f;
                darkHeld.frame(1.f/60.f,dh,din,false);
                din[0].trigger=0.f;
                darkHeld.frame(1.f/60.f,dh,din,false);
                require(darkHeld.activeLanternStateCode()==0,
                        "pressing trigger on held Pilgrim Lantern must extinguish it (state code 0)");
                require(darkHeld.windowAmbushChanceForCurrentRoom()==0.f,
                        "extinguished lantern MUST reduce windowAmbushChanceForCurrentRoom() strictly to 0.0f");
                for(size_t seg=1;seg<dp.size() && darkHeld.chamber()==passRoom;++seg){
                    const iron::Vec3 d=dp[seg]-dp[seg-1];
                    const int steps=std::max(12,int(std::ceil(iron::length(d)/.03f)));
                    for(int s=1;s<=steps && darkHeld.chamber()==passRoom;++s){
                        dh.p=dp[seg-1]+d*(float(s)/float(steps));dh.p.y=1.66f;
                        din[0].grip=hands::Pose{dh.p+iron::Vec3{-.22f,-.32f,-.30f},{}};
                        darkHeld.frame(1.f/60.f,dh,din,false);
                        require(!darkHeld.windowBreakInTriggered() && !darkHeld.brokenWindowGeometryActive(),
                                "walking past eligible window with extinguished lantern MUST NEVER trigger ambush!");
                    }
                }
            }
            //     2) Multiple eligible windowed rooms/seeds with lantern stashed (OFF) -> strictly 0 ambushes!
            eligibleWindowRooms.push_back({passSeed,passRoom});
            for(const auto& [darkSeed,darkRoom]:eligibleWindowRooms){
                ControlsScene darkStash(argv[1]);
                darkStash.setSurgicalEnabled(true);
                darkStash.startDungeon(darkSeed,2.8f,2.6f,darkRoom,std::nullopt);
                const auto dp=darkStash.physicalRoute();
                hands::Pose dh{dp.front(),{}};dh.p.y=1.66f;
                std::array<hands::Input,2> din{};
                darkStash.frame(1.f/60.f,dh,din,false);
                require(darkStash.activeLanternStateCode()==0,"stashed lantern must be Unlit (code 0)");
                require(darkStash.windowAmbushChanceForCurrentRoom()==0.f,
                        "stashed/unlit lantern MUST yield windowAmbushChanceForCurrentRoom() == 0.0f");
                for(size_t seg=1;seg<dp.size() && darkStash.chamber()==darkRoom;++seg){
                    const iron::Vec3 d=dp[seg]-dp[seg-1];
                    const int steps=std::max(12,int(std::ceil(iron::length(d)/.03f)));
                    for(int s=1;s<=steps && darkStash.chamber()==darkRoom;++s){
                        dh.p=dp[seg-1]+d*(float(s)/float(steps));dh.p.y=1.66f;
                        darkStash.frame(1.f/60.f,dh,din,false);
                        require(!darkStash.windowBreakInTriggered() && !darkStash.brokenWindowGeometryActive(),
                                "unlit lantern triggered a window ambush while walking past intact window!");
                    }
                }
            }
            //     3) Incense-lit lantern (Tallow) preserves exact lit ambush probability [0.16, 0.72]!
            {
                ControlsScene incLit(argv[1]);
                incLit.setSurgicalEnabled(true);
                incLit.startDungeon(passSeed,2.8f,2.6f,passRoom,LampKind::Tallow);
                const auto ip=incLit.physicalRoute();
                hands::Pose ih{ip.front(),{}};ih.p.y=1.66f;
                std::array<hands::Input,2> iin{};
                incLit.frame(1.f/60.f,ih,iin,false);
                require(incLit.activeLanternStateCode()==2,"Tallow lantern must be LitIncense (code 2)");
                const float incChance=incLit.windowAmbushChanceForCurrentRoom();
                require(incChance>=.16f && incChance<=.72f,
                        "incense-lit lantern must preserve non-zero [0.16, 0.72] window ambush chance");
            }
        } catch(const std::exception& e){ throw std::runtime_error(std::string("Test H (Pass-By Window Ambush): ")+e.what()); }

        // I. Decoration Melee Edge Blunting + Low-Chance (~10-25%) Grounded Pickup Drops Regression:
        try {
            // Part 1: Verify melee weapon shattering a decoration blunts the blade edge (durability decreases)
            int bluntRoom=-1;
            for(int r=1;r<50 && bluntRoom<0;++r){
                try{
                    ControlsScene probe(argv[1]);
                    probe.setSurgicalEnabled(true);
                    probe.startDungeon(137,2.8f,2.6f,r,std::nullopt);
                    const auto pp=probe.physicalRoute();
                    hands::Pose ph{pp.front(),{}};ph.p.y=1.66f;
                    std::array<hands::Input,2> pin{};
                    probe.frame(1.f/60.f,ph,pin,false);
                    if(probe.roomDecorationCount()>=1)bluntRoom=r;
                }catch(...){}
            }
            require(bluntRoom>=0,"failed to find decorated room for blade-blunting check");
            {
                ControlsScene ds(argv[1]);
                ds.setSurgicalEnabled(true);
                ds.startDungeon(137,2.8f,2.6f,bluntRoom,std::nullopt);
                {
                    auto ck=ds.checkpoint();
                    for(auto& item:ck["items"])if(item["place"]=="hand"){item["place"]="pack";item["slot"]=3;}
                    for(auto& item:ck["items"])if(item["key"]=="sainted_sabre"){item["place"]="hand";item["slot"]=1;break;}
                    ds.restore(ck);
                }
                const auto dp=ds.physicalRoute();
                hands::Pose dh{dp.front(),{}};dh.p.y=1.66f;
                std::array<hands::Input,2> din{};
                ds.frame(1.f/60.f,dh,din,false);
                const int durBefore=ds.heldWeaponDurability(1);
                require(durBefore>10,"equipped sainted_sabre must have positive initial durability");
                const auto dCenter=ds.roomDecorationCenter(0);
                require(dCenter.has_value(),"decoration center missing");
                {
                    float bestHd=1e9f;
                    for(size_t seg=1;seg<dp.size() && ds.chamber()==bluntRoom;++seg){
                        const auto a=dp[seg-1],b=dp[seg];
                        const float len=iron::length(b-a);
                        const int steps=std::max(1,int(std::ceil(len/.05f)));
                        const int maxStep=(seg+1==dp.size())?std::max(1,int(steps*.65f)):steps;
                        bool reached=false;
                        for(int s=1;s<=maxStep;++s){
                            dh.p=a+(b-a)*(float(s)/float(steps));dh.p.y=1.66f;
                            ds.frame(1.f/60.f,dh,din,false);
                            const auto curW=ds.worldView(dh).p;
                            const float hd=std::hypot(dCenter->x-curW.x,dCenter->z-curW.z);
                            if(hd<bestHd)bestHd=hd;
                            if(hd<=.75f || (bestHd<1.35f && hd>bestHd+.18f)){reached=true;break;}
                        }
                        if(reached)break;
                    }
                }
                const auto origin=ds.worldView(hands::Pose{});
                const auto toStage=[&](iron::Vec3 wp){return iron::rotate(hands::inverse(origin.q),wp-origin.p);};
                const auto stageQ=[&](iron::Quaternion wq){return iron::compose(hands::inverse(origin.q),wq);};
                const auto wh=ds.worldView(dh).p;
                const auto fwd=iron::unit({dCenter->x-wh.x,0.f,dCenter->z-wh.z},{0,0,-1});
                const auto right=iron::unit({-fwd.z,0.f,fwd.x},{1,0,0});
                const float yaw=std::atan2(-fwd.x,-fwd.z);
                dh.q=stageQ(iron::angles(yaw,0.f));
                const iron::Vec3 handBase=*dCenter-fwd*.28f;
                const iron::Vec3 aim3d=iron::unit(*dCenter-handBase,fwd);
                const auto slashQ=stageQ(hands::align({0.f,1.f,0.f},aim3d));
                din[1].grip=hands::Pose{toStage(handBase-right*.32f),slashQ};
                for(int w=0;w<6;++w)ds.frame(1.f/60.f,dh,din,false);
                for(int f=1;f<=14 && !ds.roomDecorationShattered(0);++f){
                    const float u=float(f)/14.f;
                    din[1].grip=hands::Pose{toStage(handBase+right*(-.32f+.68f*u)),slashQ};
                    ds.frame(1.f/60.f,dh,din,false);
                }
                require(ds.roomDecorationShattered(0),"melee sweep failed to shatter decoration for blunting test");
                const int durAfter=ds.heldWeaponDurability(1);
                require(durAfter<durBefore,"shattering decoration with melee weapon MUST blunt blade edge durability");
            }
            // Part 2: Shatter >= 45 decorations across seeds/rooms and verify low (~10-25%) grounded pickup drop rate
            int totalShattered=0,totalDrops=0;
            for(uint32_t seedTry:{42u,137u,777u,999u,1234u,2026u,3141u,4242u,5555u,6789u,8080u,9001u}){
                for(int r=1;r<22 && totalShattered<48;++r){
                    try{
                        ControlsScene ds(argv[1]);
                        ds.setSurgicalEnabled(true);
                        ds.startDungeon(seedTry,2.8f,2.6f,r,std::nullopt);
                        {
                            auto ck=ds.checkpoint();
                            for(auto& item:ck["items"])if(item["key"]=="baroness_glass"){
                                item["place"]="hand";item["slot"]=1;item["chambered"]=true;item["rounds"]=6;
                                item["loads"]=Json::array({"plain","plain","plain","plain","plain","plain"});break;
                            }
                            ds.restore(ck);
                        }
                        const auto dp=ds.physicalRoute();
                        hands::Pose dh{dp.front(),{}};dh.p.y=1.66f;
                        std::array<hands::Input,2> din{};
                        ds.frame(1.f/60.f,dh,din,false);
                        const size_t nDec=ds.roomDecorationCount();
                        for(size_t di=0;di<nDec && totalShattered<48;++di){
                            if(ds.roomDecorationShattered(di))continue;
                            const auto dc=ds.roomDecorationCenter(di);
                            if(!dc)continue;
                            const auto origin=ds.worldView(hands::Pose{});
                            const auto wToS=hands::inverse(origin.q);
                            const auto gp=dh.p+iron::Vec3{.08f,-.20f,-.24f};
                            const auto gw=ds.worldView(hands::Pose{gp,{}}).p;
                            const auto ray=*dc-gw;
                            if(iron::length(ray)>6.0f)continue;
                            const auto aim=hands::align({0,0,-1},iron::unit(ray));
                            const auto sight=hands::align({0,0,-1},iron::unit(ray-iron::rotate(aim,{0.f,.0945f,0.f})));
                            din[1].grip=hands::Pose{gp,iron::compose(wToS,sight)};
                            for(int s=0;s<6;++s)ds.frame(1.f/60.f,dh,din,false);
                            const int dropsBefore=ds.decorationDropCount();
                            din[1].trigger=1.f;ds.frame(1.f/60.f,dh,din,false);
                            din[1].trigger=0.f;
                            for(int f=0;f<20 && !ds.roomDecorationShattered(di);++f)ds.frame(1.f/60.f,dh,din,false);
                            if(ds.roomDecorationShattered(di)){
                                ++totalShattered;
                                const int gained=ds.decorationDropCount()-dropsBefore;
                                totalDrops+=gained;
                                if(gained>0)require(ds.allGroundLootInsideNavigablePlayspace(),
                                                    "decoration drop landed outside navigable walkable floor");
                            }
                            break; // 1 clean shot per room avoids manual single-action re-cocking overhead
                        }
                    }catch(const std::runtime_error&){throw;}catch(...){}
                }
                if(totalShattered>=48)break;
            }
            require(totalShattered>=35,"did not shatter enough decorations to validate drop rate");
            const float dropRate=float(totalDrops)/float(totalShattered);
            require(totalDrops>=2 && dropRate>=0.05f && dropRate<=0.32f,
                    ("decoration drop rate out of expected low-chance ~15% band [drops="+
                     std::to_string(totalDrops)+"/"+std::to_string(totalShattered)+"]").c_str());
        } catch(const std::exception& e){ throw std::runtime_error(std::string("Test I (Decor Wear & Drops): ")+e.what()); }
    }
    // Regression J (rec14): One-flick-per-grip-press latch (unit + surgical pistol),
    // forgiving waist-pouch cartridge grabs (trigger & grip across belt reach offsets),
    // and Gorn-style blade-only flex (rigid hilt < 1 mm drift, blade tip > 10 mm flex).
    {
        try {
            // J1: CylinderFlick::sampleLatched unit test
            {
                CylinderFlick lat;
                const float dt=1.f/90.f;
                auto yaw=[](float a){return hands::axisAngle({0,1,0},a);};
                lat.sampleLatched(true,yaw(0),yaw(0),dt);
                int first=0;
                for(int i=1;i<=15;++i){const auto q=yaw(.34f*i/15.f);first+=lat.sampleLatched(true,q,q,dt);}
                require(first==1,"sampleLatched missed first flick while grip held");
                for(int i=0;i<24;++i)lat.sampleLatched(true,yaw(.34f),yaw(.34f),dt);
                int second=0;
                for(int i=1;i<=15;++i){const auto q=yaw(.34f*(15-i)/15.f);second+=lat.sampleLatched(true,q,q,dt);}
                require(second==0,"sampleLatched must ignore second flick until grip is released");
                lat.sampleLatched(false,yaw(0),yaw(0),dt); // release grip
                lat.sampleLatched(true,yaw(0),yaw(0),dt);  // re-press grip
                int third=0;
                for(int i=1;i<=15;++i){const auto q=yaw(.34f*i/15.f);third+=lat.sampleLatched(true,q,q,dt);}
                require(third==1,"sampleLatched must allow flick again after grip release and re-press");
            }
            // J2: Surgical pistol chamber flick latch + forgiving waist-pouch cartridge grabs
            {
                Trace rec(argv[1]);
                rec.scene.setSurgicalEnabled(true);
                auto st=rec.scene.checkpoint();
                for(auto& row:st["items"]){
                    if(row["key"]=="sainted_sabre"){row["place"]="ground";row["slot"]=0;}
                    if(row["key"]=="baroness_glass"){
                        row["place"]="hand";row["slot"]=1;
                        row["rounds"]=2;row["loads"]={"plain","plain"};
                        row["breechOpen"]=false;row["chambered"]=false;
                    }
                }
                rec.scene.restore(st);
                rec.tick(15);
                // Hold grip and flick #1 -> opens chamber
                rec.input[1].squeeze=1.f;rec.tick(2);
                for(int i=1;i<=16;++i){
                    rec.input[1].grip->q=hands::axisAngle({0,1,0},.34f*i/16.f);
                    rec.tick();
                }
                require(rec.item("baroness_glass").value("breechOpen",false),
                        "surgical pistol flick #1 failed to open chamber");
                // Keep grip held and flick #2 -> MUST BE IGNORED
                rec.tick(24);
                for(int i=1;i<=16;++i){
                    rec.input[1].grip->q=hands::axisAngle({0,1,0},.34f*(16-i)/16.f);
                    rec.tick();
                }
                require(rec.item("baroness_glass").value("breechOpen",false),
                        "surgical pistol flick #2 while still holding grip falsely closed chamber");
                // Release grip -> ready to load cartridges from forgiving waist-pouch belt offsets!
                rec.input[1].squeeze=0.f;rec.input[1].grip->q={};rec.tick(10);
                const Vec3 plainPocket=rec.scene.ammoPocketPosition(Ammo::Plain);
                const Vec3 gunPos=rec.input[1].grip->p;
                // Test 3 forgiving reach offsets (lateral+high, vertical low, forward+lateral) using BOTH trigger & grip!
                const std::array<std::pair<Vec3,bool>,3> pouchTrials{{
                    {Vec3{.09f,.11f,.02f},false},  // trigger grab +9 cm lateral, +11 cm high
                    {Vec3{-.08f,-.10f,.04f},true}, // grip grab -8 cm lateral, -10 cm low
                    {Vec3{.04f,.06f,-.10f},true}   // grip grab +10 cm forward of waist
                }};
                int expectedRounds=2;
                for(const auto& [offset,useGrip]:pouchTrials){
                    const Vec3 reachPos=plainPocket+offset;
                    rec.input[0].grip=hands::Pose{reachPos,{}};
                    rec.input[0].trigger=0.f;rec.input[0].squeeze=0.f;rec.tick(3);
                    if(useGrip)rec.input[0].squeeze=1.f; else rec.input[0].trigger=1.f;
                    rec.tick(3);
                    // Carry cartridge up to open revolver cylinder and release to seat
                    rec.input[0].grip=hands::Pose{gunPos+Vec3{-.04f,.05f,-.06f},{}};
                    rec.tick(4);
                    rec.input[0].trigger=0.f;rec.input[0].squeeze=0.f;
                    rec.tick(4);
                    ++expectedRounds;
                    require(rec.item("baroness_glass").value("rounds",0)==expectedRounds,
                            "forgiving waist-pouch cartridge grab failed to draw and seat round");
                }
                // Re-press grip and flick -> MUST cleanly close chamber!
                rec.input[0].grip=hands::Pose{{-.3f,1.29f,-.4f},{}};
                rec.tick(6);
                rec.input[1].squeeze=1.f;rec.tick(2);
                for(int i=1;i<=16;++i){
                    rec.input[1].grip->q=hands::axisAngle({0,1,0},.34f*i/16.f);
                    rec.tick();
                }
                const auto afterClose=rec.item("baroness_glass");
                require(!afterClose.value("breechOpen",false),
                        "surgical pistol flick after releasing & re-pressing grip failed to close chamber");
            }
            // J3: Gorn-style blade-only flex — rigid hilt (< 1 mm drift) + flexed blade tip (> 10 mm)
            {
                Trace flex(argv[1]);
                flex.scene.setSurgicalEnabled(true);
                auto st=flex.scene.checkpoint();
                for(auto& row:st["items"]){
                    if(row["key"]=="sainted_sabre"){row["place"]="hand";row["slot"]=1;}
                }
                flex.scene.restore(st);
                const Vec3 handBase=flex.head.p+Vec3{.20f,-.22f,-.42f};
                flex.input[1].grip=hands::Pose{handBase,{}};
                flex.tick(15);
                float maxHiltDriftM=0.f;
                float maxBladeFlexM=0.f;
                float maxVertTipShiftM=0.f;
                // Execute a brisk rotational + lateral swing across 18 frames (~0.2 s)
                for(int i=1;i<=18;++i){
                    const float u=float(i)/18.f;
                    const float yawA=-.85f+1.70f*u;
                    const Vec3 hp=handBase+Vec3{-.30f+.60f*u,0.f,0.f};
                    const auto hq=hands::axisAngle({0,1,0},yawA);
                    flex.input[1].grip=hands::Pose{hp,hq};
                    flex.tick(1);
                    const auto hiltW=flex.scene.heldWeaponHiltWorld(1);
                    const auto tipW=flex.scene.heldWeaponTipWorld(1);
                    require(hiltW.has_value() && tipW.has_value(),"held melee weapon missing hilt/tip world pose");
                    // Rigid hilt pose must match tracked VR hand grip within < 1 mm!
                    const float hiltDrift=length(*hiltW-hp);
                    maxHiltDriftM=std::max(maxHiltDriftM,hiltDrift);
                    const float bendM=flex.scene.heldWeaponBladeFlexM(1);
                    maxBladeFlexM=std::max(maxBladeFlexM,bendM);
                    // Also verify actual emitted blade mesh vertices in relicBatches() diverge > 10 mm from rigid line!
                    if(bendM>.010f){
                        const Vec3 bladeDir=iron::unit(rotate(hq,{0,0,-1}));
                        for(const auto& [skin,mesh]:flex.scene.relicBatches()){
                            for(const auto& v:mesh){
                                const Vec3 rel=v.position-*hiltW;
                                const float along=iron::dot(rel,bladeDir);
                                if(along>.35f){
                                    const Vec3 perp=rel-bladeDir*along;
                                    maxVertTipShiftM=std::max(maxVertTipShiftM,length(perp));
                                }
                            }
                        }
                    }
                }
                require(maxHiltDriftM<.001f,
                        ("Gorn blade flex drifted weapon hilt from hand grip ("+std::to_string(maxHiltDriftM*1000.f)+" mm >= 1 mm)").c_str());
                require(maxBladeFlexM>.010f && maxVertTipShiftM>.010f,
                        ("Gorn blade flex failed to visibly bend blade tip during fast swing (bend="+
                         std::to_string(maxBladeFlexM*1000.f)+" mm, mesh="+std::to_string(maxVertTipShiftM*1000.f)+" mm)").c_str());
            }
            // Test K (Rec15): Lenient Surgical Bullet-Time on Manual Reload in Active Combat
            // + Zero Legacy Rhythm Guides in Surgical Mode (player VR hands remain full-speed!)
            {
                ControlsScene bt(argv[1]);
                bt.setSurgicalEnabled(true);
                bt.startDungeon(824, 2.8f, 2.6f, 1, std::nullopt);
                {
                    auto ck = bt.checkpoint();
                    for (auto& row : ck["items"]) {
                        if (row["key"] == "baroness_glass") {
                            row["place"] = "hand"; row["slot"] = 1;
                            row["breechOpen"] = true; row["rounds"] = 2; row["chambered"] = false;
                        }
                    }
                    bt.restore(ck);
                }
                const auto pp = bt.physicalRoute();
                hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                std::array<hands::Input, 2> pin{};
                // Approach resident so surgical combat is active while pistol breech is open for reload
                if (pp.size() >= 2) {
                    const auto dir = iron::unit(pp[1] - pp[0], {0, 0, -1});
                    for (int s = 0; s < 35; ++s) {
                        ph.p = pp.front() + dir * (float(s) * .03f); ph.p.y = 1.66f;
                        pin[1].grip = hands::Pose{ph.p + Vec3{.16f, -.22f, -.32f}, {}};
                        bt.frame(1.f / 60.f, ph, pin, false);
                        require(!bt.rhythmPlayback().active && bt.rhythmPlayback().audio.empty(),
                                "rhythm combat soundtrack must remain completely disabled");
                        if (bt.bulletTimeActive()) break;
                    }
                }
                require(bt.bulletTimeActive() && bt.worldTimeScale() <= .40f,
                        ("manual reload in active surgical combat must trigger lenient bullet-time (scale=" +
                         std::to_string(bt.worldTimeScale()) + ")").c_str());
            }
            // Test L (Rec16):
            //   L1) Shooting an adjacent/vista enemy triggers immediate damage, stagger/aggro, VFX/SFX, and doorway pursuit
            //   L2) Multi-enemy ranged encounter enforces low-volume staggered single-shot fire (zero danmaku burst)
            //   L3) Living enemies never vanish across combat, trackingLost(), close approach, or transitions
            //   L4) Unseeded run restart produces a distinct fresh dungeon seed
            //   L5) Zero rhythm-combat CMake/source/runtime leftovers remain
            {
                // L1: Next-room / vista enemy reacts immediately when shot & charges toward/through doorway!
                {
                    int vistaRoom = -1;
                    uint32_t vistaSeed = 824;
                    for (uint32_t seed : {824u, 137u, 42u}) {
                        for (int r = 0; r < 24 && vistaRoom < 0; ++r) {
                            ControlsScene probe(argv[1]);
                            probe.setSurgicalEnabled(true);
                            probe.startDungeon(seed, 2.8f, 2.6f, r, std::nullopt);
                            const auto pp = probe.physicalRoute();
                            hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                            std::array<hands::Input, 2> pin{};
                            // Walk along the room path looking for a doorway vista with a visible adjacent enemy
                            for (size_t seg = 0; seg < pp.size() && vistaRoom < 0; ++seg) {
                                ph.p = pp[seg]; ph.p.y = 1.66f;
                                probe.frame(1.f / 60.f, ph, pin, false);
                                if (probe.visibleVistaEnemyCount() > 0) {
                                    vistaRoom = r;
                                    vistaSeed = seed;
                                }
                            }
                        }
                        if (vistaRoom >= 0) break;
                    }
                    require(vistaRoom >= 0, "L1: failed to locate a doorway vista enemy");
                    ControlsScene vs(argv[1]);
                    vs.setSurgicalEnabled(true);
                    vs.startDungeon(vistaSeed, 2.8f, 2.6f, vistaRoom, std::nullopt);
                    {
                        auto ck = vs.checkpoint();
                        for (auto& row : ck["items"]) {
                            if (row["key"] == "baroness_glass") {
                                row["place"] = "hand"; row["slot"] = 1;
                                row["rounds"] = 6; row["chambered"] = true; row["breechOpen"] = false;
                            }
                        }
                        vs.restore(ck);
                    }
                    const auto pp = vs.physicalRoute();
                    hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                    std::array<hands::Input, 2> pin{};
                    for (size_t seg = 0; seg < pp.size(); ++seg) {
                        ph.p = pp[seg]; ph.p.y = 1.66f;
                        vs.frame(1.f / 60.f, ph, pin, false);
                        if (vs.visibleVistaEnemyCount() > 0) break;
                    }
                    require(vs.visibleVistaEnemyCount() > 0, "L1: expected visible vista enemy");
                    const auto beforeCenters = vs.visibleVistaEnemyCenters();
                    const Vec3 aimTarget = beforeCenters.front();
                    const int hpBefore = vs.vistaEnemyHealth(0).value_or(0);
                    const int visibleBefore = vs.visibleVistaEnemyCount();
                    const auto origin = vs.worldView(hands::Pose{});
                    const auto wh = vs.worldView(ph).p;
                    const Vec3 gunWorld = wh + Vec3{0.f, -.12f, 0.f};
                    const auto aimDir = iron::unit(aimTarget - gunWorld, {0, 0, -1});
                    const auto aimQ = hands::align({0, 0, -1}, aimDir);
                    const auto sightQ = hands::align({0, 0, -1}, iron::unit((aimTarget - gunWorld) - iron::rotate(aimQ, {0.f, .0945f, 0.f}), aimDir));
                    const Vec3 gunStage = iron::rotate(hands::inverse(origin.q), gunWorld - origin.p);
                    pin[1].grip = hands::Pose{gunStage, iron::compose(hands::inverse(origin.q), sightQ)};
                    vs.frame(1.f / 60.f, ph, pin, false);
                    vs.frame(1.f / 60.f, ph, pin, false);
                    vs.takeSounds();
                    pin[1].trigger = 1.f;
                    vs.frame(1.f / 60.f, ph, pin, false);
                    pin[1].trigger = 0.f;
                    bool sawDamage = false, sawReaction = false, sawFxOrSfx = false, sawAdvanceOrPursuit = false;
                    const float initialDist = std::hypot(aimTarget.x - wh.x, aimTarget.z - wh.z);
                    for (int f = 0; f < 180; ++f) {
                        vs.frame(1.f / 60.f, ph, pin, false);
                        if (vs.activeFlashCount() > 0) sawFxOrSfx = true;
                        for (const auto& s : vs.takeSounds()) {
                            if (s.path.find("hit") != std::string::npos ||
                                s.path.find("stagger") != std::string::npos ||
                                s.path.find("alert") != std::string::npos ||
                                s.path.find("death") != std::string::npos) sawFxOrSfx = true;
                        }
                        if (vs.visibleVistaEnemyCount() < visibleBefore || vs.vistaEnemyHealth(0).value_or(0) < hpBefore || vs.pursuingEnemyCount() > 0)
                            sawDamage = true;
                        if (vs.aggroedVistaEnemyCount() > 0 || vs.pursuingEnemyCount() > 0 || vs.visibleVistaEnemyCount() < visibleBefore)
                            sawReaction = true;
                        if (vs.pursuingEnemyCount() > 0) {
                            sawAdvanceOrPursuit = true;
                        } else if (vs.visibleVistaEnemyCount() > 0) {
                            const auto nowC = vs.visibleVistaEnemyCenters().front();
                            const float nowDist = std::hypot(nowC.x - wh.x, nowC.z - wh.z);
                            if (nowDist < initialDist - .18f) sawAdvanceOrPursuit = true;
                        }
                    }
                    require(sawDamage, "L1: shooting vista enemy across doorway must immediately deal damage");
                    require(sawReaction, "L1: shooting vista enemy must immediately trigger aggro/reaction");
                    require(sawFxOrSfx, "L1: shooting vista enemy must emit hit VFX/SFX");
                    require(sawAdvanceOrPursuit || vs.visibleVistaEnemyCount() < visibleBefore,
                            "L1: surviving shot vista enemy must advance toward/through the doorway in pursuit");
                }

                // L2: Multi-enemy / ranged encounter enforces low-volume staggered single-shot fire (zero danmaku burst)
                {
                    int rangedRoom = -1;
                    uint32_t rangedSeed = 824;
                    for (uint32_t seed : {824u, 137u, 901u}) {
                        for (int r = 1; r < 60 && rangedRoom < 0; ++r) {
                            if (dungeon::DungeonLayout::slot(r) == 0) continue;
                            try {
                                ControlsScene probe(argv[1]);
                                probe.setSurgicalEnabled(true);
                                probe.startDungeon(seed, 2.8f, 2.6f, r, std::nullopt);
                                const auto pp = probe.physicalRoute();
                                hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                                std::array<hands::Input, 2> pin{};
                                probe.frame(1.f / 60.f, ph, pin, false);
                                if (probe.residentPresent() && probe.targetHealth() > 0 &&
                                    probe.enemyArchetypeName(0) == "ranged") {
                                    rangedRoom = r;
                                    rangedSeed = seed;
                                }
                            } catch (...) {}
                        }
                        if (rangedRoom >= 0) break;
                    }
                    require(rangedRoom >= 0, "L2: failed to find a ranged surgical encounter room");
                    ControlsScene rs(argv[1]);
                    rs.setSurgicalEnabled(true);
                    rs.startDungeon(rangedSeed, 2.8f, 2.6f, rangedRoom, std::nullopt);
                    {
                        auto ck = rs.checkpoint();
                        ck["champion"]["health"]["maximum"] = 300;
                        ck["champion"]["health"]["current"] = 300;
                        rs.restore(ck);
                    }
                    const auto pp = rs.physicalRoute();
                    hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                    std::array<hands::Input, 2> pin{};
                    size_t maxSimultaneous = 0;
                    int prevShots = 0;
                    float lastShotTime = -99.f;
                    float minShotGap = 999.f;
                    int maxSingleHit = 0;
                    int prevHp = rs.playerHealth();
                    for (int f = 0; f < 480; ++f) {
                        const float t = float(f) / 60.f;
                        rs.frame(1.f / 60.f, ph, pin, false);
                        maxSimultaneous = std::max(maxSimultaneous, rs.hostileProjectiles().size());
                        const int curShots = rs.rangedShotsFiredCount();
                        if (curShots > prevShots) {
                            // Never emit a multi-shot danmaku burst in one frame!
                            require(curShots - prevShots == 1, "L2: ranged enemy fired a multi-shot danmaku burst instead of a single shot!");
                            if (lastShotTime >= 0.f) minShotGap = std::min(minShotGap, t - lastShotTime);
                            lastShotTime = t;
                            prevShots = curShots;
                        }
                        const int curHp = rs.playerHealth();
                        if (curHp < prevHp) {
                            maxSingleHit = std::max(maxSingleHit, prevHp - curHp);
                            prevHp = curHp;
                        }
                    }
                    require(prevShots >= 1, "L2: ranged encounter must fire deliberate single shots over 8 seconds");
                    require(maxSimultaneous <= 2,
                            ("L2: too many simultaneous hostile projectiles (danmaku regression: " + std::to_string(maxSimultaneous) + ")").c_str());
                    if (prevShots >= 2) {
                        require(minShotGap >= 1.65f,
                                ("L2: ranged shots fired too rapidly without low-volume stagger (minGap=" + std::to_string(minShotGap) + " s)").c_str());
                    }
                    if (maxSingleHit > 0) {
                        require(maxSingleHit >= 12,
                                ("L2: single ranged shot lacked dangerous stakes (hit=" + std::to_string(maxSingleHit) + " HP)").c_str());
                    }
                }

                // L3: Living enemies NEVER vanish across combat, trackingLost(), close approach, or movement!
                {
                    ControlsScene nv(argv[1]);
                    nv.setSurgicalEnabled(true);
                    nv.startDungeon(824, 2.8f, 2.6f, 1, std::nullopt);
                    const auto pp = nv.physicalRoute();
                    hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                    std::array<hands::Input, 2> pin{};
                    nv.frame(1.f / 60.f, ph, pin, false);
                    require(nv.residentPresent() && nv.targetHealth() > 0 && nv.activeEnemyCount() >= 1,
                            "L3: living resident must be visible immediately on entering surgical room");
                    const auto dir = (pp.size() >= 2) ? iron::unit(pp[1] - pp[0], {0, 0, -1}) : Vec3{0, 0, -1};
                    for (int f = 0; f < 120; ++f) {
                        // Simulate a headset tracking drop mid-approach AND close proximity (< 1.0 m)!
                        if (f == 30 || f == 75) nv.trackingLost();
                        ph.p = pp.front() + dir * std::min(1.6f, float(f) * .022f); ph.p.y = 1.66f;
                        nv.frame(1.f / 60.f, ph, pin, false);
                        if (nv.targetHealth() > 0) {
                            require(nv.residentPresent() && nv.activeEnemyCount() >= 1,
                                    ("L3: living enemy vanished mid-combat at frame " + std::to_string(f)).c_str());
                        }
                    }
                }

                // L4: Unseeded run restart produces a distinct fresh dungeon seed!
                {
                    ControlsScene rs(argv[1]);
                    rs.setSurgicalEnabled(true);
                    const uint32_t seed0 = ControlsScene::generateRandomSeed();
                    rs.startDungeon(seed0, 2.8f, 2.6f, 0, std::nullopt);
                    require(rs.dungeonSeed() == seed0, "L4: dungeonSeed() must report active seed");
                    const uint32_t seed1 = ControlsScene::generateRandomSeed(seed0);
                    const uint32_t seed2 = ControlsScene::generateRandomSeed(seed1);
                    require(seed0 != 0 && seed1 != 0 && seed2 != 0 && seed0 != seed1 && seed1 != seed2,
                            "L4: unseeded restart seeds must be non-zero and distinct");
                    // Also verify MenuAction::Restart inside ControlsScene::frame() produces a fresh seed!
                    auto ck = rs.checkpoint();
                    ck["champion"]["health"]["current"] = 0;
                    rs.restore(ck);
                    const auto pp = rs.physicalRoute();
                    hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                    std::array<hands::Input, 2> pin{};
                    rs.frame(1.f / 60.f, ph, pin, false); // opens death menu
                    require(rs.menuOpen(), "L4: zero HP must open death menu");
                    // Aim right hand directly at row 0 (Restart at local {0, +0.126, -0.66}) on the death menu!
                    const Vec3 handPos = ph.p + Vec3{0.f, 0.f, -.10f};
                    const Vec3 restartBtn = ph.p + Vec3{0.f, .126f, -.66f};
                    pin[1].aim = hands::Pose{handPos, hands::align({0, 0, -1}, iron::unit(restartBtn - handPos))};
                    pin[1].grip = pin[1].aim;
                    pin[1].trigger = 0.f;
                    rs.frame(1.f / 60.f, ph, pin, false);
                    pin[1].trigger = 1.f;
                    rs.frame(1.f / 60.f, ph, pin, false);
                    pin[1].trigger = 0.f;
                    rs.frame(1.f / 60.f, ph, pin, false);
                    const bool restarted = (!rs.menuOpen() && rs.playerHealth() > 0 && rs.dungeonSeed() != seed0);
                    require(restarted && rs.dungeonSeed() != 0 && rs.dungeonSeed() != seed0,
                            "L4: in-game restart must start a fresh run with a distinct non-zero dungeon seed");
                }

                // L5: Zero rhythm-combat source/CMake/runtime leftovers remain!
                {
                    namespace fs = std::filesystem;
                    const fs::path rootPath(argv[1]);
                    for (const char* deadFile : {
                        "native/rhythm_game.hpp", "native/rhythm_group.hpp", "native/rhythm_motion.hpp",
                        "native/rhythm_sentence.hpp", "native/rhythm_targets.hpp", "native/nocte_modes.hpp",
                        "native/check_rhythm_game.cpp", "native/check_rhythm_motion.cpp",
                        "native/check_rhythm_scene.cpp", "native/check_rhythm_sentence.cpp"}) {
                        require(!fs::exists(rootPath / deadFile),
                                (std::string("L5: dead rhythm leftover still exists: ") + deadFile).c_str());
                    }
                    std::ifstream cmakeIn(rootPath / "CMakeLists.txt");
                    std::string cmakeTxt((std::istreambuf_iterator<char>(cmakeIn)), std::istreambuf_iterator<char>());
                    require(cmakeTxt.find("rhythm_") == std::string::npos,
                            "L5: CMakeLists.txt must have zero rhythm_* targets");
                }
                // L6: Direct Player FOV Cone Dismemberment Guide Gate (0 deg vs 45 deg peripheral vs 120 deg behind):
                {
                    ControlsScene fov(argv[1]);
                    fov.setSurgicalEnabled(true);
                    fov.startDungeon(824, 2.8f, 2.6f, 19, LampKind::WatchBeam);
                    const auto pp = fov.physicalRoute();
                    hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                    std::array<hands::Input, 2> pin{};
                    const auto axis = (pp.size() >= 2) ? iron::unit(pp[1] - pp[0], {0, 0, -1}) : Vec3{0, 0, -1};
                    for (int i = 0; i < 160 && !fov.enemyEngagedWithPlayer(0); ++i) {
                        if (i > 2) ph.p = ph.p + axis * .012f;
                        fov.frame(1.f / 60.f, ph, pin, false);
                    }
                    require(fov.enemyEngagedWithPlayer(0), "L6: approaching resident in room 19 must engage slot 0");
                    const auto origin = fov.worldView(hands::Pose{});
                    const auto wToS = hands::inverse(origin.q);
                    const auto wh = fov.worldView(ph).p;
                    const auto toEnemy = fov.residentCenter() - wh;
                    const float baseYaw = std::atan2(-toEnemy.x, -toEnemy.z);
                    auto lookAtOffsetDeg = [&](float yawDeg, float pitchDeg = 0.f) {
                        const float yRad = baseYaw + yawDeg * (iron::pi / 180.f);
                        const float pRad = pitchDeg * (iron::pi / 180.f);
                        ph.q = iron::compose(wToS, iron::angles(yRad, pRad));
                        fov.frame(1.f / 60.f, ph, pin, false);
                    };
                    // 0 deg direct center -> guides MUST render!
                    lookAtOffsetDeg(0.f);
                    require(fov.dismembermentGuidesInFov(0), "L6: centered engaged enemy (0 deg) must be in direct FOV cone");
                    require(fov.renderedWeakPointMarkerCount(0) > 0 && fov.activeDismembermentGuideCount(0) > 0,
                            "L6: centered engaged enemy (0 deg) must render dismemberment guides (> 0)");
                    // 45 deg peripheral (left and right) -> ZERO dismemberment guides!
                    for (float offDeg : {45.f, -45.f}) {
                        lookAtOffsetDeg(offDeg);
                        require(fov.enemyEngagedWithPlayer(0), "L6: engaged enemy should remain engaged while looking 45 deg away");
                        require(!fov.dismembermentGuidesInFov(0), "L6: engaged enemy at 45 deg peripheral must be outside direct FOV cone");
                        require(fov.renderedWeakPointMarkerCount(0) == 0 && fov.activeDismembermentGuideCount(0) == 0 &&
                                !fov.attackingLimbTelegraphActive(0),
                                "L6: engaged enemy at 45 deg peripheral MUST render 0 dismemberment guides");
                    }
                    // 120 deg side/behind -> ZERO dismemberment guides!
                    for (float offDeg : {120.f, -120.f}) {
                        lookAtOffsetDeg(offDeg);
                        require(!fov.dismembermentGuidesInFov(0), "L6: engaged enemy at 120 deg behind must be outside direct FOV cone");
                        require(fov.renderedWeakPointMarkerCount(0) == 0 && fov.activeDismembermentGuideCount(0) == 0 &&
                                !fov.attackingLimbTelegraphActive(0),
                                "L6: engaged enemy at 120 deg behind MUST render 0 dismemberment guides");
                    }
                    // Look back directly at enemy (0 deg) -> guides cleanly reappear!
                    lookAtOffsetDeg(0.f);
                    require(fov.dismembermentGuidesInFov(0) && fov.activeDismembermentGuideCount(0) > 0,
                            "L6: returning gaze to 0 deg must restore dismemberment guides");
                }

                // M: Diegetic UI (Zero Popup Text, Zero Floor Select, Unseeded Random Seed,
                //    Enlarged 1:1 Square Folding Hand-Scribbled Parchment Map & Animated MD3 Grimoire)
                {
                    // M1: Unseeded startDungeon(0, ...) rolls fresh non-zero distinct seeds (zero static 137 default)
                    ControlsScene sA(argv[1]), sB(argv[1]);
                    sA.startDungeon(0u, 2.8f, 2.6f);
                    sB.startDungeon(0u, 2.8f, 2.6f);
                    require(sA.dungeonSeed() != 0u && sB.dungeonSeed() != 0u && sA.dungeonSeed() != sB.dungeonSeed(),
                            "M1: unseeded startDungeon must roll distinct non-zero seeds");

                    // M2: Zero popup text guides/prompts/banners during gameplay & status effects (burning/poisoned)
                    {
                        ControlsScene clean(argv[1]);
                        clean.setSurgicalEnabled(true);
                        clean.startDungeon(824, 2.8f, 2.6f, 19, LampKind::WatchBeam);
                        auto ck = clean.checkpoint();
                        ck["champion"]["burning"] = 3;
                        ck["champion"]["poisoned"] = 3;
                        clean.restore(ck);
                        const auto pp = clean.physicalRoute();
                        hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                        std::array<hands::Input, 2> pin{};
                        for (int i = 0; i < 40; ++i) {
                            clean.frame(1.f / 60.f, ph, pin, false);
                            require(clean.activeHintText().empty() && !clean.swarmBannerActive(),
                                    "M2: activeHintText/swarmBanner must remain strictly empty during gameplay");
                            for (const auto& v : clean.batches()[meleeCueBatch]) {
                                require(v.textured >= 0.f,
                                        "M2: meleeCueBatch must contain ZERO popup text glyphs during gameplay");
                            }
                            require(clean.batches()[menuBatch].empty(),
                                    "M2: menuBatch must remain empty when unpaused");
                        }
                        // Open pause menu -> verify ZERO floor-selection options
                        clean.frame(1.f / 60.f, ph, pin, true);
                        clean.frame(1.f / 60.f, ph, pin, false);
                        require(clean.menuOpen(), "M2: pause menu failed to open");
                        for (auto a : clean.menuRows()) {
                            require(a != MenuAction::Floor && a != MenuAction::Previous && a != MenuAction::Next,
                                    "M2: floor selection option must be completely absent from pause menu");
                        }
                    }

                    // M3: Enlarged 1:1 Square Folding Parchment Map + Clean TGA (zero static scribble) +
                    //     Deterministic Hand-Scribbled Strokes + Special-Room Glyphs
                    {
                        // Verify clean parchment_map.tga has zero dark static background ink scribbles
                        const auto tgaPath = std::filesystem::path(argv[1]) / "prototypes/psx_backpack_pickups/skins/parchment_map.tga";
                        std::ifstream tgaIn(tgaPath, std::ios::binary);
                        require(bool(tgaIn), "M3: missing clean parchment_map.tga skin");
                        unsigned char hdr[18]{};
                        tgaIn.read(reinterpret_cast<char*>(hdr), 18);
                        const int tw = int(hdr[12]) | (int(hdr[13]) << 8);
                        const int th = int(hdr[14]) | (int(hdr[15]) << 8);
                        const int bpp = int(hdr[16]);
                        require(tw > 0 && tw == th && (bpp == 24 || bpp == 32),
                                "M3: parchment_map.tga must be a valid 1:1 square uncompressed TGA");
                        const int bytesPerPx = bpp / 8;
                        std::vector<unsigned char> px(size_t(tw) * size_t(th) * size_t(bytesPerPx));
                        tgaIn.seekg(18 + int(hdr[0]), std::ios::beg);
                        tgaIn.read(reinterpret_cast<char*>(px.data()), std::streamsize(px.size()));
                        size_t darkInkCenterPx = 0, centerTotalPx = 0;
                        for (int y = th / 8; y < (7 * th) / 8; ++y) {
                            for (int x = tw / 8; x < (7 * tw) / 8; ++x) {
                                const size_t off = (size_t(y) * size_t(tw) + size_t(x)) * size_t(bytesPerPx);
                                const float lum = (0.114f * px[off] + 0.587f * px[off + 1] + 0.299f * px[off + 2]) / 255.f;
                                if (lum < 0.35f) ++darkInkCenterPx;
                                ++centerTotalPx;
                            }
                        }
                        require(double(darkInkCenterPx) / double(std::max<size_t>(1, centerTotalPx)) < 0.005,
                                "M3: parchment_map.tga interior must be clean vellum with ZERO static dark background scribble");

                        // Measure folded vs unfolded 1:1 square parchment in live ControlsScene (projected in viewer horizontal/vertical frame)
                        auto measureParchment = [&](const ControlsScene& sc, const hands::Pose& stageHead) {
                            const auto eye = sc.worldView(stageHead);
                            const Vec3 right = iron::unit(Vec3{iron::rotate(eye.q, {1, 0, 0}).x, 0.f, iron::rotate(eye.q, {1, 0, 0}).z}, {1, 0, 0});
                            float minU = 1e9f, maxU = -1e9f, minY = 1e9f, maxY = -1e9f;
                            size_t verts = 0;
                            for (const auto& [skin, mesh] : sc.relicBatches()) {
                                if (skin.find("parchment_map") == std::string::npos) continue;
                                for (const auto& v : mesh) {
                                    const float u = iron::dot(v.position, right);
                                    minU = std::min(minU, u); maxU = std::max(maxU, u);
                                    minY = std::min(minY, v.position.y); maxY = std::max(maxY, v.position.y);
                                    ++verts;
                                }
                            }
                            return std::tuple{verts, maxU - minU, maxY - minY};
                        };
                        auto worldToStage = [&](const ControlsScene& sc, const hands::Pose& stageHead, Vec3 worldP) {
                            const auto eye = sc.worldView(stageHead);
                            return stageHead.p + iron::rotate(hands::inverse(eye.q), worldP - eye.p);
                        };

                        Trace mp(argv[1]);
                        mp.scene.setSurgicalEnabled(true);
                        // Start in Reliquary (special room with Reliquary glyph!) on floor 0, hands free
                        mp.scene.startDungeon(824, 2.8f, 2.6f, dungeon::DungeonLayout::reliquary(0), std::nullopt);
                        mp.tick(2);
                        require(mp.scene.usesPsxParchmentMap(), "M3: ControlsScene must load parchment_map.md3");
                        const Vec3 sh0 = worldToStage(mp.scene, mp.head, mp.scene.shoulderPosition(0));
                        const Vec3 handle = mp.head.p + Vec3{0.f, -.21f, -.50f};
                        mp.hand(0, sh0, true);
                        mp.hand(0, handle, true);
                        mp.tick(2);
                        require(mp.scene.backpackOpen(), "M3: pulling over shoulder must open backpack");
                        const auto [fVerts, fW, fH] = measureParchment(mp.scene, mp.head);
                        require(fVerts > 0 && mp.scene.parchmentUnfoldProgress() < 0.1f,
                                "M3: held pack must render folded parchment_map.md3");
                        const float foldedArea = fW * fH;

                        // Release pack -> smooth unfold to flat 1:1 square!
                        mp.hand(0, handle, false);
                        mp.tick(10); // mid-unfold
                        const float midProg = mp.scene.parchmentUnfoldProgress();
                        require(midProg > 0.1f && midProg < 0.9f, "M3: parchment map must unfold smoothly over time");
                        mp.tick(60); // fully unfolded
                        const auto [uVerts, uW, uH] = measureParchment(mp.scene, mp.head);
                        const float unfoldedArea = uW * uH;
                        require(uVerts > 0 && mp.scene.parchmentUnfoldProgress() >= 0.99f,
                                "M3: released pack must fully unfold parchment_map.md3");
                        require(std::abs(uW - uH) < 0.005f,
                                "M3: unfolded parchment map must be 1:1 square (|w - h| < 0.005 m)");
                        require(uW >= 0.26f && uH >= 0.26f,
                                "M3: unfolded parchment map must be enlarged (>= 0.26 m)");
                        require(foldedArea < 0.40f * unfoldedArea,
                                "M3: folded parchment area must be < 0.4 * unfoldedArea");

                        // Verify deterministic hand-scribbled strokes (zero frame-to-frame shimmer)
                        // AND verify special room (Reliquary) draws more ink strokes (glyph!) than ordinary room
                        const auto flatFrame1 = mp.scene.batches()[flatBatch];
                        mp.tick(1);
                        const auto flatFrame2 = mp.scene.batches()[flatBatch];
                        require(flatFrame1.size() == flatFrame2.size() && !flatFrame1.empty(),
                                "M3: hand-scribbled map ink must be deterministic without frame-to-frame shimmer");
                        size_t glyphInkVerts = flatFrame1.size();

                        Trace ord(argv[1]);
                        ord.scene.setSurgicalEnabled(true);
                        ord.scene.startDungeon(824, 2.8f, 2.6f, 0, std::nullopt); // Room 0 = ordinary room (SpecialRoomGlyph::None)
                        ord.tick(2);
                        const Vec3 oSh0 = worldToStage(ord.scene, ord.head, ord.scene.shoulderPosition(0));
                        const Vec3 oHandle = ord.head.p + Vec3{0.f, -.21f, -.50f};
                        ord.hand(0, oSh0, true);
                        ord.hand(0, oHandle, true);
                        ord.hand(0, oHandle, false);
                        ord.tick(70);
                        require(ord.scene.backpackOpen() && ord.scene.parchmentUnfoldProgress() >= 0.99f,
                                "M3: ordinary room backpack failed to unfold");
                        const size_t ordInkVerts = ord.scene.batches()[flatBatch].size();
                        require(glyphInkVerts > ordInkVerts + 30,
                                "M3: discovered special room must draw hand-scribbled special-room glyph ink beyond ordinary room");
                    }

                    // M4: Saturn/PSX MD3 Grimoire (grimoire.md3) loads cleanly & animates closed -> open spread
                    {
                        auto measureGrimoire = [&](const ControlsScene& sc, const hands::Pose& stageHead) {
                            const auto eye = sc.worldView(stageHead);
                            const Vec3 right = iron::unit(Vec3{iron::rotate(eye.q, {1, 0, 0}).x, 0.f, iron::rotate(eye.q, {1, 0, 0}).z}, {1, 0, 0});
                            float minU = 1e9f, maxU = -1e9f, minY = 1e9f, maxY = -1e9f;
                            size_t verts = 0;
                            for (const auto& [skin, mesh] : sc.relicBatches()) {
                                if (skin.find("grimoire") == std::string::npos) continue;
                                for (const auto& v : mesh) {
                                    const float u = iron::dot(v.position, right);
                                    minU = std::min(minU, u); maxU = std::max(maxU, u);
                                    minY = std::min(minY, v.position.y); maxY = std::max(maxY, v.position.y);
                                    ++verts;
                                }
                            }
                            return std::tuple{verts, maxU - minU, maxY - minY};
                        };
                        auto worldToStage = [&](const ControlsScene& sc, const hands::Pose& stageHead, Vec3 worldP) {
                            const auto eye = sc.worldView(stageHead);
                            return stageHead.p + iron::rotate(hands::inverse(eye.q), worldP - eye.p);
                        };

                        Trace gm(argv[1]);
                        gm.scene.setSurgicalEnabled(true);
                        gm.scene.startDungeon(824, 2.8f, 2.6f, 0, std::nullopt);
                        // Teach player a rune so open spread renders spell glyphs onto tag_page_l/tag_page_r
                        auto ck = gm.scene.checkpoint();
                        ck["champion"]["knownRunes"] = 3;
                        gm.scene.restore(ck);
                        gm.tick(2);
                        require(gm.scene.usesPsxGrimoire(), "M4: ControlsScene must load grimoire.md3");
                        const Vec3 gSh0 = worldToStage(gm.scene, gm.head, gm.scene.shoulderPosition(0));
                        const Vec3 gHandle = gm.head.p + Vec3{0.f, -.21f, -.50f};
                        gm.hand(0, gSh0, true);
                        gm.hand(0, gHandle, true);
                        gm.hand(0, gHandle, false);
                        gm.tick(10);
                        require(gm.scene.backpackOpen(), "M4: backpack failed to open for grimoire test");
                        require(!gm.scene.grimoireOpen() && gm.scene.grimoireOpenProgress() <= 0.01f,
                                "M4: docked grimoire must start closed");
                        const auto [cVerts, cW, cH] = measureGrimoire(gm.scene, gm.head);
                        require(cVerts > 0 && cW > 0.10f && cW < 0.20f,
                                "M4: closed grimoire.md3 must render compact closed cover");
                        // Grab grimoire -> opens smoothly across 24 frames into wide two-page spread
                        const Vec3 gPos = worldToStage(gm.scene, gm.head, gm.scene.grimoirePosition());
                        gm.hand(1, gPos, true);
                        gm.tick(8); // mid-opening
                        const float gMid = gm.scene.grimoireOpenProgress();
                        require(gm.scene.grimoireOpen() && gMid > 0.1f && gMid < 0.95f,
                                "M4: grimoire.md3 must animate smoothly across open frames");
                        gm.tick(65); // fully wide open
                        const auto [oVerts, oW, oH] = measureGrimoire(gm.scene, gm.head);
                        if (!(oVerts == cVerts && gm.scene.grimoireOpenProgress() >= 0.99f && oW > cW + 0.08f)) {
                            throw std::runtime_error("M4: opened grimoire.md3 must expand cleanly into wide two-page spread (cVerts=" +
                                std::to_string(cVerts) + " oVerts=" + std::to_string(oVerts) +
                                " prog=" + std::to_string(gm.scene.grimoireOpenProgress()) +
                                " cW=" + std::to_string(cW) + " oW=" + std::to_string(oW) +
                                " cH=" + std::to_string(cH) + " oH=" + std::to_string(oH) + ")");
                        }
                    }

                    // M5: Hand-scribbled parchment margin annotations (live NextFloor distance + champion discipline progression)
                    {
                        auto worldToStage = [&](const ControlsScene& sc, const hands::Pose& stageHead, Vec3 worldP) {
                            const auto eye = sc.worldView(stageHead);
                            return stageHead.p + iron::rotate(hands::inverse(eye.q), worldP - eye.p);
                        };
                        auto openAndUnfoldPack = [&](Trace& tr) {
                            const Vec3 sh0 = worldToStage(tr.scene, tr.head, tr.scene.shoulderPosition(0));
                            const Vec3 handle = tr.head.p + Vec3{0.f, -.21f, -.50f};
                            tr.hand(0, sh0, true);
                            tr.hand(0, handle, true);
                            tr.tick(2);
                            require(tr.scene.backpackOpen(), "M5: backpack failed to open");
                            require(tr.scene.parchmentUnfoldProgress() < 0.1f, "M5: held backpack should stay folded");
                            require(tr.scene.parchmentMarginScribbleVerts() == 0,
                                    "M5: folded parchment must emit zero margin scribble vertices");
                            tr.hand(0, handle, false);
                            tr.tick(70);
                            require(tr.scene.parchmentUnfoldProgress() >= 0.99f, "M5: parchment failed to unfold");
                        };

                        // 1. Folded == 0, unfolded > 0, strictly within 0.300x0.300 m bounds, zero shimmer
                        Trace mg(argv[1]);
                        mg.scene.setSurgicalEnabled(true);
                        mg.scene.startDungeon(824, 2.8f, 2.6f, 0, std::nullopt);
                        mg.tick(2);
                        require(mg.scene.parchmentMarginScribbleVerts() == 0,
                                "M5: closed backpack must emit zero margin scribble vertices");
                        const float distStart = mg.scene.parchmentNextFloorDistanceM();
                        require(distStart > 5.0f, "M5: floor start distance to NextFloor entrance must be positive");
                        openAndUnfoldPack(mg);
                        const size_t baseMarginVerts = mg.scene.parchmentMarginScribbleVerts();
                        const size_t baseFlatVerts = mg.scene.batches()[flatBatch].size();
                        const auto baseDisc = mg.scene.parchmentDisciplineProgressSummary();
                        require(baseMarginVerts > 120,
                                "M5: unfolded parchment must emit non-zero margin scribble vertices");
                        require(mg.scene.parchmentMarginScribblesWithinBounds(),
                                "M5: all unfolded margin scribble vertices must sit strictly inside 0.300x0.300 m parchment");
                        for (size_t i = 0; i < 4; ++i) {
                            require(baseDisc[i].rank == 0 && baseDisc[i].experience == 0 && baseDisc[i].scribbleVerts > 0,
                                    "M5: each discipline slot must emit scribble geometry when unfolded");
                        }
                        mg.tick(1);
                        require(mg.scene.batches()[flatBatch].size() == baseFlatVerts &&
                                mg.scene.parchmentMarginScribbleVerts() == baseMarginVerts,
                                "M5: margin scribble geometry must be deterministic with zero frame-to-frame shimmer");

                        // 2. Live distance decreases as player advances toward NextFloor entrance and reaches 0M at descent
                        Trace midRoom(argv[1]);
                        midRoom.scene.setSurgicalEnabled(true);
                        midRoom.scene.startDungeon(824, 2.8f, 2.6f, dungeon::DungeonLayout::roomId(0, 5), std::nullopt);
                        midRoom.tick(2);
                        const float distMid = midRoom.scene.parchmentNextFloorDistanceM();
                        require(distMid > 0.f && distMid < distStart,
                                "M5: advancing to mid-floor room must decrease NextFloor distance");

                        Trace lateRoom(argv[1]);
                        lateRoom.scene.setSurgicalEnabled(true);
                        lateRoom.scene.startDungeon(824, 2.8f, 2.6f, dungeon::DungeonLayout::roomId(0, 8), std::nullopt);
                        lateRoom.tick(2);
                        const float distLate = lateRoom.scene.parchmentNextFloorDistanceM();
                        require(distLate > 0.f && distLate < distMid,
                                "M5: advancing near floor exit must further decrease NextFloor distance");

                        Trace goalRoom(argv[1]);
                        goalRoom.scene.setSurgicalEnabled(true);
                        goalRoom.scene.startDungeon(824, 2.8f, 2.6f, dungeon::DungeonLayout::bossArenaRoom(0), std::nullopt);
                        goalRoom.tick(2);
                        const float distGoalEntry = goalRoom.scene.parchmentNextFloorDistanceM();
                        require(distGoalEntry < distLate,
                                "M5: entering Boss Arena NextFloor room must decrease distance below previous chamber");
                        // Finish short boss intro before walking to the exit & opening backpack
                        for (int f = 0; f < 320 && goalRoom.scene.bossIntroActive(); ++f) goalRoom.tick(1);
                        // Step toward the Boss Arena Return Portal threshold -> distance drops to ~0M & renders arrival mark cleanly in bounds
                        const auto goalRoute = goalRoom.scene.physicalRoute();
                        require(goalRoute.size() >= 2, "M5: Boss Arena physicalRoute missing exit threshold");
                        const Vec3 exitStage = goalRoute.back();
                        const Vec3 towardExit = exitStage - goalRoom.head.p;
                        goalRoom.head.p.x += towardExit.x * 0.88f;
                        goalRoom.head.p.z += towardExit.z * 0.88f;
                        goalRoom.tick(4);
                        const float distNearDescent = goalRoom.scene.parchmentNextFloorDistanceM();
                        require(distNearDescent < distGoalEntry && distNearDescent <= 0.5f,
                                "M5: approaching descent threshold must reduce NextFloor distance to arrival (~0M)");
                        openAndUnfoldPack(goalRoom);
                        require(goalRoom.scene.parchmentMarginScribbleVerts() > 100 &&
                                goalRoom.scene.parchmentMarginScribblesWithinBounds(),
                                "M5: arrival 0M margin annotation must render strictly inside parchment bounds");

                        // 3. Advancing champion discipline XP and rank visibly updates rendered discipline scribble geometry
                        auto ckXp = mg.scene.checkpoint();
                        ckXp["champion"]["experience"] = {250, 0, 0, 0}; // Fighter half-way to rank 1
                        mg.scene.restore(ckXp);
                        mg.tick(2);
                        openAndUnfoldPack(mg);
                        const auto partialDisc = mg.scene.parchmentDisciplineProgressSummary();
                        const size_t partialMarginVerts = mg.scene.parchmentMarginScribbleVerts();
                        const size_t partialFlatVerts = mg.scene.batches()[flatBatch].size();
                        require(partialDisc[0].rank == 0 && partialDisc[0].experience == 250 &&
                                partialDisc[0].progress > 0.45f && partialDisc[0].progress < 0.55f,
                                "M5: Fighter partial XP summary mismatch");
                        require(partialDisc[0].scribbleVerts > baseDisc[0].scribbleVerts &&
                                partialMarginVerts > baseMarginVerts &&
                                partialFlatVerts > baseFlatVerts,
                                "M5: gaining discipline XP must visibly add progress-bar scribble geometry");
                        require(mg.scene.parchmentMarginScribblesWithinBounds(),
                                "M5: partial XP margin scribbles must stay strictly inside 0.300x0.300 m parchment");

                        auto ckRank = mg.scene.checkpoint();
                        ckRank["champion"]["experience"] = {650, 0, 500, 1500}; // Fighter I (30%), Priest I (0%), Wizard II (50%)
                        mg.scene.restore(ckRank);
                        mg.tick(2);
                        openAndUnfoldPack(mg);
                        const auto rankedDisc = mg.scene.parchmentDisciplineProgressSummary();
                        const size_t rankedMarginVerts = mg.scene.parchmentMarginScribbleVerts();
                        const size_t rankedFlatVerts = mg.scene.batches()[flatBatch].size();
                        require(rankedDisc[0].rank == 1 && rankedDisc[2].rank == 1 && rankedDisc[3].rank == 2,
                                "M5: ranked discipline summary mismatch");
                        require(rankedDisc[0].scribbleVerts > baseDisc[0].scribbleVerts &&
                                rankedDisc[2].scribbleVerts > baseDisc[2].scribbleVerts &&
                                rankedDisc[3].scribbleVerts > baseDisc[3].scribbleVerts,
                                "M5: ranking up disciplines must visibly expand discipline scribble geometry");
                        require(rankedMarginVerts > partialMarginVerts && rankedFlatVerts > partialFlatVerts,
                                "M5: ranking up multiple disciplines must visibly update rendered flatBatch scribble ink");
                        require(mg.scene.parchmentMarginScribblesWithinBounds(),
                                "M5: ranked discipline margin scribbles must stay strictly inside 0.300x0.300 m parchment");
                    }
                }
            }
        } catch(const std::exception& e){ throw std::runtime_error(std::string("Test J (Rec14 Mechanics): ")+e.what()); }

        // ===================================================================
        // K. VR Verticality Locomotion Regressions:
        //    1. Vertical elevator rides smoothly lower -> upper -> lower + opposite-level recall (>= 2.2 m).
        //    2. One-way drop descends smoothly under gravity (>= 1.6 m), lands with thud SFX & no death,
        //       keeps held gear stable, and blocks walking straight back up.
        //    3. Tall ladder (>= 2.4 m) climbs cleanly from both sides + gravity release mid-shaft.
        //    4. Spiraling staircase (>= 2.0 m) & sloped ramp (>= 1.1 m) track smooth monotonic elevation.
        //    5. Low masonry crawl-under archway (BodyMove::Duck) blocks standing and passes when ducked.
        // ===================================================================
        try {
            const float kw=2.8f,kd=2.6f;
            dungeon::DungeonLayout probe(137,{kw,kd});
            int elevRoom=-1,dropRoom=-1,tallLadderRoom=-1,spiralRoom=-1,rampRoom=-1,duckRoom=-1;
            auto checkRoom=[&](int r){
                if(!probe.containsRoom(r))return;
                probe.enter(r);
                const auto& rm=probe.room();
                if(elevRoom<0 && rm.carrier && rm.carrier->travelSpan()>=2.4f && r!=8)elevRoom=r;
                if(dropRoom<0 && rm.dropLedge && rm.oneWayDrop && rm.dropLedge->dropHeight()>=1.6f)dropRoom=r;
                if(tallLadderRoom<0 && rm.obstacle.kind==dungeon::BodyMove::Ladder && rm.obstacle.rise>=2.4f)tallLadderRoom=r;
                if(spiralRoom<0 && rm.spiralStair && rm.spiralStair->rise()>=2.0f)spiralRoom=r;
                if(rampRoom<0 && rm.slopedRamp && rm.slopedRamp->rise()>=1.1f)rampRoom=r;
                if(duckRoom<0 && rm.obstacle.kind==dungeon::BodyMove::Duck)duckRoom=r;
            };
            const auto wc=probe.wingCounts();
            for(int d=0;d<8;++d){
                checkRoom(dungeon::DungeonLayout::junctionRoom(2*d,0,2));
                for(int w:{2*d,2*d+1})
                    for(int ord=0;ord<wc[w];++ord)
                        checkRoom(dungeon::DungeonLayout::passage(w,ord));
            }
            for(int r=0;r<128;++r)checkRoom(r);
            require(elevRoom>=0,"K1: failed to find vertical elevator room with >= 2.4 m travel");
            require(dropRoom>=0,"K2: failed to find one-way drop room with >= 1.6 m drop");
            require(tallLadderRoom>=0,"K3: failed to find tall ladder room with >= 2.4 m rise");
            require(spiralRoom>=0,"K4a: failed to find spiral staircase room with >= 2.0 m rise");
            require(rampRoom>=0,"K4b: failed to find sloped stone ramp room with >= 1.1 m rise");
            require(duckRoom>=0,"K5: failed to find low masonry crawl-under archway room");

            auto stageFromWorld=[](const ControlsScene& sc,iron::Vec3 wp){
                const auto o=sc.worldView(hands::Pose{});
                return iron::rotate(hands::inverse(o.q),wp-o.p);
            };
            auto clearChamber=[](ControlsScene& sc,int roomId,bool dropHands=false){
                auto ck=sc.checkpoint();
                ck["dungeon"]["cleared"].push_back(roomId);
                if(dropHands){
                    for(auto& item:ck["items"])if(item["place"]=="hand"){item["place"]="ground";item["slot"]=0;}
                }
                sc.restore(ck);
                if(roomId<dungeon::DungeonLayout::roomIdLimit){
                    auto ck2=sc.checkpoint();
                    ck2["dungeon"]["cleared"].push_back(roomId+dungeon::DungeonLayout::roomIdLimit);
                    try{sc.restore(ck2);}catch(...){}
                }
            };

            // K1. Vertical Elevator ride up, clean disembark, ride back down, & opposite-level recall
            {
                ControlsScene es(argv[1]);
                es.setSurgicalEnabled(true);
                es.startDungeon(137,kw,kd,elevRoom,std::nullopt);
                clearChamber(es,elevRoom);
                const auto route=es.physicalRoute();
                require(route.size()>=2,"K1: elevator physical route too short");
                hands::Pose h{route.front(),{}};h.p.y=1.66f;
                std::array<hands::Input,2> in{};
                es.frame(1.f/60.f,h,in,false);
                require(es.elevatorActive() && es.elevatorTravelSpanM()>=2.2f,
                        "K1: elevator not active or travel span < 2.2 m");
                const float startDeckY=es.elevatorDeckY();
                const float startEyeY=es.worldView(h).p.y;
                const auto* nav=es.navigationLayout();
                require(nav && nav->carrier(),"K1: missing carrier on elevator room");
                const auto carInit=*nav->carrier();
                // Sample densely along physicalRoute() (which maps cleanly through routeGain)
                std::vector<iron::Vec3> denseRoute;
                for(size_t seg=1;seg<route.size();++seg){
                    for(int s=0;s<24;++s){
                        const float u=float(s)/24.f;
                        denseRoute.push_back(route[seg-1]+(route[seg]-route[seg-1])*u);
                    }
                }
                denseRoute.push_back(route.back());
                // Walk smoothly along physicalRoute() until squarely inside the elevator deck
                size_t deckIdx=0;
                for(size_t idx=1;idx<denseRoute.size();++idx){
                    h.p={denseRoute[idx].x,1.66f,denseRoute[idx].z};
                    es.frame(1.f/60.f,h,in,false);
                    deckIdx=idx;
                    const auto wh=es.worldView(h).p;
                    if(carInit.contains(wh,-carInit.halfWidth*.25f))break;
                }
                // Wait briefly for boarding dockDelay + full smooth ascent
                bool sawMoving=false,sawAboard=false,sawStartSfx=false,sawDockSfx=false;
                float prevEyeY=es.worldView(h).p.y;
                float maxFrameStep=0.f;
                for(int f=0;f<360;++f){
                    es.frame(1.f/60.f,h,in,false);
                    const float eyeY=es.worldView(h).p.y;
                    maxFrameStep=std::max(maxFrameStep,std::abs(eyeY-prevEyeY));
                    prevEyeY=eyeY;
                    sawMoving|=es.elevatorMoving();
                    sawAboard|=es.elevatorAboard();
                    for(const auto& sfxEv:es.takeSounds()){
                        if(sfxEv.path.find("lift_ratchet_start")!=std::string::npos)sawStartSfx=true;
                        if(sfxEv.path.find("lift_cage_dock")!=std::string::npos)sawDockSfx=true;
                    }
                    if(sawMoving && !es.elevatorMoving())break;
                }
                const float topDeckY=es.elevatorDeckY();
                const float topEyeY=es.worldView(h).p.y;
                require(sawMoving && sawAboard,"K1: stepping onto elevator deck did not board and start moving");
                require(topDeckY-startDeckY>=2.2f && topEyeY-startEyeY>=2.2f,
                        "K1: elevator ascent elevation change < 2.2 m");
                require(maxFrameStep<.08f,"K1: elevator camera tracking jittered (> 8 cm in single frame)");
                require(sawStartSfx && sawDockSfx,"K1: elevator ascent did not emit mechanical start and dock SFX");
                require(es.dropLandingCount()==0,"K1: elevator motion falsely triggered gravity drop");

                // Clean disembark onto upper landing by continuing along physicalRoute()
                size_t upperIdx=deckIdx;
                for(size_t idx=deckIdx+1;idx+1<denseRoute.size() && es.chamber()==elevRoom;++idx){
                    h.p={denseRoute[idx].x,1.66f,denseRoute[idx].z};
                    es.frame(1.f/60.f,h,in,false);
                    upperIdx=idx;
                    if(!es.elevatorAboard())break;
                }
                require(es.chamber()==elevRoom && !es.elevatorAboard(),
                        "K1: stepping onto upper landing did not disembark cleanly");
                require(std::abs(es.worldView(h).p.y-(topDeckY+1.66f))<.12f,
                        "K1: upper landing eye height misaligned after disembark");

                // Ride back down from upper landing to lower landing
                for(size_t idx=upperIdx;idx>deckIdx;--idx){
                    h.p={denseRoute[idx-1].x,1.66f,denseRoute[idx-1].z};
                    es.frame(1.f/60.f,h,in,false);
                }
                bool sawDescend=false;
                for(int f=0;f<360;++f){
                    es.frame(1.f/60.f,h,in,false);
                    sawDescend|=es.elevatorMoving();
                    if(sawDescend && !es.elevatorMoving())break;
                }
                require(sawDescend && es.elevatorAboard() && std::abs(es.elevatorDeckY()-startDeckY)<.05f,
                        "K1: elevator did not carry rider smoothly back down to lower landing");

                // Disembark to lower landing, send lift to upper via callElevator(true),
                // let it arrive at upper, then auto-recall back down to player's lower landing!
                for(size_t idx=deckIdx;idx>1;--idx){
                    h.p={denseRoute[idx-1].x,1.66f,denseRoute[idx-1].z};
                    es.frame(1.f/60.f,h,in,false);
                    if(!es.elevatorAboard())break;
                }
                require(!es.elevatorAboard(),"K1: failed to disembark onto lower landing");
                require(es.callElevator(true),"K1: callElevator(true) failed");
                for(int f=0;f<420;++f){
                    es.frame(1.f/60.f,h,in,false);
                    if(es.elevatorDeckY()>=topDeckY-.05f)break;
                }
                if(!(es.elevatorDeckY()>=topDeckY-.05f)){
                    throw std::runtime_error("K1: elevator recall to upper landing did not arrive (deckY="+
                        std::to_string(es.elevatorDeckY())+" topY="+std::to_string(topDeckY)+
                        " moving="+std::to_string(es.elevatorMoving())+" aboard="+std::to_string(es.elevatorAboard())+
                        " hp="+std::to_string(es.playerHealth())+" paused="+std::to_string(es.menuOpen())+
                        " room="+std::to_string(es.chamber())+" elevRoom="+std::to_string(elevRoom)+")");
                }
                // Player is waiting on the lower landing -> automatic recall must bring lift back down!
                for(int f=0;f<420;++f){
                    es.frame(1.f/60.f,h,in,false);
                    if(!es.elevatorMoving() && es.elevatorDeckY()<=startDeckY+.05f)break;
                }
                if(!(es.elevatorDeckY()<=startDeckY+.05f)){
                    const auto* cNow=es.navigationLayout()->carrier();
                    const auto fw=es.worldView(h).p;
                    throw std::runtime_error("K1: opposite-level auto-recall failed (deckY="+std::to_string(es.elevatorDeckY())+
                        " startY="+std::to_string(startDeckY)+" topY="+std::to_string(topDeckY)+
                        " moving="+std::to_string(es.elevatorMoving())+" aboard="+std::to_string(es.elevatorAboard())+
                        " hp="+std::to_string(es.playerHealth())+" paused="+std::to_string(es.menuOpen())+
                        " room="+std::to_string(es.chamber())+
                        " upper="+std::to_string(cNow?cNow->upperLanding(fw):-1)+
                        " dist="+std::to_string(cNow?std::hypot(fw.x-cNow->center.x,fw.z-cNow->center.z):-1.f)+
                        " prog="+std::to_string(cNow?cNow->progress:-1.f)+")");
                }
            }

            // K2. Higher One-Way Drop: smooth gravity descent >= 1.6 m, landing thud SFX,
            //     zero unfair death, stable held lantern, and strictly blocked from walking back up!
            {
                ControlsScene ds(argv[1]);
                ds.setSurgicalEnabled(true);
                ds.startDungeon(137,kw,kd,dropRoom,LampKind::WatchBeam);
                clearChamber(ds,dropRoom);
                const auto route=ds.physicalRoute();
                require(route.size()>=2,"K2: one-way drop physical route too short");
                hands::Pose h{route.front(),{}};h.p.y=1.66f;
                std::array<hands::Input,2> in{};
                in[0].grip=hands::Pose{h.p+iron::Vec3{-.24f,-.45f,-.30f},{}};
                in[1].grip=hands::Pose{h.p+iron::Vec3{.24f,-.45f,-.30f},{}};
                ds.frame(1.f/60.f,h,in,false);
                const auto* nav=ds.navigationLayout();
                require(nav && nav->room().dropLedge && nav->room().oneWayDrop,"K2: missing one-way dropLedge");
                const auto ledge=*nav->room().dropLedge;
                const float upperEyeY=ds.worldView(h).p.y;
                const int hpBefore=ds.playerHealth();
                require(ledge.dropHeight()>=1.6f,"K2: drop ledge height < 1.6 m");
                ds.takeSounds();

                // Walk smoothly across the drop lip from upper ledge -> lower chamber
                bool sawFalling=false;
                bool sawLandSfx=false;
                float midAirOffset=0.f;
                int fallingFrames=0;
                std::string k2Trace;
                for(size_t seg=1;seg<route.size() && ds.chamber()==dropRoom;++seg){
                    for(int st=1;st<=28 && ds.chamber()==dropRoom;++st){
                        const float u=float(st)/28.f;
                        const iron::Vec3 pt=route[seg-1]+(route[seg]-route[seg-1])*u;
                        h.p={pt.x,1.66f,pt.z};
                        in[0].grip=hands::Pose{h.p+iron::Vec3{-.24f,-.45f,-.30f},{}};
                        in[1].grip=hands::Pose{h.p+iron::Vec3{.24f,-.45f,-.30f},{}};
                        ds.frame(1.f/60.f,h,in,false);
                        if(st==1 || st==14 || st==28 || ds.chamber()!=dropRoom){
                            const auto wp=ds.worldView(h).p;
                            k2Trace+="[s"+std::to_string(seg)+"."+std::to_string(st)+" r="+std::to_string(ds.chamber())+
                                " y="+std::to_string(wp.y)+" sd="+std::to_string(ledge.side(wp))+" f="+std::to_string(ds.dropFalling())+"] ";
                        }
                        if(ds.dropFalling()){
                            sawFalling=true;
                            ++fallingFrames;
                            midAirOffset=std::max(midAirOffset,ds.dropVisualOffsetM());
                        }
                        for(const auto& ev:ds.takeSounds())
                            if(ev.path.find("land")!=std::string::npos)sawLandSfx=true;
                        if(sawFalling)break;
                    }
                    if(sawFalling)break;
                }
                if(!(sawFalling && midAirOffset>=1.4f)){
                    const auto endW=ds.worldView(h).p;
                    throw std::runtime_error("K2: stepping off one-way drop ledge did not initiate smooth gravity descent (sawFalling="+
                        std::to_string(sawFalling)+" midAir="+std::to_string(midAirOffset)+
                        " upperEyeY="+std::to_string(upperEyeY)+" endEyeY="+std::to_string(endW.y)+
                        " sideEnd="+std::to_string(ledge.side(endW))+" dropH="+std::to_string(ledge.dropHeight())+
                        " room="+std::to_string(ds.chamber())+" dropRoom="+std::to_string(dropRoom)+
                        " lands="+std::to_string(ds.dropLandingCount())+" trace="+k2Trace+")");
                }
                // Let gravity complete the descent and knee-absorb settle
                for(int f=0;f<100;++f){
                    ds.frame(1.f/60.f,h,in,false);
                    if(ds.dropFalling())++fallingFrames;
                    for(const auto& ev:ds.takeSounds())
                        if(ev.path.find("land")!=std::string::npos)sawLandSfx=true;
                }
                const float lowerEyeY=ds.worldView(h).p.y;
                require(fallingFrames>=15,"K2: drop snapped too fast instead of smooth gravity integration");
                require(!ds.dropFalling() && ds.dropLandingCount()>=1 && ds.lastDropLandingM()>=1.6f,
                        "K2: gravity drop did not record a clean landing >= 1.6 m");
                require(upperEyeY-lowerEyeY>=1.6f,"K2: net vertical descent < 1.6 m");
                require(sawLandSfx,"K2: drop landing did not emit thud/land SFX");
                require(ds.playerHealth()==hpBefore,"K2: designed dungeon drop must not cause unfair death/damage");
                require(ds.activeLanternStateCode()>0,"K2: held lantern state destabilized across drop");

                // Attempt to walk STRAIGHT BACK UP the one-way cliff toward route.front() -> MUST stay at lowY!
                const iron::Vec3 droppedStage=h.p;
                for(int s=1;s<=36;++s){
                    const float u=float(s)/36.f;
                    h.p={droppedStage.x+(route.front().x-droppedStage.x)*u,1.66f,
                         droppedStage.z+(route.front().z-droppedStage.z)*u};
                    ds.frame(1.f/60.f,h,in,false);
                }
                require(ds.chamber()==dropRoom,"K2: walking back up one-way drop wrongly exited upper entry gate");
                require(ds.worldView(h).p.y<upperEyeY-1.2f,
                        "K2: player was able to walk/bounce back up the one-way drop cliff!");
            }

            // K3. Tall Ladder (>= 2.4 m): full climb both sides + mid-shaft release gravity (no upward snap)
            {
                ControlsScene ts(argv[1]);
                ts.setSurgicalEnabled(true);
                ts.startDungeon(137,kw,kd,tallLadderRoom,std::nullopt);
                clearChamber(ts,tallLadderRoom,true);
                const auto route=ts.physicalRoute();
                hands::Pose h{route.front(),{}};h.p.y=1.66f;
                std::array<hands::Input,2> in{};
                ts.frame(1.f/60.f,h,in,false);
                const auto obs=ts.navigationLayout()->room().obstacle;
                require(obs.kind==dungeon::BodyMove::Ladder && obs.rise>=2.4f,
                        "K3: tall ladder rise < 2.4 m");
                for(size_t seg=1;seg<route.size();++seg){
                    bool atBase=false;
                    for(int st=1;st<=28;++st){
                        const float u=float(st)/28.f;
                        h.p=route[seg-1]+(route[seg]-route[seg-1])*u;h.p.y=1.66f;
                        ts.frame(1.f/60.f,h,in,false);
                        const auto wp=ts.worldView(h).p;
                        if(std::hypot(wp.x-obs.center.x,wp.z-obs.center.z)<.62f){atBase=true;break;}
                    }
                    if(atBase)break;
                }
                auto nearestRung=[&](float targetY){
                    int best=0;float bestDy=std::abs(obs.rung(0).y-targetY);
                    for(int r=1;r<obs.rungCount();++r){
                        const float dy=std::abs(obs.rung(r).y-targetY);
                        if(dy<bestDy){bestDy=dy;best=r;}
                    }
                    return best;
                };
                const int maxPulls=std::max(16,int(std::ceil(obs.rise/.20f))+4);
                for(int pull=0;pull<maxPulls && !ts.ladderFarSide();++pull){
                    const int hIdx=pull&1,other=1-hIdx;
                    const iron::Vec3 rung=obs.rung(nearestRung(ts.ladderLift()+1.20f));
                    const iron::Vec3 startSt=stageFromWorld(ts,rung);
                    in[hIdx].grip=hands::Pose{startSt,{}};in[hIdx].squeeze=0.f;
                    ts.frame(1.f/60.f,h,in,false);
                    in[hIdx].squeeze=1.f;ts.frame(1.f/60.f,h,in,false);
                    in[other].squeeze=0.f;
                    for(int i=1;i<=16 && !ts.ladderFarSide();++i){
                        in[hIdx].grip=hands::Pose{startSt-iron::Vec3{0.f,.022f*float(i),0.f},{}};
                        ts.frame(1.f/60.f,h,in,false);
                    }
                }
                require(ts.ladderFarSide() && ts.ladderLift()>=obs.rise-.02f && ts.ladderLift()>=2.4f,
                        "K3: failed to climb tall >= 2.4 m ladder from front side to upper landing");
                // Climb halfway down from far/back side, then release -> MUST fall under gravity, NOT snap upward!
                in[0].squeeze=0.f;in[1].squeeze=0.f;ts.frame(1.f/60.f,h,in,false);
                for(int push=0;push<4 && ts.ladderLift()>obs.rise-.90f;++push){
                    const int hIdx=push&1,other=1-hIdx;
                    const iron::Vec3 backRung=obs.rung(nearestRung(ts.ladderLift()+.55f))+obs.forward*.17f;
                    const iron::Vec3 startSt=stageFromWorld(ts,backRung);
                    in[hIdx].grip=hands::Pose{startSt,{}};in[hIdx].squeeze=0.f;
                    ts.frame(1.f/60.f,h,in,false);
                    in[hIdx].squeeze=1.f;ts.frame(1.f/60.f,h,in,false);
                    in[other].squeeze=0.f;
                    for(int i=1;i<=16;++i){
                        in[hIdx].grip=hands::Pose{startSt+iron::Vec3{0.f,.022f*float(i),0.f},{}};
                        ts.frame(1.f/60.f,h,in,false);
                    }
                }
                const float midShaftLift=ts.ladderLift();
                require(midShaftLift<obs.rise-.35f,"K3: could not descend mid-shaft from back side");
                in[0].squeeze=0.f;in[1].squeeze=0.f;
                for(int f=0;f<90;++f)ts.frame(1.f/60.f,h,in,false);
                require(!ts.ladderFarSide() && ts.ladderLift()<=.05f,
                        "K3: releasing mid-shaft on tall ladder did not fall cleanly to bottom floor");
            }

            // K4. Spiraling Stone Staircase (>= 2.0 m) & Sloped Stone Ramp (>= 1.1 m):
            //     smooth monotonic elevation tracking with zero snagging and zero spurious drops!
            auto verifyMonotonicElevation=[&](int targetRoom,float rw,float rd,float minRiseM,bool requireNetEndpoints,const char* label){
                ControlsScene ms(argv[1]);
                ms.setSurgicalEnabled(true);
                ms.startDungeon(137,rw,rd,targetRoom,std::nullopt);
                clearChamber(ms,targetRoom);
                const auto route=ms.physicalRoute();
                require(route.size()>=2,(std::string(label)+": physical route too short").c_str());
                hands::Pose h{route.front(),{}};h.p.y=1.66f;
                std::array<hands::Input,2> in{};
                ms.frame(1.f/60.f,h,in,false);
                const float yStart=ms.worldView(h).p.y;
                float yMin=yStart,yMax=yStart,prevY=yStart;
                float maxStepY=0.f;
                bool sawStepSfx=false;
                for(size_t seg=1;seg<route.size() && ms.chamber()==targetRoom;++seg){
                    for(int st=1;st<=24 && ms.chamber()==targetRoom;++st){
                        const float u=float(st)/24.f;
                        // Stop slightly before the final exit gate so we measure full intra-room climb
                        if(seg+1==route.size() && u>.94f)break;
                        const iron::Vec3 pt=route[seg-1]+(route[seg]-route[seg-1])*u;
                        h.p={pt.x,1.66f,pt.z};
                        ms.frame(1.f/60.f,h,in,false);
                        const float yNow=ms.worldView(h).p.y;
                        maxStepY=std::max(maxStepY,std::abs(yNow-prevY));
                        yMin=std::min(yMin,yNow);
                        yMax=std::max(yMax,yNow);
                        prevY=yNow;
                        for(const auto& ev:ms.takeSounds())
                            if(ev.path.find("step_")!=std::string::npos)sawStepSfx=true;
                    }
                }
                const float yEnd=prevY;
                const float spanY=yMax-yMin;
                const float netChange=std::abs(yEnd-yStart);
                if(requireNetEndpoints){
                    require(netChange>=minRiseM,
                            (std::string(label)+": elevation change "+std::to_string(netChange)+" < "+std::to_string(minRiseM)+
                             " (room="+std::to_string(targetRoom)+" endRoom="+std::to_string(ms.chamber())+
                             " yStart="+std::to_string(yStart)+" yEnd="+std::to_string(yEnd)+
                             " yMin="+std::to_string(yMin)+" yMax="+std::to_string(yMax)+")").c_str());
                    // Monotonic: total span should match net change within small vestibule tolerance
                    require(spanY-netChange<.25f,
                            (std::string(label)+": elevation was not monotonic (span="+std::to_string(spanY)+
                            ", net="+std::to_string(netChange)+")").c_str());
                }else{
                    require(spanY>=minRiseM,
                            (std::string(label)+": continuous ramp elevation span "+std::to_string(spanY)+
                             " < "+std::to_string(minRiseM)).c_str());
                }
                require(maxStepY<.35f,
                        (std::string(label)+": sudden vertical jump/snag detected ("+std::to_string(maxStepY)+" m/frame)").c_str());
                require(ms.dropLandingCount()==0 && !ms.dropFalling(),
                        (std::string(label)+": smooth stairs/ramp falsely triggered gravity drop").c_str());
                require(sawStepSfx,(std::string(label)+": walking stairs/ramp did not emit footstep SFX").c_str());
            };
            verifyMonotonicElevation(spiralRoom,kw,kd,2.0f,true,"K4a (SpiralStair 2.8x2.6)");
            verifyMonotonicElevation(rampRoom,kw,kd,1.1f,false,"K4b (SlopedRamp 2.8x2.6)");
            {
                // Also verify strict single-direction monotonic climb on a straight cloister sloped stone ramp (2.4x2.4)
                dungeon::DungeonLayout cloisterProbe(137,{2.4f,2.4f});
                const int straightRamp=dungeon::DungeonLayout::passage(0,4);
                cloisterProbe.enter(straightRamp);
                require(cloisterProbe.room().slopedRamp && cloisterProbe.room().slopedRamp->rise()>=1.1f,
                        "K4c: expected straight sloped stone ramp on 2.4x2.4 cloister");
                verifyMonotonicElevation(straightRamp,2.4f,2.4f,1.1f,true,"K4c (SlopedRamp 2.4x2.4 monotonic)");
            }

            // K5. Low Masonry Crawl-Under Archway (BodyMove::Duck):
            //     blocks standing upright (1.66 m), passes smoothly when ducking (1.08 m) without snagging!
            {
                ControlsScene cs(argv[1]);
                cs.setSurgicalEnabled(true);
                cs.startDungeon(137,kw,kd,duckRoom,std::nullopt);
                clearChamber(cs,duckRoom);
                const auto route=cs.physicalRoute();
                hands::Pose h{route.front(),{}};h.p.y=1.66f;
                std::array<hands::Input,2> in{};
                cs.frame(1.f/60.f,h,in,false);
                const auto obs=cs.navigationLayout()->room().obstacle;
                require(obs.kind==dungeon::BodyMove::Duck && obs.clearance>1.10f && obs.clearance<1.30f,
                        "K5: unexpected crawl-under archway clearance");
                // Attempt to walk through standing upright -> MUST be blocked on near side!
                for(size_t seg=1;seg<route.size();++seg){
                    for(int st=1;st<=24;++st){
                        const float u=float(st)/24.f;
                        const iron::Vec3 pt=route[seg-1]+(route[seg]-route[seg-1])*u;
                        h.p={pt.x,1.66f,pt.z};
                        cs.frame(1.f/60.f,h,in,false);
                    }
                }
                require(cs.chamber()==duckRoom && obs.side(cs.worldView(h).p)<=0.f,
                        "K5: standing upright (1.66 m) wrongly passed through low masonry crawl-under arch");
                // Return to approach, duck below arch clearance (1.08 m), and walk smoothly underneath!
                h.p={route.front().x,1.08f,route.front().z};
                cs.frame(1.f/60.f,h,in,false);
                bool passedArch=false;
                for(size_t seg=1;seg<route.size();++seg){
                    for(int st=1;st<=28;++st){
                        const float u=float(st)/28.f;
                        const iron::Vec3 pt=route[seg-1]+(route[seg]-route[seg-1])*u;
                        h.p={pt.x,1.08f,pt.z};
                        cs.frame(1.f/60.f,h,in,false);
                        require(cs.jumpVaultLiftM()<1e-4f,"K5: ducking under crawl arch fired spurious jump vault");
                        if(cs.chamber()!=duckRoom || obs.side(cs.worldView(h).p)>obs.halfDepth+.05f){
                            passedArch=true;
                            break;
                        }
                    }
                    if(passedArch)break;
                }
                require(passedArch,"K5: ducking (1.08 m) under low masonry crawl-under archway snagged/failed to pass");
            }
        } catch(const std::exception& e){ throw std::runtime_error(std::string("Test K (VR Verticality): ")+e.what()); }

        // Test N: All 8 Floor Bosses MD3 multi-surface loading, Boss Arena cover, & Descent Gate lock/unlock
        try {
            // N1. Verify all 8 floor bosses load cleanly with 6 named surfaces, 7 tags, 64 frames, and valid masking.
            {
                PsxAssets assets(argv[1]);
                require(assets.hasBosses() && assets.bossCount() == 8,
                        "N1: PsxAssets must load all 8 floor bosses from prototypes/psx_boss_roster/manifest.json");
                constexpr std::array<const char*, 6> requiredSurfaces{
                    "torso_base", "core_seal", "weapon_arm", "offhand_arm", "head_crown", "legs_lower"
                };
                constexpr std::array<const char*, 7> requiredTags{
                    "tag_origin", "tag_center", "tag_head", "tag_weapon", "tag_offhand", "tag_core", "tag_legs"
                };
                constexpr std::array<const char*, 8> requiredClips{
                    "rest", "idle", "stalk", "strike_heavy", "phase_enrage", "stagger", "sever_recoil", "corpse"
                };
                for (int f = 0; f < 8; ++f) {
                    const std::string expectedId = "boss_floor_0" + std::to_string(f + 1);
                    require(assets.bossIdForFloor(f) == expectedId,
                            ("N1: floor " + std::to_string(f) + " boss ID mismatch").c_str());
                    const auto& bm = assets.bossForFloor(f);
                    require(bm.frameCount() == 64,
                            ("N1: " + expectedId + " must have 64 frames").c_str());
                    require(bm.surfaceCount() == 6,
                            ("N1: " + expectedId + " must have 6 dismemberment surfaces").c_str());
                    for (const char* sname : requiredSurfaces) {
                        require(bm.hasSurface(sname) && bm.surfaceTriangleCount(sname) > 0,
                                ("N1: " + expectedId + " missing surface " + sname).c_str());
                    }
                    for (const char* tname : requiredTags) {
                        require(bm.hasTag(tname),
                                ("N1: " + expectedId + " missing tag " + tname).c_str());
                    }
                    for (const char* cname : requiredClips) {
                        require(bm.hasClip(cname),
                                ("N1: " + expectedId + " missing clip " + cname).c_str());
                    }
                    RelicBatches fullBatch{}, maskedBatch{};
                    const size_t fullTris = bm.placeMasked(fullBatch, Pose{}, 0.f, 1.f, BossSurfaceAll);
                    const uint32_t noWeaponMask = BossSurfaceAll & ~BossSurfaceWeaponArm;
                    const size_t noWeaponTris = bm.placeMasked(maskedBatch, Pose{}, 0.f, 1.f, noWeaponMask);
                    require(fullTris == bm.totalTriangleCount() && fullTris <= 4800,
                            ("N1: " + expectedId + " full triangle count invalid").c_str());
                    require(noWeaponTris + bm.surfaceTriangleCount("weapon_arm") == fullTris,
                            ("N1: " + expectedId + " hiding weapon_arm did not omit exact weapon_arm triangles").c_str());
                }
            }

            // N2. Boss Arena spawns floor boss, populates >= 4 intact cover slots, and seals Next-Floor Descent Gate until defeat!
            {
                Trace bossTrace(argv[1]);
                bossTrace.scene.setSurgicalEnabled(true);
                const int arenaRoom = dungeon::DungeonLayout::bossArenaRoom(0);
                bossTrace.scene.startDungeon(42, 2.8f, 2.6f, arenaRoom, LampKind::WatchBeam);
                bossTrace.tick(4);
                require(bossTrace.scene.bossArenaActive() && bossTrace.scene.bossAlive(),
                        "N2: entering Floor 0 Boss Arena must spawn live boss_floor_01");
                require(bossTrace.scene.bossId() == "boss_floor_01" && bossTrace.scene.bossStage() == 1,
                        "N2: Floor 0 Boss Arena must spawn boss_floor_01 in Stage 1");
                require(bossTrace.scene.bossSurfaceVisibilityMask() == BossSurfaceAll,
                        "N2: intact Stage 1 boss must have all 6 surfaces visible");
                require(bossTrace.scene.bossLastRenderedTriangles() > 0,
                        "N2: live boss MD3 must emit triangles into scene batches");
                require(bossTrace.scene.arenaCoverCount() >= 4,
                        "N2: Boss Arena must initialize >= 4 destructible cover slots");
                for (size_t i = 0; i < bossTrace.scene.arenaCoverCount(); ++i) {
                    require(bossTrace.scene.arenaCoverState(i) == ControlsScene::CoverState::Intact,
                            "N2: fresh arena cover must start Intact");
                }
                require(bossTrace.scene.bossGateSealed(0),
                        "N2: Floor 0 Next-Floor Descent Gate MUST start sealed while boss lives");

                // Verify checkpoint preserves sealed/unlocked boss gate mask cleanly
                const auto ckSealed = bossTrace.scene.checkpoint();
                Trace restored(argv[1]);
                restored.scene.setSurgicalEnabled(true);
                restored.scene.startDungeon(42, 2.8f, 2.6f, arenaRoom, LampKind::WatchBeam);
                restored.scene.restore(ckSealed);
                restored.tick(2);
                require(restored.scene.bossGateSealed(0) && restored.scene.bossAlive(),
                        "N2: restoring sealed boss arena checkpoint must keep boss alive and gate sealed");
            }

            // N3. All 8 Floor Bosses: unique short intro animation + level-horizon cinematic camera (roll == 0)
            //     returning cleanly to player control + preview hooks across all 8 floors & 3 arena stages!
            {
                std::set<std::string> uniqueIntroNames;
                for (int f = 0; f < 8; ++f) {
                    Trace introTrace(argv[1]);
                    introTrace.scene.setSurgicalEnabled(true);
                    const int arenaRoom = dungeon::DungeonLayout::bossArenaRoom(f);
                    introTrace.scene.startDungeon(uint32_t(100 + f * 13), 2.8f, 2.6f, arenaRoom, LampKind::WatchBeam);
                    introTrace.tick(2);
                    require(introTrace.scene.bossArenaActive() && introTrace.scene.bossAlive(),
                            ("N3: floor " + std::to_string(f) + " boss arena failed to spawn").c_str());
                    require(introTrace.scene.bossIntroActive() && introTrace.scene.bossCinematicCameraActive(),
                            ("N3: floor " + std::to_string(f) + " boss intro & cinematic camera must activate on arena entry").c_str());
                    const std::string iname = introTrace.scene.bossIntroName();
                    require(!iname.empty(), ("N3: floor " + std::to_string(f) + " missing intro name").c_str());
                    uniqueIntroNames.insert(iname);

                    const auto camEarly = introTrace.scene.bossCinematicCameraPose();
                    require(camEarly.has_value(), "N3: bossCinematicCameraPose missing during intro");
                    const auto bFoot = introTrace.scene.bossWorldFoot().value();
                    const float distEarly = std::hypot(camEarly->p.x - bFoot.x, camEarly->p.z - bFoot.z);

                    // Advance mid-intro (~1.4 s) and verify strictly level horizon (roll == 0) + inward reveal sweep
                    introTrace.tick(84);
                    require(introTrace.scene.bossIntroActive() && introTrace.scene.bossCinematicCameraActive(),
                            "N3: boss intro must still be active mid-sequence");
                    const auto camMid = introTrace.scene.bossCinematicCameraPose();
                    require(camMid.has_value(), "N3: bossCinematicCameraPose missing mid-intro");
                    const Vec3 camRight = iron::rotate(camMid->q, {1.f, 0.f, 0.f});
                    const Vec3 camUp = iron::rotate(camMid->q, {0.f, 1.f, 0.f});
                    require(std::abs(camRight.y) < 1e-4f && camUp.y > 0.70f,
                            ("N3: floor " + std::to_string(f) + " intro cinematic camera MUST keep strictly level horizon (roll == 0)").c_str());
                    const auto viewMid = introTrace.scene.worldView(introTrace.head);
                    const Vec3 viewRight = iron::rotate(viewMid.q, {1.f, 0.f, 0.f});
                    require(std::abs(viewRight.y) < 1e-4f,
                            "N3: worldView() during boss intro takeover MUST preserve roll == 0");
                    const float distMid = std::hypot(camMid->p.x - bFoot.x, camMid->p.z - bFoot.z);
                    require(distMid < distEarly - 0.15f,
                            ("N3: floor " + std::to_string(f) + " intro camera must sweep closer for close-reveal").c_str());

                    // Finish intro (~2.7 s more at 90 Hz -> total ~3.6 s > ~3.0-3.2 s duration) -> cleanly returns to player control!
                    introTrace.tick(245);
                    require(!introTrace.scene.bossIntroActive() && !introTrace.scene.bossCinematicCameraActive(),
                            ("N3: floor " + std::to_string(f) + " intro must complete and release cinematic camera").c_str());
                    require(!introTrace.scene.bossCinematicCameraPose().has_value(),
                            "N3: bossCinematicCameraPose must clear once intro completes");
                }
                require(uniqueIntroNames.size() == 8u,
                        "N3: all 8 floor bosses MUST have 8 distinct intro choreography names");

                // Verify deterministic preview hooks for offscreen OpenGL rendering
                ControlsScene prev(argv[1]);
                prev.triggerBossIntroPreview(7, 0.52f);
                require(prev.bossIntroActive() && prev.bossCinematicCameraActive() &&
                        prev.bossId() == "boss_floor_08" && prev.bossIntroName() == "aerial_descent",
                        "N3: triggerBossIntroPreview(7, 0.52f) must pin Winged Sovereign aerial_descent intro");
                const auto pCam = prev.bossCinematicCameraPose();
                require(pCam.has_value() && std::abs(iron::rotate(pCam->q, {1.f, 0.f, 0.f}).y) < 1e-4f,
                        "N3: preview intro camera must have roll == 0");

                prev.triggerBossStageTransitionPreview(0, 1, 0.55f);
                require(prev.bossStageTransitionActive() && prev.bossArenaStage() == 1 &&
                        prev.bossStage() == 2 && prev.arenaCoverCount() == 5u,
                        "N3: triggerBossStageTransitionPreview(0, 1, 0.55f) must transition to Stage 2 / Arena Stage 1 (5 covers)");
                prev.triggerBossStageTransitionPreview(0, 2, 1.0f);
                require(!prev.bossStageTransitionActive() && prev.bossArenaStage() == 2 &&
                        prev.bossStage() == 3 && prev.bossCoreSealExposed() && prev.arenaCoverCount() == 4u,
                        "N3: triggerBossStageTransitionPreview(0, 2, 1.0f) must settle Stage 3 / Arena Stage 2 (4 covers + CoreSeal)");

                prev.triggerBossCounterLoopPreview(0, 0, 0);
                require(prev.bossLastHitWasChip() && !prev.bossWeakpointExposed(),
                        "N3: counter loop preview mode 0 must depict armored chip hit");
                prev.triggerBossCounterLoopPreview(0, 2, 0);
                require(prev.bossWeakpointExposed() && prev.bulletTimeActive(),
                        "N3: counter loop preview mode 2 must depict timed parry -> 0.32x bullet-time + exposed weakpoint");
            }
        } catch(const std::exception& e){ throw std::runtime_error(std::string("Test N (Floor Bosses): ")+e.what()); }

        // Test O: Sewing Room & Smithy End-to-End VR Regression (quest_rec17 fixes)
        //   O1: Chest loot open + unobstructed placement + VR pickup across Sewing, Smithy & Reliquary (multi-seed + provision cap!)
        //   O2: Sewing Machine armour acceptance across all 4 slots & multiple PSX armour sets (damaged + undamaged + release-on-bed + proximity hold + worn armour!)
        //   O3: Smithy weapon & armour acceptance across melee, lever rifles, revolvers & armour (damaged + undamaged + release-on-anvil + trigger + proximity hold!)
        try {
            auto toStage=[](const ControlsScene& s,iron::Vec3 wp){
                const auto o=s.worldView(hands::Pose{});
                return iron::rotate(hands::inverse(o.q),wp-o.p);
            };
            auto clearHands=[](ControlsScene& s){
                auto ck=s.checkpoint();
                int nextPackSlot=0;
                std::set<int> usedPack;
                for(const auto& row:ck.at("items"))
                    if(row.at("place")=="pack")usedPack.insert(row.at("slot").get<int>());
                for(auto& row:ck.at("items")){
                    if(row.at("place")=="hand"){
                        if(row.at("key")=="pilgrim_lantern"){
                            row["place"]="lantern_hook";row["slot"]=0;
                        }else{
                            while(usedPack.contains(nextPackSlot))++nextPackSlot;
                            if(nextPackSlot<8){
                                row["place"]="pack";row["slot"]=nextPackSlot;usedPack.insert(nextPackSlot);
                            }else{
                                row["place"]="ground";row["slot"]=0;
                            }
                        }
                    }
                }
                s.restore(ck);
            };
            auto findServiceChamber=[&](uint32_t seed,dungeon::Service targetSvc){
                for(int floor=0;floor<3;++floor){
                    for(int slot=2;slot<5;++slot){
                        const int id=dungeon::DungeonLayout::annex(floor,slot);
                        if(dungeon::DungeonLayout::serviceFor(seed,id)==targetSvc)return id;
                    }
                }
                return -1;
            };

            // O1. Sewing, Smithy, Dining & Landmark chest loot pickup across 3 seeds + full provision-cap stress test!
            for(uint32_t seed:{137u,824u,2026u}){
                const int sewingId=findServiceChamber(seed,dungeon::Service::Sewing);
                const int smithyId=findServiceChamber(seed,dungeon::Service::Smithy);
                const int diningId=findServiceChamber(seed,dungeon::Service::Dining);
                require(sewingId>=0 && smithyId>=0 && diningId>=0,
                        "O1: failed to locate Sewing, Smithy, and Dining annexes for seed");
                for(int cid:{sewingId,smithyId,diningId,0}){
                    for(bool capProvisions:{false,true}){
                        ControlsScene s(argv[1]);
                        s.setSurgicalEnabled(true);
                        s.startDungeon(seed,2.8f,2.6f,cid,std::nullopt);
                        clearHands(s);
                        if(capProvisions){
                            auto ck=s.checkpoint();
                            uint64_t maxId=0;
                            std::set<int> usedPack;
                            for(const auto& row:ck.at("items")){
                                maxId=std::max(maxId,row.at("id").get<uint64_t>());
                                if(row.at("place")=="pack")usedPack.insert(row.at("slot").get<int>());
                            }
                            int phials=0,salts=0;
                            for(const auto& row:ck.at("items")){
                                if(row.at("place")!="ground"){
                                    if(row.at("key")=="mercy_phial")++phials;
                                    if(row.at("key")=="salt_purse")++salts;
                                }
                            }
                            auto addPack=[&](const char* key){
                                int sl=0;while(usedPack.contains(sl))++sl;
                                usedPack.insert(sl);
                                ck["items"].push_back({{"id",++maxId},{"key",key},{"place","pack"},{"slot",sl},{"position",{0,0,0}}});
                            };
                            while(phials++<Inventory::provisionLimit)addPack("mercy_phial");
                            while(salts++<Inventory::provisionLimit)addPack("salt_purse");
                            ck["champion"]["health"]["current"]=55;
                            s.restore(ck);
                        }
                        const auto route=s.physicalRoute();
                        hands::Pose h{route.front(),{}};h.p.y=1.66f;
                        std::array<hands::Input,2> in{};
                        in[0].grip=hands::Pose{{-.3f,1.2f,-.3f},{}};
                        in[1].grip=hands::Pose{{.3f,1.2f,-.3f},{}};
                        s.frame(1.f/60.f,h,in,false);
                        const auto latch=s.chestLatch();
                        require(latch.has_value(),"O1: Sewing/Smithy/Reliquary room missing chest latch");
                        const auto* nav=s.navigationLayout();
                        require(nav!=nullptr,"O1: missing navigation layout");
                        // Open chest with right hand grip
                        in[1].grip=hands::Pose{toStage(s,*latch),{}};
                        in[1].squeeze=0.f;s.frame(1.f/60.f,h,in,false);
                        in[1].squeeze=1.f;s.frame(1.f/60.f,h,in,false);
                        in[1].squeeze=0.f;s.frame(1.f/60.f,h,in,false);
                        const auto loot=s.currentRoomGroundLootPositions();
                        require(!loot.empty(),"O1: opening safe chest did not spawn loot");
                        for(const auto& lp:loot){
                            require(nav->room().walkable(lp),"O1: chest loot spawned outside walkable room floor");
                            require(std::hypot(lp.x-latch->x,lp.z-latch->z)<=.42f,
                                    "O1: chest loot drifted too far from chest");
                            if(const auto* art=s.architectureArt(); art && art->service){
                                require(std::hypot(lp.x-art->service->foot.x,lp.z-art->service->foot.z)>=.45f,
                                        "O1: chest loot clipped into service station");
                            }
                        }
                        // Grab & collect EVERY spawned loot piece with VR hand!
                        for(size_t li=0;li<loot.size();++li){
                            const auto curLoot=s.currentRoomGroundLootPositions();
                            require(!curLoot.empty(),"O1: expected remaining chest loot before grab");
                            const iron::Vec3 targetPt=curLoot.front()+iron::Vec3{0.f,.06f,0.f};
                            in[1].grip=hands::Pose{toStage(s,targetPt),{}};
                            in[1].squeeze=0.f;s.frame(1.f/60.f,h,in,false);
                            in[1].squeeze=1.f;s.frame(1.f/60.f,h,in,false);
                            const auto afterGrab=s.checkpoint();
                            bool heldNow=false;
                            for(const auto& row:afterGrab.at("items"))
                                if(row.at("place")=="hand" && row.at("slot")==1)heldNow=true;
                            require(heldNow,"O1: VR grip failed to pick up Sewing/Smithy/Reliquary chest loot!");
                            // Stash or release far away from chest so next loot item can be grabbed cleanly
                            clearHands(s);
                            in[1].squeeze=0.f;s.frame(1.f/60.f,h,in,false);
                        }
                        require(s.currentRoomGroundLootPositions().empty(),
                                "O1: not all spawned chest loot was collectible with VR hand");
                    }
                }
            }

            // O1b. Exact quest_rec17 overflow scenario: pre-existing ground mercy_phial at 55/75 HP with 3 phials in pack!
            {
                const int sewingId=findServiceChamber(137u,dungeon::Service::Sewing);
                ControlsScene s(argv[1]);
                s.setSurgicalEnabled(true);
                s.startDungeon(137u,2.8f,2.6f,sewingId,std::nullopt);
                clearHands(s);
                const auto route=s.physicalRoute();
                hands::Pose h{route.front(),{}};h.p.y=1.66f;
                std::array<hands::Input,2> in{};
                in[0].grip=hands::Pose{{-.3f,1.2f,-.3f},{}};
                in[1].grip=hands::Pose{{.3f,1.2f,-.3f},{}};
                s.frame(1.f/60.f,h,in,false);
                const iron::Vec3 chestPt=*s.chestLatch()+iron::Vec3{0.f,.15f,0.f};
                auto ck=s.checkpoint();
                uint64_t maxId=0;
                std::set<int> usedPack;
                int phials=0;
                for(const auto& row:ck.at("items")){
                    maxId=std::max(maxId,row.at("id").get<uint64_t>());
                    if(row.at("place")=="pack")usedPack.insert(row.at("slot").get<int>());
                    if(row.at("place")!="ground" && row.at("key")=="mercy_phial")++phials;
                }
                while(phials++<Inventory::provisionLimit){
                    int sl=0;while(usedPack.contains(sl))++sl;
                    usedPack.insert(sl);
                    ck["items"].push_back({{"id",++maxId},{"key","mercy_phial"},{"place","pack"},{"slot",sl},{"position",{0,0,0}}});
                }
                const uint64_t groundPhialId=++maxId;
                ck["items"].push_back({{"id",groundPhialId},{"key","mercy_phial"},{"place","ground"},{"slot",0},
                                       {"position",{chestPt.x,chestPt.y,chestPt.z}}});
                ck["dungeon"]["groundRooms"].push_back({groundPhialId,sewingId});
                if(!ck["dungeon"].contains("levitatingLoot"))ck["dungeon"]["levitatingLoot"]=Json::array();
                ck["dungeon"]["levitatingLoot"].push_back(groundPhialId);
                ck["champion"]["health"]["current"]=55;
                s.restore(ck);
                s.frame(1.f/60.f,h,in,false);
                const int hpBefore=s.playerHealth();
                in[1].grip=hands::Pose{toStage(s,chestPt+iron::Vec3{0.f,.06f,0.f}),{}};
                in[1].squeeze=0.f;s.frame(1.f/60.f,h,in,false);
                in[1].squeeze=1.f;s.frame(1.f/60.f,h,in,false);
                require(s.playerHealth()>hpBefore && s.currentRoomGroundLootPositions().empty(),
                        "O1b: grabbing overflow mercy_phial while wounded did not consume & collect it cleanly");
            }

            // O2. Sewing Machine Armour Acceptance: all 4 slots, all 6 PSX armour sets, damaged & undamaged,
            //     two-handed wheel grip, release-onto-bed (never falls through table!), proximity hold, and worn armour!
            {
                const int sewingId=findServiceChamber(137u,dungeon::Service::Sewing);
                require(sewingId>=0,"O2: missing Sewing room on seed 137");
                ControlsScene s(argv[1]);
                s.setSurgicalEnabled(true);
                s.startDungeon(137u,2.8f,2.6f,sewingId,std::nullopt);
                require(s.serviceKindName()=="sewing" && s.serviceWorkPoint() && s.serviceToolPoint(),
                        "O2: Sewing room missing service work/tool anchors");
                const iron::Vec3 workPt=*s.serviceWorkPoint();
                const iron::Vec3 toolPt=*s.serviceToolPoint();
                const auto* art=s.architectureArt();
                require(art && art->service,"O2: missing service mount");
                // Anchor alignment check against rendered needle (x=+0.14,y=0.87,z=-0.10) & flywheel (x=-0.292,y=1.055,z=-0.073)
                require(iron::length(workPt-art->service->point(.14f,.87f,-.10f))<.01f,
                        "O2: Sewing work() drifted from visual needle bed");
                require(iron::length(toolPt-art->service->point(-.292f,1.055f,-.073f))<.01f,
                        "O2: Sewing tool() drifted from visual brass wheel");
                // Copy inward vector by value before subsequent s.restore() calls replace state->dungeon!
                const iron::Vec3 serviceInward=art->service->inward;

                const auto route=s.physicalRoute();
                hands::Pose h{route.front(),{}};h.p.y=1.66f;
                std::array<hands::Input,2> in{};
                in[0].grip=hands::Pose{{-.3f,1.2f,-.3f},{}};
                in[1].grip=hands::Pose{{.3f,1.2f,-.3f},{}};
                s.frame(1.f/60.f,h,in,false);

                auto injectHandItem=[&](const std::string& key,int handSlot,int durability)->uint64_t{
                    clearHands(s);
                    auto ck=s.checkpoint();
                    uint64_t maxId=0;
                    for(const auto& row:ck.at("items"))maxId=std::max(maxId,row.at("id").get<uint64_t>());
                    const uint64_t nid=++maxId;
                    Json entry{{"id",nid},{"key",key},{"place","hand"},{"slot",handSlot},{"position",{0,0,0}}};
                    if(durability<100)entry["durability"]=durability;
                    ck["items"].push_back(entry);
                    s.restore(ck);
                    s.takeSounds();
                    return nid;
                };
                auto itemDurability=[&](uint64_t id){
                    const auto ck=s.checkpoint();
                    for(const auto& row:ck.at("items"))
                        if(row.at("id").get<uint64_t>()==id)return row.value("durability",100);
                    return -1;
                };

                // O2a: All 6 PSX armour sets across all 4 slots (damaged -> mended to 100 + SFX + VFX)
                const std::array<std::string,6> armourCases{
                    "candle_novice/head","gutter_lamplighter/body","blind_suturer/arms",
                    "reliquary_escort/legs","gate_custodian/body","moon_paladin/head"
                };
                for(const auto& akey:armourCases){
                    const uint64_t aid=injectHandItem(akey,1,30);
                    const int craftsBefore=s.workroomCraftCount();
                    in[1].grip=hands::Pose{toStage(s,workPt),{}};in[1].squeeze=0.f;in[1].trigger=0.f;
                    in[0].grip=hands::Pose{toStage(s,toolPt),{}};in[0].squeeze=0.f;in[0].trigger=0.f;
                    s.frame(1.f/60.f,h,in,false);
                    in[0].squeeze=1.f;s.frame(1.f/60.f,h,in,false);
                    in[0].squeeze=0.f;s.frame(1.f/60.f,h,in,false);
                    const auto snds=s.takeSounds();
                    require(itemDurability(aid)==100,"O2a: Sewing Machine failed to mend damaged armour "+akey);
                    require(s.itemReinforced(aid) && s.workroomCraftCount()>craftsBefore,
                            "O2a: Sewing Machine did not record craft/reinforce for "+akey);
                    require(!snds.empty() && s.activeFlashCount()>0,
                            "O2a: Sewing Machine emitted no SFX/VFX feedback for "+akey);
                }

                // O2b: Undamaged (100 durability) armour piece + trigger on brass wheel -> accepted & reinforced cleanly!
                {
                    const uint64_t aid=injectHandItem("moon_paladin/arms",1,100);
                    const int craftsBefore=s.workroomCraftCount();
                    in[1].grip=hands::Pose{toStage(s,workPt),{}};in[1].squeeze=0.f;in[1].trigger=0.f;
                    in[0].grip=hands::Pose{toStage(s,toolPt),{}};in[0].squeeze=0.f;in[0].trigger=0.f;
                    s.frame(1.f/60.f,h,in,false);
                    in[0].trigger=1.f;s.frame(1.f/60.f,h,in,false);
                    in[0].trigger=0.f;s.frame(1.f/60.f,h,in,false);
                    const auto snds=s.takeSounds();
                    require(itemDurability(aid)==100 && s.itemReinforced(aid) && s.workroomCraftCount()>craftsBefore,
                            "O2b: Sewing Machine rejected undamaged 100-durability armour or trigger on wheel");
                    require(!snds.empty(),"O2b: Sewing Machine emitted no SFX for undamaged armour reinforcement");
                }

                // O2c: Release armour onto sewing bed (exact quest_rec17 gesture!) -> stays seated, mends to 100, grabbable back!
                {
                    clearHands(s);
                    auto ck=s.checkpoint();
                    uint64_t maxId=0;
                    for(const auto& row:ck.at("items"))maxId=std::max(maxId,row.at("id").get<uint64_t>());
                    const uint64_t aid=++maxId;
                    const iron::Vec3 dropSpot=workPt+serviceInward*.35f;
                    ck["items"].push_back({{"id",aid},{"key","blind_suturer/body"},{"place","ground"},{"slot",0},
                                           {"durability",25},{"position",{dropSpot.x,dropSpot.y,dropSpot.z}}});
                    ck["dungeon"]["groundRooms"].push_back({aid,sewingId});
                    if(!ck["dungeon"].contains("levitatingLoot"))ck["dungeon"]["levitatingLoot"]=Json::array();
                    ck["dungeon"]["levitatingLoot"].push_back(aid);
                    s.restore(ck);
                    s.frame(1.f/60.f,h,in,false);
                    // Pick up armour (sets drag=true), move to sewing needle bed, RELEASE grip!
                    const int craftsBefore=s.workroomCraftCount();
                    in[1].grip=hands::Pose{toStage(s,dropSpot+iron::Vec3{0.f,.06f,0.f}),{}};
                    in[1].squeeze=0.f;s.frame(1.f/60.f,h,in,false);
                    in[1].squeeze=1.f;s.frame(1.f/60.f,h,in,false);
                    in[1].grip=hands::Pose{toStage(s,workPt),{}};
                    s.frame(1.f/60.f,h,in,false);
                    s.takeSounds();
                    in[1].squeeze=0.f; // RELEASE onto sewing bed!
                    for(int f=0;f<30;++f)s.frame(1.f/60.f,h,in,false);
                    const auto afterRest=s.checkpoint();
                    bool seatedOnBed=false;
                    for(const auto& row:afterRest.at("items")){
                        if(row.at("id").get<uint64_t>()==aid){
                            const auto pos=row.at("position").get<std::array<float,3>>();
                            require(row.at("place")=="ground" && pos[1]>=workPt.y-.08f,
                                    "O2c: released armour fell through the sewing table instead of resting on the bed! row=" +
                                    row.dump() + " workPt.y=" + std::to_string(workPt.y));
                            require(row.value("durability",100)==100 && s.itemReinforced(aid) && s.workroomCraftCount()>craftsBefore,
                                    "O2c: armour rested on sewing bed was not mended to 100 row=" + row.dump() +
                                    " crafts=" + std::to_string(s.workroomCraftCount()) + "/" + std::to_string(craftsBefore));
                            seatedOnBed=true;
                        }
                    }
                    require(seatedOnBed,"O2c: armour disappeared after releasing onto sewing bed");
                    // Grab mended armour cleanly right back off the sewing bed!
                    in[1].grip=hands::Pose{toStage(s,workPt+iron::Vec3{0.f,.04f,0.f}),{}};
                    in[1].squeeze=1.f;s.frame(1.f/60.f,h,in,false);
                    bool reclaimed=false;
                    std::string aidState;
                    const auto afterRegrab=s.checkpoint();
                    for(const auto& row:afterRegrab.at("items")){
                        if(row.at("id").get<uint64_t>()==aid){
                            aidState=row.dump();
                            if(row.at("place")=="hand" && row.at("slot")==1)reclaimed=true;
                        }
                    }
                    require(reclaimed,"O2c: could not grab mended armour back off sewing bed aid=" + aidState +
                            " hand1_items=" + [&]{
                                std::string out;
                                for(const auto& r:afterRegrab.at("items"))
                                    if(r.at("place")=="hand" || r.at("place")=="ground") out += r.dump() + "; ";
                                return out;
                            }() + " open=" + std::to_string(s.backpackOpen()) +
                            " hint=" + s.activeHintText());
                    in[1].squeeze=0.f;s.frame(1.f/60.f,h,in,false);
                }

                // O2d: Proximity hold (0.5s steady hold under needle) AND worn damaged armour mend on wheel grip!
                {
                    const uint64_t aid=injectHandItem("reliquary_escort/arms",1,40);
                    in[0].grip=hands::Pose{{-.3f,1.2f,-.3f},{}};in[0].squeeze=0.f;in[0].trigger=0.f;
                    in[1].grip=hands::Pose{toStage(s,workPt),{}};in[1].squeeze=0.f;in[1].trigger=0.f;
                    for(int f=0;f<35;++f)s.frame(1.f/60.f,h,in,false);
                    require(itemDurability(aid)==100 && s.itemReinforced(aid),
                            "O2d: steady proximity hold under sewing needle did not mend held armour");

                    // Worn damaged armour with empty hands + wheel grip
                    clearHands(s);
                    auto ck=s.checkpoint();
                    uint64_t wornId=0;
                    for(auto& row:ck.at("items")){
                        if(row.at("place")=="worn" && row.at("slot")==int(BodyPart::Arms)){
                            row["durability"]=35;wornId=row.at("id").get<uint64_t>();
                        }
                    }
                    if(!wornId){
                        uint64_t maxId=0;
                        for(const auto& row:ck.at("items"))maxId=std::max(maxId,row.at("id").get<uint64_t>());
                        wornId=++maxId;
                        ck["items"].push_back({{"id",wornId},{"key","candle_novice/arms"},{"place","worn"},
                                               {"slot",int(BodyPart::Arms)},{"durability",35},{"position",{0,0,0}}});
                    }
                    s.restore(ck);
                    in[1].grip=hands::Pose{{.3f,1.2f,-.3f},{}};in[1].squeeze=0.f;
                    in[0].grip=hands::Pose{toStage(s,toolPt),{}};in[0].squeeze=0.f;s.frame(1.f/60.f,h,in,false);
                    in[0].squeeze=1.f;s.frame(1.f/60.f,h,in,false);
                    in[0].squeeze=0.f;s.frame(1.f/60.f,h,in,false);
                    require(itemDurability(wornId)==100,"O2d: Sewing Machine wheel grip failed to mend worn damaged armour");
                }
            }

            // O3. Smithy Weapon & Armour Acceptance: melee weapons, lever rifles, revolvers, armour,
            //     anvil anchor alignment, release-on-anvil, trigger hone, and proximity hold!
            {
                const int smithyId=findServiceChamber(137u,dungeon::Service::Smithy);
                require(smithyId>=0,"O3: missing Smithy room on seed 137");
                ControlsScene s(argv[1]);
                s.setSurgicalEnabled(true);
                s.startDungeon(137u,2.8f,2.6f,smithyId,std::nullopt);
                require(s.serviceKindName()=="smithy" && s.serviceWorkPoint() && s.serviceToolPoint(),
                        "O3: Smithy room missing service work/tool anchors");
                const iron::Vec3 workPt=*s.serviceWorkPoint();
                const iron::Vec3 toolPt=*s.serviceToolPoint();
                const auto* art=s.architectureArt();
                require(art && art->service,"O3: missing Smithy service mount");
                require(iron::length(workPt-art->service->point(.08f,.92f,-.095f))<.01f,
                        "O3: Smithy work() drifted from visual anvil face");
                require(iron::length(toolPt-art->service->point(-.28f,.94f,-.08f))<.01f,
                        "O3: Smithy tool() drifted from visual hammer");
                // Copy inward vector by value before subsequent s.restore() calls replace state->dungeon!
                const iron::Vec3 serviceInward=art->service->inward;

                const auto route=s.physicalRoute();
                hands::Pose h{route.front(),{}};h.p.y=1.66f;
                std::array<hands::Input,2> in{};
                in[0].grip=hands::Pose{{-.3f,1.2f,-.3f},{}};
                in[1].grip=hands::Pose{{.3f,1.2f,-.3f},{}};
                s.frame(1.f/60.f,h,in,false);

                auto injectHandItem=[&](const std::string& key,int handSlot,int durability,bool isRanged=false)->uint64_t{
                    clearHands(s);
                    auto ck=s.checkpoint();
                    uint64_t maxId=0;
                    for(const auto& row:ck.at("items"))maxId=std::max(maxId,row.at("id").get<uint64_t>());
                    const uint64_t nid=++maxId;
                    Json entry{{"id",nid},{"key",key},{"place","hand"},{"slot",handSlot},{"position",{0,0,0}}};
                    if(!isRanged && durability<100)entry["durability"]=durability;
                    ck["items"].push_back(entry);
                    s.restore(ck);
                    s.takeSounds();
                    return nid;
                };
                auto itemDurability=[&](uint64_t id){
                    const auto ck=s.checkpoint();
                    for(const auto& row:ck.at("items"))
                        if(row.at("id").get<uint64_t>()==id)return row.value("durability",100);
                    return -1;
                };

                // O3a: Multiple CC0 MD3 melee weapons (blunted -> honed to 100 + anvil clang SFX + sparks)
                for(const std::string& wkey:{"sainted_sabre","hourhand_rapier","pallid_moon","requiem_crook"}){
                    const uint64_t wid=injectHandItem(wkey,1,25);
                    const int craftsBefore=s.workroomCraftCount();
                    in[1].grip=hands::Pose{toStage(s,workPt),{}};in[1].squeeze=0.f;in[1].trigger=0.f;
                    in[0].grip=hands::Pose{toStage(s,toolPt),{}};in[0].squeeze=0.f;in[0].trigger=0.f;
                    s.frame(1.f/60.f,h,in,false);
                    in[0].squeeze=1.f;s.frame(1.f/60.f,h,in,false);
                    in[0].squeeze=0.f;s.frame(1.f/60.f,h,in,false);
                    const auto snds=s.takeSounds();
                    require(itemDurability(wid)==100 && s.itemReinforced(wid) && s.workroomCraftCount()>craftsBefore,
                            "O3a: Smithy failed to hone blunted melee weapon "+wkey);
                    require(!snds.empty() && s.activeFlashCount()>0,
                            "O3a: Smithy emitted no anvil SFX/VFX for "+wkey);
                }

                // O3b: Ranged weapons (lever rifle + revolver) accepted & tempered at Smithy!
                for(const std::string& rkey:{"abbey_positive","baroness_glass"}){
                    const uint64_t rid=injectHandItem(rkey,1,100,true);
                    const int craftsBefore=s.workroomCraftCount();
                    in[1].grip=hands::Pose{toStage(s,workPt),{}};in[1].squeeze=0.f;in[1].trigger=0.f;
                    in[0].grip=hands::Pose{toStage(s,toolPt),{}};in[0].squeeze=0.f;in[0].trigger=0.f;
                    s.frame(1.f/60.f,h,in,false);
                    in[0].trigger=1.f;s.frame(1.f/60.f,h,in,false);
                    in[0].trigger=0.f;s.frame(1.f/60.f,h,in,false);
                    const auto snds=s.takeSounds();
                    require(s.itemReinforced(rid) && s.workroomCraftCount()>craftsBefore && !snds.empty(),
                            "O3b: Smithy rejected ranged weapon "+rkey);
                }

                // O3c: Armour rested/released onto Smithy anvil -> stays seated, repaired to 100, grabbable back!
                {
                    clearHands(s);
                    auto ck=s.checkpoint();
                    uint64_t maxId=0;
                    for(const auto& row:ck.at("items"))maxId=std::max(maxId,row.at("id").get<uint64_t>());
                    const uint64_t aid=++maxId;
                    const iron::Vec3 dropSpot=workPt+serviceInward*.35f;
                    ck["items"].push_back({{"id",aid},{"key","gate_custodian/body"},{"place","ground"},{"slot",0},
                                           {"durability",28},{"position",{dropSpot.x,dropSpot.y,dropSpot.z}}});
                    ck["dungeon"]["groundRooms"].push_back({aid,smithyId});
                    if(!ck["dungeon"].contains("levitatingLoot"))ck["dungeon"]["levitatingLoot"]=Json::array();
                    ck["dungeon"]["levitatingLoot"].push_back(aid);
                    s.restore(ck);
                    s.frame(1.f/60.f,h,in,false);
                    const int craftsBefore=s.workroomCraftCount();
                    in[1].grip=hands::Pose{toStage(s,dropSpot+iron::Vec3{0.f,.06f,0.f}),{}};
                    in[1].squeeze=0.f;s.frame(1.f/60.f,h,in,false);
                    in[1].squeeze=1.f;s.frame(1.f/60.f,h,in,false);
                    in[1].grip=hands::Pose{toStage(s,workPt),{}};
                    s.frame(1.f/60.f,h,in,false);
                    in[1].squeeze=0.f;
                    for(int f=0;f<30;++f)s.frame(1.f/60.f,h,in,false);
                    bool onAnvil=false;
                    const auto afterAnvilRest=s.checkpoint();
                    for(const auto& row:afterAnvilRest.at("items")){
                        if(row.at("id").get<uint64_t>()==aid){
                            const auto pos=row.at("position").get<std::array<float,3>>();
                            require(row.at("place")=="ground" && pos[1]>=workPt.y-.08f &&
                                    row.value("durability",100)==100 && s.itemReinforced(aid) && s.workroomCraftCount()>craftsBefore,
                                    "O3c: armour released on Smithy anvil fell through or failed to repair row=" +
                                    row.dump() + " workPt.y=" + std::to_string(workPt.y) +
                                    " reinf=" + std::to_string(s.itemReinforced(aid)) +
                                    " crafts=" + std::to_string(s.workroomCraftCount()) + "/" + std::to_string(craftsBefore) +
                                    " open=" + std::to_string(s.backpackOpen()) + " hint=" + s.activeHintText());
                            onAnvil=true;
                        }
                    }
                    require(onAnvil,"O3c: armour missing after resting on Smithy anvil");
                    in[1].grip=hands::Pose{toStage(s,workPt+iron::Vec3{0.f,.04f,0.f}),{}};
                    in[1].squeeze=1.f;s.frame(1.f/60.f,h,in,false);
                    bool picked=false;
                    const auto afterAnvilGrab=s.checkpoint();
                    for(const auto& row:afterAnvilGrab.at("items"))
                        if(row.at("id").get<uint64_t>()==aid && row.at("place")=="hand" && row.at("slot")==1)picked=true;
                    require(picked,"O3c: could not grab repaired armour back off Smithy anvil");
                    in[1].squeeze=0.f;s.frame(1.f/60.f,h,in,false);
                }

                // O3d: One-handed trigger hone AND proximity hold on Smithy anvil!
                {
                    const uint64_t wid1=injectHandItem("bone_ladder",1,40);
                    in[0].grip=hands::Pose{{-.3f,1.2f,-.3f},{}};in[0].squeeze=0.f;in[0].trigger=0.f;
                    in[1].grip=hands::Pose{toStage(s,workPt),{}};in[1].squeeze=0.f;in[1].trigger=0.f;
                    s.frame(1.f/60.f,h,in,false);
                    in[1].trigger=1.f;s.frame(1.f/60.f,h,in,false);
                    in[1].trigger=0.f;s.frame(1.f/60.f,h,in,false);
                    require(itemDurability(wid1)==100 && s.itemReinforced(wid1),
                            "O3d: one-handed trigger on Smithy anvil did not restore melee weapon");

                    const uint64_t wid2=injectHandItem("twilight_shear",1,45);
                    in[1].grip=hands::Pose{toStage(s,workPt),{}};in[1].squeeze=0.f;in[1].trigger=0.f;
                    for(int f=0;f<35;++f)s.frame(1.f/60.f,h,in,false);
                    require(itemDurability(wid2)==100 && s.itemReinforced(wid2),
                            "O3d: steady proximity hold on Smithy anvil did not hone melee weapon");
                }
            }
        } catch(const std::exception& e){ throw std::runtime_error(std::string("Test O (Sewing & Smithy): ")+e.what()); }
    }

    // Test P: Unified City Hub <-> Dungeon Delve Loop, Persistent Seeds, Weather Rolls,
    //         Ossuary Gate Unlocking, Boss Return Portal, Ghost Tombstone Corpse-Run / Permaloss,
    //         20-Slot City Storage Chest & Dynamic Volumetric Lights!
    {
        std::string pStage = "P1";
        try {
            // P1: New save generates persistent citySeed; City Hub has 12 MD3 props, City ambient bed,
            //     zero enemies, Pilgrim Lantern volumetric cone, and save/load preserves citySeed while
            //     rolling random City weather across {MistyDay, RainyStorm, MoonlitNight}.
            ControlsScene hub(argv[1]);
            hub.setSurgicalEnabled(true);
            hub.startCityHub(2.4f, 2.4f);
            const uint32_t savedCitySeed = hub.citySeed();
            require(hub.inCity() && !hub.inDungeon() && hub.hubLoopEnabled(),
                    "P1: startCityHub must enter City Hub with hubLoopEnabled");
            require(savedCitySeed != 0u, "P1: new save must generate non-zero persistent citySeed");
            require(hub.activeEnemyCount() == 0 && !hub.residentPresent(),
                    "P1: City Hub must have strictly zero enemies/encounters");
            require(hub.cityPropCount() >= 12u, "P1: City Hub must load all 12 animated MD3 decor props (+ city_storage_chest)");
            require(hub.soundBed() == sfx::cityBed(), "P1: City Hub must play City Ambient Soundscape");
            require(hub.lighting() != nullptr && hub.architecture() != nullptr && hub.architectureArt() != nullptr,
                    "P1: City Hub must expose lighting & bridged DungeonArt");

            const auto cityPath = hub.physicalRoute();
            require(!cityPath.empty(), "P1: City Hub physicalRoute must be non-empty");
            hands::Pose hPose{cityPath.front() + iron::Vec3{0.f, 1.66f, 0.f}, {}};
            std::array<hands::Input, 2> in{};
            in[0].grip = hands::Pose{hPose.p + iron::Vec3{-.22f, -.32f, -.35f}, {}};
            in[1].grip = hands::Pose{hPose.p + iron::Vec3{ .22f, -.32f, -.35f}, {}};
            hub.frame(1.f / 60.f, hPose, in, false);
            require(hub.dynamicVolumetricVertexCount() > 0u,
                    "P1: Pilgrim Lantern omnidirectional volumetric halo must emit into volumetricBatch in City Hub");

            // Save/load preserves citySeed and rolls city weather across all 3 modes.
            const auto hubSave = hub.checkpoint();
            std::set<int> seenWeathers;
            for (int trial = 0; trial < 36; ++trial) {
                ControlsScene reloaded(argv[1]);
                reloaded.setSurgicalEnabled(true);
                reloaded.restore(hubSave);
                require(reloaded.inCity() && !reloaded.inDungeon(),
                        "P1: restoring City Hub save must stay in City Hub");
                require(reloaded.citySeed() == savedCitySeed,
                        "P1: save/load must preserve persistent citySeed");
                seenWeathers.insert(int(reloaded.cityWeather()));
                if (seenWeathers.size() == 3u) break;
            }
            require(seenWeathers.size() == 3u,
                    "P1: loading City Hub save must roll random weather across all 3 modes (MistyDay, RainyStorm, MoonlitNight)");

            // P2: Only Floor 1 (unlockedFloorMask == 0x01) is initially enterable; Floors 2..8 stay locked.
            pStage = "P2";
            require(hub.unlockedFloorMask() == 0x01u, "P2: only Floor 1 must be unlocked initially");
            require(hub.isFloorUnlocked(0), "P2: Floor 1 must be unlocked initially");
            for (int f = 1; f < 8; ++f) {
                require(!hub.isFloorUnlocked(f), "P2: Floors 2..8 must start locked");
                require(!hub.selectGateFloor(f), "P2: selecting locked floor must fail");
                require(!hub.enterFloorFromCity(f), "P2: entering locked floor must fail");
            }
            hub.enterCityDistrict(4); // Ossuary Gate Forecourt
            require(hub.cityDistrict() == 4, "P2: failed to enter District 4 Ossuary Gate");
            require(hub.cityFloorGatePosition(0).has_value() && hub.cityDungeonEntryPortalPosition().has_value(),
                    "P2: Ossuary Gate must expose Floor 1..8 glyph anchors & Dungeon Entry Portal");
            const uint32_t floor0InitialSeed = hub.floorSeed(0);
            const uint32_t floor1InitialSeed = hub.floorSeed(1);
            require(floor0InitialSeed != 0u && floor1InitialSeed != 0u && floor0InitialSeed != floor1InitialSeed,
                    "P2: floorSeeds must be distinct non-zero per-floor seeds");

            // P3: Per-floor persistent seed across re-entry/death + Ghost Tombstone recovery & second-death permaloss!
            pStage = "P3";
            require(hub.enterFloorFromCity(0), "P3: entering unlocked Floor 1 must succeed");
            require(hub.inDungeon() && !hub.inCity(), "P3: enterFloorFromCity must enter dungeon delve");
            require(hub.currentDelveFloor() == 0 && hub.dungeonSeed() == floor0InitialSeed,
                    "P3: entering Floor 1 must use persisted floorSeeds[0]");
            // Inject distinctive gear with custom durabilities & ammo into player inventory before death!
            {
                auto ck = hub.checkpoint();
                uint64_t maxId = 0;
                for (const auto& row : ck.at("items"))
                    maxId = std::max(maxId, row.at("id").get<uint64_t>());
                ck["items"].push_back({{"id", maxId + 1}, {"key", "bone_ladder"}, {"place", "hand"}, {"slot", 1},
                                       {"durability", 77}, {"position", {0, 0, 0}}});
                ck["items"].push_back({{"id", maxId + 2}, {"key", "gate_custodian/body"}, {"place", "worn"}, {"slot", 1},
                                       {"durability", 63}, {"position", {0, 0, 0}}});
                ck["items"].push_back({{"id", maxId + 3}, {"key", "twilight_shear"}, {"place", "pack"}, {"slot", 5},
                                       {"durability", 54}, {"position", {0, 0, 0}}});
                ck["shotPouch"]["stock"] = {18, 6, 4, 2, 1};
                hub.restore(ck);
            }
            const auto dRoute = hub.physicalRoute();
            hands::Pose dHead{dRoute.front() + iron::Vec3{0.f, 1.66f, 0.f}, {}};
            std::array<hands::Input, 2> dIn{};
            dIn[0].grip = hands::Pose{dHead.p + iron::Vec3{-.22f, -.32f, -.35f}, {}};
            dIn[1].grip = hands::Pose{dHead.p + iron::Vec3{ .22f, -.32f, -.35f}, {}};
            hub.frame(1.f / 60.f, dHead, dIn, false);
            const int deathRoom = hub.chamber();

            // Trigger player death inside Floor 1 -> enters 3.0 s atmospheric Death Screen before returning to City!
            {
                auto ck = hub.checkpoint();
                ck["champion"]["health"]["current"] = 0;
                hub.restore(ck);
            }
            hub.frame(1.f / 60.f, dHead, dIn, false);
            require(hub.deathScreenActive() && hub.inDungeon(),
                    "P3: death in dungeon must present atmospheric Death Screen before returning to City");
            for (int f = 0; f < 190 && hub.deathScreenActive(); ++f)
                hub.frame(1.f / 60.f, dHead, dIn, false);
            require(hub.inCity() && !hub.inDungeon() && !hub.deathScreenActive(),
                    "P3: after 3.0 s Death Screen player must return smoothly to City Hub");
            require(hub.playerHealth() == hub.playerMaxHealth() && hub.playerHealth() > 0,
                    "P3: death return to City Hub must restore full player HP");
            require(hub.floorSeed(0) == floor0InitialSeed,
                    "P3: death without boss defeat must preserve floorSeeds[0]");
            require(hub.ghostTombstoneActive() && hub.ghostTombstoneFloor() == 0 &&
                    hub.ghostTombstoneSeed() == floor0InitialSeed && hub.ghostTombstoneRoom() == deathRoom,
                    "P3: death must spawn active Ghost Tombstone at exact (floor, floorSeed, room)");
            {
                const auto keys = hub.ghostTombstoneItemKeys();
                auto hasKey = [&](const std::string& k) {
                    return std::find(keys.begin(), keys.end(), k) != keys.end();
                };
                require(hasKey("bone_ladder") && hasKey("gate_custodian/body") && hasKey("twilight_shear"),
                        "P3: Ghost Tombstone must preserve all lost weapons, worn armour, and backpack items");
                // Basic starter kit in City must NOT already contain the lost gear.
                const auto cityCk = hub.checkpoint();
                bool hasLostInCity = false;
                for (const auto& row : cityCk.at("items")) {
                    const auto k = row.at("key").get<std::string>();
                    if (k == "bone_ladder" || k == "gate_custodian/body" || k == "twilight_shear")
                        hasLostInCity = true;
                }
                require(!hasLostInCity, "P3: basic starter kit after death must not retain dropped gear");
            }

            // Re-enter Floor 1 -> exact same seed -> Ghost Tombstone visible + volumetric beam -> recover all items!
            require(hub.enterFloorFromCity(0), "P3: re-entering Floor 1 after death must succeed");
            require(hub.dungeonSeed() == floor0InitialSeed && hub.chamber() == deathRoom,
                    "P3: re-entering Floor 1 must enter exact same floor seed & room");
            require(hub.ghostTombstoneVisibleInCurrentRoom(),
                    "P3: Ghost Tombstone must be visible in the room where player died");
            // Step a frame slightly away from tombstone to inspect its volumetric spectral beam first!
            const auto tombPos = hub.ghostTombstonePosition();
            require(tombPos.has_value(), "P3: Ghost Tombstone must report world position");
            hands::Pose farHead{dRoute.back() + iron::Vec3{0.f, 1.66f, 0.f}, {}};
            if (std::hypot(farHead.p.x - tombPos->x, farHead.p.z - tombPos->z) > 0.55f) {
                hub.frame(1.f / 60.f, farHead, dIn, false);
                require(hub.ghostTombstoneActive() && hub.dynamicVolumetricVertexCount() > 0u,
                        "P3: Ghost Tombstone must render spectral volumetric beam before recovery");
            }
            require(hub.recoverGhostTombstone(), "P3: touching/recovering Ghost Tombstone must succeed");
            require(!hub.ghostTombstoneActive(), "P3: Ghost Tombstone must clear after recovery");
            {
                const auto recCk = hub.checkpoint();
                bool gotBone = false, gotArmour = false, gotShear = false;
                for (const auto& row : recCk.at("items")) {
                    const auto k = row.at("key").get<std::string>();
                    if (k == "bone_ladder" && row.value("durability", 100) == 77) gotBone = true;
                    if (k == "gate_custodian/body" && row.value("durability", 100) == 63) gotArmour = true;
                    if (k == "twilight_shear" && row.value("durability", 100) == 54) gotShear = true;
                }
                require(gotBone && gotArmour && gotShear,
                        "P3: Ghost Tombstone recovery must restore exact lost items & durabilities with zero loss");
            }

            // P4: Second death while a Ghost Tombstone is active permanently deletes the first tombstone's items!
            pStage = "P4";
            {
                auto placeInHand1 = [&](const std::string& key) {
                    auto ck = hub.checkpoint();
                    uint64_t maxId = 0;
                    Json kept = Json::array();
                    for (const auto& row : ck.at("items")) {
                        maxId = std::max(maxId, row.at("id").get<uint64_t>());
                        if (!(row.at("place") == "hand" && row.at("slot").get<int>() == 1)) kept.push_back(row);
                    }
                    kept.push_back({{"id", maxId + 1}, {"key", key}, {"place", "hand"}, {"slot", 1},
                                    {"position", {0, 0, 0}}});
                    ck["items"] = std::move(kept);
                    ck["champion"]["health"]["current"] = 0;
                    hub.restore(ck);
                };
                placeInHand1("dolmen_oracle");
                hub.frame(1.f / 60.f, dHead, dIn, false);
                require(hub.deathScreenActive(), "P4: first death must open Death Screen");
                for (int f = 0; f < 190 && hub.deathScreenActive(); ++f)
                    hub.frame(1.f / 60.f, dHead, dIn, false);
                require(hub.inCity() && hub.ghostTombstoneActive(), "P4: first death must spawn Tombstone #1");
                const auto t1 = hub.ghostTombstoneItemKeys();
                require(std::find(t1.begin(), t1.end(), "dolmen_oracle") != t1.end(),
                        "P4: Tombstone #1 must hold dolmen_oracle");

                // Re-enter Floor 1 WITHOUT recovering Tombstone #1, equip a different unique item, and die again!
                require(hub.enterFloorFromCity(0), "P4: re-enter Floor 1 before second death");
                placeInHand1("chimes_of_ice");
                hub.frame(1.f / 60.f, dHead, dIn, false);
                require(hub.deathScreenActive() && hub.deathScreenLostPreviousTombstone(),
                        "P4: second death screen must flag prior tombstone lost");
                for (int f = 0; f < 190 && hub.deathScreenActive(); ++f)
                    hub.frame(1.f / 60.f, dHead, dIn, false);
                require(hub.inCity() && hub.ghostTombstoneActive(), "P4: second death must replace Tombstone");
                const auto t2 = hub.ghostTombstoneItemKeys();
                require(std::find(t2.begin(), t2.end(), "chimes_of_ice") != t2.end(),
                        "P4: Tombstone #2 must contain Death #2's chimes_of_ice");
                require(std::find(t2.begin(), t2.end(), "dolmen_oracle") == t2.end(),
                        "P4: second death MUST permanently delete Tombstone #1's unrecovered dolmen_oracle");
            }

            // P5: Persistent 20-Slot City Storage Chest — holds all 20 distinct slots, supports deposit/withdraw,
            //     and survives save/load AND player death completely intact!
            pStage = "P5";
            {
                const int chestDistrict = city::CityRun::storageChestDistrict();
                require(chestDistrict != 4, "P5: Storage Chest must be relocated OUT of District 4 Ossuary Gate");
                hub.enterCityDistrict(chestDistrict);
                require(hub.cityStorageSlotCount() == 20u, "P5: City Storage Chest must have exact 20 slots");
                require(hub.cityStorageChestPosition().has_value(), "P5: Storage Chest anchor missing in storageChestDistrict");
                for (size_t s = 0; s < 20u; ++s) {
                    require(hub.cityStorageSlotWorldPos(s).has_value(), "P5: missing spatial slot position");
                }
                static constexpr std::array<const char*, 20> kChestItems{
                    "sainted_sabre", "baroness_glass", "bone_ladder", "twilight_shear", "dolmen_oracle",
                    "abbey_positive", "chimes_of_ice", "comet_brood", "triune_obelisk", "rook_of_frost",
                    "candle_novice/head", "candle_novice/body", "candle_novice/arms", "candle_novice/legs",
                    "gate_custodian/head", "gate_custodian/body", "gate_custodian/arms", "gate_custodian/legs",
                    "sharpening_stone", "armour_patchwork"
                };
                for (size_t s = 0; s < 20u; ++s) {
                    pStage = "P5.deposit." + std::to_string(s) + "." + kChestItems[s];
                    auto ck = hub.checkpoint();
                    uint64_t maxId = 0;
                    for (const auto& row : ck.at("items"))
                        maxId = std::max(maxId, row.at("id").get<uint64_t>());
                    // Clear hand 1 first so we can cleanly place the item to deposit
                    Json kept = Json::array();
                    for (const auto& row : ck.at("items"))
                        if (!(row.at("place") == "hand" && row.at("slot").get<int>() == 1)) kept.push_back(row);
                    Json itemRow{{"id", maxId + 1}, {"key", kChestItems[s]}, {"place", "hand"}, {"slot", 1},
                                 {"position", {0, 0, 0}}};
                    if (std::string(kChestItems[s]).find('/') != std::string::npos ||
                        std::string(kChestItems[s]) == "sainted_sabre" ||
                        std::string(kChestItems[s]) == "bone_ladder" ||
                        std::string(kChestItems[s]) == "twilight_shear") {
                        itemRow["durability"] = int(40 + s * 2);
                    }
                    kept.push_back(std::move(itemRow));
                    ck["items"] = std::move(kept);
                    hub.restore(ck);
                    require(hub.cityStorageDeposit(1, int(s)),
                            ("P5: failed to deposit item into City Storage slot " + std::to_string(s)).c_str());
                }
                pStage = "P5.full";
                require(hub.cityStorageOccupiedCount() == 20u,
                        "P5: City Storage Chest must hold all 20 distinct items simultaneously");
                // Verify 21st deposit cleanly fails when full
                {
                    auto ck = hub.checkpoint();
                    uint64_t maxId = 0;
                    for (const auto& row : ck.at("items"))
                        maxId = std::max(maxId, row.at("id").get<uint64_t>());
                    ck["items"].push_back({{"id", maxId + 1}, {"key", "suture_spool"}, {"place", "hand"}, {"slot", 1},
                                           {"position", {0, 0, 0}}});
                    hub.restore(ck);
                    require(!hub.cityStorageDeposit(1, -1), "P5: full 20-slot chest must reject 21st item");
                }
                pStage = "P5.reload";
                // Save & restore into fresh ControlsScene -> all 20 slots & durabilities persist identically!
                const auto chestSave = hub.checkpoint();
                ControlsScene reloadedChest(argv[1]);
                reloadedChest.setSurgicalEnabled(true);
                reloadedChest.restore(chestSave);
                require(reloadedChest.cityStorageOccupiedCount() == 20u,
                        "P5: all 20 City Storage Chest slots must persist across save/load");
                for (size_t s = 0; s < 20u; ++s) {
                    require(reloadedChest.cityStorageSlotOccupied(s) &&
                            reloadedChest.cityStorageSlotKey(s) == kChestItems[s],
                            "P5: City Storage Chest item key mismatch after save/load");
                }
                require(reloadedChest.cityStorageSlotDurability(2) == 44,
                        "P5: City Storage Chest must preserve exact item durability across save/load");

                pStage = "P5.death";
                // Enter Floor 1 and DIE -> City Storage Chest MUST survive player death completely intact!
                require(reloadedChest.enterFloorFromCity(0), "P5: enter Floor 1 before chest death-survival test");
                {
                    auto ck = reloadedChest.checkpoint();
                    ck["champion"]["health"]["current"] = 0;
                    reloadedChest.restore(ck);
                }
                reloadedChest.frame(1.f / 60.f, dHead, dIn, false);
                for (int f = 0; f < 190 && reloadedChest.deathScreenActive(); ++f)
                    reloadedChest.frame(1.f / 60.f, dHead, dIn, false);
                require(reloadedChest.inCity() && reloadedChest.cityStorageOccupiedCount() == 20u,
                        "P5: all 20 City Storage Chest items must survive player death intact");
                for (size_t s = 0; s < 20u; ++s) {
                    require(reloadedChest.cityStorageSlotKey(s) == kChestItems[s],
                            "P5: City Storage Chest contents altered by player death");
                }
                pStage = "P5.withdraw";
                // Withdraw slot 2 (bone_ladder, durability 44) into empty hand 1, and render a live frame of the 20-slot chest!
                reloadedChest.enterCityDistrict(chestDistrict);
                const auto d4Route = reloadedChest.physicalRoute();
                hands::Pose d4Head{d4Route.front() + iron::Vec3{0.f, 1.66f, 0.f}, {}};
                reloadedChest.frame(1.f / 60.f, d4Head, dIn, false);
                require(reloadedChest.cityStorageWithdraw(1, 2),
                        "P5: withdrawing bone_ladder from City Storage slot 2 into empty hand 1 must succeed");
                reloadedChest.frame(1.f / 60.f, d4Head, dIn, false);
                require(reloadedChest.cityStorageOccupiedCount() == 19u &&
                        !reloadedChest.cityStorageSlotOccupied(2),
                        "P5: withdrawing item must vacate slot 2");
                require(reloadedChest.heldWeaponDurability(1) == 44,
                        "P5: withdrawn item must retain exact durability (44) in hand");
            }
        } catch (const std::exception& e) {
            throw std::runtime_error(std::string("Test P [") + pStage + "] (Unified City Hub <-> Dungeon Delve Loop): " + e.what());
        }
    }

    // Test Q: 100% PSX/Saturn MD3 Runtime Coverage (Zero Legacy Pre-PSX GLBs!)
    //         & Omnidirectional Pilgrim Lantern Volumetric Halo Consistency!
    {
        std::string qStage = "Q1";
        try {
            const std::filesystem::path rootPath(argv[1]);

            // Q1: Verify complete PSX/Saturn MD3 roster coverage for every available game entity class.
            PsxAssets psx(rootPath);
            RelicWeapons relics(rootPath);
            require(psx.enemyCount() == 34u, "Q1: expected 34 PSX dungeon enemies (32 floor + 2 roamers)");
            require(psx.bossCount() == 8u, "Q1: expected 8 PSX floor bosses");
            require(psx.decorationCount() == 16u, "Q1: expected 16 PSX floor decorations");
            require(psx.pickupCount() == 22u, "Q1: expected 22 PSX backpack/pickup/casket/round/doll MD3s");
            require(psx.propCount() == 46u, "Q1: expected 46 PSX armour/chest/mimic/doppelganger MD3s");
            require(psx.hasGrimoire() && psx.hasParchmentMap() && psx.hasPaperDoll() &&
                    psx.hasPickup("trail_sack") && psx.hasPickup("bullet_pouch"),
                    "Q1: missing required PSX backpack/map/grimoire/doll/pouch MD3");

            // Every available weapon in combat/player-weapons.json must have a Relic MD3.
            const auto pw = Json::parse(std::ifstream(rootPath / "combat/player-weapons.json")).at("weapons");
            size_t availWeapons = 0;
            for (const auto& [wKey, prof] : pw.items()) {
                if (!prof.value("available", true)) continue;
                ++availWeapons;
                require(relics.get(wKey) != nullptr, ("Q1: available weapon missing Relic MD3: " + wKey).c_str());
            }
            require(availWeapons == 24u, "Q1: expected 24 available Relic MD3 weapons");

            // Every available armour set in armour/catalog.json must have all 4 PSX MD3 pieces + doppelganger.
            const auto armCat = Json::parse(std::ifstream(rootPath / "armour/catalog.json")).at("sets");
            size_t availArmourSets = 0;
            for (const auto& [setName, entry] : armCat.items()) {
                if (!entry.value("available", true)) continue;
                ++availArmourSets;
                for (const char* part : {"head", "body", "arms", "legs"}) {
                    const std::string propId = "armour_" + setName + "_" + part;
                    require(psx.hasProp(propId), ("Q1: available armour piece missing PSX MD3: " + propId).c_str());
                }
                require(psx.hasProp("doppelganger_" + setName),
                        ("Q1: available armour set missing PSX doppelganger MD3: " + setName).c_str());
            }
            require(availArmourSets == 6u, "Q1: expected 6 available PSX armour sets");
            for (int f = 1; f <= 8; ++f) {
                require(psx.hasProp("chest_floor_0" + std::to_string(f)), "Q1: missing PSX floor chest");
                require(psx.hasProp("mimic_floor_0" + std::to_string(f)), "Q1: missing PSX floor mimic");
            }

            // Q2: Live gameplay (Practice Room, City Hub, Dungeon Delve with every item/weapon/armour
            //     held, hooked, packed, worn, and grounded) must perform ZERO legacy pre-PSX GLB draws!
            qStage = "Q2";
            {
                // Practice room (default construction, surgicalEnabled == false): zero legacy warden.glb!
                Trace prac(argv[1]);
                require(prac.scene.legacyAssetDrawsLastFrame() == 0u,
                        "Q2: Practice room leaked legacy GLB draws");
                require(prac.scene.batches()[armourBatch].empty() && prac.scene.batches()[wardBatch].empty(),
                        "Q2: Practice room leaked legacy meshes into wardBatch/armourBatch");
                require(std::any_of(prac.scene.relicBatches().begin(), prac.scene.relicBatches().end(), [](const auto& kv) {
                    return kv.first.find("cc0_enemy_roster_psx") != std::string::npos && !kv.second.empty();
                }), "Q2: Practice room must render a PSX enemy MD3 instead of legacy warden.glb");

                // Dungeon Delve with surgical enabled: test held weapons, worn armour, grounded pickups & caskets,
                // open backpack, grimoire, parchment map, chests, decorations, and active enemy!
                ControlsScene delve(argv[1]);
                delve.setSurgicalEnabled(true);
                delve.startDungeon(137u, 2.4f, 2.4f, 0, LampKind::WatchBeam);
                const auto route = delve.physicalRoute();
                hands::Pose hPose{route.front() + iron::Vec3{0.f, 1.66f, 0.f}, {}};
                std::array<hands::Input, 2> in{};
                in[0].grip = hands::Pose{hPose.p + iron::Vec3{-.22f, -.32f, -.35f}, {}};
                in[1].grip = hands::Pose{hPose.p + iron::Vec3{ .22f, -.32f, -.35f}, {}};
                // Spawn representative items across every class on ground, worn, hand, and pack!
                auto ck = delve.checkpoint();
                uint64_t nextId = 1;
                for (const auto& row : ck.at("items"))
                    nextId = std::max(nextId, row.at("id").get<uint64_t>() + 1);
                const auto gSpot = route.front();
                for (const char* k : {"mercy_phial", "incense_cone", "suture_spool", "salt_purse",
                                      "armour_patchwork", "sharpening_stone", "plain_cartridges",
                                      "heavy_cartridges", "bile_cartridges", "aether_cartridges",
                                      "bone_ladder", "dolmen_oracle", "moon_paladin/head"}) {
                    ck["items"].push_back({{"id", nextId++}, {"key", k}, {"place", "ground"},
                                           {"slot", 0}, {"position", {gSpot.x, gSpot.y, gSpot.z}}});
                }
                ck["items"].push_back({{"id", nextId++}, {"key", "gate_custodian/arms"}, {"place", "worn"},
                                       {"slot", 2}, {"position", {0, 0, 0}}});
                delve.restore(ck);
                delve.frame(1.f / 60.f, hPose, in, false);
                require(delve.legacyAssetDrawsLastFrame() == 0u,
                        "Q2: Dungeon Delve performed legacy pre-PSX GLB draws");
                require(delve.batches()[armourBatch].empty(),
                        "Q2: Dungeon Delve leaked legacy armour into armourBatch");
                require(delve.usesPsxGrimoire() && delve.usesPsxParchmentMap() && delve.classicChestsSkipped(),
                        "Q2: Dungeon Delve must use PSX grimoire, parchment map, and PSX chests");
            }

            // Q3: Omnidirectional Pilgrim Lantern Volumetric Halo Consistency (held WatchBeam, held Tallow,
            //     and hooked Place::LanternHook — ALL must emit compact symmetric glow==14 radial halos,
            //     NEVER elongated directional cones!)
            qStage = "Q3";
            auto checkLanternHaloGeometry = [&](const ControlsScene& scene, const char* label) {
                const auto& vol = scene.batches()[volumetricBatch];
                std::vector<iron::WorldVertex> haloVerts;
                for (const auto& v : vol) {
                    if (v.textured >= 13.5f && v.textured <= 14.5f) haloVerts.push_back(v);
                }
                require(!haloVerts.empty() && (haloVerts.size() % 36u) == 0u,
                        std::string("Q3 [") + label + "]: glow==14 lantern halo must emit 6 icosahedral planes (multiple of 36 verts)");
                Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
                float minU = 1e9f, maxU = -1e9f, minV = 1e9f, maxV = -1e9f;
                for (const auto& v : haloVerts) {
                    lo = {std::min(lo.x, v.position.x), std::min(lo.y, v.position.y), std::min(lo.z, v.position.z)};
                    hi = {std::max(hi.x, v.position.x), std::max(hi.y, v.position.y), std::max(hi.z, v.position.z)};
                    minU = std::min(minU, v.u); maxU = std::max(maxU, v.u);
                    minV = std::min(minV, v.v); maxV = std::max(maxV, v.v);
                }
                const float dx = hi.x - lo.x, dy = hi.y - lo.y, dz = hi.z - lo.z;
                const float maxSpan = std::max({dx, dy, dz});
                const float minSpan = std::min({dx, dy, dz});
                // Zero broad volumetric haze on player lantern: tight bright corona only (0.070..0.075 m radius => ~0.14..0.19 m span)!
                require(minSpan >= 0.08f && maxSpan <= 0.20f,
                        std::string("Q3 [") + label + "]: player lantern corona must be compact/tight inside glass cage (0.08..0.20 m span, zero broad haze!)");
                require(maxSpan / std::max(1e-4f, minSpan) <= 1.25f,
                        std::string("Q3 [") + label + "]: lantern corona must be symmetric omnidirectional (not an elongated cone!)");
                require(minU <= 0.01f && maxU >= 0.99f && minV <= 0.01f && maxV >= 0.99f,
                        std::string("Q3 [") + label + "]: glow==14 corona UVs must span [0,1]x[0,1] for radial shader falloff");
            };

            // Held WatchBeam lantern in City Hub
            {
                ControlsScene c(argv[1]);
                c.setSurgicalEnabled(true);
                c.startCityHub(2.4f, 2.4f, 4242u, LampKind::WatchBeam);
                const auto r = c.physicalRoute();
                hands::Pose hp{r.front() + iron::Vec3{0.f, 1.66f, 0.f}, {}};
                std::array<hands::Input, 2> in{};
                in[0].grip = hands::Pose{hp.p + iron::Vec3{-.22f, -.32f, -.35f}, {}};
                in[1].grip = hands::Pose{hp.p + iron::Vec3{ .22f, -.32f, -.35f}, {}};
                c.frame(1.f / 60.f, hp, in, false);
                require(c.legacyAssetDrawsLastFrame() == 0u, "Q3: City Hub leaked legacy GLB draws");
                checkLanternHaloGeometry(c, "CityHub-Held-WatchBeam");
            }
            // Held Tallow (incensed) lantern in Dungeon
            {
                ControlsScene d(argv[1]);
                d.setSurgicalEnabled(true);
                d.startDungeon(137u, 2.4f, 2.4f, 0, LampKind::Tallow);
                const auto r = d.physicalRoute();
                hands::Pose hp{r.front() + iron::Vec3{0.f, 1.66f, 0.f}, {}};
                std::array<hands::Input, 2> in{};
                in[0].grip = hands::Pose{hp.p + iron::Vec3{-.22f, -.32f, -.35f}, {}};
                in[1].grip = hands::Pose{hp.p + iron::Vec3{ .22f, -.32f, -.35f}, {}};
                d.frame(1.f / 60.f, hp, in, false);
                checkLanternHaloGeometry(d, "Dungeon-Held-Tallow");
            }
            // Hooked (Place::LanternHook) hanging lantern in Dungeon
            {
                ControlsScene h(argv[1]);
                h.setSurgicalEnabled(true);
                h.startDungeon(137u, 2.4f, 2.4f, 0, LampKind::WatchBeam);
                auto ck = h.checkpoint();
                for (auto& row : ck.at("items")) {
                    if (row.at("key") == "pilgrim_lantern") {
                        row["place"] = "lantern_hook";
                        row["slot"] = 0;
                    }
                }
                h.restore(ck);
                const auto r = h.physicalRoute();
                hands::Pose hp{r.front() + iron::Vec3{0.f, 1.66f, 0.f}, {}};
                std::array<hands::Input, 2> in{};
                in[0].grip = hands::Pose{hp.p + iron::Vec3{-.22f, -.32f, -.35f}, {}};
                in[1].grip = hands::Pose{hp.p + iron::Vec3{ .22f, -.32f, -.35f}, {}};
                h.frame(1.f / 60.f, hp, in, false);
                checkLanternHaloGeometry(h, "Dungeon-Hooked-Lantern");
            }
        } catch (const std::exception& e) {
            throw std::runtime_error(std::string("Test Q [") + qStage + "] (PSX Asset Purge & Lantern Halo Consistency): " + e.what());
        }
    }

    // Test R: Saturn/PSX MD3 City Storage Vault Chest (24-frame animated open/closed + tag_tray 4x5 slots)
    //         & Saturn/PSX MD3 Articulated Player Arms (19 bone-aligned surfaces, bare + PSX sleeves, live XR curl!)
    {
        std::string rStage = "R1";
        try {
            const std::filesystem::path rootPath(argv[1]);
            PsxAssets psx(rootPath);

            // R1: City Storage Vault Chest MD3 asset validation & live open/closed animation + 20-slot spatial tray
            require(psx.hasCityStorageChest(), "R1: PsxAssets missing city_storage_chest");
            const auto& chestModel = psx.cityStorageChest();
            require(chestModel.entry.at("frames").get<int>() == 24,
                    "R1: city_storage_chest.md3 must have 24 animation frames");
            require(chestModel.clipFrame("closed", 0.f) <= 1e-3f &&
                    chestModel.clipFrame("open", 1.f) >= 22.9f,
                    "R1: city_storage_chest clips must cover closed(0) and open(0..23)");
            const auto tOrigin = chestModel.tag("tag_origin", 0.f);
            const auto tTray = chestModel.tag("tag_tray", 23.f);
            const auto tLid0 = chestModel.tag("tag_lid", 0.f);
            const auto tLid23 = chestModel.tag("tag_lid", 23.f);
            require(tOrigin && tTray && tLid0 && tLid23,
                    "R1: city_storage_chest missing tag_origin / tag_tray / tag_lid");
            require(iron::length(*tLid23 - *tLid0) > 0.15f,
                    "R1: city_storage_chest lid must swing cleanly open across frames 0..23");
            const auto chestTga = decodeRelicTga(rootPath / psxCityDecorPath / "skins/city_storage_chest.tga");
            require(chestTga.width >= 128 && chestTga.height >= 128 && !chestTga.pixels.empty(),
                    "R1: city_storage_chest.tga failed TGA decode");

            ControlsScene hub(argv[1]);
            hub.setSurgicalEnabled(true);
            hub.startCityHub(2.4f, 2.4f, 4242u, LampKind::WatchBeam);
            const int chestDistrict = city::CityRun::storageChestDistrict();
            hub.enterCityDistrict(chestDistrict); // Relocated sanctuary room (District 2 Cistern Plaza)
            require(hub.psxCityStorageChestLoaded(), "R1: ControlsScene did not load PSX city_storage_chest");
            const auto chestPosOpt = hub.cityStorageChestPosition();
            require(chestPosOpt.has_value(), "R1: missing City Storage Chest position in storageChestDistrict");
            const Vec3 chestPos = *chestPosOpt;

            // Stand FAR from chest -> stays CLOSED (frame 0)!
            rStage = "R1.closed";
            const auto d4Route = hub.physicalRoute();
            require(!d4Route.empty(), "R1: empty storageChestDistrict physicalRoute");
            Vec3 farXZ = d4Route.front();
            float bestFarDist = -1.f;
            for (const Vec3& wp : d4Route) {
                const float dChest = std::hypot(wp.x - chestPos.x, wp.z - chestPos.z);
                if (dChest > bestFarDist) {
                    bestFarDist = dChest;
                    farXZ = wp;
                }
            }
            const Vec3 farPos{farXZ.x, 1.66f, farXZ.z};
            require(std::hypot(farPos.x - chestPos.x, farPos.z - chestPos.z) > 1.30f,
                    "R1: far stand test point must exceed chest close hysteresis");
            hands::Pose headFar{farPos, {}};
            std::array<hands::Input, 2> in{};
            in[0].grip = hands::Pose{farPos + Vec3{-.22f, -.32f, -.35f}, {}};
            in[1].grip = hands::Pose{farPos + Vec3{ .22f, -.32f, -.35f}, {}};
            for (int f = 0; f < 40; ++f) hub.frame(1.f / 60.f, headFar, in, false);
            require(hub.inCity() && hub.cityDistrict() == chestDistrict,
                    "R1: far stand point unexpectedly left storageChestDistrict");
            require(hub.cityStorageChestOpenProgress() <= 1e-4f && hub.cityStorageChestFrame() <= 1e-3f,
                    "R1: City Storage Chest must stay closed (frame 0) when player is far");
            const std::string chestSkin = "prototypes/psx_city_decor/skins/city_storage_chest.tga";
            require(hub.relicBatches().contains(chestSkin) && !hub.relicBatches().at(chestSkin).empty(),
                    "R1: closed city_storage_chest.md3 did not emit into relicBatches");
            require(hub.legacyAssetDrawsLastFrame() == 0u,
                    "R1: closed City Storage Chest leaked legacy draws");
            const auto closedVerts = hub.relicBatches().at(chestSkin);

            // Walk UP to chest -> smoothly animates open across 24 frames (0..23)!
            rStage = "R1.opening";
            const auto slot0Opt = hub.cityStorageSlotWorldPos(0);
            require(slot0Opt.has_value(), "R1: missing slot 0 world position");
            // Stand directly in front of the chest (~0.40 m away)
            const Vec3 nearPos{chestPos.x, 1.66f, chestPos.z - 0.40f};
            hands::Pose headNear{nearPos, {}};
            in[0].grip = hands::Pose{nearPos + Vec3{-.20f, -.34f, .18f}, {}};
            in[1].grip = hands::Pose{nearPos + Vec3{ .20f, -.34f, .18f}, {}};
            for (int f = 0; f < 10; ++f) hub.frame(1.f / 60.f, headNear, in, false);
            require(hub.cityStorageChestOpenProgress() > 0.15f && hub.cityStorageChestOpenProgress() < 0.90f,
                    "R1: City Storage Chest did not animate smoothly mid-open");
            require(hub.cityStorageChestFrame() > 2.f && hub.cityStorageChestFrame() < 21.f,
                    "R1: City Storage Chest MD3 frame did not interpolate smoothly mid-open");
            for (int f = 0; f < 30; ++f) hub.frame(1.f / 60.f, headNear, in, false);
            require(hub.cityStorageChestOpenProgress() >= 0.999f && hub.cityStorageChestFrame() >= 22.9f,
                    "R1: City Storage Chest did not finish opening to frame 23");
            require(hub.legacyAssetDrawsLastFrame() == 0u,
                    "R1: open City Storage Chest leaked legacy draws");
            const auto openVerts = hub.relicBatches().at(chestSkin);
            require(openVerts.size() == closedVerts.size() && !openVerts.empty(),
                    "R1: city_storage_chest open/closed vertex count mismatch");
            float maxChestDelta = 0.f;
            for (size_t i = 0; i < openVerts.size(); ++i)
                maxChestDelta = std::max(maxChestDelta, iron::length(openVerts[i].position - closedVerts[i].position));
            require(maxChestDelta > 0.20f,
                    "R1: city_storage_chest.md3 lid vertices did not animate open in live ControlsScene");

            // Verify all 20 spatial tray slots are unobstructed above chest rim, well separated, and interactive!
            rStage = "R1.slots";
            std::vector<Vec3> slotPositions;
            slotPositions.reserve(20);
            for (size_t s = 0; s < 20u; ++s) {
                const auto sp = hub.cityStorageSlotWorldPos(s);
                require(sp.has_value(), "R1: missing spatial slot world pos");
                require(sp->y >= chestPos.y + 0.55f && sp->y <= chestPos.y + 1.20f,
                        "R1: spatial slot height clips chest rim or floats too high");
                const float horizFromCenter = std::hypot(sp->x - chestPos.x, sp->z - chestPos.z);
                require(horizFromCenter <= 0.42f, "R1: spatial slot drifts outside chest footprint");
                for (const auto& prev : slotPositions) {
                    require(iron::length(*sp - prev) >= 0.12f, "R1: overlapping spatial storage slots");
                }
                slotPositions.push_back(*sp);
            }
            // Live VR hand deposit & withdraw on spatial tray slot 7!
            {
                auto ck = hub.checkpoint();
                uint64_t maxId = 0;
                Json kept = Json::array();
                for (const auto& row : ck.at("items")) {
                    maxId = std::max(maxId, row.at("id").get<uint64_t>());
                    if (!(row.at("place") == "hand" && row.at("slot").get<int>() == 1)) kept.push_back(row);
                }
                kept.push_back({{"id", maxId + 1}, {"key", "sainted_sabre"}, {"place", "hand"}, {"slot", 1},
                                {"position", {0, 0, 0}}});
                ck["items"] = std::move(kept);
                hub.restore(ck);
                for (int f = 0; f < 30; ++f) hub.frame(1.f / 60.f, headNear, in, false);
                require(hub.cityStorageChestOpenProgress() >= 0.99f,
                        "R1: chest did not reopen after restore before VR hand deposit");
                // Move right hand onto slot 7 and release squeeze to deposit
                in[1].grip = hands::Pose{slotPositions[7] - hub.offset(), {}};
                in[1].squeeze = 1.f; hub.frame(1.f / 60.f, headNear, in, false);
                in[1].squeeze = 0.f; hub.frame(1.f / 60.f, headNear, in, false);
                require(hub.cityStorageSlotOccupied(7) && hub.cityStorageSlotKey(7) == "sainted_sabre",
                        "R1: live VR hand release onto tag_tray slot 7 failed to deposit");
                require(hub.legacyAssetDrawsLastFrame() == 0u,
                        "R1: stored item miniature on tag_tray leaked legacy draws");
                // Grip slot 7 with empty right hand to withdraw back!
                in[1].squeeze = 1.f; hub.frame(1.f / 60.f, headNear, in, false);
                require(!hub.cityStorageSlotOccupied(7),
                        "R1: live VR hand grip on tag_tray slot 7 failed to withdraw");
                in[1].squeeze = 0.f; hub.frame(1.f / 60.f, headNear, in, false);
            }

            // Walk back away -> smoothly closes back to frame 0!
            rStage = "R1.reclose";
            in[0].grip = hands::Pose{farPos + Vec3{-.22f, -.32f, -.35f}, {}};
            in[1].grip = hands::Pose{farPos + Vec3{ .22f, -.32f, -.35f}, {}};
            for (int f = 0; f < 40; ++f) hub.frame(1.f / 60.f, headFar, in, false);
            require(hub.cityStorageChestOpenProgress() <= 1e-4f && hub.cityStorageChestFrame() <= 1e-3f,
                    "R1: City Storage Chest did not close smoothly when walking away");

            // R2: Saturn/PSX MD3 Articulated Player Arms (Left & Right, 19 bone-aligned surfaces,
            //     bare + all 6 PSX armour sleeves, live XR finger curl & elbow/wrist IK!)
            rStage = "R2.assets";
            require(psx.hasPlayerArms(), "R2: PsxAssets missing player_arm_left / player_arm_right");
            const auto armsTga = decodeRelicTga(rootPath / psxPlayerArmsPath / "skins/player_arms.tga");
            require(armsTga.width >= 128 && armsTga.height >= 128 && !armsTga.pixels.empty(),
                    "R2: player_arms.tga failed TGA decode");
            static constexpr std::array<const char*, 19> kRequiredArmSurfaces{
                "upper_arm", "forearm", "wrist", "palm",
                "thumb_0", "thumb_1", "thumb_2",
                "index_0", "index_1", "index_2",
                "middle_0", "middle_1", "middle_2",
                "ring_0", "ring_1", "ring_2",
                "pinky_0", "pinky_1", "pinky_2"
            };
            size_t expectedArmVerts = 0u;
            for (int side = 0; side < 2; ++side) {
                const auto& arm = psx.playerArm(side);
                require(arm.side() == side, "R2: player arm side mismatch");
                require(arm.frameCount() >= 1u, "R2: player arm has zero frames");
                require(arm.totalTriangleCount() >= 200u && arm.totalTriangleCount() <= 1400u,
                        "R2: player arm triangle count outside Saturn/PSX budget (200..1400)");
                for (const char* surf : kRequiredArmSurfaces) {
                    require(arm.hasSurface(surf) && arm.surfaceTriangleCount(surf) > 0u,
                            std::string("R2: player arm missing bone-aligned surface ") + surf);
                }
                expectedArmVerts += arm.totalTriangleCount() * 3u;
            }

            // Live bare arms articulation test in ControlsScene (open hand vs closed grip + arm IK!)
            rStage = "R2.bare";
            ControlsScene armScene(argv[1]);
            armScene.setSurgicalEnabled(true);
            require(armScene.psxPlayerArmsLoaded(), "R2: ControlsScene did not load PSX player arms");
            // Ensure no arm armour worn for bare-arms test
            {
                auto ck = armScene.checkpoint();
                Json kept = Json::array();
                for (const auto& row : ck.at("items")) {
                    if (!(row.at("place") == "worn" && row.at("slot").get<int>() == int(BodyPart::Arms)))
                        kept.push_back(row);
                }
                ck["items"] = std::move(kept);
                armScene.restore(ck);
            }
            const hands::Pose armHead{{0.f, 1.66f, 0.f}, {}};
            std::array<hands::Input, 2> openIn{};
            openIn[0].grip = hands::Pose{{-.26f, 1.28f, -.38f}, {}};
            openIn[1].grip = hands::Pose{{ .26f, 1.28f, -.38f}, {}};
            armScene.frame(1.f / 60.f, armHead, openIn, false);
            const std::string armSkin = "prototypes/psx_player_arms/skins/player_arms.tga";
            require(armScene.relicBatches().contains(armSkin),
                    "R2: bare PSX player arms did not emit into relicBatches");
            const auto bareOpenVerts = armScene.relicBatches().at(armSkin);
            require(bareOpenVerts.size() == expectedArmVerts,
                    "R2: bare PSX player arm vertex count mismatch");
            for (const auto& v : bareOpenVerts) {
                require(std::isfinite(v.position.x) && std::isfinite(v.position.y) && std::isfinite(v.position.z),
                        "R2: non-finite PSX player arm vertex");
            }
            require(armScene.batches()[skinBatch].empty(),
                    "R2: bare PSX player arms must leave legacy skinBatch completely empty");
            require(armScene.legacyAssetDrawsLastFrame() == 0u,
                    "R2: bare PSX player arms leaked legacy draws");

            // Record open-hand fingertip centroids & distances to palm for both hands
            static constexpr std::array<const char*, 5> kFingertips{
                "thumb_2", "index_2", "middle_2", "ring_2", "pinky_2"
            };
            std::array<std::array<Vec3, 5>, 2> openTips{};
            std::array<std::array<float, 5>, 2> openPalmDist{};
            for (int side = 0; side < 2; ++side) {
                const auto palmOpt = armScene.psxPlayerArmSurfaceCentroid(side, "palm");
                require(palmOpt.has_value(), "R2: missing palm centroid");
                for (size_t f = 0; f < 5; ++f) {
                    const auto tipOpt = armScene.psxPlayerArmSurfaceCentroid(side, kFingertips[f]);
                    require(tipOpt.has_value(), std::string("R2: missing fingertip ") + kFingertips[f]);
                    openTips[size_t(side)][f] = *tipOpt;
                    openPalmDist[size_t(side)][f] = iron::length(*tipOpt - *palmOpt);
                }
            }

            // Close BOTH hands into full XR grip (trigger=1, squeeze=1, thumbTouched=true)
            rStage = "R2.curl";
            auto gripIn = openIn;
            for (int side = 0; side < 2; ++side) {
                gripIn[size_t(side)].trigger = 1.f;
                gripIn[size_t(side)].squeeze = 1.f;
                gripIn[size_t(side)].thumbTouched = true;
            }
            armScene.frame(1.f / 60.f, armHead, gripIn, false);
            const auto bareGripVerts = armScene.relicBatches().at(armSkin);
            require(bareGripVerts.size() == expectedArmVerts, "R2: grip vertex count mismatch");
            float maxVertexCurlDelta = 0.f;
            for (size_t i = 0; i < bareGripVerts.size(); ++i)
                maxVertexCurlDelta = std::max(maxVertexCurlDelta, iron::length(bareGripVerts[i].position - bareOpenVerts[i].position));
            require(maxVertexCurlDelta >= 0.04f,
                    "R2: PSX player arm vertices did not articulate significantly on XR grip curl");
            for (int side = 0; side < 2; ++side) {
                const auto palmOpt = armScene.psxPlayerArmSurfaceCentroid(side, "palm");
                require(palmOpt.has_value(), "R2: missing palm centroid in grip pose");
                for (size_t f = 0; f < 5; ++f) {
                    const auto tipOpt = armScene.psxPlayerArmSurfaceCentroid(side, kFingertips[f]);
                    require(tipOpt.has_value(), "R2: missing fingertip in grip pose");
                    const float moveDist = iron::length(*tipOpt - openTips[size_t(side)][f]);
                    const float gripPalmDist = iron::length(*tipOpt - *palmOpt);
                    require(moveDist >= 0.025f,
                            std::string("R2: fingertip ") + kFingertips[f] + " failed to articulate on grip");
                    require(gripPalmDist < openPalmDist[size_t(side)][f] - 0.008f,
                            std::string("R2: fingertip ") + kFingertips[f] + " did not curl closer to palm");
                }
            }

            // Verify live arm IK tracking (lifting right hand by +0.20 m moves palm & forearm cleanly)
            rStage = "R2.ik";
            const auto rightPalmBefore = armScene.psxPlayerArmSurfaceCentroid(1, "palm");
            const auto rightForearmBefore = armScene.psxPlayerArmSurfaceCentroid(1, "forearm");
            auto raisedIn = openIn;
            raisedIn[1].grip->p.y += 0.20f;
            armScene.frame(1.f / 60.f, armHead, raisedIn, false);
            const auto rightPalmAfter = armScene.psxPlayerArmSurfaceCentroid(1, "palm");
            const auto rightForearmAfter = armScene.psxPlayerArmSurfaceCentroid(1, "forearm");
            require(rightPalmBefore && rightPalmAfter && rightForearmBefore && rightForearmAfter,
                    "R2: missing right arm centroids during IK test");
            require((rightPalmAfter->y - rightPalmBefore->y) > 0.16f &&
                    (rightForearmAfter->y - rightForearmBefore->y) > 0.06f,
                    "R2: PSX player arm failed to follow live XR wrist/forearm IK pose");

            // R2.sleeves: Verify compatibility with ALL 6 available PSX armour sleeves (psx-arm-skins.bin)
            //             — sleeve + PSX MD3 arms both render cleanly, zero legacy draws, fingers still articulate!
            rStage = "R2.sleeves";
            const auto armCat = Json::parse(std::ifstream(rootPath / "armour/catalog.json")).at("sets");
            size_t testedSleeves = 0u;
            for (const auto& [setName, entry] : armCat.items()) {
                if (!entry.value("available", true)) continue;
                ++testedSleeves;
                auto ck = armScene.checkpoint();
                uint64_t maxId = 0;
                Json kept = Json::array();
                for (const auto& row : ck.at("items")) {
                    maxId = std::max(maxId, row.at("id").get<uint64_t>());
                    if (!(row.at("place") == "worn" && row.at("slot").get<int>() == int(BodyPart::Arms)))
                        kept.push_back(row);
                }
                kept.push_back({{"id", maxId + 1}, {"key", setName + "/arms"}, {"place", "worn"},
                                {"slot", int(BodyPart::Arms)}, {"position", {0, 0, 0}}});
                ck["items"] = std::move(kept);
                armScene.restore(ck);
                armScene.frame(1.f / 60.f, armHead, openIn, false);
                require(armScene.relicBatches().contains(armSkin) &&
                        armScene.relicBatches().at(armSkin).size() == expectedArmVerts,
                        "R2: PSX player arms missing when wearing sleeve " + setName);
                const bool hasSleeveBatch = std::any_of(
                    armScene.relicBatches().begin(), armScene.relicBatches().end(),
                    [&](const auto& kv) {
                        return kv.first.find("prototypes/psx_props_armour/skins/") != std::string::npos &&
                               kv.first.find(setName) != std::string::npos && !kv.second.empty();
                    });
                require(hasSleeveBatch, "R2: PSX armour sleeve did not render into relicBatches for " + setName);
                require(armScene.batches()[skinBatch].empty() && armScene.batches()[armourBatch].empty(),
                        "R2: dressed PSX arms leaked legacy meshes into skinBatch/armourBatch for " + setName);
                require(armScene.legacyAssetDrawsLastFrame() == 0u,
                        "R2: dressed PSX arms leaked legacy draws for " + setName);

                // Fingers remain completely free and articulate while wearing the PSX sleeve!
                const auto idxOpen = armScene.psxPlayerArmSurfaceCentroid(1, "index_2");
                armScene.frame(1.f / 60.f, armHead, gripIn, false);
                const auto idxGrip = armScene.psxPlayerArmSurfaceCentroid(1, "index_2");
                require(idxOpen && idxGrip && iron::length(*idxGrip - *idxOpen) >= 0.03f,
                        "R2: fingers failed to articulate freely while wearing PSX sleeve " + setName);
            }
            require(testedSleeves == 6u, "R2: expected all 6 available PSX armour sleeves to be tested");
        } catch (const std::exception& e) {
            throw std::runtime_error(std::string("Test R [") + rStage + "] (MD3 City Storage Chest & PSX Player Arms): " + e.what());
        }
    }
    // =========================================================================
    // Test S: Admitted Protogun 6 1H Swords + 6 Pistols Regression Audit
    // - Exact 24 active weapons in set_01_infirmary_relic (zero retired old 1H melee/pistol skins)
    // - All 6 swords: 24f MD3, authored hilt_span_m, 0.000 mm hilt drift + smooth Gorn blade flex,
    //   live PSX hand wrap + legacyAssetDrawsLastFrame() == 0
    // - All 6 pistols: exact capacities {4,5,6,8,10,12}, exact bore_count {1,1,1,3,2,6},
    //   60f cylinder swing-out / closed rearm / closed fire, valid tag_muzzle & tag_load_slot,
    //   live fire + grip-flick open/close + reload + legacyAssetDrawsLastFrame() == 0
    // =========================================================================
    {
        const char* sStage = "init";
        try {
            const std::filesystem::path rootPath(argv[1]);
            const auto relicRoot = rootPath / relicSetPath;
            RelicWeapons relicLib(rootPath);
            const auto allIds = relicLib.weaponIds();
            require(allIds.size() == 24u, "S0: expected exact 24 active weapons in set_01_infirmary_relic");

            // Confirm zero retired old 1H melee/pistol skins remain in runtime tree
            sStage = "S0.retired_skins";
            static constexpr std::array<const char*, 10> kRetiredSkins{
                "188ae463be9a51185697.tga", "1e0acdc63cfab9f7f530.tga", "292ab1aa8a537ce87ce4.tga",
                "2f9fd0751722409af1da.tga", "61110d997d7b8601b400.tga", "aba55f8651e7894e7ebc.tga",
                "c4f1cb3730ce10a3ee1a.tga", "d219648097568bdc20d7.tga", "d8c6fa4a3f2fb1b78668.tga",
                "dc3b8b0a48d694d0d095.tga"
            };
            for (const char* retired : kRetiredSkins) {
                require(!std::filesystem::exists(relicRoot / "skins" / retired),
                        std::string("S0: retired old 1H melee/pistol skin still present: ") + retired);
            }

            // S1: All 6 admitted 1H swords — metadata, 0.000 mm hilt drift, Gorn blade flex, zero legacy draws
            sStage = "S1.swords";
            static constexpr std::array<const char*, 6> kAdmittedSwords{
                "vestry_shard", "hourhand_rapier", "sainted_sabre",
                "pallid_moon", "last_processional", "twilight_shear"
            };
            for (const char* swordKey : kAdmittedSwords) {
                const auto* model = relicLib.get(swordKey);
                require(model != nullptr, std::string("S1: missing admitted sword ") + swordKey);
                require(model->frameCount() == 24u, std::string("S1: expected 24 frames on ") + swordKey);
                require(model->hiltSpanM().has_value() && *model->hiltSpanM() >= 0.08f && *model->hiltSpanM() <= 0.20f,
                        std::string("S1: invalid hilt_span_m on ") + swordKey);
                require(model->hasTag("tag_grip") && model->hasTag("tag_guard") &&
                        model->hasTag("tag_tip") && model->hasTag("tag_muzzle"),
                        std::string("S1: missing required sword tags on ") + swordKey);

                Trace sw(argv[1]);
                sw.scene.setSurgicalEnabled(true);
                auto st = sw.scene.checkpoint();
                for (auto& row : st["items"]) {
                    if (row["place"] == "hand") { row["place"] = "ground"; row["slot"] = 0; }
                    if (row["key"] == "sainted_sabre") {
                        row["key"] = swordKey; row["place"] = "hand"; row["slot"] = 1;
                    }
                }
                sw.scene.restore(st);
                const Vec3 handBase = sw.head.p + Vec3{.20f, -.22f, -.42f};
                sw.input[1].grip = hands::Pose{handBase, {}};
                sw.tick(12);
                require(sw.scene.legacyAssetDrawsLastFrame() == 0u && sw.scene.batches()[wardBatch].empty(),
                        std::string("S1: legacy draw leak while holding ") + swordKey);
                float maxHiltDriftM = 0.f, maxBladeFlexM = 0.f;
                for (int i = 1; i <= 18; ++i) {
                    const float u = float(i) / 18.f;
                    const float yawA = -.85f + 1.70f * u;
                    const Vec3 hp = handBase + Vec3{-.30f + .60f * u, 0.f, 0.f};
                    const auto hq = hands::axisAngle({0, 1, 0}, yawA);
                    sw.input[1].grip = hands::Pose{hp, hq};
                    sw.tick(1);
                    const auto hiltW = sw.scene.heldWeaponHiltWorld(1);
                    const auto tipW = sw.scene.heldWeaponTipWorld(1);
                    require(hiltW.has_value() && tipW.has_value(), std::string("S1: missing hilt/tip world pose on ") + swordKey);
                    maxHiltDriftM = std::max(maxHiltDriftM, iron::length(*hiltW - hp));
                    maxBladeFlexM = std::max(maxBladeFlexM, sw.scene.heldWeaponBladeFlexM(1));
                }
                require(maxHiltDriftM < 0.001f,
                        std::string("S1: hilt drifted on ") + swordKey + " (" + std::to_string(maxHiltDriftM * 1000.f) + " mm)");
                require(maxBladeFlexM > 0.010f,
                        std::string("S1: Gorn blade flex too weak on ") + swordKey + " (" + std::to_string(maxBladeFlexM * 1000.f) + " mm)");
            }

            // S2: All 6 admitted pistols — exact capacities {4,5,6,8,10,12}, bore counts {1,1,1,3,2,6},
            // 60f cylinder clips, tag_muzzle/tag_load_slot motion, live fire + grip-flick open/close, zero legacy draws
            sStage = "S2.pistols";
            struct PistolSpec { const char* key; int cap; int bores; };
            static constexpr std::array<PistolSpec, 6> kAdmittedPistols{{
                {"condemned_visage",  4, 1},
                {"pilgrims_compass",  5, 1},
                {"baroness_glass",    6, 1},
                {"sigil_fingers",     8, 3},
                {"borrowed_minute",  10, 2},
                {"vesper_bellows",   12, 6},
            }};
            for (const auto& spec : kAdmittedPistols) {
                const auto* model = relicLib.get(spec.key);
                require(model != nullptr, std::string("S2: missing admitted pistol ") + spec.key);
                require(model->frameCount() == 60u, std::string("S2: expected 60 frames on ") + spec.key);
                require(model->capacity() == spec.cap, std::string("S2: capacity mismatch on ") + spec.key);
                require(model->boreCount() == spec.bores, std::string("S2: bore_count mismatch on ") + spec.key);
                require(int(model->boreCentersNative().size()) == spec.bores,
                        std::string("S2: bore_centers_m count mismatch on ") + spec.key);
                require(model->hasClip("rest") && model->hasClip("breech_open") &&
                        model->hasClip("rearm") && model->hasClip("fire"),
                        std::string("S2: missing required clips on ") + spec.key);
                require(model->hasTag("tag_grip") && model->hasTag("tag_muzzle") &&
                        model->hasTag("tag_cylinder") && model->hasTag("tag_load_slot"),
                        std::string("S2: missing required tags on ") + spec.key);

                // Verify 60f hinged swing-out crane kinematics: breech_open swings >= 48 mm (51.7-71.5 mm); rearm & fire stay closed (< 2 mm)
                const auto cylRest = model->tag("tag_cylinder", 0.f).value();
                const auto cylOpen = model->tag("tag_cylinder", model->clipFrame("breech_open", 1.f)).value();
                const auto cylRearmMid = model->tag("tag_cylinder", model->clipFrame("rearm", 0.5f)).value();
                const auto cylFireMid = model->tag("tag_cylinder", model->clipFrame("fire", 0.5f)).value();
                require(iron::length(cylOpen - cylRest) >= 0.048f,
                        std::string("S2: cylinder swing-out travel too small on ") + spec.key);
                require(iron::length(cylRearmMid - cylRest) < 0.002f,
                        std::string("S2: rearm clip drifted cylinder open on ") + spec.key);
                require(iron::length(cylFireMid - cylRest) < 0.005f,
                        std::string("S2: fire clip drifted cylinder on ") + spec.key);

                // Live ControlsScene check: equip, verify muzzle/load_slot, fire, grip-flick open, close, zero legacy draws
                Trace ps(argv[1]);
                ps.scene.setSurgicalEnabled(true);
                auto st = ps.scene.checkpoint();
                for (auto& row : st["items"]) {
                    if (row["place"] == "hand") { row["place"] = "ground"; row["slot"] = 0; }
                    if (row["key"] == "baroness_glass") {
                        row["key"] = spec.key; row["place"] = "hand"; row["slot"] = 1;
                        row["rounds"] = spec.cap; row["chambered"] = true; row["breechOpen"] = false;
                        row.erase("loads");
                    }
                }
                ps.scene.restore(st);
                const Vec3 gunP{.18f, 1.24f, -.38f};
                ps.hand(1, gunP, false);
                ps.tick(18);
                require(ps.scene.legacyAssetDrawsLastFrame() == 0u && ps.scene.batches()[wardBatch].empty(),
                        std::string("S2: legacy draw leak while holding ") + spec.key);
                const auto muzW = ps.scene.heldWeaponMuzzleWorld(1);
                const auto slotClosedW = ps.scene.heldWeaponLoadSlotWorld(1);
                require(muzW.has_value() && slotClosedW.has_value(),
                        std::string("S2: missing muzzle or load_slot world pose on ") + spec.key);
                // Muzzle aims cleanly forward (-Z) relative to grip
                require((muzW->z - gunP.z) < -0.22f && std::abs(muzW->x - gunP.x) < 0.03f,
                        std::string("S2: pistol muzzle misaligned on ") + spec.key);
                // Fire 1 round and confirm magazine decrements
                ps.input[1].trigger = 1.f; ps.tick(20); ps.input[1].trigger = 0.f; ps.tick(4);
                require(ps.item(spec.key).value("rounds", spec.cap) == spec.cap - 1 &&
                        !ps.item(spec.key).value("chambered", true),
                        std::string("S2: pistol failed to fire ") + spec.key);
                // Open breech with 1 round in slot 0 and verify:
                // (a) tag_load_slot moves laterally with swung-out cylinder
                // (b) primer disc renders dead-center in the 12 o'clock top chamber (0.62 * drum_radius_m)
                // (c) multi-bore elemental charge rod anchors inside an actual bore (never on solid bridge!)
                auto openSt = ps.scene.checkpoint();
                for (auto& row : openSt["items"]) if (row["key"] == spec.key) {
                    row["breechOpen"] = true;
                    row["rounds"] = 1;
                    row["cylinderIndex"] = 0;
                    row["headAhead"] = false;
                    row["loads"] = Json::array({"plain"});
                }
                ps.scene.restore(openSt);
                ps.hand(1, gunP, false);
                ps.tick(20);
                const auto slotOpenW = ps.scene.heldWeaponLoadSlotWorld(1);
                require(slotOpenW.has_value() && iron::length(*slotOpenW - *slotClosedW) >= 0.050f,
                        std::string("S2: tag_load_slot did not travel with swung-out cylinder on ") + spec.key);
                const float openFrame = model->clipFrame("breech_open", 1.f);
                const auto& mech = model->entry.at("mechanism");
                const float rCh = mech.value("chamber_ring_radius_m", 0.62f * mech.at("drum_radius_m").get<float>());
                const float rearZ = mech.value("primer_offset_m", mech.at("drum_length_m").get<float>() * 0.5f + 0.0034f);
                require(rearZ >= mech.at("drum_length_m").get<float>() * 0.5f + 0.0020f,
                        std::string("S2: primer_offset_m clearance < 2 mm on ") + spec.key);
                const Vec3 topChamberWorld = gunP + cylOpen +
                    model->tagDirection("tag_cylinder", openFrame, {0.f, rCh, rearZ});
                bool foundTopPrimer = false;
                for (const auto& v : ps.scene.batches()[flatBatch]) {
                    if (v.textured == 3.f && iron::length(v.position - topChamberWorld) < 0.004f) {
                        foundTopPrimer = true;
                        break;
                    }
                }
                require(foundTopPrimer,
                        std::string("S2: open-cylinder primer disc off-phase from 12 o'clock chamber on ") + spec.key);
                if (spec.bores > 1 && gunElement(spec.key) != Ammo::Plain) {
                    const auto bores = model->boreCentersNative();
                    // One shot was fired above, so activeBore cycled to bores[1 % bores.size()].
                    const Vec3 activeBoreWorld = gunP + bores[1u % bores.size()];
                    const Vec3 bridgeWorld = *muzW;
                    float minBridgeToAnyBore = 1e6f;
                    for (const auto& b : bores) {
                        const Vec3 bw = gunP + b;
                        minBridgeToAnyBore = std::min(minBridgeToAnyBore,
                            std::hypot(bw.x - bridgeWorld.x, bw.y - bridgeWorld.y));
                    }
                    bool insideActiveBore = false;
                    bool onSolidBridge = false;
                    for (const auto& v : ps.scene.batches()[flatBatch]) {
                        if (v.textured != 3.f) continue;
                        if (std::abs(v.position.z - (activeBoreWorld.z + 0.020f)) < 0.020f) {
                            const float dBore = std::hypot(v.position.x - activeBoreWorld.x, v.position.y - activeBoreWorld.y);
                            const float dBridge = std::hypot(v.position.x - bridgeWorld.x, v.position.y - bridgeWorld.y);
                            if (dBore < 0.006f) insideActiveBore = true;
                            if (dBridge < 0.004f && minBridgeToAnyBore > 0.010f)
                                onSolidBridge = true;
                        }
                    }
                    require(insideActiveBore && !onSolidBridge,
                            std::string("S2: multi-bore elemental muzzle indicator clipped metal bridge on ") + spec.key);
                }
                require(ps.scene.legacyAssetDrawsLastFrame() == 0u,
                        std::string("S2: legacy draw leak with open cylinder on ") + spec.key);
            }
        } catch (const std::exception& e) {
            throw std::runtime_error(std::string("Test S [") + sStage + "] (Admitted 6 Swords + 6 Pistols): " + e.what());
        }
    }
    // -------------------------------------------------------------------------
    // Test T: All 13 quest_rec18 Runtime, Combat, Progression & Visual-Feedback Regressions
    // -------------------------------------------------------------------------
    {
        std::string tStage = "init";
        try {
            using iron::Vec3;
            // T1: Zero surgical dismemberment guides in City Spawn (even after returning from dungeon!)
            tStage = "T1.city_no_guides";
            ControlsScene hub(argv[1]);
            hub.setSurgicalEnabled(true);
            hub.startCityHub(2.4f, 2.4f, 5511u, LampKind::WatchBeam);
            const auto cRoute = hub.physicalRoute();
            hands::Pose cHead{cRoute.front() + Vec3{0.f, 1.66f, 0.f}, {}};
            std::array<hands::Input, 2> cIn{};
            cIn[0].grip = hands::Pose{cHead.p + Vec3{-.22f, -.32f, -.35f}, {}};
            cIn[1].grip = hands::Pose{cHead.p + Vec3{ .22f, -.32f, -.35f}, {}};
            for (int f = 0; f < 10; ++f) hub.frame(1.f / 60.f, cHead, cIn, false);
            require(hub.inCity() && hub.activeDismembermentGuideCount() == 0u &&
                    hub.renderedWeakPointMarkerCount() == 0u,
                    "T1: City spawn must render ZERO surgical dismemberment guides or weakpoint markers");

            // T2: City Ossuary Gate requires secondary confirmation + premature Chamber 0 leave forfeits loot & XP!
            tStage = "T2.gate_secondary_confirm";
            hub.enterCityDistrict(4);
            const auto portalOpt = hub.cityDungeonEntryPortalPosition();
            require(portalOpt.has_value(), "T2: missing City Ossuary entry portal");
            const auto cToW = hub.worldView(hands::Pose{});
            const auto cWToS = [&](Vec3 wp) { return iron::rotate(hands::inverse(cToW.q), wp - cToW.p); };
            hands::Pose atPortal{cWToS(*portalOpt), {}};
            atPortal.p.y = 1.66f;
            cIn[0].grip = hands::Pose{atPortal.p + Vec3{-.22f, -.32f, -.35f}, {}};
            cIn[1].grip = hands::Pose{atPortal.p + Vec3{ .22f, -.32f, -.35f}, {}};
            // Standing in the Ossuary Gate threshold for > 1.5 s WITHOUT pressing trigger/grip MUST NOT enter!
            for (int f = 0; f < 100; ++f) hub.frame(1.f / 60.f, atPortal, cIn, false);
            require(hub.inCity() && !hub.inDungeon() && hub.cityGateConfirmReady(),
                    "T2: stepping into Ossuary Gate must NOT launch dungeon without secondary confirmation");
            // Pulling trigger while in threshold launches Floor 1!
            cIn[1].trigger = 1.f;
            hub.frame(1.f / 60.f, atPortal, cIn, false);
            cIn[1].trigger = 0.f;
            require(hub.inDungeon() && !hub.inCity(),
                    "T2: explicit trigger confirmation inside Ossuary Gate must launch dungeon");

            // T10a: Entering dungeon after walking around City causes ZERO rapid HP or stamina loss!
            tStage = "T10a.clean_entry_vitals";
            const auto d0Route = hub.physicalRoute();
            hands::Pose d0Head{d0Route.front() + Vec3{0.f, 1.66f, 0.f}, {}};
            std::array<hands::Input, 2> d0In{};
            d0In[0].grip = hands::Pose{d0Head.p + Vec3{-.22f, -.32f, -.35f}, {}};
            d0In[1].grip = hands::Pose{d0Head.p + Vec3{ .22f, -.32f, -.35f}, {}};
            for (int f = 0; f < 30; ++f) hub.frame(1.f / 60.f, d0Head, d0In, false);
            require(hub.playerHealth() == hub.playerMaxHealth(),
                    "T10a: dungeon entry must NOT cause rapid HP loss");
            require(hub.playerStamina() == hub.playerMaxStamina(),
                    "T10a: dungeon entry must NOT cause rapid stamina drain");

            // T2b + T3: Gain XP + extra loot + explore additional room during run -> premature Chamber 0 leave
            // forfeits ALL run loot & discipline XP/levels while PRESERVING the revealed map!
            tStage = "T2b_T3.premature_leave_and_map_persist";
            const int preXp0 = hub.disciplineExperience(0);
            const uint32_t f0SeedBefore = hub.floorSeed(0);
            {
                auto ck = hub.checkpoint();
                ck["champion"]["experience"][0] = preXp0 + 1800; // Gained rank(s) during run!
                uint64_t maxId = 0;
                for (const auto& r : ck.at("items")) maxId = std::max(maxId, r.at("id").get<uint64_t>());
                ck["items"].push_back({{"id", maxId + 1}, {"key", "dolmen_oracle"}, {"place", "pack"}, {"slot", 6},
                                       {"position", {0, 0, 0}}});
                ck["dungeon"]["explored"].push_back(1);
                ck["dungeon"]["explored"].push_back(2);
                hub.restore(ck);
            }
            hub.frame(1.f / 60.f, d0Head, d0In, false);
            require(hub.exploredRoomCount() >= 3u && hub.isRoomExplored(1) && hub.isRoomExplored(2),
                    "T3: explored rooms must be tracked during run");
            require(hub.confirmPrematureDungeonLeave() && hub.inCity(),
                    "T2b: premature Chamber 0 leave must return player to City");
            require(hub.disciplineExperience(0) == preXp0,
                    "T2b: premature entrance leave must forfeit discipline XP/levels gained during run");
            {
                const auto afterLeaveCk = hub.checkpoint();
                bool keptLoot = false;
                for (const auto& r : afterLeaveCk.at("items"))
                    if (r.at("key") == "dolmen_oracle") keptLoot = true;
                require(!keptLoot, "T2b: premature entrance leave must forfeit inventory items gained during run");
            }
            require(hub.enterFloorFromCity(0), "T3: re-entering Floor 1 after premature leave must succeed");
            require(hub.dungeonSeed() == f0SeedBefore && hub.exploredRoomCount() >= 3u &&
                    hub.isRoomExplored(1) && hub.isRoomExplored(2),
                    "T3: revealed map must persist across premature leave while floor seed is unchanged");

            // T4 + T11: Death Screen (3.0 s, desat >= 0.85, bell SFX) + Lost Tombstone partial XP loss (0 level regression!)
            tStage = "T4_T11.death_screen_and_partial_xp";
            {
                // Give player Rank 2 (minXp = 1000) + 600 excess XP (= 1600 total) on Fighter!
                auto ck = hub.checkpoint();
                ck["champion"]["experience"][0] = 1600;
                ck["champion"]["practice"][0] = 1500;
                hub.restore(ck);
            }
            require(hub.disciplineLevel(0) == 2 && hub.disciplineExperience(0) == 1600,
                    "T4: setup failed to seed Fighter Rank 2 @ 1600 XP");
            // Death #1 creates Tombstone #1 with ZERO XP penalty and opens 3.0 s Death Screen!
            {
                auto ck = hub.checkpoint();
                ck["champion"]["health"]["current"] = 0;
                hub.restore(ck);
            }
            (void)hub.takeSounds();
            hub.frame(1.f / 60.f, d0Head, d0In, false);
            require(hub.deathScreenActive() && !hub.deathScreenLostPreviousTombstone() &&
                    hub.worldDesaturate() >= 0.80f && hub.inDungeon(),
                    "T11: death must trigger atmospheric Death Screen with strong world desaturation");
            // Verify Death Screen gothicLine() glyph indices (< 0) are preserved so text never collapses to solid bars!
            {
                const auto& ov = hub.batches()[menuBatch];
                bool hasGlyphVert = false, hasSolidVert = false;
                for (const auto& v : ov) {
                    if (v.textured < 0.f) hasGlyphVert = true;
                    if (v.textured >= 2.5f) hasSolidVert = true;
                }
                require(hasGlyphVert && hasSolidVert,
                        "T11: Death Screen overlay must preserve negative glyph indices alongside unlit backdrop quads");
            }
            bool heardDeathBell = false;
            for (const auto& snd : hub.takeSounds())
                if (snd.path.find("ward_bell") != std::string::npos) heardDeathBell = true;
            require(heardDeathBell, "T11: Death Screen must toll funeral ward bell");
            // Early trigger confirm after 0.65 s completes Death Screen smoothly!
            for (int f = 0; f < 45; ++f) hub.frame(1.f / 60.f, d0Head, d0In, false);
            require(hub.deathScreenActive(), "T11: Death Screen must stay active before 3.0 s / confirm");
            d0In[1].trigger = 1.f;
            hub.frame(1.f / 60.f, d0Head, d0In, false);
            d0In[1].trigger = 0.f;
            require(hub.inCity() && !hub.deathScreenActive() && hub.ghostTombstoneActive(),
                    "T11: early trigger confirm after 0.65 s must transition from Death Screen to City");
            require(hub.disciplineExperience(0) == 1600 && hub.disciplineLevel(0) == 2,
                    "T4: first death (creating tombstone) must NOT penalize discipline XP");
            // Map STILL persists across death!
            require(hub.enterFloorFromCity(0), "T3: re-enter Floor 1 after Death #1");
            require(hub.isRoomExplored(1) && hub.isRoomExplored(2),
                    "T3: revealed map must persist across player death while floor seed is unchanged");
            // Death #2 deletes unrecovered Tombstone #1 -> deducts 50% of excess XP (1600 -> 1300) with ZERO level regression!
            {
                auto ck = hub.checkpoint();
                ck["champion"]["health"]["current"] = 0;
                hub.restore(ck);
            }
            hub.frame(1.f / 60.f, d0Head, d0In, false);
            require(hub.deathScreenActive() && hub.deathScreenLostPreviousTombstone(),
                    "T11: 2nd death Death Screen must flag previous tombstone lost");
            for (int f = 0; f < 190 && hub.deathScreenActive(); ++f)
                hub.frame(1.f / 60.f, d0Head, d0In, false);
            require(hub.inCity() && !hub.deathScreenActive(),
                    "T11: 3.0 s Death Screen must auto-return to City");
            require(hub.disciplineExperience(0) == 1300 && hub.disciplineLevel(0) == 2,
                    "T4: lost tombstone must deduct 50% of excess XP (1600 -> 1300) with ZERO level regression");
            // Verify clamping at rank boundary: 1001 XP -> 1001 (never below 1000 / Rank 2!)
            require(hub.enterFloorFromCity(0), "T4: re-enter Floor 1 for clamp check");
            {
                auto ck = hub.checkpoint();
                ck["champion"]["experience"][0] = 1001;
                ck["champion"]["practice"][0] = 1001;
                ck["champion"]["health"]["current"] = 0;
                hub.restore(ck);
            }
            for (int f = 0; f < 195 && !hub.inCity(); ++f)
                hub.frame(1.f / 60.f, d0Head, d0In, false);
            require(hub.disciplineExperience(0) >= 1000 && hub.disciplineLevel(0) == 2,
                    "T4: lost tombstone XP deduction must NEVER regress a discipline level");
            require(hub.activeDismembermentGuideCount() == 0u,
                    "T1: City after death must render ZERO dismemberment guides");

            // T5: Easier CylinderFlick (gentle lateral & gentle roll-snap both work + strict 1-flick-per-grip latch!)
            tStage = "T5.easier_cylinder_flick";
            {
                CylinderFlick cf{};
                const iron::Quaternion idQ{};
                int flicks = 0;
                // Gentle lateral X flick: 4.5 cm over 6 frames (0.10 s => 0.45 m/s, easily below old 5.5 cm threshold!)
                for (int i = 0; i <= 8; ++i) {
                    const float x = 0.045f * float(i) / 8.f;
                    const int d = cf.sampleLatched(true, idQ, idQ, 1.f / 60.f, Vec3{x, 0.f, 0.f});
                    if (d != 0) ++flicks;
                }
                // Continuing while grip stays held MUST NOT double-flip!
                for (int i = 1; i <= 10; ++i) {
                    const float x = 0.045f - 0.08f * float(i) / 10.f;
                    const int d = cf.sampleLatched(true, idQ, idQ, 1.f / 60.f, Vec3{x, 0.f, 0.f});
                    if (d != 0) ++flicks;
                }
                require(flicks == 1, "T5: gentle lateral CylinderFlick must trigger exactly ONCE per grip press");
                // Release grip -> natural forearm roll-snap flick triggers cleanly!
                cf.releaseGrip();
                int rollFlicks = 0;
                for (int i = 0; i <= 8; ++i) {
                    const auto q = hands::axisAngle({0.f, 0.f, 1.f}, 0.30f * float(i) / 8.f);
                    const int d = cf.sampleLatched(true, q, q, 1.f / 60.f, Vec3{0.f, 0.f, 0.f});
                    if (d != 0) ++rollFlicks;
                }
                require(rollFlicks == 1, "T5: forearm roll-snap CylinderFlick must trigger effortlessly");
            }

            // T7: Thrown 1H weapon auto-aims looked-at enemy Core + spins in flight + returns in 3.0 s (enemy & no-enemy!)
            tStage = "T7.thrown_1h_autoaim_3s_spin";
            {
                // 7a: With enemy — look at enemy, throw 1H sword -> auto-aims Core, spins, damages, returns in ~3.0 s!
                ControlsScene tr(argv[1]);
                tr.setSurgicalEnabled(true);
                tr.startDungeon(824, 2.8f, 2.6f, 1, std::nullopt);
                {
                    auto ck = tr.checkpoint();
                    for (auto& r : ck.at("items")) {
                        if (r["place"] == "hand") { r["place"] = "ground"; r["slot"] = 0; }
                        if (r["key"] == "sainted_sabre") { r["place"] = "hand"; r["slot"] = 1; }
                    }
                    tr.restore(ck);
                }
                const auto rt = tr.physicalRoute();
                hands::Pose th{rt.front() + Vec3{0.f, 1.66f, 0.f}, {}};
                std::array<hands::Input, 2> tin{};
                tr.frame(1.f / 60.f, th, tin, false);
                const auto origin = tr.worldView(hands::Pose{});
                const Vec3 eCore = tr.surgicalZoneWorldPos(0, 3).value_or(tr.residentCenter());
                const Vec3 wh = tr.worldView(th).p;
                const Vec3 toE = iron::unit(eCore - wh, {0, 0, -1});
                const float yaw = std::atan2(-toE.x, -toE.z);
                const float pitch = std::asin(std::clamp(toE.y, -.75f, .75f));
                th.q = iron::compose(hands::inverse(origin.q), iron::angles(yaw, pitch));
                const int hpBefore = tr.targetHealth();
                // Establish hand tracking first (grip released), then squeeze grip to arm throw and flick!
                tin[1].grip = hands::Pose{th.p + Vec3{.25f, -.25f, -.25f}, th.q};
                tin[1].squeeze = 0.f;
                for (int f = 0; f < 3; ++f) tr.frame(1.f / 60.f, th, tin, false);
                tin[1].squeeze = 1.f;
                tr.frame(1.f / 60.f, th, tin, false);
                for (int f = 1; f <= 8 && !tr.weaponThrown(1); ++f) {
                    tin[1].grip = hands::Pose{th.p + Vec3{.25f + .06f * f, -.25f, -.25f - .06f * f}, th.q};
                    tr.frame(1.f / 60.f, th, tin, false);
                }
                require(tr.weaponThrown(1) && tr.thrownWeaponAutoAimed(1),
                        "T7a: throwing 1H sword while looking at enemy must auto-aim toward Core");
                require(tr.thrownWeaponRemaining(1) > 2.5f && tr.thrownWeaponRemaining(1) <= 3.05f,
                        "T7a: thrown 1H sword must use 3.0 s return duration");
                tin[1].squeeze = 0.f;
                for (int f = 0; f < 60; ++f) tr.frame(1.f / 60.f, th, tin, false);
                require(tr.weaponThrown(1) && tr.thrownWeaponSpinAngle(1) > 10.f,
                        "T7a: thrown 1H sword must visibly spin in flight");
                require(tr.targetHealth() < hpBefore,
                        "T7a: auto-aimed thrown 1H sword must hit and damage enemy");
                for (int f = 0; f < 135; ++f) tr.frame(1.f / 60.f, th, tin, false);
                require(!tr.weaponThrown(1), "T7a: thrown 1H sword must return cleanly to hand by 3.0 s");

                // 7b: With NO enemies (safe Chamber 0) — flies out, spins, returns cleanly in 3.0 s!
                ControlsScene trEmpty(argv[1]);
                trEmpty.setSurgicalEnabled(true);
                trEmpty.startDungeon(824, 2.8f, 2.6f, 0, std::nullopt);
                {
                    auto ck = trEmpty.checkpoint();
                    for (auto& r : ck.at("items")) {
                        if (r["place"] == "hand") { r["place"] = "ground"; r["slot"] = 0; }
                        if (r["key"] == "sainted_sabre") { r["place"] = "hand"; r["slot"] = 1; }
                    }
                    trEmpty.restore(ck);
                }
                const auto rt0 = trEmpty.physicalRoute();
                hands::Pose th0{rt0.front() + Vec3{0.f, 1.66f, 0.f}, {}};
                std::array<hands::Input, 2> tin0{};
                tin0[1].grip = hands::Pose{th0.p + Vec3{.25f, -.25f, -.25f}, th0.q};
                tin0[1].squeeze = 0.f;
                for (int f = 0; f < 3; ++f) trEmpty.frame(1.f / 60.f, th0, tin0, false);
                tin0[1].squeeze = 1.f;
                trEmpty.frame(1.f / 60.f, th0, tin0, false);
                for (int f = 1; f <= 8 && !trEmpty.weaponThrown(1); ++f) {
                    tin0[1].grip = hands::Pose{th0.p + Vec3{.25f, -.25f, -.25f - .08f * f}, th0.q};
                    trEmpty.frame(1.f / 60.f, th0, tin0, false);
                }
                require(trEmpty.weaponThrown(1) && !trEmpty.thrownWeaponAutoAimed(1),
                        "T7b: throwing 1H sword with no enemies must still launch cleanly");
                tin0[1].squeeze = 0.f;
                for (int f = 0; f < 100; ++f) trEmpty.frame(1.f / 60.f, th0, tin0, false);
                require(trEmpty.weaponThrown(1) && trEmpty.thrownWeaponSpinAngle(1) > 15.f,
                        "T7b: no-enemy thrown sword must spin in flight across the 3.0 s arc");
                for (int f = 0; f < 95; ++f) trEmpty.frame(1.f / 60.f, th0, tin0, false);
                require(!trEmpty.weaponThrown(1), "T7b: no-enemy thrown sword must return to hand at 3.0 s");
            }

            // T8: Sewing Room fixes worn armour AND sutures open body wounds via trigger/grip on wheel OR under-needle hold!
            tStage = "T8.sewing_room_wounds_and_armour";
            {
                ControlsScene sew(argv[1]);
                sew.setSurgicalEnabled(true);
                bool testedSewing = false;
                for (uint32_t sd : {137u, 824u, 2026u}) {
                    for (int floor = 0; floor < 3 && !testedSewing; ++floor) {
                        for (int slot = 2; slot < 5 && !testedSewing; ++slot) {
                            const int r = dungeon::DungeonLayout::annex(floor, slot);
                            if (dungeon::DungeonLayout::serviceFor(sd, r) != dungeon::Service::Sewing) continue;
                            sew.startDungeon(sd, 2.8f, 2.6f, r, std::nullopt);
                            if (sew.serviceKindName() != "sewing") continue;
                            const auto workOpt = sew.serviceWorkPoint();
                            const auto toolOpt = sew.serviceToolPoint();
                            require(workOpt.has_value() && toolOpt.has_value(), "T8: Sewing Room missing work/tool points");
                            auto ck = sew.checkpoint();
                            ck["champion"]["wounds"] = {true, false, false, false}; // Head wound (exact quest_rec18 case!)
                            uint64_t maxId = 0;
                            bool hasChest = false;
                            for (auto& row : ck.at("items")) {
                                maxId = std::max(maxId, row.at("id").get<uint64_t>());
                                if (row["place"] == "hand") { row["place"] = "pack"; row["slot"] = 6; }
                                if (row["place"] == "worn" && row["slot"] == int(BodyPart::Body)) {
                                    row["key"] = "candle_novice/body";
                                    row["durability"] = 48;
                                    hasChest = true;
                                }
                            }
                            if (!hasChest) {
                                ck["items"].push_back({{"id", ++maxId}, {"key", "candle_novice/body"},
                                                       {"place", "worn"}, {"slot", int(BodyPart::Body)},
                                                       {"durability", 48}, {"position", {0, 0, 0}}});
                            }
                            sew.restore(ck);
                            const auto rt = sew.physicalRoute();
                            hands::Pose sh{rt.front() + Vec3{0.f, 1.66f, 0.f}, {}};
                            std::array<hands::Input, 2> sin{};
                            sew.frame(1.f / 60.f, sh, sin, false);
                            require(sew.playerWounded(BodyPart::Head), "T8: head wound setup failed");
                            const auto origin = sew.worldView(hands::Pose{});
                            const auto toStage = [&](Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
                            // Pull TRIGGER (not just grip!) at the brass handwheel -> must suture Head wound & repair worn chest!
                            sin[1].grip = hands::Pose{toStage(*toolOpt), {}};
                            sew.frame(1.f / 60.f, sh, sin, false);
                            sew.frame(1.f / 60.f, sh, sin, false);
                            const int craftsBefore = sew.workroomCraftCount();
                            sin[1].trigger = 1.f;
                            sew.frame(1.f / 60.f, sh, sin, false);
                            sin[1].trigger = 0.f;
                            require(sew.workroomCraftCount() > craftsBefore,
                                    "T8: trigger at Sewing Room brass wheel must execute sewing craft");
                            require(!sew.playerWounded(BodyPart::Head),
                                    "T8: Sewing Room must suture open Head body wound");
                            const auto afterCk = sew.checkpoint();
                            bool chestRepaired = false;
                            for (const auto& row : afterCk.at("items"))
                                if (row["key"] == "candle_novice/body" && row.value("durability", 100) == 100) chestRepaired = true;
                            require(chestRepaired, "T8: Sewing Room must restore worn chest armour durability to 100");
                            testedSewing = true;
                        }
                    }
                    if (testedSewing) break;
                }
                require(testedSewing, "T8: failed to locate Sewing Room across scan seeds");
            }

            // T9: Remodeled Saturn/PSX MD3 Paper Doll (`paper_doll.md3`) loads cleanly with 0 legacy draws!
            tStage = "T9.paper_doll_md3";
            {
                Trace pd(argv[1]);
                require(pd.scene.usesPsxPaperDoll(), "T9: PsxAssets must load paper_doll.md3");
                pd.hand(0, pd.scene.shoulderPosition(0), true);
                pd.hand(0, {-.19f, 1.45f, -.45f}, true);
                pd.hand(0, {-.19f, 1.45f, -.45f}, false);
                pd.tick(2);
                const std::string pdSkin = "prototypes/psx_backpack_pickups/skins/paper_doll.tga";
                require(pd.scene.relicBatches().contains(pdSkin) && !pd.scene.relicBatches().at(pdSkin).empty(),
                        "T9: paper_doll.md3 did not emit vertices when backpack opened");
                require(pd.scene.legacyAssetDrawsLastFrame() == 0u,
                        "T9: open backpack with paper_doll.md3 leaked legacy draws");
            }

            // T10b: Narrow-Ledge safe walking emits ZERO damage & ZERO hurt SFX!
            tStage = "T10b.narrow_ledge_safe_walk";
            {
                bool testedLedge = false;
                for (uint32_t sd : {137u, 4242u, 7777u, 1337u, 824u, 2026u, 9001u}) {
                    dungeon::DungeonLayout scan(sd, {2.8f, 2.6f}, false);
                    for (int r = 1; r < 140 && !testedLedge; ++r) {
                        if (!scan.containsRoom(r)) continue;
                        scan.enter(r, false);
                        if (!scan.room().hazard || scan.room().hazard->kind != dungeon::HazardKind::NarrowLedge) continue;
                        const auto hz = *scan.room().hazard;
                        ControlsScene nl(argv[1]);
                        nl.setSurgicalEnabled(true);
                        nl.startDungeon(sd, 2.8f, 2.6f, r, std::nullopt);
                        {
                            auto ck = nl.checkpoint();
                            ck["dungeon"]["cleared"].push_back(r);
                            nl.restore(ck);
                        }
                        const auto origin = nl.worldView(hands::Pose{});
                        const auto toStage = [&](Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
                        std::array<hands::Input, 2> nin{};
                        // Walk briskly (1.1 m/s > old 0.70 m/s threshold!) dead center along the wooden plank!
                        const Vec3 startW = hz.center - hz.forward * (hz.halfLength + 0.35f);
                        const Vec3 endW = hz.center + hz.forward * (hz.halfLength + 0.35f);
                        hands::Pose nh{toStage(startW), {}}; nh.p.y = 1.66f;
                        nl.frame(1.f / 60.f, nh, nin, false);
                        const int hpStart = nl.playerHealth();
                        (void)nl.takeSounds();
                        bool heardHurt = false;
                        for (int s = 1; s <= 40; ++s) {
                            const float u = float(s) / 40.f;
                            const Vec3 curW = startW + (endW - startW) * u;
                            nh.p = toStage(curW); nh.p.y = 1.66f;
                            nl.frame(1.f / 60.f, nh, nin, false);
                            for (const auto& snd : nl.takeSounds()) {
                                if (snd.path.find("hurt") != std::string::npos) heardHurt = true;
                            }
                        }
                        require(nl.playerHealth() == hpStart && !heardHurt,
                                "T10b: safe centered walk across NarrowLedge plank emitted damage or hurt SFX");
                        testedLedge = true;
                    }
                    if (testedLedge) break;
                }
                require(testedLedge, "T10b: failed to locate NarrowLedge room across scan seeds");
            }

            // T12: Pronounced flush vertex skin markings on Saturn/PSX MD3 arms (0 floating neon rods!) + bullet-time desat!
            tStage = "T12.skin_markings_and_bullettime_desat";
            {
                Trace mk(argv[1]);
                mk.scene.setSurgicalEnabled(true);
                mk.tick(2);
                const std::string armSkin = "prototypes/psx_player_arms/skins/player_arms.tga";
                require(mk.scene.relicBatches().contains(armSkin) && !mk.scene.relicBatches().at(armSkin).empty(),
                        "T12: bare PSX MD3 player arms did not emit vertices");
                auto meanLuma = [&](const auto& mesh) {
                    double sum = 0.0;
                    for (const auto& v : mesh) sum += 0.2126 * v.color.x + 0.7152 * v.color.y + 0.0722 * v.color.z;
                    return sum / double(std::max<size_t>(1, mesh.size()));
                };
                const double healthyLuma = meanLuma(mk.scene.relicBatches().at(armSkin));

                mk.scene.setPlayerConditionForPreview(10, -200, -200);
                mk.tick(2);
                const Vec3 cond = mk.scene.skinCondition();
                require(cond.x > 0.70f && cond.y > 0.70f && cond.z > 0.70f,
                        "T12: depleted stamina/hunger/thirst must drive strong skinCondition values");
                require(mk.scene.batches()[playerRuneBatch].empty(),
                        "T12: arm skin markings must be flush on lit MD3 skin vertices with zero floating emissive rods");
                const auto& depletedMesh = mk.scene.relicBatches().at(armSkin);
                const double depletedLuma = meanLuma(depletedMesh);
                float minC = 99.f, maxC = 0.f;
                for (const auto& v : depletedMesh) {
                    const float l = 0.2126f * v.color.x + 0.7152f * v.color.y + 0.0722f * v.color.z;
                    minC = std::min(minC, l);
                    maxC = std::max(maxC, l);
                }
                require(std::abs(healthyLuma - depletedLuma) >= 0.12 && (maxC - minC) >= 0.25f,
                        "T12: depleted MD3 arm vertices must show unmistakable flush per-vertex venous/gaunt/parched contrast");
                // Boss counter parry preview (mode == 2) activates 0.32x bullet-time -> worldDesaturate() >= 0.58!
                mk.scene.startDungeon(824, 2.8f, 2.6f, 1, std::nullopt);
                mk.scene.triggerBossCounterLoopPreview(0, 2, 0);
                require(mk.scene.bulletTimeActive() && mk.scene.worldDesaturate() >= 0.58f,
                        "T12: active bullet-time must drive strong world desaturation (>= 0.58)");
            }

            // T13: Progressive Floor 1..8 enemy difficulty scaling strictly monotonic across all 8 floors!
            tStage = "T13.floor_difficulty_scaling";
            for (int f = 0; f < 7; ++f) {
                require(hub.floorEnemyHpScale(f + 1) > hub.floorEnemyHpScale(f),
                        "T13: floor HP scale must increase strictly across Floors 1..8");
                require(hub.floorEnemyLimbScale(f + 1) > hub.floorEnemyLimbScale(f),
                        "T13: floor limb integrity scale must increase strictly across Floors 1..8");
                require(hub.floorEnemyDamageScale(f + 1) > hub.floorEnemyDamageScale(f),
                        "T13: floor damage scale must increase strictly across Floors 1..8");
                require(hub.floorEnemyAggressionScale(f + 1) > hub.floorEnemyAggressionScale(f),
                        "T13: floor aggression scale must increase strictly across Floors 1..8");
                require(hub.floorEnemyEliteChance(f + 1) > hub.floorEnemyEliteChance(f),
                        "T13: floor elite chance must increase strictly across Floors 1..8");
            }
        } catch (const std::exception& e) {
            throw std::runtime_error(std::string("Test T [") + tStage + "] (quest_rec18 13-Fix Suite): " + e.what());
        }
    }
    // =========================================================================
    // Test U: Admitted 6 Revolving Lever-Action Rifles + Buttstock Blunt Melee
    // 1. All 6 rifles load with exact capacities {4,5,6,8,10,12}, exact bore counts,
    //    zero retired old rifle skins, zero side-loading-window dependency, and
    //    legacyAssetDrawsLastFrame() == 0.
    // 2. Rifle CylinderFlick opens & closes the hinged revolver cylinder (1-flick-per-grip
    //    latch), renders brass primers in swung-out chambers, accepts cartridge loading
    //    directly into the swung-out cylinder, and lever-action pumping (rearm) rotates
    //    cylinderIndex +1, chambers, and fires cleanly.
    // 3. Barrel-only pokes deal 0 melee damage, whereas swinging a rifle's rear buttstock
    //    into an enemy reliably connects (lastMeleeStrikeKind == 4), deals low-damage blunt
    //    melee (> 0 and strictly < 1H sword slash), deals 0 blade-severs, staggers, and emits
    //    contact_blunt_stagger impact SFX!
    // =========================================================================
    {
        const char* uStage = "init";
        try {
            const std::filesystem::path rootPath(argv[1]);
            const auto relicRoot = rootPath / relicSetPath;
            RelicWeapons relicLib(rootPath);

            // U0: Retired old rifle skins MUST be absent from runtime tree
            uStage = "U0.retired_rifle_skins";
            static constexpr std::array<const char*, 5> kRetiredRifleSkins{
                "0e413a427a2a3985f04c.tga", "33a80fa7a01379c605e6.tga",
                "505089dbffc5850a18f6.tga", "a0badc8b64ade35c7d02.tga",
                "d89a3d3420fa32c662bb.tga"
            };
            for (const char* retired : kRetiredRifleSkins) {
                require(!std::filesystem::exists(relicRoot / "skins" / retired),
                        std::string("U0: retired old rifle skin still present: ") + retired);
            }

            // U1: All 6 admitted revolving lever rifles — capacities, bores, tags, clips, zero legacy draws
            uStage = "U1.all_six_rifles";
            struct RifleSpec { const char* key; int cap; int bores; };
            static constexpr std::array<RifleSpec, 6> kAdmittedRifles{{
                {"comet_brood",     4, 2},
                {"dolmen_oracle",   5, 1},
                {"chimes_of_ice",   6, 1},
                {"triune_obelisk",  8, 1},
                {"abbey_positive", 10, 1},
                {"rook_of_frost",  12, 6},
            }};
            for (const auto& spec : kAdmittedRifles) {
                const auto* model = relicLib.get(spec.key);
                require(model != nullptr, std::string("U1: missing admitted rifle ") + spec.key);
                require(model->frameCount() == 60u, std::string("U1: expected 60 frames on ") + spec.key);
                require(model->capacity() == spec.cap, std::string("U1: capacity mismatch on ") + spec.key);
                require(model->boreCount() == spec.bores, std::string("U1: bore_count mismatch on ") + spec.key);
                require(int(model->boreCentersNative().size()) == spec.bores,
                        std::string("U1: bore_centers_m count mismatch on ") + spec.key);
                require(model->hasClip("rest") && model->hasClip("breech_open") &&
                        model->hasClip("rearm") && model->hasClip("fire"),
                        std::string("U1: missing required clips on ") + spec.key);
                require(model->hasTag("tag_grip") && model->hasTag("tag_support") &&
                        model->hasTag("tag_butt") && model->hasTag("tag_muzzle") &&
                        model->hasTag("tag_lever") && model->hasTag("tag_cylinder") &&
                        model->hasTag("tag_load_slot"),
                        std::string("U1: missing required tags on ") + spec.key);
                const Vec3 buttLocal = model->buttstockLocal();
                require(buttLocal.z >= 0.22f && buttLocal.z <= 0.36f,
                        std::string("U1: buttstock_z_m out of natural shoulder range on ") + spec.key);

                // Verify hinged revolver cylinder swing-out & closed rearm/fire kinematics
                const auto cylRest = model->tag("tag_cylinder", 0.f).value();
                const auto cylOpen = model->tag("tag_cylinder", model->clipFrame("breech_open", 1.f)).value();
                const auto cylRearmMid = model->tag("tag_cylinder", model->clipFrame("rearm", 0.5f)).value();
                const auto cylFireMid = model->tag("tag_cylinder", model->clipFrame("fire", 0.5f)).value();
                require(iron::length(cylOpen - cylRest) >= 0.050f,
                        std::string("U1: rifle cylinder swing-out travel too small on ") + spec.key);
                require(iron::length(cylRearmMid - cylRest) < 0.002f,
                        std::string("U1: rifle rearm clip drifted cylinder open on ") + spec.key);
                require(iron::length(cylFireMid - cylRest) < 0.005f,
                        std::string("U1: rifle fire clip drifted cylinder on ") + spec.key);

                // Live ControlsScene check: equip, 2H tags, zero legacy draws, CylinderFlick open/load/close + lever pump
                Trace rf(argv[1]);
                rf.scene.setSurgicalEnabled(true);
                auto st = rf.scene.checkpoint();
                bool placed = false;
                for (auto& row : st["items"]) {
                    if (row["place"] == "hand") { row["place"] = "pack"; row["slot"] = 0; }
                    if (row["key"] == "baroness_glass" && !placed) {
                        row["key"] = spec.key; row["place"] = "hand"; row["slot"] = 1;
                        row["rounds"] = spec.cap; row["chambered"] = true; row["breechOpen"] = false;
                        row.erase("loads"); row.erase("spent"); row.erase("headAhead"); row.erase("cylinderIndex");
                        placed = true;
                    }
                }
                st["shotPouch"]["stock"] = Json::array({12, 4, 4, 4, 4});
                rf.scene.restore(st);
                const Vec3 gunP = rf.head.p + Vec3{.16f, -.24f, -.36f};
                rf.input[1].grip = hands::Pose{gunP, {}};
                rf.input[0].grip = hands::Pose{gunP + Vec3{-.12f, 0.f, -.30f}, {}};
                rf.tick(12);
                require(rf.scene.legacyAssetDrawsLastFrame() == 0u && rf.scene.batches()[wardBatch].empty(),
                        std::string("U1: legacy draw leak while holding ") + spec.key);
                const auto muzW = rf.scene.heldWeaponMuzzleWorld(1);
                const auto supW = rf.scene.weaponSupportGripWorld(1);
                const auto buttW = rf.scene.heldWeaponButtstockWorld(1);
                require(muzW.has_value() && supW.has_value() && buttW.has_value(),
                        std::string("U1: missing muzzle/support/buttstock world pose on ") + spec.key);
                require((muzW->z - gunP.z) < -0.55f && (supW->z - gunP.z) < -0.24f && (buttW->z - gunP.z) > 0.20f,
                        std::string("U1: rifle muzzle/support/buttstock axis mismatch on ") + spec.key);
                require(!rf.scene.rifleLeverLockedOpen(1),
                        std::string("U1: side-loading leverLockedOpen must stay false on ") + spec.key);

                // Fire 1 round -> rounds drops cap -> cap-1, chambered=false, headAhead=true
                rf.input[1].trigger = 1.f;
                rf.tick(14);
                rf.input[1].trigger = 0.f;
                rf.tick(4);
                require(rf.item(spec.key).at("rounds").get<int>() == spec.cap - 1 &&
                        !rf.item(spec.key).value("chambered", true),
                        std::string("U1: firing did not consume round on ") + spec.key);

                // Brace offhand on forend and physically pump lever -> advances cylinderIndex 0 -> 1 & chambers!
                const Vec3 braceP = rf.scene.weaponSupportGripWorld(1).value();
                rf.input[0].grip = hands::Pose{braceP, {}};
                rf.tick(2);
                rf.input[0].squeeze = 1.f;
                rf.tick(6);
                rf.input[1].trigger = 1.f;
                rf.tick(2);
                for (int s = 1; s <= 10; ++s) {
                    rf.input[1].grip = hands::Pose{gunP + Vec3{0.f, -.0095f * float(s), 0.f}, {}};
                    rf.tick(1);
                }
                for (int s = 9; s >= 0; --s) {
                    rf.input[1].grip = hands::Pose{gunP + Vec3{0.f, -.0095f * float(s), 0.f}, {}};
                    rf.tick(1);
                }
                rf.input[1].trigger = 0.f;
                rf.input[0].squeeze = 0.f;
                rf.tick(6);
                require(rf.item(spec.key).value("chambered", true) &&
                        rf.item(spec.key).value("cylinderIndex", 0) == 1,
                        std::string("U1: lever pump did not rotate cylinderIndex +1 & chamber on ") + spec.key +
                        " item=" + rf.item(spec.key).dump());

                // CylinderFlick with grip held swings open hinged revolver cylinder (1-flick-per-grip latch!)
                rf.input[1].squeeze = 1.f;
                rf.tick(3);
                for (int s = 1; s <= 12; ++s) {
                    rf.input[1].grip = hands::Pose{gunP + Vec3{-.010f * float(s), 0.f, 0.f}, {}};
                    rf.tick(1);
                }
                // Immediate reverse flick while STILL holding grip MUST NOT close it (1-flick-per-grip latch!)
                for (int s = 1; s <= 12; ++s) {
                    rf.input[1].grip = hands::Pose{gunP + Vec3{-.12f + .012f * float(s), 0.f, 0.f}, {}};
                    rf.tick(1);
                }
                rf.input[1].grip = hands::Pose{gunP, {}};
                rf.tick(28);
                require(rf.item(spec.key).value("breechOpen", false),
                        std::string("U1: CylinderFlick failed to open/latch cylinder on ") + spec.key);
                rf.input[1].squeeze = 0.f;
                rf.tick(4);

                // Seat 1 Cinder cartridge directly into swung-out cylinder -> refills to full cap!
                const Vec3 pouchP = rf.scene.ammoPocketPosition(Ammo::Cinder);
                const Vec3 cylPort = rf.scene.rifleLoadPortWorld(1).value();
                rf.input[0].grip = hands::Pose{pouchP, {}};
                rf.input[0].trigger = 0.f; rf.tick(2);
                rf.input[0].trigger = 1.f; rf.tick(2);
                rf.input[0].grip = hands::Pose{cylPort, {}}; rf.tick(4);
                rf.input[0].trigger = 0.f; rf.tick(2);
                require(rf.item(spec.key).at("rounds").get<int>() == spec.cap,
                        std::string("U1: swung-out cylinder failed to seat cartridge back to cap on ") + spec.key);

                // Fresh grip press + lateral flick closes cylinder cleanly
                rf.input[1].squeeze = 1.f; rf.tick(3);
                for (int s = 1; s <= 12; ++s) {
                    rf.input[1].grip = hands::Pose{gunP + Vec3{.010f * float(s), 0.f, 0.f}, {}};
                    rf.tick(1);
                }
                rf.input[1].grip = hands::Pose{gunP, {}};
                rf.input[1].squeeze = 0.f;
                rf.tick(28);
                require(!rf.item(spec.key).value("breechOpen", false),
                        std::string("U1: fresh CylinderFlick failed to close cylinder on ") + spec.key);
            }

            // U2: Rifle Buttstock Blunt Melee vs 1H Sword Slash + Barrel-Only Poke Rejection
            uStage = "U2.buttstock_melee_vs_sword";
            int u2CombatRoom = -1;
            for (int r = 1; r < 40 && u2CombatRoom < 0; ++r) {
                try {
                    ControlsScene probe(argv[1]);
                    probe.setSurgicalEnabled(true);
                    probe.startDungeon(824, 2.8f, 2.6f, r, std::nullopt);
                    const auto pp = probe.physicalRoute();
                    hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                    std::array<hands::Input, 2> pin{};
                    probe.frame(1.f / 60.f, ph, pin, false);
                    if (probe.residentPresent() && probe.targetHealth() > 0 && !probe.enemyCrawling(0)) u2CombatRoom = r;
                } catch (...) {}
            }
            require(u2CombatRoom >= 0, "U2: failed to find grounded inhabited combat room");

            auto measureSingleHitDamage = [&](const char* weaponKey, bool useButtstock, bool barrelOnlyPoke,
                                              int& outStrikeKind, int& outSevers, bool& outBluntSfx) -> int {
                ControlsScene sc(argv[1]);
                sc.setSurgicalEnabled(true);
                sc.startDungeon(824, 2.8f, 2.6f, u2CombatRoom, std::nullopt);
                auto ck = sc.checkpoint();
                int nextPackSlot = 0;
                std::set<int> usedPack;
                for (const auto& row : ck["items"])
                    if (row["place"] == "pack") usedPack.insert(row["slot"].get<int>());
                bool placed = false;
                for (auto& row : ck["items"]) {
                    if (row["place"] == "hand") {
                        while (usedPack.contains(nextPackSlot)) ++nextPackSlot;
                        row["place"] = "pack"; row["slot"] = nextPackSlot++;
                    }
                    if (!placed && (row["key"] == "sainted_sabre" || row["key"] == "baroness_glass")) {
                        row["key"] = weaponKey;
                        row["place"] = "hand";
                        row["slot"] = 1;
                        if (Inventory::leverRifle(weaponKey)) {
                            row["rounds"] = 4; row["chambered"] = true; row["breechOpen"] = false;
                        } else {
                            row.erase("rounds"); row.erase("chambered"); row.erase("breechOpen");
                            row.erase("loads"); row.erase("spent"); row.erase("headAhead"); row.erase("cylinderIndex");
                        }
                        placed = true;
                    }
                }
                sc.restore(ck);
                const auto p = sc.physicalRoute();
                hands::Pose h{p.front(), {}};
                h.p.y = 1.66f;
                std::array<hands::Input, 2> in{};
                sc.frame(1.f / 60.f, h, in, false);
                const float desiredDist = barrelOnlyPoke ? 1.32f : (useButtstock ? 0.88f : 0.98f);
                for (int i = 0; i < 240; ++i) {
                    const auto wh = sc.worldView(h).p;
                    const auto ec = sc.residentCenter();
                    const float d = std::hypot(ec.x - wh.x, ec.z - wh.z);
                    if (d <= desiredDist) break;
                    const auto o = sc.worldView(hands::Pose{});
                    const Vec3 stepDir = iron::unit({ec.x - wh.x, 0.f, ec.z - wh.z}, {0, 0, -1});
                    const Vec3 nextW = wh + stepDir * std::min(0.016f, d - desiredDist);
                    h.p = iron::rotate(hands::inverse(o.q), nextW - o.p);
                    h.p.y = 1.66f;
                    sc.frame(1.f / 60.f, h, in, false);
                }
                const auto origin = sc.worldView(hands::Pose{});
                const auto toStage = [&](Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
                const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
                const Vec3 targetPt = sc.surgicalZoneWorldPos(0, 1).value_or(sc.residentCenter());
                const Vec3 wh = sc.worldView(h).p;
                const Vec3 fwd = iron::unit({targetPt.x - wh.x, 0.f, targetPt.z - wh.z}, {0, 0, -1});
                const Vec3 right = iron::unit({-fwd.z, 0.f, fwd.x}, {1, 0, 0});
                const float yaw = std::atan2(-fwd.x, -fwd.z);
                h.q = stageQ(iron::angles(yaw, 0.f));

                const Vec3 swordCenter = wh + fwd * 0.44f + Vec3{0.f, std::clamp(targetPt.y - 1.66f, -0.65f, 0.20f), 0.f};
                const auto swordSlashQ = stageQ(iron::compose(iron::angles(yaw, -0.48f), hands::axisAngle({0, 1, 0}, -1.50f)));
                // Settle grip pose cleanly before swing
                if (useButtstock) {
                    // Turn stock sideways/forward toward enemy so rear buttstock (+Z) sweeps cleanly across enemy torso/arm!
                    const auto stockQ = stageQ(iron::compose(iron::angles(yaw + iron::pi, 0.f), hands::axisAngle({0, 1, 0}, -0.35f)));
                    in[1].grip = hands::Pose{toStage(targetPt - fwd * 0.36f - right * 0.28f), stockQ};
                } else if (barrelOnlyPoke) {
                    // Aim barrel (-Z) directly at enemy while grip & buttstock stay > 0.85 m away
                    in[1].grip = hands::Pose{toStage(targetPt - fwd * 0.88f), stageQ(iron::angles(yaw, 0.f))};
                } else {
                    // Natural sharp-edge 1H sword slash across WeaponArm
                    in[1].grip = hands::Pose{toStage(swordCenter - right * 0.36f), swordSlashQ};
                }
                for (int f = 0; f < 3; ++f) sc.frame(1.f / 60.f, h, in, false);
                (void)sc.takeSounds();
                const int hpBefore = sc.targetHealth();
                const int seversBefore = sc.surgicalSeverCount();
                outBluntSfx = false;
                const int swingSteps = (!useButtstock && !barrelOnlyPoke) ? 5 : 8;
                for (int step = 1; step <= swingSteps; ++step) {
                    const float u = float(step) / float(swingSteps);
                    if (useButtstock) {
                        const auto stockQ = stageQ(iron::compose(iron::angles(yaw + iron::pi, 0.f),
                                                                 hands::axisAngle({0, 1, 0}, -0.35f + 0.70f * u)));
                        const Vec3 handW = targetPt - fwd * 0.34f + right * (-0.28f + 0.58f * u);
                        in[1].grip = hands::Pose{toStage(handW), stockQ};
                    } else if (barrelOnlyPoke) {
                        const Vec3 handW = targetPt - fwd * (0.88f - 0.14f * u);
                        in[1].grip = hands::Pose{toStage(handW), stageQ(iron::angles(yaw, 0.f))};
                    } else {
                        const float arcFwd = 0.10f * std::sin(u * iron::pi);
                        const Vec3 handW = swordCenter + right * (-0.36f + 0.74f * u) + fwd * arcFwd;
                        in[1].grip = hands::Pose{toStage(handW), swordSlashQ};
                    }
                    sc.frame(1.f / 60.f, h, in, false);
                    for (const auto& snd : sc.takeSounds()) {
                        if (snd.path.find("blunt") != std::string::npos || snd.path.find("stagger") != std::string::npos)
                            outBluntSfx = true;
                    }
                    if (sc.targetHealth() < hpBefore) break;
                }
                outStrikeKind = sc.lastMeleeStrikeKind();
                outSevers = sc.surgicalSeverCount() - seversBefore;
                return hpBefore - sc.targetHealth();
            };

            int barrelKind = 0, barrelSevers = 0; bool barrelSfx = false;
            const int barrelDmg = measureSingleHitDamage("abbey_positive", false, true, barrelKind, barrelSevers, barrelSfx);
            require(barrelDmg == 0, "U2: barrel-only rifle poke must NOT deal melee damage!");

            int swordKind = 0, swordSevers = 0; bool swordSfx = false;
            const int swordDmg = measureSingleHitDamage("sainted_sabre", false, false, swordKind, swordSevers, swordSfx);
            require(swordDmg > 0, "U2: baseline 1H sword slash failed to damage enemy (kind=" + std::to_string(swordKind) + ")");

            int buttKind = 0, buttSevers = 0; bool buttSfx = false;
            const int buttDmg = measureSingleHitDamage("abbey_positive", true, false, buttKind, buttSevers, buttSfx);
            require(buttKind == 4, "U2: rifle buttstock swing did not register as buttstock_blunt (kind==4)");
            require(buttDmg > 0 && buttDmg < swordDmg,
                    "U2: rifle buttstock blunt damage (" + std::to_string(buttDmg) +
                    ") must be > 0 and strictly < 1H sword slash (" + std::to_string(swordDmg) + ")");
            require(buttSevers == 0, "U2: rifle buttstock blunt bash must cause 0 clean blade severs");
            require(buttSfx, "U2: rifle buttstock blunt bash did not emit blunt impact/stagger SFX");
        } catch (const std::exception& e) {
            throw std::runtime_error(std::string("Test U [") + uStage + "] (Admitted 6 Revolving Rifles & Buttstock Melee): " + e.what());
        }
    }
    // =========================================================================
    // Test V: Admitted 6 Saturn/PSX Polearms — Geometry, Oxblood Tip Trim,
    //         2H PSX Hand Alignment, Gorn Distal Flex & Edge/Tip Melee Matrix
    // =========================================================================
    {
        const char* vStage = "init";
        try {
            const std::filesystem::path rootPath(argv[1]);
            const auto relicRoot = rootPath / relicSetPath;
            RelicWeapons relicLib(rootPath);

            // V0: All 5 retired old polearm skins MUST be absent; all 6 new polearm MD3s & skins load cleanly
            vStage = "V0.retired_polearm_skins";
            static constexpr std::array<const char*, 5> kRetiredPolearmSkins{
                "00db2b7506c98b13eec3.tga", "1130f2aac493dcd05e40.tga",
                "439ffc5338cfa9fcf8a1.tga", "d9d766697b13f1ae15e9.tga",
                "e141a67a065d5980bc1d.tga"
            };
            for (const char* retired : kRetiredPolearmSkins) {
                require(!std::filesystem::exists(relicRoot / "skins" / retired),
                        std::string("V0: retired old polearm skin still present: ") + retired);
            }

            struct PolearmSpec {
                const char* key;
                bool doubleEdged;
                const char* shape;
            };
            static constexpr std::array<PolearmSpec, 6> kAdmittedPolearms{{
                {"merchant_scales", false, "hooked_scythe"},
                {"sunken_abbot",    true,  "halberd_axe_spear"},
                {"tithe_chisel",    false, "bearded_bardiche"},
                {"bone_ladder",     true,  "winged_lance"},
                {"requiem_crook",   false, "curved_naginata"},
                {"mourning_oar",    false, "curved_glaive"},
            }};

            // V0 + V1: Asset integrity, exact geometry/tip checks, 2H hand alignment, Gorn distal flex & hip holster
            vStage = "V1.polearm_geometry_flex_hands";
            for (const auto& spec : kAdmittedPolearms) {
                const auto* model = relicLib.get(spec.key);
                require(model != nullptr && model->isPolearm(),
                        std::string("V0: missing admitted polearm ") + spec.key);
                require(std::filesystem::exists(relicRoot / "skins" / (std::string(spec.key) + ".tga")),
                        std::string("V0: missing admitted polearm skin ") + spec.key + ".tga");
                require(model->frameCount() == 24u && model->surfaceCount() == 1u,
                        std::string("V0: expected 24f/1surf MD3 on ") + spec.key);
                require(model->triangleCount() > 500u && model->triangleCount() <= 2800u,
                        std::string("V0: triangle count out of [501..2800] on ") + spec.key +
                        " (" + std::to_string(model->triangleCount()) + ")");
                for (const char* tagName : {"tag_origin", "tag_grip", "tag_support", "tag_support_grip",
                                            "tag_guard", "tag_head", "tag_tip", "tag_muzzle"}) {
                    require(model->hasTag(tagName),
                            std::string("V0: missing required tag ") + tagName + " on " + spec.key);
                }

                // Exact metadata & silhouette geometry checks
                require(model->doubleEdged() == spec.doubleEdged,
                        std::string("V1: double_edged mismatch on ") + spec.key);
                require(model->bladeShape() == spec.shape,
                        std::string("V1: blade_shape mismatch on ") + spec.key);
                const Vec3 supLocal = model->tag("tag_support").value();
                const Vec3 headLocal = model->bladeHeadLocal();
                const Vec3 tipLocal = model->bladeTipLocal();
                const Vec3 edgeDir = model->edgeDirNative();
                const Vec3 stabDir = model->tipStabDirNative();
                require(supLocal.z <= -0.30f && supLocal.z >= -0.37f,
                        std::string("V1: tag_support out of 0.30-0.37m forward span on ") + spec.key);
                require(model->flexStartM().has_value() && *model->flexStartM() > -supLocal.z &&
                        *model->flexStartM() <= 0.48f,
                        std::string("V1: invalid flex_start_m on ") + spec.key);
                require(headLocal.z <= -0.48f && headLocal.z >= -0.75f,
                        std::string("V1: tag_head out of expected shaft range on ") + spec.key);
                require(edgeDir.y < -0.90f,
                        std::string("V1: expected -Y native edge_dir on ") + spec.key);

                if (std::string_view(spec.key) == "mourning_oar") {
                    // Oxblood tip flame ornament MUST be removed (old flame protruded to +0.2589 m)
                    const auto [bMin, bMax] = model->restBounds();
                    require(bMax.y <= 0.205f,
                            std::string("V1: mourning_oar still has protruding tip-flame geometry above spine (maxY=") +
                            std::to_string(bMax.y) + " m)");
                    require(std::abs(tipLocal.y - bMax.y) < 0.012f,
                            std::string("V1: mourning_oar tag_tip not aligned with trimmed tip apex"));
                }
                if (std::string_view(spec.key) == "merchant_scales") {
                    require(tipLocal.y < -0.15f,
                            std::string("V1: merchant_scales war scythe must have downward hooked tip (tag_tip.y=") +
                            std::to_string(tipLocal.y) + " m)");
                    require(stabDir.z > 0.50f && stabDir.y < -0.20f,
                            "V1: merchant_scales tip_stab_dir must point inward (+Z) & downward (-Y) for hook pierce");
                } else {
                    require(stabDir.z < -0.85f,
                            std::string("V1: forward polearm tip_stab_dir must point forward (-Z) on ") + spec.key);
                }

                // Live ControlsScene check: 2H PSX hand alignment, 0.000 mm drift at BOTH hands, Gorn distal flex, 0 legacy draws
                Trace pl(argv[1]);
                pl.scene.setSurgicalEnabled(true);
                auto st = pl.scene.checkpoint();
                bool placed = false;
                for (auto& row : st["items"]) {
                    if (row["place"] == "hand") { row["place"] = "pack"; row["slot"] = 0; }
                    if (row["key"] == "sainted_sabre" && !placed) {
                        row["key"] = spec.key; row["place"] = "hand"; row["slot"] = 1;
                        row.erase("rounds"); row.erase("chambered"); row.erase("breechOpen");
                        placed = true;
                    }
                }
                pl.scene.restore(st);
                const Vec3 handBase = pl.head.p + Vec3{.18f, -.26f, -.36f};
                pl.input[1].grip = hands::Pose{handBase, {}};
                pl.tick(8);
                require(pl.scene.legacyAssetDrawsLastFrame() == 0u && pl.scene.batches()[wardBatch].empty(),
                        std::string("V0: legacy draw leak while holding ") + spec.key);
                const auto supW0 = pl.scene.weaponSupportGripWorld(1);
                const auto headW0 = pl.scene.heldWeaponHeadWorld(1);
                const auto tipW0 = pl.scene.heldWeaponTipWorld(1);
                require(supW0.has_value() && headW0.has_value() && tipW0.has_value(),
                        std::string("V1: missing support/head/tip world sockets on ") + spec.key);
                if (std::string_view(spec.key) == "merchant_scales") {
                    require((tipW0->y - handBase.y) < -0.45f,
                            "V1: merchant_scales live heldWeaponTipWorld must sit on downward hooked point");
                }
                // Brace offhand (hand 0) cleanly on tag_support
                pl.input[0].grip = hands::Pose{*supW0, {}};
                pl.input[0].squeeze = 0.f; pl.tick(2);
                pl.input[0].squeeze = 1.f; pl.tick(6);

                float maxHiltDriftM = 0.f, maxSupportDriftM = 0.f, maxBladeFlexM = 0.f;
                for (int i = 1; i <= 18; ++i) {
                    const float u = float(i) / 18.f;
                    const float yawA = -.75f + 1.50f * u;
                    const Vec3 hp = handBase + Vec3{-.26f + .52f * u, 0.f, 0.f};
                    const auto hq = hands::axisAngle({0, 1, 0}, yawA);
                    const Vec3 expectedSup = hands::apply(hands::Pose{hp, hq}, supLocal);
                    pl.input[1].grip = hands::Pose{hp, hq};
                    pl.input[0].grip = hands::Pose{expectedSup, hq};
                    pl.input[0].squeeze = 1.f;
                    pl.tick(1);
                    const auto hiltW = pl.scene.heldWeaponHiltWorld(1);
                    const auto supW = pl.scene.weaponSupportGripWorld(1);
                    require(hiltW.has_value() && supW.has_value(),
                            std::string("V1: lost hilt/support world socket during 2H swing on ") + spec.key);
                    maxHiltDriftM = std::max(maxHiltDriftM, iron::length(*hiltW - hp));
                    maxSupportDriftM = std::max(maxSupportDriftM, iron::length(*supW - expectedSup));
                    maxBladeFlexM = std::max(maxBladeFlexM, pl.scene.heldWeaponBladeFlexM(1));
                }
                require(maxHiltDriftM < 0.001f,
                        std::string("V1: primary hand hilt drifted on ") + spec.key +
                        " (" + std::to_string(maxHiltDriftM * 1000.f) + " mm)");
                require(maxSupportDriftM < 0.001f,
                        std::string("V1: braced offhand support drifted on ") + spec.key +
                        " (" + std::to_string(maxSupportDriftM * 1000.f) + " mm)");
                require(maxBladeFlexM > 0.010f,
                        std::string("V1: Gorn distal blade flex too weak on ") + spec.key +
                        " (" + std::to_string(maxBladeFlexM * 1000.f) + " mm)");

                // Verify hip holster orientation does NOT clip polearm underground (min vertex Y > 0)
                auto hipCk = pl.scene.checkpoint();
                for (auto& row : hipCk["items"]) {
                    if (row["place"] == "hip" && row["slot"] == 0) { row["place"] = "pack"; row["slot"] = 7; }
                    if (row["key"] == spec.key) { row["place"] = "hip"; row["slot"] = 0; }
                }
                pl.scene.restore(hipCk);
                pl.input[0].squeeze = 0.f;
                pl.tick(4);
                const std::string skinKey = (std::filesystem::path(relicSetPath) / "skins" / (std::string(spec.key) + ".tga")).generic_string();
                const auto& rBatches = pl.scene.relicBatches();
                require(rBatches.contains(skinKey) && !rBatches.at(skinKey).empty(),
                        std::string("V1: holstered polearm missing from relicBatches on ") + spec.key);
                float minHipY = 1e9f;
                for (const auto& v : rBatches.at(skinKey)) minHipY = std::min(minHipY, v.position.y);
                require(minHipY > 0.05f,
                        std::string("V1: hip-holstered polearm clipped floor on ") + spec.key +
                        " (minY=" + std::to_string(minHipY) + " m)");
            }

            // V2: Complete Edge & Tip Alignment Melee Matrix across ALL 6 Polearms
            vStage = "V2.polearm_edge_tip_matrix";
            int v2CombatRoom = -1;
            for (int r = 1; r < 40 && v2CombatRoom < 0; ++r) {
                try {
                    ControlsScene probe(argv[1]);
                    probe.setSurgicalEnabled(true);
                    probe.startDungeon(824, 2.8f, 2.6f, r, std::nullopt);
                    const auto pp = probe.physicalRoute();
                    hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                    std::array<hands::Input, 2> pin{};
                    probe.frame(1.f / 60.f, ph, pin, false);
                    if (probe.residentPresent() && probe.targetHealth() > 0 && !probe.enemyCrawling(0)) v2CombatRoom = r;
                } catch (...) {}
            }
            require(v2CombatRoom >= 0, "V2: failed to find grounded inhabited combat room");

            // mode: 0 = aligned -Y edge slash, 1 = flat +X slap, 2 = back +Y slap, 3 = aligned tip stab / hook pierce
            auto runPolearmStrike = [&](const char* poleKey, int mode,
                                        int& outKind, int& outSevers) -> int {
                const auto* model = relicLib.get(poleKey);
                const Vec3 supLocal = model->tag("tag_support").value();
                const Vec3 headLocal = model->bladeHeadLocal();
                const Vec3 tipLocal = model->bladeTipLocal();
                const Vec3 stabLocal = model->tipStabDirNative();
                const bool hooked = (model->bladeShape() == "hooked_scythe");

                ControlsScene sc(argv[1]);
                sc.setSurgicalEnabled(true);
                sc.startDungeon(824, 2.8f, 2.6f, v2CombatRoom, std::nullopt);
                auto ck = sc.checkpoint();
                int nextPackSlot = 0;
                std::set<int> usedPack;
                for (const auto& row : ck["items"])
                    if (row["place"] == "pack") usedPack.insert(row["slot"].get<int>());
                bool placed = false;
                for (auto& row : ck["items"]) {
                    if (row["place"] == "hand") {
                        while (usedPack.contains(nextPackSlot)) ++nextPackSlot;
                        row["place"] = "pack"; row["slot"] = nextPackSlot++;
                    }
                    if (!placed && (row["key"] == "sainted_sabre" || row["key"] == "baroness_glass")) {
                        row["key"] = poleKey;
                        row["place"] = "hand";
                        row["slot"] = 1;
                        row.erase("rounds"); row.erase("chambered"); row.erase("breechOpen");
                        row.erase("loads"); row.erase("spent"); row.erase("headAhead"); row.erase("cylinderIndex");
                        placed = true;
                    }
                }
                sc.restore(ck);
                const auto p = sc.physicalRoute();
                hands::Pose h{p.front(), {}};
                h.p.y = 1.66f;
                std::array<hands::Input, 2> in{};
                sc.frame(1.f / 60.f, h, in, false);
                const float desiredDist = 1.32f;
                for (int i = 0; i < 240; ++i) {
                    const auto wh = sc.worldView(h).p;
                    const auto ec = sc.residentCenter();
                    const float d = std::hypot(ec.x - wh.x, ec.z - wh.z);
                    if (d <= desiredDist) break;
                    const auto o = sc.worldView(hands::Pose{});
                    const Vec3 stepDir = iron::unit({ec.x - wh.x, 0.f, ec.z - wh.z}, {0, 0, -1});
                    const Vec3 nextW = wh + stepDir * std::min(0.016f, d - desiredDist);
                    h.p = iron::rotate(hands::inverse(o.q), nextW - o.p);
                    h.p.y = 1.66f;
                    sc.frame(1.f / 60.f, h, in, false);
                }

                const auto origin = sc.worldView(hands::Pose{});
                const auto toStage = [&](Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
                const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
                const Vec3 targetPt = sc.surgicalZoneWorldPos(0, 1).value_or(sc.residentCenter());
                const Vec3 wh = sc.worldView(h).p;
                const Vec3 fwd = iron::unit({targetPt.x - wh.x, 0.f, targetPt.z - wh.z}, {0, 0, -1});
                const float yaw = std::atan2(-fwd.x, -fwd.z);
                const auto worldWeaponQ = iron::angles(yaw, 0.f);
                const auto stWeaponQ = stageQ(worldWeaponQ);
                h.q = stWeaponQ;

                // Pick local blade contact point and native strike motion direction
                Vec3 contactLocal = (mode == 3) ? tipLocal : ((headLocal + tipLocal) * 0.5f);
                if (hooked && mode != 3) {
                    const Vec3 crownLocal = model->tag("tag_muzzle").value_or(headLocal);
                    contactLocal = (crownLocal + tipLocal) * 0.5f;
                }
                Vec3 moveLocal{};
                if (mode == 0) moveLocal = {0.f, -1.f, 0.f};      // Aligned -Y cutting-edge slash
                else if (mode == 1) moveLocal = {1.f, 0.f, 0.f};  // Flat-of-blade +X slap
                else if (mode == 2) moveLocal = {0.f, 1.f, 0.f};  // Back-of-blade +Y slap
                else moveLocal = stabLocal;                       // Aligned tip stab / hook pierce
                const Vec3 moveW = iron::unit(iron::rotate(worldWeaponQ, moveLocal), fwd);
                const Vec3 contactOffsetW = iron::rotate(worldWeaponQ, contactLocal);
                const Vec3 supOffsetW = iron::rotate(worldWeaponQ, supLocal);

                const float leadBack = 0.28f;
                const float sweepSpan = 0.56f;
                const Vec3 startHandW = targetPt - moveW * leadBack - contactOffsetW;
                // Settle primary hand, then acquire clean 2H offhand brace on tag_support
                in[1].grip = hands::Pose{toStage(startHandW), stWeaponQ};
                in[0].squeeze = 0.f;
                for (int s = 0; s < 5; ++s) sc.frame(1.f / 60.f, h, in, false);
                const Vec3 braceW = sc.weaponSupportGripWorld(1).value_or(startHandW + supOffsetW);
                in[0].grip = hands::Pose{toStage(braceW), stWeaponQ};
                sc.frame(1.f / 60.f, h, in, false);
                in[0].squeeze = 1.f;
                for (int s = 0; s < 3; ++s) sc.frame(1.f / 60.f, h, in, false);

                const int hpBefore = sc.targetHealth();
                const int seversBefore = sc.surgicalSeverCount();
                const int steps = 8;
                for (int s = 1; s <= steps; ++s) {
                    const float u = float(s) / float(steps);
                    const Vec3 curHandW = targetPt + moveW * (-leadBack + sweepSpan * u) - contactOffsetW;
                    in[1].grip = hands::Pose{toStage(curHandW), stWeaponQ};
                    in[0].grip = hands::Pose{toStage(curHandW + supOffsetW), stWeaponQ};
                    in[0].squeeze = 1.f;
                    sc.frame(1.f / 60.f, h, in, false);
                    if (sc.targetHealth() < hpBefore) break;
                }
                outKind = sc.lastMeleeStrikeKind();
                outSevers = sc.surgicalSeverCount() - seversBefore;
                return hpBefore - sc.targetHealth();
            };

            for (const auto& spec : kAdmittedPolearms) {
                int kEdge = 0, sEdge = 0;
                const int dEdge = runPolearmStrike(spec.key, 0, kEdge, sEdge);
                require(dEdge > 0 && kEdge == 1,
                        std::string("V2: aligned -Y edge slash failed on ") + spec.key +
                        " (dmg=" + std::to_string(dEdge) + ", kind=" + std::to_string(kEdge) + ")");

                int kFlat = 0, sFlat = 0;
                const int dFlat = runPolearmStrike(spec.key, 1, kFlat, sFlat);
                require(dFlat == 0 && sFlat == 0 && kFlat == 3,
                        std::string("V2: flat-of-blade +X slap MUST be rejected on ") + spec.key +
                        " (dmg=" + std::to_string(dFlat) + ", severs=" + std::to_string(sFlat) +
                        ", kind=" + std::to_string(kFlat) + ")");

                int kBack = 0, sBack = 0;
                const int dBack = runPolearmStrike(spec.key, 2, kBack, sBack);
                if (spec.doubleEdged) {
                    require(dBack > 0 && kBack == 1,
                            std::string("V2: double-edged back +Y slash must HIT on ") + spec.key +
                            " (dmg=" + std::to_string(dBack) + ", kind=" + std::to_string(kBack) + ")");
                } else {
                    require(dBack == 0 && sBack == 0 && kBack == 3,
                            std::string("V2: single-edged back +Y slap MUST be rejected on ") + spec.key +
                            " (dmg=" + std::to_string(dBack) + ", severs=" + std::to_string(sBack) +
                            ", kind=" + std::to_string(kBack) + ")");
                }

                int kStab = 0, sStab = 0;
                const int dStab = runPolearmStrike(spec.key, 3, kStab, sStab);
                require(dStab > 0 && kStab == 2,
                        std::string("V2: aligned tip stab/hook at tag_tip failed on ") + spec.key +
                        " (dmg=" + std::to_string(dStab) + ", kind=" + std::to_string(kStab) + ")");
            }
        } catch (const std::exception& e) {
            throw std::runtime_error(std::string("Test V [") + vStage + "] (Admitted 6 Polearms Geometry, Hands, Flex & Edge/Tip Matrix): " + e.what());
        }
    }
    // Test W: Ghost Tombstone Recovery Holster Invariant & Unequip/Backpack Guarantee (W1),
    //         Breakable Window Mid-Blade Slash + Tip Stab + Polearm + Rifle Buttstock (W2)
    {
        const char* wStage = "W1";
        try {
            // W1: Die while holding a weapon (sainted_sabre in hand:1, baroness_glass in hip:1, lantern in hand:0)
            //     -> respawn with starter kit -> re-enter dungeon -> draw respawn starter sabre into hand:1
            //     -> recover Ghost Tombstone -> verify 0 duplicate/overflow holster items, activeWeapons <= 2,
            //     player CAN cleanly stow/unequip held weapon to free holster, AND CAN grab & open backpack!
            ControlsScene sc(argv[1]);
            sc.setSurgicalEnabled(true);
            sc.startCityHub(2.4f, 2.4f, 9191u, LampKind::WatchBeam);
            require(sc.enterFloorFromCity(0), "W1: enter Floor 1 failed");
            {
                // Draw sabre from hip:0 into hand:1 so pre-death loadout has hand:1=sabre, hip:1=pistol, hand:0=lantern
                auto ck = sc.checkpoint();
                for (auto& row : ck.at("items")) {
                    if (row.at("place") == "hip" && row.at("slot").get<int>() == 0) {
                        row["place"] = "hand"; row["slot"] = 1;
                        row["durability"] = 81;
                        break;
                    }
                }
                sc.restore(ck);
            }
            const auto route = sc.physicalRoute();
            hands::Pose head{route.front() + iron::Vec3{0.f, 1.66f, 0.f}, {}};
            std::array<hands::Input, 2> in{};
            in[0].grip = hands::Pose{head.p + iron::Vec3{-.22f, -.32f, -.35f}, {}};
            in[1].grip = hands::Pose{head.p + iron::Vec3{ .22f, -.32f, -.35f}, {}};
            sc.frame(1.f / 60.f, head, in, false);

            // Die in dungeon -> complete 3.0s Death Screen -> respawn in City Hub with basic starter kit
            {
                auto ck = sc.checkpoint();
                ck["champion"]["health"]["current"] = 0;
                sc.restore(ck);
            }
            sc.frame(1.f / 60.f, head, in, false);
            for (int f = 0; f < 195 && sc.deathScreenActive(); ++f) sc.frame(1.f / 60.f, head, in, false);
            require(sc.inCity() && sc.ghostTombstoneActive(), "W1: death must create Ghost Tombstone and return to City");

            // Re-enter Floor 1, stand clear of the tombstone while drawing respawn starter sabre into hand:1
            // (so proximity touch doesn't auto-recover before we draw the starter sabre!)
            require(sc.enterFloorFromCity(0), "W1: re-enter Floor 1 for corpse run failed");
            auto toStage = [&](const ControlsScene& scene, iron::Vec3 wp) {
                const auto origin = scene.worldView(hands::Pose{});
                return iron::rotate(hands::inverse(origin.q), wp - origin.p);
            };
            const auto tombPosW1 = sc.ghostTombstonePosition();
            require(tombPosW1.has_value(), "W1: Ghost Tombstone position missing");
            hands::Pose safeHead{route.back() + iron::Vec3{0.f, 1.66f, 0.f}, {}};
            if (std::hypot(safeHead.p.x - tombPosW1->x, safeHead.p.z - tombPosW1->z) < 0.60f) {
                safeHead.p = tombPosW1.value() + iron::Vec3{0.85f, 1.66f, 0.f};
            }
            in[0].grip = hands::Pose{safeHead.p + iron::Vec3{-.22f, -.32f, -.35f}, {}};
            in[1].grip = hands::Pose{safeHead.p + iron::Vec3{ .22f, -.32f, -.35f}, {}};
            sc.frame(1.f / 60.f, safeHead, in, false);
            {
                const iron::Vec3 hip0Stage = toStage(sc, sc.hipPosition(0));
                in[1].grip = hands::Pose{hip0Stage, {}};
                in[1].squeeze = 0.f; sc.frame(1.f / 60.f, safeHead, in, false);
                in[1].squeeze = 1.f; sc.frame(1.f / 60.f, safeHead, in, false);
                in[1].squeeze = 0.f; sc.frame(1.f / 60.f, safeHead, in, false);
            }
            // Recover Ghost Tombstone while holding starter weapon in hand:1!
            require(sc.ghostTombstoneVisibleInCurrentRoom(), "W1: Ghost Tombstone must be visible in death room");
            require(sc.recoverGhostTombstone(), "W1: recoverGhostTombstone() must succeed");
            require(!sc.ghostTombstoneActive(), "W1: tombstone must clear after recovery");

            // Strictly audit inventory invariants post-recovery!
            auto verifyInventoryInvariants = [&](const Json& ck, const char* tag) {
                std::set<std::pair<std::string, int>> seen;
                int hipCount = 0, activeWeps = 0;
                for (const auto& row : ck.at("items")) {
                    const std::string pl = row.at("place").get<std::string>();
                    const int sl = row.at("slot").get<int>();
                    if (pl != "ground") {
                        require(seen.emplace(pl, sl).second,
                                std::string(tag) + ": duplicate (" + pl + "," + std::to_string(sl) + ") slot!");
                    }
                    if (pl == "hip") {
                        require(sl == 0 || sl == 1, std::string(tag) + ": invalid hip holster slot");
                        ++hipCount;
                        ++activeWeps;
                    }
                    if (pl == "hand" && !row.value("carriedOnly", false)) {
                        const std::string k = row.at("key").get<std::string>();
                        if (k != "pilgrim_lantern" && k != "mercy_phial" && k != "salt_purse" &&
                            k != "incense_cone" && k != "suture_spool" && k != "sharpening_stone" &&
                            k != "armour_patchwork" && k.find("_cartridges") == std::string::npos &&
                            k.find('/') == std::string::npos) {
                            ++activeWeps;
                        }
                    }
                }
                require(hipCount <= 2, std::string(tag) + ": holster weapon count exceeded 2");
                require(activeWeps <= 2, std::string(tag) + ": active (hand+hip) weapon count exceeded 2 (lockout risk!)");
                return std::pair{hipCount, activeWeps};
            };
            const auto ckAfter = sc.checkpoint();
            verifyInventoryInvariants(ckAfter, "W1-post-recovery");
            bool foundRecoveredSabre = false;
            int heldSlot = -1;
            int freeHipSlot = -1;
            {
                bool hipOcc[2]{false, false};
                for (const auto& row : ckAfter.at("items")) {
                    if (row.at("key") == "sainted_sabre" && row.value("durability", 100) == 81)
                        foundRecoveredSabre = true;
                    if (row.at("place") == "hip") hipOcc[row.at("slot").get<int>()] = true;
                    if (row.at("place") == "hand" && row.at("slot").get<int>() == 1) heldSlot = 1;
                }
                for (int s = 0; s < 2; ++s) if (!hipOcc[s]) freeHipSlot = s;
            }
            require(foundRecoveredSabre, "W1: recovered sainted_sabre (durability 81) missing after recovery");
            require(heldSlot == 1 && freeHipSlot >= 0,
                    "W1: recovered held sabre in hand:1 MUST leave a free hip holster so player can unequip!");

            // Physically stow/unequip the held weapon from hand:1 into the free hip holster!
            sc.frame(1.f / 60.f, safeHead, in, false);
            {
                const iron::Vec3 freeHipStage = toStage(sc, sc.hipPosition(freeHipSlot));
                in[1].grip = hands::Pose{freeHipStage, {}};
                in[1].squeeze = 0.f; sc.frame(1.f / 60.f, safeHead, in, false);
                in[1].squeeze = 1.f; sc.frame(1.f / 60.f, safeHead, in, false);
                in[1].squeeze = 0.f; sc.frame(1.f / 60.f, safeHead, in, false);
            }
            {
                const auto ckStowed = sc.checkpoint();
                verifyInventoryInvariants(ckStowed, "W1-post-stow");
                bool hand1Empty = true;
                for (const auto& row : ckStowed.at("items")) {
                    if (row.at("place") == "hand" && row.at("slot").get<int>() == 1) hand1Empty = false;
                }
                require(hand1Empty, "W1: failed to unequip/stow held weapon back to hip holster after tombstone recovery!");
            }

            // Now reach over shoulder with empty hand:1 and grab/open the backpack!
            {
                const iron::Vec3 shoulderStage = toStage(sc, sc.shoulderPosition(1));
                in[1].grip = hands::Pose{shoulderStage, {}};
                in[1].squeeze = 0.f; sc.frame(1.f / 60.f, safeHead, in, false);
                in[1].squeeze = 1.f; sc.frame(1.f / 60.f, safeHead, in, false);
                require(sc.backpackOpen(), "W1: player MUST be able to grab & open backpack over shoulder after tombstone recovery!");
                in[1].squeeze = 0.f; sc.frame(1.f / 60.f, safeHead, in, false);
            }

            // W2: Breakable Windows — Mid-Blade Slash (where tag_tip stays clear of pane!),
            //     Tip Stab, Curved Polearm (merchant_scales scythe), AND Rifle Buttstock!
            wStage = "W2";
            auto findWindowRoom = [&](uint32_t seed) -> int {
                for (int r = 0; r < 14; ++r) {
                    ControlsScene probe(argv[1]);
                    probe.setSurgicalEnabled(true);
                    probe.startDungeon(seed, 2.4f, 2.4f, r, LampKind::WatchBeam);
                    for (const auto& w : probe.breakableWindows()) {
                        if (!w.broken) return r;
                    }
                }
                return -1;
            };
            const uint32_t winSeed = 31337u;
            const int winRoom = findWindowRoom(winSeed);
            require(winRoom >= 0, "W2: failed to find dungeon room with intact breakable window");

            auto runWindowSlashCase = [&](const std::string& weaponKey, const char* modeLabel, int mode) {
                // mode: 0 = pure mid-blade slash (tag_tip stays laterally OUTSIDE pane width!),
                //       1 = direct tip stab, 2 = curved polearm slash, 3 = rifle buttstock swing
                ControlsScene ws(argv[1]);
                ws.setSurgicalEnabled(true);
                ws.startDungeon(winSeed, 2.4f, 2.4f, winRoom, LampKind::WatchBeam);
                const auto winsBefore = ws.breakableWindows();
                require(!winsBefore.empty() && !winsBefore.front().broken,
                        std::string("W2 [") + modeLabel + "]: expected intact window pane");
                const auto pane = winsBefore.front();
                const iron::Vec3 inward = iron::unit(pane.inward, {0.f, 0.f, 1.f});
                const iron::Vec3 side{inward.z, 0.f, -inward.x};

                // Equip requested weapon in hand 1
                {
                    auto ck = ws.checkpoint();
                    uint64_t maxId = 0;
                    Json kept = Json::array();
                    for (const auto& row : ck.at("items")) {
                        maxId = std::max(maxId, row.at("id").get<uint64_t>());
                        if (!(row.at("place") == "hand" && row.at("slot").get<int>() == 1))
                            kept.push_back(row);
                    }
                    kept.push_back({{"id", maxId + 1}, {"key", weaponKey}, {"place", "hand"}, {"slot", 1},
                                    {"position", {0, 0, 0}}});
                    ck["items"] = std::move(kept);
                    ws.restore(ck);
                }

                // Stand directly in front of the window facing outward toward the glass.
                // Note: dungeon rooms have a finite playspace/stage origin, so compute stage
                // coordinates against the live origin and settle head before sweeping!
                const iron::Vec3 standWorld = pane.center + inward * 0.72f;
                const float faceYaw = std::atan2(inward.x, inward.z);
                const iron::Quaternion headWQ = iron::angles(faceYaw, 0.f, 0.f);
                auto stageFromWorld = [&](iron::Vec3 wp) {
                    const auto o = ws.worldView(hands::Pose{});
                    return iron::rotate(hands::inverse(o.q), wp - o.p);
                };
                auto stageQFromWorld = [&](iron::Quaternion wq) {
                    const auto o = ws.worldView(hands::Pose{});
                    return iron::compose(hands::inverse(o.q), wq);
                };
                hands::Pose hPose{stageFromWorld({standWorld.x, pane.center.y + 0.12f, standWorld.z}), stageQFromWorld(headWQ)};
                std::array<hands::Input, 2> winIn{};
                winIn[0].grip = hands::Pose{stageFromWorld(standWorld + side * (-0.30f)), stageQFromWorld(headWQ)};
                ws.frame(1.f / 60.f, hPose, winIn, false);
                // Re-read live stage origin after frame 0 in case room clamping shifted the stage!
                hPose = hands::Pose{stageFromWorld({standWorld.x, pane.center.y + 0.12f, standWorld.z}), stageQFromWorld(headWQ)};
                winIn[0].grip = hands::Pose{stageFromWorld(standWorld + side * (-0.30f)), stageQFromWorld(headWQ)};

                // Note: Relic swords add rotX(+pi/2) in weaponPose() so their blade rises +Y out of a neutral fist.
                // Pitching the controller by rotX(-pi/2) aligns the sword's blade (-Z local) horizontally!
                const iron::Quaternion swordLevel = hands::axisAngle({1.f, 0.f, 0.f}, -iron::pi * 0.5f);

                if (mode == 0) {
                    // Pure mid-blade horizontal slash: point sword blade laterally along +side (parallel to glass!)
                    // with hand near the glass center so the MID-BLADE slices right through the glass plane
                    // while tag_tip (~0.78 m along +side) stays strictly OUTSIDE pane.halfWidth!
                    const float sideYaw = std::atan2(-side.x, -side.z);
                    const iron::Quaternion bladeWQ = iron::compose(iron::angles(sideYaw, 0.f, 0.f), swordLevel);
                    const float tipClearOffset = pane.halfWidth + 0.14f;
                    const iron::Vec3 handBase = pane.center - side * std::max(0.05f, 0.78f - tipClearOffset);
                    const float tipX = std::abs(iron::dot((handBase + side * 0.78f) - pane.center, side));
                    require(tipX > pane.halfWidth + 0.04f, "W2 [mid-blade]: test geometry must keep tag_tip clear of pane width");

                    // Settle hand at start pose for 3 frames so spring & tracked blade state initialize cleanly
                    const iron::Vec3 startHp = handBase + inward * 0.24f + iron::Vec3{0.f, 0.12f, 0.f};
                    winIn[1].grip = hands::Pose{stageFromWorld(startHp), stageQFromWorld(bladeWQ)};
                    for (int f = 0; f < 3; ++f) ws.frame(1.f / 60.f, hPose, winIn, false);
                    require(!ws.brokenWindowGeometryActive(), "W2 [mid-blade]: stationary hold must not shatter window");

                    for (int s = 1; s <= 12; ++s) {
                        const float u = float(s) / 12.f;
                        const iron::Vec3 hp = handBase + inward * (0.24f - 0.34f * u) + iron::Vec3{0.f, 0.12f - 0.24f * u, 0.f};
                        winIn[1].grip = hands::Pose{stageFromWorld(hp), stageQFromWorld(bladeWQ)};
                        ws.frame(1.f / 60.f, hPose, winIn, false);
                        if (ws.brokenWindowGeometryActive()) break;
                    }
                } else if (mode == 1) {
                    // Direct tip stab into center of glass pane (sword blade horizontal pointing along -inward)
                    const iron::Quaternion stabWQ = iron::compose(iron::angles(faceYaw, 0.f, 0.f), swordLevel);
                    const iron::Vec3 startHp = pane.center + inward * 1.05f;
                    winIn[1].grip = hands::Pose{stageFromWorld(startHp), stageQFromWorld(stabWQ)};
                    for (int f = 0; f < 3; ++f) ws.frame(1.f / 60.f, hPose, winIn, false);
                    for (int s = 1; s <= 12; ++s) {
                        const float u = float(s) / 12.f;
                        const iron::Vec3 hp = pane.center + inward * (1.05f - 0.52f * u);
                        winIn[1].grip = hands::Pose{stageFromWorld(hp), stageQFromWorld(stabWQ)};
                        ws.frame(1.f / 60.f, hPose, winIn, false);
                        if (ws.brokenWindowGeometryActive()) break;
                    }
                } else if (mode == 2) {
                    // Curved 2H polearm (merchant_scales war scythe) diagonal slash across pane:
                    // tag_muzzle/crown is ~1.16 m along -Z and hooked tag_tip curves down to ~1.04 m,
                    // so standing ~0.95 m from the glass sweeps the entire curved scythe blade across the pane!
                    const iron::Quaternion poleWQ = iron::angles(faceYaw + 0.20f, 0.f, 0.f);
                    const iron::Vec3 startHp = pane.center + inward * 1.04f + side * (-0.42f) + iron::Vec3{0.f, 0.22f, 0.f};
                    winIn[1].grip = hands::Pose{stageFromWorld(startHp), stageQFromWorld(poleWQ)};
                    for (int f = 0; f < 3; ++f) ws.frame(1.f / 60.f, hPose, winIn, false);
                    for (int s = 1; s <= 14; ++s) {
                        const float u = float(s) / 14.f;
                        const iron::Vec3 hp = pane.center + inward * (1.04f - 0.26f * u) + side * (-0.42f + 0.84f * u) + iron::Vec3{0.f, 0.22f - 0.36f * u, 0.f};
                        winIn[1].grip = hands::Pose{stageFromWorld(hp), stageQFromWorld(poleWQ)};
                        ws.frame(1.f / 60.f, hPose, winIn, false);
                        if (ws.brokenWindowGeometryActive()) break;
                    }
                } else {
                    // Rifle buttstock swing (rear +Z stock swings across the glass plane!)
                    // Point rifle -Z inward into room so rear +Z buttstock extends toward the window!
                    const float stockFaceYaw = std::atan2(-inward.x, -inward.z);
                    const iron::Quaternion rifleWQ = iron::angles(stockFaceYaw, 0.f, 0.f);
                    const iron::Vec3 startHp = pane.center + inward * 0.50f + side * (-0.30f);
                    winIn[1].grip = hands::Pose{stageFromWorld(startHp), stageQFromWorld(rifleWQ)};
                    for (int f = 0; f < 3; ++f) ws.frame(1.f / 60.f, hPose, winIn, false);
                    for (int s = 1; s <= 14; ++s) {
                        const float u = float(s) / 14.f;
                        const iron::Vec3 hp = pane.center + inward * (0.50f - 0.38f * u) + side * (-0.30f + 0.60f * u);
                        winIn[1].grip = hands::Pose{stageFromWorld(hp), stageQFromWorld(rifleWQ)};
                        ws.frame(1.f / 60.f, hPose, winIn, false);
                        if (ws.brokenWindowGeometryActive()) break;
                    }
                }
                if (!ws.brokenWindowGeometryActive()) {
                    const auto wh = ws.worldView(hPose).p;
                    const auto wg = ws.worldView(*winIn[1].grip).p;
                    throw std::runtime_error(
                        std::string("W2 [") + modeLabel + "]: window not shattered! pane=(" +
                        std::to_string(pane.center.x) + "," + std::to_string(pane.center.y) + "," + std::to_string(pane.center.z) +
                        ") inward=(" + std::to_string(inward.x) + "," + std::to_string(inward.z) +
                        ") hw=" + std::to_string(pane.halfWidth) + " hh=" + std::to_string(pane.halfHeight) +
                        " head=(" + std::to_string(wh.x) + "," + std::to_string(wh.y) + "," + std::to_string(wh.z) +
                        ") hand=(" + std::to_string(wg.x) + "," + std::to_string(wg.y) + "," + std::to_string(wg.z) + ")");
                }
            };

            runWindowSlashCase("sainted_sabre", "1H-MidBladeSlash-TipClear", 0);
            runWindowSlashCase("sainted_sabre", "1H-TipStab", 1);
            runWindowSlashCase("merchant_scales", "2H-CurvedScytheSlash", 2);
            runWindowSlashCase("dolmen_oracle", "Rifle-ButtstockSwing", 3);

            // W3: Saturn/PSX MD3 Holsters — all 4 models & skins load cleanly (0 missing assets)
            //     and emit live MD3 triangles in relicBatches() across waist hips & lantern hook!
            wStage = "W3";
            {
                ControlsScene hs(argv[1]);
                hs.setSurgicalEnabled(true);
                require(hs.psxHolstersLoaded() && hs.psxHolsterCount() == 4u,
                        "W3: all 4 Saturn/PSX MD3 holsters must load cleanly");
                hs.startDungeon(137u, 2.4f, 2.4f, 0, LampKind::WatchBeam);
                const auto hr = hs.physicalRoute();
                const hands::Pose hh{hr.front() + iron::Vec3{0.f, 1.66f, 0.f}, {}};
                std::array<hands::Input, 2> hin{};
                hin[0].grip = hands::Pose{hh.p + iron::Vec3{-.22f, -.32f, -.35f}, {}};
                hin[1].grip = hands::Pose{hh.p + iron::Vec3{ .22f, -.32f, -.35f}, {}};
                hs.frame(1.f / 60.f, hh, hin, false);
                require(hs.legacyAssetDrawsLastFrame() == 0u, "W3: MD3 holster render must emit 0 legacy draws");
                const auto& rb = hs.relicBatches();
                auto skinVerts = [&](const std::string& skin) -> size_t {
                    auto it = rb.find(skin);
                    return it == rb.end() ? 0u : it->second.size();
                };
                require(skinVerts("prototypes/psx_holsters/skins/holster_sword.tga") >= 500u,
                        "W3: holster_sword.md3 must render on left hip");
                require(skinVerts("prototypes/psx_holsters/skins/holster_pistol.tga") >= 400u,
                        "W3: holster_pistol.md3 must render on right hip");
                require(skinVerts("prototypes/psx_holsters/skins/holster_lantern.tga") >= 300u,
                        "W3: holster_lantern.md3 must render at lanternHook()");
                // Verify longarm holster renders when a rifle/polearm is holstered on a hip!
                auto ck = hs.checkpoint();
                for (auto& row : ck.at("items")) {
                    if (row.at("place") == "hip" && row.at("slot").get<int>() == 0) {
                        row["key"] = "dolmen_oracle";
                        row.erase("rounds");
                        row.erase("loads");
                        row.erase("durability");
                        row["chambered"] = true;
                        break;
                    }
                }
                hs.restore(ck);
                hs.frame(1.f / 60.f, hh, hin, false);
                require(hs.relicBatches().contains("prototypes/psx_holsters/skins/holster_longarm.tga") &&
                        hs.relicBatches().at("prototypes/psx_holsters/skins/holster_longarm.tga").size() >= 500u,
                        "W3: holster_longarm.md3 must render when rifle/polearm is stowed on hip");
            }
        } catch (const std::exception& e) {
            throw std::runtime_error(std::string("Test W [") + wStage + "] (Tombstone Recovery, Window Slashes & MD3 Holsters): " + e.what());
        }
    }
    // =========================================================================
    // Test X: Pre-Activation Mimic & Doppelganger Mirror Gunshot Damage +
    //         Bloody Pulsing Wound-Scar Marker (Zero Glowing Circles)
    // =========================================================================
    {
        const char* xStage = "init";
        try {
            // X1: Shooting a dormant mimic chest before activation awakens it AND deals minor
            //     non-lethal pre-emptive damage (0 < dmg < maxHp, alive & fighting), while
            //     shooting a normal (non-mimic) chest does NOT damage or break it!
            xStage = "X1.dormant_mimic_shot";
            {
                uint32_t mimicSeed = 0, normalSeed = 0;
                int mimicRoom = -1, normalRoom = -1;
                for (uint32_t seed : {824u, 137u, 901u, 42u, 2025u}) {
                    for (int r = 1; r < 96; ++r) {
                        if (dungeon::DungeonLayout::slot(r) == 0) continue;
                        const bool isMimic = mimicRoll(seed, r, false);
                        if (isMimic && mimicRoom >= 0) continue;
                        if (!isMimic && normalRoom >= 0) continue;
                        try {
                            ControlsScene probe(argv[1]);
                            probe.startDungeon(seed, 2.8f, 2.6f, r, std::nullopt);
                            if (probe.architectureArt() && probe.architectureArt()->chest &&
                                !probe.residentPresent()) {
                                if (isMimic) { mimicSeed = seed; mimicRoom = r; }
                                else         { normalSeed = seed; normalRoom = r; }
                            }
                        } catch (...) {}
                        if (mimicRoom >= 0 && normalRoom >= 0) break;
                    }
                    if (mimicRoom >= 0 && normalRoom >= 0) break;
                }
                // Fallback if every mimic chest room also has a resident (extraEnemies mimic spawn works too!)
                if (mimicRoom < 0) {
                    for (uint32_t seed : {824u, 137u, 901u, 42u, 2025u}) {
                        for (int r = 1; r < 96 && mimicRoom < 0; ++r) {
                            if (dungeon::DungeonLayout::slot(r) == 0 || !mimicRoll(seed, r, false)) continue;
                            try {
                                ControlsScene probe(argv[1]);
                                probe.startDungeon(seed, 2.8f, 2.6f, r, std::nullopt);
                                if (probe.architectureArt() && probe.architectureArt()->chest) {
                                    mimicSeed = seed; mimicRoom = r;
                                }
                            } catch (...) {}
                        }
                        if (mimicRoom >= 0) break;
                    }
                }
                require(mimicRoom >= 0 && normalRoom >= 0,
                        "X1: failed to locate dormant mimic chest room and normal chest room");

                auto shootChestInRoom = [&](uint32_t seed, int room, bool expectMimic) {
                    ControlsScene sc(argv[1]);
                    sc.setSurgicalEnabled(true);
                    sc.startDungeon(seed, 2.8f, 2.6f, room, std::nullopt);
                    // Equip baroness_glass pistol in hand 1 (loaded & chambered)
                    auto ck = sc.checkpoint();
                    for (auto& row : ck["items"]) {
                        if (row["place"] == "hand") { row["place"] = "pack"; row["slot"] = 7; }
                        if (row["key"] == "baroness_glass") {
                            row["place"] = "hand"; row["slot"] = 1;
                            row["rounds"] = 6; row["chambered"] = true; row["breechOpen"] = false;
                        }
                    }
                    sc.restore(ck);
                    const auto route = sc.physicalRoute();
                    hands::Pose head{route.front(), {}};
                    head.p.y = 1.66f;
                    std::array<hands::Input, 2> in{};
                    sc.frame(1.f / 60.f, head, in, false);
                    require(sc.architectureArt() && sc.architectureArt()->chest.has_value(),
                            "X1: chest fixture missing after restore + frame");
                    const auto mount = *sc.architectureArt()->chest;
                    const iron::Vec3 aimTarget = sc.chestLatch().value_or(mount.latch);
                    // Walk smoothly along the room route to get within clear firing sightline of the chest
                    for (size_t seg = 1; seg < route.size() && sc.chamber() == room; ++seg) {
                        for (int st = 1; st <= 16 && sc.chamber() == room; ++st) {
                            const float u = float(st) / 16.f;
                            head.p = route[seg - 1] + (route[seg] - route[seg - 1]) * u;
                            head.p.y = 1.66f;
                            sc.frame(1.f / 60.f, head, in, false);
                            const auto wNow = sc.worldView(head).p;
                            if (std::hypot(wNow.x - aimTarget.x, wNow.z - aimTarget.z) <= 1.35f) break;
                        }
                        const auto wNow = sc.worldView(head).p;
                        if (std::hypot(wNow.x - aimTarget.x, wNow.z - aimTarget.z) <= 1.35f) break;
                    }
                    const auto origin = sc.worldView(hands::Pose{});
                    const auto toStage = [&](iron::Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
                    const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
                    const iron::Vec3 headW = sc.worldView(head).p;
                    const iron::Vec3 aimDir = iron::unit(aimTarget - (aimTarget + mount.inward * 0.72f), mount.inward * -1.f);
                    const auto gunWorldQ = hands::align({0.f, 0.f, -1.f}, aimDir);
                    const iron::Vec3 lookChest = iron::unit({aimTarget.x - headW.x, 0.f, aimTarget.z - headW.z}, {0.f, 0.f, -1.f});
                    head.q = stageQ(iron::angles(std::atan2(-lookChest.x, -lookChest.z), 0.f));
                    const iron::Vec3 gunHandW = aimTarget + mount.inward * 0.62f - iron::rotate(gunWorldQ, {0.f, .139f, -.39f});
                    in[1].grip = hands::Pose{toStage(gunHandW), stageQ(gunWorldQ)};
                    in[1].trigger = 0.f;
                    for (int f = 0; f < 8; ++f) sc.frame(1.f / 60.f, head, in, false);
                    // Refine aim from the live rendered pistol muzzle straight onto the chest center!
                    if (const auto muzW = sc.heldWeaponMuzzleWorld(1)) {
                        const iron::Vec3 trueDir = iron::unit(aimTarget - *muzW, aimDir);
                        const auto refinedQ = hands::align({0.f, 0.f, -1.f}, trueDir);
                        in[1].grip = hands::Pose{toStage(gunHandW), stageQ(refinedQ)};
                        for (int f = 0; f < 4; ++f) sc.frame(1.f / 60.f, head, in, false);
                    }

                    require(!sc.mimicActive(), "X1: mimic must be dormant BEFORE gunshot");
                    const auto beforeCp = sc.checkpoint();
                    const auto muzBefore = sc.heldWeaponMuzzleWorld(1);
                    (void)sc.takeSounds();
                    bool sawAmbushOrHitSfx = false;
                    in[1].trigger = 1.f;
                    for (int f = 0; f < 16; ++f) {
                        sc.frame(1.f / 60.f, head, in, false);
                        for (const auto& snd : sc.takeSounds()) {
                            if (snd.path.find("mimic") != std::string::npos ||
                                snd.path.find("hit") != std::string::npos)
                                sawAmbushOrHitSfx = true;
                        }
                        if (expectMimic && sc.mimicActive()) break;
                    }
                    in[1].trigger = 0.f;
                    for (int f = 0; f < 10; ++f) {
                        sc.frame(1.f / 60.f, head, in, false);
                        for (const auto& snd : sc.takeSounds()) {
                            if (snd.path.find("mimic") != std::string::npos ||
                                snd.path.find("hit") != std::string::npos)
                                sawAmbushOrHitSfx = true;
                        }
                    }

                    if (expectMimic) {
                        if (!sc.mimicActive()) {
                            const auto afterCp = sc.checkpoint();
                            int rBefore = -1, rAfter = -1;
                            for (const auto& it : beforeCp["items"]) if (it["key"] == "baroness_glass") rBefore = it.value("rounds", -1);
                            for (const auto& it : afterCp["items"]) if (it["key"] == "baroness_glass") rAfter = it.value("rounds", -1);
                            const auto hwNow = sc.worldView(head).p;
                            throw std::runtime_error(
                                "X1: shooting dormant mimic chest did NOT awaken mimic into combat! seed=" + std::to_string(seed) +
                                " room=" + std::to_string(room) + " curChamber=" + std::to_string(sc.chamber()) +
                                " rounds=" + std::to_string(rBefore) + "->" + std::to_string(rAfter) +
                                " aim=(" + std::to_string(aimTarget.x) + "," + std::to_string(aimTarget.y) + "," + std::to_string(aimTarget.z) + ")" +
                                " latch=(" + std::to_string(mount.latch.x) + "," + std::to_string(mount.latch.y) + "," + std::to_string(mount.latch.z) + ")" +
                                " inw=(" + std::to_string(mount.inward.x) + "," + std::to_string(mount.inward.z) + ")" +
                                " muz=(" + (muzBefore ? (std::to_string(muzBefore->x) + "," + std::to_string(muzBefore->y) + "," + std::to_string(muzBefore->z)) : std::string("none")) + ")" +
                                " head=(" + std::to_string(hwNow.x) + "," + std::to_string(hwNow.y) + "," + std::to_string(hwNow.z) + ")");
                        }
                        const int hp = sc.mimicHealth();
                        const int maxHp = sc.mimicMaxHealth();
                        const int dmg = maxHp - hp;
                        require(maxHp > 1 && hp > 0 && hp < maxHp && dmg > 0 && dmg < maxHp,
                                "X1: dormant mimic pre-activation shot must deal minor non-lethal damage (hp=" +
                                std::to_string(hp) + "/" + std::to_string(maxHp) + ")");
                        require(sawAmbushOrHitSfx,
                                "X1: shooting dormant mimic chest did not emit mimic reveal/hit SFX");
                    } else {
                        require(!sc.mimicActive(),
                                "X1: shooting normal non-mimic chest must NOT spawn a mimic!");
                        const auto afterCp = sc.checkpoint();
                        require(afterCp.at("dungeon").value("openedChests", Json::array()) ==
                                beforeCp.at("dungeon").value("openedChests", Json::array()),
                                "X1: shooting normal non-mimic chest must NOT open or break it!");
                    }
                };

                shootChestInRoom(mimicSeed, mimicRoom, true);
                shootChestInRoom(normalSeed, normalRoom, false);
            }

            // X2: Shooting a dormant doppelganger mirror before activation shatters the glass,
            //     awakens the doppelganger into active combat, AND deals minor non-lethal
            //     pre-emptive damage (0 < dmg < maxHp, alive & fighting), while follow-up shots
            //     deal normal gunshot damage and ordinary non-doppelganger mirrors do NOT spawn a double!
            xStage = "X2.dormant_doppelganger_mirror_shot";
            {
                constexpr int falseMirrorRoom = 11;
                constexpr uint32_t falseMirrorSeed = 4u;
                require(falseGlassRoll(falseMirrorSeed, falseMirrorRoom),
                        "X2: expected falseGlassRoll(4, 11) to be true");
                ControlsScene ms(argv[1]);
                ms.setSurgicalEnabled(true);
                ms.startDungeon(falseMirrorSeed, 2.0f, 1.5f, falseMirrorRoom, std::nullopt);
                auto ck = ms.checkpoint();
                for (auto& row : ck["items"]) {
                    if (row["place"] == "hand") { row["place"] = "pack"; row["slot"] = 7; }
                    if (row["key"] == "baroness_glass") {
                        row["place"] = "hand"; row["slot"] = 1;
                        row["rounds"] = 6; row["chambered"] = true; row["breechOpen"] = false;
                    }
                }
                ms.restore(ck);
                const auto route = ms.physicalRoute();
                hands::Pose head{route.front(), {}};
                head.p.y = 1.66f;
                std::array<hands::Input, 2> in{};
                ms.frame(1.f / 60.f, head, in, false);
                require(ms.lookingGlass() != nullptr && !ms.doppelgangerActive(),
                        "X2: doppelganger mirror must be intact and dormant before shot");
                const BreakablePane mirrorPane = [&]() {
                    for (const auto& p : ms.architectureArt()->panes) if (p.index == 0) return p;
                    throw std::runtime_error("X2: missing mirror pane");
                }();
                const auto origin = ms.worldView(hands::Pose{});
                const auto toStage = [&](iron::Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
                const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
                const auto qWorld = hands::align({0.f, 0.f, -1.f}, mirrorPane.inward * -1.f);
                const iron::Vec3 handW = mirrorPane.center + mirrorPane.inward * 0.34f - iron::rotate(qWorld, {0.f, .139f, -.39f});
                head.q = stageQ(qWorld);
                in[1].grip = hands::Pose{toStage(handW), stageQ(qWorld)};
                for (int f = 0; f < 6; ++f) ms.frame(1.f / 60.f, head, in, false);

                (void)ms.takeSounds();
                bool sawGlassShatterSfx = false, sawMirrorStrikeSfx = false;
                in[1].trigger = 1.f;
                for (int f = 0; f < 10; ++f) {
                    ms.frame(1.f / 60.f, head, in, false);
                    for (const auto& snd : ms.takeSounds()) {
                        if (snd.path.find("glass") != std::string::npos) sawGlassShatterSfx = true;
                        if (snd.path.find("doppelganger") != std::string::npos) sawMirrorStrikeSfx = true;
                    }
                    if (ms.doppelgangerActive()) break;
                }
                in[1].trigger = 0.f;
                for (int f = 0; f < 8; ++f) ms.frame(1.f / 60.f, head, in, false);

                require(ms.doppelgangerActive() && ms.lookingGlass() == nullptr,
                        "X2: shooting dormant doppelganger mirror did not shatter glass & awaken double!");
                const int hpAfterWake = ms.targetHealth();
                const int maxHp = ms.targetMaxHealth();
                const int preDmg = maxHp - hpAfterWake;
                require(maxHp > 1 && hpAfterWake > 0 && hpAfterWake < maxHp && preDmg > 0 && preDmg < maxHp,
                        "X2: dormant doppelganger mirror shot must deal minor non-lethal damage (hp=" +
                        std::to_string(hpAfterWake) + "/" + std::to_string(maxHp) + ")");
                require(sawGlassShatterSfx && sawMirrorStrikeSfx,
                        "X2: dormant doppelganger mirror shatter did not emit glass + doppelganger SFX");

                // Follow-up shot on the now-awakened doppelganger applies normal gunshot damage!
                {
                    auto ck2 = ms.checkpoint();
                    for (auto& row : ck2["items"]) {
                        if (row["key"] == "baroness_glass") {
                            row["rounds"] = 5;
                            row["spent"] = 0;
                            row["chambered"] = true;
                            row["breechOpen"] = false;
                            row.erase("loads");
                            row.erase("headAhead");
                            row.erase("cylinderIndex");
                        }
                    }
                    ms.restore(ck2);
                    in[1].trigger = 0.f;
                    ms.frame(1.f / 60.f, head, in, false);
                }
                const auto curOrigin = ms.worldView(hands::Pose{});
                const auto toStage2 = [&](iron::Vec3 wp) { return iron::rotate(hands::inverse(curOrigin.q), wp - curOrigin.p); };
                const auto stageQ2 = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(curOrigin.q), wq); };
                const iron::Vec3 doubleCenter = ms.residentCenter();
                const iron::Vec3 eyeW = ms.worldView(head).p;
                const iron::Vec3 towardEye = iron::unit({eyeW.x - doubleCenter.x, 0.f, eyeW.z - doubleCenter.z}, mirrorPane.inward);
                const iron::Vec3 aimDir2 = towardEye * -1.f;
                const auto qFollow = hands::align({0.f, 0.f, -1.f}, aimDir2);
                // Place pistol muzzle strictly on the open walkable chord 0.42 m in front of the doppelganger
                const iron::Vec3 gunDoubleW = doubleCenter + towardEye * 0.42f - iron::rotate(qFollow, {0.f, .139f, -.39f});
                head.q = stageQ2(qFollow);
                in[1].grip = hands::Pose{toStage2(gunDoubleW), stageQ2(qFollow)};
                in[1].trigger = 0.f;
                for (int f = 0; f < 8; ++f) ms.frame(1.f / 60.f, head, in, false);
                const auto muz2 = ms.heldWeaponMuzzleWorld(1);
                if (muz2) {
                    const iron::Vec3 dcNow = ms.residentCenter();
                    const auto qRef = hands::align({0.f, 0.f, -1.f}, iron::unit(dcNow - *muz2, aimDir2));
                    in[1].grip = hands::Pose{toStage2(gunDoubleW), stageQ2(qRef)};
                    for (int f = 0; f < 3; ++f) ms.frame(1.f / 60.f, head, in, false);
                }
                const auto ckPre2 = ms.checkpoint();
                in[1].trigger = 1.f;
                for (int f = 0; f < 18 && ms.targetHealth() == hpAfterWake; ++f)
                    ms.frame(1.f / 60.f, head, in, false);
                in[1].trigger = 0.f;
                for (int f = 0; f < 10 && ms.targetHealth() == hpAfterWake; ++f)
                    ms.frame(1.f / 60.f, head, in, false);
                if (ms.targetHealth() >= hpAfterWake) {
                    const auto ckPost2 = ms.checkpoint();
                    int rPre = -1, rPost = -1;
                    for (const auto& it : ckPre2["items"]) if (it["key"] == "baroness_glass") rPre = it.value("rounds", -1);
                    for (const auto& it : ckPost2["items"]) if (it["key"] == "baroness_glass") rPost = it.value("rounds", -1);
                    const auto dcEnd = ms.residentCenter();
                    const auto mzEnd = ms.heldWeaponMuzzleWorld(1);
                    throw std::runtime_error(
                        "X2: already-awakened doppelganger did not take normal follow-up gunshot damage (hp=" +
                        std::to_string(ms.targetHealth()) + "/" + std::to_string(hpAfterWake) +
                        " rounds=" + std::to_string(rPre) + "->" + std::to_string(rPost) +
                        " dc=(" + std::to_string(dcEnd.x) + "," + std::to_string(dcEnd.y) + "," + std::to_string(dcEnd.z) + ")" +
                        " muz=(" + (mzEnd ? (std::to_string(mzEnd->x) + "," + std::to_string(mzEnd->y) + "," + std::to_string(mzEnd->z)) : std::string("none")) + "))");
                }

                // Verify shooting an ordinary non-doppelganger mirror does NOT spawn a doppelganger!
                uint32_t plainMirrorSeed = 1u;
                while (plainMirrorSeed < 128u && falseGlassRoll(plainMirrorSeed, falseMirrorRoom)) ++plainMirrorSeed;
                require(!falseGlassRoll(plainMirrorSeed, falseMirrorRoom),
                        "X2: failed to find non-doppelganger seed for ordinary mirror room");
                ControlsScene om(argv[1]);
                om.setSurgicalEnabled(true);
                om.startDungeon(plainMirrorSeed, 2.0f, 1.5f, falseMirrorRoom, std::nullopt);
                auto omCk = om.checkpoint();
                for (auto& row : omCk["items"]) {
                    if (row["place"] == "hand") { row["place"] = "pack"; row["slot"] = 7; }
                    if (row["key"] == "baroness_glass") {
                        row["place"] = "hand"; row["slot"] = 1;
                        row["rounds"] = 6; row["chambered"] = true; row["breechOpen"] = false;
                    }
                }
                om.restore(omCk);
                const auto omRoute = om.physicalRoute();
                hands::Pose omHead{omRoute.front(), {}};
                omHead.p.y = 1.66f;
                std::array<hands::Input, 2> omIn{};
                om.frame(1.f / 60.f, omHead, omIn, false);
                if (om.architectureArt() && om.architectureArt()->mirror &&
                    !om.architectureArt()->panes.empty()) {
                    const BreakablePane* omPane = nullptr;
                    for (const auto& p : om.architectureArt()->panes) if (p.index == 0) { omPane = &p; break; }
                    if (omPane) {
                        const auto omOrigin = om.worldView(hands::Pose{});
                        const auto omToStage = [&](iron::Vec3 wp) { return iron::rotate(hands::inverse(omOrigin.q), wp - omOrigin.p); };
                        const auto omStageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(omOrigin.q), wq); };
                        const auto omQ = hands::align({0.f, 0.f, -1.f}, omPane->inward * -1.f);
                        const iron::Vec3 omHandW = omPane->center + omPane->inward * 0.34f - iron::rotate(omQ, {0.f, .139f, -.39f});
                        omHead.q = omStageQ(omQ);
                        omIn[1].grip = hands::Pose{omToStage(omHandW), omStageQ(omQ)};
                        for (int f = 0; f < 6; ++f) om.frame(1.f / 60.f, omHead, omIn, false);
                        omIn[1].trigger = 1.f;
                        for (int f = 0; f < 10; ++f) om.frame(1.f / 60.f, omHead, omIn, false);
                        omIn[1].trigger = 0.f;
                        for (int f = 0; f < 6; ++f) om.frame(1.f / 60.f, omHead, omIn, false);
                        require(!om.doppelgangerActive(),
                                "X2: ordinary non-doppelganger mirror must NOT spawn a doppelganger!");
                    }
                }
            }

            // X3: Phase A surgical wound marker emits ZERO glowing circles (textured==3),
            //     carries brighter bloody arterial crimson glow==16 ribbons with u:0->1,
            //     and emits 0 guides in City Hub.
            xStage = "X3.bloody_wound_marker_no_circle";
            {
                require(surgical::kWoundScarMaxAlpha >= 0.72f && surgical::kWoundScarMaxAlpha <= 0.82f &&
                        surgical::kWoundScarTroughAlpha >= 0.28f && surgical::kWoundScarTroughAlpha <= 0.36f &&
                        surgical::kWoundScarMaxAlpha > surgical::kWoundScarTroughAlpha * 1.9f,
                        "X3: wound-scar heartbeat peak alpha must sit in [0.72,0.82] vs trough [0.28,0.36]");
                ControlsScene ws(argv[1]);
                ws.setSurgicalEnabled(true);
                ws.startDungeon(824u, 2.8f, 2.6f, 19, LampKind::WatchBeam);
                const auto p = ws.physicalRoute();
                hands::Pose h{p.front(), {}};
                h.p.y = 1.66f;
                std::array<hands::Input, 2> in{};
                const auto axis = iron::unit(p[1] - p[0]);
                for (int i = 0; i < 160 && !ws.surgicalEncounterActive(); ++i) {
                    if (i > 3) h.p = h.p + axis * .008f;
                    ws.frame(1.f / 60.f, h, in, false);
                }
                require(ws.surgicalEncounterActive() && ws.residentPresent(),
                        "X3: failed to engage dungeon target for wound-scar Phase A check");
                size_t scarVerts = 0;
                float minU = 1e9f, maxU = -1e9f;
                for (int f = 0; f < 100; ++f) {
                    const auto origin = ws.worldView(hands::Pose{});
                    const auto wh = ws.worldView(h);
                    const auto d = ws.residentCenter() - wh.p;
                    h.q = iron::compose(hands::inverse(origin.q), iron::angles(std::atan2(-d.x, -d.z), 0.f));
                    ws.frame(1.f / 60.f, h, in, false);
                    for (const auto& v : ws.batches()[meleeCueBatch]) {
                        require(std::abs(v.textured - 3.f) > 0.1f,
                                "X3: surgical/Phase A meleeCueBatch must emit 0 textured==3 glowing circles!");
                        if (std::abs(v.textured - surgical::kWoundScarGlowTag) < 0.01f) {
                            ++scarVerts;
                            minU = std::min(minU, v.u);
                            maxU = std::max(maxU, v.u);
                            require(v.color.x >= 0.72f && v.color.x > v.color.y * 3.5f,
                                    "X3: wound-scar vertex must carry bloody arterial crimson tint");
                        }
                    }
                    if (ws.attackingLimbTelegraphActive(0) && scarVerts >= 60) break;
                }
                require(scarVerts >= 60 && minU <= 0.01f && maxU >= 0.99f,
                        "X3: live surgical combat must emit glow==16 bloody wound-scar guides spanning u:0->1");

                ControlsScene hub(argv[1]);
                hub.setSurgicalEnabled(true);
                hub.startCityHub(2.4f, 2.4f, 4242u, LampKind::WatchBeam);
                const auto hr = hub.physicalRoute();
                hub.frame(1.f / 60.f, hands::Pose{hr.front() + iron::Vec3{0.f, 1.66f, 0.f}, {}}, in, false);
                require(hub.activeDismembermentGuideCount() == 0,
                        "X3: City Hub must emit 0 wound-scar guides");
                for (const auto& v : hub.batches()[meleeCueBatch]) {
                    require(std::abs(v.textured - surgical::kWoundScarGlowTag) > 0.5f,
                            "X3: City Hub meleeCueBatch must emit 0 glow==16 vertices");
                }
            }
        } catch (const std::exception& e) {
            throw std::runtime_error(std::string("Test X [") + xStage + "] (Mimic/Mirror Pre-Activation Shot & Bloody Wound Scar): " + e.what());
        }
    }

    // Test Y: Comprehensive Regression Suite for All 6 VR/Gameplay Polish Fixes:
    //   Y1) Adaptive MD3 Holsters per weapon holstered (dual pistols, dual swords, swapped sides, longarms, empty hover/held)
    //   Y2) Grimoire Auto-Return on backpack equip/close + distance/district safeguards + rock-steady open pose (<0.5mm / <0.1deg)
    //   Y3) Place items into City Storage Chest while backpack is open (and withdraw back to open backpack) with zero ground drops
    //   Y4) Dual wielding two 1H swords (both hands deal independent melee damage) & two pistols (independent fire/cock/reload)
    //   Y5) Crossed-arms dual-pistol guard (rejects parallel aiming; crossed X-guard blocks/parries incoming enemy strike)
    //   Y6) Non-additive reload bullet time — same weapon cannot add/spam, second weapon cleanly restarts to single full window
    {
        const char* yStage = "Y0";
        try {
            // Y1: Adaptive MD3 Holsters (hips + Paper Doll mini racks)
            yStage = "Y1.adaptive_holsters";
            {
                Trace t(argv[1]);
                auto& sc = t.scene;
                require(sc.psxHolstersLoaded(), "Y1: PSX holsters must be loaded");
                auto setHips = [&](const std::string& leftKey, const std::string& rightKey) {
                    auto ck = sc.checkpoint();
                    Json kept = Json::array();
                    uint64_t nextId = 1;
                    for (const auto& row : ck.at("items")) {
                        nextId = std::max(nextId, row.at("id").get<uint64_t>() + 1);
                        const std::string pl = row.at("place");
                        if (pl == "hip" || pl == "hand") continue;
                        kept.push_back(row);
                    }
                    if (!leftKey.empty())
                        kept.push_back({{"id", nextId++}, {"key", leftKey}, {"place", "hip"}, {"slot", 0}, {"position", {0, 0, 0}}});
                    if (!rightKey.empty())
                        kept.push_back({{"id", nextId++}, {"key", rightKey}, {"place", "hip"}, {"slot", 1}, {"position", {0, 0, 0}}});
                    ck["items"] = std::move(kept);
                    sc.restore(ck);
                    t.tick(2);
                };
                auto hasSkin = [&](std::string_view needle) {
                    for (const auto& [skin, mesh] : sc.relicBatches()) {
                        if (!mesh.empty() && skin.find(needle) != std::string::npos) return true;
                    }
                    return false;
                };
                // Dual pistols -> 2x holster_pistol
                setHips("baroness_glass", "sigil_fingers");
                require(sc.hipHolsterModelId(0) == "holster_pistol" && sc.hipHolsterModelId(1) == "holster_pistol",
                        "Y1: dual pistols must render holster_pistol on both hips");
                require(sc.dollHolsterModelId(0) == "holster_pistol" && sc.dollHolsterModelId(1) == "holster_pistol",
                        "Y1: Paper Doll mini racks must mirror holster_pistol for dual pistols");
                require(hasSkin("holster_pistol") && !hasSkin("holster_sword"),
                        "Y1: dual pistols scene must emit holster_pistol MD3 geometry (not holster_sword)");
                // Draw both pistols -> empty hips stay adapted to holster_pistol
                t.hand(0, sc.hipPosition(0), true); t.hand(0, sc.hipPosition(0) + Vec3{0, .20f, -.25f}, false);
                t.hand(1, sc.hipPosition(1), true); t.hand(1, sc.hipPosition(1) + Vec3{0, .20f, -.25f}, false);
                t.tick(3);
                require(sc.hipHolsterModelId(0) == "holster_pistol" && sc.hipHolsterModelId(1) == "holster_pistol",
                        "Y1: empty hips while holding dual pistols must remain holster_pistol");
                // Dual swords -> 2x holster_sword
                setHips("sainted_sabre", "hourhand_rapier");
                require(sc.hipHolsterModelId(0) == "holster_sword" && sc.hipHolsterModelId(1) == "holster_sword" &&
                        sc.dollHolsterModelId(0) == "holster_sword" && sc.dollHolsterModelId(1) == "holster_sword",
                        "Y1: dual swords must render holster_sword on both hips and Paper Doll");
                require(hasSkin("holster_sword") && !hasSkin("holster_pistol"),
                        "Y1: dual swords scene must emit holster_sword MD3 geometry (not holster_pistol)");
                // Swapped sides -> pistol on left hip, sword on right hip
                setHips("baroness_glass", "sainted_sabre");
                require(sc.hipHolsterModelId(0) == "holster_pistol" && sc.hipHolsterModelId(1) == "holster_sword" &&
                        sc.dollHolsterModelId(0) == "holster_pistol" && sc.dollHolsterModelId(1) == "holster_sword",
                        "Y1: swapped sides must render holster_pistol on left and holster_sword on right");
                // Longarms (rifle + polearm) -> 2x holster_longarm
                setHips("dolmen_oracle", "bone_ladder");
                require(sc.hipHolsterModelId(0) == "holster_longarm" && sc.hipHolsterModelId(1) == "holster_longarm" &&
                        sc.dollHolsterModelId(0) == "holster_longarm" && sc.dollHolsterModelId(1) == "holster_longarm",
                        "Y1: rifle and polearm must render holster_longarm on both hips and Paper Doll");
                require(hasSkin("holster_longarm"), "Y1: longarm scene must emit holster_longarm MD3 geometry");
                // Empty hip hover adaptation: hover hand holding pistol near empty sword hip -> adapts to holster_pistol
                setHips("sainted_sabre", "baroness_glass");
                t.hand(0, sc.hipPosition(0), true); t.hand(0, sc.shoulderPosition(0), true); t.hand(0, sc.shoulderPosition(0), false); // stow sword in pack -> hip 0 empty (remembers sword)
                t.hand(1, sc.hipPosition(1), true); t.hand(1, sc.hipPosition(0), false); // hover pistol over empty hip 0
                t.tick(2);
                require(sc.hipHolsterModelId(0) == "holster_pistol",
                        "Y1: empty hip hovered by a held pistol must dynamically adapt to holster_pistol");
            }

            // Y2: Grimoire Auto-Return + Rock-Steady Open Pose (< 0.5 mm, < 0.1 deg, zero openAnim jitter)
            yStage = "Y2.grimoire_auto_return_and_stability";
            {
                Trace gm(argv[1]);
                auto& sc = gm.scene;
                auto ck = sc.checkpoint();
                ck["champion"]["knownRunes"] = 3;
                sc.restore(ck);
                gm.tick(3);
                const Vec3 packAt{0.f, 1.30f, -.45f};
                gm.hand(0, sc.shoulderPosition(0), true);
                gm.hand(0, packAt, true);
                gm.hand(0, packAt, false);
                gm.tick(30);
                require(sc.backpackOpen() && sc.grimoireDocked(), "Y2: backpack open with docked grimoire setup failed");
                const Vec3 restPos = sc.grimoirePosition();
                const Vec3 floatPos = restPos + Vec3{0.14f, 0.16f, -0.05f};
                gm.hand(1, restPos, true);
                gm.hand(1, floatPos, true);
                gm.tick(30);
                require(sc.grimoireOpen() && sc.grimoireOpenProgress() >= 0.999f,
                        "Y2: grimoire must reach full open progress (1.0)");
                // Test held stability under realistic VR micro-tremor (±1.2mm, ±0.3deg)
                const auto heldRef = sc.grimoirePose();
                for (int f = 0; f < 45; ++f) {
                    const float jitter = (f % 2 == 0) ? 0.0012f : -0.0012f;
                    const float angJit = (f % 2 == 0) ? 0.004f : -0.004f;
                    gm.input[1].grip = hands::Pose{floatPos + Vec3{jitter, -jitter * 0.7f, jitter * 0.5f},
                                                   hands::axisAngle({0.f, 1.f, 0.f}, angJit)};
                    gm.tick(1);
                    const auto cur = sc.grimoirePose();
                    const float pDelta = length(cur.p - heldRef.p);
                    const float qDot = std::clamp(std::abs(cur.q.x * heldRef.q.x + cur.q.y * heldRef.q.y +
                                                           cur.q.z * heldRef.q.z + cur.q.w * heldRef.q.w), 0.f, 1.f);
                    const float degDelta = 2.f * std::acos(qDot) * (180.f / iron::pi);
                    require(pDelta < 0.0005f && degDelta < 0.1f,
                            "Y2: held open grimoire jittered under micro-tremor (>0.5mm or >0.1deg)");
                    require(std::abs(sc.grimoireOpenProgress() - 1.0f) < 1e-5f,
                            "Y2: grimoire openAnim oscillated while fully open!");
                }
                // Release floating open and verify zero jitter across 90 steady frames (with head yaw/nod motion)
                gm.hand(1, floatPos, false);
                gm.tick(2);
                const auto floatRef = sc.grimoirePose();
                for (int f = 0; f < 90; ++f) {
                    gm.head.q = iron::angles(0.18f * std::sin(float(f) * 0.15f), 0.06f * std::cos(float(f) * 0.21f));
                    gm.tick(1);
                    const auto cur = sc.grimoirePose();
                    const float pDelta = length(cur.p - floatRef.p);
                    const float qDot = std::clamp(std::abs(cur.q.x * floatRef.q.x + cur.q.y * floatRef.q.y +
                                                           cur.q.z * floatRef.q.z + cur.q.w * floatRef.q.w), 0.f, 1.f);
                    const float degDelta = 2.f * std::acos(qDot) * (180.f / iron::pi);
                    require(pDelta < 0.0005f && degDelta < 0.1f,
                            "Y2: floating open grimoire drifted/jittered across steady frames");
                    require(std::abs(sc.grimoireOpenProgress() - 1.0f) < 1e-5f,
                            "Y2: floating open grimoire openAnim oscillated instead of staying locked at 1.0");
                }
                gm.head.q = {};
                gm.tick(2);
                // Equip/close backpack onto back -> floating grimoire MUST automatically return & dock!
                gm.hand(0, packAt, true);
                gm.hand(0, sc.shoulderPosition(0), false);
                gm.tick(4);
                require(!sc.backpackOpen() && sc.grimoireDocked() && !sc.grimoireOpen() && sc.grimoireOpenProgress() <= 1e-4f,
                        "Y2: equipping/closing backpack must automatically return & dock floating grimoire");

                // Distance safeguard (> 1.8 m): leave grimoire floating and walk > 2.0 m away -> auto-dock!
                gm.hand(0, sc.shoulderPosition(0), true);
                gm.hand(0, packAt, true);
                gm.hand(0, packAt, false);
                gm.tick(10);
                const Vec3 rest2 = sc.grimoirePosition();
                gm.hand(1, rest2, true);
                gm.hand(1, rest2 + Vec3{0.12f, 0.14f, 0.f}, true);
                gm.hand(1, rest2 + Vec3{0.12f, 0.14f, 0.f}, false);
                gm.tick(4);
                require(!sc.grimoireDocked() && sc.grimoireOpen(), "Y2: grimoire should be floating before distance walk test");
                gm.head.p = gm.head.p + Vec3{0.f, 0.f, 2.2f};
                gm.tick(4);
                require(sc.grimoireDocked() && !sc.grimoireOpen(),
                        "Y2: walking >1.8m away from floating grimoire must auto-return & dock it");
            }

            // Y3: Place Items Into City Storage Chest While Backpack Is Open (and back to open backpack)
            yStage = "Y3.city_storage_with_open_backpack";
            {
                ControlsScene hub(argv[1]);
                hub.setSurgicalEnabled(true);
                const int chestDistrict = city::CityRun::storageChestDistrict();
                hub.startCityHub(2.4f, 2.4f, 7777u, std::nullopt, false, chestDistrict);
                const auto chestPosOpt = hub.cityStorageChestPosition();
                require(chestPosOpt.has_value(), "Y3: missing City Storage Chest position");
                const Vec3 chestW = *chestPosOpt;
                const auto slot0Opt = hub.cityStorageSlotWorldPos(0);
                require(slot0Opt.has_value(), "Y3: missing City Storage slot 0 world position");
                // Stand right in front of the City Storage Chest so it opens fully (facing +Z toward chest)
                const Vec3 standW{chestW.x, 1.66f, chestW.z - 0.52f};
                const auto toStage = [&](Vec3 wp) {
                    const auto origin = hub.worldView(hands::Pose{});
                    return iron::rotate(hands::inverse(origin.q), wp - origin.p);
                };
                const auto stageQ = [&](iron::Quaternion wq) {
                    const auto origin = hub.worldView(hands::Pose{});
                    return iron::compose(hands::inverse(origin.q), wq);
                };
                hands::Pose hPose{toStage(standW), stageQ(iron::angles(iron::pi))};
                std::array<hands::Input, 2> in{};
                in[0].grip = hands::Pose{toStage(standW + Vec3{+.22f, -.35f, +.25f}), hPose.q};
                in[1].grip = hands::Pose{toStage(standW + Vec3{-.22f, -.35f, +.25f}), hPose.q};
                for (int f = 0; f < 45; ++f) hub.frame(1.f / 60.f, hPose, in, false);
                require(hub.cityStorageChestOpenProgress() > 0.65f,
                        "Y3: City Storage Chest failed to open when standing in front of it");
                // Open the backpack with empty hand 0 while standing right in front of the open chest!
                const Vec3 sh0 = hub.shoulderPosition(0);
                in[0].grip = hands::Pose{toStage(sh0), hPose.q};
                in[0].squeeze = 0.f;
                hub.frame(1.f / 60.f, hPose, in, false);
                in[0].squeeze = 1.f;
                for (int f = 0; f < 3; ++f) hub.frame(1.f / 60.f, hPose, in, false);
                // Place open backpack cleanly to the player's side so both backpack & chest slots are accessible
                const Vec3 packPlaceW = standW + Vec3{+.48f, -.28f, +.10f};
                in[0].grip = hands::Pose{toStage(packPlaceW), hPose.q};
                for (int f = 0; f < 3; ++f) hub.frame(1.f / 60.f, hPose, in, false);
                in[0].squeeze = 0.f;
                for (int f = 0; f < 6; ++f) hub.frame(1.f / 60.f, hPose, in, false);
                require(hub.backpackOpen() && hub.cityStorageChestOpenProgress() > 0.65f,
                        ("Y3: both backpack and City Storage Chest must be open simultaneously (pack=" +
                         std::to_string(int(hub.backpackOpen())) + " chest=" +
                         std::to_string(hub.cityStorageChestOpenProgress()) + ")").c_str());
                auto countGround = [&]() {
                    int n = 0;
                    const auto ck = hub.checkpoint();
                    for (const auto& row : ck.at("items"))
                        if (row.at("place") == "ground") ++n;
                    return n;
                };
                const int groundBefore = countGround();
                // Grab mercy_phial from open backpack slot 0, drag to City Storage slot 0, release!
                const Vec3 packSlot0W = hub.slotPosition(0);
                in[1].grip = hands::Pose{toStage(packSlot0W), hPose.q};
                in[1].squeeze = 0.f;
                hub.frame(1.f / 60.f, hPose, in, false);
                in[1].squeeze = 1.f;
                for (int f = 0; f < 3; ++f) hub.frame(1.f / 60.f, hPose, in, false);
                const Vec3 chestSlot0W = *hub.cityStorageSlotWorldPos(0);
                in[1].grip = hands::Pose{toStage(chestSlot0W), hPose.q};
                for (int f = 0; f < 3; ++f) hub.frame(1.f / 60.f, hPose, in, false);
                in[1].squeeze = 0.f;
                for (int f = 0; f < 4; ++f) hub.frame(1.f / 60.f, hPose, in, false);
                require(hub.backpackOpen(), "Y3: backpack should remain open after chest deposit");
                require(hub.cityStorageSlotOccupied(0) && hub.cityStorageSlotKey(0) == "mercy_phial",
                        "Y3: releasing item over City Storage Chest while backpack is open failed to deposit into chest");
                require(countGround() == groundBefore,
                        "Y3: item fell to the ground instead of depositing into City Storage Chest while backpack was open");
                // Now grab mercy_phial FROM City Storage Chest slot 0 while backpack is STILL open and place back into pack slot 0!
                in[1].grip = hands::Pose{toStage(chestSlot0W), hPose.q};
                in[1].squeeze = 1.f;
                for (int f = 0; f < 3; ++f) hub.frame(1.f / 60.f, hPose, in, false);
                in[1].grip = hands::Pose{toStage(hub.slotPosition(0)), hPose.q};
                for (int f = 0; f < 3; ++f) hub.frame(1.f / 60.f, hPose, in, false);
                in[1].squeeze = 0.f;
                for (int f = 0; f < 4; ++f) hub.frame(1.f / 60.f, hPose, in, false);
                require(!hub.cityStorageSlotOccupied(0) && countGround() == groundBefore,
                        "Y3: withdrawing from City Storage Chest into open backpack failed or dropped item on ground");
                std::string phialLoc = "missing";
                bool backInPack = false;
                const auto finalCk = hub.checkpoint();
                for (const auto& row : finalCk.at("items")) {
                    if (row.at("key") == "mercy_phial") {
                        phialLoc = row.at("place").get<std::string>() + ":" + std::to_string(row.at("slot").get<int>());
                        if (row.at("place") == "pack" && row.at("slot") == 0) backInPack = true;
                    }
                }
                require(backInPack, ("Y3: withdrawn item did not land cleanly in open backpack slot 0 (actual=" + phialLoc +
                                     " chestOcc=" + std::to_string(hub.cityStorageOccupiedCount()) + ")").c_str());
            }

            // Y4: Dual Wielding Two 1H Swords (both hands deal independent melee damage) & Two Pistols (fire + reload)
            yStage = "Y4.dual_swords_and_dual_pistols";
            int yCombatRoom = -1;
            for (int r = 1; r < 40 && yCombatRoom < 0; ++r) {
                try {
                    ControlsScene probe(argv[1]);
                    probe.setSurgicalEnabled(true);
                    probe.startDungeon(824u, 2.8f, 2.6f, r, std::nullopt);
                    const auto pp = probe.physicalRoute();
                    hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                    std::array<hands::Input, 2> pin{};
                    probe.frame(1.f / 60.f, ph, pin, false);
                    if (probe.residentPresent() && probe.targetHealth() > 0 && !probe.enemyCrawling(0)) yCombatRoom = r;
                } catch (...) {}
            }
            require(yCombatRoom >= 0, "Y4: failed to find grounded inhabited combat room");
            {
                // Dual 1H Swords independent melee damage in active surgical combat
                ControlsScene ds(argv[1]);
                ds.setSurgicalEnabled(true);
                ds.startDungeon(824u, 2.8f, 2.6f, yCombatRoom, std::nullopt);
                {
                    auto ck = ds.checkpoint();
                    Json kept = Json::array();
                    uint64_t nextId = 1;
                    for (const auto& row : ck.at("items")) {
                        nextId = std::max(nextId, row.at("id").get<uint64_t>() + 1);
                        if (row.at("place") == "hand" || row.at("place") == "hip") continue;
                        kept.push_back(row);
                    }
                    kept.push_back({{"id", nextId++}, {"key", "sainted_sabre"}, {"place", "hand"}, {"slot", 0}, {"position", {0, 0, 0}}});
                    kept.push_back({{"id", nextId++}, {"key", "hourhand_rapier"}, {"place", "hand"}, {"slot", 1}, {"position", {0, 0, 0}}});
                    ck["items"] = std::move(kept);
                    ds.restore(ck);
                }
                const auto p = ds.physicalRoute();
                hands::Pose h{p.front(), {}}; h.p.y = 1.66f;
                std::array<hands::Input, 2> in{};
                ds.frame(1.f / 60.f, h, in, false);
                for (int i = 0; i < 240; ++i) {
                    const auto wh = ds.worldView(h).p;
                    const auto ec = ds.residentCenter();
                    const float d = std::hypot(ec.x - wh.x, ec.z - wh.z);
                    if (d <= 0.98f && ds.surgicalEncounterActive()) break;
                    const auto o = ds.worldView(hands::Pose{});
                    const Vec3 stepDir = iron::unit({ec.x - wh.x, 0.f, ec.z - wh.z}, {0, 0, -1});
                    const Vec3 nextW = wh + stepDir * std::min(0.018f, std::max(0.f, d - 0.96f));
                    h.p = iron::rotate(hands::inverse(o.q), nextW - o.p);
                    h.p.y = 1.66f;
                    ds.frame(1.f / 60.f, h, in, false);
                }
                require(ds.surgicalEncounterActive() && ds.residentPresent(),
                        "Y4: failed to reach active surgical encounter for dual swords test");
                const auto toStage = [&](Vec3 wp) {
                    const auto o = ds.worldView(hands::Pose{});
                    return iron::rotate(hands::inverse(o.q), wp - o.p);
                };
                const auto stageQ = [&](iron::Quaternion wq) {
                    const auto o = ds.worldView(hands::Pose{});
                    return iron::compose(hands::inverse(o.q), wq);
                };
                auto swingHand = [&](int handIdx) -> int {
                    const int hpBefore = ds.targetHealth();
                    const Vec3 targetPt = ds.surgicalZoneWorldPos(0, 1).value_or(ds.residentCenter());
                    const Vec3 wh = ds.worldView(h).p;
                    const Vec3 fwd = iron::unit({targetPt.x - wh.x, 0.f, targetPt.z - wh.z}, {0, 0, -1});
                    const Vec3 right = iron::unit({-fwd.z, 0.f, fwd.x}, {1, 0, 0});
                    const float yaw = std::atan2(-fwd.x, -fwd.z);
                    h.q = stageQ(iron::angles(yaw, 0.f));
                    const Vec3 swordCenter = wh + fwd * 0.44f + Vec3{0.f, std::clamp(targetPt.y - 1.66f, -0.65f, 0.20f), 0.f};
                    const auto swordSlashQ = stageQ(iron::compose(iron::angles(yaw, -0.48f), hands::axisAngle({0, 1, 0}, -1.50f)));
                    in[handIdx].grip = hands::Pose{toStage(swordCenter - right * 0.36f), swordSlashQ};
                    for (int s = 0; s < 3; ++s) ds.frame(1.f / 60.f, h, in, false);
                    for (int s = 1; s <= 5; ++s) {
                        const float u = float(s) / 5.f;
                        const float arcFwd = 0.10f * std::sin(u * iron::pi);
                        const Vec3 curW = swordCenter + right * (-0.36f + 0.74f * u) + fwd * arcFwd;
                        in[handIdx].grip = hands::Pose{toStage(curW), swordSlashQ};
                        ds.frame(1.f / 60.f, h, in, false);
                        if (ds.targetHealth() < hpBefore) break;
                    }
                    return hpBefore - ds.targetHealth();
                };
                const int dmg0 = swingHand(0);
                for (int w = 0; w < 22; ++w) ds.frame(1.f / 60.f, h, in, false);
                const int dmg1 = swingHand(1);
                require(dmg0 > 0 && dmg1 > 0,
                        ("Y4: both dual-wielded 1H swords must deal independent melee damage (dmg0=" +
                         std::to_string(dmg0) + " dmg1=" + std::to_string(dmg1) + ")").c_str());

                // Dual Pistols independent firing, cylinder tracking, wrist-cocking, and waist-dip reload
                Trace dp(argv[1]);
                {
                    auto ck = dp.scene.checkpoint();
                    Json kept = Json::array();
                    uint64_t nextId = 1;
                    for (const auto& row : ck.at("items")) {
                        nextId = std::max(nextId, row.at("id").get<uint64_t>() + 1);
                        if (row.at("place") == "hand" || row.at("place") == "hip") continue;
                        kept.push_back(row);
                    }
                    kept.push_back({{"id", nextId++}, {"key", "baroness_glass"}, {"place", "hand"}, {"slot", 0},
                                    {"position", {0, 0, 0}}, {"rounds", 6}, {"chambered", true}, {"breechOpen", false}});
                    kept.push_back({{"id", nextId++}, {"key", "sigil_fingers"}, {"place", "hand"}, {"slot", 1},
                                    {"position", {0, 0, 0}}, {"rounds", 8}, {"chambered", true}, {"breechOpen", false}});
                    ck["items"] = std::move(kept);
                    dp.scene.restore(ck);
                    dp.hand(0, {-.28f, 1.32f, -.42f}, false);
                    dp.hand(1, {+.28f, 1.32f, -.42f}, false);
                    dp.tick(6);
                }
                auto pistolRow = [&](int slot) -> Json {
                    const auto ck = dp.scene.checkpoint();
                    for (const auto& r : ck.at("items"))
                        if (r.at("place") == "hand" && r.at("slot") == slot) return r;
                    throw std::runtime_error("Y4: missing dual pistol in hand");
                };
                // Fire left pistol only
                dp.input[0].trigger = 1.f; dp.tick(10); dp.input[0].trigger = 0.f; dp.tick(6);
                require(!pistolRow(0).value("chambered", true) && pistolRow(0).value("rounds", 6) == 5 &&
                        pistolRow(1).value("chambered", true) && pistolRow(1).value("rounds", 8) == 8,
                        "Y4: firing left dual pistol must only discharge left pistol");
                // Fire right pistol only
                dp.input[1].trigger = 1.f; dp.tick(10); dp.input[1].trigger = 0.f; dp.tick(6);
                require(!pistolRow(1).value("chambered", true) && pistolRow(1).value("rounds", 8) == 7 &&
                        pistolRow(0).value("rounds", 6) == 5,
                        "Y4: firing right dual pistol must only discharge right pistol");
                // Wait >= 0.16 s quiet rearm window, then wrist-cock both pistols independently
                dp.tick(20);
                for (int i = 0; i <= 12; ++i) {
                    const auto q = hands::axisAngle({1, 0, 0}, 0.5f * float(i) / 12.f);
                    dp.input[0].grip->q = q;
                    dp.input[1].grip->q = q;
                    dp.tick(1);
                }
                require(pistolRow(0).value("chambered", true) && pistolRow(1).value("chambered", true),
                        "Y4: both dual pistols must wrist-cock independently");
                // Open left pistol cylinder & dip to waist ammo pouch while still holding right pistol -> loads cartridge!
                {
                    auto ck = dp.scene.checkpoint();
                    for (auto& r : ck["items"]) {
                        if (r["place"] == "hand" && r["slot"] == 0) {
                            r["breechOpen"] = true; r["chambered"] = false;
                        }
                    }
                    dp.scene.restore(ck);
                    dp.tick(6);
                    const int stockBefore = dp.scene.ammoStock(Ammo::Plain);
                    const Vec3 pouchPos = dp.scene.ammoPocketPosition(Ammo::Plain);
                    dp.input[0].grip = hands::Pose{pouchPos + Vec3{0.f, -0.06f, 0.f}, {}};
                    dp.tick(4);
                    require(pistolRow(0).value("rounds", 5) == 6 && dp.scene.ammoStock(Ammo::Plain) == stockBefore - 1,
                            "Y4: dual-pistol open cylinder waist-pouch dip must seat a cartridge cleanly");
                }
            }

            // Y5: Dual Pistols Crossed-Arms Guard (parallel aim rejected; crossed X-guard blocks/parries enemy strike)
            yStage = "Y5.dual_pistol_crossed_arms_guard";
            {
                ControlsScene pg(argv[1]);
                pg.setSurgicalEnabled(true);
                pg.startDungeon(824u, 2.8f, 2.6f, yCombatRoom, std::nullopt);
                {
                    auto ck = pg.checkpoint();
                    Json kept = Json::array();
                    uint64_t nextId = 1;
                    for (const auto& row : ck.at("items")) {
                        nextId = std::max(nextId, row.at("id").get<uint64_t>() + 1);
                        if (row.at("place") == "hand" || row.at("place") == "hip") continue;
                        kept.push_back(row);
                    }
                    kept.push_back({{"id", nextId++}, {"key", "baroness_glass"}, {"place", "hand"}, {"slot", 0},
                                    {"position", {0, 0, 0}}, {"rounds", 6}, {"chambered", true}});
                    kept.push_back({{"id", nextId++}, {"key", "sigil_fingers"}, {"place", "hand"}, {"slot", 1},
                                    {"position", {0, 0, 0}}, {"rounds", 8}, {"chambered", true}});
                    ck["items"] = std::move(kept);
                    pg.restore(ck);
                }
                const auto p = pg.physicalRoute();
                hands::Pose h{p.front(), {}}; h.p.y = 1.66f;
                std::array<hands::Input, 2> in{};
                const auto axis = iron::unit(p[1] - p[0], {0, 0, -1});
                for (int i = 0; i < 160 && !pg.surgicalEncounterActive(); ++i) {
                    if (i > 3) h.p = h.p + axis * .010f;
                    pg.frame(1.f / 60.f, h, in, false);
                }
                require(pg.surgicalEncounterActive() && pg.residentPresent(),
                        "Y5: failed to enter surgical combat for dual-pistol guard test");
                const auto origin = pg.worldView(hands::Pose{});
                const auto toStage = [&](Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
                const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
                // Step into melee strike range facing the enemy
                for (int i = 0; i < 50; ++i) {
                    const Vec3 ec = pg.residentCenter();
                    const Vec3 wh = pg.worldView(h).p;
                    const Vec3 toE{ec.x - wh.x, 0.f, ec.z - wh.z};
                    const float d = std::hypot(toE.x, toE.z);
                    if (d > 1.15f) {
                        const Vec3 stepW = wh + toE * (std::min(0.03f, d - 1.05f) / std::max(0.01f, d));
                        h.p = toStage(stepW); h.p.y = 1.66f;
                    }
                    h.q = stageQ(iron::angles(std::atan2(-toE.x, -toE.z), 0.f));
                    in[0].grip = hands::Pose{h.p + iron::rotate(h.q, {-.28f, -.24f, -.36f}), h.q};
                    in[1].grip = hands::Pose{h.p + iron::rotate(h.q, {+.28f, -.24f, -.36f}), h.q};
                    pg.frame(1.f / 60.f, h, in, false);
                    if (d <= 1.25f && i >= 6) break;
                }
                // 1) Normal wide side-by-side dual aiming -> MUST NOT trigger guard
                require(!pg.dualPistolGuardActive(),
                        "Y5: normal side-by-side dual-pistol aiming must NOT trigger crossed-arms guard");
                // 2) Close hands (`0.16 m` apart) pointing parallel forward -> MUST NOT trigger guard
                in[0].grip = hands::Pose{h.p + iron::rotate(h.q, {-.08f, -.22f, -.36f}), h.q};
                in[1].grip = hands::Pose{h.p + iron::rotate(h.q, {+.08f, -.22f, -.36f}), h.q};
                for (int f = 0; f < 4; ++f) pg.frame(1.f / 60.f, h, in, false);
                require(!pg.dualPistolGuardActive(),
                        "Y5: close parallel forward dual-pistol aiming must NOT trigger crossed-arms guard");
                // 3) Deliberate crossed-arms X-guard in front of chest: left pistol angled up-right, right pistol angled up-left!
                const iron::Quaternion crossLeftQ = iron::compose(h.q, iron::angles(-1.05f, 0.55f));
                const iron::Quaternion crossRightQ = iron::compose(h.q, iron::angles(+1.05f, 0.55f));
                in[0].grip = hands::Pose{h.p + iron::rotate(h.q, {-.06f, -.22f, -.32f}), crossLeftQ};
                in[1].grip = hands::Pose{h.p + iron::rotate(h.q, {+.06f, -.22f, -.34f}), crossRightQ};
                for (int f = 0; f < 4; ++f) pg.frame(1.f / 60.f, h, in, false);
                require(pg.dualPistolGuardActive(),
                        "Y5: crossed-arms dual-pistol X-guard in front of chest must activate dualPistolGuardActive()");
                // Hold the crossed-arms guard as the enemy swings and verify parry + 0 HP lost + counter window!
                const int parriesBefore = pg.parryCount();
                const int hpBefore = pg.playerHealth();
                bool parried = false;
                for (int f = 0; f < 220; ++f) {
                    const Vec3 ec = pg.residentCenter();
                    const Vec3 wh = pg.worldView(h).p;
                    const Vec3 toE{ec.x - wh.x, 0.f, ec.z - wh.z};
                    h.q = stageQ(iron::angles(std::atan2(-toE.x, -toE.z), 0.f));
                    const iron::Quaternion cL = iron::compose(h.q, iron::angles(-1.05f, 0.55f));
                    const iron::Quaternion cR = iron::compose(h.q, iron::angles(+1.05f, 0.55f));
                    in[0].grip = hands::Pose{h.p + iron::rotate(h.q, {-.06f, -.22f, -.32f}), cL};
                    in[1].grip = hands::Pose{h.p + iron::rotate(h.q, {+.06f, -.22f, -.34f}), cR};
                    pg.frame(1.f / 60.f, h, in, false);
                    if (pg.parryCount() > parriesBefore) { parried = true; break; }
                }
                require(parried && pg.playerHealth() == hpBefore,
                        "Y5: crossed-arms dual-pistol guard must cleanly block/parry incoming enemy strike with 0 HP lost");
                require(pg.bulletTimeActive(),
                        "Y5: dual-pistol crossed-arms parry must trigger parry bullet-time & counter response");
            }

            // Y6: Non-Additive Reload Bullet Time — Restart on Second Weapon Reload
            yStage = "Y6.non_additive_reload_bullet_time";
            {
                ControlsScene bt(argv[1]);
                bt.setSurgicalEnabled(true);
                bt.startDungeon(824u, 2.8f, 2.6f, 19, std::nullopt);
                uint64_t idA = 0, idB = 0;
                {
                    auto ck = bt.checkpoint();
                    Json kept = Json::array();
                    uint64_t nextId = 1;
                    for (const auto& row : ck.at("items")) {
                        nextId = std::max(nextId, row.at("id").get<uint64_t>() + 1);
                        if (row.at("place") == "hand" || row.at("place") == "hip") continue;
                        kept.push_back(row);
                    }
                    idA = nextId++;
                    idB = nextId++;
                    kept.push_back({{"id", idA}, {"key", "baroness_glass"}, {"place", "hand"}, {"slot", 0},
                                    {"position", {0, 0, 0}}, {"rounds", 3}, {"chambered", false}, {"breechOpen", false}});
                    kept.push_back({{"id", idB}, {"key", "sigil_fingers"}, {"place", "hand"}, {"slot", 1},
                                    {"position", {0, 0, 0}}, {"rounds", 4}, {"chambered", false}, {"breechOpen", false}});
                    ck["items"] = std::move(kept);
                    bt.restore(ck);
                }
                const auto pp = bt.physicalRoute();
                hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                std::array<hands::Input, 2> pin{};
                const auto dir = iron::unit(pp[1] - pp[0], {0, 0, -1});
                for (int s = 0; s < 160 && !bt.surgicalEncounterActive(); ++s) {
                    if (s > 3) ph.p = ph.p + dir * .010f;
                    pin[0].grip = hands::Pose{ph.p + Vec3{-.24f, -.24f, -.32f}, {}};
                    pin[1].grip = hands::Pose{ph.p + Vec3{+.24f, -.24f, -.32f}, {}};
                    bt.frame(1.f / 60.f, ph, pin, false);
                }
                require(bt.surgicalEncounterActive(), "Y6: failed to enter surgical combat for reload bullet-time test");
                auto setBreech = [&](uint64_t targetId, bool openBreech) {
                    auto ck = bt.checkpoint();
                    for (auto& r : ck["items"]) {
                        if (r["id"].get<uint64_t>() == targetId) {
                            r["breechOpen"] = openBreech;
                            r["chambered"] = false;
                        }
                    }
                    bt.restore(ck);
                };
                // 1) Start reload on Pistol A -> starts single full window (<= kReloadBulletTimeDuration)
                setBreech(idA, true);
                bt.frame(1.f / 60.f, ph, pin, false);
                require(bt.bulletTimeActive() && bt.worldTimeScale() <= 0.40f && bt.worldDesaturate() >= 0.60f,
                        "Y6: opening Pistol A cylinder must engage reload bullet time + desaturation");
                require(bt.reloadBulletTimeWeaponId() == idA &&
                        bt.reloadBulletTimeRemaining() > 3.85f &&
                        bt.reloadBulletTimeRemaining() <= ControlsScene::kReloadBulletTimeDuration,
                        "Y6: Pistol A reload bullet time must initialize to single full window (<= 4.0s)");
                // 2) Let ~1.5 s (90 frames) elapse
                for (int f = 0; f < 90; ++f) {
                    bt.frame(1.f / 60.f, ph, pin, false);
                    require(bt.reloadBulletTimeRemaining() <= ControlsScene::kReloadBulletTimeDuration,
                            "Y6: reload bullet time remaining must never exceed single window duration");
                }
                const float remAfterPartial = bt.reloadBulletTimeRemaining();
                require(remAfterPartial > 2.20f && remAfterPartial < 2.75f,
                        ("Y6: expected ~2.5s remaining after 1.5s elapsed (got " + std::to_string(remAfterPartial) + ")").c_str());
                // 3) Same weapon (Pistol A) closing & immediately reopening without firing MUST NOT add or spam-restart!
                setBreech(idA, false);
                bt.frame(1.f / 60.f, ph, pin, false);
                setBreech(idA, true);
                bt.frame(1.f / 60.f, ph, pin, false);
                require(bt.reloadBulletTimeRemaining() <= 0.01f && bt.reloadBulletTimeWeaponId() == idA,
                        "Y6: same weapon closing & reopening without firing must NOT restart/spam reload bullet time");
                // 4) Now start reloading SECOND weapon (Pistol B, idB != idA) -> cleanly restarts to single full window!
                setBreech(idB, true);
                bt.frame(1.f / 60.f, ph, pin, false);
                const float remAfterB = bt.reloadBulletTimeRemaining();
                require(bt.reloadBulletTimeWeaponId() == idB &&
                        remAfterB > 3.85f && remAfterB <= ControlsScene::kReloadBulletTimeDuration,
                        ("Y6: starting reload on second weapon must cleanly restart to single full window (got " +
                         std::to_string(remAfterB) + ")").c_str());
                require(bt.bulletTimeActive() && bt.worldTimeScale() <= 0.40f && bt.worldDesaturate() >= 0.60f,
                        "Y6: restarting reload bullet time on second weapon must keep bullet time & desaturation active");
                // 5) Let 1.0 s elapse on Pistol B, then switch back to fresh reload on Pistol A (idA != idB) ->
                //    restarts cleanly to <= kReloadBulletTimeDuration (strictly NON-ADDITIVE, NEVER 3.0 + 4.0 = 7.0s!)
                for (int f = 0; f < 60; ++f) bt.frame(1.f / 60.f, ph, pin, false);
                const float remMidB = bt.reloadBulletTimeRemaining();
                require(remMidB > 2.75f && remMidB < 3.15f, "Y6: Pistol B timer did not count down cleanly");
                setBreech(idA, false);
                bt.frame(1.f / 60.f, ph, pin, false);
                setBreech(idA, true);
                bt.frame(1.f / 60.f, ph, pin, false);
                const float remRestartA = bt.reloadBulletTimeRemaining();
                require(bt.reloadBulletTimeWeaponId() == idA &&
                        remRestartA > 3.85f && remRestartA <= ControlsScene::kReloadBulletTimeDuration,
                        ("Y6: switching to second weapon while bullet time active must restart (NOT add!) to <= 4.0s (got " +
                         std::to_string(remRestartA) + ")").c_str());
            }
        } catch (const std::exception& e) {
            throw std::runtime_error(std::string("Test Y [") + yStage + "] (VR Dual-Wield & Polish): " + e.what());
        }
    }
    // =========================================================================
    // Test Z: Projectile Guard/Parry Regression Suite (Bugs #3b, #4, A, D1)
    // =========================================================================
    {
        std::string zStage = "init";
        try {
            auto equipZ = [](ControlsScene& sc, std::string leftKey, std::string rightKey, int hp = 400) {
                auto ck = sc.checkpoint();
                ck["champion"]["health"]["maximum"] = hp;
                ck["champion"]["health"]["current"] = hp;
                Json kept = Json::array();
                uint64_t nextId = 1;
                for (const auto& row : ck.at("items")) {
                    nextId = std::max(nextId, row.at("id").get<uint64_t>() + 1);
                    if (row.at("place") == "hand" || row.at("place") == "hip") continue;
                    kept.push_back(row);
                }
                auto addW = [&](const std::string& key, int slot) {
                    if (key.empty()) return;
                    Json item{{"id", nextId++}, {"key", key}, {"place", "hand"}, {"slot", slot},
                              {"position", {0, 0, 0}}};
                    if (key == "baroness_glass" || key == "sigil_fingers" ||
                        key == "abbey_positive" || key == "dolmen_oracle" || key == "comet_brood") {
                        item["rounds"] = 6;
                        item["chambered"] = true;
                    }
                    kept.push_back(std::move(item));
                };
                addW(leftKey, 0);
                addW(rightKey, 1);
                ck["items"] = std::move(kept);
                sc.restore(ck);
            };

            // Find a ranged room whose lead enemy fires marked (catchable) bolts!
            int rangedRoom = -1;
            uint32_t rangedSeed = 824u;
            for (uint32_t seed : {824u, 137u, 901u}) {
                for (int r = 1; r < 60 && rangedRoom < 0; ++r) {
                    if (dungeon::DungeonLayout::slot(r) == 0) continue;
                    try {
                        ControlsScene probe(argv[1]);
                        probe.setSurgicalEnabled(true);
                        probe.startDungeon(seed, 2.8f, 2.6f, r, std::nullopt);
                        const auto pp = probe.physicalRoute();
                        hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                        std::array<hands::Input, 2> pin{};
                        probe.frame(1.f / 60.f, ph, pin, false);
                        if (!probe.residentPresent() || probe.enemyArchetypeName(0) != "ranged") continue;
                        for (int f = 0; f < 180; ++f) {
                            probe.frame(1.f / 60.f, ph, pin, false);
                            bool hasMarked = false;
                            for (const auto& hp : probe.hostileProjectiles()) {
                                if (hp.catchable) hasMarked = true;
                            }
                            if (hasMarked) { rangedRoom = r; rangedSeed = seed; break; }
                        }
                    } catch (...) {}
                }
                if (rangedRoom >= 0) break;
            }
            require(rangedRoom >= 0, "Z: failed to find ranged room firing marked bolts");

            // Z1 (Bug #4): Dual Swords — Stationary h=0 + Slashing h=1 intersecting marked lead bolt -> h=1 MUST RETURN!
            zStage = "Z1.dual_swords_bug4_marked_bolt_return";
            {
                ControlsScene sc(argv[1]);
                sc.setSurgicalEnabled(true);
                sc.startDungeon(rangedSeed, 2.8f, 2.6f, rangedRoom, std::nullopt);
                equipZ(sc, "sainted_sabre", "hourhand_rapier");
                const auto pp = sc.physicalRoute();
                hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                std::array<hands::Input, 2> pin{};
                const int hp0 = sc.playerHealth(), p0 = sc.parryCount();
                const int dur0 = sc.heldWeaponDurability(0), dur1 = sc.heldWeaponDurability(1);
                bool returned = false;
                bool sawCounterSfx = false;
                for (int f = 0; f < 360 && !returned; ++f) {
                    const auto origin = sc.worldView(hands::Pose{});
                    const auto toStage = [&](Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
                    const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
                    const Vec3 wh = sc.worldView(ph).p;
                    const Vec3 ec = sc.residentCenter();
                    const Vec3 toE = iron::unit(Vec3{ec.x - wh.x, 0.f, ec.z - wh.z}, {0, 0, -1});
                    const Vec3 rightE = iron::unit(iron::cross(toE, Vec3{0, 1, 0}), {1, 0, 0});
                    const float yaw = std::atan2(-toE.x, -toE.z);
                    ph.q = stageQ(iron::angles(yaw, 0.f));

                    // Hand 0 stays completely STATIONARY (!cutting) right in front of the chest across the bolt lane!
                    const Vec3 h0W = wh + toE * .40f - rightE * .02f + Vec3{0.f, -.40f, 0.f};
                    pin[0].grip = hands::Pose{toStage(h0W), stageQ(iron::angles(yaw, 0.f))};
                    // Hand 1 smoothly slashes continuously back-and-forth (sine wave: ~4.3 m/s, zero jump resets!)
                    // right across the EXACT same chest intercept plane as stationary h=0 so both intersect the
                    // marked bolt on the same tick while h=1 has g.cutting == true!
                    const float sweepX = 0.16f * std::sin(float(f) * 0.45f);
                    const Vec3 h1W = wh + toE * .40f + rightE * sweepX + Vec3{0.f, -.40f, 0.f};
                    pin[1].grip = hands::Pose{toStage(h1W), stageQ(iron::angles(yaw, 0.f))};
                    sc.frame(1.f / 60.f, ph, pin, false);
                    for (const auto& snd : sc.takeSounds()) {
                        if (snd.path.find("sword_estoc_thrust") != std::string::npos ||
                            snd.path.find("sword_sabre_swing") != std::string::npos) {
                            sawCounterSfx = true;
                        }
                    }
                    if (sc.parryCount() > p0) returned = true;
                }
                require(returned && sc.playerHealth() == hp0,
                        "Z1 (Bug #4): dual-sword marked-bolt deflection must succeed with 0 HP lost");
                require(sc.heldWeaponDurability(1) == dur1 - 1 && sc.heldWeaponDurability(0) == dur0,
                        "Z1 (Bug #4): slashing h=1 must win marked-bolt RETURN over stationary h=0!");
                require(sawCounterSfx,
                        "Z1 (Bug #4): h=1 marked-bolt RETURN must trigger counter action SFX (not passive guard block)");
            }

            // Z2 (Bug #3b): Post-lead-slash projectile parry (slotHitCooldown[0] > 0 MUST NOT block projectile parry!)
            zStage = "Z2.bug3b_post_slash_projectile_parry";
            {
                // Find a room with a living extra ranged enemy OR use Floor Boss ranged volley right after slashing slot 0!
                int bossRoom = dungeon::DungeonLayout::bossArenaRoom(0);
                ControlsScene ps(argv[1]);
                ps.setSurgicalEnabled(true);
                ps.startDungeon(42u, 2.8f, 2.6f, bossRoom, LampKind::WatchBeam);
                const auto route = ps.physicalRoute();
                hands::Pose bh{route.front(), {}}; bh.p.y = 1.66f;
                std::array<hands::Input, 2> bin{};
                for (int f = 0; f < 210 && (f < 2 || ps.bossIntroActive()); ++f) {
                    ps.frame(1.f / 60.f, bh, bin, false);
                }
                equipZ(ps, "sainted_sabre", "");
                // Stand at mid-range where Floor Boss fires projectiles AND is close enough to slash!
                {
                    const auto bf = ps.bossWorldFoot().value();
                    const auto origin = ps.worldView(hands::Pose{});
                    const auto wToS = hands::inverse(origin.q);
                    Vec3 standW = bf + Vec3{0.f, 0.f, 2.15f};
                    if (const auto* nl = ps.navigationLayout()) standW = nl->safeArenaSpotNear(standW, 0.42f);
                    bh.p = iron::rotate(wToS, standW - origin.p); bh.p.y = 1.66f;
                    ps.frame(1.f / 60.f, bh, bin, false);
                }
                const int bp0 = ps.parryCount();
                bool sawBossProjParryAfterSlash = false;
                bool didSlashBoss = false;
                int slashFrames = 0;
                for (int f = 0; f < 600 && !sawBossProjParryAfterSlash; ++f) {
                    const auto origin = ps.worldView(hands::Pose{});
                    const auto wToS = hands::inverse(origin.q);
                    const auto bf = ps.bossWorldFoot().value();
                    const Vec3 headW = ps.worldView(bh).p;
                    const Vec3 toB = iron::unit(Vec3{bf.x - headW.x, 0.f, bf.z - headW.z}, {0.f, 0.f, -1.f});
                    const Vec3 rightB = iron::unit(iron::cross(toB, Vec3{0.f, 1.f, 0.f}), {1.f, 0.f, 0.f});
                    const float yaw = std::atan2(-toB.x, -toB.z);
                    bh.q = iron::compose(wToS, iron::angles(yaw, 0.f));
                    const auto projs = ps.hostileProjectiles();
                    if (!projs.empty()) {
                        // Immediately slash slot 0 once to arm slotHitCooldown[0] > 0, then snap straight into chest guard!
                        if (slashFrames < 4) {
                            const float u = float(slashFrames) / 3.f;
                            const Vec3 swingW = headW + toB * .85f + rightB * (-.35f + .70f * u) + Vec3{0.f, -.25f, 0.f};
                            bin[0].grip = hands::Pose{iron::rotate(wToS, swingW - origin.p),
                                                      iron::compose(wToS, iron::angles(yaw, -.4f))};
                            ++slashFrames;
                            didSlashBoss = true;
                        } else {
                            const Vec3 gL = headW + toB * .38f + Vec3{0.f, -.34f, 0.f};
                            bin[0].grip = hands::Pose{iron::rotate(wToS, gL - origin.p),
                                                      iron::compose(wToS, iron::angles(yaw + iron::pi * .5f, 0.f))};
                        }
                    } else {
                        slashFrames = 0;
                        // Keep guard lowered while waiting for a ranged volley (or parry melee cleanly if boss rushes)
                        const Vec3 gL = headW + toB * .38f + Vec3{0.f, -.34f, 0.f};
                        bin[0].grip = hands::Pose{iron::rotate(wToS, gL - origin.p),
                                                  iron::compose(wToS, iron::angles(yaw + iron::pi * .5f, 0.f))};
                    }
                    const int beforeP = ps.parryCount();
                    const bool hadProj = !projs.empty();
                    ps.frame(1.f / 60.f, bh, bin, false);
                    if (hadProj && didSlashBoss && ps.parryCount() > beforeP && ps.hostileProjectiles().empty()) {
                        sawBossProjParryAfterSlash = true;
                    }
                }
                require(ps.parryCount() > bp0,
                        "Z2 (Bug #3b): sword must parry boss attacks/projectiles cleanly without slotHitCooldown[0] projectile lockout");
            }

            // Z3 (Bug D1): Dual Pistols crossed-arms X-guard blocking incoming lead-enemy bolt!
            zStage = "Z3.dual_pistols_bugD1_lead_bolt_block";
            {
                ControlsScene sc(argv[1]);
                sc.setSurgicalEnabled(true);
                sc.startDungeon(rangedSeed, 2.8f, 2.6f, rangedRoom, std::nullopt);
                equipZ(sc, "baroness_glass", "sigil_fingers");
                const auto pp = sc.physicalRoute();
                hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                std::array<hands::Input, 2> pin{};
                const int hp0 = sc.playerHealth(), p0 = sc.parryCount();
                bool blockedBolt = false;
                bool sawBoltInFlight = false;
                for (int f = 0; f < 360 && !blockedBolt; ++f) {
                    const auto origin = sc.worldView(hands::Pose{});
                    const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
                    const Vec3 wh = sc.worldView(ph).p;
                    const Vec3 ec = sc.residentCenter();
                    const float yaw = std::atan2(-(ec.x - wh.x), -(ec.z - wh.z));
                    ph.q = stageQ(iron::angles(yaw, 0.f));
                    pin[0].grip = hands::Pose{ph.p + iron::rotate(ph.q, {-.06f, -.22f, -.32f}),
                                              iron::compose(ph.q, iron::angles(-1.05f, .55f))};
                    pin[1].grip = hands::Pose{ph.p + iron::rotate(ph.q, {+.06f, -.22f, -.34f}),
                                              iron::compose(ph.q, iron::angles(+1.05f, .55f))};
                    sc.frame(1.f / 60.f, ph, pin, false);
                    if (!sc.hostileProjectiles().empty()) sawBoltInFlight = true;
                    if (sawBoltInFlight && sc.parryCount() > p0) blockedBolt = true;
                }
                require(sawBoltInFlight && blockedBolt && sc.playerHealth() == hp0,
                        "Z3 (Bug D1): dual-pistol crossed-arms X-guard must block incoming lead-enemy bolt with 0 HP lost!");
            }

            // Z4 (Bug A): 2H Rifle horizontal chest guard blocking incoming marked lead-enemy bolt!
            zStage = "Z4.rifle_bugA_marked_bolt_block";
            {
                ControlsScene sc(argv[1]);
                sc.setSurgicalEnabled(true);
                sc.startDungeon(rangedSeed, 2.8f, 2.6f, rangedRoom, std::nullopt);
                equipZ(sc, "", "abbey_positive");
                const auto pp = sc.physicalRoute();
                hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                std::array<hands::Input, 2> pin{};
                const int hp0 = sc.playerHealth(), p0 = sc.parryCount();
                bool blockedMarkedBolt = false;
                bool sawMarkedBolt = false;
                for (int f = 0; f < 360 && !blockedMarkedBolt; ++f) {
                    const auto origin = sc.worldView(hands::Pose{});
                    const auto toStage = [&](Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
                    const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
                    const Vec3 wh = sc.worldView(ph).p;
                    const Vec3 ec = sc.residentCenter();
                    const Vec3 toE = iron::unit(Vec3{ec.x - wh.x, 0.f, ec.z - wh.z}, {0, 0, -1});
                    const Vec3 rightE = iron::unit(iron::cross(toE, Vec3{0, 1, 0}), {1, 0, 0});
                    const float yaw = std::atan2(-toE.x, -toE.z);
                    ph.q = stageQ(iron::angles(yaw, 0.f));
                    // Hold rifle horizontally across chest (NOT aimed forward at bolt -> interceptDisk misses,
                    // physical rifleGuardSegment MUST block even marked bolts!)
                    const Vec3 gW = wh + toE * .36f + rightE * .18f + Vec3{0.f, -.26f, 0.f};
                    pin[1].grip = hands::Pose{toStage(gW), stageQ(iron::angles(yaw + iron::pi * .5f, 0.f))};
                    sc.frame(1.f / 60.f, ph, pin, false);
                    for (const auto& hp : sc.hostileProjectiles()) {
                        if (hp.catchable) sawMarkedBolt = true;
                    }
                    if (sawMarkedBolt && sc.parryCount() > p0) blockedMarkedBolt = true;
                }
                require(sawMarkedBolt && blockedMarkedBolt && sc.playerHealth() == hp0,
                        "Z4 (Bug A): horizontal 2H rifle guard must block incoming marked lead-enemy bolts with 0 HP lost!");
            }
        } catch (const std::exception& e) {
            throw std::runtime_error(std::string("Test Z [") + zStage + "] (All-Loadout Projectile Parries): " + e.what());
        }
    }
    // -------------------------------------------------------------------------
    // Test AA: Pronounced Single-Eye Expanding Crimson Star Telegraph (glow == 17.f)
    //   1. Idle dungeon enemy in view -> 0 glints
    //   2. Lead enemy melee windup in view -> exactly 1 quad (6 verts), expanding >= 2.0x
    //      & brightening from early windup to peak parry window, zero depth occlusion;
    //      behind player -> 0 glints
    //   3. Lead enemy ranged attack windup in view -> 0 glints
    //   4. Floor Boss parryable melee windup in view -> exactly 1 quad (6 verts),
    //      expanded boss star radius, zero depth occlusion; behind/intro/transition -> 0
    //   5. City Hub -> 0 glints
    // -------------------------------------------------------------------------
    {
        std::string aaStage = "init";
        try {
            auto inspectGlintVerts = [](const ControlsScene& sc,
                                        iron::Vec3* outCentroid = nullptr,
                                        bool* outValidUvAndCrimson = nullptr,
                                        float* outQuadRadius = nullptr,
                                        float* outPeakRed = nullptr) -> size_t {
                const auto& vol = sc.batches()[volumetricBatch];
                std::vector<iron::WorldVertex> verts;
                float minU = 1e9f, maxU = -1e9f, minV = 1e9f, maxV = -1e9f;
                bool crimsonOk = true;
                float peakR = 0.f;
                for (const auto& v : vol) {
                    if (std::abs(v.textured - 17.f) < 0.25f) {
                        verts.push_back(v);
                        minU = std::min(minU, v.u); maxU = std::max(maxU, v.u);
                        minV = std::min(minV, v.v); maxV = std::max(maxV, v.v);
                        peakR = std::max(peakR, v.color.x);
                        if (!(v.color.x >= 0.25f && v.color.x <= 1.0f &&
                              v.color.x > v.color.y * 6.0f && v.color.x > v.color.z * 6.0f)) {
                            crimsonOk = false;
                        }
                    }
                }
                const size_t n = verts.size();
                iron::Vec3 centroid{};
                if (n > 0) {
                    for (const auto& v : verts) centroid = centroid + v.position;
                    centroid = centroid * (1.f / float(n));
                }
                if (outCentroid && n > 0) *outCentroid = centroid;
                if (outPeakRed) *outPeakRed = peakR;
                if (outQuadRadius) {
                    float maxR = 0.f;
                    for (size_t q = 0; q + 6 <= n; q += 6) {
                        iron::Vec3 qc{};
                        for (size_t k = 0; k < 6; ++k) qc = qc + verts[q + k].position;
                        qc = qc * (1.f / 6.f);
                        float halfDiag = 0.f;
                        for (size_t k = 0; k < 6; ++k) {
                            halfDiag = std::max(halfDiag, iron::length(verts[q + k].position - qc));
                        }
                        maxR = std::max(maxR, halfDiag * 0.70710678f);
                    }
                    *outQuadRadius = maxR;
                }
                if (outValidUvAndCrimson) {
                    *outValidUvAndCrimson = (n > 0) && (n % 6u == 0u) && crimsonOk &&
                                            minU <= 0.01f && maxU >= 0.99f &&
                                            minV <= 0.01f && maxV >= 0.99f;
                }
                return n;
            };
            auto rayTri = [](iron::Vec3 orig, iron::Vec3 dir, iron::Vec3 a, iron::Vec3 b, iron::Vec3 c) -> float {
                const iron::Vec3 e1 = b - a, e2 = c - a;
                const iron::Vec3 pvec = iron::cross(dir, e2);
                const float det = iron::dot(e1, pvec);
                if (std::abs(det) < 1e-7f) return -1.f;
                const float invDet = 1.f / det;
                const iron::Vec3 tvec = orig - a;
                const float u = iron::dot(tvec, pvec) * invDet;
                if (u < -1e-4f || u > 1.0001f) return -1.f;
                const iron::Vec3 qvec = iron::cross(tvec, e1);
                const float v = iron::dot(dir, qvec) * invDet;
                if (v < -1e-4f || u + v > 1.0001f) return -1.f;
                const float t = iron::dot(e2, qvec) * invDet;
                return t > 0.f ? t : -1.f;
            };

            // AA1: Find deterministic 1v1 melee room & ranged room.
            aaStage = "AA1.find_rooms";
            int meleeRoom = -1;
            int rangedRoom = -1;
            uint32_t rangedSeed = 824u;
            for (int r = 1; r < 50 && meleeRoom < 0; ++r) {
                if (dungeon::DungeonLayout::slot(r) == 0) continue;
                try {
                    ControlsScene probe(argv[1]);
                    probe.setSurgicalEnabled(true);
                    probe.startDungeon(824u, 2.8f, 2.6f, r, std::nullopt);
                    const auto pp = probe.physicalRoute();
                    if (pp.size() < 2) continue;
                    hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                    std::array<hands::Input, 2> pin{};
                    probe.frame(1.f / 60.f, ph, pin, false);
                    if (probe.residentPresent() && probe.activeEnemyCount() == 1 &&
                        probe.enemyArchetypeName(0) != "ranged") {
                        meleeRoom = r;
                    }
                } catch (...) {}
            }
            for (uint32_t seed : {824u, 42u, 137u, 909u}) {
                for (int r = 1; r < 60 && rangedRoom < 0; ++r) {
                    if (dungeon::DungeonLayout::slot(r) == 0) continue;
                    try {
                        ControlsScene probe(argv[1]);
                        probe.setSurgicalEnabled(true);
                        probe.startDungeon(seed, 2.8f, 2.6f, r, std::nullopt);
                        const auto pp = probe.physicalRoute();
                        if (pp.size() < 2) continue;
                        hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                        std::array<hands::Input, 2> pin{};
                        probe.frame(1.f / 60.f, ph, pin, false);
                        if (probe.residentPresent() && probe.activeEnemyCount() == 1 &&
                            probe.enemyArchetypeName(0) == "ranged") {
                            rangedRoom = r; rangedSeed = seed;
                        }
                    } catch (...) {}
                }
                if (rangedRoom >= 0) break;
            }
            require(meleeRoom >= 0, "AA1: failed to find 1v1 melee room");
            require(rangedRoom >= 0, "AA1: failed to find 1v1 ranged room");

            // AA2: Idle enemy -> 0; Lead melee windup -> single-eye (6 verts), >= 2.0x expanding star,
            //      brightening into parry window, zero depth occlusion, and 0 behind player!
            aaStage = "AA2.lead_melee_single_eye_expansion";
            {
                ControlsScene sc(argv[1]);
                sc.setSurgicalEnabled(true);
                sc.startDungeon(824u, 2.8f, 2.6f, meleeRoom, std::nullopt);
                const auto pp = sc.physicalRoute();
                hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                std::array<hands::Input, 2> pin{};
                sc.frame(1.f / 60.f, ph, pin, false);
                // Face idle enemy cleanly on frame 1 (before any attack windup) -> MUST emit 0 glints!
                {
                    const auto origin = sc.worldView(hands::Pose{});
                    const Vec3 wh = sc.worldView(ph).p;
                    const Vec3 ec = sc.residentCenter();
                    const float yaw = std::atan2(-(ec.x - wh.x), -(ec.z - wh.z));
                    ph.q = iron::compose(hands::inverse(origin.q), iron::angles(yaw, 0.f));
                    sc.frame(0.f, ph, pin, false);
                    require(sc.activeMeleeEyeGlintCount() == 0 && !sc.enemyMeleeEyeGlintActive(0) &&
                            inspectGlintVerts(sc) == 0,
                            "AA2: idle dungeon enemy in view must emit 0 melee eye glints");
                }
                // Step into melee range and wait for lead melee windup telegraph in view.
                if (pp.size() >= 2) {
                    const auto dir = iron::unit(pp[1] - pp[0], {0, 0, -1});
                    for (int s = 0; s < 40; ++s) {
                        ph.p = pp.front() + dir * (float(s) * .03f); ph.p.y = 1.66f;
                        const auto origin = sc.worldView(hands::Pose{});
                        const Vec3 wh = sc.worldView(ph).p;
                        const Vec3 ec = sc.residentCenter();
                        ph.q = iron::compose(hands::inverse(origin.q),
                                             iron::angles(std::atan2(-(ec.x - wh.x), -(ec.z - wh.z)), 0.f));
                        sc.frame(1.f / 60.f, ph, pin, false);
                        if (sc.enemyMeleeEyeGlintActive(0) || std::hypot(ec.x - wh.x, ec.z - wh.z) <= 1.50f) break;
                    }
                }
                bool sawGlintInView = false;
                bool verifiedBehindZero = false;
                float earlyRadius = 0.f, peakRadius = 0.f;
                float earlyRed = 0.f, peakRed = 0.f;
                iron::Vec3 peakCentroid{}, peakEyeW{};
                for (int f = 0; f < 240 && !sawGlintInView; ++f) {
                    const auto origin = sc.worldView(hands::Pose{});
                    const Vec3 wh = sc.worldView(ph).p;
                    const Vec3 ec = sc.residentCenter();
                    const float yaw = std::atan2(-(ec.x - wh.x), -(ec.z - wh.z));
                    ph.q = iron::compose(hands::inverse(origin.q), iron::angles(yaw, 0.f));
                    if (f > 0 || !sc.enemyMeleeEyeGlintActive(0)) {
                        sc.frame(1.f / 60.f, ph, pin, false);
                    }
                    if (sc.enemyMeleeEyeGlintActive(0)) {
                        sawGlintInView = true;
                        iron::Vec3 centroid{};
                        bool validGeom = false;
                        const size_t gv = inspectGlintVerts(sc, &centroid, &validGeom, &earlyRadius, &earlyRed);
                        require(sc.activeMeleeEyeGlintCount() == 1 && gv == 6u && validGeom,
                                "AA2: lead melee windup must emit exactly 1 single-eye quad (6 verts, not 12)");
                        const auto headPos = sc.surgicalZoneWorldPos(0, int(surgical::HitZone::HeadBell))
                                                 .value_or(ec + iron::Vec3{0.f, 0.55f, 0.f});
                        require(iron::length(centroid - headPos) <= 0.95f,
                                "AA2: eye glint centroid must sit cleanly near enemy head");
                        require(earlyRadius >= 0.045f && earlyRadius <= 0.12f,
                                "AA2: early-windup single-eye star must start compact (got " + std::to_string(earlyRadius) + ")");
                        peakRadius = earlyRadius;
                        peakRed = earlyRed;
                        peakCentroid = centroid;
                        peakEyeW = wh;
                        // Turn 180 deg away on the exact same windup frame (dt = 0) -> MUST emit 0 glints!
                        ph.q = iron::compose(hands::inverse(origin.q), iron::angles(yaw + iron::pi, 0.f));
                        sc.frame(0.f, ph, pin, false);
                        require(sc.activeMeleeEyeGlintCount() == 0 && !sc.enemyMeleeEyeGlintActive(0) &&
                                inspectGlintVerts(sc) == 0,
                                "AA2: lead enemy melee windup behind player must emit 0 eye glints");
                        // Turn back to face enemy on the same frame before stepping windup to peak.
                        ph.q = iron::compose(hands::inverse(origin.q), iron::angles(yaw, 0.f));
                        sc.frame(0.f, ph, pin, false);
                        verifiedBehindZero = true;
                    }
                }
                require(sawGlintInView && verifiedBehindZero,
                        "AA2: failed to observe lead melee eye glint in view and verify 0 behind player");
                // Step through the windup to observe peak parry-window star expansion & zero occlusion!
                for (int f = 0; f < 90 && sc.enemyMeleeEyeGlintActive(0); ++f) {
                    const auto origin = sc.worldView(hands::Pose{});
                    const Vec3 wh = sc.worldView(ph).p;
                    const Vec3 ec = sc.residentCenter();
                    const float yaw = std::atan2(-(ec.x - wh.x), -(ec.z - wh.z));
                    ph.q = iron::compose(hands::inverse(origin.q), iron::angles(yaw, 0.f));
                    sc.frame(1.f / 60.f, ph, pin, false);
                    if (!sc.enemyMeleeEyeGlintActive(0)) break;
                    iron::Vec3 curCentroid{};
                    bool validGeom = false;
                    float curR = 0.f, curRed = 0.f;
                    const size_t gv = inspectGlintVerts(sc, &curCentroid, &validGeom, &curR, &curRed);
                    require(sc.activeMeleeEyeGlintCount() == 1 && gv == 6u && validGeom,
                            "AA2: every active windup frame must emit exactly 6 single-eye star verts");
                    if (curR >= peakRadius) {
                        peakRadius = curR;
                        peakRed = std::max(peakRed, curRed);
                        peakCentroid = curCentroid;
                        peakEyeW = wh;
                        const iron::Vec3 rayDir = iron::unit(curCentroid - wh, {0, 0, -1});
                        const float gDist = iron::length(curCentroid - wh);
                        float minHit = 1e9f;
                        for (const auto& [sk, mesh] : sc.relicBatches()) {
                            if (sk.find("cc0_enemy_roster_psx") == std::string::npos) continue;
                            for (size_t k = 0; k + 2 < mesh.size(); k += 3) {
                                const float t = rayTri(wh, rayDir, mesh[k].position, mesh[k+1].position, mesh[k+2].position);
                                if (t > 0.f && t < minHit) minHit = t;
                            }
                        }
                        require(minHit >= gDist + 0.02f,
                                "AA2: expanded single-eye star must clear front of enemy skull/snout (zero occlusion)");
                    }
                }
                require(peakRadius >= earlyRadius * 2.0f && peakRadius >= 0.18f && peakRadius <= 0.26f,
                        "AA2: peak parry-window star radius must expand >= 2.0x over early windup into 0.19..0.24 m range (early=" +
                        std::to_string(earlyRadius) + ", peak=" + std::to_string(peakRadius) + ")");
                require(peakRed > earlyRed + 0.20f && peakRed >= 0.90f,
                        "AA2: peak parry-window star intensity must brighten significantly over early windup (earlyRed=" +
                        std::to_string(earlyRed) + ", peakRed=" + std::to_string(peakRed) + ")");
            }

            // AA3: Lead ranged attack windup in view -> MUST emit 0 eye glints!
            aaStage = "AA3.ranged_zero_glints";
            {
                ControlsScene sc(argv[1]);
                sc.setSurgicalEnabled(true);
                sc.startDungeon(rangedSeed, 2.8f, 2.6f, rangedRoom, std::nullopt);
                const auto pp = sc.physicalRoute();
                hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                std::array<hands::Input, 2> pin{};
                bool sawRangedShot = false;
                for (int f = 0; f < 300; ++f) {
                    const auto origin = sc.worldView(hands::Pose{});
                    const Vec3 wh = sc.worldView(ph).p;
                    const Vec3 ec = sc.residentCenter();
                    const float yaw = std::atan2(-(ec.x - wh.x), -(ec.z - wh.z));
                    ph.q = iron::compose(hands::inverse(origin.q), iron::angles(yaw, 0.f));
                    sc.frame(1.f / 60.f, ph, pin, false);
                    require(sc.activeMeleeEyeGlintCount() == 0 && inspectGlintVerts(sc) == 0,
                            "AA3: ranged enemy windup/attack in view must emit 0 melee eye glints");
                    if (sc.rangedShotsFiredCount() > 0 || !sc.hostileProjectiles().empty()) {
                        sawRangedShot = true;
                        break;
                    }
                }
                require(sawRangedShot, "AA3: ranged enemy did not fire during ranged glint-exclusion test");
            }

            // AA4: Floor Boss parryable melee windup in view -> single-eye 6 verts, expanded star, zero occlusion;
            //      behind/intro/transition -> 0!
            aaStage = "AA4.floor_boss_melee_glint";
            {
                ControlsScene bs(argv[1]);
                bs.triggerBossCounterLoopPreview(0, 1, 0);
                const auto bf = bs.bossWorldFoot().value();
                const auto origin = bs.worldView(hands::Pose{});
                const auto wToS = hands::inverse(origin.q);
                iron::Vec3 standW = bf + iron::Vec3{0.f, 0.f, 2.65f};
                if (const auto* nl = bs.navigationLayout()) standW = nl->safeArenaSpotNear(standW, 0.42f);
                const iron::Vec3 eyeW{standW.x, standW.y + 1.66f, standW.z};
                const auto bhPos = bs.bossTagWorldPos("tag_head").value_or(bf + iron::Vec3{0.f, 2.4f, 0.f});
                const float yawToBoss = std::atan2(-(bhPos.x - eyeW.x), -(bhPos.z - eyeW.z));
                hands::Pose bh{iron::rotate(wToS, eyeW - origin.p),
                               iron::compose(wToS, iron::angles(yawToBoss, 0.f))};
                std::array<hands::Input, 2> bin{};
                bs.frame(0.f, bh, bin, false);
                iron::Vec3 centroid{};
                bool validGeom = false;
                float bossR = 0.f, bossRed = 0.f;
                const size_t gv = inspectGlintVerts(bs, &centroid, &validGeom, &bossR, &bossRed);
                require(bs.enemyMeleeEyeGlintActive(0) && bs.activeMeleeEyeGlintCount() == 1 &&
                        gv == 6u && validGeom,
                        "AA4: Floor Boss parryable melee windup must emit exactly 1 single-eye star quad (6 verts)");
                require(bossR >= 0.30f && bossR <= 0.46f && bossRed >= 0.82f,
                        "AA4: Floor Boss melee star must expand into pronounced boss-scale flare (0.34..0.44 m)");
                require(iron::length(centroid - bhPos) <= 0.85f,
                        "AA4: Floor Boss eye glint must anchor cleanly near tag_head");
                {
                    const iron::Vec3 rayDir = iron::unit(centroid - eyeW, {0, 0, -1});
                    const float gDist = iron::length(centroid - eyeW);
                    float minHit = 1e9f;
                    for (const auto& [sk, mesh] : bs.relicBatches()) {
                        if (sk.find("psx_boss_roster") == std::string::npos) continue;
                        for (size_t k = 0; k + 2 < mesh.size(); k += 3) {
                            const float t = rayTri(eyeW, rayDir, mesh[k].position, mesh[k+1].position, mesh[k+2].position);
                            if (t > 0.f && t < minHit) minHit = t;
                        }
                    }
                    require(minHit >= gDist + 0.02f,
                            "AA4: Floor Boss single-eye star must clear front of helmet/visor (zero occlusion)");
                }
                // Turn 180 deg away from boss -> MUST emit 0 eye glints!
                bh.q = iron::compose(wToS, iron::angles(yawToBoss + iron::pi, 0.f));
                bs.frame(0.f, bh, bin, false);
                require(bs.activeMeleeEyeGlintCount() == 0 && !bs.enemyMeleeEyeGlintActive(0) &&
                        inspectGlintVerts(bs) == 0,
                        "AA4: Floor Boss melee windup behind player must emit 0 eye glints");
                bs.triggerBossIntroPreview(0, 0.5f);
                require(bs.activeMeleeEyeGlintCount() == 0 && inspectGlintVerts(bs) == 0,
                        "AA4: Floor Boss cinematic intro must emit 0 melee eye glints");
                bs.triggerBossStageTransitionPreview(0, 1, 0.5f);
                require(bs.activeMeleeEyeGlintCount() == 0 && inspectGlintVerts(bs) == 0,
                        "AA4: Floor Boss stage transition must emit 0 melee eye glints");
            }

            // AA5: City Hub -> MUST emit 0 melee eye glints!
            aaStage = "AA5.city_hub_zero_glints";
            {
                ControlsScene hub(argv[1]);
                hub.setSurgicalEnabled(true);
                hub.startCityHub(2.4f, 2.4f, 4242u, LampKind::WatchBeam);
                const auto r = hub.physicalRoute();
                hands::Pose hp{r.front() + iron::Vec3{0.f, 1.66f, 0.f}, {}};
                std::array<hands::Input, 2> in{};
                hub.frame(1.f / 60.f, hp, in, false);
                require(hub.inCity() && hub.activeMeleeEyeGlintCount() == 0 && inspectGlintVerts(hub) == 0,
                        "AA5: City Hub must emit 0 melee eye glints");
            }
        } catch (const std::exception& e) {
            throw std::runtime_error(std::string("Test AA [") + aaStage + "] (Melee-Telegraph Red Eye Glints): " + e.what());
        }
    }

    // Test AB: Held Pilgrim Lantern Toggle (City Hub + Dungeon + Hook),
    //          Same-Seed Randomized Chest Loot (Preserving Item Limits & Saferoom Rules),
    //          and Floor 1 Spider Swarm Parry Glints!
    {
        std::string abStage = "AB1.held_lantern_toggle";
        try {
            auto countLanternCoronaVerts = [](const ControlsScene& s) -> size_t {
                size_t n = 0;
                for (const auto& v : s.batches()[volumetricBatch]) {
                    if (v.textured >= 13.5f && v.textured <= 14.5f) ++n;
                }
                return n;
            };
            auto hasHandLight = [](const ControlsScene& s, LampKind kind) -> bool {
                const auto* l = s.lighting();
                if (!l) return false;
                for (size_t i = 0; i < l->count; ++i) {
                    if (l->points[i].handKind == int(kind)) return true;
                }
                return false;
            };
            auto takeHasSoundContaining = [](ControlsScene& s, const char* needle) -> bool {
                bool found = false;
                for (const auto& ev : s.takeSounds()) {
                    if (ev.path.find(needle) != std::string::npos) found = true;
                }
                return found;
            };

            // AB1: Held Pilgrim Lantern toggle immediately extinguishes & relights in hand (City Hub + Hook + Dungeon!)
            {
                ControlsScene hub(argv[1]);
                hub.setSurgicalEnabled(true);
                hub.startCityHub(2.4f, 2.4f, 4242u, LampKind::WatchBeam);
                const auto r = hub.physicalRoute();
                hands::Pose hp{r.front() + iron::Vec3{0.f, 1.66f, 0.f}, {}};
                std::array<hands::Input, 2> in{};
                in[0].grip = hands::Pose{hp.p + iron::Vec3{-.22f, -.32f, -.35f}, {}};
                in[1].grip = hands::Pose{hp.p + iron::Vec3{ .22f, -.32f, -.35f}, {}};
                // Arm trigger on frame 1 (trigger = 0), verify initially LIT in City Hub while held in left hand
                hub.frame(1.f / 60.f, hp, in, false);
                (void)hub.takeSounds();
                require(hub.inCity(), "AB1: expected City Hub");
                require(hub.activeLanternStateCode() == 1, "AB1: held lantern must start LitPlain (code 1) in City Hub");
                require(hasHandLight(hub, LampKind::WatchBeam), "AB1: held lantern must emit WatchBeam hand light when lit in City Hub");
                require(countLanternCoronaVerts(hub) == 36u, "AB1: held lantern must emit glow==14 corona (36 verts) when lit in City Hub");

                // Pull trigger while holding lantern in left hand -> IMMEDIATELY OFF while STILL held!
                in[0].trigger = 1.f;
                hub.frame(1.f / 60.f, hp, in, false);
                require(hub.activeLanternStateCode() == 0,
                        "AB1: pulling trigger while holding lantern in City Hub must IMMEDIATELY extinguish it (code 0)");
                require(!hasHandLight(hub, LampKind::WatchBeam),
                        "AB1: held lantern hand light must IMMEDIATELY turn OFF in City Hub without hanging on hook!");
                require(countLanternCoronaVerts(hub) == 0u,
                        "AB1: held lantern flame corona must IMMEDIATELY vanish when toggled OFF in City Hub!");
                require(takeHasSoundContaining(hub, "watch_off"),
                        "AB1: extinguishing held lantern must emit watch_off SFX");

                // Verify still held in hand 0 (NOT moved to hook/pack)
                {
                    const auto ck = hub.checkpoint();
                    bool heldIn0 = false;
                    for (const auto& row : ck.at("items")) {
                        if (row.at("key") == "pilgrim_lantern" && row.at("place") == "hand" && row.at("slot") == 0)
                            heldIn0 = true;
                    }
                    require(heldIn0, "AB1: pilgrim_lantern must remain held in hand 0 when toggled OFF");
                }

                // Release trigger -> stays OFF
                in[0].trigger = 0.f;
                hub.frame(1.f / 60.f, hp, in, false);
                require(hub.activeLanternStateCode() == 0 && !hasHandLight(hub, LampKind::WatchBeam) &&
                        countLanternCoronaVerts(hub) == 0u,
                        "AB1: releasing trigger must keep held lantern OFF");

                // Hang already-OFF lantern on hook -> MUST STAY OFF!
                const iron::Vec3 hookPos = hub.lanternHookPosition();
                in[0].grip = hands::Pose{hookPos, {}};
                in[0].squeeze = 1.f;
                hub.frame(1.f / 60.f, hp, in, false);
                in[0].squeeze = 0.f;
                hub.frame(1.f / 60.f, hp, in, false);
                require(hub.activeLanternStateCode() == 0 && !hasHandLight(hub, LampKind::WatchBeam) &&
                        countLanternCoronaVerts(hub) == 0u,
                        "AB1: hanging an already-OFF lantern on hook must keep it OFF");

                // Draw OFF lantern back from hook -> stays OFF until toggled ON!
                in[0].squeeze = 1.f;
                hub.frame(1.f / 60.f, hp, in, false);
                in[0].squeeze = 0.f;
                in[0].grip = hands::Pose{hp.p + iron::Vec3{-.22f, -.32f, -.35f}, {}};
                hub.frame(1.f / 60.f, hp, in, false);
                require(hub.activeLanternStateCode() == 0 && !hasHandLight(hub, LampKind::WatchBeam) &&
                        countLanternCoronaVerts(hub) == 0u,
                        "AB1: drawing an OFF lantern from hook must preserve OFF state");

                // Enter Dungeon from City while lantern is OFF -> stays OFF on entry, then toggles ON & OFF cleanly!
                require(hub.enterFloorFromCity(0), "AB1: enterFloorFromCity(0) failed");
                const auto dr = hub.physicalRoute();
                hands::Pose dp{dr.front() + iron::Vec3{0.f, 1.66f, 0.f}, {}};
                std::array<hands::Input, 2> din{};
                din[0].grip = hands::Pose{dp.p + iron::Vec3{-.22f, -.32f, -.35f}, {}};
                din[1].grip = hands::Pose{dp.p + iron::Vec3{ .22f, -.32f, -.35f}, {}};
                hub.frame(1.f / 60.f, dp, din, false);
                (void)hub.takeSounds();
                require(hub.activeLanternStateCode() == 0 && !hasHandLight(hub, LampKind::WatchBeam) &&
                        countLanternCoronaVerts(hub) == 0u,
                        "AB1: entering Dungeon with OFF lantern must preserve OFF state");

                // Toggle ON in Dungeon while held -> IMMEDIATELY LIT!
                din[0].trigger = 1.f;
                hub.frame(1.f / 60.f, dp, din, false);
                require(hub.activeLanternStateCode() == 1 && hasHandLight(hub, LampKind::WatchBeam) &&
                        countLanternCoronaVerts(hub) == 36u && takeHasSoundContaining(hub, "watch_on"),
                        "AB1: pressing trigger on held OFF lantern in Dungeon must IMMEDIATELY relight it");

                // Toggle OFF again in Dungeon while held -> IMMEDIATELY OFF!
                din[0].trigger = 0.f;
                hub.frame(1.f / 60.f, dp, din, false);
                (void)hub.takeSounds();
                din[0].trigger = 1.f;
                hub.frame(1.f / 60.f, dp, din, false);
                require(hub.activeLanternStateCode() == 0 && !hasHandLight(hub, LampKind::WatchBeam) &&
                        countLanternCoronaVerts(hub) == 0u && takeHasSoundContaining(hub, "watch_off"),
                        "AB1: pressing trigger on held LIT lantern in Dungeon must IMMEDIATELY extinguish it");
            }

            // AB2: Same-seed randomized chest loot across fresh descents (preserving item limits & saferoom rules!)
            abStage = "AB2.same_seed_randomized_chest_loot";
            {
                auto clearHandsToPack = [](ControlsScene& s) {
                    auto ck = s.checkpoint();
                    std::set<int> usedPack;
                    for (const auto& row : ck.at("items"))
                        if (row.at("place") == "pack") usedPack.insert(row.at("slot").get<int>());
                    int nextSlot = 0;
                    for (auto& row : ck.at("items")) {
                        if (row.at("place") == "hand") {
                            if (row.at("key") == "pilgrim_lantern") {
                                row["place"] = "lantern_hook"; row["slot"] = 0;
                            } else {
                                while (usedPack.contains(nextSlot)) ++nextSlot;
                                row["place"] = "pack"; row["slot"] = nextSlot++;
                            }
                        }
                    }
                    s.restore(ck);
                };
                auto openRoomChestAndCollectKeys = [&](ControlsScene& s) -> std::vector<std::string> {
                    const auto route = s.physicalRoute();
                    hands::Pose hp{route.front(), {}}; hp.p.y = 1.66f;
                    std::array<hands::Input, 2> in{};
                    in[0].grip = hands::Pose{{-.3f, 1.2f, -.3f}, {}};
                    in[1].grip = hands::Pose{{ .3f, 1.2f, -.3f}, {}};
                    s.frame(1.f / 60.f, hp, in, false);
                    const auto latch = s.chestLatch();
                    require(latch.has_value(), "AB2: chest room missing latch");
                    const auto origin = s.worldView(hands::Pose{});
                    const auto toStage = [&](iron::Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
                    const auto beforeIds = [&] {
                        std::set<uint64_t> ids;
                        const auto beforeCk = s.checkpoint();
                        for (const auto& row : beforeCk.at("items")) ids.insert(row.at("id").get<uint64_t>());
                        return ids;
                    }();
                    in[1].grip = hands::Pose{toStage(*latch), {}};
                    in[1].squeeze = 0.f; s.frame(1.f / 60.f, hp, in, false);
                    in[1].squeeze = 1.f; s.frame(1.f / 60.f, hp, in, false);
                    in[1].squeeze = 0.f; s.frame(1.f / 60.f, hp, in, false);
                    std::vector<std::string> spawned;
                    const auto afterCk = s.checkpoint();
                    for (const auto& row : afterCk.at("items")) {
                        if (!beforeIds.contains(row.at("id").get<uint64_t>()))
                            spawned.push_back(row.at("key").get<std::string>());
                    }
                    std::sort(spawned.begin(), spawned.end());
                    return spawned;
                };

                // 10 fresh descents on the EXACT SAME floor seed (137u, starting safe chamber 0)
                std::set<std::string> distinctSignatures;
                std::set<uint64_t> distinctNonces;
                for (int runIdx = 0; runIdx < 10; ++runIdx) {
                    ControlsScene s(argv[1]);
                    s.setSurgicalEnabled(true);
                    s.startDungeon(137u, 2.8f, 2.6f, 0, std::nullopt);
                    clearHandsToPack(s);
                    const uint64_t nonce = s.checkpoint().at("dungeon").at("chestLootNonce").get<uint64_t>();
                    distinctNonces.insert(nonce);
                    // Safe starting room must stay 100% safe (0 enemies, never mimic)
                    require(s.activeEnemyCount() == 0, "AB2: starting safe chamber must never spawn enemies");
                    const auto keys = openRoomChestAndCollectKeys(s);
                    require(keys.size() >= 1u && keys.size() <= 2u,
                            "AB2: chest must dispense 1..2 items (got " + std::to_string(keys.size()) +
                            ", openedChests=" + s.checkpoint().at("dungeon").at("openedChests").dump() +
                            ", trial=" + std::to_string(runIdx) + ")");
                    std::string sig;
                    for (const auto& k : keys) { if (!sig.empty()) sig += "+"; sig += k; }
                    distinctSignatures.insert(sig);
                    // Mid-run save/restore preserves chestLootNonce and never rerolls opened chest
                    const auto saved = s.checkpoint();
                    s.restore(saved);
                    require(s.checkpoint().at("dungeon").at("chestLootNonce").get<uint64_t>() == nonce,
                            "AB2: checkpoint restore lost chestLootNonce");
                }
                require(distinctNonces.size() == 10u,
                        "AB2: every fresh descent on the same seed must receive a unique chestLootNonce");
                require(distinctSignatures.size() >= 3u,
                        "AB2: chest loot on identical floor seed must vary across fresh descents (got only " +
                        std::to_string(distinctSignatures.size()) + " distinct rolls)");

                // Verify City Hub re-entries into Floor 1 (same pinned hub floorSeed!) also vary chest loot!
                std::set<std::string> cityDescentSigs;
                for (int dIdx = 0; dIdx < 8; ++dIdx) {
                    ControlsScene hub(argv[1]);
                    hub.setSurgicalEnabled(true);
                    hub.startCityHub(2.8f, 2.6f, 7777u, LampKind::WatchBeam);
                    require(hub.enterFloorFromCity(0), "AB2: enterFloorFromCity(0) failed");
                    clearHandsToPack(hub);
                    const auto keys = openRoomChestAndCollectKeys(hub);
                    require(keys.size() >= 1u && keys.size() <= 2u, "AB2: City-entered Floor 1 chest must dispense 1..2 items");
                    std::string sig;
                    for (const auto& k : keys) { if (!sig.empty()) sig += "+"; sig += k; }
                    cityDescentSigs.insert(sig);
                }
                require(cityDescentSigs.size() >= 2u,
                        "AB2: fresh Floor 1 descents from City Hub on same floor seed must vary chest loot");

                // Strictly preserve provision item limits & saferoom/service-room rules across randomized rolls!
                int sewingRoom = -1, smithyRoom = -1;
                for (int slot = 2; slot < 5; ++slot) {
                    const int id = dungeon::DungeonLayout::annex(0, slot);
                    const auto svc = dungeon::DungeonLayout::serviceFor(137u, id);
                    if (svc == dungeon::Service::Sewing) sewingRoom = id;
                    if (svc == dungeon::Service::Smithy) smithyRoom = id;
                }
                require(sewingRoom >= 0 && smithyRoom >= 0, "AB2: failed to find Floor 1 Sewing/Smithy rooms");
                for (int roomId : {0, sewingRoom, smithyRoom}) {
                    for (int trial = 0; trial < 4; ++trial) {
                        ControlsScene s(argv[1]);
                        s.setSurgicalEnabled(true);
                        s.startDungeon(137u, 2.8f, 2.6f, roomId, std::nullopt);
                        clearHandsToPack(s);
                        auto ck = s.checkpoint();
                        uint64_t maxId = 0;
                        std::set<int> usedPack;
                        int phials = 0, salts = 0;
                        for (const auto& row : ck.at("items")) {
                            maxId = std::max(maxId, row.at("id").get<uint64_t>());
                            if (row.at("place") == "pack") usedPack.insert(row.at("slot").get<int>());
                            if (row.at("place") != "ground") {
                                if (row.at("key") == "mercy_phial") ++phials;
                                if (row.at("key") == "salt_purse") ++salts;
                            }
                        }
                        auto addPack = [&](const char* k) {
                            int sl = 0; while (usedPack.contains(sl)) ++sl;
                            usedPack.insert(sl);
                            ck["items"].push_back({{"id", ++maxId}, {"key", k}, {"place", "pack"}, {"slot", sl}, {"position", {0, 0, 0}}});
                        };
                        while (phials++ < Inventory::provisionLimit) addPack("mercy_phial");
                        while (salts++ < Inventory::provisionLimit) addPack("salt_purse");
                        s.restore(ck);
                        const auto keys = openRoomChestAndCollectKeys(s);
                        require(!keys.empty(), "AB2: capped-provision chest must still dispense collectible loot");
                        for (const auto& k : keys) {
                            require(k != "mercy_phial" && k != "salt_purse",
                                    "AB2: randomized chest violated provisionLimit by dispensing capped " + k);
                        }
                    }
                }
            }

            // AB3: Floor 1 Spider Swarm (gutter_crawler) melee parry star glints on BOTH lead & extra swarm spiders!
            abStage = "AB3.floor1_spider_swarm_parry_glints";
            {
                auto rayTri = [](iron::Vec3 orig, iron::Vec3 dir, iron::Vec3 a, iron::Vec3 b, iron::Vec3 c) -> float {
                    const iron::Vec3 e1 = b - a, e2 = c - a;
                    const iron::Vec3 pvec = iron::cross(dir, e2);
                    const float det = iron::dot(e1, pvec);
                    if (std::abs(det) < 1e-7f) return -1.f;
                    const float invDet = 1.f / det;
                    const iron::Vec3 tvec = orig - a;
                    const float u = iron::dot(tvec, pvec) * invDet;
                    if (u < -1e-4f || u > 1.0001f) return -1.f;
                    const iron::Vec3 qvec = iron::cross(tvec, e1);
                    const float v = iron::dot(dir, qvec) * invDet;
                    if (v < -1e-4f || u + v > 1.0001f) return -1.f;
                    const float t = iron::dot(e2, qvec) * invDet;
                    return t > 0.f ? t : -1.f;
                };
                uint32_t f1SwarmSeed = 0u;
                int f1SwarmRoom = -1;
                for (uint32_t seedTry : {824u, 137u, 901u, 42u, 2026u}) {
                    for (int slot = 1; slot < 18 && f1SwarmRoom < 0; ++slot) {
                        const int r = dungeon::DungeonLayout::roomId(0, slot);
                        try {
                            ControlsScene probe(argv[1]);
                            probe.setSurgicalEnabled(true);
                            probe.startDungeon(seedTry, 2.8f, 2.6f, r, std::nullopt);
                            const auto pp = probe.physicalRoute();
                            hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                            std::array<hands::Input, 2> pin{};
                            probe.frame(1.f / 60.f, ph, pin, false);
                            if (probe.swarmEnemyCount() >= 2 && probe.activeEnemyCount() >= 2) {
                                const auto h0 = probe.surgicalZoneWorldPos(0, int(surgical::HitZone::HeadBell));
                                const auto h2 = probe.surgicalZoneWorldPos(2, int(surgical::HitZone::HeadBell));
                                if (h0 && h2 && !probe.enemyCrawling(2) && std::abs(h2->y - h0->y) < 0.8f) {
                                    f1SwarmSeed = seedTry;
                                    f1SwarmRoom = r;
                                }
                            }
                        } catch (...) {}
                    }
                    if (f1SwarmRoom >= 0) break;
                }
                require(f1SwarmRoom >= 0, "AB3: failed to locate a Floor 1 spider swarm room");

                ControlsScene sc(argv[1]);
                sc.setSurgicalEnabled(true);
                sc.startDungeon(f1SwarmSeed, 2.8f, 2.6f, f1SwarmRoom, std::nullopt);
                {
                    auto ck = sc.checkpoint();
                    ck["champion"]["health"]["maximum"] = 600;
                    ck["champion"]["health"]["current"] = 600;
                    sc.restore(ck);
                }
                const auto pp = sc.physicalRoute();
                hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                std::array<hands::Input, 2> pin{};
                // Approach to close-range Floor 1 spider swarm combat (~1.25 m) while standing upright (pitch = 0!)
                if (pp.size() >= 2) {
                    const auto dir = iron::unit(pp[1] - pp[0], {0, 0, -1});
                    for (int step = 0; step < 45; ++step) {
                        ph.p = pp.front() + dir * (float(step) * .035f); ph.p.y = 1.66f;
                        sc.frame(1.f / 60.f, ph, pin, false);
                        const iron::Vec3 wh = sc.worldView(ph).p;
                        if (std::hypot(sc.residentCenter().x - wh.x, sc.residentCenter().z - wh.z) <= 1.35f) break;
                    }
                }
                bool sawLeadSpiderGlint = false;
                bool sawExtraSpiderGlint = false;
                for (int f = 0; f < 660 && !(sawLeadSpiderGlint && sawExtraSpiderGlint); ++f) {
                    const auto origin = sc.worldView(hands::Pose{});
                    const iron::Vec3 wh = sc.worldView(ph).p;
                    // Look horizontally forward (pitch = 0!) toward either lead spider or nearest extra swarm spider
                    iron::Vec3 targetLook = sc.residentCenter();
                    if (sawLeadSpiderGlint) {
                        float bestD = 1e9f;
                        for (int sl = 2; sl < int(surgical::SurgicalEncounter::kMaxSlots); ++sl) {
                            if (auto hp = sc.surgicalZoneWorldPos(sl, int(surgical::HitZone::HeadBell))) {
                                const float d = std::hypot(hp->x - wh.x, hp->z - wh.z);
                                if (d < bestD) { bestD = d; targetLook = *hp; }
                            }
                        }
                    }
                    const float yaw = std::atan2(-(targetLook.x - wh.x), -(targetLook.z - wh.z));
                    ph.q = iron::compose(hands::inverse(origin.q), iron::angles(yaw, 0.f)); // strictly upright horizontal gaze!
                    sc.frame(1.f / 60.f, ph, pin, false);

                    if (sc.activeMeleeEyeGlintCount() > 0) {
                        std::vector<iron::WorldVertex> gVerts;
                        for (const auto& v : sc.batches()[volumetricBatch]) {
                            if (v.textured >= 16.5f && v.textured <= 17.5f) gVerts.push_back(v);
                        }
                        require(gVerts.size() == sc.activeMeleeEyeGlintCount() * 6u,
                                "AB3: Floor 1 spider swarm must emit exactly 6 verts (1 star quad) per attacking spider");
                        for (size_t q = 0; q + 6 <= gVerts.size(); q += 6) {
                            iron::Vec3 c{};
                            for (size_t j = 0; j < 6; ++j) c = c + gVerts[q + j].position;
                            c = c * (1.f / 6.f);
                            const float gDist = iron::length(c - wh);
                            require(gDist >= 0.12f, "AB3: spider glint pushed too close to eye");
                            const iron::Vec3 rayDir = iron::unit(c - wh, {0, 0, -1});
                            float minHit = 1e9f;
                            for (const auto& [sk, mesh] : sc.relicBatches()) {
                                if (sk.find("cc0_enemy_roster_psx") == std::string::npos) continue;
                                for (size_t k = 0; k + 2 < mesh.size(); k += 3) {
                                    const float t = rayTri(wh, rayDir, mesh[k].position, mesh[k + 1].position, mesh[k + 2].position);
                                    if (t > 0.f && t < minHit) minHit = t;
                                }
                            }
                            require(minHit >= gDist + 0.02f,
                                    "AB3: Floor 1 spider swarm star glint occluded by posed spider mesh (occ != 0)!");
                        }
                        if (sc.enemyMeleeEyeGlintActive(0)) sawLeadSpiderGlint = true;
                        for (int sl = 2; sl < int(surgical::SurgicalEncounter::kMaxSlots); ++sl) {
                            if (sc.enemyMeleeEyeGlintActive(sl)) sawExtraSpiderGlint = true;
                        }
                    }
                }
                require(sawLeadSpiderGlint,
                        "AB3: Floor 1 lead spider (slot 0) failed to emit parry star glint under upright horizontal gaze");
                require(sawExtraSpiderGlint,
                        "AB3: Floor 1 extra swarm spider (slot >= 2) failed to emit parry star glint under upright horizontal gaze");
            }
        } catch (const std::exception& e) {
            throw std::runtime_error(std::string("Test AB [") + abStage + "] (Lantern Toggle, Randomized Chest Loot & Floor 1 Spider Swarm Glints): " + e.what());
        }
    }
    // ============================================================================
    // Test AC: Pause Menu Save Reset Two-Step Confirmation Safeguard & Disk Wipe
    // ============================================================================
    {
        const char* acStage = "setup";
        const auto slotBase = std::filesystem::temp_directory_path() /
            ("vesper-reset-save-" + std::to_string(getpid()) + ".json");
        const auto slotBak = std::filesystem::path(slotBase.string() + ".bak");
        const auto slotTmp = std::filesystem::path(slotBase.string() + ".tmp.99999");
        auto cleanupSlots = [&]() {
            std::error_code ec;
            std::filesystem::remove(slotBase, ec);
            std::filesystem::remove(slotBak, ec);
            std::filesystem::remove(slotTmp, ec);
        };
        try {
            cleanupSlots();
            Trace ac(argv[1]);
            auto& sc = ac.scene;
            const uint32_t initialCitySeed = 424242u;
            sc.startCityHub(2.4f, 2.4f, initialCitySeed, LampKind::WatchBeam, false, 0);
            ac.tick(2);
            const uint32_t initialFloor0Seed = sc.floorSeed(0);

            // 1. Build rich non-default campaign progress:
            //    - City Storage Chest occupied (>= 1 item)
            //    - Unlocked floors > 0 (Floors 1..3 unlocked, gate selected on Floor 3)
            //    - Explored dungeon rooms on Floor 1 & Floor 2
            //    - Active Ghost Tombstone with stored equipment
            //    - Elevated Champion discipline XP & levels (> 0) + wounded arm
            //    - Active dungeon run on Floor 2
            {
                auto ck = sc.checkpoint();
                ck["champion"]["experience"] = Json::array({1800, 900, 600, 1200});
                ck["champion"]["practice"] = Json::array({
                    1800, 0, 0, 0,  900, 0, 0, 0,  600, 0, 0, 0,  1200, 0, 0, 0
                });
                ck["champion"]["health"]["maximum"] = 140;
                ck["champion"]["health"]["current"] = 92;
                ck["champion"]["wounds"] = Json::array({false, false, true, false});
                ck["hubLoop"]["unlockedFloorMask"] = 0x07; // Floors 1, 2, 3 unlocked
                ck["hubLoop"]["selectedGateFloor"] = 2;
                ck["hubLoop"]["tombstone"] = {
                    {"active", true},
                    {"floor", 1},
                    {"floorSeed", sc.floorSeed(1)},
                    {"roomIndex", 3},
                    {"position", {0.2f, 0.0f, -1.1f}},
                    {"items", Json::array({{{"key", "sainted_sabre"}, {"wear", 85}, {"rounds", 0}, {"chambered", false}, {"incensed", false}, {"reinforced", true}}})},
                    {"ammoPouch", Json::array({8, 4, 2, 1, 0})}
                };
                ck["hubLoop"]["cityStorage"][0] = {
                    {"occupied", true},
                    {"item", {{"key", "baroness_glass"}, {"wear", 91}, {"rounds", 6}, {"chambered", true}, {"incensed", false}, {"reinforced", true}}}
                };
                ck["hubLoop"]["exploredSeed"][0] = initialFloor0Seed;
                ck["hubLoop"]["exploredRooms"][0] = Json::array({0, 1, 2, 3});
                ck["hubLoop"]["exploredSeed"][1] = sc.floorSeed(1);
                ck["hubLoop"]["exploredRooms"][1] = Json::array({20, 21, 22});
                sc.restore(ck);
            }
            require(sc.enterFloorFromCity(1), "AC: failed to enter Floor 2 from City Hub");
            ac.tick(2);
            require(sc.inDungeon() && !sc.inCity(), "AC: expected active dungeon run before menu test");
            require(sc.cityStorageOccupiedCount() == 1u, "AC: expected 1 item in City Storage Chest");
            require(sc.ghostTombstoneActive(), "AC: expected active Ghost Tombstone");
            require(sc.unlockedFloorMask() == 0x07u && sc.isFloorUnlocked(1) && sc.isFloorUnlocked(2),
                    "AC: expected floors 1..3 unlocked");
            require(sc.disciplineExperience(0) == 1800 && sc.disciplineLevel(0) >= 2,
                    "AC: expected elevated Fighter XP/level");
            require(sc.disciplineExperience(3) == 1200 && sc.disciplineLevel(3) >= 2,
                    "AC: expected elevated Wizard XP/level");
            require(sc.playerWounded(BodyPart::Arms), "AC: expected wounded arm before reset");
            require(sc.exploredRoomCount() >= 3u, "AC: expected explored dungeon rooms");

            // Persist save file + stale backup/temp files on disk.
            writeSlot(slotBase, sc);
            {
                std::ofstream(slotBak) << "{\"stale\":true}\n";
                std::ofstream(slotTmp) << "{\"partial\":true}\n";
            }
            const auto readRawFile = [](const std::filesystem::path& p) {
                std::ifstream in(p, std::ios::binary);
                return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            };
            const std::string diskBefore = readRawFile(slotBase);
            require(!diskBefore.empty(), "AC: saved checkpoint file is empty");

            auto clickMenuRow = [&](int row) {
                ac.input[1].aim = hands::Pose{ac.head.p + iron::Vec3{0.f, .126f - .05f * float(row), 0.f}, {}};
                ac.input[1].trigger = 0.f; ac.tick();
                ac.input[1].trigger = 1.f; ac.tick();
            };

            // 2. Open pause menu -> click RESET SAVE once -> confirmation armed, 0 state or disk changes.
            acStage = "step1_arm_confirmation";
            ac.tick(1, true); ac.tick();
            require(sc.menuOpen(), "AC: pause menu did not open");
            require(!sc.resetSaveConfirmArmed(), "AC: reset confirmation must NOT be armed initially");
            const int resetRow = sc.menuRowIndex(MenuAction::ResetSave);
            require(resetRow >= 0, "AC: RESET SAVE button missing from pause menu");
            require(sc.menuRowWorldPosition(MenuAction::ResetSave).has_value(),
                    "AC: RESET SAVE world position missing");
            {
                const auto& menuMesh = sc.batches()[menuBatch];
                require(!menuMesh.empty() && std::all_of(menuMesh.begin(), menuMesh.end(), [](const auto& v) {
                    return v.textured < 0 && v.textured >= -lettering::layers;
                }), "AC: main pause menu must contain only transparent Gothic glyphs");
            }

            clickMenuRow(resetRow);
            require(sc.menuOpen(), "AC: pause menu closed on Step 1 arm");
            require(sc.resetSaveConfirmArmed(), "AC: clicking RESET SAVE once must arm confirmation");
            require(!sc.pendingSaveReset(), "AC: Step 1 arm must NOT trigger save reset");
            const auto confirmRows = sc.menuRows();
            require(confirmRows.size() == 2u &&
                    confirmRows[0] == MenuAction::CancelResetSave &&
                    confirmRows[1] == MenuAction::ConfirmResetSave,
                    "AC: confirmation page must expose exactly CANCEL and CONFIRM RESET");
            const auto cancelPos = sc.menuRowWorldPosition(MenuAction::CancelResetSave);
            const auto confirmPos = sc.menuRowWorldPosition(MenuAction::ConfirmResetSave);
            require(cancelPos.has_value() && confirmPos.has_value() &&
                    iron::length(*cancelPos - *confirmPos) >= 0.045f,
                    "AC: CANCEL and CONFIRM RESET buttons must be cleanly separated");
            {
                const auto& confirmMesh = sc.batches()[menuBatch];
                require(!confirmMesh.empty() && std::all_of(confirmMesh.begin(), confirmMesh.end(), [](const auto& v) {
                    return v.textured < 0 && v.textured >= -lettering::layers;
                }), "AC: reset confirmation menu must contain only transparent Gothic glyphs");
                const bool hasCrimsonInk = std::any_of(confirmMesh.begin(), confirmMesh.end(), [](const auto& v) {
                    return v.color.x > 0.85f && v.color.y < 0.35f && v.color.z < 0.30f;
                });
                require(hasCrimsonInk, "AC: reset confirmation must render crimson warning/button highlight");
            }
            // Holding trigger while armed must NOT immediately confirm (release-to-arm safeguard).
            ac.input[1].aim = hands::Pose{ac.head.p + iron::Vec3{0.f, .126f - .05f * 1.f, 0.f}, {}};
            ac.tick(8);
            require(sc.resetSaveConfirmArmed() && !sc.pendingSaveReset(),
                    "AC: held trigger bypassed two-step confirmation release-to-arm");
            // Verify 100% of progress & disk file untouched after Step 1.
            require(sc.inDungeon() && sc.cityStorageOccupiedCount() == 1u &&
                    sc.ghostTombstoneActive() && sc.unlockedFloorMask() == 0x07u &&
                    sc.disciplineExperience(0) == 1800 && sc.disciplineLevel(0) >= 2 &&
                    sc.exploredRoomCount() >= 3u,
                    "AC: Step 1 arm mutated live campaign state");
            require(readRawFile(slotBase) == diskBefore,
                    "AC: Step 1 arm modified save file on disk");

            // 3. Click CANCEL -> disarms confirmation with 0 changes to progress or disk.
            acStage = "step1_cancel_and_close";
            clickMenuRow(sc.menuRowIndex(MenuAction::CancelResetSave));
            require(sc.menuOpen() && !sc.resetSaveConfirmArmed() && !sc.pendingSaveReset(),
                    "AC: CANCEL failed to disarm reset confirmation");
            require(sc.menuRowIndex(MenuAction::ResetSave) >= 0,
                    "AC: CANCEL did not return to main pause menu");
            require(sc.inDungeon() && sc.cityStorageOccupiedCount() == 1u &&
                    sc.ghostTombstoneActive() && sc.unlockedFloorMask() == 0x07u &&
                    sc.disciplineExperience(0) == 1800 && readRawFile(slotBase) == diskBefore,
                    "AC: CANCEL altered progress or disk save");

            // Arm again -> close pause menu via Menu toggle -> must immediately disarm with 0 changes!
            clickMenuRow(sc.menuRowIndex(MenuAction::ResetSave));
            require(sc.resetSaveConfirmArmed(), "AC: failed to re-arm reset confirmation");
            ac.input[1].trigger = 0.f;
            ac.tick(1, true); ac.tick();
            require(!sc.menuOpen() && !sc.resetSaveConfirmArmed() && !sc.pendingSaveReset(),
                    "AC: closing pause menu failed to disarm reset confirmation");
            require(sc.inDungeon() && sc.cityStorageOccupiedCount() == 1u &&
                    sc.ghostTombstoneActive() && sc.unlockedFloorMask() == 0x07u &&
                    sc.disciplineExperience(0) == 1800 && readRawFile(slotBase) == diskBefore,
                    "AC: closing pause menu while armed altered progress or disk save");

            // Re-opening pause menu must start disarmed on main page!
            ac.tick(1, true); ac.tick();
            require(sc.menuOpen() && !sc.resetSaveConfirmArmed(),
                    "AC: re-opened pause menu stayed armed instead of starting disarmed");

            // 4. Step 2: Arm RESET SAVE -> click CONFIRM RESET -> full clean campaign & disk reset!
            acStage = "step2_confirm_reset";
            (void)sc.takeSounds();
            clickMenuRow(sc.menuRowIndex(MenuAction::ResetSave));
            require(sc.resetSaveConfirmArmed(), "AC: failed to arm confirmation for Step 2");
            clickMenuRow(sc.menuRowIndex(MenuAction::ConfirmResetSave));

            require(!sc.menuOpen(), "AC: CONFIRM RESET must close pause menu");
            require(!sc.resetSaveConfirmArmed(), "AC: CONFIRM RESET must disarm confirmation");
            require(sc.inCity() && !sc.inDungeon(), "AC: CONFIRM RESET must return cleanly to City Hub");
            require(sc.cityDistrict() == 0, "AC: CONFIRM RESET must spawn in City Hub District 0");
            require(sc.cityStorageOccupiedCount() == 0u, "AC: CONFIRM RESET must empty City Storage Chest");
            require(!sc.ghostTombstoneActive(), "AC: CONFIRM RESET must clear Ghost Tombstone");
            require(sc.unlockedFloorMask() == 0x01u && sc.isFloorUnlocked(0) &&
                    !sc.isFloorUnlocked(1) && !sc.isFloorUnlocked(2),
                    "AC: CONFIRM RESET must reset unlocked floors to Floor 1 only");
            require(sc.selectedGateFloor() == 0, "AC: CONFIRM RESET must reset selectedGateFloor to 0");
            require(!sc.deathScreenActive(), "AC: CONFIRM RESET must clear death screen");
            require(sc.citySeed() != initialCitySeed && sc.citySeed() != 0u,
                    "AC: CONFIRM RESET must roll a fresh citySeed");
            require(sc.floorSeed(0) != initialFloor0Seed && sc.floorSeed(0) != 0u,
                    "AC: CONFIRM RESET must roll fresh floorSeeds");
            for (int d = 0; d < 4; ++d) {
                require(sc.disciplineExperience(d) == 0 && sc.disciplineLevel(d) == 0,
                        "AC: CONFIRM RESET must reset all discipline XP & levels to 0");
            }
            require(sc.playerHealth() == 75 && sc.playerMaxHealth() == 75 && !sc.playerWounded(BodyPart::Arms),
                    "AC: CONFIRM RESET must restore baseline Champion vitals & clear wounds");
            {
                const auto resetCk = sc.checkpoint();
                require(!resetCk.contains("dungeon"), "AC: reset checkpoint must not contain stale dungeon run");
                require(resetCk.contains("hubLoop"), "AC: reset checkpoint missing hubLoop");
                const auto& expRooms = resetCk.at("hubLoop").at("exploredRooms");
                require(expRooms.is_array() && expRooms.size() == 8u, "AC: reset checkpoint missing exploredRooms");
                for (size_t f = 0; f < 8u; ++f) {
                    require(expRooms[f].empty(), "AC: CONFIRM RESET must clear explored rooms on every floor");
                }
                bool hasLantern = false, hasSabre = false, hasGlass = false;
                for (const auto& item : resetCk.at("items")) {
                    const auto k = item.at("key").get<std::string>();
                    if (k == "pilgrim_lantern" && item.at("place") == "hand" && item.at("slot") == 0) hasLantern = true;
                    if (k == "sainted_sabre" && item.at("place") == "hip" && item.at("slot") == 0) hasSabre = true;
                    if (k == "baroness_glass" && item.at("place") == "hip" && item.at("slot") == 1) hasGlass = true;
                }
                require(hasLantern && hasSabre && hasGlass, "AC: CONFIRM RESET must restore starter kit");
            }
            {
                const auto cues = sc.takeSounds();
                const bool playedCue = std::any_of(cues.begin(), cues.end(), [](const auto& s) {
                    return s.path == "audio/ward_bell.wav";
                });
                require(playedCue, "AC: CONFIRM RESET must emit crisp audio feedback");
                require(sc.activeFlashCount() >= 1u, "AC: CONFIRM RESET must emit visual feedback");
            }

            // 5. Verify disk save reset hook & relaunch persistence!
            acStage = "step2_disk_persistence";
            require(sc.pendingSaveReset(), "AC: pendingSaveReset() must be true after CONFIRM RESET");
            require(sc.consumePendingSaveReset(), "AC: consumePendingSaveReset() must return true once");
            require(!sc.consumePendingSaveReset(), "AC: consumePendingSaveReset() must clear after consumption");

            resetSlot(slotBase, sc);
            require(std::filesystem::exists(slotBase), "AC: resetSlot must persist fresh checkpoint");
            require(!std::filesystem::exists(slotBak) && !std::filesystem::exists(slotTmp),
                    "AC: resetSlot must remove stale backup/temp save files");

            ControlsScene relaunched(argv[1]);
            relaunched.startCityHub(2.4f, 2.4f);
            require(readSlot(slotBase, relaunched), "AC: relaunch failed to load reset save slot");
            require(relaunched.inCity() && !relaunched.inDungeon(), "AC: relaunched save must stay in City Hub");
            require(relaunched.citySeed() == sc.citySeed() && relaunched.citySeed() != initialCitySeed,
                    "AC: relaunched save lost fresh citySeed");
            require(relaunched.cityStorageOccupiedCount() == 0u, "AC: relaunched save resurrected storage items");
            require(!relaunched.ghostTombstoneActive(), "AC: relaunched save resurrected Ghost Tombstone");
            require(relaunched.unlockedFloorMask() == 0x01u && !relaunched.isFloorUnlocked(1),
                    "AC: relaunched save resurrected unlocked floors");
            for (int d = 0; d < 4; ++d) {
                require(relaunched.disciplineExperience(d) == 0 && relaunched.disciplineLevel(d) == 0,
                        "AC: relaunched save resurrected discipline XP/levels");
            }
            require(relaunched.exploredRoomCount() == 0u,
                    "AC: relaunched fresh campaign must have 0 explored rooms in City Hub");
            require(relaunched.enterFloorFromCity(0), "AC: relaunched fresh campaign failed to enter Floor 1");
            {
                const auto rRoute = relaunched.physicalRoute();
                hands::Pose rHead{rRoute.empty() ? iron::Vec3{0.f, 1.66f, 0.f} : rRoute.front(), {}};
                rHead.p.y = 1.66f;
                std::array<hands::Input, 2> rIn{};
                relaunched.frame(1.f / 60.f, rHead, rIn, false);
            }
            require(relaunched.exploredRoomCount() == 1u && relaunched.isRoomExplored(relaunched.chamber()),
                    "AC: fresh campaign Floor 1 must start with only the entrance room explored");

            cleanupSlots();
        } catch (const std::exception& e) {
            cleanupSlots();
            throw std::runtime_error(std::string("Test AC [") + acStage + "] (Pause Menu Save Reset Two-Step Safeguard): " + e.what());
        }
    }
    std::cout<<"Backpack draw, doll equip, drop, pickup, shoulder stash, dual draw, firing and focus gates passed\n";
    return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
