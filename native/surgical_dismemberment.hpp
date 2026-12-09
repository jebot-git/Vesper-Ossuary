#pragma once
// Surgical / Anatomical Dismemberment Combat System (Ported from Iteration 4)
// 4 physical anatomical hit zones (HeadBell, WeaponArm, LegsStilts, CoreSeal),
// cut-plane alignment precision bonuses, 5 vesper::Ammo anatomical interactions,
// physical flanking & crouching multipliers, functional limb-sever degradation,
// bleeding/burn/shock timers, detached limb physics, and multi-enemy encounter state.

#include "ammunition.hpp"
#include "simulation.hpp"
#include "xr_hands.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace vesper::vr::surgical {

using iron::Vec3;

// ---------------------------------------------------------------------------
// 1. Anatomical Hit Zones & 5-Band Physiology Progression
// ---------------------------------------------------------------------------

enum class HitZone : uint8_t {
    HeadBell = 0,
    WeaponArm = 1,
    LegsStilts = 2,
    CoreSeal = 3,
    OffhandArm = 4,
    Count = 5,
};

inline constexpr std::string_view hitZoneName(HitZone z) noexcept {
    switch (z) {
        case HitZone::HeadBell:   return "head_bell";
        case HitZone::WeaponArm:  return "weapon_arm";
        case HitZone::LegsStilts: return "legs_stilts";
        case HitZone::CoreSeal:   return "core_seal";
        case HitZone::OffhandArm: return "offhand_arm";
        case HitZone::Count:      return "count";
    }
    return "unknown";
}

enum class BossStage : uint8_t {
    None = 0,
    Stage1 = 1, // 100%-66% HP, intact
    Stage2 = 2, // 66%-33% HP OR >= 1 major limb severed
    Stage3 = 3, // < 33% HP OR >= 2 limbs severed (Core Seal splits open!)
};

inline constexpr std::string_view bossStageName(BossStage s) noexcept {
    switch (s) {
        case BossStage::None:   return "none";
        case BossStage::Stage1: return "stage_1";
        case BossStage::Stage2: return "stage_2";
        case BossStage::Stage3: return "stage_3";
    }
    return "none";
}

enum class BossMoveKind : uint8_t {
    PrimarySweep = 0,  // Heavy telegraphed primary weapon sweep
    OverheadSlam = 1,  // Cover-crushing overhead slam
    RangedVolley = 2,  // Floor-themed low-volume dangerous projectile
    OffhandCleave = 3, // Desperate offhand cleave (after weapon_arm severed)
    ChargeRush = 4,    // Cover-crushing gap-closing charge
    LowLungeDrag = 5,  // Frantic low lunging drag (after legs_lower severed)
    Stage3Combo = 6,   // High-stakes multi-beat Stage 3 combo slam/lunge
};

inline constexpr std::string_view bossMoveName(BossMoveKind m) noexcept {
    switch (m) {
        case BossMoveKind::PrimarySweep:  return "primary_sweep";
        case BossMoveKind::OverheadSlam:  return "overhead_slam";
        case BossMoveKind::RangedVolley:  return "ranged_volley";
        case BossMoveKind::OffhandCleave: return "offhand_cleave";
        case BossMoveKind::ChargeRush:    return "charge_rush";
        case BossMoveKind::LowLungeDrag:  return "low_lunge_drag";
        case BossMoveKind::Stage3Combo:   return "stage3_combo";
    }
    return "primary_sweep";
}

// ---------------------------------------------------------------------------
// 1b. Per-Boss Cinematic Intro & Choreography Profiles (All 8 Floor Bosses)
// ---------------------------------------------------------------------------

enum class BossCounterResponse : uint8_t {
    TimedParry = 0,       // Raise weapon guard in parry window -> sparks + 0.32x bullet-time + weakpoint window
    PhysicalDodge = 1,    // Physical VR lean/sidestep/duck -> air-whoosh + 0.32x bullet-time + weakpoint window
    CoverBlock = 2,       // Let Destructible Arena Cover absorb boss slam/volley -> boss overextends + weakpoint window
    CounterInterrupt = 3, // Strike/shoot telegraphing limb/bell during windup -> interrupt stagger + weakpoint window
};

inline constexpr std::string_view bossCounterResponseName(BossCounterResponse r) noexcept {
    switch (r) {
        case BossCounterResponse::TimedParry:       return "timed_parry";
        case BossCounterResponse::PhysicalDodge:    return "physical_dodge";
        case BossCounterResponse::CoverBlock:       return "cover_block";
        case BossCounterResponse::CounterInterrupt: return "counter_interrupt";
    }
    return "timed_parry";
}

enum class BossTelegraphKind : uint8_t {
    ParryableHeavyCleave = 0,
    ParryableThrust = 1,
    DodgeableOverheadSlam = 2,
    DodgeableBullCharge = 3,
    CoverableVolley = 4,
    InterruptibleBellToll = 5,
};

inline constexpr std::string_view bossTelegraphKindName(BossTelegraphKind k) noexcept {
    switch (k) {
        case BossTelegraphKind::ParryableHeavyCleave:  return "parryable_heavy_cleave";
        case BossTelegraphKind::ParryableThrust:       return "parryable_thrust";
        case BossTelegraphKind::DodgeableOverheadSlam: return "dodgeable_overhead_slam";
        case BossTelegraphKind::DodgeableBullCharge:   return "dodgeable_bull_charge";
        case BossTelegraphKind::CoverableVolley:       return "coverable_volley";
        case BossTelegraphKind::InterruptibleBellToll: return "interruptible_bell_toll";
    }
    return "parryable_heavy_cleave";
}

inline constexpr uint8_t hitZoneBit(HitZone z) noexcept {
    return static_cast<uint8_t>(1u << static_cast<uint8_t>(z));
}

struct BossIntroProfile {
    int floor = 0;
    std::string_view boss_id = "boss_floor_01";
    std::string_view title = "Vesper Plague Chirurgeon";
    std::string_view intro_name = "censer_drop_slam";
    float duration_s = 3.0f;
    float cam_start_dist_m = 6.6f;
    float cam_end_dist_m = 3.55f;
    float cam_arc_yaw_rad = 0.34f;
    float cam_start_eye_y = 1.66f;
    float cam_end_eye_y = 1.12f;
    float cam_look_height_frac = 0.62f;
    float drop_start_elevation_m = 0.0f;
    float crouch_unfold_drop_m = 0.0f;
    Vec3 vfx_primary{0.42f, 0.92f, 0.34f};
    Vec3 vfx_secondary{0.85f, 0.78f, 0.28f};
    std::string_view sfx_burst_cue = "contact_blunt_stagger";
};

struct BossPatternMove {
    std::string_view name = "censer_arc_cleave";
    BossMoveKind base_move = BossMoveKind::PrimarySweep;
    BossTelegraphKind telegraph = BossTelegraphKind::ParryableHeavyCleave;
    BossCounterResponse response = BossCounterResponse::TimedParry;
    HitZone telegraph_zone = HitZone::WeaponArm;
    float windup_s = 0.68f;
    float exposure_duration_s = 3.10f;
    int base_damage = 19;
};

struct BossStagePlan {
    uint8_t active_weakpoint_mask = hitZoneBit(HitZone::WeaponArm);
    std::array<BossPatternMove, 3> moves{};
};

struct BossChoreographyProfile {
    BossIntroProfile intro{};
    std::array<BossStagePlan, 3> stages{}; // index 0 = Stage 1, 1 = Stage 2, 2 = Stage 3
};

// Strictly level-horizon (roll == 0) camera pose looking from `camPos` toward `lookTarget`.
// Guarantees right.y == 0 and up.y > 0 for VR comfort.
inline hands::Pose levelHorizonLookPose(Vec3 camPos, Vec3 lookTarget) noexcept {
    const Vec3 delta = lookTarget - camPos;
    const float horiz = std::hypot(delta.x, delta.z);
    const float yaw = (horiz > 1e-4f) ? std::atan2(-delta.x, -delta.z) : 0.f;
    const float pitch = std::clamp(std::atan2(delta.y, std::max(horiz, 1e-4f)), -0.68f, 0.68f);
    // Pure Y-yaw followed by local X-pitch guarantees right vector = (cos(yaw), 0, -sin(yaw)) -> roll == 0!
    const auto q = iron::compose(iron::angles(yaw), hands::axisAngle(Vec3{1.f, 0.f, 0.f}, pitch));
    return hands::Pose{camPos, q};
}

