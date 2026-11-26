#pragma once
#include "avatar.hpp"
#include "xr_hand_input.hpp"

namespace vesper {

// After xrSyncActions, sample both hands in the same reference space as the
// HMD. Render Avatar::mesh() in both eyes, with its two atlas batches.
inline void updateTrackedAvatar(Avatar& avatar,const Adventurer& player,
                               const hands::XrHandInput& input,XrSpace baseSpace,
                               XrTime predictedDisplayTime,iron::Vec3 eye,float torsoYaw) {
    std::array<hands::Input,2> states{
        input.sample(hands::Side::Left,baseSpace,predictedDisplayTime),
        input.sample(hands::Side::Right,baseSpace,predictedDisplayTime)};
    avatar.update(player,states,eye,torsoYaw);
}
} // namespace vesper
