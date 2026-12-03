// Meta Quest 3 Touch Plus controller input, inside-out optical tracking volume
// with IMU grace window, ergonomic tracked holsters, and LRA haptic cue queue.
#pragma once

#include "roster_24.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace vesper::vr::combat_iter::quest3 {

// ---------------------------------------------------------------------------
// 1. Meta Quest 3 Touch Plus Controller State (No Stick Locomotion)
// ---------------------------------------------------------------------------

struct TouchPlusInput {
    static constexpr bool  kAllowStickLocomotion = false;
    static constexpr float kPressThreshold       = SixDoFHandState::kPressThreshold;
    static constexpr float kReleaseThreshold     = SixDoFHandState::kReleaseThreshold;

    hands::Pose pose{};
    float trigger = 0.f;          // analog index trigger [0..1]
    float grip = 0.f;             // analog side grip [0..1]
    bool btn_primary = false;     // A on Right controller, X on Left controller
    bool btn_secondary = false;   // B on Right controller, Y on Left controller
    bool thumbstick_click = false;// thumbstick press only; NO stick axes for locomotion
    bool touch_trigger = false;   // capacitive index trigger touch
    bool touch_thumb = false;     // capacitive thumb rest / button touch

    // Stateless edge helpers against a previous sample.
    bool primaryPressedEdge(const TouchPlusInput& prev) const noexcept {
        return btn_primary && !prev.btn_primary;
    }
    bool primaryReleasedEdge(const TouchPlusInput& prev) const noexcept {
        return !btn_primary && prev.btn_primary;
    }
    bool secondaryPressedEdge(const TouchPlusInput& prev) const noexcept {
        return btn_secondary && !prev.btn_secondary;
    }
    bool secondaryReleasedEdge(const TouchPlusInput& prev) const noexcept {
        return !btn_secondary && prev.btn_secondary;
    }
    bool thumbstickClickPressedEdge(const TouchPlusInput& prev) const noexcept {
        return thumbstick_click && !prev.thumbstick_click;
    }
    bool thumbstickClickReleasedEdge(const TouchPlusInput& prev) const noexcept {
        return !thumbstick_click && prev.thumbstick_click;
    }
    bool triggerPressedEdge(const TouchPlusInput& prev) const noexcept {
        return trigger >= kPressThreshold && prev.trigger < kPressThreshold;
    }
    bool triggerReleasedEdge(const TouchPlusInput& prev) const noexcept {
        return trigger < kReleaseThreshold && prev.trigger >= kReleaseThreshold;
    }
    bool gripPressedEdge(const TouchPlusInput& prev) const noexcept {
        return grip >= kPressThreshold && prev.grip < kPressThreshold;
    }
    bool gripReleasedEdge(const TouchPlusInput& prev) const noexcept {
        return grip < kReleaseThreshold && prev.grip >= kReleaseThreshold;
    }

    // Converts to vesper::hands::Input for bare/armoured hand posing.
    hands::Input toHandsInput(hands::Side side) const noexcept {
        hands::Input out{};
        out.grip = pose;
        out.aim = pose;
        out.trigger = std::clamp(trigger, 0.f, 1.f);
        out.squeeze = std::clamp(grip, 0.f, 1.f);
        out.triggerTouched = touch_trigger || out.trigger > 0.05f;
        out.thumbTouched = touch_thumb || btn_primary || btn_secondary || thumbstick_click;
        out.yDown = (side == hands::Side::Left) ? btn_secondary : false;
        return out;
    }
};

struct TouchPlusState {
    TouchPlusInput current{};
    TouchPlusInput prev{};
    bool initialized = false;

    void update(const TouchPlusInput& next) noexcept {
        TouchPlusInput clamped = next;
        clamped.trigger = std::clamp(clamped.trigger, 0.f, 1.f);
        clamped.grip = std::clamp(clamped.grip, 0.f, 1.f);
        prev = current;
        current = clamped;
        initialized = true;
    }

    void reset() noexcept {
        current = {};
        prev = {};
        initialized = false;
    }

    bool primaryHeld() const noexcept { return current.btn_primary; }
    bool secondaryHeld() const noexcept { return current.btn_secondary; }
    bool thumbstickClickHeld() const noexcept { return current.thumbstick_click; }
    bool triggerHeld() const noexcept { return current.trigger >= TouchPlusInput::kPressThreshold; }
    bool gripHeld() const noexcept { return current.grip >= TouchPlusInput::kPressThreshold; }
    bool triggerTouched() const noexcept { return current.touch_trigger; }
    bool thumbTouched() const noexcept { return current.touch_thumb; }

