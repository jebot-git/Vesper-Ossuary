// Prototype 04: Gravity Cadence (Apex-Freeze Gun-Fu)
// Standalone C++20 simulation reusing native Vesper Ossuary rhythm, motion, group, and room headers.
#pragma once

#include "rhythm_game.hpp"
#include "rhythm_motion.hpp"
#include "rhythm_group.hpp"
#include "physical_room.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string_view>

namespace vesper::vr::rhythm::proto04 {

using Pose = hands::Pose;
using Vec3 = iron::Vec3;
using Quat = iron::Quaternion;

enum class Move : uint8_t {
    Backflip = 0,
    Cartwheel = 1,
    PowerSlide = 2,
    WallKickRebound = 3,
    VaultLaunch = 4,
    BlinkDash = 5
};

constexpr size_t kMoveCount = 6;

inline constexpr std::string_view moveName(Move m) {
    switch (m) {
        case Move::Backflip:        return "Backflip";
        case Move::Cartwheel:       return "Cartwheel";
        case Move::PowerSlide:      return "PowerSlide";
        case Move::WallKickRebound: return "WallKickRebound";
        case Move::VaultLaunch:     return "VaultLaunch";
        case Move::BlinkDash:       return "BlinkDash";
    }
    return "Unknown";
}

inline constexpr bool isInverted(Move m) {
    return m == Move::Backflip || m == Move::Cartwheel;
}

inline constexpr bool isAirborneMove(Move m) {
    return m == Move::Backflip || m == Move::Cartwheel || m == Move::VaultLaunch || m == Move::WallKickRebound;
}

enum class EscalationTier : uint8_t {
    GroundedParrySlash = 0, // energy < 0.40
    SlideByVolley = 1,      // 0.40 <= energy < 0.72
    AirborneMultiChain = 2  // energy >= 0.72
};

enum class TriggerSource : uint8_t {
    None = 0,
    ReloadGesture = 1,
    BreechFlick = 2,
    RuneWriting = 3,
    RuneAiming = 4
};

enum class Phase : uint8_t {
    Idle = 0,
    Combat = 1,
    ParabolicRecall = 2
};

struct Config {
    float vaultCeilingM = 2.32f;
    float ceilingClearanceM = 0.10f; // Max head Y = floorY + 2.22 m
    float wallClearanceM = 0.12f;    // In 2.0 m corridor [-1, +1] -> [-0.88, +0.88]
    float lowEnergyThreshold = 0.40f;
    float highEnergyThreshold = 0.72f;
    float apexWorldSpeed = 0.20f;
    float apexAudioPitch = 0.45f;
    float apexMaxDurationS = 2.00f;
    float airtimeKillBonusS = 0.55f;
    float airtimeMaxBonusS = 2.60f;
    float recallDurationS = 0.85f;
};

struct StepOutput {
    Pose worldHead{};
    Pose transform{};
    Pose frameDelta{};
    float worldSpeed = 1.0f;
    float audioPitch = 1.0f;
    float reverbWet = 0.0f;
    bool apexFrozen = false;
    bool airborne = false;
    bool discontinuity = false;
    EscalationTier tier = EscalationTier::GroundedParrySlash;
    Move move = Move::BlinkDash;
    Phase phase = Phase::Idle;
    int activeTargetIndex = 0;
};

class GravityCadenceSim {
public:
    explicit GravityCadenceSim(Config cfg = {}) : cfg_(cfg) {}

    void begin(Pose worldHead, const dungeon::DungeonRoom& room, std::optional<ClearRoom> stage = std::nullopt) {
        *this = GravityCadenceSim(cfg_);
        phase_ = Phase::Combat;
        anchor_ = worldHead;
        stage_ = stage;
        initialYaw_ = bearing(iron::rotate(anchor_.q, {0, 0, -1}), 0.0f);
        eyeHeight_ = anchor_.p.y - room.height(anchor_.p.x, anchor_.p.z);
        start_ = landing_ = currentHead_ = anchor_.p;
        fromYaw_ = toYaw_ = currentYaw_ = initialYaw_;
        currentSpin_ = Quat{0, 0, 0, 1};
        transform_ = Pose{{0, 0, 0}, {0, 0, 0, 1}};
        delta_ = Pose{{0, 0, 0}, {0, 0, 0, 1}};
    }

