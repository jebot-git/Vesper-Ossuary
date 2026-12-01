// Prototype 06: Blood Waltz — Branching Parry-Slingshot Graph Simulation
// Reuses native/rhythm_game.hpp, native/rhythm_motion.hpp, native/rhythm_group.hpp,
// and native/physical_room.hpp without modifying any engine file.
#pragma once

#include "physical_room.hpp"
#include "rhythm_game.hpp"
#include "rhythm_group.hpp"
#include "rhythm_motion.hpp"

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

namespace vesper::proto06 {

using hands::Pose;
using iron::Quaternion;
using iron::Vec3;
using vr::rhythm::Action;
using vr::rhythm::Conductor;
using vr::rhythm::Kit;
using vr::rhythm::Note;
using vr::rhythm::Performance;
using vr::rhythm::Score;

// ---------------------------------------------------------------------------
// 1. Real Beatmap Loader (audio/rhythm/beatmaps/<uuid>.json)
// ---------------------------------------------------------------------------
struct BeatmapRow {
    int64_t beat = 0;
    double timeS = 0.0;
    float energy = 0.5f;
    float accent = 0.5f;
    int phrase = 0;
    bool phraseStart = false;
    std::string mixedAction = "rest";
    std::string bladeAction = "rest";
    std::string gunAction = "rest";
};

struct BeatmapFile {
    std::string audio;
    std::vector<BeatmapRow> notes;

    static BeatmapFile load(const std::filesystem::path& path) {
        std::ifstream in(path);
        if (!in) throw std::runtime_error("Cannot open beatmap: " + path.string());
        const auto j = nlohmann::json::parse(in);
        BeatmapFile out;
        out.audio = j.value("audio", std::string{});
        for (const auto& row : j.at("notes")) {
            BeatmapRow r;
            r.beat = row.value("beat", int64_t(0));
            r.timeS = row.value("time_s", 0.0);
            r.energy = row.value("energy", 0.5f);
            r.accent = row.value("accent", 0.5f);
            r.phrase = row.value("phrase", 0);
            r.phraseStart = row.value("phrase_start", false);
            if (row.contains("mixed") && row["mixed"].is_object())
                r.mixedAction = row["mixed"].value("action", std::string{"rest"});
            if (row.contains("blade") && row["blade"].is_object())
                r.bladeAction = row["blade"].value("action", std::string{"rest"});
            if (row.contains("gun") && row["gun"].is_object())
                r.gunAction = row["gun"].value("action", std::string{"rest"});
            out.notes.push_back(std::move(r));
        }
        return out;
    }

