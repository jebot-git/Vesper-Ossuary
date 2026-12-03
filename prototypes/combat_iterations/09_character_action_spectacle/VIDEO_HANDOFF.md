# Video Rendering Handoff — Iteration 09: Ossuary Stylish Action

This document is a **complete, self-contained specification** for a separate video-rendering agent to build `render_demo_native.cpp` and `render_demo.py` inside `prototypes/combat_iterations/09_character_action_spectacle/`, producing:
- `prototypes/combat_iterations/09_character_action_spectacle/demo_preview.mp4` (`1280x720`, `30 fps`, `20.0 s` / `600` frames, `libx264` `yuv420p`, muxed stereo AAC audio)
- `prototypes/combat_iterations/09_character_action_spectacle/demo_frames.jpg` (`3x2` contact sheet at `t = 2.0, 5.2, 8.4, 11.6, 14.8, 18.0 s`)

---

## 1. Reference Renderer Architecture

Mirror the proven software-rasterized MD3 + real-sim pipeline in:
- [01_blood_and_brass_v2/render_demo_native.cpp](../01_blood_and_brass_v2/render_demo_native.cpp) — C++20 native software rasterizer (`loadMD3`, Z-buffered triangle rasterizer, perspective camera driven by HMD pose, 3D weapon & enemy meshes, diegetic overlays, raw `1280x720` RGB24 stdout stream)
- [01_blood_and_brass_v2/render_demo.py](../01_blood_and_brass_v2/render_demo.py) — compiles native binary, pipes `600` raw RGB24 frames into `ffmpeg` with *Nocte Tacita* audio, builds `3x2` contact sheet `demo_frames.jpg`, and prints `ffprobe` JSON summary.

**Audio Track (*Nocte Tacita*)**:
- `audio/rhythm/a92ed4c9-2d86-4679-a5c9-7db4556a3a1e.wav`

---

## 2. Exact C++20 Simulation API (`sim.hpp`)

Include `prototypes/combat_iterations/09_character_action_spectacle/sim.hpp` (which pulls in `../quest3_controls.hpp` and `../roster_24.hpp`).
Namespace: `vesper::vr::combat_iter::iter09` (with `vesper::vr::combat_iter::quest3` and `vesper::vr::combat_iter`).

### Initialization
```cpp
StylishActionSim sim;
vesper::vr::PhysicalRoom room{};
room.floor = {{-2.0f, 0.f, -2.0f}, {2.0f, 0.f, -2.0f}, {2.0f, 0.f, 2.0f}, {-2.0f, 0.f, 2.0f}};
vesper::dungeon::Playspace stage{3.2f, 3.2f};
sim.reset(room, stage, iron::Vec3{0.0f, 1.66f, 0.0f}, 0.12f);
```

### Core Per-Frame Drive (sub-stepped at `dt = 1.0f / 90.0f`, 3 sim sub-steps per `30 fps` video frame)
- `sim.equipWeapon(hands::Side side, int weapon_index, bool award_switch_cancel = false)` — equips any `0..23` weapon from `kRoster24`
- `sim.startEnemyMeleeAttack(EnemySlot slot, float telegraph_s, float damage, iron::Vec3 guard_axis_world, bool dodgeable_sweep)`
- `sim.spawnEnemyBolt(EnemySlot slot, iron::Vec3 target_world, float speed_mps, vesper::Ammo ammo, bool marked_catchable, float damage)`
- `sim.step(dt, raw_head_stage_pose, left_touch_input, right_touch_input)`
- `sim.stepWithStagePose(dt, next_stage_pose, raw_head_stage_pose, left_touch_input, right_touch_input)`
- `sim.openPistolCylinder(side)` / `sim.loadPistolRound(side)` / `sim.closePistolCylinder(side)` / `sim.cycleAmmo(side)`
- `sim.loadRifleRound(side)` / `sim.tryHolsterSwitchCancel(side)`

### State Readbacks for Rendering & Overlays
- **Camera / Head**: `sim.locomotion.headWorldPos()`, `sim.q3.rig.head.q`, `sim.q3.rig.headYaw()`
- **Hands & Weapons**: `sim.q3.left()`, `sim.q3.right()`, `sim.q3.twoHandedBraced()`, `sim.q3.trackingStatus(side)`
- **3 Stage Enemies**: `sim.enemies[0]` (`Center`), `sim.enemies[1]` (`Left`), `sim.enemies[2]` (`Right`):
  - `e.pos`, `e.altitude_m`, `e.airborne`, `e.juggle_hits`, `e.bodyWorldPos()` (elevates MD3 mesh by `+e.altitude_m` during air-juggle!)
  - `e.hp / e.max_hp`, `e.guard / e.max_guard`, `e.guard_broken`, `e.staggered`
  - `e.active_attack`, `e.attack_remaining_s`, `e.guard_axis_world`
