# Video Rendering Handoff — Iteration 06: Iron Vanguard Phalanx

This document is a **complete, self-contained specification** for a separate video-rendering agent to build `render_demo_native.cpp` and `render_demo.py` inside `prototypes/combat_iterations/06_iron_vanguard_phalanx/`, producing:
- `prototypes/combat_iterations/06_iron_vanguard_phalanx/demo_preview.mp4` (`1280x720`, `30 fps`, `20.0 s` / `600` frames, `libx264` `yuv420p`, muxed stereo AAC audio)
- `prototypes/combat_iterations/06_iron_vanguard_phalanx/demo_frames.jpg` (`3x2` contact sheet at `t = 2.0, 5.2, 8.4, 11.6, 14.8, 18.0 s`)

---

## 1. Reference Renderer Architecture

Mirror the proven software-rasterized MD3 + real-sim pipeline in:
- [01_blood_and_brass_v2/render_demo_native.cpp](../01_blood_and_brass_v2/render_demo_native.cpp) — C++20 native software rasterizer (`loadMD3`, Z-buffered triangle rasterizer, perspective camera driven by HMD pose, 3D weapon & enemy meshes, diegetic overlays, raw `1280x720` RGB24 stdout stream)
- [01_blood_and_brass_v2/render_demo.py](../01_blood_and_brass_v2/render_demo.py) — compiles native binary, pipes `600` raw RGB24 frames into `ffmpeg` with *Nocte Tacita* audio, builds `3x2` contact sheet `demo_frames.jpg`, and prints `ffprobe` JSON summary.

**Audio Track (*Nocte Tacita*)**:
- `audio/rhythm/a92ed4c9-2d86-4679-a5c9-7db4556a3a1e.wav`

---

## 2. Exact C++20 Simulation API (`sim.hpp`)

Include `prototypes/combat_iterations/06_iron_vanguard_phalanx/sim.hpp` (which pulls in `../quest3_controls.hpp` and `../roster_24.hpp`).
Namespace: `vesper::vr::combat_iter::iter06` (with `vesper::vr::combat_iter::quest3` and `vesper::vr::combat_iter`).

### Initialization
```cpp
IronVanguardPhalanxSim sim;
vesper::vr::PhysicalRoom room{};
room.floor = {{-2.0f, 0.f, -2.0f}, {2.0f, 0.f, -2.0f}, {2.0f, 0.f, 2.0f}, {-2.0f, 0.f, 2.0f}};
vesper::dungeon::Playspace stage{3.2f, 3.2f};
sim.reset(room, stage, iron::Vec3{0.0f, 1.66f, 0.0f}, 0.12f);
```

### Core Per-Frame Drive (sub-stepped at `dt = 1.0f / 90.0f`, 3 sim sub-steps per `30 fps` video frame)
- `sim.equipWeapon(hands::Side side, int weapon_index)` — equips any `0..23` weapon from `kRoster24`
- `sim.startGuardRailAttack(PhalanxSlot slot, GuardRailType rail, float telegraph_s, float damage)`
- `sim.openFlankerInterrupt(PhalanxSlot slot, float duration_s)`
- `sim.startPincerTackle(PhalanxSlot slot, float telegraph_s, float damage)`
- `sim.spawnVolleyBolt(PhalanxSlot slot, iron::Vec3 target_pos, float speed_mps, vesper::Ammo ammo, bool catchable)`
- `sim.step(dt, raw_head_stage_pose, left_touch_input, right_touch_input)`
- `sim.stepWithStagePose(dt, next_stage_pose, raw_head_stage_pose, left_touch_input, right_touch_input)`
- `sim.loadPistolRound(hands::Side side)` / `sim.loadRifleRound(hands::Side side)`

### State Readbacks for Rendering & Overlays
- **Camera / Head**: `sim.locomotion.headWorldPos()`, `sim.q3.rig.head.q`, `sim.head_yaw_rad`
- **Hands & Weapons**: `sim.q3.left()`, `sim.q3.right()`, `sim.q3.twoHandedBraced()`, `sim.q3.trackingStatus(side)`
- **3 Phalanx Enemies**: `sim.enemies[0]` (`Lead`), `sim.enemies[1]` (`LeftFlanker`), `sim.enemies[2]` (`RightFlanker`):
  - `e.pos`, `e.bearing_deg`, `e.hp / e.max_hp`, `e.guard / e.max_guard`, `e.staggered`
  - `e.active_attack`, `e.rail_type`, `e.rail_locked`, `e.last_rail_angle_deg`, `e.flanker_interrupt_open`
  - `sim.railGuardAxisWorld(e)` — exact 3D unit vector of the active Guard Rail for rendering the glowing 3D rail ribbon!
