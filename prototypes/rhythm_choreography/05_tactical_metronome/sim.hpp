// Prototype 05: Tactical Metronome (Bar-Chunked Choreography Cards)
// Standalone C++20 simulation reusing Vesper Ossuary native headers.
#pragma once

#include "rhythm_game.hpp"
#include "rhythm_motion.hpp"
#include "rhythm_group.hpp"
#include "melee_cue.hpp"
#include "physical_room.hpp"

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

namespace vesper::proto05 {

using iron::Vec3;
using iron::Quaternion;
using vesper::hands::Pose;
namespace rhythm = vr::rhythm;
namespace melee = vr::melee;

// -----------------------------------------------------------------------------
// 1. Bar-Chunked 4-Beat Choreography Cards & Gothic Lancet Cues
// -----------------------------------------------------------------------------

enum class AcroMove {
    Hold,
    SnapDash,
    CrouchSlide,
    VaultHop,
    WallPivot,
    VaultFlip // Opt-in inversion variant of VaultHop
};

inline const char* acroName(AcroMove m) {
    switch (m) {
        case AcroMove::Hold:        return "Hold";
        case AcroMove::SnapDash:    return "Snap-Dash";
        case AcroMove::CrouchSlide: return "Slide-Evade";
        case AcroMove::VaultHop:    return "Vault-Hop";
        case AcroMove::WallPivot:   return "Wall-Pivot";
        case AcroMove::VaultFlip:   return "Vault-Flip";
    }
    return "Hold";
}

inline const char* actionName(rhythm::Action a) {
    switch (a) {
        case rhythm::Action::Rest:      return "Rest";
        case rhythm::Action::Block:     return "Block";
        case rhythm::Action::Slash:     return "Slash";
        case rhythm::Action::Stab:      return "Stab";
        case rhythm::Action::Shot:      return "Shot";
        case rhythm::Action::Intercept: return "Intercept";
        case rhythm::Action::Counter:   return "Counter";
        case rhythm::Action::Riposte:   return "Riposte";
    }
    return "Rest";
}

struct BeatmapEntry {
    int64_t beat = 0;
    double timeS = 0.0;
    float energy = 0.5f;
    float accent = 0.5f;
    int phrase = 0;
    bool phraseStart = false;
    bool rest = false;
    rhythm::Action action = rhythm::Action::Rest;
    rhythm::Zone zone = rhythm::Zone::Torso;
    int direction = 0;
};

inline rhythm::Action parseAction(const std::string& s) {
    if (s == "block")     return rhythm::Action::Block;
    if (s == "slash")     return rhythm::Action::Slash;
    if (s == "stab")      return rhythm::Action::Stab;
    if (s == "shot")      return rhythm::Action::Shot;
    if (s == "intercept") return rhythm::Action::Intercept;
    if (s == "counter")   return rhythm::Action::Counter;
    if (s == "riposte")   return rhythm::Action::Riposte;
    return rhythm::Action::Rest;
}

inline rhythm::Zone parseZone(const std::string& s) {
    if (s == "head")       return rhythm::Zone::Head;
    if (s == "left_limb")  return rhythm::Zone::LeftArm;
    if (s == "right_limb") return rhythm::Zone::RightArm;
    return rhythm::Zone::Torso;
}

inline int parseDirection(const std::string& s) {
    if (s == "right")      return 0;
    if (s == "up_right")   return 2;
    if (s == "up_left")    return 3;
    if (s == "left")       return 4;
    if (s == "down_left")  return 6;
    if (s == "down_right") return 7;
    return 0;
}

inline std::vector<BeatmapEntry> loadBeatmapJson(const std::filesystem::path& path,
                                                 const std::string& kitKey = "mixed") {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("Cannot open beatmap: " + path.string());
    const auto doc = nlohmann::json::parse(in);
    std::vector<BeatmapEntry> entries;
    if (!doc.contains("notes") || !doc.at("notes").is_array()) return entries;
    for (const auto& row : doc.at("notes")) {
        BeatmapEntry e;
        e.beat = row.value("beat", int64_t(0));
        e.timeS = row.value("time_s", 0.0);
        e.energy = row.value("energy", 0.5f);
        e.accent = row.value("accent", 0.5f);
        e.phrase = row.value("phrase", 0);
        e.phraseStart = row.value("phrase_start", false);
        if (row.contains(kitKey) && row.at(kitKey).is_object()) {
            const auto& k = row.at(kitKey);
            e.action = parseAction(k.value("action", std::string("rest")));
            e.zone = parseZone(k.value("target", std::string("torso")));
            e.direction = parseDirection(k.value("direction", std::string("")));
        }
        e.rest = (e.action == rhythm::Action::Rest);
        entries.push_back(e);
    }
    return entries;
}

struct CardSlot {
    int slotIndex = 0; // 0..3 within the 4-beat bar
    int64_t beat = 0;
    double timeS = 0.0;
    rhythm::Action action = rhythm::Action::Rest;
    rhythm::Zone zone = rhythm::Zone::Torso;
    int direction = 0;
    int flankLane = -1; // -1 = lead, 0/1 = flanker steal via rhythm_group::flankLane
    AcroMove acro = AcroMove::Hold;
    float energy = 0.5f;
    float accent = 0.5f;
    bool scored = false; // even beats are combat strikes/guards, odd beats are tactical acrobatics
    std::string label;
};

struct ChoreographyCard {
    int64_t barIndex = 0;
    int64_t startBeat = 0;
    int phrase = 0;
    float meanEnergy = 0.f;
    std::array<CardSlot, 4> slots{};
};

inline AcroMove selectCardAcrobatic(int64_t barIndex, int slotIndex, float energy, float accent,
                                    rhythm::Action nextAction, bool optInInversion) {
    // Odd beats (slots 1 and 3) carry tactical horizon-stabilized acrobatics.
    // Slot 1 sets up the bar's counter/riposte; slot 3 pivots into the next bar.
    if (slotIndex == 1) {
        if (nextAction == rhythm::Action::Counter || nextAction == rhythm::Action::Riposte) {
            return AcroMove::CrouchSlide;
        }
        if (energy >= 0.65f || accent >= 0.70f) {
            return optInInversion ? AcroMove::VaultFlip : AcroMove::VaultHop;
        }
        return AcroMove::SnapDash;
    }
    if (slotIndex == 3) {
        if (energy >= 0.55f || (barIndex % 2 == 1)) {
            return AcroMove::WallPivot;
        }
        return AcroMove::SnapDash;
    }
    // Even slots can pair a crouch-slide evade on high-accent defensive onsets
    if (slotIndex == 0 && (nextAction == rhythm::Action::Intercept || nextAction == rhythm::Action::Block)) {
        return AcroMove::Hold;
    }
    return AcroMove::Hold;
}

inline std::vector<ChoreographyCard> buildChoreographyCards(
    const std::vector<BeatmapEntry>& beatmap,
    const rhythm::Conductor& conductor,
    uint32_t seed,
    rhythm::Kit kit,
    bool optInInversion = false,
    size_t maxBars = 64) {
    std::vector<ChoreographyCard> cards;
    const size_t totalBars = std::min(maxBars, beatmap.size() / 4);
    cards.reserve(totalBars);

    for (size_t b = 0; b < totalBars; ++b) {
        ChoreographyCard card;
        card.barIndex = int64_t(b);
        card.startBeat = beatmap[b * 4].beat;
        card.phrase = beatmap[b * 4].phrase;
        float energySum = 0.f;

        for (int s = 0; s < 4; ++s) {
            const auto& bm = beatmap[b * 4 + size_t(s)];
            // Cross-check with Conductor::challenge & rhythm_group::flankLane
            const auto condNote = conductor.challenge(seed, bm.beat, kit);
            const rhythm::Performance perf{bm.energy, bm.accent, bm.phrase, bm.phraseStart, bm.rest};
            const rhythm::Note soloNote{
                bm.action != rhythm::Action::Rest ? bm.action : condNote.action,
                bm.zone,
                bm.direction,
                bm.beat
            };

            CardSlot slot;
            slot.slotIndex = s;
            slot.beat = bm.beat;
            slot.timeS = bm.timeS;
            slot.energy = bm.energy;
            slot.accent = bm.accent;
            slot.scored = (bm.beat % 2 == 0);
            slot.action = slot.scored ? soloNote.action : rhythm::Action::Rest;
            slot.zone = soloNote.zone;
            slot.direction = soloNote.direction;
            slot.flankLane = slot.scored ? rhythm::flankLane(perf, soloNote) : -1;

            // Peek ahead for acrobatic setup
            const rhythm::Action nextAct = (s < 3) ? beatmap[b * 4 + size_t(s + 1)].action : rhythm::Action::Rest;
            slot.acro = selectCardAcrobatic(card.barIndex, s, bm.energy, bm.accent, nextAct, optInInversion);

            if (slot.scored && slot.action != rhythm::Action::Rest) {
                slot.label = actionName(slot.action);
                if (slot.flankLane >= 0) slot.label += (slot.flankLane == 0 ? " [Flank-L]" : " [Flank-R]");
            } else if (slot.acro != AcroMove::Hold) {
                slot.label = acroName(slot.acro);
            } else {
                slot.label = "Beat-Hold";
            }

            energySum += bm.energy;
            card.slots[size_t(s)] = slot;
        }
        card.meanEnergy = energySum * 0.25f;
        cards.push_back(std::move(card));
    }
    return cards;
}

// Build diegetic 4-pip gothic lancet choreography card mesh using native/melee_cue.hpp
struct LancetCardCueResult {
    vr::WorldMesh mesh;
    int pipCount = 0;
    int activeSlot = 0;
};

inline LancetCardCueResult buildCardLancetCue(const ChoreographyCard& card,
                                              int activeSlot,
                                              float beatPulse,
                                              float untilBeatNorm,
                                              Pose headPose,
                                              float floorY = 0.f) {
    LancetCardCueResult out;
    out.activeSlot = std::clamp(activeSlot, 0, 3);
    const melee::Plane plane(headPose);
    const Vec3 center = melee::contactCenter(headPose, floorY);

    // 4 gothic lancet pips arranged along the top sill of the player's guide plane
    const Vec3 sill = center + plane.up * 0.26f;
    for (int i = 0; i < 4; ++i) {
        const auto& slot = card.slots[size_t(i)];
        const bool isCurrent = (i == out.activeSlot);
        const bool isPast = (i < out.activeSlot);
        const float scale = (isCurrent ? 0.022f : 0.014f) * (1.f + (isCurrent ? 0.25f * beatPulse : 0.f));
        const Vec3 p = sill + plane.right * ((float(i) - 1.5f) * 0.058f);

        Vec3 glass = melee::ice;
        if (isCurrent) {
            glass = melee::white;
        } else if (isPast) {
            glass = Vec3{0.26f, 0.36f, 0.34f}; // muted desaturated teal for completed beats
        } else if (slot.flankLane >= 0 || slot.action == rhythm::Action::Block ||
                   slot.action == rhythm::Action::Intercept) {
            glass = melee::amber;
        }
        melee::lancet(out.mesh, p - plane.up * scale, plane.up * (scale * 2.f), plane.right * (scale * 0.56f), glass);
        ++out.pipCount;
    }

    // Add native beatAccent countdown pips above the card sill
    const float remainingBeats = float(3 - out.activeSlot) + std::clamp(untilBeatNorm, 0.f, 1.f);
    melee::beatAccent(out.mesh, center, plane, remainingBeats, beatPulse);

    // Render the active slot's specific melee/evade cue using melee_cue.hpp
    const auto& cur = card.slots[size_t(out.activeSlot)];
    if (cur.action == rhythm::Action::Block || cur.action == rhythm::Action::Intercept) {
        const Vec3 axis = iron::unit(plane.right * 0.7f + plane.up * 0.7f);
        melee::guard(out.mesh, center, axis, plane, std::clamp(untilBeatNorm, 0.f, 1.f), false, false, false);
    } else if (cur.action == rhythm::Action::Counter || cur.action == rhythm::Action::Riposte ||
               cur.action == rhythm::Action::Slash || cur.action == rhythm::Action::Stab) {
        const Vec3 dir = (cur.action == rhythm::Action::Stab) ? plane.forward : iron::unit(plane.right - plane.up * 0.4f);
        melee::counter(out.mesh, center, dir, plane, false);
    } else if (cur.acro == AcroMove::CrouchSlide || cur.acro == AcroMove::WallPivot ||
               cur.acro == AcroMove::SnapDash) {
        melee::evade(out.mesh, center, plane, std::clamp(untilBeatNorm, 0.f, 1.f),
                     1.f - std::clamp(untilBeatNorm, 0.f, 1.f), false, plane.right);
    }
    return out;
}

// -----------------------------------------------------------------------------
// 2. Bullet Time: Musical Fermata (0.25x Enemy Speed, 1-Beat Drone, Zero Desync)
// -----------------------------------------------------------------------------

enum class FermataTrigger {
    None,
    BreechOpen,
    LeverCycle,
    SpellCast
};

struct FermataState {
    bool active = false;
    FermataTrigger trigger = FermataTrigger::None;
    int64_t lockedBeatIndex = -1;
    double lockedTrackTime = 0.0;
    double beatPeriod = 0.435;
    double holdElapsed = 0.0;
    double dronePhase = 0.0; // loops seamlessly in [0, 1) per 1-beat drone cycle
    int droneLoopsCompleted = 0;
    float enemyTimeScale = 1.0f;
    float audioLowpassHz = 18000.f;
    float droneGain = 0.0f;
    double enemySimTime = 0.0;
};

class MusicalFermata {
    FermataState st{};
    static constexpr float kFermataEnemyScale = 0.25f;
    static constexpr float kFermataLowpassHz = 620.f;
    static constexpr float kNormalLowpassHz = 18000.f;

public:
    void enter(FermataTrigger trigger, int64_t currentBeatIndex, double currentTrackTime, double beatPeriod) {
        if (trigger == FermataTrigger::None) return;
        st.active = true;
        st.trigger = trigger;
        st.lockedBeatIndex = currentBeatIndex;
        st.lockedTrackTime = currentTrackTime;
        st.beatPeriod = std::clamp(beatPeriod, 0.20, 1.20);
        st.holdElapsed = 0.0;
        st.dronePhase = 0.0;
        st.droneLoopsCompleted = 0;
        st.enemyTimeScale = kFermataEnemyScale;
        st.audioLowpassHz = kFermataLowpassHz;
        st.droneGain = 0.78f;
    }

