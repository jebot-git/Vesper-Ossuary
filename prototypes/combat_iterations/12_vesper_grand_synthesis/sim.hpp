// Iteration 12 — Vesper Grand Synthesis (Production-Candidate Hybrid)
// Unites the strongest VR-native mechanics from Iterations 01-11 for Vesper Ossuary:
//   1. Readable Single-Focus Defense: Amber directional BLOCK rails (<= 42 deg, rail_lock)
//      + Perfect Parry (<= 110 ms, parry_clang + 60 ms hitstop + Guard/Posture Break).
//   2. Expressive Aggression & Momentum: Close-range (<= 2.4 m) Blood-is-Fuel ichor healing
//      + D -> SSS Flow Rank rewarding mid-fight Chest/Hip sling swaps (+ARSENAL SWITCH)
//      across all 24 Infirmary Relics.
//   3. Tactical Focus Window: Last-second physical sidestep (>= 16 cm) or physical crouch
//      (<= 1.15 m) inside clearWalkingRoom within 140 ms of impact triggers a 0.30x Focus
//      Window (1.8 s) for counter-aiming, reloading, or free-hand 3D Rune casting (Ignis/Vespera).
//   4. Anatomical Weak-Point Finisher: Guard-broken or Focus-exposed enemies reveal a physical
//      WeakPoint punctured by Sword axial thrust (>= 9.5 cm), Pistol Ivory Riposte, Polearm
//      braced fluid cut, or braced Lever Rifle Choir Lance.
//   5. Strict Quest 3 Touch Plus controls (kAllowStickLocomotion == false), PlayspaceLocomotion
//      (clearWalkingRoom + frameChange() invariance), and all 4 Vesper weapon rules across 24/24.
#pragma once

#include "../quest3_controls.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace vesper::vr::combat_iter::iter12 {

static_assert(!quest3::TouchPlusInput::kAllowStickLocomotion,
              "Iteration 12 strictly forbids thumbstick locomotion.");
static_assert(kRosterCount == 24,
              "Iteration 12 requires the complete 24-weapon Infirmary Relic roster.");

// ---------------------------------------------------------------------------
// 1. Core Production-Candidate Constants & Enums
// ---------------------------------------------------------------------------

inline constexpr float kBlockRailMaxAngleDeg = 42.0f;
inline constexpr float kPerfectParryWindowS  = 0.110f;
inline constexpr float kHitstopDurationS     = 0.060f;
inline constexpr float kIchorHealRangeM      = 2.40f;
inline constexpr float kFocusDodgeWindowS    = 0.140f;
inline constexpr float kFocusTimeScale       = 0.30f;
inline constexpr float kFocusDurationS       = 1.80f;
inline constexpr float kWeakPointRadiusM     = 0.32f;
inline constexpr float kArsenalSwitchWindowS = 3.50f;
inline constexpr float kRadToDeg             = 180.0f / iron::pi;
inline constexpr float kDegToRad             = iron::pi / 180.0f;

enum class ResidentSlot : uint8_t {
    Lead = 0,
    FlankerL = 1,
    FlankerR = 2,
    Count = 3,
};

enum class GuardRailType : uint8_t {
    None = 0,
    Vertical = 1,
    Horizontal = 2,
    DiagonalLeft = 3,
    DiagonalRight = 4,
};

inline constexpr std::string_view guardRailName(GuardRailType r) noexcept {
    switch (r) {
        case GuardRailType::None:          return "none";
        case GuardRailType::Vertical:      return "vertical";
        case GuardRailType::Horizontal:    return "horizontal";
        case GuardRailType::DiagonalLeft:  return "diagonal_left";
        case GuardRailType::DiagonalRight: return "diagonal_right";
    }
    return "unknown";
}

enum class FlowRank : uint8_t {
    D = 0,
    C = 1,
    B = 2,
    A = 3,
    S = 4,
    SS = 5,
    SSS = 6,
};

inline constexpr std::string_view flowRankName(FlowRank r) noexcept {
    switch (r) {
        case FlowRank::D:   return "D";
        case FlowRank::C:   return "C";
        case FlowRank::B:   return "B";
        case FlowRank::A:   return "A";
        case FlowRank::S:   return "S";
        case FlowRank::SS:  return "SS";
        case FlowRank::SSS: return "SSS";
    }
    return "D";
}

inline constexpr FlowRank flowRankForScore(float score) noexcept {
    if (score >= 600.f) return FlowRank::SSS;
    if (score >= 470.f) return FlowRank::SS;
    if (score >= 350.f) return FlowRank::S;
    if (score >= 240.f) return FlowRank::A;
    if (score >= 140.f) return FlowRank::B;
    if (score >= 60.f)  return FlowRank::C;
    return FlowRank::D;
}

enum class RuneType : uint8_t {
    None = 0,
    Ignis = 1,
    Vespera = 2,
};

inline constexpr std::string_view runeName(RuneType r) noexcept {
    switch (r) {
        case RuneType::None:    return "none";
        case RuneType::Ignis:   return "ignis";
        case RuneType::Vespera: return "vespera";
    }
    return "none";
}

enum class FinisherKind : uint8_t {
    None = 0,
    SwordAxialThrust = 1,
    PistolIvoryRiposte = 2,
    PolearmFluidCut = 3,
    RifleChoirLance = 4,
};

inline constexpr std::string_view finisherName(FinisherKind k) noexcept {
    switch (k) {
        case FinisherKind::None:               return "none";
        case FinisherKind::SwordAxialThrust:   return "sword_axial_thrust";
        case FinisherKind::PistolIvoryRiposte: return "pistol_ivory_riposte";
        case FinisherKind::PolearmFluidCut:    return "polearm_fluid_cut";
        case FinisherKind::RifleChoirLance:    return "rifle_choir_lance";
    }
    return "none";
}

// ---------------------------------------------------------------------------
// 2. Per-Weapon Trait Modifiers Across All 24 Infirmary Relics
// ---------------------------------------------------------------------------

struct TraitModifiers {
    float hp_mult = 1.0f;
    float guard_mult = 1.0f;
    float weak_point_mult = 1.0f;
    float ichor_mult = 1.0f;
    float parry_bonus_s = 0.0f;
    float shield_radius_bonus_m = 0.0f;
    float bolt_catch_radius_bonus_m = 0.0f;
    bool pierces_all_lined_up = false;
};

inline constexpr TraitModifiers traitModifiersFor(WeaponTrait trait) noexcept {
    TraitModifiers m{};
    switch (trait) {
        // 6 Swords
        case WeaponTrait::NeedleThrust:      m.weak_point_mult = 1.35f; m.parry_bonus_s = 0.015f; break;
        case WeaponTrait::CenserTaper:       m.hp_mult = 1.12f; m.guard_mult = 1.10f; break;
        case WeaponTrait::CrescentHook:      m.guard_mult = 1.35f; break;
        case WeaponTrait::BelliedCut:        m.hp_mult = 1.10f; m.parry_bonus_s = 0.010f; break;
        case WeaponTrait::SerratedBleed:     m.ichor_mult = 1.45f; m.hp_mult = 1.08f; break;
        case WeaponTrait::QuickParryDagger:  m.parry_bonus_s = 0.025f; m.weak_point_mult = 1.15f; break;

        // 6 Polearms
        case WeaponTrait::LongReachPike:     m.hp_mult = 1.10f; break;
        case WeaponTrait::HookedScythe:      m.guard_mult = 1.30f; break;
        case WeaponTrait::TwinBladeSpin:     m.shield_radius_bonus_m = 0.14f; break;
        case WeaponTrait::CrookSnare:        m.guard_mult = 1.35f; break;
        case WeaponTrait::ShearCleaver:      m.hp_mult = 1.22f; m.guard_mult = 1.25f; break;
        case WeaponTrait::ArmorChisel:       m.weak_point_mult = 1.30f; m.hp_mult = 1.12f; break;

        // 6 Pistols
        case WeaponTrait::BalancedSix:       m.bolt_catch_radius_bonus_m = 0.08f; break;
        case WeaponTrait::TenRoundDrum:      m.guard_mult = 1.08f; break;
        case WeaponTrait::QuadMagnum:        m.hp_mult = 1.25f; m.guard_mult = 1.30f; break;
        case WeaponTrait::CompassSight:      m.weak_point_mult = 1.40f; break;
        case WeaponTrait::SootScatter:       m.ichor_mult = 1.35f; m.guard_mult = 1.18f; break;
        case WeaponTrait::TwelveFanFire:     m.hp_mult = 1.05f; break;

        // 6 Lever-Action Rifles
        case WeaponTrait::HeavyBlunderLance: m.guard_mult = 1.35f; m.hp_mult = 1.12f; break;
        case WeaponTrait::FrostLodestone:    m.weak_point_mult = 1.18f; break;
        case WeaponTrait::CrankVolley:       m.hp_mult = 1.28f; m.guard_mult = 1.30f; break;
        case WeaponTrait::OraclePierce:      m.hp_mult = 1.20f; m.pierces_all_lined_up = true; break;
        case WeaponTrait::CompactCarbine:    m.ichor_mult = 1.25f; break;
        case WeaponTrait::TriuneHarpoon:     m.weak_point_mult = 1.45f; break;
    }
    return m;
}

