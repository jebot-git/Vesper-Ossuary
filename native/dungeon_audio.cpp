#include "dungeon_audio.hpp"
#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <climits>
#include <cstring>
#include <iostream>
#include <numeric>

namespace vesper::vr {
namespace {
constexpr int sampleRate=48000;
// The Mecha attenuation curve uses vehicle-scale distances. Sixteen engine units
// per dungeon metre puts its half-amplitude point just over five metres away.
constexpr float unitsPerMetre=16.f;
constexpr float bedGain=.36f;
constexpr float bedSlew=bedGain/(sampleRate*.12f);

std::vector<float> loadSample(const std::filesystem::path& path, bool loop) {
    SDL_AudioSpec spec{};
    Uint8* raw=nullptr;
    Uint32 length=0;
    if(!SDL_LoadWAV(path.string().c_str(),&spec,&raw,&length))
        throw std::runtime_error(path.string()+" "+SDL_GetError());
    std::unique_ptr<Uint8,decltype(&SDL_FreeWAV)> owned(raw,SDL_FreeWAV);
    const unsigned bytes=SDL_AUDIO_BITSIZE(spec.format)/8;
    if(spec.channels!=1 || spec.freq<=0 || !bytes || !length || length%bytes)
        throw std::runtime_error("Expected a mono SFX sample in "+path.string());
    SDL_AudioCVT cvt{};
    const int conversion=SDL_BuildAudioCVT(&cvt,spec.format,1,spec.freq,AUDIO_F32SYS,1,sampleRate);
    if(conversion<0) throw std::runtime_error(SDL_GetError());
    // Use the engine's cyclic resampling pads at the seam of a repeating bed.
    size_t pad=0;
    if(loop && spec.freq!=sampleRate){
        const size_t phase=spec.freq/std::gcd(spec.freq,sampleRate);
        const size_t padFrames=(64+phase-1)/phase*phase;
        if(padFrames<length/bytes) pad=padFrames*bytes;
    }
    const size_t padded=length+2*pad;
    if(padded*std::max(1,cvt.len_mult)>size_t(INT_MAX))
        throw std::runtime_error("Oversized SFX sample "+path.string());
    std::vector<Uint8> converted(padded*std::max(1,cvt.len_mult));
    std::memcpy(converted.data()+pad,raw,length);
    if(pad){
        std::memcpy(converted.data(),raw+length-pad,pad);
        std::memcpy(converted.data()+pad+length,raw,pad);
    }
    cvt.buf=converted.data();
    cvt.len=int(padded);
    if(conversion && SDL_ConvertAudio(&cvt)<0) throw std::runtime_error(SDL_GetError());
    const size_t frames=(conversion?cvt.len_cvt:cvt.len)/sizeof(float);
    const size_t trim=pad/bytes*sampleRate/spec.freq;
    if(frames<=2*trim) throw std::runtime_error("Empty SFX sample "+path.string());
    std::vector<float> pcm(frames-2*trim);
    std::memcpy(pcm.data(),converted.data()+trim*sizeof(float),pcm.size()*sizeof(float));
    return pcm;
}

iron::SpatialAudio::Priority voicePriority(SoundPriority priority){
    using Priority=iron::SpatialAudio::Priority;
    switch(priority){
    case SoundPriority::Background: return Priority::Background;
    case SoundPriority::Foreground: return Priority::Foreground;
    default: return Priority::Normal;
    }
}
}

DungeonMixer::DungeonMixer(const std::filesystem::path& root){
    auto load=[&](const std::filesystem::path& path){
        const bool loop=path.filename().string().starts_with("district_");
        samples.emplace(path.lexically_relative(root).generic_string(),loadSample(path,loop));
    };
    load(root/"audio/ward_bell.wav");
    for(const auto* folder:{"combat","foley"})
        for(const auto& file:std::filesystem::recursive_directory_iterator(root/"audio"/folder))
            if(file.is_regular_file() && file.path().extension()==".wav") load(file.path());
}

void DungeonMixer::update(const hands::Pose& listener,std::span<const SoundEvent> events,
                          const std::string& bedPath,int chamber){
    if(chamber!=currentChamber){
        spatial.clear();
        currentChamber=chamber;
    }
    spatial.listener({listener.p*unitsPerMetre,iron::rotate(listener.q,{1,0,0}),
        iron::rotate(listener.q,{0,1,0}),iron::rotate(listener.q,{0,0,1})});
    const auto found=samples.find(bedPath);
    const auto* wanted=found==samples.end()?nullptr:&found->second;
    if(wanted!=bed.data){
        previousBed=bed;
        bed={wanted,0,0};
    }
    for(const auto& event:events){
        const auto it=samples.find(event.path);
        if(it!=samples.end())
            spatial.play(it->second,event.position*unitsPerMetre,event.gain,1,voicePriority(event.priority));
    }
}

void DungeonMixer::silence(){
    spatial.clear();
    bed={}; previousBed={}; limiterGain=1; currentChamber=-2;
}

void DungeonMixer::mix(std::span<float> stereo){
    std::fill(stereo.begin(),stereo.end(),0.f);
    spatial.mixAdd(stereo);
    auto tick=[](Bed& source,float target){
        if(!source.data) return 0.f;
        source.gain+=std::clamp(target-source.gain,-bedSlew,bedSlew);
        const float sample=(*source.data)[source.cursor]*source.gain;
        if(++source.cursor==source.data->size()) source.cursor=0;
        if(source.gain==0) source={};
        return sample;
    };
    for(size_t i=0;i+1<stereo.size();i+=2){
        const float room=tick(bed,bedGain)+tick(previousBed,0);
        auto& l=stereo[i]; auto& r=stereo[i+1];
        l+=room; r+=room;
        const float peak=std::max(std::abs(l),std::abs(r));
        const float target=peak>.92f?.92f/peak:1.f;
        limiterGain=std::min(target,limiterGain+(1-limiterGain)*.0002f);
        l*=limiterGain*masterGain; r*=limiterGain*masterGain;
    }
}

DungeonAudio::DungeonAudio(const std::filesystem::path& root){
    if(SDL_InitSubSystem(SDL_INIT_AUDIO)!=0){
        std::cerr<<"Audio unavailable: "<<SDL_GetError()<<'\n';
        return;
    }
    SDL_AudioSpec want{};
    want.freq=sampleRate; want.format=AUDIO_F32SYS; want.channels=2; want.samples=512;
    want.callback=[](void* user,Uint8* bytes,int length){
        static_cast<DungeonAudio*>(user)->mixer->mix({reinterpret_cast<float*>(bytes),size_t(length)/sizeof(float)});
    };
    want.userdata=this;
    device=SDL_OpenAudioDevice(nullptr,0,&want,nullptr,0);
    if(!device){
        std::cerr<<"Audio unavailable: "<<SDL_GetError()<<'\n';
        return;
    }
    try { mixer=std::make_unique<DungeonMixer>(root); }
    catch(...){ SDL_CloseAudioDevice(device); device=0; SDL_QuitSubSystem(SDL_INIT_AUDIO); throw; }
}

DungeonAudio::~DungeonAudio(){
    if(device) SDL_CloseAudioDevice(device);
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

void DungeonAudio::update(ControlsScene& scene,const hands::Pose& listener){
    auto events=scene.takeSounds();
    if(!device) return;
    if(scene.soundPaused() || scene.soundGain()==0){suspend(); return;}
    const auto bedPath=scene.soundBed();
    SDL_LockAudioDevice(device);
    mixer->setGain(scene.soundGain());
    mixer->update(listener,events,bedPath,scene.chamber());
    SDL_UnlockAudioDevice(device);
    if(!active){
        SDL_PauseAudioDevice(device,0);
        active=true;
    }
}
void DungeonAudio::suspend(){
    if(!active) return;
    SDL_PauseAudioDevice(device,1);
    mixer->silence();
    active=false;
}
}
