// Linear RGB light, stage-local metres and seconds. Build one snapshot per simulation
// frame and reuse it for both eyes and for the denizen's perception.
#pragma once

#include "arms.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string_view>

namespace vesper::vr {

enum class OutdoorWeather : uint8_t {
    MistyDay = 0,
    RainyStorm = 1,
    MoonlitNight = 2
};
inline constexpr const char* outdoorWeatherName(OutdoorWeather weather) noexcept {
    switch(weather) {
        case OutdoorWeather::MistyDay: return "MistyDay";
        case OutdoorWeather::RainyStorm: return "RainyStorm";
        case OutdoorWeather::MoonlitNight: return "MoonlitNight";
    }
    return "MoonlitNight";
}

// District soundscape bed identifier matching redesigned_sfx.hpp's studyForLevel().
inline constexpr std::string_view districtSoundscape(unsigned style) noexcept {
    constexpr std::array<std::string_view, 8> beds{{
        "bed_05_velvet",   // 0 Quarantine Close (draft, wind, leaves)
        "bed_04_glaze",    // 1 Anatomical Theatre (kiln/flue)
        "bed_04_glaze",    // 2 Cinder Pumpworks (boiler/fire/flue)
        "bed_03_orchard",  // 3 Winter Conservatory (glasshouse rain, leaves, drips)
        "bed_01_caisson",  // 4 Flooded Chancel (water, steam, drips)
        "bed_02_meridian", // 5 Astral Scriptorium (polar wind, bowed string)
        "bed_02_meridian", // 6 Mourning Viaduct (exposed parapet wind, storm)
        "bed_06_carbon",   // 7 Inverted Reliquary (buried vault, dry press-room)
    }};
    return beds[style < beds.size() ? style : 0u];
}

inline uint32_t weatherHash(uint32_t seed, unsigned style, std::string_view soundscape) noexcept {
    uint32_t h = 0x811c9dc5u ^ (seed * 0x9e3779b9u) ^ (style * 0x85ebca6bu);
    for(char ch : soundscape) {
        h ^= static_cast<uint8_t>(ch);
        h *= 0x01000193u;
    }
    h ^= h >> 16; h *= 0x21f0aaadu;
    h ^= h >> 15; h *= 0x735a2d97u;
    return h ^ (h >> 15);
}

// Deterministically select one of the three outdoor weather modes from both
// soundscape character and run seed so stormy/rain soundscapes favor RainyStorm,
// steam/water/mist soundscapes favor MistyDay, calm/dry vaults favor MoonlitNight
// or MistyDay, and seeds naturally vary across runs.
inline OutdoorWeather outdoorWeatherFor(std::string_view soundscape, uint32_t seed, unsigned style = 0) noexcept {
    auto has = [&](std::string_view needle) noexcept {
        return soundscape.find(needle) != std::string_view::npos;
    };
    const uint32_t h = weatherHash(seed, style, soundscape);
    const unsigned r = h % 12u;
    if(has("carbon") || has("district_7")) {
        return r < 6u ? OutdoorWeather::MoonlitNight : OutdoorWeather::MistyDay;
    }
    if(has("thunder") || has("storm")) {
        return OutdoorWeather::RainyStorm;
    }
    if(has("moon") || has("night")) {
        return OutdoorWeather::MoonlitNight;
    }
    if(has("orchard") || has("rain") || has("district_3")) {
        return r < 8u ? OutdoorWeather::RainyStorm : (r < 10u ? OutdoorWeather::MistyDay : OutdoorWeather::MoonlitNight);
    }
    if(has("caisson") || has("mist") || has("fog") || has("chime") || has("water") || has("district_4")) {
        return r < 7u ? OutdoorWeather::MistyDay : (r < 10u ? OutdoorWeather::RainyStorm : OutdoorWeather::MoonlitNight);
    }
    if(has("meridian") || has("district_5") || has("district_6")) {
        if(style == 6u && seed == 0u) return OutdoorWeather::RainyStorm;
        return r < 5u ? OutdoorWeather::RainyStorm : (r < 9u ? OutdoorWeather::MoonlitNight : OutdoorWeather::MistyDay);
    }
    if(has("velvet") || has("district_0")) {
        return r < 4u ? OutdoorWeather::RainyStorm : (r < 8u ? OutdoorWeather::MistyDay : OutdoorWeather::MoonlitNight);
    }
    if(has("glaze") || has("district_1") || has("district_2")) {
        return r < 5u ? OutdoorWeather::MistyDay : (r < 9u ? OutdoorWeather::MoonlitNight : OutdoorWeather::RainyStorm);
    }
    return static_cast<OutdoorWeather>(h % 3u);
}
inline OutdoorWeather outdoorWeatherFor(unsigned style, uint32_t seed) noexcept {
    return outdoorWeatherFor(districtSoundscape(style), seed, style);
}

// Deterministic multi-pulse lightning cadence for RainyStorm:
// 10.0 s storm cycle (giving the 6.06 s thunder sample clean decay between strikes)
// with a realistic 0.68 s multi-pulse flash burst (primary peak -> dip -> secondary
// restrike -> dip -> tertiary flicker -> smooth atmospheric afterglow).
inline constexpr double lightningCyclePeriod() noexcept { return 10.0; }
inline double lightningPhaseOffset(uint32_t seed) noexcept {
    if(seed == 0u) return 0.0;
    uint32_t h = seed;
    h ^= h >> 16; h *= 0x85ebca6bu;
    h ^= h >> 13; h *= 0xc2b2ae35u;
    h ^= h >> 16;
    return 7.5 * double(h >> 8) / 16777216.0;
}
inline double nextLightningPeakTime(uint32_t seed, double afterSeconds = 0.0) noexcept {
    const double period = lightningCyclePeriod();
    const double offset = lightningPhaseOffset(seed);
    const double base = std::isfinite(afterSeconds) ? std::max(0.0, afterSeconds) : 0.0;
    const double peakPhase = 0.04;
    double k = std::ceil((base + offset - peakPhase) / period);
    double t = k * period - offset + peakPhase;
    if(t < base) t += period;
    return t;
}
inline uint32_t lightningStrikeIndex(uint32_t seed, double seconds) noexcept {
    const double time = std::isfinite(seconds) ? std::max(0.0, seconds) : 0.0;
    return static_cast<uint32_t>(std::floor((time + lightningPhaseOffset(seed)) / lightningCyclePeriod()));
}
inline float lightningEnvelope(double localPhase) noexcept {
    if(localPhase < 0.0 || localPhase >= 0.68) return 0.f;
    if(localPhase < 0.02) return 0.35f + 0.65f * static_cast<float>(localPhase / 0.02);
    if(localPhase < 0.11) return 1.0f;
    if(localPhase < 0.18) return 1.0f - 0.72f * static_cast<float>((localPhase - 0.11) / 0.07);
    if(localPhase < 0.28) return 0.86f;
    if(localPhase < 0.36) return 0.86f - 0.68f * static_cast<float>((localPhase - 0.28) / 0.08);
    if(localPhase < 0.44) return 0.48f;
    const float u = static_cast<float>((localPhase - 0.44) / 0.24);
    return 0.48f * (1.f - u) * (1.f - u);
}

enum class LampKind { Tallow, BlueSalt, WatchBeam };
enum class FixtureKind { Window, Sconce, Gas, Ember };
struct DungeonFixture {
    FixtureKind kind;
    iron::Vec3 position;
    iron::Vec3 inward{0,-1,0};
    bool broken=false;
};
struct LightPoint {
    iron::Vec3 position, direction, color;
    float radius, outerCos, innerCos;
    int handKind=-1;
};
struct DungeonAtmosphere {
    iron::Vec3 ambient, fogColor;
    float density, stormExposure;
    std::array<float,3> lampReach;
};

// Ambient and extinction describe the air inside each district. The last column
// scales the three hand lamp ranges in order: flame, salt, shuttered white beam.
inline constexpr std::array<DungeonAtmosphere,8> dungeonSkies{{
    {{.089f,.087f,.101f},{.016f,.019f,.028f},.061f,.72f,{1.f,.93f,1.08f}},  // Quarantine Close
    {{.040f,.065f,.068f},{.009f,.018f,.019f},.047f,.42f,{1.f,1.10f,1.14f}}, // Anatomical Theatre
    {{.050f,.023f,.021f},{.010f,.004f,.004f},.138f,.08f,{.82f,1.20f,.61f}},// Cinder Pumpworks
    {{.071f,.095f,.103f},{.016f,.031f,.030f},.092f,.93f,{.88f,1.13f,.82f}}, // Winter Conservatory
    {{.022f,.039f,.060f},{.004f,.010f,.022f},.138f,.32f,{.66f,1.34f,.71f}},// Flooded Chancel
    {{.045f,.035f,.068f},{.013f,.011f,.031f},.040f,.76f,{1.05f,.77f,1.2f}}, // Astral Scriptorium
    {{.060f,.067f,.103f},{.021f,.028f,.052f},.087f,1.f,{.73f,1.f,1.04f}},  // Mourning Viaduct
    {{.024f,.018f,.037f},{.008f,.005f,.016f},.075f,0.f,{1.23f,.67f,.9f}}   // Inverted Reliquary
}};
inline constexpr std::array<const char*,8> dungeonSpecies{
    "bridle_hound","ink_surgeon","hearth_chimera","window_moth","salter_of_names",
    "lamp_medusa","warden","vesper_astronomer"
};
// Save files store indices into dungeonSpecies. Keep that table stable and
// derive the pool for new patrols separately, including both slots of a pair.
inline constexpr std::string_view retiredDenizens[]{
#include "../combat/retired-denizens.inc"
};
inline constexpr bool activeDenizen(std::string_view name){
    for(auto retired:retiredDenizens)if(name==retired)return false;
    return true;
}
inline constexpr auto activeDungeonSpecies=[]{
    constexpr auto count=std::count_if(dungeonSpecies.begin(),dungeonSpecies.end(),activeDenizen);
    std::array<unsigned,count> ids{};
    unsigned n=0;
    for(unsigned i=0;i<dungeonSpecies.size();++i)
        if(activeDenizen(dungeonSpecies[i]))ids[n++]=i;
    return ids;
}();
static_assert(activeDungeonSpecies.size()>=2);
inline const char* dungeonDenizen(unsigned style) { return dungeonSpecies.at(style); }

inline float lightLuminance(iron::Vec3 rgb) { return iron::dot(rgb,{.2126f,.7152f,.0722f}); }
inline float lightWeight(const LightPoint& l,iron::Vec3 target) {
    const auto delta=target-l.position;
    const float d2=iron::dot(delta,delta);
    const float reach=std::max(0.f,1.f-d2/(l.radius*l.radius));
    float weight=reach*reach;
    if(l.outerCos> -1.f && d2>1.e-8f) {
        const float angle=iron::dot(l.direction,delta*(1.f/std::sqrt(d2)));
        const float t=std::clamp((angle-l.outerCos)/(l.innerCos-l.outerCos),0.f,1.f);
        weight*=t*t*(3.f-2.f*t);
    }
    return weight;
}
// Keep one exposure per architectural chamber. Portable lights retain their
// flux, so a lamp can reveal floor texture even in an extinguished district.
inline uint32_t chamberNoise(uint32_t seed,int room) {
    uint32_t x=seed^(uint32_t(room+1)*0x9e3779b9u);
    x^=x>>16;x*=0x21f0aaadu;x^=x>>15;x*=0x735a2d97u;return x^(x>>15);
}
struct RoomExposure {float sky,fixtures,glass;};
inline RoomExposure roomExposure(uint32_t seed,int room) {
    if(room==-2)return {.004f,.0015f,.012f}; // sealed burial passage
    if(room<0)return {1,1,1};
    if(room==0)return {.64f,.60f,.72f};
    const unsigned band=chamberNoise(seed,room)%10;
    if(band<3)return {.07f,.045f,.09f}; // extinguished
    if(band<6)return {.21f,.19f,.26f};   // embers
    if(band<9)return {.47f,.40f,.53f};   // dim
    return {.82f,.84f,.93f};            // lamp-lit refuge
}
inline float lightningFlashIntensity(unsigned style,std::uint32_t seed,double seconds,OutdoorWeather weather,int room=-1) {
    if(weather!=OutdoorWeather::RainyStorm || room==-2) return 0.f;
    const float rawExposure=dungeonSkies.at(style).stormExposure;
    if(rawExposure<=0.f) return 0.f;
    const double time=std::isfinite(seconds)?std::max(0.,seconds):0.;
    const double phase=std::fmod(time+lightningPhaseOffset(seed),lightningCyclePeriod());
    const float effectiveExposure=std::max(rawExposure,.82f);
    return effectiveExposure*lightningEnvelope(phase);
}
inline float lightningFlashIntensity(unsigned style,std::uint32_t seed,double seconds,int room=-1) {
    return lightningFlashIntensity(style,seed,seconds,outdoorWeatherFor(style,seed),room);
}

struct DungeonLighting {
    iron::Vec3 ambient{}, fogColor{};
    float fogDensity=0, flash=0, fixtureFlux=1;
    unsigned count=0,style=0;
    OutdoorWeather weather=OutdoorWeather::MoonlitNight;
    std::uint32_t weatherSeed=0, stormStrikeId=0;
    bool isOpenSky=false;
    iron::Vec3 roomAnchor{}; // Floor elevation and horizontal origin of the room's lighting field.
    int shaft=-1;
    bool windowAir=true, navigationSurvey=false;
    void openSky(){
        isOpenSky=true;
        switch(weather){
            case OutdoorWeather::MistyDay:
                fogDensity=.044f;
                ambient=ambient+iron::Vec3{.26f,.29f,.33f};
                fogColor=iron::Vec3{.42f,.47f,.52f};
                break;
            case OutdoorWeather::RainyStorm:
                fogDensity=std::min(std::max(fogDensity,.026f),.038f)*(1.f-.65f*flash);
                ambient=ambient+iron::Vec3{.065f,.078f,.098f}+iron::Vec3{.38f,.48f,.70f}*flash;
                fogColor=iron::Vec3{.105f,.125f,.162f}+iron::Vec3{.30f,.38f,.56f}*flash;
                break;
            case OutdoorWeather::MoonlitNight:
                fogDensity=std::min(fogDensity,.020f);
                ambient=ambient+iron::Vec3{.032f,.044f,.072f};
                fogColor=iron::Vec3{.026f,.038f,.068f};
                break;
        }
    }
    void survey(){navigationSurvey=true;ambient={.30f,.30f,.30f};fogDensity=std::min(fogDensity,.015f);}
    std::array<LightPoint,10> points{};
    double seconds=0;
    void add(const LightPoint& source) {
        if(count==points.size()) throw std::length_error("Dungeon light budget exceeded");
        points[count++]=source;
    }
    void addFixture(FixtureKind kind,iron::Vec3 position,iron::Vec3 inward={0,-1,0}) {
        auto dir=iron::unit(inward,{0,-1,0});
        const float clock=static_cast<float>(std::fmod(seconds,3600.0)) + position.x*.63f+position.z*.83f;
        switch(kind){
            case FixtureKind::Window:
                if(weather==OutdoorWeather::MistyDay)
                    add({position,dir,iron::Vec3{.78f,.85f,.92f}*.86f,5.6f,.26f,.79f});
                else if(weather==OutdoorWeather::RainyStorm)
                    add({position,dir,iron::Vec3{.56f,.68f,.88f}*(.70f+5.4f*flash),5.6f,.26f,.79f});
                else
                    add({position,dir,iron::Vec3{.50f,.71f,1.13f}*.68f,5.3f,.26f,.79f});
                break;
            case FixtureKind::Sconce:
                add({position,dir,iron::Vec3{1.54f,.52f,.13f}*(.94f+.06f*std::sin(clock*3.7f)),2.1f,-1,1});
                break;
            case FixtureKind::Gas:
                add({position,dir,{.45f,1.13f,.80f},3.05f,-1,1});
                break;
            case FixtureKind::Ember:
                add({position,dir,iron::Vec3{2.45f,.47f,.09f}*(.91f+.09f*std::sin(clock*1.8f)),2.4f,-1,1});
                break;
        }
        // A flash through a real window still briefly lights an extinguished hall.
        const float flux=kind==FixtureKind::Window?std::max(fixtureFlux,flash):fixtureFlux;
        points[count-1].color=points[count-1].color*flux;
    }
    void addFixture(const DungeonFixture& f) {
        addFixture(f.kind,f.position,f.inward);
        if(f.kind!=FixtureKind::Window)return;
        auto& point=points[count-1];
        if(f.broken){
            // Outside air pours through the shattered lead. Keep the same
            // source socket/cone for the lightmap baker and enemy perception.
            if(weather==OutdoorWeather::MistyDay){
                point.color=point.color*1.55f+iron::Vec3{.36f,.41f,.45f};
                fogDensity+=.022f;
                fogColor=fogColor+iron::Vec3{.022f,.026f,.030f};
                ambient=ambient+iron::Vec3{.028f,.033f,.038f};
            }else if(weather==OutdoorWeather::RainyStorm){
                point.color=point.color*1.65f+iron::Vec3{.18f,.24f,.34f}+iron::Vec3{.56f,.70f,1.02f}*flash;
                fogDensity+=.026f*(1.f-.6f*flash);
                fogColor=fogColor+iron::Vec3{.006f,.009f,.015f}+iron::Vec3{.06f,.08f,.12f}*flash;
                ambient=ambient+iron::Vec3{.008f,.012f,.018f}+iron::Vec3{.22f,.28f,.42f}*flash;
            }else{
                point.color=point.color*1.65f+iron::Vec3{.20f,.31f,.47f};
                fogDensity+=.026f;
                fogColor=fogColor+iron::Vec3{.003f,.006f,.009f};
                ambient=ambient+iron::Vec3{.006f,.010f,.014f};
            }
        }
        if((f.broken || windowAir) && (shaft<0 || lightLuminance(point.color)>lightLuminance(points[shaft].color)))
            shaft=int(count)-1;
    }
    void addHand(LampKind kind,iron::Vec3 position,iron::Vec3 forward) {
        const auto& scales=dungeonSkies.at(style).lampReach;
        const auto dir=iron::unit(forward);
        const auto id=static_cast<int>(kind);
        switch(kind){
            case LampKind::Tallow: add({position,dir,{1.36f,.59f,.19f},2.1f*scales[0],-1,1,id});break;
            case LampKind::BlueSalt: add({position,dir,{.18f,.75f,1.42f},3.0f*scales[1],-1,1,id});break;
            case LampKind::WatchBeam: add({position,dir,{1.45f,1.33f,1.14f},5.8f*scales[2],.906308f,.970296f,id});break;
        }
    }
    iron::Vec3 fixedSample(iron::Vec3 p) const {
        auto energy=ambient;
        for(unsigned i=0;i<count;++i)
            if(points[i].handKind<0)energy=energy+points[i].color*lightWeight(points[i],p);
        return energy;
    }
    iron::Vec3 sample(iron::Vec3 p) const {
        auto energy=ambient;
        for(unsigned i=0;i<count;++i) energy=energy+points[i].color*lightWeight(points[i],p);
        return energy;
    }
    float transmission(float metres) const { return std::exp(-fogDensity*std::max(0.f,metres)); }
};
inline DungeonLighting dungeonLighting(unsigned style,std::uint32_t seed,double seconds,int room=-1,
                                       std::optional<OutdoorWeather> weatherOverride=std::nullopt) {
    const auto& sky=dungeonSkies.at(style);
    const double time=std::isfinite(seconds)?std::max(0.,seconds):0.;
    const OutdoorWeather weather=weatherOverride.value_or(outdoorWeatherFor(style,seed));
    const float flash=lightningFlashIntensity(style,seed,time,weather,room);
    DungeonLighting result;
    result.seconds=time;
    result.style=style;
    result.weather=weather;
    result.weatherSeed=seed;
    result.stormStrikeId=lightningStrikeIndex(seed,time);
    result.flash=flash;
    const auto exposure=roomExposure(seed,room);
    result.windowAir=room!=-2 && exposure.fixtures>.1f && chamberNoise(seed^0x72617973u,room)%4==0;
    result.fixtureFlux=exposure.fixtures;
    if(room==-2){
        result.ambient=sky.ambient*exposure.sky;
        result.fogDensity=sky.density;
        result.fogColor=sky.fogColor*exposure.sky;
    }else if(weather==OutdoorWeather::MistyDay){
        const iron::Vec3 dayTint{.048f,.056f,.062f};
        const iron::Vec3 dayFog{.052f,.060f,.068f};
        result.ambient=(sky.ambient+dayTint)*exposure.sky;
        result.fogDensity=sky.density;
        result.fogColor=(sky.fogColor+dayFog)*exposure.sky;
    }else if(weather==OutdoorWeather::RainyStorm){
        result.ambient=sky.ambient*exposure.sky+iron::Vec3{.50f,.64f,.94f}*flash;
        result.fogDensity=sky.density*(1.f-flash);
        result.fogColor=sky.fogColor*exposure.sky+iron::Vec3{.24f,.32f,.46f}*flash;
    }else{
        result.ambient=sky.ambient*exposure.sky;
        result.fogDensity=sky.density;
        result.fogColor=sky.fogColor*exposure.sky;
    }
    return result;
}

inline DungeonLighting vistaLighting(const DungeonLighting& source,unsigned style,std::uint32_t seed,int room){
    auto next=dungeonLighting(style,seed,source.seconds,room);
    if(source.navigationSurvey)next.survey();
    return next;
}

inline constexpr const char* dungeonLightingGLSL=R"GLSL(
uniform int dlCount, bakedCount;
uniform vec3 dlAmbient, dlFog;
uniform float dlDensity;
uniform vec4 dlPosition[10], dlDirection[10], dlColour[10];
float sourceWeight(int i,vec3 world,out vec3 ray){
    vec3 v=world-dlPosition[i].xyz;
    float squared=dot(v,v),radius=dlPosition[i].w;
    ray=v*inversesqrt(max(squared,1e-8));
    float reach=max(0.0,1.0-squared/(radius*radius));
    float cone=1.0;
    if(dlDirection[i].w > -1.0 && squared>1e-8)
        cone=smoothstep(dlDirection[i].w,dlColour[i].w,dot(ray,dlDirection[i].xyz));
    return cone*reach*reach;
}
float diffuseFacing(vec3 n,vec3 ray){return .10+.90*abs(dot(n,ray));}
)GLSL";

