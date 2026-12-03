// Iteration 11 — Reliquary Colossus (Large-Boss Part-Breaking, 3-Tier True Charged
// Slashes & Weak-Point Hunt — Monster Hunter x Bloodborne Bosses).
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
#include <vector>

namespace vesper::vr::combat_iter::iter11 {

// ---------------------------------------------------------------------------
// 1. Boss Part Topology, Multi-Phase State & Attack Patterns
// ---------------------------------------------------------------------------

enum class BossPartId : uint8_t {
    CenserCrown   = 0,
    LeftGauntlet  = 1,
    RightGauntlet = 2,
    LanternHeart  = 3,
    Count         = 4,
};

inline constexpr std::string_view bossPartName(BossPartId id) noexcept {
    switch (id) {
        case BossPartId::CenserCrown:   return "CenserCrown";
        case BossPartId::LeftGauntlet:  return "LeftGauntlet";
        case BossPartId::RightGauntlet: return "RightGauntlet";
        case BossPartId::LanternHeart:  return "LanternHeart";
        case BossPartId::Count:         return "Count";
    }
    return "Unknown";
}

inline constexpr bool isOuterPlate(BossPartId id) noexcept {
    return id == BossPartId::CenserCrown ||
           id == BossPartId::LeftGauntlet ||
           id == BossPartId::RightGauntlet;
}

enum class BossPhase : uint8_t {
    Phase1_ArmoredWarden    = 1,
    Phase2_EnragedReliquary = 2,
};

enum class BossAttackKind : uint8_t {
    None            = 0,
    HorizontalSweep = 1, // High limb sweep -> duck with physical crouch <= 1.15 m
    FloorSlam       = 2, // Ground slam zone -> exit with physical sidestep >= 16 cm
    LanternVolley   = 3, // Fires catchable/deflectable lantern bolts
};

struct BossPartState {
    BossPartId id = BossPartId::CenserCrown;
    iron::Vec3 standing_pos{};
    iron::Vec3 toppled_pos{};
    float radius_m = 0.36f;

    float plate_hp = 140.f;
    float max_plate_hp = 140.f;
    float armor_damage_scale = 0.55f; // HP damage multiplier while plate is intact
    bool broken = false;

    float plateFraction() const noexcept {
        return max_plate_hp > 0.f ? std::clamp(plate_hp / max_plate_hp, 0.f, 1.f) : 0.f;
    }
};

struct ReliquaryColossus {
    static constexpr float kLanternHeartCritMult = 2.25f;
    static constexpr float kToppleDurationS      = 4.50f;
    static constexpr float kPhase2HpThreshold    = 0.55f;

    iron::Vec3 pos{0.f, 0.f, -2.05f};
    float hp = 1200.f;
    float max_hp = 1200.f;
    bool alive = true;

    BossPhase phase = BossPhase::Phase1_ArmoredWarden;
    bool toppled = false;
    float topple_timer_s = 0.f;
    int broken_plates_count = 0;

    std::array<BossPartState, static_cast<size_t>(BossPartId::Count)> parts{};

    // Active telegraphed boss attack
    BossAttackKind active_attack = BossAttackKind::None;
    float attack_elapsed_s = 0.f;
    float attack_telegraph_s = 1.10f;
    float attack_damage = 28.f;
    iron::Vec3 slam_zone_center{0.f, 0.f, 0.f};
    float slam_zone_radius_m = 0.55f;
    bool attack_evaded_earned = false;
    bool attack_parried = false;
    bool attack_resolved = false;

    void reset() noexcept {
        pos = {0.f, 0.f, -2.05f};
        hp = max_hp = 1200.f;
        alive = true;
        phase = BossPhase::Phase1_ArmoredWarden;
        toppled = false;
        topple_timer_s = 0.f;
        broken_plates_count = 0;

        active_attack = BossAttackKind::None;
        attack_elapsed_s = 0.f;
        attack_telegraph_s = 1.10f;
        attack_damage = 28.f;
        slam_zone_center = {0.f, 0.f, 0.f};
        slam_zone_radius_m = 0.55f;
        attack_evaded_earned = false;
        attack_parried = false;
        attack_resolved = false;

        parts[0] = BossPartState{BossPartId::CenserCrown,
                                 {0.00f, 2.45f, -1.95f}, {0.00f, 1.42f, -1.45f},
                                 0.36f, 150.f, 150.f, 0.60f, false};
        parts[1] = BossPartState{BossPartId::LeftGauntlet,
                                 {-0.82f, 1.38f, -1.78f}, {-0.78f, 0.86f, -1.48f},
                                 0.38f, 130.f, 130.f, 0.58f, false};
        parts[2] = BossPartState{BossPartId::RightGauntlet,
                                 {0.82f, 1.38f, -1.78f}, {0.78f, 0.86f, -1.48f},
                                 0.38f, 130.f, 130.f, 0.58f, false};
        parts[3] = BossPartState{BossPartId::LanternHeart,
                                 {0.00f, 1.62f, -1.92f}, {0.00f, 1.18f, -1.42f},
                                 0.34f, 180.f, 180.f, 0.45f, false};
    }

    BossPartState& part(BossPartId id) noexcept { return parts[static_cast<size_t>(id)]; }
    const BossPartState& part(BossPartId id) const noexcept { return parts[static_cast<size_t>(id)]; }

    iron::Vec3 partWorldPos(BossPartId id) const noexcept {
        const auto& p = part(id);
        return toppled ? p.toppled_pos : p.standing_pos;
    }

    bool lanternHeartExposed() const noexcept {
        return toppled || part(BossPartId::LanternHeart).broken;
    }

    float hpFraction() const noexcept {
        return max_hp > 0.f ? std::clamp(hp / max_hp, 0.f, 1.f) : 0.f;
    }
};

// ---------------------------------------------------------------------------
// 2. 3-Tier True Charged Slash State (Lv0..Lv3)
// ---------------------------------------------------------------------------

struct ChargedSlashState {
    static constexpr float kLv1ThresholdS   = 0.35f;
    static constexpr float kLv2ThresholdS   = 0.75f;
    static constexpr float kLv3ThresholdS   = 1.20f;
    static constexpr float kReleaseWindowS  = 0.55f;

    static constexpr std::array<float, 4> kPartBreakMult{1.00f, 1.40f, 1.85f, 2.40f};
    static constexpr std::array<float, 4> kHpMult{1.00f, 1.25f, 1.55f, 2.00f};

