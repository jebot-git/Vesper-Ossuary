// Shared 24-weapon CC0 Infirmary Relic roster, 6DoF VR hand/rig tracking,
// and real room-scale playspace locomotion for combat iteration prototypes.
#pragma once

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#endif
#include "ammunition.hpp"
#include "physical_room.hpp"
#include "pistol_chambers.hpp"
#include "polearm_spin.hpp"
#include "rifle_handling.hpp"
#include "xr_hands.hpp"
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string_view>

namespace vesper::vr::combat_iter {

// ---------------------------------------------------------------------------
// 1. Complete 24-Weapon CC0 Infirmary Relic Roster (6/6/6/6)
// ---------------------------------------------------------------------------

enum class WeaponClass : uint8_t {
    Sword = 0,
    Polearm = 1,
    Pistol = 2,
    Rifle = 3,
};

inline constexpr std::string_view weaponClassName(WeaponClass c) noexcept {
    switch (c) {
        case WeaponClass::Sword:   return "sword";
        case WeaponClass::Polearm: return "polearm";
        case WeaponClass::Pistol:  return "pistol";
        case WeaponClass::Rifle:   return "rifle";
    }
    return "unknown";
}

inline constexpr bool isTwoHanded(WeaponClass c) noexcept {
    return c == WeaponClass::Polearm || c == WeaponClass::Rifle;
}

inline constexpr bool isRanged(WeaponClass c) noexcept {
    return c == WeaponClass::Pistol || c == WeaponClass::Rifle;
}

inline constexpr bool isMelee(WeaponClass c) noexcept {
    return c == WeaponClass::Sword || c == WeaponClass::Polearm;
}

// One distinct mechanical trait per weapon across all 24 roster entries.
enum class WeaponTrait : uint8_t {
    // 6 Swords
    NeedleThrust = 0,      // hourhand_rapier: extended parry window & thrust crit
    CenserTaper,           // last_processional: long forward-taper reach & riposte arc
    CrescentHook,          // pallid_moon: khopesh hook shreds guard on curved cuts
    BelliedCut,            // sainted_sabre: balanced convex belly & wide counter tolerance
    SerratedBleed,         // twilight_shear: serrated edge amplifies blood-spatter / posture bleed
    QuickParryDagger,      // vestry_shard: ultra-light fast parry & minimal slow-mo time cost

    // 6 Polearms
    LongReachPike,         // bone_ladder: max 1.383 m reach & superior spacing
    HookedScythe,          // merchant_scales: compact agile polearm with guard-strip sweep bonus
    TwinBladeSpin,         // mourning_oar: double-blade widens PolearmSpin projectile shield
    CrookSnare,            // requiem_crook: curved crook disrupts enemy stance on overhead sweep
    ShearCleaver,          // sunken_abbot: heavy halberd axe-head with peak posture shatter
    ArmorChisel,           // tithe_chisel: narrow pilum point pierces armoured posture on thrust

    // 6 Pistols (Night Study cylinder capacities: 4, 5, 6, 8, 10, 12)
    BalancedSix,           // baroness_glass (6): classic revolver with generous bolt-catch disk
    TenRoundDrum,          // borrowed_minute (10): 10-round sustained cylinder, rapid indexing
    QuadMagnum,            // condemned_visage (4): 4-round high-calibre parry-interrupt stagger
    CompassSight,          // pilgrims_compass (5): 5-round precision weak-point crit bonus
    SootScatter,           // sigil_fingers (8): 8-round close-range stun & coin-ricochet assist
    TwelveFanFire,         // vesper_bellows (12): 12-round rapid fan-fire, delays reload cost

