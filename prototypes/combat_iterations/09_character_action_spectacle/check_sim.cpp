// Comprehensive C++20 verification suite for Iteration 09 — Ossuary Stylish Action.
#include "sim.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>

using namespace vesper;
using namespace vesper::vr::combat_iter;
using namespace vesper::vr::combat_iter::quest3;
using namespace vesper::vr::combat_iter::iter09;

namespace {

int g_checks = 0;

void require(bool cond, const char* expr, int line) {
    ++g_checks;
    if (!cond) {
        std::cerr << "[FAIL] line " << line << ": " << expr << "\n";
        std::exit(1);
    }
}

#define CHECK(expr) require((expr), #expr, __LINE__)

constexpr float kDt = 1.0f / 90.0f;

StylishActionSim makeSim() {
    StylishActionSim sim;
    vesper::vr::PhysicalRoom room{};
    room.floor = {{-2.0f, 0.f, -2.0f}, {2.0f, 0.f, -2.0f}, {2.0f, 0.f, 2.0f}, {-2.0f, 0.f, 2.0f}};
    vesper::dungeon::Playspace stage{3.2f, 3.2f};
    const bool ok = sim.reset(room, stage, iron::Vec3{0.0f, 1.66f, 0.0f}, 0.12f);
    CHECK(ok);
    return sim;
}

TouchPlusInput makeHand(iron::Vec3 p, iron::Quaternion q = {0, 0, 0, 1},
                        float trig = 0.f, float grip = 1.f,
                        bool primary = false, bool secondary = false) {
    TouchPlusInput in{};
    in.pose = {p, q};
    in.trigger = trig;
    in.grip = grip;
    in.btn_primary = primary;
    in.btn_secondary = secondary;
    return in;
}

void settleHands(StylishActionSim& sim,
                 iron::Vec3 head_p = {0.f, 1.66f, 0.f},
                 iron::Vec3 left_p = {-0.28f, 1.25f, -0.42f},
                 iron::Vec3 right_p = {0.28f, 1.25f, -0.42f},
                 int frames = 4) {
    const vesper::hands::Pose head{head_p, {0, 0, 0, 1}};
    for (int i = 0; i < frames; ++i) {
        sim.step(kDt, head, makeHand(left_p), makeHand(right_p));
    }
}

// Perform a deliberate coherent cut over 12 frames (133 ms > 95 ms, ~0.26 m travel).
void performDeliberateCut(StylishActionSim& sim, hands::Side side,
                          iron::Vec3 start_p, iron::Vec3 delta,
                          iron::Vec3 other_p, iron::Vec3 head_p = {0.f, 1.66f, 0.f},
                          bool two_handed_brace = false) {
    const vesper::hands::Pose head{head_p, {0, 0, 0, 1}};
    // Settle at start_p for 2 frames before sweeping
    for (int i = 0; i < 2; ++i) {
        const iron::Vec3 supp = two_handed_brace ? (start_p + iron::Vec3{-0.26f, 0.04f, -0.18f}) : other_p;
        if (side == hands::Side::Right) {
            sim.step(kDt, head, makeHand(supp, {0, 0, 0, 1}, 0.f, 1.f),
                     makeHand(start_p, {0, 0, 0, 1}, 0.f, 1.f));
        } else {
            sim.step(kDt, head, makeHand(start_p, {0, 0, 0, 1}, 0.f, 1.f),
                     makeHand(supp, {0, 0, 0, 1}, 0.f, 1.f));
        }
    }
    const int steps = 12;
    for (int i = 0; i <= steps; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(steps);
        const iron::Vec3 p = start_p + delta * t;
        const iron::Vec3 supp = two_handed_brace ? (p + iron::Vec3{-0.26f, 0.04f, -0.18f}) : other_p;
        if (side == hands::Side::Right) {
            sim.step(kDt, head, makeHand(supp, {0, 0, 0, 1}, 0.f, 1.f),
                     makeHand(p, {0, 0, 0, 1}, 0.f, 1.f));
        } else {
            sim.step(kDt, head, makeHand(p, {0, 0, 0, 1}, 0.f, 1.f),
                     makeHand(supp, {0, 0, 0, 1}, 0.f, 1.f));
        }
    }
    // Pause 2 frames to reset cut state cleanly
    for (int i = 0; i < 2; ++i) {
        const iron::Vec3 end_p = start_p + delta;
        const iron::Vec3 supp = two_handed_brace ? (end_p + iron::Vec3{-0.26f, 0.04f, -0.18f}) : other_p;
        if (side == hands::Side::Right) {
            sim.step(kDt, head, makeHand(supp), makeHand(end_p));
        } else {
            sim.step(kDt, head, makeHand(end_p), makeHand(supp));
        }
    }
}

// Perform a deliberate axial thrust along -Z (>= 9.5 cm, >= 55 ms, >= 3 samples).
void performAxialThrust(StylishActionSim& sim, hands::Side side,
                        iron::Vec3 start_p, iron::Vec3 other_p,
                        iron::Vec3 head_p = {0.f, 1.66f, 0.f}) {
    const vesper::hands::Pose head{head_p, {0, 0, 0, 1}};
    const int steps = 10;
    for (int i = 0; i <= steps; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(steps);
        const iron::Vec3 p = start_p + iron::Vec3{0.f, 0.f, -0.16f * t};
        if (side == hands::Side::Right) {
            sim.step(kDt, head, makeHand(other_p), makeHand(p));
        } else {
            sim.step(kDt, head, makeHand(p), makeHand(other_p));
        }
    }
    // Pull back 8 cm (> 6 cm) to ready next thrust
    for (int i = 1; i <= 6; ++i) {
        const float t = static_cast<float>(i) / 6.f;
        const iron::Vec3 p = start_p + iron::Vec3{0.f, 0.f, -0.16f + 0.10f * t};
        if (side == hands::Side::Right) {
            sim.step(kDt, head, makeHand(other_p), makeHand(p));
        } else {
            sim.step(kDt, head, makeHand(p), makeHand(other_p));
        }
    }
}

// ---------------------------------------------------------------------------
// Test 1: Quest 3 Touch Plus Controls & Playspace Locomotion Invariance
// ---------------------------------------------------------------------------
void test_quest3_and_playspace_invariance() {
    static_assert(!TouchPlusInput::kAllowStickLocomotion, "Zero artificial stick locomotion");
    auto sim = makeSim();
    settleHands(sim);

    // Clamp outside clearWalkingRoom
    const vesper::hands::Pose head_oob{{10.f, 1.66f, -10.f}, {0, 0, 0, 1}};
    sim.step(kDt, head_oob, makeHand({-0.25f, 1.25f, -0.4f}), makeHand({0.25f, 1.25f, -0.4f}));
    CHECK(sim.locomotion.isInsideClearRoom(sim.locomotion.head_stage_pos));

    // Reset and test stage pose shift (frameChange invariance)
    sim = makeSim();
    settleHands(sim);
    const float hp_before = sim.enemies[0].hp;
    const vesper::hands::Pose shifted_stage{{0.85f, 0.f, -0.65f}, {0, 0, 0, 1}};
    const vesper::hands::Pose head{{0.f, 1.66f, 0.f}, {0, 0, 0, 1}};
    sim.stepWithStagePose(kDt, shifted_stage, head,
                          makeHand({-0.28f, 1.25f, -0.42f}),
                          makeHand({0.28f, 1.25f, -0.42f}));
    CHECK(sim.q3.right().speed_mps < 0.01f);
    CHECK(!sim.q3.right().cut_qualified);
    CHECK(!sim.q3.right().thrust_qualified);
    CHECK(sim.enemies[0].hp == hp_before);
    CHECK(sim.witch_time_triggers == 0);
}

// ---------------------------------------------------------------------------
// Test 2: Bayonetta Witch Time (Last-Second Sidestep & Crouch within 140 ms)
// ---------------------------------------------------------------------------
void test_witch_time_sidestep_and_crouch() {
    auto sim = makeSim();
    settleHands(sim);

    const iron::Vec3 left_p{-0.28f, 1.25f, -0.42f};
    const iron::Vec3 right_p{0.28f, 1.25f, -0.42f};

    // 2a. Early sidestep BEFORE final 140 ms evades dodgeable sweep (0 dmg) WITHOUT Witch Time
    sim.startEnemyMeleeAttack(EnemySlot::Center, 0.50f, 22.f, {1, 0, 0}, true);
    for (int i = 0; i < 6; ++i) {
        sim.step(kDt, {{0.22f, 1.66f, 0.f}, {0, 0, 0, 1}}, makeHand(left_p), makeHand(right_p));
    }
    CHECK(!sim.witchTimeActive());
    // Let attack finish while staying sidestepped
    for (int i = 0; i < 50; ++i) {
        sim.step(kDt, {{0.22f, 1.66f, 0.f}, {0, 0, 0, 1}}, makeHand(left_p), makeHand(right_p));
    }
    CHECK(sim.player_hp == 100.f);
    CHECK(sim.normal_evades == 1);
    CHECK(sim.witch_time_triggers == 0);

    // Return to neutral center
    settleHands(sim, {0.f, 1.66f, 0.f}, left_p, right_p, 4);

    // 2b. Last-second physical sidestep (>= 16 cm) inside final 140 ms triggers Witch Time!
    sim.startEnemyMeleeAttack(EnemySlot::Center, 0.30f, 25.f, {1, 0, 0}, false);
    // Advance until remaining_s is ~0.09 s (inside final 140 ms)
    for (int i = 0; i < 19; ++i) {
        sim.step(kDt, {{0.f, 1.66f, 0.f}, {0, 0, 0, 1}}, makeHand(left_p), makeHand(right_p));
    }
    CHECK(sim.enemies[0].attack_remaining_s > 0.f &&
          sim.enemies[0].attack_remaining_s <= StylishActionSim::kWitchTimeWindowS);

    sim.q3.haptics.clear();
    // Execute physical sidestep of 22 cm right
    sim.step(kDt, {{0.22f, 1.66f, 0.f}, {0, 0, 0, 1}}, makeHand(left_p), makeHand(right_p));
    CHECK(sim.witchTimeActive());
    CHECK(std::abs(sim.worldTimeScale() - 0.22f) < 1e-4f);
    CHECK(sim.witch_time_remaining_s > 2.50f);
    CHECK(sim.witch_time_tint > 0.8f);
    CHECK(sim.witch_time_triggers == 1);
    CHECK(sim.q3.haptics.hasTag("witch_time"));

    // Verify world_time_s advances at 0.22x during Witch Time & player takes 0 damage
    const float w0 = sim.world_time_s;
    const float s0 = sim.sim_time_s;
    for (int i = 0; i < 90; ++i) { // 1.0 s real time
        sim.step(kDt, {{0.22f, 1.66f, 0.f}, {0, 0, 0, 1}}, makeHand(left_p), makeHand(right_p));
    }
    const float dw = sim.world_time_s - w0;
    const float ds = sim.sim_time_s - s0;
    CHECK(std::abs(dw - ds * 0.22f) < 0.01f);
    CHECK(sim.player_hp == 100.f);
    CHECK(sim.player_hits_taken == 0);

    // Let Witch Time expire (~1.7 s more)
    for (int i = 0; i < 165; ++i) {
        sim.step(kDt, {{0.f, 1.66f, 0.f}, {0, 0, 0, 1}}, makeHand(left_p), makeHand(right_p));
    }
    CHECK(!sim.witchTimeActive());
    CHECK(std::abs(sim.worldTimeScale() - 1.0f) < 1e-4f);

    // 2c. Last-second physical crouch (<= 1.15 m) against incoming bolt triggers Witch Time!
    sim.spawnEnemyBolt(EnemySlot::Center, {0.f, 1.66f, 0.f}, 6.0f, vesper::Ammo::Aether, false, 18.f);
    // Advance bolt until timeToPoint <= 0.125 s (inside final 140 ms Witch Time window)
    int safety = 0;
    while (sim.projectiles.back().active &&
           sim.projectiles.back().timeToPoint({0.f, 1.66f, 0.f}) > 0.125f &&
           safety++ < 60) {
        sim.step(kDt, {{0.f, 1.66f, 0.f}, {0, 0, 0, 1}}, makeHand(left_p), makeHand(right_p));
    }
    CHECK(sim.projectiles.back().active);
    CHECK(sim.projectiles.back().timeToPoint({0.f, 1.66f, 0.f}) <= StylishActionSim::kWitchTimeWindowS);
    // Crouch to 1.02 m (<= 1.15 m)
    sim.step(kDt, {{0.f, 1.02f, 0.f}, {0, 0, 0, 1}}, makeHand(left_p), makeHand(right_p));
    CHECK(sim.witchTimeActive());
    CHECK(sim.witch_time_triggers == 2);
    CHECK(sim.projectiles.back().evaded_by_witch_time);
    CHECK(sim.player_hp == 100.f);
}

// ---------------------------------------------------------------------------
// Test 3: Launcher, Off-Hand Pistol Air-Juggle, Repeat Decay, Switch Cancel & SSS
// ---------------------------------------------------------------------------
void test_launcher_air_juggle_and_sss() {
    auto sim = makeSim();
    settleHands(sim);

    const iron::Vec3 left_p{-0.28f, 1.25f, -0.42f};
    const iron::Vec3 right_p{0.28f, 1.25f, -0.42f};
    const vesper::hands::Pose head{{0.f, 1.66f, 0.f}, {0, 0, 0, 1}};

    // Force center enemy guard-broken and high HP so we can run a full SSS combo
    sim.enemies[0].max_hp = 1200.f;
    sim.enemies[0].hp = 1200.f;
    sim.enemies[0].guard = 0.f;
    sim.enemies[0].guard_broken = true;
    sim.enemies[0].guard_recover_s = 5.0f;

    // 3a. Upward 6DoF Sword Cut -> Launcher!
    performDeliberateCut(sim, hands::Side::Right,
                         {0.28f, 0.95f, -0.42f}, {0.02f, 0.36f, -0.02f}, left_p);
    CHECK(sim.enemies[0].airborne);
    CHECK(sim.enemies[0].altitude_m > 0.30f);
    CHECK(sim.total_launchers == 1);

    // 3b. Off-hand Pistol Juggle Shots sustain airborne height & climb Style rank
    float alt_before = sim.enemies[0].altitude_m;
    for (int shot = 0; shot < 3; ++shot) {
        // Wait a bit so gravity acts, then juggle-shoot with Left Pistol
        for (int f = 0; f < 10; ++f) {
            sim.step(kDt, head, makeHand(left_p, {0, 0, 0, 1}, 0.f, 1.f), makeHand(right_p));
        }
        sim.step(kDt, head, makeHand(left_p, {0, 0, 0, 1}, 0.95f, 1.f), makeHand(right_p));
        sim.step(kDt, head, makeHand(left_p, {0, 0, 0, 1}, 0.0f, 1.f), makeHand(right_p));
    }
    CHECK(sim.enemies[0].airborne);
    CHECK(sim.enemies[0].altitude_m > 0.30f);
    CHECK(sim.enemies[0].juggle_hits == 3);
    CHECK(sim.total_juggle_hits == 3);
    CHECK(alt_before > 0.f);
    // Repeat decay kicked in on 3rd identical PistolJuggle shot
    CHECK(sim.last_style_freshness < 0.60f);

    // 3c. Mid-combo Switch Cancel via B/Y quick-draw resets repeat decay & awards +SWITCH CANCEL!
    sim.step(kDt, head, makeHand(left_p, {0, 0, 0, 1}, 0.f, 1.f, false, true), makeHand(right_p));
    sim.step(kDt, head, makeHand(left_p, {0, 0, 0, 1}, 0.f, 1.f, false, false), makeHand(right_p));
    CHECK(sim.switch_cancels >= 1);
    CHECK(sim.last_style_freshness == 1.f);

    // 3d. Climb all the way to SSS via Witch Time + Royal Guard + Exceed + Royal Release + Ascension
    // Trigger Witch Time
    sim.startEnemyMeleeAttack(EnemySlot::Left, 0.20f, 20.f);
    for (int f = 0; f < 10; ++f) {
        sim.step(kDt, head, makeHand(left_p), makeHand(right_p));
    }
    sim.step(kDt, {{0.22f, 1.66f, 0.f}, {0, 0, 0, 1}}, makeHand(left_p), makeHand(right_p));
    CHECK(sim.witchTimeActive());

    // Equip Sainted Sabre (3) on Right and perform Royal Guard x2 + Royal Release
    sim.equipWeapon(hands::Side::Right, 3, true);
    for (int p = 0; p < 2; ++p) {
        sim.startEnemyMeleeAttack(EnemySlot::Right, 0.16f, 20.f, {0, 1, 0});
        for (int f = 0; f < 30 && sim.enemies[2].active_attack != EnemyAttackKind::None; ++f) {
            // Present vertical sword guard (+Y up)
            sim.step(kDt, {{0.22f, 1.66f, 0.f}, {0, 0, 0, 1}}, makeHand(left_p), makeHand(right_p));
        }
    }
    CHECK(sim.royal_charge >= 2);
    performAxialThrust(sim, hands::Side::Right, right_p, left_p, {0.22f, 1.66f, 0.f});
    CHECK(sim.royal_releases >= 1);

    // Activate Ossuary Ascension (A+B) once gauge >= 50
    CHECK(sim.ascension_gauge >= StylishActionSim::kAscensionMinActivate);
    sim.step(kDt, {{0.22f, 1.66f, 0.f}, {0, 0, 0, 1}},
             makeHand(left_p), makeHand(right_p, {0, 0, 0, 1}, 0.f, 1.f, true, true));
    CHECK(sim.ascension_active);
    CHECK(sim.peak_style_rank == StyleRank::SSS);
    CHECK(std::string(styleRankName(sim.peak_style_rank)) == "SSS");
}

// ---------------------------------------------------------------------------
// Test 4: Royal Guard (4 pips) & Royal Release (Axial Thrust + Lever Rifle)
// ---------------------------------------------------------------------------
void test_royal_guard_and_release() {
    auto sim = makeSim();
    settleHands(sim);
    sim.enemies[0].max_hp = 1200.f;
    sim.enemies[0].hp = 1200.f;

    const iron::Vec3 left_p{-0.28f, 1.25f, -0.42f};
    const iron::Vec3 right_p{0.28f, 1.25f, -0.42f};
    const vesper::hands::Pose head{{0.f, 1.66f, 0.f}, {0, 0, 0, 1}};

    // Bank 4 Royal Guard pips via perfect 6DoF Sword guard within 100 ms
    for (int pip = 0; pip < 4; ++pip) {
        sim.q3.haptics.clear();
        sim.startEnemyMeleeAttack(EnemySlot::Center, 0.22f, 25.f, {0, 1, 0});
        for (int f = 0; f < 25 && sim.enemies[0].active_attack != EnemyAttackKind::None; ++f) {
            sim.step(kDt, head, makeHand(left_p), makeHand(right_p));
        }
        CHECK(sim.q3.haptics.hasTag("parry_clang"));
    }
    CHECK(sim.royal_charge == 4);
    CHECK(sim.royal_guard_blocks == 4);
    CHECK(sim.player_hp == 100.f);

    // Spend all 4 pips via Axial Thrust (>= 9.5 cm)
    const float hp_before = sim.enemies[0].hp;
    sim.q3.haptics.clear();
    performAxialThrust(sim, hands::Side::Right, right_p, left_p);
    CHECK(sim.royal_charge == 0);
    CHECK(sim.royal_releases == 1);
    CHECK(sim.enemies[0].guard_broken);
    CHECK(sim.q3.haptics.hasTag("royal_release"));
    const float dmg_dealt = hp_before - sim.enemies[0].hp;
    CHECK(dmg_dealt > 120.f); // 4-pip multiplier (4.4x)

    // Bank 1 pip and spend via braced Lever Rifle shot
    sim.startEnemyMeleeAttack(EnemySlot::Center, 0.20f, 25.f, {0, 1, 0});
    for (int f = 0; f < 25 && sim.enemies[0].active_attack != EnemyAttackKind::None; ++f) {
        sim.step(kDt, head, makeHand(left_p), makeHand(right_p));
    }
    CHECK(sim.royal_charge == 1);

    sim.equipWeapon(hands::Side::Right, 20); // Comet Brood rifle
    // Brace with both hands (distance ~0.35 m)
    const iron::Vec3 r_grip{0.18f, 1.32f, -0.35f};
    const iron::Vec3 l_fore{0.08f, 1.32f, -0.68f};
    sim.step(kDt, head, makeHand(l_fore, {0, 0, 0, 1}, 0.f, 1.f), makeHand(r_grip, {0, 0, 0, 1}, 0.f, 1.f));
    CHECK(sim.q3.twoHandedBraced());
    const float hp_before_rifle = sim.enemies[0].hp;
    sim.step(kDt, head, makeHand(l_fore, {0, 0, 0, 1}, 0.f, 1.f), makeHand(r_grip, {0, 0, 0, 1}, 0.95f, 1.f));
    CHECK(sim.royal_charge == 0);
    CHECK(sim.royal_releases == 2);
    CHECK((hp_before_rifle - sim.enemies[0].hp) > 90.f);
}

// ---------------------------------------------------------------------------
// Test 5: Exceed Edge (1.45x Flame Cut) & Ossuary Ascension (HP Regen + Buffs)
// ---------------------------------------------------------------------------
void test_exceed_and_ascension() {
    auto sim = makeSim();
    settleHands(sim);
    sim.enemies[0].max_hp = 1000.f;
    sim.enemies[0].hp = 1000.f;

    const iron::Vec3 left_p{-0.28f, 1.25f, -0.42f};
    const iron::Vec3 right_p{0.28f, 1.25f, -0.42f};
    const vesper::hands::Pose head{{0.f, 1.66f, 0.f}, {0, 0, 0, 1}};

    // Normal cut with Sainted Sabre (base_damage = 26.f)
    const float hp0 = sim.enemies[0].hp;
    performDeliberateCut(sim, hands::Side::Right, {0.42f, 1.30f, -0.42f}, {-0.28f, -0.05f, 0.f}, left_p);
    const float normal_dmg = hp0 - sim.enemies[0].hp;
    CHECK(std::abs(normal_dmg - 26.f) < 0.1f);
    CHECK(sim.exceed_apex_timer_s > 0.f);

    // Pull Trigger at sword-cut apex -> +EXCEED!
    sim.q3.haptics.clear();
    sim.step(kDt, head, makeHand(left_p), makeHand({0.14f, 1.25f, -0.42f}, {0, 0, 0, 1}, 0.95f, 1.f));
    sim.step(kDt, head, makeHand(left_p), makeHand({0.14f, 1.25f, -0.42f}, {0, 0, 0, 1}, 0.0f, 1.f));
    CHECK(sim.exceed_charges == 1);
    CHECK(sim.exceed_revs == 1);
    CHECK(sim.q3.haptics.hasTag("exceed_rev"));

    // Next sword cut consumes Exceed for 1.45x flame cut!
    const float hp1 = sim.enemies[0].hp;
    performDeliberateCut(sim, hands::Side::Right, {0.14f, 1.25f, -0.42f}, {0.28f, 0.04f, 0.f}, left_p);
    const float exceed_dmg = hp1 - sim.enemies[0].hp;
    CHECK(std::abs(exceed_dmg - 26.f * 1.45f) < 0.2f);
    CHECK(sim.exceed_charges == 0);
    CHECK(sim.exceed_cuts_landed == 1);

    // Ossuary Ascension via Left X+Y chord: HP regen + 1.35x damage
    sim.player_hp = 68.f;
    sim.ascension_gauge = 80.f;
    sim.q3.haptics.clear();
    sim.step(kDt, head, makeHand(left_p, {0, 0, 0, 1}, 0.f, 1.f, true, true), makeHand(right_p));
    CHECK(sim.ascension_active);
    CHECK(sim.ascension_activations == 1);
    CHECK(sim.q3.haptics.hasTag("ascension_burst"));

    for (int f = 0; f < 90; ++f) { // 1.0 s regen (+8 HP/s)
        sim.step(kDt, head, makeHand(left_p), makeHand(right_p));
    }
    CHECK(sim.player_hp > 75.f);

    const float hp2 = sim.enemies[0].hp;
    performDeliberateCut(sim, hands::Side::Right, {0.42f, 1.30f, -0.42f}, {-0.28f, -0.04f, 0.f}, left_p);
    const float asc_dmg = hp2 - sim.enemies[0].hp;
    CHECK(std::abs(asc_dmg - 26.f * 1.35f) < 0.25f);
}

// ---------------------------------------------------------------------------
// Test 6: Strict 4-Weapon Rules across ALL 24/24 kRoster24 Weapons
// ---------------------------------------------------------------------------
void test_strict_4_weapon_rules_all_24() {
    auto sim = makeSim();
    const vesper::hands::Pose head{{0.f, 1.66f, 0.f}, {0, 0, 0, 1}};
    const iron::Vec3 left_p{-0.28f, 1.25f, -0.42f};
    const iron::Vec3 right_p{0.28f, 1.25f, -0.42f};

    int tested_weapons = 0;

    // --- 6a. All 6 Swords (0..5): deliberate cut accepted, wrist oscillation rejected ---
    for (int idx = 0; idx < 6; ++idx) {
        sim = makeSim();
        sim.equipWeapon(hands::Side::Right, idx);
        settleHands(sim);
        const float hp0 = sim.enemies[0].hp;
        // Rapid alternating wrist oscillation (reverses every 2 frames) -> MUST NOT qualify
        for (int i = 0; i < 16; ++i) {
            const float dx = ((i / 2) % 2 == 0) ? 0.04f : -0.04f;
            sim.step(kDt, head, makeHand(left_p), makeHand({0.28f + dx, 1.25f, -0.42f}));
        }
        CHECK(sim.enemies[0].hp == hp0);

        // Deliberate coherent cut -> MUST qualify
        performDeliberateCut(sim, hands::Side::Right, {0.42f, 1.30f, -0.42f}, {-0.30f, -0.05f, 0.f}, left_p);
        CHECK(sim.enemies[0].hp < hp0);
        ++tested_weapons;
    }

    // --- 6b. All 6 Pistols (12..17): 4/5/6/8/10/12 capacities, round-preserving open, 5 Ammo, Bolt-Catch Riposte ---
    const std::array<vesper::Ammo, 5> all_ammo{
        vesper::Ammo::Plain, vesper::Ammo::Heavy, vesper::Ammo::Cinder,
        vesper::Ammo::Bile, vesper::Ammo::Aether};
    for (int idx = 12; idx < 18; ++idx) {
        sim = makeSim();
        sim.equipWeapon(hands::Side::Left, idx);
        settleHands(sim);
        auto* pst = sim.activePistol(hands::Side::Left);
        CHECK(pst != nullptr);
        const uint8_t cap = kRoster24[static_cast<size_t>(idx)].capacity;
        CHECK(pst->capacity == cap);
        CHECK(pst->loadedCount() == static_cast<int>(cap));

        // Fire 2 rounds
        for (int s = 0; s < 2; ++s) {
            sim.step(kDt, head, makeHand(left_p, {0, 0, 0, 1}, 0.95f, 1.f), makeHand(right_p));
            sim.step(kDt, head, makeHand(left_p, {0, 0, 0, 1}, 0.0f, 1.f), makeHand(right_p));
        }
        CHECK(pst->loadedCount() == static_cast<int>(cap) - 2);

        // Open cylinder -> MUST preserve remaining loaded rounds!
        CHECK(sim.openPistolCylinder(hands::Side::Left));
        CHECK(pst->loadedCount() == static_cast<int>(cap) - 2);
        // Load 1 round of cycling ammo type (covers all 5 vesper::Ammo across the 6 pistols)
        const vesper::Ammo chosen = all_ammo[static_cast<size_t>(idx - 12) % 5u];
        CHECK(sim.loadPistolRound(hands::Side::Left, chosen));
        CHECK(pst->loadedCount() == static_cast<int>(cap) - 1);
        CHECK(sim.closePistolCylinder(hands::Side::Left));

        // Bolt-Catch Free Riposte: catches bolt (+1 round up to capacity), fires Free Riposte consuming 0 rounds!
        sim.spawnEnemyBolt(EnemySlot::Center, left_p, 7.0f, vesper::Ammo::Aether, true, 14.f);
        for (int f = 0; f < 45 && !pst->free_riposte_ready; ++f) {
            sim.step(kDt, head, makeHand(left_p), makeHand(right_p));
        }
        CHECK(pst->free_riposte_ready);
        CHECK(pst->loadedCount() == static_cast<int>(cap));
        const int rounds_before_riposte = pst->loadedCount();
        sim.step(kDt, head, makeHand(left_p, {0, 0, 0, 1}, 0.95f, 1.f), makeHand(right_p));
        sim.step(kDt, head, makeHand(left_p, {0, 0, 0, 1}, 0.0f, 1.f), makeHand(right_p));
        CHECK(!pst->free_riposte_ready);
        CHECK(pst->loadedCount() == rounds_before_riposte); // 0 rounds consumed!
        CHECK(sim.total_free_ripostes == 1);
        ++tested_weapons;
    }

    // --- 6c. All 6 Polearms (6..11): strictly 2H braced + 3-mode PolearmSpin ---
    for (int idx = 6; idx < 12; ++idx) {
        sim = makeSim();
        sim.equipWeapon(hands::Side::Right, idx);
        settleHands(sim);

        // Unbraced swing MUST be rejected!
        const float hp_unbraced = sim.enemies[0].hp;
        for (int i = 0; i <= 12; ++i) {
            const float t = static_cast<float>(i) / 12.f;
            sim.step(kDt, head,
                     makeHand(left_p, {0, 0, 0, 1}, 0.f, 0.f), // support grip NOT held
                     makeHand({0.42f - 0.30f * t, 1.30f, -0.42f}, {0, 0, 0, 1}, 0.f, 1.f));
        }
        CHECK(sim.enemies[0].hp == hp_unbraced);
        CHECK(sim.unbraced_rejections >= 1);

        // Mode 1: Braced fluid cut deals HP + guard damage
        performDeliberateCut(sim, hands::Side::Right, {0.42f, 1.25f, -0.42f}, {-0.30f, 0.0f, 0.f},
                             left_p, {0.f, 1.66f, 0.f}, true);
        CHECK(sim.enemies[0].hp < hp_unbraced);

        // Mode 2: Overhead horizontal PolearmSpin revolution -> STRICTLY 0.0 HP damage, guard shatter only!
        const float hp_before_sweep = sim.enemies[0].hp;
        const float grd_before_sweep = sim.enemies[0].guard;
        const float r = 0.24f;
        const iron::Vec3 pivot{0.f, 1.78f, -0.35f}; // overhead (relative.y > -0.10)
        for (int i = 0; i < 60 && sim.polearm_guard_sweeps == 0; ++i) {
            const float ang = static_cast<float>(i) * 0.14f;
            const iron::Vec3 d{std::cos(ang) * r, 0.f, std::sin(ang) * r};
            sim.step(kDt, head, makeHand(pivot + d), makeHand(pivot - d));
        }
        CHECK(sim.polearm_guard_sweeps == 1);
        CHECK(sim.enemies[0].hp == hp_before_sweep); // STRICTLY 0.0 HP damage!
        CHECK(sim.enemies[0].guard < grd_before_sweep);

        // Mode 3: Front pinwheel PolearmSpin::shield -> projectile-only deflect (0 HP, 0 guard to enemies)
        sim.polearm_spin = {};
        const float hp_before_spin = sim.enemies[0].hp;
        const float grd_before_spin = sim.enemies[0].guard;
        const iron::Vec3 front_pivot{0.f, 1.40f, -0.42f};
        for (int i = 0; i < 30; ++i) {
            const float ang = static_cast<float>(i) * 0.14f;
            const iron::Vec3 d{std::cos(ang) * 0.20f, std::sin(ang) * 0.20f, 0.f};
            sim.step(kDt, head, makeHand(front_pivot + d), makeHand(front_pivot - d));
        }
        CHECK(sim.polearm_spin.shield);
        sim.spawnEnemyBolt(EnemySlot::Center, front_pivot, 7.5f, vesper::Ammo::Aether, false, 15.f);
        for (int i = 30; i < 65 && sim.polearm_spin_deflects == 0; ++i) {
            const float ang = static_cast<float>(i) * 0.14f;
            const iron::Vec3 d{std::cos(ang) * 0.20f, std::sin(ang) * 0.20f, 0.f};
            sim.step(kDt, head, makeHand(front_pivot + d), makeHand(front_pivot - d));
        }
        CHECK(sim.polearm_spin_deflects == 1);
        CHECK(sim.enemies[0].hp == hp_before_spin);       // 0 HP to enemies
        CHECK(sim.enemies[0].guard == grd_before_spin);   // 0 guard to enemies
        ++tested_weapons;
    }

    // --- 6d. All 6 Lever-Action Rifles (18..23): braced + Trigger-held RifleLeverGesture + release gate ---
    for (int idx = 18; idx < 24; ++idx) {
        sim = makeSim();
        sim.equipWeapon(hands::Side::Right, idx);
        const iron::Vec3 r_grip{0.18f, 1.32f, -0.35f};
        const iron::Vec3 l_fore{0.08f, 1.32f, -0.68f};

        // Unbraced trigger pull MUST be rejected!
        sim.step(kDt, head, makeHand(l_fore, {0, 0, 0, 1}, 0.f, 0.f), makeHand(r_grip, {0, 0, 0, 1}, 0.f, 1.f));
        sim.step(kDt, head, makeHand(l_fore, {0, 0, 0, 1}, 0.f, 0.f), makeHand(r_grip, {0, 0, 0, 1}, 0.95f, 1.f));
        CHECK(sim.unbraced_rejections >= 1);
        CHECK(sim.activeRifle(hands::Side::Right)->chambered.has_value());

        // Release trigger, brace, and fire the chambered round
        sim.step(kDt, head, makeHand(l_fore, {0, 0, 0, 1}, 0.f, 1.f), makeHand(r_grip, {0, 0, 0, 1}, 0.0f, 1.f));
        CHECK(sim.q3.twoHandedBraced());
        const float hp_before = sim.enemies[0].hp;
        sim.step(kDt, head, makeHand(l_fore, {0, 0, 0, 1}, 0.f, 1.f), makeHand(r_grip, {0, 0, 0, 1}, 0.95f, 1.f));
        CHECK(sim.enemies[0].hp < hp_before);
        CHECK(!sim.activeRifle(hands::Side::Right)->chambered.has_value());

        // Side-port load 1 round of Cinder
        CHECK(sim.loadRifleRound(hands::Side::Right, vesper::Ammo::Cinder));

        // Keep Trigger HELD and perform manual RifleLeverGesture (down-and-back out-and-back stroke)
        sim.q3.haptics.clear();
        for (int i = 1; i <= 10; ++i) {
            const float t = static_cast<float>(i) / 10.f;
            const iron::Vec3 down_back = r_grip + iron::Vec3{0.f, -0.11f * t, 0.06f * t};
            sim.step(kDt, head, makeHand(l_fore, {0, 0, 0, 1}, 0.f, 1.f),
                     makeHand(down_back, {0, 0, 0, 1}, 0.95f, 1.f));
        }
        for (int i = 1; i <= 10 && sim.rifle_lever_cycles == 0; ++i) {
            const float t = static_cast<float>(i) / 10.f;
            const iron::Vec3 ret = r_grip + iron::Vec3{0.f, -0.11f * (1.f - t), 0.06f * (1.f - t)};
            sim.step(kDt, head, makeHand(l_fore, {0, 0, 0, 1}, 0.f, 1.f),
                     makeHand(ret, {0, 0, 0, 1}, 0.95f, 1.f));
        }
        CHECK(sim.rifle_lever_cycles == 1);
        CHECK(sim.q3.haptics.hasTag("lever_snap"));
        CHECK(sim.activeRifle(hands::Side::Right)->chambered.has_value());
        CHECK(sim.activeRifle(hands::Side::Right)->must_release_trigger_to_fire);

        // Release gate: while trigger stays held, rifle MUST NOT fire
        const float hp_gated = sim.enemies[0].hp;
        sim.step(kDt, head, makeHand(l_fore, {0, 0, 0, 1}, 0.f, 1.f), makeHand(r_grip, {0, 0, 0, 1}, 0.95f, 1.f));
        CHECK(sim.enemies[0].hp == hp_gated);

        // Release trigger -> gate clears -> fresh press fires newly chambered round!
        sim.step(kDt, head, makeHand(l_fore, {0, 0, 0, 1}, 0.f, 1.f), makeHand(r_grip, {0, 0, 0, 1}, 0.0f, 1.f));
        CHECK(!sim.activeRifle(hands::Side::Right)->must_release_trigger_to_fire);
        sim.step(kDt, head, makeHand(l_fore, {0, 0, 0, 1}, 0.f, 1.f), makeHand(r_grip, {0, 0, 0, 1}, 0.95f, 1.f));
        CHECK(sim.enemies[0].hp < hp_gated);
        ++tested_weapons;
    }

    CHECK(tested_weapons == 24);
}

// ---------------------------------------------------------------------------
// Test 7: Physical Q3HolsterSlot Hip/Chest Sling Switch Cancel
// ---------------------------------------------------------------------------
void test_physical_holster_switch_cancel() {
    auto sim = makeSim();
    settleHands(sim);

    const vesper::hands::Pose head{{0.f, 1.66f, 0.f}, {0, 0, 0, 1}};
    const iron::Vec3 left_p{-0.28f, 1.25f, -0.42f};

    // Land a sword cut to enter active combo
    performDeliberateCut(sim, hands::Side::Right, {0.42f, 1.30f, -0.42f}, {-0.28f, -0.05f, 0.f}, left_p);
    CHECK(sim.combo_timer_s > 0.f);

    // Move Right hand to ChestRight holster (holds Comet Brood 20) and press B
    const iron::Vec3 chest_r = sim.q3.holsterWorldPos(Q3HolsterSlot::ChestRight);
    CHECK(sim.q3.tracking.isInOpticalCone(sim.q3.rig.head, chest_r));
    sim.step(kDt, head, makeHand(left_p), makeHand(chest_r, {0, 0, 0, 1}, 0.f, 1.f, false, true));
    CHECK(sim.equippedWeapon(hands::Side::Right) == 20);
    CHECK(sim.switch_cancels == 1);
    CHECK(sim.q3.haptics.hasTag("holster_swap"));
}

} // namespace

int main() {
    test_quest3_and_playspace_invariance();
    test_witch_time_sidestep_and_crouch();
    test_launcher_air_juggle_and_sss();
    test_royal_guard_and_release();
    test_exceed_and_ascension();
    test_strict_4_weapon_rules_all_24();
    test_physical_holster_switch_cancel();

    std::cout << "[PASS] Iteration 09 — Ossuary Stylish Action: " << g_checks
              << " checks passed (24/24 weapons verified, 0 failures).\n";
    return 0;
}
