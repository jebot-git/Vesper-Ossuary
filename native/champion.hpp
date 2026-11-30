#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string_view>

namespace vesper {

enum class Discipline { Fighter, Ninja, Priest, Wizard };
enum class Skill {
    Swing, Thrust, Club, Parry, Steal, Fight, Throw, Shoot,
    Identify, Heal, Influence, Defend, Fire, Air, Earth, Water
};
enum class BodyPart { Head, Body, Arms, Legs };
enum class DamageType { Physical, Fire, Magic, Poison };
enum class Spell { Light, Mend };
enum class RuneSpell { Witchlight,CinderLance,VenomNeedle,ArcaneHammer,Quench,Purge,KnitFlesh,SecondWind };
enum class CastResult { Failed, InsufficientMana, Fizzled, Cast };

struct Vital {
    int current;
    int maximum;
};

struct Attributes {
    int strength=40, dexterity=40, wisdom=40, vitality=40;
    int antiMagic=40, antiFire=40, luck=40;
};

class Champion {
public:
    Attributes attributes;
    Vital health{75,75}, stamina{80,80}, mana{18,18};
    int food=1500, water=1500;
    std::array<int,4> experience{};
    std::array<int,16> practice{};
    std::array<bool,4> wounds{};
    static constexpr int metabolicPeriodSeconds=4;
    static constexpr int finalThreshold=500 << 14;

    explicit Champion(std::uint32_t seed=1) : randomState(seed%randomModulus) {
        if (!randomState) randomState=1;
    }

    bool alive() const { return health.current>0; }
    bool witchlight() const { return lightPulses>0; }
    bool burning() const { return burnPulses>0; }
    bool poisoned() const { return venomPulses>0; }
    void extinguish(){ burnPulses=0; }
    void purgeVenom(){ venomPulses=0; }
    bool wounded(BodyPart part) const { return wounds.at(static_cast<std::size_t>(part)); }

    int skillLevel(Discipline discipline) const {
        return rankFor(experience.at(static_cast<std::size_t>(discipline)));
    }

    int skillLevel(Skill skill) const {
        const auto index=static_cast<std::size_t>(skill);
        return rankFor((practice.at(index)+experience.at(index/4))/2);
    }

    int train(Skill skill,int award) {
        if (!alive() || award<=0) return 0;
        const auto index=static_cast<std::size_t>(skill);
        int& points=practice.at(index);
        points+=std::min(award,finalThreshold-points);
        return gainExperience(static_cast<Discipline>(index/4),award);
    }

    std::string_view rankName(Discipline discipline) const {
        static constexpr std::array<std::string_view,16> titles{
            "Untrained","Neophyte","Novice","Apprentice","Journeyman","Craftsman","Artisan","Adept",
            "Expert","Lo Master","Um Master","On Master","Ee Master","Pal Master","Mon Master","Archmaster"};
        return titles[skillLevel(discipline)];
    }

    // Award XP after a resolved action. Return the number of newly earned ranks.
    int gainExperience(Discipline discipline,int award) {
        if (!alive() || award<=0) return 0;
        int before=skillLevel(discipline);
        int& points=experience.at(static_cast<std::size_t>(discipline));
        points+=std::min(award,finalThreshold-points);
        int after=skillLevel(discipline);
        for (int rank=before+1; rank<=after; ++rank) promote(discipline,rank);
        return after-before;
    }

    // Below half stamina the same taper affects both strength and carrying capacity.
    int effectiveStrength() const {
        int value=tiredValue(attributes.strength);
        return wounded(BodyPart::Arms) ? value/2 : value;
    }

    double maximumLoadKg() const {
        int tenths=tiredValue(100+8*attributes.strength);
        if (wounded(BodyPart::Legs)) tenths-=tenths/4;
        else if (std::any_of(wounds.begin(),wounds.end(),[](bool w){return w;})) tenths-=tenths/8;
        return std::max(1,(tenths+9)/10);
    }

    int effectiveDexterity(double kg) const {
        const auto fraction=std::min(validLoad(kg)/maximumLoadKg(),2.0);
        int value=static_cast<int>(attributes.dexterity*(1.-fraction*.5));
        return std::max(1,wounded(BodyPart::Arms) ? value*3/4 : value);
    }

