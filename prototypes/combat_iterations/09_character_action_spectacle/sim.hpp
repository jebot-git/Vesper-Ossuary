// Iteration 09 — Ossuary Stylish Action
// Devil May Cry x Bayonetta x Metal Gear Rising in 6DoF Room-Scale VR.
// Header-only C++20 simulation using Quest3Rig, PlayspaceLocomotion, and all 24 kRoster24 weapons.
#pragma once

#include "../quest3_controls.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace vesper::vr::combat_iter::iter09 {

// ---------------------------------------------------------------------------
// 1. Enums, Constants & Event Log
// ---------------------------------------------------------------------------

enum class StyleRank : uint8_t {
    None = 0,
    D    = 1,
    C    = 2,
    B    = 3,
    A    = 4,
    S    = 5,
    SS   = 6,
    SSS  = 7,
};

inline constexpr std::string_view styleRankName(StyleRank r) noexcept {
    switch (r) {
        case StyleRank::None: return "-";
        case StyleRank::D:    return "D";
        case StyleRank::C:    return "C";
        case StyleRank::B:    return "B";
        case StyleRank::A:    return "A";
        case StyleRank::S:    return "S";
        case StyleRank::SS:   return "SS";
        case StyleRank::SSS:  return "SSS";
    }
    return "-";
}

inline constexpr std::string_view styleRankTitle(StyleRank r) noexcept {
    switch (r) {
        case StyleRank::None: return "";
        case StyleRank::D:    return "DISMAL";
        case StyleRank::C:    return "CRUEL";
        case StyleRank::B:    return "BRUTAL";
        case StyleRank::A:    return "ANARCHIC";
        case StyleRank::S:    return "SAVAGE";
        case StyleRank::SS:   return "SANGUINE";
        case StyleRank::SSS:  return "SERAPHIC";
    }
    return "";
}

enum class MoveKind : uint8_t {
    SwordCut = 0,
    SwordThrust,
    SwordLauncher,
    ExceedCut,
    AerialRave,
    PistolShot,
    PistolJuggle,
    PistolRiposte,
    PolearmCut,
    PolearmLauncher,
    PolearmGuardSweep,
    PolearmSpinDeflect,
    RifleShot,
    RoyalGuard,
    RoyalRelease,
    WitchTime,
    SwitchCancel,
    Ascension,
};

enum class CombatEventKind : uint8_t {
    WitchTime = 0,
    NormalEvade,
    Launcher,
    AirJuggle,
    AerialRave,
    RoyalGuard,
    RoyalRelease,
    ExceedRev,
    ExceedCut,
    OssuaryAscension,
    SwitchCancel,
    SwordCut,
    SwordThrust,
    PistolShot,
    BoltCatch,
    FreeRiposte,
    PolearmCut,
    PolearmGuardSweep,
    PolearmSpinDeflect,
    RifleShot,
    LeverSnap,
    GuardBreak,
    PlayerHit,
};

struct CombatEvent {
    CombatEventKind kind = CombatEventKind::SwordCut;
    float time_s = 0.f;
    int target_slot = -1;
    int weapon_index = -1;
    float value = 0.f;
    std::string_view label{};
};

enum class EnemySlot : uint8_t {
    Center = 0,
    Left   = 1,
    Right  = 2,
    Count  = 3,
};

enum class EnemyAttackKind : uint8_t {
    None = 0,
    MeleeStrike,
    DodgeableSweep,
};

// ---------------------------------------------------------------------------
// 2. Per-Weapon Persistent Mechanical State (Pistols & Rifles)
// ---------------------------------------------------------------------------

struct PistolChamberState {
    uint8_t capacity = 6;
    std::array<std::optional<vesper::Ammo>, 12> chambers{};
    int cylinder_index = 0; // chamber aligned with barrel
    bool cylinder_open = false;
    bool free_riposte_ready = false;
    vesper::Ammo selected_ammo = vesper::Ammo::Plain;

    void init(uint8_t cap, bool prefill = true) noexcept {
        capacity = std::clamp<uint8_t>(cap, 1, 12);
        cylinder_index = 0;
        cylinder_open = false;
        free_riposte_ready = false;
        selected_ammo = vesper::Ammo::Plain;
        for (size_t i = 0; i < chambers.size(); ++i) {
            if (prefill && i < capacity) {
                chambers[i] = vesper::Ammo::Plain;
            } else {
                chambers[i].reset();
            }
        }
    }

    int loadedCount() const noexcept {
        int n = 0;
        for (uint8_t i = 0; i < capacity; ++i) {
            if (chambers[i].has_value()) ++n;
        }
        return n;
    }

    bool isFull() const noexcept { return loadedCount() >= static_cast<int>(capacity); }

    bool openCylinder() noexcept {
        if (cylinder_open) return false;
        cylinder_open = true; // Preserves all loaded chambers!
        return true;
    }

    bool closeCylinder() noexcept {
        if (!cylinder_open) return false;
        cylinder_open = false;
        return true;
    }

    bool loadOne(vesper::Ammo ammo) noexcept {
        if (!cylinder_open || isFull()) return false;
        const int rounds = loadedCount();
        int slot = pistol::loadSlot(cylinder_index, false, rounds, static_cast<int>(capacity));
        if (chambers[static_cast<size_t>(slot)].has_value()) {
            // Find first empty physical slot starting from headSlot.
            for (int k = 0; k < static_cast<int>(capacity); ++k) {
                const int s = (cylinder_index + k) % static_cast<int>(capacity);
                if (!chambers[static_cast<size_t>(s)].has_value()) {
                    slot = s;
                    break;
                }
            }
        }
        if (chambers[static_cast<size_t>(slot)].has_value()) return false;
        chambers[static_cast<size_t>(slot)] = ammo;
        return true;
    }

    bool addRoundFromBoltCatch(vesper::Ammo ammo) noexcept {
        if (isFull()) return false;
        for (int k = 0; k < static_cast<int>(capacity); ++k) {
            const int s = (cylinder_index + k) % static_cast<int>(capacity);
            if (!chambers[static_cast<size_t>(s)].has_value()) {
                chambers[static_cast<size_t>(s)] = ammo;
                return true;
            }
        }
        return false;
    }

    std::optional<vesper::Ammo> consumeBarrelRound() noexcept {
        if (cylinder_open) return std::nullopt;
        // Advance to next loaded chamber if current is empty (double-action index)
        for (int step = 0; step < static_cast<int>(capacity); ++step) {
            const int s = (cylinder_index + step) % static_cast<int>(capacity);
            if (chambers[static_cast<size_t>(s)].has_value()) {
                const auto fired = chambers[static_cast<size_t>(s)];
                chambers[static_cast<size_t>(s)].reset();
                cylinder_index = (s + 1) % static_cast<int>(capacity);
                return fired;
            }
        }
        return std::nullopt;
    }
};

struct RifleActionState {
    uint8_t capacity = 6;
    std::vector<vesper::Ammo> magazine{};
    std::optional<vesper::Ammo> chambered{};
    RifleLeverGesture lever_gesture{};
    bool must_release_trigger_to_fire = false;
    vesper::Ammo selected_ammo = vesper::Ammo::Plain;

    void init(uint8_t cap, bool prefill = true) {
        capacity = std::clamp<uint8_t>(cap, 1, 8);
        magazine.clear();
        chambered.reset();
        lever_gesture = {};
        must_release_trigger_to_fire = false;
        selected_ammo = vesper::Ammo::Plain;
        if (prefill) {
            chambered = vesper::Ammo::Plain;
            for (uint8_t i = 1; i < capacity; ++i) {
                magazine.push_back(vesper::Ammo::Plain);
            }
        }
    }

    int totalRounds() const noexcept {
        return static_cast<int>(magazine.size()) + (chambered.has_value() ? 1 : 0);
    }

    bool loadSidePort(vesper::Ammo ammo) {
        if (totalRounds() >= static_cast<int>(capacity)) return false;
        magazine.push_back(ammo);
        return true;
    }

    bool chamberFromMagazine() {
        if (chambered.has_value() || magazine.empty()) return false;
        chambered = magazine.front();
        magazine.erase(magazine.begin());
        must_release_trigger_to_fire = true;
        return true;
    }
};

// ---------------------------------------------------------------------------
// 3. Enemy & Projectile Entities
// ---------------------------------------------------------------------------

