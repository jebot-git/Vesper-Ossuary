#include "avatar.hpp"
#include <iostream>

namespace {
using namespace vesper;
using iron::Vec3;
void require(bool value,const char* why){
    if(!value)throw std::runtime_error(why);
}
size_t flesh(const Avatar& a){
    return std::count_if(a.mesh().begin(),a.mesh().begin()+a.bareVertexCount(),[](const auto& v){
        return v.v>=255.5f/512 && v.v<=259.5f/512;
    });
}
float minimumY(const iron::WorldMesh& mesh){
    float result=100;
    for(const auto& v:mesh){
        require(hands::usablePosition(v.position),"invalid wound geometry");
        result=std::min(result,v.position.y);
    }
    return result;
}
}

int main(int argc,char** argv) try {
    if(argc!=2)return 2;
    Balance balance(argv[1]); Adventurer hero(balance);
    Avatar avatar(argv[1]);
    hero.wear(BodyPart::Arms,"gilded_scarab");
    std::array<hands::Input,2> inputs;
    for(int h=0;h<2;++h)inputs[h].grip=hands::Pose{{h?.22f:-.22f,1.3f,-.32f},{}};
    auto tick=[&](float dt=.05f){avatar.update(hero,inputs,{0,1.66f,0},0,dt,.2f);};
    tick();
    require(length(avatar.skinCondition())==0,"Well fed rested champion has distress cues");
    hero.champion.stamina.current=1;tick();
    const auto exhausted=avatar.skinCondition();tick(.14f);
    require(exhausted.x>.3f && exhausted.y==0 && exhausted.z==0 &&
            std::abs(avatar.skinCondition().x-exhausted.x)>.01f,"Vascular fatigue pulse missing");
    hero.champion.stamina.current=hero.champion.stamina.maximum;
    hero.champion.food=-512;tick();
    require(avatar.skinCondition().y==1 && avatar.skinCondition().z==0,"Hunger is not independent of thirst");
    hero.champion.food=1500;hero.champion.water=-512;tick();
    require(avatar.skinCondition().z==1 && avatar.skinCondition().y==0,"Dry skin cue missing");
    hero.champion.water=1500;tick();
    const auto healthy=avatar.mesh().size();
    require(avatar.injuryStage()==injury::Stage::Whole && !flesh(avatar),"Healthy arm has exposed tissue");
    hero.champion.takeHit(BodyPart::Arms,DamageType::Physical,10,0);
    tick();
    const auto initial=flesh(avatar);
    require(avatar.injuryStage()==injury::Stage::Split && initial>0,"Site wound must open skin and sleeve");
    hero.champion.heal(BodyPart::Arms,10);tick();
    require(avatar.injuryStage()==injury::Stage::Whole && healthy==avatar.mesh().size(),"Mended arm failed to close");
    hero.champion.takeHit(BodyPart::Body,DamageType::Physical,60,0);tick();
    require(avatar.injuryStage()==injury::Stage::Avulsed && flesh(avatar)>initial,"Critical injury lacks secondary tissue");
    hero.champion.takeHit(BodyPart::Arms,DamageType::Physical,30,0);tick();
    require(avatar.injuryStage()==injury::Stage::Dead,"Fatal capture missing");
    for(auto& input:inputs)input.grip.reset();
    for(int i=0;i<65;++i)tick();
    const auto settled=avatar.mesh();
    require(avatar.bareVertexCount()>0 && avatar.bareVertexCount()<settled.size(),"Lost tracking erased the detached hand or gauntlet");
    require(std::abs(minimumY(settled)-.202f)<.002f,"Severed hand did not land on supplied dungeon floor");
    tick();
    require(settled.size()==avatar.mesh().size(),"Remains grew while resting");
    for(size_t i=0;i<settled.size();++i)
        require(length(settled[i].position-avatar.mesh()[i].position)<.00001f,"Settled hand moved");
    avatar.resetInjuryMotion();tick();
    require(avatar.mesh().empty(),"Old coordinate frame retained detached mesh");
    std::cout<<"Champion local wounds, healing, critical injury and armoured death passed\n";
    return 0;
} catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
