# Iteration 13 — Vesper Valkyrie (*Sairento VR* × *Hellsweeper VR* Acrobatic Combat & Movement)

## 1. Concept & Design Pillars

Iteration 13 fuses the aerial kinesthetics of ***Sairento VR*** (banked wall-runs, cross-aisle ricochet wall-kicks, crouch-slides, apex bullet-time) with the hybrid spell-and-steel improvisation of ***Hellsweeper VR*** (parry-slingshot momentum chains, mid-air 1H sword throw & telekinetic recall, free-hand aerial 3D rune casting), strictly grounded in *Vesper Ossuary*'s architectural and XR comfort constraints ([DESIGN.md](../../../DESIGN.md), line 9).

### Hard Design Invariants
1. **Real Playspace Locomotion & Zero Stick-Sliding**:
   - Grounded movement uses `PlayspaceLocomotion` (`clearWalkingRoom`, `TouchPlusInput::kAllowStickLocomotion == false`).
   - Acrobatic impulses are discrete stage-pose arcs triggered by real physical body intent + Quest 3 `thumbstick_click` (non-locomotion jump button) or real physical crouch + lunge.
2. **Architectural & Comfort Ceilings**:
   - **2.0 m Ossuary Aisle**: Wall-run and wall-kick lateral tracks stay strictly inside `|x| <= 0.80 m`.
   - **Vault Ceiling**: World-space head height stays strictly `<= 2.32 m` across wall-runs, ricochet kicks, upright vaults, and crest inversions.
   - **Bank Roll Cap**: Wall-run camera/stage roll is strictly capped at `<= 22.0 deg`.
   - **Zero Anchor Drift**: Landing from any acrobatic maneuver returns `stage_pose` to the exact `0.0000 m` STAGE anchor (`anchorDriftMeters() == 0.0f`).
3. **Strict `frameChange()` Invariance**:
   - Every acrobatic stage-pose update computes `stage_delta = locomotion.setStagePose(next_stage_pose)`, maps STAGE-local head and hand poses through `locomotion.mapToWorld(...)`, and passes `stage_delta` into `Quest3Rig::update(...)` (and `stage_pose.q` into `PolearmSpin::step(...)`).
   - Stationary STAGE hands produce **`0.000 m/s`** false linear velocity, **`0`** false cuts, **`0`** false thrusts, and **`0`** false polearm spins during wall-runs, slides, ricochets, and crest inversions.
4. **Physical Crouch-Slide**:
   - Real physical crouch (`head.y <= 1.15 m`) + forward lunge (`>= 0.22 m`) launches a low **Ossuary Slide** that evades high enemy sweeps and volleys for **`0` HP damage**, awards Focus energy, and keeps both 6DoF hands free for shooting, slashing, parrying, or rune-tracing.
5. **Apex Bullet-Time (`0.25x`) & Crest Inversion (`1.60x`)**:
   - Near Wall-Kick, Upright Vault, or Crest-Inversion apex (or during a Crouch-Slide) while `focus_energy > 0`, world time dilates to **`0.25x`**.
   - `focus_energy` (`0..100`) is refilled by aerial kills, parries / Parry-Slingshots, and slide evasions.
   - **Crest Inversion** (`<= 2.32 m` ceiling) grants **`1.60x`** aerial damage (`+CREST SHOT` for firearms/runes, `+APEX SLASH` for melee) and lands back at exact `0.0000 m` STAGE anchor.

---

## 2. Hellsweeper Hybrid Combat & Quest 3 Touch Plus Mapping

| Control / Gesture | Action | Haptic Cue |
|---|---|---|
| Physical walk / lean / crouch inside `clearWalkingRoom` | Grounded footwork, wall proximity (`|x| >= 0.30 m` or lateral lean), Crouch-Slide (`head.y <= 1.15 m` + lunge `>= 0.22 m`) | — |
| `thumbstick_click` (either hand) | Launch **Wall-Run** (near wall) / **Wall-Kick Ricochet** (cross-aisle from wall-run) / **Upright Vault** (center) / **Crest Inversion** (near apex of vault or wall-kick) | `wall_kick` / `crest_invert` |
| Melee guard / strike vs incoming attack or bolt while airborne/sliding | **`+PARRY SLINGSHOT`**: `60 ms` hitstop, refills `focus_energy`, chains directly into a fresh cross-aisle Wall-Kick Ricochet | `parry_clang` |
| 1H Sword: hold `Trigger` + release `Grip` mid-swing (`>= 0.85 m/s` or `cut_qualified`) | **Mid-Air 1H Sword Throw** projectile (embeds in target) | `sword_throw` |
| Empty hand (after throw): squeeze `Grip` | **Telekinetic Recall** snaps sword back to hand | `recall_snap` |
| Empty hand: hold `Trigger` + 3D stroke (`Ignis` rising, `Fulmen` zig-zag, `Vespera` horizontal arc) | **Free-Hand Aerial 3D Rune Casting** — imbues off-hand weapon and launches aerial elemental bolt | `rune_complete` |
| `A` / `X` (`btn_primary`) | Cycle all 5 `vesper::Ammo` types (`Plain`, `Heavy`, `Cinder`, `Bile`, `Aether`) | `cylinder_click` |
| `B` / `Y` (`btn_secondary`) near optical holster | Swap weapon with Quest 3 optical-cone holster (`LeftHip`, `RightHip`, `ChestLeft`, `ChestRight`) | `holster_swap` |
| `B` / `Y` (`btn_secondary`) away from holster (Pistol held) | Open/close round-preserving cylinder latch | `cylinder_click` |
| Two-Handed Brace (`Grip` both hands, `0.16..0.95 m`) | Enables 3-mode `PolearmSpin` & foregrip-braced `RifleLeverGesture` | `brace_snap` |
| Rifle `Trigger`-held down-and-back stroke | Manual `RifleLeverGesture` chambers next round (`release_gate_locked` until `Trigger` released) | `lever_snap` |

---

## 3. All 24/24 `kRoster24` Weapon Rules Preserved

- **6 Swords (`0..5`)**: Deliberate cuts (`>= 95 ms`, per-weapon `min_cut_travel_m`), deliberate axial thrusts (`>= 9.5 cm`, `>= 55 ms`, `>= 3` samples), Parry-Slingshot deflection, and Mid-Air Throw & Telekinetic Recall.
- **6 Pistols (`12..17`)**: Exact `4 / 5 / 6 / 8 / 10 / 12` round-preserving cylinders, `A/X` 5-ammo cycle, `B/Y` latch, and bolt-catch **`0`-cost Free Riposte** (amplified by `1.60x` during Crest Inversion).
- **6 Polearms (`6..11`)**: Strictly 2H braced via `vesper::vr::PolearmSpin`:
  - **Mode 1**: Aerial/slide/grounded braced fluid cleave -> HP + guard damage (`1.60x` Crest bonus).
  - **Mode 2**: Overhead/around-body revolution -> **`0.0 HP`** guard-shatter sweep only.
  - **Mode 3**: Front pinwheel (`PolearmSpin::shield`) -> projectile-only shield (`0.0 HP`, `0.0 guard` to enemies; triggers `+PARRY SLINGSHOT` when airborne/sliding).
- **6 Lever Rifles (`18..23`)**: Strictly foregrip-braced (`4..6` side-port capacity), `Trigger`-held manual `vesper::vr::RifleLeverGesture`, and strict release gate before firing aerial **`+APEX LANCE`** / **`+CREST SHOT`**.
