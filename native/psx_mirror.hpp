#pragma once
#include "psx_assets.hpp"

namespace vesper::vr {
inline std::string psxArmourId(const std::string& asset){
    if (!asset.starts_with("armour/assets/")) return {};
    const std::filesystem::path path(asset);
    return "armour_"+path.parent_path().filename().string()+"_"+path.stem().string();
}

class PsxMirror {
    using Range=std::array<size_t,2>;
    std::vector<Range> core;
    std::map<std::string,std::map<std::string,Range>> sets;
public:
    explicit PsxMirror(const std::filesystem::path& root){
        std::ifstream in(root/"player/psx-doppel-parts.json");
        const auto bindings=Json::parse(in);
        bindings.at("core").get_to(core);
        bindings.at("sets").get_to(sets);
    }
    void draw(RelicBatches& batches,const PsxAssets& assets,const Adventurer& player,
              Pose pose,float frame,Vec3 tint) const {
        assets.prop("doppelganger_candle_novice").drawPart(batches,pose,frame,0,core,tint);
        for(auto part:{BodyPart::Head,BodyPart::Body,BodyPart::Legs}) {
            const std::filesystem::path path(player.armourMesh(part));
            if(path.empty()) continue;
            const auto suit=path.parent_path().filename().string();
            const auto it=sets.find(suit);
            if(it==sets.end()) continue;
            const auto& range=it->second.at(path.stem().string());
            assets.prop("doppelganger_"+suit).drawPart(batches,pose,frame,1,{&range,1},
                                                        tint,player.fabricCondition(part));
        }
    }
};

// Both the player and mirror use the same solved arm triangles and atlas. Rebuild
// faceted normals after posing, including reflection and the impostor's wind-up.
template<class Point>
void drawPsxSleeves(RelicBatches& out,const RelicWeapon& piece,const Avatar& avatar,
                    Point point,bool mirror,Vec3 tint){
    const auto skin=(std::filesystem::path(psxPropPath)/piece.entry.at("skin").get<std::string>()).generic_string();
    auto& batch=out.meshes[skin];
    auto& normals=out.normals[skin];
    const auto& mesh=avatar.mesh();
    for(size_t i=avatar.bareVertexCount();i<mesh.size();i+=3){
        const auto first=batch.size();
        for(size_t j:{size_t(0),size_t(mirror?2:1),size_t(mirror?1:2)}){
            auto v=mesh[i+j];
            v.position=point(v.position);
            v.color={v.color.x*tint.x,v.color.y*tint.y,v.color.z*tint.z};
            v.textured=1;
            batch.push_back(v);
        }
        const auto n=iron::unit(iron::cross(batch[first+1].position-batch[first].position,
                                            batch[first+2].position-batch[first].position),{0,1,0});
        normals.insert(normals.end(),3,n);
    }
}
}
