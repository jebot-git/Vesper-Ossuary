// Instance ownership for a spatial backpack, two hip sockets and the paper doll.
#pragma once
#include "encounter.hpp"
#include "vector.hpp"
#include <limits>

namespace vesper::vr {

enum class Place { Ground, Pack, Hand, Hip, Worn, LanternHook };
struct Location {
    Place place=Place::Ground;
    int slot=0;
    iron::Vec3 position{};
};
enum class Kind { Weapon, Armour, Item };
struct Item {
    uint64_t id;
    std::string key;
    Location location;
};
struct ItemDef {
    Kind kind;
    std::string asset;
    double kg;
    std::optional<BodyPart> body;
    bool twoHanded=false;
    int pockets=0;
    bool hasLanternBail=false;
};

class Inventory {
public:
    static constexpr int maxSlots=24;
    Inventory(const std::filesystem::path& root,Adventurer& actor):player(actor) {
        const auto weapons=Json::parse(std::ifstream(root/"combat/player-weapons.json"));
        for (const auto& [key,profile]:weapons.at("weapons").items()) {
            definitions.emplace(key,ItemDef{Kind::Weapon,profile.at("asset"),player.balance.weapon(key).at("weightKg"),
                                {},!profile.at("contacts").at("supportGrip").is_null()});
        }
        const auto armour=Json::parse(std::ifstream(root/"armour/catalog.json"));
        for (const auto& [set,entry]:armour.at("sets").items()) {
            for (int i=0;i<int(slotNames.size());++i) {
                auto region=static_cast<BodyPart>(i);
                const auto& piece=player.balance.piece(set,region);
                const auto& weightClass=entry.at("weightClass");
                int pockets=0;
                if (region==BodyPart::Body && weightClass!="plate") pockets=weightClass=="leather"?2:1;
                if (region==BodyPart::Legs && weightClass=="leather") pockets=1;
                if (region==BodyPart::Body && (set=="rook_courier" || set=="ash_physician")) ++pockets;
                definitions.emplace(set+"/"+slotNames[i],ItemDef{Kind::Armour,piece.at("asset"),
                                    piece.at("weightKg"),region,false,pockets});
            }
        }
        const std::map<std::string,double> pickupMass{{"incense_cone",.05},{"mourning_coin",.02},
            {"pilgrim_lantern",1.1},{"salt_purse",.35},{"suture_spool",.08},{"wax_pass",.04},
            {"lancet_key",.12},{"mercy_phial",.18},{"wake_register",.8}};
        const auto roster=Json::parse(std::ifstream(root/"review/catalog.json"));
        for (const auto& [key,entry]:roster.items()) if (entry.at("role")=="inventory") {
            definitions.emplace(key,ItemDef{Kind::Item,entry.at("file"),pickupMass.at(key),{},false,0,key=="pilgrim_lantern"});
        }
        restore(actor.save());
    }
    Inventory(const Inventory&)=delete;
    Inventory& operator=(const Inventory&)=delete;

    const std::map<uint64_t,Item>& items() const { return objects; }
    const ItemDef& definition(const std::string& key) const { return definitions.at(key); }
    uint64_t at(Place place,int slot) const {
        if (place!=Place::Ground) for (const auto& [id,item]:objects)
            if (item.location.place==place && item.location.slot==slot) return id;
        return 0;
    }
    int capacity() const {
        int slots=4+player.champion.effectiveStrength()/10+player.champion.attributes.dexterity/25;
        for (const auto& [id,item]:objects)
            if (item.location.place==Place::Worn) slots+=definition(item.key).pockets;
        return std::clamp(slots,4,maxSlots);
    }
    double carriedKg() const {return player.carriedKg();}
    uint64_t spawn(const std::string& key,iron::Vec3 groundPosition) {
        const auto destination=Location{Place::Ground,0,groundPosition};
        if (!fits(definition(key),destination)) throw std::invalid_argument("Invalid ground position");
        const uint64_t id=objects.empty()?1:objects.rbegin()->first+1;
        if (!id) throw std::overflow_error("Inventory instance IDs exhausted");
        objects.emplace(id,Item{id,key,destination});
        return id;
    }
    bool consumeHeld(int hand,uint64_t expected) {
        if(!expected || at(Place::Hand,hand)!=expected || definition(objects.at(expected).key).kind!=Kind::Item)return false;
        const std::array oldHands={at(Place::Hand,0),at(Place::Hand,1)};
        objects.erase(expected);syncEquipment(player,objects,oldHands);
        return true;
    }
    bool stash(uint64_t id) {
        const auto found=objects.find(id);
        if (found==objects.end()) return false;
        if (found->second.location.place==Place::Pack) return true;
        for (int i=0;i<capacity();++i)
            if (!at(Place::Pack,i)) return move(id,{Place::Pack,i});
        return false;
    }

