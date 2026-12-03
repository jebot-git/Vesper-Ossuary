# Video Rendering Handoff — Iteration 11: Reliquary Colossus

This document is a **complete, self-contained specification** for a separate video-rendering agent to build `render_demo_native.cpp` and `render_demo.py` inside `prototypes/combat_iterations/11_monster_hunt_weakpoint/`, producing:
- `prototypes/combat_iterations/11_monster_hunt_weakpoint/demo_preview.mp4` (`1280x720`, `30 fps`, `20.0 s` / `600` frames, `libx264` `yuv420p`, muxed stereo AAC audio)
- `prototypes/combat_iterations/11_monster_hunt_weakpoint/demo_frames.jpg` (`3x2` contact sheet at `t = 2.0, 5.2, 8.4, 11.6, 14.8, 18.0 s`)

---

## 1. Reference Renderer Architecture

Mirror the proven software-rasterized MD3 + real-sim pipeline in:
- [01_blood_and_brass_v2/render_demo_native.cpp](../01_blood_and_brass_v2/render_demo_native.cpp) — C++20 native software rasterizer (`loadMD3`, Z-buffered triangle rasterizer, perspective camera driven by HMD pose, 3D weapon & enemy meshes, diegetic overlays, raw `1280x720` RGB24 stdout stream)
- [01_blood_and_brass_v2/render_demo.py](../01_blood_and_brass_v2/render_demo.py) — compiles native binary, pipes `600` raw RGB24 frames into `ffmpeg` with *Nocte Tacita* audio, builds `3x2` contact sheet `demo_frames.jpg`, and prints `ffprobe` JSON summary.

**Audio Track (*Nocte Tacita*)**:
- `audio/rhythm/a92ed4c9-2d86-4679-a5c9-7db4556a3a1e.wav`

---

## 2. Exact C++20 Simulation API (`sim.hpp`)

Include `prototypes/combat_iterations/11_monster_hunt_weakpoint/sim.hpp` (pulls in `../quest3_controls.hpp` and `../roster_24.hpp`).
Namespace: `vesper::vr::combat_iter::iter11` (with `vesper::vr::combat_iter::quest3` and `vesper::vr::combat_iter`).

### Initialization
```cpp
ReliquaryColossusSim sim;
vesper::vr::PhysicalRoom room{};
room.floor = {{-2.0f, 0.f, -2.0f}, {2.0f, 0.f, -2.0f}, {2.0f, 0.f, 2.0f}, {-2.0f, 0.f, 2.0f}};
vesper::dungeon::Playspace stage{3.2f, 3.2f};
sim.reset(room, stage, iron::Vec3{0.0f, 1.66f, 0.0f}, 0.12f);
```

### Core Per-Frame Drive (sub-stepped at `dt = 1.0f / 90.0f`, 3 sim sub-steps per `30 fps` video frame)
- `sim.equipWeapon(hands::Side side, int weapon_index)` — equips any `0..23` weapon from `kRoster24`
- `sim.targeted_part = BossPartId::LeftGauntlet | RightGauntlet | CenserCrown | LanternHeart`
- `sim.startHorizontalSweep(float telegraph_s, float damage)` — telegraphs high horizontal limb sweep (duck with physical crouch `<= 1.15 m`)
- `sim.startFloorSlam(iron::Vec3 zone_center, float radius_m, float telegraph_s, float damage)` — telegraphs crimson floor slam zone (exit with physical sidestep `>= 16 cm`)
- `sim.spawnLanternBolt(iron::Vec3 target_pos, float speed_mps, vesper::Ammo ammo, bool catchable)` — fires catchable/deflectable lantern volley from `RightGauntlet`
- `sim.loadPistolRound(hands::Side side)` / `sim.loadRifleRound(hands::Side side)`
- `sim.step(dt, raw_head_stage_pose, left_touch_input, right_touch_input)`
- `sim.stepWithStagePose(dt, next_stage_pose, raw_head_stage_pose, left_touch_input, right_touch_input)`

