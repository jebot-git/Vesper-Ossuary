#pragma once
#include "avatar.hpp"
#include <limits>

namespace vesper::vr {
using hands::Pose;
using iron::Vec3;
using iron::WorldMesh;

struct RestModel {
    WorldMesh triangles;
    Vec3 center,half;
    float extent;
};

class ControlsArt {
    std::map<std::string,RestModel> models;
    template<class T> static T read(std::istream& in) {
        T value;
        in.read(reinterpret_cast<char*>(&value),sizeof(value));
        return value;
    }
public:
    explicit ControlsArt(const std::filesystem::path& root) {
        std::ifstream in(root/"player/controls-models.bin",std::ios::binary);
        in.exceptions(std::ios::badbit|std::ios::failbit);
        char tag[4]; in.read(tag,4);
        if (std::memcmp(tag,"VCR1",4)) throw std::runtime_error("Unsupported controls mesh archive");
        unsigned count=read<uint32_t>(in);
        if (count>1024) throw std::runtime_error("Invalid model count");
        while (count--) {
            std::string name(read<uint16_t>(in),'\0');
            in.read(name.data(),name.size());
            auto nv=read<uint32_t>(in), ni=read<uint32_t>(in);
            if (!nv || nv>65536 || !ni || ni%3 || ni>300000) throw std::runtime_error("Invalid controls mesh");
            WorldMesh vertices(nv);
            const bool enemy=name.rfind("assets/enemies/",0)==0;
            const bool moth=name=="assets/enemies/window_moth.glb";
            Vec3 lo{1e8f,1e8f,1e8f},hi{-1e8f,-1e8f,-1e8f};
            for (auto& v:vertices) {
                v.position={read<float>(in),read<float>(in),read<float>(in)};
                v.u=read<float>(in); v.v=read<float>(in);
                const std::array<uint8_t,3> tint{read<uint8_t>(in),read<uint8_t>(in),read<uint8_t>(in)};
                v.color={tint[0]/255.f,tint[1]/255.f,tint[2]/255.f};
                // Only choir_flesh has this cooked tint in the shared blood swatch.
                const int tile=int(v.u*4)+4*int(v.v*4);
                const bool flesh=tint==std::array<uint8_t,3>{130,39,42} && tile==5;
                v.textured=enemy && flesh?4:2;
                // Window Moth uses cloth exclusively on its hindwing sails, and
                // choir_flesh on the forewing lancets. The abdomen uses plain blood.
                if(moth && (tile==0 || flesh))v.textured=5;
                auto p=v.position;
                lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
                hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
            }
            auto& m=models[name];
            m.center=(hi+lo)*.5f;
            m.half=(hi-lo)*.5f;
            m.extent=std::max({hi.x-lo.x,hi.y-lo.y,hi.z-lo.z,.001f});
            m.triangles.reserve(ni);
            while(ni--) m.triangles.push_back(vertices.at(read<uint16_t>(in)));
        }
    }
    float footprint(const std::string& asset)const{const auto& half=models.at(asset).half;return std::hypot(half.x,half.z);}
    float height(const std::string& asset) const {return models.at(asset).half.y*2;}
    // Lay long gear across the floor, with its lowest bound touching the surface.
    // Item placement is the floor contact point; the pick target is the visible centre.
    Pose onGround(const std::string& asset,Vec3 ground,bool layFlat) const {
        const auto& model=models.at(asset);
        Pose pose{ground,layFlat?iron::angles(0,0,iron::pi/2):iron::Quaternion{}};
        pose.p.y+=layFlat?model.half.x:model.half.y;
        return pose;
    }
    Vec3 closestOnGround(const std::string& asset,Vec3 ground,bool layFlat,Vec3 hand) const {
        const auto pose=onGround(asset,ground,layFlat);
        const auto local=iron::rotate(hands::inverse(pose.q),hand-pose.p);
        const auto half=models.at(asset).half;
        return hands::apply(pose,{std::clamp(local.x,-half.x,half.x),
                                  std::clamp(local.y,-half.y,half.y),
                                  std::clamp(local.z,-half.z,half.z)});
    }
    void drawAtSize(WorldMesh& dst,const std::string& asset,Pose centered) const {
        draw(dst,asset,centered,models.at(asset).extent,true);
    }
    void draw(WorldMesh& dst,const std::string& asset,Pose pose,float scale=1,bool centered=false) const {
        const auto& model=models.at(asset);
        for (auto v:model.triangles) {
            v.position=hands::apply(pose,centered?(v.position-model.center)*(scale/model.extent):v.position*scale);
            dst.push_back(v);
        }
    }
};

inline void box(WorldMesh& batch,Pose frame,Vec3 center,Vec3 half,Vec3 color) {
    std::array<Vec3,8> corners;
    for (int i=0;i<8;++i)
        corners[i]=hands::apply(frame,center+Vec3{i&1?half.x:-half.x,i&2?half.y:-half.y,i&4?half.z:-half.z});
    constexpr int faces[][4]={{0,2,3,1},{4,5,7,6},{0,4,6,2},{1,3,7,5},{0,1,5,4},{2,6,7,3}};
    for (auto& f:faces) for (auto k:{0,1,2,0,2,3}) batch.push_back({corners[f[k]],color});
}
inline void rod(WorldMesh& batch,Vec3 a,Vec3 b,float half,Vec3 color) {
    box(batch,{(a+b)*.5f,hands::align({0,1,0},b-a)},{},{half,iron::length(b-a)*.5f,half},color);
}
} // namespace vesper::vr