    int stepDelayTicks(double kg) const {
        const double fraction=validLoad(kg)/maximumLoadKg();
        int ticks=2;
        if (fraction>1.) ticks=4+static_cast<int>(std::min(1000000.,4.*(fraction-1.)));
        else if (fraction>.625) ticks=3;
        if (wounded(BodyPart::Legs)) ticks+=fraction>1. ? 2 : 1;
        return ticks;
    }

    int walk(double kg,bool combatFootwork=false) {
        if (!alive()) return 0;
        const int ticks=stepDelayTicks(kg);
        const int cost=std::max(1,ticks-1);
        spendStamina(combatFootwork?std::min(cost,stamina.current):cost);
        return ticks;
    }

    bool spendStamina(int amount) {
        if (!alive() || amount<0) return false;
        const int spent=std::min(stamina.current,amount);
        stamina.current-=spent;
        const int deficit=amount-spent;
        health.current=std::max(0,health.current-(deficit/2+deficit%2));
        return true;
    }

    bool spendMana(int amount) {
        if (!alive() || amount<0 || amount>mana.current) return false;
        mana.current-=amount;
        return true;
    }

    int takeHit(BodyPart part,DamageType type,int raw,int armour,int* absorbed=nullptr) {
        if(absorbed)*absorbed=0;
        if (!alive() || raw<=0) return 0;
        if((type==DamageType::Fire && quenchPulses) || (type==DamageType::Poison && purgePulses))return 0;
        int resist=0;
        switch(type) {
        case DamageType::Magic: resist=attributes.antiMagic; break;
        case DamageType::Fire: resist=attributes.antiFire; break;
        case DamageType::Poison: resist=attributes.vitality; break;
        case DamageType::Physical: break;
        }
        std::int64_t damage=raw;
        if (type!=DamageType::Physical)
            damage=damage*std::clamp(170-resist,16,170)/128;
        const auto beforeArmour=damage;
        damage=damage*(100-std::clamp(armour,0,100))/100;
        if(absorbed)*absorbed=int(std::min<std::int64_t>(beforeArmour-damage,std::numeric_limits<int>::max()));
        const int loss=static_cast<int>(std::min<std::int64_t>(health.current,damage));
        health.current-=loss;
        // Residual exposure follows the damage that passed through the local
        // ward. Another bolt refreshes the stronger dose without stacking it.
        if(loss && alive()){
            if(type==DamageType::Fire)burnPulses=std::max(burnPulses,std::min(3,(loss+4)/5));
            if(type==DamageType::Poison)venomPulses=std::max(venomPulses,std::min(5,(loss+2)/3));
        }
        if (loss>0 && type!=DamageType::Poison && loss>=std::max(4,attributes.vitality/4))
            wounds.at(static_cast<std::size_t>(part))=true;
        return loss;
    }

    void nourish(int foodUnits,int waterUnits) {
        if (!alive()) return;
        food+=std::clamp(foodUnits,0,2048-food);
        water+=std::clamp(waterUnits,0,2048-water);
    }

    void heal(BodyPart part,int points) {
        if (!alive() || points<=0) return;
        health.current+=std::min(points,health.maximum-health.current);
        wounds.at(static_cast<std::size_t>(part))=false;
    }

    // One metabolic pulse per four simulation seconds. The caller controls sleep
    // and wakes the champion on hostile contact before the next pulse.
    void tick(bool sleeping=false) {
        if (!alive()) return;
        ++metabolism;
        if(lightPulses)--lightPulses;
        if(quenchPulses)--quenchPulses;
        if(purgePulses)--purgePulses;
        const int ongoing=(burning()?2:0)+(poisoned()?1:0);
        if(ongoing){
            health.current=std::max(0,health.current-ongoing);
            if(burning())--burnPulses;
            if(poisoned())--venomPulses;
            if(!alive())return;
        }
        const int pace=sleeping ? 2 : 1;
        food=std::max(-1024,food-2*pace);
        water=std::max(-1024,water-pace);
        if (food < -512 || water < -512) {
            spendStamina(pace);
            return;
        }
        const int meals=(food>=0)+(water>=0);
        const int restoration=pace*meals*(stamina.current<stamina.maximum/2 ? 2 : 1);
        stamina.current+=std::min(restoration,stamina.maximum-stamina.current);
        if (!ongoing && stamina.current>=stamina.maximum/4 && metabolism%4==0) {
            const int vitality=std::max(1,attributes.vitality/32);
            health.current+=std::min(vitality*pace,health.maximum-health.current);
        }
        if (mana.current<mana.maximum && stamina.current>=2 && meals &&
                metabolism%std::clamp(8-attributes.wisdom/10,1,8)==0) {
            const int restored=std::min(pace,mana.maximum-mana.current);
            mana.current+=restored;
            spendStamina(restored);
        }
    }