- **Stylish Rank & Character-Action Gauges**:
  - `sim.style_rank` (`StyleRank::None..SSS`), `styleRankName(sim.style_rank)`, `styleRankTitle(sim.style_rank)`, `sim.style_points` (`0..750`), `sim.combo_hits`, `sim.combo_timer_s`
  - `sim.witchTimeActive()`, `sim.worldTimeScale()` (`0.22f` vs `1.0f`), `sim.witch_time_remaining_s`, `sim.witch_time_tint` (`[0..1]`)
  - `sim.royal_charge` (`0..4` pips), `sim.exceed_charges` (`0..3`), `sim.exceed_apex_timer_s`
  - `sim.ascension_gauge` (`0..100`), `sim.ascension_active`, `sim.player_hp / sim.player_max_hp`
- **Projectiles & Spin**: `sim.projectiles`, `sim.polearm_spin.shield`, `sim.polearm_spin.center`, `sim.polearm_spin.shieldRadius`
- **Haptics & Event Callouts**: `sim.q3.haptics.pending()` / `drain()`, `sim.events` (`+WITCH TIME`, `+LAUNCHER`, `+AIR JUGGLE`, `+ROYAL GUARD`, `+ROYAL RELEASE`, `+EXCEED`, `+EXCEED CUT`, `+SWITCH CANCEL`, `+OSSUARY ASCENSION`, `+GUARD SWEEP (0 HP)`, `+SPIN DEFLECT`, `+BOLT CATCH`, `+FREE RIPOSTE`, `+LEVER SNAP`).

---

## 3. Verified Existing PSX MD3 Enemies & `kRoster24` MD3 Weapons

### 3.1 Enemy Models (Base: `prototypes/cc0_enemy_roster_psx`)
All files verified present on disk:
| Enemy Slot | Pos / Bearing | MD3 Path | Skin Path | Role |
|---|---|---|---|---|
| `EnemySlot::Center` (0) | `(0.00, 0.0, -2.05)` / `0 deg` | `models/ossuary_sovereign.md3` | `skins/ossuary_sovereig_50b179e34f51.tga` | Primary Royal Guard & Air-Juggle Showcase Target |
| `EnemySlot::Left` (1) | `(-1.75, 0.0, -1.25)` / `-54 deg` | `models/reliquary_seraph.md3` | `skins/reliquary_seraph_a49b24deb78e.tga` | Bolt Caster (Witch Time Crouch, Spin Deflect & Bolt Catch) |
| `EnemySlot::Right` (2) | `(1.75, 0.0, -1.25)` / `+54 deg` | `models/flytrap_mantis.md3` | `skins/flytrap_mantis_a2b2b2f94296.tga` | Agile Melee Striker (Witch Time Sidestep & Royal Guard) |

### 3.2 Featured `kRoster24` Weapons (Base: `prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic`)
Verified fallback skins: `skins/d219648097568bdc20d7.tga` (Sword), `skins/439ffc5338cfa9fcf8a1.tga` (Polearm/Pistol/Rifle).

| Roster Idx | Slot ID | Class | Model Path | Featured Beat |
|---|---|---|---|---|
| `3` | `sainted_sabre` | Sword | `models/sword/sainted_sabre.md3` | Exceed Edge (`1.45x` flame cut) + Upward Launcher |
| `0` | `hourhand_rapier` | Sword | `models/sword/hourhand_rapier.md3` | Royal Guard parry + Axial Thrust **Royal Release** |
| `12` | `baroness_glass` | Pistol (6-rd) | `models/pistol/baroness_glass.md3` | Rapid Off-Hand Air-Juggle Shots (`Aether` ammo) |
| `17` | `vesper_bellows` | Pistol (12-rd) | `models/pistol/vesper_bellows.md3` | Bolt-Catch Free Riposte (`0` rounds spent) + `B/Y` Switch Cancel |
| `10` | `sunken_abbot` | Polearm | `models/polearm/sunken_abbot.md3` | 2H Braced `0.0 HP` Overhead Guard-Shatter Sweep + Polearm Launcher |
| `8` | `mourning_oar` | Polearm | `models/polearm/mourning_oar.md3` | 2H Front Pinwheel `PolearmSpin::shield` Projectile-Only Deflect (+Royal Guard) |
| `20` | `comet_brood` | Rifle (4-rd) | `models/rifle/comet_brood.md3` | Foregrip-Braced `Trigger`-held `RifleLeverGesture` + Royal Release Finisher |

