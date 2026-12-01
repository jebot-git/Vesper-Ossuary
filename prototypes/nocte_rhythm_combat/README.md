# Vesper Ossuary · Nocte Tacita VR Rhythm Combat Prototypes

Four VR rhythm combat prototypes blending *Pistol Whip*, *Metal: Hellsinger*, and *Sairento VR* over Vesper Ossuary's native C++20 rhythm and spatial-room headers (`native/rhythm_game.hpp`, `native/rhythm_motion.hpp`, `native/rhythm_group.hpp`, `native/physical_room.hpp`) and driven by the three archived **Nocte Tacita** tracks as a three-phase combat arc.

## Native play

The Quest prototype starts in **Corridor Whip**. Open the pause menu and cycle the rhythm style to play Fury Cadence, Wallrun Ballet, Chain Conductor or Standard Rhythm. Loading a save restores its recorded style. Desktop launchers can select a style with `--dungeon --rhythm-combat --nocte-mode corridor|fury|wallrun|chain|standard`.

The four Nocte styles follow the Intro, Advancing and Combat recordings in order. Movement uses the walls and available landing space in the generated dungeon. The music keeps time while reloads, aimed runes and mode-specific focus windows slow projectiles, enemy movement and combat effects.

- **Corridor Whip** pairs slides and wall runs with short attack phrases. Guard or catch on beat, then land two strikes in Intro, three in Advancing or four in Combat.
- **Fury Cadence** grades hits, defences and cartridge seating. Its Fury tiers reach 2×, 8× and 16× across the tracks. At 16× in Combat, land six on-beat strikes to complete Slaughter.
- **Wallrun Ballet** pairs wall runs with kick-offs and slides. Aerial focus slows the exchange near the apex. Counter on beat to request another wall run, then land three timed strikes to finish the sequence. A kick-off uses the last wall contact and the available landing clearance.
- **Chain Conductor** banks up to six links from on-beat defences. The spend threshold is three links in Intro, four in Advancing and six in Combat. Aim at a foe and squeeze the grip on beat. Sweep the controller across visible foes during the opening beat to mark them. In Combat, mark every visible participant. The committed phrase alternates the equipped weapons, strikes the marked targets in order and ends with a stronger hit.

## Recordings

1. **Phase 1 — Intro (`136.0 BPM`, `158` beats, `69.72 s`)**: `audio/rhythm/ee9c358d-c5e9-44ad-9661-6c518ee03b57.wav` + `audio/rhythm/beatmaps/ee9c358d-c5e9-44ad-9661-6c518ee03b57.json`
2. **Phase 2 — Advancing (`137.7 BPM`, `436` beats, `189.80 s`)**: `audio/rhythm/694b8e5c-3515-49f2-a540-ea9ee5344647.wav` + `audio/rhythm/beatmaps/694b8e5c-3515-49f2-a540-ea9ee5344647.json`
3. **Phase 3 — Combat (`136.5 BPM`, `463` beats, `203.20 s`)**: `audio/rhythm/a92ed4c9-2d86-4679-a5c9-7db4556a3a1e.wav` + `audio/rhythm/beatmaps/a92ed4c9-2d86-4679-a5c9-7db4556a3a1e.json`

**[Open the 4-Way Interactive Showcase](showcase/index.html)** · **[Aggregated C++20 Metrics JSON](showcase/metrics.json)** · **[Run All C++20 Checks](run_all_checks.sh)**

---

## Launch the Browser Showcase

From the repository root, start a local HTTP server (requires Three.js installed with `npm ci --prefix tools/three_rhythm` at `tools/three_rhythm/node_modules/three/`, shared CC0 MD3 weapons via `prototypes/rhythm_choreography/shared/md3_weapons.mjs`, and real WAVs/beatmaps in `audio/rhythm/` — zero CDN dependencies):

```sh
python3 -m http.server 8174 --bind 127.0.0.1
```

