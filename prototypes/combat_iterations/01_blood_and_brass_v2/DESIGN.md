# Iteration 01 — Blood & Brass v2 (6DoF Room-Scale Ultrakill × 24-Weapon Arsenal)

**Blood & Brass v2** evolves the *ULTRAKILL*-inspired Vesper Ossuary combat loop onto **100% physical 6DoF VR controls**, **real room-scale playspace locomotion** (`PlayspaceLocomotion` / `clearWalkingRoom` — zero artificial WASD or button-dash), and the **complete 24-weapon CC0 Infirmary Relic roster** (`kRoster24`: 6 Swords, 6 Polearms, 6 Pistols, 6 Lever-Action Rifles) with **per-weapon Freshness** and 24 unique weapon traits.

---

## 1. The Three Hard Design Points

### 1.1 True 6DoF Physical Controls (`SixDoFRig`)
Every combat action is driven by tracked 6DoF head and hand poses, velocities, and native Vesper gesture recognizers — never abstract buttons:
- **One-Handed Swords (6)**: Deliberate 6DoF cuts (`SixDoFHandState::cut_qualified`: `>= 95 ms`, coherent travel `>= min_cut_travel_m`, up to `+50%` power on long fluid arcs), axial thrusts (`thrust_qualified`: `>= 9.5 cm`, `>= 55 ms`, `>= 3` samples, `>= 6 cm` pullback reset), committed-cut **`+PARRY`** against active melee tells or marked bolts within each sword's `parry_window_s`, and Sword × Pistol **`+PROJECTILE BOOST`**.
- **One-Handed Pistols (6)**: Physical sideways wrist flick opens/closes the cylinder while preserving loaded rounds across each pistol's real Night Study capacity (**4, 5, 6, 8, 10, 12** via `vesper::vr::pistol::headSlot/loadSlot`) and all 5 `vesper::Ammo` types (`Plain`, `Heavy`, `Cinder`, `Bile`, `Aether`). Physical off-hand upward/forward flick tosses up to 4 consecrated **Votive Coins** along the hand's velocity vector for **`+RICOSHOT`** chaining. Physical bolt interception catches marked enemy bolts, chambers `+1` round, and charges a free Ivory Riposte (**`+COUNTER RICOSHOT`**).
- **Two-Handed Polearms (6)**: Strict two-hand brace (`SixDoFRig::two_handed_braced`) and strict **3-mode separation**:
  1. **Long fluid cut** (`cut_qualified` while braced): deals HP damage + guard pressure (and unleashes **`+SPIN SHOCKWAVE`** + close-range blood heal when spin-charged).
  2. **Broad around-body / overhead sweep** (`PolearmSpin` horizontal revolution): deals **strictly `0.0` HP damage**, shattering enemy guard (**`+GUARD SHATTER`**, `2.0×` stagger multiplier, `60 ms` hitstop).
  3. **Front pinwheel spin** (`PolearmSpin::shield`): intercepts **incoming projectiles ONLY** (**`0.0` HP / `0.0` guard damage**), awarding **`+SPIN DEFLECT`** and charging the next fluid cut.
- **Two-Handed Lever-Action Rifles (6)**: Strict foregrip brace (`SixDoFRig::bracePair()`), side-port single-round loading (`4..6` capacity), coloured side ammo glyphs (`P H C B A`), and physical manual lever cycle via **`vesper::vr::RifleLeverGesture::sample(...)`** (trigger held + empty chamber + out-and-back stroke + trigger release gate before firing). Clean lever cycling inside the post-shot window awards **`+LEVER SNAP`** (`+15%`–`+25%` overcharge). Piercing Choir Lance shots through airborne Votive Coins trigger **`+RAILCOIN`** (`2.5×` double-hit + `75 ms` hitstop).
- **Physical Hip/Shoulder Holster Quick-Swaps**: Reaching to `LeftHip`, `RightHip`, `BackLeft`, or `BackRight` (`SixDoFRig::tryHolsterSwap`) physically swaps weapons, refreshes inactive weapon Freshness, and triggers **`+ARSENAL SWITCH`** after a parry, catch, or physical evade.

