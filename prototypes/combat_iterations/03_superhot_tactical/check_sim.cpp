// Verification harness for Iteration 03 — Stillness & Glass
// Tests 6DoF motion-driven time-dilation (0.04x..1.00x), PlayspaceLocomotion
// weave + frameChange() invariance, mid-air bolt slice/catch, all 4 Vesper
// weapon class rules, and all 24 kRoster24 weapons.
#include "sim.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <set>

using namespace vesper;
using namespace vesper::vr;
using namespace vesper::vr::combat_iter;
using namespace vesper::vr::combat_iter::superhot;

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
        {-2.2f, 0.f, -2.2f},
        { 2.2f, 0.f, -2.2f},
        { 2.2f, 0.f,  2.2f},
        {-2.2f, 0.f,  2.2f},
    };
    // Corner stone pillar obstacle to exercise clearWalkingRoom carving
    RoomFeature pillar{};
    pillar.label = "ossuary_pillar";
    pillar.bottom = 0.f;
    pillar.top = 2.6f;
    pillar.footprint = {
        {-2.2f, 0.f, -2.2f},
        {-1.4f, 0.f, -2.2f},
        {-1.4f, 0.f, -1.4f},
        {-2.2f, 0.f, -1.4f},
    };
    room.features.push_back(pillar);
    return room;
}

hands::Pose makePose(float x, float y, float z, float yaw = 0.f) {
    return {{x, y, z}, iron::angles(yaw)};
}

// Helper: execute a deliberate 6DoF cut with the specified hand (right by default).
void executeDeliberateCut(SuperhotTacticalSim& sim,
                          hands::Pose head,
                          hands::Pose left_start,
                          hands::Pose right_start,
                          bool two_handed_polearm) {
    constexpr float dt = 0.02f;
    // Settle initial frame
    sim.step(dt, head, left_start, 0.f, two_handed_polearm ? 1.f : 0.f,
             right_start, 0.f, 1.f);
    // Sweep across 8 frames (160 ms >= 95 ms, ~0.28 m travel >= max min_cut_travel_m)
    for (int i = 1; i <= 8; ++i) {
        const float dx = -0.036f * static_cast<float>(i);
        hands::Pose rp = right_start;
        rp.p.x += dx;
        hands::Pose lp = left_start;
        if (two_handed_polearm) {
            lp.p.x += dx; // translate both hands together for a fluid Mode 1 cut (not a spin)
        }
        sim.step(dt, head, lp, 0.f, two_handed_polearm ? 1.f : 0.f, rp, 0.f, 1.f);
    }
}

void testTimeDilationAndMassInertia() {
    SuperhotTacticalSim sim{};
    const auto room = makeOssuaryRoom();
    CHECK(sim.configurePlayspace(room, {3.6f, 3.6f}, iron::Vec3{0.f, 1.66f, 0.f}, 0.12f));

    const auto head = makePose(0.f, 1.66f, 0.f);
    const auto left = makePose(-0.25f, 1.25f, -0.30f);
    const auto right = makePose(0.25f, 1.25f, -0.30f);

    // 1. Near-still (<= 0.08 m/s) -> exact 0.04x tactical crawl
    sim.rig.equipWeapon(hands::Side::Right, 5); // vestry_shard (0.65 kg)
    sim.step(0.02f, head, left, 0.f, 0.f, right, 0.f, 1.f);
    for (int i = 0; i < 5; ++i) {
        auto r_still = right;
        r_still.p.x += 0.001f * static_cast<float>(i + 1); // 0.05 m/s <= 0.08 m/s
        sim.step(0.02f, head, left, 0.f, 0.f, r_still, 0.f, 1.f);
    }
    CHECK(std::abs(sim.time_state.time_scale - 0.04f) < 1e-4f);

    // 2. Intermediate motion (~0.65 m/s) -> smooth intermediate time_scale
    auto r_mid = right;
    r_mid.p.x = 0.25f;
    sim.step(0.02f, head, left, 0.f, 0.f, r_mid, 0.f, 1.f);
    r_mid.p.x += 0.013f; // 0.65 m/s
    sim.step(0.02f, head, left, 0.f, 0.f, r_mid, 0.f, 1.f);
    const float dagger_mid_scale = sim.time_state.time_scale;
    CHECK(dagger_mid_scale > 0.08f && dagger_mid_scale < 0.85f);

    // Compare identical 0.65 m/s motion with heavy rifle (abbey_positive, 3.60 kg)
    sim.rig.equipWeapon(hands::Side::Right, 18); // abbey_positive (3.60 kg)
    r_mid.p.x = 0.25f;
    sim.step(0.02f, head, left, 0.f, 0.f, r_mid, 0.f, 1.f);
    r_mid.p.x += 0.013f; // 0.65 m/s
    sim.step(0.02f, head, left, 0.f, 0.f, r_mid, 0.f, 1.f);
    const float heavy_mid_scale = sim.time_state.time_scale;
    CHECK(heavy_mid_scale > dagger_mid_scale + 0.10f);

    // 3. Full active motion (>= 1.50 m/s) -> 1.00x real-time
    r_mid.p.x += 0.036f; // 1.80 m/s
    sim.step(0.02f, head, left, 0.f, 0.f, r_mid, 0.f, 1.f);
    CHECK(std::abs(sim.time_state.time_scale - 1.00f) < 1e-4f);
}

