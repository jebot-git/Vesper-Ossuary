# Vesper Ossuary — 6DoF Room-Scale Combat Iterations

Three standalone C++20 VR combat prototypes built on a shared 24-weapon CC0 Infirmary Relic foundation (`roster_24.hpp`), exploring three distinct combat philosophies while strictly enforcing Vesper Ossuary's physical VR design pillars.

## Shared Hard Design Points (Verified Across All 3 Iterations)

1. **True 6DoF Physical Controls (`SixDoFRig`)**:
   - Every attack, parry, coin toss, cylinder flick, holster draw/stow, polearm spin, and lever cycle is driven by tracked 6DoF hand poses (`hands::Pose`), linear/angular velocities, and native gesture recognizers (`PolearmSpin`, `RifleLeverGesture`, `pistol::headSlot/loadSlot`).
   - All four Vesper weapon class rules are strictly preserved:
     - **6 Swords**: Deliberate cuts (`>= 95 ms`, coherent travel `>= min_cut_travel_m`), axial thrusts (`>= 9.5 cm`, `>= 55 ms`, `>= 3` samples, `>= 6 cm` pullback reset), and physical parry/deflection.
     - **6 Polearms**: Strictly two-handed (`two_handed_braced` required) with strict 3-mode separation — fluid cut (HP), around-body/overhead sweep (**`0.0` HP**, guard/posture shatter), and front `PolearmSpin::shield` (**projectile-only** deflection).
     - **6 Pistols**: Real Night Study cylinder capacities (**`4 / 5 / 6 / 8 / 10 / 12`**), round-preserving cylinder open/close, all 5 `vesper::Ammo` types (`Plain`, `Heavy`, `Cinder`, `Bile`, `Aether`), and bolt-catch riposte.
     - **6 Lever-Action Rifles**: Strictly foregrip-braced (`two_handed_braced`), side-port single-round loading (`4–6` rounds), manual down-and-back `RifleLeverGesture` while holding trigger, and mandatory trigger release before the next shot.
2. **Real Room-Scale Playspace Locomotion (`PlayspaceLocomotion`)**:
   - **Zero artificial locomotion** — no WASD, no thumbstick sliding, and no button-dash.
   - Uses `vesper::vr::clearWalkingRoom(...)` (`native/physical_room.hpp`) to compute and clamp physical movement inside safe STAGE bounds, detecting physical lateral dodge lean (`>= 16 cm`), forward Mikiri lunge (`>= 22 cm`), and crouch (`head y <= 1.15 m`).
   - Enforces `frameChange()` hand-reframe invariance (`0.000 m/s` false hand velocity, `0` false cuts/thrusts/time-spikes) and exact `0.0 m` STAGE anchor return.
3. **Full 24-Weapon CC0 Infirmary Relic Roster (`kRoster24`)**:
   - Exact 1:1 match (`0` mismatches) with `prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic/manifest.json` (`slot_id`, `class`, `length_m`, `model_path`): 6 Swords, 6 Polearms, 6 Pistols, 6 Lever-Action Rifles, each with its own distinct `WeaponTrait`.

---

## 3-Way Architectural Comparison Matrix

