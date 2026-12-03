# Video Rendering Handoff — Iteration 13: Vesper Valkyrie (*Sairento VR* × *Hellsweeper VR*)

This document is a **complete, self-contained specification** for a separate video-rendering agent to build `render_demo_native.cpp` and `render_demo.py` inside `prototypes/combat_iterations/13_sairento_hellsweeper_acrobatics/`, producing:
- `prototypes/combat_iterations/13_sairento_hellsweeper_acrobatics/demo_preview.mp4` (`1280x720`, `30 fps`, `20.0 s` / `600` frames, `libx264` `yuv420p`, muxed stereo AAC audio)
- `prototypes/combat_iterations/13_sairento_hellsweeper_acrobatics/demo_frames.jpg` (`3x2` contact sheet at `t = 2.0, 5.2, 8.4, 11.6, 14.8, 18.0 s`)

---

## 1. Reference Renderer Architecture

Mirror the proven software-rasterized MD3 + real-sim pipeline in:
- [01_blood_and_brass_v2/render_demo_native.cpp](../01_blood_and_brass_v2/render_demo_native.cpp) — C++20 native software rasterizer (`loadMD3`, Z-buffered triangle rasterizer, perspective camera driven by HMD world pose including banked wall-run roll & crest pitch, 3D weapon & enemy meshes, diegetic overlays, raw `1280x720` RGB24 stdout stream)
- [01_blood_and_brass_v2/render_demo.py](../01_blood_and_brass_v2/render_demo.py) — compiles native binary, pipes `600` raw RGB24 frames into `ffmpeg` with *Nocte Tacita* audio, builds `3x2` contact sheet `demo_frames.jpg`, and prints `ffprobe` JSON summary.

**Audio Track (*Nocte Tacita*)**:
- `audio/rhythm/a92ed4c9-2d86-4679-a5c9-7db4556a3a1e.wav`

---

## 2. Exact C++20 Simulation API (`sim.hpp`)

Include `prototypes/combat_iterations/13_sairento_hellsweeper_acrobatics/sim.hpp` (pulls in `../quest3_controls.hpp` and `../roster_24.hpp`).
Namespace: `vesper::vr::combat_iter::iter13` (with `vesper::vr::combat_iter::quest3` and `vesper::vr::combat_iter`).

### Initialization
```cpp
VesperValkyrieSim sim;
vesper::vr::PhysicalRoom room{};
room.floor = {{-2.0f, 0.f, -2.0f}, {2.0f, 0.f, -2.0f}, {2.0f, 0.f, 2.0f}, {-2.0f, 0.f, 2.0f}};
vesper::dungeon::Playspace stage{3.2f, 3.2f};
sim.reset(room, stage, iron::Vec3{0.0f, 1.66f, 0.0f}, 0.12f);
```

### Core Per-Frame Drive (sub-stepped at `dt = 1.0f / 90.0f`, 3 sim sub-steps per `30 fps` video frame)
- `sim.equipWeapon(vesper::hands::Side side, int weapon_index)` — equips any `0..23` weapon from `kRoster24`, or `-1` for an empty Rune-casting hand.
- `sim.startResidentAttack(ResidentSlot slot, float telegraph_s, float damage, bool high_sweep)`
- `sim.spawnVolleyBolt(ResidentSlot source, iron::Vec3 target_pos, float speed_mps, vesper::Ammo ammo, bool catchable, bool high_trajectory = false)`
- `sim.loadPistolRound(vesper::hands::Side side)` / `sim.loadRifleRound(vesper::hands::Side side)`
- `sim.launchCrestInversion()` — optional explicit trigger (also triggered via `thumbstick_click` near Wall-Kick / Vault apex)
- `sim.step(dt_real, raw_head_stage_pose, left_stage_input, right_stage_input)` — pass STAGE-local poses; `sim.step(...)` automatically computes the acrobatic `stage_pose`, passes `stage_delta` (`frameChange()`) to `Quest3Rig::update(...)`, and enforces `|bank_roll_deg| <= 22 deg`, `head_y <= 2.32 m`, `|x| <= 0.80 m`, and exact `0.0000 m` anchor landing.

