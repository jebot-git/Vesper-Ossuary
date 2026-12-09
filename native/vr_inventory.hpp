// Instance ownership for a spatial backpack, two hip sockets and the paper doll.
#pragma once
#include "encounter.hpp"
#include "vector.hpp"
#include <limits>
#include <numeric>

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
    bool chambered=true;
    std::vector<Ammo> magazine; // Next round at the front, top-offs at the back.
    bool incensed=false;
    int durability=100;
    bool breechOpen=false;
    bool carriedOnly=false;
    int cylinderIndex=0;
    int spent=0;
    bool headAhead=false; // The next queued round is one physical chamber ahead.
};
struct ItemDef {
    Kind kind;
    std::string asset;
    double kg;
    std::optional<BodyPart> body;
    bool twoHanded=false;
    int pockets=0;
    bool hasLanternBail=false;
    std::string name, description;
    int magazineCapacity=0;
    bool cylinder=false;
    bool pistol=false;
};

class Inventory {
public:
    static constexpr int maxSlots=24;
    static bool leverRifle(std::string_view key){
        return key=="dolmen_oracle" || key=="abbey_positive" || key=="chimes_of_ice" ||
               key=="comet_brood" || key=="triune_obelisk" || key=="rook_of_frost";
    }
    static bool retired(std::string_view key){
        static constexpr std::string_view legacyKeys[]{
#include "../combat/retired-pickups.inc"
        };
        for (auto legacy : legacyKeys) if (key==legacy) return true;
        return false;
    }
    Inventory(const std::filesystem::path& root,Adventurer& actor):player(actor) {
        const auto roster=Json::parse(std::ifstream(root/"review/catalog.json"));
        const auto weapons=Json::parse(std::ifstream(root/"combat/player-weapons.json"));
        for (const auto& [key,profile]:weapons.at("weapons").items()) {
            if (!profile.value("available",true)) {
                replacements.emplace(key,profile.at("role")=="ranged"?"baroness_glass":"sainted_sabre");
                continue;
            }
            const auto& stats=player.balance.weapon(key);
            const bool support=!profile.at("contacts").at("supportGrip").is_null();
            const auto& action=stats.at("actions").at(profile.at("role")=="ranged"?"fire":"strike");
            const auto capacity=profile.contains("feed")?profile.at("feed").at("capacity").get<int>():0;
            const bool isPistol=profile.at("family")=="pistol";
            const bool isCylinder=isPistol || leverRifle(key);
            const auto description=profile.at("family").get<std::string>()+". "+
                (support?"Two hand grip. ":"One hand grip. ")+action.at("damageType").get<std::string>()+" power "+std::to_string(action.at("power").get<int>())+".";
            const auto detail=description+(isCylinder?" Capacity "+std::to_string(capacity)+".":"");
            definitions.emplace(key,ItemDef{Kind::Weapon,profile.at("asset"),stats.at("weightKg"),{},support,0,false,
                                            profile.value("displayName",roster.at(key).at("name").get<std::string>()),detail,
                                            capacity,isCylinder,isPistol});
        }
        const auto armour=Json::parse(std::ifstream(root/"armour/catalog.json"));
        for (const auto& [set,entry]:armour.at("sets").items()) {
            if (!entry.value("available",true)) { armourReplacements.emplace(set,"candle_novice"); continue; }
            for (int i=0;i<int(slotNames.size());++i) {
                auto region=static_cast<BodyPart>(i);
                const auto& piece=player.balance.piece(set,region);
                const auto& weightClass=entry.at("weightClass");
                int pockets=0;
                if (region==BodyPart::Body) pockets=2;
                auto name=entry.at("name").get<std::string>()+" "+slotNames[i];
                const auto& ward=piece.at("defence");
                auto rating=[&](const char* type){return std::to_string(ward.at(type).get<int>());};
                auto description=weightClass.get<std::string>()+" Guard "+rating("physical")+". Fire "+rating("fire")+
                    " Magic "+rating("magic")+" Poison "+rating("poison")+".";
                if(pockets)description+=" Pockets "+std::to_string(pockets)+".";
                definitions.emplace(set+"/"+slotNames[i],ItemDef{Kind::Armour,piece.at("asset"),
                                    piece.at("weightKg"),region,false,pockets,false,name,description});
            }
        }
        const std::map<std::string,double> pickupMass{{"incense_cone",.05},
            {"sharpening_stone",.14},{"armour_patchwork",.06},{"pilgrim_lantern",1.1},{"salt_purse",.35},{"suture_spool",.08},
            {"mercy_phial",.18}};
        const std::map<std::string,std::string> effects{
            {"sharpening_stone","Touch to worn melee gear. Trigger to hone."},
            {"armour_patchwork","Touch to damaged armour. Trigger to mend."},
            {"incense_cone","Seat in a lantern cup. Its warm smoke guides this floor."},
            {"pilgrim_lantern","Casts a focused watch beam."},{"salt_purse","Eat to purge venom and restore food."},
            {"suture_spool","Trigger to bind one wound. Reusable."},
            {"mercy_phial","Blue light. Drink to heal and hydrate. Tip over chest to douse fire."}
        };
        for (const auto& [key,entry]:roster.items()) if (entry.at("role")=="inventory" && !retired(key)) {
            definitions.emplace(key,ItemDef{Kind::Item,entry.at("file"),pickupMass.at(key),{},false,0,key=="pilgrim_lantern",
                                            entry.at("name"),effects.at(key)});
        }
        for(const auto& load:loads){
            std::string effect=std::string(load.name)=="heavy"?"Heavy charge boosts power. ":
                load.element?std::string(load.element)+" charge. ":"Keeps the weapon's effect. ";
            definitions.emplace(load.casket,ItemDef{Kind::Item,"player/munition-casket.glb",.16,{},false,0,false,
                                load.label,effect+"Pour into its matching waist pocket."});
        }
        restore(actor.save());
    }
    Inventory(const Inventory&)=delete;
    Inventory& operator=(const Inventory&)=delete;

