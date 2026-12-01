#include "rhythm_game.hpp"
#include "rhythm_group.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace vesper::vr::rhythm;
void require(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
int main() try {
    Score s("/nonexistent-vesper-rhythm-fixture");
    s.tracks={{"audio/rhythm/a.wav","A",2.,{.2,.7,1.4},{0.,1.}},
              {"audio/rhythm/b.wav","B",2.,{.05,.55,1.3},{0.}}};
    Conductor c(s,71);
    require(note(71,0,Kit::Empty).action==Action::Rest,"empty kit issued a note");
    for(auto kit:{Kit::Blade,Kit::Gun,Kit::Mixed})for(int b=0;b<32;++b){
        const auto n=note(71,b,kit);require((n.action==Action::Rest)==bool(b%2),"kit phrase/rest schedule");
        require(n.beat==b && n.direction>=0 && n.direction<8,"invalid phrase data");
        if(!(b%2) && kit==Kit::Blade)require(n.action==Action::Block || n.action==Action::Slash || n.action==Action::Stab || n.action==Action::Counter,"blade kit requested gun action");
        if(!(b%2) && kit==Kit::Gun)require(n.action==Action::Shot || n.action==Action::Intercept || n.action==Action::Riposte,"gun kit requested blade action");
    }
    for (auto kit : {Kit::Blade,Kit::Gun,Kit::Mixed,Kit::HeavyBlade,Kit::HeavyGun})
        for (unsigned tier=0;tier<3;++tier) for (int b=0;b<64;++b) {
            const auto n=note(71,b,kit,tier);
            require(n.beat==b && n.direction>=0 && n.direction<8,"invalid tier note");
            if(b%2) require(n.action==Action::Rest,"missing recovery beat");
            if(n.action==Action::Block || n.action==Action::Intercept) {
                const auto next=note(71,b+2,kit,tier);
                require(next.action==(n.action==Action::Block?Action::Counter:Action::Riposte),"defence missing reply");
                require(next.zone==n.zone,"defence and reply target differ");
            }
        }
    int flanks[2]={};
    Performance active{.9f,.9f,0,false,false};
    for(int b=0;b<128;++b) for(auto kit:{Kit::Blade,Kit::Gun,Kit::Mixed,Kit::HeavyBlade,Kit::HeavyGun}) {
        active.phrase=b/16;const auto n=note(71,b,kit);const auto lane=flankLane(active,n);
        require(lane>=-1 && lane<=1,"invalid flank lane");
        if(lane>=0) {
            ++flanks[lane];
            require(n.action==Action::Slash || n.action==Action::Stab || n.action==Action::Shot,"flank replaced defence or recovery");
            auto quiet=active;quiet.rest=true;require(flankLane(quiet,n)<0,"flank played during rest");
        }
    }
    require(flanks[0]>0 && flanks[1]>0,"both flank lanes must be exercised");
    const auto start=c.position();c.tick(0,1);require(c.position()==start && !c.engaged(),"paused clock moved");
    for(int i=0;i<100;++i)c.tick(.01,.004);
    require(c.engaged() && c.rate()>.78 && c.gain()>.14,"forward travel did not engage phrase");
    const auto saved=c.checkpoint();Conductor restored(s);restored.restore(saved);
    require(restored.trackIndex()==c.trackIndex() && std::abs(restored.position()-c.position())<1e-9 && restored.beatIndex()==c.beatIndex(),"soundtrack checkpoint changed position");
    for(int i=0;i<250;++i)c.tick(.01,0);
    require(!c.engaged() && c.gain()<.2,"standing still did not fade phrase");
    c.reset();for(int i=0;i<500 && c.position()<1.98;++i)c.tick(.01,.004);
    require(c.position()>=1.98,"failed to reach track seam");
    require(c.untilBeat()<.1 && c.distanceToBeat()<.1 && c.onBeat(),"next-track beat missed before seam");
    const auto upcoming=c.challenge(71,4,Kit::Mixed);
    const auto before=c.beatIndex();for(int i=0;i<100 && c.trackIndex()==0;++i)c.tick(.01,.004);
    require(c.trackIndex()==1 && c.beatIndex()>=before,"track transition lost beat order");
    const auto after=c.challenge(71,4,Kit::Mixed);
    require(upcoming.action==after.action && upcoming.zone==after.zone && upcoming.direction==after.direction && upcoming.beat==after.beat,"upcoming chart note changed across track seam");
    require(c.period()>.49 && c.period()<.51,"nonuniform local interval wrong");
    std::cout<<"rhythm kit, movement, pause, saved transport and track seam passed\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
