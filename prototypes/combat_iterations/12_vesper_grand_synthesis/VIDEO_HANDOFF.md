# Video Rendering Handoff — Iteration 12: Vesper Grand Synthesis

This document is a **complete, self-contained specification** for a separate video-rendering agent to build `render_demo_native.cpp` and `render_demo.py` inside `prototypes/combat_iterations/12_vesper_grand_synthesis/`, producing:
- `prototypes/combat_iterations/12_vesper_grand_synthesis/demo_preview.mp4` (`1280x720`, `30 fps`, `20.0 s` / `600` frames, `libx264` `yuv420p`, muxed stereo AAC audio)
- `prototypes/combat_iterations/12_vesper_grand_synthesis/demo_frames.jpg` (`3x2` contact sheet at `t = 2.0, 5.2, 8.4, 11.6, 14.8, 18.0 s`)

---

## 1. Reference Renderer Architecture

Mirror the proven software-rasterized MD3 + real-sim pipeline in:
- [01_blood_and_brass_v2/render_demo_native.cpp](../01_blood_and_brass_v2/render_demo_native.cpp) — C++20 native software rasterizer (`loadMD3`, Z-buffered triangle rasterizer, perspective camera driven by HMD pose, 3D weapon & enemy meshes, diegetic overlays, raw `1280x720` RGB24 stdout stream)
- [01_blood_and_brass_v2/render_demo.py](../01_blood_and_brass_v2/render_demo.py) — compiles native binary, pipes `600` raw RGB24 frames into `ffmpeg` with *Nocte Tacita* audio, builds `3x2` contact sheet `demo_frames.jpg`, and prints `ffprobe` JSON summary.

**Audio Track (*Nocte Tacita*)**:
- `audio/rhythm/a92ed4c9-2d86-4679-a5c9-7db4556a3a1e.wav`

---

## 2. Exact C++20 Simulation API (`sim.hpp`)

Include `prototypes/combat_iterations/12_vesper_grand_synthesis/sim.hpp` (pulls in `../quest3_controls.hpp` and `../roster_24.hpp`).
Namespace: `vesper::vr::combat_iter::iter12` (with `vesper::vr::combat_iter::quest3` and `vesper::vr::combat_iter`).

### Initialization
```cpp
GrandSynthesisSim sim;
vesper::vr::PhysicalRoom room{};
room.floor = {{-2.0f, 0.f, -2.0f}, {2.0f, 0.f, -2.0f}, {2.0f, 0.f, 2.0f}, {-2.0f, 0.f, 2.0f}};
vesper::dungeon::Playspace stage{3.2f, 3.2f};
sim.reset(room, stage, iron::Vec3{0.0f, 1.66f, 0.0f}, 0.12f);
```

### Core Per-Frame Drive (sub-stepped at `dt = 1.0f / 90.0f`, 3 sim sub-steps per `30 fps` video frame)
- `sim.equipWeapon(vesper::hands::Side side, int weapon_index)` — equips any `0..23` weapon from `kRoster24`, or `-1` for an empty Rune-casting hand.
- `sim.startGuardRailAttack(ResidentSlot slot, GuardRailType rail, float telegraph_s, float damage, bool high_sweep = false)`
- `sim.spawnVolleyBolt(ResidentSlot source, iron::Vec3 target_pos, float speed_mps, vesper::Ammo ammo, bool catchable)`
- `sim.loadPistolRound(vesper::hands::Side side)` / `sim.loadRifleRound(vesper::hands::Side side)`
- `sim.step(dt, raw_head_stage_pose, left_touch_input, right_touch_input)`
- `sim.stepWithStagePose(dt, next_stage_pose, raw_head_stage_pose, left_touch_input, right_touch_input)`

### State Readbacks for Rendering & Overlays
- **Camera / Head & Playspace**:
  - `sim.locomotion.headWorldPos()`, `sim.q3.rig.head.q`, `sim.head_yaw_rad`
  - `sim.locomotion.clear_room`, `sim.locomotion.head_stage_pos`, `sim.locomotion.neutral_head_xz`, `sim.locomotion.lateral_displacement_m`, `sim.locomotion.dodge_lean_active`, `sim.locomotion.crouched`
