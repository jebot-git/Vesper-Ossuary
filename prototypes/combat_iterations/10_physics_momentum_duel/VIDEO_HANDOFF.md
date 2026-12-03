# Video Rendering Handoff — Iteration 10: Sovereign Momentum (6DoF Physics Weight, Blade-Binding & Leverage Duel)

This document is a **complete, self-contained specification** for a separate video-rendering agent to build `render_demo_native.cpp` and `render_demo.py` inside `prototypes/combat_iterations/10_physics_momentum_duel/`, producing:
- `prototypes/combat_iterations/10_physics_momentum_duel/demo_preview.mp4` (`1280x720`, `30 fps`, `20.0 s` / `600` frames, `libx264` `yuv420p`, muxed stereo AAC audio)
- `prototypes/combat_iterations/10_physics_momentum_duel/demo_frames.jpg` (`3x2` contact sheet at `t = 2.0, 5.2, 8.4, 11.6, 14.8, 18.0 s`)

---

## 1. Reference Renderer Architecture

Mirror the proven software-rasterized MD3 + real-sim pipeline in:
- [01_blood_and_brass_v2/render_demo_native.cpp](../01_blood_and_brass_v2/render_demo_native.cpp) — C++20 native software rasterizer (`loadMD3`, Z-buffered triangle rasterizer, perspective camera driven by HMD pose, 3D weapon & enemy meshes, diegetic overlays, raw `1280x720` RGB24 stdout stream)
- [01_blood_and_brass_v2/render_demo.py](../01_blood_and_brass_v2/render_demo.py) — compiles native binary, pipes `600` raw RGB24 frames into `ffmpeg` with *Nocte Tacita* audio, builds `3x2` contact sheet `demo_frames.jpg`, and prints `ffprobe` JSON summary.

**Audio Track (*Nocte Tacita*)**:
- `audio/rhythm/a92ed4c9-2d86-4679-a5c9-7db4556a3a1e.wav`

---

## 2. Exact C++20 Simulation API (`sim.hpp`)

Include `prototypes/combat_iterations/10_physics_momentum_duel/sim.hpp` (pulls in `../quest3_controls.hpp` and `../roster_24.hpp`).
Namespace: `vesper::vr::combat_iter::iter10` (with `vesper::vr::combat_iter::quest3` and `vesper::vr::combat_iter`).

### Initialization
```cpp
PhysicsMomentumDuelSim sim;
vesper::vr::PhysicalRoom room{};
room.floor = {{-2.0f, 0.f, -2.0f}, {2.0f, 0.f, -2.0f}, {2.0f, 0.f, 2.0f}, {-2.0f, 0.f, 2.0f}};
vesper::dungeon::Playspace stage{3.2f, 3.2f};
sim.reset(room, stage, iron::Vec3{0.0f, 1.66f, 0.0f}, 0.12f);
```

### Core Per-Frame Drive (sub-stepped at `dt = 1.0f / 90.0f`, 3 sim sub-steps per `30 fps` video frame)
- `sim.equipWeapon(hands::Side side, int weapon_index)` — equips any `0..23` weapon from `kRoster24`
- `sim.startDuelistAttack(DuelistSlot slot, BladePlane plane, float duration_s, float damage, bool high_sweep = false)`
- `sim.spawnProjectile(DuelistSlot source, iron::Vec3 target_pos, float speed_mps, vesper::Ammo ammo, bool catchable)`
- `sim.loadPistolRound(hands::Side side)` / `sim.loadRifleRound(hands::Side side)`
- `sim.step(dt, raw_head_stage_pose, left_touch_input, right_touch_input)`
- `sim.stepWithStagePose(dt, next_stage_pose, raw_head_stage_pose, left_touch_input, right_touch_input)`

### State Readbacks for Rendering & Overlays
- **Camera / Head**: `sim.locomotion.headWorldPos()`, `sim.q3.rig.head.q`, `sim.head_yaw_rad`
- **Hands, Brace & Leverage**:
  - `sim.q3.left()`, `sim.q3.right()`, `sim.q3.twoHandedBraced()`, `sim.q3.rig.brace_distance_m`, `sim.q3.trackingStatus(side)`
  - `PhysicsMomentumDuelSim::polearmLeverageMomentum(sim.q3.rig.brace_distance_m)` (`0.85x..1.45x`)
  - `PhysicsMomentumDuelSim::polearmEffectiveReach(*spec, sim.q3.rig.brace_distance_m)`
- **6DoF Momentum Telemetry (`sim.last_momentum`)**:
  - `tip_speed_mps`, `forward_step_speed_mps`, `weapon_mass_kg`, `weapon_length_m`, `leverage_mult`, `effective_reach_m`, `effective_momentum`, `damage_mult`, `step_momentum_active`
