# Clear Rhythmic Sentence — VR Combat Architecture

This design replaces cluttered multi-cue rhythm combat with a **single clear rhythmic sentence** anchored to the *Nocte Tacita* beatmaps, physical STAGE playspace navigation (`native/physical_room.hpp`), phantom encounter barriers, and selective greyscale bullet-time for reloading and 4-rune spellcasting.

---

## 1. Core State Machine

```mermaid
stateDiagram-v2
    [*] --> Exploration
    Exploration --> CombatFlow : Encounter start\n(Phantom Walls LOCKED)

    state CombatFlow {
        [*] --> EnemyApproach
        EnemyApproach --> CueBulletTime : Active attacker enters Tell\n(1 clear cue presented)
        CueBulletTime --> SameEnemyCombo : Cue cleared ON BEAT\n(combo_target = attacker)
        CueBulletTime --> EnemyApproach : Cue cleared OFF-BEAT or DODGED\n(0 combo hits -> next enemy)
        CueBulletTime --> EnemyApproach : Cue missed (player hit)\n(-> next enemy)
        SameEnemyCombo --> SameEnemyCombo : Chained on-beat hit\n(same enemy, up to 4 hits)
        SameEnemyCombo --> EnemyApproach : Combo complete or enemy dies\n(-> next living enemy)
    }

    CombatFlow --> ReloadBulletTime : Begin Reload\n(0.25x, world greyscale)
    ReloadBulletTime --> CombatFlow : Reload finished OR Damage taken\n(immediate 1.0x, full color)

    CombatFlow --> SpellBulletTime : Begin Spellcast\n(world greyscale, progressive slowdown)
    SpellBulletTime --> TimeStop : Final Rune 4/4 completed\n(0.00x world_dt == 0)
    SpellBulletTime --> CombatFlow : Damage taken during Runes 0..3\n(immediate 1.0x, full color)
    TimeStop --> CombatFlow : Spell released\n(1.0x, full color)

    CombatFlow --> EncounterCleared : All enemies defeated\n(Phantom Walls UNLOCKED)
    EncounterCleared --> Exploration : Stage anchor return (0.0 m error)
```

---

## 2. The Five Mechanics

### 2.1 Clear Rhythmic Sentence (1 Active Cue, Living Enemies, Branching Resolution)
- **Continuous Enemy Locomotion & Animation**: Every living enemy continuously circles, strafes, adjusts spacing, and animates (`Idle`, `Walk`, `Strafe`, `Tell`, `Strike`, `Stagger`, `Dead`). Enemies are never frozen statues during combat (except during `0.00×` complete time stop).
- **One Active Cue at a Time**: Only the currently scheduled attacker (`active_attacker_idx`) presents a rhythm cue (`ParryCut`, `DodgeLane`, or `ProjectileCatch`) when it prepares its attack (`Tell`), entering mild cue bullet-time (`0.40×`, full color) so the player reads one uncluttered call-and-response.
- **Branching Resolution**:
  - **On-Beat Clear** (`|t - beat_time| <= 0.125 s`): Enters `SameEnemyCombo`, locking `combo_target == active_attacker_idx` for multiple consecutive on-beat strikes against the **same** enemy until the chain finishes or the enemy dies.
  - **Normal (Off-Beat) Clear or Pure Dodge**: Skips the combo entirely (`0` combo hits) and advances immediately to the **next living enemy's** attack and cue.

### 2.2 Playspace Navigation & `frameChange` Invariance
- Queries `vesper::vr::clearWalkingRoom` (`native/physical_room.hpp`) against the measured STAGE bounds to establish the safe walking rectangle.
- Computes a live `NavigationGuide` (clamped foot target inside `clear_room`, gaze bearing toward the active attacker/cue, and hand action prompt) so the player always knows where to step, look, and act.
- Exposes a rigid stage-to-world transform with per-frame `frameChange()` (`delta.q`, `delta.p` matching `native/rhythm_motion.hpp`). Subtracting `frameChange()` guarantees stationary STAGE-space hands produce `< 1e-4 m` world-relative displacement (`0` false swings).
- On encounter clear, the stage transform returns cleanly to the STAGE anchor (`0.0 m` error).

### 2.3 Phantom Walls Locking the Encounter Area
- Starting an encounter locks gothic **phantom walls** around the arena perimeter (`walls_locked = true`), clamping/blocking player exit while any enemy remains alive.
- Defeating the final enemy dissolves the phantom walls (`walls_locked = false`), restoring free dungeon traversal.

### 2.4 Reload Bullet-Time (Greyscale World, Damage-Interruptible)
- Initiating a ranged reload (revolver cylinder or rifle lever) enters `0.25×` world bullet-time with `world_greyscale = true` and `player_full_color = true`.
- Enemy attacks and projectiles **continue advancing** at `world_dt = real_dt * 0.25` and **can still land** if the player stalls.
- **Taking damage immediately cancels bullet-time** (`time_scale = 1.0`, `world_greyscale = false`, reload aborted).

### 2.5 Spellcasting Bullet-Time (Progressive Slowdown → Complete Time Stop)
- Drawing a spell enters the same greyscale-world bullet-time (`world_greyscale = true`, `player_full_color = true`) with the **exact same damage-interruption rule** during early runes.
- Completing each rune slows world time monotonically until the final rune halts time completely:

| Stage | Rune | `time_scale` | World Motion | Vulnerable to Damage |
| --- | --- | ---: | --- | --- |
| Entry | Drawing Rune 1 | `0.45×` | Slow | Yes (interrupts to `1.0×`) |
| Rune 1 | **Power rune** completed | `0.35×` | Slower | Yes (interrupts to `1.0×`) |
| Rune 2 | Second rune completed | `0.18×` | Very slow | Yes (interrupts to `1.0×`) |
| Rune 3 | Third rune completed | `0.06×` | Near-frozen | Yes (interrupts to `1.0×`) |
| Rune 4 | **Final rune** completed | **`0.00×`** | **Frozen (`world_dt == 0.0`)** | No (world stopped) |
| Release | Spell cast & released | `1.00×` | Normal | Normal |

---

## 3. Native C++20 Integration & Verification

- Header: `prototypes/rhythm_sentence/rhythm_sentence.hpp` (`namespace vesper::vr::sentence`), directly compatible with `native/physical_room.hpp` and `native/rhythm_game.hpp`.
- Simulation harness: `prototypes/rhythm_sentence/check_sim.cpp`, loading real *Nocte Tacita* beatmaps (`694b8e5c-3515-49f2-a540-ea9ee5344647.json` and `a92ed4c9-2d86-4679-a5c9-7db4556a3a1e.json`) and asserting Scenarios A–E with zero compiler warnings.
