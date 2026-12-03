// Iteration 02 — Ossuary Deflection & Posture Duel (6DoF Sekiro x Bloodborne Trick-Arsenal)
// Self-contained C++20 combat simulation built on roster_24.hpp, native 6DoF VR gestures,
// and real room-scale PlayspaceLocomotion (clearWalkingRoom).
#pragma once

#include "../roster_24.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace vesper::vr::posture_duel {

using namespace vesper::vr::combat_iter;

// ---------------------------------------------------------------------------
// 1. Constants & Combat Rules
// ---------------------------------------------------------------------------

inline constexpr float kPerfectDeflectMaxAngleDeg = 35.0f;
inline constexpr float kImperfectBlockMaxAngleDeg = 70.0f;
inline constexpr float kNominalDeflectWindowS     = 0.110f;
inline constexpr float kDeflectHitstopS           = 0.055f;
inline constexpr float kDeathblowHitstopS         = 0.075f;
inline constexpr float kBackstepMinM              = 0.22f;
inline constexpr float kVisceralReachBufferM      = 0.72f; // shoulder-to-grip extension
inline constexpr float kBoltCatchDiskRadiusM      = 0.26f;

enum class DefenseOutcome : uint8_t {
    None = 0,
    PerfectDeflection,
    ImperfectBlock,
    PlayerPostureBroken,
    MikiriCounter,
    CrouchBackstepEvade,
    SidestepEvade,
    UnblockedHit,
};

enum class ActionEvent : uint8_t {
    None = 0,
    SwordCut,
    SwordThrust,
    PerfectDeflect,
    ImperfectBlock,
    PlayerPostureBreak,
    PistolShot,
    PistolParryInterrupt,
    PistolBoltCatch,
    PistolFreeRiposte,
    PolearmFluidCut,
    PolearmGuardSweep,
    PolearmSpinDeflect,
    RifleShot,
    RifleArmorShatter,
    RifleLeverCycle,
    MikiriCounter,
    PerilousEvade,
    VisceralDeathblow,
};

// ---------------------------------------------------------------------------
// 2. Pistol & Lever-Rifle Mechanical State (preserving all Vesper weapon rules)
// ---------------------------------------------------------------------------

struct PistolState {
    int weapon_index = 12; // baroness_glass (6-round)
    int capacity = 6;
    int cylinder_index = 0;
    bool head_ahead = false;
    bool cylinder_open = false;
    bool free_riposte_armed = false;
    std::array<std::optional<Ammo>, 12> chambers{};

    void configure(int idx, Ammo initial_fill = Ammo::Plain, bool fill_all = true) {
        const auto& spec = weaponByIndex(static_cast<size_t>(idx));
        weapon_index = idx;
        capacity = std::clamp<int>(spec.capacity, 1, 12);
        cylinder_index = 0;
        head_ahead = false;
        cylinder_open = false;
        free_riposte_armed = false;
        chambers.fill(std::nullopt);
        if (fill_all) {
            for (int i = 0; i < capacity; ++i) chambers[static_cast<size_t>(i)] = initial_fill;
        }
    }

    int loadedCount() const noexcept {
        int n = 0;
        for (int i = 0; i < capacity; ++i) {
            if (chambers[static_cast<size_t>(i)].has_value()) ++n;
        }
        return n;
    }

    // Sideways flick opens/closes cylinder while strictly preserving loaded rounds.
    void openCylinder() noexcept { cylinder_open = true; }
    void closeCylinder() noexcept { cylinder_open = false; }

    bool loadRound(Ammo type) noexcept {
        if (!cylinder_open) return false;
        const int rounds = loadedCount();
        if (rounds >= capacity) return false;
        // Prefer canonical loadSlot if empty, otherwise first empty chamber after headSlot.
        const int preferred = vesper::vr::pistol::loadSlot(cylinder_index, head_ahead, rounds, capacity);
        if (!chambers[static_cast<size_t>(preferred)].has_value()) {
            chambers[static_cast<size_t>(preferred)] = type;
            return true;
        }
        const int head = vesper::vr::pistol::headSlot(cylinder_index, head_ahead, capacity);
        for (int offset = 0; offset < capacity; ++offset) {
            const int slot = (head + offset) % capacity;
            if (!chambers[static_cast<size_t>(slot)].has_value()) {
                chambers[static_cast<size_t>(slot)] = type;
                return true;
            }
        }
        return false;
    }

    std::optional<Ammo> fireRound() noexcept {
        if (cylinder_open) return std::nullopt;
        const int head = vesper::vr::pistol::headSlot(cylinder_index, head_ahead, capacity);
        auto round = chambers[static_cast<size_t>(head)];
        if (!round.has_value()) {
            // Advance cylinder on dry click, return nullopt
            cylinder_index = (cylinder_index + 1) % capacity;
            return std::nullopt;
        }
        chambers[static_cast<size_t>(head)].reset();
        cylinder_index = (cylinder_index + 1) % capacity;
        return round;
    }

    // Interception disk catches a marked enemy bolt, chambering +1 free Aether
    // round (preserving loaded chambers) and arming a free Riposte.
    bool catchBoltIntoChamber() noexcept {
        free_riposte_armed = true;
        const int head = vesper::vr::pistol::headSlot(cylinder_index, head_ahead, capacity);
        if (!chambers[static_cast<size_t>(head)].has_value()) {
            chambers[static_cast<size_t>(head)] = Ammo::Aether;
            return true;
        }
        for (int offset = 1; offset < capacity; ++offset) {
            const int slot = (head + offset) % capacity;
            if (!chambers[static_cast<size_t>(slot)].has_value()) {
                chambers[static_cast<size_t>(slot)] = Ammo::Aether;
                return true;
            }
        }
        return false; // cylinder already full; free riposte still armed
    }
};

