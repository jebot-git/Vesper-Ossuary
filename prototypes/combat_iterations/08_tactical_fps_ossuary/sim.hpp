// Iteration 08 — Ossuary Ballistics & Cover Peek
// True 6DoF VR FPS gunplay, iron-sight alignment, tactile pistol cylinder &
// lever-rifle reload loops, real playspace cover-peeking, and full 24-weapon
// Quest 3 Touch Plus simulation.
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

namespace vesper::vr::combat_iter::iter08 {

// ---------------------------------------------------------------------------
// 1. Per-Weapon Ballistic & CQB Profiles (All 24 kRoster24 Weapons)
// ---------------------------------------------------------------------------

struct BallisticProfile {
    uint8_t weapon_index = 0;
    float muzzle_speed_mps = 0.f;        // 0 for melee
    float recoil_kick_deg = 0.f;         // unbraced recoil added per shot
    float braced_recoil_scale = 1.0f;    // 0.35f for 2H braced Lever Rifles
    float sight_tol_deg = 4.5f;          // crisp iron-sight weak-point crit threshold
    float weakpoint_crit_mult = 2.0f;    // 2.0x headshot / weak-point crit
    int   braced_pierce_count = 1;       // Choir Lance targets pierced when braced
    float intercept_radius_m = 0.24f;    // Pistol interception disk / Sword deflect radius
    float quick_cycle_window_s = 0.95f;  // Lever Rifle +QUICK CYCLE window
    std::string_view fps_role{};
};

inline constexpr BallisticProfile ballisticProfileFor(size_t index) noexcept {
    switch (index) {
        // --- 6 Swords (0..5): CQB rush slash & bolt deflection ---
        case 0: return {0,  0.f,  0.f, 1.0f,  4.5f, 2.0f, 1, 0.28f, 0.f, "cqb_needle_deflect"};
        case 1: return {1,  0.f,  0.f, 1.0f,  4.5f, 2.0f, 1, 0.30f, 0.f, "cqb_taper_slash"};
        case 2: return {2,  0.f,  0.f, 1.0f,  4.5f, 2.0f, 1, 0.27f, 0.f, "cqb_guard_hook"};
        case 3: return {3,  0.f,  0.f, 1.0f,  4.5f, 2.0f, 1, 0.30f, 0.f, "cqb_sabre_parry"};
        case 4: return {4,  0.f,  0.f, 1.0f,  4.5f, 2.0f, 1, 0.26f, 0.f, "cqb_bleed_slash"};
        case 5: return {5,  0.f,  0.f, 1.0f,  4.5f, 2.0f, 1, 0.32f, 0.f, "cqb_quick_deflect"};

        // --- 6 Polearms (6..11): 2H 3-mode space-maker, ballistic pinwheel, cut finisher ---
        case 6:  return {6,  0.f, 0.f, 1.0f, 4.5f, 2.0f, 1, 0.45f, 0.f, "2h_reach_spacemaker"};
        case 7:  return {7,  0.f, 0.f, 1.0f, 4.5f, 2.0f, 1, 0.42f, 0.f, "2h_hook_guard_shatter"};
        case 8:  return {8,  0.f, 0.f, 1.0f, 4.5f, 2.0f, 1, 0.52f, 0.f, "2h_wide_pinwheel_shield"};
        case 9:  return {9,  0.f, 0.f, 1.0f, 4.5f, 2.0f, 1, 0.44f, 0.f, "2h_crook_knockback"};
        case 10: return {10, 0.f, 0.f, 1.0f, 4.5f, 2.0f, 1, 0.46f, 0.f, "2h_cleaver_finisher"};
        case 11: return {11, 0.f, 0.f, 1.0f, 4.5f, 2.0f, 1, 0.43f, 0.f, "2h_armor_chisel"};

        // --- 6 Pistols (12..17): 4/5/6/8/10/12 cylinders + interception-reload ---
        case 12: return {12, 24.f, 2.4f, 1.0f, 4.5f, 2.0f, 1, 0.32f, 0.f, "pistol_6rd_balanced_catch"};
        case 13: return {13, 23.f, 2.0f, 1.0f, 4.5f, 2.0f, 1, 0.28f, 0.f, "pistol_10rd_sustained_drum"};
        case 14: return {14, 28.f, 3.6f, 1.0f, 4.5f, 2.15f, 1, 0.30f, 0.f, "pistol_4rd_heavy_magnum"};
        case 15: return {15, 27.f, 2.2f, 1.0f, 5.2f, 2.20f, 1, 0.29f, 0.f, "pistol_5rd_precision_sight"};
        case 16: return {16, 22.f, 2.6f, 1.0f, 4.5f, 2.0f, 1, 0.31f, 0.f, "pistol_8rd_cqb_scatter"};
        case 17: return {17, 21.f, 1.8f, 1.0f, 4.5f, 2.0f, 1, 0.28f, 0.f, "pistol_12rd_rapid_fan"};

        // --- 6 Lever-Action Rifles (18..23): 2H brace 0.35x recoil + piercing Choir Lances ---
        case 18: return {18, 36.f, 5.4f, 0.35f, 4.5f, 2.0f,  2, 0.22f, 0.95f, "rifle_heavy_choir_lance"};
        case 19: return {19, 38.f, 4.6f, 0.35f, 4.5f, 2.0f,  2, 0.22f, 1.25f, "rifle_fast_lever_carbine"};
        case 20: return {20, 40.f, 6.0f, 0.35f, 4.5f, 2.10f, 2, 0.22f, 0.95f, "rifle_overcharge_breaker"};
        case 21: return {21, 46.f, 5.6f, 0.35f, 4.8f, 2.15f, 3, 0.22f, 1.00f, "rifle_rail_piercer"};
        case 22: return {22, 34.f, 4.0f, 0.35f, 4.5f, 2.0f,  2, 0.24f, 1.10f, "rifle_compact_cqb_carbine"};
        case 23: return {23, 44.f, 5.0f, 0.35f, 4.8f, 2.25f, 2, 0.22f, 1.00f, "rifle_harpoon_marksman"};
        default: break;
    }
    return {0, 0.f, 0.f, 1.0f, 4.5f, 2.0f, 1, 0.24f, 0.f, "unknown"};
}

// ---------------------------------------------------------------------------
// 2. Real Playspace Cover-Peek & Suppression Geometry
// ---------------------------------------------------------------------------

struct CoverGeometry {
    // 2 m dungeon stone jamb positioned directly ahead of the player's neutral anchor
    // (player starts at neutral x=0, z=0; peeking >= 16 cm laterally clears the jamb).
    float jamb_z_m = -1.05f;
    float jamb_half_width_m = 0.155f; // |lateral_disp| < 0.16 m is covered; >= 0.16 m peeks out
    float low_parapet_height_m = 1.22f; // crouch <= 1.15 m puts HMD behind stone parapet
};

struct CoverState {
    bool in_cover = false;
    bool jamb_covered = false;
    bool crouch_covered = false;
    bool peeking_out = false;
    int  peek_side = 0;            // -1 left peek, +1 right peek, 0 centered
    bool peek_crit_ready = false;
    float peek_crit_timer_s = 0.f;
};

// ---------------------------------------------------------------------------
// 3. Tactile Pistol Cylinder & Lever-Rifle Mechanical State
// ---------------------------------------------------------------------------

struct PistolCylinderState {
    static constexpr size_t kMaxChambers = 12;
    int capacity = 6;
    std::array<std::optional<vesper::Ammo>, kMaxChambers> chambers{};
    int cylinder_index = 0;
    bool head_ahead = false;
    bool cylinder_open = false;
    bool riposte_primed = false;
    float riposte_timer_s = 0.f;
    vesper::Ammo riposte_ammo = vesper::Ammo::Aether;
    int riposte_source_enemy = -1;
    float flick_cooldown_s = 0.f;

