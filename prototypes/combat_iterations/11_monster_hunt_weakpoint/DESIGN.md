# Iteration 11 — Reliquary Colossus

*Monster Hunter* Part-Breaking & Charged Slashes × *Bloodborne* Large-Boss Weak-Point Hunt × Vesper Ossuary 2-Metre Square Dungeon Crawler

---

## 1. Design Thesis

Iteration 11 brings a towering multi-phase **Ossuary Colossus** into Vesper Ossuary's 2-metre square VR arena, rewarding deliberate 6DoF target selection, physical playspace evasion, and disciplined weapon mastery across all `24/24` `kRoster24` relics:

1. **Multi-Phase Ossuary Colossus & 4 Breakable Armor/Relic Plates**:
   - The Colossus stands at `(0.0, 0.0, -2.05)` facing the player's `3.2 m x 3.2 m` STAGE square and exposes **4 distinct physical parts**:
     - `CenserCrown` (overhead thurible helm, `y = 2.45 m` standing / `1.42 m` toppled)
     - `LeftGauntlet` (left armoured forearm, `x = -0.82 m, y = 1.38 m`)
     - `RightGauntlet` (right armoured forearm, `x = +0.82 m, y = 1.38 m`)
     - `LanternHeart` (armoured thoracic lantern core, `y = 1.62 m` standing / `1.18 m` toppled)
   - **Outer Plate Break -> Toppled Stagger**:
     - Shattering any outer plate (`CenserCrown`, `LeftGauntlet`, or `RightGauntlet`) via `vesper::Ammo::Heavy` (`1.65x` part-break), braced Lever Rifle piercing shots (`1.55x` part-break), Polearm Mode 2 `0.0 HP` plate-shatter sweeps, or 3-Tier True Charged Slashes (`up to 2.4x` part-break) immediately triggers a **Toppled Stagger** (`toppled = true`, `4.5 s` punish window).
     - While toppled, the Colossus collapses forward so `LanternHeart` and `CenserCrown` drop into melee reach, and the **`LanternHeart` weak point opens** at a **`2.25x` critical damage multiplier**.
   - **Phase Progression**:
     - **Phase 1 (`ArmoredWarden`)**: Measured telegraphs for Horizontal Limb Sweeps, Floor Slams, and Lantern Volleys.
     - **Phase 2 (`EnragedReliquary`)**: Triggers at `<= 55%` HP or once `>= 2` outer plates are shattered; accelerates telegraphs (`0.82x` duration) and intensifies lantern volley / slam pressure.

2. **3-Tier True Charged Slash (`Lv1 -> Lv2 -> Lv3`)**:
   - Holding `Trigger` while gripping a **Sword** or **2H-braced Polearm** during a wind-up charges through 3 distinct tiers, emitting a `"charge_tier"` Touch Plus LRA haptic pulse at each threshold:
     - **`Lv1`** (`>= 0.35 s`): `1.40x` part-break damage, `1.25x` HP damage.
     - **`Lv2`** (`>= 0.75 s`): `1.85x` part-break damage, `1.55x` HP damage.
     - **`Lv3` (True Charged Slash)** (`>= 1.20 s`): **`2.40x` part-break damage**, `2.00x` HP damage.
   - Releasing `Trigger` arms the reached tier for a `0.55 s` release window; executing a deliberate 6DoF cut (`>= 95 ms`, `min_cut_travel_m`, coherent non-oscillating travel) unleashes the charged strike on the targeted boss part (`"charged_slash_impact"` haptic).

