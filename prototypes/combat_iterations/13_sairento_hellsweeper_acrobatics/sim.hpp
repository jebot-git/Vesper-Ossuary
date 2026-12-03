// Iteration 13 — Vesper Valkyrie (Sairento VR x Hellsweeper VR Acrobatic Combat & Movement)
// Combines:
//   1. Real PlayspaceLocomotion (clearWalkingRoom, kAllowStickLocomotion == false) with
//      acrobatic stage-pose arcs: Banked Wall-Run (<= 22 deg roll, |x| <= 0.80 m),
//      cross-aisle Wall-Kick Ricochet, Physical Crouch-Slide (head.y <= 1.15 m + >= 22 cm
//      lunge), Upright Vault, and Crest Inversion (<= 2.32 m vault ceiling, 1.60x aerial
//      damage, exact 0.0000 m STAGE anchor landing).
//   2. Apex 0.25x Bullet-Time driven by Focus Energy (refilled by aerial kills, parries,
//      and slide evasions) and strict frameChange() invariance (0.000 m/s false velocity
//      and 0 false cuts/thrusts/spins for stationary STAGE hands).
//   3. Hellsweeper Hybrid Combat: +PARRY SLINGSHOT (60 ms hitstop, Focus refill, chains
//      directly into a fresh Wall-Kick Ricochet, "parry_clang" haptic), Mid-Air 1H Sword
//      Throw & Telekinetic Recall ("recall_snap" haptic), and Free-Hand Aerial 3D Rune
//      Casting (Ignis / Fulmen / Vespera, "rune_complete" haptic).
//   4. Strict Quest 3 Touch Plus controls and all 4 Vesper weapon rules across 24/24
//      kRoster24 Infirmary Relic weapons.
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

namespace vesper::vr::combat_iter::iter13 {

static_assert(!quest3::TouchPlusInput::kAllowStickLocomotion,
              "Iteration 13 strictly forbids thumbstick locomotion.");
static_assert(kRosterCount == 24,
              "Iteration 13 requires the complete 24-weapon Infirmary Relic roster.");

// ---------------------------------------------------------------------------
// 1. Core Constants & Enums
// ---------------------------------------------------------------------------

inline constexpr float kAisleHalfWidthM       = 1.00f; // 2.0 m ossuary aisle
inline constexpr float kWallRunMaxAbsXM       = 0.80f; // strict lateral corridor bound
inline constexpr float kWallTriggerMinAbsXM   = 0.30f; // stepping/leaning near aisle wall
inline constexpr float kWallRunMaxRollDeg     = 22.0f; // strict bank roll ceiling
inline constexpr float kVaultCeilingHeadYM    = 2.32f; // strict world head height ceiling
inline constexpr float kBulletTimeScale       = 0.25f; // apex / slide bullet-time dilation
inline constexpr float kCrestDamageMult       = 1.60f; // Crest Inversion aerial multiplier
inline constexpr float kHitstopDurationS      = 0.060f;
inline constexpr float kFocusMax              = 100.0f;
inline constexpr float kFocusDrainPerS        = 28.0f;
inline constexpr float kFocusRefillParry      = 30.0f;
inline constexpr float kFocusRefillKill       = 35.0f;
inline constexpr float kFocusRefillSlide      = 15.0f;
inline constexpr float kSwordThrowMinSpeedMps = 0.85f;
inline constexpr float kSwordThrowSpeedMps    = 14.0f;
inline constexpr float kWallRunDurationS      = 0.85f;
inline constexpr float kWallKickDurationS     = 0.90f;
inline constexpr float kCrouchSlideDurationS  = 0.80f;
inline constexpr float kUprightVaultDurationS = 0.85f;
inline constexpr float kCrestInvertDurationS  = 0.95f;
inline constexpr float kRadToDeg              = 180.0f / iron::pi;
inline constexpr float kDegToRad              = iron::pi / 180.0f;

enum class AcroState : uint8_t {
    Grounded = 0,
    WallRun = 1,
    WallKickRicochet = 2,
    CrouchSlide = 3,
    UprightVault = 4,
    CrestInversion = 5,
};

inline constexpr std::string_view acroStateName(AcroState s) noexcept {
    switch (s) {
        case AcroState::Grounded:         return "grounded";
        case AcroState::WallRun:          return "wall_run";
        case AcroState::WallKickRicochet: return "wall_kick_ricochet";
        case AcroState::CrouchSlide:      return "crouch_slide";
        case AcroState::UprightVault:     return "upright_vault";
        case AcroState::CrestInversion:   return "crest_inversion";
    }
    return "unknown";
}

enum class ResidentSlot : uint8_t {
    Lead = 0,
    FlankerL = 1,
    FlankerR = 2,
    Count = 3,
};

enum class RuneType : uint8_t {
    None = 0,
    Ignis = 1,
    Fulmen = 2,
    Vespera = 3,
};

inline constexpr std::string_view runeName(RuneType r) noexcept {
    switch (r) {
        case RuneType::None:    return "none";
        case RuneType::Ignis:   return "ignis";
        case RuneType::Fulmen:  return "fulmen";
        case RuneType::Vespera: return "vespera";
    }
    return "none";
}

// ---------------------------------------------------------------------------
// 2. Per-Weapon Trait Modifiers Across All 24 Infirmary Relics
// ---------------------------------------------------------------------------

struct TraitModifiers {
    float damage_mult = 1.0f;
    float guard_mult = 1.0f;
    float posture_mult = 1.0f;
    float parry_window_bonus_s = 0.0f;
    float aerial_bonus_mult = 1.0f;
    float throw_speed_mult = 1.0f;
    float spin_radius_bonus_m = 0.0f;
};

inline constexpr TraitModifiers traitModifiersFor(const WeaponSpec& w) noexcept {
    TraitModifiers m{};
    switch (w.per_weapon_trait) {
        // 6 Swords
        case WeaponTrait::NeedleThrust:      m.aerial_bonus_mult = 1.15f; m.parry_window_bonus_s = 0.025f; break;
        case WeaponTrait::CenserTaper:       m.damage_mult = 1.10f; m.guard_mult = 1.10f; break;
        case WeaponTrait::CrescentHook:      m.guard_mult = 1.30f; break;
        case WeaponTrait::BelliedCut:        m.damage_mult = 1.08f; m.parry_window_bonus_s = 0.015f; break;
        case WeaponTrait::SerratedBleed:     m.damage_mult = 1.12f; m.posture_mult = 1.15f; break;
        case WeaponTrait::QuickParryDagger:  m.parry_window_bonus_s = 0.035f; m.throw_speed_mult = 1.25f; break;
        // 6 Polearms
        case WeaponTrait::LongReachPike:     m.aerial_bonus_mult = 1.10f; m.spin_radius_bonus_m = 0.08f; break;
        case WeaponTrait::HookedScythe:      m.guard_mult = 1.25f; break;
        case WeaponTrait::TwinBladeSpin:     m.spin_radius_bonus_m = 0.16f; break;
        case WeaponTrait::CrookSnare:        m.guard_mult = 1.30f; m.posture_mult = 1.20f; break;
        case WeaponTrait::ShearCleaver:      m.damage_mult = 1.18f; m.posture_mult = 1.25f; break;
        case WeaponTrait::ArmorChisel:       m.posture_mult = 1.30f; m.aerial_bonus_mult = 1.12f; break;
        // 6 Pistols
        case WeaponTrait::BalancedSix:       m.parry_window_bonus_s = 0.015f; break;
        case WeaponTrait::TenRoundDrum:      m.guard_mult = 1.05f; break;
        case WeaponTrait::QuadMagnum:        m.damage_mult = 1.22f; m.posture_mult = 1.30f; break;
        case WeaponTrait::CompassSight:      m.aerial_bonus_mult = 1.20f; break;
        case WeaponTrait::SootScatter:       m.guard_mult = 1.20f; m.posture_mult = 1.15f; break;
        case WeaponTrait::TwelveFanFire:     m.damage_mult = 0.95f; m.aerial_bonus_mult = 1.10f; break;
        // 6 Lever Rifles
        case WeaponTrait::HeavyBlunderLance: m.guard_mult = 1.25f; m.posture_mult = 1.25f; break;
        case WeaponTrait::FrostLodestone:    m.aerial_bonus_mult = 1.12f; break;
        case WeaponTrait::CrankVolley:       m.damage_mult = 1.15f; m.posture_mult = 1.30f; break;
        case WeaponTrait::OraclePierce:      m.damage_mult = 1.20f; m.aerial_bonus_mult = 1.18f; break;
        case WeaponTrait::CompactCarbine:    m.parry_window_bonus_s = 0.015f; m.aerial_bonus_mult = 1.08f; break;
        case WeaponTrait::TriuneHarpoon:     m.damage_mult = 1.14f; m.aerial_bonus_mult = 1.22f; break;
    }
    return m;
}

inline constexpr float ammoDamageMult(vesper::Ammo a) noexcept {
    switch (a) {
        case vesper::Ammo::Plain:  return 1.00f;
        case vesper::Ammo::Heavy:  return 1.25f;
        case vesper::Ammo::Cinder: return 1.15f;
        case vesper::Ammo::Bile:   return 1.10f;
        case vesper::Ammo::Aether: return 1.20f;
    }
    return 1.0f;
}

inline constexpr float ammoGuardMult(vesper::Ammo a) noexcept {
    switch (a) {
        case vesper::Ammo::Plain:  return 1.00f;
        case vesper::Ammo::Heavy:  return 1.40f;
        case vesper::Ammo::Cinder: return 1.10f;
        case vesper::Ammo::Bile:   return 1.20f;
        case vesper::Ammo::Aether: return 1.35f;
    }
    return 1.0f;
}

inline constexpr vesper::Ammo nextAmmo(vesper::Ammo a) noexcept {
    const int n = (static_cast<int>(a) + 1) % 5;
    return static_cast<vesper::Ammo>(n);
}

// ---------------------------------------------------------------------------
// 3. Weapon Mechanism States (Pistols, Lever Rifles, Thrown Swords, Runes)
// ---------------------------------------------------------------------------

struct PistolCylinder {
    int capacity = 6;
    int index = 0;
    bool cylinder_open = false;
    bool free_riposte_ready = false;
    vesper::Ammo free_riposte_ammo = vesper::Ammo::Aether;
    std::vector<std::optional<vesper::Ammo>> chambers{};

