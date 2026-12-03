// Iteration 03 — Stillness & Glass
// 6DoF Motion-Driven Time-Dilation x 24-Weapon Tactical Ossuary
// Strictly enforces:
//   1. Continuous 6DoF motion-driven time dilation (0.04x still -> 1.00x active)
//   2. Real PlayspaceLocomotion via clearWalkingRoom (zero artificial movement, frameChange invariant)
//   3. Full 24-weapon kRoster24 arsenal with all 4 Vesper weapon class rules
#pragma once

#include "../roster_24.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <vector>

namespace vesper::vr::combat_iter::superhot {

// ---------------------------------------------------------------------------
// 1. 6DoF Motion-Driven Time-Dilation Controller (SUPERHOT VR)
// ---------------------------------------------------------------------------

struct TimeDilationState {
    static constexpr float kStillSpeedMps  = 0.08f;
    static constexpr float kActiveSpeedMps = 1.35f;
    static constexpr float kStillTimeScale = 0.04f;
    static constexpr float kActiveTimeScale = 1.00f;
    static constexpr float kBurstDecayPerS = 2.80f;

    float time_scale = kStillTimeScale;
    float last_raw_speed_mps = 0.f;
    float last_effective_speed_mps = 0.f;
    float burst_scale = 0.f;

    float real_time_s = 0.f;
    float world_time_s = 0.f;
    float still_real_time_s = 0.f;
    float active_real_time_s = 0.f;

    // Heavier weapons cost more motion-time per swing/draw/reload;
    // light blades (e.g. vestry_shard 0.65 kg) minimize time advance.
    static constexpr float massTimeMultiplier(float mass_kg) noexcept {
        if (mass_kg <= 0.f) return 0.85f;
        const float raw = 0.75f + 0.145f * mass_kg;
        return std::clamp(raw, 0.80f, 1.30f);
    }

    void injectActionBurst(float base_scale, float mass_kg) noexcept {
        const float scaled = std::clamp(base_scale * massTimeMultiplier(mass_kg),
                                        kStillTimeScale, kActiveTimeScale);
        burst_scale = std::max(burst_scale, scaled);
    }

    float step(float real_dt, float raw_motion_speed_mps, float held_mass_kg) noexcept {
        if (real_dt <= 0.f) return 0.f;
        last_raw_speed_mps = std::max(0.f, raw_motion_speed_mps);
        const float mass_mult = massTimeMultiplier(held_mass_kg);
        last_effective_speed_mps =
            (last_raw_speed_mps <= kStillSpeedMps) ? last_raw_speed_mps
                                                   : (last_raw_speed_mps * mass_mult);

        float motion_scale = kStillTimeScale;
        if (last_raw_speed_mps <= kStillSpeedMps) {
            motion_scale = kStillTimeScale;
        } else if (last_effective_speed_mps >= kActiveSpeedMps) {
            motion_scale = kActiveTimeScale;
        } else {
            const float t = std::clamp(
                (last_effective_speed_mps - kStillSpeedMps) / (kActiveSpeedMps - kStillSpeedMps),
                0.f, 1.f);
            const float smooth = t * t * (3.f - 2.f * t);
            motion_scale = kStillTimeScale + smooth * (kActiveTimeScale - kStillTimeScale);
        }

        time_scale = std::clamp(std::max(motion_scale, burst_scale),
                                kStillTimeScale, kActiveTimeScale);
        const float world_dt = real_dt * time_scale;

        real_time_s += real_dt;
        world_time_s += world_dt;
        if (time_scale <= kStillTimeScale + 0.005f) {
            still_real_time_s += real_dt;
        } else if (time_scale >= 0.85f) {
            active_real_time_s += real_dt;
        }

        burst_scale = std::max(0.f, burst_scale - kBurstDecayPerS * real_dt);
        return world_dt;
    }
};

// ---------------------------------------------------------------------------
// 2. Ammunition & Geometry Helpers
// ---------------------------------------------------------------------------

inline constexpr float ammoDamageScale(Ammo a) noexcept {
    switch (a) {
        case Ammo::Plain:  return 1.00f;
        case Ammo::Heavy:  return 1.25f;
        case Ammo::Cinder: return 1.18f;
        case Ammo::Bile:   return 1.10f;
        case Ammo::Aether: return 1.22f;
    }
    return 1.00f;
}

inline constexpr float ammoGuardScale(Ammo a) noexcept {
    switch (a) {
        case Ammo::Plain:  return 1.00f;
        case Ammo::Heavy:  return 1.35f;
        case Ammo::Cinder: return 1.10f;
        case Ammo::Bile:   return 1.25f;
        case Ammo::Aether: return 1.15f;
    }
    return 1.00f;
}

inline constexpr int ammoPierceBonus(Ammo a) noexcept {
    return (a == Ammo::Heavy || a == Ammo::Aether) ? 1 : 0;
}

inline float pointToSegmentDist(iron::Vec3 p, iron::Vec3 a, iron::Vec3 b) noexcept {
    const iron::Vec3 ab = b - a;
    const float len_sq = iron::dot(ab, ab);
    if (len_sq <= 1e-8f) return iron::length(p - a);
    const float t = std::clamp(iron::dot(p - a, ab) / len_sq, 0.f, 1.f);
    return iron::length(p - (a + ab * t));
}

inline std::optional<float> rayToSphereHitT(iron::Vec3 origin, iron::Vec3 dir,
                                            iron::Vec3 center, float radius) noexcept {
    const iron::Vec3 oc = center - origin;
    const float proj = iron::dot(oc, dir);
    if (proj < 0.f) return std::nullopt;
    const iron::Vec3 closest = origin + dir * proj;
    if (iron::length(center - closest) <= radius) return proj;
    return std::nullopt;
}

// ---------------------------------------------------------------------------
// 3. Pistol Round-Preserving Cylinder & Lever-Action Rifle Mechanism
// ---------------------------------------------------------------------------

struct PistolCylinderState {
    uint8_t weapon_index = 12;
    int capacity = 6;
    int barrel_index = 0;
    bool head_ahead = false;
    bool open = false;
    std::array<std::optional<Ammo>, 12> chambers{};

