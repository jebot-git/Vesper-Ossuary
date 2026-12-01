#include "sim.hpp"
#include "vr_motion.hpp"

#include <cmath>
#include <filesystem>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>

using namespace vesper;
using namespace vesper::proto06;

static void require(bool ok, const char* msg) {
    if (!ok) throw std::runtime_error(msg);
}

static float quatAngleError(iron::Quaternion a, iron::Quaternion b) {
    float d = std::abs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w);
    return 2.0f * std::acos(std::clamp(d, 0.0f, 1.0f));
}

int main(int argc, char** argv) try {
    const std::filesystem::path root = argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::current_path();
    const std::filesystem::path beatmapPath = root / "audio/rhythm/beatmaps/0dd0740b-ba10-4643-ba2f-7690cb9d5c0d.json";

    // 1. Load real Score + Conductor + Beatmap JSON
    Score score(root);
    require(!score.tracks.empty(), "Score failed to load playlist.json");
    Conductor conductor(score);
    const BeatmapFile beatmap = BeatmapFile::load(beatmapPath);
    require(beatmap.notes.size() >= 100, "Beatmap JSON missing notes");

    // 2. Build 2 m dungeon corridor + verify STAGE playspace via clearWalkingRoom()
    dungeon::DungeonRoom corridor;
    corridor.halfWidth = 1.0f;
    corridor.floors.push_back({-1.0f, 1.0f, -4.0f, 4.0f});

    vr::PhysicalRoom physRoom;
    physRoom.floor = {{-1.0f, 0.0f, -4.0f}, {1.0f, 0.0f, -4.0f}, {1.0f, 0.0f, 4.0f}, {-1.0f, 0.0f, 4.0f}};
    const Pose entry{{0.08f, 1.62f, 2.20f}, iron::angles(0.05f)};
    const auto clearStage = vr::clearWalkingRoom(physRoom, {1.8f, 2.4f}, Vec3{0.08f, 0.0f, 0.0f}, 0.12f);
    require(clearStage.has_value() && clearStage->area.valid(), "clearWalkingRoom failed for corridor STAGE");

    // 3-enemy cluster in the 2 m corridor (Lead + Left Flanker + Right Flanker)
    const std::array<Vec3, 3> enemies{{{0.0f, 0.0f, 0.0f}, {-0.58f, 0.0f, 0.55f}, {0.58f, 0.0f, 0.50f}}};

    // Tracked weapon grip + WeightedWeapon for frameChange() invariance verification
    const Pose grip{hands::apply(entry, {0.24f, -0.25f, -0.42f}), entry.q};
    const Vec3 bladeTip{0.0f, 0.0f, -0.70f};
    const Vec3 relativeHand = iron::rotate(hands::inverse(entry.q), grip.p - entry.p);

    vr::WeightedWeapon blade;
    blade.step(0.01f, grip, bladeTip, 0.8f);

    BloodWaltzMotion motion;
    AdrenalineSiphon siphon;
    motion.begin(entry, corridor, 1.0f);
    siphon.reset(0.0f);

    // Metrics accumulators
    float maxHeadY = 0.0f;
    float minHeadY = 10.0f;
    float maxAbsX = 0.0f;
    float maxHandDrift = 0.0f;
    float maxFrameDeltaErr = 0.0f;
    int falseSwings = 0;
    int totalFrames = 0;
    int flankStealsDetected = 0;
    std::map<std::string, int> moveCounts;

    // Scripted reactive outcomes exercising every branch in the Parry-Slingshot graph:
    // Parry -> SlingshotVault, Parry (chain 2) -> SpinSlash360, Catch -> AerialRiposte,
    // Catch (high energy) -> BackflipFire, Miss -> RecoverySlide, FlankerSteal -> CrossAisleWallRun.
    const std::array<Outcome, 12> scriptedOutcomes{{
        Outcome::Parry,
        Outcome::Parry,        // triggers SpinSlash360 (chain 2)
        Outcome::Catch,        // triggers AerialRiposte or BackflipFire
        Outcome::Catch,        // triggers BackflipFire / AerialRiposte
        Outcome::FlankerSteal, // triggers CrossAisleWallRun
        Outcome::Miss,         // triggers RecoverySlide & resets chain
        Outcome::Parry,        // SlingshotVault
        Outcome::Catch,        // AerialRiposte
        Outcome::Catch,        // BackflipFire (when energy >= 0.65)
        Outcome::FlankerSteal, // CrossAisleWallRun
        Outcome::Parry,        // SpinSlash360
        Outcome::Miss          // RecoverySlide
    }};

    const float dtReal = 1.0f / 120.0f;
    int64_t beatCursor = 16; // enter on phrase 1 where energy & accents are active

    for (size_t stepIdx = 0; stepIdx < scriptedOutcomes.size(); ++stepIdx) {
        // Pick a real beat from the beatmap; for high-energy BackflipFire test, advance to an energy>=0.65 beat
        if (stepIdx == 8) {
            while (size_t(beatCursor) + 2 < beatmap.notes.size() && beatmap.notes[size_t(beatCursor)].energy < 0.68f) {
                beatCursor += 2;
            }
        }
        const Performance perf = beatmap.performanceAt(beatCursor);
        const Note solo = conductor.challenge(137, beatCursor, Kit::Mixed);
        if (vr::rhythm::flankLane(perf, solo) >= 0) ++flankStealsDetected;

        const float periodS = float(conductor.period());
        const Outcome outcome = scriptedOutcomes[stepIdx];
        siphon.bank(outcome, perf.accent, true);
        const BranchDecision dec = motion.triggerBranch(corridor, outcome, perf, solo, enemies, periodS);
        moveCounts[moveName(dec.move)]++;

        // Verify exact branching graph semantics
        if (outcome == Outcome::Miss) require(dec.move == WaltzMove::RecoverySlide, "Miss must trigger RecoverySlide");
        if (outcome == Outcome::FlankerSteal) require(dec.move == WaltzMove::CrossAisleWallRun, "FlankerSteal must trigger CrossAisleWallRun");
        if (stepIdx == 0) require(dec.move == WaltzMove::SlingshotVault, "First Parry must trigger SlingshotVault");
        if (stepIdx == 1) require(dec.move == WaltzMove::SpinSlash360, "Chain-2 Parry must trigger SpinSlash360");

        // Simulate one beat (~0.45 s) at 120 Hz
        const int frames = int(std::ceil(periodS / dtReal));
        for (int f = 0; f < frames; ++f) {
            const float dtWorld = siphon.step(dtReal, false, false);
            conductor.tick(dtWorld, 0.0, true, true);
            const Pose beforeHand = motion.map(grip);
            motion.step(corridor, dtWorld, dtReal);
            const Pose change = motion.frameChange();
            const Pose head = motion.map(entry);
            const Pose hand = motion.map(grip);

            const float deltaErr = iron::length(hands::apply(change, beforeHand.p) - hand.p);
            const float handDrift = iron::length(iron::rotate(hands::inverse(head.q), hand.p - head.p) - relativeHand);
            maxFrameDeltaErr = std::max(maxFrameDeltaErr, deltaErr);
            maxHandDrift = std::max(maxHandDrift, handDrift);
            require(deltaErr < 1e-4f, "frameChange() lost tracked hand");
            require(handDrift < 1e-4f, "hand drifted relative to head during acrobatics");

            blade.reframe(change);
            const auto swing = blade.step(dtReal, hand, bladeTip, 0.8f);
            if (swing.started || swing.parrying) ++falseSwings;

            maxHeadY = std::max(maxHeadY, head.p.y);
            minHeadY = std::min(minHeadY, head.p.y);
            maxAbsX = std::max(maxAbsX, std::abs(head.p.x));

            require(head.p.y <= BloodWaltzMotion::kHeadCeilingY + 1e-3f, "exceeded 2.22 m head ceiling below 2.32 m vault");
            require(corridor.walkable(head.p), "head left 2 m corridor");
            for (float ipd : {-0.034f, 0.034f}) {
                require(corridor.walkable(hands::apply(head, {ipd, 0.0f, 0.0f})), "stereo eye clipped corridor wall");
            }
            ++totalFrames;
        }
        beatCursor += 2;
    }

    require(moveCounts["SlingshotVault"] >= 1, "SlingshotVault not exercised");
    require(moveCounts["AerialRiposte"] >= 1, "AerialRiposte not exercised");
    require(moveCounts["RecoverySlide"] >= 1, "RecoverySlide not exercised");
    require(moveCounts["CrossAisleWallRun"] >= 1, "CrossAisleWallRun not exercised");
    require(moveCounts["SpinSlash360"] >= 1, "SpinSlash360 not exercised");
    require(moveCounts["BackflipFire"] >= 1, "BackflipFire not exercised");
    require(falseSwings == 0, "WeightedWeapon::reframe() triggered false swing during acrobatics");

    // 4. Verify Adrenaline Siphon bullet-time (0.22x -> 0.65x soft floor -> 1.0x) on Reload AND Spellcast
    siphon.reset(0.60f);
    float reloadMinRate = 1.0f;
    float reloadEmptyRate = 1.0f;
    float peakDitherRing = 0.0f;
    float minLowpassHz = 20000.0f;

    // Drain during reload for 2.2 s real time (0.60 / 0.42 ~= 1.43 s to empty, then holds at 0.65x)
    for (int f = 0; f < int(2.2f / dtReal); ++f) {
        siphon.step(dtReal, true, false);
        reloadMinRate = std::min(reloadMinRate, siphon.dilationRate);
        peakDitherRing = std::max(peakDitherRing, siphon.ditherRingIntensity);
        minLowpassHz = std::min(minLowpassHz, siphon.audioLowpassHz);
        if (siphon.focus <= 0.0f) reloadEmptyRate = siphon.dilationRate;
    }
    require(reloadMinRate <= 0.23f && reloadMinRate >= 0.219f, "Reload siphon did not reach 0.22x dilation");
    require(std::abs(reloadEmptyRate - 0.65f) < 0.02f, "Empty-focus reload did not ramp smoothly to 0.65x soft floor");
    require(peakDitherRing > 0.95f, "Radial PSX-dither focus ring did not activate");
    require(minLowpassHz < 950.0f, "Audio lowpass filter did not sweep down during siphon");

    // Release reload and verify smooth recovery to 1.0x
    for (int f = 0; f < int(1.0f / dtReal); ++f) siphon.step(dtReal, false, false);
    require(std::abs(siphon.dilationRate - 1.0f) < 0.01f, "Dilation did not recover to 1.0x after reload");

    // Now test Spellcast siphon with banked focus
    siphon.bank(Outcome::Parry, 0.8f, true);
    siphon.bank(Outcome::Catch, 0.9f, true);
    float castMinRate = 1.0f;
    float castEmptyRate = 1.0f;
    for (int f = 0; f < int(2.4f / dtReal); ++f) {
        siphon.step(dtReal, false, true);
        castMinRate = std::min(castMinRate, siphon.dilationRate);
        if (siphon.focus <= 0.0f) castEmptyRate = siphon.dilationRate;
    }
    require(castMinRate <= 0.23f && castMinRate >= 0.219f, "Spellcast siphon did not reach 0.22x dilation");
    require(std::abs(castEmptyRate - 0.65f) < 0.02f, "Empty-focus spellcast did not settle at 0.65x soft floor");
    for (int f = 0; f < int(1.0f / dtReal); ++f) siphon.step(dtReal, false, false);

    // 5. Verify Spiral-Down Grounding back to exact anchor on ceaseCombat()
    // Launch one more move so we cease combat while displaced and airborne
    motion.triggerBranch(corridor, Outcome::Catch, {0.8f, 0.8f, 1, false, false},
                         conductor.challenge(137, 24, Kit::Mixed), enemies, 0.45f);
    for (int f = 0; f < 18; ++f) motion.step(corridor, dtReal, dtReal);
    const Pose displacedHead = motion.map(entry);
    const float startReturnDist = iron::length(displacedHead.p - entry.p);
    require(startReturnDist > 0.25f, "Expected player to be displaced before ceaseCombat()");

    motion.ceaseCombat();
    require(motion.isReturning(), "ceaseCombat() did not enter SpiralReturn");
    int spiralFrames = 0;
    while (motion.active() && spiralFrames < 400) {
        const Pose beforeHand = motion.map(grip);
        motion.step(corridor, dtReal, dtReal);
        const Pose change = motion.frameChange();
        const Pose head = motion.map(entry);
        const Pose hand = motion.map(grip);
        require(iron::length(hands::apply(change, beforeHand.p) - hand.p) < 1e-4f, "frameChange() broke during SpiralReturn");
        require(corridor.walkable(head.p), "SpiralReturn left corridor bounds");
        require(head.p.y <= BloodWaltzMotion::kHeadCeilingY + 1e-3f, "SpiralReturn exceeded ceiling");
        blade.reframe(change);
        const auto swing = blade.step(dtReal, hand, bladeTip, 0.8f);
        require(!swing.started && !swing.parrying, "SpiralReturn caused false weapon swing");
        ++spiralFrames;
    }
    require(!motion.active() && !motion.isReturning(), "SpiralReturn did not complete");
    const Pose restoredHead = motion.map(entry);
    const Pose restoredHand = motion.map(grip);
    const float returnPosErr = iron::length(restoredHead.p - entry.p);
    const float returnRotErr = quatAngleError(restoredHead.q, entry.q);
    const float returnHandErr = iron::length(restoredHand.p - grip.p);
    require(returnPosErr < 1e-5f, "SpiralReturn did not restore exact anchor position");
    require(returnRotErr < 1e-5f, "SpiralReturn did not restore exact anchor orientation");
    require(returnHandErr < 1e-5f, "SpiralReturn did not restore exact tracked hand");

    // 6. Verify ceiling clearance across seated (0.85 m), standing (1.62 m), and tall (2.18 m) players
    for (float h : {0.85f, 1.62f, 2.18f}) {
        Pose p{{0.0f, h, 2.0f}, {}};
        BloodWaltzMotion m;
        m.begin(p, corridor, 1.0f);
        m.triggerBranch(corridor, Outcome::Catch, {0.9f, 0.9f, 2, false, false},
                        conductor.challenge(137, 32, Kit::Mixed), enemies, 0.44f);
        for (int f = 0; f < 60; ++f) {
            m.step(corridor, dtReal, dtReal);
            const auto head = m.map(p);
            require(head.p.y <= BloodWaltzMotion::kHeadCeilingY + 1e-3f, "Height check violated 2.22 m ceiling");
            require(head.p.y >= BloodWaltzMotion::kMinSlideEyeY - 1e-3f, "Height check violated floor clearance");
        }
    }

    // 7. Print compact JSON metrics summary to stdout
    nlohmann::json metrics = {
        {"prototype", "06_blood_waltz"},
        {"status", "PASS"},
        {"beatmap", beatmap.audio},
        {"beatmap_notes", beatmap.notes.size()},
        {"stage_playspace_m", {{"width", clearStage->area.width}, {"depth", clearStage->area.depth}}},
        {"branch_moves", moveCounts},
        {"flank_steals_observed", flankStealsDetected},
        {"adrenaline_siphon", {
            {"reload_min_rate", reloadMinRate},
            {"reload_empty_soft_floor", reloadEmptyRate},
            {"cast_min_rate", castMinRate},
            {"cast_empty_soft_floor", castEmptyRate},
            {"peak_dither_ring", peakDitherRing},
            {"min_lowpass_hz", minLowpassHz}
        }},
        {"acrobatics", {
            {"frames_checked", totalFrames},
            {"max_head_y_m", maxHeadY},
            {"min_head_y_m", minHeadY},
            {"vault_ceiling_m", BloodWaltzMotion::kVaultSpringY},
            {"max_abs_x_m", maxAbsX},
            {"corridor_half_width_m", corridor.halfWidth},
            {"max_hand_drift_m", maxHandDrift},
            {"max_frame_delta_err_m", maxFrameDeltaErr},
            {"false_weapon_swings", falseSwings}
        }},
        {"spiral_return", {
            {"start_displacement_m", startReturnDist},
            {"spiral_frames", spiralFrames},
            {"return_duration_s", spiralFrames * dtReal},
            {"final_pos_err_m", returnPosErr},
            {"final_rot_err_rad", returnRotErr},
            {"final_hand_err_m", returnHandErr}
        }}
    };
    std::cout << metrics.dump(2) << "\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << "FAIL: " << e.what() << "\n";
    return 1;
}
