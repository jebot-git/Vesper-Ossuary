# Prototype 04 · Counter-Chain Conductor

This prototype is inspired by *Pistol Whip*, *Metal: Hellsinger* and *Sairento VR*. You bank on-beat counters as Chain Links. Then you spend them in a phase-locked bullet-time chain. The three **Nocte Tacita** tracks set the music for three escalating combat phases.

| File | Purpose |
|---|---|
| `check_sim.cpp` | A standalone C++20 harness. It loads all three real beatmaps and checks every invariant below. On success it prints one line of JSON. |
| `index.html` | A playable Three.js prototype for WebXR and desktop. It plays the real WAVs and uses the vendored `three.module.js` and the shared CC0 MD3 loader. |

## 1. Chain-Link bank and spend state machine

```mermaid
stateDiagram-v2
    [*] --> Banking
    Banking --> Banking: on-beat parry/catch +1 (wallrun harvest +1)\noff-beat or missed counter -1
    Banking --> AimDilate: links >= phase threshold, spend on beat b
    AimDilate --> ChainStrike: beat b+1 boundary (rate == 1.0x)
    ChainStrike --> ChainStrike: one strike per beat (b+1 .. b+N)
    ChainStrike --> Banking: finisher on beat b+N, world clock re-locked
    Banking --> StageReturn: track ends / ceaseCombat()
    StageReturn --> [*]: transform == identity (0.0 m)
```

- **Counters.** Two beatmap actions count as counters:
  - A blade `block` or `counter` is a right-hand parry.
  - A gun `intercept` is a left-hand pistol catch of a Pistol Whip projectile.

  The hit window is `min(125 ms, 0.24 × beat)`. This is the same value `Conductor::onBeat()` uses.
- **Bank.** Each on-beat counter adds +1 link, up to a cap of 6. An off-beat or unanswered counter removes 1 link.
- **Spend thresholds.** The bank must reach a threshold before you can spend it:

  | Phase | Threshold |
  |---|---|
  | Intro | 3 |
  | Advancing | 4 |
  | Combat | 6 (only full symphonies) |
- **Chain of N = links beats.** Each step lands exactly on a beat. The step type follows this pattern:
  - Step `k % 3 == 0` is a wall-bounce dash. The Bézier control point sits on the wall at `x = ±0.86 m` and the camera banks up to 24°.
  - Other steps alternate between blade strike (right hand) and pistol strike (left hand).
  - The last step is always a Hellsinger finisher. It fires both hands and makes a short back-hop.

  Targets come from the tag list, round-robin.

## 2. Elastic bullet time with a beat-phase lock

- **The aim window is exactly one music beat.** The music itself is never dilated. Only world time is: enemies, projectiles and VFX.
- **The rate curve has three stages:**
  1. It eases in over the first 20 % of the beat.
  2. It holds at **0.25×** while you tag targets with the mouse ray or the right-controller ray.
  3. It eases out over the last 30 %, with a 6 % elastic snap above 1×. The rate is exactly **1.0×** on the next beat boundary.
- **Phase lock.** The world clock falls behind the music clock by about 0.25 s during the aim beat. Over the N chain beats, the world clock runs at `1 + lag / chainDuration`. It re-locks to the music clock on the finisher beat. The simulation measured a re-lock error of about 1e-12 s.

## 3. The Nocte Tacita arc

| Phase | Track (BPM, beats) | Enemies | Focus |
|---|---|---|---|
| 1 Intro | `ee9c358d…` 136.0, 158 | Boss duel | Parry duel and link banking. 3-link chains. |
| 2 Advancing | `694b8e5c…` 137.7, 436 | Boss and 2 staggered foes | Wallrun sweeps start every 8 beats at energy ≥ 0.55. On-beat counters during a sweep **harvest** +1 extra link. Corridor-sweep chains of 4 to 6 links. |
| 3 Combat | `a92ed4c9…` 136.5, 463 | Boss and 2 flankers | Only 6-link symphonies, which must tag all 3 foes. `flankLane()` counts flanker exchanges. Clean STAGE return. |

## 4. Dual-hand choreography and locomotion

`ChainMotion` drives the STAGE-to-world transform. It follows the same contract as `BloodWaltzMotion`:

- `map()` applies the transform to the head and to both grips.
- `frameChange()` gives the per-frame delta. The `WeightedWeapon` for each hand uses it in `reframe()`, so locomotion never causes a false swing.

Every move searches for a landing with these limits:
- at least 0.40 m from every enemy,
- a swept Bézier path at least 0.34 m clear of enemies,
- an IPD margin of 0.14 m from the walls of the 2.0 m aisle.

Lift is capped by the **2.22 m head ceiling**, which is 0.10 m below the 2.32 m vault. If no landing is clear, the player holds position but still strikes. The harness counts these fallbacks.

## 5. STAGE return

`ceaseCombat()` blends the head position and orientation back to the entry anchor with smoothstep and slerp. The blend takes 0.8 to 1.4 s. On completion it sets the transform to exactly identity, so the error is **0.0 m and 0 rad** for the head and both hands.

Enemies are dispatched before the return starts, so the return path is not checked for enemy clearance. Walls and ceiling are still checked on every frame.

## Build and verify

```bash
c++ -std=c++20 -O2 -Wall -Wextra -I native -I "${IRON_INCLUDE_DIR:-../Iron-Soldier-XR/include}" \
  prototypes/nocte_rhythm_combat/04_chain_duet/check_sim.cpp -o /tmp/check_sim_nocte04
/tmp/check_sim_nocte04            # run from the repo root (or pass the root as argv[1])
```

To play, serve the repository root over HTTP, for example with `python3 -m http.server`. Then open `prototypes/nocte_rhythm_combat/04_chain_duet/index.html`.

Controls:

| Action | Desktop | XR |
|---|---|---|
| Blade parry | J / LMB | Right trigger |
| Pistol catch | K / RMB | Left trigger |
| Spend chain | Space | Squeeze |
| Next phase | N | – |
| Autoplay | P | – |