    void init(uint8_t roster_idx, Ammo default_ammo = Ammo::Plain) {
        weapon_index = roster_idx;
        capacity = static_cast<int>(kRoster24.at(roster_idx).capacity);
        barrel_index = 0;
        head_ahead = false;
        open = false;
        chambers.fill(std::nullopt);
        for (int i = 0; i < capacity; ++i) chambers[static_cast<size_t>(i)] = default_ammo;
    }

    int loadedCount() const noexcept {
        int count = 0;
        for (int i = 0; i < capacity; ++i) {
            if (chambers[static_cast<size_t>(i)].has_value()) ++count;
        }
        return count;
    }

    // Opening preserves every unfired round in its exact chamber slot.
    bool openCylinder() noexcept {
        if (open) return false;
        open = true;
        return true;
    }

    // Closing preserves all loaded chambers without resetting or duplicating rounds.
    bool closeCylinder() noexcept {
        if (!open) return false;
        open = false;
        return true;
    }

    // Loads one cartridge into the next empty chamber using vesper::vr::pistol::loadSlot.
    bool loadRound(Ammo round) noexcept {
        if (!open || capacity <= 0) return false;
        const int loaded = loadedCount();
        if (loaded >= capacity) return false;
        const int preferred = vesper::vr::pistol::loadSlot(barrel_index, head_ahead, loaded, capacity);
        if (!chambers[static_cast<size_t>(preferred)].has_value()) {
            chambers[static_cast<size_t>(preferred)] = round;
            return true;
        }
        for (int offset = 0; offset < capacity; ++offset) {
            const int slot = (preferred + offset) % capacity;
            if (!chambers[static_cast<size_t>(slot)].has_value()) {
                chambers[static_cast<size_t>(slot)] = round;
                return true;
            }
        }
        return false;
    }

    std::optional<Ammo> fireChamber() noexcept {
        if (open || capacity <= 0) return std::nullopt;
        const int slot = vesper::vr::pistol::headSlot(barrel_index, head_ahead, capacity);
        auto fired = chambers[static_cast<size_t>(slot)];
        chambers[static_cast<size_t>(slot)].reset();
        barrel_index = (barrel_index + 1) % capacity;
        return fired;
    }
};

struct RifleMechanismState {
    uint8_t weapon_index = 18;
    int capacity = 6;
    std::vector<Ammo> magazine{};
    std::optional<Ammo> chamber{};
    bool need_trigger_release = false;
    vesper::vr::RifleLeverGesture lever{};

    void init(uint8_t roster_idx, Ammo default_ammo = Ammo::Plain) {
        weapon_index = roster_idx;
        capacity = static_cast<int>(kRoster24.at(roster_idx).capacity);
        magazine.clear();
        chamber = default_ammo;
        for (int i = 1; i < capacity; ++i) magazine.push_back(default_ammo);
        need_trigger_release = false;
        lever = {};
    }

    int totalLoaded() const noexcept {
        return static_cast<int>(magazine.size()) + (chamber.has_value() ? 1 : 0);
    }

    bool sidePortLoad(Ammo round) {
        if (totalLoaded() >= capacity) return false;
        magazine.push_back(round);
        return true;
    }

    bool cycleLever(const hands::Pose& hand, iron::Vec3 head_p, float dt,
                    bool trigger_held,
                    const std::optional<std::pair<iron::Vec3, iron::Vec3>>& brace,
                    iron::Quaternion orientation) {
        if (!lever.sample(hand, head_p, dt, trigger_held, chamber.has_value(), brace, orientation)) {
            return false;
        }
        if (!magazine.empty()) {
            chamber = magazine.front();
            magazine.erase(magazine.begin());
        }
        need_trigger_release = true;
        return true;
    }

    void onTriggerReleased() noexcept {
        need_trigger_release = false;
        lever = {};
    }

