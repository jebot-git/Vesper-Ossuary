# Iteration 02 — Ossuary Deflection & Posture Duel (6DoF Sekiro × Bloodborne Trick-Arsenal)

A standalone C++20 combat iteration prototype for **Vesper Ossuary** that translates *Sekiro: Shadows Die Twice*'s deflection/posture duel loop and *Bloodborne*'s ranged parry-interrupt rhythm onto Vesper Ossuary's **24-weapon CC0 Infirmary Relic roster** (`kRoster24`), native **6DoF VR hand/weapon physics**, and **real room-scale playspace locomotion** (`PlayspaceLocomotion` / `clearWalkingRoom`).

---

## 1. Core Combat Loop & Posture Architecture

```mermaid
flowchart LR
    A["Enemy Attack Rail\n(Regular or Perilous)"] -->|"6DoF Blade/Shaft <= 35 deg\n& <= Weapon Window (110 ms nom.)"| B["Perfect Deflection\n(0 HP Chip, 55 ms Hitstop,\nMassive Enemy Posture)"]
    A -->|"Early Guard / Off-Plane\n(35..70 deg)"| C["Imperfect Block\n(Builds Player Posture ->\n100% Stagger Break)"]
    A -->|"Perilous Thrust / Sweep / Overhead"| D["Real Playspace Footwork\n(Mikiri Lunge / Crouch / Sidestep)"]
    A -->|"Pistol Shot in Wind-Up"| E["Bloodborne Parry-Interrupt\n(55 ms Hitstop + Posture Break)"]
    B --> F["Enemy Posture 100%\n(PostureBroken Weak Point)"]
    D --> F
    E --> F
    F -->|"Physical 6DoF Axial Thrust\n(>= 9.5 cm into Weak Point)"| G["Visceral / Deathblow\n(75 ms Hitstop, Lethal,\nClears Player Posture)"]
```

### 1.1 Continuous 6DoF Blade & Shaft Alignment (Perfect Deflection vs. Imperfect Block)
- Every deflectable enemy attack (`HorizontalSlash`, `OverheadCleave`, `DiagonalSlash`) projects a 3D ideal defense rail (`deflect_target_axis`).
- The player's held **Sword** (`primary().forwardAxis()`) or **two-handed braced Polearm** (`unit(rig.shaft_vector)`) is measured continuously against that rail (`0..90°` bidirectional symmetry).
- **Perfect Deflection**:
  - Triggered when the blade/shaft is brought within **`<= 35°`** of the attack rail **within the weapon's deflection window** (`spec.parry_window_s`, centered on **`110 ms`**; e.g., `vestry_shard` `145 ms`, `hourhand_rapier` `135 ms`, `pallid_moon` `110 ms`, `sunken_abbot` `100 ms`).
  - Deals **massive enemy Posture damage** (`1.45× spec.posture_damage`, bypassing armor, plus weapon-trait bonuses), **`0` player HP chip**, and **`55 ms` hitstop** (`hitstop_remaining_s = 0.055 s`) while 6DoF hands remain 1:1 tracked.
  - **Sekiro Posture Rule**: A Perfect Deflection **never** posture-breaks the player, even at `99/100` player posture.
- **Imperfect Block**:
  - Holding guard too early (`> weapon_window`) or off-plane (`35° < angle <= 70°`) absorbs HP damage but builds heavy **player Posture**.
  - Reaching `100%` player Posture triggers **Player Posture Break** (`0.85 s` stagger vulnerability).

### 1.2 Physical 6DoF Visceral / Deathblow
- When enemy Posture reaches `100%` (via deflections, Mikiri counters, Pistol Parry-Interrupt, Polearm guard sweeps, or Lever Rifle posture breakers), the enemy enters `EnemyPhase::PostureBroken` and exposes `weakPointWorld()`.
- Executing a physical 6DoF **axial thrust** (`SixDoFHandState::thrust_qualified`: `>= 9.5 cm` axial travel, `>= 55 ms`, `>= 3` samples, requiring `>= 6.0 cm` pullback between jabs) within `spec.length_m + 0.72 m` of the weak point triggers a **Visceral / Deathblow**:
  - **`75 ms` hitstop**, removes an entire Deathblow stock (lethal on 1-stock foes), and **clears all player Posture**.

---

## 2. Real Room-Scale Playspace Locomotion (Zero Artificial Movement)

All evasive counters are driven strictly by physical head/body displacement inside `PlayspaceLocomotion` (`clearWalkingRoom` STAGE bounds) with **zero thumbstick sliding or button dashes**:

| Perilous Enemy Tell | Required Physical Footwork in STAGE | Mechanical Outcome |
|---|---|---|
| **Perilous Thrust** | **Mikiri Forward Lunge** (`>= 22 cm` physical step forward, `forward_lunge_active`) | Counters thrust (`0` HP dmg), pins weapon, deals `+55` enemy Posture damage + `55 ms` hitstop |
| **Perilous Sweep** | **Physical Crouch** (`head_y <= 1.15 m`) **or Backstep** (`<= -22 cm`) | Evades sweep (`0` HP dmg) and grants `1.2 s` counter-window (`1.25×` posture & HP on next strike) |
| **Perilous Overhead** | **Lateral Sidestep** (`>= 16 cm` left/right, `dodge_lean_active`) | Evades cleave (`0` HP dmg) and grants `1.2 s` flank counter-window |