    void configure(int cap, vesper::Ammo initial_fill = vesper::Ammo::Plain) {
        capacity = std::max(1, cap);
        index = 0;
        cylinder_open = false;
        free_riposte_ready = false;
        chambers.assign(static_cast<size_t>(capacity), initial_fill);
    }

    int loadedCount() const noexcept {
        int n = 0;
        for (const auto& c : chambers) {
            if (c.has_value()) ++n;
        }
        return n;
    }

    bool toggleCylinder() noexcept {
        // Opening or closing strictly preserves every loaded chamber.
        cylinder_open = !cylinder_open;
        return cylinder_open;
    }

    bool loadRound(vesper::Ammo ammo) noexcept {
        if (!cylinder_open || chambers.empty()) return false;
        for (int offset = 0; offset < capacity; ++offset) {
            const int slot = vesper::vr::pistol::loadSlot(index, false, offset, capacity);
            auto& ch = chambers[static_cast<size_t>(slot)];
            if (!ch.has_value()) {
                ch = ammo;
                return true;
            }
        }
        return false;
    }

    std::optional<vesper::Ammo> fireRound(bool& used_free_riposte) noexcept {
        used_free_riposte = false;
        if (free_riposte_ready) {
            free_riposte_ready = false;
            used_free_riposte = true;
            return free_riposte_ammo;
        }
        if (cylinder_open || chambers.empty()) return std::nullopt;
        const int slot = vesper::vr::pistol::headSlot(index, false, capacity);
        auto& ch = chambers[static_cast<size_t>(slot)];
        index = (index + 1) % capacity;
        if (!ch.has_value()) return std::nullopt;
        const auto fired = *ch;
        ch.reset();
        return fired;
    }
};

struct LeverRifleState {
    int capacity = 5;
    std::optional<vesper::Ammo> chambered{};
    std::vector<vesper::Ammo> magazine{};
    vesper::vr::RifleLeverGesture lever_gesture{};
    bool release_gate_locked = false;

    void configure(int cap, vesper::Ammo initial_fill = vesper::Ammo::Plain) {
        capacity = std::max(1, cap);
        chambered = initial_fill;
        magazine.assign(static_cast<size_t>(std::max(0, capacity - 1)), initial_fill);
        lever_gesture = {};
        release_gate_locked = false;
    }

    int totalRounds() const noexcept {
        return (chambered.has_value() ? 1 : 0) + static_cast<int>(magazine.size());
    }

    bool loadSidePort(vesper::Ammo ammo) {
        if (totalRounds() >= capacity) return false;
        magazine.push_back(ammo);
        return true;
    }

    bool cycleFromMagazine() noexcept {
        if (chambered.has_value() || magazine.empty()) return false;
        chambered = magazine.front();
        magazine.erase(magazine.begin());
        release_gate_locked = true;
        return true;
    }
};

struct ThrownSword {
    bool active = false;
    bool embedded = false;
    int weapon_index = -1;
    int embedded_resident = -1;
    bool crest_bonus = false;
    RuneType imbue = RuneType::None;
    iron::Vec3 pos{};
    iron::Vec3 vel{};
    float spin_rad = 0.f;
    float flight_s = 0.f;
};

struct RuneTracer {
    bool tracing = false;
    bool cast_this_hold = false;
    iron::Vec3 start_stage_pos{};
    iron::Vec3 prev_stage_pos{};
    float path_len_m = 0.f;
    float abs_dx_total = 0.f;
    float seg_dx = 0.f;
    int last_x_sign = 0;
    int x_reversals = 0;
    RuneType last_cast = RuneType::None;

    void reset() noexcept {
        tracing = false;
        cast_this_hold = false;
        path_len_m = 0.f;
        abs_dx_total = 0.f;
        seg_dx = 0.f;
        last_x_sign = 0;
        x_reversals = 0;
    }
};

// ---------------------------------------------------------------------------
// 4. Dungeon Residents, Projectiles & Combat Event Log
// ---------------------------------------------------------------------------

struct Resident {
    ResidentSlot slot = ResidentSlot::Lead;
    std::string_view name{};
    iron::Vec3 pos{0.f, 0.f, -2.0f};
    float bearing_deg = 0.f;
    float hp = 150.f;
    float max_hp = 150.f;
    float guard = 100.f;
    float max_guard = 100.f;
    bool alive = true;
    bool guard_broken = false;
    float burn_s = 0.f;
    float shock_s = 0.f;
    float chill_s = 0.f;

    // Active melee attack state
    bool active_attack = false;
    bool high_sweep = false;
    float attack_elapsed_s = 0.f;
    float attack_telegraph_s = 0.85f;
    float attack_damage = 18.f;
    bool attack_resolved = false;

    float timeToImpactS() const noexcept {
        if (!active_attack || attack_resolved) return 999.f;
        return std::max(0.f, attack_telegraph_s - attack_elapsed_s);
    }
};

struct IncomingProjectile {
    ResidentSlot source = ResidentSlot::FlankerR;
    iron::Vec3 pos{};
    iron::Vec3 prev_pos{};
    iron::Vec3 vel{};
    float radius_m = 0.14f;
    float damage = 14.f;
    vesper::Ammo ammo = vesper::Ammo::Aether;
    bool active = true;
    bool marked_catchable = true;
    bool high_trajectory = false;
    bool deflected = false;
    bool caught_by_pistol = false;
    bool evaded_by_slide = false;
};

struct CombatEvent {
    float sim_time_s = 0.f;
    std::string_view tag{};
    float value = 0.f;
};

// ---------------------------------------------------------------------------
// 5. Iteration 13 Simulation: VesperValkyrieSim
// ---------------------------------------------------------------------------

struct VesperValkyrieSim {
    quest3::Quest3Rig q3{};
    PlayspaceLocomotion locomotion{};
    vesper::vr::PolearmSpin polearm_spin{};

    std::array<PistolCylinder, 2> pistols{};
    std::array<LeverRifleState, 2> rifles{};
    std::array<ThrownSword, 2> thrown_swords{};
    std::array<RuneTracer, 2> runes{};
    std::array<RuneType, 2> weapon_imbue{RuneType::None, RuneType::None};
    std::array<int, 2> imbue_charges{0, 0};

    std::array<Resident, static_cast<size_t>(ResidentSlot::Count)> residents{};
    std::vector<IncomingProjectile> projectiles{};
    std::vector<CombatEvent> events{};

    // Acrobatic state & telemetry
    AcroState acro_state = AcroState::Grounded;
    int wall_side = 0; // -1 = left ossuary wall, +1 = right ossuary wall
    float acro_elapsed_s = 0.f;
    float acro_duration_s = 0.f;
    float acro_start_x = 0.f;
    float acro_target_x = 0.f;
    float bank_roll_deg = 0.f;
    float crest_pitch_deg = 0.f;
    float max_observed_head_y_m = 0.f;
    float max_observed_abs_roll_deg = 0.f;
    float max_observed_wall_abs_x_m = 0.f;

    // Bullet-time & Focus Energy
    float focus_energy = kFocusMax;
    bool bullet_time_active = false;
    float hitstop_s = 0.f;

    // Player stats & counters
    float real_time_s = 0.f;
    float world_time_s = 0.f;
    float player_hp = 100.f;
    float player_max_hp = 100.f;
    float head_yaw_rad = 0.f;
    vesper::Ammo selected_ammo = vesper::Ammo::Plain;

