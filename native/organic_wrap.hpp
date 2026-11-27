#pragma once

namespace vesper::vr {
inline constexpr const char* organicWrapGLSL=R"GLSL(
vec3 organicWrap(vec3 lit,vec3 surface,vec3 n,vec3 viewDir,vec3 keyDir,
                 vec3 keyColor,float rough,float metal,float mask){
    float facing=clamp(dot(n,keyDir),-1.,1.);
    // Red light scatters farther around a turn than blue. Neutral frontal
    // illumination keeps the artist's original bone and flesh colours.
    vec3 wrap=vec3(.87,.43,.23);
    vec3 diffuse=max(vec3(0.),(facing+wrap)/(1.+wrap));

    // A silhouette is a cheap thickness proxy on the single-surface assets.
    // Transmission needs both a light behind the object and a grazing view.
    float rim=1.-clamp(dot(n,viewDir),0.,1.);
    float backlight=smoothstep(.0,.85,-dot(viewDir,keyDir));
    vec3 transmission=vec3(.47,.18,.075)*(rim*rim)*backlight;

    // Replace part of the two-sided key light already in the Gouraud result.
    // Limit subtraction because the input is interpolated across coarse faces.
    float twoSided=diffuseFacing(n,-keyDir);
    vec3 delta=surface*keyColor*(diffuse+transmission-twoSided);
    float coverage=clamp(mask,0.,1.)*(1.-clamp(metal,0.,1.));
    float scatter=mix(.70,.94,clamp(rough,0.,1.));
    return lit+coverage*scatter*max(delta,-.75*lit);
}
)GLSL";
}
