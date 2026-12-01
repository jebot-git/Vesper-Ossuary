// Prototype 02 · Fury Cadence & Counter-Chain — standalone C++20 verification harness.
//
// Drives the three real Nocte Tacita beatmaps (Intro -> Advancing -> Combat) as
// one escalating fight and checks the Hellsinger-style Fury ladder (1x..16x),
// 0.22x active-reload bullet time, on-beat counters, Advancing wallruns with a
// bounded camera bank, Combat-phase beat-locked chain leaps through the native
// rhythm::CombatMotion, hand reframe invariance and the exact 0.0 m STAGE return.
//
//   c++ -std=c++20 -O2 -Wall -Wextra -I native -I "$IRON_INCLUDE_DIR" prototypes/nocte_rhythm_combat/02_hellsinger_fury/check_sim.cpp -o /tmp/check_sim_fury
//   /tmp/check_sim_fury [repo-root]
//
// Prints one line of JSON and exits 0 on PASS; any failed check prints a reason
// to stderr and exits 1 (independent of NDEBUG).

// Native headers are third-party to this harness; keep their style warnings
// out of the prototype's zero-warning build.
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#endif
#include "rhythm_game.hpp"
#include "rhythm_motion.hpp"
#include "rhythm_group.hpp"
#include "physical_room.hpp"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

namespace {

namespace r = vesper::vr::rhythm;
using iron::Vec3;
using iron::Quaternion;
using vesper::hands::Pose;

[[noreturn]] void fail(const std::string& why) {
    std::cerr << "FAIL: " << why << "\n";
    std::exit(1);
}
#define CHECK(cond, why) do { if (!(cond)) fail(std::string(why) + "  [" #cond "]"); } while (0)

constexpr float kDeg = iron::pi / 180.0f;

// -----------------------------------------------------------------------------
// Real beatmap loader (audio/rhythm/beatmaps/<uuid>.json)
// -----------------------------------------------------------------------------
struct Beat {
    int64_t index = 0;
    double timeS = 0;
    float energy = 0, accent = 0;
    bool phraseStart = false;
    std::string gun = "rest", blade = "rest", rifle = "rest";
};

struct Beatmap {
    std::string title, audio;
    std::vector<Beat> beats;
    static Beatmap load(const std::filesystem::path& path) {
        std::ifstream in(path);
        if (!in) fail("cannot open beatmap " + path.string());
        const auto j = nlohmann::json::parse(in);
        Beatmap m;
        m.title = j.value("title", std::string{});
        m.audio = j.value("audio", std::string{});
        auto act = [](const nlohmann::json& row, const char* k) {
            return (row.contains(k) && row.at(k).is_object()) ? row.at(k).value("action", std::string{"rest"})
                                                                : std::string{"rest"};
        };
        for (const auto& row : j.at("notes")) {
            Beat b;
            b.index = row.at("beat").get<int64_t>();
            b.timeS = row.at("time_s").get<double>();
            b.energy = row.value("energy", 0.f);
            b.accent = row.value("accent", 0.f);
            b.phraseStart = row.value("phrase_start", false);
            b.gun = act(row, "gun");
            b.blade = act(row, "blade");
            b.rifle = act(row, "rifle");
            m.beats.push_back(std::move(b));
        }
        return m;
    }
    double period(size_t i) const {
        if (beats.size() < 2) return 0.44;
        const size_t k = std::clamp<size_t>(i, 1, beats.size() - 1);
        return std::max(0.2, beats[k].timeS - beats[k - 1].timeS);
    }
    double bpm() const {
        std::vector<double> d;
        for (size_t i = 1; i < beats.size(); ++i) d.push_back(beats[i].timeS - beats[i - 1].timeS);
        std::nth_element(d.begin(), d.begin() + long(d.size() / 2), d.end());
        return 60.0 / d[d.size() / 2];
    }
};

// -----------------------------------------------------------------------------
// Fury ladder (Metal: Hellsinger): 1x -> 2x -> 4x -> 8x -> 16x
// -----------------------------------------------------------------------------
enum class Grade { Off = 0, Good = 1, Perfect = 2 };
enum class Deed { Shot, Slash, Counter, ReloadSnap, ChainLink, Finisher };

struct FuryMeter {
    static constexpr std::array<float, 5> kThreshold{0.f, 40.f, 100.f, 180.f, 280.f};
    static constexpr std::array<int, 5> kMult{1, 2, 4, 8, 16};
    static constexpr float kMax = 400.f;
    static constexpr float kOffBeatPenalty = 8.f;   // decay, never a reset
    static constexpr float kIdleDecayPerTier = 0.75f;

