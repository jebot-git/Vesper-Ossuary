# Iteration 10 — Sovereign Momentum (6DoF Physics Weight, Blade-Binding & Leverage Duel)

> **Design Pillar**: *Blade & Sorcery* physical mass & 6DoF momentum × *Hellish Quart* blade-on-blade binding, leverage & wind-around ripostes — built natively for **Meta Quest 3 Touch Plus** and real room-scale **OpenXR STAGE** locomotion (`clearWalkingRoom`), with strict adherence to all four Vesper Ossuary weapon rules across all **24/24** `kRoster24` Infirmary Relics.

---

## 1. Core Combat Loop & Hard Design Points

### 1.1 6DoF Physics Weight, Tip Speed & `+STEP MOMENTUM`
- Every melee weapon uses its real `kRoster24` `mass_kg` and `length_m` to compute 6DoF tip velocity:
  $$\vec{v}_{\text{tip}} = \vec{v}_{\text{hand}} + \vec{\omega}_{\text{hand}} \times (\hat{f}_{\text{blade}} \cdot L)$$
- **Physical Forward Step Momentum (`+STEP MOMENTUM`)**: Stepping physically forward inside `clearWalkingRoom` (`head_xz_vel` along facing $\ge 0.35\text{ m/s}$) while landing a deliberate cut or thrust adds body mass transfer directly into the impact momentum:
  $$p_{\text{eff}} = m_{\text{weapon}} \cdot \left(\|\vec{v}_{\text{tip}}\| + 1.35 \cdot v_{\text{step,fwd}}\right) \cdot \mu_{\text{leverage}}$$
- Momentum scales both HP damage and enemy guard/balance pressure (`momentum_mult` clamped to `[0.65x, 2.60x]`), rewarding committed physical footwork and heavy follow-through while penalizing wrist-flicks and rejecting short oscillations (`SixDoFHandState` deliberate cut & axial thrust gates).

### 1.2 Blade-on-Blade Bind & Wind-Around Riposte (*Hellish Quart* Layer)
- Duelists telegraph active weapon planes (`blade_axis_world`, `blade_active = true`).
- **Entering a Bind (`in_bind = true`)**: Meeting an enemy's active weapon plane with a held melee weapon aligned within **$\le 35^\circ$** engages a physical blade-on-blade bind:
  - Emits Touch Plus `"bind_grind"` LRA haptic (`0.48` amp, `45 ms`, `145 Hz`).
  - Suspends the enemy's incoming hit while steel grinds against steel.
  - Records `bind_start_blade_axis`, `bind_start_hand_q`, and `bind_start_head_xz`.
- **Wind-Around Disengage & Unblockable Bind Riposte**:
  - While `in_bind == true`, either:
    1. **Rotating the wrist / blade axis** by **$\ge 32^\circ$** around the bind, **OR**
    2. **Stepping physically laterally** inside `clearWalkingRoom` by **$\ge 16\text{ cm}$** (`0.16 m`) from `bind_start_head_xz`
  - Disengages cleanly around the opponent's forte (`in_bind = false`, `bind_riposte_ready = true`, `0.80 s` riposte window).
  - The follow-up deliberate cut or thrust lands as an **Unblockable Bind Riposte**:
    - **`1.85x` damage** (bypasses enemy guard completely).
    - Emits Touch Plus **`"parry_clang"`** haptic + **`55 ms` hitstop** (`hitstop_s = 0.055f`).

### 1.3 2H Shaft Leverage & Strict 3-Mode Polearms
- All 6 Polearms (`kRoster24[6..11]`) strictly require **two-handed bracing** (`q3.twoHandedBraced()`). Unbraced one-handed swings are rejected.
- **Dynamic `brace_distance_m` Trade-Off**:
  - **Wider hand spacing** (`brace_distance_m` toward `0.75..0.95 m`) increases torque / swing momentum (`leverage_momentum_mult`: `0.85x` at `0.16 m` up to `1.45x` at `0.90 m`) while shortening forward projection (`effective_reach_m = length_m - 0.45 * brace_distance_m`).
  - **Choked-back / close spacing** (`brace_distance_m` toward `0.16..0.30 m`) maximizes forward reach for spacing thrusts while lowering rotational torque.
