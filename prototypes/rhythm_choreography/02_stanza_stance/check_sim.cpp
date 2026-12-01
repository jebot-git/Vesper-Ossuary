// Standalone C++20 verification harness for Prototype 02: Stanza Stance-Wheel.
// Compiles directly against native/ headers:
//   c++ -std=c++20 -O2 -I native prototypes/rhythm_choreography/02_stanza_stance/check_sim.cpp -o /tmp/check_sim_02

#include "sim.hpp"

#include <cassert>
#include <cmath>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <set>

namespace {

using namespace vesper::proto::stanza;
using vesper::dungeon::DungeonRoom;
using vesper::dungeon::Playspace;
using vesper::dungeon::WalkRect;
using vesper::hands::Pose;
using vesper::vr::PhysicalRoom;
using vesper::vr::clearWalkingRoom;
using vesper::vr::ReloadGesture;
using vesper::vr::BreechFlick;

DungeonRoom makeCorridorArena() {
    DungeonRoom room{};
    room.halfWidth = 1.0f; // 2.0 m aisle clearance (x in [-1.0, +1.0])
    WalkRect floor{};
    floor.minX = -1.0f;
    floor.maxX = 1.0f;
    floor.minZ = -4.0f;
    floor.maxZ = 4.0f;
    floor.base = 0.0f;
    room.floors.push_back(floor);
    return room;
}

float quatAngleError(iron::Quaternion a, iron::Quaternion b) {
    const auto q = iron::compose(vesper::hands::inverse(iron::normalized(a)), iron::normalized(b));
    const float v = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z);
    return 2.0f * std::atan2(v, std::abs(q.w));
}

// Compute hand pose expressed in head-local coordinates.
Pose toHeadLocal(Pose head, Pose hand) {
    const auto invQ = vesper::hands::inverse(head.q);
    return {
        iron::rotate(invQ, hand.p - head.p),
        iron::compose(invQ, hand.q)
    };
}

} // namespace

