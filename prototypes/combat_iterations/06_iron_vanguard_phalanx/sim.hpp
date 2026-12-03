// Iteration 06 — Iron Vanguard Phalanx
// 3-Enemy 180-degree Directional Guard-Rail & Physical-Turn Combat Simulation
// Built on Quest 3 Touch Plus controls (quest3_controls.hpp), real room-scale
// PlayspaceLocomotion (clearWalkingRoom), and the full 24-weapon kRoster24.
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

namespace vesper::vr::combat_iter::iter06 {

// ---------------------------------------------------------------------------
// 1. Phalanx Slots, Directional Guard Rails & Attack Types
// ---------------------------------------------------------------------------

enum class PhalanxSlot : uint8_t {
    Lead = 0,          // Center front (~0 deg)
    LeftFlanker = 1,   // Left flank (~-68 deg)
    RightFlanker = 2,  // Right flank (~+68 deg)
    Count = 3,
};

inline constexpr std::string_view phalanxSlotName(PhalanxSlot slot) noexcept {
    switch (slot) {
        case PhalanxSlot::Lead:         return "lead";
        case PhalanxSlot::LeftFlanker:  return "left_flanker";
        case PhalanxSlot::RightFlanker: return "right_flanker";
        case PhalanxSlot::Count:        return "count";
    }
    return "unknown";
}

enum class GuardRailType : uint8_t {
    None = 0,
    DiagonalRightToLeft = 1, // Strike upper-right -> lower-left; guard axis unit(right - up)
    DiagonalLeftToRight = 2, // Strike upper-left -> lower-right; guard axis unit(right + up)
    Vertical = 3,            // Overhead cleave; guard axis horizontal (right)
    Horizontal = 4,          // Wide lateral sweep; guard axis vertical (up)
};

inline constexpr std::string_view guardRailName(GuardRailType rail) noexcept {
    switch (rail) {
        case GuardRailType::None:                return "none";
        case GuardRailType::DiagonalRightToLeft: return "diagonal_rtl";
        case GuardRailType::DiagonalLeftToRight: return "diagonal_ltr";
        case GuardRailType::Vertical:            return "vertical";
        case GuardRailType::Horizontal:          return "horizontal";
    }
    return "unknown";
}

enum class AttackKind : uint8_t {
    None = 0,
    GuardRailStrike = 1,
    FlankerInterrupt = 2,
    PincerTackle = 3,
    VolleyBolt = 4,
};

// ---------------------------------------------------------------------------
// 2. Complete 24/24 Phalanx Weapon Profiles (aligned with kRoster24)
// ---------------------------------------------------------------------------

struct PhalanxWeaponStats {
    uint8_t weapon_index;
    float cleave_arc_deg;          // Multi-enemy cleave / engagement cone (deg)
    float guard_shatter_radius_m;  // Multi-enemy guard-shatter radius (m)
    float volley_break_power;      // Multiplier against flanker interrupts & volleys
    float rail_parry_bonus;        // Extra guard/posture break on directional rail parry
    uint8_t max_multi_targets;     // Maximum phalanx enemies struck by one action (1..3)
};

inline constexpr std::array<PhalanxWeaponStats, kRosterCount> kPhalanxStats24{{
    // --- 6 Swords (0..5) ---
    {0,  48.f, 1.25f, 1.15f, 1.35f, 1}, // hourhand_rapier (NeedleThrust)
    {1,  72.f, 1.50f, 1.10f, 1.25f, 2}, // last_processional (CenserTaper)
    {2,  66.f, 1.65f, 1.20f, 1.45f, 2}, // pallid_moon (CrescentHook)
    {3,  78.f, 1.45f, 1.15f, 1.20f, 2}, // sainted_sabre (BelliedCut)
    {4,  64.f, 1.55f, 1.30f, 1.25f, 2}, // twilight_shear (SerratedBleed)
    {5,  52.f, 1.20f, 1.05f, 1.40f, 1}, // vestry_shard (QuickParryDagger)

    // --- 6 Polearms (6..11) ---
    {6,  110.f, 3.10f, 1.25f, 1.25f, 3}, // bone_ladder (LongReachPike)
    {7,  135.f, 2.70f, 1.35f, 1.35f, 3}, // merchant_scales (HookedScythe)
    {8,  120.f, 2.80f, 1.30f, 1.45f, 3}, // mourning_oar (TwinBladeSpin)
    {9,  125.f, 2.85f, 1.45f, 1.30f, 3}, // requiem_crook (CrookSnare)
    {10, 145.f, 2.95f, 1.50f, 1.40f, 3}, // sunken_abbot (ShearCleaver)
    {11, 95.f,  2.45f, 1.48f, 1.32f, 2}, // tithe_chisel (ArmorChisel)

    // --- 6 Pistols (12..17) ---
    {12, 24.f, 1.00f, 1.30f, 1.20f, 1}, // baroness_glass (6-rd BalancedSix)
    {13, 28.f, 0.95f, 1.20f, 1.10f, 1}, // borrowed_minute (10-rd TenRoundDrum)
    {14, 22.f, 1.35f, 1.65f, 1.35f, 1}, // condemned_visage (4-rd QuadMagnum)
    {15, 18.f, 0.90f, 1.55f, 1.25f, 1}, // pilgrims_compass (5-rd CompassSight)
    {16, 36.f, 1.25f, 1.40f, 1.15f, 2}, // sigil_fingers (8-rd SootScatter)
    {17, 30.f, 0.85f, 1.15f, 1.05f, 1}, // vesper_bellows (12-rd TwelveFanFire)

    // --- 6 Lever-Action Rifles (18..23) ---
    {18, 48.f, 2.20f, 1.95f, 1.20f, 2}, // abbey_positive (6-rd HeavyBlunderLance)
    {19, 30.f, 1.65f, 1.65f, 1.25f, 1}, // chimes_of_ice (5-rd FrostLodestone)
    {20, 40.f, 2.10f, 2.10f, 1.30f, 2}, // comet_brood (4-rd CrankVolley)
    {21, 24.f, 1.85f, 2.00f, 1.25f, 3}, // dolmen_oracle (4-rd OraclePierce)
    {22, 34.f, 1.45f, 1.45f, 1.20f, 1}, // rook_of_frost (6-rd CompactCarbine)
    {23, 26.f, 1.75f, 1.85f, 1.25f, 2}, // triune_obelisk (5-rd TriuneHarpoon)
}};

inline constexpr const PhalanxWeaponStats& phalanxWeaponStats(size_t index) {
    return kPhalanxStats24.at(index);
}

// ---------------------------------------------------------------------------
// 3. Round-Preserving Pistol Cylinder & Lever-Action Rifle State
// ---------------------------------------------------------------------------

inline constexpr vesper::Ammo nextAmmoType(vesper::Ammo a) noexcept {
    const uint8_t v = static_cast<uint8_t>(a);
    return static_cast<vesper::Ammo>((v + 1u) % 5u);
}

struct PistolCylinderState {
    uint8_t capacity = 6;
    std::array<std::optional<vesper::Ammo>, 12> chambers{};
    int barrel_index = 0;
    bool head_ahead = false;
    bool latch_open = false;
    vesper::Ammo selected_ammo = vesper::Ammo::Plain;
    bool free_riposte_ready = false;
    vesper::Ammo free_riposte_ammo = vesper::Ammo::Plain;

    void configure(uint8_t cap, vesper::Ammo fill_ammo = vesper::Ammo::Plain) noexcept {
        capacity = std::clamp<uint8_t>(cap, 4, 12);
        chambers.fill(std::nullopt);
        barrel_index = 0;
        head_ahead = false;
        latch_open = false;
        selected_ammo = fill_ammo;
        free_riposte_ready = false;
        free_riposte_ammo = vesper::Ammo::Plain;
        for (int i = 0; i < static_cast<int>(capacity); ++i) {
            chambers[static_cast<size_t>(i)] = fill_ammo;
        }
    }

