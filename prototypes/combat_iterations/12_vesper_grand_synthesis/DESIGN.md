# Iteration 12 — Vesper Grand Synthesis

**Production-Candidate Hybrid** uniting the strongest VR-native combat mechanics from Iterations 01–11 into one cohesive, Quest 3–first dungeon-crawler combat loop for **Vesper Ossuary**.

---

## 1. Design Thesis

Earlier iterations isolated individual pillars—close-range blood healing, posture duels, tactical slow-motion, anatomical weak points, 3D rune casting, directional guard rails, freeflow weapon swapping, and tactile firearm/polearm handling. **Iteration 12 (Vesper Grand Synthesis)** fuses only the mechanics that reinforce each other inside a physical **2 m x 2 m dungeon square** with zero artificial thumbstick locomotion:

1. **Readable Single-Focus Defense**:
   - Every incoming melee threat projects an amber world-space **`BLOCK` rail** (`Vertical`, `Horizontal`, `DiagonalLeft`, `DiagonalRight`).
   - Aligning the held weapon axis within **`<= 42 deg`** snaps the rail to gold **`HOLD`** lock and triggers a Touch Plus **`rail_lock`** haptic.
   - Meeting impact within **`<= 110 ms`** triggers a **Perfect Parry**: **`parry_clang`** haptic, **`60 ms` hitstop**, heavy Posture/Guard shatter, and an immediate **Posture/Guard Break** opening.
2. **Expressive Aggression & Momentum (`Blood-is-Fuel` + `D -> SSS` Flow Rank)**:
   - Landing melee cuts, thrusts, close-range shots, runes, or finishers within **`<= 2.4 m`** splashes enemy ichor, healing the player (**Blood-is-Fuel**). Long-range hits (`> 2.4 m`) deal damage and build Flow but do not heal.
   - Continuous offensive variety drives a **`D -> C -> B -> A -> S -> SS -> SSS` Flow Rank**. Executing a mid-fight Quest 3 Chest/Hip sling swap (`B/Y` near a front-cone optical holster) and following up with the newly drawn weapon awards **`+ARSENAL SWITCH`** across all **24/24** Infirmary Relics.
3. **Tactical Focus Window (`0.30x` for `1.8 s`) + Free-Hand 3D Rune Casting**:
   - A last-second physical **sidestep** (`>= 16 cm` lateral displacement from the tell-locked neutral anchor) or physical **crouch** (`<= 1.15 m` HMD height) inside `clearWalkingRoom` within **`<= 140 ms`** of an incoming melee or projectile impact triggers a crisp **`0.30x` Focus Window** lasting **`1.8 s`**.
   - During Focus Window, enemy attacks and projectiles slow to `0.30x` while 6DoF hand tracking remains `1.0x`, creating a tactile pocket for counter-aiming, cylinder/side-port reloading, or **free-hand 3D Rune casting**:
     - **`Ignis`** (rising flame apex glyph with an empty hand): searing ember burst that deals fire damage, scorches guard, and opens the target's anatomical `WeakPoint`.
     - **`Vespera`** (horizontal crescent ward glyph with an empty hand): chilled ward pulse that staggers nearby threats, strips guard, and exposes `WeakPoint`.
4. **Anatomical Weak-Point Finisher**:
   - Guard-broken (`guard <= 0`) or Focus-exposed enemies reveal a physical 3D **`WeakPoint`** bound to identifiable anatomy (`sternum_pendulum`, `cervical_hinge`, `rib_casket`).
   - All four Vesper weapon classes have a dedicated, physically distinct finisher:
     - **Sword**: Deliberate axial **Thrust** (`>= 9.5 cm`, `>= 55 ms`, `>= 3` samples) piercing the `WeakPoint`.
     - **Pistol**: **Ivory Riposte** (bolt-catch `0`-cost Free Riposte or precision shot) through the `WeakPoint`.
     - **Polearm**: Foregrip-braced **Fluid Cut** (`Mode 1`) cleaving through the `WeakPoint`.
     - **Lever Rifle**: Foregrip-braced **Choir Lance** shot piercing the `WeakPoint`.

---

## 2. Quest 3 Touch Plus Controls & Real Playspace Locomotion

All inputs flow through `quest3::Quest3Rig` (`TouchPlusInput::kAllowStickLocomotion == false`) and `PlayspaceLocomotion` (`clearWalkingRoom`, `frameChange()` velocity subtraction):

