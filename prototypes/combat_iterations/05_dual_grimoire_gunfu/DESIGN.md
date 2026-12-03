# Iteration 05 — Arcane Gun-Fu & Elemental Alchemy (Quest 3 Free-Hand 6DoF Runes × 24-Weapon Combos)

**Arcane Gun-Fu & Elemental Alchemy** pairs Vesper Ossuary's 24-weapon CC0 Infirmary Relic arsenal (`kRoster24`) with **Meta Quest 3 Touch Plus 6DoF free-hand spellcasting**, **Ammo × Rune alchemical detonations**, and a **room-scale STAGE Floor Ward Circle** anchored at the player's physical feet.

---

## 1. The Three Hard Design Points

### 1.1 Quest 3 Touch Plus 6DoF Controls (`Quest3Rig`)
Built directly on `prototypes/combat_iterations/quest3_controls.hpp` (`quest3::Quest3Rig`, `TouchPlusInput`, `TrackingVolume`, `Q3HolsterSlot`, `HapticQueue`):

- **Free-Hand 3D 6DoF Spell Runes**:
  - While one hand wields a 1H Sword or 1H Pistol, holding **`Trigger`** on the **free hand** inside the Quest 3 inside-out tracking volume (`Optical` or `0.35 s` `ImuGrace`) traces a 3D 6DoF Spell Rune in STAGE space.
  - Every `4.5 cm` of stroke travel emits a crisp **`rune_stroke`** Touch Plus haptic tick (`220 Hz`); completing a recognized rune shape emits **`rune_complete`** (`140 Hz`, `110 ms`).
  - Four geometric 3D runes (classified in head-aligned frame):
    - **`Ignis` (Fire)**: Upward flame spire (`+Y` dominant stroke).
    - **`Vespera` (Stasis)**: Horizontal ward bar (`±X` dominant stroke).
    - **`Fulmen` (Lightning)**: Multi-turn zig-zag bolt (`>= 2` sharp direction reversals).
    - **`Sanguis` (Blood / Ichor)**: Closed loop / ring returning near stroke origin.
  - **Release Action**: Releasing `Trigger` on the free hand either:
    1. **Weapon Imbue** (when free hand is within `0.32 m` of the weapon hand): imbues the active weapon with the rune element (`8.0 s` / `4` empowered strikes or shots), applying per-weapon **elemental affinity resonance** (`1.15×–1.40×`).
    2. **6DoF Aimed Spell Cast**: fires the rune along `free_hand.forwardAxis()`, priming enemies or detonating existing `vesper::Ammo` primes.
- **Alchemical Detonations (`vesper::Ammo` × `RuneElement`)**:
  - Works in both orders (prime with Ammo then detonate with Rune, prime with Rune then detonate with Ammo, or strike with an imbued weapon):
    - **`Bile + Ignis` → `CorrosiveNova`**: AoE corrosive blast (`+55` primary dmg, `2.6 m` splash, `-45` enemy guard).
    - **`Aether + Fulmen` → `ChainLightning`**: Voltaic arc (`+45` primary dmg + chains to up to 2 enemies within `4.0 m` for `+35` dmg and stagger).
    - **`Heavy + Vespera` → `StasisShatter`**: Armor-cracking stasis burst (`+60` dmg, `-55` guard shatter, `1.8 s` stasis stagger).
    - **`Sanguis` → `IchorSiphon`**: Crimson drain (`+30` bonus dmg, heals player `+18 HP`, boosted to `+22.5 HP` inside the Floor Ward Circle).
- **Touch Plus Face Buttons & Tracked Slings**:
  - **`A` / `X` (`btn_primary`)**: Cycles `vesper::Ammo` (`Plain → Heavy → Cinder → Bile → Aether`) with `cylinder_click` haptic.
  - **`B` / `Y` (`btn_secondary`)**: Quick-holsters / draws from the nearest Quest 3 tracked Chest/Hip sling (`Q3HolsterSlot`: `LeftHip`, `RightHip`, `ChestLeft`, `ChestRight`, all inside the `150° H × 120° V` optical frustum) with `holster_swap` haptic, enabling seamless transitions between **1H + Free-Hand Casting** and **2H Polearm / 2H Lever Rifle**.