    int loadedCount() const noexcept {
        int n = 0;
        for (int i = 0; i < static_cast<int>(capacity); ++i) {
            if (chambers[static_cast<size_t>(i)].has_value()) ++n;
        }
        return n;
    }

    vesper::Ammo cycleAmmo() noexcept {
        selected_ammo = nextAmmoType(selected_ammo);
        return selected_ammo;
    }

    // Preserves every loaded round in its exact chamber slot across open/close.
    bool toggleLatch() noexcept {
        latch_open = !latch_open;
        return latch_open;
    }

    bool loadOne(std::optional<vesper::Ammo> ammo_override = std::nullopt) noexcept {
        if (!latch_open) return false;
        const int cap = static_cast<int>(capacity);
        const int rounds = loadedCount();
        if (rounds >= cap) return false;
        const vesper::Ammo ammo = ammo_override.value_or(selected_ammo);
        // Use native vesper::vr::pistol::loadSlot, falling back to first empty slot if needed.
        const int preferred = vesper::vr::pistol::loadSlot(barrel_index, head_ahead, rounds, cap);
        if (!chambers[static_cast<size_t>(preferred)].has_value()) {
            chambers[static_cast<size_t>(preferred)] = ammo;
            return true;
        }
        for (int offset = 0; offset < cap; ++offset) {
            const int slot = (vesper::vr::pistol::headSlot(barrel_index, head_ahead, cap) + offset) % cap;
            if (!chambers[static_cast<size_t>(slot)].has_value()) {
                chambers[static_cast<size_t>(slot)] = ammo;
                return true;
            }
        }
        return false;
    }

    int activeSlot() const noexcept {
        return vesper::vr::pistol::headSlot(barrel_index, head_ahead, static_cast<int>(capacity));
    }

    std::optional<vesper::Ammo> fire(bool& used_free_riposte) noexcept {
        used_free_riposte = false;
        if (latch_open) return std::nullopt;
        if (free_riposte_ready) {
            free_riposte_ready = false;
            used_free_riposte = true;
            return free_riposte_ammo;
        }
        const int cap = static_cast<int>(capacity);
        const int slot = activeSlot();
        const auto round = chambers[static_cast<size_t>(slot)];
        if (round.has_value()) {
            chambers[static_cast<size_t>(slot)].reset();
        }
        barrel_index = (barrel_index + 1) % cap;
        return round;
    }

    // Physical bolt catch chambers +1 round if space exists and primes a free Riposte.
    bool catchBolt(vesper::Ammo bolt_ammo) noexcept {
        free_riposte_ready = true;
        free_riposte_ammo = bolt_ammo;
        const int cap = static_cast<int>(capacity);
        if (loadedCount() < cap) {
            const int slot = vesper::vr::pistol::loadSlot(barrel_index, head_ahead, loadedCount(), cap);
            if (!chambers[static_cast<size_t>(slot)].has_value()) {
                chambers[static_cast<size_t>(slot)] = bolt_ammo;
            } else {
                for (int i = 0; i < cap; ++i) {
                    if (!chambers[static_cast<size_t>(i)].has_value()) {
                        chambers[static_cast<size_t>(i)] = bolt_ammo;
                        break;
                    }
                }
            }
        }
        return true;
    }
};

struct LeverRifleState {
    uint8_t capacity = 6;
    std::vector<vesper::Ammo> magazine{};
    std::optional<vesper::Ammo> chamber{};
    vesper::Ammo selected_ammo = vesper::Ammo::Plain;
    bool require_trigger_release = false;
    float lever_snap_window_s = 0.f;
    bool lever_snap_overcharged = false;
    vesper::vr::RifleLeverGesture lever_gesture{};

    void configure(uint8_t cap, vesper::Ammo fill_ammo = vesper::Ammo::Plain) {
        capacity = std::clamp<uint8_t>(cap, 4, 6);
        magazine.clear();
        for (uint8_t i = 1; i < capacity; ++i) {
            magazine.push_back(fill_ammo);
        }
        chamber = fill_ammo;
        selected_ammo = fill_ammo;
        require_trigger_release = false;
        lever_snap_window_s = 0.f;
        lever_snap_overcharged = false;
        lever_gesture = {};
    }

    vesper::Ammo cycleAmmo() noexcept {
        selected_ammo = nextAmmoType(selected_ammo);
        return selected_ammo;
    }

    bool loadSidePort(std::optional<vesper::Ammo> ammo_override = std::nullopt) {
        if (magazine.size() >= static_cast<size_t>(capacity)) return false;
        magazine.push_back(ammo_override.value_or(selected_ammo));
        return true;
    }

    int totalRounds() const noexcept {
        return static_cast<int>(magazine.size()) + (chamber.has_value() ? 1 : 0);
    }

    void updateTriggerReleaseGate(bool trigger_held) noexcept {
        if (!trigger_held) {
            require_trigger_release = false;
        }
    }

    bool canFire(bool braced, bool trigger_pressed_edge) const noexcept {
        return braced && trigger_pressed_edge && !require_trigger_release && chamber.has_value();
    }

    std::optional<vesper::Ammo> fire(bool braced, bool& out_overcharged) noexcept {
        out_overcharged = false;
        if (!braced || require_trigger_release || !chamber.has_value()) return std::nullopt;
        const vesper::Ammo fired = *chamber;
        chamber.reset();
        out_overcharged = lever_snap_overcharged;
        lever_snap_overcharged = false;
        lever_snap_window_s = 1.15f;
        return fired;
    }

    // Strict Trigger-held manual RifleLeverGesture while braced and chamber empty.
    bool sampleLever(float dt,
                     const hands::Pose& hand,
                     iron::Vec3 head,
                     bool trigger_held,
                     const std::optional<std::pair<iron::Vec3, iron::Vec3>>& brace,
                     iron::Quaternion orientation,
                     bool& out_lever_snap) {
        out_lever_snap = false;
        if (lever_snap_window_s > 0.f) {
            lever_snap_window_s = std::max(0.f, lever_snap_window_s - dt);
        }
        if (!trigger_held) {
            require_trigger_release = false;
        }
        const bool cycled = lever_gesture.sample(hand, head, dt, trigger_held, chamber.has_value(), brace, orientation);
        if (!cycled) return false;
        if (!magazine.empty()) {
            chamber = magazine.front();
            magazine.erase(magazine.begin());
            require_trigger_release = true; // Release gate before newly chambered round can fire
            if (lever_snap_window_s > 0.f) {
                lever_snap_overcharged = true;
                out_lever_snap = true;
            }
            return true;
        }
        return false;
    }
};

// ---------------------------------------------------------------------------
// 4. Phalanx Enemy, Projectile & Event Structs
// ---------------------------------------------------------------------------

struct Projectile {
    int id = 0;
    PhalanxSlot source_slot = PhalanxSlot::Lead;
    iron::Vec3 pos{};
    iron::Vec3 prev_pos{};
    iron::Vec3 vel{};
    float radius = 0.09f;
    vesper::Ammo ammo = vesper::Ammo::Cinder;
    bool marked_catchable = true;
    bool active = true;
    bool deflected_by_spin = false;
    bool caught_by_pistol = false;
};

struct PhalanxEnemy {
    PhalanxSlot slot = PhalanxSlot::Lead;
    std::string_view name{};
    std::string_view model_path{};
    iron::Vec3 pos{};
    float bearing_deg = 0.f; // -68 = Left, 0 = Lead, +68 = Right
    float radius_m = 0.42f;

    float hp = 140.f;
    float max_hp = 140.f;
    float guard = 100.f;
    float max_guard = 100.f;
    bool alive = true;
    bool staggered = false;
    float stagger_timer_s = 0.f;

    AttackKind active_attack = AttackKind::None;
    GuardRailType rail_type = GuardRailType::None;
    float telegraph_s = 0.f;
    float elapsed_s = 0.f;
    float impact_window_s = 0.14f;
    float attack_damage = 18.f;
    bool rail_locked = false;
    float last_rail_angle_deg = 90.f;
    bool parried = false;
    bool resolved = false;

    bool flanker_interrupt_open = false;
    float flanker_interrupt_timer_s = 0.f;