    int wall_runs_started = 0;
    int wall_kicks_started = 0;
    int crouch_slides_started = 0;
    int upright_vaults_started = 0;
    int crest_inversions_started = 0;
    int crest_landings_completed = 0;
    int slides_evaded_attacks = 0;
    int projectiles_evaded_by_slide = 0;
    int parry_slingshot_count = 0;
    int aerial_kills = 0;
    int crest_shots = 0;
    int apex_slashes = 0;
    int sword_throws = 0;
    int sword_throw_hits = 0;
    int sword_recalls = 0;
    int ignis_casts = 0;
    int fulmen_casts = 0;
    int vespera_casts = 0;
    int pistol_shots_fired = 0;
    int free_ripostes_fired = 0;
    int polearm_mode1_cleaves = 0;
    int polearm_mode2_sweeps = 0;
    int polearm_mode3_deflects = 0;
    int rifle_shots_fired = 0;
    int rifle_lever_cycles = 0;
    int unbraced_rejections = 0;
    int release_gate_blocks = 0;
    int melee_hits_landed = 0;

    bool reset(const PhysicalRoom& room,
               dungeon::Playspace stage,
               iron::Vec3 start_head = {0.f, 1.66f, 0.f},
               float clearance = 0.12f) {
        q3 = {};
        polearm_spin = {};
        thrown_swords = {};
        runes = {};
        weapon_imbue = {RuneType::None, RuneType::None};
        imbue_charges = {0, 0};
        projectiles.clear();
        events.clear();

        if (!locomotion.configure(room, stage, start_head, clearance)) {
            return false;
        }
        locomotion.setNeutralAnchor(start_head, 0.f);

        acro_state = AcroState::Grounded;
        wall_side = 0;
        acro_elapsed_s = 0.f;
        acro_duration_s = 0.f;
        acro_start_x = 0.f;
        acro_target_x = 0.f;
        bank_roll_deg = 0.f;
        crest_pitch_deg = 0.f;
        max_observed_head_y_m = start_head.y;
        max_observed_abs_roll_deg = 0.f;
        max_observed_wall_abs_x_m = 0.f;

        focus_energy = kFocusMax;
        bullet_time_active = false;
        hitstop_s = 0.f;

        real_time_s = 0.f;
        world_time_s = 0.f;
        player_hp = player_max_hp = 100.f;
        head_yaw_rad = 0.f;
        selected_ammo = vesper::Ammo::Plain;

        wall_runs_started = 0;
        wall_kicks_started = 0;
        crouch_slides_started = 0;
        upright_vaults_started = 0;
        crest_inversions_started = 0;
        crest_landings_completed = 0;
        slides_evaded_attacks = 0;
        projectiles_evaded_by_slide = 0;
        parry_slingshot_count = 0;
        aerial_kills = 0;
        crest_shots = 0;
        apex_slashes = 0;
        sword_throws = 0;
        sword_throw_hits = 0;
        sword_recalls = 0;
        ignis_casts = 0;
        fulmen_casts = 0;
        vespera_casts = 0;
        pistol_shots_fired = 0;
        free_ripostes_fired = 0;
        polearm_mode1_cleaves = 0;
        polearm_mode2_sweeps = 0;
        polearm_mode3_deflects = 0;
        rifle_shots_fired = 0;
        rifle_lever_cycles = 0;
        unbraced_rejections = 0;
        release_gate_blocks = 0;
        melee_hits_landed = 0;

        // Default 3 ossuary residents along the 2.0 m aisle & flanking bays
        residents[0] = Resident{ResidentSlot::Lead, "ossuary_sovereign", {0.00f, 0.f, -2.05f}, 0.f, 180.f, 180.f, 100.f, 100.f};
        residents[1] = Resident{ResidentSlot::FlankerL, "crest_stalker", {-0.85f, 0.f, -1.75f}, -28.f, 130.f, 130.f, 80.f, 80.f};
        residents[2] = Resident{ResidentSlot::FlankerR, "reliquary_seraph", {0.85f, 0.f, -1.75f}, 28.f, 130.f, 130.f, 80.f, 80.f};

        // Default loadout: Right = hourhand_rapier (0), Left = condemned_visage (14)
        equipWeapon(hands::Side::Right, 0);
        equipWeapon(hands::Side::Left, 14);
        q3.setHolsterWeapon(quest3::Q3HolsterSlot::LeftHip, 5);    // vestry_shard
        q3.setHolsterWeapon(quest3::Q3HolsterSlot::RightHip, 12);  // baroness_glass
        q3.setHolsterWeapon(quest3::Q3HolsterSlot::ChestLeft, 10); // sunken_abbot
        q3.setHolsterWeapon(quest3::Q3HolsterSlot::ChestRight, 23);// triune_obelisk
        return true;
    }

    bool isAirborne() const noexcept {
        return acro_state == AcroState::WallRun ||
               acro_state == AcroState::WallKickRicochet ||
               acro_state == AcroState::UprightVault ||
               acro_state == AcroState::CrestInversion;
    }

    bool isAcrobatic() const noexcept {
        return acro_state != AcroState::Grounded;
    }

    float timeScale() const noexcept {
        if (hitstop_s > 0.f) return 0.0f;
        return bullet_time_active ? kBulletTimeScale : 1.0f;
    }

    float aerialDamageMultiplier() const noexcept {
        return (acro_state == AcroState::CrestInversion) ? kCrestDamageMult : 1.0f;
    }

    void equipWeapon(hands::Side side, int weapon_index) {
        const size_t idx = static_cast<size_t>(side);
        q3.equipWeapon(side, weapon_index);
        runes[idx].reset();
        if (weapon_index >= 0 && weapon_index < static_cast<int>(kRosterCount)) {
            const auto& w = kRoster24[static_cast<size_t>(weapon_index)];
            if (w.weapon_class == WeaponClass::Pistol) {
                pistols[idx].configure(w.capacity, selected_ammo);
            } else if (w.weapon_class == WeaponClass::Rifle) {
                rifles[idx].configure(w.capacity, selected_ammo);
            }
            if (isTwoHanded(w.weapon_class)) {
                q3.rig.primary_hand = side;
            }
        }
    }

    bool loadPistolRound(hands::Side side) noexcept {
        const auto& h = q3.hand(side);
        if (h.equipped_weapon < 0) return false;
        if (kRoster24[static_cast<size_t>(h.equipped_weapon)].weapon_class != WeaponClass::Pistol) {
            return false;
        }
        const bool ok = pistols[static_cast<size_t>(side)].loadRound(selected_ammo);
        if (ok) q3.haptics.emitCylinderClick(side, 0.8f);
        return ok;
    }

    bool loadRifleRound(hands::Side side) {
        const auto& h = q3.hand(side);
        if (h.equipped_weapon < 0) return false;
        if (kRoster24[static_cast<size_t>(h.equipped_weapon)].weapon_class != WeaponClass::Rifle) {
            return false;
        }
        const bool ok = rifles[static_cast<size_t>(side)].loadSidePort(selected_ammo);
        if (ok) q3.haptics.emitCylinderClick(side, 0.9f);
        return ok;
    }

    void startResidentAttack(ResidentSlot slot, float telegraph_s, float damage, bool high_sweep) noexcept {
        auto& r = residents[static_cast<size_t>(slot)];
        if (!r.alive) return;
        r.active_attack = true;
        r.high_sweep = high_sweep;
        r.attack_elapsed_s = 0.f;
        r.attack_telegraph_s = std::max(0.25f, telegraph_s);
        r.attack_damage = std::max(1.f, damage);
        r.attack_resolved = false;
    }

    void spawnVolleyBolt(ResidentSlot source, iron::Vec3 target_pos, float speed_mps,
                         vesper::Ammo ammo, bool catchable, bool high_trajectory = false) {
        const auto& src = residents[static_cast<size_t>(source)];
        const iron::Vec3 origin{src.pos.x, high_trajectory ? 1.52f : 1.38f, src.pos.z + 0.35f};
        const iron::Vec3 dir = iron::unit(target_pos - origin, {0.f, 0.f, 1.f});
        IncomingProjectile p{};
        p.source = source;
        p.pos = origin;
        p.prev_pos = origin;
        p.vel = dir * std::max(1.5f, speed_mps);
        p.ammo = ammo;
        p.marked_catchable = catchable;
        p.high_trajectory = high_trajectory;
        projectiles.push_back(p);
    }

    // Explicit helper to launch Crest Inversion cleanly (also triggered via thumbstick_click near apex).
    void launchCrestInversion() {
        acro_state = AcroState::CrestInversion;
        acro_elapsed_s = 0.f;
        acro_duration_s = kCrestInvertDurationS;
        acro_start_x = locomotion.stage_pose.p.x;
        acro_target_x = 0.f;
        ++crest_inversions_started;
        q3.emitHaptic(hands::Side::Left, 0.65f, 0.055f, 190.f, "crest_invert");
        q3.emitHaptic(hands::Side::Right, 0.65f, 0.055f, 190.f, "crest_invert");
        pushEvent("+CREST INVERSION", kCrestDamageMult);
    }