    // A failed transfer leaves both objects and all active weapon revisions intact.
    bool move(uint64_t id,Location to) {
        auto found=objects.find(id);
        if (found==objects.end()) return false;
        auto& item=found->second;
        if (!fits(definition(item.key),to)) return false;
        if (to.place!=Place::Ground) to.position={};
        const Location from=item.location;
        if(from.place==Place::Ground && to.place==Place::Ground){
            item.location=to;
            return true;
        }
        const auto occupied=at(to.place,to.slot);
        if (occupied==id) return true;
        if (occupied && to.place==Place::Hand) return false;
        Item* displaced=occupied?&objects.at(occupied):nullptr;
        if (displaced && !fits(definition(displaced->key),from)) return false;

        const std::array oldHands={at(Place::Hand,0),at(Place::Hand,1)};
        const int before=packCount();
        item.location=to;
        if (displaced) displaced->location=from;
        const int slots=capacity();
        // Preserve old overflows after wounds or an equipment change. No new
        // item can enter a locked cell or increase an already overfull pack.
        const bool locked=(to.place==Place::Pack && to.slot>=slots) ||
                          (displaced && from.place==Place::Pack && from.slot>=slots);
        const int after=packCount();
        if (locked || (after>before && after>slots) || !viableHands(objects)) {
            item.location=from;
            if (displaced) displaced->location=to;
            return false;
        }
        syncEquipment(player,objects,oldHands);
        return true;
    }

    Json save() const {
        Json rows=Json::array();
        for (const auto& [id,item]:objects) {
            const auto& loc=item.location;
            rows.push_back({{"id",id},{"key",item.key},{"place",placeName(loc.place)},{"slot",loc.slot},
                            {"position",{loc.position.x,loc.position.y,loc.position.z}}});
        }
        return {{"version",2},{"champion",player.champion.save()},{"items",std::move(rows)}};
    }
    void restore(const Json& doc) {
        std::map<uint64_t,Item> restored;
        auto champion=Champion::load(doc.at("champion"));
        if (doc.at("version")==1) {
            const auto old=Adventurer::load(player.balance,doc);
            for (int i=0;i<int(slotNames.size());++i) {
                auto set=doc.at("worn").at(i).get<std::string>();
                if (!set.empty()) appendLegacy(restored,set+"/"+slotNames[i],{Place::Worn,i});
            }
            for (int i=0;i<2;++i) {
                const auto& key=old.weapon(i);
                if (key.empty()) continue;
                bool conflict=i==1 && !old.weapon(0).empty() &&
                              (definition(key).twoHanded || definition(old.weapon(0)).twoHanded);
                appendLegacy(restored,key,{conflict?Place::Hip:Place::Hand,i});
            }
        } else if (doc.at("version")==2) {
            if (!doc.at("items").is_array()) throw std::invalid_argument("Invalid inventory list");
            std::set<std::pair<Place,int>> occupied;
            for (const auto& row:doc.at("items")) {
                const auto& idValue=row.at("id");
                if (!idValue.is_number_unsigned() && !(idValue.is_number_integer() && idValue.get<int64_t>()>0))
                    throw std::invalid_argument("Invalid item instance ID");
                auto id=idValue.get<uint64_t>();
                const auto& pos=row.at("position");
                const auto& slot=row.at("slot");
                if (!pos.is_array() || pos.size()!=3 || !slot.is_number_integer() || slot<0 || slot>=maxSlots)
                    throw std::invalid_argument("Invalid inventory location");
                Location loc{parsePlace(row.at("place")),slot.get<int>(),{pos.at(0),pos.at(1),pos.at(2)}};
                auto key=row.at("key").get<std::string>();
                if (!id || !fits(definition(key),loc) || (loc.place!=Place::Ground && !occupied.emplace(loc.place,loc.slot).second)
                    || !restored.emplace(id,Item{id,key,loc}).second)
                    throw std::invalid_argument("Invalid inventory item or duplicate location");
            }
        } else throw std::invalid_argument("Unsupported inventory version");

        if (!viableHands(restored)) throw std::invalid_argument("Conflicting held weapons");
        // Validate and prepare every derived stat and equipment key before
        // publishing either the champion or its instance ledger.
        Adventurer staged=player;
        for (int hand=0;hand<2;++hand) staged.wield(hand,"");
        syncEquipment(staged,restored,{});
        objects.swap(restored);
        player.champion=champion;
        player.held.swap(staged.held);
        player.worn.swap(staged.worn);
        player.revision=staged.revision;
        player.looseGearKg=staged.looseGearKg;
    }

private:
    Adventurer& player;
    std::map<std::string,ItemDef> definitions;
    std::map<uint64_t,Item> objects;

