# Vesper Ossuary — 6DoF Room-Scale Combat Iterations

Thirteen standalone C++20 VR combat prototypes built on a shared 24-weapon CC0 Infirmary Relic foundation (`roster_24.hpp`) and Meta Quest 3 Touch Plus control layer (`quest3_controls.hpp`), exploring thirteen distinct combat philosophies while strictly enforcing Vesper Ossuary's physical VR design pillars.

## Shared Hard Design Points (Verified Across All 13 Iterations)

1. **True 6DoF Physical Controls (`SixDoFRig` & `quest3::Quest3Rig`)**:
   - Every attack, parry, coin toss, cylinder flick, holster draw/stow, polearm spin, lever cycle, anatomical plane cut, 3D rune trace, guard-rail alignment, 6DoF iron-sight aim, upward air-launcher, blade-bind disengage, charged slash, and mid-air sword throw/recall is driven by tracked 6DoF hand poses (`hands::Pose`), linear/angular velocities, and native gesture recognizers (`PolearmSpin`, `RifleLeverGesture`, `pistol::headSlot/loadSlot`).
   - **Standard Meta Quest 3 Touch Plus Layer (`quest3_controls.hpp`, Iterations 04–13)**:
     - Models analog `trigger` / `grip` (`0..1`), face buttons (`A`/`X` = `btn_primary`, `B`/`Y` = `btn_secondary`), capacitive touch flags, and stateless/stateful press/release edge helpers (`TouchPlusInput` / `TouchPlusState`).
     - Enforces Quest 3 inside-out optical tracking (`TrackingVolume`: `150° H × 120° V`, `1.60 m` max range, `0.35 s` IMU-only grace window behind head/back) and ergonomic tracked chest/hip sling mounts (`Q3HolsterSlot`: `LeftHip`, `RightHip`, `ChestLeft`, `ChestRight`).
     - Emits structured Touch Plus LRA haptics (`HapticQueue`: `parry_clang`, `rail_lock`, `lever_snap`, `cylinder_click`, `rune_stroke`, `rune_complete`, `limb_sever`, `brace_snap`, `holster_swap`).
     - Explicitly forbids artificial thumbstick locomotion (`TouchPlusInput::kAllowStickLocomotion == false`).
   - All four Vesper weapon class rules are strictly preserved:
     - **6 Swords**: Deliberate cuts (`>= 95 ms`, coherent travel `>= min_cut_travel_m`), axial thrusts (`>= 9.5 cm`, `>= 55 ms`, `>= 3` samples, `>= 6 cm` pullback reset), and physical parry/deflection.
     - **6 Polearms**: Strictly two-handed (`two_handed_braced` required) with strict 3-mode separation — fluid cut (HP), around-body/overhead sweep (**`0.0` HP**, guard/posture shatter), and front `PolearmSpin::shield` (**projectile-only** deflection).
     - **6 Pistols**: Real Night Study cylinder capacities (**`4 / 5 / 6 / 8 / 10 / 12`**), round-preserving cylinder open/close, all 5 `vesper::Ammo` types (`Plain`, `Heavy`, `Cinder`, `Bile`, `Aether`), and bolt-catch free riposte.
     - **6 Lever-Action Rifles**: Strictly foregrip-braced (`two_handed_braced`), side-port single-round loading (`4–6` rounds), manual down-and-back `RifleLeverGesture` while holding trigger, and mandatory trigger release before the next shot.
2. **Real Room-Scale Playspace Locomotion (`PlayspaceLocomotion`)**:
   - **Zero artificial locomotion** — no WASD, no thumbstick sliding, no snap-turn, and no button-dash.
   - Uses `vesper::vr::clearWalkingRoom(...)` (`native/physical_room.hpp`) to compute and clamp physical movement inside safe `STAGE` bounds, detecting physical lateral dodge lean (`>= 16 cm`), forward Mikiri lunge (`>= 22 cm`), crouch (`head y <= 1.15 m`), physical flanking, Ward Circle occupancy, and real HMD yaw turning (`>= 28°`).
   - Enforces `frameChange()` hand-reframe invariance (`0.000 m/s` false hand velocity, `0` false cuts/thrusts/runes/time-spikes) and exact `0.0 m` `STAGE` anchor return.
3. **Full 24-Weapon CC0 Infirmary Relic Roster (`kRoster24`)**:
   - Exact 1:1 match (`0` mismatches) with `prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic/manifest.json` (`slot_id`, `class`, `length_m`, `model_path`): 6 Swords, 6 Polearms, 6 Pistols, 6 Lever-Action Rifles, each with its own distinct `WeaponTrait` and per-iteration specialization.

---

## 13-Way Architectural Comparison Matrix

### Wave 1 — Iterations 01–03 (`SixDoFRig` Core)