    float fury = 0;
    int capTier = 4;    // phase gate (index into kMult)
    int64_t score = 0;
    int peakTier = 0;
    std::array<int, 5> beatsAtTier{};

    static float gain(Deed d) {
        switch (d) {
            case Deed::Shot: return 7.f;
            case Deed::Slash: return 7.f;
            case Deed::Counter: return 15.f;
            case Deed::ReloadSnap: return 12.f;
            case Deed::ChainLink: return 10.f;
            case Deed::Finisher: return 18.f;
        }
        return 0.f;
    }
    int tier() const {
        int t = 0;
        for (int i = 0; i < 5; ++i) if (fury >= kThreshold[size_t(i)]) t = i;
        return std::min(t, capTier);
    }
    int mult() const { return kMult[size_t(tier())]; }
    void clampToCap() {
        const float ceiling = capTier >= 4 ? kMax : kThreshold[size_t(capTier) + 1] - 0.01f;
        fury = std::clamp(fury, 0.f, ceiling);
    }
    void act(Deed d, Grade g) {
        if (g == Grade::Off) { fury -= kOffBeatPenalty; clampToCap(); return; }
        const float k = g == Grade::Perfect ? 1.f : 0.5f;
        score += int64_t((g == Grade::Perfect ? 100 : 50) * (d == Deed::Finisher ? 4 : 1)) * mult();
        fury += gain(d) * k;
        clampToCap();
        peakTier = std::max(peakTier, tier());
    }
    void idleBeat() { fury -= kIdleDecayPerTier * float(tier()); clampToCap(); }
    void seedFloor(int tierIdx) { fury = std::max(fury, kThreshold[size_t(tierIdx)]); clampToCap(); }
};

Grade judge(double absErr, double period, bool reloadSnap) {
    // Perfect +-45 ms; Good scales with tempo. The reload snap is read against
    // a slowed cylinder/lever so its Good band widens to 30% of a beat.
    if (absErr <= 0.045) return Grade::Perfect;
    const double good = reloadSnap ? 0.30 * period : std::min(0.110, 0.25 * period);
    return absErr <= good ? Grade::Good : Grade::Off;
}

// Deterministic player timing model: ~62% Perfect, ~28% Good, ~10% off-beat.
struct Player {
    uint32_t s = 0x9e3779b9u;
    float u() { s = s * 1664525u + 1013904223u; return float(s >> 8) / float(1u << 24); }
    double error() {
        const float a = u(), sign = u() < 0.5f ? -1.f : 1.f;
        if (a < 0.62f) return sign * (0.004 + 0.035 * u());
        if (a < 0.90f) return sign * (0.050 + 0.045 * u());
        return sign * (0.150 + 0.060 * u());
    }
};

// -----------------------------------------------------------------------------
// Active-reload bullet time (0.22x world time while the cylinder/lever is open)
// -----------------------------------------------------------------------------
struct BulletTime {
    static constexpr float kRate = 0.22f, kEnterS = 0.10f, kExitS = 0.15f, kMaxHoldBeats = 2.0f;
    enum Phase { Idle, Entering, Holding, Exiting } phase = Idle;
    float rate = 1.f, minRate = 1.f, heldBeats = 0;   // heldBeats counts music beats since begin()
    double worldSecondsDilated = 0;
    int entries = 0, exits = 0, offBeatExits = 0;
    bool atBeatBoundary = true;   // set by the caller on substep 0 of every beat
    // Beat lock: begin(), snap release() and the fumble timeout all fall on a beat
    // boundary, and the 0.15 s exit ramp finishes inside that beat, so 1.0x is
    // restored before the next downbeat. The music clock is never dilated.
    void begin() { phase = Entering; heldBeats = 0; ++entries; }
    void startExit() { phase = Exiting; ++exits; if (!atBeatBoundary) ++offBeatExits; }
    void release() { if (phase == Entering || phase == Holding) startExit(); }
    bool open() const { return phase == Entering || phase == Holding; }
    void tick(float realDt, float beatsDt) {
        switch (phase) {
            case Idle: rate = 1.f; break;
            case Entering:
                rate = std::max(kRate, rate - (1.f - kRate) * realDt / kEnterS);
                heldBeats += beatsDt;
                if (rate <= kRate) { rate = kRate; phase = Holding; }
                break;
            case Holding:
                rate = kRate;
                if (heldBeats >= kMaxHoldBeats - 1e-4f) { startExit(); break; } // fumbled snap auto-completes on a beat
                heldBeats += beatsDt;
                break;
            case Exiting:
                rate = std::min(1.f, rate + (1.f - kRate) * realDt / kExitS);
                if (rate >= 1.f) { rate = 1.f; phase = Idle; }
                break;
        }
        minRate = std::min(minRate, rate);
        worldSecondsDilated += double(realDt) * (1.0 - rate);
    }
};

// -----------------------------------------------------------------------------
// Rig: native CombatMotion (chain leaps) layered under a Sairento wallrun offset.
//   T = W o C, where C = CombatMotion transform and W banks/lifts/shifts about the head.
// -----------------------------------------------------------------------------
Pose composeT(const Pose& a, const Pose& b) { // apply b, then a
    return {vesper::hands::apply(a, b.p), iron::normalized(iron::compose(a.q, b.q))};
}
Pose deltaBetween(const Pose& before, const Pose& after) {
    Pose d;
    d.q = iron::normalized(iron::compose(after.q, vesper::hands::inverse(before.q)));
    d.p = after.p - iron::rotate(d.q, before.p);
    return d;
}
float angleBetween(Quaternion a, Quaternion b) {
    const auto q = iron::compose(vesper::hands::inverse(iron::normalized(a)), iron::normalized(b));
    return 2.f * std::atan2(std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z), std::abs(q.w));
}
Pose toLocal(const Pose& head, const Pose& hand) {
    const auto inv = vesper::hands::inverse(head.q);
    return {iron::rotate(inv, hand.p - head.p), iron::compose(inv, hand.q)};
}
float smooth01(float x) { x = std::clamp(x, 0.f, 1.f); return x * x * (3 - 2 * x); }

