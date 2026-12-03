// Iteration 07 — Ossuary Freeflow & Guard-Rail Crawler
// (Until You Fall x Batman: Arkham Shadow x Vesper 2-Metre Dungeon Crawler)
// Header-only C++20 simulation using Quest3Rig, PlayspaceLocomotion, PolearmSpin,
// RifleLeverGesture, PistolChambers, and the full 24-weapon kRoster24.
#pragma once

#include "../quest3_controls.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace vesper::vr::combat_iter::iter07 {

// ---------------------------------------------------------------------------
// 1. Enums & Constants
// ---------------------------------------------------------------------------

enum class ResidentSlot : uint8_t {
    Lead = 0,
    FlankerL = 1,
    FlankerR = 2,
    Count = 3,
};

inline constexpr std::string_view residentSlotName(ResidentSlot slot) noexcept {
    switch (slot) {
        case ResidentSlot::Lead:     return "Lead";
        case ResidentSlot::FlankerL: return "FlankerL";
        case ResidentSlot::FlankerR: return "FlankerR";
        case ResidentSlot::Count:    return "Count";
    }
    return "Unknown";
}

enum class GuardRailType : uint8_t {
    DiagonalLeft = 0,
    DiagonalRight = 1,
    Vertical = 2,
    Horizontal = 3,
};

inline constexpr std::string_view guardRailName(GuardRailType rail) noexcept {
    switch (rail) {
        case GuardRailType::DiagonalLeft:  return "DiagonalLeft";
        case GuardRailType::DiagonalRight: return "DiagonalRight";
        case GuardRailType::Vertical:      return "Vertical";
        case GuardRailType::Horizontal:    return "Horizontal";
    }
    return "Unknown";
}

enum class ResidentAttack : uint8_t {
    None = 0,
    GuardRail = 1,
    Tackle = 2,
};

enum class CounterMarkKind : uint8_t {
    Cut = 0,
    Thrust = 1,
};

struct Constants {
    static constexpr float kGuardRailToleranceDeg = 42.0f;
    static constexpr float kHoldMemoryS           = 0.100f;
    static constexpr float kCounterCutToleranceDeg = 49.0f;
    static constexpr float kCounterMarkBaseS      = 1.25f;
    static constexpr float kCounterFirstBonusS    = 0.65f;
    static constexpr float kHitstopParryS         = 0.065f;
    static constexpr float kHitstopDualCounterS   = 0.075f;
    static constexpr float kHitstopTakedownS      = 0.085f;
    static constexpr float kComboDecayS           = 4.50f;
    static constexpr int   kTakedownMinCombo      = 5;
    static constexpr float kRelicSurgeMax         = 100.0f;
    static constexpr float kPistolCatchRadiusM    = 0.28f;
    static constexpr float kStrokeCooldownS       = 0.14f;
};

// ---------------------------------------------------------------------------
// 2. Per-Class Ranged Weapon State (Pistols 4/5/6/8/10/12 & Lever Rifles)
// ---------------------------------------------------------------------------

struct PistolCylinderState {
    static constexpr int kMaxChambers = 12;

    int capacity = 6;
    int barrel_index = 0;
    bool head_ahead = false;
    bool cylinder_open = false;
    std::array<std::optional<vesper::Ammo>, kMaxChambers> chambers{};

    // Physical bolt-catch free riposte state
    bool free_riposte_ready = false;
    int riposte_target_slot = -1;
    float riposte_timer_s = 0.f;

    void reset(int cap, vesper::Ammo fill = vesper::Ammo::Plain, bool prefill = true) noexcept {
        capacity = std::clamp(cap, 1, kMaxChambers);
        barrel_index = 0;
        head_ahead = false;
        cylinder_open = false;
        free_riposte_ready = false;
        riposte_target_slot = -1;
        riposte_timer_s = 0.f;
        for (int i = 0; i < kMaxChambers; ++i) {
            chambers[static_cast<size_t>(i)] = (prefill && i < capacity) ? std::optional(fill) : std::nullopt;
        }
    }

    int loadedCount() const noexcept {
        int n = 0;
        for (int i = 0; i < capacity; ++i) {
            if (chambers[static_cast<size_t>(i)].has_value()) ++n;
        }
        return n;
    }

    bool toggleLatch() noexcept {
        // Preserves every loaded round across open/close.
        cylinder_open = !cylinder_open;
        return cylinder_open;
    }

    bool loadOne(vesper::Ammo ammo) noexcept {
        if (!cylinder_open) return false;
        const int loaded = loadedCount();
        if (loaded >= capacity) return false;
        for (int step = 0; step < capacity; ++step) {
            const int slot = vesper::vr::pistol::loadSlot(barrel_index, head_ahead, step, capacity);
            if (!chambers[static_cast<size_t>(slot)].has_value()) {
                chambers[static_cast<size_t>(slot)] = ammo;
                return true;
            }
        }
        return false;
    }

    // Adds a caught bolt round directly up to capacity (preserves existing rounds).
    bool addCatchRound(vesper::Ammo ammo) noexcept {
        if (loadedCount() >= capacity) return false;
        for (int step = 0; step < capacity; ++step) {
            const int slot = vesper::vr::pistol::loadSlot(barrel_index, head_ahead, step, capacity);
            if (!chambers[static_cast<size_t>(slot)].has_value()) {
                chambers[static_cast<size_t>(slot)] = ammo;
                return true;
            }
        }
        return false;
    }

    std::optional<vesper::Ammo> fireOrdinary() noexcept {
        if (cylinder_open) return std::nullopt;
        for (int step = 0; step < capacity; ++step) {
            const int idx = (barrel_index + step) % capacity;
            const int slot = vesper::vr::pistol::headSlot(idx, head_ahead, capacity);
            if (chambers[static_cast<size_t>(slot)].has_value()) {
                const auto fired = chambers[static_cast<size_t>(slot)];
                chambers[static_cast<size_t>(slot)].reset();
                barrel_index = (idx + 1) % capacity;
                return fired;
            }
        }
        return std::nullopt;
    }
};

struct RifleChamberState {
    int capacity = 5;
    std::vector<vesper::Ammo> magazine{};
    std::optional<vesper::Ammo> chambered{};
    bool release_gate_required = false;
    vesper::vr::RifleLeverGesture lever_gesture{};

    void reset(int cap, vesper::Ammo fill = vesper::Ammo::Plain, bool prefill = true) {
        capacity = std::clamp(cap, 1, 8);
        magazine.clear();
        chambered.reset();
        release_gate_required = false;
        lever_gesture = {};
        if (prefill) {
            chambered = fill;
            for (int i = 1; i < capacity; ++i) {
                magazine.push_back(fill);
            }
        }
    }

    bool loadSidePort(vesper::Ammo ammo) {
        const int total = static_cast<int>(magazine.size()) + (chambered ? 1 : 0);
        if (total >= capacity) return false;
        magazine.push_back(ammo);
        return true;
    }

    int totalRounds() const noexcept {
        return static_cast<int>(magazine.size()) + (chambered ? 1 : 0);
    }
};

// ---------------------------------------------------------------------------
// 3. Encounter Entities: Residents, Counter Sequence, Projectiles, Events
// ---------------------------------------------------------------------------

struct Resident {
    ResidentSlot slot = ResidentSlot::Lead;
    std::string_view name{};
    float bearing_deg = 0.f;
    iron::Vec3 pos{0.f, 0.f, -1.95f};

    float hp = 140.f;
    float max_hp = 140.f;
    float guard = 100.f;
    float max_guard = 100.f;
    bool alive = true;
    bool staggered = false;
    float stagger_timer_s = 0.f;

    ResidentAttack active_attack = ResidentAttack::None;
    GuardRailType rail_type = GuardRailType::Vertical;
    float attack_timer_s = 0.f;
    float attack_duration_s = 0.f;
    float attack_damage = 18.f;

    // Guard rail state
    bool rail_hold = false;
    float rail_hold_memory_s = 0.f;
    float last_rail_angle_deg = 90.f;
    int dual_counter_partner = -1; // -1 if solo, otherwise partner ResidentSlot index

    // Tackle state
    bool tackle_high_sweep = false;
    bool tackle_dodge_earned = false;
};

struct CounterMark {
    CounterMarkKind kind = CounterMarkKind::Cut;
    iron::Vec3 signed_dir{1.f, 0.f, 0.f}; // world-space signed direction
    float deadline_s = Constants::kCounterMarkBaseS;
};

struct SignedCounterSequence {
    static constexpr int kMaxMarks = 4;

    bool active = false;
    int target_slot = -1;
    std::array<CounterMark, kMaxMarks> marks{};
    int count = 0;
    int index = 0;
    float mark_timer_s = 0.f;
    int completed_marks = 0;
    bool completed_all = false;
    float last_cut_angle_deg = 180.f;

