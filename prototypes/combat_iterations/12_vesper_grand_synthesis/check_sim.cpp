// Automated verification suite for Iteration 12 — Vesper Grand Synthesis.
// Exercises all 4 production-candidate pillars, Quest 3 Touch Plus controls,
// real clearWalkingRoom + STAGE frameChange() invariance, and ALL 24/24 kRoster24 weapons.
#include "sim.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>

using namespace vesper::vr::combat_iter;
using namespace vesper::vr::combat_iter::iter12;
using namespace vesper::vr::combat_iter::quest3;
namespace hands = vesper::hands;

namespace {

int g_checks = 0;

void require(bool cond, const char* expr, int line) {
    ++g_checks;
    if (!cond) {
        std::cerr << "[FAIL] line " << line << ": " << expr << "\n";
        std::exit(1);
    }
}

#define CHECK(x) require((x), #x, __LINE__)

vesper::vr::PhysicalRoom makeRoom() {
    vesper::vr::PhysicalRoom room{};
    room.floor = {
        {-2.0f, 0.f, -2.0f},
        { 2.0f, 0.f, -2.0f},
        { 2.0f, 0.f,  2.0f},
        {-2.0f, 0.f,  2.0f},
    };
    return room;
}

vesper::dungeon::Playspace makeStage() {
    return vesper::dungeon::Playspace{3.2f, 3.2f};
}

vesper::hands::Pose headAt(iron::Vec3 p = {0.f, 1.66f, 0.f}, float yaw = 0.f) {
    return {p, iron::angles(yaw)};
}

TouchPlusInput handAt(iron::Vec3 p, iron::Quaternion q = {0, 0, 0, 1},
                      float trigger = 0.f, float grip = 1.f,
                      bool primary = false, bool secondary = false) {
    TouchPlusInput in{};
    in.pose = {p, q};
    in.trigger = trigger;
    in.grip = grip;
    in.btn_primary = primary;
    in.btn_secondary = secondary;
    return in;
}

// ---------------------------------------------------------------------------
// Test 1: Readable Single-Focus Defense (Amber BLOCK Rail <= 42 deg + Perfect Parry <= 110 ms)
// ---------------------------------------------------------------------------
void testDefenseAndPerfectParry() {
    GrandSynthesisSim sim;
    CHECK(sim.reset(makeRoom(), makeStage()));
    sim.equipWeapon(hands::Side::Right, 3); // Sainted Sabre
    sim.equipWeapon(hands::Side::Left, -1); // Empty off-hand

    const float dt = 1.0f / 90.0f;
    const auto head = headAt();

    // Prime tracking
    sim.step(dt, head, handAt({-0.25f, 1.25f, -0.40f}, {0,0,0,1}, 0.f, 0.f),
                       handAt({ 0.25f, 1.25f, -0.40f}, {0,0,0,1}, 0.f, 1.f));

    // A) Misaligned (> 42 deg) on Vertical rail: rotate blade 80 deg in Z so upAxis is ~horizontal
    const auto q_horiz = vesper::hands::axisAngle({0, 0, 1}, 80.f * kDegToRad);
    sim.startGuardRailAttack(ResidentSlot::Lead, GuardRailType::Vertical, 0.45f, 20.f);
    sim.q3.haptics.clear();
    sim.step(dt, head, handAt({-0.25f, 1.25f, -0.40f}, {0,0,0,1}, 0.f, 0.f),
                       handAt({ 0.25f, 1.25f, -0.40f}, q_horiz, 0.f, 1.f));
    CHECK(!sim.residents[0].rail_hold);
    CHECK(sim.residents[0].last_rail_angle_deg > kBlockRailMaxAngleDeg);
    CHECK(!sim.q3.haptics.hasTag("rail_lock"));

    // B) Wait until ~60 ms before impact, then snap blade to Vertical (within <= 42 deg) -> Perfect Parry!
    while (sim.residents[0].active_attack && sim.residents[0].timeToImpactS() > 0.065f) {
        sim.step(dt, head, handAt({-0.25f, 1.25f, -0.40f}, {0,0,0,1}, 0.f, 0.f),
                           handAt({ 0.25f, 1.25f, -0.40f}, q_horiz, 0.f, 1.f));
    }
    // Now align within 20 deg of vertical (<= 42 deg) inside the <= 110 ms Perfect Parry window
    const auto q_parry = vesper::hands::axisAngle({0, 0, 1}, 20.f * kDegToRad);
    sim.q3.haptics.clear();
    for (int i = 0; i < 12 && sim.residents[0].active_attack; ++i) {
        sim.step(dt, head, handAt({-0.25f, 1.25f, -0.40f}, {0,0,0,1}, 0.f, 0.f),
                           handAt({ 0.25f, 1.25f, -0.40f}, q_parry, 0.f, 1.f));
    }
    CHECK(sim.q3.haptics.hasTag("rail_lock"));
    CHECK(sim.q3.haptics.hasTag("parry_clang"));
    CHECK(sim.perfect_parry_count == 1);
    CHECK(sim.hitstop_s >= kHitstopDurationS - 1e-4f);
    CHECK(sim.residents[0].guard_broken);
    CHECK(sim.residents[0].weak_point.open);
    CHECK(sim.residents[0].weak_point.opened_by_guard_break);
    CHECK(sim.player_hp == sim.player_max_hp);

    // Let hitstop expire, then verify standard HOLD block (> 110 ms) mitigates damage without Perfect Parry
    for (int i = 0; i < 10; ++i) {
        sim.step(dt, head, handAt({-0.25f, 1.25f, -0.40f}, {0,0,0,1}, 0.f, 0.f),
                           handAt({ 0.25f, 1.25f, -0.40f}, q_parry, 0.f, 1.f));
    }
    sim.residents[1].guard = 100.f;
    sim.startGuardRailAttack(ResidentSlot::FlankerL, GuardRailType::Vertical, 0.40f, 20.f);
    for (int i = 0; i < 45 && sim.residents[1].active_attack; ++i) {
        sim.step(dt, head, handAt({-0.25f, 1.25f, -0.40f}, {0,0,0,1}, 0.f, 0.f),
                           handAt({ 0.25f, 1.25f, -0.40f}, q_parry, 0.f, 1.f));
    }
    CHECK(sim.rail_block_count == 1);
    CHECK(sim.perfect_parry_count == 1);
    CHECK(sim.player_hp == sim.player_max_hp);
}

// ---------------------------------------------------------------------------
// Test 2: Blood-is-Fuel Ichor Healing (<= 2.4 m vs > 2.4 m) & D -> SSS Flow + Arsenal Switch
// ---------------------------------------------------------------------------
void testBloodIsFuelAndFlowRank() {
    GrandSynthesisSim sim;
    CHECK(sim.reset(makeRoom(), makeStage()));
    const float dt = 1.0f / 90.0f;
    const auto head = headAt();

    // Place Lead close (<= 2.4 m) and damage player so ichor heal is measurable
    sim.player_hp = 60.f;
    sim.residents[0].pos = {0.f, 0.f, -1.80f};
    sim.residents[0].hp = 500.f;
    sim.residents[0].max_hp = 500.f;

    // Prime tracking with Baroness Glass (12) on Left, Sainted Sabre (3) on Right
    sim.step(dt, head, handAt({-0.25f, 1.30f, -0.42f}, {0,0,0,1}, 0.f, 1.f),
                       handAt({ 0.25f, 1.30f, -0.42f}, {0,0,0,1}, 0.f, 1.f));

    // Close-range pistol shot (1.8 m <= 2.4 m) -> MUST trigger Blood-is-Fuel ichor heal
    sim.step(dt, head, handAt({0.0f, 1.20f, -0.42f}, {0,0,0,1}, 1.f, 1.f),
                       handAt({0.25f, 1.30f, -0.42f}, {0,0,0,1}, 0.f, 1.f));
    CHECK(sim.player_hp > 60.f);
    CHECK(sim.ichor_healed_total > 0.f);
    const float hp_after_close = sim.player_hp;
    const int heal_events_after_close = sim.ichor_heal_events;

    // Move Lead beyond 2.4 m (3.8 m) -> shot deals damage but MUST NOT heal!
    sim.residents[0].pos = {0.f, 0.f, -3.80f};
    sim.step(dt, head, handAt({0.0f, 1.20f, -0.42f}, {0,0,0,1}, 0.f, 1.f),
                       handAt({0.25f, 1.30f, -0.42f}, {0,0,0,1}, 0.f, 1.f));
    const float enemy_hp_before = sim.residents[0].hp;
    sim.step(dt, head, handAt({0.0f, 1.20f, -0.42f}, {0,0,0,1}, 1.f, 1.f),
                       handAt({0.25f, 1.30f, -0.42f}, {0,0,0,1}, 0.f, 1.f));
    CHECK(sim.residents[0].hp < enemy_hp_before);
    CHECK(std::abs(sim.player_hp - hp_after_close) < 1e-4f);
    CHECK(sim.ichor_heal_events == heal_events_after_close);

    // Mid-fight Quest 3 Chest/Hip sling swap via B/Y near optical holster -> +ARSENAL SWITCH & D -> SSS
    sim.residents[0].pos = {0.f, 0.f, -1.80f};
    sim.residents[0].hp = 900.f;
    sim.residents[0].max_hp = 900.f;
    CHECK(sim.flow_rank <= FlowRank::C);

    // Put multiple distinct pistols in holsters and perform mid-fight sling swaps + shots to reach SSS
    const int swap_weapons[4] = {13, 14, 15, 16};
    for (int cycle = 0; cycle < 4; ++cycle) {
        sim.q3.setHolsterWeapon(Q3HolsterSlot::RightHip, swap_weapons[cycle]);
        const iron::Vec3 hip_pos = sim.q3.holsterWorldPos(Q3HolsterSlot::RightHip);
        // Move right hand to RightHip holster and press B (btn_secondary)
        sim.step(dt, head, handAt({-0.25f, 1.30f, -0.42f}, {0,0,0,1}, 0.f, 1.f),
                           handAt(hip_pos, {0,0,0,1}, 0.f, 1.f, false, false));
        sim.q3.haptics.clear();
        sim.step(dt, head, handAt({-0.25f, 1.30f, -0.42f}, {0,0,0,1}, 0.f, 1.f),
                           handAt(hip_pos, {0,0,0,1}, 0.f, 1.f, false, true));
        CHECK(sim.q3.haptics.hasTag("holster_swap"));
        CHECK(sim.q3.right().equipped_weapon == swap_weapons[cycle]);
        CHECK(sim.arsenal_switch_primed);

        // Aim and fire newly swapped weapon to cash in +ARSENAL SWITCH
        sim.step(dt, head, handAt({-0.25f, 1.30f, -0.42f}, {0,0,0,1}, 0.f, 1.f),
                           handAt({0.0f, 1.20f, -0.42f}, {0,0,0,1}, 0.f, 1.f, false, false));
        sim.step(dt, head, handAt({-0.25f, 1.30f, -0.42f}, {0,0,0,1}, 0.f, 1.f),
                           handAt({0.0f, 1.20f, -0.42f}, {0,0,0,1}, 1.f, 1.f, false, false));
        sim.step(dt, head, handAt({-0.25f, 1.30f, -0.42f}, {0,0,0,1}, 0.f, 1.f),
                           handAt({0.0f, 1.20f, -0.42f}, {0,0,0,1}, 0.f, 1.f, false, false));
        // Second shot to accelerate score
        sim.step(dt, head, handAt({-0.25f, 1.30f, -0.42f}, {0,0,0,1}, 0.f, 1.f),
                           handAt({0.0f, 1.20f, -0.42f}, {0,0,0,1}, 1.f, 1.f, false, false));
        // Allow any 60 ms hitstop from a weak-point finisher to clear before next swap
        while (sim.hitstop_s > 0.f) {
            sim.step(dt, head, handAt({-0.25f, 1.30f, -0.42f}, {0,0,0,1}, 0.f, 1.f),
                               handAt({0.0f, 1.20f, -0.42f}, {0,0,0,1}, 0.f, 1.f, false, false));
        }
    }
    CHECK(sim.arsenal_switch_count >= 4);
    CHECK(sim.flow_rank == FlowRank::SSS);
    CHECK(flowRankName(sim.flow_rank) == "SSS");
}

// ---------------------------------------------------------------------------
// Test 3: Tactical Focus Window (0.30x / 1.8 s) via Sidestep & Crouch + 3D Runes (Ignis / Vespera)
// ---------------------------------------------------------------------------
void testFocusWindowAnd3DRunes() {
    GrandSynthesisSim sim;
    CHECK(sim.reset(makeRoom(), makeStage()));
    const float dt = 1.0f / 90.0f;

    // A) Last-second physical sidestep (>= 16 cm) within 140 ms of impact -> 0.30x Focus Window (1.8 s)
    sim.equipWeapon(hands::Side::Left, -1); // empty left hand for 3D Rune casting
    sim.equipWeapon(hands::Side::Right, 3);
    sim.step(dt, headAt({0.f, 1.66f, 0.f}),
             handAt({-0.25f, 1.25f, -0.40f}, {0,0,0,1}, 0.f, 0.f),
             handAt({ 0.25f, 1.25f, -0.40f}, {0,0,0,1}, 0.f, 1.f));

    sim.startGuardRailAttack(ResidentSlot::Lead, GuardRailType::Horizontal, 0.40f, 24.f);
    // Stand neutral until within 100 ms (< 140 ms) of impact
    while (sim.residents[0].active_attack && sim.residents[0].timeToImpactS() > 0.100f) {
        sim.step(dt, headAt({0.f, 1.66f, 0.f}),
                 handAt({-0.25f, 1.25f, -0.40f}, {0,0,0,1}, 0.f, 0.f),
                 handAt({ 0.25f, 1.25f, -0.40f}, {0,0,0,1}, 0.f, 1.f));
    }
    // Physical sidestep 22 cm right (>= 16 cm) inside clearWalkingRoom
    sim.step(dt, headAt({0.22f, 1.66f, 0.f}),
             handAt({-0.03f, 1.25f, -0.40f}, {0,0,0,1}, 0.f, 0.f),
             handAt({ 0.47f, 1.25f, -0.40f}, {0,0,0,1}, 0.f, 1.f));

    CHECK(sim.focusWindowActive());
    CHECK(std::abs(sim.timeScale() - kFocusTimeScale) < 1e-4f);
    CHECK(sim.focus_timer_s > 1.75f && sim.focus_timer_s <= kFocusDurationS + 1e-4f);
    CHECK(sim.focus_triggers == 1);
    CHECK(sim.residents[0].focus_exposed);
    CHECK(sim.residents[0].weak_point.open);
    CHECK(sim.residents[0].weak_point.opened_by_focus);

    // B) During Focus Window, trace Ignis (vertical rising flame glyph) with empty left hand
    sim.q3.haptics.clear();
    const float lead_hp_before_ignis = sim.residents[0].hp;
    for (int i = 0; i < 14; ++i) {
        const float y = 1.05f + 0.024f * static_cast<float>(i); // 0.31 m vertical rise
        sim.step(dt, headAt({0.22f, 1.66f, 0.f}),
                 handAt({0.0f, y, -0.45f}, {0,0,0,1}, 1.f, 0.f),
                 handAt({0.47f, 1.25f, -0.40f}, {0,0,0,1}, 0.f, 1.f));
    }
    CHECK(sim.ignis_casts == 1);
    CHECK(sim.q3.haptics.hasTag(hands::Side::Left, "rune_complete"));
    CHECK(sim.residents[0].hp < lead_hp_before_ignis);

    // Release trigger, then trace Vespera (horizontal crescent glyph) with empty left hand
    sim.step(dt, headAt({0.22f, 1.66f, 0.f}),
             handAt({-0.18f, 1.25f, -0.45f}, {0,0,0,1}, 0.f, 0.f),
             handAt({ 0.47f, 1.25f, -0.40f}, {0,0,0,1}, 0.f, 1.f));
    sim.q3.haptics.clear();
    for (int i = 0; i < 14; ++i) {
        const float x = -0.18f + 0.026f * static_cast<float>(i); // 0.34 m horizontal sweep
        sim.step(dt, headAt({0.22f, 1.66f, 0.f}),
                 handAt({x, 1.25f, -0.45f}, {0,0,0,1}, 1.f, 0.f),
                 handAt({0.47f, 1.25f, -0.40f}, {0,0,0,1}, 0.f, 1.f));
    }
    CHECK(sim.vespera_casts == 1);
    CHECK(sim.q3.haptics.hasTag(hands::Side::Left, "rune_complete"));

    // Verify casting with a non-empty hand is strictly forbidden
    sim.equipWeapon(hands::Side::Left, 3);
    for (int i = 0; i < 14; ++i) {
        const float y = 1.05f + 0.024f * static_cast<float>(i);
        sim.step(dt, headAt({0.22f, 1.66f, 0.f}),
                 handAt({0.0f, y, -0.45f}, {0,0,0,1}, 1.f, 1.f),
                 handAt({0.47f, 1.25f, -0.40f}, {0,0,0,1}, 0.f, 1.f));
    }
    CHECK(sim.ignis_casts == 1);
    CHECK(sim.vespera_casts == 1);

    // C) Last-second physical crouch (<= 1.15 m) within 140 ms of high sweep -> triggers Focus Window
    sim.focus_timer_s = 0.f;
    sim.step(dt, headAt({0.f, 1.66f, 0.f}),
             handAt({-0.25f, 1.25f, -0.40f}, {0,0,0,1}, 0.f, 1.f),
             handAt({ 0.25f, 1.25f, -0.40f}, {0,0,0,1}, 0.f, 1.f));
    sim.startGuardRailAttack(ResidentSlot::FlankerL, GuardRailType::Horizontal, 0.40f, 20.f, true);
    while (sim.residents[1].active_attack && sim.residents[1].timeToImpactS() > 0.095f) {
        sim.step(dt, headAt({0.f, 1.66f, 0.f}),
                 handAt({-0.25f, 1.25f, -0.40f}, {0,0,0,1}, 0.f, 1.f),
                 handAt({ 0.25f, 1.25f, -0.40f}, {0,0,0,1}, 0.f, 1.f));
    }
    // Crouch to 1.04 m (<= 1.15 m)
    sim.step(dt, headAt({0.f, 1.04f, 0.f}),
             handAt({-0.25f, 0.85f, -0.40f}, {0,0,0,1}, 0.f, 1.f),
             handAt({ 0.25f, 0.85f, -0.40f}, {0,0,0,1}, 0.f, 1.f));
    CHECK(sim.locomotion.crouched);
    CHECK(sim.focusWindowActive());
    CHECK(sim.focus_triggers == 2);
}

// ---------------------------------------------------------------------------
// Test 4: Anatomical Weak-Point Finishers Across All 4 Weapon Classes
// ---------------------------------------------------------------------------
void testAllFourWeakPointFinishers() {
    const float dt = 1.0f / 90.0f;
    const auto head = headAt();

    // 4A. Sword Axial Thrust (>= 9.5 cm) -> SwordAxialThrust
    {
        GrandSynthesisSim sim;
        CHECK(sim.reset(makeRoom(), makeStage()));
        sim.equipWeapon(hands::Side::Right, 0); // Hourhand Rapier
        sim.residents[0].weak_point.expose(sim.residents[0].pos, 3.0f, true, false);
        sim.step(dt, head, handAt({-0.25f, 1.25f, -0.35f}), handAt({0.20f, 1.25f, -0.20f}));
        sim.q3.haptics.clear();
        for (int i = 1; i <= 8 && sim.weak_point_finishers == 0; ++i) {
            const float z = -0.20f - 0.020f * static_cast<float>(i); // 16 cm axial thrust forward (-Z)
            sim.step(dt, head, handAt({-0.25f, 1.25f, -0.35f}), handAt({0.20f, 1.25f, z}));
        }
        CHECK(sim.weak_point_finishers == 1);
        CHECK(sim.last_finisher == FinisherKind::SwordAxialThrust);
        CHECK(sim.q3.haptics.hasTag("limb_sever"));
        CHECK(sim.hitstop_s >= kHitstopDurationS - 1e-4f);
    }

    // 4B. Pistol Ivory Riposte (bolt-catch 0-cost Free Riposte) -> PistolIvoryRiposte
    {
        GrandSynthesisSim sim;
        CHECK(sim.reset(makeRoom(), makeStage()));
        sim.equipWeapon(hands::Side::Left, 15); // Azimuth Palm (5-rd)
        sim.residents[0].weak_point.expose(sim.residents[0].pos, 3.0f, true, false);
        sim.pistols[0].grantBoltCatchRiposte(vesper::Ammo::Aether);
        const int rounds_before = sim.pistols[0].loadedCount();
        sim.step(dt, head, handAt({0.f, 1.32f, -0.40f}, {0,0,0,1}, 0.f, 1.f), handAt({0.3f, 1.2f, -0.3f}));
        sim.step(dt, head, handAt({0.f, 1.32f, -0.40f}, {0,0,0,1}, 1.f, 1.f), handAt({0.3f, 1.2f, -0.3f}));
        CHECK(sim.weak_point_finishers == 1);
        CHECK(sim.last_finisher == FinisherKind::PistolIvoryRiposte);
        CHECK(sim.pistol_free_ripostes == 1);
        CHECK(sim.pistols[0].loadedCount() == rounds_before); // 0 rounds consumed!
    }

    // 4C. Polearm Braced Fluid Cut -> PolearmFluidCut
    {
        GrandSynthesisSim sim;
        CHECK(sim.reset(makeRoom(), makeStage()));
        sim.equipWeapon(hands::Side::Right, 10); // Sunken Abbot
        sim.residents[0].weak_point.expose(sim.residents[0].pos, 3.0f, true, false);
        // Braced 2H linear diagonal cut (not spinning)
        sim.step(dt, head, handAt({-0.20f, 1.25f, -0.55f}, {0,0,0,1}, 0.f, 1.f),
                           handAt({-0.20f, 1.25f, -0.25f}, {0,0,0,1}, 0.f, 1.f));
        for (int i = 1; i <= 12; ++i) {
            const float x = -0.20f + 0.032f * static_cast<float>(i);
            sim.step(dt, head, handAt({x, 1.25f, -0.55f}, {0,0,0,1}, 0.f, 1.f),
                               handAt({x, 1.25f, -0.25f}, {0,0,0,1}, 0.f, 1.f));
        }
        CHECK(sim.weak_point_finishers == 1);
        CHECK(sim.last_finisher == FinisherKind::PolearmFluidCut);
    }

    // 4D. Lever Rifle Braced Choir Lance -> RifleChoirLance
    {
        GrandSynthesisSim sim;
        CHECK(sim.reset(makeRoom(), makeStage()));
        sim.equipWeapon(hands::Side::Right, 23); // Triune Projector
        sim.residents[0].weak_point.expose(sim.residents[0].pos, 3.0f, true, false);
        sim.step(dt, head, handAt({0.f, 1.32f, -0.68f}, {0,0,0,1}, 0.f, 1.f),
                           handAt({0.f, 1.32f, -0.32f}, {0,0,0,1}, 0.f, 1.f));
        CHECK(sim.q3.twoHandedBraced());
        sim.step(dt, head, handAt({0.f, 1.32f, -0.68f}, {0,0,0,1}, 0.f, 1.f),
                           handAt({0.f, 1.32f, -0.32f}, {0,0,0,1}, 1.f, 1.f));
        CHECK(sim.weak_point_finishers == 1);
        CHECK(sim.last_finisher == FinisherKind::RifleChoirLance);
    }
}

// ---------------------------------------------------------------------------
// Test 5: Quest 3 Controls (A/X 5 Ammo Cycle, B/Y Cylinder Latch) & STAGE frameChange() Invariance
// ---------------------------------------------------------------------------
void testQuest3ControlsAndStageInvariance() {
    GrandSynthesisSim sim;
    CHECK(sim.reset(makeRoom(), makeStage()));
    const float dt = 1.0f / 90.0f;
    const auto head = headAt();

    // A) A/X cycles all 5 vesper::Ammo types cleanly
    CHECK(sim.selected_ammo == vesper::Ammo::Plain);
    const vesper::Ammo expected[5] = {
        vesper::Ammo::Heavy, vesper::Ammo::Cinder, vesper::Ammo::Bile,
        vesper::Ammo::Aether, vesper::Ammo::Plain
    };
    for (int i = 0; i < 5; ++i) {
        sim.step(dt, head, handAt({-0.25f, 1.25f, -0.45f}),
                           handAt({ 0.25f, 1.25f, -0.45f}, {0,0,0,1}, 0.f, 1.f, false, false));
        sim.step(dt, head, handAt({-0.25f, 1.25f, -0.45f}),
                           handAt({ 0.25f, 1.25f, -0.45f}, {0,0,0,1}, 0.f, 1.f, true, false));
        CHECK(sim.selected_ammo == expected[i]);
    }

    // B) STAGE frameChange() invariance: translate STAGE by 4.0 m -> 0.0 m/s false velocity!
    sim.step(dt, head, handAt({-0.25f, 1.25f, -0.45f}), handAt({0.25f, 1.25f, -0.45f}));
    const vesper::hands::Pose moved_stage{{4.0f, 0.f, -2.0f}, {0, 0, 0, 1}};
    sim.stepWithStagePose(dt, moved_stage, head,
                          handAt({-0.25f, 1.25f, -0.45f}), handAt({0.25f, 1.25f, -0.45f}));
    CHECK(sim.q3.combinedMotionSpeed() < 1e-4f);
    CHECK(!sim.q3.right().cut_qualified);
    CHECK(!sim.q3.right().thrust_qualified);

    // Return STAGE to anchor -> 0.0 m drift
    const auto back_delta = sim.locomotion.returnToStageAnchor();
    (void)back_delta;
    CHECK(sim.locomotion.anchorDriftMeters() < 1e-5f);
}

// ---------------------------------------------------------------------------
// Test 6: Strict 4-Class Vesper Weapon Rules Across ALL 24/24 kRoster24 Weapons
// ---------------------------------------------------------------------------
void testAll24RosterWeapons() {
    const float dt = 1.0f / 90.0f;
    const auto head = headAt();

    int verified_swords = 0;
    int verified_polearms = 0;
    int verified_pistols = 0;
    int verified_rifles = 0;

    for (size_t i = 0; i < kRosterCount; ++i) {
        const auto& spec = kRoster24[i];

        if (spec.weapon_class == WeaponClass::Sword) {
            GrandSynthesisSim sim;
            CHECK(sim.reset(makeRoom(), makeStage()));
            sim.equipWeapon(hands::Side::Right, static_cast<int>(i));
            sim.residents[0].hp = 300.f;
            sim.residents[0].max_hp = 300.f;

            // 1. Wrist-waggle / oscillation must deal 0 HP
            sim.step(dt, head, handAt({-0.3f, 1.2f, -0.4f}), handAt({0.20f, 1.25f, -0.40f}));
            for (int f = 0; f < 10; ++f) {
                const float x = (f % 2 == 0) ? 0.26f : 0.14f;
                sim.step(dt, head, handAt({-0.3f, 1.2f, -0.4f}), handAt({x, 1.25f, -0.40f}));
            }
            CHECK(sim.residents[0].hp == 300.f);

            // 2. Deliberate coherent cut (>= 95 ms, >= min_cut_travel_m) deals damage
            sim.step(dt, head, handAt({-0.3f, 1.2f, -0.4f}), handAt({-0.10f, 1.25f, -0.40f}));
            for (int f = 1; f <= 12; ++f) {
                const float x = -0.10f + 0.030f * static_cast<float>(f);
                sim.step(dt, head, handAt({-0.3f, 1.2f, -0.4f}), handAt({x, 1.25f, -0.40f}));
            }
            CHECK(sim.residents[0].hp < 300.f);
            ++verified_swords;
        } else if (spec.weapon_class == WeaponClass::Pistol) {
            GrandSynthesisSim sim;
            CHECK(sim.reset(makeRoom(), makeStage()));
            sim.equipWeapon(hands::Side::Left, static_cast<int>(i));
            auto& p = sim.pistols[0];
            CHECK(p.capacity == static_cast<int>(spec.capacity));
            CHECK(p.loadedCount() == static_cast<int>(spec.capacity));

            // Fire 1 round
            sim.step(dt, head, handAt({0.f, 1.20f, -0.45f}, {0,0,0,1}, 0.f, 1.f), handAt({0.3f, 1.2f, -0.4f}));
            sim.step(dt, head, handAt({0.f, 1.20f, -0.45f}, {0,0,0,1}, 1.f, 1.f), handAt({0.3f, 1.2f, -0.4f}));
            CHECK(p.loadedCount() == static_cast<int>(spec.capacity) - 1);

            // Open cylinder via Y (btn_secondary, away from holsters) -> preserves remaining rounds!
            sim.step(dt, head, handAt({0.f, 1.45f, -0.50f}, {0,0,0,1}, 0.f, 1.f, false, false),
                               handAt({0.3f, 1.2f, -0.4f}));
            sim.step(dt, head, handAt({0.f, 1.45f, -0.50f}, {0,0,0,1}, 0.f, 1.f, false, true),
                               handAt({0.3f, 1.2f, -0.4f}));
            CHECK(p.cylinder_open);
            CHECK(p.loadedCount() == static_cast<int>(spec.capacity) - 1);

            // Load 1 round and close via Y
            CHECK(sim.loadPistolRound(hands::Side::Left));
            CHECK(p.loadedCount() == static_cast<int>(spec.capacity));
            sim.step(dt, head, handAt({0.f, 1.45f, -0.50f}, {0,0,0,1}, 0.f, 1.f, false, false),
                               handAt({0.3f, 1.2f, -0.4f}));
            sim.step(dt, head, handAt({0.f, 1.45f, -0.50f}, {0,0,0,1}, 0.f, 1.f, false, true),
                               handAt({0.3f, 1.2f, -0.4f}));
            CHECK(!p.cylinder_open);

            // Bolt-catch -> 0-cost Free Riposte preserves exact cylinder count
            sim.spawnVolleyBolt(ResidentSlot::FlankerR, iron::Vec3{0.f, 1.25f, -0.45f}, 6.f, vesper::Ammo::Aether, true);
            for (int f = 0; f < 45 && !p.free_riposte_ready; ++f) {
                sim.step(dt, head, handAt({0.f, 1.25f, -0.45f}, {0,0,0,1}, 0.f, 1.f),
                                   handAt({0.3f, 1.2f, -0.4f}));
            }
            CHECK(p.free_riposte_ready);
            const int before_riposte = p.loadedCount();
            sim.step(dt, head, handAt({0.f, 1.25f, -0.45f}, {0,0,0,1}, 1.f, 1.f),
                               handAt({0.3f, 1.2f, -0.4f}));
            CHECK(!p.free_riposte_ready);
            CHECK(p.loadedCount() == before_riposte);
            ++verified_pistols;
        } else if (spec.weapon_class == WeaponClass::Polearm) {
            GrandSynthesisSim sim;
            CHECK(sim.reset(makeRoom(), makeStage()));
            sim.equipWeapon(hands::Side::Right, static_cast<int>(i));
            sim.residents[0].hp = 300.f;
            sim.residents[0].max_hp = 300.f;
            sim.residents[0].guard = 100.f;

            // 1. Unbraced (left grip == 0) -> strictly 0 HP & 0 guard
            sim.step(dt, head, handAt({-0.25f, 1.25f, -0.55f}, {0,0,0,1}, 0.f, 0.f),
                               handAt({-0.25f, 1.25f, -0.25f}, {0,0,0,1}, 0.f, 1.f));
            for (int f = 1; f <= 12; ++f) {
                const float x = -0.25f + 0.035f * static_cast<float>(f);
                sim.step(dt, head, handAt({x, 1.25f, -0.55f}, {0,0,0,1}, 0.f, 0.f),
                                   handAt({x, 1.25f, -0.25f}, {0,0,0,1}, 0.f, 1.f));
            }
            CHECK(!sim.q3.twoHandedBraced());
            CHECK(sim.residents[0].hp == 300.f);
            CHECK(sim.residents[0].guard == 100.f);

            // 2. Braced Mode 1: Fluid Cut deals HP + guard
            sim.step(dt, head, handAt({-0.25f, 1.25f, -0.55f}, {0,0,0,1}, 0.f, 1.f),
                               handAt({-0.25f, 1.25f, -0.25f}, {0,0,0,1}, 0.f, 1.f));
            for (int f = 1; f <= 12; ++f) {
                const float x = -0.25f + 0.035f * static_cast<float>(f);
                sim.step(dt, head, handAt({x, 1.25f, -0.55f}, {0,0,0,1}, 0.f, 1.f),
                                   handAt({x, 1.25f, -0.25f}, {0,0,0,1}, 0.f, 1.f));
            }
            CHECK(sim.q3.twoHandedBraced());
            CHECK(sim.polearm_fluid_cuts >= 1);
            CHECK(sim.residents[0].hp < 300.f);

            // 3. Braced Mode 2: Overhead Guard Sweep -> strictly 0.0 HP & heavy guard shatter!
            const float hp_before_sweep = sim.residents[0].hp;
            sim.residents[0].guard = 100.f;
            sim.residents[0].guard_broken = false;
            const iron::Vec3 oh_center{0.f, 1.72f, -0.35f};
            for (int f = 0; f < 40 && sim.polearm_guard_sweeps == 0; ++f) {
                const float a = 0.22f * static_cast<float>(f);
                const iron::Vec3 d{0.22f * std::cos(a), 0.f, 0.22f * std::sin(a)};
                sim.step(dt, head, handAt(oh_center + d, {0,0,0,1}, 0.f, 1.f),
                                   handAt(oh_center - d, {0,0,0,1}, 0.f, 1.f));
            }
            CHECK(sim.polearm_guard_sweeps >= 1);
            CHECK(std::abs(sim.residents[0].hp - hp_before_sweep) < 1e-4f); // STRICT 0.0 HP!
            CHECK(sim.residents[0].guard < 100.f);

            // 4. Braced Mode 3: Front Pinwheel Spin -> intercepts projectile ONLY (0 HP / 0 guard to enemies)
            GrandSynthesisSim sim_spin;
            CHECK(sim_spin.reset(makeRoom(), makeStage()));
            sim_spin.equipWeapon(hands::Side::Right, static_cast<int>(i));
            const float hp_spin0 = sim_spin.residents[0].hp;
            const float gd_spin0 = sim_spin.residents[0].guard;
            const iron::Vec3 f_center{0.f, 1.35f, -0.45f};
            // Wind up front pinwheel until PolearmSpin::shield is active
            int step_k = 0;
            for (; step_k < 30 && !sim_spin.polearm_spin.shield; ++step_k) {
                const float a = 0.22f * static_cast<float>(step_k);
                const iron::Vec3 d{0.20f * std::cos(a), 0.20f * std::sin(a), 0.f};
                sim_spin.step(dt, head, handAt(f_center + d, {0,0,0,1}, 0.f, 1.f),
                                        handAt(f_center - d, {0,0,0,1}, 0.f, 1.f));
            }
            CHECK(sim_spin.polearm_spin.shield);
            sim_spin.spawnVolleyBolt(ResidentSlot::Lead, f_center, 8.f, vesper::Ammo::Cinder, false);
            for (int f = 0; f < 30 && sim_spin.polearm_spin_deflects == 0; ++f, ++step_k) {
                const float a = 0.22f * static_cast<float>(step_k);
                const iron::Vec3 d{0.20f * std::cos(a), 0.20f * std::sin(a), 0.f};
                sim_spin.step(dt, head, handAt(f_center + d, {0,0,0,1}, 0.f, 1.f),
                                        handAt(f_center - d, {0,0,0,1}, 0.f, 1.f));
            }
            CHECK(sim_spin.polearm_spin_deflects == 1);
            CHECK(std::abs(sim_spin.residents[0].hp - hp_spin0) < 1e-4f);
            CHECK(std::abs(sim_spin.residents[0].guard - gd_spin0) < 1e-4f);
            ++verified_polearms;
        } else if (spec.weapon_class == WeaponClass::Rifle) {
            GrandSynthesisSim sim;
            CHECK(sim.reset(makeRoom(), makeStage()));
            sim.equipWeapon(hands::Side::Right, static_cast<int>(i));
            auto& r = sim.rifles[1]; // Right hand
            CHECK(r.capacity == static_cast<int>(spec.capacity));
            CHECK(r.totalRounds() == static_cast<int>(spec.capacity));

            // 1. Unbraced rifle refuses to fire
            sim.step(dt, head, handAt({0.f, 1.25f, -0.68f}, {0,0,0,1}, 0.f, 0.f),
                               handAt({0.f, 1.25f, -0.32f}, {0,0,0,1}, 0.f, 1.f));
            sim.step(dt, head, handAt({0.f, 1.25f, -0.68f}, {0,0,0,1}, 0.f, 0.f),
                               handAt({0.f, 1.25f, -0.32f}, {0,0,0,1}, 1.f, 1.f));
            CHECK(!sim.q3.twoHandedBraced());
            CHECK(sim.rifle_shots_fired == 0);
            CHECK(r.chambered.has_value());

            // 2. Foregrip-braced shot #1 empties chamber
            sim.step(dt, head, handAt({0.f, 1.25f, -0.68f}, {0,0,0,1}, 0.f, 1.f),
                               handAt({0.f, 1.25f, -0.32f}, {0,0,0,1}, 0.f, 1.f));
            CHECK(sim.q3.twoHandedBraced());
            sim.step(dt, head, handAt({0.f, 1.25f, -0.68f}, {0,0,0,1}, 0.f, 1.f),
                               handAt({0.f, 1.25f, -0.32f}, {0,0,0,1}, 1.f, 1.f));
            CHECK(sim.rifle_shots_fired == 1);
            CHECK(!r.chambered.has_value());

            // 3. Keep Trigger HELD and stroke down-and-back -> manual RifleLeverGesture chambers round + locks release gate!
            sim.q3.haptics.clear();
            const float ys[9] = {1.25f, 1.21f, 1.17f, 1.14f, 1.14f, 1.18f, 1.22f, 1.24f, 1.25f};
            for (float y : ys) {
                sim.step(dt, head, handAt({0.f, 1.25f, -0.68f}, {0,0,0,1}, 0.f, 1.f),
                                   handAt({0.f, y,     -0.32f}, {0,0,0,1}, 1.f, 1.f));
            }
            CHECK(sim.rifle_lever_cycles == 1);
            CHECK(r.chambered.has_value());
            CHECK(r.release_gate_locked);
            CHECK(sim.q3.haptics.hasTag(hands::Side::Right, "lever_snap"));

            // 4. Strict Release Gate: while Trigger stays held, shot #2 MUST NOT fire
            sim.step(dt, head, handAt({0.f, 1.25f, -0.68f}, {0,0,0,1}, 0.f, 1.f),
                               handAt({0.f, 1.25f, -0.32f}, {0,0,0,1}, 1.f, 1.f));
            CHECK(sim.rifle_shots_fired == 1);
            CHECK(sim.rifle_gate_rejects >= 1);

            // 5. Release Trigger -> gate unlocks -> fresh Trigger pull fires shot #2!
            sim.step(dt, head, handAt({0.f, 1.25f, -0.68f}, {0,0,0,1}, 0.f, 1.f),
                               handAt({0.f, 1.25f, -0.32f}, {0,0,0,1}, 0.f, 1.f));
            CHECK(!r.release_gate_locked);
            sim.step(dt, head, handAt({0.f, 1.25f, -0.68f}, {0,0,0,1}, 0.f, 1.f),
                               handAt({0.f, 1.25f, -0.32f}, {0,0,0,1}, 1.f, 1.f));
            CHECK(sim.rifle_shots_fired == 2);
            ++verified_rifles;
        }
    }

    CHECK(verified_swords == 6);
    CHECK(verified_polearms == 6);
    CHECK(verified_pistols == 6);
    CHECK(verified_rifles == 6);
}

} // namespace

int main() {
    testDefenseAndPerfectParry();
    testBloodIsFuelAndFlowRank();
    testFocusWindowAnd3DRunes();
    testAllFourWeakPointFinishers();
    testQuest3ControlsAndStageInvariance();
    testAll24RosterWeapons();

    std::cout << "[PASS] Iteration 12 (Vesper Grand Synthesis): "
              << g_checks << " checks passed (24/24 kRoster24 verified, "
              << "Quest 3 Touch Plus + clearWalkingRoom + Focus Window + 3D Runes + "
              << "Blood-is-Fuel + D->SSS Flow + Weak-Point Finishers).\n";
    return 0;
}
