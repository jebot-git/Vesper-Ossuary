// Verification harness for Iteration 02 — Ossuary Deflection & Posture Duel.
#include "sim.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>

using namespace vesper;
using namespace vesper::vr;
using namespace vesper::vr::combat_iter;
using namespace vesper::vr::posture_duel;

namespace {

void require(bool cond, const char* msg, int line) {
    if (!cond) {
        std::cerr << "FAIL [line " << line << "]: " << msg << "\n";
        std::exit(1);
    }
}
#define CHECK(cond) require((cond), #cond, __LINE__)

PhysicalRoom makeOssuaryRoom() {
    PhysicalRoom room{};
    room.floor = {
        {-1.8f, 0.f, -1.8f},
        { 1.8f, 0.f, -1.8f},
        { 1.8f, 0.f,  1.8f},
        {-1.8f, 0.f,  1.8f},
    };
    return room;
}

hands::Pose makePose(iron::Vec3 p, iron::Quaternion q = {0.f, 0.f, 0.f, 1.f}) {
    return {p, iron::normalized(q)};
}

// Quaternion pointing local -Z (forwardAxis) along world +Y (vertical blade rail)
iron::Quaternion verticalBladeQ() {
    // Rotating {0,0,-1} by +90 deg around +X gives {0,1,0}.
    return hands::axisAngle({1.f, 0.f, 0.f}, iron::pi * 0.5f);
}

// Quaternion pointing local -Z (forwardAxis) along world +X (horizontal blade rail)
iron::Quaternion horizontalBladeQ() {
    // Rotating {0,0,-1} by -90 deg around +Y gives {1,0,0}.
    return hands::axisAngle({0.f, 1.f, 0.f}, -iron::pi * 0.5f);
}

// Quaternion tilted by deg_from_vertical away from {0,1,0} toward {1,0,0}
iron::Quaternion tiltedVerticalBladeQ(float deg) {
    const float rad = deg * (iron::pi / 180.f);
    return iron::normalized(iron::compose(hands::axisAngle({0.f, 0.f, -1.f}, rad), verticalBladeQ()));
}

void initDefaultSim(PostureDuelSim& sim) {
    sim = PostureDuelSim{};
    sim.configurePlayspace(makeOssuaryRoom(), dungeon::Playspace{3.2f, 3.2f}, {0.f, 1.66f, 0.f});
    sim.enemy.position = {0.f, 0.f, -1.45f};
    sim.enemy.hp = 240.f;
    sim.enemy.max_hp = 240.f;
    sim.enemy.posture = 0.f;
    sim.enemy.max_posture = 100.f;
    sim.enemy.deathblow_stocks = 1;
}

void runScenario1_DeflectionVsBlock(DuelMetrics& total) {
    PostureDuelSim sim;
    initDefaultSim(sim);
    sim.equipPrimary(2); // pallid_moon (parry_window_s = 0.110 s)

    const hands::Pose head = makePose({0.f, 1.66f, 0.f});
    const hands::Pose left = makePose({-0.28f, 1.22f, -0.30f});
    const hands::Pose low_right = makePose({0.25f, 1.05f, -0.35f}, horizontalBladeQ());
    const hands::Pose deflect_right = makePose({0.22f, 1.30f, -0.42f}, tiltedVerticalBladeQ(20.f)); // 20 deg <= 35 deg

    // Prime tracking
    sim.step(0.016f, head, left, 0.f, 1.f, low_right, 0.f, 1.f);

    // 1A. Perfect Deflection: raise blade 75 ms before impact at 20 deg alignment
    // Even with player posture at 98/100, Perfect Deflection must NEVER break player posture.
    sim.player.posture = 98.f;
    const float hp_before = sim.player.hp;
    sim.startEnemyAttack(AttackKind::HorizontalSlash, 0.40f, 30.f, 40.f);

    bool got_perfect = false;
    for (int i = 0; i < 40; ++i) {
        const float tti = sim.enemy.attack.timeToImpact();
        const hands::Pose r = (tti <= 0.080f) ? deflect_right : low_right;
        sim.step(0.015f, head, left, 0.f, 1.f, r, 0.f, 1.f);
        if (sim.last_defense == DefenseOutcome::PerfectDeflection) {
            got_perfect = true;
            break;
        }
    }
    CHECK(got_perfect);
    CHECK(sim.player.hp == hp_before); // 0 HP chip
    CHECK(sim.player.stagger_s == 0.f); // Never posture-breaks player
    CHECK(sim.enemy.posture > 30.f);
    CHECK(std::abs(sim.hitstop_remaining_s - kDeflectHitstopS) < 1e-4f);

    // Clear hitstop
    for (int i = 0; i < 6; ++i) sim.step(0.015f, head, left, 0.f, 1.f, low_right, 0.f, 1.f);
    CHECK(sim.hitstop_remaining_s == 0.f);

    // 1B. Imperfect Block (holding guard 250 ms early) -> builds player posture -> Player Posture Break
    sim.player.posture = 70.f;
    sim.startEnemyAttack(AttackKind::HorizontalSlash, 0.40f, 30.f, 40.f);
    bool got_break = false;
    for (int i = 0; i < 40; ++i) {
        // Hold aligned guard from the very start (> 110 ms early -> Imperfect Block)
        sim.step(0.015f, head, left, 0.f, 1.f, deflect_right, 0.f, 1.f);
        if (sim.last_defense == DefenseOutcome::PlayerPostureBroken) {
            got_break = true;
            break;
        }
    }
    CHECK(got_break);
    CHECK(sim.player.stagger_s > 0.5f);
    CHECK(sim.metrics.player_posture_breaks == 1);

    // 1C. Off-plane angle (50 deg > 35 deg, <= 70 deg) -> Imperfect Block even if timed <= 110 ms
    sim.player.stagger_s = 0.f;
    sim.player.posture = 10.f;
    const hands::Pose off_plane_right = makePose({0.22f, 1.30f, -0.42f}, tiltedVerticalBladeQ(50.f));
    sim.startEnemyAttack(AttackKind::HorizontalSlash, 0.40f, 30.f, 35.f);
    bool got_imperfect = false;
    for (int i = 0; i < 40; ++i) {
        const float tti = sim.enemy.attack.timeToImpact();
        const hands::Pose r = (tti <= 0.060f) ? off_plane_right : low_right;
        sim.step(0.015f, head, left, 0.f, 1.f, r, 0.f, 1.f);
        if (sim.last_defense == DefenseOutcome::ImperfectBlock) {
            got_imperfect = true;
            break;
        }
    }
    CHECK(got_imperfect);
    CHECK(sim.player.posture >= 40.f);

    // 1D. Per-weapon deflection window: vestry_shard (145 ms) deflects at 125 ms; pallid_moon (110 ms) blocks
    sim.equipPrimary(5); // vestry_shard (0.145 s)
    sim.player.posture = 0.f;
    sim.startEnemyAttack(AttackKind::HorizontalSlash, 0.40f, 30.f, 35.f);
    bool dagger_deflect = false;
    for (int i = 0; i < 40; ++i) {
        const float tti = sim.enemy.attack.timeToImpact();
        const hands::Pose r = (tti <= 0.125f) ? deflect_right : low_right;
        sim.step(0.015f, head, left, 0.f, 1.f, r, 0.f, 1.f);
        if (sim.last_defense == DefenseOutcome::PerfectDeflection) {
            dagger_deflect = true;
            break;
        }
    }
    CHECK(dagger_deflect);

    total.perfect_deflections += sim.metrics.perfect_deflections;
    total.imperfect_blocks += sim.metrics.imperfect_blocks;
    total.player_posture_breaks += sim.metrics.player_posture_breaks;
    total.hitstop_triggers += sim.metrics.hitstop_triggers;
    total.weapons_used_mask |= sim.metrics.weapons_used_mask;
}

void runScenario2_PlayspacePerilousAndFrameChange(DuelMetrics& total) {
    PostureDuelSim sim;
    initDefaultSim(sim);
    sim.equipPrimary(0); // hourhand_rapier

    const hands::Pose left = makePose({-0.25f, 1.20f, -0.30f});
    const hands::Pose right = makePose({0.25f, 1.20f, -0.35f});
    sim.step(0.016f, makePose({0.f, 1.66f, 0.f}), left, 0.f, 1.f, right, 0.f, 1.f);
    CHECK(sim.locomotion.has_clear_room);

    // 2A. Perilous Thrust -> Mikiri Forward Lunge (>= 22 cm physical step forward in STAGE)
    sim.startEnemyAttack(AttackKind::PerilousThrust, 0.36f, 40.f, 50.f);
    const float hp_before = sim.player.hp;
    bool got_mikiri = false;
    for (int i = 0; i < 30; ++i) {
        // Step physically forward from z=0 to z=-0.28 m (-Z is forward)
        const float z = -0.28f * std::min(1.f, static_cast<float>(i + 1) / 10.f);
        sim.step(0.016f, makePose({0.f, 1.66f, z}), left, 0.f, 1.f, right, 0.f, 1.f);
        if (sim.last_defense == DefenseOutcome::MikiriCounter) {
            got_mikiri = true;
            break;
        }
    }
    CHECK(got_mikiri);
    CHECK(sim.player.hp == hp_before);
    CHECK(sim.enemy.posture >= 55.f);
    CHECK(std::abs(sim.hitstop_remaining_s - kDeflectHitstopS) < 1e-4f);
    for (int i = 0; i < 6; ++i) sim.step(0.016f, makePose({0.f, 1.66f, 0.f}), left, 0.f, 1.f, right, 0.f, 1.f);

    // 2B. Perilous Sweep -> Physical Crouch (y <= 1.15 m)
    sim.enemy.posture = 0.f;
    sim.startEnemyAttack(AttackKind::PerilousSweep, 0.36f, 35.f, 40.f);
    bool got_crouch = false;
    for (int i = 0; i < 30; ++i) {
        const float y = (i >= 6) ? 1.05f : 1.66f;
        sim.step(0.016f, makePose({0.f, y, 0.f}), left, 0.f, 1.f, right, 0.f, 1.f);
        if (sim.last_defense == DefenseOutcome::CrouchBackstepEvade) {
            got_crouch = true;
            break;
        }
    }
    CHECK(got_crouch);
    CHECK(sim.player.hp == hp_before);
    CHECK(sim.player.counter_bonus_s > 0.f);

    // 2C. Perilous Sweep -> Physical Backstep (z = +0.26 m inside STAGE)
    sim.step(0.016f, makePose({0.f, 1.66f, 0.f}), left, 0.f, 1.f, right, 0.f, 1.f);
    sim.startEnemyAttack(AttackKind::PerilousSweep, 0.36f, 35.f, 40.f);
    bool got_backstep = false;
    for (int i = 0; i < 30; ++i) {
        const float z = (i >= 6) ? 0.26f : 0.f;
        sim.step(0.016f, makePose({0.f, 1.66f, z}), left, 0.f, 1.f, right, 0.f, 1.f);
        if (sim.last_defense == DefenseOutcome::CrouchBackstepEvade) {
            got_backstep = true;
            break;
        }
    }
    CHECK(got_backstep);
    CHECK(sim.player.hp == hp_before);

    // 2D. Perilous Overhead -> Lateral Sidestep (>= 16 cm inside STAGE)
    sim.step(0.016f, makePose({0.f, 1.66f, 0.f}), left, 0.f, 1.f, right, 0.f, 1.f);
    sim.startEnemyAttack(AttackKind::PerilousOverhead, 0.36f, 42.f, 45.f);
    bool got_sidestep = false;
    for (int i = 0; i < 30; ++i) {
        const float x = (i >= 6) ? 0.24f : 0.f;
        sim.step(0.016f, makePose({x, 1.66f, 0.f}), left, 0.f, 1.f, right, 0.f, 1.f);
        if (sim.last_defense == DefenseOutcome::SidestepEvade) {
            got_sidestep = true;
            break;
        }
    }
    CHECK(got_sidestep);
    CHECK(sim.player.hp == hp_before);

    // 2E. frameChange() invariance: translate + rotate STAGE while stage-local hands stay stationary
    sim.step(0.016f, makePose({0.f, 1.66f, 0.f}), left, 0.f, 1.f, right, 0.f, 1.f);
    for (int i = 0; i < 10; ++i) {
        const hands::Pose next_stage = makePose(
            {0.35f * static_cast<float>(i + 1), 0.f, -0.25f * static_cast<float>(i + 1)},
            hands::axisAngle({0.f, 1.f, 0.f}, 0.12f * static_cast<float>(i + 1)));
        const hands::Pose fc = sim.locomotion.setStagePose(next_stage);
        sim.step(0.016f, makePose({0.f, 1.66f, 0.f}), left, 0.f, 1.f, right, 0.f, 1.f, fc);
        CHECK(sim.rig.right().speed_mps < 1e-3f);
        CHECK(!sim.rig.right().cut_qualified);
        CHECK(!sim.rig.right().thrust_qualified);
    }
    CHECK(sim.metrics.frame_change_false_triggers == 0);
    const hands::Pose fc_back = sim.locomotion.returnToStageAnchor();
    sim.step(0.016f, makePose({0.f, 1.66f, 0.f}), left, 0.f, 1.f, right, 0.f, 1.f, fc_back);
    CHECK(sim.locomotion.anchorDriftMeters() < 1e-6f);

    total.mikiri_counters += sim.metrics.mikiri_counters;
    total.crouch_backstep_evades += sim.metrics.crouch_backstep_evades;
    total.sidestep_evades += sim.metrics.sidestep_evades;
    total.hitstop_triggers += sim.metrics.hitstop_triggers;
    total.frame_change_false_triggers += sim.metrics.frame_change_false_triggers;
    total.weapons_used_mask |= sim.metrics.weapons_used_mask;
}

void runScenario3_SixPistolsParryInterruptAndBoltCatch(DuelMetrics& total) {
    const auto pistol_indices = weaponIndicesByClass(WeaponClass::Pistol);
    const std::array<int, 6> expected_caps{6, 10, 4, 5, 8, 12};

    for (size_t k = 0; k < pistol_indices.size(); ++k) {
        const int idx = static_cast<int>(pistol_indices[k]);
        PostureDuelSim sim;
        initDefaultSim(sim);
        sim.equipPrimary(idx, Ammo::Plain);
        CHECK(sim.pistol.capacity == expected_caps[k]);
        CHECK(sim.pistol.loadedCount() == expected_caps[k]);

        // Verify round-preserving cylinder open/close & all 5 vesper::Ammo types
        CHECK(sim.pistol.fireRound().has_value());
        CHECK(sim.pistol.fireRound().has_value());
        const int remaining_before_open = sim.pistol.loadedCount();
        CHECK(remaining_before_open == expected_caps[k] - 2);
        sim.pistol.openCylinder();
        CHECK(sim.pistol.loadedCount() == remaining_before_open); // preserved!
        CHECK(!sim.pistol.fireRound().has_value());               // cannot fire while open
        const Ammo ammo_a = static_cast<Ammo>(k % 5);
        const Ammo ammo_b = static_cast<Ammo>((k + 2) % 5);
        CHECK(sim.pistol.loadRound(ammo_a));
        CHECK(sim.pistol.loadRound(ammo_b));
        CHECK(!sim.pistol.loadRound(Ammo::Plain));                // full
        sim.pistol.closeCylinder();
        CHECK(sim.pistol.loadedCount() == expected_caps[k]);      // preserved after close!

        // Aim pistol straight at enemy weak point and fire Parry-Interrupt during WindUp
        const hands::Pose head = makePose({0.f, 1.66f, 0.f});
        const hands::Pose left = makePose({-0.25f, 1.25f, -0.30f});
        const hands::Pose right = makePose({0.0f, 1.32f, -0.45f}); // aimed -Z at weakPoint {0, 1.32, -1.27}
        sim.step(0.016f, head, left, 0.f, 1.f, right, 0.f, 1.f);

        sim.startEnemyAttack(AttackKind::OverheadCleave, 0.44f, 32.f, 38.f);
        // Advance into the parry-interrupt wind-up window (~0.22 s)
        for (int i = 0; i < 14; ++i) {
            sim.step(0.016f, head, left, 0.f, 1.f, right, 0.f, 1.f);
        }
        CHECK(sim.enemy.attack.inPistolParryWindow());
        // Pull trigger -> Bloodborne Parry-Interrupt!
        sim.step(0.016f, head, left, 0.f, 1.f, right, 1.f, 1.f);
        CHECK(sim.last_event == ActionEvent::PistolParryInterrupt);
        CHECK(sim.enemy.phase == EnemyPhase::PostureBroken);
        CHECK(sim.enemy.posture >= sim.enemy.max_posture);
        CHECK(std::abs(sim.hitstop_remaining_s - kDeflectHitstopS) < 1e-4f);

        // Clear hitstop & test Bolt-Catch -> Free Riposte on first pistol
        if (k == 0) {
            for (int i = 0; i < 6; ++i) sim.step(0.016f, head, left, 0.f, 1.f, right, 0.f, 1.f);
            sim.enemy.phase = EnemyPhase::Idle;
            sim.enemy.posture = 0.f;
            sim.spawnProjectile({0.f, 1.32f, -0.75f}, {0.f, 0.f, 4.0f}, true);
            bool caught = false;
            for (int i = 0; i < 15; ++i) {
                sim.step(0.016f, head, left, 0.f, 1.f, right, 0.f, 1.f);
                if (sim.last_event == ActionEvent::PistolBoltCatch) {
                    caught = true;
                    break;
                }
            }
            CHECK(caught);
            CHECK(sim.pistol.free_riposte_armed);
            sim.step(0.016f, head, left, 0.f, 1.f, right, 1.f, 1.f);
            CHECK(sim.last_event == ActionEvent::PistolFreeRiposte);
            CHECK(sim.enemy.posture > 35.f);
        }

        total.pistol_parry_interrupts += sim.metrics.pistol_parry_interrupts;
        total.bolt_catch_ripostes += sim.metrics.bolt_catch_ripostes;
        total.hitstop_triggers += sim.metrics.hitstop_triggers;
        total.weapons_used_mask |= sim.metrics.weapons_used_mask;
    }

    // Explicitly verify all 5 vesper::Ammo status effects (Cinder burn & Bile vuln)
    {
        PostureDuelSim sim;
        initDefaultSim(sim);
        sim.equipPrimary(12, Ammo::Plain);
        sim.pistol.openCylinder();
        sim.pistol.chambers.fill(std::nullopt);
        CHECK(sim.pistol.loadRound(Ammo::Plain));
        CHECK(sim.pistol.loadRound(Ammo::Heavy));
        CHECK(sim.pistol.loadRound(Ammo::Cinder));
        CHECK(sim.pistol.loadRound(Ammo::Bile));
        CHECK(sim.pistol.loadRound(Ammo::Aether));
        sim.pistol.closeCylinder();
        const hands::Pose head = makePose({0.f, 1.66f, 0.f});
        const hands::Pose left = makePose({-0.25f, 1.25f, -0.30f});
        const hands::Pose right = makePose({0.f, 1.32f, -0.45f});
        for (int shot = 0; shot < 5; ++shot) {
            sim.enemy.posture = 0.f;
            sim.enemy.phase = EnemyPhase::Idle;
            sim.step(0.016f, head, left, 0.f, 1.f, right, 0.f, 1.f);
            sim.step(0.016f, head, left, 0.f, 1.f, right, 1.f, 1.f);
        }
        CHECK(sim.enemy.cinder_burn_s > 0.f);
        CHECK(sim.enemy.bile_vuln_s > 0.f);
    }
}

void runScenario4_SixPolearmsThreeMode(DuelMetrics& total) {
    const auto polearm_indices = weaponIndicesByClass(WeaponClass::Polearm);
    const hands::Pose head = makePose({0.f, 1.66f, 0.f});

    for (size_t k = 0; k < polearm_indices.size(); ++k) {
        const int idx = static_cast<int>(polearm_indices[k]);
        PostureDuelSim sim;
        initDefaultSim(sim);
        sim.equipPrimary(idx);
        sim.enemy.guard_up = true;

        // 4A. Single-handed attempt MUST be rejected (strictly 2-handed)
        const hands::Pose off_idle = makePose({-0.30f, 1.15f, -0.20f});
        const float hp0 = sim.enemy.hp;
        const float post0 = sim.enemy.posture;
        for (int i = 0; i < 12; ++i) {
            const float x = -0.30f + 0.055f * static_cast<float>(i);
            sim.step(0.016f, head, off_idle, 0.f, 0.f, makePose({x, 1.30f, -0.40f}), 0.f, 1.f);
        }
        CHECK(!sim.rig.two_handed_braced);
        CHECK(sim.enemy.hp == hp0);
        CHECK(sim.enemy.posture == post0);

        // 4B. Mode 1: Two-handed Fluid Cut -> deals HP + Posture damage
        sim.step(0.016f, head, makePose({-0.40f, 1.25f, -0.45f}), 0.f, 1.f,
                 makePose({-0.25f, 1.25f, -0.20f}), 0.f, 1.f);
        bool did_fluid_cut = false;
        for (int i = 1; i <= 12; ++i) {
            const float dx = 0.045f * static_cast<float>(i);
            const hands::Pose l = makePose({-0.40f + dx, 1.25f, -0.45f});
            const hands::Pose r = makePose({-0.25f + dx, 1.25f, -0.20f});
            sim.step(0.016f, head, l, 0.f, 1.f, r, 0.f, 1.f);
            if (sim.last_event == ActionEvent::PolearmFluidCut) {
                did_fluid_cut = true;
                break;
            }
        }
        CHECK(did_fluid_cut);
        CHECK(sim.enemy.hp < hp0);
        CHECK(sim.enemy.posture > 0.f);

        // 4C. Mode 2: Around-body / overhead sweep via PolearmSpin -> STRICTLY 0 HP damage, massive Posture/Guard shatter
        sim.enemy.hp = 200.f;
        sim.enemy.posture = 0.f;
        sim.enemy.phase = EnemyPhase::Idle;
        sim.enemy.guard_up = true;
        sim.polearm_spin = {};
        const float hp_before_sweep = sim.enemy.hp;
        bool did_sweep = false;
        // Orbit shaft overhead (relative.y > -0.10f around head.y=1.66 -> y=1.80) through > 4.7 rad
        for (int i = 0; i < 28; ++i) {
            const float a = 0.24f * static_cast<float>(i);
            const iron::Vec3 center{0.f, 1.82f, -0.35f};
            const iron::Vec3 dir{std::cos(a), 0.f, std::sin(a)};
            const hands::Pose r = makePose(center - dir * 0.18f);
            const hands::Pose l = makePose(center + dir * 0.18f);
            sim.step(0.016f, head, l, 0.f, 1.f, r, 0.f, 1.f);
            if (sim.last_event == ActionEvent::PolearmGuardSweep) {
                did_sweep = true;
                break;
            }
        }
        CHECK(did_sweep);
        CHECK(sim.enemy.hp == hp_before_sweep); // STRICTLY 0 HP damage on sweep!
        CHECK(!sim.enemy.guard_up);
        CHECK(sim.enemy.posture > 50.f);

        // 4D. Mode 3: Front PolearmSpin shield -> projectile-only deflection (tested on mourning_oar & all polearms)
        for (int i = 0; i < 6; ++i) {
            sim.step(0.016f, head, makePose({-0.15f, 1.35f, -0.45f}), 0.f, 1.f,
                     makePose({0.15f, 1.35f, -0.45f}), 0.f, 1.f);
        }
        sim.enemy.phase = EnemyPhase::Idle;
        sim.enemy.posture = 0.f;
        sim.polearm_spin = {};
        const float hp_before_spin = sim.enemy.hp;
        bool spin_deflected = false;
        // Spin shaft in X-Y plane in front of chest (forward > 0.18 m, relative.y < 0.12 m)
        for (int i = 0; i < 30; ++i) {
            const float a = 0.25f * static_cast<float>(i);
            const iron::Vec3 center{0.f, 1.35f, -0.45f};
            const iron::Vec3 dir{std::cos(a), std::sin(a), 0.f};
            const hands::Pose r = makePose(center - dir * 0.18f);
            const hands::Pose l = makePose(center + dir * 0.18f);
            if (i == 12) {
                CHECK(sim.polearm_spin.shield);
                sim.spawnProjectile({0.f, 1.35f, -0.80f}, {0.f, 0.f, 6.0f}, true);
            }
            sim.step(0.016f, head, l, 0.f, 1.f, r, 0.f, 1.f);
            if (sim.last_event == ActionEvent::PolearmSpinDeflect) {
                spin_deflected = true;
                break;
            }
        }
        CHECK(spin_deflected);
        CHECK(sim.enemy.hp == hp_before_spin); // Projectile-only deflection deals 0 melee HP damage

        total.polearm_fluid_cuts += sim.metrics.polearm_fluid_cuts;
        total.polearm_guard_sweeps += sim.metrics.polearm_guard_sweeps;
        total.polearm_spin_deflects += sim.metrics.polearm_spin_deflects;
        total.hitstop_triggers += sim.metrics.hitstop_triggers;
        total.weapons_used_mask |= sim.metrics.weapons_used_mask;
    }
}

void runScenario5_SixLeverRiflesPostureBreakers(DuelMetrics& total) {
    const auto rifle_indices = weaponIndicesByClass(WeaponClass::Rifle);
    const hands::Pose head = makePose({0.f, 1.66f, 0.f});
    const hands::Pose support_braced = makePose({0.f, 1.32f, -0.72f});
    const hands::Pose primary_base = makePose({0.f, 1.32f, -0.32f}); // shaft_vector = {0,0,-0.40} aimed at enemy

    for (size_t k = 0; k < rifle_indices.size(); ++k) {
        const int idx = static_cast<int>(rifle_indices[k]);
        PostureDuelSim sim;
        initDefaultSim(sim);
        sim.equipPrimary(idx, Ammo::Heavy);
        sim.enemy.armor = 0.85f;
        sim.enemy.guard_up = true;

        // 5A. Unbraced fire MUST be blocked
        sim.step(0.016f, head, makePose({-0.40f, 1.0f, -0.10f}), 0.f, 0.f, primary_base, 0.f, 1.f);
        sim.step(0.016f, head, makePose({-0.40f, 1.0f, -0.10f}), 0.f, 0.f, primary_base, 1.f, 1.f);
        CHECK(!sim.rig.two_handed_braced);
        CHECK(sim.rifle.chambered.has_value()); // did not fire unbraced!

        // 5B. Braced shot shatters enemy armor & deals massive Posture damage
        sim.step(0.016f, head, support_braced, 0.f, 1.f, primary_base, 0.f, 1.f);
        CHECK(sim.rig.two_handed_braced);
        sim.step(0.016f, head, support_braced, 0.f, 1.f, primary_base, 1.f, 1.f);
        CHECK(sim.last_event == ActionEvent::RifleArmorShatter);
        CHECK(sim.enemy.armor == 0.f);
        CHECK(!sim.enemy.guard_up);
        CHECK(sim.enemy.posture >= 70.f);
        CHECK(!sim.rifle.chambered.has_value());

        // Clear hitstop
        for (int i = 0; i < 6; ++i) sim.step(0.016f, head, support_braced, 0.f, 1.f, primary_base, 0.f, 1.f);

        // 5C. Empty chamber blocks fire until manual RifleLeverGesture cycle + trigger release
        sim.step(0.016f, head, support_braced, 0.f, 1.f, primary_base, 1.f, 1.f);
        CHECK(sim.last_event != ActionEvent::RifleShot);

        // Side-port load a Cinder round
        sim.rifle.magazine.clear();
        CHECK(sim.rifle.loadSidePort(Ammo::Cinder));

        // Perform physical down-and-back lever stroke while holding trigger (>= 8 cm down, then back up)
        bool cycled = false;
        const std::array<float, 10> dy_path{0.f, -0.025f, -0.055f, -0.088f, -0.095f, -0.065f, -0.035f, -0.012f, -0.004f, 0.f};
        for (float dy : dy_path) {
            const hands::Pose p = makePose({0.f, 1.32f + dy, -0.32f});
            sim.step(0.016f, head, support_braced, 0.f, 1.f, p, 1.f, 1.f);
            if (sim.last_event == ActionEvent::RifleLeverCycle) {
                cycled = true;
                break;
            }
        }
        CHECK(cycled);
        CHECK(sim.rifle.chambered.has_value());
        CHECK(*sim.rifle.chambered == Ammo::Cinder);
        CHECK(sim.rifle.must_release_trigger);
        CHECK(!sim.rifle.canFire(sim.rig)); // must release trigger before firing!

        // Release trigger, then pull trigger to fire the newly chambered round
        sim.enemy.phase = EnemyPhase::Idle;
        sim.enemy.posture = 0.f;
        sim.step(0.016f, head, support_braced, 0.f, 1.f, primary_base, 0.f, 1.f);
        CHECK(sim.rifle.canFire(sim.rig));
        sim.step(0.016f, head, support_braced, 0.f, 1.f, primary_base, 1.f, 1.f);
        CHECK(sim.last_event == ActionEvent::RifleShot);
        CHECK(sim.enemy.cinder_burn_s > 0.f);

        total.rifle_lever_cycles += sim.metrics.rifle_lever_cycles;
        total.rifle_armor_shatters += sim.metrics.rifle_armor_shatters;
        total.hitstop_triggers += sim.metrics.hitstop_triggers;
        total.weapons_used_mask |= sim.metrics.weapons_used_mask;
    }
}

void runScenario6_AllSixSwordsAndVisceralDeathblow(DuelMetrics& total) {
    const auto sword_indices = weaponIndicesByClass(WeaponClass::Sword);
    const hands::Pose head = makePose({0.f, 1.66f, 0.f});
    const hands::Pose left = makePose({-0.25f, 1.25f, -0.30f});

    for (size_t k = 0; k < sword_indices.size(); ++k) {
        const int idx = static_cast<int>(sword_indices[k]);
        PostureDuelSim sim;
        initDefaultSim(sim);
        sim.equipPrimary(idx);
        sim.enemy.position = {0.f, 0.f, -1.25f}; // within all sword lengths (0.502..0.718 m + arm buffer)

        // Deliberate 6DoF cut with each of the 6 swords
        sim.step(0.016f, head, left, 0.f, 1.f, makePose({-0.24f, 1.32f, -0.40f}), 0.f, 1.f);
        bool did_cut = false;
        for (int i = 1; i <= 12; ++i) {
            const float x = -0.24f + 0.042f * static_cast<float>(i);
            sim.step(0.016f, head, left, 0.f, 1.f, makePose({x, 1.32f, -0.40f}), 0.f, 1.f);
            if (sim.last_event == ActionEvent::SwordCut) {
                did_cut = true;
                break;
            }
        }
        CHECK(did_cut);
        CHECK(sim.enemy.posture > 0.f);

        // Push enemy posture to 100% -> PostureBroken -> Physical 6DoF axial thrust (>= 9.5 cm) -> Visceral Deathblow!
        sim.enemy.addPosture(100.f, true);
        CHECK(sim.enemy.phase == EnemyPhase::PostureBroken);
        sim.player.posture = 65.f;
        sim.rig.primary().resetGestures();

        // Prime hand at z = -0.32 m, then thrust axially along -Z by 14 cm (>= 9.5 cm over >= 55 ms & >= 3 samples)
        sim.step(0.016f, head, left, 0.f, 1.f, makePose({0.f, 1.32f, -0.32f}), 0.f, 1.f);
        bool did_deathblow = false;
        for (int i = 1; i <= 8; ++i) {
            const float z = -0.32f - 0.024f * static_cast<float>(i);
            sim.step(0.016f, head, left, 0.f, 1.f, makePose({0.f, 1.32f, z}), 0.f, 1.f);
            if (sim.last_event == ActionEvent::VisceralDeathblow) {
                did_deathblow = true;
                break;
            }
        }
        CHECK(did_deathblow);
        CHECK(sim.enemy.phase == EnemyPhase::Dead);
        CHECK(sim.enemy.hp == 0.f);
        CHECK(sim.player.posture == 0.f); // Visceral clears player posture
        CHECK(std::abs(sim.hitstop_remaining_s - kDeathblowHitstopS) < 1e-4f);

        total.visceral_deathblows += sim.metrics.visceral_deathblows;
        total.hitstop_triggers += sim.metrics.hitstop_triggers;
        total.weapons_used_mask |= sim.metrics.weapons_used_mask;
    }
}

} // namespace

