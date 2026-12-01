// Prototype 03: Polyrhythmic Dual-Hand Conductor — standalone C++20 simulation.
// Reuses native/rhythm_game.hpp, native/rhythm_motion.hpp, native/rhythm_group.hpp,
// and native/physical_room.hpp without modifying any file under native/.
#pragma once

#include "rhythm_game.hpp"
#include "rhythm_group.hpp"
#include "rhythm_motion.hpp"
#include "physical_room.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace vesper::proto::poly_tempo {

using iron::Quaternion;
using iron::Vec3;
using vesper::hands::Pose;
using vesper::vr::ClearRoom;
using vesper::vr::PhysicalRoom;
using vesper::vr::rhythm::Action;
using vesper::vr::rhythm::CombatMotion;
using vesper::vr::rhythm::Conductor;
using vesper::vr::rhythm::Kit;
using vesper::vr::rhythm::Note;
using vesper::vr::rhythm::Performance;
using vesper::vr::rhythm::Score;

constexpr float kCeilingVaultM = 2.32f;
constexpr float kMaxHeadYM = 2.22f;
constexpr float kWallClearanceM = 0.12f;
constexpr float kMaxComfortRollDeg = 28.0f;
constexpr float kGhostReturnDurationS = 1.5f;

inline float smootherstep(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * x * (10.0f - 15.0f * x + 6.0f * x * x);
}

inline double smootherstepD(double x) {
    x = std::clamp(x, 0.0, 1.0);
    return x * x * x * (10.0 - 15.0 * x + 6.0 * x * x);
}

inline Quaternion slerp(Quaternion a, Quaternion b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    if (d < 0.0f) {
        d = -d;
        b = {-b.x, -b.y, -b.z, -b.w};
    }
    if (d > 0.9995f) {
        return iron::normalized({
            a.x + (b.x - a.x) * t,
            a.y + (b.y - a.y) * t,
            a.z + (b.z - a.z) * t,
            a.w + (b.w - a.w) * t
        });
    }
    const float theta = std::acos(std::clamp(d, -1.0f, 1.0f));
    const float sinTheta = std::sin(theta);
    const float w0 = std::sin((1.0f - t) * theta) / sinTheta;
    const float w1 = std::sin(t * theta) / sinTheta;
    return iron::normalized({
        w0 * a.x + w1 * b.x,
        w0 * a.y + w1 * b.y,
        w0 * a.z + w1 * b.z,
        w0 * a.w + w1 * b.w
    });
}

inline float quatAngleRad(Quaternion a, Quaternion b) {
    const Quaternion err = iron::compose(a, hands::inverse(b));
    const float v = std::sqrt(err.x * err.x + err.y * err.y + err.z * err.z);
    return 2.0f * std::atan2(v, std::abs(err.w));
}

// Measures horizon bank/roll angle in degrees from a world head orientation.
inline float rollDegrees(Quaternion q) {
    const Vec3 right = iron::rotate(q, {1.0f, 0.0f, 0.0f});
    const Vec3 up = iron::rotate(q, {0.0f, 1.0f, 0.0f});
    return std::abs(std::atan2(right.y, up.y)) * (180.0f / iron::pi);
}

// -----------------------------------------------------------------------------
// 1. Beatmap JSON Loader (reads real audio/rhythm/beatmaps/*.json)
// -----------------------------------------------------------------------------
struct BeatmapEntry {
    int64_t beat = 0;
    double timeS = 0.0;
    float energy = 0.5f;
    float accent = 0.5f;
    int phrase = 0;
    bool phraseStart = false;
    bool rest = false;
    std::string mixedAction = "rest";
    std::string bladeAction = "rest";
    std::string gunAction = "rest";
};

struct BeatmapChart {
    std::string audio;
    std::vector<BeatmapEntry> notes;

