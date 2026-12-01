# Prototype 01 — Pendulum Rail (Ribbon-Linked Phrase Choreography)

## 1. Core Concept
**Pendulum Rail** treats each 16-beat musical phrase as a continuous kinetic ribbon down a 2.0 m dungeon corridor. Even beats anchor paired combat stations (**Guard → Counter** and **Catch/Intercept → Riposte**), while odd beats launch geometry-aware **Pendulum Arcs** (corridor wall-runs, low slides under volleys, and ceiling-clamped backflips). Tactical weapon reloads (`BreechFlick` / `ReloadGesture`) and rune inscriptions (`Caster::Writing` / `Aiming`) automatically trigger **Chamber Focus** bullet-time (0.30× dilation) and phase-lock cleanly back to 1.0× on the next musical downbeat. When combat ceases, a **Beat-Synced Rewind Glide** carries the player back along a 2-beat inverse arc to their exact pre-combat `anchor` inside the STAGE `clearWalkingRoom()` footprint.

---

## 2. Beatmap Paradigm: 16-Beat Ribbon-Linked Phrase Rails
- **Source Data**: Loads real tracks from `audio/rhythm/playlist.json` and per-track charts from `audio/rhythm/beatmaps/<uuid>.json` via `vesper::vr::rhythm::Score` and `Conductor`.
- **Even-Beat Action Stations**: Uses `Conductor::challenge(seed, beat, kit)` across 3 intensity tiers (`drill` / `build` / `crest` determined by the phrase-anchor `energy` and `accent`).
- **Paired Ribbons**:
  - `Block` (beat $2k$) $\rightarrow$ `Counter` (beat $2k+2$) share target side (`LeftArm` / `RightArm`) with opposite diagonal slash vectors.
  - `Intercept` (beat $2k$) $\rightarrow$ `Riposte` (beat $2k+2$) share target lane (`Head` / `Torso`).
  - Scoring the opening station on-beat **charges** the ribbon, awarding a 1.5× multiplier on its paired answer.
- **Flanker Accent Steals**: Delegates to `vesper::vr::rhythm::flankLane(perf, note)`. When `energy + 0.55 * accent >= 0.77` on the measure's pickup beat, Left Flanker (lane `0`) or Right Flanker (lane `1`) steals the station; otherwise the Lead enemy owns the beat (`-1`).

---

## 3. Bullet Time: Chamber Focus
| Parameter | Value | Notes |
|---|---|---|
| Target Dilation | `0.30×` | Applied to musical transport, enemy motion, and projectiles |
| Ease-In Duration | `80 ms` | Smoothstep $r(u) = 1 - 0.70\,(3u^2 - 2u^3)$, $u = t / 0.080$ |
| Trigger Hooks | `BreechFlick`, `ReloadGesture` (`Carry`/`Seat`), `Caster::Writing`, `Caster::Aiming` | Automatic entry; no extra button required |
| Exit & Phase-Lock | Next downbeat (`beat % 4 == 0`) | Smoothstep ramp $0.30\times \rightarrow 1.00\times$ over the final `0.35` beats before the downbeat; exact `1.00×` lock at `t = beatTime(downbeat)` |
| Web Audio DSP | `playbackRate = rate` + 2nd-order Lowpass | Cutoff sweeps `18000 Hz` (1.0×) $\rightarrow$ `650 Hz` (0.30×) exponentially |

- **Timing Window Preservation**: `Conductor::onBeat()` compares real-time distance to beat against $\min(0.125\text{ s}, 0.24 \cdot T_{\text{beat}} / r)$, widening the real-second window proportionally during dilation without shifting beat indices.

---

## 4. Acrobatics: Odd-Beat Pendulum Arcs
Executed on odd beats and completed by `t = 0.72` of the beat so the remaining `28%` settles the player's stance before the even-beat strike.

### Move Grammar & Selection
Given corridor `halfWidth = 1.0 m`, vault spring height `2.32 m`, head clearance margin `0.12 m`, and beat `(energy, accent, nextAction)`:
1. **`LowSlide`**: Selected when `nextAction == Action::Intercept` or (`energy >= 0.55` and `accent < 0.65`).
   - Vertical profile: $\Delta y(t) = -\min(0.58, \max(0, h_{\text{eye}} - 0.78)) \cdot \sin(\pi t)$.
   - Zero roll/pitch inversion; keeps eyes upright while ducking under enemy volleys.