---

## 4. 20-Second Beat-by-Beat Choreography (`0.0s .. 20.0s`)

- **`0.0s – 2.8s` — Opening Exchange & Exceed Edge (`D -> C`)**:
  - Player faces `Ossuary Sovereign` (`Center`) with `sainted_sabre` (Right) and `baroness_glass` (Left).
  - Player lands a deliberate diagonal sword cut, pulls `Trigger` at cut apex (`+EXCEED` flame glow on blade, `"exceed_rev"` haptic), and follows with a `1.45x` `+EXCEED CUT` shattering guard (`+GUARD BREAK`).
- **`2.8s – 5.8s` — Bayonetta Witch Time Sidestep (`C -> B`)**:
  - `Flytrap Mantis` (`Right`) winds up a lethal strike. Inside the **final `140 ms`**, player physically sidesteps `22 cm` left inside `clearWalkingRoom`.
  - **Ossuary Witch Time** erupts: violet-gold screen tint (`witch_time_tint -> 1.0`), `0.22x` world slow-mo for `2.6 s`, dual Touch Plus pulse, `0` HP damage taken, `+WITCH TIME` banner!
- **`5.8s – 9.2s` — Upward Launcher, Off-Hand Pistol Air-Juggle & `+SWITCH CANCEL` (`B -> A -> S`)**:
  - Still in Witch Time slow-mo, player executes an upward 6DoF Sword cut (`cut_dir.y >= 0.45`) launching `Ossuary Sovereign` airborne (`altitude_m > 1.2 m`, `+LAUNCHER`).
  - Off-hand `baroness_glass` (`Aether` ammo) fires 3 rapid **Pistol Juggle Shots** keeping the Sovereign suspended (`+AIR JUGGLE x3`).
  - Mid-combo, player reaches to `ChestLeft` (`Q3HolsterSlot`) / taps `B` to swap to `sunken_abbot` -> **`+SWITCH CANCEL`** resets repeat decay and climbs to **`S` (`SAVAGE`)**!
- **`9.2s – 12.6s` — 2H Polearm Strict 3-Mode & Witch Time Crouch (`S -> SS`)**:
  - 2H braced `sunken_abbot` executes an overhead horizontal `PolearmSpin` revolution -> **`+GUARD SWEEP (0 HP)`** shatters guard on all 3 enemies with strictly `0.0` HP damage.
  - Swap to `mourning_oar`: front pinwheel `PolearmSpin::shield` deflects an incoming bolt from `Reliquary Seraph` within `100 ms` -> **`+SPIN DEFLECT`** + **`+ROYAL GUARD`** pip #1!
  - Second bolt arrives; player physically crouches to `1.02 m` (`<= 1.15 m`) in the final `140 ms` -> second **Witch Time** trigger (`0` damage)!
- **`12.6s – 15.8s` — Royal Guard (4 Pips) & Axial Thrust Royal Release (`SS -> SSS`)**:
  - Quick-draw `hourhand_rapier` (`+SWITCH CANCEL`) + `vesper_bellows` (12-rd pistol catches a marked bolt -> `+BOLT CATCH` + `+FREE RIPOSTE`).
  - Player perfectly guards 3 rapid strikes within `100 ms` (`+ROYAL GUARD` x3 -> `4/4` glowing crimson-gold pips, `"parry_clang"` sparks).
  - Player lunges with a `15 cm` axial thrust -> **`+ROYAL RELEASE`** spends all `4` pips for a massive `4.4x` crimson shockwave, hitting **`SSS` (`SERAPHIC`)**!
- **`15.8s – 20.0s` — Ossuary Ascension (`A+B`) & Braced Lever Rifle Finisher (`SSS`)**:
  - `ascension_gauge` hits `100%`; player presses **`A+B`** -> **`+OSSUARY ASCENSION`** (golden-oxblood aura, `1.35x` damage, `1.50x` guard crush, visible HP regeneration).
  - Player swaps to `comet_brood` (`+SWITCH CANCEL`), braces both hands (`Grip`), fires a devastating shot, holds `Trigger` while stroking the manual `RifleLeverGesture` (`+LEVER SNAP` amber arc), releases `Trigger` (release-gate LED turns green), and fires the final Ascension-boosted volley into the staggered Sovereign!

---

## 5. HUD, SSS Style Badge, Witch Time Tint, Royal Charge, Ascension & STAGE Radar Spec

