# Video Render Handoff — Iteration 04: Surgical Ossuary (6DoF Anatomical Targeting & Limb Severing)

This document is a complete, self-contained specification for a separate video-rendering agent to build `render_demo_native.cpp` and `render_demo.py` inside `prototypes/combat_iterations/04_anatomical_dismemberment/`, producing:
- `prototypes/combat_iterations/04_anatomical_dismemberment/demo_preview.mp4` (`1280x720`, `30 fps`, `20.000 s` / `600` frames, H.264 `yuv420p` + muxed stereo AAC)
- `prototypes/combat_iterations/04_anatomical_dismemberment/demo_frames.jpg` (`3x2` contact sheet at `t = 2.0, 5.2, 8.4, 11.6, 14.8, 18.0 s`)

---

## 1. Reference Renderer Architecture

Follow the exact software-rasterizer + pipe-to-ffmpeg architecture established in Iteration 01:
- **Native Renderer Template**: `prototypes/combat_iterations/01_blood_and_brass_v2/render_demo_native.cpp`
  - Uses the embedded MD3 + TGA loader, depth-buffered software triangle rasterizer (`1280x720` RGB24 written to `stdout`), 3D first-person VR camera following `sim.playspace.headWorldPos()`, first-person held weapon rendering, enemy rendering, and bitmap HUD drawing.
- **Python Driver Template**: `prototypes/combat_iterations/01_blood_and_brass_v2/render_demo.py`
  - Compiles `render_demo_native.cpp` (`g++ -std=c++20 -O3 -Wall -Wextra -I native -I /home/blux/de-xr/Iron-Soldier-XR/include`), pipes raw RGB24 frames into `ffmpeg` muxed with the *Nocte Tacita* WAV, generates the `3x2` contact sheet `demo_frames.jpg`, and prints the `ffprobe` JSON summary.

---

## 2. Exact C++20 Simulation Class & API Calls

Include:
```cpp
#include "prototypes/combat_iterations/04_anatomical_dismemberment/sim.hpp"
using namespace vesper;
using namespace vesper::vr;
using namespace vesper::vr::anatomical_dismemberment;
```

### Core Class: `AnatomicalDismembermentSim`
1. **Initialization**:
   - `sim.configurePlayspace(room, stage, iron::Vec3{0.f, 1.66f, 0.25f})`
     where `room.floor = {{-2,0,-2}, {2,0,-2}, {2,0,2}, {-2,0,2}}` and `stage = {3.2f, 3.2f}`.
   - `sim.spawnEnemy(archetype, world_pos, facing_yaw, health)`
   - `sim.equipHand(hands::Side::Right, roster_index)` / `sim.equipHand(hands::Side::Left, roster_index)`
2. **Per-Frame Stepping** (step at `60 Hz` internal — two `1/60 s` substeps per `30 fps` rendered frame):
   - `sim.step(dt, head_stage_pose, left_touch_plus_input, right_touch_plus_input)`
     - `TouchPlusInput` fields: `.pose`, `.trigger`, `.grip`, `.btn_primary` (`A`/`X` ammo cycle), `.btn_secondary` (`B`/`Y` cylinder eject latch).
   - `sim.startEnemyTell(primary_weapon, windup_s, rail_dir, is_high_sweep, is_linear_thrust)`
   - `sim.spawnProjectile(origin, vel, radius_m, damage)`
   - `sim.loadPistolRound(side, ammo)` / `sim.loadRifleRound(ammo)`
3. **Live Readout for 3D Rendering & HUD Overlays**:
   - **Anatomical Zones** (`for (HitZone z : {HeadBell, WeaponArm, LegsStilts, CoreSeal})`):
     - World position: `sim.enemy.zoneWorldPos(z)`
     - Joint plane normal: `sim.enemy.zonePlaneNormalWorld(z)`
     - Integrity & status: `const auto& zs = sim.enemy.zone(z);` (`zs.integrity / zs.max_integrity`, `zs.severed`, `zs.bile_softened`, `zs.cauterized`, `zs.seam_revealed`, `zs.armor_plating`)
     - Enemy status: `sim.enemy.hp / sim.enemy.max_hp`, `sim.enemy.physiologyStage()`, `sim.enemy.primary_tell_disarmed`, `sim.enemy.legs_crippled`, `sim.enemy.grounded_coup_de_grace_open`, `sim.enemy.core_ruptured`, `sim.enemy.bell_shattered`, `sim.enemy.advance_speed_mps`, `sim.enemy.detached_parts`.
   - **Quest 3 Controls & Haptics**:
     - `sim.selected_ammo` (`ammoName(sim.selected_ammo)`)
     - `sim.pistol_state` (`.capacity`, `.loadedCount()`, `.cylinder_open`, `.chambers`)
     - `sim.rifle_state` (`.capacity`, `.isChambered()`, `.must_release_trigger`, `.magazine.size()`)
     - `sim.q3.twoHandedBraced()`, `sim.q3.haptics.drain()` (each `HapticCue` has `.hand`, `.amplitude`, `.duration_s`, `.frequency_hz`, `.tag`)
   - **Playspace & Events**:
     - `sim.playspace.head_stage_pos`, `sim.playspace.crouched`, `sim.playspace.dodge_lean_active`, `sim.isFlankingEnemy()`, `sim.playspace.clear_room`
     - `sim.drainEvents()` (each `CombatEvent` has `.tag`, `.zone`, `.weapon_index`, `.ammo`, `.hp_damage`, `.sever_damage`, `.triggered_sever`, `.triggered_rupture`, `.flank_bonus`, `.crouch_bonus`)
     - `sim.metrics` (`weaponsUsedCount()`, `fluid_drops_active`, `polearm_sweep_hp_damage`, etc.)