    static BeatmapChart load(const std::filesystem::path& path) {
        std::ifstream in(path);
        if (!in) throw std::runtime_error("Cannot open beatmap: " + path.string());
        const auto j = nlohmann::json::parse(in);
        BeatmapChart chart;
        chart.audio = j.value("audio", std::string{});
        for (const auto& row : j.at("notes")) {
            BeatmapEntry e;
            e.beat = row.value("beat", int64_t(0));
            e.timeS = row.value("time_s", 0.0);
            e.energy = row.value("energy", 0.5f);
            e.accent = row.value("accent", 0.5f);
            e.phrase = row.value("phrase", 0);
            e.phraseStart = row.value("phrase_start", false);
            e.rest = row.value("rest", false);
            if (row.contains("mixed") && row["mixed"].is_object())
                e.mixedAction = row["mixed"].value("action", std::string{"rest"});
            if (row.contains("blade") && row["blade"].is_object())
                e.bladeAction = row["blade"].value("action", std::string{"rest"});
            if (row.contains("gun") && row["gun"].is_object())
                e.gunAction = row["gun"].value("action", std::string{"rest"});
            chart.notes.push_back(std::move(e));
        }
        return chart;
    }
};

// -----------------------------------------------------------------------------
// 2. Dual-Hand Polyrhythmic Split-Stream Scorer
// -----------------------------------------------------------------------------
enum class CasterSubdivision { HalfTime, Triplet3over2 };

struct CasterWindow {
    CasterSubdivision mode = CasterSubdivision::HalfTime;
    int strokeIndex = 0;       // 0 for HalfTime; 0, 1, 2 for Triplet3over2
    double targetBeatPos = 0;  // continuous beat position (e.g. 2k + 2/3)
    double errorSeconds = 0;
    bool hit = false;
};

struct FlankerSyncopation {
    int lane = -1;            // -1 none, 0 left flanker, 1 right flanker
    double targetBeatPos = 0; // off-beat (beat + 0.5) or flankLane steal
    bool isOffbeatUpbeat = false;
};

struct DualHandMetrics {
    int weaponQuarterHits = 0;
    int weaponQuarterTotal = 0;
    int casterHalfTimeHits = 0;
    int casterTripletHits = 0;
    int casterTimedStrokes = 0;
    int flankerSyncopations = 0;
    int flankerCounters = 0;
    int simultaneousDualBeats = 0;
};

class PolySplitStream {
public:
    static CasterSubdivision casterModeFor(float energy) {
        return energy >= 0.65f ? CasterSubdivision::Triplet3over2 : CasterSubdivision::HalfTime;
    }

    // Evaluates whether the empty casting hand's rune stroke lands inside the
    // active half-time (1 per 2 beats) or 3:2 triplet (3 per 2 beats) window.
    static CasterWindow evaluateCasterStroke(double beatPos, double beatPeriod,
                                             double transportRate, float energy) {
        const auto mode = casterModeFor(energy);
        const int64_t spanStart = static_cast<int64_t>(std::floor(beatPos / 2.0)) * 2;
        const double tolS = std::min(0.125, 0.24 * beatPeriod / std::max(0.25, transportRate));

        CasterWindow best;
        best.mode = mode;
        best.errorSeconds = 1e9;
        const int count = (mode == CasterSubdivision::Triplet3over2) ? 3 : 1;
        const double step = 2.0 / static_cast<double>(count);

        for (int s = 0; s < count; ++s) {
            const double target = static_cast<double>(spanStart) + s * step;
            const double errBeats = std::abs(beatPos - target);
            const double errS = (errBeats * beatPeriod) / std::max(0.25, transportRate);
            if (errS < best.errorSeconds) {
                best.strokeIndex = s;
                best.targetBeatPos = target;
                best.errorSeconds = errS;
                best.hit = (errS <= tolS);
            }
        }
        // Also check next span onset in case beatPos is right before 2*(k+1)
        const double nextOnset = static_cast<double>(spanStart + 2);
        const double nextErrS = (std::abs(beatPos - nextOnset) * beatPeriod) / std::max(0.25, transportRate);
        if (nextErrS < best.errorSeconds) {
            best.strokeIndex = 0;
            best.targetBeatPos = nextOnset;
            best.errorSeconds = nextErrS;
            best.hit = (nextErrS <= tolS);
        }
        return best;
    }

