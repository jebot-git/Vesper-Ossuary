#pragma once
// Prototype 01: Pendulum Rail (Ribbon-Linked Phrase Choreography)
// Standalone C++20 simulation reusing native Vesper Ossuary rhythm, motion,
// group, and physical-room headers without modifying native/.

#include "rhythm_game.hpp"
#include "rhythm_group.hpp"
#include "rhythm_motion.hpp"
#include "physical_room.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace vesper::proto::pendulum_rail {

using iron::Vec3;
using iron::Quaternion;
using vesper::hands::Pose;
using vesper::dungeon::DungeonRoom;
using vesper::vr::ClearRoom;
using vesper::vr::rhythm::Action;
using vesper::vr::rhythm::Conductor;
using vesper::vr::rhythm::Kit;
using vesper::vr::rhythm::Note;
using vesper::vr::rhythm::Performance;
using vesper::vr::rhythm::Score;
using vesper::vr::rhythm::Zone;
using vesper::vr::rhythm::flankLane;

constexpr float kVaultCeilingM = 2.32f;
constexpr float kCeilingMarginM = 0.10f;
constexpr float kMaxHeadYM = kVaultCeilingM - kCeilingMarginM; // 2.22 m
constexpr float kWallClearanceM = 0.12f;
constexpr float kWallRunBankRad = 0.38397244f; // 22 deg (<= 28 deg comfort cap)
constexpr float kMinSlideEyeM = 0.78f;

inline float smoothstep(float u) {
    u = std::clamp(u, 0.f, 1.f);
    return u * u * (3.f - 2.f * u);
}

inline double smoothstepD(double u) {
    u = std::clamp(u, 0.0, 1.0);
    return u * u * (3.0 - 2.0 * u);
}

// ---------------------------------------------------------------------------
// 1. Chamber Focus (Automatic 0.30x Bullet-Time with Downbeat Phase-Lock)
// ---------------------------------------------------------------------------
enum class FocusTrigger { None, Reload, Spellcast };
enum class FocusPhase { Normal, Entering, Focused, PendingRelock };

class ChamberFocus {
public:
    static constexpr double kTargetRate = 0.30;
    static constexpr double kEaseInSeconds = 0.080; // 80 ms ease-in
    static constexpr double kRelockRampBeats = 0.35;

    FocusPhase phase() const { return phase_; }
    FocusTrigger trigger() const { return trigger_; }
    double rate() const { return rate_; }
    bool active() const { return phase_ != FocusPhase::Normal; }
    int64_t relockBeat() const { return relockBeat_; }
    int entries() const { return entries_; }
    int relocks() const { return relocks_; }
    double lastRelockBeatErrorS() const { return lastRelockErrorS_; }

    // Exponential lowpass cutoff sweep: 18000 Hz at 1.0x -> 650 Hz at 0.30x.
    float audioLowpassHz() const {
        const float u = std::clamp(float((1.0 - rate_) / (1.0 - kTargetRate)), 0.f, 1.f);
        return 18000.f * std::pow(650.f / 18000.f, u);
    }