int main(int argc, char** argv) {
    const std::filesystem::path root = (argc > 1) ? std::filesystem::path(argv[1]) : std::filesystem::current_path();
    const std::filesystem::path beatmapPath = (argc > 2)
        ? std::filesystem::path(argv[2])
        : (root / "audio/rhythm/beatmaps/0dd0740b-ba10-4643-ba2f-7690cb9d5c0d.json");

    // 1. Load real Score (playlist.json) and real Beatmap JSON.
    vesper::vr::rhythm::Score score(root);
    assert(!score.tracks.empty());
    vesper::vr::rhythm::Conductor conductor(score, 137);
    const BeatmapFile beatmap = BeatmapFile::load(beatmapPath);
    assert(beatmap.notes.size() >= 64);

    // 2. Validate physical STAGE playspace with clearWalkingRoom().
    PhysicalRoom physRoom{};
    physRoom.floor = {
        {-1.0f, 0.f, -1.0f}, {1.0f, 0.f, -1.0f},
        {1.0f, 0.f,  1.0f}, {-1.0f, 0.f,  1.0f}
    };
    const Pose savedAnchor{{0.0f, 1.66f, 0.25f}, iron::angles(0.0f)};
    const auto stage = clearWalkingRoom(physRoom, Playspace{2.0f, 2.0f}, savedAnchor.p, 0.12f);
    assert(stage.has_value());
    assert(stage->area.valid());

    // 3. Build 2.0 m corridor arena & enemy quadrant stations.
    const DungeonRoom room = makeCorridorArena();
    const std::array<Vec3, 4> quadrantEnemies{{
        { 0.00f, 0.0f, -1.55f}, // North: Lead
        { 0.62f, 0.0f, -0.25f}, // East: Right Flanker
        { 0.00f, 0.0f,  1.55f}, // South: Rear / Overhead Threat
        {-0.62f, 0.0f, -0.25f}  // West: Left Flanker
    }};

    StanceWheel wheel(137);
    BreathHoldStasis stasis;
    StanzaMotion motion;
    motion.begin(savedAnchor, 0.0f);

    // Track simulated world-space right hand to verify frameChange() reframe invariance.
    const Pose initialHandOffset{{0.24f, -0.32f, -0.36f}, iron::angles(0.15f)};
    Pose worldHand = motion.map({
        savedAnchor.p + iron::rotate(savedAnchor.q, initialHandOffset.p),
        iron::compose(savedAnchor.q, initialHandOffset.q)
    });

    std::set<int> stancesSeen;
    std::set<int> quadrantsSeen;
    int perfectHits = 0, goodHits = 0, misses = 0;
    int flankerSteals = 0, overheadRearCalls = 0;
    float maxHandPosDriftM = 0.0f;
    float maxHandRotDriftRad = 0.0f;
    float maxAbsHeadX = 0.0f;
    bool wallClearanceOk = true;

    // 4. Simulate 256 beats of real beatmap choreography (intro + full chorus) at 16 substeps/beat.
    const int64_t kTotalCombatBeats = std::min<int64_t>(256, static_cast<int64_t>(beatmap.notes.size()) - 2);
    constexpr int kSubsteps = 16;

    for (int64_t b = 0; b < kTotalCombatBeats; ++b) {
        const double period = beatmap.periodAt(b);
        const QuadrantCall call = wheel.evaluate(b, conductor, &beatmap);
        stancesSeen.insert(static_cast<int>(call.stance));
        if (!call.isTravelBeat) {
            quadrantsSeen.insert(static_cast<int>(call.quadrant));
            if (call.isFlankerSteal) ++flankerSteals;
            if (call.isOverheadRear) ++overheadRearCalls;

            // Exercise on-beat scoring across Perfect, Good, and Miss windows.
            const double simulatedErr = (b % 16 == 14) ? 0.19 : ((b % 6 == 0) ? 0.08 : 0.018);
            const HitGrade grade = StanceWheel::scoreTiming(simulatedErr, period, stasis.rate());
            if (grade == HitGrade::Perfect) ++perfectHits;
            else if (grade == HitGrade::Good) ++goodHits;
            else ++misses;
        }

        // Determine next quadrant for odd-beat travel.
        const QuadrantCall nextCall = wheel.evaluate(b + 1, conductor, &beatmap);
        const Quadrant travelQuad = call.isTravelBeat ? nextCall.quadrant : call.quadrant;
        const Vec3 targetFeet = quadrantEnemies[static_cast<size_t>(travelQuad)];
        const float beatEnergy = beatmap.performanceAt(b).energy;

        std::vector<Vec3> otherEnemies;
        for (int q = 0; q < 4; ++q) {
            if (q != static_cast<int>(travelQuad)) otherEnemies.push_back(quadrantEnemies[q]);
        }

        for (int s = 0; s < kSubsteps; ++s) {
            const float phase = static_cast<float>(s) / static_cast<float>(kSubsteps);
            const float realDt = static_cast<float>(period / kSubsteps);

            // Advance native Conductor with dilated dt.
            conductor.tick(realDt * stasis.rate(), 0.0, true, true);

            const Pose headBefore = motion.map(savedAnchor);
            const Pose localHandBefore = toHeadLocal(headBefore, worldHand);

            motion.step(room, targetFeet, travelQuad, b, phase, beatEnergy, otherEnemies, true);

            // Reframe world hand using motion.frameChange() and verify invariance.
            worldHand = StanzaMotion::reframe(motion.frameChange(), worldHand);
            const Pose headAfter = motion.map(savedAnchor);
            const Pose localHandAfter = toHeadLocal(headAfter, worldHand);

            const float posDrift = iron::length(localHandAfter.p - localHandBefore.p);
            const float rotDrift = quatAngleError(localHandAfter.q, localHandBefore.q);
            maxHandPosDriftM = std::max(maxHandPosDriftM, posDrift);
            maxHandRotDriftRad = std::max(maxHandRotDriftRad, rotDrift);

            // Verify 2.0 m aisle wall clearance (|x| <= 1.0 - 0.12 = 0.88 m).
            maxAbsHeadX = std::max(maxAbsHeadX, std::abs(headAfter.p.x));
            if (std::abs(headAfter.p.x) > 1.0f - StanzaMotion::kHeadMarginM + 1e-4f) {
                wallClearanceOk = false;
            }
        }
    }

    // 5. Verify Breath-Hold Stasis (0.15x) + heartbeat sub-pulse + 1.25x catch-up surge
    //    for BOTH Reload (ReloadGesture / BreechFlick) and Spellcast (Caster::Writing/Aiming).
    {
        // 5a. ReloadGesture Carry -> Seat -> release on heartbeat sub-pulse
        ReloadGesture reload{};
        reload.insert(true, {0.20f, 0.0f, 0.0f});
        assert(reload.stage == ReloadGesture::Carry);
        stasis.begin(StasisSource::Reload);

        // Step until 0.15x stasis is reached and heartbeat sub-pulse is active.
        bool reached015 = false;
        for (int i = 0; i < 60; ++i) {
            stasis.tick(0.016f, false);
            if (std::abs(stasis.rate() - 0.15f) < 1e-4f) reached015 = true;
            if (reached015 && i >= 28 && stasis.onSubPulse()) break;
        }
        assert(reached015);
        assert(stasis.onSubPulse());

        // Seat and release magazine on sub-pulse -> must trigger 1.25x catch-up surge!
        reload.insert(true, {0.02f, 0.0f, 0.0f});
        assert(reload.stage == ReloadGesture::Seat);
        const bool seated = reload.insert(false, {0.02f, 0.0f, 0.0f});
        assert(seated);
        const bool reloadSurged = stasis.complete(0.45f);
        assert(reloadSurged);
        assert(stasis.surging());
        assert(std::abs(stasis.rate() - 1.25f) < 1e-4f);

        // Downbeat ends the 1.25x surge cleanly back to 1.0x.
        stasis.tick(0.05f, true);
        assert(stasis.phase() == StasisPhase::Idle);
        assert(std::abs(stasis.rate() - 1.0f) < 1e-4f);

        // 5b. BreechFlick + Spellcast (Caster::Writing/Aiming) on-pulse surge
        BreechFlick flick{};
        (void)flick.sample(iron::angles(0.0f), 0.016f);
        stasis.begin(StasisSource::Spellcast);
        for (int i = 0; i < 60; ++i) {
            stasis.tick(0.016f, false);
            if (i >= 28 && stasis.onSubPulse()) break;
        }
        assert(std::abs(stasis.rate() - 0.15f) < 1e-4f);
        const bool spellSurged = stasis.complete(0.45f);
        assert(spellSurged);
        assert(std::abs(stasis.rate() - 1.25f) < 1e-4f);
        stasis.tick(0.05f, true);
        assert(std::abs(stasis.rate() - 1.0f) < 1e-4f);

        // 5c. Off-pulse completion recovers smoothly to 1.0x without 1.25x surge.
        stasis.begin(StasisSource::Reload);
        for (int i = 0; i < 15; ++i) stasis.tick(0.016f, false); // t=0.24s, mid-cycle off-pulse
        assert(!stasis.onSubPulse());
        const bool offPulseSurged = stasis.complete(0.45f);
        assert(!offPulseSurged);
        assert(stasis.phase() == StasisPhase::Recovering);
        for (int i = 0; i < 12; ++i) stasis.tick(0.016f, false);
        assert(stasis.phase() == StasisPhase::Idle);
        assert(std::abs(stasis.rate() - 1.0f) < 1e-4f);
    }

    // 6. Verify 2.32 m ceiling clearance for a tall (2.05 m eye) player.
    float tallPeakEyeM = 0.0f;
    {
        StanzaMotion tallMotion;
        const Pose tallAnchor{{0.0f, 2.05f, 0.25f}, iron::angles(0.0f)};
        tallMotion.begin(tallAnchor, 0.0f);
        for (int64_t b = 0; b < 8; ++b) {
            for (int s = 0; s < 16; ++s) {
                tallMotion.step(room, quadrantEnemies[b % 4], static_cast<Quadrant>(b % 4),
                                b, float(s) / 16.0f, 0.85f, {}, true);
            }
        }
        tallPeakEyeM = tallMotion.peakEyeHeightM();
        assert(tallPeakEyeM <= StanzaMotion::kMaxEyeHeightM + 1e-4f);
        assert(tallPeakEyeM < StanzaMotion::kCorridorCeilingM);
    }

    // 7. Verify Playspace Return: Heroic Hold (1 beat + compass vignette) -> Downbeat Blink-Anchor.
    const Pose poseAtCease = motion.map(savedAnchor);
    motion.ceaseCombat(kTotalCombatBeats);
    assert(motion.returnPhase() == ReturnPhase::HeroicHold);

    float maxHoldDriftM = 0.0f;
    float maxVignette = 0.0f;
    float holdCompassDistM = 0.0f;
    for (int s = 0; s < kSubsteps; ++s) {
        motion.step(room, quadrantEnemies[0], Quadrant::North,
                    kTotalCombatBeats, float(s) / float(kSubsteps), 0.5f, {}, false);
        assert(motion.returnPhase() == ReturnPhase::HeroicHold);
        assert(!motion.discontinuity());
        const Pose duringHold = motion.map(savedAnchor);
        maxHoldDriftM = std::max(maxHoldDriftM, iron::length(duringHold.p - poseAtCease.p));
        maxVignette = std::max(maxVignette, motion.vignetteStrength());
        holdCompassDistM = std::max(holdCompassDistM, motion.compassDistanceM());
    }
    assert(maxHoldDriftM < 1e-6f);
    assert(maxVignette > 0.5f);

    // Next downbeat triggers exact blink back to saved anchor.
    motion.step(room, quadrantEnemies[0], Quadrant::North,
                kTotalCombatBeats + 1, 0.0f, 0.5f, {}, false);
    assert(motion.discontinuity());
    assert(motion.returnPhase() == ReturnPhase::BlinkedHome);
    assert(!motion.active());

    const Pose finalHead = motion.map(savedAnchor);
    const float returnPosErrorM = iron::length(finalHead.p - savedAnchor.p);
    const float returnRotErrorRad = quatAngleError(finalHead.q, savedAnchor.q);

    // Core assertions
    assert(stancesSeen.size() >= 3);
    assert(quadrantsSeen.size() >= 3);
    assert(perfectHits > 0 && goodHits > 0 && misses > 0);
    assert(stasis.reloadTriggers() >= 2 && stasis.spellTriggers() >= 1);
    assert(std::abs(stasis.minRateObserved() - 0.15f) < 1e-4f);
    assert(std::abs(stasis.maxRateObserved() - 1.25f) < 1e-4f);
    assert(stasis.surgeTriggers() >= 2);
    assert(motion.vaultsExecuted() > 0 && motion.somersaultsExecuted() > 0);
    assert(motion.apexWindowsEntered() > 0);
    assert(motion.peakEyeHeightM() <= StanzaMotion::kMaxEyeHeightM + 1e-4f);
    assert(wallClearanceOk);
    assert(maxHandPosDriftM < 1e-4f);
    assert(maxHandRotDriftRad < 1e-4f);
    assert(returnPosErrorM < 1e-6f);
    assert(returnRotErrorRad < 1e-6f);

    // Compact JSON metrics summary to stdout.
    nlohmann::json summary = {
        {"prototype", "02_stanza_stance"},
        {"beatmap", beatmapPath.filename().string()},
        {"beats_simulated", kTotalCombatBeats},
        {"stances_locked", stancesSeen.size()},
        {"quadrants_visited", quadrantsSeen.size()},
        {"flanker_steals", flankerSteals},
        {"overhead_rear_calls", overheadRearCalls},
        {"scoring", {
            {"perfect", perfectHits},
            {"good", goodHits},
            {"miss", misses}
        }},
        {"bullet_time", {
            {"min_rate", stasis.minRateObserved()},
            {"max_surge_rate", stasis.maxRateObserved()},
            {"reload_triggers", stasis.reloadTriggers()},
            {"spell_triggers", stasis.spellTriggers()},
            {"sub_pulse_surges", stasis.surgeTriggers()}
        }},
        {"acrobatics", {
            {"vaults", motion.vaultsExecuted()},
            {"somersaults", motion.somersaultsExecuted()},
            {"apex_windows", motion.apexWindowsEntered()},
            {"peak_eye_m", motion.peakEyeHeightM()},
            {"tall_player_peak_eye_m", tallPeakEyeM},
            {"ceiling_m", StanzaMotion::kCorridorCeilingM},
            {"max_abs_x_m", maxAbsHeadX},
            {"wall_clearance_ok", wallClearanceOk},
            {"max_hand_reframe_pos_drift_m", maxHandPosDriftM},
            {"max_hand_reframe_rot_drift_rad", maxHandRotDriftRad}
        }},
        {"playspace_return", {
            {"stage_valid", stage.has_value() && stage->area.valid()},
            {"hold_drift_m", maxHoldDriftM},
            {"hold_compass_dist_m", holdCompassDistM},
            {"hold_max_vignette", maxVignette},
            {"return_pos_error_m", returnPosErrorM},
            {"return_rot_error_rad", returnRotErrorRad},
            {"blinked_home", motion.returnPhase() == ReturnPhase::BlinkedHome}
        }},
        {"passed", true}
    };

    std::cout << summary.dump(2) << "\n";
    return 0;
}