    bool primaryPressedEdge() const noexcept { return current.primaryPressedEdge(prev); }
    bool primaryReleasedEdge() const noexcept { return current.primaryReleasedEdge(prev); }
    bool secondaryPressedEdge() const noexcept { return current.secondaryPressedEdge(prev); }
    bool secondaryReleasedEdge() const noexcept { return current.secondaryReleasedEdge(prev); }
    bool thumbstickClickPressedEdge() const noexcept { return current.thumbstickClickPressedEdge(prev); }
    bool thumbstickClickReleasedEdge() const noexcept { return current.thumbstickClickReleasedEdge(prev); }
    bool triggerPressedEdge() const noexcept { return current.triggerPressedEdge(prev); }
    bool triggerReleasedEdge() const noexcept { return current.triggerReleasedEdge(prev); }
    bool gripPressedEdge() const noexcept { return current.gripPressedEdge(prev); }
    bool gripReleasedEdge() const noexcept { return current.gripReleasedEdge(prev); }
};

// ---------------------------------------------------------------------------
// 2. Quest 3 Inside-Out Tracking Volume & Ergonomic Optical Holsters
// ---------------------------------------------------------------------------

enum class TrackingQuality : uint8_t {
    Optical = 0,   // Inside Quest 3 camera frustum
    ImuGrace = 1,  // Outside frustum, within 0.35 s IMU-only prediction window
    Lost = 2,      // Outside frustum past IMU prediction window
};

inline constexpr std::string_view trackingQualityName(TrackingQuality q) noexcept {
    switch (q) {
        case TrackingQuality::Optical:  return "optical";
        case TrackingQuality::ImuGrace: return "imu_grace";
        case TrackingQuality::Lost:     return "lost";
    }
    return "unknown";
}

// Ergonomic Quest 3 holsters positioned inside the front-lower inside-out
// camera cone so 24-weapon swaps remain optically tracked.
enum class Q3HolsterSlot : uint8_t {
    LeftHip = 0,
    RightHip = 1,
    ChestLeft = 2,
    ChestRight = 3,
    Count = 4,
};

inline constexpr std::string_view q3HolsterName(Q3HolsterSlot slot) noexcept {
    switch (slot) {
        case Q3HolsterSlot::LeftHip:    return "left_hip";
        case Q3HolsterSlot::RightHip:   return "right_hip";
        case Q3HolsterSlot::ChestLeft:  return "chest_left";
        case Q3HolsterSlot::ChestRight: return "chest_right";
        case Q3HolsterSlot::Count:      return "count";
    }
    return "unknown";
}

struct HandTrackingStatus {
    TrackingQuality quality = TrackingQuality::Optical;
    bool in_optical_cone = true;
    float occluded_s = 0.f;
    float imu_remaining_s = 0.35f;

    bool isOptical() const noexcept { return quality == TrackingQuality::Optical; }
    bool isImuGrace() const noexcept { return quality == TrackingQuality::ImuGrace; }
    bool isLost() const noexcept { return quality == TrackingQuality::Lost; }
    bool isUsable() const noexcept { return quality != TrackingQuality::Lost; }
};

struct TrackingVolume {
    static constexpr float kDefaultHorizontalFovDeg = 150.f;
    static constexpr float kDefaultVerticalFovDeg   = 120.f;
    static constexpr float kDefaultMaxRangeM        = 1.60f;
    static constexpr float kDefaultImuGraceS        = 0.35f;

    float horizontal_fov_deg = kDefaultHorizontalFovDeg;
    float vertical_fov_deg   = kDefaultVerticalFovDeg;
    float max_range_m        = kDefaultMaxRangeM;
    float imu_grace_window_s = kDefaultImuGraceS;

    std::array<HandTrackingStatus, 2> hands{};

    static float headYaw(const hands::Pose& head) noexcept {
        const iron::Vec3 fwd = iron::rotate(head.q, {0, 0, -1});
        return std::atan2(-fwd.x, -fwd.z);
    }

    static iron::Vec3 holsterLocalOffset(Q3HolsterSlot slot) noexcept {
        // Head-yaw-aligned offsets in metres (-Z forward, +Y up, +X right).
        // Front-hip and collarbone/chest slings sit comfortably inside the
        // 150 deg H x 120 deg V Quest 3 inside-out camera frustum.
        switch (slot) {
            case Q3HolsterSlot::LeftHip:    return {-0.22f, -0.52f, -0.38f};
            case Q3HolsterSlot::RightHip:   return { 0.22f, -0.52f, -0.38f};
            case Q3HolsterSlot::ChestLeft:  return {-0.18f, -0.26f, -0.28f};
            case Q3HolsterSlot::ChestRight: return { 0.18f, -0.26f, -0.28f};
            case Q3HolsterSlot::Count:      break;
        }
        return {};
    }