    // Advance simulation by real dt. Returns enemy dt (scaled to 0.25x during fermata)
    // and whether the musical beat clock should advance (false during fermata).
    double step(double dt) {
        if (!std::isfinite(dt) || dt <= 0.0) return 0.0;
        if (st.active) {
            st.enemyTimeScale = kFermataEnemyScale;
            st.audioLowpassHz = kFermataLowpassHz;
            st.droneGain = 0.78f;
            st.holdElapsed += dt;
            const double prevPhase = st.dronePhase;
            st.dronePhase = std::fmod(st.holdElapsed / st.beatPeriod, 1.0);
            if (st.dronePhase < prevPhase) ++st.droneLoopsCompleted;
            const double enemyDt = dt * double(st.enemyTimeScale);
            st.enemySimTime += enemyDt;
            return enemyDt;
        }
        st.enemyTimeScale = 1.0f;
        st.audioLowpassHz = kNormalLowpassHz;
        st.droneGain = 0.0f;
        st.enemySimTime += dt;
        return dt;
    }

    // Exit fermata when reload/spell completes; returns exact locked beat index to resume.
    int64_t complete() {
        const int64_t resumeBeat = st.lockedBeatIndex;
        st.active = false;
        st.trigger = FermataTrigger::None;
        st.enemyTimeScale = 1.0f;
        st.audioLowpassHz = kNormalLowpassHz;
        st.droneGain = 0.0f;
        return resumeBeat;
    }