void testPlayspaceWeaveAndFrameChangeInvariance() {
    SuperhotTacticalSim sim{};
    const auto room = makeOssuaryRoom();
    CHECK(sim.configurePlayspace(room, {3.6f, 3.6f}, iron::Vec3{0.f, 1.66f, 0.f}, 0.12f));
    CHECK(sim.locomotion.has_clear_room);

    const auto head = makePose(0.f, 1.66f, 0.f);
    const auto left = makePose(-0.25f, 1.25f, -0.30f);
    const auto right = makePose(0.25f, 1.25f, -0.30f);

    // Initialize rig
    sim.step(0.02f, head, left, 0.f, 0.f, right, 0.f, 0.f);
    sim.step(0.02f, head, left, 0.f, 0.f, right, 0.f, 0.f);
    CHECK(std::abs(sim.time_state.time_scale - 0.04f) < 1e-4f);

    // frameChange() invariance: large stage translation + yaw rotation produces
    // 0.000 m/s false velocity and keeps time_scale at 0.04x (0 false spikes).
    sim.moveStagePose({{1.35f, 0.f, -0.90f}, iron::angles(0.75f)});
    sim.step(0.02f, head, left, 0.f, 0.f, right, 0.f, 0.f);
    CHECK(sim.rig.combinedMotionSpeed() < 1e-3f);
    CHECK(std::abs(sim.time_state.time_scale - 0.04f) < 1e-4f);
    CHECK(!sim.rig.right().cut_qualified && !sim.rig.right().thrust_qualified);

    // Return to exact 0.0 m anchor
    sim.returnStageToAnchor();
    sim.step(0.02f, head, left, 0.f, 0.f, right, 0.f, 0.f);
    CHECK(sim.locomotion.anchorDriftMeters() < 1e-6f);
    CHECK(sim.rig.combinedMotionSpeed() < 1e-3f);
    CHECK(std::abs(sim.time_state.time_scale - 0.04f) < 1e-4f);

    // Physical slow-mo danmaku weave inside clearWalkingRoom:
    // Lock neutral anchor and spawn 3 bolts:
    //   lane 0: center chest (x = 0.00, y = 1.25) -> avoided by lateral lean to x = +0.36
    //   lane 1: right high   (x = +0.36, y = 1.55) -> avoided by physical crouch to y = 1.05
    //   lane 2: left flank   (x = -0.30, y = 1.15) -> avoided by leaning right
    sim.locomotion.setNeutralAnchor(head.p, 0.f);
    sim.spawnEnemyBolt({0.00f, 1.25f, -2.8f}, {0.f, 0.f, 6.0f}, 25.f, 0);
    sim.spawnEnemyBolt({0.36f, 1.55f, -3.0f}, {0.f, 0.f, 6.0f}, 25.f, 1);
    sim.spawnEnemyBolt({-0.30f, 1.15f, -2.9f}, {0.f, 0.f, 6.0f}, 25.f, 2);

    // Deliberately lean right (+0.36 m) and crouch (y = 1.05 m) over 40 frames (0.8 s)
    // in slow motion, then hold crouched weave while gently moving hand to let bolts pass.
    bool saw_lean = false;
    bool saw_crouch = false;
    for (int i = 1; i <= 180; ++i) {
        const float u = std::min(1.f, static_cast<float>(i) / 40.f);
        const float hx = 0.36f * u;
        const float hy = 1.66f - 0.61f * u; // down to 1.05 m (<= 1.15 m crouch)
        const auto cur_head = makePose(hx, hy, 0.f);
        // Gentle hand oscillation after settling into crouch so bolts travel past
        const float wave = (i > 45) ? (0.20f * std::sin(static_cast<float>(i) * 0.25f)) : 0.f;
        const auto cur_left = makePose(hx - 0.22f, hy - 0.35f, -0.25f + wave);
        const auto cur_right = makePose(hx + 0.22f, hy - 0.35f, -0.25f);
        sim.step(0.02f, cur_head, cur_left, 0.f, 0.f, cur_right, 0.f, 0.f);
        CHECK(sim.locomotion.isInsideClearRoom(sim.locomotion.head_stage_pos));
        if (sim.locomotion.dodge_lean_active && sim.locomotion.dodge_lean_sign == 1) saw_lean = true;
        if (sim.locomotion.crouched) saw_crouch = true;
    }
    CHECK(saw_lean);
    CHECK(saw_crouch);
    CHECK(sim.stats.player_hits_taken == 0);
    CHECK(sim.stats.bolts_weaved_past >= 3);
}