struct ActionEnemy {
    EnemySlot slot = EnemySlot::Center;
    std::string_view name{};
    iron::Vec3 pos{0.f, 0.f, -2.0f};
    float bearing_deg = 0.f;

    float hp = 260.f;
    float max_hp = 260.f;
    float guard = 100.f;
    float max_guard = 100.f;
    bool guard_broken = false;
    float guard_recover_s = 0.f;
    bool staggered = false;
    float stagger_timer_s = 0.f;

    // Airborne / Air-Juggle state
    bool airborne = false;
    float altitude_m = 0.f;
    float air_vel_y = 0.f;
    int juggle_hits = 0;

    // Active attack telegraph
    EnemyAttackKind active_attack = EnemyAttackKind::None;
    float telegraph_s = 0.f;
    float attack_remaining_s = 0.f;
    float attack_damage = 22.f;
    iron::Vec3 guard_axis_world{1.f, 0.f, 0.f}; // required sword guard axis for Royal Guard
    bool evaded_by_witch_time = false;
    bool parried_by_royal_guard = false;

    bool alive() const noexcept { return hp > 0.f; }
    iron::Vec3 bodyWorldPos() const noexcept {
        return {pos.x, pos.y + 1.15f + altitude_m, pos.z};
    }
};

struct ActionBolt {
    int source_slot = 0;
    iron::Vec3 pos{};
    iron::Vec3 prev_pos{};
    iron::Vec3 vel{};
    float radius = 0.08f;
    float damage = 16.f;
    vesper::Ammo ammo = vesper::Ammo::Aether;
    bool marked_catchable = true;
    bool active = true;
    bool evaded_by_witch_time = false;
    bool deflected_by_spin = false;
    bool deflected_by_royal_guard = false;
    bool caught_by_pistol = false;

    float timeToPoint(iron::Vec3 target) const noexcept {
        const float speed = iron::length(vel);
        if (speed <= 1e-4f) return 999.f;
        const iron::Vec3 to_target = target - pos;
        const float dist = iron::length(to_target);
        const iron::Vec3 dir = vel * (1.f / speed);
        const float approach = iron::dot(dir, iron::unit(to_target, dir));
        if (approach < 0.35f) return 999.f;
        return std::max(0.f, (dist - radius) / speed);
    }
};

// ---------------------------------------------------------------------------
// 4. Ammo Modifiers Helper
// ---------------------------------------------------------------------------

struct AmmoModifiers {
    float damage_mult = 1.f;
    float guard_mult = 1.f;
    float juggle_lift_bonus = 0.f;
};

inline constexpr AmmoModifiers ammoModifiers(vesper::Ammo a) noexcept {
    switch (a) {
        case vesper::Ammo::Plain:  return {1.00f, 1.00f, 0.00f};
        case vesper::Ammo::Heavy:  return {1.15f, 1.40f, 0.00f};
        case vesper::Ammo::Cinder: return {1.25f, 1.10f, 0.10f};
        case vesper::Ammo::Bile:   return {1.10f, 1.25f, 0.05f};
        case vesper::Ammo::Aether: return {1.20f, 1.20f, 0.45f};
    }
    return {};
}

inline constexpr vesper::Ammo nextAmmo(vesper::Ammo a) noexcept {
    return static_cast<vesper::Ammo>((static_cast<size_t>(a) + 1u) % 5u);
}

// ---------------------------------------------------------------------------
// 5. StylishActionSim — Complete Iteration 09 Simulation Engine
// ---------------------------------------------------------------------------

struct StylishActionSim {
    // --- Core Tuning Constants ---
    static constexpr float kWitchTimeWindowS     = 0.140f; // final 140 ms before impact
    static constexpr float kWitchTimeScale       = 0.22f;  // 0.22x world time scale
    static constexpr float kWitchTimeDurationS   = 2.60f;  // 2.6 s real time
    static constexpr float kRoyalGuardWindowS    = 0.100f; // 100 ms perfect guard window
    static constexpr int   kMaxRoyalCharge       = 4;
    static constexpr float kRoyalGuardTolDeg     = 42.0f;
    static constexpr int   kMaxExceedCharges     = 3;
    static constexpr float kExceedDamageMult     = 1.45f;
    static constexpr float kExceedApexWindowS    = 0.18f;
    static constexpr float kAscensionMax         = 100.f;
    static constexpr float kAscensionMinActivate = 50.f;
    static constexpr float kAscensionDamageMult  = 1.35f;
    static constexpr float kAscensionGuardMult   = 1.50f;
    static constexpr float kAscensionRegenPerS   = 8.0f;
    static constexpr float kAscensionDrainPerS   = 14.0f;
    static constexpr float kAirGravityMps2       = 7.2f;
    static constexpr float kMaxAirAltitudeM      = 2.8f;
    static constexpr float kLaunchVelY           = 4.6f;
    static constexpr float kJuggleLiftVelY       = 2.9f;
    static constexpr float kAerialMeleeLiftVelY  = 3.2f;
    static constexpr float kComboTimeoutS        = 4.0f;
    static constexpr float kBoltCatchRadiusM     = 0.28f;

    // --- Core VR Rig & Playspace ---
    quest3::Quest3Rig q3{};
    PlayspaceLocomotion locomotion{};
    PolearmSpin polearm_spin{};

    // --- Per-Weapon Persistent Mechanics (indexed by kRoster24 index 0..23) ---
    std::array<PistolChamberState, kRosterCount> pistols{};
    std::array<RifleActionState, kRosterCount> rifles{};

    // --- Player Health & Combat State ---
    float sim_time_s = 0.f;
    float world_time_s = 0.f;
    float player_hp = 100.f;
    float player_max_hp = 100.f;
    int player_hits_taken = 0;

    // --- Bayonetta Witch Time ---
    float witch_time_remaining_s = 0.f;
    float witch_time_tint = 0.f; // [0..1] violet-gold overlay intensity
    int witch_time_triggers = 0;
    int normal_evades = 0;
    bool prev_dodge_lean_active = false;
    bool prev_crouched = false;

    // --- DMC Stylish Rank & Repeat Decay ---
    float style_points = 0.f;
    StyleRank style_rank = StyleRank::None;
    StyleRank peak_style_rank = StyleRank::None;
    float combo_timer_s = 0.f;
    int combo_hits = 0;
    struct MoveSignature {
        MoveKind kind = MoveKind::SwordCut;
        int weapon_index = -1;
    };
    std::vector<MoveSignature> recent_moves{};
    float last_style_freshness = 1.f;

    // --- Royal Guard & Royal Release ---
    int royal_charge = 0;
    int royal_guard_blocks = 0;
    int royal_releases = 0;

    // --- Exceed Edge & Ossuary Ascension ---
    int exceed_charges = 0;
    float exceed_apex_timer_s = 0.f;
    int exceed_revs = 0;
    int exceed_cuts_landed = 0;

    float ascension_gauge = 0.f;
    bool ascension_active = false;
    int ascension_activations = 0;

    // --- Weapon Swap & Strict Rule Counters ---
    int switch_cancels = 0;
    int total_launchers = 0;
    int total_juggle_hits = 0;
    int total_bolt_catches = 0;
    int total_free_ripostes = 0;
    int polearm_guard_sweeps = 0;
    int polearm_spin_deflects = 0;
    int rifle_lever_cycles = 0;
    int unbraced_rejections = 0;
    int trigger_gate_rejections = 0;
    int focused_enemy = 0;

    // Per-hand cut cooldown so one continuous swing registers once until reset
    std::array<bool, 2> cut_consumed{false, false};
    // Quick-draw rotation pool per side when B/Y pressed away from physical holster
    std::array<quest3::Q3HolsterSlot, 2> quick_draw_slot{
        quest3::Q3HolsterSlot::LeftHip, quest3::Q3HolsterSlot::ChestRight};

    // --- World Entities & Event Feed ---
    std::array<ActionEnemy, static_cast<size_t>(EnemySlot::Count)> enemies{};
    std::vector<ActionBolt> projectiles{};
    std::vector<CombatEvent> events{};

    // -----------------------------------------------------------------------
    // Initialization
    // -----------------------------------------------------------------------