inline constexpr float ammoDamageMult(vesper::Ammo ammo) noexcept {
    switch (ammo) {
        case vesper::Ammo::Plain:  return 1.00f;
        case vesper::Ammo::Heavy:  return 1.22f;
        case vesper::Ammo::Cinder: return 1.16f;
        case vesper::Ammo::Bile:   return 1.12f;
        case vesper::Ammo::Aether: return 1.26f;
    }
    return 1.0f;
}

inline constexpr float ammoGuardMult(vesper::Ammo ammo) noexcept {
    switch (ammo) {
        case vesper::Ammo::Plain:  return 1.00f;
        case vesper::Ammo::Heavy:  return 1.40f;
        case vesper::Ammo::Cinder: return 1.20f;
        case vesper::Ammo::Bile:   return 1.15f;
        case vesper::Ammo::Aether: return 1.30f;
    }
    return 1.0f;
}

// ---------------------------------------------------------------------------
// 3. Resident, WeakPoint, Projectile, Firearm & Rune State
// ---------------------------------------------------------------------------

struct WeakPoint {
    bool open = false;
    float timer_s = 0.f;
    iron::Vec3 local_offset{0.f, 1.30f, 0.22f};
    iron::Vec3 world_pos{};
    float radius_m = kWeakPointRadiusM;
    std::string_view anatomy = "sternum_pendulum";
    bool opened_by_guard_break = false;
    bool opened_by_focus = false;

    void expose(iron::Vec3 resident_pos, float duration_s, bool by_guard, bool by_focus) noexcept {
        open = true;
        timer_s = std::max(timer_s, duration_s);
        world_pos = resident_pos + local_offset;
        if (by_guard) opened_by_guard_break = true;
        if (by_focus) opened_by_focus = true;
    }

    void close() noexcept {
        open = false;
        timer_s = 0.f;
        opened_by_guard_break = false;
        opened_by_focus = false;
    }
};

struct Resident {
    ResidentSlot slot = ResidentSlot::Lead;
    std::string_view name = "Ossuary Sovereign";
    iron::Vec3 pos{0.f, 0.f, -1.90f};
    float bearing_deg = 0.f;

    float hp = 150.f;
    float max_hp = 150.f;
    float guard = 100.f;
    float max_guard = 100.f;
    bool alive = true;
    bool guard_broken = false;
    bool focus_exposed = false;
    float stagger_timer_s = 0.f;

    // Active attack / Amber BLOCK rail state
    bool active_attack = false;
    bool high_sweep = false;
    GuardRailType rail_type = GuardRailType::None;
    float telegraph_s = 0.f;
    float attack_elapsed_s = 0.f;
    float impact_s = 0.f;
    float damage = 22.f;
    bool rail_hold = false;
    float rail_hold_duration_s = 0.f;
    float last_rail_angle_deg = 180.f;
    bool rail_lock_emitted = false;
    bool dodge_earned = false;
    bool resolved = false;

    WeakPoint weak_point{};

    float timeToImpactS() const noexcept {
        return active_attack ? std::max(0.f, impact_s - attack_elapsed_s) : 999.f;
    }
};

struct Projectile {
    bool active = false;
    ResidentSlot source = ResidentSlot::FlankerR;
    iron::Vec3 pos{};
    iron::Vec3 prev_pos{};
    iron::Vec3 vel{};
    float radius_m = 0.14f;
    float damage = 15.f;
    vesper::Ammo ammo = vesper::Ammo::Aether;
    bool marked_catchable = false;
    bool deflected_by_spin = false;
    bool caught_by_pistol = false;
    bool evaded_by_focus = false;
};

struct PistolState {
    int weapon_index = 12;
    int capacity = 6;
    int barrel_index = 0;
    bool cylinder_open = false;
    std::array<std::optional<vesper::Ammo>, 12> chambers{};
    bool free_riposte_ready = false;
    vesper::Ammo free_riposte_ammo = vesper::Ammo::Aether;

    void initForWeapon(int idx, bool prefill = true) noexcept {
        weapon_index = idx;
        const int cap = (idx >= 0 && idx < static_cast<int>(kRosterCount) &&
                         kRoster24[static_cast<size_t>(idx)].weapon_class == WeaponClass::Pistol)
                            ? static_cast<int>(kRoster24[static_cast<size_t>(idx)].capacity)
                            : 6;
        capacity = std::clamp(cap, 4, 12);
        barrel_index = 0;
        cylinder_open = false;
        free_riposte_ready = false;
        free_riposte_ammo = vesper::Ammo::Aether;
        chambers.fill(std::nullopt);
        if (prefill) {
            for (int i = 0; i < capacity; ++i) {
                chambers[static_cast<size_t>(i)] = vesper::Ammo::Plain;
            }
        }
    }

    int loadedCount() const noexcept {
        int n = 0;
        for (int i = 0; i < capacity; ++i) {
            if (chambers[static_cast<size_t>(i)].has_value()) ++n;
        }
        return n;
    }

    int headSlot() const noexcept {
        return vesper::vr::pistol::headSlot(barrel_index, false, capacity);
    }

    bool toggleCylinder() noexcept {
        cylinder_open = !cylinder_open;
        return cylinder_open;
    }

    // Round-preserving load into next empty physical chamber using pistol::loadSlot.
    bool loadOneRound(vesper::Ammo ammo) noexcept {
        if (!cylinder_open) return false;
        const int loaded = loadedCount();
        if (loaded >= capacity) return false;
        const int preferred = vesper::vr::pistol::loadSlot(barrel_index, false, loaded, capacity);
        if (!chambers[static_cast<size_t>(preferred)].has_value()) {
            chambers[static_cast<size_t>(preferred)] = ammo;
            return true;
        }
        for (int offset = 0; offset < capacity; ++offset) {
            const int slot = (barrel_index + offset) % capacity;
            if (!chambers[static_cast<size_t>(slot)].has_value()) {
                chambers[static_cast<size_t>(slot)] = ammo;
                return true;
            }
        }
        return false;
    }

    // Fires a 0-cost bolt-catch Free Riposte if ready, else consumes one cylinder round.
    std::optional<std::pair<vesper::Ammo, bool>> fire() noexcept {
        if (cylinder_open) return std::nullopt;
        if (free_riposte_ready) {
            free_riposte_ready = false;
            return std::pair<vesper::Ammo, bool>{free_riposte_ammo, true};
        }
        for (int step = 0; step < capacity; ++step) {
            const int slot = vesper::vr::pistol::headSlot(barrel_index + step, false, capacity);
            if (chambers[static_cast<size_t>(slot)].has_value()) {
                const vesper::Ammo fired = *chambers[static_cast<size_t>(slot)];
                chambers[static_cast<size_t>(slot)].reset();
                barrel_index = (slot + 1) % capacity;
                return std::pair<vesper::Ammo, bool>{fired, false};
            }
        }
        return std::nullopt;
    }

    void grantBoltCatchRiposte(vesper::Ammo ammo) noexcept {
        free_riposte_ready = true;
        free_riposte_ammo = ammo;
    }
};