    bool active() const { return st.active; }
    const FermataState& state() const { return st; }
};

// -----------------------------------------------------------------------------
// 3. Acrobatics: Horizon-Stabilized Snap-Pivots & Vaults (with Opt-In Inversion)
// -----------------------------------------------------------------------------

struct AcroTelemetry {
    float maxHeadY = 0.f;
    float minHeadY = 10.f;
    float maxAbsX = 0.f;
    float maxTiltDeg = 0.f;
    float peakVignette = 0.f;
    float maxHandReframeError = 0.f;
    int movesExecuted = 0;
};

class TacticalAcrobatics {
    static constexpr float kCeilingSpringY = 2.32f;
    static constexpr float kCeilingMarginY = 0.10f; // Head stays <= 2.22 m (< 2.32 m spring)
    static constexpr float kAisleHalfWidth = 1.00f; // 2.0 m dungeon aisle
    static constexpr float kWallMargin = 0.12f;     // Physical head clearance -> x in [-0.88, +0.88]

    bool running = false;
    bool optInInversion = false;
    Pose anchor{};
    Pose transform{};
    Pose delta{};
    Vec3 startPos{};
    Vec3 targetPos{};
    float eyeHeight = 1.62f;
    float initialYaw = 0.f;
    float fromYaw = 0.f;
    float toYaw = 0.f;
    float side = 1.f;
    float vignette = 0.f;
    AcroMove activeMove = AcroMove::Hold;