| Dimension | Iteration 01 — Blood & Brass v2 (`01_blood_and_brass_v2/`) | Iteration 02 — Ossuary Deflection & Posture Duel (`02_sekiro_posture_duel/`) | Iteration 03 — Stillness & Glass (`03_superhot_tactical/`) |
|---|---|---|---|
| **Core Combat Fantasy** | High-tempo *ULTRAKILL* style escalation & weapon-juggling in room-scale VR | *Sekiro* blade-plane deflection & *Bloodborne* ranged parry-interrupt dueling | *SUPERHOT VR* continuous 6DoF motion-driven time-dilation & danmaku tactics |
| **Namespace** | `vesper::vr::blood_brass_v2` | `vesper::vr::posture_duel` | `vesper::vr::superhot_tactical` |
| **Primary Resource / Loop** | 8-tier Style Meter (`D..ULTRAKILL`), 24-slot **per-weapon Freshness** (`1.50x..0.00x`), Blood-is-Fuel (`<= 2.4 m`) vs. Hard Damage (`40%`, `25 HP` floor) | Dual Player/Enemy **Posture** bars (`0..100%`), `PostureBroken` weak-point openings, lethal **Visceral / Deathblow** axial thrusts | Continuous `time_scale` (`0.04x` still `<= 0.08 m/s` → `1.00x` active `>= 1.35 m/s`), mass-weighted inertia & action time bursts |
| **6DoF Signature Mechanic** | Physical off-hand Votive Coin toss (`+RICOSHOT`, `+RAILCOIN`), Sword×Pistol `+PROJECTILE BOOST`, wrist-flick cylinder reload, `+LEVER SNAP`, holster `+ARSENAL SWITCH` | Continuous 6DoF blade/shaft alignment (`<= 35°` within weapon `parry_window_s`) for Perfect Deflection vs. Imperfect Block; Pistol wind-up Parry-Interrupt; axial Visceral Deathblow | Mid-air light-blade bolt slicing, empty-hand slow-mo bolt catch & throw-back, mass-budgeted holster/reload/lever timing, slow-mo squad piercing (`dolmen_oracle`) |
| **Playspace Footwork Role** | Physical walking/lunging into `<= 2.4 m` Blood-is-Fuel range; timed sidestep (`>= 16 cm`) & crouch (`<= 1.15 m`) grant `0.22 s` evasion i-frames (`+EVADE`) | Perilous counters: Mikiri forward lunge (`>= 22 cm`) vs. thrusts, physical crouch/backstep vs. sweeps, lateral sidestep (`>= 16 cm`) vs. overheads | Physical head-weaving, lateral leaning, and ducking between 3-lane slow-motion danmaku volleys (`0` hits taken) and stepping into exact `length_m` reach |
| **24-Weapon Differentiation** | 24 independent Freshness slots + 24 `WeaponTrait` perks (e.g. rapier parry, 12-rd slow decay, halberd sweep, rail-lance pierce) | Distinct `parry_window_s` (`100–145 ms`), `posture_damage`, `guard_pressure`, pistol capacities (`4..12`), and rifle armor-shatter traits | `mass_kg` (`0.65–3.60 kg`) scales motion-time cost, `length_m` defines reach/slice corridor, and `capacity` governs reload time-cost delay |
| **Hitstop / Pacing** | `55–75 ms` hitstop on `+PARRY`, `+PROJECTILE BOOST`, `+GUARD SHATTER`, `+RAILCOIN` | `55 ms` hitstop on Perfect Deflection / Mikiri / Pistol Parry / Rifle Shatter; `75 ms` on Visceral Deathblow | Smooth Hermite time-dilation (`0.04x..1.00x`) with decaying mass-weighted action bursts |

---

## Verified Metrics (`run_all_checks.sh`)

All 4 C++20 targets compile with `c++ -std=c++20 -O2 -Wall -Wextra -Werror` (**0 warnings**) and pass cleanly:

| Suite Target | Source | Result | Verified Key Metrics |
|---|---|---|---|
| **Shared Core (`roster_24`)** | `check_roster.cpp` | **PASS** | `24` weapons (`6/6/6/6`, `0` manifest mismatches, pistol caps `4/5/6/8/10/12`), 6DoF cut/thrust/holster/`frameChange()` (`< 1e-3 m/s`), `PlayspaceLocomotion` (`clearWalkingRoom`, lean `>= 16 cm`, lunge `>= 22 cm`, crouch `<= 1.15 m`, `0.0 m` anchor return) |
| **Iter 01 — Blood & Brass v2** | `01_blood_and_brass_v2/check_sim.cpp` | **PASS** | `checks=219`, `weapons_used=24/24`, `final_style=4151 (ULTRAKILL)`, `boss_hp=4032.6`, 24-slot per-weapon Freshness, `+PARRY`/`+PROJECTILE BOOST`/`+RICOSHOT`/`+GUARD SHATTER`/`+SPIN DEFLECT`/`+LEVER SNAP`/`+RAILCOIN`/`+EVADE`, `0` false `frameChange()` triggers |
| **Iter 02 — Posture Duel** | `02_sekiro_posture_duel/check_sim.cpp` | **PASS** | `weapons=24/24`, `deflects=2`, `imperfect_blocks=2`, `player_breaks=1`, `mikiri=1`, `crouch_backstep=2`, `sidestep=1`, `pistol_parries=6`, `bolt_ripostes=1`, `polearm(cut=6,sweep=6,spin=6)`, `rifle(lever=6,shatter=6)`, `deathblows=6`, `hitstops=28`, `frame_change_false=0` |
| **Iter 03 — Stillness & Glass** | `03_superhot_tactical/check_sim.cpp` | **PASS** | `24/24` weapons exercised, `still=0.04x`, `active=1.00x`, `frameChange=0.000m/s`, `cuts=12`, `pistols=6`, `rifles=6`, `holsters=1`, 3-lane slow-mo danmaku weave (`0` hits), mid-air bolt slice & empty-hand catch/throw-back, `dolmen_oracle` 3-enemy pierce |

---

## Demo Videos