    void step(float dt_real,
              const hands::Pose& raw_head_stage_pose,
              const quest3::TouchPlusInput& left_stage_in,
              const quest3::TouchPlusInput& right_stage_in) {
        if (dt_real <= 1e-6f || dt_real > 0.25f) return;
        real_time_s += dt_real;

        // 1. Update real room-scale PlayspaceLocomotion inside clearWalkingRoom (ZERO stick locomotion).
        locomotion.update(dt_real, raw_head_stage_pose.p);
        const iron::Vec3 clamped_head_stage = locomotion.head_stage_pos;

        // Detect thumbstick_click edge from incoming TouchPlus inputs against previous frame.
        const bool l_jump_edge = left_stage_in.thumbstickClickPressedEdge(q3.leftTouch().current);
        const bool r_jump_edge = right_stage_in.thumbstickClickPressedEdge(q3.rightTouch().current);
        const bool jump_pressed = l_jump_edge || r_jump_edge;

        // 2. Acrobatic state transitions (grounded -> wall-run / slide / vault -> wall-kick -> crest inversion).
        updateAcrobaticTransitions(jump_pressed, clamped_head_stage);

        // 3. Advance active acrobatic stage-pose arc & compute exact frameChange() delta.
        const hands::Pose next_stage_pose = advanceAcrobaticStagePose(dt_real, clamped_head_stage);
        const hands::Pose stage_delta = locomotion.setStagePose(next_stage_pose);

        // Map STAGE-local head & Touch Plus controller poses to world space.
        const hands::Pose world_head = locomotion.mapToWorld({clamped_head_stage, raw_head_stage_pose.q});
        quest3::TouchPlusInput world_left = left_stage_in;
        quest3::TouchPlusInput world_right = right_stage_in;
        world_left.pose = locomotion.mapToWorld(left_stage_in.pose);
        world_right.pose = locomotion.mapToWorld(right_stage_in.pose);

        // Record comfort/ceiling bounds telemetry.
        max_observed_head_y_m = std::max(max_observed_head_y_m, world_head.p.y);
        max_observed_abs_roll_deg = std::max(max_observed_abs_roll_deg, std::abs(bank_roll_deg));
        if (acro_state == AcroState::WallRun || acro_state == AcroState::WallKickRicochet) {
            max_observed_wall_abs_x_m = std::max(max_observed_wall_abs_x_m, std::abs(world_head.p.x));
        }

        // 4. Update Quest3Rig with stage_delta so stationary STAGE hands have 0.000 m/s false velocity.
        q3.update(dt_real, world_head, world_left, world_right, stage_delta);
        head_yaw_rad = quest3::TrackingVolume::headYaw(world_head);

        // 5. Update Bullet-Time (0.25x near apex or during Crouch-Slide) & hitstop.
        updateBulletTime(dt_real);
        if (hitstop_s > 0.f) {
            hitstop_s = std::max(0.f, hitstop_s - dt_real);
        }
        const float dt_world = dt_real * timeScale();
        world_time_s += dt_world;

        // 6. Process Quest 3 Touch Plus controls (A/X ammo cycle, B/Y holster or cylinder latch).
        processHandButtons(hands::Side::Left);
        processHandButtons(hands::Side::Right);

        // 7. Process 2H PolearmSpin (with trackingRotation = stage_pose.q for frameChange invariance).
        processPolearmModes(dt_real);

        // 8. Process 1H Sword Throw, Telekinetic Recall, Melee Cuts/Thrusts, Firearms, and 3D Runes.
        processSwordThrowAndRecall(hands::Side::Left);
        processSwordThrowAndRecall(hands::Side::Right);
        updateThrownSwords(dt_real);

        processMeleeStrikes(hands::Side::Left);
        processMeleeStrikes(hands::Side::Right);

        processFirearms(dt_real, hands::Side::Left);
        processFirearms(dt_real, hands::Side::Right);

        processRuneTracing(hands::Side::Left, left_stage_in.pose.p);
        processRuneTracing(hands::Side::Right, right_stage_in.pose.p);

        // 9. Advance residents & incoming projectiles at dt_world (0.25x during bullet-time!).
        updateResidents(dt_world);
        updateProjectiles(dt_world);
    }

private:
    void pushEvent(std::string_view tag, float value = 0.f) {
        events.push_back(CombatEvent{real_time_s, tag, value});
    }

    void addFocus(float amount) noexcept {
        focus_energy = std::clamp(focus_energy + amount, 0.f, kFocusMax);
    }

    void triggerParrySlingshot(hands::Side parry_hand) {
        hitstop_s = kHitstopDurationS;
        addFocus(kFocusRefillParry);
        ++parry_slingshot_count;
        q3.haptics.emitParryClang(parry_hand, 1.0f);
        pushEvent("+PARRY SLINGSHOT", focus_energy);

        // Chain directly into a fresh cross-aisle Wall-Kick Ricochet!
        const int next_side = (wall_side != 0) ? -wall_side
                                               : (locomotion.head_stage_pos.x >= 0.f ? -1 : 1);
        startWallKickRicochet(next_side);
    }

    void startWallRun(int side_sign) {
        acro_state = AcroState::WallRun;
        wall_side = (side_sign >= 0) ? 1 : -1;
        acro_elapsed_s = 0.f;
        acro_duration_s = kWallRunDurationS;
        acro_start_x = locomotion.stage_pose.p.x;
        acro_target_x = static_cast<float>(wall_side) * 0.55f;
        ++wall_runs_started;
        q3.emitHaptic(wall_side > 0 ? hands::Side::Right : hands::Side::Left,
                      0.55f, 0.045f, 180.f, "wall_run");
        pushEvent("+WALL RUN", static_cast<float>(wall_side));
    }

    void startWallKickRicochet(int target_side_sign) {
        acro_state = AcroState::WallKickRicochet;
        wall_side = (target_side_sign >= 0) ? 1 : -1;
        acro_elapsed_s = 0.f;
        acro_duration_s = kWallKickDurationS;
        acro_start_x = locomotion.stage_pose.p.x;
        acro_target_x = static_cast<float>(wall_side) * 0.55f;
        ++wall_kicks_started;
        q3.emitHaptic(hands::Side::Left, 0.60f, 0.040f, 200.f, "wall_kick");
        q3.emitHaptic(hands::Side::Right, 0.60f, 0.040f, 200.f, "wall_kick");
        pushEvent("+WALL-KICK RICOCHET", static_cast<float>(wall_side));
    }

    void startCrouchSlide() {
        acro_state = AcroState::CrouchSlide;
        wall_side = 0;
        acro_elapsed_s = 0.f;
        acro_duration_s = kCrouchSlideDurationS;
        acro_start_x = locomotion.stage_pose.p.x;
        acro_target_x = 0.f;
        ++crouch_slides_started;
        q3.emitHaptic(hands::Side::Left, 0.45f, 0.050f, 130.f, "slide_scrape");
        q3.emitHaptic(hands::Side::Right, 0.45f, 0.050f, 130.f, "slide_scrape");
        pushEvent("+OSSUARY SLIDE", locomotion.head_height_m);
    }

    void startUprightVault() {
        acro_state = AcroState::UprightVault;
        wall_side = 0;
        acro_elapsed_s = 0.f;
        acro_duration_s = kUprightVaultDurationS;
        acro_start_x = locomotion.stage_pose.p.x;
        acro_target_x = 0.f;
        ++upright_vaults_started;
        q3.emitHaptic(hands::Side::Right, 0.50f, 0.040f, 185.f, "vault_launch");
        pushEvent("+UPRIGHT VAULT", 1.0f);
    }

    void updateAcrobaticTransitions(bool jump_pressed, iron::Vec3 clamped_head_stage) {
        if (acro_state == AcroState::Grounded) {
            // Physical crouch (<= 1.15 m) + forward lunge (>= 22 cm) -> Ossuary Crouch-Slide
            if (locomotion.crouched && locomotion.forward_lunge_active) {
                startCrouchSlide();
                return;
            }
            if (jump_pressed) {
                const bool near_wall = std::abs(clamped_head_stage.x) >= kWallTriggerMinAbsXM ||
                                       locomotion.dodge_lean_active;
                if (near_wall) {
                    const int side = (clamped_head_stage.x != 0.f)
                                         ? (clamped_head_stage.x > 0.f ? 1 : -1)
                                         : (locomotion.dodge_lean_sign >= 0 ? 1 : -1);
                    startWallRun(side);
                } else {
                    startUprightVault();
                }
            }
        } else if (acro_state == AcroState::WallRun && jump_pressed) {
            // Chain Wall-Run -> cross-aisle Wall-Kick Ricochet!
            startWallKickRicochet(-wall_side);
        } else if ((acro_state == AcroState::WallKickRicochet ||
                    acro_state == AcroState::UprightVault) &&
                   jump_pressed) {
            const float u = (acro_duration_s > 1e-5f) ? (acro_elapsed_s / acro_duration_s) : 0.f;
            if (u >= 0.15f && u <= 0.85f) {
                launchCrestInversion();
            }
        }
    }