    static float bearing(Vec3 dir, float fallback) {
        return std::hypot(dir.x, dir.z) > 0.001f ? std::atan2(-dir.x, -dir.z) : fallback;
    }

    static float smoothstep(float t) {
        t = std::clamp(t, 0.f, 1.f);
        return t * t * (3.f - 2.f * t);
    }

    static Vec3 clampCorridor(const dungeon::DungeonRoom& room, Vec3 p) {
        const float maxX = kAisleHalfWidth - kWallMargin;
        p.x = std::clamp(p.x, -maxX, maxX);
        if (!room.walkable(p)) {
            Vec3 c = room.closest(p);
            c.x = std::clamp(c.x, -maxX, maxX);
            return c;
        }
        return p;
    }

public:
    void begin(Pose worldHead, float floorY = 0.f, bool allowInversion = false) {
        *this = {};
        running = true;
        optInInversion = allowInversion;
        anchor = worldHead;
        eyeHeight = std::max(1.0f, worldHead.p.y - floorY);
        initialYaw = bearing(iron::rotate(anchor.q, {0, 0, -1}), 0.f);
        fromYaw = toYaw = initialYaw;
        startPos = targetPos = anchor.p;
        transform = {};
        delta = {};
    }

    void setOptInInversion(bool enabled) { optInInversion = enabled; }
    bool inversionEnabled() const { return optInInversion; }

