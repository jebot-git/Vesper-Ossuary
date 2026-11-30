// Ward ammunition is interchangeable across ranged relics. A plain round
// inherits the weapon's authored element and power.
#pragma once
#include "champion.hpp"
#include "vector.hpp"
#include <array>
#include <optional>
#include <string_view>

namespace vesper {
enum class Ammo { Plain, Heavy, Cinder, Bile, Aether };
struct LoadType {
    const char* name;
    const char* casket;
    const char* roundAsset;
    const char* label;
    const char* element;
    iron::Vec3 colour;
};
inline constexpr std::array<LoadType,5> loads{{
    {"plain","plain_cartridges","player/round-plain.glb","Ball cartridge casket",nullptr,{.83f,.70f,.41f}},
    {"heavy","heavy_cartridges","player/round-heavy.glb","Heavy cartridge casket",nullptr,{.64f,.73f,.90f}},
    {"cinder","cinder_cartridges","player/round-cinder.glb","Cinder cartridge casket","fire",{1.f,.34f,.085f}},
    {"bile","bile_cartridges","player/round-bile.glb","Bile cartridge casket","poison",{.53f,.90f,.18f}},
    {"aether","aether_cartridges","player/round-aether.glb","Aether cartridge casket","magic",{.74f,.40f,1.f}}
}};
inline const LoadType& loadType(Ammo type){return loads.at(size_t(type));}
inline std::optional<Ammo> boxLoad(std::string_view key){
    for(size_t i=0;i<loads.size();++i)if(key==loads[i].casket)return Ammo(i);
    return {};
}
inline Ammo readLoad(std::string_view name){
    for(size_t i=0;i<loads.size();++i)if(name==loads[i].name)return Ammo(i);
    throw std::invalid_argument("Unknown cartridge type");
}
}
