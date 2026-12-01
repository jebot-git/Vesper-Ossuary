#pragma once
// Prototype 02: Stanza Stance-Wheel (4-Quadrant Call-and-Response)
// Reuses native Vesper Ossuary rhythm, motion, group, and physical room types.

#include "rhythm_game.hpp"
#include "rhythm_motion.hpp"
#include "rhythm_group.hpp"
#include "physical_room.hpp"
#include "ranged_workings.hpp"

#include <algorithm>
#include <array>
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

namespace vesper::proto::stanza {

using iron::Vec3;
using iron::Quaternion;
using hands::Pose;
namespace r = vesper::vr::rhythm;

enum class Quadrant : int { North = 0, East = 1, South = 2, West = 3 };
enum class Stance : int { BladeDuel = 0, GunFu = 1, ArcaneWeave = 2, HeavyCleave = 3 };
enum class AcroMove : int { Blink = 0, Vault = 1, Somersault = 2 };
enum class HitGrade : int { Miss = 0, Good = 1, Perfect = 2 };
enum class StasisSource : int { None = 0, Reload = 1, Spellcast = 2 };
enum class StasisPhase : int { Idle = 0, Entering = 1, Holding = 2, Surging = 3, Recovering = 4 };
enum class ReturnPhase : int { None = 0, HeroicHold = 1, BlinkedHome = 2 };

inline const char* quadrantName(Quadrant q) {
    switch (q) {
        case Quadrant::North: return "North";
        case Quadrant::East:  return "East";
        case Quadrant::South: return "South";
        case Quadrant::West:  return "West";
    }
    return "North";
}

inline const char* stanceName(Stance s) {
    switch (s) {
        case Stance::BladeDuel:   return "Blade Duel";
        case Stance::GunFu:       return "Gun-Fu";
        case Stance::ArcaneWeave: return "Arcane Weave";
        case Stance::HeavyCleave: return "Heavy Cleave";
    }
    return "Blade Duel";
}

inline r::Kit stanceKit(Stance s) {
    switch (s) {
        case Stance::BladeDuel:   return r::Kit::Blade;
        case Stance::GunFu:       return r::Kit::Gun;
        case Stance::ArcaneWeave: return r::Kit::Mixed;
        case Stance::HeavyCleave: return r::Kit::HeavyBlade;
    }
    return r::Kit::Blade;
}

inline float quadrantAngle(Quadrant q) {
    // North = 0 (-Z), East = +pi/2 (+X), South = pi (+Z), West = -pi/2 (-X)
    switch (q) {
        case Quadrant::North: return 0.f;
        case Quadrant::East:  return iron::pi * 0.5f;
        case Quadrant::South: return iron::pi;
        case Quadrant::West:  return -iron::pi * 0.5f;
    }
    return 0.f;
}

// Direct loader for audio/rhythm/beatmaps/<uuid>.json so tests can drive the
// simulation from a specific real beatmap file as well as playlist.json.
struct BeatmapEntry {
    int64_t beat = 0;
    double timeS = 0.0;
    r::Performance perf{};
    std::string bladeAction = "rest";
    std::string gunAction = "rest";
    std::string mixedAction = "rest";
    std::string polearmAction = "rest";
};

struct BeatmapFile {
    std::string audio;
    std::vector<BeatmapEntry> notes;

    static BeatmapFile load(const std::filesystem::path& path) {
        std::ifstream in(path);
        if (!in) throw std::runtime_error("Cannot open beatmap: " + path.string());
        const auto j = nlohmann::json::parse(in);
        BeatmapFile out;
        out.audio = j.value("audio", std::string{});
        for (const auto& row : j.at("notes")) {
            BeatmapEntry e;
            e.beat = row.at("beat").get<int64_t>();
            e.timeS = row.at("time_s").get<double>();
            e.perf.energy = row.value("energy", 0.5f);
            e.perf.accent = row.value("accent", 0.5f);
            e.perf.phrase = row.value("phrase", 0);
            e.perf.phraseStart = row.value("phrase_start", false);
            if (row.contains("blade") && row.at("blade").is_object())
                e.bladeAction = row.at("blade").value("action", std::string{"rest"});
            if (row.contains("gun") && row.at("gun").is_object())
                e.gunAction = row.at("gun").value("action", std::string{"rest"});
            if (row.contains("mixed") && row.at("mixed").is_object())
                e.mixedAction = row.at("mixed").value("action", std::string{"rest"});
            if (row.contains("polearm") && row.at("polearm").is_object())
                e.polearmAction = row.at("polearm").value("action", std::string{"rest"});
            e.perf.rest = row.value("rest", false);
            out.notes.push_back(std::move(e));
        }
        return out;
    }