    // Flankers strike on native flankLane() steals OR off-beat syncopations (+0.5 upbeat).
    static FlankerSyncopation flankerAt(const Performance& perf, const Note& solo) {
        FlankerSyncopation out{};
        if (perf.rest) return out;
        const int nativeLane = vesper::vr::rhythm::flankLane(perf, solo);
        if (nativeLane >= 0) {
            out.lane = nativeLane;
            out.targetBeatPos = static_cast<double>(solo.beat) + 0.5;
            out.isOffbeatUpbeat = true;
            return out;
        }
        if ((perf.energy + 0.55f * perf.accent) >= 0.77f || perf.accent >= 0.62f) {
            out.lane = static_cast<int>((solo.beat + perf.phrase) & 1);
            out.targetBeatPos = static_cast<double>(solo.beat) + 0.5;
            out.isOffbeatUpbeat = true;
        }
        return out;
    }
};

// -----------------------------------------------------------------------------
// 3. Elastic Rubato Dilation (1.0x -> 0.35x -> 1.0x bell curve, ~2.5x beat stretch)
// -----------------------------------------------------------------------------
enum class RubatoCause { None, Reload, Spellcast };

struct RubatoEpisode {
    RubatoCause cause = RubatoCause::None;
    int64_t beatIndex = 0;
    double nominalBeatS = 0.0;
    double realDurationS = 0.0;
    double musicalBeatsAdvanced = 0.0;
    double minRate = 1.0;
    double stretchRatio = 1.0;
    double barSyncErrorBeats = 0.0;
};

class ElasticRubato {
    static constexpr double kMinRate = 0.35;
    static constexpr double kShoulder = 0.14;

    bool active_ = false;
    RubatoCause cause_ = RubatoCause::None;
    int64_t beatIndex_ = -1;
    double nominalBeatS_ = 0.433;
    double progressU_ = 0.0;       // normalized musical beat progress [0, 1]
    double realElapsedS_ = 0.0;
    double musicElapsedS_ = 0.0;
    double minRateSeen_ = 1.0;
    double currentRate_ = 1.0;
    std::vector<RubatoEpisode> history_;

public:
    static double bellRate(double u) {
        u = std::clamp(u, 0.0, 1.0);
        double alpha = 0.0;
        if (u < kShoulder) {
            alpha = smootherstepD(u / kShoulder);
        } else if (u > 1.0 - kShoulder) {
            alpha = smootherstepD((1.0 - u) / kShoulder);
        } else {
            const double mid = (u - kShoulder) / (1.0 - 2.0 * kShoulder);
            alpha = 0.97 + 0.03 * std::sin(iron::pi * mid);
        }
        return 1.0 - (1.0 - kMinRate) * alpha;
    }

    static double lowpassHz(double rate) {
        const double norm = std::clamp((rate - kMinRate) / (1.0 - kMinRate), 0.0, 1.0);
        return 1100.0 + 16900.0 * norm * norm;
    }

    void trigger(RubatoCause cause, int64_t beatIndex, double nominalBeatS) {
        if (cause == RubatoCause::None || nominalBeatS <= 0.0) return;
        active_ = true;
        cause_ = cause;
        beatIndex_ = beatIndex;
        nominalBeatS_ = nominalBeatS;
        progressU_ = 0.0;
        realElapsedS_ = 0.0;
        musicElapsedS_ = 0.0;
        minRateSeen_ = 1.0;
        currentRate_ = 1.0;
    }