    Performance performanceAt(int64_t beat) const {
        if (beat < 0 || size_t(beat) >= notes.size()) return {};
        const auto& n = notes[size_t(beat)];
        Performance p;
        p.energy = n.energy;
        p.accent = n.accent;
        p.phrase = n.phrase;
        p.phraseStart = n.phraseStart;
        p.rest = (n.mixedAction == "rest" && n.bladeAction == "rest" && n.gunAction == "rest");
        return p;
    }
};

// ---------------------------------------------------------------------------
// 2. Branching Parry-Slingshot Graph
// ---------------------------------------------------------------------------
enum class Outcome {
    Parry,
    Catch,
    Miss,
    FlankerSteal
};

enum class WaltzMove {
    Hold,
    SlingshotVault,    // Parry -> slingshot vault behind foe
    AerialRiposte,     // Catch -> aerial riposte arc
    RecoverySlide,     // Miss -> low knee-slide recovery
    CrossAisleWallRun, // Flanker Steal -> banked cross-aisle wall-run
    SpinSlash360,      // High-chain Parry -> 360 deg horizontal spin-slash
    BackflipFire,      // High-chain high-energy Catch -> inverted backflip-fire
    SpiralReturn       // Cease combat -> spiral-down grounding over anchor
};

inline const char* moveName(WaltzMove m) {
    switch (m) {
        case WaltzMove::Hold: return "Hold";
        case WaltzMove::SlingshotVault: return "SlingshotVault";
        case WaltzMove::AerialRiposte: return "AerialRiposte";
        case WaltzMove::RecoverySlide: return "RecoverySlide";
        case WaltzMove::CrossAisleWallRun: return "CrossAisleWallRun";
        case WaltzMove::SpinSlash360: return "SpinSlash360";
        case WaltzMove::BackflipFire: return "BackflipFire";
        case WaltzMove::SpiralReturn: return "SpiralReturn";
    }
    return "Hold";
}

inline const char* outcomeName(Outcome o) {
    switch (o) {
        case Outcome::Parry: return "Parry";
        case Outcome::Catch: return "Catch";
        case Outcome::Miss: return "Miss";
        case Outcome::FlankerSteal: return "FlankerSteal";
    }
    return "Miss";
}

struct BranchDecision {
    Outcome outcome = Outcome::Miss;
    WaltzMove move = WaltzMove::Hold;
    int targetEnemy = 0; // 0 = Lead, 1 = Left Flanker, 2 = Right Flanker
    int chain = 0;
    float momentum = 0.0f; // 0..1 kinetic momentum stored in the chain
};

// ---------------------------------------------------------------------------
// 3. Adrenaline Siphon (Bullet-Time Focus Bank & Soft-Floor Dilation)
// ---------------------------------------------------------------------------
struct AdrenalineSiphon {
    static constexpr float kPeakDilation = 0.22f;
    static constexpr float kEmptyDilation = 0.65f;
    static constexpr float kNormalRate = 1.00f;
    static constexpr float kDrainPerRealSec = 0.42f;
    static constexpr float kRampThreshold = 0.15f;
    static constexpr float kEaseInTau = 0.07f;
    static constexpr float kEaseOutTau = 0.12f;

    float focus = 0.0f;           // 0..1 banked adrenaline focus
    float dilationRate = 1.0f;    // current time scale (0.22..1.0)
    float targetRate = 1.0f;
    float ditherRingIntensity = 0.0f; // 0..1 radial PSX-dither ring strength
    float audioLowpassHz = 18000.0f;
    bool siphoning = false;

    void reset(float initialFocus = 0.0f) {
        focus = std::clamp(initialFocus, 0.0f, 1.0f);
        dilationRate = kNormalRate;
        targetRate = kNormalRate;
        ditherRingIntensity = 0.0f;
        audioLowpassHz = 18000.0f;
        siphoning = false;
    }

    float bank(Outcome outcome, float accent, bool onBeat) {
        const float before = focus;
        if (outcome == Outcome::Miss) {
            focus = std::max(0.0f, focus - 0.12f);
            return focus - before;
        }
        const float scale = onBeat ? 1.0f : 0.35f;
        float gain = 0.14f;
        switch (outcome) {
            case Outcome::Parry: gain = 0.24f + 0.08f * accent; break;
            case Outcome::Catch: gain = 0.28f + 0.08f * accent; break;
            case Outcome::FlankerSteal: gain = 0.20f + 0.06f * accent; break;
            case Outcome::Miss: gain = 0.0f; break;
        }
        focus = std::clamp(focus + gain * scale, 0.0f, 1.0f);
        return focus - before;
    }