---

## 3. Exact Assets (PSX MD3 Enemies, `kRoster24` Weapons, Audio)

### PSX MD3 Enemies (`prototypes/cc0_enemy_roster_psx/`)
| Archetype | Model Path | Skin Path |
|---|---|---|
| `ward_husk` | `prototypes/cc0_enemy_roster_psx/models/ward_husk.md3` | `prototypes/cc0_enemy_roster_psx/skins/ward_husk_ccb3a6d39d14.tga` |
| `scythe_warden` | `prototypes/cc0_enemy_roster_psx/models/scythe_warden.md3` | `prototypes/cc0_enemy_roster_psx/skins/scythe_warden_9c7208163403.tga` |
| `theatre_butcher` | `prototypes/cc0_enemy_roster_psx/models/theatre_butcher.md3` | `prototypes/cc0_enemy_roster_psx/skins/theatre_butcher_a8e4372f2773.tga` |

### CC0 Infirmary Relic MD3 Weapons (`prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic/`)
Fallback skins: `skins/d219648097568bdc20d7.tga` (Swords) and `skins/439ffc5338cfa9fcf8a1.tga` (Polearms, Pistols, Rifles).

| `kRoster24` Index | `slot_id` | Class | Model Path (under set dir) | Demo Role |
|---|---|---|---|---|
| `2` | `pallid_moon` | Sword | `models/sword/pallid_moon.md3` | Flank cutting-plane `WeaponArm` disarm sever |
| `14` | `condemned_visage` | Pistol (4-rd) | `models/pistol/condemned_visage.md3` | `A/X` ammo cycle, `B/Y` cylinder latch, `Bile` + `Heavy` `HeadBell` shatter + `Cinder` |
| `4` | `twilight_shear` | Sword | `models/sword/twilight_shear.md3` | Crouch evade + `LegsStilts` hamstring cripple |
| `0` | `hourhand_rapier` | Sword | `models/sword/hourhand_rapier.md3` | Grounded axial thrust `+COUP DE GRACE` |
| `5` | `vestry_shard` | Sword | `models/sword/vestry_shard.md3` | Blade-plane physical `+PARRY` (`parry_clang`) |
| `15` | `pilgrims_compass` | Pistol (5-rd) | `models/pistol/pilgrims_compass.md3` | Off-hand Bolt-Catch Riposte (`0` ammo spent) |
| `10` | `sunken_abbot` | Polearm (2H) | `models/polearm/sunken_abbot.md3` | 2H fluid sever + around-body `0.0 HP` `+GUARD SHATTER` |
| `8` | `mourning_oar` | Polearm (2H) | `models/polearm/mourning_oar.md3` | 2H front pinwheel `+SPIN DEFLECT` (projectile-only) |
| `21` | `dolmen_oracle` | Rifle (4-rd) | `models/rifle/dolmen_oracle.md3` | Foregrip-braced `Aether` reveal, `Trigger`-held `+LEVER SNAP`, `+CORE RUPTURE` |

### Audio Track (*Nocte Tacita*)
- **Exact WAV Path**: `audio/rhythm/a92ed4c9-2d86-4679-a5c9-7db4556a3a1e.wav`

---

## 4. 20-Second Beat-by-Beat Choreography (`0.0s .. 20.0s`, 600 frames @ 30 fps)

