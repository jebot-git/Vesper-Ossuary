#include "controls_scene.hpp"
#include "dungeon_layout.hpp"
#include <iostream>

using namespace vesper;
using namespace vesper::vr;

namespace {
void require(bool value,const char* message){
    if(!value)throw std::runtime_error(message);
}
void exercise(const char* root){
    ControlsScene scene(root);
    scene.setRhythmEnabled(true);
    constexpr int room=19;
    scene.startDungeon(824,2.8f,2.6f,room,std::nullopt);
    const auto path=scene.physicalRoute();
    hands::Pose head{path.front(),{}};
    head.p.y=1.66f;
    std::array<hands::Input,2> inputs{};
    const auto offset=iron::Vec3{.12f,-.42f,-.12f};
    auto tick=[&]{
        inputs[1].grip->p=head.p+offset;
        scene.frame(1.f/60,head,inputs,false);
    };
    inputs[1].grip=hands::Pose{};
    auto kit=scene.checkpoint();
    for(auto& item:kit["items"])if(item["key"]=="baroness_glass"){
        item["place"]="hand";item["slot"]=1;
    }
    scene.restore(kit);
    tick();
    const auto& relics=scene.relicBatches();
    size_t relicCorners=0;
    for(const auto& [skin,mesh]:relics){
        if(skin.starts_with("prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic/skins/"))relicCorners+=mesh.size();
    }
    require(relicCorners>0,"rhythm default did not draw the equipped relic pistol");
    scene.setRhythmEnabled(false);tick();
    size_t classicCorners=0;
    for(const auto& [skin,mesh]:scene.relicBatches())if(skin.starts_with("prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic/skins/"))classicCorners+=mesh.size();
    require(classicCorners==0,"classic mode still drew relic geometry");
    scene.setRhythmEnabled(true);tick();
    size_t resumedCorners=0;
    for(const auto& [skin,mesh]:scene.relicBatches())if(skin.starts_with("prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic/skins/"))resumedCorners+=mesh.size();
    require(resumedCorners>0,"re-enabling rhythm failed to restore relic geometry");
    auto approach=[&]{
        const auto axis=iron::unit(path[1]-path[0]);
        for(int i=0;i<150 && !scene.rhythmCombatActive();++i){
            if(i>3)head.p=head.p+axis*.006f;
            tick();
        }
        require(scene.rhythmCombatActive(),"approach failed to enter rhythm encounter");
    };
    approach();
    require(scene.rhythmFlankCenters().size()==2 && scene.residentPresent(),"missing living trio");
    auto& layout=*scene.navigationLayout();
    const auto entry=layout.world(head);
    const auto initial=scene.worldView(head);
    float displacement=0;
    const rhythm::Score score(root);
    bool flankImpact=false;
    scene.takeSounds();
    for(int frame=0;frame<150;++frame){
        tick();
        for(const auto& sound:scene.takeSounds()){
            if(!sound.path.starts_with("prototypes/sfx_redesign/enemies_and_horror/wav/study") ||
               !sound.path.ends_with("_attack.wav"))continue;
            for(const auto& center:scene.rhythmFlankCenters())
                if(iron::length(sound.position-center)<1.5f) {
                    const auto time=scene.rhythmPlayback().position;
                    const auto& beats=score.tracks.front().beats;
                    flankImpact=flankImpact||std::any_of(beats.begin(),beats.end(),[&](double beat){return time>=beat && time-beat<=1./60+.0001;});
                }
        }
        displacement=std::max(displacement,iron::length(scene.worldView(head).p-initial.p));
    }
    require(scene.rhythmCombatActive() && displacement>.25f,"stationary player did not travel in combat");
    require(flankImpact,"no beat-aligned enemy sound near a flank");
    // Walk a little on the real floor while the virtual fight is running.
    // The return must recover the suspended world station under the moved head.
    const auto towardCenter=iron::unit(iron::Vec3{-head.p.x,0,-head.p.z});
    for(int i=0;i<12;++i){head.p=head.p+towardCenter*.01f;tick();}
    inputs[0].yDown=true;tick();inputs[0].yDown=false;tick();
    require(!scene.rhythmCombatActive() && iron::length(entry.p-scene.worldView(head).p)<.002f,
            "retreat failed to restore exploration position");
    const auto before=scene.worldView(head);
    head.p=head.p+iron::unit(path[1]-path[0])*.04f;tick();
    require(!scene.rhythmCombatActive() && iron::length(before.p-scene.worldView(head).p)>.005f,
            "playspace walking did not resume after retreat");

    // Resume with a single wounded flanker, then kill it with the tracked pistol.
    auto saved=scene.checkpoint();
    scene.restore(saved);tick();
    require(!scene.rhythmCombatActive() && scene.checkpoint()["dungeon"].value("retreated",false),
            "loading a retreat checkpoint immediately reengaged the group");
    auto& d=saved["dungeon"];
    d.erase("retreated");
    d["cleared"]=Json::array({room});d["wounds"]=Json::array();
    d["rhythmFlanks"]=Json::array({Json::array({room,Json::array({0,1})})});
    scene.restore(saved);head.p=path.front();head.p.y=1.66f;
    approach();
    require(scene.rhythmFlankCenters().size()==1,"surviving flanker lost on restore");
    const auto returnPoint=scene.navigationLayout()->world(head).p;
    for(int f=0;f<120 && scene.rhythmCombatActive();++f){
        const auto destinations=scene.rhythmFlankCenters();
        if(!destinations.empty()){
            const auto eye=scene.worldView(head);
            const auto ray=destinations.front()-hands::apply(eye,offset);
            const auto aim=hands::align({0,0,-1},iron::unit(ray));
            const auto sight=hands::align({0,0,-1},iron::unit(ray-iron::rotate(aim,{0,.139f,0})));
            inputs[1].grip->q=iron::compose(hands::inverse(eye.q),sight);
        }
        inputs[1].trigger=f==12;
        tick();
    }
    require(scene.rhythmFlankCenters().empty(),"pistol did not finish the surviving flanker");
    require(!scene.rhythmCombatActive() && iron::length(returnPoint-scene.worldView(head).p)<.002f,
            "last kill failed to restore exploration position");
}
void opticalRetreat(const char* root){
    ControlsScene scene(root);
    scene.setRhythmEnabled(true);
    constexpr int room=19;
    scene.startDungeon(824,1.f,2.f,room,std::nullopt);
    const auto path=scene.physicalRoute();
    hands::Pose head{path.front(),{}};head.p.y=1.52f;
    std::array<hands::Input,2> input{};
    const auto axis=iron::unit(path[1]-path[0]);
    for(int i=0;i<130 && !scene.rhythmCombatActive();++i){
        scene.frame(1.f/60,head,input,false);
        if(!scene.rhythmCombatActive())head.p=head.p+axis*.006f;
    }
    require(scene.rhythmCombatActive(),"compact encounter failed to engage");
    const auto entry=scene.navigationLayout()->world(head);
    const auto inward=iron::unit(iron::Vec3{-head.p.x,0,-head.p.z});
    for(int i=0;i<16;++i){head.p=head.p+inward*.009f;scene.frame(1.f/60,head,input,false);}
    for(int joint:{hands::ThumbTip,hands::RingTip}){
        auto& sample=input[0].optical[joint];sample.positionValid=true;
        sample.pose.p=head.p+iron::Vec3{-.18f,-.32f,-.23f};
    }
    scene.frame(1.f/60,head,input,false);
    require(!scene.rhythmCombatActive() && scene.chamber()==room &&
            iron::length(scene.worldView(head).p-entry.p)<.002f,"ring pinch failed to recover compact entry station");
    head.p=head.p+axis*.025f;scene.frame(1.f/60,head,input,false);
    require(iron::length(scene.worldView(head).p-entry.p)>.004f,"compact room walking failed after reanchor");
}
}
int main(int argc,char** argv)try{
    if(argc!=2)throw std::runtime_error("Usage: check_rhythm_scene ROOT");
    exercise(argv[1]);opticalRetreat(argv[1]);
    std::cout<<"Group combat, stationary travel, retreat, restored flank and final kill passed\n";
    return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