### State Readbacks for Rendering & Overlays
- **Camera / Head**: `sim.locomotion.headWorldPos()`, `sim.q3.rig.head.q`, `sim.head_yaw_rad`, `sim.locomotion.crouched`, `sim.locomotion.dodge_lean_active`
- **Hands & Weapons**: `sim.q3.left()`, `sim.q3.right()`, `sim.q3.twoHandedBraced()`, `sim.q3.trackingStatus(side)`
- **Reliquary Colossus Boss (`sim.boss`)**:
  - `boss.pos`, `boss.hp / boss.max_hp`, `boss.phase` (`Phase1_ArmoredWarden` / `Phase2_EnragedReliquary`), `boss.toppled`, `boss.topple_timer_s`, `boss.lanternHeartExposed()`, `boss.broken_plates_count`
  - **4 Breakable Parts (`boss.parts[0..3]`)**: `CenserCrown`, `LeftGauntlet`, `RightGauntlet`, `LanternHeart`
    - `boss.partWorldPos(id)` — dynamically lowers when `boss.toppled == true`!
    - `part.plate_hp / part.max_plate_hp`, `part.broken`, `part.radius_m`
  - **Active Telegraphs**: `boss.active_attack`, `boss.attack_elapsed_s / boss.attack_telegraph_s`, `boss.slam_zone_center`, `boss.slam_zone_radius_m`, `boss.attack_evaded_earned`
- **3-Tier True Charged Slash**: `sim.charge_state[0..1]` (`charging`, `charge_s`, `charge_tier`, `armed_tier`, `armed_timer_s`, `effectiveTier()`, `partBreakMultiplier()`)
- **Projectiles & Polearm Spin**:
  - `sim.bolts` (`pos`, `active`, `marked_catchable`, `deflected_by_spin`, `caught_by_pistol`)
  - `sim.polearm_spin.shield`, `sim.polearm_spin.center`, `sim.polearm_spin.shieldRadius`, `sim.last_polearm_mode`
- **Haptics & Events**:
  - `sim.q3.haptics.pending()` / `drain()` (`charge_tier`, `charged_slash_impact`, `plate_shatter`, `limb_sever`, `weakpoint_crit`, `phase_shift`, `parry_clang`, `lever_snap`, `cylinder_click`, `brace_snap`, `holster_swap`, `bolt_catch`, `spin_deflect`)
  - `sim.events` — drive center-top combat callout banner.

---

## 3. Verified Real PSX MD3 Boss/Enemy Models & `kRoster24` MD3 Weapons

### 3.1 Boss & Relic Visuals (Base: `prototypes/cc0_enemy_roster_psx`)
| Role | World Pos (m) | MD3 Path | Skin Path | Notes |
|---|---|---|---|---|
| **Reliquary Colossus (Primary Boss)** | `(0.00, 0.0, -2.05)` | `models/tusk_colossus.md3` | `skins/tusk_colossus_a9a2fb2b7910.tga` | Scale `~1.55x` towering colossus; pitches forward `-34 deg` and lowers `y` when `boss.toppled == true` |
| **Censer Crown / Phase-2 Aura Relic** | `boss.partWorldPos(CenserCrown)` | `models/reliquary_seraph.md3` | `skins/reliquary_seraph_a49b24deb78e.tga` | Optional floating thurible crown / Phase 2 lantern halo mounted above Colossus |

### 3.2 Featured `kRoster24` Weapons (Base: `prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic`)
Fallback skins: `skins/d219648097568bdc20d7.tga` (Sword), `skins/439ffc5338cfa9fcf8a1.tga` (Polearm/Pistol/Rifle).

| Roster Idx | Slot ID | Class | Model Path | Featured Beat |
|---|---|---|---|---|
| `1` | `last_processional` | Sword | `models/sword/last_processional.md3` | 3-Tier True Charged Slash (`Lv1 -> Lv2 -> Lv3`, `2.4x` part-break) shattering `LeftGauntlet` & punishing `LanternHeart` (`2.25x` crit) |
| `14` | `condemned_visage` | Pistol (4-rd) | `models/pistol/condemned_visage.md3` | `A/X` `Heavy` ammo cycle, `B/Y` round-preserving cylinder latch & Bolt-Catch `0`-cost Free Riposte |
| `10` | `sunken_abbot` | Polearm | `models/polearm/sunken_abbot.md3` | Strictly 2H braced Mode 2 `0.0 HP` overhead plate-shatter sweep breaking `RightGauntlet` -> Toppled Stagger |
| `8` | `mourning_oar` | Polearm | `models/polearm/mourning_oar.md3` | Strictly 2H braced Mode 3 front pinwheel `PolearmSpin::shield` deflecting boss lantern volleys (`0.0 HP / 0.0 plate`) |
| `21` | `dolmen_oracle` | Rifle (4-rd) | `models/rifle/dolmen_oracle.md3` | Foregrip-braced piercing shot cracking `CenserCrown`, `Trigger`-held `RifleLeverGesture` (`lever_snap`) + strict Release Gate |

---

## 4. 20.0-Second Beat-by-Beat Choreography (`0.0s .. 20.0s`)

