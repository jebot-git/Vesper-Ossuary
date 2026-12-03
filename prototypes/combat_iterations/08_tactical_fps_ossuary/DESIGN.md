# Iteration 08 — Ossuary Ballistics & Cover Peek (VR FPS Focus × Vesper 24-Weapon Arsenal)

## Core Pillar

Iteration 08 brings **tactile, room-scale VR FPS gunplay** into Vesper Ossuary's 2-metre dungeon architecture while honoring every contract in [DESIGN.md](../../../DESIGN.md) and [combat/player-weapons.md](../../../combat/player-weapons.md). Instead of artificial thumbstick strafing or auto-aimed hitscan, every shot, reload, cover peek, and close-quarters peel is driven by **continuous 6DoF Quest 3 Touch Plus tracking** and **real physical STAGE locomotion** (`clearWalkingRoom`, `kAllowStickLocomotion == false`).

---

## Hard Design Points

### 1. True 6DoF VR FPS Gunplay, Iron-Sight Alignment & Ballistics

- **Continuous 6DoF Sight Alignment (`sight_error_deg`)**:
  - Every frame, the simulation projects the weapon's grip-local muzzle/iron-sight axis against both the target weak-point bearing and the HMD eye-to-rear-sight parallax line, adding current `recoil_bloom_deg`.
  - **Crisp Sight Alignment (`sight_error_deg <= 4.5 deg`)** locks the diegetic iron-sight reticle and awards **Weak-Point / Headshot Crits (`2.0x` damage)**.
  - Weapon traits refine sight ergonomics (e.g., `pilgrims_compass` widens crisp sight tolerance to `5.5 deg` with `+15%` crit multiplier; `triune_obelisk` adds high-velocity harpoon weak-point bonus).
- **2H Foregrip Bracing (`Grip`) on Lever Rifles**:
  - Holding `Grip` with both hands within `[0.16 m .. 0.95 m]` engages `two_handed_braced` (`brace_snap` LRA haptic on both Touch Plus controllers).
  - Bracing reduces recoil bloom to **`0.35x`** (vs `1.0x` unbraced) and unlocks **High-Velocity Piercing Choir Lances** capable of penetrating lined-up ossuary targets (`dolmen_oracle` pierces up to 3 targets; other braced rifles pierce 2).
- **Tactile Physical Reload Loop**:
  - **Pistols (`4 / 5 / 6 / 8 / 10 / 12` cylinders)**:
    - Open or close the swing-out cylinder with either a **sideways weapon-hand flick** or the **`B`/`Y` secondary button latch**.
    - Opening **preserves all currently loaded rounds** using `vesper::vr::pistol::headSlot` / `loadSlot` indexing.
    - Physical off-hand round insertion from the hip ammo pouch loads 1 round of the selected `vesper::Ammo` into the next open chamber and emits a **`cylinder_click`** haptic.
  - **Lever-Action Rifles (`4..6` side-port magazine)**:
    - Load individual cartridges at the **side loading port** (preserving firing order).
    - After firing (empty chamber), a foregrip-braced player holds weapon-hand **`Trigger`** and executes the physical **`RifleLeverGesture`** down-and-back stroke (`lever_snap` haptic).
    - A strict **Trigger Release Gate** prevents accidental double-fire until the trigger is released; completing the cycle within the weapon's quick-cycle window (`<= 0.95 s`, `1.20 s` on `chimes_of_ice`) awards **`+QUICK CYCLE`** (`1.25x` next-shot damage and reduced bloom).
  - **5-Ammo Cycling (`A`/`X` primary button)**:
    - Cycles all 5 `vesper::Ammo` types (`P H C B A` coloured glyphs on both weapon plaques):
      - `Plain` (`P`): balanced baseline ballistics (`1.0x`).
      - `Heavy` (`H`): armor-piercing (`1.35x` vs armored targets, ignores `75%` armor mitigation).
      - `Cinder` (`C`): incendiary DoT (`3.5 s` burn at `8.0 DPS`).
      - `Bile` (`B`): acid-weaken debuff (`4.5 s`, target takes `+30%` incoming damage).
      - `Aether` (`A`): ward/shield-strip (`2.5x` shield damage, rapidly collapses enemy shields).
- **Interception-Reload (Pistol Bolt-Catch -> Ivory Riposte)**:
  - Catching an incoming marked danmaku bolt on the Pistol's front interception disk atomically consumes the enemy bolt, **chambers `+1` round up to capacity**, and primes a free aimed **Ivory Riposte** (`0` cylinder rounds consumed on fire, high-velocity return bolt) without breaking firing rhythm.