| Dimension | Iteration 01 — Blood & Brass v2 (`01_blood_and_brass_v2/`) | Iteration 02 — Ossuary Deflection & Posture Duel (`02_sekiro_posture_duel/`) | Iteration 03 — Stillness & Glass (`03_superhot_tactical/`) |
|---|---|---|---|
| **Core Combat Fantasy** | High-tempo *ULTRAKILL* style escalation & weapon-juggling in room-scale VR | *Sekiro* blade-plane deflection & *Bloodborne* ranged parry-interrupt dueling | *SUPERHOT VR* continuous 6DoF motion-driven time-dilation & danmaku tactics |
| **Namespace** | `vesper::vr::blood_brass_v2` | `vesper::vr::posture_duel` | `vesper::vr::superhot_tactical` |
| **Primary Resource / Loop** | 8-tier Style Meter (`D..ULTRAKILL`), 24-slot **per-weapon Freshness** (`1.50x..0.00x`), Blood-is-Fuel (`<= 2.4 m`) vs. Hard Damage (`40%`, `25 HP` floor) | Dual Player/Enemy **Posture** bars (`0..100%`), `PostureBroken` weak-point openings, lethal **Visceral / Deathblow** axial thrusts | Continuous `time_scale` (`0.04x` still `<= 0.08 m/s` → `1.00x` active `>= 1.35 m/s`), mass-weighted inertia & action time bursts |
| **6DoF Signature Mechanic** | Physical off-hand Votive Coin toss (`+RICOSHOT`, `+RAILCOIN`), Sword×Pistol `+PROJECTILE BOOST`, wrist-flick cylinder reload, `+LEVER SNAP`, holster `+ARSENAL SWITCH` | Continuous 6DoF blade/shaft alignment (`<= 35°` within weapon `parry_window_s`) for Perfect Deflection vs. Imperfect Block; Pistol wind-up Parry-Interrupt; axial Visceral Deathblow | Mid-air light-blade bolt slicing, empty-hand slow-mo bolt catch & throw-back, mass-budgeted holster/reload/lever timing, slow-mo squad piercing (`dolmen_oracle`) |
| **Playspace Footwork Role** | Physical walking/lunging into `<= 2.4 m` Blood-is-Fuel range; timed sidestep (`>= 16 cm`) & crouch (`<= 1.15 m`) grant `0.22 s` evasion i-frames (`+EVADE`) | Perilous counters: Mikiri forward lunge (`>= 22 cm`) vs. thrusts, physical crouch/backstep vs. sweeps, lateral sidestep (`>= 16 cm`) vs. overheads | Physical head-weaving, lateral leaning, and ducking between 3-lane slow-motion danmaku volleys (`0` hits taken) and stepping into exact `length_m` reach |
| **24-Weapon Differentiation** | 24 independent Freshness slots + 24 `WeaponTrait` perks (e.g. rapier parry, 12-rd slow decay, halberd sweep, rail-lance pierce) | Distinct `parry_window_s` (`100–145 ms`), `posture_damage`, `guard_pressure`, pistol capacities (`4..12`), and rifle armor-shatter traits | `mass_kg` (`0.65–3.60 kg`) scales motion-time cost, `length_m` defines reach/slice corridor, and `capacity` governs reload time-cost delay |
| **Hitstop / Pacing** | `55–75 ms` hitstop on `+PARRY`, `+PROJECTILE BOOST`, `+GUARD SHATTER`, `+RAILCOIN` | `55 ms` hitstop on Perfect Deflection / Mikiri / Pistol Parry / Rifle Shatter; `75 ms` on Visceral Deathblow | Smooth Hermite time-dilation (`0.04x..1.00x`) with decaying mass-weighted action bursts |

### Wave 2 — Iterations 04–06 (`quest3::Quest3Rig` Touch Plus 6DoF)

| Dimension | Iteration 04 — Surgical Ossuary (`04_anatomical_dismemberment/`) | Iteration 05 — Arcane Gun-Fu & Elemental Alchemy (`05_dual_grimoire_gunfu/`) | Iteration 06 — Iron Vanguard Phalanx (`06_iron_vanguard_phalanx/`) |
|---|---|---|---|
| **Core Combat Fantasy** | *Dead Space*-inspired 6DoF anatomical targeting, limb severing & 5-band ossuary physiology (`combat/physiology.md`) | Free-hand 6DoF 3D spell rune tracing fused with 24-weapon gun-fu & `vesper::Ammo` alchemical detonations | 3-enemy 180-degree phalanx combat with readable directional Guard Rails & real physical HMD yaw turning |
| **Namespace** | `vesper::vr::anatomical_dismemberment` | `vesper::vr::dual_grimoire_gunfu` | `vesper::vr::combat_iter::iter06` |
| **Primary Resource / Loop** | 4 physical hit zones (`HeadBell`, `WeaponArm`, `LegsStilts`, `CoreSeal`): disarm tells, halve speed (`0.5x`) for grounded coup-de-grace, or pierce `CoreSeal` for instant rupture (`<= 96` fluid drops) | Free-hand `Trigger`-held 3D runes (`Ignis`, `Vespera`, `Fulmen`, `Sanguis`) → 6DoF cast, weapon imbue, or 4 Ammo×Rune detonations (`CorrosiveNova`, `ChainLightning`, `StasisShatter`, `IchorSiphon`) | 3-slot phalanx (`Lead`, `LeftFlanker`, `RightFlanker`), staggered Guard Rails, `1.35 s` Interrupt-Swap Counter windows, `+PIVOT GUARD` (`0.90 s`), and Volley-Breaker chains |
| **Quest 3 Touch Plus Controls** | 6DoF blade cutting-plane alignment (`<= 35°`); `A`/`X` cycles 5 `vesper::Ammo` (`Heavy` bone shatter, `Cinder` cauterize, `Bile` soften, `Aether` core reveal); `B`/`Y` toggles cylinder latch; `limb_sever`, `parry_clang`, `brace_snap`, `lever_snap`, `cylinder_click` haptics | Free-hand 3D rune tracing inside Quest 3 optical cone with `rune_stroke` & `rune_complete` haptics; `A`/`X` cycles ammo (`cylinder_click`); `B`/`Y` quick-holsters to tracked Chest/Hip slings (`holster_swap`) for seamless 1H+Rune ↔ 2H Polearm/Rifle swaps | Aligning Sword/2H Polearm within `<= 35°` of an active rail triggers `rail_lock` haptic; impact triggers `parry_clang` + Interrupt-Swap (off-hand Pistol `1.85x` flanker counter or 2H Polearm `0 HP` multi-enemy guard shatter); `A`/`X` ammo cycle, `B`/`Y` latch |
| **Playspace Footwork Role** | Physical flanking (`>= 35°` or `>= 16 cm` sidestep) grants `+FLANK SEVER` (`1.5x`); physical crouch (`<= 1.15 m`) targets `LegsStilts` directly (`1.35x`) & evades high sweeps | `STAGE` Floor Ward Circle (`0.42 m` radius at physical feet): standing inside grants `+25%` rune speed & elemental resonance; stepping/crouching out triggers `+EVADE` i-frames | True room-scale HMD physical yaw turn (`>= 28°`) shifts active engagement cone & grants `+PIVOT GUARD`; physical sidestep (`>= 16 cm`) & crouch (`<= 1.15 m`) evade Pincer Tackles |
| **24-Weapon Differentiation** | 24 distinct `AnatomicalWeaponProfile` entries (sever multipliers, reach, armor pierce, preferred hit zone, pistol/rifle capacities) | 24 distinct `kWeaponAlchemy24` elemental affinity & rune-imbue synergy profiles (`1.15x–1.40x` resonance + named synergy tags) | 24 distinct `kPhalanxStats24` profiles (`cleave_arc_deg`, `guard_shatter_radius_m`, `volley_break_power`, `rail_parry_bonus`, `max_multi_targets`) |
| **Video Handoff Spec** | [VIDEO_HANDOFF.md](04_anatomical_dismemberment/VIDEO_HANDOFF.md) | [VIDEO_HANDOFF.md](05_dual_grimoire_gunfu/VIDEO_HANDOFF.md) | [VIDEO_HANDOFF.md](06_iron_vanguard_phalanx/VIDEO_HANDOFF.md) |

