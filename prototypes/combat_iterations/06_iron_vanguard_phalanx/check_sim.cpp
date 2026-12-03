// Verification suite for Iteration 06 — Iron Vanguard Phalanx.
// Exercises 3-enemy 180-deg guard rails, Quest 3 Touch Plus haptics & controls,
// all 4 Vesper weapon rules, real PlayspaceLocomotion physical turning/evasion
// & frameChange invariance, and all 24/24 kRoster24 weapons.
#include "sim.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>

using namespace vesper;
using namespace vesper::vr;
using namespace vesper::vr::combat_iter;
using namespace vesper::vr::combat_iter::quest3;
using namespace vesper::vr::combat_iter::iter06;

namespace {

int g_checks = 0;

void check(bool cond, const char* msg) {
    ++g_checks;
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        std::exit(1);
    }
}

PhysicalRoom makeTestRoom() {
    PhysicalRoom room{};
    room.floor = {
        {-2.0f, 0.f, -2.0f},
        { 2.0f, 0.f, -2.0f},
        { 2.0f, 0.f,  2.0f},
        {-2.0f, 0.f,  2.0f},
    };
    return room;
}

dungeon::Playspace makeTestStage() {
    dungeon::Playspace stage{};
    stage.width = 3.2f;
    stage.depth = 3.2f;
    return stage;
}