    bool charging = false;
    float charge_s = 0.f;
    int charge_tier = 0;       // live tier 0..3 while holding Trigger
    int armed_tier = 0;        // tier carried across Trigger release into cut
    float armed_timer_s = 0.f;

    void reset() noexcept {
        charging = false;
        charge_s = 0.f;
        charge_tier = 0;
        armed_tier = 0;
        armed_timer_s = 0.f;
    }

    int effectiveTier() const noexcept {
        return std::max(charge_tier, armed_timer_s > 0.f ? armed_tier : 0);
    }

    float partBreakMultiplier() const noexcept {
        return kPartBreakMult[static_cast<size_t>(std::clamp(effectiveTier(), 0, 3))];
    }

    float hpMultiplier() const noexcept {
        return kHpMult[static_cast<size_t>(std::clamp(effectiveTier(), 0, 3))];
    }
};

// ---------------------------------------------------------------------------
// 3. Per-Weapon Runtime States (Pistols, Lever Rifles, Lantern Volleys)
// ---------------------------------------------------------------------------

struct PistolRuntimeState {
    int weapon_index = 12;
    int capacity = 6;
    int cylinder_index = 0;
    bool cylinder_open = false;
    std::vector<std::optional<vesper::Ammo>> chambers{};
    int free_riposte_charges = 0;
    vesper::Ammo free_riposte_ammo = vesper::Ammo::Plain;

    void init(int idx) {
        weapon_index = idx;
        capacity = static_cast<int>(kRoster24.at(static_cast<size_t>(idx)).capacity);
        cylinder_index = 0;
        cylinder_open = false;
        chambers.assign(static_cast<size_t>(capacity), vesper::Ammo::Plain);
        free_riposte_charges = 0;
        free_riposte_ammo = vesper::Ammo::Plain;
    }

    int loadedCount() const noexcept {
        int n = 0;
        for (const auto& c : chambers) {
            if (c.has_value()) ++n;
        }
        return n;
    }

    bool toggleLatch() noexcept {
        cylinder_open = !cylinder_open;
        return cylinder_open;
    }

    bool loadOneRound(vesper::Ammo ammo) noexcept {
        if (!cylinder_open || capacity <= 0) return false;
        const int loaded = loadedCount();
        if (loaded >= capacity) return false;
        // Find next empty slot starting from pistol::loadSlot
        const int start = vesper::vr::pistol::loadSlot(cylinder_index, false, loaded, capacity);
        for (int k = 0; k < capacity; ++k) {
            const int slot = (start + k) % capacity;
            if (!chambers[static_cast<size_t>(slot)].has_value()) {
                chambers[static_cast<size_t>(slot)] = ammo;
                return true;
            }
        }
        return false;
    }

    bool catchBoltIntoCylinder(vesper::Ammo ammo) noexcept {
        // Bolt-catch grants +1 chambered round up to capacity AND arms 1 Free Riposte.
        bool added_chamber = false;
        if (loadedCount() < capacity) {
            for (int k = 0; k < capacity; ++k) {
                const int slot = (cylinder_index + k) % capacity;
                if (!chambers[static_cast<size_t>(slot)].has_value()) {
                    chambers[static_cast<size_t>(slot)] = ammo;
                    added_chamber = true;
                    break;
                }
            }
        }
        free_riposte_charges += 1;
        free_riposte_ammo = ammo;
        return added_chamber || free_riposte_charges > 0;
    }

    struct FireResult {
        bool fired = false;
        bool was_free_riposte = false;
        vesper::Ammo ammo = vesper::Ammo::Plain;
    };

    FireResult tryFire() noexcept {
        if (cylinder_open || capacity <= 0) return {};
        // Free Riposte fires at 0 cylinder round cost!
        if (free_riposte_charges > 0) {
            free_riposte_charges -= 1;
            return {true, true, free_riposte_ammo};
        }
        // Index forward to current or next loaded chamber
        const int slot = vesper::vr::pistol::headSlot(cylinder_index, false, capacity);
        if (chambers[static_cast<size_t>(slot)].has_value()) {
            const vesper::Ammo ammo = *chambers[static_cast<size_t>(slot)];
            chambers[static_cast<size_t>(slot)].reset();
            cylinder_index = (cylinder_index + 1) % capacity;
            return {true, false, ammo};
        }
        // Advance cylinder past empty chamber (dry click)
        cylinder_index = (cylinder_index + 1) % capacity;
        return {};
    }
};

struct RifleRuntimeState {
    int weapon_index = 18;
    int capacity = 6;
    std::vector<vesper::Ammo> magazine{};
    std::optional<vesper::Ammo> chambered{};
    bool must_release_trigger_to_fire = false; // Strict Trigger Release Gate
    vesper::vr::RifleLeverGesture lever_gesture{};

    void init(int idx) {
        weapon_index = idx;
        capacity = static_cast<int>(kRoster24.at(static_cast<size_t>(idx)).capacity);
        magazine.assign(static_cast<size_t>(std::max(0, capacity - 1)), vesper::Ammo::Plain);
        chambered = vesper::Ammo::Plain;
        must_release_trigger_to_fire = false;
        lever_gesture = {};
    }

    int totalRounds() const noexcept {
        return static_cast<int>(magazine.size()) + (chambered.has_value() ? 1 : 0);
    }

    bool loadSidePort(vesper::Ammo ammo) {
        if (static_cast<int>(magazine.size()) >= capacity) return false;
        magazine.push_back(ammo);
        return true;
    }

    bool cycleChamberFromMagazine() noexcept {
        if (chambered.has_value() || magazine.empty()) return false;
        chambered = magazine.front();
        magazine.erase(magazine.begin());
        must_release_trigger_to_fire = true; // Mandatory release gate!
        return true;
    }
};

struct LanternBolt {
    iron::Vec3 pos{};
    iron::Vec3 prev_pos{};
    iron::Vec3 vel{};
    float radius_m = 0.085f;
    vesper::Ammo ammo = vesper::Ammo::Aether;
    bool active = false;
    bool marked_catchable = true;
    bool deflected_by_spin = false;
    bool caught_by_pistol = false;
};

struct CombatEvent {
    float time_s = 0.f;
    std::string tag{};
    BossPartId part = BossPartId::LanternHeart;
    float hp_damage = 0.f;
    float plate_damage = 0.f;
    int charge_tier = 0;
};

// ---------------------------------------------------------------------------
// 4. ReliquaryColossusSim — Main Simulation Engine
// ---------------------------------------------------------------------------

struct ReliquaryColossusSim {
    static constexpr float kBoltCatchRadiusM     = 0.34f;
    static constexpr float kMeleeCooldownS       = 0.16f;
    static constexpr float kParryGuardToleranceM = 0.42f;

