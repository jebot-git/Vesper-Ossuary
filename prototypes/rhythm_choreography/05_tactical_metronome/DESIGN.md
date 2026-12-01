# Prototype 05 — Tactical Metronome (Bar-Chunked Choreography Cards)

## Overview
**Tactical Metronome** structures Vesper Ossuary's combat into pre-visualized **4-beat Choreography Cards** (one musical bar per card) telegraphed via diegetic gothic leaded-glass lancet pips (`native/melee_cue.hpp`). Reloading and rune casting trigger a **Musical Fermata**—a seamless 1-beat ambient drone hold at `0.25x` enemy speed that freezes beat-index progression until the physical action finishes, then resumes on the exact beat index with zero desync. Odd-beat movement uses **Horizon-Stabilized Snap-Pivots & Vaults** with opt-in inversion, strict `2.32 m` corridor ceiling and `2.0 m` aisle bounds, and `frameChange()` hand-reframe invariance. Ending combat triggers a **STAGE-Aware Blend/Recall** anchored to `clearWalkingRoom()`.

---

## 1. Beatmap Paradigm — 4-Beat Choreography Cards
- **Source**: Real Suno beatmaps (`audio/rhythm/beatmaps/*.json`) cross-checked with `rhythm::Score`, `rhythm::Conductor::challenge()`, and `rhythm::flankLane()`.
- **Bar Chunking**: Beats are grouped into 4-beat bars (`barIndex = beat / 4`, slots `0..3`):
  - **Even slots (0, 2)**: Scored combat actions (`Block`, `Counter`, `Intercept`, `Riposte`, `Slash`, `Stab`, `Shot`) with `flankLane()` steals when `energy + 0.55 * accent >= 0.77`.
  - **Odd slots (1, 3)**: Horizon-stabilized tactical acrobatics (`Slide-Evade`, `Snap-Dash`, `Vault-Hop`, `Wall-Pivot`, or opt-in `Vault-Flip`) chosen from upcoming action + bar energy/accent.
  - Example 4-beat card: `Intercept -> Slide-Evade -> Riposte -> Wall-Pivot`.
- **Diegetic Gothic Lancet HUD**:
  - `buildCardLancetCue()` invokes `melee::lancet`, `melee::beatAccent`, `melee::guard`, `melee::counter`, and `melee::evade` on the player's stereoscopic `melee::Plane` (`contactCenter()`).
  - Four leaded-glass lancet pips sit along the top sill: active pip scales by `1 + 0.25 * beatPulse` in `white`; past beats dim to muted desaturated teal; upcoming guard/intercept/flanker steals tint `amber`; standard strikes tint `ice`.

---

## 2. Bullet Time — Musical Fermata
- **Triggers**: Opening breech (`BreechFlick`), cycling lever (`CockGesture`), or pointing to cast (`runes::Caster`).
- **Time-Dilation & Drone Curve**:
  - Enemy simulation speed locks to $s_{\text{enemy}} = 0.25\times$ ($\Delta t_{\text{enemy}} = 0.25 \cdot \Delta t_{\text{real}}$).
  - Musical beat-index advancement pauses at `(lockedBeatIndex, lockedTrackTime)` while an ambient 1-beat drone phase loops seamlessly in $[0, 1)$ with period $T_{\text{beat}}$ (`conductor.period()`).
  - Audio chain ducks the main track through a low-pass filter ($f_c = 620\text{ Hz}$) and fades in a warm gothic organ/cello ambient drone (`droneGain = 0.78`).
- **Zero-Desync Resume**:
  - On reload/spell completion (`MusicalFermata::complete()`), the fermata exits immediately, restoring $s_{\text{enemy}} = 1.0\times$, $f_c = 18\text{ kHz}$, and resuming the exact `lockedBeatIndex` ($\Delta_{\text{beat}} = 0$).

---