    // 6 Lever-Action Rifles (side-port loaded, foregrip braced, manual lever cycle)
    HeavyBlunderLance,     // abbey_positive (6): heavy choir lance with high stagger & knockback
    FrostLodestone,        // chimes_of_ice (5): crisp lever-snap carbine with fast cycle window
    CrankVolley,           // comet_brood (4): overcharged shot, massive armor-shattering posture hit
    OraclePierce,          // dolmen_oracle (4): rail-piercing lance penetrating lined-up threats
    CompactCarbine,        // rook_of_frost (6): shortest/lightest rifle (0.795 m) for tight rooms
    TriuneHarpoon,         // triune_obelisk (5): high-velocity harpoon with weak-point crit bonus
};

struct WeaponSpec {
    uint8_t index;
    std::string_view slot_id;
    std::string_view label;
    std::string_view model_path;
    WeaponClass weapon_class;
    float length_m;
    float base_damage;
    float guard_pressure;
    float posture_damage;
    uint8_t capacity;          // pistols: 4,5,6,8,10,12; rifles: 4..6; melee: 0
    float mass_kg;
    WeaponTrait per_weapon_trait;
    std::string_view trait_name;
    float min_cut_travel_m;    // melee deliberate cut threshold (0 for ranged)
    float parry_window_s;      // deflection / parry grace window in seconds
};

inline constexpr size_t kRosterCount = 24;

inline constexpr std::array<WeaponSpec, kRosterCount> kRoster24{{
    // --- 6 Swords (0..5) ---
    {0,  "hourhand_rapier",   "Hourhand Rapier",          "models/sword/hourhand_rapier.md3",
     WeaponClass::Sword,   0.718f, 22.f, 16.f, 24.f, 0,  0.95f, WeaponTrait::NeedleThrust,      "needle_thrust",       0.13f, 0.135f},
    {1,  "last_processional", "Last Processional",        "models/sword/last_processional.md3",
     WeaponClass::Sword,   0.663f, 28.f, 24.f, 28.f, 0,  1.25f, WeaponTrait::CenserTaper,       "censer_taper",        0.15f, 0.115f},
    {2,  "pallid_moon",       "Pallid Moon",              "models/sword/pallid_moon.md3",
     WeaponClass::Sword,   0.577f, 25.f, 30.f, 26.f, 0,  1.10f, WeaponTrait::CrescentHook,      "crescent_hook",       0.13f, 0.110f},
    {3,  "sainted_sabre",     "Sainted Sabre",            "models/sword/sainted_sabre.md3",
     WeaponClass::Sword,   0.624f, 26.f, 22.f, 25.f, 0,  1.05f, WeaponTrait::BelliedCut,        "bellied_cut",         0.13f, 0.120f},
    {4,  "twilight_shear",    "Twilight Shear",           "models/sword/twilight_shear.md3",
     WeaponClass::Sword,   0.608f, 27.f, 23.f, 29.f, 0,  1.15f, WeaponTrait::SerratedBleed,     "serrated_bleed",      0.13f, 0.105f},
    {5,  "vestry_shard",      "Vestry Shard",             "models/sword/vestry_shard.md3",
     WeaponClass::Sword,   0.502f, 19.f, 14.f, 20.f, 0,  0.65f, WeaponTrait::QuickParryDagger,  "quick_parry_dagger",  0.12f, 0.145f},

    // --- 6 Polearms (6..11) ---
    {6,  "bone_ladder",       "Bone Ladder",              "models/polearm/bone_ladder.md3",
     WeaponClass::Polearm, 1.383f, 34.f, 36.f, 38.f, 0,  2.35f, WeaponTrait::LongReachPike,     "long_reach_pike",     0.18f, 0.110f},
    {7,  "merchant_scales",   "Merchant's Scales",        "models/polearm/merchant_scales.md3",
     WeaponClass::Polearm, 1.071f, 31.f, 42.f, 40.f, 0,  1.95f, WeaponTrait::HookedScythe,      "hooked_scythe",       0.16f, 0.115f},
    {8,  "mourning_oar",      "Mourning Oar",             "models/polearm/mourning_oar.md3",
     WeaponClass::Polearm, 1.228f, 33.f, 35.f, 36.f, 0,  2.20f, WeaponTrait::TwinBladeSpin,     "twin_blade_spin",     0.17f, 0.130f},
    {9,  "requiem_crook",     "Requiem Crook",            "models/polearm/requiem_crook.md3",
     WeaponClass::Polearm, 1.321f, 32.f, 44.f, 44.f, 0,  2.25f, WeaponTrait::CrookSnare,        "crook_snare",         0.17f, 0.110f},
    {10, "sunken_abbot",      "Proscenium Shear-Halberd", "models/polearm/sunken_abbot.md3",
     WeaponClass::Polearm, 1.370f, 38.f, 48.f, 50.f, 0,  2.65f, WeaponTrait::ShearCleaver,      "shear_cleaver",       0.18f, 0.100f},
    {11, "tithe_chisel",      "Tithe Chisel",             "models/polearm/tithe_chisel.md3",
     WeaponClass::Polearm, 1.311f, 35.f, 34.f, 46.f, 0,  2.10f, WeaponTrait::ArmorChisel,       "armor_chisel",        0.17f, 0.115f},

    // --- 6 Pistols (12..17) ---
    {12, "baroness_glass",    "Grafting Knuckle",         "models/pistol/baroness_glass.md3",
     WeaponClass::Pistol,  0.497f, 24.f, 18.f, 26.f, 6,  1.15f, WeaponTrait::BalancedSix,       "balanced_six",        0.0f,  0.125f},
    {13, "borrowed_minute",   "Napbreaker",               "models/pistol/borrowed_minute.md3",
     WeaponClass::Pistol,  0.400f, 20.f, 15.f, 21.f, 10, 1.25f, WeaponTrait::TenRoundDrum,      "ten_round_drum",      0.0f,  0.110f},
    {14, "condemned_visage",  "Breathmark Pistol",        "models/pistol/condemned_visage.md3",
     WeaponClass::Pistol,  0.388f, 34.f, 28.f, 42.f, 4,  1.30f, WeaponTrait::QuadMagnum,        "quad_magnum",         0.0f,  0.135f},
    {15, "pilgrims_compass",  "Azimuth Palm",             "models/pistol/pilgrims_compass.md3",
     WeaponClass::Pistol,  0.332f, 28.f, 20.f, 30.f, 5,  0.95f, WeaponTrait::CompassSight,      "compass_sight",       0.0f,  0.120f},
    {16, "sigil_fingers",     "Soot Cup",                 "models/pistol/sigil_fingers.md3",
     WeaponClass::Pistol,  0.339f, 21.f, 19.f, 25.f, 8,  1.05f, WeaponTrait::SootScatter,       "soot_scatter",        0.0f,  0.120f},
    {17, "vesper_bellows",    "Offset Palm",              "models/pistol/vesper_bellows.md3",
     WeaponClass::Pistol,  0.334f, 18.f, 14.f, 19.f, 12, 1.20f, WeaponTrait::TwelveFanFire,     "twelve_fan_fire",     0.0f,  0.110f},

    // --- 6 Lever-Action Rifles (18..23) ---
    {18, "abbey_positive",    "Abbey Positive",           "models/rifle/abbey_positive.md3",
     WeaponClass::Rifle,   1.185f, 46.f, 42.f, 52.f, 6,  3.60f, WeaponTrait::HeavyBlunderLance, "heavy_blunder_lance", 0.0f,  0.095f},
    {19, "chimes_of_ice",     "Chimes of Ice",            "models/rifle/chimes_of_ice.md3",
     WeaponClass::Rifle,   0.945f, 42.f, 34.f, 44.f, 5,  3.05f, WeaponTrait::FrostLodestone,    "frost_lodestone",     0.0f,  0.105f},
    {20, "comet_brood",       "Comet Brood",              "models/rifle/comet_brood.md3",
     WeaponClass::Rifle,   0.905f, 52.f, 48.f, 58.f, 4,  3.45f, WeaponTrait::CrankVolley,       "crank_volley",        0.0f,  0.095f},
    {21, "dolmen_oracle",     "Dolmen Oracle",            "models/rifle/dolmen_oracle.md3",
     WeaponClass::Rifle,   1.065f, 55.f, 45.f, 54.f, 4,  3.50f, WeaponTrait::OraclePierce,      "oracle_pierce",       0.0f,  0.100f},
    {22, "rook_of_frost",     "Rook of Frost",            "models/rifle/rook_of_frost.md3",
     WeaponClass::Rifle,   0.795f, 38.f, 30.f, 38.f, 6,  2.75f, WeaponTrait::CompactCarbine,    "compact_carbine",     0.0f,  0.115f},
    {23, "triune_obelisk",    "Triune Projector",         "models/rifle/triune_obelisk.md3",
     WeaponClass::Rifle,   1.130f, 48.f, 38.f, 48.f, 5,  3.35f, WeaponTrait::TriuneHarpoon,     "triune_harpoon",      0.0f,  0.105f},
}};

inline constexpr const WeaponSpec& weaponByIndex(size_t index) {
    return kRoster24.at(index);
}

inline constexpr std::optional<size_t> findWeaponIndex(std::string_view slot_id) noexcept {
    for (size_t i = 0; i < kRoster24.size(); ++i) {
        if (kRoster24[i].slot_id == slot_id) return i;
    }
    return std::nullopt;
}

inline constexpr const WeaponSpec* findWeapon(std::string_view slot_id) noexcept {
    if (const auto idx = findWeaponIndex(slot_id)) {
        return &kRoster24[*idx];
    }
    return nullptr;
}

inline constexpr size_t countByClass(WeaponClass cls) noexcept {
    size_t n = 0;
    for (const auto& w : kRoster24) {
        if (w.weapon_class == cls) ++n;
    }
    return n;
}

inline constexpr std::array<size_t, 6> weaponIndicesByClass(WeaponClass cls) noexcept {
    std::array<size_t, 6> out{};
    size_t k = 0;
    for (size_t i = 0; i < kRoster24.size() && k < out.size(); ++i) {
        if (kRoster24[i].weapon_class == cls) out[k++] = i;
    }
    return out;
}

// ---------------------------------------------------------------------------
// 2. SixDoFHandState & SixDoFRig (6DoF Tracking, Gestures, Holsters, Reframe)
// ---------------------------------------------------------------------------

enum class HolsterSlot : uint8_t {
    LeftHip = 0,
    RightHip = 1,
    BackLeft = 2,
    BackRight = 3,
    Count = 4,
};

inline hands::Pose composePose(const hands::Pose& a, const hands::Pose& b) {
    return {hands::apply(a, b.p), iron::normalized(iron::compose(a.q, b.q))};
}

inline hands::Pose computeFrameChange(const hands::Pose& prev, const hands::Pose& next) {
    hands::Pose delta{};
    delta.q = iron::normalized(iron::compose(next.q, hands::inverse(prev.q)));
    delta.p = next.p - iron::rotate(delta.q, prev.p);
    return delta;
}

inline iron::Vec3 angularVelocityBetween(iron::Quaternion prev_q, iron::Quaternion next_q, float dt) {
    if (dt <= 1e-6f) return {};
    iron::Quaternion dq = iron::normalized(iron::compose(next_q, hands::inverse(prev_q)));
    if (dq.w < 0.f) dq = {-dq.x, -dq.y, -dq.z, -dq.w};
    const iron::Vec3 v{dq.x, dq.y, dq.z};
    const float sin_half = iron::length(v);
    if (sin_half < 1e-6f) return {};
    const float angle = 2.f * std::atan2(sin_half, std::clamp(dq.w, 0.f, 1.f));
    return (v * (1.f / sin_half)) * (angle / dt);
}

struct SixDoFHandState {
    static constexpr float kCutMinDurationS    = 0.095f;
    static constexpr float kCutDefaultMinDistM = 0.120f;
    static constexpr float kCutMinSpeedMps     = 0.45f;
    static constexpr float kThrustMinAxialM    = 0.095f;
    static constexpr float kThrustMinDurationS = 0.055f;
    static constexpr int   kThrustMinSamples   = 3;
    static constexpr float kThrustPullbackM    = 0.060f;
    static constexpr float kPressThreshold     = 0.65f;
    static constexpr float kReleaseThreshold   = 0.35f;