    void applyDamage(float hp_dmg, float guard_dmg, float stagger_bonus_s = 0.f) noexcept {
        if (!alive) return;
        if (guard_dmg > 0.f) {
            guard = std::max(0.f, guard - guard_dmg);
            if (guard <= 0.f) {
                staggered = true;
                stagger_timer_s = std::max(stagger_timer_s, 1.80f + stagger_bonus_s);
            }
        }
        if (hp_dmg > 0.f) {
            const float mult = staggered ? 1.35f : 1.0f;
            hp = std::max(0.f, hp - hp_dmg * mult);
            if (hp <= 0.f) {
                alive = false;
                active_attack = AttackKind::None;
                rail_type = GuardRailType::None;
                flanker_interrupt_open = false;
            }
        }
    }
};

struct PhalanxEvent {
    std::string_view tag{};
    float time_s = 0.f;
    PhalanxSlot slot = PhalanxSlot::Lead;
    int weapon_index = -1;
    float value = 0.f;
};

// ---------------------------------------------------------------------------
// 5. IronVanguardPhalanxSim
// ---------------------------------------------------------------------------

struct IronVanguardPhalanxSim {
    static constexpr float kRailLockMaxDeg        = 35.0f;
    static constexpr float kEngagementHalfConeDeg = 45.0f;
    static constexpr float kPivotTurnThresholdDeg = 28.0f;
    static constexpr float kPivotGuardDurationS   = 0.90f;
    static constexpr float kPivotParryWindowBonus = 0.045f;
    static constexpr float kInterruptSwapWindowS  = 1.35f;
    static constexpr float kEvadeIFramesS         = 0.24f;
    static constexpr float kBoltCatchRadiusM      = 0.28f;

    quest3::Quest3Rig q3{};
    PlayspaceLocomotion locomotion{};

    std::array<PhalanxEnemy, static_cast<size_t>(PhalanxSlot::Count)> enemies{};
    std::vector<Projectile> projectiles{};
    int next_projectile_id = 1;

    std::array<PistolCylinderState, 6> pistol_states{};
    std::array<LeverRifleState, 6> rifle_states{};
    vesper::vr::PolearmSpin polearm_spin{};

    float player_hp = 100.f;
    float player_max_hp = 100.f;
    float sim_time_s = 0.f;
    float hitstop_s = 0.f;
    float evade_iframes_s = 0.f;
    bool prev_dodge_active = false;
    bool prev_crouched = false;

    float head_yaw_rad = 0.f;
    float prev_head_yaw_rad = 0.f;
    float engaged_yaw_anchor_rad = 0.f;
    PhalanxSlot focused_slot = PhalanxSlot::Lead;
    float pivot_guard_timer_s = 0.f;
    int pivot_guard_count = 0;

    float interrupt_swap_timer_s = 0.f;
    PhalanxSlot last_parried_slot = PhalanxSlot::Lead;
    int interrupt_swap_counters = 0;

    // Telemetry & verification counters
    int rail_locks = 0;
    int rail_parries = 0;
    int sword_cuts = 0;
    int sword_thrusts = 0;
    int polearm_cleaves = 0;
    int polearm_guard_shatters = 0;
    int polearm_spin_deflects = 0;
    float polearm_sweep_hp_dealt = 0.f;
    float polearm_spin_hp_dealt = 0.f;
    float polearm_spin_guard_dealt = 0.f;
    int pistol_shots = 0;
    int pistol_bolt_catches = 0;
    int pistol_free_ripostes = 0;
    int rifle_shots = 0;
    int rifle_lever_snaps = 0;
    int rifle_volley_breaks = 0;
    int pincer_evades = 0;
    int score = 0;

    std::array<bool, kRosterCount> weapon_used{};
    std::vector<PhalanxEvent> events{};

    // Track per-hand attack cooldowns so a single sustained cut doesn't double-fire.
    std::array<bool, 2> cut_consumed{false, false};

    static float wrapAngleRad(float rad) noexcept {
        while (rad > iron::pi) rad -= 2.f * iron::pi;
        while (rad < -iron::pi) rad += 2.f * iron::pi;
        return rad;
    }

    static float degToRad(float deg) noexcept { return deg * (iron::pi / 180.f); }
    static float radToDeg(float rad) noexcept { return rad * (180.f / iron::pi); }

    bool reset(const PhysicalRoom& room,
               dungeon::Playspace stage,
               iron::Vec3 start_head = {0.f, 1.66f, 0.f},
               float clearance = 0.12f) {
        q3 = quest3::Quest3Rig{};
        locomotion = PlayspaceLocomotion{};
        const bool ok = locomotion.configure(room, stage, start_head, clearance);
        locomotion.setNeutralAnchor(start_head, 0.f);

        // Initialize all 6 pistols with exact Night Study capacities (4,5,6,8,10,12).
        for (size_t i = 0; i < 6; ++i) {
            pistol_states[i].configure(kRoster24[12 + i].capacity, vesper::Ammo::Plain);
        }
        // Initialize all 6 lever-action rifles with exact capacities (4..6).
        for (size_t i = 0; i < 6; ++i) {
            rifle_states[i].configure(kRoster24[18 + i].capacity, vesper::Ammo::Plain);
        }
        polearm_spin = {};

        // 3 coordinated Vanguard enemies across a 180-degree front arc.
        enemies[0] = PhalanxEnemy{
            PhalanxSlot::Lead, "Scythe Warden", "models/scythe_warden.md3",
            {0.00f, 0.0f, -2.05f}, 0.f, 0.44f, 150.f, 150.f, 100.f, 100.f, true, false, 0.f
        };
        enemies[1] = PhalanxEnemy{
            PhalanxSlot::LeftFlanker, "Ward Husk", "models/ward_husk.md3",
            {-1.85f, 0.0f, -0.82f}, -66.f, 0.40f, 120.f, 120.f, 85.f, 85.f, true, false, 0.f
        };
        enemies[2] = PhalanxEnemy{
            PhalanxSlot::RightFlanker, "Theatre Butcher", "models/theatre_butcher.md3",
            {1.85f, 0.0f, -0.82f}, 66.f, 0.44f, 140.f, 140.f, 95.f, 95.f, true, false, 0.f
        };

        projectiles.clear();
        next_projectile_id = 1;
        player_hp = player_max_hp;
        sim_time_s = 0.f;
        hitstop_s = 0.f;
        evade_iframes_s = 0.f;
        prev_dodge_active = false;
        prev_crouched = false;

        head_yaw_rad = 0.f;
        prev_head_yaw_rad = 0.f;
        engaged_yaw_anchor_rad = 0.f;
        focused_slot = PhalanxSlot::Lead;
        pivot_guard_timer_s = 0.f;
        pivot_guard_count = 0;

        interrupt_swap_timer_s = 0.f;
        last_parried_slot = PhalanxSlot::Lead;
        interrupt_swap_counters = 0;

        rail_locks = 0;
        rail_parries = 0;
        sword_cuts = 0;
        sword_thrusts = 0;
        polearm_cleaves = 0;
        polearm_guard_shatters = 0;
        polearm_spin_deflects = 0;
        polearm_sweep_hp_dealt = 0.f;
        polearm_spin_hp_dealt = 0.f;
        polearm_spin_guard_dealt = 0.f;
        pistol_shots = 0;
        pistol_bolt_catches = 0;
        pistol_free_ripostes = 0;
        rifle_shots = 0;
        rifle_lever_snaps = 0;
        rifle_volley_breaks = 0;
        pincer_evades = 0;
        score = 0;
        weapon_used.fill(false);
        events.clear();
        cut_consumed = {false, false};

        // Default loadout: Right = Sainted Sabre (Sword 3), Left = Baroness Glass (Pistol 12)
        equipWeapon(hands::Side::Right, 3);
        equipWeapon(hands::Side::Left, 12);
        return ok;
    }

    void recordEvent(std::string_view tag, PhalanxSlot slot, int weapon_idx, float value = 0.f) {
        events.push_back(PhalanxEvent{tag, sim_time_s, slot, weapon_idx, value});
    }

