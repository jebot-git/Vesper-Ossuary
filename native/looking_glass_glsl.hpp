#pragma once
namespace vesper::vr {
// Project each reflected vertex onto the silver plane from the current eye.
// The world depth buffer still occludes the pane from adjoining corridors.
inline constexpr char glassVertex[]=R"GLSL(
layout(location=0) in vec3 world;
layout(location=1) in vec3 color;
uniform mat4 vp;
uniform vec4 glass;
uniform vec3 inward,eye;
out vec2 marks;
out vec3 silver;
out float side;
void main(){
    float observer=dot(eye-glass.xyz,inward);
    side=dot(world-glass.xyz,inward);
    vec3 reflected=world-2.*side*inward;
    vec3 p=eye+(reflected-eye)*(observer/max(.001,observer+max(side,0.)));
    vec3 d=p-glass.xyz;
    marks=vec2(dot(d,vec3(inward.z,0.,-inward.x)),d.y);
    // Compress reflected depth to a thin layer ahead of the silver backing.
    gl_Position=vp*vec4(p+inward*(.003+.003/(1.+max(side,0.))),1.);
    silver=vec3(.23,.34,.39)+vec3(.44,.46,.46)*sqrt(clamp(color,0.,1.));
}
)GLSL";
inline constexpr char glassFragment[]=R"GLSL(
uniform vec4 glass;
in vec2 marks;
in vec3 silver;
in float side;
out vec4 frag;
void main(){
    if(side<=0. || abs(marks.x)>glass.w || abs(marks.y)>.55)discard;
    frag=vec4(floor(silver*31.)/31.,1.);
}
)GLSL";
}
