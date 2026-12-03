// Iteration 05 — Arcane Gun-Fu & Elemental Alchemy
// Quest 3 Touch Plus Free-Hand 6DoF Runes x 24-Weapon CC0 Infirmary Relic Combos
// + STAGE Floor Ward Circle (Real Playspace Locomotion, Zero Stick Locomotion).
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

namespace vesper::vr::dual_grimoire_gunfu {

using combat_iter::WeaponClass;
using combat_iter::WeaponSpec;
using combat_iter::WeaponTrait;
using combat_iter::kRoster24;
using combat_iter::kRosterCount;
using combat_iter::PlayspaceLocomotion;
using combat_iter::isTwoHanded;
using combat_iter::isRanged;
using combat_iter::isMelee;
using combat_iter::quest3::HapticCue;
using combat_iter::quest3::Q3HolsterSlot;
using combat_iter::quest3::Quest3Rig;
using combat_iter::quest3::TouchPlusInput;
using combat_iter::quest3::TrackingQuality;
using combat_iter::quest3::TrackingVolume;

// ---------------------------------------------------------------------------
// 1. 3D 6DoF Spell Runes & Elemental Alchemy Reactions
// ---------------------------------------------------------------------------

enum class RuneElement : uint8_t {
    None = 0,
    Ignis = 1,    // Upward flame spire (+Y dominant)
    Vespera = 2,  // Horizontal stasis bar (±X dominant)
    Fulmen = 3,   // Multi-turn zig-zag lightning bolt (>= 2 turns)
    Sanguis = 4,  // Closed crimson loop / ring
};

inline constexpr std::string_view runeElementName(RuneElement r) noexcept {
    switch (r) {
        case RuneElement::None:    return "none";
        case RuneElement::Ignis:   return "ignis";
        case RuneElement::Vespera: return "vespera";
        case RuneElement::Fulmen:  return "fulmen";
        case RuneElement::Sanguis: return "sanguis";
    }
    return "unknown";
}

enum class AlchemyReaction : uint8_t {
    None = 0,
    CorrosiveNova = 1,   // Bile + Ignis
    ChainLightning = 2,  // Aether + Fulmen
    StasisShatter = 3,   // Heavy + Vespera
    IchorSiphon = 4,     // Sanguis (standalone or with Cinder/Plain/any)
};

inline constexpr std::string_view alchemyReactionName(AlchemyReaction r) noexcept {
    switch (r) {
        case AlchemyReaction::None:           return "none";
        case AlchemyReaction::CorrosiveNova:  return "corrosive_nova";
        case AlchemyReaction::ChainLightning: return "chain_lightning";
        case AlchemyReaction::StasisShatter:  return "stasis_shatter";
        case AlchemyReaction::IchorSiphon:    return "ichor_siphon";
    }
    return "unknown";
}

inline constexpr AlchemyReaction resolveAlchemyReaction(
    std::optional<vesper::Ammo> ammo, RuneElement rune) noexcept {
    if (rune == RuneElement::Sanguis) {
        return AlchemyReaction::IchorSiphon;
    }
    if (!ammo) return AlchemyReaction::None;
    if (*ammo == vesper::Ammo::Bile && rune == RuneElement::Ignis) {
        return AlchemyReaction::CorrosiveNova;
    }
    if (*ammo == vesper::Ammo::Aether && rune == RuneElement::Fulmen) {
        return AlchemyReaction::ChainLightning;
    }
    if (*ammo == vesper::Ammo::Heavy && rune == RuneElement::Vespera) {
        return AlchemyReaction::StasisShatter;
    }
    return AlchemyReaction::None;
}

inline constexpr vesper::Ammo nextAmmo(vesper::Ammo current) noexcept {
    const size_t idx = (static_cast<size_t>(current) + 1u) % vesper::loads.size();
    return static_cast<vesper::Ammo>(idx);
}

// ---------------------------------------------------------------------------
// 2. Full 24-Weapon Elemental Affinity & Rune-Imbue Synergy Table
// ---------------------------------------------------------------------------

struct WeaponAlchemyProfile {
    uint8_t weapon_index;
    RuneElement preferred_rune;
    vesper::Ammo preferred_ammo;
    float resonance_mult;      // Applied when imbued with preferred_rune or detonating synergy
    float imbue_duration_s;
    std::string_view synergy_tag;
};

inline constexpr std::array<WeaponAlchemyProfile, kRosterCount> kWeaponAlchemy24{{
    // 6 Swords (0..5)
    {0,  RuneElement::Ignis,   vesper::Ammo::Bile,   1.30f, 8.5f, "cauterize_thrust"},
    {1,  RuneElement::Ignis,   vesper::Ammo::Cinder, 1.25f, 9.0f, "censer_inferno"},
    {2,  RuneElement::Sanguis, vesper::Ammo::Bile,   1.32f, 8.0f, "crescent_siphon"},
    {3,  RuneElement::Fulmen,  vesper::Ammo::Aether, 1.24f, 8.5f, "voltaic_sabre"},
    {4,  RuneElement::Sanguis, vesper::Ammo::Cinder, 1.35f, 8.0f, "serrated_ichor"},
    {5,  RuneElement::Vespera, vesper::Ammo::Heavy,  1.28f, 9.5f, "stasis_parry_shard"},

    // 6 Polearms (6..11)
    {6,  RuneElement::Fulmen,  vesper::Ammo::Aether, 1.26f, 9.0f, "spire_conductor"},
    {7,  RuneElement::Sanguis, vesper::Ammo::Bile,   1.30f, 8.5f, "tithe_reap_siphon"},
    {8,  RuneElement::Vespera, vesper::Ammo::Heavy,  1.32f, 9.5f, "stasis_gyre"},
    {9,  RuneElement::Ignis,   vesper::Ammo::Bile,   1.28f, 8.5f, "crook_corrosive_arc"},
    {10, RuneElement::Vespera, vesper::Ammo::Heavy,  1.38f, 8.0f, "abbot_shatter_cleave"},
    {11, RuneElement::Ignis,   vesper::Ammo::Cinder, 1.30f, 8.5f, "chisel_slag_pierce"},

    // 6 Pistols (12..17)
    {12, RuneElement::Ignis,   vesper::Ammo::Bile,   1.25f, 8.5f, "knuckle_nova_six"},
    {13, RuneElement::Fulmen,  vesper::Ammo::Aether, 1.22f, 9.0f, "drum_arc_cadence"},
    {14, RuneElement::Vespera, vesper::Ammo::Heavy,  1.40f, 8.0f, "quad_stasis_magnum"},
    {15, RuneElement::Fulmen,  vesper::Ammo::Aether, 1.34f, 8.5f, "azimuth_rail_spark"},
    {16, RuneElement::Ignis,   vesper::Ammo::Bile,   1.32f, 8.5f, "soot_corrosive_bloom"},
    {17, RuneElement::Sanguis, vesper::Ammo::Plain,  1.24f, 9.5f, "bellows_crimson_fan"},

    // 6 Lever-Action Rifles (18..23)
    {18, RuneElement::Ignis,   vesper::Ammo::Bile,   1.35f, 9.0f, "choir_corrosive_blast"},
    {19, RuneElement::Vespera, vesper::Ammo::Heavy,  1.38f, 9.5f, "lodestone_shatter"},
    {20, RuneElement::Ignis,   vesper::Ammo::Cinder, 1.36f, 8.5f, "comet_thermal_volley"},
    {21, RuneElement::Fulmen,  vesper::Ammo::Aether, 1.40f, 9.0f, "oracle_arc_rail"},
    {22, RuneElement::Sanguis, vesper::Ammo::Plain,  1.26f, 9.0f, "rook_siphon_carbine"},
    {23, RuneElement::Vespera, vesper::Ammo::Heavy,  1.34f, 9.0f, "triune_stasis_harpoon"},
}};

inline constexpr const WeaponAlchemyProfile& weaponAlchemyProfile(size_t weapon_index) {
    return kWeaponAlchemy24.at(weapon_index);
}

// ---------------------------------------------------------------------------
// 3. 3D 6DoF Free-Hand Rune Tracer (Tracking-Aware & frameChange-Invariant)
// ---------------------------------------------------------------------------

struct RuneTracer {
    static constexpr float kHapticStrokeStepM = 0.045f;
    static constexpr float kMinPointDistM     = 0.010f;