struct RifleState {
    int weapon_index = 18; // abbey_positive
    int capacity = 6;
    std::vector<Ammo> magazine{};
    std::optional<Ammo> chambered{};
    bool must_release_trigger = false;
    RifleLeverGesture lever_gesture{};

    void configure(int idx, Ammo initial_fill = Ammo::Heavy, bool load_full = true) {
        const auto& spec = weaponByIndex(static_cast<size_t>(idx));
        weapon_index = idx;
        capacity = std::clamp<int>(spec.capacity, 1, 8);
        magazine.clear();
        chambered.reset();
        must_release_trigger = false;
        lever_gesture = {};
        if (load_full) {
            chambered = initial_fill;
            for (int i = 1; i < capacity; ++i) magazine.push_back(initial_fill);
        }
    }

    int totalRounds() const noexcept {
        return static_cast<int>(magazine.size()) + (chambered.has_value() ? 1 : 0);
    }

    // Side-port single-round loading into tubular magazine.
    bool loadSidePort(Ammo type) {
        if (static_cast<int>(magazine.size()) >= capacity) return false;
        magazine.push_back(type);
        return true;
    }

    // Manual lever cycle via native RifleLeverGesture (strictly foregrip-braced,
    // trigger held while chamber is empty, physical down-and-back stroke).
    bool updateLever(float dt, const SixDoFRig& rig) {
        if (!rig.primary().trigger_held) {
            must_release_trigger = false;
        }
        const auto brace = rig.bracePair();
        const bool cycled = lever_gesture.sample(
            rig.primary().pose,
            rig.head.p,
            dt,
            rig.primary().trigger_held,
            chambered.has_value(),
            brace,
            rig.primary().pose.q);
        if (cycled) {
            if (!magazine.empty()) {
                chambered = magazine.front();
                magazine.erase(magazine.begin());
            }
            must_release_trigger = true; // trigger release required before next shot
            return true;
        }
        return false;
    }

    bool canFire(const SixDoFRig& rig) const noexcept {
        return rig.two_handed_braced && chambered.has_value() && !must_release_trigger;
    }

    std::optional<Ammo> fire(const SixDoFRig& rig) noexcept {
        if (!canFire(rig)) return std::nullopt;
        auto round = chambered;
        chambered.reset();
        return round;
    }
};

// ---------------------------------------------------------------------------
// 3. Enemy Attack Rails, Perilous Tells, Projectiles & Posture State
// ---------------------------------------------------------------------------

enum class AttackKind : uint8_t {
    HorizontalSlash = 0, // Deflectable: vertical blade/shaft rail {0, 1, 0}
    OverheadCleave,      // Deflectable: horizontal blade/shaft rail {1, 0, 0}
    DiagonalSlash,       // Deflectable: diagonal blade/shaft rail unit({1, 1, 0})
    PerilousThrust,      // Perilous: Mikiri Forward Lunge (>= 22 cm)
    PerilousSweep,       // Perilous: Physical Crouch (<= 1.15 m) or Backstep (>= 22 cm)
    PerilousOverhead,    // Perilous: Lateral Sidestep (>= 16 cm)
};

enum class EnemyPhase : uint8_t {
    Idle = 0,
    WindUp,
    Recovery,
    PostureBroken,
    Dead,
};

struct EnemyAttack {
    AttackKind kind = AttackKind::HorizontalSlash;
    iron::Vec3 deflect_target_axis{0, 1, 0};
    float windup_duration_s = 0.45f;
    float parry_interrupt_start_s = 0.14f;
    float parry_interrupt_end_s = 0.42f;
    float elapsed_s = 0.f;
    float hp_damage = 28.f;
    float posture_damage = 36.f;
    bool resolved = false;

    bool isPerilous() const noexcept {
        return kind == AttackKind::PerilousThrust ||
               kind == AttackKind::PerilousSweep ||
               kind == AttackKind::PerilousOverhead;
    }

    float timeToImpact() const noexcept {
        return std::max(0.f, windup_duration_s - elapsed_s);
    }

    bool inPistolParryWindow() const noexcept {
        return !resolved && elapsed_s >= parry_interrupt_start_s && elapsed_s <= parry_interrupt_end_s;
    }
};

struct EnemyProjectile {
    iron::Vec3 pos{};
    iron::Vec3 prev_pos{};
    iron::Vec3 vel{};
    float radius = 0.09f;
    float hp_damage = 18.f;
    float posture_damage = 24.f;
    bool marked = true;
    bool active = true;
};

struct Enemy {
    iron::Vec3 position{0.f, 0.f, -1.50f};
    iron::Vec3 weak_point_offset{0.f, 1.32f, 0.18f};
    float hp = 200.f;
    float max_hp = 200.f;
    float posture = 0.f;
    float max_posture = 100.f;
    float armor = 0.f;          // 0..1 armor reduction on normal posture hits; shattered by rifles
    bool guard_up = false;      // active enemy guard; shattered by polearm sweep or rifle
    int deathblow_stocks = 1;

    EnemyPhase phase = EnemyPhase::Idle;
    float phase_timer_s = 0.f;
    float posture_recovery_delay_s = 0.f;
    float cinder_burn_s = 0.f;
    float bile_vuln_s = 0.f;
    EnemyAttack attack{};

    iron::Vec3 weakPointWorld() const noexcept {
        return position + weak_point_offset;
    }

    bool isVisceralExposed() const noexcept {
        return phase == EnemyPhase::PostureBroken && hp > 0.f;
    }

    void addPosture(float amount, bool ignore_armor = false) noexcept {
        if (phase == EnemyPhase::Dead || amount <= 0.f) return;
        float mult = (bile_vuln_s > 0.f) ? 1.25f : 1.0f;
        if (!ignore_armor && armor > 0.f) {
            mult *= (1.f - 0.55f * std::clamp(armor, 0.f, 1.f));
        }
        posture = std::min(max_posture, posture + amount * mult);
        posture_recovery_delay_s = 1.6f;
        if (posture >= max_posture && phase != EnemyPhase::PostureBroken) {
            phase = EnemyPhase::PostureBroken;
            phase_timer_s = 2.4f;
            attack.resolved = true;
            guard_up = false;
        }
    }

