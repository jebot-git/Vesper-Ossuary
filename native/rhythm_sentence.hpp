#pragma once
// Native Clear Rhythmic Sentence controller for Vesper Ossuary.
// Coordinates:
//   1. Single-cue rhythmic sentence (at most 1 active cue at a time) with branching:
//      - On-beat cue clear -> Same-Enemy Combo (chained follow-ups on the same staggered enemy)
//      - Off-beat clear or pure dodge -> skip combo, advance cleanly to the next living enemy
//   2. Phantom walls locking the encounter arena while enemies remain alive, dissolving on clear
//   3. Reload bullet-time (~0.25x, greyscale world, player full color, damage-interruptible)
//   4. Spellcasting progressive slowdown (0.45x -> 0.35x -> 0.18x -> 0.06x -> 0.00x complete time stop)
//      with the same greyscale-world and damage-interruption rules
#include "math.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace vesper::vr::sentence {

inline constexpr float kCueBulletTimeScale   = 0.40f;
inline constexpr float kReloadBulletTime     = 0.25f;
inline constexpr float kSpellEntryTimeScale  = 0.45f;
inline constexpr std::array<float, 4> kSpellRuneScales = {0.35f, 0.18f, 0.06f, 0.00f};
inline constexpr int   kMaxComboHits         = 4;

enum class Phase { Idle, Approach, CueBulletTime, SameEnemyCombo, Cleared };
enum class BulletTimeMode { None, CueFocus, Reload, Spellcast };

struct Bounds {
    float minX = -4.5f, maxX = 4.5f;
    float minZ = -4.5f, maxZ = 4.5f;
    bool valid = false;

    iron::Vec3 clamp(iron::Vec3 p, float margin = 0.25f) const {
        if (!valid) return p;
        const float loX = std::min(minX + margin, (minX + maxX) * 0.5f);
        const float hiX = std::max(maxX - margin, (minX + maxX) * 0.5f);
        const float loZ = std::min(minZ + margin, (minZ + maxZ) * 0.5f);
        const float hiZ = std::max(maxZ - margin, (minZ + maxZ) * 0.5f);
        p.x = std::clamp(p.x, loX, hiX);
        p.z = std::clamp(p.z, loZ, hiZ);
        return p;
    }
};

struct Controller {
    Phase phase = Phase::Idle;
    BulletTimeMode bulletMode = BulletTimeMode::None;

    // 0 = lead resident, 1 = flank[0], 2 = flank[1]
    int activeAttacker = 0;
    int comboTarget = -1;
    int comboHits = 0;
    bool cueActive = false;
    int cueOwner = -1;

    float timeScale = 1.0f;
    float worldDesaturate = 0.0f;
    bool playerFullColor = true;

    bool wallsLocked = false;
    float wallAlpha = 0.0f;
    Bounds arena{};

    bool reloadInterrupted = false;
    bool spellInterrupted = false;
    int spellRunesCompleted = 0;
    int damageInterruptCount = 0;
    int sameEnemyComboEntries = 0;
    int offbeatOrDodgeSkips = 0;

    void reset() {
        *this = {};
    }

    void beginEncounter(int firstLiving, Bounds bounds) {
        phase = Phase::Approach;
        activeAttacker = firstLiving >= 0 ? firstLiving : 0;
        comboTarget = -1;
        comboHits = 0;
        cueActive = false;
        cueOwner = -1;
        wallsLocked = true;
        arena = bounds;
    }

    void endEncounter(bool cleared) {
        phase = cleared ? Phase::Cleared : Phase::Idle;
        comboTarget = -1;
        comboHits = 0;
        cueActive = false;
        cueOwner = -1;
        wallsLocked = false;
        if (bulletMode == BulletTimeMode::CueFocus) {
            bulletMode = BulletTimeMode::None;
            timeScale = 1.0f;
        }
    }

    // Ensure activeAttacker points to a living enemy slot (0..2).
    void ensureLivingAttacker(const std::array<bool, 3>& alive) {
        if (activeAttacker >= 0 && activeAttacker < 3 && alive[size_t(activeAttacker)]) return;
        for (int i = 0; i < 3; ++i) {
            if (alive[size_t(i)]) {
                activeAttacker = i;
                return;
            }
        }
        activeAttacker = -1;
    }

    int nextLivingAfter(int slot, const std::array<bool, 3>& alive) const {
        for (int step = 1; step <= 3; ++step) {
            const int candidate = (std::max(0, slot) + step) % 3;
            if (alive[size_t(candidate)]) return candidate;
        }
        return -1;
    }

    bool canPresentCue(int attacker) const {
        if (phase == Phase::SameEnemyCombo) return false;
        if (cueActive && cueOwner != attacker) return false;
        return true;
    }

    void onCuePrepared(int attacker) {
        cueActive = true;
        cueOwner = attacker;
        activeAttacker = attacker;
        phase = Phase::CueBulletTime;
    }

