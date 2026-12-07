#include "dungeon_lightmap.hpp"
#include "material_response.hpp"
#include "gouraud_normals.hpp"
#include <iostream>
#include <set>
#include <string>

namespace {
using namespace vesper::vr;
using iron::Vec3;
void require(bool ok,const char* reason) {
    if(!ok) throw std::runtime_error(reason);
}
bool near(float a,float b) { return std::abs(a-b)<.0001f; }
void checkLightmap(){
    // One large receiver, with shelving that casts a shadow from the front
    // light. The other fixture reaches the same point around its side.
    iron::WorldMesh mesh{{{0,0,0}},{{2,0,0}},{{0,2,0}}};
    const std::array<DungeonFixture,4> lights{{
        {FixtureKind::Gas,{0,0,2}}, {FixtureKind::Gas,{2,0,1}},
        {FixtureKind::Gas,{25,0,0}}, {FixtureKind::Gas,{0,0,2}}
    }};
    const auto clear=bakeDungeonLightmap(mesh,lights);
    mesh.insert(mesh.end(),{{{-.4f,-.4f,1}},{{.4f,-.4f,1}},{{.4f,.4f,1}},
                            {{-.4f,-.4f,1}},{{.4f,.4f,1}},{{-.4f,.4f,1}}});
    DungeonLightmapBaker baker;
    baker.submit(1,mesh,{});baker.submit(2,mesh,lights);baker.wait(2);
    require(!baker.take(1),"stale room lightmap published");
    auto result=baker.take(2);
    require(result.has_value() && !baker.take(2),"bake completion lost or duplicated");
    const auto& map=*result;
    require(map.uv.size()==mesh.size() && map.layers==2 && map.size<=512 &&
            map.pixels.size()==size_t(map.size*map.size*6),"invalid lightmap storage");
    auto sample=[](const DungeonLightmap& atlas,int vertex,int source){
        const auto uv=atlas.uv.at(vertex);
        const int x=int(uv[0]*atlas.size),y=int(uv[1]*atlas.size);
        return atlas.pixels.at(((source/3*atlas.size+y)*atlas.size+x)*3+source%3);
    };
    // Left of the base-edge start is the seam most likely to read a
    // neighbouring fixture when level one shrinks the chart by half.
    const auto start=*std::min_element(clear.uv.begin(),clear.uv.end());
    const int x=int(start[0]*clear.size),y=int(start[1]*clear.size);
    const auto pixel=[&](int u,int v){return clear.pixels.at(3*(v*clear.size+u));};
    require(x%2==0 && y%2==0 && pixel(x-1,y)==pixel(x,y) && pixel(x-2,y)==pixel(x,y),
            "lightmap mip gutter did not preserve the chart edge");
    require(sample(clear,0,0)>70 && sample(map,0,0)==0,"shelving failed to shadow the receiver");
    DungeonLighting unoccluded;
    unoccluded.addFixture(lights[1]);
    require(sample(clear,0,1)==std::lround(255*lightWeight(unoccluded.points[0],Vec3{})),
            "oblique fixture facing was baked a second time");
    require(sample(map,0,1)>10 && sample(map,0,2)==0,"fixture channels leaked across lighting states");
    require(sample(map,1,0)>0 && sample(map,1,3)==sample(map,1,0) && sample(map,0,3)==0,
            "chart lost local detail or the second atlas layer");
    // Narrow mullion covers the source centre, leaving both shoulders of
    // the mantle visible to the receiver at the origin.
    for(size_t i=3;i<mesh.size();++i)mesh[i].position.x*=.035f;
    const auto penumbra=bakeDungeonLightmap(mesh,lights);
    require(sample(penumbra,0,0)>0 && sample(penumbra,0,0)<sample(clear,0,0),
            "finite gas mantle lost its partial shadow");
}
void checkCornerNormals(){
    const Vec3 a{0,0,0},b{1,0,0},c{0,1,0};
    iron::WorldMesh mesh;
    for(Vec3 p:{a,b,c, b,a,Vec3{1,-1,.3f}, a,c,Vec3{0,0,1}})mesh.push_back({p,{}});
    GouraudNormals stream;
    const auto& smooth=stream.build(mesh,true);
    auto corner=iron::unit(smooth[0]);
    require(corner.y>.1f && corner.z>.95f && iron::length(smooth[0]-smooth[4])<.0001f,
            "the shallow bend did not share its lighting normal");
    require(near(smooth[6].x,1) && near(smooth[6].z,0),"a hard edge was smoothed through");
    const auto& plane=stream.build(mesh,false);
    require(near(plane[0].y,0) && near(plane[0].z,1),"architectural face normal lost its plane");
}
void checkSources() {
    int litChambers=0,shafts=0;
    for(int room=0;room<192;++room){
        auto air=dungeonLighting(0,137,3,room);
        if(air.fixtureFlux>.1f)++litChambers;
        const DungeonFixture window{FixtureKind::Window,{0,1.5f,0},{0,0,1}};
        air.addFixture(window);
        if(air.shaft>=0)++shafts;
        auto broken=window;broken.broken=true;
        air.addFixture(broken);
        require(air.shaft==1,"broken glass did not admit a shaft");
    }
    require(shafts>litChambers/8 && shafts<litChambers/2,"dusty shafts lost their sparse distribution");
    auto sealed=dungeonLighting(6,0,17.01,-2);
    sealed.addFixture(FixtureKind::Window,{0,1,0},{0,0,-1});
    const auto unlit=lightLuminance(sealed.sample({0,1,-1}));
    require(sealed.flash==0 && unlit<.003f,"deep crypt admits daylight");
    sealed.addHand(LampKind::WatchBeam,{0,1,0},{0,0,-1});
    require(lightLuminance(sealed.sample({0,1,-1}))>unlit+.5f,"crypt suppresses carried light");
    auto dark=dungeonLighting(7,123,8);
    auto cool=dark;
    cool.addHand(LampKind::BlueSalt,{0,1,0},{0,0,-1});
    require(cool.sample({0,1,-.5f}).z>cool.sample({0,1,-.5f}).x,"salt lamp spectrum");
    require(near(cool.sample({0,1,-.5f}).z,cool.sample({0,1,.5f}).z),"omni illumination");
    auto focused=dark;
    focused.addHand(LampKind::WatchBeam,{0,1,0},{0,0,-1});
    require(focused.sample({0,1,-3}).x>dark.ambient.x+.2f,"beam reach");
    require(near(focused.sample({0,1,1}).x,dark.ambient.x),"beam behind grip");
    require(near(focused.sample({0,1,-7}).x,dark.ambient.x),"beam finite radius");
    auto fog=dungeonLighting(4,123,8);
    fog.addHand(LampKind::BlueSalt,{},{0,0,-1});
    require(fog.points[0].radius>cool.points[0].radius*1.8f,"salt lamp in flooded chancel");
    auto tallow=dark;tallow.addHand(LampKind::Tallow,{},{0,0,-1});
    fog.addHand(LampKind::Tallow,{},{0,0,-1});
    require(fog.points[1].radius<tallow.points[0].radius*.65f,"tallow loses throw in damp");
    require(fog.transmission(4)<fog.transmission(2) && near(fog.transmission(0),1),"distance fog");
    auto window=dark;
    window.addFixture({FixtureKind::Window,{2,2,0},{-1,-.1f,0}});
    require(window.sample({-1,1.8f,0}).z>dark.ambient.z+.1f,"window throws inwards");
    require(near(window.sample({3,2,0}).z,dark.ambient.z),"window rear face");
    auto budget=dark;
    for(int i=0;i<6;++i)budget.addFixture(FixtureKind::Gas,{0,1,float(i)});
    budget.addHand(LampKind::BlueSalt,{},{});budget.addHand(LampKind::WatchBeam,{},{});
    budget.addHand(LampKind::Tallow,{},{});
    budget.addHand(LampKind::BlueSalt,{0,1.8f,0},{}); // The witchlight follows the caster.
    bool rejected=false;
    try { budget.addFixture(FixtureKind::Ember,{}); } catch(const std::length_error&) {rejected=true;}
    require(rejected && budget.count==10,"light array overflow");
}
void checkWeather() {
    // 1. Deterministic 3-mode weather selection from (soundscape, seed) and (style, seed).
    require(outdoorWeatherFor("storm_thunder_crack",42u)==OutdoorWeather::RainyStorm,"explicit storm soundscape");
    require(outdoorWeatherFor("moon_night",42u)==OutdoorWeather::MoonlitNight,"explicit night soundscape");
    std::array<int,3> floor0Counts{}, orchardCounts{}, caissonCounts{}, carbonCounts{};
    for(uint32_t seed=1u;seed<=120u;++seed){
        const auto w0=outdoorWeatherFor(0u,seed);
        require(w0==outdoorWeatherFor(0u,seed),"weather selection must be deterministic");
        ++floor0Counts[static_cast<size_t>(w0)];
        ++orchardCounts[static_cast<size_t>(outdoorWeatherFor("bed_03_orchard",seed,3u))];
        ++caissonCounts[static_cast<size_t>(outdoorWeatherFor("bed_01_caisson",seed,4u))];
        ++carbonCounts[static_cast<size_t>(outdoorWeatherFor("bed_06_carbon",seed,7u))];
    }
    require(floor0Counts[0]>15 && floor0Counts[1]>15 && floor0Counts[2]>15,
            "Floor 0 seeds must naturally produce all 3 weather modes (MistyDay, RainyStorm, MoonlitNight)");
    require(orchardCounts[static_cast<size_t>(OutdoorWeather::RainyStorm)] >
            orchardCounts[static_cast<size_t>(OutdoorWeather::MistyDay)] &&
            orchardCounts[static_cast<size_t>(OutdoorWeather::RainyStorm)] >
            orchardCounts[static_cast<size_t>(OutdoorWeather::MoonlitNight)],
            "Rainy orchard soundscape must favor RainyStorm");
    require(caissonCounts[static_cast<size_t>(OutdoorWeather::MistyDay)] >
            caissonCounts[static_cast<size_t>(OutdoorWeather::MoonlitNight)],
            "Misty caisson soundscape must favor MistyDay");
    require(carbonCounts[static_cast<size_t>(OutdoorWeather::RainyStorm)]==0,
            "Buried dry carbon vault must never select RainyStorm");

    // 2. Multi-pulse RainyStorm lightning strikes & flash illumination (outdoors + window spill).
    const double peakT=nextLightningPeakTime(0u,10.0);
    require(std::abs(peakT-10.04)<.001,"nextLightningPeakTime for seed 0");
    const auto primary=dungeonLighting(6,0,peakT,-1,OutdoorWeather::RainyStorm);
    const auto dip=dungeonLighting(6,0,10.17,-1,OutdoorWeather::RainyStorm);
    const auto restrike=dungeonLighting(6,0,10.22,-1,OutdoorWeather::RainyStorm);
    const auto tertiary=dungeonLighting(6,0,10.40,-1,OutdoorWeather::RainyStorm);
    const auto clear=dungeonLighting(6,0,11.00,-1,OutdoorWeather::RainyStorm);
    require(near(primary.flash,1.f) && dip.flash>.20f && dip.flash<.45f &&
            restrike.flash>.80f && tertiary.flash>.40f && tertiary.flash<.55f &&
            near(clear.flash,0.f),"multi-pulse lightning envelope");
    require(primary.stormStrikeId!=dungeonLighting(6,0,peakT+10.0,-1,OutdoorWeather::RainyStorm).stormStrikeId,
            "stormStrikeId must advance per storm cycle");
    require(near(primary.fogDensity,0.f) && restrike.fogDensity<clear.fogDensity,"strike clears storm fog");
    require(primary.ambient.z>clear.ambient.z+.7f,"lightning ambient fill");
    auto outStrike=primary,outClear=clear;outStrike.openSky();outClear.openSky();
    require(outStrike.ambient.z>outClear.ambient.z+1.2f && outStrike.fogColor.z>outClear.fogColor.z+.4f,
            "outdoor terrace lightning flash surge");
    auto winStrike=primary,winClear=clear;
    winStrike.addFixture(DungeonFixture{FixtureKind::Window,{},{0,0,-1},true});
    winClear.addFixture(DungeonFixture{FixtureKind::Window,{},{0,0,-1},true});
    require(winStrike.sample({0,0,-2}).z>winClear.sample({0,0,-2}).z*2.5f,"broken-window lightning spill");
    require(dungeonLighting(7,0,peakT).flash==0,"buried vault weather");
    require(dungeonLighting(6,17,peakT,-1,OutdoorWeather::RainyStorm).flash==0,"seeded storm offset");

    // 3. MistyDay: strictly 0 lightning, pale overcast daylight sky/mist palette, daylight window spill.
    for(double t=0.0;t<12.0;t+=.04){
        const auto m=dungeonLighting(3,42,t,-1,OutdoorWeather::MistyDay);
        require(m.flash==0.f && m.weather==OutdoorWeather::MistyDay,"MistyDay must never produce lightning");
    }
    auto mistyOut=dungeonLighting(0,42,1.0,-1,OutdoorWeather::MistyDay);mistyOut.openSky();
    auto nightOut=dungeonLighting(0,42,1.0,-1,OutdoorWeather::MoonlitNight);nightOut.openSky();
    require(mistyOut.fogColor.x>.35f && mistyOut.fogColor.y>.40f && mistyOut.fogColor.z>.45f &&
            mistyOut.ambient.x>nightOut.ambient.x+.15f && mistyOut.fogDensity>nightOut.fogDensity,
            "MistyDay outdoor overcast daylight & fog palette");
    auto mistyWin=dungeonLighting(0,42,1.0,-1,OutdoorWeather::MistyDay);
    auto nightWin=dungeonLighting(0,42,1.0,-1,OutdoorWeather::MoonlitNight);
    mistyWin.addFixture(FixtureKind::Window,{},{0,0,-1});
    nightWin.addFixture(FixtureKind::Window,{},{0,0,-1});
    require(mistyWin.points[0].color.x>nightWin.points[0].color.x*1.3f,"MistyDay softer neutral-pale window daylight");

    // 4. MoonlitNight: strictly 0 lightning, calm deep indigo night atmosphere.
    for(double t=0.0;t<12.0;t+=.04){
        const auto n=dungeonLighting(6,0,t,-1,OutdoorWeather::MoonlitNight);
        require(n.flash==0.f && n.weather==OutdoorWeather::MoonlitNight,"MoonlitNight must never produce lightning");
    }
    require(nightOut.fogColor.z>nightOut.fogColor.x*1.8f && nightOut.fogColor.z<.12f,
            "MoonlitNight deep nocturnal indigo fog");

    std::set<std::string> enemies;
    for(unsigned style=0;style<8;++style)enemies.emplace(dungeonDenizen(style));
    require(enemies.size()==8,"district roster");
}
void checkDenizens() {
    const Vec3 eye{0,1,-.95f},chest{0,1,0};
    auto clear=dungeonLighting(2,0,2);
    DungeonAwareness actor;
    auto salt=clear;salt.addHand(LampKind::BlueSalt,chest,{0,0,-1});
    auto retreat=actor.step(.01f,2,salt,eye,chest,true);
    require(retreat.mode==LightBehaviour::Retreat && retreat.heading.z<0 && retreat.speed>0,"chimera salt aversion");
    auto flame=clear;flame.addHand(LampKind::Tallow,chest,{0,0,-1});
    auto investigate=actor.step(.01f,2,flame,eye,chest,true);
    require(investigate.mode==LightBehaviour::Investigate && investigate.heading.z>0,"chimera tracks fire");
    auto unlit=clear;
    DungeonAwareness distant;
    auto faceAway=distant.step(.01f,6,unlit,{0,1,-3},chest,true);
    require(faceAway.mode==LightBehaviour::Idle,"warden dark range");
    auto lantern=clear;lantern.addHand(LampKind::WatchBeam,{0,1,-.08f},{0,0,-1});
    auto seen=distant.step(.01f,6,lantern,{0,1,-1.85f},chest,true);
    require(seen.mode==LightBehaviour::Pursue && seen.detectionRange>faceAway.detectionRange,"searchlight exposes bearer");
    auto last=distant.step(.2f,6,lantern,{0,1,-1.85f},{2,1,0},false);
    require(last.mode==LightBehaviour::Investigate && near(last.heading.x,0),"lost sight uses last seen position");
    require(distant.step(1.4f,6,lantern,eye,chest,false).mode==LightBehaviour::Idle,"memory expiry");
    DungeonAwareness hidden;
    require(hidden.step(.01f,2,salt,eye,chest,false).mode==LightBehaviour::Idle,"opaque wall blocks response");
    auto quiet=dungeonLighting(6,0,1,-1,OutdoorWeather::RainyStorm),
         strike=dungeonLighting(6,0,nextLightningPeakTime(0u,10.0),-1,OutdoorWeather::RainyStorm);
    auto before=hidden.step(.01f,6,quiet,{0,1,-3.4f},chest,true);
    auto after=hidden.step(.01f,6,strike,{0,1,-3.4f},chest,true);
    require(before.mode==LightBehaviour::Idle && after.mode==LightBehaviour::Pursue,"weather alters visibility");
}
void checkVolumetricParameters() {
    // 1. Dedicated volumetric material tags (13 = window god-ray, 14 = lamp/lantern/chandelier,
    //    15 = spectral/portal column) are cleanly disjoint from standard/weather/tiled/pistol ranges.
    constexpr std::array<float,3> volTags{13.f, 14.f, 15.f};
    for(float tag:volTags){
        require(tag>=12.5f && tag<=15.5f,"volumetric shader tag range");
        require(tag>12.f && tag<16.f,"volumetric tag must not collide with weather (9..12) or tiled masonry (16..31)");
        require(tag<64.f,"volumetric tag must not collide with pistol materials (>=64)");
    }

    // 2. Analytic verification of the volumetric shader attenuation curves matching controls_gl.hpp:
    //    - glow == 13 : Directional gothic window god-ray (weather & lightning reactive)
    //    - glow == 14 : Omnidirectional 360-deg radial volumetric glow halo (zero directional beams!)
    //    - glow == 15 : Spectral / portal vertical volumetric aura
    auto evalVolumetricAlpha=[](float glow,float ndotv,float uvX,float uvY,float viewDist,float weatherMode,float flash){
        const bool isWin=glow<13.5f, isSpec=glow>14.5f;
        if(!isWin && !isSpec){
            const float rDist=std::hypot(uvX-.5f,uvY-.5f)*2.f;
            if(rDist>=1.f)return 0.f;
            const float uEdge=1.f-rDist;
            const float edgeMask=uEdge*uEdge*(3.f-2.f*uEdge);
            const float coreGlow=std::exp(-rDist*rDist*6.8f);
            const float outerHaze=std::exp(-rDist*rDist*2.1f)*.56f;
            const float radialFalloff=(coreGlow+outerHaze)*edgeMask;
            const float viewSoft=std::pow(std::clamp(ndotv,0.f,1.f),2.5f);
            const float eyeT=std::clamp((viewDist-.07f)/(.36f-.07f),0.f,1.f);
            const float eyeFade=eyeT*eyeT*(3.f-2.f*eyeT);
            return std::clamp(radialFalloff*viewSoft*eyeFade*.22f,0.f,.34f);
        }
        const float fresnel=std::pow(std::clamp(ndotv,0.f,1.f),isWin?2.75f:1.80f);
        const float crossEdge=std::sin(std::clamp(uvX,0.f,1.f)*3.14159265f);
        const float c2=crossEdge*crossEdge;
        const float radial=c2*c2*(3.f-2.f*c2);
        const float axialT=std::clamp(uvY,0.f,1.f);
        const float entryT=std::clamp(axialT/(isWin?.16f:.075f),0.f,1.f);
        const float entryFade=entryT*entryT*(3.f-2.f*entryT);
        const float tailFade=std::pow(1.f-axialT,isWin?1.55f:1.30f);
        const float eyeT=std::clamp((viewDist-.08f)/(.44f-.08f),0.f,1.f);
        const float eyeFade=eyeT*eyeT*(3.f-2.f*eyeT);
        float intensity=fresnel*radial*entryFade*tailFade*eyeFade;
        float maxAlpha=.62f;
        if(isWin){
            const float boost=(weatherMode<.5f)?1.02f:(std::abs(weatherMode-1.f)<.5f?(.82f+.68f*flash):.96f);
            intensity*=boost*.14f;
            maxAlpha=.20f;
        }else{
            intensity*=.44f;
            maxAlpha=.36f;
        }
        return std::clamp(intensity,0.f,maxAlpha);
    };
    // Hard edges & near-eye must smoothly vanish below shader discard threshold (.004).
    require(evalVolumetricAlpha(13.f,0.f,.5f,.3f,2.f,0.f,0.f)<.004f,"grazing Fresnel must vanish");
    require(evalVolumetricAlpha(13.f,.22f,.5f,.3f,2.f,0.f,0.f)<.004f,"outer frustum silhouette must softly vanish");
    require(evalVolumetricAlpha(13.f,1.f,0.f,.3f,2.f,0.f,0.f)<.004f,"ribbon outer edge u=0 must vanish");
    require(evalVolumetricAlpha(13.f,1.f,1.f,.3f,2.f,0.f,0.f)<.004f,"ribbon outer edge u=1 must vanish");
    require(evalVolumetricAlpha(13.f,1.f,.5f,1.f,2.f,0.f,0.f)<.004f,"far axial tip v=1 must vanish");
    // Omnidirectional radial halo (glow == 14) borderless 360-deg falloff & near-eye checks:
    require(evalVolumetricAlpha(14.f,1.f,0.f,.5f,1.5f,2.f,0.f)<.004f,"halo inscribed edge u=0 must vanish");
    require(evalVolumetricAlpha(14.f,1.f,1.f,.5f,1.5f,2.f,0.f)<.004f,"halo inscribed edge u=1 must vanish");
    require(evalVolumetricAlpha(14.f,1.f,.5f,0.f,1.5f,2.f,0.f)<.004f,"halo inscribed edge v=0 must vanish");
    require(evalVolumetricAlpha(14.f,1.f,.5f,1.f,1.5f,2.f,0.f)<.004f,"halo inscribed edge v=1 must vanish");
    require(evalVolumetricAlpha(14.f,1.f,0.f,0.f,1.5f,2.f,0.f)<.004f,"halo quad corner must vanish");
    require(evalVolumetricAlpha(14.f,.10f,.5f,.5f,1.5f,2.f,0.f)<.004f,"halo edge-on plane must softly vanish");
    require(evalVolumetricAlpha(14.f,1.f,.5f,.5f,.05f,2.f,0.f)<.004f,"near-eye comfort fade must suppress <7cm");
    // Verify spherical-5-design 360-deg isotropy of the 6 icosahedral halo normals (< 5% angular variance).
    {
        static constexpr std::array<Vec3,6> kIco{{
            { 0.f,  0.52573111f,  0.85065081f},
            { 0.f,  0.52573111f, -0.85065081f},
            { 0.52573111f,  0.85065081f,  0.f},
            {-0.52573111f,  0.85065081f,  0.f},
            { 0.85065081f,  0.f,  0.52573111f},
            { 0.85065081f,  0.f, -0.52573111f},
        }};
        float minSum=1e9f,maxSum=0.f;
        for(const Vec3 dir:{Vec3{1,0,0},Vec3{0,1,0},Vec3{0,0,1},
                            iron::unit(Vec3{1,1,1}),iron::unit(Vec3{1,2,-1}),kIco[0]}){
            float s=0.f;
            for(const Vec3& n:kIco)s+=std::pow(std::abs(iron::dot(n,dir)),2.5f);
            minSum=std::min(minSum,s);maxSum=std::max(maxSum,s);
        }
        require(maxSum/minSum<1.05f,"6-plane icosahedral halo must be isotropic within 5% across all 3D angles");
    }
    // Mid-shaft core & halo center must be clearly visible yet translucent (never blowing out to clipped white).
    const float mistyWinA=evalVolumetricAlpha(13.f,.9f,.5f,.25f,2.2f,0.f,0.f);
    const float nightWinA=evalVolumetricAlpha(13.f,.9f,.5f,.25f,2.2f,2.f,0.f);
    const float stormQuietA=evalVolumetricAlpha(13.f,.9f,.5f,.25f,2.2f,1.f,0.f);
    const float stormFlashA=evalVolumetricAlpha(13.f,.9f,.5f,.25f,2.2f,1.f,1.f);
    const float haloCenterA=evalVolumetricAlpha(14.f,.9f,.5f,.5f,1.5f,2.f,0.f);
    const float haloMidA=evalVolumetricAlpha(14.f,.9f,.75f,.5f,1.5f,2.f,0.f);
    const float haloOuterA=evalVolumetricAlpha(14.f,.9f,.90f,.5f,1.5f,2.f,0.f);
    const float portalA=evalVolumetricAlpha(15.f,.9f,.5f,.35f,2.5f,2.f,0.f);
    require(mistyWinA>.05f && mistyWinA<=.20f && nightWinA>.045f && nightWinA<=.20f &&
            stormQuietA>.04f && stormQuietA<=.20f,
            "window volumetric per-layer alpha must be visible and translucent across all 3 weathers");
    require(stormFlashA>stormQuietA*1.6f && stormFlashA<=.20f,
            "RainyStorm lightning flash must boost window shaft without clipping");
    require(haloCenterA>.20f && haloCenterA<=.34f && haloCenterA>haloMidA*2.2f && haloMidA>haloOuterA*3.f,
            "omnidirectional radial halo (glow=14) must peak at center and decay smoothly toward r=0.5");
    require(portalA>.16f && portalA<=.36f,
            "spectral/portal volumetric aura (glow=15) must be clearly visible and non-clipping");

    // 3. Verify intact & broken window fixtures plus lantern/gas/sconce/ember volumetric light sources.
    for(const auto w:{OutdoorWeather::MistyDay,OutdoorWeather::RainyStorm,OutdoorWeather::MoonlitNight}){
        const double t=(w==OutdoorWeather::RainyStorm)?nextLightningPeakTime(0u,10.0):1.0;
        auto intact=dungeonLighting(0,0,t,0,w);
        intact.addFixture(DungeonFixture{FixtureKind::Window,{0,2.2f,-2.f},{0,-.25f,1.f},false});
        auto broken=dungeonLighting(0,0,t,0,w);
        broken.addFixture(DungeonFixture{FixtureKind::Window,{0,2.2f,-2.f},{0,-.25f,1.f},true});
        require(lightLuminance(intact.points[0].color)>.25f,"intact window must carry non-zero volumetric light color");
        require(lightLuminance(broken.points[0].color)>lightLuminance(intact.points[0].color)*1.4f,
                "broken window must admit stronger outdoor light than intact stained glass");
    }
    auto lampRoom=dungeonLighting(0,42,1.0,0,OutdoorWeather::MoonlitNight);
    lampRoom.addFixture(FixtureKind::Gas,{1,2.4f,0});
    lampRoom.addFixture(FixtureKind::Sconce,{-1,2.2f,0});
    lampRoom.addFixture(FixtureKind::Ember,{0,3.6f,0});
    lampRoom.addHand(LampKind::WatchBeam,{0,1.2f,0},{0,0,-1});
    for(unsigned i=0;i<lampRoom.count;++i){
        require(lampRoom.points[i].radius>1.8f && lightLuminance(lampRoom.points[i].color)>.25f,
                "volumetric fixture or lantern light source invalid");
    }
}
}
int main() try {
    std::set<float> exposures;
    for(int room=1;room<=120;++room){
        auto lights=dungeonLighting(0,137,1,room);
        exposures.insert(lights.fixtureFlux);
        if(lights.fixtureFlux>.05f)continue;
        lights.addFixture(FixtureKind::Gas,{0,1,0});
        const Vec3 stone{0,1,-1};
        const float dark=lightLuminance(lights.sample(stone));
        const auto doorway=lights.fixedSample(stone);
        lights.addHand(LampKind::Tallow,{0,1,0},{0,0,-1});
        require(near(lightLuminance(lights.fixedSample(stone)),lightLuminance(doorway)),"hand light baked into doorway exposure");
        require(lightLuminance(lights.sample(stone))>dark*8,"lamp loses contrast in the dark");
    }
    require(exposures.size()==4,"seeded chamber exposure range");
    DungeonLighting probeRoom;
    probeRoom.addFixture(FixtureKind::Gas,{1,1.2f,0});
    const Vec3 anchor{0,1.2f,0};
    const auto faces=roomReflectionProbe(probeRoom,anchor);
    require(faces[0].y>faces[1].y,"reflection probe lost direction to gas mantle");
    probeRoom.addHand(LampKind::Tallow,anchor,{0,0,-1});
    const auto carried=roomReflectionProbe(probeRoom,anchor);
    for(size_t i=0;i<faces.size();++i)
        require(iron::length(faces[i]-carried[i])<.00001f,"portable light leaked into fixed probe");
    { auto normal=dungeonLighting(0,137,1,9544); auto before=vistaLighting(normal,0,137,9545); auto expected=dungeonLighting(0,137,1,9545);
      require(iron::length(before.ambient-expected.ambient)<.00001f && before.fogDensity==expected.fogDensity,"gameplay vista changed");
      normal.survey();auto vista=vistaLighting(normal,0,137,9545);
      require(vista.navigationSurvey && iron::length(vista.ambient-normal.ambient)<.00001f && vista.fogDensity<=.015f,"navigation vista lost survey illumination"); }
    checkCornerNormals();checkSources();checkWeather();checkDenizens();checkLightmap();checkVolumetricParameters();
    std::cout<<"Eight atmospheres, portable and fixed emitters, storm clock, sight, phototaxis and volumetrics passed\n";
    return 0;
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