    r::Performance performanceAt(int64_t beat) const {
        if (beat < 0 || static_cast<size_t>(beat) >= notes.size()) return {};
        return notes[static_cast<size_t>(beat)].perf;
    }

    double periodAt(int64_t beat) const {
        if (notes.size() < 2) return 0.45;
        const size_t i = static_cast<size_t>(std::clamp<int64_t>(beat, 1, static_cast<int64_t>(notes.size()) - 1));
        return std::max(0.15, notes[i].timeS - notes[i - 1].timeS);
    }
};

// -----------------------------------------------------------------------------
// 1. 4-Quadrant Stance-Wheel Beatmap Engine
// -----------------------------------------------------------------------------
struct QuadrantCall {
    int64_t beat = 0;
    int stanzaIndex = 0;
    int beatInStanza = 0;
    Stance stance = Stance::BladeDuel;
    Quadrant quadrant = Quadrant::North;
    r::Note note{r::Action::Rest, r::Zone::Torso, 0, 0};
    bool isFlankerSteal = false;
    bool isOverheadRear = false;
    bool isTravelBeat = false;
};

class StanceWheel {
    uint32_t seed_ = 137;
    int currentStanza_ = -1;
    Stance lockedStance_ = Stance::BladeDuel;
    int consecutiveSame_ = 0;

public:
    explicit StanceWheel(uint32_t seed = 137) : seed_(seed) {}

    Stance chooseStance(int stanzaIndex, const r::Performance& anchorPerf) {
        Stance candidate = Stance::BladeDuel;
        if (anchorPerf.energy >= 0.72f && anchorPerf.accent >= 0.58f) {
            candidate = Stance::HeavyCleave;
        } else if (anchorPerf.energy >= 0.58f) {
            candidate = Stance::GunFu;
        } else if (anchorPerf.accent >= 0.45f || (stanzaIndex % 4) == 2) {
            candidate = Stance::ArcaneWeave;
        } else {
            candidate = Stance::BladeDuel;
        }
        // Avoid locking into the exact same stance for more than 2 stanzas in a row
        // so players cycle through the full 4-stance wheel across a track.
        if (currentStanza_ >= 0 && candidate == lockedStance_) {
            ++consecutiveSame_;
            if (consecutiveSame_ >= 2) {
                candidate = static_cast<Stance>((static_cast<int>(candidate) + 1) % 4);
                consecutiveSame_ = 0;
            }
        } else {
            consecutiveSame_ = 0;
        }
        currentStanza_ = stanzaIndex;
        lockedStance_ = candidate;
        return lockedStance_;
    }

    QuadrantCall evaluate(int64_t beat, const r::Conductor& conductor,
                          const BeatmapFile* beatmap = nullptr) {
        QuadrantCall call{};
        call.beat = beat;
        call.stanzaIndex = static_cast<int>(beat / 8);
        call.beatInStanza = static_cast<int>(beat % 8);
        call.isTravelBeat = (beat % 2) != 0;

        const int64_t stanzaStart = beat - (beat % 8);
        const r::Performance anchorPerf = beatmap
            ? beatmap->performanceAt(stanzaStart)
            : conductor.performanceAt(stanzaStart);
        const r::Performance beatPerf = beatmap
            ? beatmap->performanceAt(beat)
            : conductor.performanceAt(beat);

        if (call.stanzaIndex != currentStanza_ || beatPerf.phraseStart) {
            chooseStance(call.stanzaIndex, anchorPerf);
        }
        call.stance = lockedStance_;

        if (call.isTravelBeat) {
            call.quadrant = Quadrant::North;
            call.note = {r::Action::Rest, r::Zone::Torso, 0, beat};
            return call;
        }

        const r::Kit kit = stanceKit(call.stance);
        call.note = conductor.challenge(seed_, beat, kit);
        // Ensure active stanzas still produce a call even on sparse rest markers
        if (call.note.action == r::Action::Rest && beatPerf.energy >= 0.30f) {
            call.note = r::note(seed_, beat, kit, beatPerf.energy >= 0.65f ? 2u : 1u);
        }

        // Route quadrant: Lead N by default, Flanker E/W via native flankLane()
        // (with stanza call-and-response fallback on beats 2/4 when energy is active),
        // and Rear/Overhead S on high-energy / HeavyCleave stanza crest (beat 6).
        const int lane = r::flankLane(beatPerf, call.note);
        if (call.beatInStanza == 6 &&
            (beatPerf.energy >= 0.62f || beatPerf.accent >= 0.58f || call.stance == Stance::HeavyCleave)) {
            call.quadrant = Quadrant::South;
            call.isOverheadRear = true;
        } else if (lane == 0) {
            call.quadrant = Quadrant::East;
            call.isFlankerSteal = true;
        } else if (lane == 1) {
            call.quadrant = Quadrant::West;
            call.isFlankerSteal = true;
        } else if ((call.beatInStanza == 2 || call.beatInStanza == 4) &&
                   (beatPerf.energy + 0.55f * beatPerf.accent >= 0.62f)) {
            call.quadrant = ((call.stanzaIndex + call.beatInStanza / 2) % 2 == 0)
                ? Quadrant::East : Quadrant::West;
            call.isFlankerSteal = true;
        } else {
            call.quadrant = Quadrant::North;
        }
        return call;
    }

