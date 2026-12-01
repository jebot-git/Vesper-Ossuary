# Nocte 03 · Sairento Wallrun & Bullet-Time Ballet

A first-person rhythm-combat prototype in the vein of *Sairento VR*, *Pistol Whip* and *Metal: Hellsinger*.
One continuous encounter in a 2.0 m × 2.32 m vaulted infirmary corridor runs across the three **Nocte Tacita**
tracks as three escalating phases, then spirals the player back to the exact exploration anchor.

| File | Role |
|---|---|
| `check_sim.cpp` | Standalone C++20 harness on `native/rhythm_game.hpp`, `rhythm_motion.hpp`, `rhythm_group.hpp`, `physical_room.hpp`. It loads all 3 real beatmaps, cross-checks them against `playlist.json`, and prints one JSON line. Exit 0 means PASS. |
| `index.html` | A playable Three.js (vendored r187) WebXR and desktop build. It plays the 3 real WAVs and loads live CC0 MD3 pistol and blade weapons through `../../rhythm_choreography/shared/md3_weapons.mjs`. Its `SairentoSim` is a line-for-line JS port of the C++ state machine. |

```bash
# from the repo root
c++ -std=c++20 -O2 -Wall -Wextra -I native -I "${IRON_INCLUDE_DIR:-../Iron-Soldier-XR/include}" \
  prototypes/nocte_rhythm_combat/03_sairento_wallrun/check_sim.cpp -o /tmp/check_sim_n03 && /tmp/check_sim_n03
python3 -m http.server 8000   # then open /prototypes/nocte_rhythm_combat/03_sairento_wallrun/
```

## Acrobatic state graph

```mermaid
stateDiagram-v2
    [*] --> Grounded
    Grounded --> Slide: high volley (shot, accent>=0.35 or E>=0.72)
    Grounded --> ParrySlingshot: block then on-beat counter (within 75 ms)
    Slide --> Grounded
    Grounded --> WallRunL
    Grounded --> WallRunR
    WallRunL --> WallKick: next travel beat
    WallRunR --> WallKick
    WallKick --> WallRunL: lands on opposite wall line
    WallKick --> WallRunR
    WallKick --> ChainDash: Combat phase, E>=0.55
    ParrySlingshot --> WallKick: Advancing
    ParrySlingshot --> WallRunL
    ParrySlingshot --> WallRunR
    ChainDash --> WallRunL: run the wall back to the near zone
    ChainDash --> WallRunR
    ChainDash --> ChainDash: on-beat counter (aerial chain)
    WallKick --> AirApexBulletTime: apex window u in 0.40..0.62
    ChainDash --> AirApexBulletTime
    ParrySlingshot --> AirApexBulletTime
    AirApexBulletTime --> WallKick: window exit or 1.2 s cap
```

* **Travel beats** are odd beat indices, so each move lasts about two beats: 1.6 to 1.9 beat intervals of world time. **Timed counters interrupt** any move. The parry-slingshot is the only edge that may cut a move short.
* **WallRunL/R** start by planting on the wall line `|x| = 0.80 m`, with the lateral ease finished by `u = 0.35`. The player then runs ±0.7 m along the wall with a 0.04 m beat-bob. The body leans **20° away from the wall**.
* **WallKick** is a ricochet to the opposite wall line on a `sin(πu)` arc with 0.40 m lift. Roll swings smoothly from +20° to −20° and never passes 24°.
* **AirApexBulletTime** is an overlay on the airborne moves, active in the apex window `u∈[0.40,0.62]`. World clock 0.20×, music `playbackRate` 0.80×, `BiquadFilter` lowpass 650 Hz. Each apex has a hard 1.20 s real-time cap and a 3.0 s focus recharge. Ballistic progress advances at 0.20×, so the player *hangs* rather than freezes. During the hang the player fires one shot or one reload flick per beat.
* **Slide** is a knee-slide with a 0.55 m head drop and −6° pitch. The volley is timed to cross at `u = 0.5`. The harness asserts that the head clears the 1.45 m volley line by at least 0.15 m. Measured: 1.17 m.
* **ParrySlingshot** fires when a `block` note is followed by an on-beat `counter`. The timed blade counter hurls the player off the parried blade onto the far wall line. In Advancing the next edge is a wall-kick. In Combat the slingshot becomes a **ChainDash** instead. An off-beat counter is only a block, with no motion.
* **ChainDash** is an aerial strike with 0.32 m lift to a 0.90 m standoff around the target. The landing is picked from 13 candidates over a ±89° fan, choosing the flight path with the widest clearance from the other bodies. If the preferred target (flank steal from `flankLane()` or rotation) is not clear by at least 0.5 m, the player retargets. Three consecutive chain kills trigger a **counter-finisher**.

## Comfort and spatial limits

