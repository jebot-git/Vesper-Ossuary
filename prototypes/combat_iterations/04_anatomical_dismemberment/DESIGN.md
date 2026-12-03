# Iteration 04 — Surgical Ossuary (6DoF Anatomical Targeting & Limb Severing)

**Namespace**: `vesper::vr::anatomical_dismemberment`
**Directory**: `prototypes/combat_iterations/04_anatomical_dismemberment/`
**Dependencies**: `prototypes/combat_iterations/quest3_controls.hpp` (includes `roster_24.hpp`), `native/ammunition.hpp`, `native/physical_room.hpp`, `native/pistol_chambers.hpp`, `native/polearm_spin.hpp`, `native/rifle_handling.hpp`, `native/xr_hands.hpp`

---

## 1. Core Combat Fantasy

*Dead Space*-inspired anatomical dismemberment fused with *Vesper Ossuary*'s 4-stage injury physiology (`combat/physiology.md`) and tactile 6DoF Quest 3 Touch Plus weapon handling. Instead of draining an undifferentiated HP pool, the player reads enemy anatomy at room distance, physically flanks or crouches inside their real `STAGE` playspace to expose joints, aligns a 6DoF cutting plane or specialized `vesper::Ammo` round with four physical hit zones, and systematically strips the enemy's limbs and core seal:

1. **`HeadBell`** (top zone, `y ≈ 1.65 m`): Shattering the bell disrupts enemy aim/sensory lock and inflicts stagger (`+BELL SHATTER`).
2. **`WeaponArm`** (lateral weapon limb, `y ≈ 1.15 m`): **Severing `WeaponArm` immediately disarms the enemy's primary tell**, cancelling any active strike wind-up and permanently disabling primary weapon attacks (`+DISARM SEVER`).
3. **`LegsStilts`** (lower zone, `y ≈ 0.45 m`): **Crippling `LegsStilts` halves enemy advance speed** (`0.50x`) and **opens a grounded coup-de-grace** window (`+HAMSTRING CRIPPLE`), dropping the enemy's torso and core into lethal finishing posture.
4. **`CoreSeal`** (central sternum cavity, `y ≈ 1.12 m`): Protected by ossuary plating until softened (`Bile`), revealed (`Aether`), exposed by flanking/injury, or opened via grounded coup-de-grace. **Piercing `CoreSeal` triggers instant rupture** (`+CORE RUPTURE`, immediate lethal collapse).

---

## 2. Quest 3 Touch Plus 6DoF Controls (`quest3_controls.hpp`)

- **Inside-Out Tracking & Ergonomic Holsters**: Uses `quest3::Quest3Rig` (`TrackingVolume` `150° H × 120° V`, `1.60 m` max range, `0.35 s` IMU grace window, and `Q3HolsterSlot`: `LeftHip`, `RightHip`, `ChestLeft`, `ChestRight`).
- **Face Buttons**:
  - **`A` / `X` (`primaryPressedEdge`)**: Cycles the 5 `vesper::Ammo` types (`Plain` → `Heavy` → `Cinder` → `Bile` → `Aether`) and emits `cylinder_click`.
  - **`B` / `Y` (`secondaryPressedEdge`)**: Toggles the pistol cylinder eject latch (round-preserving open/close) and emits `cylinder_click`.
- **5 `vesper::Ammo` Anatomical Interactions**:
  - `Plain`: Balanced baseline kinetic damage and sever pressure.
  - `Heavy`: **Shatters bone joints** (`1.65x` sever multiplier on `HeadBell`, `WeaponArm`, `LegsStilts`).
  - `Cinder`: **Cauterizes & ignites** open wounds (applies burn DoT, stops tissue regeneration).
  - `Bile`: **Softens plated joints** (reduces zone armor plating by `45%`, enabling rapid follow-up severs).
  - `Aether`: **Reveals hidden core seams** (exposes `CoreSeal` immediately for an instant-rupture pierce).
- **Touch Plus LRA Haptic Cues (`HapticQueue`)**:
  - `limb_sever` (`110 Hz`, `120 ms`): Any anatomical zone sever or `CoreSeal` instant rupture.
  - `parry_clang` (`240 Hz`, `65 ms`): Sword/Polearm physical parry, Polearm front pinwheel projectile deflection, or Pistol bolt-catch riposte.
  - `brace_snap` (`195 Hz`, `30 ms`): Automatic dual-hand confirmation when 2H Polearm or Lever Rifle brace engages.
  - `lever_snap` (`210 Hz`, `45 ms`): Manual `RifleLeverGesture` cycle completion.
  - `cylinder_click` (`280 Hz`, `20 ms`): `A`/`X` ammo cycle, `B`/`Y` cylinder eject/close latch, cartridge load, or empty-chamber click.
  - `holster_swap` (`175 Hz`, `25 ms`): Tracked `Q3HolsterSlot` weapon draw/stow/swap.