- **Hands, Tracking & Holsters**:
  - `sim.q3.left()`, `sim.q3.right()`, `sim.q3.twoHandedBraced()`, `sim.q3.trackingStatus(side)`
  - `sim.q3.holsterWorldPos(Q3HolsterSlot)` (`LeftHip`, `RightHip`, `ChestLeft`, `ChestRight`)
  - `sim.selected_ammo` (`vesper::Ammo`: `Plain`, `Heavy`, `Cinder`, `Bile`, `Aether`)
- **3 Dungeon Residents**: `sim.residents[0]` (`Lead`), `sim.residents[1]` (`FlankerL`), `sim.residents[2]` (`FlankerR`):
  - `r.pos`, `r.bearing_deg`, `r.hp / r.max_hp`, `r.guard / r.max_guard`, `r.alive`, `r.guard_broken`, `r.focus_exposed`
  - `r.active_attack`, `r.high_sweep`, `r.rail_type`, `r.rail_hold`, `r.last_rail_angle_deg`, `r.timeToImpactS()`
  - `sim.railAxisWorld(r)` — exact 3D unit vector for the amber `BLOCK` rail ribbon
  - `r.weak_point` (`open`, `world_pos`, `radius_m`, `anatomy`, `timer_s`, `opened_by_guard_break`, `opened_by_focus`)
- **Blood-is-Fuel, Flow Rank, Focus Window & Runes**:
  - `sim.player_hp / sim.player_max_hp`, `sim.ichor_healed_total`, `sim.ichor_heal_events`
  - `sim.flow_rank` (`D..SSS`), `flowRankName(sim.flow_rank)`, `sim.flow_score`, `sim.arsenal_switch_primed`, `sim.arsenal_switch_count`
  - `sim.focusWindowActive()`, `sim.timeScale()` (`0.30f` during Focus Window, `1.0f` normal), `sim.focus_timer_s`, `sim.hitstop_s`
  - `sim.runes[0..1]` (`tracing`, `last_cast`, `path_len_m`), `sim.ignis_casts`, `sim.vespera_casts`
- **Firearms, Polearm Spin & Projectiles**:
  - `sim.pistols[0..1]` (`capacity`, `loadedCount()`, `cylinder_open`, `free_riposte_ready`, `chambers`)
  - `sim.rifles[0..1]` (`capacity`, `totalRounds()`, `chambered`, `magazine`, `release_gate_locked`, `lever_gesture.progress()`)
  - `sim.polearm_spin.shield`, `sim.polearm_spin.center`, `sim.polearm_spin.shieldRadius`
  - `sim.projectiles` (`pos`, `active`, `marked_catchable`, `deflected_by_spin`, `caught_by_pistol`, `evaded_by_focus`)
- **Haptics & Combat Banner Events**:
  - `sim.q3.haptics.pending()` / `drain()` (`rail_lock`, `parry_clang`, `focus_window`, `rune_complete`, `limb_sever`, `lever_snap`, `cylinder_click`, `brace_snap`, `holster_swap`)
  - `sim.events` — drive center-top combat callout banner.

---

## 3. Verified Real PSX MD3 Enemies & `kRoster24` MD3 Weapons

### 3.1 Enemy Models (Base: `prototypes/cc0_enemy_roster_psx`)
All paths verified on disk:

| Resident Slot | Bearing / Pos | MD3 Path | Skin Path | WeakPoint Anatomy |
|---|---|---|---|---|
| `ResidentSlot::Lead` (0) | `0 deg` / `(0.00, 0.0, -1.90)` | `models/ossuary_sovereign.md3` | `skins/ossuary_sovereig_50b179e34f51.tga` | `sternum_pendulum` |
| `ResidentSlot::FlankerL` (1) | `-54 deg` / `(-1.55, 0.0, -1.10)` | `models/scythe_warden.md3` | `skins/scythe_warden_9c7208163403.tga` | `cervical_hinge` |
| `ResidentSlot::FlankerR` (2) | `+54 deg` / `(1.55, 0.0, -1.10)` | `models/reliquary_seraph.md3` | `skins/reliquary_seraph_a49b24deb78e.tga` | `rib_casket` |