    bool reset(const PhysicalRoom& room,
               dungeon::Playspace stage,
               iron::Vec3 start_head = {0.f, 1.66f, 0.f},
               float clearance = 0.12f) {
        q3 = {};
        locomotion = {};
        polearm_spin = {};
        const bool ok = locomotion.configure(room, stage, start_head, clearance);
        if (!ok) return false;

        // Initialize all 6 pistols (12..17) and 6 rifles (18..23) with exact kRoster24 capacities
        for (size_t i = 0; i < kRosterCount; ++i) {
            if (kRoster24[i].weapon_class == WeaponClass::Pistol) {
                pistols[i].init(kRoster24[i].capacity, true);
            } else if (kRoster24[i].weapon_class == WeaponClass::Rifle) {
                rifles[i].init(kRoster24[i].capacity, true);
            }
        }

        // Default stylish loadout: Right = Sainted Sabre (3), Left = Grafting Knuckle (12)
        // Holsters: LeftHip = Hourhand Rapier (0), RightHip = Condemned Visage (14),
        //           ChestLeft = Sunken Abbot (10), ChestRight = Comet Brood (20)
        q3.rig.primary_hand = hands::Side::Right;
        q3.equipWeapon(hands::Side::Right, 3);
        q3.equipWeapon(hands::Side::Left, 12);
        q3.setHolsterWeapon(quest3::Q3HolsterSlot::LeftHip, 0);
        q3.setHolsterWeapon(quest3::Q3HolsterSlot::RightHip, 14);
        q3.setHolsterWeapon(quest3::Q3HolsterSlot::ChestLeft, 10);
        q3.setHolsterWeapon(quest3::Q3HolsterSlot::ChestRight, 20);

        sim_time_s = 0.f;
        world_time_s = 0.f;
        player_hp = player_max_hp = 100.f;
        player_hits_taken = 0;

        witch_time_remaining_s = 0.f;
        witch_time_tint = 0.f;
        witch_time_triggers = 0;
        normal_evades = 0;
        prev_dodge_lean_active = false;
        prev_crouched = false;

        style_points = 0.f;
        style_rank = StyleRank::None;
        peak_style_rank = StyleRank::None;
        combo_timer_s = 0.f;
        combo_hits = 0;
        recent_moves.clear();
        last_style_freshness = 1.f;

        royal_charge = 0;
        royal_guard_blocks = 0;
        royal_releases = 0;

        exceed_charges = 0;
        exceed_apex_timer_s = 0.f;
        exceed_revs = 0;
        exceed_cuts_landed = 0;

        ascension_gauge = 0.f;
        ascension_active = false;
        ascension_activations = 0;

        switch_cancels = 0;
        total_launchers = 0;
        total_juggle_hits = 0;
        total_bolt_catches = 0;
        total_free_ripostes = 0;
        polearm_guard_sweeps = 0;
        polearm_spin_deflects = 0;
        rifle_lever_cycles = 0;
        unbraced_rejections = 0;
        trigger_gate_rejections = 0;
        focused_enemy = 0;
        cut_consumed = {false, false};

        // Populate 3 ossuary combatants around the 2m combat arena
        enemies[0] = ActionEnemy{EnemySlot::Center, "Ossuary Sovereign", {0.0f, 0.f, -2.05f}, 0.f,
                                 320.f, 320.f, 100.f, 100.f};
        enemies[1] = ActionEnemy{EnemySlot::Left, "Reliquary Seraph", {-1.75f, 0.f, -1.25f}, -54.f,
                                 240.f, 240.f, 85.f, 85.f};
        enemies[2] = ActionEnemy{EnemySlot::Right, "Flytrap Mantis", {1.75f, 0.f, -1.25f}, 54.f,
                                 240.f, 240.f, 85.f, 85.f};

        projectiles.clear();
        events.clear();
        return true;
    }

    // -----------------------------------------------------------------------
    // Convenience Accessors
    // -----------------------------------------------------------------------

    bool witchTimeActive() const noexcept { return witch_time_remaining_s > 0.f; }
    float worldTimeScale() const noexcept { return witchTimeActive() ? kWitchTimeScale : 1.0f; }

    static StyleRank rankForPoints(float pts) noexcept {
        if (pts >= 680.f) return StyleRank::SSS;
        if (pts >= 560.f) return StyleRank::SS;
        if (pts >= 430.f) return StyleRank::S;
        if (pts >= 310.f) return StyleRank::A;
        if (pts >= 200.f) return StyleRank::B;
        if (pts >= 110.f) return StyleRank::C;
        if (pts >= 40.f)  return StyleRank::D;
        return StyleRank::None;
    }

    int equippedWeapon(hands::Side side) const noexcept {
        return q3.hand(side).equipped_weapon;
    }

    const PistolChamberState* activePistol(hands::Side side) const noexcept {
        const int idx = equippedWeapon(side);
        if (idx < 0 || idx >= static_cast<int>(kRosterCount)) return nullptr;
        if (kRoster24[static_cast<size_t>(idx)].weapon_class != WeaponClass::Pistol) return nullptr;
        return &pistols[static_cast<size_t>(idx)];
    }

    PistolChamberState* activePistol(hands::Side side) noexcept {
        const int idx = equippedWeapon(side);
        if (idx < 0 || idx >= static_cast<int>(kRosterCount)) return nullptr;
        if (kRoster24[static_cast<size_t>(idx)].weapon_class != WeaponClass::Pistol) return nullptr;
        return &pistols[static_cast<size_t>(idx)];
    }

    const RifleActionState* activeRifle(hands::Side side) const noexcept {
        const int idx = equippedWeapon(side);
        if (idx < 0 || idx >= static_cast<int>(kRosterCount)) return nullptr;
        if (kRoster24[static_cast<size_t>(idx)].weapon_class != WeaponClass::Rifle) return nullptr;
        return &rifles[static_cast<size_t>(idx)];
    }

    RifleActionState* activeRifle(hands::Side side) noexcept {
        const int idx = equippedWeapon(side);
        if (idx < 0 || idx >= static_cast<int>(kRosterCount)) return nullptr;
        if (kRoster24[static_cast<size_t>(idx)].weapon_class != WeaponClass::Rifle) return nullptr;
        return &rifles[static_cast<size_t>(idx)];
    }

    // -----------------------------------------------------------------------
    // Direct Weapon & Encounter Controls
    // -----------------------------------------------------------------------

    void equipWeapon(hands::Side side, int weapon_index, bool award_switch_cancel = false) {
        const int prev = equippedWeapon(side);
        q3.equipWeapon(side, weapon_index);
        if (weapon_index >= 0 && weapon_index < static_cast<int>(kRosterCount)) {
            if (isTwoHanded(kRoster24[static_cast<size_t>(weapon_index)].weapon_class)) {
                q3.rig.primary_hand = side;
            }
        }
        cut_consumed[static_cast<size_t>(side)] = false;
        polearm_spin = {};
        if (award_switch_cancel && prev != weapon_index && combo_timer_s > 0.f) {
            onSwitchCancel(side, weapon_index);
        }
    }

    bool openPistolCylinder(hands::Side side) {
        auto* p = activePistol(side);
        if (!p) return false;
        if (p->openCylinder()) {
            q3.haptics.emitCylinderClick(side);
            return true;
        }
        return false;
    }

    bool closePistolCylinder(hands::Side side) {
        auto* p = activePistol(side);
        if (!p) return false;
        if (p->closeCylinder()) {
            q3.haptics.emitCylinderClick(side);
            return true;
        }
        return false;
    }

    bool loadPistolRound(hands::Side side, std::optional<vesper::Ammo> ammo = std::nullopt) {
        auto* p = activePistol(side);
        if (!p) return false;
        const vesper::Ammo round = ammo.value_or(p->selected_ammo);
        if (p->loadOne(round)) {
            q3.haptics.emitCylinderClick(side, 0.85f);
            return true;
        }
        return false;
    }

    bool cycleAmmo(hands::Side side) {
        if (auto* p = activePistol(side)) {
            p->selected_ammo = nextAmmo(p->selected_ammo);
            q3.haptics.emitCylinderClick(side, 0.5f);
            return true;
        }
        if (auto* r = activeRifle(side)) {
            r->selected_ammo = nextAmmo(r->selected_ammo);
            q3.haptics.emitCylinderClick(side, 0.5f);
            return true;
        }
        return false;
    }