### State Readbacks for Rendering & Overlays
- **Camera, Acrobatics & Comfort Bounds**:
  - `sim.locomotion.headWorldPos()`, `sim.q3.rig.head.q`, `sim.head_yaw_rad`
  - `sim.acro_state`, `acroStateName(sim.acro_state)` (`grounded`, `wall_run`, `wall_kick_ricochet`, `crouch_slide`, `upright_vault`, `crest_inversion`)
  - `sim.wall_side` (`-1` left ossuary wall, `+1` right ossuary wall), `sim.bank_roll_deg` (`[-22..+22]`), `sim.crest_pitch_deg`
  - `sim.locomotion.anchorDriftMeters()`, `sim.max_observed_head_y_m` (`<= 2.32 m`)
- **Bullet-Time, Focus Energy & Hitstop**:
  - `sim.bullet_time_active`, `sim.timeScale()` (`0.25f` in apex/slide bullet-time, `0.0f` during `60 ms` hitstop, `1.0f` normal)
  - `sim.focus_energy` (`0.0 .. 100.0`), `sim.hitstop_s`, `sim.aerialDamageMultiplier()` (`1.60f` in `CrestInversion`)
- **Playspace (`clearWalkingRoom`)**:
  - `sim.locomotion.clear_room`, `sim.locomotion.head_stage_pos`, `sim.locomotion.neutral_head_xz`, `sim.locomotion.crouched`, `sim.locomotion.forward_lunge_active`, `sim.locomotion.dodge_lean_active`
- **Hands, Thrown Swords, Runes & Holsters**:
  - `sim.q3.left()`, `sim.q3.right()`, `sim.q3.twoHandedBraced()`, `sim.q3.trackingStatus(side)`
  - `sim.q3.holsterWorldPos(Q3HolsterSlot)` (`LeftHip`, `RightHip`, `ChestLeft`, `ChestRight`)
  - `sim.thrown_swords[0..1]` (`active`, `embedded`, `weapon_index`, `pos`, `spin_rad`)
  - `sim.runes[0..1]` (`tracing`, `last_cast`, `path_len_m`), `sim.weapon_imbue[0..1]` (`Ignis`, `Fulmen`, `Vespera`)
- **3 Dungeon Residents**: `sim.residents[0]` (`Lead`), `sim.residents[1]` (`FlankerL`), `sim.residents[2]` (`FlankerR`):
  - `r.pos`, `r.hp / r.max_hp`, `r.guard / r.max_guard`, `r.alive`, `r.guard_broken`, `r.burn_s`, `r.shock_s`, `r.chill_s`, `r.active_attack`, `r.high_sweep`, `r.timeToImpactS()`
- **Firearms, Polearm Spin & Projectiles**:
  - `sim.pistols[0..1]` (`capacity`, `loadedCount()`, `cylinder_open`, `free_riposte_ready`, `chambers`), `sim.selected_ammo`
  - `sim.rifles[0..1]` (`capacity`, `totalRounds()`, `chambered`, `magazine`, `release_gate_locked`, `lever_gesture.progress()`)
  - `sim.polearm_spin.shield`, `sim.polearm_spin.center`, `sim.polearm_spin.shieldRadius`
  - `sim.projectiles` (`pos`, `active`, `marked_catchable`, `high_trajectory`, `deflected`, `caught_by_pistol`, `evaded_by_slide`)
- **Haptics & Event Log**:
  - `sim.q3.haptics.pending()` / `drain()` (`wall_run`, `wall_kick`, `crest_invert`, `parry_clang`, `sword_throw`, `sword_embed`, `recall_snap`, `rune_complete`, `holster_swap`, `cylinder_click`, `brace_snap`, `lever_snap`)
  - `sim.events` — drive center-top combat callout banner.

---

## 3. Verified Real PSX MD3 Enemies & `kRoster24` MD3 Weapons

### 3.1 Enemy Models (Base: `prototypes/cc0_enemy_roster_psx`)
All paths verified on disk:

| Resident Slot | Aisle Pos | MD3 Path | Skin Path | Role |
|---|---|---|---|---|
| `ResidentSlot::Lead` (0) | `(0.00, 0.0, -2.05)` | `models/ossuary_sovereign.md3` | `skins/ossuary_sovereig_50b179e34f51.tga` | Center aisle anchor / Parry-Slingshot & Polearm target |
| `ResidentSlot::FlankerL` (1) | `(-0.85, 0.0, -1.75)` | `models/crest_stalker.md3` | `skins/crest_stalker_b916bee052e3.tga` | Left wall-run flanker / Sword Throw & Rune target |
| `ResidentSlot::FlankerR` (2) | `(0.85, 0.0, -1.75)` | `models/reliquary_seraph.md3` | `skins/reliquary_seraph_a49b24deb78e.tga` | Right volley emitter / Bolt-Catch & Rifle target |

### 3.2 Featured `kRoster24` Weapons (Base: `prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic`)
Verified skins on disk: `skins/d219648097568bdc20d7.tga` (Sword), `skins/439ffc5338cfa9fcf8a1.tga` (Polearm/Pistol/Rifle).

| Roster Idx | Slot ID | Class | Model Path | Featured Beat |
|---|---|---|---|---|
| `0` | `hourhand_rapier` | Sword | `models/sword/hourhand_rapier.md3` | Wall-Run `+PARRY SLINGSHOT`, Mid-Air Sword Throw (`sword_throw`) & Telekinetic Recall (`recall_snap`) |
| `14` | `condemned_visage` | Pistol (4-rd) | `models/pistol/condemned_visage.md3` | Crouch-Slide fire, `A/X` 5-Ammo cycle, `B/Y` round-preserving latch, Bolt-Catch `0`-cost Free Riposte & `+CREST SHOT` (`1.60x`) |
| `10` | `sunken_abbot` | Polearm | `models/polearm/sunken_abbot.md3` | Strict 2H Braced Mode 1 Aerial Cleave & Mode 2 `0.0 HP` Guard-Shatter Sweep |
| `8` | `mourning_oar` | Polearm | `models/polearm/mourning_oar.md3` | Strict 2H Braced Mode 3 Front Pinwheel `PolearmSpin::shield` Bolt Deflect -> `+PARRY SLINGSHOT` |
| `23` | `triune_obelisk` | Rifle (5-rd) | `models/rifle/triune_obelisk.md3` | Foregrip-Braced `Trigger`-Held `RifleLeverGesture` (`lever_snap`), Release Gate, & Apex `0.25x` **`+APEX LANCE`** |

---

## 4. 20.0-Second Beat-by-Beat Choreography (`0.0s .. 20.0s`)

- **`0.0s – 3.5s` — Banked Wall-Run (`-22 deg`), `+PARRY SLINGSHOT` & Cross-Aisle Wall-Kick Ricochet**:
  - Player starts at `(-0.45, 1.66, 0.0)` near the left `2.0 m` ossuary aisle wall holding `hourhand_rapier` (Right) and `condemned_visage` (Left).
  - Clicks `thumbstick_click` -> launches banked **Wall-Run** (`|bank_roll_deg| <= 22 deg`, `|x| <= 0.80 m`, `head.y <= 2.32 m`).
  - `Lead` (`Ossuary Sovereign`) swings; Right sword parries mid-wall-run -> **`+PARRY SLINGSHOT`** (`60 ms` hitstop, `parry_clang` haptic, Focus refill, chains directly into a cross-aisle **Wall-Kick Ricochet** to the right wall!).
  - Near Wall-Kick apex, world time dilates to **`0.25x`** (`FOCUS 0.25x` teal-gold vignette).