    hands::Pose pose{};
    hands::Pose prev_pose{};
    iron::Vec3 linear_vel{};
    iron::Vec3 angular_vel{};
    float speed_mps = 0.f;

    float trigger = 0.f;
    float prev_trigger = 0.f;
    float squeeze = 0.f;
    float prev_squeeze = 0.f;
    bool grip_held = false;
    bool trigger_held = false;
    bool tracked = false;
    bool initialized = false;

    int equipped_weapon = -1; // index into kRoster24, or -1 for empty hand

    // Deliberate cut gesture state (combat/player-weapons.md: >= 95 ms, coherent travel)
    float cut_duration_s = 0.f;
    float cut_travel_m = 0.f;
    iron::Vec3 cut_start_pos{};
    iron::Vec3 cut_dir{0, 0, -1};
    bool cut_qualified = false;

    // Deliberate axial thrust gesture state (>= 9.5 cm axial, >= 55 ms, >= 3 samples)
    float thrust_duration_s = 0.f;
    float thrust_axial_m = 0.f;
    float thrust_peak_m = 0.f;
    int thrust_samples = 0;
    bool thrust_ready = true;
    bool thrust_qualified = false;

    bool triggerPressedEdge() const noexcept {
        return trigger >= kPressThreshold && prev_trigger < kPressThreshold;
    }
    bool triggerReleasedEdge() const noexcept {
        return trigger < kReleaseThreshold && prev_trigger >= kReleaseThreshold;
    }
    bool gripPressedEdge() const noexcept {
        return squeeze >= kPressThreshold && prev_squeeze < kPressThreshold;
    }
    bool gripReleasedEdge() const noexcept {
        return squeeze < kReleaseThreshold && prev_squeeze >= kReleaseThreshold;
    }

