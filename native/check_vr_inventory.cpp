#include "vr_inventory.hpp"
#include "pistol_chambers.hpp"
#include "controls_art.hpp"
#include "vr_motion.hpp"
#include <iostream>

namespace {
using namespace vesper;
using namespace vesper::vr;

void require(bool ok,const char* message) {
    if (!ok) throw std::runtime_error(message);
}
void durability(const std::filesystem::path& root) {
    Balance balance(root);
    Adventurer actor(balance);
    Inventory bag(root,actor);
    auto blade=bag.spawn("sainted_sabre",{}),spare=bag.spawn("sainted_sabre",{});
    auto bracer=bag.spawn("moon_paladin/arms",{}),pistol=bag.spawn("baroness_glass",{});
    auto stone=bag.spawn("sharpening_stone",{}),patch=bag.spawn("armour_patchwork",{});
    require(bag.move(blade,{Place::Hand,0}) && bag.move(bracer,{Place::Worn,2}) &&
            bag.move(stone,{Place::Hand,1}),"durability equipment setup");
    const auto resistance=actor.defence(BodyPart::Arms,"physical");
    Encounter intact(actor,"warden");
    const int full=intact.hit(intact.begin(0,"strike")).guardLoss;
    require(!bag.fieldRepair(1,blade) && !bag.fieldRepair(1,bracer) && bag.items().contains(stone),
            "unused stone spent");
    bag.abrade(blade,90);bag.abrade(bracer,75);
    require(actor.defence(BodyPart::Arms,"physical")==resistance/4 && actor.bladeCondition(0)==10 &&
            bag.items().at(spare).durability==100,"wear not per-instance or protection unchanged");
    Encounter worn(actor,"warden");
    require(worn.hit(worn.begin(0,"strike")).guardLoss<full,"worn edge still deals full guard pressure");
    int taken=0;
    worn.receive(501,BodyPart::Arms,"attack",Defence::Exposed,0,false,&taken);
    require(taken>0,"armour absorbed no damage");
    worn.receive(501,BodyPart::Arms,"attack",Defence::Exposed,0,false,&taken);
    require(!taken,"replayed contact damaged armour");
    const auto stored=bag.save();bag.restore(stored);
    require(bag.save()==stored && actor.fabricCondition(BodyPart::Arms)==25 && actor.bladeCondition(0)==10,
            "restore lost condition");
    auto invalid=stored;invalid["items"][0]["durability"]=-1;
    bool rejected=false;
    try{bag.restore(invalid);}catch(const std::invalid_argument&){rejected=true;}
    require(rejected && bag.save()==stored,"malformed condition changed equipment");
    require(bag.fieldRepair(1,blade) && !bag.items().contains(stone) && actor.bladeCondition(0)==50,
            "stone failed to repair held instance once");
    require(bag.move(patch,{Place::Hand,1}) && !bag.fieldRepair(1,blade) && bag.fieldRepair(1,bracer) &&
            actor.fabricCondition(BodyPart::Arms)==65,"mismatched patch or regional repair");
    require(bag.repair(bracer,Kind::Armour) && bag.repair(blade,Kind::Weapon) &&
            !bag.repair(pistol,Kind::Weapon) && !bag.repair(blade,Kind::Weapon),"station repair eligibility");
    auto old=bag.save();for(auto& row:old["items"])row.erase("durability");
    bag.restore(old);require(actor.bladeCondition(0)==100 && actor.fabricCondition(BodyPart::Arms)==100,"legacy gear condition");

    ControlsArt art(root);
    iron::WorldMesh whole,frayed,ruined;
    const auto& asset=bag.definition("moon_paladin/arms").asset;
    art.draw(whole,asset,{});art.draw(frayed,asset,{},1,false,45);art.draw(ruined,asset,{},1,false,0);
    require(!ruined.empty() && ruined.size()<frayed.size() && frayed.size()<whole.size(),"wear failed to open silhouette");
    WeightedWeapon sound,loose;
    hands::Pose grip{{0,1,0},{}};
    const iron::Vec3 tip{0,0,-.7f};
    sound.step(.01f,grip,tip,1.1f,{}, {},nullptr,false,1);
    loose.step(.01f,grip,tip,1.1f,{}, {},nullptr,false,2.8f);
    require(loose.point(tip).y+.01f < sound.point(tip).y,"weakened steel failed to sag");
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
    for(bool armour:{false,true}){
        std::set<std::string> drops;
        for(unsigned i=0;i<256;++i)drops.insert(bag.chestEquipment(i,armour));
        const auto roster=Json::parse(std::ifstream(root/"combat/balance.json"));
        const auto size=24;
        require(drops.size()==size,"Unreachable equipment in the chest loot table");
    }
    auto sabre=bag.at(Place::Hand,0);
    auto pistol=bag.at(Place::Hand,1);
    const auto arm=bag.at(Place::Worn,2);
    require(sabre && pistol && arm && actor.save()==legacy,"legacy save lost equipment");
    // Old saves keep item identity while unsupported weapons migrate to
    // one-handed equivalents usable alongside the other hand.
    auto archivedWeapon=bag.save();
    for(auto& row:archivedWeapon["items"]) if(row["id"]==pistol){
        row["key"]="fog_horn";row["rounds"]=5;row["chambered"]=true;
    }
    bag.restore(archivedWeapon);
    require(bag.items().at(pistol).key=="baroness_glass" && actor.weapon(1)=="baroness_glass",
            "retired ranged weapon failed to migrate in place");
    require(bag.items().at(pistol).magazine.size()==5,"migration lost compatible ammunition");
    auto backup=bag.spawn("hourhand_rapier",{1,2,3});
    require(bag.move(sabre,{Place::Hip,0}),"left hip");
    require(bag.move(backup,{Place::Hand,0}),"draw one-handed backup");
    require(bag.move(backup,{Place::Hip,0}) && bag.at(Place::Hand,0)==sabre,"occupied holster exchanges");
    require(!bag.move(backup,{Place::Hip,2}),"third holster");
    auto spool=bag.spawn("suture_spool",{});
    require(!bag.move(spool,{Place::Hip,1}) && bag.stash(spool),"ordinary pickup in belt");
    require(!bag.move(arm,{Place::Worn,0}),"wrong armour region");
    auto bracer=bag.spawn("moon_paladin/arms",{});
    require(bag.move(bracer,{Place::Worn,2}) && bag.items().at(arm).location.place==Place::Ground,"drag swap");
    require(actor.defence(BodyPart::Arms,"physical")==balance.piece("moon_paladin",BodyPart::Arms).at("defence").at("physical"),"equipped defence");
    require(bag.move(pistol,{Place::Ground,0,{1.2f,0,-.4f}}),"drop");
    require(actor.weapon(1).empty(),"weapon sync");
    const double expected=actor.equippedKg()+bag.definition("hourhand_rapier").kg+bag.definition("suture_spool").kg;
    require(std::abs(bag.carriedKg()-expected)<1e-6,"single counting backpack, hip, armour and hands");
    auto doc=bag.save();
    require(bag.stash(pistol),"shoulder stash");
    bag.restore(Json::parse(doc.dump()));
    require(bag.save()==doc && bag.items().at(pistol).location.position.x==1.2f,"instance IDs, ownership, ground positions");
    auto archived=doc;
    for(auto key:{"lancet_key","wax_pass","mourning_coin","wake_register"}){
        auto row=doc.at("items").front();
        row["id"]=1000+archived["items"].size();row["place"]="ground";row["key"]=key;
        archived["items"].push_back(row);
    }
    bag.restore(archived);
    require(bag.save()==doc,"Retirement changed surviving inventory or kept obsolete objects");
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
    require(!bag.move(spool,{Place::LanternHook,0}) && !bag.move(lamp,{Place::LanternHook,1}),"lantern hook fit");
    require(bag.move(lamp,{Place::LanternHook,0}),"seat watch lantern");
    auto hung=bag.save();
    bag.restore(hung);
    require(bag.at(Place::LanternHook,0)==lamp && std::abs(bag.carriedKg()-expected-1.1)<1e-6,
            "lantern hook load or restore");
    legacy["held"]={"archivists_feather","baroness_glass"};
    bag.restore(legacy);
    require(actor.weapon(0)=="sainted_sabre" && actor.weapon(1)=="baroness_glass","migrate retired legacy weapon to dual wield");
}
void ammunition(const std::filesystem::path& root){
    Balance balance(root);Adventurer adventurer(balance);
    adventurer.wield(1,"baroness_glass");
    Inventory bag(root,adventurer);
    const auto gun=bag.at(Place::Hand,1);
    auto legacy=bag.save();
    legacy.erase("shotPouch");
    auto& row=legacy["items"][0];row["rounds"]=1;
    bag.restore(legacy);
    require(bag.stock(Ammo::Plain)==12 && bag.items().at(gun).magazine==std::vector<Ammo>{Ammo::Plain},
            "legacy counted ammunition migration");
    require(!bag.seatFromPouch(gun,Ammo::Cinder),"empty purse dispensed a round");
    require(!bag.seatFromPouch(gun,Ammo::Plain),"closed cylinder accepted ammunition");
    bag.openFeed(gun);
    for(auto type:{Ammo::Heavy,Ammo::Cinder,Ammo::Aether,Ammo::Bile}){
        const auto box=bag.spawn(loadType(type).casket,{});
        require(bag.move(box,{Place::Hand,0}) && bag.emptyCasket(0) && !bag.items().contains(box) &&
                bag.stock(type)==6 && bag.shoulderLoad()==Ammo::Plain,"casket was not consumed exactly once");
        require(bag.seatFromPouch(gun,type) && bag.stock(type)==5,"spent cartridge remained in purse");
    }
    auto save=bag.save();bag.restore(save);
    require(bag.items().at(gun).breechOpen && !bag.cock(gun),"restored open cylinder cocked");
    bag.closeFeed(gun);
    for(auto type:{Ammo::Plain,Ammo::Heavy,Ammo::Cinder,Ammo::Aether,Ammo::Bile}){
        require(bag.items().at(gun).magazine.front()==type,"mixed magazine reordered");
        bag.cock(gun);bag.discharge(gun);
    }
    require(bag.items().at(gun).magazine.empty(),"discharge did not consume every round");
    auto dwindling=bag.save();
    dwindling["shotPouch"]["stock"]={0,1,1,1,1};
    bag.restore(dwindling);bag.openFeed(gun);
    for(auto type:{Ammo::Heavy,Ammo::Cinder,Ammo::Bile,Ammo::Aether}){
        require(bag.shoulderLoad()==type && bag.seatFromPouch(gun,type),"shoulder priority skipped stocked type");
    }
    require(!bag.shoulderLoad(),"empty pouch supplied a type");
    auto box=bag.spawn("bile_cartridges",{});
    require(bag.pickUp(box,0) && bag.stash(box) && !bag.items().contains(box) && bag.stock(Ammo::Bile)==6,
            "shoulder stash failed to transfer the casket");
    auto full=bag.save();full["shotPouch"]["stock"]={116,0,0,0,0};bag.restore(full);
    box=bag.spawn("heavy_cartridges",{});
    require(bag.pickUp(box,0) && bag.stash(box) && bag.items().at(box).location.place==Place::Pack &&
            bag.stock(Ammo::Heavy)==0,"near-full belt lost a casket");
    auto damage=[&](Ammo type){
        Adventurer shooter(balance);shooter.wield(1,"baroness_glass");
        Encounter target(shooter,"hearth_chimera");target.openForCounter(1);
        return target.hit(target.begin(1,"fire",type),true).healthLoss;
    };
    Adventurer marksman(balance);marksman.wield(1,"baroness_glass");
    Encounter staggered(marksman,"hearth_chimera");staggered.openForCounter(1);
    const auto first=staggered.begin(1,"fire",Ammo::Bile);
    const auto second=staggered.begin(1,"fire",Ammo::Cinder);
    marksman.wield(1,"rose_window");
    require(staggered.hit(second,true).healthLoss==damage(Ammo::Cinder) &&
            staggered.hit(first,true).healthLoss==damage(Ammo::Bile),
            "in-flight mixed shots inherited the next charge or a different gun");
    require(damage(Ammo::Heavy)>damage(Ammo::Plain) && damage(Ammo::Bile)>damage(Ammo::Cinder),
            "heavy or elemental ammunition had no ballistic effect");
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
        id=bag.spawn("moon_paladin/body",{});
        require(bag.stash(id),"fill pack with armour");
    }
    double expected=9*bag.definition("moon_paladin/body").kg+bag.definition("baroness_glass").kg;
    require(std::abs(actor.carriedKg()-expected)<1e-6 && actor.champion.stepDelayTicks(actor.carriedKg())>lightDelay,
            "stored armour must affect champion step costs");
    require(aim()<light,"stored weight must reduce ranged effectiveness");
    auto tool=bag.spawn("mercy_phial",{});
    require(bag.move(tool,{Place::Hand,0}) && std::abs(actor.carriedKg()-(expected+.18))<1e-6,
            "non-weapon in the hand adds load");
    auto restored=bag.save();
    require(bag.move(coats[0],{Place::Worn,1}) && std::abs(actor.carriedKg()-(expected+.18))<1e-6,
            "wearing a packed breastplate preserves total load");
    auto weapon=bag.at(Place::Hand,1);
    require(bag.move(weapon,{Place::Hip,0}) && std::abs(actor.carriedKg()-(expected+.18))<1e-6,
            "holstering preserves total load");
    bag.restore(restored);
    require(std::abs(actor.carriedKg()-(expected+.18))<1e-6 && actor.weapon(1)=="baroness_glass",
            "version 2 restore derives exact load");
    const auto revision=actor.equipmentRevision(1);
    auto bad=restored;
    bad["items"].at(0)["position"][0]=1e250;
    bool rejected=false;
    try {bag.restore(bad);} catch (const std::exception&) {rejected=true;}
    require(rejected && bag.save()==restored && actor.equipmentRevision(1)==revision &&
            std::abs(actor.carriedKg()-(expected+.18))<1e-6,"failed restore changed mass or active weapon revision");
}
void provisions(const std::filesystem::path& root){
    Balance balance(root);
    Adventurer actor(balance);
    Inventory bag(root,actor);
    for(const auto key:{"salt_purse","mercy_phial"}){
        for(int i=0;i<Inventory::provisionLimit;++i)require(bag.stash(bag.spawn(key,{})),"stock a provision");
        const auto spare=bag.spawn(key,{.2f,0,.1f});
        const auto full=bag.save();
        require(!bag.stash(spare) && !bag.move(spare,{Place::Hand,0}) && bag.save()==full,"ground provision bypassed cap");
        const auto first=std::find_if(bag.items().begin(),bag.items().end(),[&](const auto& pair){
            return pair.second.key==key && pair.second.location.place==Place::Pack;
        })->first;
        require(bag.move(first,{Place::Hand,0}) && !bag.stash(spare),"holding dose bypassed cap");
        require(bag.consumeHeld(0,first) && bag.stash(spare),"consuming did not release allowance");
    }
    auto legacy=bag.save();
    auto surplus=legacy.at("items").at(0);
    surplus["id"]=1000;surplus["slot"]=8;legacy["items"].push_back(surplus);
    bag.restore(legacy);
    require(bag.save()==legacy && bag.move(1000,{Place::Hand,1}),"old excess stock inaccessible");
    require(!bag.stash(bag.spawn(surplus.at("key"),{})),"legacy excess could grow");
}
void capacity(const std::filesystem::path& root) {
    Balance balance(root);
    Adventurer actor(balance);
    Inventory bag(root,actor);
    auto coat=bag.spawn("candle_novice/body",{});
    require(bag.move(coat,{Place::Worn,1}) && bag.capacity()==11,"two body pockets");
    for (int i=0;i<11;++i) require(bag.stash(bag.spawn("suture_spool",{})),"fill free slot");
    auto extra=bag.spawn("salt_purse",{});
    require(bag.move(extra,{Place::Hand,1}),"take loose pickup");
    auto full=bag.save();
    require(!bag.stash(extra) && bag.save()==full && bag.at(Place::Hand,1)==extra,"full shoulder stash retains pickup");
    require(!bag.move(coat,{Place::Pack,10}),"swap into wrong armour slot");
    require(bag.move(coat,{Place::Ground,0,{0,0,-1}}) && bag.capacity()==9 && bag.at(Place::Pack,10),"shrinking retains overflow");
    actor.champion.wounds.at(static_cast<size_t>(BodyPart::Arms))=true;
    require(bag.capacity()==7,"wounds reduce capacity");
    auto overflow=bag.save();
    bag.restore(overflow);
    require(bag.save()==overflow && bag.at(Place::Pack,10),"overflow save round-trip");
    require(bag.move(bag.at(Place::Pack,0),{Place::Ground,0,{}}) && !bag.stash(extra),"low hole cannot grow overflowing bag");
    require(bag.move(bag.at(Place::Pack,10),{Place::Pack,0}),"repack overflow in an available lower cell");
    for (int slot=7;slot<10;++slot) require(bag.move(bag.at(Place::Pack,slot),{Place::Ground,0,{}}),"recover overflow");
    require(!bag.stash(extra),"pack still full");
    require(bag.move(bag.at(Place::Pack,3),{Place::Ground,0,{}}) && bag.stash(extra) && bag.at(Place::Pack,3)==extra,
            "stash after opening a slot");
}

