#include "navigation_recording.hpp"
#include <fstream>
#include <iostream>
#include <set>
#include <vector>
#include <cstdlib>

using namespace vesper;
using Json=nlohmann::json;
void require(bool ok,const char* text){if(!ok)throw std::runtime_error(text);}
int main(){
    char pattern[]="/tmp/vesper-record-test-XXXXXX";
    const auto raw=::mkdtemp(pattern);
    if(!raw)return 1;
    const std::filesystem::path dir(raw);
    try{
        for(bool expanded:{false,true}){
            dungeon::DungeonLayout layout(137,{2.f,1.8f},expanded);
            int checked=0;
            for(int id=0;id<dungeon::DungeonLayout::roomIdLimit;++id){
                if(!layout.containsRoom(id))continue;layout.enter(id);auto path=layout.stagePath(id);
                require(path.size()>=2,"missing generated room path");
                for(auto p:path)require(std::isfinite(p.x+p.z)&&std::abs(p.x)<=1.0001f&&std::abs(p.z)<=.9001f,"generated path outside playspace");
                ++checked;
            }
            require(checked>100,"insufficient generator coverage");layout.enter(0);
            auto route=layout.stagePath(layout.index());
            require(route.size()>=2,"missing route");
            for(const auto& p:route)require(std::isfinite(p.x+p.z)&&std::abs(p.x)<=1.0001f&&std::abs(p.z)<=.9001f,"invalid tracked route");
            vr::NavigationRecording recording(dir);
            recording.begin(137,2.f,1.8f);
            hands::Pose head{};head.p=route.front();head.p.y=1.66f;
            recording.sample(.02f,head,layout,false);
            recording.sample(.02f,head,layout,true);
            recording.sample(.02f,head,layout,true);
            recording.sample(.02f,head,layout,false);
            recording.sample(.02f,head,layout,true);
            recording.untrackedButton(true);
            recording.untrackedButton(false);
            recording.untrackedButton(true);
            recording.untrackedButton(true);
            recording.begin(138,2.f,1.8f);
            recording.sample(.02f,head,layout,true);
            recording.sample(.02f,head,layout,false);
            recording.sample(.02f,head,layout,true);
            recording.flush();
        }
        size_t files=0;
        for(const auto& entry:std::filesystem::directory_iterator(dir)){
            ++files;std::ifstream input(entry.path());std::vector<Json> events;std::string line;
            while(std::getline(input,line))events.push_back(Json::parse(line));
            std::vector<Json> failures;int sessions=0,loss=0,routes=0;
            for(const auto& row:events){auto event=row.at("event").get<std::string>();
                if(event=="session")++sessions;
                else if(event=="route"){++routes;require(row.at("tracked")==true,"route not tracked");require(row.contains("stage_head")&&row.contains("world_head"),"missing poses");}
                else if(event=="tracking_lost")++loss;
                else if(event=="generator_failure")failures.push_back(row);
                else throw std::runtime_error("unexpected event");
            }
            require(sessions==2&&loss==1&&routes>=2,"missing session, tracking loss or route");
            require(failures.size()==4,"failure button edge count");
            for(size_t i=0;i<failures.size();++i)require(failures[i].at("failure_number")==i+1,"failure numbering");
            require(failures[0].at("tracked")==true&&failures[1].at("tracked")==true&&failures[2].at("tracked")==false&&failures[3].at("tracked")==true,"failure tracking state");
        }
        require(files==2,"recording filenames collided");
        std::filesystem::remove_all(dir);
        std::cout<<"navigation recording passed\n";
    }catch(const std::exception& e){std::filesystem::remove_all(dir);std::cerr<<e.what()<<'\n';return 1;}
}
