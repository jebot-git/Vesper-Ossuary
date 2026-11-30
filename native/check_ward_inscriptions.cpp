#include "ward_inscription.hpp"
#include <iostream>
#include <set>

using namespace vesper;
using namespace vr;

int main()try{
    using Layout=dungeon::DungeonLayout;
    for(auto seed:{0u,17u,137u,0xffffffffu}){
        std::set<size_t> seen;
        for(int floor=0;floor<8;++floor)seen.insert(inscription::working(seed,floor));
        if(seen.size()!=runes::recipes.size())throw std::runtime_error("Repeated floor working");
        for(auto bounds:{dungeon::Playspace{.6f,.6f},dungeon::Playspace{2.f,1.5f},dungeon::Playspace{4.5f,3.5f}}){
            Layout layout(seed,bounds);
            for(int floor=0;floor<8;++floor){
                layout.enter(Layout::reliquary(floor));
                const auto art=buildDungeonArt(layout.room());
                if(!art.inscription)throw std::runtime_error("Missing writing wall");
                const auto& mount=*art.inscription;
                if(mount.halfWidth<.34f || !layout.room().walkable(mount.center+mount.inward*.45f))
                    throw std::runtime_error("Inscription has no reading space");
                // Reserve a full-sized face in front of the masonry and keep its script on the visible side.
                WorldMesh script;
                const auto frame=Pose{mount.center,iron::angles(std::atan2(mount.inward.x,mount.inward.z))};
                inscription::draw(script,frame,mount.halfWidth,seed,floor);
                if(script.empty() || script.size()>3600 || script.size()%3)throw std::runtime_error("Writing mesh budget");
                for(const auto& v:script){
                    if(!hands::usablePosition(v.position) || dot(v.position-mount.center,mount.inward)<-.001f)
                        throw std::runtime_error("Writing behind wall");
                }
                layout.enter(Layout::roomId(floor,0));
                if(buildDungeonArt(layout.room()).inscription)throw std::runtime_error("Working duplicated in entrance");
            }
        }
    }
    std::cout<<"Eight different environmental workings, readable across three playspaces and four seeds\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
