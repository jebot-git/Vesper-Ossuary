// Iteration 10 — Sovereign Momentum: 6DoF Physics Weight, Blade-Binding & Leverage Duel
// (Blade & Sorcery x Hellish Quart) for Meta Quest 3 Touch Plus + OpenXR STAGE Playspace.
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

namespace vesper::vr::combat_iter::iter10 {

// ---------------------------------------------------------------------------
// 1. Duelists, Weapon Planes & Projectiles
// ---------------------------------------------------------------------------

enum class DuelistSlot : uint8_t {
    Vanguard = 0,
    LeftFlank = 1,
    RightFlank = 2,
    Count = 3,
};

enum class BladePlane : uint8_t {
    HighRight = 0,     // Descending right-to-left diagonal blade plane
    HighLeft = 1,      // Descending left-to-right diagonal blade plane
    Horizontal = 2,    // Flat horizontal guard / cut plane
    Vertical = 3,      // High vertical centreline plane
    ThrustCenter = 4,  // Forward axial thrust plane
};

inline iron::Vec3 bladeAxisWorld(BladePlane plane) noexcept {
    constexpr float kInvSqrt2 = 0.70710678f;
    switch (plane) {
        case BladePlane::HighRight:    return { kInvSqrt2,  kInvSqrt2, 0.f};
        case BladePlane::HighLeft:     return {-kInvSqrt2,  kInvSqrt2, 0.f};
        case BladePlane::Horizontal:   return { 1.f,        0.f,       0.f};
        case BladePlane::Vertical:     return { 0.f,        1.f,       0.f};
        case BladePlane::ThrustCenter: return { 0.f,        0.f,      -1.f};
    }
    return {0.f, 1.f, 0.f};
}

inline float angleBetweenAxesDeg(iron::Vec3 a, iron::Vec3 b) noexcept {
    const float la = iron::length(a);
    const float lb = iron::length(b);
    if (la < 1e-5f || lb < 1e-5f) return 90.f;
    const float d = std::clamp(std::abs(iron::dot(a * (1.f / la), b * (1.f / lb))), 0.f, 1.f);
    return std::acos(d) * (180.f / iron::pi);
}

inline float quatAngleDeg(iron::Quaternion a, iron::Quaternion b) noexcept {
    const float d = std::clamp(std::abs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w), 0.f, 1.f);
    return 2.f * std::acos(d) * (180.f / iron::pi);
}

struct Duelist {
    DuelistSlot slot = DuelistSlot::Vanguard;
    iron::Vec3 pos{0.f, 0.f, -1.85f};
    float bearing_deg = 0.f;

    float hp = 140.f;
    float max_hp = 140.f;
    float guard = 100.f;
    float max_guard = 100.f;
    float balance = 100.f;
    float max_balance = 100.f;
    bool alive = true;
    bool staggered = false;
    float stagger_timer_s = 0.f;

    // Active blade plane / telegraph for blade-on-blade binding.
    bool blade_active = false;
    BladePlane blade_plane = BladePlane::HighRight;
    float attack_timer_s = 0.f;
    float attack_duration_s = 0.90f;
    float attack_damage = 18.f;
    bool high_sweep = false;
    bool in_bind = false;
    float bind_elapsed_s = 0.f;

    void reset(DuelistSlot s, iron::Vec3 p, float bearing, float hp_val, float guard_val) noexcept {
        slot = s;
        pos = p;
        bearing_deg = bearing;
        hp = hp_val;
        max_hp = hp_val;
        guard = guard_val;
        max_guard = guard_val;
        balance = 100.f;
        max_balance = 100.f;
        alive = true;
        staggered = false;
        stagger_timer_s = 0.f;
        blade_active = false;
        blade_plane = BladePlane::HighRight;
        attack_timer_s = 0.f;
        attack_duration_s = 0.90f;
        attack_damage = 18.f;
        high_sweep = false;
        in_bind = false;
        bind_elapsed_s = 0.f;
    }
};

struct Projectile {
    DuelistSlot source = DuelistSlot::RightFlank;
    iron::Vec3 pos{};
    iron::Vec3 prev_pos{};
    iron::Vec3 vel{};
    vesper::Ammo ammo = vesper::Ammo::Plain;
    float radius = 0.08f;
    float damage = 14.f;
    bool active = true;
    bool marked_catchable = true;
    bool deflected_by_spin = false;
    bool caught_by_pistol = false;
};

// ---------------------------------------------------------------------------
// 2. Round-Preserving Pistol Cylinder & Lever Rifle Action States
// ---------------------------------------------------------------------------

struct PistolChamberState {
    int weapon_index = -1;
    int capacity = 6;
    int index = 0;            // current barrel index for vesper::vr::pistol helpers
    bool head_ahead = false;
    bool cylinder_open = false;
    std::array<std::optional<vesper::Ammo>, 12> chambers{};
    bool free_riposte_ready = false;
    vesper::Ammo free_riposte_ammo = vesper::Ammo::Plain;

