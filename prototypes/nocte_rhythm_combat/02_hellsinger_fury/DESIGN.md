# Prototype 02 · Fury Cadence & Counter-Chain

*Metal: Hellsinger* Fury escalation, *Pistol Whip* precision shooting and *Sairento VR* wallruns. The three **Nocte Tacita** tracks play as three phases of one fight. Each phase opens more of the Fury ladder.

| File | Role |
|---|---|
| `check_sim.cpp` | Standalone C++20 harness. It loads all three real beatmaps and the native `Score`, drives native `rhythm::CombatMotion` and `clearWalkingRoom`, and prints one line of JSON. |
| `index.html` | Playable Three.js prototype for WebXR and desktop. It uses the vendored `three.module.js`, live CC0 MD3 weapons through `../../rhythm_choreography/shared/md3_weapons.mjs` and the three real WAVs. |

```bash
IRON=${IRON_INCLUDE_DIR:-/home/blux/de-xr/Iron-Soldier-XR/include}
c++ -std=c++20 -O2 -Wall -Wextra -I native -I "$IRON" \
    prototypes/nocte_rhythm_combat/02_hellsinger_fury/check_sim.cpp -o /tmp/check_sim_fury && /tmp/check_sim_fury
python3 -m http.server   # from the repo root, then open /prototypes/nocte_rhythm_combat/02_hellsinger_fury/
```

## Three Nocte Tacita phases with Fury gates

| Phase | Track (uuid) | BPM / beats | Fury floor → cap | Unlocks |
|---|---|---|---|---|
| I · Intro | `ee9c358d…` | 136.0 / 158 | 1× → **2×** | Stalking, revolver precision shots (gun lane), on-beat counters |
| II · Advancing | `694b8e5c…` | 137.7 / 436 | 4× → **8×** | Rifle lever (rifle lane), **wallruns** at 4×+, **aerial reloads** |
| III · Combat | `a92ed4c9…` | 136.5 / 463 | 8× → **16×** | **Fury Slaughter**: beat-locked chain leaps and slaughter finishers |

A phase *gate* passes when that phase's cap tier is reached before its track ends. The next phase then seeds Fury at its floor threshold. If the gate fails, the player carries in only the Fury already earned and must climb the gap. The harness and the web build both check the beatmap title, beat count, BPM (median interval), WAV presence, and that `playlist.json` timestamps match each beatmap within 2 ms.

## Fury multiplier math

Fury `f ∈ [0, 400]`. Tier thresholds are `{0, 40, 100, 180, 280}`, which map to the multipliers `{1, 2, 4, 8, 16}`. The tier is clamped to the phase cap, and `f` is held just below the next threshold while capped.

- **Judgement:** Perfect is within ±45 ms. Good is within ±min(110 ms, 0.25 × beat period). The reload snap reads against a slowed cylinder, so its Good band widens to 0.30 × period.
- **Gains** (Perfect; Good earns half): shot 7, slash 7, counter 15, reload snap 12, chain link 10, finisher 18.
- **Off-beat:** a deed that misses the window costs `f −= 8`. It never resets the combo or interrupts a chain, so flow continues. The game allows one deed per beat, and a second deed on the same beat counts as off-beat.
- **Idle decay:** a beat with no deed costs `0.75 × tierIndex`. Higher tiers therefore demand continuous play.
- **Score** per deed: 100 for Perfect or 50 for Good, multiplied by the current multiplier. A finisher scores ×4.

## Active reload in 0.22× bullet time

The magazine holds six revolver rounds or five rifle rounds. Firing the last round opens the cylinder or throws the lever. World time then ramps 1 → **0.22×** over 0.10 s. Enemies, projectiles and VFX use world time, but the **music clock never slows**, so the beat grid stays authoritative. The player *snaps* the reload on the next beat with `R` or the right grip. An on-beat snap releases bullet time immediately (0.15 s ramp back) and earns Fury. A fumbled snap auto-completes 2 music beats after the reload began, with no Fury.