    // Two short spells. A light cast returns Cast for the lighting system to
    // consume. Mending applies its own effect to the selected wound.
    CastResult cast(Spell spell,int power,BodyPart target=BodyPart::Body) {
        if (!alive() || power<1 || power>6) return CastResult::Failed;
        const Skill skill=spell==Spell::Mend ? Skill::Heal : Skill::Fire;
        const int symbolCost=spell==Spell::Mend ? 2 : 5;
        const int cost=power+symbolCost*(power+1)/2;
        if (!spendMana(cost)) return CastResult::InsufficientMana;
        if(!resolveSpell(skill,1,power))return CastResult::Fizzled;
        if (spell==Spell::Mend) heal(target,3*power+skillLevel(skill));
        return CastResult::Cast;
    }

    struct RuneSchool { Skill skill; int difficulty,mana; };
    static constexpr RuneSchool runeSchool(RuneSpell spell){
        constexpr std::array<RuneSchool,8> schools{{
            {Skill::Air,1,2},     // Witchlight
            {Skill::Fire,2,4},    // Cinder Lance
            {Skill::Water,1,4},   // Venom Needle, the poison projectile school
            {Skill::Earth,2,5},   // Arcane Hammer
            {Skill::Defend,1,2},  // Quench, fire ward
            {Skill::Heal,1,3},    // Purge, antivenin
            {Skill::Heal,1,4},    // Knit Flesh
            {Skill::Heal,1,3}     // Second Wind, stamina restoration
        }};
        return schools.at(static_cast<size_t>(spell));
    }
    static int runeCost(RuneSpell spell,int power){
        return runeSchool(spell).mana+2*(power-1);
    }
    CastResult prepareRune(RuneSpell spell,int power){
        if(!alive() || power<1 || power>6 || unsigned(spell)>=8)return CastResult::Failed;
        if(!spendMana(runeCost(spell,power)))return CastResult::InsufficientMana;
        const auto school=runeSchool(spell);
        return resolveSpell(school.skill,school.difficulty,power)?CastResult::Cast:CastResult::Fizzled;
    }
    bool knowsRune(RuneSpell spell)const{return (knownRunes & (1u<<unsigned(spell)))!=0;}
    void learnRune(RuneSpell spell){knownRunes|=1u<<unsigned(spell);}
    void applyRune(RuneSpell spell,int power){
        learnRune(spell);
        switch(spell){
        case RuneSpell::Witchlight: lightPulses=std::max(lightPulses,3+3*power);break;
        case RuneSpell::Quench: extinguish();quenchPulses=std::max(quenchPulses,power);break;
        case RuneSpell::Purge: purgeVenom();purgePulses=std::max(purgePulses,power);break;
        case RuneSpell::KnitFlesh:{
            // Each stronger bind can close another injury, up to all four.
            int left=power;
            for(auto& wound:wounds)if(wound && left){wound=false;--left;}
            health.current+=std::min(5*power,health.maximum-health.current);
            break;
        }
        case RuneSpell::SecondWind: stamina.current+=std::min(8*power,stamina.maximum-stamina.current);break;
        default: break; // World contacts and collision resolve in the dungeon.
        }
    }
    CastResult castRune(RuneSpell spell,int power){
        const auto result=prepareRune(spell,power);
        if(result==CastResult::Cast)applyRune(spell,power);
        return result;
    }