    quest3::Quest3Rig q3{};
    PlayspaceLocomotion locomotion{};
    ReliquaryColossus boss{};

    float sim_time_s = 0.f;
    float hitstop_s = 0.f;
    float player_hp = 100.f;
    float player_max_hp = 100.f;
    float head_yaw_rad = 0.f;

    // Selected ammunition per hand (cycled by A/X)
    std::array<vesper::Ammo, 2> selected_ammo{vesper::Ammo::Plain, vesper::Ammo::Plain};

    // Charged Slash state per hand
    std::array<ChargedSlashState, 2> charge_state{};
    std::array<float, 2> melee_cooldown_s{0.f, 0.f};

    // Polearm 3-mode state (via native vesper::vr::PolearmSpin)
    vesper::vr::PolearmSpin polearm_spin{};
    int last_polearm_mode = 0; // 1=Cut, 2=Sweep (0.0 HP), 3=FrontSpin (projectiles only)

    // Persistent pistol & rifle states for all 12 ranged weapons in kRoster24
    std::array<PistolRuntimeState, 6> pistols{};
    std::array<RifleRuntimeState, 6> rifles{};

    // Active boss lantern projectiles
    std::vector<LanternBolt> bolts{};

    // Telemetry & counters
    BossPartId targeted_part = BossPartId::LeftGauntlet;
    int total_plates_broken = 0;
    int total_topples = 0;
    int total_charged_slashes = 0;
    int total_weakpoint_crits = 0;
    int total_sweep_ducks = 0;
    int total_slam_evades = 0;
    int total_bolt_catches = 0;
    int total_free_ripostes = 0;
    int total_spin_deflects = 0;
    int total_lever_cycles = 0;
    int total_parries = 0;
    float last_hit_hp_damage = 0.f;
    float last_hit_plate_damage = 0.f;

    std::vector<CombatEvent> events{};

    bool reset(const PhysicalRoom& room,
               dungeon::Playspace stage,
               iron::Vec3 start_head = {0.f, 1.66f, 0.f},
               float clearance = 0.12f) {
        if (!locomotion.configure(room, stage, start_head, clearance)) {
            return false;
        }
        q3 = quest3::Quest3Rig{};
        boss.reset();
        sim_time_s = 0.f;
        hitstop_s = 0.f;
        player_hp = player_max_hp = 100.f;
        head_yaw_rad = 0.f;

        selected_ammo = {vesper::Ammo::Plain, vesper::Ammo::Plain};
        charge_state[0].reset();
        charge_state[1].reset();
        melee_cooldown_s = {0.f, 0.f};
        polearm_spin = {};
        last_polearm_mode = 0;

        for (size_t i = 0; i < 6; ++i) {
            pistols[i].init(static_cast<int>(12 + i));
            rifles[i].init(static_cast<int>(18 + i));
        }

        bolts.clear();
        events.clear();

        targeted_part = BossPartId::LeftGauntlet;
        total_plates_broken = 0;
        total_topples = 0;
        total_charged_slashes = 0;
        total_weakpoint_crits = 0;
        total_sweep_ducks = 0;
        total_slam_evades = 0;
        total_bolt_catches = 0;
        total_free_ripostes = 0;
        total_spin_deflects = 0;
        total_lever_cycles = 0;
        total_parries = 0;
        last_hit_hp_damage = 0.f;
        last_hit_plate_damage = 0.f;

        // Default loadout: Right = Last Processional (Sword 1), Left = Condemned Visage (Pistol 14)
        q3.equipWeapon(hands::Side::Right, 1);
        q3.equipWeapon(hands::Side::Left, 14);
        q3.setHolsterWeapon(quest3::Q3HolsterSlot::LeftHip, 3);    // Sainted Sabre
        q3.setHolsterWeapon(quest3::Q3HolsterSlot::RightHip, 12);  // Baroness Glass (6-rd)
        q3.setHolsterWeapon(quest3::Q3HolsterSlot::ChestLeft, 10); // Sunken Abbot (Polearm)
        q3.setHolsterWeapon(quest3::Q3HolsterSlot::ChestRight, 21);// Dolmen Oracle (Rifle)
        return true;
    }

    // -----------------------------------------------------------------------
    // Weapon / State Helpers
    // -----------------------------------------------------------------------

    void equipWeapon(hands::Side side, int weapon_index) noexcept {
        q3.equipWeapon(side, weapon_index);
        charge_state[static_cast<size_t>(side)].reset();
        if (weapon_index >= 0 && weapon_index < static_cast<int>(kRosterCount)) {
            const auto cls = kRoster24[static_cast<size_t>(weapon_index)].weapon_class;
            if (isTwoHanded(cls)) {
                q3.rig.primary_hand = side;
                polearm_spin = {};
            }
        }
    }

    const WeaponSpec* equippedSpec(hands::Side side) const noexcept {
        const int idx = q3.hand(side).equipped_weapon;
        if (idx < 0 || idx >= static_cast<int>(kRosterCount)) return nullptr;
        return &kRoster24[static_cast<size_t>(idx)];
    }

    PistolRuntimeState* activePistolState(hands::Side side) noexcept {
        const auto* w = equippedSpec(side);
        if (!w || w->weapon_class != WeaponClass::Pistol) return nullptr;
        return &pistols[static_cast<size_t>(w->index - 12)];
    }

    const PistolRuntimeState* activePistolState(hands::Side side) const noexcept {
        const auto* w = equippedSpec(side);
        if (!w || w->weapon_class != WeaponClass::Pistol) return nullptr;
        return &pistols[static_cast<size_t>(w->index - 12)];
    }

    RifleRuntimeState* activeRifleState(hands::Side side) noexcept {
        const auto* w = equippedSpec(side);
        if (!w || w->weapon_class != WeaponClass::Rifle) return nullptr;
        return &rifles[static_cast<size_t>(w->index - 18)];
    }

