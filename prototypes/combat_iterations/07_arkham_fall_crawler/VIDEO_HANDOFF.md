# Video Rendering Handoff — Iteration 07: Ossuary Freeflow & Guard-Rail Crawler

This document is a **complete, self-contained specification** for a separate video-rendering agent to build `render_demo_native.cpp` and `render_demo.py` inside `prototypes/combat_iterations/07_arkham_fall_crawler/`, producing:
- `prototypes/combat_iterations/07_arkham_fall_crawler/demo_preview.mp4` (`1280x720`, `30 fps`, `20.0 s` / `600` frames, `libx264` `yuv420p`, muxed stereo AAC audio)
- `prototypes/combat_iterations/07_arkham_fall_crawler/demo_frames.jpg` (`3x2` contact sheet at `t = 2.0, 5.2, 8.4, 11.6, 14.8, 18.0 s`)

---

## 1. Reference Renderer Architecture

Mirror the proven software-rasterized MD3 + real-sim pipeline in:
- [01_blood_and_brass_v2/render_demo_native.cpp](../01_blood_and_brass_v2/render_demo_native.cpp) — C++20 native software rasterizer (`loadMD3`, Z-buffered triangle rasterizer, perspective camera driven by HMD pose, 3D weapon & enemy meshes, diegetic overlays, raw `1280x720` RGB24 stdout stream)
- [01_blood_and_brass_v2/render_demo.py](../01_blood_and_brass_v2/render_demo.py) — compiles native binary, pipes `600` raw RGB24 frames into `ffmpeg` with *Nocte Tacita* audio, builds `3x2` contact sheet `demo_frames.jpg`, and prints `ffprobe` JSON summary.

**Audio Track (*Nocte Tacita*)**:
- `audio/rhythm/a92ed4c9-2d86-4679-a5c9-7db4556a3a1e.wav`

---

## 2. Exact C++20 Simulation API (`sim.hpp`)

Include `prototypes/combat_iterations/07_arkham_fall_crawler/sim.hpp` (pulls in `../quest3_controls.hpp` and `../roster_24.hpp`).
Namespace: `vesper::vr::combat_iter::iter07` (with `vesper::vr::combat_iter::quest3` and `vesper::vr::combat_iter`).

### Initialization
```cpp
ArkhamFallCrawlerSim sim;
vesper::vr::PhysicalRoom room{};
room.floor = {{-2.0f, 0.f, -2.0f}, {2.0f, 0.f, -2.0f}, {2.0f, 0.f, 2.0f}, {-2.0f, 0.f, 2.0f}};
vesper::dungeon::Playspace stage{3.2f, 3.2f};
sim.reset(room, stage, iron::Vec3{0.0f, 1.66f, 0.0f}, 0.12f);
```

### Core Per-Frame Drive (sub-stepped at `dt = 1.0f / 90.0f`, 3 sim sub-steps per `30 fps` video frame)
- `sim.equipWeapon(hands::Side side, int weapon_index)` — equips any `0..23` weapon from `kRoster24`
- `sim.startGuardRailAttack(ResidentSlot slot, GuardRailType rail, float telegraph_s, float damage)`
- `sim.startDualCounter(ResidentSlot slot_a, GuardRailType rail_a, ResidentSlot slot_b, GuardRailType rail_b, float telegraph_s, float damage)`
- `sim.startTackle(ResidentSlot slot, float telegraph_s, float damage, bool high_sweep)`
- `sim.spawnVolleyBolt(ResidentSlot source, iron::Vec3 target_pos, float speed_mps, vesper::Ammo ammo, bool catchable)`
- `sim.openSignedCounterSequence(ResidentSlot slot, int mark_count)` (also auto-opened on guard break)
- `sim.tryExecuteTakedown(ResidentSlot slot)` (or triggered via `step()` when `sim.takedownReady()` + `thumbstick_click` + deliberate melee stroke)
- `sim.loadPistolRound(hands::Side side)` / `sim.loadRifleRound(hands::Side side)`
- `sim.step(dt, raw_head_stage_pose, left_touch_input, right_touch_input)`
- `sim.stepWithStagePose(dt, next_stage_pose, raw_head_stage_pose, left_touch_input, right_touch_input)`