- **All 4 Vesper Weapon Rules Strictly Enforced**:
  1. **6 Swords (`0..5`)**: Deliberate 6DoF cuts (`>= 95 ms`, `>= min_cut_travel_m`), axial thrusts (`>= 9.5 cm`, `>= 55 ms`, `>= 3` samples, `>= 6 cm` pullback), and committed-cut parry (`parry_window_s`, `parry_clang` haptic).
  2. **6 Pistols (`12..17`)**: Real Night Study round-preserving cylinders (**`4, 5, 6, 8, 10, 12`** via `vesper::vr::pistol::headSlot/loadSlot`), all 5 `vesper::Ammo` loads, and **bolt-catch free Riposte** (`+1` chambered round + free empowered counter-shot).
  3. **6 Polearms (`6..11`)**: Strictly two-handed (`twoHandedBraced()`), strict 3-mode separation via `PolearmSpin` — fluid cut (HP + imbued alchemy), around-body/overhead sweep (**strictly `0.0` HP damage**, guard shatter + elemental spread), and front pinwheel spin (**projectile-only** deflection, `0.0` HP / `0.0` guard).
  4. **6 Lever-Action Rifles (`18..23`)**: Strictly foregrip-braced (`bracePair()`), side-port single-round loading (`4..6` capacity), `Trigger`-held manual `RifleLeverGesture` (`lever_snap` haptic), and mandatory **Trigger release gate** before firing.

### 1.2 Real Playspace Locomotion (`PlayspaceLocomotion` & STAGE Floor Ward Circle)
- **Zero artificial locomotion**: `TouchPlusInput::kAllowStickLocomotion == false`; no WASD, no stick-sliding, no button-dash.
- **Clear Walking Room**: Configured via `vesper::vr::clearWalkingRoom(...)` with safe STAGE bounds clamping.
- **STAGE Floor Ward Circle**: Anchored at the player's physical feet (`radius = 0.42 m`):
  - **Standing Inside**: Grants **`+25%` rune tracing speed** (`1.25×` stroke gain) and **`+25%` elemental resonance** (`1.25×` spell, alchemy, and siphon output).
  - **Stepping / Crouching Out**: Physical lateral sidestep (`>= 16 cm`), stepping outside the ward perimeter, or physical crouch (`head y <= 1.15 m`) grants `0.24 s` of physical evasion i-frames (`+EVADE`, `0` damage taken).
- **`frameChange()` Invariance**: `setStagePose()` feeds `frameChange()` into `Quest3Rig::update()` and reframes active 3D rune strokes so stage motion produces `0.0 m/s` false velocity, `0` false cuts/thrusts, and `0` false runes.

### 1.3 Full 24-Weapon Roster (`kRoster24`) Elemental Affinity
All `24/24` weapons in `kRoster24` carry a dedicated `WeaponAlchemyProfile` pairing each relic with a preferred `RuneElement`, `vesper::Ammo` catalyst, resonance multiplier (`1.15×–1.40×`), and named synergy trait (e.g. `hourhand_rapier` → `Ignis / cauterize_thrust`, `vesper_bellows` → `Fulmen / voltaic_fan`, `mourning_oar` → `Vespera / stasis_gyre`, `dolmen_oracle` → `Fulmen / oracle_arc_rail`).

---

## 2. Build & Verification

```bash
c++ -std=c++20 -O2 -Wall -Wextra -Werror \
    -I native -I /home/blux/de-xr/Iron-Soldier-XR/include \
    prototypes/combat_iterations/05_dual_grimoire_gunfu/check_sim.cpp \
    -o /tmp/check_iter05 && /tmp/check_iter05
```
