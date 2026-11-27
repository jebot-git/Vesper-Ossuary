#pragma once

namespace vesper::vr {
inline constexpr char tissuePaintGLSL[]=R"(
// The vascular mask is painted into the alpha of the existing ward atlas.
// Its dark cores represent veins, the middle range is congested tissue, and
// the paler margin gives way to unmarked albedo at one.
vec3 tissuePaint(vec3 albedo, float paint) {
    vec3 dye = mix(vec3(.34, .52, .92), vec3(.59, .43, .72), smoothstep(.16, .52, paint));
    dye = mix(dye, vec3(.90, .86, .70), smoothstep(.52, .80, paint));
    return albedo * mix(dye, vec3(1.), smoothstep(.80, 1., paint));
}
)";
}
