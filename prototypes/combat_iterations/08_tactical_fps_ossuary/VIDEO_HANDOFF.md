# Video Rendering Handoff — Iteration 08: Ossuary Ballistics & Cover Peek

This document is a **complete, self-contained specification** for a separate video-rendering agent to build `render_demo_native.cpp` and `render_demo.py` inside `prototypes/combat_iterations/08_tactical_fps_ossuary/`, producing:
- `prototypes/combat_iterations/08_tactical_fps_ossuary/demo_preview.mp4` (`1280x720`, `30 fps`, `20.0 s` / `600` frames, `libx264` `yuv420p`, muxed stereo AAC audio)
- `prototypes/combat_iterations/08_tactical_fps_ossuary/demo_frames.jpg` (`3x2` contact sheet at `t = 2.0, 5.2, 8.4, 11.6, 14.8, 18.0 s`)

---

## 1. Reference Renderer Architecture

Mirror the proven software-rasterized MD3 + real-sim pipeline in:
- [01_blood_and_brass_v2/render_demo_native.cpp](../01_blood_and_brass_v2/render_demo_native.cpp) — C++20 native software rasterizer (`loadMD3`, Z-buffered triangle rasterizer, perspective camera driven by HMD pose, 3D weapon & enemy meshes, diegetic overlays, raw `1280x720` RGB24 stdout stream).
- [01_blood_and_brass_v2/render_demo.py](../01_blood_and_brass_v2/render_demo.py) — compiles native binary, pipes `600` raw RGB24 frames into `ffmpeg` with *Nocte Tacita* audio, builds `3x2` contact sheet `demo_frames.jpg`, and prints `ffprobe` JSON summary.

**Audio Track (*Nocte Tacita*)**:
- `audio/rhythm/a92ed4c9-2d86-4679-a5c9-7db4556a3a1e.wav`

---

## 2. Exact C++20 Simulation API (`sim.hpp`)

Include `prototypes/combat_iterations/08_tactical_fps_ossuary/sim.hpp` (which pulls in `../quest3_controls.hpp`, `../roster_24.hpp`, and native `ammunition.hpp`, `pistol_chambers.hpp`, `rifle_handling.hpp`, `polearm_spin.hpp`, `physical_room.hpp`).
Namespace: `vesper::vr::combat_iter::iter08` (with `vesper::vr::combat_iter::quest3` and `vesper::vr::combat_iter`).

### Initialization
```cpp
OssuaryBallisticsSim sim;
vesper::vr::PhysicalRoom room{};
room.floor = {{-2.0f, 0.f, -2.0f}, {2.0f, 0.f, -2.0f}, {2.0f, 0.f, 2.0f}, {-2.0f, 0.f, 2.0f}};
vesper::dungeon::Playspace stage{3.2f, 3.2f};
sim.reset(room, stage, iron::Vec3{0.0f, 1.66f, 0.0f}, 0.12f);
```

### Core Per-Frame Drive (sub-stepped at `dt = 1.0f / 90.0f`, 3 sim sub-steps per `30 fps` video frame)
- `sim.equipWeapon(vesper::hands::Side side, int weapon_index)` — equips any `0..23` weapon from `kRoster24`
- `sim.setAmmo(vesper::hands::Side side, vesper::Ammo ammo)` / `sim.cycleAmmo(vesper::hands::Side side)`
- `sim.togglePistolCylinder(vesper::hands::Side side)` — or trigger via `btn_secondary` (`B/Y`) or lateral flick (`>= 1.15 m/s`)
- `sim.insertPistolRoundFromPouch(vesper::hands::Side pistol_side, vesper::hands::Side loader_side)` — or move off-hand from `sim.hipAmmoPouchWorldPos(other)` to pistol
- `sim.loadRifleSidePort(vesper::hands::Side rifle_side, vesper::hands::Side loader_side)` — loads single round at side port
- `sim.spawnSuppressionBolt(int enemy_id, iron::Vec3 target_pos, float speed_mps, vesper::Ammo ammo, bool marked_catchable, float damage)`
- `sim.step(dt, raw_head_stage_pose, left_touch_input, right_touch_input)`
- `sim.stepWithStagePose(dt, next_stage_pose, raw_head_stage_pose, left_touch_input, right_touch_input)`

### State Readbacks for Rendering & Overlays
- **Camera / Head & Cover**:
  - `sim.locomotion.headWorldPos()`, `sim.q3.rig.head.q`, `sim.head_yaw_rad`
  - `sim.cover.in_cover`, `sim.cover.jamb_covered`, `sim.cover.crouch_covered`, `sim.cover.peeking_out`, `sim.cover.peek_side`, `sim.cover.peek_crit_ready`, `sim.cover.peek_crit_timer_s`
  - `sim.locomotion.lateral_displacement_m`, `sim.locomotion.head_height_m`, `sim.locomotion.crouched`
