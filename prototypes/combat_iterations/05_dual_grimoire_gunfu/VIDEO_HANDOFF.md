# Video Rendering Handoff — Iteration 05: Arcane Gun-Fu & Elemental Alchemy

This document is a complete, self-contained specification for a separate video-rendering agent to build `render_demo_native.cpp` and `render_demo.py` inside `prototypes/combat_iterations/05_dual_grimoire_gunfu/`, producing `demo_preview.mp4` (`1280x720`, `30 fps`, `20.000 s` / `600` frames, H.264 `yuv420p` + muxed stereo AAC) and a `3x2` contact sheet `demo_frames.jpg`.

---

## 1. Pipeline Reference & Output Targets

Use the existing Iteration 01 software-rasterizer and Python orchestrator as the direct architectural template:
- **C++20 Native Rasterizer Template**: `prototypes/combat_iterations/01_blood_and_brass_v2/render_demo_native.cpp` (loads MD3 meshes + TGA skins, steps the real C++20 simulation every frame, rasterizes 3D scene + HUD/radar/VFX to `1280x720` RGB24 on `stdout`).
- **Python Orchestrator Template**: `prototypes/combat_iterations/01_blood_and_brass_v2/render_demo.py` (compiles native binary, pipes `600` raw RGB24 frames into `ffmpeg` with audio muxing, builds `3x2` contact sheet `demo_frames.jpg` with timestamp badges, and runs `ffprobe`).
- **Audio Track (*Nocte Tacita*)**: `audio/rhythm/a92ed4c9-2d86-4679-a5c9-7db4556a3a1e.wav`
- **Target Outputs**:
  - `prototypes/combat_iterations/05_dual_grimoire_gunfu/render_demo_native.cpp`
  - `prototypes/combat_iterations/05_dual_grimoire_gunfu/render_demo.py`
  - `prototypes/combat_iterations/05_dual_grimoire_gunfu/demo_preview.mp4`
  - `prototypes/combat_iterations/05_dual_grimoire_gunfu/demo_frames.jpg`

---

## 2. Exact C++20 Simulation API (`sim.hpp`)

Include `prototypes/combat_iterations/05_dual_grimoire_gunfu/sim.hpp` (which transitively includes `../quest3_controls.hpp` and `../roster_24.hpp`).

```cpp
#include "prototypes/combat_iterations/05_dual_grimoire_gunfu/sim.hpp"
using namespace vesper::vr::dual_grimoire_gunfu;
```

### Core Initialization & Per-Frame Calls
1. **Playspace Setup (`clearWalkingRoom`)**:
   ```cpp
   DualGrimoireGunFuSim sim;
   PhysicalRoom room{};
   room.floor = {{-1.8f, 0.f, -1.8f}, {1.8f, 0.f, -1.8f}, {1.8f, 0.f, 1.8f}, {-1.8f, 0.f, 1.8f}};
   dungeon::Playspace stage{3.2f, 3.2f};
   sim.configurePlayspace(room, stage, iron::Vec3{0.0f, 1.66f, 0.35f});
   sim.setNeutralAnchor({0.0f, 1.66f, 0.35f}, 0.0f);
   ```
   - `sim.ward_circle` is automatically anchored at the player's physical feet (`center_xz = {0.0, 0.0, 0.35}`, `radius_m = 0.42f`).
2. **Enemy & Bolt Spawning**:
   - `sim.addEnemy(Enemy{id, archetype, pos, hp, max_hp, guard, max_guard});`
   - `sim.spawnBolt(EnemyBolt{id, pos, pos, vel, radius, damage, true, true, false, vesper::Ammo::Aether});`
3. **Weapon & Holster Configuration**:
   - `sim.equipWeapon(hands::Side::Right, widx);` / `sim.equipWeapon(hands::Side::Left, -1);`
   - `sim.q3.setHolsterWeapon(Q3HolsterSlot::LeftHip, 12);` (`baroness_glass`)
   - `sim.q3.setHolsterWeapon(Q3HolsterSlot::RightHip, 0);` (`hourhand_rapier`)
   - `sim.q3.setHolsterWeapon(Q3HolsterSlot::ChestLeft, 8);` (`mourning_oar`)
   - `sim.q3.setHolsterWeapon(Q3HolsterSlot::ChestRight, 21);` (`dolmen_oracle`)
