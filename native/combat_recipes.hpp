#pragma once
#include "controls_art.hpp"
#include <filesystem>
#include <fstream>
#include <map>

namespace vesper::vr {
// Sampled at emission. Movement is in world metres per second, power is
// the combat action rating, and seconds is the stroke, tell or flight time.
struct AttackDynamics {
    float speed=3.f,power=12.f,seconds=.4f;
    float width()const{return std::clamp(.75f+.025f*power+.015f*speed,.78f,1.63f);}
    float stretch()const{return std::clamp(.92f+.052f*speed,.96f,1.72f);}
    float persistence()const{return std::clamp(.63f+.72f*seconds+.008f*power,.65f,1.65f);}
    float scatter()const{return std::clamp(.72f+.044f*speed+.017f*power,.82f,2.f);}
    float radiance()const{return std::clamp(.85f+.034f*power,.9f,1.9f);}
};
// Runtime consumes only physical effect dimensions and lifetimes. The
// historical frame rectangles remain available to offline atlas tooling.
struct CombatRecipe {
    float diameter=0.f, duration=0.f;
    explicit CombatRecipe(const Json& recipe):diameter(recipe.at("diameterM")),duration(recipe.at("lifeS")) {
        for(const auto& burst:recipe.at("burst"))
            duration=std::max(duration,burst.at("lifeS").get<float>());
    }
};
struct CombatRecipes {
    std::map<std::string,CombatRecipe,std::less<>> combat,player;
    static auto read(const std::filesystem::path& file){
        const auto json=Json::parse(std::ifstream(file));
        std::map<std::string,CombatRecipe,std::less<>> entries;
        for(const auto& [name,recipe]:json.at("presets").items())entries.try_emplace(name,recipe);
        return entries;
    }
    explicit CombatRecipes(const std::filesystem::path& root):
        combat(read(root/"effects/combat.json")),player(read(root/"effects/player.json")){}
};
}