    const RifleRuntimeState* activeRifleState(hands::Side side) const noexcept {
        const auto* w = equippedSpec(side);
        if (!w || w->weapon_class != WeaponClass::Rifle) return nullptr;
        return &rifles[static_cast<size_t>(w->index - 18)];
    }

    vesper::Ammo cycleAmmo(hands::Side side) noexcept {
        auto& cur = selected_ammo[static_cast<size_t>(side)];
        cur = static_cast<vesper::Ammo>((static_cast<size_t>(cur) + 1u) % 5u);
        return cur;
    }

    bool loadPistolRound(hands::Side side) noexcept {
        auto* ps = activePistolState(side);
        if (!ps) return false;
        const bool ok = ps->loadOneRound(selected_ammo[static_cast<size_t>(side)]);
        if (ok) q3.haptics.emitCylinderClick(side, 0.85f);
        return ok;
    }

    bool loadRifleRound(hands::Side side) {
        auto* rs = activeRifleState(side);
        if (!rs) return false;
        const bool ok = rs->loadSidePort(selected_ammo[static_cast<size_t>(side)]);
        if (ok) q3.haptics.emitCylinderClick(side, 0.85f);
        return ok;
    }

    // -----------------------------------------------------------------------
    // Boss Attack & Projectile Spawners
    // -----------------------------------------------------------------------

    void startHorizontalSweep(float telegraph_s = 0.95f, float damage = 26.f) noexcept {
        const float phase_scale = (boss.phase == BossPhase::Phase2_EnragedReliquary) ? 0.82f : 1.0f;
        boss.active_attack = BossAttackKind::HorizontalSweep;
        boss.attack_elapsed_s = 0.f;
        boss.attack_telegraph_s = std::max(0.30f, telegraph_s * phase_scale);
        boss.attack_damage = damage;
        boss.attack_evaded_earned = false;
        boss.attack_parried = false;
        boss.attack_resolved = false;
        locomotion.setNeutralAnchor(locomotion.head_stage_pos, head_yaw_rad);
    }

    void startFloorSlam(iron::Vec3 zone_center, float radius_m = 0.55f,
                        float telegraph_s = 1.05f, float damage = 32.f) noexcept {
        const float phase_scale = (boss.phase == BossPhase::Phase2_EnragedReliquary) ? 0.82f : 1.0f;
        boss.active_attack = BossAttackKind::FloorSlam;
        boss.attack_elapsed_s = 0.f;
        boss.attack_telegraph_s = std::max(0.35f, telegraph_s * phase_scale);
        boss.attack_damage = damage;
        boss.slam_zone_center = zone_center;
        boss.slam_zone_radius_m = radius_m;
        boss.attack_evaded_earned = false;
        boss.attack_parried = false;
        boss.attack_resolved = false;
        locomotion.setNeutralAnchor(locomotion.head_stage_pos, head_yaw_rad);
    }

    void spawnLanternBolt(iron::Vec3 target_pos, float speed_mps = 3.2f,
                          vesper::Ammo ammo = vesper::Ammo::Aether,
                          bool catchable = true) {
        const iron::Vec3 origin = boss.partWorldPos(BossPartId::RightGauntlet);
        const iron::Vec3 dir = iron::unit(target_pos - origin, {0.f, 0.f, 1.f});
        bolts.push_back(LanternBolt{
            origin,
            origin,
            dir * speed_mps,
            0.085f,
            ammo,
            true,
            catchable,
            false,
            false,
        });
    }

    // Selects the boss part closest to a world-space aim ray or hand position.
    BossPartId resolveAimedPart(iron::Vec3 origin, iron::Vec3 dir) const noexcept {
        const iron::Vec3 udir = iron::unit(dir, {0.f, 0.f, -1.f});
        BossPartId best = targeted_part;
        float best_score = 1e9f;
        for (size_t i = 0; i < static_cast<size_t>(BossPartId::Count); ++i) {
            const auto id = static_cast<BossPartId>(i);
            const iron::Vec3 p = boss.partWorldPos(id);
            const iron::Vec3 to_p = p - origin;
            const float proj = iron::dot(to_p, udir);
            if (proj <= 0.05f) continue;
            const iron::Vec3 closest = origin + udir * proj;
            const float perp = iron::length(p - closest);
            if (perp <= boss.part(id).radius_m + 0.28f && perp < best_score) {
                best_score = perp;
                best = id;
            }
        }
        return best;
    }

    // -----------------------------------------------------------------------
    // Core Damage & Part-Breaking Pipeline
    // -----------------------------------------------------------------------

    void recordEvent(std::string_view tag, BossPartId part,
                     float hp_dmg = 0.f, float plate_dmg = 0.f, int tier = 0) {
        events.push_back(CombatEvent{sim_time_s, std::string(tag), part, hp_dmg, plate_dmg, tier});
    }

    void checkPhaseTransition() {
        if (boss.phase == BossPhase::Phase1_ArmoredWarden &&
            (boss.hpFraction() <= ReliquaryColossus::kPhase2HpThreshold ||
             boss.broken_plates_count >= 2)) {
            boss.phase = BossPhase::Phase2_EnragedReliquary;
            q3.haptics.emitBoth(0.85f, 0.14f, 95.f, "phase_shift");
            recordEvent("PHASE2_ENRAGED_RELIQUARY", BossPartId::LanternHeart);
        }
    }