    const std::map<uint64_t,Item>& items() const { return objects; }
    const std::map<std::string,ItemDef>& itemDefinitions() const { return definitions; }
    const ItemDef& definition(const std::string& key) const { return definitions.at(key); }
    uint64_t at(Place place,int slot) const {
        if (place!=Place::Ground) for (const auto& [id,item]:objects)
            if (item.location.place==place && item.location.slot==slot) return id;
        return 0;
    }
    size_t countAt(Place place,int slot) const {
        size_t n=0;
        for (const auto& [id,item]:objects)
            if (item.location.place==place && item.location.slot==slot) ++n;
        return n;
    }
    bool hasDuplicateSlots() const {
        std::set<std::pair<Place,int>> seen;
        for (const auto& [id,item]:objects) {
            const auto& loc=item.location;
            if (!fits(definition(item.key),loc)) return true;
            if (loc.place!=Place::Ground && !seen.emplace(loc.place,loc.slot).second) return true;
        }
        return false;
    }
    int holsterWeaponCount() const {
        int n=0;
        for (const auto& [id,item]:objects)
            if (item.location.place==Place::Hip) ++n;
        return n;
    }
    int activeWeaponCount() const {
        int n=0;
        for (const auto& [id,item]:objects) {
            const auto& loc=item.location;
            if (loc.place==Place::Hip) ++n;
            else if (loc.place==Place::Hand && definition(item.key).kind==Kind::Weapon && !item.carriedOnly) ++n;
        }
        return n;
    }
    std::optional<int> freeHolsterSlot() const {
        for (int s=0;s<2;++s) if (!at(Place::Hip,s)) return s;
        return {};
    }
    bool erase(uint64_t id) {
        const auto found=objects.find(id);
        if (found==objects.end()) return false;
        const std::array oldHands={at(Place::Hand,0),at(Place::Hand,1)};
        objects.erase(found);
        syncEquipment(player,objects,oldHands);
        return true;
    }
    std::string chestEquipment(uint32_t roll,bool armour) const {
        const auto kind=armour?Kind::Armour:Kind::Weapon;
        // Keep each equipment class equally likely despite the four separate
        // pieces in each suit. Definitions are ordered by stable catalogue ID.
        const auto count=std::count_if(definitions.begin(),definitions.end(),
            [&](const auto& entry){return entry.second.kind==kind;});
        if(!count)throw std::logic_error("Empty chest equipment catalogue");
        auto index=roll%count;
        for(const auto& [key,def]:definitions)if(def.kind==kind && index--==0)return key;
        throw std::logic_error("Empty chest equipment catalogue");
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
        objects.emplace(id,Item{id,key,destination,true,std::vector<Ammo>(definition(key).magazineCapacity,Ammo::Plain)});
        return id;
    }
    // Each dose occupies one place in the champion's provision allowance,
    // including a dose in either hand. A cache on the floor is unowned.
    static constexpr int provisionLimit=3;
    bool provisionFull(const std::string& key) const {
        if(key!="salt_purse" && key!="mercy_phial")return false;
        return std::count_if(objects.begin(),objects.end(),[&](const auto& entry){
            return entry.second.key==key && entry.second.location.place!=Place::Ground;
        })>=provisionLimit;
    }
    static constexpr int pouchLimit=120,boxSize=6;
    int stock(Ammo type)const{return pouch.at(size_t(type));}
    // Rhythm prototype removes starter bullets/cartridge caskets from backpack & waist pouch.
    void stripStarterBullets(){
        const std::array oldHands={at(Place::Hand,0),at(Place::Hand,1)};
        bool erased=false;
        for(auto it=objects.begin();it!=objects.end();){
            if(boxLoad(it->second.key).has_value()){it=objects.erase(it);erased=true;}
            else ++it;
        }
        pouch.fill(0);
        if(erased)syncEquipment(player,objects,oldHands);
    }
    bool emptyCasket(int hand){
        const auto id=at(Place::Hand,hand);
        if(!id)return false;
        const auto kind=boxLoad(objects.at(id).key);
        if(!kind || std::accumulate(pouch.begin(),pouch.end(),0)>pouchLimit-boxSize)return false;
        if(!consumeHeld(hand,id))return false;
        pouch[size_t(*kind)]+=boxSize;
        return true;
    }
    std::optional<Ammo> shoulderLoad()const{
        for(size_t i=0;i<pouch.size();++i)if(pouch[i]>0)return Ammo(i);
        return {};
    }
    void openFeed(uint64_t id){
        auto& item=objects.at(id);
        item.breechOpen=true;item.chambered=false;
    }
    void closeFeed(uint64_t id){objects.at(id).breechOpen=false;}
    bool emptyCylinder(uint64_t id){
        auto& item=objects.at(id);
        if(!definition(item.key).cylinder || !item.breechOpen || item.magazine.empty())return false;
        item.magazine.clear();return true;
    }
    bool cycleStack(uint64_t id){
        auto& item=objects.at(id);
        const auto& def=definition(item.key);
        if(leverRifle(item.key)){
            // Revolving lever-action rifles rotate & chamber via lever pump ONLY while cylinder is closed.
            if(item.breechOpen || def.magazineCapacity<=1)return false;
            if(item.chambered){
                if(!item.magazine.empty())item.magazine.erase(item.magazine.begin());
                item.chambered=false;
                item.spent=std::min(item.spent+1,def.magazineCapacity-int(item.magazine.size()));
                item.headAhead=true;
            }
            if(item.magazine.empty())return false;
            return cock(id);
        }
        if(def.cylinder || def.magazineCapacity<=1)return false;
        if(item.chambered)item.magazine.erase(item.magazine.begin());
        if(item.magazine.empty())openFeed(id);
        else{closeFeed(id);cock(id);}
        return true;
    }
    bool loadAccessible(uint64_t id,bool requireCylinderBreech=false)const{
        const auto& item=objects.at(id);
        const auto& def=definition(item.key);
        if(requireCylinderBreech && def.cylinder)return item.breechOpen;
        return item.breechOpen || (!def.cylinder && (def.magazineCapacity==1 || !item.magazine.empty()));
    }
    bool seatFromPouch(uint64_t id,Ammo type,bool requireCylinderBreech=false){
        if(!loadAccessible(id,requireCylinderBreech) || !stock(type) || !insertRound(id,type))return false;
        --pouch[size_t(type)];
        return true;
    }
    bool insertRound(uint64_t id,Ammo type){
        auto& item=objects.at(id);
        if(int(item.magazine.size())>=definition(item.key).magazineCapacity)return false;
        item.magazine.push_back(type);
        if(item.spent>0)--item.spent;
        return true;
    }
    bool cock(uint64_t id){
        auto& item=objects.at(id);
        if(item.breechOpen || item.magazine.empty() || item.chambered)return false;
        item.chambered=true;
        if(definition(item.key).cylinder && item.headAhead)
            item.cylinderIndex=(item.cylinderIndex+1)%definition(item.key).magazineCapacity;
        item.headAhead=false;
        return true;
    }
    void discharge(uint64_t id){
        auto& item=objects.at(id);
        if(!item.chambered || item.magazine.empty())throw std::logic_error("Dry discharge");
        item.magazine.erase(item.magazine.begin());item.chambered=false;
        if(definition(item.key).cylinder){
            item.spent=std::min(item.spent+1,definition(item.key).magazineCapacity-int(item.magazine.size()));
            item.headAhead=true;
        }
    }
    bool repairable(uint64_t id,Kind kind)const{
        const auto found=objects.find(id);
        if(found==objects.end())return false;
        const auto& def=definition(found->second.key);
        return def.kind==kind && (kind==Kind::Armour || (kind==Kind::Weapon && def.magazineCapacity==0));
    }
    bool repair(uint64_t id,Kind kind,int points=100){
        if(points<=0 || !repairable(id,kind) || objects.at(id).durability==100)return false;
        changeDurability(objects.at(id),std::min(points,100));
        return true;
    }
    void abrade(uint64_t id,int points){
        if(points>0 && (repairable(id,Kind::Armour) || repairable(id,Kind::Weapon)))
            changeDurability(objects.at(id),-std::min(points,100));
    }
    bool fieldRepair(int hand,uint64_t id){
        const auto tool=at(Place::Hand,hand);
        if(!tool)return false;
        const auto& key=objects.at(tool).key;
        if(key!="armour_patchwork" && key!="sharpening_stone")return false;
        if(!repair(id,key=="armour_patchwork"?Kind::Armour:Kind::Weapon,40))return false;
        return consumeHeld(hand,tool);
    }
    bool consumeHeld(int hand,uint64_t expected) {
        if(!expected || at(Place::Hand,hand)!=expected || definition(objects.at(expected).key).kind!=Kind::Item)return false;
        const std::array oldHands={at(Place::Hand,0),at(Place::Hand,1)};
        objects.erase(expected);syncEquipment(player,objects,oldHands);
        return true;
    }
    bool loadIncense(uint64_t lantern,uint64_t cone){
        auto light=objects.find(lantern),fuel=objects.find(cone);
        if(light==objects.end() || light->second.key!="pilgrim_lantern" || light->second.incensed ||
           fuel==objects.end() || fuel->second.key!="incense_cone")return false;
        const auto oldHands=std::array{at(Place::Hand,0),at(Place::Hand,1)};
        light->second.incensed=true;
        objects.erase(fuel);
        syncEquipment(player,objects,oldHands);
        return true;
    }
    void expireIncense(){
        for(auto& [id,item]:objects)item.incensed=false;
    }
    // A floor pickup can be carried to storage even when the two weapons
    // cannot be wielded together. Drawing from a holster still equips it.
    bool pickUp(uint64_t id,int hand){
        auto it=objects.find(id);
        if(it==objects.end() || it->second.location.place!=Place::Ground || at(Place::Hand,hand))return false;
        if(move(id,{Place::Hand,hand}))return true;
        auto& item=it->second;
        if(definition(item.key).kind!=Kind::Weapon)return false;
        item.carriedOnly=true;
        if(move(id,{Place::Hand,hand}))return true;
        item.carriedOnly=false;
        return false;
    }
    bool stash(uint64_t id) {
        const auto found=objects.find(id);
        if (found==objects.end()) return false;
        if (found->second.location.place==Place::Pack) return true;
        if(found->second.location.place==Place::Hand && emptyCasket(found->second.location.slot))return true;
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
        if(to.place==Place::Pack && from.place==Place::Hand && emptyCasket(from.slot))return true;
        const auto occupied=at(to.place,to.slot);
        if (occupied==id) return true;
        if (occupied && to.place==Place::Hand) return false;
        Item* displaced=occupied?&objects.at(occupied):nullptr;
        if (displaced && !fits(definition(displaced->key),from)) return false;

        const std::array oldHands={at(Place::Hand,0),at(Place::Hand,1)};
        if(from.place==Place::Ground && to.place!=Place::Ground &&
           (!displaced || displaced->key!=item.key) && provisionFull(item.key))return false;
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
        if(to.place!=Place::Hand)item.carriedOnly=false;
        if(displaced && from.place!=Place::Hand)displaced->carriedOnly=false;
        syncEquipment(player,objects,oldHands);
        return true;
    }

