// Linear RGB light, stage-local metres and seconds. Build one snapshot per simulation
// frame and reuse it for both eyes and for the denizen's perception.
#pragma once

#include "arms.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace vesper::vr {

enum class LampKind { Tallow, BlueSalt, WatchBeam };
enum class FixtureKind { Window, Sconce, Gas, Ember };
struct DungeonFixture {
    FixtureKind kind;
    iron::Vec3 position;
    iron::Vec3 inward{0,-1,0};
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
    {{.27f,.25f,.23f},{.063f,.070f,.088f},.061f,.72f,{1.f,.93f,1.08f}},     // Quarantine Close
    {{.135f,.17f,.16f},{.033f,.055f,.053f},.047f,.42f,{1.f,1.10f,1.14f}},// Anatomical Theatre
    {{.135f,.073f,.044f},{.032f,.012f,.007f},.138f,.08f,{.82f,1.20f,.61f}},// Cinder Pumpworks
    {{.24f,.29f,.26f},{.063f,.095f,.079f},.092f,.93f,{.88f,1.13f,.82f}},     // Winter Conservatory
    {{.071f,.106f,.136f},{.014f,.035f,.057f},.138f,.32f,{.66f,1.34f,.71f}},// Flooded Chancel
    {{.12f,.105f,.18f},{.047f,.040f,.085f},.040f,.76f,{1.05f,.77f,1.2f}},// Astral Scriptorium
    {{.19f,.205f,.26f},{.080f,.094f,.147f},.087f,1.f,{.73f,1.f,1.04f}},     // Mourning Viaduct
    {{.054f,.044f,.082f},{.027f,.017f,.045f},.075f,0.f,{1.23f,.67f,.9f}}  // Inverted Reliquary
}};
inline constexpr std::array<const char*,8> dungeonSpecies{
    "bridle_hound","ink_surgeon","hearth_chimera","window_moth","salter_of_names",
    "lamp_medusa","warden","vesper_astronomer"
};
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
struct DungeonLighting {
    iron::Vec3 ambient{}, fogColor{};
    float fogDensity=0, flash=0;
    unsigned count=0,style=0;
    std::array<LightPoint,9> points{};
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
                add({position,dir,iron::Vec3{.46f,.66f,.95f}*(.75f+4.f*flash),6.8f,.04f,.65f});
                break;
            case FixtureKind::Sconce:
                add({position,dir,iron::Vec3{1.35f,.54f,.17f}*(.94f+.06f*std::sin(clock*3.7f)),2.75f,-1,1});
                break;
            case FixtureKind::Gas:
                add({position,dir,{.49f,1.04f,.82f},3.5f,-1,1});
                break;
            case FixtureKind::Ember:
                add({position,dir,iron::Vec3{2.3f,.50f,.12f}*(.91f+.09f*std::sin(clock*1.8f)),3.0f,-1,1});
                break;
        }
    }
    void addFixture(const DungeonFixture& f) { addFixture(f.kind,f.position,f.inward); }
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
    iron::Vec3 sample(iron::Vec3 p) const {
        auto energy=ambient;
        for(unsigned i=0;i<count;++i) energy=energy+points[i].color*lightWeight(points[i],p);
        return energy;
    }
    float transmission(float metres) const { return std::exp(-fogDensity*std::max(0.f,metres)); }
};
inline DungeonLighting dungeonLighting(unsigned style,std::uint32_t seed,double seconds) {
    const auto& sky=dungeonSkies.at(style);
    // Iron Soldier XR's weatherNoise(seed,0) keeps the seventeen-second clock
    // deterministic across sessions. Its 100 ms strike has a 100 ms afterglow.
    auto h=seed;
    h^=h>>16;h*=0x85ebca6bu;h^=h>>13;h*=0xc2b2ae35u;h^=h>>16;
    const double time=std::isfinite(seconds)?std::max(0.,seconds):0.;
    const double phase=std::fmod(time+10.*double(h>>8)/16777216.,17.);
    const float flash=sky.stormExposure*(phase<.1?1.f:phase<.2?.5f:0.f);
    DungeonLighting result;
    result.seconds=time;
    result.style=style;
    result.flash=flash;
    result.ambient=sky.ambient+iron::Vec3{.39f,.52f,.76f}*flash;
    result.fogDensity=sky.density*(1.f-flash);
    result.fogColor=sky.fogColor+iron::Vec3{.14f,.19f,.26f}*flash;
    return result;
}

inline constexpr const char* dungeonLightingGLSL=R"GLSL(
uniform int dlCount;
uniform vec3 dlAmbient, dlFog;
uniform float dlDensity;
uniform vec4 dlPosition[9], dlDirection[9], dlColour[9];
vec3 dungeonShade(vec3 surface, vec3 world, vec3 eye, vec3 normal, float emissive,
                  bool hasFinish,vec2 roughMetal) {
    vec3 energy=dlAmbient*(.68+.32*max(0.0,normal.y));
    vec3 highlight=vec3(0);
    vec3 viewDir=normalize(eye-world);
    float gloss=1.0-roughMetal.x;
    float exponent=mix(5.0,80.0,gloss*gloss);
    vec3 reflectance=mix(vec3(.075),surface,roughMetal.y);
    for(int i=0;i<dlCount;++i) {
        vec3 v=world-dlPosition[i].xyz;
        float d2=dot(v,v), radius=dlPosition[i].w;
        float reach=max(0.0,1.0-d2/(radius*radius));
        vec3 ray=v*inversesqrt(max(d2,0.00000001));
        float cone=1.0;
        if(dlDirection[i].w > -1.0 && d2>0.00000001)
            cone=smoothstep(dlDirection[i].w,dlColour[i].w,dot(ray,dlDirection[i].xyz));
        float diffuse=.28+.72*abs(dot(normal,ray));
        energy+=dlColour[i].xyz*(diffuse*cone*reach*reach);
        if(hasFinish && reach>0.0 && cone>0.0) {
            vec3 h=viewDir-ray;
            float facing=max(0.0,dot(normal,-ray));
            float peak=max(0.0,dot(normal,h)*inversesqrt(max(dot(h,h),1e-8)));
            highlight+=dlColour[i].xyz*(cone*reach*reach*facing*pow(peak,exponent));
        }
    }
    vec3 lit=surface*(energy+vec3(emissive))+highlight*reflectance*gloss;
    float tr=exp(-dlDensity*length(world-eye));
    return mix(dlFog,lit,tr);
}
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