// Builds a quaternion whose local -Z axis points along desired_dir (normalized).
iron::Quaternion orientForwardAlong(iron::Vec3 desired_dir) {
    const iron::Vec3 d = iron::unit(desired_dir, {0, 0, -1});
    const iron::Vec3 base{0, 0, -1};
    const float c = std::clamp(iron::dot(base, d), -1.f, 1.f);
    if (c > 0.9999f) return {0, 0, 0, 1};
    if (c < -0.9999f) return hands::axisAngle({0, 1, 0}, iron::pi);
    const iron::Vec3 axis = iron::unit(iron::cross(base, d), {0, 1, 0});
    return hands::axisAngle(axis, std::acos(c));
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

void testGuardRailsAndInterruptSwap() {
    IronVanguardPhalanxSim sim{};
    check(sim.reset(makeTestRoom(), makeTestStage()), "sim.reset succeeds");
    static_assert(!TouchPlusInput::kAllowStickLocomotion, "stick locomotion must be disabled");

    const hands::Pose head{{0.f, 1.66f, 0.f}, {0, 0, 0, 1}};
    const float dt = 1.f / 90.f;

    // 1. Misaligned blade (> 35 deg) against Vertical rail (needs horizontal axis (1,0,0))
    sim.startGuardRailAttack(PhalanxSlot::Lead, GuardRailType::Vertical, 0.35f, 18.f);
    // Point sword straight up (0,1,0) -> 90 deg off horizontal -> must NOT lock
    const auto vertical_q = orientForwardAlong({0.f, 1.f, 0.f});
    for (int i = 0; i < 10; ++i) {
        sim.step(dt, head,
                 makeHand({-0.24f, 1.28f, -0.45f}),
                 makeHand({ 0.24f, 1.32f, -0.48f}, vertical_q));
    }
    check(!sim.enemies[0].rail_locked, "misaligned sword (>35 deg) does not rail-lock");
    check(sim.rail_locks == 0, "no rail_lock emitted when misaligned");

    // 2. Align sword within <= 35 deg of Vertical rail (horizontal axis (1,0,0))
    sim.q3.haptics.clear();
    const auto horiz_q = orientForwardAlong({1.f, 0.15f, 0.f}); // ~8.5 deg off horizontal
    for (int i = 0; i < 30; ++i) {
        sim.step(dt, head,
                 makeHand({-0.24f, 1.28f, -0.45f}),
                 makeHand({ 0.24f, 1.32f, -0.48f}, horiz_q));
    }
    check(sim.rail_locks >= 1, "aligned sword triggers rail_lock");
    check(sim.q3.haptics.hasTag("rail_lock"), "Touch Plus rail_lock haptic emitted");
    check(sim.rail_parries == 1, "aligned rail meets impact and triggers parry");
    check(sim.q3.haptics.hasTag("parry_clang"), "Touch Plus parry_clang haptic emitted");
    check(sim.player_hp == sim.player_max_hp, "rail parry negates all HP damage");
    check(sim.interruptSwapActive(), "rail parry opens Interrupt-Swap Counter window");

    // 3. Interrupt-Swap Counter with off-hand Pistol against LeftFlanker in Flanker Interrupt window
    sim.openFlankerInterrupt(PhalanxSlot::LeftFlanker, 1.2f);
    const float flanker_hp_before = sim.enemies[1].hp;
    const auto aim_left_q = orientForwardAlong(sim.enemyDirectionXZ(sim.enemies[1]));
    sim.step(dt, head,
             makeHand({-0.24f, 1.32f, -0.45f}, aim_left_q, 0.0f, 1.f),
             makeHand({ 0.24f, 1.32f, -0.48f}, horiz_q, 0.0f, 1.f));
    sim.step(dt, head,
             makeHand({-0.24f, 1.32f, -0.45f}, aim_left_q, 0.95f, 1.f),
             makeHand({ 0.24f, 1.32f, -0.48f}, horiz_q, 0.0f, 1.f));
    check(sim.interrupt_swap_counters == 1, "off-hand pistol triggers Interrupt-Swap Counter");
    check(!sim.enemies[1].flanker_interrupt_open, "flanker interrupt broken by pistol counter");
    check(sim.enemies[1].hp < flanker_hp_before - 40.f, "interrupt-swap pistol deals bonus damage");

    // 4. Verify DiagonalRightToLeft, DiagonalLeftToRight, and Horizontal guard rails
    for (GuardRailType rt : {GuardRailType::DiagonalRightToLeft,
                             GuardRailType::DiagonalLeftToRight,
                             GuardRailType::Horizontal}) {
        const int parries_before = sim.rail_parries;
        sim.startGuardRailAttack(PhalanxSlot::Lead, rt, 0.30f, 18.f);
        const iron::Vec3 axis = sim.railGuardAxisWorld(sim.enemies[0]);
        const auto align_q = orientForwardAlong(axis);
        for (int i = 0; i < 32; ++i) {
            sim.step(dt, head,
                     makeHand({-0.24f, 1.28f, -0.45f}, {0, 0, 0, 1}, 0.f, 1.f),
                     makeHand({ 0.24f, 1.32f, -0.48f}, align_q, 0.f, 1.f));
        }
        check(sim.rail_parries == parries_before + 1, "each directional guard rail type parries cleanly");
    }
}

void testSwordDeliberateCutsAndThrusts() {
    IronVanguardPhalanxSim sim{};
    sim.reset(makeTestRoom(), makeTestStage());
    sim.equipWeapon(hands::Side::Right, 0); // hourhand_rapier
    const hands::Pose head{{0.f, 1.66f, 0.f}, {0, 0, 0, 1}};
    const float dt = 1.f / 90.f;
    const iron::Quaternion fwd_q{0, 0, 0, 1};

    // Micro-wiggle oscillation must NOT qualify as a cut
    for (int i = 0; i < 20; ++i) {
        const float wx = (i % 2 == 0) ? 0.22f : 0.26f;
        sim.step(dt, head, makeHand({-0.24f, 1.28f, -0.45f}), makeHand({wx, 1.32f, -0.48f}, fwd_q));
    }
    check(sim.sword_cuts == 0, "micro-wiggle does not register a sword cut");

    // Deliberate cut (>= 95 ms, >= 13 cm coherent sweep)
    for (int i = 0; i < 16; ++i) {
        const float x = -0.15f + 0.035f * static_cast<float>(i);
        sim.step(dt, head, makeHand({-0.24f, 1.28f, -0.45f}), makeHand({x, 1.32f, -0.52f}, fwd_q));
    }
    check(sim.sword_cuts >= 1, "deliberate 6DoF sword cut registers");

    // Deliberate axial thrust (>= 9.5 cm forward along -Z, >= 55 ms, >= 3 samples)
    for (int i = 0; i < 4; ++i) {
        sim.step(dt, head, makeHand({-0.24f, 1.28f, -0.45f}), makeHand({0.18f, 1.32f, -0.35f}, fwd_q));
    }
    for (int i = 1; i <= 10; ++i) {
        const float z = -0.35f - 0.022f * static_cast<float>(i);
        sim.step(dt, head, makeHand({-0.24f, 1.28f, -0.45f}), makeHand({0.18f, 1.32f, z}, fwd_q));
    }
    check(sim.sword_thrusts >= 1, "deliberate 6DoF axial thrust registers");
}

void testPistolCylindersAndBoltCatch() {
    IronVanguardPhalanxSim sim{};
    sim.reset(makeTestRoom(), makeTestStage());
    const hands::Pose head{{0.f, 1.66f, 0.f}, {0, 0, 0, 1}};
    const float dt = 1.f / 90.f;

    // Verify all 6 pistols have exact capacities: 6, 10, 4, 5, 8, 12
    const std::array<uint8_t, 6> expected_caps{6, 10, 4, 5, 8, 12};
    for (size_t i = 0; i < 6; ++i) {
        const int widx = 12 + static_cast<int>(i);
        check(kRoster24[static_cast<size_t>(widx)].capacity == expected_caps[i],
              "pistol Night Study capacity matches roster");
        check(sim.pistol_states[i].capacity == expected_caps[i],
              "pistol cylinder state initialized with exact capacity");
        check(sim.pistol_states[i].loadedCount() == expected_caps[i],
              "pistol starts full");
    }

    // Equip QuadMagnum (14, capacity 4) on Left hand
    sim.equipWeapon(hands::Side::Left, 14);
    auto* ps = sim.pistolStateForWeapon(14);
    check(ps != nullptr && ps->capacity == 4, "QuadMagnum has 4 chambers");

    // Fire 2 rounds -> 2 rounds left
    sim.step(dt, head, makeHand({-0.22f, 1.32f, -0.45f}, {0, 0, 0, 1}, 0.f, 1.f), makeHand({0.25f, 1.32f, -0.45f}));
    for (int s = 0; s < 2; ++s) {
        sim.step(dt, head, makeHand({-0.22f, 1.32f, -0.45f}, {0, 0, 0, 1}, 0.95f, 1.f), makeHand({0.25f, 1.32f, -0.45f}));
        sim.step(dt, head, makeHand({-0.22f, 1.32f, -0.45f}, {0, 0, 0, 1}, 0.0f, 1.f), makeHand({0.25f, 1.32f, -0.45f}));
    }
    check(ps->loadedCount() == 2, "firing 2 rounds leaves 2 in 4-round cylinder");

    // Press X (Left btn_primary) to cycle vesper::Ammo -> Heavy
    sim.step(dt, head, makeHand({-0.22f, 1.32f, -0.45f}, {0, 0, 0, 1}, 0.f, 1.f, true, false), makeHand({0.25f, 1.32f, -0.45f}));
    sim.step(dt, head, makeHand({-0.22f, 1.32f, -0.45f}, {0, 0, 0, 1}, 0.f, 1.f, false, false), makeHand({0.25f, 1.32f, -0.45f}));
    check(ps->selected_ammo == vesper::Ammo::Heavy, "A/X cycles pistol ammo to Heavy");

    // Press Y (Left btn_secondary) to open cylinder latch -> preserves remaining 2 rounds!
    sim.step(dt, head, makeHand({-0.22f, 1.32f, -0.45f}, {0, 0, 0, 1}, 0.f, 1.f, false, true), makeHand({0.25f, 1.32f, -0.45f}));
    sim.step(dt, head, makeHand({-0.22f, 1.32f, -0.45f}, {0, 0, 0, 1}, 0.f, 1.f, false, false), makeHand({0.25f, 1.32f, -0.45f}));
    check(ps->latch_open, "B/Y opens cylinder latch");
    check(ps->loadedCount() == 2, "opening latch preserves existing rounds");

    // Load 1 Heavy round while open, then close latch with Y
    check(sim.loadPistolRound(hands::Side::Left), "load 1 round while latch open");
    check(ps->loadedCount() == 3, "cylinder now holds 3 preserved+loaded rounds");
    sim.step(dt, head, makeHand({-0.22f, 1.32f, -0.45f}, {0, 0, 0, 1}, 0.f, 1.f, false, true), makeHand({0.25f, 1.32f, -0.45f}));
    sim.step(dt, head, makeHand({-0.22f, 1.32f, -0.45f}, {0, 0, 0, 1}, 0.f, 1.f, false, false), makeHand({0.25f, 1.32f, -0.45f}));
    check(!ps->latch_open && ps->loadedCount() == 3, "closing latch preserves all 3 rounds");

    // Bolt-Catch Free Riposte: spawn marked bolt aimed directly at left pistol hand
    const iron::Vec3 pistol_pos{-0.22f, 1.32f, -0.45f};
    sim.spawnVolleyBolt(PhalanxSlot::Lead, pistol_pos, 4.5f, vesper::Ammo::Aether, true);
    for (int i = 0; i < 60 && sim.pistol_bolt_catches == 0; ++i) {
        sim.step(dt, head, makeHand(pistol_pos, {0, 0, 0, 1}, 0.f, 1.f), makeHand({0.25f, 1.32f, -0.45f}));
    }
    check(sim.pistol_bolt_catches == 1, "pistol physically catches marked bolt");
    check(ps->free_riposte_ready, "bolt catch primes free Riposte");
    const int rounds_after_catch = ps->loadedCount();
    check(rounds_after_catch == 4, "bolt catch chambers +1 round into empty slot");

    // Fire Free Riposte -> does NOT consume cylinder round!
    sim.step(dt, head, makeHand(pistol_pos, {0, 0, 0, 1}, 0.95f, 1.f), makeHand({0.25f, 1.32f, -0.45f}));
    check(sim.pistol_free_ripostes == 1, "free Riposte fired");
    check(ps->loadedCount() == rounds_after_catch, "free Riposte consumes 0 cylinder rounds");
}

void testPolearmStrictThreeModes() {
    IronVanguardPhalanxSim sim{};
    sim.reset(makeTestRoom(), makeTestStage());
    sim.equipWeapon(hands::Side::Right, 10); // sunken_abbot (Proscenium Shear-Halberd)
    sim.equipWeapon(hands::Side::Left, -1);
    const hands::Pose head{{0.f, 1.66f, 0.f}, {0, 0, 0, 1}};
    const float dt = 1.f / 90.f;

    // Unbraced (left grip = 0) must NOT cleave
    for (int i = 0; i < 16; ++i) {
        const float x = -0.15f + 0.035f * static_cast<float>(i);
        sim.step(dt, head,
                 makeHand({x - 0.18f, 1.30f, -0.50f}, {0, 0, 0, 1}, 0.f, 0.f), // unbraced!
                 makeHand({x + 0.18f, 1.30f, -0.50f}, {0, 0, 0, 1}, 0.f, 1.f));
    }
    check(!sim.q3.twoHandedBraced(), "polearm is not braced when support grip released");
    check(sim.polearm_cleaves == 0, "unbraced polearm cannot cleave");

    // Mode 1: Braced fluid cleave -> deals HP + guard damage
    const float lead_hp_before = sim.enemies[0].hp;
    for (int i = 0; i < 18; ++i) {
        const float x = -0.22f + 0.036f * static_cast<float>(i);
        sim.step(dt, head,
                 makeHand({x - 0.12f, 1.30f, -0.52f}, {0, 0, 0, 1}, 0.f, 1.f),
                 makeHand({x + 0.18f, 1.30f, -0.52f}, {0, 0, 0, 1}, 0.f, 1.f));
    }
    check(sim.polearm_cleaves >= 1, "braced polearm fluid cleave succeeds");
    check(sim.enemies[0].hp < lead_hp_before, "polearm fluid cleave deals HP damage");

    // Mode 2: Broad horizontal PolearmSpin overhead sweep -> STRICT 0.0 HP damage, multi-enemy guard shatter!
    sim.reset(makeTestRoom(), makeTestStage());
    sim.equipWeapon(hands::Side::Right, 10);
    sim.equipWeapon(hands::Side::Left, -1);
    const std::array<float, 3> hp_before{sim.enemies[0].hp, sim.enemies[1].hp, sim.enemies[2].hp};
    const std::array<float, 3> guard_before{sim.enemies[0].guard, sim.enemies[1].guard, sim.enemies[2].guard};

    // Wind a full horizontal overhead shaft revolution (> 4.7 rad)
    for (int i = 0; i < 65 && sim.polearm_guard_shatters == 0; ++i) {
        const float angle = 0.12f * static_cast<float>(i);
        const iron::Vec3 center{0.f, 1.72f, -0.32f};
        const iron::Vec3 half{0.20f * std::cos(angle), 0.f, 0.20f * std::sin(angle)};
        sim.step(dt, head,
                 makeHand(center + half, {0, 0, 0, 1}, 0.f, 1.f),
                 makeHand(center - half, {0, 0, 0, 1}, 0.f, 1.f));
    }
    check(sim.polearm_guard_shatters >= 1, "polearm horizontal sweep triggers multi-enemy guard shatter");
    check(sim.polearm_sweep_hp_dealt == 0.0f, "polearm guard-shatter sweep deals strictly 0.0 HP damage");
    for (size_t i = 0; i < 3; ++i) {
        check(sim.enemies[i].hp == hp_before[i], "enemy HP untouched by polearm guard-shatter sweep");
        check(sim.enemies[i].guard < guard_before[i], "all 3 phalanx enemies lose guard from sweep");
    }

    // Mode 3: Front pinwheel spin -> Projectile-ONLY shield (0.0 HP, 0.0 guard to enemies)
    sim.reset(makeTestRoom(), makeTestStage());
    sim.equipWeapon(hands::Side::Right, 8); // mourning_oar (TwinBladeSpin)
    sim.equipWeapon(hands::Side::Left, -1);
    const float e0_hp = sim.enemies[0].hp;
    const float e0_guard = sim.enemies[0].guard;

    // Spin shaft in front vertical plane (normal = -Z, pivot held steady at (0, 1.38, -0.45))
    bool spawned = false;
    for (int i = 0; i < 80 && sim.polearm_spin_deflects == 0; ++i) {
        const float angle = 0.14f * static_cast<float>(i);
        const iron::Vec3 pivot{0.f, 1.38f, -0.45f};
        const iron::Vec3 half{0.18f * std::cos(angle), 0.18f * std::sin(angle), 0.f};
        if (sim.polearm_spin.shield && !spawned) {
            sim.spawnVolleyBolt(PhalanxSlot::Lead, pivot, 5.5f, vesper::Ammo::Cinder, false);
            spawned = true;
        }
        sim.step(dt, head,
                 makeHand(pivot + half, {0, 0, 0, 1}, 0.f, 1.f),
                 makeHand(pivot - half, {0, 0, 0, 1}, 0.f, 1.f));
    }
    check(sim.polearm_spin.shield, "front pinwheel spin activates PolearmSpin::shield");
    check(sim.polearm_spin_deflects == 1, "front pinwheel spin deflects incoming projectile");
    check(sim.enemies[0].hp == e0_hp && sim.enemies[0].guard == e0_guard,
          "front pinwheel spin deals strictly 0.0 HP and 0.0 guard to enemies");
}

void testLeverRifleBraceLeverAndReleaseGate() {
    IronVanguardPhalanxSim sim{};
    sim.reset(makeTestRoom(), makeTestStage());
    sim.equipWeapon(hands::Side::Right, 20); // comet_brood (CrankVolley, 4-rd)
    sim.equipWeapon(hands::Side::Left, -1);
    const hands::Pose head{{0.f, 1.66f, 0.f}, {0, 0, 0, 1}};
    const float dt = 1.f / 90.f;

    const iron::Vec3 support_p{0.05f, 1.38f, -0.68f};
    const iron::Vec3 primary_p{0.05f, 1.38f, -0.28f};

    // 1. Unbraced shot (support grip = 0) must be rejected
    sim.step(dt, head, makeHand(support_p, {0, 0, 0, 1}, 0.f, 0.f), makeHand(primary_p, {0, 0, 0, 1}, 0.f, 1.f));
    sim.step(dt, head, makeHand(support_p, {0, 0, 0, 1}, 0.f, 0.f), makeHand(primary_p, {0, 0, 0, 1}, 0.95f, 1.f));
    check(sim.rifle_shots == 0, "unbraced lever rifle cannot fire");

    // 2. Foregrip-braced shot fires and breaks Lead's guard rail (volley-breaker)
    sim.startGuardRailAttack(PhalanxSlot::Lead, GuardRailType::Horizontal, 0.65f, 18.f);
    sim.step(dt, head, makeHand(support_p, {0, 0, 0, 1}, 0.f, 1.f), makeHand(primary_p, {0, 0, 0, 1}, 0.f, 1.f));
    sim.step(dt, head, makeHand(support_p, {0, 0, 0, 1}, 0.f, 1.f), makeHand(primary_p, {0, 0, 0, 1}, 0.95f, 1.f));
    check(sim.rifle_shots == 1, "braced lever rifle fires");
    check(sim.rifle_volley_breaks >= 1, "braced lever rifle breaks active enemy rail/volley");

    auto* rs = sim.rifleStateForWeapon(20);
    check(rs != nullptr && !rs->chamber.has_value(), "chamber is empty after firing");

    // 3. Manual Trigger-held RifleLeverGesture (out >= 8 cm and back while trigger remains held!)
    for (int i = 0; i < 10; ++i) {
        const float dy = -0.014f * static_cast<float>(i); // pull lever down/out 12.6 cm
        sim.step(dt, head,
                 makeHand(support_p, {0, 0, 0, 1}, 0.f, 1.f),
                 makeHand({primary_p.x, primary_p.y + dy, primary_p.z}, {0, 0, 0, 1}, 0.95f, 1.f));
    }
    for (int i = 9; i >= 0; --i) {
        const float dy = -0.014f * static_cast<float>(i); // return lever back
        sim.step(dt, head,
                 makeHand(support_p, {0, 0, 0, 1}, 0.f, 1.f),
                 makeHand({primary_p.x, primary_p.y + dy, primary_p.z}, {0, 0, 0, 1}, 0.95f, 1.f));
    }
    check(rs->chamber.has_value(), "manual trigger-held RifleLeverGesture chambers next round");
    check(rs->require_trigger_release, "release gate active after lever cycle");
    check(sim.rifle_lever_snaps >= 1, "crisp lever cycle awards lever_snap");
    check(sim.q3.haptics.hasTag("lever_snap"), "lever_snap haptic emitted");

    // 4. Cannot fire while trigger remains held (release gate)
    sim.step(dt, head, makeHand(support_p, {0, 0, 0, 1}, 0.f, 1.f), makeHand(primary_p, {0, 0, 0, 1}, 0.95f, 1.f));
    check(sim.rifle_shots == 1, "release gate prevents firing before trigger release");

    // 5. Release trigger, then re-press -> fires overcharged second shot!
    sim.step(dt, head, makeHand(support_p, {0, 0, 0, 1}, 0.f, 1.f), makeHand(primary_p, {0, 0, 0, 1}, 0.0f, 1.f));
    check(!rs->require_trigger_release, "releasing trigger clears release gate");
    sim.step(dt, head, makeHand(support_p, {0, 0, 0, 1}, 0.f, 1.f), makeHand(primary_p, {0, 0, 0, 1}, 0.95f, 1.f));
    check(sim.rifle_shots == 2, "second shot fires cleanly after release gate");
}

void testPhysicalTurningEvadeAndFrameChangeInvariance() {
    IronVanguardPhalanxSim sim{};
    sim.reset(makeTestRoom(), makeTestStage());
    const float dt = 1.f / 90.f;

    // 1. Physical HMD yaw turn toward LeftFlanker (+66 deg yaw in OpenXR +Y CCW)
    const iron::Quaternion yaw_left = iron::angles(IronVanguardPhalanxSim::degToRad(66.f));
    const hands::Pose head_left{{0.f, 1.66f, 0.f}, yaw_left};
    sim.step(dt, head_left,
             makeHand(iron::rotate(yaw_left, {-0.24f, 1.30f, -0.45f})),
             makeHand(iron::rotate(yaw_left, { 0.24f, 1.30f, -0.45f})));
    check(sim.focused_slot == PhalanxSlot::LeftFlanker, "physical turn shifts engagement cone to LeftFlanker");
    check(sim.pivotGuardActive(), "physical turn toward flanker grants +PIVOT GUARD");
    check(sim.pivot_guard_count == 1, "pivot_guard_count incremented");

    // Turn physically toward RightFlanker (-66 deg yaw)
    const iron::Quaternion yaw_right = iron::angles(IronVanguardPhalanxSim::degToRad(-66.f));
    const hands::Pose head_right{{0.f, 1.66f, 0.f}, yaw_right};
    sim.step(dt, head_right,
             makeHand(iron::rotate(yaw_right, {-0.24f, 1.30f, -0.45f})),
             makeHand(iron::rotate(yaw_right, { 0.24f, 1.30f, -0.45f})));
    check(sim.focused_slot == PhalanxSlot::RightFlanker, "physical turn shifts engagement cone to RightFlanker");
    check(sim.pivot_guard_count == 2, "second physical turn grants +PIVOT GUARD");

    // 2. Physical sidestep (>= 16 cm) evades PincerTackle
    const hands::Pose head_center{{0.f, 1.66f, 0.f}, {0, 0, 0, 1}};
    sim.step(dt, head_center, makeHand({-0.24f, 1.30f, -0.45f}), makeHand({0.24f, 1.30f, -0.45f}));
    sim.startPincerTackle(PhalanxSlot::LeftFlanker, 0.30f, 24.f);
    const float hp_before = sim.player_hp;
    for (int i = 0; i < 32; ++i) {
        const float sx = (i > 12) ? 0.22f : 0.f; // 22 cm lateral sidestep
        sim.step(dt, hands::Pose{{sx, 1.66f, 0.f}, {0, 0, 0, 1}},
                 makeHand({sx - 0.24f, 1.30f, -0.45f}),
                 makeHand({sx + 0.24f, 1.30f, -0.45f}));
    }
    check(sim.pincer_evades == 1, "physical sidestep (>= 16 cm) evades PincerTackle");
    check(sim.player_hp == hp_before, "sidestep evade takes 0 HP damage");

    // 3. Physical crouch (<= 1.15 m) evades PincerTackle
    sim.step(dt, head_center, makeHand({-0.24f, 1.30f, -0.45f}), makeHand({0.24f, 1.30f, -0.45f}));
    sim.startPincerTackle(PhalanxSlot::RightFlanker, 0.30f, 24.f);
    for (int i = 0; i < 32; ++i) {
        const float hy = (i > 12) ? 1.05f : 1.66f; // crouch <= 1.15 m
        sim.step(dt, hands::Pose{{0.f, hy, 0.f}, {0, 0, 0, 1}},
                 makeHand({-0.24f, hy - 0.30f, -0.45f}),
                 makeHand({ 0.24f, hy - 0.30f, -0.45f}));
    }
    check(sim.pincer_evades == 2, "physical crouch (<= 1.15 m) evades PincerTackle");
    check(sim.player_hp == hp_before, "crouch evade takes 0 HP damage");

    // 4. STAGE frameChange() invariance: huge stage jump must induce 0.0 m/s false hand speed
    sim.step(dt, head_center, makeHand({-0.24f, 1.30f, -0.45f}), makeHand({0.24f, 1.30f, -0.45f}));
    const int cuts_before = sim.sword_cuts;
    const hands::Pose jumped_stage{{4.0f, 0.f, -6.0f}, iron::angles(0.75f)};
    sim.stepWithStagePose(dt, jumped_stage, head_center,
                          makeHand({-0.24f, 1.30f, -0.45f}),
                          makeHand({ 0.24f, 1.30f, -0.45f}));
    check(sim.q3.combinedMotionSpeed() < 1e-3f, "frameChange() invariance: 0.0 m/s false velocity on stage jump");
    check(sim.sword_cuts == cuts_before, "frameChange() invariance: 0 false cuts on stage jump");

    // Return to anchor -> 0.0 m drift
    sim.locomotion.returnToStageAnchor();
    check(sim.locomotion.anchorDriftMeters() < 1e-5f, "STAGE anchor drift is 0.0 m after return");
}

void testAll24RosterWeapons() {
    IronVanguardPhalanxSim sim{};
    sim.reset(makeTestRoom(), makeTestStage());

    for (size_t i = 0; i < kRosterCount; ++i) {
        const auto& spec = kRoster24[i];
        const auto& stats = phalanxWeaponStats(i);
        check(stats.weapon_index == i, "kPhalanxStats24 index aligned with kRoster24");
        check(stats.cleave_arc_deg > 0.f && stats.guard_shatter_radius_m > 0.f && stats.volley_break_power > 0.f,
              "phalanx stats populated for every weapon");
        if (spec.weapon_class == WeaponClass::Pistol) {
            sim.equipWeapon(hands::Side::Left, static_cast<int>(i));
        } else {
            sim.equipWeapon(hands::Side::Right, static_cast<int>(i));
        }
    }
    check(sim.weaponsUsedCount() == 24, "all 24/24 kRoster24 weapons exercised");
}

} // namespace

int main() {
    testGuardRailsAndInterruptSwap();
    testSwordDeliberateCutsAndThrusts();
    testPistolCylindersAndBoltCatch();
    testPolearmStrictThreeModes();
    testLeverRifleBraceLeverAndReleaseGate();
    testPhysicalTurningEvadeAndFrameChangeInvariance();
    testAll24RosterWeapons();

    std::cout << "check_iter06: ALL PASS (" << g_checks << " checks, 24/24 roster weapons, "
                 "3-enemy guard rails, Quest 3 Touch Plus, PlayspaceLocomotion + frameChange verified)\n";
    return 0;
}