    hands::Pose clampStagePoseToArchitecture(hands::Pose candidate,
                                             iron::Vec3 clamped_head_stage,
                                             bool enforce_wall_x) const noexcept {
        // Guarantee world head Y <= kVaultCeilingHeadYM (2.32 m) strictly.
        const iron::Vec3 head_w = hands::apply(candidate, clamped_head_stage);
        if (head_w.y > kVaultCeilingHeadYM) {
            candidate.p.y -= (head_w.y - kVaultCeilingHeadYM);
        }
        if (candidate.p.y < 0.f) {
            candidate.p.y = 0.f;
            const iron::Vec3 recheck = hands::apply(candidate, clamped_head_stage);
            if (recheck.y > kVaultCeilingHeadYM) {
                candidate.p.y -= (recheck.y - kVaultCeilingHeadYM);
            }
        }
        // Guarantee lateral corridor bound |x| <= 0.80 m during wall-run / wall-kick.
        if (enforce_wall_x) {
            candidate.p.x = std::clamp(candidate.p.x, -kWallRunMaxAbsXM, kWallRunMaxAbsXM);
            const iron::Vec3 hx = hands::apply(candidate, clamped_head_stage);
            if (hx.x > kWallRunMaxAbsXM) {
                candidate.p.x -= (hx.x - kWallRunMaxAbsXM);
            } else if (hx.x < -kWallRunMaxAbsXM) {
                candidate.p.x -= (hx.x + kWallRunMaxAbsXM);
            }
        }
        return candidate;
    }

    hands::Pose advanceAcrobaticStagePose(float dt_real, iron::Vec3 clamped_head_stage) {
        if (acro_state == AcroState::Grounded) {
            bank_roll_deg = 0.f;
            crest_pitch_deg = 0.f;
            return {locomotion.stage_anchor, {0, 0, 0, 1}};
        }

        acro_elapsed_s += dt_real;
        if (acro_elapsed_s >= acro_duration_s) {
            // Complete maneuver and land back at exact 0.0000 m STAGE anchor!
            const bool was_crest = (acro_state == AcroState::CrestInversion);
            acro_state = AcroState::Grounded;
            wall_side = 0;
            acro_elapsed_s = 0.f;
            acro_duration_s = 0.f;
            bank_roll_deg = 0.f;
            crest_pitch_deg = 0.f;
            if (was_crest) {
                ++crest_landings_completed;
                pushEvent("+CREST LANDING (0.0m)", 0.f);
            }
            return {locomotion.stage_anchor, {0, 0, 0, 1}};
        }

        const float u = std::clamp(acro_elapsed_s / std::max(1e-5f, acro_duration_s), 0.f, 1.f);
        const float arc = std::sin(iron::pi * u); // 0 -> 1 -> 0 smooth apex curve
        hands::Pose pose{locomotion.stage_anchor, {0, 0, 0, 1}};

        switch (acro_state) {
            case AcroState::WallRun: {
                // Banked wall-run along aisle wall (<= 22 deg roll, <= 2.32 m ceiling, |x| <= 0.80 m).
                pose.p.x = acro_start_x + (acro_target_x - acro_start_x) * std::min(1.f, u * 2.2f);
                pose.p.y = 0.56f * arc;
                pose.p.z = -0.85f * arc;
                bank_roll_deg = -static_cast<float>(wall_side) * kWallRunMaxRollDeg * arc;
                crest_pitch_deg = 0.f;
                pose.q = hands::axisAngle({0.f, 0.f, -1.f}, bank_roll_deg * kDegToRad);
                return clampStagePoseToArchitecture(pose, clamped_head_stage, true);
            }
            case AcroState::WallKickRicochet: {
                // Cross-aisle ricochet arc from launch wall toward opposite wall.
                pose.p.x = acro_start_x + (acro_target_x - acro_start_x) * u;
                pose.p.y = 0.62f * arc;
                pose.p.z = -0.70f * arc;
                bank_roll_deg = -static_cast<float>(wall_side) * 16.0f * arc;
                crest_pitch_deg = 0.f;
                pose.q = hands::axisAngle({0.f, 0.f, -1.f}, bank_roll_deg * kDegToRad);
                return clampStagePoseToArchitecture(pose, clamped_head_stage, true);
            }
            case AcroState::CrouchSlide: {
                // Low ossuary floor slide keeping head low & hands free, returning cleanly to anchor.
                pose.p.x = 0.f;
                pose.p.y = 0.f;
                pose.p.z = -0.95f * arc;
                bank_roll_deg = 0.f;
                crest_pitch_deg = 0.f;
                pose.q = {0, 0, 0, 1};
                return clampStagePoseToArchitecture(pose, clamped_head_stage, false);
            }
            case AcroState::UprightVault: {
                pose.p.x = 0.f;
                pose.p.y = 0.60f * arc;
                pose.p.z = -0.55f * arc;
                bank_roll_deg = 0.f;
                crest_pitch_deg = 0.f;
                pose.q = {0, 0, 0, 1};
                return clampStagePoseToArchitecture(pose, clamped_head_stage, false);
            }
            case AcroState::CrestInversion: {
                // Controlled crest inversion arc peaking strictly <= 2.32 m, returning to 0.0000 m anchor.
                pose.p.x = acro_start_x * (1.f - u);
                pose.p.y = 0.64f * arc;
                pose.p.z = -0.60f * arc;
                bank_roll_deg = 14.0f * arc;
                crest_pitch_deg = 360.0f * u; // full crest backflip rotation returning cleanly to 0 deg
                const iron::Quaternion q_pitch = hands::axisAngle({1.f, 0.f, 0.f}, crest_pitch_deg * kDegToRad);
                const iron::Quaternion q_roll = hands::axisAngle({0.f, 0.f, -1.f}, bank_roll_deg * kDegToRad);
                pose.q = iron::normalized(iron::compose(q_roll, q_pitch));
                return clampStagePoseToArchitecture(pose, clamped_head_stage, true);
            }
            case AcroState::Grounded:
                break;
        }
        return pose;
    }

    void updateBulletTime(float dt_real) noexcept {
        bool in_window = false;
        if (acro_state == AcroState::CrouchSlide) {
            in_window = true;
        } else if (acro_state == AcroState::WallKickRicochet ||
                   acro_state == AcroState::UprightVault ||
                   acro_state == AcroState::CrestInversion) {
            const float u = (acro_duration_s > 1e-5f) ? (acro_elapsed_s / acro_duration_s) : 0.f;
            in_window = (u >= 0.20f && u <= 0.82f);
        }

        if (in_window && focus_energy > 0.5f) {
            bullet_time_active = true;
            focus_energy = std::max(0.f, focus_energy - kFocusDrainPerS * dt_real);
            if (focus_energy <= 0.f) {
                bullet_time_active = false;
            }
        } else {
            bullet_time_active = false;
        }
    }

    void processHandButtons(hands::Side side) {
        // A/X cycles all 5 vesper::Ammo types.
        if (q3.primaryPressedEdge(side)) {
            selected_ammo = nextAmmo(selected_ammo);
            q3.haptics.emitCylinderClick(side, 0.65f);
            pushEvent("+AMMO CYCLE", static_cast<float>(selected_ammo));
        }

        // B/Y near Quest 3 optical-cone holster swaps weapon; otherwise toggles Pistol cylinder latch.
        if (q3.secondaryPressedEdge(side)) {
            if (q3.nearestHolster(side, 0.26f).has_value()) {
                if (q3.tryHolsterSwap(side, 0.26f)) {
                    const int eq = q3.hand(side).equipped_weapon;
                    if (eq >= 0) {
                        const auto& w = kRoster24[static_cast<size_t>(eq)];
                        if (w.weapon_class == WeaponClass::Pistol) {
                            pistols[static_cast<size_t>(side)].configure(w.capacity, selected_ammo);
                        } else if (w.weapon_class == WeaponClass::Rifle) {
                            rifles[static_cast<size_t>(side)].configure(w.capacity, selected_ammo);
                        }
                        if (isTwoHanded(w.weapon_class)) {
                            q3.rig.primary_hand = side;
                        }
                    }
                    runes[static_cast<size_t>(side)].reset();
                    pushEvent("+HOLSTER SWAP", static_cast<float>(eq));
                }
            } else {
                const int eq = q3.hand(side).equipped_weapon;
                if (eq >= 0 && kRoster24[static_cast<size_t>(eq)].weapon_class == WeaponClass::Pistol) {
                    const bool opened = pistols[static_cast<size_t>(side)].toggleCylinder();
                    q3.haptics.emitCylinderClick(side, 0.85f);
                    pushEvent(opened ? "+CYLINDER OPEN" : "+CYLINDER CLOSE",
                              static_cast<float>(pistols[static_cast<size_t>(side)].loadedCount()));
                }
            }
        }
    }