struct RifleState {
    int weapon_index = 18;
    int capacity = 6;
    std::vector<vesper::Ammo> magazine{};
    std::optional<vesper::Ammo> chambered{};
    bool release_gate_locked = false;
    vesper::vr::RifleLeverGesture lever_gesture{};

    void initForWeapon(int idx, bool prefill = true) {
        weapon_index = idx;
        const int cap = (idx >= 0 && idx < static_cast<int>(kRosterCount) &&
                         kRoster24[static_cast<size_t>(idx)].weapon_class == WeaponClass::Rifle)
                            ? static_cast<int>(kRoster24[static_cast<size_t>(idx)].capacity)
                            : 6;
        capacity = std::clamp(cap, 4, 6);
        magazine.clear();
        chambered.reset();
        release_gate_locked = false;
        lever_gesture = {};
        if (prefill) {
            chambered = vesper::Ammo::Plain;
            for (int i = 1; i < capacity; ++i) {
                magazine.push_back(vesper::Ammo::Plain);
            }
        }
    }

    bool loadSidePort(vesper::Ammo ammo) {
        if (static_cast<int>(magazine.size()) >= capacity) return false;
        magazine.push_back(ammo);
        return true;
    }

    int totalRounds() const noexcept {
        return static_cast<int>(magazine.size()) + (chambered.has_value() ? 1 : 0);
    }
};

struct RuneTraceState {
    bool tracing = false;
    bool consumed = false;
    iron::Vec3 start_pos{};
    iron::Vec3 min_pos{};
    iron::Vec3 max_pos{};
    iron::Vec3 last_pos{};
    float path_len_m = 0.f;
    float duration_s = 0.f;
    int sample_count = 0;
    RuneType last_cast = RuneType::None;

    void reset() noexcept {
        tracing = false;
        consumed = false;
        path_len_m = 0.f;
        duration_s = 0.f;
        sample_count = 0;
    }

    RuneType update(float dt, bool empty_hand, bool trigger_held,
                    iron::Vec3 hand_pos, const hands::Pose& stage_delta) noexcept {
        if (!empty_hand || !trigger_held) {
            reset();
            return RuneType::None;
        }
        if (consumed) return RuneType::None;

        if (!tracing) {
            tracing = true;
            start_pos = hand_pos;
            min_pos = hand_pos;
            max_pos = hand_pos;
            last_pos = hand_pos;
            path_len_m = 0.f;
            duration_s = 0.f;
            sample_count = 1;
            return RuneType::None;
        }

        const iron::Vec3 prev_reframed = hands::apply(stage_delta, last_pos);
        start_pos = hands::apply(stage_delta, start_pos);
        min_pos = hands::apply(stage_delta, min_pos);
        max_pos = hands::apply(stage_delta, max_pos);

        const float seg = iron::length(hand_pos - prev_reframed);
        last_pos = hand_pos;
        path_len_m += seg;
        duration_s += dt;
        ++sample_count;

        min_pos.x = std::min(min_pos.x, hand_pos.x);
        min_pos.y = std::min(min_pos.y, hand_pos.y);
        min_pos.z = std::min(min_pos.z, hand_pos.z);
        max_pos.x = std::max(max_pos.x, hand_pos.x);
        max_pos.y = std::max(max_pos.y, hand_pos.y);
        max_pos.z = std::max(max_pos.z, hand_pos.z);

        const float vert_span = max_pos.y - min_pos.y;
        const float horiz_span = std::hypot(max_pos.x - min_pos.x, max_pos.z - min_pos.z);

        if (path_len_m >= 0.24f && duration_s >= 0.10f && sample_count >= 5) {
            if (vert_span >= 0.16f && vert_span >= horiz_span * 0.85f) {
                consumed = true;
                last_cast = RuneType::Ignis;
                return RuneType::Ignis;
            }
            if (horiz_span >= 0.20f) {
                consumed = true;
                last_cast = RuneType::Vespera;
                return RuneType::Vespera;
            }
        }
        return RuneType::None;
    }
};

struct CombatEvent {
    float time_s = 0.f;
    std::string_view tag{};
    ResidentSlot target = ResidentSlot::Lead;
    float value = 0.f;
};

// ---------------------------------------------------------------------------
// 4. GrandSynthesisSim — Production-Candidate Combat Simulation
// ---------------------------------------------------------------------------

struct GrandSynthesisSim {
    quest3::Quest3Rig q3{};
    PlayspaceLocomotion locomotion{};
    std::array<Resident, 3> residents{};
    std::vector<Projectile> projectiles{};
    std::array<PistolState, 2> pistols{};
    std::array<RifleState, 2> rifles{};
    vesper::vr::PolearmSpin polearm_spin{};
    std::array<RuneTraceState, 2> runes{};

    vesper::Ammo selected_ammo = vesper::Ammo::Plain;

    // Blood-is-Fuel close-range ichor healing
    float player_hp = 100.f;
    float player_max_hp = 100.f;
    float ichor_healed_total = 0.f;
    int ichor_heal_events = 0;

    // D -> SSS Flow Rank + Arsenal Switch
    float flow_score = 0.f;
    FlowRank flow_rank = FlowRank::D;
    int last_scoring_weapon = -1;
    bool arsenal_switch_primed = false;
    float arsenal_switch_timer_s = 0.f;
    int arsenal_switch_count = 0;

    // Tactical Focus Window (0.30x for 1.8 s) & Hitstop (60 ms)
    float focus_timer_s = 0.f;
    float hitstop_s = 0.f;
    int focus_triggers = 0;

    // Telemetry & verification counters
    int perfect_parry_count = 0;
    int rail_block_count = 0;
    int guard_break_count = 0;
    int weak_point_finishers = 0;
    FinisherKind last_finisher = FinisherKind::None;
    int ignis_casts = 0;
    int vespera_casts = 0;
    int polearm_fluid_cuts = 0;
    int polearm_guard_sweeps = 0;
    int polearm_spin_deflects = 0;
    int pistol_bolt_catches = 0;
    int pistol_free_ripostes = 0;
    int rifle_shots_fired = 0;
    int rifle_lever_cycles = 0;
    int rifle_gate_rejects = 0;

    std::array<float, 2> melee_cooldown_s{0.f, 0.f};
    float sim_time_s = 0.f;
    float head_yaw_rad = 0.f;
    std::vector<CombatEvent> events{};

    bool reset(const PhysicalRoom& room,
               dungeon::Playspace stage,
               iron::Vec3 start_head = {0.f, 1.66f, 0.f},
               float clearance = 0.12f) {
        *this = GrandSynthesisSim{};
        if (!locomotion.configure(room, stage, start_head, clearance)) {
            return false;
        }
        locomotion.setNeutralAnchor(start_head, 0.f);
        q3.rig.head = {locomotion.headWorldPos(), {0, 0, 0, 1}};
        q3.rig.prev_head = q3.rig.head;
        q3.rig.head_initialized = true;

        // Default Quest 3 front-cone optical holsters across all 4 classes
        q3.setHolsterWeapon(quest3::Q3HolsterSlot::LeftHip, 3);     // Sainted Sabre (Sword)
        q3.setHolsterWeapon(quest3::Q3HolsterSlot::RightHip, 14);   // Condemned Visage (Pistol 4-rd)
        q3.setHolsterWeapon(quest3::Q3HolsterSlot::ChestLeft, 10);  // Sunken Abbot (Polearm)
        q3.setHolsterWeapon(quest3::Q3HolsterSlot::ChestRight, 20); // Comet Brood (Rifle 4-rd)

        // Default combat pairing: Right = Sainted Sabre (3), Left = Baroness Glass (12)
        equipWeapon(hands::Side::Right, 3);
        equipWeapon(hands::Side::Left, 12);

        initResidents();
        return true;
    }