    void addHpDamage(float amount) noexcept {
        if (phase == EnemyPhase::Dead || amount <= 0.f) return;
        hp = std::max(0.f, hp - amount);
        if (hp <= 0.f) {
            phase = EnemyPhase::Dead;
            attack.resolved = true;
        }
    }
};

struct PlayerState {
    float hp = 100.f;
    float max_hp = 100.f;
    float posture = 0.f;
    float max_posture = 100.f;
    float stagger_s = 0.f;
    float posture_recovery_delay_s = 0.f;
    float counter_bonus_s = 0.f;

    bool guard_aligned_prev = false;
    float guard_raise_time_s = -10.f;
    float last_deflect_angle_deg = 180.f;
};

struct DuelMetrics {
    int perfect_deflections = 0;
    int imperfect_blocks = 0;
    int player_posture_breaks = 0;
    int hitstop_triggers = 0;
    int pistol_parry_interrupts = 0;
    int bolt_catch_ripostes = 0;
    int polearm_fluid_cuts = 0;
    int polearm_guard_sweeps = 0;
    int polearm_spin_deflects = 0;
    int rifle_lever_cycles = 0;
    int rifle_armor_shatters = 0;
    int mikiri_counters = 0;
    int crouch_backstep_evades = 0;
    int sidestep_evades = 0;
    int visceral_deathblows = 0;
    int frame_change_false_triggers = 0;
    uint32_t weapons_used_mask = 0;

    void markWeaponUsed(int idx) noexcept {
        if (idx >= 0 && idx < static_cast<int>(kRosterCount)) {
            weapons_used_mask |= (uint32_t{1} << static_cast<unsigned>(idx));
        }
    }

    int uniqueWeaponsUsed() const noexcept {
        int count = 0;
        for (unsigned i = 0; i < kRosterCount; ++i) {
            if ((weapons_used_mask & (uint32_t{1} << i)) != 0u) ++count;
        }
        return count;
    }
};

// ---------------------------------------------------------------------------
// 4. PostureDuelSim — Main 6DoF Sekiro x Bloodborne Simulation
// ---------------------------------------------------------------------------

class PostureDuelSim {
public:
    SixDoFRig rig{};
    PlayspaceLocomotion locomotion{};
    PolearmSpin polearm_spin{};
    PistolState pistol{};
    RifleState rifle{};
    PlayerState player{};
    Enemy enemy{};
    std::vector<EnemyProjectile> projectiles{};
    DuelMetrics metrics{};

    float sim_time_s = 0.f;
    float hitstop_remaining_s = 0.f;
    DefenseOutcome last_defense = DefenseOutcome::None;
    ActionEvent last_event = ActionEvent::None;

    void configurePlayspace(const PhysicalRoom& room,
                            dungeon::Playspace stage,
                            iron::Vec3 start_head = {0.f, 1.66f, 0.f},
                            float clearance = 0.12f) {
        locomotion.configure(room, stage, start_head, clearance);
    }

    void equipPrimary(int weapon_index, Ammo initial_ammo = Ammo::Plain) {
        rig.equipWeapon(rig.primary_hand, weapon_index);
        const auto& spec = weaponByIndex(static_cast<size_t>(weapon_index));
        if (spec.weapon_class == WeaponClass::Pistol) {
            pistol.configure(weapon_index, initial_ammo, true);
        } else if (spec.weapon_class == WeaponClass::Rifle) {
            rifle.configure(weapon_index, initial_ammo, true);
        } else if (spec.weapon_class == WeaponClass::Polearm) {
            polearm_spin = {};
        }
        player.guard_aligned_prev = false;
        player.guard_raise_time_s = -10.f;
    }

    void equipOffhandPistol(int weapon_index, Ammo initial_ammo = Ammo::Plain) {
        const hands::Side off = (rig.primary_hand == hands::Side::Right) ? hands::Side::Left : hands::Side::Right;
        rig.equipWeapon(off, weapon_index);
        pistol.configure(weapon_index, initial_ammo, true);
    }

    void startEnemyAttack(AttackKind kind,
                          float windup_s = 0.45f,
                          float hp_dmg = 28.f,
                          float posture_dmg = 36.f) {
        EnemyAttack atk{};
        atk.kind = kind;
        atk.windup_duration_s = windup_s;
        atk.parry_interrupt_start_s = windup_s * 0.28f;
        atk.parry_interrupt_end_s = windup_s * 0.92f;
        atk.hp_damage = hp_dmg;
        atk.posture_damage = posture_dmg;
        switch (kind) {
            case AttackKind::HorizontalSlash:  atk.deflect_target_axis = {0.f, 1.f, 0.f}; break;
            case AttackKind::OverheadCleave:   atk.deflect_target_axis = {1.f, 0.f, 0.f}; break;
            case AttackKind::DiagonalSlash:    atk.deflect_target_axis = iron::unit(iron::Vec3{1.f, 1.f, 0.f}); break;
            case AttackKind::PerilousThrust:
            case AttackKind::PerilousSweep:
            case AttackKind::PerilousOverhead: atk.deflect_target_axis = {0.f, 1.f, 0.f}; break;
        }
        enemy.attack = atk;
        enemy.phase = EnemyPhase::WindUp;
        enemy.phase_timer_s = windup_s;
        locomotion.setNeutralAnchor(locomotion.head_stage_pos, rig.headYaw());
    }

    void spawnProjectile(iron::Vec3 start_pos, iron::Vec3 vel, bool marked = true) {
        EnemyProjectile proj{};
        proj.pos = start_pos;
        proj.prev_pos = start_pos;
        proj.vel = vel;
        proj.marked = marked;
        proj.active = true;
        projectiles.push_back(proj);
    }

