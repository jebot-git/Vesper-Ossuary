#pragma once
#include "avatar.hpp"
#include <limits>
#include <optional>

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
    struct Entry {
        std::streamoff offset;
        uint32_t vertices, indices;
        mutable std::optional<RestModel> loaded;
    };
    std::filesystem::path archive;
    bool hasMarkers;
    std::map<std::string,Entry> models;
    template<class T> static T read(std::istream& in) {
        T value;
        in.read(reinterpret_cast<char*>(&value),sizeof(value));
        return value;
    }
    const RestModel& model(const std::string& asset) const {
        const auto& entry=models.at(asset);
        if(entry.loaded)return *entry.loaded;
        std::ifstream in(archive,std::ios::binary);
        in.exceptions(std::ios::badbit|std::ios::failbit);
        in.seekg(entry.offset);
        WorldMesh vertices(entry.vertices);
        Vec3 lo{1e8f,1e8f,1e8f},hi{-1e8f,-1e8f,-1e8f};
        for(auto& v:vertices){
            v.position={read<float>(in),read<float>(in),read<float>(in)};
            v.u=read<float>(in); v.v=read<float>(in);
            const std::array<uint8_t,3> tint{read<uint8_t>(in),read<uint8_t>(in),read<uint8_t>(in)};
            v.color={tint[0]/255.f,tint[1]/255.f,tint[2]/255.f};
            if(hasMarkers){
                v.textured=read<uint8_t>(in);
            }else{
                // VCR1 had no authored marker. Reproduce its original prototype assignments.
                const int tile=int(v.u*4)+4*int(v.v*4);
                const bool flesh=tile==5 && tint==std::array<uint8_t,3>{130,39,42};
                v.textured=asset.starts_with("assets/enemies/") && flesh?4:2;
                if(asset=="assets/enemies/window_moth.glb" && (tile==0 || flesh))v.textured=5;
            }
            auto p=v.position;
            lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
            hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
        }
        RestModel mesh;
        mesh.center=(hi+lo)*.5f;
        mesh.half=(hi-lo)*.5f;
        mesh.extent=std::max({hi.x-lo.x,hi.y-lo.y,hi.z-lo.z,.001f});
        mesh.triangles.reserve(entry.indices);
        for(uint32_t i=0;i<entry.indices;++i)mesh.triangles.push_back(vertices.at(read<uint16_t>(in)));
        return entry.loaded.emplace(std::move(mesh));
    }
public:
    void useModel(const ControlsArt& source,const std::string& key){
        auto replacement=source.models.at(key);
        replacement.loaded=source.model(key);
        models.insert_or_assign(key,std::move(replacement));
    }
    bool hasModel(const std::string& asset) const { return models.contains(asset); }
    size_t cornerCount(const std::string& asset) const { return models.at(asset).indices; }
    bool sameModels(const ControlsArt& other) const {
        if (models.size()!=other.models.size()) return false;
        for (const auto& [key,_]:models) if (!other.models.contains(key)) return false;
        return true;
    }
    explicit ControlsArt(const std::filesystem::path& root):archive(root/"player/controls-models.bin") {
        std::ifstream in(archive,std::ios::binary);
        in.exceptions(std::ios::badbit|std::ios::failbit);
        char tag[4]; in.read(tag,4);
        hasMarkers=std::memcmp(tag,"VCR2",4)==0;
        if(!hasMarkers && std::memcmp(tag,"VCR1",4))throw std::runtime_error("Unsupported controls mesh archive");
        unsigned count=read<uint32_t>(in);
        if(count>1024)throw std::runtime_error("Invalid model count");
        const auto length=std::filesystem::file_size(archive);
        // Index once. Only expand the meshes used in this session to triangle lists.
        while(count--){
            std::string name(read<uint16_t>(in),'\0');
            in.read(name.data(),name.size());
            auto nv=read<uint32_t>(in),ni=read<uint32_t>(in);
            const std::streamoff offset=in.tellg();
            const auto end=offset+nv*(hasMarkers?24:23)+ni*2;
            if(!nv || nv>65536 || !ni || ni%3 || ni>300000 || uint64_t(end)>length)
                throw std::runtime_error("Invalid controls mesh");
            models.emplace(name,Entry{offset,nv,ni,{}});
            in.seekg(end);
        }
    }
    Vec3 centre(const std::string& asset)const{return model(asset).center;}
    float extent(const std::string& asset)const{return model(asset).extent;}
    float footprint(const std::string& asset)const{const auto& half=model(asset).half;return std::hypot(half.x,half.z);}
    float height(const std::string& asset) const {return model(asset).half.y*2;}
    // Lay long gear across the floor, with its lowest bound touching the surface.
    // Item placement is the floor contact point; the pick target is the visible centre.
    Pose onGround(const std::string& asset,Vec3 ground,bool layFlat) const {
        const auto& mesh=model(asset);
        Pose pose{ground,layFlat?iron::angles(0,0,iron::pi/2):iron::Quaternion{}};
        pose.p.y+=layFlat?mesh.half.x:mesh.half.y;
        return pose;
    }
    Vec3 closestOnGround(const std::string& asset,Vec3 ground,bool layFlat,Vec3 hand) const {
        const auto pose=onGround(asset,ground,layFlat);
        const auto local=iron::rotate(hands::inverse(pose.q),hand-pose.p);
        const auto half=model(asset).half;
        return hands::apply(pose,{std::clamp(local.x,-half.x,half.x),
                                  std::clamp(local.y,-half.y,half.y),
                                  std::clamp(local.z,-half.z,half.z)});
    }
    void drawSack(WorldMesh& dst,Pose pose,bool unfolded)const{
        const auto& mesh=model("player/trail-sack.glb");
        for(auto vertex:mesh.triangles){
            auto& p=vertex.position;
            // The survey and its paper edge share the front sheet above the straps.
            if(!unfolded && p.y>=.187f && p.z>=.005f && p.z<=.0171f){
                const float fold=std::max(0.f,p.y-.204f);
                p.y-=fold*.87f;
                p.z+=.012f*std::sin(fold*60.f);
            }
            p=hands::apply(pose,p);dst.push_back(vertex);
        }
    }
    void drawAtSize(WorldMesh& dst,const std::string& asset,Pose centered,int durability=100,Vec3 cylinderOffset={}) const {
        draw(dst,asset,centered,model(asset).extent,true,durability,cylinderOffset);
    }
    void draw(WorldMesh& dst,const std::string& asset,Pose pose,float scale=1,bool centered=false,int durability=100,Vec3 cylinderOffset={},bool preserveStopper=false) const {
        const auto& mesh=model(asset);
        for(size_t i=0;i<mesh.triangles.size();i+=3){
            float tint=1;
            if(durability<100){
                const auto centre=(mesh.triangles[i].position+mesh.triangles[i+1].position+mesh.triangles[i+2].position)*(1.f/3);
                tint=armourPanelTint(centre,durability);
                if(!tint)continue;
            }
            for(size_t j=i;j<i+3;++j){
                auto v=mesh.triangles[j];
                if(v.textured==8){v.position=v.position+cylinderOffset;v.textured=2;}
                if(v.textured==9 && !preserveStopper)v.textured=2;
                v.color=v.color*tint;
                v.position=hands::apply(pose,centered?(v.position-mesh.center)*(scale/mesh.extent):v.position*scale);
                dst.push_back(v);
            }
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
