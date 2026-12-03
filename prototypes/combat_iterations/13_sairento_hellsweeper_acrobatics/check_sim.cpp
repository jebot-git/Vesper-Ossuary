// Verification suite for Iteration 13 — Vesper Valkyrie (Sairento VR x Hellsweeper VR)
#include "sim.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <set>

using namespace vesper;
using namespace vesper::vr;
using namespace vesper::vr::combat_iter;
using namespace vesper::vr::combat_iter::iter13;

namespace {

constexpr float kDt = 1.0f / 90.0f;

PhysicalRoom makeTestRoom() {
    PhysicalRoom room{};
    room.floor = {{-2.0f, 0.f, -2.0f}, {2.0f, 0.f, -2.0f}, {2.0f, 0.f, 2.0f}, {-2.0f, 0.f, 2.0f}};
    return room;
}

quest3::TouchPlusInput makeHand(iron::Vec3 p, float trigger = 0.f, float grip = 1.f,
                                bool btn_a = false, bool btn_b = false, bool stick_click = false,
                                iron::Quaternion q = {0, 0, 0, 1}) {
    quest3::TouchPlusInput in{};
    in.pose = {p, q};
    in.trigger = trigger;
    in.grip = grip;
    in.btn_primary = btn_a;
    in.btn_secondary = btn_b;
    in.thumbstick_click = stick_click;
    return in;
}

void settleRig(VesperValkyrieSim& sim, iron::Vec3 head_p,
               const quest3::TouchPlusInput& l, const quest3::TouchPlusInput& r, int frames = 4) {
    for (int i = 0; i < frames; ++i) {
        sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
    }
}

void test_playspace_wallrun_ricochet_and_bounds() {
    VesperValkyrieSim sim;
    assert(sim.reset(makeTestRoom(), {3.2f, 3.2f}, {0.f, 1.66f, 0.f}, 0.12f));
    static_assert(!quest3::TouchPlusInput::kAllowStickLocomotion);
    assert(sim.locomotion.has_clear_room);

    const iron::Vec3 wall_head{-0.45f, 1.66f, 0.f};
    auto l = makeHand({-0.24f, 1.28f, -0.35f});
    auto r = makeHand({ 0.24f, 1.28f, -0.35f});
    settleRig(sim, wall_head, l, r, 3);

    // Launch Banked Wall-Run with thumbstick_click near left ossuary wall.
    r.thumbstick_click = true;
    sim.step(kDt, {wall_head, {0, 0, 0, 1}}, l, r);
    r.thumbstick_click = false;
    assert(sim.acro_state == AcroState::WallRun);
    assert(sim.wall_side == -1);
    assert(sim.wall_runs_started == 1);

    for (int i = 0; i < 25; ++i) {
        sim.step(kDt, {wall_head, {0, 0, 0, 1}}, l, r);
        assert(std::abs(sim.bank_roll_deg) <= kWallRunMaxRollDeg + 1e-3f);
        assert(sim.locomotion.headWorldPos().y <= kVaultCeilingHeadYM + 1e-4f);
        assert(std::abs(sim.locomotion.headWorldPos().x) <= kWallRunMaxAbsXM + 1e-4f);
    }

    // Chain into cross-aisle Wall-Kick Ricochet.
    r.thumbstick_click = true;
    sim.step(kDt, {wall_head, {0, 0, 0, 1}}, l, r);
    r.thumbstick_click = false;
    assert(sim.acro_state == AcroState::WallKickRicochet);
    assert(sim.wall_side == 1);
    assert(sim.wall_kicks_started == 1);

    bool saw_bullet_time = false;
    const float focus_before = sim.focus_energy;
    for (int i = 0; i < 95; ++i) {
        sim.step(kDt, {wall_head, {0, 0, 0, 1}}, l, r);
        assert(sim.locomotion.headWorldPos().y <= kVaultCeilingHeadYM + 1e-4f);
        if (sim.bullet_time_active) {
            assert(std::abs(sim.timeScale() - kBulletTimeScale) < 1e-4f);
            saw_bullet_time = true;
        }
    }
    assert(saw_bullet_time);
    assert(sim.focus_energy < focus_before);
    assert(sim.acro_state == AcroState::Grounded);
    assert(sim.locomotion.anchorDriftMeters() < 1e-5f);
    std::printf("[PASS] test_playspace_wallrun_ricochet_and_bounds (max_y=%.3fm, max_roll=%.1fdeg, max_x=%.3fm)\n",
                sim.max_observed_head_y_m, sim.max_observed_abs_roll_deg, sim.max_observed_wall_abs_x_m);
}

void test_strict_frame_change_invariance() {
    VesperValkyrieSim sim;
    assert(sim.reset(makeTestRoom(), {3.2f, 3.2f}, {0.f, 1.66f, 0.f}, 0.12f));
    // Equip polearm 2H braced to also verify PolearmSpin invariance under banked roll/flips.
    sim.equipWeapon(hands::Side::Right, 10); // sunken_abbot
    sim.equipWeapon(hands::Side::Left, -1);

    const iron::Vec3 head_p{0.42f, 1.66f, 0.f};
    auto l = makeHand({ 0.22f, 1.25f, -0.45f}, 0.f, 1.f);
    auto r = makeHand({ 0.56f, 1.25f, -0.45f}, 0.f, 1.f);
    settleRig(sim, head_p, l, r, 4);

    // Launch Wall-Run -> Wall-Kick -> Crest Inversion while holding hands 100% stationary in STAGE.
    r.thumbstick_click = true;
    sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
    r.thumbstick_click = false;

    float max_false_speed = 0.f;
    for (int i = 0; i < 160; ++i) {
        if (i == 22 || i == 46) r.thumbstick_click = true;
        sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
        r.thumbstick_click = false;
        max_false_speed = std::max(max_false_speed, std::max(sim.q3.left().speed_mps, sim.q3.right().speed_mps));
        assert(sim.q3.left().speed_mps < 1e-3f);
        assert(sim.q3.right().speed_mps < 1e-3f);
        assert(!sim.q3.left().cut_qualified);
        assert(!sim.q3.right().cut_qualified);
        assert(!sim.q3.left().thrust_qualified);
        assert(!sim.q3.right().thrust_qualified);
        assert(!sim.polearm_spin.shield);
    }
    assert(sim.crest_inversions_started >= 1);
    assert(sim.melee_hits_landed == 0);
    assert(sim.polearm_mode2_sweeps == 0);
    std::printf("[PASS] test_strict_frame_change_invariance (max_false_speed=%.6f m/s, 0 false cuts/thrusts/spins)\n",
                max_false_speed);
}

void test_physical_crouch_slide_evasion() {
    VesperValkyrieSim sim;
    assert(sim.reset(makeTestRoom(), {3.2f, 3.2f}, {0.f, 1.66f, 0.f}, 0.12f));

    const iron::Vec3 stand_head{0.f, 1.66f, 0.f};
    auto l = makeHand({-0.25f, 1.25f, -0.35f});
    auto r = makeHand({ 0.25f, 1.25f, -0.35f});
    settleRig(sim, stand_head, l, r, 3);

    // Start high melee sweep and high volley bolt aimed straight down the aisle at standing head.
    sim.startResidentAttack(ResidentSlot::Lead, 0.26f, 22.f, true);
    sim.spawnVolleyBolt(ResidentSlot::Lead, {0.f, 1.50f, 0.f}, 12.f, Ammo::Cinder, false, true);

    // Real physical crouch (1.04 m <= 1.15 m) + forward lunge (0.28 m >= 0.22 m).
    const iron::Vec3 crouch_head{0.f, 1.04f, -0.28f};
    l.pose.p = {-0.25f, 0.85f, -0.58f};
    r.pose.p = { 0.25f, 0.85f, -0.58f};

    bool saw_slide_bullet_time = false;
    bool fired_during_slide = false;
    for (int i = 0; i < 120; ++i) {
        if (sim.acro_state == AcroState::CrouchSlide && !fired_during_slide) {
            l.trigger = 1.f; // Left hand has pistol, free to shoot during slide!
            fired_during_slide = true;
        } else {
            l.trigger = 0.f;
        }
        sim.step(kDt, {crouch_head, {0, 0, 0, 1}}, l, r);
        if (sim.acro_state == AcroState::CrouchSlide && sim.bullet_time_active) {
            saw_slide_bullet_time = true;
        }
    }

    assert(sim.crouch_slides_started >= 1);
    assert(saw_slide_bullet_time);
    assert(sim.pistol_shots_fired >= 1);
    assert(sim.slides_evaded_attacks >= 1);
    assert(sim.projectiles_evaded_by_slide >= 1);
    assert(sim.player_hp == 100.f);
    std::printf("[PASS] test_physical_crouch_slide_evasion (0 HP damage, attacks_evaded=%d, bolts_evaded=%d)\n",
                sim.slides_evaded_attacks, sim.projectiles_evaded_by_slide);
}

void test_crest_inversion_damage_and_anchor() {
    VesperValkyrieSim sim;
    assert(sim.reset(makeTestRoom(), {3.2f, 3.2f}, {0.f, 1.66f, 0.f}, 0.12f));
    sim.equipWeapon(hands::Side::Left, 12); // baroness_glass (base 24.f, Plain 1.0x)
    sim.residents[0].hp = 40.f;             // low enough to trigger aerial kill refill

    const iron::Vec3 head_p{0.f, 1.66f, 0.f};
    auto l = makeHand({-0.22f, 1.30f, -0.40f});
    auto r = makeHand({ 0.22f, 1.30f, -0.40f});
    settleRig(sim, head_p, l, r, 3);

    // Launch Upright Vault -> Crest Inversion via thumbstick_click near apex.
    r.thumbstick_click = true;
    sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
    r.thumbstick_click = false;
    assert(sim.acro_state == AcroState::UprightVault);

    for (int i = 0; i < 20; ++i) sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
    r.thumbstick_click = true;
    sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
    r.thumbstick_click = false;
    assert(sim.acro_state == AcroState::CrestInversion);
    assert(std::abs(sim.aerialDamageMultiplier() - kCrestDamageMult) < 1e-4f);

    // Drain some focus first so we can verify aerial kill refill.
    sim.focus_energy = 50.f;
    const float hp_before = sim.residents[0].hp;

    // Fire Pistol shot during Crest Inversion: 24.0 * 1.60 = 38.4 HP!
    l.trigger = 1.f;
    sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
    l.trigger = 0.f;
    sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
    assert(sim.crest_shots == 1);
    const float dmg_dealt = hp_before - sim.residents[0].hp;
    assert(std::abs(dmg_dealt - (24.f * kCrestDamageMult)) < 0.1f);

    // Second Crest Shot finishes Lead -> aerial kill refills Focus energy!
    const float focus_before_kill = sim.focus_energy;
    l.trigger = 1.f;
    sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
    l.trigger = 0.f;
    assert(!sim.residents[0].alive);
    assert(sim.aerial_kills == 1);
    assert(sim.focus_energy > focus_before_kill);

    // Finish Crest Inversion arc and verify <= 2.32 m ceiling & exact 0.0000 m STAGE anchor landing.
    for (int i = 0; i < 100; ++i) {
        sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
        assert(sim.locomotion.headWorldPos().y <= kVaultCeilingHeadYM + 1e-4f);
    }
    assert(sim.acro_state == AcroState::Grounded);
    assert(sim.crest_landings_completed == 1);
    assert(sim.locomotion.anchorDriftMeters() < 1e-5f);
    std::printf("[PASS] test_crest_inversion_damage_and_anchor (crest_dmg=%.1f = 1.60x, max_y=%.3fm, drift=%.6fm)\n",
                dmg_dealt, sim.max_observed_head_y_m, sim.locomotion.anchorDriftMeters());
}

void test_parry_slingshot_chain() {
    VesperValkyrieSim sim;
    assert(sim.reset(makeTestRoom(), {3.2f, 3.2f}, {0.f, 1.66f, 0.f}, 0.12f));

    const iron::Vec3 head_p{-0.45f, 1.66f, 0.f};
    auto l = makeHand({-0.24f, 1.30f, -0.35f});
    auto r = makeHand({ 0.24f, 1.30f, -0.35f}, 0.f, 1.f);
    settleRig(sim, head_p, l, r, 3);

    // Start Wall-Run on left wall, drain Focus to 40, and telegraph an enemy strike.
    r.thumbstick_click = true;
    sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
    r.thumbstick_click = false;
    assert(sim.acro_state == AcroState::WallRun);
    assert(sim.wall_side == -1);
    sim.focus_energy = 40.f;
    sim.q3.haptics.clear();

    sim.startResidentAttack(ResidentSlot::Lead, 0.30f, 20.f, false);
    for (int i = 0; i < 30; ++i) {
        sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
        if (sim.parry_slingshot_count > 0) break;
    }

    assert(sim.parry_slingshot_count == 1);
    assert(sim.hitstop_s > 0.045f);
    assert(sim.timeScale() == 0.0f); // hitstop active
    assert(sim.focus_energy >= 65.f);
    assert(sim.acro_state == AcroState::WallKickRicochet);
    assert(sim.wall_side == 1); // chained directly to opposite wall!
    assert(sim.q3.haptics.hasTag("parry_clang"));
    std::printf("[PASS] test_parry_slingshot_chain (focus=%.1f, chained_wall_side=%+d, hitstop=%.3fs)\n",
                sim.focus_energy, sim.wall_side, sim.hitstop_s);
}

void test_midair_sword_throw_and_recall() {
    VesperValkyrieSim sim;
    assert(sim.reset(makeTestRoom(), {3.2f, 3.2f}, {0.f, 1.66f, 0.f}, 0.12f));

    const iron::Vec3 head_p{0.f, 1.66f, 0.f};
    auto l = makeHand({-0.24f, 1.30f, -0.35f});
    auto r = makeHand({ 0.26f, 1.30f, -0.30f}, 1.f, 1.f);
    settleRig(sim, head_p, l, r, 3);

    // Launch Upright Vault so throw happens mid-air.
    r.thumbstick_click = true;
    sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
    r.thumbstick_click = false;
    sim.q3.haptics.clear();

    // Swing sword forward while holding Trigger, then release Grip to throw!
    for (int i = 0; i < 6; ++i) {
        r.pose.p.z -= 0.035f;
        r.trigger = 1.f;
        r.grip = (i == 5) ? 0.f : 1.f;
        sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
    }
    assert(sim.sword_throws == 1);
    assert(sim.q3.right().equipped_weapon == -1);
    assert(sim.thrown_swords[1].active);
    assert(sim.q3.haptics.hasTag("sword_throw"));

    // Fly until sword impales Lead resident.
    const float hp_before = sim.residents[0].hp;
    for (int i = 0; i < 40; ++i) {
        sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
        if (sim.sword_throw_hits > 0) break;
    }
    assert(sim.sword_throw_hits == 1);
    assert(sim.thrown_swords[1].embedded);
    assert(sim.residents[0].hp < hp_before);

    // Squeeze Grip -> Telekinetic Recall snaps sword back to Right hand!
    sim.q3.haptics.clear();
    r.trigger = 0.f;
    r.grip = 1.f;
    sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
    assert(sim.sword_recalls == 1);
    assert(sim.q3.right().equipped_weapon == 0);
    assert(!sim.thrown_swords[1].active);
    assert(sim.q3.haptics.hasTag("recall_snap"));
    std::printf("[PASS] test_midair_sword_throw_and_recall (throws=%d, hits=%d, recalls=%d)\n",
                sim.sword_throws, sim.sword_throw_hits, sim.sword_recalls);
}

void test_free_hand_aerial_3d_runes() {
    VesperValkyrieSim sim;
    assert(sim.reset(makeTestRoom(), {3.2f, 3.2f}, {0.f, 1.66f, 0.f}, 0.12f));

    const iron::Vec3 head_p{0.f, 1.66f, 0.f};
    auto l = makeHand({-0.22f, 1.30f, -0.35f});
    // Put Right hand at RightHip optical holster and press B to swap/stow.
    sim.q3.setHolsterWeapon(quest3::Q3HolsterSlot::RightHip, -1); // empty holster to free hand
    const iron::Vec3 hip_p = quest3::TrackingVolume::holsterWorldPos({head_p, {0, 0, 0, 1}},
                                                                      quest3::Q3HolsterSlot::RightHip);
    auto r = makeHand(hip_p, 0.f, 0.f, false, false);
    settleRig(sim, head_p, l, r, 3);

    r.btn_secondary = true;
    sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
    r.btn_secondary = false;
    assert(sim.q3.right().equipped_weapon == -1);
    assert(sim.q3.haptics.hasTag("holster_swap"));

    // Launch Upright Vault into 0.25x bullet-time and trace Ignis, Fulmen, Vespera.
    r.pose.p = {0.20f, 1.15f, -0.40f};
    r.thumbstick_click = true;
    sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
    r.thumbstick_click = false;

    // 1. Ignis (rising vertical stroke)
    sim.q3.haptics.clear();
    r.trigger = 1.f;
    for (int i = 0; i < 12; ++i) {
        r.pose.p.y += 0.020f;
        sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
    }
    r.trigger = 0.f;
    sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
    assert(sim.ignis_casts == 1);
    assert(sim.weapon_imbue[0] == RuneType::Ignis);
    assert(sim.q3.haptics.hasTag("rune_complete"));

    // 2. Fulmen (zig-zag lightning stroke)
    sim.q3.haptics.clear();
    r.pose.p = {0.10f, 1.40f, -0.40f};
    r.trigger = 1.f;
    for (int i = 0; i < 4; ++i) { r.pose.p.x += 0.025f; r.pose.p.y -= 0.015f; sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r); }
    for (int i = 0; i < 4; ++i) { r.pose.p.x -= 0.025f; r.pose.p.y -= 0.015f; sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r); }
    for (int i = 0; i < 4; ++i) { r.pose.p.x += 0.025f; r.pose.p.y -= 0.015f; sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r); }
    r.trigger = 0.f;
    sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
    assert(sim.fulmen_casts == 1);
    assert(sim.weapon_imbue[0] == RuneType::Fulmen);
    assert(sim.q3.haptics.hasTag("rune_complete"));

    // 3. Vespera (horizontal crescent sweep)
    sim.q3.haptics.clear();
    r.pose.p = {0.05f, 1.28f, -0.40f};
    r.trigger = 1.f;
    for (int i = 0; i < 12; ++i) {
        r.pose.p.x += 0.022f;
        sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
    }
    r.trigger = 0.f;
    sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
    assert(sim.vespera_casts == 1);
    assert(sim.weapon_imbue[0] == RuneType::Vespera);
    assert(sim.q3.haptics.hasTag("rune_complete"));
    std::printf("[PASS] test_free_hand_aerial_3d_runes (ignis=%d, fulmen=%d, vespera=%d)\n",
                sim.ignis_casts, sim.fulmen_casts, sim.vespera_casts);
}