### Wave 3 — Iterations 07–09 (`quest3::Quest3Rig` Genre Fusions)

| Dimension | Iteration 07 — Ossuary Freeflow & Guard-Rail Crawler (`07_arkham_fall_crawler/`) | Iteration 08 — Ossuary Ballistics & Cover Peek (`08_tactical_fps_ossuary/`) | Iteration 09 — Ossuary Stylish Action (`09_character_action_spectacle/`) |
|---|---|---|---|
| **Core Combat Fantasy** | *Until You Fall* directional Guard Rails & Signed Counter Sequences × *Batman: Arkham Shadow* freeflow turn-taking & takedowns | True 6DoF VR FPS gunplay, iron-sight ballistics, physical cover-peeking & tactile reload choreography | *Devil May Cry* × *Bayonetta* × *Metal Gear Rising* stylish action with Witch Time, air-juggles, Royal Guard & Ascension |
| **Namespace** | `vesper::vr::combat_iter::iter07` | `vesper::vr::combat_iter::iter08` | `vesper::vr::combat_iter::iter09` |
| **Primary Resource / Loop** | Amber `BLOCK` rails (`<= 42°` `HOLD` + `PARRY`), 3–4 mark Signed Counter Sequences (`CUT <= 49°` + `THRUST >= 9.5 cm`), `>= 5x` Freeflow **Takedown** & **Relic Surge** (`A+B` / `X+Y`) | Continuous 6DoF `sight_error_deg` (`<= 4.5°` = `2.0x` Weak-Point Crit), `0.35x` 2H braced recoil + piercing Choir Lances, **Interception-Reload** -> free **Ivory Riposte**, `+QUICK CYCLE` | **Ossuary Witch Time** (`0.22x` slow-mo for `2.6 s` on `<= 140 ms` evade), DMC Style Rank (`D..SSS`), Air-Juggles, **Royal Guard/Release** (`4` pips), **Exceed** (`1.45x`) & **Ossuary Ascension** (`A+B`/`X+Y`) |
| **Quest 3 Touch Plus Controls** | `rail_lock` & `parry_clang` haptics on single/Dual-Counter rails; `A/X` 5-ammo cycle; `B/Y` cylinder latch/sling swap; `A+B`/`X+Y` Relic Surge; `TrackingVolume` + `0.35 s` IMU grace | Sideways flick or `B/Y` round-preserving cylinder open + hip-pouch round insertion (`cylinder_click`); braced `Trigger`-held `RifleLeverGesture` + release gate (`lever_snap`); `A/X` 5-ammo cycle | `Trigger` at sword-cut apex revs `+EXCEED`; `Q3HolsterSlot` + `B/Y` mid-combo `+SWITCH CANCEL`; `<= 100 ms` Sword/Polearm `parry_clang` Royal Guard; `A+B`/`X+Y` Ascension; `A/X` 5-ammo cycle |
| **Playspace Footwork Role** | `clearWalkingRoom` lateral lean (`>= 16 cm`) into **teal clearance** & physical crouch (`<= 1.15 m`) evade enemy Tackles (`0` HP damage); `frameChange()` invariant | Real physical lateral peek-and-lean (`>= 16 cm`) around 2 m stone jamb (`+PEEK CRIT`) & physical crouch (`<= 1.15 m`) behind low cover block suppression volleys (`in_cover = true`, `0` dmg) | Last-second physical sidestep (`>= 16 cm`) or physical crouch (`<= 1.15 m`) within final `140 ms` triggers **Witch Time** (`0.22x`, `0` dmg); early evades outside `140 ms` do not trigger |
| **24-Weapon Differentiation** | All 24 weapons across 6 Swords, 6 Pistols (`4..12` + bolt-catch Riposte), 6 strictly 2H 3-mode Polearms (`0 HP` sweep / projectile spin), 6 braced Lever Rifles | 24 distinct ballistic & CQB profiles (recoil, sight, pierce, `4..12` cylinders, CQB Sword rush slash/deflect, 2H Polearm `0 HP` knockback sweep & pinwheel ballistic shield) | All 24 weapons integrated into Style scoring, `+SWITCH CANCEL` decay reset, Sword/Polearm launchers, Pistol air-juggles, 2H 3-mode Polearms & braced Lever Rifle Royal Releases |
| **Video Handoff Spec** | [VIDEO_HANDOFF.md](07_arkham_fall_crawler/VIDEO_HANDOFF.md) | [VIDEO_HANDOFF.md](08_tactical_fps_ossuary/VIDEO_HANDOFF.md) | [VIDEO_HANDOFF.md](09_character_action_spectacle/VIDEO_HANDOFF.md) |

### Wave 4 — Iterations 10–12 (`quest3::Quest3Rig` Physics, Boss Hunt & Grand Synthesis)