**Beat sync.** Bullet time dilates world time only. The music and beat clock advance in real time. The reload begins, the snap releases and the fumble times out on a beat boundary. The 0.15 s exit ramp is shorter than one beat (about 0.44 s), so 1.0× is restored before the next downbeat. The harness advances a separate song clock by real time only and checks it at every downbeat against the beatmap `time_s`. This includes the first downbeat after each dilation. It asserts `relock_err_s < 1e-6` (measured 1.9e-12 s), `beat_desync == 0` (an exit ramp never spills past a beat) and `exits_on_beat == exits`. In the web build a lowpass filter dips the music to 900 Hz while bullet time holds. MD3 `breech_open`, `rearm` and `fire` clips play through `RhythmWeaponRig.update(dt, {reloading, bulletTime})`. A reload that starts during a wallrun counts as **aerial**.

## Counters

The beatmap's `blade: counter` or lane `riposte` beats telegraph one beat ahead. The nearest warden glows teal and rocks back. A counter on that beat with `Space` or the left grip is the highest-value deed. If the player leaves it unanswered, the hit lands for `f −= 8` and the music keeps going.

## Wallrun trigger (Advancing only)

A wallrun starts at 4×+ on `phrase_start`, or on beat 8 of a 16-beat block when `energy ≥ 0.55`. The player can also trigger it with `Q` or the left stick click. There must be at least 8 beats since the previous run. The run lasts 4 beats. Its envelope `e(u) = smooth(u/0.2) · smooth((1−u)/0.2)` drives:

- a lateral shift of up to 0.60 m toward the wall, clamped so the head stays inside |x| ≤ 0.88 m (2.0 m aisle minus 0.12 m head margin)
- a lift of up to 0.14 m, clamped to the 2.22 m eye cap (0.10 m under the **2.32 m** vault spring)
- a camera bank of up to **10°** away from the wall, pivoting about the head. The measured peak roll rate is 47°/s against a 60°/s limit. The comfort vignette scales with `e`.

## Chain attacks (Combat only, 16×)

An on-beat deed on an **even** beat at 16× starts a chain on the nearest warden. The chain follows the native `CombatMotion` cadence: **odd beats leap**, travelling to a landing beside the next target and holding the last 28% of the beat for lining up a hit. **Even beats strike**: an on-beat strike kills the target and advances to the nearest survivor. A chain ends after 6 links, after 2 off or missed strikes, or when no target remains. With 4 or more links it ends in a **slaughter finisher** that earns +18 Fury, scores ×4 and clears every warden within 3 m. In C++ the leaps are native `rhythm::CombatMotion::step()` with the remaining pack passed as `residents`, so landings respect body clearance and line of sight in the 2 m aisle.

## Rig, reframe and STAGE return

The rig transform is `T = W ∘ C`. `C` is the native `CombatMotion` transform. `W` is the wallrun bank, lift and shift applied about the current head. On every substep `frameChange = T_new · T_old⁻¹` is applied to world-space hands, so hand poses in head space stay invariant. Measured drift is about 1 µm. In the web build the camera and controllers share one `stage` group, which gives the same invariance by construction.

When combat ends, the transform freezes for one **heroic-hold** beat (0 m drift, vignette). The next downbeat then **blinks** the stage to identity: `CombatMotion::end()` runs and the wallrun is cleared. The head maps exactly onto its saved anchor, with a **0.0 m / 0.0 rad** error. `clearWalkingRoom()` validates the 2 m × 2 m STAGE play space at startup. The game still owns grid translation, and no clip moves the tracked head.

## Harness checks (all must pass)

- Intro peaks at exactly 2×, Advancing at exactly 8× and Combat at 16×, and every gate passes. The fight holds 16× for more than 32 beats.
- Advancing has at least 3 wallruns and at least 1 aerial reload. Across the fight there are at least 20 reloads with at least 12 snaps, and bullet time reaches exactly 0.22×.
- **Bullet-time beat sync:** every exit starts on a beat, 1.0× is back by the next downbeat, and the beat-clock relock error stays below 1e-6 s.
- The fight has at least 60 on-beat counters. Combat has at least 4 chains, 16 links, 2 finishers and 8 native leaps. No chains or wallruns appear outside their phases.
- Off-beat deeds occur but are outnumbered by Perfect deeds.
- The head stays inside |x| ≤ 0.88 m. Eye height stays at or below 2.22 m for the 1.66 m player and for the tall (2.00 m eye) wallrun-and-leap test.
- The bank stays within 12° and 60°/s, hand reframe drift stays below 1e-4 m, the hold is frozen, and the return error is below 1e-6 m.