    const CounterMark* currentMark() const noexcept {
        if (!active || index < 0 || index >= count) return nullptr;
        return &marks[static_cast<size_t>(index)];
    }
};

struct VolleyProjectile {
    bool active = false;
    int source_slot = 0;
    iron::Vec3 pos{};
    iron::Vec3 prev_pos{};
    iron::Vec3 vel{};
    float radius = 0.09f;
    float damage = 14.f;
    vesper::Ammo ammo = vesper::Ammo::Aether;
    bool marked_catchable = true;
    bool deflected_by_spin = false;
    bool caught_by_pistol = false;
};

struct SimEvent {
    float time_s = 0.f;
    std::string tag{};
    int slot = -1;
    float value = 0.f;
};

// ---------------------------------------------------------------------------
// 4. Main Simulation: ArkhamFallCrawlerSim
// ---------------------------------------------------------------------------

struct ArkhamFallCrawlerSim {
    quest3::Quest3Rig q3{};
    PlayspaceLocomotion locomotion{};
    vesper::vr::PolearmSpin polearm_spin{};

    std::array<Resident, static_cast<size_t>(ResidentSlot::Count)> residents{};
    SignedCounterSequence counter_seq{};
    std::vector<VolleyProjectile> projectiles{};
    std::vector<SimEvent> events{};

    // Persistent per-weapon-slot chamber state for all 24 roster entries
    std::array<PistolCylinderState, kRosterCount> pistol_states{};
    std::array<RifleChamberState, kRosterCount> rifle_states{};

    // Selected cartridge type (cycled via Quest 3 A / X)
    vesper::Ammo selected_ammo = vesper::Ammo::Plain;

    // Player & Freeflow state
    float player_hp = 100.f;
    float player_max_hp = 100.f;
    float sim_time_s = 0.f;
    float head_yaw_rad = 0.f;
    float hitstop_s = 0.f;

    int freeflow_combo = 0;
    int max_freeflow_combo = 0;
    float combo_timer_s = 0.f;

    float relic_surge = 0.f;
    float relic_surge_active_s = 0.f;

    // Dual-counter & turn-taking director
    bool dual_counter_active = false;
    bool turn_director_enabled = false;
    int last_turn_slot = 2;
    float turn_cooldown_s = 0.45f;

    // Stroke cooldown per hand so one sustained swing doesn't multi-hit every tick
    std::array<float, 2> hand_stroke_cooldown_s{0.f, 0.f};

    // Telemetry counters for verification & HUD
    int parries_landed = 0;
    int dual_counters_landed = 0;
    int counter_marks_hit = 0;
    int counter_sequences_completed = 0;
    int relic_surges_unleashed = 0;
    int takedowns_landed = 0;
    int dodges_landed = 0;
    int bolt_catches = 0;
    int free_ripostes_fired = 0;
    int spin_deflects = 0;
    int polearm_sweeps = 0;
    int lever_cycles = 0;
    int unbraced_polearm_rejects = 0;
    int unbraced_rifle_rejects = 0;
    int rifle_release_gate_blocks = 0;
    float last_polearm_sweep_hp_dealt = 0.f;
    float last_polearm_spin_enemy_hp_dealt = 0.f;
    float last_polearm_spin_enemy_guard_dealt = 0.f;

    // -----------------------------------------------------------------------
    // Setup & Equipment
    // -----------------------------------------------------------------------

    bool reset(const PhysicalRoom& room,
               dungeon::Playspace stage,
               iron::Vec3 start_head = {0.f, 1.66f, 0.f},
               float clearance = 0.12f) {
        q3 = quest3::Quest3Rig{};
        locomotion = PlayspaceLocomotion{};
        polearm_spin = {};
        counter_seq = {};
        projectiles.clear();
        events.clear();

        const bool ok = locomotion.configure(room, stage, start_head, clearance);

        // Initialize all 24 roster weapons' chamber states
        for (size_t i = 0; i < kRosterCount; ++i) {
            const auto& w = kRoster24[i];
            if (w.weapon_class == WeaponClass::Pistol) {
                pistol_states[i].reset(w.capacity, vesper::Ammo::Plain, true);
            } else if (w.weapon_class == WeaponClass::Rifle) {
                rifle_states[i].reset(w.capacity, vesper::Ammo::Plain, true);
            }
        }

        // Default starting loadout: Right = Sainted Sabre (3), Left = Grafting Knuckle (12)
        q3.rig.primary_hand = hands::Side::Right;
        q3.equipWeapon(hands::Side::Right, 3);
        q3.equipWeapon(hands::Side::Left, 12);
        q3.setHolsterWeapon(quest3::Q3HolsterSlot::LeftHip, 0);    // hourhand_rapier
        q3.setHolsterWeapon(quest3::Q3HolsterSlot::RightHip, 14);  // condemned_visage
        q3.setHolsterWeapon(quest3::Q3HolsterSlot::ChestLeft, 10); // sunken_abbot
        q3.setHolsterWeapon(quest3::Q3HolsterSlot::ChestRight, 20);// comet_brood

        selected_ammo = vesper::Ammo::Plain;
        player_hp = 100.f;
        player_max_hp = 100.f;
        sim_time_s = 0.f;
        head_yaw_rad = 0.f;
        hitstop_s = 0.f;

        freeflow_combo = 0;
        max_freeflow_combo = 0;
        combo_timer_s = 0.f;
        relic_surge = 0.f;
        relic_surge_active_s = 0.f;
        dual_counter_active = false;
        turn_director_enabled = false;
        last_turn_slot = 2;
        turn_cooldown_s = 0.45f;
        hand_stroke_cooldown_s = {0.f, 0.f};

        parries_landed = 0;
        dual_counters_landed = 0;
        counter_marks_hit = 0;
        counter_sequences_completed = 0;
        relic_surges_unleashed = 0;
        takedowns_landed = 0;
        dodges_landed = 0;
        bolt_catches = 0;
        free_ripostes_fired = 0;
        spin_deflects = 0;
        polearm_sweeps = 0;
        lever_cycles = 0;
        unbraced_polearm_rejects = 0;
        unbraced_rifle_rejects = 0;
        rifle_release_gate_blocks = 0;
        last_polearm_sweep_hp_dealt = 0.f;
        last_polearm_spin_enemy_hp_dealt = 0.f;
        last_polearm_spin_enemy_guard_dealt = 0.f;

        // 3 dungeon residents inside the 2-metre square with readable bearings
        residents[0] = Resident{ResidentSlot::Lead,     "Ossuary Sovereign",   0.f, { 0.00f, 0.f, -1.95f}, 160.f, 160.f, 100.f, 100.f};
        residents[1] = Resident{ResidentSlot::FlankerL, "Ink Orderly",       -58.f, {-1.65f, 0.f, -1.03f}, 130.f, 130.f,  85.f,  85.f};
        residents[2] = Resident{ResidentSlot::FlankerR, "Brass Kiru",        +58.f, { 1.65f, 0.f, -1.03f}, 130.f, 130.f,  85.f,  85.f};

        return ok;
    }

    void equipWeapon(hands::Side side, int weapon_index) noexcept {
        q3.equipWeapon(side, weapon_index);
        if (weapon_index >= 0 && weapon_index < static_cast<int>(kRosterCount) &&
            isTwoHanded(kRoster24[static_cast<size_t>(weapon_index)].weapon_class)) {
            q3.rig.primary_hand = side;
        }
        polearm_spin = {};
    }

    bool takedownReady() const noexcept {
        return freeflow_combo >= Constants::kTakedownMinCombo;
    }

    bool relicSurgeReady() const noexcept {
        return relic_surge >= Constants::kRelicSurgeMax - 1e-4f;
    }

    PistolCylinderState* activePistolState(hands::Side side) noexcept {
        const int idx = q3.hand(side).equipped_weapon;
        if (idx < 0 || idx >= static_cast<int>(kRosterCount)) return nullptr;
        if (kRoster24[static_cast<size_t>(idx)].weapon_class != WeaponClass::Pistol) return nullptr;
        return &pistol_states[static_cast<size_t>(idx)];
    }

    const PistolCylinderState* activePistolState(hands::Side side) const noexcept {
        const int idx = q3.hand(side).equipped_weapon;
        if (idx < 0 || idx >= static_cast<int>(kRosterCount)) return nullptr;
        if (kRoster24[static_cast<size_t>(idx)].weapon_class != WeaponClass::Pistol) return nullptr;
        return &pistol_states[static_cast<size_t>(idx)];
    }

    RifleChamberState* activeRifleState(hands::Side side) noexcept {
        const int idx = q3.hand(side).equipped_weapon;
        if (idx < 0 || idx >= static_cast<int>(kRosterCount)) return nullptr;
        if (kRoster24[static_cast<size_t>(idx)].weapon_class != WeaponClass::Rifle) return nullptr;
        return &rifle_states[static_cast<size_t>(idx)];
    }