### State Readbacks for Rendering & Overlays
- **Camera / Head**: `sim.locomotion.headWorldPos()`, `sim.q3.rig.head.q`, `sim.head_yaw_rad`
- **Hands & Weapons**: `sim.q3.left()`, `sim.q3.right()`, `sim.q3.twoHandedBraced()`, `sim.q3.trackingStatus(side)`
- **3 Dungeon Residents**: `sim.residents[0]` (`Lead`), `sim.residents[1]` (`FlankerL`), `sim.residents[2]` (`FlankerR`):
  - `r.pos`, `r.bearing_deg`, `r.hp / r.max_hp`, `r.guard / r.max_guard`, `r.alive`, `r.staggered`
  - `r.active_attack`, `r.rail_type`, `r.rail_hold`, `r.last_rail_angle_deg`, `r.dual_counter_partner`, `r.tackle_high_sweep`, `r.tackle_dodge_earned`
  - `sim.railAxisWorld(r)` — exact 3D unit vector for the amber `BLOCK` rail ribbon!
- **Signed Counter Sequence**: `sim.counter_seq`:
  - `active`, `target_slot`, `index`, `count`, `mark_timer_s`, `currentMark()` (`kind == Cut` with `signed_dir` or `kind == Thrust` for nested inward thrust arches)
- **Freeflow Combo, Takedown & Relic Surge**:
  - `sim.freeflow_combo`, `sim.combo_timer_s`, `sim.takedownReady()` (`>= 5x`)
  - `sim.relic_surge` (`0..100`), `sim.relicSurgeReady()`, `sim.relic_surge_active_s`
- **Projectiles & Polearm Spin**:
  - `sim.projectiles` (`pos`, `active`, `marked_catchable`, `deflected_by_spin`, `caught_by_pistol`)
  - `sim.polearm_spin.shield`, `sim.polearm_spin.center`, `sim.polearm_spin.shieldRadius`
- **Haptics & Events**:
  - `sim.q3.haptics.pending()` / `drain()` (`rail_lock`, `parry_clang`, `lever_snap`, `cylinder_click`, `brace_snap`, `holster_swap`, `rune_complete`, `limb_sever`)
  - `sim.events` — drive center-top combat callout banner.

---

## 3. Verified Real PSX MD3 Enemies & `kRoster24` MD3 Weapons

### 3.1 Enemy Models (Base: `prototypes/cc0_enemy_roster_psx`)
| Resident Slot | Bearing / Pos | MD3 Path | Skin Path | Role |
|---|---|---|---|---|
| `ResidentSlot::Lead` (0) | `0 deg` / `(0.00, 0.0, -1.95)` | `models/ossuary_sovereign.md3` | `skins/ossuary_sovereig_50b179e34f51.tga` | Vanguard Guard-Rail & Signed Counter Target |
| `ResidentSlot::FlankerL` (1) | `-58 deg` / `(-1.65, 0.0, -1.03)` | `models/ink_orderly.md3` | `skins/ink_orderly_f73c40b84f20.tga` | Left Flanker, Dual-Counter & Tackle Rusher |
| `ResidentSlot::FlankerR` (2) | `+58 deg` / `(1.65, 0.0, -1.03)` | `models/brass_kiru.md3` | `skins/brass_kiru_9e22c757dd29.tga` | Right Flanker, Dual-Counter & Volley Shooter |

### 3.2 Featured `kRoster24` Weapons (Base: `prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic`)
Fallback skins: `skins/d219648097568bdc20d7.tga` (Sword), `skins/439ffc5338cfa9fcf8a1.tga` (Polearm/Pistol/Rifle).

| Roster Idx | Slot ID | Class | Model Path | Featured Beat |
|---|---|---|---|---|
| `3` | `sainted_sabre` | Sword | `models/sword/sainted_sabre.md3` | Amber `BLOCK` Rail `HOLD` -> `PARRY` & 4-Mark Signed Counter Sequence |
| `5` | `vestry_shard` | Sword | `models/sword/vestry_shard.md3` | Dual-Wield Off-Hand Dual-Counter Parry |
| `14` | `condemned_visage` | Pistol (4-rd) | `models/pistol/condemned_visage.md3` | `A/X` Ammo Cycle, `B/Y` Round-Preserving Cylinder Latch & Bolt-Catch Free Riposte |
| `10` | `sunken_abbot` | Polearm | `models/polearm/sunken_abbot.md3` | Wide 2H Dual-Counter Guard, Mode 1 Cut & Mode 2 `0.0 HP` Guard-Shatter Sweep |
| `8` | `mourning_oar` | Polearm | `models/polearm/mourning_oar.md3` | Mode 3 Front Pinwheel `PolearmSpin::shield` Projectile Deflect |
| `20` | `comet_brood` | Rifle (4-rd) | `models/rifle/comet_brood.md3` | Foregrip-Braced Shot + `Trigger`-held `RifleLeverGesture` + Release Gate |