    iron::Vec3 forwardAxis() const noexcept {
        return iron::unit(iron::rotate(pose.q, {0, 0, -1}), {0, 0, -1});
    }
    iron::Vec3 upAxis() const noexcept {
        return iron::unit(iron::rotate(pose.q, {0, 1, 0}), {0, 1, 0});
    }

    void resetGestures() noexcept {
        cut_duration_s = 0.f;
        cut_travel_m = 0.f;
        cut_start_pos = pose.p;
        cut_dir = forwardAxis();
        cut_qualified = false;

        thrust_duration_s = 0.f;
        thrust_axial_m = 0.f;
        thrust_peak_m = 0.f;
        thrust_samples = 0;
        thrust_ready = true;
        thrust_qualified = false;
    }

    void reframePrevious(const hands::Pose& stage_delta) noexcept {
        if (!initialized) return;
        prev_pose = composePose(stage_delta, prev_pose);
        cut_start_pos = hands::apply(stage_delta, cut_start_pos);
    }

    void update(float dt, const hands::Pose& next_pose, float next_trigger, float next_squeeze,
                const hands::Pose& stage_delta = {}) {
        prev_trigger = trigger;
        prev_squeeze = squeeze;
        trigger = std::clamp(next_trigger, 0.f, 1.f);
        squeeze = std::clamp(next_squeeze, 0.f, 1.f);
        trigger_held = trigger >= kPressThreshold;
        grip_held = squeeze >= kPressThreshold;
        tracked = true;

        if (!initialized || dt <= 1e-6f || dt > 0.25f) {
            pose = next_pose;
            prev_pose = next_pose;
            linear_vel = {};
            angular_vel = {};
            speed_mps = 0.f;
            initialized = true;
            resetGestures();
            return;
        }

        // Subtract stage frameChange from the previous frame so platform/stage
        // moves never induce false velocity, cuts, or thrusts.
        prev_pose = composePose(stage_delta, pose);
        cut_start_pos = hands::apply(stage_delta, cut_start_pos);
        pose = next_pose;

        const iron::Vec3 dp = pose.p - prev_pose.p;
        linear_vel = dp * (1.f / dt);
        angular_vel = angularVelocityBetween(prev_pose.q, pose.q, dt);
        speed_mps = iron::length(linear_vel);

        const float min_cut_dist =
            (equipped_weapon >= 0 && equipped_weapon < static_cast<int>(kRosterCount) &&
             kRoster24[static_cast<size_t>(equipped_weapon)].min_cut_travel_m > 0.f)
                ? kRoster24[static_cast<size_t>(equipped_weapon)].min_cut_travel_m
                : kCutDefaultMinDistM;

        // --- Deliberate cut tracking ---
        const float step_len = iron::length(dp);
        if (speed_mps >= kCutMinSpeedMps && step_len > 1e-5f) {
            const iron::Vec3 step_dir = dp * (1.f / step_len);
            if (cut_duration_s <= 0.f) {
                cut_start_pos = prev_pose.p;
                cut_dir = step_dir;
                cut_travel_m = step_len;
                cut_duration_s = dt;
            } else if (iron::dot(step_dir, cut_dir) >= 0.35f) {
                cut_travel_m += step_len;
                cut_duration_s += dt;
                cut_dir = iron::unit(pose.p - cut_start_pos, step_dir);
            } else {
                // Reversing direction starts a fresh arc (oscillations do not qualify)
                cut_start_pos = prev_pose.p;
                cut_dir = step_dir;
                cut_travel_m = step_len;
                cut_duration_s = dt;
            }
            const float net_disp = iron::length(pose.p - cut_start_pos);
            cut_qualified = (cut_duration_s >= kCutMinDurationS &&
                             cut_travel_m >= min_cut_dist &&
                             net_disp >= min_cut_dist * 0.75f);
        } else {
            cut_duration_s = 0.f;
            cut_travel_m = 0.f;
            cut_start_pos = pose.p;
            cut_qualified = false;
        }

        // --- Deliberate axial thrust tracking ---
        const iron::Vec3 fwd = forwardAxis();
        const float axial_step = iron::dot(dp, fwd);
        thrust_qualified = false;
        if (axial_step > 0.002f) {
            if (thrust_ready) {
                thrust_axial_m += axial_step;
                thrust_duration_s += dt;
                thrust_samples += 1;
                thrust_peak_m = std::max(thrust_peak_m, thrust_axial_m);
                if (thrust_axial_m >= kThrustMinAxialM &&
                    thrust_duration_s >= kThrustMinDurationS &&
                    thrust_samples >= kThrustMinSamples) {
                    thrust_qualified = true;
                    thrust_ready = false; // require pullback before next jab
                }
            } else {
                thrust_axial_m += axial_step;
                thrust_peak_m = std::max(thrust_peak_m, thrust_axial_m);
            }
        } else if (axial_step < -0.001f) {
            thrust_axial_m += axial_step;
            if (!thrust_ready && (thrust_peak_m - thrust_axial_m) >= kThrustPullbackM) {
                thrust_ready = true;
                thrust_axial_m = 0.f;
                thrust_peak_m = 0.f;
                thrust_duration_s = 0.f;
                thrust_samples = 0;
            } else if (thrust_ready && thrust_axial_m < 0.f) {
                thrust_axial_m = 0.f;
                thrust_peak_m = 0.f;
                thrust_duration_s = 0.f;
                thrust_samples = 0;
            }
        }
    }
};

struct SixDoFRig {
    static constexpr float kMinBraceDistM = 0.16f;
    static constexpr float kMaxBraceDistM = 0.95f;