inline const BossChoreographyProfile& bossChoreographyForFloor(int floor) noexcept {
    using M = BossMoveKind;
    using T = BossTelegraphKind;
    using R = BossCounterResponse;
    using Z = HitZone;
    static const std::array<BossChoreographyProfile, 8> kProfiles{{
        // Floor 0: boss_floor_01 — Vesper Plague Chirurgeon (censer-drop slam)
        {
            BossIntroProfile{
                0, "boss_floor_01", "Vesper Plague Chirurgeon", "censer_drop_slam",
                3.00f, 6.60f, 3.50f,  0.34f, 1.66f, 1.12f, 0.62f, 0.52f, 0.00f,
                {0.46f, 0.94f, 0.30f}, {0.92f, 0.78f, 0.24f}, "contact_blunt_stagger"
            },
            {{
                BossStagePlan{
                    static_cast<uint8_t>(hitZoneBit(Z::WeaponArm) | hitZoneBit(Z::LegsStilts)),
                    {{
                        {"censer_arc_cleave",     M::PrimarySweep, T::ParryableHeavyCleave,  R::TimedParry,       Z::WeaponArm,  0.68f, 3.20f, 19},
                        {"plague_drop_slam",      M::OverheadSlam, T::DodgeableOverheadSlam, R::PhysicalDodge,    Z::WeaponArm,  0.76f, 3.10f, 23},
                        {"miasma_thurible_spray", M::RangedVolley, T::CoverableVolley,       R::CoverBlock,       Z::OffhandArm, 0.66f, 3.15f, 18},
                    }}
                },
                BossStagePlan{
                    static_cast<uint8_t>(hitZoneBit(Z::OffhandArm) | hitZoneBit(Z::HeadBell)),
                    {{
                        {"lancet_reap_thrust",    M::OffhandCleave, T::ParryableThrust,       R::TimedParry,       Z::OffhandArm, 0.60f, 3.05f, 21},
                        {"pestilent_bell_toll",   M::RangedVolley,  T::InterruptibleBellToll, R::CounterInterrupt, Z::HeadBell,   0.78f, 3.30f, 20},
                        {"fumigator_bull_charge", M::ChargeRush,    T::DodgeableBullCharge,   R::PhysicalDodge,    Z::LegsStilts, 0.64f, 3.10f, 24},
                    }}
                },
                BossStagePlan{
                    static_cast<uint8_t>(hitZoneBit(Z::CoreSeal) | hitZoneBit(Z::HeadBell)),
                    {{
                        {"vesper_plague_flurry",  M::Stage3Combo,  T::ParryableHeavyCleave,  R::TimedParry,       Z::WeaponArm,  0.54f, 3.25f, 25},
                        {"septic_cathedral_slam", M::OverheadSlam, T::DodgeableOverheadSlam, R::PhysicalDodge,    Z::OffhandArm, 0.62f, 3.20f, 26},
                        {"quarantine_dirge_toll", M::RangedVolley, T::InterruptibleBellToll, R::CounterInterrupt, Z::HeadBell,   0.72f, 3.40f, 22},
                    }}
                }
            }}
        },
        // Floor 1: boss_floor_02 — Sutured Vivisection Colossus (chain unfold)
        {
            BossIntroProfile{
                1, "boss_floor_02", "Sutured Vivisection Colossus", "chain_unfold",
                3.05f, 6.75f, 3.60f, -0.36f, 1.66f, 1.08f, 0.64f, 0.00f, 0.72f,
                {0.94f, 0.24f, 0.20f}, {0.96f, 0.76f, 0.42f}, "contact_parry_steel"
            },
            {{
                BossStagePlan{
                    static_cast<uint8_t>(hitZoneBit(Z::WeaponArm) | hitZoneBit(Z::OffhandArm)),
                    {{
                        {"bone_saw_cleave",       M::PrimarySweep, T::ParryableHeavyCleave,  R::TimedParry,       Z::WeaponArm,  0.68f, 3.15f, 20},
                        {"shackle_hook_thrust",   M::OffhandCleave,T::ParryableThrust,       R::TimedParry,       Z::OffhandArm, 0.64f, 3.10f, 19},
                        {"arterial_clot_volley",  M::RangedVolley, T::CoverableVolley,       R::CoverBlock,       Z::WeaponArm,  0.68f, 3.15f, 18},
                    }}
                },
                BossStagePlan{
                    static_cast<uint8_t>(hitZoneBit(Z::LegsStilts) | hitZoneBit(Z::HeadBell)),
                    {{
                        {"theatre_gurney_charge", M::ChargeRush,   T::DodgeableBullCharge,   R::PhysicalDodge,    Z::LegsStilts, 0.62f, 3.10f, 24},
                        {"vivisector_drop_crush", M::OverheadSlam, T::DodgeableOverheadSlam, R::CoverBlock,       Z::WeaponArm,  0.70f, 3.15f, 24},
                        {"suture_howl_toll",      M::RangedVolley, T::InterruptibleBellToll, R::CounterInterrupt, Z::HeadBell,   0.76f, 3.25f, 20},
                    }}
                },
                BossStagePlan{
                    static_cast<uint8_t>(hitZoneBit(Z::CoreSeal) | hitZoneBit(Z::WeaponArm)),
                    {{
                        {"chained_frenzy_combo",  M::Stage3Combo,  T::ParryableHeavyCleave,  R::TimedParry,       Z::WeaponArm,  0.54f, 3.30f, 26},
                        {"colossus_rib_charge",   M::ChargeRush,   T::DodgeableBullCharge,   R::PhysicalDodge,    Z::LegsStilts, 0.58f, 3.20f, 25},
                        {"marrow_rupture_slam",   M::OverheadSlam, T::DodgeableOverheadSlam, R::CoverBlock,       Z::OffhandArm, 0.62f, 3.25f, 26},
                    }}
                }
            }}
        },
        // Floor 2: boss_floor_03 — Caisson Boiler Juggernaut (pressurized steam burst)
        {
            BossIntroProfile{
                2, "boss_floor_03", "Caisson Boiler Juggernaut", "pressurized_steam_burst",
                2.95f, 6.50f, 3.45f,  0.30f, 1.66f, 1.15f, 0.60f, 0.00f, 0.25f,
                {0.98f, 0.64f, 0.18f}, {0.72f, 0.96f, 0.34f}, "contact_blunt_stagger"
            },
            {{
                BossStagePlan{
                    static_cast<uint8_t>(hitZoneBit(Z::LegsStilts) | hitZoneBit(Z::WeaponArm)),
                    {{
                        {"piston_hammer_slam",    M::OverheadSlam, T::DodgeableOverheadSlam, R::PhysicalDodge,    Z::WeaponArm,  0.74f, 3.20f, 23},
                        {"furnace_flange_cleave", M::PrimarySweep, T::ParryableHeavyCleave,  R::TimedParry,       Z::WeaponArm,  0.66f, 3.15f, 20},
                        {"caustic_vent_barrage",  M::RangedVolley, T::CoverableVolley,       R::CoverBlock,       Z::HeadBell,   0.66f, 3.10f, 19},
                    }}
                },
                BossStagePlan{
                    static_cast<uint8_t>(hitZoneBit(Z::HeadBell) | hitZoneBit(Z::OffhandArm)),
                    {{
                        {"boiler_ram_charge",     M::ChargeRush,   T::DodgeableBullCharge,   R::CoverBlock,       Z::LegsStilts, 0.62f, 3.25f, 25},
                        {"valve_whistle_toll",    M::RangedVolley, T::InterruptibleBellToll, R::CounterInterrupt, Z::HeadBell,   0.76f, 3.30f, 21},
                        {"slag_wrench_thrust",    M::OffhandCleave,T::ParryableThrust,       R::TimedParry,       Z::OffhandArm, 0.60f, 3.05f, 22},
                    }}
                },
                BossStagePlan{
                    static_cast<uint8_t>(hitZoneBit(Z::CoreSeal) | hitZoneBit(Z::LegsStilts)),
                    {{
                        {"overpressure_combo",    M::Stage3Combo,  T::ParryableHeavyCleave,  R::TimedParry,       Z::WeaponArm,  0.54f, 3.30f, 26},
                        {"caisson_meltdown_slam", M::OverheadSlam, T::DodgeableOverheadSlam, R::PhysicalDodge,    Z::WeaponArm,  0.60f, 3.20f, 27},
                        {"locomotive_bull_rush",  M::ChargeRush,   T::DodgeableBullCharge,   R::CoverBlock,       Z::LegsStilts, 0.58f, 3.35f, 26},
                    }}
                }
            }}
        },
        // Floor 3: boss_floor_04 — Frost-Glass Briar Matriarch (crystalline petal step)
        {
            BossIntroProfile{
                3, "boss_floor_04", "Frost-Glass Briar Matriarch", "crystalline_petal_step",
                3.00f, 6.80f, 3.65f, -0.40f, 1.66f, 1.18f, 0.66f, 0.22f, 0.00f,
                {0.48f, 0.90f, 1.00f}, {0.92f, 0.98f, 1.00f}, "contact_parry_steel"
            },
            {{
                BossStagePlan{
                    static_cast<uint8_t>(hitZoneBit(Z::HeadBell) | hitZoneBit(Z::WeaponArm)),
                    {{
                        {"briar_glass_thrust",    M::PrimarySweep, T::ParryableThrust,       R::TimedParry,       Z::WeaponArm,  0.64f, 3.15f, 20},
                        {"glacier_shard_volley",  M::RangedVolley, T::CoverableVolley,       R::CoverBlock,       Z::HeadBell,   0.64f, 3.20f, 19},
                        {"thorn_crown_chime",     M::RangedVolley, T::InterruptibleBellToll, R::CounterInterrupt, Z::HeadBell,   0.78f, 3.25f, 19},
                    }}
                },
                BossStagePlan{
                    static_cast<uint8_t>(hitZoneBit(Z::OffhandArm) | hitZoneBit(Z::LegsStilts)),
                    {{
                        {"petal_pirouette_slash", M::OffhandCleave,T::ParryableHeavyCleave,  R::TimedParry,       Z::OffhandArm, 0.58f, 3.10f, 22},
                        {"frost_lance_charge",    M::ChargeRush,   T::DodgeableBullCharge,   R::PhysicalDodge,    Z::LegsStilts, 0.60f, 3.15f, 24},
                        {"conservatory_hail_slam",M::OverheadSlam, T::DodgeableOverheadSlam, R::CoverBlock,       Z::WeaponArm,  0.66f, 3.15f, 23},
                    }}
                },
                BossStagePlan{
                    static_cast<uint8_t>(hitZoneBit(Z::CoreSeal) | hitZoneBit(Z::OffhandArm)),
                    {{
                        {"shattered_mirror_combo",M::Stage3Combo,  T::ParryableThrust,       R::TimedParry,       Z::WeaponArm,  0.52f, 3.30f, 25},
                        {"winter_requiem_chime",  M::RangedVolley, T::InterruptibleBellToll, R::CounterInterrupt, Z::HeadBell,   0.70f, 3.40f, 23},
                        {"crystalline_dive_slam", M::OverheadSlam, T::DodgeableOverheadSlam, R::PhysicalDodge,    Z::OffhandArm, 0.58f, 3.25f, 26},
                    }}
                }
            }}
        },
        // Floor 4: boss_floor_05 — Drowned Choir Behemoth (nave mist & bell toll)
        {
            BossIntroProfile{
                4, "boss_floor_05", "Drowned Choir Behemoth", "nave_mist_bell_toll",
                3.10f, 6.70f, 3.55f,  0.38f, 1.66f, 1.10f, 0.63f, 0.00f, 0.48f,
                {0.24f, 0.78f, 0.82f}, {0.88f, 0.82f, 0.44f}, "contact_blunt_stagger"
            },
            {{
                BossStagePlan{
                    static_cast<uint8_t>(hitZoneBit(Z::HeadBell) | hitZoneBit(Z::LegsStilts)),
                    {{
                        {"sunken_bell_toll",      M::RangedVolley, T::InterruptibleBellToll, R::CounterInterrupt, Z::HeadBell,   0.80f, 3.35f, 20},
                        {"anchor_flail_slam",     M::OverheadSlam, T::DodgeableOverheadSlam, R::PhysicalDodge,    Z::WeaponArm,  0.74f, 3.15f, 23},
                        {"nave_bilge_volley",     M::RangedVolley, T::CoverableVolley,       R::CoverBlock,       Z::OffhandArm, 0.68f, 3.15f, 19},
                    }}
                },
                BossStagePlan{
                    static_cast<uint8_t>(hitZoneBit(Z::WeaponArm) | hitZoneBit(Z::OffhandArm)),
                    {{
                        {"riptide_cleaver_sweep", M::PrimarySweep, T::ParryableHeavyCleave,  R::TimedParry,       Z::WeaponArm,  0.60f, 3.15f, 22},
                        {"drowned_surge_charge",  M::ChargeRush,   T::DodgeableBullCharge,   R::PhysicalDodge,    Z::LegsStilts, 0.62f, 3.10f, 24},
                        {"choir_censer_thrust",   M::OffhandCleave,T::ParryableThrust,       R::TimedParry,       Z::OffhandArm, 0.58f, 3.10f, 22},
                    }}
                },
                BossStagePlan{
                    static_cast<uint8_t>(hitZoneBit(Z::CoreSeal) | hitZoneBit(Z::HeadBell)),
                    {{
                        {"abyssal_knell_toll",    M::RangedVolley, T::InterruptibleBellToll, R::CounterInterrupt, Z::HeadBell,   0.70f, 3.45f, 24},
                        {"deluge_behemoth_combo", M::Stage3Combo,  T::ParryableHeavyCleave,  R::TimedParry,       Z::WeaponArm,  0.54f, 3.25f, 26},
                        {"tidal_keel_slam",       M::OverheadSlam, T::DodgeableOverheadSlam, R::CoverBlock,       Z::OffhandArm, 0.60f, 3.25f, 26},
                    }}
                }
            }}
        },
        // Floor 5: boss_floor_06 — Pendular Clockwork Archon (astrolabe unlock)
        {
            BossIntroProfile{
                5, "boss_floor_06", "Pendular Clockwork Archon", "astrolabe_unlock",
                3.00f, 6.85f, 3.60f, -0.34f, 1.66f, 1.14f, 0.65f, 0.35f, 0.00f,
                {0.98f, 0.84f, 0.36f}, {0.96f, 0.96f, 0.92f}, "contact_parry_steel"
            },
            {{
                BossStagePlan{
                    static_cast<uint8_t>(hitZoneBit(Z::WeaponArm) | hitZoneBit(Z::HeadBell)),
                    {{
                        {"pendulum_arc_cleave",   M::PrimarySweep, T::ParryableHeavyCleave,  R::TimedParry,       Z::WeaponArm,  0.64f, 3.15f, 21},
                        {"escapement_bolt_volley",M::RangedVolley, T::CoverableVolley,       R::CoverBlock,       Z::OffhandArm, 0.64f, 3.15f, 20},
                        {"belfry_chime_toll",     M::RangedVolley, T::InterruptibleBellToll, R::CounterInterrupt, Z::HeadBell,   0.76f, 3.30f, 21},
                    }}
                },
                BossStagePlan{
                    static_cast<uint8_t>(hitZoneBit(Z::LegsStilts) | hitZoneBit(Z::OffhandArm)),
                    {{
                        {"orrery_skewer_thrust",  M::OffhandCleave,T::ParryableThrust,       R::TimedParry,       Z::OffhandArm, 0.56f, 3.10f, 22},
                        {"gearwork_juggernaut",   M::ChargeRush,   T::DodgeableBullCharge,   R::PhysicalDodge,    Z::LegsStilts, 0.58f, 3.15f, 24},
                        {"counterweight_slam",    M::OverheadSlam, T::DodgeableOverheadSlam, R::CoverBlock,       Z::WeaponArm,  0.66f, 3.20f, 25},
                    }}
                },
                BossStagePlan{
                    static_cast<uint8_t>(hitZoneBit(Z::CoreSeal) | hitZoneBit(Z::WeaponArm)),
                    {{
                        {"midnight_strike_combo", M::Stage3Combo,  T::ParryableHeavyCleave,  R::TimedParry,       Z::WeaponArm,  0.52f, 3.30f, 26},
                        {"astral_alignment_toll", M::RangedVolley, T::InterruptibleBellToll, R::CounterInterrupt, Z::HeadBell,   0.68f, 3.40f, 24},
                        {"pendular_guillotine",   M::OverheadSlam, T::DodgeableOverheadSlam, R::PhysicalDodge,    Z::WeaponArm,  0.58f, 3.25f, 27},
                    }}
                }
            }}
        },
        // Floor 6: boss_floor_07 — Coffin-Palanquin Ossuary Colossus (bone-dust rise)
        {
            BossIntroProfile{
                6, "boss_floor_07", "Coffin-Palanquin Ossuary Colossus", "bone_dust_rise",
                3.10f, 6.90f, 3.70f,  0.35f, 1.66f, 1.06f, 0.62f, 0.00f, 0.85f,
                {0.92f, 0.84f, 0.68f}, {0.86f, 0.24f, 0.22f}, "contact_blunt_stagger"
            },
            {{
                BossStagePlan{
                    static_cast<uint8_t>(hitZoneBit(Z::LegsStilts) | hitZoneBit(Z::OffhandArm)),
                    {{
                        {"palanquin_crush_slam",  M::OverheadSlam, T::DodgeableOverheadSlam, R::PhysicalDodge,    Z::WeaponArm,  0.74f, 3.20f, 24},
                        {"bier_pole_thrust",      M::OffhandCleave,T::ParryableThrust,       R::TimedParry,       Z::OffhandArm, 0.64f, 3.15f, 21},
                        {"marrow_splinter_volley",M::RangedVolley, T::CoverableVolley,       R::CoverBlock,       Z::HeadBell,   0.66f, 3.15f, 20},
                    }}
                },
                BossStagePlan{
                    static_cast<uint8_t>(hitZoneBit(Z::WeaponArm) | hitZoneBit(Z::HeadBell)),
                    {{
                        {"hearse_trample_charge", M::ChargeRush,   T::DodgeableBullCharge,   R::CoverBlock,       Z::LegsStilts, 0.60f, 3.25f, 25},
                        {"ossuary_scythe_cleave", M::PrimarySweep, T::ParryableHeavyCleave,  R::TimedParry,       Z::WeaponArm,  0.58f, 3.15f, 23},
                        {"catacomb_pall_toll",    M::RangedVolley, T::InterruptibleBellToll, R::CounterInterrupt, Z::HeadBell,   0.74f, 3.30f, 22},
                    }}
                },
                BossStagePlan{
                    static_cast<uint8_t>(hitZoneBit(Z::CoreSeal) | hitZoneBit(Z::LegsStilts)),
                    {{
                        {"casket_breaker_combo",  M::Stage3Combo,  T::ParryableHeavyCleave,  R::TimedParry,       Z::WeaponArm,  0.52f, 3.30f, 27},
                        {"viaduct_hearse_rush",   M::ChargeRush,   T::DodgeableBullCharge,   R::PhysicalDodge,    Z::LegsStilts, 0.56f, 3.25f, 27},
                        {"sarcophagus_drop_slam", M::OverheadSlam, T::DodgeableOverheadSlam, R::CoverBlock,       Z::OffhandArm, 0.60f, 3.30f, 28},
                    }}
                }
            }}
        },
        // Floor 7: boss_floor_08 — Grand Winged Ossuary Sovereign (aerial descent)
        {
            BossIntroProfile{
                7, "boss_floor_08", "Grand Winged Ossuary Sovereign", "aerial_descent",
                3.20f, 7.15f, 3.80f, -0.42f, 1.66f, 1.04f, 0.68f, 2.35f, 0.00f,
                {0.86f, 0.42f, 0.98f}, {1.00f, 0.86f, 0.38f}, "contact_blunt_stagger"
            },
            {{
                BossStagePlan{
                    static_cast<uint8_t>(hitZoneBit(Z::WeaponArm) | hitZoneBit(Z::OffhandArm)),
                    {{
                        {"sovereign_halberd_arc", M::PrimarySweep, T::ParryableHeavyCleave,  R::TimedParry,       Z::WeaponArm,  0.64f, 3.15f, 22},
                        {"seraphic_dive_slam",    M::OverheadSlam, T::DodgeableOverheadSlam, R::PhysicalDodge,    Z::OffhandArm, 0.72f, 3.15f, 25},
                        {"reliquary_sigil_volley",M::RangedVolley, T::CoverableVolley,       R::CoverBlock,       Z::HeadBell,   0.64f, 3.20f, 21},
                    }}
                },
                BossStagePlan{
                    static_cast<uint8_t>(hitZoneBit(Z::HeadBell) | hitZoneBit(Z::LegsStilts)),
                    {{
                        {"sanctum_chorus_toll",   M::RangedVolley, T::InterruptibleBellToll, R::CounterInterrupt, Z::HeadBell,   0.74f, 3.35f, 23},
                        {"winged_skewer_charge",  M::ChargeRush,   T::DodgeableBullCharge,   R::PhysicalDodge,    Z::LegsStilts, 0.58f, 3.15f, 26},
                        {"gilded_pinion_thrust",  M::OffhandCleave,T::ParryableThrust,       R::TimedParry,       Z::OffhandArm, 0.56f, 3.10f, 24},
                    }}
                },
                BossStagePlan{
                    static_cast<uint8_t>(hitZoneBit(Z::CoreSeal) | hitZoneBit(Z::HeadBell)),
                    {{
                        {"vesper_apotheosis_combo",M::Stage3Combo, T::ParryableHeavyCleave,  R::TimedParry,       Z::WeaponArm,  0.50f, 3.40f, 28},
                        {"ossuary_judgment_toll", M::RangedVolley, T::InterruptibleBellToll, R::CounterInterrupt, Z::HeadBell,   0.68f, 3.45f, 25},
                        {"sovereign_cataclysm",   M::OverheadSlam, T::DodgeableOverheadSlam, R::PhysicalDodge,    Z::WeaponArm,  0.56f, 3.30f, 29},
                    }}
                }
            }}
        }
    }};
    return kProfiles[static_cast<size_t>(std::clamp(floor, 0, 7))];
}

inline const BossIntroProfile& bossIntroProfileForFloor(int floor) noexcept {
    return bossChoreographyForFloor(floor).intro;
}

enum class PhysiologyStage : uint8_t {
    ClosedSeam = 0,      // > 75% HP
    SeamOpen = 1,        // <= 75% HP
    CavityExtended = 2,  // <= 50% HP
    PartSeparated = 3,   // <= 25% HP or any limb severed
    Collapsed = 4,       // 0 HP or CoreSeal ruptured
};

inline constexpr std::string_view physiologyStageName(PhysiologyStage s) noexcept {
    switch (s) {
        case PhysiologyStage::ClosedSeam:     return "closed_seam";
        case PhysiologyStage::SeamOpen:       return "seam_open";
        case PhysiologyStage::CavityExtended: return "cavity_extended";
        case PhysiologyStage::PartSeparated:  return "part_separated";
        case PhysiologyStage::Collapsed:      return "collapsed";
    }
    return "unknown";
}

// ---------------------------------------------------------------------------
// 2. Weapon Anatomical Profile
// ---------------------------------------------------------------------------

struct WeaponProfile {
    float sever_multiplier = 1.25f;
    float armor_pierce = 0.28f;
    float plane_tolerance_deg = 38.f;
    HitZone preferred_zone = HitZone::WeaponArm;
};

// Low-damage blunt profile for rifle buttstock melee slashes/bashes:
// zero clean blade-sever multiplier, modest armor impact, solid blunt stagger.
inline constexpr WeaponProfile buttstockBluntProfile() noexcept {
    return {0.0f, 0.12f, 0.0f, HitZone::HeadBell};
}

enum class BladeStrikeKind : int {
    None = 0,
    EdgeSlash = 1,
    PointStab = 2,
    FlatDeflect = 3,
    ButtstockBlunt = 4,
};

struct BladeStrikeClassification {
    BladeStrikeKind kind = BladeStrikeKind::FlatDeflect;
    bool isPointStab = false;
    float edgeDot = 0.f;
    float stabAlign = 0.f;
    float flatDot = 0.f;
};

// Strict cutting-edge slash & aligned tip-stab / hook-pierce classifier shared by
// all 1H swords and 2H polearms. Flat-of-blade slaps (±X) and dull back-of-spine
// slaps (+Y on single-edged blades) classify as FlatDeflect (0 melee damage / 0 sever).
inline BladeStrikeClassification classifyBladeStrike(
    Vec3 velocityDir, Vec3 edgeAxisW, Vec3 tipStabAxisW, Vec3 flatNormalW,
    Vec3 shaftAxisW, bool doubleEdged, bool hookedScythe) noexcept {
    BladeStrikeClassification out{};
    const Vec3 vDir = iron::unit(velocityDir, shaftAxisW);
    const Vec3 edgeW = iron::unit(edgeAxisW, {0.f, -1.f, 0.f});
    const Vec3 tipW = iron::unit(tipStabAxisW, {0.f, 0.f, -1.f});
    const Vec3 flatW = iron::unit(flatNormalW, {1.f, 0.f, 0.f});
    const Vec3 shaftW = iron::unit(shaftAxisW, {0.f, 0.f, -1.f});

    out.flatDot = std::abs(iron::dot(vDir, flatW));
    out.stabAlign = iron::dot(vDir, tipW);
    const float directEdge = iron::dot(vDir, edgeW);

    if (hookedScythe) {
        const Vec3 vPerpShaft = vDir - shaftW * iron::dot(vDir, shaftW);
        const float vPerpShaftLen = iron::length(vPerpShaft);
        const float shaftPerpEdge = (vPerpShaftLen > 0.12f)
            ? iron::dot(vPerpShaft * (1.f / vPerpShaftLen), edgeW)
            : 0.f;
        out.edgeDot = std::max(directEdge, shaftPerpEdge);
    } else {
        const Vec3 vPerp = vDir - tipW * out.stabAlign;
        const float vPerpLen = iron::length(vPerp);
        out.edgeDot = (vPerpLen > 0.12f)
            ? iron::dot(vPerp * (1.f / vPerpLen), edgeW)
            : 0.f;
    }

    // Reject flat-of-blade slaps (±31 deg cone around flat normal: flatDot >= 0.85) while
    // preserving natural 45-55 deg diagonal edge cuts (where edgeDot >= 0.50 <=> flatDot <= 0.866).
    const bool notFlat = (out.flatDot < 0.85f);
    const bool validEdge = notFlat && (doubleEdged ? (std::abs(out.edgeDot) >= 0.50f) : (out.edgeDot >= 0.50f));
    const bool validStab = notFlat && (out.stabAlign >= 0.58f);
    const float absDirectEdge = doubleEdged ? std::abs(directEdge) : std::max(0.f, directEdge);
    const bool dominantStab = validStab && (out.stabAlign >= 0.78f) && (absDirectEdge < out.stabAlign);

    if (dominantStab || (validStab && !validEdge)) {
        out.kind = BladeStrikeKind::PointStab;
        out.isPointStab = true;
    } else if (validEdge) {
        out.kind = BladeStrikeKind::EdgeSlash;
        out.isPointStab = !hookedScythe && (out.stabAlign >= 0.72f);
    } else {
        out.kind = BladeStrikeKind::FlatDeflect;
        out.isPointStab = false;
    }
    return out;
}

inline WeaponProfile profileForWeapon(std::string_view key, bool isRanged, bool twoHanded) noexcept {
    WeaponProfile p{};
    if (key.find("needle") != std::string_view::npos || key.find("rapier") != std::string_view::npos ||
        key.find("estoc") != std::string_view::npos || key.find("lancet") != std::string_view::npos) {
        p = {1.18f, 0.55f, 38.f, HitZone::CoreSeal};
    } else if (key == "bone_ladder") {
        // Winged Lance: double-edged polearm with superior thrusting armor pierce
        p = {1.56f, 0.48f, 38.f, HitZone::CoreSeal};
    } else if (key == "sunken_abbot" || key == "tithe_chisel" ||
               key == "merchant_scales" || key == "requiem_crook" || key == "mourning_oar" ||
               key.find("scythe") != std::string_view::npos || key.find("halberd") != std::string_view::npos ||
               key.find("cleaver") != std::string_view::npos || key.find("glaive") != std::string_view::npos) {
        p = {1.62f, 0.38f, 38.f, HitZone::WeaponArm};
    } else if (key.find("sabre") != std::string_view::npos || key.find("blade") != std::string_view::npos ||
               key.find("sword") != std::string_view::npos) {
        p = {1.38f, 0.30f, 40.f, HitZone::WeaponArm};
    } else if (key.find("rifle") != std::string_view::npos || key.find("carbine") != std::string_view::npos ||
               key.find("lance") != std::string_view::npos || key.find("oracle") != std::string_view::npos) {
        p = {1.56f, 0.62f, 35.f, HitZone::CoreSeal};
    } else if (key.find("pistol") != std::string_view::npos || key.find("glass") != std::string_view::npos ||
               key.find("revolver") != std::string_view::npos) {
        p = {1.26f, 0.34f, 35.f, HitZone::HeadBell};
    } else if (isRanged) {
        p = twoHanded ? WeaponProfile{1.52f, 0.58f, 35.f, HitZone::CoreSeal}
                      : WeaponProfile{1.24f, 0.32f, 35.f, HitZone::WeaponArm};
    } else {
        p = twoHanded ? WeaponProfile{1.50f, 0.40f, 38.f, HitZone::WeaponArm}
                      : WeaponProfile{1.32f, 0.28f, 40.f, HitZone::WeaponArm};
    }
    return p;
}

// ---------------------------------------------------------------------------
// 2b. Enemy Archetype Profiles & Life-Size VR Scaling
// ---------------------------------------------------------------------------