    // Computes 6DoF angular alignment (degrees, 0..90) between player's blade/shaft
    // and the enemy attack's ideal deflection rail.
    std::optional<float> currentDeflectAngleDeg() const noexcept {
        const int idx = rig.primary().equipped_weapon;
        if (idx < 0 || idx >= static_cast<int>(kRosterCount)) return std::nullopt;
        const auto& spec = weaponByIndex(static_cast<size_t>(idx));
        if (!isMelee(spec.weapon_class)) return std::nullopt;
        if (spec.weapon_class == WeaponClass::Polearm && !rig.two_handed_braced) return std::nullopt;

        const iron::Vec3 axis = (spec.weapon_class == WeaponClass::Polearm)
                                    ? iron::unit(rig.shaft_vector, rig.primary().forwardAxis())
                                    : rig.primary().forwardAxis();
        const iron::Vec3 target = iron::unit(enemy.attack.deflect_target_axis, {0.f, 1.f, 0.f});
        const float cos_a = std::clamp(std::abs(iron::dot(axis, target)), 0.f, 1.f);
        return std::acos(cos_a) * (180.f / iron::pi);
    }

    float effectiveDeflectWindowS(const WeaponSpec& spec) const noexcept {
        // Uses each weapon's authored parry_window_s (centered on 110 ms).
        return spec.parry_window_s > 0.f ? spec.parry_window_s : kNominalDeflectWindowS;
    }

    // Step the full 6DoF simulation.
    // Note: pass stage_frame_change from locomotion.frameChange() when stage moved.
    void step(float dt,
              const hands::Pose& raw_stage_head,
              const hands::Pose& stage_left_hand, float left_trigger, float left_squeeze,
              const hands::Pose& stage_right_hand, float right_trigger, float right_squeeze,
              const hands::Pose& stage_frame_change = {}) {
        last_defense = DefenseOutcome::None;
        last_event = ActionEvent::None;
        if (dt <= 0.f || dt > 0.25f) return;

        // 1. Real playspace locomotion (zero artificial stick movement).
        locomotion.update(dt, raw_stage_head.p);
        const hands::Pose world_head = locomotion.mapToWorld({locomotion.head_stage_pos, raw_stage_head.q});
        const hands::Pose world_left = locomotion.mapToWorld(stage_left_hand);
        const hands::Pose world_right = locomotion.mapToWorld(stage_right_hand);

        // 2. 6DoF rig update with stage frameChange subtraction (1:1 hand tracking).
        rig.update(dt, world_head,
                   world_left, left_trigger, left_squeeze,
                   world_right, right_trigger, right_squeeze,
                   stage_frame_change);

        // Verify frameChange invariance: if a non-identity stage shift happened with
        // stationary stage-local hands, neither cut nor thrust should fire.
        const bool stage_shifted = iron::length(stage_frame_change.p) > 1e-4f ||
                                   std::abs(stage_frame_change.q.w - 1.f) > 1e-4f;
        if (stage_shifted &&
            (rig.left().cut_qualified || rig.right().cut_qualified ||
             rig.left().thrust_qualified || rig.right().thrust_qualified)) {
            metrics.frame_change_false_triggers++;
        }

        // 3. Hitstop freezes world simulation while 6DoF hands remain 1:1 tracked.
        if (hitstop_remaining_s > 0.f) {
            hitstop_remaining_s = std::max(0.f, hitstop_remaining_s - dt);
            return;
        }

        sim_time_s += dt;
        updateTimers(dt);
        updateGuardAlignmentTracking();

        // 4. Resolve active weapon mechanics & gestures (if player is not staggered).
        if (player.stagger_s <= 0.f) {
            updatePrimaryWeapon(dt);
            updateOffhandPistol(dt);
        }

        // 5. Update enemy projectiles (PolearmSpin front shield & Pistol bolt-catch).
        updateProjectiles(dt);

        // 6. Advance enemy state & resolve attacks / deflections / perilous counters.
        updateEnemy(dt);
    }

private:
    static float ammoPostureMult(Ammo ammo) noexcept {
        switch (ammo) {
            case Ammo::Plain:  return 1.00f;
            case Ammo::Heavy:  return 1.35f;
            case Ammo::Cinder: return 1.05f;
            case Ammo::Bile:   return 1.10f;
            case Ammo::Aether: return 1.20f;
        }
        return 1.0f;
    }

    static float ammoHpMult(Ammo ammo) noexcept {
        switch (ammo) {
            case Ammo::Plain:  return 1.00f;
            case Ammo::Heavy:  return 1.20f;
            case Ammo::Cinder: return 1.15f;
            case Ammo::Bile:   return 0.95f;
            case Ammo::Aether: return 1.10f;
        }
        return 1.0f;
    }

    void applyAmmoStatus(Ammo ammo) noexcept {
        if (ammo == Ammo::Cinder) enemy.cinder_burn_s = std::max(enemy.cinder_burn_s, 4.0f);
        if (ammo == Ammo::Bile)   enemy.bile_vuln_s = std::max(enemy.bile_vuln_s, 5.0f);
        if (ammo == Ammo::Aether && enemy.phase == EnemyPhase::PostureBroken) {
            enemy.phase_timer_s = std::max(enemy.phase_timer_s, 3.0f);
        }
    }

    void triggerHitstop(float duration_s) noexcept {
        hitstop_remaining_s = std::max(hitstop_remaining_s, duration_s);
        metrics.hitstop_triggers++;
    }

