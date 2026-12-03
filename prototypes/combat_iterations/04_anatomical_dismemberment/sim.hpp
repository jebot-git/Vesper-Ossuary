// Iteration 04 — Surgical Ossuary (6DoF Anatomical Targeting & Limb Severing)
// Real Quest 3 Touch Plus 6DoF controls, PlayspaceLocomotion (clearWalkingRoom),
// 4 physical enemy hit zones, 5 vesper::Ammo anatomical interactions,
// strict 4-class Vesper weapon rules, and full 24/24 kRoster24 differentiation.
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

namespace vesper::vr::anatomical_dismemberment {

using combat_iter::WeaponClass;
using combat_iter::WeaponSpec;
using combat_iter::WeaponTrait;
using combat_iter::kRoster24;
using combat_iter::kRosterCount;
using combat_iter::PlayspaceLocomotion;
using combat_iter::SixDoFHandState;
using combat_iter::isMelee;
using combat_iter::isRanged;
using combat_iter::isTwoHanded;
using combat_iter::quest3::HapticCue;
using combat_iter::quest3::Q3HolsterSlot;
using combat_iter::quest3::Quest3Rig;
using combat_iter::quest3::TouchPlusInput;

// ---------------------------------------------------------------------------
// 1. Anatomical Hit Zones & Physiology Progression (combat/physiology.md)
// ---------------------------------------------------------------------------

enum class HitZone : uint8_t {
    HeadBell = 0,
    WeaponArm = 1,
    LegsStilts = 2,
    CoreSeal = 3,
    Count = 4,
};

inline constexpr std::string_view hitZoneName(HitZone z) noexcept {
    switch (z) {
        case HitZone::HeadBell:   return "head_bell";
        case HitZone::WeaponArm:  return "weapon_arm";
        case HitZone::LegsStilts: return "legs_stilts";
        case HitZone::CoreSeal:   return "core_seal";
        case HitZone::Count:      return "count";
    }
    return "unknown";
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

inline constexpr std::string_view ammoName(Ammo a) noexcept {
    switch (a) {
        case Ammo::Plain:  return "plain";
        case Ammo::Heavy:  return "heavy";
        case Ammo::Cinder: return "cinder";
        case Ammo::Bile:   return "bile";
        case Ammo::Aether: return "aether";
    }
    return "unknown";
}

inline constexpr Ammo nextAmmoType(Ammo a) noexcept {
    return static_cast<Ammo>((static_cast<uint8_t>(a) + 1u) % 5u);
}

// ---------------------------------------------------------------------------
// 2. Full 24-Weapon Anatomical Profiles (Distinct Sever, Reach, Capacity)
// ---------------------------------------------------------------------------

struct AnatomicalWeaponProfile {
    uint8_t index = 0;
    float sever_multiplier = 1.0f;
    float reach_m = 0.6f;
    uint8_t capacity = 0;
    HitZone preferred_zone = HitZone::WeaponArm;
    float armor_pierce = 0.15f;
    float plane_tolerance_deg = 35.f;
};

inline constexpr AnatomicalWeaponProfile anatomicalProfile(size_t index) noexcept {
    const WeaponSpec& w = kRoster24[index < kRosterCount ? index : 0u];
    AnatomicalWeaponProfile p{};
    p.index = w.index;
    p.reach_m = w.length_m;
    p.capacity = w.capacity;
    p.plane_tolerance_deg = 35.f;

    switch (w.per_weapon_trait) {
        // 6 Swords
        case WeaponTrait::NeedleThrust:
            p.sever_multiplier = 1.12f; p.preferred_zone = HitZone::CoreSeal;   p.armor_pierce = 0.55f; p.plane_tolerance_deg = 38.f; break;
        case WeaponTrait::CenserTaper:
            p.sever_multiplier = 1.28f; p.preferred_zone = HitZone::WeaponArm;  p.armor_pierce = 0.25f; p.plane_tolerance_deg = 36.f; break;
        case WeaponTrait::CrescentHook:
            p.sever_multiplier = 1.42f; p.preferred_zone = HitZone::WeaponArm;  p.armor_pierce = 0.30f; p.plane_tolerance_deg = 40.f; break;
        case WeaponTrait::BelliedCut:
            p.sever_multiplier = 1.35f; p.preferred_zone = HitZone::HeadBell;   p.armor_pierce = 0.22f; p.plane_tolerance_deg = 42.f; break;
        case WeaponTrait::SerratedBleed:
            p.sever_multiplier = 1.48f; p.preferred_zone = HitZone::LegsStilts; p.armor_pierce = 0.28f; p.plane_tolerance_deg = 37.f; break;
        case WeaponTrait::QuickParryDagger:
            p.sever_multiplier = 1.08f; p.preferred_zone = HitZone::CoreSeal;   p.armor_pierce = 0.40f; p.plane_tolerance_deg = 44.f; break;

        // 6 Polearms
        case WeaponTrait::LongReachPike:
            p.sever_multiplier = 1.30f; p.preferred_zone = HitZone::CoreSeal;   p.armor_pierce = 0.50f; p.plane_tolerance_deg = 35.f; break;
        case WeaponTrait::HookedScythe:
            p.sever_multiplier = 1.56f; p.preferred_zone = HitZone::LegsStilts; p.armor_pierce = 0.32f; p.plane_tolerance_deg = 40.f; break;
        case WeaponTrait::TwinBladeSpin:
            p.sever_multiplier = 1.38f; p.preferred_zone = HitZone::WeaponArm;  p.armor_pierce = 0.28f; p.plane_tolerance_deg = 38.f; break;
        case WeaponTrait::CrookSnare:
            p.sever_multiplier = 1.45f; p.preferred_zone = HitZone::LegsStilts; p.armor_pierce = 0.25f; p.plane_tolerance_deg = 41.f; break;
        case WeaponTrait::ShearCleaver:
            p.sever_multiplier = 1.72f; p.preferred_zone = HitZone::WeaponArm;  p.armor_pierce = 0.42f; p.plane_tolerance_deg = 36.f; break;
        case WeaponTrait::ArmorChisel:
            p.sever_multiplier = 1.34f; p.preferred_zone = HitZone::CoreSeal;   p.armor_pierce = 0.68f; p.plane_tolerance_deg = 34.f; break;

        // 6 Pistols (capacities 4, 5, 6, 8, 10, 12)
        case WeaponTrait::BalancedSix:
            p.sever_multiplier = 1.15f; p.preferred_zone = HitZone::WeaponArm;  p.armor_pierce = 0.25f; break;
        case WeaponTrait::TenRoundDrum:
            p.sever_multiplier = 1.02f; p.preferred_zone = HitZone::LegsStilts; p.armor_pierce = 0.18f; break;
        case WeaponTrait::QuadMagnum:
            p.sever_multiplier = 1.62f; p.preferred_zone = HitZone::HeadBell;   p.armor_pierce = 0.52f; break;
        case WeaponTrait::CompassSight:
            p.sever_multiplier = 1.36f; p.preferred_zone = HitZone::CoreSeal;   p.armor_pierce = 0.48f; break;
        case WeaponTrait::SootScatter:
            p.sever_multiplier = 1.24f; p.preferred_zone = HitZone::LegsStilts; p.armor_pierce = 0.22f; break;
        case WeaponTrait::TwelveFanFire:
            p.sever_multiplier = 0.96f; p.preferred_zone = HitZone::WeaponArm;  p.armor_pierce = 0.15f; break;

        // 6 Lever-Action Rifles (capacities 4..6)
        case WeaponTrait::HeavyBlunderLance:
            p.sever_multiplier = 1.66f; p.preferred_zone = HitZone::WeaponArm;  p.armor_pierce = 0.48f; break;
        case WeaponTrait::FrostLodestone:
            p.sever_multiplier = 1.44f; p.preferred_zone = HitZone::HeadBell;   p.armor_pierce = 0.42f; break;
        case WeaponTrait::CrankVolley:
            p.sever_multiplier = 1.78f; p.preferred_zone = HitZone::HeadBell;   p.armor_pierce = 0.60f; break;
        case WeaponTrait::OraclePierce:
            p.sever_multiplier = 1.54f; p.preferred_zone = HitZone::CoreSeal;   p.armor_pierce = 0.80f; break;
        case WeaponTrait::CompactCarbine:
            p.sever_multiplier = 1.32f; p.preferred_zone = HitZone::LegsStilts; p.armor_pierce = 0.35f; break;
        case WeaponTrait::TriuneHarpoon:
            p.sever_multiplier = 1.60f; p.preferred_zone = HitZone::CoreSeal;   p.armor_pierce = 0.66f; break;
    }
    return p;
}

// ---------------------------------------------------------------------------
// 3. Enemy Anatomy, Tells & Projectiles
// ---------------------------------------------------------------------------

struct ZoneState {
    HitZone zone = HitZone::CoreSeal;
    float max_integrity = 70.f;
    float integrity = 70.f;
    float armor_plating = 0.15f; // [0..0.75], softened by Bile ammo
    iron::Vec3 local_offset{};
    float radius_m = 0.24f;
    // Ideal cutting plane normal in enemy local space (+Z = toward player when facing_yaw == 0)
    iron::Vec3 joint_plane_normal{0.f, 1.f, 0.f};
    bool severed = false;
    bool bile_softened = false;
    bool cauterized = false;
    bool seam_revealed = false;
};

struct EnemyTell {
    bool active = false;
    bool is_primary_weapon_tell = true;
    float windup_s = 0.65f;
    float elapsed_s = 0.f;
    iron::Vec3 rail_dir{0.f, 1.f, 0.f};
    bool is_high_sweep = false;
    bool is_linear_thrust = false;
    bool resolved = false;
};

struct EnemyProjectile {
    bool active = false;
    iron::Vec3 pos{};
    iron::Vec3 prev_pos{};
    iron::Vec3 vel{};
    float radius_m = 0.08f;
    float damage = 18.f;
    bool catchable = true;
};

struct AnatomyCombatant {
    uint32_t id = 1;
    std::string_view archetype = "ward_husk";
    iron::Vec3 pos{0.f, 0.f, -1.65f};
    // facing_yaw == 0 means enemy faces +Z (toward a player at z = 0 looking -Z).
    float facing_yaw = 0.f;

    float max_hp = 240.f;
    float hp = 240.f;
    float base_advance_speed_mps = 1.20f;
    float advance_speed_mps = 1.20f;
    float max_guard = 100.f;
    float guard = 100.f;

    bool guard_broken = false;
    bool primary_tell_disarmed = false;
    bool legs_crippled = false;
    bool grounded_coup_de_grace_open = false;
    bool core_ruptured = false;
    bool bell_shattered = false;
    bool cauterized_burning = false;
    float burn_timer_s = 0.f;
    float stagger_timer_s = 0.f;
    float parry_counter_timer_s = 0.f;
    int detached_parts = 0;

    std::array<ZoneState, static_cast<size_t>(HitZone::Count)> zones{};
    EnemyTell tell{};

    void reset(std::string_view arch, iron::Vec3 world_pos, float yaw, float health = 240.f) noexcept {
        archetype = arch;
        pos = world_pos;
        facing_yaw = yaw;
        max_hp = std::max(40.f, health);
        hp = max_hp;
        base_advance_speed_mps = 1.20f;
        advance_speed_mps = base_advance_speed_mps;
        max_guard = 100.f;
        guard = max_guard;
        guard_broken = false;
        primary_tell_disarmed = false;
        legs_crippled = false;
        grounded_coup_de_grace_open = false;
        core_ruptured = false;
        bell_shattered = false;
        cauterized_burning = false;
        burn_timer_s = 0.f;
        stagger_timer_s = 0.f;
        parry_counter_timer_s = 0.f;
        detached_parts = 0;
        tell = {};

        // 4 physical hit zones in enemy local frame (+Z forward toward player, +Y up, +X enemy-left / viewer-right)
        zones[static_cast<size_t>(HitZone::HeadBell)] = ZoneState{
            HitZone::HeadBell, 58.f, 58.f, 0.25f,
            {0.00f, 1.66f, 0.02f}, 0.24f, {0.f, 1.f, 0.f}, false, false, false, false
        };
        zones[static_cast<size_t>(HitZone::WeaponArm)] = ZoneState{
            HitZone::WeaponArm, 65.f, 65.f, 0.30f,
            {0.42f, 1.18f, 0.14f}, 0.25f, iron::unit({0.70f, 0.70f, 0.f}, {0.f, 1.f, 0.f}), false, false, false, false
        };
        zones[static_cast<size_t>(HitZone::LegsStilts)] = ZoneState{
            HitZone::LegsStilts, 62.f, 62.f, 0.22f,
            {0.00f, 0.45f, 0.00f}, 0.28f, {0.f, 1.f, 0.f}, false, false, false, false
        };
        zones[static_cast<size_t>(HitZone::CoreSeal)] = ZoneState{
            HitZone::CoreSeal, 72.f, 72.f, 0.50f,
            {0.00f, 1.12f, 0.08f}, 0.24f, {1.f, 0.f, 0.f}, false, false, false, false
        };
    }

    bool alive() const noexcept { return hp > 0.f && !core_ruptured; }

    ZoneState& zone(HitZone z) noexcept { return zones[static_cast<size_t>(z)]; }
    const ZoneState& zone(HitZone z) const noexcept { return zones[static_cast<size_t>(z)]; }

    iron::Vec3 forwardDir() const noexcept {
        return iron::unit({std::sin(facing_yaw), 0.f, std::cos(facing_yaw)}, {0.f, 0.f, 1.f});
    }

    iron::Vec3 zoneWorldPos(HitZone z) const noexcept {
        iron::Vec3 local = zone(z).local_offset;
        // Grounded coup-de-grace drops enemy height by ~0.55 m
        if (grounded_coup_de_grace_open && z != HitZone::LegsStilts) {
            local.y = std::max(0.35f, local.y - 0.55f);
        }
        return pos + iron::rotate(iron::angles(facing_yaw), local);
    }

    iron::Vec3 zonePlaneNormalWorld(HitZone z) const noexcept {
        return iron::unit(iron::rotate(iron::angles(facing_yaw), zone(z).joint_plane_normal), {0.f, 1.f, 0.f});
    }

    bool coreSealExposed() const noexcept {
        const auto& cs = zone(HitZone::CoreSeal);
        return cs.seam_revealed || cs.bile_softened || grounded_coup_de_grace_open ||
               guard_broken || parry_counter_timer_s > 0.f || (hp <= max_hp * 0.50f);
    }

    PhysiologyStage physiologyStage() const noexcept {
        if (!alive()) return PhysiologyStage::Collapsed;
        const float ratio = hp / std::max(1.f, max_hp);
        if (detached_parts > 0 || ratio <= 0.25f) return PhysiologyStage::PartSeparated;
        if (ratio <= 0.50f) return PhysiologyStage::CavityExtended;
        if (ratio <= 0.75f) return PhysiologyStage::SeamOpen;
        return PhysiologyStage::ClosedSeam;
    }
};

// ---------------------------------------------------------------------------
// 4. Round-Preserving Pistol Cylinder & Foregrip-Braced Lever Rifle States
// ---------------------------------------------------------------------------

struct PistolState {
    int weapon_index = 12;
    int capacity = 6;
    int barrel_index = 0;
    bool head_ahead = false;
    bool cylinder_open = false;
    std::vector<std::optional<Ammo>> chambers{};

    void configure(int roster_index, Ammo fill_ammo = Ammo::Plain) {
        weapon_index = roster_index;
        const int cap = (roster_index >= 0 && roster_index < static_cast<int>(kRosterCount))
                            ? static_cast<int>(kRoster24[static_cast<size_t>(roster_index)].capacity)
                            : 6;
        capacity = std::max(1, cap);
        barrel_index = 0;
        head_ahead = false;
        cylinder_open = false;
        chambers.assign(static_cast<size_t>(capacity), fill_ammo);
    }

    int loadedCount() const noexcept {
        int n = 0;
        for (const auto& c : chambers) {
            if (c.has_value()) ++n;
        }
        return n;
    }

    bool toggleCylinderLatch() noexcept {
        cylinder_open = !cylinder_open;
        return cylinder_open;
    }

    bool loadRound(Ammo ammo) noexcept {
        if (!cylinder_open || capacity <= 0) return false;
        const int rounds = loadedCount();
        if (rounds >= capacity) return false;
        // Use native vesper::vr::pistol::loadSlot to place the cartridge in the next empty chamber.
        int slot = pistol::loadSlot(barrel_index, head_ahead, rounds, capacity);
        if (chambers[static_cast<size_t>(slot)].has_value()) {
            // Fallback scan preserving circular order if chambers were selectively emptied.
            for (int offset = 0; offset < capacity; ++offset) {
                const int candidate = (slot + offset) % capacity;
                if (!chambers[static_cast<size_t>(candidate)].has_value()) {
                    slot = candidate;
                    break;
                }
            }
        }
        if (chambers[static_cast<size_t>(slot)].has_value()) return false;
        chambers[static_cast<size_t>(slot)] = ammo;
        return true;
    }

    std::optional<Ammo> fireChamber() noexcept {
        if (cylinder_open || capacity <= 0) return std::nullopt;
        const int slot = pistol::headSlot(barrel_index, head_ahead, capacity);
        std::optional<Ammo> fired = chambers[static_cast<size_t>(slot)];
        chambers[static_cast<size_t>(slot)] = std::nullopt;
        barrel_index = (barrel_index + 1) % capacity;
        return fired;
    }
};

struct RifleState {
    int weapon_index = 18;
    int capacity = 6;
    std::optional<Ammo> chambered_round{};
    std::vector<Ammo> magazine{};
    bool must_release_trigger = false;
    RifleLeverGesture lever_gesture{};

    void configure(int roster_index, Ammo fill_ammo = Ammo::Plain) {
        weapon_index = roster_index;
        const int cap = (roster_index >= 0 && roster_index < static_cast<int>(kRosterCount))
                            ? static_cast<int>(kRoster24[static_cast<size_t>(roster_index)].capacity)
                            : 6;
        capacity = std::max(1, cap);
        chambered_round = fill_ammo;
        magazine.assign(static_cast<size_t>(std::max(0, capacity - 1)), fill_ammo);
        must_release_trigger = false;
        lever_gesture = {};
    }

    bool isChambered() const noexcept { return chambered_round.has_value(); }

    int totalRounds() const noexcept {
        return static_cast<int>(magazine.size()) + (chambered_round.has_value() ? 1 : 0);
    }

    bool loadSidePort(Ammo ammo) {
        if (totalRounds() >= capacity) return false;
        magazine.push_back(ammo);
        return true;
    }

    bool cycleFromMagazine() {
        if (chambered_round.has_value() || magazine.empty()) return false;
        chambered_round = magazine.front();
        magazine.erase(magazine.begin());
        must_release_trigger = true; // Release gate: must release trigger before firing newly chambered round.
        return true;
    }
};

// ---------------------------------------------------------------------------
// 5. Combat Events & Verified Metrics
// ---------------------------------------------------------------------------

struct CombatEvent {
    std::string_view tag{};
    HitZone zone = HitZone::CoreSeal;
    int weapon_index = -1;
    Ammo ammo = Ammo::Plain;
    float hp_damage = 0.f;
    float sever_damage = 0.f;
    bool triggered_sever = false;
    bool triggered_rupture = false;
    bool flank_bonus = false;
    bool crouch_bonus = false;
};

struct SimMetrics {
    static constexpr int kFluidDropBudget = 96; // combat/physiology.md room budget

    std::array<bool, kRosterCount> weapons_used{};
    int ammo_cycles = 0;
    int cylinder_toggles = 0;
    int holster_swaps = 0;

    int sword_cuts = 0;
    int sword_thrusts = 0;
    int sword_parries = 0;
    int clean_plane_cuts = 0;
    int waggles_rejected = 0;

    int pistol_shots = 0;
    int pistol_dry_clicks = 0;
    int bolt_catch_ripostes = 0;

    int polearm_fluid_cuts = 0;
    int polearm_sweeps = 0;
    float polearm_sweep_hp_damage = 0.f;
    int polearm_spin_deflects = 0;
    int unbraced_polearm_rejected = 0;

    int rifle_shots = 0;
    int rifle_lever_cycles = 0;
    int rifle_release_gate_blocks = 0;
    int unbraced_rifle_rejected = 0;

    int head_bell_severs = 0;
    int weapon_arm_severs = 0;
    int legs_stilts_cripples = 0;
    int core_seal_ruptures = 0;
    int coup_de_grace_kills = 0;

    int flank_severs = 0;
    int crouch_leg_hits = 0;
    int evades = 0;

    int heavy_bone_shatters = 0;
    int cinder_cauterizes = 0;
    int bile_softens = 0;
    int aether_reveals = 0;

    int fluid_drops_active = 0;
    int fluid_pools_grounded = 0;
    int hitstops_triggered = 0;
    int frame_change_false_triggers = 0;

    size_t weaponsUsedCount() const noexcept {
        size_t n = 0;
        for (bool u : weapons_used) {
            if (u) ++n;
        }
        return n;
    }
};

// ---------------------------------------------------------------------------
// 6. Main Simulation: AnatomicalDismembermentSim
// ---------------------------------------------------------------------------

struct AnatomicalDismembermentSim {
    static constexpr float kFlankSeverMultiplier   = 1.50f;
    static constexpr float kCrouchLegMultiplier    = 1.35f;
    static constexpr float kCleanPlaneMultiplier   = 1.35f;
    static constexpr float kHeavyBoneMultiplier    = 1.65f;
    static constexpr float kBileArmorReduction     = 0.45f;
    static constexpr float kBoltCatchDiskRadiusM   = 0.28f;
    static constexpr float kFlankMinBearingDeg     = 35.f;
    static constexpr float kParryMaxAngleDeg       = 35.f;

    Quest3Rig q3{};
    PlayspaceLocomotion playspace{};
    AnatomyCombatant enemy{};
    EnemyProjectile projectile{};
    PistolState pistol_state{};
    RifleState rifle_state{};
    PolearmSpin polearm_spin{};

    Ammo selected_ammo = Ammo::Plain;
    float player_hp = 100.f;
    float player_max_hp = 100.f;
    float time_s = 0.f;
    float hitstop_s = 0.f;
    std::array<float, 2> melee_cooldown_s{0.f, 0.f};

    hands::Pose pending_stage_frame_change{};
    bool has_pending_stage_change = false;

    SimMetrics metrics{};
    std::vector<CombatEvent> recent_events{};

    AnatomicalDismembermentSim() {
        enemy.reset("ward_husk", {0.f, 0.f, -1.65f}, 0.f, 240.f);
        pistol_state.configure(12, Ammo::Plain);
        rifle_state.configure(18, Ammo::Plain);
    }

    bool configurePlayspace(const PhysicalRoom& room,
                            dungeon::Playspace stage,
                            std::optional<iron::Vec3> start_head = std::nullopt,
                            float clearance = 0.12f) {
        return playspace.configure(room, stage, start_head, clearance);
    }

    void spawnEnemy(std::string_view archetype, iron::Vec3 world_pos,
                    float facing_yaw = 0.f, float health = 240.f) noexcept {
        enemy.reset(archetype, world_pos, facing_yaw, health);
    }

    void equipHand(hands::Side side, int weapon_index) {
        q3.equipWeapon(side, weapon_index);
        if (weapon_index >= 0 && weapon_index < static_cast<int>(kRosterCount)) {
            const auto& spec = kRoster24[static_cast<size_t>(weapon_index)];
            if (spec.weapon_class == WeaponClass::Pistol) {
                pistol_state.configure(weapon_index, selected_ammo);
            } else if (spec.weapon_class == WeaponClass::Rifle) {
                rifle_state.configure(weapon_index, selected_ammo);
            } else if (spec.weapon_class == WeaponClass::Polearm) {
                polearm_spin = {};
            }
        }
    }

    hands::Pose applyStagePose(const hands::Pose& next_stage_pose) noexcept {
        const hands::Pose delta = playspace.setStagePose(next_stage_pose);
        pending_stage_frame_change = combat_iter::composePose(delta, pending_stage_frame_change);
        has_pending_stage_change = true;
        return delta;
    }

    hands::Pose returnToStageAnchor() noexcept {
        return applyStagePose({playspace.stage_anchor, {0.f, 0.f, 0.f, 1.f}});
    }

    void startEnemyTell(bool primary_weapon, float windup_s = 0.55f,
                        iron::Vec3 rail_dir = {0.f, 1.f, 0.f},
                        bool is_high_sweep = false, bool is_linear_thrust = false) noexcept {
        if (!enemy.alive()) return;
        if (primary_weapon && enemy.primary_tell_disarmed) {
            // Severed WeaponArm permanently disarms primary tells!
            enemy.tell = {};
            return;
        }
        enemy.tell.active = true;
        enemy.tell.is_primary_weapon_tell = primary_weapon;
        enemy.tell.windup_s = std::max(0.15f, windup_s);
        enemy.tell.elapsed_s = 0.f;
        enemy.tell.rail_dir = iron::unit(rail_dir, {0.f, 1.f, 0.f});
        enemy.tell.is_high_sweep = is_high_sweep;
        enemy.tell.is_linear_thrust = is_linear_thrust;
        enemy.tell.resolved = false;
        playspace.setNeutralAnchor(playspace.head_stage_pos, q3.rig.headYaw());
    }

    void spawnProjectile(iron::Vec3 origin, iron::Vec3 vel, float radius_m = 0.08f, float damage = 18.f) noexcept {
        projectile.active = true;
        projectile.pos = origin;
        projectile.prev_pos = origin;
        projectile.vel = vel;
        projectile.radius_m = radius_m;
        projectile.damage = damage;
        projectile.catchable = true;
    }

    void cycleAmmo(hands::Side side) {
        selected_ammo = nextAmmoType(selected_ammo);
        metrics.ammo_cycles += 1;
        q3.haptics.emitCylinderClick(side);
    }

    bool toggleCylinderLatch(hands::Side side) {
        const auto& h = q3.hand(side);
        if (h.equipped_weapon < 0 ||
            kRoster24[static_cast<size_t>(h.equipped_weapon)].weapon_class != WeaponClass::Pistol) {
            return false;
        }
        const bool open = pistol_state.toggleCylinderLatch();
        metrics.cylinder_toggles += 1;
        q3.haptics.emitCylinderClick(side);
        return open;
    }

    bool loadPistolRound(hands::Side side, Ammo ammo) {
        const bool ok = pistol_state.loadRound(ammo);
        if (ok) {
            q3.haptics.emitCylinderClick(side);
        }
        return ok;
    }

    bool loadRifleRound(Ammo ammo) {
        const bool ok = rifle_state.loadSidePort(ammo);
        if (ok) {
            q3.haptics.emitCylinderClick(q3.rig.primary_hand);
        }
        return ok;
    }

    bool isFlankingEnemy() const noexcept {
        if (!enemy.alive()) return false;
        const iron::Vec3 head_w = playspace.headWorldPos();
        const iron::Vec3 to_player{head_w.x - enemy.pos.x, 0.f, head_w.z - enemy.pos.z};
        const float dist = iron::length(to_player);
        if (dist <= 1e-4f) return false;
        const iron::Vec3 dir = to_player * (1.f / dist);
        const float cos_ang = std::clamp(iron::dot(enemy.forwardDir(), dir), -1.f, 1.f);
        const float deg = std::acos(cos_ang) * (180.f / iron::pi);
        return deg >= kFlankMinBearingDeg || playspace.dodge_lean_active;
    }

    // Selects the anatomical hit zone closest to a 6DoF melee sweep/thrust point.
    HitZone selectTargetZoneForMelee(const SixDoFHandState& hand,
                                     const AnatomicalWeaponProfile& prof,
                                     bool is_thrust) const noexcept {
        // Physical crouch targets LegsStilts directly unless thrusting into a grounded enemy's CoreSeal.
        if (playspace.crouched && !(is_thrust && enemy.grounded_coup_de_grace_open)) {
            return HitZone::LegsStilts;
        }
        if (is_thrust && (enemy.coreSealExposed() || enemy.grounded_coup_de_grace_open)) {
            return HitZone::CoreSeal;
        }
        const iron::Vec3 tip = hand.pose.p + hand.forwardAxis() * std::min(prof.reach_m, 1.10f);
        float best_d = 1e9f;
        HitZone best = prof.preferred_zone;
        for (size_t i = 0; i < static_cast<size_t>(HitZone::Count); ++i) {
            const auto z = static_cast<HitZone>(i);
            const float d = iron::length(tip - enemy.zoneWorldPos(z));
            if (d < best_d) {
                best_d = d;
                best = z;
            }
        }
        return best;
    }

    // Selects the anatomical hit zone intersected (or closest to) the aimed muzzle ray.
    HitZone selectTargetZoneForRanged(const SixDoFHandState& hand) const noexcept {
        const iron::Vec3 origin = hand.pose.p;
        const iron::Vec3 dir = hand.forwardAxis();
        float best_perp = 1e9f;
        HitZone best = playspace.crouched ? HitZone::LegsStilts : HitZone::CoreSeal;
        for (size_t i = 0; i < static_cast<size_t>(HitZone::Count); ++i) {
            const auto z = static_cast<HitZone>(i);
            const iron::Vec3 zp = enemy.zoneWorldPos(z);
            const iron::Vec3 to_z = zp - origin;
            const float t = iron::dot(to_z, dir);
            if (t <= 0.05f) continue;
            const iron::Vec3 closest = origin + dir * t;
            const float perp = iron::length(zp - closest);
            if (perp < best_perp) {
                best_perp = perp;
                best = z;
            }
        }
        return best;
    }

    bool isCutPlaneAligned(const SixDoFHandState& hand, HitZone z, float tolerance_deg) const noexcept {
        iron::Vec3 cut_n = iron::cross(hand.cut_dir, hand.forwardAxis());
        if (iron::length(cut_n) < 1e-4f) {
            cut_n = hand.upAxis();
        } else {
            cut_n = iron::unit(cut_n, hand.upAxis());
        }
        const iron::Vec3 joint_n = enemy.zonePlaneNormalWorld(z);
        const float cos_ang = std::min(1.f, std::abs(iron::dot(cut_n, joint_n)));
        const float deg = std::acos(cos_ang) * (180.f / iron::pi);
        return deg <= tolerance_deg;
    }

    std::vector<CombatEvent> drainEvents() {
        std::vector<CombatEvent> out;
        out.swap(recent_events);
        return out;
    }

    void step(float dt,
              const hands::Pose& head_stage,
              const TouchPlusInput& left_stage,
              const TouchPlusInput& right_stage) {
        if (dt <= 1e-6f) return;
        time_s += dt;
        if (hitstop_s > 0.f) {
            hitstop_s = std::max(0.f, hitstop_s - dt);
        }
        for (float& cd : melee_cooldown_s) {
            cd = std::max(0.f, cd - dt);
        }

        // 1. Update real room-scale playspace (zero artificial stick locomotion).
        playspace.update(dt, head_stage.p);

        const hands::Pose head_world = playspace.mapToWorld({playspace.head_stage_pos, head_stage.q});
        TouchPlusInput left_world = left_stage;
        TouchPlusInput right_world = right_stage;
        left_world.pose = playspace.mapToWorld(left_stage.pose);
        right_world.pose = playspace.mapToWorld(right_stage.pose);

        const hands::Pose stage_delta = has_pending_stage_change ? pending_stage_frame_change : hands::Pose{};
        pending_stage_frame_change = {};
        has_pending_stage_change = false;

        q3.update(dt, head_world, left_world, right_world, stage_delta);

        // 2. Face buttons: A/X cycles 5 vesper::Ammo types; B/Y toggles pistol cylinder eject latch.
        for (hands::Side side : {hands::Side::Left, hands::Side::Right}) {
            if (q3.primaryPressedEdge(side)) {
                cycleAmmo(side);
            }
            if (q3.secondaryPressedEdge(side)) {
                toggleCylinderLatch(side);
            }
            // Grip press near a Quest 3 tracked holster slot swaps weapon.
            if (q3.gripPressedEdge(side) && q3.nearestHolster(side).has_value()) {
                if (q3.tryHolsterSwap(side)) {
                    metrics.holster_swaps += 1;
                    const int wi = q3.hand(side).equipped_weapon;
                    if (wi >= 0) {
                        const auto& spec = kRoster24[static_cast<size_t>(wi)];
                        if (spec.weapon_class == WeaponClass::Pistol) {
                            pistol_state.configure(wi, selected_ammo);
                        } else if (spec.weapon_class == WeaponClass::Rifle) {
                            rifle_state.configure(wi, selected_ammo);
                        } else if (spec.weapon_class == WeaponClass::Polearm) {
                            polearm_spin = {};
                        }
                    }
                }
            }
        }

        // 3. Advance enemy timers, burn DoT, tell resolution, and projectile flight.
        updateEnemyAndProjectile(dt);

        // 4. Process 2H Polearm (strictly 2H, 3-mode via PolearmSpin) and 2H Lever Rifle.
        const int prim_wi = q3.primary().equipped_weapon;
        if (prim_wi >= 0 && prim_wi < static_cast<int>(kRosterCount)) {
            const WeaponClass prim_cls = kRoster24[static_cast<size_t>(prim_wi)].weapon_class;
            if (prim_cls == WeaponClass::Polearm) {
                processPolearm(dt, prim_wi);
            } else if (prim_cls == WeaponClass::Rifle) {
                processRifle(dt, prim_wi);
            }
        }

        // 5. Process 1H Swords and 1H Pistols on each hand independently.
        for (hands::Side side : {hands::Side::Left, hands::Side::Right}) {
            const int wi = q3.hand(side).equipped_weapon;
            if (wi < 0 || wi >= static_cast<int>(kRosterCount)) continue;
            const WeaponClass cls = kRoster24[static_cast<size_t>(wi)].weapon_class;
            if (cls == WeaponClass::Sword) {
                processSword(side, wi);
            } else if (cls == WeaponClass::Pistol) {
                processPistol(side, wi);
            }
        }
    }

private:
    void addFluidDrops(int drops, int pools) noexcept {
        metrics.fluid_drops_active = std::min(SimMetrics::kFluidDropBudget, metrics.fluid_drops_active + drops);
        metrics.fluid_pools_grounded += pools;
    }

    void triggerHitstop(float seconds) noexcept {
        hitstop_s = std::max(hitstop_s, seconds);
        metrics.hitstops_triggered += 1;
    }

    void applyAnatomicalHit(hands::Side hand_side,
                            int weapon_index,
                            HitZone zone,
                            float base_hp_dmg,
                            float base_sever_dmg,
                            bool is_thrust,
                            bool clean_plane,
                            std::optional<Ammo> ammo_used) {
        if (!enemy.alive()) return;
        const auto prof = anatomicalProfile(static_cast<size_t>(weapon_index));
        metrics.weapons_used[static_cast<size_t>(weapon_index)] = true;

        auto& zs = enemy.zone(zone);
        const bool flank = isFlankingEnemy();
        const bool crouch_leg = (playspace.crouched && zone == HitZone::LegsStilts);

        float sever_mult = prof.sever_multiplier;
        if (flank) sever_mult *= kFlankSeverMultiplier;
        if (crouch_leg) {
            sever_mult *= kCrouchLegMultiplier;
            metrics.crouch_leg_hits += 1;
        }
        if (clean_plane) {
            sever_mult *= kCleanPlaneMultiplier;
            metrics.clean_plane_cuts += 1;
        }
        if (enemy.parry_counter_timer_s > 0.f) {
            sever_mult *= 1.35f;
        }

        // Apply 5 vesper::Ammo anatomical effects.
        Ammo ammo_tag = ammo_used.value_or(Ammo::Plain);
        if (ammo_used.has_value()) {
            switch (*ammo_used) {
                case Ammo::Plain:
                    break;
                case Ammo::Heavy:
                    if (zone != HitZone::CoreSeal) {
                        sever_mult *= kHeavyBoneMultiplier;
                        enemy.stagger_timer_s = std::max(enemy.stagger_timer_s, 0.45f);
                        metrics.heavy_bone_shatters += 1;
                    }
                    break;
                case Ammo::Cinder:
                    zs.cauterized = true;
                    enemy.cauterized_burning = true;
                    enemy.burn_timer_s = std::max(enemy.burn_timer_s, 3.0f);
                    metrics.cinder_cauterizes += 1;
                    recent_events.push_back({"+CINDER CAUTERIZE", zone, weapon_index, Ammo::Cinder, 0.f, 0.f, false, false, flank, crouch_leg});
                    break;
                case Ammo::Bile:
                    if (!zs.bile_softened) {
                        zs.bile_softened = true;
                        zs.armor_plating = std::max(0.f, zs.armor_plating - kBileArmorReduction);
                        metrics.bile_softens += 1;
                        recent_events.push_back({"+BILE SOFTEN", zone, weapon_index, Ammo::Bile, 0.f, 0.f, false, false, flank, crouch_leg});
                    }
                    break;
                case Ammo::Aether:
                    if (!enemy.zone(HitZone::CoreSeal).seam_revealed) {
                        enemy.zone(HitZone::CoreSeal).seam_revealed = true;
                        metrics.aether_reveals += 1;
                        recent_events.push_back({"+AETHER REVEAL", HitZone::CoreSeal, weapon_index, Ammo::Aether, 0.f, 0.f, false, false, flank, crouch_leg});
                    }
                    break;
            }
        }

        const float eff_armor = std::max(0.f, zs.armor_plating * (1.f - prof.armor_pierce));
        const float final_hp = base_hp_dmg * (1.f - eff_armor * 0.5f);
        const float final_sever = base_sever_dmg * sever_mult * (1.f - eff_armor);

        enemy.hp = std::max(0.f, enemy.hp - final_hp);
        zs.integrity = std::max(0.f, zs.integrity - final_sever);
        addFluidDrops(10, 1);

        bool triggered_sever = false;
        bool triggered_rupture = false;
        std::string_view tag = clean_plane ? "+CLEAN PLANE" : "+SURGICAL HIT";

        // Grounded coup-de-grace instant execution on crippled enemy!
        if (enemy.grounded_coup_de_grace_open && (is_thrust || zone == HitZone::CoreSeal || zone == HitZone::HeadBell)) {
            enemy.core_ruptured = true;
            enemy.hp = 0.f;
            enemy.zone(HitZone::CoreSeal).severed = true;
            enemy.zone(HitZone::CoreSeal).integrity = 0.f;
            triggered_rupture = true;
            triggered_sever = true;
            metrics.core_seal_ruptures += 1;
            metrics.coup_de_grace_kills += 1;
            q3.haptics.emitLimbSever(hand_side, 1.0f);
            triggerHitstop(0.075f);
            addFluidDrops(24, 2);
            tag = "+COUP DE GRACE";
        } else if (zone == HitZone::CoreSeal &&
                   enemy.coreSealExposed() &&
                   (is_thrust || prof.armor_pierce >= 0.45f || zs.seam_revealed || zs.integrity <= 0.f)) {
            // Piercing exposed CoreSeal triggers instant rupture!
            enemy.core_ruptured = true;
            enemy.hp = 0.f;
            zs.severed = true;
            zs.integrity = 0.f;
            triggered_rupture = true;
            triggered_sever = true;
            metrics.core_seal_ruptures += 1;
            q3.haptics.emitLimbSever(hand_side, 1.0f);
            triggerHitstop(0.075f);
            addFluidDrops(24, 2);
            tag = "+CORE RUPTURE";
        } else if (!zs.severed && zs.integrity <= 0.f) {
            zs.severed = true;
            triggered_sever = true;
            enemy.detached_parts += 1;
            q3.haptics.emitLimbSever(hand_side, 1.0f);
            triggerHitstop(0.065f);
            addFluidDrops(18, 2);
            if (flank) {
                metrics.flank_severs += 1;
            }
            switch (zone) {
                case HitZone::HeadBell:
                    enemy.bell_shattered = true;
                    enemy.stagger_timer_s = std::max(enemy.stagger_timer_s, 1.10f);
                    metrics.head_bell_severs += 1;
                    tag = "+BELL SHATTER";
                    break;
                case HitZone::WeaponArm:
                    enemy.primary_tell_disarmed = true;
                    if (enemy.tell.active && enemy.tell.is_primary_weapon_tell) {
                        enemy.tell.active = false;
                        enemy.tell.resolved = true;
                    }
                    enemy.stagger_timer_s = std::max(enemy.stagger_timer_s, 0.85f);
                    metrics.weapon_arm_severs += 1;
                    tag = "+DISARM SEVER";
                    break;
                case HitZone::LegsStilts:
                    enemy.legs_crippled = true;
                    enemy.advance_speed_mps = enemy.base_advance_speed_mps * 0.5f;
                    enemy.grounded_coup_de_grace_open = true;
                    enemy.stagger_timer_s = std::max(enemy.stagger_timer_s, 1.25f);
                    metrics.legs_stilts_cripples += 1;
                    tag = "+HAMSTRING CRIPPLE";
                    break;
                case HitZone::CoreSeal:
                case HitZone::Count:
                    break;
            }
        } else if (flank) {
            tag = "+FLANK SEVER";
        } else if (crouch_leg) {
            tag = "+LOW SEVER";
        }

        recent_events.push_back(CombatEvent{
            tag, zone, weapon_index, ammo_tag, final_hp, final_sever,
            triggered_sever, triggered_rupture, flank, crouch_leg
        });
    }

    void updateEnemyAndProjectile(float dt) {
        if (enemy.alive()) {
            if (enemy.stagger_timer_s > 0.f) {
                enemy.stagger_timer_s = std::max(0.f, enemy.stagger_timer_s - dt);
            }
            if (enemy.parry_counter_timer_s > 0.f) {
                enemy.parry_counter_timer_s = std::max(0.f, enemy.parry_counter_timer_s - dt);
            }
            if (enemy.cauterized_burning && enemy.burn_timer_s > 0.f) {
                enemy.burn_timer_s = std::max(0.f, enemy.burn_timer_s - dt);
                enemy.hp = std::max(1.f, enemy.hp - 6.f * dt);
                if (enemy.burn_timer_s <= 0.f) {
                    enemy.cauterized_burning = false;
                }
            }
            if (enemy.tell.active && !enemy.tell.resolved) {
                enemy.tell.elapsed_s += dt;
                if (enemy.tell.elapsed_s >= enemy.tell.windup_s) {
                    enemy.tell.resolved = true;
                    enemy.tell.active = false;
                    // Check physical playspace evasion (crouch vs high sweep, sidestep vs linear thrust).
                    const bool evaded =
                        (enemy.tell.is_high_sweep && playspace.crouched) ||
                        (enemy.tell.is_linear_thrust && playspace.dodge_lean_active) ||
                        (!enemy.tell.is_high_sweep && !enemy.tell.is_linear_thrust && playspace.dodge_lean_active);
                    if (evaded) {
                        metrics.evades += 1;
                        recent_events.push_back({"+EVADE", HitZone::CoreSeal, -1, selected_ammo, 0.f, 0.f, false, false, true, playspace.crouched});
                    } else {
                        player_hp = std::max(0.f, player_hp - 18.f);
                    }
                }
            }
        }

        if (projectile.active) {
            projectile.prev_pos = projectile.pos;
            projectile.pos = projectile.pos + projectile.vel * dt;
            if (iron::length(projectile.pos - playspace.headWorldPos()) > 12.f) {
                projectile.active = false;
            }
        }
    }

    bool tryMeleeParry(hands::Side side, int weapon_index) {
        if (!enemy.alive() || !enemy.tell.active || enemy.tell.resolved) return false;
        const auto& spec = kRoster24[static_cast<size_t>(weapon_index)];
        const float remaining = enemy.tell.windup_s - enemy.tell.elapsed_s;
        if (remaining > spec.parry_window_s * 2.5f) return false;

        const auto& h = q3.hand(side);
        const iron::Vec3 blade_axis = h.forwardAxis();
        // Parry requires meeting the attack rail axis within kParryMaxAngleDeg.
        const float cos_ang = std::min(1.f, std::abs(iron::dot(blade_axis, enemy.tell.rail_dir)));
        const float deg = std::acos(cos_ang) * (180.f / iron::pi);
        if (deg > kParryMaxAngleDeg) return false;

        enemy.tell.active = false;
        enemy.tell.resolved = true;
        enemy.parry_counter_timer_s = 1.15f;
        enemy.stagger_timer_s = std::max(enemy.stagger_timer_s, 0.75f);
        metrics.sword_parries += 1;
        metrics.weapons_used[static_cast<size_t>(weapon_index)] = true;
        q3.haptics.emitParryClang(side);
        triggerHitstop(0.055f);
        recent_events.push_back({"+PARRY", HitZone::WeaponArm, weapon_index, selected_ammo, 0.f, 0.f, false, false, false, false});
        return true;
    }

    void processSword(hands::Side side, int weapon_index) {
        const auto& h = q3.hand(side);
        const auto& spec = kRoster24[static_cast<size_t>(weapon_index)];
        const auto prof = anatomicalProfile(static_cast<size_t>(weapon_index));
        const size_t si = static_cast<size_t>(side);

        // Check physical parry first while an enemy tell is active.
        if (tryMeleeParry(side, weapon_index)) {
            melee_cooldown_s[si] = 0.14f;
            return;
        }

        if (melee_cooldown_s[si] > 0.f || !enemy.alive()) return;
        const float dist = iron::length(h.pose.p - enemy.pos);
        const float reach_limit = spec.length_m + 1.55f;

        if (h.thrust_qualified && dist <= reach_limit) {
            metrics.sword_thrusts += 1;
            const HitZone z = selectTargetZoneForMelee(h, prof, true);
            applyAnatomicalHit(side, weapon_index, z, spec.base_damage * 1.15f, spec.posture_damage * 1.20f,
                               true, true, std::nullopt);
            melee_cooldown_s[si] = 0.18f;
            return;
        }

        if (h.cut_qualified && dist <= reach_limit) {
            metrics.sword_cuts += 1;
            const HitZone z = selectTargetZoneForMelee(h, prof, false);
            const bool clean = isCutPlaneAligned(h, z, prof.plane_tolerance_deg);
            applyAnatomicalHit(side, weapon_index, z, spec.base_damage, spec.posture_damage * 1.15f,
                               false, clean, std::nullopt);
            melee_cooldown_s[si] = 0.18f;
            return;
        }

        // Short wrist waggle rejection tracking.
        if (h.speed_mps >= SixDoFHandState::kCutMinSpeedMps &&
            h.cut_duration_s > 0.f && h.cut_duration_s < SixDoFHandState::kCutMinDurationS &&
            !h.cut_qualified && !h.thrust_qualified) {
            metrics.waggles_rejected += 1;
        }
    }

    void processPolearm(float dt, int weapon_index) {
        const auto& spec = kRoster24[static_cast<size_t>(weapon_index)];
        const auto prof = anatomicalProfile(static_cast<size_t>(weapon_index));
        const hands::Side prim_side = q3.rig.primary_hand;
        const auto& prim = q3.primary();
        const auto& supp = q3.support();
        const size_t si = static_cast<size_t>(prim_side);

        // Strictly two-handed enforcement.
        if (!q3.twoHandedBraced()) {
            polearm_spin = {};
            if (prim.cut_qualified || prim.thrust_qualified) {
                metrics.unbraced_polearm_rejected += 1;
            }
            return;
        }

        // Feed native PolearmSpin with both braced grips.
        const bool sweep_completed = polearm_spin.step(
            dt, prim.pose.p, supp.pose.p, q3.rig.head, q3.rig.headYaw(), spec.length_m);

        // Mode 3: Front pinwheel spin blocks projectiles ONLY (0 melee HP damage).
        if (polearm_spin.shield && projectile.active) {
            if (polearm_spin.intercept(projectile.prev_pos, projectile.pos, projectile.radius_m).has_value()) {
                projectile.active = false;
                metrics.polearm_spin_deflects += 1;
                metrics.weapons_used[static_cast<size_t>(weapon_index)] = true;
                q3.haptics.emitParryClang(prim_side);
                q3.haptics.emitParryClang(prim_side == hands::Side::Right ? hands::Side::Left : hands::Side::Right);
                triggerHitstop(0.055f);
                recent_events.push_back({"+SPIN DEFLECT", HitZone::CoreSeal, weapon_index, selected_ammo, 0.f, 0.f, false, false, false, false});
                return;
            }
        }

        // Mode 2: Around-body / overhead sweep deals strictly 0.0 HP damage, shatters guard & trips LegsStilts.
        if (sweep_completed && enemy.alive()) {
            metrics.polearm_sweeps += 1;
            metrics.weapons_used[static_cast<size_t>(weapon_index)] = true;
            // Strictly 0.0f HP damage!
            metrics.polearm_sweep_hp_damage += 0.0f;
            enemy.guard = std::max(0.f, enemy.guard - spec.guard_pressure * 1.45f);
            if (enemy.guard <= 0.f) {
                enemy.guard_broken = true;
            }
            enemy.stagger_timer_s = std::max(enemy.stagger_timer_s, 0.90f);
            enemy.zone(HitZone::LegsStilts).integrity =
                std::max(1.f, enemy.zone(HitZone::LegsStilts).integrity - spec.guard_pressure * 0.45f);
            if (enemy.tell.active) {
                enemy.tell.active = false;
                enemy.tell.resolved = true;
            }
            q3.haptics.emitParryClang(prim_side);
            triggerHitstop(0.055f);
            recent_events.push_back({"+GUARD SHATTER", HitZone::LegsStilts, weapon_index, selected_ammo, 0.0f, 0.f, false, false, false, false});
            return;
        }

        // Mode 1: Fluid cut (only when NOT winding/shielding a spin).
        if (polearm_spin.winding || polearm_spin.shield) return;
        if (melee_cooldown_s[si] > 0.f || !enemy.alive()) return;

        const float dist = iron::length(prim.pose.p - enemy.pos);
        const float reach_limit = spec.length_m + 1.65f;
        if ((prim.cut_qualified || prim.thrust_qualified) && dist <= reach_limit) {
            metrics.polearm_fluid_cuts += 1;
            const bool is_thrust = prim.thrust_qualified;
            const HitZone z = selectTargetZoneForMelee(prim, prof, is_thrust);
            const bool clean = is_thrust || isCutPlaneAligned(prim, z, prof.plane_tolerance_deg);
            applyAnatomicalHit(prim_side, weapon_index, z, spec.base_damage, spec.posture_damage * 1.25f,
                               is_thrust, clean, std::nullopt);
            melee_cooldown_s[si] = 0.22f;
        }
    }

    void processPistol(hands::Side side, int weapon_index) {
        if (pistol_state.weapon_index != weapon_index) {
            pistol_state.configure(weapon_index, selected_ammo);
        }
        if (!q3.triggerPressedEdge(side)) return;

        const auto& h = q3.hand(side);
        const auto& spec = kRoster24[static_cast<size_t>(weapon_index)];

        // Bolt-catch riposte: intercepting an incoming projectile inside the pistol's
        // interception disk fires a free counter shot without decrementing the cylinder!
        if (projectile.active && projectile.catchable && !pistol_state.cylinder_open) {
            const iron::Vec3 muzzle = h.pose.p + h.forwardAxis() * 0.22f;
            const float d = iron::length(projectile.pos - muzzle);
            if (d <= kBoltCatchDiskRadiusM + projectile.radius_m) {
                projectile.active = false;
                metrics.bolt_catch_ripostes += 1;
                metrics.weapons_used[static_cast<size_t>(weapon_index)] = true;
                q3.haptics.emitParryClang(side);
                triggerHitstop(0.055f);
                if (enemy.alive()) {
                    const HitZone z = enemy.coreSealExposed() ? HitZone::CoreSeal : HitZone::WeaponArm;
                    applyAnatomicalHit(side, weapon_index, z, spec.base_damage * 1.30f,
                                       spec.posture_damage * 1.35f, false, true, selected_ammo);
                }
                recent_events.push_back({"+BOLT RIPOSTE", HitZone::WeaponArm, weapon_index, selected_ammo, 0.f, 0.f, false, false, false, false});
                return;
            }
        }

        const auto fired = pistol_state.fireChamber();
        if (!fired.has_value()) {
            metrics.pistol_dry_clicks += 1;
            q3.haptics.emitCylinderClick(side, 0.7f);
            return;
        }

        metrics.pistol_shots += 1;
        metrics.weapons_used[static_cast<size_t>(weapon_index)] = true;
        if (enemy.alive()) {
            const HitZone z = selectTargetZoneForRanged(h);
            applyAnatomicalHit(side, weapon_index, z, spec.base_damage, spec.posture_damage * 1.15f,
                               false, false, *fired);
        }
    }

    void processRifle(float dt, int weapon_index) {
        if (rifle_state.weapon_index != weapon_index) {
            rifle_state.configure(weapon_index, selected_ammo);
        }
        const hands::Side prim_side = q3.rig.primary_hand;
        const auto& prim = q3.primary();
        const auto& spec = kRoster24[static_cast<size_t>(weapon_index)];

        // Release gate clears only when trigger is physically released below threshold.
        if (!prim.trigger_held && q3.touchState(prim_side).current.trigger < TouchPlusInput::kReleaseThreshold) {
            rifle_state.must_release_trigger = false;
        }

        const bool braced = q3.twoHandedBraced();
        const auto brace = q3.bracePair();

        // Trigger pull attempt to fire.
        if (q3.triggerPressedEdge(prim_side)) {
            if (!braced) {
                metrics.unbraced_rifle_rejected += 1;
                return;
            }
            if (rifle_state.must_release_trigger) {
                metrics.rifle_release_gate_blocks += 1;
                return;
            }
            if (!rifle_state.isChambered()) {
                q3.haptics.emitCylinderClick(prim_side, 0.75f);
                return;
            }
            const Ammo fired = *rifle_state.chambered_round;
            rifle_state.chambered_round.reset();
            metrics.rifle_shots += 1;
            metrics.weapons_used[static_cast<size_t>(weapon_index)] = true;
            if (enemy.alive()) {
                const HitZone z = selectTargetZoneForRanged(prim);
                applyAnatomicalHit(prim_side, weapon_index, z, spec.base_damage, spec.posture_damage * 1.30f,
                                   false, false, fired);
            }
        }

        // Attempting to refire while still holding trigger after cycling is blocked by the release gate.
        if (braced && prim.trigger_held && rifle_state.isChambered() && rifle_state.must_release_trigger) {
            // Release gate actively holding until trigger < kReleaseThreshold.
            return;
        }

        // Manual RifleLeverGesture while braced AND trigger held AND chamber empty.
        if (braced && prim.trigger_held && !rifle_state.isChambered() && !rifle_state.magazine.empty()) {
            const iron::Quaternion orient = prim.pose.q;
            if (rifle_state.lever_gesture.sample(prim.pose, q3.rig.head.p, dt,
                                                 prim.trigger_held, rifle_state.isChambered(),
                                                 brace, orient)) {
                if (rifle_state.cycleFromMagazine()) {
                    metrics.rifle_lever_cycles += 1;
                    q3.haptics.emitLeverSnap(prim_side);
                    recent_events.push_back({"+LEVER SNAP", HitZone::CoreSeal, weapon_index, selected_ammo, 0.f, 0.f, false, false, false, false});
                }
            }
        } else {
            // Reset lever gesture cleanly when not in active hold-and-cycle state.
            rifle_state.lever_gesture.sample(prim.pose, q3.rig.head.p, dt,
                                             prim.trigger_held, rifle_state.isChambered(),
                                             brace, prim.pose.q);
        }
    }
};

} // namespace vesper::vr::anatomical_dismemberment