| Time Window | Frames | Enemy & Active Weapon(s) | Physical 6DoF & Playspace Action | Visual & HUD Payoff |
|---|---|---|---|---|
| **0.0s – 3.2s** | `0..95` | `scythe_warden` (`z=-1.35`) vs. `pallid_moon` (`idx 2`) | Player physically steps right (`x: 0.0 -> +1.05 m`) inside `clearWalkingRoom` to flank (`>= 35°`). Enemy begins primary weapon tell. Deliberate diagonal cut aligns `<= 35°` with `WeaponArm` joint plane. | `+FLANK SEVER 1.5x` + `+DISARM SEVER`; `WeaponArm` detaches and falls to floor with arterial droplets (`<= 96`); enemy tell immediately cancels; `limb_sever` haptic flash; `Anatomy` widget stamps `WEAPON ARM: SEVERED`. |
| **3.2s – 6.4s** | `96..191` | `ward_husk` (`z=-1.55`) vs. `condemned_visage` (`idx 14`, 4-rd) | Press `A` (`btn_primary`) through `Bile -> Heavy -> Cinder`; press `B` (`btn_secondary`) to swing cylinder open (`cylinder_click`), preserve rounds, load & close. Fire `Bile` (softens plating), `Heavy` (shatters `HeadBell`), `Cinder` (ignites wound). | Cylinder HUD shows round-preserving chambers; `+BILE SOFTEN`, `+BELL SHATTER`, `+CINDER CAUTERIZE`; `HeadBell` cracks and sparks; `Anatomy` widget updates `HEAD BELL: SEVERED` + burn aura. |
| **6.4s – 9.6s** | `192..287` | `theatre_butcher` (`z=-1.20`) vs. `twilight_shear` (`idx 4`) + `hourhand_rapier` (`idx 0`) | Enemy launches high horizontal sweep. Player physically crouches (`head y: 1.66 -> 1.02 m <= 1.15 m`) to `+EVADE`, then delivers low horizontal cut to `LegsStilts`. Crippled enemy drops `0.55 m` (`advance_speed = 0.5x`). Holster-swap to `hourhand_rapier` and drive axial thrust into grounded core. | Radar displays `CROUCH (1.02m) -> LEGS TARGET`; `+HAMSTRING CRIPPLE` -> `+COUP DE GRACE` (`75 ms` hitstop, `limb_sever`); enemy collapses (`PhysiologyStage::Collapsed`). |
| **9.6s – 12.8s** | `288..383` | `ward_husk` (`z=-1.30`) vs. `vestry_shard` (`idx 5`, R) + `pilgrims_compass` (`idx 15`, L) | Align `vestry_shard` within `35°` of incoming vertical tell for `+PARRY` (`parry_clang`). Enemy fires bolt; left hand raises `pilgrims_compass` interception disk and triggers free `+BOLT RIPOSTE` without decrementing its 5-round cylinder. | Metallic spark burst on blade parry; golden interception ring catches bolt; `5/5` cylinder counter stays unchanged on riposte; `parry_clang` haptic indicator pulses on both hands. |
| **12.8s – 16.4s** | `384..491` | `scythe_warden` (`z=-1.50`) vs. `sunken_abbot` (`idx 10`) & `mourning_oar` (`idx 8`) | Engage 2H brace (`brace_snap`). Execute: (1) 2H fluid limb-sever cut, (2) 2H overhead/around-body sweep (`PolearmSpin` -> **`0.0 HP DMG`**, `+GUARD SHATTER` + stilt trip), (3) swap to `mourning_oar` and spin front pinwheel (`PolearmSpin::shield`) to deflect incoming bolt (`+SPIN DEFLECT`). | `2H BRACED` badge lights up; bold callout `SWEEP: 0.0 HP DMG / GUARD SHATTER`; spinning translucent shield disc intercepts projectile with `parry_clang` sparks. |
| **16.4s – 20.0s** | `492..599` | `theatre_butcher` (`z=-2.05`) vs. `dolmen_oracle` (`idx 21`, 4-rd) | Foregrip-brace (`Grip` both hands, `brace_snap`). Fire `Aether` round -> `+AETHER REVEAL` illuminates hidden glowing `CoreSeal` seam. Keep `Trigger` held while performing manual down-and-back `RifleLeverGesture` (`+LEVER SNAP`, `lever_snap`), release trigger to clear release gate, then fire piercing shot into `CoreSeal`. | Glowing cyan `CoreSeal` seam opens on enemy torso; `LEVER SNAP -> RELEASE GATE` HUD cue; final shot triggers `+CORE RUPTURE` (`75 ms` hitstop, `limb_sever`), enemy collapses beside detached parts. |

---

## 5. HUD, STAGE Radar & Anatomy-Diagram Overlay Spec