### 1.2 Real Room-Scale Playspace Locomotion (`PlayspaceLocomotion`)
- **Zero artificial locomotion**: No WASD, no stick-sliding, and no button-dash.
- **Clear Walking Room**: `PlayspaceLocomotion::configure` solves `clearWalkingRoom(room, stage, start_head, clearance)` and clamps real physical movement to safe STAGE bounds.
- **Physical Blood-is-Fuel Spacing (`<= 2.4 m`)**: Players physically walk or forward-lunge (`forward_lunge_active`, `>= 22 cm`) inside STAGE to close within `2.4 m` of an enemy so ichor splashes heal HP up to `100 - hard_damage`.
- **Physical Evasion I-Frames (`+EVADE`)**: Timed lateral sidestep (`dodge_lean_active`, `>= 16 cm`) or physical duck (`crouched`, head `y <= 1.15 m`) grants `0.22 s` of physical evasion i-frames, negating incoming hits and awarding `+EVADE` style.
- **Stage `frameChange()` Invariance**: Room transitions via `setStagePose()` feed `frameChange()` into `SixDoFRig::update()`, guaranteeing `0.0 m/s` false hand velocity and `0` false cuts/thrusts.

### 1.3 Full 24-Weapon Arsenal & Per-Weapon Freshness
- **Per-Weapon Freshness (`24` independent slots)**: Unlike class-only freshness, every single weapon in `kRoster24` tracks its own freshness (`FRESH 1.50×` → `USED 1.00×` → `STALE 0.50×` → `DULL 0.00×`). Swapping from one sword to a *different* sword (or any of the other 23 weapons) immediately grants `1.50×` Fresh style while recovering all 23 inactive weapons.
- **24 Distinct Per-Weapon Traits**:
  - **Swords**: `NeedleThrust` (rapier `0.135s` parry + `+35%` thrust crit), `CenserTaper` (`+0.18m` reach + `+20%` parry counter), `CrescentHook` (`+45%` guard shred), `BelliedCut` (`+15%` cut + wider boost), `SerratedBleed` (`+35%` Blood-is-Fuel heal), `QuickParryDagger` (`0.145s` parry + `+25%` parry style).
  - **Polearms**: `LongReachPike` (`1.383m` reach + lunge bonus), `HookedScythe` (`+35%` sweep guard strip), `TwinBladeSpin` (`+0.25m` spin shield + `+20%` shockwave), `CrookSnare` (`+1.5s` stagger duration), `ShearCleaver` (`+30%` guard shatter + `+15%` cut), `ArmorChisel` (`+30%` staggered/armored pierce).
  - **Pistols**: `BalancedSix` (6-rd, `+0.18m` catch disk), `TenRoundDrum` (10-rd, rapid indexing `+10%` style), `QuadMagnum` (4-rd, `+50%` stagger / `+25%` dmg), `CompassSight` (5-rd, `+30%` ricoshot crit), `SootScatter` (8-rd, `+25%` close ichor + coin assist), `TwelveFanFire` (12-rd, slow freshness decay `-0.14`).
  - **Rifles**: `HeavyBlunderLance` (6-rd, `+30%` guard + primary AoE), `FrostLodestone` (5-rd, `1.25s` lever-snap window + `1.25×` overcharge), `CrankVolley` (4-rd, `+35%` overcharged dmg), `OraclePierce` (4-rd, `+25%` pierce + `+20%` railcoin), `CompactCarbine` (6-rd, `0.795m`, `+30%` close blood heal), `TriuneHarpoon` (5-rd, `+30%` primary weak-point crit).

---

## 2. Style Ranks, Blood-is-Fuel & Hard Damage

- **8 Style Ranks**: `D` (0), `C` (150), `B` (350), `A` (650), `S` (1050), `SS` (1550), `SSS` (2200), `ULTRAKILL` (3000).
- **Hard Damage**: Taking damage locks `40%` as Hard Damage (minimum playable cap `25 HP`). Decays after `0.85 s` grace scaled by Style Rank (`1.0×` at `D` → `4.0×` at `SSS` → instant clear at `ULTRAKILL`), or instantly cleared by `+PARRY` / `+COUNTER RICOSHOT`.
- **Hitstop**: `+PARRY` (`70 ms`), `+PROJECTILE BOOST` (`55 ms`), `+GUARD SHATTER` (`60 ms`), `+RAILCOIN` (`75 ms`).

---

## 3. Build & Verification

```bash
c++ -std=c++20 -O2 -Wall -Wextra -Werror \
    -I native -I /home/blux/de-xr/Iron-Soldier-XR/include \
    prototypes/combat_iterations/01_blood_and_brass_v2/check_sim.cpp \
    -o /tmp/check_iter01 && /tmp/check_iter01
```