    void equipWeapon(hands::Side side, int weapon_index) noexcept {
        q3.equipWeapon(side, weapon_index);
        if (weapon_index >= 0 && weapon_index < static_cast<int>(kRosterCount)) {
            weapon_used[static_cast<size_t>(weapon_index)] = true;
        }
        cut_consumed[static_cast<size_t>(side)] = false;
    }

    void setHolsterWeapon(quest3::Q3HolsterSlot slot, int weapon_index) noexcept {
        q3.setHolsterWeapon(slot, weapon_index);
    }

    PistolCylinderState* pistolStateForWeapon(int weapon_idx) noexcept {
        if (weapon_idx < 12 || weapon_idx >= 18) return nullptr;
        return &pistol_states[static_cast<size_t>(weapon_idx - 12)];
    }
    const PistolCylinderState* pistolStateForWeapon(int weapon_idx) const noexcept {
        if (weapon_idx < 12 || weapon_idx >= 18) return nullptr;
        return &pistol_states[static_cast<size_t>(weapon_idx - 12)];
    }

    LeverRifleState* rifleStateForWeapon(int weapon_idx) noexcept {
        if (weapon_idx < 18 || weapon_idx >= 24) return nullptr;
        return &rifle_states[static_cast<size_t>(weapon_idx - 18)];
    }
    const LeverRifleState* rifleStateForWeapon(int weapon_idx) const noexcept {
        if (weapon_idx < 18 || weapon_idx >= 24) return nullptr;
        return &rifle_states[static_cast<size_t>(weapon_idx - 18)];
    }

    bool loadPistolRound(hands::Side side, std::optional<vesper::Ammo> override_ammo = std::nullopt) {
        const int widx = q3.hand(side).equipped_weapon;
        auto* ps = pistolStateForWeapon(widx);
        if (!ps) return false;
        const bool ok = ps->loadOne(override_ammo);
        if (ok) {
            q3.haptics.emitCylinderClick(side, 0.85f);
            recordEvent("pistol_load", focused_slot, widx, static_cast<float>(ps->loadedCount()));
        }
        return ok;
    }

    bool loadRifleRound(hands::Side side, std::optional<vesper::Ammo> override_ammo = std::nullopt) {
        const int widx = q3.hand(side).equipped_weapon;
        auto* rs = rifleStateForWeapon(widx);
        if (!rs) return false;
        const bool ok = rs->loadSidePort(override_ammo);
        if (ok) {
            q3.haptics.emitCylinderClick(side, 0.90f);
            recordEvent("rifle_load", focused_slot, widx, static_cast<float>(rs->totalRounds()));
        }
        return ok;
    }

    // --- Phalanx Encounter Scheduling ---

    void startGuardRailAttack(PhalanxSlot slot, GuardRailType rail,
                              float telegraph_s = 0.60f, float damage = 18.f) {
        auto& e = enemies[static_cast<size_t>(slot)];
        if (!e.alive) return;
        e.active_attack = AttackKind::GuardRailStrike;
        e.rail_type = rail;
        e.telegraph_s = std::max(0.25f, telegraph_s);
        e.elapsed_s = 0.f;
        e.impact_window_s = 0.14f;
        e.attack_damage = damage;
        e.rail_locked = false;
        e.last_rail_angle_deg = 90.f;
        e.parried = false;
        e.resolved = false;
        recordEvent("rail_telegraph", slot, -1, static_cast<float>(rail));
    }

    void openFlankerInterrupt(PhalanxSlot slot, float duration_s = 1.25f) {
        auto& e = enemies[static_cast<size_t>(slot)];
        if (!e.alive) return;
        e.flanker_interrupt_open = true;
        e.flanker_interrupt_timer_s = std::max(0.20f, duration_s);
        if (e.active_attack == AttackKind::None) {
            e.active_attack = AttackKind::FlankerInterrupt;
        }
        recordEvent("flanker_interrupt_open", slot, -1, duration_s);
    }

    void startPincerTackle(PhalanxSlot slot, float telegraph_s = 0.55f, float damage = 24.f) {
        auto& e = enemies[static_cast<size_t>(slot)];
        if (!e.alive) return;
        e.active_attack = AttackKind::PincerTackle;
        e.rail_type = GuardRailType::None;
        e.telegraph_s = std::max(0.25f, telegraph_s);
        e.elapsed_s = 0.f;
        e.impact_window_s = 0.16f;
        e.attack_damage = damage;
        e.rail_locked = false;
        e.parried = false;
        e.resolved = false;
        locomotion.setNeutralAnchor(locomotion.head_stage_pos, head_yaw_rad);
        recordEvent("pincer_telegraph", slot, -1, telegraph_s);
    }

    int spawnVolleyBolt(PhalanxSlot slot,
                        iron::Vec3 target_pos,
                        float speed_mps = 4.5f,
                        vesper::Ammo ammo = vesper::Ammo::Cinder,
                        bool catchable = true) {
        const auto& e = enemies[static_cast<size_t>(slot)];
        const iron::Vec3 origin{e.pos.x, 1.35f, e.pos.z};
        const iron::Vec3 dir = iron::unit(target_pos - origin, {0, 0, 1});
        Projectile p{};
        p.id = next_projectile_id++;
        p.source_slot = slot;
        p.pos = origin;
        p.prev_pos = origin;
        p.vel = dir * speed_mps;
        p.radius = 0.09f;
        p.ammo = ammo;
        p.marked_catchable = catchable;
        p.active = true;
        projectiles.push_back(p);
        recordEvent("volley_bolt_spawn", slot, -1, speed_mps);
        return p.id;
    }

    // --- Spatial Geometry & Directional Guard-Rail Math ---

    iron::Vec3 enemyDirectionXZ(const PhalanxEnemy& e) const noexcept {
        const iron::Vec3 head_p = locomotion.headWorldPos();
        const iron::Vec3 d{e.pos.x - head_p.x, 0.f, e.pos.z - head_p.z};
        return iron::unit(d, {0, 0, -1});
    }

    float enemyYawRad(const PhalanxEnemy& e) const noexcept {
        const iron::Vec3 dir = enemyDirectionXZ(e);
        return std::atan2(-dir.x, -dir.z);
    }

    bool isEnemyInEngagementCone(PhalanxSlot slot, float half_cone_deg = kEngagementHalfConeDeg) const noexcept {
        const auto& e = enemies[static_cast<size_t>(slot)];
        if (!e.alive) return false;
        const float delta = std::abs(wrapAngleRad(enemyYawRad(e) - head_yaw_rad));
        return radToDeg(delta) <= half_cone_deg;
    }

    // Returns the required 3D guard blade/shaft axis in world space for the enemy's rail.
    iron::Vec3 railGuardAxisWorld(const PhalanxEnemy& e) const noexcept {
        const iron::Vec3 to_enemy = enemyDirectionXZ(e);
        const iron::Vec3 up{0.f, 1.f, 0.f};
        const iron::Vec3 right = iron::unit(iron::cross(to_enemy, up), {1.f, 0.f, 0.f});
        switch (e.rail_type) {
            case GuardRailType::Vertical:            return right;
            case GuardRailType::Horizontal:          return up;
            case GuardRailType::DiagonalRightToLeft: return iron::unit(right - up, right);
            case GuardRailType::DiagonalLeftToRight: return iron::unit(right + up, right);
            case GuardRailType::None:                break;
        }
        return up;
    }

