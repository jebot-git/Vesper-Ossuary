#include "champion.hpp"

#include <iostream>
#include <limits>

using namespace vesper;

static void require(bool success,const char* message) {
    if (!success) throw std::runtime_error(message);
}

int main() try {
    Champion novice(14);
    require(novice.rankName(Discipline::Fighter)=="Untrained","starting rank");
    novice.train(Skill::Swing,499);
    require(novice.skillLevel(Discipline::Fighter)==0,"early promotion");
    require(novice.train(Skill::Swing,1)==1,"exact promotion boundary");
    require(novice.rankName(Discipline::Fighter)=="Neophyte","first rank name");
    require(novice.skillLevel(Skill::Swing)==1 && novice.skillLevel(Skill::Shoot)==0,
            "independent specializations");
    require(novice.health.maximum>75 && novice.attributes.strength>40,"fighter growth");
    require(novice.health.current==75,"levelling awarded free healing");
    auto batch=novice;
    require(batch.train(Skill::Swing,3500)==3,"multi-level reward");
    for (int i=0;i<3500;++i) novice.train(Skill::Swing,1);
    require(novice.save()==batch.save(),"batched XP altered progress");
    novice.train(Skill::Swing,std::numeric_limits<int>::max());
    require(novice.rankName(Discipline::Fighter)=="Archmaster","top rank");
    require(novice.gainExperience(Discipline::Fighter,100)==0,"infinite rank farming");

    Champion carrier;
    require(carrier.maximumLoadKg()==42,"fresh carrying capacity");
    require(carrier.stepDelayTicks(26.25)==2 && carrier.stepDelayTicks(26.3)==3,"burden boundary");
    require(carrier.stepDelayTicks(42)==3 && carrier.stepDelayTicks(42.1)==4,"overload boundary");
    carrier.spendStamina(60);
    require(carrier.maximumLoadKg()==32 && carrier.effectiveStrength()==30,"fatigue taper");
    require(carrier.effectiveDexterity(30)<carrier.effectiveDexterity(0),"load reduces agility");
    require(carrier.takeHit(BodyPart::Legs,DamageType::Physical,15,0)==15 && carrier.wounded(BodyPart::Legs),
            "leg wound");
    require(carrier.maximumLoadKg()==24 && carrier.stepDelayTicks(10)==3,"wounded movement");
    require(carrier.walk(10)==3 && carrier.stamina.current==18,"grid step exertion");
    carrier.heal(BodyPart::Legs,5);
    require(!carrier.wounded(BodyPart::Legs) && carrier.health.current==65,"localized healing");

    Champion warded;
    int physical=warded.takeHit(BodyPart::Body,DamageType::Physical,20,75);
    require(physical==5 && !warded.wounded(BodyPart::Body),"local protection");
    warded.attributes.antiFire=100;
    int fire=warded.takeHit(BodyPart::Head,DamageType::Fire,20,0);
    require(fire<20 && fire>0,"fire resistance");
    int ward=warded.takeHit(BodyPart::Head,DamageType::Fire,20,50);
    require(ward<fire && ward>0,"typed equipment ward");
    require(warded.takeHit(BodyPart::Arms,DamageType::Magic,10,100)==0,"complete ward");
    warded.takeHit(BodyPart::Body,DamageType::Poison,std::numeric_limits<int>::max(),0);
    require(!warded.alive() && !warded.spendMana(0) && !warded.spendStamina(1),"dead champion action");
    auto dead=warded.save();
    warded.tick(true);
    warded.heal(BodyPart::Body,50);
    require(warded.save()==dead && warded.gainExperience(Discipline::Wizard,500)==0,"dead champion advanced");

    Champion resting;
    resting.health.current=25; resting.stamina.current=30; resting.mana.current=0;
    auto awake=resting;
    for (int i=0;i<8;++i) { resting.tick(true); awake.tick(false); }
    require(resting.health.current>awake.health.current && resting.stamina.current>awake.stamina.current &&
            resting.mana.current>awake.mana.current && resting.food<awake.food,"rest and consumption");
    resting.food=-600;
    resting.stamina.current=0;
    const int hp=resting.health.current;
    resting.tick();
    require(resting.health.current<hp,"starvation overdraw");
    resting.nourish(std::numeric_limits<int>::max(),std::numeric_limits<int>::max());
    require(resting.food==2048 && resting.water==2048,"supply caps");

    Champion mage(1);
    mage.mana.current=0;
    require(mage.cast(Spell::Light,1)==CastResult::InsufficientMana,"spell without mana");
    require(mage.experience[3]==0,"unpaid spell trained caster");
    mage.train(Skill::Heal,500);
    mage.takeHit(BodyPart::Arms,DamageType::Physical,15,0);
    mage.mana.current=10;
    require(mage.cast(Spell::Mend,1,BodyPart::Arms)==CastResult::Cast,"trained infusion");
    require(!mage.wounded(BodyPart::Arms) && mage.mana.current==7,"Mend effect or cost");
    mage.mana={100,100};
    mage.attributes.wisdom=0;
    require(mage.cast(Spell::Light,6)==CastResult::Fizzled && mage.practice[12]>0 && mage.mana.current<100,
            "failed high-power casting should spend mana and practice");

    auto loaded=Champion::load(mage.save());
    require(loaded.save()==mage.save(),"save roundtrip");
    require(loaded.luckTest(32)==mage.luckTest(32),"random stream roundtrip");
    loaded.tick(true); mage.tick(true);
    require(loaded.save()==mage.save(),"saved clock and state");
    for (int error=0;error<5;++error) {
        auto bad=mage.save();
        switch(error) {
        case 0: bad["health"]["current"]=20000; break;
        case 1: bad["version"]=2; break;
        case 2: bad["wounds"].push_back(true); break;
        case 3: bad["practice"][0]=50000; break;
        case 4: bad["experience"][1]=2.5; break;
        }
        bool rejected=false;
        try { (void)Champion::load(bad); } catch (const std::exception&) { rejected=true; }
        require(rejected,"invalid checkpoint accepted");
    }
    std::cout<<"Champion checks passed: ranks, 16 specialties, grid load, wounds, typed protection, "
                "survival, casting and checkpoint replay\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
