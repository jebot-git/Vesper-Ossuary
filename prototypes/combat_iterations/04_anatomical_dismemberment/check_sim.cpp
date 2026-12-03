// Verification harness for Iteration 04 — Surgical Ossuary
// (6DoF Anatomical Targeting & Limb Severing)
// Compile:
//   c++ -std=c++20 -O2 -Wall -Wextra -Werror -I native -I /home/blux/de-xr/Iron-Soldier-XR/include
//     prototypes/combat_iterations/04_anatomical_dismemberment/check_sim.cpp -o /tmp/check_iter04 && /tmp/check_iter04

#include "sim.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <set>
#include <string>

namespace {

using namespace vesper;
using namespace vesper::vr;
using namespace vesper::vr::anatomical_dismemberment;

int g_checks = 0;

void require(bool cond, const char* expr, int line) {
    ++g_checks;
    if (!cond) {
        std::cerr << "FAIL at line " << line << ": " << expr << "\n";
        std::exit(1);
    }
}

#define CHECK(expr) require((expr), #expr, __LINE__)

PhysicalRoom makeTestRoom() {
    PhysicalRoom r{};
    r.floor = {
        {-2.0f, 0.f, -2.0f},
        { 2.0f, 0.f, -2.0f},
        { 2.0f, 0.f,  2.0f},
        {-2.0f, 0.f,  2.0f},
    };
    return r;
}

dungeon::Playspace makeTestStage() {
    dungeon::Playspace s{};
    s.width = 3.2f;
    s.depth = 3.2f;
    return s;
}

TouchPlusInput makeHand(iron::Vec3 pos, iron::Quaternion q = {0, 0, 0, 1},
                        float trig = 0.f, float grip = 1.f,
                        bool btn_a = false, bool btn_b = false) {
    TouchPlusInput in{};
    in.pose = {pos, q};
    in.trigger = trig;
    in.grip = grip;
    in.btn_primary = btn_a;
    in.btn_secondary = btn_b;
    return in;
}

iron::Quaternion lookAtDir(iron::Vec3 dir) {
    // OpenXR forward is -Z; align {0,0,-1} to unit(dir).
    const iron::Vec3 d = iron::unit(dir, {0, 0, -1});
    const float yaw = std::atan2(-d.x, -d.z);
    const float horiz = std::hypot(d.x, d.z);
    const float pitch = std::atan2(d.y, std::max(1e-5f, horiz));
    return iron::normalized(iron::compose(iron::angles(yaw), hands::axisAngle({1, 0, 0}, pitch)));
}

void settleRig(AnatomicalDismembermentSim& sim,
               const hands::Pose& head,
               const TouchPlusInput& left,
               const TouchPlusInput& right,
               int frames = 3,
               float dt = 1.f / 60.f) {
    for (int i = 0; i < frames; ++i) {
        sim.step(dt, head, left, right);
    }
}

void performDeliberateCut(AnatomicalDismembermentSim& sim,
                          const hands::Pose& head,
                          iron::Vec3 start_p,
                          iron::Vec3 end_p,
                          iron::Quaternion blade_q,
                          bool two_handed = false,
                          iron::Vec3 supp_offset = {-0.26f, 0.0f, 0.08f}) {
    const float dt = 1.f / 60.f;
    const int steps = 10; // ~167 ms >= 95 ms
    auto left_rest = makeHand(two_handed ? (start_p + supp_offset) : iron::Vec3{-0.30f, 1.15f, -0.35f},
                              blade_q, 0.f, two_handed ? 1.f : 0.f);
    auto right_rest = makeHand(start_p, blade_q, 0.f, 1.f);
    settleRig(sim, head, left_rest, right_rest, 2, dt);

    for (int i = 1; i <= steps; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(steps);
        const iron::Vec3 p = start_p + (end_p - start_p) * t;
        auto l = makeHand(two_handed ? (p + supp_offset) : iron::Vec3{-0.30f, 1.15f, -0.35f},
                          blade_q, 0.f, two_handed ? 1.f : 0.f);
        auto r = makeHand(p, blade_q, 0.f, 1.f);
        sim.step(dt, head, l, r);
    }
}

void performAxialThrust(AnatomicalDismembermentSim& sim,
                        const hands::Pose& head,
                        iron::Vec3 start_p,
                        iron::Vec3 target_p,
                        bool two_handed = false) {
    const float dt = 1.f / 60.f;
    const iron::Vec3 dir = iron::unit(target_p - start_p, {0, 0, -1});
    const iron::Quaternion q = lookAtDir(dir);
    const iron::Vec3 supp_off = dir * (-0.30f);

    // Pull back first so thrust_ready is guaranteed.
    for (int i = 0; i < 6; ++i) {
        const iron::Vec3 p = start_p - dir * (0.015f * static_cast<float>(i));
        sim.step(dt, head,
                 makeHand(two_handed ? (p + supp_off) : iron::Vec3{-0.30f, 1.15f, -0.35f}, q, 0.f, two_handed ? 1.f : 0.f),
                 makeHand(p, q, 0.f, 1.f));
    }
    const iron::Vec3 pulled = start_p - dir * 0.08f;
    // Drive axial thrust >= 14 cm over 6 frames (100 ms >= 55 ms, 6 >= 3 samples).
    for (int i = 1; i <= 6; ++i) {
        const float t = static_cast<float>(i) / 6.f;
        const iron::Vec3 p = pulled + dir * (0.20f * t);
        sim.step(dt, head,
                 makeHand(two_handed ? (p + supp_off) : iron::Vec3{-0.30f, 1.15f, -0.35f}, q, 0.f, two_handed ? 1.f : 0.f),
                 makeHand(p, q, 0.f, 1.f));
    }
}

void performPolearmSweep(AnatomicalDismembermentSim& sim, const hands::Pose& head) {
    const float dt = 1.f / 45.f;
    // Overhead/around-body horizontal revolution (> 4.7 rad) with two braced hands.
    for (int i = 0; i < 42; ++i) {
        const float ang = static_cast<float>(i) * 0.20f;
        const iron::Vec3 center = head.p + iron::Vec3{0.0f, 0.14f, -0.32f};
        const iron::Vec3 shaft_dir{std::cos(ang), 0.f, std::sin(ang)};
        const iron::Vec3 prim_p = center - shaft_dir * 0.18f;
        const iron::Vec3 supp_p = center + shaft_dir * 0.18f;
        sim.step(dt, head, makeHand(supp_p, {0, 0, 0, 1}, 0.f, 1.f),
                 makeHand(prim_p, {0, 0, 0, 1}, 0.f, 1.f));
    }
}

void performPolearmFrontSpin(AnatomicalDismembermentSim& sim, const hands::Pose& head) {
    const float dt = 1.f / 45.f;
    // Front pinwheel spin in XY plane at z = head.z - 0.42 m, y = head.y - 0.20 m.
    const iron::Vec3 pivot = head.p + iron::Vec3{0.0f, -0.20f, -0.42f};
    for (int i = 0; i < 24; ++i) {
        const float ang = static_cast<float>(i) * 0.16f;
        const iron::Vec3 shaft_dir{std::cos(ang), std::sin(ang), 0.f};
        const iron::Vec3 prim_p = pivot - shaft_dir * 0.18f;
        const iron::Vec3 supp_p = pivot + shaft_dir * 0.18f;
        sim.step(dt, head, makeHand(supp_p, {0, 0, 0, 1}, 0.f, 1.f),
                 makeHand(prim_p, {0, 0, 0, 1}, 0.f, 1.f));
    }
}

void performRifleLeverCycle(AnatomicalDismembermentSim& sim,
                            const hands::Pose& head,
                            iron::Vec3 aim_origin,
                            iron::Quaternion aim_q) {
    const float dt = 1.f / 60.f;
    const iron::Vec3 fwd = iron::rotate(aim_q, {0, 0, -1});
    const iron::Vec3 down = iron::rotate(aim_q, {0, -1, 0});
    const iron::Vec3 supp_p = aim_origin + fwd * 0.36f;

    // Trigger remains HELD (1.0f) throughout manual down-and-back lever stroke!
    const std::array<float, 10> stroke = {0.0f, 0.03f, 0.06f, 0.09f, 0.11f, 0.09f, 0.06f, 0.03f, 0.01f, 0.0f};
    for (float d : stroke) {
        const iron::Vec3 prim_p = aim_origin + down * d - fwd * (d * 0.35f);
        sim.step(dt, head,
                 makeHand(supp_p, aim_q, 0.f, 1.f),
                 makeHand(prim_p, aim_q, 1.f, 1.f));
        if (sim.rifle_state.isChambered()) break;
    }
}

} // namespace