- **`3.5s – 7.2s` — Physical Crouch-Slide (`head.y <= 1.15 m`, `>= 22 cm` lunge) & Pistol Free Riposte**:
  - Landing at exact `0.0000 m` STAGE anchor, `Lead` telegraphs a high sweep while `FlankerR` (`Reliquary Seraph`) fires a high volley.
  - Player executes a real physical crouch (`1.04 m`) + forward lunge (`0.28 m`) -> **`+OSSUARY SLIDE`** (`0.25x` bullet-time, evades both high sweep & volley for **`0` HP damage**!).
  - While sliding, Left hand fires `condemned_visage`, taps `A` to cycle `Plain -> Aether`, taps `B` away from holsters to open/close the round-preserving 4-rd cylinder, catches a marked `Aether` bolt (`+BOLT CATCH`) and fires a **`0`-cost Free Riposte**!
- **`7.2s – 11.2s` — Mid-Air 1H Sword Throw, Telekinetic Recall & Free-Hand Aerial 3D Runes (`Ignis` / `Fulmen` / `Vespera`)**:
  - Player launches an Upright Vault + **`+CREST INVERSION`** (`<= 2.32 m` ceiling, `1.60x` aerial multiplier).
  - Mid-inversion, Right hand swings `hourhand_rapier` with `Trigger` held and releases `Grip` -> **Mid-Air 1H Sword Throw** impales `FlankerL` (`Crest Stalker`, `+APEX SLASH` `1.60x`).
  - With the Right hand now empty in `0.25x` bullet-time, player holds `Trigger` to trace **`Ignis`** (rising flame -> imbues Left pistol + fire bolt, `rune_complete`), **`Fulmen`** (zig-zag lightning -> guard shock), and **`Vespera`** (horizontal crescent -> chill + Focus refill).
  - Right hand squeezes `Grip` -> **`+TELEKINETIC RECALL`** (`recall_snap` haptic) snaps `hourhand_rapier` back into the hand and lands cleanly at exact **`0.0000 m`** STAGE anchor!
- **`11.2s – 15.6s` — Strict 2H 3-Mode Polearm (`sunken_abbot` & `mourning_oar`)**:
  - Player swaps `ChestLeft` optical holster (`B`) to `sunken_abbot` and braces both hands (`brace_snap`):
    - **Mode 2 Overhead Guard Sweep**: full revolution -> **`0.0 HP / GUARD SHATTER`** shatters `Lead`'s guard.
    - **Mode 1 Aerial Braced Cleave**: launches Wall-Run -> diagonal fluid cleave through `Lead` (`+POLEARM CLEAVE`).
  - Swaps to `mourning_oar`: **Mode 3 Front Pinwheel** (`PolearmSpin::shield` translucent disc) deflects `FlankerR`'s incoming `Cinder` bolt mid-air -> **`+PARRY SLINGSHOT`**!
- **`15.6s – 20.0s` — Foregrip-Braced Lever Rifle (`triune_obelisk`), `RifleLeverGesture`, Release Gate & Crest `+APEX LANCE` Finale**:
  - Player swaps `ChestRight` (`B`) to `triune_obelisk` (5-rd Lever Rifle), braces foregrip (`brace_snap`), fires shot #1 (`chambered` empty).
  - Keeping `Trigger` HELD, strokes down-and-back (`RifleLeverGesture`) -> **`+LEVER SNAP`** haptic + HUD **`RELEASE GATE LOCKED`**.
  - Releases `Trigger` (`RELEASE GATE CLEAR`), chains Wall-Run -> Wall-Kick -> **`+CREST INVERSION`** (`0.25x` bullet-time, `<= 2.32 m` ceiling), and fires a fresh `Trigger` pull -> **`+APEX LANCE / +CREST SHOT` (`1.60x`)** aerial kill refilling Focus energy and landing at exact **`0.0000 m`** STAGE anchor!

---

## 5. HUD, Bank-Horizon, Focus-Gauge & STAGE-Radar Overlay Spec

1. **Dynamic Banked Horizon & Vault Ceiling Indicator (Center-Screen Peripheral)**:
   - Subtle gothic brass horizon ticks tilted by `sim.bank_roll_deg` (`[-22..+22 deg]`), with live `ROLL ±XX°` and `ALT X.XXm / 2.32m` readout turning gold near apex.
