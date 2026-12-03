# Iteration 07 — Ossuary Freeflow & Guard-Rail Crawler

*Until You Fall* × *Batman: Arkham Shadow* × Vesper Ossuary 2-Metre Square Dungeon Crawler

---

## 1. Design Thesis

Iteration 07 fuses three complementary VR combat pillars inside Vesper Ossuary's 2-metre square dungeon grid:

1. **Readable Directional Guard Rails & Signed Counter Sequences (*Until You Fall*)**:
   - Incoming melee strikes project an amber world-space `BLOCK` rail (`DiagonalLeft`, `DiagonalRight`, `Vertical`, `Horizontal`).
   - Aligning a 6DoF Sword or braced 2H Polearm within `<= 42 deg` of the rail axis (using `|dot|` so either end up is valid) locks **`HOLD`** (`rail_lock` Touch Plus haptic) and remembers the lock through the final `100 ms` of the wind-up.
   - Meeting impact while locked confirms **`PARRY`** (`parry_clang` haptic, `65 ms` hitstop, guard damage, Freeflow Combo increment, and Relic Surge charge).
   - Shattering an enemy's guard (`guard <= 0`) opens a timed **Signed Counter Sequence** of 3–4 sequential world-space `CUT` marks (signed direction within `<= 49 deg`) and inward axial `THRUST` arches (`>= 9.5 cm`, `>= 55 ms`, `>= 3` samples). Completing marks deals heavy counter damage and charges the **Relic Surge** meter (`0..100`, unleashed with `A+B` or `X+Y`).

2. **Freeflow Turn-Taking, Dual-Counters & Instant Takedowns (*Batman: Arkham Shadow*)**:
   - Up to three ossuary residents occupy the 2-metre encounter square on readable bearings: `Lead` (`0 deg`), `FlankerL` (`-58 deg`), and `FlankerR` (`+58 deg`).
   - A turn-taking director paces alternating beats so the player can answer an opening before the next resident claims a beat.
   - Synchronized **Dual-Counter** windows present two simultaneous amber rails from two residents; the player blocks both at once with dual-wielded 1H weapons (Left hand on rail 1, Right hand on rail 2) or a wide braced 2H Polearm guard, earning `+2` combo, bilateral `parry_clang` haptics, and heavy dual guard shatter.
   - Maintaining an unbroken **Freeflow Combo** unlocks an instant **Takedown** finisher at `>= 5x` combo (triggered via `thumbstick_click` + deliberate melee stroke against an in-reach resident, consuming `5` combo to deal lethal finisher damage, bilateral `limb_sever` haptics, and Relic Surge burst).

3. **Quest 3 Touch Plus Controls, Real Playspace Locomotion & Full 24-Weapon Vesper Roster**:
   - Uses `quest3::Quest3Rig` with `kAllowStickLocomotion == false` (no thumbstick sliding), `A/X` cycling all 5 `vesper::Ammo` types (`Plain`, `Heavy`, `Cinder`, `Bile`, `Aether`), `B/Y` toggling pistol cylinder latch (round-preserving) or Quest 3 tracked holster swap (`LeftHip`, `RightHip`, `ChestLeft`, `ChestRight`), and inside-out optical tracking + `0.35 s` IMU grace window.
   - Uses `PlayspaceLocomotion` (`clearWalkingRoom`) for physical sidestep leans (`>= 16 cm` into teal clearance with head-turn-invariant dodge axis and earned-dodge retention through impact), physical crouch (`<= 1.15 m`), and `frameChange()` invariance on STAGE moves.
   - Strictly enforces all four Vesper weapon rules across all `24/24` `kRoster24` relics:
     - **6 Swords**: Deliberate cuts (`>= 95 ms`, weapon `min_cut_travel_m`, anti-oscillation), axial thrusts (`>= 9.5 cm`, `6 cm` pullback), and `<= 42 deg` guard-rail parries.
     - **6 Pistols**: Night Study round-preserving cylinders (`4, 5, 6, 8, 10, 12`), `B/Y` latch toggle, and physical **Bolt-Catch Free Riposte** (`+1` chambered up to capacity, free aimed return consuming `0` cylinder rounds).
     - **6 Polearms**: Strictly 2H braced (`Grip` on both hands, `0.16..0.95 m` span) and strictly 3-mode via `vesper::vr::PolearmSpin`:
       1. Fluid Cut (HP + guard damage).
       2. Overhead / Around-Body Sweep (`0.0 HP` damage strictly, heavy guard depletion).
       3. Front Spin Shield (intercepts incoming projectiles ONLY; `0.0 HP` and `0.0 guard` to enemies).
     - **6 Lever-Action Rifles**: Strictly foregrip-braced (`Grip` on both hands), side-port single-round loading, `Trigger`-held manual `vesper::vr::RifleLeverGesture` (`lever_snap` haptic), and mandatory **Trigger Release Gate** before firing the newly chambered round.

---

## 2. Encounter Spatial Layout (2-Metre Square)