- **6DoF Iron-Sight Alignment & Ballistics**:
  - `sim.sight[0]` (Left) / `sim.sight[1]` (Right): `sight_error_deg`, `aim_angle_deg`, `eye_line_deg`, `recoil_bloom_deg`, `weakpoint_locked`, `target_enemy`
  - `sim.recoil_bloom_deg[side]`, `sim.selected_ammo[side]`
- **Firearm Mechanical State**:
  - Pistol: `sim.pistols[side]` (`capacity`, `loadedCount()`, `cylinder_open`, `chambers[0..capacity-1]`, `cylinder_index`, `riposte_primed`, `riposte_timer_s`)
  - Lever Rifle: `sim.rifles[side]` (`capacity`, `chamber`, `magazine`, `totalRounds()`, `awaiting_trigger_release`, `quick_cycle_primed`, `lever_gesture.progress()`)
- **Enemies (`sim.enemies[0..2]`)**:
  - `e.pos`, `e.weakpointPos()`, `e.hp / e.max_hp`, `e.guard / e.max_guard`, `e.shield / e.max_shield`, `e.armor`, `e.staggered`, `e.cinder_burn_s`, `e.bile_weaken_s`, `e.hit_flash_s`
- **Projectiles (`sim.projectiles`)**:
  - `p.pos`, `p.prev_pos`, `p.from_player`, `p.marked_catchable`, `p.is_riposte`, `p.is_choir_lance`, `p.is_weakpoint_crit`, `p.is_peek_crit`, `p.ammo`, `p.active`
- **Polearm 3-Mode**: `sim.polearm_spin.shield`, `sim.polearm_spin.center`, `sim.polearm_spin.shieldRadius`, `sim.q3.twoHandedBraced()`
- **Haptics & Event Feed**: `sim.q3.haptics.pending()` / `drain()` (`cylinder_click`, `lever_snap`, `brace_snap`, `recoil_kick`, `peek_crit`, `bolt_catch`, `parry_clang`, `guard_shatter`, `spin_deflect`) and `sim.events`.

---

## 3. Verified Existing PSX MD3 Enemies & `kRoster24` MD3 Weapons

### 3.1 Enemy Models (Base: `prototypes/cc0_enemy_roster_psx`)
| Slot | Role | World Pos | MD3 Path | Skin Path |
|---|---|---|---|---|
| `0` | `Suppressor` | `(0.00, 0.0, -4.20)` | `models/reliquary_seraph.md3` | `skins/reliquary_seraph_a49b24deb78e.tga` |
| `1` | `ArmoredMarksman` | `(1.45, 0.0, -4.80)` | `models/kiru_sentinel.md3` | `skins/kiru_sentinel_ba20d6d319e4.tga` |
| `2` | `Rusher` | `(-1.10, 0.0, -2.60)` | `models/crest_stalker.md3` | `skins/crest_stalker_b916bee052e3.tga` |

### 3.2 Featured `kRoster24` Weapons (Base: `prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic`)
Fallback skins: `skins/d219648097568bdc20d7.tga` (Sword), `skins/439ffc5338cfa9fcf8a1.tga` (Polearm/Pistol/Rifle).

| Roster Idx | Slot ID | Class | Model Path | Featured Beat |
|---|---|---|---|---|
| `12` | `baroness_glass` | Pistol (6-rd) | `models/pistol/baroness_glass.md3` | Cover-Peek Iron-Sight Crits + Interception-Reload -> Ivory Riposte |
| `15` | `pilgrims_compass` | Pistol (5-rd) | `models/pistol/pilgrims_compass.md3` | `B/Y` Cylinder Latch + Physical Hip-Pouch Round Insertion + `A/X` `Aether` Strip |
| `21` | `dolmen_oracle` | Rifle (4-rd) | `models/rifle/dolmen_oracle.md3` | 2H Foregrip Brace (`0.35x` Recoil) + Piercing Choir Lance (2-enemy penetration) |
| `19` | `chimes_of_ice` | Rifle (5-rd) | `models/rifle/chimes_of_ice.md3` | Side-Port Load + `Trigger`-held `RifleLeverGesture` + Release Gate + `+QUICK CYCLE` |
| `3` | `sainted_sabre` | Sword | `models/sword/sainted_sabre.md3` | CQB Rusher Slash & Marked Bolt Deflection |
| `10` | `sunken_abbot` | Polearm | `models/polearm/sunken_abbot.md3` | 2H Mode 2 `0.0 HP` Guard-Shatter Knockback Sweep + Mode 1 Fluid Cut Finisher |
| `8` | `mourning_oar` | Polearm | `models/polearm/mourning_oar.md3` | 2H Mode 3 Front Pinwheel `PolearmSpin::shield` vs Suppression Volley |

