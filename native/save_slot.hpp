#pragma once
#include "controls_scene.hpp"
#include <cstdlib>
#include <unistd.h>

namespace vesper::vr {
inline std::filesystem::path defaultSlot(){
#ifdef _WIN32
    if(auto appData=std::getenv("LOCALAPPDATA");appData && *appData)
        return std::filesystem::path(appData)/"Vesper Ossuary/descent.json";
#endif
    if(auto dir=std::getenv("XDG_STATE_HOME");dir && std::filesystem::path(dir).is_absolute())
        return std::filesystem::path(dir)/"vesper-ossuary/descent.json";
    if(auto home=std::getenv("HOME");home && *home)
        return std::filesystem::path(home)/".local/state/vesper-ossuary/descent.json";
    throw std::runtime_error("No user state directory for the save slot");
}
inline void writeSlot(const std::filesystem::path& path,const ControlsScene& scene){
    if(!path.parent_path().empty())std::filesystem::create_directories(path.parent_path());
    auto staged=path;staged+=".tmp."+std::to_string(getpid());
    try{
        std::ofstream out;
        out.exceptions(std::ios::badbit|std::ios::failbit);
        out.open(staged);out<<scene.checkpoint().dump(2)<<'\n';out.close();
        std::filesystem::rename(staged,path);
    }catch(...){
        std::error_code ignored;std::filesystem::remove(staged,ignored);throw;
    }
}
inline bool readSlot(const std::filesystem::path& path,ControlsScene& scene){
    if(!std::filesystem::exists(path))return false;
    const auto doc=Json::parse(std::ifstream(path));
    scene.restore(doc);return true;
}
inline void removeSlotFiles(const std::filesystem::path& path){
    std::error_code ec;
    std::filesystem::remove(path,ec);
    const auto dir=path.parent_path();
    const auto base=path.filename().string();
    if(!dir.empty() && !base.empty() && std::filesystem::exists(dir,ec)){
        const std::string tmpPrefix=base+".tmp";
        const std::string bakPrefix=base+".bak";
        for(std::filesystem::directory_iterator it(dir,ec),end; !ec && it!=end; it.increment(ec)){
            const auto name=it->path().filename().string();
            if(name.starts_with(tmpPrefix) || name.starts_with(bakPrefix)){
                std::error_code remEc;
                std::filesystem::remove(it->path(),remEc);
            }
        }
    }
}
inline void resetSlot(const std::filesystem::path& path,const ControlsScene& scene){
    removeSlotFiles(path);
    writeSlot(path,scene);
}
}
