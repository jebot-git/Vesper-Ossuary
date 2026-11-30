// Timestamped playtest trajectory. Write failure markers immediately so a
// process interruption after a button press preserves the tester's report.
#pragma once
#include "dungeon_layout.hpp"
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <system_error>
#include <cerrno>
#include <ctime>

namespace vesper::vr {
class NavigationRecording {
    using Clock=std::chrono::steady_clock;
    using Json=nlohmann::json;
    Clock::time_point start=Clock::now(),lastFlush=start;
    std::unique_ptr<FILE,int(*)(FILE*)> file{nullptr,std::fclose};
    std::filesystem::path logPath;
    hands::Pose stage{},world{};
    hands::Pose bounded{};
    int room=-1,floor=-1,lastSampleRoom=-1;
    unsigned failures=0;
    bool tracked=false,pressed=false;
    float sinceSample=0;

    static Json pose(const hands::Pose& p){
        return {{"position_m",{p.p.x,p.p.y,p.p.z}},{"orientation_xyzw",{p.q.x,p.q.y,p.q.z,p.q.w}}};
    }
    void write(Json row){
        row["elapsed_ms"]=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-start).count();
        row["unix_ms"]=std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        const auto line=row.dump()+"\n";
        if(std::fwrite(line.data(),1,line.size(),file.get())!=line.size())
            throw std::runtime_error("Could not write navigation recording");
    }
    Json location(const char* event) const{
        Json row={{"event",event},{"tracked",tracked}};
        if(room>=0){
            row["room"]=room;row["floor"]=floor;
            row["stage_head"]=pose(stage);row["world_head"]=pose(world);
            row["bounded_head"]=pose(bounded);
        }
        return row;
    }
    void button(bool down){
        if(down && !pressed){
            auto row=location("generator_failure");
            row["input"]="left_y_click";row["failure_number"]=++failures;
            write(std::move(row));flush();
        }
        pressed=down;
    }
public:
    explicit NavigationRecording(const std::filesystem::path& directory){
        std::filesystem::create_directories(directory);
        const auto stamp=std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        for(unsigned index=0;;++index){
            logPath=directory/("route-"+std::to_string(stamp)+"-"+std::to_string(index)+".jsonl");
            file.reset(std::fopen(logPath.string().c_str(),"wbx"));
            if(file)break;
            if(errno!=EEXIST)throw std::system_error(errno,std::generic_category(),"Create navigation recording");
        }
    }
    const std::filesystem::path& path() const {return logPath;}
    void begin(uint32_t seed,float width,float depth,const char* reference="unspecified",hands::Pose origin={}){
        tracked=false;room=lastSampleRoom=-1;
        write({{"event","session"},{"format",1},{"seed",seed},{"width_m",width},{"depth_m",depth},
               {"reference_space",reference},{"footprint_origin_in_reference",pose(origin)}});
        flush();
    }
    void sample(float dt,const hands::Pose& head,const dungeon::DungeonLayout& layout,bool yDown){
        stage=head;bounded=head;bounded.p=layout.boundedTrackedPosition(head.p);world=layout.world(head);
        room=layout.index();floor=layout.room().level+1;
        sinceSample+=std::max(0.f,dt);
        const bool record=!tracked || room!=lastSampleRoom || sinceSample>=.1f;
        tracked=true;
        if(record){
            write(location("route"));
            sinceSample=0;lastSampleRoom=room;
        }
        button(yDown);
        if(Clock::now()-lastFlush>std::chrono::seconds(1))flush();
    }
    void untrackedButton(bool down){inactive();button(down);}
    void referenceChange(bool poseValid,hands::Pose previousSpacePose){
        write({{"event","reference_space_change"},{"pose_valid",poseValid},
               {"new_origin_in_previous_reference",pose(previousSpacePose)}});
        flush();
    }
    void inactive(){
        if(tracked){tracked=false;write(location("tracking_lost"));flush();}
    }
    void flush(){
        if(std::fflush(file.get())!=0)throw std::runtime_error("Could not flush navigation recording");
        lastFlush=Clock::now();
    }
};
}
