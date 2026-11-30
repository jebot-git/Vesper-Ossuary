#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace vesper::vr::rhythm {
enum class Action {Rest,Block,Slash,Stab,Shot,Intercept,Counter,Riposte};
enum class Zone {Head,Torso,LeftArm,RightArm};
enum class Kit {Empty,Blade,Gun,Mixed};
struct Note { Action action; Zone zone; int direction; int64_t beat; };
struct Playback { std::string audio; double position=0,rate=1,gain=0; bool active=false; };

inline Note note(uint32_t seed,int64_t beat,Kit kit,unsigned arrangement=0){
    Note n{Action::Rest,Zone::Torso,0,beat};
    if(beat<0 || beat%2 || kit==Kit::Empty)return n;
    constexpr std::array blade{Action::Block,Action::Slash,Action::Stab,Action::Counter};
    constexpr std::array gun{Action::Shot,Action::Intercept,Action::Riposte,Action::Shot};
    constexpr std::array mixed{Action::Block,Action::Slash,Action::Shot,Action::Stab,
                               Action::Intercept,Action::Riposte,Action::Block,Action::Counter};
    constexpr std::array secondBlade{Action::Stab,Action::Block,Action::Counter,Action::Slash};
    constexpr std::array secondGun{Action::Intercept,Action::Riposte,Action::Shot,Action::Shot};
    constexpr std::array secondMixed{Action::Shot,Action::Block,Action::Counter,Action::Stab,
                                     Action::Shot,Action::Intercept,Action::Riposte,Action::Slash};
    const uint64_t step=uint64_t(beat)/2;
    n.action=kit==Kit::Mixed?mixed[step%mixed.size()]:
             kit==Kit::Blade?blade[step%blade.size()]:gun[step%gun.size()];
    if(arrangement%2){
        n.action=kit==Kit::Mixed?secondMixed[step%secondMixed.size()]:
                 kit==Kit::Blade?secondBlade[step%secondBlade.size()]:secondGun[step%secondGun.size()];
    }
    // Seed and phrase select an anatomical side and signed stroke, while
    // keeping an interception immediately before its aimed return.
    uint32_t variation=uint32_t(step)+seed*747796405u;
    variation=(variation^(variation>>16))*2246822519u;
    n.zone=static_cast<Zone>((variation>>12)%4);
    n.direction=(variation>>19)%4;
    return n;
}

// Each four-beat bar opens with a unison strike. The left and right
// flanks answer individually on the second and fourth beat.
inline int64_t nextFlankStrike(int64_t first,unsigned lane){
    first=std::max<int64_t>(0,first);
    for(int64_t beat=first;;++beat)
        if(beat%4==0 || beat%4==(lane==0?1:3))return beat;
}

struct Track { std::string audio,title; double duration; std::vector<double> beats; std::vector<double> sections{}; };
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
    int64_t offset=0;
    double time=0,speed=0,transportRate=.78,volume=.14,stillFor=0;
    bool playingPhrase=false;
    const Track& song()const{return score.tracks[track];}
    size_t next()const{
        const auto& b=song().beats;
        return std::upper_bound(b.begin(),b.end(),time+1e-8)-b.begin();
    }
public:
    explicit Conductor(const Score& s,uint32_t=0):score(s){}
    void reset(){track=0;offset=0;time=speed=stillFor=0;transportRate=.78;volume=.14;playingPhrase=false;}
    nlohmann::json checkpoint()const{return {{"audio",song().audio},{"position",time},{"offset",offset}};}
    void restore(const nlohmann::json& value){
        reset();
        if(!value.is_object() || !value.contains("audio"))return;
        const auto name=value.value("audio",std::string{});
        const auto found=std::find_if(score.tracks.begin(),score.tracks.end(),
            [&](const Track& candidate){return candidate.audio==name;});
        if(found==score.tracks.end())return;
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
            track=(track+1)%score.tracks.size();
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
    Note challenge(uint32_t seed,int64_t due,Kit kit)const{
        const auto end=offset+int64_t(song().beats.size());
        const bool upcoming=due>=end;
        const auto selected=upcoming?(track+1)%score.tracks.size():track;
        const auto& source=score.tracks[selected];
        const auto first=upcoming?end:offset;
        // A warning issued before a track change uses the same arrangement
        // as the corresponding contact after the change.
        const auto start=std::clamp<int64_t>(due-due%16-first,0,int64_t(source.beats.size())-1);
        const auto section=std::upper_bound(source.sections.begin(),source.sections.end(),source.beats[size_t(start)])
                          -source.sections.begin();
        return note(seed+uint32_t(selected)*8191u,due,kit,unsigned(section+selected));
    }
    double untilBeat()const{
        const auto& b=song().beats;
        size_t i=next();
        return (i<b.size()?b[i]-time:song().duration-time+
                score.tracks[(track+1)%score.tracks.size()].beats.front())/transportRate;
    }
    // Signed real seconds to a charted strike, including a note across a song seam.
    double secondsTo(int64_t beat)const{
        const auto i=beat-offset;
        const auto& b=song().beats;
        if(i>=0 && size_t(i)<b.size())return (b[size_t(i)]-time)/transportRate;
        const auto& nextSong=score.tracks[(track+1)%score.tracks.size()];
        const auto j=i-int64_t(b.size());
        if(j>=0 && size_t(j)<nextSong.beats.size())
            return (song().duration-time+nextSong.beats[size_t(j)])/transportRate;
        return -1.;
    }
    double distanceToBeat()const{
        const auto& b=song().beats;
        const auto i=next();
        const Track& prev=score.tracks[(track+score.tracks.size()-1)%score.tracks.size()];
        const double after=i?std::abs(time-b[i-1]):
            (offset>0?time+prev.duration-prev.beats.back():1e9);
        return std::min(after/transportRate,untilBeat());
    }
    bool onBeat()const{return distanceToBeat()<=std::min(.125,.24*period()/transportRate);}
    float pulse()const{return float(std::clamp(1.-distanceToBeat()/.15,0.,1.));}
    Playback playback()const{return {song().audio,time,transportRate,volume,!song().audio.empty()};}
};
}