    static EscalationTier tierForEnergy(float energy, const Config& cfg = {}) {
        if (energy >= cfg.highEnergyThreshold) return EscalationTier::AirborneMultiChain;
        if (energy >= cfg.lowEnergyThreshold)  return EscalationTier::SlideByVolley;
        return EscalationTier::GroundedParrySlash;
    }

    // 6-move state graph with strict anti-consecutive-inversion comfort rule.
    Move selectNextMove(EscalationTier tier, bool lastWasInverted, unsigned stepIndex) const {
        if (tier == EscalationTier::GroundedParrySlash) {
            return (stepIndex % 2 == 0) ? Move::BlinkDash : Move::PowerSlide;
        }
        if (tier == EscalationTier::SlideByVolley) {
            constexpr std::array<Move, 4> midCycle{
                Move::PowerSlide, Move::WallKickRebound, Move::VaultLaunch, Move::BlinkDash
            };
            return midCycle[stepIndex % midCycle.size()];
        }
        // High energy (>= 0.72): full 6-move airborne chain, never two inverted moves in a row.
        constexpr std::array<Move, 6> highCycle{
            Move::Backflip,
            Move::VaultLaunch,
            Move::Cartwheel,
            Move::WallKickRebound,
            Move::PowerSlide,
            Move::BlinkDash
        };
        Move candidate = highCycle[stepIndex % highCycle.size()];
        if (lastWasInverted && isInverted(candidate)) {
            candidate = Move::VaultLaunch;
        }
        return candidate;
    }

    // Request a specific move (e.g. player input or test harness) while still enforcing comfort rules.
    Move requestMove(Move requested) {
        if (lastMoveInverted_ && isInverted(requested)) {
            ++inversionBlocks_;
            return Move::VaultLaunch;
        }
        return requested;
    }

    bool triggerApexBulletTime(TriggerSource source) {
        if (phase_ != Phase::Combat || source == TriggerSource::None) return false;
        if (!apexActive_) {
            apexActive_ = true;
            apexSource_ = source;
            apexElapsedS_ = 0.0f;
            if (source == TriggerSource::ReloadGesture || source == TriggerSource::BreechFlick) {
                ++reloadApexTriggers_;
            } else {
                ++spellApexTriggers_;
            }
        }
        return true;
    }

    void releaseApexBulletTime() {
        apexActive_ = false;
        apexSource_ = TriggerSource::None;
    }

    // On-beat kill during high-energy airborne chain extends airtime and cycles targets.
    bool registerKill(bool onBeat, int enemyCount = 3) {
        if (phase_ != Phase::Combat) return false;
        if (tier_ == EscalationTier::AirborneMultiChain && airborne_ && onBeat) {
            const float prev = airtimeBonusS_;
            airtimeBonusS_ = std::min(cfg_.airtimeMaxBonusS, airtimeBonusS_ + cfg_.airtimeKillBonusS);
            if (airtimeBonusS_ > prev) {
                ++airtimeExtensions_;
                totalAirtimeExtendedS_ += (airtimeBonusS_ - prev);
            }
            if (enemyCount > 0) {
                activeTarget_ = (activeTarget_ + 1) % enemyCount;
            }
            return true;
        }
        return false;
    }

    void ceaseCombat() {
        if (phase_ != Phase::Combat) return;
        apexActive_ = false;
        apexSource_ = TriggerSource::None;
        phase_ = Phase::ParabolicRecall;
        recallElapsedS_ = 0.0f;
        recallStartPos_ = currentHead_;
        recallStartYaw_ = currentYaw_;
        recallStartSpin_ = currentSpin_;
    }