- **`frameChange()` Invariance**: Room/stage transitions call `locomotion.setStagePose(...)` and pass `locomotion.frameChange()` to `rig.update(...)`, subtracting stage motion so stationary hands produce **`0`** false cuts, thrusts, or deflections, and `returnToStageAnchor()` returns with **`0.0 m`** drift.

---

## 3. Full 24-Weapon Infirmary Relic Roster (`kRoster24`)

Every weapon in `kRoster24` (6 Swords, 6 Polearms, 6 Pistols, 6 Lever Rifles) preserves Vesper Ossuary's 4-class physical rules while exposing distinct `posture_damage`, `guard_pressure`, `parry_window_s`, `length_m`, `capacity`, and `per_weapon_trait`:

| Class | Count | Physical VR Rules Strictly Enforced | Duel Role & Roster Differentiation |
|---|---|---|---|
| **Swords** (`0..5`) | 6 | Deliberate cuts (`>= 95 ms`, `min_cut_travel_m`), axial thrusts (`>= 9.5 cm`), 6DoF plane deflection | Primary deflection blades (`parry_window_s` `105–145 ms`): `hourhand_rapier` (NeedleThrust armor-pierce), `last_processional` (CenserTaper deflect bonus), `pallid_moon` (CrescentHook guard shred), `sainted_sabre` (BelliedCut), `twilight_shear` (SerratedBleed posture), `vestry_shard` (QuickParryDagger `145 ms` window) |
| **Polearms** (`6..11`) | 6 | **Strictly 2-handed** (`two_handed_braced` required); 3-mode via native `PolearmSpin`: **1)** Fluid cut → HP + Posture; **2)** Around-body/overhead sweep → **`0` HP**, massive Posture/Guard shatter; **3)** Front `PolearmSpin::shield` → **projectile-only** deflection | Reach & stance control (`1.071–1.383 m`): `bone_ladder` (LongReachPike), `merchant_scales` (HookedScythe sweep), `mourning_oar` (TwinBladeSpin widened projectile shield), `requiem_crook` (CrookSnare), `sunken_abbot` (ShearCleaver peak posture), `tithe_chisel` (ArmorChisel) |
| **Pistols** (`12..17`) | 6 | Real cylinder capacities **`4 / 5 / 6 / 8 / 10 / 12`** via `pistol_chambers.hpp`; **round-preserving** open/close; all **5 `vesper::Ammo`** types (`Plain`, `Heavy`, `Cinder`, `Bile`, `Aether`); interception disk **Bolt-Catch** → `+1` chamber + free Riposte | Bloodborne **Parry-Interrupt Shot** during enemy wind-up breaks posture to `100%` + `55 ms` hitstop: `baroness_glass` (6), `borrowed_minute` (10), `condemned_visage` (4, QuadMagnum stagger), `pilgrims_compass` (5, CompassSight), `sigil_fingers` (8, SootScatter), `vesper_bellows` (12, TwelveFanFire) |
| **Lever Rifles** (`18..23`) | 6 | **Strictly foregrip-braced** (`two_handed_braced`); **side-port** single-round load; manual down-and-back **`RifleLeverGesture`** while holding trigger + mandatory trigger release before next shot | **Armor-Shattering Posture Breakers** (`4–6` rounds): strips enemy `armor` & `guard_up` + `55 ms` hitstop: `abbey_positive` (6), `chimes_of_ice` (5), `comet_brood` (4, CrankVolley), `dolmen_oracle` (4, OraclePierce), `rook_of_frost` (6, CompactCarbine), `triune_obelisk` (5, TriuneHarpoon) |

### Ammunition Effects (`vesper::Ammo`)
- `Plain`: `1.00×` HP / `1.00×` Posture.
- `Heavy`: `1.20×` HP / `1.35×` Posture (heavy stagger).
- `Cinder`: `1.15×` HP / `1.05×` Posture + `4.0 s` burn DoT that **halts enemy posture recovery**.
- `Bile`: `0.95×` HP / `1.10×` Posture + `5.0 s` corrosive vulnerability (**`1.25×` posture damage taken**).
- `Aether`: `1.10×` HP / `1.20×` Posture + extends `PostureBroken` Visceral window to `3.0 s`.

---

## 4. Build & Verification

```bash
c++ -std=c++20 -O2 -Wall -Wextra -Werror \
  -I native -I /home/blux/de-xr/Iron-Soldier-XR/include \
  prototypes/combat_iterations/02_sekiro_posture_duel/check_sim.cpp \
  -o /tmp/check_iter02 && /tmp/check_iter02
```

- Header: `prototypes/combat_iterations/02_sekiro_posture_duel/sim.hpp` (`namespace vesper::vr::posture_duel`)
- Harness: `prototypes/combat_iterations/02_sekiro_posture_duel/check_sim.cpp` covering all 6 scenarios (Perfect Deflection vs. Imperfect Block & Posture Break, Playspace Perilous Counters & `frameChange()` Invariance, 6 Pistols Parry-Interrupt + Bolt-Catch + 5 Ammo Types, 6 Polearms 2H 3-Mode, 6 Lever Rifles Braced + `RifleLeverGesture` Armor Shatter, 6 Swords + Visceral Deathblow across all `24/24` weapons).