    static iron::Vec3 holsterWorldPos(const hands::Pose& head, Q3HolsterSlot slot) noexcept {
        return head.p + iron::rotate(iron::angles(headYaw(head)), holsterLocalOffset(slot));
    }

    bool isInOpticalCone(const hands::Pose& head, iron::Vec3 world_pos) const noexcept {
        const iron::Vec3 rel = world_pos - head.p;
        const float dist = iron::length(rel);
        if (dist <= 1e-5f) return true;
        if (dist > max_range_m) return false;

        const iron::Vec3 local = iron::rotate(hands::inverse(head.q), rel);
        const float fwd = -local.z; // -Z is head forward in OpenXR / STAGE
        if (fwd <= 1e-5f) return false;

        constexpr float kDegToRad = iron::pi / 180.f;
        const float half_h_rad = (horizontal_fov_deg * 0.5f) * kDegToRad;
        const float half_v_rad = (vertical_fov_deg * 0.5f) * kDegToRad;

        const float h_angle = std::atan2(std::abs(local.x), fwd);
        const float v_angle = std::atan2(std::abs(local.y), fwd);
        return h_angle <= half_h_rad && v_angle <= half_v_rad;
    }

    HandTrackingStatus updateHand(hands::Side side, float dt,
                                  const hands::Pose& head, iron::Vec3 world_pos) noexcept {
        auto& st = hands[static_cast<size_t>(side)];
        const bool optical = isInOpticalCone(head, world_pos);
        st.in_optical_cone = optical;

        if (optical) {
            st.occluded_s = 0.f;
            st.imu_remaining_s = imu_grace_window_s;
            st.quality = TrackingQuality::Optical;
        } else {
            if (dt > 0.f) {
                st.occluded_s += dt;
            }
            st.imu_remaining_s = std::max(0.f, imu_grace_window_s - st.occluded_s);
            st.quality = (st.occluded_s <= imu_grace_window_s + 1e-5f)
                             ? TrackingQuality::ImuGrace
                             : TrackingQuality::Lost;
        }
        return st;
    }

    const HandTrackingStatus& status(hands::Side side) const noexcept {
        return hands[static_cast<size_t>(side)];
    }

    std::optional<Q3HolsterSlot> nearestHolster(const hands::Pose& head,
                                                iron::Vec3 hand_world_pos,
                                                float max_dist_m = 0.24f) const noexcept {
        float best_d = max_dist_m;
        std::optional<Q3HolsterSlot> best;
        for (size_t i = 0; i < static_cast<size_t>(Q3HolsterSlot::Count); ++i) {
            const auto slot = static_cast<Q3HolsterSlot>(i);
            const float d = iron::length(hand_world_pos - holsterWorldPos(head, slot));
            if (d <= best_d) {
                best_d = d;
                best = slot;
            }
        }
        return best;
    }

    void reset() noexcept {
        for (auto& st : hands) {
            st = HandTrackingStatus{};
            st.imu_remaining_s = imu_grace_window_s;
        }
    }
};

// ---------------------------------------------------------------------------
// 3. Touch Plus Haptic Cue Queue
// ---------------------------------------------------------------------------

struct HapticCue {
    hands::Side hand = hands::Side::Right;
    float amplitude = 0.f;       // [0..1]
    float duration_s = 0.f;      // seconds
    float frequency_hz = 160.f;  // Touch Plus LRA frequency (Hz)
    std::string_view tag{};
};

struct HapticQueue {
    std::vector<HapticCue> cues{};

    void emit(hands::Side hand, float amplitude, float duration_s,
              float frequency_hz, std::string_view tag) {
        cues.push_back(HapticCue{
            hand,
            std::clamp(amplitude, 0.f, 1.f),
            std::max(0.f, duration_s),
            std::max(0.f, frequency_hz),
            tag,
        });
    }

    void emit(const HapticCue& cue) {
        emit(cue.hand, cue.amplitude, cue.duration_s, cue.frequency_hz, cue.tag);
    }

    void emitBoth(float amplitude, float duration_s, float frequency_hz, std::string_view tag) {
        emit(hands::Side::Left, amplitude, duration_s, frequency_hz, tag);
        emit(hands::Side::Right, amplitude, duration_s, frequency_hz, tag);
    }