    Resident* findBestTarget(iron::Vec3 origin, iron::Vec3 aim_dir, float max_range_m = 6.0f) noexcept {
        Resident* best = nullptr;
        float best_score = -1e9f;
        for (auto& r : residents) {
            if (!r.alive) continue;
            const iron::Vec3 target_center{r.pos.x, 1.25f, r.pos.z};
            const iron::Vec3 to_r = target_center - origin;
            const float dist = iron::length(to_r);
            if (dist > max_range_m || dist < 1e-4f) continue;
            const float align = iron::dot(to_r * (1.f / dist), aim_dir);
            const float score = align * 2.0f - dist * 0.20f;
            if (score > best_score) {
                best_score = score;
                best = &r;
            }
        }
        return best;
    }

    void applyDamageToResident(Resident& r, float hp_dmg, float guard_dmg,
                               bool from_aerial, bool is_ranged_hit,
                               RuneType imbue = RuneType::None) {
        if (!r.alive) return;
        float final_hp = hp_dmg;
        float final_guard = guard_dmg;

        if (imbue == RuneType::Ignis) {
            final_hp *= 1.25f;
            r.burn_s = 3.0f;
        } else if (imbue == RuneType::Fulmen) {
            final_guard *= 1.35f;
            r.shock_s = 2.5f;
        } else if (imbue == RuneType::Vespera) {
            r.chill_s = 3.0f;
            addFocus(10.f);
        }

        if (final_guard > 0.f) {
            r.guard = std::max(0.f, r.guard - final_guard);
            if (r.guard <= 0.f) {
                r.guard_broken = true;
            }
        }
        if (final_hp > 0.f) {
            r.hp = std::max(0.f, r.hp - final_hp);
            if (acro_state == AcroState::CrestInversion) {
                if (is_ranged_hit) {
                    ++crest_shots;
                    pushEvent("+CREST SHOT", final_hp);
                } else {
                    ++apex_slashes;
                    pushEvent("+APEX SLASH", final_hp);
                }
            }
            if (r.hp <= 0.f) {
                r.alive = false;
                r.active_attack = false;
                if (from_aerial || isAcrobatic()) {
                    ++aerial_kills;
                    addFocus(kFocusRefillKill);
                    pushEvent("+AERIAL KILL", focus_energy);
                }
            }
        }
    }

    void processPolearmModes(float dt_real) {
        const auto& prim = q3.primary();
        if (prim.equipped_weapon < 0) {
            polearm_spin = {};
            return;
        }
        const auto& w = kRoster24[static_cast<size_t>(prim.equipped_weapon)];
        if (w.weapon_class != WeaponClass::Polearm) {
            polearm_spin = {};
            return;
        }

        if (!q3.twoHandedBraced()) {
            polearm_spin = {};
            if (prim.cut_qualified || prim.thrust_qualified) {
                ++unbraced_rejections;
                pushEvent("UNBRACED POLEARM REJECTED", 0.f);
                q3.primary().resetGestures();
            }
            return;
        }

        const auto mods = traitModifiersFor(w);
        const auto& supp = q3.support();
        const float reach = w.length_m + mods.spin_radius_bonus_m;

        // Pass locomotion.stage_pose.q as trackingRotation so banked wall-runs & flips
        // never falsely wind a PolearmSpin!
        const bool sweep_triggered = polearm_spin.step(
            dt_real, prim.pose.p, supp.pose.p, q3.rig.head,
            head_yaw_rad, reach, locomotion.stage_pose.q, locomotion.stage_pose.q);

        // Mode 2: Overhead / around-body sweep -> strictly 0.0 HP, guard-shatter only!
        if (sweep_triggered) {
            ++polearm_mode2_sweeps;
            const float guard_dmg = w.guard_pressure * mods.guard_mult * 1.45f;
            for (auto& r : residents) {
                if (!r.alive) continue;
                applyDamageToResident(r, 0.0f, guard_dmg, isAirborne(), false);
            }
            q3.haptics.emitRailLock(q3.rig.primary_hand, 0.9f);
            pushEvent("+POLEARM GUARD SWEEP (0 HP)", guard_dmg);
            return;
        }

        // Mode 3: Front pinwheel shield -> projectile-only shield (0 HP, 0 guard to enemies).
        if (polearm_spin.shield) {
            return;
        }

        // Mode 1: Braced fluid cleave / thrust -> HP + guard damage (1.60x in Crest Inversion).
        if (!polearm_spin.winding && (prim.cut_qualified || prim.thrust_qualified)) {
            Resident* target = findBestTarget(prim.pose.p, prim.forwardAxis(), 3.6f);
            if (target) {
                const float mult = aerialDamageMultiplier() * mods.damage_mult *
                                   (isAirborne() ? mods.aerial_bonus_mult : 1.0f);
                const float hp_dmg = w.base_damage * mult;
                const float guard_dmg = w.guard_pressure * mods.guard_mult * 0.65f;
                const size_t pidx = static_cast<size_t>(q3.rig.primary_hand);
                const RuneType imb = (imbue_charges[pidx] > 0) ? weapon_imbue[pidx] : RuneType::None;
                if (imb != RuneType::None) --imbue_charges[pidx];
                applyDamageToResident(*target, hp_dmg, guard_dmg, isAirborne(), false, imb);
                ++polearm_mode1_cleaves;
                ++melee_hits_landed;
                q3.haptics.emitLimbSever(q3.rig.primary_hand, 0.85f);
                pushEvent("+POLEARM CLEAVE", hp_dmg);
                q3.primary().resetGestures();
            }
        }
    }

    void processSwordThrowAndRecall(hands::Side side) {
        const size_t idx = static_cast<size_t>(side);
        auto& h = q3.hand(side);
        auto& thrown = thrown_swords[idx];

        // Telekinetic Recall: squeeze Grip with empty hand to snap thrown sword back.
        if (thrown.active && h.equipped_weapon < 0 && q3.gripPressedEdge(side)) {
            if (thrown.embedded && thrown.embedded_resident >= 0 &&
                thrown.embedded_resident < static_cast<int>(residents.size())) {
                auto& r = residents[static_cast<size_t>(thrown.embedded_resident)];
                if (r.alive) {
                    applyDamageToResident(r, 8.0f, 6.0f, isAirborne(), false);
                }
            }
            q3.equipWeapon(side, thrown.weapon_index);
            thrown = {};
            ++sword_recalls;
            q3.emitHaptic(side, 0.78f, 0.045f, 235.f, "recall_snap");
            pushEvent("+TELEKINETIC RECALL", 1.0f);
            return;
        }

        // Mid-Air / Active 1H Sword Throw: hold Trigger + release Grip mid-swing.
        if (!thrown.active && h.equipped_weapon >= 0) {
            const auto& w = kRoster24[static_cast<size_t>(h.equipped_weapon)];
            if (w.weapon_class == WeaponClass::Sword &&
                q3.touchState(side).triggerHeld() &&
                q3.gripReleasedEdge(side) &&
                (h.speed_mps >= kSwordThrowMinSpeedMps || h.cut_qualified)) {
                const auto mods = traitModifiersFor(w);
                iron::Vec3 aim = h.forwardAxis();
                if (Resident* target = findBestTarget(h.pose.p, aim, 6.0f)) {
                    const iron::Vec3 to_t = iron::Vec3{target->pos.x, 1.25f, target->pos.z} - h.pose.p;
                    aim = iron::unit(to_t, aim);
                }
                thrown.active = true;
                thrown.embedded = false;
                thrown.weapon_index = h.equipped_weapon;
                thrown.embedded_resident = -1;
                thrown.crest_bonus = (acro_state == AcroState::CrestInversion);
                thrown.imbue = (imbue_charges[idx] > 0) ? weapon_imbue[idx] : RuneType::None;
                if (thrown.imbue != RuneType::None) --imbue_charges[idx];
                thrown.pos = h.pose.p;
                thrown.vel = aim * (kSwordThrowSpeedMps * mods.throw_speed_mult);
                thrown.spin_rad = 0.f;
                thrown.flight_s = 0.f;

                h.equipped_weapon = -1;
                h.resetGestures();
                ++sword_throws;
                q3.emitHaptic(side, 0.65f, 0.040f, 195.f, "sword_throw");
                pushEvent("+SWORD THROW", static_cast<float>(thrown.weapon_index));
            }
        }
    }

