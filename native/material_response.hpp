#pragma once
#include "dungeon_light.hpp"
#include <array>

namespace vesper::vr {
// A room-anchored six-direction light probe. This records fixture and ambient
// light, not a captured image of geometry, and excludes tracked hand lamps.
inline std::array<iron::Vec3,6> roomReflectionProbe(const DungeonLighting& lights,iron::Vec3 anchor){
    constexpr std::array<iron::Vec3,6> axes{{{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}}};
    std::array<iron::Vec3,6> result;
    for(size_t face=0;face<axes.size();++face){
        result[face]=lights.ambient;
        for(unsigned i=0;i<lights.count;++i){
            const auto& light=lights.points[i];
            if(light.handKind>=0)continue;
            const auto toward=iron::unit(light.position-anchor,{0,1,0});
            const float facing=std::max(0.f,iron::dot(toward,axes[face]));
            result[face]=result[face]+light.color*(lightWeight(light,anchor)*facing);
        }
    }
    return result;
}
inline constexpr const char* materialResponseGLSL=R"GLSL(
uniform vec3 reflectionProbe[6];
vec3 probeReflection(vec3 reflected,float roughness){
    vec3 w=reflected*reflected;
    vec3 x=reflected.x>=0.?reflectionProbe[0]:reflectionProbe[1];
    vec3 y=reflected.y>=0.?reflectionProbe[2]:reflectionProbe[3];
    vec3 z=reflected.z>=0.?reflectionProbe[4]:reflectionProbe[5];
    vec3 directional=x*w.x+y*w.y+z*w.z;
    vec3 diffuse=(reflectionProbe[0]+reflectionProbe[1]+reflectionProbe[2]+
                  reflectionProbe[3]+reflectionProbe[4]+reflectionProbe[5])/6.;
    return mix(directional,diffuse,roughness*roughness);
}
)GLSL";
}
