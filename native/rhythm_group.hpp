// Assign one foreground gesture to one resident on a scored landing.
#pragma once
#include "rhythm_game.hpp"

namespace vesper::vr::rhythm {
inline int flankLane(const Performance& music,const Note& solo){
    if(solo.beat<0 || solo.beat%2 || music.rest)return -1;
    if(solo.action!=Action::Slash && solo.action!=Action::Stab && solo.action!=Action::Shot)return -1;
    // Limit exchanges to one in each four-beat measure. Leave quiet
    // phrases, defensive exchanges and the heavy kit's regrip slots clear.
    const int pickup=(solo.beat/16)%2?0:2;
    if(solo.beat%4!=pickup || music.energy+.55f*music.accent<.77f)return -1;
    return int((solo.beat/4+music.phrase/2)%2);
}
}
