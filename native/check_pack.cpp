// Offline handoff check using the production engine's actual WorldMesh layout.
#include "simulation.hpp"
#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#include <nlohmann/json.hpp>
#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
using Matrix = aiMatrix4x4;
using Globals = std::map<std::string, Matrix>;

template<class Key, class Value, class Blend>
Value sample(const Key* keys, unsigned count, double tick, Value rest, Blend blend) {
    if (!count) return rest;
    if (tick <= keys[0].mTime) return keys[0].mValue;
    for (unsigned i = 1; i < count; ++i) {
        if (tick <= keys[i].mTime) {
            const auto& prev = keys[i-1];
            const auto fraction = float((tick-prev.mTime)/(keys[i].mTime-prev.mTime));
            return blend(prev.mValue, keys[i].mValue, fraction);
        }
    }
    return keys[count-1].mValue;
}

void evaluate(const aiNode& node, const Matrix& parent, const aiAnimation* clip,
              double tick, Globals& globals) {
    Matrix local = node.mTransformation;
    for (unsigned i = 0; clip && i < clip->mNumChannels; ++i) {
        const auto& channel = *clip->mChannels[i];
        if (channel.mNodeName != node.mName) continue;
        aiVector3D scale, pos;
        aiQuaternion rot;
        local.Decompose(scale, rot, pos);
        auto lerp = [](auto a, auto b, float t){return a+(b-a)*t;};
        auto slerp = [](auto a, auto b, float t){
            aiQuaternion result;
            aiQuaternion::Interpolate(result,a,b,t);
            return result.Normalize();
        };
        local = Matrix(sample(channel.mScalingKeys,channel.mNumScalingKeys,tick,scale,lerp),
                       sample(channel.mRotationKeys,channel.mNumRotationKeys,tick,rot,slerp),
                       sample(channel.mPositionKeys,channel.mNumPositionKeys,tick,pos,lerp));
        break;
    }
    const Matrix world = parent * local;
    globals.emplace(node.mName.C_Str(),world);
    for (unsigned i=0; i<node.mNumChildren; ++i)
        evaluate(*node.mChildren[i],world,clip,tick,globals);
}

iron::WorldMesh assemble(const aiScene& scene, const aiAnimation* clip, double tick, bool actor) {
    Globals globals;
    evaluate(*scene.mRootNode,Matrix(),clip,tick,globals);
    const auto& mesh = *scene.mMeshes[0];
    if (!mesh.HasTextureCoords(0)) throw std::runtime_error("Missing atlas UVs");
    if (!mesh.HasVertexColors(0)) throw std::runtime_error("Missing palette");
    std::vector<aiVector3D> positions(mesh.mNumVertices);
    if (mesh.HasBones()) {
        for (unsigned i=0; i<mesh.mNumBones; ++i) {
            const auto& bone=*mesh.mBones[i];
            const Matrix pose=globals.at(bone.mName.C_Str()) * bone.mOffsetMatrix;
            for (unsigned j=0; j<bone.mNumWeights; ++j) {
                const auto& weight=bone.mWeights[j];
                positions.at(weight.mVertexId) += (pose*mesh.mVertices[weight.mVertexId])*weight.mWeight;
            }
        }
    } else {
        // The static exports bake object transforms into their vertices.
        std::copy_n(mesh.mVertices,mesh.mNumVertices,positions.begin());
    }
    iron::WorldMesh result;
    result.reserve(mesh.mNumFaces*3);
    for (unsigned i=0; i<mesh.mNumFaces; ++i) {
        const auto& face=mesh.mFaces[i];
        if (face.mNumIndices!=3) throw std::runtime_error("Unexpected topology");
        for (unsigned j=0; j<3; ++j) {
            const auto index=face.mIndices[j];
            auto p=positions.at(index);
            if (actor) {p.x=-p.x; p.z=-p.z;} // Face native -Z, preserve winding.
            if (!std::isfinite(p.x+p.y+p.z)) throw std::runtime_error("Invalid pose");
            const auto c=mesh.mColors[0][index];
            const auto uv=mesh.mTextureCoords[0][index];
            result.push_back({{p.x,p.y,p.z},{c.r,c.g,c.b},uv.x,uv.y,2.f});
        }
    }
    return result;
}

// Resolve the same posed joint matrix a game would use to attach a tell, bolt or weak point.
aiVector3D socketPosition(const nlohmann::json& socket, const Globals& globals) {
    const auto offset=socket.at("offsetM").get<std::array<float,3>>();
    const auto at=globals.at(socket.at("joint").get<std::string>())*aiVector3D(offset[0],offset[1],offset[2]);
    if (!std::isfinite(at.x+at.y+at.z)) throw std::runtime_error("Invalid combat attachment");
    return {-at.x,at.y,-at.z};
}

const aiAnimation& namedClip(const aiScene& scene,const std::string& id,const std::string& name) {
    for (unsigned i=0;i<scene.mNumAnimations;++i) {
        const auto& clip=*scene.mAnimations[i];
        if (name==clip.mName.C_Str() && clip.mTicksPerSecond>0) return clip;
    }
    throw std::runtime_error(id+" missing or invalid clip "+name);
}

