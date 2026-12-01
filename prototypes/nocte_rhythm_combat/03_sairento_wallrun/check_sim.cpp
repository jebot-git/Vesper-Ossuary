// Prototype 03 · Sairento Wallrun & Bullet-Time Ballet
// Standalone C++20 verification harness. Loads all three real Nocte Tacita beatmaps
// (Intro -> Advancing -> Combat) and drives one continuous acrobatic encounter through
// WallRunL/R, WallKick ricochets, AirApexBulletTime, Slide, ParrySlingshot and ChainDash,
// ending with a spiral-down return to the exact exploration anchor (0.0 m STAGE offset).
//
// Build (from repo root):
//   c++ -std=c++20 -O2 -Wall -Wextra -I native -I "$IRON_INCLUDE_DIR"
//     prototypes/nocte_rhythm_combat/03_sairento_wallrun/check_sim.cpp -o /tmp/check_sim_n03
//   /tmp/check_sim_n03            # prints one JSON line, exit 0 == PASS

// The shared native headers contain one compact one-liner that trips -Wmisleading-indentation;
// silence it for the include block only so this harness itself builds with zero warnings.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#include "rhythm_game.hpp"
#include "rhythm_motion.hpp"
#include "rhythm_group.hpp"
#include "physical_room.hpp"
#pragma GCC diagnostic pop

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace vesper;
using namespace vesper::vr;
using namespace vesper::vr::rhythm;

namespace n03 {

using Pose = hands::Pose;
using Vec3 = iron::Vec3;
using Quat = iron::Quaternion;

constexpr float kDeg = iron::pi / 180.0f;

// ---------------------------------------------------------------------------------------------
// Acrobatic state graph
// ---------------------------------------------------------------------------------------------
enum class Move : uint8_t { Grounded, WallRunL, WallRunR, WallKick, AirApexBulletTime, Slide, ParrySlingshot, ChainDash };
constexpr size_t kMoveCount = 8;
constexpr std::array<const char*, kMoveCount> kMoveNames{
    "Grounded", "WallRunL", "WallRunR", "WallKick", "AirApexBulletTime", "Slide", "ParrySlingshot", "ChainDash"};

enum class Phase : uint8_t { Idle, Combat, SpiralReturn };

struct Config {
    float corridorHalfWidthM = 1.00f;  // 2.0 m aisle
    float wallClearanceM = 0.12f;      // head never closer than 0.12 m to a wall
    float wallRunHeadX = 0.80f;        // head line while running on a wall
    float vaultCeilingM = 2.32f;
    float ceilingClearanceM = 0.10f;   // max head Y = floor + 2.22 m
    float maxComfortRollRad = 24.0f * kDeg;
    float wallRunRollRad = 20.0f * kDeg;   // lean away from the wall, inside the 24 deg cap
    float slidePitchRad = -6.0f * kDeg;
    float slideDropM = 0.55f;
    float volleyHeightM = 1.45f;           // Pistol Whip high volley line
    float volleyClearanceM = 0.15f;
    float kickLiftM = 0.40f;
    float chainLiftM = 0.32f;
    float apexDilation = 0.20f;            // world clock during apex bullet-time
    float apexMusicRate = 0.80f;           // WebAudio playbackRate during apex
    float apexLowpassHz = 650.0f;          // WebAudio BiquadFilter cutoff during apex
    float apexMaxRealS = 1.20f;            // hard real-time cap per apex
    float apexCooldownS = 3.00f;           // focus recharge between apexes (real seconds)
    float onBeatWindowS = 0.075f;          // parry-slingshot timing window
    float enemyStandoffM = 0.90f;
    float spiralDurationS = 1.60f;
    float spiralTurns = 0.75f;
    float spiralMaxBankRad = 10.0f * kDeg;
};

struct StepOutput {
    Pose worldHead{};
    Pose frameDelta{};
    Move move = Move::Grounded;
    Phase phase = Phase::Idle;
    float worldSpeed = 1.0f;
    float musicRate = 1.0f;
    float lowpassHz = 20000.0f;
    bool apex = false;
    bool airborne = false;
    float tiltRad = 0.0f;
};

class SairentoSim {
public:
    explicit SairentoSim(Config c = {}) : cfg_(c) {}

    void begin(Pose anchor, const dungeon::DungeonRoom& room) {
        *this = SairentoSim(cfg_);
        phase_ = Phase::Combat;
        anchor_ = anchor;
        initialYaw_ = bearing(iron::rotate(anchor_.q, {0, 0, -1}), 0.0f);
        eyeHeight_ = anchor_.p.y - room.height(anchor_.p.x, anchor_.p.z);
        head_ = start_ = landing_ = anchor_.p;
        yaw_ = fromYaw_ = toYaw_ = initialYaw_;
    }

    float maxHeadY(const dungeon::DungeonRoom& room, Vec3 p) const {
        return room.height(p.x, p.z) + cfg_.vaultCeilingM - cfg_.ceilingClearanceM;
    }