void testMidAirBoltSliceAndCatch() {
    SuperhotTacticalSim sim{};
    CHECK(sim.configurePlayspace(makeOssuaryRoom(), {3.6f, 3.6f}, iron::Vec3{0.f, 1.66f, 0.f}));

    const auto head = makePose(0.f, 1.66f, 0.f);
    const auto left = makePose(-0.25f, 1.25f, -0.30f);

    // 1. Mid-air bolt slice with light dagger (vestry_shard, 0.65 kg, length 0.502 m)
    sim.rig.equipWeapon(hands::Side::Right, 5);
    const int sliced_id = sim.spawnEnemyBolt({0.05f, 1.25f, -0.60f}, {0.f, 0.f, 3.0f}, 25.f, 0);
    sim.step(0.02f, head, left, 0.f, 0.f, makePose(0.20f, 1.25f, -0.30f), 0.f, 1.f);
    // Deliberate low-speed slice (0.50 m/s) across the bolt
    for (int i = 1; i <= 16; ++i) {
        const float rx = 0.20f - 0.012f * static_cast<float>(i);
        sim.step(0.02f, head, left, 0.f, 0.f, makePose(rx, 1.25f, -0.30f), 0.f, 1.f);
    }
    CHECK(sim.stats.bolts_sliced >= 1);
    CHECK(sim.findBolt(sliced_id)->sliced);
    CHECK(sim.time_state.time_scale < 0.60f); // minimal time advance for light blade

    // 2. Empty-hand mid-air bolt catch & throw-back into enemy
    sim.rig.equipWeapon(hands::Side::Right, -1); // empty hand
    const int enemy_id = sim.spawnEnemy({0.f, 0.f, -2.2f}, 100.f, 100.f);
    const int caught_id = sim.spawnEnemyBolt({0.20f, 1.25f, -0.32f}, {0.f, 0.f, 2.5f}, 25.f, 1);

    // Reach & squeeze grip to catch
    sim.step(0.02f, head, left, 0.f, 0.f, makePose(0.20f, 1.25f, -0.30f), 0.f, 1.f);
    CHECK(sim.stats.bolts_caught >= 1);
    CHECK(sim.findBolt(caught_id)->caught);

    // Swing straight forward toward enemy (-Z at x = 0) and release grip to throw back
    sim.step(0.02f, head, left, 0.f, 0.f, makePose(0.00f, 1.25f, -0.45f), 0.f, 1.f);
    sim.step(0.02f, head, left, 0.f, 0.f, makePose(0.00f, 1.25f, -0.60f), 0.f, 0.f);
    CHECK(sim.stats.bolts_thrown_back >= 1);

    // Advance world time so thrown bolt travels to enemy
    for (int i = 0; i < 40; ++i) {
        const float x = 0.25f * std::sin(static_cast<float>(i) * 0.4f);
        sim.step(0.02f, head, left, 0.f, 0.f, makePose(x, 1.25f, -0.40f), 0.f, 0.f);
    }
    CHECK(sim.findEnemy(enemy_id)->hp < 100.f);
}