    // Advances the rubato episode by real delta time dt. Returns musical dt to feed transport.
    double step(double dt) {
        if (!active_ || dt <= 0.0) {
            currentRate_ = 1.0;
            return dt;
        }
        // RK2 midpoint integration for high-accuracy musical bar integrity.
        const double r0 = bellRate(progressU_);
        const double uMid = std::clamp(progressU_ + 0.5 * (dt * r0) / nominalBeatS_, 0.0, 1.0);
        const double rMid = bellRate(uMid);
        double musicDt = dt * rMid;

        const double remainingMusicS = (1.0 - progressU_) * nominalBeatS_;
        if (musicDt >= remainingMusicS) {
            // Exact completion at beat boundary: zero bar drift.
            const double fracReal = remainingMusicS / std::max(0.01, rMid);
            realElapsedS_ += fracReal;
            musicElapsedS_ += remainingMusicS;
            progressU_ = 1.0;
            minRateSeen_ = std::min(minRateSeen_, rMid);
            currentRate_ = 1.0;

            RubatoEpisode ep;
            ep.cause = cause_;
            ep.beatIndex = beatIndex_;
            ep.nominalBeatS = nominalBeatS_;
            ep.realDurationS = realElapsedS_;
            ep.musicalBeatsAdvanced = musicElapsedS_ / nominalBeatS_;
            ep.minRate = minRateSeen_;
            ep.stretchRatio = realElapsedS_ / nominalBeatS_;
            ep.barSyncErrorBeats = std::abs(ep.musicalBeatsAdvanced - 1.0);
            history_.push_back(ep);

            active_ = false;
            cause_ = RubatoCause::None;
            const double leftoverReal = std::max(0.0, dt - fracReal);
            return remainingMusicS + leftoverReal;
        }

        progressU_ += musicDt / nominalBeatS_;
        realElapsedS_ += dt;
        musicElapsedS_ += musicDt;
        currentRate_ = bellRate(progressU_);
        minRateSeen_ = std::min(minRateSeen_, currentRate_);
        return musicDt;
    }

    bool active() const { return active_; }
    RubatoCause cause() const { return cause_; }
    double rate() const { return currentRate_; }
    double progress() const { return progressU_; }
    double filterHz() const { return lowpassHz(currentRate_); }
    const std::vector<RubatoEpisode>& history() const { return history_; }
};

// -----------------------------------------------------------------------------
// 4. Banked Wall-Run, Corkscrew Dash & Ghost-Step Collapse
// -----------------------------------------------------------------------------
enum class PolyManeuver { GroundedGlide, BankedWallRun, CorkscrewDash, GhostStepReturn };

struct MotionMetrics {
    float maxRollDeg = 0.0f;
    float maxHeadYM = 0.0f;
    float minWallClearanceM = 10.0f;
    float maxReframePosErrM = 0.0f;
    float maxReframeAngErrRad = 0.0f;
    int wallRuns = 0;
    int corkscrewDashes = 0;
    int groundedGlides = 0;
    float returnDurationS = 0.0f;
    float finalAnchorPosErrM = 0.0f;
    float finalAnchorAngErrRad = 0.0f;
    bool ghostCompleted = false;
};

class PolyCombatMotion {
    bool running_ = false;
    bool travelling_ = false;
    bool returning_ = false;
    int64_t lastTravelBeat_ = -1;
    unsigned count_ = 0;
    PolyManeuver maneuver_ = PolyManeuver::GroundedGlide;

    Pose anchor_{};
    Pose transform_{};
    Pose delta_{};
    Pose returnStart_{};

    Vec3 start_{};
    Vec3 landing_{};
    float eyeHeight_ = 1.66f;
    float initialYaw_ = 0.0f;
    float fromYaw_ = 0.0f;
    float toYaw_ = 0.0f;
    float side_ = 1.0f;
    float returnElapsed_ = 0.0f;
    float ghostAlpha_ = 0.0f;

    std::optional<ClearRoom> stageFootprint_;

    static float bearing(Vec3 direction, float fallback) {
        return std::hypot(direction.x, direction.z) > 0.001f
            ? std::atan2(-direction.x, -direction.z) : fallback;
    }

    void updateDelta(const Pose& previous) {
        delta_.q = iron::compose(transform_.q, hands::inverse(previous.q));
        delta_.p = transform_.p - iron::rotate(delta_.q, previous.p);
    }