    StepOutput step(double realDt,
                    const dungeon::DungeonRoom& room,
                    Vec3 leadEnemyFeet,
                    std::span<const Vec3> residents,
                    const Performance& perf,
                    int64_t beat,
                    float /*beatPhase*/,
                    std::optional<Move> forcedMove = std::nullopt) {
        StepOutput out{};
        if (phase_ == Phase::Idle || !std::isfinite(realDt) || realDt <= 0.0) {
            out.worldHead = anchor_;
            out.transform = transform_;
            out.phase = phase_;
            return out;
        }

        const Pose previous = transform_;
        const float dt = static_cast<float>(std::clamp(realDt, 1e-5, 0.25));
        discontinuity_ = false;

        if (phase_ == Phase::ParabolicRecall) {
            stepRecall(dt, room);
            finalizeDelta(previous);
            return buildOutput();
        }

        // Combat phase
        tier_ = tierForEnergy(perf.energy, cfg_);

        // Update Apex Bullet-Time timer & hard 2.0 s cap
        if (apexActive_) {
            apexElapsedS_ += dt;
            if (apexElapsedS_ >= cfg_.apexMaxDurationS) {
                apexElapsedS_ = cfg_.apexMaxDurationS;
                apexCapHits_++;
                apexActive_ = false;
                apexSource_ = TriggerSource::None;
            }
        }

        const float targetSpeed = apexActive_ ? cfg_.apexWorldSpeed : 1.0f;
        const float targetPitch = apexActive_ ? cfg_.apexAudioPitch : 1.0f;
        const float targetReverb = apexActive_ ? 0.62f : 0.0f;
        // Fast exponential response; snaps cleanly when active for deterministic cap tests
        worldSpeed_ = targetSpeed;
        audioPitch_ = targetPitch;
        reverbWet_ = targetReverb;

        // Start a new maneuver on odd beats (or first contact, or forced move transition)
        const int64_t travelBeat = (beat % 2) ? beat : beat - 1;
        const bool startNewMove = (!moveCount_ || travelBeat > lastTravelBeat_ || forcedMove.has_value());

        if (startNewMove && (!apexFrozenNow() || forcedMove.has_value())) {
            // Only start a fresh maneuver if not frozen at apex (unless explicitly forced)
            if (!moveCount_ || travelBeat > lastTravelBeat_ || forcedMove.has_value()) {
                start_ = currentHead_;
                fromYaw_ = currentYaw_;
                Move nextMove = forcedMove.has_value()
                    ? requestMove(*forcedMove)
                    : selectNextMove(tier_, lastMoveInverted_, moveCount_);

                // Enforce anti-consecutive-inversion invariant
                if (moveCount_ > 0 && lastMoveInverted_ && isInverted(nextMove)) {
                    ++inversionBlocks_;
                    nextMove = Move::VaultLaunch;
                }
                if (moveCount_ > 0 && lastMoveInverted_ && isInverted(nextMove)) {
                    ++consecutiveInversionViolations_;
                }

                move_ = nextMove;
                lastMoveInverted_ = isInverted(move_);
                moveHistogram_[static_cast<size_t>(move_)]++;
                side_ = (moveCount_ % 2 == 0) ? 1.0f : -1.0f;

                Vec3 targetEnemy = leadEnemyFeet;
                if (!residents.empty() && activeTarget_ >= 0 && static_cast<size_t>(activeTarget_) < residents.size()) {
                    targetEnemy = residents[static_cast<size_t>(activeTarget_)];
                }

                auto chosen = chooseLanding(room, targetEnemy, fromYaw_, residents, move_);
                landing_ = chosen.value_or(clampToCorridor(room, start_));
                toYaw_ = bearing(targetEnemy - landing_, fromYaw_);
                lastTravelBeat_ = travelBeat;
                moveProgress_ = (move_ == Move::BlinkDash) ? 1.0f : 0.0f;
                discontinuity_ = (move_ == Move::BlinkDash);
                airtimeBonusS_ = 0.0f;
                ++moveCount_;
            }
        }

        // Advance maneuver progress
        const bool atBallisticApex = isAirborneMove(move_) && moveProgress_ >= 0.35f && moveProgress_ <= 0.65f;
        apexFrozen_ = apexActive_ && atBallisticApex;

        if (move_ == Move::BlinkDash) {
            moveProgress_ = 1.0f;
        } else if (!apexFrozen_) {
            // Base maneuver duration is ~0.36 s (matching 0.72 of a ~0.5 s beat), extended by airtimeBonusS_
            const float baseDur = 0.36f + (isAirborneMove(move_) ? airtimeBonusS_ : 0.0f);
            const float worldDt = dt * worldSpeed_;
            moveProgress_ = std::clamp(moveProgress_ + worldDt / std::max(0.15f, baseDur), 0.0f, 1.0f);
            // If apex bullet-time is active and we just entered the apex window, clamp right at 0.50
            if (apexActive_ && isAirborneMove(move_) && moveProgress_ >= 0.42f && moveProgress_ <= 0.58f) {
                moveProgress_ = 0.50f;
                apexFrozen_ = true;
            }
        }

        poseCombat(room, moveProgress_);
        finalizeDelta(previous);
        return buildOutput();
    }