void testAllFourWeaponClassRules() {
    const auto head = makePose(0.f, 1.66f, 0.f);

    // --- A. Polearm: Strictly 2-Handed + 3-Mode Separation ---
    {
        SuperhotTacticalSim sim{};
        CHECK(sim.configurePlayspace(makeOssuaryRoom(), {3.6f, 3.6f}, head.p));
        const int e_id = sim.spawnEnemy({0.f, 0.f, -1.10f}, 150.f, 150.f);

        // 1-handed polearm cut MUST be rejected
        sim.rig.equipWeapon(hands::Side::Right, 6); // bone_ladder (1.383 m)
        executeDeliberateCut(sim, head, makePose(-0.35f, 1.10f, -0.25f),
                             makePose(0.25f, 1.25f, -0.25f), false);
        CHECK(sim.stats.rejected_unbraced_attacks >= 1);
        CHECK(sim.findEnemy(e_id)->hp == 150.f);

        // Mode 1: 2-handed braced fluid cut -> deals HP damage
        executeDeliberateCut(sim, head, makePose(0.25f, 1.25f, -0.65f),
                             makePose(0.25f, 1.25f, -0.25f), true);
        CHECK(sim.findEnemy(e_id)->hp < 150.f);
        const float hp_after_mode1 = sim.findEnemy(e_id)->hp;
        const float guard_after_mode1 = sim.findEnemy(e_id)->guard;

        // Mode 2: Around-body / overhead sweep -> 0 HP, massive guard shatter
        sim.rig.equipWeapon(hands::Side::Right, 7); // merchant_scales (HookedScythe)
        sim.polearm_spin = {};
        for (int i = 0; i <= 50; ++i) {
            const float angle = static_cast<float>(i) * 0.14f; // > 4.7 rad horizontal overhead arc
            const iron::Vec3 center{0.f, 1.72f, -0.30f};
            const iron::Vec3 half_shaft{0.22f * std::cos(angle), 0.f, 0.22f * std::sin(angle)};
            const auto grip = makePose(center.x - half_shaft.x, center.y, center.z - half_shaft.z);
            const auto supp = makePose(center.x + half_shaft.x, center.y, center.z + half_shaft.z);
            sim.step(0.02f, head, supp, 0.f, 1.f, grip, 0.f, 1.f);
        }
        CHECK(sim.stats.polearm_sweeps >= 1);
        CHECK(sim.stats.polearm_sweep_hp_damage == 0.f);
        CHECK(sim.findEnemy(e_id)->hp == hp_after_mode1);
        CHECK(sim.findEnemy(e_id)->guard < guard_after_mode1);

        // Mode 3: Front PolearmSpin shield -> projectile-only deflection (0 melee HP)
        sim.rig.equipWeapon(hands::Side::Right, 8); // mourning_oar (TwinBladeSpin)
        sim.polearm_spin = {};
        const int e_side = sim.spawnEnemy({0.75f, 0.f, -0.85f}, 150.f, 150.f); // in melee reach, off bolt line
        const int bolt_id = sim.spawnEnemyBolt({0.f, 1.32f, -1.80f}, {0.f, 0.f, 3.2f}, 25.f, 0);
        for (int i = 0; i <= 35; ++i) {
            const float angle = static_cast<float>(i) * 0.18f; // vertical pinwheel in front of chest
            const iron::Vec3 center{0.f, 1.32f, -0.40f};
            const iron::Vec3 half_shaft{0.20f * std::cos(angle), 0.20f * std::sin(angle), 0.f};
            const auto grip = makePose(center.x - half_shaft.x, center.y - half_shaft.y, center.z);
            const auto supp = makePose(center.x + half_shaft.x, center.y + half_shaft.y, center.z);
            sim.step(0.02f, head, supp, 0.f, 1.f, grip, 0.f, 1.f);
        }
        CHECK(sim.polearm_spin.shield);
        CHECK(sim.stats.bolts_spin_deflected >= 1);
        CHECK(sim.findBolt(bolt_id)->deflected_by_spin);
        CHECK(sim.stats.polearm_spin_melee_hp == 0.f);
        CHECK(sim.findEnemy(e_side)->hp == 150.f); // Mode 3 deals 0 melee HP to adjacent enemy
    }

    // --- B. Pistols: 4/5/6/8/10/12 Capacities, Round-Preserving Cylinder, 5 Ammo Types ---
    {
        SuperhotTacticalSim sim{};
        CHECK(sim.configurePlayspace(makeOssuaryRoom(), {3.6f, 3.6f}, head.p));
        const int e_id = sim.spawnEnemy({0.f, 0.f, -2.5f}, 400.f, 200.f);
        const auto left = makePose(-0.25f, 1.25f, -0.30f);
        const auto aim_right = makePose(0.f, 1.25f, -0.30f);

        // Verify all 6 Night Study capacities
        std::set<int> caps;
        for (int w = 12; w <= 17; ++w) caps.insert(sim.pistolState(w)->capacity);
        CHECK(caps == (std::set<int>{4, 5, 6, 8, 10, 12}));

        // Round-preserving open/load/close on baroness_glass (cap 6)
        sim.rig.equipWeapon(hands::Side::Right, 12);
        auto* p6 = sim.pistolState(12);
        CHECK(p6->loadedCount() == 6);
        sim.step(0.02f, head, left, 0.f, 0.f, aim_right, 0.f, 1.f);
        // Fire 2 rounds
        for (int shot = 0; shot < 2; ++shot) {
            sim.step(0.02f, head, left, 0.f, 0.f, aim_right, 1.f, 1.f);
            sim.step(0.02f, head, left, 0.f, 0.f, aim_right, 0.f, 1.f);
        }
        CHECK(p6->loadedCount() == 4);
        CHECK(sim.openPistolCylinder(hands::Side::Right));
        CHECK(p6->loadedCount() == 4); // unfired rounds strictly preserved!
        CHECK(sim.loadPistolRound(hands::Side::Right, Ammo::Heavy));
        CHECK(sim.loadPistolRound(hands::Side::Right, Ammo::Cinder));
        CHECK(!sim.loadPistolRound(hands::Side::Right, Ammo::Bile)); // full (6/6)
        CHECK(sim.closePistolCylinder(hands::Side::Right));
        CHECK(p6->loadedCount() == 6);

        // Exercise remaining ammo types (Bile, Aether) on borrowed_minute (cap 10)
        sim.rig.equipWeapon(hands::Side::Right, 13);
        sim.step(0.02f, head, left, 0.f, 0.f, aim_right, 1.f, 1.f);
        sim.step(0.02f, head, left, 0.f, 0.f, aim_right, 0.f, 1.f);
        sim.step(0.02f, head, left, 0.f, 0.f, aim_right, 1.f, 1.f);
        sim.step(0.02f, head, left, 0.f, 0.f, aim_right, 0.f, 1.f);
        CHECK(sim.openPistolCylinder(hands::Side::Right));
        CHECK(sim.loadPistolRound(hands::Side::Right, Ammo::Bile));
        CHECK(sim.loadPistolRound(hands::Side::Right, Ammo::Aether));
        CHECK(sim.closePistolCylinder(hands::Side::Right));

        // 12-round cylinder (vesper_bellows) fires 6 shots without reload delay vs 4-round quad magnum
        sim.rig.equipWeapon(hands::Side::Right, 17); // cap 12
        for (int shot = 0; shot < 6; ++shot) {
            sim.step(0.02f, head, left, 0.f, 0.f, aim_right, 1.f, 1.f);
            sim.step(0.02f, head, left, 0.f, 0.f, aim_right, 0.f, 1.f);
        }
        CHECK(sim.pistolState(17)->loadedCount() == 6);

        sim.rig.equipWeapon(hands::Side::Right, 14); // condemned_visage (cap 4)
        for (int shot = 0; shot < 4; ++shot) {
            sim.step(0.02f, head, left, 0.f, 0.f, aim_right, 1.f, 1.f);
            sim.step(0.02f, head, left, 0.f, 0.f, aim_right, 0.f, 1.f);
        }
        CHECK(sim.pistolState(14)->loadedCount() == 0);
        CHECK(sim.findEnemy(e_id)->hp < 400.f);
    }

    // --- C. Lever-Action Rifles: Braced-Only, Side-Port, RifleLeverGesture, Slow-Mo Squad Pierce ---
    {
        SuperhotTacticalSim sim{};
        CHECK(sim.configurePlayspace(makeOssuaryRoom(), {3.6f, 3.6f}, head.p));
        const int e1 = sim.spawnEnemy({0.f, 0.f, -2.4f}, 120.f, 100.f);
        const int e2 = sim.spawnEnemy({0.f, 0.f, -3.4f}, 120.f, 100.f);
        const int e3 = sim.spawnEnemy({0.f, 0.f, -4.4f}, 120.f, 100.f);

        sim.rig.equipWeapon(hands::Side::Right, 21); // dolmen_oracle (OraclePierce, cap 4)
        const auto grip_p = makePose(0.f, 1.25f, -0.25f);
        const auto supp_p = makePose(0.f, 1.25f, -0.65f);

        // Unbraced rifle shot MUST be rejected
        sim.step(0.02f, head, supp_p, 0.f, 0.f, grip_p, 0.f, 1.f);
        sim.step(0.02f, head, supp_p, 0.f, 0.f, grip_p, 1.f, 1.f);
        CHECK(sim.stats.rejected_unbraced_attacks >= 1);
        CHECK(sim.stats.rifle_shots == 0);

        // Braced shot pierces all 3 lined-up enemies in slow motion
        sim.step(0.02f, head, supp_p, 0.f, 1.f, grip_p, 0.f, 1.f);
        sim.step(0.02f, head, supp_p, 0.f, 1.f, grip_p, 1.f, 1.f);
        CHECK(sim.stats.rifle_shots == 1);
        CHECK(sim.stats.rifle_pierce_hits >= 2);
        CHECK(sim.findEnemy(e1)->hp < 120.f);
        CHECK(sim.findEnemy(e2)->hp < 120.f);
        CHECK(sim.findEnemy(e3)->hp < 120.f);
        CHECK(!sim.rifleState(21)->chamber.has_value());

        // Manual RifleLeverGesture while trigger stays held:
        // Pull primary hand down >= 0.08 m relative to support hand, then return < 0.02 m.
        const std::array<float, 8> lever_dy{0.f, -0.03f, -0.06f, -0.095f, -0.06f, -0.03f, -0.01f, 0.f};
        for (float dy : lever_dy) {
            auto g = grip_p;
            g.p.y += dy;
            sim.step(0.02f, head, supp_p, 0.f, 1.f, g, 1.f, 1.f);
        }
        CHECK(sim.stats.rifle_lever_cycles == 1);
        CHECK(sim.rifleState(21)->chamber.has_value());
        CHECK(sim.rifleState(21)->need_trigger_release);

        // Release trigger, then fire newly chambered round
        sim.step(0.02f, head, supp_p, 0.f, 1.f, grip_p, 0.f, 1.f);
        CHECK(!sim.rifleState(21)->need_trigger_release);
        sim.step(0.02f, head, supp_p, 0.f, 1.f, grip_p, 1.f, 1.f);
        CHECK(sim.stats.rifle_shots == 2);

        // Side-port load Aether cartridge
        CHECK(sim.loadRifleSidePort(Ammo::Aether));
    }
}

