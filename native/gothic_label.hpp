#pragma once
#include "lettering.hpp"

namespace vesper::vr {
inline void gothicLine(WorldMesh& mesh,Pose frame,std::string_view words,float y,float depth=-.88f,float px=.0036f,Vec3 ink={1,1,1}){
    lettering::line(mesh,frame,words,y,depth,px,ink);
}
}