    void configure(int cap, vesper::Ammo initial_ammo = vesper::Ammo::Plain) noexcept {
        capacity = std::clamp(cap, 1, static_cast<int>(kMaxChambers));
        chambers.fill(std::nullopt);
        for (int i = 0; i < capacity; ++i) {
            chambers[static_cast<size_t>(i)] = initial_ammo;
        }
        cylinder_index = 0;
        head_ahead = false;
        cylinder_open = false;
        riposte_primed = false;
        riposte_timer_s = 0.f;
        riposte_source_enemy = -1;
        flick_cooldown_s = 0.f;
    }

    int loadedCount() const noexcept {
        int n = 0;
        for (int i = 0; i < capacity; ++i) {
            if (chambers[static_cast<size_t>(i)].has_value()) ++n;
        }
        return n;
    }

    int currentHeadSlot() const noexcept {
        return vesper::vr::pistol::headSlot(cylinder_index, head_ahead, capacity);
    }

    int nextLoadSlot() const noexcept {
        // Prefer the canonical vesper::vr::pistol::loadSlot if empty, else first empty chamber.
        const int canonical = vesper::vr::pistol::loadSlot(cylinder_index, head_ahead, loadedCount(), capacity);
        if (!chambers[static_cast<size_t>(canonical)].has_value()) {
            return canonical;
        }
        for (int offset = 0; offset < capacity; ++offset) {
            const int slot = (currentHeadSlot() + offset) % capacity;
            if (!chambers[static_cast<size_t>(slot)].has_value()) return slot;
        }
        return -1;
    }

    bool insertRound(vesper::Ammo ammo) noexcept {
        const int slot = nextLoadSlot();
        if (slot < 0) return false;
        chambers[static_cast<size_t>(slot)] = ammo;
        return true;
    }

    std::optional<vesper::Ammo> consumeBarrelRound() noexcept {
        const int slot = currentHeadSlot();
        auto round = chambers[static_cast<size_t>(slot)];
        if (round.has_value()) {
            chambers[static_cast<size_t>(slot)].reset();
            cylinder_index = (cylinder_index + 1) % capacity;
            return round;
        }
        // Advance cylinder to next loaded chamber if available
        for (int step = 1; step < capacity; ++step) {
            const int candidate = (slot + step) % capacity;
            if (chambers[static_cast<size_t>(candidate)].has_value()) {
                round = chambers[static_cast<size_t>(candidate)];
                chambers[static_cast<size_t>(candidate)].reset();
                cylinder_index = (candidate + 1) % capacity;
                return round;
            }
        }
        return std::nullopt;
    }
};

struct LeverRifleState {
    int capacity = 6;
    std::vector<vesper::Ammo> magazine{};
    std::optional<vesper::Ammo> chamber{};
    vesper::vr::RifleLeverGesture lever_gesture{};
    bool awaiting_trigger_release = false;
    float since_last_shot_s = 99.f;
    bool quick_cycle_primed = false;
    float quick_cycle_timer_s = 0.f;

    void configure(int cap, vesper::Ammo initial_ammo = vesper::Ammo::Plain) {
        capacity = std::clamp(cap, 1, 8);
        magazine.clear();
        chamber = initial_ammo;
        for (int i = 1; i < capacity; ++i) {
            magazine.push_back(initial_ammo);
        }
        lever_gesture = {};
        awaiting_trigger_release = false;
        since_last_shot_s = 99.f;
        quick_cycle_primed = false;
        quick_cycle_timer_s = 0.f;
    }

    int totalRounds() const noexcept {
        return static_cast<int>(magazine.size()) + (chamber.has_value() ? 1 : 0);
    }

    bool loadSidePort(vesper::Ammo ammo) {
        if (totalRounds() >= capacity) return false;
        magazine.push_back(ammo);
        return true;
    }

    bool cycleFromMagazine() {
        if (chamber.has_value() || magazine.empty()) return false;
        chamber = magazine.front();
        magazine.erase(magazine.begin());
        awaiting_trigger_release = true;
        return true;
    }
};

// ---------------------------------------------------------------------------
// 4. Sight Alignment, Enemies, Projectiles, Events & Stats
// ---------------------------------------------------------------------------

struct SightAlignment {
    int   target_enemy = -1;
    float aim_angle_deg = 180.f;
    float eye_line_deg = 180.f;
    float recoil_bloom_deg = 0.f;
    float sight_error_deg = 180.f;
    bool  weakpoint_locked = false;
};

enum class EnemyRole : uint8_t {
    Suppressor = 0,       // Reliquary Seraph: shielded danmaku suppressor
    ArmoredMarksman = 1,  // Kiru Sentinel: high-armor lane marksman
    Rusher = 2,           // Crest Stalker: CQB rusher
};

struct EnemyUnit {
    int id = 0;
    EnemyRole role = EnemyRole::Suppressor;
    std::string_view label{};
    iron::Vec3 pos{};
    iron::Vec3 base_pos{};
    float hp = 120.f;
    float max_hp = 120.f;
    float guard = 100.f;
    float max_guard = 100.f;
    float shield = 0.f;
    float max_shield = 0.f;
    float armor = 0.f;           // [0..0.6] physical mitigation unless Heavy / Choir Lance
    bool  staggered = false;
    float stagger_timer_s = 0.f;
    float cinder_burn_s = 0.f;
    float bile_weaken_s = 0.f;
    float hit_flash_s = 0.f;
    float weakpoint_height_m = 1.52f;
    float radius_m = 0.42f;