- **`0.0s – 3.4s` — 3-Tier True Charged Slash (`Lv1 -> Lv2 -> Lv3`) & `LeftGauntlet` Plate Shatter**:
  - Player stands at `(0, 1.66, 0)` facing the towering **Reliquary Colossus** (`tusk_colossus.md3`) with `last_processional` (Right) and `condemned_visage` (Left).
  - Holds Right `Trigger` during sword wind-up: diegetic charge gauge climbs **`Lv1 -> Lv2 -> Lv3`** with gold-oxblood blade glow and `"charge_tier"` LRA pulse rings at `0.35 s`, `0.75 s`, `1.20 s`.
  - Releases `Trigger` into a sweeping deliberate 6DoF cut across `LeftGauntlet` (`2.4x` part-break damage) -> **`PLATE SHATTER: LEFT GAUNTLET`** -> Colossus crashes into **Toppled Stagger** (`toppled = true`, `85 ms` hitstop, `LanternHeart` opens!).
- **`3.4s – 6.2s` — `LanternHeart` Exposed Weak-Point Punish (`2.25x` Crit)**:
  - With the Colossus toppled and `LanternHeart` glowing bright teal-gold at `y = 1.18 m`, player unleashes a deliberate sword cut + axial thrust (`>= 9.5 cm`) directly into the exposed core -> **`LANTERN HEART CRIT 2.25x`** (`weakpoint_crit` haptic, golden crit burst).
- **`6.2s – 9.2s` — Physical Playspace Evasion (Crouch `<= 1.15 m` Sweep Duck + Sidestep `>= 16 cm` Slam Exit)**:
  - Colossus recovers and winds up a **Horizontal Limb Sweep** (crimson arc at `y = 1.45 m`). Player physically crouches to `y = 1.04 m` (`<= 1.15 m`) -> blade/arm whistles overhead (`+CROUCH DUCK`, `0.0 HP` damage).
  - Boss follows with a telegraphed **Floor Slam Zone** at `(0, 0, 0)`. Player physically sidesteps `+24 cm` right into teal clearance (`>= 16 cm`) -> shockwave slams empty floor (`+SIDESTEP EVADE`, `0.0 HP` damage).
- **`9.2s – 12.6s` — Strict 2H 3-Mode Polearm (`sunken_abbot` Mode 2 `0.0 HP` Plate Shatter & `mourning_oar` Mode 3 Spin)**:
  - Player swaps via Quest 3 `ChestLeft` optical holster (`holster_swap`) to `sunken_abbot`, braces both hands (`brace_snap`), and executes a Mode 2 overhead horizontal `PolearmSpin` revolution -> **`0.0 HP / PLATE SHATTER`** badge explicitly shown as `RightGauntlet` cracks, triggering **Phase 2: Enraged Reliquary** (`phase_shift`) and a second **Toppled Stagger**!
  - Swaps to `mourning_oar`, winds Mode 3 front pinwheel `PolearmSpin::shield` to intercept an incoming Phase-2 lantern bolt (`+SPIN DEFLECT`, `0.0 HP / 0.0 PLATE`).
- **`12.6s – 16.0s` — Pistol `A/X` `Heavy` Ammo, `B/Y` Cylinder Latch & Bolt-Catch `0`-Cost Free Riposte (`condemned_visage`)**:
  - Player equips `condemned_visage` (4-rd), presses `X` to cycle to `Heavy` (`1.65x` part-break), opens cylinder with `Y` (preserving loaded rounds), loads 1 `Heavy` round, closes with `Y`.
  - Physically catches a boss lantern bolt mid-air (`+BOLT CATCH`, `+1` chambered) and fires **Free Riposte** (`0` cylinder rounds consumed) into `CenserCrown`.
- **`16.0s – 20.0s` — Foregrip-Braced Lever Rifle (`dolmen_oracle`) `CenserCrown` Break, `RifleLeverGesture` & `LanternHeart` Finisher**:
  - Player draws `dolmen_oracle` from `ChestRight`, braces foregrip (`Grip` both hands), fires piercing shot #1 (`1.55x` plate-break) shattering `CenserCrown` -> final **Toppled Stagger**.
  - Holds `Trigger` while stroking down-and-back (`+LEVER SNAP` haptic + amber lever arc), shows `RELEASE GATE` lock -> releases `Trigger` (gate turns green) -> pulls fresh `Trigger` to fire the finishing **`2.25x` `LanternHeart` Crit** shot!

---

## 5. HUD, Boss Part-Integrity Bars, Charge-Tier Gauge & STAGE Radar Overlay Spec