| Dimension | Iteration 10 — Sovereign Momentum (`10_physics_momentum_duel/`) | Iteration 11 — Reliquary Colossus (`11_monster_hunt_weakpoint/`) | Iteration 12 — Vesper Grand Synthesis (`12_vesper_grand_synthesis/`) |
|---|---|---|---|
| **Core Combat Fantasy** | *Blade & Sorcery* × *Hellish Quart* 6DoF physical weight, blade-on-blade binding & shaft leverage dueling | *Monster Hunter* × *Bloodborne* multi-phase colossus part-breaking, 3-tier charged slashes & weak-point hunt | Production-candidate Vesper Ossuary hybrid uniting Guard Rails, Focus Window, Blood-is-Fuel, 3D Runes & Weak-Point Finishers |
| **Namespace** | `vesper::vr::combat_iter::iter10` | `vesper::vr::combat_iter::iter11` | `vesper::vr::combat_iter::iter12` |
| **Primary Resource / Loop** | `mass_kg` × `length_m` × 6DoF tip speed + `+STEP MOMENTUM`; Blade-on-Blade Bind (`<= 35°`) → wind-around **Bind Riposte** (`1.85x`, `55 ms` hitstop); 2H Polearm `brace_distance_m` torque-vs-reach | 4 breakable boss parts (`CenserCrown`, `LeftGauntlet`, `RightGauntlet`, `LanternHeart`); outer plate break → **Toppled Stagger** (`4.5 s`, `2.25x` `LanternHeart` crit); Phase 2 (`<= 55%` HP or `>= 2` breaks); `Lv1..Lv3` **True Charged Slash** (`2.4x` part break) | Amber `BLOCK` rails (`<= 42°`) + Perfect Parry (`<= 110 ms`, `60 ms` hitstop), close-range (`<= 2.4 m`) Blood-is-Fuel + `D..SSS` Flow (`+ARSENAL SWITCH`), `0.30x` **Focus Window** (`1.8 s`), `Ignis`/`Vespera` 3D Runes & **Weak-Point Finishers** |
| **Quest 3 Touch Plus Controls** | `bind_grind`, `step_impact` & `parry_clang` haptics; wrist-rotation (`>= 32°`) bind disengage; `A/X` 5-ammo cycle; `B/Y` round-preserving cylinder latch & Chest-Hip sling swap; `TrackingVolume` + `0.35 s` IMU grace | Hold `Trigger` during gripped Sword or 2H-braced Polearm wind-up for `Lv1/Lv2/Lv3` (`charge_tier` haptics at `0.35s/0.75s/1.20s`); `A/X` 5-ammo cycle (`Heavy` plate-break); `B/Y` cylinder latch & Chest-Hip holsters | `rail_lock` & `parry_clang` haptics; empty-hand `Trigger`-held 3D `Ignis`/`Vespera` runes (`rune_complete`); `A/X` 5-ammo cycle; `B/Y` round-preserving cylinder latch & Chest-Hip `+ARSENAL SWITCH`; `limb_sever` finishers |
| **Playspace Footwork Role** | Physical forward step inside `clearWalkingRoom` adds `+STEP MOMENTUM`; lateral sidestep (`>= 16 cm`) disengages blade binds; physical crouch (`<= 1.15 m`) evades high swings; `frameChange()` invariant | Physical crouch (`<= 1.15 m`) ducks boss Horizontal Sweeps (`0` dmg); physical sidestep (`>= 16 cm`) exits Floor Slam Zones; `clearWalkingRoom` & `frameChange()` invariant | Last-second physical sidestep (`>= 16 cm`) or crouch (`<= 1.15 m`) within `140 ms` triggers `0.30x` **Focus Window** (`1.8 s`); physical close-in (`<= 2.4 m`) enables Blood-is-Fuel; `frameChange()` invariant |
| **24-Weapon Differentiation** | All 24 weapons scale momentum from real `mass_kg`/`length_m` (6 Swords w/ oscillation rejection & binds, 6 Pistols `4..12` + 0-cost Riposte, 6 2H 3-mode Polearms w/ leverage, 6 braced Lever Rifles) | All 24 weapons across 6 Swords (charged slashes/thrusts), 6 Pistols (`4..12` + lantern-volley Free Riposte), 6 strictly 2H 3-mode Polearms (`0 HP` plate-shatter sweep / projectile spin), 6 braced Lever Rifles | All 24 weapons feed `D..SSS` Flow & `+ARSENAL SWITCH` with class-specific Weak-Point Finishers: Sword axial thrust (`>= 9.5 cm`), Pistol `0`-cost Ivory Riposte, 2H Polearm fluid cut, braced Lever Rifle Choir Lance |
| **Video Handoff Spec** | [VIDEO_HANDOFF.md](10_physics_momentum_duel/VIDEO_HANDOFF.md) | [VIDEO_HANDOFF.md](11_monster_hunt_weakpoint/VIDEO_HANDOFF.md) | [VIDEO_HANDOFF.md](12_vesper_grand_synthesis/VIDEO_HANDOFF.md) |

### Wave 5 — Iteration 13 (`quest3::Quest3Rig` Acrobatic VR)

| Dimension | Iteration 13 — Vesper Valkyrie (`13_sairento_hellsweeper_acrobatics/`) |
|---|---|
| **Core Combat Fantasy** | *Sairento VR* × *Hellsweeper VR* banked wall-runs, cross-aisle ricochet kicks, crouch-slides, apex `0.25x` bullet-time, parry-slingshots, mid-air sword throw/recall & aerial 3D runes |
| **Namespace** | `vesper::vr::combat_iter::iter13` |
| **Primary Resource / Loop** | `focus_energy` (`0..100`) drives apex/slide `0.25x` Bullet-Time (refilled by aerial kills, `+PARRY SLINGSHOT`, and slide evasions); **Crest Inversion** (`<= 2.32 m` ceiling) awards `1.60x` damage (`+CREST SHOT` / `+APEX SLASH`) and lands at exact `0.0000 m` STAGE anchor |
| **Quest 3 Touch Plus Controls** | `thumbstick_click` (non-locomotion jump trigger) launches Wall-Run / Wall-Kick Ricochet / Upright Vault / Crest Inversion (`kAllowStickLocomotion == false`); `Trigger` + `Grip` release mid-swing throws 1H Sword, empty-hand `Grip` snaps Telekinetic Recall (`recall_snap`); empty-hand `Trigger` traces `Ignis`/`Fulmen`/`Vespera` 3D runes (`rune_complete`); `parry_clang` `+PARRY SLINGSHOT` (`60 ms` hitstop); `A/X` 5-ammo cycle, `B/Y` holster/latch |
| **Playspace Footwork Role** | `clearWalkingRoom` wall proximity (`|x| >= 0.30 m` or lean) triggers banked Wall-Run (`<= 22°` roll, `|x| <= 0.80 m`, `<= 2.32 m` ceiling); physical crouch (`<= 1.15 m`) + lunge (`>= 22 cm`) triggers **Ossuary Slide** (`0` HP vs high sweeps/volleys); strict `frameChange()` invariance (`0.000059 m/s` false speed, `0` false cuts/thrusts/spins) |
| **24-Weapon Differentiation** | All 24 weapons (`6/6/6/6`) with per-weapon aerial/throw/spin trait modifiers: 6 Swords (cut/thrust/parry-slingshot/throw-recall), 6 Pistols (`4/5/6/8/10/12` round-preserving cylinders + 0-cost Free Riposte), 6 strictly 2H 3-mode Polearms (`0.0 HP` sweep / projectile-only `PolearmSpin` shield), 6 foregrip-braced Lever Rifles (`RifleLeverGesture` + strict release gate + aerial `+APEX LANCE`) |
| **Video Handoff Spec** | [VIDEO_HANDOFF.md](13_sairento_hellsweeper_acrobatics/VIDEO_HANDOFF.md) |

---

## Verified Metrics (`run_all_checks.sh`)

All **15** C++20 targets compile with `c++ -std=c++20 -O2 -Wall -Wextra -Werror` (**0 warnings**) and pass cleanly:

