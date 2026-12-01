#pragma once
#include "controls_art.hpp"
#include <array>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace vesper::vr {
// Cooked joint matrices share the expanded triangle order in ControlsArt.
class WeaponMotion {
    using Matrix=std::array<float,12>;
    struct Clip {
        unsigned frames=0;
        std::vector<Matrix> matrices;
    };
    struct Model {
        unsigned joints=0, cylinder=255;
        std::vector<uint8_t> joint;
        std::map<std::string,Clip> clips;
    };
    std::map<std::string,Model> models;
    static constexpr Matrix identity{1,0,0,0,0,1,0,0,0,0,1,0};
    static Vec3 transform(const Matrix& m,Vec3 p){
        return {m[0]*p.x+m[1]*p.y+m[2]*p.z+m[3],
                m[4]*p.x+m[5]*p.y+m[6]*p.z+m[7],
                m[8]*p.x+m[9]*p.y+m[10]*p.z+m[11]};
    }
    static Matrix sample(const Clip& clip,unsigned joints,unsigned joint,float frame){
        const float t=std::clamp(frame,0.f,float(clip.frames-1));
        const unsigned a=unsigned(t),b=std::min(a+1,clip.frames-1);const float f=t-a;
        Matrix result{};
        for(size_t k=0;k<result.size();++k){
            const float x=clip.matrices[a*joints+joint][k];
            result[k]=x+(clip.matrices[b*joints+joint][k]-x)*f;
        }
        return result;
    }
    // Result applies b first, then a.
    static Matrix compose(const Matrix& a,const Matrix& b){
        Matrix out{};
        for(int row=0;row<3;++row){
            for(int col=0;col<3;++col)
                for(int k=0;k<3;++k)out[row*4+col]+=a[row*4+k]*b[k*4+col];
            out[row*4+3]=a[row*4+3];
            for(int k=0;k<3;++k)out[row*4+3]+=a[row*4+k]*b[k*4+3];
        }
        return out;
    }