    bool loadRifleRound(hands::Side side, std::optional<vesper::Ammo> ammo = std::nullopt) {
        auto* r = activeRifle(side);
        if (!r) return false;
        const vesper::Ammo round = ammo.value_or(r->selected_ammo);
        if (r->loadSidePort(round)) {
            q3.haptics.emitCylinderClick(side, 0.75f);
            return true;
        }
        return false;
    }

    bool tryHolsterSwitchCancel(hands::Side side, float max_dist_m = 0.24f) {
        const int prev = equippedWeapon(side);
        if (!q3.tryHolsterSwap(side, max_dist_m)) return false;
        const int next = equippedWeapon(side);
        if (next >= 0 && isTwoHanded(kRoster24[static_cast<size_t>(next)].weapon_class)) {
            q3.rig.primary_hand = side;
        }
        cut_consumed[static_cast<size_t>(side)] = false;
        polearm_spin = {};
        if (next != prev && combo_timer_s > 0.f) {
            onSwitchCancel(side, next);
        }
        return true;
    }

    void startEnemyMeleeAttack(EnemySlot slot,
                               float telegraph_s = 0.65f,
                               float damage = 22.f,
                               iron::Vec3 guard_axis_world = {1.f, 0.f, 0.f},
                               bool dodgeable_sweep = false) {
        auto& e = enemies[static_cast<size_t>(slot)];
        if (!e.alive()) return;
        e.active_attack = dodgeable_sweep ? EnemyAttackKind::DodgeableSweep : EnemyAttackKind::MeleeStrike;
        e.telegraph_s = std::max(0.15f, telegraph_s);
        e.attack_remaining_s = e.telegraph_s;
        e.attack_damage = damage;
        e.guard_axis_world = iron::unit(guard_axis_world, {1.f, 0.f, 0.f});
        e.evaded_by_witch_time = false;
        e.parried_by_royal_guard = false;
        locomotion.setNeutralAnchor(locomotion.head_stage_pos, q3.rig.headYaw());
    }

    void spawnEnemyBolt(EnemySlot slot,
                        iron::Vec3 target_world,
                        float speed_mps = 6.5f,
                        vesper::Ammo ammo = vesper::Ammo::Aether,
                        bool marked_catchable = true,
                        float damage = 16.f) {
        const auto& e = enemies[static_cast<size_t>(slot)];
        const iron::Vec3 origin = e.bodyWorldPos();
        const iron::Vec3 dir = iron::unit(target_world - origin, {0.f, 0.f, 1.f});
        ActionBolt b{};
        b.source_slot = static_cast<int>(slot);
        b.pos = origin + dir * 0.35f;
        b.prev_pos = b.pos;
        b.vel = dir * std::max(1.f, speed_mps);
        b.damage = damage;
        b.ammo = ammo;
        b.marked_catchable = marked_catchable;
        b.active = true;
        projectiles.push_back(b);
        locomotion.setNeutralAnchor(locomotion.head_stage_pos, q3.rig.headYaw());
    }

    // -----------------------------------------------------------------------
    // Main Simulation Step
    // -----------------------------------------------------------------------

    void stepWithStagePose(float dt,
                           const hands::Pose& next_stage_pose,
                           const hands::Pose& raw_head_stage_pose,
                           const quest3::TouchPlusInput& left_stage_in,
                           const quest3::TouchPlusInput& right_stage_in) {
        const hands::Pose delta = locomotion.setStagePose(next_stage_pose);
        stepInternal(dt, delta, raw_head_stage_pose, left_stage_in, right_stage_in);
    }

    void step(float dt,
              const hands::Pose& raw_head_stage_pose,
              const quest3::TouchPlusInput& left_stage_in,
              const quest3::TouchPlusInput& right_stage_in) {
        locomotion.last_frame_change = {};
        stepInternal(dt, {}, raw_head_stage_pose, left_stage_in, right_stage_in);
    }

private:
    // -----------------------------------------------------------------------
    // Internal Helpers
    // -----------------------------------------------------------------------

    void pushEvent(CombatEventKind kind, std::string_view label,
                   int target_slot = -1, int weapon_index = -1, float value = 0.f) {
        events.push_back(CombatEvent{kind, sim_time_s, target_slot, weapon_index, value, label});
    }

    void addStyle(MoveKind move, int weapon_index, float base_pts, bool immune_to_repeat = false) {
        float mult = 1.f;
        if (!immune_to_repeat) {
            int repeats = 0;
            for (const auto& m : recent_moves) {
                if (m.kind == move && m.weapon_index == weapon_index) ++repeats;
            }
            if (repeats == 1)      mult = 0.55f;
            else if (repeats == 2) mult = 0.25f;
            else if (repeats >= 3) mult = 0.10f;
            recent_moves.push_back(MoveSignature{move, weapon_index});
            if (recent_moves.size() > 4) {
                recent_moves.erase(recent_moves.begin());
            }
        }
        last_style_freshness = mult;
        style_points = std::min(750.f, style_points + base_pts * mult);
        style_rank = rankForPoints(style_points);
        if (static_cast<uint8_t>(style_rank) > static_cast<uint8_t>(peak_style_rank)) {
            peak_style_rank = style_rank;
        }
        combo_timer_s = kComboTimeoutS;
        combo_hits += 1;
    }

    void addAscension(float amount) noexcept {
        if (ascension_active) return;
        ascension_gauge = std::min(kAscensionMax, ascension_gauge + amount);
    }

    void onSwitchCancel(hands::Side side, int next_weapon_index) {
        recent_moves.clear(); // Prevents move-repeat decay!
        last_style_freshness = 1.f;
        switch_cancels += 1;
        addStyle(MoveKind::SwitchCancel, next_weapon_index, 50.f, true);
        addAscension(6.f);
        q3.haptics.emitHolsterSwap(side, 1.f);
        pushEvent(CombatEventKind::SwitchCancel, "+SWITCH CANCEL", focused_enemy, next_weapon_index, 1.f);
    }

    void triggerWitchTime(int source_slot, std::string_view reason) {
        witch_time_remaining_s = kWitchTimeDurationS;
        witch_time_tint = 1.f;
        witch_time_triggers += 1;
        addStyle(MoveKind::WitchTime, -1, 115.f, true);
        addAscension(18.f);
        q3.haptics.emitBoth(0.85f, 0.14f, 125.f, "witch_time");
        pushEvent(CombatEventKind::WitchTime, reason, source_slot, -1, kWitchTimeScale);
    }

    void applyPlayerDamage(float dmg, int source_slot) {
        player_hp = std::max(0.f, player_hp - dmg);
        player_hits_taken += 1;
        style_points = std::max(0.f, style_points - 220.f);
        style_rank = rankForPoints(style_points);
        combo_hits = 0;
        q3.haptics.emitBoth(0.95f, 0.12f, 95.f, "player_hit");
        pushEvent(CombatEventKind::PlayerHit, "PLAYER HIT", source_slot, -1, dmg);
    }

    int selectTargetEnemy() const noexcept {
        if (focused_enemy >= 0 && focused_enemy < static_cast<int>(enemies.size()) &&
            enemies[static_cast<size_t>(focused_enemy)].alive()) {
            return focused_enemy;
        }
        // Prefer an airborne enemy, then nearest alive enemy
        for (size_t i = 0; i < enemies.size(); ++i) {
            if (enemies[i].alive() && enemies[i].airborne) return static_cast<int>(i);
        }
        for (size_t i = 0; i < enemies.size(); ++i) {
            if (enemies[i].alive()) return static_cast<int>(i);
        }
        return -1;
    }

    bool isSwordGuardPresented(hands::Side side, iron::Vec3 req_axis_world) const noexcept {
        const int idx = equippedWeapon(side);
        if (idx < 0 || kRoster24[static_cast<size_t>(idx)].weapon_class != WeaponClass::Sword) {
            return false;
        }
        const auto& h = q3.hand(side);
        if (!h.tracked || !h.grip_held) return false;
        // Sword blade extends along local forwardAxis() or upAxis(); check best alignment
        const iron::Vec3 axis_fwd = h.forwardAxis();
        const iron::Vec3 axis_up  = h.upAxis();
        const float dot_max = std::max(std::abs(iron::dot(axis_fwd, req_axis_world)),
                                       std::abs(iron::dot(axis_up, req_axis_world)));
        const float cos_tol = std::cos(kRoyalGuardTolDeg * (iron::pi / 180.f));
        return dot_max >= cos_tol;
    }