    bool alive() const noexcept { return hp > 0.f; }
    iron::Vec3 weakpointPos() const noexcept { return {pos.x, pos.y + weakpoint_height_m, pos.z}; }
    iron::Vec3 torsoPos() const noexcept { return {pos.x, pos.y + 1.05f, pos.z}; }
};

struct Projectile {
    bool active = false;
    bool from_player = false;
    bool marked_catchable = false;
    bool is_riposte = false;
    bool is_choir_lance = false;
    bool is_weakpoint_crit = false;
    bool is_peek_crit = false;
    bool is_quick_cycle = false;
    bool deflected = false;
    int  source_enemy = -1;
    int  pierce_remaining = 1;
    std::array<bool, 3> hit_enemies{false, false, false};
    vesper::Ammo ammo = vesper::Ammo::Plain;
    iron::Vec3 pos{};
    iron::Vec3 prev_pos{};
    iron::Vec3 vel{};
    float radius_m = 0.10f;
    float damage = 20.f;
    float guard_damage = 14.f;
    float lifetime_s = 0.f;
};

struct CombatEvent {
    float time_s = 0.f;
    std::string_view tag{};
    int enemy_id = -1;
    float value = 0.f;
};

struct SimStats {
    int shots_fired = 0;
    int weakpoint_crits = 0;
    int peek_crits = 0;
    int quick_cycles = 0;
    int choir_lance_pierces = 0;
    int pistol_rounds_loaded = 0;
    int rifle_rounds_loaded = 0;
    int cylinder_opens = 0;
    int interception_reloads = 0;
    int ivory_ripostes_fired = 0;
    int suppression_blocked_by_cover = 0;
    int player_hits_taken = 0;
    int sword_cuts = 0;
    int sword_deflects = 0;
    int polearm_fluid_cuts = 0;
    int polearm_guard_shatters = 0;
    int polearm_spin_deflects = 0;
    float cinder_dot_damage = 0.f;
    float aether_shield_stripped = 0.f;
};

// ---------------------------------------------------------------------------
// 5. Main Simulation: OssuaryBallisticsSim
// ---------------------------------------------------------------------------

struct OssuaryBallisticsSim {
    static constexpr float kBaseSightTolDeg      = 4.5f;
    static constexpr float kBracedRecoilScale    = 0.35f;
    static constexpr float kWeakpointCritMult    = 2.0f;
    static constexpr float kPeekCritMult         = 1.35f;
    static constexpr float kQuickCycleMult       = 1.25f;
    static constexpr float kPeekCritDurationS    = 1.40f;
    static constexpr float kRiposteDurationS     = 2.20f;
    static constexpr float kRecoilDecayDegPerS   = 11.0f;
    static constexpr float kSideFlickSpeedMps    = 1.15f;
    static constexpr float kPouchLoadDistM       = 0.30f;

    quest3::Quest3Rig q3{};
    PlayspaceLocomotion locomotion{};
    CoverGeometry cover_geom{};
    CoverState cover{};

    std::array<EnemyUnit, 3> enemies{};
    std::vector<Projectile> projectiles{};
    std::vector<CombatEvent> events{};
    SimStats stats{};

    // Per-hand firearm & recoil state
    std::array<PistolCylinderState, 2> pistols{};
    std::array<LeverRifleState, 2> rifles{};
    std::array<float, 2> recoil_bloom_deg{0.f, 0.f};
    std::array<SightAlignment, 2> sight{};
    std::array<vesper::Ammo, 2> selected_ammo{vesper::Ammo::Plain, vesper::Ammo::Plain};
    std::array<bool, 2> ammo_pouch_holding_round{false, false};

    // 2H Polearm strict 3-mode tracker
    vesper::vr::PolearmSpin polearm_spin{};

    float time_s = 0.f;
    float player_hp = 100.f;
    float player_max_hp = 100.f;
    float head_yaw_rad = 0.f;
    float hitstop_s = 0.f;

    // -----------------------------------------------------------------------
    // Setup & Equipment
    // -----------------------------------------------------------------------

    bool reset(const PhysicalRoom& room,
               dungeon::Playspace stage,
               iron::Vec3 start_head = {0.f, 1.66f, 0.f},
               float clearance = 0.12f) {
        q3 = {};
        locomotion = {};
        const bool ok = locomotion.configure(room, stage, start_head, clearance);
        locomotion.setNeutralAnchor(start_head, 0.f);
        cover = {};
        cover.in_cover = true;
        cover.jamb_covered = true;

        projectiles.clear();
        events.clear();
        stats = {};
        recoil_bloom_deg = {0.f, 0.f};
        sight = {};
        selected_ammo = {vesper::Ammo::Plain, vesper::Ammo::Plain};
        ammo_pouch_holding_round = {false, false};
        polearm_spin = {};
        time_s = 0.f;
        player_hp = 100.f;
        player_max_hp = 100.f;
        head_yaw_rad = 0.f;
        hitstop_s = 0.f;

        // Default 3-enemy tactical ossuary encounter
        enemies[0] = {0, EnemyRole::Suppressor, "Reliquary Seraph",
                      {0.0f, 0.f, -4.2f}, {0.0f, 0.f, -4.2f},
                      140.f, 140.f, 90.f, 90.f, 80.f, 80.f, 0.10f,
                      false, 0.f, 0.f, 0.f, 0.f, 1.56f, 0.44f};
        enemies[1] = {1, EnemyRole::ArmoredMarksman, "Kiru Sentinel",
                      {1.45f, 0.f, -4.8f}, {1.45f, 0.f, -4.8f},
                      160.f, 160.f, 110.f, 110.f, 0.f, 0.f, 0.55f,
                      false, 0.f, 0.f, 0.f, 0.f, 1.52f, 0.44f};
        enemies[2] = {2, EnemyRole::Rusher, "Crest Stalker",
                      {-1.10f, 0.f, -2.6f}, {-1.10f, 0.f, -2.6f},
                      110.f, 110.f, 85.f, 85.f, 0.f, 0.f, 0.15f,
                      false, 0.f, 0.f, 0.f, 0.f, 1.38f, 0.42f};

        // Default starting pair: Sainted Sabre (Left) + Grafting Knuckle 6-rd Pistol (Right)
        equipWeapon(hands::Side::Left, 3);
        equipWeapon(hands::Side::Right, 12);
        return ok;
    }

    void equipWeapon(hands::Side side, int weapon_index) {
        q3.equipWeapon(side, weapon_index);
        const size_t si = static_cast<size_t>(side);
        recoil_bloom_deg[si] = 0.f;
        ammo_pouch_holding_round[si] = false;
        if (weapon_index < 0 || weapon_index >= static_cast<int>(kRosterCount)) return;
        const auto& spec = kRoster24[static_cast<size_t>(weapon_index)];
        if (spec.weapon_class == WeaponClass::Pistol) {
            pistols[si].configure(spec.capacity, selected_ammo[si]);
        } else if (spec.weapon_class == WeaponClass::Rifle) {
            rifles[si].configure(spec.capacity, selected_ammo[si]);
            q3.rig.primary_hand = side;
        } else if (spec.weapon_class == WeaponClass::Polearm) {
            q3.rig.primary_hand = side;
            polearm_spin = {};
        }
    }

    void setAmmo(hands::Side side, vesper::Ammo ammo) noexcept {
        selected_ammo[static_cast<size_t>(side)] = ammo;
    }

    vesper::Ammo cycleAmmo(hands::Side side) {
        const size_t si = static_cast<size_t>(side);
        const auto next = static_cast<vesper::Ammo>((static_cast<int>(selected_ammo[si]) + 1) % 5);
        selected_ammo[si] = next;
        q3.haptics.emitCylinderClick(side, 0.6f);
        pushEvent("ammo_cycle", -1, static_cast<float>(static_cast<int>(next)));
        return next;
    }

    iron::Vec3 hipAmmoPouchWorldPos(hands::Side side) const noexcept {
        const iron::Vec3 local{side == hands::Side::Left ? -0.22f : 0.22f, -0.58f, -0.18f};
        return q3.rig.head.p + iron::rotate(iron::angles(head_yaw_rad), local);
    }

    // -----------------------------------------------------------------------
    // Tactile Reload Helpers (Direct + Physical Motion)
    // -----------------------------------------------------------------------

