// Verification harness for Iteration 05 — Arcane Gun-Fu & Elemental Alchemy.
#include "sim.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string_view>
#include <vector>

namespace {

using namespace vesper::vr::dual_grimoire_gunfu;
namespace hands = vesper::hands;
namespace dungeon = vesper::dungeon;
namespace combat_iter = vesper::vr::combat_iter;
using vesper::vr::PhysicalRoom;

int g_checks = 0;

void require(bool cond, const char* msg) {
    ++g_checks;
    if (!cond) {
        std::fprintf(stderr, "FAIL [check %d]: %s\n", g_checks, msg);
        std::exit(1);
    }
}

PhysicalRoom makeTestRoom() {
    PhysicalRoom room{};
    room.floor = {
        {-1.8f, 0.f, -1.8f},
        { 1.8f, 0.f, -1.8f},
        { 1.8f, 0.f,  1.8f},
        {-1.8f, 0.f,  1.8f},
    };
    return room;
}

dungeon::Playspace makeTestStage() {
    return dungeon::Playspace{3.2f, 3.2f};
}

TouchPlusInput makeHand(iron::Vec3 pos, float trig = 0.f, float grip = 0.f,
                        bool btn_a = false, bool btn_b = false,
                        iron::Quaternion q = {0, 0, 0, 1}) {
    TouchPlusInput in{};
    in.pose = {pos, q};
    in.trigger = trig;
    in.grip = grip;
    in.btn_primary = btn_a;
    in.btn_secondary = btn_b;
    in.touch_trigger = trig > 0.05f;
    in.touch_thumb = btn_a || btn_b;
    return in;
}

// Helper: traces a 3D 6DoF rune path with the left (free) hand while holding Trigger.
void traceRune(DualGrimoireGunFuSim& sim,
               const hands::Pose& head,
               const std::vector<iron::Vec3>& waypoints,
               iron::Vec3 right_pos,
               bool release_at_end = true,
               int steps_per_seg = 6) {
    constexpr float dt = 1.f / 60.f;
    // Start with trigger released at waypoint 0
    sim.step(dt, head, makeHand(waypoints.front(), 0.f, 0.f), makeHand(right_pos, 0.f, 1.f));
    // Press trigger at waypoint 0
    sim.step(dt, head, makeHand(waypoints.front(), 1.f, 0.f), makeHand(right_pos, 0.f, 1.f));

    for (size_t i = 1; i < waypoints.size(); ++i) {
        const iron::Vec3 a = waypoints[i - 1];
        const iron::Vec3 b = waypoints[i];
        for (int s = 1; s <= steps_per_seg; ++s) {
            const float t = static_cast<float>(s) / static_cast<float>(steps_per_seg);
            const iron::Vec3 p = a + (b - a) * t;
            sim.step(dt, head, makeHand(p, 1.f, 0.f), makeHand(right_pos, 0.f, 1.f));
        }
    }
    if (release_at_end) {
        sim.step(dt, head, makeHand(waypoints.back(), 0.f, 0.f), makeHand(right_pos, 0.f, 1.f));
    }
}

void performSwordCut(DualGrimoireGunFuSim& sim, const hands::Pose& head,
                     iron::Vec3 left_pos, iron::Vec3 start_r, iron::Vec3 end_r) {
    constexpr float dt = 1.f / 60.f;
    sim.step(dt, head, makeHand(left_pos, 0.f, 0.f), makeHand(start_r, 0.f, 1.f));
    for (int i = 1; i <= 10; ++i) {
        const float t = static_cast<float>(i) / 10.f;
        const iron::Vec3 p = start_r + (end_r - start_r) * t;
        sim.step(dt, head, makeHand(left_pos, 0.f, 0.f), makeHand(p, 0.f, 1.f));
    }
    // Brief settle so cooldown clears
    for (int i = 0; i < 12; ++i) {
        sim.step(dt, head, makeHand(left_pos, 0.f, 0.f), makeHand(end_r, 0.f, 1.f));
    }
}

void performSwordThrust(DualGrimoireGunFuSim& sim, const hands::Pose& head,
                        iron::Vec3 left_pos, iron::Vec3 start_r) {
    constexpr float dt = 1.f / 60.f;
    // Pullback first to ensure thrust_ready
    for (int i = 0; i < 6; ++i) {
        const iron::Vec3 p = start_r + iron::Vec3{0.f, 0.f, 0.015f * static_cast<float>(i)};
        sim.step(dt, head, makeHand(left_pos, 0.f, 0.f), makeHand(p, 0.f, 1.f));
    }
    const iron::Vec3 back = start_r + iron::Vec3{0.f, 0.f, 0.09f};
    // Forward axial thrust (-Z) >= 12 cm over 6 frames (100 ms)
    for (int i = 1; i <= 6; ++i) {
        const float t = static_cast<float>(i) / 6.f;
        const iron::Vec3 p = back + iron::Vec3{0.f, 0.f, -0.16f * t};
        sim.step(dt, head, makeHand(left_pos, 0.f, 0.f), makeHand(p, 0.f, 1.f));
    }
    for (int i = 0; i < 12; ++i) {
        sim.step(dt, head, makeHand(left_pos, 0.f, 0.f), makeHand(start_r, 0.f, 1.f));
    }
}

void testFreeHandRunesAndAlchemy() {
    DualGrimoireGunFuSim sim;
    const hands::Pose head{{0.f, 1.66f, 0.f}, {0, 0, 0, 1}};
    require(sim.configurePlayspace(makeTestRoom(), makeTestStage(), head.p),
            "playspace configured for runes/alchemy test");
    require(!TouchPlusInput::kAllowStickLocomotion, "zero artificial stick locomotion");
    require(sim.ward_circle.player_inside, "player starts inside STAGE Floor Ward Circle");
    require(std::abs(sim.ward_circle.runeSpeedMult() - 1.25f) < 1e-4f, "ward grants +25% rune speed");
    require(std::abs(sim.ward_circle.resonanceMult() - 1.25f) < 1e-4f, "ward grants +25% resonance");

    // Add 3 enemies for AoE nova & chain lightning
    sim.addEnemy(Enemy{1, "ward_husk",       { 0.0f, 0.f, -2.0f}, 600.f, 600.f, 150.f, 150.f});
    sim.addEnemy(Enemy{2, "scythe_warden",   { 1.2f, 0.f, -2.2f}, 600.f, 600.f, 150.f, 150.f});
    sim.addEnemy(Enemy{3, "theatre_butcher", {-1.4f, 0.f, -2.3f}, 600.f, 600.f, 150.f, 150.f});

    // 1. Test Bile + Ignis -> Corrosive Nova (prime with Bile pistol, detonate with Ignis rune)
    sim.equipWeapon(hands::Side::Right, 12); // baroness_glass (6-rd pistol)
    sim.equipWeapon(hands::Side::Left, -1);  // free hand
    sim.pistols[12].configure(6, vesper::Ammo::Bile);

    constexpr float dt = 1.f / 60.f;
    const iron::Vec3 r_aim{0.25f, 1.38f, -0.45f};
    const iron::Vec3 l_idle{-0.28f, 1.35f, -0.45f};
    sim.step(dt, head, makeHand(l_idle, 0.f, 0.f), makeHand(r_aim, 0.f, 1.f));
    sim.step(dt, head, makeHand(l_idle, 0.f, 0.f), makeHand(r_aim, 1.f, 1.f)); // Fire Bile
    sim.step(dt, head, makeHand(l_idle, 0.f, 0.f), makeHand(r_aim, 0.f, 1.f));
    require(sim.enemies[0].ammo_prime == vesper::Ammo::Bile, "enemy primed with Bile ammo");

    sim.q3.haptics.clear();
    const float e2_hp_before = sim.enemies[1].hp;
    // Trace Ignis (upward +Y stroke) away from right hand -> aimed spell cast!
    traceRune(sim, head, {{-0.35f, 1.20f, -0.45f}, {-0.35f, 1.44f, -0.45f}}, r_aim);
    require(sim.q3.haptics.hasTag(hands::Side::Left, "rune_stroke"), "rune_stroke haptic emitted");
    require(sim.q3.haptics.hasTag(hands::Side::Left, "rune_complete"), "rune_complete haptic emitted");
    require(sim.q3.haptics.hasTag("alchemy_nova"), "alchemy_nova haptic emitted");
    require(sim.metrics.alchemy_corrosive_nova == 1, "Bile + Ignis -> Corrosive Nova triggered");
    require(sim.enemies[1].hp < e2_hp_before, "Corrosive Nova splashed nearby enemy");

    // 2. Test Aether + Fulmen -> Chain Lightning
    sim.pistols[12].configure(6, vesper::Ammo::Aether);
    sim.step(dt, head, makeHand(l_idle, 0.f, 0.f), makeHand(r_aim, 1.f, 1.f)); // Fire Aether
    sim.step(dt, head, makeHand(l_idle, 0.f, 0.f), makeHand(r_aim, 0.f, 1.f));
    require(sim.enemies[0].ammo_prime == vesper::Ammo::Aether, "enemy primed with Aether ammo");

    sim.q3.haptics.clear();
    const float e3_hp_before = sim.enemies[2].hp;
    // Trace Fulmen (zig-zag bolt with >= 2 sharp turns)
    traceRune(sim, head, {
        {-0.32f, 1.52f, -0.45f},
        {-0.42f, 1.42f, -0.45f},
        {-0.26f, 1.32f, -0.45f},
        {-0.38f, 1.20f, -0.45f},
    }, r_aim);
    require(sim.q3.haptics.hasTag("alchemy_chain"), "alchemy_chain haptic emitted");
    require(sim.metrics.alchemy_chain_lightning == 1, "Aether + Fulmen -> Chain Lightning triggered");
    require(sim.enemies[2].hp < e3_hp_before, "Chain Lightning arced to third enemy");

    // 3. Test Heavy + Vespera -> Stasis Shatter
    sim.pistols[12].configure(6, vesper::Ammo::Heavy);
    sim.step(dt, head, makeHand(l_idle, 0.f, 0.f), makeHand(r_aim, 1.f, 1.f)); // Fire Heavy
    sim.step(dt, head, makeHand(l_idle, 0.f, 0.f), makeHand(r_aim, 0.f, 1.f));
    require(sim.enemies[0].ammo_prime == vesper::Ammo::Heavy, "enemy primed with Heavy ammo");

    sim.q3.haptics.clear();
    // Trace Vespera (horizontal bar ±X)
    traceRune(sim, head, {{-0.48f, 1.36f, -0.45f}, {-0.22f, 1.36f, -0.45f}}, r_aim);
    require(sim.q3.haptics.hasTag("alchemy_shatter"), "alchemy_shatter haptic emitted");
    require(sim.metrics.alchemy_stasis_shatter == 1, "Heavy + Vespera -> Stasis Shatter triggered");
    require(sim.enemies[0].stagger_s >= 1.5f, "Stasis Shatter applied stasis stagger");

    // 4. Test Sanguis -> Ichor Siphon (heals player HP)
    sim.player_hp = 60.f;
    sim.q3.haptics.clear();
    // Trace Sanguis (closed loop returning to start)
    traceRune(sim, head, {
        {-0.32f, 1.44f, -0.45f},
        {-0.22f, 1.34f, -0.45f},
        {-0.32f, 1.24f, -0.45f},
        {-0.42f, 1.34f, -0.45f},
        {-0.32f, 1.44f, -0.45f},
    }, r_aim);
    require(sim.q3.haptics.hasTag("alchemy_siphon"), "alchemy_siphon haptic emitted");
    require(sim.metrics.alchemy_ichor_siphon == 1, "Sanguis -> Ichor Siphon triggered");
    require(sim.player_hp > 80.f, "Ichor Siphon healed player with +25% Ward resonance");

    // 5. Test Weapon Imbue (release rune within 0.32m of weapon hand)
    sim.q3.haptics.clear();
    traceRune(sim, head, {{0.10f, 1.22f, -0.45f}, {0.10f, 1.42f, -0.45f}}, r_aim);
    require(sim.q3.haptics.hasTag(hands::Side::Right, "weapon_imbue"), "weapon_imbue haptic emitted");
    require(sim.imbues[12].active() && sim.imbues[12].element == RuneElement::Ignis,
            "baroness_glass imbued with Ignis");
    require(sim.metrics.weapons_imbued == 1, "weapons_imbued incremented");

    // 6. Test Tracking-Lost Abort (hand behind head > 0.35s IMU grace)
    const iron::Vec3 behind_head{0.f, 1.40f, 0.85f};
    for (int i = 0; i < 30; ++i) {
        sim.step(dt, head, makeHand(behind_head, 0.f, 0.f), makeHand(r_aim, 0.f, 1.f));
    }
    require(sim.q3.leftTracking().isLost(), "hand behind head enters TrackingQuality::Lost");
    sim.step(dt, head, makeHand(behind_head, 1.f, 0.f), makeHand(r_aim, 0.f, 1.f));
    require(sim.metrics.tracking_lost_aborts >= 1, "rune tracing blocked when tracking is Lost");
}

void testWardCircleAndPlayspaceInvariance() {
    DualGrimoireGunFuSim sim;
    const hands::Pose head_in{{0.f, 1.66f, 0.f}, {0, 0, 0, 1}};
    require(sim.configurePlayspace(makeTestRoom(), makeTestStage(), head_in.p),
            "playspace configured for ward/invariance test");
    sim.addEnemy(Enemy{1, "ward_husk", {0.f, 0.f, -2.0f}, 300.f, 300.f, 100.f, 100.f});

    // Inside Ward Circle: a 0.13m upward stroke completes Ignis (0.13 * 1.25 = 0.1625 >= 0.15)
    const int casts_before = sim.metrics.runes_cast;
    traceRune(sim, head_in, {{-0.35f, 1.25f, -0.45f}, {-0.35f, 1.38f, -0.45f}}, {0.35f, 1.35f, -0.45f});
    require(sim.metrics.runes_cast == casts_before + 1,
            "short 0.13m stroke completes Ignis inside Ward Circle (+25% rune speed)");

    // Step physically outside Ward Circle (x = +0.65m > 0.42m radius)
    const hands::Pose head_out{{0.65f, 1.66f, 0.f}, {0, 0, 0, 1}};
    constexpr float dt = 1.f / 60.f;
    sim.step(dt, head_out, makeHand({0.30f, 1.35f, -0.45f}), makeHand({1.00f, 1.35f, -0.45f}));
    require(!sim.ward_circle.player_inside, "stepping out leaves Floor Ward Circle");
    require(std::abs(sim.ward_circle.runeSpeedMult() - 1.0f) < 1e-4f, "outside ward rune speed is 1.0x");

    // Same 0.13m stroke outside Ward Circle does NOT complete Ignis (0.13 < 0.15)
    const int casts_outside_before = sim.metrics.runes_cast;
    traceRune(sim, head_out, {{0.30f, 1.25f, -0.45f}, {0.30f, 1.38f, -0.45f}}, {1.00f, 1.35f, -0.45f});
    require(sim.metrics.runes_cast == casts_outside_before,
            "0.13m stroke does not complete outside Ward Circle");

    // Physical evasion: enemy melee tell while stepping out / crouching -> +EVADE, 0 damage
    sim.enemies[0].melee_tell_active = true;
    sim.enemies[0].melee_tell_remaining_s = 0.03f;
    const float hp_before = sim.player_hp;
    sim.step(dt, head_out, makeHand({0.30f, 1.35f, -0.45f}), makeHand({1.00f, 1.35f, -0.45f}));
    sim.step(dt, head_out, makeHand({0.30f, 1.35f, -0.45f}), makeHand({1.00f, 1.35f, -0.45f}));
    require(sim.player_hp == hp_before, "sidestep evade takes 0 damage");
    require(sim.metrics.physical_evades >= 1, "sidestep registered physical_evades");

    // Physical crouch evade (head y = 1.05m <= 1.15m)
    const hands::Pose head_crouch{{0.f, 1.05f, 0.f}, {0, 0, 0, 1}};
    sim.enemies[0].melee_tell_active = true;
    sim.enemies[0].melee_tell_remaining_s = 0.03f;
    sim.step(dt, head_crouch, makeHand({-0.30f, 0.90f, -0.45f}), makeHand({0.30f, 0.90f, -0.45f}));
    sim.step(dt, head_crouch, makeHand({-0.30f, 0.90f, -0.45f}), makeHand({0.30f, 0.90f, -0.45f}));
    require(sim.locomotion.crouched, "crouch detected at y=1.05m");
    require(sim.player_hp == hp_before, "crouch evade takes 0 damage");
    require(sim.metrics.physical_evades >= 2, "crouch registered physical_evades");

    // frameChange() invariance during large STAGE room transition
    const hands::Pose stage_next{{6.0f, 0.0f, -4.0f}, iron::angles(0.75f)};
    const hands::Pose delta = sim.setStagePose(stage_next);
    const hands::Pose l_moved = combat_iter::composePose(delta, sim.q3.left().pose);
    const hands::Pose r_moved = combat_iter::composePose(delta, sim.q3.right().pose);
    const int cuts_before = sim.metrics.sword_cuts;
    sim.step(dt, head_crouch,
             makeHand(l_moved.p, 0.f, 0.f, false, false, l_moved.q),
             makeHand(r_moved.p, 0.f, 1.f, false, false, r_moved.q),
             delta);
    require(sim.q3.combinedMotionSpeed() < 1e-3f, "frameChange() yields < 1e-3 m/s false velocity");
    require(sim.metrics.sword_cuts == cuts_before, "frameChange() produces 0 false sword cuts");

    (void)sim.returnToStageAnchor();
    require(sim.locomotion.anchorDriftMeters() < 1e-5f, "STAGE returns to exact 0.0 m anchor");
}

void testFaceButtonsAndFourWeaponRules() {
    DualGrimoireGunFuSim sim;
    const hands::Pose head{{0.f, 1.66f, 0.f}, {0, 0, 0, 1}};
    require(sim.configurePlayspace(makeTestRoom(), makeTestStage(), head.p), "playspace ok");
    sim.addEnemy(Enemy{1, "scythe_warden", {0.f, 0.f, -2.0f}, 900.f, 900.f, 200.f, 200.f});
    constexpr float dt = 1.f / 60.f;

    // 1. A/X cycles vesper::Ammo across all 5 types
    const vesper::Ammo start_ammo = sim.active_ammo;
    for (int i = 0; i < 5; ++i) {
        sim.step(dt, head, makeHand({-0.25f, 1.35f, -0.45f}),
                 makeHand({0.25f, 1.35f, -0.45f}, 0.f, 1.f, true, false));
        sim.step(dt, head, makeHand({-0.25f, 1.35f, -0.45f}),
                 makeHand({0.25f, 1.35f, -0.45f}, 0.f, 1.f, false, false));
    }
    require(sim.active_ammo == start_ammo, "5x A/X cycles through all 5 vesper::Ammo types back to start");
    require(sim.metrics.ammo_cycles == 5, "ammo_cycles == 5");

    // 2. B/Y quick-holster swap to ChestRight sling (2H Lever Rifle = 18) inside Quest 3 cone
    const iron::Vec3 chest_r = sim.q3.holsterWorldPos(Q3HolsterSlot::ChestRight);
    require(sim.q3.tracking.isInOpticalCone(head, chest_r), "ChestRight sling is inside Q3 optical cone");
    sim.step(dt, head, makeHand({-0.25f, 1.35f, -0.45f}), makeHand(chest_r, 0.f, 1.f, false, true));
    sim.step(dt, head, makeHand({-0.25f, 1.35f, -0.45f}), makeHand(chest_r, 0.f, 1.f, false, false));
    require(sim.q3.right().equipped_weapon == 18, "B/Y quick-holster drew 2H Lever Rifle (18) from ChestRight");
    require(sim.metrics.holster_swaps >= 1, "holster_swaps incremented");

    // 3. Lever Rifle rules: unbraced rejected, braced fires, Trigger-held RifleLeverGesture + release gate!
    // Unbraced trigger press -> rejected
    sim.step(dt, head, makeHand({-0.25f, 1.35f, -0.45f}, 0.f, 0.f), makeHand({0.20f, 1.35f, -0.35f}, 1.f, 1.f));
    sim.step(dt, head, makeHand({-0.25f, 1.35f, -0.45f}, 0.f, 0.f), makeHand({0.20f, 1.35f, -0.35f}, 0.f, 1.f));
    require(sim.metrics.rifle_unbraced_rejections >= 1, "unbraced rifle fire rejected");

    // Braced fire (left foregrip held + right grip held, distance ~ 0.36m)
    const iron::Vec3 r_grip{0.12f, 1.35f, -0.35f};
    const iron::Vec3 l_fore{0.02f, 1.36f, -0.70f};
    sim.step(dt, head, makeHand(l_fore, 0.f, 1.f), makeHand(r_grip, 0.f, 1.f));
    require(sim.q3.twoHandedBraced(), "lever rifle 2H braced");
    sim.step(dt, head, makeHand(l_fore, 0.f, 1.f), makeHand(r_grip, 1.f, 1.f)); // Fire round 1
    require(sim.metrics.rifle_shots == 1, "braced lever rifle fired");
    require(!sim.rifles[18].chambered, "chamber empty after firing");

    // Keep Trigger HELD and execute manual out-and-back RifleLeverGesture
    sim.q3.haptics.clear();
    for (int i = 1; i <= 8; ++i) {
        const float t = static_cast<float>(i) / 8.f;
        sim.step(dt, head, makeHand(l_fore, 0.f, 1.f),
                 makeHand(r_grip + iron::Vec3{0.f, -0.14f * t, 0.04f * t}, 1.f, 1.f));
    }
    for (int i = 7; i >= 0; --i) {
        const float t = static_cast<float>(i) / 8.f;
        sim.step(dt, head, makeHand(l_fore, 0.f, 1.f),
                 makeHand(r_grip + iron::Vec3{0.f, -0.14f * t, 0.04f * t}, 1.f, 1.f));
    }
    require(sim.metrics.rifle_lever_cycles == 1, "Trigger-held RifleLeverGesture cycled chamber");
    require(sim.rifles[18].chambered, "new round chambered");
    require(sim.rifles[18].trigger_release_required, "trigger release gate active after lever cycle");
    require(sim.q3.haptics.hasTag("lever_snap"), "lever_snap haptic emitted");

    // Still holding trigger -> cannot fire second round until released
    sim.step(dt, head, makeHand(l_fore, 0.f, 1.f), makeHand(r_grip, 1.f, 1.f));
    require(sim.metrics.rifle_shots == 1, "release gate prevents firing while trigger remains held");
    // Release trigger, then press again -> fires round 2!
    sim.step(dt, head, makeHand(l_fore, 0.f, 1.f), makeHand(r_grip, 0.f, 1.f));
    sim.step(dt, head, makeHand(l_fore, 0.f, 1.f), makeHand(r_grip, 1.f, 1.f));
    require(sim.metrics.rifle_shots == 2, "releasing trigger clears gate and fires second round");

    // 4. Polearm 3-mode rules: unbraced rejected, fluid cut (HP > 0), guard sweep (0.0 HP), front spin (projectile-only)
    sim.equipWeapon(hands::Side::Right, 8); // mourning_oar
    // Unbraced cut -> rejected
    performSwordCut(sim, head, {-0.30f, 1.35f, -0.45f}, {0.35f, 1.45f, -0.45f}, {-0.10f, 1.15f, -0.45f});
    require(sim.metrics.polearm_unbraced_rejections >= 1, "unbraced 1H polearm cut rejected");

    // Mode 1: Braced fluid cut -> deals HP damage
    const float hp_pre_cut = sim.enemies[0].hp;
    sim.step(dt, head, makeHand({-0.10f, 1.30f, -0.55f}, 0.f, 1.f), makeHand({0.25f, 1.35f, -0.40f}, 0.f, 1.f));
    for (int i = 1; i <= 10; ++i) {
        const float t = static_cast<float>(i) / 10.f;
        sim.step(dt, head,
                 makeHand({-0.10f - 0.15f * t, 1.30f - 0.10f * t, -0.55f}, 0.f, 1.f),
                 makeHand({ 0.25f - 0.30f * t, 1.35f - 0.22f * t, -0.40f}, 0.f, 1.f));
    }
    require(sim.metrics.polearm_cuts >= 1 && sim.enemies[0].hp < hp_pre_cut, "braced polearm fluid cut dealt HP");

    // Mode 2: Broad overhead guard sweep via PolearmSpin -> STRICTLY 0.0 HP damage, guard > 0!
    sim.polearm_spin = {};
    const float hp_pre_sweep = sim.enemies[0].hp;
    const float guard_pre_sweep = sim.enemies[0].guard;
    for (int i = 0; i <= 36; ++i) {
        const float ang = static_cast<float>(i) * (2.f * iron::pi / 32.f);
        const iron::Vec3 center{0.f, 1.85f, -0.25f};
        const iron::Vec3 half{0.20f * std::cos(ang), 0.f, 0.20f * std::sin(ang)};
        sim.step(dt, head, makeHand(center + half, 0.f, 1.f), makeHand(center - half, 0.f, 1.f));
    }
    require(sim.metrics.polearm_guard_sweeps >= 1, "PolearmSpin overhead guard sweep completed");
    require(sim.enemies[0].hp == hp_pre_sweep, "Polearm guard sweep dealt STRICTLY 0.0 HP damage");
    require(sim.enemies[0].guard < guard_pre_sweep, "Polearm guard sweep shattered enemy guard");

    // Mode 3: Front pinwheel spin -> projectile-only deflection
    sim.polearm_spin = {};
    for (int i = 0; i <= 20; ++i) {
        const float ang = static_cast<float>(i) * (2.f * iron::pi / 24.f);
        const iron::Vec3 center{0.f, 1.45f, -0.48f};
        const iron::Vec3 half{0.18f * std::cos(ang), 0.18f * std::sin(ang), 0.f};
        sim.step(dt, head, makeHand(center + half, 0.f, 1.f), makeHand(center - half, 0.f, 1.f));
    }
    require(sim.polearm_spin.shield, "PolearmSpin::shield active on front pinwheel");
    sim.spawnBolt(EnemyBolt{99, {0.f, 1.45f, -0.70f}, {0.f, 1.45f, -0.70f}, {0.f, 0.f, 8.0f}, 0.14f, 15.f, true, true, false, vesper::Ammo::Aether});
    for (int i = 21; i <= 26; ++i) {
        const float ang = static_cast<float>(i) * (2.f * iron::pi / 24.f);
        const iron::Vec3 center{0.f, 1.45f, -0.48f};
        const iron::Vec3 half{0.18f * std::cos(ang), 0.18f * std::sin(ang), 0.f};
        sim.step(dt, head, makeHand(center + half, 0.f, 1.f), makeHand(center - half, 0.f, 1.f));
    }
    require(sim.metrics.polearm_spin_deflects >= 1, "PolearmSpin::shield intercepted enemy projectile");

    // 5. Pistol round-preserving cylinders (4,5,6,8,10,12) + bolt-catch free Riposte
    const std::array<int, 6> expected_caps{6, 10, 4, 5, 8, 12};
    for (size_t k = 0; k < 6; ++k) {
        const size_t widx = 12 + k;
        require(sim.pistols[widx].capacity == expected_caps[k], "pistol matches Night Study capacity");
        sim.pistols[widx].configure(expected_caps[k], vesper::Ammo::Bile);
        const int before = sim.pistols[widx].loadedCount();
        sim.pistols[widx].setOpen(true);
        sim.pistols[widx].setOpen(false);
        require(sim.pistols[widx].loadedCount() == before, "open/close preserves all cylinder rounds");
    }
    sim.equipWeapon(hands::Side::Right, 14); // condemned_visage (4-rd)
    sim.equipWeapon(hands::Side::Left, -1);
    sim.pistols[14].configure(4, vesper::Ammo::Bile);
    (void)sim.pistols[14].fire(); // 3 rounds remaining
    require(sim.pistols[14].loadedCount() == 3, "3 rounds remaining before bolt catch");
    sim.spawnBolt(EnemyBolt{100, {0.25f, 1.35f, -0.45f}, {0.25f, 1.35f, -0.45f}, {0.f, 0.f, 2.f}, 0.14f, 14.f, true, true, false, vesper::Ammo::Aether});
    sim.step(dt, head, makeHand({-0.25f, 1.35f, -0.45f}), makeHand({0.25f, 1.35f, -0.45f}, 0.f, 1.f));
    require(sim.metrics.pistol_bolt_catches == 1, "pistol caught marked bolt");
    require(sim.pistols[14].loadedCount() == 4, "bolt catch chambered +1 round");
    require(sim.pistols[14].free_riposte_ready, "bolt catch armed free Riposte");
    sim.step(dt, head, makeHand({-0.25f, 1.35f, -0.45f}), makeHand({0.25f, 1.35f, -0.45f}, 1.f, 1.f));
    require(sim.metrics.pistol_free_ripostes == 1, "free Riposte fired");
    require(sim.pistols[14].loadedCount() == 4, "free Riposte did NOT consume a chambered round");

    // 6. Sword deliberate cut, axial thrust & melee parry
    sim.equipWeapon(hands::Side::Right, 0); // hourhand_rapier
    sim.enemies[0].melee_tell_active = true;
    sim.enemies[0].melee_tell_remaining_s = 0.12f;
    performSwordCut(sim, head, {-0.30f, 1.35f, -0.45f}, {0.35f, 1.45f, -0.45f}, {-0.05f, 1.15f, -0.45f});
    require(sim.metrics.sword_parries >= 1, "sword committed cut parried active enemy tell");
    performSwordThrust(sim, head, {-0.30f, 1.35f, -0.45f}, {0.20f, 1.35f, -0.40f});
    require(sim.metrics.sword_thrusts >= 1, "sword axial thrust registered");
}

void testFull24WeaponRosterSynergy() {
    // Verify all 24 alchemy profiles have distinct synergy tags
    std::set<std::string_view> tags;
    for (size_t i = 0; i < kRosterCount; ++i) {
        require(kWeaponAlchemy24[i].weapon_index == i, "alchemy profile index matches roster");
        require(kWeaponAlchemy24[i].preferred_rune != RuneElement::None, "valid preferred rune");
        require(kWeaponAlchemy24[i].resonance_mult >= 1.15f, "positive resonance mult");
        tags.insert(kWeaponAlchemy24[i].synergy_tag);
    }
    require(tags.size() == kRosterCount, "all 24 weapons have distinct alchemy synergy tags");

    DualGrimoireGunFuSim sim;
    const hands::Pose head{{0.f, 1.66f, 0.f}, {0, 0, 0, 1}};
    require(sim.configurePlayspace(makeTestRoom(), makeTestStage(), head.p), "playspace ok");
    sim.addEnemy(Enemy{1, "theatre_butcher", {0.f, 0.f, -2.0f}, 50000.f, 50000.f, 5000.f, 5000.f});
    constexpr float dt = 1.f / 60.f;

    for (size_t i = 0; i < kRosterCount; ++i) {
        const auto& spec = kRoster24[i];
        const auto& prof = kWeaponAlchemy24[i];
        sim.equipWeapon(hands::Side::Right, static_cast<int>(i));
        sim.equipWeapon(hands::Side::Left, -1);

        // Apply preferred rune imbue directly for deterministic 24-weapon verification
        sim.imbues[i].apply(prof.preferred_rune, prof.imbue_duration_s, 4);
        sim.enemies[0].ammo_prime = prof.preferred_ammo;
        sim.enemies[0].ammo_prime_s = 6.0f;

        if (spec.weapon_class == WeaponClass::Sword) {
            performSwordCut(sim, head, {-0.30f, 1.35f, -0.45f}, {0.35f, 1.45f, -0.45f}, {-0.05f, 1.15f, -0.45f});
        } else if (spec.weapon_class == WeaponClass::Pistol) {
            sim.pistols[i].configure(spec.capacity, prof.preferred_ammo);
            sim.step(dt, head, makeHand({-0.30f, 1.35f, -0.45f}), makeHand({0.20f, 1.35f, -0.45f}, 0.f, 1.f));
            sim.step(dt, head, makeHand({-0.30f, 1.35f, -0.45f}), makeHand({0.20f, 1.35f, -0.45f}, 1.f, 1.f));
            sim.step(dt, head, makeHand({-0.30f, 1.35f, -0.45f}), makeHand({0.20f, 1.35f, -0.45f}, 0.f, 1.f));
        } else if (spec.weapon_class == WeaponClass::Polearm) {
            sim.polearm_spin = {};
            sim.step(dt, head, makeHand({-0.10f, 1.30f, -0.55f}, 0.f, 1.f), makeHand({0.25f, 1.35f, -0.40f}, 0.f, 1.f));
            for (int s = 1; s <= 10; ++s) {
                const float t = static_cast<float>(s) / 10.f;
                sim.step(dt, head,
                         makeHand({-0.10f - 0.15f * t, 1.30f - 0.10f * t, -0.55f}, 0.f, 1.f),
                         makeHand({ 0.25f - 0.30f * t, 1.35f - 0.22f * t, -0.40f}, 0.f, 1.f));
            }
            for (int s = 0; s < 12; ++s) {
                sim.step(dt, head, makeHand({-0.10f, 1.30f, -0.55f}, 0.f, 1.f), makeHand({0.25f, 1.35f, -0.40f}, 0.f, 1.f));
            }
        } else if (spec.weapon_class == WeaponClass::Rifle) {
            sim.rifles[i].configure(spec.capacity, prof.preferred_ammo);
            const iron::Vec3 l_fore{0.02f, 1.36f, -0.70f};
            const iron::Vec3 r_grip{0.12f, 1.35f, -0.35f};
            sim.step(dt, head, makeHand(l_fore, 0.f, 1.f), makeHand(r_grip, 0.f, 1.f));
            sim.step(dt, head, makeHand(l_fore, 0.f, 1.f), makeHand(r_grip, 1.f, 1.f));
            sim.step(dt, head, makeHand(l_fore, 0.f, 1.f), makeHand(r_grip, 0.f, 1.f));
        }
        require(sim.weapon_used[i], "weapon exercised in 24-weapon roster sweep");
    }

    require(sim.weaponsUsedCount() == 24, "all 24/24 kRoster24 weapons exercised");
    require(sim.metrics.affinity_synergies >= 18, "elemental affinity synergies triggered across roster");
}

} // namespace

int main() {
    testFreeHandRunesAndAlchemy();
    testWardCircleAndPlayspaceInvariance();
    testFaceButtonsAndFourWeaponRules();
    testFull24WeaponRosterSynergy();

    std::printf("check_iter05: ALL PASS (checks=%d, weapons=24/24, runes=4/4, alchemy=4/4, q3_controls=OK, ward_circle=OK, frameChange=0.000m/s)\n",
                g_checks);
    return 0;
}