    void bankRoyalGuard(hands::Side side, int source_slot, int weapon_index) {
        royal_charge = std::min(kMaxRoyalCharge, royal_charge + 1);
        royal_guard_blocks += 1;
        q3.haptics.emitParryClang(side, 1.f);
        addStyle(MoveKind::RoyalGuard, weapon_index, 95.f, true);
        addAscension(16.f);
        pushEvent(CombatEventKind::RoyalGuard, "+ROYAL GUARD", source_slot, weapon_index,
                  static_cast<float>(royal_charge));
    }

    void applyEnemyHit(ActionEnemy& e, float hp_dmg, float guard_dmg, int weapon_index) {
        const float asc_dmg = ascension_active ? kAscensionDamageMult : 1.0f;
        const float asc_grd = ascension_active ? kAscensionGuardMult : 1.0f;
        const float final_hp = hp_dmg * asc_dmg;
        const float final_grd = guard_dmg * asc_grd;

        if (final_grd > 0.f && !e.guard_broken) {
            e.guard = std::max(0.f, e.guard - final_grd);
            if (e.guard <= 0.f) {
                e.guard_broken = true;
                e.staggered = true;
                e.stagger_timer_s = 3.2f;
                e.guard_recover_s = 4.5f;
                e.active_attack = EnemyAttackKind::None;
                pushEvent(CombatEventKind::GuardBreak, "+GUARD BREAK",
                          static_cast<int>(e.slot), weapon_index, 0.f);
            }
        }
        if (final_hp > 0.f) {
            e.hp = std::max(0.f, e.hp - final_hp);
        }
    }

    void launchEnemy(ActionEnemy& e, MoveKind kind, int weapon_index, hands::Side side, float dmg, float grd) {
        applyEnemyHit(e, dmg, grd, weapon_index);
        if (!e.alive()) return;
        e.airborne = true;
        e.altitude_m = std::max(e.altitude_m, 0.38f);
        e.air_vel_y = kLaunchVelY;
        e.active_attack = EnemyAttackKind::None;
        total_launchers += 1;
        q3.haptics.emit(side, 0.85f, 0.08f, 200.f, "launcher");
        addStyle(kind, weapon_index, 75.f);
        addAscension(10.f);
        pushEvent(CombatEventKind::Launcher, "+LAUNCHER", static_cast<int>(e.slot), weapon_index, e.altitude_m);
    }

    void spendRoyalRelease(ActionEnemy& e, hands::Side side, int weapon_index, float base_dmg) {
        const int spent = royal_charge;
        royal_charge = 0;
        royal_releases += 1;
        const float mult = 1.0f + 0.85f * static_cast<float>(spent);
        const float total_dmg = base_dmg * mult;
        e.guard = 0.f;
        e.guard_broken = true;
        e.staggered = true;
        e.stagger_timer_s = 3.5f;
        e.guard_recover_s = 5.0f;
        e.active_attack = EnemyAttackKind::None;
        applyEnemyHit(e, total_dmg, 0.f, weapon_index);
        q3.haptics.emitLimbSever(side, 1.f);
        q3.haptics.emit(side, 1.0f, 0.14f, 120.f, "royal_release");
        addStyle(MoveKind::RoyalRelease, weapon_index, 110.f + 35.f * static_cast<float>(spent), true);
        addAscension(12.f);
        pushEvent(CombatEventKind::RoyalRelease, "+ROYAL RELEASE",
                  static_cast<int>(e.slot), weapon_index, total_dmg);
    }

    void stepInternal(float dt,
                      const hands::Pose& stage_delta,
                      const hands::Pose& raw_head_stage_pose,
                      const quest3::TouchPlusInput& left_stage_in,
                      const quest3::TouchPlusInput& right_stage_in) {
        if (dt <= 1e-6f || dt > 0.25f) return;
        sim_time_s += dt;

        // 1. Update real playspace locomotion inside clearWalkingRoom
        locomotion.update(dt, raw_head_stage_pose.p);
        const hands::Pose head_world = locomotion.mapToWorld({locomotion.head_stage_pos, raw_head_stage_pose.q});

        quest3::TouchPlusInput left_world_in = left_stage_in;
        quest3::TouchPlusInput right_world_in = right_stage_in;
        left_world_in.pose = locomotion.mapToWorld(left_stage_in.pose);
        right_world_in.pose = locomotion.mapToWorld(right_stage_in.pose);

        // 2. Update Quest3Rig with stage frameChange subtraction (zero false motion)
        q3.update(dt, head_world, left_world_in, right_world_in, stage_delta);

        // Update focused enemy by HMD facing yaw
        updateFocusedEnemy();

        // 3. Real-time timers (Witch Time, Exceed apex window, Ascension, Style combo decay)
        if (witch_time_remaining_s > 0.f) {
            witch_time_remaining_s = std::max(0.f, witch_time_remaining_s - dt);
        }
        const float target_tint = witchTimeActive() ? 1.f : 0.f;
        witch_time_tint += (target_tint - witch_time_tint) * std::min(1.f, dt * 12.f);

        if (exceed_apex_timer_s > 0.f) {
            exceed_apex_timer_s = std::max(0.f, exceed_apex_timer_s - dt);
        }

        if (ascension_active) {
            player_hp = std::min(player_max_hp, player_hp + kAscensionRegenPerS * dt);
            ascension_gauge = std::max(0.f, ascension_gauge - kAscensionDrainPerS * dt);
            if (ascension_gauge <= 0.f) {
                ascension_active = false;
            }
        }

        if (combo_timer_s > 0.f) {
            combo_timer_s = std::max(0.f, combo_timer_s - dt * (witchTimeActive() ? 0.35f : 1.0f));
        } else if (style_points > 0.f) {
            style_points = std::max(0.f, style_points - 22.f * dt);
            style_rank = rankForPoints(style_points);
        }

        // 4. Ossuary Ascension chord (A+B on Right OR X+Y on Left)
        const bool right_chord = q3.rightTouch().primaryHeld() && q3.rightTouch().secondaryHeld() &&
                                 (q3.primaryPressedEdge(hands::Side::Right) || q3.secondaryPressedEdge(hands::Side::Right));
        const bool left_chord  = q3.leftTouch().primaryHeld() && q3.leftTouch().secondaryHeld() &&
                                 (q3.primaryPressedEdge(hands::Side::Left) || q3.secondaryPressedEdge(hands::Side::Left));
        if ((right_chord || left_chord) && !ascension_active && ascension_gauge >= kAscensionMinActivate) {
            ascension_active = true;
            ascension_activations += 1;
            addStyle(MoveKind::Ascension, -1, 90.f, true);
            q3.haptics.emitBoth(1.0f, 0.16f, 115.f, "ascension_burst");
            pushEvent(CombatEventKind::OssuaryAscension, "+OSSUARY ASCENSION", -1, -1, ascension_gauge);
        }

        // 5. Touch Plus A/X (ammo cycle) & B/Y (holster / quick-draw swap) when not triggering Ascension
        if (!right_chord && !left_chord) {
            for (hands::Side side : {hands::Side::Left, hands::Side::Right}) {
                if (q3.primaryPressedEdge(side)) {
                    cycleAmmo(side);
                }
                if (q3.secondaryPressedEdge(side)) {
                    if (!tryHolsterSwitchCancel(side)) {
                        // Quick-draw fallback: swap with side's assigned Q3HolsterSlot
                        const auto slot = quick_draw_slot[static_cast<size_t>(side)];
                        const int prev = equippedWeapon(side);
                        const int stored = q3.holsterWeapon(slot);
                        if (stored >= 0) {
                            q3.setHolsterWeapon(slot, prev);
                            equipWeapon(side, stored, true);
                        }
                    }
                }
            }
        }

        // 6. Bayonetta Witch Time check on fresh physical sidestep (>= 16 cm) or crouch (<= 1.15 m)
        const bool just_sidestepped = locomotion.dodge_lean_active && !prev_dodge_lean_active;
        const bool just_crouched    = locomotion.crouched && !prev_crouched;
        prev_dodge_lean_active = locomotion.dodge_lean_active;
        prev_crouched = locomotion.crouched;

        if (just_sidestepped || just_crouched) {
            checkWitchTimeEvade(head_world.p);
        }

        // 7. World time delta (0.22x during Witch Time, 1.0x otherwise)
        const float world_dt = dt * worldTimeScale();
        world_time_s += world_dt;

        // 8. Polearm 2H PolearmSpin update (strictly braced 2H)
        updatePolearmSpin(dt, head_world);

        // 9. Update Enemies (airborne juggle physics, Royal Guard window, melee impacts)
        updateEnemies(world_dt);

        // 10. Update Projectiles (Polearm front spin, Pistol bolt-catch, Witch Time / Royal Guard, hits)
        updateProjectiles(world_dt, head_world.p);

        // 11. Process Player Weapon Actions (Swords, Pistols, Polearms, Lever Rifles)
        processWeaponActions(dt, head_world.p);
    }