    // Named Touch Plus combat & handling haptic helpers.
    void emitParryClang(hands::Side hand, float intensity = 1.f) {
        emit(hand, 0.85f * intensity, 0.065f, 240.f, "parry_clang");
    }
    void emitRailLock(hands::Side hand, float intensity = 1.f) {
        emit(hand, 0.55f * intensity, 0.040f, 180.f, "rail_lock");
    }
    void emitLeverSnap(hands::Side hand, float intensity = 1.f) {
        emit(hand, 0.70f * intensity, 0.045f, 210.f, "lever_snap");
    }
    void emitCylinderClick(hands::Side hand, float intensity = 1.f) {
        emit(hand, 0.35f * intensity, 0.020f, 280.f, "cylinder_click");
    }
    void emitRuneComplete(hands::Side hand, float intensity = 1.f) {
        emit(hand, 0.80f * intensity, 0.110f, 140.f, "rune_complete");
    }
    void emitLimbSever(hands::Side hand, float intensity = 1.f) {
        emit(hand, 1.00f * intensity, 0.120f, 110.f, "limb_sever");
    }
    void emitBraceSnap(hands::Side hand, float intensity = 1.f) {
        emit(hand, 0.45f * intensity, 0.030f, 195.f, "brace_snap");
    }
    void emitHolsterSwap(hands::Side hand, float intensity = 1.f) {
        emit(hand, 0.40f * intensity, 0.025f, 175.f, "holster_swap");
    }

    size_t size() const noexcept { return cues.size(); }
    bool empty() const noexcept { return cues.empty(); }
    const std::vector<HapticCue>& pending() const noexcept { return cues; }

    bool hasTag(std::string_view tag) const noexcept {
        for (const auto& c : cues) {
            if (c.tag == tag) return true;
        }
        return false;
    }

    bool hasTag(hands::Side hand, std::string_view tag) const noexcept {
        for (const auto& c : cues) {
            if (c.hand == hand && c.tag == tag) return true;
        }
        return false;
    }

    size_t countTag(std::string_view tag) const noexcept {
        size_t n = 0;
        for (const auto& c : cues) {
            if (c.tag == tag) ++n;
        }
        return n;
    }

    std::vector<HapticCue> drain() {
        std::vector<HapticCue> out;
        out.swap(cues);
        return out;
    }

    void clear() noexcept { cues.clear(); }
};

// ---------------------------------------------------------------------------
// 4. Combined Quest3Rig
// ---------------------------------------------------------------------------

struct Quest3Rig {
    SixDoFRig rig{};
    std::array<TouchPlusState, 2> touch{};
    TrackingVolume tracking{};
    HapticQueue haptics{};

    // Quest 3 tracked holsters covering all 4 classes:
    // LeftHip=Sword(0), RightHip=Pistol(12), ChestLeft=Polearm(6), ChestRight=Rifle(18).
    std::array<int, static_cast<size_t>(Q3HolsterSlot::Count)> holster_weapons{0, 12, 6, 18};
    bool auto_brace_haptic = true;
    bool prev_two_handed_braced = false;

    SixDoFHandState& left() noexcept { return rig.left(); }
    SixDoFHandState& right() noexcept { return rig.right(); }
    const SixDoFHandState& left() const noexcept { return rig.left(); }
    const SixDoFHandState& right() const noexcept { return rig.right(); }
    SixDoFHandState& hand(hands::Side side) noexcept { return rig.hand[static_cast<size_t>(side)]; }
    const SixDoFHandState& hand(hands::Side side) const noexcept { return rig.hand[static_cast<size_t>(side)]; }
    SixDoFHandState& primary() noexcept { return rig.primary(); }
    const SixDoFHandState& primary() const noexcept { return rig.primary(); }
    SixDoFHandState& support() noexcept { return rig.support(); }
    const SixDoFHandState& support() const noexcept { return rig.support(); }

    const TouchPlusState& leftTouch() const noexcept { return touch[static_cast<size_t>(hands::Side::Left)]; }
    const TouchPlusState& rightTouch() const noexcept { return touch[static_cast<size_t>(hands::Side::Right)]; }
    const TouchPlusState& touchState(hands::Side side) const noexcept { return touch[static_cast<size_t>(side)]; }

    const HandTrackingStatus& leftTracking() const noexcept { return tracking.status(hands::Side::Left); }
    const HandTrackingStatus& rightTracking() const noexcept { return tracking.status(hands::Side::Right); }
    const HandTrackingStatus& trackingStatus(hands::Side side) const noexcept { return tracking.status(side); }

