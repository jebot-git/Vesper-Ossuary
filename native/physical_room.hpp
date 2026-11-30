#pragma once
#include "dungeon_layout.hpp"
#include <queue>
#include <string>
#include <utility>

namespace vesper::vr {
// Horizontal coordinates use the STAGE axes in metres. Heights are relative to the floor.
// A feature may be a point, a wall segment, or a polygonal footprint.
struct RoomFeature {
    std::string label;
    std::vector<iron::Vec3> footprint;
    float bottom=0,top=0;
};
struct PhysicalRoom {
    std::vector<iron::Vec3> floor;
    std::vector<RoomFeature> features;
};
struct ClearRoom { iron::Vec3 center; dungeon::Playspace area; };

namespace room_fit {
struct Point { double x,z; };
using Ring=std::vector<Point>;
struct Band {double low,high;};
inline double cross(Point a,Point b,Point c){return (b.x-a.x)*(c.z-a.z)-(b.z-a.z)*(c.x-a.x);}
inline bool on(Point a,Point b,Point p){
    return std::abs(cross(a,b,p))<=1e-10 && p.x>=std::min(a.x,b.x)-1e-10 && p.x<=std::max(a.x,b.x)+1e-10
        && p.z>=std::min(a.z,b.z)-1e-10 && p.z<=std::max(a.z,b.z)+1e-10;
}
inline bool hits(Point a,Point b,Point c,Point d){
    return on(a,b,c)||on(a,b,d)||on(c,d,a)||on(c,d,b)||
        ((cross(a,b,c)>0)!=(cross(a,b,d)>0) && (cross(c,d,a)>0)!=(cross(c,d,b)>0));
}
inline bool readRing(const std::vector<iron::Vec3>& src,Ring& ring,bool floor){
    auto same=[](Point a,Point b){return a.x==b.x && a.z==b.z;};
    for(auto p:src){
        if(!std::isfinite(p.x)||!std::isfinite(p.z)||!std::isfinite(p.y))return false;
        Point q{p.x,p.z};
        if(ring.empty()||!same(ring.back(),q))ring.push_back(q);
    }
    if(ring.size()>1 && same(ring.back(),ring.front()))ring.pop_back();
    if(ring.size()<3)return !floor && !ring.empty();
    double area=0;
    for(size_t i=0;i<ring.size();++i){
        size_t next=(i+1)%ring.size();
        Point a=ring[i],b=ring[next];
        area+=cross(ring.front(),a,b);
        Point c=ring[(next+1)%ring.size()];
        if(on(a,b,c)||on(b,c,a))return false; // a reversing edge overlaps its predecessor
        for(size_t j=i+1;j<ring.size();++j){
            size_t other=(j+1)%ring.size();
            if(j!=next && other!=i && hits(a,b,ring[j],ring[other]))return false;
        }
    }
    return std::abs(area)>1e-10;
}
inline bool inside(const Ring& p,Point q){
    bool result=false;
    for(size_t i=0,j=p.size()-1;i<p.size();j=i++){
        const auto a=p[i],b=p[j];
        if((a.z>q.z)!=(b.z>q.z) && q.x<(b.x-a.x)*(q.z-a.z)/(b.z-a.z)+a.x)result=!result;
    }
    return result;
}

class Solver {
    static constexpr double minAxis=.60f;
    double pad,stageHalfZ;
    Ring floor;
    std::vector<Ring> items;
    std::optional<iron::Vec3> head;
    double best=0;
    std::optional<ClearRoom> result;
    std::vector<Band> cuts;
    struct Box {
        double l0,l1,r0,r1,upper;
        bool operator<(const Box& other)const{return upper<other.upper;}
    };
    std::priority_queue<Box> candidates;