    void updateThrownSwords(float dt_real) {
        const float dt_proj = dt_real * (bullet_time_active ? 0.65f : 1.0f);
        for (size_t i = 0; i < 2; ++i) {
            auto& ts = thrown_swords[i];
            if (!ts.active || ts.embedded) continue;
            ts.flight_s += dt_proj;
            ts.spin_rad += 18.0f * dt_proj;
            ts.pos = ts.pos + ts.vel * dt_proj;

            for (size_t r_idx = 0; r_idx < residents.size(); ++r_idx) {
                auto& r = residents[r_idx];
                if (!r.alive) continue;
                const iron::Vec3 center{r.pos.x, 1.25f, r.pos.z};
                if (iron::length(ts.pos - center) <= 0.60f) {
                    const auto& w = kRoster24[static_cast<size_t>(ts.weapon_index)];
                    const auto mods = traitModifiersFor(w);
                    const float mult = (ts.crest_bonus ? kCrestDamageMult : 1.0f) *
                                       mods.damage_mult * mods.aerial_bonus_mult;
                    const float dmg = w.base_damage * mult;
                    applyDamageToResident(r, dmg, w.guard_pressure * mods.guard_mult * 0.7f,
                                          true, false, ts.imbue);
                    ts.embedded = true;
                    ts.embedded_resident = static_cast<int>(r_idx);
                    ts.pos = center;
                    ts.vel = {};
                    ++sword_throw_hits;
                    q3.emitHaptic(static_cast<hands::Side>(i), 0.75f, 0.055f, 165.f, "sword_embed");
                    pushEvent("+SWORD IMPALE", dmg);
                    break;
                }
            }
        }
    }

    void processMeleeStrikes(hands::Side side) {
        const size_t idx = static_cast<size_t>(side);
        auto& h = q3.hand(side);
        if (h.equipped_weapon < 0) return;
        const auto& w = kRoster24[static_cast<size_t>(h.equipped_weapon)];
        if (w.weapon_class != WeaponClass::Sword) return;
        if (!h.cut_qualified && !h.thrust_qualified) return;

        Resident* target = findBestTarget(h.pose.p, h.forwardAxis(), 3.2f);
        if (!target) return;

        const auto mods = traitModifiersFor(w);
        const float thrust_bonus = h.thrust_qualified ? 1.15f : 1.0f;
        const float mult = aerialDamageMultiplier() * mods.damage_mult * thrust_bonus *
                           (isAirborne() ? mods.aerial_bonus_mult : 1.0f);
        const float hp_dmg = w.base_damage * mult;
        const float guard_dmg = w.guard_pressure * mods.guard_mult * 0.65f;
        const RuneType imb = (imbue_charges[idx] > 0) ? weapon_imbue[idx] : RuneType::None;
        if (imb != RuneType::None) --imbue_charges[idx];

        applyDamageToResident(*target, hp_dmg, guard_dmg, isAirborne(), false, imb);
        ++melee_hits_landed;
        q3.haptics.emitLimbSever(side, 0.80f);
        pushEvent(h.thrust_qualified ? "+SWORD THRUST" : "+SWORD CUT", hp_dmg);
        h.resetGestures();
    }

    void processFirearms(float dt_real, hands::Side side) {
        const size_t idx = static_cast<size_t>(side);
        const auto& h = q3.hand(side);
        if (h.equipped_weapon < 0) return;
        const auto& w = kRoster24[static_cast<size_t>(h.equipped_weapon)];
        const auto mods = traitModifiersFor(w);

        if (w.weapon_class == WeaponClass::Pistol) {
            if (!q3.triggerPressedEdge(side)) return;
            bool used_free_riposte = false;
            const auto fired = pistols[idx].fireRound(used_free_riposte);
            if (!fired.has_value()) return;

            ++pistol_shots_fired;
            if (used_free_riposte) {
                ++free_ripostes_fired;
                pushEvent("+FREE RIPOSTE (0 COST)", 0.f);
            }

            if (Resident* target = findBestTarget(h.pose.p, h.forwardAxis(), 6.5f)) {
                const float riposte_mult = used_free_riposte ? 1.35f : 1.0f;
                const float mult = aerialDamageMultiplier() * mods.damage_mult * riposte_mult *
                                   ammoDamageMult(*fired) * (isAirborne() ? mods.aerial_bonus_mult : 1.0f);
                const float hp_dmg = w.base_damage * mult;
                const float guard_dmg = w.guard_pressure * mods.guard_mult * ammoGuardMult(*fired);
                const RuneType imb = (imbue_charges[idx] > 0) ? weapon_imbue[idx] : RuneType::None;
                if (imb != RuneType::None) --imbue_charges[idx];
                applyDamageToResident(*target, hp_dmg, guard_dmg, isAirborne(), true, imb);
            }
            q3.emitHaptic(side, 0.72f, 0.035f, 220.f, "pistol_fire");
            return;
        }

        if (w.weapon_class == WeaponClass::Rifle) {
            auto& rifle = rifles[idx];
            const bool trigger_held = q3.touchState(side).triggerHeld();

            // Strict release gate clears once Trigger is released.
            if (!trigger_held && rifle.release_gate_locked) {
                rifle.release_gate_locked = false;
            }

            // Manual Trigger-held RifleLeverGesture when chamber is empty and foregrip is braced.
            if (trigger_held && !rifle.chambered.has_value() && q3.twoHandedBraced() &&
                q3.rig.primary_hand == side) {
                const bool cycled = rifle.lever_gesture.sample(
                    h.pose, q3.rig.head.p, dt_real, true, false,
                    q3.bracePair(), h.pose.q);
                if (cycled && rifle.cycleFromMagazine()) {
                    ++rifle_lever_cycles;
                    q3.haptics.emitLeverSnap(side, 1.0f);
                    pushEvent("+LEVER SNAP (GATE LOCKED)", static_cast<float>(rifle.totalRounds()));
                }
            } else if (!trigger_held) {
                rifle.lever_gesture = {};
            }

            // Firing requires foregrip brace + fresh Trigger press + unlocked release gate.
            if (q3.triggerPressedEdge(side)) {
                if (!q3.twoHandedBraced() || q3.rig.primary_hand != side) {
                    ++unbraced_rejections;
                    pushEvent("UNBRACED RIFLE REJECTED", 0.f);
                    return;
                }
                if (rifle.release_gate_locked) {
                    ++release_gate_blocks;
                    pushEvent("RELEASE GATE LOCKED", 0.f);
                    return;
                }
                if (!rifle.chambered.has_value()) {
                    return;
                }
                const vesper::Ammo fired = *rifle.chambered;
                rifle.chambered.reset();
                ++rifle_shots_fired;

                if (Resident* target = findBestTarget(h.pose.p, h.forwardAxis(), 8.0f)) {
                    const float mult = aerialDamageMultiplier() * mods.damage_mult *
                                       ammoDamageMult(fired) * (isAirborne() ? mods.aerial_bonus_mult : 1.0f);
                    const float hp_dmg = w.base_damage * mult;
                    const float guard_dmg = w.guard_pressure * mods.guard_mult * ammoGuardMult(fired);
                    const RuneType imb = (imbue_charges[idx] > 0) ? weapon_imbue[idx] : RuneType::None;
                    if (imb != RuneType::None) --imbue_charges[idx];
                    applyDamageToResident(*target, hp_dmg, guard_dmg, isAirborne(), true, imb);
                    if (isAirborne()) {
                        pushEvent("+APEX LANCE", hp_dmg);
                    }
                }
                q3.emitHaptic(side, 0.90f, 0.050f, 150.f, "rifle_fire");
            } else if (trigger_held && rifle.release_gate_locked && rifle.chambered.has_value()) {
                // Holding trigger after lever cycle cannot fire until released.
                ++release_gate_blocks;
            }
        }
    }

