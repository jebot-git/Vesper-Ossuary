// Unit tests for Iteration 11 — Reliquary Colossus (Large-Boss Part-Breaking,
// 3-Tier True Charged Slashes & Weak-Point Hunt — Monster Hunter x Bloodborne Bosses)
#include "sim.hpp"

#include <cassert>
#include <cmath>
#include <iostream>
#include <set>

using namespace vesper::vr::combat_iter;
using namespace vesper::vr::combat_iter::iter11;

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
                                bool btn_a = false, bool btn_b = false) {
    quest3::TouchPlusInput in{};
    in.pose = {p, orientForward(fwd)};
    in.trigger = trigger;
    in.grip = grip;
    in.btn_primary = btn_a;
    in.btn_secondary = btn_b;
    return in;
}

void performCutStroke(ReliquaryColossusSim& sim, vesper::hands::Side side,
                      iron::Vec3 start_p, iron::Vec3 dir, float dist_m = 0.26f,
                      int steps = 14, bool keep_other_braced = false) {
    const iron::Vec3 udir = iron::unit(dir, {1.f, 0.f, 0.f});
    const auto head = neutralHead();
    iron::Vec3 other_base = (side == vesper::hands::Side::Right)
                                ? iron::Vec3{-0.22f, 1.25f, -0.45f}
                                : iron::Vec3{0.22f, 1.25f, -0.45f};
    if (keep_other_braced) {
        // Keep support hand 0.36 m away along shaft so 2H brace holds across the cut
        other_base = start_p + iron::Vec3{0.f, 0.f, -0.36f};
    }

    auto l = makeHand(side == vesper::hands::Side::Left ? start_p : other_base);
    auto r = makeHand(side == vesper::hands::Side::Right ? start_p : other_base);
    sim.step(kDt, head, l, r);

    for (int i = 1; i <= steps; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(steps);
        const iron::Vec3 p = start_p + udir * (dist_m * t);
        const iron::Vec3 op = keep_other_braced ? (p + iron::Vec3{0.f, 0.f, -0.36f}) : other_base;
        if (side == vesper::hands::Side::Right) {
            r = makeHand(p);
            l = makeHand(op);
        } else {
            l = makeHand(p);
            r = makeHand(op);
        }
        sim.step(kDt, head, l, r);
    }
}