    template<class T> static T read(std::istream& in){
        T value{};
        in.read(reinterpret_cast<char*>(&value),sizeof value);
        return value;
    }
    static std::string name(std::istream& in,unsigned size){
        std::string value(size,'\0');
        in.read(value.data(),size);
        return value;
    }
public:
    void useModel(const WeaponMotion& source,const std::string& key){
        models.insert_or_assign(key,source.models.at(key));
    }
    void validateTopology(const ControlsArt& art) const {
        for (const auto& [key,model]:models)
            if (!art.hasModel(key) || art.cornerCount(key)!=model.joint.size())
                throw std::runtime_error("Weapon archive topology mismatch: "+key);
    }
    bool sameModels(const WeaponMotion& other,const std::set<std::string>& flexible={}) const {
        if (models.size()!=other.models.size()) return false;
        for (const auto& [key,model]:models) {
            const auto found=other.models.find(key);
            if(found==other.models.end())return false;
            if(flexible.contains(key))continue;
            if(model.clips.size()!=found->second.clips.size() ||
               (model.cylinder==255)!=(found->second.cylinder==255))return false;
            for(const auto& [clip,_]:model.clips)if(!found->second.clips.contains(clip))return false;
        }
        return true;
    }
    explicit WeaponMotion(const std::filesystem::path& root){
        std::ifstream in(root/"player/weapon-motion.bin",std::ios::binary);
        in.exceptions(std::ios::badbit|std::ios::failbit);
        if(name(in,4)!="VWM1")throw std::runtime_error("Invalid weapon motion archive");
        auto count=read<uint32_t>(in);
        if(count>1024)throw std::runtime_error("Invalid weapon count");
        while(count--){
            auto key=name(in,read<uint16_t>(in));
            Model model;
            const auto corners=read<uint32_t>(in);
            model.joints=read<uint8_t>(in);
            if(!corners || corners>300000 || corners%3 || !model.joints)
                throw std::runtime_error("Invalid weapon motion mesh");
            model.joint.resize(corners);
            in.read(reinterpret_cast<char*>(model.joint.data()),corners);
            for(auto joint:model.joint)
                if(joint>=model.joints)throw std::runtime_error("Invalid weapon joint");
            model.cylinder=read<uint8_t>(in);
            auto clips=read<uint8_t>(in);
            while(clips--){
                auto label=name(in,read<uint8_t>(in));
                Clip clip;
                clip.frames=read<uint16_t>(in);
                if(!clip.frames || clip.frames>1000)throw std::runtime_error("Invalid weapon clip");
                clip.matrices.resize(clip.frames*model.joints);
                in.read(reinterpret_cast<char*>(clip.matrices.data()),clip.matrices.size()*sizeof(Matrix));
                model.clips.emplace(std::move(label),std::move(clip));
            }
            models.emplace(std::move(key),std::move(model));
        }
    }
    // Apply articulation in grip space, then the independent manual cylinder
    // travel. The caller supplies the unshifted mesh, including for no clip.
    void apply(WorldMesh& mesh,size_t first,const std::string& asset,const std::string& label,
               float seconds,Vec3 cylinderOffset,float cylinderIndex=0.f,int cylinderCapacity=6,
               Vec3 pivot={0,.088f,-.015f},float breechFraction=-1.f,float cylinderDirection=1.f)const{
        const auto found=models.find(asset);
        if(found==models.end())return;
        const auto& model=found->second;
        if(first>mesh.size() || mesh.size()-first!=model.joint.size())
            throw std::runtime_error("Weapon motion topology mismatch");
        std::vector<Matrix> pose(model.joints,identity);
        const auto at=model.clips.find(label);
        if(at!=model.clips.end()){
            const auto& clip=at->second;
            for(unsigned joint=0;joint<model.joints;++joint)
                if(!(breechFraction>=0.f && label=="rearm" && joint==model.cylinder))
                    pose[joint]=sample(clip,model.joints,joint,seconds*30.f);
        }
        // New pistol mechanisms include a separate sliding carriage. Apply the
        // complete authored opening pose, not just the Cylinder translation.
        if(breechFraction>=0.f){
            const auto open=model.clips.find("breech_open");
            if(open==model.clips.end())throw std::runtime_error("Missing pistol opening clip");
            const auto frame=std::clamp(breechFraction,0.f,1.f)*(open->second.frames-1);
            for(unsigned joint=0;joint<model.joints;++joint)
                pose[joint]=compose(pose[joint],sample(open->second,model.joints,joint,frame));
        }
        std::vector<bool> moving(model.joints);
        for(unsigned j=0;j<model.joints;++j)moving[j]=pose[j]!=identity;
        const bool indexDrum=cylinderIndex!=0 && cylinderCapacity>0;
        const auto rotation=indexDrum?hands::axisAngle({0,0,1},cylinderDirection*2*iron::pi*cylinderIndex/cylinderCapacity):iron::Quaternion{};
        for(size_t i=0;i<model.joint.size();++i){
            auto& p=mesh[first+i].position;
            const auto joint=model.joint[i];
            const auto& m=pose[joint];
            // Index in local bind space so recoil also carries the rotated drum.
            if(indexDrum && joint==model.cylinder)p=pivot+rotate(rotation,p-pivot);
            if(moving[joint])
                p=transform(m,p);
            if(joint==model.cylinder)p=p+cylinderOffset;
        }
    }
    const std::vector<uint8_t>& cornerJoints(const std::string& asset)const { return models.at(asset).joint; }
    bool hasClip(const std::string& asset,const std::string& clip)const {
        const auto m=models.find(asset);return m!=models.end() && m->second.clips.contains(clip);
    }
    Vec3 cylinderPoint(const std::string& asset,float fraction,Vec3 p,int index=0)const {
        const auto& m=models.at(asset);const auto& c=m.clips.at("breech_open");
        if(m.cylinder>=m.joints)throw std::runtime_error("Missing cylinder joint");
        const auto& r=m.clips.at("rearm");
        const auto step=sample(r,m.joints,m.cylinder,float(r.frames-1));
        for(int n=0;n<index;++n)p=transform(step,p);
        return transform(sample(c,m.joints,m.cylinder,std::clamp(fraction,0.f,1.f)*(c.frames-1)),p);
    }
    void applyLayers(WorldMesh& mesh,size_t first,const std::string& asset,
                     const std::vector<std::pair<std::string,float>>& layers,bool indexed=false,bool animateIndex=false)const {
        const auto& model=models.at(asset);
        if(first>mesh.size() || mesh.size()-first!=model.joint.size())throw std::runtime_error("Weapon motion topology mismatch");
        std::vector<Matrix> pose(model.joints,identity);
        for(const auto& [label,fraction]:layers){
            const auto it=model.clips.find(label);if(it==model.clips.end())continue;
            const auto& clip=it->second;
            const float frame=std::clamp(fraction,0.f,1.f)*(clip.frames-1);
            for(unsigned joint=0;joint<model.joints;++joint){
                if(indexed && joint==model.cylinder && label!="breech_open" && !(animateIndex && label=="rearm"))continue;
                pose[joint]=compose(sample(clip,model.joints,joint,frame),pose[joint]);
            }
        }
        for(size_t i=0;i<model.joint.size();++i){
            const auto& m=pose[model.joint[i]];
            if(m!=identity)mesh[first+i].position=transform(m,mesh[first+i].position);
        }
    }
    void applyCylinderIndex(WorldMesh& mesh,size_t first,const std::string& asset,int index)const {
        const auto& model=models.at(asset);const auto& clip=model.clips.at("rearm");
        if(model.cylinder>=model.joints || first>mesh.size() || mesh.size()-first!=model.joint.size())throw std::runtime_error("Invalid indexed cylinder");
        const auto step=sample(clip,model.joints,model.cylinder,float(clip.frames-1));
        auto pose=identity;
        for(int n=0;n<index;++n)pose=compose(step,pose);
        if(pose!=identity)for(size_t i=0;i<model.joint.size();++i)
            if(model.joint[i]==model.cylinder)mesh[first+i].position=transform(pose,mesh[first+i].position);
    }
    // The clip is authored for a right grip; reflect only its lateral travel
    // for a left grip. All other actions remain independent of this slider.
    Vec3 cylinderTravel(const std::string& asset,int hand,float fraction) const {
        const auto& model=models.at(asset);
        const auto& clip=model.clips.at("breech_open");
        const float t=std::clamp(fraction,0.f,1.f)*(clip.frames-1);
        const auto first=static_cast<unsigned>(t);
        const unsigned next=std::min(first+1,clip.frames-1);
        auto displacement=[&](unsigned frame){
            const auto& m=clip.matrices[frame*model.joints+model.cylinder];
            return Vec3{hand==1?m[3]:-m[3],m[7],m[11]};
        };
        const auto a=displacement(first);
        return a+(displacement(next)-a)*(t-first);
    }
    float duration(const std::string& asset,const std::string& label)const{
        const auto model=models.find(asset);
        if(model==models.end())return 0;
        const auto clip=model->second.clips.find(label);
        return clip==model->second.clips.end()?0:(clip->second.frames-1)/30.f;
    }
};
}