### 3.2 Featured `kRoster24` Weapons (Base: `prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic`)
Verified fallback skins: `skins/d219648097568bdc20d7.tga` (Sword), `skins/439ffc5338cfa9fcf8a1.tga` (Polearm/Pistol/Rifle).

| Roster Idx | Slot ID | Class | Model Path | Featured Beat |
|---|---|---|---|---|
| `0` | `hourhand_rapier` | Sword | `models/sword/hourhand_rapier.md3` | Amber `BLOCK` Rail (`<= 42 deg`) -> Perfect Parry (`<= 110 ms`) -> Axial Thrust (`>= 9.5 cm`) Weak-Point Finisher |
| `14` | `condemned_visage` | Pistol (4-rd) | `models/pistol/condemned_visage.md3` | `A/X` 5-Ammo Cycle, `B/Y` Round-Preserving Cylinder Latch & Bolt-Catch `0`-Cost Ivory Riposte Finisher |
| `10` | `sunken_abbot` | Polearm | `models/polearm/sunken_abbot.md3` | Strict 2H Braced Mode 1 Fluid Cut Finisher & Mode 2 `0.0 HP` Overhead Guard-Shatter Sweep |
| `8` | `mourning_oar` | Polearm | `models/polearm/mourning_oar.md3` | Strict 2H Braced Mode 3 Front Pinwheel `PolearmSpin::shield` Projectile Deflect |
| `23` | `triune_obelisk` | Rifle (5-rd) | `models/rifle/triune_obelisk.md3` | Foregrip-Braced Choir Lance Finisher + `Trigger`-Held Manual `RifleLeverGesture` + Strict Release Gate |

---

## 4. 20.0-Second Beat-by-Beat Choreography (`0.0s .. 20.0s`)

- **`0.0s – 3.2s` — Amber `BLOCK` Rail (`<= 42 deg`), Perfect Parry (`<= 110 ms`) & Sword Axial Thrust Finisher**:
  - Player starts at `(0, 1.66, 0)` facing `Lead` (`Ossuary Sovereign`, `1.90 m <= 2.4 m`) with `hourhand_rapier` (Right) and empty Left hand. Player HP starts at `72/100` to show Blood-is-Fuel ichor healing.
  - `Lead` telegraphs `GuardRailType::DiagonalLeft` (amber 3D `BLOCK` rail). Player snaps blade within `<= 42 deg` (`rail_lock`) at `~70 ms` before impact -> **`+PERFECT PARRY`** (`parry_clang`, `60 ms` hitstop, Guard Break, `sternum_pendulum` `WeakPoint` glows gold-crimson).
  - Player executes a deliberate axial thrust (`>= 9.5 cm`) into `sternum_pendulum` -> **`+WEAK-POINT FINISHER (SWORD THRUST)`** (`limb_sever`, `60 ms` hitstop) + **`+BLOOD ICHOR`** close-range heal (`72 -> 94 HP`).
- **`3.2s – 7.0s` — Tactical Focus Window (`0.30x` / `1.8 s`) via Sidestep & Crouch + Free-Hand 3D Runes (`Ignis` & `Vespera`)**:
  - `FlankerL` (`Scythe Warden`) launches a horizontal sweep. Within `100 ms` (`<= 140 ms`) of impact, player physically sidesteps `22 cm` right inside `clearWalkingRoom` -> **`+FOCUS WINDOW 0.30x`** (`1.8 s`, desaturated teal-amber time-dilation vignette, `cervical_hinge` `WeakPoint` exposed).
  - Inside `0.30x` Focus Window, player holds Left `Trigger` with empty hand and traces a rising vertical flame apex -> **`+RUNE IGNIS`** (`rune_complete` haptic, ember arc burns `FlankerL`), then traces a horizontal crescent -> **`+RUNE VESPERA`** (chilled ward pulse staggers `FlankerR`).
  - As Focus Window ends, `FlankerL` throws a high sweep; player physically crouches to `1.04 m` (`<= 1.15 m`) within `140 ms` -> second **`+FOCUS WINDOW 0.30x`** triggers!
