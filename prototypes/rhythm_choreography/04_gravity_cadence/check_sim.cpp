// Standalone C++20 verification harness for Prototype 04: Gravity Cadence.
// Compiles against native/ headers and exercises a real beatmap in audio/rhythm/beatmaps/.
#include "sim.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace vesper;
using namespace vesper::vr;
using namespace vesper::vr::rhythm;
using namespace vesper::vr::rhythm::proto04;

namespace {

dungeon::DungeonRoom makeCorridorRoom() {
    dungeon::DungeonRoom room{};
    room.halfWidth = 1.0f; // 2.0 m corridor: x in [-1.0, +1.0]
    dungeon::WalkRect floor{};
    floor.minX = -1.0f;
    floor.maxX = 1.0f;
    floor.minZ = -8.0f;
    floor.maxZ = 8.0f;
    floor.base = 0.0f;
    floor.surface = dungeon::Surface::Stone;
    room.floors.push_back(floor);
    return room;
}

ClearRoom makeStagePlayspace() {
    PhysicalRoom physical{};
    physical.floor = {
        {-1.0f, 0.0f, -1.0f},
        { 1.0f, 0.0f, -1.0f},
        { 1.0f, 0.0f,  1.0f},
        {-1.0f, 0.0f,  1.0f}
    };
    dungeon::Playspace stage{2.0f, 2.0f};
    iron::Vec3 head{0.0f, 1.66f, 0.0f};
    auto clear = clearWalkingRoom(physical, stage, head, 0.12f);
    if (!clear) throw std::runtime_error("clearWalkingRoom failed for standard 2m corridor STAGE");
    return *clear;
}

void require(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "FAIL: " << msg << "\n";
        std::exit(1);
    }
}

struct BeatmapEntry {
    int64_t beat = 0;
    double timeS = 0.0;
    float energy = 0.5f;
    float accent = 0.5f;
    int phrase = 0;
    bool phraseStart = false;
    bool rest = false;
};

std::vector<BeatmapEntry> loadBeatmap(const fs::path& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("Cannot open beatmap: " + path.string());
    const auto doc = nlohmann::json::parse(in);
    std::vector<BeatmapEntry> entries;
    for (const auto& n : doc.at("notes")) {
        BeatmapEntry e{};
        e.beat = n.at("beat").get<int64_t>();
        e.timeS = n.at("time_s").get<double>();
        e.energy = n.value("energy", 0.5f);
        e.accent = n.value("accent", 0.5f);
        e.phrase = n.value("phrase", 0);
        e.phraseStart = n.value("phrase_start", false);
        e.rest = n.contains("mixed") && n.at("mixed").value("action", "") == "rest";
        entries.push_back(e);
    }
    return entries;
}

} // namespace

