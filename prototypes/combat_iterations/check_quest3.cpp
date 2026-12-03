#include "quest3_controls.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string_view>

namespace {

using namespace vesper::vr::combat_iter;
using namespace vesper::vr::combat_iter::quest3;
using vesper::hands::Pose;
using vesper::hands::Side;

void require(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "FAIL: " << msg << "\n";
        std::exit(1);
    }
}

void testTouchPlusButtonsAndAnalog() {
    static_assert(!TouchPlusInput::kAllowStickLocomotion,
                  "Quest 3 Touch Plus must not allow artificial stick locomotion");

    TouchPlusState st{};
    TouchPlusInput in{};
    in.pose = {{0.22f, 1.25f, -0.35f}, {0.f, 0.f, 0.f, 1.f}};
    st.update(in);
    require(!st.primaryHeld() && !st.primaryPressedEdge() && !st.primaryReleasedEdge(),
            "idle primary button has no edges");
    require(!st.secondaryHeld() && !st.secondaryPressedEdge(), "idle secondary button");
    require(!st.thumbstickClickHeld() && !st.thumbstickClickPressedEdge(), "idle thumbstick click");
    require(!st.triggerHeld() && !st.gripHeld(), "idle analog triggers not held");

    // Press A/X, B/Y, thumbstick click, capacitive touch, and over-range analog values
    in.btn_primary = true;
    in.btn_secondary = true;
    in.thumbstick_click = true;
    in.touch_trigger = true;
    in.touch_thumb = true;
    in.trigger = 1.4f; // should clamp to 1.0
    in.grip = 0.80f;
    st.update(in);

    require(st.primaryPressedEdge() && st.primaryHeld(), "primary pressed edge");
    require(st.secondaryPressedEdge() && st.secondaryHeld(), "secondary pressed edge");
    require(st.thumbstickClickPressedEdge() && st.thumbstickClickHeld(), "thumbstick click pressed edge");
    require(st.triggerPressedEdge() && st.triggerHeld(), "trigger pressed edge");
    require(st.gripPressedEdge() && st.gripHeld(), "grip pressed edge");
    require(st.triggerTouched() && st.thumbTouched(), "capacitive touch flags preserved");
    require(std::abs(st.current.trigger - 1.0f) < 1e-5f, "trigger clamped to 1.0");

    // Holding steady must not re-fire pressed edges
    st.update(in);
    require(!st.primaryPressedEdge() && st.primaryHeld(), "held primary does not re-fire edge");
    require(!st.secondaryPressedEdge() && st.secondaryHeld(), "held secondary does not re-fire edge");
    require(!st.thumbstickClickPressedEdge(), "held thumbstick click does not re-fire edge");
    require(!st.triggerPressedEdge() && !st.gripPressedEdge(), "held analog does not re-fire edge");

    // Hysteresis check: 0.50 is between release (0.35) and press (0.65), so no release edge yet
    in.trigger = 0.50f;
    in.grip = 0.45f;
    st.update(in);
    require(!st.triggerReleasedEdge() && !st.gripReleasedEdge(),
            "mid-hysteresis analog does not emit release edge");

    // Release everything (and test negative clamp)
    in.btn_primary = false;
    in.btn_secondary = false;
    in.thumbstick_click = false;
    in.touch_trigger = false;
    in.touch_thumb = false;
    in.trigger = -0.25f; // clamps to 0.0
    in.grip = 0.10f;
    st.update(in);

    require(st.primaryReleasedEdge() && !st.primaryHeld(), "primary released edge");
    require(st.secondaryReleasedEdge() && !st.secondaryHeld(), "secondary released edge");
    require(st.thumbstickClickReleasedEdge() && !st.thumbstickClickHeld(), "thumbstick click released edge");
    require(st.triggerReleasedEdge() && !st.triggerHeld(), "trigger released edge");
    require(st.gripReleasedEdge() && !st.gripHeld(), "grip released edge");
    require(std::abs(st.current.trigger) < 1e-5f, "negative trigger clamped to 0.0");

    // Verify hands::Input conversion for bare/armoured hand posing
    TouchPlusInput left_in{};
    left_in.pose = {{-0.20f, 1.30f, -0.35f}, {0.f, 0.f, 0.f, 1.f}};
    left_in.trigger = 0.75f;
    left_in.grip = 0.90f;
    left_in.btn_secondary = true; // Y on left controller
    const auto hi = left_in.toHandsInput(Side::Left);
    require(hi.grip.has_value() && hi.aim.has_value(), "toHandsInput populates grip and aim");
    require(hi.yDown && hi.triggerTouched && hi.thumbTouched, "toHandsInput maps Y and touch flags");
}