    void updateTimers(float dt) noexcept {
        if (player.stagger_s > 0.f) player.stagger_s = std::max(0.f, player.stagger_s - dt);
        if (player.counter_bonus_s > 0.f) player.counter_bonus_s = std::max(0.f, player.counter_bonus_s - dt);
        if (player.posture_recovery_delay_s > 0.f) {
            player.posture_recovery_delay_s = std::max(0.f, player.posture_recovery_delay_s - dt);
        } else if (player.stagger_s <= 0.f && player.posture > 0.f) {
            // Sekiro-style posture recovery (faster at higher HP)
            const float hp_ratio = std::clamp(player.hp / player.max_hp, 0.25f, 1.0f);
            player.posture = std::max(0.f, player.posture - 18.f * hp_ratio * dt);
        }

        if (enemy.cinder_burn_s > 0.f) {
            enemy.cinder_burn_s = std::max(0.f, enemy.cinder_burn_s - dt);
            enemy.addHpDamage(4.5f * dt);
        }
        if (enemy.bile_vuln_s > 0.f) {
            enemy.bile_vuln_s = std::max(0.f, enemy.bile_vuln_s - dt);
        }
        if (enemy.posture_recovery_delay_s > 0.f) {
            enemy.posture_recovery_delay_s = std::max(0.f, enemy.posture_recovery_delay_s - dt);
        } else if (enemy.phase == EnemyPhase::Idle && enemy.cinder_burn_s <= 0.f && enemy.posture > 0.f) {
            const float hp_ratio = std::clamp(enemy.hp / enemy.max_hp, 0.20f, 1.0f);
            enemy.posture = std::max(0.f, enemy.posture - 14.f * hp_ratio * dt);
        }
    }

    void updateGuardAlignmentTracking() noexcept {
        const auto angle = currentDeflectAngleDeg();
        if (!angle.has_value()) {
            player.guard_aligned_prev = false;
            player.last_deflect_angle_deg = 180.f;
            return;
        }
        player.last_deflect_angle_deg = *angle;
        const bool aligned_now = (*angle <= kPerfectDeflectMaxAngleDeg);
        if (aligned_now && !player.guard_aligned_prev) {
            player.guard_raise_time_s = sim_time_s;
        }
        player.guard_aligned_prev = aligned_now;
    }

    bool withinMeleeReach(const WeaponSpec& spec, iron::Vec3 target_world) const noexcept {
        const float d = iron::length(rig.primary().pose.p - target_world);
        return d <= spec.length_m + kVisceralReachBufferM;
    }

    bool tryVisceralDeathblow(const WeaponSpec& spec) noexcept {
        if (!enemy.isVisceralExposed()) return false;
        if (!rig.primary().thrust_qualified) return false;
        if (!withinMeleeReach(spec, enemy.weakPointWorld())) return false;

        metrics.markWeaponUsed(spec.index);
        metrics.visceral_deathblows++;
        last_event = ActionEvent::VisceralDeathblow;
        triggerHitstop(kDeathblowHitstopS);

        // Visceral clears player posture and removes an entire Deathblow stock (or kills).
        player.posture = 0.f;
        enemy.deathblow_stocks = std::max(0, enemy.deathblow_stocks - 1);
        if (enemy.deathblow_stocks <= 0) {
            enemy.hp = 0.f;
            enemy.phase = EnemyPhase::Dead;
        } else {
            enemy.hp = enemy.max_hp;
            enemy.posture = 0.f;
            enemy.phase = EnemyPhase::Recovery;
            enemy.phase_timer_s = 0.45f;
        }
        return true;
    }

    void updatePrimaryWeapon(float dt) {
        const int idx = rig.primary().equipped_weapon;
        if (idx < 0 || idx >= static_cast<int>(kRosterCount)) return;
        const auto& spec = weaponByIndex(static_cast<size_t>(idx));

        // Visceral / Deathblow axial thrust works for melee weapons (and braced rifles/bayonets?
        // Keep Visceral strictly for melee thrust or any held weapon thrust >= 9.5 cm into weak point).
        if (tryVisceralDeathblow(spec)) return;

        switch (spec.weapon_class) {
            case WeaponClass::Sword:   updateSword(spec); break;
            case WeaponClass::Polearm: updatePolearm(dt, spec); break;
            case WeaponClass::Pistol:  updatePistolHand(rig.primary(), spec); break;
            case WeaponClass::Rifle:   updateRifle(dt, spec); break;
        }
    }

    void updateOffhandPistol(float /*dt*/) {
        const auto& off = rig.support();
        if (off.equipped_weapon < 0 || off.equipped_weapon >= static_cast<int>(kRosterCount)) return;
        const auto& spec = weaponByIndex(static_cast<size_t>(off.equipped_weapon));
        if (spec.weapon_class != WeaponClass::Pistol) return;
        updatePistolHand(off, spec);
    }

    void updateSword(const WeaponSpec& spec) noexcept {
        const float counter_mult = (player.counter_bonus_s > 0.f) ? 1.25f : 1.0f;
        if (rig.primary().cut_qualified && withinMeleeReach(spec, enemy.weakPointWorld())) {
            metrics.markWeaponUsed(spec.index);
            float hp_dmg = spec.base_damage * counter_mult;
            float post_dmg = spec.posture_damage * counter_mult;
            if (spec.per_weapon_trait == WeaponTrait::CrescentHook && enemy.guard_up) post_dmg *= 1.35f;
            if (spec.per_weapon_trait == WeaponTrait::SerratedBleed) post_dmg *= 1.20f;
            if (spec.per_weapon_trait == WeaponTrait::BelliedCut) hp_dmg *= 1.10f;
            if (enemy.guard_up) hp_dmg *= 0.25f;
            enemy.addHpDamage(hp_dmg);
            enemy.addPosture(post_dmg);
            player.counter_bonus_s = 0.f;
            last_event = ActionEvent::SwordCut;
            rig.primary().resetGestures();
        } else if (rig.primary().thrust_qualified && withinMeleeReach(spec, enemy.weakPointWorld())) {
            metrics.markWeaponUsed(spec.index);
            float hp_dmg = spec.base_damage * 1.15f * counter_mult;
            float post_dmg = spec.posture_damage * 1.10f * counter_mult;
            const bool pierce = (spec.per_weapon_trait == WeaponTrait::NeedleThrust);
            if (pierce) {
                hp_dmg *= 1.25f;
                post_dmg *= 1.20f;
            }
            if (enemy.guard_up && !pierce) hp_dmg *= 0.30f;
            enemy.addHpDamage(hp_dmg);
            enemy.addPosture(post_dmg, pierce);
            player.counter_bonus_s = 0.f;
            last_event = ActionEvent::SwordThrust;
        }
    }

