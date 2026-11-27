#pragma once

namespace vesper::vr {
inline constexpr char organicSheenGLSL[]=R"(
vec3 organicSheen(vec3 lit, vec3 surface, vec3 n, vec3 viewDir, vec3 keyDir,
                  vec3 keyColor, float rough, float metal, float mask) {
    float coverage = clamp(mask, 0., 1.) * (1. - clamp(metal, 0., 1.));
    float nl = max(dot(n, keyDir), 0.);
    vec3 sum = viewDir + keyDir;
    vec3 h = sum * inversesqrt(max(dot(sum, sum), 1e-6));
    float nh = clamp(dot(n, h), 0., 1.);
    float nv = clamp(dot(n, viewDir), 0., 1.);
    float r = clamp(rough, 0., 1.);

    // Smooth hide catches a tight glint within a larger damp patch. Rough
    // horn and leather retain the broad lobe with very little sharp return.
    float broad = pow(nh, mix(28., 6., r));
    float glint = pow(nh, 64.) * (1. - r);
    float edge = 1. - nv;
    float grazing = edge * edge;
    float pigment = dot(surface, vec3(.2126, .7152, .0722));
    float pooling = mix(1., .72, smoothstep(.025, .45, pigment));
    float film = (broad * (.11 + .34 * grazing) + glint * .18)
               * smoothstep(0., .48, nl) * pooling;
    return lit + keyColor * (coverage * film);
}
)";
}