    hands::Pose head{};
    hands::Pose prev_head{};
    iron::Vec3 head_vel{};
    float head_speed_mps = 0.f;
    bool head_initialized = false;

    std::array<SixDoFHandState, 2> hand{};
    // Default holsters cover all 4 classes: LeftHip=Sword(0), RightHip=Pistol(12), BackLeft=Polearm(6), BackRight=Rifle(18).
    std::array<int, static_cast<size_t>(HolsterSlot::Count)> holster_weapons{0, 12, 6, 18};

    hands::Side primary_hand = hands::Side::Right;
    bool two_handed_braced = false;
    iron::Vec3 shaft_vector{};
    float brace_distance_m = 0.f;

    SixDoFHandState& left() noexcept { return hand[static_cast<size_t>(hands::Side::Left)]; }
    SixDoFHandState& right() noexcept { return hand[static_cast<size_t>(hands::Side::Right)]; }
    const SixDoFHandState& left() const noexcept { return hand[static_cast<size_t>(hands::Side::Left)]; }
    const SixDoFHandState& right() const noexcept { return hand[static_cast<size_t>(hands::Side::Right)]; }

    SixDoFHandState& primary() noexcept { return hand[static_cast<size_t>(primary_hand)]; }
    const SixDoFHandState& primary() const noexcept { return hand[static_cast<size_t>(primary_hand)]; }
    SixDoFHandState& support() noexcept {
        return hand[primary_hand == hands::Side::Right ? 0u : 1u];
    }
    const SixDoFHandState& support() const noexcept {
        return hand[primary_hand == hands::Side::Right ? 0u : 1u];
    }

