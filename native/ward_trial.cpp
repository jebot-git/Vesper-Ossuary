// Turn-based rehearsal. Commands stand in for a resolved 6DoF contact or evasion.
#include "encounter.hpp"
#include <iomanip>
#include <iostream>
#include <sstream>

namespace {
using namespace vesper;
std::optional<BodyPart> slot(const std::string& name) {
    auto it=std::find(slotNames.begin(),slotNames.end(),name);
    if (it==slotNames.end()) return {};
    return static_cast<BodyPart>(it-slotNames.begin());
}

class Trial {
    Balance balance;
    Adventurer player;
    Json armour,attacks;
    std::optional<Encounter> fight;
    enum class Phase { Tell, Recovery } phase=Phase::Tell;
    std::string enemy;
    uint64_t contact=1;
    double elapsed=0;
    BodyPart location() const {return static_cast<BodyPart>((contact+1)%4);}
    const char* move() const {return contact%2?"attack":"counter";}
    void advance(double seconds,bool sleep=false) {
        if (fight) fight->advance(seconds);
        elapsed+=seconds;
        while (elapsed>=Champion::metabolicPeriodSeconds) {
            elapsed-=Champion::metabolicPeriodSeconds;
            player.champion.tick(sleep);
        }
    }
    void tell() {
        const auto& a=attacks.at(enemy).at(move());
        std::cout<<enemy<<" prepares "<<a.at("clip").get<std::string>()<<" toward your "
                 <<slotNames[static_cast<size_t>(location())]<<". ";
        if (a.at("response")=="intercept_and_return") std::cout<<"A marked projectile leads the volley. Catch or evade.\n";
        else {
            const auto& axis=a.at("guardAxis");
            std::cout<<"Match the guard along ("<<axis[0]<<", "<<axis[1]<<", "<<axis[2]<<") or evade.\n";
        }
    }
    void status() const {
        const auto& c=player.champion;
        std::cout<<"Health "<<c.health.current<<'/'<<c.health.maximum<<"  Stamina "<<c.stamina.current<<'/'<<c.stamina.maximum
                 <<"  Mana "<<c.mana.current<<'/'<<c.mana.maximum<<"  Load "<<std::fixed<<std::setprecision(2)
                 <<player.equippedKg()<<'/'<<c.maximumLoadKg()<<" kg\n";
        std::cout<<"Food "<<c.food<<"  Water "<<c.water<<"  Fighter XP "<<c.experience[0]<<"  Ninja XP "<<c.experience[1]
                 <<"  Priest XP "<<c.experience[2]<<"  Wizard XP "<<c.experience[3]<<"\n";
        auto equipment=player.save().at("worn");
        for (size_t i=0;i<slotNames.size();++i) {
            auto part=static_cast<BodyPart>(i);
            auto id=equipment.at(i).get<std::string>();
            std::cout<<slotNames[i]<<' '<<(id.empty()?"bare":id)<<" (physical "<<player.defence(part,"physical")
                     <<(c.wounded(part)?", wounded":"")<<")  ";
        }
        std::cout<<'\n';
        if (fight) std::cout<<enemy<<" health "<<fight->health()<<"  guard "<<fight->guard()
                            <<(fight->exposed()?"  weakpoint open":"")<<'\n';
    }
    void help() const {
        std::cout<<"Camp: fight warden | fight widows_oculus | rest [ticks] | mend SLOT | sets | wear SLOT SET_OR_bare\n"
                 <<"Tell: guard | evade | catch | take\n"
                 <<"Recovery: strike | counter | fire | riposte | miss | wait\n"
                 <<"General: status | help | retreat | quit\n";
    }
    void defend(const std::string& cmd) {
        Defence response=Defence::Exposed;
        size_t hand=0;
        if (cmd=="evade") {
            player.champion.walk(player.equippedKg());
            response=Defence::Dodge;
        } else if (cmd=="guard") response=Defence::MatchedGuard;
        else if (cmd=="catch") {response=Defence::Catch;hand=1;}
        else if (cmd!="take") {std::cout<<"Answer the tell with guard, evade, catch or take.\n";return;}
        const auto part=location();
        const bool marked=attacks.at(enemy).at(move()).at("response")=="intercept_and_return";
        const int loss=fight->receive(contact,part,move(),response,hand,marked);
        ++contact;
        advance(.25);
        std::cout<<"Contact at "<<slotNames[static_cast<size_t>(part)]<<" cost "<<loss<<" health.";
        if (player.champion.wounded(part)) std::cout<<" Site wounded.";
        if (fight->exposed()) std::cout<<" Weakpoint open for a riposte.";
        std::cout<<" Your turn.\n";
        phase=Phase::Recovery;
    }
    void attack(const std::string& cmd) {
        if (cmd=="wait") advance(1.0);
        else {
            bool shot=cmd=="fire"||cmd=="riposte";
            if (!shot && cmd!="strike" && cmd!="counter" && cmd!="miss") {
                std::cout<<"Use strike, counter, fire, riposte, miss or wait during recovery.\n";return;
            }
            const auto ticket=fight->begin(shot?1:0,cmd=="miss"?"strike":cmd);
            if (!ticket) {std::cout<<"Action unavailable. Check stamina, mana and weakpoint opening.\n";return;}
            if (cmd=="miss") {fight->miss(ticket);std::cout<<"Swing missed.\n";}
            else {
                const auto hit=fight->hit(ticket,cmd=="counter"||shot);
                std::cout<<cmd<<" removed "<<hit.guardLoss<<" guard and "<<hit.healthLoss<<" health.\n";
            }
            advance(.25);
        }
        if (fight->health()==0) {
            std::cout<<"Victory over "<<enemy<<". Back at camp.\n";
            fight.reset();return;
        }
        if (fight->exposed()) {std::cout<<"Weakpoint open. Act again before the mark closes.\n";return;}
        phase=Phase::Tell;
        tell();
    }

public:
    explicit Trial(const std::filesystem::path& root):balance(root),player(balance),
        armour(Json::parse(std::ifstream(root/"armour/catalog.json")).at("sets")),
        attacks(Json::parse(std::ifstream(root/"combat/attacks.json")).at("actors")) {
        player.wield(0,"sainted_sabre");
        player.wield(1,"baroness_glass");
        std::cout<<"Ward trial | simulated 6DoF contacts\nSainted Sabre and Grafting Knuckle pistol equipped.\n";
        help();
    }
    bool run(const std::string& line) {
        std::istringstream in(line);
        std::string cmd,arg,extra;
        if (!(in>>cmd)) return true;
        if (cmd=="quit") return false;
        if (cmd=="status") status();
        else if (cmd=="help") help();
        else if (cmd=="retreat") {fight.reset();std::cout<<"At camp.\n";}
        else if (cmd=="sets") {
            for (const auto& [id,data]:armour.items()) std::cout<<id<<" ("<<data.at("weightClass").get<std::string>()<<")\n";
        } else if (fight) {
            if (phase==Phase::Tell) defend(cmd);else attack(cmd);
        } else if (cmd=="fight") {
            in>>arg;
            if (arg.empty()) arg="warden";
            if (arg!="warden" && arg!="widows_oculus") std::cout<<"Choose warden or widows_oculus.\n";
            else {enemy=arg;fight.emplace(player,enemy);contact=1;phase=Phase::Tell;tell();}
        } else if (cmd=="wear") {
            std::string id;
            in>>arg>>id;
            const auto part=slot(arg);
            if (!part || (id!="bare" && !armour.contains(id))) std::cout<<"Use wear head|body|arms|legs SET_ID or bare. Type sets for IDs.\n";
            else {player.wear(*part,id=="bare"?"":id);std::cout<<arg<<" equipped: "<<id<<'\n';}
        } else if (cmd=="mend") {
            in>>arg;
            const auto part=slot(arg);
            if (!part) std::cout<<"Choose head, body, arms or legs to mend.\n";
            else {
                const auto result=player.champion.cast(Spell::Mend,1,*part);
                if (result==CastResult::Cast) std::cout<<"Mend healed "<<arg<<".\n";
                else if (result==CastResult::Fizzled) std::cout<<"Mend fizzled.\n";
                else std::cout<<"Mend unavailable. Check mana.\n";
            }
        } else if (cmd=="rest") {
            int ticks=1;
            in>>std::ws;
            if (!in.eof() && (!(in>>ticks)||ticks<1||ticks>120||(in>>extra))) std::cout<<"Rest duration must be 1 to 120 ticks.\n";
            else {advance(ticks*Champion::metabolicPeriodSeconds,true);std::cout<<"Rested "<<ticks<<" ticks.\n";}
        } else std::cout<<"At camp. Type fight, rest, mend, wear, sets, status or help.\n";
        if (!player.champion.alive()) {std::cout<<"Your champion has fallen.\n";return false;}
        return true;
    }
};
}

int main(int argc,char** argv) try {
    std::filesystem::path root=".";
    if (argc==2 && argv[1][0]!='-') root=argv[1];
    else if (argc==3 && std::string(argv[1])=="--root") root=argv[2];
    else if (argc!=1) {std::cerr<<"Usage: ward_trial [--root PATH]\n";return 2;}
    Trial trial(root);
    for (std::string line;std::getline(std::cin,line);) if (!trial.run(line)) break;
    return 0;
} catch (const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
