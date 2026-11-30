#include "dungeon_light.hpp"
#include "dungeon_motion.hpp"
#include <iostream>

namespace {
using namespace vesper::vr;
void require(bool value,const char* reason) {if(!value)throw std::runtime_error(reason);}
void check(const DungeonMotion& motion,const ControlsArt& art,const std::string& asset,const vesper::Json& anatomy) {
    WorldMesh original;
    art.draw(original,asset,{});
    for(float gait:{0.f,1.f,.5f}) {
        bool moved=false;
        WorldMesh pose,first;
        for(double t:{0.,.27,.54,.76,1.12}) {
            pose.clear();
            motion.draw(pose,art,asset,{},1,t,gait);
            require(pose.size()==original.size(),"Skinned corner count");
            for(size_t i=0;i<pose.size();++i) {
                const auto& a=pose[i];const auto& b=original[i];
                require(a.u==b.u && a.v==b.v && iron::length(a.color-b.color)==0,"Motion altered texture");
                const float displacement=iron::length(a.position-b.position);
                require(std::isfinite(displacement) && displacement<2,"Invalid bone transform");
                if(!first.empty())moved|=iron::length(a.position-first[i].position)>.004f;
            }
            if(first.empty())first=pose;
        }
        require(moved,"Stationary animated skin");
        // Transform and scale the final sampled pose as the scene does at a portal.
        WorldMesh placed;
        Pose frame{{-2.5f,.45f,1.35f},iron::angles(.86f)};
        motion.draw(placed,art,asset,frame,.72f,1.12,gait);
        for(size_t i=0;i<pose.size();++i)
            require(iron::length(vesper::hands::apply(frame,pose[i].position*.72f)-placed[i].position)<.0001f,"Actor placement");
    }
    WorldMesh stunned,held;
    motion.draw(stunned,art,asset,{},1,0,0,0,-1,false,.4);
    motion.draw(held,art,asset,{},1,1,0,0,-1,false,1.4);
    bool recoiled=false;
    for(size_t i=0;i<stunned.size();++i){
        require(iron::length(stunned[i].position-held[i].position)<.0001f,"stagger released before counter window closed");
        recoiled|=iron::length(stunned[i].position-original[i].position)>.01f;
    }
    require(recoiled,"stagger pose missing");
    for(bool counter:{false,true}){
        const double release=(counter?20.:28.)/30;
        const double duration=(counter?36.:48.)/30;
        const double tell=(counter?15.:24.)/30;
        std::array<WorldMesh,4> injured;
        for(int stage=0;stage<=3;++stage)
            motion.draw(injured[stage],art,asset,{},1,0,0,stage,tell,counter);
        std::vector<bool> removed(original.size());
        for(const auto& run:anatomy.at("runs")){
            const size_t first=3*run[0].get<size_t>(),n=3*run[1].get<size_t>();
            std::fill_n(removed.begin()+first,n,true);
        }
        // Reconstruct the full torn pose from stage two, where the limb is still attached.
        auto torn=[&](size_t i){
            const auto a=injured[0][i].position;
            return a+(injured[2][i].position-a)*(1.f/.68f);
        };
        float all=1e8f,survivor=1e8f;
        for(size_t i=0;i<original.size();++i){
            const float y=torn(i).y;
            all=std::min(all,y);
            if(!removed[i])survivor=std::min(survivor,y);
        }
        const Vec3 drop{0,survivor-all,0};
        if(asset.ends_with("/salter_of_names.glb"))require(drop.y>.02f,"severed claw did not exercise support transfer");
        float maximum=0;
        for(size_t i=0;i<original.size();++i){
            const auto a=injured[0][i].position,b=torn(i);
            maximum=std::max(maximum,iron::length(b-a));
            require(iron::length(injured[1][i].position-(a+(b-a)*.32f))<.0001f,"Attached stage blend left trajectory");
            require(iron::length(injured[3][i].position-(b-drop))<.0001f,"Survivor did not settle onto remaining supports");
        }
        auto weapon=[&](int stage){return motion.socket(asset,{},stage,tell,counter,"weapon");};
        require(iron::length(weapon(3)-(weapon(0)+(weapon(2)-weapon(0))*(1.f/.68f)-drop))<.0001f,
                "Severed skin and weapon socket disagree on support height");
        require(maximum>.015f,"Rupture did not alter the combat silhouette");
        WorldMesh drawn,ended;
        motion.draw(drawn,art,asset,{},1,0,0,3,duration,counter);
        motion.draw(ended,art,asset,{},1,0,0,3,duration+1,counter);
        for(size_t i=0;i<drawn.size();++i)
            require(iron::length(drawn[i].position-ended[i].position)<.0001f,"One-shot wrapped at recovery");
        const auto organ=motion.socket(asset,{},3,release,counter,"weapon");
        Pose placed{{-2,.6f,1},iron::angles(-.81f)};
        const auto world=motion.socket(asset,placed,3,release,counter,"weapon",.72f);
        require(iron::length(vesper::hands::apply(placed,organ*.72f)-world)<.0001f,"Combat emitter diverged from world pose");
    }

}
}
int main(int argc,char** argv) try {
    if(argc!=2)throw std::runtime_error("Usage: check_dungeon_motion ROOT");
    vesper::vr::DungeonMotion motion(argv[1]);
    vesper::vr::ControlsArt art(argv[1]);
    const auto anatomy=vesper::Json::parse(std::ifstream(std::filesystem::path(argv[1])/"combat/anatomy.json"));
    for(unsigned i=0;i<8;++i){
        const std::string name=vesper::vr::dungeonDenizen(i);
        check(motion,art,name=="warden"?"assets/warden.glb":"assets/enemies/"+name+".glb",anatomy.at(name));
    }
    std::cout<<"Eight district denizens passed gait, staged injury, combat socket and recovery checks\n";
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
