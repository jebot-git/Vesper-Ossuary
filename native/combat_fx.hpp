#pragma once
#include "controls_art.hpp"
#include <string_view>

namespace vesper::vr::combatfx {
enum class Accent { Edge, Point, Blunt, Parry, Counter, Cast };
inline Accent accent(std::string_view kind){
    if(kind=="player_parry" || kind=="intercept_spark" || kind=="player_catch")return Accent::Parry;
    if(kind=="player_blunt" || kind=="stagger_break")return Accent::Blunt;
    if(kind=="player_point" || kind=="player_shot" || kind=="weakpoint_hit")return Accent::Point;
    if(kind=="player_counter" || kind=="counter_open")return Accent::Counter;
    if(kind=="player_cast" || kind=="player_loose" || kind=="player_focus")return Accent::Cast;
    return Accent::Edge;
}
inline constexpr Vec3 amber{.65f,.51f,.32f}, ice{.65f,.66f,.62f}, white{.85f,.80f,.69f};
inline void stroke(WorldMesh& mesh,Vec3 a,Vec3 b,float radius,Vec3 colour){
    const auto first=mesh.size(); rod(mesh,a,b,radius,colour);
    for(size_t i=first;i<mesh.size();++i)mesh[i].textured=3;
}
inline void basis(Vec3 axis,Vec3& forward,Vec3& right,Vec3& up){
    forward=iron::unit(axis,{0,0,-1});
    right=iron::unit(iron::cross(forward,std::abs(forward.y)<.9f?Vec3{0,1,0}:Vec3{1,0,0}),{1,0,0});
    up=iron::unit(iron::cross(right,forward),{0,1,0});
}
// Incoming silhouettes face the tracked head centre, including on crossing
// trajectories. Both eyes share the geometry. The tail follows the flight path.
inline void projectile(WorldMesh& mesh,Vec3 center,Vec3 velocity,float diameter,float age,
                       bool catchable,std::string_view kind="hazard",float power=12.f,Vec3 towardViewer={}){
    Vec3 f,r,u; basis(velocity,f,r,u);
    const float distance=iron::length(towardViewer);
    const bool incoming=(kind=="catch" || kind=="hazard") && distance>.0001f;
    if(incoming){
        Vec3 face;
        basis(towardViewer,face,r,u);
    }
    const float size=std::clamp(diameter*.5f,.045f,.24f);
    // A crossing bolt can pass centimetres from the visor. Keep its centre
    // on the collision path while leaving the neighbouring lanes readable.
    const float s=incoming?std::min(size,std::max(.028f,distance*.18f)):size;
    const float w=std::clamp(.006f+power*.00020f,.006f,.012f)*(s/size);
    const Vec3 colour=catchable?ice:amber;
    auto line=[&](Vec3 a,Vec3 b){stroke(mesh,center+a,center+b,w,colour);};
    if(kind=="catch"){
        for(float sign:{-1.f,1.f}){
            line(u*s,r*(sign*s)); line(r*(sign*s),u*-1.f*s);
        }
    }else if(kind=="return"){
        for(float z:{-.25f,.22f})for(float sign:{-1.f,1.f})
            line(f*(s*z)+r*(sign*s*.70f)-u*s*.45f,f*(s*z)+u*s*.55f);
    }else if(kind=="shot" || kind=="rune"){
        const float extension=kind=="rune"?2.5f:1.45f;
        line(f*-1.f*s*extension,f*s); line(f*s,r*s*.36f); line(f*s,r*-1.f*s*.36f);
        line(u*s*.50f,u*-1.f*s*.50f);
    }else{
        for(float sign:{-1.f,1.f})line(r*(sign*s*.65f)-u*s*.65f,r*-1.f*(sign*s*.65f)+u*s*.65f);
        line(r*-1.f*s*.75f,u*-1.f*s*.80f);line(u*-1.f*s*.80f,r*s*.75f);
    }
    const float speed=iron::length(velocity);
    for(int i=1;i<=2;++i){
        const float pulse=.75f+.25f*std::sin(age*8.f-i*.8f);
        const auto c=center-f*(s*(1.f+i*std::clamp(.3f+speed*.025f,.35f,.7f)));
        stroke(mesh,c-r*(s*.22f*pulse),c+r*(s*.22f*pulse),w*.5f,colour);
    }
}
inline void impact(WorldMesh& mesh,Vec3 at,Vec3 axis,float age,float duration,
                   std::string_view kind,float power=12.f,float speed=3.f){
    if(duration<=0 || age>=duration)return;
    Vec3 f,r,u; basis(axis,f,r,u);
    const float t=std::clamp(age/duration,0.f,1.f);
    const auto shape=accent(kind);
    const bool parry=shape==Accent::Parry, blunt=shape==Accent::Blunt, point=shape==Accent::Point;
    const Vec3 colour=parry?ice:amber;
    const float radius=(.045f+.11f*std::sin(t*iron::pi*.8f))*std::clamp(.8f+power*.015f,.8f,1.4f);
    const float width=.006f*(1.f-.65f*t);
    auto line=[&](Vec3 a,Vec3 b){stroke(mesh,at+a,at+b,width,colour);};
    if(parry){
        line(r*-1.f*radius,r*radius); line(r*-1.f*radius-u*radius*.4f,r*-1.f*radius+u*radius*.4f);
        line(r*radius-u*radius*.4f,r*radius+u*radius*.4f);
    }else if(shape==Accent::Counter){
        for(float sign:{-1.f,1.f}){line(f*-1.f*radius*.6f+r*(sign*radius*.55f),f*radius);line(f*radius,r*(sign*radius*.32f));}
    }else if(shape==Accent::Cast){
        for(float sign:{-1.f,1.f}){line(u*radius,r*(sign*radius));line(r*(sign*radius),u*-1.f*radius);}
    }else if(blunt){
        for(int i=0;i<4;++i){const float a=iron::pi*.5f*i;const Vec3 d=r*std::cos(a)+u*std::sin(a);line(d*radius*.55f,d*radius);}
    }else if(point){
        line(f*-1.f*radius*(1.f+std::min(speed*.05f,.5f)),f*radius);line(f*radius,r*radius*.4f);line(f*radius,r*-1.f*radius*.4f);
    }else{
        line(f*-1.f*radius-r*radius*.22f,f*radius+r*radius*.22f);
        line(f*-1.f*radius+r*radius*.08f,f*radius+r*radius*.52f);
    }
}
}
