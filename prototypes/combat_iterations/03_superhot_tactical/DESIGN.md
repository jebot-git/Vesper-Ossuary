# Iteration 03 — Stillness & Glass (6DoF Motion-Driven Time-Dilation × 24-Weapon Tactical Ossuary)

## 1. Core Fantasy & Tactical Loop

**Stillness & Glass** fuses SUPERHOT VR's continuous 6DoF motion-driven time-dilation with Vesper Ossuary's 24-weapon CC0 Infirmary Relic arsenal and strict room-scale physical locomotion.

- **Time moves only as fast as your body moves.** Standing still inside the infirmary ward freezes incoming bone-shard danmaku into navigable glass ribbons (`time_scale = 0.04x`). Every deliberate physical choice—leaning through a volley, drawing a sidearm from a hip holster, cracking open a revolver cylinder, cycling a braced lever rifle, or sweeping a two-handed polearm—advances the world clock in exact proportion to real 6DoF velocity and weapon mass.
- **Mass & Capacity Are Time-Budget Economics.** In slow motion, a weapon's physical parameters from `kRoster24` directly govern how much world time an action spends:
  - Ultra-light blades (`vestry_shard` `0.65 kg`, `hourhand_rapier` `0.95 kg`) slice incoming danmaku bolts mid-air with minimal time advance.
  - High-capacity pistols (`vesper_bellows` 12-round, `borrowed_minute` 10-round) postpone the motion-time cost of opening and reloading a cylinder mid-volley, while `condemned_visage` (4-round) trades reload frequency for immediate high-caliber stagger.
  - Heavy braced lever rifles (`dolmen_oracle`, `abbey_positive`, `comet_brood`) cost more motion-time per draw and lever-cycle (`RifleLeverGesture`), but pierce lined-up slow-mo squads and shatter heavy guard in a single chambered round.
  - Two-handed polearms (`bone_ladder` `1.383 m` down to `merchant_scales` `1.071 m`) preserve Vesper's strict 3-mode separation: fluid cuts deal HP, sweeps deal 0 HP with massive guard shatter, and front `PolearmSpin` erects a projectile-only deflection shield.

---

## 2. Hard Design Point 1 — Continuous 6DoF Motion-Driven Time-Dilation

World simulation advances by `world_dt = real_dt * time_scale`, where `time_scale` is computed every frame from real 6DoF tracking in `SixDoFRig`:

| Motion Regime | Input Condition | World `time_scale` |
|---|---|---|
| **Tactical Stillness** | `v_eff <= 0.08 m/s` (no active action burst) | `0.04x` |
| **Smooth Ramp** | `0.08 m/s < v_eff < 1.35 m/s` | Smoothstep (`3t² - 2t³`) from `0.04x` to `1.00x` |
| **Full Real-Time** | `v_eff >= 1.35 m/s` | `1.00x` |

Where:
- `v_raw = rig.combinedMotionSpeed()` (`max(head_speed_mps, left.speed_mps, right.speed_mps)`), computed **after** `PlayspaceLocomotion::frameChange()` subtraction so stage origin shifts produce `0.000 m/s` and `0.04x` stillness (zero false motion-time spikes).
- **Mass-weighted inertia factor**: Moving a held weapon scales `v_eff` by `massTimeMultiplier(mass_kg)` (`0.82x` for ultra-light `<= 0.70 kg` daggers up to `1.28x` for heavy `3.60 kg` rifles).
- **Discrete Action Time Bursts**: Trigger pulls, holster draws/stows, cylinder open/load/close, lever strokes, and empty-hand bolt catches inject a short, decaying `action_burst_scale` weighted by weapon `mass_kg` so even stationary wrist actions cost real tactical time.

---

## 3. Hard Design Point 2 — Real Playspace Locomotion (`clearWalkingRoom`)

- **Zero artificial locomotion**: No thumbstick sliding, no button-dash, no teleport dodge.
- `PlayspaceLocomotion` solves the physical floor polygon and obstacles via `vesper::vr::clearWalkingRoom(...)` and clamps player head positions to the safe clear rectangle.
- **Physical Danmaku Weaving**: Enemies fire slow-motion bone-shard and cinder-bolt volleys along distinct spatial lanes (high head-level lanes, left/right flanking lanes, center chest lanes). The player physically:
  - **Leans / sidesteps** (`dodge_lean_active`, `>= 16 cm`) to slip between parallel bolt lanes.
  - **Ducks / crouches** (`crouched`, `y <= 1.15 m`) beneath high volleys.
  - **Steps / lunges** (`forward_lunge_active`, `>= 22 cm`) around cover pillars to enter each weapon's exact `length_m` melee reach.
- **`frameChange()` Invariance**: Calling `setStagePose(...)` and passing `frameChange()` into `SixDoFRig::update(...)` produces `0.0 m/s` false hand/head speed and keeps `time_scale == 0.04x`. Returning to `returnToStageAnchor()` yields `0.0 m` drift.

---

## 4. Hard Design Point 3 — Full 24-Weapon Roster & 4-Class Rules

All 24 `kRoster24` weapons are instantiated with their exact `length_m`, `mass_kg`, `capacity`, `base_damage`, `guard_pressure`, `posture_damage`, `min_cut_travel_m`, `parry_window_s`, and `per_weapon_trait`:

1. **6 Swords (`0..5`) — 1-Handed Precision & Mid-Air Bolt Slicing**
   - Deliberate cuts (`>= 95 ms`, `>= min_cut_travel_m`) and axial thrusts (`>= 9.5 cm`, `>= 55 ms`, `>= 3 samples`, pullback reset).
   - **Mid-Air Bolt Slice**: Sweeping the 3D blade segment `[grip, grip + forward * length_m]` within the blade's slice corridor (`parry_window_s` & `length_m` scaled) cleaves incoming enemy bolts in half (or reflects them on `QuickParryDagger` / `NeedleThrust`).
   - Light blades (`vestry_shard` `0.65 kg`, `hourhand_rapier` `0.95 kg`) advance world time significantly less per slice than heavier blades (`last_processional` `1.25 kg`).

2. **6 Polearms (`6..11`) — Strictly 2-Handed, 3-Mode Separation**
   - Requires `rig.two_handed_braced` (`both grips held`, `0.16 m <= brace_distance <= 0.95 m`). One-handed swings are rejected.
   - **Mode 1 — Fluid Cut / Thrust**: Deals HP + guard damage within exact `length_m` (`1.071 m`–`1.383 m`).
   - **Mode 2 — Around-Body / Overhead Sweep** (`PolearmSpin` horizontal arc): Deals **strictly 0 HP** (`hp_damage == 0`), massive guard shatter (`HookedScythe` & `CrookSnare` bonus).
   - **Mode 3 — Front `PolearmSpin` Shield** (`PolearmSpin::shield` + `intercept()`): **Projectile-only** front deflection (0 melee HP; `TwinBladeSpin` widens `shieldRadius`).

3. **6 Pistols (`12..17`) — Round-Preserving Cylinders & 5 `vesper::Ammo` Types**
   - Exact capacities: `4` (`condemned_visage`), `5` (`pilgrims_compass`), `6` (`baroness_glass`), `8` (`sigil_fingers`), `10` (`borrowed_minute`), `12` (`vesper_bellows`).
   - Uses `vesper::vr::pistol::headSlot` / `loadSlot`. Opening the cylinder preserves all unfired chambers; loading inserts `vesper::Ammo` (`Plain`, `Heavy`, `Cinder`, `Bile`, `Aether`) into `loadSlot`; closing preserves live rounds.
   - High-capacity cylinders fire more shots before paying the slow-mo reload motion-time cost.
   - **Empty-Hand Bolt Catch**: An empty hand (`equipped_weapon == -1`) squeezing grip near an incoming slow-mo bolt catches it mid-air and can hurl it back along the hand's velocity vector.

4. **6 Lever-Action Rifles (`18..23`) — Foregrip-Braced, Side-Port Loaded, Manual Lever**
   - Strictly requires `rig.two_handed_braced` to fire and cycle. Unbraced firing is rejected.
   - Side-port loads individual `vesper::Ammo` rounds up to `capacity` (`4`–`6`).
   - Firing empties the chamber; player must hold trigger and execute a physical `vesper::vr::RifleLeverGesture` stroke (down `>= 8 cm` and back `< 2 cm`), then release trigger before firing the next chambered round.
   - Heavy rifles (`dolmen_oracle`, `abbey_positive`, `comet_brood`, `triune_obelisk`) pierce multiple slow-mo enemies along the shot ray; `rook_of_frost` (`0.795 m`, `2.75 kg`) minimizes rifle motion-time cost in tight cover.

---

## 5. Verification Harness (`check_sim.cpp`)

`check_sim.cpp` validates:
1. Motion-to-time-scale curve: near-still (`<= 0.08 m/s` -> `0.04x`), smooth intermediate ramp, full active (`>= 1.35 m/s` -> `1.00x`), and mass-dependent motion-time cost (`vestry_shard` < `abbey_positive`).
2. `PlayspaceLocomotion` + `clearWalkingRoom` slow-mo physical weave (lateral lean + crouch) through a multi-lane danmaku volley with 0 damage taken, plus `frameChange()` hand-reframe invariance (`0.000 m/s`, `0.04x`, `0.0 m` anchor drift).
3. Mid-air bolt slice with light sword (`vestry_shard`) and mid-air bolt catch & throw-back with empty hand.
4. All 4 Vesper weapon class rules strictly enforced:
   - Sword deliberate cut/thrust & slice
   - Polearm 2-handed requirement + 3-mode separation (fluid HP cut / 0-HP guard sweep / projectile-only front `PolearmSpin`)
   - Pistol round-preserving cylinder open/load/close across all 6 capacities (`4, 5, 6, 8, 10, 12`) & all 5 `vesper::Ammo` types, plus 12-round reload-delay advantage
   - Rifle 2-handed brace requirement, side-port load, `RifleLeverGesture` cycle + trigger-release lock, and slow-mo multi-target squad pierce (`dolmen_oracle`)
5. Full 24-weapon sweep exercising every single entry in `kRoster24` (`0..23`) with its real `length_m`, `mass_kg`, `capacity`, and `per_weapon_trait`, plus physical holster swap time-cost.