    bool togglePistolCylinder(hands::Side side) {
        const size_t si = static_cast<size_t>(side);
        const int wi = q3.hand(side).equipped_weapon;
        if (wi < 0 || kRoster24[static_cast<size_t>(wi)].weapon_class != WeaponClass::Pistol) {
            return false;
        }
        auto& cyl = pistols[si];
        cyl.cylinder_open = !cyl.cylinder_open;
        if (cyl.cylinder_open) {
            stats.cylinder_opens++;
            pushEvent("cylinder_open", -1, static_cast<float>(cyl.loadedCount()));
        } else {
            pushEvent("cylinder_close", -1, static_cast<float>(cyl.loadedCount()));
        }
        q3.haptics.emitCylinderClick(side, 1.0f);
        return true;
    }

    bool insertPistolRoundFromPouch(hands::Side pistol_side, hands::Side loader_side) {
        const size_t pi = static_cast<size_t>(pistol_side);
        const int wi = q3.hand(pistol_side).equipped_weapon;
        if (wi < 0 || kRoster24[static_cast<size_t>(wi)].weapon_class != WeaponClass::Pistol) {
            return false;
        }
        auto& cyl = pistols[pi];
        if (!cyl.cylinder_open) return false;
        if (!cyl.insertRound(selected_ammo[pi])) return false;
        stats.pistol_rounds_loaded++;
        q3.haptics.emitCylinderClick(pistol_side, 0.9f);
        q3.haptics.emitCylinderClick(loader_side, 0.7f);
        pushEvent("pistol_round_load", -1, static_cast<float>(cyl.loadedCount()));
        return true;
    }

    bool loadRifleSidePort(hands::Side rifle_side, hands::Side loader_side) {
        const size_t ri = static_cast<size_t>(rifle_side);
        const int wi = q3.hand(rifle_side).equipped_weapon;
        if (wi < 0 || kRoster24[static_cast<size_t>(wi)].weapon_class != WeaponClass::Rifle) {
            return false;
        }
        if (!rifles[ri].loadSidePort(selected_ammo[ri])) return false;
        stats.rifle_rounds_loaded++;
        q3.haptics.emitCylinderClick(rifle_side, 0.85f);
        q3.haptics.emitCylinderClick(loader_side, 0.65f);
        pushEvent("rifle_side_load", -1, static_cast<float>(rifles[ri].totalRounds()));
        return true;
    }

    // -----------------------------------------------------------------------
    // 6DoF Iron-Sight Alignment Computation
    // -----------------------------------------------------------------------

    SightAlignment computeSightAlignment(hands::Side side) const noexcept {
        SightAlignment out{};
        const size_t si = static_cast<size_t>(side);
        const auto& h = q3.hand(side);
        const int wi = h.equipped_weapon;
        if (wi < 0 || !isRanged(kRoster24[static_cast<size_t>(wi)].weapon_class)) {
            return out;
        }

        const auto prof = ballisticProfileFor(static_cast<size_t>(wi));
        const iron::Vec3 muzzle_pos = h.pose.p;
        const iron::Vec3 aim_dir = h.forwardAxis();
        const iron::Vec3 eye_pos = q3.rig.head.p;

        float best_err = 180.f;
        int best_enemy = -1;
        float best_aim_deg = 180.f;
        float best_eye_deg = 180.f;

        for (const auto& e : enemies) {
            if (!e.alive()) continue;
            const iron::Vec3 to_wp = e.weakpointPos() - muzzle_pos;
            const float dist = iron::length(to_wp);
            if (dist < 0.25f) continue;
            const iron::Vec3 wp_dir = to_wp * (1.f / dist);
            const float aim_cos = std::clamp(iron::dot(aim_dir, wp_dir), -1.f, 1.f);
            const float aim_deg = std::acos(aim_cos) * (180.f / iron::pi);

            // Eye-to-sight parallax angle: checks if iron sights are brought up along the eye line
            const iron::Vec3 eye_to_muzzle = iron::unit(muzzle_pos - eye_pos, aim_dir);
            const float eye_cos = std::clamp(iron::dot(eye_to_muzzle, aim_dir), -1.f, 1.f);
            const float eye_deg = std::acos(eye_cos) * (180.f / iron::pi);

            // Sight error blends direct muzzle bearing + subtle parallax contribution + live recoil bloom
            const float parallax_penalty = std::max(0.f, eye_deg - 12.f) * 0.15f;
            const float err = aim_deg + parallax_penalty + recoil_bloom_deg[si];
            if (err < best_err) {
                best_err = err;
                best_enemy = e.id;
                best_aim_deg = aim_deg;
                best_eye_deg = eye_deg;
            }
        }

        out.target_enemy = best_enemy;
        out.aim_angle_deg = best_aim_deg;
        out.eye_line_deg = best_eye_deg;
        out.recoil_bloom_deg = recoil_bloom_deg[si];
        out.sight_error_deg = best_err;
        out.weakpoint_locked = (best_enemy >= 0 && best_err <= prof.sight_tol_deg);
        return out;
    }

    // -----------------------------------------------------------------------
    // Enemy Volley & Rusher Spawning
    // -----------------------------------------------------------------------

    void spawnSuppressionBolt(int enemy_id, iron::Vec3 target_pos, float speed_mps,
                              vesper::Ammo ammo = vesper::Ammo::Aether,
                              bool marked_catchable = true, float damage = 14.f) {
        if (enemy_id < 0 || enemy_id >= static_cast<int>(enemies.size())) return;
        const auto& e = enemies[static_cast<size_t>(enemy_id)];
        if (!e.alive()) return;
        const iron::Vec3 origin = e.torsoPos() + iron::Vec3{0.f, 0.18f, 0.28f};
        const iron::Vec3 dir = iron::unit(target_pos - origin, {0.f, 0.f, 1.f});
        Projectile p{};
        p.active = true;
        p.from_player = false;
        p.marked_catchable = marked_catchable;
        p.source_enemy = enemy_id;
        p.ammo = ammo;
        p.pos = origin;
        p.prev_pos = origin;
        p.vel = dir * speed_mps;
        p.radius_m = 0.12f;
        p.damage = damage;
        p.lifetime_s = 0.f;
        projectiles.push_back(p);
    }

    // -----------------------------------------------------------------------
    // Core Simulation Step
    // -----------------------------------------------------------------------

    void stepWithStagePose(float dt,
                           const hands::Pose& next_stage_pose,
                           const hands::Pose& raw_head_stage_pose,
                           const quest3::TouchPlusInput& left_stage_in,
                           const quest3::TouchPlusInput& right_stage_in) {
        const hands::Pose frame_change = locomotion.setStagePose(next_stage_pose);
        stepInternal(dt, frame_change, raw_head_stage_pose, left_stage_in, right_stage_in);
    }

    void step(float dt,
              const hands::Pose& raw_head_stage_pose,
              const quest3::TouchPlusInput& left_stage_in,
              const quest3::TouchPlusInput& right_stage_in) {
        stepInternal(dt, {}, raw_head_stage_pose, left_stage_in, right_stage_in);
    }

private:
    void pushEvent(std::string_view tag, int enemy_id = -1, float value = 0.f) {
        events.push_back(CombatEvent{time_s, tag, enemy_id, value});
    }

