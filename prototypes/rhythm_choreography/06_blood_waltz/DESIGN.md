# Prototype 06: Blood Waltz (Branching Parry-Slingshot Graph)

## 1. Design Summary
**Blood Waltz** replaces fixed odd-beat `count % 4` travel with a reactive **Branching Parry-Slingshot Graph** driven by `audio/rhythm/beatmaps/*.json` and `flankLane()`. Every defensive or offensive outcome immediately converts enemy momentum into a distinct corridor-safe acrobatic arc orbiting the 3-enemy cluster, while banking **Adrenaline Focus** for on-demand reload/spellcast bullet-time.

| Pillar | Mechanism | Key Parameters |
|---|---|---|
| **Beatmap** | Reactive branching beat-graph over `audio/rhythm/beatmaps/*.json` + `flankLane()` | Parry -> `SlingshotVault` (`SpinSlash360` at even chains >= 2); Catch -> `AerialRiposte` (`BackflipFire` at chain >= 2, `energy >= 0.65`, anti-consecutive-inversion); Miss -> `RecoverySlide`; Flanker Steal -> `CrossAisleWallRun` |
| **Bullet Time** | **Adrenaline Siphon** | Focus `F in [0, 1]`; on-beat Parry `+0.24 + 0.08*accent`, Catch `+0.28 + 0.08*accent`, FlankerSteal `+0.20 + 0.06*accent`, Miss `-0.12`. Reload/cast drains `0.42/s` at `0.22x` dilation, smoothly ramping to `0.65x` soft floor when `F < 0.15` so reloads/casts never hard-lock. |
| **Acrobatics** | **Parry-Slingshot & Ricochet Chain** | Quadratic Bezier arcs in 2 m corridor (`|x| <= 0.86 m`), vault spring `2.32 m` (`head.y <= 2.22 m`), slide floor `>= 0.78 m`, wall-run bank `<= 24 deg`, `frameChange()` rigid delta invariance for `WeightedWeapon::reframe()`. |
| **Playspace Return** | **Spiral-Down Grounding** | On `ceaseCombat()`, residual kinetic momentum winds along a corridor-clamped decaying spiral (`0.90–1.55 s`) back to exact `anchor` (`posErr = 0`, `rotErr = 0`), restoring STAGE tracked walking inside `clearWalkingRoom()`. |

---

## 2. Math, Curves & Comfort Bounds

### Adrenaline Siphon Dilation Curve
While `siphoning = reloading || casting`:
- Focus drains linearly in real time: `F(t + dt) = max(0, F(t) - 0.42 * dt)`.
- Soft-floor target rate:
  - `u = clamp(F / 0.15, 0, 1)`, `s = u^2 * (3 - 2u)`
  - `targetRate = 0.65 + (0.22 - 0.65) * s`
- Exponential smoothing (`tau_in = 0.07 s`, `tau_out = 0.12 s`) updates `dilationRate`, driving:
  - `dtWorld = dtReal * dilationRate`
  - `ditherRingIntensity = clamp((1.0 - dilationRate) / (1.0 - 0.22), 0, 1)` (4×4 Bayer radial PSX-dither overlay)
  - Web Audio `playbackRate = dilationRate` and lowpass sweep `18000 Hz -> 850 Hz`.

### Corridor & VR Comfort Invariants
- **Ceiling clearance**: `head.p.y <= 2.22 m` (`0.10 m` below the `2.32 m` corridor vault spring), verified across seated (`0.85 m`), standing (`1.62 m`), and tall (`2.18 m`) eye heights.
- **Aisle & Stereo IPD clearance**: Horizontal path clamped to `|x| <= halfWidth - 0.14 m` (`0.86 m` in a `2.0 m` corridor), keeping both stereo eyes (`±0.034 m` IPD) strictly `room.walkable()`.
- **Hand-reframe invariance**: Every step emits rigid `frameChange()` (`delta.q = transform.q * inv(prev.q)`, `delta.p = transform.p - rotate(delta.q, prev.p)`) matching `native/rhythm_motion.hpp` so `WeightedWeapon::reframe()` and `Caster::reframe()` see zero phantom swings.
- **Spiral-Down Grounding**:
  - From displaced pose `(p0, yaw0)` with radial offset `r0` from `anchor.p`:
  - `r(u) = r0 * (1 - smoothstep(u))`, `theta(u) = theta0 + 2*pi*turns * (1 - (1 - u)^2)`
  - Clamped to corridor bounds at every step; at `u = 1`, `transform` resets to exact identity `{{0,0,0}, {0,0,0,1}}`.

---

## 3. Native C++ Verification & Integration Notes
`sim.hpp` directly includes `native/rhythm_game.hpp`, `native/rhythm_motion.hpp`, `native/rhythm_group.hpp`, and `native/physical_room.hpp`.

Compile and run the standalone verification harness:
```bash
c++ -std=c++20 -O2 -Wall -Wextra \
  -I native -I /home/blux/de-xr/Iron-Soldier-XR/include \
  prototypes/rhythm_choreography/06_blood_waltz/check_sim.cpp \
  -o /tmp/check_sim_06
/tmp/check_sim_06 /home/blux/Vesper-Ossuary
```

### Measured Simulation Metrics (`0dd0740b-ba10-4643-ba2f-7690cb9d5c0d.json`, 568 notes)
- **STAGE playspace**: `1.56 m × 2.16 m` via `clearWalkingRoom()`
- **Adrenaline Siphon**: Reload & Spellcast both hit `0.220x` peak dilation, ramp smoothly to `0.650x` empty-focus soft floor, `peak_dither_ring = 1.000`, `min_lowpass_hz = 850.0 Hz`.
- **Acrobatics** (624 frames across all 6 moves): `max_head_y = 2.000 m <= 2.22 m`, `min_head_y = 1.200 m`, `max_abs_x = 0.860 m`, `max_hand_drift = 1.09e-6 m`, `max_frame_delta_err = 8.37e-7 m`, `false_weapon_swings = 0`.
- **Spiral-Down Grounding**: `start_displacement = 2.190 m` -> `184` frames (`1.533 s`) -> `final_pos_err = 0.0 m`, `final_rot_err = 0.0 rad`, `final_hand_err = 0.0 m`.

### Integration Path into `native/`
1. Replace `Conductor::tick()` hardcoded `transportRate = 1.0` during combat with `AdrenalineSiphon::dilationRate` fed by `ReloadGesture` / `BreechFlick` (`ranged_workings.hpp`) and `Caster::Writing/Aiming/Siphon` (`rune_casting.hpp`).
2. Swap `CombatMotion::step()`'s `count % 4` selector with `BloodWaltzMotion::triggerBranch()`, keeping the existing `map()` / `frameChange()` contract unchanged.
3. Replace `CombatMotion::end()` immediate reset with `BloodWaltzMotion::ceaseCombat()` so combat exits smoothly over `anchor`.