## 3. Acrobatics — Horizon-Stabilized Snap-Pivots & Vaults
- **Move Grammar** (completing at $u = \text{clamp}(\text{phase} / 0.72, 0, 1)$ with cubic smoothstep $s(u) = 3u^2 - 2u^3$ so the final `28%` of each beat stays steady for physical strikes):
  - **Snap-Dash**: Crisp lateral/forward reposition across the 2 m aisle; comfort vignette peak `0.22`.
  - **Slide-Evade (`CrouchSlide`)**: Drops head height by $\min(0.62, \max(0, h_{\text{eye}} - 0.92))\sin(\pi u)$ to clear high sweeps (`minHeadY >= 0.85 m`); vignette peak `0.28`.
  - **Vault-Hop**: Parabolic pillar-hop lifting by $\min(0.46, 2.22 - (y_{\text{floor}} + h_{\text{eye}}))\sin(\pi u)$; vignette peak `0.36`.
  - **Wall-Pivot**: Crisp snap-pivot off the corridor masonry edge (`|x| <= 0.84 m`) facing the threat; vignette peak `0.42`.
  - **Opt-In Inversion (`VaultFlip`)**: Disabled by default (horizon tilt $\le 0.01^\circ$). When explicitly opted in, adds a $2\pi s(u)$ pitch spin around the local X axis (`vignette peak 0.55`) while maintaining the same ceiling clamp.
- **Spatial & Comfort Bounds**:
  - **Ceiling**: Corridor vault spring is `2.32 m`; head height is hard-clamped to $\le 2.22\text{ m}$ (`0.10 m` clearance).
  - **Aisle Width**: `2.0 m` (`x in [-1.0, +1.0]`) with `0.12 m` head margin $\Rightarrow |x| \le 0.88\text{ m}$.
  - **Hand-Reframe Invariance**: Emits rigid `frameChange()` ($\Delta q = q_t q_{t-1}^{-1}$, $\Delta p = p_t - \text{rotate}(\Delta q, p_{t-1})$) identical to `CombatMotion::frameChange()` so `WeightedWeapon::reframe()` and `Caster::reframe()` see zero false velocity (`error < 1e-5 m`).

---

## 4. Playspace Return — STAGE-Aware Blend / Recall
- **STAGE Boundary**: Calls `vr::clearWalkingRoom(physicalRoom, stagePlayspace, anchorHead, 0.12f)` to solve and visualize the unobstructed walking rectangle around `anchor`.
- **Two-Branch Return** on combat end (`d = hypot(head.x - anchor.x, head.z - anchor.z)`):
  - **Near (`d < 0.50 m`) — Smooth Blend**: Blends `transform` smoothly to identity over `0.60 s` via cubic smoothstep + `nlerp`, with mild comfort vignette (`0.20 * sin(pi * u)`).
  - **Far (`d >= 0.50 m`) — Beat-Timed Recall**: Executes a single crisp beat-timed recall step over `1 beat` (`beatPeriod`) directly onto the exploration tile (`anchor`), with peak comfort vignette (`0.45 * sin(pi * u)`), eliminating vestibular drift while restoring exact pre-combat position, eye height, and yaw (`error < 1e-5 m`).

---

## 5. Native C++ Integration Notes
- **Headers Reused**: `native/rhythm_game.hpp`, `native/rhythm_motion.hpp`, `native/rhythm_group.hpp`, `native/melee_cue.hpp`, `native/physical_room.hpp`.
- **Drop-In Integration Path**:
  1. Gate `Conductor::tick()` with `!fermata.active()` and pass `fermata.step(dt)` to enemy animation/attack timers.
  2. Feed `BreechFlick::sample()`, `CockGesture::work()`, and `runes::Caster` active states into `MusicalFermata::enter()` / `complete()`.
  3. Replace `CombatMotion::step()`'s `count % 4` cycle with `TacticalAcrobatics` driven by the current `ChoreographyCard`'s odd-beat slots, forwarding `frameChange()` to weapon/caster reframing.
  4. Replace instant `CombatMotion::end()` with `StageReturnController::beginReturn()` and draw `walkingRoom()` as a floor perimeter mesh during combat exit.
