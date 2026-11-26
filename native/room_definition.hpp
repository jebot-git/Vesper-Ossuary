#pragma once
#include "dungeon_layout.hpp"
#include "controls_art.hpp"
#include <cstdio>

namespace vesper::vr {
struct DefinedRoom { dungeon::Playspace area; Pose origin; };
class RoomDefinition {
    std::array<Vec3,3> corners{};
    bool armed=false,menuHeld=false;
    const char* error="";
public:
    unsigned count=0;
    std::optional<DefinedRoom> result;
    void interrupt(){armed=false;}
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
    void sample(const std::array<hands::Input,2>& input){
        if(input[0].menuDown && !menuHeld){count=0;error="";armed=false;result.reset();}
        menuHeld=input[0].menuDown;
        const int h=pressed(input[1])?1:pressed(input[0])?0:-1;
        if(h<0){armed=cursor(input[0]).has_value() || cursor(input[1]).has_value();return;}
        if(!armed || menuHeld || result)return;
        armed=false;
        auto p=cursor(input[h]);if(!p)return;p->y=0;
        if(count==3){result=rectangle(corners[0],corners[1],corners[2]);return;}
        if(count==1 && (length(*p-corners[0])<.6f || length(*p-corners[0])>64.f)){error="WIDTH OUT OF RANGE";return;}
        if(count==2 && !rectangle(corners[0],corners[1],*p)){error="DEPTH OUT OF RANGE";return;}
        error="";corners[count++]=*p;
    }

    // A small bitmap alphabet in headset space stays independent of desktop fonts.
    static void line(WorldMesh& mesh,Pose frame,std::string_view words,float y){
        static constexpr const char* glyphs[]={
            "0E111F1111","1E111E111E","0F1010100F","1E1111111E","1F101E101F","1F101E1010",
            "0F1013110F","11111F1111","0E0404040E","010101110E","11121C1211","101010101F",
            "111B151111","1119151311","0E1111110E","1E111E1010","0E1111150F","1E111E1211",
            "0F100E011E","1F04040404","111111110E","1111110A04","1111151B11","110A040A11",
            "110A040404","1F0204081F"};
        static constexpr const char* digits[]={"0E1315150E","040C04040E","0E1102041F","1E010E011E","12121F0202","1F101E011E","0E101E110E","1F01020408","0E110E110E","0E110F010E"};
        constexpr float px=.0036f;
        auto hex=[](char c){return c<='9'?c-'0':c-'A'+10;};
        float x=-float(words.size()*6)*px*.5f;
        for(char c:words){
            const char* g=nullptr;
            if(c>='A' && c<='Z')g=glyphs[c-'A'];
            else if(c>='0' && c<='9')g=digits[c-'0'];
            else if(c=='.')g="0000000004";
            if(g){
                for(int row=0;row<5;++row){
                    int bits=hex(g[2*row])*16+hex(g[2*row+1]);
                    for(int col=0;col<5;++col)if(bits&(16>>col)){
                        const float u=x+col*px,v=y-row*px;
                        for(auto [dx,dy]:{std::pair{0,0},{1,0},{1,1},{0,0},{1,1},{0,1}})
                            mesh.push_back({hands::apply(frame,{u+dx*px,v-dy*px,-.88f}),{.95f,.88f,.66f}});
                    }
                }
            }
            x+=6*px;
        }
    }
    void draw(WorldMesh& mesh,Pose head,const std::array<hands::Input,2>& hands)const{
        mesh.clear();
        line(mesh,head,"DEFINE WALKING AREA",.215f);
        static constexpr const char* prompt[]={"MARK FIRST CORNER","MARK END OF SAME EDGE","MARK OPPOSITE EDGE","CONFIRM OUTLINED ROOM"};
        line(mesh,head,prompt[count],.174f);
        line(mesh,head,count==3?"TRIGGER TO START":"HOLD HAND ABOVE CORNER",.137f);
        line(mesh,head,count==3?"MENU TO REDRAW":"TRIGGER OR INDEX PINCH",.104f);
        if(*error)line(mesh,head,error,.066f);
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
            line(mesh,head,dimensions,.066f);
            const Vec3 offset=r.origin.p*2-corners[0]-corners[1];
            rod(mesh,corners[0],corners[0]+offset,.012f,green);
            rod(mesh,corners[1],corners[1]+offset,.012f,green);
            rod(mesh,corners[0]+offset,corners[1]+offset,.012f,green);
        }
    }
};
}