    Json save() const {
        Json rows=Json::array();
        for (const auto& [id,item]:objects) {
            const auto& loc=item.location;
            rows.push_back({{"id",id},{"key",item.key},{"place",placeName(loc.place)},{"slot",loc.slot},
                            {"position",{loc.position.x,loc.position.y,loc.position.z}}});
            // Legacy unprimed weapons had no reserve. Record every new unprimed magazine.
            if(item.key=="condemned_visage" || item.key=="vesper_bellows" || int(item.magazine.size())!=definition(item.key).magazineCapacity || !item.chambered)
                rows.back()["rounds"]=item.magazine.size();
            if(std::any_of(item.magazine.begin(),item.magazine.end(),[](Ammo a){return a!=Ammo::Plain;})){
                auto& saved=rows.back()["loads"]=Json::array();
                for(auto a:item.magazine)saved.push_back(loadType(a).name);
            }
            if(item.carriedOnly)rows.back()["carriedOnly"]=true;
            if(item.breechOpen)rows.back()["breechOpen"]=true;
            if(item.spent)rows.back()["spent"]=item.spent;
            if(item.cylinderIndex)rows.back()["cylinderIndex"]=item.cylinderIndex;
            if(definition(item.key).cylinder)rows.back()["headAhead"]=item.headAhead;
            if(!item.chambered)rows.back()["chambered"]=false;
            if(item.durability!=100)rows.back()["durability"]=item.durability;
            if(item.incensed)rows.back()["incensed"]=true;
        }
        return {{"version",2},{"champion",player.champion.save()},{"items",std::move(rows)},
                {"shotPouch",{{"stock",pouch},{"selected",loadType(shoulderLoad().value_or(Ammo::Plain)).name}}}};
    }
    void restore(const Json& doc) {
        std::map<uint64_t,Item> restored;
        auto supply=initialPouch;
        if(doc.contains("shotPouch")){
            const auto& saved=doc.at("shotPouch");
            const auto& stock=saved.at("stock");
            if(!stock.is_array() || stock.size()!=supply.size())throw std::invalid_argument("Invalid cartridge purse");
            for(size_t i=0;i<supply.size();++i){
                if(!stock[i].is_number_integer() || stock[i]<0 || stock[i]>4096)
                    throw std::invalid_argument("Invalid cartridge stock");
                supply[i]=stock[i].get<int>();
            }
            const int total=std::accumulate(supply.begin(),supply.end(),0);
            if(total>4096)throw std::invalid_argument("Cartridge purse over capacity");
        }
        auto champion=Champion::load(doc.at("champion"));
        if (doc.at("version")==1) {
            const auto old=Adventurer::load(player.balance,doc);
            for (int i=0;i<int(slotNames.size());++i) {
                auto set=doc.at("worn").at(i).get<std::string>();
                if (auto it=armourReplacements.find(set);it!=armourReplacements.end()) set=it->second;
                if (!set.empty()) appendLegacy(restored,set+"/"+slotNames[i],{Place::Worn,i});
            }
            for (int i=0;i<2;++i) {
                auto key=old.weapon(i);
                if (key.empty()) continue;
                if (auto it=replacements.find(key);it!=replacements.end()) key=it->second;
                bool conflict=i==1 && !old.weapon(0).empty() &&
                              (definition(key).twoHanded || (replacements.count(old.weapon(0))==0 && definition(old.weapon(0)).twoHanded));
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
                if(retired(row.at("key").get_ref<const std::string&>()))continue;
                const auto& pos=row.at("position");
                const auto& slot=row.at("slot");
                if (!pos.is_array() || pos.size()!=3 || !slot.is_number_integer() || slot<0 || slot>=maxSlots)
                    throw std::invalid_argument("Invalid inventory location");
                Location loc{parsePlace(row.at("place")),slot.get<int>(),{pos.at(0),pos.at(1),pos.at(2)}};
                auto key=row.at("key").get<std::string>();
                const bool migrated=replacements.count(key)!=0;
                if (migrated) key=replacements.at(key);
                if (const auto slash=key.find('/');slash!=std::string::npos) {
                    if (auto it=armourReplacements.find(key.substr(0,slash));it!=armourReplacements.end())
                        key=it->second+key.substr(slash);
                }
                const bool incensed=row.value("incensed",false);
                if(incensed && key!="pilgrim_lantern")throw std::invalid_argument("Incense requires a lantern");
                const bool cocked=row.value("chambered",true);
                const int capacity=definition(key).magazineCapacity;
                const bool shrinkMigration=(key=="condemned_visage" || key=="pilgrims_compass");
                const int legacyMax=(key=="condemned_visage" || key=="pilgrims_compass")?6:capacity;
                const int legacyCapacity=(key=="condemned_visage" || key=="vesper_bellows")?4:capacity;
                auto roundsValue=row.value("rounds",Json(cocked?legacyCapacity:0));
                bool migratedRounds=false;
                if(shrinkMigration && roundsValue.is_number_integer() && roundsValue.get<int>()>capacity){
                    const auto oldCount=roundsValue.get<int>();
                    if(oldCount>legacyMax)throw std::invalid_argument("Invalid legacy ammunition count");
                    const auto& oldLoads=row.value("loads",Json::array());
                    if(!oldLoads.empty() && (!oldLoads.is_array() || oldLoads.size()!=size_t(oldCount)))
                        throw std::invalid_argument("Invalid mixed magazine");
                    for(int i=capacity;i<oldCount;++i){
                        const auto type=oldLoads.empty()?Ammo::Plain:readLoad(oldLoads.at(i).get_ref<const std::string&>());
                        ++supply[size_t(type)];
                    }
                    roundsValue=capacity;
                    migratedRounds=true;
                }
                if (migrated && roundsValue.is_number_integer()) roundsValue=std::clamp(roundsValue.get<int>(),0,capacity);
                if(!roundsValue.is_number_integer() || roundsValue<0 || roundsValue>capacity ||
                    (capacity && cocked && roundsValue==0))
                    throw std::invalid_argument("Invalid ammunition count");
                std::vector<Ammo> magazine(roundsValue.get<int>(),Ammo::Plain);
                if(row.contains("loads")){
                    const auto& types=row.at("loads");
                    if(!types.is_array() || (!migrated && !migratedRounds && types.size()!=magazine.size()) || ((migrated || migratedRounds) && types.size()<magazine.size()))throw std::invalid_argument("Invalid mixed magazine");
                    for(size_t i=0;i<magazine.size();++i)magazine[i]=readLoad(types[i].get_ref<const std::string&>());
                }
                if (!id || !fits(definition(key),loc) || (loc.place!=Place::Ground && !occupied.emplace(loc.place,loc.slot).second)
                    || !restored.emplace(id,Item{id,key,loc,cocked,std::move(magazine),incensed}).second)
                    throw std::invalid_argument("Invalid inventory item or duplicate location");
                const bool opened=row.value("breechOpen",false);
                if(opened && ((!definition(key).cylinder && capacity<=1) || cocked))throw std::invalid_argument("Invalid open feed");
                restored.at(id).breechOpen=opened;
                const int spent=row.value("spent",0);
                if(spent<0 || spent>capacity-int(restored.at(id).magazine.size()) || (spent && !definition(key).cylinder))
                    throw std::invalid_argument("Invalid spent cartridge count");
                restored.at(id).spent=spent;
                const bool headAhead=row.value("headAhead",!cocked && spent>0);
                if(headAhead && (!definition(key).cylinder || cocked))throw std::invalid_argument("Invalid cylinder queue position");
                restored.at(id).headAhead=headAhead;
                int cylinderIndex=row.value("cylinderIndex",0);
                if(shrinkMigration && cylinderIndex>=capacity && cylinderIndex<legacyMax)cylinderIndex%=capacity;
                if(cylinderIndex<0 || (cylinderIndex && (!definition(key).cylinder || cylinderIndex>=capacity)))throw std::invalid_argument("Invalid cylinder index");
                restored.at(id).cylinderIndex=cylinderIndex;
                const bool carried=row.value("carriedOnly",false);
                if(carried && (loc.place!=Place::Hand || definition(key).kind!=Kind::Weapon))
                    throw std::invalid_argument("Invalid carried weapon");
                restored.at(id).carriedOnly=carried;
                if(row.contains("durability")){
                    const auto& value=row.at("durability");
                    const auto& def=definition(key);
                    if(!value.is_number_integer() || value<0 || value>100 ||
                       (def.kind!=Kind::Armour && !(def.kind==Kind::Weapon && !def.magazineCapacity)))
                        throw std::invalid_argument("Invalid equipment durability");
                    restored.at(id).durability=value.get<int>();
                }
            }
        } else throw std::invalid_argument("Unsupported inventory version");

        if (!viableHands(restored)) throw std::invalid_argument("Conflicting held weapons");
        // Validate and prepare every derived stat and equipment key before
        // publishing either the champion or its instance ledger.
        Adventurer staged=player;
        for (int hand=0;hand<2;++hand) staged.wield(hand,"");
        syncEquipment(staged,restored,{});
        pouch=supply;
        objects.swap(restored);
        player.champion=champion;
        player.held.swap(staged.held);
        player.worn.swap(staged.worn);
        player.armourCondition=staged.armourCondition;
        player.weaponCondition=staged.weaponCondition;
        player.revision=staged.revision;
        player.looseGearKg=staged.looseGearKg;
    }

private:
    static constexpr std::array<int,loads.size()> initialPouch{12,0,0,0,0};
    std::array<int,loads.size()> pouch=initialPouch;
    Adventurer& player;
    std::map<std::string,ItemDef> definitions;
    std::map<std::string,std::string> replacements;
    std::map<std::string,std::string> armourReplacements;
    std::map<uint64_t,Item> objects;

    static void reflectCondition(Adventurer& actor,const Item& item){
        const auto& loc=item.location;
        if(loc.place==Place::Worn)actor.armourCondition.at(loc.slot)=item.durability;
        if(loc.place==Place::Hand)actor.weaponCondition.at(loc.slot)=item.durability;
    }
    void changeDurability(Item& item,int delta){
        item.durability=std::clamp(item.durability+delta,0,100);
        reflectCondition(player,item);
    }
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
            if (def.kind!=Kind::Weapon || item.carriedOnly) continue;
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
        actor.armourCondition.fill(100);
        actor.weaponCondition.fill(100);
        for (const auto& [id,item]:ledger) {
            const auto& loc=item.location;
            if (loc.place==Place::Ground) continue;
            const auto& def=definition(item.key);
            reflectCondition(actor,item);
            if (loc.place==Place::Hand && def.kind==Kind::Weapon && !item.carriedOnly) wielded.at(loc.slot)=&item;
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
    void appendLegacy(std::map<uint64_t,Item>& output,const std::string& key,Location loc) {
        const uint64_t id=output.size()+1;
        output.emplace(id,Item{id,key,loc,true,std::vector<Ammo>(definition(key).magazineCapacity,Ammo::Plain)});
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
