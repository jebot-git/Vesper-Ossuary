// Prototype 04 · Counter-Chain Conductor — standalone C++20 simulation harness.
//
// Loads all three real Nocte Tacita beatmaps (Intro / Advancing / Combat) and
// plays them back-to-back as three escalating combat phases:
//   * on-beat blade parries (block/counter) and pistol catches (intercept)
//     bank Chain Links (max 6); off-beat counters cost a link,
//   * reaching the phase threshold spends the bank: one beat of elastic
//     Sairento bullet-time (0.25x, entry/exit locked to beat boundaries) for
//     target tagging, then an N-beat chain (N = links) of wall-bounce dashes,
//     alternating blade/pistol strikes and a Hellsinger finisher shot,
//   * the dilated world clock rubber-bands back onto the music clock by the
//     end of the chain (phase lock),
//   * Advancing adds wallrun link-harvesting sweeps, Combat requires full
//     six-link symphonies that tag the boss and both flankers,
//   * every frame verifies frameChange() hand-reframe invariance for both
//     hands, the 2.22 m head ceiling under the 2.32 m vault, 2.0 m aisle IPD
//     containment, enemy clearance and zero false weapon swings,
//   * each phase ends with a STAGE return to exactly 0.0 m.
//
// Build: c++ -std=c++20 -O2 -Wall -Wextra -I native -I $IRON_INCLUDE_DIR check_sim.cpp
// Run from the repository root (or pass it as argv[1]).
// Engine headers are reused unmodified; silence one upstream indentation
// diagnostic so this harness itself builds with zero warnings.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#include "physical_room.hpp"
#include "rhythm_game.hpp"
#include "rhythm_group.hpp"
#include "rhythm_motion.hpp"
#include "vr_motion.hpp"
#pragma GCC diagnostic pop

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

using namespace vesper;
using hands::Pose;
using iron::Quaternion;
using iron::Vec3;
using vr::rhythm::Action;
using vr::rhythm::Note;
using vr::rhythm::Performance;
using vr::rhythm::Zone;

namespace {

void require(bool ok, const std::string& msg) {
    if (!ok) throw std::runtime_error(msg);
}

float quatAngleError(Quaternion a, Quaternion b) {
    const float d = std::abs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w);
    return 2.0f * std::acos(std::clamp(d, 0.0f, 1.0f));
}