    void equipWeapon(hands::Side side, int weapon_index) noexcept {
        auto& h = hand[static_cast<size_t>(side)];
        h.equipped_weapon = (weapon_index >= 0 && weapon_index < static_cast<int>(kRosterCount))
                                ? weapon_index
                                : -1;
        h.resetGestures();
    }

    void setHolsterWeapon(HolsterSlot slot, int weapon_index) noexcept {
        holster_weapons[static_cast<size_t>(slot)] =
            (weapon_index >= 0 && weapon_index < static_cast<int>(kRosterCount)) ? weapon_index : -1;
    }

    int holsterWeapon(HolsterSlot slot) const noexcept {
        return holster_weapons[static_cast<size_t>(slot)];
    }

    float headYaw() const noexcept {
        const iron::Vec3 fwd = iron::rotate(head.q, {0, 0, -1});
        return std::atan2(-fwd.x, -fwd.z);
    }

    iron::Vec3 holsterWorldPos(HolsterSlot slot) const noexcept {
        iron::Vec3 local{};
        switch (slot) {
            case HolsterSlot::LeftHip:   local = {-0.24f, -0.72f,  0.02f}; break;
            case HolsterSlot::RightHip:  local = { 0.24f, -0.72f,  0.02f}; break;
            case HolsterSlot::BackLeft:  local = {-0.20f, -0.18f,  0.22f}; break;
            case HolsterSlot::BackRight: local = { 0.20f, -0.18f,  0.22f}; break;
            case HolsterSlot::Count:     break;
        }
        return head.p + iron::rotate(iron::angles(headYaw()), local);
    }

    std::optional<HolsterSlot> nearestHolster(hands::Side side, float max_dist_m = 0.24f) const noexcept {
        const auto& h = hand[static_cast<size_t>(side)];
        float best_d = max_dist_m;
        std::optional<HolsterSlot> best;
        for (size_t i = 0; i < static_cast<size_t>(HolsterSlot::Count); ++i) {
            const auto slot = static_cast<HolsterSlot>(i);
            const float d = iron::length(h.pose.p - holsterWorldPos(slot));
            if (d <= best_d) {
                best_d = d;
                best = slot;
            }
        }
        return best;
    }