    void initResidents() noexcept {
        residents[0] = Resident{};
        residents[0].slot = ResidentSlot::Lead;
        residents[0].name = "Ossuary Sovereign";
        residents[0].pos = {0.00f, 0.f, -1.90f};
        residents[0].bearing_deg = 0.f;
        residents[0].hp = 160.f;
        residents[0].max_hp = 160.f;
        residents[0].guard = 100.f;
        residents[0].max_guard = 100.f;
        residents[0].weak_point.local_offset = {0.f, 1.32f, 0.24f};
        residents[0].weak_point.anatomy = "sternum_pendulum";

        residents[1] = Resident{};
        residents[1].slot = ResidentSlot::FlankerL;
        residents[1].name = "Scythe Warden";
        residents[1].pos = {-1.55f, 0.f, -1.10f};
        residents[1].bearing_deg = -54.f;
        residents[1].hp = 135.f;
        residents[1].max_hp = 135.f;
        residents[1].guard = 85.f;
        residents[1].max_guard = 85.f;
        residents[1].weak_point.local_offset = {0.16f, 1.24f, 0.16f};
        residents[1].weak_point.anatomy = "cervical_hinge";

        residents[2] = Resident{};
        residents[2].slot = ResidentSlot::FlankerR;
        residents[2].name = "Reliquary Seraph";
        residents[2].pos = {1.55f, 0.f, -1.10f};
        residents[2].bearing_deg = 54.f;
        residents[2].hp = 135.f;
        residents[2].max_hp = 135.f;
        residents[2].guard = 85.f;
        residents[2].max_guard = 85.f;
        residents[2].weak_point.local_offset = {-0.16f, 1.28f, 0.16f};
        residents[2].weak_point.anatomy = "rib_casket";
    }

    float timeScale() const noexcept {
        return focus_timer_s > 0.f ? kFocusTimeScale : 1.0f;
    }

    bool focusWindowActive() const noexcept {
        return focus_timer_s > 0.f;
    }

    void equipWeapon(hands::Side side, int weapon_index) {
        const int prev = q3.hand(side).equipped_weapon;
        q3.equipWeapon(side, weapon_index);
        if (weapon_index >= 0 && weapon_index < static_cast<int>(kRosterCount)) {
            const auto& spec = kRoster24[static_cast<size_t>(weapon_index)];
            if (spec.weapon_class == WeaponClass::Pistol) {
                pistols[static_cast<size_t>(side)].initForWeapon(weapon_index, true);
            } else if (spec.weapon_class == WeaponClass::Rifle) {
                rifles[static_cast<size_t>(side)].initForWeapon(weapon_index, true);
            }
            if (isTwoHanded(spec.weapon_class)) {
                q3.rig.primary_hand = side;
            }
            if (prev >= 0 && prev != weapon_index) {
                arsenal_switch_primed = true;
                arsenal_switch_timer_s = kArsenalSwitchWindowS;
            }
        }
        runes[static_cast<size_t>(side)].reset();
    }

    bool loadPistolRound(hands::Side side) {
        auto& p = pistols[static_cast<size_t>(side)];
        if (!p.loadOneRound(selected_ammo)) return false;
        q3.haptics.emitCylinderClick(side, 0.9f);
        recordEvent("+PISTOL LOAD", ResidentSlot::Lead, static_cast<float>(p.loadedCount()));
        return true;
    }

    bool loadRifleRound(hands::Side side) {
        auto& r = rifles[static_cast<size_t>(side)];
        if (!r.loadSidePort(selected_ammo)) return false;
        q3.haptics.emitCylinderClick(side, 0.7f);
        recordEvent("+RIFLE LOAD", ResidentSlot::Lead, static_cast<float>(r.totalRounds()));
        return true;
    }

    void startGuardRailAttack(ResidentSlot slot, GuardRailType rail,
                              float telegraph_s = 0.75f, float dmg = 22.f,
                              bool high_sweep = false) {
        auto& r = residents[static_cast<size_t>(slot)];
        if (!r.alive) return;
        r.active_attack = true;
        r.high_sweep = high_sweep;
        r.rail_type = rail;
        r.telegraph_s = std::max(0.15f, telegraph_s);
        r.attack_elapsed_s = 0.f;
        r.impact_s = r.telegraph_s;
        r.damage = dmg;
        r.rail_hold = false;
        r.rail_hold_duration_s = 0.f;
        r.last_rail_angle_deg = 180.f;
        r.rail_lock_emitted = false;
        r.dodge_earned = false;
        r.resolved = false;
        // Lock the physical neutral anchor at tell start so head yaw never corrupts sidestep dodge
        locomotion.setNeutralAnchor(locomotion.head_stage_pos, head_yaw_rad);
    }

    void spawnVolleyBolt(ResidentSlot source, iron::Vec3 target_pos,
                         float speed_mps, vesper::Ammo ammo, bool catchable) {
        const auto& r = residents[static_cast<size_t>(source)];
        const iron::Vec3 origin = r.pos + iron::Vec3{0.f, 1.35f, 0.f};
        const iron::Vec3 dir = iron::unit(target_pos - origin, {0.f, 0.f, 1.f});
        Projectile p{};
        p.active = true;
        p.source = source;
        p.pos = origin;
        p.prev_pos = origin;
        p.vel = dir * std::max(1.5f, speed_mps);
        p.ammo = ammo;
        p.marked_catchable = catchable;
        projectiles.push_back(p);
        locomotion.setNeutralAnchor(locomotion.head_stage_pos, head_yaw_rad);
    }

    // World-space unit vector along a resident's amber BLOCK rail ribbon.
    iron::Vec3 railAxisWorld(const Resident& r) const noexcept {
        const iron::Vec3 to_player = iron::unit(locomotion.headWorldPos() - r.pos, {0, 0, 1});
        const iron::Vec3 up{0.f, 1.f, 0.f};
        const iron::Vec3 right = iron::unit(iron::cross(up, to_player), {1, 0, 0});
        switch (r.rail_type) {
            case GuardRailType::Vertical:      return up;
            case GuardRailType::Horizontal:    return right;
            case GuardRailType::DiagonalLeft:  return iron::unit(right + up, up);
            case GuardRailType::DiagonalRight: return iron::unit(right - up, right);
            case GuardRailType::None:          break;
        }
        return up;
    }

    void step(float dt,
              const hands::Pose& raw_head_stage_pose,
              const quest3::TouchPlusInput& left_stage_in,
              const quest3::TouchPlusInput& right_stage_in) {
        stepWithStagePose(dt, locomotion.stage_pose, raw_head_stage_pose,
                          left_stage_in, right_stage_in);
    }