    static HitGrade scoreTiming(double absErrorSec, double beatPeriodSec, double transportRate) {
        const double rate = std::max(0.15, transportRate);
        const double window = std::min(0.125, 0.24 * beatPeriodSec / rate);
        if (absErrorSec <= 0.045) return HitGrade::Perfect;
        if (absErrorSec <= window) return HitGrade::Good;
        return HitGrade::Miss;
    }

    Stance currentStance() const { return lockedStance_; }
    int currentStanza() const { return currentStanza_; }
};

// -----------------------------------------------------------------------------
// 2. Breath-Hold Stasis (0.15x Bullet Time + Heartbeat Sub-Pulse + 1.25x Surge)
// -----------------------------------------------------------------------------
class BreathHoldStasis {
public:
    static constexpr float kStasisRate = 0.15f;
    static constexpr float kSurgeRate = 1.25f;
    static constexpr float kEaseInSec = 0.065f;
    static constexpr float kRecoverSec = 0.120f;
    static constexpr float kHeartbeatPeriod = 0.48f;   // 125 BPM physiological lub-dub
    static constexpr float kSubPulseWindow = 0.11f;    // +/- 110 ms around heartbeat
    static constexpr float kMaxHoldSec = 2.80f;

private:
    StasisPhase phase_ = StasisPhase::Idle;
    StasisSource source_ = StasisSource::None;
    float rate_ = 1.0f;
    float phaseTimer_ = 0.0f;
    float holdElapsed_ = 0.0f;
    float heartbeatClock_ = 0.0f;
    float surgeElapsed_ = 0.0f;
    float surgeTargetSec_ = 0.45f;
    float recoverStartRate_ = 0.15f;

    // Telemetry
    int triggers_ = 0;
    int reloadTriggers_ = 0;
    int spellTriggers_ = 0;
    int surgeTriggers_ = 0;
    int subPulseCompletions_ = 0;
    float minRateObserved_ = 1.0f;
    float maxRateObserved_ = 1.0f;