int main() {
    static_assert(!TouchPlusInput::kAllowStickLocomotion,
                  "Quest 3 Touch Plus must enforce zero artificial stick locomotion");

    AnatomicalDismembermentSim sim;
    CHECK(sim.configurePlayspace(makeTestRoom(), makeTestStage(), iron::Vec3{0.f, 1.66f, 0.25f}));
    CHECK(sim.playspace.has_clear_room);
    CHECK(sim.playspace.isInsideClearRoom(sim.playspace.head_stage_pos));

    const hands::Pose neutral_head{{0.f, 1.66f, 0.25f}, {0, 0, 0, 1}};
    const TouchPlusInput rest_l = makeHand({-0.25f, 1.20f, -0.20f}, {0, 0, 0, 1}, 0.f, 0.f);
    const TouchPlusInput rest_r = makeHand({ 0.25f, 1.20f, -0.20f}, {0, 0, 0, 1}, 0.f, 1.f);

    // -----------------------------------------------------------------------
    // 1. Verify 24/24 Anatomical Weapon Profiles are distinct & match kRoster24
    // -----------------------------------------------------------------------
    std::set<int> sever_mult_buckets;
    for (size_t i = 0; i < kRosterCount; ++i) {
        const auto p = anatomicalProfile(i);
        CHECK(p.index == i);
        CHECK(std::abs(p.reach_m - kRoster24[i].length_m) < 1e-5f);
        CHECK(p.capacity == kRoster24[i].capacity);
        CHECK(p.sever_multiplier > 0.8f && p.sever_multiplier < 2.0f);
        sever_mult_buckets.insert(static_cast<int>(std::lround(p.sever_multiplier * 100.f)));
    }
    CHECK(sever_mult_buckets.size() >= 18); // rich per-weapon sever differentiation

    // -----------------------------------------------------------------------
    // 2. Verify A/X Ammo Cycle (5 vesper::Ammo types) & B/Y Cylinder Eject Latch
    // -----------------------------------------------------------------------
    sim.equipHand(hands::Side::Right, 12); // baroness_glass (6-rd pistol)
    settleRig(sim, neutral_head, rest_l, rest_r);
    CHECK(sim.selected_ammo == Ammo::Plain);
    const std::array<Ammo, 5> expected_cycle = {
        Ammo::Heavy, Ammo::Cinder, Ammo::Bile, Ammo::Aether, Ammo::Plain
    };
    for (Ammo exp : expected_cycle) {
        sim.q3.haptics.clear();
        sim.step(1.f / 60.f, neutral_head, rest_l,
                 makeHand({0.25f, 1.20f, -0.20f}, {0, 0, 0, 1}, 0.f, 1.f, true, false));
        CHECK(sim.selected_ammo == exp);
        CHECK(sim.q3.haptics.hasTag(hands::Side::Right, "cylinder_click"));
        sim.step(1.f / 60.f, neutral_head, rest_l, rest_r);
    }
    CHECK(sim.metrics.ammo_cycles == 5);

    // B/Y toggles round-preserving cylinder eject latch
    sim.pistol_state.configure(12, Ammo::Plain);
    // Fire 2 rounds -> 4 remain
    for (int s = 0; s < 2; ++s) {
        sim.step(1.f / 60.f, neutral_head, rest_l,
                 makeHand({0.25f, 1.20f, -0.20f}, {0, 0, 0, 1}, 1.f, 1.f));
        sim.step(1.f / 60.f, neutral_head, rest_l, rest_r);
    }
    CHECK(sim.pistol_state.loadedCount() == 4);
    // Press B to open cylinder
    sim.q3.haptics.clear();
    sim.step(1.f / 60.f, neutral_head, rest_l,
             makeHand({0.25f, 1.20f, -0.20f}, {0, 0, 0, 1}, 0.f, 1.f, false, true));
    CHECK(sim.pistol_state.cylinder_open);
    CHECK(sim.pistol_state.loadedCount() == 4); // round-preserving!
    CHECK(sim.q3.haptics.hasTag(hands::Side::Right, "cylinder_click"));
    sim.step(1.f / 60.f, neutral_head, rest_l, rest_r);
    // Load 1 Bile and 1 Aether round via pistol::loadSlot
    CHECK(sim.loadPistolRound(hands::Side::Right, Ammo::Bile));
    CHECK(sim.loadPistolRound(hands::Side::Right, Ammo::Aether));
    CHECK(sim.pistol_state.loadedCount() == 6);
    // Press B again to close cylinder -> still 6 rounds preserved!
    sim.step(1.f / 60.f, neutral_head, rest_l,
             makeHand({0.25f, 1.20f, -0.20f}, {0, 0, 0, 1}, 0.f, 1.f, false, true));
    CHECK(!sim.pistol_state.cylinder_open);
    CHECK(sim.pistol_state.loadedCount() == 6);
    sim.step(1.f / 60.f, neutral_head, rest_l, rest_r);

    // -----------------------------------------------------------------------
    // 3. Verify 4 Physical Hit Zones + Real Playspace Flanking & Crouching
    // -----------------------------------------------------------------------
    // 3a. WeaponArm sever disarms primary tell!
    sim.spawnEnemy("scythe_warden", {0.f, 0.f, -1.25f}, 0.f, 300.f);
    sim.equipHand(hands::Side::Right, 2); // pallid_moon (CrescentHook, WeaponArm specialist)
    // Physically flank to +X inside clearWalkingRoom -> >= 35 deg bearing -> +FLANK SEVER (1.5x)!
    const hands::Pose flank_head{{1.05f, 1.66f, -0.25f}, {0, 0, 0, 1}};
    sim.step(1.f / 60.f, flank_head, rest_l, rest_r);
    CHECK(sim.isFlankingEnemy());
    sim.startEnemyTell(true, 0.80f, {0, 1, 0}, false, false);
    CHECK(sim.enemy.tell.active);

    sim.q3.haptics.clear();
    const iron::Vec3 arm_pos = sim.enemy.zoneWorldPos(HitZone::WeaponArm);
    const iron::Quaternion arm_q = lookAtDir(arm_pos - iron::Vec3{0.65f, 1.20f, -0.55f});
    for (int k = 0; k < 3 && !sim.enemy.primary_tell_disarmed; ++k) {
        performDeliberateCut(sim, flank_head,
                             {0.85f, 1.45f, -0.55f},
                             {0.45f, 0.98f, -0.85f},
                             arm_q, false);
        settleRig(sim, flank_head, rest_l, makeHand({0.65f, 1.25f, -0.55f}, arm_q, 0.f, 1.f), 12);
    }
    CHECK(sim.enemy.primary_tell_disarmed);
    CHECK(sim.enemy.zone(HitZone::WeaponArm).severed);
    CHECK(!sim.enemy.tell.active); // active primary tell cancelled on disarm!
    CHECK(sim.metrics.weapon_arm_severs >= 1);
    CHECK(sim.metrics.flank_severs >= 1);
    CHECK(sim.q3.haptics.hasTag(hands::Side::Right, "limb_sever"));
    // Attempting a new primary tell while disarmed must be rejected:
    sim.startEnemyTell(true, 0.60f, {0, 1, 0});
    CHECK(!sim.enemy.tell.active);

    // 3b. HeadBell sever (+BELL SHATTER)
    sim.spawnEnemy("ward_husk", {0.f, 0.f, -1.20f}, 0.f, 260.f);
    sim.equipHand(hands::Side::Right, 3); // sainted_sabre (BelliedCut, HeadBell)
    const iron::Vec3 bell_pos = sim.enemy.zoneWorldPos(HitZone::HeadBell);
    const iron::Quaternion bell_q = lookAtDir(bell_pos - iron::Vec3{0.0f, 1.66f, -0.40f});
    for (int k = 0; k < 3 && !sim.enemy.bell_shattered; ++k) {
        performDeliberateCut(sim, neutral_head,
                             {-0.28f, 1.66f, -0.45f},
                             { 0.28f, 1.66f, -0.45f},
                             bell_q, false);
        settleRig(sim, neutral_head, rest_l, makeHand({0.f, 1.66f, -0.45f}, bell_q, 0.f, 1.f), 12);
    }
    CHECK(sim.enemy.bell_shattered);
    CHECK(sim.metrics.head_bell_severs >= 1);

    // 3c. Physical Crouch targets LegsStilts directly -> halves advance speed & opens grounded coup-de-grace!
    sim.spawnEnemy("theatre_butcher", {0.f, 0.f, -1.15f}, 0.f, 320.f);
    sim.equipHand(hands::Side::Right, 4); // twilight_shear (SerratedBleed, LegsStilts)
    const hands::Pose crouch_head{{0.f, 1.02f, 0.05f}, {0, 0, 0, 1}}; // <= 1.15 m crouch!
    sim.startEnemyTell(true, 0.30f, {1, 0, 0}, true, false); // high sweep
    settleRig(sim, crouch_head, rest_l, rest_r, 22); // crouches under high sweep -> +EVADE
    CHECK(sim.playspace.crouched);
    CHECK(sim.metrics.evades >= 1);

    const float base_spd = sim.enemy.base_advance_speed_mps;
    const iron::Quaternion leg_q = lookAtDir({0.f, -0.25f, -1.f});
    for (int k = 0; k < 3 && !sim.enemy.legs_crippled; ++k) {
        performDeliberateCut(sim, crouch_head,
                             {-0.30f, 0.55f, -0.35f},
                             { 0.30f, 0.55f, -0.35f},
                             leg_q, false);
        settleRig(sim, crouch_head, rest_l, makeHand({0.f, 0.55f, -0.35f}, leg_q, 0.f, 1.f), 12);
    }
    CHECK(sim.enemy.legs_crippled);
    CHECK(std::abs(sim.enemy.advance_speed_mps - base_spd * 0.5f) < 1e-4f);
    CHECK(sim.enemy.grounded_coup_de_grace_open);
    CHECK(sim.metrics.legs_stilts_cripples >= 1);
    CHECK(sim.metrics.crouch_leg_hits >= 1);

    // Execute grounded coup-de-grace with axial Sword thrust!
    sim.equipHand(hands::Side::Right, 0); // hourhand_rapier
    performAxialThrust(sim, crouch_head, {0.f, 0.72f, -0.35f}, sim.enemy.zoneWorldPos(HitZone::CoreSeal), false);
    CHECK(sim.enemy.core_ruptured);
    CHECK(!sim.enemy.alive());
    CHECK(sim.enemy.physiologyStage() == PhysiologyStage::Collapsed);
    CHECK(sim.metrics.coup_de_grace_kills >= 1);

    // -----------------------------------------------------------------------
    // 4. Verify 5 vesper::Ammo Effects (Heavy, Cinder, Bile, Aether) + CoreSeal Rupture
    // -----------------------------------------------------------------------
    sim.spawnEnemy("theatre_butcher", {0.f, 0.f, -1.55f}, 0.f, 400.f);
    sim.equipHand(hands::Side::Right, 14); // condemned_visage (4-rd magnum)
    const iron::Vec3 aim_origin{0.18f, 1.22f, -0.20f};
    const iron::Quaternion aim_arm = lookAtDir(sim.enemy.zoneWorldPos(HitZone::WeaponArm) - aim_origin);
    const iron::Quaternion aim_core = lookAtDir(sim.enemy.zoneWorldPos(HitZone::CoreSeal) - aim_origin);

    // Load 4 distinct ammo types: Bile, Heavy, Cinder, Aether
    sim.pistol_state.configure(14, Ammo::Bile);
    sim.pistol_state.chambers[0] = Ammo::Bile;
    sim.pistol_state.chambers[1] = Ammo::Heavy;
    sim.pistol_state.chambers[2] = Ammo::Cinder;
    sim.pistol_state.chambers[3] = Ammo::Aether;
    const float armor_before_bile = sim.enemy.zone(HitZone::WeaponArm).armor_plating;
    // Shot 1: Bile softens plated WeaponArm
    settleRig(sim, neutral_head, rest_l, makeHand(aim_origin, aim_arm, 0.f, 1.f), 2);
    sim.step(1.f / 60.f, neutral_head, rest_l, makeHand(aim_origin, aim_arm, 1.f, 1.f));
    sim.step(1.f / 60.f, neutral_head, rest_l, makeHand(aim_origin, aim_arm, 0.f, 1.f));
    CHECK(sim.enemy.zone(HitZone::WeaponArm).bile_softened);
    CHECK(sim.enemy.zone(HitZone::WeaponArm).armor_plating < armor_before_bile);
    CHECK(sim.metrics.bile_softens >= 1);

    // Shot 2: Heavy shatters bone joint
    sim.step(1.f / 60.f, neutral_head, rest_l, makeHand(aim_origin, aim_arm, 1.f, 1.f));
    sim.step(1.f / 60.f, neutral_head, rest_l, makeHand(aim_origin, aim_arm, 0.f, 1.f));
    CHECK(sim.metrics.heavy_bone_shatters >= 1);

    // Shot 3: Cinder cauterizes/ignites
    sim.step(1.f / 60.f, neutral_head, rest_l, makeHand(aim_origin, aim_arm, 1.f, 1.f));
    sim.step(1.f / 60.f, neutral_head, rest_l, makeHand(aim_origin, aim_arm, 0.f, 1.f));
    CHECK(sim.enemy.cauterized_burning);
    CHECK(sim.metrics.cinder_cauterizes >= 1);

    // Shot 4: Aether reveals CoreSeal seam -> triggers instant rupture!
    sim.step(1.f / 60.f, neutral_head, rest_l, makeHand(aim_origin, aim_core, 1.f, 1.f));
    sim.step(1.f / 60.f, neutral_head, rest_l, makeHand(aim_origin, aim_core, 0.f, 1.f));
    CHECK(sim.metrics.aether_reveals >= 1);
    CHECK(sim.enemy.core_ruptured);
    CHECK(sim.metrics.core_seal_ruptures >= 2);

    // -----------------------------------------------------------------------
    // 5. Verify Sword Parry + Waggle Rejection + Pistol Bolt-Catch Riposte
    // -----------------------------------------------------------------------
    sim.spawnEnemy("ward_husk", {0.f, 0.f, -1.25f}, 0.f, 240.f);
    sim.equipHand(hands::Side::Right, 5); // vestry_shard
    sim.startEnemyTell(true, 0.25f, {0.f, 1.f, 0.f}, false, false);
    sim.q3.haptics.clear();
    // Align blade along {0, 1, 0} rail to parry
    const iron::Quaternion parry_q = lookAtDir({0.f, 1.f, 0.f});
    sim.step(1.f / 60.f, neutral_head, rest_l, makeHand({0.10f, 1.30f, -0.35f}, parry_q, 0.f, 1.f));
    CHECK(sim.metrics.sword_parries >= 1);
    CHECK(sim.q3.haptics.hasTag(hands::Side::Right, "parry_clang"));

    // Short wrist waggle (< 95 ms) must NOT qualify as a cut
    settleRig(sim, neutral_head, rest_l, makeHand({0.f, 1.25f, -0.35f}, {0, 0, 0, 1}, 0.f, 1.f), 12);
    const int cuts_before_waggle = sim.metrics.sword_cuts;
    sim.step(1.f / 60.f, neutral_head, rest_l, makeHand({0.03f, 1.25f, -0.35f}, {0, 0, 0, 1}, 0.f, 1.f));
    sim.step(1.f / 60.f, neutral_head, rest_l, makeHand({0.00f, 1.25f, -0.35f}, {0, 0, 0, 1}, 0.f, 1.f));
    CHECK(sim.metrics.sword_cuts == cuts_before_waggle);
    CHECK(sim.metrics.waggles_rejected >= 1);

    // Pistol bolt-catch riposte: catches incoming projectile without consuming cylinder round!
    sim.equipHand(hands::Side::Right, 15); // pilgrims_compass (5-rd)
    const int rounds_before_catch = sim.pistol_state.loadedCount();
    const iron::Vec3 pistol_p{0.15f, 1.25f, -0.25f};
    const iron::Quaternion pistol_q{0, 0, 0, 1}; // faces -Z
    settleRig(sim, neutral_head, rest_l, makeHand(pistol_p, pistol_q, 0.f, 1.f), 2);
    sim.spawnProjectile(pistol_p + iron::Vec3{0.f, 0.f, -0.24f}, {0.f, 0.f, 2.0f}, 0.08f);
    sim.q3.haptics.clear();
    sim.step(1.f / 60.f, neutral_head, rest_l, makeHand(pistol_p, pistol_q, 1.f, 1.f));
    CHECK(sim.metrics.bolt_catch_ripostes >= 1);
    CHECK(sim.pistol_state.loadedCount() == rounds_before_catch); // FREE riposte!
    CHECK(sim.q3.haptics.hasTag(hands::Side::Right, "parry_clang"));

    // -----------------------------------------------------------------------
    // 6. Verify Strictly 2H Polearm 3-Mode Separation (Fluid Cut / 0 HP Sweep / Pinwheel Spin)
    // -----------------------------------------------------------------------
    sim.spawnEnemy("scythe_warden", {0.f, 0.f, -1.45f}, 0.f, 340.f);
    sim.equipHand(hands::Side::Right, 10); // sunken_abbot (ShearCleaver)
    // 1H unbraced swing MUST be rejected!
    const int cuts_before_1h = sim.metrics.polearm_fluid_cuts;
    performDeliberateCut(sim, neutral_head, {-0.25f, 1.20f, -0.35f}, {0.35f, 1.20f, -0.35f}, {0, 0, 0, 1}, false);
    CHECK(sim.metrics.polearm_fluid_cuts == cuts_before_1h);
    CHECK(sim.metrics.unbraced_polearm_rejected >= 1);

    // Engage 2H brace -> auto brace_snap haptic!
    sim.q3.haptics.clear();
    sim.step(1.f / 60.f, neutral_head,
             makeHand({-0.18f, 1.20f, -0.45f}, {0, 0, 0, 1}, 0.f, 1.f),
             makeHand({ 0.14f, 1.20f, -0.35f}, {0, 0, 0, 1}, 0.f, 1.f));
    CHECK(sim.q3.twoHandedBraced());
    CHECK(sim.q3.haptics.hasTag("brace_snap"));

    // Mode 1: 2H fluid cut deals HP & sever
    const float hp_before_cut = sim.enemy.hp;
    performDeliberateCut(sim, neutral_head, {-0.20f, 1.20f, -0.35f}, {0.32f, 1.20f, -0.35f}, {0, 0, 0, 1}, true);
    CHECK(sim.metrics.polearm_fluid_cuts >= 1);
    CHECK(sim.enemy.hp < hp_before_cut);

    // Mode 2: Around-body / overhead sweep deals STRICTLY 0.0 HP damage & shatters guard!
    const float hp_before_sweep = sim.enemy.hp;
    const float guard_before_sweep = sim.enemy.guard;
    performPolearmSweep(sim, neutral_head);
    CHECK(sim.metrics.polearm_sweeps >= 1);
    CHECK(sim.metrics.polearm_sweep_hp_damage == 0.0f);
    CHECK(std::abs(sim.enemy.hp - hp_before_sweep) < 1e-5f);
    CHECK(sim.enemy.guard < guard_before_sweep);

    // Mode 3: Front pinwheel spin blocks projectiles ONLY!
    sim.polearm_spin = {};
    performPolearmFrontSpin(sim, neutral_head);
    CHECK(sim.polearm_spin.shield);
    // Spawn projectile crossing the pinwheel shield plane at z = neutral_head.p.z - 0.42f = -0.17f
    sim.spawnProjectile({0.0f, neutral_head.p.y - 0.20f, -0.25f}, {0.f, 0.f, 8.0f}, 0.08f);
    sim.q3.haptics.clear();
    {
        const float dt = 1.f / 45.f;
        const iron::Vec3 pivot = neutral_head.p + iron::Vec3{0.0f, -0.20f, -0.42f};
        for (int i = 24; i < 30 && sim.projectile.active; ++i) {
            const float ang = static_cast<float>(i) * 0.16f;
            const iron::Vec3 shaft_dir{std::cos(ang), std::sin(ang), 0.f};
            sim.step(dt, neutral_head,
                     makeHand(pivot + shaft_dir * 0.18f, {0, 0, 0, 1}, 0.f, 1.f),
                     makeHand(pivot - shaft_dir * 0.18f, {0, 0, 0, 1}, 0.f, 1.f));
        }
    }
    CHECK(sim.metrics.polearm_spin_deflects >= 1);
    CHECK(!sim.projectile.active);
    CHECK(sim.q3.haptics.hasTag("parry_clang"));

    // -----------------------------------------------------------------------
    // 7. Verify Strictly Foregrip-Braced Lever Rifle + Trigger-Held Lever + Release Gate
    // -----------------------------------------------------------------------
    sim.spawnEnemy("theatre_butcher", {0.f, 0.f, -2.10f}, 0.f, 400.f);
    sim.equipHand(hands::Side::Right, 21); // dolmen_oracle (4-rd rail rifle)
    const iron::Vec3 rifle_origin{0.18f, 1.34f, -0.20f};
    const iron::Quaternion rifle_q = lookAtDir(sim.enemy.zoneWorldPos(HitZone::WeaponArm) - rifle_origin);
    const iron::Vec3 rifle_fwd = iron::rotate(rifle_q, {0, 0, -1});
    const iron::Vec3 foregrip_p = rifle_origin + rifle_fwd * 0.36f;

    // Unbraced shot MUST be rejected!
    settleRig(sim, neutral_head, rest_l, makeHand(rifle_origin, rifle_q, 0.f, 1.f), 2);
    sim.step(1.f / 60.f, neutral_head, rest_l, makeHand(rifle_origin, rifle_q, 1.f, 1.f));
    CHECK(sim.metrics.unbraced_rifle_rejected >= 1);
    CHECK(sim.metrics.rifle_shots == 0);
    sim.step(1.f / 60.f, neutral_head, rest_l, makeHand(rifle_origin, rifle_q, 0.f, 1.f));

    // Foregrip-braced shot succeeds!
    settleRig(sim, neutral_head, makeHand(foregrip_p, rifle_q, 0.f, 1.f), makeHand(rifle_origin, rifle_q, 0.f, 1.f), 2);
    CHECK(sim.q3.twoHandedBraced());
    sim.step(1.f / 60.f, neutral_head, makeHand(foregrip_p, rifle_q, 0.f, 1.f), makeHand(rifle_origin, rifle_q, 1.f, 1.f));
    CHECK(sim.metrics.rifle_shots == 1);
    CHECK(!sim.rifle_state.isChambered());

    // Keep trigger HELD and perform manual RifleLeverGesture -> lever_snap + release gate!
    sim.q3.haptics.clear();
    performRifleLeverCycle(sim, neutral_head, rifle_origin, rifle_q);
    CHECK(sim.metrics.rifle_lever_cycles == 1);
    CHECK(sim.rifle_state.isChambered());
    CHECK(sim.rifle_state.must_release_trigger);
    CHECK(sim.q3.haptics.hasTag(hands::Side::Right, "lever_snap"));

    // Release gate: while trigger stays held (or not released below threshold), cannot fire a 2nd shot!
    sim.step(1.f / 60.f, neutral_head, makeHand(foregrip_p, rifle_q, 0.f, 1.f), makeHand(rifle_origin, rifle_q, 0.50f, 1.f));
    sim.step(1.f / 60.f, neutral_head, makeHand(foregrip_p, rifle_q, 0.f, 1.f), makeHand(rifle_origin, rifle_q, 1.f, 1.f));
    CHECK(sim.metrics.rifle_release_gate_blocks >= 1);
    CHECK(sim.metrics.rifle_shots == 1);

    // Release trigger cleanly (< 0.35), then pull again -> 2nd shot fires!
    sim.step(1.f / 60.f, neutral_head, makeHand(foregrip_p, rifle_q, 0.f, 1.f), makeHand(rifle_origin, rifle_q, 0.f, 1.f));
    CHECK(!sim.rifle_state.must_release_trigger);
    sim.step(1.f / 60.f, neutral_head, makeHand(foregrip_p, rifle_q, 0.f, 1.f), makeHand(rifle_origin, rifle_q, 1.f, 1.f));
    CHECK(sim.metrics.rifle_shots == 2);

    // -----------------------------------------------------------------------
    // 8. Verify frameChange() Invariance (0.000 m/s false velocity, 0 false triggers)
    // -----------------------------------------------------------------------
    sim.spawnEnemy("ward_husk", {3.2f, 0.f, -3.7f}, 0.f, 240.f);
    sim.equipHand(hands::Side::Right, 1); // last_processional
    settleRig(sim, neutral_head, rest_l, rest_r, 3);
    const int cuts_before_jump = sim.metrics.sword_cuts;
    const int thrusts_before_jump = sim.metrics.sword_thrusts;
    sim.applyStagePose({{3.2f, 0.f, -2.5f}, iron::angles(0.65f)});
    sim.step(1.f / 60.f, neutral_head, rest_l, rest_r);
    CHECK(sim.q3.right().speed_mps < 1e-3f);
    CHECK(sim.q3.left().speed_mps < 1e-3f);
    CHECK(sim.metrics.sword_cuts == cuts_before_jump);
    CHECK(sim.metrics.sword_thrusts == thrusts_before_jump);
    sim.returnToStageAnchor();
    sim.step(1.f / 60.f, neutral_head, rest_l, rest_r);
    CHECK(sim.playspace.anchorDriftMeters() < 1e-5f);

    // -----------------------------------------------------------------------
    // 9. Exercise ALL 24/24 kRoster24 Weapons (6 Swords, 6 Polearms, 6 Pistols, 6 Rifles)
    // -----------------------------------------------------------------------
    std::set<uint8_t> pistol_caps;
    for (size_t i = 0; i < kRosterCount; ++i) {
        const auto& spec = kRoster24[i];
        sim.spawnEnemy("ward_husk", {0.f, 0.f, -1.30f}, 0.f, 260.f);
        sim.equipHand(hands::Side::Right, static_cast<int>(i));
        if (spec.weapon_class == WeaponClass::Sword) {
            settleRig(sim, neutral_head, rest_l, makeHand({-0.22f, 1.20f, -0.35f}, {0, 0, 0, 1}, 0.f, 1.f), 14);
            performDeliberateCut(sim, neutral_head, {-0.22f, 1.20f, -0.35f}, {0.28f, 1.20f, -0.35f}, {0, 0, 0, 1}, false);
        } else if (spec.weapon_class == WeaponClass::Polearm) {
            settleRig(sim, neutral_head,
                      makeHand({-0.48f, 1.20f, -0.27f}, {0, 0, 0, 1}, 0.f, 1.f),
                      makeHand({-0.22f, 1.20f, -0.35f}, {0, 0, 0, 1}, 0.f, 1.f), 16);
            performDeliberateCut(sim, neutral_head, {-0.22f, 1.20f, -0.35f}, {0.30f, 1.20f, -0.35f}, {0, 0, 0, 1}, true);
        } else if (spec.weapon_class == WeaponClass::Pistol) {
            pistol_caps.insert(spec.capacity);
            CHECK(sim.pistol_state.capacity == static_cast<int>(spec.capacity));
            const iron::Quaternion q = lookAtDir(sim.enemy.zoneWorldPos(HitZone::WeaponArm) - aim_origin);
            settleRig(sim, neutral_head, rest_l, makeHand(aim_origin, q, 0.f, 1.f), 2);
            sim.step(1.f / 60.f, neutral_head, rest_l, makeHand(aim_origin, q, 1.f, 1.f));
            sim.step(1.f / 60.f, neutral_head, rest_l, makeHand(aim_origin, q, 0.f, 1.f));
        } else if (spec.weapon_class == WeaponClass::Rifle) {
            CHECK(sim.rifle_state.capacity == static_cast<int>(spec.capacity));
            const iron::Quaternion q = lookAtDir(sim.enemy.zoneWorldPos(HitZone::WeaponArm) - rifle_origin);
            const iron::Vec3 fg = rifle_origin + iron::rotate(q, {0, 0, -1}) * 0.36f;
            settleRig(sim, neutral_head, makeHand(fg, q, 0.f, 1.f), makeHand(rifle_origin, q, 0.f, 1.f), 2);
            sim.step(1.f / 60.f, neutral_head, makeHand(fg, q, 0.f, 1.f), makeHand(rifle_origin, q, 1.f, 1.f));
            sim.step(1.f / 60.f, neutral_head, makeHand(fg, q, 0.f, 1.f), makeHand(rifle_origin, q, 0.f, 1.f));
        }
        CHECK(sim.metrics.weapons_used[i]);
    }
    CHECK(sim.metrics.weaponsUsedCount() == 24);
    CHECK((pistol_caps == std::set<uint8_t>{4, 5, 6, 8, 10, 12}));
    CHECK(sim.metrics.fluid_drops_active <= SimMetrics::kFluidDropBudget);

    std::printf(
        "check_iter04: ALL PASS (checks=%d, weapons=%zu/24, ammo_cycles=%d, cyl_toggles=%d, "
        "severs[bell=%d,arm=%d,legs=%d,core=%d,coup=%d], flank_severs=%d, crouch_legs=%d, evades=%d, "
        "ammo[heavy=%d,cinder=%d,bile=%d,aether=%d], sword[cuts=%d,thrusts=%d,parries=%d,waggles_rej=%d], "
        "pistol[shots=%d,ripostes=%d], polearm[cuts=%d,sweeps=%d,sweep_hp=%.1f,spin=%d,unbraced_rej=%d], "
        "rifle[shots=%d,lever=%d,gate_blk=%d,unbraced_rej=%d], fluid_drops=%d/96, hitstops=%d)\n",
        g_checks,
        sim.metrics.weaponsUsedCount(),
        sim.metrics.ammo_cycles,
        sim.metrics.cylinder_toggles,
        sim.metrics.head_bell_severs,
        sim.metrics.weapon_arm_severs,
        sim.metrics.legs_stilts_cripples,
        sim.metrics.core_seal_ruptures,
        sim.metrics.coup_de_grace_kills,
        sim.metrics.flank_severs,
        sim.metrics.crouch_leg_hits,
        sim.metrics.evades,
        sim.metrics.heavy_bone_shatters,
        sim.metrics.cinder_cauterizes,
        sim.metrics.bile_softens,
        sim.metrics.aether_reveals,
        sim.metrics.sword_cuts,
        sim.metrics.sword_thrusts,
        sim.metrics.sword_parries,
        sim.metrics.waggles_rejected,
        sim.metrics.pistol_shots,
        sim.metrics.bolt_catch_ripostes,
        sim.metrics.polearm_fluid_cuts,
        sim.metrics.polearm_sweeps,
        static_cast<double>(sim.metrics.polearm_sweep_hp_damage),
        sim.metrics.polearm_spin_deflects,
        sim.metrics.unbraced_polearm_rejected,
        sim.metrics.rifle_shots,
        sim.metrics.rifle_lever_cycles,
        sim.metrics.rifle_release_gate_blocks,
        sim.metrics.unbraced_rifle_rejected,
        sim.metrics.fluid_drops_active,
        sim.metrics.hitstops_triggered);
    return 0;
}