    void stepWithStagePose(float dt,
                           const hands::Pose& next_stage_pose,
                           const hands::Pose& raw_head_stage_pose,
                           const quest3::TouchPlusInput& left_stage_in,
                           const quest3::TouchPlusInput& right_stage_in) {
        if (dt <= 1e-6f || dt > 0.25f) return;

        // 1. Update STAGE frameChange & real physical playspace locomotion
        const hands::Pose stage_delta = locomotion.setStagePose(next_stage_pose);
        locomotion.update(dt, raw_head_stage_pose.p);

        const hands::Pose head_stage_clamped{locomotion.head_stage_pos, raw_head_stage_pose.q};
        const hands::Pose head_world = locomotion.mapToWorld(head_stage_clamped);
        head_yaw_rad = quest3::TrackingVolume::headYaw(head_world);

        quest3::TouchPlusInput left_world = left_stage_in;
        quest3::TouchPlusInput right_world = right_stage_in;
        left_world.pose = locomotion.mapToWorld(left_stage_in.pose);
        right_world.pose = locomotion.mapToWorld(right_stage_in.pose);

        q3.update(dt, head_world, left_world, right_world, stage_delta);
        sim_time_s += dt;

        for (auto& cd : melee_cooldown_s) cd = std::max(0.f, cd - dt);
        if (arsenal_switch_timer_s > 0.f) {
            arsenal_switch_timer_s = std::max(0.f, arsenal_switch_timer_s - dt);
            if (arsenal_switch_timer_s <= 0.f) arsenal_switch_primed = false;
        }

        // Decay Flow score gently when idle
        flow_score = std::max(0.f, flow_score - dt * 10.f);
        flow_rank = flowRankForScore(flow_score);

        // 2. Quest 3 Touch Plus button actions (A/X ammo cycle, B/Y sling swap or cylinder latch)
        handleTouchPlusButtons(hands::Side::Left);
        handleTouchPlusButtons(hands::Side::Right);

        // 3. Hitstop pauses enemy/world progression while keeping player tracking alive
        if (hitstop_s > 0.f) {
            hitstop_s = std::max(0.f, hitstop_s - dt);
            return;
        }

        // Focus Window countdown (real-time duration = 1.8 s)
        if (focus_timer_s > 0.f) {
            focus_timer_s = std::max(0.f, focus_timer_s - dt);
        }
        const float enemy_dt = dt * timeScale();

        // 4. Update resident timers & WeakPoints
        for (auto& r : residents) {
            if (!r.alive) continue;
            if (r.stagger_timer_s > 0.f) {
                r.stagger_timer_s = std::max(0.f, r.stagger_timer_s - enemy_dt);
                if (r.stagger_timer_s <= 0.f) {
                    r.guard_broken = false;
                    r.focus_exposed = false;
                    r.guard = r.max_guard;
                }
            }
            if (r.weak_point.open) {
                r.weak_point.world_pos = r.pos + r.weak_point.local_offset;
                r.weak_point.timer_s = std::max(0.f, r.weak_point.timer_s - enemy_dt);
                if (r.weak_point.timer_s <= 0.f) {
                    r.weak_point.close();
                }
            }
        }

        // 5. Evaluate Readable Single-Focus Defense & Tactical Focus Window
        updateResidentAttacks(dt, enemy_dt);

        // 6. Update PolearmSpin (strictly 2H braced 3-mode)
        updatePolearmModes(dt);

        // 7. Update incoming projectiles (Polearm Mode 3 spin deflect, Pistol bolt catch, Focus dodge)
        updateProjectiles(enemy_dt);

        // 8. Evaluate Swords, Pistols, Lever Rifles, and Free-Hand 3D Rune Casting
        updateHandActions(dt, hands::Side::Right, stage_delta);
        updateHandActions(dt, hands::Side::Left, stage_delta);
    }

private:
    void recordEvent(std::string_view tag, ResidentSlot target, float value = 0.f) {
        events.push_back(CombatEvent{sim_time_s, tag, target, value});
    }

    void addFlowScore(float points, int weapon_index, ResidentSlot target) {
        float bonus = 0.f;
        if (arsenal_switch_primed && weapon_index >= 0 && weapon_index != last_scoring_weapon) {
            bonus = 85.f;
            arsenal_switch_primed = false;
            arsenal_switch_timer_s = 0.f;
            ++arsenal_switch_count;
            recordEvent("+ARSENAL SWITCH", target, bonus);
        }
        if (weapon_index >= 0) {
            last_scoring_weapon = weapon_index;
        }
        flow_score = std::clamp(flow_score + points + bonus, 0.f, 750.f);
        flow_rank = flowRankForScore(flow_score);
    }

    // Close-range Blood-is-Fuel ichor healing (strictly <= 2.4 m)
    void tryBloodIsFuelHeal(const Resident& r, float base_heal, float ichor_mult = 1.0f) {
        const float dist = iron::length(r.pos - locomotion.headWorldPos());
        const iron::Vec3 horiz{r.pos.x - locomotion.headWorldPos().x, 0.f,
                               r.pos.z - locomotion.headWorldPos().z};
        const float horiz_dist = iron::length(horiz);
        if (std::min(dist, horiz_dist) > kIchorHealRangeM) return;
        const float amount = base_heal * ichor_mult;
        const float before = player_hp;
        player_hp = std::min(player_max_hp, player_hp + amount);
        const float gained = player_hp - before;
        if (gained > 0.f) {
            ichor_healed_total += gained;
            ++ichor_heal_events;
            recordEvent("+BLOOD ICHOR", r.slot, gained);
        }
    }

    void breakGuard(Resident& r, bool by_focus = false) {
        r.guard = 0.f;
        r.guard_broken = true;
        r.stagger_timer_s = std::max(r.stagger_timer_s, 3.2f);
        r.active_attack = false;
        r.weak_point.expose(r.pos, 3.2f, true, by_focus);
        ++guard_break_count;
        recordEvent("+GUARD BREAK", r.slot, 1.f);
    }

    void triggerFocusWindow(ResidentSlot source_slot) {
        focus_timer_s = kFocusDurationS;
        ++focus_triggers;
        auto& r = residents[static_cast<size_t>(source_slot)];
        if (r.alive) {
            r.focus_exposed = true;
            r.stagger_timer_s = std::max(r.stagger_timer_s, 2.4f);
            r.weak_point.expose(r.pos, 2.4f, false, true);
        }
        q3.haptics.emitBoth(0.65f, 0.055f, 155.f, "focus_window");
        addFlowScore(65.f, -1, source_slot);
        recordEvent("+FOCUS WINDOW 0.30x", source_slot, kFocusTimeScale);
    }

    void damageResident(Resident& r, float hp_dmg, float guard_dmg,
                        int weapon_index, float ichor_mult = 1.0f,
                        bool allow_ichor = true) {
        if (!r.alive) return;
        if (hp_dmg > 0.f) {
            r.hp = std::max(0.f, r.hp - hp_dmg);
            if (allow_ichor) {
                tryBloodIsFuelHeal(r, std::clamp(hp_dmg * 0.25f, 4.f, 22.f), ichor_mult);
            }
        }
        if (guard_dmg > 0.f && !r.guard_broken) {
            r.guard = std::max(0.f, r.guard - guard_dmg);
            if (r.guard <= 0.f) {
                breakGuard(r, false);
            }
        }
        if (r.hp <= 0.f) {
            r.alive = false;
            r.active_attack = false;
            r.weak_point.close();
            recordEvent("+RESIDENT SLAIN", r.slot, 0.f);
        }
        addFlowScore(hp_dmg > 0.f ? 42.f : 28.f, weapon_index, r.slot);
    }

    void executeWeakPointFinisher(Resident& r, FinisherKind kind,
                                  hands::Side side, int weapon_index,
                                  float base_dmg, float ichor_mult) {
        const auto& spec = kRoster24[static_cast<size_t>(weapon_index)];
        const auto mods = traitModifiersFor(spec.per_weapon_trait);
        const float crit_dmg = base_dmg * 2.40f * mods.weak_point_mult;

        r.weak_point.close();
        r.guard_broken = false;
        r.focus_exposed = false;
        hitstop_s = kHitstopDurationS;
        ++weak_point_finishers;
        last_finisher = kind;

        q3.haptics.emitLimbSever(side, 1.0f);
        damageResident(r, crit_dmg, 0.f, weapon_index, ichor_mult * 1.35f, true);
        addFlowScore(110.f, weapon_index, r.slot);
        recordEvent("+WEAK-POINT FINISHER", r.slot, crit_dmg);
    }

    void handleTouchPlusButtons(hands::Side side) {
        // A (Right) / X (Left): cycle the 5 vesper::Ammo types
        if (q3.primaryPressedEdge(side)) {
            const auto next = (static_cast<size_t>(selected_ammo) + 1u) % 5u;
            selected_ammo = static_cast<vesper::Ammo>(next);
            q3.haptics.emitCylinderClick(side, 0.55f);
            recordEvent("+AMMO CYCLE", ResidentSlot::Lead, static_cast<float>(next));
        }

        // B (Right) / Y (Left): Chest/Hip sling swap if near optical holster; else Pistol cylinder latch
        if (q3.secondaryPressedEdge(side)) {
            const int before_idx = q3.hand(side).equipped_weapon;
            if (q3.tryHolsterSwap(side, 0.28f)) {
                const int after_idx = q3.hand(side).equipped_weapon;
                if (after_idx >= 0 && after_idx < static_cast<int>(kRosterCount)) {
                    const auto& spec = kRoster24[static_cast<size_t>(after_idx)];
                    if (spec.weapon_class == WeaponClass::Pistol &&
                        pistols[static_cast<size_t>(side)].weapon_index != after_idx) {
                        pistols[static_cast<size_t>(side)].initForWeapon(after_idx, true);
                    } else if (spec.weapon_class == WeaponClass::Rifle &&
                               rifles[static_cast<size_t>(side)].weapon_index != after_idx) {
                        rifles[static_cast<size_t>(side)].initForWeapon(after_idx, true);
                    }
                    if (isTwoHanded(spec.weapon_class)) {
                        q3.rig.primary_hand = side;
                    }
                }
                if (before_idx != after_idx) {
                    arsenal_switch_primed = true;
                    arsenal_switch_timer_s = kArsenalSwitchWindowS;
                }
                runes[static_cast<size_t>(side)].reset();
                recordEvent("+SLING SWAP", ResidentSlot::Lead, static_cast<float>(after_idx));
                return;
            }

            // Otherwise, if holding a Pistol, toggle round-preserving cylinder latch
            const int eq = q3.hand(side).equipped_weapon;
            if (eq >= 0 && eq < static_cast<int>(kRosterCount) &&
                kRoster24[static_cast<size_t>(eq)].weapon_class == WeaponClass::Pistol) {
                const bool opened = pistols[static_cast<size_t>(side)].toggleCylinder();
                q3.haptics.emitCylinderClick(side, 0.85f);
                recordEvent(opened ? "+CYLINDER OPEN" : "+CYLINDER CLOSE",
                            ResidentSlot::Lead,
                            static_cast<float>(pistols[static_cast<size_t>(side)].loadedCount()));
            }
        }
    }

