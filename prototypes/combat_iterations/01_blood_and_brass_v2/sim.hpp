#pragma once
// Iteration 01 — Blood & Brass v2 (6DoF Room-Scale Ultrakill x 24-Weapon Arsenal)
//
// Strictly enforces all three hard design points:
//   1. True 6DoF physical VR controls via SixDoFRig (cuts, thrusts, parries,
//      off-hand Votive Coin toss, pistol cylinder flick/catch, 2-handed
//      PolearmSpin 3-mode separation, braced RifleLeverGesture, hip/shoulder
//      holster quick-swaps).
//   2. Real playspace locomotion via PlayspaceLocomotion (clearWalkingRoom) with
//      ZERO artificial WASD or button-dash. Physical walking/lunging drives
//      Blood-is-Fuel <= 2.4 m spacing; timed physical sidestep/duck grants
//      evasion i-frames (+EVADE); stage frameChange() yields 0 false swings.
//   3. Full 24-weapon CC0 Infirmary Relic roster (kRoster24) with per-weapon
//      Freshness (24 independent slots), real cylinder/magazine capacities
//      (4/5/6/8/10/12 pistols; 4/5/6 rifles), weapon lengths, and 24 distinct
//      WeaponTrait perks.

#include "../roster_24.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace vesper::vr::iter01 {

using namespace vesper::vr::combat_iter;

// ---------------------------------------------------------------------------
// Constants
// ---------------------------------------------------------------------------
inline constexpr double kBloodHealRangeM         = 2.40;
inline constexpr double kMaxPlayerHp             = 100.0;
inline constexpr double kHardDamageRatio         = 0.40;
inline constexpr double kMinPlayableHpCap        = 25.0;
inline constexpr double kHardDamageGraceS        = 0.85;
inline constexpr double kBaseHardDamageDecayRate = 6.0;
inline constexpr double kStyleHitPenalty         = 350.0;

inline constexpr double kEvadeIFramesS           = 0.22;
inline constexpr double kEvadeCooldownS          = 0.45;

inline constexpr double kHitstopParryS           = 0.070;
inline constexpr double kHitstopProjBoostS       = 0.055;
inline constexpr double kHitstopGuardShatterS    = 0.060;
inline constexpr double kHitstopRailcoinS        = 0.075;

inline constexpr double kProjBoostWindowS        = 0.28;
inline constexpr int    kMaxVotiveCoins          = 4;
inline constexpr double kCoinGravityMPS2         = 9.81;
inline constexpr double kRifleLeverSnapWindowS   = 0.85;
inline constexpr double kRifleOverchargeMult     = 1.15;

// ---------------------------------------------------------------------------
// Double-precision Vec3 helpers (aligned with iron::Vec3)
// ---------------------------------------------------------------------------
struct Vec3d {
    double x = 0.0, y = 0.0, z = 0.0;
};

