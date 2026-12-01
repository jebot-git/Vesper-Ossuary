#pragma once
#include "simulation.hpp"
#include "xr_hands.hpp"
#include <algorithm>
#include <cmath>

namespace vesper::vr::retroflip {
// Authored 384x64 strips occupy rows of the 512x256 nearest RGBA atlas.
enum class Kind { Hit, Ichor, Smoke, Rune };
inline void draw(iron::WorldMesh& mesh,hands::Pose head,iron::Vec3 center,
                 float diameter,float age,Kind kind){
    if(!std::isfinite(age) || !std::isfinite(diameter) || age<0 || diameter<=0)return;
    const int row=static_cast<int>(kind);
    if(row<0 || row>3)return;
    constexpr float fps[]={18.f,16.f,12.f,12.f};
    const int frame=std::min(5,int(age*fps[row]));
    auto normal=head.p-center;
    if(iron::length(normal)<.0001f)normal=iron::rotate(head.q,{0,0,1});
    normal=iron::unit(normal,{0,0,1});
    auto right=iron::cross({0,1,0},normal);
    if(iron::length(right)<.001f)right=iron::cross({0,0,1},normal);
    right=iron::unit(right,{1,0,0});
    const auto up=iron::cross(normal,right);
    const float left=(frame*64.f+.5f)/512.f,rightUV=((frame+1)*64.f-.5f)/512.f;
    const float top=(row*64.f+.5f)/256.f,bottom=((row+1)*64.f-.5f)/256.f;
    for(int corner:{0,1,2,0,2,3}){
        const bool east=corner==1 || corner==2,north=corner>=2;
        const auto point=center+(right*(east?.5f:-.5f)+up*(north?.5f:-.5f))*diameter;
        mesh.push_back({point,{1,1,1},east?rightUV:left,north?top:bottom});
    }
}
}
