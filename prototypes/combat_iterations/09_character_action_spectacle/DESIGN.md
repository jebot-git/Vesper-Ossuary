# Iteration 09 — Ossuary Stylish Action (*Devil May Cry* × *Bayonetta* × *Metal Gear Rising* in 6DoF Room-Scale VR)

## 1. Core Combat Fantasy & Pillar Alignment

**Ossuary Stylish Action** fuses high-expression character-action combat (*Devil May Cry*, *Bayonetta*, *Metal Gear Rising: Revengeance*) with Vesper Ossuary's physical 6DoF room-scale VR weapon contract. Every stylish expression is earned through genuine physical body movement inside the Quest 3 `clearWalkingRoom` playspace and deliberate 6DoF weapon handling across all `24/24` CC0 Infirmary Relic weapons (`kRoster24`) — with **zero artificial thumbstick locomotion** (`TouchPlusInput::kAllowStickLocomotion == false`).

### Hard Design Pillars

1. **Bayonetta Witch Time (Real Playspace Last-Second Evade)**:
   - Physical sidestep (`>= 16 cm` lateral displacement from neutral anchor) or physical crouch (`<= 1.15 m` HMD height) inside `PlayspaceLocomotion` (`clearWalkingRoom`) executed within the **final `140 ms`** before an enemy strike or projectile lands triggers **Ossuary Witch Time**.
   - **Effect**: World time scales to **`0.22x`** for **`2.6 s`** real time while the player's 6DoF hands, weapon swings, shots, and real playspace walking stay at **`1.0x`**. Violet-gold screen tint activates, dual-hand Touch Plus `"witch_time"` haptics fire, the evaded strike/bolt deals **`0` HP damage**, and the Style meter surges (`+WITCH TIME`).
   - Early sidesteps/crouches outside the final `140 ms` window still safely evade dodgeable tackles (`0` HP damage, standard evade) without triggering Witch Time.

2. **DMC Stylish Rank (`D -> C -> B -> A -> S -> SS -> SSS`) + Launchers, Air-Juggles, Exceed, Royal Guard & Ascension**:
   - **Stylish Rank Progression**: Continuous style score maps across `None -> D (40) -> C (110) -> B (200) -> A (310) -> S (430) -> SS (560) -> SSS (680)`. Repeating the same `(MoveKind, weapon_index)` decays style gain (`1.0x -> 0.55x -> 0.25x -> 0.10x`); taking damage drops rank sharply.
   - **Launcher & Air-Juggle**: An upward 6DoF Sword cut (`cut_dir.y >= 0.45`) or 2H braced Polearm fluid upswing (`cut_dir.y >= 0.40`, non-spin) against a guard-broken (or Witch-Time-exposed) enemy launches them into **`Airborne`** (`altitude_m > 0`). Rapid off-hand **Pistol Juggle Shots** (supporting all `4/5/6/8/10/12` cylinders and all 5 `vesper::Ammo` types) sustain altitude and climb Style rank (`+AIR JUGGLE`); aerial melee cuts extend the juggle (`+AERIAL RAVE`).
   - **Royal Guard / Royal Release**: Presenting a 6DoF Sword guard (`<= 42 deg` alignment) or 2H Polearm front pinwheel (`PolearmSpin::shield`) within **`100 ms`** of impact banks `1` **`RoyalCharge`** pip (up to `4` pips), negates damage (`0` HP), fires `"parry_clang"` haptics, and builds Style + Ascension. Spending all banked pips via an axial thrust (`>= 9.5 cm`, `>= 55 ms`, `>= 3` samples) or a foregrip-braced Lever Rifle shot unleashes **`+ROYAL RELEASE`** (`1.0 + 0.85 * pips` damage multiplier, instant guard shatter).
   - **Exceed Edge & Ossuary Ascension (Devil Trigger)**:
     - **Exceed Edge**: Pulling `Trigger` at sword-cut apex revs **`+EXCEED`** (up to `3` stacks, `"exceed_rev"` haptic). The next sword cut consumes a stack for a **`1.45x`** flame cut (`+EXCEED CUT`) with bonus guard pressure.
     - **Ossuary Ascension**: Filling `ascension_gauge` (`0..100`, activatable at `>= 50`) unlocks simultaneous **`A+B`** (Right) or **`X+Y`** (Left) activation: **`1.35x`** damage, **`1.50x`** guard crush, **`+8.0 HP/s`** passive HP regeneration, and dual-hand `"ascension_burst"` haptics until the gauge drains.
   - **Seamless Mid-Combo 24-Weapon Swaps (`+SWITCH CANCEL`)**:
     - Physical Quest 3 ergonomic Hip/Chest sling swaps (`Q3HolsterSlot`: `LeftHip`, `RightHip`, `ChestLeft`, `ChestRight`) or `B`/`Y` quick-draw swaps mid-combo across all `24/24` `kRoster24` weapons award **`+SWITCH CANCEL`**, reset move-repeat decay, and fire `"holster_swap"` haptics.