    void initForWeapon(int idx, bool fill_all = true) noexcept {
        weapon_index = idx;
        capacity = (idx >= 0 && idx < static_cast<int>(kRosterCount) &&
                    kRoster24[static_cast<size_t>(idx)].capacity > 0)
                       ? static_cast<int>(kRoster24[static_cast<size_t>(idx)].capacity)
                       : 6;
        capacity = std::clamp(capacity, 1, 12);
        index = 0;
        head_ahead = false;
        cylinder_open = false;
        free_riposte_ready = false;
        free_riposte_ammo = vesper::Ammo::Plain;
        chambers.fill(std::nullopt);
        if (fill_all) {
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

    // Round-preserving latch: opening or closing NEVER dumps loaded rounds.
    bool toggleLatch() noexcept {
        cylinder_open = !cylinder_open;
        return cylinder_open;
    }

    bool loadOne(vesper::Ammo ammo) noexcept {
        if (!cylinder_open) return false;
        const int loaded = loadedCount();
        if (loaded >= capacity) return false;
        const int target = vesper::vr::pistol::loadSlot(index, head_ahead, loaded, capacity);
        if (!chambers[static_cast<size_t>(target)].has_value()) {
            chambers[static_cast<size_t>(target)] = ammo;
            return true;
        }
        for (int i = 0; i < capacity; ++i) {
            const int slot = (vesper::vr::pistol::headSlot(index, head_ahead, capacity) + i) % capacity;
            if (!chambers[static_cast<size_t>(slot)].has_value()) {
                chambers[static_cast<size_t>(slot)] = ammo;
                return true;
            }
        }
        return false;
    }

    std::optional<vesper::Ammo> fireRound(bool& used_free_riposte) noexcept {
        used_free_riposte = false;
        if (cylinder_open) return std::nullopt;
        if (free_riposte_ready) {
            free_riposte_ready = false;
            used_free_riposte = true;
            return free_riposte_ammo;
        }
        const int head = vesper::vr::pistol::headSlot(index, head_ahead, capacity);
        if (chambers[static_cast<size_t>(head)].has_value()) {
            const auto a = *chambers[static_cast<size_t>(head)];
            chambers[static_cast<size_t>(head)].reset();
            index = (index + 1) % capacity;
            return a;
        }
        // Index forward to next loaded chamber if current slot is empty.
        for (int step = 1; step < capacity; ++step) {
            const int cand = (head + step) % capacity;
            if (chambers[static_cast<size_t>(cand)].has_value()) {
                const auto a = *chambers[static_cast<size_t>(cand)];
                chambers[static_cast<size_t>(cand)].reset();
                index = (cand + 1) % capacity;
                return a;
            }
        }
        return std::nullopt;
    }
};

struct RifleActionState {
    int weapon_index = -1;
    int capacity = 6;
    std::vector<vesper::Ammo> magazine{};
    std::optional<vesper::Ammo> chambered{};
    bool release_gate_locked = false;
    vesper::vr::RifleLeverGesture lever{};

    void initForWeapon(int idx, bool fill_all = true) {
        weapon_index = idx;
        capacity = (idx >= 0 && idx < static_cast<int>(kRosterCount) &&
                    kRoster24[static_cast<size_t>(idx)].capacity > 0)
                       ? static_cast<int>(kRoster24[static_cast<size_t>(idx)].capacity)
                       : 5;
        magazine.clear();
        chambered.reset();
        release_gate_locked = false;
        lever = {};
        if (fill_all) {
            chambered = vesper::Ammo::Plain;
            for (int i = 1; i < capacity; ++i) {
                magazine.push_back(vesper::Ammo::Plain);
            }
        }
    }

    int totalLoaded() const noexcept {
        return static_cast<int>(magazine.size()) + (chambered.has_value() ? 1 : 0);
    }

    bool loadOne(vesper::Ammo ammo) {
        if (totalLoaded() >= capacity) return false;
        if (!chambered.has_value() && magazine.empty()) {
            chambered = ammo;
        } else {
            magazine.push_back(ammo);
        }
        return true;
    }
};

// ---------------------------------------------------------------------------
// 3. Blade-on-Blade Bind, Momentum Telemetry & Events
// ---------------------------------------------------------------------------

struct BindState {
    bool in_bind = false;
    DuelistSlot target_slot = DuelistSlot::Vanguard;
    hands::Side bind_hand = hands::Side::Right;
    float bind_angle_deg = 90.f;
    float bind_duration_s = 0.f;
    float grind_haptic_accum_s = 0.f;

    iron::Vec3 bind_start_blade_axis{0.f, 1.f, 0.f};
    iron::Quaternion bind_start_hand_q{0.f, 0.f, 0.f, 1.f};
    iron::Vec3 bind_start_head_xz{0.f, 0.f, 0.f};

    bool bind_riposte_ready = false;
    float bind_riposte_window_s = 0.f;
    float last_wrist_twist_deg = 0.f;
    float last_lateral_step_m = 0.f;
    bool disengaged_by_step = false;
    bool disengaged_by_twist = false;
};

struct MomentumSnapshot {
    float tip_speed_mps = 0.f;
    float forward_step_speed_mps = 0.f;
    float weapon_mass_kg = 0.f;
    float weapon_length_m = 0.f;
    float leverage_mult = 1.f;
    float effective_reach_m = 0.f;
    float effective_momentum = 0.f;
    float damage_mult = 1.f;
    bool step_momentum_active = false;
};

struct CombatEvent {
    float time_s = 0.f;
    std::string_view tag{};
    float value = 0.f;
    int target_slot = -1;
};

// ---------------------------------------------------------------------------
// 4. Iteration 10 Simulation: PhysicsMomentumDuelSim
// ---------------------------------------------------------------------------

struct PhysicsMomentumDuelSim {
    // Hard design thresholds
    static constexpr float kBindMaxAngleDeg          = 35.0f;
    static constexpr float kBindDisengageTwistDeg    = 32.0f;
    static constexpr float kBindDisengageStepM       = 0.16f;  // >= 16 cm lateral step
    static constexpr float kBindRiposteDmgMult       = 1.85f;
    static constexpr float kBindRiposteHitstopS      = 0.055f; // 55 ms hitstop
    static constexpr float kBindRiposteWindowS       = 0.80f;
    static constexpr float kStepMomentumMinSpeedMps  = 0.35f;
    static constexpr float kStepMomentumVelBonus     = 1.35f;
    static constexpr float kBoltCatchRadiusM         = 0.30f;

    quest3::Quest3Rig q3{};
    PlayspaceLocomotion locomotion{};
    std::array<Duelist, static_cast<size_t>(DuelistSlot::Count)> duelists{};
    std::vector<Projectile> projectiles{};
    std::array<PistolChamberState, 2> pistols{};
    std::array<RifleActionState, 2> rifles{};
    vesper::vr::PolearmSpin polearm_spin{};

    BindState bind{};
    MomentumSnapshot last_momentum{};
    vesper::Ammo selected_ammo = vesper::Ammo::Plain;

    float sim_time_s = 0.f;
    float hitstop_s = 0.f;
    float head_yaw_rad = 0.f;
    float player_hp = 100.f;
    float player_max_hp = 100.f;

    std::array<bool, 2> cut_consumed{false, false};
    std::array<float, 2> melee_cooldown_s{0.f, 0.f};

    // Counters for deterministic audit & HUD telemetry
    int total_melee_hits = 0;
    int step_momentum_hits = 0;
    int bind_entries = 0;
    int bind_disengages = 0;
    int bind_riposte_hits = 0;
    int polearm_mode1_hits = 0;
    int polearm_mode2_sweeps = 0;
    float polearm_mode2_hp_dealt = 0.f;
    int polearm_mode3_deflects = 0;
    float polearm_mode3_enemy_hp_dealt = 0.f;
    float polearm_mode3_enemy_guard_dealt = 0.f;
    int rejected_unbraced_polearm = 0;
    int pistol_shots_fired = 0;
    int pistol_bolt_catches = 0;
    int pistol_free_ripostes = 0;
    int rejected_open_cylinder = 0;
    int rifle_shots_fired = 0;
    int rifle_lever_cycles = 0;
    int rejected_unbraced_rifle = 0;
    int rejected_rifle_release_gate = 0;
    int ammo_cycles = 0;
    int holster_swaps = 0;

    std::vector<CombatEvent> events{};

    // --- Pure Leverage Helpers (2H Polearm Shaft Trade-Off) ---
    // Wider brace_distance_m -> higher rotational torque / swing momentum [0.85x .. 1.45x].
    static float polearmLeverageMomentum(float brace_dist_m) noexcept {
        const float clamped = std::clamp(brace_dist_m, SixDoFRig::kMinBraceDistM, SixDoFRig::kMaxBraceDistM);
        const float t = (clamped - SixDoFRig::kMinBraceDistM) /
                        (SixDoFRig::kMaxBraceDistM - SixDoFRig::kMinBraceDistM);
        return 0.85f + 0.60f * t;
    }

    // Closer brace_distance_m -> longer forward reach; wider brace -> shorter forward reach.
    static float polearmEffectiveReach(const WeaponSpec& spec, float brace_dist_m) noexcept {
        const float clamped = std::clamp(brace_dist_m, SixDoFRig::kMinBraceDistM, SixDoFRig::kMaxBraceDistM);
        return std::max(0.45f, spec.length_m - 0.45f * clamped);
    }

    static float ammoDamageMultiplier(vesper::Ammo ammo) noexcept {
        switch (ammo) {
            case vesper::Ammo::Plain:  return 1.00f;
            case vesper::Ammo::Heavy:  return 1.25f;
            case vesper::Ammo::Cinder: return 1.15f;
            case vesper::Ammo::Bile:   return 1.10f;
            case vesper::Ammo::Aether: return 1.20f;
        }
        return 1.0f;
    }

    void pushEvent(std::string_view tag, float value = 0.f, int slot = -1) {
        events.push_back(CombatEvent{sim_time_s, tag, value, slot});
    }

    bool reset(const PhysicalRoom& room,
               dungeon::Playspace stage,
               iron::Vec3 start_head = {0.f, 1.66f, 0.f},
               float clearance = 0.12f) {
        q3 = quest3::Quest3Rig{};
        locomotion = PlayspaceLocomotion{};
        const bool ok = locomotion.configure(room, stage, start_head, clearance);
        locomotion.setNeutralAnchor(start_head, 0.f);
        q3.rig.head = {locomotion.headWorldPos(), {0.f, 0.f, 0.f, 1.f}};
        q3.rig.prev_head = q3.rig.head;

        duelists[0].reset(DuelistSlot::Vanguard,   { 0.00f, 0.f, -1.85f},   0.f, 160.f, 100.f);
        duelists[1].reset(DuelistSlot::LeftFlank,  {-1.45f, 0.f, -1.10f}, -52.f, 120.f,  85.f);
        duelists[2].reset(DuelistSlot::RightFlank, { 1.45f, 0.f, -1.10f},  52.f, 120.f,  85.f);

        projectiles.clear();
        polearm_spin = {};
        bind = {};
        last_momentum = {};
        selected_ammo = vesper::Ammo::Plain;

        sim_time_s = 0.f;
        hitstop_s = 0.f;
        head_yaw_rad = 0.f;
        player_hp = player_max_hp;
        cut_consumed = {false, false};
        melee_cooldown_s = {0.f, 0.f};

        total_melee_hits = 0;
        step_momentum_hits = 0;
        bind_entries = 0;
        bind_disengages = 0;
        bind_riposte_hits = 0;
        polearm_mode1_hits = 0;
        polearm_mode2_sweeps = 0;
        polearm_mode2_hp_dealt = 0.f;
        polearm_mode3_deflects = 0;
        polearm_mode3_enemy_hp_dealt = 0.f;
        polearm_mode3_enemy_guard_dealt = 0.f;
        rejected_unbraced_polearm = 0;
        pistol_shots_fired = 0;
        pistol_bolt_catches = 0;
        pistol_free_ripostes = 0;
        rejected_open_cylinder = 0;
        rifle_shots_fired = 0;
        rifle_lever_cycles = 0;
        rejected_unbraced_rifle = 0;
        rejected_rifle_release_gate = 0;
        ammo_cycles = 0;
        holster_swaps = 0;
        events.clear();

        // Default loadout: Right = last_processional (Sword 1), Left = baroness_glass (Pistol 12)
        equipWeapon(hands::Side::Right, 1);
        equipWeapon(hands::Side::Left, 12);
        return ok;
    }

    void equipWeapon(hands::Side side, int weapon_index) {
        q3.equipWeapon(side, weapon_index);
        const size_t si = static_cast<size_t>(side);
        cut_consumed[si] = false;
        melee_cooldown_s[si] = 0.f;
        if (weapon_index >= 0 && weapon_index < static_cast<int>(kRosterCount)) {
            const auto& spec = kRoster24[static_cast<size_t>(weapon_index)];
            if (spec.weapon_class == WeaponClass::Pistol) {
                pistols[si].initForWeapon(weapon_index, true);
            } else if (spec.weapon_class == WeaponClass::Rifle) {
                rifles[si].initForWeapon(weapon_index, true);
            }
        }
    }

    const WeaponSpec* equippedSpec(hands::Side side) const noexcept {
        const int idx = q3.hand(side).equipped_weapon;
        if (idx < 0 || idx >= static_cast<int>(kRosterCount)) return nullptr;
        return &kRoster24[static_cast<size_t>(idx)];
    }

    vesper::Ammo cycleAmmo(hands::Side hand_side) {
        const int next = (static_cast<int>(selected_ammo) + 1) % 5;
        selected_ammo = static_cast<vesper::Ammo>(next);
        ammo_cycles += 1;
        q3.haptics.emitCylinderClick(hand_side, 0.85f);
        pushEvent("AMMO_CYCLE", static_cast<float>(next));
        return selected_ammo;
    }

    bool loadPistolRound(hands::Side side) {
        const auto* spec = equippedSpec(side);
        if (!spec || spec->weapon_class != WeaponClass::Pistol) return false;
        auto& pst = pistols[static_cast<size_t>(side)];
        if (pst.loadOne(selected_ammo)) {
            q3.haptics.emitCylinderClick(side, 0.9f);
            pushEvent("PISTOL_LOAD", static_cast<float>(pst.loadedCount()));
            return true;
        }
        return false;
    }

    bool loadRifleRound(hands::Side side) {
        const auto* spec = equippedSpec(side);
        if (!spec || spec->weapon_class != WeaponClass::Rifle) return false;
        auto& rst = rifles[static_cast<size_t>(side)];
        if (rst.loadOne(selected_ammo)) {
            q3.haptics.emitCylinderClick(side, 0.9f);
            pushEvent("RIFLE_LOAD", static_cast<float>(rst.totalLoaded()));
            return true;
        }
        return false;
    }

    void startDuelistAttack(DuelistSlot slot, BladePlane plane, float duration_s = 0.85f,
                            float damage = 18.f, bool high_sweep = false) {
        auto& d = duelists[static_cast<size_t>(slot)];
        if (!d.alive) return;
        d.blade_active = true;
        d.blade_plane = plane;
        d.attack_duration_s = std::max(0.15f, duration_s);
        d.attack_timer_s = d.attack_duration_s;
        d.attack_damage = damage;
        d.high_sweep = high_sweep;
        d.in_bind = false;
        d.bind_elapsed_s = 0.f;
        locomotion.setNeutralAnchor(locomotion.head_stage_pos, head_yaw_rad);
    }

    void spawnProjectile(DuelistSlot source, iron::Vec3 target_pos, float speed_mps,
                         vesper::Ammo ammo = vesper::Ammo::Aether, bool catchable = true) {
        const auto& src = duelists[static_cast<size_t>(source)];
        const iron::Vec3 origin{src.pos.x, 1.38f, src.pos.z};
        const iron::Vec3 dir = iron::unit(target_pos - origin, {0.f, 0.f, 1.f});
        Projectile p{};
        p.source = source;
        p.pos = origin;
        p.prev_pos = origin;
        p.vel = dir * std::max(1.0f, speed_mps);
        p.ammo = ammo;
        p.marked_catchable = catchable;
        p.active = true;
        projectiles.push_back(p);
    }

    Duelist* findBestTarget() noexcept {
        Duelist* best = nullptr;
        float best_score = 1e9f;
        const iron::Vec3 head_p = locomotion.headWorldPos();
        const iron::Vec3 head_fwd = iron::unit(iron::rotate(q3.rig.head.q, {0.f, 0.f, -1.f}), {0.f, 0.f, -1.f});
        for (auto& d : duelists) {
            if (!d.alive) continue;
            const iron::Vec3 to_d = d.pos - head_p;
            const float dist = iron::length(iron::Vec3{to_d.x, 0.f, to_d.z});
            const iron::Vec3 flat = iron::unit(iron::Vec3{to_d.x, 0.f, to_d.z}, {0.f, 0.f, -1.f});
            const float align = iron::dot(flat, iron::unit(iron::Vec3{head_fwd.x, 0.f, head_fwd.z}, {0.f, 0.f, -1.f}));
            const float score = dist - align * 1.5f;
            if (score < best_score) {
                best_score = score;
                best = &d;
            }
        }
        return best;
    }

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
    void applyDamageToDuelist(Duelist& d, float hp_dmg, float guard_dmg, float balance_dmg,
                              bool unblockable) {
        if (!d.alive) return;
        float final_hp = hp_dmg;
        if (!unblockable && d.guard > 0.f && !d.staggered) {
            d.guard = std::max(0.f, d.guard - guard_dmg);
            final_hp = hp_dmg * 0.45f;
            if (d.guard <= 0.f) {
                d.staggered = true;
                d.stagger_timer_s = 1.6f;
                d.blade_active = false;
                pushEvent("+GUARD SHATTER", guard_dmg, static_cast<int>(d.slot));
            }
        } else {
            d.guard = std::max(0.f, d.guard - guard_dmg * 0.5f);
        }

        d.balance = std::max(0.f, d.balance - balance_dmg);
        if (d.balance <= 0.f && !d.staggered) {
            d.staggered = true;
            d.stagger_timer_s = 1.6f;
            d.blade_active = false;
            pushEvent("+BALANCE SHATTER", balance_dmg, static_cast<int>(d.slot));
        }

        if (final_hp > 0.f) {
            d.hp = std::max(0.f, d.hp - final_hp);
            if (d.hp <= 0.f) {
                d.alive = false;
                d.blade_active = false;
                d.in_bind = false;
                pushEvent("+DUELIST DEFEATED", final_hp, static_cast<int>(d.slot));
            }
        }
    }

    MomentumSnapshot computeMomentum(const SixDoFHandState& h, const WeaponSpec& spec,
                                     bool is_polearm_braced) const noexcept {
        MomentumSnapshot snap{};
        snap.weapon_mass_kg = spec.mass_kg;
        snap.weapon_length_m = spec.length_m;

        const iron::Vec3 blade_dir =
            is_polearm_braced ? iron::unit(q3.rig.shaft_vector, h.forwardAxis()) : h.forwardAxis();
        const float eff_reach =
            is_polearm_braced ? polearmEffectiveReach(spec, q3.rig.brace_distance_m) : spec.length_m;
        snap.effective_reach_m = eff_reach;
        snap.leverage_mult =
            is_polearm_braced ? polearmLeverageMomentum(q3.rig.brace_distance_m) : 1.0f;

        const iron::Vec3 tip_offset = blade_dir * eff_reach;
        const iron::Vec3 tip_vel = h.linear_vel + iron::cross(h.angular_vel, tip_offset);
        snap.tip_speed_mps = iron::length(tip_vel);

        // Forward step velocity inside clearWalkingRoom along facing (-Z rotated by head_yaw_rad)
        const iron::Vec3 fwd_xz = iron::rotate(iron::angles(head_yaw_rad), {0.f, 0.f, -1.f});
        const float fwd_step = std::max(0.f, iron::dot(locomotion.head_xz_vel, fwd_xz));
        snap.forward_step_speed_mps = fwd_step;
        snap.step_momentum_active =
            (fwd_step >= kStepMomentumMinSpeedMps) &&
            locomotion.isInsideClearRoom(locomotion.head_stage_pos);

        const float step_vel_term = snap.step_momentum_active ? (kStepMomentumVelBonus * fwd_step) : 0.f;
        snap.effective_momentum =
            spec.mass_kg * (snap.tip_speed_mps + step_vel_term) * snap.leverage_mult;

        // Normalize across realistic 6DoF VR tip speeds (1.5..6.0 m/s), weapon masses (0.65..2.65 kg),
        // forward step transfer, and 2H shaft leverage without premature saturation.
        const float raw_mult = 0.65f + 0.14f * snap.effective_momentum;
        snap.damage_mult = std::clamp(raw_mult, 0.65f, 2.60f);
        return snap;
    }

    void handleButtons(hands::Side side) {
        if (q3.primaryPressedEdge(side)) {
            cycleAmmo(side);
        }
        if (q3.secondaryPressedEdge(side)) {
            const auto* spec = equippedSpec(side);
            if (spec && spec->weapon_class == WeaponClass::Pistol) {
                auto& pst = pistols[static_cast<size_t>(side)];
                const bool opened = pst.toggleLatch();
                q3.haptics.emitCylinderClick(side, 0.9f);
                pushEvent(opened ? "CYLINDER_OPEN" : "CYLINDER_CLOSE",
                          static_cast<float>(pst.loadedCount()));
            } else {
                if (q3.tryHolsterSwap(side)) {
                    holster_swaps += 1;
                    // Re-sync pistol/rifle state for newly drawn weapon
                    const int new_idx = q3.hand(side).equipped_weapon;
                    if (new_idx >= 0 && new_idx < static_cast<int>(kRosterCount)) {
                        const auto& ns = kRoster24[static_cast<size_t>(new_idx)];
                        if (ns.weapon_class == WeaponClass::Pistol) {
                            pistols[static_cast<size_t>(side)].initForWeapon(new_idx, true);
                        } else if (ns.weapon_class == WeaponClass::Rifle) {
                            rifles[static_cast<size_t>(side)].initForWeapon(new_idx, true);
                        }
                    }
                    pushEvent("HOLSTER_SWAP", static_cast<float>(new_idx));
                }
            }
        }
    }

    void updateBindAndRiposte(float dt) {
        if (bind.bind_riposte_ready) {
            bind.bind_riposte_window_s = std::max(0.f, bind.bind_riposte_window_s - dt);
            if (bind.bind_riposte_window_s <= 0.f) {
                bind.bind_riposte_ready = false;
            }
        }

        // Check active bind progression & wind-around disengage
        if (bind.in_bind) {
            auto& d = duelists[static_cast<size_t>(bind.target_slot)];
            if (!d.alive || !d.blade_active) {
                bind.in_bind = false;
                d.in_bind = false;
                return;
            }
            const auto& h = q3.hand(bind.bind_hand);
            const auto* spec = equippedSpec(bind.bind_hand);
            const bool is_polearm = spec && spec->weapon_class == WeaponClass::Polearm;
            const bool still_held = spec && isMelee(spec->weapon_class) &&
                                    (is_polearm ? q3.twoHandedBraced() : h.grip_held);
            if (!still_held) {
                bind.in_bind = false;
                d.in_bind = false;
                return;
            }

            bind.bind_duration_s += dt;
            d.bind_elapsed_s += dt;
            bind.grind_haptic_accum_s += dt;
            if (bind.grind_haptic_accum_s >= 0.14f) {
                bind.grind_haptic_accum_s = 0.f;
                q3.emitHaptic(bind.bind_hand, 0.44f, 0.040f, 145.f, "bind_grind");
            }

            const iron::Vec3 cur_axis =
                is_polearm ? iron::unit(q3.rig.shaft_vector, h.forwardAxis()) : h.forwardAxis();
            const float axis_twist = angleBetweenAxesDeg(bind.bind_start_blade_axis, cur_axis);
            const float q_twist = quatAngleDeg(bind.bind_start_hand_q, h.pose.q);
            bind.last_wrist_twist_deg = std::max(axis_twist, q_twist);

            const iron::Vec3 head_xz{locomotion.head_stage_pos.x, 0.f, locomotion.head_stage_pos.z};
            const iron::Vec3 rel_xz = head_xz - bind.bind_start_head_xz;
            const iron::Vec3 local_rel = iron::rotate(hands::inverse(iron::angles(head_yaw_rad)), rel_xz);
            bind.last_lateral_step_m = std::abs(local_rel.x);

            const bool step_disengage =
                (bind.last_lateral_step_m >= kBindDisengageStepM) &&
                locomotion.isInsideClearRoom(locomotion.head_stage_pos);
            const bool twist_disengage = (bind.last_wrist_twist_deg >= kBindDisengageTwistDeg);

            if (step_disengage || twist_disengage) {
                bind.in_bind = false;
                d.in_bind = false;
                d.blade_active = false; // enemy weapon displaced by wind-around
                bind.bind_riposte_ready = true;
                bind.bind_riposte_window_s = kBindRiposteWindowS;
                bind.disengaged_by_step = step_disengage;
                bind.disengaged_by_twist = twist_disengage;
                bind_disengages += 1;
                q3.emitHaptic(bind.bind_hand, 0.60f, 0.045f, 165.f, "bind_grind");
                pushEvent("+BIND WIND-AROUND",
                          step_disengage ? bind.last_lateral_step_m : bind.last_wrist_twist_deg,
                          static_cast<int>(d.slot));
            }
            return;
        }

        // Try entering a new blade-on-blade bind if any duelist has an active weapon plane
        if (bind.bind_riposte_ready) return;
        for (auto& d : duelists) {
            if (!d.alive || !d.blade_active) continue;
            const iron::Vec3 enemy_axis = bladeAxisWorld(d.blade_plane);
            for (hands::Side side : {hands::Side::Right, hands::Side::Left}) {
                const auto* spec = equippedSpec(side);
                if (!spec || !isMelee(spec->weapon_class)) continue;
                const auto& h = q3.hand(side);
                const bool is_polearm = (spec->weapon_class == WeaponClass::Polearm);
                if (is_polearm) {
                    if (side != q3.rig.primary_hand || !q3.twoHandedBraced()) continue;
                } else {
                    if (!h.grip_held) continue;
                }
                const iron::Vec3 player_axis =
                    is_polearm ? iron::unit(q3.rig.shaft_vector, h.forwardAxis()) : h.forwardAxis();
                const float angle_deg = angleBetweenAxesDeg(player_axis, enemy_axis);
                if (angle_deg <= kBindMaxAngleDeg) {
                    bind.in_bind = true;
                    bind.target_slot = d.slot;
                    bind.bind_hand = side;
                    bind.bind_angle_deg = angle_deg;
                    bind.bind_duration_s = 0.f;
                    bind.grind_haptic_accum_s = 0.f;
                    bind.bind_start_blade_axis = player_axis;
                    bind.bind_start_hand_q = h.pose.q;
                    bind.bind_start_head_xz = {locomotion.head_stage_pos.x, 0.f, locomotion.head_stage_pos.z};
                    bind.last_wrist_twist_deg = 0.f;
                    bind.last_lateral_step_m = 0.f;
                    bind.disengaged_by_step = false;
                    bind.disengaged_by_twist = false;
                    d.in_bind = true;
                    d.bind_elapsed_s = 0.f;
                    bind_entries += 1;
                    q3.emitHaptic(side, 0.50f, 0.050f, 145.f, "bind_grind");
                    pushEvent("+BLADE BIND", angle_deg, static_cast<int>(d.slot));
                    return;
                }
            }
        }
    }

    void updateMeleeAndPolearms(float dt, const hands::Pose& head_world) {
        // 1. Update PolearmSpin if primary holds a braced Polearm
        const auto* prim_spec = equippedSpec(q3.rig.primary_hand);
        const bool primary_is_polearm = prim_spec && prim_spec->weapon_class == WeaponClass::Polearm;

        if (primary_is_polearm && q3.twoHandedBraced()) {
            const float eff_reach = polearmEffectiveReach(*prim_spec, q3.rig.brace_distance_m);
            const bool sweep_completed = polearm_spin.step(
                dt,
                q3.primary().pose.p,
                q3.support().pose.p,
                head_world,
                head_yaw_rad,
                eff_reach,
                locomotion.stage_pose.q,
                locomotion.stage_pose.q);

            // TwinBladeSpin widens front pinwheel shield radius
            if (prim_spec->per_weapon_trait == WeaponTrait::TwinBladeSpin) {
                polearm_spin.shieldRadius = std::min(0.95f, polearm_spin.shieldRadius + 0.12f);
            }

            // Mode 2: Around-body / overhead 0.0 HP guard & balance shatter sweep
            if (sweep_completed) {
                polearm_mode2_sweeps += 1;
                const float lev = polearmLeverageMomentum(q3.rig.brace_distance_m);
                const float trait_bonus =
                    (prim_spec->per_weapon_trait == WeaponTrait::HookedScythe ||
                     prim_spec->per_weapon_trait == WeaponTrait::CrookSnare)
                        ? 1.25f
                        : 1.0f;
                const float guard_shatter = prim_spec->guard_pressure * 1.65f * lev * trait_bonus;
                const float balance_shatter = prim_spec->posture_damage * 1.75f * lev * trait_bonus;

                for (auto& d : duelists) {
                    if (!d.alive) continue;
                    // Strictly 0.0 HP damage in Mode 2!
                    applyDamageToDuelist(d, 0.0f, guard_shatter, balance_shatter, false);
                }
                polearm_mode2_hp_dealt += 0.0f;
                q3.haptics.emitBoth(0.75f, 0.060f, 150.f, "brace_snap");
                pushEvent("+POLEARM MODE2 SHATTER (0 HP)", guard_shatter);
            }
        } else {
            polearm_spin = {};
        }

        // 2. Evaluate deliberate cuts & axial thrusts for both hands
        for (hands::Side side : {hands::Side::Right, hands::Side::Left}) {
            const size_t si = static_cast<size_t>(side);
            melee_cooldown_s[si] = std::max(0.f, melee_cooldown_s[si] - dt);

            const auto* spec = equippedSpec(side);
            if (!spec || !isMelee(spec->weapon_class)) {
                cut_consumed[si] = false;
                continue;
            }
            const auto& h = q3.hand(side);
            if (!h.cut_qualified) {
                cut_consumed[si] = false;
            }

            const bool want_cut = h.cut_qualified && !cut_consumed[si];
            const bool want_thrust = h.thrust_qualified;
            if (!want_cut && !want_thrust) continue;
            if (melee_cooldown_s[si] > 0.f) continue;

            // Do not fire normal swings while locked in a blade-on-blade bind
            if (bind.in_bind && bind.bind_hand == side) continue;

            const bool is_polearm = (spec->weapon_class == WeaponClass::Polearm);
            if (is_polearm) {
                // Strictly require 2H brace on primary hand
                if (side != q3.rig.primary_hand || !q3.twoHandedBraced()) {
                    rejected_unbraced_polearm += 1;
                    if (want_cut) cut_consumed[si] = true;
                    pushEvent("!UNBRACED POLEARM");
                    continue;
                }
                // Mode 3 front pinwheel shield strictly deals 0 HP / 0 guard to enemies
                if (polearm_spin.shield) {
                    if (want_cut) cut_consumed[si] = true;
                    continue;
                }
                // While winding a Mode 2 horizontal sweep, suppress Mode 1 HP strike
                if (polearm_spin.winding) {
                    continue;
                }
            } else {
                if (!h.grip_held) continue;
            }

            Duelist* target = bind.bind_riposte_ready
                                  ? &duelists[static_cast<size_t>(bind.target_slot)]
                                  : findBestTarget();
            if (!target || !target->alive) continue;

            const MomentumSnapshot snap = computeMomentum(h, *spec, is_polearm);
            last_momentum = snap;

            float dmg = spec->base_damage * snap.damage_mult;
            float gdmg = spec->guard_pressure * snap.damage_mult;
            float bdmg = spec->posture_damage * snap.damage_mult;

            // Trait bonuses
            if (want_thrust && (spec->per_weapon_trait == WeaponTrait::NeedleThrust ||
                                spec->per_weapon_trait == WeaponTrait::ArmorChisel)) {
                dmg *= 1.20f;
                bdmg *= 1.25f;
            } else if (spec->per_weapon_trait == WeaponTrait::CrescentHook) {
                gdmg *= 1.25f;
            } else if (spec->per_weapon_trait == WeaponTrait::ShearCleaver) {
                dmg *= 1.12f;
                bdmg *= 1.20f;
            } else if (spec->per_weapon_trait == WeaponTrait::SerratedBleed) {
                bdmg *= 1.20f;
            }

            bool unblockable = false;
            if (bind.bind_riposte_ready) {
                dmg *= kBindRiposteDmgMult; // 1.85x unblockable Bind Riposte
                unblockable = true;
                hitstop_s = kBindRiposteHitstopS; // 55 ms hitstop
                bind.bind_riposte_ready = false;
                bind.bind_riposte_window_s = 0.f;
                bind_riposte_hits += 1;
                q3.haptics.emitParryClang(side, 1.0f);
                pushEvent("+BIND RIPOSTE (1.85x)", dmg, static_cast<int>(target->slot));
            } else {
                if (snap.step_momentum_active) {
                    step_momentum_hits += 1;
                    q3.emitHaptic(side, 0.78f, 0.055f, 135.f, "step_impact");
                    pushEvent("+STEP MOMENTUM", snap.effective_momentum, static_cast<int>(target->slot));
                }
                if (is_polearm) {
                    polearm_mode1_hits += 1;
                    pushEvent("+POLEARM MODE1 HIT", dmg, static_cast<int>(target->slot));
                } else {
                    pushEvent(want_thrust ? "+SWORD THRUST" : "+SWORD CUT",
                              dmg, static_cast<int>(target->slot));
                }
            }

            applyDamageToDuelist(*target, dmg, gdmg, bdmg, unblockable);
            total_melee_hits += 1;
            if (want_cut) cut_consumed[si] = true;
            melee_cooldown_s[si] = 0.14f;
        }
    }

    void updateRanged(float dt, const hands::Pose& head_world) {
        for (hands::Side side : {hands::Side::Right, hands::Side::Left}) {
            const auto* spec = equippedSpec(side);
            if (!spec || !isRanged(spec->weapon_class)) continue;
            const size_t si = static_cast<size_t>(side);
            const auto& ts = q3.touchState(side);

            if (spec->weapon_class == WeaponClass::Pistol) {
                auto& pst = pistols[si];
                if (ts.triggerPressedEdge()) {
                    if (pst.cylinder_open) {
                        rejected_open_cylinder += 1;
                        pushEvent("!CYLINDER OPEN");
                        continue;
                    }
                    bool used_free = false;
                    const auto fired = pst.fireRound(used_free);
                    if (fired) {
                        pistol_shots_fired += 1;
                        if (used_free) {
                            pistol_free_ripostes += 1;
                            q3.haptics.emitParryClang(side, 0.9f);
                            pushEvent("+BOLT-CATCH FREE RIPOSTE (0 COST)", spec->base_damage);
                        } else {
                            q3.haptics.emitCylinderClick(side, 1.0f);
                            pushEvent("+PISTOL SHOT", static_cast<float>(pst.loadedCount()));
                        }
                        if (Duelist* target = findBestTarget()) {
                            const float mult = ammoDamageMultiplier(*fired) * (used_free ? 1.40f : 1.0f);
                            applyDamageToDuelist(*target,
                                                 spec->base_damage * mult,
                                                 spec->guard_pressure * mult,
                                                 spec->posture_damage * mult,
                                                 used_free);
                        }
                    }
                }
            } else if (spec->weapon_class == WeaponClass::Rifle) {
                if (side != q3.rig.primary_hand) continue;
                auto& rst = rifles[si];

                // Clear strict release gate only when trigger physically releases
                if (!ts.triggerHeld()) {
                    rst.release_gate_locked = false;
                }

                // Trigger-held manual RifleLeverGesture while chamber is empty and braced
                if (ts.triggerHeld() && !rst.chambered.has_value() && !rst.magazine.empty()) {
                    const auto brace = q3.bracePair();
                    const bool cycled = rst.lever.sample(
                        q3.hand(side).pose, head_world.p, dt,
                        ts.triggerHeld(), rst.chambered.has_value(),
                        brace, q3.hand(side).pose.q);
                    if (cycled) {
                        rst.chambered = rst.magazine.front();
                        rst.magazine.erase(rst.magazine.begin());
                        rst.release_gate_locked = true;
                        rifle_lever_cycles += 1;
                        q3.haptics.emitLeverSnap(side, 1.0f);
                        pushEvent("+LEVER SNAP", static_cast<float>(rst.totalLoaded()));
                    }
                } else if (!ts.triggerHeld()) {
                    rst.lever = {};
                }

                // Firing check: strictly foregrip-braced + release gate clear
                if (ts.triggerPressedEdge()) {
                    if (!q3.twoHandedBraced()) {
                        rejected_unbraced_rifle += 1;
                        pushEvent("!UNBRACED RIFLE");
                        continue;
                    }
                    if (rst.release_gate_locked) {
                        rejected_rifle_release_gate += 1;
                        pushEvent("!RELEASE GATE");
                        continue;
                    }
                    if (rst.chambered.has_value()) {
                        const auto fired = *rst.chambered;
                        rst.chambered.reset();
                        rifle_shots_fired += 1;
                        q3.haptics.emitLeverSnap(side, 0.95f);
                        pushEvent("+RIFLE SHOT", static_cast<float>(rst.totalLoaded()));
                        if (Duelist* target = findBestTarget()) {
                            const float mult = ammoDamageMultiplier(fired);
                            applyDamageToDuelist(*target,
                                                 spec->base_damage * mult,
                                                 spec->guard_pressure * mult,
                                                 spec->posture_damage * mult,
                                                 false);
                        }
                    }
                }
            }
        }
    }

    void updateProjectiles(float dt) {
        const iron::Vec3 head_w = locomotion.headWorldPos();
        for (auto& p : projectiles) {
            if (!p.active) continue;
            p.prev_pos = p.pos;
            p.pos = p.pos + p.vel * dt;

            // 1. Polearm Mode 3 front pinwheel projectile-only shield
            if (polearm_spin.shield) {
                if (polearm_spin.intercept(p.prev_pos, p.pos, p.radius)) {
                    p.active = false;
                    p.deflected_by_spin = true;
                    polearm_mode3_deflects += 1;
                    // Strictly 0 HP and 0 guard dealt to enemies by Mode 3
                    q3.haptics.emitParryClang(q3.rig.primary_hand, 0.85f);
                    pushEvent("+POLEARM MODE3 DEFLECT", 0.f);
                    continue;
                }
            }

            // 2. Pistol Bolt-Catch -> 0-cost Free Riposte
            if (p.marked_catchable) {
                bool caught = false;
                for (hands::Side side : {hands::Side::Right, hands::Side::Left}) {
                    const auto* spec = equippedSpec(side);
                    if (!spec || spec->weapon_class != WeaponClass::Pistol) continue;
                    const float catch_r =
                        (spec->per_weapon_trait == WeaponTrait::BalancedSix ||
                         spec->per_weapon_trait == WeaponTrait::SootScatter)
                            ? kBoltCatchRadiusM + 0.06f
                            : kBoltCatchRadiusM;
                    const auto& h = q3.hand(side);
                    if (iron::length(p.pos - h.pose.p) <= catch_r) {
                        auto& pst = pistols[static_cast<size_t>(side)];
                        pst.free_riposte_ready = true;
                        pst.free_riposte_ammo = p.ammo;
                        p.active = false;
                        p.caught_by_pistol = true;
                        pistol_bolt_catches += 1;
                        q3.haptics.emitParryClang(side, 0.90f);
                        pushEvent("+BOLT CATCH (FREE RIPOSTE)", 0.f);
                        caught = true;
                        break;
                    }
                }
                if (caught) continue;
            }

            // 3. Player hit check (evaded by crouch or lateral step)
            if (iron::length(p.pos - head_w) <= 0.22f) {
                p.active = false;
                player_hp = std::max(0.f, player_hp - p.damage);
                pushEvent("PLAYER_HIT_BOLT", p.damage);
            } else if (iron::length(p.pos - head_w) > 12.f) {
                p.active = false;
            }
        }
    }

    void updateDuelists(float dt) {
        for (auto& d : duelists) {
            if (!d.alive) continue;
            if (d.staggered) {
                d.stagger_timer_s = std::max(0.f, d.stagger_timer_s - dt);
                if (d.stagger_timer_s <= 0.f) {
                    d.staggered = false;
                    d.guard = d.max_guard * 0.5f;
                    d.balance = d.max_balance * 0.6f;
                }
            }
            if (d.blade_active && !d.in_bind) {
                d.attack_timer_s -= dt;
                if (d.attack_timer_s <= 0.f) {
                    d.blade_active = false;
                    const bool evaded = (d.high_sweep && locomotion.crouched) ||
                                        locomotion.dodge_lean_active;
                    if (evaded) {
                        pushEvent("+DODGE EVADE", d.attack_damage, static_cast<int>(d.slot));
                    } else {
                        player_hp = std::max(0.f, player_hp - d.attack_damage);
                        pushEvent("PLAYER_HIT", d.attack_damage, static_cast<int>(d.slot));
                    }
                }
            }
        }
    }

    void stepInternal(float dt,
                      const hands::Pose& raw_head_stage_pose,
                      const quest3::TouchPlusInput& left_in,
                      const quest3::TouchPlusInput& right_in,
                      const hands::Pose& stage_delta) {
        if (dt <= 0.f) return;
        sim_time_s += dt;

        // 1. Real playspace locomotion (clamped inside clearWalkingRoom; zero stick locomotion)
        locomotion.update(dt, raw_head_stage_pose.p);
        const hands::Pose clamped_stage_head{locomotion.head_stage_pos, raw_head_stage_pose.q};
        const hands::Pose head_world = locomotion.mapToWorld(clamped_stage_head);

        // 2. Quest 3 Touch Plus + SixDoFRig update (with stage_delta subtraction)
        q3.update(dt, head_world, left_in, right_in, stage_delta);
        head_yaw_rad = quest3::TrackingVolume::headYaw(head_world);

        // 3. Controller button edges (A/X ammo cycle, B/Y latch or holster swap)
        handleButtons(hands::Side::Left);
        handleButtons(hands::Side::Right);

        // 4. Hitstop freeze (pauses enemy attacks & projectiles while keeping hand tracking live)
        if (hitstop_s > 0.f) {
            hitstop_s = std::max(0.f, hitstop_s - dt);
            return;
        }

        // 5. Blade-on-blade bind & wind-around riposte
        updateBindAndRiposte(dt);

        // 6. 6DoF momentum melee & 3-mode braced polearms
        updateMeleeAndPolearms(dt, head_world);

        // 7. Pistols & foregrip-braced lever rifles
        updateRanged(dt, head_world);

        // 8. Projectiles & duelists
        updateProjectiles(dt);
        updateDuelists(dt);
    }
};

} // namespace vesper::vr::combat_iter::iter10