    const RifleChamberState* activeRifleState(hands::Side side) const noexcept {
        const int idx = q3.hand(side).equipped_weapon;
        if (idx < 0 || idx >= static_cast<int>(kRosterCount)) return nullptr;
        if (kRoster24[static_cast<size_t>(idx)].weapon_class != WeaponClass::Rifle) return nullptr;
        return &rifle_states[static_cast<size_t>(idx)];
    }

    bool loadPistolRound(hands::Side side) {
        auto* st = activePistolState(side);
        if (!st) return false;
        if (!st->loadOne(selected_ammo)) return false;
        q3.haptics.emitCylinderClick(side, 0.8f);
        logEvent("+PISTOL LOAD", static_cast<int>(side), static_cast<float>(st->loadedCount()));
        return true;
    }

    bool loadRifleRound(hands::Side side) {
        auto* st = activeRifleState(side);
        if (!st) return false;
        if (!st->loadSidePort(selected_ammo)) return false;
        q3.haptics.emitCylinderClick(side, 0.75f);
        logEvent("+RIFLE LOAD", static_cast<int>(side), static_cast<float>(st->totalRounds()));
        return true;
    }

    // -----------------------------------------------------------------------
    // World-Space Guard Rail & Encounter Geometry
    // -----------------------------------------------------------------------

    iron::Vec3 railAxisWorld(const Resident& r) const noexcept {
        const iron::Vec3 player_pos = locomotion.headWorldPos();
        const iron::Vec3 to_enemy = iron::unit(
            iron::Vec3{r.pos.x - player_pos.x, 0.f, r.pos.z - player_pos.z},
            {0.f, 0.f, -1.f});
        const iron::Vec3 up{0.f, 1.f, 0.f};
        const iron::Vec3 right = iron::unit(iron::cross(to_enemy, up), {1.f, 0.f, 0.f});
        constexpr float kInvSqrt2 = 0.70710678f;

        switch (r.rail_type) {
            case GuardRailType::Vertical:      return up;
            case GuardRailType::Horizontal:    return right;
            case GuardRailType::DiagonalLeft:  return iron::unit(right * kInvSqrt2 + up * kInvSqrt2, up);
            case GuardRailType::DiagonalRight: return iron::unit(right * (-kInvSqrt2) + up * kInvSqrt2, up);
        }
        return up;
    }

    // -----------------------------------------------------------------------
    // Encounter Actions (Guard Rails, Dual-Counters, Tackles, Volleys)
    // -----------------------------------------------------------------------

    bool startGuardRailAttack(ResidentSlot slot, GuardRailType rail,
                              float telegraph_s = 0.80f, float damage = 18.f) {
        auto& r = residents[static_cast<size_t>(slot)];
        if (!r.alive || r.staggered) return false;
        r.active_attack = ResidentAttack::GuardRail;
        r.rail_type = rail;
        r.attack_duration_s = std::max(0.20f, telegraph_s);
        r.attack_timer_s = r.attack_duration_s;
        r.attack_damage = damage;
        r.rail_hold = false;
        r.rail_hold_memory_s = 0.f;
        r.last_rail_angle_deg = 90.f;
        r.dual_counter_partner = -1;
        logEvent("RAIL TELL", static_cast<int>(slot), static_cast<float>(rail));
        return true;
    }

    bool startDualCounter(ResidentSlot slot_a, GuardRailType rail_a,
                          ResidentSlot slot_b, GuardRailType rail_b,
                          float telegraph_s = 0.85f, float damage = 18.f) {
        if (slot_a == slot_b) return false;
        auto& ra = residents[static_cast<size_t>(slot_a)];
        auto& rb = residents[static_cast<size_t>(slot_b)];
        if (!ra.alive || !rb.alive || ra.staggered || rb.staggered) return false;

        const float dur = std::max(0.25f, telegraph_s);
        ra.active_attack = ResidentAttack::GuardRail;
        ra.rail_type = rail_a;
        ra.attack_duration_s = dur;
        ra.attack_timer_s = dur;
        ra.attack_damage = damage;
        ra.rail_hold = false;
        ra.rail_hold_memory_s = 0.f;
        ra.last_rail_angle_deg = 90.f;
        ra.dual_counter_partner = static_cast<int>(slot_b);

        rb.active_attack = ResidentAttack::GuardRail;
        rb.rail_type = rail_b;
        rb.attack_duration_s = dur;
        rb.attack_timer_s = dur;
        rb.attack_damage = damage;
        rb.rail_hold = false;
        rb.rail_hold_memory_s = 0.f;
        rb.last_rail_angle_deg = 90.f;
        rb.dual_counter_partner = static_cast<int>(slot_a);

        dual_counter_active = true;
        logEvent("DUAL COUNTER TELL", static_cast<int>(slot_a), static_cast<float>(slot_b));
        return true;
    }

    bool startTackle(ResidentSlot slot, float telegraph_s = 0.75f,
                     float damage = 20.f, bool high_sweep = false) {
        auto& r = residents[static_cast<size_t>(slot)];
        if (!r.alive || r.staggered) return false;
        r.active_attack = ResidentAttack::Tackle;
        r.attack_duration_s = std::max(0.20f, telegraph_s);
        r.attack_timer_s = r.attack_duration_s;
        r.attack_damage = damage;
        r.tackle_high_sweep = high_sweep;
        r.tackle_dodge_earned = false;
        // Lock dodge axis at tell start so turning the head does not rotate it.
        locomotion.setNeutralAnchor(locomotion.head_stage_pos, head_yaw_rad);
        logEvent(high_sweep ? "SWEEP TELL" : "TACKLE TELL", static_cast<int>(slot), damage);
        return true;
    }

    void spawnVolleyBolt(ResidentSlot source, iron::Vec3 target_pos,
                         float speed_mps = 6.0f,
                         vesper::Ammo ammo = vesper::Ammo::Aether,
                         bool catchable = true) {
        const auto& r = residents[static_cast<size_t>(source)];
        const iron::Vec3 origin{r.pos.x, 1.38f, r.pos.z};
        const iron::Vec3 dir = iron::unit(target_pos - origin, {0.f, 0.f, 1.f});
        VolleyProjectile p{};
        p.active = true;
        p.source_slot = static_cast<int>(source);
        p.pos = origin;
        p.prev_pos = origin;
        p.vel = dir * std::max(1.0f, speed_mps);
        p.radius = 0.09f;
        p.damage = 14.f;
        p.ammo = ammo;
        p.marked_catchable = catchable;
        projectiles.push_back(p);
        logEvent("VOLLEY SPAWN", static_cast<int>(source), speed_mps);
    }

    void openSignedCounterSequence(ResidentSlot slot, int mark_count = 4) {
        auto& r = residents[static_cast<size_t>(slot)];
        if (!r.alive) return;
        r.guard = 0.f;
        r.staggered = true;
        r.stagger_timer_s = 6.0f;
        r.active_attack = ResidentAttack::None;
        r.dual_counter_partner = -1;

        const iron::Vec3 player_pos = locomotion.headWorldPos();
        const iron::Vec3 to_enemy = iron::unit(
            iron::Vec3{r.pos.x - player_pos.x, 0.f, r.pos.z - player_pos.z},
            {0.f, 0.f, -1.f});
        const iron::Vec3 up{0.f, 1.f, 0.f};
        const iron::Vec3 right = iron::unit(iron::cross(to_enemy, up), {1.f, 0.f, 0.f});
        constexpr float kInvSqrt2 = 0.70710678f;

        counter_seq = {};
        counter_seq.active = true;
        counter_seq.target_slot = static_cast<int>(slot);
        counter_seq.count = std::clamp(mark_count, 3, SignedCounterSequence::kMaxMarks);
        counter_seq.index = 0;

        // Mark 0: Descending diagonal cut (right + down)
        counter_seq.marks[0] = {
            CounterMarkKind::Cut,
            iron::unit(right * kInvSqrt2 + up * (-kInvSqrt2), right),
            Constants::kCounterMarkBaseS + Constants::kCounterFirstBonusS,
        };
        // Mark 1: Rising diagonal cut (left + up)
        counter_seq.marks[1] = {
            CounterMarkKind::Cut,
            iron::unit(right * (-kInvSqrt2) + up * kInvSqrt2, up),
            Constants::kCounterMarkBaseS,
        };
        // Mark 2: Lateral right-to-left cut (or inward thrust if count == 3)
        if (counter_seq.count == 3) {
            counter_seq.marks[2] = {
                CounterMarkKind::Thrust,
                to_enemy,
                Constants::kCounterMarkBaseS,
            };
        } else {
            counter_seq.marks[2] = {
                CounterMarkKind::Cut,
                right,
                Constants::kCounterMarkBaseS,
            };
            // Mark 3: Inward axial THRUST arch (>= 9.5 cm)
            counter_seq.marks[3] = {
                CounterMarkKind::Thrust,
                to_enemy,
                Constants::kCounterMarkBaseS,
            };
        }
        counter_seq.mark_timer_s = counter_seq.marks[0].deadline_s;
        logEvent("+GUARD BREAK", static_cast<int>(slot), static_cast<float>(counter_seq.count));
    }