    // Button & analog edge helpers.
    bool primaryPressedEdge(hands::Side side) const noexcept { return touchState(side).primaryPressedEdge(); }
    bool primaryReleasedEdge(hands::Side side) const noexcept { return touchState(side).primaryReleasedEdge(); }
    bool secondaryPressedEdge(hands::Side side) const noexcept { return touchState(side).secondaryPressedEdge(); }
    bool secondaryReleasedEdge(hands::Side side) const noexcept { return touchState(side).secondaryReleasedEdge(); }
    bool thumbstickClickPressedEdge(hands::Side side) const noexcept {
        return touchState(side).thumbstickClickPressedEdge();
    }
    bool thumbstickClickReleasedEdge(hands::Side side) const noexcept {
        return touchState(side).thumbstickClickReleasedEdge();
    }
    bool triggerPressedEdge(hands::Side side) const noexcept { return touchState(side).triggerPressedEdge(); }
    bool triggerReleasedEdge(hands::Side side) const noexcept { return touchState(side).triggerReleasedEdge(); }
    bool gripPressedEdge(hands::Side side) const noexcept { return touchState(side).gripPressedEdge(); }
    bool gripReleasedEdge(hands::Side side) const noexcept { return touchState(side).gripReleasedEdge(); }

    void equipWeapon(hands::Side side, int weapon_index) noexcept {
        rig.equipWeapon(side, weapon_index);
    }

    void setHolsterWeapon(Q3HolsterSlot slot, int weapon_index) noexcept {
        holster_weapons[static_cast<size_t>(slot)] =
            (weapon_index >= 0 && weapon_index < static_cast<int>(kRosterCount)) ? weapon_index : -1;
    }

    int holsterWeapon(Q3HolsterSlot slot) const noexcept {
        return holster_weapons[static_cast<size_t>(slot)];
    }

    iron::Vec3 holsterWorldPos(Q3HolsterSlot slot) const noexcept {
        return TrackingVolume::holsterWorldPos(rig.head, slot);
    }

    std::optional<Q3HolsterSlot> nearestHolster(hands::Side side, float max_dist_m = 0.24f) const noexcept {
        return tracking.nearestHolster(rig.head, hand(side).pose.p, max_dist_m);
    }

    // Swaps held weapon with the nearest Quest 3 tracked holster slot.
    bool tryHolsterSwap(hands::Side side, float max_dist_m = 0.24f) {
        const auto slot = nearestHolster(side, max_dist_m);
        if (!slot) return false;
        auto& h = hand(side);
        auto& stored = holster_weapons[static_cast<size_t>(*slot)];
        if (h.equipped_weapon < 0 && stored < 0) return false;
        std::swap(h.equipped_weapon, stored);
        h.resetGestures();
        haptics.emitHolsterSwap(side);
        return true;
    }

    void update(float dt,
                const hands::Pose& head,
                const TouchPlusInput& left_in,
                const TouchPlusInput& right_in,
                const hands::Pose& stage_frame_change = {}) {
        touch[static_cast<size_t>(hands::Side::Left)].update(left_in);
        touch[static_cast<size_t>(hands::Side::Right)].update(right_in);

        const auto& lt = leftTouch().current;
        const auto& rt = rightTouch().current;

        rig.update(dt, head,
                   lt.pose, lt.trigger, lt.grip,
                   rt.pose, rt.trigger, rt.grip,
                   stage_frame_change);

        const auto l_status = tracking.updateHand(hands::Side::Left, dt, head, lt.pose.p);
        const auto r_status = tracking.updateHand(hands::Side::Right, dt, head, rt.pose.p);
        rig.left().tracked = l_status.isUsable();
        rig.right().tracked = r_status.isUsable();

        if (auto_brace_haptic && !prev_two_handed_braced && rig.two_handed_braced) {
            haptics.emitBraceSnap(rig.primary_hand);
            haptics.emitBraceSnap(rig.primary_hand == hands::Side::Right
                                      ? hands::Side::Left
                                      : hands::Side::Right);
        }
        prev_two_handed_braced = rig.two_handed_braced;
    }

    // Haptic forwarding helpers.
    void emitHaptic(hands::Side hand_side, float amplitude, float duration_s,
                    float frequency_hz, std::string_view tag) {
        haptics.emit(hand_side, amplitude, duration_s, frequency_hz, tag);
    }

    float combinedMotionSpeed() const noexcept { return rig.combinedMotionSpeed(); }
    bool twoHandedBraced() const noexcept { return rig.two_handed_braced; }
    std::optional<std::pair<iron::Vec3, iron::Vec3>> bracePair() const noexcept { return rig.bracePair(); }
};

} // namespace vesper::vr::combat_iter::quest3