enum class EnemyArchetype : uint8_t {
    Skirmisher = 0, // Fast Skirmisher / Stalker: 1.35x speed, 0.70x HP, nimble dart-in & flank
    Brute      = 1, // Heavy Brute / Colossus: 0.72x speed, 1.60x HP, 1.45x damage
    Ranged     = 2, // Ranged / Caster / Spitter: 0.95x speed, 0.80x HP, prefers 2.4-3.2 m mid-range
    Duelist    = 3, // Melee Duelist / Butcher / Warden: 1.00x speed, 1.15x HP, close melee <-> flank
};

inline constexpr std::string_view archetypeName(EnemyArchetype a) noexcept {
    switch (a) {
        case EnemyArchetype::Skirmisher: return "skirmisher";
        case EnemyArchetype::Brute:      return "brute";
        case EnemyArchetype::Ranged:     return "ranged";
        case EnemyArchetype::Duelist:    return "duelist";
    }
    return "duelist";
}

struct ArchetypeStats {
    EnemyArchetype archetype = EnemyArchetype::Duelist;
    float speedMult = 1.0f;
    float hpMult = 1.0f;
    float damageMult = 1.0f;
    float preferredMeleeDistM = 1.40f;
    float preferredFlankDistM = 2.65f;
    bool prefersRanged = false;
    float targetHeightM = 1.88f;
};

// Progressive per-floor enemy roster difficulty calibrated for +1 discipline level
// gained per cleared floor across Floors 1..8 (floor index 0..7).
struct FloorDifficultyScale {
    int floor = 0;
    int expectedDiscipline = 0;
    float hpMult = 1.0f;
    float limbIntegrityMult = 1.0f;
    float poiseMult = 1.0f;
    float damageMult = 1.0f;
    float aggressionMult = 1.0f;
    float eliteChance = 0.0f;
};

inline constexpr FloorDifficultyScale floorDifficultyFor(int floor) noexcept {
    const int f = std::clamp(floor, 0, 7);
    const float ff = static_cast<float>(f);
    return FloorDifficultyScale{
        f,
        f,
        1.00f + 0.12f * ff, // HP: 1.00x (F1) -> 1.84x (F8)
        1.00f + 0.05f * ff, // Limb integrity: 1.00x -> 1.35x
        1.00f + 0.10f * ff, // Poise duration/resistance: 1.00x -> 1.70x
        1.00f + 0.08f * ff, // Damage output: 1.00x -> 1.56x
        1.00f + 0.06f * ff, // Aggression / tempo: 1.00x -> 1.42x
        0.08f * ff,         // Elite promotion mix: 0% (F1) -> 56% (F8)
    };
}

// Life-size VR target heights for all 34 PSX enemies & classic actors:
//   - Crawlers / quadrupeds / arachnids / smalls: 1.25 - 1.55 m
//   - Standard humanoids / wraiths / constructs:  1.80 - 2.05 m
//   - Heavy brutes / colossi / landmarks:         2.15 - 2.45 m
inline float psxTargetHeightM(std::string_view id, float fallbackHeight = 1.86f) noexcept {
    // Crawlers / quadrupeds / smalls (1.25 - 1.55 m)
    if (id == "gutter_crawler")     return 1.30f;
    if (id == "silt_slug")          return 1.30f;
    if (id == "oculus_scarab")      return 1.32f;
    if (id == "briar_crawler")      return 1.35f;
    if (id == "roamer_scout")       return 1.35f;
    if (id == "kennel_hindring")    return 1.38f;
    if (id == "gale_hound")         return 1.42f;
    if (id == "mire_toad")          return 1.42f;
    if (id == "gullet_specimen")    return 1.45f;
    if (id == "venom_wyrm")         return 1.48f;
    if (id == "slag_toad")          return 1.50f;
    if (id == "bridle_hound")       return 1.38f;

    // Brutes / Colossi / Landmarks (2.15 - 2.45 m)
    if (id == "chasm_crawler")      return 2.18f;
    if (id == "furnace_glutton")    return 2.22f;
    if (id == "viaduct_harvester")  return 2.24f;
    if (id == "ossuary_sovereign")  return 2.32f;
    if (id == "tusk_colossus")      return 2.38f;

    // Standard humanoids / duelists / wraiths / constructs (1.80 - 2.05 m)
    if (id == "ink_orderly")        return 1.84f;
    if (id == "cinder_wisp")        return 1.85f;
    if (id == "ward_husk")          return 1.86f;
    if (id == "crest_stalker")      return 1.86f;
    if (id == "parapet_husk")       return 1.88f;
    if (id == "lure_drifter")       return 1.88f;
    if (id == "dorsal_flayed")      return 1.90f;
    if (id == "pyre_morph")         return 1.90f;
    if (id == "flytrap_mantis")     return 1.92f;
    if (id == "coral_archivist")    return 1.92f;
    if (id == "theatre_butcher")    return 1.94f;
    if (id == "abyssal_angler")     return 1.94f;
    if (id == "brass_kiru")         return 1.95f;
    if (id == "reliquary_seraph")   return 1.96f;
    if (id == "scythe_warden")      return 1.98f;
    if (id == "chorus_graft")       return 1.98f;
    if (id == "roamer_caller")      return 2.00f;
    if (id == "kiru_sentinel")      return 2.02f;

    // Fallback: never shrink a combatant below life-size crawler floor (1.25 m)
    // or above towering landmark cap (2.45 m).
    if (id.find("crawler") != std::string_view::npos || id.find("hound") != std::string_view::npos ||
        id.find("scarab") != std::string_view::npos || id.find("toad") != std::string_view::npos ||
        id.find("slug") != std::string_view::npos || id.find("scout") != std::string_view::npos) {
        return std::clamp(fallbackHeight, 1.25f, 1.55f);
    }
    if (id.find("colossus") != std::string_view::npos || id.find("sovereign") != std::string_view::npos ||
        id.find("glutton") != std::string_view::npos || id.find("harvester") != std::string_view::npos ||
        id.find("brute") != std::string_view::npos) {
        return std::clamp(fallbackHeight, 2.15f, 2.45f);
    }
    return std::clamp(fallbackHeight, 1.80f, 2.05f);
}

inline ArchetypeStats archetypeForEnemy(std::string_view id, bool hasRangedPattern = false) noexcept {
    const float h = psxTargetHeightM(id);

    // Heavy Brute / Colossus: 0.72x speed, 1.60x HP, 1.45x damage
    if (id == "tusk_colossus" || id == "ossuary_sovereign" || id == "viaduct_harvester" ||
        id == "furnace_glutton" || id == "chasm_crawler" || id == "kiru_sentinel" ||
        id == "slag_toad" || id == "mire_toad" ||
        id.find("colossus") != std::string_view::npos || id.find("brute") != std::string_view::npos) {
        return {EnemyArchetype::Brute, 0.72f, 1.60f, 1.45f, 1.32f, 2.05f, false, h};
    }

    // Fast Skirmisher / Stalker / Hound: 1.35x speed, 0.70x HP, aggressive close-quarters pounce & flank
    if (id == "gutter_crawler" || id == "kennel_hindring" || id == "gale_hound" ||
        id == "briar_crawler" || id == "gullet_specimen" || id == "oculus_scarab" ||
        id == "roamer_scout" || id == "crest_stalker" || id == "flytrap_mantis" ||
        id == "bridle_hound" || id == "triptych_lynx" ||
        id.find("stalker") != std::string_view::npos || id.find("hound") != std::string_view::npos ||
        id.find("wolf") != std::string_view::npos || id.find("beast") != std::string_view::npos ||
        id.find("hindring") != std::string_view::npos || id.find("lynx") != std::string_view::npos ||
        id.find("crawler") != std::string_view::npos || id.find("scout") != std::string_view::npos) {
        return {EnemyArchetype::Skirmisher, 1.35f, 0.70f, 0.90f, 1.18f, 2.15f, false, h};
    }

    // Ranged / Caster / Spitter: 0.95x speed, 0.80x HP, prefers 2.35-2.85 m flanking/mid-range
    if (hasRangedPattern ||
        id == "cinder_wisp" || id == "coral_archivist" || id == "lure_drifter" ||
        id == "pyre_morph" || id == "reliquary_seraph" || id == "chorus_graft" ||
        id == "roamer_caller" || id == "silt_slug" || id == "venom_wyrm" ||
        id == "abyssal_angler" ||
        id.find("wisp") != std::string_view::npos || id.find("seraph") != std::string_view::npos ||
        id.find("caller") != std::string_view::npos || id.find("drifter") != std::string_view::npos) {
        return {EnemyArchetype::Ranged, 0.95f, 0.80f, 1.00f, 2.35f, 2.85f, true, h};
    }

    // Melee Duelist / Butcher / Warden: 1.00x speed, 1.15x HP, close melee (1.25-1.55 m) <-> flank
    return {EnemyArchetype::Duelist, 1.00f, 1.15f, 1.05f, 1.28f, 2.25f, false, h};
}

// Weak/small swarm-capable species (spawn 2-3 initially, reinforce if not dispatched quickly).
inline bool isWeakSwarmSpecies(std::string_view id) noexcept {
    return id == "gutter_crawler" || id == "oculus_scarab" || id == "briar_crawler" ||
           id == "silt_slug" || id == "roamer_scout" || id == "cinder_wisp" ||
           id == "lure_drifter" || id == "parapet_husk";
}

// Wall & ceiling crawling arachnid/crawler/slug species.
inline bool isWallCrawlerSpecies(std::string_view id) noexcept {
    return id == "gutter_crawler" || id == "oculus_scarab" || id == "briar_crawler" ||
           id == "silt_slug" || id == "chasm_crawler" || id == "roamer_scout";
}

// Hound / beast / wolf / stalker archetypes that favor aggressive close-quarters lunges/pounces
// over frequent ranged spitting, and strictly emit BloodSplat/Bile when spitting.
inline bool isHoundOrBeastSpecies(std::string_view id) noexcept {
    return id == "gale_hound" || id == "crest_stalker" || id == "kennel_hindring" ||
           id == "bridle_hound" || id == "triptych_lynx" || id == "gullet_specimen" ||
           id.find("hound") != std::string_view::npos || id.find("wolf") != std::string_view::npos ||
           id.find("beast") != std::string_view::npos || id.find("stalker") != std::string_view::npos ||
           id.find("hindring") != std::string_view::npos || id.find("lynx") != std::string_view::npos;
}

// Zombie / corpse / ghoul / revenant / flesheater / crawler archetypes (organic Bile/BloodSplat only).
inline bool isZombieOrCorpseSpecies(std::string_view id) noexcept {
    return id == "ink_orderly" || id == "ward_husk" || id == "parapet_husk" ||
           id == "dorsal_flayed" || id == "chorus_graft" || id == "theatre_butcher" ||
           id == "gutter_crawler" || id == "briar_crawler" || id == "chasm_crawler" ||
           id == "grave_shingle" || id == "pallbearer_sow" || id == "ossuary_surrogate" ||
           id == "carrion_chandler" || id == "siphon_courser" ||
           id.find("zombie") != std::string_view::npos || id.find("corpse") != std::string_view::npos ||
           id.find("ghoul") != std::string_view::npos || id.find("revenant") != std::string_view::npos ||
           id.find("flesheater") != std::string_view::npos || id.find("cadaver") != std::string_view::npos ||
           id.find("undead") != std::string_view::npos || id.find("crawler") != std::string_view::npos ||
           id.find("husk") != std::string_view::npos || id.find("flayed") != std::string_view::npos;
}

enum class CrawlSurface : uint8_t {
    Floor = 0,
    LeftWall = 1,
    RightWall = 2,
    Ceiling = 3,
};

enum class LanternState : uint8_t {
    Unlit = 0,
    LitPlain = 1,
    LitIncense = 2,
};

struct LanternAiModifiers {
    float speedMult = 1.0f;
    float aggressionMult = 1.0f;
    float ambushChanceMult = 1.0f;
    float swarmReinforceTimeMult = 1.0f;
};

// Compute how the Pilgrim Lantern's state (Unlit / LitPlain / LitIncense) alters enemy
// aggression, movement speed, ambush/window-break chance, and swarm reinforcement timing.
inline LanternAiModifiers lanternModifiersFor(LanternState lantern, std::string_view id,
                                              bool darkRoom = false) noexcept {
    LanternAiModifiers m{};
    const bool isMothWispLure =
        id == "cinder_wisp" || id == "lure_drifter" || id == "abyssal_angler" ||
        id == "reliquary_seraph" || id == "pyre_morph" ||
        id.find("wisp") != std::string_view::npos || id.find("drifter") != std::string_view::npos;
    const bool isHusk =
        id == "ward_husk" || id == "parapet_husk" || id == "dorsal_flayed" || id == "ink_orderly" ||
        id.find("husk") != std::string_view::npos;
    const bool isStalkerCrawler =
        isWallCrawlerSpecies(id) || id == "crest_stalker" || id == "gale_hound" ||
        id == "kennel_hindring" || id == "bridle_hound" || id == "gullet_specimen" ||
        id.find("stalker") != std::string_view::npos || id.find("crawler") != std::string_view::npos;
    const auto arch = archetypeForEnemy(id).archetype;
    const bool isEliteBrute =
        arch == EnemyArchetype::Brute || id == "scythe_warden" || id == "theatre_butcher" ||
        id == "brass_kiru" || id == "warden" || id == "kiru_sentinel";

    if (isMothWispLure) {
        switch (lantern) {
            case LanternState::Unlit:
                m = {0.92f, 0.90f, 0.85f, 1.05f};
                break;
            case LanternState::LitPlain:
                // Plain lantern light attracts moth/wisp/lure species!
                m = {1.28f, 1.32f, 1.45f, 0.85f};
                break;
            case LanternState::LitIncense:
                m = {0.95f, 0.92f, 0.90f, 1.25f};
                break;
        }
        return m;
    }

    if (isStalkerCrawler) {
        switch (lantern) {
            case LanternState::Unlit:
                // Unlit (especially in dark rooms): +35% aggression/speed & higher ambush chance!
                m = {darkRoom ? 1.35f : 1.25f, 1.35f, darkRoom ? 1.65f : 1.35f, 0.80f};
                break;
            case LanternState::LitPlain:
                // Plain lantern deters light-shy crawlers/stalkers.
                m = {0.82f, 0.72f, 0.55f, 1.18f};
                break;
            case LanternState::LitIncense:
                // Incense wards off crawlers & slows swarm reinforcements.
                m = {0.74f, 0.64f, 0.45f, 1.48f};
                break;
        }
        return m;
    }

    if (isHusk) {
        switch (lantern) {
            case LanternState::Unlit:
                m = {darkRoom ? 1.22f : 1.12f, 1.20f, darkRoom ? 1.30f : 1.15f, 0.88f};
                break;
            case LanternState::LitPlain:
                m = {0.94f, 0.90f, 0.85f, 1.05f};
                break;
            case LanternState::LitIncense:
                // Incense calms/wards off husks & slows swarm reinforcements.
                m = {0.72f, 0.62f, 0.50f, 1.50f};
                break;
        }
        return m;
    }

    if (isEliteBrute) {
        switch (lantern) {
            case LanternState::Unlit:
                m = {1.00f, 1.00f, 1.00f, 1.00f};
                break;
            case LanternState::LitPlain:
                m = {1.05f, 1.05f, 1.05f, 1.00f};
                break;
            case LanternState::LitIncense:
                // Incense draws & enrages elite wardens and brutes!
                m = {1.28f, 1.35f, 1.35f, 0.90f};
                break;
        }
        return m;
    }

    // Standard duelist / balanced fallback
    switch (lantern) {
        case LanternState::Unlit:
            m = {darkRoom ? 1.15f : 1.05f, darkRoom ? 1.18f : 1.08f, darkRoom ? 1.25f : 1.10f, 0.92f};
            break;
        case LanternState::LitPlain:
            m = {1.00f, 1.00f, 0.95f, 1.00f};
            break;
        case LanternState::LitIncense:
            m = {0.92f, 0.90f, 0.85f, 1.20f};
            break;
    }
    return m;
}

// ---------------------------------------------------------------------------
// 3. Per-Zone & Per-Enemy Anatomy State
// ---------------------------------------------------------------------------

struct ZoneState {
    HitZone zone = HitZone::CoreSeal;
    float max_integrity = 64.f;
    float integrity = 64.f;
    float armor_plating = 0.25f; // [0..0.75], softened by Bile
    Vec3 local_offset{};         // Normalized to 1.80 m reference height
    float radius_m = 0.24f;
    Vec3 joint_plane_normal{0.f, 1.f, 0.f}; // Ideal cutting plane normal in enemy local space
    bool severed = false;
    bool bile_softened = false;
    bool cauterized = false;
    bool seam_revealed = false;
    bool enabled = true;

    float integrityFraction() const noexcept {
        return max_integrity > 0.f ? std::clamp(integrity / max_integrity, 0.f, 1.f) : 0.f;
    }
};

struct AnatomyState {
    bool active = false;
    Vec3 foot{0.f, 0.f, -1.65f};
    float facing_yaw = 0.f; // 0 => enemy faces +Z
    float height_m = 1.80f;

    float max_hp = 100.f;
    float hp = 100.f;
    float base_advance_speed_mps = 1.20f;
    float advance_speed_mps = 1.20f;
    float max_guard = 100.f;
    float guard = 100.f;
    ArchetypeStats archetype{};

    bool guard_broken = false;
    bool primary_tell_disarmed = false;
    bool offhand_disarmed = false;
    bool legs_crippled = false;
    bool grounded_coup_de_grace_open = false;
    bool core_ruptured = false;
    bool bell_shattered = false;
    bool cauterized_burning = false;
    float burn_timer_s = 0.f;
    float bleed_timer_s = 0.f;
    float stagger_timer_s = 0.f;
    float poise_cooldown_s = 0.f;
    float parry_counter_timer_s = 0.f;
    int detached_parts = 0;

    // Floor Boss multistage combat state
    bool is_boss = false;
    int boss_floor = -1; // 0..7
    BossStage boss_stage = BossStage::None;
    float phase_enrage_timer_s = 0.f;
    float sever_recoil_timer_s = 0.f;
    float boss_torso_min_y_m = 0.f;
    float weakpoint_exposure_timer_s = 0.f;
    float weakpoint_exposure_duration_s = 3.0f;
    bool last_hit_was_chip = false;
    bool boss_intro_played = false;

    // Wall & ceiling crawling state (Req 4)
    CrawlSurface crawl_surface = CrawlSurface::Floor;
    float crawl_roll_rad = 0.f;
    float crawl_elevation_m = 0.f;
    float crawl_floor_y = 0.f;
    Vec3 crawl_wall_point{};
    Vec3 crawl_wall_normal{0.f, 0.f, 1.f};
    bool crawl_has_wall_anchor = false;
    bool fell_from_crawl = false;
    float crawl_fall_damage = 0.f;

    // Swarmer flag for crisp low-HP multi-target cleave & balanced swarm combat
    bool is_swarmer = false;

    // Per-enemy active engagement tracking (weak points only render on engaged enemies)
    bool engaged_with_player = false;
    bool struck_by_player = false;
    float engagement_timer_s = 0.f;
    int floor_index = 0;
    bool is_elite = false;
    float floor_poise_mult = 1.0f;
    float floor_damage_mult = 1.0f;
    float floor_aggression_mult = 1.0f;

    std::array<ZoneState, static_cast<size_t>(HitZone::Count)> zones{};

