// Room Setup anchors are expressed in metres in the current calibrated floor space.
#pragma once
#include "physical_room.hpp"
#include "controls_art.hpp"

namespace vesper::vr {
inline iron::WorldMesh roomFeatureArt(const PhysicalRoom& room,iron::Vec3 origin){
    iron::WorldMesh out;
    for(const auto& feature:room.features){
        const auto& polygon=feature.footprint;
        if(polygon.empty())continue;
        const auto& label=feature.label;
        const bool opening=label.find("WINDOW_FRAME")!=std::string::npos || label.find("DOOR_FRAME")!=std::string::npos;
        if(opening && polygon.size()>=2){
            // Vertical 2D anchors project to a line. Use the longest span even
            // when tracking tilt turns that line into a very slender polygon.
            Vec3 a=polygon.front(),b=a;float longest=0;
            for(auto p:polygon)for(auto q:polygon){
                const float span=std::hypot(p.x-q.x,p.z-q.z);
                if(span>longest){longest=span;a=p;b=q;}
            }
            a=a-origin;b=b-origin;a.y=b.y=feature.bottom-origin.y;
            const auto rise=Vec3{0,feature.top-feature.bottom,0};
            if(longest>.05f && rise.y>.05f){
                const Vec3 brass{.64f,.44f,.21f};
                rod(out,a,a+rise,.016f,brass);rod(out,b,b+rise,.016f,brass);
                rod(out,a+rise,b+rise,.019f,brass);
                if(label.find("WINDOW_FRAME")!=std::string::npos)rod(out,a,b,.019f,brass);
            }
            continue;
        }
        if(polygon.size()<3 || feature.top<feature.bottom)continue;
        const bool furnace=label.find("LAMP")!=std::string::npos || label.find("STOVE")!=std::string::npos;
        const bool low=feature.top<1.20f;
        const int tile=furnace?1:6; // iron firebox, or masonry plinth / pier
        const Vec3 body=furnace?Vec3{.32f,.20f,.13f}:low?Vec3{.42f,.38f,.35f}:Vec3{.32f,.34f,.38f};
        auto vertex=[&](Vec3 p,float u,float v,Vec3 colour,int cell){
            if(cell<0){ // Emissive coal stripe in the firebox, sampled inside the iron tile.
                out.push_back({p,colour,.36f,.11f,3.f});
            }else out.push_back({p,colour,u,v,float(16+cell)});
        };
        auto band=[&](Vec3 a,Vec3 b,float bottom,float top,Vec3 colour,int cell){
            const float width=iron::length(a-b);
            for(int c:{0,1,2,0,2,3}){
                const bool end=c==1 || c==2;
                Vec3 p=end?b:a;p.y=c>=2?top:bottom;
                vertex(p,end?width*2:0,p.y*2,colour,cell);
            }
        };
        const float cap=feature.top-origin.y;
        // Plane-only tabletops still have a visible stone lip.
        const float base=std::min(feature.bottom-origin.y,cap-.025f);
        const float trim=std::min(.045f,(cap-base)*.16f);
        // Quest feature volumes return convex footprints. Fan only fills a convex lid;
        // irregular user outlines retain their accurate side walls and cap mouldings.
        bool convex=true;
        float winding=0;
        std::vector<Vec3> rim;
        for(size_t i=0;i<polygon.size();++i){
            Vec3 a=polygon[i]-origin,b=polygon[(i+1)%polygon.size()]-origin;
            Vec3 c=polygon[(i+2)%polygon.size()]-origin;
            const float cross=(b.x-a.x)*(c.z-b.z)-(b.z-a.z)*(c.x-b.x);
            if(cross*winding<0)convex=false;
            if(std::abs(cross)>1e-6f)winding=cross;
            a.y=b.y=0;
            band(a,b,base,base+trim,{.33f,.26f,.18f},3);
            const float wallBase=base+trim,wallTop=cap-trim;
            if(furnace){
                const float grateTop=wallBase+(wallTop-wallBase)*.64f;
                band(a,b,grateTop,wallTop,body,tile);
                const int bars=std::clamp(int(iron::length(a-b)/.085f),1,16);
                for(int j=0;j<bars;++j){
                    auto along=[&](float t){return a+(b-a)*((j+t)/bars);};
                    band(along(0),along(.82f),wallBase,grateTop,body,1);
                    band(along(.82f),along(1),wallBase,grateTop,{.78f,.18f,.05f},-1);
                }
            }else{
                // Copper corner bindings frame recessed stone panels.
                const float margin=std::min(.14f,.055f/std::max(.001f,iron::length(a-b)));
                Vec3 left=a+(b-a)*margin,right=b+(a-b)*margin;
                band(a,left,wallBase,wallTop,{.48f,.36f,.20f},3);
                band(left,right,wallBase,wallTop,body,tile);
                band(right,b,wallBase,wallTop,{.48f,.36f,.20f},3);
            }
            band(a,b,cap-trim,cap,furnace?Vec3{1,.36f,.08f}:Vec3{.68f,.55f,.35f},3);
            a.y=cap;rim.push_back(a);
        }
        if(convex)for(size_t i=1;i+1<rim.size();++i)
            for(Vec3 p:{rim[0],rim[i],rim[i+1]})vertex(p,p.x*2,p.z*2,body,tile);
    }
    return out;
}
}