    bool tryExecuteTakedown(ResidentSlot slot) {
        if (!takedownReady()) return false;
        auto& r = residents[static_cast<size_t>(slot)];
        if (!r.alive) return false;

        r.hp = 0.f;
        r.guard = 0.f;
        r.alive = false;
        r.active_attack = ResidentAttack::None;
        r.staggered = false;
        if (counter_seq.active && counter_seq.target_slot == static_cast<int>(slot)) {
            counter_seq.active = false;
        }

        freeflow_combo = std::max(0, freeflow_combo - Constants::kTakedownMinCombo);
        combo_timer_s = Constants::kComboDecayS;
        addRelicSurge(25.f);
        hitstop_s = std::max(hitstop_s, Constants::kHitstopTakedownS);
        ++takedowns_landed;
        q3.haptics.emitLimbSever(hands::Side::Left, 1.0f);
        q3.haptics.emitLimbSever(hands::Side::Right, 1.0f);
        logEvent("+TAKEDOWN", static_cast<int>(slot), static_cast<float>(takedowns_landed));
        return true;
    }

    // -----------------------------------------------------------------------
    // Main Simulation Step
    // -----------------------------------------------------------------------

    void step(float dt,
              const hands::Pose& raw_head_stage_pose,
              const quest3::TouchPlusInput& left_in,
              const quest3::TouchPlusInput& right_in) {
        stepInternal(dt, raw_head_stage_pose, left_in, right_in, hands::Pose{});
    }

    void stepWithStagePose(float dt,
                           const hands::Pose& next_stage_pose,
                           const hands::Pose& raw_head_stage_pose,
                           const quest3::TouchPlusInput& left_in,
                           const quest3::TouchPlusInput& right_in) {
        const hands::Pose delta = locomotion.setStagePose(next_stage_pose);
        stepInternal(dt, raw_head_stage_pose, left_in, right_in, delta);
    }

private:
    void logEvent(std::string_view tag, int slot = -1, float value = 0.f) {
        events.push_back(SimEvent{sim_time_s, std::string(tag), slot, value});
    }

    void bumpCombo(int amount = 1) noexcept {
        freeflow_combo += amount;
        max_freeflow_combo = std::max(max_freeflow_combo, freeflow_combo);
        combo_timer_s = Constants::kComboDecayS;
    }

    void addRelicSurge(float amount) noexcept {
        relic_surge = std::clamp(relic_surge + amount, 0.f, Constants::kRelicSurgeMax);
    }

    static float ammoDamageScale(vesper::Ammo ammo) noexcept {
        switch (ammo) {
            case vesper::Ammo::Plain:  return 1.00f;
            case vesper::Ammo::Heavy:  return 1.25f;
            case vesper::Ammo::Cinder: return 1.15f;
            case vesper::Ammo::Bile:   return 1.10f;
            case vesper::Ammo::Aether: return 1.20f;
        }
        return 1.0f;
    }

    static float ammoGuardScale(vesper::Ammo ammo) noexcept {
        switch (ammo) {
            case vesper::Ammo::Plain:  return 1.00f;
            case vesper::Ammo::Heavy:  return 1.35f;
            case vesper::Ammo::Cinder: return 1.15f;
            case vesper::Ammo::Bile:   return 1.05f;
            case vesper::Ammo::Aether: return 1.30f;
        }
        return 1.0f;
    }

    static float axisAngleDegUnsigned(iron::Vec3 a, iron::Vec3 b) noexcept {
        const float d = std::clamp(std::abs(iron::dot(iron::unit(a, {0, 1, 0}), iron::unit(b, {0, 1, 0}))), 0.f, 1.f);
        return std::acos(d) * (180.f / iron::pi);
    }

    static float axisAngleDegSigned(iron::Vec3 a, iron::Vec3 b) noexcept {
        const float d = std::clamp(iron::dot(iron::unit(a, {1, 0, 0}), iron::unit(b, {1, 0, 0})), -1.f, 1.f);
        return std::acos(d) * (180.f / iron::pi);
    }

    int findTargetedLivingResident() const noexcept {
        const iron::Vec3 player_pos = locomotion.headWorldPos();
        const iron::Vec3 head_fwd = iron::unit(iron::rotate(q3.rig.head.q, {0.f, 0.f, -1.f}), {0.f, 0.f, -1.f});
        int best = -1;
        float best_dot = -2.f;
        for (int i = 0; i < static_cast<int>(ResidentSlot::Count); ++i) {
            const auto& r = residents[static_cast<size_t>(i)];
            if (!r.alive) continue;
            const iron::Vec3 dir = iron::unit(
                iron::Vec3{r.pos.x - player_pos.x, 0.f, r.pos.z - player_pos.z},
                {0.f, 0.f, -1.f});
            const float d = iron::dot(dir, head_fwd);
            if (d > best_dot) {
                best_dot = d;
                best = i;
            }
        }
        return best;
    }

    void applyDamageToResident(int slot, float hp_dmg, float guard_dmg, bool can_open_counter = true) {
        if (slot < 0 || slot >= static_cast<int>(ResidentSlot::Count)) return;
        auto& r = residents[static_cast<size_t>(slot)];
        if (!r.alive) return;

        r.hp = std::max(0.f, r.hp - std::max(0.f, hp_dmg));
        const bool had_guard = r.guard > 0.f;
        r.guard = std::max(0.f, r.guard - std::max(0.f, guard_dmg));

        if (r.hp <= 0.f) {
            r.alive = false;
            r.active_attack = ResidentAttack::None;
            r.staggered = false;
            if (counter_seq.active && counter_seq.target_slot == slot) {
                counter_seq.active = false;
            }
            logEvent("+RESIDENT SLAIN", slot, 0.f);
            return;
        }

        if (can_open_counter && had_guard && r.guard <= 0.f && !counter_seq.active) {
            openSignedCounterSequence(static_cast<ResidentSlot>(slot), 4);
        }
    }

    bool unleashRelicSurge() {
        if (!relicSurgeReady()) return false;
        relic_surge = 0.f;
        relic_surge_active_s = 1.20f;
        ++relic_surges_unleashed;
        bumpCombo(1);
        q3.haptics.emitRuneComplete(hands::Side::Left, 1.0f);
        q3.haptics.emitRuneComplete(hands::Side::Right, 1.0f);
        logEvent("+RELIC SURGE", -1, 100.f);

        for (int i = 0; i < static_cast<int>(ResidentSlot::Count); ++i) {
            if (!residents[static_cast<size_t>(i)].alive) continue;
            applyDamageToResident(i, 45.f, 65.f, true);
        }
        return true;
    }

    void handleButtons() {
        const auto& lt = q3.leftTouch();
        const auto& rt = q3.rightTouch();

        // Priority 1: Relic Surge (A+B on Right or X+Y on Left)
        const bool right_chord = rt.primaryHeld() && rt.secondaryHeld() &&
                                 (rt.primaryPressedEdge() || rt.secondaryPressedEdge());
        const bool left_chord  = lt.primaryHeld() && lt.secondaryHeld() &&
                                 (lt.primaryPressedEdge() || lt.secondaryPressedEdge());
        if ((right_chord || left_chord) && relicSurgeReady()) {
            unleashRelicSurge();
            return;
        }

        // Priority 2: A (Right) / X (Left) cycles 5 vesper::Ammo types
        if (rt.primaryPressedEdge() || lt.primaryPressedEdge()) {
            const int next = (static_cast<int>(selected_ammo) + 1) % 5;
            selected_ammo = static_cast<vesper::Ammo>(next);
            const hands::Side s = rt.primaryPressedEdge() ? hands::Side::Right : hands::Side::Left;
            q3.haptics.emitCylinderClick(s, 0.5f);
            logEvent("+AMMO CYCLE", static_cast<int>(selected_ammo), static_cast<float>(next));
        }

        // Priority 3: B (Right) / Y (Left) toggles pistol cylinder latch OR swaps Quest 3 holster
        for (hands::Side side : {hands::Side::Left, hands::Side::Right}) {
            if (!q3.secondaryPressedEdge(side)) continue;
            if (auto* pistol = activePistolState(side)) {
                // If hand is right on a holster, swap holster; otherwise toggle cylinder latch
                if (q3.nearestHolster(side, 0.16f).has_value() && !pistol->cylinder_open) {
                    q3.tryHolsterSwap(side, 0.16f);
                    logEvent("+HOLSTER SWAP", static_cast<int>(side), static_cast<float>(q3.hand(side).equipped_weapon));
                } else {
                    const bool opened = pistol->toggleLatch();
                    q3.haptics.emitCylinderClick(side, 0.9f);
                    logEvent(opened ? "+CYLINDER OPEN" : "+CYLINDER CLOSE",
                             static_cast<int>(side),
                             static_cast<float>(pistol->loadedCount()));
                }
            } else {
                if (q3.tryHolsterSwap(side, 0.26f)) {
                    logEvent("+HOLSTER SWAP", static_cast<int>(side), static_cast<float>(q3.hand(side).equipped_weapon));
                }
            }
        }
    }

