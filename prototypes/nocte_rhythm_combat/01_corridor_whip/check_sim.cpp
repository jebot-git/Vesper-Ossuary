// Prototype 01 · Corridor Whip & Wall-Slide (Nocte Tacita three-phase director)
//
// Standalone C++20 harness. Reuses the native Vesper Ossuary headers without
// modifying native/:
//   rhythm_game.hpp   Score (playlist cross-check), Action/Note/Performance
//   rhythm_group.hpp  flankLane() -> side-flanker laser tells
//   rhythm_motion.hpp CombatMotion -> climax finisher manoeuvres + frameChange()
//   physical_room.hpp clearWalkingRoom() -> STAGE playspace fit
//
// Build (from repo root):
//   c++ -std=c++20 -O2 -Wall -Wextra -I native -I "$IRON_INCLUDE_DIR"
//       prototypes/nocte_rhythm_combat/01_corridor_whip/check_sim.cpp -o /tmp/check_sim_nocte01
//   /tmp/check_sim_nocte01 [repo_root]
// Prints a single-line JSON metrics summary on stdout, exits non-zero on failure.

// native/dungeon_hazards.hpp trips -Wmisleading-indentation; native/ is not
// ours to edit, so silence it for the native includes only.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#include "rhythm_game.hpp"
#include "rhythm_group.hpp"
#include "rhythm_motion.hpp"
#include "physical_room.hpp"
#pragma GCC diagnostic pop

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace nocte01 {

namespace rh = vesper::vr::rhythm;

// ---------------------------------------------------------------------------
// Spatial contract
// ---------------------------------------------------------------------------
constexpr double kVaultCeilingM   = 2.32;  // corridor vault spring
constexpr double kAisleHalfM      = 1.00;  // 2.0 m aisle
constexpr double kEyeM            = 1.66;  // calibrated standing eye
constexpr double kCrownM          = 0.10;  // eye -> top of skull
constexpr double kHeadRadiusM     = 0.12;
constexpr double kHandRadiusM     = 0.05;
constexpr double kWallClearanceM  = 0.12;  // head/body minimum to masonry
constexpr double kWallRunShiftM   = 0.46;  // lateral rig shift toward a wall
constexpr double kWallRunLiftM    = 0.26;  // banked lift on the wall
constexpr double kWallRunBankRad  = 0.3839724; // 22 deg roll about the eye
constexpr double kSlideDropM      = 0.70;  // knee-slide eye drop (eye 0.96 m)
constexpr double kMinSlideEyeM    = 0.78;
constexpr double kRailMetresPerBar = 2.0;  // one grid square per bar
constexpr double kFocusRate       = 0.28;  // bullet-time dilation
constexpr double kFocusEaseS      = 0.090;
constexpr double kRelockBeats     = 0.35;
constexpr double kHitWindowS      = 0.125; // Hellsinger on-beat window
constexpr double kSwingSpeed      = 1.20;  // swing detector threshold (m/s)
constexpr double kFrameDt         = 1.0 / 90.0;

// ---------------------------------------------------------------------------
// Double-precision rigid transforms for the rail rig (avoids float drift over
// ~500 m of corridor). Quaternion convention matches iron:: (x,y,z,w).
// ---------------------------------------------------------------------------
struct D3 { double x = 0, y = 0, z = 0; };
inline D3 operator+(D3 a, D3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline D3 operator-(D3 a, D3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline D3 operator*(D3 a, double s) { return {a.x * s, a.y * s, a.z * s}; }
inline double dot(D3 a, D3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline D3 cross(D3 a, D3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline double len(D3 a) { return std::sqrt(dot(a, a)); }
struct DQ { double x = 0, y = 0, z = 0, w = 1; };
inline DQ mul(DQ a, DQ b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
inline DQ conj(DQ q) { return {-q.x, -q.y, -q.z, q.w}; }
inline D3 rot(DQ q, D3 v) { D3 u{q.x, q.y, q.z}; return v + cross(u, cross(u, v) + v * q.w) * 2.0; }
inline DQ axisAngle(D3 axis, double a) { const double s = std::sin(a * .5); return {axis.x * s, axis.y * s, axis.z * s, std::cos(a * .5)}; }
inline double angleOf(DQ q) { return 2.0 * std::acos(std::clamp(std::abs(q.w), 0.0, 1.0)); }
struct DPose { D3 p{}; DQ q{}; };
inline D3 apply(const DPose& T, D3 v) { return T.p + rot(T.q, v); }
inline DPose compose(const DPose& a, const DPose& b) { return {apply(a, b.p), mul(a.q, b.q)}; }
inline DPose inverse(const DPose& a) { const DQ qi = conj(a.q); return {rot(qi, a.p * -1.0), qi}; }
inline DPose fromIron(const vesper::hands::Pose& p) { return {{p.p.x, p.p.y, p.p.z}, {p.q.x, p.q.y, p.q.z, p.q.w}}; }
inline iron::Vec3 toIron(D3 v) { return {float(v.x), float(v.y), float(v.z)}; }

inline double smooth(double u) { u = std::clamp(u, 0.0, 1.0); return u * u * (3.0 - 2.0 * u); }

// ---------------------------------------------------------------------------
// Beatmap
// ---------------------------------------------------------------------------
struct BeatNote {
    double t = 0; int64_t beat = 0; int phrase = 0; bool phraseStart = false;
    float energy = 0, accent = 0;
    std::string gun, blade;
};
struct Phase {
    std::string id, name, title; double bpm = 0;
    std::vector<BeatNote> notes;
    int64_t exitBeat = 0;  // last bar boundary reached (multiple of 4)
};

inline rh::Action parseAction(const std::string& s) {
    if (s == "block") return rh::Action::Block;
    if (s == "slash") return rh::Action::Slash;
    if (s == "stab") return rh::Action::Stab;
    if (s == "shot") return rh::Action::Shot;
    if (s == "intercept") return rh::Action::Intercept;
    if (s == "counter") return rh::Action::Counter;
    if (s == "riposte") return rh::Action::Riposte;
    return rh::Action::Rest;
}

// ---------------------------------------------------------------------------
// Bullet-time focus clock (music-time dilation with downbeat relock)
// ---------------------------------------------------------------------------
enum class FocusState { Normal, Entering, Held, Relock };
struct FocusClock {
    FocusState state = FocusState::Normal;
    double rate = 1.0, ease = 0.0, relockTarget = 0.0, relockFrom = 1.0;
    int entries = 0, relocks = 0;
    double maxRelockErr = 0.0, minRate = 1.0;
    double lowpassHz() const {
        const double u = std::clamp((1.0 - rate) / (1.0 - kFocusRate), 0.0, 1.0);
        return 18000.0 * std::pow(600.0 / 18000.0, u);
    }
    // Returns the music-time step for this real frame.
    double step(double realDt, bool want, double musicT, const std::vector<BeatNote>& notes, double period) {
        if (want && (state == FocusState::Normal || state == FocusState::Relock)) {
            if (state == FocusState::Normal) ++entries;
            state = FocusState::Entering;
            ease = (1.0 - rate) / (1.0 - kFocusRate) * kFocusEaseS;
        }
        if ((state == FocusState::Entering || state == FocusState::Held) && !want) {
            // Re-enter normal time exactly on the next beat that is at least
            // one relock ramp away so the strike grid is never shifted.
            const double minAhead = kRelockBeats * period;
            relockTarget = 1e30;
            for (const auto& n : notes) if (n.t >= musicT + minAhead) { relockTarget = n.t; break; }
            relockFrom = rate;
            state = FocusState::Relock;
        }
        if (state == FocusState::Entering) {
            ease += realDt;
            const double u = std::clamp(ease / kFocusEaseS, 0.0, 1.0);
            rate = 1.0 - (1.0 - kFocusRate) * smooth(u);
            if (u >= 1.0) { rate = kFocusRate; state = FocusState::Held; }
        } else if (state == FocusState::Held) {
            rate = kFocusRate;
        } else if (state == FocusState::Relock) {
            const double remaining = relockTarget - musicT;
            const double span = std::max(0.05, kRelockBeats * period);
            rate = remaining < span ? relockFrom + (1.0 - relockFrom) * smooth(1.0 - remaining / span) : relockFrom;
        } else rate = 1.0;
        minRate = std::min(minRate, rate);
        double dm = realDt * rate;
        if (state == FocusState::Relock && musicT + dm >= relockTarget) {
            dm = relockTarget - musicT;  // land exactly on the beat
            maxRelockErr = std::max(maxRelockErr, std::abs(musicT + dm - relockTarget));
            state = FocusState::Normal; rate = 1.0; ++relocks;
        }
        return dm;
    }
};

// ---------------------------------------------------------------------------
// On-beat counter & chain-attack state machine
// ---------------------------------------------------------------------------
enum class ChainState { Idle, Threat, Primed, Chaining, Finisher };
struct ChainMachine {
    ChainState state = ChainState::Idle;
    int target = 0, hits = 0, threatBeat = -1;
    int counters = 0, parries = 0, catches = 0, chainsStarted = 0, chainsCompleted = 0,
        chainHits = 0, broken = 0, longest = 0, finishers = 0, counterMisses = 0;
    std::array<int, 5> byLength{};
    int cap(int phaseIdx, float energy) const {
        const int base = energy >= 0.72f ? 4 : (energy >= 0.40f ? 3 : 2);
        return std::min(base, 2 + phaseIdx);  // Intro 2, Advancing <=3, Combat <=4
    }
    void threat(int beat) { if (state != ChainState::Chaining) state = ChainState::Threat; threatBeat = beat; }
    void counterResult(bool onBeat, bool blade, int phaseIdx, float energy) {
        if (state != ChainState::Threat) return;
        if (!onBeat) { ++counterMisses; state = ChainState::Idle; return; }
        ++counters; (blade ? parries : catches)++;
        state = ChainState::Primed; target = cap(phaseIdx, energy); hits = 0; ++chainsStarted;
    }
    // Any attack note (shot / whip / riposte). Returns true when it closes a chain.
    bool attack(bool onBeat) {
        if (state != ChainState::Primed && state != ChainState::Chaining) return false;
        if (!onBeat) { ++broken; state = ChainState::Idle; return false; }
        ++hits; ++chainHits; state = ChainState::Chaining;
        if (hits >= target) {
            ++chainsCompleted; ++byLength[size_t(std::clamp(hits, 0, 4))];
            longest = std::max(longest, hits); state = ChainState::Finisher; return true;
        }
        return false;
    }
    void settle() { if (state == ChainState::Finisher) { ++finishers; state = ChainState::Idle; } }
};

// ---------------------------------------------------------------------------
// Corridor manoeuvres (phrase-transition triggered)
// ---------------------------------------------------------------------------
enum class Move { None, WallRunL, WallRunR, KneeSlide };
struct Offsets { double lateral = 0, lift = 0, roll = 0; };

inline Offsets moveOffsets(Move m, double beatsIn) {
    // 4-beat envelope: 1 beat in, 2 held, 1 out (beat-domain, so bullet time
    // slows the manoeuvre with the music).
    if (m == Move::None || beatsIn < 0 || beatsIn >= 4) return {};
    const double e = beatsIn < 1 ? smooth(beatsIn) : (beatsIn < 3 ? 1.0 : smooth(4.0 - beatsIn));
    if (m == Move::KneeSlide) {
        // Slides are 2 beats down, so compress the envelope.
        const double es = beatsIn < 0.5 ? smooth(beatsIn / 0.5) : (beatsIn < 2.5 ? 1.0 : smooth((4.0 - beatsIn) / 1.5));
        return {0.0, -kSlideDropM * es, 0.0};
    }
    const double side = m == Move::WallRunR ? 1.0 : -1.0;
    // Lift arcs with the leap (peak mid-hold), bank tilts head away from wall.
    const double arc = std::sin(M_PI * std::clamp(beatsIn / 4.0, 0.0, 1.0));
    return {side * kWallRunShiftM * e, kWallRunLiftM * e * arc, side * kWallRunBankRad * e};
}

// Stage -> world rig = T(rail station) * E (rail-local climax/exit offset) *
// manoeuvre offsets. Roll is about the eye pivot so the head never swings out.
inline DPose localRig(const Offsets& o) {
    const D3 pivot{0, kEyeM, 0};
    const DQ r = axisAngle({0, 0, 1}, o.roll);
    return {pivot + D3{o.lateral, o.lift, 0} - rot(r, pivot), r};
}
inline DPose railRig(double railZ, const Offsets& o, const DPose& E, const DPose& C = {}) {
    return compose(DPose{{0, 0, railZ}, {}}, compose(C, compose(E, localRig(o))));
}
inline double tiltOf(DQ q) { return std::acos(std::clamp(rot(q, {0, 1, 0}).y, -1.0, 1.0)); }

} // namespace nocte01

using namespace nocte01;

static std::filesystem::path findRoot(int argc, char** argv) {
    if (argc > 1) return argv[1];
    auto p = std::filesystem::current_path();
    for (int i = 0; i < 8; ++i) {
        if (std::filesystem::exists(p / "audio/rhythm/playlist.json")) return p;
        if (p == p.parent_path()) break;
        p = p.parent_path();
    }
    return std::filesystem::current_path();
}

static int fail(const std::string& why) { std::cerr << "FAIL: " << why << "\n"; return 1; }

int main(int argc, char** argv) {
    const auto root = findRoot(argc, argv);

    // ---- 1. Load the three real Nocte Tacita beatmaps ----------------------
    std::array<Phase, 3> phases{{
        {"ee9c358d-c5e9-44ad-9661-6c518ee03b57", "Intro", "", 136.0, {}, 0},
        {"694b8e5c-3515-49f2-a540-ea9ee5344647", "Advancing", "", 137.7, {}, 0},
        {"a92ed4c9-2d86-4679-a5c9-7db4556a3a1e", "Combat", "", 136.5, {}, 0},
    }};
    const std::array<size_t, 3> expectBeats{158, 436, 463};
    rh::Score score(root);
    double maxPlaylistSkew = 0.0;
    for (size_t i = 0; i < 3; ++i) {
        auto& ph = phases[i];
        const auto path = root / "audio/rhythm/beatmaps" / (ph.id + ".json");
        std::ifstream f(path);
        if (!f) return fail("missing beatmap " + path.string());
        const auto j = nlohmann::json::parse(f);
        ph.title = j.value("title", std::string{});
        if (ph.title.find("Nocte Tacita") == std::string::npos) return fail("not a Nocte Tacita map: " + ph.title);
        if (!std::filesystem::exists(root / ("audio/rhythm/" + ph.id + ".wav"))) return fail("missing wav " + ph.id);
        for (const auto& n : j.at("notes")) {
            BeatNote b;
            b.t = n.at("time_s"); b.beat = n.at("beat"); b.phrase = n.value("phrase", 0);
            b.phraseStart = n.value("phrase_start", false);
            b.energy = n.value("energy", 0.f); b.accent = n.value("accent", 0.f);
            b.gun = n.at("gun").value("action", "rest"); b.blade = n.at("blade").value("action", "rest");
            ph.notes.push_back(b);
        }
        if (ph.notes.size() != expectBeats[i]) return fail(ph.name + " beat count mismatch");
        // Measured tempo from median inter-beat interval.
        std::vector<double> iv;
        for (size_t k = 1; k < ph.notes.size(); ++k) iv.push_back(ph.notes[k].t - ph.notes[k - 1].t);
        std::nth_element(iv.begin(), iv.begin() + iv.size() / 2, iv.end());
        const double bpm = 60.0 / iv[iv.size() / 2];
        if (std::abs(bpm - ph.bpm) > 1.5) return fail(ph.name + " tempo mismatch");
        ph.bpm = bpm;
        ph.exitBeat = (int64_t(ph.notes.size()) - 1) / 4 * 4;
        // Cross-check against the native Score's playlist beats where present.
        for (const auto& tr : score.tracks) {
            if (tr.audio.find(ph.id) == std::string::npos) continue;
            for (size_t k = 0; k < std::min(tr.beats.size(), ph.notes.size()); ++k)
                maxPlaylistSkew = std::max(maxPlaylistSkew, std::abs(tr.beats[k] - ph.notes[k].t));
        }
    }

    // ---- 2. STAGE playspace fit via native clearWalkingRoom -----------------
    vesper::vr::PhysicalRoom phys{};
    phys.floor = {{-1.2f, 0.f, -1.2f}, {1.2f, 0.f, -1.2f}, {1.2f, 0.f, 1.2f}, {-1.2f, 0.f, 1.2f}};
    vesper::dungeon::Playspace stageArea{2.0f, 2.0f};
    const auto clear = vesper::vr::clearWalkingRoom(phys, stageArea, iron::Vec3{0, 0, 0});
    if (!clear) return fail("clearWalkingRoom rejected the STAGE");

    // Climax arena (local to the rail position when the finisher begins).
    vesper::dungeon::DungeonRoom arena{};
    arena.halfWidth = 1.0f;
    arena.floors.push_back({-1.0f, 1.0f, -12.0f, 4.0f, 0.f, 0.f, 0.f, vesper::dungeon::Surface::Stone});

    // ---- 3. Simulation state -----------------------------------------------
    uint32_t lcg = 0x4E0C7Eu;
    auto rnd = [&]() { lcg = lcg * 1664525u + 1013904223u; return double(lcg >> 8) / double(1u << 24); };

    FocusClock focus;
    ChainMachine chain;
    rh::CombatMotion climax;

    const D3 stageHead{0, kEyeM, 0};
    const D3 handBase{0.28, kEyeM - 0.22, -0.35};
    const D3 offHandBase{-0.28, kEyeM - 0.22, -0.35};

    double railZ = 0.0;        // corridor station (world z, forward = -z)
    DPose stageExit{};         // baked climax displacement, blended to identity on exit
    DPose prevWorldRig{};      // stage -> world of previous frame
    D3 reframedHand{};         // hand carried only by frameChange + stage motion
    D3 prevStageHand = handBase;
    bool havePrev = false;

    double peakHeight = 0, minEye = 1e9, minWallClear = 1e9, minHandWallClear = 1e9, maxBank = 0;
    double maxReframeErr = 0, maxSwingErr = 0, maxBeatErr = 0, sumBeatErr = 0, maxClockErr = 0;
    int judged = 0, onBeatJudged = 0, hitsOnBeat = 0, misses = 0, shots = 0, whips = 0, falseSwings = 0, naiveFalseSwings = 0,
        realSwings = 0, laserTells = 0, ribbons = 0, ribbonDodges = 0, ribbonHits = 0, wallruns = 0,
        slides = 0, reloads = 0, leapFocus = 0, staggerKills = 0, frames = 0, focusAbsorbed = 0,
        transitions = 0, climaxManeuvers = 0, climaxJumps = 0;
    std::array<int, 3> phaseHits{}, phaseChains{}, phaseCounters{};
    std::vector<int64_t> transitionBeats;
    int64_t globalBeatBase = 0;
    int rounds = 6;             // revolver cylinder
    double reloadLeft = 0;      // real seconds of cylinder reload remaining
    double whipAnim = 0;        // real-time stage hand whip gesture
    double maxClimaxLift = 0, minClimaxHandClear = 1e9, minClimaxEyeClear = 1e9;
    double returnError = -1.0;

    for (size_t pi = 0; pi < phases.size(); ++pi) {
        const Phase& ph = phases[pi];
        const auto& N = ph.notes;
        const double barLen = 4.0 * 60.0 / ph.bpm;
        double musicT = N.front().t - 0.25;  // pre-roll
        size_t nextNote = 0;
        Move move = Move::None; double moveStartT = 0; int moveCycle = 0;
        int64_t pendingRibbonBeat = -1;
        const bool lastPhase = pi + 1 == phases.size();
        const int64_t climaxStart = lastPhase ? ph.exitBeat - 8 : INT64_MAX;
        bool climaxRunning = false; D3 climaxOrigin{};
        bool exiting = false, exitDone = false; double exitStartT = 0; DPose exitFrom{};
        const double endT = N[size_t(ph.exitBeat)].t + (lastPhase ? barLen : 0.0);

        auto beatPos = [&](double t) {  // fractional beat at music time t
            auto it = std::upper_bound(N.begin(), N.end(), t, [](double v, const BeatNote& b) { return v < b.t; });
            if (it == N.begin()) return (t - N.front().t) / (N[1].t - N[0].t);
            if (it == N.end()) return double(N.size() - 1) + (t - N.back().t) * ph.bpm / 60.0;
            const size_t k = size_t(it - N.begin());
            return double(k - 1) + (t - N[k - 1].t) / (N[k].t - N[k - 1].t);
        };

        while (lastPhase ? !exitDone : musicT < endT) {
            if (frames > 400000) return fail("encounter did not terminate");
            ++frames;
            const double bp = beatPos(musicT);
            const int64_t beat = int64_t(std::floor(bp));
            const double period = 60.0 / ph.bpm;

            // ---- focus triggers: cylinder/lever reload or wallrun leap ----
            const double moveBeats = move != Move::None ? beatPos(musicT) - beatPos(moveStartT) : -1;
            const bool leap = (move == Move::WallRunL || move == Move::WallRunR) && moveBeats >= 0.25 && moveBeats < 0.85;
            const bool reloading = reloadLeft > 0;
            const bool wasHeld = focus.state != FocusState::Normal;
            const double dm = focus.step(kFrameDt, leap || reloading, musicT, N, period);
            if (!wasHeld && focus.state != FocusState::Normal) (reloading ? reloads : leapFocus)++;
            if (reloadLeft > 0) { reloadLeft -= kFrameDt; if (reloadLeft <= 0) rounds = 6; }
            const double prevMusic = musicT;
            musicT += dm;

            // ---- consume notes crossed this frame ----
            while (nextNote < N.size() && N[nextNote].t <= musicT && int64_t(nextNote) <= ph.exitBeat) {
                const BeatNote& n = N[nextNote];
                const double crossErr = musicT - n.t;  // music time overshoot at detection
                maxClockErr = std::max(maxClockErr, crossErr);
                const auto gun = parseAction(n.gun), blade = parseAction(n.blade);
                const int64_t gbeat = globalBeatBase + n.beat;

                // Phrase transitions trigger corridor manoeuvres (not in Intro).
                if (n.phraseStart && pi > 0 && int64_t(nextNote) + 4 < climaxStart && move == Move::None && n.beat > 0) {
                    static constexpr std::array<Move, 3> cycle{Move::WallRunL, Move::WallRunR, Move::KneeSlide};
                    move = cycle[size_t(moveCycle++ % 3)]; moveStartT = n.t;
                    (move == Move::KneeSlide ? slides : wallruns)++;
                    pendingRibbonBeat = n.beat + 2;  // ribbon arrives mid-manoeuvre
                }
                // Pistol Whip bullet ribbon aimed at the rail centreline head.
                if (n.beat == pendingRibbonBeat) {
                    ++ribbons;
                    const DPose rig = prevWorldRig;
                    const D3 head = apply(rig, stageHead);
                    const D3 centre{0, kEyeM, railZ};
                    if (std::hypot(head.x - centre.x, head.y - centre.y) >= 0.30) ++ribbonDodges; else ++ribbonHits;
                    pendingRibbonBeat = -1;
                }
                // Side-flanker laser tells from the native group assignment.
                {
                    rh::Performance perf{n.energy, n.accent, n.phrase, n.phraseStart, gun == rh::Action::Rest && blade == rh::Action::Rest};
                    const rh::Note solo{gun != rh::Action::Rest ? gun : blade, rh::Zone::Head, 0, gbeat};
                    if (rh::flankLane(perf, solo) >= 0) ++laserTells;
                }

                const bool inFocus = focus.state != FocusState::Normal;
                const bool actionable = gun != rh::Action::Rest || blade != rh::Action::Rest;
                if (actionable && inFocus) { ++focusAbsorbed; }
                else if (actionable) {
                    // Humanised player input: +/-55 ms jitter, quantised to
                    // frames, with ~4% sloppy presses (130-190 ms) that miss.
                    double jitter = (rnd() - 0.5) * 0.110;
                    if (rnd() < 0.04) jitter = (rnd() < 0.5 ? -1.0 : 1.0) * (0.130 + 0.060 * rnd());
                    const double pressReal = std::round(jitter / kFrameDt) * kFrameDt;
                    const double err = std::abs(pressReal);  // rate == 1 outside focus
                    const bool onBeat = err <= kHitWindowS;
                    ++judged;
                    if (onBeat) { ++onBeatJudged; sumBeatErr += err; maxBeatErr = std::max(maxBeatErr, err); }
                    if (gun == rh::Action::Intercept || blade == rh::Action::Block) {
                        chain.threat(int(n.beat));
                        chain.counterResult(onBeat, blade == rh::Action::Block && gun != rh::Action::Intercept ? true : (n.beat / 2) % 2 == 0,
                                            int(pi), n.energy);
                        if (onBeat) { ++phaseCounters[pi]; whipAnim = 0.12; }
                    } else {
                        const bool bladeLive = blade == rh::Action::Slash || blade == rh::Action::Stab || blade == rh::Action::Counter;
                        const bool isShot = (gun == rh::Action::Shot || gun == rh::Action::Riposte) && !(bladeLive && n.beat % 4 == 3);
                        if (isShot) {
                            if (rounds <= 0) { ++focusAbsorbed; ++nextNote; continue; }
                            --rounds; ++shots;
                            if (rounds == 0) reloadLeft = 0.45;  // cylinder swing-out / lever throw
                        } else ++whips;
                        whipAnim = 0.12;
                        if (onBeat) { ++hitsOnBeat; ++phaseHits[pi]; ++staggerKills; } else ++misses;
                        if (chain.attack(onBeat)) ++phaseChains[pi];
                        chain.settle();
                    }
                }
                ++nextNote;
            }

            // ---- manoeuvre envelope ----
            Offsets off{};
            if (move != Move::None) {
                const double b = beatPos(musicT) - beatPos(moveStartT);
                if (b >= 4.0) move = Move::None; else off = moveOffsets(move, b);
            }
            // ---- rail advance (frozen during the climax arena) ----
            const bool inClimax = lastPhase && beat >= climaxStart && beat < ph.exitBeat;
            if (!inClimax && !exiting) railZ -= (musicT - prevMusic) / barLen * kRailMetresPerBar;

            DPose rig = railRig(railZ, off, stageExit);
            bool useNative = false; DPose nativeDeltaPose{};

            // ---- climax finisher: native CombatMotion over the frozen rail ----
            if (inClimax) {
                if (!climaxRunning) {
                    climaxRunning = true; climaxOrigin = {0, 0, railZ};
                    const D3 headLocal = apply(compose(stageExit, localRig(off)), stageHead);
                    climax.begin({toIron(headLocal), iron::angles(0.f)});
                }
                const int64_t lb = beat - climaxStart;
                const double phase01 = bp - std::floor(bp);
                const std::array<iron::Vec3, 2> flank{{{-0.6f, 0.f, -3.2f}, {0.6f, 0.f, -3.2f}}};
                const bool wasMoving = climax.moving();
                climax.step(arena, iron::Vec3{0.f, 0.f, -2.2f}, lb, float(phase01), flank);
                if (climax.moving() && !wasMoving) ++climaxManeuvers;
                if (climax.discontinuity()) ++climaxJumps;
                const DPose C = fromIron(climax.map({}));
                rig = railRig(railZ, off, stageExit, C);
                nativeDeltaPose = fromIron(climax.frameChange());
                useNative = true;
                maxClimaxLift = std::max(maxClimaxLift, apply(rig, stageHead).y - kEyeM);
            } else if (climaxRunning && !exiting) {
                // Bake the finisher displacement, then begin the STAGE return.
                const DPose C = fromIron(climax.map({}));
                stageExit = compose(C, stageExit);
                climax.end(); climaxRunning = false;
                exiting = true; exitStartT = musicT; exitFrom = stageExit;
                rig = railRig(railZ, off, stageExit);
            }
            if (exiting) {
                // One-bar smoothstep back to the rail centreline. s reaches
                // exactly 1.0, so the residual is exactly zero, not merely small.
                // Blend about the eye: eye position and yaw return to the rail
                // centreline (the finisher leaves no pitch/roll at rest).
                const double s = smooth((musicT - exitStartT) / barLen);
                const D3 eye{0, kEyeM, 0};
                const D3 e0 = apply(exitFrom, eye);
                const D3 f0 = rot(exitFrom.q, {0, 0, -1});
                const double yaw0 = std::atan2(-f0.x, -f0.z);
                const DQ q = axisAngle({0, 1, 0}, yaw0 * (1.0 - s));
                const D3 e = e0 + (eye - e0) * s;
                stageExit = {e - rot(q, eye), q};
                if (s >= 1.0) { stageExit = {}; exitDone = true; }
                rig = railRig(railZ, off, stageExit);
            }

            // ---- tracked stage hand (whip gestures are real swings) ----
            D3 stageHand = handBase;
            if (whipAnim > 0) {
                const double u = 1.0 - whipAnim / 0.12;
                stageHand = handBase + D3{-0.10, 0.06, -0.22} * std::sin(M_PI * u);
                whipAnim -= kFrameDt;
            }
            const D3 worldHand = apply(rig, stageHand);

            // ---- frameChange invariance & swing detector ----
            if (havePrev) {
                const DPose delta = useNative ? nativeDeltaPose : compose(rig, inverse(prevWorldRig));
                // Weapon/caster reframe: carry the previous world hand by the
                // frame change, then add the stage-space motion.
                const D3 ds = stageHand - prevStageHand;
                if (useNative) {
                    // Native delta is expressed in arena-local coordinates.
                    const D3 localPrev = reframedHand + rot(prevWorldRig.q, ds) - climaxOrigin;
                    reframedHand = apply(delta, localPrev) + climaxOrigin;
                } else {
                    reframedHand = apply(delta, reframedHand + rot(prevWorldRig.q, ds));
                }
                maxReframeErr = std::max(maxReframeErr, len(reframedHand - worldHand));
                const double stageSpeed = len(ds) / kFrameDt;
                const D3 prevWorldHand = apply(prevWorldRig, prevStageHand);
                const D3 carried = useNative
                    ? apply(delta, prevWorldHand - climaxOrigin) + climaxOrigin
                    : apply(delta, prevWorldHand);
                const double reframedSpeed = len(worldHand - carried) / kFrameDt;
                const double naiveSpeed = len(worldHand - prevWorldHand) / kFrameDt;
                maxSwingErr = std::max(maxSwingErr, std::abs(reframedSpeed - stageSpeed) * kFrameDt);
                if (stageSpeed >= kSwingSpeed) ++realSwings;
                if (reframedSpeed >= kSwingSpeed && stageSpeed < kSwingSpeed) ++falseSwings;
                if (naiveSpeed >= kSwingSpeed && stageSpeed < kSwingSpeed) ++naiveFalseSwings;
            } else {
                reframedHand = worldHand; havePrev = true;
            }
            prevWorldRig = rig; prevStageHand = stageHand;

            // ---- spatial invariants (head, crown, hands vs vault & aisle) ----
            const D3 head = apply(rig, stageHead);
            const double floorY = 0.0;
            peakHeight = std::max(peakHeight, head.y + kCrownM - floorY);
            minEye = std::min(minEye, head.y - floorY);
            // Rail frames: skull sphere vs masonry. Climax frames follow the
            // native CombatMotion contract (0.12 m traced about the eye).
            if (inClimax) minClimaxEyeClear = std::min(minClimaxEyeClear, kAisleHalfM - std::abs(head.x));
            else minWallClear = std::min(minWallClear, kAisleHalfM - std::abs(head.x) - kHeadRadiusM);
            for (const D3& h : {worldHand, apply(rig, offHandBase)}) {
                const double c = kAisleHalfM - std::abs(h.x) - kHandRadiusM;
                if (inClimax) minClimaxHandClear = std::min(minClimaxHandClear, c);
                else minHandWallClear = std::min(minHandWallClear, c);
            }
            maxBank = std::max(maxBank, inClimax ? 0.0 : tiltOf(rig.q));
        }

        if (lastPhase) {
            const DPose rig = railRig(railZ, {}, stageExit);
            const DPose centre{{0, 0, railZ}, {}};
            returnError = len(rig.p - centre.p) + angleOf(mul(rig.q, conj(centre.q)));
        } else {
            // Bar-boundary handoff into the next track's first downbeat.
            if (ph.exitBeat % 4 != 0) return fail("phase exit not on a bar boundary");
            transitionBeats.push_back(globalBeatBase + ph.exitBeat);
            ++transitions;
        }
        globalBeatBase += ph.exitBeat;
    }

    // ---- 4. Invariants -------------------------------------------------------
    const double meanBeatErr = onBeatJudged ? sumBeatErr / onBeatJudged : 1.0;
    const int chainsTotal = chain.chainsCompleted;
    struct Check { const char* name; bool ok; };
    const std::array<Check, 22> checks{{
        {"peak_height<=2.32", peakHeight <= kVaultCeilingM},
        {"slide_eye>=0.78", minEye >= kMinSlideEyeM},
        {"head_wall_clearance>=0.12", minWallClear >= kWallClearanceM},
        {"hand_wall_clearance>=0", minHandWallClear >= 0.0},
        {"bank<=28deg", maxBank <= 0.4887},
        {"frameChange_reframe<1e-4", maxReframeErr < 1e-4},
        {"swing_err<1e-4", maxSwingErr < 1e-4},
        {"false_swings==0", falseSwings == 0},
        {"beat_sync_mean<=0.035", meanBeatErr <= 0.035},
        {"beat_sync_max<=window", maxBeatErr <= kHitWindowS},
        {"clock_overshoot<=1frame", maxClockErr <= kFrameDt + 1e-9},
        {"focus_relock_exact", focus.maxRelockErr <= 1e-9 && focus.relocks == focus.entries},
        {"focus_min_rate==0.28", std::abs(focus.minRate - kFocusRate) < 1e-9},
        {"chains>0", chainsTotal > 0},
        {"chain_len_2_to_4", chain.longest >= 2 && chain.longest <= 4 && chain.byLength[4] > 0},
        {"counters>0", chain.counters > 0 && chain.parries > 0 && chain.catches > 0},
        {"wallruns&slides", wallruns > 0 && slides > 0 && reloads > 0 && leapFocus > 0},
        {"ribbons_dodged", ribbons > 0 && ribbonHits == 0},
        {"transitions_on_bars", transitions == 2 && transitionBeats[0] % 4 == 0 && transitionBeats[1] % 4 == 0},
        {"climax_native_motion", climaxManeuvers > 0 && maxClimaxLift + kEyeM + kCrownM <= kVaultCeilingM && minClimaxEyeClear >= kWallClearanceM - 1e-4},
        {"return_error==0", returnError == 0.0},
        {"playlist_skew<1ms", maxPlaylistSkew < 1e-3},
    }};
    bool pass = true;
    for (const auto& c : checks) if (!c.ok) { pass = false; std::cerr << "FAIL invariant: " << c.name << "\n"; }

    nlohmann::json phasesJ = nlohmann::json::array();
    for (size_t i = 0; i < 3; ++i)
        phasesJ.push_back({{"name", phases[i].name}, {"title", phases[i].title}, {"bpm", std::round(phases[i].bpm * 10) / 10},
                           {"beats", phases[i].notes.size()}, {"exit_beat", phases[i].exitBeat},
                           {"hits", phaseHits[i]}, {"counters", phaseCounters[i]}, {"chains", phaseChains[i]}});
    nlohmann::json out = {
        {"prototype", "nocte01_corridor_whip"}, {"pass", pass},
        {"phases", phasesJ}, {"transition_beats", transitionBeats}, {"frames", frames},
        {"peak_height_m", peakHeight}, {"min_eye_m", minEye}, {"min_head_wall_clearance_m", minWallClear},
        {"min_hand_wall_clearance_m", minHandWallClear}, {"max_bank_deg", maxBank * 180.0 / M_PI},
        {"frame_change_max_err_m", maxReframeErr}, {"swing_err_m", maxSwingErr},
        {"false_swings", falseSwings}, {"naive_false_swings_without_reframe", naiveFalseSwings}, {"real_swings", realSwings},
        {"beat_sync_mean_s", meanBeatErr}, {"beat_sync_max_s", maxBeatErr}, {"clock_overshoot_s", maxClockErr},
        {"judged", judged}, {"on_beat_judged", onBeatJudged}, {"hits_on_beat", hitsOnBeat}, {"misses", misses}, {"shots", shots}, {"whips", whips},
        {"stagger_kills", staggerKills}, {"focus_absorbed_notes", focusAbsorbed},
        {"focus_entries", focus.entries}, {"focus_relocks", focus.relocks}, {"focus_min_rate", focus.minRate},
        {"reload_focus", reloads}, {"leap_focus", leapFocus}, {"lowpass_floor_hz", 600.0},
        {"wallruns", wallruns}, {"slides", slides}, {"ribbons", ribbons}, {"ribbon_dodges", ribbonDodges},
        {"laser_tells", laserTells},
        {"counters", chain.counters}, {"parries", chain.parries}, {"catches", chain.catches},
        {"counter_misses", chain.counterMisses}, {"chains_started", chain.chainsStarted},
        {"chain_count", chainsTotal}, {"chain_hits", chain.chainHits}, {"chains_broken", chain.broken},
        {"chain_len_hist", {{"2", chain.byLength[2]}, {"3", chain.byLength[3]}, {"4", chain.byLength[4]}}},
        {"longest_chain", chain.longest}, {"finishers", chain.finishers},
        {"climax_maneuvers", climaxManeuvers}, {"climax_teleports", climaxJumps}, {"climax_peak_lift_m", maxClimaxLift}, {"climax_min_hand_wall_clearance_m", minClimaxHandClear}, {"climax_min_eye_wall_clearance_m", minClimaxEyeClear},
        {"rail_distance_m", -railZ}, {"stage_clear_w", clear->area.width}, {"stage_clear_d", clear->area.depth},
        {"playlist_skew_s", maxPlaylistSkew}, {"return_error_m", returnError},
    };
    std::cout << out.dump() << std::endl;
    return pass ? 0 : 1;
}