int main(int argc, char** argv) {
    const fs::path repoRoot = fs::current_path();
    const fs::path beatmapPath = (argc > 1)
        ? fs::path(argv[1])
        : (repoRoot / "audio/rhythm/beatmaps/0dd0740b-ba10-4643-ba2f-7690cb9d5c0d.json");

    // 1. Load real Score (playlist.json) & real beatmap JSON
    Score score(repoRoot);
    require(!score.tracks.empty(), "Score must load real tracks from audio/rhythm/playlist.json");
    Conductor conductor(score, 137);
    const auto beatmap = loadBeatmap(beatmapPath);
    require(beatmap.size() >= 120, "Beatmap must have >= 120 beats");

    const auto room = makeCorridorRoom();
    const auto stage = makeStagePlayspace();

    // Exploration anchor inside STAGE playspace with non-trivial eye height and yaw
    const float preCombatEyeHeight = 1.68f;
    const float preCombatYaw = 0.25f;
    const Pose explorationAnchor{
        {0.10f, preCombatEyeHeight, 2.20f},
        iron::angles(preCombatYaw)
    };

    // 3 enemies in 2 m corridor (Lead + Left/Right Flankers)
    const Vec3 leadEnemy{0.0f, 0.0f, -1.6f};
    const std::array<Vec3, 3> residents{{
        leadEnemy,
        {-0.58f, 0.0f, -2.5f},
        { 0.58f, 0.0f, -2.5f}
    }};

    // Tracked head-relative right hand pose to verify frameChange() hand-reframe invariance
    const Pose localHand{
        {explorationAnchor.p.x + 0.28f, explorationAnchor.p.y - 0.22f, explorationAnchor.p.z - 0.35f},
        iron::angles(preCombatYaw + 0.15f)
    };

    GravityCadenceSim sim{};
    sim.begin(explorationAnchor, room, stage);

    // 2. Step through real beatmap covering low (<0.40), mid (0.40..0.72), and high (>=0.72) energy beats
    unsigned lowBeats = 0, midBeats = 0, highBeats = 0;
    unsigned flankSteals = 0;
    float maxHandReframeErr = 0.0f;
    Pose trackedWorldHand = sim.map(localHand);

    auto verifyReframe = [&](const StepOutput& out) {
        // Apply frameChange() to previous world hand and compare against sim.map(localHand)
        const Pose reframed{
            hands::apply(out.frameDelta, trackedWorldHand.p),
            iron::compose(out.frameDelta.q, trackedWorldHand.q)
        };
        const Pose expected = sim.map(localHand);
        const float err = iron::length(reframed.p - expected.p);
        maxHandReframeErr = std::max(maxHandReframeErr, err);
        trackedWorldHand = expected;
    };

    // Advance Conductor and sim over the first 260 beats of the real beatmap
    const size_t beatLimit = std::min<size_t>(beatmap.size(), 260);
    bool testedReloadApex = false;
    bool testedSpellApex = false;
    bool testedConsecutiveInversionBlock = false;
    float apexFreezeHeightDriftM = 0.0f;
    float maxObservedApexDurationS = 0.0f;
    float observedApexWorldSpeed = 1.0f;
    float observedApexAudioPitch = 1.0f;

    for (size_t i = 0; i < beatLimit; ++i) {
        const auto& b = beatmap[i];
        Performance perf{b.energy, b.accent, b.phrase, b.phraseStart, b.rest};
        const auto tier = GravityCadenceSim::tierForEnergy(perf.energy);
        if (tier == EscalationTier::GroundedParrySlash) ++lowBeats;
        else if (tier == EscalationTier::SlideByVolley) ++midBeats;
        else ++highBeats;

        const Note solo = conductor.challenge(137, b.beat, Kit::Mixed);
        if (flankLane(perf, solo) >= 0) ++flankSteals;

        // Simulate 4 substeps per beat (~0.10 s each)
        for (int s = 0; s < 4; ++s) {
            const float phase = float(s) / 4.0f;
            conductor.tick(0.05, 0.0, true, true);
            const auto out = sim.step(0.05, room, leadEnemy, residents, perf, b.beat, phase);
            verifyReframe(out);

            // In high-energy airborne chains, trigger on-beat kills to extend airtime
            if (tier == EscalationTier::AirborneMultiChain && out.airborne && s == 1) {
                sim.registerKill(true, int(residents.size()));
            }
            // Also verify off-beat kill does NOT extend airtime
            if (tier == EscalationTier::AirborneMultiChain && out.airborne && s == 2) {
                const float before = sim.airtimeBonusS();
                const bool extended = sim.registerKill(false, int(residents.size()));
                require(!extended && sim.airtimeBonusS() == before, "Off-beat kill must not extend airtime");
            }
        }

        // Test 1: Mid-backflip ReloadGesture / BreechFlick Apex Bullet-Time + 2.0 s hard cap
        if (!testedReloadApex && tier == EscalationTier::AirborneMultiChain) {
            testedReloadApex = true;
            // Force a Backflip if last move was not inverted; else step once with PowerSlide first
            if (isInverted(sim.currentMove())) {
                auto prep = sim.step(0.05, room, leadEnemy, residents, perf, b.beat + 1, 0.2f, Move::PowerSlide);
                verifyReframe(prep);
            }
            auto startFlip = sim.step(0.05, room, leadEnemy, residents, perf, b.beat + 2, 0.1f, Move::Backflip);
            verifyReframe(startFlip);
            require(startFlip.move == Move::Backflip, "Expected Backflip entry for reload apex test");

            // Advance toward apex
            for (int k = 0; k < 4; ++k) {
                auto o = sim.step(0.04, room, leadEnemy, residents, perf, b.beat + 2, 0.35f);
                verifyReframe(o);
            }
            require(sim.triggerApexBulletTime(TriggerSource::BreechFlick), "Reload apex trigger failed");

            // Hold for 2.5 s real time (50 steps of 0.05 s) to verify 0.20x speed, 0.45x pitch, height freeze, and 2.0 s hard cap
            float frozenY = -1.0f;
            for (int k = 0; k < 50; ++k) {
                auto o = sim.step(0.05, room, leadEnemy, residents, perf, b.beat + 2, 0.5f);
                verifyReframe(o);
                if (o.apexFrozen) {
                    observedApexWorldSpeed = o.worldSpeed;
                    observedApexAudioPitch = o.audioPitch;
                    if (frozenY < 0.0f) frozenY = o.worldHead.p.y;
                    apexFreezeHeightDriftM = std::max(apexFreezeHeightDriftM, std::abs(o.worldHead.p.y - frozenY));
                    maxObservedApexDurationS = std::max(maxObservedApexDurationS, sim.apexElapsedS());
                }
            }
            require(!sim.apexActive(), "Apex bullet-time must auto-release at 2.0 s cap");
            require(sim.apexCapHits() >= 1, "Apex bullet-time cap hit counter must increment");
            require(std::abs(observedApexWorldSpeed - 0.20f) < 1e-4f, "Apex world speed must be 0.20x");
            require(std::abs(observedApexAudioPitch - 0.45f) < 1e-4f, "Apex audio pitch must be 0.45x");
            require(apexFreezeHeightDriftM < 1e-4f, "Apex gravity freeze must hold head Y constant");
            require(maxObservedApexDurationS <= 2.0001f, "Apex duration must not exceed 2.0 s");

            // Test anti-consecutive-inversion rule: Backflip -> Cartwheel must be blocked!
            if (!testedConsecutiveInversionBlock) {
                testedConsecutiveInversionBlock = true;
                auto blocked = sim.step(0.05, room, leadEnemy, residents, perf, b.beat + 3, 0.1f, Move::Cartwheel);
                verifyReframe(blocked);
                require(!isInverted(blocked.move), "Consecutive inversion (Backflip -> Cartwheel) must be blocked");
                require(sim.inversionBlocks() >= 1, "Inversion block counter must increment");
            }
        }

        // Test 2: Mid-VaultLaunch / Cartwheel Rune Casting (Caster::Writing/Aiming) Apex Bullet-Time
        if (testedReloadApex && !testedSpellApex && tier == EscalationTier::AirborneMultiChain) {
            testedSpellApex = true;
            auto startVault = sim.step(0.05, room, leadEnemy, residents, perf, b.beat + 4, 0.1f, Move::VaultLaunch);
            verifyReframe(startVault);
            for (int k = 0; k < 4; ++k) {
                auto o = sim.step(0.04, room, leadEnemy, residents, perf, b.beat + 4, 0.4f);
                verifyReframe(o);
            }
            require(sim.triggerApexBulletTime(TriggerSource::RuneWriting), "RuneWriting apex trigger failed");
            for (int k = 0; k < 10; ++k) {
                auto o = sim.step(0.05, room, leadEnemy, residents, perf, b.beat + 4, 0.5f);
                verifyReframe(o);
                require(std::abs(o.worldSpeed - 0.20f) < 1e-4f, "Rune apex world speed must be 0.20x");
            }
            sim.releaseApexBulletTime();
            auto afterRelease = sim.step(0.05, room, leadEnemy, residents, perf, b.beat + 4, 0.6f);
            verifyReframe(afterRelease);
            require(std::abs(afterRelease.worldSpeed - 1.0f) < 1e-4f, "World speed must restore to 1.0x after release");
        }
    }

    // Explicitly verify all 6 moves are exercised at least once
    const Performance highPerf{0.85f, 0.80f, 1, false, false};
    const std::array<Move, 6> allMoves{
        Move::PowerSlide, Move::Backflip, Move::WallKickRebound,
        Move::Cartwheel, Move::VaultLaunch, Move::BlinkDash
    };
    for (size_t m = 0; m < allMoves.size(); ++m) {
        auto o = sim.step(0.05, room, leadEnemy, residents, highPerf, 400 + int64_t(m * 2 + 1), 0.25f, allMoves[m]);
        verifyReframe(o);
    }

    // 3. Test Parabolic Recall Arc from displaced mid-air combat state back to saved anchor
    auto preRecall = sim.step(0.05, room, leadEnemy, residents, highPerf, 421, 0.45f, Move::Backflip);
    verifyReframe(preRecall);
    for (int k = 0; k < 3; ++k) {
        preRecall = sim.step(0.04, room, leadEnemy, residents, highPerf, 421, 0.45f);
        verifyReframe(preRecall);
    }
    const float preRecallDisplacementM = iron::length(preRecall.worldHead.p - explorationAnchor.p);
    require(preRecallDisplacementM > 0.20f, "Expected non-trivial displacement before Parabolic Recall");

    sim.ceaseCombat();
    require(sim.phase() == Phase::ParabolicRecall, "ceaseCombat() must enter ParabolicRecall");

    float recallPeakY = 0.0f;
    int recallSteps = 0;
    while (sim.phase() == Phase::ParabolicRecall && recallSteps < 100) {
        auto o = sim.step(0.025, room, leadEnemy, residents, highPerf, 422, 0.0f);
        verifyReframe(o);
        recallPeakY = std::max(recallPeakY, o.worldHead.p.y);
        ++recallSteps;
    }

    require(sim.phase() == Phase::Idle && sim.recallCompleted(), "Parabolic Recall must complete cleanly to Idle");
    const Pose landedHead = sim.map(explorationAnchor);
    const float recallPosErrM = iron::length(landedHead.p - explorationAnchor.p);
    const float recallEyeErrM = std::abs(landedHead.p.y - preCombatEyeHeight);
    const float recallYawErrRad = std::abs(std::remainder(sim.currentYaw() - preCombatYaw, 2.0f * iron::pi));

    // Final invariant assertions
    require(lowBeats > 0 && midBeats > 0 && highBeats > 0, "Real beatmap must exercise all 3 energy tiers");
    require(sim.airtimeExtensions() > 0 && sim.totalAirtimeExtendedS() > 0.0f, "Airborne on-beat kills must extend airtime");
    require(sim.reloadApexTriggers() >= 1 && sim.spellApexTriggers() >= 1, "Both reload and spellcast apex triggers required");
    require(sim.consecutiveInversionViolations() == 0, "Zero consecutive inversions allowed");
    require(sim.maxHeadY() <= 2.2201f, "Head Y must never exceed 2.22 m (below 2.32 m vault ceiling)");
    require(sim.maxAbsX() <= 0.8801f, "Head X must stay within 2 m corridor wall bounds ([-0.88, +0.88])");
    require(maxHandReframeErr < 1e-4f, "frameChange() hand-reframe invariance error must be < 1e-4 m");
    require(recallPosErrM < 1e-5f, "Parabolic recall must land on exact anchor position");
    require(recallEyeErrM < 1e-5f, "Parabolic recall must restore exact pre-combat eye height");
    require(recallYawErrRad < 1e-5f, "Parabolic recall must restore exact pre-combat yaw");

    for (size_t i = 0; i < kMoveCount; ++i) {
        require(sim.moveHistogram()[i] > 0, "All 6 moves in the state graph must be exercised");
    }

    // Print compact JSON metrics summary
    nlohmann::json summary = {
        {"prototype", "04_gravity_cadence"},
        {"beatmap", beatmapPath.filename().string()},
        {"beats_tested", beatLimit},
        {"energy_tiers", {
            {"low_grounded_beats", lowBeats},
            {"mid_slideby_beats", midBeats},
            {"high_airborne_beats", highBeats},
            {"flank_steals", flankSteals},
            {"airtime_extensions", sim.airtimeExtensions()},
            {"total_airtime_extended_s", std::round(sim.totalAirtimeExtendedS() * 1000.0) / 1000.0}
        }},
        {"apex_bullet_time", {
            {"world_speed", observedApexWorldSpeed},
            {"audio_pitch", observedApexAudioPitch},
            {"max_duration_s", std::round(maxObservedApexDurationS * 1000.0) / 1000.0},
            {"cap_hits", sim.apexCapHits()},
            {"reload_triggers", sim.reloadApexTriggers()},
            {"spell_triggers", sim.spellApexTriggers()},
            {"apex_height_drift_m", apexFreezeHeightDriftM}
        }},
        {"acrobatics_6move", {
            {"total_moves", sim.moveCount()},
            {"histogram", {
                {"Backflip", sim.moveHistogram()[0]},
                {"Cartwheel", sim.moveHistogram()[1]},
                {"PowerSlide", sim.moveHistogram()[2]},
                {"WallKickRebound", sim.moveHistogram()[3]},
                {"VaultLaunch", sim.moveHistogram()[4]},
                {"BlinkDash", sim.moveHistogram()[5]}
            }},
            {"consecutive_inversion_violations", sim.consecutiveInversionViolations()},
            {"inversion_blocks", sim.inversionBlocks()},
            {"max_head_y_m", std::round(sim.maxHeadY() * 10000.0) / 10000.0},
            {"ceiling_m", 2.32},
            {"max_abs_x_m", std::round(sim.maxAbsX() * 10000.0) / 10000.0},
            {"corridor_half_width_m", 1.0},
            {"max_hand_reframe_err_m", maxHandReframeErr}
        }},
        {"parabolic_recall", {
            {"pre_recall_displacement_m", std::round(preRecallDisplacementM * 1000.0) / 1000.0},
            {"recall_peak_y_m", std::round(recallPeakY * 1000.0) / 1000.0},
            {"recall_steps", recallSteps},
            {"pos_err_m", recallPosErrM},
            {"eye_height_err_m", recallEyeErrM},
            {"yaw_err_rad", recallYawErrRad},
            {"stage_area_m2", std::round(double(stage.area.width) * stage.area.depth * 1000.0) / 1000.0}
        }},
        {"status", "PASS"}
    };

    std::cout << summary.dump(2) << "\n";
    return 0;
}
