#pragma once
#include "vector.hpp"
#include <cmath>

namespace vesper::vr::pistol {
// Slot ids identify physical chambers; index is the chamber at the barrel.
inline int headSlot(int index,bool headAhead,int capacity){
    return (index+(headAhead?1:0))%capacity;
}
inline int loadSlot(int index,bool headAhead,int rounds,int capacity){
    return (headSlot(index,headAhead,capacity)+rounds)%capacity;
}
inline float slotAngle(float visibleIndex,int slot,int capacity){
    return capacity>1?2*iron::pi*(visibleIndex-slot)/capacity:0.f;
}
inline iron::Vec3 rearOffset(float visibleIndex,int slot,int capacity,float radius){
    if(capacity<=1 || radius<=0.f)return {0,0,.002f};
    const auto angle=slotAngle(visibleIndex,slot,capacity);
    return {radius*std::sin(angle),radius*std::cos(angle),.002f};
}
}
