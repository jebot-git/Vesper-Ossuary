#pragma once
#include "relic_weapons.hpp"
#include "vr_inventory.hpp"

namespace vesper::vr {
inline constexpr auto psxEnemyPath="prototypes/cc0_enemy_roster_psx";
inline constexpr auto psxPropPath="prototypes/psx_props_armour";
inline constexpr auto psxPickupPath="prototypes/psx_backpack_pickups";
inline constexpr auto psxDecorPath="prototypes/psx_decorations";
class PsxAssets {
    std::filesystem::path root;
    std::map<std::string,Json> enemyRows,propRows,pickupRows,decorRows;
    std::array<std::vector<std::string>,8> floors;
    std::array<std::vector<std::string>,8> floorDecors;
    std::vector<std::string> roamers;
    mutable std::map<std::string,RelicWeapon> enemies,props,pickups,decors;
    static Json manifest(const std::filesystem::path& path) {
        std::ifstream in(path);if(!in)throw std::runtime_error("Missing PSX manifest: "+path.string());
        return Json::parse(in);
    }
    static int parseFloorIndex(const Json& value) {
        if(value.is_number_integer()){
            const int f=value.get<int>();
            return (f>=1 && f<=8)?(f-1):-1;
        }
        if(value.is_string()){
            const auto s=value.get<std::string>();
            if(s.size()==7 && s.substr(0,6)=="Floor " && s[6]>='1' && s[6]<='8')return s[6]-'1';
        }
        return -1;
    }
    static const RelicWeapon& load(const std::filesystem::path& root,const char* package,
              const std::map<std::string,Json>& rows,std::map<std::string,RelicWeapon>& cache,
              const std::string& id,bool anchorAtGrip=true) {
        if(auto i=cache.find(id);i!=cache.end())return i->second;
        Json row=rows.at(id);const auto relative=std::filesystem::path(row.at("model").get<std::string>());
        if(relative.is_absolute() || relative.lexically_normal()!=relative || relative.empty() || *relative.begin()!="models" || relative.extension()!=".md3")throw std::runtime_error("Invalid PSX model path");
        if(!row.contains("skins"))row["skins"]=Json::array({row.at("skin")});
        if(!row.contains("clips")){
            row["clips"]={{"rest",{{"start",0},{"count",1}}}};
        }else if(row.at("clips").is_object()){
            Json normalized=Json::object();
            for(const auto& [clipName,clipVal]:row.at("clips").items()){
                if(clipVal.is_array() && clipVal.size()>=2){
                    normalized[clipName]={{"start",clipVal[0].get<int>()},{"count",clipVal[1].get<int>()}};
                }else{
                    normalized[clipName]=clipVal;
                }
            }
            row["clips"]=std::move(normalized);
        }
        return cache.try_emplace(id,root/package/relative,row,std::filesystem::path(package),anchorAtGrip).first->second;
    }
public:
    explicit PsxAssets(const std::filesystem::path& gameRoot):root(gameRoot){
        const auto enemyManifest=manifest(root/psxEnemyPath/"manifest.json");
        const auto propManifest=manifest(root/psxPropPath/"manifest.json");
        for(const auto& row:enemyManifest.at("enemies")){
            const auto id=row.at("id").get<std::string>();if(!enemyRows.emplace(id,row).second)throw std::runtime_error("Duplicate PSX enemy");
            const auto floor=row.at("floor").get<std::string>();
            if(floor=="Roamer")roamers.push_back(id);
            else if(floor.size()==7 && floor.substr(0,6)=="Floor " && floor[6]>='1' && floor[6]<='8')floors[floor[6]-'1'].push_back(id);
        }
        for(const auto& row:propManifest.at("entries")){
            const auto id=row.at("id").get<std::string>();if(!propRows.emplace(id,row).second)throw std::runtime_error("Duplicate PSX prop");
        }
        const auto packManifest=manifest(root/psxPickupPath/"manifest.json");
        for(const auto& row:packManifest.at("entries")){
            const auto id=row.at("id").get<std::string>();
            if(Inventory::retired(id))continue;
            if(!pickupRows.emplace(id,row).second)throw std::runtime_error("Duplicate PSX pickup: "+id);
        }
        const auto decorManifestPath=root/psxDecorPath/"manifest.json";
        if(std::filesystem::is_regular_file(decorManifestPath)){
            const auto decorManifest=manifest(decorManifestPath);
            const auto& list=decorManifest.contains("decorations")?decorManifest.at("decorations"):decorManifest.at("entries");
            for(const auto& row:list){
                const auto id=row.at("id").get<std::string>();
                if(!decorRows.emplace(id,row).second)throw std::runtime_error("Duplicate PSX decoration: "+id);
                const int floorIdx=parseFloorIndex(row.at("floor"));
                if(floorIdx>=0 && floorIdx<8)floorDecors[size_t(floorIdx)].push_back(id);
            }
        }
        for(const auto& floor:floors)if(floor.size()!=4)throw std::runtime_error("Invalid PSX floor roster");
        if(roamers.size()!=2)throw std::runtime_error("Invalid PSX roamers");
    }
    const std::string& enemyId(int floor,unsigned index)const {
        if(floor<0 || floor>=8)throw std::out_of_range("PSX floor");
        return index<4?floors[floor][index]:roamers[(index-4)%roamers.size()];
    }
    std::string enemyArchetype(const std::string& id)const {
        if(const auto i=enemyRows.find(id);i!=enemyRows.end()){
            if(const auto it=i->second.find("archetype");it!=i->second.end() && it->is_string())
                return it->get<std::string>();
            if(const auto it=i->second.find("build_path");it!=i->second.end() && it->is_string())
                return it->get<std::string>();
            return "cc0_3d";
        }
        return {};
    }
    const RelicWeapon& enemyById(const std::string& id)const {
        return load(root,psxEnemyPath,enemyRows,enemies,id);
    }
    bool hasEnemy(const std::string& id)const {
        return enemyRows.contains(id);
    }
    const RelicWeapon& enemy(int floor,unsigned index)const {
        return enemyById(enemyId(floor,index));
    }
    bool hasPickup(const std::string& id)const{return pickupRows.contains(id);}
    const RelicWeapon& pickup(const std::string& id)const{return load(root,psxPickupPath,pickupRows,pickups,id,false);}
    bool hasGrimoire()const{return hasPickup("grimoire");}
    const RelicWeapon& grimoire()const{return pickup("grimoire");}
    bool hasParchmentMap()const{return hasPickup("parchment_map");}
    const RelicWeapon& parchmentMap()const{return pickup("parchment_map");}
    bool hasProp(const std::string& id)const{return propRows.contains(id);}
    const RelicWeapon& prop(const std::string& id)const{return load(root,psxPropPath,propRows,props,id);}
    bool hasDecorations()const{return !decorRows.empty();}
    bool hasDecoration(const std::string& id)const{return decorRows.contains(id);}
    const std::vector<std::string>& floorDecorations(int floor)const{
        static const std::vector<std::string> empty{};
        if(floor<0 || floor>=8)return empty;
        return floorDecors[size_t(floor)];
    }
    const RelicWeapon& decoration(const std::string& id)const{return load(root,psxDecorPath,decorRows,decors,id,false);}
};
}