    void startMove(const dungeon::DungeonRoom& room, AcroMove move, Vec3 enemyFeet, float sideSign = 1.f) {
        if (!running) return;
        activeMove = (move == AcroMove::VaultFlip && !optInInversion) ? AcroMove::VaultHop : move;
        side = sideSign >= 0.f ? 1.f : -1.f;
        startPos = hands::apply(transform, anchor.p);
        fromYaw = toYaw;

        Vec3 candidate = startPos;
        if (activeMove == AcroMove::SnapDash) {
            candidate.x += side * 0.58f;
            candidate.z -= 0.35f;
        } else if (activeMove == AcroMove::CrouchSlide) {
            candidate.x += side * 0.42f;
            candidate.z -= 0.72f;
        } else if (activeMove == AcroMove::VaultHop || activeMove == AcroMove::VaultFlip) {
            candidate.x = -startPos.x * 0.75f;
            if (std::abs(candidate.x - startPos.x) < 0.35f) candidate.x = side * 0.55f;
            candidate.z -= 0.55f;
        } else if (activeMove == AcroMove::WallPivot) {
            // Crisp pivot off corridor wall toward the opposite lane
            candidate.x = side * (kAisleHalfWidth - kWallMargin - 0.04f);
            candidate.z += 0.25f;
        }

        candidate = clampCorridor(room, candidate);
        candidate.y = room.height(candidate.x, candidate.z) + eyeHeight;
        targetPos = candidate;

        // Always face the enemy at landing for horizon-stabilized tactical readability
        toYaw = bearing(enemyFeet - targetPos, fromYaw);
    }