- **`7.0s – 10.6s` — Chest/Hip Sling Swap (`+ARSENAL SWITCH`), Pistol Ammo/Cylinder & Ivory Riposte Finisher**:
  - Right hand reaches to `RightHip` optical holster and presses `B` -> draws `condemned_visage` (4-rd Pistol, `holster_swap` haptic, `+ARSENAL SWITCH` primed).
  - Player taps `A` to cycle `Plain -> Heavy -> Aether`, taps `B` away from holsters to open cylinder (preserving all loaded rounds), loads 1 `Aether` cartridge, closes via `B`.
  - `FlankerR` (`Reliquary Seraph`) fires a marked catchable `Aether` bolt; player intercepts it (`+BOLT CATCH (FREE RIPOSTE)`), then fires **`+IVORY RIPOSTE`** (`0` cylinder rounds consumed!) into `FlankerR`'s open `rib_casket` `WeakPoint` -> **`+ARSENAL SWITCH`**, Flow Rank climbs `B -> A -> S`.
- **`10.6s – 15.0s` — Strict 2H 3-Mode Polearm (`sunken_abbot` & `mourning_oar`)**:
  - Player sling-swaps `ChestLeft` (`B`) to `sunken_abbot` and braces both hands (`brace_snap` bilateral haptic):
    - **Mode 2 Overhead Guard Sweep**: full horizontal revolution -> **`0.0 HP / GUARD SHATTER`** badge breaks `Lead`'s recovered guard (`+ARSENAL SWITCH`, Flow Rank `S -> SS`).
    - **Mode 1 Braced Fluid Cut**: long diagonal stroke through `Lead`'s open `WeakPoint` -> **`+WEAK-POINT FINISHER (POLEARM CUT)`** + Blood-is-Fuel ichor splash.
  - Swaps to `mourning_oar`: **Mode 3 Front Pinwheel** (`PolearmSpin::shield` glowing translucent disc) intercepts an incoming `Cinder` bolt (`+SPIN DEFLECT`, `0 HP / 0 GUARD` to enemies).
- **`15.0s – 20.0s` — Foregrip-Braced Lever Rifle (`triune_obelisk`), `RifleLeverGesture`, Release Gate & `SSS` Choir Lance Finisher**:
  - Player sling-swaps `ChestRight` (`B`) to `triune_obelisk` (5-rd Rifle), braces foregrip (`brace_snap`), fires shot #1 (`chambered` becomes empty).
  - Keeping `Trigger` HELD, player strokes the primary hand down-and-back (`RifleLeverGesture`) -> **`+LEVER SNAP`** haptic + amber lever arc; HUD displays **`RELEASE GATE LOCKED`** (held trigger cannot fire).
  - Player releases `Trigger` (`RELEASE GATE CLEAR` turns green), aligns on `FlankerR`'s open `WeakPoint`, and pulls a fresh `Trigger` -> **`+WEAK-POINT FINISHER (CHOIR LANCE)`** + **`+ARSENAL SWITCH`** -> Flow Rank erupts to **`SSS`**!

---

## 5. HUD, Amber Guard-Rail, Focus Window, Flow Rank & STAGE Radar Overlay Spec

1. **3D Diegetic Amber `BLOCK` Rail Ribbon**:
   - Projected in world space along `sim.railAxisWorld(r)` in front of attacking residents.
   - Amber (`> 42 deg`) -> bright gold + `HOLD` brackets (`<= 42 deg`, `rail_lock`) -> white-gold flash + `PARRY` burst on `<= 110 ms` Perfect Parry.