    bool active = false;
    hands::Side hand = hands::Side::Left;
    std::vector<iron::Vec3> points{};
    float path_length_m = 0.f;
    float last_haptic_path_m = 0.f;
    RuneElement recognized = RuneElement::None;
    bool complete_haptic_emitted = false;
    float speed_mult = 1.f; // 1.25f inside Floor Ward Circle, 1.0f outside

    void reset() noexcept {
        active = false;
        points.clear();
        path_length_m = 0.f;
        last_haptic_path_m = 0.f;
        recognized = RuneElement::None;
        complete_haptic_emitted = false;
        speed_mult = 1.f;
    }

    // Reframe stored STAGE points across room transitions so stage motion
    // cannot distort a stroke or generate a false rune.
    void reframe(const hands::Pose& stage_delta) noexcept {
        for (auto& pt : points) {
            pt = hands::apply(stage_delta, pt);
        }
    }

    void begin(hands::Side side, iron::Vec3 start_pos, float ward_speed_mult) {
        reset();
        active = true;
        hand = side;
        speed_mult = ward_speed_mult;
        points.push_back(start_pos);
    }

    // Returns true if a rune_stroke haptic pulse should be emitted this tick.
    bool appendSample(iron::Vec3 pos, const hands::Pose& head, float ward_speed_mult) {
        if (!active) return false;
        speed_mult = std::max(speed_mult, ward_speed_mult);
        if (points.empty()) {
            points.push_back(pos);
            return false;
        }
        const float seg = iron::length(pos - points.back());
        if (seg < kMinPointDistM) return false;

        points.push_back(pos);
        path_length_m += seg;
        recognized = classify(head);

        if (path_length_m - last_haptic_path_m >= kHapticStrokeStepM) {
            last_haptic_path_m = path_length_m;
            return true;
        }
        return false;
    }

    RuneElement classify(const hands::Pose& head) const noexcept {
        if (points.size() < 3) return RuneElement::None;

        const float yaw = TrackingVolume::headYaw(head);
        const iron::Quaternion inv_yaw = hands::inverse(iron::angles(yaw));

        const iron::Vec3 origin = points.front();
        float min_x = 0.f, max_x = 0.f;
        float min_y = 0.f, max_y = 0.f;

        int turns = 0;
        iron::Vec3 last_seg_dir{};
        bool has_seg_dir = false;
        iron::Vec3 last_turn_anchor = origin;

        for (size_t i = 1; i < points.size(); ++i) {
            const iron::Vec3 loc = iron::rotate(inv_yaw, points[i] - origin);
            min_x = std::min(min_x, loc.x);
            max_x = std::max(max_x, loc.x);
            min_y = std::min(min_y, loc.y);
            max_y = std::max(max_y, loc.y);

            const iron::Vec3 step = iron::rotate(inv_yaw, points[i] - last_turn_anchor);
            const float step_len = std::hypot(step.x, step.y);
            if (step_len >= 0.030f) {
                const iron::Vec3 dir{step.x / step_len, step.y / step_len, 0.f};
                if (has_seg_dir) {
                    const float d = iron::dot(last_seg_dir, dir);
                    if (d < 0.45f) {
                        ++turns;
                        last_seg_dir = dir;
                    }
                } else {
                    last_seg_dir = dir;
                    has_seg_dir = true;
                }
                last_turn_anchor = points[i];
            }
        }

        const iron::Vec3 net = iron::rotate(inv_yaw, points.back() - origin);
        const float net_len = iron::length(net);
        const float eff_path = path_length_m * speed_mult;
        const float eff_net = net_len * speed_mult;
        const float span_x = (max_x - min_x) * speed_mult;
        const float span_y = (max_y - min_y) * speed_mult;

        // 1. Sanguis: Closed circular/diamond loop returning near origin.
        if (eff_path >= 0.36f && span_x >= 0.12f && span_y >= 0.12f &&
            net_len <= std::max(0.11f, path_length_m * 0.30f)) {
            return RuneElement::Sanguis;
        }

        // 2. Fulmen: Multi-turn zig-zag bolt with net forward/vertical progression.
        if (turns >= 2 && eff_path >= 0.28f && eff_net >= 0.10f) {
            return RuneElement::Fulmen;
        }

        // 3. Ignis: Dominant upward flame stroke (+Y).
        if (net.y * speed_mult >= 0.15f &&
            net.y >= std::abs(net.x) * 1.15f &&
            net.y >= std::abs(net.z) * 1.15f) {
            return RuneElement::Ignis;
        }

        // 4. Vespera: Dominant horizontal stasis ward bar (±X).
        if (std::abs(net.x) * speed_mult >= 0.15f &&
            std::abs(net.x) >= std::abs(net.y) * 1.15f &&
            std::abs(net.x) >= std::abs(net.z) * 1.15f) {
            return RuneElement::Vespera;
        }

        return RuneElement::None;
    }
};

// ---------------------------------------------------------------------------
// 4. Weapon State: Pistol Cylinder, Lever Rifle, Weapon Imbue
// ---------------------------------------------------------------------------

struct PistolCylinderState {
    int capacity = 6;
    int index = 0;
    bool head_ahead = false;
    bool open = false;
    std::vector<std::optional<vesper::Ammo>> chambers{};
    bool free_riposte_ready = false;
    vesper::Ammo riposte_ammo = vesper::Ammo::Aether;

    void configure(int cap, vesper::Ammo fill_ammo = vesper::Ammo::Plain) {
        capacity = std::max(1, cap);
        index = 0;
        head_ahead = false;
        open = false;
        chambers.assign(static_cast<size_t>(capacity), fill_ammo);
        free_riposte_ready = false;
        riposte_ammo = fill_ammo;
    }

    int headSlot() const noexcept {
        return vesper::vr::pistol::headSlot(index, head_ahead, capacity);
    }

    int loadedCount() const noexcept {
        int n = 0;
        for (const auto& c : chambers) {
            if (c.has_value()) ++n;
        }
        return n;
    }

    int nextLoadSlot() const noexcept {
        return vesper::vr::pistol::loadSlot(index, head_ahead, loadedCount(), capacity);
    }

    // Preserves all loaded rounds in their exact physical chambers.
    void setOpen(bool is_open) noexcept { open = is_open; }

    bool loadRound(vesper::Ammo ammo) noexcept {
        if (loadedCount() >= capacity) return false;
        int slot = nextLoadSlot();
        if (chambers[static_cast<size_t>(slot)].has_value()) {
            // Fallback scan for any empty physical chamber.
            slot = -1;
            for (int i = 0; i < capacity; ++i) {
                const int s = (headSlot() + i) % capacity;
                if (!chambers[static_cast<size_t>(s)].has_value()) {
                    slot = s;
                    break;
                }
            }
            if (slot < 0) return false;
        }
        chambers[static_cast<size_t>(slot)] = ammo;
        return true;
    }

    // Catching an enemy bolt chambers +1 round and charges a free Riposte.
    bool catchBolt(vesper::Ammo ammo) noexcept {
        (void)loadRound(ammo);
        free_riposte_ready = true;
        riposte_ammo = ammo;
        return true;
    }