void testTrackingConeAndImuGrace() {
    TrackingVolume tv{};
    const Pose head{{0.f, 1.66f, 0.f}, {0.f, 0.f, 0.f, 1.f}};

    // Directly in front: optical
    require(tv.isInOpticalCone(head, {0.f, 1.55f, -0.45f}), "front hand is in optical cone");

    // Horizontal FOV ~150 deg (±75 deg): 70 deg in, 82 deg out
    const float rad70 = 70.f * iron::pi / 180.f;
    const float rad82 = 82.f * iron::pi / 180.f;
    require(tv.isInOpticalCone(head, {0.5f * std::sin(rad70), 1.66f, -0.5f * std::cos(rad70)}),
            "70 deg horizontal is inside 150 deg cone");
    require(!tv.isInOpticalCone(head, {0.5f * std::sin(rad82), 1.66f, -0.5f * std::cos(rad82)}),
            "82 deg horizontal is outside 150 deg cone");

    // Vertical FOV ~120 deg (±60 deg): 55 deg in, 68 deg out
    const float rad55 = 55.f * iron::pi / 180.f;
    const float rad68 = 68.f * iron::pi / 180.f;
    require(tv.isInOpticalCone(head, {0.f, 1.66f - 0.5f * std::sin(rad55), -0.5f * std::cos(rad55)}),
            "55 deg vertical is inside 120 deg cone");
    require(!tv.isInOpticalCone(head, {0.f, 1.66f - 0.5f * std::sin(rad68), -0.5f * std::cos(rad68)}),
            "68 deg vertical is outside 120 deg cone");

    // Behind-the-head reach: enters IMU grace window (0.35 s), then loses tracking
    const iron::Vec3 behind_head{0.20f, 1.48f, 0.25f};
    require(!tv.isInOpticalCone(head, behind_head), "behind-head position is outside optical cone");

    auto st = tv.updateHand(Side::Right, 0.10f, head, behind_head);
    require(st.quality == TrackingQuality::ImuGrace && st.isUsable() && !st.isOptical(),
            "0.10 s behind head stays in IMU grace");
    require(st.imu_remaining_s > 0.24f && st.imu_remaining_s < 0.26f,
            "IMU grace remaining is ~0.25 s after 0.10 s occlusion");

    st = tv.updateHand(Side::Right, 0.20f, head, behind_head); // total 0.30 s <= 0.35 s
    require(st.quality == TrackingQuality::ImuGrace && st.isUsable(),
            "0.30 s behind head still within 0.35 s IMU grace");

    st = tv.updateHand(Side::Right, 0.10f, head, behind_head); // total 0.40 s > 0.35 s
    require(st.quality == TrackingQuality::Lost && !st.isUsable() && st.imu_remaining_s == 0.f,
            "0.40 s behind head exceeds 0.35 s IMU grace and becomes Lost");

    // Returning hand to optical cone immediately restores Optical tracking
    st = tv.updateHand(Side::Right, 0.016f, head, {0.20f, 1.40f, -0.40f});
    require(st.quality == TrackingQuality::Optical && st.isOptical() && st.occluded_s == 0.f,
            "returning into cone restores Optical tracking immediately");
}