Each iteration includes a reproducible 20-second synthetic 3D gameplay preview (`1280x720`, `30 fps`, H.264 `yuv420p` + muxed stereo AAC) driven by its real C++20 `sim.hpp` and rendered with real PSX MD3 enemies, CC0 Infirmary Relic MD3 weapons, and live `STAGE` playspace radar, plus a 3x2 contact sheet (`demo_frames.jpg`).

| Iteration | Preview MP4 | Contact Sheet | Verified `ffprobe` Specs | Size | Render Command |
|---|---|---|---|---|---|
| **01 — Blood & Brass v2** | [demo_preview.mp4](01_blood_and_brass_v2/demo_preview.mp4) | [demo_frames.jpg](01_blood_and_brass_v2/demo_frames.jpg) | `h264` (`yuv420p`), `1280x720`, `30 fps` (`600` frames), `20.000s`, stereo `aac` (`32000 Hz`, 2 ch, `~167 kbps`) | `19,771,401 B` (`18.9 MiB`) | `python3 prototypes/combat_iterations/01_blood_and_brass_v2/render_demo.py` |
| **02 — Posture Duel** | [demo_preview.mp4](02_sekiro_posture_duel/demo_preview.mp4) | [demo_frames.jpg](02_sekiro_posture_duel/demo_frames.jpg) | `h264` (`yuv420p`), `1280x720`, `30 fps` (`600` frames), `20.000s`, stereo `aac` (`32000 Hz`, 2 ch, `~164 kbps`) | `13,989,971 B` (`13.3 MiB`) | `python3 prototypes/combat_iterations/02_sekiro_posture_duel/render_demo.py` |
| **03 — Stillness & Glass** | [demo_preview.mp4](03_superhot_tactical/demo_preview.mp4) | [demo_frames.jpg](03_superhot_tactical/demo_frames.jpg) | `h264` (`yuv420p`), `1280x720`, `30 fps` (`600` frames), `20.000s`, stereo `aac` (`32000 Hz`, 2 ch, `~162 kbps`) | `9,140,013 B` (`8.7 MiB`) | `python3 prototypes/combat_iterations/03_superhot_tactical/render_demo.py` |

- **01 (`01_blood_and_brass_v2`)**: Shows `STAGE PLAYSPACE RADAR`, Style Rank climbing `B -> S -> SS -> SSS -> ULTRAKILL`, per-weapon Freshness bars, Blood-is-Fuel vs. Hard Damage clear, `+PARRY`, `+PROJECTILE BOOST`, 3-coin `+RICOSHOT`, 3-mode Polearm (`+GUARD SHATTER` at `0 HP`), and Lever Rifle `+LEVER SNAP` / `+RAILCOIN`.
- **02 (`02_sekiro_posture_duel`)**: Shows top Enemy Posture Bar (`33% -> 80% -> POSTURE BROKEN! -> 100%`), bottom Player Posture + HP + 6DoF rail angle, `STAGE FLOOR RADAR` with crouch/height telemetry, Perfect Deflect (`0 HP` chip), Perilous Sweep crouch & Mikiri Counter, Pistol Parry-Interrupt, Polearm Pinwheel Spin Deflect, Lever Rifle Armor Shatter, and axial-thrust Visceral Deathblow (`75 ms` hitstop).
- **03 (`03_superhot_tactical`)**: Shows live `time_scale` color grading (`0.04x` icy crystalline stillness with glowing crimson danmaku trails -> `1.00x` full warm ossuary color), `TIME SCALE` + 6DoF speed + weapon mass/time-cost HUD, `STAGE PLAYSPACE` radar (`CROUCH WEAVE!`, `HITS TAKEN: 0`), light-blade bolt slice, empty-hand mid-air bolt catch & throw-back, 12-round `vesper_bellows` cylinder HUD, 2-handed `mourning_oar` Pinwheel Shield & `0.0 HP DMG` Guard Sweep, and `dolmen_oracle` braced 3-enemy pierce.

---

## Run Instructions

Run the full 4-target build and verification suite from the repository root:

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
├── README.md                          # This comparison matrix, demo videos & verification summary
├── run_all_checks.sh                  # Builds & runs all 4 C++20 checks (-Wall -Wextra -Werror)
├── roster_24.hpp                      # Shared kRoster24, SixDoFRig, PlayspaceLocomotion
├── check_roster.cpp                   # Shared core verification harness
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
└── 03_superhot_tactical/
    ├── DESIGN.md
    ├── sim.hpp
    ├── check_sim.cpp
    ├── render_demo_native.cpp
    ├── render_demo.py
    ├── demo_preview.mp4
    └── demo_frames.jpg
```
