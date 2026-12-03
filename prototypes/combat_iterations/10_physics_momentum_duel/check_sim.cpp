// Deterministic unit tests for Iteration 10 — Sovereign Momentum
// (6DoF Physics Weight, Blade-Binding & Leverage Duel).
#include "sim.hpp"

#include <cassert>
#include <cmath>
#include <iostream>
#include <set>

using namespace vesper;
using namespace vesper::vr;
using namespace vesper::vr::combat_iter;
using namespace vesper::vr::combat_iter::quest3;
using namespace vesper::vr::combat_iter::iter10;

namespace {

PhysicalRoom makeRoom() {
    PhysicalRoom r{};
    r.floor = {{-2.0f, 0.f, -2.0f}, {2.0f, 0.f, -2.0f},
               { 2.0f, 0.f,  2.0f}, {-2.0f, 0.f, 2.0f}};
    return r;
}

hands::Pose identityHead(iron::Vec3 p = {0.f, 1.66f, 0.f}) {
    return {p, {0.f, 0.f, 0.f, 1.f}};
}

TouchPlusInput makeHand(iron::Vec3 p, iron::Quaternion q = {0.f, 0.f, 0.f, 1.f},
                        float trig = 0.f, float grip = 1.f,
                        bool primary = false, bool secondary = false) {
    TouchPlusInput in{};
    in.pose = {p, iron::normalized(q)};
    in.trigger = trig;
    in.grip = grip;
    in.btn_primary = primary;
    in.btn_secondary = secondary;
    return in;
}

// Perform a deliberate horizontal cut with right hand over 12 frames (133 ms @ 90 Hz).
void performDeliberateCut(PhysicsMomentumDuelSim& sim,
                          iron::Vec3 head_start,
                          iron::Vec3 head_step_per_frame,
                          iron::Vec3 r_start,
                          iron::Vec3 r_end,
                          iron::Vec3 l_pos,
                          bool left_grip = false,
                          float r_grip = 1.f) {
    constexpr float dt = 1.f / 90.f;
    constexpr int frames = 14;
    for (int i = 0; i < frames; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(frames - 1);
        const iron::Vec3 hp = head_start + head_step_per_frame * static_cast<float>(i);
        const iron::Vec3 rp = r_start + (r_end - r_start) * t;
        const iron::Vec3 lp = l_pos + head_step_per_frame * static_cast<float>(i);
        sim.step(dt, identityHead(hp),
                 makeHand(lp, {0, 0, 0, 1}, 0.f, left_grip ? 1.f : 0.f),
                 makeHand(rp, {0, 0, 0, 1}, 0.f, r_grip));
    }
}

void testRosterAndQuest3Contracts() {
    static_assert(TouchPlusInput::kAllowStickLocomotion == false,
                  "Stick locomotion must remain strictly disabled");
    static_assert(kRosterCount == 24);
    assert(countByClass(WeaponClass::Sword) == 6);
    assert(countByClass(WeaponClass::Polearm) == 6);
    assert(countByClass(WeaponClass::Pistol) == 6);
    assert(countByClass(WeaponClass::Rifle) == 6);

    std::set<uint8_t> caps;
    for (size_t idx : weaponIndicesByClass(WeaponClass::Pistol)) {
        caps.insert(kRoster24[idx].capacity);
    }
    const std::set<uint8_t> expected_caps{4, 5, 6, 8, 10, 12};
    assert(caps == expected_caps);
    std::cout << "[PASS] Roster 24 & Quest 3 kAllowStickLocomotion == false\n";
}

void testMomentumWeightStepAndOscillationRejection() {
    const float dt = 1.f / 90.f;

    // 1. Heavy vs Light sword momentum comparison
    PhysicsMomentumDuelSim sim_light, sim_heavy;
    assert(sim_light.reset(makeRoom(), dungeon::Playspace{3.2f, 3.2f}));
    assert(sim_heavy.reset(makeRoom(), dungeon::Playspace{3.2f, 3.2f}));
    sim_light.equipWeapon(hands::Side::Right, 5); // vestry_shard: 0.65 kg
    sim_heavy.equipWeapon(hands::Side::Right, 1); // last_processional: 1.25 kg

    // Initialize poses
    sim_light.step(dt, identityHead(), makeHand({-0.25f, 1.25f, -0.35f}, {0,0,0,1}, 0.f, 0.f),
                   makeHand({-0.25f, 1.30f, -0.45f}));
    sim_heavy.step(dt, identityHead(), makeHand({-0.25f, 1.25f, -0.35f}, {0,0,0,1}, 0.f, 0.f),
                   makeHand({-0.25f, 1.30f, -0.45f}));

    const float hp0_light = sim_light.duelists[0].hp;
    const float hp0_heavy = sim_heavy.duelists[0].hp;
    performDeliberateCut(sim_light, {0, 1.66f, 0}, {0, 0, 0},
                         {-0.25f, 1.30f, -0.45f}, {0.35f, 1.25f, -0.45f}, {-0.25f, 1.25f, -0.35f});
    performDeliberateCut(sim_heavy, {0, 1.66f, 0}, {0, 0, 0},
                         {-0.25f, 1.30f, -0.45f}, {0.35f, 1.25f, -0.45f}, {-0.25f, 1.25f, -0.35f});

    assert(sim_light.total_melee_hits == 1);
    assert(sim_heavy.total_melee_hits == 1);
    const float dmg_light = hp0_light - sim_light.duelists[0].hp;
    const float dmg_heavy = hp0_heavy - sim_heavy.duelists[0].hp;
    assert(sim_heavy.last_momentum.effective_momentum > sim_light.last_momentum.effective_momentum);
    assert(dmg_heavy > dmg_light);

    // 2. +STEP MOMENTUM: physical forward step inside clearWalkingRoom boosts momentum & damage
    PhysicsMomentumDuelSim sim_step;
    assert(sim_step.reset(makeRoom(), dungeon::Playspace{3.2f, 3.2f}));
    sim_step.equipWeapon(hands::Side::Right, 1); // last_processional
    sim_step.step(dt, identityHead({0, 1.66f, 0.30f}),
                  makeHand({-0.25f, 1.25f, -0.05f}, {0,0,0,1}, 0.f, 0.f),
                  makeHand({-0.25f, 1.30f, -0.15f}));
    const float hp0_step = sim_step.duelists[0].hp;
    // Step forward at ~0.9 m/s (-0.01 m/frame @ 90 Hz) while cutting
    performDeliberateCut(sim_step, {0, 1.66f, 0.30f}, {0, 0, -0.010f},
                         {-0.25f, 1.30f, -0.15f}, {0.35f, 1.25f, -0.28f}, {-0.25f, 1.25f, -0.05f});
    const float dmg_step = hp0_step - sim_step.duelists[0].hp;
    assert(sim_step.step_momentum_hits >= 1);
    assert(sim_step.last_momentum.step_momentum_active);
    assert(sim_step.q3.haptics.hasTag("step_impact"));
    assert(dmg_step > dmg_heavy);

    // 3. Oscillation / wiggle rejection (rapid alternating short strokes)
    PhysicsMomentumDuelSim sim_osc;
    assert(sim_osc.reset(makeRoom(), dungeon::Playspace{3.2f, 3.2f}));
    sim_osc.equipWeapon(hands::Side::Right, 3); // sainted_sabre
    for (int i = 0; i < 24; ++i) {
        const float x = (i % 4 < 2) ? 0.04f : -0.04f;
        sim_osc.step(dt, identityHead(),
                     makeHand({-0.25f, 1.25f, -0.35f}, {0,0,0,1}, 0.f, 0.f),
                     makeHand({x, 1.30f, -0.45f}));
    }
    assert(sim_osc.total_melee_hits == 0);

    // 4. Deliberate axial thrust + pullback gate
    sim_osc.q3.haptics.clear();
    for (int i = 0; i < 10; ++i) {
        sim_osc.step(dt, identityHead(),
                     makeHand({-0.25f, 1.25f, -0.35f}, {0,0,0,1}, 0.f, 0.f),
                     makeHand({0.10f, 1.30f, -0.30f - 0.015f * static_cast<float>(i)}));
    }
    assert(sim_osc.total_melee_hits == 1);
    std::cout << "[PASS] 6DoF Momentum, Mass Scaling, +STEP MOMENTUM & Oscillation/Thrust Gates\n";
}

void testBladeBindAndWindAroundRiposte() {
    const float dt = 1.f / 90.f;

    // A. Wrist-rotation wind-around riposte
    {
        PhysicsMomentumDuelSim sim;
        assert(sim.reset(makeRoom(), dungeon::Playspace{3.2f, 3.2f}));
        sim.equipWeapon(hands::Side::Right, 3); // sainted_sabre
        sim.startDuelistAttack(DuelistSlot::Vanguard, BladePlane::Vertical, 0.90f, 20.f);

        // First test misalignment (> 35 deg): horizontal blade against vertical plane -> no bind
        const iron::Quaternion horiz_q = hands::axisAngle({0, 1, 0}, iron::pi * 0.5f); // forward = -X
        sim.step(dt, identityHead(), makeHand({-0.25f, 1.25f, -0.35f}, {0,0,0,1}, 0, 0),
                 makeHand({0.10f, 1.35f, -0.45f}, horiz_q));
        assert(!sim.bind.in_bind);

        // Now align blade within <= 35 deg of Vertical (+Y): pitch up +80 deg around +X
        const iron::Quaternion vert_q = hands::axisAngle({1, 0, 0}, 80.f * iron::pi / 180.f);
        sim.step(dt, identityHead(), makeHand({-0.25f, 1.25f, -0.35f}, {0,0,0,1}, 0, 0),
                 makeHand({0.10f, 1.35f, -0.45f}, vert_q));
        assert(sim.bind.in_bind);
        assert(sim.bind.bind_angle_deg <= 35.f);
        assert(sim.bind_entries == 1);
        assert(sim.q3.haptics.hasTag("bind_grind"));

        // Rotate wrist >= 32 deg to wind around the bind
        const iron::Quaternion wind_q = iron::compose(hands::axisAngle({0, 0, 1}, 45.f * iron::pi / 180.f), vert_q);
        sim.step(dt, identityHead(), makeHand({-0.25f, 1.25f, -0.35f}, {0,0,0,1}, 0, 0),
                 makeHand({0.12f, 1.35f, -0.45f}, wind_q));
        assert(!sim.bind.in_bind);
        assert(sim.bind.bind_riposte_ready);
        assert(sim.bind.disengaged_by_twist);
        assert(sim.bind_disengages == 1);

        // Execute deliberate follow-up cut -> unblockable 1.85x Bind Riposte + parry_clang + 55 ms hitstop
        sim.q3.haptics.clear();
        const float hp_before = sim.duelists[0].hp;
        const float guard_before = sim.duelists[0].guard;
        assert(guard_before > 0.f);
        performDeliberateCut(sim, {0, 1.66f, 0}, {0, 0, 0},
                             {0.12f, 1.35f, -0.45f}, {-0.38f, 1.20f, -0.45f}, {-0.25f, 1.25f, -0.35f});
        assert(sim.bind_riposte_hits == 1);
        assert(sim.q3.haptics.hasTag("parry_clang"));
        // Damage must bypass enemy guard and include 1.85x multiplier (> base_damage * 1.1)
        const float dealt = hp_before - sim.duelists[0].hp;
        assert(dealt > kRoster24[3].base_damage * 1.2f);
    }

    // B. Lateral physical step (>= 16 cm) wind-around riposte + exact 55 ms hitstop check
    {
        PhysicsMomentumDuelSim sim;
        assert(sim.reset(makeRoom(), dungeon::Playspace{3.2f, 3.2f}));
        sim.equipWeapon(hands::Side::Right, 0); // hourhand_rapier
        sim.startDuelistAttack(DuelistSlot::Vanguard, BladePlane::ThrustCenter, 0.90f, 18.f);

        // Align blade along -Z (0 deg from ThrustCenter) -> enters bind
        sim.step(dt, identityHead({0, 1.66f, 0}),
                 makeHand({-0.25f, 1.25f, -0.35f}, {0,0,0,1}, 0, 0),
                 makeHand({0.10f, 1.35f, -0.45f}));
        assert(sim.bind.in_bind);

        // Step physically 20 cm right inside clearWalkingRoom (>= 16 cm) -> disengages bind
        sim.step(dt, identityHead({0.20f, 1.66f, 0}),
                 makeHand({-0.05f, 1.25f, -0.35f}, {0,0,0,1}, 0, 0),
                 makeHand({0.30f, 1.35f, -0.45f}));
        assert(!sim.bind.in_bind);
        assert(sim.bind.bind_riposte_ready);
        assert(sim.bind.disengaged_by_step);

        // Axial thrust riposte -> check exact 55 ms hitstop immediately on impact frame
        sim.q3.haptics.clear();
        bool saw_hitstop = false;
        for (int i = 0; i < 10; ++i) {
            sim.step(dt, identityHead({0.20f, 1.66f, 0}),
                     makeHand({-0.05f, 1.25f, -0.35f}, {0,0,0,1}, 0, 0),
                     makeHand({0.30f, 1.35f, -0.30f - 0.018f * static_cast<float>(i)}));
            if (sim.bind_riposte_hits == 1 && !saw_hitstop) {
                assert(std::abs(sim.hitstop_s - 0.055f) < 1e-4f);
                saw_hitstop = true;
            }
        }
        assert(saw_hitstop);
        assert(sim.q3.haptics.hasTag("parry_clang"));
    }

    std::cout << "[PASS] Blade-on-Blade Bind (<= 35 deg) & Wind-Around Riposte (1.85x, 55 ms hitstop)\n";
}

void testPolearmLeverageAndThreeModes() {
    const float dt = 1.f / 90.f;

    // Pure leverage trade-off check across all 6 polearms
    for (size_t idx : weaponIndicesByClass(WeaponClass::Polearm)) {
        const auto& spec = kRoster24[idx];
        const float close_lev = PhysicsMomentumDuelSim::polearmLeverageMomentum(0.22f);
        const float wide_lev  = PhysicsMomentumDuelSim::polearmLeverageMomentum(0.82f);
        const float close_reach = PhysicsMomentumDuelSim::polearmEffectiveReach(spec, 0.22f);
        const float wide_reach  = PhysicsMomentumDuelSim::polearmEffectiveReach(spec, 0.82f);
        assert(wide_lev > close_lev);
        assert(close_reach > wide_reach);
    }

    // 1. Unbraced 1H polearm swing strictly rejected
    {
        PhysicsMomentumDuelSim sim;
        assert(sim.reset(makeRoom(), dungeon::Playspace{3.2f, 3.2f}));
        sim.equipWeapon(hands::Side::Right, 10); // sunken_abbot
        sim.step(dt, identityHead(), makeHand({-0.25f, 1.25f, -0.35f}, {0,0,0,1}, 0, 0.f),
                 makeHand({-0.25f, 1.30f, -0.45f}, {0,0,0,1}, 0, 1.f));
        performDeliberateCut(sim, {0, 1.66f, 0}, {0, 0, 0},
                             {-0.25f, 1.30f, -0.45f}, {0.35f, 1.25f, -0.45f},
                             {-0.25f, 1.25f, -0.35f}, false, 1.f);
        assert(sim.rejected_unbraced_polearm >= 1);
        assert(sim.polearm_mode1_hits == 0);
    }

    // 2. Mode 1 Braced Leverage Comparison (wide brace > close brace damage)
    auto runMode1WithBrace = [&](float brace_dist) -> float {
        PhysicsMomentumDuelSim sim;
        assert(sim.reset(makeRoom(), dungeon::Playspace{3.2f, 3.2f}));
        sim.equipWeapon(hands::Side::Right, 10); // sunken_abbot
        const iron::Vec3 offset{0.f, 0.f, -brace_dist};
        sim.step(dt, identityHead(),
                 makeHand(iron::Vec3{-0.25f, 1.30f, -0.25f} + offset, {0,0,0,1}, 0, 1.f),
                 makeHand(iron::Vec3{-0.25f, 1.30f, -0.25f}, {0,0,0,1}, 0, 1.f));
        const float hp0 = sim.duelists[0].hp;
        for (int i = 0; i < 14; ++i) {
            const float x = -0.25f + 0.60f * (static_cast<float>(i) / 13.f);
            const iron::Vec3 rp{x, 1.30f, -0.25f};
            const iron::Vec3 lp = rp + offset;
            sim.step(dt, identityHead(),
                     makeHand(lp, {0,0,0,1}, 0, 1.f),
                     makeHand(rp, {0,0,0,1}, 0, 1.f));
        }
        assert(sim.polearm_mode1_hits == 1);
        return hp0 - sim.duelists[0].hp;
    };
    const float dmg_close_brace = runMode1WithBrace(0.22f);
    const float dmg_wide_brace  = runMode1WithBrace(0.80f);
    assert(dmg_wide_brace > dmg_close_brace);

    // 3. Mode 2 Overhead horizontal PolearmSpin revolution: 0.0 HP + Guard/Balance Shatter
    {
        PhysicsMomentumDuelSim sim;
        assert(sim.reset(makeRoom(), dungeon::Playspace{3.2f, 3.2f}));
        sim.equipWeapon(hands::Side::Right, 9); // requiem_crook
        const float hp0 = sim.duelists[0].hp;
        const float guard0 = sim.duelists[0].guard;
        const float bal0 = sim.duelists[0].balance;
        // Spin horizontal shaft overhead (relative.y > -0.10, i.e., y = 1.75 m) through 320 deg
        for (int i = 0; i < 55; ++i) {
            const float ang = static_cast<float>(i) * 0.11f; // ~6.0 rad total
            const iron::Vec3 center{0.f, 1.78f, -0.35f};
            const iron::Vec3 half{0.25f * std::cos(ang), 0.f, 0.25f * std::sin(ang)};
            sim.step(dt, identityHead(),
                     makeHand(center + half, {0,0,0,1}, 0, 1.f),
                     makeHand(center - half, {0,0,0,1}, 0, 1.f));
        }
        assert(sim.polearm_mode2_sweeps >= 1);
        assert(sim.polearm_mode2_hp_dealt == 0.f);
        assert(sim.duelists[0].hp == hp0); // STRICT 0.0 HP
        assert(sim.duelists[0].guard < guard0);
        assert(sim.duelists[0].balance < bal0);
    }

    // 4. Mode 3 Front Pinwheel Projectile-Only Shield (0 HP / 0 Guard to enemies)
    {
        PhysicsMomentumDuelSim sim;
        assert(sim.reset(makeRoom(), dungeon::Playspace{3.2f, 3.2f}));
        sim.equipWeapon(hands::Side::Right, 8); // mourning_oar (TwinBladeSpin)
        const float hp0 = sim.duelists[0].hp;
        const float guard0 = sim.duelists[0].guard;
        // Wind vertical front pinwheel in XY plane at z = -0.50 m, y = 1.45 m
        for (int i = 0; i < 35; ++i) {
            const float ang = static_cast<float>(i) * 0.12f; // > 1.95 rad
            const iron::Vec3 center{0.f, 1.45f, -0.50f};
            const iron::Vec3 half{0.22f * std::cos(ang), 0.22f * std::sin(ang), 0.f};
            sim.step(dt, identityHead(),
                     makeHand(center + half, {0,0,0,1}, 0, 1.f),
                     makeHand(center - half, {0,0,0,1}, 0, 1.f));
        }
        assert(sim.polearm_spin.shield);
        sim.spawnProjectile(DuelistSlot::Vanguard, {0.f, 1.45f, -0.50f}, 8.f, Ammo::Cinder, false);
        for (int i = 35; i < 70; ++i) {
            const float ang = static_cast<float>(i) * 0.12f;
            const iron::Vec3 center{0.f, 1.45f, -0.50f};
            const iron::Vec3 half{0.22f * std::cos(ang), 0.22f * std::sin(ang), 0.f};
            sim.step(dt, identityHead(),
                     makeHand(center + half, {0,0,0,1}, 0, 1.f),
                     makeHand(center - half, {0,0,0,1}, 0, 1.f));
        }
        assert(sim.polearm_mode3_deflects >= 1);
        assert(sim.duelists[0].hp == hp0);
        assert(sim.duelists[0].guard == guard0);
    }

    std::cout << "[PASS] 2H Polearm Leverage Trade-Off & Strict 3 Modes (Mode 1/2/3)\n";
}

void testAllSixPistolsAndBoltCatchFreeRiposte() {
    const float dt = 1.f / 90.f;
    for (size_t idx : weaponIndicesByClass(WeaponClass::Pistol)) {
        PhysicsMomentumDuelSim sim;
        assert(sim.reset(makeRoom(), dungeon::Playspace{3.2f, 3.2f}));
        sim.equipWeapon(hands::Side::Left, static_cast<int>(idx));
        const int cap = static_cast<int>(kRoster24[idx].capacity);
        assert(sim.pistols[0].capacity == cap);
        assert(sim.pistols[0].loadedCount() == cap);

        // Idle frame
        sim.step(dt, identityHead(), makeHand({-0.25f, 1.30f, -0.45f}, {0,0,0,1}, 0.f, 1.f),
                 makeHand({0.25f, 1.30f, -0.45f}, {0,0,0,1}, 0.f, 1.f));

        // Fire 1 round
        sim.step(dt, identityHead(), makeHand({-0.25f, 1.30f, -0.45f}, {0,0,0,1}, 0.9f, 1.f),
                 makeHand({0.25f, 1.30f, -0.45f}, {0,0,0,1}, 0.f, 1.f));
        assert(sim.pistols[0].loadedCount() == cap - 1);

        // Release trigger + press Y (btn_secondary) to open round-preserving cylinder
        sim.step(dt, identityHead(), makeHand({-0.25f, 1.30f, -0.45f}, {0,0,0,1}, 0.f, 1.f, false, true),
                 makeHand({0.25f, 1.30f, -0.45f}, {0,0,0,1}, 0.f, 1.f));
        assert(sim.pistols[0].cylinder_open);
        assert(sim.pistols[0].loadedCount() == cap - 1); // Rounds preserved!

        // Attempt to fire while open -> rejected
        sim.step(dt, identityHead(), makeHand({-0.25f, 1.30f, -0.45f}, {0,0,0,1}, 0.9f, 1.f, false, false),
                 makeHand({0.25f, 1.30f, -0.45f}, {0,0,0,1}, 0.f, 1.f));
        assert(sim.rejected_open_cylinder == 1);

        // Cycle all 5 Ammo types via X (btn_primary) and load 1 round
        for (int c = 0; c < 4; ++c) {
            sim.step(dt, identityHead(), makeHand({-0.25f, 1.30f, -0.45f}, {0,0,0,1}, 0.f, 1.f, true, false),
                     makeHand({0.25f, 1.30f, -0.45f}, {0,0,0,1}, 0.f, 1.f));
            sim.step(dt, identityHead(), makeHand({-0.25f, 1.30f, -0.45f}, {0,0,0,1}, 0.f, 1.f, false, false),
                     makeHand({0.25f, 1.30f, -0.45f}, {0,0,0,1}, 0.f, 1.f));
        }
        assert(sim.selected_ammo == Ammo::Aether);
        assert(sim.loadPistolRound(hands::Side::Left));
        assert(sim.pistols[0].loadedCount() == cap);

        // Close cylinder with Y -> rounds still preserved
        sim.step(dt, identityHead(), makeHand({-0.25f, 1.30f, -0.45f}, {0,0,0,1}, 0.f, 1.f, false, true),
                 makeHand({0.25f, 1.30f, -0.45f}, {0,0,0,1}, 0.f, 1.f));
        assert(!sim.pistols[0].cylinder_open);
        assert(sim.pistols[0].loadedCount() == cap);

        // Bolt-Catch -> 0-cost Free Riposte
        sim.spawnProjectile(DuelistSlot::Vanguard, {-0.25f, 1.30f, -0.45f}, 10.f, Ammo::Aether, true);
        for (int i = 0; i < 30 && !sim.pistols[0].free_riposte_ready; ++i) {
            sim.step(dt, identityHead(), makeHand({-0.25f, 1.30f, -0.45f}, {0,0,0,1}, 0.f, 1.f),
                     makeHand({0.25f, 1.30f, -0.45f}, {0,0,0,1}, 0.f, 1.f));
        }
        assert(sim.pistols[0].free_riposte_ready);
        assert(sim.pistol_bolt_catches == 1);

        const int before_free = sim.pistols[0].loadedCount();
        sim.step(dt, identityHead(), makeHand({-0.25f, 1.30f, -0.45f}, {0,0,0,1}, 0.9f, 1.f),
                 makeHand({0.25f, 1.30f, -0.45f}, {0,0,0,1}, 0.f, 1.f));
        assert(sim.pistol_free_ripostes == 1);
        assert(sim.pistols[0].loadedCount() == before_free); // 0 cylinder rounds consumed!
    }
    std::cout << "[PASS] All 6 Pistols (4/5/6/8/10/12 Round-Preserving Cylinders, A/X Ammo, 0-Cost Free Riposte)\n";
}

void testAllSixLeverRiflesForegripLeverAndReleaseGate() {
    const float dt = 1.f / 90.f;
    for (size_t idx : weaponIndicesByClass(WeaponClass::Rifle)) {
        PhysicsMomentumDuelSim sim;
        assert(sim.reset(makeRoom(), dungeon::Playspace{3.2f, 3.2f}));
        sim.equipWeapon(hands::Side::Right, static_cast<int>(idx));

        // 1. Unbraced trigger pull strictly rejected
        sim.step(dt, identityHead(),
                 makeHand({-0.25f, 1.25f, -0.30f}, {0,0,0,1}, 0.f, 0.f),
                 makeHand({ 0.15f, 1.35f, -0.35f}, {0,0,0,1}, 0.f, 1.f));
        sim.step(dt, identityHead(),
                 makeHand({-0.25f, 1.25f, -0.30f}, {0,0,0,1}, 0.f, 0.f),
                 makeHand({ 0.15f, 1.35f, -0.35f}, {0,0,0,1}, 0.9f, 1.f));
        assert(sim.rejected_unbraced_rifle == 1);
        assert(sim.rifle_shots_fired == 0);

        // 2. Foregrip-braced shot #1
        const iron::Vec3 foregrip{0.15f, 1.35f, -0.75f}; // 0.40 m ahead of primary
        const iron::Vec3 stock_grip{0.15f, 1.35f, -0.35f};
        sim.step(dt, identityHead(),
                 makeHand(foregrip, {0,0,0,1}, 0.f, 1.f),
                 makeHand(stock_grip, {0,0,0,1}, 0.f, 1.f));
        assert(sim.q3.twoHandedBraced());
        sim.step(dt, identityHead(),
                 makeHand(foregrip, {0,0,0,1}, 0.f, 1.f),
                 makeHand(stock_grip, {0,0,0,1}, 0.9f, 1.f));
        assert(sim.rifle_shots_fired == 1);
        assert(!sim.rifles[1].chambered.has_value());

        // 3. Hold Trigger and perform physical down-and-back lever stroke (RifleLeverGesture)
        sim.q3.haptics.clear();
        for (int i = 0; i < 20 && !sim.rifles[1].chambered.has_value(); ++i) {
            const float phase = (i < 10) ? (static_cast<float>(i) / 9.f)
                                         : (1.f - static_cast<float>(i - 10) / 9.f);
            const iron::Vec3 hand_p = stock_grip + iron::Vec3{0.f, -0.11f * phase, 0.04f * phase};
            sim.step(dt, identityHead(),
                     makeHand(foregrip, {0,0,0,1}, 0.f, 1.f),
                     makeHand(hand_p, {0,0,0,1}, 0.9f, 1.f));
        }
        assert(sim.rifles[1].chambered.has_value());
        assert(sim.rifle_lever_cycles == 1);
        assert(sim.rifles[1].release_gate_locked);
        assert(sim.q3.haptics.hasTag("lever_snap"));

        // 4. Strict Release Gate: staying held does NOT fire; must release Trigger then pull fresh
        sim.step(dt, identityHead(),
                 makeHand(foregrip, {0,0,0,1}, 0.f, 1.f),
                 makeHand(stock_grip, {0,0,0,1}, 0.9f, 1.f));
        assert(sim.rifle_shots_fired == 1);

        // Release Trigger -> clears release gate
        sim.step(dt, identityHead(),
                 makeHand(foregrip, {0,0,0,1}, 0.f, 1.f),
                 makeHand(stock_grip, {0,0,0,1}, 0.f, 1.f));
        assert(!sim.rifles[1].release_gate_locked);

        // Pull fresh Trigger -> fires shot #2
        sim.step(dt, identityHead(),
                 makeHand(foregrip, {0,0,0,1}, 0.f, 1.f),
                 makeHand(stock_grip, {0,0,0,1}, 0.9f, 1.f));
        assert(sim.rifle_shots_fired == 2);
    }
    std::cout << "[PASS] All 6 Lever Rifles (Foregrip Brace, Trigger-Held Lever Gesture & Release Gate)\n";
}

void testHolsterCrouchAndFrameChangeInvariance() {
    const float dt = 1.f / 90.f;
    PhysicsMomentumDuelSim sim;
    assert(sim.reset(makeRoom(), dungeon::Playspace{3.2f, 3.2f}));

    // 1. Quest 3 Chest/Hip holster swap via B/Y
    sim.equipWeapon(hands::Side::Right, 1); // Sword (so B swaps holster instead of pistol latch)
    const iron::Vec3 chest_r = sim.q3.holsterWorldPos(Q3HolsterSlot::ChestRight);
    sim.step(dt, identityHead(), makeHand({-0.25f, 1.30f, -0.45f}),
             makeHand(chest_r, {0,0,0,1}, 0.f, 1.f, false, false));
    sim.step(dt, identityHead(), makeHand({-0.25f, 1.30f, -0.45f}),
             makeHand(chest_r, {0,0,0,1}, 0.f, 1.f, false, true));
    assert(sim.holster_swaps == 1);
    assert(sim.q3.haptics.hasTag("holster_swap"));

    // 2. Physical crouch evades high sweep
    sim.startDuelistAttack(DuelistSlot::Vanguard, BladePlane::Horizontal, 0.25f, 25.f, true);
    const float hp0 = sim.player_hp;
    for (int i = 0; i < 30; ++i) {
        sim.step(dt, identityHead({0.f, 1.02f, 0.f}),
                 makeHand({-0.25f, 0.85f, -0.40f}, {0,0,0,1}, 0, 0),
                 makeHand({ 0.25f, 0.85f, -0.40f}, {0,0,0,1}, 0, 0));
    }
    assert(sim.locomotion.crouched);
    assert(sim.player_hp == hp0);

    // 3. Stage frameChange() invariance: moving & rotating STAGE origin induces zero false motion
    PhysicsMomentumDuelSim sim_fc;
    assert(sim_fc.reset(makeRoom(), dungeon::Playspace{3.2f, 3.2f}));
    sim_fc.equipWeapon(hands::Side::Right, 6); // bone_ladder polearm

    const hands::Pose l_local{{-0.15f, 1.35f, -0.65f}, {0, 0, 0, 1}};
    const hands::Pose r_local{{ 0.15f, 1.35f, -0.35f}, {0, 0, 0, 1}};
    sim_fc.step(dt, identityHead(),
                makeHand(l_local.p, l_local.q, 0.f, 1.f),
                makeHand(r_local.p, r_local.q, 0.f, 1.f));

    for (int i = 1; i <= 15; ++i) {
        const hands::Pose next_stage{
            {0.20f * static_cast<float>(i), 0.f, -0.18f * static_cast<float>(i)},
            iron::angles(0.06f * static_cast<float>(i))
        };
        const hands::Pose lw = composePose(next_stage, l_local);
        const hands::Pose rw = composePose(next_stage, r_local);
        sim_fc.stepWithStagePose(dt, next_stage, identityHead(),
                                 makeHand(lw.p, lw.q, 0.f, 1.f),
                                 makeHand(rw.p, rw.q, 0.f, 1.f));
        assert(sim_fc.q3.right().speed_mps < 1e-3f);
        assert(sim_fc.q3.left().speed_mps < 1e-3f);
        assert(iron::length(sim_fc.locomotion.head_xz_vel) < 1e-4f);
        assert(!sim_fc.q3.right().cut_qualified);
        assert(!sim_fc.q3.right().thrust_qualified);
        assert(!sim_fc.polearm_spin.winding);
        assert(!sim_fc.polearm_spin.shield);
    }
    assert(sim_fc.total_melee_hits == 0);
    assert(sim_fc.polearm_mode2_sweeps == 0);
    std::cout << "[PASS] Chest-Hip Holster Swap, Physical Crouch & STAGE frameChange() Invariance\n";
}

void testFull24WeaponSweep() {
    PhysicsMomentumDuelSim sim;
    assert(sim.reset(makeRoom(), dungeon::Playspace{3.2f, 3.2f}));
    for (size_t i = 0; i < kRosterCount; ++i) {
        sim.equipWeapon(hands::Side::Right, static_cast<int>(i));
        const auto* spec = sim.equippedSpec(hands::Side::Right);
        assert(spec != nullptr && spec->index == i);
    }
    std::cout << "[PASS] Full 24/24 kRoster24 Equip & Contract Sweep\n";
}

} // namespace

int main() {
    testRosterAndQuest3Contracts();
    testMomentumWeightStepAndOscillationRejection();
    testBladeBindAndWindAroundRiposte();
    testPolearmLeverageAndThreeModes();
    testAllSixPistolsAndBoltCatchFreeRiposte();
    testAllSixLeverRiflesForegripLeverAndReleaseGate();
    testHolsterCrouchAndFrameChangeInvariance();
    testFull24WeaponSweep();
    std::cout << "ALL ITERATION 10 TESTS PASSED (24/24 weapons, 6DoF momentum, blade-bind, 2H leverage, Quest 3)\n";
    return 0;
}