    static float smoothstep(float t) {
        t = std::clamp(t, 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

public:
    bool active() const { return phase_ == StasisPhase::Entering || phase_ == StasisPhase::Holding; }
    bool surging() const { return phase_ == StasisPhase::Surging; }
    StasisPhase phase() const { return phase_; }
    StasisSource source() const { return source_; }
    float rate() const { return rate_; }

    // Normalized [0, 1) phase within current heartbeat cycle.
    float heartbeatPhase() const {
        return std::fmod(heartbeatClock_, kHeartbeatPeriod) / kHeartbeatPeriod;
    }

    // Distance in real seconds to the nearest heartbeat sub-pulse peak.
    float distanceToSubPulse() const {
        const float mod = std::fmod(heartbeatClock_, kHeartbeatPeriod);
        return std::min(mod, kHeartbeatPeriod - mod);
    }

    bool onSubPulse() const {
        return (phase_ == StasisPhase::Holding || phase_ == StasisPhase::Entering)
            && distanceToSubPulse() <= kSubPulseWindow;
    }

    // Trigger breath-hold stasis from ReloadGesture/BreechFlick or Caster::Writing/Aiming.
    void begin(StasisSource src) {
        if (src == StasisSource::None) return;
        if (phase_ == StasisPhase::Entering || phase_ == StasisPhase::Holding) return;
        source_ = src;
        phase_ = StasisPhase::Entering;
        phaseTimer_ = 0.0f;
        holdElapsed_ = 0.0f;
        heartbeatClock_ = 0.0f;
        ++triggers_;
        if (src == StasisSource::Reload) ++reloadTriggers_;
        if (src == StasisSource::Spellcast) ++spellTriggers_;
    }

    // Complete reload or spellcast. Returns true if completed on heartbeat sub-pulse
    // (which triggers the 1.25x catch-up surge into the next downbeat).
    bool complete(float beatPeriodSec = 0.45f) {
        if (phase_ != StasisPhase::Entering && phase_ != StasisPhase::Holding) return false;
        const bool hitPulse = onSubPulse();
        source_ = StasisSource::None;
        if (hitPulse) {
            ++subPulseCompletions_;
            ++surgeTriggers_;
            phase_ = StasisPhase::Surging;
            surgeElapsed_ = 0.0f;
            surgeTargetSec_ = std::max(0.20f, beatPeriodSec);
            rate_ = kSurgeRate;
            maxRateObserved_ = std::max(maxRateObserved_, rate_);
            return true;
        }
        phase_ = StasisPhase::Recovering;
        phaseTimer_ = 0.0f;
        recoverStartRate_ = rate_;
        return false;
    }

    void tick(float realDt, bool downbeatReached = false) {
        if (!std::isfinite(realDt) || realDt <= 0.0f) return;
        switch (phase_) {
            case StasisPhase::Idle:
                rate_ = 1.0f;
                break;
            case StasisPhase::Entering:
                phaseTimer_ += realDt;
                holdElapsed_ += realDt;
                heartbeatClock_ += realDt;
                {
                    const float u = smoothstep(phaseTimer_ / kEaseInSec);
                    rate_ = 1.0f + (kStasisRate - 1.0f) * u;
                    if (phaseTimer_ >= kEaseInSec) {
                        rate_ = kStasisRate;
                        phase_ = StasisPhase::Holding;
                    }
                }
                break;
            case StasisPhase::Holding:
                holdElapsed_ += realDt;
                heartbeatClock_ += realDt;
                rate_ = kStasisRate;
                if (holdElapsed_ >= kMaxHoldSec) {
                    source_ = StasisSource::None;
                    phase_ = StasisPhase::Recovering;
                    phaseTimer_ = 0.0f;
                    recoverStartRate_ = rate_;
                }
                break;
            case StasisPhase::Surging:
                surgeElapsed_ += realDt;
                rate_ = kSurgeRate;
                if (downbeatReached || surgeElapsed_ >= surgeTargetSec_) {
                    rate_ = 1.0f;
                    phase_ = StasisPhase::Idle;
                }
                break;
            case StasisPhase::Recovering:
                phaseTimer_ += realDt;
                {
                    const float u = smoothstep(phaseTimer_ / kRecoverSec);
                    rate_ = recoverStartRate_ + (1.0f - recoverStartRate_) * u;
                    if (phaseTimer_ >= kRecoverSec) {
                        rate_ = 1.0f;
                        phase_ = StasisPhase::Idle;
                    }
                }
                break;
        }
        minRateObserved_ = std::min(minRateObserved_, rate_);
        maxRateObserved_ = std::max(maxRateObserved_, rate_);
    }

    int triggers() const { return triggers_; }
    int reloadTriggers() const { return reloadTriggers_; }
    int spellTriggers() const { return spellTriggers_; }
    int surgeTriggers() const { return surgeTriggers_; }
    int subPulseCompletions() const { return subPulseCompletions_; }
    float minRateObserved() const { return minRateObserved_; }
    float maxRateObserved() const { return maxRateObserved_; }
};

// -----------------------------------------------------------------------------
// 3. StanzaMotion: Vault & Aerial Somersaults + Heroic Hold + Downbeat Blink
// -----------------------------------------------------------------------------
class StanzaMotion {
public:
    static constexpr float kCorridorCeilingM = 2.32f;
    static constexpr float kMaxEyeHeightM = 2.22f;     // >= 0.10 m head clearance below 2.32 m vault
    static constexpr float kHeadMarginM = 0.12f;
    static constexpr float kBodyRadiusM = 0.39f;
    static constexpr float kApexStart = 0.32f;
    static constexpr float kApexEnd = 0.62f;
    static constexpr float kApexTimeScale = 0.40f;

private:
    bool running_ = false, travelling_ = false, jumped_ = false, hasLanding_ = false;
    bool lastWasInversion_ = false;
    bool allowInversion_ = true;
    int64_t lastTravelBeat_ = -1;
    unsigned count_ = 0;
    AcroMove move_ = AcroMove::Blink;
    Quadrant currentQuad_ = Quadrant::North;
    Pose anchor_{}, transform_{}, delta_{};
    Vec3 start_{}, landing_{};
    float eyeHeight_ = 1.66f, initialYaw_ = 0.f, fromYaw_ = 0.f, toYaw_ = 0.f;
    float currentU_ = 1.0f;

    // Playspace return state (Heroic Hold + Downbeat Blink-Anchor)
    ReturnPhase returnPhase_ = ReturnPhase::None;
    int64_t returnBlinkBeat_ = -1;
    float compassBearingRad_ = 0.f;
    float compassDistanceM_ = 0.f;
    float vignetteStrength_ = 0.f;

    // Telemetry
    float peakEyeHeightM_ = 0.f;
    int vaultsExecuted_ = 0;
    int somersaultsExecuted_ = 0;
    int apexWindowsEntered_ = 0;
    bool inApexLastStep_ = false;

    static float bearing(Vec3 direction, float fallback) {
        return std::hypot(direction.x, direction.z) > 0.001f
            ? std::atan2(-direction.x, -direction.z) : fallback;
    }

    bool clearsBody(Vec3 foot, Vec3 obstacle) const {
        const Vec3 leg{foot.x - start_.x, 0.f, foot.z - start_.z};
        const Vec3 toward{obstacle.x - start_.x, 0.f, obstacle.z - start_.z};
        const float along = iron::dot(toward, leg);
        if (iron::length(toward - leg) < kBodyRadiusM) return false;
        if (move_ == AcroMove::Blink || along <= 0.f) return true;
        // Vaults and somersaults arc over shoulder height, so mid-flight clearance
        // only checks endpoints and tight lateral encroachment.
        if (move_ == AcroMove::Vault || move_ == AcroMove::Somersault) return true;
        const float u = std::min(1.f, along / std::max(1e-6f, iron::dot(leg, leg)));
        return iron::length(toward - leg * u) >= kBodyRadiusM;
    }

    std::optional<Vec3> chooseQuadrantLanding(
        const dungeon::DungeonRoom& room,
        Vec3 enemyFeet,
        Quadrant targetQuad,
        std::span<const Vec3> obstacles) const {
        const float qAngle = quadrantAngle(targetQuad);
        // Stand opposite the quadrant threat at ~0.88 m reach inside the 2 m aisle.
        const Vec3 preferredDir{std::sin(qAngle), 0.f, std::cos(qAngle)};
        const float baseRadius = (move_ == AcroMove::Somersault) ? 0.94f : 0.84f;
        for (float turn : {0.f, 0.45f, -0.45f, 1.05f, -1.05f, iron::pi}) {
            const Vec3 foot = enemyFeet + iron::rotate(iron::angles(turn), preferredDir) * baseRadius;
            if (!room.lineOfSight(start_, foot) || !room.lineOfSight(foot, enemyFeet)) continue;
            constexpr std::array<Vec3, 4> margins{{
                {kHeadMarginM, 0, 0}, {-kHeadMarginM, 0, 0},
                {0, 0, kHeadMarginM}, {0, 0, -kHeadMarginM}
            }};
            const Vec3 from = (move_ == AcroMove::Blink) ? foot : start_;
            if (std::any_of(margins.begin(), margins.end(), [&](Vec3 m) {
                return !room.lineOfSight(from + m, foot + m);
            })) continue;
            if (!clearsBody(foot, enemyFeet)) continue;
            if (std::any_of(obstacles.begin(), obstacles.end(), [&](Vec3 o) {
                return !clearsBody(foot, o);
            })) continue;
            return Vec3{foot.x, room.height(foot.x, foot.z) + eyeHeight_, foot.z};
        }
        return std::nullopt;
    }

    void evaluatePose(const dungeon::DungeonRoom& room, float beatPhase) {
        const float u = (!hasLanding_ || move_ == AcroMove::Blink)
            ? 1.0f : std::clamp(beatPhase / 0.72f, 0.0f, 1.0f);
        currentU_ = u;
        const float smooth = u * u * (3.0f - 2.0f * u);
        const float yaw = fromYaw_ + std::remainder(toYaw_ - fromYaw_, 2.0f * iron::pi) * smooth;
        Vec3 head = start_ + (landing_ - start_) * smooth;
        const float floorY = room.height(head.x, head.z);
        head.y = floorY + eyeHeight_;

        Quaternion spin{};
        if (u > 0.0f && u < 1.0f && (move_ == AcroMove::Vault || move_ == AcroMove::Somersault)) {
            const float maxLift = (move_ == AcroMove::Somersault) ? 0.48f : 0.36f;
            // Strictly respect the 2.32 m corridor ceiling (eye <= 2.22 m).
            const float lift = std::clamp(kMaxEyeHeightM - eyeHeight_, 0.0f, maxLift);
            head.y += lift * std::sin(iron::pi * u);
            if (move_ == AcroMove::Somersault && allowInversion_ && lift >= 0.18f) {
                // Forward pitch somersault about local X axis.
                spin = hands::axisAngle(Vec3{1.f, 0.f, 0.f}, -2.0f * iron::pi * smooth);
            }
        }
        peakEyeHeightM_ = std::max(peakEyeHeightM_, head.y - floorY);

        transform_.q = iron::compose(iron::angles(yaw), iron::compose(spin, iron::angles(-initialYaw_)));
        transform_.p = head - iron::rotate(transform_.q, anchor_.p);
        travelling_ = (u < 1.0f);

        const bool inApex = apexWindowActive();
        if (inApex && !inApexLastStep_) ++apexWindowsEntered_;
        inApexLastStep_ = inApex;
    }

public:
    void setAllowInversion(bool allow) { allowInversion_ = allow; }

    void begin(Pose worldHead, float floorY = 0.0f) {
        *this = {};
        running_ = true;
        anchor_ = worldHead;
        eyeHeight_ = worldHead.p.y - floorY;
        initialYaw_ = bearing(iron::rotate(anchor_.q, {0, 0, -1}), 0.0f);
        start_ = landing_ = anchor_.p;
        fromYaw_ = toYaw_ = initialYaw_;
        peakEyeHeightM_ = eyeHeight_;
    }

    // Begin Heroic Hold + Downbeat Blink-Anchor playspace return.
    void ceaseCombat(int64_t currentBeat) {
        if (!running_ || returnPhase_ != ReturnPhase::None) return;
        returnPhase_ = ReturnPhase::HeroicHold;
        returnBlinkBeat_ = currentBeat + 1;
        travelling_ = false;
        currentU_ = 1.0f;
        inApexLastStep_ = false;
    }

    void step(const dungeon::DungeonRoom& room,
              Vec3 targetEnemyFeet,
              Quadrant nextQuadrant,
              int64_t beat,
              float beatPhase,
              float beatEnergy,
              std::span<const Vec3> obstacles = {},
              bool allowTravel = true) {
        jumped_ = false;
        delta_ = {};
        if (!running_ || beat < 0 || !std::isfinite(beatPhase)) return;

        const Pose previous = transform_;

        // Handle Heroic Hold -> Downbeat Blink-Anchor return sequence.
        if (returnPhase_ == ReturnPhase::HeroicHold) {
            const Vec3 curWorldHead = hands::apply(transform_, anchor_.p);
            const Vec3 toAnchor = anchor_.p - curWorldHead;
            compassDistanceM_ = std::hypot(toAnchor.x, toAnchor.z);
            compassBearingRad_ = bearing(toAnchor, initialYaw_);
            vignetteStrength_ = std::clamp(0.25f + 0.55f * beatPhase, 0.0f, 0.85f);

            if (beat >= returnBlinkBeat_) {
                // Exact downbeat blink back to saved anchor (zero vestibular drift).
                transform_ = {};
                delta_.q = iron::compose(transform_.q, hands::inverse(previous.q));
                delta_.p = transform_.p - iron::rotate(delta_.q, previous.p);
                jumped_ = true;
                travelling_ = false;
                running_ = false;
                returnPhase_ = ReturnPhase::BlinkedHome;
                vignetteStrength_ = 0.0f;
                compassDistanceM_ = 0.0f;
                return;
            }
            // Hold final heroic landing pose cleanly (zero motion, zero delta).
            return;
        }

        if (!count_) eyeHeight_ = anchor_.p.y - room.height(anchor_.p.x, anchor_.p.z);

        const int64_t travelBeat = (beat % 2) ? beat : beat - 1;
        if (count_ && travelBeat > lastTravelBeat_ && !allowTravel && !travelling_) {
            lastTravelBeat_ = travelBeat;
            return;
        }

        if (!count_ || travelBeat > lastTravelBeat_) {
            start_ = landing_;
            fromYaw_ = toYaw_;

            // Choose maneuver: initial contact blinks into reach; crossing to South
            // or high-energy crest triggers a Somersault (with anti-consecutive-inversion),
            // otherwise Vault off shoulder/pillar.
            if (count_ == 0) {
                move_ = AcroMove::Blink;
                lastWasInversion_ = false;
            } else {
                const bool wantsSomersault = allowInversion_ && !lastWasInversion_ &&
                    (nextQuadrant == Quadrant::South || currentQuad_ == Quadrant::South || beatEnergy >= 0.70f);
                move_ = wantsSomersault ? AcroMove::Somersault : AcroMove::Vault;
                lastWasInversion_ = (move_ == AcroMove::Somersault);
                if (move_ == AcroMove::Somersault) ++somersaultsExecuted_;
                else ++vaultsExecuted_;
            }

            auto next = chooseQuadrantLanding(room, targetEnemyFeet, nextQuadrant, obstacles);
            hasLanding_ = next.has_value();
            landing_ = next.value_or(start_);
            toYaw_ = hasLanding_ ? bearing(targetEnemyFeet - landing_, fromYaw_) : fromYaw_;
            currentQuad_ = nextQuadrant;
            lastTravelBeat_ = travelBeat;
            jumped_ = hasLanding_ && (move_ == AcroMove::Blink);
            ++count_;
        } else if (!travelling_) {
            return;
        }

        evaluatePose(room, (beat % 2) ? beatPhase : 1.0f);
        delta_.q = iron::normalized(iron::compose(transform_.q, hands::inverse(previous.q)));
        delta_.p = transform_.p - iron::rotate(delta_.q, previous.p);
    }

    Pose map(Pose explorationWorldPose) const {
        if (!running_) return explorationWorldPose;
        return {hands::apply(transform_, explorationWorldPose.p),
                iron::normalized(iron::compose(transform_.q, explorationWorldPose.q))};
    }

    // Apply frameChange() to a world-space hand/weapon pose so scripted travel
    // preserves head-relative hand coordinates (reframe invariance).
    static Pose reframe(Pose delta, Pose worldPose) {
        return {hands::apply(delta, worldPose.p),
                iron::normalized(iron::compose(delta.q, worldPose.q))};
    }

    bool apexWindowActive() const {
        return travelling_ && (move_ == AcroMove::Vault || move_ == AcroMove::Somersault)
            && currentU_ >= kApexStart && currentU_ <= kApexEnd;
    }

    float suggestedTimeScale(const BreathHoldStasis& stasis) const {
        if (stasis.active() || stasis.surging() || stasis.phase() == StasisPhase::Recovering)
            return stasis.rate();
        if (apexWindowActive()) return kApexTimeScale;
        return 1.0f;
    }

    Pose frameChange() const { return delta_; }
    Pose anchor() const { return anchor_; }
    Pose transform() const { return transform_; }
    bool moving() const { return travelling_; }
    bool discontinuity() const { return jumped_; }
    bool active() const { return running_; }
    AcroMove currentMove() const { return move_; }
    ReturnPhase returnPhase() const { return returnPhase_; }
    float compassBearingRad() const { return compassBearingRad_; }
    float compassDistanceM() const { return compassDistanceM_; }
    float vignetteStrength() const { return vignetteStrength_; }
    float peakEyeHeightM() const { return peakEyeHeightM_; }
    int vaultsExecuted() const { return vaultsExecuted_; }
    int somersaultsExecuted() const { return somersaultsExecuted_; }
    int apexWindowsEntered() const { return apexWindowsEntered_; }
    void end() { *this = {}; }
};

} // namespace vesper::proto::stanza