    void processRuneTracing(hands::Side side, iron::Vec3 hand_stage_pos) {
        const size_t idx = static_cast<size_t>(side);
        auto& h = q3.hand(side);
        auto& rt = runes[idx];

        // Only empty hands (and not awaiting a trigger-held sword throw) trace 3D runes.
        if (h.equipped_weapon >= 0) {
            rt.reset();
            return;
        }

        const bool trigger_held = q3.touchState(side).triggerHeld();
        if (!trigger_held) {
            rt.reset();
            return;
        }
        if (rt.cast_this_hold) return;

        if (!rt.tracing) {
            rt.tracing = true;
            rt.start_stage_pos = hand_stage_pos;
            rt.prev_stage_pos = hand_stage_pos;
            rt.path_len_m = 0.f;
            rt.abs_dx_total = 0.f;
            rt.seg_dx = 0.f;
            rt.last_x_sign = 0;
            rt.x_reversals = 0;
            return;
        }

        const iron::Vec3 step = hand_stage_pos - rt.prev_stage_pos;
        const float step_len = iron::length(step);
        rt.prev_stage_pos = hand_stage_pos;
        rt.path_len_m += step_len;
        rt.abs_dx_total += std::abs(step.x);

        if (std::abs(step.x) >= 0.008f) {
            const int sgn = (step.x > 0.f) ? 1 : -1;
            if (rt.last_x_sign == 0) {
                rt.last_x_sign = sgn;
                rt.seg_dx = std::abs(step.x);
            } else if (sgn == rt.last_x_sign) {
                rt.seg_dx += std::abs(step.x);
            } else if (rt.seg_dx >= 0.030f) {
                ++rt.x_reversals;
                rt.last_x_sign = sgn;
                rt.seg_dx = std::abs(step.x);
            }
        }

        if (rt.path_len_m < 0.19f) return;

        const float dx = hand_stage_pos.x - rt.start_stage_pos.x;
        const float dy = hand_stage_pos.y - rt.start_stage_pos.y;
        RuneType detected = RuneType::None;

        if (rt.x_reversals >= 1 && rt.abs_dx_total >= 0.14f && std::abs(dy) >= 0.08f) {
            detected = RuneType::Fulmen;
        } else if (dy >= 0.16f && dy >= std::abs(dx) * 1.20f) {
            detected = RuneType::Ignis;
        } else if (std::abs(dx) >= 0.16f && std::abs(dx) >= std::abs(dy) * 1.25f) {
            detected = RuneType::Vespera;
        }

        if (detected == RuneType::None) return;

        rt.last_cast = detected;
        rt.cast_this_hold = true;
        rt.tracing = false;

        // Imbue opposite hand weapon & fire aerial elemental bolt!
        const size_t other = (idx == 0) ? 1u : 0u;
        weapon_imbue[other] = detected;
        imbue_charges[other] = 3;

        q3.haptics.emitRuneComplete(side, 1.0f);

        Resident* target = findBestTarget(h.pose.p, h.forwardAxis(), 7.0f);
        const float mult = aerialDamageMultiplier();
        if (detected == RuneType::Ignis) {
            ++ignis_casts;
            if (target) applyDamageToResident(*target, 28.f * mult, 12.f, isAirborne(), true, RuneType::Ignis);
            pushEvent("+RUNE IGNIS", 28.f * mult);
        } else if (detected == RuneType::Fulmen) {
            ++fulmen_casts;
            if (target) applyDamageToResident(*target, 22.f * mult, 36.f, isAirborne(), true, RuneType::Fulmen);
            pushEvent("+RUNE FULMEN", 36.f);
        } else if (detected == RuneType::Vespera) {
            ++vespera_casts;
            addFocus(12.f);
            if (target) applyDamageToResident(*target, 16.f * mult, 24.f, isAirborne(), true, RuneType::Vespera);
            pushEvent("+RUNE VESPERA", 24.f);
        }
    }

    std::optional<hands::Side> checkMeleeParryHand() const noexcept {
        for (hands::Side s : {hands::Side::Right, hands::Side::Left}) {
            const auto& h = q3.hand(s);
            if (h.equipped_weapon < 0) continue;
            const auto& w = kRoster24[static_cast<size_t>(h.equipped_weapon)];
            if (w.weapon_class == WeaponClass::Sword && h.grip_held) {
                return s;
            }
            if (w.weapon_class == WeaponClass::Polearm && q3.twoHandedBraced()) {
                return s;
            }
        }
        return std::nullopt;
    }

    void updateResidents(float dt_world) {
        if (dt_world <= 0.f) return;
        for (auto& r : residents) {
            if (!r.alive) continue;
            if (r.burn_s > 0.f) r.burn_s = std::max(0.f, r.burn_s - dt_world);
            if (r.shock_s > 0.f) r.shock_s = std::max(0.f, r.shock_s - dt_world);
            if (r.chill_s > 0.f) r.chill_s = std::max(0.f, r.chill_s - dt_world);

            if (!r.active_attack || r.attack_resolved) continue;
            r.attack_elapsed_s += dt_world * (r.chill_s > 0.f ? 0.70f : 1.0f);

            const float tti = r.timeToImpactS();
            // Parry window check before impact (do not intercept high sweeps while ducking/sliding under them).
            const bool ducking_high_sweep =
                r.high_sweep && (acro_state == AcroState::CrouchSlide || locomotion.crouched);
            if (tti <= 0.14f && !ducking_high_sweep) {
                if (const auto parry_hand = checkMeleeParryHand()) {
                    const auto& ph = q3.hand(*parry_hand);
                    const bool active_guard = ph.speed_mps >= 0.35f || ph.cut_qualified || isAcrobatic();
                    if (active_guard) {
                        r.attack_resolved = true;
                        r.active_attack = false;
                        r.guard = std::max(0.f, r.guard - 40.f);
                        if (r.guard <= 0.f) r.guard_broken = true;
                        if (isAcrobatic()) {
                            triggerParrySlingshot(*parry_hand);
                        } else {
                            hitstop_s = kHitstopDurationS;
                            addFocus(kFocusRefillParry * 0.5f);
                            q3.haptics.emitParryClang(*parry_hand, 0.9f);
                            pushEvent("+PARRY", 1.f);
                        }
                        continue;
                    }
                }
            }

            if (r.attack_elapsed_s >= r.attack_telegraph_s) {
                r.attack_resolved = true;
                r.active_attack = false;

                // Physical Crouch-Slide evades high sweeps for 0 HP damage!
                if (r.high_sweep && (acro_state == AcroState::CrouchSlide || locomotion.crouched)) {
                    ++slides_evaded_attacks;
                    addFocus(kFocusRefillSlide);
                    pushEvent("+SLIDE EVADE (0 HP)", 0.f);
                } else if (locomotion.dodge_lean_active && !r.high_sweep) {
                    pushEvent("+STEP EVADE (0 HP)", 0.f);
                } else {
                    player_hp = std::max(0.f, player_hp - r.attack_damage);
                    pushEvent("-PLAYER HIT", r.attack_damage);
                }
            }
        }
    }

    void updateProjectiles(float dt_world) {
        if (dt_world <= 0.f) return;
        const iron::Vec3 head_p = locomotion.headWorldPos();

        for (auto& p : projectiles) {
            if (!p.active) continue;
            p.prev_pos = p.pos;
            p.pos = p.pos + p.vel * dt_world;

            // 1. Mode 3 PolearmSpin front pinwheel shield (projectile-only shield).
            if (polearm_spin.shield && polearm_spin.intercept(p.prev_pos, p.pos, p.radius_m).has_value()) {
                p.active = false;
                p.deflected = true;
                ++polearm_mode3_deflects;
                if (isAcrobatic()) {
                    triggerParrySlingshot(q3.rig.primary_hand);
                } else {
                    q3.haptics.emitParryClang(q3.rig.primary_hand, 0.85f);
                    pushEvent("+SPIN DEFLECT", 1.f);
                }
                continue;
            }

            // 2. Pistol Bolt-Catch (0-cost Free Riposte) or Sword Bolt Parry-Slingshot.
            bool intercepted = false;
            for (hands::Side s : {hands::Side::Right, hands::Side::Left}) {
                const auto& h = q3.hand(s);
                if (h.equipped_weapon < 0) continue;
                const auto& w = kRoster24[static_cast<size_t>(h.equipped_weapon)];
                const float d = iron::length(p.pos - h.pose.p);

                if (w.weapon_class == WeaponClass::Pistol && p.marked_catchable && d <= 0.42f) {
                    p.active = false;
                    p.caught_by_pistol = true;
                    auto& cyl = pistols[static_cast<size_t>(s)];
                    cyl.free_riposte_ready = true;
                    cyl.free_riposte_ammo = p.ammo;
                    if (isAcrobatic()) {
                        triggerParrySlingshot(s);
                    } else {
                        q3.haptics.emitParryClang(s, 0.85f);
                        pushEvent("+BOLT CATCH (FREE RIPOSTE)", 1.f);
                    }
                    intercepted = true;
                    break;
                }
                if (w.weapon_class == WeaponClass::Sword && h.grip_held && d <= 0.48f) {
                    p.active = false;
                    p.deflected = true;
                    if (isAcrobatic()) {
                        triggerParrySlingshot(s);
                    } else {
                        q3.haptics.emitParryClang(s, 0.90f);
                        pushEvent("+BOLT PARRY", 1.f);
                    }
                    intercepted = true;
                    break;
                }
            }
            if (intercepted) continue;

            // 3. Player body / crouch-slide evasion check.
            const float xz_dist = std::hypot(p.pos.x - head_p.x, p.pos.z - head_p.z);
            if (xz_dist <= 0.34f && p.pos.z >= head_p.z - 0.35f) {
                p.active = false;
                if ((acro_state == AcroState::CrouchSlide || locomotion.crouched) &&
                    (p.high_trajectory || p.pos.y - head_p.y >= 0.18f)) {
                    p.evaded_by_slide = true;
                    ++projectiles_evaded_by_slide;
                    addFocus(kFocusRefillSlide);
                    pushEvent("+SLIDE EVADE VOLLEY (0 HP)", 0.f);
                } else {
                    player_hp = std::max(0.f, player_hp - p.damage);
                    pushEvent("-BOLT HIT", p.damage);
                }
            } else if (p.pos.z > head_p.z + 2.5f) {
                p.active = false;
            }
        }
    }
};

} // namespace vesper::vr::combat_iter::iter13
