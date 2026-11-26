#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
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

    int walk(double kg) {
        if (!alive()) return 0;
        const int ticks=stepDelayTicks(kg);
        spendStamina(std::max(1,ticks-1));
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

    int takeHit(BodyPart part,DamageType type,int raw,int armour) {
        if (!alive() || raw<=0) return 0;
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
        damage=damage*(100-std::clamp(armour,0,100))/100;
        const int loss=static_cast<int>(std::min<std::int64_t>(health.current,damage));
        health.current-=loss;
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
        if (stamina.current>=stamina.maximum/4 && metabolism%4==0) {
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
        const int needed=1+power;
        const int gap=std::max(0,needed-(skillLevel(skill)+1));
        const int xp=needed*needed+16*needed;
        for (int step=0; step<gap; ++step) {
            const int wisdom=attributes.wisdom-(wounded(BodyPart::Head) ? 8 : 0);
            if (roll(128)>std::clamp(wisdom+15,0,115)) {
                train(skill,std::max(1,xp>>gap));
                return CastResult::Fizzled;
            }
        }
        train(skill,xp);
        if (spell==Spell::Mend) heal(target,3*power+skillLevel(skill));
        return CastResult::Cast;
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
                {"food",food},{"water",water},{"pulse",metabolism},{"random",randomState}};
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
        result.food=static_cast<int>(number(saved.at("food"),-1024,2048));
        result.water=static_cast<int>(number(saved.at("water"),-1024,2048));
        result.metabolism=static_cast<std::uint32_t>(number(saved.at("pulse"),0,UINT32_MAX));
        result.randomState=static_cast<std::uint32_t>(number(saved.at("random"),1,randomModulus-1));
        return result;
    }

private:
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
