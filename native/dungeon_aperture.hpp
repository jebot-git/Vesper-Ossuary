#pragma once
#include "dungeon_layout.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace vesper::vr {
// One display aperture shared by the two charts. Physical walking gates are
// unchanged. An unsafe search retains the common physical overlap and emits no jambs.
struct SharedAperture {
    std::array<float,2> edges;
    bool safeJambs,solidReturn;
    std::array<float,2> sourceDepth,receiverDepth;
    iron::Vec3 sourceCenter,receiverCenter;
    float halfWidth;
};
inline float aperturePathClearance(const dungeon::DungeonRoom& room,iron::Vec3 point){
    float best=1e8f;point.y=0;
    for(const auto* path:{&room.path,&room.branchPath,&room.crossroadPath})
        for(size_t i=1;i<path->size();++i){
            auto a=(*path)[i-1],b=(*path)[i];a.y=b.y=0;
            const auto delta=b-a;const float square=iron::dot(delta,delta);
            if(square>1e-8f){
                const float t=std::clamp(iron::dot(point-a,delta)/square,0.f,1.f);
                best=std::min(best,iron::length(point-(a+delta*t)));
            }
        }
    return best;
}
inline SharedAperture sharedAperture(const dungeon::DungeonRoom& source,const dungeon::Gate& gate,
                                     iron::Vec3 outward,const dungeon::DungeonRoom& receiver,
                                     const dungeon::Gate& landing,iron::Vec3 inward){
    const iron::Vec3 across{outward.z,0,-outward.x},right{inward.z,0,-inward.x};
    const float wide=std::max(gate.halfWidth,landing.halfWidth);
    const float overlap=std::min(gate.halfWidth,landing.halfWidth);
    auto clearHalf=[&](int side,float edge,bool fromSource,float extent){
        const float sign=side?1.f:-1.f;
        for(int x=0;x<=6;++x)for(int z=0;z<=6;++z){
            const float distance=edge+.43f*x/6.f,depth=extent*z/6.f;
            const auto p=gate.center+across*(sign*distance)-outward*depth;
            const auto q=landing.center+right*(sign*distance)+inward*depth;
            if(fromSource){
                if(aperturePathClearance(source,p)<.48f || source.walkable(p))return false;
            }else if(aperturePathClearance(receiver,q)<.48f || receiver.walkable(q))return false;
        }
        return true;
    };
    // First fit a compact centered opening. A return may lie entirely in
    // either chart when a neighbouring path approaches the other half.
    float edge=wide+.05f;
    for(;edge<wide+.36f;edge+=.05f){
        std::array<float,2> sourceDepth{},receiverDepth{};
        for(int side=0;side<2;++side){
            if(clearHalf(side,edge,true,.20f))sourceDepth[side]=.20f;
            if(clearHalf(side,edge,false,.20f))receiverDepth[side]=.20f;
        }
        if((sourceDepth[0]>0 || receiverDepth[0]>0) && (sourceDepth[1]>0 || receiverDepth[1]>0))
            return {{edge,edge},true,true,sourceDepth,receiverDepth,gate.center,landing.center,edge};
    }
    // Preserve the proven route-safe aperture and light jambs where broad
    // walkable side floors leave no room for solid returns.
    std::array<float,2> edges{};
    bool safe=true;
    for(int i=0;i<2;++i){
        const float sign=i?1.f:-1.f;
        float e=wide+.05f;
        for(;e<wide+1.5f;e+=.05f){
            const auto p=gate.center+across*(sign*e),q=landing.center+right*(sign*e);
            if(aperturePathClearance(source,p)>=.46f && aperturePathClearance(receiver,q)>=.46f)break;
        }
        if(e>=wide+1.5f)safe=false;
        edges[i]=e;
    }
    if(!safe)edges={overlap,overlap};
    const float half=(edges[0]+edges[1])*.5f,offset=(edges[1]-edges[0])*.5f;
    return {edges,safe,false,{0,0},{0,0},gate.center+across*offset,landing.center+right*offset,half};
}
}