    // Update focus state using real wall-clock dt and current musical state.
    // Returns effective dilated dt = realDt * rate().
    double update(double realDt, bool reloadActive, bool spellActive,
                  int64_t currentBeat, double musicTime, double beatPeriod,
                  const std::vector<double>& trackBeats, int64_t trackBeatOffset) {
        if (!std::isfinite(realDt) || realDt <= 0.0) return 0.0;

        const bool wantFocus = reloadActive || spellActive;
        const FocusTrigger nextTrig = reloadActive ? FocusTrigger::Reload
                                    : (spellActive ? FocusTrigger::Spellcast : FocusTrigger::None);

        if (wantFocus) {
            if (phase_ == FocusPhase::Normal || phase_ == FocusPhase::PendingRelock) {
                if (phase_ == FocusPhase::Normal) ++entries_;
                phase_ = FocusPhase::Entering;
                easeTimer_ = (1.0 - rate_) / (1.0 - kTargetRate) * kEaseInSeconds;
            }
            trigger_ = nextTrig;
        }

        if (phase_ == FocusPhase::Entering) {
            if (!wantFocus) {
                armRelock(currentBeat, musicTime, beatPeriod, trackBeats, trackBeatOffset);
            } else {
                easeTimer_ += realDt;
                const double u = std::clamp(easeTimer_ / kEaseInSeconds, 0.0, 1.0);
                rate_ = 1.0 - (1.0 - kTargetRate) * smoothstepD(u);
                if (u >= 1.0) {
                    rate_ = kTargetRate;
                    phase_ = FocusPhase::Focused;
                }
            }
        } else if (phase_ == FocusPhase::Focused) {
            rate_ = kTargetRate;
            if (!wantFocus) {
                armRelock(currentBeat, musicTime, beatPeriod, trackBeats, trackBeatOffset);
            }
        } else if (phase_ == FocusPhase::PendingRelock) {
            const double remaining = relockTargetTime_ - musicTime;
            const double rampSpan = std::max(0.05, kRelockRampBeats * beatPeriod);
            if (remaining <= 0.0) {
                rate_ = 1.0;
                phase_ = FocusPhase::Normal;
                trigger_ = FocusTrigger::None;
                lastRelockErrorS_ = std::abs(remaining);
                ++relocks_;
            } else if (remaining < rampSpan) {
                const double u = 1.0 - (remaining / rampSpan);
                rate_ = relockStartRate_ + (1.0 - relockStartRate_) * smoothstepD(u);
            } else {
                rate_ = relockStartRate_;
            }
        } else {
            rate_ = 1.0;
        }

        // Clamp the step if we would overshoot the downbeat during PendingRelock
        // so we land cleanly on the downbeat without phase drift.
        double dilatedDt = realDt * rate_;
        if (phase_ == FocusPhase::PendingRelock && musicTime + dilatedDt >= relockTargetTime_) {
            const double overshoot = (musicTime + dilatedDt) - relockTargetTime_;
            lastRelockErrorS_ = std::min(overshoot, realDt);
            rate_ = 1.0;
            phase_ = FocusPhase::Normal;
            trigger_ = FocusTrigger::None;
            ++relocks_;
        }
        return dilatedDt;
    }

    void reset() {
        phase_ = FocusPhase::Normal;
        trigger_ = FocusTrigger::None;
        rate_ = 1.0;
        easeTimer_ = 0.0;
        relockBeat_ = -1;
        relockTargetTime_ = 0.0;
        relockStartRate_ = kTargetRate;
    }

private:
    void armRelock(int64_t currentBeat, double musicTime, double beatPeriod,
                   const std::vector<double>& trackBeats, int64_t trackBeatOffset) {
        // Target next musical downbeat (beat % 4 == 0) strictly ahead of musicTime.
        int64_t nextDownbeat = ((std::max<int64_t>(0, currentBeat) / 4) + 1) * 4;
        auto lookupTime = [&](int64_t beat) -> double {
            const int64_t idx = beat - trackBeatOffset;
            if (idx >= 0 && static_cast<size_t>(idx) < trackBeats.size()) {
                return trackBeats[static_cast<size_t>(idx)];
            }
            return musicTime + std::max(1, int(beat - currentBeat)) * beatPeriod;
        };
        double targetT = lookupTime(nextDownbeat);
        while (targetT <= musicTime + 0.015) {
            nextDownbeat += 4;
            targetT = lookupTime(nextDownbeat);
        }
        relockBeat_ = nextDownbeat;
        relockTargetTime_ = targetT;
        relockStartRate_ = rate_;
        phase_ = FocusPhase::PendingRelock;
    }

    FocusPhase phase_ = FocusPhase::Normal;
    FocusTrigger trigger_ = FocusTrigger::None;
    double rate_ = 1.0;
    double easeTimer_ = 0.0;
    int64_t relockBeat_ = -1;
    double relockTargetTime_ = 0.0;
    double relockStartRate_ = kTargetRate;
    int entries_ = 0;
    int relocks_ = 0;
    double lastRelockErrorS_ = 0.0;
};

// ---------------------------------------------------------------------------
// 2. Ribbon-Linked 16-Beat Phrase Rail & Scoring
// ---------------------------------------------------------------------------
struct RibbonStation {
    int64_t beat = -1;
    Note note{Action::Rest, Zone::Torso, 0, -1};
    Performance perf{};
    int lane = -1; // -1 = Lead, 0 = Left Flanker, 1 = Right Flanker
    bool isRibbonOpener = false; // Block or Intercept
    bool isRibbonAnswer = false; // Counter or Riposte
    int64_t pairedBeat = -1;
};

