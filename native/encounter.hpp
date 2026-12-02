#pragma once
#include "ammunition.hpp"
#include "combat_cadence.hpp"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <nlohmann/json.hpp>

namespace vesper {

using Json=nlohmann::json;
inline constexpr std::array<const char*,4> slotNames{"head","body","arms","legs"};
inline DamageType damageType(const std::string& name) {
    static const std::map<std::string,DamageType> types{{"physical",DamageType::Physical},{"fire",DamageType::Fire},
        {"magic",DamageType::Magic},{"poison",DamageType::Poison}};
    return types.at(name);
}
inline Skill practiceSkill(const Json& action) {
    static const std::map<std::string,Skill> names{{"swing",Skill::Swing},{"thrust",Skill::Thrust},
        {"club",Skill::Club},{"parry",Skill::Parry},{"fight",Skill::Fight},{"shoot",Skill::Shoot},
        {"air",Skill::Air},{"influence",Skill::Influence},{"defend",Skill::Defend}};
    return names.at(action.at("skill").get<std::string>());
}

class Balance {
    Json data;
public:
    explicit Balance(const std::filesystem::path& root)
        : data(Json::parse(std::ifstream(root/"combat/balance.json"))) {
        if (data.at("version")!=1) throw std::runtime_error("Unsupported balance format");
    }
    const Json& piece(const std::string& set,BodyPart slot) const {
        return data.at("armour").at(set).at("pieces").at(slotNames.at(static_cast<size_t>(slot)));
    }
    const Json& weapon(const std::string& id) const {return data.at("weapons").at(id);}
    const Json& enemy(const std::string& id) const {return data.at("enemies").at(id);}
};

namespace vr { class Inventory; }

class Adventurer {
    friend class vr::Inventory;
    double looseGearKg=0;
    std::array<int,4> armourCondition{100,100,100,100};
    std::array<int,2> weaponCondition{100,100};
    std::array<std::string,4> worn{};
    std::array<std::string,2> held{};
    std::array<uint64_t,2> revision{};
public:
    Champion champion;
    const Balance& balance;
    explicit Adventurer(const Balance& b,uint32_t seed=1):champion(seed),balance(b) {}
    void wear(BodyPart slot,const std::string& set) {
        if (!set.empty()) balance.piece(set,slot);
        worn.at(static_cast<size_t>(slot))=set;
    }
    void wield(size_t hand,const std::string& id) {
        if (!id.empty()) balance.weapon(id);
        if (held.at(hand)!=id) {held[hand]=id; ++revision[hand];}
    }
    const std::string& weapon(size_t hand) const {return held.at(hand);}
    int fabricCondition(BodyPart slot) const{return armourCondition.at(size_t(slot));}
    int bladeCondition(size_t hand) const{return weaponCondition.at(hand);}
    uint64_t equipmentRevision(size_t hand) const {return revision.at(hand);}
    const Json* piece(BodyPart slot) const {
        const auto& set=worn.at(static_cast<size_t>(slot));
        return set.empty()?nullptr:&balance.piece(set,slot);
    }
    std::string armourMesh(BodyPart slot) const {
        const auto* layer=piece(slot);
        return layer?layer->at("asset").get<std::string>():"";
    }
    int defence(BodyPart slot,const std::string& damage) const {
        const auto* layer=piece(slot);
        return layer?layer->at("defence").at(damage).get<int>()*armourCondition.at(size_t(slot))/100:0;
    }
    double equippedKg() const {
        double kg=0;
        for (size_t i=0;i<worn.size();++i) {
            if (const auto* p=piece(static_cast<BodyPart>(i))) kg+=p->at("weightKg").get<double>();
        }
        for (const auto& id:held) if (!id.empty()) kg+=balance.weapon(id).at("weightKg").get<double>();
        return kg;
    }
    // Spatial inventory owns the derivation of the additional load. Legacy
    // checkpoints contain the previously equipped items and have zero loose load.
    double carriedKg() const {return equippedKg()+looseGearKg;}
    Json save() const {return {{"version",1},{"champion",champion.save()},{"worn",worn},{"held",held}};}
    static Adventurer load(const Balance& balance,const Json& doc) {
        if (doc.at("version")!=1) throw std::invalid_argument("Unsupported adventurer version");
        Adventurer p(balance);
        p.champion=Champion::load(doc.at("champion"));
        if (doc.at("worn").size()!=4 || doc.at("held").size()!=2)
            throw std::invalid_argument("Invalid equipment slot count");
        const auto worn=doc.at("worn").get<std::array<std::string,4>>();
        const auto hands=doc.at("held").get<std::array<std::string,2>>();
        for (size_t i=0;i<worn.size();++i) p.wear(static_cast<BodyPart>(i),worn[i]);
        for (size_t i=0;i<hands.size();++i) p.wield(i,hands[i]);
        return p;
    }
};

enum class Defence { Exposed, MatchedGuard, Dodge, Catch };
struct HitResult {int healthLoss=0, guardLoss=0; bool opened=false;};

// The 6DoF resolver supplies confirmed contacts. Action tickets keep an interrupted
// swing or a duplicated hit notification from spending resources or awarding XP twice.
class Encounter {
    Adventurer& player;
    const Json& enemy;
    struct Use {size_t hand; uint64_t revision,opening; std::string weapon,action; bool projectile; double expires; Ammo ammo=Ammo::Plain; bool thrown=false;};
    std::map<uint64_t,Use> pending;
    std::set<uint64_t> incomingContacts;
    struct Charge {uint64_t revision,opening; double until;};
    std::array<std::optional<Charge>,2> charges{};
    uint64_t nextTicket=1, opening=0;
    double now=0,openUntil=0,openedAt=0,secondsPerMark=0;
    int marksLeft=0;
    int hp,guardPoints;
    int strengthBonus(const std::string& discipline) const {
        const auto& c=player.champion;
        if (discipline=="fighter") return c.effectiveStrength()/10;
        if (discipline=="ninja") return c.effectiveDexterity(player.carriedKg())/10;
        return c.attributes.wisdom/10;
    }
    void practice(const Json& action) {
        player.champion.train(practiceSkill(action),action.at("practice").get<int>());
    }
public:
    Encounter(Adventurer& person,const std::string& id):player(person),enemy(person.balance.enemy(id)),
        hp(enemy.at("health")),guardPoints(enemy.at("guard")) {}
    void restart() {
        hp=enemy.at("health"); guardPoints=enemy.at("guard");
        pending.clear();incomingContacts.clear();charges={};
        openUntil=now;marksLeft=0;secondsPerMark=0;++opening;
    }
    // A banked Nocte phrase echoes the equipped weapon once per marked beat.
    // The bank pays for these echoes; ordinary swings and ammunition stay independent.
    HitResult chainImpact(size_t hand,bool finisher){
        HitResult hit;
        const auto& id=player.weapon(hand);
        if(hp<=0 || id.empty() || !player.champion.alive())return hit;
        const auto& actions=player.balance.weapon(id).at("actions");
        const auto& action=actions.at(actions.contains("fire")?"fire":"strike");
        const int base=action.at("power");
        const int resist=enemy.at("resistPercent").at(action.at("damageType").get<std::string>());
        const int power=std::max(1,(finisher?base:std::max(2,base/2))*(100-resist)/100);
        hit.healthLoss=std::min(hp,power);hp-=hit.healthLoss;
        if(hp && finisher)hit.opened=openForCounter(hand);
        player.champion.train(practiceSkill(action),1);
        return hit;
    }
    HitResult spellImpact(RuneSpell spell,int power,bool weak){
        HitResult hit;
        if(hp<=0 || !player.champion.alive() || power<1 || power>6)return hit;
        const char* element;
        int impact;
        switch(spell){
        case RuneSpell::CinderLance: element="fire";impact=6+4*power;break;
        case RuneSpell::VenomNeedle: element="poison";impact=4+4*power;break;
        case RuneSpell::ArcaneHammer: element="magic";impact=4+3*power;break;
        default:return hit;
        }
        if(weak)impact+=2*power;
        const int resist=enemy.at("resistPercent").at(element);
        hit.healthLoss=std::min(hp,std::max(1,impact*(100-resist)/100));
        hp-=hit.healthLoss;
        if(spell==RuneSpell::ArcaneHammer && hp>0 && !exposed()){
            hit.guardLoss=std::min(guardPoints,6+5*power);guardPoints-=hit.guardLoss;
            if(!guardPoints){
                for(int h:{0,1})if(openForCounter(h)){hit.opened=true;break;}
                if(!hit.opened){
                    ++opening;openedAt=now;openUntil=now+.65+.12*power;
                    marksLeft=0;hit.opened=true;
                }
            }
        }
        return hit;
    }
    bool charged(size_t hand)const{
        const auto& charge=charges.at(hand);
        return charge && charge->revision==player.equipmentRevision(hand) && now<charge->until;
    }
    int health() const {return hp;}
    int maximumHealth() const {return enemy.at("health").get<int>();}
    void restoreHealth(int remaining){
        if(remaining<0 || remaining>maximumHealth())throw std::invalid_argument("Invalid resident health");
        hp=remaining;
    }
    int guard() const {return guardPoints;}
    bool counterOpening() const {return exposed() && marksLeft>0;}
    bool exposed() const {return hp>0 && now<openUntil;}
    double staggerSeconds() const {return counterOpening()?now-openedAt:-1.;}
    bool openForCounter(size_t hand) {
        const auto& id=player.weapon(hand);
        if(hp<=0 || id.empty())return false;
        const auto& weapon=player.balance.weapon(id);
        if(!weapon.contains("counterMarks"))return false;
        ++opening;
        guardPoints=0;openedAt=now;
        marksLeft=weapon.at("counterMarks");
        secondsPerMark=vr::cadence::answerWindow(weapon.at("secondsPerMark").get<double>());
        openUntil=now+secondsPerMark+.65; // Time to recover the weapon from a parry or lean.
        return true;
    }
    void advance(double seconds) {
        if (!std::isfinite(seconds)||seconds<0) throw std::invalid_argument("Invalid simulation interval");
        now+=seconds;
        if (!exposed()) {
            marksLeft=0;
            if (guardPoints==0) guardPoints=enemy.at("guard").get<int>();
        }
    }
    // Call at a qualified melee stroke or actual projectile release. An unused ticket
    // is closed by miss(), e.g. on timeout, blocked travel or a tracking interruption.
    uint64_t begin(size_t hand,const std::string& key,Ammo ammo=Ammo::Plain,bool groupStroke=false,bool thrown=false) {
        const auto& id=player.weapon(hand);
        if (id.empty() || !player.champion.alive()) return 0;
        if (hp<=0 && key!="fire" && !(groupStroke && key=="strike")) return 0;
        const auto& actions=player.balance.weapon(id).at("actions");
        if (!actions.contains(key)) return 0;
        const auto& a=actions.at(key);
        if (a.at("power")==0 || (key=="counter" && (!exposed() || marksLeft==0))) return 0;
        auto& charge=charges.at(hand);
        auto revision=player.equipmentRevision(hand);
        if (key=="riposte" && (!charge || charge->revision!=revision || now>=charge->until)) return 0;
        if (!player.champion.spendMana(a.at("mana"))) return 0;
        const int cost=a.at("stamina");
        player.champion.spendStamina((key=="strike" || key=="counter")?std::min(player.champion.stamina.current,cost):cost);
        const auto useOpening=key=="riposte"?charge->opening:opening;
        const auto expires=key=="riposte"?charge->until:0.0;
        if (key=="riposte") charge.reset();
        if (!player.champion.alive()) return 0;
        const auto token=nextTicket++;
        pending.emplace(token,Use{hand,revision,useOpening,id,key,key=="fire"||key=="riposte",expires,key=="fire"?ammo:Ammo::Plain,thrown});
        return token;
    }
    HitResult sweepGuard(size_t hand){
        HitResult result;
        const auto& id=player.weapon(hand);
        if(id.empty() || hp<=0 || !player.champion.alive() || exposed() || guardPoints<=0)return result;
        const auto& strike=player.balance.weapon(id).at("actions").at("strike");
        result.guardLoss=std::min(guardPoints,std::max(1,strike.at("guardPressure").get<int>()));
        guardPoints-=result.guardLoss;
        if(guardPoints==0)result.opened=openForCounter(hand);
        practice(strike);
        return result;
    }
    // A swept melee contact stops the bolt. A qualified cut can also turn a
    // marked bolt back on its caster. The reflected sprite owns its hit ticket.
    uint64_t deflectBolt(uint64_t contact,size_t hand,bool returnMarked) {
        const auto& weapon=player.weapon(hand);
        if(hp<=0 || !player.champion.alive() || weapon.empty())return 0;
        const auto& actions=player.balance.weapon(weapon).at("actions");
        if(!actions.contains("guard") || !incomingContacts.insert(contact).second)return 0;
        const auto& guard=actions.at("guard");
        player.champion.spendStamina(std::min(player.champion.stamina.current,guard.at("stamina").get<int>()));
        practice(guard);
        if(!returnMarked)return 0;
        ++opening;marksLeft=0;
        openUntil=now+vr::cadence::answerWindow(enemy.at("riposteWindowSeconds").get<double>());
        const auto token=nextTicket++;
        pending.emplace(token,Use{hand,player.equipmentRevision(hand),opening,weapon,"deflect",true,openUntil});
        return token;
    }
    void miss(uint64_t token) {pending.erase(token);}
    // A stroke or shot spends its resources at release. Resolve that same use
    // on the body it actually reached, even when another resident led the cue.
    HitResult hitOther(uint64_t token,Encounter& recipient,float followThrough=0) {
        auto use=pending.extract(token);
        if(use.empty() || !recipient.health() || &player!=&recipient.player)return {};
        auto& action=use.mapped();
        if(action.action=="strike" || action.action=="counter"){
            action.action=!action.thrown && recipient.counterOpening()?"counter":"strike";
            action.opening=recipient.opening;
        }else if(action.action!="fire")return {}; // Returns belong to their caster.
        return recipient.resolveHit(action,false,true,followThrough);
    }
    HitResult hit(uint64_t token,bool weakpoint=false,bool bodyContact=false,float followThrough=0) {
        auto node=pending.extract(token);
        if (node.empty() || hp==0) return {};
        return resolveHit(node.mapped(),weakpoint,bodyContact,followThrough);
    }
private:
    HitResult resolveHit(const Use& use,bool weakpoint,bool bodyContact,float followThrough) {
        HitResult result;
        if (!use.projectile && player.equipmentRevision(use.hand)!=use.revision) return result;
        if (use.action=="counter" && ((!weakpoint && !bodyContact) || !exposed() || use.opening!=opening)) return result;
        const bool returned=use.action=="riposte" || use.action=="deflect";
        if (returned && (!weakpoint || now>=use.expires)) return result;
        if ((use.action=="counter" && marksLeft<=0) || (use.action=="strike" && !use.thrown && exposed())) return result;
        const bool ordinaryCut=use.action=="counter" && !weakpoint;
        const auto& a=player.balance.weapon(use.weapon).at("actions").at(ordinaryCut?"strike":use.action=="deflect"?"counter":use.action);
        const auto skill=practiceSkill(a);
        const float edge=use.projectile?1.f:.35f+.0065f*player.bladeCondition(use.hand);
        const float leverage=use.projectile?(use.ammo==Ammo::Heavy?1.5f:1.f):(1.f+.5f*std::clamp(followThrough,0.f,1.f))*edge;
        const int power=int(std::lround(a.at("power").get<int>()*leverage))+int(std::lround(edge*(strengthBonus(a.at("discipline"))+player.champion.skillLevel(skill))));
        if (use.action=="strike" && !use.thrown && !exposed()) {
            result.guardLoss=std::min(guardPoints,int(std::lround(a.at("guardPressure").get<int>()*leverage))+power/6);
            guardPoints-=result.guardLoss;
            if (guardPoints==0) {
                openForCounter(use.hand);
                result.opened=true;
            }
        } else {
            const char* element=loadType(use.ammo).element;
            const int resist=enemy.at("resistPercent").at(element?element:a.at("damageType").get<std::string>());
            int damage=std::max(1,power*(100-resist)/100);
            if ((use.action=="fire" || use.thrown) && !(weakpoint && exposed())) damage=std::max(1,damage/3);
            result.healthLoss=std::min(hp,damage);
            hp-=result.healthLoss;
            if (use.action=="counter") openUntil=--marksLeft>0?now+secondsPerMark:now;
            if (returned && use.opening==opening) openUntil=now;
            if (openUntil<=now && guardPoints==0) guardPoints=enemy.at("guard").get<int>();
        }
        practice(a);
        return result;
    }
public:
    // contactId identifies a single attack collision or one individual bolt. A
    // marked catch awards one live charge, even if the two hands overlap it.
    int receive(uint64_t contactId,BodyPart location,const std::string& move,Defence defence,
                size_t hand=0,bool markedBolt=false,int* absorbed=nullptr,bool charted=false,double chartReturnWindow=0) {
        if(absorbed)*absorbed=0;
        if (hp<=0 || !player.champion.alive() || (move!="attack" && move!="counter")) return 0;
        const auto& source=enemy.at("actions").at(move);
        const auto& weapon=player.weapon(hand);
        if (!incomingContacts.insert(contactId).second) return 0;
        if (defence==Defence::Dodge) return 0;
        const std::string response=source.at("response");
        if (!weapon.empty()) {
            const auto& actions=player.balance.weapon(weapon).at("actions");
            bool parry=defence==Defence::MatchedGuard && (charted || response=="directional_guard") && actions.contains("guard");
            const auto& prior=charges[hand];
            bool hasCharge=prior && now<prior->until && prior->revision==player.equipmentRevision(hand);
            bool caught=defence==Defence::Catch && markedBolt && (charted || response=="intercept_and_return")
                        && actions.contains("intercept") && !hasCharge;
            if (parry||caught) {
                const auto& a=actions.at(parry?"guard":"intercept");
                player.champion.spendStamina(std::min(player.champion.stamina.current,a.at("stamina").get<int>()));
                practice(a);
                if (caught) {
                    ++opening;
                    marksLeft=0;
                    openUntil=now+std::max(chartReturnWindow,vr::cadence::answerWindow(enemy.at("riposteWindowSeconds").get<double>()));
                    charges[hand]=Charge{player.equipmentRevision(hand),opening,openUntil};
                }
                return 0;
            }
        }
        const std::string type=source.at("damageType");
        return player.champion.takeHit(location,damageType(type),source.at("power"),player.defence(location,type),absorbed);
    }

};

} // namespace vesper