enum class LightBehaviour { Idle, Investigate, Pursue, Retreat };
struct LightReaction {
    LightBehaviour mode=LightBehaviour::Idle;
    float speed=0;
    iron::Vec3 heading{};
    float detectionRange=0;
};
struct DenizenSight {
    float darkRange,brightRange,speed;
    // Signed attraction by source type. Positive approaches; negative recoils.
    std::array<float,3> affinity;
};
inline constexpr std::array<DenizenSight,8> dungeonSight{{
    {1.20f,4.5f,.72f,{-.9f,.65f,0}}, // bridle hound
    {.95f,4.0f,.48f,{0,.85f,-.8f}},  // ink surgeon
    {1.45f,4.3f,.46f,{1.f,-1.f,0}},  // hearth chimera
    {.65f,3.2f,.63f,{.85f,.35f,1.f}},// window moth
    {1.50f,4.0f,.43f,{0,1.f,-.75f}}, // salter
    {1.28f,4.8f,.38f,{.85f,-.65f,0}},// lamp medusa
    {1.10f,5.0f,.40f,{0,0,0}},       // warden
    {.86f,4.6f,.55f,{.65f,-1.f,.8f}} // astronomer
}};

struct DungeonAwareness {
    float memory=0;
    LightBehaviour remembered=LightBehaviour::Idle;
    iron::Vec3 lastSeen{};