2. **3D Anatomical `WeakPoint` Target & Rune Trace Ribbon**:
   - When `r.weak_point.open`, render a pulsing crimson-gold anatomical reticle at `r.weak_point.world_pos` labeled with `r.weak_point.anatomy` (`STERNUM PENDULUM` / `CERVICAL HINGE` / `RIB CASKET`).
   - While `sim.runes[side].tracing`, draw glowing 3D ink trail (ember-orange for rising `Ignis`, pale teal for horizontal `Vespera`).
3. **Focus Window (`0.30x`) Screen Vignette & Timer**:
   - When `sim.focusWindowActive()`, apply a crisp teal-gold radial edge vignette and top-center `FOCUS 0.30x [1.8s]` progress bar.
4. **Top-Right `D -> SSS` Flow Rank Badge & Blood-is-Fuel HP Bar**:
   - Large gothic rank emblem (`D / C / B / A / S / SS / SSS`) with live score bar and flashing **`+ARSENAL SWITCH`** callout on mid-fight sling swaps.
   - Player HP bar flashes crimson-gold with **`+ICHOR (<= 2.4m)`** droplets whenever `sim.ichor_heal_events` increments.
5. **Bottom-Left Real `STAGE` Playspace Radar (`clearWalkingRoom`)**:
   - Top-down `3.2 m x 3.2 m` STAGE rectangle, `clear_room` safe box, neutral dodge anchor crosshair, live HMD dot + facing cone, lateral sidestep gauge turning **teal** at `>= 16 cm`, and physical crouch badge (`<= 1.15 m`).
6. **Bottom-Right Quest 3 Touch Plus Telemetry & Weapon Strip**:
   - Left/Right Touch Plus status (`Trigger`/`Grip` bars, `A/X` ammo badge `P H C B A`, `B/Y` holster/cylinder badge, `Optical / IMU` tracking badge, LRA haptic pulse rings) + active `kRoster24` weapon name, cylinder/magazine pips, and `RELEASE GATE` lock/clear indicator for Lever Rifles.

---

## 6. Build, Render & Verification Commands

```bash
# 1. Verify C++20 simulation unit tests (0 warnings)
c++ -std=c++20 -O2 -Wall -Wextra -Werror \
    -I native -I /home/blux/de-xr/Iron-Soldier-XR/include \
    prototypes/combat_iterations/12_vesper_grand_synthesis/check_sim.cpp \
    -o /tmp/check_iter12 && /tmp/check_iter12

# 2. Build native video renderer (once render_demo_native.cpp is authored)
g++ -std=c++20 -O3 -Wall -Wextra \
    -I native -I /home/blux/de-xr/Iron-Soldier-XR/include \
    prototypes/combat_iterations/12_vesper_grand_synthesis/render_demo_native.cpp \
    -o /tmp/render_iter12_demo

# 3. Render 20.0s (600 frames) 1280x720@30fps MP4 with Nocte Tacita audio
/tmp/render_iter12_demo | ffmpeg -y \
    -f rawvideo -pix_fmt rgb24 -s 1280x720 -r 30 -i pipe:0 \
    -i audio/rhythm/a92ed4c9-2d86-4679-a5c9-7db4556a3a1e.wav \
    -map 0:v:0 -map 1:a:0 \
    -c:v libx264 -pix_fmt yuv420p -crf 20 -movflags +faststart \
    -c:a aac -b:a 160k -shortest \
    prototypes/combat_iterations/12_vesper_grand_synthesis/demo_preview.mp4

# 4. Generate 3x2 contact sheet & verify streams with ffprobe
python3 prototypes/combat_iterations/12_vesper_grand_synthesis/render_demo.py --sheet-only
ffprobe -v error \
    -show_entries format=duration,size:stream=codec_type,codec_name,width,height,r_frame_rate,pix_fmt,sample_rate,channels \
    -of json prototypes/combat_iterations/12_vesper_grand_synthesis/demo_preview.mp4
```
