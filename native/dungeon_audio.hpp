#pragma once
#include "controls_scene.hpp"
#include "spatial_audio.hpp"
#include <map>
#include <future>

namespace vesper::vr {
// update() prepares HRTF filters on the control thread. mix() only uses resident samples.
class DungeonMixer {
public:
    explicit DungeonMixer(const std::filesystem::path& root);
    void update(const hands::Pose& listener, std::span<const SoundEvent> events,
                const std::string& bedPath, int chamber);
    ~DungeonMixer();
    void setWeather(OutdoorWeather weather, bool outdoors=false) noexcept {
        currentWeather=weather;
        weatherOutdoors=outdoors;
    }
    OutdoorWeather weather() const noexcept { return currentWeather; }
    void setInCity(bool city) noexcept { inCity=city; }
    bool isInCity() const noexcept { return inCity; }
    void silence();
    std::vector<int16_t> replaceMusic(std::vector<int16_t> stereo);
    void music(double position,double rate,float gain,bool enabled);
    void soundstage(SoundstageState state,bool rhythmActive=false);
    void setGain(float gain){masterGain=gain;}
    void mix(std::span<float> stereo);
    auto statistics() const { return spatial.statistics(); }
private:
    static constexpr int scoreFloors=8;
    enum ScoreTrack { Outdoors=scoreFloors, Safe, Combat, Gravity, Wounded, Ambush, Trap, ScoreCount };
    struct ScoreStream;
    struct ScoreVoice {
        std::unique_ptr<ScoreStream> stream;
        float gain=0, target=0;
        bool playing=false;
    };
    std::array<ScoreVoice,ScoreCount> scoreVoices;
    SoundstageState scoreState;
    unsigned combatHold=0;
    bool criticalHealth=false, rhythmOwnsMusic=false;
    void scoreTargets();
    void mixScore(std::span<float> stereo, float focus);

    std::map<std::string,std::vector<float>> samples;
    std::map<std::string,const std::vector<float>*> roomDetails;
    iron::SpatialAudio spatial;
    struct Bed {
        const std::vector<float>* data=nullptr;
        size_t cursor=0;
        float gain=0;
    } bed, previousBed;
    const std::vector<float>* architecture=nullptr;
    const std::vector<float>* outgoingArchitecture=nullptr;
    const std::vector<float>* rainBed=nullptr;
    const std::vector<float>* cityBed=nullptr;
    size_t architectureCursor=0,outgoingCursor=0,rainCursor=0;
    unsigned untilArchitecture=0, focusFrames=0;
    uint32_t roomSequence=1;
    float bedFocus=1, rainGain=0, mistyLowpassState=0;
    OutdoorWeather currentWeather=OutdoorWeather::MoonlitNight;
    bool weatherOutdoors=false, inCity=false;
    int currentChamber=-2;
    float limiterGain=1,masterGain=1;
    std::vector<int16_t> musicSamples;
    double musicCursor=0,musicRate=1;
    float musicGain=0;
};

// An unavailable audio device must not prevent a headset session.
class DungeonAudio {
public:
    explicit DungeonAudio(const std::filesystem::path& root);
    ~DungeonAudio();
    DungeonAudio(const DungeonAudio&)=delete;
    DungeonAudio& operator=(const DungeonAudio&)=delete;
    void update(ControlsScene& scene, const hands::Pose& listener);
    void suspend();
    bool available() const { return device!=0; }
private:
    uint32_t device=0;
    bool active=false;
    std::unique_ptr<DungeonMixer> mixer;
    std::filesystem::path root;
    std::string musicPath;
    std::string pendingMusic;
    std::future<std::vector<int16_t>> musicLoad;
    std::string queuedMusicPath;
    std::vector<int16_t> queuedMusic;
};
}