void test_all_24_weapons_and_four_rules() {
    const iron::Vec3 head_p{0.f, 1.66f, 0.f};

    // --- 1. All 6 Swords (0..5): deliberate cut & axial thrust ---
    for (size_t idx : weaponIndicesByClass(WeaponClass::Sword)) {
        VesperValkyrieSim sim;
        assert(sim.reset(makeTestRoom(), {3.2f, 3.2f}, head_p, 0.12f));
        sim.equipWeapon(hands::Side::Right, static_cast<int>(idx));
        auto l = makeHand({-0.25f, 1.25f, -0.35f});
        auto r = makeHand({ 0.25f, 1.25f, -0.35f});
        settleRig(sim, head_p, l, r, 3);
        const float hp0 = sim.residents[0].hp;
        for (int i = 0; i < 12; ++i) {
            r.pose.p.x -= 0.022f; // deliberate cut >= 95 ms & >= min_cut_travel_m
            sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
        }
        assert(sim.residents[0].hp < hp0);
        assert(sim.melee_hits_landed >= 1);
    }

    // --- 2. All 6 Pistols (12..17): 4/5/6/8/10/12 capacities, A/X 5-ammo cycle, B/Y round-preserving latch, 0-cost Free Riposte ---
    std::set<int> caps;
    for (size_t idx : weaponIndicesByClass(WeaponClass::Pistol)) {
        VesperValkyrieSim sim;
        assert(sim.reset(makeTestRoom(), {3.2f, 3.2f}, head_p, 0.12f));
        sim.equipWeapon(hands::Side::Left, static_cast<int>(idx));
        auto l = makeHand({-0.25f, 1.38f, -0.62f});
        auto r = makeHand({ 0.25f, 1.38f, -0.62f});
        settleRig(sim, head_p, l, r, 3);

        const int cap = sim.pistols[0].capacity;
        caps.insert(cap);
        assert(sim.pistols[0].loadedCount() == cap);

        // Fire 1 round, then cycle all 5 Ammo via A/X.
        l.trigger = 1.f;
        sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
        l.trigger = 0.f;
        assert(sim.pistols[0].loadedCount() == cap - 1);

        std::set<int> ammos;
        for (int k = 0; k < 5; ++k) {
            l.btn_primary = true;
            sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
            l.btn_primary = false;
            sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
            ammos.insert(static_cast<int>(sim.selected_ammo));
        }
        assert(ammos.size() == 5);

        // Open & close cylinder via B/Y away from holsters -> preserves loadedCount()!
        const int before_latch = sim.pistols[0].loadedCount();
        l.btn_secondary = true;
        sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
        l.btn_secondary = false;
        sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
        assert(sim.pistols[0].cylinder_open);
        assert(sim.pistols[0].loadedCount() == before_latch);
        assert(sim.loadPistolRound(hands::Side::Left));
        assert(sim.pistols[0].loadedCount() == cap);
        l.btn_secondary = true;
        sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
        l.btn_secondary = false;
        sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
        assert(!sim.pistols[0].cylinder_open);
        assert(sim.pistols[0].loadedCount() == cap);

        // Bolt-catch grants 0-cost Free Riposte!
        sim.spawnVolleyBolt(ResidentSlot::Lead, l.pose.p, 12.f, Ammo::Aether, true, false);
        for (int i = 0; i < 30; ++i) {
            sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
            if (sim.pistols[0].free_riposte_ready) break;
        }
        assert(sim.pistols[0].free_riposte_ready);
        const int before_riposte = sim.pistols[0].loadedCount();
        l.trigger = 1.f;
        sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
        l.trigger = 0.f;
        assert(sim.free_ripostes_fired == 1);
        assert(sim.pistols[0].loadedCount() == before_riposte); // 0 cylinder rounds consumed!
    }
    assert((caps == std::set<int>{4, 5, 6, 8, 10, 12}));

    // --- 3. All 6 Polearms (6..11): strict 2H brace, Mode 1 cleave, Mode 2 0.0 HP guard sweep, Mode 3 front pinwheel shield ---
    for (size_t idx : weaponIndicesByClass(WeaponClass::Polearm)) {
        VesperValkyrieSim sim;
        assert(sim.reset(makeTestRoom(), {3.2f, 3.2f}, head_p, 0.12f));
        sim.equipWeapon(hands::Side::Right, static_cast<int>(idx));
        sim.equipWeapon(hands::Side::Left, -1);

        // Unbraced swing must be rejected (0 HP, 0 guard).
        auto l_unbraced = makeHand({-0.20f, 1.25f, -0.40f}, 0.f, 0.f); // grip released!
        auto r_unbraced = makeHand({ 0.25f, 1.25f, -0.40f}, 0.f, 1.f);
        settleRig(sim, head_p, l_unbraced, r_unbraced, 3);
        const float hp_u = sim.residents[0].hp;
        const float gd_u = sim.residents[0].guard;
        for (int i = 0; i < 16; ++i) {
            r_unbraced.pose.p.x -= 0.025f;
            sim.step(kDt, {head_p, {0, 0, 0, 1}}, l_unbraced, r_unbraced);
        }
        assert(sim.residents[0].hp == hp_u);
        assert(sim.residents[0].guard == gd_u);
        assert(sim.unbraced_rejections >= 1);

        // Mode 1: 2H braced fluid cleave deals HP + guard.
        auto l = makeHand({-0.08f, 1.30f, -0.45f}, 0.f, 1.f);
        auto r = makeHand({ 0.26f, 1.30f, -0.45f}, 0.f, 1.f);
        settleRig(sim, head_p, l, r, 4);
        assert(sim.q3.twoHandedBraced());
        const float hp_m1 = sim.residents[0].hp;
        for (int i = 0; i < 16; ++i) {
            l.pose.p.x -= 0.022f;
            r.pose.p.x -= 0.022f;
            sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
        }
        assert(sim.polearm_mode1_cleaves >= 1);
        assert(sim.residents[0].hp < hp_m1);

        // Mode 2: 2H braced overhead revolution deals strictly 0.0 HP + guard shatter!
        const float hp_m2 = sim.residents[0].hp;
        const float gd_m2 = sim.residents[0].guard;
        const iron::Vec3 pivot{0.f, 1.75f, -0.35f};
        for (int i = 0; i < 45; ++i) {
            const float a = static_cast<float>(i) * 0.16f;
            const iron::Vec3 off{0.18f * std::cos(a), 0.f, 0.18f * std::sin(a)};
            r.pose.p = pivot - off;
            l.pose.p = pivot + off;
            sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
            if (sim.polearm_mode2_sweeps > 0) break;
        }
        assert(sim.polearm_mode2_sweeps >= 1);
        assert(sim.residents[0].hp == hp_m2); // strictly 0.0 HP!
        assert(sim.residents[0].guard < gd_m2);

        // Mode 3: 2H braced front pinwheel blocks projectile only (0 HP, 0 guard to enemies).
        const float hp_m3 = sim.residents[0].hp;
        const float gd_m3 = sim.residents[0].guard;
        const iron::Vec3 fpivot{0.f, 1.38f, -0.45f};
        bool spawned = false;
        for (int i = 0; i < 60; ++i) {
            const float a = static_cast<float>(i) * 0.15f;
            const iron::Vec3 off{0.18f * std::cos(a), 0.18f * std::sin(a), 0.f};
            r.pose.p = fpivot - off;
            l.pose.p = fpivot + off;
            sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
            if (sim.polearm_spin.shield && !spawned) {
                sim.spawnVolleyBolt(ResidentSlot::Lead, fpivot, 14.f, Ammo::Cinder, false, false);
                spawned = true;
            }
            if (sim.polearm_mode3_deflects > 0) break;
        }
        assert(sim.polearm_mode3_deflects >= 1);
        assert(sim.residents[0].hp == hp_m3);
        assert(sim.residents[0].guard == gd_m3);
    }

    // --- 4. All 6 Lever Rifles (18..23): strict foregrip brace, Trigger-held RifleLeverGesture, strict release gate ---
    for (size_t idx : weaponIndicesByClass(WeaponClass::Rifle)) {
        VesperValkyrieSim sim;
        assert(sim.reset(makeTestRoom(), {3.2f, 3.2f}, head_p, 0.12f));
        sim.equipWeapon(hands::Side::Right, static_cast<int>(idx));
        sim.equipWeapon(hands::Side::Left, -1);

        // Unbraced trigger pull must be rejected!
        auto l = makeHand({-0.02f, 1.38f, -0.65f}, 0.f, 0.f);
        auto r = makeHand({ 0.02f, 1.38f, -0.35f}, 0.f, 1.f);
        settleRig(sim, head_p, l, r, 3);
        r.trigger = 1.f;
        sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
        r.trigger = 0.f;
        assert(sim.rifle_shots_fired == 0);
        assert(sim.unbraced_rejections >= 1);

        // Foregrip braced shot #1 -> empties chamber.
        l.grip = 1.f;
        sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
        assert(sim.q3.twoHandedBraced());
        r.trigger = 1.f;
        sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
        assert(sim.rifle_shots_fired == 1);
        assert(!sim.rifles[1].chambered.has_value());

        // Keep Trigger HELD and stroke down-and-back for manual RifleLeverGesture!
        sim.q3.haptics.clear();
        for (int i = 0; i < 8; ++i) {
            r.pose.p.y -= 0.016f;
            r.pose.p.z += 0.012f;
            sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
        }
        for (int i = 0; i < 8; ++i) {
            r.pose.p.y += 0.016f;
            r.pose.p.z -= 0.012f;
            sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
            if (sim.rifle_lever_cycles > 0) break;
        }
        assert(sim.rifle_lever_cycles == 1);
        assert(sim.rifles[1].chambered.has_value());
        assert(sim.rifles[1].release_gate_locked);
        assert(sim.q3.haptics.hasTag("lever_snap"));

        // Held trigger cannot fire while release gate is locked!
        sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
        assert(sim.rifle_shots_fired == 1);
        assert(sim.release_gate_blocks >= 1);

        // Release Trigger -> gate clears -> launch Upright Vault -> fresh Trigger pull fires aerial +APEX LANCE!
        r.trigger = 0.f;
        sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
        assert(!sim.rifles[1].release_gate_locked);

        r.thumbstick_click = true;
        sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
        r.thumbstick_click = false;
        assert(sim.isAirborne());

        r.trigger = 1.f;
        sim.step(kDt, {head_p, {0, 0, 0, 1}}, l, r);
        r.trigger = 0.f;
        assert(sim.rifle_shots_fired == 2);
    }

    std::printf("[PASS] test_all_24_weapons_and_four_rules (6 Swords, 6 Pistols [4/5/6/8/10/12], 6 Polearms [3 modes], 6 Rifles [lever+gate])\n");
}

} // namespace

int main() {
    test_playspace_wallrun_ricochet_and_bounds();
    test_strict_frame_change_invariance();
    test_physical_crouch_slide_evasion();
    test_crest_inversion_damage_and_anchor();
    test_parry_slingshot_chain();
    test_midair_sword_throw_and_recall();
    test_free_hand_aerial_3d_runes();
    test_all_24_weapons_and_four_rules();
    std::printf("ALL ITERATION 13 (VESPER VALKYRIE) CHECKS PASSED (24/24 WEAPONS).\n");
    return 0;
}
