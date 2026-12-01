#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <stdexcept>
#include <vector>
#include <nlohmann/json.hpp>

namespace vesper::vr::rhythm {
enum class Action {Rest,Block,Slash,Stab,Shot,Intercept,Counter,Riposte};
enum class Zone {Head,Torso,LeftArm,RightArm};
enum class Kit {Empty,Blade,Gun,Mixed,HeavyBlade,HeavyGun};
struct Performance {float energy=.5f,accent=.5f; int phrase=0; bool phraseStart=false,rest=false;};
struct Note { Action action; Zone zone; int direction; int64_t beat; };
struct Playback { std::string audio; double position=0,rate=1,gain=0; bool active=false; };

inline Note note(uint32_t seed,int64_t beat,Kit kit,unsigned arrangement=0){
    Note n{Action::Rest,Zone::Torso,0,beat};
    if(beat<0 || beat%2 || kit==Kit::Empty)return n;
    // Eight action stations in a sixteen-beat phrase. Every intervening beat
    // is recovery. Each guard/catch is immediately followed by its answer.
    constexpr std::array bladeDrill{Action::Block,Action::Counter,Action::Slash,Action::Stab,Action::Block,Action::Counter,Action::Stab,Action::Slash};
    constexpr std::array bladeBuild{Action::Slash,Action::Stab,Action::Block,Action::Counter,Action::Slash,Action::Stab,Action::Block,Action::Counter};
    constexpr std::array bladeCrest{Action::Block,Action::Counter,Action::Slash,Action::Slash,Action::Block,Action::Counter,Action::Stab,Action::Stab};
    constexpr std::array gunDrill{Action::Intercept,Action::Riposte,Action::Shot,Action::Shot,Action::Intercept,Action::Riposte,Action::Shot,Action::Shot};
    constexpr std::array gunBuild{Action::Shot,Action::Intercept,Action::Riposte,Action::Shot,Action::Shot,Action::Intercept,Action::Riposte,Action::Shot};
    constexpr std::array gunCrest{Action::Intercept,Action::Riposte,Action::Shot,Action::Intercept,Action::Riposte,Action::Shot,Action::Shot,Action::Shot};
    constexpr std::array mixedDrill{Action::Block,Action::Counter,Action::Shot,Action::Stab,Action::Intercept,Action::Riposte,Action::Slash,Action::Shot};
    constexpr std::array mixedBuild{Action::Shot,Action::Intercept,Action::Riposte,Action::Slash,Action::Block,Action::Counter,Action::Shot,Action::Stab};
    constexpr std::array mixedCrest{Action::Intercept,Action::Riposte,Action::Block,Action::Counter,Action::Shot,Action::Slash,Action::Shot,Action::Stab};
    // A two-hand relic has an extra full action station to regrip or cycle.
    constexpr std::array heavyBladeDrill{Action::Block,Action::Counter,Action::Slash,Action::Rest,Action::Block,Action::Counter,Action::Stab,Action::Rest};
    constexpr std::array heavyBladeBuild{Action::Stab,Action::Rest,Action::Block,Action::Counter,Action::Slash,Action::Rest,Action::Block,Action::Counter};
    constexpr std::array heavyBladeCrest{Action::Block,Action::Counter,Action::Slash,Action::Rest,Action::Stab,Action::Rest,Action::Block,Action::Counter};
    constexpr std::array heavyGunDrill{Action::Intercept,Action::Riposte,Action::Shot,Action::Rest,Action::Intercept,Action::Riposte,Action::Shot,Action::Rest};
    constexpr std::array heavyGunBuild{Action::Shot,Action::Rest,Action::Intercept,Action::Riposte,Action::Shot,Action::Rest,Action::Intercept,Action::Riposte};
    constexpr std::array heavyGunCrest{Action::Intercept,Action::Riposte,Action::Shot,Action::Rest,Action::Shot,Action::Rest,Action::Intercept,Action::Riposte};
    const uint64_t step=uint64_t(beat)/2;
    const auto slot=step%8;
    const auto tier=arrangement%3;
    auto choose=[&](const auto& drill,const auto& build,const auto& crest){return (tier==0?drill:tier==1?build:crest)[slot];};
    if(kit==Kit::Mixed)n.action=choose(mixedDrill,mixedBuild,mixedCrest);
    else if(kit==Kit::HeavyBlade)n.action=choose(heavyBladeDrill,heavyBladeBuild,heavyBladeCrest);
    else if(kit==Kit::HeavyGun)n.action=choose(heavyGunDrill,heavyGunBuild,heavyGunCrest);
    else if(kit==Kit::Gun)n.action=choose(gunDrill,gunBuild,gunCrest);
    else n.action=choose(bladeDrill,bladeBuild,bladeCrest);
    // Paired gestures share the same side and target. Guard is an ascending
    // diagonal; its counter follows through along the opposite downward line.
    const uint64_t anchor=(n.action==Action::Counter || n.action==Action::Riposte) && step?step-1:step;
    const bool left=((anchor+seed/3+(beat/16))&1)!=0;
    const bool high=((anchor/2+seed/7)&1)!=0;
    n.zone=(n.action==Action::Block || n.action==Action::Counter)?(left?Zone::LeftArm:Zone::RightArm):
           (n.action==Action::Slash?(left?Zone::LeftArm:Zone::RightArm):(high?Zone::Head:Zone::Torso));
    if(n.action==Action::Block)n.direction=left?3:2;
    else if(n.action==Action::Counter)n.direction=left?7:6;
    else if(n.action==Action::Slash)n.direction=left?4:0;
    else n.direction=left?4:0;
    return n;
}

struct Track { std::string audio,title; double duration; std::vector<double> beats; std::vector<double> sections{};
    std::vector<Performance> performance{}; };
struct Score {
    std::vector<Track> tracks;
    explicit Score(const std::filesystem::path& root){
        std::ifstream stream(root/"audio/rhythm/playlist.json");
        if(stream){
            const auto manifest=nlohmann::json::parse(stream);
            if(manifest.at("version")!=1)throw std::runtime_error("Unsupported rhythm playlist");
            for(const auto& row:manifest.at("tracks")){
                Track t{row.at("audio"),row.at("title"),row.at("duration"),row.at("beats")};
                const std::filesystem::path audio(t.audio);
                if(audio.empty() || audio.is_absolute() || (audio.has_parent_path() && audio.parent_path()!="audio/rhythm") ||
                   !std::isfinite(t.duration) || t.duration<=0 || t.beats.size()<2)
                    throw std::runtime_error("Invalid rhythm track: "+t.title);
                double previous=-1;
                for(double b:t.beats){
                    if(!std::isfinite(b) || b<0 || b>=t.duration || b<=previous)
                        throw std::runtime_error("Invalid beat timestamps: "+t.title);
                    previous=b;
                }
                if(row.contains("sections"))for(const auto& part:row.at("sections")){
                    const double start=part.at("start_s");
                    if(start>=0 && start<t.duration && (t.sections.empty() || start>t.sections.back()))
                        t.sections.push_back(start);
                }
                // Analysis is advisory. Missing entries and malformed fields
                // leave neutral values rather than invalidating playback.
                t.performance.resize(t.beats.size());
                if(row.contains("performance") && row.at("performance").is_array()){
                    const auto& values=row.at("performance");
                    for(size_t i=0;i<std::min(values.size(),t.performance.size());++i){
                        const auto& p=values[i];if(!p.is_object())continue;
                        auto& dst=t.performance[i];
                        auto unit=[&](const char* key,float& value){
                            if(p.contains(key) && p.at(key).is_number()){
                                const double x=p.at(key).get<double>();
                                if(std::isfinite(x) && x>=0 && x<=1)value=float(x);
                            }
                        };
                        unit("energy",dst.energy);unit("accent",dst.accent);
                        if(p.contains("phrase") && p.at("phrase").is_number_integer()){
                            const auto v=p.at("phrase").get<int64_t>();
                            if(v>=0 && v<=1000000)dst.phrase=int(v);
                        }
                        if(p.contains("phrase_start") && p.at("phrase_start").is_boolean())dst.phraseStart=p.at("phrase_start").get<bool>();
                        if(p.contains("rest") && p.at("rest").is_boolean())dst.rest=p.at("rest").get<bool>();
                    }
                }
                if(!audio.has_parent_path())t.audio="audio/rhythm/"+t.audio;
                tracks.push_back(std::move(t));
            }
        }
        if(tracks.empty()){
            Track practice{"","Practice",96,{}};
            for(int i=0;i<160;++i)practice.beats.push_back(i*.60);
            tracks.push_back(std::move(practice));
        }
    }
};

class Conductor {
    const Score& score;
    size_t track=0;
    std::vector<size_t> customOrder;
    int64_t offset=0;
    double time=0,speed=0,transportRate=.78,volume=.14,stillFor=0;
    bool playingPhrase=false;
    const Track& song()const{return score.tracks[track];}
    size_t adjacent(int direction)const{
        if(customOrder.empty())return (track+score.tracks.size()+(direction>0?1:score.tracks.size()-1))%score.tracks.size();
        const auto i=std::find(customOrder.begin(),customOrder.end(),track);
        if(i==customOrder.end())return customOrder.front();
        const auto n=static_cast<size_t>(i-customOrder.begin());
        return customOrder[(n+customOrder.size()+(direction>0?1:customOrder.size()-1))%customOrder.size()];
    }
    size_t next()const{
        const auto& b=song().beats;
        return std::upper_bound(b.begin(),b.end(),time+1e-8)-b.begin();
    }
public:
    int noctePhase() const {
        const auto i=std::find(customOrder.begin(),customOrder.end(),track);
        return i==customOrder.end()?0:static_cast<int>(i-customOrder.begin());
    }
    explicit Conductor(const Score& s,uint32_t=0):score(s){}
    void reset(){track=customOrder.empty()?0:customOrder.front();offset=0;time=speed=stillFor=0;transportRate=.78;volume=.14;playingPhrase=false;}
    void useNocte(bool enabled){
        std::vector<size_t> order;
        if(enabled){
            constexpr std::array ids{"ee9c358d-c5e9-44ad-9661-6c518ee03b57","694b8e5c-3515-49f2-a540-ea9ee5344647","a92ed4c9-2d86-4679-a5c9-7db4556a3a1e"};
            for(const auto* id:ids){
                const auto found=std::find_if(score.tracks.begin(),score.tracks.end(),[&](const Track& t){return t.audio.find(id)!=std::string::npos;});
                if(found==score.tracks.end())throw std::runtime_error("Missing Nocte Tacita track");
                order.push_back(static_cast<size_t>(found-score.tracks.begin()));
            }
        }
        customOrder=std::move(order);reset();
    }
    nlohmann::json checkpoint()const{return {{"audio",song().audio},{"position",time},{"offset",offset}};}
    void restore(const nlohmann::json& value){
        reset();
        if(!value.is_object() || !value.contains("audio"))return;
        const auto name=value.value("audio",std::string{});
        const auto found=std::find_if(score.tracks.begin(),score.tracks.end(),
            [&](const Track& candidate){return candidate.audio==name;});
        if(found==score.tracks.end())return;
        if(!customOrder.empty() && std::find(customOrder.begin(),customOrder.end(),static_cast<size_t>(found-score.tracks.begin()))==customOrder.end())return;
        const double saved=value.value("position",0.);
        const int64_t first=value.value("offset",int64_t(0));
        if(!std::isfinite(saved) || saved<0 || saved>=found->duration || first<0 || first>1000000000)return;
        track=static_cast<size_t>(found-score.tracks.begin());time=saved;offset=first;
    }
    void tick(double dt,double forwardMetres,bool canEngage=true,bool inCombat=false){
        if(!std::isfinite(dt) || dt<=0 || dt>.5)return;
        const double measured=std::isfinite(forwardMetres)?std::clamp(forwardMetres/dt,0.,2.):0.;
        speed+=(measured-speed)*(-std::expm1(-dt/.30));
        if(inCombat){playingPhrase=true;stillFor=0;}
        else if(!canEngage){playingPhrase=false;stillFor=0;}
        else if(speed>=.15){playingPhrase=true;stillFor=0;}
        else if(speed<.070){stillFor+=dt;if(stillFor>=.75)playingPhrase=false;}
        else stillFor=0;
        const double stride=inCombat?1.:std::clamp((speed-.07)/.48,0.,1.);
        if(inCombat)transportRate=1.;
        else transportRate+=(.78+.22*stride-transportRate)*(-std::expm1(-dt/.42));
        const double level=playingPhrase?.57+.28*stride:.14;
        volume+=(level-volume)*(-std::expm1(-dt/.42));
        time+=dt*transportRate;
        while(time>=song().duration){
            time-=song().duration;offset+=static_cast<int64_t>(song().beats.size());
            track=adjacent(1);
        }
    }
    bool engaged()const{return playingPhrase && time>=song().beats.front() && time<=song().beats.back();}
    double position()const{return time;}
    double rate()const{return transportRate;}
    double gain()const{return volume;}
    size_t trackIndex()const{return track;}
    int64_t beatIndex()const{return offset+static_cast<int64_t>(next())-1;}
    double period()const{
        const auto& b=song().beats;
        const auto i=std::clamp<size_t>(next(),1,b.size()-1);
        return b[i]-b[i-1];
    }
    Performance performanceAt(int64_t due)const{
        const auto count=int64_t(song().beats.size());
        const auto i=due-offset;
        const Track* source=&song();int64_t local=i;
        if(i>=count){source=&score.tracks[adjacent(1)];local-=count;}
        else if(i<0){
            if(offset<=0)return {};
            source=&score.tracks[adjacent(-1)];
            local+=int64_t(source->beats.size());
        }
        if(local<0 || size_t(local)>=source->performance.size())return {};
        return source->performance[size_t(local)];
    }
    Note challenge(uint32_t seed,int64_t due,Kit kit)const{
        // The global block anchor may belong to the preceding song. Reading
        // it through performanceAt keeps a pair stable across the seam.
        const int64_t block=due-due%16;
        const auto anchor=performanceAt(block);
        // Quiet passages get a measured drill; rising energy builds into
        // the crest. Accent chooses the middle tier only near its boundary.
        const unsigned arrangement=anchor.energy>=.72f?2u:
            (anchor.energy>=.40f || anchor.accent>=.72f?1u:0u);
        auto result=note(seed,due,kit,arrangement);
        const auto current=performanceAt(due);
        if(result.action==Action::Counter || result.action==Action::Riposte){
            // A rest at the defensive onset cancels its dependent answer;
            // a rest on the answer itself must not strand a successful catch.
            if(performanceAt(due-2).rest)result.action=Action::Rest;
        }else if(current.rest)result.action=Action::Rest;
        return result;
    }
    double untilBeat()const{
        const auto& b=song().beats;
        size_t i=next();
        return (i<b.size()?b[i]-time:song().duration-time+
                score.tracks[adjacent(1)].beats.front())/transportRate;
    }
    // Signed real seconds to a charted strike, including a note across a song seam.
    double secondsTo(int64_t beat)const{
        const auto i=beat-offset;
        const auto& b=song().beats;
        if(i>=0 && size_t(i)<b.size())return (b[size_t(i)]-time)/transportRate;
        const auto& nextSong=score.tracks[adjacent(1)];
        const auto j=i-int64_t(b.size());
        if(j>=0 && size_t(j)<nextSong.beats.size())
            return (song().duration-time+nextSong.beats[size_t(j)])/transportRate;
        return -1.;
    }
    double distanceToBeat()const{
        const auto& b=song().beats;
        const auto i=next();
        const Track& prev=score.tracks[adjacent(-1)];
        const double after=i?std::abs(time-b[i-1]):
            (offset>0?time+prev.duration-prev.beats.back():1e9);
        return std::min(after/transportRate,untilBeat());
    }
    bool onBeat()const{return distanceToBeat()<=std::min(.125,.24*period()/transportRate);}
    float pulse()const{return float(std::clamp(1.-distanceToBeat()/.15,0.,1.));}
    Playback playback()const{return {song().audio,time,transportRate,volume,!song().audio.empty()};}
};
}