    void updateFocusedEnemy() noexcept {
        const iron::Vec3 fwd = iron::rotate(q3.rig.head.q, {0.f, 0.f, -1.f});
        float best_dot = -2.f;
        int best = focused_enemy;
        for (size_t i = 0; i < enemies.size(); ++i) {
            if (!enemies[i].alive()) continue;
            const iron::Vec3 to_e = iron::unit(enemies[i].pos - q3.rig.head.p, {0.f, 0.f, -1.f});
            const float d = iron::dot(fwd, to_e);
            if (d > best_dot) {
                best_dot = d;
                best = static_cast<int>(i);
            }
        }
        focused_enemy = best;
    }

    void checkWitchTimeEvade(iron::Vec3 head_world_pos) {
        // Check enemy melee strikes in final 140 ms
        for (auto& e : enemies) {
            if (!e.alive() || e.active_attack == EnemyAttackKind::None) continue;
            if (e.evaded_by_witch_time || e.parried_by_royal_guard) continue;
            if (e.attack_remaining_s > 0.f && e.attack_remaining_s <= kWitchTimeWindowS) {
                e.evaded_by_witch_time = true;
                triggerWitchTime(static_cast<int>(e.slot), "+WITCH TIME");
                return;
            }
        }
        // Check approaching enemy bolts in final 140 ms
        for (auto& b : projectiles) {
            if (!b.active || b.evaded_by_witch_time || b.deflected_by_spin || b.caught_by_pistol) continue;
            const float tti = b.timeToPoint(head_world_pos);
            if (tti > 0.f && tti <= kWitchTimeWindowS) {
                b.evaded_by_witch_time = true;
                b.active = false;
                triggerWitchTime(b.source_slot, "+WITCH TIME");
                return;
            }
        }
    }

    void updatePolearmSpin(float dt, const hands::Pose& head_world) {
        const int prim_idx = equippedWeapon(q3.rig.primary_hand);
        if (prim_idx < 0 || kRoster24[static_cast<size_t>(prim_idx)].weapon_class != WeaponClass::Polearm) {
            polearm_spin = {};
            return;
        }
        if (!q3.twoHandedBraced()) {
            polearm_spin = {};
            return;
        }
        const auto& spec = kRoster24[static_cast<size_t>(prim_idx)];
        const bool sweep_completed = polearm_spin.step(
            dt,
            q3.primary().pose.p,
            q3.support().pose.p,
            head_world,
            q3.rig.headYaw(),
            spec.length_m,
            locomotion.stage_pose.q);

        if (sweep_completed) {
            // Mode 2: Broad around-body or overhead sweep -> STRICTLY 0.0 HP damage, heavy guard shatter only!
            polearm_guard_sweeps += 1;
            const float sweep_guard_dmg = spec.guard_pressure * 2.2f;
            for (auto& e : enemies) {
                if (!e.alive()) continue;
                applyEnemyHit(e, 0.0f, sweep_guard_dmg, prim_idx); // 0.0f HP guaranteed
            }
            q3.haptics.emit(q3.rig.primary_hand, 0.90f, 0.09f, 165.f, "guard_shatter");
            addStyle(MoveKind::PolearmGuardSweep, prim_idx, 65.f);
            addAscension(9.f);
            pushEvent(CombatEventKind::PolearmGuardSweep, "+GUARD SWEEP (0 HP)", -1, prim_idx, sweep_guard_dmg);
        }
    }

    void updateEnemies(float world_dt) {
        for (auto& e : enemies) {
            if (!e.alive()) continue;

            // Airborne juggle physics (slowed during Witch Time)
            if (e.airborne) {
                e.altitude_m += e.air_vel_y * world_dt;
                e.air_vel_y -= kAirGravityMps2 * world_dt;
                if (e.altitude_m > kMaxAirAltitudeM) {
                    e.altitude_m = kMaxAirAltitudeM;
                    e.air_vel_y = std::min(e.air_vel_y, 0.f);
                }
                if (e.altitude_m <= 0.f) {
                    e.altitude_m = 0.f;
                    e.air_vel_y = 0.f;
                    e.airborne = false;
                    e.juggle_hits = 0;
                }
            }

            if (e.stagger_timer_s > 0.f) {
                e.stagger_timer_s = std::max(0.f, e.stagger_timer_s - world_dt);
                if (e.stagger_timer_s <= 0.f) e.staggered = false;
            }
            if (e.guard_broken && !e.airborne) {
                e.guard_recover_s = std::max(0.f, e.guard_recover_s - world_dt);
                if (e.guard_recover_s <= 0.f) {
                    e.guard_broken = false;
                    e.guard = e.max_guard;
                }
            }

            // Active melee telegraph & impact resolution
            if (e.active_attack != EnemyAttackKind::None) {
                e.attack_remaining_s -= world_dt;

                // Royal Guard check during final 100 ms before impact
                if (!e.evaded_by_witch_time && !e.parried_by_royal_guard &&
                    e.attack_remaining_s <= kRoyalGuardWindowS && e.attack_remaining_s > -0.02f) {
                    for (hands::Side side : {hands::Side::Right, hands::Side::Left}) {
                        if (isSwordGuardPresented(side, e.guard_axis_world)) {
                            e.parried_by_royal_guard = true;
                            e.active_attack = EnemyAttackKind::None;
                            applyEnemyHit(e, 0.f, 35.f, equippedWeapon(side));
                            bankRoyalGuard(side, static_cast<int>(e.slot), equippedWeapon(side));
                            break;
                        }
                    }
                }

                if (e.active_attack != EnemyAttackKind::None && e.attack_remaining_s <= 0.f) {
                    const EnemyAttackKind kind = e.active_attack;
                    e.active_attack = EnemyAttackKind::None;
                    if (e.evaded_by_witch_time || e.parried_by_royal_guard) {
                        // Already cleanly negated (0 damage)
                    } else if (kind == EnemyAttackKind::DodgeableSweep &&
                               (locomotion.dodge_lean_active || locomotion.crouched)) {
                        normal_evades += 1;
                        pushEvent(CombatEventKind::NormalEvade, "+EVADE", static_cast<int>(e.slot), -1, 0.f);
                    } else {
                        applyPlayerDamage(e.attack_damage, static_cast<int>(e.slot));
                    }
                }
            }
        }
    }