void testErgonomicQuest3Holsters() {
    TrackingVolume tv{};
    const std::array<float, 4> yaws{0.f, iron::pi * 0.5f, -iron::pi * 0.75f, iron::pi};
    for (float yaw : yaws) {
        const Pose head{{0.3f, 1.66f, -0.2f}, iron::angles(yaw)};
        for (size_t i = 0; i < static_cast<size_t>(Q3HolsterSlot::Count); ++i) {
            const auto slot = static_cast<Q3HolsterSlot>(i);
            const auto pos = TrackingVolume::holsterWorldPos(head, slot);
            require(tv.isInOpticalCone(head, pos),
                    "all 4 Quest 3 ergonomic holsters (hip + chest) must remain optically tracked");
        }
        // Contrast with legacy behind-back shoulder holster: outside optical cone
        const auto behind_back = head.p + iron::rotate(iron::angles(yaw), {0.20f, -0.18f, 0.22f});
        require(!tv.isInOpticalCone(head, behind_back),
                "behind-back shoulder position is outside optical cone");
    }

    // Verify 24-weapon swap through Quest3Rig ergonomic holsters stays optically tracked
    Quest3Rig q3{};
    const Pose head{{0.f, 1.66f, 0.f}, {0.f, 0.f, 0.f, 1.f}};
    TouchPlusInput l_in{}, r_in{};
    l_in.pose = {{-0.25f, 1.30f, -0.35f}, {0.f, 0.f, 0.f, 1.f}};
    r_in.pose = {{ 0.25f, 1.30f, -0.35f}, {0.f, 0.f, 0.f, 1.f}};
    q3.update(0.016f, head, l_in, r_in);

    // Cycle all 24 roster weapons through the 4 ergonomic holsters
    for (int w = 0; w < static_cast<int>(kRosterCount); ++w) {
        const auto slot = static_cast<Q3HolsterSlot>(w % static_cast<int>(Q3HolsterSlot::Count));
        q3.equipWeapon(Side::Right, -1);
        q3.setHolsterWeapon(slot, w);
        r_in.pose.p = q3.holsterWorldPos(slot);
        r_in.grip = 0.9f;
        q3.update(0.016f, head, l_in, r_in);

        require(q3.rightTracking().isOptical(), "right hand at Q3 holster stays optically tracked");
        require(q3.tryHolsterSwap(Side::Right), "holster swap succeeds at Q3 holster");
        require(q3.right().equipped_weapon == w, "drawn weapon matches roster index");
        require(q3.holsterWeapon(slot) == -1, "holster emptied after draw");
    }
    require(q3.haptics.countTag("holster_swap") == kRosterCount,
            "every holster swap emits holster_swap haptic cue");
}

void testHapticQueueAndAutoBrace() {
    HapticQueue q{};
    q.emitParryClang(Side::Right);
    q.emitRailLock(Side::Left);
    q.emitLeverSnap(Side::Right);
    q.emitCylinderClick(Side::Left);
    q.emitRuneComplete(Side::Left);
    q.emitLimbSever(Side::Right);
    q.emitBraceSnap(Side::Left);
    q.emit(Side::Right, 2.5f, 0.05f, 200.f, "clamped_hi");

    require(q.size() == 8, "8 cues queued");
    require(q.hasTag(Side::Right, "parry_clang"), "parry_clang queued on right");
    require(q.hasTag(Side::Left, "rail_lock"), "rail_lock queued on left");
    require(q.hasTag(Side::Right, "lever_snap"), "lever_snap queued on right");
    require(q.hasTag(Side::Left, "cylinder_click"), "cylinder_click queued on left");
    require(q.hasTag(Side::Left, "rune_complete"), "rune_complete queued on left");
    require(q.hasTag(Side::Right, "limb_sever"), "limb_sever queued on right");
    require(q.hasTag(Side::Left, "brace_snap"), "brace_snap queued on left");

    const auto drained = q.drain();
    require(drained.size() == 8 && q.empty(), "drain returns all cues and empties queue");
    for (const auto& c : drained) {
        require(c.amplitude >= 0.f && c.amplitude <= 1.f, "haptic amplitude clamped to [0..1]");
        require(c.duration_s > 0.f && c.frequency_hz > 0.f, "haptic duration and frequency positive");
    }
    require(std::abs(drained.back().amplitude - 1.f) < 1e-5f, "over-range amplitude clamped to 1.0");

    // Verify Quest3Rig auto-emits brace_snap when bracing a two-handed rifle
    Quest3Rig q3{};
    q3.equipWeapon(Side::Right, 18); // Abbey Positive (Rifle)
    const Pose head{{0.f, 1.66f, 0.f}, {0.f, 0.f, 0.f, 1.f}};
    TouchPlusInput l_in{}, r_in{};
    l_in.pose = {{-0.05f, 1.35f, -0.58f}, {0.f, 0.f, 0.f, 1.f}};
    r_in.pose = {{ 0.12f, 1.32f, -0.28f}, {0.f, 0.f, 0.f, 1.f}};
    r_in.grip = 0.9f;
    l_in.grip = 0.0f;
    q3.update(0.016f, head, l_in, r_in);
    require(!q3.twoHandedBraced() && !q3.haptics.hasTag("brace_snap"),
            "not braced until support grip held");

    l_in.grip = 0.9f;
    q3.update(0.016f, head, l_in, r_in);
    require(q3.twoHandedBraced(), "rifle is two-handed braced");
    require(q3.haptics.hasTag(Side::Left, "brace_snap") &&
            q3.haptics.hasTag(Side::Right, "brace_snap"),
            "bracing emits brace_snap haptic on both hands");
}