    // A bounded roll for loot or other uncertain effects. Tracked intersections
    // and directional guards stay under the combat controller's authority.
    bool luckTest(int difficulty) {
        return alive() && roll(100)<std::clamp(50+attributes.luck/2-difficulty,1,99);
    }

    nlohmann::json save() const {
        auto vital=[](Vital v) { return nlohmann::json{{"current",v.current},{"maximum",v.maximum}}; };
        nlohmann::json stats=nlohmann::json::object();
        for (auto field:attributeFields) stats[field.name]=attributes.*field.member;
        return {{"version",1},{"health",vital(health)},{"stamina",vital(stamina)},{"mana",vital(mana)},
                {"attributes",stats},{"experience",experience},{"practice",practice},{"wounds",wounds},
                {"knownRunes",knownRunes},{"witchlight",lightPulses},{"quenchWard",quenchPulses},{"purgeWard",purgePulses},
                {"burnPulses",burnPulses},{"venomPulses",venomPulses},{"food",food},{"water",water},{"pulse",metabolism},{"random",randomState}};
    }

    static Champion load(const nlohmann::json& saved) {
        auto number=[](const nlohmann::json& value,std::int64_t low,std::int64_t high) {
            if (!value.is_number_integer() || value<low || value>high)
                throw std::invalid_argument("Champion save contains an invalid integer");
            return value.get<std::int64_t>();
        };
        number(saved.at("version"),1,1);
        auto vital=[&](const char* name,int minimum,int upper) {
            const auto& v=saved.at(name);
            int cap=static_cast<int>(number(v.at("maximum"),minimum,upper));
            return Vital{static_cast<int>(number(v.at("current"),0,cap)),cap};
        };
        Champion result;
        result.health=vital("health",1,999);
        result.stamina=vital("stamina",1,999);
        result.mana=vital("mana",0,900);
        for (auto field:attributeFields)
            result.attributes.*field.member=static_cast<int>(number(saved.at("attributes").at(field.name),0,170));
        auto readPoints=[&](const char* name,auto& values) {
            const auto& list=saved.at(name);
            if (!list.is_array() || list.size()!=values.size())
                throw std::invalid_argument("Invalid skill list in champion save");
            for (std::size_t i=0;i<values.size();++i)
                values[i]=static_cast<int>(number(list[i],0,finalThreshold));
        };
        readPoints("experience",result.experience);
        readPoints("practice",result.practice);
        for (std::size_t i=0;i<result.practice.size();++i) {
            if (result.practice[i]>result.experience[i/4])
                throw std::invalid_argument("Practice exceeds discipline experience");
        }
        const auto& wounds=saved.at("wounds");
        if (!wounds.is_array() || wounds.size()!=result.wounds.size())
            throw std::invalid_argument("Invalid wound list in champion save");
        for (std::size_t i=0;i<result.wounds.size();++i) result.wounds[i]=wounds[i].get<bool>();
        if(saved.contains("witchlight"))result.lightPulses=int(number(saved.at("witchlight"),0,21));
        if(saved.contains("quenchWard"))result.quenchPulses=int(number(saved.at("quenchWard"),0,6));
        if(saved.contains("purgeWard"))result.purgePulses=int(number(saved.at("purgeWard"),0,6));
        if(saved.contains("knownRunes"))result.knownRunes=unsigned(number(saved.at("knownRunes"),0,255));
        else{
            // These active effects are the only positive evidence in an older save.
            if(result.lightPulses)result.learnRune(RuneSpell::Witchlight);
            if(result.quenchPulses)result.learnRune(RuneSpell::Quench);
            if(result.purgePulses)result.learnRune(RuneSpell::Purge);
        }
        if(saved.contains("burnPulses"))result.burnPulses=int(number(saved.at("burnPulses"),0,3));
        if(saved.contains("venomPulses"))result.venomPulses=int(number(saved.at("venomPulses"),0,5));
        result.food=static_cast<int>(number(saved.at("food"),-1024,2048));
        result.water=static_cast<int>(number(saved.at("water"),-1024,2048));
        result.metabolism=static_cast<std::uint32_t>(number(saved.at("pulse"),0,UINT32_MAX));
        result.randomState=static_cast<std::uint32_t>(number(saved.at("random"),1,randomModulus-1));
        return result;
    }

private:
    unsigned knownRunes=0;
    int burnPulses=0,venomPulses=0,lightPulses=0,quenchPulses=0,purgePulses=0;
    struct AttributeField { const char* name; int Attributes::*member; };
    static constexpr std::array<AttributeField,7> attributeFields{{
        {"strength",&Attributes::strength},{"dexterity",&Attributes::dexterity},{"wisdom",&Attributes::wisdom},
        {"vitality",&Attributes::vitality},{"antiMagic",&Attributes::antiMagic},
        {"antiFire",&Attributes::antiFire},{"luck",&Attributes::luck}
    }};
    static constexpr std::uint32_t randomModulus=2147483647;
    std::uint32_t randomState,metabolism=0;

