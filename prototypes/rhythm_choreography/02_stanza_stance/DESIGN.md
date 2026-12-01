# Prototype 02 — Stanza Stance-Wheel (4-Quadrant Call-and-Response)

## 1. Concept Overview

**Stanza Stance-Wheel** organizes Vesper Ossuary's rhythmic encounters around a 4-quadrant radial call-and-response stage (**N** Lead, **E** Right Flanker, **S** Rear/Overhead Vault Threat, **W** Left Flanker) locked to 8-beat musical phrases (*stanzas*). Every 8-beat phrase locks a combat stance (**Blade Duel**, **Gun-Fu**, **Arcane Weave**, **Heavy Cleave**) chosen from the track's `performance` metadata (`energy`, `accent`, `phrase`, `phrase_start`).

| Pillar | Mechanism | Key Parameters |
|---|---|---|
| **Beatmap** | 4-quadrant radial wheel, 8-beat stance locks | `N / E / S / W`, `flankLane()` steals, `onBeat()` `min(0.125s, 0.24*period/rate)` |
| **Bullet Time** | **Breath-Hold Stasis** (reload / spellcast) | `0.15x` world dilation, `0.48s` heartbeat sub-pulse, `1.25x` catch-up surge on sub-pulse completion |
| **Acrobatics** | **Vault & Aerial Somersaults** | Pillar/shoulder launch, apex slow-mo window (`t ∈ [0.32, 0.62]`), `<= 2.22 m` eye ceiling (`2.32 m` vault), `2.0 m` aisle |
| **Playspace Return** | **Heroic Hold + Downbeat Blink-Anchor** | 1-beat hold + STAGE compass vignette → exact downbeat blink to saved `anchor` (zero vestibular drift) |

---

## 2. Beatmap & 4-Quadrant Stance-Wheel

### Stance Locking (8-Beat Stanzas)
Each beat `b` belongs to stanza `s = b / 8` (and respects `performance.phrase_start` when present). At the stanza boundary, the stance locks for all 8 beats based on the phrase anchor's `energy` and `accent`:

- `energy >= 0.72` and `accent >= 0.62` → **Heavy Cleave** (`Kit::HeavyBlade`)
- `energy >= 0.60` → **Gun-Fu** (`Kit::Gun`)
- `accent >= 0.55` or `(s % 4 == 2)` → **Arcane Weave** (`Kit::Mixed`, rune-cast + strike)
- Otherwise → **Blade Duel** (`Kit::Blade`)

(If consecutive stanzas would repeat identically across 4 phrases, a deterministic stanza rotation ensures all 4 stances appear during a full 32-beat chorus.)

### Quadrant Call-and-Response Routing
- **Even beats (`b % 2 == 0`) — Scored Call/Response**:
  - Default target: **North (0°, Lead)** using `Conductor::challenge(seed, b, stanceKit)`.
  - **Flanker Steal**: when `flankLane(perf, note)` returns `0` or `1`, the beat routes to **East (+90°)** or **West (-90°)**.
  - **Rear / Overhead Call (South, 180°)**: triggered on stanza beat `6` when `energy >= 0.68` or `accent >= 0.65` (or during **Heavy Cleave** crest), telegraphing a vault-somersault over the lead/pillar to confront the rear threat.
- **Odd beats (`b % 2 == 1`) — Acrobatic Travel**:
  - Transitions the player along a vault or somersault arc toward the next quadrant's landing station, completing by `t = 0.72` of the beat so the final `28%` of the beat is calm for physical strike alignment.

---

## 3. Bullet Time — Breath-Hold Stasis

### Triggers
- **Ranged Reload**: `ReloadGesture::Carry` / `ReloadGesture::Seat` or an active `BreechFlick` opening the breech.
- **Arcane Casting**: `Caster::Writing` or `Caster::Aiming`.

### Dilation Curve & Heartbeat Sub-Pulse
1. **Ease-In (`0 -> 0.065 s` real time)**: World time scale `r(t)` interpolates via smoothstep from `1.0x` down to `0.15x`.
2. **Stasis Hold (`r = 0.15x`, max `2.8 s` real time)**:
   - A physiological **heartbeat sub-pulse** ticks every `T_hb = 0.48 s` real time (lub at `φ = 0.0`, dub at `φ = 0.22`).
   - A completion window of `±0.11 s` around `φ = 0` marks an **on-pulse completion**.
3. **Completion & 1.25x Catch-Up Surge**:
   - **On-pulse completion**: enters `Surge` state at `r = 1.25x` (`surgeRate = 1.25`) until the next musical downbeat (`untilBeat <= 0.02 s` or `1.0` beat elapsed), then phase-locks cleanly back to `1.0x`.
   - **Off-pulse or timeout exit**: ramps smoothly from `0.15x` to `1.0x` over `0.12 s` with no surge.

