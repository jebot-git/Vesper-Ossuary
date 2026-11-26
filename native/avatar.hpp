#pragma once
#include "encounter.hpp"
#include "xr_hands.hpp"
#include "simulation.hpp"
#include <bit>
#include <cstring>

namespace vesper {

// Offline cooker resolves glTF accessors. Keep import libraries out of the frame loop.
class Avatar {
    struct PackedVertex {
        float p[3],tint[3],uv[2];
        uint8_t joint[4];
        float weight[4];
    };
    static_assert(sizeof(PackedVertex)==52);
    struct Surface {
        std::vector<hands::Binding> bones;
        std::vector<PackedVertex> vertices;
        std::vector<uint32_t> indices;
        std::vector<iron::Vec3> positions;
        std::vector<uint8_t> visible;
    };
    hands::Skeleton rig;
    std::map<std::string,Surface> skins;
    std::array<hands::ArmPose,2> solved{};
    iron::WorldMesh posed;
    size_t bareCount=0;

    static uint32_t count(std::istream& in,uint32_t limit) {
        uint32_t value=0;
        in.read(reinterpret_cast<char*>(&value),4);
        if (!value || value>limit) throw std::runtime_error("Invalid arm skin record size");
        return value;
    }
    static std::string name(std::istream& in) {
        uint16_t size=0;
        in.read(reinterpret_cast<char*>(&size),2);
        if (!size || size>1024) throw std::runtime_error("Invalid arm skin name");
        std::string text(size,'\0');
        in.read(text.data(),size);
        return text;
    }

    void append(Surface& skin,hands::Pose torso) {
        for (size_t i=0;i<skin.vertices.size();++i) {
            const auto& v=skin.vertices[i];
            iron::Vec3 p{};
            bool visible=true;
            for (int j=0;j<4;++j) {
                if (v.weight[j]==0) continue;
                auto point=hands::skinPoint(rig,solved,torso,skin.bones[v.joint[j]],{v.p[0],v.p[1],v.p[2]});
                if (!point) {visible=false; break;}
                p=p+*point*v.weight[j];
            }
            skin.positions[i]=p;
            skin.visible[i]=visible;
        }
        for (size_t i=0;i<skin.indices.size();i+=3) {
            if (!(skin.visible[skin.indices[i]] && skin.visible[skin.indices[i+1]] && skin.visible[skin.indices[i+2]])) continue;
            for (int corner=0;corner<3;++corner) {
                const auto index=skin.indices[i+corner];
                const auto& v=skin.vertices[index];
                posed.push_back({skin.positions[index],{v.tint[0],v.tint[1],v.tint[2]},v.uv[0],v.uv[1],2.f});
            }
        }
    }
public:
    explicit Avatar(const std::filesystem::path& root):rig((root/"player/rig.json").string()) {
        static_assert(std::endian::native==std::endian::little);
        std::ifstream in(root/"player/arm-skins.bin",std::ios::binary);
        in.exceptions(std::ios::failbit|std::ios::badbit);
        char magic[4];
        in.read(magic,4);
        if (std::memcmp(magic,"VSK1",4)) throw std::runtime_error("Unknown arm skin format");
        const auto meshes=count(in,1024);
        for (unsigned i=0;i<meshes;++i) {
            const auto path=name(in);
            Surface skin;
            auto nb=count(in,255),nv=count(in,100000),ni=count(in,300000);
            if (ni%3) throw std::runtime_error("Incomplete triangles in "+path);
            for (unsigned b=0;b<nb;++b) skin.bones.push_back(hands::bind(rig,name(in)));
            skin.vertices.resize(nv);
            skin.indices.resize(ni);
            skin.positions.resize(nv);
            skin.visible.resize(nv);
            in.read(reinterpret_cast<char*>(skin.vertices.data()),nv*sizeof(PackedVertex));
            in.read(reinterpret_cast<char*>(skin.indices.data()),ni*sizeof(uint32_t));
            for (const auto& v:skin.vertices) for (auto j:v.joint)
                if (j>=nb) throw std::runtime_error("Invalid arm joint in "+path);
            for (auto j:skin.indices) if (j>=nv) throw std::runtime_error("Invalid arm index in "+path);
            if (!skins.emplace(path,std::move(skin)).second) throw std::runtime_error("Duplicate arm skin "+path);
        }
    }
    const hands::Skeleton& skeleton() const {return rig;}
    size_t bareVertexCount() const {return bareCount;}
    const iron::WorldMesh& mesh() const {return posed;}
    const std::array<hands::ArmPose,2>& poses() const {return solved;}
    // Update once at the predicted display time and draw the resulting shared pose in both eyes.
    void update(const Adventurer& player,const std::array<hands::Input,2>& input,iron::Vec3 eye,float torsoYaw) {
        for (size_t i=0;i<2;++i)
            solved[i]=hands::solve(rig,static_cast<hands::Side>(i),input[i],eye,torsoYaw);
        const hands::Pose torso{eye-iron::Vec3{0,rig.eyeHeight,0},iron::angles(torsoYaw)};
        posed.clear();
        append(skins.at("player/arms.glb"),torso);
        bareCount=posed.size();
        const auto layer=player.armourMesh(BodyPart::Arms);
        if (!layer.empty()) append(skins.at(layer),torso);
    }
};
} // namespace vesper