- **Blade-on-Blade Bind & Wind-Around (`sim.bind`)**:
  - `in_bind`, `target_slot`, `bind_hand`, `bind_angle_deg` (`<= 35 deg`), `bind_duration_s`
  - `bind_riposte_ready`, `bind_riposte_window_s`, `last_wrist_twist_deg`, `last_lateral_step_m`, `disengaged_by_step`, `disengaged_by_twist`
  - `bladeAxisWorld(duelist.blade_plane)` — exact 3D unit vector for the opponent's active steel plane!
- **3 Duelists (`sim.duelists[0..2]`)**:
  - `Vanguard` `(0.00, 0.0, -1.85)`, `LeftFlank` `(-1.45, 0.0, -1.10)`, `RightFlank` `(1.45, 0.0, -1.10)`
  - `hp / max_hp`, `guard / max_guard`, `balance / max_balance`, `alive`, `staggered`, `blade_active`, `blade_plane`, `in_bind`, `high_sweep`
- **Projectiles, Pistols, Rifles & PolearmSpin**:
  - `sim.projectiles` (`pos`, `active`, `marked_catchable`, `deflected_by_spin`, `caught_by_pistol`)
  - `sim.polearm_spin.shield`, `sim.polearm_spin.center`, `sim.polearm_spin.shieldRadius`
  - `sim.pistols[0..1]` (`capacity`, `loadedCount()`, `cylinder_open`, `free_riposte_ready`)
  - `sim.rifles[0..1]` (`totalLoaded()`, `chambered`, `release_gate_locked`, `lever.progress()`)
- **Hitstop, Haptics & Events**:
  - `sim.hitstop_s` (`0.055 s` on Bind Riposte)
  - `sim.q3.haptics.pending()` / `drain()` (`bind_grind`, `parry_clang`, `step_impact`, `lever_snap`, `cylinder_click`, `brace_snap`, `holster_swap`)
  - `sim.events` — drive center-top combat callout banner.

---

## 3. Verified Real PSX MD3 Enemies & `kRoster24` MD3 Weapons

### 3.1 Enemy Models (Base: `prototypes/cc0_enemy_roster_psx`)
| Duelist Slot | Bearing / Pos | MD3 Path | Skin Path | Role |
|---|---|---|---|---|
| `DuelistSlot::Vanguard` (0) | `0 deg` / `(0.00, 0.0, -1.85)` | `models/ossuary_sovereign.md3` | `skins/ossuary_sovereig_50b179e34f51.tga` | Primary Blade-Bind & Momentum Duelist |
| `DuelistSlot::LeftFlank` (1) | `-52 deg` / `(-1.45, 0.0, -1.10)` | `models/theatre_butcher.md3` | `skins/theatre_butcher_a8e4372f2773.tga` | Heavy Cleaver Flanker & High-Sweep Attacker |
| `DuelistSlot::RightFlank` (2) | `+52 deg` / `(1.45, 0.0, -1.10)` | `models/scythe_warden.md3` | `skins/scythe_warden_9c7208163403.tga` | Polearm / Volley Flanker |

### 3.2 Featured `kRoster24` Weapons (Base: `prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic`)
Fallback skins: `skins/d219648097568bdc20d7.tga` (Sword), `skins/439ffc5338cfa9fcf8a1.tga` (Polearm/Pistol/Rifle).

| Roster Idx | Slot ID | Class | Model Path | Featured Beat |
|---|---|---|---|---|
| `1` | `last_processional` | Sword (`1.25 kg`) | `models/sword/last_processional.md3` | Heavy 6DoF Momentum Cut + `+STEP MOMENTUM` |
| `3` | `sainted_sabre` | Sword (`1.05 kg`) | `models/sword/sainted_sabre.md3` | Blade-on-Blade Bind (`<= 35 deg`) + Wrist Wind-Around `1.85x` Riposte |
| `0` | `hourhand_rapier` | Sword (`0.95 kg`) | `models/sword/hourhand_rapier.md3` | Physical `>= 16 cm` Sidestep Wind-Around + Axial Thrust Riposte |
| `10` | `sunken_abbot` | Polearm (`2.65 kg`) | `models/polearm/sunken_abbot.md3` | 2H Shaft Leverage (`brace_distance_m` Wide Torque vs Close Reach) Mode 1 Cut |
| `9` | `requiem_crook` | Polearm (`2.25 kg`) | `models/polearm/requiem_crook.md3` | Mode 2 Overhead `PolearmSpin` `0.0 HP` Guard/Balance Shatter Sweep |
| `8` | `mourning_oar` | Polearm (`2.20 kg`) | `models/polearm/mourning_oar.md3` | Mode 3 Front Pinwheel `PolearmSpin::shield` Projectile-Only Deflect |
| `12` | `baroness_glass` | Pistol (6-rd) | `models/pistol/baroness_glass.md3` | `A/X` 5-Ammo Cycle, `B/Y` Round-Preserving Latch & Bolt-Catch `0`-Cost Free Riposte |
| `21` | `dolmen_oracle` | Rifle (4-rd) | `models/rifle/dolmen_oracle.md3` | Foregrip-Braced Shot + `Trigger`-Held `RifleLeverGesture` + `RELEASE GATE` |

