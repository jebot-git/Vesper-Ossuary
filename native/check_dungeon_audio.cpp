#include "dungeon_audio.hpp"
#include "redesigned_sfx.hpp"
#include <SDL.h>
#include <fstream>
#include <iostream>
#include <set>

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
    auto focusEnergy=[&](SoundPriority priority){
        mixer.silence();
        constexpr auto room="audio/foley/district_0.wav";
        mixer.update({}, {}, room, 1);
        ears(mixer,9600);
        SoundEvent guard{"audio/combat/contact/guard.wav",{0,0,-1},1,priority};
        mixer.update({}, {&guard,1}, room, 1);
        ears(mixer,18000); // guard and HRTF tail have decayed
        return ears(mixer,3200)[0];
    };
    require(focusEnergy(SoundPriority::Foreground)<.88*focusEnergy(SoundPriority::Normal),
            "A foreground cue must briefly lower the diffuse room bus");
    mixer.silence();
    require(ears(mixer,1024)[0]==0,"Pause must clear ambience and spatial tails");
    for(const auto& study:vesper::sfx::studies){
        mixer.silence();
        mixer.update({}, {}, vesper::sfx::environment(study.bed), 1);
        const auto energy=ears(mixer,48000);
        require(energy[0]>0 && energy[1]>0,"Redesigned study bed inaudible");
        mixer.silence();
        const SoundEvent detail{vesper::sfx::environment(study.architecture),{0,0,-1},1,SoundPriority::Normal};
        mixer.update({}, {&detail,1}, "", 1);
        const auto played=ears(mixer,48000);
        require(played[0]>0 && played[1]>0,"Redesigned architectural cue inaudible");
    }
    for(const std::string_view cue:{
            "rhythm_melee_on_beat","rhythm_melee_off_beat","rhythm_melee_miss",
            "rhythm_gunshot_on_beat","rhythm_gunshot_off_beat","rhythm_gunshot_miss",
            "crossbow_loose","relic_cast","contact_cast_rune",
            "intercept_catch","riposte_return",
            "cue_block_tell","cue_dodge_tell","cue_volley_tell"}){
        mixer.silence();
        const SoundEvent event{vesper::sfx::combat(cue),{0,0,-1},1,SoundPriority::Foreground};
        mixer.update({}, {&event,1}, "", 1);
        const auto played=ears(mixer,48000);
        require(played[0]>0 && played[1]>0,"Redesigned combat cue missing or inaudible");
    }
    for(const std::string_view cue:{
            "study01_caisson_alert","study01_caisson_attack",
            "study02_meridian_alert","study02_meridian_attack",
            "study03_orchard_alert","study03_orchard_attack",
            "study04_glaze_alert","study04_glaze_attack",
            "study05_velvet_alert","study05_velvet_attack",
            "study06_carbon_alert","study06_carbon_attack",
            "mimic_creak_lure","mimic_jaw_snap","mimic_defeat",
            "doppelganger_whisper","doppelganger_mirror_strike","doppelganger_shatter",
            "enemy_tackle_scuff","enemy_stagger_open","arterial_rupture",
            "bone_splinter_break","weakpoint_expose_pulse","enemy_defeat_collapse"}){
        mixer.silence();
        const SoundEvent event{vesper::sfx::enemy(cue),{0,0,-1},1,SoundPriority::Foreground};
        mixer.update({}, {&event,1}, "", 1);
        const auto played=ears(mixer,48000);
        require(played[0]>0 && played[1]>0,"Redesigned enemy cue missing or inaudible");
    }
    // Verify inanimate decoration shatter foley cues (stone/ceramic/wood/metal) are resident and audible.
    for(const auto& path:{
            vesper::sfx::environment("arch_04_glaze_kiln_crack"),
            vesper::sfx::environment("arch_03_orchard_glass"),
            vesper::sfx::foley("item_glass_phial_drop"),
            vesper::sfx::foley("item_brass_key_drop"),
            vesper::sfx::foley("step_wood_1"),
            vesper::sfx::foley("land"),
            vesper::sfx::combat("contact_parry_steel")}){
        mixer.silence();
        const SoundEvent event{path,{0,0,-1},.88f,SoundPriority::Normal};
        mixer.update({}, {&event,1}, "", 1);
        const auto played=ears(mixer,24000);
        require(played[0]>0 && played[1]>0,"Inanimate decoration shatter foley cue missing or inaudible");
    }
    {
        std::ifstream psxStream(std::filesystem::path(argv[1])/"prototypes/cc0_enemy_roster_psx/manifest.json");
        require(bool(psxStream),"Missing PSX enemy roster manifest");
        const auto psxManifest=nlohmann::json::parse(psxStream);
        const auto& enemies=psxManifest.at("enemies");
        require(enemies.size()==34,"Expected 34 PSX roster enemies");
        std::set<std::string> archetypes;
        for(const auto& row:enemies){
            const auto id=row.at("id").get<std::string>();
            const auto& archField=row.at("archetype");
            archetypes.insert(archField.is_string()?archField.get<std::string>():std::string("cc0_3d"));
            for(const char* suffix:{"_alert","_attack"}){
                mixer.silence();
                const SoundEvent event{vesper::sfx::enemy("psx_"+id+suffix),{0,0,-1},1,SoundPriority::Foreground};
                mixer.update({}, {&event,1}, "", 1);
                const auto played=ears(mixer,48000);
                require(played[0]>0 && played[1]>0,"PSX per-enemy cue missing or inaudible");
            }
        }
        require(archetypes.size()==9,"Expected 9 PSX enemy archetypes");
        for(const auto& arch:archetypes){
            for(const char* suffix:{"_death","_stagger"}){
                mixer.silence();
                const SoundEvent event{vesper::sfx::enemy("psx_arch_"+arch+suffix),{0,0,-1},1,SoundPriority::Foreground};
                mixer.update({}, {&event,1}, "", 1);
                const auto played=ears(mixer,48000);
                require(played[0]>0 && played[1]>0,"PSX archetype state cue missing or inaudible");
            }
        }
    }
    mixer.silence();
    // Identical bed starts, but different chamber seeds schedule the
    // architectural detail at different times on the diffuse room bus.
    DungeonMixer other(argv[1]);
    const auto studyBed=vesper::sfx::environment(vesper::sfx::studies[0].bed);
    mixer.update({}, {}, studyBed, 0);other.update({}, {}, studyBed, 2);
    std::vector<float> first(48000*2),second(48000*2);
    bool different=false;
    for(int secondIndex=0;secondIndex<10;++secondIndex){
        mixer.mix(first);other.mix(second);
        double delta=0;for(size_t i=0;i<first.size();++i)delta+=std::abs(first[i]-second[i]);
        if(secondIndex<4)require(delta<.001,"Study detail started before its delay");
        else if(delta>.01)different=true;
    }
    require(different,"Scheduled study architecture never reached the room bus");
    mixer.silence();other.silence();

    std::vector<SoundEvent> burst(iron::SpatialAudio::sourceLimit,
        {"audio/ward_bell.wav",{0,0,-1},6,SoundPriority::Foreground});
    burst.push_back({"audio/ward_bell.wav",{0,0,2},1,SoundPriority::Background});
    const auto dropped=mixer.statistics().dropped;
    mixer.update({},burst,"",1);
    require(mixer.statistics().dropped>dropped,"Background event displaced a foreground voice");
    require(ears(mixer,1024)[0]>0,"No audible foreground voices");

    // Known stereo ramp verifies sample position, rate, pause and reseek.
    mixer.silence();std::vector<int16_t> music(32002*2);
    for(size_t i=0;i<music.size()/2;++i){music[2*i]=int16_t(i);music[2*i+1]=-music[2*i];}
    mixer.replaceMusic(std::move(music));mixer.music(.2,2.,1.f,true);
    std::array<float,8> played{};mixer.mix(played);
    require(std::abs(played[0]-6400.f/32768.f)<.0001f && std::abs(played[1]+6400.f/32768.f)<.0001f &&
            std::abs((played[2]-played[0])-(4.f/3.f)/32768.f)<.000002f,"music stereo seek or rate");
    mixer.music(.2,1.,1.f,false);mixer.mix(played);
    require(std::all_of(played.begin(),played.end(),[](float v){return v==0;}),"paused music did not silence");
    mixer.music(.4,1.,1.f,true);mixer.mix(played);
    require(std::abs(played[0]-12800.f/32768.f)<.0001f,"music resume did not reseek");
    mixer.silence();
    // Verify weather-synchronized rain bed layering and storm-only thunder gating.
    const std::string thunderCue=vesper::sfx::environment("storm_thunder_crack");
    const SoundEvent thunderEvent{thunderCue,{0,0,-2.f},1.f,SoundPriority::Normal};
    mixer.setWeather(OutdoorWeather::MistyDay,true);
    mixer.update({},{&thunderEvent,1},"",1);
    const auto mistyThunder=ears(mixer,16000);
    require(mistyThunder[0]==0 && mistyThunder[1]==0,"MistyDay must suppress thunder and rain bed");
    mixer.setWeather(OutdoorWeather::MoonlitNight,true);
    mixer.update({},{&thunderEvent,1},"",2);
    const auto nightThunder=ears(mixer,16000);
    require(nightThunder[0]==0 && nightThunder[1]==0,"MoonlitNight must suppress thunder and rain bed");
    mixer.setWeather(OutdoorWeather::RainyStorm,true);
    mixer.update({},{},"",3);
    const auto stormRainOut=ears(mixer,24000);
    require(stormRainOut[0]>0 && stormRainOut[1]>0,"RainyStorm outdoors must layer rain bed");
    mixer.silence();
    mixer.setWeather(OutdoorWeather::RainyStorm,false);
    mixer.update({},{&thunderEvent,1},"",4);
    const auto stormThunder=ears(mixer,48000);
    require(stormThunder[0]>0 && stormThunder[1]>0,"RainyStorm must play synchronized thunder crack");
    mixer.setWeather(OutdoorWeather::MoonlitNight,false);
    mixer.silence();

    // Verify City Hub ambient soundscape (bed_city_streets.wav + arch_city_belfry.wav):
    // format/seamlessness, continuous looping, setInCity() auto-routing, and weather-mode layering.
    {
        const auto cityWav=std::filesystem::path(argv[1])/vesper::sfx::cityBedPath;
        SDL_AudioSpec spec{};
        Uint8* raw=nullptr;
        Uint32 len=0;
        require(SDL_LoadWAV(cityWav.string().c_str(),&spec,&raw,&len)!=nullptr,
                "Missing or unreadable City Hub ambient bed WAV");
        std::unique_ptr<Uint8,decltype(&SDL_FreeWAV)> owned(raw,SDL_FreeWAV);
        require(spec.freq==48000 && spec.channels==1 && SDL_AUDIO_BITSIZE(spec.format)==16,
                "City ambient bed must be 48 kHz mono 16-bit PCM WAV");
        const size_t nFrames=len/sizeof(int16_t);
        require(nFrames==48000u*8u,"City ambient bed must be an exact 8.0 s loop");
        const auto* pcm=reinterpret_cast<const int16_t*>(raw);
        const float seamDelta=std::abs(float(pcm[nFrames-1])-float(pcm[0]))/32768.f;
        require(seamDelta<.002f,"City ambient bed loop boundary must be seamless");

        // Continuous multi-loop playback via explicit cityBed() path.
        mixer.silence();
        mixer.setInCity(true);
        require(mixer.isInCity(),"setInCity(true) must report active");
        mixer.setWeather(OutdoorWeather::MoonlitNight,true);
        mixer.update({},{},"",10); // Empty bedPath auto-routes to cityBed when inCity == true.
        double nightEnergy=0;
        for(int s=0;s<10;++s){
            const auto e=ears(mixer,48000);
            require(e[0]>0 && e[0]==e[1],"City ambient bed silent or asymmetric during 10s loop");
            nightEnergy+=e[0];
        }
        require(nightEnergy>0.0,"City ambient bed total 10s loop energy must be positive");
        // Verify MoonlitNight suppresses thunder in City Hub.
        mixer.silence();
        mixer.setInCity(true);
        mixer.setWeather(OutdoorWeather::MoonlitNight,true);
        mixer.update({},{&thunderEvent,1},"",11);
        const auto cityNightNoThunder=ears(mixer,24000);
        mixer.silence();
        mixer.setWeather(OutdoorWeather::MoonlitNight,true);
        mixer.update({},{},"",11);
        const auto cityNightBase=ears(mixer,24000);
        require(std::abs(cityNightNoThunder[0]-cityNightBase[0])<cityNightBase[0]*.02,
                "City MoonlitNight must suppress thunder cracks");

        // Verify MistyDay produces a hushed, softer wind bed than MoonlitNight.
        mixer.silence();
        mixer.setInCity(true);
        mixer.setWeather(OutdoorWeather::MistyDay,true);
        mixer.update({},{},vesper::sfx::cityBed(),12);
        const auto cityMisty=ears(mixer,48000);
        mixer.silence();
        mixer.setWeather(OutdoorWeather::MoonlitNight,true);
        mixer.update({},{},vesper::sfx::cityBed(),12);
        const auto cityNight=ears(mixer,48000);
        require(cityMisty[0]>0 && cityMisty[0]<cityNight[0]*.65,
                "City MistyDay must play a hushed misty wind bed softer than MoonlitNight");

        // Verify RainyStorm layers bed_03_orchard rain + allows thunder over bed_city_streets.
        mixer.silence();
        mixer.setInCity(true);
        mixer.setWeather(OutdoorWeather::RainyStorm,true);
        mixer.update({},{},vesper::sfx::cityBed(),13);
        const auto cityStormBed=ears(mixer,48000);
        require(cityStormBed[0]>cityMisty[0]*1.25,"City RainyStorm must layer audible rain over street bed");
        mixer.silence();
        mixer.setWeather(OutdoorWeather::RainyStorm,true);
        mixer.update({},{&thunderEvent,1},vesper::sfx::cityBed(),14);
        const auto cityStormThunder=ears(mixer,48000);
        require(cityStormThunder[0]>cityStormBed[0]*1.15,"City RainyStorm must play thunder over street + rain bed");

        // Verify paired periodic city belfry architectural detail cue is resident & audible.
        mixer.silence();
        mixer.setInCity(false);
        require(!mixer.isInCity(),"setInCity(false) must clear city state");
        const SoundEvent belfryEvent{vesper::sfx::cityArchitecture(),{0,0,-2.f},1.f,SoundPriority::Normal};
        mixer.update({},{&belfryEvent,1},"",15);
        const auto belfryPlayed=ears(mixer,48000);
        require(belfryPlayed[0]>0 && belfryPlayed[1]>0,"City belfry architectural cue missing or inaudible");
        mixer.setWeather(OutdoorWeather::MoonlitNight,false);
        mixer.silence();
    }

    // Isolate the music bus from room tone and check the actual cooked stereo
    // material, stage changes and finite cue tails.
    auto scoreWindow=[&](SoundstageState score,bool rhythm=false,size_t seconds=1){
        mixer.silence();
        mixer.soundstage(score,rhythm);
        std::vector<float> output(2*48000*seconds);
        mixer.mix(output);
        return output;
    };
    std::set<std::vector<float>> floors;
    for(int floor=0;floor<8;++floor){
        auto output=scoreWindow({.floor=floor},false,6);
        bool audible=false, stereo=false;
        for(size_t i=0;i<output.size();i+=2){
            audible|=std::abs(output[i])>.001f;
            stereo|=std::abs(output[i]-output[i+1])>.001f;
        }
        require(audible && stereo,"Every floor requires an audible stereo score");
        floors.insert(std::move(output));
    }
    require(floors.size()==8,"Floors must play distinct score material");
    // The encoder delay and trailing packet padding must never lengthen a lap.
    std::ifstream scoreFile(std::filesystem::path(argv[1])/"audio/soundstage/mixes.json");
    const auto ledger=nlohmann::json::parse(scoreFile);
    const double duration=ledger.at("cues").at("floor-01").at("duration_seconds");
    require(duration>2 && duration<=180,"Invalid floor loop duration");
    const auto loop=scoreWindow({.floor=0},false,size_t(std::ceil(duration))+2);
    constexpr size_t stereoSecond=2*48000;
    const size_t lap=2*size_t(std::llround(duration*48000));
    require(std::equal(loop.begin()+stereoSecond,loop.begin()+2*stereoSecond,
                       loop.begin()+lap+stereoSecond),"MOP loop drifted after one lap");
    const auto exploration=scoreWindow({.floor=0});
    for(const auto score:{
        SoundstageState{.floor=0,.outdoors=true},
        SoundstageState{.floor=0,.safe=true},
        SoundstageState{.floor=0,.combat=true},
        SoundstageState{.floor=0,.gravity=true},
        SoundstageState{.floor=0,.health=.20f},
        SoundstageState{.floor=0,.ambush=true},
        SoundstageState{.floor=0,.trap=true}
    })require(scoreWindow(score)!=exploration,"Soundstage state or stinger did not reach mixer");
    scoreWindow({.floor=0,.combat=true},true);
    require(ears(mixer,4096)[0]==0,"Score must yield to rhythm playback");

    auto recovery=[&](bool engaged){
        scoreWindow({.floor=0,.combat=true});
        mixer.soundstage({.floor=0,.combat=true});
        mixer.soundstage({.floor=0,.combat=engaged});
        const auto first=ears(mixer,48000);
        // Keep sending scene updates while the fight is either active or over.
        for(int second=0;second<2;++second){
            mixer.soundstage({.floor=0,.combat=engaged});
            ears(mixer,48000);
        }
        return std::pair{first,ears(mixer,48000)};
    };
    const auto disengaged=recovery(false), sustained=recovery(true);
    require(disengaged.first==sustained.first && disengaged.second!=sustained.second,
            "Combat score must hold briefly, then return to exploration");

    auto eventTail=[&](SoundstageState score){
        scoreWindow(score);
        mixer.soundstage({.floor=0});
        ears(mixer,3*48000);
        return ears(mixer,4800);
    };
    const auto dryTail=eventTail({.floor=0});
    require(eventTail({.floor=0,.ambush=true})==dryTail &&
            eventTail({.floor=0,.trap=true})==dryTail,"Stingers must end while exploration continues");
    mixer.silence();
    require(ears(mixer,4096)[0]==0,"Suspend must reset soundstage playback");

    DungeonAudio device(argv[1]);
    require(device.available(),"SDL test output could not open");
    ControlsScene scene(argv[1]);
    scene.startDungeon(137,3,3);
    const Pose head{{0,1.60f,0},{}};
    scene.frame(1.f/90,head,{},false);
    const auto entryScore=scene.takeSoundstage();
    require(entryScore.floor==0 && entryScore.safe && !entryScore.combat,"Entrance must route to the safe stage");
    device.update(scene,scene.worldView(head));
    SDL_Delay(50);
    device.suspend();
    std::cout<<"Mecha binaural direction, range, priority, district loop, portal and SDL device passed\n";
    return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
