# Vesper Ossuary · Six Rhythm Choreography Prototypes

Six distinct beatmap/rhythm combat prototypes extending Vesper Ossuary's established rhythm engine (`native/rhythm_game.hpp`, `native/rhythm_motion.hpp`, `native/rhythm_group.hpp`, `native/physical_room.hpp`) with:

1. **Rhythmic on-beat attacks** synced to the real Vesper soundtrack (`audio/rhythm/playlist.json` + `audio/rhythm/beatmaps/*.json`).
2. **Bullet time when reloading or casting spells** (time dilation + audio pitch/lowpass shaping + beat-sync recovery).
3. **Hellsweeper/Sairento-style acrobatics between attacks** (wall-runs, backflips, somersaults, slides, vault-launches, aerial dashes) respecting the 2.32 m corridor vault ceiling, 2 m aisle clearance, and `frameChange()` hand-reframe invariance.
4. **Return to original playspace position** when ceasing combat, anchored to `clearWalkingRoom()` STAGE coordinates with `0.0 m` final error.

**[Open the 6-Way Interactive Showcase](showcase/index.html)** · **[Aggregated C++ Metrics JSON](showcase/metrics.json)** · **[Run All C++20 Checks](run_all_checks.sh)**

---

## Launch the Browser Showcase

From the repository root, start a local HTTP server (uses vendored Three.js at `tools/three_rhythm/node_modules/three/` and real WAVs/beatmaps in `audio/rhythm/` — no CDN required):

```sh
python3 -m http.server 8174 --bind 127.0.0.1
```

Then open `http://127.0.0.1:8174/prototypes/rhythm_choreography/showcase/` to compare all six approaches and launch each playable 3D prototype.

---

## Run All C++20 Native Simulation Checks

Compile and run all six standalone `check_sim.cpp` harnesses against the production `native/` headers and real `audio/rhythm/beatmaps/` data, regenerating `showcase/metrics.json`:

```sh
./prototypes/rhythm_choreography/run_all_checks.sh
```

Set `IRON_INCLUDE_DIR` if your Iron-Soldier-XR / Mecha-Hack-XR headers live outside `/home/blux/de-xr/Iron-Soldier-XR/include` or `../Mecha-Hack-XR/include`.

---

## 6-Way Comparison Matrix

All six prototypes passed `c++ -std=c++20 -O2 -Wall -Wextra` verification against `audio/rhythm/beatmaps/0dd0740b-ba10-4643-ba2f-7690cb9d5c0d.json` (*Pro Se Salva (Remix)*, 137.8 BPM, 568 beats).

| # | Prototype | Beatmap Paradigm | Bullet-Time Curve (Reload & Spell) | Acrobatic Grammar | Playspace Return | Verified C++20 Metrics |
|---|---|---|---|---|---|---|
| **01** | **[Pendulum Rail](01_pendulum_rail/index.html)** ([DESIGN](01_pendulum_rail/DESIGN.md)) | Continuous 16-beat phrase rails, paired guard→counter & catch→riposte ribbons, flanker accent steals | **Chamber Focus**: `0.30×` (80 ms ease-in, lowpass pitch-down); downbeat phase-relock (`8.1 ms` err) | Odd-beat Pendulum Arcs (wall-runs L/R, low slides, backflips) | **Beat-Synced Rewind Glide**: 2-beat inverse arc + STAGE floor tether | Peak `2.05 m`, clear `≥0.28 m`, reframe `2.46e-6 m`, return `0.0 m / 0.0 rad` |
| **02** | **[Stanza Stance-Wheel](02_stanza_stance/index.html)** ([DESIGN](02_stanza_stance/DESIGN.md)) | 4-quadrant radial beatmap (N/E/W/S), 8-beat locked stances (Blade, Gun-Fu, Arcane, Heavy) | **Breath-Hold Stasis**: `0.15×` world + heartbeat sub-pulse; on-pulse finish → `1.25×` surge | Vault-launches & aerial somersaults with slow-mo apex aim windows | **Heroic Hold + Downbeat Blink-Anchor**: 1-beat hold + compass vignette → zero-drift blink | Peak `2.14 m` (tall `2.22 m`), `\|x\|≤0.22 m`, reframe `7.82e-7 m`, return `0.0 m` |
| **03** | **[Polyrhythmic Dual-Hand](03_poly_tempo/index.html)** ([DESIGN](03_poly_tempo/DESIGN.md)) | Split-stream: weapon quarter-notes + independent half-time/triplet caster `timedStrokes` + off-beat flankers | **Elastic Rubato**: C² bell curve (`1.0×→0.35×→1.0×`), `2.50×` real-time stretch, `0` bar drift | Banked Wall-Runs (`≤26.0°` VR comfort roll) & Corkscrew Aerial Dashes | **Ghost-Step Collapse**: `1.51 s` smooth collapse + glowing STAGE ghost footprint | Peak `2.04 m`, clear `≥0.24 m`, reframe `3.05e-7 m`, return `0.0 m` |
| **04** | **[Gravity Cadence](04_gravity_cadence/index.html)** ([DESIGN](04_gravity_cadence/DESIGN.md)) | Energy-gated escalation: low grounded duels, mid slide-by volleys, high (`≥0.72`) airborne chains | **Apex Bullet-Time**: mid-maneuver apex gravity freeze (`0.20×` world, `0.45×` pitch, `2.0 s` cap) | 6-Move State Graph (Backflip, Cartwheel, PowerSlide, WallKick, Vault, Blink) w/ anti-consecutive-inversion | **Parabolic Recall Arc**: upright deceleration arc directly onto saved `anchor` | Peak `2.16 m`, `\|x\|≤0.86 m`, reframe `1.58e-6 m`, return `0.0 m / 0.0 rad` |
| **05** | **[Tactical Metronome](05_tactical_metronome/index.html)** ([DESIGN](05_tactical_metronome/DESIGN.md)) | 4-beat pre-visualized Choreography Cards telegraphed with diegetic gothic lancet pips (`melee_cue.hpp`) | **Musical Fermata**: 1-beat seamless ambient drone loop at `0.25×` enemy speed, `0` beat desync | Horizon-stabilized (`0.0°` tilt) snap-pivots, crouched slides & pillar-hops (+ opt-in inversion) | **STAGE-Aware Blend/Recall**: `0.60 s` blend if `≤0.5 m`, else 1-beat recall step | Peak `2.08 m`, `\|x\|≤0.84 m`, reframe `2.46e-7 m`, near/far return `0.0 m` |
| **06** | **[Blood Waltz](06_blood_waltz/index.html)** ([DESIGN](06_blood_waltz/DESIGN.md)) | Outcome-branching beat-graph (Parry→Slingshot Vault, Catch→Aerial Riposte, Miss→Recovery Slide, Flanker→Wall-Run) | **Adrenaline Siphon**: Focus-backed `0.22×` dilation + radial PSX dither ring, `0.65×` soft floor when empty | Parry-Slingshot & Ricochet Chain (wall-run ricochets, knee-slides, 360° spin-slashes, backflip-fire) | **Spiral-Down Grounding**: `1.53 s` kinetic spiral smoothly settling over `anchor` | Peak `2.00 m`, `\|x\|≤0.86 m`, reframe `8.37e-7 m` (`0` false swings), return `0.0 m` |
