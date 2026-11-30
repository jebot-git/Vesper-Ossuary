// Animated obstacle meshes shared by active rooms and adjacent vistas.
#pragma once
#include "dungeon_hazards.hpp"
#include "controls_art.hpp"
namespace vesper::vr::traversal_art {
inline void drawHazard(WorldMesh& mesh,const dungeon::Hazard& hazard,const dungeon::HazardState& hazardState){
        const auto q=hands::align({0,0,1},hazard.forward);
        const Pose frame{hazard.center,q};
        const float swing=hazard.swing(hazardState.time);
        const bool active=hazard.active(hazardState.time);
        const Vec3 bronze{.35f,.19f,.07f},ironColor{.21f,.23f,.24f},warning{.92f,.35f,.035f};
        const float w=hazard.halfWidth,l=hazard.halfLength;
        auto facet=[&](Vec3 a,Vec3 b,Vec3 c,Vec3 tint){
            for(auto p:{a,b,c})mesh.push_back({hands::apply(frame,p),tint,.16f,.34f,0});
        };
        // A four-sided tapered solid gives the trap a silhouette from either approach.
        auto spire=[&](Vec3 base,Vec3 tip,float radius,Vec3 tint){
            const std::array<Vec3,4> corners{{{radius,0,0},{0,0,radius},{-radius,0,0},{0,0,-radius}}};
            for(int i=0;i<4;++i)
                facet(base+corners[i],base+corners[(i+1)%4],tip,tint*(.72f+.09f*i));
        };
        switch(hazard.kind){
        case dungeon::HazardKind::ShiftingFloor:
            for(int i=-1;i<=1;++i)box(mesh,frame,{i*w*.6f+swing*.07f,.014f,0},{w*.28f,.014f,l},bronze);
            break;
        case dungeon::HazardKind::CrumblingFloor: {
            const float drop=hazardState.drop;
            for(int i=-1;i<=1;++i)box(mesh,frame,{i*w*.6f,.02f-drop,0},{w*.28f,.018f,l},bronze);
            break;
        }
        case dungeon::HazardKind::SwingingBlade: {
            const float x=swing*w*.78f;
            rod(mesh,hands::apply(frame,{0,2.45f,0}),hands::apply(frame,{x,1.05f,0}),.025f,ironColor);
            const Vec3 heel{x-.17f,1.08f,0},toe{x+.17f,1.08f,0};
            const Vec3 low{x-.15f,.68f,0},high{x+.17f,.83f,0};
            for(float face:{-.025f,.025f}){
                const Vec3 ridge{x,.97f,face};
                facet(heel,toe,ridge,bronze);
                facet(heel,ridge,low,ironColor);
                facet(ridge,toe,high,ironColor);
                facet(low,ridge,high,{.68f,.72f,.77f});
            }
            break;
        }
        case dungeon::HazardKind::FlameJets:
            for(int i=-1;i<=1;++i){
                const float x=i*w*.65f,beat=std::sin(hazardState.time*14+i*2);
                box(mesh,frame,{x,.018f,0},{.085f,.018f,.075f},bronze);
                const float height=active?.73f+.12f*beat:.065f;
                spire({x,.036f,0},{x+.066f*beat*height,height+.036f,.014f},active?.11f:.039f,{1,.22f,.025f});
                spire({x,.041f,-.03f},{x-.023f,height*.68f+.04f,-.032f},active?.055f:.019f,{1,.73f,.16f});
            }
            break;
        case dungeon::HazardKind::SpikePress:
            for(int i=-2;i<=2;++i){
                const float x=i*w*.38f;
                box(mesh,frame,{x,.012f,0},{.063f,.012f,.072f},bronze);
                spire({x,.024f,0},{x,active?.39f:.052f,0},.046f,{.72f,.70f,.58f});
            }
            break;
        case dungeon::HazardKind::NarrowLedge:
            box(mesh,frame,{0,.015f,0},{.22f,.015f,l},bronze);
            for(float side:{-1.f,1.f})box(mesh,frame,{side*.25f,.04f,0},{.015f,.035f,l},warning);
            break;
        }
    }
}
