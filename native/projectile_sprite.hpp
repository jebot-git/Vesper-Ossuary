// Animated atlas cards share the tracked head centre across the stereo pair.
#pragma once
#include "controls_art.hpp"

namespace vesper::vr {
struct ProjectileSprite {
    struct Frame {float left,top,right,bottom;};
    std::vector<Frame> frames;
    float diameter,fps,emission;
    bool alongVelocity;

    ProjectileSprite(const Json& atlas,const char* name){
        const auto& preset=atlas.at("presets").at(name);
        const auto& sprite=atlas.at("sprites").at(preset.at("sprite").get<std::string>());
        diameter=preset.at("diameterM");fps=sprite.at("fps");emission=preset.at("emissionGain");
        alongVelocity=preset.at("orientation")=="velocity";
        const float width=atlas.at("atlasSizePx")[0],height=atlas.at("atlasSizePx")[1];
        for(const auto& rect:sprite.at("framesPx")){
            const float x=rect[0],y=rect[1],w=rect[2],h=rect[3];
            frames.push_back({(x+.5f)/width,(y+.5f)/height,(x+w-.5f)/width,(y+h-.5f)/height});
        }
        if(frames.empty())throw std::runtime_error("Empty projectile flipbook");
    }
    void draw(WorldMesh& mesh,Pose head,Vec3 center,Vec3 velocity,float age)const{
        auto normal=head.p-center;
        if(length(normal)<.0001f)normal=rotate(head.q,{0,0,1});
        normal=iron::unit(normal);
        auto right=iron::cross({0,1,0},normal);
        if(length(right)<.001f)right=iron::cross({0,0,1},normal);
        right=iron::unit(right);
        auto up=iron::cross(normal,right);
        if(alongVelocity){
            auto projected=velocity-normal*iron::dot(velocity,normal);
            if(length(projected)>.05f*length(velocity) && length(projected)>.001f){
                up=iron::unit(projected);right=iron::cross(up,normal);
            }
        }
        const auto& uv=frames[size_t(std::max(age,0.f)*fps)%frames.size()];
        for(int corner:{0,1,2,0,2,3}){
            const bool east=corner==1 || corner==2,north=corner>=2;
            auto p=center+(right*(east?.5f:-.5f)+up*(north?.5f:-.5f))*diameter;
            mesh.push_back({p,{1,1,1},east?uv.right:uv.left,north?uv.top:uv.bottom,emission});
        }
    }
};
struct ProjectileSprites {
    ProjectileSprite catchable,hazard,returned,shot;
    ProjectileSprites(const Json& combat,const Json& player):
        catchable(combat,"bolt_catch"),hazard(combat,"bolt_hazard"),returned(combat,"bolt_return"),shot(player,"player_shot"){}
    explicit ProjectileSprites(const std::filesystem::path& root):
        ProjectileSprites(Json::parse(std::ifstream(root/"effects/combat.json")),Json::parse(std::ifstream(root/"effects/player.json"))){}
};
}