2. **`Backflip`**: Selected when `energy >= 0.70` or `accent >= 0.72` (and previous move was not a `Backflip` for VR comfort).
   - Vertical profile: $\Delta y(t) = \text{clamp}(2.22 - h_{\text{eye}}, 0, 0.39) \cdot \sin(\pi t)$.
   - Pitch spin: $2\pi \cdot \text{smoothstep}(t)$ around local $+X$.
3. **`WallRunLeft` / `WallRunRight`**: Selected when lateral wall is within `1.05 m` and `lineOfSight` with `0.12 m` margin is clear.
   - Lateral arc hugs $x = \pm(\text{halfWidth} - 0.28\text{ m})$ (`±0.72 m` in a 2 m aisle).
   - Banked roll: $\pm 22^\circ$ (`0.384 rad`) $\cdot \sin(\pi t)$, strictly within the $\le 28^\circ$ VR comfort bound.
   - Lift: $\text{clamp}(2.22 - h_{\text{eye}}, 0, 0.24) \cdot \sin(\pi t)$.
4. **`PendulumGlide`** (Fallback): Upright smoothstep arc along the clear corridor centerline.

### Comfort & Spatial Bounds
- **Ceiling Clamp**: $y_{\text{head}} \le 2.22\text{ m}$ (`0.10 m` below the `2.32 m` corridor vault spring).
- **Wall Clamp**: $|x_{\text{head}}| \le \text{halfWidth} - 0.12\text{ m}$ (`0.88 m` in a 2.0 m aisle), verified with 4-corner `room.lineOfSight()` margin traces.
- **Hand-Reframe Invariance**: Every frame emits `frameChange()` ($\Delta q = q_t q_{t-1}^{-1}$, $\Delta p = p_t - \Delta q\, p_{t-1}$). Applying `delta` to `WeightedWeapon::reframe()` and `Caster::reframe()` cancels scripted locomotion so head-relative weapon and rune-writing poses experience `< 1e-5 m` drift.

---

## 5. Playspace Return: Beat-Synced Rewind Glide
When combat ends (all enemies defeated or player retreats):
- Captures current `CombatMotion` transform and starts a **2-beat** (`2.0 * beatPeriod`) inverse-arc glide back to `anchor` (transform $\rightarrow$ identity).
- Interpolates horizontal position and yaw via cubic smoothstep $u = 3s^2 - 2s^3$, with a gentle grounding arc $+0.10\sin(\pi u)\text{ m}$ (clamped below `2.22 m`) and zero roll/pitch.
- Renders a **luminous floor tether** from the player's current world feet to `ClearRoom::center` and outlines the `clearWalkingRoom()` STAGE rectangle (`width × depth`) on the dungeon floor.
- Upon $s = 1.0$, snaps cleanly to identity transform, restoring exact pre-combat `anchor.p`, `eyeHeight`, and `initialYaw` with zero residual drift.

---

## 6. Native C++ Integration Notes
- **Drop-in Compatibility**: `sim.hpp` reuses `vesper::vr::rhythm::Score`, `Conductor`, `flankLane`, `vesper::dungeon::DungeonRoom`, `vesper::hands::Pose`, and `vesper::vr::clearWalkingRoom` without altering any header in `native/`.
- **Engine Wiring**:
  1. Feed `ChamberFocus::rate()` into `Conductor::tick(realDt * rate, ...)` and the OpenAL/FMOD audio pitch + lowpass bus.
  2. Replace `CombatMotion::step()`'s `count % 4` selector with `PendulumMotion::selectManeuver(room, perf, nextNote)` and pass `PendulumMotion::frameChange()` to `WeightedWeapon::reframe()` and `Caster::reframe()`.
  3. Replace instant `CombatMotion::end()` with `PendulumMotion::beginReturn(beat, period, clearRoom)` and release combat lock once `returning() == false`.
