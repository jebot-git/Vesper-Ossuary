# Nocte 01 · Corridor Whip & Wall-Slide

A forward-rail rhythm duel through a gothic ossuary aisle. It draws on *Pistol Whip* (choreographed sightline and bullet ribbons), *Metal: Hellsinger* (on-beat shot/whip cadence and a closing beat ring) and *Sairento VR* (banked wallruns, knee-slides and bullet time). The three **Nocte Tacita** tracks drive three combat phases that escalate in turn.

| File | Role |
|---|---|
| `check_sim.cpp` | C++20 harness. Loads all three real beatmaps, simulates the full encounter, asserts the invariants and prints one JSON line. |
| `index.html` | Playable Three.js and WebXR prototype. Plays the real WAVs and loads live CC0 MD3 weapons through `../../rhythm_choreography/shared/md3_weapons.mjs`. |

```bash
c++ -std=c++20 -O2 -Wall -Wextra -I native -I "$IRON_INCLUDE_DIR" \
    prototypes/nocte_rhythm_combat/01_corridor_whip/check_sim.cpp -o /tmp/check_sim_nocte01
/tmp/check_sim_nocte01            # run from the repo root (or pass it as argv[1])
```

The harness reuses the native headers unchanged. `rhythm_game.hpp` provides `Score`, which cross-checks beat times against the playlist, along with `Action`, `Note` and `Performance`. `rhythm_group.hpp` provides `flankLane()`, which sets the flanker laser tells. `rhythm_motion.hpp` provides `CombatMotion`, which runs the climax manoeuvres and supplies `frameChange()`. `physical_room.hpp` provides `clearWalkingRoom()`, which fits the STAGE.

## Three-phase director

| Phase | Track (beats, measured BPM) | Focus | Chain cap |
|---|---|---|---|
| I · Intro | `ee9c358d…` (158, ≈136) | Sightline calibration and staggered single duels. No wallruns. | 2 |
| II · Advancing | `694b8e5c…` (436, ≈137.7) | Phrase-start wallruns and slides, dodge ribbons, pursuit chains | 3 |
| III · Combat | `a92ed4c9…` (463, ≈136.5) | Full pack counter-chains. The last 8 beats hold the climax finisher against the Ossuary Warden. | 4 |

Each phase exits at its last bar boundary, `exitBeat = ⌊(N−1)/4⌋·4` (156, 432 and 460). The next track then starts one beat before its first downbeat. A player-queued phase switch (keys 1/2/3) also applies only when `beat % 4 == 0`. Rail travel is continuous across the seam: `railBase` carries over and only the music clock resets.

## Mechanics

- **Sightline rail (Pistol Whip):** the rig advances 2 m (one grid square) per bar in music time, so bullet time slows the world as well. Each actionable note spawns a duelist 5–9 m ahead of the rail position at its beat. Duelists use lanes −0.55, 0 and +0.55 m, and their depth varies by beat to stagger them. A closing ring on each denizen counts down to its beat.
- **Bullet ribbons:** each phrase start in phases II and III queues a ribbon of six rounds. The ribbon arrives two beats later on the centreline at eye height. The phrase manoeuvre must move the head ≥ 0.30 m off that line to dodge it.
- **Flanker laser tells:** native `flankLane(perf, note)` limits flankers to at most one per measure. A flanker stands at x = ±0.78 m and sweeps a red laser onto the head over 2 beats.
- **Hellsinger cadence:** gun notes are shots. Where a blade strike shares a beat and `beat % 4 == 3`, the note becomes an off-hand whip instead. A hit is on-beat within ±125 ms (real time), and the combo multiplier only grows on on-beat hits.
- **Weapons:** a revolver (6 rounds) or lever rifle (4) sits in the right hand and a blade in the left, both from live MD3 sets 01–06. A reload swings out the cylinder or throws the lever and triggers bullet time.

## Bullet-time curve

Triggers are a wallrun leap (manoeuvre beats 0.25–0.85) and a cylinder or lever reload (0.45 s real).

