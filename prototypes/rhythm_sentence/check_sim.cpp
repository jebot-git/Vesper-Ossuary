// Clear Rhythmic Sentence — Standalone C++20 verification harness
//
// Build (from repo root):
//   c++ -std=c++20 -O2 -Wall -Wextra -I native -I /home/blux/de-xr/Iron-Soldier-XR/include
//       prototypes/rhythm_sentence/check_sim.cpp -o /tmp/check_rhythm_sentence
// Run:
//   /tmp/check_rhythm_sentence [repo_root]
//
// Loads real Nocte Tacita beatmaps and proves Scenarios A-E, printing a
// single-line JSON metrics summary and exiting 0 on PASS.

#include "rhythm_sentence.hpp"

#include <cmath>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace vesper::vr;
using namespace vesper::vr::sentence;

namespace {

constexpr double kDt = 1.0 / 90.0; // 90 Hz Quest/PCVR simulation tick

void require(bool cond, const std::string& msg) {
    if (!cond) throw std::runtime_error("ASSERT FAILED: " + msg);
}

PhysicalRoom makeTestRoom() {
    PhysicalRoom room;
    room.floor = {
        iron::Vec3{-2.0f, 0.0f, -2.0f},
        iron::Vec3{ 2.0f, 0.0f, -2.0f},
        iron::Vec3{ 2.0f, 0.0f,  2.0f},
        iron::Vec3{-2.0f, 0.0f,  2.0f}
    };
    // Add a corner furniture obstacle so clearWalkingRoom solves a non-trivial room.
    RoomFeature desk;
    desk.label = "side_table";
    desk.bottom = 0.0f;
    desk.top = 0.85f;
    desk.footprint = {
        iron::Vec3{1.35f, 0.0f, -1.95f},
        iron::Vec3{1.95f, 0.0f, -1.95f},
        iron::Vec3{1.95f, 0.0f, -1.25f},
        iron::Vec3{1.35f, 0.0f, -1.25f}
    };
    room.features.push_back(desk);
    return room;
}

std::vector<Enemy> makeRoster() {
    Enemy e0;
    e0.id = 0;
    e0.archetype = "ward_husk";
    e0.pos = {0.0, 0.0, -2.6};
    e0.orbit_angle = 3.14159265;
    e0.orbit_speed = 0.72;
    e0.desired_radius = 2.5;
    e0.strafe_sign = 1.0;
    e0.hp = e0.max_hp = 120.0;

    Enemy e1;
    e1.id = 1;
    e1.archetype = "scythe_warden";
    e1.pos = {2.4, 0.0, -1.2};
    e1.orbit_angle = 2.1;
    e1.orbit_speed = 0.68;
    e1.desired_radius = 2.7;
    e1.strafe_sign = -1.0;
    e1.hp = e1.max_hp = 130.0;

    Enemy e2;
    e2.id = 2;
    e2.archetype = "theatre_butcher";
    e2.pos = {-2.3, 0.0, -1.4};
    e2.orbit_angle = -2.1;
    e2.orbit_speed = 0.64;
    e2.desired_radius = 2.8;
    e2.strafe_sign = 1.0;
    e2.hp = e2.max_hp = 140.0;

    return {e0, e1, e2};
}

// Verify frameChange() hand-reframe invariance over a single tick.
void checkHandInvariance(const RigidPose& prev_stage_to_world,
                         const RigidPose& curr_stage_to_world,
                         const RigidPose& frame_change,
                         double& max_err_m,
                         int& false_swings) {
    // Player holds right hand stationary in STAGE space.
    const Vec3d hand_stage{0.28, 1.18, -0.34};
    const Vec3d prev_world = apply(prev_stage_to_world, hand_stage);
    const Vec3d curr_world = apply(curr_stage_to_world, hand_stage);
    // Reframed previous hand position using frameChange():
    const Vec3d reframed_prev = apply(frame_change, prev_world);
    const double disp = length(curr_world - reframed_prev);
    max_err_m = std::max(max_err_m, disp);
    const double speed_ms = disp / kDt;
    if (speed_ms >= kSwingThresholdMS) ++false_swings;
}

} // namespace