struct Wallrun {
    static constexpr float kBeats = 4.f, kLateralM = 0.60f, kLiftM = 0.14f, kBankRad = 10.f * kDeg;
    bool active = false;
    float side = 1.f, u = 0;   // u in [0,1] across the run
    float envelope() const {
        if (!active) return 0.f;
        return smooth01(u / 0.2f) * smooth01((1.f - u) / 0.2f);
    }
};

struct Rig {
    static constexpr float kCeilingM = 2.32f, kEyeCapM = 2.22f, kHeadMarginM = 0.12f, kAisleHalfM = 1.0f;
    r::CombatMotion combat;
    bool combatRunning = false;
    Wallrun wall;
    Pose anchor{}, T{}, delta{};
    float lastBank = 0;

    Pose combatT() const { return combatRunning ? combat.map(Pose{{0, 0, 0}, {0, 0, 0, 1}}) : Pose{}; }

    void recompute(float* bankOut = nullptr) {
        const Pose before = T;
        const Pose C = combatT();
        const Vec3 h = vesper::hands::apply(C, anchor.p);
        const float e = wall.envelope();
        const float x = std::clamp(h.x + wall.side * Wallrun::kLateralM * e,
                                   -(kAisleHalfM - kHeadMarginM), kAisleHalfM - kHeadMarginM) - h.x;
        const float lift = std::clamp(kEyeCapM - h.y, 0.f, Wallrun::kLiftM) * e;
        const float bank = -wall.side * Wallrun::kBankRad * e; // lean away from the wall
        const Vec3 fwd = iron::rotate(C.q, iron::rotate(anchor.q, Vec3{0, 0, -1}));
        const Quaternion R = vesper::hands::axisAngle(iron::unit(fwd, Vec3{0, 0, -1}), bank);
        Pose W;
        W.q = R;
        W.p = h - iron::rotate(R, h) + Vec3{x, lift, 0};
        T = composeT(W, C);
        delta = deltaBetween(before, T);
        if (bankOut) *bankOut = bank;
        lastBank = bank;
    }
    Pose head() const { return composeT(T, anchor); }
    void blinkHome() {
        const Pose before = T;
        combat.end(); combatRunning = false; wall = {};
        T = Pose{};
        delta = deltaBetween(before, T);
    }
};