    // Start a move (graph edge). Returns the move actually started.
    Move start(Move m, const dungeon::DungeonRoom& room, Vec3 target, float durationWorldS, float dz = 0.0f) {
        if (phase_ != Phase::Combat) return move_;
        // Comfort edges: a wallrun may only follow a kick, slingshot, ground or slide on the opposite or same wall;
        // AirApexBulletTime is never started directly (it is an overlay entered at kick/dash apex).
        if (m == Move::AirApexBulletTime) m = Move::WallKick;
        const Vec3 from = head_;
        start_ = from;
        fromYaw_ = yaw_;
        fromRoll_ = roll_;
        fromPitch_ = pitch_;
        move_ = m;
        u_ = 0.0f;
        dur_ = std::max(0.18f, durationWorldS);
        apexUsed_ = false;
        const float floorY = room.height(from.x, from.z);
        Vec3 land = from;
        land.y = floorY + eyeHeight_;
        switch (m) {
            case Move::Grounded:
                land.x = std::clamp(from.x * 0.5f, -0.30f, 0.30f);
                land.z = from.z + dz;
                toRoll_ = 0; toPitch_ = 0;
                break;
            case Move::WallRunL:
            case Move::WallRunR: {
                const float s = (m == Move::WallRunR) ? 1.0f : -1.0f;
                land.x = s * cfg_.wallRunHeadX;
                land.y = floorY + eyeHeight_ + 0.10f;
                land.z = from.z + dz;
                toRoll_ = -s * cfg_.wallRunRollRad;  // lean away from the wall
                toPitch_ = 0;
                wallSide_ = s;
                break;
            }
            case Move::WallKick: {
                // Ricochet to the opposite wall line (or centre if launched from the floor).
                const float s = (std::abs(from.x) > 0.4f) ? -std::copysign(1.0f, from.x) : -wallSide_;
                land.x = s * cfg_.wallRunHeadX;
                land.y = floorY + eyeHeight_ + 0.10f;
                land.z = from.z + dz;
                toRoll_ = -s * cfg_.wallRunRollRad;
                toPitch_ = 0;
                wallSide_ = s;
                break;
            }
            case Move::Slide:
                land.x = std::clamp(from.x * 0.4f, -0.4f, 0.4f);
                land.z = from.z + dz;
                toRoll_ = 0; toPitch_ = 0;
                break;
            case Move::ParrySlingshot: {
                // Slingshot hurls the player laterally off the parried blade onto the near wall line.
                const float s = (from.x >= 0.0f) ? -1.0f : 1.0f;
                land.x = s * cfg_.wallRunHeadX;
                land.y = floorY + eyeHeight_ + 0.10f;
                land.z = from.z + dz;
                toRoll_ = -s * cfg_.wallRunRollRad;
                toPitch_ = 0;
                wallSide_ = s;
                break;
            }
            case Move::ChainDash: {
                const auto [bestP, clear] = planDash(from, target);
                lastDashClearance_ = clear;
                land.x = bestP.x;
                land.z = bestP.z;
                toRoll_ = 0; toPitch_ = 0;
                break;
            }
            case Move::AirApexBulletTime: break;
        }
        land.x = clampX(land.x);
        land.y = std::min(land.y, maxHeadY(room, land));
        landing_ = land;
        toYaw_ = bearing(target - landing_, fromYaw_);
        hist_[size_t(m)]++;
        ++moveCount_;
        return m;
    }

    bool airborne() const { return move_ == Move::WallKick || move_ == Move::ChainDash || move_ == Move::ParrySlingshot; }
    bool moveDone() const { return u_ >= 1.0f; }
    bool apexWindow() const { return airborne() && u_ >= 0.40f && u_ <= 0.62f; }

    bool triggerApex() {
        if (phase_ != Phase::Combat || apex_ || apexUsed_ || !apexWindow()) return false;
        if (sinceApexS_ < cfg_.apexCooldownS) { ++apexCooldownDenials_; return false; }
        apex_ = true;
        apexUsed_ = true;
        apexRealS_ = 0.0f;
        hist_[size_t(Move::AirApexBulletTime)]++;
        ++apexTriggers_;
        return true;
    }
    bool apexActive() const { return apex_; }

    void ceaseCombat() {
        if (phase_ != Phase::Combat) return;
        apex_ = false;
        phase_ = Phase::SpiralReturn;
        spiralT_ = 0.0f;
        spiralFrom_ = head_;
        spiralFromYaw_ = yaw_;
        spiralFromRoll_ = roll_;
        spiralFromPitch_ = pitch_;
        const float dx = head_.x - anchor_.p.x, dz = head_.z - anchor_.p.z;
        spiralR0_ = std::hypot(dx, dz);
        spiralTheta0_ = std::atan2(dz, dx);
    }

    StepOutput step(float realDt, const dungeon::DungeonRoom& room) {
        const Pose previous = transform_;
        realDt = std::clamp(realDt, 1e-5f, 0.25f);
        if (phase_ == Phase::SpiralReturn) {
            stepSpiral(realDt, room);
        } else if (phase_ == Phase::Combat) {
            if (apex_) {
                apexRealS_ += realDt;
                if (apexRealS_ >= cfg_.apexMaxRealS || !apexWindow()) {
                    if (apexRealS_ >= cfg_.apexMaxRealS) ++apexCapHits_;
                    maxApexRealS_ = std::max(maxApexRealS_, std::min(apexRealS_, cfg_.apexMaxRealS));
                    apex_ = false;
                    sinceApexS_ = 0.0f;
                }
            }
            if (!apex_) sinceApexS_ += realDt;
            worldSpeed_ = apex_ ? cfg_.apexDilation : 1.0f;
            musicRate_ = apex_ ? cfg_.apexMusicRate : 1.0f;
            lowpassHz_ = apex_ ? cfg_.apexLowpassHz : 20000.0f;
            if (apex_) { apexWorldS_ += realDt * worldSpeed_; apexRealTotalS_ += realDt; }
            u_ = std::min(1.0f, u_ + realDt * worldSpeed_ / dur_);
            pose(room);
        }
        delta_.q = iron::compose(transform_.q, hands::inverse(previous.q));
        delta_.p = transform_.p - iron::rotate(delta_.q, previous.p);
        StepOutput o{};
        o.worldHead = map(anchor_);
        o.frameDelta = delta_;
        o.move = move_;
        o.phase = phase_;
        o.worldSpeed = worldSpeed_;
        o.musicRate = musicRate_;
        o.lowpassHz = lowpassHz_;
        o.apex = apex_;
        o.airborne = airborne() && u_ > 0.0f && u_ < 1.0f;
        o.tiltRad = tilt_;
        return o;
    }

    Pose map(Pose explorationPose) const {
        if (phase_ == Phase::Idle) return explorationPose;
        return {hands::apply(transform_, explorationPose.p), iron::compose(transform_.q, explorationPose.q)};
    }

    // Accessors / metrics
    Phase phase() const { return phase_; }
    Move move() const { return move_; }
    Vec3 head() const { return head_; }
    float yaw() const { return yaw_; }
    float initialYaw() const { return initialYaw_; }
    float progress() const { return u_; }
    Pose transform() const { return transform_; }
    const std::array<unsigned, kMoveCount>& histogram() const { return hist_; }
    unsigned moveCount() const { return moveCount_; }
    unsigned apexTriggers() const { return apexTriggers_; }
    unsigned apexCapHits() const { return apexCapHits_; }
    unsigned apexCooldownDenials() const { return apexCooldownDenials_; }
    float maxApexRealS() const { return maxApexRealS_; }
    float apexWorldS() const { return apexWorldS_; }
    float apexRealTotalS() const { return apexRealTotalS_; }
    float maxHeadYSeen() const { return maxHeadY_; }
    float minHeadYSeen() const { return minHeadY_; }
    float maxAbsX() const { return maxAbsX_; }
    float maxTilt() const { return maxTilt_; }
    float maxRoll() const { return maxRoll_; }
    float maxSpiralBank() const { return maxSpiralBank_; }
    bool returned() const { return returned_; }
    float slideHeadAtVolley() const { return slideHeadAtVolley_; }

