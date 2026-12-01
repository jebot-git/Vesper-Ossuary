#pragma once
// Interactive Nocte combat variants. Beat grading reads confirmed gameplay
// events, never scripted stand-in actions from the prototype demonstrations.
#include "rhythm_game.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace vesper::vr::nocte {
enum class Mode { Default, Corridor, Fury, Wallrun, Chain };
inline const char* name(Mode mode){
    switch(mode){
    case Mode::Corridor:return "CORRIDOR WHIP";
    case Mode::Fury:return "FURY CADENCE";
    case Mode::Wallrun:return "WALLRUN BALLET";
    case Mode::Chain:return "CHAIN CONDUCTOR";
    default:return "STANDARD RHYTHM";
    }
}
inline Mode next(Mode mode){return static_cast<Mode>((static_cast<int>(mode)+1)%5);}
struct State {
    Mode mode=Mode::Default;
    float fury=0,worldRate=1;
    int links=0,chain=0,combo=0,phase=0;
    bool corridorPrimed=false;
    int furyChain=0,wallChain=0;
    bool slaughter=false;
    int64_t furyChainBeat=-1,wallChainBeat=-1;
    int64_t lastBeat=-1;
    bool focus=false;
    void reset(){const auto keep=mode;*this={};mode=keep;}
    int multiplier() const {
        constexpr std::array<float,5> thresholds{0,40,100,180,280};
        int tier=0;for(int i=1;i<5;++i)if(fury>=thresholds[i])tier=i;
        return 1<<std::min(tier,phase==0?1:phase==1?3:4);
    }
    void reload(bool onBeat){
        if(mode==Mode::Fury)fury=std::clamp(fury+(onBeat?12.f:-4.f),0.f,400.f);
        if(mode==Mode::Corridor && !onBeat)combo=0;
    }
    void beat(int64_t index){
        if(index<0 || index==lastBeat)return;
        if(lastBeat>=0 && mode==Mode::Fury)fury=std::max(0.f,fury-.75f*std::max(0,multiplier()/2));
        lastBeat=index;
    }
    // Returns a confirmed chain length for feedback; damage remains governed
    // by the existing weapon and enemy collision logic.
    int act(rhythm::Action action,bool onBeat){
        const bool defence=action==rhythm::Action::Block || action==rhythm::Action::Intercept;
        const bool strike=action==rhythm::Action::Slash || action==rhythm::Action::Stab || action==rhythm::Action::Shot || action==rhythm::Action::Counter || action==rhythm::Action::Riposte;
        if(mode==Mode::Fury){
            fury=std::clamp(fury+(onBeat?(defence?15.f:7.f):-8.f),0.f,400.f);
            if(phase==2 && multiplier()==16 && strike && onBeat && !slaughter){
                slaughter=true;furyChain=0;furyChainBeat=-1;
            }
            if(slaughter && strike && lastBeat!=furyChainBeat){
                furyChainBeat=lastBeat;
                if(!onBeat){slaughter=false;furyChain=0;}
                else if(++furyChain>=6){slaughter=false;furyChain=0;return 6;}
                else return furyChain;
            }
        }
        if(mode==Mode::Wallrun && strike && lastBeat!=wallChainBeat){
            wallChainBeat=lastBeat;
            if(!onBeat)wallChain=0;
            else if(++wallChain>=3){wallChain=0;return 3;}
            else return wallChain;
        }
        if(mode==Mode::Chain){
            if(defence)links=std::clamp(links+(onBeat?1:-1),0,6);
            else if(strike && onBeat && links>0){return ++chain;}
            else if(strike && !onBeat)chain=0;
        }
        if(mode==Mode::Corridor){
            if(defence){corridorPrimed=onBeat;combo=0;}
            else if(strike && corridorPrimed){
                if(!onBeat){corridorPrimed=false;combo=0;}
                else if(++combo>=2+std::clamp(phase,0,2)){corridorPrimed=false;return combo;}
            }
            return combo;
        }
        return 0;
    }
    float tickFocus(float dt,bool active,bool onBeat){
        if(mode==Mode::Default){worldRate=1;focus=false;return worldRate;}
        if(active)focus=true;
        else if(focus && onBeat)focus=false;
        const float floor=mode==Mode::Fury?.22f:mode==Mode::Wallrun?.20f:mode==Mode::Chain?.25f:.28f;
        const float desired=focus?floor:1.f;
        const float step=std::max(0.f,dt)*4.f;
        worldRate=desired<worldRate?std::max(desired,worldRate-step):std::min(desired,worldRate+step);
        return worldRate;
    }
};
}