struct ScoreSummary {
    int hits = 0;
    int misses = 0;
    int ribbonPairsCompleted = 0;
    int flankerStealsHit = 0;
    int streak = 0;
    int maxStreak = 0;
    double points = 0.0;
};

class RibbonChart {
public:
    static bool isOpener(Action a) { return a == Action::Block || a == Action::Intercept; }
    static bool isAnswer(Action a) { return a == Action::Counter || a == Action::Riposte; }

    static RibbonStation stationAt(const Conductor& conductor, uint32_t seed, int64_t beat, Kit kit) {
        RibbonStation s;
        s.beat = beat;
        s.note = conductor.challenge(seed, beat, kit);
        s.perf = conductor.performanceAt(beat);
        s.lane = flankLane(s.perf, s.note);
        s.isRibbonOpener = isOpener(s.note.action);
        s.isRibbonAnswer = isAnswer(s.note.action);
        if (s.isRibbonOpener) s.pairedBeat = beat + 2;
        else if (s.isRibbonAnswer && beat >= 2) s.pairedBeat = beat - 2;
        return s;
    }

    // Score a player action against the current beat station.
    bool judge(const Conductor& conductor, double focusRate, uint32_t seed, Kit kit,
               int64_t beat, Action performed, bool& wasRibbonBonus) {
        wasRibbonBonus = false;
        const auto st = stationAt(conductor, seed, beat, kit);
        if (st.note.action == Action::Rest) return false;

        // Dilated on-beat tolerance: scales cleanly with focusRate.
        const double distReal = conductor.distanceToBeat() / std::max(0.15, focusRate);
        const double tol = std::min(0.125, 0.24 * conductor.period() / std::max(0.15, focusRate));
        const bool onTime = distReal <= tol;

        if (onTime && performed == st.note.action) {
            ++summary_.hits;
            ++summary_.streak;
            summary_.maxStreak = std::max(summary_.maxStreak, summary_.streak);
            double pts = 100.0;
            if (st.isRibbonOpener) {
                chargedAnswerBeat_ = st.pairedBeat;
            } else if (st.isRibbonAnswer && chargedAnswerBeat_ == beat) {
                pts *= 1.5;
                wasRibbonBonus = true;
                ++summary_.ribbonPairsCompleted;
                chargedAnswerBeat_ = -1;
            }
            if (st.lane >= 0) ++summary_.flankerStealsHit;
            summary_.points += pts;
            return true;
        }
        ++summary_.misses;
        summary_.streak = 0;
        chargedAnswerBeat_ = -1;
        return false;
    }

    const ScoreSummary& summary() const { return summary_; }
    void reset() { summary_ = {}; chargedAnswerBeat_ = -1; }

private:
    ScoreSummary summary_{};
    int64_t chargedAnswerBeat_ = -1;
};

// ---------------------------------------------------------------------------
// 3. Odd-Beat Pendulum Arcs + Beat-Synced Rewind Glide
// ---------------------------------------------------------------------------
enum class PendulumMove { PendulumGlide, WallRunLeft, WallRunRight, LowSlide, Backflip };

inline const char* moveName(PendulumMove m) {
    switch (m) {
        case PendulumMove::WallRunLeft: return "WallRunLeft";
        case PendulumMove::WallRunRight: return "WallRunRight";
        case PendulumMove::LowSlide: return "LowSlide";
        case PendulumMove::Backflip: return "Backflip";
        case PendulumMove::PendulumGlide: return "PendulumGlide";
    }
    return "PendulumGlide";
}

struct TetherState {
    bool visible = false;
    Vec3 fromFeet{};
    Vec3 toOrigin{};
    float width = 0.f;
    float depth = 0.f;
    float progress = 0.f;
};

class PendulumMotion {
public:
    void begin(Pose worldHead, const DungeonRoom& room, std::optional<ClearRoom> clearRoom = std::nullopt) {
        *this = {};
        running_ = true;
        anchor_ = worldHead;
        eyeHeight_ = anchor_.p.y - room.height(anchor_.p.x, anchor_.p.z);
        initialYaw_ = bearing(iron::rotate(anchor_.q, {0, 0, -1}), 0.f);
        start_ = landing_ = anchor_.p;
        fromYaw_ = toYaw_ = initialYaw_;
        clearRoom_ = clearRoom;
    }

