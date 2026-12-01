#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace vesper::vr::nocte {
// Slot 0 is the lead, 1 and 2 are the side residents. Store slots only while
// the same encounter owns the phrase; never retain an Encounter pointer.
struct ChainPhrase {
    int room=-1,hand=0,length=0,steps=0,tagCount=0;
    int64_t start=-1;
    std::array<int,3> tags{};
    float rate=1,lag=0;
    bool aiming()const{return length && !steps;}
    bool active()const{return length!=0;}
    void tag(int slot){
        if(!aiming() || slot<0 || slot>2 || tagCount==3)return;
        if(std::find(tags.begin(),tags.begin()+tagCount,slot)==tags.begin()+tagCount)tags[tagCount++]=slot;
    }
    void begin(int key,int controller,int count,int64_t beat,int slot){
        *this={};room=key;hand=controller;length=count;start=beat;tag(slot);
    }
    static int threshold(int phase){return phase==2?6:phase==1?4:3;}
    // One beat for ray-tagging. The soundtrack runs continuously. Restore the
    // simulated time owed by the aim beat across the subsequent striking beats.
    void advanceRate(float dt,float phase,float untilLastBeat){
        if(phase<1.f){
            const auto ease=[](float x){x=std::clamp(x,0.f,1.f);return x*x*(3.f-2.f*x);};
            rate=phase<.2f ? 1.f-.75f*ease(phase/.2f)
                : .25f+.75f*ease((phase-.7f)/.3f);
            lag+=dt*(1.f-rate);
        }else{
            rate=1.f+lag/std::max(dt,std::max(.001f,untilLastBeat));
            lag=std::max(0.f,lag-dt*(rate-1));
        }
    }
};
}