4. **Per-Frame Stepping** (step at `1/60 s` — 2 substeps per `30 fps` video frame — so `PolearmSpin`, `RifleLeverGesture`, and 3D `RuneTracer` have crisp sub-frame sampling):
   ```cpp
   sim.step(1.f / 60.f, head_stage_pose, left_touch_input, right_touch_input);
   ```
   - Drive `TouchPlusInput` (`pose`, `trigger`, `grip`, `btn_primary` for `A`/`X` ammo cycle, `btn_secondary` for `B`/`Y` quick-holster).
5. **State Readout for Rendering & HUD**:
   - **3D Rune Trail**: `sim.rune_tracer.active`, `sim.rune_tracer.points` (world-space 3D polyline), `sim.rune_tracer.recognized` (`RuneElement`).
   - **Floor Ward Circle**: `sim.ward_circle.center_xz`, `sim.ward_circle.radius_m`, `sim.ward_circle.player_inside`, `sim.ward_circle.runeSpeedMult()`, `sim.ward_circle.resonanceMult()`.
   - **Active Imbue**: `sim.imbues[widx].active()`, `sim.imbues[widx].element`, `sim.imbues[widx].charges`, `weaponAlchemyProfile(widx).synergy_tag`.
   - **Ammo & Cylinders**: `sim.active_ammo` (`vesper::loadType(sim.active_ammo)`), `sim.pistols[widx].chambers`, `sim.pistols[widx].free_riposte_ready`, `sim.rifles[widx].chambered`, `sim.rifles[widx].magazine`.
   - **Haptics & Events**: `sim.q3.haptics.drain()` (`rune_stroke`, `rune_complete`, `weapon_imbue`, `alchemy_nova`, `alchemy_chain`, `alchemy_shatter`, `alchemy_siphon`, `parry_clang`, `lever_snap`, `cylinder_click`, `holster_swap`), `sim.events`, `sim.metrics`.

---

## 3. Exact 3D Assets (PSX MD3 Enemies & `kRoster24` MD3 Weapons)

### PSX MD3 Enemies (Base: `prototypes/cc0_enemy_roster_psx`)
| Enemy ID | Archetype | MD3 Model Path | Skin TGA Path | Stage Position |
|---|---|---|---|---|
| `1` | `ward_husk` | `prototypes/cc0_enemy_roster_psx/models/ward_husk.md3` | `skins/ward_husk_ccb3a6d39d14.tga` | `{ 0.0f, 0.0f, -2.0f}` |
| `2` | `scythe_warden` | `prototypes/cc0_enemy_roster_psx/models/scythe_warden.md3` | `skins/scythe_warden_9c7208163403.tga` | `{ 1.25f, 0.0f, -2.25f}` |
| `3` | `theatre_butcher` | `prototypes/cc0_enemy_roster_psx/models/theatre_butcher.md3` | `skins/theatre_butcher_a8e4372f2773.tga` | `{-1.35f, 0.0f, -2.35f}` |

### Showcase `kRoster24` CC0 Infirmary Relic Weapons
Base path: `prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic/`
Fallback skins: `skins/d219648097568bdc20d7.tga` (Swords), `skins/439ffc5338cfa9fcf8a1.tga` (Polearms, Pistols, Rifles).

| Roster Idx | `slot_id` | Class | MD3 Relative Path | Elemental Affinity (`kWeaponAlchemy24`) |
|---|---|---|---|---|
| `12` | `baroness_glass` | Pistol (6-rd) | `models/pistol/baroness_glass.md3` | `Ignis` + `Bile` (`knuckle_nova_six`) |
| `15` | `pilgrims_compass` | Pistol (5-rd) | `models/pistol/pilgrims_compass.md3` | `Fulmen` + `Aether` (`azimuth_rail_spark`) |
| `0` | `hourhand_rapier` | Sword (1H) | `models/sword/hourhand_rapier.md3` | `Ignis` + `Bile` (`cauterize_thrust`) |
| `4` | `twilight_shear` | Sword (1H) | `models/sword/twilight_shear.md3` | `Sanguis` + `Cinder` (`serrated_ichor`) |
| `8` | `mourning_oar` | Polearm (2H) | `models/polearm/mourning_oar.md3` | `Vespera` + `Heavy` (`stasis_gyre`) |
| `21` | `dolmen_oracle` | Lever Rifle (2H) | `models/rifle/dolmen_oracle.md3` | `Fulmen` + `Aether` (`oracle_arc_rail`) |

