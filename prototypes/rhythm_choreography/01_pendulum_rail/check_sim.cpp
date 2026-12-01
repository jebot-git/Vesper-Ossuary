#include "sim.hpp"

#include <cassert>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace vesper::proto::pendulum_rail;

static std::filesystem::path findRepoRoot(int argc, char** argv) {
    if (argc > 1) return std::filesystem::path(argv[1]);
    std::filesystem::path p = std::filesystem::current_path();
    for (int i = 0; i < 6; ++i) {
        if (std::filesystem::exists(p / "audio/rhythm/playlist.json")) return p;
        if (!p.has_parent_path() || p == p.parent_path()) break;
        p = p.parent_path();
    }
    return std::filesystem::current_path();
}

int main(int argc, char** argv) {
    const auto root = findRepoRoot(argc, argv);

    // 1. Load real playlist + verify real beatmap JSON.
    Score score(root);
    if (score.tracks.empty() || score.tracks[0].beats.size() < 64) {
        std::cerr << "FAIL: playlist.json did not load valid tracks\n";
        return 1;
    }

    const auto& track0 = score.tracks[0];
    std::string trackId = std::filesystem::path(track0.audio).stem().string();
    const auto beatmapPath = root / "audio/rhythm/beatmaps" / (trackId + ".json");
    if (!std::filesystem::exists(beatmapPath)) {
        std::cerr << "FAIL: missing beatmap " << beatmapPath << "\n";
        return 1;
    }
    nlohmann::json beatmapJson;
    {
        std::ifstream f(beatmapPath);
        beatmapJson = nlohmann::json::parse(f);
    }
    const size_t beatmapNotes = beatmapJson.at("notes").size();
    if (beatmapNotes < 64) {
        std::cerr << "FAIL: beatmap has too few notes\n";
        return 1;
    }

    // 2. Build 2.0 m wide corridor DungeonRoom & STAGE ClearRoom footprint.
    DungeonRoom room{};
    room.halfWidth = 1.0f;
    room.floors.push_back(vesper::dungeon::WalkRect{
        -1.0f, 1.0f, -12.0f, 4.0f, 0.f, 0.f, 0.f, vesper::dungeon::Surface::Stone
    });

    vesper::vr::PhysicalRoom physRoom{};
    physRoom.floor = {{-1.2f, 0.f, -1.2f}, {1.2f, 0.f, -1.2f}, {1.2f, 0.f, 1.2f}, {-1.2f, 0.f, 1.2f}};
    vesper::dungeon::Playspace stage{2.4f, 2.4f};
    const Vec3 anchorPos{0.0f, 1.66f, 0.0f};
    const auto clearRoom = vesper::vr::clearWalkingRoom(physRoom, stage, Vec3{anchorPos.x, 0.f, anchorPos.z});
    if (!clearRoom) {
        std::cerr << "FAIL: clearWalkingRoom failed\n";
        return 1;
    }

    // 3. Initialize Conductor, ChamberFocus, RibbonChart, PendulumMotion.
    Conductor conductor(score, 137);
    ChamberFocus focus;
    RibbonChart chart;
    PendulumMotion motion;

    const Pose anchorPose{anchorPos, iron::angles(0.f)};
    motion.begin(anchorPose, room, clearRoom);

    // Simulated hand pose (0.28 m right, -0.22 m down, -0.35 m forward from head).
    const Vec3 localHandOffset{0.28f, -0.22f, -0.35f};
    Pose worldHand{
        anchorPose.p + iron::rotate(anchorPose.q, localHandOffset),
        anchorPose.q
    };

    const uint32_t seed = 137;
    const Kit kit = Kit::Mixed;
    const double realDt = 1.0 / 90.0;
    const Vec3 leadFeet{0.f, 0.f, -2.2f};
    const std::array<Vec3, 2> flankers{{{-0.65f, 0.f, -2.8f}, {0.65f, 0.f, -2.8f}}};

    // Jump conductor to a higher-energy section (~beat 32) so we exercise drills,
    // flanker steals, slides, wall-runs, and backflips.
    const int64_t startBeat = 32;
    const double startTime = track0.beats[size_t(startBeat)] - 0.05;
    conductor.restore({{"audio", track0.audio}, {"position", startTime}, {"offset", int64_t(0)}});

    int64_t lastJudgedBeat = -1;
    double minFocusRate = 1.0;
    bool reloadEnteredFocus = false;
    bool reloadRelockedDownbeat = false;
    bool spellEnteredFocus = false;
    bool spellRelockedDownbeat = false;
    int64_t reloadRelockBeat = -1;
    int64_t spellRelockBeat = -1;
    double maxHandDriftM = 0.0;
    int flankerStealsSeen = 0;
    int totalFrames = 0;

    // Simulate 48 beats (~21 s music time + bullet-time extensions).
    const int64_t endBeat = startBeat + 48;
    double reloadTimer = 0.0;
    bool reloadTriggered = false;
    bool reloadDone = false;

    double spellTimer = 0.0;
    bool spellTriggered = false;
    bool spellDone = false;

    while (conductor.beatIndex() < endBeat && totalFrames < 6000) {
        ++totalFrames;
        const int64_t beat = conductor.beatIndex();
        const double musicTime = conductor.position();
        const double period = conductor.period();

        // Trigger Reload bullet-time at beat startBeat + 10 for 0.45 real seconds.
        bool reloadActive = false;
        if (!reloadTriggered && beat >= startBeat + 10) {
            reloadTriggered = true;
            reloadTimer = 0.0;
        }
        if (reloadTriggered && !reloadDone) {
            reloadTimer += realDt;
            reloadActive = (reloadTimer < 0.45);
            if (!reloadActive) reloadDone = true;
        }

        // Trigger Spellcast bullet-time at beat startBeat + 26 for 0.55 real seconds.
        bool spellActive = false;
        if (!spellTriggered && beat >= startBeat + 26) {
            spellTriggered = true;
            spellTimer = 0.0;
        }
        if (spellTriggered && !spellDone) {
            spellTimer += realDt;
            spellActive = (spellTimer < 0.55);
            if (!spellActive) spellDone = true;
        }

        const FocusPhase prevPhase = focus.phase();
        const FocusTrigger prevTrig = focus.trigger();
        const double dilatedDt = focus.update(
            realDt, reloadActive, spellActive,
            beat, musicTime, period, track0.beats, 0
        );
        minFocusRate = std::min(minFocusRate, focus.rate());

        if (reloadActive && focus.phase() == FocusPhase::Focused && std::abs(focus.rate() - 0.30) < 1e-6) {
            reloadEnteredFocus = true;
        }
        if (spellActive && focus.phase() == FocusPhase::Focused && std::abs(focus.rate() - 0.30) < 1e-6) {
            spellEnteredFocus = true;
        }
        if (prevPhase == FocusPhase::PendingRelock && focus.phase() == FocusPhase::Normal) {
            if (prevTrig == FocusTrigger::Reload) {
                reloadRelockedDownbeat = (focus.relockBeat() % 4 == 0);
                reloadRelockBeat = focus.relockBeat();
            } else if (prevTrig == FocusTrigger::Spellcast) {
                spellRelockedDownbeat = (focus.relockBeat() % 4 == 0);
                spellRelockBeat = focus.relockBeat();
            }
        }

        // Advance Conductor at dilated transport rate.
        conductor.tick(std::max(1e-6, dilatedDt), 0.0, true, true);

        const int64_t curBeat = conductor.beatIndex();
        const double curTime = conductor.position();
        const double b0 = (curBeat >= 0 && size_t(curBeat) < track0.beats.size())
                        ? track0.beats[size_t(curBeat)] : curTime;
        const float phase = float(std::clamp((curTime - b0) / std::max(0.05, conductor.period()), 0.0, 1.0));

        // Judge even-beat stations when right on beat (and not reloading/casting).
        if (curBeat >= startBeat && (curBeat % 2) == 0 && curBeat != lastJudgedBeat) {
            const auto st = RibbonChart::stationAt(conductor, seed, curBeat, kit);
            if (st.lane >= 0) ++flankerStealsSeen;
            if (st.note.action != Action::Rest && conductor.distanceToBeat() <= 0.025) {
                bool ribbonBonus = false;
                chart.judge(conductor, focus.rate(), seed, kit, curBeat, st.note.action, ribbonBonus);
                lastJudgedBeat = curBeat;
            }
        }

        // Step odd-beat Pendulum Arcs.
        const auto perf = conductor.performanceAt(curBeat);
        const auto nextStation = RibbonChart::stationAt(conductor, seed, curBeat + 1, kit);
        motion.stepCombat(room, leadFeet, curBeat, phase, perf, nextStation.note.action, flankers);

        // Apply frameChange() to hand pose (mimicking WeightedWeapon::reframe / Caster::reframe)
        // and verify head-relative hand invariance.
        const Pose delta = motion.frameChange();
        worldHand.p = vesper::hands::apply(delta, worldHand.p);
        worldHand.q = iron::compose(delta.q, worldHand.q);

        const Pose curHead = motion.map(anchorPose);
        const Vec3 expectedHandP = curHead.p + iron::rotate(curHead.q, localHandOffset);
        const double drift = iron::length(worldHand.p - expectedHandP);
        maxHandDriftM = std::max(maxHandDriftM, drift);
    }

    // 4. Cease combat -> 2-beat Beat-Synced Rewind Glide back to anchor.
    const double returnPeriod = conductor.period();
    motion.beginReturn(returnPeriod);
    bool tetherSeen = motion.tether().visible;
    int returnFrames = 0;
    while (motion.returning() && returnFrames < 1000) {
        ++returnFrames;
        motion.stepReturn(room, realDt);
        const Pose delta = motion.frameChange();
        worldHand.p = vesper::hands::apply(delta, worldHand.p);
        worldHand.q = iron::compose(delta.q, worldHand.q);
        const Pose curHead = motion.map(anchorPose);
        const Vec3 expectedHandP = curHead.p + iron::rotate(curHead.q, localHandOffset);
        maxHandDriftM = std::max(maxHandDriftM, double(iron::length(worldHand.p - expectedHandP)));
    }

    const Pose finalHead = motion.map(anchorPose);
    const double returnPosErrorM = iron::length(finalHead.p - anchorPose.p);
    const Vec3 f0 = iron::rotate(anchorPose.q, {0, 0, -1});
    const Vec3 f1 = iron::rotate(finalHead.q, {0, 0, -1});
    const double returnYawErrorRad = std::acos(std::clamp(double(iron::dot(f0, f1)), -1.0, 1.0));

    // 5. Verify all invariants.
    bool ok = true;
    auto check = [&](bool cond, const char* msg) {
        if (!cond) {
            std::cerr << "FAIL: " << msg << "\n";
            ok = false;
        }
    };

    check(chart.summary().hits >= 16, "expected >= 16 on-beat hits");
    check(chart.summary().ribbonPairsCompleted >= 3, "expected >= 3 paired ribbons completed");
    check(reloadEnteredFocus, "reload did not reach 0.30x Chamber Focus");
    check(reloadRelockedDownbeat, "reload did not phase-lock on a downbeat");
    check(spellEnteredFocus, "spellcast did not reach 0.30x Chamber Focus");
    check(spellRelockedDownbeat, "spellcast did not phase-lock on a downbeat");
    check(std::abs(minFocusRate - 0.30) < 1e-6, "min focus rate != 0.30");
    check(motion.maxObservedHeadY() <= kMaxHeadYM + 1e-4f, "ceiling clearance violated");
    check(motion.minObservedWallClearance() >= kWallClearanceM - 1e-4f, "wall clearance violated");
    check(maxHandDriftM < 1e-4, "hand-reframe invariance violated");
    check(tetherSeen, "luminous floor tether was not activated during return");
    check(!motion.active() && !motion.returning(), "rewind glide did not finish");
    check(returnPosErrorM < 1e-5, "playspace return position error >= 1e-5 m");
    check(returnYawErrorRad < 1e-5, "playspace return yaw error >= 1e-5 rad");

    // 6. Emit compact JSON metrics summary to stdout.
    const auto& mc = motion.moveCounts();
    nlohmann::json out = {
        {"prototype", "01_pendulum_rail"},
        {"status", ok ? "pass" : "fail"},
        {"track", track0.title},
        {"beatmap_notes", beatmapNotes},
        {"scoring", {
            {"hits", chart.summary().hits},
            {"misses", chart.summary().misses},
            {"ribbon_pairs", chart.summary().ribbonPairsCompleted},
            {"flanker_steals_seen", flankerStealsSeen},
            {"flanker_steals_hit", chart.summary().flankerStealsHit},
            {"max_streak", chart.summary().maxStreak},
            {"points", chart.summary().points}
        }},
        {"bullet_time", {
            {"target_rate", ChamberFocus::kTargetRate},
            {"min_rate", minFocusRate},
            {"ease_in_ms", ChamberFocus::kEaseInSeconds * 1000.0},
            {"entries", focus.entries()},
            {"relocks", focus.relocks()},
            {"reload_relock_beat", reloadRelockBeat},
            {"spell_relock_beat", spellRelockBeat},
            {"last_relock_error_s", focus.lastRelockBeatErrorS()}
        }},
        {"acrobatics", {
            {"max_head_y_m", motion.maxObservedHeadY()},
            {"ceiling_m", kVaultCeilingM},
            {"min_wall_clearance_m", motion.minObservedWallClearance()},
            {"max_hand_reframe_drift_m", maxHandDriftM},
            {"moves", {
                {"pendulum_glide", mc[size_t(PendulumMove::PendulumGlide)]},
                {"wall_run_left", mc[size_t(PendulumMove::WallRunLeft)]},
                {"wall_run_right", mc[size_t(PendulumMove::WallRunRight)]},
                {"low_slide", mc[size_t(PendulumMove::LowSlide)]},
                {"backflip", mc[size_t(PendulumMove::Backflip)]}
            }}
        }},
        {"playspace_return", {
            {"clear_room_w_m", clearRoom->area.width},
            {"clear_room_d_m", clearRoom->area.depth},
            {"tether_active", tetherSeen},
            {"return_frames_90hz", returnFrames},
            {"return_pos_error_m", returnPosErrorM},
            {"return_yaw_error_rad", returnYawErrorRad}
        }}
    };
    std::cout << out.dump(2) << "\n";
    return ok ? 0 : 1;
}
