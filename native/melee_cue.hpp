#pragma once
#include "gothic_label.hpp"

namespace vesper::vr::melee {
struct Plane {
    Vec3 right,forward,up{0,1,0};
    iron::Quaternion facing;
    explicit Plane(Pose head):right(rotate(head.q,{1,0,0})),forward(rotate(head.q,{0,0,-1})),
        up(rotate(head.q,{0,1,0})),facing(head.q){}
    Plane(Vec3 player,Vec3 opponent){
        Vec3 lane{opponent.x-player.x,0,opponent.z-player.z};
        forward=iron::length(lane)>.001f?iron::unit(lane):Vec3{0,0,-1};
        right={-forward.z,0,forward.x};
        facing=iron::angles(std::atan2(-forward.x,-forward.z));
    }
    Vec3 direction(Vec3 authored)const {
        return right*authored.x+up*authored.y+forward*authored.z;
    }
};

// One stereoscopic, reachable plane for both the luminous instruction and the swept blade test.
inline Vec3 guideCenter(Pose head){
    return hands::apply(head,{0,-.015f,-.60f});
}
// At deep downward pitch the drawn instruction can cross the floor. Give the
// physical blade a low guard outside the body and add a HIGH cue in that pose.
inline Vec3 contactCenter(Pose head,float floor){
    auto contact=guideCenter(head);
    const float low=floor+std::clamp(head.p.y-floor-.03f,.28f,.48f);
    if(contact.y>=low)return contact;
    contact.y=low;
    Vec3 ahead{contact.x-head.p.x,0,contact.z-head.p.z};
    if(iron::length(ahead)<.27f){
        const auto right=rotate(head.q,{1,0,0});
        ahead=iron::unit(ahead,iron::unit(Vec3{right.z,0,-right.x},{0,0,-1}))*.27f;
        contact.x=head.p.x+ahead.x;contact.z=head.p.z+ahead.z;
    }
    return contact;
}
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
inline constexpr Vec3 amber{.65f,.51f,.32f},ice{.65f,.66f,.62f},white{.85f,.80f,.69f};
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
inline void word(WorldMesh& mesh,Vec3 at,const Plane& plane,std::string_view text,float pixel){
    gothicLine(mesh,{at,plane.facing},text,pixel*3,.002f,pixel*.80f,white);
}
// Outer pips count the remaining beats. The centre pip grows into the
// commitment; its backing keeps the last beat visible against lit masonry.
inline void beatAccent(WorldMesh& mesh,Vec3 center,const Plane& plane,float remaining,float pulse){
    const auto at=center+plane.up*.29f;
    const int beats=std::min(3,int(std::ceil(std::max(0.f,remaining))));
    for(int i=0;i<beats;++i){
        const float scale=(i==0?.017f:.012f)*(1.f+.20f*pulse);
        const auto p=at+plane.right*((i-(beats-1)*.5f)*.051f);
        lancet(mesh,p-plane.up*scale,plane.up*(scale*2.f),plane.right*(scale*.59f),i==0?white:ice);
    }
}
inline void guard(WorldMesh& mesh,Vec3 center,Vec3 axis,const Plane& plane,float until,bool blocked,bool aligned=false,bool raised=false){
    const Vec3 across=iron::unit(iron::cross(plane.forward,axis));
    const Vec3 color=blocked?ice:amber;
    for(float sign:{-1.f,1.f}){
        const auto end=center+axis*(sign*.22f);
        // The faceted guard rail already spans the accepted axis. Leave its
        // centre clear and mark only the ends and the converging timing pips.
        stroke(mesh,end-across*.034f,end+across*.034f,.005f,color);
        lancet(mesh,end,axis*(sign*.052f),across*.031f,color);
        const auto beat=center+across*(sign*(.037f+.12f*until));
        lancet(mesh,beat+across*(sign*.038f),across*(-sign*.053f),axis*.031f,aligned?ice:white);
    }
    word(mesh,center-plane.up*(.073f+std::abs(iron::dot(axis,plane.up))*.235f),plane,
         blocked?"PARRY":aligned?"HOLD":raised?"BLOCK HIGH":"BLOCK",.0045f);
}
inline void arrow(WorldMesh& mesh,Vec3 center,Vec3 direction,Vec3 across,float size,Vec3 color){
    // Open pointed arch: its finial and symmetrical shoulders indicate the
    // signed direction while leaving the middle clear for the tracked blade.
    const auto tip=center+direction*size;
    const auto neck=center+direction*(size*.22f);
    const float width=std::clamp(size*.025f,.0028f,.006f);
    stroke(mesh,center-direction*size,neck,width,color);
    for(float side:{-1.f,1.f}){
        const auto shoulder=center-direction*(size*.10f)+across*(side*size*.45f);
        const auto crown=center+direction*(size*.56f)+across*(side*size*.28f);
        stroke(mesh,neck,shoulder,width,color);
        stroke(mesh,shoulder,crown,width,color);
        stroke(mesh,crown,tip,width,color);
        lancet(mesh,shoulder,across*(side*size*.13f),direction*(size*.065f),white);
    }
}
inline void counter(WorldMesh& mesh,Vec3 center,Vec3 direction,const Plane& plane,bool raised=false){
    if(iron::dot(direction,plane.forward)>.95f){
        for(int i=0;i<3;++i){
            const auto c=center+direction*((i-1)*.085f);
            const float size=.133f-.039f*i;
            // Pointed ogive ring, left open to preserve the depth cue.
            const Vec3 r=plane.right*size,up=plane.up*size;
            for(float sign:{-1.f,1.f}){
                const auto side=c+r*sign,shoulder=c+r*(sign*.78f)+up*.42f;
                stroke(mesh,c-up,side,.010f,ice);stroke(mesh,side,shoulder,.010f,ice);
                stroke(mesh,shoulder,c+up,.010f,ice);
            }
        }
        word(mesh,center-plane.up*.175f,plane,raised?"THRUST HIGH":"THRUST",.007f);
    }else{
        arrow(mesh,center,direction,iron::unit(iron::cross(plane.forward,direction)),.235f,ice);
        word(mesh,center-plane.up*(.095f+std::abs(iron::dot(direction,plane.up))*.205f),plane,raised?"CUT HIGH":"CUT",.007f);
    }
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
inline void evade(WorldMesh& mesh,Vec3 center,const Plane& plane,float until,float progress,bool dodged,Vec3 physicalSide){
    // Project the locked dodge direction into the current view. If the player
    // turns to look along the lane, show the depth instruction instead.
    Vec3 axis=plane.right*iron::dot(physicalSide,plane.right)+plane.up*iron::dot(physicalSide,plane.up);
    const bool depth=iron::length(axis)<.55f;
    axis=depth?plane.up*(iron::dot(physicalSide,plane.forward)>=0?1.f:-1.f):iron::unit(axis);
    const auto across=iron::unit(iron::cross(axis,plane.forward));
    const Vec3 tint=std::abs(progress)>=1?ice:amber;
    for(float sign:{-1.f,1.f}){
        const Vec3 jamb=center+axis*(sign*.125f);
        stroke(mesh,jamb-across*.043f,jamb+across*.043f,.005f,tint);
        arrow(mesh,center+axis*(sign*(.162f+.018f*(1-until))),axis*sign,across,.058f,tint);
    }
    const auto pin=center+axis*(.125f*progress);
    lancet(mesh,pin+across*.020f,across*.034f,axis*.018f,tint);
    lancet(mesh,pin-across*.020f,across*(-.034f),axis*.018f,tint);
    word(mesh,center-plane.up*(.103f+.15f*std::abs(iron::dot(axis,plane.up))),plane,
        dodged?"EVADED":std::abs(progress)>=1?"CLEAR":depth?"LEAN IN OR BACK":"DODGE",.0062f);
}
}