Then open `http://127.0.0.1:8174/prototypes/nocte_rhythm_combat/showcase/` to audition the 3-phase *Nocte Tacita* timeline, use the current CC0 Infirmary Relic MD3 set, compare live `metrics.json` results, and launch each WebXR/desktop 3D prototype.

---

## Run All C++20 Native Simulation Checks

Compile and run all four `check_sim.cpp` harnesses with `c++ -std=c++20 -O2 -Wall -Wextra` (failing on any compiler warning) against `native/` + Iron/Mecha headers and all three *Nocte Tacita* beatmaps, regenerating `showcase/metrics.json`:

```sh
./prototypes/nocte_rhythm_combat/run_all_checks.sh
```

Set `IRON_INCLUDE_DIR` if your Iron-Soldier-XR / Mecha-Hack-XR headers live outside `/home/blux/de-xr/Iron-Soldier-XR/include` or `../Mecha-Hack-XR/include`.

---

## 4-Way Verification Matrix (4/4 PASS · 0 Warnings)

All four prototypes simulate all **1,057 beats** across the three *Nocte Tacita* tracks while respecting the `2.32 m` vault ceiling, `2.0 m` corridor aisle, `frameChange()` hand-reframe invariance (`0` false swings), beat-synced bullet-time, wallruns, on-beat counters, chain attacks, and `0.0 m` STAGE playspace return.

| # | Prototype | Core Loop | Peak Head (≤ 2.32 m) | Aisle `\|x\|` / Clear | `frameChange` Err | Bullet-Time & Beat-Sync | Wallruns | Counters | Chains | STAGE Return |
|---|---|---|---|---|---|---|---|---|---|---|
| **01** | **[Corridor Whip & Wall-Slide](01_corridor_whip/index.html)** ([DESIGN](01_corridor_whip/DESIGN.md)) | Pistol Whip rail + banked wall-slides + bullet ribbons + 2–4-hit chains | `2.150 m` | `0.420 m` rail (`0.140 m` climax) | `1.53e-5 m` (`0` false swings) | `0.28×` · `110/110` relocks on-beat (`26.1 ms` mean) | `71` (+ `35` slides) | `106` (`81` parry / `25` catch) | `77` (`208` hits, max `4`) | `0.0000 m` |
| **02** | **[Fury Cadence & Counter-Chain](02_hellsinger_fury/index.html)** ([DESIGN](02_hellsinger_fury/DESIGN.md)) | Hellsinger `1×→16×` Fury ladder + active-reload snaps + Slaughter chains | `2.049 m` (tall `2.220 m`) | `\|x\| ≤ 0.874 m` (`0.126 m` clear) | `1.08e-6 m` | `0.22×` · `33/33` on-beat exits (`1.88e-12 s` relock, `0` desync) | `31` (`7` aerial reloads) | `94` | `31` (`174` links, `29` finishers) | `0.0000 m` |
| **03** | **[Sairento Wallrun Ballet](03_sairento_wallrun/index.html)** ([DESIGN](03_sairento_wallrun/DESIGN.md)) | L↔R wallruns (`≤ 24°` roll) + ricochet leaps + apex slow-mo + parry-slingshots | `2.220 m` | `\|x\| ≤ 0.800 m` (`0.505 m` enemy clear) | `6.21e-7 m` (`0` false swings) | `0.20×` · `78` apex triggers (`0` cap hits, `0.80×` audio) | `144` (`76` L / `68` R, `161` kicks) | `123` (`94` slingshots) | `70` (max `8`, `18` finishers) | `0.0000 m` |
| **04** | **[Counter-Chain Conductor](04_chain_duet/index.html)** ([DESIGN](04_chain_duet/DESIGN.md)) | Parry/catch Chain-Link banking (up to 6) + elastic bullet-time target tagging | `1.920 m` | `\|x\| ≤ 0.860 m` (`0.339 m` enemy clear) | `1.08e-6 m` (`0` false swings) | `0.25×` · exit `1.0×` on-beat (`≤ 3.84e-12 s` relock) | `26` (`24` links harvested) | `254` (`185` parry / `50` catch) | `55` (`20` 6-link symphonies) | `0.0000 m` |