void testFrameChangeInvariance() {
    vesper::vr::PhysicalRoom room{};
    room.floor = {{-1.4f, 0.f, -1.4f}, {1.4f, 0.f, -1.4f}, {1.4f, 0.f, 1.4f}, {-1.4f, 0.f, 1.4f}};
    PlayspaceLocomotion loc{};
    require(loc.configure(room, {2.0f, 2.0f}, iron::Vec3{0.f, 1.66f, 0.f}),
            "PlayspaceLocomotion configures cleanly");

    Quest3Rig q3{};
    q3.equipWeapon(Side::Right, 0); // Hourhand Rapier
    q3.equipWeapon(Side::Left, 12); // Grafting Knuckle

    const Pose head_stage{{0.f, 1.66f, 0.f}, {0.f, 0.f, 0.f, 1.f}};
    TouchPlusInput l_stage{}, r_stage{};
    l_stage.pose = {{-0.25f, 1.28f, -0.38f}, {0.f, 0.f, 0.f, 1.f}};
    r_stage.pose = {{ 0.25f, 1.28f, -0.38f}, {0.f, 0.f, 0.f, 1.f}};
    l_stage.grip = 1.f;
    r_stage.grip = 1.f;

    // Initialize in initial stage frame
    q3.update(0.016f, loc.mapToWorld(head_stage),
              TouchPlusInput{loc.mapToWorld(l_stage.pose), 0.f, 1.f, false, false, false, false, false},
              TouchPlusInput{loc.mapToWorld(r_stage.pose), 0.f, 1.f, false, false, false, false, false});

    // Apply 10 rapid room-to-room stage teleports + rotations while player stands still
    for (int i = 1; i <= 10; ++i) {
        const Pose next_stage{{0.5f * static_cast<float>(i), 0.f, -0.6f * static_cast<float>(i)},
                              iron::angles(0.25f * static_cast<float>(i))};
        const Pose delta = loc.setStagePose(next_stage);

        TouchPlusInput l_world = l_stage;
        TouchPlusInput r_world = r_stage;
        l_world.pose = loc.mapToWorld(l_stage.pose);
        r_world.pose = loc.mapToWorld(r_stage.pose);

        q3.update(0.016f, loc.mapToWorld(head_stage), l_world, r_world, delta);

        require(q3.combinedMotionSpeed() < 1e-3f,
                "stage frameChange must induce zero false body/hand speed");
        require(!q3.right().cut_qualified && !q3.right().thrust_qualified,
                "stage frameChange must induce zero false melee swings or thrusts");
        require(!q3.left().cut_qualified && !q3.left().thrust_qualified,
                "stage frameChange must induce zero false off-hand swings");
        require(q3.leftTracking().isOptical() && q3.rightTracking().isOptical(),
                "stage frameChange must preserve optical tracking status");
    }

    // Return to exact stage anchor
    const Pose ret_delta = loc.returnToStageAnchor();
    TouchPlusInput l_world = l_stage;
    TouchPlusInput r_world = r_stage;
    l_world.pose = loc.mapToWorld(l_stage.pose);
    r_world.pose = loc.mapToWorld(r_stage.pose);
    q3.update(0.016f, loc.mapToWorld(head_stage), l_world, r_world, ret_delta);
    require(q3.combinedMotionSpeed() < 1e-3f, "returnToStageAnchor induces zero false speed");
    require(loc.anchorDriftMeters() < 1e-5f, "zero anchor drift after return");
}

} // namespace

int main() {
    testTouchPlusButtonsAndAnalog();
    testTrackingConeAndImuGrace();
    testErgonomicQuest3Holsters();
    testHapticQueueAndAutoBrace();
    testFrameChangeInvariance();
    std::cout << "check_quest3: ALL PASS\n";
    return 0;
}