    // Draws from holster into empty hand, stows held weapon into empty holster,
    // or swaps held weapon with holstered weapon when within reach.
    bool tryHolsterSwap(hands::Side side, float max_dist_m = 0.24f) noexcept {
        const auto slot = nearestHolster(side, max_dist_m);
        if (!slot) return false;
        auto& h = hand[static_cast<size_t>(side)];
        auto& stored = holster_weapons[static_cast<size_t>(*slot)];
        if (h.equipped_weapon < 0 && stored < 0) return false;
        std::swap(h.equipped_weapon, stored);
        h.resetGestures();
        return true;
    }

    void update(float dt,
                const hands::Pose& next_head,
                const hands::Pose& left_pose, float left_trigger, float left_squeeze,
                const hands::Pose& right_pose, float right_trigger, float right_squeeze,
                const hands::Pose& stage_frame_change = {}) {
        if (!head_initialized || dt <= 1e-6f || dt > 0.25f) {
            head = next_head;
            prev_head = next_head;
            head_vel = {};
            head_speed_mps = 0.f;
            head_initialized = true;
        } else {
            prev_head = composePose(stage_frame_change, head);
            head = next_head;
            head_vel = (head.p - prev_head.p) * (1.f / dt);
            head_speed_mps = iron::length(head_vel);
        }

        left().update(dt, left_pose, left_trigger, left_squeeze, stage_frame_change);
        right().update(dt, right_pose, right_trigger, right_squeeze, stage_frame_change);

        // Two-handed shaft & brace calculation (primary grip -> support grip)
        const auto& prim = primary();
        const auto& supp = support();
        shaft_vector = supp.pose.p - prim.pose.p;
        brace_distance_m = iron::length(shaft_vector);

        const bool primary_is_two_handed =
            (prim.equipped_weapon >= 0 && prim.equipped_weapon < static_cast<int>(kRosterCount) &&
             isTwoHanded(kRoster24[static_cast<size_t>(prim.equipped_weapon)].weapon_class));
        two_handed_braced = primary_is_two_handed &&
                            prim.grip_held && supp.grip_held &&
                            brace_distance_m >= kMinBraceDistM &&
                            brace_distance_m <= kMaxBraceDistM;
    }

    // Combined physical body motion speed (m/s), invariant to stage frameChange.
    float combinedMotionSpeed() const noexcept {
        return std::max({head_speed_mps, left().speed_mps, right().speed_mps});
    }

    // Returns brace endpoints {primary, support} compatible with RifleLeverGesture.
    std::optional<std::pair<iron::Vec3, iron::Vec3>> bracePair() const noexcept {
        if (!two_handed_braced) return std::nullopt;
        return std::pair<iron::Vec3, iron::Vec3>{primary().pose.p, support().pose.p};
    }
};

// ---------------------------------------------------------------------------
// 3. PlayspaceLocomotion (Real Room-Scale Walking via clearWalkingRoom)
// ---------------------------------------------------------------------------

struct PlayspaceLocomotion {
    static constexpr float kDodgeLeanMinM    = 0.16f;
    static constexpr float kForwardLungeMinM = 0.22f;
    static constexpr float kCrouchMaxHeightM = 1.15f;

    ClearRoom clear_room{};
    bool has_clear_room = false;

    iron::Vec3 stage_anchor{0, 0, 0};
    hands::Pose stage_pose{};
    hands::Pose last_frame_change{};

    iron::Vec3 head_stage_pos{0, 1.66f, 0};
    iron::Vec3 prev_head_stage_pos{0, 1.66f, 0};
    iron::Vec3 head_xz_vel{};
    bool head_initialized = false;

    iron::Vec3 neutral_head_xz{0, 0, 0};
    float fixed_dodge_yaw = 0.f;

    float head_height_m = 1.66f;
    float lateral_displacement_m = 0.f;
    float forward_displacement_m = 0.f;

    bool dodge_lean_active = false;
    int dodge_lean_sign = 0; // -1 = left, +1 = right, 0 = none
    bool forward_lunge_active = false;
    bool crouched = false;

    bool configure(const PhysicalRoom& room,
                   dungeon::Playspace stage,
                   std::optional<iron::Vec3> start_head = std::nullopt,
                   float clearance = 0.12f) {
        const auto solved = vesper::vr::clearWalkingRoom(room, stage, start_head, clearance);
        if (!solved) {
            has_clear_room = false;
            return false;
        }
        clear_room = *solved;
        has_clear_room = true;
        stage_anchor = {0, 0, 0};
        stage_pose = {stage_anchor, {0, 0, 0, 1}};
        last_frame_change = {};
        if (start_head) {
            head_stage_pos = clampToClearRoom(*start_head);
            prev_head_stage_pos = head_stage_pos;
            neutral_head_xz = {head_stage_pos.x, 0.f, head_stage_pos.z};
            head_height_m = head_stage_pos.y;
            head_initialized = true;
        }
        return true;
    }