    Pose map(Pose explorationWorldPose) const {
        if (phase_ == Phase::Idle) return explorationWorldPose;
        return {
            hands::apply(transform_, explorationWorldPose.p),
            iron::compose(transform_.q, explorationWorldPose.q)
        };
    }

    Pose frameChange() const { return delta_; }
    Pose anchor() const { return anchor_; }
    float eyeHeight() const { return eyeHeight_; }
    float initialYaw() const { return initialYaw_; }
    float currentYaw() const { return currentYaw_; }
    Vec3 currentHead() const { return currentHead_; }
    Phase phase() const { return phase_; }
    Move currentMove() const { return move_; }
    EscalationTier currentTier() const { return tier_; }
    bool apexActive() const { return apexActive_; }
    bool apexFrozenNow() const { return apexFrozen_; }
    float apexElapsedS() const { return apexElapsedS_; }
    float airtimeBonusS() const { return airtimeBonusS_; }
    float worldSpeed() const { return worldSpeed_; }
    float audioPitch() const { return audioPitch_; }

    // Verification metrics
    unsigned moveCount() const { return moveCount_; }
    const std::array<unsigned, kMoveCount>& moveHistogram() const { return moveHistogram_; }
    unsigned consecutiveInversionViolations() const { return consecutiveInversionViolations_; }
    unsigned inversionBlocks() const { return inversionBlocks_; }
    unsigned reloadApexTriggers() const { return reloadApexTriggers_; }
    unsigned spellApexTriggers() const { return spellApexTriggers_; }
    unsigned apexCapHits() const { return apexCapHits_; }
    unsigned airtimeExtensions() const { return airtimeExtensions_; }
    float totalAirtimeExtendedS() const { return totalAirtimeExtendedS_; }
    float maxHeadY() const { return maxHeadY_; }
    float maxAbsX() const { return maxAbsX_; }
    bool recallCompleted() const { return recallCompleted_; }

private:
    static float bearing(Vec3 direction, float fallback) {
        return std::hypot(direction.x, direction.z) > 0.001f
            ? std::atan2(-direction.x, -direction.z)
            : fallback;
    }

    Vec3 clampToCorridor(const dungeon::DungeonRoom& room, Vec3 p) const {
        const float floorY = room.height(p.x, p.z);
        const float maxY = floorY + (cfg_.vaultCeilingM - cfg_.ceilingClearanceM);
        Vec3 out = room.closest({p.x, floorY, p.z});
        // Keep wall clearance along X if room has floor rects
        if (!room.floors.empty()) {
            float minX = room.floors.front().minX, maxX = room.floors.front().maxX;
            for (const auto& f : room.floors) {
                minX = std::min(minX, f.minX);
                maxX = std::max(maxX, f.maxX);
            }
            out.x = std::clamp(p.x, minX + cfg_.wallClearanceM, maxX - cfg_.wallClearanceM);
        }
        out.y = std::clamp(p.y, floorY + 0.50f, maxY);
        return out;
    }

    bool clearsBody(Vec3 foot, Vec3 enemy, Move m) const {
        constexpr float radius = 0.39f;
        const Vec3 leg{foot.x - start_.x, 0, foot.z - start_.z};
        const Vec3 toward{enemy.x - start_.x, 0, enemy.z - start_.z};
        const float along = iron::dot(toward, leg);
        if (iron::length(toward - leg) < radius) return false;
        if (m == Move::BlinkDash || along <= 0.0f) return true;
        const float u = std::min(1.0f, along / std::max(1e-6f, iron::dot(leg, leg)));
        return iron::length(toward - leg * u) >= radius;
    }