1. **Top-Right DMC Stylish Rank Badge (`D -> SSS`)**:
   - Large gothic crest displaying `styleRankName(sim.style_rank)` (`D`, `C`, `B`, `A`, `S`, `SS`, `SSS`) and `styleRankTitle` (`DISMAL` .. `SERAPHIC`) with circular decay ring (`combo_timer_s / 4.0s`), hit counter (`combo_hits`), and color ramp: bone (`D/C`) -> brass (`B/A`) -> oxblood (`S/SS`) -> radiant violet-gold (`SSS`).
   - Below badge: live callout ticker from `sim.events` (`+WITCH TIME`, `+LAUNCHER`, `+AIR JUGGLE`, `+SWITCH CANCEL`, `+ROYAL GUARD`, `+ROYAL RELEASE`, `+EXCEED CUT`, `+OSSUARY ASCENSION`).
2. **Full-Screen Violet-Gold Witch Time Tint & Clock (`sim.witch_time_tint`)**:
   - When `witch_time_tint > 0.01f`, blend a violet-gold vignette (`RGB(110, 48, 165)` edge tint + gold clock ticks) scaled by `witch_time_tint`, plus a top-center `WITCH TIME 0.22x` countdown bar (`witch_time_remaining_s / 2.6s`).
3. **Top-Left Royal Charge, Exceed & Ossuary Ascension Cluster**:
   - **Royal Charge**: `4` diamond pips (`sim.royal_charge / 4`) glowing bright gold when banked; pulses crimson when ready for **Royal Release**.
   - **Exceed Gauge**: `3` flame notches (`sim.exceed_charges / 3`) + brief apex-rev flash ring while `exceed_apex_timer_s > 0`.
   - **Ossuary Ascension Bar**: Horizontal gauge (`ascension_gauge / 100`) with `50%` activation tick (`A+B / X+Y READY`), glowing gold-crimson with `+8 HP/s` pulse while `ascension_active`.
4. **Bottom-Left Real STAGE Playspace Radar (`clearWalkingRoom`)**:
   - Top-down `3.2 m x 3.2 m` STAGE rectangle showing `clear_room` bounds, neutral dodge anchor, live player HMD dot + yaw cone, `16 cm` sidestep ring (turns violet-gold on Witch Time trigger), and vertical crouch height bar (`1.66 m -> 1.02 m <= 1.15 m`).
5. **Bottom-Right Quest 3 Touch Plus Telemetry & 24-Weapon Strip**:
   - Left/Right Touch Plus icons (`Trigger`/`Grip` bars, `A/X` ammo badge `P H C B A`, `B/Y` quick-draw, `Optical/IMU` badge, haptic pulse rings), equipped `kRoster24` weapon names, pistol cylinder pips (`4/5/6/8/10/12`), and rifle release-gate LED.

---

## 6. Build, Render & Verification Commands

```bash
# 1. Verify C++20 simulation unit tests (0 warnings)
c++ -std=c++20 -O2 -Wall -Wextra -Werror \
    -I native -I /home/blux/de-xr/Iron-Soldier-XR/include \
    prototypes/combat_iterations/09_character_action_spectacle/check_sim.cpp \
    -o /tmp/check_iter09 && /tmp/check_iter09

# 2. Build native video renderer (once render_demo_native.cpp is authored)
g++ -std=c++20 -O3 -Wall -Wextra \
    -I native -I /home/blux/de-xr/Iron-Soldier-XR/include \
    prototypes/combat_iterations/09_character_action_spectacle/render_demo_native.cpp \
    -o /tmp/render_iter09_demo

# 3. Render 20.0s (600 frames) 1280x720@30fps MP4 with Nocte Tacita audio
/tmp/render_iter09_demo | ffmpeg -y \
    -f rawvideo -pix_fmt rgb24 -s 1280x720 -r 30 -i pipe:0 \
    -i audio/rhythm/a92ed4c9-2d86-4679-a5c9-7db4556a3a1e.wav \
    -map 0:v:0 -map 1:a:0 \
    -c:v libx264 -pix_fmt yuv420p -crf 20 -movflags +faststart \
    -c:a aac -b:a 160k -shortest \
    prototypes/combat_iterations/09_character_action_spectacle/demo_preview.mp4

# 4. Generate 3x2 contact sheet & verify streams with ffprobe
python3 prototypes/combat_iterations/09_character_action_spectacle/render_demo.py --sheet-only
ffprobe -v error \
    -show_entries format=duration,size:stream=codec_type,codec_name,width,height,r_frame_rate,pix_fmt,sample_rate,channels \
    -of json prototypes/combat_iterations/09_character_action_spectacle/demo_preview.mp4
```