| Suite Target | Source | Result | Verified Key Metrics |
|---|---|---|---|
| **Shared Core (`roster_24`)** | `check_roster.cpp` | **PASS** | `24` weapons (`6/6/6/6`, `0` manifest mismatches, pistol caps `4/5/6/8/10/12`), 6DoF cut/thrust/holster/`frameChange()` (`< 1e-3 m/s`), `PlayspaceLocomotion` (`clearWalkingRoom`, lean `>= 16 cm`, lunge `>= 22 cm`, crouch `<= 1.15 m`, `0.0 m` anchor return) |
| **Quest 3 Core (`quest3_controls`)** | `check_quest3.cpp` | **PASS** | `TouchPlusInput` (`kAllowStickLocomotion == false`), `A/B/X/Y` + analog trigger/grip edges, `TrackingVolume` (`150° H × 120° V`, `0.35 s` IMU grace), `Q3HolsterSlot` (`LeftHip`/`RightHip`/`ChestLeft`/`ChestRight`), `HapticQueue`, `Quest3Rig` `frameChange()` invariance |
| **Iter 01 — Blood & Brass v2** | `01_blood_and_brass_v2/check_sim.cpp` | **PASS** | `checks=219`, `weapons_used=24/24`, `final_style=4151 (ULTRAKILL)`, `boss_hp=4032.6`, 24-slot per-weapon Freshness, `+PARRY`/`+PROJECTILE BOOST`/`+RICOSHOT`/`+GUARD SHATTER`/`+SPIN DEFLECT`/`+LEVER SNAP`/`+RAILCOIN`/`+EVADE`, `0` false `frameChange()` triggers |
| **Iter 02 — Posture Duel** | `02_sekiro_posture_duel/check_sim.cpp` | **PASS** | `weapons=24/24`, `deflects=2`, `imperfect_blocks=2`, `player_breaks=1`, `mikiri=1`, `crouch_backstep=2`, `sidestep=1`, `pistol_parries=6`, `bolt_ripostes=1`, `polearm(cut=6,sweep=6,spin=6)`, `rifle(lever=6,shatter=6)`, `deathblows=6`, `hitstops=28`, `frame_change_false=0` |
| **Iter 03 — Stillness & Glass** | `03_superhot_tactical/check_sim.cpp` | **PASS** | `24/24` weapons exercised, `still=0.04x`, `active=1.00x`, `frameChange=0.000m/s`, `cuts=12`, `pistols=6`, `rifles=6`, `holsters=1`, 3-lane slow-mo danmaku weave (`0` hits), mid-air bolt slice & empty-hand catch/throw-back, `dolmen_oracle` 3-enemy pierce |
| **Iter 04 — Surgical Ossuary** | `04_anatomical_dismemberment/check_sim.cpp` | **PASS** | `checks=230`, `weapons=24/24`, `ammo_cycles=5`, `cyl_toggles=2`, `severs[bell=1,arm=9,legs=1,core=3,coup=1]`, `flank_severs=2`, `crouch_legs=1`, `evades=1`, `ammo[heavy=1,cinder=1,bile=1,aether=1]`, `sword[cuts=8,thrusts=2,parries=1,waggles_rej=59]`, `pistol[shots=12,ripostes=1]`, `polearm[cuts=7,sweeps=1,sweep_hp=0.0,spin=1,unbraced_rej=5]`, `rifle[shots=8,lever=1,gate_blk=1,unbraced_rej=1]`, `fluid_drops=96/96`, `hitstops=20` |
| **Iter 05 — Arcane Gun-Fu** | `05_dual_grimoire_gunfu/check_sim.cpp` | **PASS** | `checks=183`, `weapons=24/24`, `runes=4/4` (`Ignis`, `Vespera`, `Fulmen`, `Sanguis`), `alchemy=4/4` (`CorrosiveNova`, `ChainLightning`, `StasisShatter`, `IchorSiphon`), `q3_controls=OK`, `ward_circle=OK`, `frameChange=0.000m/s` |
| **Iter 06 — Iron Vanguard Phalanx** | `06_iron_vanguard_phalanx/check_sim.cpp` | **PASS** | `136 checks`, `24/24` roster weapons, 3-enemy directional guard rails (`<= 35°` `rail_lock` + `parry_clang` + Interrupt-Swap Counter), Quest 3 Touch Plus, `PlayspaceLocomotion` (`+PIVOT GUARD`, sidestep/crouch Pincer Evade) + `frameChange()` verified |
| **Iter 07 — Arkham Fall Crawler** | `07_arkham_fall_crawler/check_sim.cpp` | **PASS** | `8/8` test suites, `24/24` weapons (`6/6/6/6`, caps `4/5/6/8/10/12`), 4 amber Guard Rails (`<= 42°` `HOLD`/`PARRY`), 4-mark Signed Counter (`CUT <= 49°` + `THRUST >= 9.5 cm`), Dual-Wield & 2H Dual-Counter, `>= 5x` Takedown, `A+B`/`X+Y` Relic Surge, `>= 16 cm` teal clearance dodge, strict 4-weapon rules, `frameChange()` invariant |
| **Iter 08 — Tactical FPS Ossuary** | `08_tactical_fps_ossuary/check_sim.cpp` | **PASS** | `9/9` test suites, `24/24` roster weapons, 6DoF iron-sight alignment (`<= 4.5°` = `2.0x` Weak-Point Crit), 2H foregrip brace (`0.35x` recoil) + piercing Choir Lance, `4/5/6/8/10/12` cylinder reload (`B/Y`, flick, hip pouch), Lever Rifle `RifleLeverGesture` + release gate + `+QUICK CYCLE`, 5 `vesper::Ammo`, Interception-Reload -> Free Ivory Riposte, jamb/crouch cover + `+PEEK CRIT`, CQB Sword & 2H 3-mode Polearm, `frameChange()` invariant |
| **Iter 09 — Stylish Action** | `09_character_action_spectacle/check_sim.cpp` | **PASS** | `348 checks`, `24/24` roster weapons, Bayonetta Witch Time (`<= 140 ms` sidestep/crouch -> `0.22x` slow-mo, `0` dmg), DMC Style `D..SSS`, Launchers + Pistol Air-Juggles, Royal Guard (`<= 100 ms`, `4` pips) & Royal Release, Exceed (`1.45x`), Ossuary Ascension (`A+B`/`X+Y`), `+SWITCH CANCEL`, strict 4-weapon rules, `frameChange()` invariant |
| **Iter 10 — Sovereign Momentum** | `10_physics_momentum_duel/check_sim.cpp` | **PASS** | `8/8` test suites, `24/24` roster weapons, 6DoF `mass_kg`/`length_m` momentum & `+STEP MOMENTUM`, Blade-on-Blade Bind (`<= 35°`, `bind_grind`) → Wind-Around Riposte (`1.85x`, `55 ms` hitstop), 2H Polearm `brace_distance_m` leverage & strict 3 modes, `4/5/6/8/10/12` Pistols + 0-cost Riposte, braced Lever Rifles + release gate, `frameChange()` invariant |
| **Iter 11 — Reliquary Colossus** | `11_monster_hunt_weakpoint/check_sim.cpp` | **PASS** | `8/8` test suites, `24/24` roster weapons, 4 breakable boss parts (`CenserCrown`, `LeftGauntlet`, `RightGauntlet`, `LanternHeart`), Toppled Stagger (`2.25x` crit) & Phase 2, 3-Tier True Charged Slash (`Lv1..Lv3`, `3x charge_tier` haptics, `2.4x` part-break), crouch sweep-duck & sidestep slam-evade, strict 4-weapon rules, `frameChange()` invariant |
| **Iter 12 — Vesper Grand Synthesis** | `12_vesper_grand_synthesis/check_sim.cpp` | **PASS** | `369 checks`, `24/24` roster weapons, amber `BLOCK` rails (`<= 42°`) + Perfect Parry (`<= 110 ms`, `60 ms` hitstop), close-range Blood-is-Fuel + `D..SSS` Flow & `+ARSENAL SWITCH`, `0.30x` Focus Window (`<= 140 ms` evade) + 3D `Ignis`/`Vespera` Runes, 4-class Weak-Point Finishers, strict 4-weapon rules, `frameChange()` invariant |
| **Iter 13 — Vesper Valkyrie** | `13_sairento_hellsweeper_acrobatics/check_sim.cpp` | **PASS** | `8/8` test suites, `24/24` roster weapons, banked Wall-Run (`<= 22°` roll, `<= 2.32 m` ceiling, `|x| <= 0.80 m`) & Wall-Kick Ricochet, physical Crouch-Slide (`0` HP damage), Apex `0.25x` Bullet-Time & Crest Inversion (`1.60x`, `0.000000 m` STAGE anchor drift), `+PARRY SLINGSHOT` (`60 ms` hitstop), 1H Sword Throw & Telekinetic Recall, aerial 3D Runes (`Ignis`/`Fulmen`/`Vespera`), strict 4-weapon rules, `frameChange()` invariant (`0.000059 m/s`) |