    void updateGuardRails(float dt) {
        // Compute weapon guard axes for left/right hands and braced 2H polearm
        const int lw = q3.left().equipped_weapon;
        const int rw = q3.right().equipped_weapon;
        const bool l_sword = (lw >= 0 && kRoster24[static_cast<size_t>(lw)].weapon_class == WeaponClass::Sword);
        const bool r_sword = (rw >= 0 && kRoster24[static_cast<size_t>(rw)].weapon_class == WeaponClass::Sword);
        const bool l_1h = (lw >= 0 && !isTwoHanded(kRoster24[static_cast<size_t>(lw)].weapon_class));
        const bool r_1h = (rw >= 0 && !isTwoHanded(kRoster24[static_cast<size_t>(rw)].weapon_class));

        const int pw = q3.primary().equipped_weapon;
        const bool braced_polearm =
            (pw >= 0 && kRoster24[static_cast<size_t>(pw)].weapon_class == WeaponClass::Polearm &&
             q3.twoHandedBraced());
        const iron::Vec3 pole_axis = braced_polearm
            ? iron::unit(q3.rig.shaft_vector, {0.f, 1.f, 0.f})
            : iron::Vec3{0.f, 1.f, 0.f};

        auto swordTolerance = [](int weapon_idx) noexcept -> float {
            float tol = Constants::kGuardRailToleranceDeg;
            if (weapon_idx >= 0 && weapon_idx < static_cast<int>(kRosterCount) &&
                kRoster24[static_cast<size_t>(weapon_idx)].per_weapon_trait == WeaponTrait::NeedleThrust) {
                tol += 6.0f;
            }
            return tol;
        };

        // Check Dual-Counter pair first if active
        std::array<bool, 3> handled_dual{false, false, false};
        for (int i = 0; i < static_cast<int>(ResidentSlot::Count); ++i) {
            auto& ra = residents[static_cast<size_t>(i)];
            if (!ra.alive || ra.active_attack != ResidentAttack::GuardRail || ra.dual_counter_partner < 0) continue;
            if (handled_dual[static_cast<size_t>(i)]) continue;

            const int j = ra.dual_counter_partner;
            if (j < 0 || j >= static_cast<int>(ResidentSlot::Count)) continue;
            auto& rb = residents[static_cast<size_t>(j)];
            if (!rb.alive || rb.active_attack != ResidentAttack::GuardRail) {
                ra.dual_counter_partner = -1;
                continue;
            }

            handled_dual[static_cast<size_t>(i)] = true;
            handled_dual[static_cast<size_t>(j)] = true;

            const iron::Vec3 axis_a = railAxisWorld(ra);
            const iron::Vec3 axis_b = railAxisWorld(rb);
            const bool prev_a = ra.rail_hold;
            const bool prev_b = rb.rail_hold;
            bool lock_a = false;
            bool lock_b = false;

            if (braced_polearm) {
                // Wide 2H Polearm guard can cover both rails simultaneously
                const float ang_a = axisAngleDegUnsigned(pole_axis, axis_a);
                const float ang_b = axisAngleDegUnsigned(pole_axis, axis_b);
                const iron::Vec3 bisector = iron::unit(axis_a + axis_b, axis_a);
                const float ang_mid = axisAngleDegUnsigned(pole_axis, bisector);
                ra.last_rail_angle_deg = ang_a;
                rb.last_rail_angle_deg = ang_b;
                const bool wide_cover = (q3.rig.brace_distance_m >= 0.30f) &&
                    (ang_a <= Constants::kGuardRailToleranceDeg ||
                     ang_b <= Constants::kGuardRailToleranceDeg ||
                     ang_mid <= Constants::kGuardRailToleranceDeg);
                if (wide_cover) {
                    lock_a = true;
                    lock_b = true;
                }
            } else if (l_1h && r_1h) {
                // Dual-wield: Left covers one rail and Right covers the other
                const float la = axisAngleDegUnsigned(q3.left().forwardAxis(), axis_a);
                const float rb_ang = axisAngleDegUnsigned(q3.right().forwardAxis(), axis_b);
                const float lb = axisAngleDegUnsigned(q3.left().forwardAxis(), axis_b);
                const float ra_ang = axisAngleDegUnsigned(q3.right().forwardAxis(), axis_a);

                const float tol_l = swordTolerance(lw);
                const float tol_r = swordTolerance(rw);

                if (la + rb_ang <= lb + ra_ang) {
                    ra.last_rail_angle_deg = la;
                    rb.last_rail_angle_deg = rb_ang;
                    lock_a = (la <= tol_l);
                    lock_b = (rb_ang <= tol_r);
                } else {
                    ra.last_rail_angle_deg = ra_ang;
                    rb.last_rail_angle_deg = lb;
                    lock_a = (ra_ang <= tol_r);
                    lock_b = (lb <= tol_l);
                }
            }

            ra.rail_hold = lock_a;
            rb.rail_hold = lock_b;
            if (lock_a) {
                ra.rail_hold_memory_s = Constants::kHoldMemoryS;
                if (!prev_a) q3.haptics.emitRailLock(hands::Side::Left);
            } else {
                ra.rail_hold_memory_s = std::max(0.f, ra.rail_hold_memory_s - dt);
            }
            if (lock_b) {
                rb.rail_hold_memory_s = Constants::kHoldMemoryS;
                if (!prev_b) q3.haptics.emitRailLock(hands::Side::Right);
            } else {
                rb.rail_hold_memory_s = std::max(0.f, rb.rail_hold_memory_s - dt);
            }

            ra.attack_timer_s -= dt;
            rb.attack_timer_s -= dt;
            if (ra.attack_timer_s <= 0.f || rb.attack_timer_s <= 0.f) {
                const bool parried_a = ra.rail_hold || ra.rail_hold_memory_s > 0.f;
                const bool parried_b = rb.rail_hold || rb.rail_hold_memory_s > 0.f;
                ra.active_attack = ResidentAttack::None;
                rb.active_attack = ResidentAttack::None;
                ra.dual_counter_partner = -1;
                rb.dual_counter_partner = -1;
                dual_counter_active = false;

                if (parried_a && parried_b) {
                    ++dual_counters_landed;
                    parries_landed += 2;
                    bumpCombo(2);
                    addRelicSurge(28.f);
                    hitstop_s = std::max(hitstop_s, Constants::kHitstopDualCounterS);
                    q3.haptics.emitParryClang(hands::Side::Left, 1.0f);
                    q3.haptics.emitParryClang(hands::Side::Right, 1.0f);
                    logEvent("+DUAL COUNTER", i, static_cast<float>(j));
                    applyDamageToResident(i, 12.f, 45.f, true);
                    applyDamageToResident(j, 12.f, 45.f, true);
                } else {
                    if (!parried_a) {
                        player_hp = std::max(0.f, player_hp - ra.attack_damage);
                        freeflow_combo = 0;
                        logEvent("-RAIL HIT", i, ra.attack_damage);
                    }
                    if (!parried_b) {
                        player_hp = std::max(0.f, player_hp - rb.attack_damage);
                        freeflow_combo = 0;
                        logEvent("-RAIL HIT", j, rb.attack_damage);
                    }
                }
            }
        }

        // Solo Guard Rails & Tackles
        for (int i = 0; i < static_cast<int>(ResidentSlot::Count); ++i) {
            if (handled_dual[static_cast<size_t>(i)]) continue;
            auto& r = residents[static_cast<size_t>(i)];
            if (!r.alive || r.active_attack == ResidentAttack::None) continue;

            if (r.active_attack == ResidentAttack::GuardRail) {
                const iron::Vec3 axis = railAxisWorld(r);
                const bool prev_hold = r.rail_hold;
                bool locked = false;
                float best_angle = 90.f;
                hands::Side blocking_side = q3.rig.primary_hand;

                if (braced_polearm) {
                    const float ang = axisAngleDegUnsigned(pole_axis, axis);
                    best_angle = std::min(best_angle, ang);
                    if (ang <= Constants::kGuardRailToleranceDeg) {
                        locked = true;
                        blocking_side = q3.rig.primary_hand;
                    }
                }
                if (r_sword) {
                    const float ang = axisAngleDegUnsigned(q3.right().forwardAxis(), axis);
                    if (ang < best_angle) {
                        best_angle = ang;
                        blocking_side = hands::Side::Right;
                    }
                    if (ang <= swordTolerance(rw)) {
                        locked = true;
                        blocking_side = hands::Side::Right;
                    }
                }
                if (l_sword) {
                    const float ang = axisAngleDegUnsigned(q3.left().forwardAxis(), axis);
                    if (ang < best_angle) {
                        best_angle = ang;
                        blocking_side = hands::Side::Left;
                    }
                    if (ang <= swordTolerance(lw)) {
                        locked = true;
                        blocking_side = hands::Side::Left;
                    }
                }

                r.last_rail_angle_deg = best_angle;
                r.rail_hold = locked;
                if (locked) {
                    r.rail_hold_memory_s = Constants::kHoldMemoryS;
                    if (!prev_hold) {
                        q3.haptics.emitRailLock(blocking_side, 1.0f);
                        logEvent("+RAIL HOLD", i, best_angle);
                    }
                } else {
                    r.rail_hold_memory_s = std::max(0.f, r.rail_hold_memory_s - dt);
                }

                r.attack_timer_s -= dt;
                if (r.attack_timer_s <= 0.f) {
                    const bool parried = r.rail_hold || r.rail_hold_memory_s > 0.f;
                    r.active_attack = ResidentAttack::None;
                    if (parried) {
                        ++parries_landed;
                        bumpCombo(1);
                        float surge_gain = 18.f;
                        const int bw = q3.hand(blocking_side).equipped_weapon;
                        if (bw >= 0 && kRoster24[static_cast<size_t>(bw)].per_weapon_trait == WeaponTrait::QuickParryDagger) {
                            surge_gain *= 1.25f;
                        }
                        addRelicSurge(surge_gain);
                        hitstop_s = std::max(hitstop_s, Constants::kHitstopParryS);
                        q3.haptics.emitParryClang(blocking_side, 1.0f);
                        logEvent("+PARRY", i, best_angle);
                        applyDamageToResident(i, 8.f, 38.f, true);
                    } else {
                        player_hp = std::max(0.f, player_hp - r.attack_damage);
                        freeflow_combo = 0;
                        logEvent("-RAIL HIT", i, r.attack_damage);
                    }
                }
            } else if (r.active_attack == ResidentAttack::Tackle) {
                if (!r.tackle_high_sweep && locomotion.dodge_lean_active) {
                    if (!r.tackle_dodge_earned) {
                        r.tackle_dodge_earned = true;
                        logEvent("+TEAL CLEARANCE", i, locomotion.lateral_displacement_m);
                    }
                } else if (r.tackle_high_sweep && locomotion.crouched) {
                    if (!r.tackle_dodge_earned) {
                        r.tackle_dodge_earned = true;
                        logEvent("+CROUCH CLEARANCE", i, locomotion.head_height_m);
                    }
                }

                r.attack_timer_s -= dt;
                if (r.attack_timer_s <= 0.f) {
                    r.active_attack = ResidentAttack::None;
                    if (r.tackle_dodge_earned) {
                        ++dodges_landed;
                        bumpCombo(1);
                        addRelicSurge(14.f);
                        logEvent("+DODGE EVADE", i, 0.f);
                    } else {
                        player_hp = std::max(0.f, player_hp - r.attack_damage);
                        freeflow_combo = 0;
                        logEvent("-TACKLE HIT", i, r.attack_damage);
                    }
                }
            }
        }
    }