1. **Top-Right — Live 4-Zone Anatomy Diagram (`240x185 px`, dark translucent panel `#0B0C12` with tarnished brass `#B8924A` border)**:
   - Stylized vertical ossuary silhouette with 4 clickable/highlighted callout nodes linked to `sim.enemy.zone(z)`:
     - `HEAD BELL`: integrity bar (`#E0C068`), stamps `SHATTERED` when `bell_shattered`.
     - `WEAPON ARM`: integrity bar (`#D46A4C`), stamps `DISARMED` when `primary_tell_disarmed`.
     - `CORE SEAL`: integrity bar (`#5CC8D8`), shows `SEALED` (muted), `SOFTENED` (`#7ED957` on `Bile`), `SEAM REVEALED` (pulsing cyan on `Aether`), or `RUPTURED` (`#FF3B30`).
     - `LEGS STILTS`: integrity bar (`#C98E4A`), stamps `CRIPPLED 0.5x` when `legs_crippled`.
   - Footer line: `STAGE: <physiologyStageName>` + `FLUID: <drops>/96`.
2. **Top-Left — Quest 3 Touch Plus & Weapon Telemetry (`320x130 px`)**:
   - Title: `ITER 04: SURGICAL OSSUARY (Q3 6DoF)`
   - Active weapon label, class, reach (`length_m`), and `2H BRACED` / `1H` badge.
   - `A/X AMMO`: color-coded pill (`PLAIN` grey, `HEAVY` brass, `CINDER` amber, `BILE` green, `AETHER` cyan).
   - `B/Y CYLINDER` (for pistols: circular chamber dots showing loaded ammo colors + `OPEN`/`CLOSED`) or `LEVER / RELEASE GATE` status (for rifles).
   - Live **Touch Plus Haptic Strip**: flashes tag (`LIMB_SEVER`, `PARRY_CLANG`, `BRACE_SNAP`, `LEVER_SNAP`, `CYLINDER_CLICK`) with L/R indicator for `0.35 s` whenever `q3.haptics.drain()` yields a cue.
3. **Bottom-Left — `STAGE PLAYSPACE RADAR` (`175x175 px`)**:
   - Draws `clear_room` rectangle (`3.2m x 3.2m`), player XZ dot + HMD forward cone, enemy XZ dot + enemy forward cone + shaded `>= 35°` flank zones (lights up gold when `sim.isFlankingEnemy()` -> `+FLANK SEVER 1.5x`).
   - Height readout below radar: `HMD Y: 1.66m` (turns cyan `CROUCH 1.02m -> LEGS` when `playspace.crouched`).
4. **Center-Bottom — Event Banner & 3D World Overlays**:
   - Floating callouts from `sim.drainEvents()` (`+DISARM SEVER`, `+HAMSTRING CRIPPLE`, `+CORE RUPTURE`, `+FLANK SEVER`, `+GUARD SHATTER (0 HP)`, `+LEVER SNAP`).
   - 3D world-space cutting-plane guide arc around the targeted hit zone when melee hand is swinging, plus glowing cyan seam overlay on `CoreSeal` after `Aether` hit.

---

## 6. Exact Build, Render & Verification Commands

```bash
# 1. Render 20.0s 1280x720@30fps MP4 + 3x2 contact sheet (from repo root)
python3 prototypes/combat_iterations/04_anatomical_dismemberment/render_demo.py

# 2. Manual compile + ffmpeg pipe equivalent
g++ -std=c++20 -O3 -Wall -Wextra \
  -I native -I /home/blux/de-xr/Iron-Soldier-XR/include \
  prototypes/combat_iterations/04_anatomical_dismemberment/render_demo_native.cpp \
  -o /tmp/render_iter04_demo

/tmp/render_iter04_demo | ffmpeg -y \
  -f rawvideo -pix_fmt rgb24 -s 1280x720 -r 30 -i pipe:0 \
  -i audio/rhythm/a92ed4c9-2d86-4679-a5c9-7db4556a3a1e.wav \
  -map 0:v:0 -map 1:a:0 \
  -c:v libx264 -pix_fmt yuv420p -crf 20 -movflags +faststart \
  -c:a aac -b:a 160k -shortest \
  prototypes/combat_iterations/04_anatomical_dismemberment/demo_preview.mp4

# 3. Verify MP4 stream specs with ffprobe (expect h264 yuv420p 1280x720 30fps 20.000s + stereo aac)
ffprobe -v error \
  -show_entries format=duration,size:stream=codec_type,codec_name,width,height,r_frame_rate,pix_fmt,sample_rate,channels \
  -of json prototypes/combat_iterations/04_anatomical_dismemberment/demo_preview.mp4

# 4. Regenerate 3x2 contact sheet only (6 timestamps: 2.0, 5.2, 8.4, 11.6, 14.8, 18.0s)
python3 prototypes/combat_iterations/04_anatomical_dismemberment/render_demo.py --sheet-only
```