    static float pointSegmentDistSq(iron::Vec3 p, iron::Vec3 a, iron::Vec3 b, float* out_t = nullptr) noexcept {
        const iron::Vec3 ab = b - a;
        const float ab_len2 = iron::dot(ab, ab);
        float t = 0.f;
        if (ab_len2 > 1e-8f) {
            t = std::clamp(iron::dot(p - a, ab) / ab_len2, 0.f, 1.f);
        }
        if (out_t) *out_t = t;
        const iron::Vec3 closest = a + ab * t;
        const iron::Vec3 d = p - closest;
        return iron::dot(d, d);
    }

    void updateCoverState(float dt) {
        const bool was_in_cover = cover.in_cover;
        const float abs_lat = std::abs(locomotion.lateral_displacement_m);
        cover.crouch_covered = locomotion.crouched; // <= 1.15 m behind 1.22 m stone parapet
        cover.jamb_covered = (abs_lat < PlayspaceLocomotion::kDodgeLeanMinM);
        cover.in_cover = cover.crouch_covered || cover.jamb_covered;

        cover.peeking_out = !cover.in_cover && (abs_lat >= PlayspaceLocomotion::kDodgeLeanMinM);
        cover.peek_side = cover.peeking_out ? (locomotion.lateral_displacement_m > 0.f ? 1 : -1) : 0;

        // Transitioning out of cover (lateral peek >= 16 cm or rising from crouch) arms +PEEK CRIT
        if (was_in_cover && !cover.in_cover) {
            cover.peek_crit_timer_s = kPeekCritDurationS;
            cover.peek_crit_ready = true;
            pushEvent("peek_out", -1, locomotion.lateral_displacement_m);
        } else if (cover.in_cover) {
            cover.peek_crit_timer_s = 0.f;
            cover.peek_crit_ready = false;
        } else if (cover.peek_crit_timer_s > 0.f) {
            cover.peek_crit_timer_s = std::max(0.f, cover.peek_crit_timer_s - dt);
            cover.peek_crit_ready = cover.peek_crit_timer_s > 0.f;
        }
    }

    void updateStatusEffects(float dt) {
        for (auto& e : enemies) {
            if (!e.alive()) continue;
            if (e.hit_flash_s > 0.f) e.hit_flash_s = std::max(0.f, e.hit_flash_s - dt);
            if (e.stagger_timer_s > 0.f) {
                e.stagger_timer_s = std::max(0.f, e.stagger_timer_s - dt);
                if (e.stagger_timer_s <= 0.f) e.staggered = false;
            }
            if (e.cinder_burn_s > 0.f) {
                const float tick = std::min(dt, e.cinder_burn_s);
                e.cinder_burn_s = std::max(0.f, e.cinder_burn_s - dt);
                const float dmg = 8.0f * tick;
                e.hp = std::max(0.f, e.hp - dmg);
                stats.cinder_dot_damage += dmg;
            }
            if (e.bile_weaken_s > 0.f) {
                e.bile_weaken_s = std::max(0.f, e.bile_weaken_s - dt);
            }
        }
    }

    void applyDamageToEnemy(EnemyUnit& e, float base_dmg, float guard_dmg,
                            vesper::Ammo ammo, bool is_choir_lance, bool is_weakpoint_crit,
                            bool is_peek_crit) {
        if (!e.alive()) return;
        float dmg = base_dmg;

        // Bile weaken amplifies all incoming damage by +30%
        if (e.bile_weaken_s > 0.f) {
            dmg *= 1.30f;
        }

        // Armor mitigation (Heavy ammo ignores 75% armor and deals 1.35x vs armored; Choir Lance ignores 50%)
        float effective_armor = e.armor;
        if (ammo == vesper::Ammo::Heavy) {
            effective_armor *= 0.25f;
            if (e.armor >= 0.25f) dmg *= 1.35f;
        } else if (is_choir_lance) {
            effective_armor *= 0.50f;
        }
        dmg *= (1.f - effective_armor);

        // Shield absorption (Aether deals 2.5x shield strip)
        if (e.shield > 0.f) {
            const float shield_mult = (ammo == vesper::Ammo::Aether) ? 2.5f : 1.0f;
            const float shield_hit = dmg * shield_mult;
            const float stripped = std::min(e.shield, shield_hit);
            e.shield -= stripped;
            if (ammo == vesper::Ammo::Aether) {
                stats.aether_shield_stripped += stripped;
                pushEvent("aether_shield_strip", e.id, stripped);
            }
            const float overflow = std::max(0.f, (shield_hit - stripped) / shield_mult);
            dmg = overflow;
        }

        // Apply ammo elemental statuses
        if (ammo == vesper::Ammo::Cinder) {
            e.cinder_burn_s = 3.5f;
            pushEvent("cinder_ignite", e.id, 3.5f);
        } else if (ammo == vesper::Ammo::Bile) {
            e.bile_weaken_s = 4.5f;
            pushEvent("bile_weaken", e.id, 4.5f);
        }

        e.hp = std::max(0.f, e.hp - dmg);
        e.guard = std::max(0.f, e.guard - guard_dmg);
        e.hit_flash_s = 0.14f;
        if (e.guard <= 0.f && !e.staggered) {
            e.staggered = true;
            e.stagger_timer_s = 2.0f;
            pushEvent("enemy_stagger", e.id, dmg);
        }
        if (is_weakpoint_crit) pushEvent("weakpoint_crit", e.id, dmg);
        if (is_peek_crit) pushEvent("peek_crit", e.id, dmg);
    }

    void firePistol(hands::Side side) {
        const size_t si = static_cast<size_t>(side);
        const auto& h = q3.hand(side);
        const int wi = h.equipped_weapon;
        if (wi < 0) return;
        const auto& spec = kRoster24[static_cast<size_t>(wi)];
        const auto prof = ballisticProfileFor(static_cast<size_t>(wi));
        auto& cyl = pistols[si];

        if (cyl.cylinder_open) return; // cannot fire with open cylinder

        bool using_riposte = false;
        vesper::Ammo round_ammo = selected_ammo[si];
        if (cyl.riposte_primed) {
            using_riposte = true;
            round_ammo = cyl.riposte_ammo;
            cyl.riposte_primed = false;
            cyl.riposte_timer_s = 0.f;
            stats.ivory_ripostes_fired++;
            pushEvent("ivory_riposte", cyl.riposte_source_enemy, 1.f);
        } else {
            const auto consumed = cyl.consumeBarrelRound();
            if (!consumed.has_value()) {
                q3.haptics.emitCylinderClick(side, 0.35f);
                pushEvent("dry_fire", -1, 0.f);
                return;
            }
            round_ammo = *consumed;
        }

        const auto& align = sight[si];
        const bool wp_crit = align.weakpoint_locked;
        const bool pk_crit = cover.peek_crit_ready;

        float dmg = spec.base_damage;
        if (using_riposte) dmg *= 1.50f;
        if (wp_crit) {
            dmg *= prof.weakpoint_crit_mult;
            stats.weakpoint_crits++;
        }
        if (pk_crit) {
            dmg *= kPeekCritMult;
            stats.peek_crits++;
            cover.peek_crit_ready = false;
            cover.peek_crit_timer_s = 0.f;
            q3.haptics.emit(side, 0.75f, 0.055f, 225.f, "peek_crit");
        }

        Projectile p{};
        p.active = true;
        p.from_player = true;
        p.is_riposte = using_riposte;
        p.is_weakpoint_crit = wp_crit;
        p.is_peek_crit = pk_crit;
        p.pierce_remaining = 1;
        p.ammo = round_ammo;
        p.pos = h.pose.p;
        p.prev_pos = h.pose.p;
        const float speed = using_riposte ? std::max(prof.muzzle_speed_mps, 30.f) : prof.muzzle_speed_mps;
        p.vel = h.forwardAxis() * speed;
        p.radius_m = 0.08f;
        p.damage = dmg;
        p.guard_damage = spec.guard_pressure;
        projectiles.push_back(p);

        stats.shots_fired++;
        recoil_bloom_deg[si] = std::min(18.f, recoil_bloom_deg[si] + prof.recoil_kick_deg);
        q3.haptics.emit(side, 0.72f, 0.045f, 165.f, "recoil_kick");
        pushEvent("pistol_fire", align.target_enemy, dmg);
    }