    iron::Vec3 clampToClearRoom(iron::Vec3 pos) const noexcept {
        if (!has_clear_room) return pos;
        const float half_w = clear_room.area.width * 0.5f;
        const float half_d = clear_room.area.depth * 0.5f;
        pos.x = std::clamp(pos.x, clear_room.center.x - half_w, clear_room.center.x + half_w);
        pos.z = std::clamp(pos.z, clear_room.center.z - half_d, clear_room.center.z + half_d);
        pos.y = std::max(0.25f, pos.y);
        return pos;
    }

    bool isInsideClearRoom(iron::Vec3 pos, float eps = 1e-4f) const noexcept {
        if (!has_clear_room) return false;
        const float half_w = clear_room.area.width * 0.5f + eps;
        const float half_d = clear_room.area.depth * 0.5f + eps;
        return std::abs(pos.x - clear_room.center.x) <= half_w &&
               std::abs(pos.z - clear_room.center.z) <= half_d;
    }

    // Locks the dodge/lunge reference frame (e.g., at enemy tell start) so
    // turning the head does not rotate the dodge axis.
    void setNeutralAnchor(iron::Vec3 head_pos, float facing_yaw = 0.f) noexcept {
        const auto clamped = clampToClearRoom(head_pos);
        neutral_head_xz = {clamped.x, 0.f, clamped.z};
        fixed_dodge_yaw = facing_yaw;
        lateral_displacement_m = 0.f;
        forward_displacement_m = 0.f;
        dodge_lean_active = false;
        dodge_lean_sign = 0;
        forward_lunge_active = false;
    }

    // Updates real physical head pose inside STAGE. Zero artificial stick-sliding.
    void update(float dt, iron::Vec3 raw_head_stage_pos) noexcept {
        const iron::Vec3 clamped = clampToClearRoom(raw_head_stage_pos);
        if (!head_initialized || dt <= 1e-6f || dt > 0.25f) {
            head_stage_pos = clamped;
            prev_head_stage_pos = clamped;
            head_xz_vel = {};
            head_initialized = true;
        } else {
            prev_head_stage_pos = head_stage_pos;
            head_stage_pos = clamped;
            head_xz_vel = {(head_stage_pos.x - prev_head_stage_pos.x) / dt,
                           0.f,
                           (head_stage_pos.z - prev_head_stage_pos.z) / dt};
        }

        head_height_m = head_stage_pos.y;
        crouched = head_height_m <= kCrouchMaxHeightM;

        const iron::Vec3 rel{head_stage_pos.x - neutral_head_xz.x, 0.f,
                             head_stage_pos.z - neutral_head_xz.z};
        const iron::Quaternion inv_yaw = hands::inverse(iron::angles(fixed_dodge_yaw));
        const iron::Vec3 local = iron::rotate(inv_yaw, rel);
        lateral_displacement_m = local.x;
        forward_displacement_m = -local.z; // -Z is forward in OpenXR / Vesper STAGE

        dodge_lean_active = std::abs(lateral_displacement_m) >= kDodgeLeanMinM;
        dodge_lean_sign = dodge_lean_active ? (lateral_displacement_m > 0.f ? 1 : -1) : 0;
        forward_lunge_active = forward_displacement_m >= kForwardLungeMinM;
    }

    iron::Vec3 headWorldPos() const noexcept {
        return hands::apply(stage_pose, head_stage_pos);
    }

    hands::Pose mapToWorld(const hands::Pose& stage_local) const noexcept {
        return composePose(stage_pose, stage_local);
    }

    // Moves the STAGE origin (e.g., room-to-room transition) and records the
    // exact frameChange delta for SixDoFRig subtraction.
    hands::Pose setStagePose(const hands::Pose& next_stage_pose) noexcept {
        last_frame_change = computeFrameChange(stage_pose, next_stage_pose);
        stage_pose = next_stage_pose;
        return last_frame_change;
    }

    // Returns the STAGE pose to the exact 0.0 m anchor (zero drift).
    hands::Pose returnToStageAnchor() noexcept {
        return setStagePose({stage_anchor, {0, 0, 0, 1}});
    }

    hands::Pose frameChange() const noexcept { return last_frame_change; }

    float anchorDriftMeters() const noexcept {
        return iron::length(stage_pose.p - stage_anchor);
    }
};

} // namespace vesper::vr::combat_iter
