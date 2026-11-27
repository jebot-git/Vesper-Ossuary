#pragma once

namespace vesper::vr {
// Vertex irradiance for the thin-sheet material. Include in the per-light
// Gouraud loop; radiance already includes distance, cone and district gain.
inline constexpr const char* membraneLightGLSL=R"GLSL(
vec3 membraneTransmission(vec3 n,vec3 viewDir,vec3 toLight,vec3 radiance){
    float reverseIncidence=max(-dot(n,toLight),0.);
    float forwardScatter=smoothstep(.0,.9,-dot(viewDir,toLight));
    float throughSheet=reverseIncidence*(.20+.80*forwardScatter);
    return radiance*vec3(1.50,.65,.18)*throughSheet;
}
)GLSL";
}