    void fireRifle(hands::Side side) {
        const size_t si = static_cast<size_t>(side);
        const auto& h = q3.hand(side);
        const int wi = h.equipped_weapon;
        if (wi < 0) return;
        const auto& spec = kRoster24[static_cast<size_t>(wi)];
        const auto prof = ballisticProfileFor(static_cast<size_t>(wi));
        auto& rf = rifles[si];

        if (rf.awaiting_trigger_release) {
            pushEvent("rifle_release_gate_blocked", -1, 0.f);
            return;
        }
        if (!rf.chamber.has_value()) {
            q3.haptics.emitCylinderClick(side, 0.35f);
            pushEvent("rifle_chamber_empty", -1, 0.f);
            return;
        }

        const vesper::Ammo round_ammo = *rf.chamber;
        rf.chamber.reset();
        rf.since_last_shot_s = 0.f;

        const bool braced = q3.twoHandedBraced();
        const auto& align = sight[si];
        const bool wp_crit = align.weakpoint_locked;
        const bool pk_crit = cover.peek_crit_ready;
        const bool qc_bonus = rf.quick_cycle_primed;

        float dmg = spec.base_damage;
        if (wp_crit) {
            dmg *= prof.weakpoint_crit_mult;
            stats.weakpoint_crits++;
        }
        if (pk_crit) {
            dmg *= kPeekCritMult;
            stats.peek_crits++;
            cover.peek_crit_ready = false;
            cover.peek_crit_timer_s = 0.f;
            q3.haptics.emit(side, 0.80f, 0.055f, 225.f, "peek_crit");
        }
        if (qc_bonus) {
            dmg *= kQuickCycleMult;
            rf.quick_cycle_primed = false;
            rf.quick_cycle_timer_s = 0.f;
            pushEvent("quick_cycle_shot", align.target_enemy, dmg);
        }

        Projectile p{};
        p.active = true;
        p.from_player = true;
        p.is_choir_lance = braced;
        p.is_weakpoint_crit = wp_crit;
        p.is_peek_crit = pk_crit;
        p.is_quick_cycle = qc_bonus;
        p.pierce_remaining = braced ? prof.braced_pierce_count : 1;
        p.ammo = round_ammo;
        p.pos = h.pose.p;
        p.prev_pos = h.pose.p;
        p.vel = h.forwardAxis() * (braced ? prof.muzzle_speed_mps * 1.15f : prof.muzzle_speed_mps);
        p.radius_m = braced ? 0.10f : 0.08f;
        p.damage = dmg;
        p.guard_damage = spec.guard_pressure * (braced ? 1.20f : 1.0f);
        projectiles.push_back(p);

        stats.shots_fired++;
        const float recoil_scale = braced ? prof.braced_recoil_scale : 1.0f;
        recoil_bloom_deg[si] = std::min(22.f, recoil_bloom_deg[si] + prof.recoil_kick_deg * recoil_scale);
        q3.haptics.emit(side, braced ? 0.65f : 0.92f, 0.055f, 145.f, "recoil_kick");
        pushEvent(braced ? "choir_lance_fire" : "rifle_fire", align.target_enemy, dmg);
    }

    void updateRangedHandling(float dt, hands::Side side) {
        const size_t si = static_cast<size_t>(side);
        const hands::Side other = (side == hands::Side::Right) ? hands::Side::Left : hands::Side::Right;
        const size_t oi = static_cast<size_t>(other);
        const auto& h = q3.hand(side);
        const int wi = h.equipped_weapon;
        if (wi < 0) return;
        const auto& spec = kRoster24[static_cast<size_t>(wi)];
        const auto prof = ballisticProfileFor(static_cast<size_t>(wi));

        // Decay recoil bloom
        recoil_bloom_deg[si] = std::max(0.f, recoil_bloom_deg[si] - kRecoilDecayDegPerS * dt);

        // A/X cycles all 5 vesper::Ammo
        if (isRanged(spec.weapon_class) && q3.primaryPressedEdge(side)) {
            cycleAmmo(side);
        }

        // Update 6DoF sight alignment
        sight[si] = computeSightAlignment(side);

        if (spec.weapon_class == WeaponClass::Pistol) {
            auto& cyl = pistols[si];
            if (cyl.flick_cooldown_s > 0.f) cyl.flick_cooldown_s = std::max(0.f, cyl.flick_cooldown_s - dt);
            if (cyl.riposte_primed) {
                cyl.riposte_timer_s = std::max(0.f, cyl.riposte_timer_s - dt);
                if (cyl.riposte_timer_s <= 0.f) cyl.riposte_primed = false;
            }

            // B/Y secondary button toggles cylinder latch (preserving loaded rounds)
            if (q3.secondaryPressedEdge(side)) {
                togglePistolCylinder(side);
            } else if (cyl.flick_cooldown_s <= 0.f) {
                // Sideways weapon-hand flick (lateral speed in head frame >= 1.15 m/s)
                const iron::Vec3 head_right = iron::rotate(iron::angles(head_yaw_rad), {1.f, 0.f, 0.f});
                const float lateral_speed = std::abs(iron::dot(h.linear_vel, head_right));
                if (lateral_speed >= kSideFlickSpeedMps && std::abs(h.linear_vel.z) < 0.7f) {
                    togglePistolCylinder(side);
                    cyl.flick_cooldown_s = 0.28f;
                }
            }

            // Physical off-hand round insertion from hip ammo pouch when cylinder is open
            if (cyl.cylinder_open) {
                const auto& oh = q3.hand(other);
                const float pouch_dist = iron::length(oh.pose.p - hipAmmoPouchWorldPos(other));
                if (!ammo_pouch_holding_round[oi] && pouch_dist <= kPouchLoadDistM &&
                    (oh.grip_held || oh.trigger_held)) {
                    ammo_pouch_holding_round[oi] = true;
                }
                if (ammo_pouch_holding_round[oi] &&
                    iron::length(oh.pose.p - h.pose.p) <= 0.22f) {
                    if (insertPistolRoundFromPouch(side, other)) {
                        ammo_pouch_holding_round[oi] = false;
                    }
                }
            }

            // Trigger edge fires pistol
            if (q3.triggerPressedEdge(side)) {
                firePistol(side);
            }
        } else if (spec.weapon_class == WeaponClass::Rifle) {
            auto& rf = rifles[si];
            rf.since_last_shot_s += dt;
            if (rf.quick_cycle_timer_s > 0.f) {
                rf.quick_cycle_timer_s = std::max(0.f, rf.quick_cycle_timer_s - dt);
                if (rf.quick_cycle_timer_s <= 0.f) rf.quick_cycle_primed = false;
            }

            // Release gate clears once Trigger is released
            if (rf.awaiting_trigger_release && !h.trigger_held) {
                rf.awaiting_trigger_release = false;
                pushEvent("rifle_release_gate_ready", -1, 1.f);
            }

            // Physical off-hand side-port loading when unbraced
            if (!q3.twoHandedBraced()) {
                const auto& oh = q3.hand(other);
                const float pouch_dist = iron::length(oh.pose.p - hipAmmoPouchWorldPos(other));
                if (!ammo_pouch_holding_round[oi] && pouch_dist <= kPouchLoadDistM &&
                    (oh.grip_held || oh.trigger_held)) {
                    ammo_pouch_holding_round[oi] = true;
                }
                if (ammo_pouch_holding_round[oi] &&
                    iron::length(oh.pose.p - h.pose.p) <= 0.22f) {
                    if (loadRifleSidePort(side, other)) {
                        ammo_pouch_holding_round[oi] = false;
                    }
                }
            }

            // Manual RifleLeverGesture while braced + Trigger held + chamber empty
            if (!rf.chamber.has_value() && h.trigger_held && q3.twoHandedBraced()) {
                const bool cycled = rf.lever_gesture.sample(
                    h.pose, q3.rig.head.p, dt, h.trigger_held,
                    rf.chamber.has_value(), q3.bracePair(), h.pose.q);
                if (cycled && rf.cycleFromMagazine()) {
                    q3.haptics.emitLeverSnap(side, 1.0f);
                    pushEvent("lever_snap", -1, static_cast<float>(rf.totalRounds()));
                    if (rf.since_last_shot_s <= prof.quick_cycle_window_s) {
                        rf.quick_cycle_primed = true;
                        rf.quick_cycle_timer_s = 1.60f;
                        stats.quick_cycles++;
                        pushEvent("quick_cycle", -1, rf.since_last_shot_s);
                    }
                }
            } else if (!h.trigger_held) {
                // Reset lever gesture state when trigger is released
                rf.lever_gesture.sample(h.pose, q3.rig.head.p, dt, false,
                                        rf.chamber.has_value(), q3.bracePair(), h.pose.q);
            }

            // Fire on fresh Trigger press edge when chambered and release gate cleared
            if (q3.triggerPressedEdge(side)) {
                fireRifle(side);
            }
        }
    }

