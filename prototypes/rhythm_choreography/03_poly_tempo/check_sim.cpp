// Prototype 03: Polyrhythmic Dual-Hand Conductor — automated C++20 verification harness.
// Compile:
//   c++ -std=c++20 -O2 -I native -I /home/blux/de-xr/Iron-Soldier-XR/include prototypes/rhythm_choreography/03_poly_tempo/check_sim.cpp -o /tmp/check_sim_03
// Run from repo root:
//   /tmp/check_sim_03 [audio/rhythm/beatmaps/<id>.json]

#include "sim.hpp"

#include <cassert>
#include <cmath>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace vesper::proto::poly_tempo;

namespace {

vesper::dungeon::DungeonRoom makeCorridorRoom() {
    vesper::dungeon::DungeonRoom room{};
    room.halfWidth = 1.0f; // 2.0 m corridor aisle
    vesper::dungeon::WalkRect floor{};
    floor.minX = -1.0f;
    floor.maxX = 1.0f;
    floor.minZ = -8.0f;
    floor.maxZ = 8.0f;
    floor.base = 0.0f;
    room.floors.push_back(floor);
    return room;
}

PhysicalRoom makeStagePhysicalRoom() {
    PhysicalRoom phys{};
    phys.floor = {
        {-1.4f, 0.0f, -1.4f},
        { 1.4f, 0.0f, -1.4f},
        { 1.4f, 0.0f,  1.4f},
        {-1.4f, 0.0f,  1.4f},
    };
    return phys;
}

void require(bool cond, const std::string& msg) {
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        std::exit(1);
    }
}

} // namespace