---

## Demo Videos & Video Rendering Handoffs

### Rendered Previews (Iterations 01–03)

Each rendered iteration includes a reproducible 20-second synthetic 3D gameplay preview (`1280x720`, `30 fps`, H.264 `yuv420p` + muxed stereo AAC) driven by its real C++20 `sim.hpp` and rendered with real PSX MD3 enemies, CC0 Infirmary Relic MD3 weapons, and live `STAGE` playspace radar, plus a 3x2 contact sheet (`demo_frames.jpg`).

| Iteration | Preview MP4 | Contact Sheet | Verified `ffprobe` Specs | Size | Render Command |
|---|---|---|---|---|---|
| **01 — Blood & Brass v2** | [demo_preview.mp4](01_blood_and_brass_v2/demo_preview.mp4) | [demo_frames.jpg](01_blood_and_brass_v2/demo_frames.jpg) | `h264` (`yuv420p`), `1280x720`, `30 fps` (`600` frames), `20.000s`, stereo `aac` (`32000 Hz`, 2 ch, `~167 kbps`) | `19,771,401 B` (`18.9 MiB`) | `python3 prototypes/combat_iterations/01_blood_and_brass_v2/render_demo.py` |
| **02 — Posture Duel** | [demo_preview.mp4](02_sekiro_posture_duel/demo_preview.mp4) | [demo_frames.jpg](02_sekiro_posture_duel/demo_frames.jpg) | `h264` (`yuv420p`), `1280x720`, `30 fps` (`600` frames), `20.000s`, stereo `aac` (`32000 Hz`, 2 ch, `~164 kbps`) | `13,989,971 B` (`13.3 MiB`) | `python3 prototypes/combat_iterations/02_sekiro_posture_duel/render_demo.py` |
| **03 — Stillness & Glass** | [demo_preview.mp4](03_superhot_tactical/demo_preview.mp4) | [demo_frames.jpg](03_superhot_tactical/demo_frames.jpg) | `h264` (`yuv420p`), `1280x720`, `30 fps` (`600` frames), `20.000s`, stereo `aac` (`32000 Hz`, 2 ch, `~162 kbps`) | `9,140,013 B` (`8.7 MiB`) | `python3 prototypes/combat_iterations/03_superhot_tactical/render_demo.py` |

- **01 (`01_blood_and_brass_v2`)**: Shows `STAGE PLAYSPACE RADAR`, Style Rank climbing `B -> S -> SS -> SSS -> ULTRAKILL`, per-weapon Freshness bars, Blood-is-Fuel vs. Hard Damage clear, `+PARRY`, `+PROJECTILE BOOST`, 3-coin `+RICOSHOT`, 3-mode Polearm (`+GUARD SHATTER` at `0 HP`), and Lever Rifle `+LEVER SNAP` / `+RAILCOIN`.
- **02 (`02_sekiro_posture_duel`)**: Shows top Enemy Posture Bar (`33% -> 80% -> POSTURE BROKEN! -> 100%`), bottom Player Posture + HP + 6DoF rail angle, `STAGE FLOOR RADAR` with crouch/height telemetry, Perfect Deflect (`0 HP` chip), Perilous Sweep crouch & Mikiri Counter, Pistol Parry-Interrupt, Polearm Pinwheel Spin Deflect, Lever Rifle Armor Shatter, and axial-thrust Visceral Deathblow (`75 ms` hitstop).
- **03 (`03_superhot_tactical`)**: Shows live `time_scale` color grading (`0.04x` icy crystalline stillness with glowing crimson danmaku trails -> `1.00x` full warm ossuary color), `TIME SCALE` + 6DoF speed + weapon mass/time-cost HUD, `STAGE PLAYSPACE` radar (`CROUCH WEAVE!`, `HITS TAKEN: 0`), light-blade bolt slice, empty-hand mid-air bolt catch & throw-back, 12-round `vesper_bellows` cylinder HUD, 2-handed `mourning_oar` Pinwheel Shield & `0.0 HP DMG` Guard Sweep, and `dolmen_oracle` braced 3-enemy pierce.

### Rendered previews and handoff specifications (iterations 04–13)