---

## 4. 20-Second Beat-by-Beat Choreography (`0.0s .. 20.0s`)

- **`0.0s – 2.8s` — Stone Jamb Cover & Suppression Volley Block (`in_cover = true`)**:
  - Player stands at neutral STAGE `(0.0, 1.66, 0.0)` behind the 2 m stone jamb with `baroness_glass` (Right) and `sainted_sabre` (Left).
  - `Reliquary Seraph` fires a 3-bolt suppression volley; stone jamb sparks as `cover_block` negates all damage (`0 HP` taken, HUD badge `COVER: JAMB`).
- **`2.8s – 5.6s` — Physical Lateral Peek (`>= 16 cm`) -> `+PEEK CRIT` + Iron-Sight Headshot (`<= 4.5 deg`)**:
  - Player physically leans right to `x = +0.24 m` (`>= 16 cm`), clearing the stone jamb (`+PEEK CRIT` banner armed).
  - Player aligns `baroness_glass` along the HMD eye line (`sight_error_deg = 1.2 deg <= 4.5 deg`), snapping the diegetic iron-sight reticle to bright gold (`WEAKPOINT LOCK`), and fires `Aether` (`A/X` cycled) to shatter `Reliquary Seraph`'s ward shield (`2.5x` strip + `2.0x` headshot + `1.35x` peek crit).
- **`5.6s – 8.4s` — Pistol Interception-Reload -> Free Aimed Ivory Riposte**:
  - `Reliquary Seraph` returns a marked catchable bolt; player intercepts it on `baroness_glass`'s front disk (`+INTERCEPTION RELOAD`, `+1` chambered, `bolt_catch` + `cylinder_click` haptics).
  - Player immediately fires the primed **Ivory Riposte** (`0` cylinder rounds spent, ivory-gold tracer) into `Reliquary Seraph`'s weak point, staggering it.
- **`8.4s – 11.2s` — Physical Crouch Cover (`<= 1.15 m`) + Tactile Cylinder Reload (`B/Y` + Hip Pouch)**:
  - `Kiru Sentinel` fires a high-velocity lane volley; player physically crouches to `y = 1.04 m` (`<= 1.15 m`) behind the low stone parapet (`COVER: CROUCH`, `0 HP` taken).
  - While crouched in cover, player swaps to `pilgrims_compass`, taps `B/Y` to swing open the 5-rd cylinder (preserving remaining rounds), cycles `A/X` to `Heavy` (`H`), and physically reaches off-hand to the hip ammo pouch to insert 2 `Heavy` rounds (`cylinder_click` haptic per round), then flicks cylinder shut.
- **`11.2s – 14.2s` — CQB Rusher Peel: Sword Deflect + 2H Polearm 3-Mode Showcase**:
  - `Crest Stalker` rushes into `z = -1.65 m`. Player slashes with `sainted_sabre` and deflects a marked bolt.
  - Player draws `sunken_abbot` (2H braced, `brace_snap`) and spins an overhead **Mode 2** `PolearmSpin` revolution -> **strictly `0.0 HP`**, shattering `Crest Stalker`'s guard and knocking it back `+1.6 m` to reopen the firing lane (`0 HP / KNOCKBACK SHATTER`).
  - Quick swap to `mourning_oar` **Mode 3** front pinwheel `PolearmSpin::shield` blocks an incoming suppression volley (`SPIN SHIELD: BOLTS ONLY`).
- **`14.2s – 17.2s` — 2H Foregrip-Braced Lever Rifle (`0.35x` Recoil) & Piercing Choir Lance**:
  - Player draws `dolmen_oracle`, grips foregrip (`two_handed_braced = true`, `brace_snap`), leans out right (`+PEEK CRIT`), and fires a `Heavy` Choir Lance through lined-up `Kiru Sentinel` and `Reliquary Seraph` (`CHOIR LANCE PIERCE x2`, recoil bloom capped at `0.35x`).
- **`17.2s – 20.0s` — Side-Port Load + `RifleLeverGesture` + Release Gate + `+QUICK CYCLE` Finisher**:
  - Player switches to `chimes_of_ice`, loads a `Cinder` (`C`) cartridge at the side port, holds `Trigger` while stroking the physical down-and-back `RifleLeverGesture` (`+LEVER SNAP` + `+QUICK CYCLE` amber arc), releases `Trigger` (release-gate LED flips red -> green), and fires the `2.0x` weak-point `+QUICK CYCLE` finisher to ignite and eliminate `Kiru Sentinel`.