    // Measures best blade/shaft alignment (in degrees, 0..90) against an enemy's active guard rail.
    float computeRailAlignmentDeg(const PhalanxEnemy& e, hands::Side& out_hand) const noexcept {
        out_hand = q3.rig.primary_hand;
        if (e.rail_type == GuardRailType::None) return 90.f;
        const iron::Vec3 required = railGuardAxisWorld(e);
        float best_deg = 90.f;

        // 1. Check braced 2H Polearm shaft
        const int prim_w = q3.primary().equipped_weapon;
        if (prim_w >= 0 && kRoster24[static_cast<size_t>(prim_w)].weapon_class == WeaponClass::Polearm &&
            q3.twoHandedBraced() && q3.primary().tracked && q3.support().tracked) {
            const iron::Vec3 shaft = iron::unit(q3.rig.shaft_vector, {0, 1, 0});
            const float cos_a = std::clamp(std::abs(iron::dot(shaft, required)), 0.f, 1.f);
            const float deg = radToDeg(std::acos(cos_a));
            if (deg < best_deg) {
                best_deg = deg;
                out_hand = q3.rig.primary_hand;
            }
        }

        // 2. Check either hand wielding a 1H Sword
        for (hands::Side side : {hands::Side::Left, hands::Side::Right}) {
            const auto& h = q3.hand(side);
            if (!h.tracked || h.equipped_weapon < 0) continue;
            const auto& spec = kRoster24[static_cast<size_t>(h.equipped_weapon)];
            if (spec.weapon_class != WeaponClass::Sword) continue;
            const iron::Vec3 blade = h.forwardAxis();
            const float cos_a = std::clamp(std::abs(iron::dot(blade, required)), 0.f, 1.f);
            const float deg = radToDeg(std::acos(cos_a));
            if (deg < best_deg) {
                best_deg = deg;
                out_hand = side;
            }
        }
        return best_deg;
    }

    size_t weaponsUsedCount() const noexcept {
        size_t n = 0;
        for (bool u : weapon_used) {
            if (u) ++n;
        }
        return n;
    }

    bool pivotGuardActive() const noexcept { return pivot_guard_timer_s > 0.f; }
    bool interruptSwapActive() const noexcept { return interrupt_swap_timer_s > 0.f; }

    // --- Main Simulation Step ---

    void stepWithStagePose(float dt,
                           const hands::Pose& next_stage_pose,
                           const hands::Pose& raw_head_stage,
                           const quest3::TouchPlusInput& left_in,
                           const quest3::TouchPlusInput& right_in) {
        const hands::Pose stage_delta = locomotion.setStagePose(next_stage_pose);
        stepInternal(dt, raw_head_stage, left_in, right_in, stage_delta);
    }

    void step(float dt,
              const hands::Pose& raw_head_stage,
              const quest3::TouchPlusInput& left_in,
              const quest3::TouchPlusInput& right_in) {
        stepInternal(dt, raw_head_stage, left_in, right_in, {});
    }

private:
    void stepInternal(float dt,
                      const hands::Pose& raw_head_stage,
                      const quest3::TouchPlusInput& left_in,
                      const quest3::TouchPlusInput& right_in,
                      const hands::Pose& stage_delta) {
        if (dt <= 0.f) return;
        sim_time_s += dt;

        // 1. Update real room-scale playspace locomotion (zero stick movement).
        locomotion.update(dt, raw_head_stage.p);
        const hands::Pose clamped_head_stage{locomotion.head_stage_pos, raw_head_stage.q};
        const hands::Pose world_head = locomotion.mapToWorld(clamped_head_stage);

        quest3::TouchPlusInput world_left = left_in;
        quest3::TouchPlusInput world_right = right_in;
        world_left.pose = locomotion.mapToWorld(left_in.pose);
        world_right.pose = locomotion.mapToWorld(right_in.pose);

        q3.update(dt, world_head, world_left, world_right, stage_delta);

        // 2. Timers & physical evasion i-frames.
        if (hitstop_s > 0.f) hitstop_s = std::max(0.f, hitstop_s - dt);
        if (pivot_guard_timer_s > 0.f) pivot_guard_timer_s = std::max(0.f, pivot_guard_timer_s - dt);
        if (interrupt_swap_timer_s > 0.f) interrupt_swap_timer_s = std::max(0.f, interrupt_swap_timer_s - dt);
        if (evade_iframes_s > 0.f) evade_iframes_s = std::max(0.f, evade_iframes_s - dt);

        if ((locomotion.dodge_lean_active && !prev_dodge_active) ||
            (locomotion.crouched && !prev_crouched)) {
            evade_iframes_s = kEvadeIFramesS;
        }
        prev_dodge_active = locomotion.dodge_lean_active;
        prev_crouched = locomotion.crouched;

        // 3. Physical HMD Yaw Turning -> Active Engagement Cone & +PIVOT GUARD.
        prev_head_yaw_rad = head_yaw_rad;
        head_yaw_rad = q3.rig.headYaw();
        updateEngagementConeAndPivotGuard();

        // 4. Touch Plus buttons: A/X ammo cycle, B/Y cylinder latch or holster swap.
        processTouchPlusButtons();

        // 5. Update 2H PolearmSpin (strict 3-mode separation).
        processPolearmActions(dt);

        // 6. Update 1H Sword deliberate cuts & axial thrusts.
        processSwordActions();

        // 7. Update 1H Pistol firing & bolt-catch interception.
        processPistolActions();

        // 8. Update 2H Lever-Action Rifle foregrip-braced lever cycling & volley-break firing.
        processRifleActions(dt);

        // 9. Update incoming Volley Bolts (polearm pinwheel spin / pistol bolt catch / player hit).
        updateProjectiles(dt);

        // 10. Advance 3-enemy phalanx guard-rail attacks, flanker interrupts & pincer tackles.
        updateEnemies(dt);
    }

    void updateEngagementConeAndPivotGuard() {
        PhalanxSlot best_slot = focused_slot;
        float best_delta_deg = 180.f;
        for (size_t i = 0; i < enemies.size(); ++i) {
            if (!enemies[i].alive) continue;
            const float delta_deg = radToDeg(std::abs(wrapAngleRad(enemyYawRad(enemies[i]) - head_yaw_rad)));
            if (delta_deg <= kEngagementHalfConeDeg && delta_deg < best_delta_deg) {
                best_delta_deg = delta_deg;
                best_slot = static_cast<PhalanxSlot>(i);
            }
        }
        const float turn_from_anchor_deg = radToDeg(std::abs(wrapAngleRad(head_yaw_rad - engaged_yaw_anchor_rad)));
        if (best_slot != focused_slot && turn_from_anchor_deg >= kPivotTurnThresholdDeg) {
            focused_slot = best_slot;
            engaged_yaw_anchor_rad = head_yaw_rad;
            pivot_guard_timer_s = kPivotGuardDurationS;
            pivot_guard_count += 1;
            score += 150;
            q3.haptics.emitBoth(0.35f, 0.030f, 190.f, "pivot_guard");
            recordEvent("pivot_guard", focused_slot, -1, turn_from_anchor_deg);
        }
    }

    void processTouchPlusButtons() {
        for (hands::Side side : {hands::Side::Left, hands::Side::Right}) {
            const auto& h = q3.hand(side);
            const int widx = h.equipped_weapon;
            const bool has_weapon = (widx >= 0 && widx < static_cast<int>(kRosterCount));

            // A / X -> cycle vesper::Ammo on Pistol or Rifle
            if (q3.primaryPressedEdge(side) && has_weapon) {
                const auto cls = kRoster24[static_cast<size_t>(widx)].weapon_class;
                if (cls == WeaponClass::Pistol) {
                    if (auto* ps = pistolStateForWeapon(widx)) {
                        const auto a = ps->cycleAmmo();
                        q3.haptics.emitCylinderClick(side, 0.75f);
                        recordEvent("ammo_cycle", focused_slot, widx, static_cast<float>(a));
                    }
                } else if (cls == WeaponClass::Rifle) {
                    if (auto* rs = rifleStateForWeapon(widx)) {
                        const auto a = rs->cycleAmmo();
                        q3.haptics.emitCylinderClick(side, 0.75f);
                        recordEvent("ammo_cycle", focused_slot, widx, static_cast<float>(a));
                    }
                }
            }

            // B / Y -> Pistol cylinder latch toggle (round-preserving) OR Quest 3 holster swap
            if (q3.secondaryPressedEdge(side)) {
                if (has_weapon && kRoster24[static_cast<size_t>(widx)].weapon_class == WeaponClass::Pistol) {
                    if (auto* ps = pistolStateForWeapon(widx)) {
                        const bool opened = ps->toggleLatch();
                        q3.haptics.emitCylinderClick(side, 1.0f);
                        recordEvent(opened ? "cylinder_open" : "cylinder_close",
                                    focused_slot, widx, static_cast<float>(ps->loadedCount()));
                    }
                } else if (q3.nearestHolster(side, 0.16f).has_value()) {
                    if (q3.tryHolsterSwap(side, 0.16f)) {
                        const int now_w = q3.hand(side).equipped_weapon;
                        if (now_w >= 0 && now_w < static_cast<int>(kRosterCount)) {
                            weapon_used[static_cast<size_t>(now_w)] = true;
                        }
                        recordEvent("holster_swap", focused_slot, now_w, 1.f);
                    }
                }
            }

            // Physical Grip-press directly on a Quest 3 tracked holster slot draws/swaps weapons.
            if (sim_time_s > 0.02f && q3.gripPressedEdge(side) && q3.nearestHolster(side, 0.14f).has_value()) {
                if (q3.tryHolsterSwap(side, 0.14f)) {
                    const int now_w = q3.hand(side).equipped_weapon;
                    if (now_w >= 0 && now_w < static_cast<int>(kRosterCount)) {
                        weapon_used[static_cast<size_t>(now_w)] = true;
                    }
                    recordEvent("holster_swap", focused_slot, now_w, 1.f);
                }
            }
        }
    }