int main() {
    DuelMetrics total{};

    runScenario1_DeflectionVsBlock(total);
    runScenario2_PlayspacePerilousAndFrameChange(total);
    runScenario3_SixPistolsParryInterruptAndBoltCatch(total);
    runScenario4_SixPolearmsThreeMode(total);
    runScenario5_SixLeverRiflesPostureBreakers(total);
    runScenario6_AllSixSwordsAndVisceralDeathblow(total);

    CHECK(total.uniqueWeaponsUsed() == 24);
    CHECK(total.perfect_deflections >= 2);
    CHECK(total.imperfect_blocks >= 2);
    CHECK(total.player_posture_breaks >= 1);
    CHECK(total.mikiri_counters >= 1);
    CHECK(total.crouch_backstep_evades >= 2);
    CHECK(total.sidestep_evades >= 1);
    CHECK(total.pistol_parry_interrupts == 6);
    CHECK(total.bolt_catch_ripostes >= 1);
    CHECK(total.polearm_fluid_cuts == 6);
    CHECK(total.polearm_guard_sweeps == 6);
    CHECK(total.polearm_spin_deflects == 6);
    CHECK(total.rifle_lever_cycles == 6);
    CHECK(total.rifle_armor_shatters == 6);
    CHECK(total.visceral_deathblows == 6);
    CHECK(total.frame_change_false_triggers == 0);

    std::printf(
        "PASS check_iter02: weapons=%d/24, deflects=%d, imperfect_blocks=%d, player_breaks=%d, "
        "mikiri=%d, crouch_backstep=%d, sidestep=%d, pistol_parries=%d, bolt_ripostes=%d, "
        "polearm(cut=%d,sweep=%d,spin=%d), rifle(lever=%d,shatter=%d), deathblows=%d, "
        "hitstops=%d, frame_change_false=%d\n",
        total.uniqueWeaponsUsed(),
        total.perfect_deflections,
        total.imperfect_blocks,
        total.player_posture_breaks,
        total.mikiri_counters,
        total.crouch_backstep_evades,
        total.sidestep_evades,
        total.pistol_parry_interrupts,
        total.bolt_catch_ripostes,
        total.polearm_fluid_cuts,
        total.polearm_guard_sweeps,
        total.polearm_spin_deflects,
        total.rifle_lever_cycles,
        total.rifle_armor_shatters,
        total.visceral_deathblows,
        total.hitstop_triggers,
        total.frame_change_false_triggers);
    return 0;
}
