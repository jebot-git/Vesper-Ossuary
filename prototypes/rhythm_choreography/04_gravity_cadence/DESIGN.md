# Prototype 04 — Gravity Cadence (Apex-Freeze Gun-Fu)

## 1. Overview
**Gravity Cadence** pairs energy-gated beatmap escalation with ballistic **Apex Bullet-Time**, a comfort-constrained **6-Move Acrobatic State Graph**, and an upright **Parabolic Recall Arc** back to the player's physical STAGE playspace anchor.

All rhythm timings, energy envelopes, and phrase boundaries are driven by the real Suno soundtrack manifests in `audio/rhythm/playlist.json` and `audio/rhythm/beatmaps/*.json`.

---

## 2. Beatmap Paradigm: Energy-Gated Escalation Combos
Each beat $b$ carries recording-derived `performance.energy` $\in [0, 1]$ and `performance.accent` $\in [0, 1]$ (from `tools/annotate_rhythm.py` and `vesper::vr::rhythm::Conductor::performanceAt()`).

| Tier | Energy Gate | Combat Grammar | Permitted Acrobatics |
| :--- | :--- | :--- | :--- |
| **Tier 0 — Grounded Parry/Slash** | $E < 0.40$ | Grounded blade/gun drill (`Block→Counter`, `Intercept→Riposte`). Zero airborne launch. | `BlinkDash`, `PowerSlide` |
| **Tier 1 — Slide-by Volleys** | $0.40 \le E < 0.72$ | Mid-tempo flank strafes & low volleys; flanker steals via `flankLane()`. | `PowerSlide`, `WallKickRebound`, `BlinkDash`, `VaultLaunch` |
| **Tier 2 — Airborne Multi-Target Chains** | $E \ge 0.72$ | High-energy aerial gun-fu across Lead + 2 Flankers. | Full 6-move graph (`Backflip`, `Cartwheel`, `VaultLaunch`, `WallKickRebound`, `PowerSlide`, `BlinkDash`) |

### Airtime Extension Rule (Tier 2)
When airborne in Tier 2 (`energy >= 0.72`), each **on-beat kill** (`Conductor::onBeat()` tolerance $\min(0.125\text{ s}, 0.24 \cdot T_{\text{beat}} / r)$) extends remaining airtime by:
$$\Delta t_{\text{air}} = +0.55\text{ s}, \quad t_{\text{air,ext}} \le 2.60\text{ s}$$
and chains aim focus to the next living target in the 3-enemy cluster (Lead $\to$ Flanker L $\to$ Flanker R). Off-beat hits deal damage without extending airtime.

---

## 3. Bullet Time: Apex Bullet-Time
Triggered mid-maneuver when the player initiates:
- **Ranged Reload**: `ReloadGesture::Stage::Carry` / `Seat` or `BreechFlick::sample() != 0` (`native/ranged_workings.hpp`)
- **Rune Casting**: `Caster` in `Writing` or `Aiming` (`native/rune_casting.hpp`)

### Dilation & Gravity Freeze Curve
- **World speed**: $s_{\text{world}} = 0.20\times$ (60 ms exponential ease-in, 90 ms ease-out).
- **Ballistic apex freeze**: Once maneuver progress $u \in [0.35, 0.65]$ (near the ballistic apex $u = 0.5$), vertical velocity and maneuver progression freeze ($g_{\text{eff}} = 0$, $\dot{u} = 0$) while world enemies, projectiles, and beat clock run at $0.20\times$.
- **Duration cap**: Hard-capped at **$2.0\text{ s}$** real time per activation. Completing the reload/cast early releases the freeze immediately.
- **Audio response (Web / Native DSP)**:
  - `playbackRate` / pitch drops smoothly to **$0.45\times$**.
  - Lowpass filter sweeps from $18\text{ kHz} \to 1.4\text{ kHz}$.
  - Wet algorithmic hall reverb tail rises from $0.0 \to 0.62$ wet gain.

---

## 4. Acrobatics: 6-Move State Graph & Comfort Bounds