    static int rankFor(int points) {
        int rank=0;
        for (int threshold=500; threshold<=points && rank<15; threshold*=2) ++rank;
        return rank;
    }

    int roll(int limit) {
        // Park-Miller minstd_rand, with a fixed integer mapping for replay on either platform.
        const auto bound=static_cast<std::uint32_t>(limit);
        const auto range=randomModulus-1;
        do {
            randomState=static_cast<std::uint32_t>((std::uint64_t(randomState)*48271)%randomModulus);
        } while (randomState-1>=range-range%bound);
        return static_cast<int>((randomState-1)%bound);
    }

    // Dungeon Master checks wisdom once per missing rank. Our rank zero is its
    // implicit skill level one. Both success and failure train this exact skill.
    bool resolveSpell(Skill skill,int difficulty,int power){
        const int required=difficulty+power;
        const int missing=std::max(0,required-skillLevel(skill)-1);
        const int experience=required*(16+required)+8*(power-1)*difficulty+roll(8);
        const int wisdom=attributes.wisdom-(wounded(BodyPart::Head)?8:0);
        const int threshold=std::clamp(wisdom+15,0,115);
        for(int level=0;level<missing;++level){
            if(roll(128)>threshold){
                train(skill,experience>>missing);
                return false;
            }
        }
        train(skill,experience);
        return true;
    }

    int tiredValue(int value) const {
        const int half=std::max(1,stamina.maximum/2);
        if (stamina.current>=half) return value;
        return value/2+(value/2)*stamina.current/half;
    }

    static double validLoad(double kg) {
        if (!std::isfinite(kg) || kg<0) throw std::invalid_argument("Invalid load in kg");
        return kg;
    }

    void promote(Discipline discipline,int rank) {
        // Display ranks omit the engine's implicit level one.
        const int level=rank+1;
        const int major=1+roll(2),minor=roll(2);
        int healthGain=level,staminaDivisor=32;
        auto raise=[](int& stat,int increment){stat=std::min(170,stat+increment);};
        if (discipline==Discipline::Priest || level%2) raise(attributes.vitality,roll(2));
        if (level%2==0) raise(attributes.antiFire,roll(2));
        switch (discipline) {
        case Discipline::Fighter:
            raise(attributes.strength,major);
            raise(attributes.dexterity,minor);
            healthGain=3*level;
            staminaDivisor=16;
            break;
        case Discipline::Ninja:
            raise(attributes.dexterity,major);
            raise(attributes.strength,minor);
            healthGain=2*level;
            staminaDivisor=21;
            break;
        case Discipline::Priest:
            raise(attributes.wisdom,minor);
            healthGain=level+(level+1)/2;
            staminaDivisor=25;
            break;
        case Discipline::Wizard:
            raise(attributes.wisdom,major);
            break;
        }
        if (discipline==Discipline::Wizard || discipline==Discipline::Priest) {
            const int manaGain=level+(discipline==Discipline::Wizard ? level/2 : 0);
            mana.maximum=std::min(900,mana.maximum+manaGain+std::min(roll(4),rank));
            raise(attributes.antiMagic,roll(3));
        }
        const int staminaGain=std::max(1,stamina.maximum/staminaDivisor);
        stamina.maximum=std::min(999,stamina.maximum+staminaGain+roll(staminaGain/2+1));
        health.maximum=std::min(999,health.maximum+healthGain+roll(healthGain/2+1));
    }
};

} // namespace vesper