    void processPolearmActions(float dt) {
        const auto& prim = q3.primary();
        const int widx = prim.equipped_weapon;
        if (widx < 0 || kRoster24[static_cast<size_t>(widx)].weapon_class != WeaponClass::Polearm) {
            polearm_spin = {};
            return;
        }
        // Strict 2H brace requirement: unbraced polearm cannot cleave, sweep, or spin-shield.
        if (!q3.twoHandedBraced() || !prim.tracked || !q3.support().tracked) {
            polearm_spin = {};
            return;
        }

        const auto& spec = kRoster24[static_cast<size_t>(widx)];
        const auto& stats = phalanxWeaponStats(static_cast<size_t>(widx));

        // Step native PolearmSpin with trackingRotation = stage pose rotation so stage motion cannot wind a spin.
        const bool sweep_triggered = polearm_spin.step(
            dt,
            prim.pose.p,
            q3.support().pose.p,
            q3.rig.head,
            head_yaw_rad,
            spec.length_m,
            locomotion.stage_pose.q);

        // Mode 2: Broad horizontal / overhead sweep -> STRICTLY 0.0 HP damage, multi-enemy guard shatter!
        if (sweep_triggered) {
            const bool counter_boost = interruptSwapActive();
            const float radius = stats.guard_shatter_radius_m * (counter_boost ? 1.25f : 1.0f);
            const float guard_mult = counter_boost ? 2.20f : 1.55f;
            const float stagger_bonus = (spec.per_weapon_trait == WeaponTrait::CrookSnare) ? 1.0f : 0.f;
            int hit_count = 0;
            const iron::Vec3 head_p = locomotion.headWorldPos();

            for (auto& e : enemies) {
                if (!e.alive) continue;
                const float dist = iron::length(iron::Vec3{e.pos.x - head_p.x, 0.f, e.pos.z - head_p.z});
                if (dist <= radius + e.radius_m) {
                    // STRICT 0.0 HP damage on guard-shatter sweep!
                    const float hp_before = e.hp;
                    e.applyDamage(0.0f, spec.guard_pressure * guard_mult, stagger_bonus);
                    polearm_sweep_hp_dealt += (hp_before - e.hp);
                    e.flanker_interrupt_open = false;
                    hit_count += 1;
                }
            }
            if (hit_count > 0) {
                polearm_guard_shatters += 1;
                hitstop_s = std::max(hitstop_s, 0.060f);
                q3.haptics.emitBoth(0.90f, 0.075f, 150.f, "guard_shatter");
                score += (counter_boost ? 320 : 200) * hit_count;
                if (counter_boost) {
                    interrupt_swap_counters += 1;
                    interrupt_swap_timer_s = 0.f;
                    recordEvent("phalanx_shatter_counter", focused_slot, widx, static_cast<float>(hit_count));
                } else {
                    recordEvent("polearm_guard_shatter", focused_slot, widx, static_cast<float>(hit_count));
                }
            }
            return;
        }

        // Mode 3: Front pinwheel spin -> Projectile-only shield (0.0 HP, 0.0 guard to enemies).
        if (polearm_spin.shield) {
            return;
        }

        // Mode 1: Long fluid cleave (strictly outside PolearmSpin winding/shield).
        const size_t p_idx = static_cast<size_t>(q3.rig.primary_hand);
        if (!prim.cut_qualified) {
            cut_consumed[p_idx] = false;
            return;
        }
        if (polearm_spin.winding || cut_consumed[p_idx]) return;

        int hits = applyPhalanxMeleeHit(widx, prim.pose.p, spec.base_damage, spec.guard_pressure,
                                        stats.cleave_arc_deg, stats.max_multi_targets, spec.length_m + 1.15f);
        if (hits > 0) {
            cut_consumed[p_idx] = true;
            polearm_cleaves += 1;
            score += 140 * hits;
            q3.haptics.emitBoth(0.65f, 0.045f, 170.f, "polearm_cleave");
            recordEvent("polearm_cleave", focused_slot, widx, static_cast<float>(hits));
        }
    }

    void processSwordActions() {
        for (hands::Side side : {hands::Side::Left, hands::Side::Right}) {
            const auto& h = q3.hand(side);
            const size_t s_idx = static_cast<size_t>(side);
            if (!h.tracked || h.equipped_weapon < 0) continue;
            const int widx = h.equipped_weapon;
            const auto& spec = kRoster24[static_cast<size_t>(widx)];
            if (spec.weapon_class != WeaponClass::Sword) continue;
            const auto& stats = phalanxWeaponStats(static_cast<size_t>(widx));

            // Deliberate axial thrust
            if (h.thrust_qualified) {
                const float thrust_mult = (spec.per_weapon_trait == WeaponTrait::NeedleThrust) ? 1.35f : 1.15f;
                int hits = applyPhalanxMeleeHit(widx, h.pose.p, spec.base_damage * thrust_mult,
                                                spec.guard_pressure * 1.10f, 34.f, 1, spec.length_m + 1.70f);
                if (hits > 0) {
                    sword_thrusts += 1;
                    score += 130;
                    q3.haptics.emit(side, 0.70f, 0.045f, 200.f, "sword_thrust");
                    recordEvent("sword_thrust", focused_slot, widx, spec.base_damage * thrust_mult);
                }
            }

            // Deliberate cut
            if (!h.cut_qualified) {
                cut_consumed[s_idx] = false;
                continue;
            }
            if (cut_consumed[s_idx]) continue;

            const float guard_mult = (spec.per_weapon_trait == WeaponTrait::CrescentHook) ? 1.40f : 1.0f;
            int hits = applyPhalanxMeleeHit(widx, h.pose.p, spec.base_damage,
                                            spec.guard_pressure * guard_mult,
                                            stats.cleave_arc_deg, stats.max_multi_targets, spec.length_m + 1.65f);
            if (hits > 0) {
                cut_consumed[s_idx] = true;
                sword_cuts += 1;
                score += 110 * hits;
                q3.haptics.emit(side, 0.60f, 0.040f, 185.f, "sword_cut");
                recordEvent("sword_cut", focused_slot, widx, static_cast<float>(hits));
            }
        }
    }

