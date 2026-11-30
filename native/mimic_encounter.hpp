#pragma once
#include <cstdint>
#include <map>
#include <set>

namespace vesper::vr {
// Stable independent draws for primary and secondary unopened chests.
inline bool mimicRoll(uint32_t seed,int room,bool second){
    uint32_t x=seed ^ (uint32_t(room)*0x9e3779b9u) ^ (second?0xb5297a4du:0x68e31da4u);
    x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;x^=x>>16;
    return x%8u==0;
}
struct MimicState {
    // Keys are room*2 + chest slot; active is transient and re-established on entry.
    std::set<int> awakened,defeated,witchlightHit;
    bool revealed[2]{false,false};
    std::map<int,int> health; // -1 means witchlight damage has not yet been applied.
    int active=-1;
    static int key(int room,bool second){return room*2+int(second);}
    static int room(int key){return key/2;}
    static bool second(int key){return key%2!=0;}
};
}