    void reset(Vec3 world_foot, float yaw, float health, float enemy_height = 1.80f,
               ArchetypeStats arch = {}, bool swarmer = false, int floor = 0, bool elite = false) noexcept {
        active = true;
        foot = world_foot;
        facing_yaw = yaw;
        archetype = arch;
        is_swarmer = swarmer;
        floor_index = std::clamp(floor, 0, 7);
        is_elite = elite && !swarmer;
        const FloorDifficultyScale fScale = floorDifficultyFor(floor_index);
        const float eliteHpBoost = is_elite ? 1.15f : 1.0f;
        const float eliteLimbBoost = is_elite ? 1.12f : 1.0f;
        const float eliteDmgBoost = is_elite ? 1.10f : 1.0f;
        floor_poise_mult = fScale.poiseMult * (is_elite ? 1.15f : 1.0f);
        floor_damage_mult = fScale.damageMult * eliteDmgBoost;
        floor_aggression_mult = fScale.aggressionMult * (is_elite ? 1.06f : 1.0f);
        is_boss = false;
        boss_floor = -1;
        boss_stage = BossStage::None;
        phase_enrage_timer_s = 0.f;
        sever_recoil_timer_s = 0.f;
        weakpoint_exposure_timer_s = 0.f;
        weakpoint_exposure_duration_s = 3.0f;
        last_hit_was_chip = false;
        boss_intro_played = false;
        height_m = std::clamp(enemy_height, 1.25f, 3.45f);
        if (is_swarmer) {
            // Individual swarmers scale smoothly from 26-38 HP on Floor 1 upward across deeper floors.
            const float baseSwarm = std::clamp(health, 26.f, 38.f);
            max_hp = std::round(baseSwarm * fScale.hpMult);
        } else {
            max_hp = std::max(1.f, health * std::max(0.25f, arch.hpMult) * fScale.hpMult * eliteHpBoost);
        }
        hp = max_hp;
        base_advance_speed_mps = 1.20f * std::max(0.25f, arch.speedMult) *
                                 std::clamp(1.f + (fScale.aggressionMult - 1.f) * 0.45f, 1.f, 1.28f);
        advance_speed_mps = base_advance_speed_mps;
        max_guard = 100.f * fScale.poiseMult;
        guard = max_guard;
        guard_broken = false;
        primary_tell_disarmed = false;
        offhand_disarmed = false;
        legs_crippled = false;
        grounded_coup_de_grace_open = false;
        core_ruptured = false;
        bell_shattered = false;
        cauterized_burning = false;
        burn_timer_s = 0.f;
        bleed_timer_s = 0.f;
        stagger_timer_s = 0.f;
        poise_cooldown_s = 0.f;
        parry_counter_timer_s = 0.f;
        detached_parts = 0;
        crawl_surface = CrawlSurface::Floor;
        crawl_roll_rad = 0.f;
        crawl_elevation_m = 0.f;
        crawl_floor_y = world_foot.y;
        crawl_wall_point = {};
        crawl_wall_normal = {0.f, 0.f, 1.f};
        crawl_has_wall_anchor = false;
        fell_from_crawl = false;
        crawl_fall_damage = 0.f;
        engaged_with_player = false;
        struck_by_player = false;
        engagement_timer_s = 0.f;

        // Scale zone integrity proportionally to enemy max HP and floor difficulty so deeper
        // floors keep surgical dismemberment calibrated to +1 discipline level per floor.
        const float hpScale = is_swarmer
            ? std::clamp(max_hp / 88.f, 0.34f, 0.92f)
            : std::clamp((health * std::max(0.25f, arch.hpMult)) / 100.f, 0.65f, 1.35f) *
              fScale.limbIntegrityMult * eliteLimbBoost;
        const float swarmRadBoost = is_swarmer ? 0.08f : 0.f;
        zones[static_cast<size_t>(HitZone::HeadBell)] = ZoneState{
            HitZone::HeadBell, 44.f * hpScale, 44.f * hpScale, is_swarmer ? 0.10f : 0.24f,
            {0.00f, 1.62f, 0.04f}, 0.26f + swarmRadBoost, {0.f, 1.f, 0.f}, false, false, false, false, true
        };
        zones[static_cast<size_t>(HitZone::WeaponArm)] = ZoneState{
            HitZone::WeaponArm, 48.f * hpScale, 48.f * hpScale, is_swarmer ? 0.10f : 0.26f,
            {0.40f, 1.16f, 0.14f}, 0.27f + swarmRadBoost, iron::unit({0.70f, 0.70f, 0.f}, {0.f, 1.f, 0.f}),
            false, false, false, false, true
        };
        zones[static_cast<size_t>(HitZone::LegsStilts)] = ZoneState{
            HitZone::LegsStilts, 46.f * hpScale, 46.f * hpScale, is_swarmer ? 0.08f : 0.20f,
            {0.00f, 0.45f, 0.02f}, 0.30f + swarmRadBoost, {0.f, 1.f, 0.f}, false, false, false, false, true
        };
        zones[static_cast<size_t>(HitZone::CoreSeal)] = ZoneState{
            HitZone::CoreSeal, 68.f * hpScale, 68.f * hpScale, is_swarmer ? 0.22f : 0.58f,
            {0.00f, 1.10f, 0.10f}, 0.26f + swarmRadBoost, {1.f, 0.f, 0.f}, false, false, false, false, true
        };
        // OffhandArm is disabled on standard enemies (enabled on multi-surface Floor Bosses).
        zones[static_cast<size_t>(HitZone::OffhandArm)] = ZoneState{
            HitZone::OffhandArm, 0.f, 0.f, 0.f,
            {-0.40f, 1.16f, 0.12f}, 0.24f, iron::unit({-0.70f, 0.70f, 0.f}, {0.f, 1.f, 0.f}),
            false, false, false, false, false
        };
    }

    static float bossMaxHpForFloor(int floor) noexcept {
        const int f = std::clamp(floor, 0, 7);
        // Smooth ~260 HP on Floor 1 scaling up to ~420 HP on Floor 8.
        return std::round(260.f + float(f) * (160.f / 7.f));
    }

    void resetBoss(Vec3 world_foot, float yaw, int floor, float boss_height = 3.00f) noexcept {
        const int f = std::clamp(floor, 0, 7);
        const float scaledHp = bossMaxHpForFloor(f);
        ArchetypeStats bossArch{EnemyArchetype::Brute, 0.94f + float(f) * 0.02f, 1.0f,
                                1.32f + float(f) * 0.03f, 1.85f, 3.60f, true,
                                std::clamp(boss_height, 2.65f, 3.45f)};
        reset(world_foot, yaw, scaledHp, bossArch.targetHeightM, bossArch, false);
        is_boss = true;
        boss_floor = f;
        boss_stage = BossStage::Stage1;
        phase_enrage_timer_s = 0.f;
        sever_recoil_timer_s = 0.f;
        weakpoint_exposure_timer_s = 0.f;
        weakpoint_exposure_duration_s = 3.1f;
        last_hit_was_chip = false;
        boss_intro_played = false;
        max_hp = scaledHp;
        hp = scaledHp;

        // Sturdy boss limbs scaled to floor (severable with deliberate targeted strikes
        // while armored CoreSeal stays sealed until limbs are severed or Stage 3 is reached).
        const float limbScale = std::clamp(scaledHp / 260.f, 1.0f, 1.62f);
        zones[static_cast<size_t>(HitZone::HeadBell)] = ZoneState{
            HitZone::HeadBell, 76.f * limbScale, 76.f * limbScale, 0.28f,
            {0.00f, 1.56f, 0.06f}, 0.30f, {0.f, 1.f, 0.f}, false, false, false, false, true
        };
        zones[static_cast<size_t>(HitZone::WeaponArm)] = ZoneState{
            HitZone::WeaponArm, 82.f * limbScale, 82.f * limbScale, 0.30f,
            {0.48f, 1.12f, 0.16f}, 0.32f, iron::unit({0.70f, 0.70f, 0.f}, {0.f, 1.f, 0.f}),
            false, false, false, false, true
        };
        zones[static_cast<size_t>(HitZone::LegsStilts)] = ZoneState{
            HitZone::LegsStilts, 80.f * limbScale, 80.f * limbScale, 0.24f,
            {0.00f, 0.42f, 0.02f}, 0.36f, {0.f, 1.f, 0.f}, false, false, false, false, true
        };
        zones[static_cast<size_t>(HitZone::CoreSeal)] = ZoneState{
            HitZone::CoreSeal, 108.f * limbScale, 108.f * limbScale, 0.68f,
            {0.00f, 1.04f, 0.14f}, 0.30f, {1.f, 0.f, 0.f}, false, false, false, false, true
        };
        zones[static_cast<size_t>(HitZone::OffhandArm)] = ZoneState{
            HitZone::OffhandArm, 74.f * limbScale, 74.f * limbScale, 0.26f,
            {-0.48f, 1.12f, 0.14f}, 0.31f, iron::unit({-0.70f, 0.70f, 0.f}, {0.f, 1.f, 0.f}),
            false, false, false, false, true
        };
    }

    BossStage computeBossStage() const noexcept {
        if (!is_boss) return BossStage::None;
        const float ratio = hp / std::max(1.f, max_hp);
        if (ratio < 0.33f || detached_parts >= 2) return BossStage::Stage3;
        if (ratio < 0.66f || detached_parts >= 1) return BossStage::Stage2;
        return BossStage::Stage1;
    }

    // Monotonically escalates boss stage (Stage1 -> Stage2 -> Stage3).
    // Returns true on a genuine stage shift so runtime can fire roar/stagger VFX.
    bool updateBossStage() noexcept {
        if (!is_boss || !alive()) return false;
        const BossStage target = computeBossStage();
        if (static_cast<uint8_t>(target) <= static_cast<uint8_t>(boss_stage)) return false;
        boss_stage = target;
        phase_enrage_timer_s = std::max(phase_enrage_timer_s, 2.40f);
        // Close any leftover weakpoint exposure window on stage transition so the player
        // must read and counter/avoid the new stage's rotated attack patterns!
        weakpoint_exposure_timer_s = 0.f;
        parry_counter_timer_s = 0.f;
        if (boss_stage == BossStage::Stage3) {
            auto& core = zone(HitZone::CoreSeal);
            core.seam_revealed = true;
            core.armor_plating = std::min(core.armor_plating, 0.14f);
        }
        return true;
    }

    int bossStageIndex() const noexcept {
        const BossStage st = (boss_stage == BossStage::None) ? computeBossStage() : boss_stage;
        if (st == BossStage::Stage3) return 2;
        if (st == BossStage::Stage2) return 1;
        return 0;
    }

    // Active weakpoint bitmask for the current boss stage (rotates Stage 1 -> Stage 2 -> Stage 3).
    // Always preserves at least one intact targetable weakpoint so the fight can never soft-lock.
    uint8_t activeBossWeakpointMask() const noexcept {
        if (!is_boss) return 0u;
        const auto& prof = bossChoreographyForFloor(boss_floor);
        const int idx = bossStageIndex();
        const uint8_t nominal = prof.stages[static_cast<size_t>(idx)].active_weakpoint_mask;
        uint8_t intact = 0u;
        for (size_t zi = 0; zi < static_cast<size_t>(HitZone::Count); ++zi) {
            const auto z = static_cast<HitZone>(zi);
            const uint8_t bit = hitZoneBit(z);
            if ((nominal & bit) != 0u && zone(z).enabled && !zone(z).severed) {
                intact |= bit;
            }
        }
        if (intact != 0u) return intact;
        // Fallback if all nominal weakpoints for this stage were already severed:
        // expose remaining intact limbs (or CoreSeal in Stage 3 / when all limbs are severed).
        for (HitZone z : {HitZone::WeaponArm, HitZone::OffhandArm, HitZone::HeadBell, HitZone::LegsStilts}) {
            if (zone(z).enabled && !zone(z).severed) intact |= hitZoneBit(z);
        }
        if (idx >= 2 || intact == 0u) intact |= hitZoneBit(HitZone::CoreSeal);
        return intact;
    }

    bool isBossActiveWeakpoint(HitZone z) const noexcept {
        if (!is_boss) return false;
        return (activeBossWeakpointMask() & hitZoneBit(z)) != 0u;
    }

    bool isBossWeakpointExposed() const noexcept {
        return is_boss && alive() && weakpoint_exposure_timer_s > 0.f;
    }

    void openBossWeakpointWindow(float durationS = 3.15f) noexcept {
        if (!is_boss || !alive()) return;
        const float clamped = std::clamp(durationS, 2.6f, 3.8f);
        weakpoint_exposure_timer_s = std::max(weakpoint_exposure_timer_s, clamped);
        weakpoint_exposure_duration_s = std::max(weakpoint_exposure_duration_s, clamped);
        parry_counter_timer_s = std::max(parry_counter_timer_s, 1.50f);
    }

    void closeBossWeakpointWindow() noexcept {
        weakpoint_exposure_timer_s = 0.f;
        parry_counter_timer_s = 0.f;
    }

    // Per-boss, per-stage choreographed move selector (distinct named patterns across all 8 bosses & 3 stages).
    BossPatternMove chooseBossPatternMove(uint32_t attackSerial, float distToPlayerM) const noexcept {
        const auto& prof = bossChoreographyForFloor(boss_floor);
        const auto& stagePlan = prof.stages[static_cast<size_t>(bossStageIndex())];
        // Pick among the 3 stage-specific signature moves, biasing ranged/coverable volleys
        // when the player holds mid/far cover (> 3.2 m) while rotating cleanly every attack.
        size_t idx = static_cast<size_t>(attackSerial % stagePlan.moves.size());
        if (distToPlayerM >= 3.25f && (attackSerial % 2u == 0u)) {
            for (size_t i = 0; i < stagePlan.moves.size(); ++i) {
                if (stagePlan.moves[i].base_move == BossMoveKind::RangedVolley ||
                    stagePlan.moves[i].base_move == BossMoveKind::ChargeRush) {
                    idx = i;
                    break;
                }
            }
        }
        BossPatternMove chosen = stagePlan.moves[idx];
        // Limb-loss dynamic adaptation: crippled legs turn charges into desperate low lunges,
        // and severed weapon arm redirects primary sweeps to offhand/head telegraphs!
        if (legs_crippled && (chosen.base_move == BossMoveKind::ChargeRush ||
                              chosen.base_move == BossMoveKind::PrimarySweep)) {
            chosen.base_move = BossMoveKind::LowLungeDrag;
            chosen.telegraph = BossTelegraphKind::DodgeableOverheadSlam;
            chosen.response = BossCounterResponse::PhysicalDodge;
        }
        if (primary_tell_disarmed && chosen.telegraph_zone == HitZone::WeaponArm) {
            if (!offhand_disarmed) {
                chosen.telegraph_zone = HitZone::OffhandArm;
                if (chosen.base_move == BossMoveKind::PrimarySweep) {
                    chosen.base_move = BossMoveKind::OffhandCleave;
                }
            } else if (!bell_shattered) {
                chosen.telegraph_zone = HitZone::HeadBell;
            } else {
                chosen.telegraph_zone = HitZone::CoreSeal;
            }
        }
        if (bell_shattered && chosen.telegraph_zone == HitZone::HeadBell) {
            chosen.telegraph_zone = !offhand_disarmed ? HitZone::OffhandArm : HitZone::CoreSeal;
        }
        return chosen;
    }

    // 6-bit MD3 surface visibility mask aligned with BossSurfaceBit in psx_assets.hpp:
    //   bit 0: torso_base  (always visible)
    //   bit 1: core_seal   (always visible; glows when exposed!)
    //   bit 2: weapon_arm  (hidden when WeaponArm severed)
    //   bit 3: offhand_arm (hidden when OffhandArm severed)
    //   bit 4: head_crown  (hidden when HeadBell severed)
    //   bit 5: legs_lower  (hidden when LegsStilts severed)
    uint32_t bossSurfaceMask() const noexcept {
        uint32_t mask = (1u << 0) | (1u << 1);
        if (!zone(HitZone::WeaponArm).severed)  mask |= (1u << 2);
        if (!zone(HitZone::OffhandArm).severed) mask |= (1u << 3);
        if (!zone(HitZone::HeadBell).severed)   mask |= (1u << 4);
        if (!zone(HitZone::LegsStilts).severed) mask |= (1u << 5);
        return mask;
    }

    float bossPostureDropM() const noexcept {
        if (!is_boss || !legs_crippled) return 0.f;
        return (boss_torso_min_y_m > 0.05f) ? boss_torso_min_y_m : (height_m * 0.28f);
    }

    // Dynamic multistage & limb-loss-mutated boss moveset selector.
    BossMoveKind chooseBossMove(uint32_t attackSerial, float distToPlayerM) const noexcept {
        if (!is_boss) return BossMoveKind::PrimarySweep;
        const BossStage st = (boss_stage == BossStage::None) ? computeBossStage() : boss_stage;

        // Legs severed -> frantic low lunging drags & cover-crushing slams!
        if (legs_crippled) {
            if (st == BossStage::Stage3 && (attackSerial % 3u == 2u)) return BossMoveKind::Stage3Combo;
            if (distToPlayerM > 3.6f && !bell_shattered && (attackSerial % 3u == 1u)) return BossMoveKind::RangedVolley;
            return (attackSerial % 2u == 0u) ? BossMoveKind::LowLungeDrag : BossMoveKind::OverheadSlam;
        }

        // Stage 3 (< 33% HP OR >= 2 limbs severed): accelerates into multi-beat combos & charges!
        if (st == BossStage::Stage3) {
            if (distToPlayerM > 4.2f && (attackSerial % 3u == 2u)) return BossMoveKind::ChargeRush;
            if (primary_tell_disarmed && !offhand_disarmed && (attackSerial % 3u == 1u)) return BossMoveKind::OffhandCleave;
            return (attackSerial % 2u == 0u) ? BossMoveKind::Stage3Combo : BossMoveKind::OverheadSlam;
        }

        // Stage 2 (66%-33% HP OR >= 1 limb severed): limb loss visibly mutates moveset!
        if (st == BossStage::Stage2) {
            if (primary_tell_disarmed) {
                // Lost weapon_arm -> desperate offhand cleaves & cover-crushing charges!
                if (!offhand_disarmed && (attackSerial % 2u == 0u)) return BossMoveKind::OffhandCleave;
                return BossMoveKind::ChargeRush;
            }
            if (bell_shattered) {
                // Lost head_crown -> disrupted ranged aim, heavier melee slams & charges!
                if (distToPlayerM > 3.4f && (attackSerial % 3u == 2u)) return BossMoveKind::RangedVolley;
                return (attackSerial % 2u == 0u) ? BossMoveKind::OverheadSlam : BossMoveKind::ChargeRush;
            }
            if (distToPlayerM > 3.6f && (attackSerial % 3u == 1u)) return BossMoveKind::RangedVolley;
            if (attackSerial % 3u == 0u) return BossMoveKind::OverheadSlam;
            if (attackSerial % 3u == 1u) return BossMoveKind::ChargeRush;
            return BossMoveKind::PrimarySweep;
        }

        // Stage 1 (100%-66% HP, intact): heavy telegraphed primary sweeps, overhead slams,
        // and low-volume floor-themed ranged projectiles (fires ranged when player takes mid/far cover).
        if (distToPlayerM >= 2.85f && (attackSerial % 2u == 0u)) return BossMoveKind::RangedVolley;
        if (attackSerial % 3u == 1u) return BossMoveKind::OverheadSlam;
        if (attackSerial % 3u == 2u) return BossMoveKind::RangedVolley;
        return BossMoveKind::PrimarySweep;
    }