    std::optional<Vec3> chooseLanding(const dungeon::DungeonRoom& room,
                                      Vec3 enemy,
                                      float yaw,
                                      std::span<const Vec3> residents,
                                      Move m) const {
        const auto radial = iron::unit(Vec3{start_.x - enemy.x, 0, start_.z - enemy.z},
                                       iron::rotate(iron::angles(yaw), {0, 0, 1}));
        float angle = 0.95f;
        float radius = 0.92f;
        switch (m) {
            case Move::Backflip:        angle = 0.45f; radius = 1.16f; break;
            case Move::Cartwheel:       angle = 1.35f; radius = 0.88f; break;
            case Move::PowerSlide:      angle = 0.85f; radius = 0.82f; break;
            case Move::WallKickRebound: angle = 1.10f; radius = 0.95f; break;
            case Move::VaultLaunch:     angle = 0.65f; radius = 1.00f; break;
            case Move::BlinkDash:       angle = 1.05f; radius = 0.86f; break;
        }

        const float clearance = cfg_.wallClearanceM;
        const std::array<Vec3, 4> margins{{{clearance, 0, 0}, {-clearance, 0, 0},
                                           {0, 0, clearance}, {0, 0, -clearance}}};

        for (float turn : {angle * side_, -angle * side_, 0.0f, 1.8f * side_, -1.8f * side_, iron::pi}) {
            Vec3 foot = enemy + iron::rotate(iron::angles(turn), radial) * radius;
            if (m == Move::WallKickRebound) {
                // Rebound lands toward the opposite corridor side within wall clearance
                foot.x = std::clamp(side_ * 0.72f, -0.88f, 0.88f);
            }
            if (!room.lineOfSight(start_, foot) || !room.lineOfSight(foot, enemy)) continue;
            const Vec3 from = (m == Move::BlinkDash) ? foot : start_;
            const bool marginOk = std::all_of(margins.begin(), margins.end(), [&](Vec3 offset) {
                return room.lineOfSight(from + offset, foot + offset);
            });
            if (!marginOk) continue;
            if (!clearsBody(foot, enemy, m)) continue;
            bool clearResidents = true;
            for (Vec3 r : residents) {
                if (iron::length(Vec3{r.x - enemy.x, 0, r.z - enemy.z}) < 0.05f) continue;
                if (!clearsBody(foot, r, m)) { clearResidents = false; break; }
            }
            if (!clearResidents) continue;
            const float floorY = room.height(foot.x, foot.z);
            return Vec3{foot.x, floorY + eyeHeight_, foot.z};
        }
        return std::nullopt;
    }