    struct FireResult {
        bool fired = false;
        bool was_free_riposte = false;
        vesper::Ammo ammo = vesper::Ammo::Plain;
    };

    FireResult fire() noexcept {
        if (open) return {};
        if (free_riposte_ready) {
            free_riposte_ready = false;
            return {true, true, riposte_ammo};
        }
        const int slot = headSlot();
        if (slot < 0 || slot >= capacity) return {};
        auto& chamber = chambers[static_cast<size_t>(slot)];
        if (!chamber.has_value()) {
            index = (index + 1) % capacity;
            return {};
        }
        const vesper::Ammo fired_ammo = *chamber;
        chamber.reset();
        index = (index + 1) % capacity;
        return {true, false, fired_ammo};
    }
};

struct RifleState {
    int capacity = 5;
    std::vector<vesper::Ammo> magazine{};
    bool chambered = true;
    vesper::Ammo chamber_ammo = vesper::Ammo::Plain;
    bool trigger_release_required = false;
    vesper::vr::RifleLeverGesture lever_gesture{};

    void configure(int cap, vesper::Ammo fill_ammo = vesper::Ammo::Plain) {
        capacity = std::max(1, cap);
        magazine.assign(static_cast<size_t>(std::max(0, capacity - 1)), fill_ammo);
        chambered = true;
        chamber_ammo = fill_ammo;
        trigger_release_required = false;
        lever_gesture = {};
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

struct WeaponImbue {
    RuneElement element = RuneElement::None;
    float remaining_s = 0.f;
    int charges = 0;

    bool active() const noexcept {
        return element != RuneElement::None && remaining_s > 0.f && charges > 0;
    }

    void apply(RuneElement elem, float duration_s, int num_charges = 4) noexcept {
        element = elem;
        remaining_s = duration_s;
        charges = num_charges;
    }

    void tick(float dt) noexcept {
        if (!active()) return;
        remaining_s -= dt;
        if (remaining_s <= 0.f) {
            element = RuneElement::None;
            remaining_s = 0.f;
            charges = 0;
        }
    }

    RuneElement consumeCharge() noexcept {
        if (!active()) return RuneElement::None;
        const RuneElement e = element;
        --charges;
        if (charges <= 0) {
            element = RuneElement::None;
            remaining_s = 0.f;
            charges = 0;
        }
        return e;
    }
};

// ---------------------------------------------------------------------------
// 5. Enemies, Projectiles, Floor Ward Circle, Events & Telemetry
// ---------------------------------------------------------------------------

struct Enemy {
    int id = 0;
    std::string archetype = "ward_husk";
    iron::Vec3 pos{0.f, 0.f, -2.0f};
    float hp = 260.f;
    float max_hp = 260.f;
    float guard = 100.f;
    float max_guard = 100.f;
    bool alive = true;

    // Melee tell state (for sword parry & physical evade)
    bool melee_tell_active = false;
    float melee_tell_remaining_s = 0.f;
    float melee_damage = 18.f;

    // Stagger / stasis window
    float stagger_s = 0.f;

    // Elemental / Ammo primes for Alchemy Detonation
    std::optional<vesper::Ammo> ammo_prime{};
    float ammo_prime_s = 0.f;
    RuneElement rune_prime = RuneElement::None;
    float rune_prime_s = 0.f;

    void tick(float dt) noexcept {
        if (!alive) return;
        if (stagger_s > 0.f) stagger_s = std::max(0.f, stagger_s - dt);
        if (ammo_prime_s > 0.f) {
            ammo_prime_s = std::max(0.f, ammo_prime_s - dt);
            if (ammo_prime_s <= 0.f) ammo_prime.reset();
        }
        if (rune_prime_s > 0.f) {
            rune_prime_s = std::max(0.f, rune_prime_s - dt);
            if (rune_prime_s <= 0.f) rune_prime = RuneElement::None;
        }
    }
};

struct EnemyBolt {
    int id = 0;
    iron::Vec3 pos{};
    iron::Vec3 prev_pos{};
    iron::Vec3 vel{};
    float radius = 0.14f;
    float damage = 14.f;
    bool marked_catchable = true;
    bool active = true;
    bool reflected = false;
    vesper::Ammo ammo_type = vesper::Ammo::Aether;
};

struct FloorWardCircle {
    iron::Vec3 center_xz{0.f, 0.f, 0.f};
    float radius_m = 0.42f;
    bool anchored = false;
    bool player_inside = false;

    static constexpr float kInsideRuneSpeedMult = 1.25f;
    static constexpr float kInsideResonanceMult = 1.25f;

    void anchorAt(iron::Vec3 feet_pos) noexcept {
        center_xz = {feet_pos.x, 0.f, feet_pos.z};
        anchored = true;
        player_inside = true;
    }

    bool updatePlayerFeet(iron::Vec3 head_stage_pos) noexcept {
        if (!anchored) {
            anchorAt(head_stage_pos);
        }
        const float dist = std::hypot(head_stage_pos.x - center_xz.x,
                                      head_stage_pos.z - center_xz.z);
        player_inside = (dist <= radius_m);
        return player_inside;
    }

    float runeSpeedMult() const noexcept {
        return player_inside ? kInsideRuneSpeedMult : 1.0f;
    }

    float resonanceMult() const noexcept {
        return player_inside ? kInsideResonanceMult : 1.0f;
    }
};

struct CombatEvent {
    float time_s = 0.f;
    std::string tag{};
    int enemy_id = -1;
    int weapon_index = -1;
    RuneElement rune = RuneElement::None;
    AlchemyReaction alchemy = AlchemyReaction::None;
    float hp_damage = 0.f;
    float guard_damage = 0.f;
};

struct SimMetrics {
    int sword_cuts = 0;
    int sword_thrusts = 0;
    int sword_parries = 0;

    int pistol_shots = 0;
    int pistol_free_ripostes = 0;
    int pistol_bolt_catches = 0;
    int ammo_cycles = 0;

    int polearm_cuts = 0;
    int polearm_guard_sweeps = 0;
    float polearm_sweep_hp_damage = 0.f; // Must remain strictly 0.0f
    int polearm_spin_deflects = 0;
    int polearm_unbraced_rejections = 0;

    int rifle_shots = 0;
    int rifle_lever_cycles = 0;
    int rifle_unbraced_rejections = 0;
    int rifle_release_gate_rejections = 0;

    int runes_cast = 0;
    int weapons_imbued = 0;
    int affinity_synergies = 0;

    int alchemy_corrosive_nova = 0;
    int alchemy_chain_lightning = 0;
    int alchemy_stasis_shatter = 0;
    int alchemy_ichor_siphon = 0;

    int holster_swaps = 0;
    int physical_evades = 0;
    int player_hits_taken = 0;
    int tracking_lost_aborts = 0;
};

// ---------------------------------------------------------------------------
// 6. DualGrimoireGunFuSim
// ---------------------------------------------------------------------------

struct DualGrimoireGunFuSim {
    Quest3Rig q3{};
    PlayspaceLocomotion locomotion{};
    FloorWardCircle ward_circle{};
    RuneTracer rune_tracer{};

    std::array<PistolCylinderState, kRosterCount> pistols{};
    std::array<RifleState, kRosterCount> rifles{};
    std::array<WeaponImbue, kRosterCount> imbues{};
    std::array<bool, kRosterCount> weapon_used{};

    vesper::vr::PolearmSpin polearm_spin{};

    vesper::Ammo active_ammo = vesper::Ammo::Bile;
    float sim_time_s = 0.f;
    float player_hp = 100.f;
    float player_max_hp = 100.f;
    float evasion_iframe_s = 0.f;
    bool prev_evade_posture = false;
    float hitstop_s = 0.f;

    // Cooldowns to prevent single-motion multi-triggers on melee swings
    std::array<float, 2> melee_cooldown_s{0.f, 0.f};

    std::vector<Enemy> enemies{};
    std::vector<EnemyBolt> bolts{};
    std::vector<CombatEvent> events{};
    SimMetrics metrics{};

    DualGrimoireGunFuSim() {
        for (size_t i = 0; i < kRosterCount; ++i) {
            const auto& spec = kRoster24[i];
            if (spec.weapon_class == WeaponClass::Pistol) {
                pistols[i].configure(spec.capacity, active_ammo);
            } else if (spec.weapon_class == WeaponClass::Rifle) {
                rifles[i].configure(spec.capacity, active_ammo);
            }
        }
        // Default loadout: Right hand holds 1H Sword (hourhand_rapier = 0),
        // Left hand is FREE for 3D 6DoF rune tracing!
        // Tracked Q3 Holsters: LeftHip=Pistol(12), RightHip=Sword(0),
        // ChestLeft=Polearm(6), ChestRight=Rifle(18).
        q3.equipWeapon(hands::Side::Right, 0);
        q3.equipWeapon(hands::Side::Left, -1);
        q3.setHolsterWeapon(Q3HolsterSlot::LeftHip, 12);
        q3.setHolsterWeapon(Q3HolsterSlot::RightHip, 3);
        q3.setHolsterWeapon(Q3HolsterSlot::ChestLeft, 6);
        q3.setHolsterWeapon(Q3HolsterSlot::ChestRight, 18);
    }

    bool configurePlayspace(const PhysicalRoom& room,
                            dungeon::Playspace stage,
                            std::optional<iron::Vec3> start_head = std::nullopt,
                            float clearance = 0.12f) {
        const bool ok = locomotion.configure(room, stage, start_head, clearance);
        if (ok) {
            ward_circle.anchorAt(locomotion.head_stage_pos);
        }
        return ok;
    }

    void setNeutralAnchor(iron::Vec3 head_pos, float facing_yaw = 0.f) noexcept {
        locomotion.setNeutralAnchor(head_pos, facing_yaw);
        ward_circle.anchorAt(locomotion.head_stage_pos);
    }

    // Moves the STAGE origin (room transition) and reframes both Quest3Rig
    // and any in-progress 3D rune trace so zero false velocities or runes occur.
    hands::Pose setStagePose(const hands::Pose& next_stage_pose) noexcept {
        const auto delta = locomotion.setStagePose(next_stage_pose);
        rune_tracer.reframe(delta);
        return delta;
    }

    hands::Pose returnToStageAnchor() noexcept {
        const auto delta = locomotion.returnToStageAnchor();
        rune_tracer.reframe(delta);
        return delta;
    }

    void equipWeapon(hands::Side side, int weapon_index) noexcept {
        q3.equipWeapon(side, weapon_index);
        if (weapon_index >= 0 && weapon_index < static_cast<int>(kRosterCount)) {
            if (isTwoHanded(kRoster24[static_cast<size_t>(weapon_index)].weapon_class)) {
                q3.rig.primary_hand = side;
                // Two-handed weapons require the support hand to be empty to brace.
                const hands::Side other = (side == hands::Side::Right) ? hands::Side::Left : hands::Side::Right;
                q3.equipWeapon(other, -1);
            }
        }
    }

    size_t weaponsUsedCount() const noexcept {
        size_t n = 0;
        for (bool u : weapon_used) {
            if (u) ++n;
        }
        return n;
    }

    int addEnemy(Enemy e) {
        if (e.id <= 0) e.id = static_cast<int>(enemies.size()) + 1;
        enemies.push_back(std::move(e));
        return enemies.back().id;
    }

    int spawnBolt(EnemyBolt b) {
        if (b.id <= 0) b.id = static_cast<int>(bolts.size()) + 1;
        b.prev_pos = b.pos;
        bolts.push_back(b);
        return b.id;
    }

    // Helper: finds nearest living enemy to a 3D point within max_dist.
    Enemy* findNearestEnemy(iron::Vec3 pos, float max_dist_m) noexcept {
        Enemy* best = nullptr;
        float best_d = max_dist_m;
        for (auto& e : enemies) {
            if (!e.alive) continue;
            const float d = iron::length(e.pos - pos);
            if (d <= best_d) {
                best_d = d;
                best = &e;
            }
        }
        return best;
    }

    // Helper: finds best living enemy along a 6DoF aim ray within cone.
    Enemy* findAimedEnemy(iron::Vec3 origin, iron::Vec3 dir,
                          float max_range_m = 12.0f, float min_cos = 0.72f) noexcept {
        const iron::Vec3 unit_dir = iron::unit(dir, {0.f, 0.f, -1.f});
        Enemy* best = nullptr;
        float best_score = -1e9f;
        for (auto& e : enemies) {
            if (!e.alive) continue;
            // Aim toward enemy torso (y + 1.0 m)
            const iron::Vec3 target = {e.pos.x, e.pos.y + 1.0f, e.pos.z};
            const iron::Vec3 to = target - origin;
            const float dist = iron::length(to);
            if (dist < 0.05f || dist > max_range_m) continue;
            const float c = iron::dot(to * (1.f / dist), unit_dir);
            if (c < min_cos) continue;
            const float score = c * 10.f - dist * 0.25f;
            if (score > best_score) {
                best_score = score;
                best = &e;
            }
        }
        return best;
    }

    void recordEvent(std::string tag, int enemy_id, int weapon_index,
                     RuneElement rune, AlchemyReaction alchemy,
                     float hp_dmg, float guard_dmg) {
        events.push_back(CombatEvent{
            sim_time_s, std::move(tag), enemy_id, weapon_index, rune, alchemy, hp_dmg, guard_dmg});
    }

    void applyDamage(Enemy& target, float hp_dmg, float guard_dmg) noexcept {
        if (!target.alive) return;
        target.hp = std::max(0.f, target.hp - hp_dmg);
        target.guard = std::max(0.f, target.guard - guard_dmg);
        if (target.guard <= 0.f && guard_dmg > 0.f) {
            target.stagger_s = std::max(target.stagger_s, 1.25f);
        }
        if (target.hp <= 0.f) {
            target.alive = false;
        }
    }

    // Triggers an alchemical detonation on `target` when Ammo x Rune combine.
    AlchemyReaction triggerAlchemyIfMatched(Enemy& target,
                                            std::optional<vesper::Ammo> incoming_ammo,
                                            RuneElement incoming_rune,
                                            int weapon_index,
                                            hands::Side actor_hand) {
        const std::optional<vesper::Ammo> effective_ammo =
            incoming_ammo.has_value() ? incoming_ammo : target.ammo_prime;
        const RuneElement effective_rune =
            (incoming_rune != RuneElement::None) ? incoming_rune : target.rune_prime;

        const AlchemyReaction rx = resolveAlchemyReaction(effective_ammo, effective_rune);
        if (rx == AlchemyReaction::None) {
            // Prime the enemy with whichever half arrived.
            if (incoming_ammo.has_value()) {
                target.ammo_prime = incoming_ammo;
                target.ammo_prime_s = 6.0f;
            }
            if (incoming_rune != RuneElement::None) {
                target.rune_prime = incoming_rune;
                target.rune_prime_s = 6.0f;
            }
            return AlchemyReaction::None;
        }

        // Consume primes on detonation.
        target.ammo_prime.reset();
        target.ammo_prime_s = 0.f;
        target.rune_prime = RuneElement::None;
        target.rune_prime_s = 0.f;

        float mult = ward_circle.resonanceMult();
        if (weapon_index >= 0 && weapon_index < static_cast<int>(kRosterCount)) {
            const auto& prof = weaponAlchemyProfile(static_cast<size_t>(weapon_index));
            if (prof.preferred_rune == effective_rune ||
                (effective_ammo.has_value() && prof.preferred_ammo == *effective_ammo)) {
                mult *= prof.resonance_mult;
                ++metrics.affinity_synergies;
            }
        }

        switch (rx) {
            case AlchemyReaction::CorrosiveNova: {
                ++metrics.alchemy_corrosive_nova;
                const float primary_dmg = 55.f * mult;
                const float guard_melt = 45.f * mult;
                applyDamage(target, primary_dmg, guard_melt);
                // AoE splash within 2.6 m
                for (auto& other : enemies) {
                    if (!other.alive || other.id == target.id) continue;
                    if (iron::length(other.pos - target.pos) <= 2.6f) {
                        applyDamage(other, 32.f * mult, 28.f * mult);
                    }
                }
                q3.emitHaptic(actor_hand, 0.90f, 0.095f, 125.f, "alchemy_nova");
                hitstop_s = std::max(hitstop_s, 0.060f);
                recordEvent("+CORROSIVE NOVA", target.id, weapon_index,
                            effective_rune, rx, primary_dmg, guard_melt);
                break;
            }
            case AlchemyReaction::ChainLightning: {
                ++metrics.alchemy_chain_lightning;
                const float primary_dmg = 45.f * mult;
                applyDamage(target, primary_dmg, 24.f * mult);
                target.stagger_s = std::max(target.stagger_s, 1.1f);
                int chained = 0;
                for (auto& other : enemies) {
                    if (!other.alive || other.id == target.id) continue;
                    if (iron::length(other.pos - target.pos) <= 4.0f && chained < 2) {
                        applyDamage(other, 35.f * mult, 20.f * mult);
                        other.stagger_s = std::max(other.stagger_s, 0.9f);
                        ++chained;
                    }
                }
                q3.emitHaptic(actor_hand, 0.85f, 0.085f, 260.f, "alchemy_chain");
                hitstop_s = std::max(hitstop_s, 0.055f);
                recordEvent("+CHAIN LIGHTNING", target.id, weapon_index,
                            effective_rune, rx, primary_dmg, 24.f * mult);
                break;
            }
            case AlchemyReaction::StasisShatter: {
                ++metrics.alchemy_stasis_shatter;
                const float primary_dmg = 60.f * mult;
                const float guard_shatter = 55.f * mult;
                applyDamage(target, primary_dmg, guard_shatter);
                target.stagger_s = std::max(target.stagger_s, 1.8f);
                q3.emitHaptic(actor_hand, 0.95f, 0.100f, 155.f, "alchemy_shatter");
                hitstop_s = std::max(hitstop_s, 0.065f);
                recordEvent("+STASIS SHATTER", target.id, weapon_index,
                            effective_rune, rx, primary_dmg, guard_shatter);
                break;
            }
            case AlchemyReaction::IchorSiphon: {
                ++metrics.alchemy_ichor_siphon;
                const float primary_dmg = 30.f * mult;
                const float heal = 18.f * ward_circle.resonanceMult();
                applyDamage(target, primary_dmg, 12.f * mult);
                player_hp = std::min(player_max_hp, player_hp + heal);
                q3.emitHaptic(actor_hand, 0.75f, 0.090f, 130.f, "alchemy_siphon");
                recordEvent("+ICHOR SIPHON", target.id, weapon_index,
                            effective_rune, rx, primary_dmg, 12.f * mult);
                break;
            }
            case AlchemyReaction::None:
                break;
        }
        return rx;
    }

    // Quick-holster via B/Y into Quest 3 tracked Chest/Hip sling mounts.
    bool handleQuickHolster(hands::Side side) {
        if (!q3.trackingStatus(side).isUsable()) return false;
        // 1. Try physical proximity swap with nearest Q3 tracked holster first.
        if (q3.tryHolsterSwap(side, 0.34f)) {
            ++metrics.holster_swaps;
            // If a 2H weapon was drawn, clear the opposite hand so it can brace.
            const int eq = q3.hand(side).equipped_weapon;
            if (eq >= 0 && isTwoHanded(kRoster24[static_cast<size_t>(eq)].weapon_class)) {
                q3.rig.primary_hand = side;
                const hands::Side other = (side == hands::Side::Right) ? hands::Side::Left : hands::Side::Right;
                if (q3.hand(other).equipped_weapon >= 0) {
                    const Q3HolsterSlot fallback = (other == hands::Side::Left)
                                                       ? Q3HolsterSlot::LeftHip
                                                       : Q3HolsterSlot::RightHip;
                    std::swap(q3.hand(other).equipped_weapon,
                              q3.holster_weapons[static_cast<size_t>(fallback)]);
                }
            }
            return true;
        }

        // 2. Quick-sling toggle to Chest/Hip mount inside Quest 3's tracking cone.
        const Q3HolsterSlot target_slot =
            (side == hands::Side::Right) ? Q3HolsterSlot::ChestRight : Q3HolsterSlot::LeftHip;
        if (!q3.tracking.isInOpticalCone(q3.rig.head, q3.holsterWorldPos(target_slot))) {
            return false;
        }
        auto& h = q3.hand(side);
        auto& stored = q3.holster_weapons[static_cast<size_t>(target_slot)];
        if (h.equipped_weapon < 0 && stored < 0) return false;
        std::swap(h.equipped_weapon, stored);
        h.resetGestures();
        if (h.equipped_weapon >= 0 &&
            isTwoHanded(kRoster24[static_cast<size_t>(h.equipped_weapon)].weapon_class)) {
            q3.rig.primary_hand = side;
            const hands::Side other = (side == hands::Side::Right) ? hands::Side::Left : hands::Side::Right;
            if (q3.hand(other).equipped_weapon >= 0) {
                const Q3HolsterSlot hip = (other == hands::Side::Left)
                                              ? Q3HolsterSlot::LeftHip
                                              : Q3HolsterSlot::RightHip;
                std::swap(q3.hand(other).equipped_weapon,
                          q3.holster_weapons[static_cast<size_t>(hip)]);
            }
        }
        q3.haptics.emitHolsterSwap(side);
        ++metrics.holster_swaps;
        return true;
    }

    // Main simulation step (fixed dt, e.g. 1/90s or 1/60s).
    void step(float dt,
              const hands::Pose& raw_head_stage,
              const TouchPlusInput& left_in,
              const TouchPlusInput& right_in,
              const hands::Pose& stage_frame_change = {}) {
        if (dt <= 1e-6f) return;
        sim_time_s += dt;
        hitstop_s = std::max(0.f, hitstop_s - dt);
        evasion_iframe_s = std::max(0.f, evasion_iframe_s - dt);
        melee_cooldown_s[0] = std::max(0.f, melee_cooldown_s[0] - dt);
        melee_cooldown_s[1] = std::max(0.f, melee_cooldown_s[1] - dt);

        for (auto& imb : imbues) imb.tick(dt);
        for (auto& e : enemies) e.tick(dt);

        // 1. Real Playspace Locomotion & STAGE Floor Ward Circle
        locomotion.update(dt, raw_head_stage.p);
        const hands::Pose head_world{locomotion.headWorldPos(),
                                     iron::normalized(iron::compose(locomotion.stage_pose.q, raw_head_stage.q))};
        const bool was_inside_ward = ward_circle.player_inside;
        ward_circle.updatePlayerFeet(locomotion.head_stage_pos);

        // Physical evasion posture: lateral dodge lean (>= 16cm), stepping out
        // of the Floor Ward Circle, or physical crouch (head y <= 1.15m).
        const bool stepped_out = was_inside_ward && !ward_circle.player_inside;
        const bool evade_posture = locomotion.dodge_lean_active || locomotion.crouched || !ward_circle.player_inside;
        if (stepped_out || (evade_posture && !prev_evade_posture)) {
            evasion_iframe_s = std::max(evasion_iframe_s, 0.24f);
        }
        prev_evade_posture = evade_posture;

        // 2. Quest 3 Touch Plus 6DoF Rig Update (frameChange-invariant)
        q3.update(dt, head_world, left_in, right_in, stage_frame_change);

        // 3. Touch Plus Face Buttons: A/X cycles vesper::Ammo, B/Y quick-holsters
        for (hands::Side side : {hands::Side::Left, hands::Side::Right}) {
            if (q3.primaryPressedEdge(side)) {
                active_ammo = nextAmmo(active_ammo);
                ++metrics.ammo_cycles;
                q3.haptics.emitCylinderClick(side);
                recordEvent("+AMMO CYCLE", -1, q3.hand(side).equipped_weapon,
                            RuneElement::None, AlchemyReaction::None, 0.f, 0.f);
            }
            if (q3.secondaryPressedEdge(side)) {
                handleQuickHolster(side);
            }
        }

        // 4. Free-Hand 3D 6DoF Rune Tracing & Casting / Weapon Imbue
        updateFreeHandRunes();

        // 5. Weapons (Swords, Pistols, 2H Polearms, 2H Lever Rifles)
        updateWeapons(dt, head_world);

        // 6. Enemy Melee Tells & Bolts (Parry, Bolt-Catch, Spin-Deflect, Physical Evade)
        updateThreats(dt, head_world);
    }

private:
    void updateFreeHandRunes() {
        // Free hand = hand with equipped_weapon < 0 when not bracing a 2H weapon.
        if (q3.twoHandedBraced()) {
            if (rune_tracer.active) rune_tracer.reset();
            return;
        }

        for (hands::Side side : {hands::Side::Left, hands::Side::Right}) {
            const auto& h = q3.hand(side);
            if (h.equipped_weapon >= 0) continue;

            const auto& tstate = q3.touchState(side);
            const auto& track = q3.trackingStatus(side);

            if (tstate.triggerPressedEdge()) {
                if (track.isUsable()) {
                    rune_tracer.begin(side, h.pose.p, ward_circle.runeSpeedMult());
                } else {
                    ++metrics.tracking_lost_aborts;
                }
            } else if (rune_tracer.active && rune_tracer.hand == side) {
                if (!track.isUsable()) {
                    rune_tracer.reset();
                    ++metrics.tracking_lost_aborts;
                    continue;
                }
                if (tstate.triggerHeld()) {
                    const bool stroke_tick = rune_tracer.appendSample(
                        h.pose.p, q3.rig.head, ward_circle.runeSpeedMult());
                    if (stroke_tick) {
                        q3.emitHaptic(side, 0.25f, 0.018f, 220.f, "rune_stroke");
                    }
                    if (rune_tracer.recognized != RuneElement::None &&
                        !rune_tracer.complete_haptic_emitted) {
                        rune_tracer.complete_haptic_emitted = true;
                        q3.haptics.emitRuneComplete(side);
                    }
                } else if (tstate.triggerReleasedEdge() || !tstate.triggerHeld()) {
                    // Final sample before release
                    (void)rune_tracer.appendSample(h.pose.p, q3.rig.head, ward_circle.runeSpeedMult());
                    const RuneElement rune = rune_tracer.recognized;
                    if (rune != RuneElement::None) {
                        if (!rune_tracer.complete_haptic_emitted) {
                            q3.haptics.emitRuneComplete(side);
                        }
                        releaseRune(side, rune);
                    }
                    rune_tracer.reset();
                }
            }
        }
    }

    void releaseRune(hands::Side caster_side, RuneElement rune) {
        const hands::Side other_side =
            (caster_side == hands::Side::Left) ? hands::Side::Right : hands::Side::Left;
        const auto& caster_hand = q3.hand(caster_side);
        const auto& other_hand = q3.hand(other_side);

        // If free hand is within 0.32 m of an armed weapon hand -> IMBUE weapon!
        if (other_hand.equipped_weapon >= 0 &&
            iron::length(caster_hand.pose.p - other_hand.pose.p) <= 0.32f) {
            const int widx = other_hand.equipped_weapon;
            const auto& prof = weaponAlchemyProfile(static_cast<size_t>(widx));
            const float dur = prof.imbue_duration_s * ward_circle.resonanceMult();
            imbues[static_cast<size_t>(widx)].apply(rune, dur, 4);
            ++metrics.weapons_imbued;
            if (prof.preferred_rune == rune) {
                ++metrics.affinity_synergies;
            }
            q3.emitHaptic(other_side, 0.60f, 0.055f, 185.f, "weapon_imbue");
            recordEvent("+WEAPON IMBUE", -1, widx, rune, AlchemyReaction::None, 0.f, 0.f);
            return;
        }

        // Otherwise -> 6DoF aimed spell cast along free hand's forwardAxis()!
        ++metrics.runes_cast;
        Enemy* target = findAimedEnemy(caster_hand.pose.p, caster_hand.forwardAxis());
        if (!target) {
            target = findNearestEnemy(caster_hand.pose.p + caster_hand.forwardAxis() * 2.0f, 3.0f);
        }
        if (target) {
            const float base_spell_dmg = 22.f * ward_circle.resonanceMult();
            applyDamage(*target, base_spell_dmg, 10.f * ward_circle.resonanceMult());
            const auto rx = triggerAlchemyIfMatched(*target, std::nullopt, rune, -1, caster_side);
            recordEvent("+RUNE CAST", target->id, -1, rune, rx, base_spell_dmg, 10.f);
        } else {
            recordEvent("+RUNE CAST", -1, -1, rune, AlchemyReaction::None, 0.f, 0.f);
        }
    }

    void updateWeapons(float dt, const hands::Pose& head_world) {
        // Check if primary hand holds a 2H weapon (Polearm or Rifle)
        const hands::Side pside = q3.rig.primary_hand;
        const int pweapon = q3.hand(pside).equipped_weapon;
        if (pweapon >= 0 && isTwoHanded(kRoster24[static_cast<size_t>(pweapon)].weapon_class)) {
            const auto& spec = kRoster24[static_cast<size_t>(pweapon)];
            if (spec.weapon_class == WeaponClass::Polearm) {
                updatePolearm(dt, head_world, pside, pweapon, spec);
            } else if (spec.weapon_class == WeaponClass::Rifle) {
                updateRifle(dt, head_world, pside, pweapon, spec);
            }
            return;
        }

        // 1H Weapons (Swords & Pistols) on either hand
        for (hands::Side side : {hands::Side::Left, hands::Side::Right}) {
            const int widx = q3.hand(side).equipped_weapon;
            if (widx < 0) continue;
            const auto& spec = kRoster24[static_cast<size_t>(widx)];
            if (spec.weapon_class == WeaponClass::Sword) {
                updateSword(side, widx, spec);
            } else if (spec.weapon_class == WeaponClass::Pistol) {
                updatePistol(side, widx, spec);
            }
        }
    }

    void updateSword(hands::Side side, int widx, const WeaponSpec& spec) {
        auto& h = q3.hand(side);
        if (!h.tracked) return;
        const size_t sidx = static_cast<size_t>(side);
        if (melee_cooldown_s[sidx] > 0.f) return;

        // 1. Committed cut parry check against active melee tells or nearby bolts
        if (h.cut_qualified) {
            for (auto& e : enemies) {
                if (e.alive && e.melee_tell_active &&
                    e.melee_tell_remaining_s <= spec.parry_window_s + 0.05f &&
                    iron::length(e.pos - locomotion.headWorldPos()) <= 2.6f) {
                    e.melee_tell_active = false;
                    e.melee_tell_remaining_s = 0.f;
                    e.stagger_s = std::max(e.stagger_s, 1.5f);
                    weapon_used[static_cast<size_t>(widx)] = true;
                    ++metrics.sword_parries;
                    melee_cooldown_s[sidx] = 0.16f;
                    hitstop_s = std::max(hitstop_s, 0.065f);
                    q3.haptics.emitParryClang(side);
                    recordEvent("+PARRY", e.id, widx, RuneElement::None, AlchemyReaction::None, 0.f, 30.f);
                    applyDamage(e, 0.f, 30.f);
                    return;
                }
            }
            for (auto& b : bolts) {
                if (b.active && !b.reflected &&
                    iron::length(b.pos - h.pose.p) <= 0.65f) {
                    b.reflected = true;
                    b.vel = b.vel * -1.5f;
                    weapon_used[static_cast<size_t>(widx)] = true;
                    ++metrics.sword_parries;
                    melee_cooldown_s[sidx] = 0.16f;
                    hitstop_s = std::max(hitstop_s, 0.060f);
                    q3.haptics.emitParryClang(side);
                    recordEvent("+BOLT PARRY", -1, widx, RuneElement::None, AlchemyReaction::None, 0.f, 0.f);
                    return;
                }
            }
        }

        // 2. Deliberate Axial Thrust
        if (h.thrust_qualified) {
            weapon_used[static_cast<size_t>(widx)] = true;
            ++metrics.sword_thrusts;
            melee_cooldown_s[sidx] = 0.14f;
            if (Enemy* e = findNearestEnemy(h.pose.p + h.forwardAxis() * spec.length_m, 2.2f)) {
                const float trait_mult = (spec.per_weapon_trait == WeaponTrait::NeedleThrust) ? 1.35f : 1.15f;
                const RuneElement imb_rune = imbues[static_cast<size_t>(widx)].consumeCharge();
                float dmg = spec.base_damage * trait_mult;
                if (imb_rune != RuneElement::None) {
                    dmg *= ward_circle.resonanceMult();
                }
                applyDamage(*e, dmg, spec.guard_pressure);
                const auto rx = (imb_rune != RuneElement::None)
                                    ? triggerAlchemyIfMatched(*e, std::nullopt, imb_rune, widx, side)
                                    : AlchemyReaction::None;
                q3.emitHaptic(side, 0.55f, 0.040f, 190.f, "sword_thrust");
                recordEvent("+SWORD THRUST", e->id, widx, imb_rune, rx, dmg, spec.guard_pressure);
            }
            return;
        }

        // 3. Deliberate Cut
        if (h.cut_qualified) {
            weapon_used[static_cast<size_t>(widx)] = true;
            ++metrics.sword_cuts;
            melee_cooldown_s[sidx] = 0.14f;
            if (Enemy* e = findNearestEnemy(h.pose.p + h.forwardAxis() * spec.length_m, 2.2f)) {
                const RuneElement imb_rune = imbues[static_cast<size_t>(widx)].consumeCharge();
                float dmg = spec.base_damage;
                float gp = spec.guard_pressure;
                if (spec.per_weapon_trait == WeaponTrait::CrescentHook) gp *= 1.40f;
                if (imb_rune != RuneElement::None) dmg *= ward_circle.resonanceMult();
                applyDamage(*e, dmg, gp);
                const auto rx = (imb_rune != RuneElement::None)
                                    ? triggerAlchemyIfMatched(*e, std::nullopt, imb_rune, widx, side)
                                    : AlchemyReaction::None;
                q3.emitHaptic(side, 0.50f, 0.035f, 180.f, "sword_cut");
                recordEvent("+SWORD CUT", e->id, widx, imb_rune, rx, dmg, gp);
            }
        }
    }

    void updatePistol(hands::Side side, int widx, const WeaponSpec& spec) {
        auto& h = q3.hand(side);
        if (!h.tracked) return;
        auto& cyl = pistols[static_cast<size_t>(widx)];

        // Bolt-catch free Riposte: intercepting a marked bolt within 0.45 m
        for (auto& b : bolts) {
            if (b.active && !b.reflected && b.marked_catchable &&
                iron::length(b.pos - h.pose.p) <= 0.45f) {
                b.active = false;
                cyl.catchBolt(b.ammo_type);
                ++metrics.pistol_bolt_catches;
                q3.haptics.emitParryClang(side);
                recordEvent("+BOLT CATCH", -1, widx, RuneElement::None, AlchemyReaction::None, 0.f, 0.f);
            }
        }

        if (!q3.triggerPressedEdge(side)) return;
        const auto res = cyl.fire();
        if (!res.fired) return;

        weapon_used[static_cast<size_t>(widx)] = true;
        ++metrics.pistol_shots;
        if (res.was_free_riposte) {
            ++metrics.pistol_free_ripostes;
        }

        const RuneElement imb_rune = imbues[static_cast<size_t>(widx)].consumeCharge();
        Enemy* target = findAimedEnemy(h.pose.p, h.forwardAxis());
        if (!target) target = findNearestEnemy(h.pose.p + h.forwardAxis() * 2.5f, 4.0f);

        if (target) {
            float dmg = spec.base_damage * (res.was_free_riposte ? 1.50f : 1.0f);
            if (imb_rune != RuneElement::None) dmg *= ward_circle.resonanceMult();
            applyDamage(*target, dmg, spec.guard_pressure);
            const auto rx = triggerAlchemyIfMatched(*target, res.ammo, imb_rune, widx, side);
            q3.emitHaptic(side, res.was_free_riposte ? 0.85f : 0.60f, 0.040f, 210.f,
                          res.was_free_riposte ? "pistol_riposte" : "pistol_shot");
            recordEvent(res.was_free_riposte ? "+FREE RIPOSTE" : "+PISTOL SHOT",
                        target->id, widx, imb_rune, rx, dmg, spec.guard_pressure);
        } else {
            q3.emitHaptic(side, 0.55f, 0.035f, 210.f, "pistol_shot");
            recordEvent(res.was_free_riposte ? "+FREE RIPOSTE" : "+PISTOL SHOT",
                        -1, widx, imb_rune, AlchemyReaction::None, 0.f, 0.f);
        }
    }

    void updatePolearm(float dt, const hands::Pose& head_world,
                       hands::Side pside, int widx, const WeaponSpec& spec) {
        auto& prim = q3.hand(pside);
        auto& supp = q3.support();
        const size_t sidx = static_cast<size_t>(pside);

        if (!q3.twoHandedBraced()) {
            polearm_spin = {};
            if (prim.cut_qualified && melee_cooldown_s[sidx] <= 0.f) {
                ++metrics.polearm_unbraced_rejections;
                melee_cooldown_s[sidx] = 0.14f;
            }
            return;
        }

        const float yaw = TrackingVolume::headYaw(head_world);
        const bool sweep_completed =
            polearm_spin.step(dt, prim.pose.p, supp.pose.p, head_world, yaw, spec.length_m);

        // Mode 2: Broad around-body / overhead guard sweep -> STRICTLY 0.0 HP damage!
        if (sweep_completed) {
            weapon_used[static_cast<size_t>(widx)] = true;
            ++metrics.polearm_guard_sweeps;
            const RuneElement imb_rune = imbues[static_cast<size_t>(widx)].consumeCharge();
            for (auto& e : enemies) {
                if (!e.alive) continue;
                if (iron::length(e.pos - head_world.p) <= spec.length_m + 1.8f) {
                    const float guard_dmg = spec.guard_pressure * 1.45f;
                    // Strictly 0.0f HP damage on polearm guard sweep!
                    applyDamage(e, 0.0f, guard_dmg);
                    e.stagger_s = std::max(e.stagger_s, 1.4f);
                    if (imb_rune != RuneElement::None) {
                        e.rune_prime = imb_rune;
                        e.rune_prime_s = 6.0f;
                    }
                    recordEvent("+POLEARM GUARD SWEEP", e.id, widx, imb_rune,
                                AlchemyReaction::None, 0.0f, guard_dmg);
                }
            }
            q3.haptics.emitBoth(0.75f, 0.070f, 150.f, "polearm_sweep");
            hitstop_s = std::max(hitstop_s, 0.055f);
            return;
        }

        // Mode 3: Front pinwheel spin -> projectile-only deflection (handled in updateThreats)
        if (polearm_spin.shield) {
            weapon_used[static_cast<size_t>(widx)] = true;
            return;
        }

        // Mode 1: Long fluid cut (only when not winding a spin or shielding)
        if (!polearm_spin.winding && prim.cut_qualified && melee_cooldown_s[sidx] <= 0.f) {
            weapon_used[static_cast<size_t>(widx)] = true;
            ++metrics.polearm_cuts;
            melee_cooldown_s[sidx] = 0.18f;
            if (Enemy* e = findNearestEnemy(prim.pose.p + prim.forwardAxis() * spec.length_m, 2.8f)) {
                const RuneElement imb_rune = imbues[static_cast<size_t>(widx)].consumeCharge();
                float dmg = spec.base_damage;
                if (imb_rune != RuneElement::None) dmg *= ward_circle.resonanceMult();
                applyDamage(*e, dmg, spec.guard_pressure);
                const auto rx = (imb_rune != RuneElement::None)
                                    ? triggerAlchemyIfMatched(*e, std::nullopt, imb_rune, widx, pside)
                                    : AlchemyReaction::None;
                q3.haptics.emitBoth(0.65f, 0.045f, 165.f, "polearm_cut");
                recordEvent("+POLEARM CUT", e->id, widx, imb_rune, rx, dmg, spec.guard_pressure);
            }
        }
    }

    void updateRifle(float dt, const hands::Pose& head_world,
                     hands::Side pside, int widx, const WeaponSpec& spec) {
        auto& prim = q3.hand(pside);
        auto& r = rifles[static_cast<size_t>(widx)];
        const auto& tstate = q3.touchState(pside);

        // Mandatory trigger release gate resets once trigger is released.
        if (tstate.triggerReleasedEdge() || !tstate.triggerHeld()) {
            r.trigger_release_required = false;
        }

        // Must be strictly foregrip-braced (Grip on both hands).
        const auto brace = q3.bracePair();
        if (!brace) {
            r.lever_gesture = {};
            if (tstate.triggerPressedEdge()) {
                ++metrics.rifle_unbraced_rejections;
            }
            return;
        }

        // Trigger-held manual RifleLeverGesture when chamber is empty.
        if (tstate.triggerHeld() && !r.chambered) {
            const bool cycled = r.lever_gesture.sample(
                prim.pose, head_world.p, dt, true, false, brace, prim.pose.q);
            if (cycled && !r.magazine.empty()) {
                r.chamber_ammo = r.magazine.front();
                r.magazine.erase(r.magazine.begin());
                r.chambered = true;
                r.trigger_release_required = true; // Must release trigger before firing!
                ++metrics.rifle_lever_cycles;
                q3.haptics.emitLeverSnap(pside);
                recordEvent("+LEVER SNAP", -1, widx, RuneElement::None, AlchemyReaction::None, 0.f, 0.f);
            }
            return;
        }

        // Attempting to fire while release gate is still locked -> rejected.
        if (r.trigger_release_required) {
            if (tstate.triggerPressedEdge()) {
                ++metrics.rifle_release_gate_rejections;
            }
            return;
        }

        if (!tstate.triggerPressedEdge()) return;
        if (!r.chambered) return;

        // Fire chambered round!
        const vesper::Ammo fired_ammo = r.chamber_ammo;
        r.chambered = false;
        r.trigger_release_required = true;
        weapon_used[static_cast<size_t>(widx)] = true;
        ++metrics.rifle_shots;

        const RuneElement imb_rune = imbues[static_cast<size_t>(widx)].consumeCharge();
        const iron::Vec3 aim_dir = iron::unit(brace->second - brace->first, prim.forwardAxis());
        Enemy* target = findAimedEnemy(brace->second, aim_dir);
        if (!target) target = findNearestEnemy(brace->second + aim_dir * 3.0f, 5.0f);

        if (target) {
            float dmg = spec.base_damage;
            if (imb_rune != RuneElement::None) dmg *= ward_circle.resonanceMult();
            applyDamage(*target, dmg, spec.guard_pressure);
            const auto rx = triggerAlchemyIfMatched(*target, fired_ammo, imb_rune, widx, pside);
            q3.haptics.emitBoth(0.80f, 0.055f, 170.f, "rifle_shot");
            recordEvent("+RIFLE SHOT", target->id, widx, imb_rune, rx, dmg, spec.guard_pressure);
        } else {
            q3.haptics.emitBoth(0.75f, 0.050f, 170.f, "rifle_shot");
            recordEvent("+RIFLE SHOT", -1, widx, imb_rune, AlchemyReaction::None, 0.f, 0.f);
        }
    }

    void updateThreats(float dt, const hands::Pose& head_world) {
        // 1. Advance enemy melee tells
        for (auto& e : enemies) {
            if (!e.alive || !e.melee_tell_active) continue;
            e.melee_tell_remaining_s -= dt;
            if (e.melee_tell_remaining_s <= 0.f) {
                e.melee_tell_active = false;
                e.melee_tell_remaining_s = 0.f;
                if (evasion_iframe_s > 0.f || locomotion.dodge_lean_active || locomotion.crouched) {
                    ++metrics.physical_evades;
                    recordEvent("+EVADE", e.id, -1, RuneElement::None, AlchemyReaction::None, 0.f, 0.f);
                } else {
                    player_hp = std::max(0.f, player_hp - e.melee_damage);
                    ++metrics.player_hits_taken;
                }
            }
        }

        // 2. Advance enemy bolts (check PolearmSpin::shield projectile-only intercept & physical evade)
        for (auto& b : bolts) {
            if (!b.active) continue;
            b.prev_pos = b.pos;
            b.pos = b.pos + b.vel * dt;

            if (!b.reflected && polearm_spin.shield) {
                if (polearm_spin.intercept(b.prev_pos, b.pos, b.radius).has_value()) {
                    b.reflected = true;
                    b.vel = b.vel * -1.2f;
                    ++metrics.polearm_spin_deflects;
                    q3.haptics.emitParryClang(q3.rig.primary_hand, 0.75f);
                    recordEvent("+SPIN DEFLECT", -1, q3.primary().equipped_weapon,
                                RuneElement::None, AlchemyReaction::None, 0.0f, 0.0f);
                    continue;
                }
            }

            if (!b.reflected && iron::length(b.pos - head_world.p) <= 0.35f + b.radius) {
                b.active = false;
                if (evasion_iframe_s > 0.f || locomotion.dodge_lean_active || locomotion.crouched) {
                    ++metrics.physical_evades;
                    recordEvent("+EVADE", -1, -1, RuneElement::None, AlchemyReaction::None, 0.f, 0.f);
                } else {
                    player_hp = std::max(0.f, player_hp - b.damage);
                    ++metrics.player_hits_taken;
                }
            }
        }
    }
};

} // namespace vesper::vr::dual_grimoire_gunfu