void performAxialThrust(ReliquaryColossusSim& sim, vesper::hands::Side side,
                        iron::Vec3 start_p, iron::Vec3 fwd_dir = {0.f, 0.f, -1.f},
                        float dist_m = 0.16f, int steps = 10) {
    const iron::Vec3 udir = iron::unit(fwd_dir, {0.f, 0.f, -1.f});
    const auto head = neutralHead();
    auto l = makeHand({-0.25f, 1.25f, -0.45f}, udir);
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

    ReliquaryColossusSim sim;
    assert(sim.reset(makeRoom(), makeStage()));

    std::set<int> pistol_caps;
    std::set<WeaponTrait> seen_traits;
    for (size_t i = 0; i < kRosterCount; ++i) {
        const auto& w = kRoster24[i];
        seen_traits.insert(w.per_weapon_trait);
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
    assert(seen_traits.size() == 24);
    const std::set<int> expected_caps{4, 5, 6, 8, 10, 12};
    assert(pistol_caps == expected_caps);
    std::cout << "[PASS] testRoster24Complete (24/24 weapons, 6/6/6/6 classes, pistol caps 4/5/6/8/10/12)\n";
}

// ---------------------------------------------------------------------------
// Test 2: 4 Breakable Parts, Toppled Stagger, 2.25x LanternHeart Crit & Phase 2
// ---------------------------------------------------------------------------
void testBossFourPartsToppleCritAndPhase2() {
    ReliquaryColossusSim sim;
    assert(sim.reset(makeRoom(), makeStage()));
    assert(sim.boss.phase == BossPhase::Phase1_ArmoredWarden);
    assert(!sim.boss.toppled);
    assert(!sim.boss.lanternHeartExposed());

    // 1. Armored LanternHeart resists HP damage (0.45x) before topple
    const float hp_before_armored = sim.boss.hp;
    sim.applyBossHit(BossPartId::LanternHeart, 100.f, 0.f, vesper::hands::Side::Right);
    assert(std::abs((hp_before_armored - sim.boss.hp) - 45.f) < 1e-3f);
    assert(sim.total_weakpoint_crits == 0);

    // 2. Shatter LeftGauntlet outer plate -> triggers Toppled Stagger & opens LanternHeart!
    const float standing_heart_y = sim.boss.partWorldPos(BossPartId::LanternHeart).y;
    sim.q3.haptics.clear();
    sim.applyBossHit(BossPartId::LeftGauntlet, 30.f, 200.f, vesper::hands::Side::Right);
    assert(sim.boss.part(BossPartId::LeftGauntlet).broken);
    assert(sim.boss.toppled);
    assert(sim.boss.topple_timer_s > 4.0f);
    assert(sim.boss.lanternHeartExposed());
    assert(sim.boss.partWorldPos(BossPartId::LanternHeart).y < standing_heart_y - 0.30f);
    assert(sim.q3.haptics.hasTag("plate_shatter"));
    assert(sim.q3.haptics.hasTag("limb_sever"));
    assert(sim.total_topples == 1);

    // 3. Strike exposed LanternHeart while toppled -> exact 2.25x crit multiplier!
    const float hp_before_crit = sim.boss.hp;
    sim.q3.haptics.clear();
    sim.applyBossHit(BossPartId::LanternHeart, 100.f, 20.f, vesper::hands::Side::Right);
    const float crit_dmg = hp_before_crit - sim.boss.hp;
    assert(std::abs(crit_dmg - 225.f) < 1e-3f);
    assert(sim.total_weakpoint_crits == 1);
    assert(sim.q3.haptics.hasTag("weakpoint_crit"));

    // 4. Break second outer plate (CenserCrown) -> triggers Phase 2 EnragedReliquary!
    sim.q3.haptics.clear();
    sim.applyBossHit(BossPartId::CenserCrown, 20.f, 200.f, vesper::hands::Side::Right);
    assert(sim.boss.part(BossPartId::CenserCrown).broken);
    assert(sim.boss.broken_plates_count == 2);
    assert(sim.boss.phase == BossPhase::Phase2_EnragedReliquary);
    assert(sim.q3.haptics.hasTag("phase_shift"));

    // 5. Verify RightGauntlet can also be broken cleanly
    sim.applyBossHit(BossPartId::RightGauntlet, 20.f, 200.f, vesper::hands::Side::Right);
    assert(sim.boss.part(BossPartId::RightGauntlet).broken);
    assert(sim.boss.broken_plates_count == 3);

    std::cout << "[PASS] testBossFourPartsToppleCritAndPhase2 (4 parts, Toppled Stagger, 2.25x LanternHeart crit, Phase 2)\n";
}

// ---------------------------------------------------------------------------
// Test 3: 3-Tier True Charged Slash (Lv1 -> Lv2 -> Lv3, "charge_tier" haptics, 2.4x)
// ---------------------------------------------------------------------------
void testThreeTierTrueChargedSlash() {
    ReliquaryColossusSim sim;
    assert(sim.reset(makeRoom(), makeStage()));
    sim.equipWeapon(vesper::hands::Side::Right, 1); // Last Processional (Sword, guard_pressure = 24)
    sim.targeted_part = BossPartId::LeftGauntlet;

    // 1. Baseline uncharged deliberate sword cut
    const float plate_before_uncharged = sim.boss.part(BossPartId::LeftGauntlet).plate_hp;
    performCutStroke(sim, vesper::hands::Side::Right, {-0.15f, 1.30f, -0.45f}, {1.f, 0.f, 0.f});
    const float uncharged_plate_dmg = plate_before_uncharged - sim.boss.part(BossPartId::LeftGauntlet).plate_hp;
    assert(uncharged_plate_dmg > 20.f);

    // Reset boss for clean Lv3 comparison
    sim.boss.reset();
    sim.melee_cooldown_s = {0.f, 0.f};
    sim.q3.haptics.clear();

    // 2. Hold Trigger during Sword wind-up for 1.25 s -> Lv1 -> Lv2 -> Lv3 ("charge_tier" haptics x3)
    const auto head = neutralHead();
    const auto l_idle = makeHand({-0.25f, 1.25f, -0.45f}, {0.f, 0.f, -1.f}, 0.f, 1.f);
    const auto r_hold = makeHand({-0.18f, 1.35f, -0.45f}, {0.f, 0.f, -1.f}, 1.0f, 1.f);

    const int charge_steps = static_cast<int>(std::ceil(1.25f / kDt));
    for (int i = 0; i < charge_steps; ++i) {
        sim.step(kDt, head, l_idle, r_hold);
    }
    assert(sim.charge_state[static_cast<size_t>(vesper::hands::Side::Right)].charge_tier == 3);
    assert(sim.q3.haptics.countTag("charge_tier") == 3);

    // 3. Release Trigger into a deliberate 6DoF cut -> 2.4x part-break damage!
    const float plate_before_lv3 = sim.boss.part(BossPartId::LeftGauntlet).plate_hp;
    performCutStroke(sim, vesper::hands::Side::Right, {-0.18f, 1.35f, -0.45f}, {1.f, 0.f, 0.f});
    const float lv3_plate_dmg = plate_before_lv3 - sim.boss.part(BossPartId::LeftGauntlet).plate_hp;
    assert(std::abs((lv3_plate_dmg / uncharged_plate_dmg) - 2.40f) < 1e-2f);
    assert(sim.total_charged_slashes == 1);
    assert(sim.q3.haptics.hasTag("charged_slash_impact"));

    // 4. Verify 2H-braced Polearm also charges Lv1 -> Lv2 -> Lv3, while unbraced Polearm cannot charge!
    sim.boss.reset();
    sim.equipWeapon(vesper::hands::Side::Right, 10); // Sunken Abbot (Polearm)
    sim.q3.haptics.clear();
    // Unbraced (left grip = 0.0)
    const auto l_unbraced = makeHand({-0.18f, 1.35f, -0.81f}, {0.f, 0.f, -1.f}, 0.f, 0.f);
    for (int i = 0; i < 60; ++i) {
        sim.step(kDt, head, l_unbraced, r_hold);
    }
    assert(!sim.q3.twoHandedBraced());
    assert(sim.charge_state[static_cast<size_t>(vesper::hands::Side::Right)].charge_tier == 0);
    assert(sim.q3.haptics.countTag("charge_tier") == 0);

    // Now 2H braced (both grips held, 0.36 m span) -> charges to Lv3 and unleashes 2.4x!
    const auto l_braced = makeHand({-0.18f, 1.35f, -0.81f}, {0.f, 0.f, -1.f}, 0.f, 1.f);
    for (int i = 0; i < charge_steps; ++i) {
        sim.step(kDt, head, l_braced, r_hold);
    }
    assert(sim.q3.twoHandedBraced());
    assert(sim.charge_state[static_cast<size_t>(vesper::hands::Side::Right)].charge_tier == 3);
    assert(sim.q3.haptics.countTag("charge_tier") == 3);

    const float plate_before_pole_lv3 = sim.boss.part(BossPartId::LeftGauntlet).plate_hp;
    performCutStroke(sim, vesper::hands::Side::Right, {-0.18f, 1.35f, -0.45f}, {1.f, 0.f, 0.f}, 0.26f, 14, true);
    const float pole_lv3_dmg = plate_before_pole_lv3 - sim.boss.part(BossPartId::LeftGauntlet).plate_hp;
    assert(pole_lv3_dmg > 100.f);
    assert(sim.total_charged_slashes == 2);

    // 5. Verify axial thrust works on Sword
    sim.boss.reset();
    sim.equipWeapon(vesper::hands::Side::Right, 0); // Hourhand Rapier
    sim.melee_cooldown_s = {0.f, 0.f};
    const float hp_before_thrust = sim.boss.hp;
    performAxialThrust(sim, vesper::hands::Side::Right, {0.10f, 1.30f, -0.35f});
    assert(sim.boss.hp < hp_before_thrust);

    std::cout << "[PASS] testThreeTierTrueChargedSlash (Sword & 2H Polearm Lv1->Lv2->Lv3, 3x charge_tier haptics, 2.4x part-break)\n";
}

// ---------------------------------------------------------------------------
// Test 4: Quest 3 Touch Plus Controls, Ammo Cycling, Holsters & TrackingVolume
// ---------------------------------------------------------------------------
void testQuest3ControlsAndTracking() {
    static_assert(!quest3::TouchPlusInput::kAllowStickLocomotion);

    ReliquaryColossusSim sim;
    assert(sim.reset(makeRoom(), makeStage()));
    const auto head = neutralHead();

    // 1. A/X cycles all 5 vesper::Ammo types cleanly
    const std::array<vesper::Ammo, 5> expected_order{
        vesper::Ammo::Heavy, vesper::Ammo::Cinder, vesper::Ammo::Bile,
        vesper::Ammo::Aether, vesper::Ammo::Plain};
    for (vesper::Ammo expected : expected_order) {
        auto l = makeHand({-0.25f, 1.25f, -0.45f}, {0.f, 0.f, -1.f}, 0.f, 1.f, true, false);
        auto r = makeHand({0.25f, 1.25f, -0.45f}, {0.f, 0.f, -1.f}, 0.f, 1.f, true, false);
        sim.step(kDt, head, l, r);
        assert(sim.selected_ammo[0] == expected);
        assert(sim.selected_ammo[1] == expected);
        // Release A/X
        l.btn_primary = false;
        r.btn_primary = false;
        sim.step(kDt, head, l, r);
    }

    // 2. B/Y swaps weapon at Quest 3 optical holster (ChestLeft = Polearm 10)
    sim.q3.haptics.clear();
    const iron::Vec3 chest_left_pos = sim.q3.holsterWorldPos(quest3::Q3HolsterSlot::ChestLeft);
    assert(sim.q3.tracking.isInOpticalCone(head, chest_left_pos));
    auto l_holster = makeHand(chest_left_pos, {0.f, 0.f, -1.f}, 0.f, 1.f, false, true);
    auto r_idle = makeHand({0.25f, 1.25f, -0.45f});
    sim.step(kDt, head, l_holster, r_idle);
    assert(sim.q3.left().equipped_weapon == 10);
    assert(sim.q3.haptics.hasTag("holster_swap"));

    // 3. TrackingVolume optical cone -> 0.35 s IMU grace -> Lost
    const auto r_behind = makeHand({0.25f, 1.25f, 0.50f}); // behind head (+Z)
    sim.step(0.10f, head, makeHand({-0.25f, 1.25f, -0.45f}), r_behind);
    assert(sim.q3.rightTracking().isImuGrace());
    assert(sim.q3.right().tracked);
    sim.step(0.30f, head, makeHand({-0.25f, 1.25f, -0.45f}), r_behind); // total 0.40s > 0.35s
    assert(sim.q3.rightTracking().isLost());
    assert(!sim.q3.right().tracked);

    std::cout << "[PASS] testQuest3ControlsAndTracking (kAllowStickLocomotion==false, A/X 5-ammo, B/Y optical holsters, 0.35s IMU grace)\n";
}

// ---------------------------------------------------------------------------
// Test 5: PlayspaceLocomotion — Crouch Duck Sweep, Sidestep Exit Slam & frameChange
// ---------------------------------------------------------------------------
void testPlayspaceLocomotionAndFrameChange() {
    ReliquaryColossusSim sim;
    assert(sim.reset(makeRoom(), makeStage()));
    const auto l = makeHand({-0.25f, 1.25f, -0.45f});
    const auto r = makeHand({0.25f, 1.25f, -0.45f});

    // 1. Horizontal Sweep: standing takes damage, physical crouch <= 1.15 m ducks cleanly
    sim.startHorizontalSweep(0.40f, 26.f);
    for (int i = 0; i < 40; ++i) {
        sim.step(kDt, neutralHead({0.f, 1.66f, 0.f}), l, r);
    }
    assert(sim.player_hp < 100.f);
    assert(sim.total_sweep_ducks == 0);

    sim.player_hp = 100.f;
    sim.startHorizontalSweep(0.40f, 26.f);
    for (int i = 0; i < 40; ++i) {
        const float y = (i >= 10) ? 1.04f : 1.66f; // Physical crouch <= 1.15 m
        sim.step(kDt, neutralHead({0.f, y, 0.f}), l, r);
    }
    assert(sim.player_hp == 100.f);
    assert(sim.total_sweep_ducks == 1);

    // 2. Floor Slam Zone: physical sidestep >= 16 cm exits zone even when turning head
    sim.startFloorSlam({0.f, 0.f, 0.f}, 0.55f, 0.40f, 32.f);
    for (int i = 0; i < 40; ++i) {
        const float x = (i >= 10) ? 0.24f : 0.0f; // >= 16 cm sidestep
        const float yaw = (i >= 12) ? 0.45f : 0.0f; // Head turn invariance check
        sim.step(kDt, neutralHead({x, 1.66f, 0.f}, yaw), l, r);
    }
    assert(sim.player_hp == 100.f);
    assert(sim.total_slam_evades == 1);

    // 3. frameChange() invariance: large STAGE translation + yaw rotation induces 0 hand velocity
    sim.step(kDt, neutralHead(), l, r);
    const vesper::hands::Pose moved_stage{{3.5f, 0.f, -2.5f}, iron::angles(0.75f)};
    sim.stepWithStagePose(kDt, moved_stage, neutralHead(), l, r);
    assert(sim.q3.combinedMotionSpeed() < 1e-3f);
    assert(!sim.q3.left().cut_qualified && !sim.q3.right().cut_qualified);
    assert(!sim.q3.left().thrust_qualified && !sim.q3.right().thrust_qualified);

    std::cout << "[PASS] testPlayspaceLocomotionAndFrameChange (crouch <=1.15m sweep duck, >=16cm slam evade, frameChange invariance)\n";
}

// ---------------------------------------------------------------------------
// Test 6: 6 Pistols (4/5/6/8/10/12 Round-Preserving Cylinders + Bolt-Catch Free Riposte)
// ---------------------------------------------------------------------------
void testSixPistolsAndBoltCatchFreeRiposte() {
    ReliquaryColossusSim sim;
    assert(sim.reset(makeRoom(), makeStage()));
    const auto head = neutralHead();

    // Verify all 6 pistols preserve rounds across B/Y cylinder latch open/close
    const iron::Vec3 aim_left{-0.25f, 1.48f, -0.58f};
    const iron::Vec3 aim_right{0.25f, 1.48f, -0.58f};
    for (int idx = 12; idx <= 17; ++idx) {
        sim.equipWeapon(vesper::hands::Side::Left, idx);
        auto* ps = sim.activePistolState(vesper::hands::Side::Left);
        assert(ps != nullptr);
        const int cap = ps->capacity;

        // Fire 1 round
        sim.step(kDt, head, makeHand(aim_left, {0, 0, -1}, 0.f, 1.f), makeHand(aim_right));
        sim.step(kDt, head, makeHand(aim_left, {0, 0, -1}, 1.f, 1.f), makeHand(aim_right));
        assert(ps->loadedCount() == cap - 1);

        // Open cylinder via Y (preserves remaining cap - 1 rounds!)
        sim.step(kDt, head, makeHand(aim_left, {0, 0, -1}, 0.f, 1.f, false, true), makeHand(aim_right));
        assert(ps->cylinder_open);
        assert(ps->loadedCount() == cap - 1);

        // Select Heavy ammo and load 1 round into the empty slot
        sim.selected_ammo[0] = vesper::Ammo::Heavy;
        assert(sim.loadPistolRound(vesper::hands::Side::Left));
        assert(ps->loadedCount() == cap);

        // Close cylinder via Y
        sim.step(kDt, head, makeHand(aim_left, {0, 0, -1}, 0.f, 1.f, false, false), makeHand(aim_right));
        sim.step(kDt, head, makeHand(aim_left, {0, 0, -1}, 0.f, 1.f, false, true), makeHand(aim_right));
        assert(!ps->cylinder_open);
        assert(ps->loadedCount() == cap);
        sim.step(kDt, head, makeHand(aim_left, {0, 0, -1}, 0.f, 1.f, false, false), makeHand(aim_right));
    }

    // Bolt-Catch -> 0-cost Free Riposte against boss lantern volley
    sim.boss.reset();
    sim.equipWeapon(vesper::hands::Side::Left, 14); // Condemned Visage (4-rd)
    auto* ps = sim.activePistolState(vesper::hands::Side::Left);
    // Spend 1 round so we can also verify +1 chambered on bolt catch
    sim.step(kDt, head, makeHand({-0.25f, 1.25f, -0.45f}, {0, 0, -1}, 1.f, 1.f), makeHand({0.25f, 1.25f, -0.45f}));
    sim.step(kDt, head, makeHand({-0.25f, 1.25f, -0.45f}, {0, 0, -1}, 0.f, 1.f), makeHand({0.25f, 1.25f, -0.45f}));
    assert(ps->loadedCount() == 3);

    const iron::Vec3 catch_hand_pos{-0.25f, 1.25f, -0.45f};
    sim.spawnLanternBolt(catch_hand_pos, 4.5f, vesper::Ammo::Heavy, true);
    for (int i = 0; i < 60 && sim.total_bolt_catches == 0; ++i) {
        sim.step(kDt, head, makeHand(catch_hand_pos, {0, 0, -1}, 0.f, 1.f), makeHand({0.25f, 1.25f, -0.45f}));
    }
    assert(sim.total_bolt_catches == 1);
    assert(ps->loadedCount() == 4); // +1 chambered back to 4/4!
    assert(ps->free_riposte_charges == 1);

    // Fire Free Riposte -> consumes 0 cylinder rounds (stays 4/4)!
    const float hp_before = sim.boss.hp;
    sim.step(kDt, head, makeHand(catch_hand_pos, {0, 0, -1}, 1.f, 1.f), makeHand({0.25f, 1.25f, -0.45f}));
    assert(sim.total_free_ripostes == 1);
    assert(ps->loadedCount() == 4);
    assert(sim.boss.hp < hp_before);

    std::cout << "[PASS] testSixPistolsAndBoltCatchFreeRiposte (6/6 round-preserving cylinders + Bolt-Catch 0-cost Free Riposte)\n";
}

// ---------------------------------------------------------------------------
// Test 7: 6 Polearms — Strictly 2H Braced 3-Mode (Cut, 0.0 HP Sweep, Projectile-Only Spin)
// ---------------------------------------------------------------------------
void testSixPolearmsStrict2HThreeModes() {
    ReliquaryColossusSim sim;
    assert(sim.reset(makeRoom(), makeStage()));
    const auto head = neutralHead();

    // 1. Verify all 6 polearms enforce strict 2H brace (unbraced = 0 damage)
    for (int idx = 6; idx <= 11; ++idx) {
        sim.equipWeapon(vesper::hands::Side::Right, idx);
        const float hp_before = sim.boss.hp;
        const float plate_before = sim.boss.part(BossPartId::LeftGauntlet).plate_hp;
        // Cut with left grip = 0 (unbraced!)
        auto l_open = makeHand({-0.25f, 1.25f, -0.45f}, {0, 0, -1}, 0.f, 0.f);
        sim.step(kDt, head, l_open, makeHand({-0.15f, 1.25f, -0.45f}, {0, 0, -1}, 0.f, 1.f));
        for (int i = 1; i <= 14; ++i) {
            const float x = -0.15f + 0.28f * (static_cast<float>(i) / 14.f);
            sim.step(kDt, head, l_open, makeHand({x, 1.25f, -0.45f}, {0, 0, -1}, 0.f, 1.f));
        }
        assert(sim.boss.hp == hp_before);
        assert(sim.boss.part(BossPartId::LeftGauntlet).plate_hp == plate_before);
    }

    // 2. Mode 2: 2H braced overhead horizontal revolution -> STRICTLY 0.0 HP damage + plate shatter!
    sim.boss.reset();
    sim.equipWeapon(vesper::hands::Side::Right, 10); // Sunken Abbot
    sim.targeted_part = BossPartId::LeftGauntlet;
    const float hp_before_sweep = sim.boss.hp;
    const float plate_before_sweep = sim.boss.part(BossPartId::LeftGauntlet).plate_hp;

    const iron::Vec3 pivot{0.f, 1.72f, -0.30f}; // overhead (relative.y > -0.10)
    const float half_span = 0.22f;
    for (int i = 0; i <= 85; ++i) {
        const float ang = static_cast<float>(i) * 0.08f; // > 4.7 rad horizontal revolution
        const iron::Vec3 dir{std::cos(ang), 0.f, std::sin(ang)};
        const iron::Vec3 grip_p = pivot - dir * half_span;
        const iron::Vec3 supp_p = pivot + dir * half_span;
        sim.step(kDt, head, makeHand(supp_p, dir, 0.f, 1.f), makeHand(grip_p, dir, 0.f, 1.f));
    }
    assert(sim.last_polearm_mode == 2);
    assert(sim.boss.hp == hp_before_sweep); // STRICTLY 0.0 HP damage!
    assert(sim.boss.part(BossPartId::LeftGauntlet).plate_hp < plate_before_sweep);

    // 3. Mode 3: 2H braced front pinwheel PolearmSpin::shield -> intercepts bolt ONLY (0.0 HP, 0.0 plate)
    sim.boss.reset();
    sim.equipWeapon(vesper::hands::Side::Right, 8); // Mourning Oar
    const float hp_before_spin = sim.boss.hp;
    const float plate_before_spin = sim.boss.part(BossPartId::LeftGauntlet).plate_hp;
    const iron::Vec3 front_pivot{0.f, 1.40f, -0.50f}; // forward > 0.18, relative.y < 0.12

    // Wind up front pinwheel (> 1.95 rad)
    for (int i = 0; i < 40; ++i) {
        const float ang = static_cast<float>(i) * 0.08f;
        const iron::Vec3 dir{std::cos(ang), std::sin(ang), 0.f};
        sim.step(kDt, head,
                 makeHand(front_pivot + dir * 0.18f, {0, 0, -1}, 0.f, 1.f),
                 makeHand(front_pivot - dir * 0.18f, {0, 0, -1}, 0.f, 1.f));
    }
    assert(sim.polearm_spin.shield);
    assert(sim.last_polearm_mode == 3);

    // Spawn lantern bolt aimed straight through front_pivot while spinning
    sim.spawnLanternBolt(front_pivot, 4.5f, vesper::Ammo::Aether, true);
    for (int i = 40; i < 110 && sim.total_spin_deflects == 0; ++i) {
        const float ang = static_cast<float>(i) * 0.08f;
        const iron::Vec3 dir{std::cos(ang), std::sin(ang), 0.f};
        sim.step(kDt, head,
                 makeHand(front_pivot + dir * 0.18f, {0, 0, -1}, 0.f, 1.f),
                 makeHand(front_pivot - dir * 0.18f, {0, 0, -1}, 0.f, 1.f));
    }
    assert(sim.total_spin_deflects == 1);
    assert(sim.boss.hp == hp_before_spin); // 0.0 HP to boss
    assert(sim.boss.part(BossPartId::LeftGauntlet).plate_hp == plate_before_spin); // 0.0 plate damage

    std::cout << "[PASS] testSixPolearmsStrict2HThreeModes (6/6 2H brace, Mode 2 0.0 HP plate shatter, Mode 3 projectile-only spin)\n";
}

// ---------------------------------------------------------------------------
// Test 8: 6 Lever-Action Rifles — Foregrip Brace, Trigger-Held Lever & Release Gate
// ---------------------------------------------------------------------------
void testSixLeverRiflesBraceLeverAndReleaseGate() {
    ReliquaryColossusSim sim;
    assert(sim.reset(makeRoom(), makeStage()));
    const auto head = neutralHead();

    for (int idx = 18; idx <= 23; ++idx) {
        sim.boss.reset();
        sim.equipWeapon(vesper::hands::Side::Right, idx);
        auto* rs = sim.activeRifleState(vesper::hands::Side::Right);
        assert(rs != nullptr);
        const int start_rounds = rs->totalRounds();

        // 1. Unbraced rifle CANNOT fire!
        const iron::Vec3 grip_p{0.18f, 1.38f, -0.35f};
        const iron::Vec3 aim_dir = iron::unit(sim.boss.partWorldPos(BossPartId::LeftGauntlet) - grip_p, {0, 0, -1});
        const iron::Vec3 fore_p = grip_p + aim_dir * 0.40f;
        sim.step(kDt, head, makeHand(fore_p, aim_dir, 0.f, 0.f), makeHand(grip_p, aim_dir, 0.f, 1.f));
        sim.step(kDt, head, makeHand(fore_p, aim_dir, 0.f, 0.f), makeHand(grip_p, aim_dir, 1.f, 1.f));
        assert(rs->totalRounds() == start_rounds);
        assert(rs->chambered.has_value());

        // 2. Foregrip-braced rifle fires shot #1 (with 1.55x piercing plate-break bonus!)
        sim.step(kDt, head, makeHand(fore_p, aim_dir, 0.f, 1.f), makeHand(grip_p, aim_dir, 0.f, 1.f));
        const float plate_before = sim.boss.part(BossPartId::LeftGauntlet).plate_hp;
        sim.step(kDt, head, makeHand(fore_p, aim_dir, 0.f, 1.f), makeHand(grip_p, aim_dir, 1.f, 1.f));
        assert(!rs->chambered.has_value());
        assert(rs->totalRounds() == start_rounds - 1);
        assert(sim.boss.part(BossPartId::LeftGauntlet).plate_hp < plate_before);

        // 3. Keep Trigger HELD and stroke down-and-back for manual RifleLeverGesture!
        const int cycles_before = sim.total_lever_cycles;
        // Out stroke (down -Y by 12 cm)
        for (int i = 1; i <= 8; ++i) {
            const float dy = -0.12f * (static_cast<float>(i) / 8.f);
            sim.step(kDt, head, makeHand(fore_p, aim_dir, 0.f, 1.f),
                     makeHand(grip_p + iron::Vec3{0.f, dy, 0.f}, aim_dir, 1.f, 1.f));
        }
        // Return stroke back to grip_p
        for (int i = 1; i <= 8; ++i) {
            const float dy = -0.12f * (1.f - static_cast<float>(i) / 8.f);
            sim.step(kDt, head, makeHand(fore_p, aim_dir, 0.f, 1.f),
                     makeHand(grip_p + iron::Vec3{0.f, dy, 0.f}, aim_dir, 1.f, 1.f));
        }
        assert(sim.total_lever_cycles == cycles_before + 1);
        assert(rs->chambered.has_value());
        assert(rs->must_release_trigger_to_fire); // Strict Release Gate active!

        // 4. Verify cannot fire while Trigger remains held
        sim.step(kDt, head, makeHand(fore_p, aim_dir, 0.f, 1.f), makeHand(grip_p, aim_dir, 1.f, 1.f));
        assert(rs->chambered.has_value());
        assert(rs->must_release_trigger_to_fire);

        // 5. Release Trigger -> clears Release Gate -> fresh Trigger pull fires shot #2!
        sim.step(kDt, head, makeHand(fore_p, aim_dir, 0.f, 1.f), makeHand(grip_p, aim_dir, 0.f, 1.f));
        assert(!rs->must_release_trigger_to_fire);
        sim.step(kDt, head, makeHand(fore_p, aim_dir, 0.f, 1.f), makeHand(grip_p, aim_dir, 1.f, 1.f));
        assert(!rs->chambered.has_value());
        assert(rs->totalRounds() == start_rounds - 2);
    }

    std::cout << "[PASS] testSixLeverRiflesBraceLeverAndReleaseGate (6/6 foregrip-braced, Trigger-held RifleLeverGesture, strict Release Gate)\n";
}

} // namespace

int main() {
    testRoster24Complete();
    testBossFourPartsToppleCritAndPhase2();
    testThreeTierTrueChargedSlash();
    testQuest3ControlsAndTracking();
    testPlayspaceLocomotionAndFrameChange();
    testSixPistolsAndBoltCatchFreeRiposte();
    testSixPolearmsStrict2HThreeModes();
    testSixLeverRiflesBraceLeverAndReleaseGate();
    std::cout << "ALL ITERATION 11 (RELIQUARY COLOSSUS) CHECKS PASSED!\n";
    return 0;
}
