// Repair a retracing aisle while retaining both physical doorway directions.
#pragma once
#include "xr_hands.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

namespace vesper::dungeon::routing {
using iron::Vec3;
using Path=std::vector<Vec3>;

inline bool touches(Vec3 a,Vec3 b,Vec3 c,Vec3 d){
    constexpr float eps=.00001f;
    auto cross=[](Vec3 u,Vec3 v){return u.x*v.z-u.z*v.x;};
    if(std::max(a.x,b.x)+eps<std::min(c.x,d.x) || std::max(c.x,d.x)+eps<std::min(a.x,b.x) ||
       std::max(a.z,b.z)+eps<std::min(c.z,d.z) || std::max(c.z,d.z)+eps<std::min(a.z,b.z))return false;
    auto opposite=[&](float x,float y){return (x<=eps && y>=-eps)||(x>=-eps && y<=eps);};
    return opposite(cross(b-a,c-a),cross(b-a,d-a)) && opposite(cross(d-c,a-c),cross(d-c,b-c));
}

inline bool simple(const Path& p){
    for(size_t i=1;i<p.size();++i){
        auto leg=p[i]-p[i-1];
        if(iron::length(leg)<.0001f)return false;
        if(i>1 && iron::dot(iron::unit(leg),iron::unit(p[i-1]-p[i-2]))<-.9659f)return false;
        for(size_t j=1;j+1<i;++j)
            if(touches(p[j-1],p[j],p[i-1],p[i]))return false;
    }
    return true;
}

struct Aperture {Vec3 center,side;};

inline bool clearsDoors(const Path& path,const std::vector<Aperture>& doors,float radius){
    for(auto door:doors){
        const auto half=door.side*radius;
        for(size_t i=1;i<path.size();++i){
            if(i==1 && iron::length(path.front()-door.center)<.0001f)continue;
            if(i+1==path.size() && iron::length(path.back()-door.center)<.0001f)continue;
            if(touches(path[i-1],path[i],door.center-half,door.center+half))return false;
        }
    }
    return true;
}

inline bool repair(Path& path,float bx,float bz,const std::vector<Aperture>& doors={},float radius=0){
    if(path.size()<2 || (simple(path) && clearsDoors(path,doors,radius)))return true;
    const auto start=path.front(),end=path.back();
    const auto depart=iron::unit(path[1]-start),approach=iron::unit(end-path[path.size()-2]);
    const float span=iron::length(end-start);
    // Leave generous leads where space permits. A short connector is needed
    // when adjacent mouths share the same wall panel.
    const float lead=std::min({.20f,span*.22f,iron::length(path[1]-start),
                               iron::length(end-path[path.size()-2])});
    if(lead<.001f)return false;
    Path best;
    float cost=std::numeric_limits<float>::infinity();
    for(float scale:{1.f,.45f,.18f}){
        const auto a=start+depart*(lead*scale),b=end-approach*(lead*scale);
        auto consider=[&](std::initializer_list<Vec3> stations){
            Path trial{start,a};
            for(auto p:stations)if(iron::length(p-trial.back())>.0001f)trial.push_back(p);
            if(iron::length(b-trial.back())>.0001f)trial.push_back(b);
            trial.push_back(end);
            if(!simple(trial) || !clearsDoors(trial,doors,radius))return;
            float score=0;
            for(size_t i=1;i<trial.size();++i){
                const auto d=trial[i]-trial[i-1];score+=iron::length(d);
                if(i>1)score+=.25f*(1-iron::dot(iron::unit(d),iron::unit(trial[i-1]-trial[i-2])));
            }
            if(score<cost){cost=score;best=std::move(trial);}
        };
        consider({{a.x,0,b.z}});consider({{b.x,0,a.z}});
        // Connect through one or two clear lanes. The boundary lanes can
        // route around the outside of either fixed doorway approach.
        const std::array<float,5> xs{-bx,-bx*.5f,0,bx*.5f,bx},zs{-bz,-bz*.5f,0,bz*.5f,bz};
        for(float x:xs)consider({{x,0,a.z},{x,0,b.z}});
        for(float z:zs)consider({{a.x,0,z},{b.x,0,z}});
        for(float x:xs)for(float z:zs){
            consider({{x,0,a.z},{x,0,z},{b.x,0,z}});
            consider({{a.x,0,z},{x,0,z},{x,0,b.z}});
        }
        if(!best.empty()){path=std::move(best);return true;}
    }
    return false;
}
}
