// The engine streams unindexed, posed triangles. Share corner normals across
// shallow bends on a moving mesh and preserve creases on tools and armour.
#pragma once
#include "controls_art.hpp"
#include <bit>
#include <span>

namespace vesper::vr {
class GouraudNormals {
    struct Group {
        size_t first;
        Vec3 plane, sum;
    };
    std::vector<int> table;
    std::vector<Group> groups;
    std::vector<size_t> cornerGroup;
    std::vector<Vec3> normals;

    static uint32_t hash(Vec3 p) {
        uint32_t h=2166136261u;
        for(float v:{p.x,p.y,p.z})h=(h^std::bit_cast<uint32_t>(v==0.f?0.f:v))*16777619u;
        return h^(h>>16);
    }
public:
    const std::vector<Vec3>& build(std::span<const iron::WorldVertex> mesh,bool smooth) {
        normals.resize(mesh.size());
        if(smooth){
            table.assign(std::bit_ceil(std::max(size_t(2),mesh.size()*2)),-1);
            groups.clear();
            cornerGroup.resize(mesh.size());
        }
        for(size_t i=0;i+2<mesh.size();i+=3){
            auto a=mesh[i].position,b=mesh[i+1].position,c=mesh[i+2].position;
            auto area=iron::cross(b-a,c-a);
            const float squared=iron::dot(area,area);
            const auto plane=squared>1.e-18f?area*(1.f/std::sqrt(squared)):Vec3{0,1,0};
            for(size_t j=i;j<i+3;++j){
                if(!smooth){normals[j]=plane;continue;}
                const auto p=mesh[j].position;
                size_t slot=hash(p)&(table.size()-1);
                while(table[slot]>=0){
                    const auto& group=groups[table[slot]];
                    const auto& first=mesh[group.first];
                    if(first.position.x==p.x && first.position.y==p.y && first.position.z==p.z &&
                       first.textured==mesh[j].textured && iron::dot(plane,group.plane)>.75f)break;
                    slot=(slot+1)&(table.size()-1);
                }
                if(table[slot]<0){
                    table[slot]=static_cast<int>(groups.size());
                    groups.push_back({j,plane,{}});
                }
                const size_t g=table[slot];
                groups[g].sum=groups[g].sum+plane;
                cornerGroup[j]=g;
            }
        }
        if(smooth)
            for(size_t i=0;i<cornerGroup.size();++i)normals[i]=groups[cornerGroup[i]].sum;
        return normals;
    }
};
}