void rifleContracts(const std::filesystem::path& root){
    Balance balance(root);
    for(const auto& [key,cap]:std::vector<std::pair<std::string,int>>{
            {"comet_brood",4},{"dolmen_oracle",5},{"chimes_of_ice",6},
            {"triune_obelisk",8},{"abbey_positive",10},{"rook_of_frost",12}}){
        Adventurer actor(balance);actor.wield(1,key);Inventory bag(root,actor);const auto id=bag.at(Place::Hand,1);
        require(id && bag.definition(key).twoHanded && bag.definition(key).cylinder && !bag.definition(key).pistol &&
                bag.definition(key).magazineCapacity==cap,"rifle revolving cylinder profile or support missing");
        auto save=bag.save();save["shotPouch"]["stock"]={cap,cap,cap,cap,cap};
        for(auto& row:save["items"])if(row["id"]==id){
            row["rounds"]=0;row["chambered"]=false;row.erase("loads");row.erase("breechOpen");
            row.erase("spent");row.erase("headAhead");row.erase("cylinderIndex");
        }
        bag.restore(save);
        require(!bag.cock(id),"empty rifle cocked");
        require(!bag.cycleStack(id),"empty rifle lever cycle cocked");
        require(!bag.seatFromPouch(id,Ammo::Plain,true) && !bag.seatFromPouch(id,Ammo::Plain),
                "closed rifle revolver cylinder accepted ammunition");
        bag.openFeed(id);
        for(auto type:{Ammo::Plain,Ammo::Heavy,Ammo::Cinder})
            require(bag.seatFromPouch(id,type,true),"open rifle cylinder could not seat round");
        require(!bag.cock(id) && !bag.cycleStack(id),"open rifle cylinder cocked");
        auto openSave=bag.save();bag.restore(openSave);
        require(bag.save()==openSave && bag.items().at(id).breechOpen,"open rifle cylinder save lost state");
        bag.closeFeed(id);
        auto stored=bag.save();bag.restore(stored);require(bag.save()==stored,"rifle mixed load save lost state");
        int expectedIdx=0;
        for(auto type:{Ammo::Plain,Ammo::Heavy,Ammo::Cinder}){
            require(bag.items().at(id).magazine.front()==type && bag.cycleStack(id),"rifle lever pump/order failed");
            require(bag.items().at(id).cylinderIndex==expectedIdx%cap && !bag.items().at(id).headAhead,
                    "rifle cylinder index did not advance properly on lever pump");
            auto indexed=bag.save();bag.restore(indexed);
            require(bag.items().at(id).cylinderIndex==expectedIdx%cap,"rifle cylinder index lost on save");
            bag.discharge(id);
            require(!bag.items().at(id).chambered && bag.items().at(id).headAhead,"rifle shot stayed chambered or lost headAhead");
            ++expectedIdx;
        }
        require(!bag.cycleStack(id) && !bag.items().at(id).breechOpen,"empty lever pump must not auto-open side window");
    }
}
void pistolContracts(const std::filesystem::path& root){
    Balance balance(root);
    for(const auto& spec:std::vector<std::tuple<std::string,int,std::string>>{
            {"condemned_visage",4,"Breathmark Pistol"},{"pilgrims_compass",5,"Azimuth Palm"},{"baroness_glass",6,"Grafting Knuckle"},
            {"sigil_fingers",8,"Soot Cup"},{"borrowed_minute",10,"Napbreaker"},{"vesper_bellows",12,"Offset Palm"}}){
        const auto& [key,cap,name]=spec; Adventurer actor(balance);actor.wield(1,key); Inventory bag(root,actor);
        for(int index=0;index<cap;++index)for(bool ahead:{false,true})for(float phase:{-1.f,-.5f,0.f}){
            const int head=pistol::headSlot(index,ahead,cap);
            const auto actual=pistol::rearOffset(index+phase,head,cap,.02f);
            const float angle=2*iron::pi*(phase-(ahead?1.f:0.f))/cap;
            const Vec3 expected{.02f*std::sin(angle),.02f*std::cos(angle),.002f};
            require(iron::length(actual-expected)<.00001f,"head cartridge does not follow physical bore/index phase");
            for(int count=0;count<cap;++count){
                const int slot=pistol::loadSlot(index,ahead,count,cap);
                require(slot==(head+count)%cap,"mixed queue/load slot mismatch");
                const auto mouth=pistol::rearOffset(index+phase,slot,cap,.02f);
                const float a=2*iron::pi*(phase-(ahead?1.f:0.f)-count)/cap;
                require(iron::length(mouth-Vec3{.02f*std::sin(a),.02f*std::cos(a),.002f})<.00001f,"load target and physical chamber disagree");
            }
        }
        const auto id=bag.at(Place::Hand,1);require(id!=0,"pistol starter missing");
        require(bag.definition(key).magazineCapacity==cap && bag.definition(key).cylinder && bag.definition(key).pistol,"pistol feed profile mismatch");
        require(bag.definition(key).name==name && bag.definition(key).asset=="assets/weapons/"+key+".glb", "lineup pistol name or runtime asset key mismatch");
        require(bag.definition(key).description.find("Capacity "+std::to_string(cap)+".")!=std::string::npos,"pistol UI capacity mismatch");
        auto save=bag.save();for(auto& row:save["items"])if(row["id"]==id){row["rounds"]=0;row["chambered"]=false;row.erase("loads");row.erase("breechOpen");}
        save["shotPouch"]["stock"]={20,20,20,20,20};bag.restore(save);
        require(!bag.cock(id),"empty pistol cocked");
        require(bag.definition(key).pistol && !bag.seatFromPouch(id,Ammo::Plain,true),"closed standard cylinder loaded");bag.openFeed(id);
        for(int i=0;i<cap;++i)require(bag.seatFromPouch(id,i%2?Ammo::Cinder:Ammo::Plain,true),"loading failed");
        require(!bag.seatFromPouch(id,Ammo::Plain),"overfilled pistol");
        require(!bag.cock(id),"open cylinder cocked");bag.closeFeed(id);
        auto mixed=bag.save();bag.restore(mixed);require(bag.save()==mixed,"mixed pistol save roundtrip");
        for(int i=0;i<cap;++i){
            require(!bag.items().at(id).chambered && bag.cock(id),"manual cock failed");
            require(bag.items().at(id).cylinderIndex==i%cap && !bag.items().at(id).headAhead,"pistol cylinder index did not advance correctly");
            require(bag.items().at(id).magazine.front()==(i%2?Ammo::Cinder:Ammo::Plain),"mixed ammunition order changed");
            auto indexed=bag.save();bag.restore(indexed);
            require(bag.items().at(id).cylinderIndex==i%cap,"pistol index lost on save");
            bag.discharge(id);require(!bag.items().at(id).chambered,"shot stayed cocked");
        }
        require(!bag.cock(id),"spent pistol cocked");
        // A fired chamber stays ahead of the queue even after its spent case
        // is replaced; closing an already cocked cylinder must not advance.
        auto fresh=bag.save();for(auto& row:fresh["items"])if(row["id"]==id){row["rounds"]=0;row["chambered"]=false;row["headAhead"]=false;row.erase("loads");row.erase("spent");row.erase("cylinderIndex");}
        fresh["shotPouch"]["stock"]={20,20,20,20,20};bag.restore(fresh);bag.openFeed(id);
        for(int i=0;i<cap;++i)require(bag.seatFromPouch(id,Ammo::Plain,true),"pistol reload setup");
        bag.closeFeed(id);require(bag.cock(id),"pistol initial cock");
        const auto initial=bag.items().at(id).cylinderIndex;
        bag.openFeed(id);require(!bag.items().at(id).headAhead,"opening a cocked pistol moved queue");
        bag.closeFeed(id);require(bag.cock(id) && bag.items().at(id).cylinderIndex==initial,"closing a cocked pistol advanced its cylinder");
        bag.discharge(id);require(bag.items().at(id).headAhead && bag.items().at(id).spent==1,"fired queue state missing");
        auto legacy=bag.save();for(auto& row:legacy["items"])if(row["id"]==id)row.erase("headAhead");
        bag.restore(legacy);require(bag.items().at(id).headAhead,"legacy fired queue migration");
        bag.openFeed(id);require(bag.seatFromPouch(id,Ammo::Cinder,true),"top-off failed");
        require(bag.items().at(id).spent==0 && bag.items().at(id).headAhead,"top-off lost pending queue advance");
        auto topped=bag.save();bag.restore(topped);require(bag.items().at(id).headAhead,"top-off queue position lost on save");
        bag.closeFeed(id);require(bag.cock(id) && bag.items().at(id).cylinderIndex==(initial+1)%cap && !bag.items().at(id).headAhead,"top-off cock did not advance once");
    }
    Adventurer actor(balance);actor.wield(1,"pilgrims_compass");Inventory bag(root,actor);auto id=bag.at(Place::Hand,1);auto old=bag.save();
    old["shotPouch"]["stock"]={0,0,0,0,0};for(auto& row:old["items"])if(row["id"]==id){row["rounds"]=6;row["loads"]={"plain","plain","plain","plain","plain","cinder"};row["chambered"]=false;row["breechOpen"]=true;}
    bag.restore(old);require(bag.items().at(id).magazine.size()==5 && bag.items().at(id).breechOpen && bag.stock(Ammo::Cinder)==1,"legacy 6-round migration lost ammunition");
}
void polearmContracts(const std::filesystem::path& root){
    Balance balance(root);
    for(const std::string& key:{"merchant_scales","sunken_abbot","tithe_chisel",
                                "bone_ladder","requiem_crook","mourning_oar"}){
        Adventurer actor(balance);actor.wield(1,key);Inventory bag(root,actor);
        const auto id=bag.at(Place::Hand,1);
        require(id!=0,"polearm equip missing");
        const auto& def=bag.definition(key);
        require(def.kind==Kind::Weapon && def.twoHanded && def.magazineCapacity==0 &&
                !def.cylinder && !def.pistol,"polearm inventory definition mismatch");
        require(bag.move(id,{Place::Hip,0}) && bag.at(Place::Hip,0)==id,"polearm hip holster failed");
        auto saved=bag.save();bag.restore(saved);
        require(bag.save()==saved && bag.at(Place::Hip,0)==id,"polearm hip save roundtrip failed");
        require(bag.move(id,{Place::Hand,1}) && actor.weapon(1)==key,"polearm draw from hip failed");
        bag.abrade(id,40);
        require(actor.bladeCondition(1)==60,"polearm abrasion failed");
        require(bag.repair(id,Kind::Weapon) && actor.bladeCondition(1)==100,"polearm station repair failed");
    }
}
void holsterInvariants(const std::filesystem::path& root){
    Balance balance(root);
    Adventurer actor(balance);
    Inventory bag(root,actor);
    require(!bag.hasDuplicateSlots(),"fresh inventory reported duplicate slots");
    const auto w0=bag.spawn("sainted_sabre",{0,0,0});
    const auto w1=bag.spawn("baroness_glass",{0,0,0});
    const auto w2=bag.spawn("bone_ladder",{0,0,0});
    require(bag.move(w0,{Place::Hip,0}) && bag.holsterWeaponCount()==1 && bag.activeWeaponCount()==1,
            "first holster weapon count mismatch");
    require(bag.freeHolsterSlot().has_value() && *bag.freeHolsterSlot()==1,"expected hip slot 1 free");
    require(bag.move(w1,{Place::Hip,1}) && bag.holsterWeaponCount()==2 && bag.activeWeaponCount()==2,
            "second holster weapon count mismatch");
    require(!bag.freeHolsterSlot().has_value(),"both holsters occupied must report no free slot");
    require(bag.countAt(Place::Hip,0)==1 && bag.countAt(Place::Hip,1)==1 && !bag.hasDuplicateSlots(),
            "single-occupancy holster invariant failed");
    // Attempting to restore duplicate holster entries MUST throw!
    auto bad=bag.save();
    bad["items"].push_back({{"id",w2+10},{"key","twilight_shear"},{"place","hip"},{"slot",0},{"position",{0,0,0}}});
    bool rejectedDuplicate=false;
    try{bag.restore(bad);}catch(const std::invalid_argument&){rejectedDuplicate=true;}
    require(rejectedDuplicate,"restore() failed to reject duplicate holster slot");
    require(!bag.hasDuplicateSlots() && bag.holsterWeaponCount()==2,"rejected restore corrupted holsters");
    // Clean erase frees holster cleanly and updates active weapon count.
    require(bag.erase(w0) && bag.holsterWeaponCount()==1 && bag.freeHolsterSlot()==0 && !bag.hasDuplicateSlots(),
            "erase() did not cleanly free holster slot");
    require(bag.move(w2,{Place::Hand,1}) && bag.activeWeaponCount()==2 && bag.freeHolsterSlot()==0,
            "held weapon with 1 free holster invariant failed");
    require(bag.move(w2,{Place::Hip,0}) && bag.at(Place::Hand,1)==0 && bag.at(Place::Hip,0)==w2,
            "stowing held weapon into free holster failed");
}
void dualWieldContracts(const std::filesystem::path& root){
    Balance balance(root);
    // 1. Dual 1H swords (identical keys AND mixed keys) wield, swing, and persist independently.
    {
        Adventurer actor(balance);
        Inventory bag(root,actor);
        const auto s0=bag.spawn("sainted_sabre",{0,0,0});
        const auto s1=bag.spawn("sainted_sabre",{0,0,0});
        require(bag.move(s0,{Place::Hand,0}) && bag.move(s1,{Place::Hand,1}),
                "dual-wielding two identical 1H swords failed");
        require(actor.weapon(0)=="sainted_sabre" && actor.weapon(1)=="sainted_sabre" &&
                !bag.items().at(s0).carriedOnly && !bag.items().at(s1).carriedOnly,
                "dual identical 1H swords did not sync to both active hands");
        bag.abrade(s0,30);
        require(actor.bladeCondition(0)==70 && actor.bladeCondition(1)==100,
                "dual swords did not maintain independent blade durability");
        const auto saved=bag.save();
        bag.restore(saved);
        require(bag.save()==saved && actor.weapon(0)=="sainted_sabre" && actor.weapon(1)=="sainted_sabre",
                "dual swords save/restore round-trip failed");
        Encounter foe(actor,"warden");
        const auto h0=foe.hit(foe.begin(0,"strike"));
        const auto h1=foe.hit(foe.begin(1,"strike"));
        require(h0.guardLoss>0 && h1.guardLoss>0,
                "both dual-wielded 1H swords must deal independent melee impact");
        const auto rapier=bag.spawn("hourhand_rapier",{0,0,0});
        require(bag.move(s1,{Place::Hip,1}) && bag.move(rapier,{Place::Hand,1}),
                "dual-wielding mixed 1H swords failed");
        require(actor.weapon(0)=="sainted_sabre" && actor.weapon(1)=="hourhand_rapier",
                "mixed dual 1H swords did not sync independently");
    }
    // 2. Dual pistols (identical keys AND mixed keys) fire, track cylinders, and stow independently.
    {
        Adventurer actor(balance);
        Inventory bag(root,actor);
        const auto p0=bag.spawn("baroness_glass",{0,0,0});
        const auto p1=bag.spawn("sigil_fingers",{0,0,0});
        require(bag.move(p0,{Place::Hand,0}) && bag.move(p1,{Place::Hand,1}),
                "dual-wielding two pistols failed");
        require(actor.weapon(0)=="baroness_glass" && actor.weapon(1)=="sigil_fingers" &&
                !bag.items().at(p0).carriedOnly && !bag.items().at(p1).carriedOnly,
                "dual pistols did not sync to both active hands");
        bag.discharge(p0);
        require(!bag.items().at(p0).chambered && bag.items().at(p0).spent==1 &&
                bag.items().at(p1).chambered && bag.items().at(p1).spent==0,
                "discharging left pistol leaked state into right pistol");
        bag.openFeed(p0);
        require(bag.items().at(p0).breechOpen && !bag.items().at(p1).breechOpen &&
                bag.seatFromPouch(p0,Ammo::Plain,true),
                "loading left pistol cylinder failed or leaked to right pistol");
        bag.closeFeed(p0);
        require(bag.cock(p0) && bag.items().at(p0).chambered,"re-cocking left dual pistol failed");
        bag.discharge(p1);
        require(!bag.items().at(p1).chambered && bag.items().at(p1).spent==1 && bag.items().at(p0).chambered,
                "discharging right pistol leaked state into left pistol");
        const auto saved=bag.save();
        bag.restore(saved);
        require(bag.save()==saved && actor.weapon(0)=="baroness_glass" && actor.weapon(1)=="sigil_fingers",
                "dual pistols save/restore round-trip failed");
        require(bag.move(p0,{Place::Hip,0}) && bag.move(p1,{Place::Hip,1}) &&
                bag.at(Place::Hip,0)==p0 && bag.at(Place::Hip,1)==p1,
                "stowing dual pistols into both hip holsters failed");
    }
    // 3. 2H weapons still strictly obey 2H grip rules (cannot dual-wield alongside a 1H weapon).
    {
        Adventurer actor(balance);
        Inventory bag(root,actor);
        const auto rifle=bag.spawn("dolmen_oracle",{0,0,0});
        const auto pistol=bag.spawn("baroness_glass",{0,0,0});
        require(bag.move(rifle,{Place::Hand,1}),"equip 2H rifle failed");
        require(!bag.move(pistol,{Place::Hand,0}),"2H rifle must reject simultaneous 1H pistol equip");
        require(bag.pickUp(pistol,0) && bag.items().at(pistol).carriedOnly && actor.weapon(0).empty(),
                "picking up pistol while holding 2H rifle must fall back cleanly to carriedOnly");
    }
}

}
int main(int argc,char** argv) try {
    if (argc!=2) throw std::runtime_error("Usage: check_vr_inventory ROOT");
    durability(argv[1]);
    roundTrip(argv[1]);
    ammunition(argv[1]);
    pistolContracts(argv[1]);
    rifleContracts(argv[1]);
    polearmContracts(argv[1]);
    holsterInvariants(argv[1]);
    dualWieldContracts(argv[1]);
    capacity(argv[1]);
    carriedLoad(argv[1]);
    provisions(argv[1]);
    std::cout<<"Inventory ownership, equipment, hip mounts, recovery, capacity and migration passed\n";
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
