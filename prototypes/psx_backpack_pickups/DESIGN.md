# Saturn / PSX Trail Sack & Belt Purse — Spatial VR Contract

This document records the exact **Into the Radius**-style spatial VR inventory contract for the Sega Saturn / PSX angular redesign of Vesper Ossuary's **Trail Sack** (`models/trail_sack.md3`) and **5-Pocket Belt Purse** (`models/bullet_pouch.md3`).

All dimensions, socket offsets, and interaction rules are derived directly from:
- `native/controls_scene.cpp` (`cell`, `handle`, `lanternHook`, `doll`, `bookRest`, `beltPocket`, `drawPack`)
- `native/vr_inventory.hpp` & `native/ammunition.hpp` (`loads` order & colours, 24-slot capacity)
- `player/vr-controls.md` (physical grab, stow, lantern clip, grimoire dock, map unfold, waist reload)
- `player/trail-sack.glb` (`0.414 × 0.2778 × 0.624 m`)

---

## 1. Coordinate System Mapping (GLB Y-up → MD3 Z-up)

Vesper Ossuary's runtime (`native/controls_scene.cpp`) and `player/trail-sack.glb` use right-handed Y-up where **`+Z`** is the open storage face (facing the player), **`+X`** is the player's right (lantern hook side), and **`+Y`** is up.

