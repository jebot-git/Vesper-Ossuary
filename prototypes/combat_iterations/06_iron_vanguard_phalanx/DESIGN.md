# Iteration 06 — Iron Vanguard Phalanx (3-Enemy Directional Guard-Rail & Physical-Turn Combat)

**Iron Vanguard Phalanx** is a 3-enemy 180-degree room-scale VR combat prototype for **Meta Quest 3 Touch Plus** (`quest3_controls.hpp`), **real playspace locomotion** (`PlayspaceLocomotion` / `clearWalkingRoom`), and the **complete 24-weapon CC0 Infirmary Relic roster** (`kRoster24`).

Instead of fighting a single corridor enemy head-on, the player stands inside their real room-scale STAGE while **three coordinated Infirmary Vanguard enemies** (`Lead` at `0 deg`, `LeftFlanker` at `-68 deg`, `RightFlanker` at `+68 deg`) pressure a **180-degree engagement arc** with staggered **Directional Guard Rails** (`DiagonalRightToLeft`, `DiagonalLeftToRight`, `Vertical`, `Horizontal`), **Flanker Interrupt** windows, **Pincer Tackles**, and **Volley Bolts**.

---

## 1. The Three Hard Design Points

### 1.1 Quest 3 Touch Plus 6DoF Controls (`quest3::Quest3Rig`)
- **Zero Artificial Stick Locomotion**: `TouchPlusInput::kAllowStickLocomotion == false`. Thumbsticks never slide or snap-turn the player.
- **Inside-Out Optical Tracking Volume (`150 deg H x 120 deg V`, `1.60 m` range, `0.35 s` IMU grace)**: All swings, rail alignments, reloads, and `Q3HolsterSlot` (`LeftHip`, `RightHip`, `ChestLeft`, `ChestRight`) swaps operate within Quest 3's tracked volume. Hands in `TrackingQuality::Lost` cannot register false cuts or shots.
- **Directional Guard Rails (`<= 35 deg` Alignment) & Touch Plus Haptics**:
  - Active enemy strikes project a readable 3D directional Guard Rail (`DiagonalRightToLeft`, `DiagonalLeftToRight`, `Vertical`, or `Horizontal`) in the player's facing plane.
  - Aligning a 6DoF **Sword** blade or braced **2H Polearm** shaft within **`35.0 deg`** of the rail's guard axis triggers **`rail_lock`** (`HapticQueue::emitRailLock`).
  - Meeting the strike inside the impact window triggers **`parry_clang`** (`HapticQueue::emitParryClang`), negates all HP damage, inflicts heavy guard/posture break, triggers `65 ms` hitstop, and opens a **`1.35 s` Interrupt-Swap Counter**:
    - **Off-Hand Pistol Counter**: Shooting an interrupting flanker with the off-hand Pistol during the window deals `1.85x` Interrupt-Swap damage, breaks the flanker's interrupt/guard, and awards `+INTERRUPT SWAP`.
    - **2H Polearm Guard-Shatter Counter**: Completing a 2H Polearm `PolearmSpin` horizontal sweep during the window expands guard-shatter radius by `+25%`, hitting all enemies in range for **strictly `0.0` HP damage** and `2.2x` multi-enemy guard shatter (`+PHALANX SHATTER`).
- **All 4 Vesper Weapon Rules Strictly Enforced**:
  1. **Swords (6)**: Deliberate 6DoF cuts (`>= 95 ms`, `>= min_cut_travel_m`), axial thrusts (`>= 9.5 cm`, `>= 55 ms`, `>= 3` samples, `>= 6 cm` pullback), directional Guard-Rail parry (`<= 35 deg`), and multi-enemy phalanx cleave arcs (`48 deg`–`78 deg`).
  2. **Pistols (6)**: Round-preserving cylinders across exact Night Study capacities (**4, 5, 6, 8, 10, 12** via `vesper::vr::pistol::headSlot/loadSlot`). **`A`/`X`** (`btn_primary`) cycles `vesper::Ammo` (`Plain`, `Heavy`, `Cinder`, `Bile`, `Aether`) with `cylinder_click` haptic; **`B`/`Y`** (`btn_secondary`) toggles cylinder latch open/closed while preserving every loaded round in its chamber slot. Physical interception of a marked enemy bolt catches it, chambers `+1` round, and charges a **Bolt-Catch Free Riposte** (fires without consuming a chamber round).
  3. **Polearms (6)**: Strictly **2H braced** (`twoHandedBraced()`, both `Grip` held) with strict **3-mode separation** via `vesper::vr::PolearmSpin`:
     - **Mode 1 — Fluid Cleave**: Braced `cut_qualified` outside spin/shield deals HP damage + guard pressure across wide `95 deg`–`145 deg` phalanx arcs (up to 3 enemies).
     - **Mode 2 — Multi-Enemy Guard-Shatter Sweep**: `PolearmSpin` horizontal revolution deals **strictly `0.0` HP damage** while shattering guard on all phalanx enemies inside the weapon's `guard_shatter_radius_m` (`2.35 m`–`3.10 m`).
     - **Mode 3 — Projectile-Only Front Spin**: `PolearmSpin::shield` intercepts incoming projectiles **ONLY** (**`0.0` HP / `0.0` guard damage** to enemies), deflecting bolts (`+SPIN DEFLECT`).
  4. **Lever-Action Rifles (6)**: Strictly **foregrip-braced** (`twoHandedBraced()`), side-port single-round loading (`4..6` capacity, `A`/`X` ammo cycle), **`Trigger`-held manual `RifleLeverGesture::sample(...)`** when chamber is empty, and **mandatory trigger release gate** before the newly chambered round can fire. Clean lever cycling awards `lever_snap` haptic and boosts **Volley-Breaker** power (`1.45x`–`2.10x`), shattering enemy guard rails and flanker volleys.

