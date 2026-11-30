// A room-local secondary UV set. RGB channels store independent fixture transfer
// coefficients so coloured glass, the storm and burning sconces can change at runtime.
#pragma once
#include "dungeon_light.hpp"
#include "simulation.hpp"
#include <condition_variable>
#include <iostream>
#include <mutex>
#include <numeric>
#include <optional>
#include <thread>
#include <span>

namespace vesper::vr {
struct DungeonLightmap {
    int size=1,layers=1;
    std::vector<std::array<float,2>> uv;
    std::vector<unsigned char> pixels;
};

namespace lightmap_detail {
using iron::Vec3;
struct Bounds {
    Vec3 lo{1e30f,1e30f,1e30f},hi{-1e30f,-1e30f,-1e30f};
    void add(Vec3 p){
        lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
        hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
    }
    float distance2(Vec3 p)const{
        Vec3 q{std::clamp(p.x,lo.x,hi.x),std::clamp(p.y,lo.y,hi.y),std::clamp(p.z,lo.z,hi.z)};
        return iron::dot(q-p,q-p);
    }
};
inline float component(Vec3 p,int axis){return axis==0?p.x:axis==1?p.y:p.z;}

struct Triangle {
    Vec3 a,ab,ac;
    Bounds bounds;
    unsigned sources=0;
    bool castsShadow=true;
};
struct Ray {
    Vec3 start,direction,inverse;
    float first,last;

