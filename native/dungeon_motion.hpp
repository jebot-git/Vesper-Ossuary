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
        unsigned frames=0;
        std::vector<Transform> bones;
    };
    struct Socket {unsigned joint;Vec3 bind;};
    struct Support {unsigned joint;std::vector<Vec3> points;};
    struct Actor {
        unsigned joints;
        unsigned removable=0;
        std::vector<Support> support;
        std::vector<uint8_t> jointAtCorner;
        std::array<Clip,9> clips;
        std::map<std::string,Socket> sockets;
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
    static Sample sample(const Clip& clip,unsigned joints,double seconds,bool loop=true) {
        const auto period=(clip.frames-1)/30.;
        const double cursor=(loop?std::fmod(seconds,period):std::min(seconds,period))*30.;
        const auto first=std::min(clip.frames-2,static_cast<unsigned>(cursor));
        auto base=clip.bones.data()+first*joints;
        return {base,base+joints,static_cast<float>(cursor-first)};
    }
    static auto poseEvaluator(const Actor& actor,double seconds,float gait,int injuryStage,double attackSeconds,bool counter,double staggerSeconds){
        const double time=std::isfinite(seconds)?std::max(0.,seconds):0.;
        const bool striking=std::isfinite(attackSeconds) && attackSeconds>=0;
        const auto poseTime=striking?attackSeconds:time;
        const unsigned first=striking?(counter?3u:2u):0u;
        const unsigned second=striking?first:1u;
        const auto base=sample(actor.clips[first],actor.joints,poseTime,!striking);
        const auto travel=sample(actor.clips[second],actor.joints,poseTime,!striking);
        const auto torn=sample(actor.clips[first+4],actor.joints,poseTime,!striking);
        const auto drag=sample(actor.clips[second+4],actor.joints,poseTime,!striking);
        static constexpr float injuryBlend[]{0,.32f,.68f,1.f};
        const float injury=injuryBlend[std::clamp(injuryStage,0,3)];
        const float blend=std::clamp(gait,0.f,1.f);
        const bool stunned=staggerSeconds>=0 && actor.clips[8].frames>0;
        const auto stagger=stunned?sample(actor.clips[8],actor.joints,std::min(.4,staggerSeconds),false):base;
        auto evaluate=[=](unsigned j) {
            auto sampleAt=[j](const Sample& s){return interpolate(s.a[j],s.b[j],s.alpha);};
            if(stunned)return sampleAt(stagger);
            auto locomote=[&](const Sample& idle,const Sample& advance){
                const auto pose=sampleAt(idle);
                return striking || blend==0?pose:interpolate(pose,sampleAt(advance),blend);
            };
            if(injury==1.f)return locomote(torn,drag);
            const auto normal=locomote(base,travel);
            return injury>0?interpolate(normal,locomote(torn,drag),injury):normal;
        };
        float drop=0;
        if(injury==1.f && !actor.support.empty()){
            float retained=std::numeric_limits<float>::max(),detached=retained;
            for(const auto& group:actor.support){
                const auto transform=evaluate(group.joint);
                auto& lowest=group.joint==actor.removable?detached:retained;
                for(auto p:group.points){
                    const auto& m=transform.m;
                    lowest=std::min(lowest,m[4]*p.x+m[5]*p.y+m[6]*p.z+m[7]);
                }
            }
            drop=std::max(0.f,retained-detached);
        }
        return [evaluate,drop](unsigned j){
            auto pose=evaluate(j);
            pose.m[7]-=drop;
            return pose;
        };
    }
public:
    void validateTopology(const ControlsArt& art) const {
        for (const auto& [key,actor]:actors)
            if (!art.hasModel(key) || art.cornerCount(key)!=actor.jointAtCorner.size())
                throw std::runtime_error("Denizen archive topology mismatch: "+key);
    }
    bool sameModels(const DungeonMotion& other) const {
        if (actors.size()!=other.actors.size()) return false;
        for (const auto& [key,actor]:actors) {
            const auto found=other.actors.find(key);
            if(found==other.actors.end() || actor.sockets.size()!=found->second.sockets.size())return false;
            for(const auto& [socket,_]:actor.sockets)if(!found->second.sockets.contains(socket))return false;
        }
        return true;
    }
    explicit DungeonMotion(const std::filesystem::path& root) {
        static_assert(sizeof(Transform)==12*sizeof(float) && std::is_trivially_copyable_v<Transform>);
        std::ifstream in(root/"dungeon/denizen-motion.bin",std::ios::binary);
        in.exceptions(std::ios::badbit|std::ios::failbit);
        char tag[4];in.read(tag,4);
        const bool hasStagger=std::memcmp(tag,"VDM4",4)==0;
        const bool hasSupports=hasStagger || std::memcmp(tag,"VDM3",4)==0;
        if(!hasSupports && std::memcmp(tag,"VDM2",4))throw std::runtime_error("Unknown dungeon motion archive");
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
            const auto numSockets=read<uint8_t>(in);
            if(!numSockets || numSockets>16)throw std::runtime_error("Invalid dungeon socket count");
            for(unsigned n=0;n<numSockets;++n){
                std::string name(read<uint8_t>(in),'\0');
                in.read(name.data(),name.size());
                const auto j=read<uint8_t>(in);
                const Vec3 position{read<float>(in),read<float>(in),read<float>(in)};
                if(j>=joints || !actor.sockets.emplace(name,Socket{j,position}).second)
                    throw std::runtime_error("Invalid dungeon socket");
            }
            for(unsigned k=0;k<(hasStagger?9u:8u);++k) {
                auto& clip=actor.clips[k];
                clip.frames=read<uint32_t>(in);
                if(clip.frames<2 || clip.frames>600)throw std::runtime_error("Invalid dungeon clip duration");
                clip.bones.resize(clip.frames*joints);
                in.read(reinterpret_cast<char*>(clip.bones.data()),clip.bones.size()*sizeof(Transform));
            }
            if(hasSupports){
                actor.removable=read<uint8_t>(in);
                const unsigned groups=read<uint8_t>(in);
                if(actor.removable>=joints || groups>joints)throw std::runtime_error("Invalid severed support joints");
                size_t points=0;bool hasPart=false,hasBody=false;
                for(unsigned g=0;g<groups;++g){
                    const unsigned joint=read<uint8_t>(in),n=read<uint16_t>(in);
                    points+=n;
                    if(joint>=joints || !n || points>corners)throw std::runtime_error("Invalid severed support points");
                    actor.support.push_back({joint,{}});
                    auto& group=actor.support.back();
                    group.points.reserve(n);
                    for(unsigned k=0;k<n;++k){
                        Vec3 p{read<float>(in),read<float>(in),read<float>(in)};
                        if(!std::isfinite(p.x+p.y+p.z))throw std::runtime_error("Invalid support position");
                        group.points.push_back(p);
                    }
                    if(joint==actor.removable)hasPart=true;else hasBody=true;
                }
                if(groups && !(hasPart && hasBody))throw std::runtime_error("Incomplete severed support");
            }
        }
    }
    double advancePeriod(const std::string& asset)const {
        return (actors.at(asset).clips[1].frames-1)/30.;
    }
    Vec3 socket(const std::string& asset,Pose world,int injuryStage,double attackSeconds,bool counter,
                const std::string& name,float scale=1,double seconds=0,float gait=0,double staggerSeconds=-1) const {
        const auto& actor=actors.at(asset);
        const auto& socket=actor.sockets.at(name);
        const auto joint=poseEvaluator(actor,seconds,gait,injuryStage,attackSeconds,counter,staggerSeconds);
        return hands::apply(world,joint(socket.joint).point(socket.bind)*scale);
    }
    void draw(WorldMesh& out,const ControlsArt& art,const std::string& asset,Pose world,
              float scale,double seconds,float gait,int injuryStage=0,double attackSeconds=-1,bool counter=false,double staggerSeconds=-1) const {
        const auto& actor=actors.at(asset);
        const auto joint=poseEvaluator(actor,seconds,gait,injuryStage,attackSeconds,counter,staggerSeconds);
        std::array<Transform,255> skin;
        for(unsigned j=0;j<actor.joints;++j)skin[j]=joint(j);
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