    static bool fits(const ItemDef& def,Location loc) {
        if (loc.slot<0 || !std::isfinite(loc.position.x) || !std::isfinite(loc.position.y) ||
            !std::isfinite(loc.position.z)) return false;
        switch (loc.place) {
        case Place::Ground: return loc.slot==0;
        case Place::Pack: return loc.slot<maxSlots;
        case Place::Hand: return loc.slot<2;
        case Place::Hip: return loc.slot<2 && def.kind==Kind::Weapon;
        case Place::LanternHook: return loc.slot==0 && def.hasLanternBail;
        case Place::Worn: return def.body && loc.slot==static_cast<int>(*def.body);
        }
        return false;
    }
    bool viableHands(const std::map<uint64_t,Item>& ledger) const {
        bool wielded=false,requiresSupport=false;
        for (const auto& [id,item]:ledger) if (item.location.place==Place::Hand) {
            const auto& def=definition(item.key);
            if (def.kind!=Kind::Weapon) continue;
            if (wielded && (requiresSupport || def.twoHanded)) return false;
            wielded=true;
            requiresSupport=def.twoHanded;
        }
        return true;
    }
    int packCount() const {
        return std::count_if(objects.begin(),objects.end(),[](const auto& pair){
            return pair.second.location.place==Place::Pack;
        });
    }
    void syncEquipment(Adventurer& actor,const std::map<uint64_t,Item>& ledger,
                       std::array<uint64_t,2> oldHands) const {
        std::array<const Item*,2> wielded{};
        std::array<std::string,4> worn{};
        double looseKg=0;
        for (const auto& [id,item]:ledger) {
            const auto& loc=item.location;
            if (loc.place==Place::Ground) continue;
            const auto& def=definition(item.key);
            if (loc.place==Place::Hand && def.kind==Kind::Weapon) wielded.at(loc.slot)=&item;
            else if (loc.place==Place::Worn) worn.at(loc.slot)=item.key.substr(0,item.key.find('/'));
            else looseKg+=def.kg;
        }
        for (size_t i=0;i<wielded.size();++i) {
            const auto* weapon=wielded[i];
            if (weapon && oldHands[i]!=weapon->id && actor.weapon(i)==weapon->key) actor.wield(i,"");
            actor.wield(i,weapon?weapon->key:"");
        }
        for (size_t i=0;i<worn.size();++i) actor.wear(static_cast<BodyPart>(i),worn[i]);
        actor.looseGearKg=looseKg;
    }
    static void appendLegacy(std::map<uint64_t,Item>& output,const std::string& key,Location loc) {
        const uint64_t id=output.size()+1;
        output.emplace(id,Item{id,key,loc});
    }
    static constexpr std::array<const char*,6> places{"ground","pack","hand","hip","worn","lantern_hook"};
    static const char* placeName(Place place) { return places.at(static_cast<size_t>(place)); }
    static Place parsePlace(const std::string& name) {
        const auto it=std::find(places.begin(),places.end(),name);
        if (it==places.end()) throw std::invalid_argument("Unknown inventory location");
        return static_cast<Place>(it-places.begin());
    }
};
} // namespace vesper::vr