    bool intersects(const Bounds& bounds)const{
        float lo=first,hi=last;
        for(int axis=0;axis<3;++axis){
            const float p=component(start,axis),d=component(direction,axis);
            const float low=component(bounds.lo,axis),high=component(bounds.hi,axis);
            if(std::abs(d)<1e-8f){
                if(p<low || p>high)return false;
            }else{
                const float inv=component(inverse,axis);
                const float a=(low-p)*inv,b=(high-p)*inv;
                lo=std::max(lo,std::min(a,b));hi=std::min(hi,std::max(a,b));
                if(hi<lo)return false;
            }
        }
        return true;
    }
    bool intersects(const Triangle& tri)const{
        const Vec3 h=iron::cross(direction,tri.ac);
        const float det=iron::dot(tri.ab,h);
        if(std::abs(det)<1e-8f)return false;
        const float inv=1.f/det;
        const Vec3 off=start-tri.a;
        const float u=iron::dot(off,h)*inv;
        if(u<0 || u>1)return false;
        const Vec3 k=iron::cross(off,tri.ab);
        const float v=iron::dot(direction,k)*inv;
        if(v<0 || u+v>1)return false;
        const float t=iron::dot(tri.ac,k)*inv;
        return t>first && t<last;
    }
};
class ShadowTree {
    struct Node {Bounds box;int first=0,count=0,left=0,right=0;};
    const std::vector<Triangle>& triangles;
    std::vector<int> order;
    std::vector<Node> nodes;
    int build(int first,int count){
        int index=int(nodes.size());
        nodes.emplace_back();
        Bounds bounds;
        for(int i=first;i<first+count;++i){
            const auto& box=triangles[order[i]].bounds;
            bounds.add(box.lo);bounds.add(box.hi);
        }
        nodes[index].box=bounds;
        if(count<=8){
            nodes[index].first=first;nodes[index].count=count;
        }else{
            auto extent=bounds.hi-bounds.lo;
            int axis=extent.x>extent.y?0:1;
            if(extent.z>component(extent,axis))axis=2;
            int middle=first+count/2;
            std::nth_element(order.begin()+first,order.begin()+middle,order.begin()+first+count,
                [&](int a,int b){
                    const auto& x=triangles[a].bounds;const auto& y=triangles[b].bounds;
                    return component(x.lo+x.hi,axis)<component(y.lo+y.hi,axis);
                });
            int left=build(first,count/2);
            int right=build(middle,count-count/2);
            nodes[index].left=left;nodes[index].right=right;
        }
        return index;
    }
    bool occluded(int index,const Ray& ray,int receiver)const{
        const auto& node=nodes[index];
        if(!ray.intersects(node.box))return false;
        if(node.count){
            for(int i=node.first;i<node.first+node.count;++i){
                int id=order[i];
                if(id!=receiver && triangles[id].castsShadow && ray.intersects(triangles[id]))return true;
            }
            return false;
        }
        return occluded(node.left,ray,receiver) || occluded(node.right,ray,receiver);
    }
public:
    explicit ShadowTree(const std::vector<Triangle>& faces):triangles(faces),order(faces.size()){
        std::iota(order.begin(),order.end(),0);
        nodes.reserve(faces.size()/2+1);
        if(!faces.empty())build(0,int(faces.size()));
    }
    bool visible(Vec3 point,Vec3 direction,float distance,int receiver)const{
        // Ignore the receiving surface and the physical wick, bulb or glass
        // around the fixture centre. Intervening masonry still casts a shadow.
        if(distance<.085f)return true;
        auto reciprocal=[](float d){return std::abs(d)<1e-8f?0.f:1.f/d;};
        const Vec3 inv{reciprocal(direction.x),reciprocal(direction.y),reciprocal(direction.z)};
        return !occluded(0,{point,direction,inv,.006f,distance-.075f},receiver);
    }
};
struct Chart {
    int face,origin;
    float length,height,apex;
    int x=0,y=0,w=1,h=1;
};
inline bool pack(std::vector<Chart>& charts,int size,float density){
    for(auto& c:charts){
        c.w=std::clamp(int(std::round(c.length*density))+1,1,24);
        c.h=std::clamp(int(std::round(c.height*density))+1,1,24);
    }
    std::sort(charts.begin(),charts.end(),[](const Chart& a,const Chart& b){
        if(a.h!=b.h)return a.h>b.h;
        return a.face<b.face;
    });
    // Keep chart blocks aligned to the level-one footprint and reserve two
    // duplicated edge texels on every side for trilinear reads. Row zero's
    // 2x2 mip footprint stays black for out-of-range triangles.
    int x=0,y=2,row=0;
    for(auto& c:charts){
        // A constant chart needs only a single aligned mip-one texel.
        // Its four identical children also isolate bilinear base-level reads.
        const bool constant=c.w==1 && c.h==1;
        const int width=constant?2:(c.w+5)&~1,height=constant?2:(c.h+5)&~1;
        if(x+width>size){x=0;y+=row;row=0;}
        if(y+height>size)return false;
        c.x=x+(constant?0:2);c.y=y+(constant?0:2);row=std::max(row,height);x+=width;
    }
    return true;
}
}

inline DungeonLightmap bakeDungeonLightmap(const iron::WorldMesh& mesh,std::span<const DungeonFixture> fixtures){
    using namespace lightmap_detail;
    DungeonLightmap out;
    if(mesh.size()%3 || fixtures.size()>6)throw std::invalid_argument("Invalid architectural lightmap input");
    out.uv.resize(mesh.size());
    out.layers=std::max(1,int((fixtures.size()+2)/3));
    if(fixtures.empty() || mesh.empty()){out.pixels.resize(3*out.layers);return out;}
    DungeonLighting lights;
    for(const auto& f:fixtures)lights.addFixture(f);
    // Leaded glass, gas mantles and embers occupy a finite area. Three
    // deterministic visibility samples give their cast shadows a penumbra.
    // Keep the source's range and angle at its authored photometric centre.
    std::array<Vec3,6> spread{};
    for(size_t i=0;i<fixtures.size();++i){
        const auto& f=fixtures[i];
        const float width=f.kind==FixtureKind::Window?.19f:f.kind==FixtureKind::Gas?.055f:
                          f.kind==FixtureKind::Ember?.09f:0.f;
        spread[i]=iron::unit(iron::cross(f.inward,{0,1,0}),{1,0,0})*width;
    }
    std::vector<Triangle> faces;
    std::vector<Chart> charts;
    faces.reserve(mesh.size()/3);charts.reserve(mesh.size()/3);
    for(size_t i=0;i<mesh.size();i+=3){
        const Vec3 p[]{mesh[i].position,mesh[i+1].position,mesh[i+2].position};
        Triangle tri{p[0],p[1]-p[0],p[2]-p[0],{}};
        for(auto v:p)tri.bounds.add(v);
        if(mesh[i].textured<0){tri.castsShadow=false;faces.push_back(tri);continue;}
        for(unsigned j=0;j<lights.count;++j){
            const auto& light=lights.points[j];
            if(tri.bounds.distance2(light.position)<light.radius*light.radius)tri.sources|=1u<<j;
        }
        faces.push_back(tri);
        if(!tri.sources)continue;
        // Lay the longest edge along U. The third vertex projects between its
        // ends, keeping long ribs and fine trim economical at the same texel scale.
        int base=0;
        float longest=0;
        for(int k=0;k<3;++k){
            auto e=p[(k+1)%3]-p[k];float len=iron::dot(e,e);
            if(len>longest){base=k;longest=len;}
        }
        if(longest<1e-10f)continue;
        const float length=std::sqrt(longest);
        const auto u=(p[(base+1)%3]-p[base])*(1.f/length),d=p[(base+2)%3]-p[base];
        const float projection=iron::dot(d,u),height=iron::length(d-u*projection);
        if(height>.00001f)charts.push_back({int(i/3),base,length,height,std::clamp(projection/length,0.f,1.f)});
    }
    int size=64;
    constexpr int limit=512;
    float density=4.f;
    while(!pack(charts,size,density)){
        if(size<limit){size*=2;continue;}
        density*=.5f;
        if(density<.01f)throw std::length_error("Dungeon mesh exceeds lightmap chart budget");
    }
    out.size=size;out.pixels.assign(size*size*out.layers*3,0);
    std::fill(out.uv.begin(),out.uv.end(),std::array<float,2>{.5f/size,.5f/size});
    ShadowTree shadow(faces);
    for(const auto& c:charts){
        const int base=c.face*3;
        const auto a=mesh[base+c.origin].position;
        const auto ab=mesh[base+(c.origin+1)%3].position-a;
        const auto ac=mesh[base+(c.origin+2)%3].position-a;
        const bool constant=c.w==1 && c.h==1;
        auto uv=[&](float u,float v){
            if(constant)return std::array<float,2>{(c.x+1.f)/size,(c.y+1.f)/size};
            return std::array<float,2>{
            (c.x+.5f+u*(c.w-1))/size,(c.y+.5f+v*(c.h-1))/size};};
        out.uv[base+c.origin]=uv(0,0);out.uv[base+(c.origin+1)%3]=uv(1,0);
        out.uv[base+(c.origin+2)%3]=uv(c.apex,1);
        const auto& tri=faces[c.face];
        for(int y=0;y<c.h;++y)for(int x=0;x<c.w;++x){
            const float v=c.h==1?1.f/3:float(y)/(c.h-1);
            const float u=c.w==1?.5f:float(x)/(c.w-1);
            // Extend edge irradiance across the unused half of each chart.
            // Half-texel-inset UVs isolate neighbouring charts under bilinear filtering.
            const auto point=a+ab*std::clamp(u-c.apex*v,0.f,1.f-v)+ac*v;
            for(unsigned j=0;j<lights.count;++j){
                if(!(tri.sources&(1u<<j)))continue;
                const auto& light=lights.points[j];
                const float weight=lightWeight(light,point);
                if(weight<.5f/255.f)continue;
                const auto visible=[&](Vec3 emitter){
                    const auto delta=emitter-point;
                    const float distance=iron::length(delta);
                    return shadow.visible(point,delta*(1.f/std::max(.00001f,distance)),distance,c.face);
                };
                float visibility=visible(light.position)?1.f:0.f;
                if(iron::dot(spread[j],spread[j])>0){
                    visibility=visibility*.5f
                              +.25f*visible(light.position-spread[j])
                              +.25f*visible(light.position+spread[j]);
                }
                auto idx=((j/3*size+c.y+y)*size+c.x+x)*3+j%3;
                out.pixels[idx]=static_cast<unsigned char>(std::round(255*weight*visibility));
            }
        }
        const int lo=constant?0:-2;
        const int endX=constant?2:c.w+2,endY=constant?2:c.h+2;
        for(int y=lo;y<endY;++y)for(int x=lo;x<endX;++x){
            if(y>=0 && y<c.h && x>=0 && x<c.w)continue;
            const int sx=c.x+std::clamp(x,0,c.w-1),sy=c.y+std::clamp(y,0,c.h-1);
            for(int layer=0;layer<out.layers;++layer){
                const auto src=((layer*size+sy)*size+sx)*3;
                const auto dst=((layer*size+c.y+y)*size+c.x+x)*3;
                std::copy_n(out.pixels.begin()+src,3,out.pixels.begin()+dst);
            }
        }
    }
    return out;
}
// One worker for the renderer. A portal or re-centre replaces the queued job;
// stale results never attach a previous room's UVs to the current mesh.
class DungeonLightmapBaker {
    struct Job {
        uint64_t revision;
        iron::WorldMesh mesh;
        std::vector<DungeonFixture> fixtures;
    };
    std::mutex mutex;
    std::condition_variable event;
    std::optional<Job> pending;
    std::optional<DungeonLightmap> ready;
    std::optional<uint64_t> requested,completed;
    bool stopping=false;
    std::thread worker;
    void run(){
        for(;;){
            std::unique_lock lock(mutex);
            event.wait(lock,[&]{return stopping || pending.has_value();});
            if(stopping)return;
            Job job=std::move(*pending);
            pending.reset();
            lock.unlock();
            std::optional<DungeonLightmap> result;
            try{
                result=bakeDungeonLightmap(job.mesh,job.fixtures);
            }catch(const std::exception& e){
                std::clog<<"Architecture lightmap skipped: "<<e.what()<<'\n';
            }
            lock.lock();
            if(requested==job.revision){
                completed=job.revision;
                ready=std::move(result);
            }
            event.notify_all();
        }
    }
public:
    ~DungeonLightmapBaker(){
        if(worker.joinable()){
            {std::lock_guard lock(mutex);stopping=true;}
            event.notify_all();worker.join();
        }
    }
    void submit(uint64_t revision,const iron::WorldMesh& mesh,std::span<const DungeonFixture> fixtures){
        Job job{revision,mesh,{fixtures.begin(),fixtures.end()}};
        std::lock_guard lock(mutex);
        if(!worker.joinable())worker=std::thread(&DungeonLightmapBaker::run,this);
        requested=revision;completed.reset();ready.reset();
        pending=std::move(job);
        event.notify_all();
    }
    std::optional<DungeonLightmap> take(uint64_t revision){
        std::lock_guard lock(mutex);
        if(completed!=revision || !ready)return {};
        auto result=std::move(ready);
        ready.reset();
        return result;
    }
    void wait(uint64_t revision){
        std::unique_lock lock(mutex);
        event.wait(lock,[&]{return requested!=revision || completed==revision;});
    }
};

}
