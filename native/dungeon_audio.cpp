#include "dungeon_audio.hpp"
#include "redesigned_sfx.hpp"
#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <climits>
#include <cstring>
#include <iostream>
#include <numeric>
#include <chrono>
#include <fstream>

namespace vesper::vr {
namespace {
constexpr int sampleRate=48000;
constexpr int musicSampleRate=32000;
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

std::vector<int16_t> loadMusic(const std::filesystem::path& path) {
    // The packer writes little-endian, stereo 16-bit PCM WAV at 32 kHz.
    // Read the data chunk directly, avoiding both an SDL conversion workspace
    // and a second float copy of an entire song.
    std::ifstream in(path,std::ios::binary);
    auto read=[&](char* bytes,std::streamsize n){if(!in.read(bytes,n))throw std::runtime_error("Truncated rhythm WAV "+path.string());};
    auto u32=[&](){unsigned char b[4];read(reinterpret_cast<char*>(b),4);return uint32_t(b[0])|(uint32_t(b[1])<<8)|(uint32_t(b[2])<<16)|(uint32_t(b[3])<<24);};
    auto u16=[&](){unsigned char b[2];read(reinterpret_cast<char*>(b),2);return uint16_t(b[0])|(uint16_t(b[1])<<8);};
    char id[4];read(id,4);if(std::memcmp(id,"RIFF",4))throw std::runtime_error("Invalid rhythm WAV "+path.string());
    (void)u32();read(id,4);if(std::memcmp(id,"WAVE",4))throw std::runtime_error("Invalid rhythm WAV "+path.string());
    bool format=false;
    while(in){
        read(id,4);const auto size=u32();const auto start=in.tellg();
        if(!std::memcmp(id,"fmt ",4)){
            if(size<16)throw std::runtime_error("Invalid rhythm WAV format "+path.string());
            const auto type=u16(),channels=u16();const auto rate=u32();(void)u32();(void)u16();const auto bits=u16();
            format=type==1 && channels==2 && rate==musicSampleRate && bits==16;
        }else if(!std::memcmp(id,"data",4)){
            if(!format || !size || size%4)throw std::runtime_error("Unsupported rhythm WAV format "+path.string());
            std::vector<int16_t> result(size/2);read(reinterpret_cast<char*>(result.data()),size);
#if SDL_BYTEORDER == SDL_BIG_ENDIAN
            for(auto& sample:result)sample=static_cast<int16_t>(SDL_Swap16(static_cast<uint16_t>(sample)));
#endif
            return result;
        }
        in.seekg(start+std::streamoff(size+(size&1)));if(!in)throw std::runtime_error("Invalid rhythm WAV chunk "+path.string());
    }
    throw std::runtime_error("Missing rhythm WAV data "+path.string());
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
        const auto name=path.filename().string();
        const bool loop=name.starts_with("district_") || name.starts_with("bed_");
        samples.emplace(path.lexically_relative(root).generic_string(),loadSample(path,loop));
    };
    load(root/"audio/ward_bell.wav");
    for(const auto* folder:{"combat","foley"})
        for(const auto& file:std::filesystem::recursive_directory_iterator(root/"audio"/folder))
            if(file.is_regular_file() && file.path().extension()==".wav") load(file.path());
    for(const auto* bank:sfx::banks){
        const auto directory=root/sfx::root/bank;
        const auto manifest=Json::parse(std::ifstream(directory/"manifest.json"));
        for(const auto& cue:manifest.at("cues")){
            const std::filesystem::path wav=cue.at("wav").get<std::string>();
            if(wav.parent_path()!="wav" || wav.extension()!=".wav")
                throw std::runtime_error("Invalid sound effect path in "+directory.string());
            load(directory/wav);
        }
    }
    for(const auto& study:sfx::studies)
        roomDetails.emplace(sfx::environment(study.bed), &samples.at(sfx::environment(study.architecture)));
    constexpr std::string_view legacyBed="audio/foley/district_";
    for(const auto& [path,pcm]:samples){
        if(!path.starts_with(legacyBed))continue;
        const auto detail=samples.find("audio/foley/architecture_"+path.substr(legacyBed.size()));
        if(detail!=samples.end())roomDetails.emplace(path,&detail->second);
    }
    if(auto rain=samples.find(sfx::environment("bed_03_orchard"));rain!=samples.end())
        rainBed=&rain->second;
    else if(auto legacyRain=samples.find("audio/foley/district_3.wav");legacyRain!=samples.end())
        rainBed=&legacyRain->second;
    if(auto city=samples.find(std::string(sfx::cityBedPath));city!=samples.end()){
        cityBed=&city->second;
        if(auto belfry=samples.find(std::string(sfx::cityArchitecturePath));belfry!=samples.end())
            roomDetails.emplace(std::string(sfx::cityBedPath),&belfry->second);
    }
}

void DungeonMixer::update(const hands::Pose& listener,std::span<const SoundEvent> events,
                          const std::string& bedPath,int chamber){
    if(chamber!=currentChamber){
        spatial.clear();
        currentChamber=chamber;
    }
    spatial.listener({listener.p*unitsPerMetre,iron::rotate(listener.q,{1,0,0}),
        iron::rotate(listener.q,{0,1,0}),iron::rotate(listener.q,{0,0,1})});
    const std::string resolvedBed=(inCity && bedPath.empty())?std::string(sfx::cityBedPath):bedPath;
    const auto found=samples.find(resolvedBed);
    const auto* wanted=found==samples.end()?nullptr:&found->second;
    if(wanted!=bed.data){
        previousBed=bed;
        bed={wanted,0,0};
        outgoingArchitecture=architecture;
        outgoingCursor=architectureCursor;
        architecture=nullptr;
        if(auto detail=roomDetails.find(resolvedBed);wanted && detail!=roomDetails.end()){
            architecture=detail->second;
            architectureCursor=architecture->size();
            roomSequence=uint32_t(chamber)*747796405u+2891336453u;
            untilArchitecture=sampleRate*(4+roomSequence%5);
        }
    }
    for(const auto& event:events){
        const bool isThunder=event.path.find("thunder")!=std::string::npos;
        if(isThunder && currentWeather!=OutdoorWeather::RainyStorm) continue;
        const auto it=samples.find(event.path);
        if(it==samples.end()) continue;
        spatial.play(it->second,event.position*unitsPerMetre,event.gain,1,voicePriority(event.priority));
        if(event.priority==SoundPriority::Foreground && event.gain>0)
            focusFrames=sampleRate/4;
    }
}

void DungeonMixer::silence(){
    spatial.clear();
    bed={}; previousBed={}; limiterGain=1; currentChamber=-2;
    musicGain=0; rainGain=0; rainCursor=0; mistyLowpassState=0;
    architecture=outgoingArchitecture=nullptr; focusFrames=0; bedFocus=1;
}

std::vector<int16_t> DungeonMixer::replaceMusic(std::vector<int16_t> stereo){
    musicSamples.swap(stereo);musicCursor=0;musicGain=0;return stereo;
}
void DungeonMixer::music(double position,double rate,float gain,bool enabled){
    if(!enabled || musicSamples.empty() || !std::isfinite(position) || !std::isfinite(rate) || rate<=0){
        musicGain=0;return;
    }
    const double target=std::clamp(position*musicSampleRate,0.,double(musicSamples.size()/2));
    // Keep gradual callback drift below the grading window. Seek only on a
    // discontinuity; small errors settle without an audible splice.
    if(musicGain==0 || std::abs(target-musicCursor)>musicSampleRate*.055)musicCursor=target;
    const double trim=std::clamp((target-musicCursor)/musicSampleRate*.5,-.012,.012);
    musicRate=std::clamp(rate+trim,.25,2.0);
    musicGain=std::clamp(gain,0.f,1.f);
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
    const bool cityActive=inCity || (cityBed && bed.data==cityBed);
    const float bedTarget=cityActive
        ? (currentWeather==OutdoorWeather::MistyDay ? bedGain*.72f
           : currentWeather==OutdoorWeather::RainyStorm ? bedGain*.85f
           : bedGain)
        : bedGain;
    const float archScale=cityActive
        ? (currentWeather==OutdoorWeather::MistyDay ? .48f
           : currentWeather==OutdoorWeather::RainyStorm ? .56f
           : .72f)
        : .68f;
    const bool cityMistyHush=cityActive && currentWeather==OutdoorWeather::MistyDay;
    const float rainTarget=(currentWeather==OutdoorWeather::RainyStorm && rainBed && bed.data!=rainBed)
        ? ((weatherOutdoors || cityActive) ? (cityActive ? bedGain*.68f : bedGain*.62f) : bedGain*.24f) : 0.f;
    for(size_t i=0;i+1<stereo.size();i+=2){
        float baseBed=tick(bed,bedTarget)+tick(previousBed,0);
        if(cityMistyHush){
            // Soft 1-pole low-pass (~700 Hz at 48 kHz) veils the street wind into a hushed mist.
            mistyLowpassState+=.085f*(baseBed-mistyLowpassState);
            baseBed=mistyLowpassState;
        }else{
            mistyLowpassState=baseBed;
        }
        float room=baseBed;
        if(rainBed){
            rainGain+=std::clamp(rainTarget-rainGain,-bedSlew,bedSlew);
            if(rainGain>0.f){
                room+=(*rainBed)[rainCursor]*rainGain;
                if(++rainCursor==rainBed->size())rainCursor=0;
            }
        }
        if(outgoingArchitecture && previousBed.data && outgoingCursor<outgoingArchitecture->size())
            room+=(*outgoingArchitecture)[outgoingCursor++]*previousBed.gain*.68f;
        if(architecture){
            if(architectureCursor<architecture->size()){
                room+=(*architecture)[architectureCursor++]*bed.gain*archScale;
            }else if(untilArchitecture==0){
                architectureCursor=0;
                roomSequence=1664525u*roomSequence+1013904223u;
                untilArchitecture=sampleRate*(13+(roomSequence>>16)%15);
            }else --untilArchitecture;
        }
        // Give spatial foreground transients room without changing their HRTF
        // or delaying their onset. Release the bed smoothly after the warning.
        if(focusFrames){
            --focusFrames;
            bedFocus=std::max(.56f,bedFocus-1.f/(sampleRate*.04f));
        }else bedFocus=std::min(1.f,bedFocus+1.f/(sampleRate*.66f));
        room*=bedFocus;
        auto& l=stereo[i]; auto& r=stereo[i+1];
        l+=room; r+=room;
        const size_t frame=size_t(musicCursor);
        if(musicGain>0 && frame+1<musicSamples.size()/2){
            const float a=float(musicCursor-frame);
            constexpr float pcmScale=1.f/32768.f;
            // Taper the edges without shifting the recording or its beat chart.
            constexpr double edgeFrames=musicSampleRate*.04;
            const double toEnd=musicSamples.size()/2-1-musicCursor;
            const float edge=static_cast<float>(std::min({1.,musicCursor/edgeFrames,toEnd/edgeFrames}));
            const float gain=musicGain*edge*pcmScale;
            l+=gain*(musicSamples[2*frame]*(1-a)+musicSamples[2*frame+2]*a);
            r+=gain*(musicSamples[2*frame+1]*(1-a)+musicSamples[2*frame+3]*a);
            musicCursor+=musicRate*musicSampleRate/sampleRate;
        }
        const float peak=std::max(std::abs(l),std::abs(r));
        const float target=peak>.92f?.92f/peak:1.f;
        limiterGain=std::min(target,limiterGain+(1-limiterGain)*.0002f);
        l*=limiterGain*masterGain; r*=limiterGain*masterGain;
    }
}

DungeonAudio::DungeonAudio(const std::filesystem::path& root):root(root){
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
    const auto playback=scene.rhythmPlayback();
    std::vector<int16_t> loaded;
    bool replace=false;
    if(musicLoad.valid() && musicLoad.wait_for(std::chrono::seconds(0))==std::future_status::ready){
        queuedMusic.clear();
        try { queuedMusic=musicLoad.get(); }
        catch(const std::exception& e){std::cerr<<"Rhythm audio unavailable: "<<e.what()<<'\n';}
        queuedMusicPath.swap(pendingMusic);
        pendingMusic.clear();
    }
    if(playback.active && queuedMusicPath==playback.audio){
        musicPath=std::move(queuedMusicPath);
        queuedMusicPath.clear();
        loaded=std::move(queuedMusic);
        replace=true;
    }
    const auto& wanted=playback.audio==musicPath?playback.nextAudio:playback.audio;
    if(playback.active && !wanted.empty() && wanted!=musicPath && wanted!=queuedMusicPath && !musicLoad.valid()){
        const std::filesystem::path relative(wanted);
        const auto safe=relative.lexically_normal();
        if(!relative.is_absolute() && safe.parent_path()==std::filesystem::path("audio/rhythm") && safe.extension()==".wav"){
            pendingMusic=wanted;
            const auto path=root/safe;
            musicLoad=std::async(std::launch::async,[path]{return loadMusic(path);});
        }else if(wanted==playback.audio){
            musicPath=wanted;
            replace=true;
        }
    }
    const auto* light=scene.lighting();
    const OutdoorWeather weather=light?light->weather:OutdoorWeather::MoonlitNight;
    bool sceneInCity=(bedPath==sfx::cityBedPath);
    if constexpr (requires(const ControlsScene& s){ { s.inCity() } -> std::convertible_to<bool>; }){
        sceneInCity=sceneInCity || static_cast<bool>(scene.inCity());
    }
    const bool outdoors=(light && light->isOpenSky) || sceneInCity;
    SDL_LockAudioDevice(device);
    mixer->setGain(scene.soundGain());
    mixer->setInCity(sceneInCity);
    mixer->setWeather(weather,outdoors);
    mixer->update(listener,events,bedPath,scene.chamber());
    if(replace)loaded=mixer->replaceMusic(std::move(loaded));
    mixer->music(playback.position,playback.rate,float(playback.gain),playback.active && playback.audio==musicPath);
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