---

## 3. Strict 4-Class Vesper Weapon Rules & Full 24-Weapon Roster

All `24/24` `kRoster24` CC0 Infirmary Relic weapons are assigned distinct `AnatomicalWeaponProfile` stats (`sever_multiplier`, `reach_m`, `capacity`, `preferred_zone`, `armor_pierce`, `plane_tolerance_deg`) derived from their `WeaponSpec` and `WeaponTrait`.

| Class | Roster Indices | Enforced Physical Rules | Anatomical Role |
|---|---|---|---|
| **6 Swords** | `0..5` | Deliberate cuts (`>= 95 ms`, coherent travel `>= min_cut_travel_m`, short waggles rejected); axial thrusts (`>= 9.5 cm`, `>= 55 ms`, `>= 3` samples, `>= 6 cm` pullback); physical blade-plane parry (`<= 35°`). | Precision cutting-plane alignment (`<= 35°` joint plane gives `1.35x` clean sever); axial thrust pierces exposed `CoreSeal` or executes grounded coup-de-grace. |
| **6 Polearms** | `6..11` | **Strictly 2H braced** (`twoHandedBraced()` required; 1H strikes rejected). Strict 3-mode separation via `PolearmSpin`: (1) Fluid cut = HP + heavy limb sever; (2) Around-body/overhead sweep = **`0.0` HP damage**, guard-shatter + leg trip; (3) Front pinwheel (`PolearmSpin::shield`) = **projectile-only** deflection (`parry_clang`). | Long-reach (`1.07–1.38 m`) limb severing, `0 HP` guard-shattering sweeps that trip stilts, and front projectile shield. |
| **6 Pistols** | `12..17` | Exact Night Study cylinder capacities (`4 / 5 / 6 / 8 / 10 / 12`) using `pistol::headSlot` & `pistol::loadSlot`; `B`/`Y` toggles round-preserving cylinder eject latch (unfired chambers retain their exact `vesper::Ammo` type); bolt-catch interception disk (`<= 0.28 m`) grants a free Riposte shot (`parry_clang`, `0` cylinder rounds consumed). | Surgical ammo priming (`Bile` softens plating, `Aether` reveals `CoreSeal`, `Heavy` shatters joints, `Cinder` cauterizes) and mid-duel bolt-catch ripostes. |
| **6 Lever Rifles** | `18..23` | **Strictly foregrip-braced** (`twoHandedBraced()` required; unbraced shots rejected); side-port single-round loading (`4–6` rounds); manual `RifleLeverGesture` while **`Trigger` is held** (`lever_snap`); mandatory **trigger release gate** before firing the newly chambered round. | High-velocity bone-joint shatter and armor-piercing `CoreSeal` rupture shots. |

---

## 4. Real Playspace Locomotion (`PlayspaceLocomotion`)

- **Zero artificial locomotion** (`TouchPlusInput::kAllowStickLocomotion == false`): no thumbstick sliding, no WASD, no button-dash.
- Uses `vesper::vr::clearWalkingRoom(...)` (`PlayspaceLocomotion`) to clamp real physical movement inside safe `STAGE` bounds.
- **Physical Flanking (`+FLANK SEVER`, `1.5x` sever bonus)**: Physically stepping/sidestepping around the enemy (`>= 35°` off enemy forward facing, or active `>= 16 cm` lateral sidestep during enemy committed tell) exposes side/rear anatomical joints (`WeaponArm` shoulder tendon, rear `LegsStilts` hinges, rear `CoreSeal` clasp).
- **Physical Crouching (`head_height_m <= 1.15 m`)**: Directly targets `LegsStilts` with a `1.35x` low-plane sever bonus (`+LOW SEVER`) and evades high horizontal tells.
- **`frameChange()` Invariance**: Moving the `STAGE` origin via `applyStagePose(...)` subtracts `stage_frame_change` from previous head/hand poses so platform/room transitions induce `0.000 m/s` false velocity and `0` false cuts, thrusts, or severs.

---

## 5. Physiology Alignment (`combat/physiology.md`)

`AnatomyCombatant` mirrors the 5-band ossuary injury state machine:
- `> 75% HP`: `ClosedSeam` (baseline gait and attack).
- `<= 75% HP`: `SeamOpen` (wet wound and floor traces appear; fluid drops budgeted `<= 96`).
- `<= 50% HP`: `CavityExtended` (internal cavity opens; `CoreSeal` partially exposed).
- `<= 25% HP` or any severed limb: `PartSeparated` (detached part persists on floor; strong asymmetry).
- `0 HP` or `CoreSeal` ruptured: `Collapsed` (host collapses beside detached parts; attacks cease).