int main(int argc, char** argv) {
    const std::filesystem::path root = std::filesystem::current_path();
    const std::filesystem::path beatmapPath = (argc > 1)
        ? std::filesystem::path(argv[1])
        : (root / "audio/rhythm/beatmaps/0dd0740b-ba10-4643-ba2f-7690cb9d5c0d.json");

    // 1. Load real Score + Conductor + Beatmap JSON.
    Score score(root);
    require(!score.tracks.empty(), "playlist.json loaded no tracks");
    Conductor conductor(score);
    const BeatmapChart chart = BeatmapChart::load(beatmapPath);
    require(chart.notes.size() >= 64, "beatmap has fewer than 64 notes");

    // Find a beat window with both low-energy and high-energy phrases so we exercise
    // both half-time and 3:2 triplet caster subdivisions as well as wall-run & corkscrew.
    size_t startIdx = 0;
    for (size_t i = 0; i + 64 < chart.notes.size(); ++i) {
        bool hasLow = false, hasHigh = false;
        for (size_t j = i; j < i + 64; ++j) {
            if (chart.notes[j].energy < 0.55f) hasLow = true;
            if (chart.notes[j].energy >= 0.65f) hasHigh = true;
        }
        if (hasLow && hasHigh) {
            startIdx = i;
            break;
        }
    }

    // Fast-forward conductor into the selected track's start window.
    const double startTimeS = chart.notes[startIdx].timeS;
    while (conductor.position() + 0.05 < startTimeS) {
        conductor.tick(0.05, 0.05, true, true);
    }

    // 2. Build 2.0 m dungeon corridor & STAGE physical room.
    const auto room = makeCorridorRoom();
    const auto physRoom = makeStagePhysicalRoom();
    const vesper::dungeon::Playspace stage{2.4f, 2.4f};
    const Pose anchor{{0.0f, 1.66f, 0.25f}, iron::angles(0.0f)};

    // Also verify native CombatMotion compiles and runs cleanly with the same room/anchor.
    CombatMotion nativeBaseline;
    nativeBaseline.begin(anchor);
    nativeBaseline.step(room, {0.0f, 0.0f, -1.6f}, 1, 0.35f);
    require(nativeBaseline.active(), "native CombatMotion failed to activate");

    // 3. Initialize Prototype 03 PolyCombatMotion + ElasticRubato.
    PolyCombatMotion motion;
    motion.begin(anchor, physRoom, stage);
    require(motion.stageFootprint().has_value(), "clearWalkingRoom() failed to solve STAGE footprint");
    const auto footprint = *motion.stageFootprint();
    require(footprint.area.width >= 1.8f && footprint.area.depth >= 1.8f,
            "STAGE clearWalkingRoom() area unexpectedly small");

    ElasticRubato rubato;
    DualHandMetrics dual{};
    MotionMetrics mm{};

    const Pose leftHandExp{{-0.24f, 1.32f, -0.08f}, iron::angles(0.15f, -0.1f, 0.05f)};
    const Pose rightHandExp{{ 0.26f, 1.35f, -0.12f}, iron::angles(-0.12f, 0.08f, -0.04f)};
    Pose prevLeftWorld = motion.map(leftHandExp);
    Pose prevRightWorld = motion.map(rightHandExp);

    const std::array<Vec3, 3> residents{{
        { 0.00f, 0.0f, -1.80f}, // Lead
        {-0.65f, 0.0f, -1.45f}, // Left flanker
        { 0.65f, 0.0f, -1.45f}, // Right flanker
    }};

    // 4. Simulate 64 beats at 120 Hz fixed real-time step.
    constexpr double dt = 1.0 / 120.0;
    const size_t endIdx = std::min(chart.notes.size() - 2, startIdx + 64);
    double musicTime = chart.notes[startIdx].timeS;
    size_t curIdx = startIdx;
    int64_t lastScoredBeat = -1;
    int64_t lastCasterStrokeKey = -1;
    int64_t lastFlankerBeat = -1;
    int64_t lastMotionBeat = -1;
    bool reloadTriggered = false;
    bool spellTriggered = false;
    size_t steps = 0;

    while (curIdx < endIdx && steps < 25000) {
        ++steps;
        const auto& curNote = chart.notes[curIdx];
        const auto& nextNote = chart.notes[curIdx + 1];
        const double beatPeriod = std::max(0.25, nextNote.timeS - curNote.timeS);
        const int64_t relBeat = curNote.beat - chart.notes[startIdx].beat;

        // Trigger Elastic Rubato on reload (relBeat 16) and spellcast (relBeat 36).
        if (!reloadTriggered && relBeat == 16 && !rubato.active()) {
            rubato.trigger(RubatoCause::Reload, curNote.beat, beatPeriod);
            reloadTriggered = true;
        }
        if (!spellTriggered && relBeat == 36 && !rubato.active()) {
            rubato.trigger(RubatoCause::Spellcast, curNote.beat, beatPeriod);
            spellTriggered = true;
        }

        const double musicDt = rubato.step(dt);
        musicTime += musicDt;
        conductor.tick(std::min(0.05, musicDt), 0.0, true, true);

        while (curIdx + 1 < endIdx && musicTime >= chart.notes[curIdx + 1].timeS) {
            ++curIdx;
        }

        const auto& activeNote = chart.notes[curIdx];
        const auto& following = chart.notes[curIdx + 1];
        const double activePeriod = std::max(0.25, following.timeS - activeNote.timeS);
        const double beatPhase = std::clamp((musicTime - activeNote.timeS) / activePeriod, 0.0, 0.9999);
        const double contBeat = static_cast<double>(activeNote.beat) + beatPhase;

        // Score Weapon Hand (Right — quarter-note accents on even beats).
        const Note solo = conductor.challenge(137, activeNote.beat, Kit::Mixed);
        bool weaponHitThisTick = false;
        if (activeNote.beat != lastScoredBeat && beatPhase < 0.12) {
            lastScoredBeat = activeNote.beat;
            if (solo.action != Action::Rest && !activeNote.rest) {
                ++dual.weaponQuarterTotal;
                ++dual.weaponQuarterHits;
                weaponHitThisTick = true;
            }
        }

        // Score Casting Hand (Left — half-time or 3:2 triplet timedStrokes).
        const CasterWindow cw = PolySplitStream::evaluateCasterStroke(
            contBeat, activePeriod, rubato.rate(), activeNote.energy);
        const int64_t strokeKey = static_cast<int64_t>(std::llround(cw.targetBeatPos * 6.0));
        if (cw.hit && strokeKey != lastCasterStrokeKey && !activeNote.rest) {
            lastCasterStrokeKey = strokeKey;
            ++dual.casterTimedStrokes;
            if (cw.mode == CasterSubdivision::Triplet3over2) {
                ++dual.casterTripletHits;
            } else {
                ++dual.casterHalfTimeHits;
            }
            if (weaponHitThisTick) ++dual.simultaneousDualBeats;
        }

        // Score Flanker off-beat syncopations (+0.5 upbeat).
        Performance perf{activeNote.energy, activeNote.accent, activeNote.phrase,
                         activeNote.phraseStart, activeNote.rest};
        const FlankerSyncopation flank = PolySplitStream::flankerAt(perf, solo);
        if (flank.lane >= 0 && activeNote.beat != lastFlankerBeat && beatPhase >= 0.45 && beatPhase <= 0.58) {
            lastFlankerBeat = activeNote.beat;
            ++dual.flankerSyncopations;
            ++dual.flankerCounters;
        }

        // Step PolyCombatMotion (Banked Wall-Run & Corkscrew Dash).
        motion.stepCombat(room, residents[0], activeNote.beat, static_cast<float>(beatPhase),
                          activeNote.energy, activeNote.accent, residents);

        if ((activeNote.beat % 2) == 1 && activeNote.beat != lastMotionBeat) {
            lastMotionBeat = activeNote.beat;
            if (motion.maneuver() == PolyManeuver::BankedWallRun) ++mm.wallRuns;
            else if (motion.maneuver() == PolyManeuver::CorkscrewDash) ++mm.corkscrewDashes;
            else if (motion.maneuver() == PolyManeuver::GroundedGlide) ++mm.groundedGlides;
        }

        // Measure comfort, clearances, and frameChange() hand-reframe invariance.
        const Pose worldHead = motion.map(anchor);
        const float rDeg = rollDegrees(worldHead.q);
        mm.maxRollDeg = std::max(mm.maxRollDeg, rDeg);
        mm.maxHeadYM = std::max(mm.maxHeadYM, worldHead.p.y);
        const float wallClr = room.halfWidth - std::abs(worldHead.p.x);
        mm.minWallClearanceM = std::min(mm.minWallClearanceM, wallClr);

        const Pose fc = motion.frameChange();
        const Pose curLeftWorld = motion.map(leftHandExp);
        const Pose curRightWorld = motion.map(rightHandExp);
        const Pose reframedLeft{vesper::hands::apply(fc, prevLeftWorld.p),
                                iron::compose(fc.q, prevLeftWorld.q)};
        const Pose reframedRight{vesper::hands::apply(fc, prevRightWorld.p),
                                 iron::compose(fc.q, prevRightWorld.q)};

        mm.maxReframePosErrM = std::max(mm.maxReframePosErrM, iron::length(reframedLeft.p - curLeftWorld.p));
        mm.maxReframePosErrM = std::max(mm.maxReframePosErrM, iron::length(reframedRight.p - curRightWorld.p));
        mm.maxReframeAngErrRad = std::max(mm.maxReframeAngErrRad, quatAngleRad(reframedLeft.q, curLeftWorld.q));
        mm.maxReframeAngErrRad = std::max(mm.maxReframeAngErrRad, quatAngleRad(reframedRight.q, curRightWorld.q));

        prevLeftWorld = curLeftWorld;
        prevRightWorld = curRightWorld;
    }

    // 5. Cease Combat -> Ghost-Step Collapse over 1.5 s.
    motion.ceaseCombat();
    float peakGhostAlpha = 0.0f;
    float elapsedReturn = 0.0f;
    while (motion.returning() && elapsedReturn < 3.0f) {
        motion.stepReturn(static_cast<float>(dt));
        elapsedReturn += static_cast<float>(dt);
        peakGhostAlpha = std::max(peakGhostAlpha, motion.ghostAlpha());

        const Pose fc = motion.frameChange();
        const Pose curLeftWorld = motion.map(leftHandExp);
        const Pose reframedLeft{vesper::hands::apply(fc, prevLeftWorld.p),
                                iron::compose(fc.q, prevLeftWorld.q)};
        mm.maxReframePosErrM = std::max(mm.maxReframePosErrM, iron::length(reframedLeft.p - curLeftWorld.p));
        mm.maxReframeAngErrRad = std::max(mm.maxReframeAngErrRad, quatAngleRad(reframedLeft.q, curLeftWorld.q));
        prevLeftWorld = curLeftWorld;
    }

    const Pose finalHead = motion.map(anchor);
    mm.returnDurationS = elapsedReturn;
    mm.finalAnchorPosErrM = iron::length(finalHead.p - anchor.p);
    mm.finalAnchorAngErrRad = quatAngleRad(finalHead.q, anchor.q);
    mm.ghostCompleted = (!motion.active() && !motion.returning() && peakGhostAlpha > 0.9f);

    // 6. Hard Assertions.
    require(dual.weaponQuarterHits > 0, "No weapon quarter-note hits recorded");
    require(dual.casterHalfTimeHits > 0, "No caster half-time timedStrokes recorded");
    require(dual.casterTripletHits > 0, "No caster 3:2 triplet timedStrokes recorded");
    require(dual.flankerSyncopations > 0, "No flanker off-beat syncopations recorded");

    require(rubato.history().size() == 2, "Expected 2 completed rubato episodes (Reload + Spellcast)");
    double maxBarSyncErr = 0.0;
    double minRubatoRate = 1.0;
    double avgStretch = 0.0;
    for (const auto& ep : rubato.history()) {
        require(ep.minRate >= 0.345 && ep.minRate <= 0.360, "Rubato nadir rate outside ~0.35x");
        require(ep.stretchRatio >= 2.25 && ep.stretchRatio <= 2.75, "Rubato beat stretch outside ~2.5x");
        require(ep.barSyncErrorBeats < 1e-4, "Rubato broke musical bar sync");
        maxBarSyncErr = std::max(maxBarSyncErr, ep.barSyncErrorBeats);
        minRubatoRate = std::min(minRubatoRate, ep.minRate);
        avgStretch += ep.stretchRatio;
    }
    avgStretch /= static_cast<double>(rubato.history().size());

    require(mm.wallRuns > 0 && mm.corkscrewDashes > 0, "Expected both wall-runs and corkscrew dashes");
    require(mm.maxRollDeg <= kMaxComfortRollDeg + 1e-3f, "Roll exceeded 28 deg VR comfort bound");
    require(mm.maxHeadYM < kCeilingVaultM && mm.maxHeadYM <= kMaxHeadYM + 1e-3f,
            "Head exceeded 2.32 m ceiling clearance");
    require(mm.minWallClearanceM >= kWallClearanceM - 1e-3f, "Corridor wall clearance violated");
    require(mm.maxReframePosErrM < 1e-4f && mm.maxReframeAngErrRad < 1e-4f,
            "frameChange() hand-reframe invariance violated");

    require(mm.ghostCompleted, "Ghost-Step Collapse did not complete cleanly");
    require(std::abs(mm.returnDurationS - kGhostReturnDurationS) < 0.02f,
            "Ghost-Step Collapse duration deviated from 1.5 s");
    require(mm.finalAnchorPosErrM < 1e-5f && mm.finalAnchorAngErrRad < 1e-5f,
            "Final pose did not collapse exactly to anchor");

    // 7. Print compact JSON metrics summary to stdout.
    nlohmann::json out = {
        {"prototype", "03_poly_tempo"},
        {"status", "PASS"},
        {"beatmap", beatmapPath.filename().string()},
        {"beats_simulated", endIdx - startIdx},
        {"dual_hand", {
            {"weapon_quarter_hits", dual.weaponQuarterHits},
            {"caster_halftime_hits", dual.casterHalfTimeHits},
            {"caster_triplet_hits", dual.casterTripletHits},
            {"caster_timed_strokes", dual.casterTimedStrokes},
            {"flanker_syncopations", dual.flankerSyncopations},
            {"simultaneous_dual_beats", dual.simultaneousDualBeats}
        }},
        {"rubato", {
            {"episodes", rubato.history().size()},
            {"reload_stretch_x", rubato.history()[0].stretchRatio},
            {"spellcast_stretch_x", rubato.history()[1].stretchRatio},
            {"avg_stretch_x", avgStretch},
            {"min_rate", minRubatoRate},
            {"max_bar_sync_error_beats", maxBarSyncErr}
        }},
        {"acrobatics", {
            {"wall_runs", mm.wallRuns},
            {"corkscrew_dashes", mm.corkscrewDashes},
            {"grounded_glides", mm.groundedGlides},
            {"max_roll_deg", mm.maxRollDeg},
            {"max_head_y_m", mm.maxHeadYM},
            {"min_wall_clearance_m", mm.minWallClearanceM},
            {"reframe_pos_err_m", mm.maxReframePosErrM},
            {"reframe_ang_err_rad", mm.maxReframeAngErrRad}
        }},
        {"ghost_step_return", {
            {"stage_width_m", footprint.area.width},
            {"stage_depth_m", footprint.area.depth},
            {"return_duration_s", mm.returnDurationS},
            {"peak_ghost_alpha", peakGhostAlpha},
            {"final_anchor_pos_err_m", mm.finalAnchorPosErrM},
            {"final_anchor_ang_err_rad", mm.finalAnchorAngErrRad}
        }}
    };
    std::cout << out.dump(2) << "\n";
    return 0;
}