    // Select an odd-beat pendulum maneuver based on room geometry + beat energy/accent + next action.
    PendulumMove selectManeuver(const DungeonRoom& room, const Performance& perf,
                                Action nextAction, float preferredSide) const {
        // Low slide under incoming volleys (Intercept) or mid-energy phrases.
        if (nextAction == Action::Intercept || (perf.energy >= 0.55f && perf.accent < 0.65f)) {
            return PendulumMove::LowSlide;
        }
        // High energy/accent launches a ceiling-clamped backflip (avoiding back-to-back inversions).
        if ((perf.energy >= 0.70f || perf.accent >= 0.72f) && lastMove_ != PendulumMove::Backflip) {
            return PendulumMove::Backflip;
        }
        // Corridor wall-runs when lateral wall is within 1.05 m and clear.
        if (room.halfWidth > 0.55f && room.halfWidth <= 1.35f) {
            return preferredSide < 0.f ? PendulumMove::WallRunLeft : PendulumMove::WallRunRight;
        }
        return PendulumMove::PendulumGlide;
    }

    // Advance combat acrobatics on odd beats (completes by phase = 0.72).
    void stepCombat(const DungeonRoom& room, Vec3 enemyFeet, int64_t beat, float phase,
                    const Performance& perf, Action nextAction,
                    std::span<const Vec3> residents = {}) {
        delta_ = {};
        if (!running_ || returning_ || beat < 0 || !std::isfinite(phase)) return;
        const Pose previous = transform_;

        const int64_t travelBeat = (beat % 2) ? beat : beat - 1;
        if (!count_ || travelBeat > lastTravelBeat_) {
            start_ = landing_;
            fromYaw_ = toYaw_;
            side_ = ((count_ % 2) == 0) ? -1.f : 1.f;
            move_ = selectManeuver(room, perf, nextAction, side_);
            lastMove_ = move_;

            landing_ = chooseLanding(room, enemyFeet, residents);
            toYaw_ = bearing(enemyFeet - landing_, fromYaw_);
            lastTravelBeat_ = travelBeat;
            ++count_;
            ++moveCounts_[size_t(move_)];
        } else if (!travelling_) {
            return;
        }

        const float rawT = (beat % 2) ? phase : 1.f;
        poseArc(room, rawT);
        computeDelta(previous);
    }

    // Begin 2-beat Beat-Synced Rewind Glide back to saved exploration anchor.
    void beginReturn(double beatPeriod) {
        if (!running_ || returning_) return;
        returning_ = true;
        travelling_ = true;
        returnElapsed_ = 0.0;
        returnDuration_ = std::max(0.2, 2.0 * beatPeriod);
        returnStartHead_ = map(anchor_).p;
        returnStartYaw_ = bearing(iron::rotate(map(anchor_).q, {0, 0, -1}), initialYaw_);
        tether_.visible = true;
        tether_.toOrigin = clearRoom_ ? clearRoom_->center : Vec3{anchor_.p.x, 0.f, anchor_.p.z};
        tether_.width = clearRoom_ ? clearRoom_->area.width : 1.6f;
        tether_.depth = clearRoom_ ? clearRoom_->area.depth : 1.6f;
        tether_.progress = 0.f;
    }

    // Advance the 2-beat Rewind Glide using real or music dt.
    void stepReturn(const DungeonRoom& room, double dt) {
        delta_ = {};
        if (!running_ || !returning_ || !std::isfinite(dt) || dt <= 0.0) return;
        const Pose previous = transform_;

        returnElapsed_ += dt;
        const float s = std::clamp(float(returnElapsed_ / returnDuration_), 0.f, 1.f);
        const float u = smoothstep(s);

        const float yaw = returnStartYaw_ + std::remainder(initialYaw_ - returnStartYaw_, 2.f * iron::pi) * u;
        Vec3 head = returnStartHead_ + (anchor_.p - returnStartHead_) * u;
        const float floorY = room.height(head.x, head.z);
        const float arcLift = std::clamp(kMaxHeadYM - (floorY + eyeHeight_), 0.f, 0.10f) * std::sin(iron::pi * u);
        head.y = std::min(kMaxHeadYM, head.y + arcLift);
        head.x = clampWallX(room, head.x);

        if (s >= 1.f) {
            // Exact identity restoration at anchor.
            transform_ = {{0.f, 0.f, 0.f}, {0.f, 0.f, 0.f, 1.f}};
            travelling_ = false;
            returning_ = false;
            running_ = false;
            tether_.visible = false;
            tether_.progress = 1.f;
        } else {
            transform_.q = iron::compose(iron::angles(yaw), iron::angles(-initialYaw_));
            transform_.p = head - iron::rotate(transform_.q, anchor_.p);
            tether_.fromFeet = {head.x, floorY, head.z};
            tether_.progress = u;
        }
        computeDelta(previous);
    }