    // Advances bullet-time state by real-world dtReal seconds.
    // Returns dilated world dt = dtReal * dilationRate.
    float step(float dtReal, bool reloading, bool casting) {
        if (!std::isfinite(dtReal) || dtReal <= 0.0f) return 0.0f;
        siphoning = reloading || casting;
        if (siphoning) {
            focus = std::max(0.0f, focus - kDrainPerRealSec * dtReal);
            // Smooth ramp from 0.22x -> 0.65x as focus empties below kRampThreshold
            // so the player is never hard-locked out of completing a reload or cast.
            const float u = std::clamp(focus / kRampThreshold, 0.0f, 1.0f);
            const float s = u * u * (3.0f - 2.0f * u);
            targetRate = kEmptyDilation + (kPeakDilation - kEmptyDilation) * s;
            dilationRate += (targetRate - dilationRate) * (-std::expm1(-dtReal / kEaseInTau));
        } else {
            targetRate = kNormalRate;
            dilationRate += (targetRate - dilationRate) * (-std::expm1(-dtReal / kEaseOutTau));
        }
        dilationRate = std::clamp(dilationRate, kPeakDilation, kNormalRate);
        ditherRingIntensity = std::clamp((kNormalRate - dilationRate) / (kNormalRate - kPeakDilation), 0.0f, 1.0f);
        audioLowpassHz = 18000.0f - (18000.0f - 850.0f) * ditherRingIntensity;
        return dtReal * dilationRate;
    }
};

// ---------------------------------------------------------------------------
// 4. BloodWaltzMotion: Parry-Slingshot Acrobatics + Spiral-Down Grounding
// ---------------------------------------------------------------------------
class BloodWaltzMotion {
public:
    static constexpr float kVaultSpringY = 2.32f;
    static constexpr float kHeadCeilingY = 2.22f; // 0.10 m margin below 2.32 m vault
    static constexpr float kMinSlideEyeY = 0.78f;
    static constexpr float kWallMargin = 0.14f;   // keeps ±0.034 m IPD inside corridor
    static constexpr float kEnemyClearance = 0.39f;
    static constexpr float kMaxWallBankRad = 0.42f; // ~24 deg VR-safe bank

private:
    bool running = false;
    bool travelling = false;
    bool returning = false;
    bool lastMoveInverted = false;
    int chainCount = 0;
    float kineticMomentum = 0.0f;
    float corridorHalfWidth = 1.0f; // 2 m aisle default

    WaltzMove activeMove = WaltzMove::Hold;
    Pose anchor{};
    Pose transform{};
    Pose delta{};
    Vec3 start{};
    Vec3 control{};
    Vec3 landing{};
    float eyeHeight = 1.60f;
    float initialYaw = 0.0f;
    float fromYaw = 0.0f;
    float toYaw = 0.0f;
    float side = 1.0f;
    float moveDuration = 0.34f; // ~0.72 of a 130 BPM beat
    float moveElapsed = 0.0f;

    // Spiral-Down Grounding parameters
    Vec3 returnStartPos{};
    float returnStartYaw = 0.0f;
    float returnDuration = 1.25f;
    float returnElapsed = 0.0f;
    float spiralTurns = 0.55f;

    static float bearing(Vec3 direction, float fallback) {
        return std::hypot(direction.x, direction.z) > 0.001f
                   ? std::atan2(-direction.x, -direction.z)
                   : fallback;
    }