1. **Top-Center Boss Health, Phase & 4 Breakable Part-Integrity Bars**:
   - Wide boss bar: `RELIQUARY COLOSSUS` + Phase badge (`PHASE 1: ARMORED WARDEN` / crimson `PHASE 2: ENRAGED RELIQUARY`) + pulsing gold `TOPPLED — LANTERN HEART 2.25x [4.5s]` banner when `boss.toppled == true`.
   - Directly beneath: **4 compact part-integrity bars** for `CENSER CROWN`, `L-GAUNTLET`, `R-GAUNTLET`, and `LANTERN HEART` (turning fractured/grey with `BROKEN` stamp when `part.broken == true`, or pulsing bright gold-teal when `LanternHeart` is exposed).
2. **3D Diegetic Part Reticles & Telegraph Overlays**:
   - Projected world-space diamond brackets on `boss.partWorldPos(id)` for all 4 parts; `LanternHeart` expands into a pulsing `2.25x CRIT` reticle when `boss.lanternHeartExposed()`.
   - `HorizontalSweep`: glowing crimson horizontal sweep plane at `y = 1.45 m` with `CROUCH <= 1.15m` cue.
   - `FloorSlam`: expanding crimson ground ring at `boss.slam_zone_center` (`radius = boss.slam_zone_radius_m`) with `SIDESTEP >= 16cm` teal exit chevrons.
3. **Center-Right / Weapon-Mounted 3-Tier True Charged Slash Gauge**:
   - Vertical 3-segment arc (`LV1 1.4x` amber -> `LV2 1.85x` bright gold -> `LV3 2.4x TRUE CHARGED` crimson-gold flash) driven by `sim.charge_state[side]`, pulsing on each `"charge_tier"` haptic.
4. **Bottom-Left Real STAGE Playspace Radar (`clearWalkingRoom`)**:
   - Top-down `3.2 m x 3.2 m` STAGE rectangle, `clear_room` safe box, crimson Floor Slam Zone circle when active, neutral dodge anchor crosshair, live HMD dot + facing cone, lateral sidestep bar turning **teal** at `>= 16 cm`, and `CROUCHED (<= 1.15m)` height indicator.
5. **Bottom-Right Quest 3 Touch Plus Telemetry & Weapon Strip**:
   - Left/Right Touch Plus controller badges (`Trigger`/`Grip` bars, `A/X` ammo pip `P H C B A`, `B/Y` latch/holster badge, `Optical / IMU` tracking indicator, LRA haptic pulse rings) + active `kRoster24` weapon name, cylinder/magazine pips, Polearm Mode (`M1 CUT` / `M2 0.0 HP SWEEP` / `M3 SPIN SHIELD`), and Lever Rifle `RELEASE GATE` lock/clear indicator.

---

## 6. Build, Render & Verification Commands

```bash
# 1. Verify C++20 simulation unit tests (0 warnings)
c++ -std=c++20 -O2 -Wall -Wextra -Werror \
    -I native -I /home/blux/de-xr/Iron-Soldier-XR/include \
    prototypes/combat_iterations/11_monster_hunt_weakpoint/check_sim.cpp \
    -o /tmp/check_iter11 && /tmp/check_iter11

# 2. Build native video renderer (once render_demo_native.cpp is authored)
g++ -std=c++20 -O3 -Wall -Wextra \
    -I native -I /home/blux/de-xr/Iron-Soldier-XR/include \
    prototypes/combat_iterations/11_monster_hunt_weakpoint/render_demo_native.cpp \
    -o /tmp/render_iter11_demo

# 3. Render 20.0s (600 frames) 1280x720@30fps MP4 with Nocte Tacita audio
/tmp/render_iter11_demo | ffmpeg -y \
    -f rawvideo -pix_fmt rgb24 -s 1280x720 -r 30 -i pipe:0 \
    -i audio/rhythm/a92ed4c9-2d86-4679-a5c9-7db4556a3a1e.wav \
    -map 0:v:0 -map 1:a:0 \
    -c:v libx264 -pix_fmt yuv420p -crf 20 -movflags +faststart \
    -c:a aac -b:a 160k -shortest \
    prototypes/combat_iterations/11_monster_hunt_weakpoint/demo_preview.mp4

# 4. Generate 3x2 contact sheet & verify streams with ffprobe
python3 prototypes/combat_iterations/11_monster_hunt_weakpoint/render_demo.py --sheet-only
ffprobe -v error \
    -show_entries format=duration,size:stream=codec_type,codec_name,width,height,r_frame_rate,pix_fmt,sample_rate,channels \
    -of json prototypes/combat_iterations/11_monster_hunt_weakpoint/demo_preview.mp4
```