- **Projectiles**: `sim.projectiles` (`p.pos`, `p.active`, `p.marked_catchable`, `p.deflected_by_spin`, `p.caught_by_pistol`)
- **Phalanx Buffs & Windows**:
  - `sim.focused_slot`, `sim.pivotGuardActive()`, `sim.pivot_guard_timer_s`
  - `sim.interruptSwapActive()`, `sim.interrupt_swap_timer_s`
  - `sim.polearm_spin.shield`, `sim.polearm_spin.center`, `sim.polearm_spin.shieldRadius`
  - `sim.q3.haptics.pending()` / `drain()` — drive Touch Plus controller rim flashes (`rail_lock`, `parry_clang`, `pivot_guard`, `guard_shatter`, `lever_snap`, `cylinder_click`, `bolt_catch`, `pincer_evade`)
  - `sim.events` — drive center-top combat callout feed (`+RAIL LOCK`, `+PARRY CLANG`, `+INTERRUPT SWAP`, `+PIVOT GUARD`, `+PINCER EVADE`, `+PHALANX SHATTER`, `+SPIN DEFLECT`, `+LEVER SNAP`).

---

## 3. Exact Real PSX MD3 Enemies & `kRoster24` MD3 Weapons

### 3.1 Enemy Models (Base: `prototypes/cc0_enemy_roster_psx`)
| Phalanx Slot | Bearing / Pos | MD3 Path | Skin Path | Role |
|---|---|---|---|---|
| `PhalanxSlot::Lead` (0) | `0 deg` / `(0.00, 0.0, -2.05)` | `models/scythe_warden.md3` | `skins/scythe_warden_9c7208163403.tga` | Vanguard Guard-Rail Striker |
| `PhalanxSlot::LeftFlanker` (1) | `-66 deg` / `(-1.85, 0.0, -0.82)` | `models/ward_husk.md3` | `skins/ward_husk_ccb3a6d39d14.tga` | Left Flanker Interrupt & Pincer |
| `PhalanxSlot::RightFlanker` (2) | `+66 deg` / `(1.85, 0.0, -0.82)` | `models/theatre_butcher.md3` | `skins/theatre_butcher_a8e4372f2773.tga` | Right Flanker Cleaver & Volley Bolt |

### 3.2 Featured `kRoster24` Weapons (Base: `prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic`)
Fallback skins: `skins/d219648097568bdc20d7.tga` (Sword), `skins/439ffc5338cfa9fcf8a1.tga` (Polearm/Pistol/Rifle).

| Roster Idx | Slot ID | Class | Model Path | Featured Beat |
|---|---|---|---|---|
| `3` | `sainted_sabre` | Sword | `models/sword/sainted_sabre.md3` | Vertical & Diagonal Guard-Rail Parries + Cut |
| `0` | `hourhand_rapier` | Sword | `models/sword/hourhand_rapier.md3` | Axial Thrust & `+PIVOT GUARD` Counter |
| `14` | `condemned_visage` | Pistol (4-rd) | `models/pistol/condemned_visage.md3` | Off-hand Interrupt-Swap Counter + `A`/`X` + `B`/`Y` Latch |
| `12` | `baroness_glass` | Pistol (6-rd) | `models/pistol/baroness_glass.md3` | Physical Bolt-Catch Free Riposte |
| `10` | `sunken_abbot` | Polearm | `models/polearm/sunken_abbot.md3` | 2H Braced Fluid Cleave & `0 HP` Multi-Enemy Guard-Shatter Sweep |
| `8` | `mourning_oar` | Polearm | `models/polearm/mourning_oar.md3` | 2H Front Pinwheel `PolearmSpin::shield` Projectile Deflect |
| `20` | `comet_brood` | Rifle (4-rd) | `models/rifle/comet_brood.md3` | Foregrip-Braced Volley-Breaker + `Trigger`-held `RifleLeverGesture` |
| `21` | `dolmen_oracle` | Rifle (4-rd) | `models/rifle/dolmen_oracle.md3` | Piercing Phalanx Finisher |