    bool alive() const noexcept { return active && hp > 0.f && !core_ruptured; }
    bool isStaggered() const noexcept { return alive() && stagger_timer_s > 0.f; }
    bool isCounterOpen() const noexcept { return alive() && parry_counter_timer_s > 0.f; }
    bool hasPoise() const noexcept { return alive() && poise_cooldown_s > 0.f; }
    bool tryApplyStagger(float seconds, bool bypassPoise = false, float extraPoiseCooldownS = 2.4f) noexcept {
        if (!alive() || seconds <= 0.f) return false;
        if (!bypassPoise && poise_cooldown_s > 0.f) return false;
        const float poiseScale = std::max(1.f, floor_poise_mult);
        const float adjSeconds = bypassPoise ? seconds : std::max(0.28f, seconds / std::sqrt(poiseScale));
        stagger_timer_s = std::max(stagger_timer_s, adjSeconds);
        poise_cooldown_s = std::max(poise_cooldown_s, stagger_timer_s + std::max(0.f, extraPoiseCooldownS) * poiseScale);
        return true;
    }
    bool isWallOrCeilingCrawling() const noexcept { return crawl_surface != CrawlSurface::Floor; }
    void markEngaged(float holdSeconds = 4.5f) noexcept {
        engaged_with_player = true;
        engagement_timer_s = std::max(engagement_timer_s, holdSeconds);
    }
    void markStruckByPlayer() noexcept {
        struck_by_player = true;
        markEngaged(12.f);
    }
    bool isEngaged() const noexcept {
        return alive() && (engaged_with_player || struck_by_player || engagement_timer_s > 0.f ||
                           detached_parts > 0 || hp < max_hp - 0.5f ||
                           stagger_timer_s > 0.f || parry_counter_timer_s > 0.f);
    }

    void startCrawl(CrawlSurface surface, float elevationM, float floorY = 0.f) noexcept {
        crawl_surface = surface;
        crawl_floor_y = floorY;
        crawl_elevation_m = (surface == CrawlSurface::Floor) ? 0.f : std::max(0.45f, elevationM);
        switch (surface) {
            case CrawlSurface::Floor:     crawl_roll_rad = 0.f; break;
            case CrawlSurface::LeftWall:  crawl_roll_rad = -iron::pi * 0.5f; break;
            case CrawlSurface::RightWall: crawl_roll_rad =  iron::pi * 0.5f; break;
            case CrawlSurface::Ceiling:   crawl_roll_rad =  iron::pi; break;
        }
        foot.y = crawl_floor_y + crawl_elevation_m;
        fell_from_crawl = false;
        crawl_fall_damage = 0.f;
    }

    bool triggerCrawlFall(float floorY) noexcept {
        if (crawl_surface == CrawlSurface::Floor) return false;
        const float fallHeight = std::max(0.5f, crawl_elevation_m);
        crawl_surface = CrawlSurface::Floor;
        crawl_roll_rad = 0.f;
        crawl_elevation_m = 0.f;
        crawl_floor_y = floorY;
        crawl_has_wall_anchor = false;
        foot.y = floorY;
        fell_from_crawl = true;
        crawl_fall_damage = std::clamp(fallHeight * 6.5f, 6.f, 22.f);
        hp = std::max(0.f, hp - crawl_fall_damage);
        stagger_timer_s = std::max(stagger_timer_s, 1.35f);
        return true;
    }

    // Smooth non-damaging floor transition when a wall crawler reaches a solid wall end,
    // an open doorway, or mid-room open space (NEVER floats or navigates mid-air!).
    void groundToFloor(float floorY) noexcept {
        crawl_surface = CrawlSurface::Floor;
        crawl_roll_rad = 0.f;
        crawl_elevation_m = 0.f;
        crawl_floor_y = floorY;
        crawl_has_wall_anchor = false;
        foot.y = floorY;
    }

    ZoneState& zone(HitZone z) noexcept { return zones[static_cast<size_t>(z)]; }
    const ZoneState& zone(HitZone z) const noexcept { return zones[static_cast<size_t>(z)]; }

    Vec3 forwardDir() const noexcept {
        return iron::unit({std::sin(facing_yaw), 0.f, std::cos(facing_yaw)}, {0.f, 0.f, 1.f});
    }

    float heightScale() const noexcept { return height_m / 1.80f; }

    iron::Quaternion orientation() const noexcept {
        const auto yawQ = iron::angles(facing_yaw);
        if (std::abs(crawl_roll_rad) < 1e-4f) return yawQ;
        return iron::compose(yawQ, hands::axisAngle(Vec3{0.f, 0.f, 1.f}, crawl_roll_rad));
    }

    Vec3 zoneWorldPos(HitZone z) const noexcept {
        const float s = heightScale();
        Vec3 local = zone(z).local_offset * s;
        if (is_boss && legs_crippled && z != HitZone::LegsStilts && !isWallOrCeilingCrawling()) {
            local.y = std::max(0.38f, local.y - bossPostureDropM());
        } else if (grounded_coup_de_grace_open && z != HitZone::LegsStilts && !isWallOrCeilingCrawling()) {
            local.y = std::max(0.32f * s, local.y - 0.50f * s);
        }
        return foot + iron::rotate(orientation(), local);
    }

    float zoneWorldRadius(HitZone z) const noexcept {
        return zone(z).radius_m * std::clamp(heightScale(), 0.75f, is_boss ? 1.85f : 1.45f);
    }

    Vec3 zonePlaneNormalWorld(HitZone z) const noexcept {
        return iron::unit(iron::rotate(orientation(), zone(z).joint_plane_normal), {0.f, 1.f, 0.f});
    }

    bool coreSealExposed() const noexcept {
        const auto& cs = zone(HitZone::CoreSeal);
        if (is_boss) {
            return cs.seam_revealed || cs.bile_softened || boss_stage == BossStage::Stage3 ||
                   detached_parts >= 2 || (hp < max_hp * 0.33f);
        }
        return cs.seam_revealed || cs.bile_softened || grounded_coup_de_grace_open ||
               guard_broken || parry_counter_timer_s > 0.f || detached_parts >= 2 ||
               (hp <= max_hp * 0.45f);
    }

    PhysiologyStage physiologyStage() const noexcept {
        if (!alive()) return PhysiologyStage::Collapsed;
        const float ratio = hp / std::max(1.f, max_hp);
        if (detached_parts > 0 || ratio <= 0.25f) return PhysiologyStage::PartSeparated;
        if (ratio <= 0.50f) return PhysiologyStage::CavityExtended;
        if (ratio <= 0.75f) return PhysiologyStage::SeamOpen;
        return PhysiologyStage::ClosedSeam;
    }

    float speedMultiplier() const noexcept {
        if (!alive()) return 0.f;
        return std::max(0.25f, archetype.speedMult) * (legs_crippled ? 0.50f : 1.0f);
    }

    // Functional combat degradation from severed limbs + archetype & floor damage scaling:
    // disarming WeaponArm halves output; shattering HeadBell or crippling LegsStilts degrades further.
    float attackDamageMultiplier() const noexcept {
        if (!alive()) return 0.f;
        float mult = std::max(0.25f, archetype.damageMult) * std::max(1.f, floor_damage_mult);
        if (primary_tell_disarmed) mult *= 0.50f;
        if (bell_shattered) mult *= 0.75f;
        if (legs_crippled) mult *= 0.75f;
        return mult;
    }

    bool isInjuredVisual() const noexcept {
        return alive() && (legs_crippled || detached_parts > 0 || hp * 2.f <= max_hp);
    }
};

// Direct central VR gaze / FOV cone gating for surgical dismemberment guides & limb telegraphs.
// Tighter than peripheral VR FOV so overlays appear ONLY when the player directly looks toward
// an engaged enemy/zone (zero peripheral or behind-the-back guide clutter).
inline constexpr float kDismembermentGuideFovHalfAngleDeg = 27.f;

inline bool isPointInDirectFovCone(Vec3 headPos, Vec3 headForward, Vec3 targetWorldPos,
                                   float halfAngleDeg = kDismembermentGuideFovHalfAngleDeg) noexcept {
    const Vec3 fwd = iron::unit(headForward, {0.f, 0.f, -1.f});
    const Vec3 delta = targetWorldPos - headPos;
    const float dist = iron::length(delta);
    if (dist <= 1e-4f) return false;
    const Vec3 toTarget = delta * (1.f / dist);
    const float minDot = std::cos(std::clamp(halfAngleDeg, 1.f, 89.f) * (iron::pi / 180.f));
    return iron::dot(fwd, toTarget) >= minDot;
}

inline bool isZoneInDirectFovCone(Vec3 headPos, Vec3 headForward, Vec3 zoneWorldPos, float zoneRadiusM,
                                  float halfAngleDeg = kDismembermentGuideFovHalfAngleDeg) noexcept {
    const Vec3 fwd = iron::unit(headForward, {0.f, 0.f, -1.f});
    const Vec3 delta = zoneWorldPos - headPos;
    const float dist = iron::length(delta);
    if (dist <= 1e-4f) return false;
    const Vec3 toTarget = delta * (1.f / dist);
    // Account for the physical limb/zone radius at close melee distance (capped <= 10 deg) so an
    // enemy standing dead-center at ~1.1 m melee range never loses its attacking-arm telegraph.
    const float angSlackRad = std::asin(std::clamp(std::max(0.f, zoneRadiusM) / dist, 0.f, 0.175f));
    const float maxAngleRad = std::clamp(halfAngleDeg, 1.f, 89.f) * (iron::pi / 180.f) + angSlackRad;
    return iron::dot(fwd, toTarget) >= std::cos(std::min(maxAngleRad, 89.f * (iron::pi / 180.f)));
}