---

## 5. HUD, Iron-Sight Reticle, Ammo Glyphs & Cover-Peek STAGE Radar Spec

1. **Diegetic 6DoF Iron-Sight Reticle (World-Projected along Muzzle Ray)**:
   - Drawn around the projected iron-sight axis: outer recoil-bloom ring (`recoil_bloom_deg` radius, shrinks dramatically when 2H braced at `0.35x`) + inner chevron crosshair.
   - Color states: chalk-bone (`sight_error_deg > 4.5 deg`) -> crisp gold + `2.0x WP LOCK` readout (`sight_error_deg <= 4.5 deg`) -> ivory-white flash when `riposte_primed == true`.
2. **Weapon-Side Coloured Ammo Glyphs (`P H C B A`)**:
   - Mirroring `drawRifleLoads` (`native/rifle_handling.hpp`): `Plain` (`P`, bone-gold), `Heavy` (`H`, steel-blue), `Cinder` (`C`, ember-orange), `Bile` (`B`, acid-green), `Aether` (`A`, violet).
   - For Pistols, renders a radial `4/5/6/8/10/12`-chamber cylinder ring showing exact loaded/empty slots and open/closed latch state; for Rifles, renders chamber + side-port magazine order + Trigger Release Gate LED (`HOLD -> RELEASE -> READY`).
3. **Bottom-Left Real STAGE Cover-Peek Radar (`clearWalkingRoom`)**:
   - Top-down `3.2 m x 3.2 m` STAGE footprint with the 2 m stone jamb bar at `z = -1.05 m`, neutral anchor crosshair, `>= 16 cm` lateral peek threshold lines, live HMD dot (teal when `in_cover`, bright gold when `peeking_out` with `+PEEK CRIT` countdown arc), and vertical crouch height bar (`1.66 m` -> `1.04 m` `<= 1.15 m`).
4. **Bottom-Right Quest 3 Touch Plus Telemetry**:
   - Left/Right controller cards with live `Trigger` / `Grip` analog bars, `A/X` ammo selector, `B/Y` cylinder latch indicator, `Optical / IMU` tracking pill, haptic pulse rings (`cylinder_click`, `lever_snap`, `brace_snap`, `bolt_catch`, `peek_crit`, `guard_shatter`), and active `kRoster24` weapon name.
5. **Center-Top Combat Callout Banner**:
   - Displays `COVER: JAMB / CROUCH (0 DMG)`, `+PEEK CRIT`, `2.0x WEAKPOINT CRIT`, `+INTERCEPTION RELOAD -> IVORY RIPOSTE`, `0 HP GUARD SHATTER`, `CHOIR LANCE PIERCE`, and `+QUICK CYCLE`.

---

## 6. Build, Render & Verification Commands

```bash
# 1. Verify C++20 simulation unit tests (0 warnings)
c++ -std=c++20 -O2 -Wall -Wextra -Werror \
    -I native -I /home/blux/de-xr/Iron-Soldier-XR/include \
    prototypes/combat_iterations/08_tactical_fps_ossuary/check_sim.cpp \
    -o /tmp/check_iter08 && /tmp/check_iter08

# 2. Build native video renderer (once render_demo_native.cpp is authored)
g++ -std=c++20 -O3 -Wall -Wextra \
    -I native -I /home/blux/de-xr/Iron-Soldier-XR/include \
    prototypes/combat_iterations/08_tactical_fps_ossuary/render_demo_native.cpp \
    -o /tmp/render_iter08_demo

# 3. Render 20.0s (600 frames) 1280x720@30fps MP4 with Nocte Tacita audio
/tmp/render_iter08_demo | ffmpeg -y \
    -f rawvideo -pix_fmt rgb24 -s 1280x720 -r 30 -i pipe:0 \
    -i audio/rhythm/a92ed4c9-2d86-4679-a5c9-7db4556a3a1e.wav \
    -map 0:v:0 -map 1:a:0 \
    -c:v libx264 -pix_fmt yuv420p -crf 20 -movflags +faststart \
    -c:a aac -b:a 160k -shortest \
    prototypes/combat_iterations/08_tactical_fps_ossuary/demo_preview.mp4

# 4. Generate 3x2 contact sheet & verify streams with ffprobe
python3 prototypes/combat_iterations/08_tactical_fps_ossuary/render_demo.py --sheet-only
ffprobe -v error \
    -show_entries format=duration,size:stream=codec_type,codec_name,width,height,r_frame_rate,pix_fmt,sample_rate,channels \
    -of json prototypes/combat_iterations/08_tactical_fps_ossuary/demo_preview.mp4
```
