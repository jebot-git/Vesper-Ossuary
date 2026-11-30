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

    for(int n=0;n<8;++n){
        const auto spell=RuneSpell(n);
        Champion wizard;
        wizard.takeHit(BodyPart::Arms,DamageType::Poison,4,0);
        wizard.takeHit(BodyPart::Head,DamageType::Fire,4,0);
        wizard.wounds.fill(true);wizard.stamina.current=0;
        int before=wizard.health.current;
        const int power=2,cost=Champion::runeCost(spell,power);
        constexpr std::array expected{Skill::Air,Skill::Fire,Skill::Water,Skill::Earth,Skill::Defend,Skill::Heal,Skill::Heal,Skill::Heal};
        const auto skill=int(expected[n]);
        const auto discipline=skill/4;
        // Well above every required rank, so the treatment assertions never
        // depend on a random success. Baselines also isolate XP per school.
        wizard.practice[skill]=wizard.experience[discipline]=8000;
        const auto beforePractice=wizard.practice;
        const auto beforeXP=wizard.experience;
        wizard.mana.current=cost-1;
        const auto unpaid=wizard.save();
        require(wizard.castRune(spell,power)==CastResult::InsufficientMana && wizard.save()==unpaid,"unpaid rune altered state");
        wizard.mana.current=cost;
        require(wizard.castRune(spell,power)==CastResult::Cast && wizard.mana.current==0 &&
            wizard.experience[discipline]>beforeXP[discipline],"rune mana cost or discipline");
        for(int i=0;i<16;++i)require((wizard.practice[i]>beforePractice[i])==(i==skill),"wrong rune school trained");
        for(int i=0;i<4;++i)require((wizard.experience[i]>beforeXP[i])==(i==discipline),"wrong parent discipline trained");
        require(wizard.witchlight()==(n==0),"witchlight duration missing or applied to another spell");
        if(n==4 || n==5){
            const auto type=n==4?DamageType::Fire:DamageType::Poison;
            require((n==4?!wizard.burning():!wizard.poisoned()) && wizard.takeHit(BodyPart::Head,type,20,0)==0,"curative ward did not suppress its element");
            auto reload=Champion::load(wizard.save());
            for(int t=0;t<power;++t)reload.tick();
            require(reload.takeHit(BodyPart::Head,type,20,0)>0,"ward did not expire after the purchased power");
        }
        if(n==6)require(wizard.health.current==std::min(before+10,wizard.health.maximum) && !wizard.wounded(BodyPart::Head) &&
            !wizard.wounded(BodyPart::Body) && wizard.wounded(BodyPart::Arms),"knit failed to bind two wounds");
        if(n==7)require(wizard.stamina.current==16,"second wind stamina amount");
        if(n==0){
            auto restored=Champion::load(wizard.save());
            for(int t=0;t<8;++t){restored.tick();require(restored.witchlight(),"witchlight went dark early");}
            restored.tick();require(!restored.witchlight(),"witchlight failed to expire");
        }
    }

    // At one rank below the requirement, WIS 40 succeeds on 56 of
    // 128 rolls. Two missing ranks must pass the same check twice.
    for(int power:{1,2}){
        int successes=0;
        for(unsigned seed=1;seed<=1024;++seed){
            Champion novice(seed);
            const auto spell=RuneSpell::KnitFlesh;
            novice.health.current=10;
            auto replay=Champion::load(novice.save());
            const auto result=novice.castRune(spell,power);
            require(replay.castRune(spell,power)==result && replay.save()==novice.save(),"saved rune roll diverged");
            if(result==CastResult::Cast)++successes;
            else require(result==CastResult::Fizzled && novice.health.current==10,"failed rune applied healing");
            require(novice.mana.current==18-Champion::runeCost(spell,power) &&
                    novice.experience[2]>0 && novice.experience[3]==0,"fizzle payment or practice");
        }
        const auto expectedRate=std::pow(56./128.,power);
        require(std::abs(successes/1024.-expectedRate)<.035,"rank-gap wisdom probability");
    }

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