    std::optional<Ammo> fire(bool braced) noexcept {
        if (!braced || need_trigger_release || !chamber.has_value()) return std::nullopt;
        auto fired = chamber;
        chamber.reset();
        return fired;
    }
};

// ---------------------------------------------------------------------------
// 4. World Entities (Enemies & Slow-Mo Danmaku Bolts)
// ---------------------------------------------------------------------------

struct EnemyUnit {
    int id = 0;
    iron::Vec3 pos{0.f, 0.f, -2.5f};
    float radius = 0.34f;
    float height = 1.75f;
    float hp = 100.f;
    float max_hp = 100.f;
    float guard = 100.f;
    float max_guard = 100.f;
    bool alive = true;
    bool staggered = false;
    float bleed_dps = 0.f;
    float bleed_remaining_s = 0.f;

    iron::Vec3 torsoCenter() const noexcept { return {pos.x, pos.y + 1.25f, pos.z}; }
};

struct DanmakuBolt {
    int id = 0;
    iron::Vec3 pos{};
    iron::Vec3 prev_pos{};
    iron::Vec3 vel{};
    float radius = 0.055f;
    float damage = 25.f;
    bool from_player = false;
    bool active = true;
    bool sliced = false;
    bool caught = false;
    bool deflected_by_spin = false;
    bool counted_weaved = false;
    int lane_id = 0;
};

struct SimStats {
    int bolts_sliced = 0;
    int bolts_caught = 0;
    int bolts_thrown_back = 0;
    int bolts_spin_deflected = 0;
    int bolts_weaved_past = 0;

    int melee_cuts = 0;
    int melee_thrusts = 0;
    int polearm_sweeps = 0;
    float polearm_sweep_hp_damage = 0.f;    // MUST stay 0.0f (Mode 2 guard-only)
    float polearm_sweep_guard_damage = 0.f;
    float polearm_spin_melee_hp = 0.f;      // MUST stay 0.0f (Mode 3 projectile-only)

    int pistol_shots = 0;
    int pistol_reloads = 0;
    int rifle_shots = 0;
    int rifle_lever_cycles = 0;
    int rifle_pierce_hits = 0;

    int holster_swaps = 0;
    int enemies_killed = 0;
    int player_hits_taken = 0;
    int rejected_unbraced_attacks = 0;

    std::array<int, kRosterCount> weapon_uses{};

    int distinctWeaponsUsed() const noexcept {
        int n = 0;
        for (int c : weapon_uses) {
            if (c > 0) ++n;
        }
        return n;
    }
};

// ---------------------------------------------------------------------------
// 5. SuperhotTacticalSim — Stillness & Glass Core Simulation
// ---------------------------------------------------------------------------

struct SuperhotTacticalSim {
    PlayspaceLocomotion locomotion{};
    SixDoFRig rig{};
    TimeDilationState time_state{};
    vesper::vr::PolearmSpin polearm_spin{};

    std::array<PistolCylinderState, 6> pistols{};
    std::array<RifleMechanismState, 6> rifles{};

    std::vector<EnemyUnit> enemies{};
    std::vector<DanmakuBolt> bolts{};

    std::array<std::optional<int>, 2> caught_bolt_id{};
    std::array<bool, 2> cut_consumed{};
    std::array<bool, 2> thrust_consumed{};

    hands::Pose pending_stage_delta{};
    bool has_pending_stage_delta = false;

    float player_hp = 100.f;
    int next_enemy_id = 1;
    int next_bolt_id = 1;
    SimStats stats{};

    SuperhotTacticalSim() {
        for (uint8_t i = 0; i < 6; ++i) {
            pistols[i].init(static_cast<uint8_t>(12 + i), Ammo::Plain);
            rifles[i].init(static_cast<uint8_t>(18 + i), Ammo::Plain);
        }
    }

    bool configurePlayspace(const PhysicalRoom& room,
                            dungeon::Playspace stage,
                            std::optional<iron::Vec3> start_head = std::nullopt,
                            float clearance = 0.12f) {
        return locomotion.configure(room, stage, start_head, clearance);
    }

    // Moves the STAGE origin and queues frameChange() for SixDoFRig subtraction.
    hands::Pose moveStagePose(const hands::Pose& next_stage_pose) noexcept {
        pending_stage_delta = locomotion.setStagePose(next_stage_pose);
        has_pending_stage_delta = true;
        return pending_stage_delta;
    }

    hands::Pose returnStageToAnchor() noexcept {
        pending_stage_delta = locomotion.returnToStageAnchor();
        has_pending_stage_delta = true;
        return pending_stage_delta;
    }

    int spawnEnemy(iron::Vec3 world_pos, float hp = 100.f, float guard = 100.f) {
        EnemyUnit e{};
        e.id = next_enemy_id++;
        e.pos = world_pos;
        e.hp = hp;
        e.max_hp = hp;
        e.guard = guard;
        e.max_guard = guard;
        e.alive = true;
        enemies.push_back(e);
        return e.id;
    }

    int spawnEnemyBolt(iron::Vec3 pos, iron::Vec3 vel, float damage = 25.f,
                       int lane_id = 0, float radius = 0.055f) {
        DanmakuBolt b{};
        b.id = next_bolt_id++;
        b.pos = pos;
        b.prev_pos = pos;
        b.vel = vel;
        b.damage = damage;
        b.lane_id = lane_id;
        b.radius = radius;
        b.from_player = false;
        b.active = true;
        bolts.push_back(b);
        return b.id;
    }