    void onCueEndedWithoutClear(int attacker, const std::array<bool, 3>& alive) {
        if (cueOwner == attacker) {
            cueActive = false;
            cueOwner = -1;
        }
        if (phase == Phase::CueBulletTime) {
            phase = Phase::Approach;
            const int next = nextLivingAfter(attacker, alive);
            if (next >= 0) activeAttacker = next;
        }
    }

    // Branching resolution:
    //   - onBeat && !dodged -> SameEnemyCombo on attacker
    //   - off-beat clear OR dodge -> skip combo, advance to next living enemy
    void onCueResolved(int attacker, bool onBeat, bool dodged, const std::array<bool, 3>& alive) {
        cueActive = false;
        cueOwner = -1;
        if (onBeat && !dodged && attacker >= 0 && attacker < 3 && alive[size_t(attacker)]) {
            phase = Phase::SameEnemyCombo;
            comboTarget = attacker;
            comboHits = 0;
            activeAttacker = attacker;
            ++sameEnemyComboEntries;
        } else {
            comboTarget = -1;
            comboHits = 0;
            ++offbeatOrDodgeSkips;
            const int next = nextLivingAfter(attacker, alive);
            if (next >= 0) {
                activeAttacker = next;
                phase = Phase::Approach;
            } else {
                endEncounter(true);
            }
        }
    }

    // Register a follow-up strike during SameEnemyCombo.
    bool onComboHit(int targetSlot, const std::array<bool, 3>& alive) {
        if (phase != Phase::SameEnemyCombo || targetSlot != comboTarget) return false;
        ++comboHits;
        const bool targetStillAlive = targetSlot >= 0 && targetSlot < 3 && alive[size_t(targetSlot)];
        if (!targetStillAlive || comboHits >= kMaxComboHits) {
            finishCombo(alive);
        }
        return true;
    }

    void finishCombo(const std::array<bool, 3>& alive) {
        const int prev = comboTarget >= 0 ? comboTarget : activeAttacker;
        comboTarget = -1;
        comboHits = 0;
        const int next = nextLivingAfter(prev, alive);
        if (next >= 0) {
            activeAttacker = next;
            phase = Phase::Approach;
        } else {
            endEncounter(true);
        }
    }

    // CRITICAL RULE: Taking damage immediately terminates bullet-time and restores full color.
    void onPlayerDamaged(bool reloadActiveNow, bool spellActiveNow) {
        if (bulletMode != BulletTimeMode::None) {
            ++damageInterruptCount;
        }
        if (reloadActiveNow) reloadInterrupted = true;
        if (spellActiveNow) spellInterrupted = true;
        bulletMode = BulletTimeMode::None;
        timeScale = 1.0f;
        worldDesaturate = 0.0f;
        playerFullColor = true;
        spellRunesCompleted = 0;
    }

    void updateBulletTime(float dt, bool combatActive, bool reloadActive, bool spellActive, int completedRunes) {
        if (!reloadActive) reloadInterrupted = false;
        if (!spellActive) spellInterrupted = false;

        const bool effectiveSpell = spellActive && !spellInterrupted;
        const bool effectiveReload = reloadActive && !reloadInterrupted;

        if (effectiveSpell) {
            bulletMode = BulletTimeMode::Spellcast;
            spellRunesCompleted = std::clamp(completedRunes, 0, 4);
            timeScale = spellRunesCompleted == 0
                ? kSpellEntryTimeScale
                : kSpellRuneScales[size_t(spellRunesCompleted - 1)];
            worldDesaturate = 1.0f;
            playerFullColor = true;
        } else if (effectiveReload) {
            bulletMode = BulletTimeMode::Reload;
            spellRunesCompleted = 0;
            timeScale = kReloadBulletTime;
            worldDesaturate = 1.0f;
            playerFullColor = true;
        } else if (combatActive && cueActive && phase == Phase::CueBulletTime) {
            bulletMode = BulletTimeMode::CueFocus;
            spellRunesCompleted = 0;
            timeScale = kCueBulletTimeScale;
            worldDesaturate = 0.0f;
            playerFullColor = true;
        } else {
            bulletMode = BulletTimeMode::None;
            spellRunesCompleted = 0;
            timeScale = 1.0f;
            worldDesaturate = 0.0f;
            playerFullColor = true;
        }

        // Animate phantom wall lock / dissolve cleanly in real time.
        const float targetAlpha = wallsLocked ? 1.0f : 0.0f;
        const float rate = wallsLocked ? 3.0f : 1.8f;
        if (wallAlpha < targetAlpha) wallAlpha = std::min(targetAlpha, wallAlpha + dt * rate);
        else if (wallAlpha > targetAlpha) wallAlpha = std::max(targetAlpha, wallAlpha - dt * rate);
    }

    bool timeStopped() const {
        return bulletMode == BulletTimeMode::Spellcast && timeScale <= 0.0001f;
    }
};

} // namespace vesper::vr::sentence