3. **Quest 3 Touch Plus Controls + Real Playspace Locomotion + Strict 4-Weapon Rules**:
   - **Controls**: `quest3::Quest3Rig` (`kAllowStickLocomotion == false`, `TrackingVolume` optical + `0.35 s` IMU grace, `HapticQueue` LRA cues).
   - **Playspace Invariance**: `PlayspaceLocomotion` enforces `clearWalkingRoom` bounds and subtracts `frameChange()` on every stage pose update so platform/room shifts never trigger false cuts, thrusts, spins, or Witch Time evades.
   - **Strict 4-Weapon Contract across `24/24` `kRoster24` Weapons**:
     - **6 Swords**: Deliberate cuts (`>= 95 ms`, `min_cut_travel_m`, coherent arc; wrist jitter rejected), axial thrusts (`>= 9.5 cm`, `>= 55 ms`, `>= 3` samples, `6 cm` pullback reset), 6DoF Royal Guard parries, upward Launcher cuts, Exceed rev.
     - **6 Pistols**: Round-preserving `4/5/6/8/10/12` cylinders (`pistol::loadSlot`), all 5 `vesper::Ammo` types (`Plain`, `Heavy`, `Cinder`, `Bile`, `Aether`), physical bolt-catch interception (`+1` round up to capacity + `0`-round Free Riposte), and rapid Air-Juggle shots.
     - **6 Polearms**: Strictly 2H braced (`twoHandedBraced()` required for controlled attacks). **Mode 1**: Braced fluid cut / upward launcher (`!winding && !shield`). **Mode 2**: Broad around-body/overhead `PolearmSpin` revolution -> strictly **`0.0` HP damage**, heavy guard shatter only. **Mode 3**: Front pinwheel `PolearmSpin::shield` -> **projectile-only** deflection (`0.0` HP and `0.0` guard damage to enemies; banks Royal Guard if within `100 ms`).
     - **6 Lever-Action Rifles**: Strictly foregrip-braced (`twoHandedBraced()`), single-round side-port loading, manual `RifleLeverGesture` while `Trigger` is held on empty chamber, and strict **trigger-release gate** before firing the newly chambered round.

---

## 2. Touch Plus Control Mapping

| Input | Left Controller (`X`/`Y`) | Right Controller (`A`/`B`) |
|---|---|---|
| **Index Trigger** | Fire off-hand Pistol (Juggle / Riposte) / Sword Exceed rev | Sword Exceed rev at cut apex / Fire Rifle (release-gated) / Hold for `RifleLeverGesture` |
| **Side Grip** | Hold weapon / Foregrip brace (2H Polearm & Rifle) | Hold weapon / Primary grip brace (2H Polearm & Rifle) |
| **`A` / `X` (Primary)** | Cycle `vesper::Ammo` (`P -> H -> C -> B -> A`) / Load Pistol or Rifle | Cycle `vesper::Ammo` (`P -> H -> C -> B -> A`) |
| **`B` / `Y` (Secondary)** | Quick-draw holster swap (`+SWITCH CANCEL`) / Toggle Pistol cylinder latch | Quick-draw holster swap (`+SWITCH CANCEL`) |
| **`A+B` or `X+Y` Chord** | Activate **Ossuary Ascension** (when `ascension_gauge >= 50`) | Activate **Ossuary Ascension** (when `ascension_gauge >= 50`) |
| **Physical Body (STAGE)** | Real sidestep (`>= 16 cm`) / crouch (`<= 1.15 m`) -> **Witch Time** in final `140 ms` | Zero thumbstick locomotion (`kAllowStickLocomotion == false`) |

---

## 3. Simulation Architecture (`sim.hpp`)

- Namespace: `vesper::vr::combat_iter::iter09`
- Primary class: `StylishActionSim`
- Enemies: Up to `3` active stage combatants (`EnemySlot::Center`, `Left`, `Right`) with full `hp`, `guard`, `guard_broken`, `airborne`, `altitude_m`, `air_vel_y`, `juggle_hits`, `active_attack`, `attack_remaining_s`, `telegraph_s`, and `evaded_by_witch_time`.
- Projectiles: World-space `ActionBolt` list with `pos`, `vel`, `radius`, `marked_catchable`, `evaded_by_witch_time`, `deflected_by_spin`, `caught_by_pistol`, and `timeToPlayer(head_pos)`.
- Deterministic fixed-step simulation (`dt = 1/90 s`), `0` external runtime dependencies beyond `native/` and `Iron-Soldier-XR/include`.