### Audio Behavior
- Music `playbackRate` tracks `clamp(r, 0.35, 1.25)` (pitched down during stasis without stalling Web Audio buffers) and sweeps a biquad lowpass filter from `18,000 Hz` down to `420 Hz`.
- Synthesized sub-bass lub-dub (`58 Hz` → `46 Hz`) plays on each heartbeat sub-pulse so the player can time the reload snap or spell release by ear.

---

## 4. Acrobatics — Vault & Aerial Somersaults

### Maneuver Grammar
- **Shoulder / Pillar Vault (`Vault`)**: Fast upright parabolic launch over an enemy flank or dungeon pillar when moving between adjacent quadrants (`±90°`). Max eye lift `0.36 m`, zero pitch inversion.
- **Aerial Somersault (`Somersault`)**: Full `360°` pitch-forward somersault (`axis = {1, 0, 0}`) when crossing `180°` (N ↔ S) or on high-energy crest phrases (`energy >= 0.70`), subject to anti-consecutive-inversion comfort rules (never two somersaults back-to-back).
- **Apex Slow-Mo Aim Window**: For `u ∈ [0.32, 0.62]` of a `Vault` or `Somersault`, if Breath-Hold Stasis is not already active, effective time scale dips smoothly to `0.40x` (`apexRate`) so the player can aim a mid-air shot or rune release before the slam landing at `u = 1.0` (beat phase `0.72`).

### Comfort & Spatial Clearance Bounds
- **2.32 m Corridor Vault Ceiling**: Eye height is strictly clamped to `head.y <= floorY + 2.22 m` (`lift = clamp(2.22 - eyeHeight, 0, maxLift)`), preserving at least `0.10 m` clearance below the `2.32 m` vault spring for tall and seated players alike.
- **2.0 m Aisle Clearance**: Candidate landings and swept paths are validated against `DungeonRoom::lineOfSight()` with a `0.12 m` 4-way head margin and `>= 0.39 m` radial body clearance from all residents and pillars.
- **`frameChange()` Hand-Reframe Invariance**: Every step computes the exact rigid frame delta:
  $$\Delta q = q_t \, q_{t-1}^{-1}, \qquad \Delta p = p_t - \text{rotate}(\Delta q, p_{t-1})$$
  Applying `delta` to tracked weapons (`WeightedWeapon::reframe`) and rune planes (`Caster::reframe`) guarantees that head-relative hand coordinates remain invariant (`< 1e-5 m` drift) across vaults, somersaults, and blinks.

---

## 5. Playspace Return — Heroic Hold + Downbeat Blink-Anchor

When combat ends (`ceaseCombat()`), rather than snapping `CombatMotion::end()` mid-beat:
1. **Heroic Hold (`1 beat`)**: The player holds their final combat landing pose for exactly 1 beat while a subtle radial **compass vignette** illuminates the bearing and distance to the saved `STAGE` center (`anchor` inside `clearWalkingRoom()`).
2. **Downbeat Blink-Anchor**: At the exact downbeat ending the hold beat, a `90 ms` dark-vignette blink masks a single-frame rigid reset (`transform = Identity`, `discontinuity() = true`), restoring the exact pre-combat exploration `anchor` (`|p_final - anchor.p| == 0`, `|yaw_final - initialYaw| == 0`) with **zero vestibular drift** (no artificial sliding or camera rotation).

---

## 6. Native C++ Integration Notes

- **Drop-in `Conductor` extension**: Replace the hardcoded `if (inCombat) transportRate = 1.0;` in `native/rhythm_game.hpp` with `stasis.effectiveRate()` (while keeping `Conductor::onBeat()` tolerance clamped to real seconds).
- **`CombatMotion` replacement/extension**: `StanzaMotion` mirrors `CombatMotion`'s exact public API (`begin`, `step`, `map`, `frameChange`, `moving`, `discontinuity`, `active`, `ceaseCombat`, `end`) so `WeightedWeapon::reframe()` and `Caster::reframe()` require zero call-site changes.
- **Input bindings**: Wire `ReloadGesture::stage != Empty || breechOpen` and `Caster::state == Writing || Aiming` into `BreathHoldStasis::update(...)`.
- **STAGE safety**: Validate the saved `anchor` against `vesper::vr::clearWalkingRoom()` from `native/physical_room.hpp` before combat begins and project the compass vignette toward `ClearRoom::center` during the Heroic Hold.