void checkEncounter(const aiScene& scene,const nlohmann::json& actor,const std::string& id) {
    const auto& sockets=actor.at("sockets");
    for (auto key:{"attack","movement","stagger","counter"}) {
        auto name=actor.at(key).at("clip").get<std::string>();
        const auto* clip=&namedClip(scene,id,name);
        const long lastFrame=std::lround(clip->mDuration*30/clip->mTicksPerSecond);
        for (long f=0;f<=lastFrame;++f) {
            Globals globals;
            evaluate(*scene.mRootNode,Matrix(),clip,f*clip->mTicksPerSecond/30,globals);
            for (const auto& socket:sockets) socketPosition(socket,globals);
        }
    }
}

int main(int argc, char** argv) try {
    if (argc!=2) throw std::runtime_error("Usage: check-pack REPOSITORY");
    const fs::path root=argv[1];
    const auto catalog=nlohmann::json::parse(std::ifstream(root/"review/catalog.json"));
    const auto armory=nlohmann::json::parse(std::ifstream(root/"combat/player-weapons.json"));
    const auto attacks=nlohmann::json::parse(std::ifstream(root/"combat/attacks.json"));
    for (const auto& [id,entry]: catalog.items()) {
        Assimp::Importer importer;
        const auto path=root/entry.at("file").get<std::string>();
        auto scene=importer.ReadFile(path.string(),aiProcess_ValidateDataStructure);
        if (!scene || scene->mNumMeshes!=1) throw std::runtime_error(id+" "+importer.GetErrorString());
        auto material=scene->mMaterials[scene->mMeshes[0]->mMaterialIndex];
        aiString texture;
        if (material->GetTexture(aiTextureType_BASE_COLOR,0,&texture)!=AI_SUCCESS ||
            !fs::equivalent(path.parent_path()/texture.C_Str(),root/"textures/ward_detail.png"))
            throw std::runtime_error(id+" missing shared base atlas");
        const auto role=entry.at("role").get<std::string>();
        const bool actor=role=="beast" || role=="denizen" || role=="apparition";
        const bool held=role=="melee" || role=="ranged";
        if ((actor || held)!=scene->mMeshes[0]->HasBones()) throw std::runtime_error(id+" rig mismatch");
        if (actor) checkEncounter(*scene,attacks.at("actors").at(id),id);
        if (held) {
            const auto& actions=armory.at("weapons").at(id).at("actions");
            if (actions.size()!=scene->mNumAnimations) throw std::runtime_error(id+" missing weapon action");
            Globals rest;
            evaluate(*scene->mRootNode,Matrix(),nullptr,0,rest);
            const auto grip=rest.at("Grip");
            if ((grip*aiVector3D()).Length()>.0001f) throw std::runtime_error(id+" grip origin");
            for (const auto& action:actions) {
                const auto name=action.at("clip").get<std::string>();
                const auto* clip=&namedClip(*scene,id,name);
                const auto frames=action.at("durationFrames").get<int>();
                if (std::abs(clip->mDuration*30/clip->mTicksPerSecond-frames)>.01)
                    throw std::runtime_error(id+" clip clock "+name);
                for (int f=0;f<=frames;++f) {
                    Globals posed;
                    evaluate(*scene->mRootNode,Matrix(),clip,f*clip->mTicksPerSecond/30,posed);
                    if (!posed.at("Grip").Equal(grip,1e-5f))
                        throw std::runtime_error(id+" clip moved tracked grip "+name);
                }
            }
        }
        auto geometry=assemble(*scene,nullptr,0,actor);
        if (geometry.size()!=3*entry.at("triangles").get<size_t>())
            throw std::runtime_error(id+" count mismatch");
        std::vector<std::string> names;
        for (unsigned i=0; i<scene->mNumAnimations; ++i) {
            const auto clip=scene->mAnimations[i];
            names.emplace_back(clip->mName.C_Str());
            const auto first=assemble(*scene,clip,0,actor);
            const auto last=assemble(*scene,clip,clip->mDuration,actor);
            float seam=0, travel=0;
            for (unsigned k=1; k<=8; ++k) {
                auto frame=assemble(*scene,clip,clip->mDuration*k/9.0,actor);
                for (size_t v=0; v<frame.size(); ++v) {
                    travel=std::max(travel,length(frame[v].position-first[v].position));
                    seam=std::max(seam,length(last[v].position-first[v].position));
                }
            }
            const bool openPose=names.back()=="breech_open";
            if (travel<.001f || (openPose ? seam<.07f || seam>.13f : seam>.001f))
                throw std::runtime_error("Bad clip "+names.back());
            std::cout<<id<<"/"<<names.back()<<" excursion "<<travel<<" m, seam "<<seam<<" m\n";
        }
        std::sort(names.begin(),names.end());
        if (names!=entry.at("clips").get<std::vector<std::string>>()) throw std::runtime_error(id+" clip mismatch");
        std::cout<<id<<" "<<geometry.size()/3<<" WorldMesh triangles\n";
    }
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
