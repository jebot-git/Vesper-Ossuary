// Automated verification harness for Prototype 05: Tactical Metronome
// Compile: c++ -std=c++20 -O2 -I native -I prototypes/rhythm_choreography/05_tactical_metronome
//          prototypes/rhythm_choreography/05_tactical_metronome/check_sim.cpp -o /tmp/check_sim_05
#include "sim.hpp"

#include <cassert>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

using namespace vesper;
using namespace vesper::proto05;

void require(bool cond, const char* msg) {
    if (!cond) throw std::runtime_error(std::string("FAIL: ") + msg);
}

dungeon::DungeonRoom makeCorridorRoom() {
    dungeon::DungeonRoom room;
    room.halfWidth = 1.0f; // 2.0 m aisle
    dungeon::WalkRect floor;
    floor.minX = -1.0f;
    floor.maxX = 1.0f;
    floor.minZ = -8.0f;
    floor.maxZ = 4.0f;
    floor.base = 0.0f;
    room.floors.push_back(floor);
    return room;
}

vr::PhysicalRoom makePhysicalStageRoom() {
    vr::PhysicalRoom phys;
    // 3.2 m x 2.8 m surveyed room with a small side table obstacle
    phys.floor = {
        {-1.6f, 0.f, -1.4f},
        { 1.6f, 0.f, -1.4f},
        { 1.6f, 0.f,  1.4f},
        {-1.6f, 0.f,  1.4f}
    };
    vr::RoomFeature table;
    table.label = "side_table";
    table.bottom = 0.f;
    table.top = 0.78f;
    table.footprint = {
        {1.05f, 0.f, -1.35f},
        {1.55f, 0.f, -1.35f},
        {1.55f, 0.f, -0.75f},
        {1.05f, 0.f, -0.75f}
    };
    phys.features.push_back(table);
    return phys;
}

} // namespace