    EnemyUnit* findEnemy(int id) noexcept {
        for (auto& e : enemies) {
            if (e.id == id) return &e;
        }
        return nullptr;
    }

    DanmakuBolt* findBolt(int id) noexcept {
        for (auto& b : bolts) {
            if (b.id == id) return &b;
        }
        return nullptr;
    }

    PistolCylinderState* pistolState(int weapon_index) noexcept {
        if (weapon_index < 12 || weapon_index > 17) return nullptr;
        return &pistols[static_cast<size_t>(weapon_index - 12)];
    }

    RifleMechanismState* rifleState(int weapon_index) noexcept {
        if (weapon_index < 18 || weapon_index > 23) return nullptr;
        return &rifles[static_cast<size_t>(weapon_index - 18)];
    }

    float heldWeaponMass() const noexcept {
        float max_mass = 0.f;
        for (size_t s = 0; s < 2; ++s) {
            const int w = rig.hand[s].equipped_weapon;
            if (w >= 0 && w < static_cast<int>(kRosterCount)) {
                max_mass = std::max(max_mass, kRoster24[static_cast<size_t>(w)].mass_kg);
            }
        }
        return max_mass;
    }

    // Physical holster draw/stow advances world time proportionally to weapon mass.
    bool performHolsterSwap(hands::Side side, float max_dist_m = 0.24f) noexcept {
        const int before = rig.hand[static_cast<size_t>(side)].equipped_weapon;
        if (!rig.tryHolsterSwap(side, max_dist_m)) return false;
        const int after = rig.hand[static_cast<size_t>(side)].equipped_weapon;
        const int moved = (after >= 0) ? after : before;
        const float mass = (moved >= 0 && moved < static_cast<int>(kRosterCount))
                               ? kRoster24[static_cast<size_t>(moved)].mass_kg
                               : 0.8f;
        time_state.injectActionBurst(0.42f, mass);
        ++stats.holster_swaps;
        return true;
    }

    // Pistol cylinder controls (round-preserving open/load/close with time cost).
    bool openPistolCylinder(hands::Side side) noexcept {
        const int w = rig.hand[static_cast<size_t>(side)].equipped_weapon;
        auto* p = pistolState(w);
        if (!p || !p->openCylinder()) return false;
        time_state.injectActionBurst(0.32f, kRoster24[static_cast<size_t>(w)].mass_kg);
        return true;
    }

    bool loadPistolRound(hands::Side side, Ammo round) noexcept {
        const int w = rig.hand[static_cast<size_t>(side)].equipped_weapon;
        auto* p = pistolState(w);
        if (!p || !p->loadRound(round)) return false;
        ++stats.pistol_reloads;
        time_state.injectActionBurst(0.45f, kRoster24[static_cast<size_t>(w)].mass_kg);
        return true;
    }

    bool closePistolCylinder(hands::Side side) noexcept {
        const int w = rig.hand[static_cast<size_t>(side)].equipped_weapon;
        auto* p = pistolState(w);
        if (!p || !p->closeCylinder()) return false;
        time_state.injectActionBurst(0.30f, kRoster24[static_cast<size_t>(w)].mass_kg);
        return true;
    }

    // Rifle side-port loading (single cartridge at a time up to capacity).
    bool loadRifleSidePort(Ammo round) {
        const int w = rig.primary().equipped_weapon;
        auto* r = rifleState(w);
        if (!r || !r->sidePortLoad(round)) return false;
        time_state.injectActionBurst(0.40f, kRoster24[static_cast<size_t>(w)].mass_kg);
        return true;
    }

    void applyDamageToEnemy(EnemyUnit& e, float hp_dmg, float guard_dmg,
                            bool stagger = false, float bleed_dps = 0.f) noexcept {
        if (!e.alive) return;
        if (guard_dmg > 0.f) {
            e.guard = std::max(0.f, e.guard - guard_dmg);
            if (e.guard <= 0.f) e.staggered = true;
        }
        if (stagger) e.staggered = true;
        if (hp_dmg > 0.f) {
            e.hp = std::max(0.f, e.hp - hp_dmg);
            if (e.hp <= 0.f) {
                e.alive = false;
                ++stats.enemies_killed;
            }
        }
        if (bleed_dps > 0.f && e.alive) {
            e.bleed_dps = std::max(e.bleed_dps, bleed_dps);
            e.bleed_remaining_s = std::max(e.bleed_remaining_s, 3.0f);
        }
    }