    void updateSignedCounterSequence(float dt) {
        if (!counter_seq.active) return;
        const int target = counter_seq.target_slot;
        if (target < 0 || target >= static_cast<int>(ResidentSlot::Count) ||
            !residents[static_cast<size_t>(target)].alive) {
            counter_seq.active = false;
            return;
        }

        counter_seq.mark_timer_s -= dt;
        if (counter_seq.mark_timer_s <= 0.f) {
            counter_seq.active = false;
            auto& r = residents[static_cast<size_t>(target)];
            r.staggered = false;
            r.guard = r.max_guard;
            logEvent("COUNTER EXPIRED", target, static_cast<float>(counter_seq.index));
            return;
        }

        const auto* mark = counter_seq.currentMark();
        if (!mark) {
            counter_seq.active = false;
            return;
        }

        for (hands::Side side : {hands::Side::Right, hands::Side::Left}) {
            const size_t si = static_cast<size_t>(side);
            if (hand_stroke_cooldown_s[si] > 0.f) continue;

            auto& h = q3.hand(side);
            if (h.equipped_weapon < 0) continue;
            const auto& spec = kRoster24[static_cast<size_t>(h.equipped_weapon)];
            if (!isMelee(spec.weapon_class)) continue;
            if (spec.weapon_class == WeaponClass::Polearm &&
                (side != q3.rig.primary_hand || !q3.twoHandedBraced())) {
                continue;
            }

            bool hit = false;
            if (mark->kind == CounterMarkKind::Cut && h.cut_qualified) {
                const float angle = axisAngleDegSigned(h.cut_dir, mark->signed_dir);
                counter_seq.last_cut_angle_deg = angle;
                float tol = Constants::kCounterCutToleranceDeg;
                if (spec.per_weapon_trait == WeaponTrait::BelliedCut) tol += 5.0f;
                if (angle <= tol) {
                    hit = true;
                }
            } else if (mark->kind == CounterMarkKind::Thrust && h.thrust_qualified) {
                hit = true;
            }

            if (hit) {
                float dmg = spec.base_damage * (mark->kind == CounterMarkKind::Thrust ? 1.85f : 1.65f);
                if (spec.per_weapon_trait == WeaponTrait::NeedleThrust && mark->kind == CounterMarkKind::Thrust) {
                    dmg *= 1.30f;
                } else if (spec.per_weapon_trait == WeaponTrait::CenserTaper) {
                    dmg *= 1.20f;
                }
                ++counter_marks_hit;
                ++counter_seq.completed_marks;
                bumpCombo(1);
                addRelicSurge(mark->kind == CounterMarkKind::Thrust ? 22.f : 18.f);
                q3.haptics.emitParryClang(side, 1.0f);
                logEvent(mark->kind == CounterMarkKind::Thrust ? "+COUNTER THRUST" : "+COUNTER CUT",
                         target, dmg);

                h.resetGestures();
                hand_stroke_cooldown_s[si] = Constants::kStrokeCooldownS;

                applyDamageToResident(target, dmg, 0.f, false);
                if (!residents[static_cast<size_t>(target)].alive) {
                    counter_seq.active = false;
                    return;
                }

                counter_seq.index += 1;
                if (counter_seq.index >= counter_seq.count) {
                    counter_seq.completed_all = true;
                    counter_seq.active = false;
                    ++counter_sequences_completed;
                    addRelicSurge(15.f);
                    q3.haptics.emitLimbSever(side, 0.9f);
                    logEvent("+COUNTER FINISH", target, 25.f);
                    applyDamageToResident(target, 25.f, 0.f, false);
                    auto& r = residents[static_cast<size_t>(target)];
                    if (r.alive) {
                        r.staggered = false;
                        r.guard = r.max_guard;
                    }
                } else {
                    counter_seq.mark_timer_s = counter_seq.marks[static_cast<size_t>(counter_seq.index)].deadline_s;
                }
                return;
            }
        }
    }