    void updateProjectiles(float world_dt, iron::Vec3 head_world_pos) {
        const int prim_idx = equippedWeapon(q3.rig.primary_hand);
        const bool polearm_shield_active =
            prim_idx >= 0 &&
            kRoster24[static_cast<size_t>(prim_idx)].weapon_class == WeaponClass::Polearm &&
            q3.twoHandedBraced() &&
            polearm_spin.shield;

        for (auto& b : projectiles) {
            if (!b.active) continue;
            b.prev_pos = b.pos;
            b.pos = b.pos + b.vel * world_dt;

            // 1. Polearm Mode 3: Front Pinwheel Spin (projectile-only deflection, 0 HP & 0 guard to enemies)
            if (polearm_shield_active) {
                const float tti = b.timeToPoint(head_world_pos);
                if (polearm_spin.intercept(b.prev_pos, b.pos, b.radius).has_value() ||
                    iron::length(b.pos - polearm_spin.center) <= polearm_spin.shieldRadius + b.radius) {
                    b.deflected_by_spin = true;
                    b.active = false;
                    polearm_spin_deflects += 1;
                    q3.haptics.emit(q3.rig.primary_hand, 0.70f, 0.05f, 220.f, "spin_deflect");
                    if (tti <= kRoyalGuardWindowS) {
                        bankRoyalGuard(q3.rig.primary_hand, b.source_slot, prim_idx);
                    } else {
                        addStyle(MoveKind::PolearmSpinDeflect, prim_idx, 55.f);
                        addAscension(8.f);
                    }
                    pushEvent(CombatEventKind::PolearmSpinDeflect, "+SPIN DEFLECT", b.source_slot, prim_idx, 0.f);
                    continue;
                }
            }

            // 2. Pistol Bolt-Catch Interception (+1 round up to capacity + Free Riposte)
            if (b.marked_catchable) {
                bool caught = false;
                for (hands::Side side : {hands::Side::Left, hands::Side::Right}) {
                    auto* pst = activePistol(side);
                    if (!pst || pst->cylinder_open || pst->free_riposte_ready) continue;
                    const float dist = iron::length(b.pos - q3.hand(side).pose.p);
                    if (dist <= kBoltCatchRadiusM + b.radius) {
                        b.caught_by_pistol = true;
                        b.active = false;
                        pst->addRoundFromBoltCatch(b.ammo);
                        pst->free_riposte_ready = true;
                        total_bolt_catches += 1;
                        q3.haptics.emit(side, 0.80f, 0.06f, 260.f, "bolt_catch");
                        addStyle(MoveKind::PistolRiposte, equippedWeapon(side), 75.f);
                        addAscension(11.f);
                        pushEvent(CombatEventKind::BoltCatch, "+BOLT CATCH", b.source_slot, equippedWeapon(side), 1.f);
                        caught = true;
                        break;
                    }
                }
                if (caught) continue;
            }

            // 3. Sword Royal Guard against incoming bolt within 100 ms (blade meets bolt path)
            const float tti = b.timeToPoint(head_world_pos);
            if (tti <= kRoyalGuardWindowS) {
                bool guarded = false;
                for (hands::Side side : {hands::Side::Right, hands::Side::Left}) {
                    if (iron::length(b.pos - q3.hand(side).pose.p) <= 0.36f &&
                        (isSwordGuardPresented(side, {0.f, 1.f, 0.f}) ||
                         isSwordGuardPresented(side, {1.f, 0.f, 0.f}))) {
                        b.deflected_by_royal_guard = true;
                        b.active = false;
                        bankRoyalGuard(side, b.source_slot, equippedWeapon(side));
                        guarded = true;
                        break;
                    }
                }
                if (guarded) continue;
            }

            // 4. Impact with player head/torso
            if (iron::length(b.pos - head_world_pos) <= 0.24f + b.radius) {
                b.active = false;
                applyPlayerDamage(b.damage, b.source_slot);
                continue;
            }

            // Retire out-of-range bolts
            if (iron::length(b.pos - head_world_pos) > 12.f) {
                b.active = false;
            }
        }
    }

    void processWeaponActions(float dt, iron::Vec3 head_world_pos) {
        const int target_idx = selectTargetEnemy();

        for (hands::Side side : {hands::Side::Right, hands::Side::Left}) {
            const int w_idx = equippedWeapon(side);
            if (w_idx < 0 || w_idx >= static_cast<int>(kRosterCount)) continue;
            const auto& spec = kRoster24[static_cast<size_t>(w_idx)];
            const auto& h = q3.hand(side);

            if (!h.cut_qualified) {
                cut_consumed[static_cast<size_t>(side)] = false;
            }

            switch (spec.weapon_class) {
                case WeaponClass::Sword:
                    processSword(side, w_idx, spec, h, target_idx);
                    break;
                case WeaponClass::Pistol:
                    processPistol(side, w_idx, spec, target_idx);
                    break;
                case WeaponClass::Polearm:
                    if (side == q3.rig.primary_hand) {
                        processPolearm(side, w_idx, spec, h, target_idx);
                    }
                    break;
                case WeaponClass::Rifle:
                    if (side == q3.rig.primary_hand) {
                        processRifle(dt, side, w_idx, spec, h, head_world_pos, target_idx);
                    }
                    break;
            }
        }
    }

    void processSword(hands::Side side, int w_idx, const WeaponSpec& spec,
                      const SixDoFHandState& h, int target_idx) {
        // Exceed Edge rev: pulling Trigger at sword-cut apex
        if (q3.triggerPressedEdge(side) && (h.cut_qualified || exceed_apex_timer_s > 0.f)) {
            exceed_charges = std::min(kMaxExceedCharges, exceed_charges + 1);
            exceed_apex_timer_s = 0.f;
            exceed_revs += 1;
            q3.haptics.emit(side, 0.72f, 0.055f, 230.f, "exceed_rev");
            addStyle(MoveKind::ExceedCut, w_idx, 45.f, true);
            addAscension(8.f);
            pushEvent(CombatEventKind::ExceedRev, "+EXCEED", target_idx, w_idx,
                      static_cast<float>(exceed_charges));
        }

        // Axial Thrust (>= 9.5 cm, >= 55 ms, >= 3 samples) -> Royal Release if royal_charge > 0!
        if (h.thrust_qualified && target_idx >= 0) {
            auto& e = enemies[static_cast<size_t>(target_idx)];
            if (royal_charge > 0) {
                spendRoyalRelease(e, side, w_idx, spec.base_damage * 1.25f);
            } else {
                const float dmg = spec.base_damage * (spec.per_weapon_trait == WeaponTrait::NeedleThrust ? 1.25f : 1.05f);
                applyEnemyHit(e, dmg, spec.guard_pressure * 0.9f, w_idx);
                q3.haptics.emit(side, 0.60f, 0.045f, 210.f, "sword_thrust");
                addStyle(MoveKind::SwordThrust, w_idx, 44.f);
                addAscension(7.f);
                pushEvent(CombatEventKind::SwordThrust, "+THRUST", target_idx, w_idx, dmg);
            }
        }

        // Deliberate 6DoF Cut (>= 95 ms, min_cut_travel_m, coherent travel)
        if (h.cut_qualified && !cut_consumed[static_cast<size_t>(side)]) {
            cut_consumed[static_cast<size_t>(side)] = true;
            exceed_apex_timer_s = kExceedApexWindowS;

            if (target_idx >= 0) {
                auto& e = enemies[static_cast<size_t>(target_idx)];
                bool used_exceed = false;
                float dmg = spec.base_damage;
                float grd = spec.guard_pressure;
                if (exceed_charges > 0) {
                    exceed_charges -= 1;
                    exceed_cuts_landed += 1;
                    used_exceed = true;
                    dmg *= kExceedDamageMult;
                    grd += 18.f;
                }

                // Upward Launcher cut against guard-broken or Witch-Time-exposed enemy
                if (h.cut_dir.y >= 0.45f && !e.airborne && (e.guard_broken || witchTimeActive())) {
                    launchEnemy(e, MoveKind::SwordLauncher, w_idx, side, dmg, grd);
                } else if (e.airborne) {
                    // Aerial Rave extension
                    e.air_vel_y = std::max(e.air_vel_y + 1.5f, kAerialMeleeLiftVelY);
                    e.altitude_m = std::clamp(e.altitude_m + 0.16f, 0.30f, kMaxAirAltitudeM);
                    e.juggle_hits += 1;
                    total_juggle_hits += 1;
                    applyEnemyHit(e, dmg * 1.15f, grd, w_idx);
                    q3.haptics.emit(side, 0.70f, 0.05f, 220.f, used_exceed ? "exceed_cut" : "aerial_rave");
                    addStyle(MoveKind::AerialRave, w_idx, used_exceed ? 72.f : 55.f);
                    addAscension(9.f);
                    pushEvent(CombatEventKind::AerialRave, used_exceed ? "+EXCEED AERIAL" : "+AERIAL RAVE",
                              target_idx, w_idx, dmg * 1.15f);
                } else {
                    applyEnemyHit(e, dmg, grd, w_idx);
                    q3.haptics.emit(side, used_exceed ? 0.85f : 0.55f, 0.05f, used_exceed ? 190.f : 200.f,
                                    used_exceed ? "exceed_cut" : "sword_cut");
                    addStyle(used_exceed ? MoveKind::ExceedCut : MoveKind::SwordCut,
                             w_idx, used_exceed ? 62.f : 38.f);
                    addAscension(used_exceed ? 10.f : 6.f);
                    pushEvent(used_exceed ? CombatEventKind::ExceedCut : CombatEventKind::SwordCut,
                              used_exceed ? "+EXCEED CUT" : "+CUT", target_idx, w_idx, dmg);
                }
            }
        }
    }