### 1.2 Real Playspace Locomotion (`PlayspaceLocomotion`)
- **Clear Walking Room**: `PlayspaceLocomotion::configure` solves `clearWalkingRoom(room, stage, start_head, clearance)` and clamps real physical footwork to safe STAGE bounds.
- **Physical HMD Yaw Turning & `+PIVOT GUARD`**:
  - Turning your physical head/body (`>= 28 deg` yaw shift) to face `LeftFlanker`, `RightFlanker`, or back to `Lead` shifts the active engagement cone (`+/-45 deg`) onto that threat and grants **`+PIVOT GUARD`** (`0.90 s`): `+0.045 s` parry impact window, `+35%` parry posture/guard break, and `+150` tactical score.
- **Physical Sidestep (`>= 16 cm`) & Crouch (`<= 1.15 m`)**:
  - Physical lateral sidestep (`dodge_lean_active`) or duck (`crouched`) grants `0.24 s` evasion i-frames, cleanly evading **Pincer Tackles** and high sweeps (`+PINCER EVADE`, `0` HP damage).
- **`frameChange()` Invariance**: Room transitions via `setStagePose()` / `returnToStageAnchor()` feed `frameChange()` into `Quest3Rig::update()`, guaranteeing `0.0 m/s` false hand velocity, `0` false cuts/thrusts, and `0.0 m` anchor drift.

### 1.3 Full 24-Weapon Phalanx Roster (`kRoster24`)
Every single weapon (`0..23`) carries a distinct `PhalanxWeaponStats` profile (`cleave_arc_deg`, `guard_shatter_radius_m`, `volley_break_power`, `rail_parry_bonus`, `max_multi_targets`) aligned with its `WeaponTrait`:
- **Swords (`0..5`)**: `hourhand_rapier` (needle parry & thrust), `last_processional` (wide `72 deg` censer cleave), `pallid_moon` (hooked guard-shred rail counter), `sainted_sabre` (balanced `78 deg` bellied cleave), `twilight_shear` (serrated stagger bleed), `vestry_shard` (fastest `0.145 s` parry dagger).
- **Polearms (`6..11`)**: `bone_ladder` (`3.10 m` long-reach guard shatter), `merchant_scales` (hooked `135 deg` guard-strip sweep), `mourning_oar` (twin-blade expanded `PolearmSpin` projectile shield), `requiem_crook` (crook snare + extended stagger), `sunken_abbot` (`145 deg` peak cleave & shatter halberd), `tithe_chisel` (armored posture-piercing volley-breaker).
- **Pistols (`12..17`)**: `baroness_glass` (6-rd, generous bolt-catch disk), `borrowed_minute` (10-rd rapid interrupt-swap drum), `condemned_visage` (4-rd magnum `1.65x` volley-breaker), `pilgrims_compass` (5-rd precision flanker interrupt crit), `sigil_fingers` (8-rd `36 deg` scatter guard-shatter), `vesper_bellows` (12-rd sustained fan-fire).
- **Lever Rifles (`18..23`)**: `abbey_positive` (6-rd `2.20 m` blunder-lance volley-breaker), `chimes_of_ice` (5-rd fast lever-snap carbine), `comet_brood` (4-rd `2.10x` overcharged guard-shatter), `dolmen_oracle` (4-rd 3-target rail-piercing lance), `rook_of_frost` (6-rd agile `0.795 m` tight-room carbine), `triune_obelisk` (5-rd high-velocity interrupt harpoon).

---

## 2. Build & Verification

```bash
c++ -std=c++20 -O2 -Wall -Wextra -Werror \
    -I native -I /home/blux/de-xr/Iron-Soldier-XR/include \
    prototypes/combat_iterations/06_iron_vanguard_phalanx/check_sim.cpp \
    -o /tmp/check_iter06 && /tmp/check_iter06
```