    // Applies damage to a specific boss part.
    // `hp_damage_base == 0.0f` is preserved strictly (e.g. Polearm Mode 2 sweep!).
    void applyBossHit(BossPartId part_id,
                      float hp_damage_base,
                      float plate_damage_base,
                      hands::Side source_hand,
                      int charge_tier = 0,
                      std::string_view hit_tag = "HIT") {
        if (!boss.alive) return;
        auto& part = boss.part(part_id);

        float final_hp_dmg = hp_damage_base;
        float final_plate_dmg = plate_damage_base;
        bool weakpoint_crit = false;

        if (part_id == BossPartId::LanternHeart) {
            if (boss.lanternHeartExposed()) {
                // High-value 2.25x LanternHeart weak-point crit!
                final_hp_dmg *= ReliquaryColossus::kLanternHeartCritMult;
                weakpoint_crit = (final_hp_dmg > 0.f);
            } else {
                // Armored chest core resists raw HP until toppled or broken
                final_hp_dmg *= part.armor_damage_scale;
            }
        } else {
            if (!part.broken) {
                final_hp_dmg *= part.armor_damage_scale;
            }
        }

        // Strict 0.0 HP guarantee if caller passed 0.0f
        if (hp_damage_base <= 0.f) {
            final_hp_dmg = 0.f;
            weakpoint_crit = false;
        }

        // Apply plate integrity damage
        bool broke_now = false;
        if (!part.broken && final_plate_dmg > 0.f) {
            part.plate_hp = std::max(0.f, part.plate_hp - final_plate_dmg);
            if (part.plate_hp <= 0.f) {
                part.broken = true;
                broke_now = true;
                boss.broken_plates_count += 1;
                total_plates_broken += 1;
            }
        }

        // Apply boss HP damage
        if (final_hp_dmg > 0.f) {
            boss.hp = std::max(0.f, boss.hp - final_hp_dmg);
            if (boss.hp <= 0.f) {
                boss.alive = false;
            }
        }

        last_hit_hp_damage = final_hp_dmg;
        last_hit_plate_damage = final_plate_dmg;

        if (weakpoint_crit) {
            total_weakpoint_crits += 1;
            q3.haptics.emit(source_hand, 0.95f, 0.095f, 165.f, "weakpoint_crit");
            recordEvent("LANTERN_HEART_CRIT_2.25X", part_id, final_hp_dmg, final_plate_dmg, charge_tier);
        } else {
            recordEvent(hit_tag, part_id, final_hp_dmg, final_plate_dmg, charge_tier);
        }

        // Outer plate shatter triggers Toppled Stagger -> opens LanternHeart!
        if (broke_now && isOuterPlate(part_id)) {
            boss.toppled = true;
            boss.topple_timer_s = ReliquaryColossus::kToppleDurationS;
            boss.active_attack = BossAttackKind::None; // Interrupts ongoing swing!
            total_topples += 1;
            hitstop_s = std::max(hitstop_s, 0.085f);
            q3.haptics.emitBoth(1.0f, 0.13f, 105.f, "plate_shatter");
            q3.haptics.emitLimbSever(source_hand, 1.0f);
            recordEvent("PLATE_SHATTER_TOPPLED", part_id, 0.f, final_plate_dmg, charge_tier);
        }

        checkPhaseTransition();
    }

    // -----------------------------------------------------------------------
    // Per-Weapon Trait Bonuses
    // -----------------------------------------------------------------------

    static float weaponPartBreakBonus(const WeaponSpec& w) noexcept {
        switch (w.per_weapon_trait) {
            case WeaponTrait::CrescentHook:      return 1.25f;
            case WeaponTrait::ShearCleaver:      return 1.35f;
            case WeaponTrait::ArmorChisel:       return 1.30f;
            case WeaponTrait::CrookSnare:        return 1.25f;
            case WeaponTrait::CrankVolley:       return 1.35f;
            case WeaponTrait::OraclePierce:      return 1.30f;
            case WeaponTrait::HeavyBlunderLance: return 1.25f;
            case WeaponTrait::QuadMagnum:        return 1.25f;
            default:                             return 1.00f;
        }
    }

    static float ammoPartBreakMultiplier(vesper::Ammo ammo) noexcept {
        switch (ammo) {
            case vesper::Ammo::Heavy:  return 1.65f;
            case vesper::Ammo::Cinder: return 1.15f;
            case vesper::Ammo::Bile:   return 1.20f;
            case vesper::Ammo::Aether: return 1.10f;
            case vesper::Ammo::Plain:  return 1.00f;
        }
        return 1.00f;
    }

    static float ammoHpMultiplier(vesper::Ammo ammo) noexcept {
        switch (ammo) {
            case vesper::Ammo::Heavy:  return 1.15f;
            case vesper::Ammo::Cinder: return 1.25f;
            case vesper::Ammo::Bile:   return 1.15f;
            case vesper::Ammo::Aether: return 1.30f;
            case vesper::Ammo::Plain:  return 1.00f;
        }
        return 1.00f;
    }

    // -----------------------------------------------------------------------
    // Main Simulation Step
    // -----------------------------------------------------------------------

    void stepWithStagePose(float dt,
                           const hands::Pose& next_stage_pose,
                           const hands::Pose& raw_head_stage_pose,
                           const quest3::TouchPlusInput& left_stage_in,
                           const quest3::TouchPlusInput& right_stage_in) {
        const hands::Pose fc = locomotion.setStagePose(next_stage_pose);
        stepInternal(dt, raw_head_stage_pose, left_stage_in, right_stage_in, fc);
    }

