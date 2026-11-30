// Animated atlas cards share the tracked head centre across the stereo pair.
#pragma once
#include "controls_art.hpp"
#include "combat_recipes.hpp"
#include <string_view>

namespace vesper::vr {
struct ProjectileSprite {
    struct Frame {float left,top,right,bottom;};
    std::vector<Frame> frames;
    float diameter,fps,emission,life;
    bool alongVelocity,upright,loop;

    ProjectileSprite(const Json& atlas,const Json& preset){
        const auto& sprite=atlas.at("sprites").at(preset.at("sprite").get<std::string>());
        diameter=preset.at("diameterM");fps=sprite.at("fps");emission=preset.at("emissionGain");
        const std::string orientation=preset.value("orientation",std::string("velocity"));
        alongVelocity=orientation=="velocity" || orientation=="swing_plane" || orientation=="guard_line" || orientation=="dodge_direction";
        upright=orientation=="camera_upright";
        life=preset.at("lifeS");
        loop=sprite.at("playback")=="loop";
        const float width=atlas.at("atlasSizePx")[0],height=atlas.at("atlasSizePx")[1];
        for(const auto& rect:sprite.at("framesPx")){
            const float x=rect[0],y=rect[1],w=rect[2],h=rect[3];
            frames.push_back({(x+.5f)/width,(y+.5f)/height,(x+w-.5f)/width,(y+h-.5f)/height});
        }
        if(frames.empty())throw std::runtime_error("Empty projectile flipbook");
    }
    void draw(WorldMesh& mesh,Pose head,Vec3 center,Vec3 velocity,float age,AttackDynamics attack={})const{
        auto normal=head.p-center;
        if(length(normal)<.0001f)normal=rotate(head.q,{0,0,1});
        if(upright)normal.y=0;
        normal=iron::unit(normal,{0,0,1});
        auto right=iron::cross({0,1,0},normal);
        if(length(right)<.001f)right=iron::cross({0,0,1},normal);
        right=iron::unit(right);
        auto up=iron::cross(normal,right);
        float elongation=1;
        if(alongVelocity){
            auto projected=velocity-normal*iron::dot(velocity,normal);
            if(length(projected)>.05f*length(velocity) && length(projected)>.001f){
                up=iron::unit(projected);right=iron::cross(up,normal);
                elongation+= (attack.stretch()-1.f)*length(projected)/length(velocity);
            }
        }
        const float playback=loop?std::clamp(.8f+.05f*attack.speed,.85f,1.7f):
            frames.size()/std::max(.01f,life*fps*attack.persistence());
        const size_t frame=size_t(std::max(age,0.f)*fps*playback);
        const auto& uv=frames[loop?frame%frames.size():std::min(frame,frames.size()-1)];
        for(int corner:{0,1,2,0,2,3}){
            const bool east=corner==1 || corner==2,north=corner>=2;
            auto p=center+(right*(east?.5f:-.5f)+up*((north?.5f:-.5f)*elongation))*(diameter*attack.width());
            mesh.push_back({p,{1,1,1},east?uv.right:uv.left,north?uv.top:uv.bottom,emission*attack.radiance()});
        }
    }
};
struct CombatEffect : ProjectileSprite {
    struct Burst {ProjectileSprite card;int count;float speed,gravity,spread;};
    std::vector<Burst> bursts;
    float duration;
    bool solidFragments=false;
    Vec3 fragmentColor{.65f,.51f,.32f};
    CombatEffect(const Json& atlas,const Json& recipe,std::string_view name={}):ProjectileSprite(atlas,recipe),duration(life){
        solidFragments=name=="stagger_break" || name=="intercept_spark" || name=="weakpoint_hit" ||
                       name=="player_blunt" || name=="player_parry" || name=="player_catch";
        if(name=="player_parry" || name=="player_blunt")fragmentColor={.65f,.66f,.62f};
        else if(name=="stagger_break" || name=="weakpoint_hit")fragmentColor={.48f,.25f,.22f};
        else if(name=="player_catch")fragmentColor={.85f,.80f,.69f};
        for(const auto& b:recipe.at("burst")){
            bursts.push_back({{atlas,b},b.at("count"),b.at("speedMps"),b.at("gravityMps2"),
                              b.at("spreadDeg").get<float>()*iron::pi/180});
            duration=std::max(duration,bursts.back().card.life);
        }
    }
    int drawImpact(WorldMesh& mesh,Pose head,Vec3 at,Vec3 axis,float age,AttackDynamics attack={},int particleBudget=32,WorldMesh* solids=nullptr)const{
        int particles=0;
        if(age<life*attack.persistence())draw(mesh,head,at,axis,age,attack);
        const auto forward=iron::unit(axis,{0,1,0});
        const auto right=iron::unit(iron::cross(forward,std::abs(forward.y)<.9f?Vec3{0,1,0}:Vec3{1,0,0}));
        const auto up=iron::cross(forward,right);
        for(const auto& burst:bursts){
            if(age>=burst.card.life*attack.persistence())continue;
            for(int i=0;i<burst.count && particles<particleBudget;++i,++particles){
                const float phase=2.f*iron::pi*(i+.25f)/burst.count;
                const float angle=burst.spread*(.72f+.24f*(i%2));
                const Vec3 velocity=(forward*std::cos(angle)+(right*std::cos(phase)+up*std::sin(phase))*std::sin(angle))*(burst.speed*attack.scatter());
                const Vec3 gravity{0,-burst.gravity,0};
                const auto position=at+velocity*age+gravity*(.5f*age*age);
                if(solids && solidFragments && i>0 && i%3==2){
                    // Replace this card in the same bounded pool with one
                    // tumbling tetrahedral fragment. The first foil stays a card.
                    const float extent=std::clamp(burst.card.diameter*.12f*attack.width(),.006f,.026f);
                    const float spin=std::clamp((5.f+i*.7f)*attack.stretch(),4.f,16.f);
                    const auto rotation=hands::axisAngle(iron::unit(right+up*.43f),age*spin);
                    const std::array<Vec3,4> shape{{{0,extent*1.5f,0},{-extent,-extent*.5f,-extent*.35f},
                                                   {extent*.8f,-extent*.4f,-extent*.25f},{0,-extent*.35f,extent*.65f}}};
                    constexpr int faces[][3]={{0,1,2},{0,3,1},{0,2,3},{1,3,2}};
                    constexpr float facetLight[]{.74f,1.f,1.13f,.61f};
                    for(size_t face=0;face<4;++face)for(int vertex:faces[face])
                        solids->push_back({position+rotate(rotation,shape[vertex]),fragmentColor*facetLight[(face+size_t(i/3))%4]});
                }else burst.card.draw(mesh,head,position,velocity+gravity*age,age,attack);
            }
        }
        return particles;
    }
};
struct ProjectileSprites {
    std::map<std::string,CombatEffect,std::less<>> combat,player;
    static auto read(const Json& atlas){
        std::map<std::string,CombatEffect,std::less<>> entries;
        for(const auto& [name,recipe]:atlas.at("presets").items())
            entries.try_emplace(name,atlas,recipe,name);
        return entries;
    }
    ProjectileSprites(const Json& combatAtlas,const Json& playerAtlas):
        combat(read(combatAtlas)),player(read(playerAtlas)){}
    explicit ProjectileSprites(const std::filesystem::path& root):
        ProjectileSprites(Json::parse(std::ifstream(root/"effects/combat.json")),Json::parse(std::ifstream(root/"effects/player.json"))){}
};
}