    // A line segment that enters the OPEN x strip forbids its entire projected
    // z interval. A gap between these intervals has constant containment across
    // the whole strip, including concave notches and diagonal edges.
    void project(const Ring& shape,double lo,double hi){
        const size_t edges=shape.size()>2?shape.size():1;
        for(size_t i=0;i<edges;++i){
            auto a=shape[i],b=shape[(i+1)%shape.size()];
            if(a.x>b.x)std::swap(a,b);
            if(b.x<=lo || a.x>=hi)continue; // touching the padded boundary is permitted
            if(a.x!=b.x){
                const double slope=(b.z-a.z)/(b.x-a.x);
                b.z=a.z+(std::min(hi,b.x)-a.x)*slope;
                a.z+=(std::max(lo,a.x)-a.x)*slope;
            }
            cuts.push_back({std::min(a.z,b.z),std::max(a.z,b.z)});
        }
    }
    static float safeAxis(double low,double high,float center){
        const double bound=2*std::min(double(center)-low,high-double(center));
        float out=static_cast<float>(bound);
        return double(out)>bound?std::nextafter(out,0.f):out;
    }
    double depth(double l,double r,bool record){
        if(r<l || (head && record && (head->x<l||head->x>r)))return 0;
        const double lo=l-pad,hi=r+pad,mid=(lo+hi)*.5;
        cuts.clear();
        if(!floor.empty())project(floor,lo,hi);
        for(auto& shape:items)project(shape,lo,hi);
        std::sort(cuts.begin(),cuts.end(),[](Band a,Band b){return a.low<b.low;});
        double widest=0;
        auto gap=[&](double low,double high){
            low+=pad;high-=pad;
            if(high-low<minAxis || (head && (head->z<low||head->z>high)))return;
            Point p{mid,(low+high)*.5};
            if(!floor.empty() && !inside(floor,p))return;
            for(auto& shape:items)if(shape.size()>=3 && inside(shape,p))return;
            widest=std::max(widest,high-low);
            if(!record || (r-l)*(high-low)<=best)return;
            iron::Vec3 center{float((l+r)*.5),0,float((low+high)*.5)};
            dungeon::Playspace area{safeAxis(l,r,center.x),safeAxis(low,high,center.z)};
            if(!area.valid())return;
            if(head && (std::abs(double(head->x)-center.x)>area.width*.5 ||
                        std::abs(double(head->z)-center.z)>area.depth*.5))return;
            double score=double(area.width)*area.depth;
            if(score>best){best=score;result=ClearRoom{center,area};}
        };
        double prior=-stageHalfZ;
        for(auto c:cuts){
            if(c.high<prior)continue;
            if(c.low>stageHalfZ)break;
            if(c.low>prior)gap(prior,std::min(c.low,stageHalfZ));
            prior=std::max(prior,c.high);
        }
        if(prior<stageHalfZ)gap(prior,stageHalfZ);
        return widest;
    }