| Control | Action |
|---|---|
| **Physical Walking (`clearWalkingRoom`)** | Real room-scale movement; `>= 16 cm` lateral sidestep or `<= 1.15 m` crouch within `140 ms` of impact triggers `0.30x` Focus Window (`1.8 s`). |
| **`Trigger` (Index Analog)** | Fire Pistol/Rifle; hold with empty hand to trace `Ignis` / `Vespera` 3D Rune; hold while braced on empty-chamber Rifle to perform manual `RifleLeverGesture`. |
| **`Grip` (Side Analog)** | Hold weapon / brace 2H Polearm or Lever Rifle foregrip (`brace_snap` bilateral haptic). |
| **`A` (Right) / `X` (Left)** | Cycle the 5 `vesper::Ammo` cartridge types (`Plain -> Heavy -> Cinder -> Bile -> Aether`). |
| **`B` (Right) / `Y` (Left)** | Near a front-cone optical holster (`LeftHip`, `RightHip`, `ChestLeft`, `ChestRight`): Chest/Hip sling swap (`holster_swap` haptic, primes `+ARSENAL SWITCH`). Otherwise with Pistol: open/close round-preserving cylinder (`cylinder_click` haptic). |
| **STAGE `frameChange()`** | Platform/room transitions are subtracted from previous hand and head poses so moving the STAGE origin induces `0.0 m/s` false velocity and never triggers false cuts, thrusts, or dodges. |

---

## 3. Strict 4-Class Vesper Weapon Contract (`24/24` `kRoster24`)

1. **6 Swords (`0..5`)** — *Hourhand Rapier, Last Processional, Pallid Moon, Sainted Sabre, Twilight Shear, Vestry Shard*:
   - Deliberate cuts require `>= 95 ms`, `>= min_cut_travel_m`, coherent non-oscillating travel (wrist-waggle deals `0.0 HP`).
   - Axial thrusts require `>= 9.5 cm` forward travel, `>= 55 ms`, `>= 3` samples, and `>= 6.0 cm` pullback before re-arming.
   - Directional parry against amber `BLOCK` rails (`<= 42 deg` lock, `<= 110 ms` Perfect Parry).
2. **6 Pistols (`12..17`)** — *Grafting Knuckle (6), Napbreaker (10), Breathmark Pistol (4), Azimuth Palm (5), Soot Cup (8), Offset Palm (12)*:
   - Exact `4 / 5 / 6 / 8 / 10 / 12` chamber cylinders indexed via `vesper::vr::pistol::headSlot` & `loadSlot`.
   - Opening/closing the cylinder preserves all loaded rounds (`B/Y` latch or sideways flick).
   - Intercepting a marked incoming projectile (`marked_catchable`) grants a **`0`-cost Free Riposte** (`free_riposte_ready`) that fires without consuming any cylinder round and triggers **Ivory Riposte** on an open `WeakPoint`.
3. **6 Polearms (`6..11`)** — *Bone Ladder, Merchant's Scales, Mourning Oar, Requiem Crook, Proscenium Shear-Halberd, Tithe Chisel*:
   - **Strictly 2H braced** (`q3.twoHandedBraced()`). Unbraced polearms cannot execute cuts, sweeps, or projectile spins.
   - Three mutually exclusive modes driven by `vesper::vr::PolearmSpin`:
     - **Mode 1 (Fluid Cut)**: Braced deliberate cut (`!winding && !shield`) -> HP + guard damage (+ Weak-Point Finisher).
     - **Mode 2 (Guard Sweep)**: Braced overhead/around-body revolution -> **`0.0 HP`** damage, heavy guard/posture shatter only.
     - **Mode 3 (Front Spin)**: Braced front pinwheel (`polearm_spin.shield`) -> **projectiles only** via `polearm_spin.intercept(...)` (`0.0 HP`, `0.0` guard damage to enemies).
4. **6 Lever-Action Rifles (`18..23`)** — *Abbey Positive (6), Chimes of Ice (5), Comet Brood (4), Dolmen Oracle (4), Rook of Frost (6), Triune Projector (5)*:
   - **Strictly foregrip-braced** (`q3.twoHandedBraced()`). Unbraced rifles refuse to fire or cycle.
   - Side-port loaded with selectable `vesper::Ammo`.
   - With an empty chamber, holding `Trigger` while executing a physical down-and-back stroke via `vesper::vr::RifleLeverGesture` chambers a round (`lever_snap` haptic) and engages the **Strict Release Gate** (`release_gate_locked = true`).
   - Firing is blocked until `Trigger` is fully released (`< 0.35`) and pulled fresh.

---

## 4. Verification & Handoff

- Simulation header: [sim.hpp](sim.hpp)
- Automated verification suite (`24/24` roster + all 4 pillars + Quest 3 & STAGE invariance): [check_sim.cpp](check_sim.cpp)
- Video rendering handoff specification (`1280x720@30fps`, `20.0 s`, *Nocte Tacita*): [VIDEO_HANDOFF.md](VIDEO_HANDOFF.md)