---

## 4. 20.0-Second Beat-by-Beat Choreography (`0.0s .. 20.0s`)

- **`0.0s – 3.0s` — 6DoF Physics Weight & `+STEP MOMENTUM` (`last_processional`)**:
  - Player holds `last_processional` (`1.25 kg`) at `(0, 1.66, 0.30)` inside `clearWalkingRoom`, performs a stationary cut (baseline momentum readout), then physically steps forward (`0.9 m/s`) into a committed heavy cut -> **`+STEP MOMENTUM`** flash, momentum meter spikes into crimson-gold, `"step_impact"` haptic ring pulses.
- **`3.0s – 6.8s` — Blade-on-Blade Bind (`<= 35 deg`) -> Wrist Wind-Around -> `1.85x` Bind Riposte (`sainted_sabre`)**:
  - `Vanguard` (`Ossuary Sovereign`) raises a `BladePlane::Vertical` guard/cut. Player meets the steel plane within `12 deg` (`<= 35 deg`) -> **`+BLADE BIND`** lock, continuous orange steel-grind sparks + `"bind_grind"` haptic indicator.
  - Player rotates wrist `45 deg` (`>= 32 deg`) around the opponent's forte -> **`+BIND WIND-AROUND`** -> deliberate slash lands unblockable **`+BIND RIPOSTE (1.85x)`** (`"parry_clang"`, **`55 ms` hitstop** freeze-frame + brass spark burst).
- **`6.8s – 9.8s` — Physical `>= 16 cm` Sidestep Wind-Around + Axial Thrust Riposte (`hourhand_rapier`) & Crouch Evade**:
  - `Vanguard` thrusts (`BladePlane::ThrustCenter`); player binds with `hourhand_rapier`, physically steps `20 cm` right inside `clearWalkingRoom` (`>= 16 cm` teal clearance on STAGE radar) -> disengages bind and lands an axial thrust Bind Riposte (`1.85x`, `55 ms` hitstop).
  - `LeftFlank` (`Theatre Butcher`) swings a high horizontal sweep; player physically crouches to `1.02 m` (`<= 1.15 m`) -> **`+DODGE EVADE`**.
- **`9.8s – 14.2s` — 2H Polearm Shaft Leverage & Strict 3-Mode Showcase (`sunken_abbot`, `requiem_crook`, `mourning_oar`)**:
  - Player equips `sunken_abbot` (`brace_snap` bilateral haptic), widens hand spacing (`brace_distance_m: 0.22 m -> 0.80 m`) while the **2H Leverage Bar** visibly shifts from `REACH` to `TORQUE 1.40x`, landing a heavy Mode 1 cut.
  - Swaps to `requiem_crook`: completes overhead horizontal `PolearmSpin` revolution -> **`+POLEARM MODE2 SHATTER (0.0 HP)`** shatters guard & balance with `0.0 HP` badge.
  - Swaps to `mourning_oar`: spins Mode 3 front pinwheel (`PolearmSpin::shield`) to deflect `RightFlank`'s incoming `Cinder` bolt (`+POLEARM MODE3 DEFLECT`, `0 HP / 0 GUARD` to enemies).
- **`14.2s – 17.2s` — Pistol `A/X` 5-Ammo Cycle, `B/Y` Round-Preserving Latch & `0`-Cost Free Riposte (`baroness_glass`)**:
  - Fires 1 round from 6-round cylinder (`6 -> 5`), presses `Y` to open cylinder (5 rounds visually preserved), cycles `X` through `Plain -> Heavy -> Cinder -> Bile -> Aether`, loads 1 `Aether` round (`5 -> 6`), closes with `Y`.
  - Catches `RightFlank`'s marked `Aether` bolt (`+BOLT CATCH`) and fires **`+FREE RIPOSTE (0 COST)`** (cylinder counter remains `6/6`).
- **`17.2s – 20.0s` — Foregrip-Braced Lever Rifle + `Trigger`-Held `RifleLeverGesture` + `RELEASE GATE` (`dolmen_oracle`)**:
  - Braces `dolmen_oracle` (`Grip` both hands), fires shot #1, holds `Trigger` while stroking down-and-back (`+LEVER SNAP` haptic + amber lever arc), displays amber **`RELEASE GATE LOCKED`** -> releases `Trigger` (`GATE OPEN`) -> pulls fresh `Trigger` for the finishing shot.