3. **Quest 3 Touch Plus Controls, Real Playspace Locomotion & Full 24-Weapon Roster**:
   - Uses `quest3::Quest3Rig` (`kAllowStickLocomotion == false`), `A/X` cycling all 5 `vesper::Ammo` types (`Plain`, `Heavy`, `Cinder`, `Bile`, `Aether`), `B/Y` toggling pistol cylinder latches (round-preserving) or Quest 3 tracked optical holsters (`LeftHip`, `RightHip`, `ChestLeft`, `ChestRight`), and inside-out `TrackingVolume` (`Optical` -> `0.35 s` `ImuGrace` -> `Lost`).
   - Uses `PlayspaceLocomotion` (`clearWalkingRoom`):
     - **Physical Crouch (`<= 1.15 m`)** ducks cleanly under Colossus **Horizontal Limb Sweeps** (`0.0 HP` damage).
     - **Physical Sidestep (`>= 16 cm`)** exits telegraphed **Floor Slam Zones** (`0.0 HP` damage, head-turn-invariant neutral anchor locked at telegraph start, earned evade retained through impact).
     - **`frameChange()` invariance**: Moving STAGE via `stepWithStagePose` never induces false hand velocity, cuts, thrusts, or spins.
   - Strictly enforces all 4 Vesper weapon rules across all **`24/24` `kRoster24`** relics:
     - **6 Swords**: Deliberate cuts, 3-Tier Charged Slashes, axial thrusts (`>= 9.5 cm`), and boss-strike parries.
     - **6 Pistols**: Round-preserving cylinders (`4, 5, 6, 8, 10, 12`), `B/Y` latch toggle, and physical **Bolt-Catch** against boss lantern volleys (`+1` chambered up to capacity + `0`-cost **Free Riposte**).
     - **6 Polearms**: Strictly 2H braced (`Grip` both hands, `0.16..0.95 m` span) and strictly 3-mode via `vesper::vr::PolearmSpin` (Mode 1 fluid cut / charged slash; Mode 2 overhead/body sweep dealing strictly **`0.0 HP`** damage + heavy plate/guard shatter; Mode 3 front pinwheel shield deflecting projectiles ONLY with `0.0 HP` and `0.0` plate damage).
     - **6 Lever-Action Rifles**: Strictly foregrip-braced (`Grip` both hands), side-port loading, `Trigger`-held manual `vesper::vr::RifleLeverGesture` (`lever_snap` haptic), and mandatory **Trigger Release Gate** before firing the newly chambered round.

---

## 2. Encounter Spatial Layout (2-Metre Square)

| Entity / Part | Standing World Pos (m) | Toppled World Pos (m) | Hit Radius (m) | Role |
|---|---|---|---|---|
| Player STAGE | `(0.00, 1.66, 0.00)` | `(0.00, 1.66, 0.00)` | `3.2 m x 3.2 m` | Real walking playspace (`clearWalkingRoom`) |
| `CenserCrown` (0) | `(0.00, 2.45, -1.95)` | `(0.00, 1.42, -1.45)` | `0.36` | High overhead crown plate; breaks to topple boss |
| `LeftGauntlet` (1) | `(-0.82, 1.38, -1.78)` | `(-0.78, 0.86, -1.48)` | `0.38` | Sweeping left arm plate; breaks to topple boss |
| `RightGauntlet` (2) | `(0.82, 1.38, -1.78)` | `(0.78, 0.86, -1.48)` | `0.38` | Slam/volley right arm plate; breaks to topple boss |
| `LanternHeart` (3) | `(0.00, 1.62, -1.92)` | `(0.00, 1.18, -1.42)` | `0.34` | Armored core; opens at **`2.25x` crit** when toppled |

---

## 3. Core Constants & Contracts

| Mechanic | Threshold / Rule | Contract |
|---|---|---|
| `LanternHeart` weak-point crit | `2.25x` HP damage when `toppled` / exposed | Iteration 11 Boss Hunt |
| Toppled Stagger duration | `4.50 s` on any outer plate break | Iteration 11 Boss Hunt |
| True Charged Slash tiers | `Lv1 >= 0.35 s (1.40x)`, `Lv2 >= 0.75 s (1.85x)`, `Lv3 >= 1.20 s (2.40x)` part-break | Iteration 11 Charged Slash |
| Charge haptic cue | `"charge_tier"` emitted on each `Lv1/Lv2/Lv3` step | Quest 3 Touch Plus LRA |
| Horizontal Sweep evasion | Physical crouch `head_height_m <= 1.15 m` | `PlayspaceLocomotion` |
| Floor Slam Zone evasion | Physical sidestep `>= 16.0 cm` from neutral anchor | `PlayspaceLocomotion` |
| `Heavy` ammo part-break bonus | `1.65x` plate integrity damage | `vesper::Ammo::Heavy` |
| Braced Rifle piercing plate bonus | `1.55x` plate integrity damage | Lever Rifle rule |
| Polearm Mode 2 Sweep HP | Strictly `0.0f` boss HP damage; heavy plate shatter | `DESIGN.md` / `PolearmSpin` |
| Polearm Mode 3 Front Spin | Projectiles ONLY (`0.0f` boss HP, `0.0f` plate damage) | `DESIGN.md` / `PolearmSpin` |
| Rifle Lever Release Gate | Must release `Trigger` after `RifleLeverGesture` | `native/rifle_handling.hpp` |
| Stick Locomotion | `TouchPlusInput::kAllowStickLocomotion == false` | `quest3_controls.hpp` |