    void step(float dt,
              const hands::Pose& raw_head_stage_pose,
              const quest3::TouchPlusInput& left_stage_in,
              const quest3::TouchPlusInput& right_stage_in) {
        stepInternal(dt, raw_head_stage_pose, left_stage_in, right_stage_in, {});
    }

private:
    void stepInternal(float dt,
                      const hands::Pose& raw_head_stage_pose,
                      const quest3::TouchPlusInput& left_stage_in,
                      const quest3::TouchPlusInput& right_stage_in,
                      const hands::Pose& stage_frame_change) {
        if (dt <= 0.f) return;
        sim_time_s += dt;
        if (hitstop_s > 0.f) {
            hitstop_s = std::max(0.f, hitstop_s - dt);
        }

        // 1. Update real room-scale playspace locomotion (zero stick locomotion)
        locomotion.update(dt, raw_head_stage_pose.p);
        const hands::Pose clamped_head_stage{locomotion.head_stage_pos, raw_head_stage_pose.q};
        const hands::Pose head_world = locomotion.mapToWorld(clamped_head_stage);

        quest3::TouchPlusInput left_world = left_stage_in;
        quest3::TouchPlusInput right_world = right_stage_in;
        left_world.pose = locomotion.mapToWorld(left_stage_in.pose);
        right_world.pose = locomotion.mapToWorld(right_stage_in.pose);

        // 2. Update Quest3Rig with stage_frame_change subtraction (frameChange invariance!)
        q3.update(dt, head_world, left_world, right_world, stage_frame_change);
        head_yaw_rad = q3.rig.headYaw();

        // 3. Process A/X (5-ammo cycle) & B/Y (holster swap or pistol cylinder latch)
        for (hands::Side side : {hands::Side::Left, hands::Side::Right}) {
            const size_t si = static_cast<size_t>(side);
            if (melee_cooldown_s[si] > 0.f) {
                melee_cooldown_s[si] = std::max(0.f, melee_cooldown_s[si] - dt);
            }

            if (q3.primaryPressedEdge(side)) {
                const auto next_ammo = cycleAmmo(side);
                recordEvent(std::string("AMMO_") + vesper::loadType(next_ammo).name, targeted_part);
            }

            if (q3.secondaryPressedEdge(side)) {
                auto* ps = activePistolState(side);
                if (ps && ps->cylinder_open) {
                    ps->toggleLatch();
                    q3.haptics.emitCylinderClick(side, 0.9f);
                    recordEvent("CYLINDER_CLOSE", targeted_part);
                } else if (q3.nearestHolster(side).has_value()) {
                    const bool swapped = q3.tryHolsterSwap(side);
                    if (swapped) {
                        charge_state[si].reset();
                        const auto* nw = equippedSpec(side);
                        if (nw && isTwoHanded(nw->weapon_class)) {
                            q3.rig.primary_hand = side;
                            polearm_spin = {};
                        }
                        recordEvent("HOLSTER_SWAP", targeted_part);
                    }
                } else if (ps) {
                    const bool opened = ps->toggleLatch();
                    q3.haptics.emitCylinderClick(side, 0.9f);
                    recordEvent(opened ? "CYLINDER_OPEN" : "CYLINDER_CLOSE", targeted_part);
                }
            }
        }

        // 4. Update boss Toppled Stagger timer & telegraphed attacks
        updateBossState(dt);

        // 5. Update active weapon mechanics (Polearm 3-Mode, Charged Slash, Swords, Pistols, Rifles)
        updatePolearmAndMelee(dt);
        updatePistolsAndBolts(dt);
        updateLeverRifles(dt);
    }

    void updateBossState(float dt) {
        if (!boss.alive) return;

        if (boss.toppled) {
            boss.topple_timer_s = std::max(0.f, boss.topple_timer_s - dt);
            if (boss.topple_timer_s <= 0.f) {
                boss.toppled = false;
                recordEvent("COLOSSUS_RECOVERED", BossPartId::LanternHeart);
            }
            return;
        }

        if (boss.active_attack == BossAttackKind::None || boss.attack_resolved) return;
        boss.attack_elapsed_s += dt;

        if (boss.active_attack == BossAttackKind::HorizontalSweep) {
            if (locomotion.crouched) {
                boss.attack_evaded_earned = true;
            }
            // Allow sword/braced-polearm parry right near impact window
            const float rem = boss.attack_telegraph_s - boss.attack_elapsed_s;
            if (!boss.attack_parried && rem <= 0.14f && rem >= -0.04f) {
                for (hands::Side side : {hands::Side::Left, hands::Side::Right}) {
                    const auto* w = equippedSpec(side);
                    if (!w || !isMelee(w->weapon_class)) continue;
                    if (w->weapon_class == WeaponClass::Polearm && !q3.twoHandedBraced()) continue;
                    const auto& h = q3.hand(side);
                    if (h.grip_held && h.speed_mps >= 0.45f) {
                        boss.attack_parried = true;
                        total_parries += 1;
                        hitstop_s = std::max(hitstop_s, 0.065f);
                        q3.haptics.emitParryClang(side, 1.0f);
                        recordEvent("SWEEP_PARRIED", BossPartId::LeftGauntlet);
                        break;
                    }
                }
            }
        } else if (boss.active_attack == BossAttackKind::FloorSlam) {
            const iron::Vec3 hp = locomotion.headWorldPos();
            const float dx = hp.x - boss.slam_zone_center.x;
            const float dz = hp.z - boss.slam_zone_center.z;
            const float dist_xz = std::hypot(dx, dz);
            if (locomotion.dodge_lean_active || dist_xz > boss.slam_zone_radius_m) {
                boss.attack_evaded_earned = true;
            }
        }

        if (boss.attack_elapsed_s >= boss.attack_telegraph_s) {
            boss.attack_resolved = true;
            if (boss.attack_parried) {
                // Already parried; 0 damage
            } else if (boss.attack_evaded_earned) {
                if (boss.active_attack == BossAttackKind::HorizontalSweep) {
                    total_sweep_ducks += 1;
                    recordEvent("CROUCH_DUCK_SWEEP", BossPartId::LeftGauntlet);
                } else if (boss.active_attack == BossAttackKind::FloorSlam) {
                    total_slam_evades += 1;
                    recordEvent("SIDESTEP_EVADE_SLAM", BossPartId::RightGauntlet);
                }
            } else {
                player_hp = std::max(0.f, player_hp - boss.attack_damage);
                q3.haptics.emitBoth(0.80f, 0.09f, 110.f, "player_hit");
                recordEvent("PLAYER_HIT_BY_BOSS", BossPartId::LanternHeart, boss.attack_damage);
            }
            boss.active_attack = BossAttackKind::None;
        }
    }

    void updateChargeStateForHand(hands::Side side, float dt, bool eligible_to_charge) {
        const size_t si = static_cast<size_t>(side);
        auto& cs = charge_state[si];
        const auto& h = q3.hand(side);

        if (cs.armed_timer_s > 0.f) {
            cs.armed_timer_s = std::max(0.f, cs.armed_timer_s - dt);
            if (cs.armed_timer_s <= 0.f) {
                cs.armed_tier = 0;
            }
        }

        if (eligible_to_charge && h.trigger_held) {
            cs.charging = true;
            cs.charge_s += dt;
            int next_tier = 0;
            if (cs.charge_s >= ChargedSlashState::kLv3ThresholdS) next_tier = 3;
            else if (cs.charge_s >= ChargedSlashState::kLv2ThresholdS) next_tier = 2;
            else if (cs.charge_s >= ChargedSlashState::kLv1ThresholdS) next_tier = 1;

            if (next_tier > cs.charge_tier) {
                cs.charge_tier = next_tier;
                const float amp = 0.45f + 0.18f * static_cast<float>(next_tier);
                const float freq = 150.f + 35.f * static_cast<float>(next_tier);
                q3.haptics.emit(side, amp, 0.045f, freq, "charge_tier");
                recordEvent("CHARGE_TIER_LV" + std::to_string(next_tier), targeted_part, 0.f, 0.f, next_tier);
            }
        } else {
            if (cs.charging && cs.charge_tier > 0) {
                cs.armed_tier = cs.charge_tier;
                cs.armed_timer_s = ChargedSlashState::kReleaseWindowS;
            }
            cs.charging = false;
            cs.charge_s = 0.f;
            cs.charge_tier = 0;
        }
    }