---

## 4. 20.0-Second Beat-by-Beat Choreography (`0.0s .. 20.0s`)

- **`0.0s – 2.8s` — Amber `BLOCK` Rail `HOLD` (`<= 42 deg`) -> `PARRY` & Guard Break**:
  - Player stands at `(0, 1.66, 0)` facing `Lead` (`Ossuary Sovereign`) with `sainted_sabre` (Right) and `vestry_shard` (Left).
  - `Lead` telegraphs `GuardRailType::DiagonalLeft` (amber 3D `BLOCK` ribbon). Player aligns `sainted_sabre` within `<= 42 deg` (`HOLD` snaps bright gold + `rail_lock` haptic), meets impact (`PARRY` + `parry_clang` + `65 ms` hitstop + brass spark burst), shattering `Lead`'s guard.
- **`2.8s – 6.2s` — 4-Mark Signed Counter Sequence (`CUT <= 49 deg` + `THRUST >= 9.5 cm`)**:
  - Guard break opens the 4-mark Signed Counter Sequence on `Lead`:
    - Mark 0 (descending diagonal `CUT`), Mark 1 (rising diagonal `CUT`), Mark 2 (lateral `CUT`) — each renders a glowing directional slash chevron in world space and pops with a counter flare on `<= 49 deg` stroke.
    - Mark 3 renders nested teal-gold inward `THRUST` arches; player thrusts `>= 9.5 cm` axially (`+COUNTER THRUST` -> `+COUNTER FINISH`), surging combo to `5x` and charging **Relic Surge** toward `100%`.
- **`6.2s – 9.2s` — Batman: Arkham Shadow Dual-Counter & Instant `>= 5x` Takedown**:
  - `FlankerL` (`Ink Orderly`) and `FlankerR` (`Brass Kiru`) launch a synchronized **Dual-Counter** (`Vertical` + `Horizontal` amber rails).
  - Player spreads both blades to lock both rails simultaneously (`+DUAL COUNTER`, `+2` combo, bilateral `parry_clang` haptics).
  - With `freeflow_combo >= 5` (`TAKEDOWN READY` banner pulsing), player clicks thumbstick + deliberate strike on `FlankerL` -> instant lethal **`+TAKEDOWN`** (`limb_sever` bilateral haptics, `85 ms` hitstop).
- **`9.2s – 11.8s` — Relic Surge (`A+B`) & Physical Playspace Dodge (`>= 16 cm` Teal Clearance + Crouch)**:
  - Relic Surge hits `100%`; player presses `A+B` -> **`+RELIC SURGE`** golden-teal shockwave blasts the 2-metre square (`rune_complete` on both hands).
  - `Lead` launches a `Tackle` (crimson floor chevrons). Player physically leans `22 cm` right into **teal clearance** (`+TEAL CLEARANCE` -> `+DODGE EVADE`, `0` HP damage), then crouches to `1.04 m` under a high sweep.
- **`11.8s – 15.0s` — Strict 2H 3-Mode Polearm Showcase (`sunken_abbot` & `mourning_oar`)**:
  - Player equips `sunken_abbot` (`brace_snap` haptic): executes Mode 1 braced fluid cut, then Mode 2 overhead horizontal `PolearmSpin` revolution -> **`0.0 HP / GUARD SHATTER`** badge explicitly displayed.
  - Swaps to `mourning_oar`: Mode 3 front pinwheel `PolearmSpin::shield` intercepts an incoming bolt from `FlankerR` (`+SPIN DEFLECT`, `0 HP / 0 GUARD` to enemies).
- **`15.0s – 17.5s` — Pistol `A/X` Ammo Cycle, `B/Y` Cylinder Latch & Bolt-Catch Free Riposte (`condemned_visage`)**:
  - Player cycles ammo via `X` (`Plain -> Heavy -> Aether`), opens 4-round cylinder via `Y` (preserving loaded rounds), loads 1 round, closes via `Y`.
  - Catches `FlankerR`'s marked `Aether` bolt (`+BOLT CATCH`, `+1` chambered) and fires **Free Riposte** (`0` cylinder rounds consumed).
