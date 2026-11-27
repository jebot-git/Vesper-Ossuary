#include "vr_inventory.hpp"
#include <iostream>

namespace {
using namespace vesper;
using namespace vesper::vr;

void require(bool ok,const char* message) {
    if (!ok) throw std::runtime_error(message);
}
void roundTrip(const std::filesystem::path& root) {
    Balance balance(root);
    Adventurer actor(balance);
    actor.wield(0,"sainted_sabre");
    actor.wield(1,"baroness_glass");
    actor.wear(BodyPart::Arms,"candle_novice");
    auto legacy=actor.save();
    Inventory bag(root,actor);
    require(bag.items().size()==3 && bag.capacity()==9,"migrate champion and original gear");
    auto sabre=bag.at(Place::Hand,0);
    auto pistol=bag.at(Place::Hand,1);
    const auto arm=bag.at(Place::Worn,2);
    require(sabre && pistol && arm && actor.save()==legacy,"legacy save lost equipment");
    auto rifle=bag.spawn("abbey_positive",{1,2,3});
    require(bag.definition("abbey_positive").twoHanded,"rifle needs support");
    require(bag.move(sabre,{Place::Hip,0}),"left hip");
    require(!bag.move(rifle,{Place::Hand,0}) && actor.weapon(1)=="baroness_glass","long weapon with pistol");
    require(bag.move(pistol,{Place::Hip,1}) && bag.move(rifle,{Place::Hand,0}),"draw long gun alone");
    require(!bag.move(pistol,{Place::Hand,1}) && actor.weapon(0)=="abbey_positive","draw pistol with long gun");
    require(bag.move(rifle,{Place::Hip,0}) && bag.at(Place::Hand,0)==sabre,"occupied holster exchanges");
    require(bag.move(pistol,{Place::Hand,1}) && actor.weapon(1)=="baroness_glass","dual wield");
    require(!bag.move(rifle,{Place::Hip,2}),"third holster");
    auto coin=bag.spawn("mourning_coin",{});
    require(!bag.move(coin,{Place::Hip,1}) && bag.stash(coin),"ordinary pickup in belt");
    require(!bag.move(arm,{Place::Worn,0}),"wrong armour region");
    auto bracer=bag.spawn("ossuary_ox/arms",{});
    require(bag.move(bracer,{Place::Worn,2}) && bag.items().at(arm).location.place==Place::Ground,"drag swap");
    require(actor.defence(BodyPart::Arms,"physical")==balance.piece("ossuary_ox",BodyPart::Arms).at("defence").at("physical"),"equipped defence");
    require(bag.move(pistol,{Place::Ground,0,{1.2f,0,-.4f}}),"drop");
    require(actor.weapon(1).empty(),"weapon sync");
    const double expected=actor.equippedKg()+bag.definition("abbey_positive").kg+bag.definition("mourning_coin").kg;
    require(std::abs(bag.carriedKg()-expected)<1e-6,"single counting backpack, hip, armour and hands");
    auto doc=bag.save();
    require(bag.stash(pistol),"shoulder stash");
    bag.restore(Json::parse(doc.dump()));
    require(bag.save()==doc && bag.items().at(pistol).location.position.x==1.2f,"instance IDs, ownership, ground positions");
    for (int mutation=0;mutation<5;++mutation) {
        auto corrupted=doc;
        auto& rows=corrupted["items"];
        if (mutation==0) rows[0]["key"]="not_an_asset";
        if (mutation==1) rows.push_back(rows[0]);
        if (mutation==2) rows[0]["id"]=-1;
        if (mutation==3) rows[0]["slot"]=24;
        if (mutation==4) {
            auto duplicate=rows.at(1);
            duplicate["id"]=835;
            duplicate["place"]="hip";
            duplicate["slot"]=0;
            rows.push_back(duplicate);
        }
        bool rejected=false;
        try {bag.restore(corrupted);} catch(const std::exception&) {rejected=true;}
        require(rejected && bag.save()==doc,"corrupted save partially applied");
    }
    auto lamp=bag.spawn("pilgrim_lantern",{});
    require(!bag.move(coin,{Place::LanternHook,0}) && !bag.move(lamp,{Place::LanternHook,1}),"lantern hook fit");
    require(bag.move(lamp,{Place::LanternHook,0}),"seat watch lantern");
    auto hung=bag.save();
    bag.restore(hung);
    require(bag.at(Place::LanternHook,0)==lamp && std::abs(bag.carriedKg()-expected-1.1)<1e-6,
            "lantern hook load or restore");
    legacy["held"]={"bone_ladder","baroness_glass"};
    bag.restore(legacy);
    require(actor.weapon(0)=="bone_ladder" && actor.weapon(1).empty() && bag.at(Place::Hip,1),"migrate conflicting legacy weapons");
}
void carriedLoad(const std::filesystem::path& root) {
    Balance balance(root);
    Adventurer actor(balance);
    actor.wield(1,"baroness_glass");
    Inventory bag(root,actor);
    auto aim=[&] {
        Encounter volley(actor,"widows_oculus");
        return volley.hit(volley.begin(1,"fire")).healthLoss;
    };
    const auto light=aim();
    const auto lightDelay=actor.champion.stepDelayTicks(actor.carriedKg());
    std::array<uint64_t,9> coats{};
    for (auto& id:coats) {
        id=bag.spawn("ossuary_ox/body",{});
        require(bag.stash(id),"fill pack with armour");
    }
    double expected=9*bag.definition("ossuary_ox/body").kg+bag.definition("baroness_glass").kg;
    require(std::abs(actor.carriedKg()-expected)<1e-6 && actor.champion.stepDelayTicks(actor.carriedKg())>lightDelay,
            "stored armour must affect champion step costs");
    require(aim()<light,"stored weight must reduce ranged effectiveness");
    auto tool=bag.spawn("wake_register",{});
    require(bag.move(tool,{Place::Hand,0}) && std::abs(actor.carriedKg()-(expected+.8))<1e-6,
            "non-weapon in the hand adds load");
    auto restored=bag.save();
    require(bag.move(coats[0],{Place::Worn,1}) && std::abs(actor.carriedKg()-(expected+.8))<1e-6,
            "wearing a packed breastplate preserves total load");
    auto weapon=bag.at(Place::Hand,1);
    require(bag.move(weapon,{Place::Hip,0}) && std::abs(actor.carriedKg()-(expected+.8))<1e-6,
            "holstering preserves total load");
    bag.restore(restored);
    require(std::abs(actor.carriedKg()-(expected+.8))<1e-6 && actor.weapon(1)=="baroness_glass",
            "version 2 restore derives exact load");
    const auto revision=actor.equipmentRevision(1);
    auto bad=restored;
    bad["items"].at(0)["position"][0]=1e250;
    bool rejected=false;
    try {bag.restore(bad);} catch (const std::exception&) {rejected=true;}
    require(rejected && bag.save()==restored && actor.equipmentRevision(1)==revision &&
            std::abs(actor.carriedKg()-(expected+.8))<1e-6,"failed restore changed mass or active weapon revision");
}
void capacity(const std::filesystem::path& root) {
    Balance balance(root);
    Adventurer actor(balance);
    Inventory bag(root,actor);
    auto coat=bag.spawn("rook_courier/body",{});
    require(bag.move(coat,{Place::Worn,1}) && bag.capacity()==12,"courier pockets");
    for (int i=0;i<12;++i) require(bag.stash(bag.spawn("mercy_phial",{})),"fill free slot");
    auto extra=bag.spawn("salt_purse",{});
    require(bag.move(extra,{Place::Hand,1}),"take loose pickup");
    auto full=bag.save();
    require(!bag.stash(extra) && bag.save()==full && bag.at(Place::Hand,1)==extra,"full shoulder stash retains pickup");
    require(!bag.move(coat,{Place::Pack,11}),"swap into wrong armour slot");
    require(bag.move(coat,{Place::Ground,0,{0,0,-1}}) && bag.capacity()==9 && bag.at(Place::Pack,11),"shrinking retains overflow");
    actor.champion.wounds.at(static_cast<size_t>(BodyPart::Arms))=true;
    require(bag.capacity()==7,"wounds reduce capacity");
    auto overflow=bag.save();
    bag.restore(overflow);
    require(bag.save()==overflow && bag.at(Place::Pack,11),"overflow save round-trip");
    require(bag.move(bag.at(Place::Pack,0),{Place::Ground,0,{}}) && !bag.stash(extra),"low hole cannot grow overflowing bag");
    require(bag.move(bag.at(Place::Pack,11),{Place::Pack,0}),"repack overflow in an available lower cell");
    for (int slot=7;slot<11;++slot) require(bag.move(bag.at(Place::Pack,slot),{Place::Ground,0,{}}),"recover overflow");
    require(!bag.stash(extra),"pack still full");
    require(bag.move(bag.at(Place::Pack,3),{Place::Ground,0,{}}) && bag.stash(extra) && bag.at(Place::Pack,3)==extra,
            "stash after opening a slot");
}
}
int main(int argc,char** argv) try {
    if (argc!=2) throw std::runtime_error("Usage: check_vr_inventory ROOT");
    roundTrip(argv[1]);
    capacity(argv[1]);
    carriedLoad(argv[1]);
    std::cout<<"Inventory ownership, equipment, hip mounts, recovery, capacity and migration passed\n";
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
