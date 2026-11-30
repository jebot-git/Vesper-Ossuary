#include "rune_casting.hpp"
#include "chained_spellbook.hpp"
#include "controls_scene.hpp"
#include <iostream>

using namespace vesper;
using namespace vr::runes;
namespace {
void require(bool yes,const char* text){if(!yes)throw std::runtime_error(text);}
using Json=nlohmann::json;
void catalog(){
    constexpr std::array category{"Power","Element","Form","Alignment"};
    Json doc={{"glyphs",Json::array()},{"recipes",Json::array()}};
    for(size_t i=0;i<glyphs.size();++i){
        Json path=Json::array();
        for(char digit:glyphs[i].stations){
            const auto p=station(digit);
            path.push_back({int(p.x),int(p.y)});
        }
        doc["glyphs"].push_back({{"name",glyphs[i].name},{"category",category[i/6]},{"path",path}});
    }
    for(const auto& r:recipes)
        doc["recipes"].push_back({{"name",r.name},{"runes",{glyphs[r.tail[0]].name,glyphs[r.tail[1]].name,glyphs[r.tail[2]].name}}});
    std::cout<<doc.dump(2)<<'\n';
}
std::vector<iron::Vec3> pathFor(int id,float scale,float angle=0){
    auto path=glyphs[id].stations;
    std::vector<iron::Vec3> out;
    for(size_t edge=1;edge<path.size();++edge){
        auto a=station(path[edge-1]),b=station(path[edge]);
        for(int i=edge==1?0:1;i<=11;++i){
            const auto t=float(i*i)/121.f; // Uneven hand speed.
            const auto p=(a+(b-a)*t)*scale;
            out.push_back({.12f+p.x*std::cos(angle)-p.y*std::sin(angle)+.001f*std::sin(i*2.f),
                           1.45f+p.x*std::sin(angle)+p.y*std::cos(angle),-.42f+.002f*std::cos(float(i))});
        }
    }
    return out;
}
hands::Input controller(iron::Vec3 tip,bool point){
    hands::Input in{};
    in.grip=hands::Pose{tip+iron::Vec3{0,0,.085f},{}};
    in.squeeze=point?.9f:0.f;
    return in;
}
hands::Input optical(iron::Vec3 tip,bool point){
    using namespace hands;
    Input in{};
    auto joint=[&](int i,iron::Vec3 d){in.optical[i]={Pose{tip+d,{}},true,true};};
    joint(Palm,{0,0,.11f});
    joint(IndexTip,{});joint(IndexMid,{0,0,.033f});joint(IndexProx,{0,0,.068f});
    for(int i:{MiddleProx,RingProx,LittleProx}){
        const float x=(i-MiddleProx+1)*.01f;
        joint(i,{x,0,.07f});joint(i+1,{x,0,.038f});
        joint(i+3,point?iron::Vec3{x,-.026f,.065f}:iron::Vec3{x,0,0});
    }
    return in;
}
struct Writer{
    Caster caster;
    std::array<hands::Input,2> input{};
    hands::Pose head{{0,1.55f,0},{}};
    int side=0;bool useOptical=false;float yaw=0;
    std::optional<Cast> tick(iron::Vec3 tip,bool point,bool onBeat=false){
        auto& in=input[side];
        in=useOptical?optical(tip,point):controller(tip,point);
        const auto q=iron::angles(yaw);
        if(useOptical){
            for(auto& joint:in.optical)if(joint.positionValid)joint.pose.p=tip+rotate(q,joint.pose.p-tip);
        }else{
            in.grip->q=q;
            in.grip->p=tip+rotate(q,{0,0,.085f});
        }
        return caster.step(1.f/90,head,input,{true,true},onBeat);
    }
    std::optional<Cast> trace(int id,bool finalBeat=false){
        const auto path=pathFor(id,.1f);
        tick(path.front(),false);
        for(auto p:path)require(!tick(p,true),"cast before lifting finger");
        iron::WorldMesh mesh;caster.draw(mesh);
        require(!mesh.empty() && mesh.size()%6==0,"missing spectral stroke");
        for(auto& v:mesh)require(v.textured==3 && hands::usablePosition(v.position),"invalid emissive vertex");
        return tick(path.back(),false,finalBeat);
    }
};
void sceneCasting(const char* root,bool occupied){
    vr::ControlsScene scene(root);
    scene.startDungeon(137,2.f,1.5f);
    auto save=scene.checkpoint();
    save["champion"]["experience"][3]=8000;
    save["champion"]["practice"][int(Skill::Air)]=8000;
    if(occupied){
        for(auto& item:save.at("items"))if(item.at("key")=="sainted_sabre"){
            item["place"]="hand";item["slot"]=1;
        }
    }
    scene.restore(save);
    const hands::Pose head{{0,1.55f,0},{}};
    std::array<hands::Input,2> input{};
    auto frame=[&](iron::Vec3 p,bool point){
        input[1]=controller(p,point);
        scene.frame(1.f/90,head,input,false);
    };
    const int before=save.at("champion").at("mana").at("current");
    std::array<int,4> word{0,8,15,22};
    for(size_t stage=0;stage<word.size();++stage){
        const auto path=pathFor(word[stage],.095f);
        frame(path.front(),false);
        for(auto p:path)frame(p,true);
        require(scene.checkpoint().at("champion").at("mana").at("current")==before,"unsealed spell spent mana");
        frame(path.back(),false);
    }
    require(scene.checkpoint().at("champion").at("witchlight")==0,"working fired before siphon arrived");
    for(int i=0;i<39;++i)frame({.12f,1.45f,-.42f},false);
    const auto result=scene.checkpoint();
    const auto& champion=result.at("champion");
    require(champion.at("mana").at("current")==before-(occupied?0:Champion::runeCost(RuneSpell::Witchlight,1)),
            "live casting mana or occupied hand mismatch");
    require(champion.at("witchlight").get<int>()==(occupied?0:6),"live gestures failed to cast Witchlight");
    require(champion.at("knownRunes")==int(!occupied),"experimental cast was gated or failed hand wrote a spell");
    scene.restore(result);
    require(scene.checkpoint()["champion"]["knownRunes"]==champion["knownRunes"],"book lost after load");
    if(occupied){
        const auto& items=result.at("items");
        require(std::any_of(items.begin(),items.end(),[](const auto& i){
            return i.at("key")=="sainted_sabre" && i.at("place")=="hand" && i.at("slot")==1;
        }),"occupied-hand gesture moved sabre");
    }
}

void spellbookPages(){
    vr::ChainedSpellbook book;
    Champion champion;
    auto openAndDraw=[&](iron::Vec3 touch){
        require(book.grip(touch,champion),"page out of reach");
        iron::WorldMesh mesh;book.draw(mesh,{});
        return mesh;
    };
    auto glyphs=[](const iron::WorldMesh& mesh){
        std::vector<int> out;
        for(size_t i=0;i<mesh.size();i+=3)if(mesh[i].textured<0)out.push_back(int(mesh[i].textured));
        return out;
    };
    require(glyphs(openAndDraw({})).empty(),"blank spellbook disclosed a recipe");
    book.close();
    champion.learnRune(RuneSpell::VenomNeedle);
    champion.learnRune(RuneSpell::SecondWind);
    const auto first=glyphs(openAndDraw({}));
    const auto next=glyphs(openAndDraw({.09f,0,.01f}));
    require(!first.empty() && !next.empty() && first!=next,"page corner failed to turn");
    require(glyphs(openAndDraw({-.09f,0,.01f}))==first,"backward page turn");
}
void readWall(const char* root){
    constexpr uint32_t seed=137;
    vr::ControlsScene scene(root);
    scene.startDungeon(seed,2,1.5f,dungeon::DungeonLayout::reliquary(0));
    auto path=scene.physicalRoute();
    hands::Pose head{path.front()*.20f+path.back()*.80f+iron::Vec3{0,1.56f,0},{}};
    scene.frame(0,head,{},false);
    auto eye=scene.worldView(head);
    auto ray=scene.architectureArt()->inscription.value().center-eye.p;
    auto q=iron::angles(std::atan2(-ray.x,-ray.z),std::atan2(ray.y,std::hypot(ray.x,ray.z)));
    head.q=iron::compose(hands::inverse(eye.q),q);
    for(int i=0;i<40;++i)scene.frame(1.f/90,head,{},false);
    require(scene.checkpoint()["champion"]["knownRunes"]==0,"mere entry learned a spell");
    for(int i=0;i<56;++i)scene.frame(1.f/90,head,{},false);
    require(scene.checkpoint()["champion"]["knownRunes"]==(1u<<vr::inscription::working(seed,0)),"reading failed to transcribe floor working");
}

}
int main(int argc,char** argv)try{
    if(argc==2 && std::string_view(argv[1])=="--catalog"){catalog();return 0;}
    for(int id=0;id<int(glyphs.size());++id)for(float angle:{-.11f,0.f,.11f})for(float scale:{.06f,.13f}){
        auto path=pathFor(id,scale,angle);
        if(recognize(id/6,path)!=id)throw std::runtime_error("Unrecognizable "+std::string(glyphs[id].name));
    }
    auto noise=pathFor(6,.015f);
    require(recognize(1,noise)<0,"finger jitter recognized");
    auto scribble=pathFor(4,.1f);
    for(auto& p:scribble)p.z+=p.x*2;
    require(recognize(0,scribble)<0,"out-of-plane stroke recognized");
    require(!pointSignal(optical({},false)).pointing,"open optical hand is pointing");
    auto trigger=controller({},true);trigger.triggerTouched=true;
    require(!pointSignal(trigger).pointing,"index resting on trigger is pointing");
    for(bool opticalHand:{false,true})for(int h:{0,1})for(size_t i=0;i<recipes.size();++i){
        Writer w;w.side=h;w.useOptical=opticalHand;const int power=i%6;
        require(!w.trace(power) && w.caster.progress()==1,"power must lead");
        require(!w.trace(recipes[i].tail[0]) && w.caster.progress()==2,"element order");
        require(!w.trace(recipes[i].tail[1]) && w.caster.progress()==3,"form order");
        auto cast=w.trace(recipes[i].tail[2]);
        const auto spell=vr::runes::Spell(i);
        if(aimed(spell)){
            require(!cast && w.caster.aiming(),"aimed spell fired while drawing");
            // Hold the finger up again and aim at a new point to the side.
            w.yaw=.62f;
            const iron::Vec3 destination{.35f,1.43f,-.56f};
            for(int f=0;f<62;++f)require(!w.tick(destination,true),"aim window too brief");
            for(int f=0;f<10 && !cast;++f)cast=w.tick(destination,true);
            require(cast && length(cast->origin-destination)<.001f && std::abs(cast->direction.x)>.55f,
                    "shot used inscription origin or direction");
        }
        require(cast && cast->spell==spell && !cast->release && cast->power==power+1 && cast->hand==h &&
                cast->direction.z<-.8f && w.caster.progress()==0,"wrong completed spell");
        w.caster.approve(*cast);
        iron::WorldMesh initial;w.caster.draw(initial);
        const iron::Vec3 palm{.27f,1.32f,-.48f};
        for(int f=0;f<32;++f)require(!w.tick(palm,false),"siphon too short");
        iron::WorldMesh drawn;w.caster.draw(drawn);
        auto distance=[&](const iron::WorldMesh& mesh){
            float total=0;for(auto v:mesh)total+=length(v.position-palm);
            return total/mesh.size();
        };
        require(!drawn.empty() && distance(drawn)<distance(initial)*.45f,"word did not converge into hand");
        std::optional<Cast> released;
        for(int f=0;f<12 && !released;++f)released=w.tick(palm,false);
        require(released && released->release && length(released->origin-palm)<.002f,"release failed to follow hand");
    }
    for(bool opticalHand:{false,true})for(int hand:{0,1}){
        Writer timed;timed.side=hand;timed.useOptical=opticalHand;
        const auto& recipe=recipes[1];
        require(!timed.trace(0) && !timed.trace(recipe.tail[0]) && !timed.trace(recipe.tail[1]),"timed word fired early");
        require(!timed.trace(recipe.tail[2],true) && timed.caster.aiming(),"timed aimed rune did not enter aim");
        std::optional<Cast> cast;
        for(int i=0;i<75 && !cast;++i)cast=timed.tick({.2f,1.4f,-.4f},true,false);
        require(cast && cast->timedStrokes==1,"fourth-stroke beat lost during aiming delay");
        timed.caster.approve(*cast);std::optional<Cast> release;
        for(int i=0;i<50 && !release;++i)release=timed.tick({.2f,1.4f,-.4f},false,false);
        require(release && release->release && release->timedStrokes==1,"timed stroke lost during siphon");
    }
    Writer lost;auto path=pathFor(0,.1f);
    lost.tick(path.front(),false);
    for(auto p:path)lost.tick(p,true);
    lost.input={};lost.caster.step(.01f,lost.head,lost.input,{true,true});
    lost.tick(path.back(),false);
    require(!lost.caster.progress(),"tracking loss sealed a rune");
    Writer occupied;
    for(auto p:path){
        occupied.input[0]=controller(p,true);
        occupied.caster.step(.01f,occupied.head,occupied.input,{false,true});
    }
    require(!occupied.caster.progress(),"occupied hand wrote a rune");
    Writer waiting;
    for(int id:{0,9,14,18})require(!waiting.trace(id),"early attack release");
    for(int f=0;f<280;++f)require(!waiting.tick({.2f,1.4f,-.4f},false),"relaxed finger aimed");
    require(!waiting.caster.aiming() && !waiting.caster.progress(),"unpointed offensive word never expired");

    Writer unknown;unknown.trace(0);unknown.trace(6);unknown.trace(12);
    require(!unknown.trace(18) && unknown.caster.progress()==0,"unknown word cast");
    unknown.trace(0);
    for(int i=0;i<125;++i)unknown.caster.step(.1f,unknown.head,{}, {true,true});
    require(unknown.caster.progress()==0,"stale word survived timeout");
    if(argc!=2)throw std::runtime_error("Usage: check_rune_casting ROOT | --catalog");
    spellbookPages();readWall(argv[1]);
    sceneCasting(argv[1],true);sceneCasting(argv[1],false);
    std::cout<<"24 glyphs, eight complete spells, both input sources and live mana/occupied-hand traces passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
