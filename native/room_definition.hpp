#pragma once
#include "dungeon_layout.hpp"
#include "gothic_label.hpp"
#include <openxr/openxr.h>
#include <cstdio>

namespace vesper::vr {
struct DefinedRoom { dungeon::Playspace area; Pose origin; };
class RoomDefinition {
    std::array<Vec3,3> corners{};
    bool armed=false,redrawHeld=false;
    const char* error="";
public:
    unsigned count=0;
    std::optional<DefinedRoom> result;
    void interrupt(){armed=false;}
    static Pose inNewSpace(Pose old,const XrPosef& newInOld){
        const auto& p=newInOld.position;const auto& q=newInOld.orientation;
        auto inv=hands::inverse({q.x,q.y,q.z,q.w});
        const auto forward=rotate(iron::compose(inv,old.q),{0,0,-1});
        return {rotate(inv,old.p-Vec3{p.x,p.y,p.z}),iron::angles(std::atan2(-forward.x,-forward.z))};
    }
    void rebase(const XrPosef& newInOld){
        for(unsigned i=0;i<count;++i){corners[i]=inNewSpace({corners[i],{}},newInOld).p;corners[i].y=0;}
        if(result && count==3)result=rectangle(corners[0],corners[1],corners[2]);
    }
    static std::optional<DefinedRoom> rectangle(Vec3 a,Vec3 b,Vec3 c){
        a.y=b.y=c.y=0;
        const float width=length(b-a);
        if(!std::isfinite(width) || width<.6f)return {};
        const Vec3 right=(b-a)*(1.f/width),back{-right.z,0,right.x};
        const float signedDepth=iron::dot(c-b,back);
        dungeon::Playspace size{width,std::abs(signedDepth)};
        if(!size.valid())return {};
        return DefinedRoom{size,{(a+b)*.5f+back*(signedDepth*.5f),iron::angles(std::atan2(-right.z,right.x))}};
    }
    static std::optional<Vec3> cursor(const hands::Input& hand){
        const auto& tip=hand.optical[hands::IndexTip];
        if(tip.positionValid)return tip.pose.p;
        if(hand.grip)return hand.grip->p;
        return {};
    }
    static bool pressed(const hands::Input& hand){
        if(!hand.optical[hands::IndexTip].positionValid)return hand.grip && hand.trigger>.65f;
        const auto& thumb=hand.optical[hands::ThumbTip];auto tip=cursor(hand);
        return tip && thumb.positionValid && length(*tip-thumb.pose.p)<.028f;
    }
    static bool grab(const hands::Input& hand){
        const auto& thumb=hand.optical[hands::ThumbTip];const auto& middle=hand.optical[hands::MiddleTip];
        if(thumb.positionValid && middle.positionValid)return length(thumb.pose.p-middle.pose.p)<.035f;
        return hand.grip && hand.squeeze>.75f;
    }
    void sample(const std::array<hands::Input,2>& input){
        const bool redraw=grab(input[0]) && grab(input[1]);
        if(redraw && !redrawHeld){count=0;error="";armed=false;result.reset();}
        redrawHeld=redraw;
        const int h=pressed(input[1])?1:pressed(input[0])?0:-1;
        if(h<0){armed=cursor(input[0]).has_value() || cursor(input[1]).has_value();return;}
        if(!armed || redrawHeld || result)return;
        armed=false;
        auto p=cursor(input[h]);if(!p)return;p->y=0;
        if(count==3){result=rectangle(corners[0],corners[1],corners[2]);return;}
        if(count==1 && (length(*p-corners[0])<.6f || length(*p-corners[0])>64.f)){error="WIDTH OUT OF RANGE";return;}
        if(count==2 && !rectangle(corners[0],corners[1],*p)){error="DEPTH OUT OF RANGE";return;}
        error="";corners[count++]=*p;
    }

    void draw(WorldMesh& mesh,Pose head,const std::array<hands::Input,2>& hands)const{
        mesh.clear();
        constexpr float px=.0029f;
        gothicLine(mesh,head,"DEFINE WALKING AREA",.226f,-.88f,.00365f);
        static constexpr const char* prompt[]={"MARK FIRST CORNER","MARK END OF SAME EDGE","MARK OPPOSITE EDGE","CONFIRM OUTLINED ROOM"};
        gothicLine(mesh,head,prompt[count],.174f,-.88f,px);
        gothicLine(mesh,head,count==3?"TRIGGER TO START":"HOLD HAND ABOVE CORNER",.137f,-.88f,px);
        gothicLine(mesh,head,count==3?"BOTH GRIPS TO REDRAW":"TRIGGER OR INDEX PINCH",.104f,-.88f,px);
        if(*error)gothicLine(mesh,head,error,.066f,-.88f,px);
        const Vec3 gold{.92f,.58f,.14f},green{.1f,.8f,.65f};
        for(auto& hand:hands)if(auto p=cursor(hand)){
            auto ground=*p;ground.y=.012f;
            rod(mesh,*p,ground,.003f,green);box(mesh,{},*p,{.015f,.015f,.015f},green);
        }
        for(unsigned i=0;i<count;++i)box(mesh,{},corners[i],{.035f,.03f,.035f},gold);
        if(count>=2)rod(mesh,corners[0],corners[1],.012f,gold);
        if(count==3){
            auto r=*rectangle(corners[0],corners[1],corners[2]);
            char dimensions[40];
            std::snprintf(dimensions,sizeof(dimensions),"%.2f X %.2f M",r.area.width,r.area.depth);
            gothicLine(mesh,head,dimensions,.066f,-.88f,px);
            const Vec3 offset=r.origin.p*2-corners[0]-corners[1];
            rod(mesh,corners[0],corners[0]+offset,.012f,green);
            rod(mesh,corners[1],corners[1]+offset,.012f,green);
            rod(mesh,corners[0]+offset,corners[1]+offset,.012f,green);
        }
    }
};
}