inline Vec3d operator+(Vec3d a, Vec3d b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3d operator-(Vec3d a, Vec3d b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3d operator*(Vec3d a, double s) { return {a.x * s, a.y * s, a.z * s}; }
inline double dot(Vec3d a, Vec3d b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline double length(Vec3d a) { return std::sqrt(dot(a, a)); }
inline double lengthXZ(Vec3d a) { return std::hypot(a.x, a.z); }
inline Vec3d normalize(Vec3d a) {
    const double l = length(a);
    return l > 1e-9 ? a * (1.0 / l) : Vec3d{0.0, 0.0, -1.0};
}
inline iron::Vec3 toIron(Vec3d v) {
    return {static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z)};
}
inline Vec3d fromIron(iron::Vec3 v) {
    return {static_cast<double>(v.x), static_cast<double>(v.y), static_cast<double>(v.z)};
}

inline double pointRayDistance(Vec3d point, Vec3d origin, Vec3d unit_dir, double* out_t = nullptr) {
    const Vec3d rel = point - origin;
    const double t = std::max(0.0, dot(rel, unit_dir));
    if (out_t) *out_t = t;
    return length(rel - unit_dir * t);
}

// ---------------------------------------------------------------------------
// Style & Per-Weapon Freshness
// ---------------------------------------------------------------------------
enum class StyleRank : size_t {
    D = 0,
    C = 1,
    B = 2,
    A = 3,
    S = 4,
    SS = 5,
    SSS = 6,
    ULTRAKILL = 7,
};

enum class FreshnessTier {
    Fresh, // 1.50x
    Used,  // 1.00x
    Stale, // 0.50x
    Dull,  // 0.00x
};

inline const char* styleRankName(StyleRank r) noexcept {
    static constexpr std::array<const char*, 8> kNames = {
        "D", "C", "B", "A", "S", "SS", "SSS", "ULTRAKILL"
    };
    return kNames[static_cast<size_t>(r)];
}

inline StyleRank rankFromStylePoints(double pts) noexcept {
    if (pts >= 3000.0) return StyleRank::ULTRAKILL;
    if (pts >= 2200.0) return StyleRank::SSS;
    if (pts >= 1550.0) return StyleRank::SS;
    if (pts >= 1050.0) return StyleRank::S;
    if (pts >= 650.0)  return StyleRank::A;
    if (pts >= 350.0)  return StyleRank::B;
    if (pts >= 150.0)  return StyleRank::C;
    return StyleRank::D;
}

inline double hardDamageDecayMultiplier(StyleRank r) noexcept {
    static constexpr std::array<double, 8> kMults = {
        1.0, 1.3, 1.6, 2.0, 2.5, 3.2, 4.0, 1000.0
    };
    return kMults[static_cast<size_t>(r)];
}

inline double freshnessMultiplier(FreshnessTier t) noexcept {
    switch (t) {
        case FreshnessTier::Fresh: return 1.50;
        case FreshnessTier::Used:  return 1.00;
        case FreshnessTier::Stale: return 0.50;
        case FreshnessTier::Dull:  return 0.00;
    }
    return 0.0;
}

inline FreshnessTier freshnessTierFromValue(double v) noexcept {
    if (v >= 0.75) return FreshnessTier::Fresh;
    if (v >= 0.50) return FreshnessTier::Used;
    if (v >= 0.25) return FreshnessTier::Stale;
    return FreshnessTier::Dull;
}

// ---------------------------------------------------------------------------
// Combat Entities & Results
// ---------------------------------------------------------------------------
struct StyleEvent {
    std::string tag;
    double base_points = 0.0;
    double awarded_points = 0.0;
    int weapon_index = -1;
};

struct Enemy {
    int id = 0;
    std::string archetype;
    Vec3d pos{};
    Vec3d weak_point_offset{0.0, 1.35, 0.0};
    double hp = 180.0;
    double max_hp = 180.0;
    double guard = 100.0;
    double max_guard = 100.0;
    bool staggered = false;
    double stagger_timer_s = 0.0;
    double stagger_damage_mult = 1.0;
    bool melee_tell_active = false;
    double melee_tell_remaining_s = 0.0;
    double melee_tell_damage = 22.0;
    bool bile_coated = false;
    bool cinder_burning = false;
    double radius_m = 0.45;

    bool alive() const noexcept { return hp > 0.0; }
    Vec3d weakPointWorld() const noexcept { return pos + weak_point_offset; }
};

struct EnemyBolt {
    int id = 0;
    int owner_enemy_id = -1;
    bool active = true;
    bool marked_catchable = true;
    Vec3d pos{};
    Vec3d prev_pos{};
    Vec3d vel{};
    double radius_m = 0.14;
    double damage = 20.0;
};

struct PlayerProjectile {
    int id = 0;
    int weapon_index = -1;
    bool active = true;
    bool boostable = true;
    bool boosted = false;
    vesper::Ammo ammo = vesper::Ammo::Plain;
    Vec3d pos{};
    Vec3d vel{};
    double age_s = 0.0;
    double base_damage = 24.0;
    double splash_radius_m = 0.0;
};

struct VotiveCoin {
    int id = 0;
    bool active = true;
    Vec3d pos{};
    Vec3d vel{};
    double age_s = 0.0;
    double radius_m = 0.16;
};

struct ActionResult {
    bool accepted = false;
    int weapon_index = -1;
    double hp_damage_dealt = 0.0;
    double guard_damage_dealt = 0.0;
    double blood_healed = 0.0;
    double style_awarded = 0.0;
    int targets_hit = 0;
    int coins_chained = 0;
    bool parry_triggered = false;
    bool projectile_boosted = false;
    bool guard_shattered = false;
    bool spin_deflected = false;
    bool bile_detonated = false;
    bool railcoin_triggered = false;
    bool malicious_burst = false;
    bool lever_snap = false;
    bool riposte_fired = false;
    bool trait_procced = false;
    std::string bonus_tag;
};

// ---------------------------------------------------------------------------
// Per-Weapon Runtime State (supporting all 6 Pistols, 6 Polearms, 6 Rifles)
// ---------------------------------------------------------------------------
struct PistolRuntime {
    int capacity = 6;
    std::vector<std::optional<vesper::Ammo>> chambers{};
    int index = 0;
    bool head_ahead = false;
    bool cylinder_open = false;
    bool riposte_charged = false;
    int riposte_target_enemy_id = -1;

    void init(int cap, vesper::Ammo fill = vesper::Ammo::Plain) {
        capacity = std::max(1, cap);
        chambers.assign(static_cast<size_t>(capacity), fill);
        index = 0;
        head_ahead = false;
        cylinder_open = false;
        riposte_charged = false;
        riposte_target_enemy_id = -1;
    }

    int loadedCount() const noexcept {
        int n = 0;
        for (const auto& c : chambers) if (c.has_value()) ++n;
        return n;
    }

    int headChamberSlot() const noexcept {
        return vesper::vr::pistol::headSlot(index, head_ahead, capacity);
    }

    int nextLoadChamberSlot() const noexcept {
        return vesper::vr::pistol::loadSlot(index, head_ahead, loadedCount(), capacity);
    }

    float chamberAngleRad(int slot) const noexcept {
        return vesper::vr::pistol::slotAngle(static_cast<float>(index), slot, capacity);
    }

    iron::Vec3 chamberRearOffset(int slot, float radius_m = 0.022f) const noexcept {
        return vesper::vr::pistol::rearOffset(static_cast<float>(index), slot, capacity, radius_m);
    }
};

struct PolearmRuntime {
    bool spin_charged = false;
    vesper::vr::PolearmSpin spin{};
};

struct RifleRuntime {
    int capacity = 6;
    std::optional<vesper::Ammo> chamber{};
    std::vector<vesper::Ammo> magazine{};
    bool needs_trigger_release = false;
    double post_shot_window_s = 0.0;
    double overcharge_mult = 1.0;
    vesper::vr::RifleLeverGesture lever_gesture{};

    void init(int cap) {
        capacity = std::max(1, cap);
        chamber.reset();
        magazine.clear();
        needs_trigger_release = false;
        post_shot_window_s = 0.0;
        overcharge_mult = 1.0;
        lever_gesture = {};
    }

    std::string ammoGlyphs() const {
        static constexpr std::array<char, 5> kGlyph = {'P', 'H', 'C', 'B', 'A'};
        std::string out;
        if (chamber.has_value()) out.push_back(kGlyph[static_cast<size_t>(*chamber)]);
        for (vesper::Ammo a : magazine) out.push_back(kGlyph[static_cast<size_t>(a)]);
        return out;
    }
};

// ---------------------------------------------------------------------------
// BloodAndBrassV2Sim
// ---------------------------------------------------------------------------
class BloodAndBrassV2Sim {
public:
    BloodAndBrassV2Sim() { reset(); }

    void reset() {
        rig_ = {};
        locomotion_ = {};
        pending_frame_change_ = {};
        prev_dodge_active_ = false;
        prev_crouched_ = false;

        enemies_.clear();
        enemy_bolts_.clear();
        player_projectiles_.clear();
        coins_.clear();
        style_log_.clear();

        player_hp_ = kMaxPlayerHp;
        hard_damage_ = 0.0;
        hard_damage_grace_s_ = 0.0;
        evade_iframes_s_ = 0.0;
        evade_cooldown_s_ = 0.0;
        evades_landed_ = 0;

        style_points_ = 0.0;
        freshness_.fill(1.0);
        weapon_uses_.fill(0);
        last_weapon_used_ = -1;
        arsenal_switch_primed_ = false;

        hitstop_s_ = 0.0;
        real_time_s_ = 0.0;
        world_time_s_ = 0.0;
        next_entity_id_ = 1;

        polearm_ = {};
        for (size_t i = 0; i < 6; ++i) {
            const auto& pspec = kRoster24[12 + i];
            pistols_[i].init(pspec.capacity, vesper::Ammo::Plain);
            const auto& rspec = kRoster24[18 + i];
            rifles_[i].init(rspec.capacity);
        }
    }

    // -----------------------------------------------------------------------
    // Real Room-Scale Playspace Locomotion (ZERO artificial WASD / button-dash)
    // -----------------------------------------------------------------------
    bool configurePlayspace(const PhysicalRoom& room,
                            dungeon::Playspace stage,
                            std::optional<iron::Vec3> start_head = std::nullopt,
                            float clearance = 0.12f) {
        return locomotion_.configure(room, stage, start_head, clearance);
    }

    void setNeutralAnchor(iron::Vec3 head_stage_pos, float facing_yaw = 0.f) {
        locomotion_.setNeutralAnchor(head_stage_pos, facing_yaw);
        prev_dodge_active_ = locomotion_.dodge_lean_active;
        prev_crouched_ = locomotion_.crouched;
    }

    // Stage transition (e.g. room-to-room): records exact frameChange() so the
    // next stepTracking() subtracts it from previous hand poses (0 false swings).
    hands::Pose moveStagePose(const hands::Pose& next_stage_pose) {
        pending_frame_change_ = locomotion_.setStagePose(next_stage_pose);
        return pending_frame_change_;
    }

    hands::Pose returnToStageAnchor() {
        pending_frame_change_ = locomotion_.returnToStageAnchor();
        return pending_frame_change_;
    }

    // Steps physical 6DoF head & hand tracking inside STAGE.
    void stepTracking(float dt,
                      const hands::Pose& head_stage,
                      const hands::Pose& left_stage, float left_trigger, float left_squeeze,
                      const hands::Pose& right_stage, float right_trigger, float right_squeeze) {
        locomotion_.update(dt, head_stage.p);

        // Trigger physical evasion i-frames on fresh timed lateral sidestep or duck.
        const bool new_dodge = locomotion_.dodge_lean_active && !prev_dodge_active_;
        const bool new_crouch = locomotion_.crouched && !prev_crouched_;
        if ((new_dodge || new_crouch) && evade_cooldown_s_ <= 0.0) {
            evade_iframes_s_ = kEvadeIFramesS;
            evade_cooldown_s_ = kEvadeCooldownS;
        }
        prev_dodge_active_ = locomotion_.dodge_lean_active;
        prev_crouched_ = locomotion_.crouched;

        // Map clamped head + hands into world space via stage_pose.
        hands::Pose clamped_head_stage = head_stage;
        clamped_head_stage.p = locomotion_.head_stage_pos;
        const hands::Pose head_world = locomotion_.mapToWorld(clamped_head_stage);
        const hands::Pose left_world = locomotion_.mapToWorld(left_stage);
        const hands::Pose right_world = locomotion_.mapToWorld(right_stage);

        rig_.update(dt, head_world,
                    left_world, left_trigger, left_squeeze,
                    right_world, right_trigger, right_squeeze,
                    pending_frame_change_);
        pending_frame_change_ = {};

        // Release rifle trigger gate and reset lever gesture when primary trigger is released.
        const int pw = rig_.primary().equipped_weapon;
        if (isRifleIndex(pw)) {
            auto& rt = rifleFor(pw);
            if (!rig_.primary().trigger_held) {
                rt.needs_trigger_release = false;
                rt.lever_gesture = {};
            }
        }
    }

    // -----------------------------------------------------------------------
    // Holsters & Equipment
    // -----------------------------------------------------------------------
    void equipWeapon(hands::Side side, int weapon_index) {
        rig_.equipWeapon(side, weapon_index);
    }

    void setHolsterWeapon(HolsterSlot slot, int weapon_index) {
        rig_.setHolsterWeapon(slot, weapon_index);
    }

    // Physical hip/shoulder holster quick-swap based on hand proximity.
    bool tryHolsterSwap(hands::Side side, float max_dist_m = 0.26f) {
        const int before = rig_.hand[static_cast<size_t>(side)].equipped_weapon;
        if (!rig_.tryHolsterSwap(side, max_dist_m)) return false;
        const int after = rig_.hand[static_cast<size_t>(side)].equipped_weapon;
        if (after != before && after >= 0) {
            // Reset polearm spin if unequipping a polearm.
            if (isPolearmIndex(before) && !isPolearmIndex(after)) {
                polearm_.spin = {};
            }
        }
        return true;
    }

    // -----------------------------------------------------------------------
    // World Setup & Incoming Damage (with Physical Evasion I-Frames)
    // -----------------------------------------------------------------------
    int addEnemy(Enemy e) {
        if (e.id <= 0) e.id = next_entity_id_++;
        enemies_.push_back(std::move(e));
        return enemies_.back().id;
    }

    int spawnEnemyBolt(int owner_enemy_id, Vec3d pos, Vec3d vel,
                       bool marked_catchable = true, double damage = 20.0, double radius_m = 0.14) {
        EnemyBolt b;
        b.id = next_entity_id_++;
        b.owner_enemy_id = owner_enemy_id;
        b.active = true;
        b.marked_catchable = marked_catchable;
        b.pos = pos;
        b.prev_pos = pos;
        b.vel = vel;
        b.damage = damage;
        b.radius_m = radius_m;
        enemy_bolts_.push_back(b);
        return b.id;
    }

    // Resolves an incoming enemy attack. Physical evasion i-frames (timed
    // sidestep or crouch inside PlayspaceLocomotion) negate all damage and
    // award +EVADE style + prime +ARSENAL SWITCH.
    bool applyIncomingEnemyAttack(double damage) {
        if (damage <= 0.0) return false;
        if (evade_iframes_s_ > 0.0) {
            evades_landed_ += 1;
            arsenal_switch_primed_ = true;
            const int src_w = rig_.primary().equipped_weapon >= 0 ? rig_.primary().equipped_weapon : 0;
            style_points_ += 150.0;
            style_log_.push_back({"+EVADE", 150.0, 150.0, src_w});
            return false;
        }
        player_hp_ = std::max(0.0, player_hp_ - damage);
        const double max_hard = kMaxPlayerHp - kMinPlayableHpCap;
        hard_damage_ = std::min(max_hard, hard_damage_ + damage * kHardDamageRatio);
        hard_damage_grace_s_ = kHardDamageGraceS;
        style_points_ = std::max(0.0, style_points_ - kStyleHitPenalty);
        return true;
    }

    // -----------------------------------------------------------------------
    // 1. ONE-HANDED SWORDS (kRoster24[0..5]) — 6DoF Cut, Thrust, Parry, Boost
    // -----------------------------------------------------------------------
    ActionResult resolveSwordCut(hands::Side side, int target_enemy_id = -1) {
        ActionResult res;
        auto& hand = rig_.hand[static_cast<size_t>(side)];
        if (!isSwordIndex(hand.equipped_weapon)) return res;
        if (!hand.cut_qualified) return res;

        const int widx = hand.equipped_weapon;
        const auto& spec = kRoster24[static_cast<size_t>(widx)];
        res.accepted = true;
        res.weapon_index = widx;
        weapon_uses_[static_cast<size_t>(widx)] += 1;

        const double reach_bonus = (spec.per_weapon_trait == WeaponTrait::CenserTaper) ? 0.18 : 0.0;
        const Vec3d contact = fromIron(hand.pose.p + hand.forwardAxis() * (spec.length_m * 0.75f));

        // 1) Sword x Pistol +PROJECTILE BOOST (fresh pistol round within 0.28 s).
        const double boost_rad = (spec.per_weapon_trait == WeaponTrait::BelliedCut) ? 0.70 : 0.55;
        for (auto& proj : player_projectiles_) {
            if (!proj.active || !proj.boostable || proj.boosted) continue;
            if (proj.age_s > kProjBoostWindowS) continue;
            if (length(proj.pos - contact) <= boost_rad) {
                proj.boosted = true;
                proj.boostable = false;
                proj.base_damage *= 2.2;
                proj.vel = proj.vel * 1.85;
                proj.splash_radius_m = 1.8;
                res.projectile_boosted = true;
                res.trait_procced = (spec.per_weapon_trait == WeaponTrait::BelliedCut);
                res.bonus_tag = "+PROJECTILE BOOST";
                triggerHitstop(kHitstopProjBoostS);
                res.style_awarded += awardStyle(widx, "+PROJECTILE BOOST", 250.0);

                const Vec3d dir = normalize(proj.vel);
                if (Enemy* primary = findRayTarget(proj.pos, dir, 14.0)) {
                    res.hp_damage_dealt += applyEnemyDamage(*primary, proj.base_damage, 25.0, widx, res);
                    res.targets_hit += 1;
                    applyAoESplash(primary->pos, proj.splash_radius_m, proj.base_damage * 0.45,
                                   primary->id, widx, res);
                    proj.active = false;
                }
                hand.resetGestures();
                return res;
            }
        }

        // 2) +PARRY against incoming marked enemy bolt near blade arc.
        const double bolt_parry_rad = 0.55 + static_cast<double>(spec.parry_window_s) * 2.0;
        for (auto& bolt : enemy_bolts_) {
            if (!bolt.active || !bolt.marked_catchable) continue;
            if (length(bolt.pos - contact) <= bolt_parry_rad) {
                bolt.active = false;
                const double parry_style_mult = (spec.per_weapon_trait == WeaponTrait::QuickParryDagger) ? 1.25 : 1.0;
                const double counter_dmg_mult = (spec.per_weapon_trait == WeaponTrait::CenserTaper) ? 1.20 : 1.0;
                if (parry_style_mult > 1.0 || counter_dmg_mult > 1.0) res.trait_procced = true;
                applyParryRewards(widx, parry_style_mult, res);
                if (Enemy* caster = findEnemyById(bolt.owner_enemy_id); caster && caster->alive()) {
                    res.hp_damage_dealt += applyEnemyDamage(*caster, 45.0 * counter_dmg_mult, 45.0, widx, res);
                    caster->staggered = true;
                    caster->stagger_timer_s = std::max(caster->stagger_timer_s, 2.5);
                    caster->stagger_damage_mult = std::max(caster->stagger_damage_mult, 1.5);
                    res.targets_hit += 1;
                }
                hand.resetGestures();
                return res;
            }
        }

        // 3) +PARRY against active enemy melee tell within weapon's parry_window_s.
        const double max_reach = static_cast<double>(spec.length_m) + 1.85 + reach_bonus +
                                 (locomotion_.forward_lunge_active ? 0.35 : 0.0);
        Enemy* target = (target_enemy_id >= 0) ? findEnemyById(target_enemy_id)
                                               : findNearestLivingEnemy(contact, max_reach);
        if (target && target->alive() && target->melee_tell_active &&
            (target->melee_tell_remaining_s <= 0.0 ||
             target->melee_tell_remaining_s <= static_cast<double>(spec.parry_window_s))) {
            target->melee_tell_active = false;
            const double parry_style_mult = (spec.per_weapon_trait == WeaponTrait::QuickParryDagger) ? 1.25 : 1.0;
            const double counter_dmg_mult = (spec.per_weapon_trait == WeaponTrait::CenserTaper) ? 1.20 : 1.0;
            if (parry_style_mult > 1.0 || counter_dmg_mult > 1.0 ||
                spec.per_weapon_trait == WeaponTrait::NeedleThrust) {
                res.trait_procced = true;
            }
            applyParryRewards(widx, parry_style_mult, res);
            target->staggered = true;
            target->stagger_timer_s = std::max(target->stagger_timer_s, 2.5);
            target->stagger_damage_mult = std::max(target->stagger_damage_mult, 1.5);
            res.hp_damage_dealt += applyEnemyDamage(*target, 32.0 * counter_dmg_mult, 35.0, widx, res);
            res.targets_hit += 1;
            hand.resetGestures();
            return res;
        }

        // 4) Ordinary deliberate 6DoF cut with up to +50% scale on long fluid arcs.
        if (target && target->alive() && lengthXZ(target->pos - playerWorldPos()) <= max_reach) {
            const double min_t = std::max(0.10, static_cast<double>(spec.min_cut_travel_m));
            const double t = std::clamp((static_cast<double>(hand.cut_travel_m) - min_t) / (0.65 - min_t), 0.0, 1.0);
            const double arc_scale = 1.0 + 0.50 * t;

            double dmg = static_cast<double>(spec.base_damage) * arc_scale;
            double guard_dmg = static_cast<double>(spec.guard_pressure) * arc_scale;

            if (spec.per_weapon_trait == WeaponTrait::BelliedCut) {
                dmg *= 1.15;
                res.trait_procced = true;
            } else if (spec.per_weapon_trait == WeaponTrait::CrescentHook) {
                guard_dmg *= 1.45;
                res.trait_procced = true;
            } else if (spec.per_weapon_trait == WeaponTrait::SerratedBleed) {
                res.trait_procced = true; // +35% ichor heal applied in applyEnemyDamage
            } else if (spec.per_weapon_trait == WeaponTrait::CenserTaper) {
                res.trait_procced = true;
            }

            res.hp_damage_dealt += applyEnemyDamage(*target, dmg, guard_dmg, widx, res);
            res.targets_hit = 1;
            res.bonus_tag = "+CUT";
            res.style_awarded += awardStyle(widx, "+CUT", 85.0 * arc_scale);
        }
        hand.resetGestures();
        return res;
    }

    ActionResult resolveSwordThrust(hands::Side side, int target_enemy_id = -1) {
        ActionResult res;
        auto& hand = rig_.hand[static_cast<size_t>(side)];
        if (!isSwordIndex(hand.equipped_weapon)) return res;
        if (!hand.thrust_qualified) return res;

        const int widx = hand.equipped_weapon;
        const auto& spec = kRoster24[static_cast<size_t>(widx)];
        res.accepted = true;
        res.weapon_index = widx;
        weapon_uses_[static_cast<size_t>(widx)] += 1;

        const double max_reach = static_cast<double>(spec.length_m) + 1.95 +
                                 (locomotion_.forward_lunge_active ? 0.35 : 0.0);
        const Vec3d contact = fromIron(hand.pose.p + hand.forwardAxis() * spec.length_m);
        Enemy* target = (target_enemy_id >= 0) ? findEnemyById(target_enemy_id)
                                               : findNearestLivingEnemy(contact, max_reach);
        if (target && target->alive() && lengthXZ(target->pos - playerWorldPos()) <= max_reach) {
            double dmg = static_cast<double>(spec.base_damage) * 1.12;
            if (spec.per_weapon_trait == WeaponTrait::NeedleThrust) {
                dmg *= 1.35;
                res.trait_procced = true;
            }
            res.hp_damage_dealt += applyEnemyDamage(*target, dmg, static_cast<double>(spec.guard_pressure), widx, res);
            res.targets_hit = 1;
            res.bonus_tag = "+THRUST";
            res.style_awarded += awardStyle(widx, "+THRUST", 100.0);
        }
        return res;
    }

    // -----------------------------------------------------------------------
    // 2. ONE-HANDED PISTOLS (kRoster24[12..17]) — Cylinder Flick, Coin, Catch
    // -----------------------------------------------------------------------
    // Physical sideways wrist flick opens or closes the cylinder while preserving
    // all loaded rounds across capacities 4, 5, 6, 8, 10, 12.
    bool tryPistolCylinderFlick(hands::Side side) {
        const auto& hand = rig_.hand[static_cast<size_t>(side)];
        if (!isPistolIndex(hand.equipped_weapon)) return false;
        const float roll_speed = iron::length(hand.angular_vel);
        const bool fast_flick = (hand.speed_mps >= 0.85f) || (roll_speed >= 3.2f);
        if (!fast_flick) return false;
        auto& rt = pistolFor(hand.equipped_weapon);
        rt.cylinder_open = !rt.cylinder_open;
        return true;
    }

    void emptyPistolCylinder(int weapon_index) {
        if (!isPistolIndex(weapon_index)) return;
        auto& rt = pistolFor(weapon_index);
        for (auto& c : rt.chambers) c.reset();
    }

    bool loadPistolRound(int weapon_index, vesper::Ammo ammo) {
        if (!isPistolIndex(weapon_index)) return false;
        auto& rt = pistolFor(weapon_index);
        if (!rt.cylinder_open) return false;
        if (rt.loadedCount() >= rt.capacity) return false;

        const int preferred = rt.nextLoadChamberSlot();
        if (!rt.chambers[static_cast<size_t>(preferred)].has_value()) {
            rt.chambers[static_cast<size_t>(preferred)] = ammo;
            return true;
        }
        const int head = rt.headChamberSlot();
        for (int i = 0; i < rt.capacity; ++i) {
            const int slot = (head + i) % rt.capacity;
            if (!rt.chambers[static_cast<size_t>(slot)].has_value()) {
                rt.chambers[static_cast<size_t>(slot)] = ammo;
                return true;
            }
        }
        return false;
    }

    // Physical off-hand flick tosses a Votive Coin along the hand's 6DoF velocity.
    int tryTossVotiveCoinFromHand(hands::Side off_hand) {
        if (activeCoinCount() >= kMaxVotiveCoins) return -1;
        const auto& hand = rig_.hand[static_cast<size_t>(off_hand)];
        if (hand.linear_vel.y < 0.70f && hand.speed_mps < 1.05f) return -1;

        VotiveCoin coin;
        coin.id = next_entity_id_++;
        coin.active = true;
        coin.pos = fromIron(hand.pose.p);
        coin.vel = fromIron(hand.linear_vel) + Vec3d{0.0, 1.4, 0.0};
        coin.age_s = 0.0;
        coins_.push_back(coin);
        return coin.id;
    }

    // Physical pistol interception disk catches a marked enemy bolt -> chambers
    // +1 round up to capacity & grants a free Ivory Riposte.
    bool tryPistolInterceptBolt(hands::Side side, int bolt_id = -1) {
        const auto& hand = rig_.hand[static_cast<size_t>(side)];
        if (!isPistolIndex(hand.equipped_weapon)) return false;
        const auto& spec = kRoster24[static_cast<size_t>(hand.equipped_weapon)];
        auto& rt = pistolFor(hand.equipped_weapon);

        const double catch_rad = (spec.per_weapon_trait == WeaponTrait::BalancedSix) ? 0.56 : 0.38;
        const Vec3d disk_center = fromIron(hand.pose.p + hand.forwardAxis() * 0.12f);

        for (auto& bolt : enemy_bolts_) {
            if (!bolt.active || !bolt.marked_catchable) continue;
            if (bolt_id >= 0 && bolt.id != bolt_id) continue;
            if (length(bolt.pos - disk_center) > catch_rad + bolt.radius_m) continue;

            bolt.active = false;
            if (rt.loadedCount() < rt.capacity) {
                const int slot = rt.nextLoadChamberSlot();
                if (!rt.chambers[static_cast<size_t>(slot)].has_value()) {
                    rt.chambers[static_cast<size_t>(slot)] = vesper::Ammo::Plain;
                } else {
                    const int head = rt.headChamberSlot();
                    for (int i = 0; i < rt.capacity; ++i) {
                        const int s = (head + i) % rt.capacity;
                        if (!rt.chambers[static_cast<size_t>(s)].has_value()) {
                            rt.chambers[static_cast<size_t>(s)] = vesper::Ammo::Plain;
                            break;
                        }
                    }
                }
            }
            rt.riposte_charged = true;
            rt.riposte_target_enemy_id = bolt.owner_enemy_id;
            arsenal_switch_primed_ = true;
            return true;
        }
        return false;
    }

    // Fires equipped pistol along hand's 6DoF forwardAxis (or optional aim override).
    ActionResult firePistol(hands::Side side,
                            bool spawn_boostable_only = false,
                            std::optional<Vec3d> aim_override_dir = std::nullopt) {
        ActionResult res;
        const auto& hand = rig_.hand[static_cast<size_t>(side)];
        if (!isPistolIndex(hand.equipped_weapon)) return res;
        const int widx = hand.equipped_weapon;
        const auto& spec = kRoster24[static_cast<size_t>(widx)];
        auto& rt = pistolFor(widx);
        if (rt.cylinder_open) return res;

        const Vec3d origin = fromIron(hand.pose.p + hand.forwardAxis() * spec.length_m);
        const Vec3d dir = aim_override_dir ? normalize(*aim_override_dir)
                                           : normalize(fromIron(hand.forwardAxis()));
        res.weapon_index = widx;

        // 1) Free Ivory Riposte path (preserves chamber, clears Hard Damage, full HP).
        if (rt.riposte_charged) {
            res.accepted = true;
            res.riposte_fired = true;
            weapon_uses_[static_cast<size_t>(widx)] += 1;
            rt.riposte_charged = false;
            const int target_id = rt.riposte_target_enemy_id;
            rt.riposte_target_enemy_id = -1;

            hard_damage_ = 0.0;
            hard_damage_grace_s_ = 0.0;
            player_hp_ = kMaxPlayerHp;
            triggerHitstop(kHitstopParryS);

            Enemy* target = (target_id >= 0) ? findEnemyById(target_id)
                                             : findRayTarget(origin, dir, 18.0);
            if (!target || !target->alive()) target = findNearestLivingEnemy(origin, 18.0);
            if (target && target->alive()) {
                res.hp_damage_dealt += applyEnemyDamage(*target, static_cast<double>(spec.base_damage) * 2.0,
                                                        35.0, widx, res);
                res.targets_hit = 1;
            }
            res.bonus_tag = "+COUNTER RICOSHOT";
            res.style_awarded += awardStyle(widx, "+COUNTER RICOSHOT", 280.0);
            return res;
        }

        // 2) Standard chamber fire via vesper::vr::pistol::headSlot.
        const int slot = rt.headChamberSlot();
        if (!rt.chambers[static_cast<size_t>(slot)].has_value()) return res;
        const vesper::Ammo ammo = *rt.chambers[static_cast<size_t>(slot)];
        rt.chambers[static_cast<size_t>(slot)].reset();
        rt.index = (rt.index + 1) % rt.capacity;
        res.accepted = true;
        weapon_uses_[static_cast<size_t>(widx)] += 1;

        double base_dmg = pistolAmmoDamage(spec, ammo);
        double guard_dmg = static_cast<double>(spec.guard_pressure) *
                           (ammo == vesper::Ammo::Heavy ? 1.5 : 1.0);
        if (spec.per_weapon_trait == WeaponTrait::QuadMagnum) {
            base_dmg *= 1.25;
            guard_dmg *= 1.50;
            res.trait_procced = true;
        }

        // 3) Check Votive Coin hit -> +RICOSHOT chaining across all airborne coins.
        const double coin_assist = (spec.per_weapon_trait == WeaponTrait::SootScatter) ? 0.12 : 0.0;
        if (findRayCoin(origin, dir, coin_assist) != nullptr) {
            int chained = 0;
            Vec3d last_coin_pos = origin;
            for (auto& c : coins_) {
                if (c.active) {
                    c.active = false;
                    last_coin_pos = c.pos;
                    ++chained;
                }
            }
            res.coins_chained = chained;
            const double chain_mult = (chained == 1) ? 2.0 : (chained == 2) ? 3.0 : 4.0;
            double dmg = base_dmg * chain_mult;
            if (spec.per_weapon_trait == WeaponTrait::CompassSight) {
                dmg *= 1.30;
                res.trait_procced = true;
            }
            if (spec.per_weapon_trait == WeaponTrait::SootScatter) {
                res.trait_procced = true;
            }
            if (Enemy* target = findNearestLivingEnemy(last_coin_pos, 25.0); target && target->alive()) {
                res.hp_damage_dealt += applyEnemyDamage(*target, dmg, guard_dmg * chain_mult, widx, res);
                res.targets_hit = 1;
                applyAmmoEffects(*target, ammo, widx, res);
            }
            res.bonus_tag = "+RICOSHOT";
            res.style_awarded += awardStyle(widx, "+RICOSHOT", 200.0 * chained);
            return res;
        }

        // 4) Spawn fresh boostable player projectile (can be cut by Sword within 0.28 s).
        PlayerProjectile proj;
        proj.id = next_entity_id_++;
        proj.weapon_index = widx;
        proj.active = true;
        proj.boostable = true;
        proj.boosted = false;
        proj.ammo = ammo;
        proj.pos = origin + dir * 0.20;
        proj.vel = dir * 16.0;
        proj.age_s = 0.0;
        proj.base_damage = base_dmg;
        player_projectiles_.push_back(proj);

        if (spawn_boostable_only) return res;

        // Immediate target resolution along aim ray.
        if (Enemy* target = findRayTarget(origin, dir, 18.0)) {
            player_projectiles_.back().active = false;
            if (spec.per_weapon_trait == WeaponTrait::CompassSight) {
                base_dmg *= 1.30;
                res.trait_procced = true;
            }
            res.hp_damage_dealt += applyEnemyDamage(*target, base_dmg, guard_dmg, widx, res);
            res.targets_hit = 1;
            applyAmmoEffects(*target, ammo, widx, res);
            if (!res.bile_detonated) {
                double style_base = 80.0;
                if (spec.per_weapon_trait == WeaponTrait::TenRoundDrum) {
                    style_base *= 1.10;
                    res.trait_procced = true;
                } else if (spec.per_weapon_trait == WeaponTrait::TwelveFanFire) {
                    res.trait_procced = true; // reduced freshness decay in awardStyle
                }
                res.bonus_tag = "+SHOT";
                res.style_awarded += awardStyle(widx, "+SHOT", style_base);
            }
        }
        return res;
    }

    // -----------------------------------------------------------------------
    // 3. TWO-HANDED POLEARMS (kRoster24[6..11]) — Strict 2-Grip & 3-Mode Rules
    // -----------------------------------------------------------------------
    // Mode 1: Long fluid stroke -> HP damage (+ spin-charge shockwave & heal).
    ActionResult resolvePolearmFluidCut(int target_enemy_id = -1) {
        ActionResult res;
        const int widx = rig_.primary().equipped_weapon;
        if (!isPolearmIndex(widx)) return res;
        if (!rig_.two_handed_braced) return res;
        if (polearm_.spin.shield) return res; // Mode 3 cannot deal HP damage.

        const bool qualified = rig_.primary().cut_qualified || rig_.support().cut_qualified;
        if (!qualified) return res;

        const auto& spec = kRoster24[static_cast<size_t>(widx)];
        res.accepted = true;
        res.weapon_index = widx;
        weapon_uses_[static_cast<size_t>(widx)] += 1;

        const double extra_reach = (spec.per_weapon_trait == WeaponTrait::LongReachPike) ? 0.25 : 0.0;
        const double max_reach = static_cast<double>(spec.length_m) + 1.85 + extra_reach +
                                 (locomotion_.forward_lunge_active ? 0.35 : 0.0);
        const Vec3d tip = fromIron(rig_.support().pose.p +
                                   iron::unit(rig_.shaft_vector, {0, 0, -1}) * (spec.length_m * 0.5f));
        Enemy* target = (target_enemy_id >= 0) ? findEnemyById(target_enemy_id)
                                               : findNearestLivingEnemy(tip, max_reach);
        if (target && target->alive() && lengthXZ(target->pos - playerWorldPos()) <= max_reach) {
            const float travel = std::max(rig_.primary().cut_travel_m, rig_.support().cut_travel_m);
            const double t = std::clamp((static_cast<double>(travel) - spec.min_cut_travel_m) / 0.68, 0.0, 1.0);
            const double scale = 1.0 + 0.50 * t;

            double dmg = static_cast<double>(spec.base_damage) * scale;
            if (spec.per_weapon_trait == WeaponTrait::ShearCleaver) {
                dmg *= 1.15;
                res.trait_procced = true;
            } else if (spec.per_weapon_trait == WeaponTrait::ArmorChisel &&
                       (target->staggered || target->guard > 0.0)) {
                dmg *= 1.30;
                res.trait_procced = true;
            } else if (spec.per_weapon_trait == WeaponTrait::LongReachPike) {
                res.trait_procced = true;
            }

            res.hp_damage_dealt += applyEnemyDamage(*target, dmg, static_cast<double>(spec.guard_pressure) * 0.5, widx, res);
            res.targets_hit = 1;

            if (polearm_.spin_charged) {
                polearm_.spin_charged = false;
                const double shock_mult = (spec.per_weapon_trait == WeaponTrait::TwinBladeSpin) ? 1.20 : 1.0;
                if (shock_mult > 1.0) res.trait_procced = true;
                res.hp_damage_dealt += applyEnemyDamage(*target, 22.0 * shock_mult, 12.0, widx, res);
                applyAoESplash(target->pos, 2.2, 18.0 * shock_mult, target->id, widx, res);
                if (lengthXZ(target->pos - playerWorldPos()) <= kBloodHealRangeM) {
                    res.blood_healed += healPlayerFromBlood(12.0);
                }
                res.bonus_tag = "+SPIN SHOCKWAVE";
                res.style_awarded += awardStyle(widx, "+SPIN SHOCKWAVE", 190.0);
            } else {
                res.bonus_tag = "+POLEARM CUT";
                res.style_awarded += awardStyle(widx, "+POLEARM CUT", 110.0 * scale);
            }
        }
        rig_.primary().resetGestures();
        rig_.support().resetGestures();
        return res;
    }

    // Mode 2 & Mode 3 driven strictly by native vesper::vr::PolearmSpin:
    // - Mode 3 (spin.shield): intercepts projectiles ONLY (0.0 HP / 0.0 guard dmg).
    // - Mode 2 (sweep_pulsed): depletes enemy guard ONLY (0.0 HP dmg) -> +GUARD SHATTER.
    ActionResult stepPolearmSpin(float dt) {
        ActionResult res;
        const int widx = rig_.primary().equipped_weapon;
        if (!isPolearmIndex(widx) || !rig_.two_handed_braced) {
            polearm_.spin = {};
            return res;
        }
        const auto& spec = kRoster24[static_cast<size_t>(widx)];
        res.accepted = true;
        res.weapon_index = widx;

        const float effective_reach = spec.length_m +
                                      (spec.per_weapon_trait == WeaponTrait::TwinBladeSpin ? 0.25f : 0.0f);
        const bool sweep_pulsed = polearm_.spin.step(
            dt, rig_.primary().pose.p, rig_.support().pose.p,
            rig_.head, rig_.headYaw(), effective_reach);

        if (polearm_.spin.shield) {
            // Mode 3: Front pinwheel shield intercepts incoming enemy bolts ONLY.
            for (auto& bolt : enemy_bolts_) {
                if (!bolt.active) continue;
                const auto hit = polearm_.spin.intercept(
                    toIron(bolt.prev_pos), toIron(bolt.pos), static_cast<float>(bolt.radius_m));
                if (hit.has_value()) {
                    bolt.active = false;
                    polearm_.spin_charged = true;
                    weapon_uses_[static_cast<size_t>(widx)] += 1;
                    res.spin_deflected = true;
                    res.trait_procced = (spec.per_weapon_trait == WeaponTrait::TwinBladeSpin);
                    res.bonus_tag = "+SPIN DEFLECT";
                    res.style_awarded += awardStyle(widx, "+SPIN DEFLECT", 180.0);
                }
            }
            // Strictly 0.0 HP and 0.0 guard damage in Mode 3.
            res.hp_damage_dealt = 0.0;
            res.guard_damage_dealt = 0.0;
            return res;
        }

        if (sweep_pulsed) {
            // Mode 2: Broad around-body/overhead sweep -> GUARD ONLY (0.0 HP damage).
            weapon_uses_[static_cast<size_t>(widx)] += 1;
            const Vec3d center = fromIron(polearm_.spin.center);
            const double sweep_rad = static_cast<double>(spec.length_m) + 1.90;
            double guard_strip = static_cast<double>(spec.guard_pressure) * 1.65;
            double stagger_dur = 3.5;

            if (spec.per_weapon_trait == WeaponTrait::HookedScythe) {
                guard_strip *= 1.35;
                res.trait_procced = true;
            } else if (spec.per_weapon_trait == WeaponTrait::ShearCleaver) {
                guard_strip *= 1.30;
                res.trait_procced = true;
            } else if (spec.per_weapon_trait == WeaponTrait::CrookSnare) {
                stagger_dur += 1.5;
                res.trait_procced = true;
            }

            for (auto& e : enemies_) {
                if (!e.alive()) continue;
                if (lengthXZ(e.pos - center) > sweep_rad) continue;
                if (e.guard <= 0.0) continue;

                const double prev_g = e.guard;
                e.guard = std::max(0.0, e.guard - guard_strip);
                res.guard_damage_dealt += (prev_g - e.guard);
                res.targets_hit += 1;

                if (e.guard <= 0.0) {
                    e.staggered = true;
                    e.stagger_timer_s = stagger_dur;
                    e.stagger_damage_mult = 2.0;
                    res.guard_shattered = true;
                    res.bonus_tag = "+GUARD SHATTER";
                    triggerHitstop(kHitstopGuardShatterS);
                    res.style_awarded += awardStyle(widx, "+GUARD SHATTER", 220.0);
                }
            }
            // Explicitly guarantees 0.0 HP damage on Mode 2 sweep.
            res.hp_damage_dealt = 0.0;
            return res;
        }
        return res;
    }

    // -----------------------------------------------------------------------
    // 4. TWO-HANDED LEVER-ACTION RIFLES (kRoster24[18..23])
    //    Foregrip Brace, Side-Port Load, Native RifleLeverGesture, +RAILCOIN
    // -----------------------------------------------------------------------
    bool loadRifleSidePort(int weapon_index, vesper::Ammo ammo) {
        if (!isRifleIndex(weapon_index)) return false;
        auto& rt = rifleFor(weapon_index);
        const size_t total = rt.magazine.size() + (rt.chamber.has_value() ? 1 : 0);
        if (total >= static_cast<size_t>(rt.capacity)) return false;
        rt.magazine.push_back(ammo);
        return true;
    }

    // Samples native vesper::vr::RifleLeverGesture while foregrip braced,
    // trigger held, and chamber empty. Sets needs_trigger_release = true.
    ActionResult sampleRifleLever(float dt) {
        ActionResult res;
        const int widx = rig_.primary().equipped_weapon;
        if (!isRifleIndex(widx)) return res;
        auto& rt = rifleFor(widx);
        const auto brace = rig_.bracePair();
        const bool cycled = rt.lever_gesture.sample(
            rig_.primary().pose, rig_.head.p, dt,
            rig_.primary().trigger_held, rt.chamber.has_value(),
            brace, rig_.primary().pose.q);
        if (!cycled || rt.magazine.empty()) return res;

        const auto& spec = kRoster24[static_cast<size_t>(widx)];
        rt.chamber = rt.magazine.front();
        rt.magazine.erase(rt.magazine.begin());
        rt.needs_trigger_release = true;
        res.accepted = true;
        res.weapon_index = widx;

        if (rt.post_shot_window_s > 0.0) {
            const bool frost = (spec.per_weapon_trait == WeaponTrait::FrostLodestone);
            rt.overcharge_mult = frost ? 1.25 : kRifleOverchargeMult;
            rt.post_shot_window_s = 0.0;
            res.lever_snap = true;
            res.trait_procced = frost;
            res.bonus_tag = "+LEVER SNAP";
            res.style_awarded += awardStyle(widx, "+LEVER SNAP", 140.0);
        } else {
            rt.overcharge_mult = 1.0;
        }
        return res;
    }

    // Fires piercing Choir Lance. Strictly requires foregrip brace, chambered
    // round, and trigger released since lever cycle.
    ActionResult fireRifle(std::optional<Vec3d> aim_override_dir = std::nullopt) {
        ActionResult res;
        const int widx = rig_.primary().equipped_weapon;
        if (!isRifleIndex(widx)) return res;
        if (!rig_.two_handed_braced) return res;
        auto& rt = rifleFor(widx);
        if (!rt.chamber.has_value()) return res;
        if (rt.needs_trigger_release) return res;

        const auto& spec = kRoster24[static_cast<size_t>(widx)];
        const vesper::Ammo ammo = *rt.chamber;
        rt.chamber.reset();
        const double overcharge = rt.overcharge_mult;
        rt.overcharge_mult = 1.0;
        rt.needs_trigger_release = true;
        rt.post_shot_window_s = (spec.per_weapon_trait == WeaponTrait::FrostLodestone)
                                    ? 1.25
                                    : kRifleLeverSnapWindowS;
        res.accepted = true;
        res.weapon_index = widx;
        weapon_uses_[static_cast<size_t>(widx)] += 1;

        const Vec3d dir = aim_override_dir
                              ? normalize(*aim_override_dir)
                              : normalize(fromIron(rig_.shaft_vector));
        const Vec3d origin = fromIron(rig_.support().pose.p);

        VotiveCoin* hit_coin = findRayCoin(origin, dir, 0.0);

        std::vector<std::pair<double, Enemy*>> pierced;
        for (auto& e : enemies_) {
            if (!e.alive()) continue;
            double t = 0.0;
            const double d = pointRayDistance(e.weakPointWorld(), origin, dir, &t);
            if (t > 0.0 && t <= 32.0 && d <= e.radius_m + 0.25) {
                pierced.emplace_back(t, &e);
            }
        }
        std::sort(pierced.begin(), pierced.end(),
                  [](const auto& a, const auto& b) { return a.first < b.first; });

        double base_lance_dmg = rifleAmmoDamage(spec, ammo) * overcharge;
        double guard_dmg = static_cast<double>(spec.guard_pressure);
        if (spec.per_weapon_trait == WeaponTrait::CrankVolley) {
            base_lance_dmg *= 1.35;
            guard_dmg *= 1.40;
            res.trait_procced = true;
        } else if (spec.per_weapon_trait == WeaponTrait::HeavyBlunderLance) {
            guard_dmg *= 1.30;
            res.trait_procced = true;
        }

        if (hit_coin != nullptr) {
            hit_coin->active = false;
            res.railcoin_triggered = true;
            res.coins_chained = 1;
            triggerHitstop(kHitstopRailcoinS);

            const double oracle_rail_mult = (spec.per_weapon_trait == WeaponTrait::OraclePierce) ? 1.20 : 1.0;
            if (oracle_rail_mult > 1.0) res.trait_procced = true;

            Enemy* rail_target = !pierced.empty() ? pierced.front().second
                                                  : findNearestLivingEnemy(hit_coin->pos, 25.0);
            if (rail_target && rail_target->alive()) {
                const double pass_dmg = base_lance_dmg * 1.25 * oracle_rail_mult;
                res.hp_damage_dealt += applyEnemyDamage(*rail_target, pass_dmg, guard_dmg, widx, res);
                if (rail_target->alive()) {
                    res.hp_damage_dealt += applyEnemyDamage(*rail_target, pass_dmg, guard_dmg, widx, res);
                }
                res.targets_hit = 1;
                if (rail_target->guard <= 0.0 && !rail_target->staggered) {
                    rail_target->staggered = true;
                    rail_target->stagger_timer_s = 3.0;
                    rail_target->stagger_damage_mult = 2.0;
                }
                checkMaliciousBurst(*rail_target, ammo, widx, res);
            }
            for (size_t i = 1; i < pierced.size(); ++i) {
                Enemy* e = pierced[i].second;
                if (!e->alive()) continue;
                const double sec_mult = (spec.per_weapon_trait == WeaponTrait::OraclePierce) ? 1.25 : 1.0;
                res.hp_damage_dealt += applyEnemyDamage(*e, base_lance_dmg * sec_mult, guard_dmg * 0.6, widx, res);
                res.targets_hit += 1;
                checkMaliciousBurst(*e, ammo, widx, res);
            }
            res.bonus_tag = "+RAILCOIN";
            res.style_awarded += awardStyle(widx, "+RAILCOIN", 450.0);
            return res;
        }

        // Standard piercing Choir Lance across all lined-up enemies.
        for (size_t i = 0; i < pierced.size(); ++i) {
            Enemy* e = pierced[i].second;
            if (!e->alive()) continue;
            double dmg = base_lance_dmg;
            if (i == 0 && spec.per_weapon_trait == WeaponTrait::TriuneHarpoon) {
                dmg *= 1.30;
                res.trait_procced = true;
            } else if (i > 0 && spec.per_weapon_trait == WeaponTrait::OraclePierce) {
                dmg *= 1.25;
                res.trait_procced = true;
            }
            res.hp_damage_dealt += applyEnemyDamage(*e, dmg, guard_dmg, widx, res);
            res.targets_hit += 1;
            if (i == 0 && spec.per_weapon_trait == WeaponTrait::HeavyBlunderLance) {
                applyAoESplash(e->pos, 2.0, dmg * 0.35, e->id, widx, res);
            }
            checkMaliciousBurst(*e, ammo, widx, res);
        }
        if (res.targets_hit > 0 && !res.malicious_burst) {
            res.bonus_tag = "+LANCE";
            res.style_awarded += awardStyle(widx, "+LANCE", 120.0 * res.targets_hit);
        }
        return res;
    }

    // -----------------------------------------------------------------------
    // World Simulation Tick
    // -----------------------------------------------------------------------
    void tick(double real_dt) {
        if (!std::isfinite(real_dt) || real_dt <= 0.0) return;
        real_time_s_ += real_dt;

        double world_dt = real_dt;
        if (hitstop_s_ > 0.0) {
            if (real_dt <= hitstop_s_) {
                hitstop_s_ -= real_dt;
                world_dt = 0.0;
            } else {
                world_dt = real_dt - hitstop_s_;
                hitstop_s_ = 0.0;
            }
        }
        world_time_s_ += world_dt;

        if (evade_iframes_s_ > 0.0) evade_iframes_s_ = std::max(0.0, evade_iframes_s_ - real_dt);
        if (evade_cooldown_s_ > 0.0) evade_cooldown_s_ = std::max(0.0, evade_cooldown_s_ - real_dt);
        for (auto& rt : rifles_) {
            if (rt.post_shot_window_s > 0.0) {
                rt.post_shot_window_s = std::max(0.0, rt.post_shot_window_s - real_dt);
            }
        }

        // Style meter continuous decay.
        if (style_points_ > 0.0) {
            const size_t r = static_cast<size_t>(styleRank());
            const double decay = (18.0 + static_cast<double>(r) * 10.0) * real_dt;
            style_points_ = std::max(0.0, style_points_ - decay);
        }

        // Hard Damage decay (instant clear at ULTRAKILL; rank-scaled otherwise).
        if (styleRank() == StyleRank::ULTRAKILL) {
            hard_damage_ = 0.0;
            hard_damage_grace_s_ = 0.0;
        } else if (hard_damage_ > 0.0) {
            if (hard_damage_grace_s_ > 0.0) {
                hard_damage_grace_s_ = std::max(0.0, hard_damage_grace_s_ - real_dt);
            } else {
                const double rate = kBaseHardDamageDecayRate * hardDamageDecayMultiplier(styleRank());
                hard_damage_ = std::max(0.0, hard_damage_ - rate * real_dt);
            }
        }

        if (world_dt > 0.0) {
            for (auto& e : enemies_) {
                if (e.staggered && e.stagger_timer_s > 0.0) {
                    e.stagger_timer_s = std::max(0.0, e.stagger_timer_s - world_dt);
                    if (e.stagger_timer_s <= 0.0) {
                        e.staggered = false;
                        e.stagger_damage_mult = 1.0;
                        e.guard = e.max_guard;
                    }
                }
                if (e.melee_tell_active && e.melee_tell_remaining_s > 0.0) {
                    e.melee_tell_remaining_s = std::max(0.0, e.melee_tell_remaining_s - world_dt);
                }
            }
            for (auto& bolt : enemy_bolts_) {
                if (!bolt.active) continue;
                bolt.prev_pos = bolt.pos;
                bolt.pos = bolt.pos + bolt.vel * world_dt;
            }
            for (auto& proj : player_projectiles_) {
                if (!proj.active) continue;
                proj.age_s += world_dt;
                proj.pos = proj.pos + proj.vel * world_dt;
                if (proj.age_s > 2.5) proj.active = false;
            }
            for (auto& coin : coins_) {
                if (!coin.active) continue;
                coin.age_s += world_dt;
                coin.vel.y -= kCoinGravityMPS2 * world_dt;
                coin.pos = coin.pos + coin.vel * world_dt;
                if (coin.pos.y <= 0.0) {
                    coin.pos.y = 0.0;
                    coin.active = false;
                }
            }
        }
    }

    // -----------------------------------------------------------------------
    // Queries & Accessors
    // -----------------------------------------------------------------------
    const SixDoFRig& rig() const noexcept { return rig_; }
    SixDoFRig& rig() noexcept { return rig_; }
    const PlayspaceLocomotion& locomotion() const noexcept { return locomotion_; }

    Vec3d playerWorldPos() const noexcept {
        const iron::Vec3 h = locomotion_.headWorldPos();
        return {static_cast<double>(h.x), 0.0, static_cast<double>(h.z)};
    }

    double playerHp() const noexcept { return player_hp_; }
    double hardDamage() const noexcept { return hard_damage_; }
    double effectiveMaxHp() const noexcept { return std::max(kMinPlayableHpCap, kMaxPlayerHp - hard_damage_); }
    double evadeIFramesRemaining() const noexcept { return evade_iframes_s_; }
    int evadesLanded() const noexcept { return evades_landed_; }
    double stylePoints() const noexcept { return style_points_; }
    StyleRank styleRank() const noexcept { return rankFromStylePoints(style_points_); }
    double hitstopRemaining() const noexcept { return hitstop_s_; }
    double realTime() const noexcept { return real_time_s_; }
    double worldTime() const noexcept { return world_time_s_; }

    // Per-weapon Freshness (24 independent slots, NOT just per-class).
    double weaponFreshnessValue(size_t weapon_index) const {
        return freshness_.at(weapon_index);
    }
    FreshnessTier weaponFreshnessTier(size_t weapon_index) const {
        return freshnessTierFromValue(freshness_.at(weapon_index));
    }
    double weaponFreshnessMultiplier(size_t weapon_index) const {
        return freshnessMultiplier(weaponFreshnessTier(weapon_index));
    }
    int weaponUseCount(size_t weapon_index) const {
        return weapon_uses_.at(weapon_index);
    }
    int distinctWeaponsUsed() const noexcept {
        int n = 0;
        for (int c : weapon_uses_) if (c > 0) ++n;
        return n;
    }

    const PistolRuntime& pistolState(int weapon_index) const { return pistols_.at(static_cast<size_t>(weapon_index - 12)); }
    const RifleRuntime& rifleState(int weapon_index) const { return rifles_.at(static_cast<size_t>(weapon_index - 18)); }
    const PolearmRuntime& polearmState() const noexcept { return polearm_; }

    const std::vector<Enemy>& enemies() const noexcept { return enemies_; }
    const std::vector<EnemyBolt>& enemyBolts() const noexcept { return enemy_bolts_; }
    const std::vector<PlayerProjectile>& playerProjectiles() const noexcept { return player_projectiles_; }
    const std::vector<VotiveCoin>& coins() const noexcept { return coins_; }
    const std::vector<StyleEvent>& styleLog() const noexcept { return style_log_; }

    Enemy* findEnemyById(int id) noexcept {
        for (auto& e : enemies_) if (e.id == id) return &e;
        return nullptr;
    }

    int activeCoinCount() const noexcept {
        int n = 0;
        for (const auto& c : coins_) if (c.active) ++n;
        return n;
    }

    void setStylePointsForTest(double pts) noexcept {
        style_points_ = std::max(0.0, pts);
    }

private:
    static bool isSwordIndex(int idx) noexcept { return idx >= 0 && idx < 6; }
    static bool isPolearmIndex(int idx) noexcept { return idx >= 6 && idx < 12; }
    static bool isPistolIndex(int idx) noexcept { return idx >= 12 && idx < 18; }
    static bool isRifleIndex(int idx) noexcept { return idx >= 18 && idx < 24; }

    PistolRuntime& pistolFor(int weapon_index) { return pistols_.at(static_cast<size_t>(weapon_index - 12)); }
    RifleRuntime& rifleFor(int weapon_index) { return rifles_.at(static_cast<size_t>(weapon_index - 18)); }

    static double ammoDamageScale(vesper::Ammo a) noexcept {
        switch (a) {
            case vesper::Ammo::Plain:  return 1.00;
            case vesper::Ammo::Heavy:  return 1.25;
            case vesper::Ammo::Cinder: return 1.10;
            case vesper::Ammo::Bile:   return 0.90;
            case vesper::Ammo::Aether: return 1.18;
        }
        return 1.00;
    }

    static double pistolAmmoDamage(const WeaponSpec& spec, vesper::Ammo a) noexcept {
        return static_cast<double>(spec.base_damage) * ammoDamageScale(a);
    }

    static double rifleAmmoDamage(const WeaponSpec& spec, vesper::Ammo a) noexcept {
        return static_cast<double>(spec.base_damage) * ammoDamageScale(a);
    }

    void triggerHitstop(double duration_s) noexcept {
        hitstop_s_ = std::max(hitstop_s_, duration_s);
    }

    double healPlayerFromBlood(double amount) noexcept {
        const double cap = effectiveMaxHp();
        if (player_hp_ >= cap || amount <= 0.0) return 0.0;
        const double prev = player_hp_;
        player_hp_ = std::min(cap, player_hp_ + amount);
        return player_hp_ - prev;
    }

    double applyEnemyDamage(Enemy& e, double base_hp_dmg, double guard_dmg,
                            int weapon_index, ActionResult& res) {
        if (!e.alive()) return 0.0;
        const double mult = e.staggered ? e.stagger_damage_mult : 1.0;
        const double actual_dmg = base_hp_dmg * mult;
        e.hp = std::max(0.0, e.hp - actual_dmg);
        if (guard_dmg > 0.0 && e.guard > 0.0) {
            const double prev_g = e.guard;
            e.guard = std::max(0.0, e.guard - guard_dmg);
            res.guard_damage_dealt += (prev_g - e.guard);
        }
        // Blood-is-Fuel: close-range (<= 2.4 m in real playspace) heals HP up to effectiveMaxHp().
        if (actual_dmg > 0.0 && lengthXZ(e.pos - playerWorldPos()) <= kBloodHealRangeM) {
            double heal_mult = 1.0;
            if (weapon_index >= 0 && weapon_index < static_cast<int>(kRosterCount)) {
                const auto trait = kRoster24[static_cast<size_t>(weapon_index)].per_weapon_trait;
                if (trait == WeaponTrait::SerratedBleed) heal_mult = 1.35;
                else if (trait == WeaponTrait::SootScatter) heal_mult = 1.25;
                else if (trait == WeaponTrait::CompactCarbine) heal_mult = 1.30;
            }
            const double heal = std::min(actual_dmg * 0.55 * heal_mult, 40.0);
            res.blood_healed += healPlayerFromBlood(heal);
        }
        return actual_dmg;
    }

    void applyAoESplash(Vec3d center, double radius_m, double dmg, int exclude_id,
                        int weapon_index, ActionResult& res) {
        for (auto& e : enemies_) {
            if (!e.alive() || e.id == exclude_id) continue;
            if (lengthXZ(e.pos - center) <= radius_m) {
                res.hp_damage_dealt += applyEnemyDamage(e, dmg, dmg * 0.4, weapon_index, res);
                res.targets_hit += 1;
            }
        }
    }

    void applyAmmoEffects(Enemy& target, vesper::Ammo ammo, int weapon_index, ActionResult& res) {
        if (ammo == vesper::Ammo::Bile) {
            if (target.cinder_burning) {
                target.cinder_burning = false;
                triggerBileDetonation(target, weapon_index, res);
            } else {
                target.bile_coated = true;
            }
        } else if (ammo == vesper::Ammo::Cinder) {
            if (target.bile_coated) {
                target.bile_coated = false;
                triggerBileDetonation(target, weapon_index, res);
            } else {
                target.cinder_burning = true;
            }
        }
    }

    void triggerBileDetonation(Enemy& epicenter, int weapon_index, ActionResult& res) {
        res.bile_detonated = true;
        res.bonus_tag = "+BILE DETONATION";
        res.hp_damage_dealt += applyEnemyDamage(epicenter, 40.0, 30.0, weapon_index, res);
        applyAoESplash(epicenter.pos, 2.2, 32.0, epicenter.id, weapon_index, res);
        res.style_awarded += awardStyle(weapon_index, "+BILE DETONATION", 260.0);
    }

    void checkMaliciousBurst(Enemy& target, vesper::Ammo ammo, int weapon_index, ActionResult& res) {
        if (ammo == vesper::Ammo::Cinder || target.bile_coated) {
            target.bile_coated = false;
            res.malicious_burst = true;
            if (res.bonus_tag.empty()) res.bonus_tag = "+MALICIOUS BURST";
            res.hp_damage_dealt += applyEnemyDamage(target, 28.0, 20.0, weapon_index, res);
            applyAoESplash(target.pos, 2.4, 30.0, target.id, weapon_index, res);
            res.style_awarded += awardStyle(weapon_index, "+MALICIOUS BURST", 260.0);
        }
    }

    void applyParryRewards(int weapon_index, double style_mult, ActionResult& res) {
        res.parry_triggered = true;
        res.bonus_tag = "+PARRY";
        triggerHitstop(kHitstopParryS);
        hard_damage_ = 0.0;
        hard_damage_grace_s_ = 0.0;
        player_hp_ = kMaxPlayerHp;
        arsenal_switch_primed_ = true;
        res.style_awarded += awardStyle(weapon_index, "+PARRY", 300.0 * style_mult);
    }

    double awardStyle(int weapon_index, const std::string& tag, double base_points) {
        const size_t idx = static_cast<size_t>(std::clamp(weapon_index, 0, static_cast<int>(kRosterCount) - 1));
        double bonus = 0.0;

        // +ARSENAL SWITCH bonus when swapping to a DIFFERENT weapon (including
        // same-class swaps across the 24-weapon roster!) after a parry/catch/evade.
        if (arsenal_switch_primed_ && last_weapon_used_ >= 0 && last_weapon_used_ != weapon_index) {
            arsenal_switch_primed_ = false;
            const double sw_pts = 120.0 * weaponFreshnessMultiplier(idx);
            style_points_ += sw_pts;
            style_log_.push_back({"+ARSENAL SWITCH", 120.0, sw_pts, weapon_index});
            bonus += sw_pts;
        }

        const double mult = weaponFreshnessMultiplier(idx);
        const double awarded = base_points * mult;
        style_points_ += awarded;
        style_log_.push_back({tag, base_points, awarded, weapon_index});

        // Per-weapon Freshness decay & recovery across all 24 roster slots.
        const double decay = (kRoster24[idx].per_weapon_trait == WeaponTrait::TwelveFanFire) ? 0.14 : 0.26;
        freshness_[idx] = std::max(0.0, freshness_[idx] - decay);
        for (size_t i = 0; i < kRosterCount; ++i) {
            if (i != idx) {
                freshness_[i] = std::min(1.0, freshness_[i] + 0.35);
            }
        }
        last_weapon_used_ = weapon_index;
        return awarded + bonus;
    }

    Enemy* findNearestLivingEnemy(Vec3d pos, double max_dist) noexcept {
        Enemy* best = nullptr;
        double best_d = max_dist;
        for (auto& e : enemies_) {
            if (!e.alive()) continue;
            const double d = lengthXZ(e.pos - pos);
            if (d <= best_d) {
                best_d = d;
                best = &e;
            }
        }
        return best;
    }

    Enemy* findRayTarget(Vec3d origin, Vec3d unit_dir, double max_range) noexcept {
        Enemy* best = nullptr;
        double best_t = max_range;
        for (auto& e : enemies_) {
            if (!e.alive()) continue;
            double t = 0.0;
            const double d = pointRayDistance(e.weakPointWorld(), origin, unit_dir, &t);
            if (t > 0.0 && t < best_t && d <= e.radius_m + 0.25) {
                best_t = t;
                best = &e;
            }
        }
        return best;
    }

    VotiveCoin* findRayCoin(Vec3d origin, Vec3d unit_dir, double extra_radius) noexcept {
        VotiveCoin* best = nullptr;
        double best_t = 25.0;
        for (auto& c : coins_) {
            if (!c.active) continue;
            double t = 0.0;
            const double d = pointRayDistance(c.pos, origin, unit_dir, &t);
            if (t > 0.0 && t < best_t && d <= c.radius_m + 0.20 + extra_radius) {
                best_t = t;
                best = &c;
            }
        }
        return best;
    }

    SixDoFRig rig_{};
    PlayspaceLocomotion locomotion_{};
    hands::Pose pending_frame_change_{};
    bool prev_dodge_active_ = false;
    bool prev_crouched_ = false;

    double player_hp_ = kMaxPlayerHp;
    double hard_damage_ = 0.0;
    double hard_damage_grace_s_ = 0.0;
    double evade_iframes_s_ = 0.0;
    double evade_cooldown_s_ = 0.0;
    int evades_landed_ = 0;

    double style_points_ = 0.0;
    std::array<double, kRosterCount> freshness_{};
    std::array<int, kRosterCount> weapon_uses_{};
    int last_weapon_used_ = -1;
    bool arsenal_switch_primed_ = false;

    double hitstop_s_ = 0.0;
    double real_time_s_ = 0.0;
    double world_time_s_ = 0.0;

    std::array<PistolRuntime, 6> pistols_{};
    std::array<RifleRuntime, 6> rifles_{};
    PolearmRuntime polearm_{};

    std::vector<Enemy> enemies_{};
    std::vector<EnemyBolt> enemy_bolts_{};
    std::vector<PlayerProjectile> player_projectiles_{};
    std::vector<VotiveCoin> coins_{};
    std::vector<StyleEvent> style_log_{};
    int next_entity_id_ = 1;
};

} // namespace vesper::vr::iter01
