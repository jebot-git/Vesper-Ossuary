#pragma once
#include "controls_art.hpp"
#include <limits>

namespace vesper::vr::rhythm {
// Choose a point on the actual posed skin, not an invented bone socket.
// Normalized positions are deliberately approximate for nonhumanoid bodies.
inline Vec3 surfaceTarget(const WorldMesh& mesh,Vec3 origin,Vec3 viewer,int zone){
    if(mesh.empty())return origin;
    Vec3 low=mesh.front().position,high=low;
    for(const auto& v:mesh){
        const auto p=v.position;
        low.x=std::min(low.x,p.x);low.y=std::min(low.y,p.y);low.z=std::min(low.z,p.z);
        high.x=std::max(high.x,p.x);high.y=std::max(high.y,p.y);high.z=std::max(high.z,p.z);
    }
    Vec3 center=(low+high)*.5f;
    auto toward=viewer-center;toward.y=0;
    toward=iron::unit(toward,{0,0,1});
    const Vec3 right{toward.z,0,-toward.x};
    const float width=std::max(.08f,std::max(high.x-low.x,high.z-low.z));
    const float height=std::max(.08f,high.y-low.y);
    const float side=zone==2?-.27f:zone==3?.27f:0.f;
    const float elevation=zone==0?.80f:zone==1?.55f:.57f;
    Vec3 desired=center+right*(side*width);
    desired.y=low.y+height*elevation;
    float best=std::numeric_limits<float>::infinity();Vec3 result=center;
    for(const auto& v:mesh){
        const auto delta=v.position-desired;
        const float lateral=iron::dot(delta,right),vertical=delta.y;
        // Prefer viewer-facing surface while keeping the requested body region.
        const float depth=iron::dot(v.position-center,toward);
        const float score=lateral*lateral+vertical*vertical-.04f*depth;
        if(score<best){best=score;result=v.position;}
    }
    return result;
}
}