int main(int argc, char** argv) {
    try {
        const fs::path root = (argc > 1) ? fs::path(argv[1]) : fs::current_path();
        const fs::path bm_adv_path = root / "audio/rhythm/beatmaps/694b8e5c-3515-49f2-a540-ea9ee5344647.json";
        const fs::path bm_cmb_path = root / "audio/rhythm/beatmaps/a92ed4c9-2d86-4679-a5c9-7db4556a3a1e.json";

        const Beatmap bm_advancing = loadBeatmap(bm_adv_path);
        const Beatmap bm_combat = loadBeatmap(bm_cmb_path);

        // Cross-check compatibility with native/rhythm_game.hpp Score.
        const vesper::vr::rhythm::Score native_score(root);
        require(!native_score.tracks.empty(), "native Score loaded tracks");

        const PhysicalRoom phys_room = makeTestRoom();
        const vesper::dungeon::Playspace stage{3.6f, 3.6f};
        const iron::Vec3 start_head{0.0f, 1.66f, 0.0f};

        // ===================================================================
        // Scenario A: On-beat cue clear -> multi-hit combo on the SAME enemy
        // ===================================================================
        int scenario_a_combo_hits = 0;
        int scenario_a_target_id = -1;
        int scenario_a_max_cues = 0;
        {
            RhythmSentenceSim sim;
            require(sim.configurePlayspace(phys_room, stage, start_head), "Scenario A playspace");
            sim.startEncounter(bm_advancing, makeRoster());

            // Advance until the first enemy opens its cue naturally.
            for (int i = 0; i < 180 && !sim.activeCue().has_value(); ++i) sim.tick(kDt);
            require(sim.activeCue().has_value(), "Scenario A: active cue opened");
            require(sim.phase() == SentencePhase::CueBulletTime, "Scenario A: CueBulletTime phase");
            require(std::abs(sim.timeScale() - kCueBulletTimeScale) < 1e-9, "Scenario A: cue bullet-time scale");
            require(!sim.worldGreyscale(), "Scenario A: cue bullet-time stays full color");

            const int attacker = sim.activeCue()->enemy_idx;
            const double beat_t = sim.activeCue()->beat_time_s;
            const double hp_before = sim.enemies()[attacker].hp;

            // Clear cue ON BEAT (within 15 ms of beat_time_s).
            const auto res = sim.submitCueAction(false, beat_t + 0.015);
            require(res == CueResolution::ClearedOnBeat, "Scenario A: cleared on beat");
            require(sim.phase() == SentencePhase::SameEnemyCombo, "Scenario A: entered SameEnemyCombo");
            require(sim.comboTargetIdx() == attacker, "Scenario A: combo_target == attacker");

            // Deliver 3 chained on-beat strikes on the SAME enemy.
            for (int hit = 0; hit < 3; ++hit) {
                require(sim.comboTargetIdx() == attacker, "Scenario A: combo stays locked to SAME enemy");
                require(sim.submitComboStrike(25.0), "Scenario A: combo strike landed");
                sim.tick(kDt);
            }
            require(sim.comboHitsOnCurrent() == 3, "Scenario A: 3 chained combo hits on same enemy");
            require(sim.enemies()[attacker].hp < hp_before - 70.0, "Scenario A: same enemy took cumulative combo damage");

            scenario_a_combo_hits = sim.comboHitsOnCurrent();
            scenario_a_target_id = attacker;
            scenario_a_max_cues = sim.maxConcurrentCues();
            require(scenario_a_max_cues == 1, "Scenario A: max_concurrent_cues == 1");
        }

        // ===================================================================
        // Scenario B: Normal (off-beat) clear AND pure dodge -> immediate
        //             advance to NEXT enemy (0 combo hits)
        // ===================================================================
        int scenario_b_offbeat_next = -1;
        int scenario_b_dodge_next = -1;
        int scenario_b_combo_hits = -1;
        {
            RhythmSentenceSim sim;
            require(sim.configurePlayspace(phys_room, stage, start_head), "Scenario B playspace");
            sim.startEncounter(bm_combat, makeRoster());

            // 1) Normal off-beat clear on Enemy 0 -> must advance to Enemy 1 with 0 combo hits.
            for (int i = 0; i < 180 && !sim.activeCue().has_value(); ++i) sim.tick(kDt);
            require(sim.activeCue().has_value(), "Scenario B: cue 0 opened");
            const int attacker0 = sim.activeCue()->enemy_idx;
            const double beat0 = sim.activeCue()->beat_time_s;
            require(attacker0 == 0, "Scenario B: starts on enemy 0");

            const auto res_offbeat = sim.submitCueAction(false, beat0 + 0.240); // outside 0.125s window
            require(res_offbeat == CueResolution::ClearedOffBeat, "Scenario B: off-beat resolution");
            require(sim.phase() == SentencePhase::EnemyApproach, "Scenario B: skipped combo after off-beat clear");
            require(sim.totalComboHits() == 0, "Scenario B: 0 combo hits on off-beat clear");
            require(sim.activeAttackerIdx() == 1, "Scenario B: advanced to enemy 1 after off-beat clear");
            scenario_b_offbeat_next = sim.activeAttackerIdx();

            // 2) Pure dodge on Enemy 1 -> must advance to Enemy 2 with 0 combo hits.
            for (int i = 0; i < 180 && !sim.activeCue().has_value(); ++i) sim.tick(kDt);
            require(sim.activeCue().has_value(), "Scenario B: cue 1 opened");
            require(sim.activeCue()->enemy_idx == 1, "Scenario B: enemy 1 presenting cue");

            const auto res_dodge = sim.submitCueAction(true); // pure dodge
            require(res_dodge == CueResolution::Dodged, "Scenario B: dodge resolution");
            require(sim.phase() == SentencePhase::EnemyApproach, "Scenario B: skipped combo after dodge");
            require(sim.totalComboHits() == 0, "Scenario B: 0 combo hits on dodge");
            require(sim.activeAttackerIdx() == 2, "Scenario B: advanced to enemy 2 after dodge");
            scenario_b_dodge_next = sim.activeAttackerIdx();
            scenario_b_combo_hits = sim.totalComboHits();
        }

        // ===================================================================
        // Scenario C: Reload bullet-time (0.25x, world_greyscale, attacks
        //             still land if slow, damage IMMEDIATELY ends bullet-time)
        // ===================================================================
        double scenario_c_reload_scale = 0.0;
        double scenario_c_post_hit_scale = 0.0;
        bool scenario_c_greyscale_during = false;
        bool scenario_c_player_color_during = false;
        bool scenario_c_greyscale_after_hit = true;
        double scenario_c_hp_loss = 0.0;
        {
            RhythmSentenceSim sim;
            require(sim.configurePlayspace(phys_room, stage, start_head), "Scenario C playspace");
            sim.startEncounter(bm_advancing, makeRoster());

            // Force enemy 0 to start an attack, then initiate a long stalled reload (6.0s).
            sim.triggerActiveEnemyAttack(CueKind::ParryCut);
            const double hp_start = sim.playerHp();
            require(sim.beginReload(6.0), "Scenario C: beginReload");

            scenario_c_reload_scale = sim.timeScale();
            scenario_c_greyscale_during = sim.worldGreyscale();
            scenario_c_player_color_during = sim.playerFullColor();

            require(std::abs(sim.timeScale() - kReloadBulletTime) < 1e-9, "Scenario C: reload time_scale == 0.25");
            require(sim.worldGreyscale(), "Scenario C: world_greyscale == true during reload");
            require(sim.playerFullColor(), "Scenario C: player_full_color == true during reload");

            // Tick in real time while reload stalls: enemy attack at 0.25x (~4.2s real time) MUST land!
            bool hit_landed = false;
            for (int i = 0; i < 600; ++i) {
                sim.tick(kDt);
                if (sim.playerHp() < hp_start) {
                    hit_landed = true;
                    break;
                }
            }
            require(hit_landed, "Scenario C: enemy attack advanced and landed during stalled reload");
            require(!sim.reloadActive(), "Scenario C: reload aborted on damage");
            require(std::abs(sim.timeScale() - 1.0) < 1e-9, "Scenario C: damage IMMEDIATELY ended bullet-time (1.0x)");
            require(!sim.worldGreyscale(), "Scenario C: world_greyscale cleared immediately on damage");
            require(sim.damageInterruptCount() >= 1, "Scenario C: damage interrupt recorded");

            scenario_c_post_hit_scale = sim.timeScale();
            scenario_c_greyscale_after_hit = sim.worldGreyscale();
            scenario_c_hp_loss = hp_start - sim.playerHp();

            // Also verify normal fast reload succeeds and refills ammo cleanly.
            require(sim.beginReload(0.30), "Scenario C: fast reload start");
            for (int i = 0; i < 40; ++i) sim.tick(kDt);
            require(!sim.reloadActive(), "Scenario C: fast reload completed");
            require(sim.ammo() == 6, "Scenario C: ammo refilled to 6");
            require(std::abs(sim.timeScale() - 1.0) < 1e-9, "Scenario C: normal time restored after fast reload");
        }

        // ===================================================================
        // Scenario D: Spellcasting 4-rune progressive slowdown -> 0.00x
        //             complete time stop, damage interrupt on early runes,
        //             clean 1.0x resume on spell release
        // ===================================================================
        std::array<double, 4> scenario_d_scales{};
        double scenario_d_timestop_enemy_motion_m = 0.0;
        double scenario_d_timestop_proj_motion_m = 0.0;
        double scenario_d_timestop_attack_delta = 0.0;
        double scenario_d_resume_scale = 0.0;
        bool scenario_d_early_interrupt_ok = false;
        {
            // Part 1: Early-rune damage interrupt (same rule as reload).
            RhythmSentenceSim sim_int;
            require(sim_int.configurePlayspace(phys_room, stage, start_head), "Scenario D1 playspace");
            sim_int.startEncounter(bm_combat, makeRoster());
            sim_int.triggerActiveEnemyAttack(CueKind::ParryCut);
            require(sim_int.beginSpellcast(), "Scenario D1: beginSpellcast");
            require(sim_int.completeSpellRune(1), "Scenario D1: complete Power rune");
            require(std::abs(sim_int.timeScale() - 0.35) < 1e-9, "Scenario D1: rune 1 == 0.35x");
            require(sim_int.worldGreyscale() && sim_int.playerFullColor(), "Scenario D1: greyscale world, full-color player");

            const double hp0 = sim_int.playerHp();
            for (int i = 0; i < 500 && sim_int.playerHp() == hp0; ++i) sim_int.tick(kDt);
            require(sim_int.playerHp() < hp0, "Scenario D1: attack landed during early rune");
            require(!sim_int.spellActive(), "Scenario D1: spellcast interrupted by damage");
            require(std::abs(sim_int.timeScale() - 1.0) < 1e-9, "Scenario D1: time_scale == 1.0 on interrupt");
            require(!sim_int.worldGreyscale(), "Scenario D1: greyscale off on interrupt");
            scenario_d_early_interrupt_ok = true;

            // Part 2: Full 4-rune progressive slowdown to 0.00x complete time stop.
            RhythmSentenceSim sim;
            require(sim.configurePlayspace(phys_room, stage, start_head), "Scenario D2 playspace");
            sim.startEncounter(bm_combat, makeRoster());
            sim.triggerActiveEnemyAttack(CueKind::ProjectileCatch);
            require(sim.projectile().active, "Scenario D2: projectile active");

            require(sim.beginSpellcast(), "Scenario D2: beginSpellcast");
            for (int r = 1; r <= 4; ++r) {
                require(sim.completeSpellRune(r), "Scenario D2: complete rune " + std::to_string(r));
                scenario_d_scales[static_cast<size_t>(r - 1)] = sim.timeScale();
                require(sim.worldGreyscale(), "Scenario D2: greyscale active during rune");
                require(sim.playerFullColor(), "Scenario D2: player full color during rune");
            }
            require(scenario_d_scales[0] == 0.35, "Scenario D2: rune 1 == 0.35");
            require(scenario_d_scales[1] == 0.18, "Scenario D2: rune 2 == 0.18");
            require(scenario_d_scales[2] == 0.06, "Scenario D2: rune 3 == 0.06");
            require(scenario_d_scales[3] == 0.00, "Scenario D2: rune 4 == 0.00 (COMPLETE TIME STOP)");
            require(scenario_d_scales[0] > scenario_d_scales[1] &&
                    scenario_d_scales[1] > scenario_d_scales[2] &&
                    scenario_d_scales[2] > scenario_d_scales[3],
                    "Scenario D2: strictly monotonic slowdown");
            require(sim.visualState().time_stopped, "Scenario D2: visualState.time_stopped == true");

            // Snapshot enemy positions, attack progress, and projectile position before 1.5s of real-time stop.
            std::vector<Vec3d> frozen_pos;
            std::vector<double> frozen_atk;
            for (const auto& e : sim.enemies()) {
                frozen_pos.push_back(e.pos);
                frozen_atk.push_back(e.attack_progress);
            }
            const Vec3d frozen_proj = sim.projectile().pos;
            const double frozen_world_t = sim.worldTime();

            for (int i = 0; i < 135; ++i) sim.tick(kDt); // 1.5 seconds of real time while stopped!

            require(sim.worldTime() == frozen_world_t, "Scenario D2: world_dt == 0.0 during time stop");
            for (size_t i = 0; i < sim.enemies().size(); ++i) {
                scenario_d_timestop_enemy_motion_m = std::max(
                    scenario_d_timestop_enemy_motion_m,
                    length(sim.enemies()[i].pos - frozen_pos[i]));
                scenario_d_timestop_attack_delta = std::max(
                    scenario_d_timestop_attack_delta,
                    std::abs(sim.enemies()[i].attack_progress - frozen_atk[i]));
            }
            scenario_d_timestop_proj_motion_m = length(sim.projectile().pos - frozen_proj);
            require(scenario_d_timestop_enemy_motion_m == 0.0, "Scenario D2: zero enemy motion during time stop");
            require(scenario_d_timestop_proj_motion_m == 0.0, "Scenario D2: zero projectile motion during time stop");
            require(scenario_d_timestop_attack_delta == 0.0, "Scenario D2: zero attack progress during time stop");

            // Release spell -> time resumes cleanly to 1.0x and full color.
            require(sim.releaseSpell(50.0), "Scenario D2: releaseSpell");
            // Clear cue so phase isn't CueBulletTime if enemy survived, or check bullet_mode != Spellcast.
            if (sim.activeCue().has_value()) {
                sim.submitCueAction(true); // dodge out of cue to verify full 1.0x resume
            }
            scenario_d_resume_scale = sim.timeScale();
            require(std::abs(sim.timeScale() - 1.0) < 1e-9, "Scenario D2: resumed to 1.0x on spell release");
            require(!sim.worldGreyscale(), "Scenario D2: greyscale off after spell release");
        }

        // ===================================================================
        // Scenario E: Continuous enemy locomotion (> 0.5m), phantom walls
        //             locked during combat & unlocked on clear, frameChange
        //             invariance (< 1e-4 m, 0 false swings), 0.0m STAGE return
        // ===================================================================
        double scenario_e_min_enemy_travel_m = 0.0;
        bool scenario_e_walls_locked_during = false;
        bool scenario_e_walls_unlocked_after = false;
        int scenario_e_blocked_exits = 0;
        double scenario_e_max_hand_err_m = 0.0;
        int scenario_e_false_swings = 0;
        double scenario_e_stage_return_err_m = 0.0;
        int scenario_e_max_cues = 0;
        {
            RhythmSentenceSim sim;
            require(sim.configurePlayspace(phys_room, stage, start_head), "Scenario E playspace");
            sim.startEncounter(bm_advancing, makeRoster());

            scenario_e_walls_locked_during = sim.phantomWalls().locked;
            require(scenario_e_walls_locked_during, "Scenario E: phantom walls locked on encounter start");

            // Attempt to exit the arena while locked -> must be clamped.
            const Vec3d exit_attempt{9.5, 0.0, 0.0};
            const Vec3d clamped = sim.tryMovePlayerWorld(exit_attempt);
            require(clamped.x <= sim.phantomWalls().max_x, "Scenario E: phantom walls blocked exit");
            scenario_e_blocked_exits = sim.phantomWalls().blocked_exit_attempts;
            require(scenario_e_blocked_exits >= 1, "Scenario E: blocked exit attempt recorded");

            // Let enemies move and fight until all 3 are defeated via on-beat cues + combos.
            // First let them strafe/circle for 1.2s so every enemy builds substantial locomotion.
            for (int step = 0; step < 1800 && sim.phase() != SentencePhase::EncounterCleared; ++step) {
                const RigidPose prev_pose = sim.stageToWorld();
                sim.tick(kDt);
                checkHandInvariance(prev_pose, sim.stageToWorld(), sim.frameChange(),
                                    scenario_e_max_hand_err_m, scenario_e_false_swings);

                // Verify NavigationGuide stays inside clearWalkingRoom bounds.
                const auto& cr = sim.clearRoom();
                const auto& ng = sim.navigationGuide();
                require(std::abs(ng.recommended_stage_pos.x - cr.center.x) <= cr.area.width * 0.5 + 1e-4,
                        "Scenario E: nav guide X within ClearRoom");
                require(std::abs(ng.recommended_stage_pos.z - cr.center.z) <= cr.area.depth * 0.5 + 1e-4,
                        "Scenario E: nav guide Z within ClearRoom");

                // Once every enemy has traveled > 0.65m, resolve cues on beat and combo them down.
                if (sim.minEnemyTravelM() > 0.65) {
                    if (sim.phase() == SentencePhase::CueBulletTime && sim.activeCue().has_value()) {
                        const double beat_t = sim.activeCue()->beat_time_s;
                        sim.submitCueAction(false, beat_t);
                    } else if (sim.phase() == SentencePhase::SameEnemyCombo) {
                        sim.submitComboStrike(45.0);
                    }
                } else {
                    // Dodge early cues so enemies keep circling and moving freely.
                    if (sim.phase() == SentencePhase::CueBulletTime && sim.activeCue().has_value()) {
                        sim.submitCueAction(true);
                    }
                }
            }

            require(sim.phase() == SentencePhase::EncounterCleared, "Scenario E: encounter cleared");
            require(sim.livingEnemies() == 0, "Scenario E: all enemies defeated");
            scenario_e_min_enemy_travel_m = sim.minEnemyTravelM();
            require(scenario_e_min_enemy_travel_m > 0.5, "Scenario E: min_enemy_travel_m > 0.5m");

            scenario_e_walls_unlocked_after = !sim.phantomWalls().locked;
            require(scenario_e_walls_unlocked_after, "Scenario E: phantom walls unlocked on clear");

            // After clear, walking past former wall bounds is now permitted.
            const Vec3d free_walk = sim.tryMovePlayerWorld(exit_attempt);
            require(std::abs(free_walk.x - exit_attempt.x) < 1e-9, "Scenario E: free exit after wall dissolve");

            // Tick 2.5s to let stage_to_world return cleanly to STAGE anchor (0.0 m error).
            for (int i = 0; i < 225; ++i) {
                const RigidPose prev_pose = sim.stageToWorld();
                sim.tick(kDt);
                checkHandInvariance(prev_pose, sim.stageToWorld(), sim.frameChange(),
                                    scenario_e_max_hand_err_m, scenario_e_false_swings);
            }
            scenario_e_stage_return_err_m = sim.stageReturnErrorM();
            scenario_e_max_cues = sim.maxConcurrentCues();

            require(scenario_e_max_hand_err_m < 1e-4, "Scenario E: frameChange invariance < 1e-4 m");
            require(scenario_e_false_swings == 0, "Scenario E: 0 false swings");
            require(scenario_e_stage_return_err_m == 0.0, "Scenario E: 0.0 m STAGE anchor return");
            require(scenario_e_max_cues == 1, "Scenario E: max_concurrent_cues == 1");
        }

        // Single-line JSON metrics summary
        std::ostringstream js;
        js << std::fixed << std::setprecision(6)
           << "{"
           << "\"status\":\"PASS\","
           << "\"beatmaps_loaded\":2,"
           << "\"advancing_notes\":" << bm_advancing.notes.size() << ","
           << "\"combat_notes\":" << bm_combat.notes.size() << ","
           << "\"max_concurrent_cues\":" << std::max(scenario_a_max_cues, scenario_e_max_cues) << ","
           << "\"scenario_a_same_enemy_combo_hits\":" << scenario_a_combo_hits << ","
           << "\"scenario_a_combo_target_id\":" << scenario_a_target_id << ","
           << "\"scenario_b_offbeat_next_enemy\":" << scenario_b_offbeat_next << ","
           << "\"scenario_b_dodge_next_enemy\":" << scenario_b_dodge_next << ","
           << "\"scenario_b_combo_hits\":" << scenario_b_combo_hits << ","
           << "\"scenario_c_reload_time_scale\":" << scenario_c_reload_scale << ","
           << "\"scenario_c_world_greyscale\":" << (scenario_c_greyscale_during ? "true" : "false") << ","
           << "\"scenario_c_player_full_color\":" << (scenario_c_player_color_during ? "true" : "false") << ","
           << "\"scenario_c_hp_loss_on_stall\":" << scenario_c_hp_loss << ","
           << "\"scenario_c_post_damage_time_scale\":" << scenario_c_post_hit_scale << ","
           << "\"scenario_c_post_damage_greyscale\":" << (scenario_c_greyscale_after_hit ? "true" : "false") << ","
           << "\"scenario_d_rune_scales\":["
           << scenario_d_scales[0] << "," << scenario_d_scales[1] << ","
           << scenario_d_scales[2] << "," << scenario_d_scales[3] << "],"
           << "\"scenario_d_early_damage_interrupt\":" << (scenario_d_early_interrupt_ok ? "true" : "false") << ","
           << "\"scenario_d_timestop_enemy_motion_m\":" << scenario_d_timestop_enemy_motion_m << ","
           << "\"scenario_d_timestop_proj_motion_m\":" << scenario_d_timestop_proj_motion_m << ","
           << "\"scenario_d_timestop_attack_delta\":" << scenario_d_timestop_attack_delta << ","
           << "\"scenario_d_resume_time_scale\":" << scenario_d_resume_scale << ","
           << "\"scenario_e_min_enemy_travel_m\":" << scenario_e_min_enemy_travel_m << ","
           << "\"scenario_e_walls_locked_during\":" << (scenario_e_walls_locked_during ? "true" : "false") << ","
           << "\"scenario_e_walls_unlocked_after\":" << (scenario_e_walls_unlocked_after ? "true" : "false") << ","
           << "\"scenario_e_blocked_exits\":" << scenario_e_blocked_exits << ","
           << "\"scenario_e_frame_change_max_err_m\":" << scenario_e_max_hand_err_m << ","
           << "\"scenario_e_false_swings\":" << scenario_e_false_swings << ","
           << "\"scenario_e_stage_return_err_m\":" << scenario_e_stage_return_err_m
           << "}";
        std::cout << js.str() << "\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "{\"status\":\"FAIL\",\"error\":\"" << ex.what() << "\"}\n";
        return 1;
    }
}