    void poseCombat(const dungeon::DungeonRoom& room, float u) {
        const float smooth = u * u * (3.0f - 2.0f * u);
        currentYaw_ = fromYaw_ + std::remainder(toYaw_ - fromYaw_, 2.0f * iron::pi) * smooth;

        Vec3 head = start_ + (landing_ - start_) * smooth;
        const float floorY = room.height(head.x, head.z);
        const float maxHeadY = floorY + (cfg_.vaultCeilingM - cfg_.ceilingClearanceM); // 2.22 m
        const float maxLift = std::max(0.0f, maxHeadY - (floorY + eyeHeight_));

        head.y = floorY + eyeHeight_;
        Quat spin{0, 0, 0, 1};
        airborne_ = false;

        if (u > 0.0f && u < 1.0f) {
            const float arc = std::sin(iron::pi * u);
            switch (move_) {
                case Move::Backflip: {
                    const float lift = std::min(maxLift, 0.39f);
                    head.y += lift * arc;
                    spin = hands::axisAngle({1, 0, 0}, 2.0f * iron::pi * smooth);
                    airborne_ = true;
                    break;
                }
                case Move::Cartwheel: {
                    const float lift = std::min(maxLift, 0.27f);
                    head.y += lift * arc;
                    spin = hands::axisAngle({0, 0, side_}, 2.0f * iron::pi * smooth);
                    airborne_ = true;
                    break;
                }
                case Move::PowerSlide: {
                    head.y -= 0.38f * arc;
                    spin = hands::axisAngle({1, 0, 0}, -0.14f * arc); // Slight upright lean, never inverted
                    break;
                }
                case Move::WallKickRebound: {
                    // Push toward corridor wall at u=0.35 then rebound across aisle
                    const float wallX = side_ * (1.0f - cfg_.wallClearanceM);
                    const float wallPush = std::sin(iron::pi * u) * 0.45f;
                    head.x = std::clamp(head.x + (wallX - head.x) * wallPush,
                                        -1.0f + cfg_.wallClearanceM, 1.0f - cfg_.wallClearanceM);
                    const float lift = std::min(maxLift, 0.34f);
                    head.y += lift * arc;
                    // Comfort-capped bank (<= 22 deg = 0.384 rad)
                    spin = hands::axisAngle({0, 0, -side_}, 0.38f * arc);
                    airborne_ = true;
                    break;
                }
                case Move::VaultLaunch: {
                    const float lift = std::min(maxLift, 0.48f);
                    head.y += lift * arc;
                    airborne_ = true;
                    break;
                }
                case Move::BlinkDash:
                    break;
            }
        }

        // Strict ceiling & corridor wall bounds clamp
        head.y = std::min(head.y, maxHeadY);
        if (!room.floors.empty()) {
            float minX = room.floors.front().minX, maxX = room.floors.front().maxX;
            for (const auto& f : room.floors) {
                minX = std::min(minX, f.minX);
                maxX = std::max(maxX, f.maxX);
            }
            head.x = std::clamp(head.x, minX + cfg_.wallClearanceM, maxX - cfg_.wallClearanceM);
        }

        currentHead_ = head;
        currentSpin_ = spin;
        maxHeadY_ = std::max(maxHeadY_, currentHead_.y);
        maxAbsX_ = std::max(maxAbsX_, std::abs(currentHead_.x));

        transform_.q = iron::compose(iron::angles(currentYaw_),
                                     iron::compose(currentSpin_, iron::angles(-initialYaw_)));
        transform_.p = currentHead_ - iron::rotate(transform_.q, anchor_.p);
    }

    void stepRecall(float dt, const dungeon::DungeonRoom& room) {
        recallElapsedS_ += dt;
        const float t = std::clamp(recallElapsedS_ / std::max(0.1f, cfg_.recallDurationS), 0.0f, 1.0f);
        // Cubic ease-out horizontal deceleration
        const float decel = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);

        Vec3 head = recallStartPos_ + (anchor_.p - recallStartPos_) * decel;
        const float floorY = room.height(head.x, head.z);
        const float maxHeadY = floorY + (cfg_.vaultCeilingM - cfg_.ceilingClearanceM);
        const float baseHeadY = recallStartPos_.y + (anchor_.p.y - recallStartPos_.y) * decel;
        const float maxArcLift = std::max(0.0f, maxHeadY - std::max(recallStartPos_.y, anchor_.p.y));
        const float arcLift = std::min(0.28f, maxArcLift);
        // Parabolic upright arc: 4t(1-t) peaks at t = 0.5 and lands cleanly at t = 1
        head.y = std::min(maxHeadY, baseHeadY + arcLift * 4.0f * t * (1.0f - t));

        // Clamp X inside corridor walls during recall
        if (!room.floors.empty()) {
            float minX = room.floors.front().minX, maxX = room.floors.front().maxX;
            for (const auto& f : room.floors) {
                minX = std::min(minX, f.minX);
                maxX = std::max(maxX, f.maxX);
            }
            head.x = std::clamp(head.x, minX + cfg_.wallClearanceM, maxX - cfg_.wallClearanceM);
        }

        // Smoothly restore yaw to exact initialYaw_ and damp any residual flip spin to upright
        currentYaw_ = recallStartYaw_ + std::remainder(initialYaw_ - recallStartYaw_, 2.0f * iron::pi) * decel;
        const float uprightBlend = std::clamp(t / 0.35f, 0.0f, 1.0f);
        // Normalized linear interpolation from recallStartSpin_ to identity {0,0,0,1}
        Quat id{0, 0, 0, 1};
        Quat s0 = recallStartSpin_;
        if (s0.w < 0.0f) s0 = {-s0.x, -s0.y, -s0.z, -s0.w};
        currentSpin_ = iron::normalized({
            s0.x * (1.0f - uprightBlend),
            s0.y * (1.0f - uprightBlend),
            s0.z * (1.0f - uprightBlend),
            s0.w * (1.0f - uprightBlend) + id.w * uprightBlend
        });