    void updatePolearm(float dt, const WeaponSpec& spec) {
        // Strictly 2-handed: reject single-handed polearm actions.
        if (!rig.two_handed_braced) {
            polearm_spin = {};
            return;
        }

        const bool sweep_pulsed = polearm_spin.step(
            dt,
            rig.primary().pose.p,
            rig.support().pose.p,
            rig.head,
            rig.headYaw(),
            spec.length_m,
            locomotion.stage_pose.q,
            {});

        // Mode 2: Around-body / overhead sweep -> 0 HP damage, massive Posture/Guard shatter.
        if (sweep_pulsed && withinMeleeReach(spec, enemy.weakPointWorld())) {
            metrics.markWeaponUsed(spec.index);
            metrics.polearm_guard_sweeps++;
            float sweep_posture = spec.guard_pressure * 1.45f + spec.posture_damage * 0.55f;
            if (spec.per_weapon_trait == WeaponTrait::HookedScythe ||
                spec.per_weapon_trait == WeaponTrait::CrookSnare ||
                spec.per_weapon_trait == WeaponTrait::ShearCleaver) {
                sweep_posture *= 1.25f;
            }
            enemy.guard_up = false;
            // Strictly 0 HP damage on sweep!
            enemy.addPosture(sweep_posture, true);
            last_event = ActionEvent::PolearmGuardSweep;
            triggerHitstop(0.045f);
            return;
        }

        // Mode 3: Front PolearmSpin shield -> projectile-only deflection (no melee HP/posture).
        if (polearm_spin.shield) {
            return;
        }

        // Mode 1: Two-handed Fluid Cut (only when not winding a sweep or spin) -> HP + Posture.
        if (!polearm_spin.winding &&
            rig.primary().cut_qualified &&
            withinMeleeReach(spec, enemy.weakPointWorld())) {
            metrics.markWeaponUsed(spec.index);
            metrics.polearm_fluid_cuts++;
            const float counter_mult = (player.counter_bonus_s > 0.f) ? 1.25f : 1.0f;
            float hp_dmg = spec.base_damage * counter_mult;
            float post_dmg = spec.posture_damage * counter_mult;
            const bool armor_chisel = (spec.per_weapon_trait == WeaponTrait::ArmorChisel);
            if (spec.per_weapon_trait == WeaponTrait::LongReachPike) post_dmg *= 1.10f;
            if (spec.per_weapon_trait == WeaponTrait::ShearCleaver) hp_dmg *= 1.15f;
            if (enemy.guard_up && !armor_chisel) hp_dmg *= 0.30f;
            enemy.addHpDamage(hp_dmg);
            enemy.addPosture(post_dmg, armor_chisel);
            player.counter_bonus_s = 0.f;
            last_event = ActionEvent::PolearmFluidCut;
            rig.primary().resetGestures();
        }
    }

    void updatePistolHand(const SixDoFHandState& hand, const WeaponSpec& spec) noexcept {
        if (!hand.triggerPressedEdge()) return;

        // Free Riposte from Bolt-Catch fires without consuming an ordinary chamber if needed,
        // or empowers the chambered shot.
        std::optional<Ammo> fired;
        bool was_free_riposte = false;
        if (pistol.free_riposte_armed) {
            was_free_riposte = true;
            pistol.free_riposte_armed = false;
            fired = pistol.fireRound().value_or(Ammo::Aether);
        } else {
            fired = pistol.fireRound();
        }
        if (!fired.has_value()) return;

        metrics.markWeaponUsed(spec.index);
        const Ammo ammo = *fired;
        applyAmmoStatus(ammo);

        // Aim check: pistol forward axis generally aimed toward enemy weak point.
        const iron::Vec3 to_enemy = iron::unit(enemy.weakPointWorld() - hand.pose.p, {0, 0, -1});
        if (iron::dot(hand.forwardAxis(), to_enemy) < 0.70f) {
            last_event = ActionEvent::PistolShot;
            return;
        }

        // Bloodborne-style Parry-Interrupt Shot during enemy WindUp window!
        if (enemy.phase == EnemyPhase::WindUp && enemy.attack.inPistolParryWindow()) {
            metrics.pistol_parry_interrupts++;
            float interrupt_posture = spec.posture_damage * 2.4f * ammoPostureMult(ammo);
            if (spec.per_weapon_trait == WeaponTrait::QuadMagnum) interrupt_posture *= 1.35f;
            if (spec.per_weapon_trait == WeaponTrait::CompassSight) interrupt_posture *= 1.20f;
            enemy.addHpDamage(spec.base_damage * 0.65f * ammoHpMult(ammo));
            enemy.attack.resolved = true;
            enemy.guard_up = false;
            enemy.addPosture(std::max(interrupt_posture, enemy.max_posture - enemy.posture), true);
            triggerHitstop(kDeflectHitstopS);
            last_event = ActionEvent::PistolParryInterrupt;
            return;
        }

        if (was_free_riposte) {
            metrics.bolt_catch_ripostes++;
            enemy.addHpDamage(spec.base_damage * 1.55f * ammoHpMult(ammo));
            enemy.addPosture(spec.posture_damage * 1.80f * ammoPostureMult(ammo), true);
            triggerHitstop(0.045f);
            last_event = ActionEvent::PistolFreeRiposte;
            return;
        }

        float hp_dmg = spec.base_damage * ammoHpMult(ammo);
        float post_dmg = spec.posture_damage * ammoPostureMult(ammo);
        if (spec.per_weapon_trait == WeaponTrait::CompassSight) hp_dmg *= 1.20f;
        if (spec.per_weapon_trait == WeaponTrait::SootScatter) post_dmg *= 1.15f;
        if (enemy.guard_up) hp_dmg *= 0.35f;
        enemy.addHpDamage(hp_dmg);
        enemy.addPosture(post_dmg);
        last_event = ActionEvent::PistolShot;
    }