| Slot | Resident | Bearing | World Position (m) | Role |
|---|---|---|---|---|
| `Lead` (0) | Ossuary Sovereign | `0 deg` | `(0.00, 0.0, -1.95)` | Heavy rail striker & guard-break anchor |
| `FlankerL` (1) | Ink Orderly | `-58 deg` | `(-1.65, 0.0, -1.03)` | Left flanker, Dual-Counter partner & tackle rusher |
| `FlankerR` (2) | Brass Kiru | `+58 deg` | `(1.65, 0.0, -1.03)` | Right flanker, Dual-Counter partner & volley shooter |

Player stands inside a `3.2 m x 3.2 m` STAGE cleared via `vesper::vr::clearWalkingRoom` around `(0.0, 1.66, 0.0)`.

---

## 3. Core Constants & Contracts

| Mechanic | Threshold / Rule | Source Contract |
|---|---|---|
| Guard Rail `HOLD` alignment | `<= 42.0 deg` (`|dot| >= cos(42 deg)`) | `combat/player-weapons.md` |
| Guard Rail `HOLD` memory | `100 ms` through wind-up release | `combat/player-weapons.md` |
| Signed Counter `CUT` tolerance | `<= 49.0 deg` (signed `dot >= cos(49 deg)`) | `combat/player-weapons.md` |
| Signed Counter `THRUST` depth | `>= 9.5 cm` axial, `>= 55 ms`, `>= 3` samples | `combat/player-weapons.md` |
| Counter mark deadline | `>= 1.20 s` per mark (`+0.65 s` on mark 0) | `combat/player-weapons.md` |
| Tackle lateral dodge clearance | `>= 16.0 cm` into teal clearance; axis fixed at tell | `combat/player-weapons.md` |
| Physical crouch threshold | `head_height_m <= 1.15 m` | `roster_24.hpp` |
| Freeflow Takedown threshold | `freeflow_combo >= 5` | Iteration 07 Freeflow spec |
| Relic Surge unleash | `relic_surge >= 100.0` + (`A+B` or `X+Y`) | Iteration 07 Surge spec |
| Polearm Mode 2 sweep HP | Strictly `0.0f` HP damage | `DESIGN.md` |
| Polearm Mode 3 front spin | Projectiles only (`0.0f` HP, `0.0f` guard) | `DESIGN.md` |
| Rifle lever release gate | Must release `Trigger` after `RifleLeverGesture` | `native/rifle_handling.hpp` |

---

## 4. Controls Mapping (Meta Quest 3 Touch Plus)

- **Right `Grip` / Left `Grip`**: Hold weapon / brace 2H foregrip or polearm shaft (`brace_snap` haptic).
- **Right `Trigger` / Left `Trigger`**: Fire pistol/rifle; hold weapon-hand `Trigger` while braced to cycle `RifleLeverGesture`.
- **`A` (Right) / `X` (Left)**: Cycle the 5 `vesper::Ammo` cartridge types (`P / H / C / B / A`).
- **`B` (Right) / `Y` (Left)**: Toggle pistol cylinder latch (preserving loaded rounds, `cylinder_click`) or swap weapon with nearest Quest 3 optical holster (`holster_swap`).
- **`A+B` (Right) or `X+Y` (Left)**: Unleash **Relic Surge** when meter is at `100%` (`rune_complete` on both hands).
- **Thumbstick Click**: Arm/execute **Freeflow Takedown** (`>= 5x` combo) on a deliberate melee stroke. Thumbstick axes are strictly unused (`kAllowStickLocomotion == false`).

---

## 5. Verification Plan

`check_sim.cpp` verifies every mechanic headlessly with `-std=c++20 -O2 -Wall -Wextra -Werror`:
1. All `24/24` `kRoster24` weapons instantiate, equip, and execute their class-specific rules and per-weapon traits.
2. Guard Rail `HOLD` (`<= 42 deg`, `rail_lock`), `100 ms` memory, `PARRY` (`parry_clang` + hitstop), and misaligned failure (`> 42 deg`).
3. Signed Counter Sequence (3–4 sequential `CUT` within `49 deg` rejecting wrong-sign cuts + axial `THRUST >= 9.5 cm`) building Relic Surge to `100%` and unleashing via `A+B` / `X+Y`.
4. Freeflow turn-taking across 3 residents (`Lead`, `FlankerL`, `FlankerR`), **Dual-Counter** (both dual-wield and wide 2H polearm guard), and `>= 5x` combo instant **Takedown**.
5. Quest 3 Touch Plus `kAllowStickLocomotion == false`, `A/X` 5-ammo cycling, `B/Y` round-preserving cylinder latch & optical holster swap, inside-out `TrackingVolume` + `0.35 s` IMU grace window.
6. `PlayspaceLocomotion` (`clearWalkingRoom`, `>= 16 cm` teal clearance dodge with head-turn invariance & center-return retention, physical crouch `<= 1.15 m`, `frameChange()` invariance).
7. Pistol `4/5/6/8/10/12` round-preserving cylinders + Bolt-Catch Free Riposte (`0` rounds spent).
8. Polearm strict 2H bracing + 3-mode `PolearmSpin` (Fluid Cut, strictly `0.0 HP` sweep, projectile-only front spin).
9. Lever Rifle strict foregrip bracing + `Trigger`-held `RifleLeverGesture` + mandatory Trigger Release Gate.
