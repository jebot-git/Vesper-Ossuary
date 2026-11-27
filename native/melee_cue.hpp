#pragma once
#include "controls_art.hpp"

namespace vesper::vr::melee {
struct Plane {
    Vec3 right,forward;
    Plane(Vec3 player,Vec3 opponent){
        Vec3 lane{opponent.x-player.x,0,opponent.z-player.z};
        forward=iron::length(lane)>.001f?iron::unit(lane):Vec3{0,0,-1};
        right={-forward.z,0,forward.x};
    }
    Vec3 direction(Vec3 authored)const {
        return right*authored.x+Vec3{0,authored.y,0}+forward*authored.z;
    }
};

inline bool meetsGuard(Vec3 center,Vec3 axis,Vec3 a,Vec3 b,float radius,float toleranceDegrees){
    const auto segment=b-a;
    const float squared=iron::dot(segment,segment);
    if(squared<.000001f)return false;
    const float t=std::clamp(iron::dot(center-a,segment)/squared,0.f,1.f);
    return iron::length(center-(a+segment*t))<=radius &&
        std::abs(iron::dot(iron::unit(segment),axis))>=std::cos(toleranceDegrees*iron::pi/180);
}

// Solid emissive strokes occupy one position shared by both eyes.
inline void stroke(WorldMesh& mesh,Vec3 a,Vec3 b,float radius,Vec3 color){
    auto first=mesh.size();
    rod(mesh,a,b,radius,color);
    for(;first<mesh.size();++first)mesh[first].textured=3;
}
inline constexpr Vec3 amber{1.f,.49f,.075f},ice{.15f,1.f,.87f},white{1.f,.93f,.76f};
// A four-facet piece of leaded glass. The long point and cut shoulders
// form a lancet that stays legible when the chamber is very dark.
inline void lancet(WorldMesh& mesh,Vec3 base,Vec3 length,Vec3 halfWidth,Vec3 glass){
    const auto lead=halfWidth*1.22f;
    const auto shoulder=base+length*.32f;
    for(auto p:{base-length*.08f,shoulder-lead,base+length*1.10f,
                base-length*.08f,base+length*1.10f,shoulder+lead})
        mesh.push_back({p,{.055f,.030f,.075f},0,0,3});
    const auto tip=base+length,left=base+length*.32f-halfWidth,right=base+length*.32f+halfWidth;
    const auto ridge=base+length*.40f;
    for(auto p:{base,left,ridge,left,tip,ridge})mesh.push_back({p,glass,0,0,3});
    for(auto p:{base,ridge,right,right,ridge,tip})mesh.push_back({p,white,0,0,3});
}
inline void guard(WorldMesh& mesh,Vec3 center,Vec3 axis,const Plane& plane,float until,bool blocked){
    const Vec3 across=iron::unit(iron::cross(plane.forward,axis));
    const Vec3 color=blocked?ice:amber;
    stroke(mesh,center-axis*.17f,center+axis*.17f,.010f,color);
    for(float sign:{-1.f,1.f}){
        const auto end=center+axis*(sign*.17f);
        lancet(mesh,end-axis*(sign*.018f),axis*(sign*.056f),across*.022f,color);
        for(float flank:{-1.f,1.f})
            lancet(mesh,end-axis*(sign*.04f),across*(flank*.033f)+axis*(sign*.014f),axis*.010f,color);
        const auto beat=center+across*(sign*(.016f+.11f*until));
        lancet(mesh,beat+across*(sign*.023f),across*(-sign*.035f),axis*.025f,white);
    }
}
inline void arrow(WorldMesh& mesh,Vec3 center,Vec3 direction,Vec3 across,float size,Vec3 color){
    const auto tip=center+direction*size;
    stroke(mesh,center-direction*size,tip,.009f,color);
    lancet(mesh,tip-direction*(size*.83f),direction*(size*.83f),across*(size*.33f),color);
    for(float sign:{-1.f,1.f}){
        const auto barb=tip-direction*(size*.63f)+across*(size*.41f*sign);
        stroke(mesh,tip,barb,.006f,color);
        lancet(mesh,barb,direction*(-size*.23f),across*(size*.07f),color);
    }
}
inline void counter(WorldMesh& mesh,Vec3 center,Vec3 direction,const Plane& plane){
    if(iron::dot(direction,plane.forward)>.95f){
        // Nested diamonds converge into the body along the required thrust.
        for(int i=0;i<3;++i){
            const auto c=center+direction*((i-1)*.085f);
            const float size=.093f-.028f*i;
            const Vec3 r=plane.right*size,up{0,size,0};
            stroke(mesh,c+r,c+up,.007f,ice);stroke(mesh,c+up,c-r,.007f,ice);
            stroke(mesh,c-r,c-up,.007f,ice);stroke(mesh,c-up,c+r,.007f,ice);
            if(i==0)lancet(mesh,c+up,up*.44f,r*.17f,ice);
        }
    }else arrow(mesh,center,direction,iron::unit(iron::cross(plane.forward,direction)),.14f,ice);
}
inline void volley(WorldMesh& mesh,Vec3 socket,const Plane& plane,float until){
    // Three lancets share a sill around the visible muzzle. The side aisles
    // pull inward as the volley approaches its release frame.
    const Vec3 up{0,1,0};
    const float span=.072f+.035f*until;
    for(int side:{-1,0,1}){
        const auto foot=socket+plane.right*(span*side)+up*.035f;
        const Vec3 rise=up*(side?.10f:.15f)+plane.right*(side*.018f);
        lancet(mesh,foot,rise,plane.right*.026f,amber);
    }
    stroke(mesh,socket-plane.right*span+up*.027f,socket+plane.right*span+up*.027f,.005f,amber);
}
inline void weakpoint(WorldMesh& mesh,Vec3 center,const Plane& plane,float beat){
    const Vec3 up{0,1,0};
    const float width=.12f+.012f*beat,height=width*1.38f;
    for(float sign:{-1.f,1.f}){
        const auto side=center+plane.right*(sign*width);
        for(float vertical:{-1.f,1.f}){
            const auto join=side+up*(vertical*height*.35f);
            stroke(mesh,side,join,.006f,ice);
            stroke(mesh,join,center+up*(vertical*height)+plane.right*(sign*.02f),.006f,ice);
        }
        lancet(mesh,side,plane.right*(sign*.045f),up*.014f,ice);
    }
}
inline void evade(WorldMesh& mesh,Vec3 center,const Plane& plane,float until){
    for(float sign:{-1.f,1.f})
        arrow(mesh,center+plane.right*(sign*(.09f+.035f*(1-until))),
              plane.right*sign,{0,1,0},.068f,amber);
}
}
