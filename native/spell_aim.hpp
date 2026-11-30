#pragma once
#include "controls_art.hpp"

namespace vesper::vr {
// First intersection of a unit casting ray with an opaque triangle or target.
inline float spellRayLimit(const WorldMesh& shell,Vec3 origin,Vec3 dir,float limit){
    for(size_t i=0;i+2<shell.size();i+=3){
        const auto a=shell[i].position;
        const auto ab=shell[i+1].position-a,ac=shell[i+2].position-a;
        const auto h=iron::cross(dir,ac);
        const float det=iron::dot(ab,h);
        if(std::abs(det)<1e-8f)continue;
        const auto s=origin-a;
        const float u=iron::dot(s,h)/det;
        if(u<0 || u>1)continue;
        const auto q=iron::cross(s,ab);
        const float v=iron::dot(dir,q)/det;
        if(v<0 || u+v>1)continue;
        const float t=iron::dot(ac,q)/det;
        if(t>=0 && t<limit)limit=t;
    }
    return limit;
}
inline std::optional<float> spellRaySphere(Vec3 origin,Vec3 dir,Vec3 center,float radius,float reach){
    const Vec3 delta=center-origin;
    const float proj=iron::dot(dir,delta);
    const float chord=radius*radius-(iron::dot(delta,delta)-proj*proj);
    if(chord<0)return {};
    const float half=std::sqrt(chord);
    if(proj+half<0)return {};
    const float entry=std::max(0.f,proj-half);
    if(entry>reach)return {};
    return entry;
}
}
