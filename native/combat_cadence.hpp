#pragma once
#include <algorithm>
#include <cmath>

namespace vesper::vr::cadence {
// The beat only schedules existing physical encounters; it never moves a hand,
// head or actor. Simulation time stops with the scene when paused.
inline constexpr double beat=.60;
inline constexpr double subdivision=beat*.5;
inline bool crossed(double now,double dt){
    if(!std::isfinite(now) || !std::isfinite(dt) || dt<=0)return false;
    return std::floor((now+1e-7)/beat)>std::floor((now-dt+1e-7)/beat);
}
inline float attackRate(float authoredReleaseFrame){
    const double authored=std::max(1.,double(authoredReleaseFrame))/30.;
    const double windup=std::max(2*beat,std::ceil((authored-1e-7)/beat)*beat);
    return float(std::min(1.,authored/windup));
}
inline float volleyDelay(float seconds){
    return seconds<=0?0.f:float(std::ceil((seconds-1e-6)/subdivision)*subdivision);
}
inline double answerWindow(double seconds){
    const double minimum=std::max(2*beat,seconds);
    return std::ceil((minimum-1e-7)/beat)*beat;
}
inline float recovery(bool wounded){return float(wounded?3*beat:4*beat);}
inline float pulse(double now){
    const double phase=std::fmod(std::max(0.,now),beat)/beat;
    return float(std::max(0.,1.-phase/.24));
}
}