- **Strict 3 Modes via `vesper::vr::PolearmSpin`**:
  1. **Mode 1 — Fluid Momentum Cut / Thrust**: Braced deliberate cut or axial thrust when not spinning; deals full physics-weighted HP & guard damage.
  2. **Mode 2 — Around-Body / Overhead Guard & Balance Shatter Sweep**: Completed horizontal `PolearmSpin` revolution (`> 4.7 rad`); strictly deals **`0.0 HP`** damage while shattering enemy guard and balance/posture.
  3. **Mode 3 — Front Pinwheel Projectile-Only Shield**: Vertical front `PolearmSpin::shield` (`> 1.95 rad`); intercepts incoming projectiles via `PolearmSpin::intercept()` (widened for `mourning_oar` / `TwinBladeSpin`) and deals **`0.0 HP` / `0.0 Guard`** to enemies.

---

## 2. Meta Quest 3 Touch Plus Controls & Real Playspace Locomotion

| Input / Gesture | Binding | Rule / Feedback |
|---|---|---|
| **HMD Position (STAGE)** | Real physical walking inside `clearWalkingRoom` | `TouchPlusInput::kAllowStickLocomotion == false`; step-in triggers `+STEP MOMENTUM`, lateral step `>= 16 cm` disengages binds or evades, crouch `<= 1.15 m` ducks high sweeps |
| **STAGE Origin Move** | `stepWithStagePose()` -> `locomotion.frameChange()` | Subtracted from `SixDoFRig` and `PolearmSpin`; zero false cuts, thrusts, step momentum, or spins |
| **`A` (Right) / `X` (Left)** | Cycle 5 `vesper::Ammo` loads | `Plain -> Heavy -> Cinder -> Bile -> Aether`; `"cylinder_click"` haptic |
| **`B` (Right) / `Y` (Left)** | Pistol cylinder latch / Chest-Hip holster swap | Pistols: round-preserving latch open/close; otherwise ergonomic Chest/Hip `Q3HolsterSlot` swap (`"holster_swap"`) |
| **Side `Grip` (Both Hands)** | 2H Brace for Polearms & Lever Rifles | `"brace_snap"` bilateral haptic on brace acquisition |
| **Index `Trigger`** | Pistol fire / Rifle fire + held lever-cycle gate | Lever Rifle requires `Trigger` held during `RifleLeverGesture`, then physical release before next shot |

---

## 3. Full 24-Weapon Roster Compliance (`kRoster24`)

1. **6 Swords (`0..5`)**: Deliberate cut gate (`>= 95 ms`, weapon-specific `min_cut_travel_m`, coherent direction), oscillation rejection, axial thrust gate (`>= 9.5 cm`, `>= 55 ms`, `>= 3` samples + pullback), blade-on-blade binds (`<= 35 deg`) & `1.85x` Bind Ripostes.
2. **6 Pistols (`12..17`)**: Exact capacities (`4, 5, 6, 8, 10, 12`), round-preserving `B/Y` cylinder latch using `vesper::vr::pistol::headSlot` / `loadSlot`, blocked fire while open, and **Bolt-Catch Free Riposte** (`0` cylinder rounds consumed).
3. **6 Polearms (`6..11`)**: Strictly 2H braced, dynamic `brace_distance_m` momentum-vs-reach leverage, and all 3 `PolearmSpin` modes (`Mode 1` HP cut/thrust, `Mode 2` `0.0 HP` guard/balance shatter, `Mode 3` projectile-only shield).
4. **6 Lever Rifles (`18..23`)**: Strictly foregrip-braced, `Trigger`-held manual `vesper::vr::RifleLeverGesture` (`"lever_snap"` haptic), and strict `Trigger` release gate before firing the newly chambered round.
