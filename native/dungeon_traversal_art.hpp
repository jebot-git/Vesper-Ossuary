// Moving traversals share the controls renderer's ward material atlas.
#pragma once
#include "controls_art.hpp"
#include "dungeon_layout.hpp"

namespace vesper::vr::traversal_art {
struct Swatch {int tile;Vec3 color;};
constexpr Swatch oak{8,{.48f,.26f,.12f}},ironwork{1,{.24f,.24f,.25f}},
    brass{3,{.76f,.49f,.19f}},steel{9,{.59f,.64f,.63f}},stone{6,{.41f,.38f,.37f}};

inline void mapFaces(WorldMesh& batch,size_t first,Swatch material){
    constexpr float u[]{0,0,1,0,1,1},v[]{0,1,1,0,1,0};
    for(size_t i=first;i<batch.size();++i){
        auto& vertex=batch[i];
        const auto k=(i-first)%6;
        vertex.u=(128*(material.tile%4)+6.5f+115*u[k])/512;
        vertex.v=(128*(material.tile/4)+6.5f+115*v[k])/512;
        vertex.textured=2;
    }
}
inline void block(WorldMesh& batch,Pose frame,Vec3 local,Vec3 half,Swatch material){
    const size_t first=batch.size();
    box(batch,frame,local,half,material.color);
    mapFaces(batch,first,material);
}
inline void beam(WorldMesh& batch,Vec3 a,Vec3 b,float half,Swatch material){
    const size_t first=batch.size();
    rod(batch,a,b,half,material.color);
    mapFaces(batch,first,material);
}
inline Pose frameAt(Vec3 at,Vec3 along){
    // Host geometry uses local +Z down the route and +Y up.
    return {at,iron::angles(std::atan2(along.x,along.z))};
}

inline void drawObstacle(WorldMesh& batch,const dungeon::BodyObstacle& o){
    using dungeon::BodyMove;
    if(o.kind==BodyMove::Walk)return;
    const Pose frame=frameAt(o.center,o.forward);
    auto point=[&](float x,float y,float z){return hands::apply(frame,{x,y,z});};
    const float w=o.halfWidth;
    if(o.kind==BodyMove::Duck){
        // The underside of the iron lintel marks the measured head clearance.
        const float depth=std::max(.018f,o.halfDepth);
        block(batch,frame,{0,o.clearance+.065f,0},{w,.065f,depth},ironwork);
        for(float face:{-depth,depth}){
            for(int i=-2;i<=2;++i){
                const float x=w*i*.35f;
                beam(batch,point(x-.04f,o.clearance+.11f,face),point(x+.015f,o.clearance+.018f,face),.010f,brass);
            }
            for(float x:{-.70f*w,.70f*w})
                beam(batch,point(x,o.clearance+.13f,face),point(x,2.35f,face),.024f,ironwork);
        }
    }else if(o.kind==BodyMove::Hop){
        const float h=o.clearance;
        const float plinth=h-.024f;
        block(batch,frame,{0,plinth*.5f,0},{w,plinth*.5f,o.halfDepth},stone);
        block(batch,frame,{0,h-.012f,0},{w,.012f,o.halfDepth+.003f},brass);
        for(int i=-2;i<=2;++i)
            block(batch,frame,{i*.34f*w,h+.001f,0},{.023f,.002f,o.halfDepth},ironwork);
    }else if(o.kind==BodyMove::Ladder){
        block(batch,frame,{0,o.rise*.5f,.003f},{w,o.rise*.5f,.007f},stone);
        const float gripWidth=o.rungHalfWidth();
        const Vec3 lateral=o.rungAxis();
        const auto first=o.rung(0),last=o.rung(o.rungCount()-1);
        for(float side:{-1.f,1.f}){
            auto offset=lateral*(side*gripWidth);
            beam(batch,first+offset-Vec3{0,.16f,0},last+offset+Vec3{0,.09f,0},.025f,ironwork);
        }
        for(int i=0;i<o.rungCount();++i){
            const auto rung=o.rung(i);
            beam(batch,rung-lateral*gripWidth,rung+lateral*gripWidth,.018f,brass);
        }
    }
}

inline void drawPlatform(WorldMesh& batch,const dungeon::MovingPlatform& p){
    const Pose frame{p.center,{}};
    const float w=p.halfWidth,l=p.halfLength;
    if(p.sideways){
        // Cable ferry. The brass runners leave both boarding ends free.
        block(batch,frame,{0,-.096f,0},{w,.072f,l},ironwork);
        for(int i=0;i<9;++i)
            block(batch,frame,{(i-4)*2*w/9,-.021f,0},{w/9-.002f,.021f,l},oak);
        for(float s:{-1.f,1.f}){
            block(batch,frame,{s*(w-.024f),.002f,0},{.018f,.005f,l},brass);
            block(batch,frame,{s*(w-.043f),-.096f,0},{.040f,.070f,l*.77f},steel);
        }
    }else{
        // A bank of slatted oak drums has a level crown beneath the feet.
        // Rotation follows actual platform travel, so a stopped rider sees
        // stationary cleats and a reversing rider sees them wind back.
        constexpr int drums=5,sides=10;
        const float radius=l/drums;
        const float angle=(p.center.z-p.start.z)/std::max(.001f,radius);
        for(int drum=0;drum<drums;++drum){
            const float z=(drum-2)*2*radius;
            const Vec3 axle=p.center+Vec3{0,-radius*.98f,z};
            for(int i=0;i<sides;++i){
                const float a=angle+2*iron::pi*i/sides;
                const Pose slat{axle,iron::angles(0,a)};
                block(batch,slat,{0,radius*.90f,0},{w,.06f*radius,.284f*radius},i==0?brass:oak);
            }
        }
        for(float s:{-1.f,1.f})
            block(batch,frame,{s*(w-.017f),-.13f,0},{.021f,.055f,l},ironwork);
    }
}
} // namespace vesper::vr::traversal_art