float smoothstep(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

Quaternion slerp(Quaternion a, Quaternion b, float t) {
    float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    if (d < 0.0f) { b = {-b.x, -b.y, -b.z, -b.w}; d = -d; }
    if (d > 0.9995f)
        return iron::normalized({a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t,
                                 a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t});
    const float th = std::acos(std::clamp(d, -1.0f, 1.0f));
    const float s0 = std::sin((1.0f - t) * th) / std::sin(th);
    const float s1 = std::sin(t * th) / std::sin(th);
    return iron::normalized({a.x * s0 + b.x * s1, a.y * s0 + b.y * s1,
                             a.z * s0 + b.z * s1, a.w * s0 + b.w * s1});
}

// ---------------------------------------------------------------------------
// 1. Real beatmap loader
// ---------------------------------------------------------------------------
struct Row {
    int64_t beat = 0;
    double timeS = 0.0;
    float energy = 0.5f, accent = 0.5f;
    int phrase = 0;
    bool phraseStart = false;
    std::string mixed = "rest", blade = "rest", gun = "rest";
};

struct Beatmap {
    std::string audio, title;
    std::vector<Row> notes;

    static Beatmap load(const std::filesystem::path& p) {
        std::ifstream in(p);
        if (!in) throw std::runtime_error("Cannot open beatmap: " + p.string());
        const auto j = nlohmann::json::parse(in);
        Beatmap b;
        b.audio = j.value("audio", std::string{});
        b.title = j.value("title", std::string{});
        auto act = [](const nlohmann::json& row, const char* k) {
            return row.contains(k) && row[k].is_object() ? row[k].value("action", std::string{"rest"})
                                                         : std::string{"rest"};
        };
        for (const auto& row : j.at("notes")) {
            Row r;
            r.beat = row.value("beat", int64_t(0));
            r.timeS = row.value("time_s", 0.0);
            r.energy = row.value("energy", 0.5f);
            r.accent = row.value("accent", 0.5f);
            r.phrase = row.value("phrase", 0);
            r.phraseStart = row.value("phrase_start", false);
            r.mixed = act(row, "mixed");
            r.blade = act(row, "blade");
            r.gun = act(row, "gun");
            b.notes.push_back(std::move(r));
        }
        return b;
    }
    Performance performanceAt(size_t i) const {
        const Row& n = notes[i];
        return {n.energy, n.accent, n.phrase, n.phraseStart,
                n.mixed == "rest" && n.blade == "rest" && n.gun == "rest"};
    }
    double medianPeriod() const {
        std::vector<double> d;
        for (size_t i = 1; i < notes.size(); ++i) d.push_back(notes[i].timeS - notes[i - 1].timeS);
        std::nth_element(d.begin(), d.begin() + long(d.size() / 2), d.end());
        return d[d.size() / 2];
    }
};

Action actionFrom(const std::string& s) {
    static const std::map<std::string, Action> m{{"rest", Action::Rest}, {"block", Action::Block},
        {"slash", Action::Slash}, {"stab", Action::Stab}, {"shot", Action::Shot},
        {"intercept", Action::Intercept}, {"counter", Action::Counter}, {"riposte", Action::Riposte}};
    const auto it = m.find(s);
    return it == m.end() ? Action::Rest : it->second;
}

// ---------------------------------------------------------------------------
// 2. Chain-Link bank + elastic phase-locked bullet time
// ---------------------------------------------------------------------------
enum class Counter { None, BladeParry, PistolCatch };
enum class ChainState { Banking, AimDilate, ChainStrike };

struct ChainBank {
    static constexpr int kMaxLinks = 6;
    int links = 0;
    int peak = 0;
    int bank(bool onBeat, int harvestBonus) {
        const int before = links;
        links = onBeat ? std::min(kMaxLinks, links + 1 + harvestBonus) : std::max(0, links - 1);
        peak = std::max(peak, links);
        return links - before;
    }
};

// Elastic bullet-time envelope across exactly one music beat (u in [0,1]).
// Ease in over 20 %, hold 0.25x, ease out over the last 30 % with a small
// elastic snap above 1x that settles to exactly 1x on the beat boundary.
struct ElasticBulletTime {
    static constexpr float kFloor = 0.25f;
    static constexpr float kSnap = 0.06f;
    static float rate(float u) {
        u = std::clamp(u, 0.0f, 1.0f);
        float e;
        if (u < 0.20f) e = smoothstep(u / 0.20f);
        else if (u <= 0.70f) e = 1.0f;
        else {
            const float w = (u - 0.70f) / 0.30f;
            e = (1.0f - smoothstep(w)) - kSnap * std::sin(iron::pi * w) * w;
        }
        return 1.0f - (1.0f - kFloor) * e;
    }
};

// ---------------------------------------------------------------------------
// 3. Counter-chain locomotion (STAGE-to-world transform driver)
// ---------------------------------------------------------------------------
enum class Move { Hold, WallBounceDash, BladeStrike, PistolStrike, FinisherShot, WallrunSweep, StageReturn };

const char* moveName(Move m) {
    switch (m) {
        case Move::Hold: return "Hold";
        case Move::WallBounceDash: return "WallBounceDash";
        case Move::BladeStrike: return "BladeStrike";
        case Move::PistolStrike: return "PistolStrike";
        case Move::FinisherShot: return "FinisherShot";
        case Move::WallrunSweep: return "WallrunSweep";
        case Move::StageReturn: return "StageReturn";
    }
    return "Hold";
}

class ChainMotion {
public:
    static constexpr float kVaultY = 2.32f;
    static constexpr float kHeadCeilingY = 2.22f;
    static constexpr float kWallMargin = 0.14f;
    static constexpr float kEnemyClearance = 0.40f;
    static constexpr float kPathClearance = 0.34f;
    static constexpr float kMaxBankRad = 0.42f;

private:
    bool running = false, travelling = false, returning = false;
    Move active = Move::Hold;
    Pose anchor{}, transform{}, delta{};
    Vec3 start{}, control{}, landing{};
    float eyeHeight = 1.62f, fromYaw = 0, toYaw = 0, initialYaw = 0, side = 1;
    float duration = 0.33f, elapsed = 0;
    Vec3 retStart{};
    Quaternion retStartQ{};
    float retDuration = 1.0f, retElapsed = 0;
    float halfWidth = 1.0f;

    static float bearing(Vec3 d, float fb) {
        return std::hypot(d.x, d.z) > 1e-3f ? std::atan2(-d.x, -d.z) : fb;
    }
    static Vec3 bez(Vec3 a, Vec3 b, Vec3 c, float s) {
        const float u = 1.0f - s;
        return a * (u * u) + b * (2.0f * u * s) + c * (s * s);
    }
    Vec3 clampToCorridor(const dungeon::DungeonRoom& room, Vec3 p) const {
        const float lim = std::max(0.10f, halfWidth - kWallMargin);
        p.x = std::clamp(p.x, -lim, lim);
        if (!room.floors.empty()) {
            const auto& f = room.floors.front();
            p.z = std::clamp(p.z, f.minZ + kWallMargin, f.maxZ - kWallMargin);
        }
        return p;
    }
    bool walkableIPD(const dungeon::DungeonRoom& room, Vec3 p) const {
        if (!room.walkable(p)) return false;
        for (float m : {-kWallMargin, kWallMargin})
            if (!room.walkable({p.x + m, p.y, p.z}) || !room.walkable({p.x, p.y, p.z + m})) return false;
        return true;
    }
    static float minClear(Vec3 p, std::span<const Vec3> res) {
        float best = 1e9f;
        for (Vec3 r : res) best = std::min(best, std::hypot(p.x - r.x, p.z - r.z));
        return best;
    }
    bool pathClear(const dungeon::DungeonRoom& room, Vec3 a, Vec3 c, Vec3 b, std::span<const Vec3> res) const {
        for (int i = 1; i <= 24; ++i) {
            const Vec3 q = clampToCorridor(room, bez(a, c, b, float(i) / 24.0f));
            if (minClear(q, res) < kPathClearance) return false;
        }
        return true;
    }
    void setHead(Vec3 headPos, Quaternion q) {
        transform.q = iron::normalized(iron::compose(q, hands::inverse(anchor.q)));
        transform.p = headPos - iron::rotate(transform.q, anchor.p);
    }
    Vec3 controlFor(const dungeon::DungeonRoom& room, Move m, Vec3 a, Vec3 b) const {
        Vec3 c = (a + b) * 0.5f;
        if (m == Move::WallBounceDash || m == Move::WallrunSweep) {
            c.x = side * std::max(0.10f, halfWidth - kWallMargin);
        } else if (m == Move::BladeStrike || m == Move::PistolStrike) {
            const Vec3 ch = b - a;
            c = c + iron::unit(Vec3{-ch.z * side, 0.0f, ch.x * side}, {side, 0.0f, 0.0f}) * 0.22f;
        }
        return clampToCorridor(room, c);
    }

public:
    int fallbacks = 0;

    void begin(Pose head, const dungeon::DungeonRoom& room, float aisleHalfWidth) {
        const int fb = fallbacks;
        *this = {};
        fallbacks = fb;
        running = true;
        halfWidth = aisleHalfWidth;
        anchor = head;
        eyeHeight = head.p.y - room.height(head.p.x, head.p.z);
        initialYaw = fromYaw = toYaw = bearing(iron::rotate(head.q, {0, 0, -1}), 0.0f);
        start = control = landing = head.p;
    }

    // Launch one beat-locked move toward `target`. Returns false if no clear
    // landing was found (the player holds position and still strikes).
    bool launch(const dungeon::DungeonRoom& room, Move m, Vec3 target, std::span<const Vec3> res,
                float periodS, float sideHint) {
        if (!running || returning) return false;
        const Pose cur = map(anchor);
        start = cur.p;
        fromYaw = bearing(iron::rotate(cur.q, {0, 0, -1}), toYaw);
        active = m;
        side = sideHint;
        const Vec3 radial = iron::unit(Vec3{start.x - target.x, 0, start.z - target.z}, {0, 0, 1});

        std::vector<Vec3> cands;
        auto around = [&](float radius, std::initializer_list<float> turns) {
            for (float t : turns) cands.push_back(target + iron::rotate(iron::angles(t), radial) * radius);
        };
        switch (m) {
            case Move::WallBounceDash: around(0.86f, {1.5f * side, 1.0f * side, 2.1f * side, -1.0f * side, -1.5f * side, 0.0f}); break;
            case Move::BladeStrike: around(0.70f, {0.0f, 0.5f * side, -0.5f * side, 1.0f * side, -1.0f * side, 1.5f * side}); break;
            case Move::PistolStrike: around(1.05f, {0.0f, 0.6f * side, -0.6f * side, 1.1f * side, -1.1f * side}); break;
            case Move::FinisherShot:
                cands.push_back(start + radial * 0.35f);
                cands.push_back(start + radial * 0.20f);
                cands.push_back(start);
                break;
            case Move::WallrunSweep:
                cands.push_back(start + Vec3{0, 0, -0.95f});
                cands.push_back(start + Vec3{0, 0, 0.95f});
                cands.push_back(start + Vec3{0, 0, -0.55f});
                cands.push_back(start + Vec3{0, 0, 0.55f});
                break;
            default: break;
        }
        landing = start;
        control = start;
        bool found = false;
        for (Vec3 c : cands) {
            c = clampToCorridor(room, c);
            c.y = room.height(c.x, c.z) + eyeHeight;
            if (!walkableIPD(room, c) || minClear(c, res) < kEnemyClearance) continue;
            const Vec3 ctrl = controlFor(room, m, start, c);
            if (!pathClear(room, start, ctrl, c, res)) continue;
            landing = c;
            control = ctrl;
            found = true;
            break;
        }
        if (!found) ++fallbacks;
        toYaw = bearing(target - landing, fromYaw);
        const float mult = (m == Move::WallrunSweep) ? 1.6f : 0.72f;
        duration = std::clamp(mult * periodS, 0.24f, 0.80f);
        elapsed = 0;
        travelling = true;
        return found;
    }

    void ceaseCombat() {
        if (!running || returning) return;
        const Pose cur = map(anchor);
        retStart = cur.p;
        retStartQ = cur.q;
        const float dist = std::hypot(retStart.x - anchor.p.x, retStart.z - anchor.p.z);
        retDuration = std::clamp(0.80f + 0.30f * dist, 0.80f, 1.40f);
        retElapsed = 0;
        returning = travelling = true;
        active = Move::StageReturn;
    }

    void step(const dungeon::DungeonRoom& room, float dt) {
        delta = {};
        if (!running) return;
        const Pose prev = transform;
        if (returning) {
            retElapsed += dt;
            const float u = std::clamp(retElapsed / retDuration, 0.0f, 1.0f);
            if (u >= 1.0f) {
                transform = {};
                running = returning = travelling = false;
                active = Move::Hold;
            } else {
                const float s = smoothstep(u);
                Vec3 p = retStart + (anchor.p - retStart) * s;
                p = clampToCorridor(room, p);
                p.y = std::min(p.y, kHeadCeilingY);
                setHead(p, slerp(retStartQ, anchor.q, s));
            }
        } else if (travelling) {
            elapsed += dt;
            const float t = std::clamp(elapsed / duration, 0.0f, 1.0f);
            const float s = smoothstep(t);
            Vec3 p = clampToCorridor(room, bez(start, control, landing, s));
            const float floorY = room.height(p.x, p.z);
            const float maxLift = std::max(0.0f, kHeadCeilingY - (floorY + eyeHeight));
            float lift = 0;
            Quaternion tilt{};
            const float arc = std::sin(iron::pi * t);
            switch (active) {
                case Move::WallBounceDash:
                    lift = std::min(maxLift, 0.26f) * arc;
                    tilt = hands::axisAngle({0, 0, side}, kMaxBankRad * arc);
                    break;
                case Move::WallrunSweep:
                    lift = std::min(maxLift, 0.30f) * arc;
                    tilt = hands::axisAngle({0, 0, side}, kMaxBankRad * arc);
                    break;
                case Move::BladeStrike:
                    lift = std::min(maxLift, 0.10f) * arc;
                    tilt = hands::axisAngle({1, 0, 0}, -0.12f * arc);
                    break;
                case Move::PistolStrike:
                    lift = std::min(maxLift, 0.14f) * arc;
                    tilt = hands::axisAngle({0, 0, -side}, 0.16f * arc);
                    break;
                case Move::FinisherShot:
                    lift = std::min(maxLift, 0.22f) * arc;
                    tilt = hands::axisAngle({1, 0, 0}, 0.10f * arc);
                    break;
                default: break;
            }
            p.y = std::min(floorY + eyeHeight + lift, kHeadCeilingY);
            const float yaw = fromYaw + std::remainder(toYaw - fromYaw, 2.0f * iron::pi) * s;
            setHead(p, iron::normalized(iron::compose(iron::angles(yaw), tilt)));
            if (t >= 1.0f) {
                travelling = false;
                p.y = floorY + eyeHeight;
                setHead(p, iron::angles(toYaw));
            }
        }
        delta.q = iron::compose(transform.q, hands::inverse(prev.q));
        delta.p = transform.p - iron::rotate(delta.q, prev.p);
    }

    Pose map(Pose w) const {
        if (!running) return w;
        return {hands::apply(transform, w.p), iron::compose(transform.q, w.q)};
    }
    Pose frameChange() const { return delta; }
    bool activeCombat() const { return running; }
    bool moving() const { return travelling; }
    bool isReturning() const { return returning; }
    Move current() const { return active; }
};

// ---------------------------------------------------------------------------
// 4. Phase definitions
// ---------------------------------------------------------------------------
struct PhaseDef {
    const char* name;
    const char* uuid;
    double nominalBpm;
    size_t expectedBeats;
    int linkThreshold;
    bool wallrunHarvest;
    std::vector<Vec3> enemies; // [0] = boss / lead
};

struct PhaseMetrics {
    std::string name, title;
    size_t beats = 0;
    double measuredBpm = 0;
    int counters = 0, parries = 0, catches = 0, offBeat = 0, linksBanked = 0, harvested = 0;
    int wallruns = 0, chains = 0, chainBeats = 0, sixLinkChains = 0, flankerCounters = 0;
    int bladeStrikes = 0, pistolStrikes = 0, dashes = 0, finishers = 0, peakLinks = 0;
    int maxTagged = 0, fullSymphonies = 0;
    float minRate = 1, maxRate = 1, exitRate = 0, worstRelockErr = 0, maxLagS = 0;
    float returnStartM = 0, returnErrM = 0, returnRotErr = 0, returnHandErr = 0;
    int returnFrames = 0;
};

} // namespace