    Pose map(Pose explorationWorldPose) const {
        if (!running_ && !returning_) return explorationWorldPose;
        return {vesper::hands::apply(transform_, explorationWorldPose.p),
                iron::compose(transform_.q, explorationWorldPose.q)};
    }

    Pose frameChange() const { return delta_; }
    Pose anchor() const { return anchor_; }
    PendulumMove currentMove() const { return move_; }
    bool active() const { return running_; }
    bool returning() const { return returning_; }
    bool moving() const { return travelling_; }
    const TetherState& tether() const { return tether_; }
    float maxObservedHeadY() const { return maxObservedY_; }
    float minObservedWallClearance() const { return minWallClearance_; }
    const std::array<int, 5>& moveCounts() const { return moveCounts_; }

private:
    static float bearing(Vec3 direction, float fallback) {
        return std::hypot(direction.x, direction.z) > 0.001f
             ? std::atan2(-direction.x, -direction.z)
             : fallback;
    }

    float clampWallX(const DungeonRoom& room, float x) const {
        if (room.halfWidth <= kWallClearanceM) return x;
        const float limit = room.halfWidth - kWallClearanceM;
        return std::clamp(x, -limit, limit);
    }

    bool wallSafe(const DungeonRoom& room, Vec3 from, Vec3 to) const {
        if (!room.lineOfSight(from, to)) return false;
        constexpr std::array<Vec3, 4> margins{{
            {kWallClearanceM, 0, 0}, {-kWallClearanceM, 0, 0},
            {0, 0, kWallClearanceM}, {0, 0, -kWallClearanceM}
        }};
        for (const auto& m : margins) {
            if (!room.lineOfSight(from + m, to + m)) return false;
        }
        return true;
    }

    Vec3 chooseLanding(const DungeonRoom& room, Vec3 enemyFeet, std::span<const Vec3> residents) const {
        const float wallLimit = std::max(0.2f, room.halfWidth - kWallClearanceM);
        float targetX = 0.f;
        float targetDist = 1.15f;
        if (move_ == PendulumMove::WallRunLeft) {
            targetX = -std::min(wallLimit, std::max(0.35f, room.halfWidth - 0.28f));
            targetDist = 1.05f;
        } else if (move_ == PendulumMove::WallRunRight) {
            targetX = std::min(wallLimit, std::max(0.35f, room.halfWidth - 0.28f));
            targetDist = 1.05f;
        } else if (move_ == PendulumMove::LowSlide) {
            targetX = side_ * std::min(0.45f, wallLimit * 0.6f);
            targetDist = 0.95f;
        } else if (move_ == PendulumMove::Backflip) {
            targetX = 0.f;
            targetDist = 1.45f;
        } else {
            targetX = side_ * std::min(0.35f, wallLimit * 0.5f);
            targetDist = 1.10f;
        }

        const Vec3 dirFromEnemy = iron::unit(Vec3{start_.x - enemyFeet.x, 0, start_.z - enemyFeet.z}, {0, 0, 1});
        const std::array<Vec3, 3> candidates{{
            {clampWallX(room, targetX), 0.f, enemyFeet.z + dirFromEnemy.z * targetDist},
            {clampWallX(room, -targetX), 0.f, enemyFeet.z + dirFromEnemy.z * targetDist},
            {0.f, 0.f, enemyFeet.z + dirFromEnemy.z * 1.20f}
        }};

        for (Vec3 foot : candidates) {
            if (!wallSafe(room, {start_.x, 0.f, start_.z}, foot)) continue;
            bool clearBodies = std::hypot(foot.x - enemyFeet.x, foot.z - enemyFeet.z) >= 0.42f;
            for (Vec3 r : residents) {
                if (std::hypot(foot.x - r.x, foot.z - r.z) < 0.42f) {
                    clearBodies = false;
                    break;
                }
            }
            if (clearBodies) {
                return {foot.x, room.height(foot.x, foot.z) + eyeHeight_, foot.z};
            }
        }
        return start_;
    }