inline bool isEnemyInDirectFovCone(const AnatomyState& enemy, Vec3 headPos, Vec3 headForward,
                                   float halfAngleDeg = kDismembermentGuideFovHalfAngleDeg) noexcept {
    if (!enemy.alive()) return false;
    const Vec3 fwd = iron::unit(headForward, {0.f, 0.f, -1.f});
    const auto orient = enemy.orientation();
    const Vec3 center = enemy.foot + iron::rotate(orient, Vec3{0.f, enemy.height_m * 0.55f, 0.f});
    const Vec3 delta = center - headPos;
    const float horizDist = std::hypot(delta.x, delta.z);
    const float horizFwdLen = std::hypot(fwd.x, fwd.z);
    if (horizDist >= 0.30f && horizFwdLen >= 0.25f) {
        const float horizDot = (delta.x * fwd.x + delta.z * fwd.z) / (horizDist * horizFwdLen);
        const float minBearingDot = std::cos(std::clamp(halfAngleDeg, 1.f, 89.f) * (iron::pi / 180.f));
        if (horizDot < minBearingDot) return false;
    }
    // Check vertical torso spine [low, mid, high] against the 3D direct gaze cone so close-up
    // upright or crouched enemies straight ahead pass cleanly while steep pitch-away rejects them.
    const Vec3 spineLow  = enemy.foot + iron::rotate(orient, Vec3{0.f, enemy.height_m * 0.25f, 0.f});
    const Vec3 spineHigh = enemy.foot + iron::rotate(orient, Vec3{0.f, enemy.height_m * 0.90f, 0.f});
    if (isPointInDirectFovCone(headPos, fwd, center, halfAngleDeg) ||
        isPointInDirectFovCone(headPos, fwd, spineHigh, halfAngleDeg) ||
        isPointInDirectFovCone(headPos, fwd, spineLow, halfAngleDeg)) {
        return true;
    }
    for (size_t zi = 0; zi < static_cast<size_t>(HitZone::Count); ++zi) {
        const auto z = static_cast<HitZone>(zi);
        if (!enemy.zone(z).enabled || enemy.zone(z).severed) continue;
        if (isPointInDirectFovCone(headPos, fwd, enemy.zoneWorldPos(z), halfAngleDeg)) return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// 4. Detached Parts, Sever Bursts, and Surgical Events
// ---------------------------------------------------------------------------

struct DetachedPart {
    HitZone zone = HitZone::WeaponArm;
    Vec3 pos{};
    Vec3 vel{};
    Vec3 spinAxis{0.f, 1.f, 0.f};
    float angle = 0.f;
    float floorY = 0.f;
    float age = 0.f;
    bool settled = false;
};

struct SeverBurst {
    Vec3 pos{};
    Vec3 planeNormal{0.f, 1.f, 0.f};
    Vec3 cutDir{1.f, 0.f, 0.f};
    HitZone zone = HitZone::WeaponArm;
    bool isRupture = false;
    float age = 0.f;
    float duration = 0.48f;
};

struct SurgicalEvent {
    std::string_view tag{};
    HitZone zone = HitZone::CoreSeal;
    int slot = 0;
    Vec3 worldPos{};
    Ammo ammo = Ammo::Plain;
    float hpDamage = 0.f;
    float severDamage = 0.f;
    bool triggeredSever = false;
    bool triggeredRupture = false;
    bool flankBonus = false;
    bool crouchBonus = false;
    bool cleanPlane = false;
    float age = 0.f;
};

struct SurgicalHitInput {
    int slot = 0;
    HitZone zone = HitZone::WeaponArm;
    Vec3 hitPoint{};
    Vec3 cutDir{1.f, 0.f, 0.f};
    Vec3 weaponForward{0.f, 0.f, -1.f};
    Vec3 weaponUp{0.f, 1.f, 0.f};
    Vec3 playerHeadWorld{};
    float playerEyeHeightM = 1.66f;
    float baseHpDamage = 24.f;
    float baseSeverDamage = 32.f;
    bool isRanged = false;
    bool isThrust = false;
    bool isBluntButtstock = false;
    std::optional<Ammo> ammo{};
    WeaponProfile profile{};
};

struct SurgicalHitResult {
    HitZone zone = HitZone::WeaponArm;
    std::string_view tag = "+SURGICAL HIT";
    float hpDamage = 0.f;
    float severDamage = 0.f;
    bool cleanPlane = false;
    bool flankBonus = false;
    bool crouchBonus = false;
    bool counterBonus = false;
    bool bluntStagger = false;
    bool armoredChipHit = false;
    bool exposedWeakpointHit = false;
    bool triggeredSever = false;
    bool triggeredRupture = false;
    bool disarmedPrimary = false;
    bool disarmedOffhand = false;
    bool crippledLegs = false;
    bool shatteredBell = false;
    bool bossStageShifted = false;
    BossStage newBossStage = BossStage::None;
    bool triggeredCrawlFall = false;
    float fallDamage = 0.f;
    bool enemyKilled = false;
    float hitstopSeconds = 0.f;
};

// ---------------------------------------------------------------------------
// 5. Multi-Enemy Surgical Encounter Controller
// ---------------------------------------------------------------------------

struct MeleeReachCheck {
    bool inReach = false;
    HitZone closestZone = HitZone::WeaponArm;
    float closestDistM = 1e9f;
    float horizontalDistM = 1e9f;
};

struct SurgicalEncounter {
    static constexpr size_t kMaxSlots = 6;
    static constexpr int kFluidDropBudget = 96;
    static constexpr float kFlankSeverMultiplier = 1.50f;
    static constexpr float kCrouchLegMultiplier = 1.35f;
    static constexpr float kCleanPlaneMultiplier = 1.35f;
    static constexpr float kHeavyBoneMultiplier = 1.65f;
    static constexpr float kBileArmorReduction = 0.45f;
    static constexpr float kFlankMinBearingDeg = 35.f;
    static constexpr float kCrouchMaxEyeY = 1.15f;

    // Surgical dismemberment combat balance tuning:
    // Untargeted body taps against a sealed CoreSeal deal reduced HP damage so
    // enemies do not collapse before limbs are targeted; severing 1-2 limbs
    // triggers arterial shock + functional crippling + opens CoreSeal execution.
    static constexpr float kSealedCoreHpRatio = 0.42f;
    static constexpr float kExposedCoreHpRatio = 1.45f;
    static constexpr float kLimbHpRatio = 0.72f;
    static constexpr float kSeveredLimbHpRatio = 0.55f;
    static constexpr float kSeverHpBurstFraction = 0.14f;
    static constexpr float kHeadBellStaggerS = 0.75f;
    static constexpr float kWeaponArmStaggerS = 1.00f;
    static constexpr float kLegsCrippleStaggerS = 0.85f;
    static constexpr float kBleedDpsBase = 1.4f;
    static constexpr float kBleedDpsOneSever = 3.8f;
    static constexpr float kBleedDpsMultiSever = 5.5f;
    static constexpr float kBurnDpsCinder = 7.5f;
    static constexpr float kParryCounterDurationS = 1.80f;
    static constexpr float kDodgeCounterDurationS = 1.35f;
    static constexpr float kCounterSlashDamageMult = 2.00f;

    static float recommendedSurgicalHp(float baseDungeonHp) noexcept {
        return std::clamp(std::max(1.f, baseDungeonHp) * 2.2f, 65.f, 220.f);
    }

    static float distancePointToSegment(Vec3 p, Vec3 segA, Vec3 segB) noexcept {
        const Vec3 seg = segB - segA;
        const float len2 = iron::dot(seg, seg);
        float t = 0.f;
        if (len2 > 1e-6f) {
            t = std::clamp(iron::dot(p - segA, seg) / len2, 0.f, 1.f);
        }
        return iron::length(p - (segA + seg * t));
    }

    static float distanceSegmentToSegment(Vec3 a0, Vec3 a1, Vec3 b0, Vec3 b1) noexcept {
        const Vec3 u = a1 - a0;
        const Vec3 v = b1 - b0;
        const Vec3 w = a0 - b0;
        const float a = iron::dot(u, u);
        const float b = iron::dot(u, v);
        const float c = iron::dot(v, v);
        const float d = iron::dot(u, w);
        const float e = iron::dot(v, w);
        if (a <= 1e-6f) return distancePointToSegment(a0, b0, b1);
        if (c <= 1e-6f) return distancePointToSegment(b0, a0, a1);
        const float denom = a * c - b * b;
        float sN = 0.f, sD = denom;
        float tN = 0.f, tD = denom;
        if (denom < 1e-6f) {
            sN = 0.f;
            sD = 1.f;
            tN = e;
            tD = c;
        } else {
            sN = b * e - c * d;
            tN = a * e - b * d;
            if (sN < 0.f) {
                sN = 0.f;
                tN = e;
                tD = c;
            } else if (sN > sD) {
                sN = sD;
                tN = e + b;
                tD = c;
            }
        }
        if (tN < 0.f) {
            tN = 0.f;
            if (-d < 0.f) {
                sN = 0.f;
            } else if (-d > a) {
                sN = sD;
            } else {
                sN = -d;
                sD = a;
            }
        } else if (tN > tD) {
            tN = tD;
            if ((-d + b) < 0.f) {
                sN = 0.f;
            } else if ((-d + b) > a) {
                sN = sD;
            } else {
                sN = -d + b;
                sD = a;
            }
        }
        const float sc = (std::abs(sN) < 1e-6f) ? 0.f : (sN / sD);
        const float tc = (std::abs(tN) < 1e-6f) ? 0.f : (tN / tD);
        return iron::length(w + u * sc - v * tc);
    }

    // Strict visual melee reach & blade-segment proximity gate. Rejects distant/phantom
    // swings outside `weaponReachM + enemyBodyRadiusM` and verifies the actual visual
    // blade segment [segA, segB] physically reaches an anatomical zone or torso capsule.
    static MeleeReachCheck checkMeleeReach(const AnatomyState& enemy,
                                           Vec3 segA, Vec3 segB,
                                           Vec3 handOrPlayerPos,
                                           float weaponReachM,
                                           float enemyBodyRadiusM = 0.36f,
                                           float zonePaddingM = 0.08f) noexcept {
        MeleeReachCheck res{};
        if (!enemy.alive()) return res;
        res.horizontalDistM = std::hypot(enemy.foot.x - handOrPlayerPos.x,
                                         enemy.foot.z - handOrPlayerPos.z);
        const bool groundedSwarmOrLow = !enemy.isWallOrCeilingCrawling() &&
                                        (enemy.is_swarmer || enemy.height_m <= 1.55f);
        const float minBodyRad = groundedSwarmOrLow ? 0.44f : 0.22f;
        const float clampedBodyRad = std::clamp(std::max(enemyBodyRadiusM, minBodyRad), 0.22f, 0.92f);
        const float maxHoriz = std::max(0.15f, weaponReachM) + clampedBodyRad + std::max(0.f, zonePaddingM);
        if (res.horizontalDistM > maxHoriz) {
            return res;
        }
        float bestDist = 1e9f;
        HitZone bestZone = HitZone::WeaponArm;
        bool touchedZone = false;
        const float wideZoneBonus = std::max(0.f, clampedBodyRad - 0.36f) * 0.55f;
        for (size_t i = 0; i < static_cast<size_t>(HitZone::Count); ++i) {
            const auto z = static_cast<HitZone>(i);
            if (!enemy.zone(z).enabled) continue;
            const Vec3 zp = enemy.zoneWorldPos(z);
            const float d = distancePointToSegment(zp, segA, segB);
            if (d < bestDist) {
                bestDist = d;
                bestZone = z;
            }
            if (d <= enemy.zoneWorldRadius(z) + wideZoneBonus + zonePaddingM) {
                touchedZone = true;
            }
        }
        // Check continuous enemy torso capsule [lower legs .. head/shoulders] oriented by
        // enemy.orientation() so upright, crouching/crawling, wall-crawling, and ceiling-hanging
        // enemies all register crisp blade contact anywhere the blade slices through their body.
        // For grounded swarmers & low crawlers, extend the capsule cleanly across [floorY .. floorY + 1.15 m]
        // with >= 0.44 m radial envelope so BOTH downward chops and waist-level sweeps cleave cleanly!
        const auto orient = enemy.orientation();
        const float lowLocalY = groundedSwarmOrLow ? 0.04f : (enemy.height_m * 0.18f);
        const float highLocalY = groundedSwarmOrLow
            ? std::max(enemy.height_m * 0.90f, 1.15f)
            : (enemy.height_m * 0.88f);
        const Vec3 spineLow = enemy.foot + iron::rotate(orient, Vec3{0.f, lowLocalY, 0.f});
        const Vec3 spineHigh = enemy.foot + iron::rotate(orient, Vec3{0.f, highLocalY, 0.f});
        const float midDist = distanceSegmentToSegment(spineLow, spineHigh, segA, segB);
        res.closestZone = bestZone;
        res.closestDistM = std::min(bestDist, midDist);
        res.inReach = touchedZone || (midDist <= clampedBodyRad + zonePaddingM * 0.65f);
        return res;
    }

    std::array<AnatomyState, kMaxSlots> slots{};
    std::vector<DetachedPart> detachedParts{};
    std::vector<SeverBurst> severBursts{};
    std::vector<SurgicalEvent> activeCallouts{};

    int fluidDropsActive = 0;
    int totalSevers = 0;
    int totalRuptures = 0;
    int totalCleanPlaneCuts = 0;
    int totalFlankSevers = 0;
    float hitstopSeconds = 0.f;

    void resetAll() noexcept {
        for (auto& s : slots) s = {};
        detachedParts.clear();
        severBursts.clear();
        activeCallouts.clear();
        fluidDropsActive = 0;
        hitstopSeconds = 0.f;
    }

    void resetSlot(int slot, Vec3 foot, float yaw, float maxHp, float heightM = 1.80f,
                   ArchetypeStats arch = {}, bool swarmer = false) noexcept {
        if (slot < 0 || slot >= static_cast<int>(kMaxSlots)) return;
        slots[static_cast<size_t>(slot)].reset(foot, yaw, maxHp, heightM, arch, swarmer);
    }

    void resetBossSlot(int slot, Vec3 foot, float yaw, int floor, float heightM = 3.00f) noexcept {
        if (slot < 0 || slot >= static_cast<int>(kMaxSlots)) return;
        slots[static_cast<size_t>(slot)].resetBoss(foot, yaw, floor, heightM);
    }

    void syncBossPose(int slot, Vec3 foot, float yaw, int floor, float heightM = 3.00f) noexcept {
        if (slot < 0 || slot >= static_cast<int>(kMaxSlots)) return;
        auto& s = slots[static_cast<size_t>(slot)];
        const int f = std::clamp(floor, 0, 7);
        if (!s.active || !s.is_boss || s.boss_floor != f) {
            s.resetBoss(foot, yaw, f, heightM);
        }
        s.foot = foot;
        s.crawl_floor_y = foot.y;
        s.facing_yaw = yaw;
        s.height_m = std::clamp(heightM, 2.65f, 3.45f);
    }

    void syncSlotPose(int slot, Vec3 foot, float yaw, float currentHp, float maxHp,
                      float heightM = 1.80f, std::optional<ArchetypeStats> arch = std::nullopt,
                      bool swarmer = false, int floor = 0, bool elite = false) noexcept {
        if (slot < 0 || slot >= static_cast<int>(kMaxSlots)) return;
        auto& s = slots[static_cast<size_t>(slot)];
        const int clampedFloor = std::clamp(floor, 0, 7);
        const bool isElite = elite && !swarmer;
        const FloorDifficultyScale fScale = floorDifficultyFor(clampedFloor);
        const float archHpMult = arch.has_value() ? std::max(0.25f, arch->hpMult) : 1.f;
        const float eliteHpBoost = isElite ? 1.15f : 1.0f;
        const float targetMaxHp = swarmer
            ? std::round(std::clamp(maxHp, 26.f, 38.f) * fScale.hpMult)
            : std::max(1.f, maxHp * archHpMult * fScale.hpMult * eliteHpBoost);
        if (!s.active || s.is_swarmer != swarmer || s.floor_index != clampedFloor ||
            s.is_elite != isElite || std::abs(s.max_hp - targetMaxHp) > 0.5f) {
            ArchetypeStats initArch = arch.value_or(ArchetypeStats{});
            s.reset(foot, yaw, std::max(1.f, maxHp), heightM, initArch, swarmer, clampedFloor, isElite);
        } else if (arch.has_value()) {
            s.archetype = *arch;
            s.base_advance_speed_mps = 1.20f * std::max(0.25f, s.archetype.speedMult) *
                                       std::clamp(1.f + (fScale.aggressionMult - 1.f) * 0.45f, 1.f, 1.28f);
            s.advance_speed_mps = s.base_advance_speed_mps * (s.legs_crippled ? 0.50f : 1.0f);
        }
        s.foot = foot;
        s.crawl_floor_y = foot.y;
        if (s.isWallOrCeilingCrawling()) {
            s.foot.y = s.crawl_floor_y + s.crawl_elevation_m;
        }
        s.facing_yaw = yaw;
        s.height_m = std::clamp(heightM, 1.25f, 3.45f);
        if (currentHp <= 0.f) {
            s.hp = 0.f;
        } else if (!s.core_ruptured) {
            const float hpRatio = std::clamp(currentHp / std::max(1.f, maxHp), 0.f, 1.f);
            const float scaledCurrent = targetMaxHp * hpRatio;
            s.hp = std::min(s.hp, scaledCurrent);
        }
    }

    void restoreSlot(int slot, const AnatomyState& saved, Vec3 foot, float yaw) noexcept {
        if (slot < 0 || slot >= static_cast<int>(kMaxSlots)) return;
        auto& s = slots[static_cast<size_t>(slot)];
        s = saved;
        s.active = true;
        s.foot = foot;
        s.crawl_floor_y = foot.y;
        if (s.isWallOrCeilingCrawling()) {
            s.foot.y = s.crawl_floor_y + s.crawl_elevation_m;
        }
        s.facing_yaw = yaw;
    }

    void clearSlot(int slot) noexcept {
        if (slot < 0 || slot >= static_cast<int>(kMaxSlots)) return;
        slots[static_cast<size_t>(slot)].active = false;
    }

    const AnatomyState* slotState(int slot) const noexcept {
        if (slot < 0 || slot >= static_cast<int>(kMaxSlots)) return nullptr;
        return slots[static_cast<size_t>(slot)].active ? &slots[static_cast<size_t>(slot)] : nullptr;
    }

    AnatomyState* slotStateMut(int slot) noexcept {
        if (slot < 0 || slot >= static_cast<int>(kMaxSlots)) return nullptr;
        return slots[static_cast<size_t>(slot)].active ? &slots[static_cast<size_t>(slot)] : nullptr;
    }

    static bool isFlanking(const AnatomyState& enemy, Vec3 playerHeadWorld) noexcept {
        if (!enemy.alive()) return false;
        const Vec3 toPlayer{playerHeadWorld.x - enemy.foot.x, 0.f, playerHeadWorld.z - enemy.foot.z};
        const float dist = iron::length(toPlayer);
        if (dist <= 1e-4f) return false;
        const Vec3 dir = toPlayer * (1.f / dist);
        const float cosAng = std::clamp(iron::dot(enemy.forwardDir(), dir), -1.f, 1.f);
        const float deg = std::acos(cosAng) * (180.f / iron::pi);
        return deg >= kFlankMinBearingDeg;
    }

    static bool isCutPlaneAligned(Vec3 cutDir, Vec3 weaponForward, Vec3 weaponUp,
                                  const AnatomyState& enemy, HitZone z,
                                  float toleranceDeg = 38.f) noexcept {
        Vec3 cutN = iron::cross(cutDir, weaponForward);
        if (iron::length(cutN) < 1e-4f) {
            cutN = iron::unit(weaponUp, {0.f, 1.f, 0.f});
        } else {
            cutN = iron::unit(cutN, {0.f, 1.f, 0.f});
        }
        const Vec3 jointN = enemy.zonePlaneNormalWorld(z);
        const float cosAng = std::min(1.f, std::abs(iron::dot(cutN, jointN)));
        const float deg = std::acos(cosAng) * (180.f / iron::pi);
        return deg <= toleranceDeg;
    }

    // Pick closest anatomical zone to a melee swept segment [segA, segB].
    static HitZone pickMeleeZone(const AnatomyState& enemy, Vec3 segA, Vec3 segB,
                                 bool isThrust, float playerEyeHeightM,
                                 HitZone preferred = HitZone::WeaponArm) noexcept {
        const bool crouched = playerEyeHeightM <= kCrouchMaxEyeY;
        if (crouched && !(isThrust && enemy.grounded_coup_de_grace_open)) {
            return HitZone::LegsStilts;
        }
        if (isThrust && (enemy.coreSealExposed() || enemy.grounded_coup_de_grace_open)) {
            return HitZone::CoreSeal;
        }
        const Vec3 seg = segB - segA;
        const float segLen2 = iron::dot(seg, seg);
        float bestScore = 1e9f;
        HitZone best = preferred;
        for (size_t i = 0; i < static_cast<size_t>(HitZone::Count); ++i) {
            const auto z = static_cast<HitZone>(i);
            if (!enemy.zone(z).enabled) continue;
            const Vec3 zp = enemy.zoneWorldPos(z);
            float t = 0.5f;
            if (segLen2 > 1e-6f) {
                t = std::clamp(iron::dot(zp - segA, seg) / segLen2, 0.f, 1.f);
            }
            const Vec3 closest = segA + seg * t;
            float d = iron::length(zp - closest);
            // Slightly deprioritize already-severed zones so follow-up swings find intact limbs/core.
            if (enemy.zone(z).severed) d += 0.25f;
            if (d < bestScore) {
                bestScore = d;
                best = z;
            }
        }
        return best;
    }

    // Pick anatomical zone intersected by (or closest to) a ranged segment [rayA, rayB].
    static HitZone pickRangedZone(const AnatomyState& enemy, Vec3 rayA, Vec3 rayB,
                                  float playerEyeHeightM) noexcept {
        const Vec3 delta = rayB - rayA;
        const float len = iron::length(delta);
        const Vec3 dir = len > 1e-5f ? (delta * (1.f / len)) : Vec3{0.f, 0.f, -1.f};
        float bestPerp = 1e9f;
        HitZone best = (playerEyeHeightM <= kCrouchMaxEyeY) ? HitZone::LegsStilts : HitZone::CoreSeal;
        for (size_t i = 0; i < static_cast<size_t>(HitZone::Count); ++i) {
            const auto z = static_cast<HitZone>(i);
            if (!enemy.zone(z).enabled) continue;
            const Vec3 zp = enemy.zoneWorldPos(z);
            const float t = iron::dot(zp - rayA, dir);
            if (t < -0.45f) continue;
            const Vec3 closest = rayA + dir * t;
            float perp = iron::length(zp - closest);
            if (enemy.zone(z).severed) perp += 0.22f;
            if (perp < bestPerp) {
                bestPerp = perp;
                best = z;
            }
        }
        return best;
    }

    SurgicalHitResult applyHit(const SurgicalHitInput& in) {
        SurgicalHitResult out{};
        out.zone = in.zone;
        auto* enemyPtr = slotStateMut(in.slot);
        if (!enemyPtr || !enemyPtr->alive()) return out;
        auto& enemy = *enemyPtr;
        auto& zs = enemy.zone(in.zone);
        const bool hadPoiseBeforeHit = enemy.hasPoise();
        enemy.markStruckByPlayer();

        // Floor Boss Armored Chip Damage vs. Exposed Weakpoint Window Rule:
        // Any hit against a Floor Boss while its weakpoint exposure window is closed OR
        // targeting a non-weakpoint zone for the current stage deals strictly chip damage
        // (~18% base HP, 0% limb sever) until the player counters or avoids a telegraphed attack!
        if (enemy.is_boss) {
            const bool wpOpen = enemy.isBossWeakpointExposed();
            const bool activeWp = enemy.isBossActiveWeakpoint(in.zone);
            if (!wpOpen || !activeWp) {
                const float chipHp = std::max(0.5f, in.baseHpDamage * 0.18f);
                enemy.hp = std::max(0.f, enemy.hp - chipHp);
                enemy.last_hit_was_chip = true;
                out.hpDamage = chipHp;
                out.severDamage = 0.f;
                out.armoredChipHit = true;
                out.exposedWeakpointHit = false;
                out.tag = "+ARMORED CHIP";
                if (enemy.alive() && enemy.updateBossStage()) {
                    out.bossStageShifted = true;
                    out.newBossStage = enemy.boss_stage;
                    enemy.tryApplyStagger(0.95f, true, 2.2f);
                }
                if (enemy.hp <= 0.f) {
                    out.enemyKilled = true;
                }
                pushCallout(out.tag, in.zone, in.slot, enemy.zoneWorldPos(in.zone),
                            in.ammo.value_or(Ammo::Plain), out.hpDamage, 0.f,
                            false, false, false, false, false);
                return out;
            }
            enemy.last_hit_was_chip = false;
            out.exposedWeakpointHit = true;
        }

        const bool flank = isFlanking(enemy, in.playerHeadWorld);
        const bool crouchLeg = (in.playerEyeHeightM <= kCrouchMaxEyeY && in.zone == HitZone::LegsStilts);
        const bool cleanPlane = !in.isRanged && !in.isBluntButtstock && (in.isThrust || isCutPlaneAligned(
            in.cutDir, in.weaponForward, in.weaponUp, enemy, in.zone, in.profile.plane_tolerance_deg));

        float severMult = in.isBluntButtstock ? 0.f : in.profile.sever_multiplier;
        float hpMult = 1.0f;
        const bool counterOpeningHit = (enemy.parry_counter_timer_s > 0.f);
        if (flank && !in.isBluntButtstock) severMult *= kFlankSeverMultiplier;
        if (crouchLeg && !in.isBluntButtstock) severMult *= kCrouchLegMultiplier;
        if (cleanPlane) {
            severMult *= kCleanPlaneMultiplier;
            totalCleanPlaneCuts += 1;
        }
        if (counterOpeningHit) {
            if (enemy.is_boss) {
                // Keep boss exposed-window HP damage cleanly inside 1.0x-1.75x while
                // rewarding counter openings with crisp limb-sever follow-through!
                if (!in.isBluntButtstock) severMult *= 1.45f;
                enemy.parry_counter_timer_s = 0.f;
            } else {
                // Timed Parry / Physical Dodge Counter Opening: 2.0x HP & sever damage
                // to cleanly dismember the staggered attacker's limb!
                if (!in.isBluntButtstock) severMult *= kCounterSlashDamageMult;
                hpMult *= in.isBluntButtstock ? 1.25f : kCounterSlashDamageMult;
                enemy.parry_counter_timer_s = 0.f;
            }
        }

        const Ammo ammoTag = in.ammo.value_or(Ammo::Plain);
        if (in.ammo.has_value()) {
            switch (*in.ammo) {
                case Ammo::Plain:
                    break;
                case Ammo::Heavy:
                    if (in.zone != HitZone::CoreSeal) {
                        severMult *= kHeavyBoneMultiplier;
                        enemy.tryApplyStagger(0.45f, false, 2.2f);
                    }
                    break;
                case Ammo::Cinder:
                    zs.cauterized = true;
                    enemy.cauterized_burning = true;
                    enemy.burn_timer_s = std::max(enemy.burn_timer_s, 3.5f);
                    pushCallout("+CINDER CAUTERIZE", in.zone, in.slot, enemy.zoneWorldPos(in.zone),
                                Ammo::Cinder, 0.f, 0.f, false, false, flank, crouchLeg, cleanPlane);
                    break;
                case Ammo::Bile:
                    if (!zs.bile_softened) {
                        zs.bile_softened = true;
                        zs.armor_plating = std::max(0.f, zs.armor_plating - kBileArmorReduction);
                        pushCallout("+BILE SOFTEN", in.zone, in.slot, enemy.zoneWorldPos(in.zone),
                                    Ammo::Bile, 0.f, 0.f, false, false, flank, crouchLeg, cleanPlane);
                    }
                    break;
                case Ammo::Aether:
                    if (!enemy.zone(HitZone::CoreSeal).seam_revealed) {
                        enemy.zone(HitZone::CoreSeal).seam_revealed = true;
                        pushCallout("+AETHER REVEAL", HitZone::CoreSeal, in.slot,
                                    enemy.zoneWorldPos(HitZone::CoreSeal), Ammo::Aether,
                                    0.f, 0.f, false, false, flank, crouchLeg, cleanPlane);
                    }
                    break;
            }
        }

        const float effArmor = std::max(0.f, zs.armor_plating * (1.f - in.profile.armor_pierce));
        const bool coreExposedNow = enemy.coreSealExposed();
        const bool heavyRiflePiercer = in.isRanged && in.profile.armor_pierce >= 0.55f;
        const float sealedCoreRatio = enemy.is_swarmer ? 0.88f : (enemy.is_boss ? 1.15f : (heavyRiflePiercer ? 0.84f : kSealedCoreHpRatio));
        const float limbRatio = enemy.is_swarmer ? 1.05f : (enemy.is_boss ? 1.28f : (heavyRiflePiercer ? 0.92f : kLimbHpRatio));
        const float exposedCoreRatio = enemy.is_boss ? 1.75f : kExposedCoreHpRatio;
        const float zoneHpRatio = (in.zone == HitZone::CoreSeal)
            ? (coreExposedNow ? exposedCoreRatio : sealedCoreRatio)
            : (zs.severed ? (enemy.is_swarmer ? 0.95f : (enemy.is_boss ? 1.05f : kSeveredLimbHpRatio)) : limbRatio);
        const float armorDamp = enemy.is_boss ? (1.f - effArmor * 0.15f) : (1.f - effArmor * 0.5f);
        const float finalHp = in.baseHpDamage * hpMult * zoneHpRatio * armorDamp;
        const float finalSever = in.isBluntButtstock
            ? 0.f
            : (in.baseSeverDamage * severMult * (1.f - effArmor * (enemy.is_boss ? 0.25f : 1.0f)));

        enemy.hp = std::max(0.f, enemy.hp - finalHp);
        zs.integrity = std::max(0.f, zs.integrity - finalSever);
        if (!zs.cauterized && !in.isBluntButtstock) {
            enemy.bleed_timer_s = std::max(enemy.bleed_timer_s, 3.0f);
        }
        if (!in.isBluntButtstock) {
            fluidDropsActive = std::min(kFluidDropBudget, fluidDropsActive + 10);
        } else if (enemy.alive()) {
            // Solid blunt wood/iron buttstock stagger!
            out.bluntStagger = enemy.tryApplyStagger(enemy.is_boss ? 0.38f : 0.65f, !hadPoiseBeforeHit, 1.8f);
        }

        out.hpDamage = finalHp;
        out.severDamage = finalSever;
        out.cleanPlane = cleanPlane;
        out.flankBonus = flank;
        out.crouchBonus = crouchLeg;
        out.counterBonus = counterOpeningHit;
        out.tag = in.isBluntButtstock
            ? "+BUTTSTOCK BASH"
            : (counterOpeningHit ? "+COUNTER SLASH" : (cleanPlane ? "+CLEAN PLANE" : "+SURGICAL HIT"));

        const Vec3 zonePos = enemy.zoneWorldPos(in.zone);
        const Vec3 planeN = enemy.zonePlaneNormalWorld(in.zone);

        // 1. Grounded coup-de-grace instant execution on crippled enemy!
        //    (On Floor Bosses, grounded coup-de-grace executes only once Stage 3 / low HP < 22%
        //     or CoreSeal integrity is broken, so severing legs opens the posture & deals massive
        //     damage instead of trivially 1-shotting a full-HP boss.)
        const bool bossCanExecute = !enemy.is_boss ||
            (enemy.boss_stage == BossStage::Stage3 &&
             (enemy.hp <= enemy.max_hp * 0.22f || enemy.zone(HitZone::CoreSeal).integrity <= 0.f));
        if (!in.isBluntButtstock && enemy.grounded_coup_de_grace_open && bossCanExecute &&
            (in.isThrust || in.zone == HitZone::CoreSeal || in.zone == HitZone::HeadBell)) {
            enemy.core_ruptured = true;
            enemy.hp = 0.f;
            enemy.zone(HitZone::CoreSeal).severed = true;
            enemy.zone(HitZone::CoreSeal).integrity = 0.f;
            out.triggeredSever = true;
            out.triggeredRupture = true;
            out.enemyKilled = true;
            out.hitstopSeconds = 0.075f;
            out.tag = "+COUP DE GRACE";
            totalRuptures += 1;
            totalSevers += 1;
            fluidDropsActive = std::min(kFluidDropBudget, fluidDropsActive + 24);
            spawnSeverVfx(enemy, HitZone::CoreSeal, zonePos, planeN, in.cutDir, true);
        } else if (!in.isBluntButtstock && in.zone == HitZone::CoreSeal &&
                   enemy.coreSealExposed() &&
                   bossCanExecute &&
                   (in.isThrust || in.profile.armor_pierce >= 0.45f || zs.seam_revealed || zs.integrity <= 0.f ||
                    enemy.detached_parts >= 2)) {
            // 2. Piercing exposed CoreSeal triggers immediate lethal rupture!
            enemy.core_ruptured = true;
            enemy.hp = 0.f;
            zs.severed = true;
            zs.integrity = 0.f;
            out.triggeredSever = true;
            out.triggeredRupture = true;
            out.enemyKilled = true;
            out.hitstopSeconds = 0.075f;
            out.tag = "+CORE RUPTURE";
            totalRuptures += 1;
            totalSevers += 1;
            fluidDropsActive = std::min(kFluidDropBudget, fluidDropsActive + 24);
            spawnSeverVfx(enemy, HitZone::CoreSeal, zonePos, planeN, in.cutDir, true);
        } else if (!in.isBluntButtstock && !zs.severed && zs.enabled && zs.integrity <= 0.f &&
                   !(enemy.is_boss && in.zone == HitZone::CoreSeal && !enemy.coreSealExposed())) {
            // 3. Anatomical limb / bell sever with functional enemy degradation!
            zs.severed = true;
            out.triggeredSever = true;
            out.hitstopSeconds = 0.065f;
            enemy.detached_parts += 1;
            totalSevers += 1;
            if (flank) totalFlankSevers += 1;
            if (enemy.is_boss) {
                enemy.sever_recoil_timer_s = std::max(enemy.sever_recoil_timer_s, 0.55f);
            }
            // Arterial shock burst weakens the enemy visibly while leaving >=1 HP
            // for a deliberate surgical finish unless raw HP was already depleted.
            if (enemy.hp > 1.f) {
                const float burstFrac = enemy.is_boss ? 0.06f : kSeverHpBurstFraction;
                const float burst = enemy.max_hp * burstFrac;
                const float nextHp = std::max(1.f, enemy.hp - burst);
                out.hpDamage += (enemy.hp - nextHp);
                enemy.hp = nextHp;
            }
            if (!zs.cauterized) {
                enemy.bleed_timer_s = std::max(enemy.bleed_timer_s, 5.5f);
            }
            fluidDropsActive = std::min(kFluidDropBudget, fluidDropsActive + 18);
            spawnSeverVfx(enemy, in.zone, zonePos, planeN, in.cutDir, false);

            switch (in.zone) {
                case HitZone::HeadBell:
                    enemy.bell_shattered = true;
                    enemy.tryApplyStagger(kHeadBellStaggerS, !hadPoiseBeforeHit, 2.6f);
                    out.shatteredBell = true;
                    out.tag = "+BELL SHATTER";
                    break;
                case HitZone::WeaponArm:
                    enemy.primary_tell_disarmed = true;
                    enemy.tryApplyStagger(kWeaponArmStaggerS, !hadPoiseBeforeHit, 2.6f);
                    out.disarmedPrimary = true;
                    out.tag = "+DISARM SEVER";
                    break;
                case HitZone::OffhandArm:
                    enemy.offhand_disarmed = true;
                    enemy.tryApplyStagger(kWeaponArmStaggerS * 0.90f, !hadPoiseBeforeHit, 2.6f);
                    out.disarmedOffhand = true;
                    out.tag = "+OFFHAND SEVER";
                    break;
                case HitZone::LegsStilts:
                    enemy.legs_crippled = true;
                    enemy.advance_speed_mps = enemy.base_advance_speed_mps * (enemy.is_boss ? 0.62f : 0.50f);
                    enemy.grounded_coup_de_grace_open = true;
                    enemy.tryApplyStagger(kLegsCrippleStaggerS, !hadPoiseBeforeHit, 2.6f);
                    out.crippledLegs = true;
                    out.tag = "+HAMSTRING CRIPPLE";
                    break;
                case HitZone::CoreSeal:
                case HitZone::Count:
                    break;
            }
        } else if (!in.isBluntButtstock && flank) {
            out.tag = "+FLANK SEVER";
        } else if (!in.isBluntButtstock && crouchLeg) {
            out.tag = "+LOW SEVER";
        }

        // Boss multistage progression escalation (Stage 1 -> Stage 2 -> Stage 3)
        if (enemy.is_boss && enemy.alive()) {
            if (enemy.updateBossStage()) {
                out.bossStageShifted = true;
                out.newBossStage = enemy.boss_stage;
                enemy.tryApplyStagger(0.95f, true, 2.2f);
            }
        }

        // 4. Wall/ceiling crawler detachment on crippling injury (LegsStilts severed or HeadBell staggered/shattered).
        if (enemy.isWallOrCeilingCrawling() &&
            (out.crippledLegs || out.shatteredBell ||
             (in.zone == HitZone::HeadBell && enemy.stagger_timer_s > 0.f))) {
            if (enemy.triggerCrawlFall(enemy.crawl_floor_y)) {
                out.triggeredCrawlFall = true;
                out.fallDamage = enemy.crawl_fall_damage;
                out.hpDamage += out.fallDamage;
                out.tag = "+CRAWL FALL";
            }
        }

        if (enemy.hp <= 0.f) {
            out.enemyKilled = true;
        }
        if (out.hitstopSeconds > 0.f) {
            hitstopSeconds = std::max(hitstopSeconds, out.hitstopSeconds);
        }

        pushCallout(out.tag, in.zone, in.slot, zonePos, ammoTag,
                    out.hpDamage, out.severDamage, out.triggeredSever, out.triggeredRupture,
                    flank, crouchLeg, cleanPlane);
        return out;
    }

    // Apply active environmental hazard damage (FlameJets fire + Cinder burn DoT,
    // SpikePress / SwingingBlade physical trauma + bleed/stagger/gibbing).
    bool applyTrapHazard(int slot, bool isFire, float hpDamage, float burnSeconds, Vec3 hazardCenter) {
        if (slot < 0 || slot >= static_cast<int>(kMaxSlots)) return false;
        auto& enemy = slots[static_cast<size_t>(slot)];
        if (!enemy.alive() || hpDamage <= 0.f) return false;
        const float scaledDmg = hpDamage * std::max(0.25f, enemy.archetype.hpMult);
        enemy.hp = std::max(0.f, enemy.hp - scaledDmg);
        const Vec3 dir = iron::unit(enemy.foot - hazardCenter, {1.f, 0.f, 0.f});
        if (isFire) {
            enemy.cauterized_burning = true;
            enemy.burn_timer_s = std::max(enemy.burn_timer_s, std::max(1.5f, burnSeconds));
            enemy.stagger_timer_s = std::max(enemy.stagger_timer_s, 0.55f);
            enemy.zone(HitZone::CoreSeal).cauterized = true;
        } else {
            enemy.bleed_timer_s = std::max(enemy.bleed_timer_s, 4.0f);
            enemy.stagger_timer_s = std::max(enemy.stagger_timer_s, 0.70f);
            auto& legs = enemy.zone(HitZone::LegsStilts);
            legs.integrity = std::max(0.f, legs.integrity - hpDamage * 0.75f);
            if (!legs.severed && legs.integrity <= 0.f) {
                legs.severed = true;
                enemy.legs_crippled = true;
                enemy.detached_parts += 1;
                totalSevers += 1;
                spawnSeverVfx(enemy, HitZone::LegsStilts, enemy.zoneWorldPos(HitZone::LegsStilts),
                              {0.f, 1.f, 0.f}, dir, false);
            }
        }
        if (enemy.isWallOrCeilingCrawling()) {
            enemy.triggerCrawlFall(enemy.crawl_floor_y);
        }
        const bool killed = enemy.hp <= 0.f;
        if (killed) {
            enemy.core_ruptured = true;
            enemy.zone(HitZone::CoreSeal).severed = true;
            enemy.zone(HitZone::CoreSeal).integrity = 0.f;
            totalRuptures += 1;
            fluidDropsActive = std::min(kFluidDropBudget, fluidDropsActive + 20);
            spawnSeverVfx(enemy, isFire ? HitZone::CoreSeal : HitZone::LegsStilts,
                          enemy.zoneWorldPos(HitZone::CoreSeal), {0.f, 1.f, 0.f}, dir, true);
        }
        pushCallout(isFire ? "+FLAME TRAP" : "+TRAP TRAUMA",
                    isFire ? HitZone::CoreSeal : HitZone::LegsStilts, slot,
                    enemy.zoneWorldPos(HitZone::CoreSeal),
                    isFire ? Ammo::Cinder : Ammo::Plain,
                    hpDamage, isFire ? 0.f : hpDamage * 0.75f,
                    killed, killed, false, false, false);
        return true;
    }

    bool isSlotBurning(int slot) const noexcept {
        const auto* st = slotState(slot);
        return st && st->alive() && st->cauterized_burning && st->burn_timer_s > 0.f;
    }

    // Advance burn/bleed DoT, stagger timers, detached part ballistics, and VFX ages.
    // Returns per-slot DoT HP loss so ControlsScene can sync Encounter HP if desired.
    std::array<float, kMaxSlots> tick(float dt) {
        std::array<float, kMaxSlots> dotDamage{};
        if (dt <= 0.f) return dotDamage;
        if (hitstopSeconds > 0.f) {
            hitstopSeconds = std::max(0.f, hitstopSeconds - dt);
        }
        for (size_t i = 0; i < kMaxSlots; ++i) {
            auto& e = slots[i];
            if (!e.alive()) continue;
            if (e.stagger_timer_s > 0.f) e.stagger_timer_s = std::max(0.f, e.stagger_timer_s - dt);
            if (e.poise_cooldown_s > 0.f) e.poise_cooldown_s = std::max(0.f, e.poise_cooldown_s - dt);
            if (e.parry_counter_timer_s > 0.f) e.parry_counter_timer_s = std::max(0.f, e.parry_counter_timer_s - dt);
            if (e.weakpoint_exposure_timer_s > 0.f) e.weakpoint_exposure_timer_s = std::max(0.f, e.weakpoint_exposure_timer_s - dt);
            if (e.phase_enrage_timer_s > 0.f) e.phase_enrage_timer_s = std::max(0.f, e.phase_enrage_timer_s - dt);
            if (e.sever_recoil_timer_s > 0.f) e.sever_recoil_timer_s = std::max(0.f, e.sever_recoil_timer_s - dt);
            if (e.engagement_timer_s > 0.f) {
                e.engagement_timer_s = std::max(0.f, e.engagement_timer_s - dt);
                if (e.engagement_timer_s <= 0.f && !e.struck_by_player &&
                    e.detached_parts == 0 && e.hp >= e.max_hp - 0.5f) {
                    e.engaged_with_player = false;
                }
            }
            if (e.cauterized_burning && e.burn_timer_s > 0.f) {
                e.burn_timer_s = std::max(0.f, e.burn_timer_s - dt);
                const float dmg = kBurnDpsCinder * dt;
                const float nextHp = std::max(1.f, e.hp - dmg);
                dotDamage[i] += (e.hp - nextHp);
                e.hp = nextHp;
                if (e.burn_timer_s <= 0.f) e.cauterized_burning = false;
            } else if (e.bleed_timer_s > 0.f) {
                e.bleed_timer_s = std::max(0.f, e.bleed_timer_s - dt);
                const float bleedDps = (e.detached_parts >= 2) ? kBleedDpsMultiSever
                                     : (e.detached_parts == 1) ? kBleedDpsOneSever
                                                               : kBleedDpsBase;
                const float dmg = bleedDps * dt;
                const float nextHp = std::max(1.f, e.hp - dmg);
                dotDamage[i] += (e.hp - nextHp);
                e.hp = nextHp;
            }
            if (e.is_boss) e.updateBossStage();
        }
        for (auto it = detachedParts.begin(); it != detachedParts.end();) {
            it->age += dt;
            if (!it->settled) {
                it->vel.y -= 9.8f * dt;
                it->pos = it->pos + it->vel * dt;
                it->angle += 7.5f * dt;
                if (it->pos.y <= it->floorY + 0.06f) {
                    it->pos.y = it->floorY + 0.06f;
                    it->vel.x *= 0.42f;
                    it->vel.z *= 0.42f;
                    it->vel.y = -it->vel.y * 0.25f;
                    if (std::abs(it->vel.y) < 0.25f && std::hypot(it->vel.x, it->vel.z) < 0.15f) {
                        it->settled = true;
                        it->vel = {};
                    }
                }
            }
            if (it->age > 18.f) it = detachedParts.erase(it);
            else ++it;
        }
        for (auto it = severBursts.begin(); it != severBursts.end();) {
            it->age += dt;
            if (it->age >= it->duration) it = severBursts.erase(it);
            else ++it;
        }
        for (auto it = activeCallouts.begin(); it != activeCallouts.end();) {
            it->age += dt;
            if (it->age >= 1.15f) it = activeCallouts.erase(it);
            else ++it;
        }
        return dotDamage;
    }

private:
    void spawnSeverVfx(const AnatomyState& enemy, HitZone zone, Vec3 pos,
                       Vec3 planeNormal, Vec3 cutDir, bool isRupture) {
        severBursts.push_back(SeverBurst{pos, planeNormal, iron::unit(cutDir, {1.f, 0.f, 0.f}),
                                         zone, isRupture, 0.f, isRupture ? 0.62f : 0.48f});
        if (severBursts.size() > 12) severBursts.erase(severBursts.begin());

        // Spawn tumbling detached limb/bell fragment on the floor!
        const Vec3 outDir = iron::unit(Vec3{pos.x - enemy.foot.x, 0.45f, pos.z - enemy.foot.z} + cutDir * 0.6f,
                                       {0.4f, 0.8f, 0.2f});
        detachedParts.push_back(DetachedPart{
            zone,
            pos,
            outDir * (isRupture ? 2.4f : 1.8f) + Vec3{0.f, 1.4f, 0.f},
            iron::unit(iron::cross(outDir, {0.f, 1.f, 0.f}), {1.f, 0.f, 0.f}),
            0.f,
            enemy.foot.y,
            0.f,
            false
        });
        if (detachedParts.size() > 16) detachedParts.erase(detachedParts.begin());
    }

    void pushCallout(std::string_view tag, HitZone zone, int slot, Vec3 worldPos, Ammo ammo,
                     float hpDmg, float severDmg, bool sever, bool rupture,
                     bool flank, bool crouch, bool clean) {
        activeCallouts.push_back(SurgicalEvent{
            tag, zone, slot, worldPos, ammo, hpDmg, severDmg, sever, rupture, flank, crouch, clean, 0.f
        });
        if (activeCallouts.size() > 6) activeCallouts.erase(activeCallouts.begin());
    }
};

// ---------------------------------------------------------------------------
// 6. Thematic Enemy Projectile Classification (Organic / Weapon / Magic)
// ---------------------------------------------------------------------------
// Every projectile-capable enemy in the roster maps deterministically to one
// of 5 unmistakable thematic classes — zero generic/abstract fallbacks.

enum class EnemyProjectileStyle : uint8_t {
    Bile = 0,         // Plague / infirmary / bloated organic foes (bubbling yellow-green bile + mucus)
    BloodSplat = 1,   // Flayed / surgical / flesh / sanguine foes (jagged dark-crimson blood clots & spray)
    Acid = 2,         // Alchemical / vermin / caustic crawler foes (sizzling chartreuse-lime glob & mist)
    RangedWeapon = 3, // Firearms / crossbows / harpoons / needles / throwing iron (metallic bolt + sparks)
    Magic = 4,        // Occult / censer / bell-cant / spectral / wraith foes (teal-violet sigil ember wisp)
};

inline constexpr std::string_view projectileStyleName(EnemyProjectileStyle s) noexcept {
    switch (s) {
        case EnemyProjectileStyle::Bile:         return "bile";
        case EnemyProjectileStyle::BloodSplat:   return "blood_splat";
        case EnemyProjectileStyle::Acid:         return "acid";
        case EnemyProjectileStyle::RangedWeapon: return "ranged_weapon";
        case EnemyProjectileStyle::Magic:        return "magic";
    }
    return "magic";
}

inline EnemyProjectileStyle classifyEnemyProjectile(std::string_view primaryId,
                                                    std::string_view fallbackActorId = {},
                                                    std::string_view damageTypeName = {}) noexcept {
    auto matchId = [](std::string_view id) noexcept -> std::optional<EnemyProjectileStyle> {
        if (id.empty()) return std::nullopt;
        // 0. Floor Bosses (boss_floor_01..08): distinct floor-matched low-volume dangerous projectiles!
        if (id == "boss_floor_01" || id == "boss_floor_05") return EnemyProjectileStyle::Bile;
        if (id == "boss_floor_02" || id == "boss_floor_07") return EnemyProjectileStyle::BloodSplat;
        if (id == "boss_floor_03")                          return EnemyProjectileStyle::Acid;
        if (id == "boss_floor_04" || id == "boss_floor_06") return EnemyProjectileStyle::RangedWeapon;
        if (id == "boss_floor_08")                          return EnemyProjectileStyle::Magic;
        // 1. BloodSplat: hounds, beasts, stalkers, flayed/bloody corpses & surgical flesh foes
        //    (hound/beast/wolf/stalker & bloody zombie/corpse types NEVER emit Magic or RangedWeapon!)
        if (id == "dorsal_flayed" || id == "theatre_butcher" || id == "chorus_graft" ||
            id == "coral_archivist" || id == "gale_hound" || id == "crest_stalker" ||
            id == "kennel_hindring" || id == "bridle_hound" || id == "triptych_lynx" ||
            id == "ink_orderly" || id == "chasm_crawler" || id == "ossuary_sovereign" ||
            id == "tusk_colossus" || id == "scarlet_almoner" || id == "ink_surgeon" ||
            id == "cradle_widow" || id == "hem_threader" || id == "carrion_chandler" ||
            id == "siphon_courser" || id == "ossuary_surrogate" ||
            id.find("flayed") != std::string_view::npos || id.find("butcher") != std::string_view::npos ||
            id.find("scarlet") != std::string_view::npos || id.find("surgeon") != std::string_view::npos ||
            id.find("blood") != std::string_view::npos || id.find("carrion") != std::string_view::npos ||
            id.find("hound") != std::string_view::npos || id.find("wolf") != std::string_view::npos ||
            id.find("beast") != std::string_view::npos || id.find("stalker") != std::string_view::npos ||
            id.find("hindring") != std::string_view::npos || id.find("lynx") != std::string_view::npos ||
            id.find("corpse") != std::string_view::npos || id.find("revenant") != std::string_view::npos ||
            id.find("flesheater") != std::string_view::npos || id.find("cadaver") != std::string_view::npos ||
            id.find("undead") != std::string_view::npos || id.find("maw") != std::string_view::npos) {
            return EnemyProjectileStyle::BloodSplat;
        }
        // 2. Bile: plague / infirmary / zombie / husk / bloated organic / crawler foes
        if (id == "mire_toad" || id == "slag_toad" || id == "furnace_glutton" ||
            id == "ward_husk" || id == "parapet_husk" || id == "gullet_specimen" ||
            id == "gutter_crawler" || id == "briar_crawler" ||
            id == "cistern_cantor" || id == "marrow_parasol" || id == "pallbearer_sow" ||
            id == "urn_groom" || id == "reliquary_snail" || id == "mortuary_bellows" ||
            id == "grave_shingle" ||
            id.find("toad") != std::string_view::npos || id.find("glutton") != std::string_view::npos ||
            id.find("husk") != std::string_view::npos || id.find("gullet") != std::string_view::npos ||
            id.find("bile") != std::string_view::npos || id.find("plague") != std::string_view::npos ||
            id.find("zombie") != std::string_view::npos || id.find("ghoul") != std::string_view::npos ||
            id.find("crawler") != std::string_view::npos || id.find("rot") != std::string_view::npos) {
            return EnemyProjectileStyle::Bile;
        }
        // 3. Acid: alchemical / venomous vermin / caustic insectoid foes
        if (id == "silt_slug" || id == "venom_wyrm" || id == "oculus_scarab" ||
            id == "flytrap_mantis" || id == "roamer_scout" || id == "abyssal_angler" ||
            id == "clockglass_widow" || id == "hearse_crab" || id == "rosary_asp" ||
            id == "sexton_scorpion" || id == "sluice_beetle" || id == "vault_louse" ||
            id == "votive_flea" || id == "obol_wasp" || id == "lamp_medusa" ||
            id.find("slug") != std::string_view::npos || id.find("wyrm") != std::string_view::npos ||
            id.find("scarab") != std::string_view::npos || id.find("scorpion") != std::string_view::npos ||
            id.find("venom") != std::string_view::npos || id.find("acid") != std::string_view::npos ||
            id.find("mantis") != std::string_view::npos) {
            return EnemyProjectileStyle::Acid;
        }
        // 4. RangedWeapon: armed constructs / wardens / crossbows / harpoons / throwing iron
        if (id == "brass_kiru" || id == "kiru_sentinel" ||
            id == "scythe_warden" || id == "viaduct_harvester" ||
            id == "shutter_saint" || id == "flue_keeper" ||
            id == "cistern_diver" || id == "widows_oculus" || id == "glass_lecturer" ||
            id == "vesper_astronomer" || id == "warden" || id == "latch_bailiff" ||
            id == "lantern_garpike" || id == "last_archivist" || id == "night_cartographer" ||
            id == "marrow_notary" || id == "ambulance_star" || id == "catafalque_kite" ||
            id == "knuckle_pilgrim" || id == "margin_mantis" ||
            id == "pall_crane" || id == "processional_hart" ||
            id == "pulpit_runner" || id == "quay_knocker" || id == "sacristy_terrapin" ||
            id == "salter_of_names" || id == "thorn_abbess" || id == "tithe_weight" ||
            id == "undertow_usher" || id == "velum_dancer" ||
            id == "vestry_porter" || id == "wax_arbitrator" || id == "wheel_penitent" ||
            id.find("kiru") != std::string_view::npos || id.find("warden") != std::string_view::npos ||
            id.find("harvester") != std::string_view::npos ||
            id.find("diver") != std::string_view::npos || id.find("bailiff") != std::string_view::npos) {
            return EnemyProjectileStyle::RangedWeapon;
        }
        // 5. Magic: occult / censer / bell-cant / spectral / wraith foes
        if (id == "cinder_wisp" || id == "lure_drifter" || id == "pyre_morph" ||
            id == "reliquary_seraph" || id == "roamer_caller" || id == "candle_ewe" ||
            id == "chasuble_ray" || id == "choir_clam" || id == "choir_twin" ||
            id == "font_hydra" || id == "hearth_chimera" || id == "incense_train" ||
            id == "last_visitor" || id == "mirrorgraft" || id == "organ_votary" ||
            id == "peal_bat" || id == "tide_chorister" || id == "window_moth" ||
            id.find("wisp") != std::string_view::npos || id.find("seraph") != std::string_view::npos ||
            id.find("drifter") != std::string_view::npos || id.find("caller") != std::string_view::npos ||
            id.find("choir") != std::string_view::npos || id.find("chorister") != std::string_view::npos ||
            id.find("incense") != std::string_view::npos || id.find("votary") != std::string_view::npos ||
            id.find("pyre") != std::string_view::npos || id.find("moth") != std::string_view::npos ||
            id.find("mirror") != std::string_view::npos) {
            return EnemyProjectileStyle::Magic;
        }
        return std::nullopt;
    };

    if (auto s = matchId(primaryId)) return *s;
    if (auto s = matchId(fallbackActorId)) return *s;
    if (damageTypeName == "poison") return EnemyProjectileStyle::Bile;
    if (damageTypeName == "magic" || damageTypeName == "fire") return EnemyProjectileStyle::Magic;
    return EnemyProjectileStyle::RangedWeapon;
}

// ---------------------------------------------------------------------------
// 8. Bloody Pulsating Directional Wound-Like Scar Guide Helpers (glow == 16)
// ---------------------------------------------------------------------------

// Dedicated material/glow tag rendered by `controls_gl.hpp` on standard alpha-blended
// unlit batches (`architecture == 0 && painted == 0`, e.g. `meleeCueBatch`).
inline constexpr float kWoundScarGlowTag     = 16.f;
inline constexpr float kWoundScarTroughAlpha = 0.34f; // Heartbeat trough (Phase B) target ceiling (~0.28..0.36)
inline constexpr float kWoundScarMaxAlpha    = 0.80f; // Heartbeat peak (Phase A) ceiling (~0.72..0.82)

struct WoundScarStyle {
    Vec3 baseColor{0.92f, 0.09f, 0.07f}; // Vivid arterial blood-crimson wound hue
    float halfLengthM = 0.130f;          // Half-span along cut direction (full scar ~26 cm)
    float halfWidthM  = 0.029f;          // Transverse ribbon half-width (~5.8 cm feathered envelope)
    float curveAmpM   = 0.014f;          // Organic arch / S-bend amplitude (zero straight ruler bars)
    int segments      = 10;              // Smooth curved strip segments (60 verts per guide)
    float phaseSeed   = 0.f;             // Per-zone curvature phase offset
};

// Canonical directional cut vector (entry u=0 -> exit u=1) perpendicular to the
// anatomical cutting-plane normal, projected cleanly into viewer-facing space so
// the slash direction reads clearly from any flanking angle.
inline Vec3 woundScarCutDirection(Vec3 planeNormalWorld,
                                  Vec3 viewerForward,
                                  Vec3 viewerRight,
                                  Vec3 viewerUp,
                                  HitZone zone) noexcept {
    const Vec3 n = iron::unit(planeNormalWorld, {0.f, 1.f, 0.f});
    Vec3 tangent = iron::cross(viewerForward, n);
    if (iron::length(tangent) < 0.08f) {
        tangent = iron::cross(viewerUp, n);
    }
    tangent = iron::unit(tangent, viewerRight);
    // Consistent ergonomic VR slash direction (entry u=0 -> exit u=1):
    // - Arms: top-down / diagonal cleave bias (natural limb-severing chop)
    // - HeadBell / LegsStilts / CoreSeal: left-to-right sweep across viewer space
    if (zone == HitZone::WeaponArm || zone == HitZone::OffhandArm) {
        const float upDot = iron::dot(tangent, viewerUp);
        if (upDot > 0.15f) tangent = tangent * -1.f;
        else if (std::abs(upDot) <= 0.15f && iron::dot(tangent, viewerRight) < 0.f)
            tangent = tangent * -1.f;
    } else {
        if (iron::dot(tangent, viewerRight) < 0.f) tangent = tangent * -1.f;
    }
    return tangent;
}

// Rich, readable arterial-blood wound-scar palette & proportions per anatomical zone
// (deep arterial blood-crimson outer bruise -> wet-blood scarlet/vermilion core;
// viridian-tinted when bile-softened; zero neon arcade bars and zero glowing circles).
inline WoundScarStyle woundScarStyleFor(HitZone zone,
                                        float integrityFrac,
                                        bool exposed,
                                        bool bileSoftened,
                                        bool seamRevealed,
                                        bool coupDeGrace,
                                        bool telegraphHot = false) noexcept {
    const float damaged = 1.f - std::clamp(integrityFrac, 0.f, 1.f);
    WoundScarStyle s{};
    s.phaseSeed = static_cast<float>(static_cast<int>(zone)) * 1.6180339f;
    switch (zone) {
        case HitZone::HeadBell:
            s.baseColor   = {0.92f, 0.11f, 0.07f}; // Vivid arterial crimson cranial cleft
            s.halfLengthM = 0.125f + 0.020f * damaged;
            s.halfWidthM  = 0.028f + 0.006f * damaged;
            break;
        case HitZone::WeaponArm:
        case HitZone::OffhandArm:
            s.baseColor   = {0.95f, 0.09f, 0.07f}; // Wet arterial blood / torn-tendon scarlet
            s.halfLengthM = 0.132f + 0.022f * damaged;
            s.halfWidthM  = 0.030f + 0.006f * damaged;
            break;
        case HitZone::LegsStilts:
            s.baseColor   = {0.90f, 0.11f, 0.07f}; // Deep arterial hamstring gash
            s.halfLengthM = 0.135f + 0.022f * damaged;
            s.halfWidthM  = 0.029f + 0.006f * damaged;
            break;
        case HitZone::CoreSeal:
        default:
            if (coupDeGrace) {
                s.baseColor   = {1.00f, 0.15f, 0.09f};
                s.halfLengthM = 0.150f;
                s.halfWidthM  = 0.034f;
            } else if (seamRevealed || exposed) {
                s.baseColor   = {0.98f, 0.13f, 0.09f};
                s.halfLengthM = 0.142f;
                s.halfWidthM  = 0.032f;
            } else {
                // Sealed chest seam: darker arterial crimson lesion
                s.baseColor   = {0.76f, 0.07f, 0.06f};
                s.halfLengthM = 0.104f;
                s.halfWidthM  = 0.024f;
            }
            break;
    }
    if (bileSoftened) {
        s.baseColor = {0.36f, 0.72f, 0.26f}; // Viridian-tinted bile-softened lesion
    } else if (damaged > 0.45f) {
        const float k = (damaged - 0.45f) / 0.55f;
        s.baseColor = {
            std::min(1.00f, s.baseColor.x + 0.08f * k),
            std::min(0.16f, s.baseColor.y + 0.04f * k),
            std::min(0.11f, s.baseColor.z + 0.02f * k),
        };
    }
    if (telegraphHot) {
        if (!bileSoftened) s.baseColor = {1.00f, 0.14f, 0.09f};
        s.halfLengthM *= 1.14f;
        s.halfWidthM  *= 1.16f;
    }
    return s;
}

// Emit an organic, gently arched, tapered wound-like scar ribbon into `mesh` (typically
// `meshes[meleeCueBatch]`), conforming strictly to the `controls_gl.hpp` `glow == 16.f` contract:
//   - `u` progresses strictly 0.0 -> 1.0 along `cutDirWorld` (cut entry -> cut exit)
//   - `v` spans 0.0 -> 1.0 across the feathered wound width (0.5 = central incision cleft)
//   - `textured == kWoundScarGlowTag` (16.f)
inline void appendWoundScarRibbon(iron::WorldMesh& mesh,
                                  Vec3 zonePos,
                                  Vec3 cutDirWorld,
                                  Vec3 viewerForward,
                                  Vec3 viewerUp,
                                  const WoundScarStyle& style) {
    const int segs = std::clamp(style.segments, 4, 24);
    const Vec3 dir = iron::unit(cutDirWorld, {1.f, 0.f, 0.f});
    Vec3 perp = iron::cross(viewerForward, dir);
    if (iron::length(perp) < 0.08f) {
        perp = iron::cross(viewerUp, dir);
    }
    perp = iron::unit(perp, viewerUp);

    const float halfLen = std::max(0.03f, style.halfLengthM);
    const float halfW   = std::max(0.008f, style.halfWidthM);
    const float archAmp = style.curveAmpM;

    auto sampleCenter = [&](float u) -> Vec3 {
        const float s = (u - 0.5f) * 2.f;
        const float arch = std::sin(u * iron::pi) * archAmp * 0.75f
                         + std::sin(u * 2.f * iron::pi + style.phaseSeed) * archAmp * 0.35f;
        return zonePos + dir * (s * halfLen) + perp * arch;
    };

    auto sampleHalfWidth = [&](float u) -> float {
        const float env = std::sin(std::clamp(u, 0.f, 1.f) * iron::pi);
        const float belly = 0.30f + 0.70f * std::pow(std::max(0.f, env), 0.55f);
        const float ripple = 1.f + 0.10f * std::sin(u * 9.42478f + style.phaseSeed);
        return halfW * belly * ripple;
    };

    for (int i = 0; i < segs; ++i) {
        const float u0 = static_cast<float>(i) / static_cast<float>(segs);
        const float u1 = static_cast<float>(i + 1) / static_cast<float>(segs);
        const Vec3 c0 = sampleCenter(u0);
        const Vec3 c1 = sampleCenter(u1);
        const float w0 = sampleHalfWidth(u0);
        const float w1 = sampleHalfWidth(u1);

        const iron::WorldVertex a0{c0 - perp * w0, style.baseColor, u0, 0.f, kWoundScarGlowTag};
        const iron::WorldVertex b0{c0 + perp * w0, style.baseColor, u0, 1.f, kWoundScarGlowTag};
        const iron::WorldVertex a1{c1 - perp * w1, style.baseColor, u1, 0.f, kWoundScarGlowTag};
        const iron::WorldVertex b1{c1 + perp * w1, style.baseColor, u1, 1.f, kWoundScarGlowTag};
        mesh.push_back(a0); mesh.push_back(a1); mesh.push_back(b1);
        mesh.push_back(a0); mesh.push_back(b1); mesh.push_back(b0);
    }
}

// Convenience all-in-one zone scar guide emitter matching `drawSurgicalOverlay()` inputs.
inline void appendSurgicalWoundScarGuide(iron::WorldMesh& mesh,
                                         Vec3 zonePos,
                                         Vec3 planeNormalWorld,
                                         Vec3 viewerForward,
                                         Vec3 viewerRight,
                                         Vec3 viewerUp,
                                         HitZone zone,
                                         float integrityFrac,
                                         bool exposed,
                                         bool bileSoftened,
                                         bool seamRevealed,
                                         bool coupDeGrace,
                                         bool telegraphHot = false) {
    const Vec3 cutDir = woundScarCutDirection(
        planeNormalWorld, viewerForward, viewerRight, viewerUp, zone);
    const WoundScarStyle style = woundScarStyleFor(
        zone, integrityFrac, exposed, bileSoftened, seamRevealed, coupDeGrace, telegraphHot);
    appendWoundScarRibbon(mesh, zonePos, cutDir, viewerForward, viewerUp, style);
}

} // namespace vesper::vr::surgical