    void updateRifle(float dt, const WeaponSpec& spec) {
        // Manual lever cycle via native RifleLeverGesture (strictly foregrip-braced).
        if (rifle.updateLever(dt, rig)) {
            metrics.rifle_lever_cycles++;
            last_event = ActionEvent::RifleLeverCycle;
            return;
        }

        if (!rig.primary().triggerPressedEdge()) return;
        const auto fired = rifle.fire(rig);
        if (!fired.has_value()) return;

        metrics.markWeaponUsed(spec.index);
        const Ammo ammo = *fired;
        applyAmmoStatus(ammo);

        // Aim check along two-handed shaft vector.
        const iron::Vec3 aim_dir = iron::unit(rig.shaft_vector, rig.primary().forwardAxis());
        const iron::Vec3 to_enemy = iron::unit(enemy.weakPointWorld() - rig.primary().pose.p, {0, 0, -1});
        if (iron::dot(aim_dir, to_enemy) < 0.72f) {
            last_event = ActionEvent::RifleShot;
            return;
        }

        // Armor-shattering posture breaker!
        float hp_dmg = spec.base_damage * ammoHpMult(ammo);
        float post_dmg = spec.posture_damage * 1.30f * ammoPostureMult(ammo);
        if (spec.per_weapon_trait == WeaponTrait::CrankVolley) post_dmg *= 1.25f;
        if (spec.per_weapon_trait == WeaponTrait::HeavyBlunderLance) post_dmg *= 1.20f;
        if (spec.per_weapon_trait == WeaponTrait::OraclePierce) hp_dmg *= 1.20f;
        if (spec.per_weapon_trait == WeaponTrait::TriuneHarpoon) hp_dmg *= 1.15f;

        const bool shattered = (enemy.armor > 0.f || enemy.guard_up);
        if (shattered) {
            enemy.armor = 0.f;
            enemy.guard_up = false;
            post_dmg += 24.f;
            metrics.rifle_armor_shatters++;
            triggerHitstop(kDeflectHitstopS);
            last_event = ActionEvent::RifleArmorShatter;
        } else {
            last_event = ActionEvent::RifleShot;
        }
        enemy.addHpDamage(hp_dmg);
        enemy.addPosture(post_dmg, true);
    }

    void updateProjectiles(float dt) {
        const int prim_idx = rig.primary().equipped_weapon;
        const bool has_polearm = (prim_idx >= 0 && prim_idx < static_cast<int>(kRosterCount) &&
                                  weaponByIndex(static_cast<size_t>(prim_idx)).weapon_class == WeaponClass::Polearm);
        const float extra_spin_radius =
            (has_polearm && weaponByIndex(static_cast<size_t>(prim_idx)).per_weapon_trait == WeaponTrait::TwinBladeSpin)
                ? 0.14f
                : 0.f;

        // Locate whichever hand holds a pistol for Bolt-Catch interception disk.
        const SixDoFHandState* pistol_hand = nullptr;
        if (rig.primary().equipped_weapon >= 0 &&
            weaponByIndex(static_cast<size_t>(rig.primary().equipped_weapon)).weapon_class == WeaponClass::Pistol) {
            pistol_hand = &rig.primary();
        } else if (rig.support().equipped_weapon >= 0 &&
                   weaponByIndex(static_cast<size_t>(rig.support().equipped_weapon)).weapon_class == WeaponClass::Pistol) {
            pistol_hand = &rig.support();
        }

        for (auto& proj : projectiles) {
            if (!proj.active) continue;
            proj.prev_pos = proj.pos;
            proj.pos = proj.pos + proj.vel * dt;

            // 1. Polearm Front Spin (projectile-only deflection).
            if (has_polearm && rig.two_handed_braced && polearm_spin.shield) {
                const auto hit = polearm_spin.intercept(proj.prev_pos, proj.pos, proj.radius + extra_spin_radius);
                if (hit.has_value()) {
                    proj.active = false;
                    metrics.markWeaponUsed(prim_idx);
                    metrics.polearm_spin_deflects++;
                    enemy.addPosture(18.f, true);
                    last_event = ActionEvent::PolearmSpinDeflect;
                    continue;
                }
            }

            // 2. Pistol Interception Disk (Bolt-Catch -> free Riposte).
            if (pistol_hand != nullptr && proj.marked && !pistol.cylinder_open) {
                const float d = iron::length(proj.pos - pistol_hand->pose.p);
                if (d <= kBoltCatchDiskRadiusM + proj.radius) {
                    proj.active = false;
                    pistol.catchBoltIntoChamber();
                    metrics.markWeaponUsed(pistol_hand->equipped_weapon);
                    last_event = ActionEvent::PistolBoltCatch;
                    continue;
                }
            }

            // 3. Player head/torso collision.
            const iron::Vec3 torso{rig.head.p.x, rig.head.p.y - 0.25f, rig.head.p.z};
            if (iron::length(proj.pos - torso) <= 0.28f + proj.radius) {
                proj.active = false;
                player.hp = std::max(0.f, player.hp - proj.hp_damage);
                player.posture = std::min(player.max_posture, player.posture + proj.posture_damage);
                player.posture_recovery_delay_s = 1.4f;
                last_defense = DefenseOutcome::UnblockedHit;
            }
        }
        projectiles.erase(
            std::remove_if(projectiles.begin(), projectiles.end(),
                           [](const EnemyProjectile& p) { return !p.active; }),
            projectiles.end());
    }