    float bestRailAlignmentDeg(const Resident& r, hands::Side& out_side) const noexcept {
        const iron::Vec3 rail = railAxisWorld(r);
        float best = 180.f;
        out_side = hands::Side::Right;
        for (hands::Side side : {hands::Side::Left, hands::Side::Right}) {
            const auto& h = q3.hand(side);
            if (h.equipped_weapon < 0 || !h.tracked) continue;
            const auto& spec = kRoster24[static_cast<size_t>(h.equipped_weapon)];
            if (spec.weapon_class == WeaponClass::Polearm && !q3.twoHandedBraced()) continue;
            if (spec.weapon_class == WeaponClass::Rifle && !q3.twoHandedBraced()) continue;

            // Weapon blade/shaft axis: for 2H braced weapons use shaft_vector, else weapon up/forward plane
            iron::Vec3 axis = h.upAxis();
            if (isTwoHanded(spec.weapon_class) && q3.twoHandedBraced()) {
                axis = iron::unit(q3.rig.shaft_vector, h.upAxis());
            }
            const float cos_a = std::clamp(std::abs(iron::dot(axis, rail)), 0.f, 1.f);
            const float deg = std::acos(cos_a) * kRadToDeg;
            if (deg < best) {
                best = deg;
                out_side = side;
            }
        }
        return best;
    }

    void updateResidentAttacks(float dt, float enemy_dt) {
        for (auto& r : residents) {
            if (!r.alive || !r.active_attack) continue;

            r.attack_elapsed_s += enemy_dt;
            const float tti = std::max(0.f, r.impact_s - r.attack_elapsed_s);

            // Check amber BLOCK rail alignment (<= 42 deg)
            hands::Side guard_side = hands::Side::Right;
            r.last_rail_angle_deg = bestRailAlignmentDeg(r, guard_side);
            const bool aligned = (r.last_rail_angle_deg <= kBlockRailMaxAngleDeg);
            if (aligned) {
                if (!r.rail_hold) {
                    r.rail_hold = true;
                    r.rail_hold_duration_s = 0.f;
                    if (!r.rail_lock_emitted) {
                        r.rail_lock_emitted = true;
                        q3.haptics.emitRailLock(guard_side, 1.0f);
                        recordEvent("+RAIL LOCK", r.slot, r.last_rail_angle_deg);
                    }
                } else {
                    r.rail_hold_duration_s += dt;
                }
            } else {
                r.rail_hold = false;
                r.rail_hold_duration_s = 0.f;
            }

            // Check last-second physical dodge (>= 16 cm sidestep or <= 1.15 m crouch) within 140 ms of impact
            const bool physical_evade =
                locomotion.dodge_lean_active || (locomotion.crouched && (r.high_sweep || tti <= kFocusDodgeWindowS));
            if (!r.dodge_earned && physical_evade && tti <= kFocusDodgeWindowS) {
                r.dodge_earned = true;
                r.active_attack = false;
                r.resolved = true;
                triggerFocusWindow(r.slot);
                continue;
            }

            // Impact resolution
            if (r.attack_elapsed_s >= r.impact_s) {
                r.active_attack = false;
                r.resolved = true;

                // Safe crouch under high sweep or sidestep out of line
                if (locomotion.dodge_lean_active || (r.high_sweep && locomotion.crouched)) {
                    recordEvent("+DODGE EVADE", r.slot, 0.f);
                    continue;
                }

                if (aligned) {
                    const int eq = q3.hand(guard_side).equipped_weapon;
                    const float parry_bonus =
                        (eq >= 0 && eq < static_cast<int>(kRosterCount))
                            ? traitModifiersFor(kRoster24[static_cast<size_t>(eq)].per_weapon_trait).parry_bonus_s
                            : 0.f;
                    const float parry_window = kPerfectParryWindowS + parry_bonus;

                    if (r.rail_hold_duration_s <= parry_window + 1e-4f) {
                        // Perfect Parry!
                        ++perfect_parry_count;
                        hitstop_s = kHitstopDurationS;
                        q3.haptics.emitParryClang(guard_side, 1.0f);
                        recordEvent("+PERFECT PARRY", r.slot, r.rail_hold_duration_s);
                        addFlowScore(75.f, eq, r.slot);
                        breakGuard(r, false);
                    } else {
                        // Standard HOLD Rail Block
                        ++rail_block_count;
                        q3.haptics.emitRailLock(guard_side, 0.85f);
                        r.guard = std::max(0.f, r.guard - 28.f);
                        if (r.guard <= 0.f) breakGuard(r, false);
                        addFlowScore(30.f, eq, r.slot);
                        recordEvent("+RAIL BLOCK", r.slot, r.last_rail_angle_deg);
                    }
                } else {
                    // Unblocked hit
                    player_hp = std::max(0.f, player_hp - r.damage);
                    flow_score = std::max(0.f, flow_score - 90.f);
                    flow_rank = flowRankForScore(flow_score);
                    q3.haptics.emitBoth(0.75f, 0.080f, 95.f, "player_hit");
                    recordEvent("!PLAYER HIT", r.slot, r.damage);
                }
            }
        }
    }

    Resident* findBestTargetForRay(iron::Vec3 origin, iron::Vec3 dir, float max_range_m,
                                   bool& hit_weak_point) noexcept {
        Resident* best = nullptr;
        float best_dist = max_range_m;
        hit_weak_point = false;

        for (auto& r : residents) {
            if (!r.alive) continue;
            // First check open physical WeakPoint sphere
            if (r.weak_point.open) {
                const iron::Vec3 to_wp = r.weak_point.world_pos - origin;
                const float proj = iron::dot(to_wp, dir);
                if (proj > 0.f && proj <= best_dist) {
                    const iron::Vec3 closest = origin + dir * proj;
                    if (iron::length(r.weak_point.world_pos - closest) <= r.weak_point.radius_m + 0.16f) {
                        best = &r;
                        best_dist = proj;
                        hit_weak_point = true;
                        continue;
                    }
                }
            }
            // Body capsule center
            const iron::Vec3 body = r.pos + iron::Vec3{0.f, 1.15f, 0.f};
            const iron::Vec3 to_body = body - origin;
            const float proj = iron::dot(to_body, dir);
            if (proj > 0.f && proj <= best_dist) {
                const iron::Vec3 closest = origin + dir * proj;
                if (iron::length(body - closest) <= 0.58f) {
                    best = &r;
                    best_dist = proj;
                    hit_weak_point = r.weak_point.open &&
                                     iron::length(r.weak_point.world_pos - closest) <= r.weak_point.radius_m + 0.25f;
                }
            }
        }
        return best;
    }

    Resident* findNearestAliveResident(iron::Vec3 from, float max_dist_m) noexcept {
        Resident* best = nullptr;
        float best_d = max_dist_m;
        for (auto& r : residents) {
            if (!r.alive) continue;
            const float d = iron::length(iron::Vec3{r.pos.x - from.x, 0.f, r.pos.z - from.z});
            if (d <= best_d) {
                best_d = d;
                best = &r;
            }
        }
        return best;
    }