    // Advances one frame using real 6DoF STAGE poses.
    // Zero artificial movement; time_scale is continuously driven by 6DoF motion.
    float step(float real_dt,
               const hands::Pose& stage_head,
               const hands::Pose& stage_left, float left_trigger, float left_squeeze,
               const hands::Pose& stage_right, float right_trigger, float right_squeeze) {
        if (real_dt <= 0.f) return 0.f;

        // 1. Real PlayspaceLocomotion update (clamps head inside clearWalkingRoom).
        locomotion.update(real_dt, stage_head.p);
        const iron::Vec3 head_clamp_shift = locomotion.head_stage_pos - stage_head.p;

        hands::Pose clamped_head = stage_head;
        clamped_head.p = locomotion.head_stage_pos;
        hands::Pose shifted_left = stage_left;
        shifted_left.p = stage_left.p + head_clamp_shift;
        hands::Pose shifted_right = stage_right;
        shifted_right.p = stage_right.p + head_clamp_shift;

        const hands::Pose world_head = locomotion.mapToWorld(clamped_head);
        const hands::Pose world_left = locomotion.mapToWorld(shifted_left);
        const hands::Pose world_right = locomotion.mapToWorld(shifted_right);

        // 2. SixDoFRig update with exact frameChange() subtraction (0 false spikes).
        const hands::Pose stage_delta = has_pending_stage_delta ? pending_stage_delta : hands::Pose{};
        has_pending_stage_delta = false;
        pending_stage_delta = {};

        rig.update(real_dt, world_head,
                   world_left, left_trigger, left_squeeze,
                   world_right, right_trigger, right_squeeze,
                   stage_delta);

        // 3. Continuous 6DoF motion-driven time dilation.
        const float world_dt = time_state.step(real_dt, rig.combinedMotionSpeed(), heldWeaponMass());

        // 4. Process 6DoF weapon mechanics (all 4 Vesper classes + empty-hand catch).
        processPolearmAndMelee(real_dt);
        processEmptyHandCatch();
        processPistols();
        processRifles(real_dt);

        // 5. Advance world simulation by world_dt (slow-mo bolts, bleed, collisions).
        stepWorld(world_dt);

        return world_dt;
    }

private:
    void processPolearmAndMelee(float real_dt) {
        const int prim_w = rig.primary().equipped_weapon;
        const bool prim_is_polearm =
            (prim_w >= 0 && prim_w < static_cast<int>(kRosterCount) &&
             kRoster24[static_cast<size_t>(prim_w)].weapon_class == WeaponClass::Polearm);

        // --- Polearm (Strictly 2-Handed, 3-Mode Separation) ---
        if (prim_is_polearm) {
            const auto& spec = kRoster24[static_cast<size_t>(prim_w)];
            if (!rig.two_handed_braced) {
                polearm_spin = {};
                if (rig.primary().cut_qualified || rig.primary().thrust_qualified) {
                    ++stats.rejected_unbraced_attacks;
                }
            } else {
                const bool sweep_pulse = polearm_spin.step(
                    real_dt, rig.primary().pose.p, rig.support().pose.p,
                    rig.head, rig.headYaw(), spec.length_m);

                // Mode 2: Around-body / overhead sweep -> STRICTLY 0 HP, massive guard shatter.
                if (sweep_pulse) {
                    ++stats.polearm_sweeps;
                    ++stats.weapon_uses[spec.index];
                    float guard_mult = 1.65f;
                    if (spec.per_weapon_trait == WeaponTrait::HookedScythe ||
                        spec.per_weapon_trait == WeaponTrait::CrookSnare) {
                        guard_mult = 2.05f;
                    }
                    const float guard_hit = spec.guard_pressure * guard_mult;
                    const float sweep_reach = spec.length_m + 0.45f;
                    for (auto& e : enemies) {
                        if (!e.alive) continue;
                        if (iron::length(e.torsoCenter() - rig.head.p) <= sweep_reach + e.radius) {
                            applyDamageToEnemy(e, 0.f, guard_hit, true);
                            stats.polearm_sweep_hp_damage += 0.f;
                            stats.polearm_sweep_guard_damage += guard_hit;
                        }
                    }
                    time_state.injectActionBurst(0.55f, spec.mass_kg);
                }

                // Mode 3: Front PolearmSpin shield -> projectile-only deflection (handled in stepWorld too).
                if (polearm_spin.shield) {
                    ++stats.weapon_uses[spec.index];
                    // Never deals melee HP damage while in front spin shield mode.
                }

                // Mode 1: Fluid cut or axial thrust (only when NOT winding/shielding).
                if (!polearm_spin.winding && !polearm_spin.shield) {
                    const size_t p_side = static_cast<size_t>(rig.primary_hand);
                    const auto& ph = rig.primary();
                    if (!ph.cut_qualified) cut_consumed[p_side] = false;
                    if (!ph.thrust_qualified) thrust_consumed[p_side] = false;

                    const iron::Vec3 shaft_dir = iron::unit(rig.shaft_vector, ph.forwardAxis());
                    const iron::Vec3 tip = ph.pose.p + shaft_dir * spec.length_m;

                    if (ph.cut_qualified && !cut_consumed[p_side]) {
                        cut_consumed[p_side] = true;
                        ++stats.melee_cuts;
                        ++stats.weapon_uses[spec.index];
                        const float dmg = spec.base_damage *
                            (spec.per_weapon_trait == WeaponTrait::ShearCleaver ? 1.25f : 1.0f);
                        for (auto& e : enemies) {
                            if (!e.alive) continue;
                            if (pointToSegmentDist(e.torsoCenter(), ph.pose.p, tip) <= e.radius + 0.16f) {
                                applyDamageToEnemy(e, dmg, spec.guard_pressure);
                            }
                        }
                        time_state.injectActionBurst(0.45f, spec.mass_kg);
                    } else if (ph.thrust_qualified && !thrust_consumed[p_side]) {
                        thrust_consumed[p_side] = true;
                        ++stats.melee_thrusts;
                        ++stats.weapon_uses[spec.index];
                        const float dmg = spec.base_damage *
                            (spec.per_weapon_trait == WeaponTrait::ArmorChisel ? 1.30f : 1.10f);
                        const float guard_dmg = spec.guard_pressure *
                            (spec.per_weapon_trait == WeaponTrait::ArmorChisel ? 1.40f : 1.0f);
                        for (auto& e : enemies) {
                            if (!e.alive) continue;
                            if (pointToSegmentDist(e.torsoCenter(), ph.pose.p, tip) <= e.radius + 0.16f) {
                                applyDamageToEnemy(e, dmg, guard_dmg);
                            }
                        }
                        time_state.injectActionBurst(0.40f, spec.mass_kg);
                    }
                }
            }
        } else {
            polearm_spin = {};
        }

        // --- Swords (1-Handed Precision Cuts, Thrusts, and Mid-Air Bolt Slicing) ---
        for (size_t s = 0; s < 2; ++s) {
            const auto& h = rig.hand[s];
            const int w = h.equipped_weapon;
            if (w < 0 || w >= static_cast<int>(kRosterCount)) continue;
            const auto& spec = kRoster24[static_cast<size_t>(w)];
            if (spec.weapon_class != WeaponClass::Sword) continue;

            if (!h.cut_qualified) cut_consumed[s] = false;
            if (!h.thrust_qualified) thrust_consumed[s] = false;

            const float extra_reach = (spec.per_weapon_trait == WeaponTrait::CenserTaper) ? 0.08f : 0.f;
            const iron::Vec3 blade_a = h.pose.p;
            const iron::Vec3 blade_b = h.pose.p + h.forwardAxis() * (spec.length_m + extra_reach);

            // Mid-air slow-mo bolt slice: blade sweeping through an incoming enemy bolt.
            if (h.speed_mps >= 0.35f) {
                const float slice_pad = 0.08f + std::max(0.f, spec.parry_window_s - 0.10f) * 0.65f;
                for (auto& b : bolts) {
                    if (!b.active || b.from_player || b.caught) continue;
                    if (pointToSegmentDist(b.pos, blade_a, blade_b) <= b.radius + slice_pad) {
                        b.sliced = true;
                        b.active = false;
                        ++stats.bolts_sliced;
                        ++stats.weapon_uses[spec.index];
                        // Light blades slice bolts with minimal world time advance.
                        const float burst =
                            (spec.per_weapon_trait == WeaponTrait::QuickParryDagger) ? 0.16f : 0.24f;
                        time_state.injectActionBurst(burst, spec.mass_kg);
                    }
                }
            }

            // Deliberate 6DoF Cut
            if (h.cut_qualified && !cut_consumed[s]) {
                cut_consumed[s] = true;
                ++stats.melee_cuts;
                ++stats.weapon_uses[spec.index];
                float dmg = spec.base_damage;
                float gdmg = spec.guard_pressure;
                float bleed = 0.f;
                if (spec.per_weapon_trait == WeaponTrait::BelliedCut) dmg *= 1.15f;
                if (spec.per_weapon_trait == WeaponTrait::CrescentHook) gdmg *= 1.40f;
                if (spec.per_weapon_trait == WeaponTrait::SerratedBleed) bleed = 12.f;

                for (auto& e : enemies) {
                    if (!e.alive) continue;
                    if (pointToSegmentDist(e.torsoCenter(), blade_a, blade_b) <= e.radius + 0.14f) {
                        applyDamageToEnemy(e, dmg, gdmg, false, bleed);
                    }
                }
                const float cut_burst =
                    (spec.per_weapon_trait == WeaponTrait::QuickParryDagger) ? 0.24f : 0.36f;
                time_state.injectActionBurst(cut_burst, spec.mass_kg);
            } else if (h.thrust_qualified && !thrust_consumed[s]) {
                thrust_consumed[s] = true;
                ++stats.melee_thrusts;
                ++stats.weapon_uses[spec.index];
                float dmg = spec.base_damage * 1.15f;
                if (spec.per_weapon_trait == WeaponTrait::NeedleThrust) dmg *= 1.30f;
                for (auto& e : enemies) {
                    if (!e.alive) continue;
                    if (pointToSegmentDist(e.torsoCenter(), blade_a, blade_b) <= e.radius + 0.14f) {
                        applyDamageToEnemy(e, dmg, spec.guard_pressure);
                    }
                }
                time_state.injectActionBurst(0.32f, spec.mass_kg);
            }
        }
    }

