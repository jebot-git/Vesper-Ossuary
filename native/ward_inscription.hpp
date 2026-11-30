// Wall-mounted workings in the reliquaries. Use the recognizer's own paths so
// an inscription remains readable by the game when a gesture is revised.
#pragma once
#include "dungeon_art.hpp"
#include "rune_casting.hpp"
#include "gothic_label.hpp"

namespace vesper::vr::inscription {
inline size_t working(uint32_t seed,int floor){
    // An odd stride modulo eight visits every recipe once per descent.
    const auto salt=seed*2654435761u;
    return ((salt>>27)+floor*(1+2*((salt>>15)&3u)))%runes::recipes.size();
}

template<class Triangle>
inline void glyph(int glyphIndex,float cx,float cy,float r,float depth,Triangle triangle){
    const auto path=runes::glyphs[glyphIndex].stations;
    const auto point=[&](char key){
        auto p=runes::station(key)*r;
        return Vec3{cx+p.x,cy+p.y,depth};
    };
    auto line=[&](Vec3 a,Vec3 b,float thickness){
        const auto d=b-a;
        const auto normal=iron::unit({-d.y,d.x,0})*thickness;
        triangle(a-normal,b-normal,b+normal);
        triangle(a-normal,b+normal,a+normal);
    };
    for(size_t i=1;i<path.size();++i)line(point(path[i-1]),point(path[i]),r*.07f);
    auto a=point(path[0]),b=point(path[1]);
    const auto mid=a+(b-a)*.60f,along=iron::unit(b-a)*r*.29f;
    const Vec3 across{-along.y,along.x,0};
    triangle(mid+along*.35f,mid-along+across*.7f,mid-along-across*.7f);
    const Vec3 x{r*.17f,0,0},y{0,r*.17f,0};
    triangle(a-x,a-y,a+x);triangle(a-x,a+x,a+y);
}

inline void draw(WorldMesh& mesh,Pose face,float halfWidth,uint32_t seed,int floor){
    const float scale=std::min(1.f,halfWidth/.48f);
    auto at=[&](float x,float y,float z){return hands::apply(face,{x*scale,y*scale,z});};
    auto triangle=[&](Vec3 a,Vec3 b,Vec3 c,masonry::Paint paint){
        const int tile=paint.tile;
        for(auto local:{a,b,c}){
            // Keep the paper fibres and carved stone anchored to the fitting.
            mesh.push_back({at(local.x,local.y,local.z),paint.color,
                (128*(tile%4)+64+local.x*106)/512.f,(128*(tile/4)+64-local.y*105)/512.f,
                paint.lit?3.f:2.f});
        }
    };
    auto panel=[&](float width,float bottom,float top,float z,masonry::Paint paint){
        Vec3 a{-width,bottom,z},b{width,bottom,z},c{width,top,z},d{-width,top,z};
        triangle(a,b,c,paint);triangle(a,c,d,paint);
    };
    const auto style=(floor+int(seed%4))%4;
    const masonry::Paint vellum{masonry::Linen,{.76f,.62f,.41f}};
    const masonry::Paint enamel{masonry::Copper,{.22f,.37f,.32f}};
    const auto facePaint=style==0?vellum:style==1?masonry::slate:style==2?masonry::pale:enamel;
    const auto frame=style==0?masonry::oak:style==1?masonry::stone:style==2?masonry::slate:masonry::brass;
    panel(.47f,-.355f,.29f,0,frame);
    panel(.447f,-.332f,.27f,.006f,facePaint);
    if(style==0){
        for(float y:{-.335f,.247f})panel(.48f,y,y+.04f,.015f,masonry::oak);
    }else if(style==2){
        triangle({-.47f,.287f,0},{.47f,.287f,0},{0,.505f,0},frame);
        triangle({-.415f,.265f,.006f},{.415f,.265f,.006f},{0,.46f,.006f},facePaint);
    }else{
        for(float side:{-1.f,1.f}){
            float x=.416f*side;
            triangle({x-.023f,.21f,.01f},{x+.023f,.21f,.01f},{x,.25f,.01f},masonry::gilding);
        }
    }
    constexpr std::array verse{"LET FALSE SILVER FALL","LET THE CINDER FLY","LET VENOM SEEK THE VEIN",
        "LET THE GUARD GIVE WAY","LET THE FLAME DIE","LET THE VENOM PASS","LET THE FLESH KNIT","LET THE BREATH RETURN"};
    const auto spell=working(seed,floor);
    const Vec3 ink=style==0 || style==2?Vec3{.19f,.057f,.022f}:Vec3{.96f,.78f,.43f};
    auto text=[&](std::string_view words,float y,float size){
        gothicLine(mesh,face,words,y*scale,.021f,size*scale,ink);
    };
    auto mark=[&](int id,float x,float y,float r){
        glyph(id,x,y,r,.021f,[&](Vec3 a,Vec3 b,Vec3 c){triangle(a,b,c,{masonry::Marble,ink,true});});
    };
    text(verse[spell],.198f,.0037f);
    const auto& tail=runes::recipes[spell].tail;
    const std::array<int,4> word{0,tail[0],tail[1],tail[2]};
    for(int i=0;i<4;++i)mark(word[i],(i-1.5f)*.207f,.056f,.064f);
    text("FIRST SEAL",-.058f,.0027f);
    for(int i=0;i<6;++i){
        const float x=(i-2.5f)*.138f;
        mark(i,x,-.176f,.041f);
        auto label=face; label.p=at(x,0,0);
        gothicLine(mesh,label,runes::glyphs[i].name,-.246f*scale,.021f,.0027f*scale,ink);
    }
}
} // namespace vesper::vr::inscription