    void updateEnemy(float dt) noexcept {
        if (enemy.phase == EnemyPhase::Dead) return;

        if (enemy.phase == EnemyPhase::PostureBroken) {
            enemy.phase_timer_s -= dt;
            if (enemy.phase_timer_s <= 0.f) {
                enemy.phase = EnemyPhase::Idle;
                enemy.posture = enemy.max_posture * 0.65f;
            }
            return;
        }

        if (enemy.phase == EnemyPhase::Recovery) {
            enemy.phase_timer_s -= dt;
            if (enemy.phase_timer_s <= 0.f) enemy.phase = EnemyPhase::Idle;
            return;
        }

        if (enemy.phase == EnemyPhase::WindUp) {
            enemy.attack.elapsed_s += dt;
            if (!enemy.attack.resolved && enemy.attack.elapsed_s >= enemy.attack.windup_duration_s) {
                resolveEnemyAttackImpact();
                enemy.attack.resolved = true;
                if (enemy.phase == EnemyPhase::WindUp) {
                    enemy.phase = EnemyPhase::Recovery;
                    enemy.phase_timer_s = 0.35f;
                }
            }
        }
    }

    void resolveEnemyAttackImpact() noexcept {
        // Perilous attacks CANNOT be blocked with ordinary guard — require real playspace footwork.
        if (enemy.attack.isPerilous()) {
            if (enemy.attack.kind == AttackKind::PerilousThrust && locomotion.forward_lunge_active) {
                // Mikiri Forward Lunge (>= 22 cm inside STAGE) counters thrusts!
                metrics.mikiri_counters++;
                enemy.addPosture(55.f, true);
                triggerHitstop(kDeflectHitstopS);
                last_defense = DefenseOutcome::MikiriCounter;
                last_event = ActionEvent::MikiriCounter;
                return;
            }
            if (enemy.attack.kind == AttackKind::PerilousSweep &&
                (locomotion.crouched || locomotion.forward_displacement_m <= -kBackstepMinM)) {
                metrics.crouch_backstep_evades++;
                player.counter_bonus_s = 1.2f;
                last_defense = DefenseOutcome::CrouchBackstepEvade;
                last_event = ActionEvent::PerilousEvade;
                return;
            }
            if (enemy.attack.kind == AttackKind::PerilousOverhead && locomotion.dodge_lean_active) {
                metrics.sidestep_evades++;
                player.counter_bonus_s = 1.2f;
                last_defense = DefenseOutcome::SidestepEvade;
                last_event = ActionEvent::PerilousEvade;
                return;
            }
            // Failed to perform physical footwork -> full unblocked perilous hit.
            player.hp = std::max(0.f, player.hp - enemy.attack.hp_damage);
            player.posture = std::min(player.max_posture, player.posture + enemy.attack.posture_damage);
            player.posture_recovery_delay_s = 1.5f;
            last_defense = DefenseOutcome::UnblockedHit;
            return;
        }

        // Standard deflectable attack: evaluate continuous 6DoF blade/shaft plane alignment & timing.
        const auto angle_opt = currentDeflectAngleDeg();
        if (player.stagger_s <= 0.f && angle_opt.has_value()) {
            const int idx = rig.primary().equipped_weapon;
            const auto& spec = weaponByIndex(static_cast<size_t>(idx));
            const float angle_deg = *angle_opt;
            const float guard_age_s = sim_time_s - player.guard_raise_time_s;
            const float window_s = effectiveDeflectWindowS(spec);

            // Perfect Deflection: within 35 deg of enemy attack rail & <= deflection window (110 ms nominal).
            if (angle_deg <= kPerfectDeflectMaxAngleDeg && guard_age_s >= 0.f && guard_age_s <= window_s) {
                metrics.markWeaponUsed(spec.index);
                metrics.perfect_deflections++;
                float deflect_posture = spec.posture_damage * 1.45f;
                if (spec.per_weapon_trait == WeaponTrait::QuickParryDagger) deflect_posture *= 1.15f;
                if (spec.per_weapon_trait == WeaponTrait::CenserTaper) deflect_posture *= 1.20f;
                enemy.addPosture(deflect_posture, true);
                // 0 HP chip; Perfect Deflection never breaks player posture.
                player.posture = std::min(player.posture + 6.f, player.max_posture - 1.f);
                player.posture_recovery_delay_s = 0.6f;
                triggerHitstop(kDeflectHitstopS);
                last_defense = DefenseOutcome::PerfectDeflection;
                last_event = ActionEvent::PerfectDeflect;
                return;
            }

            // Imperfect Block: early guard (> window) or off-plane (35..70 deg).
            if (angle_deg <= kImperfectBlockMaxAngleDeg) {
                metrics.markWeaponUsed(spec.index);
                metrics.imperfect_blocks++;
                player.posture = std::min(player.max_posture, player.posture + enemy.attack.posture_damage);
                player.posture_recovery_delay_s = 1.5f;
                if (player.posture >= player.max_posture) {
                    player.stagger_s = 0.85f;
                    metrics.player_posture_breaks++;
                    last_defense = DefenseOutcome::PlayerPostureBroken;
                    last_event = ActionEvent::PlayerPostureBreak;
                } else {
                    last_defense = DefenseOutcome::ImperfectBlock;
                    last_event = ActionEvent::ImperfectBlock;
                }
                return;
            }
        }

        // Unblocked hit.
        player.hp = std::max(0.f, player.hp - enemy.attack.hp_damage);
        player.posture = std::min(player.max_posture, player.posture + enemy.attack.posture_damage * 0.7f);
        player.posture_recovery_delay_s = 1.5f;
        last_defense = DefenseOutcome::UnblockedHit;
    }
};

} // namespace vesper::vr::posture_duel