    void updatePolearmAndMelee(float dt) {
        // Check if primary hand holds a Polearm -> enforce strict 2H brace + 3-mode PolearmSpin
        const hands::Side prim_side = q3.rig.primary_hand;
        const auto* prim_spec = equippedSpec(prim_side);
        bool polearm_mode2_triggered = false;

        if (prim_spec && prim_spec->weapon_class == WeaponClass::Polearm) {
            if (q3.twoHandedBraced()) {
                const auto& prim_h = q3.primary();
                const auto& supp_h = q3.support();
                // Step native PolearmSpin in tracking space (stage pose rotation cancels!)
                polearm_mode2_triggered = polearm_spin.step(
                    dt,
                    prim_h.pose.p,
                    supp_h.pose.p,
                    q3.rig.head,
                    head_yaw_rad,
                    prim_spec->length_m,
                    locomotion.stage_pose.q,
                    locomotion.stage_pose.q);

                if (polearm_spin.shield) {
                    // Mode 3: Front pinwheel shield — projectiles ONLY (0.0 HP, 0.0 plate)
                    last_polearm_mode = 3;
                } else if (polearm_mode2_triggered) {
                    // Mode 2: Overhead / around-body sweep -> STRICTLY 0.0 HP damage + heavy plate shatter!
                    last_polearm_mode = 2;
                    const float plate_dmg =
                        prim_spec->guard_pressure * 1.65f * weaponPartBreakBonus(*prim_spec);
                    applyBossHit(targeted_part, 0.0f, plate_dmg, prim_side, 0, "POLEARM_MODE2_PLATE_SWEEP");
                    q3.haptics.emitBoth(0.75f, 0.07f, 150.f, "polearm_sweep");
                    charge_state[static_cast<size_t>(prim_side)].reset();
                    melee_cooldown_s[static_cast<size_t>(prim_side)] = kMeleeCooldownS;
                }
            } else {
                // Unbraced polearm cannot spin, charge, or cut
                polearm_spin = {};
                last_polearm_mode = 0;
                charge_state[static_cast<size_t>(prim_side)].reset();
            }
        } else {
            polearm_spin = {};
        }

        // Update Charged Slash & deliberate melee cuts / thrusts for both hands
        for (hands::Side side : {hands::Side::Left, hands::Side::Right}) {
            const size_t si = static_cast<size_t>(side);
            const auto* w = equippedSpec(side);
            if (!w || !isMelee(w->weapon_class)) {
                charge_state[si].reset();
                continue;
            }

            const auto& h = q3.hand(side);
            const bool is_polearm = (w->weapon_class == WeaponClass::Polearm);
            if (is_polearm) {
                // Strictly 2H braced for polearm charge & Mode 1 cut
                if (side != prim_side || !q3.twoHandedBraced()) {
                    charge_state[si].reset();
                    continue;
                }
                // If Mode 2 sweep or Mode 3 front spin is active, suppress Mode 1 cut
                if (polearm_spin.shield || polearm_spin.winding || polearm_mode2_triggered) {
                    charge_state[si].reset();
                    continue;
                }
            }

            // Charge wind-up: hold Trigger while gripped (and 2H braced for Polearm)
            const bool eligible_charge = h.grip_held && (!is_polearm || q3.twoHandedBraced());
            updateChargeStateForHand(side, dt, eligible_charge);

            if (!h.grip_held || melee_cooldown_s[si] > 0.f) continue;

            // Deliberate 6DoF Cut (or Charged Slash release into Cut)
            if (h.cut_qualified) {
                auto& cs = charge_state[si];
                const int tier = cs.effectiveTier();
                const float hp_mult = cs.hpMultiplier();
                const float break_mult = cs.partBreakMultiplier() * weaponPartBreakBonus(*w);

                if (is_polearm) last_polearm_mode = 1;

                const float hp_dmg = w->base_damage * hp_mult;
                const float plate_dmg = w->guard_pressure * break_mult;
                const std::string_view tag =
                    (tier > 0) ? "TRUE_CHARGED_SLASH" : (is_polearm ? "POLEARM_MODE1_CUT" : "SWORD_CUT");

                if (tier > 0) {
                    total_charged_slashes += 1;
                    q3.haptics.emit(side, 0.70f + 0.10f * static_cast<float>(tier),
                                    0.085f, 130.f, "charged_slash_impact");
                    if (is_polearm) {
                        const hands::Side other = (side == hands::Side::Right) ? hands::Side::Left : hands::Side::Right;
                        q3.haptics.emit(other, 0.70f + 0.10f * static_cast<float>(tier),
                                        0.085f, 130.f, "charged_slash_impact");
                    }
                    cs.reset();
                }

                applyBossHit(targeted_part, hp_dmg, plate_dmg, side, tier, tag);
                melee_cooldown_s[si] = kMeleeCooldownS;
                q3.hand(side).resetGestures();
            } else if (h.thrust_qualified) {
                // Deliberate axial thrust (>= 9.5 cm, >= 55 ms, >= 3 samples)
                if (is_polearm) last_polearm_mode = 1;
                const float thrust_bonus = (w->per_weapon_trait == WeaponTrait::NeedleThrust ||
                                            w->per_weapon_trait == WeaponTrait::ArmorChisel)
                                               ? 1.35f
                                               : 1.15f;
                const float hp_dmg = w->base_damage * thrust_bonus;
                const float plate_dmg = w->guard_pressure * 1.10f * weaponPartBreakBonus(*w);
                applyBossHit(targeted_part, hp_dmg, plate_dmg, side, 0, "MELEE_THRUST");
                melee_cooldown_s[si] = kMeleeCooldownS;
            }
        }
    }