    static float clampCorridorX(const dungeon::DungeonRoom& room, float x) {
        const float limit = std::max(0.15f, room.halfWidth - kWallClearanceM);
        return std::clamp(x, -limit, limit);
    }

    std::optional<Vec3> chooseLanding(const dungeon::DungeonRoom& room, Vec3 enemy,
                                      std::span<const Vec3> residents, float preferredSide) const {
        const float limitX = std::max(0.15f, room.halfWidth - kWallClearanceM);
        const float targetZ = std::clamp(enemy.z + 1.05f, -6.0f, 6.0f);
        const std::array<float, 4> xCandidates{
            preferredSide * std::min(0.76f, limitX),
            -preferredSide * std::min(0.76f, limitX),
            preferredSide * std::min(0.42f, limitX),
            0.0f
        };
        for (float cx : xCandidates) {
            Vec3 cand{std::clamp(cx, -limitX, limitX), room.height(cx, targetZ) + eyeHeight_, targetZ};
            if (!room.lineOfSight(start_, cand) || !room.lineOfSight(cand, enemy)) continue;
            bool clear = true;
            for (Vec3 r : residents) {
                if (std::hypot(cand.x - r.x, cand.z - r.z) < 0.42f) {
                    clear = false;
                    break;
                }
            }
            if (clear) return cand;
        }
        return std::nullopt;
    }

public:
    static PolyManeuver selectManeuver(float energy, float accent, unsigned stepIndex) {
        if (energy < 0.40f && accent < 0.55f) return PolyManeuver::GroundedGlide;
        if (accent >= 0.62f || (stepIndex % 2 == 1)) return PolyManeuver::CorkscrewDash;
        return PolyManeuver::BankedWallRun;
    }

    void begin(Pose worldHead, const PhysicalRoom& physRoom, dungeon::Playspace stage) {
        *this = {};
        running_ = true;
        anchor_ = worldHead;
        eyeHeight_ = worldHead.p.y;
        initialYaw_ = bearing(iron::rotate(anchor_.q, {0.0f, 0.0f, -1.0f}), 0.0f);
        start_ = landing_ = anchor_.p;
        fromYaw_ = toYaw_ = initialYaw_;
        stageFootprint_ = vesper::vr::clearWalkingRoom(physRoom, stage, anchor_.p, kWallClearanceM);
    }

