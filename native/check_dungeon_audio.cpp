#include "dungeon_audio.hpp"
#include <SDL.h>
#include <iostream>

namespace {
using namespace vesper::vr;
using vesper::hands::Pose;

void require(bool condition,const char* explanation){
    if(!condition) throw std::runtime_error(explanation);
}
std::array<double,2> ears(DungeonMixer& mix,size_t frames){
    std::vector<float> output(frames*2);
    mix.mix(output);
    std::array<double,2> energy{};
    for(size_t i=0;i<output.size();++i){
        const float s=output[i];
        require(std::isfinite(s) && std::abs(s)<=.92001f,"Nonfinite or clipped output");
        energy[i%2]+=double(s)*s;
    }
    return energy;
}
}

int main(int argc,char** argv) try {
    if(argc!=2) return 2;
    DungeonMixer mixer(argv[1]);
    SoundEvent bell{"audio/ward_bell.wav",{1.2f,0,0},1,SoundPriority::Foreground};
    auto render=[&](Pose pose){
        mixer.silence();
        mixer.update(pose,{&bell,1},{},0);
        return ears(mixer,9600);
    };
    const auto right=render({});
    const auto left=render({{},iron::angles(iron::pi)});
    require(right[1]>right[0]*1.05 && left[0]>left[1]*1.05,
            "A fixed world emitter must change ears when the listener turns");
    bell.position={0,0,-1};
    const auto near=render({});
    bell.position.z=-12;
    const auto far=render({});
    require(near[0]+near[1]>(far[0]+far[1])*2,"Dungeon-metre distance attenuation");
    mixer.update({},{},"",1);
    require(ears(mixer,4096)[0]==0,"A portal must retire prior room voices");

    mixer.update({},{},"audio/foley/district_0.wav",1);
    auto ambience=ears(mixer,48000);
    require(ambience[0]>0 && ambience[0]==ambience[1],"Diffuse district bus");
    // Run across a complete loop, then switch districts during playback.
    for(int i=0;i<9;++i) require(ears(mixer,48000)[0]>0,"Unexpected silence in room loop");
    mixer.update({},{},"audio/foley/district_1.wav",3);
    require(ears(mixer,9600)[0]>0,"District-crossfade continuity");
    mixer.silence();
    require(ears(mixer,1024)[0]==0,"Pause must clear ambience and spatial tails");

    std::vector<SoundEvent> burst(iron::SpatialAudio::sourceLimit,
        {"audio/ward_bell.wav",{0,0,-1},6,SoundPriority::Foreground});
    burst.push_back({"audio/ward_bell.wav",{0,0,2},1,SoundPriority::Background});
    const auto dropped=mixer.statistics().dropped;
    mixer.update({},burst,"",1);
    require(mixer.statistics().dropped>dropped,"Background event displaced a foreground voice");
    require(ears(mixer,1024)[0]>0,"No audible foreground voices");

    DungeonAudio device(argv[1]);
    require(device.available(),"SDL test output could not open");
    ControlsScene scene(argv[1]);
    scene.startDungeon(137,3,3);
    const Pose head{{0,1.60f,0},{}};
    scene.frame(1.f/90,head,{},false);
    device.update(scene,scene.worldView(head));
    SDL_Delay(50);
    device.suspend();
    std::cout<<"Mecha binaural direction, range, priority, district loop, portal and SDL device passed\n";
    return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