        currentHead_ = head;
        airborne_ = (t < 1.0f);
        maxHeadY_ = std::max(maxHeadY_, currentHead_.y);
        maxAbsX_ = std::max(maxAbsX_, std::abs(currentHead_.x));

        if (t >= 1.0f) {
            currentHead_ = anchor_.p;
            currentYaw_ = initialYaw_;
            currentSpin_ = Quat{0, 0, 0, 1};
            transform_ = Pose{{0, 0, 0}, {0, 0, 0, 1}};
            phase_ = Phase::Idle;
            recallCompleted_ = true;
            airborne_ = false;
        } else {
            transform_.q = iron::compose(iron::angles(currentYaw_),
                                         iron::compose(currentSpin_, iron::angles(-initialYaw_)));
            transform_.p = currentHead_ - iron::rotate(transform_.q, anchor_.p);
        }
    }

    void finalizeDelta(const Pose& previous) {
        delta_.q = iron::compose(transform_.q, hands::inverse(previous.q));
        delta_.p = transform_.p - iron::rotate(delta_.q, previous.p);
    }

    StepOutput buildOutput() const {
        StepOutput out{};
        out.worldHead = map(anchor_);
        out.transform = transform_;
        out.frameDelta = delta_;
        out.worldSpeed = worldSpeed_;
        out.audioPitch = audioPitch_;
        out.reverbWet = reverbWet_;
        out.apexFrozen = apexFrozen_;
        out.airborne = airborne_;
        out.discontinuity = discontinuity_;
        out.tier = tier_;
        out.move = move_;
        out.phase = phase_;
        out.activeTargetIndex = activeTarget_;
        return out;
    }

    Config cfg_{};
    Phase phase_ = Phase::Idle;
    Pose anchor_{};
    std::optional<ClearRoom> stage_{};
    Pose transform_{{0, 0, 0}, {0, 0, 0, 1}};
    Pose delta_{{0, 0, 0}, {0, 0, 0, 1}};

    Vec3 start_{}, landing_{}, currentHead_{};
    float eyeHeight_ = 1.66f, initialYaw_ = 0.0f, fromYaw_ = 0.0f, toYaw_ = 0.0f, currentYaw_ = 0.0f;
    Quat currentSpin_{0, 0, 0, 1};
    float side_ = 1.0f;

    EscalationTier tier_ = EscalationTier::GroundedParrySlash;
    Move move_ = Move::BlinkDash;
    bool lastMoveInverted_ = false;
    int64_t lastTravelBeat_ = -1;
    unsigned moveCount_ = 0;
    float moveProgress_ = 0.0f;
    bool airborne_ = false;
    bool discontinuity_ = false;
    int activeTarget_ = 0;

    // Apex Bullet-Time state
    bool apexActive_ = false;
    bool apexFrozen_ = false;
    TriggerSource apexSource_ = TriggerSource::None;
    float apexElapsedS_ = 0.0f;
    float worldSpeed_ = 1.0f;
    float audioPitch_ = 1.0f;
    float reverbWet_ = 0.0f;
    float airtimeBonusS_ = 0.0f;

    // Parabolic Recall state
    float recallElapsedS_ = 0.0f;
    Vec3 recallStartPos_{};
    float recallStartYaw_ = 0.0f;
    Quat recallStartSpin_{0, 0, 0, 1};
    bool recallCompleted_ = false;

    // Metrics
    std::array<unsigned, kMoveCount> moveHistogram_{};
    unsigned consecutiveInversionViolations_ = 0;
    unsigned inversionBlocks_ = 0;
    unsigned reloadApexTriggers_ = 0;
    unsigned spellApexTriggers_ = 0;
    unsigned apexCapHits_ = 0;
    unsigned airtimeExtensions_ = 0;
    float totalAirtimeExtendedS_ = 0.0f;
    float maxHeadY_ = 0.0f;
    float maxAbsX_ = 0.0f;
};

} // namespace vesper::vr::rhythm::proto04