MD3 v15 uses right-handed Z-up (`+X` forward, `+Y` left of model / viewer's right when facing the open sack, `+Z` up, `32 MD3 units = 1.0 m`). The exact right-handed cyclic permutation (`det = +1`) is:

| Axis Meaning | Runtime / GLB `(gx, gy, gz)` | MD3 `(x, y, z)` |
|---|---|---|
| Open storage face (toward player) | `+Z` | `+X` |
| Viewer's right (lantern hook side) | `+X` | `+Y` |
| Viewer's left (equipment doll side) | `-X` | `-Y` |
| Up (grab handle & vellum map) | `+Y` | `+Z` |

Formula: `(x_md3, y_md3, z_md3) = (gz, gx, gy)`.

---

## 2. Trail Sack (`models/trail_sack.md3`)

- **Style**: Flat-faceted Sega Saturn / PSX angular geometry (strictly 3-/4-/6-sided polyhedra, wedges, bevelled slabs, folded quad strips; zero spheres or round cylinders).
- **Budget**: `<= 850` triangles, 1 surface, 256×256 RGB555 + 4×4 Bayer ordered-dither TGA skin (`skins/trail_sack_<hash>.tga`).
- **Physical Bounds (Unfolded, `f12`)**:
  - Width (`Y`): `[-0.207, +0.207] m` (`0.414 m` across gusseted side pouches; brass lantern hook extends right to `+0.242 m`)
  - Depth (`X`): `[-0.224, +0.036] m` (`0.260 m` from back shoulder harness straps to front pocket rim)
  - Height (`Z`): `[-0.285, +0.333] m` (`0.618 m` from reinforced angular base to top of unfolded vellum survey map; sack body reaches `Z = +0.177 m` at the grab handle)

### Exact Into the Radius Sockets (MD3 Tags)

| MD3 Tag | GLB / Native `(gx, gy, gz)` m | MD3 `(x, y, z)` m | Spatial Role |
|---|---|---|---|
| `tag_origin` | `(0.000, 0.000, 0.000)` | `(0.000, 0.000, 0.000)` | Pack center / runtime `pack` pose anchor |
| `tag_handle` | `(0.000, +0.177, 0.000)` | `(0.000, 0.000, +0.177)` | Exact top grab handle center (`handle()`) |
| `tag_pocket_center` | `(0.000, -0.0475, +0.027)` | `(+0.027, 0.000, -0.0475)` | Center of the 4×6 open pocket grid (`cell(0..23)`) |
| `tag_lantern_hook` | `(+0.237, +0.095, -0.064)` | `(-0.064, +0.237, +0.095)` | Right-side brass lantern bail hook (`lanternHook()`) |
| `tag_grimoire_dock` | `(0.000, -0.330, +0.040)` | `(+0.040, 0.000, -0.330)` | Under-sack floating spellbook dock (`bookRest()`) |
| `tag_map_panel` | `(0.000, +0.262, +0.012)` (open) | Animated per frame | Vellum floor survey panel center (hinge at `z = +0.191 m`) |
| `tag_doll_zone` | `(-0.320, +0.003, +0.040)` | `(+0.040, -0.320, +0.003)` | Left-side equipment paper-doll clearance (`doll()`) |

### Open Pocket Cell Grid & Unobstructed Front Volume
- **Capacity**: 4 to 24 spatial cells (`Inventory::maxSlots = 24`), arranged in **4 columns × 6 rows**:
  - Column centers (`Y_md3`): `{-0.099, -0.033, +0.033, +0.099} m` (`0.066 m` pitch)
  - Row centers (`Z_md3`): `{+0.105, +0.044, -0.017, -0.078, -0.139, -0.200} m` (`0.061 m` pitch)
  - Socket depth (`X_md3`): `+0.027 m` (canvas lining sits back at `X = -0.010 m`; angular front rim frames `X = +0.034 m`).
- **Unobstructed Front Volume**: No lid, flap, strap, or handle ever crosses `X > -0.010 m` inside `Y ∈ [-0.135, +0.135]`, `Z ∈ [-0.230, +0.135]`. The vellum survey folds **backward** (`-X`) behind the top collar so the pocket bay stays 100% open and reachable in all 24 frames.
- **Left Doll Clearance**: Left side pouch terminates at `Y = -0.207 m`, leaving `0.113 m` clearance to `tag_doll_zone` (`Y = -0.320 m`) so worn armour and suture marks never clip the sack.

### 24-Frame Animation Contract (`15 fps`)

| Frames | Clip | Behavior |
|---|---|---|
| `f0` | `held_folded` | Held by `tag_handle`: vellum floor survey folded cleanly backward (`-101.4°` around `Y` at hinge `z = +0.191 m`), resting behind the top rim. |
| `f1..12` | `unfold` | Smooth ease-out hinge rotation from `-101.4°` to `0°` upright above the handle (`z ∈ [+0.193, +0.332] m`), revealing the inked dungeon floor routes, visited landmark diamonds, and crimson current-position wax seal. |
| `f13..23` | `open_idle` | Suspended mid-air idle: subtle hanging sway (`±0.004 m` vertical breath, `±1.2°` pendulum sway on the map & straps) while keeping `tag_handle` and pocket bay stable. |

---

## 3. Five-Pocket Belt Purse (`models/bullet_pouch.md3`)

- **Style**: Angular 5-slot waist cartridge rig (`1 frame`, `<= 350` tris, 256×256 RGB555 + 4×4 Bayer TGA skin `skins/bullet_pouch_<hash>.tga`).
- **Layout**: Five clearly separated angular leather cartridge pockets mounted left-to-right (`-Y` → `+Y`) along a shallow faceted waist belt strap with brass belt-keeper loops, stitched angled flaps, and color-coded piping matching `native/ammunition.hpp`:

| Left-to-Right Order | Ammo Key | MD3 Tag | Piping RGB (0..1) | Visual Identity |
|---|---|---|---|---|
| 1 (Leftmost) | `plain` | `tag_slot_plain` | `(0.83, 0.70, 0.41)` | Tarnished brass / ochre |
| 2 | `heavy` | `tag_slot_heavy` | `(0.64, 0.73, 0.90)` | Cold iron / steel-blue |
| 3 (Center) | `cinder` | `tag_slot_cinder` | `(1.00, 0.34, 0.085)` | Ember orange-red |
| 4 | `bile` | `tag_slot_bile` | `(0.53, 0.90, 0.18)` | Acidic verdigris green |
| 5 (Rightmost) | `aether` | `tag_slot_aether` | `(0.74, 0.40, 1.00)` | Luminous amethyst violet |

- **Dimensions**: Width `~0.39 m` (`Y ∈ [-0.195, +0.195]`), depth `~0.11 m` (shallow waist curve), height `~0.095 m` (`Z ∈ [0.0, +0.095]`, grounded at `z = 0`).
- **Tags**: `tag_origin`, `tag_slot_plain`, `tag_slot_heavy`, `tag_slot_cinder`, `tag_slot_bile`, `tag_slot_aether` (each slot tag sits at the top mouth of its corresponding pocket for direct waist-pull cartridge drawing and 6-round casket pouring).

After regenerating the active models, refresh their manifest from the repository root with `python3 prototypes/psx_backpack_pickups/refresh_manifest.py`. The manifest is the active roster; retired studies are not rebuilt.