    void processEmptyHandCatch() {
        for (size_t s = 0; s < 2; ++s) {
            const auto& h = rig.hand[s];
            if (h.equipped_weapon >= 0) {
                caught_bolt_id[s].reset();
                continue;
            }
            if (caught_bolt_id[s]) {
                auto* b = findBolt(*caught_bolt_id[s]);
                if (!b || !b->active) {
                    caught_bolt_id[s].reset();
                    continue;
                }
                if (h.gripReleasedEdge() || !h.grip_held) {
                    // Throw the caught bolt back at enemies!
                    b->caught = false;
                    b->from_player = true;
                    const iron::Vec3 throw_dir =
                        (h.speed_mps >= 0.40f) ? iron::unit(h.linear_vel, h.forwardAxis())
                                               : h.forwardAxis();
                    b->vel = throw_dir * 14.0f;
                    b->damage = 45.f;
                    caught_bolt_id[s].reset();
                    ++stats.bolts_thrown_back;
                    time_state.injectActionBurst(0.35f, 0.2f);
                } else {
                    b->pos = h.pose.p;
                    b->prev_pos = h.pose.p;
                }
            } else if (h.grip_held) {
                for (auto& b : bolts) {
                    if (!b.active || b.from_player || b.caught) continue;
                    if (iron::length(b.pos - h.pose.p) <= b.radius + 0.18f) {
                        b.caught = true;
                        b.vel = {};
                        b.pos = h.pose.p;
                        b.prev_pos = h.pose.p;
                        caught_bolt_id[s] = b.id;
                        ++stats.bolts_caught;
                        time_state.injectActionBurst(0.26f, 0.2f);
                        break;
                    }
                }
            }
        }
    }