    static float smoothstep(float t) {
        t = std::clamp(t, 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    static Quaternion slerp(Quaternion a, Quaternion b, float t) {
        float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
        if (d < 0.0f) {
            b = {-b.x, -b.y, -b.z, -b.w};
            d = -d;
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
        const float s0 = std::sin((1.0f - t) * theta) / std::sin(theta);
        const float s1 = std::sin(t * theta) / std::sin(theta);
        return iron::normalized({
            a.x * s0 + b.x * s1,
            a.y * s0 + b.y * s1,
            a.z * s0 + b.z * s1,
            a.w * s0 + b.w * s1
        });
    }

    bool pointWalkableWithIPD(const dungeon::DungeonRoom& room, Vec3 p) const {
        if (!room.walkable(p)) return false;
        for (float m : {-kWallMargin, kWallMargin}) {
            if (!room.walkable({p.x + m, p.y, p.z})) return false;
            if (!room.walkable({p.x, p.y, p.z + m})) return false;
        }
        return true;
    }

    bool clearsResidents(Vec3 p, std::span<const Vec3> residents, float minDist = kEnemyClearance) const {
        for (Vec3 r : residents) {
            if (std::hypot(p.x - r.x, p.z - r.z) < minDist) return false;
        }
        return true;
    }

    bool segmentClearsResidents(Vec3 a, Vec3 b, std::span<const Vec3> residents) const {
        const Vec3 ab{b.x - a.x, 0.0f, b.z - a.z};
        const float len2 = iron::dot(ab, ab);
        for (Vec3 r : residents) {
            const Vec3 ar{r.x - a.x, 0.0f, r.z - a.z};
            const float u = len2 > 1e-6f ? std::clamp(iron::dot(ar, ab) / len2, 0.0f, 1.0f) : 0.0f;
            const Vec3 closest{a.x + ab.x * u, 0.0f, a.z + ab.z * u};
            if (std::hypot(r.x - closest.x, r.z - closest.z) < kEnemyClearance) return false;
        }
        return true;
    }

    Vec3 clampToCorridor(const dungeon::DungeonRoom& room, Vec3 p) const {
        const float limitX = std::max(0.10f, corridorHalfWidth - kWallMargin);
        p.x = std::clamp(p.x, -limitX, limitX);
        if (!room.floors.empty()) {
            const auto& f = room.floors.front();
            p.x = std::clamp(p.x, f.minX + kWallMargin, f.maxX - kWallMargin);
            p.z = std::clamp(p.z, f.minZ + kWallMargin, f.maxZ - kWallMargin);
        }
        return p;
    }

    Vec3 chooseMoveLanding(const dungeon::DungeonRoom& room, WaltzMove move, Vec3 targetEnemy,
                           std::span<const Vec3> residents) const {
        const Vec3 radial = iron::unit(Vec3{start.x - targetEnemy.x, 0.0f, start.z - targetEnemy.z},
                                       iron::rotate(iron::angles(fromYaw), {0.0f, 0.0f, 1.0f}));
        float radius = 0.88f;
        std::array<float, 6> angles{};
        switch (move) {
            case WaltzMove::SlingshotVault:
                radius = 0.86f;
                angles = {2.35f * side, -2.35f * side, 1.55f * side, -1.55f * side, 0.9f * side, 0.0f};
                break;
            case WaltzMove::AerialRiposte:
                radius = 0.92f;
                angles = {1.35f * side, -1.35f * side, 2.0f * side, -2.0f * side, 0.6f * side, 0.0f};
                break;
            case WaltzMove::RecoverySlide:
                radius = 1.18f;
                angles = {0.45f * side, -0.45f * side, 0.0f, 0.9f * side, -0.9f * side, 1.3f * side};
                break;
            case WaltzMove::CrossAisleWallRun:
                radius = 0.85f;
                angles = {-1.25f * side, 1.25f * side, -0.7f * side, 0.7f * side, 0.0f, iron::pi};
                break;
            case WaltzMove::SpinSlash360:
                radius = 0.84f;
                angles = {1.65f * side, -1.65f * side, 1.0f * side, -1.0f * side, 0.4f * side, 0.0f};
                break;
            case WaltzMove::BackflipFire:
                radius = 1.12f;
                angles = {0.35f * side, -0.35f * side, 0.0f, 0.85f * side, -0.85f * side, 1.2f * side};
                break;
            default:
                return start;
        }

        for (float turn : angles) {
            Vec3 cand = targetEnemy + iron::rotate(iron::angles(turn), radial) * radius;
            cand.y = room.height(cand.x, cand.z) + eyeHeight;
            cand = clampToCorridor(room, cand);
            cand.y = room.height(cand.x, cand.z) + eyeHeight;
            if (!pointWalkableWithIPD(room, cand)) continue;
            if (!room.lineOfSight(start, cand) || !room.lineOfSight(cand, targetEnemy)) continue;
            if (!clearsResidents(cand, residents, kEnemyClearance + 0.03f)) continue;
            // Vaults/backflips can pass higher, but grounded/wall moves check swept horizontal clearance
            if (move == WaltzMove::RecoverySlide || move == WaltzMove::SpinSlash360) {
                if (!segmentClearsResidents(start, cand, residents)) continue;
            }
            return cand;
        }
        return start;
    }

    Vec3 evalQuadraticBezier(Vec3 a, Vec3 b, Vec3 c, float s) const {
        const float u = 1.0f - s;
        return a * (u * u) + b * (2.0f * u * s) + c * (s * s);
    }

    void updateTransformFromHead(Vec3 headPos, Quaternion headWorldQ) {
        // transform maps anchor -> (headPos, headWorldQ)
        // headWorldQ = transform.q * anchor.q  =>  transform.q = headWorldQ * inverse(anchor.q)
        transform.q = iron::normalized(iron::compose(headWorldQ, hands::inverse(anchor.q)));
        transform.p = headPos - iron::rotate(transform.q, anchor.p);
    }

public:
    void begin(Pose worldHead, const dungeon::DungeonRoom& room, float aisleHalfWidth = 1.0f) {
        *this = {};
        running = true;
        corridorHalfWidth = aisleHalfWidth;
        anchor = worldHead;
        eyeHeight = anchor.p.y - room.height(anchor.p.x, anchor.p.z);
        initialYaw = bearing(iron::rotate(anchor.q, {0.0f, 0.0f, -1.0f}), 0.0f);
        start = control = landing = anchor.p;
        fromYaw = toYaw = initialYaw;
        transform = {};
        delta = {};
    }

    // Resolve reactive branching beat-graph edge and launch the corresponding acrobatic arc.
    BranchDecision triggerBranch(const dungeon::DungeonRoom& room, Outcome outcome,
                                 const Performance& perf, const Note& solo,
                                 std::span<const Vec3> residents, float beatPeriodS) {
        BranchDecision dec{};
        dec.outcome = outcome;
        if (!running || returning || residents.empty()) return dec;

        const Pose curHead = map(anchor);
        start = curHead.p;
        fromYaw = bearing(iron::rotate(curHead.q, {0.0f, 0.0f, -1.0f}), toYaw);

        const int flankIdx = vr::rhythm::flankLane(perf, solo);
        const bool isFlankSteal = (outcome == Outcome::FlankerSteal) || (flankIdx >= 0 && outcome != Outcome::Miss && residents.size() >= 3);

        if (outcome == Outcome::FlankerSteal) {
            activeMove = WaltzMove::CrossAisleWallRun;
            dec.targetEnemy = residents.size() >= 3 ? (1 + (flankIdx >= 0 ? flankIdx : (chainCount % 2))) : 0;
            chainCount += 1;
            kineticMomentum = std::min(1.0f, kineticMomentum + 0.25f);
            lastMoveInverted = false;
        } else if (outcome == Outcome::Miss) {
            activeMove = WaltzMove::RecoverySlide;
            dec.targetEnemy = 0;
            chainCount = 0;
            kineticMomentum = std::max(0.0f, kineticMomentum * 0.35f);
            lastMoveInverted = false;
        } else if (outcome == Outcome::Parry) {
            chainCount += 1;
            kineticMomentum = std::min(1.0f, kineticMomentum + 0.30f);
            if (chainCount >= 2 && (chainCount % 2 == 0)) {
                activeMove = WaltzMove::SpinSlash360;
            } else {
                activeMove = WaltzMove::SlingshotVault;
            }
            dec.targetEnemy = isFlankSteal && residents.size() >= 3 ? (1 + flankIdx) : (chainCount % int(residents.size()));
            lastMoveInverted = false;
        } else { // Outcome::Catch
            chainCount += 1;
            kineticMomentum = std::min(1.0f, kineticMomentum + 0.34f);
            if (chainCount >= 2 && perf.energy >= 0.65f && !lastMoveInverted) {
                activeMove = WaltzMove::BackflipFire;
                lastMoveInverted = true;
            } else {
                activeMove = WaltzMove::AerialRiposte;
                lastMoveInverted = false;
            }
            dec.targetEnemy = (chainCount % int(residents.size()));
        }

        side = (chainCount % 2 == 0) ? 1.0f : -1.0f;
        const Vec3 targetPos = residents[size_t(dec.targetEnemy)];
        landing = chooseMoveLanding(room, activeMove, targetPos, residents);

        // Compute quadratic Bezier control point for curved wall-run / slingshot / slide arcs.
        control = (start + landing) * 0.5f;
        if (activeMove == WaltzMove::CrossAisleWallRun) {
            const float wallSign = (start.x >= 0.0f) ? 1.0f : -1.0f;
            const float wallX = wallSign * std::max(0.10f, corridorHalfWidth - kWallMargin);
            control.x = wallX;
            control = clampToCorridor(room, control);
            side = wallSign;
        } else if (activeMove == WaltzMove::SlingshotVault || activeMove == WaltzMove::SpinSlash360) {
            // Swing laterally around enemy while respecting corridor walls
            const Vec3 chord = landing - start;
            const Vec3 perp = iron::unit({-chord.z * side, 0.0f, chord.x * side}, {side, 0.0f, 0.0f});
            control = clampToCorridor(room, control + perp * 0.38f);
        }

        toYaw = bearing(targetPos - landing, fromYaw);
        moveDuration = std::clamp(0.72f * beatPeriodS, 0.24f, 0.45f);
        moveElapsed = 0.0f;
        travelling = true;

        dec.move = activeMove;
        dec.chain = chainCount;
        dec.momentum = kineticMomentum;
        return dec;
    }

    // Begin Spiral-Down Grounding back to exact exploration anchor.
    void ceaseCombat() {
        if (!running || returning) return;
        const Pose cur = map(anchor);
        returnStartPos = cur.p;
        returnStartYaw = bearing(iron::rotate(cur.q, {0.0f, 0.0f, -1.0f}), initialYaw);
        const float dist = std::hypot(returnStartPos.x - anchor.p.x, returnStartPos.z - anchor.p.z);
        returnDuration = std::clamp(0.90f + 0.35f * kineticMomentum + 0.18f * dist, 0.90f, 1.55f);
        spiralTurns = 0.30f + 0.35f * kineticMomentum;
        returnElapsed = 0.0f;
        returning = true;
        travelling = true;
        activeMove = WaltzMove::SpiralReturn;
    }

    // Advance acrobatics or spiral return by dtWorld (or dtReal for return).
    void step(const dungeon::DungeonRoom& room, float dtWorld, float dtReal) {
        delta = {};
        if (!running) return;
        const Pose previous = transform;

        if (returning) {
            returnElapsed += std::max(0.0f, dtReal);
            const float u = std::clamp(returnElapsed / std::max(0.001f, returnDuration), 0.0f, 1.0f);
            const float s = smoothstep(u);

            if (u >= 1.0f) {
                // Exact restoration of STAGE-to-world transform
                transform = {};
                delta.q = iron::compose(transform.q, hands::inverse(previous.q));
                delta.p = transform.p - iron::rotate(delta.q, previous.p);
                running = false;
                returning = false;
                travelling = false;
                chainCount = 0;
                kineticMomentum = 0.0f;
                activeMove = WaltzMove::Hold;
                return;
            }

            // Decaying spiral in XZ around anchor.p, clamped strictly inside corridor
            const Vec3 rel0{returnStartPos.x - anchor.p.x, 0.0f, returnStartPos.z - anchor.p.z};
            const float r0 = std::hypot(rel0.x, rel0.z);
            const float theta0 = r0 > 1e-4f ? std::atan2(rel0.z, rel0.x) : 0.0f;
            const float decay = 1.0f - s;
            const float theta = theta0 + (2.0f * iron::pi * spiralTurns) * (1.0f - (1.0f - u) * (1.0f - u));
            const float r = r0 * decay;
            Vec3 headPos{
                anchor.p.x + r * std::cos(theta),
                returnStartPos.y + (anchor.p.y - returnStartPos.y) * s,
                anchor.p.z + r * std::sin(theta)
            };
            headPos = clampToCorridor(room, headPos);
            headPos.y = std::clamp(headPos.y, room.height(headPos.x, headPos.z) + kMinSlideEyeY, kHeadCeilingY);

            // Smoothly restore exact pre-combat orientation
            const float yaw = returnStartYaw + std::remainder(initialYaw - returnStartYaw, 2.0f * iron::pi) * s;
            const Quaternion targetQ = slerp(iron::angles(yaw), anchor.q, s);
            updateTransformFromHead(headPos, targetQ);
        } else if (travelling) {
            moveElapsed += std::max(0.0f, dtWorld);
            const float t = std::clamp(moveElapsed / std::max(0.001f, moveDuration), 0.0f, 1.0f);
            const float s = smoothstep(t);

            Vec3 headPos = evalQuadraticBezier(start, control, landing, s);
            headPos = clampToCorridor(room, headPos);
            const float floorY = room.height(headPos.x, headPos.z);
            const float baseEyeY = floorY + eyeHeight;
            const float maxLift = std::max(0.0f, kHeadCeilingY - baseEyeY);

            float yOffset = 0.0f;
            float yaw = fromYaw + std::remainder(toYaw - fromYaw, 2.0f * iron::pi) * s;
            Quaternion spin{};

            switch (activeMove) {
                case WaltzMove::SlingshotVault: {
                    const float lift = std::min(maxLift, 0.30f);
                    yOffset = lift * std::sin(iron::pi * t);
                    spin = hands::axisAngle({0.0f, 0.0f, -side}, 0.24f * std::sin(iron::pi * t));
                    break;
                }
                case WaltzMove::AerialRiposte: {
                    const float lift = std::min(maxLift, 0.36f);
                    yOffset = lift * std::sin(iron::pi * t);
                    spin = hands::axisAngle({1.0f, 0.0f, 0.0f}, 0.18f * std::sin(iron::pi * t));
                    break;
                }
                case WaltzMove::RecoverySlide: {
                    const float maxDrop = std::max(0.0f, baseEyeY - (floorY + kMinSlideEyeY));
                    yOffset = -std::min(maxDrop, 0.42f) * std::sin(iron::pi * t);
                    spin = hands::axisAngle({0.0f, 0.0f, side}, 0.16f * std::sin(iron::pi * t));
                    break;
                }
                case WaltzMove::CrossAisleWallRun: {
                    const float lift = std::min(maxLift, 0.32f);
                    yOffset = lift * std::sin(iron::pi * t);
                    // Bank gently away from the wall (<= 24 deg for VR comfort)
                    spin = hands::axisAngle({0.0f, 0.0f, side}, kMaxWallBankRad * std::sin(iron::pi * t));
                    break;
                }
                case WaltzMove::SpinSlash360: {
                    const float lift = std::min(maxLift, 0.16f);
                    yOffset = lift * std::sin(iron::pi * t);
                    // Full 360 deg horizontal yaw pirouette
                    yaw = fromYaw + (std::remainder(toYaw - fromYaw, 2.0f * iron::pi) + 2.0f * iron::pi * side) * s;
                    break;
                }
                case WaltzMove::BackflipFire: {
                    const float lift = std::min(maxLift, 0.38f);
                    yOffset = lift * std::sin(iron::pi * t);
                    if (t > 0.0f && t < 1.0f) {
                        spin = hands::axisAngle({1.0f, 0.0f, 0.0f}, 2.0f * iron::pi * s);
                    }
                    break;
                }
                default:
                    break;
            }

            headPos.y = std::clamp(baseEyeY + yOffset, floorY + kMinSlideEyeY, kHeadCeilingY);
            const Quaternion headWorldQ = iron::normalized(iron::compose(iron::angles(yaw), spin));
            updateTransformFromHead(headPos, headWorldQ);

            if (t >= 1.0f) {
                travelling = false;
                headPos.y = baseEyeY;
                updateTransformFromHead(headPos, iron::angles(toYaw));
            }
        }

        delta.q = iron::compose(transform.q, hands::inverse(previous.q));
        delta.p = transform.p - iron::rotate(delta.q, previous.p);
    }

    Pose map(Pose explorationWorldPose) const {
        if (!running) return explorationWorldPose;
        return {hands::apply(transform, explorationWorldPose.p),
                iron::compose(transform.q, explorationWorldPose.q)};
    }

    Pose frameChange() const { return delta; }
    Pose anchorPose() const { return anchor; }
    bool active() const { return running; }
    bool moving() const { return travelling; }
    bool isReturning() const { return returning; }
    WaltzMove currentMove() const { return activeMove; }
    int chain() const { return chainCount; }
    float momentum() const { return kineticMomentum; }
};

} // namespace vesper::proto06