    void updateMeleeUtility(float dt) {
        // 1. Swords: close-range rush slash (cut_qualified or thrust_qualified)
        for (hands::Side side : {hands::Side::Left, hands::Side::Right}) {
            const auto& h = q3.hand(side);
            const int wi = h.equipped_weapon;
            if (wi < 0) continue;
            const auto& spec = kRoster24[static_cast<size_t>(wi)];
            if (spec.weapon_class != WeaponClass::Sword) continue;

            if (h.cut_qualified || h.thrust_qualified) {
                const float reach = spec.length_m + 1.35f;
                for (auto& e : enemies) {
                    if (!e.alive()) continue;
                    const float dist = iron::length(e.torsoPos() - h.pose.p);
                    if (dist <= reach) {
                        const float mult = h.thrust_qualified ? 1.20f : 1.0f;
                        applyDamageToEnemy(e, spec.base_damage * mult, spec.guard_pressure,
                                           vesper::Ammo::Plain, false, false, false);
                        stats.sword_cuts++;
                        q3.haptics.emitParryClang(side, 0.85f);
                        pushEvent("sword_slash", e.id, spec.base_damage * mult);
                        q3.hand(side).resetGestures();
                        break;
                    }
                }
            }
        }

        // 2. Polearms: strictly 2H braced 3-mode via PolearmSpin
        const int pwi = q3.primary().equipped_weapon;
        if (pwi >= 0 && kRoster24[static_cast<size_t>(pwi)].weapon_class == WeaponClass::Polearm) {
            const auto& spec = kRoster24[static_cast<size_t>(pwi)];
            if (q3.twoHandedBraced()) {
                const bool spin_guard_pulse = polearm_spin.step(
                    dt, q3.primary().pose.p, q3.support().pose.p,
                    q3.rig.head, head_yaw_rad, spec.length_m);

                // Mode 2: Around-body / overhead spin -> strictly 0.0 HP knockback + guard shatter!
                if (spin_guard_pulse) {
                    const float sweep_reach = spec.length_m + 1.85f;
                    for (auto& e : enemies) {
                        if (!e.alive()) continue;
                        if (iron::length(e.pos - locomotion.headWorldPos()) <= sweep_reach) {
                            // Strictly 0.0 HP damage! Only guard shatter + knockback space-maker.
                            e.guard = std::max(0.f, e.guard - spec.guard_pressure * 1.45f);
                            e.pos.z -= 1.60f; // push rusher back along dungeon lane to reopen firing space
                            if (e.guard <= 0.f) {
                                e.staggered = true;
                                e.stagger_timer_s = 2.0f;
                            }
                            stats.polearm_guard_shatters++;
                            pushEvent("polearm_guard_shatter", e.id, 0.f); // 0.0 HP!
                        }
                    }
                    q3.haptics.emitBoth(0.85f, 0.075f, 150.f, "guard_shatter");
                }
                // Mode 1: Braced fluid cut finisher (only when NOT in spin-shield or guard-sweep winding)
                else if (!polearm_spin.shield && !polearm_spin.winding &&
                         q3.primary().cut_qualified) {
                    const float reach = spec.length_m + 1.55f;
                    for (auto& e : enemies) {
                        if (!e.alive()) continue;
                        if (iron::length(e.torsoPos() - q3.primary().pose.p) <= reach) {
                            applyDamageToEnemy(e, spec.base_damage, spec.guard_pressure,
                                               vesper::Ammo::Plain, false, false, false);
                            stats.polearm_fluid_cuts++;
                            q3.haptics.emitBoth(0.75f, 0.055f, 185.f, "parry_clang");
                            pushEvent("polearm_fluid_cut", e.id, spec.base_damage);
                            q3.primary().resetGestures();
                            break;
                        }
                    }
                }
            } else {
                polearm_spin = {};
            }
        } else {
            polearm_spin = {};
        }
    }