    void processPistols() {
        for (size_t s = 0; s < 2; ++s) {
            const auto& h = rig.hand[s];
            const int w = h.equipped_weapon;
            if (w < 12 || w > 17) continue;
            if (!h.triggerPressedEdge()) continue;

            auto* p = pistolState(w);
            if (!p) continue;
            const auto fired = p->fireChamber();
            if (!fired) continue;

            const auto& spec = kRoster24[static_cast<size_t>(w)];
            ++stats.pistol_shots;
            ++stats.weapon_uses[spec.index];

            const float shot_burst =
                (spec.per_weapon_trait == WeaponTrait::TwelveFanFire) ? 0.28f : 0.38f;
            time_state.injectActionBurst(shot_burst, spec.mass_kg);

            const iron::Vec3 dir = h.forwardAxis();
            const iron::Vec3 muzzle = h.pose.p + dir * spec.length_m;
            const float cone_bonus =
                (spec.per_weapon_trait == WeaponTrait::SootScatter) ? 0.16f : 0.04f;

            // Find closest enemy along shot ray
            EnemyUnit* best = nullptr;
            float best_t = std::numeric_limits<float>::max();
            for (auto& e : enemies) {
                if (!e.alive) continue;
                if (const auto t = rayToSphereHitT(muzzle, dir, e.torsoCenter(), e.radius + cone_bonus)) {
                    if (*t < best_t) {
                        best_t = *t;
                        best = &e;
                    }
                }
            }
            if (best) {
                float dmg = spec.base_damage * ammoDamageScale(*fired);
                float gdmg = spec.guard_pressure * ammoGuardScale(*fired);
                bool stagger = false;
                if (spec.per_weapon_trait == WeaponTrait::QuadMagnum) stagger = true;
                if (spec.per_weapon_trait == WeaponTrait::CompassSight) dmg *= 1.25f;
                applyDamageToEnemy(*best, dmg, gdmg, stagger);
            }
        }
    }

