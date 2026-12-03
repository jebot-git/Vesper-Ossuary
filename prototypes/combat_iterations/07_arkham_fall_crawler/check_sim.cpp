// Unit tests for Iteration 07 — Ossuary Freeflow & Guard-Rail Crawler
#include "sim.hpp"

#include <cassert>
#include <cmath>
#include <iostream>
#include <set>

using namespace vesper::vr::combat_iter;
using namespace vesper::vr::combat_iter::iter07;

namespace {

constexpr float kDt = 1.0f / 90.0f;

vesper::vr::PhysicalRoom makeRoom() {
    vesper::vr::PhysicalRoom room{};
    room.floor = {{-2.0f, 0.f, -2.0f}, {2.0f, 0.f, -2.0f}, {2.0f, 0.f, 2.0f}, {-2.0f, 0.f, 2.0f}};
    return room;
}

vesper::dungeon::Playspace makeStage() {
    return vesper::dungeon::Playspace{3.2f, 3.2f};
}

vesper::hands::Pose neutralHead(iron::Vec3 p = {0.f, 1.66f, 0.f}, float yaw = 0.f) {
    return {p, iron::angles(yaw)};
}

// Builds a quaternion whose local forward axis (0,0,-1) points along `dir`.
iron::Quaternion orientForward(iron::Vec3 dir) {
    const iron::Vec3 f = iron::unit(dir, {0.f, 0.f, -1.f});
    const iron::Vec3 ref{0.f, 0.f, -1.f};
    const float d = std::clamp(iron::dot(ref, f), -1.f, 1.f);
    if (d > 0.9999f) return {0.f, 0.f, 0.f, 1.f};
    if (d < -0.9999f) return vesper::hands::axisAngle({0.f, 1.f, 0.f}, iron::pi);
    const iron::Vec3 axis = iron::unit(iron::cross(ref, f), {0.f, 1.f, 0.f});
    return vesper::hands::axisAngle(axis, std::acos(d));
}

quest3::TouchPlusInput makeHand(iron::Vec3 p, iron::Vec3 fwd = {0.f, 0.f, -1.f},
                                float trigger = 0.f, float grip = 1.f,
                                bool btn_a = false, bool btn_b = false,
                                bool stick_click = false) {
    quest3::TouchPlusInput in{};
    in.pose = {p, orientForward(fwd)};
    in.trigger = trigger;
    in.grip = grip;
    in.btn_primary = btn_a;
    in.btn_secondary = btn_b;
    in.thumbstick_click = stick_click;
    return in;
}

void performCutStroke(ArkhamFallCrawlerSim& sim, vesper::hands::Side side,
                      iron::Vec3 start_p, iron::Vec3 dir, float dist_m = 0.24f,
                      int steps = 12, bool stick_click = false) {
    const iron::Vec3 udir = iron::unit(dir, {1.f, 0.f, 0.f});
    auto head = neutralHead();
    auto l = makeHand({-0.25f, 1.25f, -0.45f});
    auto r = makeHand({0.25f, 1.25f, -0.45f});
    if (side == vesper::hands::Side::Right) r.pose.p = start_p;
    else l.pose.p = start_p;
    // Settle start pose
    sim.step(kDt, head, l, r);
    for (int i = 1; i <= steps; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(steps);
        const iron::Vec3 p = start_p + udir * (dist_m * t);
        if (side == vesper::hands::Side::Right) {
            r = makeHand(p, {0.f, 0.f, -1.f}, 0.f, 1.f, false, false, stick_click);
        } else {
            l = makeHand(p, {0.f, 0.f, -1.f}, 0.f, 1.f, false, false, stick_click);
        }
        sim.step(kDt, head, l, r);
    }
}

void performAxialThrust(ArkhamFallCrawlerSim& sim, vesper::hands::Side side,
                        iron::Vec3 start_p, iron::Vec3 fwd_dir = {0.f, 0.f, -1.f},
                        float dist_m = 0.16f, int steps = 10) {
    const iron::Vec3 udir = iron::unit(fwd_dir, {0.f, 0.f, -1.f});
    auto head = neutralHead();
    auto l = makeHand({-0.25f, 1.25f, -0.45f});
    auto r = makeHand({0.25f, 1.25f, -0.45f}, udir);
    if (side == vesper::hands::Side::Right) r = makeHand(start_p, udir);
    else l = makeHand(start_p, udir);
    sim.step(kDt, head, l, r);
    for (int i = 1; i <= steps; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(steps);
        const iron::Vec3 p = start_p + udir * (dist_m * t);
        if (side == vesper::hands::Side::Right) r = makeHand(p, udir);
        else l = makeHand(p, udir);
        sim.step(kDt, head, l, r);
    }
}

// ---------------------------------------------------------------------------
// Test 1: Full 24/24 kRoster24 Coverage & Class Invariants
// ---------------------------------------------------------------------------
void testRoster24Complete() {
    static_assert(kRosterCount == 24);
    static_assert(countByClass(WeaponClass::Sword) == 6);
    static_assert(countByClass(WeaponClass::Polearm) == 6);
    static_assert(countByClass(WeaponClass::Pistol) == 6);
    static_assert(countByClass(WeaponClass::Rifle) == 6);

    ArkhamFallCrawlerSim sim;
    assert(sim.reset(makeRoom(), makeStage()));

    std::set<int> pistol_caps;
    for (size_t i = 0; i < kRosterCount; ++i) {
        const auto& w = kRoster24[i];
        sim.equipWeapon(vesper::hands::Side::Right, static_cast<int>(i));
        assert(sim.q3.right().equipped_weapon == static_cast<int>(i));
        if (w.weapon_class == WeaponClass::Pistol) {
            auto* ps = sim.activePistolState(vesper::hands::Side::Right);
            assert(ps != nullptr);
            assert(ps->capacity == w.capacity);
            assert(ps->loadedCount() == w.capacity);
            pistol_caps.insert(ps->capacity);
        } else if (w.weapon_class == WeaponClass::Rifle) {
            auto* rs = sim.activeRifleState(vesper::hands::Side::Right);
            assert(rs != nullptr);
            assert(rs->capacity == w.capacity);
            assert(rs->totalRounds() == w.capacity);
            assert(rs->chambered.has_value());
        }
    }
    const std::set<int> expected_caps{4, 5, 6, 8, 10, 12};
    assert(pistol_caps == expected_caps);
    std::cout << "[PASS] testRoster24Complete (24/24 weapons, 6/6/6/6 classes, pistol caps 4/5/6/8/10/12)\n";
}

// ---------------------------------------------------------------------------
// Test 2: Until You Fall Directional Guard Rails (<= 42 deg HOLD + PARRY + Fail)
// ---------------------------------------------------------------------------
void testGuardRailsHoldParryAndFail() {
    ArkhamFallCrawlerSim sim;
    assert(sim.reset(makeRoom(), makeStage()));
    sim.equipWeapon(vesper::hands::Side::Right, 3); // sainted_sabre
    auto head = neutralHead();
    auto l = makeHand({-0.25f, 1.25f, -0.45f});

    // Test all 4 GuardRailTypes
    for (GuardRailType rail : {GuardRailType::DiagonalLeft, GuardRailType::DiagonalRight,
                               GuardRailType::Vertical, GuardRailType::Horizontal}) {
        sim.residents[0].guard = 100.f;
        sim.residents[0].staggered = false;
        sim.q3.haptics.clear();
        assert(sim.startGuardRailAttack(ResidentSlot::Lead, rail, 0.30f, 18.f));

        const iron::Vec3 rail_axis = sim.railAxisWorld(sim.residents[0]);
        auto r = makeHand({0.25f, 1.35f, -0.50f}, rail_axis);

        const int prev_parries = sim.parries_landed;
        const float prev_hp = sim.player_hp;
        for (int s = 0; s < 35; ++s) {
            sim.step(kDt, head, l, r);
        }
        assert(sim.q3.haptics.hasTag("rail_lock"));
        assert(sim.q3.haptics.hasTag("parry_clang"));
        assert(sim.parries_landed == prev_parries + 1);
        assert(sim.player_hp == prev_hp);
        assert(sim.hitstop_s >= 0.f);
    }

    // Misaligned (> 42 deg) fails and resets combo
    sim.residents[0].guard = 100.f;
    sim.residents[0].staggered = false;
    assert(sim.freeflow_combo >= 4);
    assert(sim.startGuardRailAttack(ResidentSlot::Lead, GuardRailType::Vertical, 0.25f, 18.f));
    auto r_bad = makeHand({0.25f, 1.35f, -0.50f}, {1.f, 0.f, 0.f}); // 90 deg off Vertical!
    const float hp_before = sim.player_hp;
    for (int s = 0; s < 35; ++s) {
        sim.step(kDt, head, l, r_bad);
    }
    assert(sim.player_hp < hp_before);
    assert(sim.freeflow_combo == 0);
    std::cout << "[PASS] testGuardRailsHoldParryAndFail (4 rail types <=42 deg HOLD/PARRY + >42 deg reject)\n";
}

// ---------------------------------------------------------------------------
// Test 3: Signed Counter Sequence (CUT <= 49 deg + THRUST >= 9.5 cm) + Relic Surge (A+B / X+Y)
// ---------------------------------------------------------------------------
void testSignedCounterSequenceAndRelicSurge() {
    ArkhamFallCrawlerSim sim;
    assert(sim.reset(makeRoom(), makeStage()));
    sim.equipWeapon(vesper::hands::Side::Right, 3); // sainted_sabre
    sim.residents[0].hp = 400.f;
    sim.residents[0].max_hp = 400.f;

    sim.openSignedCounterSequence(ResidentSlot::Lead, 4);
    assert(sim.counter_seq.active);
    assert(sim.counter_seq.count == 4);

    // Opposite-direction cut on mark 0 (> 49 deg) must NOT advance the sequence
    const iron::Vec3 wrong_dir = sim.counter_seq.marks[0].signed_dir * -1.0f;
    performCutStroke(sim, vesper::hands::Side::Right, {0.20f, 1.35f, -0.50f}, wrong_dir, 0.24f, 12);
    assert(sim.counter_seq.index == 0);

    // Wait out stroke cooldown
    for (int i = 0; i < 16; ++i) {
        sim.step(kDt, neutralHead(), makeHand({-0.25f, 1.25f, -0.45f}), makeHand({0.25f, 1.35f, -0.50f}));
    }

    // Complete marks 0, 1, 2 (signed CUTs within 49 deg)
    for (int m = 0; m < 3; ++m) {
        assert(sim.counter_seq.index == m);
        assert(sim.counter_seq.marks[static_cast<size_t>(m)].kind == CounterMarkKind::Cut);
        performCutStroke(sim, vesper::hands::Side::Right,
                         {0.20f, 1.35f, -0.50f},
                         sim.counter_seq.marks[static_cast<size_t>(m)].signed_dir,
                         0.24f, 12);
        assert(sim.counter_seq.index == m + 1);
        for (int i = 0; i < 16; ++i) {
            sim.step(kDt, neutralHead(), makeHand({-0.25f, 1.25f, -0.45f}), makeHand({0.25f, 1.35f, -0.50f}));
        }
    }

    // Complete mark 3 (inward axial THRUST >= 9.5 cm)
    assert(sim.counter_seq.index == 3);
    assert(sim.counter_seq.marks[3].kind == CounterMarkKind::Thrust);
    performAxialThrust(sim, vesper::hands::Side::Right, {0.20f, 1.35f, -0.40f}, {0.f, 0.f, -1.f}, 0.16f, 10);
    assert(sim.counter_seq.completed_all);
    assert(sim.counter_sequences_completed == 1);
    assert(sim.counter_marks_hit == 4);

    // Charge Relic Surge to 100% if not already full, then unleash with A+B (Right)
    sim.relic_surge = 100.f;
    assert(sim.relicSurgeReady());
    sim.q3.haptics.clear();
    const float lead_hp_before = sim.residents[0].hp;
    const float fl_hp_before = sim.residents[1].hp;
    const float fr_hp_before = sim.residents[2].hp;
    auto head = neutralHead();
    auto l = makeHand({-0.25f, 1.25f, -0.45f});
    auto r_idle = makeHand({0.25f, 1.25f, -0.45f});
    sim.step(kDt, head, l, r_idle);
    auto r_ab = makeHand({0.25f, 1.25f, -0.45f}, {0.f, 0.f, -1.f}, 0.f, 1.f, true, true);
    sim.step(kDt, head, l, r_ab);

    assert(sim.relic_surges_unleashed == 1);
    assert(sim.relic_surge == 0.f);
    assert(sim.q3.haptics.hasTag(vesper::hands::Side::Left, "rune_complete"));
    assert(sim.q3.haptics.hasTag(vesper::hands::Side::Right, "rune_complete"));
    assert(sim.residents[0].hp < lead_hp_before);
    assert(sim.residents[1].hp < fl_hp_before);
    assert(sim.residents[2].hp < fr_hp_before);

    // Also verify X+Y (Left) unleashes Relic Surge
    sim.relic_surge = 100.f;
    sim.step(kDt, head, l, r_idle);
    auto l_xy = makeHand({-0.25f, 1.25f, -0.45f}, {0.f, 0.f, -1.f}, 0.f, 1.f, true, true);
    sim.step(kDt, head, l_xy, r_idle);
    assert(sim.relic_surges_unleashed == 2);

    std::cout << "[PASS] testSignedCounterSequenceAndRelicSurge (3 CUTs + 1 THRUST, A+B & X+Y Relic Surge)\n";
}

// ---------------------------------------------------------------------------
// Test 4: Freeflow Turn-Taking, Dual-Counter (Dual-Wield & 2H Polearm) & >=5x Takedown
// ---------------------------------------------------------------------------
void testFreeflowTurnTakingDualCounterAndTakedown() {
    ArkhamFallCrawlerSim sim;
    assert(sim.reset(makeRoom(), makeStage()));
    // Dual-wield two swords for Dual-Counter #1
    sim.equipWeapon(vesper::hands::Side::Left, 5);  // vestry_shard
    sim.equipWeapon(vesper::hands::Side::Right, 3); // sainted_sabre

    auto head = neutralHead();
    assert(sim.startDualCounter(ResidentSlot::FlankerL, GuardRailType::Vertical,
                                ResidentSlot::FlankerR, GuardRailType::Horizontal,
                                0.30f, 18.f));
    const iron::Vec3 axis_l = sim.railAxisWorld(sim.residents[1]);
    const iron::Vec3 axis_r = sim.railAxisWorld(sim.residents[2]);
    auto l = makeHand({-0.30f, 1.35f, -0.45f}, axis_l);
    auto r = makeHand({ 0.30f, 1.35f, -0.45f}, axis_r);
    sim.q3.haptics.clear();

    for (int s = 0; s < 35; ++s) {
        sim.step(kDt, head, l, r);
    }
    assert(sim.dual_counters_landed == 1);
    assert(sim.freeflow_combo == 2);
    assert(sim.q3.haptics.hasTag(vesper::hands::Side::Left, "parry_clang"));
    assert(sim.q3.haptics.hasTag(vesper::hands::Side::Right, "parry_clang"));

    // Dual-Counter #2 blocked with a wide braced 2H Polearm guard
    sim.equipWeapon(vesper::hands::Side::Right, 10); // sunken_abbot
    sim.residents[0].guard = 100.f; sim.residents[0].staggered = false;
    sim.residents[1].guard = 100.f; sim.residents[1].staggered = false;
    assert(sim.startDualCounter(ResidentSlot::Lead, GuardRailType::Horizontal,
                                ResidentSlot::FlankerL, GuardRailType::Horizontal,
                                0.30f, 18.f));
    // Wide horizontal 2H brace (0.50 m apart along X)
    auto l_pole = makeHand({-0.25f, 1.35f, -0.48f}, {1.f, 0.f, 0.f}, 0.f, 1.f);
    auto r_pole = makeHand({ 0.25f, 1.35f, -0.48f}, {1.f, 0.f, 0.f}, 0.f, 1.f);
    for (int s = 0; s < 35; ++s) {
        sim.step(kDt, head, l_pole, r_pole);
    }
    assert(sim.dual_counters_landed == 2);
    assert(sim.freeflow_combo == 4);

    // One more solo parry brings combo to 5x -> unlocks Takedown!
    sim.equipWeapon(vesper::hands::Side::Right, 3); // sainted_sabre
    sim.residents[2].guard = 100.f; sim.residents[2].staggered = false;
    assert(sim.startGuardRailAttack(ResidentSlot::FlankerR, GuardRailType::Vertical, 0.25f, 18.f));
    auto r_vert = makeHand({0.25f, 1.35f, -0.48f}, sim.railAxisWorld(sim.residents[2]));
    for (int s = 0; s < 35; ++s) {
        sim.step(kDt, head, l, r_vert);
    }
    assert(sim.freeflow_combo >= 5);
    assert(sim.takedownReady());

    // Execute instant Takedown via thumbstick_click + deliberate cut on Lead
    sim.q3.haptics.clear();
    performCutStroke(sim, vesper::hands::Side::Right,
                     {0.10f, 1.35f, -0.45f}, {1.f, 0.f, 0.f}, 0.24f, 12, true);
    assert(sim.takedowns_landed == 1);
    assert(!sim.residents[0].alive);
    assert(sim.q3.haptics.hasTag(vesper::hands::Side::Left, "limb_sever"));
    assert(sim.q3.haptics.hasTag(vesper::hands::Side::Right, "limb_sever"));

    // Verify turn-taking director assigns alternating beats across living flankers
    sim.turn_director_enabled = true;
    sim.turn_cooldown_s = 0.05f;
    for (int s = 0; s < 12; ++s) {
        sim.step(kDt, head, l, r);
    }
    const bool any_flanker_attacking =
        (sim.residents[1].active_attack == ResidentAttack::GuardRail) ||
        (sim.residents[2].active_attack == ResidentAttack::GuardRail);
    assert(any_flanker_attacking);

    std::cout << "[PASS] testFreeflowTurnTakingDualCounterAndTakedown (Dual-Wield & 2H Dual-Counter, >=5x Takedown, Turn Director)\n";
}

// ---------------------------------------------------------------------------
// Test 5: Quest 3 Touch Plus Controls & PlayspaceLocomotion (clearWalkingRoom + frameChange)
// ---------------------------------------------------------------------------
void testQuest3ControlsAndPlayspaceLocomotion() {
    static_assert(!quest3::TouchPlusInput::kAllowStickLocomotion);

    ArkhamFallCrawlerSim sim;
    assert(sim.reset(makeRoom(), makeStage()));
    auto head = neutralHead();
    auto l = makeHand({-0.25f, 1.25f, -0.45f});
    auto r = makeHand({ 0.25f, 1.25f, -0.45f});
    sim.step(kDt, head, l, r);

    // Cycle all 5 vesper::Ammo via Right A button
    assert(sim.selected_ammo == vesper::Ammo::Plain);
    const std::array<vesper::Ammo, 5> expected{
        vesper::Ammo::Heavy, vesper::Ammo::Cinder, vesper::Ammo::Bile,
        vesper::Ammo::Aether, vesper::Ammo::Plain};
    for (auto exp : expected) {
        auto r_a = r; r_a.btn_primary = true;
        sim.step(kDt, head, l, r_a);
        assert(sim.selected_ammo == exp);
        sim.step(kDt, head, l, r);
    }

    // Tackle dodge: >= 16 cm lateral lean into teal clearance, turn head, return to center -> still evades!
    assert(sim.startTackle(ResidentSlot::Lead, 0.35f, 20.f, false));
    for (int s = 0; s < 12; ++s) {
        const float x = 0.22f * (static_cast<float>(s + 1) / 12.f);
        sim.step(kDt, neutralHead({x, 1.66f, 0.f}, 0.6f), l, r);
    }
    assert(sim.locomotion.dodge_lean_active);
    assert(sim.residents[0].tackle_dodge_earned);
    // Return to center before impact; earned dodge must persist
    const float hp_before = sim.player_hp;
    for (int s = 0; s < 30; ++s) {
        sim.step(kDt, neutralHead({0.f, 1.66f, 0.f}, 0.f), l, r);
    }
    assert(sim.player_hp == hp_before);
    assert(sim.dodges_landed == 1);

    // High sweep evaded by physical crouch (<= 1.15 m)
    assert(sim.startTackle(ResidentSlot::FlankerL, 0.25f, 20.f, true));
    for (int s = 0; s < 30; ++s) {
        sim.step(kDt, neutralHead({0.f, 1.04f, 0.f}, 0.f), l, r);
    }
    assert(sim.locomotion.crouched);
    assert(sim.dodges_landed == 2);
    assert(sim.player_hp == hp_before);

    // Stand back up and settle before testing stage frameChange() invariance
    sim.step(kDt, neutralHead(), l, r);
    sim.step(kDt, neutralHead(), l, r);

    // Stage frameChange() invariance: translate STAGE by +2.0 m -> 0 false velocity/cuts, return -> 0 drift
    const vesper::hands::Pose moved_stage{{2.0f, 0.f, -2.0f}, {0.f, 0.f, 0.f, 1.f}};
    sim.stepWithStagePose(kDt, moved_stage, neutralHead(), l, r);
    assert(sim.q3.combinedMotionSpeed() < 0.05f);
    assert(!sim.q3.right().cut_qualified);
    sim.locomotion.returnToStageAnchor();
    assert(sim.locomotion.anchorDriftMeters() < 1e-5f);

    // TrackingVolume: hand behind head enters ImuGrace for 0.35 s, then Lost
    auto l_behind = makeHand({-0.25f, 1.25f, 0.45f}); // +Z is behind head
    sim.step(0.10f, neutralHead(), l_behind, r);
    assert(sim.q3.leftTracking().isImuGrace());
    for (int i = 0; i < 4; ++i) {
        sim.step(0.10f, neutralHead(), l_behind, r);
    }
    assert(sim.q3.leftTracking().isLost());

    std::cout << "[PASS] testQuest3ControlsAndPlayspaceLocomotion (no stick loco, A/X 5-ammo, >=16cm dodge, crouch, frameChange, IMU grace)\n";
}

// ---------------------------------------------------------------------------
// Test 6: Pistols (4/5/6/8/10/12 Round-Preserving Cylinders + Bolt-Catch Free Riposte)
// ---------------------------------------------------------------------------
void testPistolsAndBoltCatchRiposte() {
    ArkhamFallCrawlerSim sim;
    assert(sim.reset(makeRoom(), makeStage()));
    sim.equipWeapon(vesper::hands::Side::Left, 14); // condemned_visage (4 rounds)
    auto* p = sim.activePistolState(vesper::hands::Side::Left);
    assert(p != nullptr && p->capacity == 4 && p->loadedCount() == 4);

    auto head = neutralHead();
    auto l = makeHand({-0.25f, 1.35f, -0.50f});
    auto r = makeHand({ 0.25f, 1.35f, -0.50f});
    sim.step(kDt, head, l, r);

    // Fire 2 ordinary rounds -> 2 left
    for (int shot = 0; shot < 2; ++shot) {
        auto l_fire = l; l_fire.trigger = 1.f;
        sim.step(kDt, head, l_fire, r);
        sim.step(kDt, head, l, r);
    }
    assert(p->loadedCount() == 2);

    // Open cylinder via Y (Left btn_secondary): MUST preserve the 2 loaded rounds!
    auto l_y = l; l_y.btn_secondary = true;
    sim.step(kDt, head, l_y, r);
    assert(p->cylinder_open);
    assert(p->loadedCount() == 2);

    // Load 1 round -> 3 rounds, then close cylinder via Y
    assert(sim.loadPistolRound(vesper::hands::Side::Left));
    assert(p->loadedCount() == 3);
    sim.step(kDt, head, l, r);
    sim.step(kDt, head, l_y, r);
    assert(!p->cylinder_open);
    assert(p->loadedCount() == 3);

    // Spawn catchable volley bolt aimed directly at Left pistol hand -> Bolt-Catch!
    sim.spawnVolleyBolt(ResidentSlot::FlankerR, l.pose.p, 7.0f, vesper::Ammo::Aether, true);
    for (int s = 0; s < 45 && sim.bolt_catches == 0; ++s) {
        sim.step(kDt, head, l, r);
    }
    assert(sim.bolt_catches == 1);
    assert(p->free_riposte_ready);
    assert(p->loadedCount() == 4); // +1 round chambered up to capacity!

    // Fire Free Riposte -> consumes 0 cylinder rounds (remains 4)!
    auto l_fire = l; l_fire.trigger = 1.f;
    sim.step(kDt, head, l_fire, r);
    assert(sim.free_ripostes_fired == 1);
    assert(!p->free_riposte_ready);
    assert(p->loadedCount() == 4);

    std::cout << "[PASS] testPistolsAndBoltCatchRiposte (round-preserving latch + bolt-catch 0-cost Free Riposte)\n";
}

// ---------------------------------------------------------------------------
// Test 7: Polearm Strict 2H Bracing & 3-Mode PolearmSpin
// ---------------------------------------------------------------------------
void testPolearmStrict2HAnd3Modes() {
    ArkhamFallCrawlerSim sim;
    assert(sim.reset(makeRoom(), makeStage()));
    sim.equipWeapon(vesper::hands::Side::Right, 10); // sunken_abbot (Polearm)
    auto head = neutralHead();

    // 1. Unbraced 1H polearm swing MUST be rejected
    const float hp0 = sim.residents[0].hp;
    auto l_loose = makeHand({-0.30f, 1.25f, -0.45f}, {0.f, 0.f, -1.f}, 0.f, 0.0f); // grip=0 -> unbraced!
    for (int i = 0; i <= 12; ++i) {
        auto r = makeHand({-0.10f + 0.025f * static_cast<float>(i), 1.35f, -0.45f}, {0.f, 0.f, -1.f}, 0.f, 1.f);
        sim.step(kDt, head, l_loose, r);
    }
    assert(sim.unbraced_polearm_rejects > 0);
    assert(sim.residents[0].hp == hp0);

    // 2. Mode 1: Braced fluid cut deals HP + guard damage
    for (int i = 0; i <= 14; ++i) {
        const float x = -0.15f + 0.025f * static_cast<float>(i);
        auto l = makeHand({x - 0.18f, 1.35f, -0.45f}, {0.f, 0.f, -1.f}, 0.f, 1.f);
        auto r = makeHand({x + 0.18f, 1.35f, -0.45f}, {0.f, 0.f, -1.f}, 0.f, 1.f);
        sim.step(kDt, head, l, r);
    }
    assert(sim.residents[0].hp < hp0);
    assert(sim.residents[0].guard < 100.f);

    // 3. Mode 2: Overhead horizontal revolution via PolearmSpin -> STRICTLY 0.0 HP damage, heavy guard strip
    sim.residents[0].hp = 120.f; sim.residents[0].guard = 100.f; sim.residents[0].staggered = false;
    sim.residents[1].hp = 120.f; sim.residents[1].guard = 100.f; sim.residents[1].staggered = false;
    sim.residents[2].hp = 120.f; sim.residents[2].guard = 100.f; sim.residents[2].staggered = false;
    sim.polearm_spin = {};
    const iron::Vec3 overhead_center{0.f, 1.85f, -0.25f};
    for (int step = 0; step < 65 && sim.polearm_sweeps == 0; ++step) {
        const float ang = static_cast<float>(step) * 0.12f;
        const iron::Vec3 offset{std::cos(ang) * 0.22f, 0.f, std::sin(ang) * 0.22f};
        auto r = makeHand(overhead_center - offset, {0.f, 0.f, -1.f}, 0.f, 1.f);
        auto l = makeHand(overhead_center + offset, {0.f, 0.f, -1.f}, 0.f, 1.f);
        sim.step(kDt, head, l, r);
    }
    assert(sim.polearm_sweeps >= 1);
    assert(sim.last_polearm_sweep_hp_dealt == 0.f);
    assert(sim.residents[0].hp == 120.f);
    assert(sim.residents[1].hp == 120.f);
    assert(sim.residents[2].hp == 120.f);
    assert(sim.residents[0].guard < 100.f);

    // 4. Mode 3: Front spin shield blocks incoming projectile ONLY (0 HP, 0 guard to enemies)
    sim.equipWeapon(vesper::hands::Side::Right, 8); // mourning_oar
    sim.residents[0].hp = 120.f; sim.residents[0].guard = 100.f; sim.residents[0].staggered = false;
    sim.residents[1].hp = 120.f; sim.residents[1].guard = 100.f; sim.residents[1].staggered = false;
    sim.residents[2].hp = 120.f; sim.residents[2].guard = 100.f; sim.residents[2].staggered = false;
    sim.polearm_spin = {};
    const iron::Vec3 front_center{0.f, 1.40f, -0.45f};
    bool spawned = false;
    for (int step = 0; step < 75 && sim.spin_deflects == 0; ++step) {
        const float ang = static_cast<float>(step) * 0.14f;
        const iron::Vec3 offset{std::cos(ang) * 0.20f, std::sin(ang) * 0.20f, 0.f};
        auto r = makeHand(front_center - offset, {0.f, 0.f, -1.f}, 0.f, 1.f);
        auto l = makeHand(front_center + offset, {0.f, 0.f, -1.f}, 0.f, 1.f);
        sim.step(kDt, head, l, r);
        if (!spawned && sim.polearm_spin.shield) {
            sim.spawnVolleyBolt(ResidentSlot::Lead, {0.f, 1.40f, 0.f}, 8.0f, vesper::Ammo::Plain, false);
            spawned = true;
        }
    }
    assert(sim.polearm_spin.shield);
    assert(sim.spin_deflects == 1);
    assert(sim.residents[0].hp == 120.f && sim.residents[0].guard == 100.f);

    std::cout << "[PASS] testPolearmStrict2HAnd3Modes (2H brace gate, Mode 1 cut, Mode 2 0-HP sweep, Mode 3 projectile-only spin)\n";
}

// ---------------------------------------------------------------------------
// Test 8: Lever Rifle Strict Foregrip Brace + Trigger-Held RifleLeverGesture + Release Gate
// ---------------------------------------------------------------------------
void testLeverRifleBracedGestureAndReleaseGate() {
    ArkhamFallCrawlerSim sim;
    assert(sim.reset(makeRoom(), makeStage()));
    sim.equipWeapon(vesper::hands::Side::Right, 20); // comet_brood (4-round rifle)
    auto* rifle = sim.activeRifleState(vesper::hands::Side::Right);
    assert(rifle != nullptr && rifle->chambered.has_value());

    auto head = neutralHead();
    auto l_unbraced = makeHand({-0.30f, 1.35f, -0.70f}, {0.f, 0.f, -1.f}, 0.f, 0.0f);
    auto r_idle     = makeHand({ 0.15f, 1.35f, -0.35f}, {0.f, 0.f, -1.f}, 0.f, 1.0f);
    sim.step(kDt, head, l_unbraced, r_idle);

    // 1. Unbraced firing must be rejected
    auto r_fire = r_idle; r_fire.trigger = 1.f;
    sim.step(kDt, head, l_unbraced, r_fire);
    assert(sim.unbraced_rifle_rejects == 1);
    assert(rifle->chambered.has_value());

    // 2. Foregrip-braced shot fires and empties chamber
    auto l_brace = makeHand({0.15f, 1.35f, -0.75f}, {0.f, 0.f, -1.f}, 0.f, 1.0f);
    sim.step(kDt, head, l_brace, r_idle);
    sim.step(kDt, head, l_brace, r_fire);
    assert(!rifle->chambered.has_value());
    assert(rifle->magazine.size() == 3);

    // 3. Manual lever cycle while braced & holding Trigger: move right hand down (-Y) and back (+Z), then return
    const iron::Vec3 base_p = r_idle.pose.p;
    for (int i = 1; i <= 14; ++i) {
        const float t = static_cast<float>(i) / 14.f;
        auto r_cycle = makeHand(base_p + iron::Vec3{0.f, -0.11f * t, 0.09f * t}, {0.f, 0.f, -1.f}, 1.f, 1.f);
        sim.step(kDt, head, l_brace, r_cycle);
    }
    for (int i = 1; i <= 14 && sim.lever_cycles == 0; ++i) {
        const float t = 1.f - static_cast<float>(i) / 14.f;
        auto r_cycle = makeHand(base_p + iron::Vec3{0.f, -0.11f * t, 0.09f * t}, {0.f, 0.f, -1.f}, 1.f, 1.f);
        sim.step(kDt, head, l_brace, r_cycle);
    }
    assert(sim.lever_cycles == 1);
    assert(rifle->chambered.has_value());
    assert(rifle->release_gate_required);
    assert(sim.q3.haptics.hasTag("lever_snap"));

    // 4. Release gate: keeping trigger held CANNOT fire!
    sim.step(kDt, head, l_brace, r_fire);
    assert(rifle->chambered.has_value());
    assert(sim.rifle_release_gate_blocks > 0);

    // 5. Release trigger -> clears release gate -> fresh trigger press fires!
    sim.step(kDt, head, l_brace, r_idle);
    assert(!rifle->release_gate_required);
    const float lead_hp_before = sim.residents[0].hp;
    sim.step(kDt, head, l_brace, r_fire);
    assert(!rifle->chambered.has_value());
    assert(sim.residents[0].hp < lead_hp_before);

    // 6. Side-port single-round load works
    const int before_rounds = rifle->totalRounds();
    assert(sim.loadRifleRound(vesper::hands::Side::Right));
    assert(rifle->totalRounds() == before_rounds + 1);

    std::cout << "[PASS] testLeverRifleBracedGestureAndReleaseGate (foregrip brace, Trigger-held RifleLeverGesture, release gate)\n";
}

} // namespace

int main() {
    testRoster24Complete();
    testGuardRailsHoldParryAndFail();
    testSignedCounterSequenceAndRelicSurge();
    testFreeflowTurnTakingDualCounterAndTakedown();
    testQuest3ControlsAndPlayspaceLocomotion();
    testPistolsAndBoltCatchRiposte();
    testPolearmStrict2HAnd3Modes();
    testLeverRifleBracedGestureAndReleaseGate();
    std::cout << "ALL ITERATION 07 TESTS PASSED.\n";
    return 0;
}
