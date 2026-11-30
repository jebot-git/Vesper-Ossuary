#pragma once
#include "dungeon_layout.hpp"
#include "gothic_label.hpp"
#include "champion.hpp"
#include <set>

namespace vesper::vr::parchment {
using Layout=dungeon::DungeonLayout;
// Pack-local writing coordinates on the flat centre of the vellum. Physical
// tracking folds a floor onto itself, so this survey records connectivity.
inline constexpr std::array<Vec3,16> stations{{
    {-.139f,.265f,0},{-.081f,.267f,0},{-.054f,.257f,0},{-.030f,.266f,0},
    {-.010f,.258f,0},{.010f,.265f,0},{.031f,.258f,0},{.052f,.269f,0},
    {.079f,.264f,0},{.139f,.267f,0},
    {-.077f,.289f,0},{-.056f,.294f,0},{-.033f,.288f,0},
    {.033f,.286f,0},{.051f,.293f,0},{.075f,.288f,0}
}};
inline Vec3 position(const Layout& layout,int id){
    if(Layout::junction(id) || Layout::parallel(id)){
        auto point=position(layout,Layout::primaryPassage(id));
        point.y-=Layout::parallel(id) || (id-Layout::junctionBase)%4==3?.012f:.003f;
        return point;
    }
    if(Layout::isAnnex(id)){
        const int n=(id-Layout::annexBase)%Layout::annexesPerFloor;
        if(n==0)return {.002f,.285f,0};
        if(n==1)return {-.011f,.299f,0};
        if(n==2)return {.015f,.301f,0};
        const auto tether=position(layout,layout.previousRoom(id));
        return {tether.x,tether.y+.017f,0};
    }
    if(id<Layout::landmarkCount)return stations[Layout::slot(id)];
    int wing=(id-Layout::landmarkCount)%16;
    const float t=float(1+Layout::ordinal(id))/(1+layout.wingCounts()[wing]);
    const int first=(wing%2)?8:0;
    return stations[first]+(stations[first+1]-stations[first])*t;
}
inline void stroke(WorldMesh& mesh,Pose frame,Vec3 a,Vec3 b,float width,Vec3 ink){
    const Vec3 d=b-a;
    const Vec3 edge=iron::unit({-d.y,d.x,0})*(width*.5f);
    for(auto p:{a-edge,b-edge,b+edge,a-edge,b+edge,a+edge})
        mesh.push_back({hands::apply(frame,p),ink});
}
inline std::string_view progressNote(const Layout& layout){
    if(layout.complete())return "THE LAST SEAL IS BROKEN";
    auto [current,total]=layout.floorStation(layout.index());
    if(current==1)return "PAST THE THRESHOLD";
    if(current==total)return "THE FAR GATE IS HERE";
    if(current*3<total)return "THE GATE LIES FAR OFF";
    if(current*3<total*2)return "DEEP IN THE WARD";
    return "THE FAR GATE DRAWS NEAR";
}
inline std::string_view calling(const Champion& champion){
    const auto best=std::max_element(champion.experience.begin(),champion.experience.end());
    if(*best==0)return "AN UNTESTED HAND";
    const auto i=best-champion.experience.begin();
    constexpr std::array novice{"LEARNING THE BLADE","LEARNING THE HUNT","LEARNING THE RITES","LEARNING THE VEIL"};
    constexpr std::array adept{"THE BLADE GROWS SURE","THE HUNTER GROWS KEEN","THE RITES TAKE ROOT","THE VEIL GROWS THIN"};
    return champion.skillLevel(static_cast<Discipline>(i))?adept[i]:novice[i];
}
inline void draw(WorldMesh& mesh,Pose sheet,const Layout& layout,const std::set<int>& explored,
                 const Champion& champion,std::string_view district){
    constexpr Vec3 soot{.16f,.074f,.022f},faded{.24f,.13f,.054f},red{.93f,.054f,.018f};
    const int floor=Layout::district(layout.index());
    auto link=[&](Vec3 a,Vec3 b){
        stroke(mesh,sheet,a+Vec3{0,0,.0135f},b+Vec3{0,0,.0135f},.00205f,faded);
    };
    for(int n=0;n<16;++n){
        const int id=Layout::roomId(floor,n);
        const auto at=stations[n];
        const int next=layout.nextRoom(id);
        if(next>=Layout::landmarkCount)link(at,stations[n+1]); // A processional wing.
        else if(next>=0 && Layout::district(next)==floor)link(at,position(layout,next));
        const int branch=layout.sideDoor(id);
        // Loop exits are covered by nextRoom. The two entrances need their spurs.
        if(branch>=0 && (n==1 || n==6 || (n==11 && Layout::slot(branch)==14)))
            link(at,position(layout,branch));
        const int cross=layout.crossroadDoor(id);
        if(cross>id && !Layout::isAnnex(cross))link(at,position(layout,cross));
    }
    for(int n=0;n<Layout::annexesPerFloor;++n){
        const int id=Layout::annex(floor,n);
        const auto here=position(layout,id);
        link(position(layout,layout.previousRoom(id)),here);
        if(n==0)link(here,position(layout,layout.nextRoom(id)));
        const auto tip=here+Vec3{0,0,.0142f};
        const bool known=explored.contains(id);
        stroke(mesh,sheet,tip-Vec3{.0025f,0,0},tip+Vec3{.0025f,0,0},.0033f,known?soot:faded);
    }
    // Folded wings can contain many physical passes. Ink contiguous stretches
    // together, including partial exploration and travel from the far entrance.
    for(int w=0;w<2;++w){
        const int wing=2*floor+w,count=layout.wingCounts()[wing],first=w?8:0;
        const Vec3 start=stations[first]+Vec3{0,0,.0140f},axis=stations[first+1]-stations[first];
        for(int group=0;;group+=2){
            const int outer=Layout::junctionRoom(wing,group,3);
            if(!layout.containsRoom(outer))break;
            const auto a=position(layout,Layout::primaryPassage(outer)),b=position(layout,outer);
            link(a,b);
            const auto end=Layout::junctionRoom(wing,group+1,3);
            if(!layout.containsRoom(end))break;
            const auto c=position(layout,end);
            link(b,c);link(c,position(layout,Layout::primaryPassage(end)));
        }
        for(int i=0;i<count;){
            if(!explored.contains(Layout::passage(wing,i))){++i;continue;}
            const int begin=i++;
            while(i<count && explored.contains(Layout::passage(wing,i)))++i;
            stroke(mesh,sheet,start+axis*(float(begin)/count),start+axis*(float(i)/count),.0038f,soot);
        }
    }
    for(int n=0;n<16;++n){
        Vec3 c=stations[n]+Vec3{0,0,.0144f};
        const int id=Layout::roomId(floor,n);
        const bool known=explored.contains(id);
        const Vec3 x{.0033f,0,0},y{0,.0037f,0};
        const auto corners=std::array{c-y,c+x,c+y,c-x};
        for(int i=0;i<4;++i)stroke(mesh,sheet,corners[i],corners[(i+1)%4],known?.0028f:.0018f,known?soot:faded);
        if(known)stroke(mesh,sheet,c-y,c+y,.0025f,soot);
    }
    const Vec3 mark=position(layout,layout.index())+Vec3{0,0,.0153f};
    for(int i=0;i<8;++i){
        auto rim=[&](int j){
            const float angle=j*iron::pi/4;
            return mark+Vec3{.0057f*std::cos(angle),.0065f*std::sin(angle),0};
        };
        for(auto p:{mark,rim(i),rim(i+1)})mesh.push_back({hands::apply(sheet,p),red,0,0,3});
    }
    // Lettering shares the pigmented parchment's plane; hands can cover it.
    std::string name(district);
    for(char& c:name)if(c>='a'&&c<='z')c-=32;
    gothicLine(mesh,sheet,name,.321f,.014f,.0017f,soot);
    gothicLine(mesh,sheet,progressNote(layout),.242f,.014f,.0015f,soot);
    gothicLine(mesh,sheet,calling(champion),.219f,.014f,.00129f,soot);
}
} // namespace vesper::vr::parchment