---

## 4. 20-Second Beat-by-Beat Choreography (`0.0s .. 20.0s`, 600 Frames)

| Time Window | Frames | Action & Real Sim Inputs | Visual & HUD Highlights |
|---|---|---|---|
| **`0.0s – 3.0s`** | `0..89` | **Bile Prime + Free-Hand `Ignis` → `+CORROSIVE NOVA`**. Standing inside the glowing cyan-gold **STAGE Floor Ward Circle** (`+25%` speed & resonance), Right hand fires `baroness_glass` (`Bile`), Left free hand holds `Trigger` and traces an upward `Ignis` flame spire, releasing to cast. | Glowing amber-orange 3D `Ignis` ribbon trail in mid-air; `rune_stroke` + `rune_complete` haptic flashes; emerald-amber **Corrosive Nova** ring splashing `ward_husk` and `scythe_warden` (`t=2.0s` contact-sheet tile #1). |
| **`3.0s – 6.2s`** | `90..185` | **`A`/`X` Ammo Cycle → `Aether` + Free-Hand `Fulmen` → `+CHAIN LIGHTNING`**. Press `btn_primary` (`A`) to cycle to `Aether` (`cylinder_click`), fire `pilgrims_compass`, trace a 3-turn zig-zag `Fulmen` lightning bolt with Left free hand, release to detonate. | Electric violet-white 3D zig-zag `Fulmen` trail; jagged lightning arcs chaining across all 3 PSX enemies; HUD banner `+CHAIN LIGHTNING (WARD 1.25x)` (`t=5.2s` tile #2). |
| **`6.2s – 9.4s`** | `186..281` | **Free-Hand `Vespera` Weapon Imbue + `Heavy` → `+STASIS SHATTER`**. Press `A` to cycle to `Heavy`, trace horizontal `Vespera` bar near Right hand (`<= 0.32 m`) to trigger **`+WEAPON IMBUE`**, then fire `Heavy` imbued shot into `theatre_butcher`. | Frost-blue horizontal `Vespera` rune snaps onto weapon barrel (`IMBUE: VESPERA [4]`); crystalline shatter burst + `1.8s` stasis freeze on `theatre_butcher` (`t=8.4s` tile #3). |
| **`9.4s – 12.6s`** | `282..377` | **Physical Step-Out / Crouch `+EVADE` + Free-Hand `Sanguis` → `+ICHOR SIPHON`**. `scythe_warden` launches a melee tell; player physically sidesteps out of the Ward Circle (`x = +0.58 m`) and crouches (`y = 1.05 m`) for `+EVADE` (`0` dmg), then steps back inside and traces a closed crimson `Sanguis` loop with Left hand while parrying a follow-up with `twilight_shear`. | STAGE radar shows player dot stepping outside the Floor Ward ring (`EVADE!`) then returning (`WARD ACTIVE 1.25x`); glowing crimson `Sanguis` ring + blood siphon stream healing player HP (`t=11.6s` tile #4). |
| **`12.6s – 16.0s`** | `378..479` | **`B`/`Y` Quick-Holster → 2H Polearm (`mourning_oar`) 3-Mode Showcase**. Press `btn_secondary` (`B`) at `ChestLeft` tracked sling to draw `mourning_oar`, engage 2H brace (`brace_snap`), perform front pinwheel `PolearmSpin::shield` deflecting an incoming enemy bolt (`+SPIN DEFLECT`), then broad overhead guard sweep (`0.0 HP DMG` + guard shatter). | Quest 3 chest sling highlight (`HOLSTER SWAP`); spinning cyan-brass pinwheel shield disk deflecting projectile; overhead sweep shockwave with explicit `0.0 HP / GUARD SHATTER` callout (`t=14.8s` tile #5). |
| **`16.0s – 20.0s`** | `480..599` | **`B`/`Y` Quick-Holster → 2H Lever Rifle (`dolmen_oracle`) + Trigger-Held `RifleLeverGesture` Finisher**. Draw `dolmen_oracle` from `ChestRight`, brace foregrip (`Grip`), fire `Aether` rail shot into `Fulmen`-primed `theatre_butcher` (`+CHAIN LIGHTNING` finisher), hold `Trigger` to pump manual `RifleLeverGesture` (`+LEVER SNAP`), release trigger, fire final shot. | Side-port ammo glyphs (`A A A`), crisp downward-and-back lever stroke animation, `+LEVER SNAP` haptic badge, final alchemy kill flash & summary telemetry (`t=18.0s` tile #6). |

---

## 5. HUD, 3D Rune Trail & Radar Overlay Specification

1. **3D World-Space Floor Ward Circle**: Render a luminous concentric rune ring on the ossuary floor (`y = 0.02 m`) centered at `sim.ward_circle.center_xz` with `radius = 0.42 m` — bright cyan-gold (`#4CE6D8` / `#F2C94C`) when `player_inside == true`, muted slate (`#4A5568`) when stepped out.
2. **3D Free-Hand Rune Ribbon Trail**: Render `sim.rune_tracer.points` as a glowing 3D segmented ribbon with element color (`Ignis` `#FF6B2B`, `Vespera` `#5EC8FF`, `Fulmen` `#C06CFF`, `Sanguis` `#E62E4D`) and bright node sparks on each `rune_stroke` tick.
3. **Top-Left Combat & Alchemy HUD**:
   - Player HP bar (`0..100`) + active `vesper::Ammo` badge (`[B] BILE`, `[A] AETHER`, `[H] HEAVY`, `[C] CINDER`, `[P] PLAIN` using `vesper::loadType(ammo).colour`).
   - Active weapon label + `kWeaponAlchemy24` synergy tag + active `WeaponImbue` element & charge pips (`[4/4]`).
4. **Top-Right STAGE Playspace & Ward Radar (`168x168 px`)**:
   - Draws `clear_room` rectangle, Floor Ward Circle (`0.42 m` ring), live player foot dot + facing chevron, head height (`1.66m` / `CROUCH 1.05m`), and `WARD +25%` / `EVADE!` status pill.
5. **Bottom-Center Touch Plus Telemetry & Event Feed**:
   - Live Left/Right Touch Plus indicators (`L-TRIG RUNE`, `R-GRIP`, `A/X AMMO`, `B/Y SLING`, `OPTICAL TRACKING`) + flashing LRA haptic pills (`rune_stroke`, `rune_complete`, `alchemy_nova`, `lever_snap`, `holster_swap`).

---

## 6. Exact Verification Commands

```bash
# 1. Compile native C++20 demo renderer (0 warnings)
g++ -std=c++20 -O3 -Wall -Wextra \
    -I native -I /home/blux/de-xr/Iron-Soldier-XR/include \
    prototypes/combat_iterations/05_dual_grimoire_gunfu/render_demo_native.cpp \
    -o /tmp/render_iter05_demo

# 2. Render 20.0s MP4 + 3x2 contact sheet via render_demo.py
python3 prototypes/combat_iterations/05_dual_grimoire_gunfu/render_demo.py

# 3. Verify MP4 stream specs with ffprobe
ffprobe -v error \
    -show_entries format=duration,size:stream=codec_type,codec_name,width,height,r_frame_rate,pix_fmt,sample_rate,channels \
    -of json prototypes/combat_iterations/05_dual_grimoire_gunfu/demo_preview.mp4

# 4. Verify 6 contact-sheet timestamps (2.0, 5.2, 8.4, 11.6, 14.8, 18.0 s) & file exists
ls -lh prototypes/combat_iterations/05_dual_grimoire_gunfu/demo_preview.mp4 \
       prototypes/combat_iterations/05_dual_grimoire_gunfu/demo_frames.jpg
```