| Invariant | Limit | Mechanism |
|---|---|---|
| Roll | ≤ 24° | Roll is authored at 20° and clamped to 24°. Tilt is measured from `rotate(q, up)`, so it covers roll and pitch together. Measured: 20.0°. |
| Ceiling | head ≤ 2.22 m (2.32 m vault − 0.10 m) | All lifts are `min(lift, ceil − y)`, followed by a final clamp. |
| Aisle | `|x| ≤ 0.88 m` (2.0 m aisle − 0.12 m) | Wall lines sit at ±0.80. `clampX` applies to every pose, including the spiral. |
| Enemy bodies | head ≥ 0.45 m from feet axis | Dash planner. Flankers stand at ±0.30 m, so wall lines pass them at 0.50 m. |
| No inversions | none | The Sairento grammar is roll and pitch only, with no flips. |
| Hands | `frameChange()` reframe < 1e-4 m, **0 false swings** | See below. |

**Hand reframe.** The combat transform is the C++ `CombatMotion` convention:

`q = yaw(current) · spin(roll, pitch) · yaw(−initial)` and `p = head − q·anchor`.

`frameChange()` is `Δq = q·q_prev⁻¹`, `Δp = p − Δq·p_prev`. The harness carries last frame's world hand through Δ and compares it with fresh tracking. A head-locked hand reads as 0.42 m/s at most, under the 1.5 m/s swing threshold. Without Δ, the naive world-space hand reads up to 11.75 m/s and would register about 3,000 false swings. The harness also injects 94 genuine strikes, and all 94 are detected. In WebXR both controllers are children of the same dolly, so the same invariance comes for free.

## Three-phase Nocte Tacita pacing

| Phase | Track (BPM, beats) | Grammar | Enemies |
|---|---|---|---|
| I · Intro | `ee9c358d…` (136.0, 158) | Grounded stance with sidesteps, knee-slides under high volleys, and the first parry-slingshots. No wallruns, no apex. | Lead duelist |
| II · Advancing | `694b8e5c…` (137.7, 436) | Continuous **L→R→L** wallrun and kick chains. Apex bullet-time on kick apexes, with shots on `shot` notes and reloads on `intercept`/`riposte` notes. Slingshots launch wallruns. | + 2 gunners |
| III · Combat | `a92ed4c9…` (136.5, 463) | Aerial ricochet chains: wallrun, kick, ChainDash. Counters become ChainDashes. Counter-finishers. Ends with the spiral STAGE return. | + executioner |

The beat grammar comes straight from the beatmaps' `blade`, `gun`, `energy` and `accent` fields. `Conductor::challenge()` and `flankLane()` from the native headers choose the flank steals. Rhythm events stay on the **audio clock**. In the browser, `songTime` integrates the live `playbackRate`. Projectiles, enemies and ballistics run on the **world clock**, which is dilated 0.20× during apex.

## STAGE return math (spiral-down)

`ceaseCombat()` captures the head offset from the anchor in polar form, `(r₀, θ₀)`, along with yaw, roll and pitch. Over `T = 1.6 s`, with the cubic ease-out `e(t) = 1 − (1 − t)³`:

```
r(t) = r₀ · (1 − e)          θ(t) = θ₀ + 2π · 0.75 · e
x,z  = anchor + r(t)·(cos θ, sin θ)   (x clamped to the aisle)
y    = y₀ + (eye − y₀) · e
yaw  = yaw₀ + remainder(yaw_init − yaw₀) · e
roll = roll₀ · (1 − min(1, t/0.35)) + min(10°, 0.12·r₀) · sin(πt)   (gentle bank into the spiral)
```

At `t = 1` the head snaps to the anchor and the transform becomes exactly identity, `p = 0`, `q = (0,0,0,1)`. That gives a **0.0 m STAGE offset**, zero eye-height error and zero yaw error. The harness asserts all of this, and the browser HUD shows `STAGE 0.000 m`.

## Verified metrics (latest run)

The harness compiles with zero warnings under `-Wall -Wextra`. The include block for the native headers carries a scoped `-Wmisleading-indentation` pragma, because one shared header contains a compact one-liner that trips it.

The run covered **1,057 real beats** and **6,458 sim steps** (about 474 s of real time).

Moves per phase: Intro 79, Advancing 201, Combat 215.

| Measure | Result |
|---|---|
| Apex triggers | 78 |
| Apex world clock | 0.20× |
| Apex music rate | 0.80× |
| Longest apex | 0.92 s (cap 1.2 s) |
| Max roll | 20.0° |
| Max head height | 2.22 m |
| Max head \|x\| | 0.80 m |
| Minimum enemy clearance | 0.505 m |
| Reframe error | 6e-7 m |
| False swings | 0 |
| Spiral return | 116 steps at 72 Hz |
| STAGE offset after return | 0.0 m (identity) |

Run `check_sim` for the full JSON.

## Not yet verified

The harness checks offline budgets and invariants only. **No headset results have been recorded yet.** A Quest run still needs runtime, refresh rate and frame times, plus a comfort sign-off on the 20° wallrun lean and the 0.20× hang.
