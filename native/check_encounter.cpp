#include "tracked_avatar.hpp"
#include <iostream>

namespace {
using namespace vesper;
void need(bool test,const char* message) {
    if (!test) throw std::runtime_error(message);
}
void checkEquipment(const std::filesystem::path& root,const Balance& b) {
    Adventurer p(b);
    Avatar avatar(root);
    std::array<hands::Input,2> input{};
    const iron::Vec3 eye{0,1.66f,0};
    input[0].grip=hands::Pose{{-.2f,1.35f,-.37f},{}};
    input[1].grip=hands::Pose{{.2f,1.32f,-.36f},{}};
    avatar.update(p,input,eye,0);
    auto bare=avatar.mesh();
    need(bare.size()==avatar.bareVertexCount() && bare.size()>300,"bare arm triangles");
    auto catalogue=Json::parse(std::ifstream(root/"armour/catalog.json"));
    for (const auto& [id,set]:catalogue.at("sets").items()) {
        p.wear(BodyPart::Arms,id);
        need(p.armourMesh(BodyPart::Arms)==set.at("pieces").at("arms").at("asset").get<std::string>(),"visual equipment key");
        avatar.update(p,input,eye,0);
        need(avatar.bareVertexCount()==bare.size(),"skin batch changed");
        need(avatar.mesh().size()==bare.size()+3*set.at("pieces").at("arms").at("triangles").get<size_t>(),"armour triangles");
        for (size_t i=0;i<bare.size();++i)
            need(iron::length(bare[i].position-avatar.mesh()[i].position)<.0001f,"armour moved hand");
    }
    p.wear(BodyPart::Body,"ossuary_ox");
    p.wear(BodyPart::Arms,"shroud_reader");
    p.wear(BodyPart::Legs,"spindle_guard");
    p.wield(0,"sainted_sabre");
    auto mixed=Adventurer::load(b,p.save());
    need(mixed.save()==p.save() && mixed.equippedKg()==p.equippedKg(),"mixed save/load");
    need(p.defence(BodyPart::Head,"physical")==0 && p.defence(BodyPart::Body,"physical")>50,"local protection");
    avatar.update(p,input,eye,0);
    const auto both=avatar.mesh().size();
    input[0]={};
    avatar.update(p,input,eye,0);
    need(!avatar.mesh().empty() && avatar.mesh().size()<both,"lost side did not hide its armour");
    input[1]={};
    avatar.update(p,input,eye,0);
    need(avatar.mesh().empty(),"lost hands should hide both layers");
    p.wear(BodyPart::Arms,"");
    need(p.armourMesh(BodyPart::Arms).empty() && p.defence(BodyPart::Arms,"magic")==0,"unequip");
}
void checkFight(const Balance& b) {
    Adventurer p(b);
    p.wield(0,"sainted_sabre");
    p.wield(1,"rose_window");
    Encounter melee(p,"warden");
    auto before=p.champion.stamina.current;
    auto missed=melee.begin(0,"strike");
    need(missed && p.champion.stamina.current<before,"swing costs stamina");
    melee.miss(missed);
    need(!melee.hit(missed).guardLoss,"miss applied twice");
    for (int i=0;i<20 && !melee.exposed();++i)
        need(melee.hit(melee.begin(0,"strike")).guardLoss>0,"guard pressure");
    need(melee.exposed(),"no stagger");
    need(!melee.hit(melee.begin(0,"strike")).healthLoss,"ordinary swing bypassed counter marks");
    const auto stale=melee.begin(0,"counter");
    const auto token=melee.begin(0,"counter");
    need(token && melee.hit(token,true).healthLoss>0 && !melee.hit(token,true).healthLoss,"counter credit");
    melee.advance(2);
    need(!melee.begin(0,"counter"),"late counter");
    for (int i=0;i<20 && !melee.exposed();++i) melee.hit(melee.begin(0,"strike"));
    need(melee.exposed() && !melee.hit(stale,true).healthLoss,"late counter from earlier opening");
    auto hp=p.champion.health.current;
    need(melee.receive(1,BodyPart::Arms,"attack",Defence::MatchedGuard,0)==0 &&
         p.champion.health.current==hp,"directional block");
    need(melee.receive(2,BodyPart::Arms,"attack",Defence::Exposed)>0,"unprotected arm");
    need(melee.receive(2,BodyPart::Arms,"attack",Defence::Exposed)==0,"duplicate hit");
    Encounter volley(p,"widows_oculus");
    need(!volley.begin(1,"riposte"),"unearned return");
    volley.receive(1,BodyPart::Arms,"attack",Defence::Catch,1,true);
    need(volley.exposed(),"catch failed to expose lens");
    const auto shot=volley.begin(1,"riposte");
    need(shot && !volley.begin(1,"riposte"),"double charge");
    p.wield(0,"baroness_glass");
    volley.receive(2,BodyPart::Arms,"attack",Defence::Catch,0,true);
    auto second=volley.begin(0,"riposte");
    p.wield(1,"");
    need(volley.hit(shot,true).healthLoss>0,"released return lost on another catch or unequip");
    need(volley.hit(second,true).healthLoss>0,"second hand lost its earned return");
    p.wield(1,"rose_window");
    p.champion.mana.current=0;
    before=p.champion.stamina.current;
    need(!volley.begin(1,"fire") && p.champion.stamina.current==before,"failed cast spent resources");
}
}
int main(int argc,char** argv) try {
    if (argc!=2) throw std::invalid_argument("Usage: check_encounter ROOT");
    vesper::Balance b(argv[1]);
    checkEquipment(argv[1],b);
    checkFight(b);
    std::cout<<"32 arm layers skinned with both hands; mixed equipment, save, guard break and ranged return passed\n";
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
