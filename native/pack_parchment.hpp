#pragma once
#include "dungeon_layout.hpp"
#include "gothic_label.hpp"
#include "champion.hpp"
#include <set>
#include <map>
#include <vector>
#include <queue>

namespace vesper::vr::parchment {
using Layout=dungeon::DungeonLayout;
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
    // The authored map front is at pack-local z=.014 m. The existing
    // line depths were coplanar with it, so lift the whole ink layer.
    sheet.p=hands::apply(sheet,{0,0,.004f});
    constexpr Vec3 soot{.16f,.074f,.022f},faded{.24f,.13f,.054f},red{.93f,.054f,.018f};
    const int floor=Layout::district(layout.index());
    // Discover at most 24 visited neighbours, without enumerating the floor.
    std::set<int> nearby;
    std::queue<int> discover;
    nearby.insert(layout.index());discover.push(layout.index());
    while(!discover.empty() && nearby.size()<24){
        const int id=discover.front();discover.pop();
        for(int next:{layout.previousRoom(id),layout.nextRoom(id),layout.sideDoor(id),layout.crossroadDoor(id)}){
            if(nearby.size()>=24)break;
            if(!layout.containsRoom(next) || Layout::district(next)!=floor || !explored.contains(next) || !nearby.insert(next).second)continue;
            discover.push(next);
        }
    }
    std::vector<int> rooms(nearby.begin(),nearby.end());
    std::sort(rooms.begin(),rooms.end(),[&](int a,int b){
        const auto x=layout.floorStation(a).first,y=layout.floorStation(b).first;
        return x==y?a<b:x<y;
    });
    constexpr int columns=6, subdivisions=8;
    const int rows=std::max(1,int((rooms.size()+columns-1)/columns));
    // Keep the graph above the two lower inscription lines.
    const float dx=.244f/columns,dy=.040f/rows;
    std::map<int,Vec3> nodes;
    for(size_t i=0;i<rooms.size();++i){
        const int row=int(i)/columns,col=int(i)%columns;
        nodes.emplace(rooms[i],Vec3{-.122f+(col+.5f)*dx,.301f-(row+.5f)*dy,.0145f});
    }
    // Route orthogonal corridors on a finer grid, reserving room footprints.
    // At crossings the later corridor has a small gap, so a crossing cannot
    // be mistaken for an unexplored door or a junction.
    const int gw=columns*subdivisions+1,gh=rows*subdivisions+1;
    std::map<int,std::pair<int,int>> cells;
    for(size_t i=0;i<rooms.size();++i)
        cells.emplace(rooms[i],std::pair{int(i)%columns*subdivisions+subdivisions/2,
                                        int(i)/columns*subdivisions+subdivisions/2});
    std::vector<int> owner(gw*gh,-1);
    for(const auto& [id,cell]:cells)
        for(int y=cell.second-2;y<=cell.second+2;++y)
            for(int x=cell.first-2;x<=cell.first+2;++x)
                if(x>=0 && x<gw && y>=0 && y<gh)owner[y*gw+x]=id;
    std::vector<bool> ink(gw*gh,false);
    const auto point=[&](int i){return Vec3{-.122f+float(i%gw)*dx/subdivisions,
                                            .301f-float(i/gw)*dy/subdivisions,.0145f};};
    std::set<std::pair<int,int>> drawnLinks;
    for(int id:rooms){
        const auto a=cells.at(id);
        for(int other:{layout.nextRoom(id),layout.previousRoom(id),layout.sideDoor(id),layout.crossroadDoor(id)}){
            auto it=cells.find(other);
            if(other==id || it==cells.end() || !drawnLinks.emplace(std::min(id,other),std::max(id,other)).second)continue;
            const auto b=it->second;
            const int start=a.second*gw+a.first,goal=b.second*gw+b.first;
            std::vector<int> parent;
            // Prefer a free corridor; only allow crossings if no free route exists.
            for(bool allowCrossing:{false,true}){
                parent.assign(gw*gh,-1);std::queue<int> pending;
                parent[start]=start;pending.push(start);
                while(!pending.empty() && parent[goal]<0){
                    const int v=pending.front();pending.pop();
                    const int x=v%gw,y=v/gw;
                    for(const auto [sx,sy]:{std::pair{1,0},{-1,0},{0,1},{0,-1}}){
                        const int nx=x+sx,ny=y+sy;
                        if(nx<0 || nx>=gw || ny<0 || ny>=gh)continue;
                        const int u=ny*gw+nx;
                        if(parent[u]>=0 || (owner[u]>=0 && owner[u]!=id && owner[u]!=other))continue;
                        if(!allowCrossing && ink[u] && owner[u]<0)continue;
                        parent[u]=v;pending.push(u);
                    }
                }
                if(parent[goal]>=0)break;
            }
            if(parent[goal]<0)continue;
            std::vector<int> path;
            for(int v=goal;;v=parent[v]){path.push_back(v);if(v==start)break;}
            const float hx=std::min(.012f,dx*.32f),hy=std::min(.006f,dy*.31f);
            for(size_t i=1;i<path.size();++i){
                const int p=path[i-1],q=path[i];
                if(owner[p]>=0 && owner[q]>=0)continue;
                if(owner[p]>=0 || owner[q]>=0){
                    const int inside=owner[p]>=0?p:q,outside=owner[p]>=0?q:p;
                    const auto center=nodes.at(owner[inside]);
                    const auto delta=point(outside)-center;
                    const auto ownerCell=cells.at(owner[inside]);
                    const bool horizontal=std::abs(outside%gw-ownerCell.first)>2;
                    const auto border=horizontal
                        ?center+Vec3{std::copysign(hx,delta.x),delta.y,0}
                        :center+Vec3{delta.x,std::copysign(hy,delta.y),0};
                    stroke(mesh,sheet,border,point(outside),.00065f,faded);
                    continue;
                }
                if(ink[p] || ink[q])continue;
                stroke(mesh,sheet,point(p),point(q),.00065f,faded);
            }
            for(int v:path)if(owner[v]<0)ink[v]=true;
        }
    }
    for(int id:rooms){
        const auto c=nodes.at(id);
        const float hx=std::min(.012f,dx*.32f),hy=std::min(.006f,dy*.31f);
        const std::array<Vec3,4> corners{{c+Vec3{-hx,-hy,0},c+Vec3{hx,-hy,0},c+Vec3{hx,hy,0},c+Vec3{-hx,hy,0}}};
        for(int n=0;n<4;++n)stroke(mesh,sheet,corners[n],corners[(n+1)%4],.0011f,soot);
        if(id==layout.index()){
            const auto marker=c+Vec3{0,0,.001f};
            for(int n=0;n<8;++n){
                const float a=n*iron::pi/4,b=(n+1)*iron::pi/4;
                for(auto p:{marker,marker+Vec3{hx*.45f*std::cos(a),hy*.45f*std::sin(a),0},marker+Vec3{hx*.45f*std::cos(b),hy*.45f*std::sin(b),0}})
                    mesh.push_back({hands::apply(sheet,p),red,0,0,3});
            }
        }
    }
    // The ink sits just above the sheet, where hands can still cover it.
    std::string name(district);
    for(char& c:name)if(c>='a'&&c<='z')c-=32;
    // Fit each complete label inside the parchment rather than letting long
    // district or class names overrun its left and right edges.
    const auto write=[&](std::string_view text,float y,float px){
        const float span=std::max(1.f,float(text.size())*float(lettering::width+1));
        gothicLine(mesh,sheet,text,y,.014f,std::min(px,.245f/span),soot);
    };
    write(name,.321f,.0017f);
    write(progressNote(layout),.242f,.0015f);
    write(calling(champion),.219f,.00129f);
}
} // namespace vesper::vr::parchment