    void processPistolActions() {
        for (hands::Side side : {hands::Side::Left, hands::Side::Right}) {
            const auto& h = q3.hand(side);
            if (!h.tracked || h.equipped_weapon < 0) continue;
            const int widx = h.equipped_weapon;
            const auto& spec = kRoster24[static_cast<size_t>(widx)];
            if (spec.weapon_class != WeaponClass::Pistol) continue;
            auto* ps = pistolStateForWeapon(widx);
            if (!ps) continue;

            if (!q3.triggerPressedEdge(side)) continue;

            bool used_free_riposte = false;
            const auto fired = ps->fire(used_free_riposte);
            if (!fired.has_value()) {
                q3.haptics.emitCylinderClick(side, 0.35f);
                continue;
            }

            pistol_shots += 1;
            if (used_free_riposte) {
                pistol_free_ripostes += 1;
            }
            const auto& stats = phalanxWeaponStats(static_cast<size_t>(widx));
            const auto target_opt = findRangedTarget(h.pose.p, h.forwardAxis(), stats.cleave_arc_deg);
            q3.haptics.emit(side, used_free_riposte ? 0.90f : 0.65f, 0.045f, 220.f,
                            used_free_riposte ? "pistol_free_riposte" : "pistol_shot");

            if (target_opt.has_value()) {
                auto& target = enemies[static_cast<size_t>(*target_opt)];
                float dmg = spec.base_damage;
                float g_dmg = spec.guard_pressure * stats.volley_break_power;
                bool interrupt_swap_hit = false;

                if (interruptSwapActive()) {
                    dmg *= 1.85f;
                    g_dmg *= 1.60f;
                    interrupt_swap_hit = true;
                }
                if (used_free_riposte) {
                    dmg *= 1.50f;
                    g_dmg *= 1.50f;
                }
                if (target.flanker_interrupt_open) {
                    dmg *= 1.35f;
                    g_dmg *= 1.75f;
                    target.flanker_interrupt_open = false;
                    if (target.active_attack == AttackKind::FlankerInterrupt) {
                        target.active_attack = AttackKind::None;
                    }
                    score += 180;
                    recordEvent("flanker_interrupted", target.slot, widx, dmg);
                }

                target.applyDamage(dmg, g_dmg);
                if (interrupt_swap_hit) {
                    interrupt_swap_counters += 1;
                    interrupt_swap_timer_s = 0.f;
                    score += 260;
                    recordEvent("interrupt_swap_pistol", target.slot, widx, dmg);
                } else {
                    recordEvent(used_free_riposte ? "pistol_free_riposte" : "pistol_hit", target.slot, widx, dmg);
                }
            }
        }
    }

    void processRifleActions(float dt) {
        const auto& prim = q3.primary();
        const int widx = prim.equipped_weapon;
        if (widx < 0 || kRoster24[static_cast<size_t>(widx)].weapon_class != WeaponClass::Rifle) return;
        auto* rs = rifleStateForWeapon(widx);
        if (!rs) return;

        const bool braced = q3.twoHandedBraced() && prim.tracked && q3.support().tracked;
        const bool trigger_held = q3.touchState(q3.rig.primary_hand).triggerHeld();
        const bool trigger_edge = q3.triggerPressedEdge(q3.rig.primary_hand);

        // 1. Strict Trigger-held manual lever cycle via native RifleLeverGesture.
        bool lever_snap = false;
        const bool cycled = rs->sampleLever(
            dt,
            prim.pose,
            q3.rig.head.p,
            trigger_held,
            q3.bracePair(),
            prim.pose.q,
            lever_snap);
        if (cycled) {
            if (lever_snap) {
                rifle_lever_snaps += 1;
                score += 120;
            }
            q3.haptics.emitLeverSnap(q3.rig.primary_hand, lever_snap ? 1.0f : 0.70f);
            recordEvent(lever_snap ? "rifle_lever_snap" : "rifle_lever_cycle", focused_slot, widx, 1.f);
        }

        // 2. Firing requires foregrip brace + chambered round + trigger release gate satisfied.
        if (!rs->canFire(braced, trigger_edge)) return;

        bool overcharged = false;
        const auto fired = rs->fire(braced, overcharged);
        if (!fired.has_value()) return;

        rifle_shots += 1;
        const auto& spec = kRoster24[static_cast<size_t>(widx)];
        const auto& stats = phalanxWeaponStats(static_cast<size_t>(widx));
        const iron::Vec3 aim_dir = iron::unit(q3.rig.shaft_vector, prim.forwardAxis());

        q3.haptics.emitBoth(overcharged ? 0.95f : 0.75f, 0.060f, 160.f, "rifle_volley_break");

        // Volley-breaker hits up to max_multi_targets inside the weapon's cone.
        int hit_count = 0;
        for (auto& e : enemies) {
            if (!e.alive || hit_count >= static_cast<int>(stats.max_multi_targets)) continue;
            const iron::Vec3 to_e = iron::unit(iron::Vec3{e.pos.x - prim.pose.p.x, 0.f, e.pos.z - prim.pose.p.z}, {0, 0, -1});
            const iron::Vec3 aim_xz = iron::unit(iron::Vec3{aim_dir.x, 0.f, aim_dir.z}, {0, 0, -1});
            const float angle_deg = radToDeg(std::acos(std::clamp(iron::dot(to_e, aim_xz), -1.f, 1.f)));
            if (angle_deg <= stats.cleave_arc_deg * 0.65f) {
                const float mult = overcharged ? 1.25f : 1.0f;
                const float hp_dmg = spec.base_damage * mult;
                const float guard_dmg = spec.guard_pressure * stats.volley_break_power * mult;
                e.applyDamage(hp_dmg, guard_dmg, 0.5f);
                if (e.active_attack == AttackKind::GuardRailStrike || e.flanker_interrupt_open) {
                    e.active_attack = AttackKind::None;
                    e.rail_type = GuardRailType::None;
                    e.flanker_interrupt_open = false;
                    rifle_volley_breaks += 1;
                    score += 220;
                }
                hit_count += 1;
            }
        }
        if (hit_count > 0) {
            recordEvent("rifle_volley_break", focused_slot, widx, static_cast<float>(hit_count));
        }
    }

    int applyPhalanxMeleeHit(int widx,
                             iron::Vec3 hand_pos,
                             float hp_dmg,
                             float guard_dmg,
                             float cleave_arc_deg,
                             uint8_t max_targets,
                             float max_range_m) {
        const iron::Vec3 head_p = locomotion.headWorldPos();
        const iron::Vec3 facing = iron::rotate(iron::angles(head_yaw_rad), {0, 0, -1});
        int hits = 0;
        for (auto& e : enemies) {
            if (!e.alive || hits >= static_cast<int>(max_targets)) continue;
            const iron::Vec3 delta_xz{e.pos.x - head_p.x, 0.f, e.pos.z - head_p.z};
            const float dist = iron::length(delta_xz);
            const float hand_dist = iron::length(iron::Vec3{e.pos.x - hand_pos.x, 0.f, e.pos.z - hand_pos.z});
            if (std::min(dist, hand_dist) > max_range_m + e.radius_m) continue;
            const iron::Vec3 dir = iron::unit(delta_xz, facing);
            const float angle_deg = radToDeg(std::acos(std::clamp(iron::dot(dir, facing), -1.f, 1.f)));
            if (angle_deg <= cleave_arc_deg * 0.5f + 12.f) {
                e.applyDamage(hp_dmg, guard_dmg);
                hits += 1;
            }
        }
        (void)widx;
        return hits;
    }

    std::optional<PhalanxSlot> findRangedTarget(iron::Vec3 origin, iron::Vec3 aim_dir, float cone_deg) const noexcept {
        const iron::Vec3 aim_xz = iron::unit(iron::Vec3{aim_dir.x, 0.f, aim_dir.z}, {0, 0, -1});
        float best_angle = cone_deg;
        std::optional<PhalanxSlot> best;
        for (size_t i = 0; i < enemies.size(); ++i) {
            const auto& e = enemies[i];
            if (!e.alive) continue;
            const iron::Vec3 to_e = iron::unit(iron::Vec3{e.pos.x - origin.x, 0.f, e.pos.z - origin.z}, {0, 0, -1});
            const float deg = radToDeg(std::acos(std::clamp(iron::dot(to_e, aim_xz), -1.f, 1.f)));
            if (deg <= best_angle) {
                best_angle = deg;
                best = static_cast<PhalanxSlot>(i);
            }
        }
        return best;
    }

