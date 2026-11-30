#include "tracked_avatar.hpp"
#include "spell_aim.hpp"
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
void checkElements(const Balance& b){
    Adventurer hero(b),warded(b);
    warded.wear(BodyPart::Body,"censer_bearer");
    warded.champion.attributes.antiFire=100;
    Encounter flame(hero,"hearth_chimera"),guarded(warded,"hearth_chimera");
    need(!flame.receive(1,BodyPart::Body,"attack",Defence::Dodge) && !hero.champion.burning(),"dodged fire set champion alight");
    int full=flame.receive(2,BodyPart::Body,"attack",Defence::Exposed);
    int reduced=guarded.receive(1,BodyPart::Body,"attack",Defence::Exposed);
    need(full>reduced && reduced>0 && hero.champion.burning(),"fire ward did not reduce a confirmed body hit");
    need(hero.champion.save().at("burnPulses")>warded.champion.save().at("burnPulses"),"armour and fire resistance did not shorten a burn");
    Encounter crab(hero,"hearse_crab");
    crab.receive(1,BodyPart::Body,"attack",Defence::Exposed);
    need(!hero.champion.poisoned(),"shell sweep envenomed the player");
    crab.receive(2,BodyPart::Body,"counter",Defence::Exposed);
    need(hero.champion.poisoned(),"carrion counter omitted venom");
    Adventurer caster(b);
    caster.wield(0,"sainted_sabre");
    Encounter scorched(caster,"hearth_chimera"),venomed(caster,"hearth_chimera"),hammered(caster,"warden");
    need(scorched.spellImpact(RuneSpell::CinderLance,2,false).healthLoss<
            venomed.spellImpact(RuneSpell::VenomNeedle,2,false).healthLoss,"rune damage ignored resident elements");
    need(hammered.hit(hammered.begin(0,"strike")).guardLoss>0,"failed to soften the Warden guard");
    auto hammer=hammered.spellImpact(RuneSpell::ArcaneHammer,6,false);
    need(hammer.guardLoss>0 && hammer.healthLoss>0 && hammer.opened && hammered.counterOpening(),
        "hammer failed to break guard and expose a marked counter");
    iron::WorldMesh wall;
    for(iron::Vec3 p:std::array<iron::Vec3,3>{{{-1,0,-1},{1,0,-1},{0,2,-1}}})wall.push_back({p,{},0,0,0});
    const iron::Vec3 origin{0,1,0},ray{0,0,-1};
    const float reach=vr::spellRayLimit(wall,origin,ray,4);
    need(std::abs(reach-1.f)<.0001f && !vr::spellRaySphere(origin,ray,{0,1,-2},.2f,reach) &&
         vr::spellRaySphere(origin,ray,{0,1,-.5f},.2f,reach) && !vr::spellRaySphere(origin,ray,{1,1,-.5f},.2f,reach),
         "pointing ray passed through stone or acquired an off-axis target");
    auto saved=hero.save();
    auto resumed=Adventurer::load(b,saved);
    need(resumed.champion.burning() && resumed.champion.poisoned(),"checkpoint cleared exposure");
    int hp=resumed.champion.health.current;
    resumed.champion.tick();
    need(resumed.champion.health.current==hp-3,"fire and poison pulse did not advance");
    auto old=saved;
    old["champion"].erase("burnPulses");old["champion"].erase("venomPulses");
    auto legacy=Adventurer::load(b,old);
    need(!legacy.champion.burning() && !legacy.champion.poisoned(),"legacy save acquired a status");
    for(int i=0;i<5;++i)resumed.champion.tick();
    need(!resumed.champion.burning() && !resumed.champion.poisoned(),"residual exposure never expired");
    need(b.weapon("hypnotists_plumb").at("actions").at("fire").at("damageType")=="poison" &&
        b.enemy("hearth_chimera").at("resistPercent").at("poison")<0,"no player venom weapon or weakness");
}
void checkFight(const Balance& b) {
    Adventurer p(b);
    p.wield(0,"sainted_sabre");
    p.wield(1,"rose_window");
    Encounter shortCut(p,"warden"),fullCut(p,"warden");
    need(shortCut.hit(shortCut.begin(0,"strike")).guardLoss <
         fullCut.hit(fullCut.begin(0,"strike"),false,false,1).guardLoss,"full swing guard reward");
    shortCut.openForCounter(0);fullCut.openForCounter(0);
    need(shortCut.hit(shortCut.begin(0,"counter"),true).healthLoss <
         fullCut.hit(fullCut.begin(0,"counter"),true,true,1).healthLoss,"full swing damage reward");
    {
        Encounter lead(p,"warden"),flank(p,"bridle_hound");
        const int initialHealth=lead.health();
        auto shot=lead.begin(1,"fire");
        need(lead.hitOther(shot,flank).healthLoss>0 && lead.health()==initialHealth &&
             !lead.hitOther(shot,flank).healthLoss,"a redirected shot must hit exactly one resident");
        lead.restoreHealth(0);
        auto cut=lead.begin(0,"strike",Ammo::Plain,true);
        need(lead.hitOther(cut,flank,1).guardLoss>0,"a surviving flank must take guard damage");
        flank.openForCounter(0);
        cut=lead.begin(0,"strike",Ammo::Plain,true);
        need(lead.hitOther(cut,flank,1).healthLoss>0,"a surviving flank must take counter damage");
    }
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
    Encounter hound(p,"bridle_hound");
    p.champion.stamina.current=0;
    const int healthy=p.champion.health.current;
    need(hound.openForCounter(0),"earned defence did not open counter");
    const int normal=hound.hit(hound.begin(0,"counter"),false,true).healthLoss;
    const int guided=hound.hit(hound.begin(0,"counter"),true).healthLoss;
    need(normal>0 && guided>normal && p.champion.health.current==healthy,"stunned body hit, directional bonus or exhaustion");
    p.champion.walk(40,true);
    need(p.champion.health.current==healthy,"exhausted combat footwork cost health");
    p.wield(1,"");p.wield(0,"bone_ladder");
    Encounter ward(p,"widows_oculus");
    need(!ward.deflectBolt(90,0,false),"stationary block produced a return");
    need(!ward.receive(90,BodyPart::Body,"attack",Defence::Exposed),"blocked bolt still damaged player");
    const auto reflection=ward.deflectBolt(91,0,true);
    need(reflection && ward.exposed() && !ward.deflectBolt(91,0,true),"marked cut did not award exactly one returned bolt");
    need(ward.hit(reflection,true).healthLoss>0,"melee return failed to damage caster");
    p.wield(0,"");p.wield(1,"rose_window");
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
    checkElements(b);
    checkFight(b);
    std::cout<<"32 arm layers skinned with both hands; mixed equipment, save, guard break and ranged return passed\n";
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