    void processPistol(hands::Side side, int w_idx, const WeaponSpec& spec, int target_idx) {
        auto* pst = activePistol(side);
        if (!pst) return;
        if (!q3.triggerPressedEdge(side)) return;
        if (pst->cylinder_open) return;

        // Free Riposte from Bolt Catch consumes 0 cylinder rounds!
        if (pst->free_riposte_ready) {
            pst->free_riposte_ready = false;
            total_free_ripostes += 1;
            const auto mods = ammoModifiers(pst->selected_ammo);
            const float dmg = spec.base_damage * 1.65f * mods.damage_mult;
            if (target_idx >= 0) {
                auto& e = enemies[static_cast<size_t>(target_idx)];
                applyEnemyHit(e, dmg, spec.guard_pressure * 1.5f * mods.guard_mult, w_idx);
                e.staggered = true;
                e.stagger_timer_s = 2.5f;
                if (e.airborne) {
                    e.air_vel_y = std::max(e.air_vel_y + 1.6f, kJuggleLiftVelY + mods.juggle_lift_bonus);
                    e.juggle_hits += 1;
                    total_juggle_hits += 1;
                }
            }
            q3.haptics.emit(side, 0.85f, 0.06f, 250.f, "free_riposte");
            addStyle(MoveKind::PistolRiposte, w_idx, 80.f);
            addAscension(11.f);
            pushEvent(CombatEventKind::FreeRiposte, "+FREE RIPOSTE", target_idx, w_idx, dmg);
            return;
        }

        // Standard cylinder shot (preserves remaining chambers)
        const auto fired_ammo = pst->consumeBarrelRound();
        if (!fired_ammo) {
            q3.haptics.emitCylinderClick(side, 0.4f); // dry click
            return;
        }
        const auto mods = ammoModifiers(*fired_ammo);
        const float dmg = spec.base_damage * mods.damage_mult;
        const float grd = spec.guard_pressure * mods.guard_mult;

        if (target_idx >= 0) {
            auto& e = enemies[static_cast<size_t>(target_idx)];
            applyEnemyHit(e, dmg, grd, w_idx);
            if (e.airborne && e.alive()) {
                // Air-Juggle shot sustains airborne height & climbs Style rank!
                e.air_vel_y = std::max(e.air_vel_y + 1.4f, kJuggleLiftVelY + mods.juggle_lift_bonus);
                e.altitude_m = std::clamp(e.altitude_m + 0.14f, 0.28f, kMaxAirAltitudeM);
                e.juggle_hits += 1;
                total_juggle_hits += 1;
                q3.haptics.emit(side, 0.62f, 0.035f, 240.f, "air_juggle");
                addStyle(MoveKind::PistolJuggle, w_idx, 46.f);
                addAscension(6.f);
                pushEvent(CombatEventKind::AirJuggle, "+AIR JUGGLE", target_idx, w_idx, e.altitude_m);
                return;
            }
        }
        q3.haptics.emit(side, 0.55f, 0.035f, 230.f, "pistol_shot");
        addStyle(MoveKind::PistolShot, w_idx, 30.f);
        addAscension(4.f);
        pushEvent(CombatEventKind::PistolShot, "+SHOT", target_idx, w_idx, dmg);
    }

    void processPolearm(hands::Side side, int w_idx, const WeaponSpec& spec,
                        const SixDoFHandState& h, int target_idx) {
        // Strict 2H brace enforcement
        if (!q3.twoHandedBraced()) {
            if (h.cut_qualified && !cut_consumed[static_cast<size_t>(side)]) {
                cut_consumed[static_cast<size_t>(side)] = true;
                unbraced_rejections += 1;
            }
            if (h.thrust_qualified) {
                unbraced_rejections += 1;
            }
            return;
        }

        // Mode 3 active (front pinwheel spin) -> projectile-only; no enemy melee damage
        if (polearm_spin.shield) {
            return;
        }

        // Axial thrust while braced -> Royal Release if royal_charge > 0
        if (h.thrust_qualified && target_idx >= 0) {
            auto& e = enemies[static_cast<size_t>(target_idx)];
            if (royal_charge > 0) {
                spendRoyalRelease(e, side, w_idx, spec.base_damage * 1.2f);
                return;
            }
        }

        // Mode 1: Braced fluid cut / upward launcher (only when NOT winding a spin)
        if (h.cut_qualified && !cut_consumed[static_cast<size_t>(side)] && !polearm_spin.winding) {
            cut_consumed[static_cast<size_t>(side)] = true;
            if (target_idx >= 0) {
                auto& e = enemies[static_cast<size_t>(target_idx)];
                if (h.cut_dir.y >= 0.40f && !e.airborne && (e.guard_broken || witchTimeActive())) {
                    launchEnemy(e, MoveKind::PolearmLauncher, w_idx, side, spec.base_damage, spec.guard_pressure);
                } else {
                    applyEnemyHit(e, spec.base_damage, spec.guard_pressure, w_idx);
                    q3.haptics.emit(side, 0.72f, 0.06f, 175.f, "polearm_cut");
                    addStyle(MoveKind::PolearmCut, w_idx, 48.f);
                    addAscension(8.f);
                    pushEvent(CombatEventKind::PolearmCut, "+POLEARM CUT", target_idx, w_idx, spec.base_damage);
                }
            }
        }
    }

    void processRifle(float dt, hands::Side side, int w_idx, const WeaponSpec& spec,
                      const SixDoFHandState& h, iron::Vec3 head_world_pos, int target_idx) {
        auto* rf = activeRifle(side);
        if (!rf) return;

        // Release gate clears only when Trigger is genuinely released
        if (q3.triggerReleasedEdge(side)) {
            rf->must_release_trigger_to_fire = false;
        }

        // Strict foregrip brace enforcement
        if (!q3.twoHandedBraced()) {
            if (q3.triggerPressedEdge(side)) {
                unbraced_rejections += 1;
            }
            rf->lever_gesture = {};
            return;
        }

        // Manual RifleLeverGesture while Trigger is held and chamber is empty
        if (h.trigger_held && !rf->chambered.has_value()) {
            const bool cycled = rf->lever_gesture.sample(
                h.pose,
                head_world_pos,
                dt,
                h.trigger_held,
                rf->chambered.has_value(),
                q3.bracePair(),
                h.pose.q);
            if (cycled && rf->chamberFromMagazine()) {
                rifle_lever_cycles += 1;
                q3.haptics.emitLeverSnap(side, 1.f);
                addStyle(MoveKind::RifleShot, w_idx, 35.f, true);
                addAscension(6.f);
                pushEvent(CombatEventKind::LeverSnap, "+LEVER SNAP", target_idx, w_idx,
                          static_cast<float>(rf->totalRounds()));
            }
            return;
        }

        // Firing requires fresh Trigger press AND release gate satisfied
        if (q3.triggerPressedEdge(side)) {
            if (rf->must_release_trigger_to_fire) {
                trigger_gate_rejections += 1;
                return;
            }
            if (!rf->chambered.has_value()) {
                q3.haptics.emitCylinderClick(side, 0.4f);
                return;
            }
            const vesper::Ammo fired = *rf->chambered;
            rf->chambered.reset();
            const auto mods = ammoModifiers(fired);
            const float dmg = spec.base_damage * mods.damage_mult;
            const float grd = spec.guard_pressure * mods.guard_mult;

            if (target_idx >= 0) {
                auto& e = enemies[static_cast<size_t>(target_idx)];
                if (royal_charge > 0) {
                    spendRoyalRelease(e, side, w_idx, dmg);
                    return;
                }
                applyEnemyHit(e, dmg, grd, w_idx);
            }
            q3.haptics.emit(side, 0.90f, 0.08f, 150.f, "rifle_shot");
            addStyle(MoveKind::RifleShot, w_idx, 60.f);
            addAscension(10.f);
            pushEvent(CombatEventKind::RifleShot, "+RIFLE SHOT", target_idx, w_idx, dmg);
        }
    }
};

} // namespace vesper::vr::combat_iter::iter09