    void processRifles(float real_dt) {
        const int w = rig.primary().equipped_weapon;
        if (w < 18 || w > 23) return;
        auto* r = rifleState(w);
        if (!r) return;
        const auto& spec = kRoster24[static_cast<size_t>(w)];
        const auto& ph = rig.primary();

        if (ph.triggerReleasedEdge()) {
            r->onTriggerReleased();
        }

        // Manual lever cycle via RifleLeverGesture while trigger held and chamber empty.
        if (ph.trigger_held && !r->chamber.has_value()) {
            if (r->cycleLever(ph.pose, rig.head.p, real_dt, true, rig.bracePair(), ph.pose.q)) {
                ++stats.rifle_lever_cycles;
                const float cycle_burst =
                    (spec.per_weapon_trait == WeaponTrait::FrostLodestone) ? 0.34f : 0.46f;
                time_state.injectActionBurst(cycle_burst, spec.mass_kg);
            }
        }

        if (ph.triggerPressedEdge()) {
            if (!rig.two_handed_braced) {
                ++stats.rejected_unbraced_attacks;
                return;
            }
            const auto fired = r->fire(true);
            if (!fired) return;

            ++stats.rifle_shots;
            ++stats.weapon_uses[spec.index];
            const float fire_burst =
                (spec.per_weapon_trait == WeaponTrait::CompactCarbine) ? 0.42f : 0.56f;
            time_state.injectActionBurst(fire_burst, spec.mass_kg);

            // Aim along the braced two-handed barrel axis (primary -> support).
            const iron::Vec3 dir = iron::unit(rig.shaft_vector, ph.forwardAxis());
            const iron::Vec3 muzzle = ph.pose.p + dir * spec.length_m;

            int max_pierce = 1 + ammoPierceBonus(*fired);
            switch (spec.per_weapon_trait) {
                case WeaponTrait::OraclePierce:      max_pierce += 3; break;
                case WeaponTrait::HeavyBlunderLance: max_pierce += 2; break;
                case WeaponTrait::TriuneHarpoon:     max_pierce += 2; break;
                case WeaponTrait::CrankVolley:       max_pierce += 1; break;
                case WeaponTrait::FrostLodestone:    max_pierce += 1; break;
                default: break;
            }

            // Collect all enemies along the slow-mo shot line sorted by distance.
            std::vector<std::pair<float, EnemyUnit*>> hits;
            for (auto& e : enemies) {
                if (!e.alive) continue;
                if (const auto t = rayToSphereHitT(muzzle, dir, e.torsoCenter(), e.radius + 0.06f)) {
                    hits.emplace_back(*t, &e);
                }
            }
            std::sort(hits.begin(), hits.end(),
                      [](const auto& a, const auto& b) { return a.first < b.first; });

            int applied = 0;
            for (auto& [dist, enemy] : hits) {
                (void)dist;
                if (applied >= max_pierce) break;
                float dmg = spec.base_damage * ammoDamageScale(*fired);
                float gdmg = spec.guard_pressure * ammoGuardScale(*fired);
                bool stagger = (spec.per_weapon_trait == WeaponTrait::HeavyBlunderLance ||
                                spec.per_weapon_trait == WeaponTrait::CrankVolley);
                if (spec.per_weapon_trait == WeaponTrait::TriuneHarpoon) dmg *= 1.20f;
                applyDamageToEnemy(*enemy, dmg, gdmg, stagger);
                ++applied;
                if (applied > 1) ++stats.rifle_pierce_hits;
            }
        }
    }

    void stepWorld(float world_dt) {
        if (world_dt <= 0.f) return;

        // 1. Update enemy bleed DoT.
        for (auto& e : enemies) {
            if (!e.alive || e.bleed_remaining_s <= 0.f) continue;
            const float dt = std::min(world_dt, e.bleed_remaining_s);
            e.bleed_remaining_s -= dt;
            applyDamageToEnemy(e, e.bleed_dps * dt, 0.f);
        }

        // 2. Advance slow-motion danmaku bolts.
        const iron::Vec3 player_head = locomotion.headWorldPos();
        const float player_top_y = player_head.y + 0.10f;
        const float player_radius = 0.15f;

        const int prim_w = rig.primary().equipped_weapon;
        const float twin_blade_bonus =
            (prim_w >= 0 && prim_w < static_cast<int>(kRosterCount) &&
             kRoster24[static_cast<size_t>(prim_w)].per_weapon_trait == WeaponTrait::TwinBladeSpin)
                ? 0.14f
                : 0.f;

        for (auto& b : bolts) {
            if (!b.active || b.caught) continue;
            b.prev_pos = b.pos;
            b.pos = b.pos + b.vel * world_dt;

            // Polearm Mode 3: Front PolearmSpin projectile-only deflection.
            if (!b.from_player && polearm_spin.shield) {
                if (polearm_spin.intercept(b.prev_pos, b.pos, b.radius + twin_blade_bonus)) {
                    b.from_player = true;
                    b.deflected_by_spin = true;
                    b.vel = b.vel * -1.15f;
                    ++stats.bolts_spin_deflected;
                    continue;
                }
            }

            if (b.from_player) {
                for (auto& e : enemies) {
                    if (!e.alive) continue;
                    if (pointToSegmentDist(e.torsoCenter(), b.prev_pos, b.pos) <= e.radius + b.radius) {
                        applyDamageToEnemy(e, b.damage, b.damage * 0.5f, true);
                        b.active = false;
                        break;
                    }
                }
            } else {
                // Enemy bolt vs player physical body cylinder (head-height aware for ducking).
                const float mid_y = 0.5f * (b.prev_pos.y + b.pos.y);
                const bool within_height = (mid_y >= 0.05f && mid_y <= player_top_y + b.radius);
                if (within_height) {
                    const iron::Vec3 a_xz{b.prev_pos.x, 0.f, b.prev_pos.z};
                    const iron::Vec3 b_xz{b.pos.x, 0.f, b.pos.z};
                    const iron::Vec3 p_xz{player_head.x, 0.f, player_head.z};
                    if (pointToSegmentDist(p_xz, a_xz, b_xz) <= player_radius + b.radius) {
                        player_hp = std::max(0.f, player_hp - b.damage);
                        ++stats.player_hits_taken;
                        b.active = false;
                        continue;
                    }
                }
                // Count bolts that safely pass behind the player's physical weave/duck.
                if (!b.counted_weaved && b.vel.z > 0.f && b.pos.z > player_head.z + 0.28f) {
                    b.counted_weaved = true;
                    ++stats.bolts_weaved_past;
                }
                if (iron::length(b.pos - player_head) > 20.f) {
                    b.active = false;
                }
            }
        }
    }
};

} // namespace vesper::vr::combat_iter::superhot
