#pragma once
#include "controls_art.hpp"
#include <algorithm>
#include <cmath>
#include <type_traits>

namespace vesper::vr {

class DungeonMotion {
    // Three rows of the affine bind-to-animated-model transform, row major.
    struct Transform {
        std::array<float,12> m;
        Vec3 point(Vec3 p) const {
            return {m[0]*p.x+m[1]*p.y+m[2]*p.z+m[3],
                    m[4]*p.x+m[5]*p.y+m[6]*p.z+m[7],
                    m[8]*p.x+m[9]*p.y+m[10]*p.z+m[11]};
        }
    };
    struct Clip {
        unsigned frames;
        std::vector<Transform> bones;
    };
    struct Actor {
        unsigned joints;
        std::vector<uint8_t> jointAtCorner;
        std::array<Clip,2> clips;
    };
    std::map<std::string,Actor> actors;
    template<class T> static T read(std::istream& in) {
        T value;
        in.read(reinterpret_cast<char*>(&value),sizeof value);
        return value;
    }
    static Transform interpolate(const Transform& a,const Transform& b,float t) {
        Transform result;
        for(size_t i=0;i<result.m.size();++i) result.m[i]=a.m[i]+t*(b.m[i]-a.m[i]);
        return result;
    }
    struct Sample {
        const Transform *a,*b;
        float alpha;
    };
    static Sample sample(const Clip& clip,unsigned joints,double seconds) {
        const auto period=(clip.frames-1)/30.;
        const double cursor=std::fmod(seconds,period)*30.;
        const auto first=std::min(clip.frames-2,static_cast<unsigned>(cursor));
        auto base=clip.bones.data()+first*joints;
        return {base,base+joints,static_cast<float>(cursor-first)};
    }
public:
    explicit DungeonMotion(const std::filesystem::path& root) {
        static_assert(sizeof(Transform)==12*sizeof(float) && std::is_trivially_copyable_v<Transform>);
        std::ifstream in(root/"dungeon/denizen-motion.bin",std::ios::binary);
        in.exceptions(std::ios::badbit|std::ios::failbit);
        char tag[4];in.read(tag,4);
        if(std::memcmp(tag,"VDM1",4))throw std::runtime_error("Unknown dungeon motion archive");
        const auto count=read<uint32_t>(in);
        if(!count || count>128)throw std::runtime_error("Invalid dungeon actor count");
        for(unsigned i=0;i<count;++i) {
            std::string key(read<uint16_t>(in),'\0');
            in.read(key.data(),key.size());
            auto corners=read<uint32_t>(in), joints=read<uint32_t>(in);
            if(!corners || corners%3 || corners>60000 || !joints || joints>255)
                throw std::runtime_error("Invalid dungeon rig dimensions");
            auto [it,unique]=actors.try_emplace(key);
            if(!unique)throw std::runtime_error("Duplicate dungeon rig");
            auto& actor=it->second;actor.joints=joints;
            actor.jointAtCorner.resize(corners);
            in.read(reinterpret_cast<char*>(actor.jointAtCorner.data()),corners);
            if(*std::max_element(actor.jointAtCorner.begin(),actor.jointAtCorner.end())>=joints)
                throw std::runtime_error("Invalid dungeon bone index");
            for(auto& clip:actor.clips) {
                clip.frames=read<uint32_t>(in);
                if(clip.frames<2 || clip.frames>600)throw std::runtime_error("Invalid dungeon clip duration");
                clip.bones.resize(clip.frames*joints);
                in.read(reinterpret_cast<char*>(clip.bones.data()),clip.bones.size()*sizeof(Transform));
            }
        }
    }
    void draw(WorldMesh& out,const ControlsArt& art,const std::string& asset,Pose world,
              float scale,double seconds,float gait) const {
        const auto& actor=actors.at(asset);
        const double time=std::isfinite(seconds)?std::max(0.,seconds):0.;
        const auto idle=sample(actor.clips[0],actor.joints,time);
        const auto advance=sample(actor.clips[1],actor.joints,time);
        const float blend=std::clamp(gait,0.f,1.f);
        std::array<Transform,255> skin;
        for(unsigned j=0;j<actor.joints;++j) {
            const auto a=interpolate(idle.a[j],idle.b[j],idle.alpha);
            const auto b=interpolate(advance.a[j],advance.b[j],advance.alpha);
            skin[j]=interpolate(a,b,blend);
        }
        size_t start=out.size();
        art.draw(out,asset,Pose{});
        if(out.size()-start!=actor.jointAtCorner.size())
            throw std::runtime_error("Dungeon rest mesh and skin corner count mismatch: "+asset);
        for(size_t i=0;i<actor.jointAtCorner.size();++i) {
            auto& p=out[start+i].position;
            p=hands::apply(world,skin[actor.jointAtCorner[i]].point(p)*scale);
        }
    }
};
}