    void updatePolearmModes(float dt) {
        const auto& prim = q3.primary();
        const int idx = prim.equipped_weapon;
        if (idx < 0 || idx >= static_cast<int>(kRosterCount) ||
            kRoster24[static_cast<size_t>(idx)].weapon_class != WeaponClass::Polearm) {
            polearm_spin = {};
            return;
        }
        if (!q3.twoHandedBraced()) {
            // Strictly 2H braced: unbraced polearm cannot sweep, spin, or cut
            polearm_spin = {};
            return;
        }

        const auto& spec = kRoster24[static_cast<size_t>(idx)];
        const auto mods = traitModifiersFor(spec.per_weapon_trait);
        const bool sweep_pulse = polearm_spin.step(
            dt, q3.primary().pose.p, q3.support().pose.p,
            q3.rig.head, head_yaw_rad, spec.length_m);
        if (mods.shield_radius_bonus_m > 0.f) {
            polearm_spin.shieldRadius = std::min(0.95f, polearm_spin.shieldRadius + mods.shield_radius_bonus_m);
        }

        // Mode 2: Guard Sweep -> strictly 0.0 HP damage, heavy guard shatter only
        if (sweep_pulse) {
            ++polearm_guard_sweeps;
            const float reach = spec.length_m + 1.15f;
            for (auto& r : residents) {
                if (!r.alive) continue;
                const float d = iron::length(iron::Vec3{r.pos.x - locomotion.headWorldPos().x, 0.f,
                                                        r.pos.z - locomotion.headWorldPos().z});
                if (d <= reach) {
                    damageResident(r, 0.0f, spec.guard_pressure * 1.45f * mods.guard_mult, idx, 1.0f, false);
                }
            }
            q3.haptics.emitBoth(0.65f, 0.045f, 165.f, "polearm_sweep");
            recordEvent("+POLEARM GUARD SWEEP (0 HP)", ResidentSlot::Lead, spec.guard_pressure);
        }
    }

    void updateProjectiles(float enemy_dt) {
        const iron::Vec3 head_p = locomotion.headWorldPos();
        for (auto& p : projectiles) {
            if (!p.active) continue;
            p.prev_pos = p.pos;
            p.pos = p.pos + p.vel * enemy_dt;

            // 1. Polearm Mode 3 Front Spin intercepts projectiles only
            if (polearm_spin.shield) {
                if (polearm_spin.intercept(p.prev_pos, p.pos, p.radius_m)) {
                    p.deflected_by_spin = true;
                    p.active = false;
                    ++polearm_spin_deflects;
                    q3.haptics.emitParryClang(q3.rig.primary_hand, 0.9f);
                    addFlowScore(45.f, q3.primary().equipped_weapon, p.source);
                    recordEvent("+SPIN DEFLECT", p.source, 0.f);
                    continue;
                }
            }

            // 2. Pistol Bolt-Catch grants 0-cost Free Riposte
            if (p.marked_catchable) {
                for (hands::Side side : {hands::Side::Left, hands::Side::Right}) {
                    const auto& h = q3.hand(side);
                    if (h.equipped_weapon < 0 || !h.tracked) continue;
                    const auto& spec = kRoster24[static_cast<size_t>(h.equipped_weapon)];
                    if (spec.weapon_class != WeaponClass::Pistol) continue;
                    const auto mods = traitModifiersFor(spec.per_weapon_trait);
                    const float catch_r = 0.28f + p.radius_m + mods.bolt_catch_radius_bonus_m;
                    if (iron::length(p.pos - h.pose.p) <= catch_r) {
                        p.caught_by_pistol = true;
                        p.active = false;
                        pistols[static_cast<size_t>(side)].grantBoltCatchRiposte(p.ammo);
                        ++pistol_bolt_catches;
                        q3.haptics.emitParryClang(side, 0.85f);
                        addFlowScore(55.f, h.equipped_weapon, p.source);
                        recordEvent("+BOLT CATCH (FREE RIPOSTE)", p.source, 0.f);
                        break;
                    }
                }
                if (!p.active) continue;
            }

            // 3. Check player head proximity (Focus Window dodge or hit)
            const float speed = std::max(0.1f, iron::length(p.vel));
            const float dist_to_head = iron::length(p.pos - head_p);
            const float tti = dist_to_head / speed;
            if (!p.evaded_by_focus && tti <= kFocusDodgeWindowS &&
                (locomotion.dodge_lean_active || locomotion.crouched)) {
                p.evaded_by_focus = true;
                p.active = false;
                triggerFocusWindow(p.source);
                continue;
            }

            if (dist_to_head <= p.radius_m + 0.16f) {
                p.active = false;
                player_hp = std::max(0.f, player_hp - p.damage);
                flow_score = std::max(0.f, flow_score - 60.f);
                flow_rank = flowRankForScore(flow_score);
                recordEvent("!BOLT HIT", p.source, p.damage);
            } else if (iron::length(p.pos - head_p) > 12.f) {
                p.active = false;
            }
        }
    }

    void castRune(hands::Side side, RuneType rune) {
        q3.haptics.emitRuneComplete(side, 1.0f);
        if (rune == RuneType::Ignis) {
            ++ignis_casts;
            bool wp_hit = false;
            Resident* target = findBestTargetForRay(
                q3.hand(side).pose.p, q3.hand(side).forwardAxis(), 6.0f, wp_hit);
            if (!target) target = findNearestAliveResident(locomotion.headWorldPos(), 4.5f);
            if (target) {
                damageResident(*target, 38.f, 55.f, -1, 1.15f, true);
                if (target->alive) {
                    target->weak_point.expose(target->pos, 2.8f, false, true);
                }
                recordEvent("+RUNE IGNIS", target->slot, 38.f);
            } else {
                recordEvent("+RUNE IGNIS", ResidentSlot::Lead, 38.f);
            }
            addFlowScore(80.f, -1, ResidentSlot::Lead);
        } else if (rune == RuneType::Vespera) {
            ++vespera_casts;
            for (auto& r : residents) {
                if (!r.alive) continue;
                const float d = iron::length(r.pos - locomotion.headWorldPos());
                if (d <= 4.2f) {
                    damageResident(r, 18.f, 65.f, -1, 1.0f, true);
                    if (r.alive) {
                        r.stagger_timer_s = std::max(r.stagger_timer_s, 2.6f);
                        r.weak_point.expose(r.pos, 2.6f, false, true);
                    }
                }
            }
            addFlowScore(80.f, -1, ResidentSlot::Lead);
            recordEvent("+RUNE VESPERA", ResidentSlot::Lead, 65.f);
        }
    }

