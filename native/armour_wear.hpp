// Wear is anchored to the rest mesh. A torn patch stays in place as the wrist turns,
// as individual fingers lose tracking, or as the garment moves onto the doll.
#pragma once
#include "vector.hpp"
#include <cmath>
#include <cstdint>

namespace vesper {
inline float armourPanelTint(iron::Vec3 centre,int durability){
    if(durability>=100)return 1.f;
    const auto cell=[](float metres){return uint32_t(int32_t(std::floor(metres*11.f)));};
    uint32_t hash=cell(centre.x)*0x9e3779b1u ^ cell(centre.y)*0x85ebca6bu ^ cell(centre.z)*0xc2b2ae35u;
    hash^=hash>>16;hash*=0x7feb352du;hash^=hash>>15;
    const float strength=float(hash&0xffff)/65536.f;
    const float wear=(100-durability)*.01f;
    if(strength<wear*.64f)return 0;
    return strength<wear*.82f ? 1.f-.64f*wear : 1.f-.27f*wear;
}
}