    void updatePistolsAndBolts(float dt) {
        // 1. Advance boss lantern bolts & check Mode 3 Polearm Spin deflect + Pistol Bolt-Catch
        for (auto& b : bolts) {
            if (!b.active) continue;
            b.prev_pos = b.pos;
            b.pos = b.pos + b.vel * dt;

            // Mode 3 Polearm front pinwheel shield deflects projectiles ONLY
            if (polearm_spin.shield) {
                if (polearm_spin.intercept(b.prev_pos, b.pos, b.radius_m).has_value()) {
                    b.active = false;
                    b.deflected_by_spin = true;
                    total_spin_deflects += 1;
                    q3.haptics.emitBoth(0.75f, 0.055f, 220.f, "spin_deflect");
                    recordEvent("POLEARM_SPIN_DEFLECT", targeted_part, 0.f, 0.f);
                    continue;
                }
            }

            // Pistol physical Bolt-Catch (+1 chambered + 0-cost Free Riposte)
            // Only active when not bracing a 2H Polearm/Rifle.
            if (b.marked_catchable && !q3.twoHandedBraced()) {
                for (hands::Side side : {hands::Side::Left, hands::Side::Right}) {
                    auto* ps = activePistolState(side);
                    if (!ps || !q3.hand(side).grip_held) continue;
                    const float dist = iron::length(b.pos - q3.hand(side).pose.p);
                    if (dist <= kBoltCatchRadiusM) {
                        b.active = false;
                        b.caught_by_pistol = true;
                        ps->catchBoltIntoCylinder(b.ammo);
                        total_bolt_catches += 1;
                        q3.haptics.emit(side, 0.80f, 0.055f, 250.f, "bolt_catch");
                        recordEvent("BOLT_CATCH_FREE_RIPOSTE_ARMED", targeted_part);
                        break;
                    }
                }
                if (!b.active) continue;
            }

            // Check player hit or out-of-bounds
            const float head_dist = iron::length(b.pos - locomotion.headWorldPos());
            if (head_dist <= 0.24f) {
                b.active = false;
                player_hp = std::max(0.f, player_hp - 14.f);
                q3.haptics.emitBoth(0.65f, 0.06f, 130.f, "player_hit");
                recordEvent("PLAYER_HIT_BY_BOLT", BossPartId::LanternHeart, 14.f);
            } else if (iron::length(b.pos) > 8.f) {
                b.active = false;
            }
        }

        // 2. Pistol firing on Trigger pressed edge (suppressed while 2H-braced on Polearm/Rifle)
        if (q3.twoHandedBraced()) return;
        for (hands::Side side : {hands::Side::Left, hands::Side::Right}) {
            const auto* w = equippedSpec(side);
            auto* ps = activePistolState(side);
            if (!w || !ps) continue;
            if (!q3.hand(side).grip_held || !q3.triggerPressedEdge(side)) continue;

            const auto res = ps->tryFire();
            if (!res.fired) continue;

            const BossPartId aim_part = resolveAimedPart(q3.hand(side).pose.p, q3.hand(side).forwardAxis());
            const float riposte_mult = res.was_free_riposte ? 1.45f : 1.0f;
            const float hp_dmg = w->base_damage * ammoHpMultiplier(res.ammo) * riposte_mult;
            const float plate_dmg =
                w->guard_pressure * ammoPartBreakMultiplier(res.ammo) * weaponPartBreakBonus(*w) * riposte_mult;

            if (res.was_free_riposte) {
                total_free_ripostes += 1;
                q3.haptics.emit(side, 0.90f, 0.065f, 230.f, "free_riposte");
                applyBossHit(aim_part, hp_dmg, plate_dmg, side, 0, "PISTOL_FREE_RIPOSTE");
            } else {
                q3.haptics.emit(side, 0.65f, 0.040f, 190.f, "pistol_shot");
                applyBossHit(aim_part, hp_dmg, plate_dmg, side, 0, "PISTOL_SHOT");
            }
        }
    }

    void updateLeverRifles(float dt) {
        const hands::Side prim_side = q3.rig.primary_hand;
        const auto* w = equippedSpec(prim_side);
        auto* rs = activeRifleState(prim_side);
        if (!w || !rs) return;

        const auto& prim_h = q3.primary();
        const auto& prim_touch = q3.touchState(prim_side);

        // Release Gate clears ONLY when Trigger drops below kReleaseThreshold
        if (rs->must_release_trigger_to_fire && !prim_touch.triggerHeld() &&
            prim_touch.current.trigger < quest3::TouchPlusInput::kReleaseThreshold) {
            rs->must_release_trigger_to_fire = false;
            recordEvent("RIFLE_RELEASE_GATE_CLEARED", targeted_part);
        }

        // Strict foregrip brace requirement: unbraced Lever Rifle CANNOT fire or cycle!
        if (!q3.twoHandedBraced()) {
            rs->lever_gesture = {};
            return;
        }

        // 1. Fire chambered round on fresh Trigger press (blocked if Release Gate is active!)
        if (prim_touch.triggerPressedEdge() && rs->chambered.has_value() && !rs->must_release_trigger_to_fire) {
            const vesper::Ammo fired_ammo = *rs->chambered;
            rs->chambered.reset();

            const BossPartId aim_part = resolveAimedPart(prim_h.pose.p, prim_h.forwardAxis());
            // Braced Lever Rifle piercing shots get 1.55x part-break multiplier!
            constexpr float kRiflePiercePlateMult = 1.55f;
            const float hp_dmg = w->base_damage * ammoHpMultiplier(fired_ammo);
            const float plate_dmg = w->guard_pressure * kRiflePiercePlateMult *
                                    ammoPartBreakMultiplier(fired_ammo) * weaponPartBreakBonus(*w);

            q3.haptics.emitBoth(0.85f, 0.060f, 155.f, "rifle_shot");
            applyBossHit(aim_part, hp_dmg, plate_dmg, prim_side, 0, "RIFLE_PIERCE_SHOT");
        }

        // 2. Manual Trigger-held RifleLeverGesture while braced & chamber empty
        const bool cycled = rs->lever_gesture.sample(
            prim_h.pose,
            q3.rig.head.p,
            dt,
            prim_touch.triggerHeld(),
            rs->chambered.has_value(),
            q3.bracePair(),
            prim_h.pose.q);

        if (cycled) {
            if (rs->cycleChamberFromMagazine()) {
                total_lever_cycles += 1;
                q3.haptics.emitLeverSnap(prim_side, 1.0f);
                recordEvent("RIFLE_LEVER_CYCLED", targeted_part);
            }
        }
    }
};

} // namespace vesper::vr::combat_iter::iter11