    void poseArc(const DungeonRoom& room, float rawT) {
        const float t = std::clamp(rawT / 0.72f, 0.f, 1.f);
        const float u = smoothstep(t);
        const float arcSin = std::sin(iron::pi * t);

        const float yaw = fromYaw_ + std::remainder(toYaw_ - fromYaw_, 2.f * iron::pi) * u;
        Vec3 head = start_ + (landing_ - start_) * u;
        const float floorY = room.height(head.x, head.z);
        head.y = floorY + eyeHeight_;

        Quaternion spin{0.f, 0.f, 0.f, 1.f};
        if (t > 0.f && t < 1.f) {
            if (move_ == PendulumMove::WallRunLeft || move_ == PendulumMove::WallRunRight) {
                const float wallSign = (move_ == PendulumMove::WallRunLeft) ? -1.f : 1.f;
                const float wallApexX = wallSign * std::max(0.25f, room.halfWidth - 0.28f);
                head.x = head.x + (wallApexX - head.x) * (0.65f * arcSin);
                const float lift = std::clamp(kMaxHeadYM - (floorY + eyeHeight_), 0.f, 0.24f);
                head.y += lift * arcSin;
                spin = vesper::hands::axisAngle({0.f, 0.f, 1.f}, -wallSign * kWallRunBankRad * arcSin);
            } else if (move_ == PendulumMove::LowSlide) {
                const float drop = std::min(0.58f, std::max(0.f, eyeHeight_ - kMinSlideEyeM));
                head.y -= drop * arcSin;
            } else if (move_ == PendulumMove::Backflip) {
                const float lift = std::clamp(kMaxHeadYM - (floorY + eyeHeight_), 0.f, 0.39f);
                head.y += lift * arcSin;
                spin = vesper::hands::axisAngle({1.f, 0.f, 0.f}, 2.f * iron::pi * u);
            } else {
                const float lift = std::clamp(kMaxHeadYM - (floorY + eyeHeight_), 0.f, 0.08f);
                head.y += lift * arcSin;
            }
        }

        // Enforce strict vault ceiling & 2 m corridor wall clearance.
        head.y = std::min(head.y, kMaxHeadYM);
        head.x = clampWallX(room, head.x);

        maxObservedY_ = std::max(maxObservedY_, head.y);
        if (room.halfWidth > 0.f) {
            minWallClearance_ = std::min(minWallClearance_, room.halfWidth - std::abs(head.x));
        }

        transform_.q = iron::compose(iron::angles(yaw), iron::compose(spin, iron::angles(-initialYaw_)));
        transform_.p = head - iron::rotate(transform_.q, anchor_.p);
        travelling_ = (t < 1.f);
    }

    void computeDelta(const Pose& previous) {
        delta_.q = iron::compose(transform_.q, vesper::hands::inverse(previous.q));
        delta_.p = transform_.p - iron::rotate(delta_.q, previous.p);
    }

    bool running_ = false;
    bool returning_ = false;
    bool travelling_ = false;
    int64_t lastTravelBeat_ = -1;
    unsigned count_ = 0;
    PendulumMove move_ = PendulumMove::PendulumGlide;
    PendulumMove lastMove_ = PendulumMove::PendulumGlide;
    Pose anchor_{};
    Pose transform_{{0, 0, 0}, {0, 0, 0, 1}};
    Pose delta_{{0, 0, 0}, {0, 0, 0, 1}};
    Vec3 start_{};
    Vec3 landing_{};
    float eyeHeight_ = 1.66f;
    float initialYaw_ = 0.f;
    float fromYaw_ = 0.f;
    float toYaw_ = 0.f;
    float side_ = 1.f;

    std::optional<ClearRoom> clearRoom_{};
    double returnElapsed_ = 0.0;
    double returnDuration_ = 1.0;
    Vec3 returnStartHead_{};
    float returnStartYaw_ = 0.f;
    TetherState tether_{};

    float maxObservedY_ = 0.f;
    float minWallClearance_ = std::numeric_limits<float>::infinity();
    std::array<int, 5> moveCounts_{};
};

} // namespace vesper::proto::pendulum_rail