    void setObstacles(std::vector<Vec3> feet) { obstacles_ = std::move(feet); }

    // Aerial strike planner: the standoff point around the target whose straight flight path keeps the widest
    // clearance from every other body (ricochet around, never through, the enemy line).
    std::pair<Vec3, float> planDash(Vec3 from, Vec3 target) const {
        float best = -1.0f, bestClear = 0.0f;
        Vec3 bestP{from.x, 0, target.z + cfg_.enemyStandoffM};
        for (int k = -6; k <= 6; ++k) {
            const float th = float(k) * 0.26f;  // +-89 deg around the near (+z) side
            Vec3 c{target.x + cfg_.enemyStandoffM * std::sin(th), 0, target.z + cfg_.enemyStandoffM * std::cos(th)};
            if (std::abs(c.x) > cfg_.wallRunHeadX) continue;
            float clear = 99.0f;
            for (const Vec3& o : obstacles_) {
                if (std::hypot(o.x - target.x, o.z - target.z) < 0.05f) continue;
                clear = std::min(clear, segmentDistanceXZ(from, c, o));
            }
            const float score = clear + 0.05f * std::cos(th);
            if (score > best) { best = score; bestP = c; bestClear = clear; }
        }
        return {bestP, bestClear};
    }
    float dashClearance(Vec3 target) const { return planDash(head_, target).second; }
    float lastDashClearance() const { return lastDashClearance_; }

private:
    static float segmentDistanceXZ(Vec3 a, Vec3 b, Vec3 p) {
        const float abx = b.x - a.x, abz = b.z - a.z;
        const float len2 = abx * abx + abz * abz;
        const float t = len2 > 1e-8f ? std::clamp(((p.x - a.x) * abx + (p.z - a.z) * abz) / len2, 0.0f, 1.0f) : 0.0f;
        return std::hypot(a.x + abx * t - p.x, a.z + abz * t - p.z);
    }
    static float bearing(Vec3 d, float fallback) {
        return std::hypot(d.x, d.z) > 0.001f ? std::atan2(-d.x, -d.z) : fallback;
    }
    float clampX(float x) const {
        const float lim = cfg_.corridorHalfWidthM - cfg_.wallClearanceM;
        return std::clamp(x, -lim, lim);
    }

    void pose(const dungeon::DungeonRoom& room) {
        const float u = u_;
        const float s = u * u * (3.0f - 2.0f * u);
        Vec3 h = start_ + (landing_ - start_) * s;
        const float floorY = room.height(h.x, h.z);
        const float ceilY = floorY + cfg_.vaultCeilingM - cfg_.ceilingClearanceM;
        const float arc = std::sin(iron::pi * u);
        float roll = fromRoll_ + (toRoll_ - fromRoll_) * s;
        float pitch = fromPitch_ + (toPitch_ - fromPitch_) * s;
        switch (move_) {
            case Move::WallKick:
            case Move::ParrySlingshot:
                h.y += std::min(cfg_.kickLiftM, std::max(0.0f, ceilY - h.y)) * arc;
                break;
            case Move::ChainDash:
                h.y += std::min(cfg_.chainLiftM, std::max(0.0f, ceilY - h.y)) * arc;
                break;
            case Move::Slide: {
                h.y -= cfg_.slideDropM * arc;
                pitch += cfg_.slidePitchRad * arc;
                if (u >= 0.45f && u <= 0.55f) slideHeadAtVolley_ = std::max(slideHeadAtVolley_, h.y);
                break;
            }
            case Move::WallRunL:
            case Move::WallRunR: {
                // Plant on the wall first (lateral ease completes by u = 0.35), then run along it, so a run that
                // starts beside an enemy peels away from the body before it travels.
                const float ul = std::min(1.0f, u / 0.35f);
                h.x = start_.x + (landing_.x - start_.x) * (ul * ul * (3.0f - 2.0f * ul));
                // Gentle beat-bob along the wall, never above the ceiling clearance.
                h.y += 0.04f * arc;
                break;
            }
            default: break;
        }
        h.y = std::min(h.y, ceilY);
        h.x = clampX(h.x);
        roll = std::clamp(roll, -cfg_.maxComfortRollRad, cfg_.maxComfortRollRad);
        yaw_ = fromYaw_ + std::remainder(toYaw_ - fromYaw_, 2.0f * iron::pi) * s;
        head_ = h;
        roll_ = roll;
        pitch_ = pitch;
        compose();
    }

    void stepSpiral(float dt, const dungeon::DungeonRoom& room) {
        spiralT_ += dt;
        const float t = std::clamp(spiralT_ / cfg_.spiralDurationS, 0.0f, 1.0f);
        const float e = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);  // cubic ease-out
        const float r = spiralR0_ * (1.0f - e);
        const float theta = spiralTheta0_ + 2.0f * iron::pi * cfg_.spiralTurns * e;
        Vec3 h{anchor_.p.x + r * std::cos(theta), 0.0f, anchor_.p.z + r * std::sin(theta)};
        h.x = clampX(h.x);
        h.y = spiralFrom_.y + (anchor_.p.y - spiralFrom_.y) * e;
        h.y = std::min(h.y, room.height(h.x, h.z) + cfg_.vaultCeilingM - cfg_.ceilingClearanceM);
        // Bank into the spiral proportional to remaining radius, capped, and decaying to zero.
        const float bank = std::min(cfg_.spiralMaxBankRad, 0.12f * spiralR0_) * std::sin(iron::pi * t);
        const float settle = std::clamp(t / 0.35f, 0.0f, 1.0f);
        roll_ = spiralFromRoll_ * (1.0f - settle) + bank;
        pitch_ = spiralFromPitch_ * (1.0f - settle);
        maxSpiralBank_ = std::max(maxSpiralBank_, std::abs(bank));
        yaw_ = spiralFromYaw_ + std::remainder(initialYaw_ - spiralFromYaw_, 2.0f * iron::pi) * e;
        head_ = h;
        if (t >= 1.0f) {
            head_ = anchor_.p;
            yaw_ = initialYaw_;
            roll_ = pitch_ = 0.0f;
            transform_ = Pose{{0, 0, 0}, {0, 0, 0, 1}};
            phase_ = Phase::Idle;
            returned_ = true;
            tilt_ = 0.0f;
            return;
        }
        compose();
    }