---

## 4. 20-Second Beat-by-Beat Choreography (`0.0s .. 20.0s`)

- **`0.0s – 2.8s` — Phalanx Formation & Vertical Rail Lock -> Parry Clang**:
  - Player stands at `(0, 1.66, 0)` facing `Lead` (`Scythe Warden`) with `sainted_sabre` (Right) and `condemned_visage` (Left).
  - Lead telegraphs `GuardRailType::Vertical`. Player aligns sword horizontally (`<= 35 deg`), glowing amber rail snaps bright gold (`+RAIL LOCK` haptic pulse), meets impact (`+PARRY CLANG`, `65 ms` hitstop, brass spark burst) and opens the `1.35 s` Interrupt-Swap Counter.
- **`2.8s – 5.4s` — Flanker Interrupt & Off-Hand Pistol Counter + Cylinder Latch**:
  - `LeftFlanker` (`Ward Husk`) opens `flanker_interrupt_open`. Player whips off-hand `condemned_visage` left and fires -> `+INTERRUPT SWAP` (`1.85x` bonus, breaks flanker interrupt).
  - Player taps `X` (`A`/`X` ammo cycle -> `Heavy`) and `Y` (`B`/`Y` cylinder latch open -> load 1 round -> close, preserving remaining chambers).
- **`5.4s – 8.2s` — Physical HMD Yaw Turn (`+PIVOT GUARD`) & Diagonal Rail Parry**:
  - Player physically rotates HMD `+66 deg` toward `LeftFlanker`, shifting the 180-degree engagement cone and triggering **`+PIVOT GUARD`** (cyan-gold compass arc flash).
  - `LeftFlanker` swings `GuardRailType::DiagonalRightToLeft`; player aligns blade perpendicular (`<= 35 deg`), parries with `+PIVOT GUARD` bonus, and follows up with deliberate axial thrust (`hourhand_rapier`).
- **`8.2s – 11.2s` — Physical Sidestep (`>= 16 cm`) & Crouch (`<= 1.15 m`) Pincer Evades**:
  - `RightFlanker` (`Theatre Butcher`) launches `PincerTackle` (crimson floor danger lane). Player physically sidesteps `22 cm` right inside STAGE (`+PINCER EVADE`, `0` HP damage).
  - Second sweeping `PincerTackle` arrives; player physically crouches to `1.04 m` (`+PINCER EVADE`, STAGE radar shows green footwork ring + crouch icon).
- **`11.2s – 14.4s` — 2H Polearm Strict 3-Mode Showcase (`sunken_abbot` & `mourning_oar`)**:
  - Player equips `sunken_abbot` (2H braced, `brace_snap` haptic) and performs a **Mode 1** braced fluid cleave across Lead + RightFlanker.
  - Lead's `Horizontal` rail is parried, opening Interrupt-Swap; player executes a **Mode 2** `PolearmSpin` overhead horizontal revolution -> **strictly `0.0` HP damage** (explicit `0 HP / SHATTER x3` HUD badge) shattering guard on all 3 enemies simultaneously (`+PHALANX SHATTER`).
  - Swap to `mourning_oar`: **Mode 3** front pinwheel `PolearmSpin::shield` intercepts an incoming `VolleyBolt` from `RightFlanker` (`+SPIN DEFLECT`, `0 HP / 0 GUARD` to enemies).
- **`14.4s – 17.0s` — Pistol Bolt-Catch Free Riposte (`baroness_glass`)**:
  - `RightFlanker` fires a marked `Aether` `VolleyBolt`. Player intercepts it with `baroness_glass` -> `+BOLT CATCH` (`+1` chambered, Free Riposte primed), immediately fires Free Riposte (`0` cylinder rounds consumed) to stagger `RightFlanker`.
- **`17.0s – 20.0s` — 2H Lever Rifle Foregrip-Braced Volley-Breaker (`comet_brood` / `dolmen_oracle`)**:
  - Player braces `comet_brood` (`Grip` on both hands), shatters `Lead`'s guard rail (`+VOLLEY BREAK`), holds `Trigger` while stroking the manual `RifleLeverGesture` (`+LEVER SNAP` haptic + amber lever arc), releases `Trigger` (release gate indicator turns green), and fires the overcharged volley-breaker finisher into the staggered phalanx.

---