```
enter : rate = 1 − 0.72·smoothstep(t / 90 ms)                → 0.28×
hold  : rate = 0.28
relock: target = first beat ≥ now + 0.35 beat
        rate = r0 + (1 − r0)·smoothstep(1 − remaining / (0.35 beat)), final step clamped to land on the beat
audio : playbackRate = rate (pitch drops with tempo), lowpass = 18000·(600/18000)^u, u = (1−rate)/0.72
```

The relock lands music time exactly on a charted beat, so strike timing never drifts. Notes that fall inside focus are absorbed, so a reload never costs the combo. On desktop a post pass desaturates the image, applies a teal grade, splits chroma and darkens the vignette. In XR a head-locked vignette shell does the same job.

## Counter and chain-attack state machine

```mermaid
stateDiagram-v2
    Idle --> Threat: intercept (bullet) / block (blade) note
    Threat --> Primed: counter within ±125 ms (catch or parry)
    Threat --> Idle: mistimed
    Primed --> Chaining: on-beat attack
    Chaining --> Chaining: on-beat attack (hits < cap)
    Chaining --> Finisher: hits == cap (2–4)
    Primed --> Idle: off-beat / unanswered
    Chaining --> Idle: off-beat / unanswered (chain broken)
    Finisher --> Idle: brass arc + shock ring, score += 500·len
```

`cap = min(energy ≥ .72 ? 4 : energy ≥ .40 ? 3 : 2, 2 + phase)`. A thrown bullet is caught by the gun hand, and a blade block is parried by the off-hand blade. Chained hits are joined by brass arcs between the staggered corridor enemies.

## VR comfort and spatial math

- **Rig:** stage→world = `T(0,0,railZ) · E · R_roll(about eye pivot) · T(lateral, lift, 0)`. Rolling about the eye stops the head from swinging toward the masonry.
- **Wallrun:** shift 0.46 m, lift 0.26 m (a sine arc), bank 22° (comfort cap 28°). Peak crown = 1.66 + 0.26 + 0.10 = **2.02 m**. The worst case is the native backflip lift of 0.39 m in the climax, giving 2.15 m, still ≤ **2.32 m**. Skull clearance stays ≥ 0.42 m in a 2.0 m aisle (minimum 0.12 m).
- **Knee-slide:** eye drops 0.70 m to 0.96 m (≥ 0.78 m minimum).
- **frameChange invariance:** rail delta = `rig_now · rig_prev⁻¹`. In the climax the harness uses native `CombatMotion::frameChange()`. A weapon hand is carried only by `hand ← Δ(hand + R_prev·Δstage)`, and it must track the directly computed hand to < 1e-4 m across the whole encounter. Swing speed is measured after removing Δ, so wallruns, slides and teleports produce **zero false swings**. Without the reframe the naive detector reports thousands.
- **STAGE return:** after the finisher, `E` is baked from `CombatMotion::map()`. It then blends over one bar about the eye: `e = e0 + (eye − e0)·s` and `yaw = yaw0·(1 − s)`. At `s = 1` the blend assigns `E = identity` outright, so `return_error = |rig.p − rail| + angle` is **exactly 0.0 m**.
- `clearWalkingRoom()` fits the requested 2.0 × 2.0 m STAGE into a 2.4 m physical room. With 0.12 m clearance it returns 1.76 × 1.76 m clear.

## Controls

| Desktop | WebXR |
|---|---|
| LMB shot · E whip · RMB/F counter | R trigger shot · L trigger whip · grips counter |
| A/D wallrun · C/Ctrl slide (±1 beat of the phrase prompt, otherwise queued) | L stick ←/→ wallrun, ↓ slide |
| R reload · T pistol⇄rifle · 1/2/3 queue phase · Space start/pause | A/X reload |

If nobody picks a manoeuvre at a phrase prompt, an assist picks L → R → slide so the ribbon still has a dodge. Served without `audio/`, the page falls back to synthetic charts and a click track.