### 6 Moves
1. **`Backflip`** *(inverted)* — Pitch spin $+2\pi$ around local $+X$, ballistic lift $\Delta y \le 0.39\text{ m}$ (clamped below vault).
2. **`Cartwheel`** *(inverted)* — Roll spin $\pm 2\pi$ around local $+Z$, lateral arc across the 2 m aisle, $\Delta y \le 0.27\text{ m}$.
3. **`PowerSlide`** *(upright)* — Low crouched slide ($\Delta y = -0.38\text{ m}$), upright horizon, passes beneath high sweeps.
4. **`WallKickRebound`** *(upright)* — Push off corridor wall ($x = \pm 0.88\text{ m}$) with $\le 22^\circ$ momentary bank, zero inversion.
5. **`VaultLaunch`** *(upright)* — Vertical shoulder/pillar vault ($\Delta y \le 0.48\text{ m}$, clamped below vault), upright horizon, ideal entry into Apex Bullet-Time.
6. **`BlinkDash`** *(upright)* — Instantaneous blink step across the aisle (`discontinuity() == true`), zero vestibular sweep.

### VR Comfort & Spatial Invariants
- **Anti-Consecutive-Inversion Rule**: `Backflip` and `Cartwheel` are tagged `inverted = true`. The state graph forbids transitioning from any inverted move directly to another inverted move (`!(isInverted(prev) && isInverted(next))`). An upright move (`PowerSlide`, `WallKickRebound`, `VaultLaunch`, or `BlinkDash`) is mandatory between any two inversions.
- **Ceiling Clamping**: Corridor vault spring is **$2.32\text{ m}$**. Head height is strictly clamped to $y_{\text{head}} \le y_{\text{floor}} + 2.22\text{ m}$ (preserving $0.10\text{ m}$ crown clearance).
- **Corridor Wall Bounds**: Standard 2 m corridor ($x \in [-1.0, +1.0]\text{ m}$) with $0.12\text{ m}$ head margin $\Rightarrow x_{\text{head}} \in [-0.88, +0.88]\text{ m}$, verified via `DungeonRoom::lineOfSight()` with 4-corner offsets.
- **Hand-Reframe Invariance (`frameChange()`)**: Each tick emits the exact rigid delta:
  $$\Delta q = q_t \, q_{t-1}^{-1}, \qquad \Delta p = p_t - R(\Delta q)\, p_{t-1}$$
  Applying `frameChange()` to previous world-space hand/weapon poses (`WeightedWeapon::reframe()`, `Caster::reframe()`) cancels scripted locomotion to $< 10^{-5}\text{ m}$.

---

## 5. Playspace Return: Parabolic Recall Arc
Replacing `CombatMotion::end()`'s instantaneous snap, calling `ceaseCombat()` enters `Phase::ParabolicRecall` ($T_{\text{recall}} = 0.85\text{ s}$):
- **Horizontal deceleration**: Cubic ease-out $s(t) = 1 - (1 - t)^3$ from exit position $p_0$ to saved exploration `anchor.p` (verified inside `clearWalkingRoom()` STAGE footprint).
- **Vertical parabolic arc**:
  $$y(t) = \text{lerp}(y_0, y_{\text{anchor}}, s(t)) + h_{\text{arc}} \cdot 4t(1 - t)$$
  where $h_{\text{arc}} = \min(0.28\text{ m},\; 2.22\text{ m} - \max(y_0, y_{\text{anchor}}))$ ensures clearance below the $2.32\text{ m}$ vault.
- **Orientation restoration**: Any residual pitch/roll from an interrupted flip is damped to $0$ by $t = 0.35$, while yaw smoothly interpolates via shortest angular arc back to `initialYaw`.
- **Landing guarantee**: At $t = 1$, `transform` resets to exact identity, restoring pre-combat `anchor.p` (exact `eyeHeight`) and `initialYaw` with $< 10^{-5}\text{ m}$ / $< 10^{-5}\text{ rad}$ error.

---

## 6. Native C++ Integration Notes
- **`native/rhythm_game.hpp`**: Expose a `dilation` multiplier on `Conductor::tick()` (default `1.0`) so Apex Bullet-Time scales `transportRate` to `0.20` without breaking `secondsTo()` or `onBeat()` phase alignment.
- **`native/rhythm_motion.hpp`**: Replace `count % 4` maneuver selection with the 6-move state graph and add `Phase::ParabolicRecall` to `CombatMotion::end()` (with an optional immediate `snapEnd()` for scene loads).
- **`native/ranged_workings.hpp` & `native/rune_casting.hpp`**: Pass `ReloadGesture::stage != Empty || breechFlick != 0` and `Caster::state == Writing || Aiming` into `GravityCadenceSim::triggerApexBulletTime()`, and continue forwarding `frameChange()` to `reframe()`.
- **`native/physical_room.hpp`**: Validate `anchor` against `clearWalkingRoom()` before locking the Parabolic Recall landing point.
