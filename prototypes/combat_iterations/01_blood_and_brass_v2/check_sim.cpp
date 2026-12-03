// Verification harness for Iteration 01 — Blood & Brass v2
// (6DoF Room-Scale Ultrakill x 24-Weapon Arsenal)

#include "sim.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>

using namespace vesper;
using namespace vesper::vr;
using namespace vesper::vr::iter01;

namespace {

int g_checks = 0;

void check(bool cond, const char* expr, int line) {
    ++g_checks;
    if (!cond) {
        std::cerr << "FAIL line " << line << ": " << expr << "\n";
        std::exit(1);
    }
}

#define CHECK(expr) check((expr), #expr, __LINE__)

hands::Pose makePose(float x, float y, float z, iron::Quaternion q = {0, 0, 0, 1}) {
    return {{x, y, z}, iron::normalized(q)};
}

PhysicalRoom makeTestRoom() {
    PhysicalRoom r;
    r.floor = {
        {-1.6f, 0.f, -1.4f},
        { 1.6f, 0.f, -1.4f},
        { 1.6f, 0.f,  1.4f},
        {-1.6f, 0.f,  1.4f},
    };
    return r;
}

dungeon::Playspace makeTestStage() {
    dungeon::Playspace s;
    s.width = 2.6f;
    s.depth = 2.4f;
    return s;
}

// Drives a deliberate 6DoF cut arc on the specified hand (>= 95 ms, coherent travel).
void perform6DoFCut(BloodAndBrassV2Sim& sim, hands::Side side,
                    iron::Vec3 head_p, iron::Vec3 start_p, iron::Vec3 delta_p,
                    int steps = 10, float dt = 0.016f, bool also_hold_other_grip = false,
                    iron::Vec3 other_p = {-0.25f, 1.25f, -0.35f}) {
    const hands::Pose head = makePose(head_p.x, head_p.y, head_p.z);
    // Reset neutral frame first.
    if (side == hands::Side::Right) {
        sim.stepTracking(dt, head,
                         makePose(other_p.x, other_p.y, other_p.z), 0.f, also_hold_other_grip ? 1.f : 0.f,
                         makePose(start_p.x, start_p.y, start_p.z), 0.f, 1.f);
    } else {
        sim.stepTracking(dt, head,
                         makePose(start_p.x, start_p.y, start_p.z), 0.f, 1.f,
                         makePose(other_p.x, other_p.y, other_p.z), 0.f, also_hold_other_grip ? 1.f : 0.f);
    }
    for (int i = 1; i <= steps; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(steps);
        const iron::Vec3 p = start_p + delta_p * u;
        const iron::Vec3 op = also_hold_other_grip ? (other_p + delta_p * (u * 0.85f)) : other_p;
        if (side == hands::Side::Right) {
            sim.stepTracking(dt, head,
                             makePose(op.x, op.y, op.z), 0.f, also_hold_other_grip ? 1.f : 0.f,
                             makePose(p.x, p.y, p.z), 0.f, 1.f);
        } else {
            sim.stepTracking(dt, head,
                             makePose(p.x, p.y, p.z), 0.f, 1.f,
                             makePose(op.x, op.y, op.z), 0.f, also_hold_other_grip ? 1.f : 0.f);
        }
    }
}

// Drives a deliberate 6DoF axial thrust along -Z (>= 9.5 cm, >= 55 ms, >= 3 samples).
void perform6DoFThrust(BloodAndBrassV2Sim& sim, hands::Side side,
                       iron::Vec3 head_p, iron::Vec3 start_p, float depth_m = 0.16f) {
    const hands::Pose head = makePose(head_p.x, head_p.y, head_p.z);
    const hands::Pose off = makePose(-0.30f, 1.25f, -0.25f);
    const float dt = 0.02f;
    // Start pose
    if (side == hands::Side::Right) {
        sim.stepTracking(dt, head, off, 0.f, 0.f, makePose(start_p.x, start_p.y, start_p.z), 0.f, 1.f);
    } else {
        sim.stepTracking(dt, head, makePose(start_p.x, start_p.y, start_p.z), 0.f, 1.f, off, 0.f, 0.f);
    }
    // Push forward along -Z until thrust_qualified edge triggers
    for (int i = 1; i <= 6; ++i) {
        const float u = static_cast<float>(i) / 6.f;
        const hands::Pose p = makePose(start_p.x, start_p.y, start_p.z - depth_m * u);
        if (side == hands::Side::Right) {
            sim.stepTracking(dt, head, off, 0.f, 0.f, p, 0.f, 1.f);
            if (sim.rig().right().thrust_qualified) break;
        } else {
            sim.stepTracking(dt, head, p, 0.f, 1.f, off, 0.f, 0.f);
            if (sim.rig().left().thrust_qualified) break;
        }
    }
}

// Pulls hand back >= 6 cm to re-arm thrust_ready.
void perform6DoFPullback(BloodAndBrassV2Sim& sim, hands::Side side,
                         iron::Vec3 head_p, iron::Vec3 extended_p, float back_m = 0.10f) {
    const hands::Pose head = makePose(head_p.x, head_p.y, head_p.z);
    const hands::Pose off = makePose(-0.30f, 1.25f, -0.25f);
    const float dt = 0.02f;
    for (int i = 1; i <= 4; ++i) {
        const float u = static_cast<float>(i) / 4.f;
        const hands::Pose p = makePose(extended_p.x, extended_p.y, extended_p.z + back_m * u);
        if (side == hands::Side::Right) {
            sim.stepTracking(dt, head, off, 0.f, 0.f, p, 0.f, 1.f);
        } else {
            sim.stepTracking(dt, head, p, 0.f, 1.f, off, 0.f, 0.f);
        }
    }
}

// Drives physical braced RifleLeverGesture out-and-back stroke while trigger held.
ActionResult perform6DoFRifleLeverCycle(BloodAndBrassV2Sim& sim, iron::Vec3 head_p) {
    const hands::Pose head = makePose(head_p.x, head_p.y, head_p.z);
    const hands::Pose supp = makePose(0.0f, 1.35f, -0.62f);
    const float dt = 0.02f;
    ActionResult res;

    // 1. Anchor trigger-held start pose (braced with both grips)
    sim.stepTracking(dt, head, supp, 0.f, 1.f, makePose(0.0f, 1.35f, -0.24f), 1.f, 1.f);
    sim.sampleRifleLever(dt);

    // 2. Push lever forward-down out (>= 8 cm)
    for (int i = 1; i <= 5; ++i) {
        const float u = static_cast<float>(i) / 5.f;
        sim.stepTracking(dt, head, supp, 0.f, 1.f,
                         makePose(0.0f, 1.35f - 0.11f * u, -0.24f - 0.04f * u), 1.f, 1.f);
        res = sim.sampleRifleLever(dt);
        if (res.accepted) break;
    }
    // 3. Pull lever back to stock to complete out-and-back stroke
    if (!res.accepted) {
        for (int i = 1; i <= 6; ++i) {
            const float u = static_cast<float>(i) / 6.f;
            sim.stepTracking(dt, head, supp, 0.f, 1.f,
                             makePose(0.0f, 1.24f + 0.11f * u, -0.28f + 0.04f * u), 1.f, 1.f);
            res = sim.sampleRifleLever(dt);
            if (res.accepted) break;
        }
    }
    return res;
}

// ---------------------------------------------------------------------------
// Scenario 1: Real Playspace Locomotion, Physical Evasion & frameChange()
// ---------------------------------------------------------------------------
void testPlayspaceLocomotionAndEvasion() {
    BloodAndBrassV2Sim sim;
    CHECK(sim.configurePlayspace(makeTestRoom(), makeTestStage(), iron::Vec3{0.f, 1.66f, 0.f}));
    CHECK(sim.locomotion().has_clear_room);

    // Initialize tracking at room center.
    sim.stepTracking(0.02f, makePose(0.f, 1.66f, 0.f),
                     makePose(-0.25f, 1.30f, -0.35f), 0.f, 1.f,
                     makePose(0.25f, 1.30f, -0.35f), 0.f, 1.f);
    sim.setNeutralAnchor({0.f, 1.66f, 0.f}, 0.f);

    // Clamping outside clear_room bounds
    sim.stepTracking(0.02f, makePose(10.f, 1.66f, -10.f),
                     makePose(-0.25f, 1.30f, -0.35f), 0.f, 1.f,
                     makePose(0.25f, 1.30f, -0.35f), 0.f, 1.f);
    CHECK(sim.locomotion().isInsideClearRoom(sim.locomotion().head_stage_pos));

    // Return to neutral, test timed lateral sidestep (>= 16 cm) -> evasion i-frames & +EVADE.
    sim.stepTracking(0.02f, makePose(0.f, 1.66f, 0.f),
                     makePose(-0.25f, 1.30f, -0.35f), 0.f, 1.f,
                     makePose(0.25f, 1.30f, -0.35f), 0.f, 1.f);
    sim.setNeutralAnchor({0.f, 1.66f, 0.f}, 0.f);
    sim.tick(0.50); // clear evade cooldown
    sim.stepTracking(0.02f, makePose(0.24f, 1.66f, 0.f),
                     makePose(-0.01f, 1.30f, -0.35f), 0.f, 1.f,
                     makePose(0.49f, 1.30f, -0.35f), 0.f, 1.f);
    CHECK(sim.locomotion().dodge_lean_active);
    CHECK(sim.locomotion().dodge_lean_sign == 1);
    CHECK(sim.evadeIFramesRemaining() > 0.15);
    const bool hit_during_sidestep = sim.applyIncomingEnemyAttack(30.0);
    CHECK(!hit_during_sidestep);
    CHECK(sim.playerHp() == kMaxPlayerHp);
    CHECK(sim.evadesLanded() == 1);

    // Wait out evade cooldown, then test physical crouch (y <= 1.15 m) -> evasion i-frames.
    sim.tick(0.60);
    sim.stepTracking(0.02f, makePose(0.0f, 1.05f, 0.f),
                     makePose(-0.25f, 0.85f, -0.35f), 0.f, 1.f,
                     makePose(0.25f, 0.85f, -0.35f), 0.f, 1.f);
    CHECK(sim.locomotion().crouched);
    CHECK(sim.evadeIFramesRemaining() > 0.15);
    CHECK(!sim.applyIncomingEnemyAttack(25.0));
    CHECK(sim.evadesLanded() == 2);

    // Test stage frameChange() invariance: move STAGE by +4.0 m and 45 deg yaw while
    // keeping hands stationary in STAGE -> 0.0 m/s false velocity, 0 false cuts/thrusts.
    sim.tick(0.60);
    sim.equipWeapon(hands::Side::Right, 0);
    sim.stepTracking(0.02f, makePose(0.f, 1.66f, 0.f),
                     makePose(-0.25f, 1.30f, -0.35f), 0.f, 1.f,
                     makePose(0.25f, 1.30f, -0.35f), 0.f, 1.f);
    sim.moveStagePose(makePose(4.0f, 0.f, -3.0f, iron::angles(0.75f)));
    sim.stepTracking(0.02f, makePose(0.f, 1.66f, 0.f),
                     makePose(-0.25f, 1.30f, -0.35f), 0.f, 1.f,
                     makePose(0.25f, 1.30f, -0.35f), 0.f, 1.f);
    CHECK(sim.rig().right().speed_mps < 1e-3f);
    CHECK(!sim.rig().right().cut_qualified);
    CHECK(!sim.rig().right().thrust_qualified);

    // Return to exact STAGE anchor -> 0.0 m drift.
    sim.returnToStageAnchor();
    sim.stepTracking(0.02f, makePose(0.f, 1.66f, 0.f),
                     makePose(-0.25f, 1.30f, -0.35f), 0.f, 1.f,
                     makePose(0.25f, 1.30f, -0.35f), 0.f, 1.f);
    CHECK(sim.locomotion().anchorDriftMeters() < 1e-5f);
}

// ---------------------------------------------------------------------------
// Scenario 2: 6DoF Swords (all 6), +PARRY, +PROJECTILE BOOST, Per-Weapon Freshness, Holsters
// ---------------------------------------------------------------------------
void testSwordsAndPerWeaponFreshness() {
    BloodAndBrassV2Sim sim;
    CHECK(sim.configurePlayspace(makeTestRoom(), makeTestStage(), iron::Vec3{0.f, 1.66f, 0.f}));

    // Holster quick-swap test: LeftHip=Sword(0), RightHip=Pistol(12), BackLeft=Polearm(6), BackRight=Rifle(18)
    sim.stepTracking(0.02f, makePose(0.f, 1.66f, 0.f),
                     makePose(-0.24f, 0.94f, 0.02f), 0.f, 1.f,
                     makePose(0.24f, 0.94f, 0.02f), 0.f, 1.f);
    CHECK(sim.tryHolsterSwap(hands::Side::Left));
    CHECK(sim.rig().left().equipped_weapon == 0);  // Hourhand Rapier drawn from LeftHip
    CHECK(sim.tryHolsterSwap(hands::Side::Right));
    CHECK(sim.rig().right().equipped_weapon == 12); // Baroness Glass drawn from RightHip

    // Reject short non-deliberate wrist twitch (< 95 ms).
    sim.equipWeapon(hands::Side::Right, 0);
    perform6DoFCut(sim, hands::Side::Right, {0.f, 1.66f, 0.f}, {0.10f, 1.30f, -0.40f}, {0.10f, 0.f, 0.f}, 2, 0.016f);
    CHECK(!sim.rig().right().cut_qualified);
    CHECK(!sim.resolveSwordCut(hands::Side::Right).accepted);

    // Parry test with Vestry Shard (index 5, fastest parry_window_s = 0.145s, +25% parry style)
    const int e_id = sim.addEnemy({.archetype = "Warden", .pos = {0.0, 0.0, -1.5}, .hp = 500.0, .max_hp = 500.0,
                                   .melee_tell_active = true, .melee_tell_remaining_s = 0.140});
    CHECK(sim.applyIncomingEnemyAttack(40.0)); // HP 60, Hard Damage 16
    CHECK(sim.playerHp() == 60.0);
    CHECK(std::abs(sim.hardDamage() - 16.0) < 1e-6);

    sim.equipWeapon(hands::Side::Right, 5); // Vestry Shard
    perform6DoFCut(sim, hands::Side::Right, {0.f, 1.66f, 0.f}, {-0.25f, 1.35f, -0.45f}, {0.55f, 0.f, 0.f});
    auto parry_res = sim.resolveSwordCut(hands::Side::Right, e_id);
    CHECK(parry_res.accepted && parry_res.parry_triggered && parry_res.trait_procced);
    CHECK(sim.playerHp() == kMaxPlayerHp);
    CHECK(sim.hardDamage() == 0.0);
    CHECK(sim.hitstopRemaining() >= 0.065);

    // Verify hitstop freezes worldTime while realTime advances.
    const double wt_before = sim.worldTime();
    sim.tick(0.04);
    CHECK(sim.worldTime() == wt_before);
    sim.tick(0.05);
    CHECK(sim.worldTime() > wt_before);

    // Sword x Pistol +PROJECTILE BOOST with Sainted Sabre (index 3, BelliedCut) + Baroness Glass (index 12)
    sim.equipWeapon(hands::Side::Left, 12);
    sim.equipWeapon(hands::Side::Right, 3);
    sim.stepTracking(0.02f, makePose(0.f, 1.66f, 0.f),
                     makePose(-0.10f, 1.35f, -0.30f), 1.f, 1.f,
                     makePose(0.20f, 1.35f, -0.40f), 0.f, 1.f);
    auto shot = sim.firePistol(hands::Side::Left, true, Vec3d{0.0, 0.0, -1.0});
    CHECK(shot.accepted);
    // Cut through fresh bullet within 0.28s
    perform6DoFCut(sim, hands::Side::Right, {0.f, 1.66f, 0.f}, {-0.30f, 1.35f, -0.85f}, {0.45f, 0.f, 0.f});
    auto boost = sim.resolveSwordCut(hands::Side::Right);
    CHECK(boost.accepted && boost.projectile_boosted && boost.trait_procced);
    CHECK(boost.bonus_tag == "+PROJECTILE BOOST");
    CHECK(boost.hp_damage_dealt > 40.0);

    // Exercise all 6 swords + verify Per-Weapon Freshness (NOT just per-class!)
    sim.tick(0.10);
    const int dummy = sim.addEnemy({.archetype = "Husk", .pos = {0.0, 0.0, -1.4}, .hp = 2000.0, .max_hp = 2000.0});
    // Spam Hourhand Rapier (0) 4 times -> drops to Dull (0.00x)
    sim.equipWeapon(hands::Side::Right, 0);
    for (int i = 0; i < 4; ++i) {
        perform6DoFCut(sim, hands::Side::Right, {0.f, 1.66f, 0.f}, {-0.25f, 1.35f, -0.45f}, {0.50f, 0.f, 0.f});
        CHECK(sim.resolveSwordCut(hands::Side::Right, dummy).accepted);
    }
    CHECK(sim.weaponFreshnessTier(0) == FreshnessTier::Dull);
    // Switch to another SWORD (Last Processional, index 1) -> must still be FRESH (1.50x)!
    CHECK(sim.weaponFreshnessTier(1) == FreshnessTier::Fresh);
    CHECK(sim.weaponFreshnessMultiplier(1) == 1.50);

    // Thrust with Hourhand Rapier (0, NeedleThrust +35% crit)
    perform6DoFThrust(sim, hands::Side::Right, {0.f, 1.66f, 0.f}, {0.10f, 1.35f, -0.30f});
    auto thrust_res = sim.resolveSwordThrust(hands::Side::Right, dummy);
    CHECK(thrust_res.accepted && thrust_res.trait_procced);
    CHECK(thrust_res.hp_damage_dealt > 30.0);
    perform6DoFPullback(sim, hands::Side::Right, {0.f, 1.66f, 0.f}, {0.10f, 1.35f, -0.46f});
    CHECK(sim.rig().right().thrust_ready);

    // Cut with remaining swords (1, 2, 4) to exercise all 6 swords.
    for (int sidx : {1, 2, 4}) {
        sim.equipWeapon(hands::Side::Right, sidx);
        perform6DoFCut(sim, hands::Side::Right, {0.f, 1.66f, 0.f}, {-0.25f, 1.35f, -0.45f}, {0.55f, 0.f, 0.f});
        auto r = sim.resolveSwordCut(hands::Side::Right, dummy);
        CHECK(r.accepted && r.hp_damage_dealt > 0.0);
    }
}

// ---------------------------------------------------------------------------
// Scenario 3: 6DoF Pistols (all 6, caps 4/5/6/8/10/12), Flick, Coin +RICOSHOT, Catch
// ---------------------------------------------------------------------------
void testPistolsCoinsAndCatch() {
    BloodAndBrassV2Sim sim;
    CHECK(sim.configurePlayspace(makeTestRoom(), makeTestStage(), iron::Vec3{0.f, 1.66f, 0.f}));
    const int e_id = sim.addEnemy({.archetype = "Bellkeeper", .pos = {0.0, 0.0, -2.0}, .hp = 1200.0, .max_hp = 1200.0});

    // Verify all 6 cylinder capacities match kRoster24 (6, 10, 4, 5, 8, 12).
    const std::array<int, 6> expected_caps = {6, 10, 4, 5, 8, 12};
    for (int i = 0; i < 6; ++i) {
        CHECK(sim.pistolState(12 + i).capacity == expected_caps[static_cast<size_t>(i)]);
        CHECK(sim.pistolState(12 + i).loadedCount() == expected_caps[static_cast<size_t>(i)]);
    }

    // Physical cylinder flick (sideways wrist velocity >= 0.85 m/s) preserves loaded rounds.
    sim.equipWeapon(hands::Side::Right, 14); // Condemned Visage (4-rd QuadMagnum)
    sim.stepTracking(0.02f, makePose(0.f, 1.66f, 0.f),
                     makePose(-0.25f, 1.30f, -0.35f), 0.f, 0.f,
                     makePose(0.20f, 1.30f, -0.35f), 0.f, 1.f);
    // Sideways flick right by 3 cm in 0.02s -> 1.5 m/s
    sim.stepTracking(0.02f, makePose(0.f, 1.66f, 0.f),
                     makePose(-0.25f, 1.30f, -0.35f), 0.f, 0.f,
                     makePose(0.23f, 1.30f, -0.35f), 0.f, 1.f);
    CHECK(sim.tryPistolCylinderFlick(hands::Side::Right));
    CHECK(sim.pistolState(14).cylinder_open);
    CHECK(sim.pistolState(14).loadedCount() == 4); // rounds preserved!

    // Empty & load Bile + Cinder rounds, flick closed, trigger +BILE DETONATION.
    sim.emptyPistolCylinder(14);
    CHECK(sim.loadPistolRound(14, vesper::Ammo::Bile));
    CHECK(sim.loadPistolRound(14, vesper::Ammo::Cinder));
    sim.stepTracking(0.02f, makePose(0.f, 1.66f, 0.f),
                     makePose(-0.25f, 1.30f, -0.35f), 0.f, 0.f,
                     makePose(0.20f, 1.30f, -0.35f), 0.f, 1.f);
    CHECK(sim.tryPistolCylinderFlick(hands::Side::Right));
    CHECK(!sim.pistolState(14).cylinder_open);

    auto r_bile = sim.firePistol(hands::Side::Right, false, Vec3d{0.0, 0.0, -1.0});
    CHECK(r_bile.accepted && sim.findEnemyById(e_id)->bile_coated);
    auto r_cinder = sim.firePistol(hands::Side::Right, false, Vec3d{0.0, 0.0, -1.0});
    CHECK(r_cinder.accepted && r_cinder.bile_detonated);
    CHECK(r_cinder.bonus_tag == "+BILE DETONATION");

    // Physical off-hand Votive Coin toss (2 coins) + CompassSight (15) +RICOSHOT!
    sim.equipWeapon(hands::Side::Right, 15); // Pilgrims Compass (5-rd CompassSight)
    sim.stepTracking(0.02f, makePose(0.f, 1.66f, 0.f),
                     makePose(-0.20f, 1.20f, -0.60f), 0.f, 0.f,
                     makePose(0.00f, 1.35f, -0.25f), 0.f, 1.f);
    // Upward off-hand flick (+0.04 m in 0.02s -> +2.0 m/s)
    sim.stepTracking(0.02f, makePose(0.f, 1.66f, 0.f),
                     makePose(-0.10f, 1.24f, -0.80f), 0.f, 0.f,
                     makePose(0.00f, 1.35f, -0.25f), 0.f, 1.f);
    CHECK(sim.tryTossVotiveCoinFromHand(hands::Side::Left) > 0);
    sim.stepTracking(0.02f, makePose(0.f, 1.66f, 0.f),
                     makePose(-0.05f, 1.29f, -0.90f), 0.f, 0.f,
                     makePose(0.00f, 1.35f, -0.25f), 0.f, 1.f);
    CHECK(sim.tryTossVotiveCoinFromHand(hands::Side::Left) > 0);
    CHECK(sim.activeCoinCount() == 2);

    const Vec3d muzzle = fromIron(sim.rig().right().pose.p + sim.rig().right().forwardAxis() * kRoster24[15].length_m);
    const Vec3d to_coin = sim.coins().front().pos - muzzle;
    auto rico = sim.firePistol(hands::Side::Right, false, to_coin);
    CHECK(rico.accepted && rico.coins_chained == 2 && rico.trait_procced);
    CHECK(rico.bonus_tag == "+RICOSHOT");
    CHECK(sim.activeCoinCount() == 0);

    // Physical bolt interception with Baroness Glass (12, BalancedSix) -> +1 round & free +COUNTER RICOSHOT
    sim.equipWeapon(hands::Side::Right, 12);
    CHECK(sim.firePistol(hands::Side::Right, false, Vec3d{0.0, 0.0, -1.0}).accepted); // 5/6 loaded
    const int before_catch = sim.pistolState(12).loadedCount();
    CHECK(sim.applyIncomingEnemyAttack(35.0)); // take damage + Hard Damage
    const Vec3d disk_pos = fromIron(sim.rig().right().pose.p + sim.rig().right().forwardAxis() * 0.12f);
    const int bolt_id = sim.spawnEnemyBolt(e_id, disk_pos, Vec3d{0.0, 0.0, 6.0}, true);
    CHECK(sim.tryPistolInterceptBolt(hands::Side::Right, bolt_id));
    CHECK(sim.pistolState(12).loadedCount() == before_catch + 1);
    CHECK(sim.pistolState(12).riposte_charged);
    auto riposte = sim.firePistol(hands::Side::Right, false, Vec3d{0.0, 0.0, -1.0});
    CHECK(riposte.accepted && riposte.riposte_fired);
    CHECK(riposte.bonus_tag == "+COUNTER RICOSHOT");
    CHECK(sim.pistolState(12).loadedCount() == before_catch + 1); // free shot preserved cylinder!
    CHECK(sim.playerHp() == kMaxPlayerHp && sim.hardDamage() == 0.0);

    // Exercise remaining pistols (13 TenRoundDrum, 16 SootScatter, 17 TwelveFanFire)
    sim.tick(0.10);
    for (int pidx : {13, 16, 17}) {
        sim.equipWeapon(hands::Side::Right, pidx);
        auto r = sim.firePistol(hands::Side::Right, false, Vec3d{0.0, 0.0, -1.0});
        CHECK(r.accepted && r.hp_damage_dealt > 0.0);
    }
    // Verify 12-round Vesper Bellows (17) decays freshness slower (-0.14 vs -0.26).
    CHECK(sim.weaponFreshnessValue(17) > 0.80);
}

// ---------------------------------------------------------------------------
// Scenario 4: 6DoF Two-Handed Polearms (all 6) & Strict 3-Mode PolearmSpin
// ---------------------------------------------------------------------------
void testPolearmsThreeModeRules() {
    BloodAndBrassV2Sim sim;
    CHECK(sim.configurePlayspace(makeTestRoom(), makeTestStage(), iron::Vec3{0.f, 1.66f, 0.f}));
    const int e_id = sim.addEnemy({.archetype = "Sentinel", .pos = {0.0, 0.0, -1.9},
                                   .hp = 1000.0, .max_hp = 1000.0, .guard = 100.0, .max_guard = 100.0});

    // Reject single-handed polearm use.
    sim.equipWeapon(hands::Side::Right, 8); // Mourning Oar (TwinBladeSpin)
    perform6DoFCut(sim, hands::Side::Right, {0.f, 1.66f, 0.f}, {-0.25f, 1.35f, -0.45f}, {0.55f, 0.f, 0.f}, 10, 0.016f, false);
    CHECK(!sim.rig().two_handed_braced);
    CHECK(!sim.resolvePolearmFluidCut(e_id).accepted);

    // Mode 3: Front pinwheel spin (PolearmSpin::shield) -> intercepts bolts ONLY (0 HP / 0 guard dmg).
    const hands::Pose head = makePose(0.f, 1.66f, 0.f);
    const float dt = 0.02f;
    const iron::Vec3 pivot{0.0f, 1.35f, -0.48f};
    const float half_span = 0.24f;
    for (int i = 0; i < 20; ++i) {
        const float a = static_cast<float>(i) * 0.24f;
        const iron::Vec3 dir{std::cos(a), std::sin(a), 0.f};
        const iron::Vec3 grip = pivot - dir * half_span;
        const iron::Vec3 supp = pivot + dir * half_span;
        sim.stepTracking(dt, head, makePose(supp.x, supp.y, supp.z), 0.f, 1.f,
                         makePose(grip.x, grip.y, grip.z), 0.f, 1.f);
        sim.stepPolearmSpin(dt);
    }
    CHECK(sim.polearmState().spin.shield);

    const double hp_before_spin = sim.findEnemyById(e_id)->hp;
    const double guard_before_spin = sim.findEnemyById(e_id)->guard;
    // Spawn bolt crossing the front shield plane
    sim.spawnEnemyBolt(e_id, Vec3d{0.0, 1.35, -0.60}, Vec3d{0.0, 0.0, 12.0}, true);
    sim.tick(0.02); // advances bolt across z = -0.48
    const float a_next = 20.f * 0.24f;
    const iron::Vec3 dir_n{std::cos(a_next), std::sin(a_next), 0.f};
    sim.stepTracking(dt, head,
                     makePose(pivot.x + dir_n.x * half_span, pivot.y + dir_n.y * half_span, pivot.z), 0.f, 1.f,
                     makePose(pivot.x - dir_n.x * half_span, pivot.y - dir_n.y * half_span, pivot.z), 0.f, 1.f);
    auto spin_res = sim.stepPolearmSpin(dt);
    CHECK(spin_res.accepted && spin_res.spin_deflected && spin_res.trait_procced);
    CHECK(spin_res.hp_damage_dealt == 0.0);
    CHECK(spin_res.guard_damage_dealt == 0.0);
    CHECK(sim.findEnemyById(e_id)->hp == hp_before_spin);
    CHECK(sim.findEnemyById(e_id)->guard == guard_before_spin);
    CHECK(sim.polearmState().spin_charged);

    // Mode 2: Broad overhead/around-body sweep -> strictly 0.0 HP dmg, shatters guard (+GUARD SHATTER).
    sim.equipWeapon(hands::Side::Right, 10); // Sunken Abbot (ShearCleaver)
    const double hp_before_sweep = sim.findEnemyById(e_id)->hp;
    bool guard_shattered = false;
    for (int i = 0; i < 40 && !guard_shattered; ++i) {
        const float a = static_cast<float>(i) * 0.22f;
        const iron::Vec3 c{0.f, 1.78f, -0.10f};
        const iron::Vec3 d{std::cos(a), 0.f, std::sin(a)};
        const iron::Vec3 g = c - d * 0.22f;
        const iron::Vec3 s = c + d * 0.22f;
        sim.stepTracking(dt, head, makePose(s.x, s.y, s.z), 0.f, 1.f,
                         makePose(g.x, g.y, g.z), 0.f, 1.f);
        auto sw = sim.stepPolearmSpin(dt);
        CHECK(sw.hp_damage_dealt == 0.0);
        if (sw.guard_shattered) {
            guard_shattered = true;
            CHECK(sw.bonus_tag == "+GUARD SHATTER");
            CHECK(sw.guard_damage_dealt > 0.0);
        }
    }
    CHECK(guard_shattered);
    CHECK(sim.findEnemyById(e_id)->hp == hp_before_sweep); // STRICTLY 0 HP damage on sweep!
    CHECK(sim.findEnemyById(e_id)->staggered);
    CHECK(sim.findEnemyById(e_id)->stagger_damage_mult == 2.0);

    // Mode 1: Long fluid stroke (triggers +SPIN SHOCKWAVE on first cut, then exercises all 6 polearms).
    sim.tick(0.10);
    // Reset spin state cleanly by briefly unbracing
    sim.stepTracking(dt, head, makePose(-0.30f, 1.25f, -0.35f), 0.f, 0.f,
                     makePose(0.20f, 1.25f, -0.35f), 0.f, 1.f);
    sim.stepPolearmSpin(dt);

    for (int idx : {8, 6, 7, 9, 10, 11}) {
        sim.equipWeapon(hands::Side::Right, idx);
        perform6DoFCut(sim, hands::Side::Right, {0.f, 1.66f, 0.f},
                       {-0.20f, 1.35f, -0.35f}, {0.55f, 0.f, 0.f}, 10, 0.016f,
                       true, {-0.20f, 1.35f, -0.65f});
        auto cut = sim.resolvePolearmFluidCut(e_id);
        CHECK(cut.accepted && cut.hp_damage_dealt > 0.0);
        if (idx == 8) {
            CHECK(cut.bonus_tag == "+SPIN SHOCKWAVE");
        }
    }
}

// ---------------------------------------------------------------------------
// Scenario 5: 6DoF Braced Rifles (all 6), Native RifleLeverGesture, +LEVER SNAP,
//             +RAILCOIN, Blood-is-Fuel, Hard Damage, Style D -> ULTRAKILL & 24/24 Roster
// ---------------------------------------------------------------------------
void testRiflesStyleAndFull24Roster() {
    BloodAndBrassV2Sim sim;
    CHECK(sim.configurePlayspace(makeTestRoom(), makeTestStage(), iron::Vec3{0.f, 1.66f, 0.f}));

    const int e1 = sim.addEnemy({.archetype = "Warden A", .pos = {0.0, 0.0, -2.0}, .hp = 2000.0, .max_hp = 2000.0});
    const int e2 = sim.addEnemy({.archetype = "Warden B", .pos = {0.0, 0.0, -4.5}, .hp = 2000.0, .max_hp = 2000.0});

    // Side-port load Dolmen Oracle (21, OraclePierce, 4-rd)
    sim.equipWeapon(hands::Side::Right, 21);
    CHECK(sim.loadRifleSidePort(21, vesper::Ammo::Plain));
    CHECK(sim.loadRifleSidePort(21, vesper::Ammo::Cinder));
    CHECK(sim.loadRifleSidePort(21, vesper::Ammo::Heavy));
    CHECK(sim.loadRifleSidePort(21, vesper::Ammo::Aether));
    CHECK(!sim.loadRifleSidePort(21, vesper::Ammo::Plain)); // capacity 4 enforced!
    CHECK(sim.rifleState(21).ammoGlyphs() == "PCHA");

    // Empty chamber blocks fire.
    sim.stepTracking(0.02f, makePose(0.f, 1.66f, 0.f),
                     makePose(0.0f, 1.35f, -0.62f), 0.f, 1.f,
                     makePose(0.0f, 1.35f, -0.24f), 1.f, 1.f);
    CHECK(!sim.fireRifle(Vec3d{0.0, 0.0, -1.0}).accepted);

    // Physical braced RifleLeverGesture cycles round into chamber.
    auto cyc1 = perform6DoFRifleLeverCycle(sim, {0.f, 1.66f, 0.f});
    CHECK(cyc1.accepted);
    CHECK(sim.rifleState(21).chamber.has_value());
    CHECK(sim.rifleState(21).needs_trigger_release);
    // Still blocked until trigger is released!
    CHECK(!sim.fireRifle(Vec3d{0.0, 0.0, -1.0}).accepted);

    // Release trigger, then fire piercing Choir Lance through both lined-up enemies.
    sim.stepTracking(0.02f, makePose(0.f, 1.66f, 0.f),
                     makePose(0.0f, 1.35f, -0.62f), 0.f, 1.f,
                     makePose(0.0f, 1.35f, -0.24f), 0.f, 1.f);
    CHECK(!sim.rifleState(21).needs_trigger_release);
    auto lance = sim.fireRifle(Vec3d{0.0, 0.0, -1.0});
    CHECK(lance.accepted && lance.targets_hit == 2 && lance.trait_procced);
    CHECK(sim.findEnemyById(e1)->hp < 2000.0 && sim.findEnemyById(e2)->hp < 2000.0);

    // Immediately cycle lever inside post_shot_window_s -> +LEVER SNAP!
    auto cyc2 = perform6DoFRifleLeverCycle(sim, {0.f, 1.66f, 0.f});
    CHECK(cyc2.accepted && cyc2.lever_snap);
    CHECK(cyc2.bonus_tag == "+LEVER SNAP");

    // Release trigger, toss a Votive Coin into the line of fire, and fire +RAILCOIN!
    sim.stepTracking(0.02f, makePose(0.f, 1.66f, 0.f),
                     makePose(0.0f, 1.30f, -1.10f), 0.f, 0.f,
                     makePose(0.0f, 1.35f, -0.24f), 0.f, 1.f);
    sim.stepTracking(0.02f, makePose(0.f, 1.66f, 0.f),
                     makePose(0.0f, 1.35f, -1.10f), 0.f, 0.f,
                     makePose(0.0f, 1.35f, -0.24f), 0.f, 1.f);
    CHECK(sim.tryTossVotiveCoinFromHand(hands::Side::Left) > 0);
    // Re-brace foregrip and fire through coin -> +RAILCOIN + +MALICIOUS BURST (Cinder round!)
    sim.stepTracking(0.02f, makePose(0.f, 1.66f, 0.f),
                     makePose(0.0f, 1.35f, -0.62f), 0.f, 1.f,
                     makePose(0.0f, 1.35f, -0.24f), 0.f, 1.f);
    auto railcoin = sim.fireRifle(Vec3d{0.0, 0.0, -1.0});
    CHECK(railcoin.accepted && railcoin.railcoin_triggered && railcoin.malicious_burst);
    CHECK(railcoin.bonus_tag == "+RAILCOIN");
    CHECK(sim.hitstopRemaining() >= 0.070);
    sim.tick(0.10);

    // Exercise remaining 5 rifles (18, 19, 20, 22, 23) + Blood-is-Fuel close vs far check.
    CHECK(sim.applyIncomingEnemyAttack(40.0)); // HP 60, Hard Damage 16, cap 84
    const double hp_before_heal = sim.playerHp();
    for (int ridx : {18, 19, 20, 22, 23}) {
        sim.equipWeapon(hands::Side::Right, ridx);
        CHECK(sim.loadRifleSidePort(ridx, vesper::Ammo::Plain));
        CHECK(perform6DoFRifleLeverCycle(sim, {0.f, 1.66f, 0.f}).accepted);
        sim.stepTracking(0.02f, makePose(0.f, 1.66f, 0.f),
                         makePose(0.0f, 1.35f, -0.62f), 0.f, 1.f,
                         makePose(0.0f, 1.35f, -0.24f), 0.f, 1.f);
        auto r = sim.fireRifle(Vec3d{0.0, 0.0, -1.0});
        CHECK(r.accepted && r.hp_damage_dealt > 0.0);
    }
    // Close-range e1 (2.0 m <= 2.4 m) healed player via Blood-is-Fuel up to effectiveMaxHp (84)!
    CHECK(sim.playerHp() > hp_before_heal);
    CHECK(sim.playerHp() <= sim.effectiveMaxHp() + 1e-6);

    // Style rank progression D -> ULTRAKILL & instant Hard Damage clear at ULTRAKILL.
    sim.setStylePointsForTest(0.0);
    CHECK(sim.styleRank() == StyleRank::D);
    sim.setStylePointsForTest(3100.0);
    CHECK(sim.styleRank() == StyleRank::ULTRAKILL);
    sim.tick(0.05);
    CHECK(sim.hardDamage() == 0.0);

    // Full 24/24 roster sweep in a single combat session!
    BloodAndBrassV2Sim full24;
    CHECK(full24.configurePlayspace(makeTestRoom(), makeTestStage(), iron::Vec3{0.f, 1.66f, 0.f}));
    const int boss = full24.addEnemy({.archetype = "Ossuary Colossus", .pos = {0.0, 0.0, -1.8},
                                      .hp = 5000.0, .max_hp = 5000.0, .guard = 500.0, .max_guard = 500.0});
    for (size_t i = 0; i < kRosterCount; ++i) {
        const auto& w = kRoster24[i];
        full24.equipWeapon(hands::Side::Right, static_cast<int>(i));
        if (w.weapon_class == WeaponClass::Sword) {
            perform6DoFCut(full24, hands::Side::Right, {0.f, 1.66f, 0.f},
                           {-0.25f, 1.35f, -0.45f}, {0.55f, 0.f, 0.f});
            CHECK(full24.resolveSwordCut(hands::Side::Right, boss).accepted);
        } else if (w.weapon_class == WeaponClass::Polearm) {
            perform6DoFCut(full24, hands::Side::Right, {0.f, 1.66f, 0.f},
                           {-0.20f, 1.35f, -0.35f}, {0.55f, 0.f, 0.f}, 10, 0.016f,
                           true, {-0.20f, 1.35f, -0.65f});
            CHECK(full24.resolvePolearmFluidCut(boss).accepted);
        } else if (w.weapon_class == WeaponClass::Pistol) {
            full24.stepTracking(0.02f, makePose(0.f, 1.66f, 0.f),
                                makePose(-0.25f, 1.30f, -0.35f), 0.f, 0.f,
                                makePose(0.00f, 1.35f, -0.30f), 1.f, 1.f);
            CHECK(full24.firePistol(hands::Side::Right, false, Vec3d{0.0, 0.0, -1.0}).accepted);
        } else if (w.weapon_class == WeaponClass::Rifle) {
            CHECK(full24.loadRifleSidePort(static_cast<int>(i), vesper::Ammo::Plain));
            CHECK(perform6DoFRifleLeverCycle(full24, {0.f, 1.66f, 0.f}).accepted);
            full24.stepTracking(0.02f, makePose(0.f, 1.66f, 0.f),
                                makePose(0.0f, 1.35f, -0.62f), 0.f, 1.f,
                                makePose(0.0f, 1.35f, -0.24f), 0.f, 1.f);
            CHECK(full24.fireRifle(Vec3d{0.0, 0.0, -1.0}).accepted);
        }
    }
    CHECK(full24.distinctWeaponsUsed() == 24);
    CHECK(full24.styleRank() == StyleRank::ULTRAKILL);

    std::printf(
        "PASS iter01_blood_and_brass_v2: checks=%d, weapons_used=%d/24, final_style=%.0f (%s), boss_hp=%.1f\n",
        g_checks, full24.distinctWeaponsUsed(), full24.stylePoints(),
        styleRankName(full24.styleRank()), full24.findEnemyById(boss)->hp);
}

} // namespace

int main() {
    testPlayspaceLocomotionAndEvasion();
    testSwordsAndPerWeaponFreshness();
    testPistolsCoinsAndCatch();
    testPolearmsThreeModeRules();
    testRiflesStyleAndFull24Roster();
    return 0;
}