    void stepCombat(const dungeon::DungeonRoom& room, Vec3 enemyFeet, int64_t beat,
                    float phase, float energy, float accent,
                    std::span<const Vec3> residents = {}) {
        delta_ = {};
        if (!running_ || returning_ || beat < 0 || !std::isfinite(phase)) return;
        const Pose previous = transform_;

        const int64_t travelBeat = (beat % 2) ? beat : beat - 1;
        if (!count_ || travelBeat > lastTravelBeat_) {
            start_ = landing_;
            fromYaw_ = toYaw_;
            maneuver_ = selectManeuver(energy, accent, count_);
            side_ = (count_ % 2 == 0) ? 1.0f : -1.0f;
            auto next = chooseLanding(room, enemyFeet, residents, side_);
            landing_ = next.value_or(start_);
            toYaw_ = bearing(enemyFeet - landing_, fromYaw_);
            lastTravelBeat_ = travelBeat;
            ++count_;
        } else if (!travelling_) {
            return;
        }

        const float rawT = (beat % 2) ? phase : 1.0f;
        const float t = std::clamp(rawT / 0.72f, 0.0f, 1.0f);
        const float smooth = t * t * (3.0f - 2.0f * t);
        const float yaw = fromYaw_ + std::remainder(toYaw_ - fromYaw_, 2.0f * iron::pi) * smooth;

        Vec3 head = start_ + (landing_ - start_) * smooth;
        head.y = room.height(head.x, head.z) + eyeHeight_;

        float bankRad = 0.0f;
        if (t > 0.0f && t < 1.0f) {
            if (maneuver_ == PolyManeuver::BankedWallRun) {
                const float wallX = side_ * std::min(0.80f, room.halfWidth - kWallClearanceM);
                const float bow = std::sin(iron::pi * t);
                head.x = clampCorridorX(room, head.x + (wallX - head.x) * 0.72f * bow);
                const float lift = std::clamp(kMaxHeadYM - eyeHeight_, 0.0f, 0.34f);
                head.y = std::min(kMaxHeadYM, head.y + lift * bow);
                // Hard comfort clamp <= 28 deg (nominal 26 deg).
                const float maxRad = std::min(26.0f, kMaxComfortRollDeg) * (iron::pi / 180.0f);
                bankRad = side_ * maxRad * bow;
            } else if (maneuver_ == PolyManeuver::CorkscrewDash) {
                const float helix = std::sin(2.0f * iron::pi * t);
                const float arc = std::sin(iron::pi * t);
                head.x = clampCorridorX(room, head.x + side_ * 0.22f * helix);
                const float lift = std::clamp(kMaxHeadYM - eyeHeight_, 0.0f, 0.38f);
                head.y = std::min(kMaxHeadYM, head.y + lift * arc);
                // Helical bank clamped strictly <= 28 deg (nominal 24 deg).
                const float maxRad = std::min(24.0f, kMaxComfortRollDeg) * (iron::pi / 180.0f);
                bankRad = side_ * maxRad * helix;
            }
        }
        head.x = clampCorridorX(room, head.x);
        head.y = std::min(kMaxHeadYM, head.y);

        const Quaternion bank = hands::axisAngle({0.0f, 0.0f, 1.0f}, bankRad);
        transform_.q = iron::compose(iron::angles(yaw), iron::compose(bank, iron::angles(-initialYaw_)));
        transform_.p = head - iron::rotate(transform_.q, anchor_.p);
        travelling_ = t < 1.0f;
        updateDelta(previous);
    }

    void ceaseCombat() {
        if (!running_ || returning_) return;
        returning_ = true;
        travelling_ = false;
        maneuver_ = PolyManeuver::GhostStepReturn;
        returnStart_ = transform_;
        returnElapsed_ = 0.0f;
        ghostAlpha_ = 1.0f;
    }

    void stepReturn(float dt) {
        delta_ = {};
        if (!returning_ || dt <= 0.0f) return;
        const Pose previous = transform_;
        returnElapsed_ = std::min(kGhostReturnDurationS, returnElapsed_ + dt);
        const float tau = returnElapsed_ / kGhostReturnDurationS;
        const float e = smootherstep(tau);

        transform_.p = returnStart_.p * (1.0f - e);
        transform_.q = slerp(returnStart_.q, Quaternion{0.0f, 0.0f, 0.0f, 1.0f}, e);
        ghostAlpha_ = std::sin(iron::pi * std::clamp(tau, 0.0f, 1.0f));

        if (tau >= 1.0f) {
            transform_ = Pose{{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};
            ghostAlpha_ = 0.0f;
            returning_ = false;
            running_ = false;
        }
        updateDelta(previous);
    }

    Pose map(Pose explorationWorldPose) const {
        if (!running_ && !returning_) return explorationWorldPose;
        return {hands::apply(transform_, explorationWorldPose.p),
                iron::compose(transform_.q, explorationWorldPose.q)};
    }

    Pose frameChange() const { return delta_; }
    Pose anchor() const { return anchor_; }
    Pose currentTransform() const { return transform_; }
    PolyManeuver maneuver() const { return maneuver_; }
    bool active() const { return running_; }
    bool returning() const { return returning_; }
    bool moving() const { return travelling_ || returning_; }
    float ghostAlpha() const { return ghostAlpha_; }
    float returnProgress() const { return returnElapsed_ / kGhostReturnDurationS; }
    const std::optional<ClearRoom>& stageFootprint() const { return stageFootprint_; }
};

} // namespace vesper::proto::poly_tempo
