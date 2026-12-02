#pragma once
// Clear Rhythmic Sentence — C++20 VR combat simulation header
// Compatible with native/physical_room.hpp and native/rhythm_game.hpp.
//
// Models:
//   1. Uncluttered single-cue rhythmic sentence with continuously moving/animating enemies.
//   2. Branching resolution: on-beat cue clear -> Same-Enemy Combo (chained hits on same target);
//      normal (off-beat) clear or pure dodge -> 0 combo hits, immediate advance to next enemy.
//   3. Playspace navigation via clearWalkingRoom() + frameChange() hand-reframe invariance.
//   4. Phantom walls locking the encounter arena until all enemies are defeated.
//   5. Reload bullet-time (0.25x, world_greyscale=true, player_full_color=true, damage-interruptible).
//   6. Spellcasting 4-rune progressive slowdown (0.35x -> 0.18x -> 0.06x -> 0.00x complete time stop,
//      same greyscale & damage-interruption rule, clean 1.0x resume on spell release).

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#include "physical_room.hpp"
#include "rhythm_game.hpp"
#pragma GCC diagnostic pop

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace vesper::vr::sentence {

// ---------------------------------------------------------------------------
// Constants
// ---------------------------------------------------------------------------
constexpr double kOnBeatWindowS        = 0.125;  // +/- 125 ms on-beat window
constexpr double kCueWindowLeadS       = 0.65;   // cue opens this far before impact
constexpr double kCueBulletTimeScale   = 0.40;   // mild full-color slowdown during active cue
constexpr double kReloadBulletTime     = 0.25;   // greyscale reload bullet-time
constexpr double kSpellEntryTimeScale  = 0.45;   // before Rune 1 completes
constexpr std::array<double, 4> kSpellRuneScales = {0.35, 0.18, 0.06, 0.00};
constexpr int    kMaxComboHits         = 4;      // chained on-beat strikes on same enemy
constexpr double kSwingThresholdMS     = 1.20;   // hand speed threshold for false-swing check

// ---------------------------------------------------------------------------
// Double-precision rigid pose helpers (matches iron::Vec3 & vesper::hands::Pose)
// ---------------------------------------------------------------------------
struct Vec3d {
    double x = 0.0, y = 0.0, z = 0.0;
};

inline Vec3d operator+(Vec3d a, Vec3d b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3d operator-(Vec3d a, Vec3d b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3d operator*(Vec3d a, double s) { return {a.x * s, a.y * s, a.z * s}; }
inline double dot(Vec3d a, Vec3d b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3d cross(Vec3d a, Vec3d b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline double length(Vec3d a) { return std::sqrt(dot(a, a)); }
inline double lengthXZ(Vec3d a) { return std::hypot(a.x, a.z); }
inline Vec3d normalizeXZ(Vec3d a) {
    const double l = lengthXZ(a);
    return l > 1e-9 ? Vec3d{a.x / l, 0.0, a.z / l} : Vec3d{0.0, 0.0, -1.0};
}

struct Quatd {
    double x = 0.0, y = 0.0, z = 0.0, w = 1.0;
};

inline Quatd mul(Quatd a, Quatd b) {
    return {
        a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
        a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
        a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
        a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z
    };
}
inline Quatd conj(Quatd q) { return {-q.x, -q.y, -q.z, q.w}; }
inline Vec3d rotate(Quatd q, Vec3d v) {
    const Vec3d u{q.x, q.y, q.z};
    return v + cross(u, cross(u, v) + v * q.w) * 2.0;
}
inline Quatd yawQuat(double yaw) {
    const double h = yaw * 0.5;
    return {0.0, std::sin(h), 0.0, std::cos(h)};
}

struct RigidPose {
    Vec3d p{};
    Quatd q{};
};

inline Vec3d apply(const RigidPose& t, Vec3d v) { return t.p + rotate(t.q, v); }
inline RigidPose compose(const RigidPose& a, const RigidPose& b) {
    return {apply(a, b.p), mul(a.q, b.q)};
}
inline RigidPose inverse(const RigidPose& a) {
    const Quatd qi = conj(a.q);
    return {rotate(qi, a.p * -1.0), qi};
}
inline vesper::hands::Pose toHandsPose(const RigidPose& r) {
    return {
        iron::Vec3{static_cast<float>(r.p.x), static_cast<float>(r.p.y), static_cast<float>(r.p.z)},
        iron::Quaternion{static_cast<float>(r.q.x), static_cast<float>(r.q.y),
                         static_cast<float>(r.q.z), static_cast<float>(r.q.w)}
    };
}

// ---------------------------------------------------------------------------
// Nocte Tacita beatmap loader (reads audio/rhythm/beatmaps/<id>.json)
// ---------------------------------------------------------------------------
struct BeatmapNote {
    int64_t beat = 0;
    double time_s = 0.0;
    int phrase = 0;
    bool phrase_start = false;
    float energy = 0.0f;
    float accent = 0.0f;
    std::string blade_action;
    std::string gun_action;
    std::string mixed_action;
};

struct Beatmap {
    std::string audio;
    std::vector<BeatmapNote> notes;

    double averagePeriod() const {
        if (notes.size() < 2) return 0.44;
        return (notes.back().time_s - notes.front().time_s) / static_cast<double>(notes.size() - 1);
    }

    // Returns the beat time closest to t_s (or next beat >= t_s if forward_only).
    double nextBeatAfter(double t_s, double min_lead_s = 0.0) const {
        if (notes.empty()) return t_s + std::max(0.44, min_lead_s);
        const double target = t_s + min_lead_s;
        auto it = std::lower_bound(notes.begin(), notes.end(), target,
                                   [](const BeatmapNote& n, double v) { return n.time_s < v; });
        if (it != notes.end()) return it->time_s;
        const double period = averagePeriod();
        const double last = notes.back().time_s;
        const double steps = std::ceil((target - last) / period);
        return last + std::max(1.0, steps) * period;
    }

    double nearestBeatError(double t_s) const {
        if (notes.empty()) return 0.0;
        auto it = std::lower_bound(notes.begin(), notes.end(), t_s,
                                   [](const BeatmapNote& n, double v) { return n.time_s < v; });
        double best = std::numeric_limits<double>::infinity();
        if (it != notes.end()) best = std::min(best, std::abs(it->time_s - t_s));
        if (it != notes.begin()) best = std::min(best, std::abs(std::prev(it)->time_s - t_s));
        return best;
    }
};

inline Beatmap loadBeatmap(const std::filesystem::path& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("Failed to open beatmap: " + path.string());
    const auto j = nlohmann::json::parse(in);
    Beatmap bm;
    bm.audio = j.value("audio", std::string{});
    const auto& arr = j.at("notes");
    bm.notes.reserve(arr.size());
    for (const auto& row : arr) {
        BeatmapNote n;
        n.beat = row.value("beat", int64_t{0});
        n.time_s = row.value("time_s", 0.0);
        n.phrase = row.value("phrase", 0);
        n.phrase_start = row.value("phrase_start", false);
        n.energy = row.value("energy", 0.0f);
        n.accent = row.value("accent", 0.0f);
        if (row.contains("blade") && row["blade"].is_object())
            n.blade_action = row["blade"].value("action", std::string{"rest"});
        if (row.contains("gun") && row["gun"].is_object())
            n.gun_action = row["gun"].value("action", std::string{"rest"});
        if (row.contains("mixed") && row["mixed"].is_object())
            n.mixed_action = row["mixed"].value("action", std::string{"rest"});
        bm.notes.push_back(std::move(n));
    }
    if (bm.notes.size() < 2) throw std::runtime_error("Beatmap has fewer than 2 notes: " + path.string());
    return bm;
}

// ---------------------------------------------------------------------------
// Enums & State Structs
// ---------------------------------------------------------------------------
enum class EnemyAnim { Idle, Walk, Strafe, Tell, Strike, Stagger, Dead };
enum class CueKind { ParryCut, DodgeLane, ProjectileCatch };
enum class CueResolution { Pending, ClearedOnBeat, ClearedOffBeat, Dodged, Missed };
enum class SentencePhase { Exploration, EnemyApproach, CueBulletTime, SameEnemyCombo, EncounterCleared };
enum class BulletTimeMode { None, CueFocus, Reload, Spellcast };

struct PhantomWalls {
    bool locked = false;
    double min_x = -4.5, max_x = 4.5;
    double min_z = -4.5, max_z = 4.5;
    double height_m = 2.4;
    double dissolve_progress = 0.0; // 0 = solid barrier, 1 = dissolved
    int blocked_exit_attempts = 0;

    bool contains(Vec3d p, double margin = 0.25) const {
        return p.x >= min_x + margin && p.x <= max_x - margin &&
               p.z >= min_z + margin && p.z <= max_z - margin;
    }

    Vec3d clampIfLocked(Vec3d p, double margin = 0.25) {
        if (!locked) return p;
        Vec3d out = p;
        out.x = std::clamp(p.x, min_x + margin, max_x - margin);
        out.z = std::clamp(p.z, min_z + margin, max_z - margin);
        if (out.x != p.x || out.z != p.z) ++blocked_exit_attempts;
        return out;
    }
};

struct Enemy {
    int id = 0;
    std::string archetype;
    Vec3d pos{};
    Vec3d vel{};
    double facing_yaw = 0.0;
    double hp = 100.0;
    double max_hp = 100.0;
    double orbit_angle = 0.0;
    double orbit_speed = 0.65;       // rad/s circling speed
    double desired_radius = 2.6;     // m spacing around player
    double strafe_sign = 1.0;
    double anim_phase = 0.0;
    double attack_progress = 0.0;    // 0 -> 1 during Tell/Strike
    double attack_duration_s = 1.10; // world seconds to land strike
    double attack_damage = 18.0;
    double total_travel_m = 0.0;     // cumulative locomotion while alive
    EnemyAnim anim = EnemyAnim::Walk;

    bool alive() const { return hp > 0.0 && anim != EnemyAnim::Dead; }
};

struct Projectile {
    bool active = false;
    int owner_enemy_id = -1;
    Vec3d pos{};
    Vec3d vel{};
    double damage = 15.0;
};

struct RhythmCue {
    int enemy_idx = -1;
    CueKind kind = CueKind::ParryCut;
    double open_time_s = 0.0;
    double beat_time_s = 0.0;
    double close_time_s = 0.0;
    Vec3d target_world_pos{};
    Vec3d dodge_safe_offset{}; // STAGE-space lateral dodge offset for DodgeLane
    CueResolution resolution = CueResolution::Pending;
};

struct NavigationGuide {
    Vec3d recommended_stage_pos{}; // always inside ClearRoom
    Vec3d look_world_target{};
    double target_yaw = 0.0;
    bool has_active_cue = false;
    CueKind cue_kind = CueKind::ParryCut;
};

struct VisualState {
    double time_scale = 1.0;
    bool world_greyscale = false;
    bool player_full_color = true;
    bool time_stopped = false;
    bool walls_locked = false;
    int spell_runes_completed = 0;
};

// ---------------------------------------------------------------------------
// Clear Rhythmic Sentence Controller
// ---------------------------------------------------------------------------
class RhythmSentenceSim {
public:
    RhythmSentenceSim() = default;

    // Configure physical STAGE room using native/physical_room.hpp.
    bool configurePlayspace(const PhysicalRoom& room, dungeon::Playspace stage,
                            std::optional<iron::Vec3> start_head = std::nullopt,
                            float clearance = 0.12f) {
        auto solved = clearWalkingRoom(room, stage, start_head, clearance);
        if (!solved) return false;
        clear_room_ = *solved;
        return true;
    }

    void startEncounter(const Beatmap& bm, std::vector<Enemy> roster,
                        PhantomWalls walls = PhantomWalls{}) {
        beatmap_ = &bm;
        enemies_ = std::move(roster);
        walls_ = walls;
        walls_.locked = true;
        walls_.dissolve_progress = 0.0;
        walls_.blocked_exit_attempts = 0;

        phase_ = SentencePhase::EnemyApproach;
        bullet_mode_ = BulletTimeMode::None;
        time_scale_ = 1.0;
        world_greyscale_ = false;
        player_full_color_ = true;

        real_time_s_ = 0.0;
        world_time_s_ = 0.0;
        music_time_s_ = bm.notes.empty() ? 0.0 : bm.notes.front().time_s;

        player_hp_ = 100.0;
        player_stage_pos_ = {clear_room_.center.x, 1.66, clear_room_.center.z};
        stage_to_world_ = {};
        prev_stage_to_world_ = {};
        frame_delta_ = {};

        active_attacker_idx_ = firstLivingEnemy();
        active_cue_.reset();
        projectile_ = {};

        combo_target_idx_ = -1;
        combo_hits_on_current_ = 0;
        total_combo_hits_ = 0;
        same_enemy_combo_entries_ = 0;
        offbeat_or_dodge_skips_ = 0;

        reload_active_ = false;
        reload_elapsed_s_ = 0.0;
        reload_duration_s_ = 1.60;
        ammo_ = 2;
        max_ammo_ = 6;

        spell_active_ = false;
        spell_runes_completed_ = 0;

        damage_interrupt_count_ = 0;
        max_concurrent_cues_ = 0;
        approach_timer_s_ = 0.45;
        next_cue_kind_idx_ = 0;
    }

    // -----------------------------------------------------------------------
    // Player Actions
    // -----------------------------------------------------------------------

    // Resolve the currently active cue with either a blade/hand clear or a pure dodge.
    // Returns the resulting CueResolution.
    CueResolution submitCueAction(bool is_dodge, double timing_override_s = std::numeric_limits<double>::quiet_NaN()) {
        if (!active_cue_ || active_cue_->resolution != CueResolution::Pending) {
            return CueResolution::Pending;
        }
        const double eval_time = std::isnan(timing_override_s) ? music_time_s_ : timing_override_s;
        const double err = std::abs(eval_time - active_cue_->beat_time_s);
        const int attacker = active_cue_->enemy_idx;

        if (is_dodge) {
            // Pure dodge: skips combo, advances cleanly to next enemy.
            active_cue_->resolution = CueResolution::Dodged;
            finishCueWithoutCombo(attacker);
            return CueResolution::Dodged;
        }

        if (err <= kOnBeatWindowS) {
            // On-beat clear -> Same-Enemy Combo on the SAME enemy!
            active_cue_->resolution = CueResolution::ClearedOnBeat;
            active_cue_.reset();
            projectile_.active = false;
            if (attacker >= 0 && attacker < static_cast<int>(enemies_.size()) && enemies_[attacker].alive()) {
                enemies_[attacker].anim = EnemyAnim::Stagger;
                enemies_[attacker].attack_progress = 0.0;
            }
            phase_ = SentencePhase::SameEnemyCombo;
            combo_target_idx_ = attacker;
            combo_hits_on_current_ = 0;
            ++same_enemy_combo_entries_;
            if (bullet_mode_ == BulletTimeMode::CueFocus) {
                bullet_mode_ = BulletTimeMode::None;
                time_scale_ = 1.0;
            }
            return CueResolution::ClearedOnBeat;
        } else {
            // Normal (off-beat) clear -> skips combo, advances cleanly to next enemy.
            active_cue_->resolution = CueResolution::ClearedOffBeat;
            finishCueWithoutCombo(attacker);
            return CueResolution::ClearedOffBeat;
        }
    }

    // Deliver a chained on-beat strike during SameEnemyCombo.
    // Returns true if the hit landed on combo_target_idx_.
    bool submitComboStrike(double damage = 26.0) {
        if (phase_ != SentencePhase::SameEnemyCombo) return false;
        if (combo_target_idx_ < 0 || combo_target_idx_ >= static_cast<int>(enemies_.size())) return false;
        Enemy& target = enemies_[combo_target_idx_];
        if (!target.alive()) {
            endComboAndAdvance();
            return false;
        }

        target.hp = std::max(0.0, target.hp - damage);
        target.anim = target.hp <= 0.0 ? EnemyAnim::Dead : EnemyAnim::Stagger;
        ++combo_hits_on_current_;
        ++total_combo_hits_;

        if (!target.alive()) {
            checkEncounterCleared();
            if (phase_ != SentencePhase::EncounterCleared) {
                endComboAndAdvance();
            }
        } else if (combo_hits_on_current_ >= kMaxComboHits) {
            endComboAndAdvance();
        }
        return true;
    }

    // End an active combo early (e.g. player stops chaining or misses beat).
    void endComboAndAdvance() {
        if (phase_ != SentencePhase::SameEnemyCombo) return;
        const int prev_target = combo_target_idx_;
        combo_target_idx_ = -1;
        combo_hits_on_current_ = 0;
        if (prev_target >= 0 && prev_target < static_cast<int>(enemies_.size()) && enemies_[prev_target].alive()) {
            enemies_[prev_target].anim = EnemyAnim::Strafe;
        }
        if (!checkEncounterCleared()) {
            active_attacker_idx_ = nextLivingEnemyAfter(prev_target);
            phase_ = SentencePhase::EnemyApproach;
            approach_timer_s_ = 0.55;
        }
    }

    // Initiate ranged weapon reload bullet-time (0.25x, greyscale world, player full color).
    bool beginReload(double duration_s = 1.60) {
        if (phase_ == SentencePhase::Exploration || phase_ == SentencePhase::EncounterCleared) return false;
        reload_active_ = true;
        spell_active_ = false;
        spell_runes_completed_ = 0;
        reload_elapsed_s_ = 0.0;
        reload_duration_s_ = duration_s;
        bullet_mode_ = BulletTimeMode::Reload;
        time_scale_ = kReloadBulletTime;
        world_greyscale_ = true;
        player_full_color_ = true;
        return true;
    }

    // Complete reload cleanly (called automatically when reload_elapsed_s_ >= reload_duration_s_,
    // or manually by VR gesture).
    void completeReload() {
        if (!reload_active_) return;
        reload_active_ = false;
        ammo_ = max_ammo_;
        restoreNormalTime();
    }

    // Initiate spellcasting bullet-time (greyscale world, player full color, damage-interruptible).
    bool beginSpellcast() {
        if (phase_ == SentencePhase::Exploration || phase_ == SentencePhase::EncounterCleared) return false;
        spell_active_ = true;
        reload_active_ = false;
        spell_runes_completed_ = 0;
        bullet_mode_ = BulletTimeMode::Spellcast;
        time_scale_ = kSpellEntryTimeScale;
        world_greyscale_ = true;
        player_full_color_ = true;
        return true;
    }

    // Complete rune 1..4 (1 = Power rune -> 0.35x, 2 -> 0.18x, 3 -> 0.06x, 4 = Final -> 0.00x).
    bool completeSpellRune(int rune_index_1_based) {
        if (!spell_active_) return false;
        if (rune_index_1_based != spell_runes_completed_ + 1) return false;
        if (rune_index_1_based < 1 || rune_index_1_based > 4) return false;
        spell_runes_completed_ = rune_index_1_based;
        time_scale_ = kSpellRuneScales[static_cast<size_t>(rune_index_1_based - 1)];
        world_greyscale_ = true;
        player_full_color_ = true;
        return true;
    }

    // Release the spell: fires arcane bolt at active enemy and resumes 1.0x full-color time.
    bool releaseSpell(double arcane_damage = 45.0) {
        if (!spell_active_) return false;
        const int runes = spell_runes_completed_;
        spell_active_ = false;
        spell_runes_completed_ = 0;
        restoreNormalTime();

        if (runes >= 1 && active_attacker_idx_ >= 0 &&
            active_attacker_idx_ < static_cast<int>(enemies_.size()) &&
            enemies_[active_attacker_idx_].alive()) {
            const double scaled = arcane_damage * (0.5 + 0.25 * static_cast<double>(runes));
            enemies_[active_attacker_idx_].hp = std::max(0.0, enemies_[active_attacker_idx_].hp - scaled);
            if (!enemies_[active_attacker_idx_].alive()) {
                enemies_[active_attacker_idx_].anim = EnemyAnim::Dead;
                active_cue_.reset();
                projectile_.active = false;
                if (!checkEncounterCleared()) {
                    active_attacker_idx_ = nextLivingEnemyAfter(active_attacker_idx_);
                    phase_ = SentencePhase::EnemyApproach;
                    approach_timer_s_ = 0.50;
                }
            }
        }
        return true;
    }

    // Attempt to move the player in world space (clamped by phantom walls when locked).
    Vec3d tryMovePlayerWorld(Vec3d desired_world_pos) {
        return walls_.clampIfLocked(desired_world_pos);
    }

    // Force an enemy to enter its Tell/Strike preparation immediately (helpful for deterministic tests).
    void triggerActiveEnemyAttack(CueKind kind = CueKind::ParryCut) {
        if (phase_ == SentencePhase::EncounterCleared || active_attacker_idx_ < 0) return;
        Enemy& e = enemies_[active_attacker_idx_];
        if (!e.alive()) return;
        openCueForEnemy(active_attacker_idx_, kind);
    }

    // -----------------------------------------------------------------------
    // Simulation Tick
    // -----------------------------------------------------------------------
    void tick(double real_dt) {
        if (!std::isfinite(real_dt) || real_dt <= 0.0) return;
        real_time_s_ += real_dt;

        const double world_dt = real_dt * time_scale_;
        world_time_s_ += world_dt;
        music_time_s_ += world_dt;

        // 1. Update reload timer in real time (player moves at full speed while world is slowed).
        if (reload_active_) {
            reload_elapsed_s_ += real_dt;
            if (reload_elapsed_s_ >= reload_duration_s_) {
                completeReload();
            }
        }

        // 2. Update living enemies using world_dt (exact 0.0 when time_scale == 0.0!).
        const Vec3d player_world = apply(stage_to_world_, player_stage_pos_);
        if (world_dt > 0.0 && phase_ != SentencePhase::EncounterCleared) {
            for (size_t i = 0; i < enemies_.size(); ++i) {
                Enemy& e = enemies_[i];
                if (!e.alive()) continue;

                const Vec3d prev_pos = e.pos;
                e.anim_phase += world_dt * 2.2;

                if (static_cast<int>(i) == active_attacker_idx_ &&
                    (e.anim == EnemyAnim::Tell || e.anim == EnemyAnim::Strike)) {
                    // Attacker lunges slightly toward the player while telegraphing & striking.
                    const Vec3d to_player = normalizeXZ(player_world - e.pos);
                    const double lunge_speed = (e.anim == EnemyAnim::Tell) ? 0.55 : 1.15;
                    e.vel = to_player * lunge_speed;
                    e.pos = walls_.clampIfLocked(e.pos + e.vel * world_dt, 0.45);
                    e.facing_yaw = std::atan2(-to_player.x, -to_player.z);

                    e.attack_progress += world_dt / std::max(0.2, e.attack_duration_s);
                    if (e.attack_progress >= 0.72 && e.anim == EnemyAnim::Tell) {
                        e.anim = EnemyAnim::Strike;
                    }
                    if (e.attack_progress >= 1.0) {
                        // Attack lands!
                        applyPlayerDamage(e.attack_damage);
                        e.attack_progress = 0.0;
                        e.anim = EnemyAnim::Strafe;
                        if (active_cue_ && active_cue_->enemy_idx == static_cast<int>(i)) {
                            active_cue_->resolution = CueResolution::Missed;
                            active_cue_.reset();
                        }
                        if (phase_ == SentencePhase::CueBulletTime) {
                            active_attacker_idx_ = nextLivingEnemyAfter(active_attacker_idx_);
                            phase_ = SentencePhase::EnemyApproach;
                            approach_timer_s_ = 0.55;
                        }
                    }
                } else {
                    // Continuous circling, strafing, and spacing locomotion.
                    e.orbit_angle += e.strafe_sign * e.orbit_speed * world_dt;
                    const double radius = e.desired_radius + 0.25 * std::sin(e.anim_phase * 0.7);
                    const Vec3d target{
                        player_world.x + std::sin(e.orbit_angle) * radius,
                        0.0,
                        player_world.z + std::cos(e.orbit_angle) * radius
                    };
                    const Vec3d step = target - e.pos;
                    const double dist = lengthXZ(step);
                    const double max_step = 1.65 * world_dt;
                    if (dist > 1e-6) {
                        const double move = std::min(dist, max_step);
                        e.vel = Vec3d{step.x / dist, 0.0, step.z / dist} * (move / world_dt);
                        e.pos = walls_.clampIfLocked(e.pos + e.vel * world_dt, 0.45);
                    } else {
                        e.vel = {};
                    }
                    const Vec3d to_player = normalizeXZ(player_world - e.pos);
                    e.facing_yaw = std::atan2(-to_player.x, -to_player.z);
                    if (e.anim != EnemyAnim::Stagger) {
                        e.anim = (static_cast<int>(i) == active_attacker_idx_) ? EnemyAnim::Walk : EnemyAnim::Strafe;
                    }
                }

                e.total_travel_m += lengthXZ(e.pos - prev_pos);
            }

            // Update active projectile (strictly with world_dt -> 0 motion in time stop).
            if (projectile_.active) {
                projectile_.pos = projectile_.pos + projectile_.vel * world_dt;
                if (lengthXZ(projectile_.pos - player_world) < 0.35) {
                    projectile_.active = false;
                    applyPlayerDamage(projectile_.damage);
                }
            }

            // Approach cadence: schedule next attacker's cue when no cue or combo is active.
            if (phase_ == SentencePhase::EnemyApproach && !active_cue_) {
                approach_timer_s_ -= world_dt;
                if (approach_timer_s_ <= 0.0 && active_attacker_idx_ >= 0 &&
                    active_attacker_idx_ < static_cast<int>(enemies_.size()) &&
                    enemies_[active_attacker_idx_].alive()) {
                    constexpr std::array<CueKind, 3> kCycle = {
                        CueKind::ParryCut, CueKind::DodgeLane, CueKind::ProjectileCatch
                    };
                    openCueForEnemy(active_attacker_idx_, kCycle[next_cue_kind_idx_ % kCycle.size()]);
                    ++next_cue_kind_idx_;
                }
            }
        }

        // 3. Phantom wall dissolve animation after encounter clear.
        if (!walls_.locked && walls_.dissolve_progress < 1.0) {
            walls_.dissolve_progress = std::min(1.0, walls_.dissolve_progress + real_dt * 1.5);
        }

        // 4. Update stage-to-world playspace navigation transform & frameChange().
        updateStageNavigation(real_dt);

        // Track invariant: at most 1 active cue at a time.
        const int current_cues = active_cue_.has_value() ? 1 : 0;
        max_concurrent_cues_ = std::max(max_concurrent_cues_, current_cues);
    }

    // -----------------------------------------------------------------------
    // Queries & Invariants
    // -----------------------------------------------------------------------
    SentencePhase phase() const { return phase_; }
    BulletTimeMode bulletTimeMode() const { return bullet_mode_; }
    VisualState visualState() const {
        return VisualState{
            time_scale_,
            world_greyscale_,
            player_full_color_,
            time_scale_ == 0.0,
            walls_.locked,
            spell_runes_completed_
        };
    }

    double timeScale() const { return time_scale_; }
    bool worldGreyscale() const { return world_greyscale_; }
    bool playerFullColor() const { return player_full_color_; }
    double playerHp() const { return player_hp_; }
    int ammo() const { return ammo_; }
    bool reloadActive() const { return reload_active_; }
    bool spellActive() const { return spell_active_; }
    int spellRunesCompleted() const { return spell_runes_completed_; }
    int activeAttackerIdx() const { return active_attacker_idx_; }
    int comboTargetIdx() const { return combo_target_idx_; }
    int comboHitsOnCurrent() const { return combo_hits_on_current_; }
    int totalComboHits() const { return total_combo_hits_; }
    int sameEnemyComboEntries() const { return same_enemy_combo_entries_; }
    int offbeatOrDodgeSkips() const { return offbeat_or_dodge_skips_; }
    int damageInterruptCount() const { return damage_interrupt_count_; }
    int maxConcurrentCues() const { return max_concurrent_cues_; }
    double musicTime() const { return music_time_s_; }
    double worldTime() const { return world_time_s_; }
    double realTime() const { return real_time_s_; }

    const std::optional<RhythmCue>& activeCue() const { return active_cue_; }
    const std::vector<Enemy>& enemies() const { return enemies_; }
    const Projectile& projectile() const { return projectile_; }
    const PhantomWalls& phantomWalls() const { return walls_; }
    const ClearRoom& clearRoom() const { return clear_room_; }
    const NavigationGuide& navigationGuide() const { return nav_guide_; }

    // Stage-to-world rigid transform and per-frame delta (matches rhythm_motion.hpp).
    RigidPose stageToWorld() const { return stage_to_world_; }
    RigidPose frameChange() const { return frame_delta_; }
    vesper::hands::Pose frameChangeHandsPose() const { return toHandsPose(frame_delta_); }

    double stageReturnErrorM() const {
        return length(stage_to_world_.p);
    }

    int livingEnemies() const {
        int n = 0;
        for (const auto& e : enemies_) if (e.alive()) ++n;
        return n;
    }

    double minEnemyTravelM() const {
        if (enemies_.empty()) return 0.0;
        double m = std::numeric_limits<double>::infinity();
        for (const auto& e : enemies_) m = std::min(m, e.total_travel_m);
        return m;
    }

private:
    void restoreNormalTime() {
        if (active_cue_.has_value() && phase_ == SentencePhase::CueBulletTime) {
            bullet_mode_ = BulletTimeMode::CueFocus;
            time_scale_ = kCueBulletTimeScale;
        } else {
            bullet_mode_ = BulletTimeMode::None;
            time_scale_ = 1.0;
        }
        world_greyscale_ = false;
        player_full_color_ = true;
    }

    void applyPlayerDamage(double dmg) {
        player_hp_ = std::max(0.0, player_hp_ - dmg);
        // CRITICAL RULE: Taking damage IMMEDIATELY ends reload/spell/cue bullet-time!
        if (bullet_mode_ == BulletTimeMode::Reload ||
            bullet_mode_ == BulletTimeMode::Spellcast ||
            bullet_mode_ == BulletTimeMode::CueFocus) {
            ++damage_interrupt_count_;
        }
        reload_active_ = false;
        spell_active_ = false;
        spell_runes_completed_ = 0;
        bullet_mode_ = BulletTimeMode::None;
        time_scale_ = 1.0;
        world_greyscale_ = false;
        player_full_color_ = true;
    }

    void openCueForEnemy(int idx, CueKind kind) {
        Enemy& e = enemies_[idx];
        e.anim = EnemyAnim::Tell;
        e.attack_progress = 0.0;
        e.attack_duration_s = 1.05;

        const double beat_t = beatmap_ ? beatmap_->nextBeatAfter(music_time_s_, kCueWindowLeadS)
                                       : (music_time_s_ + kCueWindowLeadS);
        RhythmCue cue;
        cue.enemy_idx = idx;
        cue.kind = kind;
        cue.open_time_s = music_time_s_;
        cue.beat_time_s = beat_t;
        cue.close_time_s = beat_t + kOnBeatWindowS * 2.0;
        cue.target_world_pos = {e.pos.x, 1.35, e.pos.z};
        cue.dodge_safe_offset = {0.35 * e.strafe_sign, 0.0, 0.0};
        cue.resolution = CueResolution::Pending;
        active_cue_ = cue;

        if (kind == CueKind::ProjectileCatch) {
            const Vec3d player_world = apply(stage_to_world_, player_stage_pos_);
            const Vec3d dir = normalizeXZ(player_world - e.pos);
            projectile_.active = true;
            projectile_.owner_enemy_id = e.id;
            projectile_.pos = {e.pos.x, 1.35, e.pos.z};
            projectile_.vel = dir * 2.4;
            projectile_.damage = 16.0;
        }

        phase_ = SentencePhase::CueBulletTime;
        // Only enter CueFocus if player isn't already in Reload or Spellcast bullet-time.
        if (bullet_mode_ == BulletTimeMode::None) {
            bullet_mode_ = BulletTimeMode::CueFocus;
            time_scale_ = kCueBulletTimeScale;
            world_greyscale_ = false;
            player_full_color_ = true;
        }
    }

    void finishCueWithoutCombo(int attacker) {
        active_cue_.reset();
        projectile_.active = false;
        ++offbeat_or_dodge_skips_;
        if (attacker >= 0 && attacker < static_cast<int>(enemies_.size()) && enemies_[attacker].alive()) {
            enemies_[attacker].anim = EnemyAnim::Strafe;
            enemies_[attacker].attack_progress = 0.0;
        }
        combo_target_idx_ = -1;
        combo_hits_on_current_ = 0;
        if (bullet_mode_ == BulletTimeMode::CueFocus) {
            bullet_mode_ = BulletTimeMode::None;
            time_scale_ = 1.0;
        }
        if (!checkEncounterCleared()) {
            active_attacker_idx_ = nextLivingEnemyAfter(attacker);
            phase_ = SentencePhase::EnemyApproach;
            approach_timer_s_ = 0.50;
        }
    }

    bool checkEncounterCleared() {
        if (livingEnemies() > 0) return false;
        phase_ = SentencePhase::EncounterCleared;
        walls_.locked = false;
        active_cue_.reset();
        projectile_.active = false;
        reload_active_ = false;
        spell_active_ = false;
        spell_runes_completed_ = 0;
        bullet_mode_ = BulletTimeMode::None;
        time_scale_ = 1.0;
        world_greyscale_ = false;
        player_full_color_ = true;
        combo_target_idx_ = -1;
        return true;
    }

    int firstLivingEnemy() const {
        for (size_t i = 0; i < enemies_.size(); ++i) {
            if (enemies_[i].alive()) return static_cast<int>(i);
        }
        return -1;
    }

    int nextLivingEnemyAfter(int current) const {
        if (enemies_.empty()) return -1;
        const int n = static_cast<int>(enemies_.size());
        for (int step = 1; step <= n; ++step) {
            const int idx = (std::max(0, current) + step) % n;
            if (enemies_[idx].alive()) return idx;
        }
        return -1;
    }

    void updateStageNavigation(double real_dt) {
        prev_stage_to_world_ = stage_to_world_;

        if (phase_ == SentencePhase::EncounterCleared || phase_ == SentencePhase::Exploration) {
            // Smoothly return stage_to_world_ to exact STAGE anchor (identity).
            const double alpha = std::min(1.0, real_dt * 6.0);
            stage_to_world_.p = stage_to_world_.p * (1.0 - alpha);
            if (length(stage_to_world_.p) < 1e-4) stage_to_world_.p = {};
            stage_yaw_ = stage_yaw_ * (1.0 - alpha);
            if (std::abs(stage_yaw_) < 1e-4) stage_yaw_ = 0.0;
            stage_to_world_.q = yawQuat(stage_yaw_);

            nav_guide_.recommended_stage_pos = {clear_room_.center.x, 0.0, clear_room_.center.z};
            nav_guide_.has_active_cue = false;
        } else if (active_attacker_idx_ >= 0 && active_attacker_idx_ < static_cast<int>(enemies_.size())) {
            const Enemy& target = enemies_[active_attacker_idx_];
            const double half_w = std::max(0.15, static_cast<double>(clear_room_.area.width) * 0.5 - 0.10);
            const double half_d = std::max(0.15, static_cast<double>(clear_room_.area.depth) * 0.5 - 0.10);

            // Guide player within clear_room_ toward the active cue/enemy.
            Vec3d desired_stage = {clear_room_.center.x, 0.0, clear_room_.center.z};
            if (active_cue_ && active_cue_->kind == CueKind::DodgeLane) {
                desired_stage = desired_stage + active_cue_->dodge_safe_offset;
            } else {
                const Vec3d to_enemy = normalizeXZ(target.pos - apply(stage_to_world_, player_stage_pos_));
                desired_stage = desired_stage + to_enemy * 0.25;
            }
            desired_stage.x = std::clamp(desired_stage.x,
                                         static_cast<double>(clear_room_.center.x) - half_w,
                                         static_cast<double>(clear_room_.center.x) + half_w);
            desired_stage.z = std::clamp(desired_stage.z,
                                         static_cast<double>(clear_room_.center.z) - half_d,
                                         static_cast<double>(clear_room_.center.z) + half_d);

            // Gently orient & slide the stage rig toward combat engagement while keeping bounds locked.
            const Vec3d desired_rig_p = walls_.clampIfLocked(
                {std::clamp(target.pos.x * 0.12, -0.6, 0.6), 0.0, std::clamp(target.pos.z * 0.12, -0.6, 0.6)}, 0.5);
            const Vec3d look_dir = normalizeXZ(target.pos - desired_rig_p);
            const double desired_yaw = std::atan2(-look_dir.x, -look_dir.z);

            const double alpha = std::min(1.0, real_dt * 3.5);
            stage_to_world_.p = stage_to_world_.p + (desired_rig_p - stage_to_world_.p) * alpha;
            stage_yaw_ += std::remainder(desired_yaw - stage_yaw_, 2.0 * 3.14159265358979323846) * alpha;
            stage_to_world_.q = yawQuat(stage_yaw_);

            nav_guide_.recommended_stage_pos = desired_stage;
            nav_guide_.look_world_target = {target.pos.x, 1.35, target.pos.z};
            nav_guide_.target_yaw = desired_yaw;
            nav_guide_.has_active_cue = active_cue_.has_value();
            if (active_cue_) nav_guide_.cue_kind = active_cue_->kind;
        }

        // Exact frameChange() matching native/rhythm_motion.hpp:
        // delta * prev == current  =>  delta.q = current.q * conj(prev.q),
        //                              delta.p = current.p - rotate(delta.q, prev.p)
        frame_delta_.q = mul(stage_to_world_.q, conj(prev_stage_to_world_.q));
        frame_delta_.p = stage_to_world_.p - rotate(frame_delta_.q, prev_stage_to_world_.p);
    }

    const Beatmap* beatmap_ = nullptr;
    ClearRoom clear_room_{iron::Vec3{0.f, 0.f, 0.f}, dungeon::Playspace{2.2f, 2.2f}};
    PhantomWalls walls_{};
    std::vector<Enemy> enemies_;
    Projectile projectile_{};
    std::optional<RhythmCue> active_cue_;
    NavigationGuide nav_guide_{};

    SentencePhase phase_ = SentencePhase::Exploration;
    BulletTimeMode bullet_mode_ = BulletTimeMode::None;
    double time_scale_ = 1.0;
    bool world_greyscale_ = false;
    bool player_full_color_ = true;

    double real_time_s_ = 0.0;
    double world_time_s_ = 0.0;
    double music_time_s_ = 0.0;
    double approach_timer_s_ = 0.0;

    double player_hp_ = 100.0;
    Vec3d player_stage_pos_{0.0, 1.66, 0.0};
    double stage_yaw_ = 0.0;
    RigidPose stage_to_world_{};
    RigidPose prev_stage_to_world_{};
    RigidPose frame_delta_{};

    int active_attacker_idx_ = -1;
    int combo_target_idx_ = -1;
    int combo_hits_on_current_ = 0;
    int total_combo_hits_ = 0;
    int same_enemy_combo_entries_ = 0;
    int offbeat_or_dodge_skips_ = 0;
    int next_cue_kind_idx_ = 0;

    bool reload_active_ = false;
    double reload_elapsed_s_ = 0.0;
    double reload_duration_s_ = 1.60;
    int ammo_ = 2;
    int max_ammo_ = 6;

    bool spell_active_ = false;
    int spell_runes_completed_ = 0;

    int damage_interrupt_count_ = 0;
    int max_concurrent_cues_ = 0;
};

} // namespace vesper::vr::sentence