    void updateHandActions(float dt, hands::Side side, const hands::Pose& stage_delta) {
        const auto& h = q3.hand(side);
        const auto& touch = q3.touchState(side);
        const int idx = h.equipped_weapon;

        // Free-Hand 3D Rune Casting (strictly requires empty hand: idx < 0)
        if (idx < 0) {
            const RuneType completed = runes[static_cast<size_t>(side)].update(
                dt, true, touch.triggerHeld(), h.pose.p, stage_delta);
            if (completed != RuneType::None) {
                castRune(side, completed);
            }
            return;
        }
        runes[static_cast<size_t>(side)].reset();

        if (idx >= static_cast<int>(kRosterCount) || !h.tracked) return;
        const auto& spec = kRoster24[static_cast<size_t>(idx)];
        const auto mods = traitModifiersFor(spec.per_weapon_trait);

        switch (spec.weapon_class) {
            case WeaponClass::Sword: {
                if (melee_cooldown_s[static_cast<size_t>(side)] > 0.f) break;
                // Priority 1: Deliberate axial thrust (>= 9.5 cm) -> punctures open WeakPoint!
                if (h.thrust_qualified) {
                    Resident* target = findNearestAliveResident(locomotion.headWorldPos(), spec.length_m + 1.85f);
                    if (target) {
                        melee_cooldown_s[static_cast<size_t>(side)] = 0.16f;
                        if (target->weak_point.open) {
                            executeWeakPointFinisher(*target, FinisherKind::SwordAxialThrust,
                                                     side, idx, spec.base_damage * mods.hp_mult, mods.ichor_mult);
                        } else {
                            damageResident(*target, spec.base_damage * 1.15f * mods.hp_mult,
                                           spec.guard_pressure * mods.guard_mult, idx, mods.ichor_mult, true);
                            q3.haptics.emitParryClang(side, 0.70f);
                            recordEvent("+SWORD THRUST", target->slot, spec.base_damage);
                        }
                    }
                    break;
                }
                // Priority 2: Deliberate cut (>= 95 ms, >= min_cut_travel_m, coherent arc)
                if (h.cut_qualified) {
                    Resident* target = findNearestAliveResident(locomotion.headWorldPos(), spec.length_m + 1.85f);
                    if (target) {
                        melee_cooldown_s[static_cast<size_t>(side)] = 0.18f;
                        damageResident(*target, spec.base_damage * mods.hp_mult,
                                       spec.guard_pressure * mods.guard_mult, idx, mods.ichor_mult, true);
                        q3.haptics.emitParryClang(side, 0.65f);
                        recordEvent("+SWORD CUT", target->slot, spec.base_damage * mods.hp_mult);
                    }
                }
                break;
            }

            case WeaponClass::Polearm: {
                // Only primary hand resolves 2H braced Mode 1 Fluid Cut
                if (side != q3.rig.primary_hand) break;
                if (!q3.twoHandedBraced()) break;
                if (polearm_spin.winding || polearm_spin.shield) break;
                if (melee_cooldown_s[static_cast<size_t>(side)] > 0.f) break;
                if (h.cut_qualified) {
                    Resident* target = findNearestAliveResident(locomotion.headWorldPos(), spec.length_m + 1.35f);
                    if (target) {
                        melee_cooldown_s[static_cast<size_t>(side)] = 0.22f;
                        ++polearm_fluid_cuts;
                        if (target->weak_point.open) {
                            executeWeakPointFinisher(*target, FinisherKind::PolearmFluidCut,
                                                     side, idx, spec.base_damage * mods.hp_mult, mods.ichor_mult);
                        } else {
                            damageResident(*target, spec.base_damage * mods.hp_mult,
                                           spec.guard_pressure * mods.guard_mult, idx, mods.ichor_mult, true);
                            q3.haptics.emitBoth(0.70f, 0.045f, 170.f, "polearm_cut");
                            recordEvent("+POLEARM FLUID CUT", target->slot, spec.base_damage * mods.hp_mult);
                        }
                    }
                }
                break;
            }

            case WeaponClass::Pistol: {
                auto& p = pistols[static_cast<size_t>(side)];
                if (p.weapon_index != idx) p.initForWeapon(idx, true);
                if (touch.triggerPressedEdge()) {
                    const auto fired = p.fire();
                    if (!fired) {
                        q3.haptics.emitCylinderClick(side, 0.35f);
                        break;
                    }
                    const vesper::Ammo ammo = fired->first;
                    const bool is_free_riposte = fired->second;
                    if (is_free_riposte) {
                        ++pistol_free_ripostes;
                        recordEvent("+FREE RIPOSTE (0-COST)", ResidentSlot::Lead, 0.f);
                    }
                    q3.haptics.emitLeverSnap(side, is_free_riposte ? 1.0f : 0.75f);

                    bool hit_wp = false;
                    Resident* target = findBestTargetForRay(h.pose.p, h.forwardAxis(), 12.f, hit_wp);
                    if (target) {
                        const float dmg = spec.base_damage * mods.hp_mult * ammoDamageMult(ammo) *
                                          (is_free_riposte ? 1.35f : 1.0f);
                        const float gdmg = spec.guard_pressure * mods.guard_mult * ammoGuardMult(ammo);
                        if (target->weak_point.open && (hit_wp || is_free_riposte)) {
                            executeWeakPointFinisher(*target, FinisherKind::PistolIvoryRiposte,
                                                     side, idx, dmg, mods.ichor_mult);
                        } else {
                            damageResident(*target, dmg, gdmg, idx, mods.ichor_mult, true);
                            recordEvent("+PISTOL SHOT", target->slot, dmg);
                        }
                    }
                }
                break;
            }

            case WeaponClass::Rifle: {
                if (side != q3.rig.primary_hand) break;
                auto& r = rifles[static_cast<size_t>(side)];
                if (r.weapon_index != idx) r.initForWeapon(idx, true);

                // Release gate clears ONLY when Trigger is genuinely released (< kReleaseThreshold)
                if (!touch.triggerHeld() && touch.current.trigger < quest3::TouchPlusInput::kReleaseThreshold) {
                    r.release_gate_locked = false;
                }

                // Strictly foregrip-braced for both lever cycle and firing
                const auto brace = q3.bracePair();
                if (!brace) {
                    r.lever_gesture = {};
                    break;
                }

                // 1. Firing requires: chambered, trigger pressed edge, and release gate unlocked
                if (touch.triggerPressedEdge()) {
                    if (r.release_gate_locked) {
                        ++rifle_gate_rejects;
                        recordEvent("!RELEASE GATE LOCKED", ResidentSlot::Lead, 0.f);
                    } else if (r.chambered.has_value()) {
                        const vesper::Ammo ammo = *r.chambered;
                        r.chambered.reset();
                        ++rifle_shots_fired;
                        q3.haptics.emitBoth(0.90f, 0.060f, 150.f, "rifle_shot");

                        const iron::Vec3 aim_dir = iron::unit(q3.support().pose.p - q3.primary().pose.p,
                                                              h.forwardAxis());
                        bool hit_wp = false;
                        Resident* target = findBestTargetForRay(h.pose.p, aim_dir, 16.f, hit_wp);
                        if (target) {
                            const float dmg = spec.base_damage * mods.hp_mult * ammoDamageMult(ammo);
                            const float gdmg = spec.guard_pressure * mods.guard_mult * ammoGuardMult(ammo);
                            if (target->weak_point.open) {
                                executeWeakPointFinisher(*target, FinisherKind::RifleChoirLance,
                                                         side, idx, dmg, mods.ichor_mult);
                            } else {
                                damageResident(*target, dmg, gdmg, idx, mods.ichor_mult, true);
                                recordEvent("+RIFLE CHOIR SHOT", target->slot, dmg);
                            }
                            if (mods.pierces_all_lined_up) {
                                for (auto& other : residents) {
                                    if (!other.alive || &other == target) continue;
                                    const iron::Vec3 to_o = (other.pos + iron::Vec3{0.f, 1.15f, 0.f}) - h.pose.p;
                                    const float proj = iron::dot(to_o, aim_dir);
                                    if (proj > 0.f && iron::length(to_o - aim_dir * proj) <= 0.70f) {
                                        damageResident(other, dmg * 0.70f, gdmg * 0.60f, idx, mods.ichor_mult, true);
                                    }
                                }
                            }
                        }
                    } else {
                        q3.haptics.emitCylinderClick(side, 0.30f);
                    }
                } else if (touch.triggerHeld() && r.release_gate_locked && r.chambered.has_value()) {
                    // Attempting to keep holding trigger after lever cycle cannot fire (release gate)
                    ++rifle_gate_rejects;
                }

                // 2. Manual RifleLeverGesture while Trigger is held and chamber is empty
                if (touch.triggerHeld() && !r.chambered.has_value() && !r.magazine.empty()) {
                    const bool cycled = r.lever_gesture.sample(
                        h.pose, locomotion.headWorldPos(), dt,
                        true, false, brace, q3.rig.head.q);
                    if (cycled) {
                        r.chambered = r.magazine.front();
                        r.magazine.erase(r.magazine.begin());
                        r.release_gate_locked = true; // Strict release gate engaged!
                        ++rifle_lever_cycles;
                        q3.haptics.emitLeverSnap(side, 1.0f);
                        recordEvent("+LEVER SNAP (RELEASE GATE)", ResidentSlot::Lead,
                                    static_cast<float>(r.totalRounds()));
                    }
                } else if (!touch.triggerHeld()) {
                    r.lever_gesture = {};
                }
                break;
            }
        }
    }
};

} // namespace vesper::vr::combat_iter::iter12