int main(int argc, char** argv) try {
    const std::filesystem::path root = argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::current_path();

    const vr::rhythm::Score score(root);

    // 2.0 m aisle, 10 m long, 2.32 m vault.
    dungeon::DungeonRoom corridor;
    corridor.halfWidth = 1.0f;
    corridor.floors.push_back({-1.0f, 1.0f, -5.0f, 5.0f});

    vr::PhysicalRoom phys;
    phys.floor = {{-1.0f, 0.0f, -4.0f}, {1.0f, 0.0f, -4.0f}, {1.0f, 0.0f, 4.0f}, {-1.0f, 0.0f, 4.0f}};
    const auto stage = vr::clearWalkingRoom(phys, {1.8f, 2.4f}, Vec3{0.08f, 0.0f, 0.0f}, 0.12f);
    require(stage.has_value() && stage->area.valid(), "clearWalkingRoom failed for corridor STAGE");

    const Pose entry{{0.08f, 1.62f, 2.20f}, iron::angles(0.0f)};
    const Pose rightGrip{hands::apply(entry, {0.24f, -0.25f, -0.42f}), entry.q}; // blade
    const Pose leftGrip{hands::apply(entry, {-0.24f, -0.27f, -0.38f}), entry.q}; // pistol
    const Vec3 relR = iron::rotate(hands::inverse(entry.q), rightGrip.p - entry.p);
    const Vec3 relL = iron::rotate(hands::inverse(entry.q), leftGrip.p - entry.p);
    const Vec3 bladeTip{0.0f, 0.0f, -0.70f}, pistolTip{0.0f, 0.0f, -0.22f};

    const std::array<PhaseDef, 3> phases{{
        {"Intro", "ee9c358d-c5e9-44ad-9661-6c518ee03b57", 136.0, 158, 3, false,
         {{0.0f, 0.0f, 0.2f}}},
        {"Advancing", "694b8e5c-3515-49f2-a540-ea9ee5344647", 137.7, 436, 4, true,
         {{0.0f, 0.0f, -1.2f}, {-0.55f, 0.0f, 0.1f}, {0.55f, 0.0f, -0.4f}}},
        {"Combat", "a92ed4c9-2d86-4679-a5c9-7db4556a3a1e", 136.5, 463, 6, false,
         {{0.0f, 0.0f, 0.0f}, {-0.58f, 0.0f, 0.55f}, {0.58f, 0.0f, 0.50f}}},
    }};

    ChainMotion motion;
    vr::WeightedWeapon blade, pistol;
    blade.step(0.01f, rightGrip, bladeTip, 0.8f);
    pistol.step(0.01f, leftGrip, pistolTip, 0.5f);

    const double dtNominal = 1.0 / 120.0;
    long totalFrames = 0;
    int falseSwings = 0;
    float maxHeadY = 0, minHeadY = 10, maxAbsX = 0, maxHandDrift = 0, maxDeltaErr = 0, minEnemyClear = 10;
    std::map<std::string, int> moveCounts;
    std::vector<PhaseMetrics> results;
    int counterSerial = 0;

    auto checkFrame = [&](const PhaseDef& ph, const Pose& beforeR, const Pose& beforeL, float dt) {
        const Pose change = motion.frameChange();
        const Pose head = motion.map(entry);
        const Pose hr = motion.map(rightGrip), hl = motion.map(leftGrip);
        const float eR = iron::length(hands::apply(change, beforeR.p) - hr.p);
        const float eL = iron::length(hands::apply(change, beforeL.p) - hl.p);
        const float dR = iron::length(iron::rotate(hands::inverse(head.q), hr.p - head.p) - relR);
        const float dL = iron::length(iron::rotate(hands::inverse(head.q), hl.p - head.p) - relL);
        maxDeltaErr = std::max({maxDeltaErr, eR, eL});
        maxHandDrift = std::max({maxHandDrift, dR, dL});
        require(eR < 1e-4f && eL < 1e-4f, "frameChange() lost a tracked hand");
        require(dR < 1e-4f && dL < 1e-4f, "hand drifted relative to head during chain");
        require(head.p.y <= ChainMotion::kHeadCeilingY + 1e-3f, "head exceeded 2.22 m ceiling under 2.32 m vault");
        require(corridor.walkable(head.p), "head left the 2 m aisle");
        for (float ipd : {-0.034f, 0.034f})
            require(corridor.walkable(hands::apply(head, {ipd, 0.0f, 0.0f})), "stereo eye clipped aisle wall");
        // Enemies are dispatched before ceaseCombat(); the STAGE return may cross their corpses.
        if (!motion.isReturning())
            for (Vec3 e : ph.enemies) minEnemyClear = std::min(minEnemyClear, std::hypot(head.p.x - e.x, head.p.z - e.z));
        blade.reframe(change);
        pistol.reframe(change);
        const auto sb = blade.step(dt, hr, bladeTip, 0.8f);
        const auto sp = pistol.step(dt, hl, pistolTip, 0.5f);
        if (sb.started || sb.parrying || sp.started || sp.parrying) ++falseSwings;
        maxHeadY = std::max(maxHeadY, head.p.y);
        minHeadY = std::min(minHeadY, head.p.y);
        maxAbsX = std::max(maxAbsX, std::abs(head.p.x));
        ++totalFrames;
    };

    for (const PhaseDef& ph : phases) {
        const Beatmap bm = Beatmap::load(root / "audio/rhythm/beatmaps" / (std::string(ph.uuid) + ".json"));
        PhaseMetrics pm;
        pm.name = ph.name;
        pm.title = bm.title;
        pm.beats = bm.notes.size();
        require(bm.notes.size() == ph.expectedBeats, std::string(ph.name) + ": unexpected beat count");
        require(bm.audio == "audio/rhythm/" + std::string(ph.uuid) + ".wav", "beatmap audio mismatch");
        require(std::filesystem::exists(root / bm.audio), "missing Nocte Tacita WAV: " + bm.audio);
        require(bm.title.find("Nocte Tacita") != std::string::npos, "beatmap is not a Nocte Tacita track");
        const auto track = std::find_if(score.tracks.begin(), score.tracks.end(),
                                        [&](const vr::rhythm::Track& t) { return t.audio == bm.audio; });
        require(track != score.tracks.end(), "Nocte Tacita track missing from playlist.json");
        require(track->beats.size() == bm.notes.size(), "playlist beat grid differs from beatmap");
        const double period = bm.medianPeriod();
        pm.measuredBpm = 60.0 / period;
        require(std::abs(pm.measuredBpm - ph.nominalBpm) < 1.5, std::string(ph.name) + ": BPM drifted");

        motion.begin(entry, corridor, corridor.halfWidth);
        ChainBank bank;
        ChainState state = ChainState::Banking;
        std::vector<int> tags;
        int chainLen = 0, chainStep = 0;
        size_t chainEndBeat = 0, wallrunUntil = 0;
        double musicClock = bm.notes.front().timeS, worldClock = musicClock, catchupRate = 1.0;
        std::vector<Vec3> res = ph.enemies;

        for (size_t i = 0; i + 1 < bm.notes.size(); ++i) {
            const Row& n = bm.notes[i];
            const double segT = bm.notes[i + 1].timeS - n.timeS;
            require(std::abs(musicClock - n.timeS) < 1e-6, "music clock drifted off the beat grid");
            const Performance perf = bm.performanceAt(i);

            if (state == ChainState::ChainStrike) {
                // One chain strike lands on every beat of the sequence.
                const int targetIdx = tags[size_t(chainStep) % tags.size()];
                const Vec3 target = res[size_t(targetIdx)];
                Move m;
                if (chainStep == chainLen - 1) m = Move::FinisherShot;
                else if (chainStep % 3 == 0) m = Move::WallBounceDash;
                else m = (chainStep % 2) ? Move::BladeStrike : Move::PistolStrike;
                const float side = (chainStep % 2) ? -1.0f : 1.0f;
                motion.launch(corridor, m, target, res, float(period), side);
                moveCounts[moveName(m)]++;
                if (m == Move::FinisherShot) { ++pm.finishers; ++pm.bladeStrikes; ++pm.pistolStrikes; }
                else if (m == Move::WallBounceDash) { ++pm.dashes; ++pm.bladeStrikes; }
                else if (m == Move::BladeStrike) ++pm.bladeStrikes;
                else ++pm.pistolStrikes;
                ++pm.chainBeats;
                ++chainStep;
            } else if (state == ChainState::Banking) {
                Counter c = Counter::None;
                if (n.blade == "block" || n.blade == "counter") c = Counter::BladeParry;
                else if (n.gun == "intercept") c = Counter::PistolCatch;
                if (c != Counter::None) {
                    ++pm.counters;
                    ++counterSerial;
                    // Deterministic human timing: +/-48 ms spread, every 13th counter late.
                    const double offset = (counterSerial % 13 == 0) ? 0.19 : ((counterSerial * 37) % 9 - 4) * 0.012;
                    const double window = std::min(0.125, 0.24 * segT);
                    const bool onBeat = std::abs(offset) <= window;
                    const bool wallrunning = ph.wallrunHarvest && i < wallrunUntil;
                    const int harvest = (onBeat && wallrunning) ? 1 : 0;
                    const int deltaLinks = bank.bank(onBeat, harvest);
                    if (onBeat) {
                        pm.linksBanked += deltaLinks;
                        pm.harvested += harvest;
                        (c == Counter::BladeParry ? pm.parries : pm.catches)++;
                    } else {
                        ++pm.offBeat;
                    }
                    if (res.size() >= 3) {
                        const Note solo{actionFrom(n.mixed), Zone::Torso, 0, n.beat};
                        if (vr::rhythm::flankLane(perf, solo) >= 0) ++pm.flankerCounters;
                    }
                }
                // Advancing: wallrun sweeps along the vault harvest bonus links.
                if (ph.wallrunHarvest && !motion.moving() && i % 8 == 4 && n.energy >= 0.55f) {
                    const float side = (pm.wallruns % 2) ? -1.0f : 1.0f;
                    motion.launch(corridor, Move::WallrunSweep, res[size_t(pm.wallruns) % res.size()], res,
                                  float(period), side);
                    moveCounts["WallrunSweep"]++;
                    ++pm.wallruns;
                    wallrunUntil = i + 3;
                }
                // Spend the bank: needs room for 1 aim beat + N strikes + finish.
                if (bank.links >= ph.linkThreshold && i + size_t(bank.links) + 2 < bm.notes.size() && !motion.moving()) {
                    chainLen = bank.links;
                    chainStep = 0;
                    tags.clear();
                    for (int k = 0; k < chainLen; ++k) tags.push_back(k % int(res.size()));
                    std::vector<int> uniq = tags;
                    std::sort(uniq.begin(), uniq.end());
                    uniq.erase(std::unique(uniq.begin(), uniq.end()), uniq.end());
                    pm.maxTagged = std::max(pm.maxTagged, int(uniq.size()));
                    if (chainLen == ChainBank::kMaxLinks) ++pm.sixLinkChains;
                    if (chainLen == ChainBank::kMaxLinks && int(uniq.size()) == int(res.size()) && res.size() >= 3)
                        ++pm.fullSymphonies;
                    ++pm.chains;
                    bank.links = 0;
                    state = ChainState::AimDilate;
                    chainEndBeat = i + 1 + size_t(chainLen);
                }
            }

            // Frames across this beat; last frame is trimmed so events land exactly on the beat.
            const bool aimSegment = (state == ChainState::AimDilate);
            double tIn = 0.0;
            while (tIn < segT - 1e-9) {
                const double dt = std::min(dtNominal, segT - tIn);
                tIn += dt;
                double rate = 1.0;
                if (aimSegment) {
                    rate = ElasticBulletTime::rate(float(tIn / segT));
                    pm.minRate = std::min(pm.minRate, float(rate));
                    pm.maxRate = std::max(pm.maxRate, float(rate));
                } else if (state == ChainState::ChainStrike) {
                    rate = catchupRate;
                }
                worldClock += dt * rate;
                musicClock += dt;
                pm.maxLagS = std::max(pm.maxLagS, float(musicClock - worldClock));
                const Pose bR = motion.map(rightGrip), bL = motion.map(leftGrip);
                motion.step(corridor, float(dt));
                checkFrame(ph, bR, bL, float(dt));
            }
            musicClock = bm.notes[i + 1].timeS; // re-anchor to the authored grid (removes FP accumulation)

            if (aimSegment) {
                pm.exitRate = ElasticBulletTime::rate(1.0f);
                require(std::abs(pm.exitRate - 1.0f) < 1e-6f, "bullet time did not exit at 1.0x on the beat");
                // Rubber-band the world clock back over the chain's beats.
                const double chainDur = bm.notes[chainEndBeat].timeS - bm.notes[i + 1].timeS;
                catchupRate = 1.0 + (musicClock - worldClock) / chainDur;
                require(catchupRate > 1.0 && catchupRate < 1.5, "elastic catch-up rate out of range");
                state = ChainState::ChainStrike;
            } else if (state == ChainState::ChainStrike && i + 1 == chainEndBeat) {
                const float err = float(std::abs(musicClock - worldClock));
                pm.worstRelockErr = std::max(pm.worstRelockErr, err);
                require(err < 1e-4f, "world clock failed to re-lock to the beat after the chain");
                worldClock = musicClock;
                catchupRate = 1.0;
                state = ChainState::Banking;
            }
        }
        pm.peakLinks = bank.peak;

        // Let any final move settle, then return to STAGE.
        for (int f = 0; f < 120 && motion.moving(); ++f) {
            const Pose bR = motion.map(rightGrip), bL = motion.map(leftGrip);
            motion.step(corridor, float(dtNominal));
            checkFrame(ph, bR, bL, float(dtNominal));
        }
        pm.returnStartM = iron::length(motion.map(entry).p - entry.p);
        motion.ceaseCombat();
        require(motion.isReturning() || !motion.activeCombat(), "ceaseCombat() did not start STAGE return");
        moveCounts["StageReturn"]++;
        while (motion.activeCombat() && pm.returnFrames < 400) {
            const Pose bR = motion.map(rightGrip), bL = motion.map(leftGrip);
            motion.step(corridor, float(dtNominal));
            checkFrame(ph, bR, bL, float(dtNominal));
            ++pm.returnFrames;
        }
        require(!motion.activeCombat(), "STAGE return did not finish");
        const Pose h = motion.map(entry);
        pm.returnErrM = iron::length(h.p - entry.p);
        pm.returnRotErr = quatAngleError(h.q, entry.q);
        pm.returnHandErr = std::max(iron::length(motion.map(rightGrip).p - rightGrip.p),
                                    iron::length(motion.map(leftGrip).p - leftGrip.p));
        require(pm.returnErrM < 1e-5f && pm.returnRotErr < 1e-4f && pm.returnHandErr < 1e-5f,
                "STAGE return was not exactly 0.0 m");

        // Phase invariants.
        require(pm.chains >= 1, std::string(ph.name) + ": no chain spent");
        require(pm.parries > 0 && pm.catches > 0, std::string(ph.name) + ": need both blade parries and pistol catches");
        require(pm.offBeat > 0, std::string(ph.name) + ": off-beat link loss never exercised");
        require(pm.minRate <= ElasticBulletTime::kFloor + 1e-4f && pm.minRate >= ElasticBulletTime::kFloor - 1e-4f,
                "bullet time did not reach 0.25x");
        require(pm.maxRate <= 1.0f + ElasticBulletTime::kSnap, "elastic snap overshoot too large");
        require(pm.chainBeats >= 3 * pm.chains && pm.finishers == pm.chains, "chain sequences malformed");
        require(pm.bladeStrikes > 0 && pm.pistolStrikes > 0, "dual-hand strikes not exercised");
        require(pm.peakLinks <= ChainBank::kMaxLinks, "link bank overflow");
        results.push_back(pm);
    }

    // Arc invariants.
    require(results[1].wallruns > 0 && results[1].harvested > 0, "Advancing wallrun link-harvest not exercised");
    require(results[2].sixLinkChains >= 1 && results[2].fullSymphonies >= 1, "Combat phase lacked a 6-link symphony");
    require(results[2].maxTagged == 3, "Combat symphony must tag boss + both flankers");
    require(results[2].flankerCounters > 0, "no flanker exchanges observed in Combat");
    require(falseSwings == 0, "reframe() produced a false weapon swing");
    require(minEnemyClear >= ChainMotion::kPathClearance - 0.02f, "head passed through an enemy");
    float maxReturnStart = 0;
    for (const auto& r : results) maxReturnStart = std::max(maxReturnStart, r.returnStartM);
    require(maxReturnStart > 0.25f, "STAGE return never exercised from a displaced pose");

    nlohmann::ordered_json phasesJson = nlohmann::ordered_json::array();
    for (const auto& r : results) {
        phasesJson.push_back({
            {"phase", r.name}, {"title", r.title}, {"beats", r.beats},
            {"bpm", std::round(r.measuredBpm * 10.0) / 10.0},
            {"counters", r.counters}, {"blade_parries", r.parries}, {"pistol_catches", r.catches},
            {"off_beat", r.offBeat}, {"links_banked", r.linksBanked}, {"wallruns", r.wallruns},
            {"harvested_links", r.harvested}, {"peak_links", r.peakLinks}, {"chains", r.chains},
            {"chain_beats", r.chainBeats}, {"six_link_chains", r.sixLinkChains},
            {"full_symphonies", r.fullSymphonies}, {"max_tagged", r.maxTagged},
            {"flanker_counters", r.flankerCounters}, {"blade_strikes", r.bladeStrikes},
            {"pistol_strikes", r.pistolStrikes}, {"dashes", r.dashes}, {"finishers", r.finishers},
            {"bullet_time", {{"min_rate", r.minRate}, {"max_rate", r.maxRate}, {"exit_rate", r.exitRate},
                             {"max_lag_s", r.maxLagS}, {"relock_err_s", r.worstRelockErr}}},
            {"stage_return", {{"start_m", r.returnStartM}, {"frames", r.returnFrames},
                              {"pos_err_m", r.returnErrM}, {"rot_err_rad", r.returnRotErr},
                              {"hand_err_m", r.returnHandErr}}}});
    }
    const nlohmann::ordered_json metrics = {
        {"prototype", "04_chain_duet"},
        {"status", "PASS"},
        {"stage_playspace_m", {{"width", stage->area.width}, {"depth", stage->area.depth}}},
        {"phases", phasesJson},
        {"moves", moveCounts},
        {"landing_fallbacks", motion.fallbacks},
        {"frames_checked", totalFrames},
        {"max_head_y_m", maxHeadY}, {"min_head_y_m", minHeadY},
        {"vault_ceiling_m", ChainMotion::kVaultY}, {"max_abs_x_m", maxAbsX},
        {"min_enemy_clearance_m", minEnemyClear},
        {"max_hand_drift_m", maxHandDrift}, {"max_frame_delta_err_m", maxDeltaErr},
        {"false_weapon_swings", falseSwings}};
    std::cout << metrics.dump() << "\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << "FAIL: " << e.what() << "\n";
    return 1;
}