2. **Apex `0.25x` Bullet-Time Vignette & Top-Center Focus Gauge**:
   - When `sim.bullet_time_active`, render a desaturated teal-amber radial vignette and top-center **`FOCUS 0.25x`** bar driven by `sim.focus_energy / 100.0f`, flashing gold on Focus refills (`+PARRY SLINGSHOT`, `+AERIAL KILL`, `+SLIDE EVADE`).
   - During `CrestInversion`, show pulsing **`CREST 1.60x`** badge above the callout banner.
3. **3D Diegetic Thrown-Sword Trail, Rune Ink Ribbon & Polearm Shield Disc**:
   - Render spinning `hourhand_rapier.md3` at `ts.pos` with `ts.spin_rad` and a faint brass-crimson recall tether when `ts.active`.
   - Render glowing 3D ink ribbon while `sim.runes[side].tracing` (ember-orange `Ignis`, electric-gold `Fulmen`, spectral-teal `Vespera`).
   - Render translucent spinning disc at `sim.polearm_spin.center` with `sim.polearm_spin.shieldRadius` when `sim.polearm_spin.shield == true`.
4. **Bottom-Left Real `STAGE` Playspace Radar (`clearWalkingRoom`)**:
   - Top-down `3.2 m x 3.2 m` STAGE square, `clear_room` safe box, `2.0 m` ossuary aisle wall rails (`±0.80 m` track markers), live HMD dot, crouch badge (`<= 1.15 m`), lunge arrow (`>= 22 cm`), and `ANCHOR DRIFT: 0.0000m` readout.
5. **Bottom-Right Quest 3 Touch Plus Telemetry & Weapon Strip**:
   - Left/Right Touch Plus gauges (`Trigger`, `Grip`, `A/X` ammo `P H C B A`, `B/Y` holster/latch, `StickClick` jump indicator, `Optical / IMU` badge, LRA haptic rings for `parry_clang`, `recall_snap`, `rune_complete`, `lever_snap`), active `kRoster24` weapon name, cylinder/magazine pips, active rune imbue icon, and `RELEASE GATE` lock/clear badge for Lever Rifles.

---

## 6. Build, Render & Verification Commands

```bash
# 1. Verify C++20 simulation unit tests (0 warnings)
c++ -std=c++20 -O2 -Wall -Wextra -Werror \
    -I native -I /home/blux/de-xr/Iron-Soldier-XR/include \
    prototypes/combat_iterations/13_sairento_hellsweeper_acrobatics/check_sim.cpp \
    -o /tmp/check_iter13 && /tmp/check_iter13

# 2. Build native video renderer (once render_demo_native.cpp is authored)
g++ -std=c++20 -O3 -Wall -Wextra \
    -I native -I /home/blux/de-xr/Iron-Soldier-XR/include \
    prototypes/combat_iterations/13_sairento_hellsweeper_acrobatics/render_demo_native.cpp \
    -o /tmp/render_iter13_demo

# 3. Render 20.0s (600 frames) 1280x720@30fps MP4 with Nocte Tacita audio
/tmp/render_iter13_demo | ffmpeg -y \
    -f rawvideo -pix_fmt rgb24 -s 1280x720 -r 30 -i pipe:0 \
    -i audio/rhythm/a92ed4c9-2d86-4679-a5c9-7db4556a3a1e.wav \
    -map 0:v:0 -map 1:a:0 \
    -c:v libx264 -pix_fmt yuv420p -crf 20 -movflags +faststart \
    -c:a aac -b:a 160k -shortest \
    prototypes/combat_iterations/13_sairento_hellsweeper_acrobatics/demo_preview.mp4

# 4. Generate 3x2 contact sheet & verify streams with ffprobe
python3 prototypes/combat_iterations/13_sairento_hellsweeper_acrobatics/render_demo.py --sheet-only
ffprobe -v error \
    -show_entries format=duration,size:stream=codec_type,codec_name,width,height,r_frame_rate,pix_fmt,sample_rate,channels \
    -of json prototypes/combat_iterations/13_sairento_hellsweeper_acrobatics/demo_preview.mp4
```