Iterations 04–13 ship with self-contained `VIDEO_HANDOFF.md` specifications for a dedicated video-rendering agent, including exact C++20 `sim.hpp` API calls, verified PSX MD3 enemy and `kRoster24` MD3 weapon asset paths, 20.0-second beat-by-beat choreography, HUD/radar/overlay specs, the *Nocte Tacita* WAV path, references to `01_blood_and_brass_v2/render_demo_native.cpp` & `render_demo.py`, and exact `ffmpeg` / `ffprobe` / contact-sheet commands:

| Iteration | Preview and contact sheet | Video Handoff Spec | Key Visual Overlays & Beats |
|---|---|---|---|
| **04 — Surgical Ossuary** | [Video](04_anatomical_dismemberment/demo_preview.mp4) · [Contact sheet](04_anatomical_dismemberment/demo_frames.jpg) | [04_anatomical_dismemberment/VIDEO_HANDOFF.md](04_anatomical_dismemberment/VIDEO_HANDOFF.md) | Live 4-zone Anatomy Diagram (`HeadBell`, `WeaponArm`, `LegsStilts`, `CoreSeal`), 3D cutting-plane guide arc, `+FLANK SEVER 1.5x`, crouch hamstring cripple → grounded `+COUP DE GRACE`, `A`/`X` ammo & `B`/`Y` round-preserving cylinder HUD, `Aether` seam reveal → `+CORE RUPTURE` |
| **05 — Arcane Gun-Fu** | [Video](05_dual_grimoire_gunfu/demo_preview.mp4) · [Contact sheet](05_dual_grimoire_gunfu/demo_frames.jpg) | [05_dual_grimoire_gunfu/VIDEO_HANDOFF.md](05_dual_grimoire_gunfu/VIDEO_HANDOFF.md) | Glowing 3D `STAGE` Floor Ward Circle (`+25%` inside vs. step-out `+EVADE`), 3D free-hand rune ribbons (`Ignis`, `Vespera`, `Fulmen`, `Sanguis`), 4 Ammo×Rune detonations (`CorrosiveNova`, `ChainLightning`, `StasisShatter`, `IchorSiphon`), tracked Chest/Hip sling swaps (`B`/`Y`) → 2H Polearm & Lever Rifle finishers |
| **06 — Iron Vanguard Phalanx** | [Video](06_iron_vanguard_phalanx/demo_preview.mp4) · [Contact sheet](06_iron_vanguard_phalanx/demo_frames.jpg) | [06_iron_vanguard_phalanx/VIDEO_HANDOFF.md](06_iron_vanguard_phalanx/VIDEO_HANDOFF.md) | 180-degree Phalanx Compass (`LEAD`, `L-FLANK`, `R-FLANK`), 3D diegetic Guard-Rail ribbons (`<= 35°` `rail_lock` → `parry_clang`), `1.35 s` Interrupt-Swap countdown bar, physical HMD yaw `+PIVOT GUARD`, sidestep/crouch Pincer Evade, and `0 HP` 3-enemy `+PHALANX SHATTER` |
| **07 — Arkham Fall Crawler** | [Video](07_arkham_fall_crawler/demo_preview.mp4) · [Contact sheet](07_arkham_fall_crawler/demo_frames.jpg) | [07_arkham_fall_crawler/VIDEO_HANDOFF.md](07_arkham_fall_crawler/VIDEO_HANDOFF.md) | 3D Amber `BLOCK` Rail ribbons (`<= 42°` `HOLD` → `PARRY`), 3D Signed Counter `CUT` chevrons & nested `THRUST` arches, Freeflow `COMBO xN` + `TAKEDOWN READY` (`>= 5x`) + `RELIC SURGE` bar, teal-clearance STAGE radar, Dual-Counter & strict 4-weapon showcase |
| **08 — Tactical FPS Ossuary** | [Video](08_tactical_fps_ossuary/demo_preview.mp4) · [Contact sheet](08_tactical_fps_ossuary/demo_frames.jpg) | [08_tactical_fps_ossuary/VIDEO_HANDOFF.md](08_tactical_fps_ossuary/VIDEO_HANDOFF.md) | World-projected 6DoF Iron-Sight Reticle (`<= 4.5°` `2.0x WP LOCK`, `0.35x` braced recoil ring), weapon-side `P H C B A` ammo glyphs & radial cylinder/release-gate LED, STAGE Cover-Peek radar (`COVER: JAMB/CROUCH` vs. `+PEEK CRIT`), Interception-Reload → Ivory Riposte & Choir Lance pierce |
| **09 — Stylish Action** | [Video](09_character_action_spectacle/demo_preview.mp4) · [Contact sheet](09_character_action_spectacle/demo_frames.jpg) | [09_character_action_spectacle/VIDEO_HANDOFF.md](09_character_action_spectacle/VIDEO_HANDOFF.md) | Top-right DMC Stylish Rank crest (`D..SSS`), violet-gold Witch Time screen tint & `0.22x` clock bar, `4`-pip Royal Charge + `3`-notch Exceed + Ossuary Ascension cluster, airborne Pistol Air-Juggle, `+SWITCH CANCEL`, and STAGE `16 cm` / crouch radar |
| **10 — Sovereign Momentum** | [Video](10_physics_momentum_duel/demo_preview.mp4) · [Contact sheet](10_physics_momentum_duel/demo_frames.jpg) | [10_physics_momentum_duel/VIDEO_HANDOFF.md](10_physics_momentum_duel/VIDEO_HANDOFF.md) | Momentum & Kinetic Energy arc meter (`+STEP MOMENTUM`), 3D Blade-on-Blade Bind clash sparks & wind-around arrow (`<= 35°` → `1.85x` Bind Riposte), 2H Polearm leverage grip-span bar, and STAGE forward-step / sidestep radar |
| **11 — Reliquary Colossus** | [Video](11_monster_hunt_weakpoint/demo_preview.mp4) · [Contact sheet](11_monster_hunt_weakpoint/demo_frames.jpg) | [11_monster_hunt_weakpoint/VIDEO_HANDOFF.md](11_monster_hunt_weakpoint/VIDEO_HANDOFF.md) | 4-part Boss Integrity HUD (`CenserCrown`, `LeftGauntlet`, `RightGauntlet`, `LanternHeart`), `TOPPLED! 2.25x CRIT` banner, 3-Tier True Charged Slash gauge (`Lv1..Lv3`, `2.4x`), Phase 2 enraged lantern glow, and STAGE crouch/slam-zone radar |
| **12 — Vesper Grand Synthesis** | [Video](12_vesper_grand_synthesis/demo_preview.mp4) · [Contact sheet](12_vesper_grand_synthesis/demo_frames.jpg) | [12_vesper_grand_synthesis/VIDEO_HANDOFF.md](12_vesper_grand_synthesis/VIDEO_HANDOFF.md) | Amber `BLOCK` rail ribbon (`<= 42°`) + `60 ms` Parry flash, `D..SSS` Flow Rank & Blood-is-Fuel proximity ring (`<= 2.4 m`), `0.30x` Focus Window vignette + 3D `Ignis`/`Vespera` rune trails, Weak-Point lock diamond, and STAGE radar |
| **13 — Vesper Valkyrie** | [Video](13_sairento_hellsweeper_acrobatics/demo_preview.mp4) · [Contact sheet](13_sairento_hellsweeper_acrobatics/demo_frames.jpg) | [13_sairento_hellsweeper_acrobatics/VIDEO_HANDOFF.md](13_sairento_hellsweeper_acrobatics/VIDEO_HANDOFF.md) | Dynamic banked horizon (`±22°`) & `2.32 m` vault ceiling indicator, `0.25x` Bullet-Time vignette & Focus gauge, `CREST 1.60x` badge, spinning thrown-sword recall tether, 3D `Ignis`/`Fulmen`/`Vespera` rune ribbons, Polearm shield disc, and STAGE `0.0000 m` anchor radar |