    void compose() {
        const Quat spin = iron::compose(hands::axisAngle({0, 0, 1}, roll_), hands::axisAngle({1, 0, 0}, pitch_));
        transform_.q = iron::compose(iron::angles(yaw_), iron::compose(spin, iron::angles(-initialYaw_)));
        transform_.p = head_ - iron::rotate(transform_.q, anchor_.p);
        const Vec3 up = iron::rotate(transform_.q, {0, 1, 0});
        tilt_ = std::acos(std::clamp(up.y, -1.0f, 1.0f));
        maxTilt_ = std::max(maxTilt_, tilt_);
        maxRoll_ = std::max(maxRoll_, std::abs(roll_));
        maxHeadY_ = std::max(maxHeadY_, head_.y);
        minHeadY_ = std::min(minHeadY_, head_.y);
        maxAbsX_ = std::max(maxAbsX_, std::abs(head_.x));
    }

    Config cfg_{};
    Phase phase_ = Phase::Idle;
    Pose anchor_{};
    Pose transform_{{0, 0, 0}, {0, 0, 0, 1}};
    Pose delta_{{0, 0, 0}, {0, 0, 0, 1}};
    Vec3 head_{}, start_{}, landing_{};
    float eyeHeight_ = 1.66f, initialYaw_ = 0, yaw_ = 0, fromYaw_ = 0, toYaw_ = 0;
    float roll_ = 0, fromRoll_ = 0, toRoll_ = 0, pitch_ = 0, fromPitch_ = 0, toPitch_ = 0, tilt_ = 0;
    float wallSide_ = 1.0f;
    Move move_ = Move::Grounded;
    float u_ = 1.0f, dur_ = 1.0f;
    bool apex_ = false, apexUsed_ = false;
    float sinceApexS_ = 1e9f;
    unsigned apexCooldownDenials_ = 0;
    float apexRealS_ = 0, maxApexRealS_ = 0, apexWorldS_ = 0, apexRealTotalS_ = 0;
    float worldSpeed_ = 1, musicRate_ = 1, lowpassHz_ = 20000;
    float spiralT_ = 0, spiralR0_ = 0, spiralTheta0_ = 0, spiralFromYaw_ = 0, spiralFromRoll_ = 0, spiralFromPitch_ = 0;
    Vec3 spiralFrom_{};
    std::vector<Vec3> obstacles_{};
    float lastDashClearance_ = 99.0f;
    bool returned_ = false;
    std::array<unsigned, kMoveCount> hist_{};
    unsigned moveCount_ = 0, apexTriggers_ = 0, apexCapHits_ = 0;
    float maxHeadY_ = 0, minHeadY_ = 10, maxAbsX_ = 0, maxTilt_ = 0, maxRoll_ = 0, maxSpiralBank_ = 0;
    float slideHeadAtVolley_ = 0;
};

} // namespace n03

namespace {

using n03::Move;
using n03::Pose;
using n03::Vec3;

void require(bool cond, const std::string& msg) {
    if (!cond) {
        std::cerr << "FAIL: " << msg << "\n";
        std::exit(1);
    }
}

struct Beat {
    int64_t beat = 0;
    double t = 0;
    float energy = 0, accent = 0;
    int phrase = 0;
    bool phraseStart = false;
    std::string blade, gun, bladeDir;
};

struct NocteTrack {
    std::string id, title;
    std::vector<Beat> beats;
};

NocteTrack loadTrack(const fs::path& root, const std::string& id) {
    std::ifstream in(root / "audio/rhythm/beatmaps" / (id + ".json"));
    if (!in) throw std::runtime_error("Cannot open beatmap " + id);
    const auto doc = nlohmann::json::parse(in);
    NocteTrack t;
    t.id = id;
    t.title = doc.value("title", id);
    for (const auto& n : doc.at("notes")) {
        Beat b;
        b.beat = n.at("beat").get<int64_t>();
        b.t = n.at("time_s").get<double>();
        b.energy = n.value("energy", 0.5f);
        b.accent = n.value("accent", 0.5f);
        b.phrase = n.value("phrase", 0);
        b.phraseStart = n.value("phrase_start", false);
        b.blade = n.at("blade").value("action", "rest");
        b.bladeDir = n.at("blade").value("direction", "");
        b.gun = n.at("gun").value("action", "rest");
        t.beats.push_back(std::move(b));
    }
    return t;
}

dungeon::DungeonRoom makeCorridor() {
    dungeon::DungeonRoom room{};
    room.halfWidth = 1.0f;
    dungeon::WalkRect f{};
    f.minX = -1.0f; f.maxX = 1.0f; f.minZ = -8.0f; f.maxZ = 8.0f; f.base = 0.0f;
    f.surface = dungeon::Surface::Stone;
    room.floors.push_back(f);
    return room;
}

ClearRoom makeStage() {
    PhysicalRoom physical{};
    physical.floor = {{-1.0f, 0.0f, -1.0f}, {1.0f, 0.0f, -1.0f}, {1.0f, 0.0f, 1.0f}, {-1.0f, 0.0f, 1.0f}};
    auto clear = clearWalkingRoom(physical, dungeon::Playspace{2.0f, 2.0f}, iron::Vec3{0.0f, 1.66f, 0.0f}, 0.12f);
    if (!clear) throw std::runtime_error("clearWalkingRoom failed for the 2 m STAGE");
    return *clear;
}

// Deterministic player timing error in seconds, roughly uniform in [-0.10, +0.10].
double timingError(uint32_t seed, int64_t beat) {
    uint32_t h = seed * 2654435761u ^ uint32_t(beat) * 40503u;
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
    return (double(h % 2001u) / 2000.0 - 0.5) * 0.20;
}

double r4(double v) { return std::round(v * 10000.0) / 10000.0; }

struct PhaseStats {
    std::string title;
    size_t beats = 0;
    double bpm = 0;
    unsigned moves = 0, wallruns = 0, kicks = 0, slides = 0, parries = 0, slingshots = 0, offbeatCounters = 0;
    unsigned chainDashes = 0, apex = 0, apexShots = 0, apexReloads = 0, maxChain = 0, finishers = 0, kills = 0;
    unsigned lrAlternations = 0, flankSteals = 0;
};

} // namespace

