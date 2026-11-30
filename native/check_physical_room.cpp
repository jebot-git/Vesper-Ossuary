#include "physical_room.hpp"
#include <iostream>

namespace {
using namespace vesper::vr;
using iron::Vec3;
using Poly=std::vector<Vec3>;
Poly rectangle(float x0,float z0,float x1,float z1){
    return {{x0,0,z0},{x1,0,z0},{x1,0,z1},{x0,0,z1}};
}
void require(bool valid,const char* message){if(!valid)throw std::runtime_error(message);}
bool near(double a,double b,double tolerance=.001){return std::abs(a-b)<=tolerance;}
double area(ClearRoom r){return double(r.area.width)*r.area.depth;}
void check(){
    const auto plain=clearWalkingRoom({}, {2,3});
    require(plain && near(plain->area.width,1.76)&&near(plain->area.depth,2.76),"STAGE edge clearance");
    const auto minimum=clearWalkingRoom({}, {.6f,.6f},{},0);
    require(minimum && minimum->area.valid(),"Unpadded generator minimum");
    require(!clearWalkingRoom({}, {.60f,.72f}),"Never stretch a subminimum rectangle");
    PhysicalRoom floor{rectangle(1,-4,4,1),{}};
    auto clipped=clearWalkingRoom(floor,{5,6},{},0);
    require(clipped && near(clipped->area.width,1.5) && near(clipped->area.depth,4) && near(clipped->center.x,1.75) &&
            near(clipped->center.z,-1),"Translated floor must intersect measured bounds");
    floor.floor=rectangle(-3,-3,3,3);
    floor.features.push_back({"sofa",rectangle(.35f,-3,1.45f,3),0,1});
    auto left=clearWalkingRoom(floor,{6,6},Vec3{-1,1.7f,0},.15f);
    auto right=clearWalkingRoom(floor,{6,6},Vec3{2,1.7f,0},.15f);
    require(left && right && near(left->area.width,3.05)&&near(right->area.width,1.25) &&
            near(right->center.x,2.225),"Choose containing connected component even when smaller");
    require(!clearWalkingRoom(floor,{6,6},Vec3{1,1.7f,0},.15f),"Head inside obstacle");
    floor.features[0].bottom=2.4f;floor.features[0].top=2.5f;
    require(near(area(*clearWalkingRoom(floor,{6,6},{},0)),36),"Overhead object");
    floor.features[0]={"wall",{{.5f,0,-3},{.5f,0,3}},0,2};
    require(near(clearWalkingRoom(floor,{6,6},Vec3{1,0,0},.125f)->area.width,2.25),"Planar wall clearance");
    PhysicalRoom lshape{{{-3,0,-3},{3,0,-3},{3,0,-1},{-1,0,-1},{-1,0,3},{-3,0,3}},{}};
    auto l=clearWalkingRoom(lshape,{9,9},Vec3{-2,0,2},0);
    require(l && near(area(*l),12) && near(l->center.x,-2),"Concave floor with a deep notch");
    // The x and z axis intersections alone are insufficient to solve diagonal edges.
    PhysicalRoom diamond{{{2,0,0},{0,0,2},{-2,0,0},{0,0,-2}},{}};
    auto d=clearWalkingRoom(diamond,{6,6},Vec3{},.1f);
    require(d && near(area(*d),3.24) && near(d->center.x,0,.02) && near(d->center.z,0,.02),"Rotated floor optimum");
    std::reverse(diamond.floor.begin(),diamond.floor.end());diamond.floor.push_back(diamond.floor.front());
    require(near(area(*clearWalkingRoom(diamond,{6,6},{},.1f)),3.24),"Winding and repeated last vertex");
    PhysicalRoom tri{{{-2,0,-1},{2,0,-1},{-2,0,2}},{}};
    auto t=clearWalkingRoom(tri,{5,5},{},0);
    require(t && near(area(*t),3,.001),"Continuous optimum inside a sloping edge");
    PhysicalRoom table{{},{{"table",{{-.7f,0,0},{0,0,-.9f},{.7f,0,0},{0,0,.9f}},.05f,1}}};
    auto away=clearWalkingRoom(table,{4,4},Vec3{1.4f,1.6f,.2f},.12f);
    require(away && near(away->area.width,1.06) && near(away->area.depth,3.76),"Rotated obstacle padded footprint");
    PhysicalRoom pocket{{},{{"screen",{{-2,0,-2},{2,0,-2},{2,0,2},{1,0,2},{1,0,-1},{-1,0,-1},{-1,0,2},{-2,0,2}},0,2}}};
    auto p=clearWalkingRoom(pocket,{4,4},Vec3{0,1,0},.125f);
    require(p && near(p->area.width,1.75)&&near(p->area.depth,2.75),"Usable bay inside a concave obstacle footprint");
    // A small island wholly within the STAGE cannot be missed by checking only the corners.
    PhysicalRoom pole{{},{{"post",rectangle(.12f,.17f,.126f,.176f),0,2}}};
    const auto avoided=clearWalkingRoom(pole,{4,4},Vec3{-1,1,-1},.10f);
    require(avoided && near(area(*avoided),3.8*1.97,.002),"Subcentimetre obstacle");
    PhysicalRoom invalid{{{-2,0,-2},{2,0,2},{2,0,-2},{-2,0,2}},{}};
    require(!clearWalkingRoom(invalid,{4,4}),"Reject self-intersecting floor");
    require(!clearWalkingRoom({}, {2,2},Vec3{0,0,NAN}),"Nonfinite physical start");
    invalid.floor.clear();invalid.features={{"unknown",{},0,1}};
    require(!clearWalkingRoom(invalid,{4,4}),"Invalid obstacle should fail closed");
}
}
int main()try{check();std::cout<<"Physical room polygons, anchored bounds and clearances passed\n";return 0;}
catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
