// Deterministic unit test suite for Iteration 08 — Ossuary Ballistics & Cover Peek.
#include "sim.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <set>

using namespace vesper::vr::combat_iter;
using namespace vesper::vr::combat_iter::iter08;

namespace {

vesper::vr::PhysicalRoom makeRoom() {
    vesper::vr::PhysicalRoom room{};
    room.floor = {{-2.0f, 0.f, -2.0f}, {2.0f, 0.f, -2.0f}, {2.0f, 0.f, 2.0f}, {-2.0f, 0.f, 2.0f}};
    return room;
}

iron::Quaternion lookAtDir(iron::Vec3 dir) {
    dir = iron::unit(dir, {0.f, 0.f, -1.f});
    const float yaw = std::atan2(-dir.x, -dir.z);
    const float horiz = std::hypot(dir.x, dir.z);
    const float pitch = std::atan2(dir.y, horiz);
    return iron::normalized(iron::compose(iron::angles(yaw), vesper::hands::axisAngle({1.f, 0.f, 0.f}, pitch)));
}

void assertNear(float a, float b, float eps, const char* msg) {
    if (std::abs(a - b) > eps) {
        std::fprintf(stderr, "FAIL %s: got %.5f expected %.5f (eps %.5f)\n", msg, a, b, eps);
        std::abort();
    }
}

void assertTrue(bool cond, const char* msg) {
    if (!cond) {
        std::fprintf(stderr, "FAIL: %s\n", msg);
        std::abort();
    }
}

// ---------------------------------------------------------------------------
// 1. 6DoF Iron-Sight Alignment & Weak-Point / Headshot Crits (2.0x)
// ---------------------------------------------------------------------------
void testSightAlignmentAndHeadshotCrit() {
    OssuaryBallisticsSim sim;
    assertTrue(sim.reset(makeRoom(), {3.2f, 3.2f}), "reset");
    sim.enemies[0].shield = 0.f;
    sim.enemies[0].armor = 0.f;
    sim.equipWeapon(vesper::hands::Side::Right, 12); // baroness_glass (base 24 dmg)

    // Step out of cover so we don't mix +PEEK CRIT with pure sight crit test
    const float dt = 1.f / 90.f;
    vesper::hands::Pose head{{0.24f, 1.66f, 0.f}, {0, 0, 0, 1}};
    quest3::TouchPlusInput left{};
    left.pose = {{-0.15f, 1.35f, -0.35f}, {0, 0, 0, 1}};
    quest3::TouchPlusInput right{};
    const iron::Vec3 wp = sim.enemies[0].weakpointPos();
    const iron::Vec3 aim_pos{0.24f, 1.60f, -0.32f};
    right.pose = {aim_pos, lookAtDir(wp - aim_pos)};
    right.grip = 1.f;

    // Wait out peek_crit window (1.40s) so we isolate pure weak-point 2.0x crit
    for (int i = 0; i < 150; ++i) sim.step(dt, head, left, right);
    assertTrue(!sim.cover.peek_crit_ready, "peek crit expired for isolated sight test");
    assertTrue(sim.sight[1].sight_error_deg <= 4.5f, "crisp sight alignment <= 4.5 deg");
    assertTrue(sim.sight[1].weakpoint_locked, "weakpoint locked");

    const float hp_before_crit = sim.enemies[0].hp;
    right.trigger = 1.f;
    sim.step(dt, head, left, right);
    right.trigger = 0.f;
    for (int i = 0; i < 30; ++i) sim.step(dt, head, left, right);

    const float crit_dmg = hp_before_crit - sim.enemies[0].hp;
    assertNear(crit_dmg, 48.0f, 0.5f, "2.0x headshot weakpoint crit damage");
    assertTrue(sim.stats.weakpoint_crits == 1, "weakpoint crit counted");

    // Now aim off-axis (15 deg off weakpoint, still hits torso) -> 1.0x non-crit
    for (int i = 0; i < 90; ++i) sim.step(dt, head, left, right); // let recoil bloom decay
    const iron::Vec3 torso = sim.enemies[0].torsoPos();
    right.pose = {{0.24f, 1.25f, -0.32f}, lookAtDir(torso - iron::Vec3{0.24f, 1.25f, -0.32f})};
    sim.step(dt, head, left, right);
    assertTrue(sim.sight[1].sight_error_deg > 4.5f, "misaligned sight > 4.5 deg");
    assertTrue(!sim.sight[1].weakpoint_locked, "weakpoint not locked");

    const float hp_before_body = sim.enemies[0].hp;
    right.trigger = 1.f;
    sim.step(dt, head, left, right);
    right.trigger = 0.f;
    for (int i = 0; i < 30; ++i) sim.step(dt, head, left, right);

    const float body_dmg = hp_before_body - sim.enemies[0].hp;
    assertNear(body_dmg, 24.0f, 0.5f, "1.0x standard body shot damage");
    std::printf("[PASS] 6DoF iron-sight alignment (<= 4.5 deg) & 2.0x weak-point crit\n");
}

// ---------------------------------------------------------------------------
// 2. 2H Foregrip Bracing (0.35x Recoil) & Piercing Choir Lances
// ---------------------------------------------------------------------------
void testLeverRifleBraceRecoilAndChoirLancePierce() {
    OssuaryBallisticsSim sim;
    assertTrue(sim.reset(makeRoom(), {3.2f, 3.2f}), "reset");
    sim.equipWeapon(vesper::hands::Side::Right, 21); // dolmen_oracle (pierce 3 when braced)
    sim.equipWeapon(vesper::hands::Side::Left, -1);

    // Line up enemies 0 and 1 along the -Z firing lane
    sim.enemies[0].pos = {0.24f, 0.f, -3.5f};
    sim.enemies[0].shield = 0.f;
    sim.enemies[0].armor = 0.f;
    sim.enemies[1].pos = {0.24f, 0.f, -5.0f};
    sim.enemies[1].armor = 0.f;

    const float dt = 1.f / 90.f;
    vesper::hands::Pose head{{0.24f, 1.66f, 0.f}, {0, 0, 0, 1}};
    quest3::TouchPlusInput left{}, right{};
    const iron::Vec3 aim_pos{0.24f, 1.54f, -0.30f};
    const iron::Quaternion aim_q = lookAtDir(sim.enemies[0].weakpointPos() - aim_pos);

    // First shot: UNBRACED (left grip = 0)
    left.pose = {{-0.20f, 1.25f, -0.35f}, {0, 0, 0, 1}};
    left.grip = 0.f;
    right.pose = {aim_pos, aim_q};
    right.grip = 1.f;
    for (int i = 0; i < 150; ++i) sim.step(dt, head, left, right);
    assertTrue(!sim.q3.twoHandedBraced(), "unbraced before foregrip");

    right.trigger = 1.f;
    sim.step(dt, head, left, right);
    const float unbraced_recoil = sim.recoil_bloom_deg[1];
    right.trigger = 0.f;
    for (int i = 0; i < 20; ++i) sim.step(dt, head, left, right);
    // Unbraced should NOT pierce enemy 1
    assertNear(sim.enemies[1].hp, sim.enemies[1].max_hp, 0.01f, "unbraced shot does not pierce enemy 1");

    // Re-equip fresh chamber and test BRACED (both Grip held, 0.36 m foregrip spacing)
    sim.equipWeapon(vesper::hands::Side::Right, 21);
    sim.enemies[0].hp = sim.enemies[0].max_hp;
    sim.enemies[1].hp = sim.enemies[1].max_hp;
    sim.q3.haptics.clear();

    left.pose = {{0.24f, 1.54f, -0.66f}, aim_q};
    left.grip = 1.f;
    right.pose = {aim_pos, aim_q};
    right.grip = 1.f;
    for (int i = 0; i < 10; ++i) sim.step(dt, head, left, right);
    assertTrue(sim.q3.twoHandedBraced(), "2H foregrip braced active");
    assertTrue(sim.q3.haptics.hasTag("brace_snap"), "brace_snap haptic fired");

    right.trigger = 1.f;
    sim.step(dt, head, left, right);
    const float braced_recoil = sim.recoil_bloom_deg[1];
    right.trigger = 0.f;
    for (int i = 0; i < 25; ++i) sim.step(dt, head, left, right);

    assertNear(braced_recoil / unbraced_recoil, 0.35f, 0.02f, "braced recoil is 0.35x unbraced");
    assertTrue(sim.enemies[0].hp < sim.enemies[0].max_hp, "choir lance hit enemy 0");
    assertTrue(sim.enemies[1].hp < sim.enemies[1].max_hp, "choir lance pierced into enemy 1");
    assertTrue(sim.stats.choir_lance_pierces >= 1, "choir lance pierce recorded");
    std::printf("[PASS] 2H foregrip bracing (0.35x recoil) & piercing Choir Lance\n");
}

// ---------------------------------------------------------------------------
// 3. Tactile Pistol Cylinder Reload (4/5/6/8/10/12 capacities, B/Y & Flick)
// ---------------------------------------------------------------------------
void testPistolCylinderReloadAllSixCapacities() {
    OssuaryBallisticsSim sim;
    assertTrue(sim.reset(makeRoom(), {3.2f, 3.2f}), "reset");
    const float dt = 1.f / 90.f;
    vesper::hands::Pose head{{0.f, 1.66f, 0.f}, {0, 0, 0, 1}};
    quest3::TouchPlusInput left{}, right{};
    left.pose = {{-0.22f, 1.30f, -0.30f}, {0, 0, 0, 1}};
    right.pose = {{0.22f, 1.35f, -0.35f}, {0, 0, 0, 1}};
    right.grip = 1.f;

    std::set<int> seen_caps;
    for (size_t idx : weaponIndicesByClass(WeaponClass::Pistol)) {
        sim.equipWeapon(vesper::hands::Side::Right, static_cast<int>(idx));
        const int cap = kRoster24[idx].capacity;
        seen_caps.insert(cap);
        assertTrue(sim.pistols[1].capacity == cap, "pistol capacity matches roster");
        assertTrue(sim.pistols[1].loadedCount() == cap, "pistol starts full");

        // Fire 2 rounds
        for (int s = 0; s < 2; ++s) {
            right.trigger = 0.f;
            sim.step(dt, head, left, right);
            right.trigger = 1.f;
            sim.step(dt, head, left, right);
        }
        right.trigger = 0.f;
        sim.step(dt, head, left, right);
        assertTrue(sim.pistols[1].loadedCount() == cap - 2, "2 rounds fired");

        // Open cylinder via B/Y latch (btn_secondary) -> must preserve loaded rounds!
        sim.q3.haptics.clear();
        right.btn_secondary = true;
        sim.step(dt, head, left, right);
        right.btn_secondary = false;
        sim.step(dt, head, left, right);
        assertTrue(sim.pistols[1].cylinder_open, "cylinder opened via B/Y");
        assertTrue(sim.pistols[1].loadedCount() == cap - 2, "loaded rounds preserved on open");
        assertTrue(sim.q3.haptics.hasTag("cylinder_click"), "cylinder_click haptic on open");

        // Physical off-hand round insertion from hip ammo pouch
        sim.q3.haptics.clear();
        left.pose.p = sim.hipAmmoPouchWorldPos(vesper::hands::Side::Left);
        left.grip = 1.f;
        sim.step(dt, head, left, right);
        assertTrue(sim.ammo_pouch_holding_round[0], "off-hand grabbed round from hip pouch");
        left.pose.p = right.pose.p; // bring round to open cylinder
        sim.step(dt, head, left, right);
        left.grip = 0.f;
        assertTrue(sim.pistols[1].loadedCount() == cap - 1, "1 round inserted into cylinder");
        assertTrue(sim.q3.haptics.hasTag("cylinder_click"), "cylinder_click haptic on insert");

        // Close cylinder via sideways weapon-hand flick
        right.pose.p = {0.22f, 1.35f, -0.35f};
        sim.step(dt, head, left, right);
        right.pose.p = {0.25f, 1.35f, -0.35f}; // 0.03 m / (1/90s) = 2.7 m/s lateral flick
        sim.step(dt, head, left, right);
        assertTrue(!sim.pistols[1].cylinder_open, "cylinder closed via sideways flick");
        assertTrue(sim.pistols[1].loadedCount() == cap - 1, "rounds preserved on close");
        right.pose.p = {0.22f, 1.35f, -0.35f};
        for (int k = 0; k < 30; ++k) sim.step(dt, head, left, right); // cooldown
    }

    const std::set<int> expected_caps{4, 5, 6, 8, 10, 12};
    assertTrue(seen_caps == expected_caps, "all 6 pistol capacities (4/5/6/8/10/12) verified");
    std::printf("[PASS] Pistol cylinder reload across 4/5/6/8/10/12 capacities (B/Y, flick, pouch)\n");
}

// ---------------------------------------------------------------------------
// 4. Lever Rifle Side-Port Load + RifleLeverGesture + Release Gate + +QUICK CYCLE
// ---------------------------------------------------------------------------
void testLeverRifleSidePortAndLeverGestureReleaseGate() {
    OssuaryBallisticsSim sim;
    assertTrue(sim.reset(makeRoom(), {3.2f, 3.2f}), "reset");
    sim.equipWeapon(vesper::hands::Side::Right, 19); // chimes_of_ice (cap 5, quick_cycle_window 1.25s)
    sim.equipWeapon(vesper::hands::Side::Left, -1);

    const float dt = 1.f / 90.f;
    vesper::hands::Pose head{{0.24f, 1.66f, 0.f}, {0, 0, 0, 1}};
    quest3::TouchPlusInput left{}, right{};
    const iron::Vec3 foregrip_pos{0.24f, 1.50f, -0.68f};
    const iron::Vec3 grip_pos{0.24f, 1.50f, -0.32f};
    left.pose = {foregrip_pos, {0, 0, 0, 1}};
    right.pose = {grip_pos, {0, 0, 0, 1}};
    left.grip = 1.f;
    right.grip = 1.f;

    // Step to establish brace and fire 1 round -> chamber becomes empty (4 in mag)
    for (int i = 0; i < 5; ++i) sim.step(dt, head, left, right);
    assertTrue(sim.q3.twoHandedBraced(), "rifle braced");
    right.trigger = 1.f;
    sim.step(dt, head, left, right);
    assertTrue(!sim.rifles[1].chamber.has_value(), "chamber empty after firing");
    assertTrue(sim.rifles[1].totalRounds() == 4, "4 rounds left in magazine");

    // Load 1 round at side port (unbraced off-hand load brings total back to 5)
    assertTrue(sim.loadRifleSidePort(vesper::hands::Side::Right, vesper::hands::Side::Left),
               "side-port single round load");
    assertTrue(sim.rifles[1].totalRounds() == 5, "total rounds 5 after side-port load");

    // Execute braced Trigger-held manual RifleLeverGesture (down-and-back stroke >= 0.08 m and return)
    sim.q3.haptics.clear();
    // Hold trigger continuously while moving weapon hand down (-Y) and back (+Z) then returning
    for (int i = 1; i <= 12; ++i) {
        const float f = static_cast<float>(i) / 12.f;
        right.pose.p = grip_pos + iron::Vec3{0.f, -0.11f * f, 0.11f * f};
        sim.step(dt, head, left, right);
    }
    for (int i = 1; i <= 12; ++i) {
        const float f = 1.f - static_cast<float>(i) / 12.f;
        right.pose.p = grip_pos + iron::Vec3{0.f, -0.11f * f, 0.11f * f};
        sim.step(dt, head, left, right);
    }

    assertTrue(sim.rifles[1].chamber.has_value(), "RifleLeverGesture chambered next round");
    assertTrue(sim.rifles[1].awaiting_trigger_release, "release gate active while trigger still held");
    assertTrue(sim.rifles[1].quick_cycle_primed, "+QUICK CYCLE primed");
    assertTrue(sim.q3.haptics.hasTag("lever_snap"), "lever_snap haptic fired");

    // Release trigger to clear release gate, then pull fresh trigger edge -> fires with +QUICK CYCLE
    const int shots_before = sim.stats.shots_fired;
    right.trigger = 0.f;
    sim.step(dt, head, left, right);
    assertTrue(!sim.rifles[1].awaiting_trigger_release, "release gate cleared on trigger release");
    right.trigger = 1.f;
    sim.step(dt, head, left, right);
    assertTrue(sim.stats.shots_fired == shots_before + 1, "rifle fired after release gate");
    assertTrue(!sim.rifles[1].quick_cycle_primed, "+QUICK CYCLE consumed on shot");
    std::printf("[PASS] Lever Rifle side-port load, RifleLeverGesture, release gate & +QUICK CYCLE\n");
}

// ---------------------------------------------------------------------------
// 5. A/X 5-Ammo Cycling & Distinct Combat Effects (Plain/Heavy/Cinder/Bile/Aether)
// ---------------------------------------------------------------------------
void testFiveAmmoCyclingAndEffects() {
    OssuaryBallisticsSim sim;
    assertTrue(sim.reset(makeRoom(), {3.2f, 3.2f}), "reset");
    const float dt = 1.f / 90.f;
    vesper::hands::Pose head{{0.24f, 1.66f, 0.f}, {0, 0, 0, 1}};
    quest3::TouchPlusInput left{}, right{};
    left.pose = {{-0.15f, 1.35f, -0.35f}, {0, 0, 0, 1}};
    right.pose = {{0.24f, 1.50f, -0.32f}, {0, 0, 0, 1}};
    right.grip = 1.f;

    // Verify A/X cycles through all 5 vesper::Ammo in order
    const std::array<vesper::Ammo, 5> expected{
        vesper::Ammo::Heavy, vesper::Ammo::Cinder, vesper::Ammo::Bile,
        vesper::Ammo::Aether, vesper::Ammo::Plain};
    for (auto want : expected) {
        right.btn_primary = true;
        sim.step(dt, head, left, right);
        right.btn_primary = false;
        sim.step(dt, head, left, right);
        assertTrue(sim.selected_ammo[1] == want, "A/X cycled ammo");
    }

    auto fireOneAt = [&](int enemy_id, vesper::Ammo ammo) -> float {
        sim.setAmmo(vesper::hands::Side::Right, ammo);
        sim.equipWeapon(vesper::hands::Side::Right, 12); // fresh cylinder with selected ammo
        const iron::Vec3 aim_p{0.24f, 1.25f, -0.32f};
        right.pose = {aim_p, lookAtDir(sim.enemies[static_cast<size_t>(enemy_id)].torsoPos() - aim_p)};
        // Expire peek crit
        for (int i = 0; i < 150; ++i) sim.step(dt, head, left, right);
        const float hp0 = sim.enemies[static_cast<size_t>(enemy_id)].hp;
        right.trigger = 1.f;
        sim.step(dt, head, left, right);
        right.trigger = 0.f;
        for (int i = 0; i < 30; ++i) sim.step(dt, head, left, right);
        return hp0 - sim.enemies[static_cast<size_t>(enemy_id)].hp;
    };

    // Heavy vs Plain on Armored Kiru Sentinel (armor = 0.55)
    const float plain_vs_armor = fireOneAt(1, vesper::Ammo::Plain);
    sim.enemies[1].hp = sim.enemies[1].max_hp;
    const float heavy_vs_armor = fireOneAt(1, vesper::Ammo::Heavy);
    assertTrue(heavy_vs_armor > plain_vs_armor * 2.0f, "Heavy armor-pierce vastly outperforms Plain");

    // Cinder incendiary DoT
    fireOneAt(2, vesper::Ammo::Cinder);
    assertTrue(sim.enemies[2].cinder_burn_s > 0.f, "Cinder ignited burn");
    for (int i = 0; i < 90; ++i) sim.step(dt, head, left, right);
    assertTrue(sim.stats.cinder_dot_damage >= 7.0f, "Cinder DoT ticked damage");

    // Bile acid-weaken (+30% incoming damage)
    sim.enemies[2].hp = sim.enemies[2].max_hp;
    sim.enemies[2].cinder_burn_s = 0.f;
    fireOneAt(2, vesper::Ammo::Bile);
    assertTrue(sim.enemies[2].bile_weaken_s > 0.f, "Bile weaken active");

    // Aether shield-strip on Reliquary Seraph (shield = 80, armor = 0.10 -> 21.6 * 2.5 = 54.0 stripped)
    const float sh0 = sim.enemies[0].shield;
    fireOneAt(0, vesper::Ammo::Aether);
    assertTrue(sh0 - sim.enemies[0].shield >= 50.f, "Aether stripped shield at 2.5x");
    assertTrue(sim.stats.aether_shield_stripped >= 50.f, "Aether strip stat recorded");
    std::printf("[PASS] A/X 5-ammo cycling (Plain/Heavy/Cinder/Bile/Aether) & elemental effects\n");
}

// ---------------------------------------------------------------------------
// 6. Pistol Interception-Reload -> Free Aimed Ivory Riposte
// ---------------------------------------------------------------------------
void testInterceptionReloadAndIvoryRiposte() {
    OssuaryBallisticsSim sim;
    assertTrue(sim.reset(makeRoom(), {3.2f, 3.2f}), "reset");
    sim.equipWeapon(vesper::hands::Side::Right, 12); // baroness_glass (6-rd)
    const float dt = 1.f / 90.f;
    vesper::hands::Pose head{{0.24f, 1.66f, 0.f}, {0, 0, 0, 1}};
    quest3::TouchPlusInput left{}, right{};
    left.pose = {{-0.15f, 1.35f, -0.35f}, {0, 0, 0, 1}};
    right.pose = {{0.24f, 1.50f, -0.40f}, lookAtDir(sim.enemies[0].weakpointPos() - iron::Vec3{0.24f, 1.50f, -0.40f})};
    right.grip = 1.f;

    // Fire 2 rounds -> 4/6 loaded
    for (int s = 0; s < 2; ++s) {
        right.trigger = 0.f;
        sim.step(dt, head, left, right);
        right.trigger = 1.f;
        sim.step(dt, head, left, right);
    }
    right.trigger = 0.f;
    sim.step(dt, head, left, right);
    assertTrue(sim.pistols[1].loadedCount() == 4, "4/6 rounds before interception");

    // Spawn marked catchable bolt directly toward the pistol's interception disk
    sim.q3.haptics.clear();
    sim.spawnSuppressionBolt(0, right.pose.p, 12.f, vesper::Ammo::Aether, true, 15.f);
    for (int i = 0; i < 45 && sim.stats.interception_reloads == 0; ++i) {
        sim.step(dt, head, left, right);
    }

    assertTrue(sim.stats.interception_reloads == 1, "marked bolt caught on interception disk");
    assertTrue(sim.pistols[1].loadedCount() == 5, "+1 round chambered on interception (5/6)");
    assertTrue(sim.pistols[1].riposte_primed, "Ivory Riposte primed");
    assertTrue(sim.q3.haptics.hasTag("bolt_catch"), "bolt_catch haptic emitted");

    // Fire free aimed Ivory Riposte -> must consume 0 cylinder rounds!
    right.trigger = 1.f;
    sim.step(dt, head, left, right);
    right.trigger = 0.f;
    assertTrue(sim.stats.ivory_ripostes_fired == 1, "Ivory Riposte fired");
    assertTrue(sim.pistols[1].loadedCount() == 5, "Ivory Riposte consumed 0 cylinder rounds");
    std::printf("[PASS] Pistol Interception-Reload (+1 round) & Free Ivory Riposte\n");
}

// ---------------------------------------------------------------------------
// 7. Real Playspace Cover-Peeking, Crouch Cover, +PEEK CRIT & frameChange()
// ---------------------------------------------------------------------------
void testRealPlayspaceCoverPeekSuppressionAndFrameChange() {
    static_assert(quest3::TouchPlusInput::kAllowStickLocomotion == false, "no stick locomotion");

    OssuaryBallisticsSim sim;
    assertTrue(sim.reset(makeRoom(), {3.2f, 3.2f}), "reset");
    assertTrue(sim.locomotion.has_clear_room, "clearWalkingRoom configured");

    const float dt = 1.f / 90.f;
    quest3::TouchPlusInput left{}, right{};
    left.pose = {{-0.18f, 1.30f, -0.30f}, {0, 0, 0, 1}};
    right.pose = {{0.18f, 1.35f, -0.35f}, {0, 0, 0, 1}};
    right.grip = 1.f;

    // A. Behind 2 m dungeon jamb (x = 0.0) -> suppression volley blocked for 0 damage
    vesper::hands::Pose head_jamb{{0.f, 1.66f, 0.f}, {0, 0, 0, 1}};
    sim.step(dt, head_jamb, left, right);
    assertTrue(sim.cover.in_cover && sim.cover.jamb_covered, "in jamb cover");
    sim.spawnSuppressionBolt(0, head_jamb.p, 14.f, vesper::Ammo::Plain, false, 20.f);
    for (int i = 0; i < 40; ++i) sim.step(dt, head_jamb, left, right);
    assertNear(sim.player_hp, 100.f, 0.01f, "0 damage taken in jamb cover");
    assertTrue(sim.stats.suppression_blocked_by_cover >= 1, "suppression blocked by jamb");

    // B. Physical crouch (<= 1.15 m) even while laterally stepped out -> low stone cover blocks volley
    vesper::hands::Pose head_crouch{{0.24f, 1.05f, 0.f}, {0, 0, 0, 1}};
    sim.step(dt, head_crouch, left, right);
    assertTrue(sim.locomotion.crouched && sim.cover.crouch_covered && sim.cover.in_cover, "in crouch cover");
    sim.spawnSuppressionBolt(0, head_crouch.p, 14.f, vesper::Ammo::Plain, false, 20.f);
    for (int i = 0; i < 40; ++i) sim.step(dt, head_crouch, left, right);
    assertNear(sim.player_hp, 100.f, 0.01f, "0 damage taken in crouch cover");
    assertTrue(sim.stats.suppression_blocked_by_cover >= 2, "suppression blocked by crouch cover");

    // C. Physical lateral peek-and-lean (>= 16 cm, standing) -> exits cover & grants +PEEK CRIT
    vesper::hands::Pose head_peek{{0.22f, 1.66f, 0.f}, {0, 0, 0, 1}};
    sim.step(dt, head_peek, left, right);
    assertTrue(!sim.cover.in_cover && sim.cover.peeking_out && sim.cover.peek_crit_ready,
               "lateral peek >= 16 cm arms +PEEK CRIT");
    right.trigger = 1.f;
    sim.step(dt, head_peek, left, right);
    right.trigger = 0.f;
    assertTrue(sim.stats.peek_crits == 1, "+PEEK CRIT awarded on peek shot");

    // D. frameChange() invariance: shift STAGE origin by (2.0, 0.0, -2.0) while hands stay still in STAGE
    const vesper::hands::Pose moved_stage{{2.0f, 0.f, -2.0f}, {0, 0, 0, 1}};
    sim.stepWithStagePose(dt, moved_stage, head_peek, left, right);
    assertTrue(sim.q3.right().speed_mps < 1e-4f, "frameChange produces zero false hand velocity");
    assertTrue(!sim.pistols[1].cylinder_open, "frameChange produces zero false cylinder flick");
    sim.locomotion.returnToStageAnchor();
    assertTrue(sim.locomotion.anchorDriftMeters() < 1e-6f, "zero anchor drift on return");
    std::printf("[PASS] Real playspace cover-peek, crouch cover, +PEEK CRIT & frameChange() invariance\n");
}

// ---------------------------------------------------------------------------
// 8. Close-Quarters Melee Utility (Swords + Polearm Strictly 2H 3-Mode)
// ---------------------------------------------------------------------------
void testCloseQuartersMeleeAndPolearmThreeModes() {
    OssuaryBallisticsSim sim;
    assertTrue(sim.reset(makeRoom(), {3.2f, 3.2f}), "reset");
    const float dt = 1.f / 90.f;
    vesper::hands::Pose head{{0.24f, 1.66f, 0.f}, {0, 0, 0, 1}}; // exposed in lane (not behind jamb)
    quest3::TouchPlusInput left{}, right{};

    // Bring Crest Stalker rusher into CQB range
    sim.enemies[2].pos = {0.24f, 0.f, -1.55f};
    sim.equipWeapon(vesper::hands::Side::Left, 3); // sainted_sabre

    // A. Sword deliberate rush slash (cut_qualified >= 95 ms, >= 13 cm coherent travel)
    const float rusher_hp0 = sim.enemies[2].hp;
    right.pose = {{0.45f, 1.30f, -0.35f}, {0, 0, 0, 1}};
    for (int i = 0; i <= 14; ++i) {
        const float f = static_cast<float>(i) / 14.f;
        left.pose = {{-0.08f + 0.48f * f, 1.35f, -0.45f}, {0, 0, 0, 1}};
        left.grip = 1.f;
        sim.step(dt, head, left, right);
    }
    assertTrue(sim.stats.sword_cuts >= 1 && sim.enemies[2].hp < rusher_hp0, "sword rush slash hit");

    // B. Sword marked bolt deflection
    sim.spawnSuppressionBolt(0, {0.24f, 1.35f, -0.45f}, 10.f, vesper::Ammo::Plain, true, 12.f);
    for (int i = 0; i < 45 && sim.stats.sword_deflects == 0; ++i) {
        const float f = static_cast<float>(i % 10) / 10.f;
        left.pose = {{0.09f + 0.30f * f, 1.35f, -0.45f}, {0, 0, 0, 1}};
        sim.step(dt, head, left, right);
    }
    assertTrue(sim.stats.sword_deflects >= 1, "sword deflected marked bolt");

    // C. Polearm Mode 2 (around-body/overhead PolearmSpin) -> STRICTLY 0.0 HP + guard shatter + knockback
    sim.projectiles.clear();
    sim.equipWeapon(vesper::hands::Side::Right, 10); // sunken_abbot
    sim.equipWeapon(vesper::hands::Side::Left, -1);
    sim.enemies[2].pos = {0.24f, 0.f, -1.65f};
    sim.enemies[2].hp = 90.f;
    sim.enemies[2].guard = 85.f;
    const float z_before = sim.enemies[2].pos.z;
    const float hp_before_spin = sim.enemies[2].hp;
    left.grip = 1.f;
    right.grip = 1.f;

    // Spin shaft horizontally overhead (> 4.7 rad) to trigger Mode 2 guard-shatter pulse
    for (int i = 0; i <= 60 && sim.stats.polearm_guard_shatters == 0; ++i) {
        const float ang = static_cast<float>(i) * 0.12f;
        const iron::Vec3 center{0.24f, 1.82f, -0.30f};
        const iron::Vec3 half{0.22f * std::cos(ang), 0.f, 0.22f * std::sin(ang)};
        right.pose = {center - half, {0, 0, 0, 1}};
        left.pose = {center + half, {0, 0, 0, 1}};
        sim.step(dt, head, left, right);
    }
    assertTrue(sim.stats.polearm_guard_shatters >= 1, "Mode 2 polearm guard-shatter triggered");
    assertNear(sim.enemies[2].hp, hp_before_spin, 1e-5f, "Mode 2 deals STRICTLY 0.0 HP");
    assertTrue(sim.enemies[2].guard < 85.f, "Mode 2 shattered rusher guard");
    assertTrue(sim.enemies[2].pos.z < z_before - 1.0f, "Mode 2 knocked rusher back to create firing space");

    // D. Polearm Mode 3 (front pinwheel PolearmSpin::shield) -> blocks suppression volley (0 HP / 0 guard to enemies)
    sim.equipWeapon(vesper::hands::Side::Right, 8); // mourning_oar
    const float e0_hp_before = sim.enemies[0].hp;
    const float e0_guard_before = sim.enemies[0].guard;
    for (int i = 0; i <= 30; ++i) {
        const float ang = static_cast<float>(i) * 0.12f;
        const iron::Vec3 center{0.24f, 1.45f, -0.45f};
        const iron::Vec3 half{0.22f * std::cos(ang), 0.22f * std::sin(ang), 0.f};
        right.pose = {center - half, {0, 0, 0, 1}};
        left.pose = {center + half, {0, 0, 0, 1}};
        sim.step(dt, head, left, right);
    }
    assertTrue(sim.polearm_spin.shield, "Mode 3 front pinwheel shield active");
    sim.spawnSuppressionBolt(0, {0.24f, 1.45f, -0.45f}, 14.f, vesper::Ammo::Plain, false, 16.f);
    for (int i = 0; i < 40 && sim.stats.polearm_spin_deflects == 0; ++i) {
        const float ang = static_cast<float>(31 + i) * 0.12f;
        const iron::Vec3 center{0.24f, 1.45f, -0.45f};
        const iron::Vec3 half{0.22f * std::cos(ang), 0.22f * std::sin(ang), 0.f};
        right.pose = {center - half, {0, 0, 0, 1}};
        left.pose = {center + half, {0, 0, 0, 1}};
        sim.step(dt, head, left, right);
    }
    assertTrue(sim.stats.polearm_spin_deflects >= 1, "Mode 3 pinwheel deflected suppression volley");
    assertNear(sim.enemies[0].hp, e0_hp_before, 1e-5f, "Mode 3 deals 0 HP to enemies");
    assertNear(sim.enemies[0].guard, e0_guard_before, 1e-5f, "Mode 3 deals 0 guard to enemies");

    // E. Polearm Mode 1 (braced fluid cut finisher) -> deals HP + guard damage
    sim.equipWeapon(vesper::hands::Side::Right, 10);
    sim.enemies[2].pos = {0.24f, 0.f, -1.65f};
    const float hp_before_cut = sim.enemies[2].hp;
    for (int i = 0; i <= 14; ++i) {
        const float f = static_cast<float>(i) / 14.f;
        const iron::Vec3 base{-0.10f + 0.55f * f, 1.38f, -0.42f};
        right.pose = {base, {0, 0, 0, 1}};
        left.pose = {base + iron::Vec3{0.f, 0.f, -0.35f}, {0, 0, 0, 1}};
        sim.step(dt, head, left, right);
    }
    assertTrue(sim.stats.polearm_fluid_cuts >= 1 && sim.enemies[2].hp < hp_before_cut,
               "Mode 1 braced polearm fluid cut dealt HP damage");
    std::printf("[PASS] CQB Sword slash/deflect & Polearm strictly 2H 3-mode (Mode 1/2/3)\n");
}

// ---------------------------------------------------------------------------
// 9. Full 24/24 kRoster24 Roster Exercise & Quest 3 Touch Plus Tracking
// ---------------------------------------------------------------------------
void testFull24WeaponRosterAndQuest3Tracking() {
    OssuaryBallisticsSim sim;
    assertTrue(sim.reset(makeRoom(), {3.2f, 3.2f}), "reset");
    const float dt = 1.f / 90.f;
    vesper::hands::Pose head{{0.24f, 1.66f, 0.f}, {0, 0, 0, 1}};
    quest3::TouchPlusInput left{}, right{};
    left.pose = {{-0.18f, 1.40f, -0.45f}, {0, 0, 0, 1}};
    right.pose = {{0.24f, 1.45f, -0.40f}, {0, 0, 0, 1}};
    left.grip = 1.f;
    right.grip = 1.f;

    int exercised = 0;
    for (size_t i = 0; i < kRosterCount; ++i) {
        const auto prof = ballisticProfileFor(i);
        assertTrue(prof.weapon_index == i, "profile index matches roster");
        assertTrue(!prof.fps_role.empty(), "profile fps_role non-empty");
        sim.equipWeapon(vesper::hands::Side::Right, static_cast<int>(i));
        if (isRanged(kRoster24[i].weapon_class)) {
            assertTrue(prof.muzzle_speed_mps > 0.f, "ranged muzzle speed > 0");
            if (kRoster24[i].weapon_class == WeaponClass::Rifle) {
                assertNear(prof.braced_recoil_scale, 0.35f, 1e-5f, "rifle braced recoil 0.35x");
                assertTrue(prof.braced_pierce_count >= 2, "rifle braced pierce >= 2");
            }
            right.trigger = 0.f;
            sim.step(dt, head, left, right);
            right.trigger = 1.f;
            sim.step(dt, head, left, right);
            right.trigger = 0.f;
        } else {
            sim.step(dt, head, left, right);
        }
        exercised++;
    }
    assertTrue(exercised == 24, "all 24/24 kRoster24 weapons exercised");

    // Quest 3 Optical -> IMU Grace -> Lost tracking & Ergonomic Holster Swap
    assertTrue(sim.q3.rightTracking().isOptical(), "right hand optical in front cone");
    right.pose.p = {0.24f, 1.45f, 0.50f}; // behind head (outside optical cone)
    sim.step(0.10f, head, left, right);
    assertTrue(sim.q3.rightTracking().isImuGrace(), "IMU grace within 0.35 s");
    sim.step(0.30f, head, left, right);
    assertTrue(sim.q3.rightTracking().isLost(), "tracking lost past 0.35 s");

    // Return to front optical holster & swap
    right.pose.p = sim.q3.holsterWorldPos(quest3::Q3HolsterSlot::RightHip);
    sim.step(dt, head, left, right);
    assertTrue(sim.q3.rightTracking().isOptical(), "recovered optical tracking at RightHip holster");
    sim.q3.haptics.clear();
    assertTrue(sim.q3.tryHolsterSwap(vesper::hands::Side::Right), "holster swap succeeded");
    assertTrue(sim.q3.haptics.hasTag("holster_swap"), "holster_swap haptic emitted");
    std::printf("[PASS] Full 24/24 kRoster24 roster & Quest 3 Touch Plus optical/IMU/holster\n");
}

} // namespace

int main() {
    testSightAlignmentAndHeadshotCrit();
    testLeverRifleBraceRecoilAndChoirLancePierce();
    testPistolCylinderReloadAllSixCapacities();
    testLeverRifleSidePortAndLeverGestureReleaseGate();
    testFiveAmmoCyclingAndEffects();
    testInterceptionReloadAndIvoryRiposte();
    testRealPlayspaceCoverPeekSuppressionAndFrameChange();
    testCloseQuartersMeleeAndPolearmThreeModes();
    testFull24WeaponRosterAndQuest3Tracking();
    std::printf("\nALL ITERATION 08 TESTS PASSED (9/9 suites, 24/24 roster weapons).\n");
    return 0;
}
