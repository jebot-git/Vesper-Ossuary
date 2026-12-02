# Clear Rhythmic Sentence — VR Combat Prototype

An uncluttered, readable 3D Three.js + WebXR combat prototype and matching C++20 simulation for **Vesper Ossuary**. It combines a single-cue rhythmic sentence, branching on-beat combos, continuously moving and animated Sega Saturn / PSX MD3 enemies, phantom encounter walls, and selective-greyscale reload & spellcasting bullet-time (down to a complete `0.00×` time stop).

## Core Mechanics

1. **Clear Rhythmic Sentence (1 Active Cue at a Time)**:
   - Three live PSX enemies (`ward_husk`, `scythe_warden`, `theatre_butcher`) continuously circle, strafe, step in, and play 36-frame MD3 vertex animations.
   - Only one unambiguous spatial cue (`PARRY_RAIL`, `DODGE_LANE`, or `CATCH_DIAMOND`) is active at a time, with a converging beat ring synced to *Nocte Tacita Combat* and a STAGE floor navigation chevron pointing toward the active attacker.
   - **On-Beat Clear** → enters a 4-hit **Same-Enemy Combo** on the staggered attacker.
   - **Off-Beat Clear or Pure Dodge** → skips combo (0 combo hits) and advances cleanly to the **next** living enemy.
2. **Phantom Walls**:
   - Custom GLSL `ShaderMaterial` gothic lancet barrier locks the encounter perimeter during combat and dissolves cleanly once all enemies are defeated.
3. **Reload Bullet-Time (`R`)**:
   - Slows the world to `0.25×` and desaturates the world, arena, walls, and enemies to **greyscale** while player hands and live CC0 MD3 weapon (`breech_open` / `rearm`) remain in **full color**.
   - Enemy attacks still advance in slow-motion and can hit the player if reload stalls; taking damage **immediately** snaps bullet-time off (`1.00×`, full color restored).
4. **Spellcasting Bullet-Time (`F`)**:
   - Enters the same greyscale-world, damage-interruptible bullet-time with a full-color 3D floating rune guide.
   - Completing Runes 1–4 progressively slows world time (`0.35× → 0.18× → 0.06× → 0.00×` **Complete Time Stop**, freezing enemies, projectiles, animations, flames, and dust motes). Releasing fires a full-color arcane bolt and resumes `1.00×`.

## Launch the Playable 3D + WebXR Prototype

Serve the repository root with Python's built-in HTTP server (zero CDN dependencies; uses vendored Three.js and local *Nocte Tacita* audio):

```bash
python3 -m http.server 8174
```

Open in a desktop browser or Quest WebXR browser:

```text
http://localhost:8174/prototypes/rhythm_sentence/
```

## Controls

| Action | Desktop (Keyboard / Mouse) | WebXR (Controllers / HMD) |
| :--- | :--- | :--- |
| **Clear Cue / Combo Strike / Trace Rune** | `Space` or Left Click | Right Trigger (`selectstart`) |
| **Dodge Left / Right (→ Next Enemy)** | `A` / `D` or `←` / `→` | Physical head-lean inside STAGE |
| **Reload Bullet-Time (`0.25×`)** | `R` | Right Grip (`squeezestart`) |
| **Spellcast Bullet-Time / Release Spell** | `F` | Left Trigger / Left Grip |
| **Draw Spell Runes 1–4** (while casting) | `1`, `2`, `3`, `4` (or Click / `Space`) | Left Trigger (`selectstart`) |
| **Switch Weapon Class** (outside spellcast) | `1`–`4` or `Q` | HUD buttons |
| **Cycle Weapon Variant** | `V` | HUD selector |
| **Look Around / Reset Arena** | Drag Mouse / `X` | HMD tracking / Reset button |

## C++20 Simulation Verification

Compile and run the standalone C++20 verification harness from the repository root:

```bash
c++ -std=c++20 -O2 -Wall -Wextra \
  -I native -I /home/blux/de-xr/Iron-Soldier-XR/include \
  prototypes/rhythm_sentence/check_sim.cpp -o /tmp/check_rhythm_sentence \
  && /tmp/check_rhythm_sentence
```

## Verified Metrics

### C++20 Simulation (`check_sim.cpp` — 0 warnings, `PASS`, rc=0)

| Check / Metric | Verified Result | Requirement |
| :--- | :--- | :--- |
| Beatmaps loaded (*Nocte Tacita* Advancing + Combat) | `2` (`436` / `463` notes) | Real beatmap data |
| Max concurrent cues | `1` | Uncluttered single-cue sentence |
| Scenario A: On-beat clear → same-enemy combo | `3` hits on target `0` | Multi-hit combo on SAME enemy |
| Scenario B: Off-beat clear / dodge → next enemy | Enemy `0 → 1 → 2`, `0` combo hits | Advances to NEXT enemy (0 combo) |
| Scenario C: Reload bullet-time & damage interrupt | `0.25×`, `world_greyscale=true`, `player_full_color=true`, stall hit `-18 HP` → `1.00×` & greyscale off | Vulnerable slow-mo; damage ends bullet-time |
| Scenario D: 4-rune progressive slowdown & time-stop | `[0.35, 0.18, 0.06, 0.00]`, early damage interrupt `true`, `0.000000 m` enemy/proj motion & `0.000000` attack delta during stop, `1.00×` resume | Monotonic slowdown to `0.00×` freeze + clean resume |
| Scenario E: Enemy locomotion, phantom walls & STAGE | Min travel `0.806667 m`, walls locked→unlocked (`1` blocked exit), `frameChange` max err `0.000000 m` (`0` false swings), STAGE return `0.000000 m` | Continuous motion, wall lock/unlock, hand-reframe invariance |

### Web / Three.js & PSX Asset Verification

| Check | Verified Result |
| :--- | :--- |
| `node --check` (`md3_enemies.mjs`, `arena_app.mjs`) | **PASS** (0 syntax errors; `index.html` has no inline JS) |
| PSX MD3 + TGA smoke test: `ward_husk` | **PASS** — 36 frames, 446 tris, 4 tags, `256×256` TGA |
| PSX MD3 + TGA smoke test: `scythe_warden` | **PASS** — 36 frames, 326 tris, 4 tags, `256×256` TGA |
| PSX MD3 + TGA smoke test: `theatre_butcher` | **PASS** — 36 frames, 276 tris, 4 tags, `256×256` TGA |
| Asset & vendored dependency audit | **PASS** — 9/9 local paths verified (vendored Three.js + `VRButton`, zero CDN, real *Nocte Tacita* WAV + beatmap) |