## 5. HUD, 180-Degree Phalanx Compass, STAGE Radar & Guard-Rail Overlay Spec

1. **Top-Center 180-Degree Phalanx Compass (`[-90 deg .. +90 deg]`)**:
   - Horizontal brass-and-bone arc showing the player's current physical HMD yaw cone (`+/-45 deg`, highlighted cyan-gold when `+PIVOT GUARD` is active).
   - 3 live pips for `LEAD`, `L-FLANK`, `R-FLANK` colored by state: chalk-bone (idle), pulsing gold (active Guard Rail), crimson-amber (`FLANKER INTERRUPT`), red flashing (`PINCER TACKLE`), blue-white (`STAGGERED`).
2. **3D Diegetic Directional Guard-Rail Ribbon**:
   - Projected in world space directly in front of any enemy with `active_attack == GuardRailStrike`, oriented along `sim.railGuardAxisWorld(e)`:
   - Color transitions: desaturated brass (`> 35 deg` misaligned) -> bright gold + tick marks (`<= 35 deg` `rail_lock`) -> white-gold flash on `parry_clang`.
   - Small degree readout next to the rail (e.g. `11° LOCK` vs `64°`).
3. **Bottom-Left Real STAGE Playspace Radar (`clearWalkingRoom`)**:
   - Top-down `3.2 m x 3.2 m` STAGE rectangle with `clear_room` safe boundary, neutral dodge anchor crosshair, live player HMD dot + facing wedge (`head_yaw_rad`), sidestep vector (`>= 16 cm` highlight), and crouch height bar (`1.66 m` -> `1.04 m` `<= 1.15 m`).
4. **Bottom-Right Quest 3 Touch Plus Telemetry & Weapon Strip**:
   - Left/Right controller icons showing live `Trigger` / `Grip` analog bars, `A/X` ammo badge (`P H C B A`), `B/Y` latch/holster state, `Optical / IMU` tracking badge, haptic pulse ring (`rail_lock`, `parry_clang`, `lever_snap`, `guard_shatter`), and current `kRoster24` weapon name + cylinder/chamber pips.
5. **Center-Top Action & Counter Banner**:
   - Displays `INTERRUPT-SWAP WINDOW` countdown bar (`1.35 s`) after a rail parry, `+PIVOT GUARD` badge on physical turn, and strict `0 HP GUARD SHATTER` / `SPIN SHIELD: BOLTS ONLY` badges during Polearm Modes 2 & 3.

---

## 6. Build, Render & Verification Commands

```bash
# 1. Verify C++20 simulation unit tests (0 warnings)
c++ -std=c++20 -O2 -Wall -Wextra -Werror \
    -I native -I /home/blux/de-xr/Iron-Soldier-XR/include \
    prototypes/combat_iterations/06_iron_vanguard_phalanx/check_sim.cpp \
    -o /tmp/check_iter06 && /tmp/check_iter06

# 2. Build native video renderer (once render_demo_native.cpp is authored)
g++ -std=c++20 -O3 -Wall -Wextra \
    -I native -I /home/blux/de-xr/Iron-Soldier-XR/include \
    prototypes/combat_iterations/06_iron_vanguard_phalanx/render_demo_native.cpp \
    -o /tmp/render_iter06_demo

# 3. Render 20.0s (600 frames) 1280x720@30fps MP4 with Nocte Tacita audio
/tmp/render_iter06_demo | ffmpeg -y \
    -f rawvideo -pix_fmt rgb24 -s 1280x720 -r 30 -i pipe:0 \
    -i audio/rhythm/a92ed4c9-2d86-4679-a5c9-7db4556a3a1e.wav \
    -map 0:v:0 -map 1:a:0 \
    -c:v libx264 -pix_fmt yuv420p -crf 20 -movflags +faststart \
    -c:a aac -b:a 160k -shortest \
    prototypes/combat_iterations/06_iron_vanguard_phalanx/demo_preview.mp4

# 4. Generate 3x2 contact sheet & verify streams with ffprobe
python3 prototypes/combat_iterations/06_iron_vanguard_phalanx/render_demo.py --sheet-only
ffprobe -v error \
    -show_entries format=duration,size:stream=codec_type,codec_name,width,height,r_frame_rate,pix_fmt,sample_rate,channels \
    -of json prototypes/combat_iterations/06_iron_vanguard_phalanx/demo_preview.mp4
```