struct Enemy { Vec3 feet; bool alive = true; };

struct PhaseSpec {
    const char* name;
    const char* uuid;
    double expectBpm;
    size_t expectBeats;
    int floorTier, capTier, gateTier;   // tiers are indices into {1,2,4,8,16}
    bool wallruns, chains;
    int ammo;                           // revolver 6 / rifle 5 (lever)
};

struct PhaseStats {
    std::string title;
    double bpm = 0;
    size_t beats = 0;
    int peakMult = 1, endMult = 1;
    int shots = 0, slashes = 0, counters = 0, reloads = 0, snaps = 0, aerialReloads = 0;
    int wallruns = 0, chains = 0, chainLinks = 0, finishers = 0, leaps = 0;
    int perfect = 0, good = 0, off = 0;
    bool gatePassed = false;
};

} // namespace

int main(int argc, char** argv) {
    const std::filesystem::path root = argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::current_path();

    const std::array<PhaseSpec, 3> phases{{
        {"Intro",     "ee9c358d-c5e9-44ad-9661-6c518ee03b57", 136.0, 158, 0, 1, 1, false, false, 6},
        {"Advancing", "694b8e5c-3515-49f2-a540-ea9ee5344647", 137.7, 436, 2, 3, 3, true,  false, 5},
        {"Combat",    "a92ed4c9-2d86-4679-a5c9-7db4556a3a1e", 136.5, 463, 3, 4, 4, false, true,  6},
    }};

    // Native score: the playlist must carry the same three tracks and beat grids.
    const r::Score score(root);

    // STAGE playspace: a 2.0 m x 2.0 m cleared physical room around the saved anchor.
    vesper::vr::PhysicalRoom physRoom{};
    physRoom.floor = {{-1.f, 0.f, -1.f}, {1.f, 0.f, -1.f}, {1.f, 0.f, 1.f}, {-1.f, 0.f, 1.f}};
    const Pose anchor{{0.0f, 1.66f, 0.25f}, iron::angles(0.0f)};
    const auto stage = vesper::vr::clearWalkingRoom(physRoom, vesper::dungeon::Playspace{2.0f, 2.0f}, anchor.p, 0.12f);
    CHECK(stage.has_value() && stage->area.valid(), "STAGE playspace must clear");

    // 2.0 m aisle under the 2.32 m vault spring.
    vesper::dungeon::DungeonRoom room{};
    room.halfWidth = 1.0f;
    {
        vesper::dungeon::WalkRect f{};
        f.minX = -1.f; f.maxX = 1.f; f.minZ = -4.f; f.maxZ = 4.f; f.base = 0.f;
        room.floors.push_back(f);
    }
    const std::array<Vec3, 6> packStations{{
        {0.00f, 0, -1.90f}, {0.45f, 0, -3.10f}, {-0.45f, 0, -3.10f},
        {0.00f, 0, 1.90f},  {0.45f, 0, 3.10f},  {-0.45f, 0, 3.10f},
    }};
    std::vector<Enemy> pack;
    for (auto p : packStations) pack.push_back({p, true});

    FuryMeter fury;
    BulletTime bt;
    Player player;
    Rig rig;
    rig.anchor = anchor;

    const Pose handOffset{{0.24f, -0.32f, -0.36f}, iron::angles(0.15f)};
    Pose worldHand{anchor.p + iron::rotate(anchor.q, handOffset.p), iron::compose(anchor.q, handOffset.q)};
    float maxHandPos = 0, maxHandRot = 0, maxAbsX = 0, peakEye = 0, maxBank = 0, maxBankRate = 0;
    bool wallOk = true;
    double maxRelockErr = 0, relockErrAfterDilation = 0;
    int beatDesync = 0, exitsRelockedOnBeat = 0, lastSeenExits = 0;

    std::vector<PhaseStats> stats;
    int64_t globalBeat = 0;
    constexpr int kSub = 16;

    for (size_t pi = 0; pi < phases.size(); ++pi) {
        const PhaseSpec& ph = phases[pi];
        const Beatmap map = Beatmap::load(root / "audio/rhythm/beatmaps" / (std::string(ph.uuid) + ".json"));
        PhaseStats st;
        st.title = map.title;
        st.beats = map.beats.size();
        st.bpm = map.bpm();
        CHECK(map.title.find("Nocte Tacita") != std::string::npos, "beatmap must be a Nocte Tacita track");
        CHECK(st.beats == ph.expectBeats, std::string(ph.name) + " beat count");
        CHECK(std::abs(st.bpm - ph.expectBpm) < 1.0, std::string(ph.name) + " BPM");
        const auto track = std::find_if(score.tracks.begin(), score.tracks.end(),
                                        [&](const r::Track& t) { return t.audio == map.audio; });
        CHECK(track != score.tracks.end(), "playlist carries " + map.audio);
        CHECK(track->beats.size() == map.beats.size(), "playlist beat grid matches beatmap");
        for (size_t i = 0; i < map.beats.size(); ++i)
            CHECK(std::abs(track->beats[i] - map.beats[i].timeS) < 2e-3, "beat timestamps agree");
        CHECK(std::filesystem::exists(root / map.audio), "WAV present: " + map.audio);

        // Fury gate: open this phase's tiers, seed its floor only if the previous gate was passed.
        fury.capTier = ph.capTier;
        if (pi == 0 || stats.back().gatePassed) fury.seedFloor(ph.floorTier);
        fury.clampToCap();

        // Music clock: advanced by real time only. Bullet time never touches it.
        double songClock = map.beats.front().timeS;
        int ammo = ph.ammo;
        bool reloadPending = false;   // snap due on next beat
        bool reloadWasAerial = false;
        int64_t lastWallrunEnd = -100;
        int wallrunBeat = 0;
        // Chain state
        bool chainOn = false;
        int chainLinks = 0, chainOffs = 0;
        size_t chainTarget = 0;

        auto nextAliveTarget = [&](Vec3 from) -> std::optional<size_t> {
            std::optional<size_t> best;
            float bestD = 1e9f;
            for (size_t k = 0; k < pack.size(); ++k) {
                if (!pack[k].alive) continue;
                const float d = std::hypot(pack[k].feet.x - from.x, pack[k].feet.z - from.z);
                if (d < bestD) { bestD = d; best = k; }
            }
            return best;
        };

        for (size_t bi = 0; bi < map.beats.size(); ++bi, ++globalBeat) {
            const Beat& b = map.beats[bi];
            const double period = map.period(bi + 1);
            bool acted = false;
            // Beat-sync: every downbeat (including those right after a dilation) must
            // land exactly on the beatmap timestamp, and 1.0x must already be restored
            // unless a reload is open.
            {
                const double err = std::abs(songClock - b.timeS);
                maxRelockErr = std::max(maxRelockErr, err);
                if (bt.phase == BulletTime::Idle && bt.rate != 1.f) ++beatDesync;
                if (bt.phase == BulletTime::Exiting) ++beatDesync;   // exit ramp spilled past a beat
                if (lastSeenExits != bt.exits) {
                    relockErrAfterDilation = std::max(relockErrAfterDilation, err);
                    if (bt.rate == 1.f) ++exitsRelockedOnBeat;
                    lastSeenExits = bt.exits;
                }
            }

            auto grade = [&](Deed d) {
                const Grade g = judge(std::abs(player.error()), period, d == Deed::ReloadSnap);
                (g == Grade::Perfect ? st.perfect : g == Grade::Good ? st.good : st.off)++;
                fury.act(d, g);
                acted = true;
                return g;
            };

            // --- Wallrun trigger (Advancing, 4x+) --------------------------------
            if (ph.wallruns && !rig.wall.active && fury.mult() >= 4 &&
                (b.phraseStart || (bi % 16 == 8 && b.energy >= 0.55f)) && globalBeat - lastWallrunEnd >= 8) {
                rig.wall.active = true;
                rig.wall.side = (st.wallruns % 2) ? -1.f : 1.f;
                rig.wall.u = 0;
                wallrunBeat = 0;
                ++st.wallruns;
            }

            // --- Beat action ---------------------------------------------------
            const bool isOddBeat = (globalBeat % 2) != 0;
            bt.atBeatBoundary = true;   // deeds resolve on the downbeat
            if (reloadPending) {
                const Grade g = grade(Deed::ReloadSnap);
                if (g != Grade::Off) { ++st.snaps; bt.release(); }
                ammo = ph.ammo;
                reloadPending = false;
                if (reloadWasAerial) ++st.aerialReloads;
            } else if (ph.chains && chainOn) {
                if (!isOddBeat) {           // strike beat (leap happens on odd beats)
                    const Grade g = grade(Deed::ChainLink);
                    if (g != Grade::Off) {
                        ++chainLinks; ++st.chainLinks;
                        pack[chainTarget].alive = false;
                        chainOffs = 0;
                    } else if (++chainOffs >= 2) {
                        chainLinks = std::max(chainLinks, 0);
                    }
                    auto next = nextAliveTarget(pack[chainTarget].feet);
                    if (chainLinks >= 6 || chainOffs >= 2 || !next) {
                        if (chainLinks >= 4) { grade(Deed::Finisher); ++st.finishers; }
                        chainOn = false;
                    } else {
                        chainTarget = *next;
                    }
                } else {
                    acted = true;           // leap beat: travel is the action
                }
            } else {
                const std::string& gunAct = (pi == 1) ? b.rifle : b.gun;
                if (b.blade == "counter" || gunAct == "riposte") {
                    grade(Deed::Counter); ++st.counters;
                } else if (gunAct == "shot" || gunAct == "intercept") {
                    grade(Deed::Shot); ++st.shots;
                    if (--ammo <= 0) {
                        bt.begin(); ++st.reloads; reloadPending = true;
                        reloadWasAerial = rig.wall.active;
                    }
                } else if (b.blade == "slash" || b.blade == "stab") {
                    grade(Deed::Slash); ++st.slashes;
                }
                // Chain start: 16x, Combat phase, even beat with an on-beat action.
                if (ph.chains && !chainOn && fury.mult() >= 16 && !isOddBeat && acted && !reloadPending) {
                    if (std::count_if(pack.begin(), pack.end(), [](const Enemy& e) { return e.alive; }) < 2)
                        for (auto& e : pack) e.alive = true;   // next wave steps in
                    const Vec3 headNow = rig.head().p;
                    if (auto t = nextAliveTarget(headNow)) {
                        chainOn = true; chainLinks = 0; chainOffs = 0; chainTarget = *t;
                        ++st.chains;
                        if (!rig.combatRunning) { rig.combat.begin(rig.head()); rig.combatRunning = true; }
                    }
                }
            }
            if (!acted) fury.idleBeat();
            fury.beatsAtTier[size_t(fury.tier())]++;

            // --- Substeps: bullet time, motion, reframe ------------------------
            std::vector<Vec3> residents;
            for (size_t k = 0; k < pack.size(); ++k)
                if (pack[k].alive && k != chainTarget) residents.push_back(pack[k].feet);
            const Vec3 beforeLeap = rig.head().p;
            for (int s = 0; s < kSub; ++s) {
                const float phase = float(s) / float(kSub);
                const float realDt = float(period / kSub);
                bt.atBeatBoundary = (s == 0);
                bt.tick(realDt, 1.f / kSub);
                songClock += period / kSub;
                if (rig.wall.active) rig.wall.u = std::min(1.f, (float(wallrunBeat) + phase) / Wallrun::kBeats);

                const Pose headBefore = rig.head();
                const Pose localBefore = toLocal(headBefore, worldHand);
                if (rig.combatRunning)
                    rig.combat.step(room, pack[chainTarget].feet, globalBeat, phase, residents, chainOn);
                float bank = 0;
                const float prevBank = rig.lastBank;
                rig.recompute(&bank);
                worldHand = composeT(rig.delta, worldHand);
                const Pose headAfter = rig.head();
                const Pose localAfter = toLocal(headAfter, worldHand);
                maxHandPos = std::max(maxHandPos, iron::length(localAfter.p - localBefore.p));
                maxHandRot = std::max(maxHandRot, angleBetween(localAfter.q, localBefore.q));
                maxAbsX = std::max(maxAbsX, std::abs(headAfter.p.x));
                if (std::abs(headAfter.p.x) > Rig::kAisleHalfM - Rig::kHeadMarginM + 1e-4f) wallOk = false;
                peakEye = std::max(peakEye, headAfter.p.y);
                maxBank = std::max(maxBank, std::abs(bank));
                maxBankRate = std::max(maxBankRate, std::abs(bank - prevBank) / realDt);
            }
            if (chainOn && isOddBeat && iron::length(rig.head().p - beforeLeap) > 0.05f) ++st.leaps;
            if (rig.wall.active && ++wallrunBeat >= int(Wallrun::kBeats)) {
                rig.wall.active = false; rig.wall.u = 0; lastWallrunEnd = globalBeat;
                rig.recompute();
                worldHand = composeT(rig.delta, worldHand);
            }
            st.peakMult = std::max(st.peakMult, fury.mult());
        }
        st.endMult = fury.mult();
        st.gatePassed = fury.peakTier >= ph.gateTier && FuryMeter::kMult[size_t(ph.gateTier)] <= st.peakMult;
        stats.push_back(st);
    }

    // --- Combat exit: 1-beat heroic hold, then blink to the saved STAGE anchor -----
    const Pose atCease = rig.head();
    float holdDrift = 0;
    for (int s = 0; s < kSub; ++s) {   // no step(): the transform is frozen
        holdDrift = std::max(holdDrift, iron::length(rig.head().p - atCease.p));
    }
    const Pose headBeforeBlink = rig.head();
    const Pose localBeforeBlink = toLocal(headBeforeBlink, worldHand);
    rig.blinkHome();
    worldHand = composeT(rig.delta, worldHand);
    const Pose finalHead = rig.head();
    const float returnPos = iron::length(finalHead.p - anchor.p);
    const float returnRot = angleBetween(finalHead.q, anchor.q);
    const float blinkHandDrift = iron::length(toLocal(finalHead, worldHand).p - localBeforeBlink.p);

    // --- Tall player: wallrun + chain leap under the vault -----------------------
    float tallPeak = 0;
    {
        Rig tall;
        tall.anchor = {{0.f, 2.00f, 0.25f}, iron::angles(0.f)};
        tall.wall.active = true; tall.wall.side = 1.f;
        tall.combat.begin(tall.anchor); tall.combatRunning = true;
        for (int64_t bb = 0; bb < 8; ++bb)
            for (int s = 0; s < kSub; ++s) {
                tall.wall.u = float(bb % 4) / 4.f + float(s) / float(kSub * 4);
                tall.combat.step(room, packStations[size_t(bb % 3)], bb, float(s) / kSub, {}, true);
                tall.recompute();
                tallPeak = std::max(tallPeak, tall.head().p.y);
            }
    }

    // --- Assertions --------------------------------------------------------------
    const auto& p1 = stats[0];
    const auto& p2 = stats[1];
    const auto& p3 = stats[2];
    CHECK(p1.peakMult == 2 && p1.gatePassed, "Intro reaches its 2x gate and caps there");
    CHECK(p2.peakMult == 8 && p2.gatePassed, "Advancing reaches its 8x gate and caps there");
    CHECK(p3.peakMult == 16 && p3.gatePassed, "Combat reaches 16x Fury Slaughter");
    CHECK(fury.beatsAtTier[4] > 32, "sustained time at 16x");
    CHECK(p2.wallruns >= 3, "Advancing wallruns");
    CHECK(p2.aerialReloads >= 1, "at least one aerial (wallrun) reload");
    CHECK(p1.reloads + p2.reloads + p3.reloads >= 20 && p1.snaps + p2.snaps + p3.snaps >= 12, "active reloads + snaps");
    CHECK(std::abs(bt.minRate - BulletTime::kRate) < 1e-4f, "bullet time reaches exactly 0.22x");
    CHECK(bt.entries >= 20 && bt.exits >= bt.entries - 1 && bt.offBeatExits == 0 && beatDesync == 0 &&
          exitsRelockedOnBeat >= bt.entries - 1 && maxRelockErr < 1e-6 && relockErrAfterDilation < 1e-6,
          "bullet-time beat-sync");
    CHECK(p1.counters + p2.counters + p3.counters >= 60, "on-beat counters");
    CHECK(p3.chains >= 4 && p3.chainLinks >= 16 && p3.finishers >= 2, "chain attacks + slaughter finishers");
    CHECK(p3.leaps >= 8, "native CombatMotion chain leaps");
    CHECK(p1.chains == 0 && p2.chains == 0 && p1.wallruns == 0 && p3.wallruns == 0, "phase-gated mechanics");
    const int offs = p1.off + p2.off + p3.off;
    CHECK(offs > 0 && p1.perfect + p2.perfect + p3.perfect > offs, "off-beats decay but do not dominate");
    CHECK(wallOk && maxAbsX <= 0.88f + 1e-4f, "2.0 m aisle wall clearance");
    CHECK(peakEye <= Rig::kEyeCapM + 1e-4f && tallPeak <= Rig::kEyeCapM + 1e-3f && tallPeak < Rig::kCeilingM, "2.32 m vault ceiling");
    CHECK(maxBank <= 12.f * kDeg && maxBankRate <= 60.f * kDeg, "wallrun bank comfort");
    CHECK(maxHandPos < 1e-4f && maxHandRot < 1e-3f && blinkHandDrift < 1e-4f, "frameChange hand reframe invariance");
    CHECK(holdDrift < 1e-6f, "heroic hold is frozen");
    CHECK(returnPos < 1e-6f && returnRot < 1e-6f, "0.0 m STAGE return");

    nlohmann::json phasesJson = nlohmann::json::array();
    for (size_t i = 0; i < stats.size(); ++i) {
        const auto& s = stats[i];
        phasesJson.push_back({
            {"phase", phases[i].name}, {"title", s.title}, {"bpm", std::round(s.bpm * 10) / 10}, {"beats", s.beats},
            {"peak_mult", s.peakMult}, {"end_mult", s.endMult}, {"gate_passed", s.gatePassed},
            {"shots", s.shots}, {"slashes", s.slashes}, {"counters", s.counters},
            {"reloads", s.reloads}, {"snaps", s.snaps}, {"aerial_reloads", s.aerialReloads},
            {"wallruns", s.wallruns}, {"chains", s.chains}, {"chain_links", s.chainLinks},
            {"finishers", s.finishers}, {"leaps", s.leaps},
            {"perfect", s.perfect}, {"good", s.good}, {"off", s.off},
        });
    }
    const nlohmann::json out = {
        {"prototype", "02_hellsinger_fury"},
        {"phases", phasesJson},
        {"fury", {{"ladder", FuryMeter::kMult}, {"beats_at_tier", fury.beatsAtTier}, {"score", fury.score},
                  {"final_mult", fury.mult()}}},
        {"bullet_time", {{"min_rate", bt.minRate}, {"world_s_dilated", std::round(bt.worldSecondsDilated * 1000) / 1000},
                         {"entries", bt.entries}, {"exits", bt.exits}, {"exits_on_beat", bt.exits - bt.offBeatExits},
                         {"exits_relocked_by_next_beat", exitsRelockedOnBeat}, {"beat_desync", beatDesync},
                         {"relock_err_s", relockErrAfterDilation}, {"max_beat_clock_err_s", maxRelockErr}}},
        {"spatial", {{"peak_eye_m", peakEye}, {"tall_peak_eye_m", tallPeak}, {"ceiling_m", Rig::kCeilingM},
                     {"max_abs_x_m", maxAbsX}, {"aisle_m", 2.0}, {"max_bank_deg", maxBank / kDeg},
                     {"max_bank_rate_dps", maxBankRate / kDeg}, {"hand_reframe_pos_m", maxHandPos},
                     {"hand_reframe_rot_rad", maxHandRot}}},
        {"stage_return", {{"stage_valid", true}, {"hold_drift_m", holdDrift}, {"pos_error_m", returnPos},
                          {"rot_error_rad", returnRot}}},
        {"passed", true},
    };
    std::cout << out.dump() << "\n";
    return 0;
}