---

## Run Instructions

Run the full **15-target** build and verification suite from the repository root:

```bash
./prototypes/combat_iterations/run_all_checks.sh
```

Override the compiler or Iron Soldier XR header path if needed:

```bash
CXX=clang++ IRON_INCLUDE=/home/blux/de-xr/Iron-Soldier-XR/include ./prototypes/combat_iterations/run_all_checks.sh
```

## Directory Layout

```text
prototypes/combat_iterations/
├── README.md                          # 13-way comparison matrix, Quest 3 controls, metrics & handoffs
├── run_all_checks.sh                  # Builds & runs all 15 C++20 checks (-Wall -Wextra -Werror)
├── roster_24.hpp                      # Shared kRoster24, SixDoFRig, PlayspaceLocomotion
├── check_roster.cpp                   # Shared core verification harness
├── quest3_controls.hpp                # Standard Meta Quest 3 Touch Plus 6DoF controls, tracking & haptics
├── check_quest3.cpp                   # Quest 3 Touch Plus verification harness
├── 01_blood_and_brass_v2/
│   ├── DESIGN.md
│   ├── sim.hpp
│   ├── check_sim.cpp
│   ├── render_demo_native.cpp
│   ├── render_demo.py
│   ├── demo_preview.mp4
│   └── demo_frames.jpg
├── 02_sekiro_posture_duel/
│   ├── DESIGN.md
│   ├── sim.hpp
│   ├── check_sim.cpp
│   ├── render_demo_native.cpp
│   ├── render_demo.py
│   ├── demo_preview.mp4
│   └── demo_frames.jpg
├── 03_superhot_tactical/
│   ├── DESIGN.md
│   ├── sim.hpp
│   ├── check_sim.cpp
│   ├── render_demo_native.cpp
│   ├── render_demo.py
│   ├── demo_preview.mp4
│   └── demo_frames.jpg
├── 04_anatomical_dismemberment/
│   ├── DESIGN.md
│   ├── sim.hpp
│   ├── check_sim.cpp
│   ├── VIDEO_HANDOFF.md
│   ├── render_demo_native.cpp
│   ├── render_demo.py
│   ├── demo_preview.mp4
│   └── demo_frames.jpg
├── 05_dual_grimoire_gunfu/
│   ├── DESIGN.md
│   ├── sim.hpp
│   ├── check_sim.cpp
│   ├── VIDEO_HANDOFF.md
│   ├── render_demo_native.cpp
│   ├── render_demo.py
│   ├── demo_preview.mp4
│   └── demo_frames.jpg
├── 06_iron_vanguard_phalanx/
│   ├── DESIGN.md
│   ├── sim.hpp
│   ├── check_sim.cpp
│   ├── VIDEO_HANDOFF.md
│   ├── render_demo_native.cpp
│   ├── render_demo.py
│   ├── demo_preview.mp4
│   └── demo_frames.jpg
├── 07_arkham_fall_crawler/
│   ├── DESIGN.md
│   ├── sim.hpp
│   ├── check_sim.cpp
│   ├── VIDEO_HANDOFF.md
│   ├── render_demo_native.cpp
│   ├── render_demo.py
│   ├── demo_preview.mp4
│   └── demo_frames.jpg
├── 08_tactical_fps_ossuary/
│   ├── DESIGN.md
│   ├── sim.hpp
│   ├── check_sim.cpp
│   ├── VIDEO_HANDOFF.md
│   ├── render_demo_native.cpp
│   ├── render_demo.py
│   ├── demo_preview.mp4
│   └── demo_frames.jpg
├── 09_character_action_spectacle/
│   ├── DESIGN.md
│   ├── sim.hpp
│   ├── check_sim.cpp
│   ├── VIDEO_HANDOFF.md
│   ├── render_demo_native.cpp
│   ├── render_demo.py
│   ├── demo_preview.mp4
│   └── demo_frames.jpg
├── 10_physics_momentum_duel/
│   ├── DESIGN.md
│   ├── sim.hpp
│   ├── check_sim.cpp
│   ├── VIDEO_HANDOFF.md
│   ├── render_demo_native.cpp
│   ├── render_demo.py
│   ├── demo_preview.mp4
│   └── demo_frames.jpg
├── 11_monster_hunt_weakpoint/
│   ├── DESIGN.md
│   ├── sim.hpp
│   ├── check_sim.cpp
│   ├── VIDEO_HANDOFF.md
│   ├── render_demo_native.cpp
│   ├── render_demo.py
│   ├── demo_preview.mp4
│   └── demo_frames.jpg
├── 12_vesper_grand_synthesis/
│   ├── DESIGN.md
│   ├── sim.hpp
│   ├── check_sim.cpp
│   ├── VIDEO_HANDOFF.md
│   ├── render_demo_native.cpp
│   ├── render_demo.py
│   ├── demo_preview.mp4
│   └── demo_frames.jpg
└── 13_sairento_hellsweeper_acrobatics/
    ├── DESIGN.md
    ├── sim.hpp
    ├── check_sim.cpp
    ├── VIDEO_HANDOFF.md
    ├── render_demo_native.cpp
    ├── render_demo.py
    ├── demo_preview.mp4
    └── demo_frames.jpg
```