    LightReaction step(float dt,unsigned species,const DungeonLighting& light,iron::Vec3 eye,
                       iron::Vec3 chest,bool lineOfSight) {
        const auto& sight=dungeonSight.at(species);
        const float distance=iron::length(chest-eye);
        const float targetLight=lightLuminance(light.sample(chest));
        float revealed=std::clamp(targetLight*.95f+light.flash,0.f,1.f);
        float cue=0;
        iron::Vec3 beacon=chest;
        for(unsigned i=0;lineOfSight && i<light.count;++i) {
            const auto& source=light.points[i];
            if(source.handKind<0)continue;
            const float signal=lightWeight(source,eye)*light.transmission(iron::length(source.position-eye));
            // Looking down the lit cone exposes the bearer even when their own
            // chest is outside it. The same cone and attenuation light the room.
            revealed=std::max(revealed,std::min(1.f,signal));
            const float response=sight.affinity.at(static_cast<size_t>(source.handKind))*signal;
            if(std::abs(response)>std::abs(cue)){cue=response;beacon=source.position;}
        }
        float range=sight.darkRange+(sight.brightRange-sight.darkRange)*revealed;
        range=std::min(range,1.f/std::max(light.fogDensity,.001f));
        // Fog reduces contrast along the target-to-observer segment.
        range*=light.transmission(distance*.65f);
        const bool sees=lineOfSight && distance<=range;
        const float delta=std::isfinite(dt)?std::max(0.f,dt):0.f;
        if(lineOfSight && std::abs(cue)>.13f) {
            remembered=cue<0?LightBehaviour::Retreat:LightBehaviour::Investigate;
            lastSeen=beacon;memory=.85f;
        } else if(sees) {
            remembered=LightBehaviour::Pursue;lastSeen=chest;memory=1.35f;
        } else {
            memory=std::max(0.f,memory-delta);
            if(memory==0)remembered=LightBehaviour::Idle;
            else if(remembered==LightBehaviour::Pursue)remembered=LightBehaviour::Investigate;
        }
        iron::Vec3 horizontal=lastSeen-eye;
        horizontal.y=0;
        const auto heading=iron::unit(horizontal,{0,0,0});
        LightReaction r{remembered,sight.speed,heading,range};
        if(remembered==LightBehaviour::Idle) {r.heading={};r.speed=0;}
        else if(remembered==LightBehaviour::Retreat){r.heading=heading*-1.f;r.speed*=1.28f;}
        else if(remembered==LightBehaviour::Investigate){r.speed*=.65f;if(iron::length(horizontal)<.24f)r.speed=0;}
        return r;
    }
};
}
