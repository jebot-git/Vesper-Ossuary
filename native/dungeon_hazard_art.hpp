// Animated obstacle meshes shared by active rooms and adjacent vistas.
#pragma once
#include "dungeon_hazards.hpp"
#include "controls_art.hpp"
namespace vesper::vr::traversal_art {
inline void drawHazard(WorldMesh& mesh,const dungeon::Hazard& hazard,const dungeon::HazardState& hazardState){
        // Explicitly orient local +Z along hazard.forward, +Y strictly world-up,
        // and +X along hazard.right() so traps never flip or drift off-axis.
        const auto q=iron::angles(std::atan2(hazard.forward.x,hazard.forward.z));
        const Pose frame{hazard.center,q};
        const float swing=hazard.swing(hazardState.time);
        const bool active=hazard.active(hazardState.time);
        const Vec3 bronze{.35f,.19f,.07f},ironColor{.21f,.23f,.24f},steel{.74f,.78f,.82f},warning{.92f,.35f,.035f};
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
            // Ceiling-anchored gantry beam + central pivot housing at y = 2.25m,
            // with a rigid arm and broad crescent axe blade swinging along a true
            // circular pendulum arc perpendicular to travel (facing +-Z).
            const float pivotY=hazard.pendulumAnchorY();
            box(mesh,frame,{0,pivotY+.03f,0},{w,.055f,.085f},ironColor);
            box(mesh,frame,{0,pivotY-.01f,0},{.11f,.095f,.11f},bronze);
            const float angle=hazard.pendulumAngle(hazardState.time);
            const Vec3 pivot{0,pivotY,0};
            const Vec3 bob=hazard.pendulumBobLocal(hazardState.time);
            const Vec3 downArm{std::sin(angle),-std::cos(angle),0.f};
            const Vec3 tang{std::cos(angle),std::sin(angle),0.f};
            rod(mesh,hands::apply(frame,pivot),hands::apply(frame,bob),.036f,ironColor);
            // Heavy bronze collar joining the pendulum shaft to the crescent blade.
            const Vec3 collarTop=bob-downArm*.22f,collarBot=bob+downArm*.04f;
            rod(mesh,hands::apply(frame,collarTop),hands::apply(frame,collarBot),.058f,bronze);
            // Broad double-faced crescent guillotine blade oriented perpendicular to travel.
            const Vec3 backL=bob-downArm*.18f-tang*.26f,backR=bob-downArm*.18f+tang*.26f;
            const Vec3 tipL=bob+downArm*.22f-tang*.34f,tipR=bob+downArm*.22f+tang*.34f;
            const Vec3 edgeMid=bob+downArm*.32f;
            for(float face:{-.032f,.032f}){
                const Vec3 spine=bob+Vec3{0,0,face};
                facet(backL,backR,spine,bronze);
                facet(backL,spine,tipL,ironColor);
                facet(spine,backR,tipR,ironColor);
                facet(tipL,spine,edgeMid,steel);
                facet(spine,tipR,edgeMid,steel);
            }
            break;
        }
        case dungeon::HazardKind::FlameJets: {
            // Full wall-to-wall iron/bronze grate + tall roaring flame columns
            // (~1.75-2.00m high when active) obstructing the passage height.
            box(mesh,frame,{0,.022f,0},{w,.022f,.13f},ironColor);
            const float span=std::max(0.f,w-.11f);
            const int count=std::max(4,int(std::ceil((2.f*w)/.30f)));
            for(int i=0;i<count;++i){
                const float u=count>1?(2.f*float(i)/(count-1)-1.f):0.f;
                const float x=u*span,beat=std::sin(hazardState.time*14+i*2);
                box(mesh,frame,{x,.048f,0},{.092f,.032f,.095f},bronze);
                const float height=active?1.84f+.16f*beat:.24f+.04f*beat;
                const float sway=active?.075f*beat:.015f*beat;
                spire({x,.075f,0},{x+sway,height+.075f,.018f},active?.21f:.058f,{.98f,.20f,.02f});
                spire({x,.080f,-.025f},{x-sway*.5f,height*.78f+.080f,-.025f},active?.13f:.034f,{1.f,.56f,.06f});
                spire({x,.085f,.020f},{x+sway*.3f,height*.52f+.085f,.020f},active?.075f:.020f,{1.f,.88f,.32f});
            }
            break;
        }
        case dungeon::HazardKind::SpikePress: {
            // Full ceiling-to-floor crushing iron press spanning the passage width:
            // side guide columns, overhead press housing, slamming spiked platen,
            // and tall interlocking floor spikes (~1.75-2.25m visual obstruction).
            box(mesh,frame,{0,.022f,0},{w,.022f,.12f},ironColor);
            box(mesh,frame,{0,2.22f,0},{w,.065f,.14f},ironColor);
            for(float side:{-1.f,1.f}){
                const float railX=side*std::max(.08f,w-.05f);
                box(mesh,frame,{railX,1.12f,0},{.05f,1.12f,.085f},bronze);
            }
            const float platenY=active?1.08f:2.04f;
            const float platenHalfW=std::max(.12f,w-.07f);
            box(mesh,frame,{0,platenY,0},{platenHalfW,.075f,.115f},ironColor);
            // Piston rods connecting ceiling housing to the crushing platen.
            for(float side:{-.55f,.55f})
                rod(mesh,hands::apply(frame,{side*platenHalfW,2.20f,0}),hands::apply(frame,{side*platenHalfW,platenY+.06f,0}),.032f,bronze);
            const float span=std::max(0.f,w-.10f);
            const int count=std::max(5,int(std::ceil((2.f*w)/.22f)));
            for(int i=0;i<count;++i){
                const float u=count>1?(2.f*float(i)/(count-1)-1.f):0.f;
                const float x=u*span;
                box(mesh,frame,{x,.034f,0},{.065f,.018f,.080f},bronze);
                // Rising floor spikes + descending press spikes interlock when active.
                spire({x,.048f,0},{x,active?1.72f:.14f,0},.062f,steel);
                spire({x,platenY-.070f,0},{x,active?.16f:1.78f,0},.058f,steel);
            }
            break;
        }
        case dungeon::HazardKind::NarrowLedge: {
            // Full-lane crossing bridge deck with underside iron girder,
            // bright warning kerbs, end abutments, and pit support piers.
            box(mesh,frame,{0,.015f,0},{.22f,.015f,l},bronze);
            box(mesh,frame,{0,-.045f,0},{.18f,.045f,l},ironColor);
            for(float side:{-1.f,1.f})box(mesh,frame,{side*.235f,.04f,0},{.015f,.035f,l},warning);
            for(float end:{-1.f,1.f})box(mesh,frame,{0,-.01f,end*l},{.26f,.035f,.045f},ironColor);
            box(mesh,frame,{0,-.75f,0},{.08f,.70f,.08f},ironColor);
            if(l>.85f){
                for(float end:{-1.f,1.f})
                    box(mesh,frame,{0,-.75f,end*l*.60f},{.07f,.70f,.07f},ironColor);
            }
            break;
        }
        }
    }
}