    void updateProjectiles(float dt) {
        const iron::Vec3 head_pos = locomotion.headWorldPos();

        for (auto& p : projectiles) {
            if (!p.active) continue;
            p.prev_pos = p.pos;
            p.pos = p.pos + p.vel * dt;
            p.lifetime_s += dt;
            if (p.lifetime_s > 4.0f) {
                p.active = false;
                continue;
            }

            if (p.from_player) {
                // Test against living enemies (piercing Choir Lances can hit multiple enemies)
                for (auto& e : enemies) {
                    if (!e.alive()) continue;
                    const size_t ei = static_cast<size_t>(e.id);
                    if (p.hit_enemies[ei]) continue;
                    const float d2_wp = pointSegmentDistSq(e.weakpointPos(), p.prev_pos, p.pos);
                    const float d2_body = pointSegmentDistSq(e.torsoPos(), p.prev_pos, p.pos);
                    const float hit_r = e.radius_m + p.radius_m;
                    if (d2_wp <= hit_r * hit_r || d2_body <= hit_r * hit_r) {
                        p.hit_enemies[ei] = true;
                        applyDamageToEnemy(e, p.damage, p.guard_damage, p.ammo,
                                           p.is_choir_lance, p.is_weakpoint_crit, p.is_peek_crit);
                        if (p.is_choir_lance && p.pierce_remaining > 1) {
                            stats.choir_lance_pierces++;
                            pushEvent("choir_lance_pierce", e.id, p.damage);
                        }
                        p.pierce_remaining--;
                        if (p.pierce_remaining <= 0) {
                            p.active = false;
                            break;
                        }
                    }
                }
            } else {
                // Enemy suppression bolt:
                // 1. Check Polearm Mode 3 front pinwheel ballistic shield (0 HP / 0 guard to enemies)
                if (polearm_spin.shield) {
                    if (polearm_spin.intercept(p.prev_pos, p.pos, p.radius_m).has_value()) {
                        p.active = false;
                        p.deflected = true;
                        stats.polearm_spin_deflects++;
                        q3.haptics.emitBoth(0.70f, 0.050f, 220.f, "spin_deflect");
                        pushEvent("polearm_spin_deflect", p.source_enemy, 0.f);
                        continue;
                    }
                }

                // 2. Check Pistol Interception-Reload (marked catchable bolt on pistol interception disk)
                if (p.marked_catchable) {
                    bool caught = false;
                    for (hands::Side side : {hands::Side::Left, hands::Side::Right}) {
                        const size_t si = static_cast<size_t>(side);
                        const auto& h = q3.hand(side);
                        const int wi = h.equipped_weapon;
                        if (wi < 0 || kRoster24[static_cast<size_t>(wi)].weapon_class != WeaponClass::Pistol) {
                            continue;
                        }
                        const auto prof = ballisticProfileFor(static_cast<size_t>(wi));
                        const float d2 = pointSegmentDistSq(h.pose.p, p.prev_pos, p.pos);
                        const float catch_r = prof.intercept_radius_m + p.radius_m;
                        if (d2 <= catch_r * catch_r) {
                            auto& cyl = pistols[si];
                            // Chamber +1 round up to capacity & prime free aimed Ivory Riposte
                            cyl.insertRound(p.ammo);
                            cyl.riposte_primed = true;
                            cyl.riposte_timer_s = kRiposteDurationS;
                            cyl.riposte_ammo = p.ammo;
                            cyl.riposte_source_enemy = p.source_enemy;
                            p.active = false;
                            caught = true;
                            stats.interception_reloads++;
                            q3.haptics.emit(side, 0.88f, 0.060f, 250.f, "bolt_catch");
                            q3.haptics.emitCylinderClick(side, 0.85f);
                            pushEvent("interception_reload", p.source_enemy, static_cast<float>(cyl.loadedCount()));
                            break;
                        }
                    }
                    if (caught) continue;

                    // 3. Check Sword deflection on marked bolt
                    for (hands::Side side : {hands::Side::Left, hands::Side::Right}) {
                        const auto& h = q3.hand(side);
                        const int wi = h.equipped_weapon;
                        if (wi < 0 || kRoster24[static_cast<size_t>(wi)].weapon_class != WeaponClass::Sword) {
                            continue;
                        }
                        const auto prof = ballisticProfileFor(static_cast<size_t>(wi));
                        const float d2 = pointSegmentDistSq(h.pose.p, p.prev_pos, p.pos);
                        const float def_r = prof.intercept_radius_m + p.radius_m;
                        if (d2 <= def_r * def_r && (h.cut_qualified || h.speed_mps >= 0.45f)) {
                            p.from_player = true;
                            p.deflected = true;
                            p.damage = kRoster24[static_cast<size_t>(wi)].base_damage * 1.35f;
                            if (p.source_enemy >= 0 && p.source_enemy < static_cast<int>(enemies.size())) {
                                const iron::Vec3 ret_dir = iron::unit(
                                    enemies[static_cast<size_t>(p.source_enemy)].weakpointPos() - p.pos,
                                    {0.f, 0.f, -1.f});
                                p.vel = ret_dir * 20.f;
                            } else {
                                p.vel = p.vel * -1.f;
                            }
                            stats.sword_deflects++;
                            q3.haptics.emitParryClang(side, 1.0f);
                            pushEvent("sword_bolt_deflect", p.source_enemy, p.damage);
                            break;
                        }
                    }
                    if (p.from_player) continue;
                }

                // 4. Check Cover Blocking (2 m jamb or crouch behind low stone parapet)
                if (cover.in_cover && p.prev_pos.z <= cover_geom.jamb_z_m && p.pos.z >= cover_geom.jamb_z_m) {
                    p.active = false;
                    stats.suppression_blocked_by_cover++;
                    pushEvent("cover_block", p.source_enemy, 0.f);
                    continue;
                }

                // 5. Check direct hit on exposed player head/torso
                const float d2_player = pointSegmentDistSq(head_pos, p.prev_pos, p.pos);
                const float hit_r = 0.28f + p.radius_m;
                if (d2_player <= hit_r * hit_r) {
                    p.active = false;
                    if (cover.in_cover) {
                        stats.suppression_blocked_by_cover++;
                        pushEvent("cover_block", p.source_enemy, 0.f);
                    } else {
                        player_hp = std::max(0.f, player_hp - p.damage);
                        stats.player_hits_taken++;
                        q3.haptics.emitBoth(0.80f, 0.080f, 115.f, "player_hit");
                        pushEvent("player_hit", p.source_enemy, p.damage);
                    }
                }
            }
        }
    }

    void stepInternal(float dt,
                      const hands::Pose& stage_frame_change,
                      const hands::Pose& raw_head_stage_pose,
                      const quest3::TouchPlusInput& left_stage_in,
                      const quest3::TouchPlusInput& right_stage_in) {
        if (dt <= 0.f) return;
        time_s += dt;

        // 1. Update real physical STAGE locomotion (zero stick-sliding)
        locomotion.update(dt, raw_head_stage_pose.p);
        const hands::Pose world_head = locomotion.mapToWorld({locomotion.head_stage_pos, raw_head_stage_pose.q});

        quest3::TouchPlusInput left_world = left_stage_in;
        quest3::TouchPlusInput right_world = right_stage_in;
        left_world.pose = locomotion.mapToWorld(left_stage_in.pose);
        right_world.pose = locomotion.mapToWorld(right_stage_in.pose);

        // 2. Update Quest3Rig with exact stage frameChange subtraction
        q3.update(dt, world_head, left_world, right_world, stage_frame_change);
        head_yaw_rad = q3.rig.headYaw();

        // 3. Evaluate cover-peek state from real STAGE head position
        updateCoverState(dt);

        // 4. Process ranged handling (sight alignment, ammo cycling, reloads, firing)
        updateRangedHandling(dt, hands::Side::Left);
        updateRangedHandling(dt, hands::Side::Right);

        // 5. Process CQB melee utility (Swords + 2H Polearms)
        updateMeleeUtility(dt);

        // 6. Advance projectiles & status effects
        updateProjectiles(dt);
        updateStatusEffects(dt);
    }
};

} // namespace vesper::vr::combat_iter::iter08