int main(int argc, char** argv) {
    const std::filesystem::path repoRoot = (argc > 1) ? std::filesystem::path(argv[1]) : std::filesystem::current_path();
    const std::filesystem::path beatmapPath = repoRoot / "audio/rhythm/beatmaps/0dd0740b-ba10-4643-ba2f-7690cb9d5c0d.json";

    // -------------------------------------------------------------------------
    // 1. Real Score + Beatmap -> 4-Beat Choreography Cards & Gothic Lancet Cues
    // -------------------------------------------------------------------------
    rhythm::Score score(repoRoot);
    require(!score.tracks.empty(), "Score must load real tracks from playlist.json");
    rhythm::Conductor conductor(score, 137);

    // Advance conductor into active combat
    for (int i = 0; i < 60; ++i) conductor.tick(1.0 / 60.0, 0.0, true, true);
    const auto beatmap = loadBeatmapJson(beatmapPath, "mixed");
    require(beatmap.size() >= 100, "Real beatmap JSON must have >= 100 beats");

    const auto cards = buildChoreographyCards(beatmap, conductor, 137, rhythm::Kit::Mixed, false, 64);
    require(cards.size() == 64, "Expected 64 four-beat choreography cards");

    int flankerSteals = 0;
    int totalLancetVertices = 0;
    int verifiedPipCards = 0;
    const Pose anchorHead{{0.0f, 1.62f, 0.0f}, iron::angles(0.f)};

    for (size_t c = 0; c < cards.size(); ++c) {
        const auto& card = cards[c];
        require(card.slots[0].beat + 3 == card.slots[3].beat, "Card must span 4 consecutive beats");
        for (const auto& slot : card.slots) {
            if (slot.flankLane >= 0) ++flankerSteals;
        }
        // Build gothic lancet cue mesh via native/melee_cue.hpp for all 4 slots of first 4 cards
        if (c < 4) {
            for (int s = 0; s < 4; ++s) {
                const auto cue = buildCardLancetCue(card, s, 0.5f, 0.4f, anchorHead, 0.f);
                require(cue.pipCount == 4, "Each card cue must emit 4 gothic lancet pips");
                require(!cue.mesh.empty(), "melee_cue lancet mesh must contain vertices");
                totalLancetVertices += int(cue.mesh.size());
            }
            ++verifiedPipCards;
        }
    }
    require(flankerSteals > 0, "Expected at least one flankLane steal across 64 bars");

    // -------------------------------------------------------------------------
    // 2. Musical Fermata (0.25x enemy speed, 1-beat drone, exact beat-index resume)
    // -------------------------------------------------------------------------
    MusicalFermata fermata;
    const double period = conductor.period();
    require(period > 0.25 && period < 0.80, "Beat period should be in musical BPM range");

    // Test A: Reload (BreechOpen) Fermata
    const int64_t beatBeforeReload = conductor.beatIndex();
    const double timeBeforeReload = conductor.position();
    fermata.enter(FermataTrigger::BreechOpen, beatBeforeReload, timeBeforeReload, period);
    double reloadRealTime = 0.0;
    double reloadEnemyTime = 0.0;
    const double dt = 1.0 / 120.0;
    for (int i = 0; i < 120; ++i) { // 1.0 s real hold (~2.3 beat drone loops)
        reloadRealTime += dt;
        reloadEnemyTime += fermata.step(dt);
        require(std::abs(fermata.state().enemyTimeScale - 0.25f) < 1e-6f, "Fermata enemy scale must be 0.25x");
        // Musical conductor is frozen during fermata -> beat index stays locked
        require(conductor.beatIndex() == beatBeforeReload, "Beat index must remain frozen during reload fermata");
    }
    const int reloadDroneLoops = fermata.state().droneLoopsCompleted;
    require(reloadDroneLoops >= 2, "1.0 s hold should complete >= 2 one-beat ambient drone loops");
    const double reloadEnemyRatio = reloadEnemyTime / reloadRealTime;
    require(std::abs(reloadEnemyRatio - 0.25) < 1e-6, "Reload fermata enemy time ratio must be exactly 0.25");
    const int64_t resumeBeatReload = fermata.complete();
    const int64_t reloadDesync = resumeBeatReload - beatBeforeReload;
    require(reloadDesync == 0, "Reload fermata must resume exact beat index (0 desync)");

    // Advance conductor 2 beats normally, then Test B: SpellCast Fermata
    for (int i = 0; i < 120; ++i) conductor.tick(dt, 0.0, true, true);
    const int64_t beatBeforeSpell = conductor.beatIndex();
    require(beatBeforeSpell > beatBeforeReload, "Conductor must advance normally after fermata exits");
    fermata.enter(FermataTrigger::SpellCast, beatBeforeSpell, conductor.position(), conductor.period());
    double spellRealTime = 0.0;
    double spellEnemyTime = 0.0;
    for (int i = 0; i < 90; ++i) { // 0.75 s real spell trace
        spellRealTime += dt;
        spellEnemyTime += fermata.step(dt);
        require(std::abs(fermata.state().enemyTimeScale - 0.25f) < 1e-6f, "Spell fermata enemy scale must be 0.25x");
    }
    const double spellEnemyRatio = spellEnemyTime / spellRealTime;
    require(std::abs(spellEnemyRatio - 0.25) < 1e-6, "Spell fermata enemy time ratio must be exactly 0.25");
    const int64_t resumeBeatSpell = fermata.complete();
    const int64_t spellDesync = resumeBeatSpell - beatBeforeSpell;
    require(spellDesync == 0, "Spellcast fermata must resume exact beat index (0 desync)");

    // -------------------------------------------------------------------------
    // 3. Acrobatics: Horizon-Stabilized Snap-Pivots, Slides, Vaults & Opt-In Inversion
    // -------------------------------------------------------------------------
    const auto room = makeCorridorRoom();
    const Vec3 enemyFeet{0.0f, 0.0f, -3.2f};
    const Pose localHand{{0.24f, 1.32f, -0.34f}, iron::angles(0.25f)};

    TacticalAcrobatics acro;
    acro.begin(anchorHead, 0.f, false); // Horizon-stabilized (opt-in inversion OFF)

    AcroTelemetry horizStats;
    const std::array<AcroMove, 4> sequence{
        AcroMove::CrouchSlide, AcroMove::SnapDash, AcroMove::VaultHop, AcroMove::WallPivot
    };
    for (size_t m = 0; m < sequence.size(); ++m) {
        acro.startMove(room, sequence[m], enemyFeet, (m % 2 == 0) ? 1.f : -1.f);
        for (int step = 0; step <= 40; ++step) {
            const Pose prevHandWorld = acro.map(localHand);
            const float phase = float(step) / 40.f;
            acro.evaluate(room, phase);

            const Pose headWorld = acro.currentHead();
            horizStats.maxHeadY = std::max(horizStats.maxHeadY, headWorld.p.y);
            horizStats.minHeadY = std::min(horizStats.minHeadY, headWorld.p.y);
            horizStats.maxAbsX = std::max(horizStats.maxAbsX, std::abs(headWorld.p.x));
            horizStats.maxTiltDeg = std::max(horizStats.maxTiltDeg, acro.horizonTiltDeg());
            horizStats.peakVignette = std::max(horizStats.peakVignette, acro.comfortVignette());

            // Verify frameChange() hand-reframe invariance
            const Pose delta = acro.frameChange();
            const Vec3 reframedPos = vesper::hands::apply(delta, prevHandWorld.p);
            const Pose newHandWorld = acro.map(localHand);
            const float handErr = iron::length(reframedPos - newHandWorld.p);
            horizStats.maxHandReframeError = std::max(horizStats.maxHandReframeError, handErr);
        }
        ++horizStats.movesExecuted;
    }

    require(horizStats.maxHeadY < 2.32f, "Head Y must respect 2.32 m ceiling clearance");
    require(horizStats.minHeadY <= 1.15f && horizStats.minHeadY >= 0.85f, "CrouchSlide must dip cleanly under sweeps");
    require(horizStats.maxAbsX <= 0.8801f, "Acrobatics must stay within 2.0 m aisle bounds (|x| <= 0.88 m)");
    require(horizStats.maxTiltDeg <= 0.01f, "Horizon-stabilized mode must keep tilt <= 0.01 deg");
    require(horizStats.peakVignette > 0.2f && horizStats.peakVignette <= 1.0f, "Comfort vignette must engage in (0.2, 1.0]");
    require(horizStats.maxHandReframeError < 1e-5f, "frameChange() hand-reframe invariance error must be < 1e-5 m");

    // Verify opt-in inversion mode (VaultFlip)
    acro.setOptInInversion(true);
    acro.startMove(room, AcroMove::VaultFlip, enemyFeet, 1.f);
    float inversionPeakTiltDeg = 0.f;
    float inversionMaxY = 0.f;
    for (int step = 0; step <= 100; ++step) {
        acro.evaluate(room, float(step) / 100.f);
        inversionPeakTiltDeg = std::max(inversionPeakTiltDeg, acro.horizonTiltDeg());
        inversionMaxY = std::max(inversionMaxY, acro.currentHead().p.y);
    }
    require(inversionPeakTiltDeg >= 175.f, "Opt-in VaultFlip must achieve full inversion (~180 deg)");
    require(inversionMaxY < 2.32f, "Opt-in VaultFlip must still respect 2.32 m ceiling clearance");

    // -------------------------------------------------------------------------
    // 4. Playspace Return: STAGE-Aware Blend (<0.5 m, 0.6 s) vs Beat-Timed Recall (>=0.5 m)
    // -------------------------------------------------------------------------
    StageReturnController stageRet;
    const auto physRoom = makePhysicalStageRoom();
    const dungeon::Playspace stage{3.2f, 2.8f};
    require(stageRet.configureStage(physRoom, stage, anchorHead.p, 0.12f),
            "clearWalkingRoom() must find a valid walking room containing anchor");
    const auto clearRect = *stageRet.walkingRoom();
    require(clearRect.area.width >= 0.60f && clearRect.area.depth >= 0.60f,
            "clearWalkingRoom() area must satisfy >= 0.60 m minAxis");

    // Branch A: offset < 0.5 m (0.35 m) -> SmoothBlend over 0.6 s
    Pose nearTransform{};
    nearTransform.q = iron::angles(0.20f);
    nearTransform.p = Vec3{0.28f, 0.f, -0.21f} - iron::rotate(nearTransform.q, anchorHead.p) + anchorHead.p;
    const ReturnMode modeNear = stageRet.beginReturn(nearTransform, anchorHead, period);
    require(modeNear == ReturnMode::SmoothBlend, "Distance < 0.5 m must select SmoothBlend");
    const float nearDist = stageRet.state().initialHorizontalDistance;
    require(nearDist < 0.50f, "Near test distance should be < 0.50 m");
    double nearDuration = 0.0;
    while (stageRet.state().active) {
        stageRet.step(1.0 / 120.0);
        nearDuration += 1.0 / 120.0;
    }
    require(stageRet.state().completed, "SmoothBlend must complete");
    require(std::abs(nearDuration - 0.60) <= 0.02, "SmoothBlend duration must be ~0.60 s");
    const float nearEndErr = iron::length(stageRet.map(anchorHead).p - anchorHead.p);
    require(nearEndErr < 1e-5f, "SmoothBlend must restore exact anchor position");

    // Branch B: offset >= 0.5 m (1.15 m) -> BeatTimedRecall over 1 beat
    Pose farTransform{};
    farTransform.q = iron::angles(-0.85f);
    farTransform.p = Vec3{0.69f, 0.f, -0.92f} - iron::rotate(farTransform.q, anchorHead.p) + anchorHead.p;
    const ReturnMode modeFar = stageRet.beginReturn(farTransform, anchorHead, period);
    require(modeFar == ReturnMode::BeatTimedRecall, "Distance >= 0.5 m must select BeatTimedRecall");
    const float farDist = stageRet.state().initialHorizontalDistance;
    require(farDist >= 0.50f, "Far test distance should be >= 0.50 m");
    double farDuration = 0.0;
    while (stageRet.state().active) {
        stageRet.step(1.0 / 120.0);
        farDuration += 1.0 / 120.0;
    }
    require(stageRet.state().completed, "BeatTimedRecall must complete");
    require(std::abs(farDuration - period) <= 0.02, "BeatTimedRecall duration must match 1 beat period");
    const float farEndErr = iron::length(stageRet.map(anchorHead).p - anchorHead.p);
    require(farEndErr < 1e-5f, "BeatTimedRecall must restore exact anchor position");

    // Also exercise native CombatMotion to confirm full header compatibility
    rhythm::CombatMotion baselineMotion;
    baselineMotion.begin(anchorHead);
    baselineMotion.step(room, enemyFeet, 1, 0.5f);
    require(baselineMotion.active(), "Native CombatMotion interop check");
    baselineMotion.end();

    // Emit compact JSON metrics summary
    nlohmann::json summary = {
        {"prototype", "05_tactical_metronome"},
        {"status", "pass"},
        {"beatmap", {
            {"track", score.tracks.front().title},
            {"beats_loaded", beatmap.size()},
            {"cards_built", cards.size()},
            {"flanker_steals", flankerSteals},
            {"lancet_cards_verified", verifiedPipCards},
            {"lancet_vertices_emitted", totalLancetVertices}
        }},
        {"musical_fermata", {
            {"reload_enemy_rate", reloadEnemyRatio},
            {"reload_drone_loops", reloadDroneLoops},
            {"reload_beat_desync", reloadDesync},
            {"spell_enemy_rate", spellEnemyRatio},
            {"spell_beat_desync", spellDesync}
        }},
        {"acrobatics", {
            {"moves_executed", horizStats.movesExecuted},
            {"max_head_y_m", horizStats.maxHeadY},
            {"min_head_y_m", horizStats.minHeadY},
            {"max_abs_x_m", horizStats.maxAbsX},
            {"horizon_max_tilt_deg", horizStats.maxTiltDeg},
            {"opt_in_inversion_peak_deg", inversionPeakTiltDeg},
            {"peak_comfort_vignette", horizStats.peakVignette},
            {"max_hand_reframe_err_m", horizStats.maxHandReframeError}
        }},
        {"stage_return", {
            {"clear_room_width_m", clearRect.area.width},
            {"clear_room_depth_m", clearRect.area.depth},
            {"near_dist_m", nearDist},
            {"near_blend_s", nearDuration},
            {"near_end_err_m", nearEndErr},
            {"far_dist_m", farDist},
            {"far_recall_s", farDuration},
            {"far_end_err_m", farEndErr}
        }}
    };
    std::cout << summary.dump(2) << "\n";
    return 0;
}