---

## 4. Controls Mapping (Meta Quest 3 Touch Plus)

- **Right `Grip` / Left `Grip`**: Hold weapon / brace 2H polearm shaft or rifle foregrip (`brace_snap` haptic).
- **Right `Trigger` / Left `Trigger`**:
  - **Sword / Braced Polearm**: Hold `Trigger` during wind-up to charge `Lv1 -> Lv2 -> Lv3` (`"charge_tier"` haptics); release into a deliberate 6DoF cut to unleash True Charged Slash.
  - **Pistol**: Fire chambered round (or `0`-cost Free Riposte after Bolt-Catch).
  - **Braced Lever Rifle**: Pull to fire; hold `Trigger` while stroking down-and-back for `RifleLeverGesture` (`lever_snap`); release `Trigger` to clear the Release Gate before firing again.
- **`A` (Right) / `X` (Left)**: Cycle the 5 `vesper::Ammo` cartridge types (`Plain -> Heavy -> Cinder -> Bile -> Aether`).
- **`B` (Right) / `Y` (Left)**: Toggle Pistol round-preserving cylinder latch (`cylinder_click`) or swap weapon with nearest Quest 3 optical holster (`holster_swap`).
- **Physical Body**: Crouch `<= 1.15 m` under Horizontal Limb Sweeps; sidestep `>= 16 cm` out of Floor Slam Zones.

---

## 5. Verification Plan (`check_sim.cpp`)

Compiled with `c++ -std=c++20 -O2 -Wall -Wextra -Werror`:
1. Full `24/24` `kRoster24` instantiation, equipping, class invariants, and per-weapon traits.
2. All 4 breakable Colossus parts (`CenserCrown`, `LeftGauntlet`, `RightGauntlet`, `LanternHeart`), outer plate shatter -> `toppled = true` stagger, `LanternHeart` `2.25x` weak-point crit multiplier, and Phase 1 -> Phase 2 transition.
3. 3-Tier True Charged Slash (`Lv1 -> Lv2 -> Lv3`) on both Swords and 2H-braced Polearms, verifying `"charge_tier"` Touch Plus haptics at each tier and `2.4x` part-break damage at `Lv3` (and rejecting unbraced polearms or non-deliberate wiggles).
4. Quest 3 Touch Plus `kAllowStickLocomotion == false`, `A/X` 5-ammo cycling, `B/Y` round-preserving cylinder latch & Chest/Hip optical holster swaps, and `TrackingVolume` + `0.35 s` IMU grace.
5. `PlayspaceLocomotion`: physical crouch (`<= 1.15 m`) ducking Horizontal Limb Sweeps, physical sidestep (`>= 16 cm`) exiting Floor Slam Zones (with head-turn invariance), and `frameChange()` invariance on STAGE moves.
6. 6 Pistols (`4/5/6/8/10/12` round-preserving cylinders + Bolt-Catch `0`-cost Free Riposte against boss lantern volleys).
7. 6 Polearms strictly 2H braced 3-mode via `PolearmSpin` (Fluid Cut, strictly `0.0 HP` Mode 2 plate-shatter sweep that can topple the boss, projectile-only Mode 3 front spin).
8. 6 Lever-Action Rifles strictly foregrip-braced + `Trigger`-held manual `RifleLeverGesture` + strict Trigger Release Gate + piercing plate-break bonus.