    // phase in [0, 1] across the beat; completes by t=0.72 so player has a steady aim window.
    void evaluate(const dungeon::DungeonRoom& room, float phase) {
        if (!running) return;
        const Pose prev = transform;
        const float u = std::clamp(phase / 0.72f, 0.f, 1.f);
        const float s = smoothstep(u);

        Vec3 head = startPos + (targetPos - startPos) * s;
        const float floorY = room.height(head.x, head.z);
        head.y = floorY + eyeHeight;

        Quaternion spin{};
        float vig = 0.f;
        const float arc = std::sin(iron::pi * u);

        if (activeMove == AcroMove::CrouchSlide) {
            // Drop cleanly under high sweeps (min eye height ~0.95 m)
            const float drop = std::min(0.62f, std::max(0.f, eyeHeight - 0.92f));
            head.y -= drop * arc;
            vig = 0.28f * arc;
        } else if (activeMove == AcroMove::VaultHop) {
            // Vaulted pillar-hop respecting 2.32 m ceiling clearance (cap <= 2.22 m)
            const float maxLift = std::max(0.f, (kCeilingSpringY - kCeilingMarginY) - (floorY + eyeHeight));
            const float lift = std::min(0.46f, maxLift);
            head.y += lift * arc;
            vig = 0.36f * arc;
        } else if (activeMove == AcroMove::VaultFlip) {
            // Opt-in inversion vault: full 360 pitch spin while staying below 2.22 m
            const float maxLift = std::max(0.f, (kCeilingSpringY - kCeilingMarginY) - (floorY + eyeHeight));
            const float lift = std::min(0.42f, maxLift);
            head.y += lift * arc;
            if (optInInversion && u > 0.f && u < 1.f) {
                spin = hands::axisAngle(Vec3{1, 0, 0}, 2.f * iron::pi * s);
            }
            vig = 0.55f * arc;
        } else if (activeMove == AcroMove::SnapDash) {
            vig = 0.22f * arc;
        } else if (activeMove == AcroMove::WallPivot) {
            // Crisp snap-pivot with horizon kept level (0 deg roll/pitch)
            const float maxLift = std::max(0.f, (kCeilingSpringY - kCeilingMarginY) - (floorY + eyeHeight));
            head.y += std::min(0.18f, maxLift) * arc;
            vig = 0.42f * arc;
        }

        // Hard safety clamp against corridor ceiling and walls
        head.x = std::clamp(head.x, -(kAisleHalfWidth - kWallMargin), (kAisleHalfWidth - kWallMargin));
        head.y = std::min(head.y, kCeilingSpringY - kCeilingMarginY);

        const float yaw = fromYaw + std::remainder(toYaw - fromYaw, 2.f * iron::pi) * s;
        transform.q = iron::compose(iron::angles(yaw), iron::compose(spin, iron::angles(-initialYaw)));
        transform.p = head - iron::rotate(transform.q, anchor.p);
        vignette = std::clamp(vig, 0.f, 1.f);

        // Rigid frameChange() matching native/rhythm_motion.hpp for hand-reframe invariance
        delta.q = iron::compose(transform.q, hands::inverse(prev.q));
        delta.p = transform.p - iron::rotate(delta.q, prev.p);
    }

    // Measure current horizon tilt in degrees (angle between mapped world-up and {0,1,0})
    float horizonTiltDeg() const {
        const Vec3 up = iron::rotate(transform.q, {0, 1, 0});
        const float c = std::clamp(up.y, -1.f, 1.f);
        return std::acos(c) * (180.f / iron::pi);
    }

    Pose map(Pose explorationWorldPose) const {
        if (!running) return explorationWorldPose;
        return {hands::apply(transform, explorationWorldPose.p),
                iron::compose(transform.q, explorationWorldPose.q)};
    }

    Pose currentHead() const { return map(anchor); }
    Pose currentTransform() const { return transform; }
    Pose anchorPose() const { return anchor; }
    Pose frameChange() const { return delta; }
    float comfortVignette() const { return vignette; }
    AcroMove move() const { return activeMove; }
    void setTransformDirect(Pose t) { transform = t; delta = {}; }
};

// -----------------------------------------------------------------------------
// 4. Playspace Return: STAGE-Aware Blend (<0.5 m over 0.6 s) vs Beat-Timed Recall
// -----------------------------------------------------------------------------

enum class ReturnMode {
    Inactive,
    SmoothBlend,     // distance < 0.5 m: smooth 0.6 s blend back to anchor
    BeatTimedRecall  // distance >= 0.5 m: single beat-timed recall step onto exploration tile
};

struct ReturnState {
    ReturnMode mode = ReturnMode::Inactive;
    bool active = false;
    bool completed = false;
    float initialHorizontalDistance = 0.f;
    double elapsed = 0.0;
    double duration = 0.6;
    float vignette = 0.f;
    Pose startTransform{};
    Pose currentTransform{};
    Pose delta{};
};

class StageReturnController {
    static constexpr float kBlendThresholdMetres = 0.50f;
    static constexpr double kSmoothBlendDurationS = 0.60;