void testAll24WeaponsAndHolsters() {
    SuperhotTacticalSim sim{};
    const auto head = makePose(0.f, 1.66f, 0.f);
    CHECK(sim.configurePlayspace(makeOssuaryRoom(), {3.6f, 3.6f}, head.p));

    // Physical holster swap test with motion-time cost
    sim.rig.equipWeapon(hands::Side::Right, -1);
    sim.rig.setHolsterWeapon(HolsterSlot::RightHip, 12);
    sim.step(0.02f, head, makePose(-0.25f, 1.25f, -0.30f), 0.f, 0.f,
             makePose(0.24f, 0.94f, 0.02f), 0.f, 1.f);
    CHECK(sim.performHolsterSwap(hands::Side::Right));
    CHECK(sim.rig.right().equipped_weapon == 12);
    CHECK(sim.stats.holster_swaps == 1);
    CHECK(sim.time_state.burst_scale > 0.25f);

    // Exercise every single weapon 0..23 in kRoster24 using its real physical specs
    for (size_t idx = 0; idx < kRosterCount; ++idx) {
        const auto& spec = kRoster24[idx];
        sim.enemies.clear();

        if (spec.weapon_class == WeaponClass::Sword) {
            // Place enemy within exact weapon length_m reach
            const float z_target = -(0.28f + spec.length_m * 0.72f);
            const int eid = sim.spawnEnemy({0.f, 0.f, z_target}, 120.f, 100.f);
            sim.rig.equipWeapon(hands::Side::Right, static_cast<int>(idx));
            executeDeliberateCut(sim, head, makePose(-0.30f, 1.25f, -0.25f),
                                 makePose(0.18f, 1.25f, -0.28f), false);
            CHECK(sim.findEnemy(eid)->hp < 120.f);
        } else if (spec.weapon_class == WeaponClass::Polearm) {
            const float z_target = -(0.28f + spec.length_m * 0.72f);
            const int eid = sim.spawnEnemy({0.f, 0.f, z_target}, 150.f, 120.f);
            sim.rig.equipWeapon(hands::Side::Right, static_cast<int>(idx));
            sim.polearm_spin = {};
            executeDeliberateCut(sim, head, makePose(0.16f, 1.25f, -0.68f),
                                 makePose(0.16f, 1.25f, -0.28f), true);
            CHECK(sim.findEnemy(eid)->hp < 150.f);
        } else if (spec.weapon_class == WeaponClass::Pistol) {
            const int eid = sim.spawnEnemy({0.f, 0.f, -2.4f}, 120.f, 100.f);
            sim.rig.equipWeapon(hands::Side::Right, static_cast<int>(idx));
            const auto lp = makePose(-0.25f, 1.25f, -0.30f);
            const auto rp = makePose(0.f, 1.25f, -0.30f);
            sim.step(0.02f, head, lp, 0.f, 0.f, rp, 0.f, 1.f);
            sim.step(0.02f, head, lp, 0.f, 0.f, rp, 1.f, 1.f);
            sim.step(0.02f, head, lp, 0.f, 0.f, rp, 0.f, 1.f);
            CHECK(sim.findEnemy(eid)->hp < 120.f);
        } else { // WeaponClass::Rifle
            const int eid = sim.spawnEnemy({0.f, 0.f, -3.0f}, 150.f, 120.f);
            sim.rig.equipWeapon(hands::Side::Right, static_cast<int>(idx));
            const auto lp = makePose(0.f, 1.25f, -0.65f);
            const auto rp = makePose(0.f, 1.25f, -0.25f);
            sim.step(0.02f, head, lp, 0.f, 1.f, rp, 0.f, 1.f);
            sim.step(0.02f, head, lp, 0.f, 1.f, rp, 1.f, 1.f);
            sim.step(0.02f, head, lp, 0.f, 1.f, rp, 0.f, 1.f);
            CHECK(sim.findEnemy(eid)->hp < 150.f);
        }
        CHECK(sim.stats.weapon_uses[idx] >= 1);
    }

    CHECK(sim.stats.distinctWeaponsUsed() == 24);
    std::printf(
        "PASS check_iter03 (Stillness & Glass): %d/24 weapons exercised, "
        "still=0.04x active=1.00x, frameChange=0.000m/s, "
        "cuts=%d pistols=%d rifles=%d holsters=%d\n",
        sim.stats.distinctWeaponsUsed(),
        sim.stats.melee_cuts,
        sim.stats.pistol_shots,
        sim.stats.rifle_shots,
        sim.stats.holster_swaps);
}

} // namespace

int main() {
    testTimeDilationAndMassInertia();
    testPlayspaceWeaveAndFrameChangeInvariance();
    testMidAirBoltSliceAndCatch();
    testAllFourWeaponClassRules();
    testAll24WeaponsAndHolsters();
    return 0;
}