### 2. Real Playspace Cover-Peeking & Suppression

- **Zero Stick Locomotion (`kAllowStickLocomotion == false`)**:
  - Uses `PlayspaceLocomotion` backed by `vesper::vr::clearWalkingRoom`.
  - All dungeon stage transitions propagate exact `frameChange()` deltas to `Quest3Rig` / `SixDoFRig`, guaranteeing zero false weapon velocity, zero false cylinder flicks, and `0.0 m` anchor drift on `returnToStageAnchor()`.
- **Physical Cover & Peek Mechanics**:
  - **2 m Dungeon Jamb / Pillar Cover**: Standing at the neutral anchor behind the stone jamb sets `in_cover = true` (`jamb_covered = true`).
  - **Low Stone Parapet Crouch Cover**: Physically crouching to `head_height_m <= 1.15 m` sets `in_cover = true` (`crouch_covered = true`).
  - **Suppression Blocking**: While `in_cover == true`, incoming enemy suppression volleys impact the stone cover for **`0.0` HP damage** (`cover_block` event).
  - **Lateral Peek-and-Lean (`>= 16 cm`) -> `+PEEK CRIT`**: Physically leaning or sidestepping `>= 0.16 m` past the jamb (or rising from crouch cover) clears the firing lane and arms **`+PEEK CRIT`** (`1.35x` ballistic multiplier, stacks with iron-sight Weak-Point Crits!).

### 3. Close-Quarters Melee Utility & Complete 24-Weapon Roster

- **All `24/24` `kRoster24` Weapons**:
  - **6 Pistols** (`baroness_glass` 6-rd, `borrowed_minute` 10-rd, `condemned_visage` 4-rd, `pilgrims_compass` 5-rd, `sigil_fingers` 8-rd, `vesper_bellows` 12-rd): distinct capacities, recoil profiles, interception disk radii, and ballistic traits.
  - **6 Lever Rifles** (`abbey_positive`, `chimes_of_ice`, `comet_brood`, `dolmen_oracle`, `rook_of_frost`, `triune_obelisk`): distinct pierce counts, braced Choir Lance velocity, lever quick-cycle windows, and recoil curves.
  - **6 Swords** (`hourhand_rapier`, `last_processional`, `pallid_moon`, `sainted_sabre`, `twilight_shear`, `vestry_shard`): close-range rush slash (`cut_qualified` / `thrust_qualified`) and marked bolt deflection.
  - **6 Polearms** (`bone_ladder`, `merchant_scales`, `mourning_oar`, `requiem_crook`, `sunken_abbot`, `tithe_chisel`): strictly 2H braced 3-mode via `vesper::vr::PolearmSpin`:
    - **Mode 1 (Braced Fluid Cut)**: close-quarters HP + guard finisher.
    - **Mode 2 (Around-Body / Overhead Spin)**: strictly **`0.0 HP` damage** — shatters enemy guard and knocks rushers back (`+1.6 m`) to reopen firing lanes.
    - **Mode 3 (Front Pinwheel `PolearmSpin::shield`)**: ballistic shield deflecting suppression volleys (`0.0 HP` and `0.0 guard` to enemies).
- **Meta Quest 3 Touch Plus Integration**:
  - Uses `quest3::Quest3Rig` with optical/IMU tracking volume (`150° H × 120° V`, `0.35 s` IMU grace), front-cone tracked holsters (`LeftHip`, `RightHip`, `ChestLeft`, `ChestRight`), and distinct Touch Plus LRA haptic cues (`cylinder_click`, `lever_snap`, `brace_snap`, `recoil_kick`, `peek_crit`, `bolt_catch`, `parry_clang`, `guard_shatter`, `spin_deflect`).

---

## Encounter Layout (2 m Dungeon Grid)

| Square / Position | Entity | Tactical Role |
|---|---|---|
| `(0.0, 0.0, 0.0)` | **Player STAGE** (`3.2 m × 3.2 m` clear room) | Behind 2 m stone jamb (`z = -1.05 m`) & low parapet (`y = 1.22 m`) |
| `(0.0, 0.0, -4.2)` | **Reliquary Seraph** (`Suppressor`) | Fires marked + hazardous suppression danmaku volleys; Aether-vulnerable ward shield |
| `(1.45, 0.0, -4.8)` | **Kiru Sentinel** (`ArmoredMarksman`) | High armor (`Heavy` / braced Choir Lance pierce target); fires aimed lane shots |
| `(-1.10, 0.0, -2.6)` | **Crest Stalker** (`Rusher`) | Advances into CQB (`<= 1.85 m`) to force Sword slash/deflect or 2H Polearm `0 HP` knockback sweep |
