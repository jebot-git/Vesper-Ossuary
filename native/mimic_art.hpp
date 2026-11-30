// The encounter and the studio portrait share the same timber body and hinged jaw.
#pragma once
#include "controls_art.hpp"

namespace vesper::vr::mimic_art {

constexpr int woodTile=8,ironTile=1,fleshTile=5;
constexpr Vec3 timber{.48f,.32f,.22f}, ironBand{.32f,.30f,.29f}, brassStud{.66f,.49f,.29f};
constexpr Vec3 gum{.46f,.19f,.20f}, bone{.84f,.77f,.64f};

inline void quad(WorldMesh& mesh,Vec3 a,Vec3 b,Vec3 c,Vec3 d,Vec3 color,int tile){
    const float left=(tile%4+.05f)/4,top=(tile/4+.05f)/4,span=.9f/4;
    const std::array<iron::WorldVertex,4> corners{{
        {a,color,left,top+span,2},{b,color,left+span,top+span,2},
        {c,color,left+span,top,2},{d,color,left,top,2}}};
    for(int i:{0,1,2,0,2,3})mesh.push_back(corners[i]);
}

inline void fang(WorldMesh& mesh,Vec3 root,float width,float rise){
    const auto tip=root+Vec3{width*.23f,rise,-std::abs(rise)*.26f};
    const auto left=root+Vec3{-width,0,0},right=root+Vec3{width*.78f,0,0};
    const auto ridge=root+Vec3{0,0,width*.85f},back=root-Vec3{0,0,width*.7f};
    for(auto p:{left,ridge,tip})mesh.push_back({p,bone});
    for(auto p:{ridge,right,tip})mesh.push_back({p,bone*.83f});
    for(auto p:{right,back,tip,back,left,tip})mesh.push_back({p,bone*.62f});
}

inline WorldMesh body(){
    WorldMesh m;
    box(m,{}, {0,.18f,0},{.26f,.113f,.177f},{.14f,.095f,.083f});
    for(int i=0;i<3;++i){
        const float bottom=.085f+i*.067f,top=bottom+.064f;
        const auto oak=timber*(1.f-.07f*(i%2));
        for(float side:{-1.f,1.f}){
            const float z=side*.181f,x=side*.264f;
            quad(m,{-.26f,bottom,z},{.26f,bottom,z},{.26f,top,z},{-.26f,top,z},oak,woodTile);
            quad(m,{x,bottom,-.18f},{x,bottom,.18f},{x,top,.18f},{x,top,-.18f},oak,woodTile);
        }
    }
    // Riveted hoops continue around the lid. A Gothic hasp bridges the central board.
    for(float x:{-.204f,.204f}){
        for(float z:{-.184f,.184f}){
            box(m,{}, {x,.184f,z},{.016f,.107f,.006f},ironBand);
            for(float y:{.102f,.197f,.269f})
                box(m,{}, {x,y,z*1.043f},{.006f,.006f,.003f},brassStud);
        }
    }
    box(m,{}, {0,.249f,.188f},{.034f,.032f,.009f},brassStud);
    box(m,{}, {0,.249f,.201f},{.006f,.013f,.003f},{.13f,.095f,.074f});
    for(float sign:{-1.f,1.f}){
        rod(m,{0,.196f,.194f},{sign*.064f,.148f,.194f},.004f,brassStud);
        rod(m,{sign*.064f,.148f,.194f},{sign*.103f,.164f,.194f},.003f,brassStud);
    }
    // Recess the mouth behind the gums. Upper and lower teeth interlock as the jaw closes.
    box(m,{}, {0,.296f,0},{.245f,.016f,.17f},{.10f,.045f,.06f});
    box(m,{}, {0,.307f,.157f},{.248f,.012f,.020f},gum);
    for(int i=-4;i<=4;++i)
        fang(m,{i*.049f,.317f,.166f},.012f,i%3==0?.056f:.039f);
    for(float side:{-1.f,1.f}){
        box(m,{}, {side*.16f,.276f,.192f},{.032f,.016f,.007f},ironBand);
        box(m,{}, {side*.16f,.279f,.202f},{.014f,.007f,.004f},{.74f,.28f,.20f});
        // Brass-toed claw feet lift the coffer clear of the floor.
        for(float z:{-.12f,.13f}){
            const auto knee=Vec3{side*.275f,.106f,z};
            const auto toe=Vec3{side*.297f,.026f,z+.046f};
            rod(m,{side*.23f,.10f,z},knee,.019f,ironBand);
            rod(m,knee,toe,.013f,ironBand);
            rod(m,toe,toe+Vec3{side*.017f,-.013f,.035f},.009f,brassStud);
        }
    }
    return m;
}

inline WorldMesh lid(){
    WorldMesh m;
    // Vault springing from the hinge, closed with endboards under the hoops.
    constexpr std::array<Vec3,6> arch{{{0,.006f,-.025f},{0,.067f,-.018f},{0,.103f,.088f},
                                       {0,.103f,.226f},{0,.066f,.321f},{0,.006f,.353f}}};
    constexpr Vec3 end{.269f,0,0};
    for(size_t i=1;i<arch.size();++i){
        const auto a=arch[i-1],b=arch[i];
        quad(m,a-end,a+end,b+end,b-end,timber*(.93f+.07f*(i%2)),woodTile);
        for(float side:{-1.f,1.f}){
            const auto x=end*side;
            quad(m,{x.x,.001f,a.z},{x.x,.001f,b.z},b+x,a+x,timber*.88f,woodTile);
            const auto lift=Vec3{0,.0025f,0};
            const auto hoop=Vec3{side*.204f,0,0}+lift,half=Vec3{.017f,0,0};
            quad(m,a+hoop-half,a+hoop+half,b+hoop+half,b+hoop-half,ironBand,ironTile);
        }
    }
    quad(m,arch.front()-end,arch.back()-end,arch.back()+end,arch.front()+end,{.27f,.13f,.13f},fleshTile);
    for(float x:{-.204f,.204f})
        box(m,{}, {x,.042f,.338f},{.015f,.022f,.007f},brassStud);
    box(m,{}, {0,.011f,.343f},{.031f,.030f,.006f},ironBand);
    for(int i=-4;i<4;++i)
        fang(m,{(i+.5f)*.049f,.004f,.317f},.013f,i==-4 || i==3?-.069f:-.041f);
    return m;
}

inline void draw(WorldMesh& mesh,Pose pose,double seconds){
    static const WorldMesh base=body(),cover=lid();
    const float jaw=seconds>=0?.20f+.16f*std::sin(float(seconds)*5.f):.08f;
    const Pose hinge{hands::apply(pose,{0,.34f,-.16f}),iron::compose(pose.q,hands::axisAngle({1,0,0},-jaw))};
    auto append=[&](const WorldMesh& model,Pose frame){
        for(auto vertex:model){
            vertex.position=hands::apply(frame,vertex.position);
            mesh.push_back(vertex);
        }
    };
    append(base,pose);append(cover,hinge);
}
} // namespace vesper::vr::mimic_art