    void updateMeleeAndPolearm(float dt) {
        const int pw = q3.primary().equipped_weapon;
        const bool primary_is_polearm =
            (pw >= 0 && kRoster24[static_cast<size_t>(pw)].weapon_class == WeaponClass::Polearm);

        // --- Strict 2H Polearm 3-Mode handling via PolearmSpin ---
        if (primary_is_polearm) {
            const auto& spec = kRoster24[static_cast<size_t>(pw)];
            if (!q3.twoHandedBraced()) {
                polearm_spin = {};
                if (q3.primary().cut_qualified || q3.primary().thrust_qualified) {
                    ++unbraced_polearm_rejects;
                    q3.primary().resetGestures();
                    logEvent("POLEARM UNBRACED", pw, 0.f);
                }
            } else {
                const bool sweep_triggered = polearm_spin.step(
                    dt,
                    q3.primary().pose.p,
                    q3.support().pose.p,
                    q3.rig.head,
                    head_yaw_rad,
                    spec.length_m,
                    locomotion.stage_pose.q);

                // Mode 2: Overhead / around-body sweep -> STRICTLY 0.0 HP damage, heavy guard shatter
                if (sweep_triggered) {
                    ++polearm_sweeps;
                    last_polearm_sweep_hp_dealt = 0.f;
                    float guard_dmg = spec.guard_pressure * 1.45f;
                    if (spec.per_weapon_trait == WeaponTrait::HookedScythe ||
                        spec.per_weapon_trait == WeaponTrait::CrookSnare) {
                        guard_dmg *= 1.25f;
                    }
                    q3.haptics.emitParryClang(hands::Side::Left, 0.9f);
                    q3.haptics.emitParryClang(hands::Side::Right, 0.9f);
                    bumpCombo(1);
                    addRelicSurge(14.f);
                    logEvent("+POLEARM SWEEP 0HP", pw, guard_dmg);
                    for (int i = 0; i < static_cast<int>(ResidentSlot::Count); ++i) {
                        if (!residents[static_cast<size_t>(i)].alive) continue;
                        applyDamageToResident(i, 0.0f, guard_dmg, true);
                    }
                } else if (polearm_spin.shield) {
                    // Mode 3: Front spin shield blocks projectiles ONLY (0 HP, 0 guard to enemies)
                    last_polearm_spin_enemy_hp_dealt = 0.f;
                    last_polearm_spin_enemy_guard_dealt = 0.f;
                } else if (!polearm_spin.winding && !counter_seq.active) {
                    // Mode 1: Braced fluid cut or thrust -> full HP + guard damage
                    const size_t pi = static_cast<size_t>(q3.rig.primary_hand);
                    if (hand_stroke_cooldown_s[pi] <= 0.f &&
                        (q3.primary().cut_qualified || q3.primary().thrust_qualified)) {
                        const int target = findTargetedLivingResident();
                        if (target >= 0) {
                            if (takedownReady() &&
                                (q3.touchState(q3.rig.primary_hand).thumbstickClickHeld() ||
                                 q3.touchState(q3.rig.primary_hand).thumbstickClickPressedEdge())) {
                                tryExecuteTakedown(static_cast<ResidentSlot>(target));
                            } else {
                                float hp_dmg = spec.base_damage;
                                float guard_dmg = spec.guard_pressure;
                                if (spec.per_weapon_trait == WeaponTrait::ShearCleaver) hp_dmg *= 1.15f;
                                if (spec.per_weapon_trait == WeaponTrait::ArmorChisel && q3.primary().thrust_qualified) {
                                    guard_dmg *= 1.35f;
                                }
                                bumpCombo(1);
                                addRelicSurge(10.f);
                                q3.haptics.emitParryClang(q3.rig.primary_hand, 0.7f);
                                logEvent("+POLEARM CUT", target, hp_dmg);
                                applyDamageToResident(target, hp_dmg, guard_dmg, true);
                            }
                            q3.primary().resetGestures();
                            hand_stroke_cooldown_s[pi] = Constants::kStrokeCooldownS;
                        }
                    }
                }
            }
        } else {
            polearm_spin = {};
        }

        // --- 1H Sword deliberate cuts, axial thrusts & Takedowns ---
        if (!counter_seq.active) {
            for (hands::Side side : {hands::Side::Right, hands::Side::Left}) {
                const size_t si = static_cast<size_t>(side);
                if (hand_stroke_cooldown_s[si] > 0.f) continue;
                auto& h = q3.hand(side);
                if (h.equipped_weapon < 0) continue;
                const auto& spec = kRoster24[static_cast<size_t>(h.equipped_weapon)];
                if (spec.weapon_class != WeaponClass::Sword) continue;

                if (h.cut_qualified || h.thrust_qualified) {
                    const int target = findTargetedLivingResident();
                    if (target >= 0) {
                        if (takedownReady() &&
                            (q3.touchState(side).thumbstickClickHeld() ||
                             q3.touchState(side).thumbstickClickPressedEdge())) {
                            tryExecuteTakedown(static_cast<ResidentSlot>(target));
                        } else {
                            float hp_dmg = spec.base_damage * (h.thrust_qualified ? 1.15f : 1.0f);
                            float guard_dmg = spec.guard_pressure;
                            if (spec.per_weapon_trait == WeaponTrait::NeedleThrust && h.thrust_qualified) {
                                hp_dmg *= 1.30f;
                            } else if (spec.per_weapon_trait == WeaponTrait::CrescentHook && h.cut_qualified) {
                                guard_dmg *= 1.35f;
                            } else if (spec.per_weapon_trait == WeaponTrait::SerratedBleed) {
                                guard_dmg *= 1.25f;
                            }
                            bumpCombo(1);
                            addRelicSurge(8.f);
                            q3.haptics.emitParryClang(side, 0.6f);
                            logEvent(h.thrust_qualified ? "+SWORD THRUST" : "+SWORD CUT", target, hp_dmg);
                            applyDamageToResident(target, hp_dmg, guard_dmg, true);
                        }
                        h.resetGestures();
                        hand_stroke_cooldown_s[si] = Constants::kStrokeCooldownS;
                    }
                }
            }
        }
    }

    void updateRangedWeapons(float dt) {
        // --- Pistols (both hands supported) ---
        for (hands::Side side : {hands::Side::Left, hands::Side::Right}) {
            auto* pistol = activePistolState(side);
            if (!pistol) continue;

            if (pistol->free_riposte_ready) {
                pistol->riposte_timer_s = std::max(0.f, pistol->riposte_timer_s - dt);
                if (pistol->riposte_timer_s <= 0.f) {
                    pistol->free_riposte_ready = false;
                }
            }

            if (q3.triggerPressedEdge(side) && !pistol->cylinder_open) {
                const int widx = q3.hand(side).equipped_weapon;
                const auto& spec = kRoster24[static_cast<size_t>(widx)];
                int target = pistol->free_riposte_ready && pistol->riposte_target_slot >= 0
                                 ? pistol->riposte_target_slot
                                 : findTargetedLivingResident();
                if (target < 0 || !residents[static_cast<size_t>(target)].alive) {
                    target = findTargetedLivingResident();
                }

                if (pistol->free_riposte_ready) {
                    // Free Riposte: consumes 0 cylinder rounds!
                    pistol->free_riposte_ready = false;
                    pistol->riposte_timer_s = 0.f;
                    ++free_ripostes_fired;
                    bumpCombo(1);
                    addRelicSurge(20.f);
                    q3.haptics.emitParryClang(side, 0.95f);
                    float dmg = spec.base_damage * 2.10f;
                    if (spec.per_weapon_trait == WeaponTrait::CompassSight) dmg *= 1.20f;
                    logEvent("+FREE RIPOSTE", target, dmg);
                    if (target >= 0) {
                        applyDamageToResident(target, dmg, spec.guard_pressure * 1.5f, true);
                    }
                } else if (const auto fired = pistol->fireOrdinary()) {
                    float dmg = spec.base_damage * ammoDamageScale(*fired);
                    float gdmg = spec.guard_pressure * ammoGuardScale(*fired);
                    if (spec.per_weapon_trait == WeaponTrait::QuadMagnum) gdmg *= 1.35f;
                    bumpCombo(1);
                    addRelicSurge(8.f);
                    q3.haptics.emitLeverSnap(side, 0.7f);
                    logEvent("+PISTOL SHOT", target, dmg);
                    if (target >= 0) {
                        applyDamageToResident(target, dmg, gdmg, true);
                    }
                }
            }
        }

        // --- Lever-Action Rifles (strictly foregrip-braced + Trigger-held RifleLeverGesture + release gate) ---
        const hands::Side prim_side = q3.rig.primary_hand;
        if (auto* rifle = activeRifleState(prim_side)) {
            const int widx = q3.primary().equipped_weapon;
            const auto& spec = kRoster24[static_cast<size_t>(widx)];

            // Release gate clears only on a real trigger release edge
            if (q3.triggerReleasedEdge(prim_side)) {
                rifle->release_gate_required = false;
            }

            // Manual lever cycle while braced, trigger held, chamber empty, magazine non-empty
            if (!rifle->chambered.has_value() && !rifle->magazine.empty() && q3.twoHandedBraced()) {
                const bool cycled = rifle->lever_gesture.sample(
                    q3.primary().pose,
                    q3.rig.head.p,
                    dt,
                    q3.primary().trigger_held,
                    rifle->chambered.has_value(),
                    q3.bracePair(),
                    q3.primary().pose.q);
                if (cycled) {
                    rifle->chambered = rifle->magazine.front();
                    rifle->magazine.erase(rifle->magazine.begin());
                    rifle->release_gate_required = true;
                    ++lever_cycles;
                    q3.haptics.emitLeverSnap(prim_side, 1.0f);
                    logEvent("+LEVER SNAP", widx, static_cast<float>(rifle->totalRounds()));
                }
            } else if (!q3.primary().trigger_held || !q3.twoHandedBraced()) {
                // Reset gesture state when trigger released or unbraced
                rifle->lever_gesture.sample(
                    q3.primary().pose,
                    q3.rig.head.p,
                    dt,
                    false,
                    rifle->chambered.has_value(),
                    q3.bracePair(),
                    q3.primary().pose.q);
            }

            // Attempt fire on fresh trigger press
            if (q3.triggerPressedEdge(prim_side)) {
                if (!q3.twoHandedBraced()) {
                    ++unbraced_rifle_rejects;
                    logEvent("RIFLE UNBRACED", widx, 0.f);
                } else if (rifle->release_gate_required) {
                    ++rifle_release_gate_blocks;
                    logEvent("RIFLE RELEASE GATE", widx, 0.f);
                } else if (rifle->chambered.has_value()) {
                    const vesper::Ammo fired = *rifle->chambered;
                    rifle->chambered.reset();
                    float dmg = spec.base_damage * ammoDamageScale(fired);
                    float gdmg = spec.guard_pressure * ammoGuardScale(fired);
                    if (spec.per_weapon_trait == WeaponTrait::CrankVolley) gdmg *= 1.35f;
                    bumpCombo(1);
                    addRelicSurge(14.f);
                    q3.haptics.emitLeverSnap(prim_side, 1.0f);
                    const int target = findTargetedLivingResident();
                    logEvent("+RIFLE SHOT", target, dmg);
                    if (target >= 0) {
                        applyDamageToResident(target, dmg, gdmg, true);
                        if (spec.per_weapon_trait == WeaponTrait::OraclePierce) {
                            // Pierces a second living resident
                            for (int i = 0; i < static_cast<int>(ResidentSlot::Count); ++i) {
                                if (i != target && residents[static_cast<size_t>(i)].alive) {
                                    applyDamageToResident(i, dmg * 0.70f, gdmg * 0.70f, true);
                                    break;
                                }
                            }
                        }
                    }
                }
            } else if (rifle->release_gate_required && q3.primary().trigger_held && rifle->chambered.has_value()) {
                // Still holding trigger immediately after cycling: release gate active
                ++rifle_release_gate_blocks;
            }
        }
    }