    void updateProjectiles(float dt) {
        const iron::Vec3 head_p = locomotion.headWorldPos();
        for (auto& p : projectiles) {
            if (!p.active) continue;
            p.prev_pos = p.pos;
            p.pos = p.pos + p.vel * dt;

            // 1. Check 2H Polearm front pinwheel spin (Mode 3: Projectile-ONLY, 0 HP / 0 guard to enemies).
            if (polearm_spin.shield) {
                const int prim_w = q3.primary().equipped_weapon;
                const float bonus_r = (prim_w >= 0 && kRoster24[static_cast<size_t>(prim_w)].per_weapon_trait == WeaponTrait::TwinBladeSpin)
                                          ? 0.22f
                                          : 0.f;
                const float dist_to_center = iron::length(p.pos - polearm_spin.center);
                if (polearm_spin.intercept(p.prev_pos, p.pos, p.radius + bonus_r).has_value() ||
                    dist_to_center <= polearm_spin.shieldRadius + p.radius + bonus_r) {
                    p.active = false;
                    p.deflected_by_spin = true;
                    polearm_spin_deflects += 1;
                    score += 175;
                    q3.haptics.emitBoth(0.65f, 0.045f, 230.f, "spin_deflect");
                    recordEvent("polearm_spin_deflect", p.source_slot, prim_w, 1.f);
                    continue;
                }
            }

            // 2. Check Pistol physical bolt catch -> free Riposte.
            if (p.marked_catchable) {
                bool caught = false;
                for (hands::Side side : {hands::Side::Left, hands::Side::Right}) {
                    const auto& h = q3.hand(side);
                    if (!h.tracked || h.equipped_weapon < 0) continue;
                    const int widx = h.equipped_weapon;
                    if (kRoster24[static_cast<size_t>(widx)].weapon_class != WeaponClass::Pistol) continue;
                    const float extra = (kRoster24[static_cast<size_t>(widx)].per_weapon_trait == WeaponTrait::BalancedSix)
                                            ? 0.12f
                                            : 0.f;
                    if (iron::length(p.pos - h.pose.p) <= kBoltCatchRadiusM + extra) {
                        if (auto* ps = pistolStateForWeapon(widx)) {
                            ps->catchBolt(p.ammo);
                            p.active = false;
                            p.caught_by_pistol = true;
                            pistol_bolt_catches += 1;
                            score += 200;
                            q3.haptics.emit(side, 0.80f, 0.055f, 250.f, "bolt_catch");
                            recordEvent("pistol_bolt_catch", p.source_slot, widx, 1.f);
                            caught = true;
                            break;
                        }
                    }
                }
                if (caught) continue;
            }

            // 3. Check player impact (evadable via physical sidestep/crouch i-frames).
            if (iron::length(p.pos - head_p) <= 0.24f) {
                p.active = false;
                if (evade_iframes_s > 0.f) {
                    score += 100;
                    recordEvent("bolt_evade", p.source_slot, -1, 0.f);
                } else {
                    player_hp = std::max(0.f, player_hp - 12.f);
                    recordEvent("bolt_hit_player", p.source_slot, -1, 12.f);
                }
            } else if (iron::length(p.pos - head_p) > 8.0f) {
                p.active = false;
            }
        }
    }

    void updateEnemies(float dt) {
        for (auto& e : enemies) {
            if (!e.alive) continue;

            if (e.staggered) {
                e.stagger_timer_s -= dt;
                if (e.stagger_timer_s <= 0.f) {
                    e.staggered = false;
                    e.stagger_timer_s = 0.f;
                    e.guard = e.max_guard;
                }
            }

            if (e.flanker_interrupt_open) {
                e.flanker_interrupt_timer_s -= dt;
                if (e.flanker_interrupt_timer_s <= 0.f) {
                    e.flanker_interrupt_open = false;
                    e.flanker_interrupt_timer_s = 0.f;
                    if (e.active_attack == AttackKind::FlankerInterrupt) {
                        e.active_attack = AttackKind::None;
                    }
                }
            }

            if (e.active_attack == AttackKind::GuardRailStrike && !e.resolved) {
                e.elapsed_s += dt;
                hands::Side align_hand = q3.rig.primary_hand;
                const float angle_deg = computeRailAlignmentDeg(e, align_hand);
                e.last_rail_angle_deg = angle_deg;

                const bool aligned_now = (angle_deg <= kRailLockMaxDeg);
                if (aligned_now && !e.rail_locked) {
                    e.rail_locked = true;
                    rail_locks += 1;
                    q3.haptics.emitRailLock(align_hand);
                    recordEvent("rail_lock", e.slot, q3.hand(align_hand).equipped_weapon, angle_deg);
                } else if (!aligned_now) {
                    e.rail_locked = false;
                }

                const float weapon_parry_bonus =
                    (q3.hand(align_hand).equipped_weapon >= 0)
                        ? kRoster24[static_cast<size_t>(q3.hand(align_hand).equipped_weapon)].parry_window_s
                        : 0.10f;
                const float total_window = e.impact_window_s + weapon_parry_bonus +
                                           (pivotGuardActive() ? kPivotParryWindowBonus : 0.f);
                const float time_to_impact = e.telegraph_s - e.elapsed_s;

                if (time_to_impact <= total_window * 0.5f && e.rail_locked) {
                    // Clean Directional Guard-Rail Parry!
                    e.parried = true;
                    e.resolved = true;
                    e.active_attack = AttackKind::None;
                    e.rail_type = GuardRailType::None;
                    rail_parries += 1;
                    hitstop_s = std::max(hitstop_s, 0.065f);

                    const int widx = q3.hand(align_hand).equipped_weapon;
                    const float parry_bonus =
                        (widx >= 0) ? phalanxWeaponStats(static_cast<size_t>(widx)).rail_parry_bonus : 1.0f;
                    const float pivot_mult = pivotGuardActive() ? 1.35f : 1.0f;
                    e.applyDamage(0.f, 45.f * parry_bonus * pivot_mult, 0.4f);

                    // Open Interrupt-Swap Counter window!
                    interrupt_swap_timer_s = kInterruptSwapWindowS;
                    last_parried_slot = e.slot;

                    if (widx >= 0 && isTwoHanded(kRoster24[static_cast<size_t>(widx)].weapon_class)) {
                        q3.haptics.emitParryClang(hands::Side::Left);
                        q3.haptics.emitParryClang(hands::Side::Right);
                    } else {
                        q3.haptics.emitParryClang(align_hand);
                    }
                    score += pivotGuardActive() ? 325 : 225;
                    recordEvent("parry_clang", e.slot, widx, angle_deg);
                } else if (e.elapsed_s >= e.telegraph_s) {
                    // Impact without rail lock -> check physical evade or deal damage.
                    e.resolved = true;
                    e.active_attack = AttackKind::None;
                    e.rail_type = GuardRailType::None;
                    if (evade_iframes_s > 0.f) {
                        score += 120;
                        recordEvent("rail_evade", e.slot, -1, 0.f);
                    } else {
                        player_hp = std::max(0.f, player_hp - e.attack_damage);
                        recordEvent("player_hit", e.slot, -1, e.attack_damage);
                    }
                }
            } else if (e.active_attack == AttackKind::PincerTackle && !e.resolved) {
                e.elapsed_s += dt;
                if (e.elapsed_s >= e.telegraph_s) {
                    e.resolved = true;
                    e.active_attack = AttackKind::None;
                    if (locomotion.dodge_lean_active || locomotion.crouched || evade_iframes_s > 0.f) {
                        pincer_evades += 1;
                        score += 210;
                        q3.haptics.emitBoth(0.45f, 0.035f, 175.f, "pincer_evade");
                        recordEvent("pincer_evade", e.slot, -1, locomotion.lateral_displacement_m);
                    } else {
                        player_hp = std::max(0.f, player_hp - e.attack_damage);
                        recordEvent("pincer_hit_player", e.slot, -1, e.attack_damage);
                    }
                }
            }
        }
    }
};

} // namespace vesper::vr::combat_iter::iter06