    // Every choice in this box spans at least [l1,r0], hence cannot have
    // a greater clear depth than that smaller strip. This bounds continuous
    // (including sloping-edge) optima between polygon vertex coordinates.
    void enqueue(double l0,double l1,double r0,double r1){
        if(head){l1=std::min(l1,double(head->x));r0=std::max(r0,double(head->x));}
        if(l0>l1 || r0>r1 || r1-l0<minAxis)return;
        l1=std::min(l1,r1-minAxis);
        r0=std::max(r0,l0+minAxis);
        const double z=r0>l1?depth(l1,r0,false):2*(stageHalfZ-pad);
        double upper=(r1-l0)*z;
        if(z>=minAxis && upper>best*1.0002+1e-9)candidates.push({l0,l1,r0,r1,upper});
    }
public:
    Solver(double clearance,double halfDepth,std::optional<iron::Vec3> start)
        :pad(clearance),stageHalfZ(halfDepth),head(start){}
    std::optional<ClearRoom> solve(const PhysicalRoom& room,double halfWidth){
        if(!room.floor.empty() && !readRing(room.floor,floor,true))return {};
        for(const auto& detail:room.features){
            if(!std::isfinite(detail.bottom)||!std::isfinite(detail.top)||detail.bottom>detail.top)return {};
            if(detail.bottom>2.2f||detail.top<0)continue;
            items.emplace_back();
            if(!readRing(detail.footprint,items.back(),false))return {};
        }
        double left=-halfWidth+pad,right=halfWidth-pad;
        if(!floor.empty()){
            auto x=std::minmax_element(floor.begin(),floor.end(),[](Point a,Point b){return a.x<b.x;});
            left=std::max(left,x.first->x+pad);right=std::min(right,x.second->x-pad);
        }
        if(right-left<minAxis || 2*(stageHalfZ-pad)<minAxis)return {};
        if(head && (head->x<left||head->x>right||std::abs(head->z)>stageHalfZ-pad))return {};
        // Seed with the exact edges of common rectangular rooms and obstacles.
        // Smaller features and rotated geometry are refined by the continuous search.
        std::vector<double> xs{left,right,(left+right)*.5};
        auto add=[&](double x){if(x>left && x<right)xs.push_back(x);};
        auto vertices=[&](const Ring& p){for(auto q:p){add(q.x-pad);add(q.x+pad);}};
        vertices(floor);
        for(auto& p:items)vertices(p);
        const double mid=(left+right)*.5;
        add(mid-minAxis*.5);add(mid+minAxis*.5);
        if(head){add(head->x);add(head->x-minAxis);add(head->x+minAxis);}
        for(int i=1;i<8;++i)add(left+(right-left)*i/8);
        std::sort(xs.begin(),xs.end());xs.erase(std::unique(xs.begin(),xs.end()),xs.end());
        // Bound the seed work with dense captured meshes. All boundaries still
        // participate in the exact strip checks and continuous search below.
        if(xs.size()>48){
            auto dense=std::move(xs);xs.clear();
            for(int i=0;i<48;++i)xs.push_back(dense[i*(dense.size()-1)/47]);
        }
        for(auto l:xs)for(auto r:xs)if(r-l>=minAxis)depth(l,r,true);
        enqueue(left,right,left,right);
        while(!candidates.empty()){
            auto b=candidates.top();candidates.pop();
            if(b.upper<=best*1.0002+1e-9)break;
            double l=(b.l0+b.l1)*.5,r=(b.r0+b.r1)*.5;
            depth(b.l0,b.r1,true);depth(l,r,true);
            // Minimum-size candidates on the diagonal r=l+minAxis are useful
            // in a tapered passage whose available height changes within a cell.
            if(r-l<minAxis){
                if(l+minAxis<=b.r1)depth(l,l+minAxis,true);
                if(r-minAxis>=b.l0)depth(r-minAxis,r,true);
            }
            if(std::max(b.l1-b.l0,b.r1-b.r0)<.00001)continue;
            if(b.l1-b.l0>b.r1-b.r0){
                enqueue(b.l0,l,b.r0,b.r1);enqueue(l,b.l1,b.r0,b.r1);
            }else{
                enqueue(b.l0,b.l1,b.r0,r);enqueue(b.l0,b.l1,r,b.r1);
            }
        }
        return result;
    }
};
}

// The padded rectangle is contained in the measured STAGE and surveyed floor.
// Diagonal clearances use a conservative square around each corner. A supplied
// start is mandatory for containment. The area search has 0.02% relative error
// or 10 micrometres endpoint resolution, whichever limit is reached first.
inline std::optional<ClearRoom> clearWalkingRoom(const PhysicalRoom& room,dungeon::Playspace stage,
    std::optional<iron::Vec3> head=std::nullopt,float clearance=.12f){
    if(!stage.valid()||!std::isfinite(clearance)||clearance<0)return {};
    if(head && (!std::isfinite(head->x)||!std::isfinite(head->y)||!std::isfinite(head->z)))return {};
    return room_fit::Solver(clearance,stage.depth*.5,head).solve(room,stage.width*.5);
}
}