    void updateProjectiles(float dt) {
        const iron::Vec3 head_pos = locomotion.headWorldPos();

        for (auto& p : projectiles) {
            if (!p.active) continue;
            p.prev_pos = p.pos;
            p.pos = p.pos + p.vel * dt;

            // 1. Polearm Mode 3 front spin shield interception (projectiles only)
            if (polearm_spin.shield) {
                if (polearm_spin.intercept(p.prev_pos, p.pos, p.radius).has_value()) {
                    p.active = false;
                    p.deflected_by_spin = true;
                    ++spin_deflects;
                    bumpCombo(1);
                    addRelicSurge(12.f);
                    q3.haptics.emitParryClang(q3.rig.primary_hand, 0.85f);
                    logEvent("+SPIN DEFLECT", p.source_slot, 0.f);
                    continue;
                }
            }

            // 2. Pistol Bolt-Catch Free Riposte
            if (p.marked_catchable) {
                bool caught = false;
                for (hands::Side side : {hands::Side::Left, hands::Side::Right}) {
                    auto* pistol = activePistolState(side);
                    if (!pistol || pistol->cylinder_open || pistol->free_riposte_ready) continue;
                    const float d = iron::length(p.pos - q3.hand(side).pose.p);
                    if (d <= Constants::kPistolCatchRadiusM + p.radius) {
                        p.active = false;
                        p.caught_by_pistol = true;
                        pistol->addCatchRound(p.ammo);
                        pistol->free_riposte_ready = true;
                        pistol->riposte_target_slot = p.source_slot;
                        pistol->riposte_timer_s = 3.0f;
                        ++bolt_catches;
                        bumpCombo(1);
                        addRelicSurge(16.f);
                        q3.haptics.emitParryClang(side, 0.9f);
                        logEvent("+BOLT CATCH", p.source_slot, static_cast<float>(pistol->loadedCount()));
                        if (p.source_slot >= 0 && p.source_slot < static_cast<int>(ResidentSlot::Count)) {
                            residents[static_cast<size_t>(p.source_slot)].staggered = true;
                            residents[static_cast<size_t>(p.source_slot)].stagger_timer_s = 3.0f;
                        }
                        caught = true;
                        break;
                    }
                }
                if (caught) continue;
            }

            // 3. Player head impact or range retirement
            if (iron::length(p.pos - head_pos) <= 0.24f + p.radius) {
                p.active = false;
                player_hp = std::max(0.f, player_hp - p.damage);
                freeflow_combo = 0;
                logEvent("-BOLT HIT", p.source_slot, p.damage);
            } else if (iron::length(p.pos - head_pos) > 8.0f) {
                p.active = false;
            }
        }
    }

    void updateTurnDirector(float dt) {
        if (!turn_director_enabled || counter_seq.active) return;
        for (const auto& r : residents) {
            if (r.alive && r.active_attack != ResidentAttack::None) return;
        }
        turn_cooldown_s -= dt;
        if (turn_cooldown_s > 0.f) return;

        for (int step_i = 1; step_i <= static_cast<int>(ResidentSlot::Count); ++step_i) {
            const int cand = (last_turn_slot + step_i) % static_cast<int>(ResidentSlot::Count);
            if (residents[static_cast<size_t>(cand)].alive && !residents[static_cast<size_t>(cand)].staggered) {
                const auto rail = static_cast<GuardRailType>((cand + parries_landed) % 4);
                startGuardRailAttack(static_cast<ResidentSlot>(cand), rail, 0.80f, 16.f);
                last_turn_slot = cand;
                turn_cooldown_s = 0.65f;
                return;
            }
        }
    }

    void stepInternal(float dt,
                      const hands::Pose& raw_head_stage_pose,
                      const quest3::TouchPlusInput& left_in,
                      const quest3::TouchPlusInput& right_in,
                      const hands::Pose& stage_frame_change) {
        if (dt <= 0.f) return;
        sim_time_s += dt;

        // 1. Real playspace locomotion (clamped to clearWalkingRoom, zero stick sliding)
        locomotion.update(dt, raw_head_stage_pose.p);
        const hands::Pose clamped_head_stage{locomotion.head_stage_pos, raw_head_stage_pose.q};
        const hands::Pose world_head = locomotion.mapToWorld(clamped_head_stage);

        quest3::TouchPlusInput l_world = left_in;
        quest3::TouchPlusInput r_world = right_in;
        l_world.pose = locomotion.mapToWorld(left_in.pose);
        r_world.pose = locomotion.mapToWorld(right_in.pose);

        // 2. Quest 3 Touch Plus rig + optical tracking + frameChange subtraction
        q3.update(dt, world_head, l_world, r_world, stage_frame_change);
        head_yaw_rad = q3.rig.headYaw();

        // Cooldowns & timers
        for (float& cd : hand_stroke_cooldown_s) {
            cd = std::max(0.f, cd - dt);
        }
        if (relic_surge_active_s > 0.f) {
            relic_surge_active_s = std::max(0.f, relic_surge_active_s - dt);
        }
        if (freeflow_combo > 0) {
            combo_timer_s -= dt;
            if (combo_timer_s <= 0.f) {
                freeflow_combo = 0;
                combo_timer_s = 0.f;
            }
        }
        for (auto& r : residents) {
            if (r.alive && r.staggered && !(counter_seq.active && counter_seq.target_slot == static_cast<int>(r.slot))) {
                r.stagger_timer_s -= dt;
                if (r.stagger_timer_s <= 0.f) {
                    r.staggered = false;
                    r.guard = r.max_guard;
                }
            }
        }

        // Hitstop freezes combat timers briefly while still updating Quest 3 tracking
        if (hitstop_s > 0.f) {
            hitstop_s = std::max(0.f, hitstop_s - dt);
            return;
        }

        // 3. Quest 3 buttons (A+B / X+Y Relic Surge, A/X Ammo Cycle, B/Y Latch/Holster)
        handleButtons();

        // 4. Guard Rails, Dual-Counters & Tackles
        updateGuardRails(dt);

        // 5. Signed Counter Sequence (3-4 sequential CUT <= 49 deg & THRUST >= 9.5 cm)
        updateSignedCounterSequence(dt);

        // 6. Swords & Strict 2H 3-Mode Polearms
        updateMeleeAndPolearm(dt);

        // 7. Pistols (4/5/6/8/10/12 + Bolt-Catch Free Riposte) & Lever Rifles
        updateRangedWeapons(dt);

        // 8. Projectiles (Polearm Mode 3 spin deflect + Pistol bolt catch)
        updateProjectiles(dt);

        // 9. Optional Freeflow Turn-Taking Director
        updateTurnDirector(dt);
    }
};

} // namespace vesper::vr::combat_iter::iter07