---

## 5. HUD, Momentum Meter, Bind Indicator & STAGE Radar Overlay Spec

1. **3D Diegetic Enemy Blade Plane & Bind Spark Arc**:
   - Projects `bladeAxisWorld(d.blade_plane)` as a steel-blue/amber line in front of any attacking duelist.
   - When `sim.bind.in_bind == true`: locks bright molten orange at the crossing point with live angle readout (`BIND 12° <= 35°`), continuous grind sparks, and wind-around directional arrows (`TWIST >= 32°` / `STEP >= 16 cm`).
   - When `sim.bind.bind_riposte_ready == true`: enemy weak-point pulses gold-crimson (`UNBLOCKABLE RIPOSTE 1.85x`) with countdown ring (`bind_riposte_window_s`).
2. **Top-Center Momentum & 2H Leverage Telemetry Bar**:
   - Live **6DoF Momentum Meter** (`kg·m/s`, `tip_speed_mps`, `damage_mult`), flashing **`+STEP MOMENTUM`** in gold-teal whenever `step_momentum_active == true`.
   - When holding a 2H Polearm: split **Leverage vs Reach** slider showing live `brace_distance_m`, `TORQUE x1.xx`, `REACH x.xx m`, and active Mode badge (`MODE 1 CUT` / `MODE 2 SHATTER 0 HP` / `MODE 3 PINWHEEL SHIELD`).
3. **Top-Left Duelist Status Strip**:
   - `VANGUARD (0°)`, `L-FLANK (-52°)`, `R-FLANK (+52°)` bars showing **HP** (crimson), **GUARD** (amber), and **BALANCE** (teal).
4. **Bottom-Left Real STAGE Playspace Radar (`clearWalkingRoom`)**:
   - Top-down `3.2 m x 3.2 m` STAGE rectangle, `clear_room` safe box, neutral anchor crosshair, live HMD dot + facing cone, forward step-in velocity vector (`+STEP MOMENTUM`), lateral `>= 16 cm` teal wind-around zone, and crouch badge (`<= 1.15 m`).
5. **Bottom-Right Quest 3 Touch Plus Telemetry & Weapon Strip**:
   - Left/Right Touch Plus icons (`Trigger`/`Grip` bars, `A/X` ammo badge `P H C B A`, `B/Y` latch/holster badge, `Optical / IMU` tracking indicator, LRA haptic pulse rings for `bind_grind` / `parry_clang` / `lever_snap` / `step_impact`) + active `kRoster24` weapon name, cylinder/magazine pips, and `RELEASE GATE` indicator for Lever Rifles.

---

## 6. Build, Render & Verification Commands

```bash
# 1. Verify C++20 simulation unit tests (0 warnings)
c++ -std=c++20 -O2 -Wall -Wextra -Werror \
    -I native -I /home/blux/de-xr/Iron-Soldier-XR/include \
    prototypes/combat_iterations/10_physics_momentum_duel/check_sim.cpp \
    -o /tmp/check_iter10 && /tmp/check_iter10

# 2. Build native video renderer (once render_demo_native.cpp is authored)
g++ -std=c++20 -O3 -Wall -Wextra \
    -I native -I /home/blux/de-xr/Iron-Soldier-XR/include \
    prototypes/combat_iterations/10_physics_momentum_duel/render_demo_native.cpp \
    -o /tmp/render_iter10_demo

# 3. Render 20.0s (600 frames) 1280x720@30fps MP4 with Nocte Tacita audio
/tmp/render_iter10_demo | ffmpeg -y \
    -f rawvideo -pix_fmt rgb24 -s 1280x720 -r 30 -i pipe:0 \
    -i audio/rhythm/a92ed4c9-2d86-4679-a5c9-7db4556a3a1e.wav \
    -map 0:v:0 -map 1:a:0 \
    -c:v libx264 -pix_fmt yuv420p -crf 20 -movflags +faststart \
    -c:a aac -b:a 160k -shortest \
    prototypes/combat_iterations/10_physics_momentum_duel/demo_preview.mp4

# 4. Generate 3x2 contact sheet & verify streams with ffprobe
python3 prototypes/combat_iterations/10_physics_momentum_duel/render_demo.py --sheet-only
ffprobe -v error \
    -show_entries format=duration,size:stream=codec_type,codec_name,width,height,r_frame_rate,pix_fmt,sample_rate,channels \
    -of json prototypes/combat_iterations/10_physics_momentum_duel/demo_preview.mp4
```