    std::optional<vr::ClearRoom> clearRoom;
    Pose anchor{};
    ReturnState st{};

    static Quaternion nlerp(Quaternion a, Quaternion b, float t) {
        float dot = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
        if (dot < 0.f) {
            b = {-b.x, -b.y, -b.z, -b.w};
        }
        Quaternion q{
            a.x + (b.x - a.x) * t,
            a.y + (b.y - a.y) * t,
            a.z + (b.z - a.z) * t,
            a.w + (b.w - a.w) * t
        };
        const float len = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
        if (len > 1e-7f) { q.x /= len; q.y /= len; q.z /= len; q.w /= len; }
        return q;
    }

    static float smoothstep(float t) {
        t = std::clamp(t, 0.f, 1.f);
        return t * t * (3.f - 2.f * t);
    }

public:
    bool configureStage(const vr::PhysicalRoom& room, dungeon::Playspace stage,
                        Vec3 stageHeadPos, float clearance = 0.12f) {
        clearRoom = vr::clearWalkingRoom(room, stage, stageHeadPos, clearance);
        return clearRoom.has_value();
    }

    const std::optional<vr::ClearRoom>& walkingRoom() const { return clearRoom; }

    ReturnMode beginReturn(Pose combatTransform, Pose anchorHead, double beatPeriod) {
        anchor = anchorHead;
        st = {};
        st.active = true;
        st.startTransform = combatTransform;
        st.currentTransform = combatTransform;

        const Vec3 currentHead = hands::apply(combatTransform, anchorHead.p);
        st.initialHorizontalDistance = std::hypot(currentHead.x - anchorHead.p.x,
                                                  currentHead.z - anchorHead.p.z);

        if (st.initialHorizontalDistance < kBlendThresholdMetres) {
            st.mode = ReturnMode::SmoothBlend;
            st.duration = kSmoothBlendDurationS;
        } else {
            st.mode = ReturnMode::BeatTimedRecall;
            // Execute a single beat-timed recall step onto the exploration tile
            st.duration = std::clamp(beatPeriod, 0.25, 0.90);
        }
        return st.mode;
    }

    void step(double dt) {
        if (!st.active || !std::isfinite(dt) || dt <= 0.0) return;
        const Pose prev = st.currentTransform;
        st.elapsed += dt;
        const float u = std::clamp(float(st.elapsed / st.duration), 0.f, 1.f);

        const Pose identity{};
        if (st.mode == ReturnMode::SmoothBlend) {
            const float s = smoothstep(u);
            st.currentTransform.p = st.startTransform.p + (identity.p - st.startTransform.p) * s;
            st.currentTransform.q = nlerp(st.startTransform.q, identity.q, s);
            st.vignette = 0.20f * std::sin(iron::pi * u);
        } else if (st.mode == ReturnMode::BeatTimedRecall) {
            // Crisp beat-timed recall step: brief comfort vignette ramp, single decisive snap onto anchor at beat completion
            const float s = (u < 0.15f) ? 0.f : smoothstep((u - 0.15f) / 0.85f);
            st.currentTransform.p = st.startTransform.p + (identity.p - st.startTransform.p) * s;
            st.currentTransform.q = nlerp(st.startTransform.q, identity.q, s);
            st.vignette = 0.45f * std::sin(iron::pi * u);
        }

        if (u >= 1.f) {
            st.currentTransform = identity;
            st.vignette = 0.f;
            st.active = false;
            st.completed = true;
        }

        st.delta.q = iron::compose(st.currentTransform.q, hands::inverse(prev.q));
        st.delta.p = st.currentTransform.p - iron::rotate(st.delta.q, prev.p);
    }

    Pose map(Pose explorationPose) const {
        return {hands::apply(st.currentTransform, explorationPose.p),
                iron::compose(st.currentTransform.q, explorationPose.q)};
    }

    const ReturnState& state() const { return st; }
};

} // namespace vesper::proto05