- **`17.5s – 20.0s` — Foregrip-Braced Lever Rifle + `Trigger`-Held `RifleLeverGesture` + Release Gate (`comet_brood`)**:
  - Player braces `comet_brood` (`Grip` both hands), fires shot #1, holds `Trigger` while stroking down-and-back (`+LEVER SNAP` haptic + amber lever arc), shows `RELEASE GATE` lock -> releases `Trigger` (gate turns green) -> pulls fresh `Trigger` for the final finishing shot.

---

## 5. HUD, Amber Guard-Rail, Signed Counter & STAGE Radar Overlay Spec

1. **3D Diegetic Amber `BLOCK` Rail Ribbon**:
   - Projected in world space in front of any attacking resident along `sim.railAxisWorld(r)`.
   - Amber (`> 42 deg`) -> bright gold + `HOLD` lock brackets (`<= 42 deg`, `rail_lock`) -> white-gold flash + `PARRY` burst on impact.
   - Dual-Counter links both rails with a pulsing twin-arc connector and `DUAL COUNTER` banner.
2. **3D Signed Counter `CUT` Marks & Nested `THRUST` Arches**:
   - `CounterMarkKind::Cut`: glowing directional arrow + signed wedge (`<= 49 deg` arc) centered on the staggered enemy with a countdown ring (`mark_timer_s`).
   - `CounterMarkKind::Thrust`: 3 concentric nested depth arches receding toward the enemy weak point (`>= 9.5 cm` axial thrust cue).
3. **Top-Center Freeflow Combo, Takedown & Relic Surge Bar**:
   - Large `COMBO xN` counter (pulses crimson-gold with `TAKEDOWN READY` when `freeflow_combo >= 5`), flanked by the `RELIC SURGE [0..100%]` bar (`A+B / X+Y UNLEASH` flash at `100%`) and 3 resident bearing pips (`L-FLANK -58°`, `LEAD 0°`, `R-FLANK +58°`).
4. **Bottom-Left Real STAGE Playspace Radar (`clearWalkingRoom`)**:
   - Top-down `3.2 m x 3.2 m` STAGE rectangle, `clear_room` safe box, neutral dodge anchor crosshair, live player HMD dot + facing cone, lateral lean bar turning **teal** at `>= 16 cm`, and physical crouch indicator (`<= 1.15 m`).
5. **Bottom-Right Quest 3 Touch Plus Telemetry & Weapon Strip**:
   - Left/Right Touch Plus icons (`Trigger`/`Grip` bars, `A/X` ammo badge `P H C B A`, `B/Y` latch/holster badge, `Optical / IMU` tracking indicator, LRA haptic pulse rings) + active `kRoster24` weapon name, cylinder/magazine pips, and `RELEASE GATE` indicator for Lever Rifles.

---

## 6. Build, Render & Verification Commands

```bash
# 1. Verify C++20 simulation unit tests (0 warnings)
c++ -std=c++20 -O2 -Wall -Wextra -Werror \
    -I native -I /home/blux/de-xr/Iron-Soldier-XR/include \
    prototypes/combat_iterations/07_arkham_fall_crawler/check_sim.cpp \
    -o /tmp/check_iter07 && /tmp/check_iter07

# 2. Build native video renderer (once render_demo_native.cpp is authored)
g++ -std=c++20 -O3 -Wall -Wextra \
    -I native -I /home/blux/de-xr/Iron-Soldier-XR/include \
    prototypes/combat_iterations/07_arkham_fall_crawler/render_demo_native.cpp \
    -o /tmp/render_iter07_demo

# 3. Render 20.0s (600 frames) 1280x720@30fps MP4 with Nocte Tacita audio
/tmp/render_iter07_demo | ffmpeg -y \
    -f rawvideo -pix_fmt rgb24 -s 1280x720 -r 30 -i pipe:0 \
    -i audio/rhythm/a92ed4c9-2d86-4679-a5c9-7db4556a3a1e.wav \
    -map 0:v:0 -map 1:a:0 \
    -c:v libx264 -pix_fmt yuv420p -crf 20 -movflags +faststart \
    -c:a aac -b:a 160k -shortest \
    prototypes/combat_iterations/07_arkham_fall_crawler/demo_preview.mp4

# 4. Generate 3x2 contact sheet & verify streams with ffprobe
python3 prototypes/combat_iterations/07_arkham_fall_crawler/render_demo.py --sheet-only
ffprobe -v error \
    -show_entries format=duration,size:stream=codec_type,codec_name,width,height,r_frame_rate,pix_fmt,sample_rate,channels \
    -of json prototypes/combat_iterations/07_arkham_fall_crawler/demo_preview.mp4
```