int main(int argc, char** argv) {
    const fs::path root = (argc > 1) ? fs::path(argv[1]) : fs::current_path();
    const std::array<std::string, 3> ids{
        "ee9c358d-c5e9-44ad-9661-6c518ee03b57",  // Intro
        "694b8e5c-3515-49f2-a540-ea9ee5344647",  // Advancing
        "a92ed4c9-2d86-4679-a5c9-7db4556a3a1e"}; // Combat
    const std::array<size_t, 3> expectedBeats{158, 436, 463};

    Score score(root);
    Conductor conductor(score, 137);
    std::array<NocteTrack, 3> tracks;
    for (size_t i = 0; i < 3; ++i) {
        tracks[i] = loadTrack(root, ids[i]);
        require(tracks[i].beats.size() == expectedBeats[i], "Unexpected beat count in " + tracks[i].title);
        const auto it = std::find_if(score.tracks.begin(), score.tracks.end(),
                                     [&](const auto& t) { return t.audio == "audio/rhythm/" + ids[i] + ".wav"; });
        require(it != score.tracks.end(), "playlist.json is missing " + ids[i]);
        require(it->beats.size() == tracks[i].beats.size(), "Beatmap/playlist beat mismatch for " + tracks[i].title);
        require(fs::exists(root / ("audio/rhythm/" + ids[i] + ".wav")), "Missing WAV for " + tracks[i].title);
    }

    const auto room = makeCorridor();
    const auto stage = makeStage();
    const n03::Config cfg{};

    const float eye = 1.66f, yaw0 = 0.18f;
    const Pose anchor{{0.05f, eye, 2.20f}, iron::angles(yaw0)};
    require(std::abs(anchor.p.x - stage.center.x) <= stage.area.width * 0.5f, "Anchor must be inside the STAGE width");

    // Enemy formation (feet) relative to the anchor; enemies hold the far end of the 16 m combat corridor and
    // appear by phase. Flankers stand inside the wall lines so wallruns pass them with >= 0.5 m clearance.
    const std::array<Vec3, 4> formation{{
        {0.00f, 0.0f, -3.40f},   // lead blade duelist (all phases)
        {-0.30f, 0.0f, -4.40f},  // left gunner (Advancing+)
        {0.30f, 0.0f, -4.40f},   // right gunner (Advancing+)
        {0.00f, 0.0f, -5.40f},   // rear executioner (Combat)
    }};
    std::array<Vec3, 4> enemies{};
    for (size_t e = 0; e < 4; ++e) enemies[e] = {formation[e].x, 0.0f, anchor.p.z + formation[e].z};
    const std::array<size_t, 3> enemiesPerPhase{1, 3, 4};
    constexpr float kEnemyBodyClearM = 0.45f;  // 0.30 m capsule + 0.15 m head margin

    // Tracked head-relative right hand. Stationary except for injected real strikes.
    const Vec3 handRest{anchor.p.x + 0.26f, anchor.p.y - 0.24f, anchor.p.z - 0.34f};
    Vec3 handLocal = handRest;
    const n03::Quat handQ = iron::angles(yaw0 + 0.12f);
    constexpr float kSwingSpeed = 1.50f;  // m/s, engine swing threshold

    n03::SairentoSim sim(cfg);
    sim.begin(anchor, room);

    Pose prevWorldHand = sim.map({handLocal, handQ});
    float maxReframeErr = 0, peakNaiveHandSpeed = 0, peakFalseSwingSpeed = 0, minEnemyClear = 99.0f;
    unsigned falseSwings = 0, naiveFalseSwings = 0, realSwingsInjected = 0, realSwingsDetected = 0;
    int strikeFrames = 0;     // >0 while the injected strike is in flight
    bool strikeFrame = false; // this step contains the fast strike displacement
    double realClock = 0;
    unsigned steps = 0;
    unsigned retargets = 0;
    std::string worstClearMove = "none";

    // One physics step: advance sim, verify frameChange reframe of the tracked hand.
    auto stepOnce = [&](float realDt, size_t activeEnemies) {
        // Local hand animation for an injected genuine swing: 0.18 m out in one step, back over 6.
        Vec3 nextLocal = handLocal;
        strikeFrame = false;
        if (strikeFrames == 7) { nextLocal = handRest + Vec3{0.0f, 0.06f, -0.17f}; strikeFrame = true; }
        else if (strikeFrames > 0) nextLocal = handLocal + (handRest - handLocal) * (1.0f / float(strikeFrames));
        if (strikeFrames > 0) --strikeFrames;

        const auto out = sim.step(realDt, room);
        realClock += realDt; ++steps;
        // Engine path: carry last frame's world hand through frameChange(), then compare to new tracking.
        const Pose carried{hands::apply(out.frameDelta, prevWorldHand.p), iron::compose(out.frameDelta.q, prevWorldHand.q)};
        const Pose expectedStill = sim.map({handLocal, handQ});
        maxReframeErr = std::max(maxReframeErr, iron::length(carried.p - expectedStill.p));
        handLocal = nextLocal;
        const Pose nowWorld = sim.map({handLocal, handQ});
        const float swing = iron::length(nowWorld.p - carried.p) / realDt;
        const float naive = iron::length(nowWorld.p - prevWorldHand.p) / realDt;
        if (strikeFrame) { if (swing > kSwingSpeed) ++realSwingsDetected; }
        else {
            peakFalseSwingSpeed = std::max(peakFalseSwingSpeed, swing);
            if (swing > kSwingSpeed) ++falseSwings;
            peakNaiveHandSpeed = std::max(peakNaiveHandSpeed, naive);
            if (naive > kSwingSpeed) ++naiveFalseSwings;
        }
        prevWorldHand = nowWorld;
        const Vec3 h = sim.head();
        std::vector<Vec3> active;
        for (size_t e = 0; e < 4; ++e) {
            if (e < activeEnemies) {
                active.push_back(enemies[e]);
                const float d = std::hypot(h.x - enemies[e].x, h.z - enemies[e].z);
                if (d < minEnemyClear) {
                    minEnemyClear = d;
                    worstClearMove = n03::kMoveNames[size_t(sim.move())];
                    if (std::getenv("N03_DEBUG")) std::cerr << "clear " << d << " move " << worstClearMove << " u " << sim.progress()
                        << " head " << h.x << "," << h.z << " enemy" << e << " " << enemies[e].x << "," << enemies[e].z << "\n";
                }
            }
        }
        sim.setObstacles(std::move(active));
        return out;
    };
    // Ricochet target choice: keep the preferred (flank-steal / rotation) target if its flight path clears every
    // other body by >= 0.5 m, otherwise rotate to the next enemy whose path does (fallback: widest path).
    auto pickTarget = [&](size_t preferred, size_t nEnemies) {
        size_t best = preferred % nEnemies;
        float bestClear = -1.0f;
        for (size_t k = 0; k < nEnemies; ++k) {
            const size_t e = (preferred + k) % nEnemies;
            const float c = sim.dashClearance(enemies[e]);
            if (c >= 0.50f) { if (k) ++retargets; return e; }
            if (c > bestClear) { bestClear = c; best = e; }
        }
        ++retargets;
        return best;
    };
    auto injectStrike = [&]() { if (strikeFrames == 0) { strikeFrames = 7; ++realSwingsInjected; } };

    std::array<PhaseStats, 3> stats;
    float observedApexWorld = 1.0f, observedApexMusic = 1.0f, observedApexLowpass = 20000.0f;
    float slideMaxHeadAtVolley = 0.0f;
    unsigned volleysDodged = 0, volleysTotal = 0;
    unsigned chain = 0;
    size_t chainTarget = 0;
    int pendingParryDir = 0;  // +1 right / -1 left, set by a block note
    Move lastWall = Move::WallRunR;
    unsigned lastTravelIdx = 0;

    for (size_t p = 0; p < 3; ++p) {
        const auto& tr = tracks[p];
        auto& st = stats[p];
        st.title = tr.title;
        st.beats = tr.beats.size();
        st.bpm = 60.0 * double(tr.beats.size() - 1) / (tr.beats.back().t - tr.beats.front().t);
        const size_t nEnemies = enemiesPerPhase[p];
        const unsigned movesBefore = sim.moveCount();

        for (size_t i = 0; i < tr.beats.size(); ++i) {
            const Beat& b = tr.beats[i];
            const double interval = (i + 1 < tr.beats.size()) ? tr.beats[i + 1].t - b.t : 60.0 / st.bpm;
            const double beatS = interval;
            const Performance perf{b.energy, b.accent, b.phrase, b.phraseStart, b.blade == "rest" && b.gun == "rest"};
            const Note solo = conductor.challenge(137, b.beat, Kit::Mixed);
            const int flank = flankLane(perf, solo);
            const bool travelBeat = (b.beat % 2) == 1;

            // ----- Beat events: parry / slingshot / volley / grammar -----
            const double err = timingError(137u + unsigned(p) * 31u, b.beat);
            const bool onBeat = std::abs(err) <= cfg.onBeatWindowS;
            const bool highVolley = b.gun == "shot" && (b.accent >= 0.35f || b.energy >= 0.72f);

            if (b.blade == "block") {
                ++st.parries;
                pendingParryDir = (b.bladeDir == "left") ? -1 : 1;
            }
            bool slingshot = false;
            if (b.blade == "counter" && pendingParryDir != 0) {
                if (onBeat) slingshot = true; else ++st.offbeatCounters;
                pendingParryDir = 0;
            }

            if (slingshot) {
                // A timed blade counter converts directly into motion (interrupts the current move).
                ++st.slingshots;
                injectStrike();
                if (p == 0) {
                    sim.start(Move::ParrySlingshot, room, enemies[0], float(beatS * 1.6));
                } else if (p == 1) {
                    sim.start(Move::ParrySlingshot, room, enemies[1 + (st.slingshots % 2)], float(beatS * 1.6), -0.25f);
                } else {
                    chainTarget = pickTarget((flank >= 0) ? size_t(1 + (flank % 2)) : (chainTarget + 1) % nEnemies, nEnemies);
                    sim.start(Move::ChainDash, room, enemies[chainTarget], float(beatS * 1.7));
                    ++st.chainDashes;
                    ++chain; ++st.kills;
                    st.maxChain = std::max(st.maxChain, chain);
                    if (chain >= 3) { ++st.finishers; chain = 0; }
                }
                if (flank >= 0) ++st.flankSteals;
            } else if (highVolley && (sim.moveDone() || sim.move() == Move::Grounded) && p < 2 && travelBeat) {
                ++volleysTotal;
                sim.start(Move::Slide, room, enemies[0], float(beatS * 1.8), p == 1 ? -0.20f : 0.0f);
                ++st.slides;
            } else if (travelBeat && sim.moveDone()) {
                const Vec3 h = sim.head();
                // Ricochet envelope: advance 0.7 m per wallrun, and after a strike near the enemy line,
                // run the wall straight back to the near zone (anchor - 0.6 m) instead of crossing the aisle there.
                const float dz = (h.z > anchor.p.z - 1.6f) ? -0.70f : std::min(2.6f, (anchor.p.z - 0.6f) - h.z);
                if (p == 0) {
                    // Intro: grounded stance, small sidesteps toward the lead.
                    sim.start(Move::Grounded, room, enemies[0], float(beatS * 1.8), (h.z > anchor.p.z - 0.6f) ? -0.15f : 0.15f);
                } else if (p == 1) {
                    // Advancing: continuous L -> R -> L corridor chain, a kick between every wallrun.
                    if (sim.move() == Move::WallRunL || sim.move() == Move::WallRunR || sim.move() == Move::ParrySlingshot) {
                        sim.start(Move::WallKick, room, enemies[1 + (lastTravelIdx % 2)], float(beatS * 1.9), dz * 0.4f);
                        ++st.kicks;
                    } else {
                        const Move next = (h.x > 0.4f) ? Move::WallRunR : (h.x < -0.4f) ? Move::WallRunL
                                                     : (lastWall == Move::WallRunR ? Move::WallRunL : Move::WallRunR);
                        if (next != lastWall) ++st.lrAlternations;
                        lastWall = next;
                        sim.start(next, room, enemies[0], float(beatS * 1.8), dz);
                        ++st.wallruns;
                    }
                } else {
                    // Combat: aerial ricochet chains across the enemy line.
                    const Move m = sim.move();
                    if (m == Move::WallRunL || m == Move::WallRunR) {
                        sim.start(Move::WallKick, room, enemies[(lastTravelIdx + 1) % nEnemies], float(beatS * 1.9), dz * 0.4f);
                        ++st.kicks;
                    } else if (m == Move::WallKick && b.energy >= 0.55f) {
                        chainTarget = pickTarget((flank >= 0) ? size_t(1 + (flank % 2)) : (chainTarget + 1) % nEnemies, nEnemies);
                        sim.start(Move::ChainDash, room, enemies[chainTarget], float(beatS * 1.7));
                        ++st.chainDashes; ++st.kills; ++chain;
                        st.maxChain = std::max(st.maxChain, chain);
                        if (flank >= 0) ++st.flankSteals;
                    } else {
                        const Vec3 hh = sim.head();
                        const Move next = (hh.x > 0.4f) ? Move::WallRunR : (hh.x < -0.4f) ? Move::WallRunL
                                                      : (lastWall == Move::WallRunR ? Move::WallRunL : Move::WallRunR);
                        if (next != lastWall) ++st.lrAlternations;
                        lastWall = next;
                        sim.start(next, room, enemies[0], float(beatS * 1.8), dz);
                        ++st.wallruns;
                    }
                }
                ++lastTravelIdx;
            }

            // ----- Substeps on the audio clock; real time stretches while apex lowers the music rate -----
            constexpr int kSub = 6;
            bool firedThisBeat = false;
            for (int s = 0; s < kSub; ++s) {
                const double audioDt = interval / kSub;
                // Apex bullet-time overlay: phases 2 and 3, on kicks / dashes / slingshots at the apex.
                if (p >= 1 && !sim.apexActive() && sim.apexWindow() && ((b.energy >= 0.72f && b.gun == "shot") || b.accent >= 0.60f)) {
                    if (sim.triggerApex()) ++st.apex;
                }
                const float musicRate = sim.apexActive() ? cfg.apexMusicRate : 1.0f;
                const float realDt = float(audioDt / musicRate);
                const auto out = stepOnce(realDt, nEnemies);
                if (out.apex) {
                    observedApexWorld = out.worldSpeed;
                    observedApexMusic = out.musicRate;
                    observedApexLowpass = out.lowpassHz;
                    // One shot / one reload flick per beat while the world hangs at 0.20x.
                    if (!firedThisBeat && b.gun == "shot") { firedThisBeat = true; ++st.apexShots; ++st.kills; }
                    if (!firedThisBeat && (b.gun == "intercept" || b.gun == "riposte")) { firedThisBeat = true; ++st.apexReloads; }
                }
            }
        }
        st.moves = sim.moveCount() - movesBefore;
    }

    // Slide-under-volley verification uses the worst head height seen at the volley crossing (u = 0.45..0.55).
    slideMaxHeadAtVolley = sim.slideHeadAtVolley();
    volleysDodged = (slideMaxHeadAtVolley <= cfg.volleyHeightM - cfg.volleyClearanceM) ? volleysTotal : 0;

    // Let the last move land, then perform the spiral-down STAGE return.
    for (int k = 0; k < 40 && !sim.moveDone(); ++k) stepOnce(0.05f, 4);
    const Vec3 preReturnHead = sim.head();
    const float preReturnDisplacement = iron::length(preReturnHead - anchor.p);
    sim.ceaseCombat();
    require(sim.phase() == n03::Phase::SpiralReturn, "ceaseCombat() must enter SpiralReturn");
    unsigned spiralSteps = 0;
    float spiralMaxHeadY = 0;
    while (sim.phase() == n03::Phase::SpiralReturn && spiralSteps < 200) {
        stepOnce(1.0f / 72.0f, 4);
        spiralMaxHeadY = std::max(spiralMaxHeadY, sim.head().y);
        ++spiralSteps;
    }
    const Pose finalHead = sim.map(anchor);
    const Pose finalT = sim.transform();
    const float stageOffsetM = iron::length(finalT.p);
    const float stageRotErr = 2.0f * std::acos(std::clamp(std::abs(finalT.q.w), 0.0f, 1.0f));
    const float posErr = iron::length(finalHead.p - anchor.p);
    const float eyeErr = std::abs(finalHead.p.y - eye);
    const float yawErr = std::abs(std::remainder(sim.yaw() - yaw0, 2.0f * iron::pi));

    // ----- Invariants -----
    const auto& h = sim.histogram();
    for (size_t m = 0; m < n03::kMoveCount; ++m)
        require(h[m] > 0, std::string("State graph move never exercised: ") + n03::kMoveNames[m]);
    require(stats[0].slides > 0 && stats[0].slingshots > 0 && stats[0].parries > 0, "Intro must teach slide + parry/slingshot");
    require(stats[0].wallruns == 0 && stats[0].apex == 0, "Intro stays grounded (no wallruns / apex)");
    require(stats[1].wallruns >= 20 && stats[1].kicks >= 20 && stats[1].lrAlternations >= 10, "Advancing needs continuous L/R wallrun chains");
    require(stats[1].apex > 0 && stats[1].apexShots > 0 && stats[1].apexReloads > 0, "Advancing needs apex shooting + reloading");
    require(stats[2].chainDashes >= 10 && stats[2].finishers > 0 && stats[2].maxChain >= 3, "Combat needs aerial ricochet chains + finishers");
    require(stats[2].apex > 0, "Combat needs apex bullet-time");
    for (const auto& st : stats) require(st.offbeatCounters > 0 || st.slingshots > 0, "Timing gate must be exercised");
    require(stats[0].offbeatCounters + stats[1].offbeatCounters + stats[2].offbeatCounters > 0, "Off-beat counters must not slingshot");
    require(std::abs(observedApexWorld - cfg.apexDilation) < 1e-6f, "Apex world dilation must be 0.20x");
    require(std::abs(observedApexMusic - cfg.apexMusicRate) < 1e-6f, "Apex music playbackRate mismatch");
    require(sim.maxApexRealS() <= cfg.apexMaxRealS + 1e-4f, "Apex must respect its real-time cap");
    require(sim.maxTilt() <= cfg.maxComfortRollRad + 1e-4f, "Head tilt must stay <= 24 deg");
    require(sim.maxRoll() <= cfg.maxComfortRollRad + 1e-4f, "Roll must stay <= 24 deg");
    require(sim.maxHeadYSeen() <= 2.2201f, "Head must stay below 2.22 m (2.32 m vault - 0.10 m)");
    require(sim.maxAbsX() <= 0.8801f, "Head must stay inside the 2.0 m aisle (|x| <= 0.88)");
    require(volleysTotal > 0 && slideMaxHeadAtVolley <= cfg.volleyHeightM - cfg.volleyClearanceM, "Slide must clear the high volley line");
    require(minEnemyClear >= kEnemyBodyClearM, "Head must never enter an enemy body");
    require(maxReframeErr < 1e-4f, "frameChange() hand reframe error must be < 1e-4 m");
    require(falseSwings == 0, "Zero false swings during wallruns/kicks/slides");
    require(naiveFalseSwings > 0, "Control: naive world-space hands should show false swings");
    require(realSwingsDetected == realSwingsInjected, "Every genuine strike must still register as a swing");
    require(sim.returned() && sim.phase() == n03::Phase::Idle, "Spiral return must complete to Idle");
    require(preReturnDisplacement > 0.3f, "Expected real displacement before the spiral return");
    require(stageOffsetM < 1e-6f && stageRotErr < 1e-6f, "STAGE offset must be exactly 0.0 m / identity after return");
    require(posErr < 1e-5f && eyeErr < 1e-5f && yawErr < 1e-5f, "Return must restore anchor position, eye height and yaw");
    require(spiralMaxHeadY <= 2.2201f && sim.maxSpiralBank() <= 10.0f * n03::kDeg + 1e-4f, "Spiral comfort limits");

    // ----- Single-line JSON metrics -----
    nlohmann::json phases = nlohmann::json::array();
    for (const auto& st : stats) {
        phases.push_back({{"title", st.title}, {"beats", st.beats}, {"bpm", std::round(st.bpm * 10) / 10}, {"moves", st.moves},
                          {"wallruns", st.wallruns}, {"wall_kicks", st.kicks}, {"lr_alternations", st.lrAlternations},
                          {"slides", st.slides}, {"parries", st.parries}, {"parry_slingshots", st.slingshots},
                          {"offbeat_counters_rejected", st.offbeatCounters}, {"chain_dashes", st.chainDashes},
                          {"max_chain", st.maxChain}, {"counter_finishers", st.finishers}, {"apex_bullet_time", st.apex},
                          {"apex_shots", st.apexShots}, {"apex_reloads", st.apexReloads}, {"kills", st.kills},
                          {"flank_steals", st.flankSteals}});
    }
    nlohmann::json histo;
    for (size_t m = 0; m < n03::kMoveCount; ++m) histo[n03::kMoveNames[m]] = h[m];
    const nlohmann::json summary = {
        {"prototype", "nocte_03_sairento_wallrun"},
        {"tracks", phases},
        {"state_graph", {{"total_moves", sim.moveCount()}, {"histogram", histo}}},
        {"apex_bullet_time", {{"triggers", sim.apexTriggers()}, {"world_dilation", observedApexWorld},
                              {"music_playback_rate", observedApexMusic}, {"lowpass_hz", observedApexLowpass},
                              {"max_real_s", r4(sim.maxApexRealS())}, {"cap_s", cfg.apexMaxRealS}, {"cap_hits", sim.apexCapHits()},
                              {"cooldown_s", cfg.apexCooldownS}, {"cooldown_denials", sim.apexCooldownDenials()},
                              {"real_s_total", r4(sim.apexRealTotalS())}, {"world_s_total", r4(sim.apexWorldS())}}},
        {"comfort", {{"max_roll_deg", r4(sim.maxRoll() / n03::kDeg)}, {"max_tilt_deg", r4(sim.maxTilt() / n03::kDeg)},
                     {"roll_cap_deg", 24.0}, {"max_head_y_m", r4(sim.maxHeadYSeen())}, {"min_head_y_m", r4(sim.minHeadYSeen())},
                     {"ceiling_m", 2.32}, {"max_abs_x_m", r4(sim.maxAbsX())}, {"aisle_width_m", 2.0},
                     {"slide_head_at_volley_m", r4(slideMaxHeadAtVolley)}, {"volley_line_m", cfg.volleyHeightM},
                     {"volleys_dodged", volleysDodged}, {"min_enemy_clearance_m", r4(minEnemyClear)}, {"min_clearance_move", worstClearMove}, {"dash_retargets", retargets}}},
        {"hand_reframe", {{"steps", steps}, {"max_reframe_err_m", maxReframeErr}, {"false_swings", falseSwings},
                          {"peak_false_swing_mps", r4(peakFalseSwingSpeed)}, {"naive_false_swings", naiveFalseSwings},
                          {"naive_peak_mps", r4(peakNaiveHandSpeed)}, {"real_swings_injected", realSwingsInjected},
                          {"real_swings_detected", realSwingsDetected}}},
        {"stage_return", {{"pre_return_displacement_m", r4(preReturnDisplacement)}, {"spiral_steps", spiralSteps},
                          {"spiral_max_bank_deg", r4(sim.maxSpiralBank() / n03::kDeg)}, {"stage_offset_m", stageOffsetM},
                          {"stage_rot_err_rad", stageRotErr}, {"pos_err_m", posErr}, {"eye_err_m", eyeErr}, {"yaw_err_rad", yawErr},
                          {"stage_area_m2", r4(double(stage.area.width) * stage.area.depth)}}},
        {"sim_real_time_s", r4(realClock)},
        {"status", "PASS"}};
    std::cout << summary.dump() << "\n";
    return 0;
}
