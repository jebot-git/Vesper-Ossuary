"""Saturn / Dreamcast / PSX Combat Impacts, Spell Runes & Horror Special FX Builder.

Generates in prototypes/retro_vfx/impacts_and_spells/:
  - textures/: 4 crisp 64x64x6 pixel-art flipbook PNG sheets (384x64, NEAREST)
  - glb/: 11 angular faceted FX GLBs (<= 1,500 tris each, ZERO smooth spheres/blobs,
          embedded 64x64/128x128 NEAREST magFilter=9728 PNG textures + COLOR_0)
  - renders/impacts_spells_sheet.png: dark-horror Bayer-dithered preview grid
  - manifest.json: full metadata & combat.json / combat_fx.hpp event mappings

Run with:
    blender --background --factory-startup --python prototypes/retro_vfx/impacts_and_spells/build.py
"""
from __future__ import annotations

import json
import math
import shutil
import sys
from math import cos, pi, sin, tau
from pathlib import Path

import bmesh
import bpy
import numpy as np
from mathutils import Euler, Vector

HERE = Path(__file__).resolve().parent
RETRO_KIT_DIR = HERE.parents[1] / "night_study_prototypes"
if str(RETRO_KIT_DIR) not in sys.path:
    sys.path.insert(0, str(RETRO_KIT_DIR))

import retro_kit as rk
from PIL import Image, ImageDraw

GLB_DIR = HERE / "glb"
TEX_DIR = HERE / "textures"
RENDER_DIR = HERE / "renders"
MANIFEST_PATH = HERE / "manifest.json"
MAX_TRIS = 1500

BAYER4 = np.array([
    [0, 8, 2, 10],
    [12, 4, 14, 6],
    [3, 11, 1, 9],
    [15, 7, 13, 5],
], dtype=np.float32) / 16.0


# ===========================================================================
# 1. Crisp 64x64x6 Pixel-Art Flipbook Strip Generators (384x64 RGBA PNGs)
# ===========================================================================
def _save_flipbook(name: str, draw_frame_fn, frames: int = 6, cell: int = 64) -> Path:
    TEX_DIR.mkdir(parents=True, exist_ok=True)
    sheet = Image.new("RGBA", (cell * frames, cell), (0, 0, 0, 0))
    for f in range(frames):
        im = Image.new("RGBA", (cell, cell), (0, 0, 0, 0))
        draw_frame_fn(im, f, frames, cell)
        sheet.paste(im, (f * cell, 0))
    out = TEX_DIR / name
    sheet.save(out)
    return out


def _draw_hit_sparks(im: Image.Image, f: int, n: int, sz: int):
    d = ImageDraw.Draw(im)
    t = f / max(1, n - 1)
    cx = cy = sz // 2
    # Expanding jagged amber/white/ice starburst rays
    rays = 10
    for i in range(rays):
        ang = tau * i / rays + 0.18 * f
        r0 = int(4 + t * 14)
        r1 = int(12 + (1.0 - 0.35 * t) * 18 * (1.0 if i % 2 == 0 else 0.68))
        x0, y0 = cx + int(cos(ang) * r0), cy + int(sin(ang) * r0)
        x1, y1 = cx + int(cos(ang) * r1), cy + int(sin(ang) * r1)
        col = (255, 240, 195, 255) if i % 2 == 0 else (210, 152, 74, 255)
        if f >= n - 2:
            col = (col[0], col[1], col[2], 180)
        d.line([(x0, y0), (x1, y1)], fill=col, width=2 if t < 0.5 else 1)
    # Central crisp diamond flash in early frames
    if f < 4:
        r = max(2, int((1.0 - t) * 11))
        poly = [(cx, cy - r), (cx + r, cy), (cx, cy + r), (cx - r, cy)]
        d.polygon(poly, fill=(255, 248, 220, 255))


def _draw_ichor_splash(im: Image.Image, f: int, n: int, sz: int):
    d = ImageDraw.Draw(im)
    t = f / max(1, n - 1)
    cx = cy = sz // 2
    rng = np.random.default_rng(700 + f)
    # Jagged crimson droplets & pale bone splinters flying outward + downward
    for i in range(14):
        ang = tau * i / 14.0 + rng.uniform(-0.18, 0.18)
        dist = 5 + t * (18 + (i % 4) * 4)
        grav = int(t * t * 10)
        x = cx + int(cos(ang) * dist)
        y = cy + int(sin(ang) * dist) + grav
        rad = max(1, int((1.0 - 0.55 * t) * (4 if i % 3 != 0 else 3)))
        col = (158, 26, 32, 255) if i % 3 != 0 else (218, 206, 178, 255)
        d.polygon([(x, y - rad), (x + rad, y), (x, y + rad), (x - rad, y)], fill=col)
    if f < 3:
        r = int(9 - f * 2)
        d.polygon([(cx, cy - r), (cx + r, cy + 2), (cx - 2, cy + r), (cx - r, cy - 2)], fill=(120, 18, 24, 255))


def _draw_dither_smoke(im: Image.Image, f: int, n: int, sz: int):
    # Authentic Saturn/PSX Bayer-dithered pixel smoke/dust puffs (hard binary alpha!)
    arr = np.zeros((sz, sz, 4), dtype=np.uint8)
    t = f / max(1, n - 1)
    cx = cy = sz * 0.5
    yy, xx = np.mgrid[0:sz, 0:sz]
    # 5 angular overlapping puff centers expanding outward
    density = np.zeros((sz, sz), dtype=np.float32)
    for i in range(5):
        a = tau * i / 5.0 + 0.4
        px = cx + cos(a) * (4.0 + t * 13.0)
        py = cy + sin(a) * (4.0 + t * 10.0) - t * 5.0
        rad = 11.0 + t * 7.0
        # Octagonal / Chebyshev-blended distance for angular retro puff
        dx, dy = np.abs(xx - px), np.abs(yy - py)
        dist = np.maximum(dx, dy) * 0.72 + (dx + dy) * 0.28
        density = np.maximum(density, np.clip(1.0 - dist / rad, 0.0, 1.0))
    density *= (1.0 - 0.65 * t)
    bayer = np.tile(BAYER4, (sz // 4, sz // 4))
    mask = density > (bayer * 0.85 + 0.12)
    # 3-level quantized stone-dust grey/amber palette
    shade = np.clip((density * 1.4), 0.25, 1.0)
    arr[mask, 0] = (shade[mask] * 145).astype(np.uint8)
    arr[mask, 1] = (shade[mask] * 138).astype(np.uint8)
    arr[mask, 2] = (shade[mask] * 124).astype(np.uint8)
    arr[mask, 3] = 255
    im.paste(Image.fromarray(arr, "RGBA"))


def _draw_rune_sigil(im: Image.Image, f: int, n: int, sz: int):
    d = ImageDraw.Draw(im)
    t = f / max(1, n - 1)
    cx = cy = sz // 2
    pulse = 0.75 + 0.25 * sin(t * pi)
    r_out = int(24 * pulse)
    r_in = int(14 * pulse)
    col_ice = (196, 224, 214, 255)
    col_amb = (232, 178, 92, 255)
    # Outer hollow gothic diamond
    d.polygon([(cx, cy - r_out), (cx + r_out, cy), (cx, cy + r_out), (cx - r_out, cy)], outline=col_ice)
    d.polygon([(cx, cy - r_out + 2), (cx + r_out - 2, cy), (cx, cy + r_out - 2), (cx - r_out + 2, cy)], outline=col_ice)
    # Inner rotated square
    s = int(r_in * 0.72)
    d.rectangle([cx - s, cy - s, cx + s, cy + s], outline=col_amb, width=2)
    # Crosshair spokes
    d.line([(cx - r_out, cy), (cx + r_out, cy)], fill=col_amb, width=1)
    d.line([(cx, cy - r_out), (cx, cy + r_out)], fill=col_amb, width=1)
    # Corner dots
    for dx, dy in ((-r_in, -r_in), (r_in, -r_in), (r_in, r_in), (-r_in, r_in)):
        d.rectangle([cx + dx - 1, cy + dy - 1, cx + dx + 1, cy + dy + 1], fill=(255, 245, 210, 255))


def generate_flipbooks() -> dict[str, str]:
    files = {
        "hit_sparks":   _save_flipbook("flipbook_hit_sparks.png", _draw_hit_sparks),
        "ichor_splash": _save_flipbook("flipbook_ichor_splash.png", _draw_ichor_splash),
        "dither_smoke": _save_flipbook("flipbook_dither_smoke.png", _draw_dither_smoke),
        "rune_sigil":   _save_flipbook("flipbook_rune_sigil.png", _draw_rune_sigil),
    }
    return {k: f"textures/{v.name}" for k, v in files.items()}


# ===========================================================================
# 2. Retro FX Materials (64x64 / 128x128 NEAREST + COLOR_0 Gouraud AO)
# ===========================================================================
def fx_materials() -> dict[str, bpy.types.Material]:
    return {
        "amber":     rk.get_material("sickly_glow", tint=(0.98, 0.72, 0.30), seed=301, res=128, emissive_strength=1.55),
        "hot_white": rk.get_material("sickly_glow", tint=(1.00, 0.94, 0.80), seed=302, res=128, emissive_strength=1.95),
        "ice":       rk.get_material("sickly_glow", tint=(0.74, 0.92, 0.88), seed=303, res=128, emissive_strength=1.65),
        "rune_cyan": rk.get_material("sickly_glow", tint=(0.56, 0.88, 0.84), seed=304, res=128, emissive_strength=1.40),
        "crimson":   rk.get_material("wet_flesh",   tint=(0.82, 0.14, 0.16), seed=305, res=128),
        "ember_red": rk.get_material("sickly_glow", tint=(0.98, 0.28, 0.16), seed=306, res=128, emissive_strength=1.60),
        "bone":      rk.get_material("weathered_bone", tint=(0.92, 0.88, 0.76), seed=307, res=128),
        "stone":     rk.get_material("dark_stone",  tint=(0.56, 0.54, 0.50), seed=308, res=128),
        "dust":      rk.get_material("stitched_linen", tint=(0.62, 0.58, 0.50), seed=309, res=128),
        "obsidian":  rk.get_material("dark_stone",  tint=(0.14, 0.16, 0.22), seed=310, res=128),
        "mirror":    rk.get_material("tarnished_silver", tint=(0.82, 0.92, 0.96), seed=311, res=128),
        "brass":     rk.get_material("aged_brass", seed=312, res=128),
    }


def _shard(name, p0, p1, w, th, mat):
    v = Vector(p1) - Vector(p0)
    ln = v.length
    if ln < 1e-4:
        return None
    obj = rk.beveled_blade(name, length=ln, width=w, thickness=th, segments=3, tip_ratio=0.45, mat=mat)
    obj.location = Vector(p0)
    obj.rotation_euler = v.normalized().to_track_quat("Z", "Y").to_euler()
    return obj


# ===========================================================================
# 3. Eleven Angular Faceted FX Builders (<= 1,500 tris each, ZERO blobs)
# ===========================================================================

# 1. Accent::Edge — Twin staggered diagonal amber slash blades + flying embers
def build_impact_edge() -> bpy.types.Object:
    m = fx_materials()
    parts = []
    # Matches combat_fx.hpp Accent::Edge: twin staggered diagonal strokes
    s1 = _shard("edge_slash_1", (-0.28, -0.04, -0.22), (0.30, 0.04, 0.26), 0.078, 0.018, m["hot_white"])
    s2 = _shard("edge_slash_2", (-0.24,  0.03, -0.10), (0.34, -0.02, 0.34), 0.056, 0.014, m["amber"])
    parts.extend([s1, s2])
    # Radial angular spark needles bursting from the cut
    for i in range(8):
        a = tau * i / 8.0 + 0.35
        r0, r1 = 0.07, 0.22 + 0.08 * (i % 2)
        sp = _shard(f"edge_spark_{i}", (cos(a) * r0, 0.0, sin(a) * r0), (cos(a) * r1, 0.04 * (1 if i % 2 else -1), sin(a) * r1), 0.022, 0.010, m["amber"] if i % 2 else m["hot_white"])
        parts.append(sp)
    return rk.join_objects(parts, "impact_edge", ground_to_z0=False, apply_ao=True)


# 2. Accent::Point — Piercing forward weakpoint spear-flash & chevron barbs
def build_impact_point_weakpoint() -> bpy.types.Object:
    m = fx_materials()
    parts = []
    # Main piercing spear axis along -Y -> +Y (glTF +Z -> -Z)
    parts.append(_shard("point_spear", (0, -0.34, 0), (0, 0.36, 0), 0.072, 0.032, m["hot_white"]))
    # Swept barbed chevron wings (matching combat_fx.hpp Point)
    for sx in (-1, 1):
        parts.append(_shard(f"point_barb_h_{sx}", (0, 0.14, 0), (sx * 0.28, -0.14, 0), 0.054, 0.016, m["amber"]))
        parts.append(_shard(f"point_barb_v_{sx}", (0, 0.14, 0), (0, -0.12, sx * 0.26), 0.048, 0.016, m["amber"]))
    # Concentric octagonal shock ring around penetration point
    parts.append(rk.faceted_vessel("point_ring", profile=[(-0.015, 0.14), (0.015, 0.14)], sides=8, rot=(pi * 0.5, 0, 0), hollow_top=True, wall=0.024, mat=m["amber"]))
    return rk.join_objects(parts, "impact_point_weakpoint", ground_to_z0=False, apply_ao=True)


# 3. Accent::Blunt — Four-way orthogonal shock wedges + fractured stone chips
def build_impact_blunt_stagger() -> bpy.types.Object:
    m = fx_materials()
    parts = []
    # 4 orthogonal blunt impact wedges (matching combat_fx.hpp Blunt)
    for i in range(4):
        a = i * pi * 0.5
        dx, dz = cos(a), sin(a)
        parts.append(_shard(f"blunt_wedge_{i}", (dx * 0.08, 0, dz * 0.08), (dx * 0.34, -0.02, dz * 0.34), 0.095, 0.032, m["amber"]))
    # Fractured diagonal masonry chips flying outward
    for i in range(6):
        a = tau * i / 6.0 + pi / 6.0
        parts.append(rk.chiseled_prism(
            f"blunt_chip_{i}",
            size=(0.062, 0.044, 0.052),
            loc=(cos(a) * 0.24, -0.06 * (i % 2), sin(a) * 0.24),
            rot=(0.4 * i, 0.6 * i, a),
            sides=5, taper=0.65, chamfer=0.006, mat=m["stone"],
        ))
    parts.append(rk.chiseled_prism("blunt_core", size=(0.11, 0.06, 0.11), loc=(0, 0, 0), sides=4, chamfer=0.012, mat=m["hot_white"]))
    return rk.join_objects(parts, "impact_blunt_stagger", ground_to_z0=False, apply_ao=True)


# 4. Accent::Parry — Ice-white guard bar + twin vertical deflection brackets + spark needles
def build_impact_parry_catch() -> bpy.types.Object:
    m = fx_materials()
    parts = []
    # Crisp horizontal ice-white parry bar & twin vertical end brackets (combat_fx.hpp Parry!)
    parts.append(rk.chiseled_prism("parry_bar", size=(0.46, 0.026, 0.044), loc=(0, 0, 0), sides=4, chamfer=0.006, mat=m["ice"]))
    for sx in (-1, 1):
        parts.append(rk.chiseled_prism(f"parry_brack_{sx}", size=(0.042, 0.028, 0.28), loc=(sx * 0.24, 0, 0), sides=4, chamfer=0.006, mat=m["hot_white"]))
    # Radial ice spark needles deflecting off the bar
    for i in range(8):
        a = tau * i / 8.0 + pi / 8.0
        parts.append(_shard(f"parry_spark_{i}", (cos(a) * 0.06, 0, sin(a) * 0.06), (cos(a) * 0.28, -0.05, sin(a) * 0.28), 0.024, 0.010, m["ice"]))
    return rk.join_objects(parts, "impact_parry_catch", ground_to_z0=False, apply_ao=True)


# 5. Accent::Counter — Double forward chevron-fang counter-strike burst
def build_impact_counter() -> bpy.types.Object:
    m = fx_materials()
    parts = []
    # Twin sharp nested forward chevrons (matching combat_fx.hpp Counter)
    for dy, sc, mat in ((0.06, 1.0, m["hot_white"]), (-0.08, 0.82, m["amber"])):
        for sx in (-1, 1):
            parts.append(_shard(f"cnt_wing_{dy}_{sx}", (sx * 0.28 * sc, dy - 0.16 * sc, 0), (0, dy + 0.20 * sc, 0), 0.062 * sc, 0.020 * sc, mat))
            parts.append(_shard(f"cnt_fang_{dy}_{sx}", (0, dy + 0.18 * sc, 0), (sx * 0.16 * sc, dy + 0.02 * sc, 0.08 * sc), 0.036 * sc, 0.014 * sc, m["amber"]))
    return rk.join_objects(parts, "impact_counter", ground_to_z0=False, apply_ao=True)


# 6. Accent::Cast — Nested hollow faceted gothic diamond casting sigil + floating shards
def build_impact_cast_rune() -> bpy.types.Object:
    m = fx_materials()
    parts = []
    # Outer hollow 4-sided diamond sigil (matching combat_fx.hpp Cast)
    d_pts = [(0, 0, 0.34), (0.34, 0, 0), (0, 0, -0.34), (-0.34, 0, 0), (0, 0, 0.34)]
    for i in range(4):
        parts.append(rk.tapered_limb(f"rune_d_{i}", [d_pts[i], d_pts[i + 1]], [0.018, 0.018], sides=4, mat=m["rune_cyan"]))
    # Inner rotated octagonal seal
    parts.append(rk.faceted_vessel("rune_oct", profile=[(-0.014, 0.20), (0.014, 0.20)], sides=8, rot=(pi * 0.5, 0, 0), hollow_top=True, wall=0.022, mat=m["amber"]))
    # Crosshair needle axes & 4 floating corner shards
    parts.append(_shard("rune_ax_v", (0, 0, -0.32), (0, 0, 0.32), 0.024, 0.010, m["hot_white"]))
    parts.append(_shard("rune_ax_h", (-0.32, 0, 0), (0.32, 0, 0), 0.024, 0.010, m["hot_white"]))
    for sx in (-1, 1):
        for sz in (-1, 1):
            parts.append(rk.chiseled_prism(f"rune_dot_{sx}_{sz}", size=(0.048, 0.028, 0.048), loc=(sx * 0.24, -0.02, sz * 0.24), rot=(0, pi * 0.25, 0), sides=4, chamfer=0.005, mat=m["ice"]))
    return rk.join_objects(parts, "impact_cast_rune", ground_to_z0=False, apply_ao=True)


# 7. fx_tackle_shockwave — Ground-projected octagonal dust wedge ring + masonry shards
def build_fx_tackle_shockwave() -> bpy.types.Object:
    m = fx_materials()
    parts = []
    parts.append(rk.faceted_vessel("shock_ring", profile=[(0.0, 0.52), (0.14, 0.68), (0.20, 0.62)], sides=8, hollow_top=True, wall=0.09, jitter=0.02, seed=81, mat=m["dust"]))
    for i in range(8):
        a = tau * i / 8.0
        parts.append(_shard(f"shock_fin_{i}", (cos(a) * 0.42, sin(a) * 0.42, 0.02), (cos(a) * 0.78, sin(a) * 0.78, 0.24), 0.085, 0.026, m["stone"]))
        parts.append(rk.chiseled_prism(f"shock_chip_{i}", size=(0.075, 0.065, 0.055), loc=(cos(a + 0.35) * 0.56, sin(a + 0.35) * 0.56, 0.16 + 0.08 * (i % 2)), rot=(0.5 * i, 0.3 * i, a), sides=5, chamfer=0.006, mat=m["stone"]))
    return rk.join_objects(parts, "fx_tackle_shockwave", ground_to_z0=True, apply_ao=True)


# 8. fx_rupture_spray — Jagged arterial crimson ichor ribbons + flying bone splinters
def build_fx_rupture_spray() -> bpy.types.Object:
    m = fx_materials()
    parts = []
    for i in range(7):
        a = -pi * 0.45 + pi * 0.90 * (i / 6.0)
        z_arc = 0.06 + 0.18 * (i % 3)
        pts = [(0, 0, 0.05), (sin(a) * 0.22, -cos(a) * 0.24, 0.10 + z_arc), (sin(a) * 0.44, -cos(a) * 0.48, 0.02 + z_arc * 0.4)]
        parts.append(rk.tapered_limb(f"ichor_jet_{i}", pts, [0.026, 0.018, 0.006], sides=4, jitter=0.008, seed=i + 90, mat=m["crimson"]))
    for i in range(6):
        a = -pi * 0.38 + pi * 0.76 * (i / 5.0)
        parts.append(_shard(f"bone_splint_{i}", (sin(a) * 0.08, -cos(a) * 0.08, 0.08), (sin(a) * 0.36, -cos(a) * 0.38, 0.18 + 0.06 * (i % 2)), 0.028, 0.012, m["bone"]))
    return rk.join_objects(parts, "fx_rupture_spray", ground_to_z0=False, apply_ao=True)


# 9. fx_lantern_cone — Faceted volumetric-billboard lantern beam & diamond ember motes
def build_fx_lantern_cone() -> bpy.types.Object:
    m = fx_materials()
    parts = []
    # Open 8-sided tapered volumetric beam cone extending along +Y (glTF -Z)
    cone = rk.faceted_vessel("lantern_beam", profile=[(0.0, 0.075), (0.65, 0.28), (1.35, 0.52)], sides=8, rot=(-pi * 0.5, 0, 0), hollow_top=True, wall=0.012, mat=m["amber"])
    parts.append(cone)
    # Brass lantern emitter collar at origin
    parts.append(rk.faceted_vessel("lantern_hood", profile=[(-0.06, 0.09), (0.02, 0.095)], sides=8, rot=(-pi * 0.5, 0, 0), hollow_top=True, wall=0.018, mat=m["brass"]))
    # Floating diamond ember motes suspended along the beam
    for i in range(10):
        u = (i + 1) / 11.0
        a = i * 2.1
        r = (0.04 + 0.28 * u) * (0.4 + 0.6 * ((i * 3) % 5) / 4.0)
        parts.append(rk.chiseled_prism(f"ember_{i}", size=(0.028, 0.028, 0.028), loc=(cos(a) * r, 0.12 + 1.12 * u, sin(a) * r), rot=(0.5 * i, 0.4 * i, a), sides=4, chamfer=0.002, mat=m["hot_white"]))
    return rk.join_objects(parts, "fx_lantern_cone", ground_to_z0=False, apply_ao=True)


# 10. fx_mimic_snap — Jagged amber-red tooth-jaw reveal burst + splinters
def build_fx_mimic_snap() -> bpy.types.Object:
    m = fx_materials()
    parts = []
    # Upper and lower jagged snapping jaw arcs
    for sz in (-1, 1):
        arc = [(cos(-pi * 0.35 + pi * 0.70 * (k / 6.0)) * 0.34, -0.06, sz * (0.08 + sin(pi * (k / 6.0)) * 0.16)) for k in range(7)]
        parts.append(rk.tapered_limb(f"snap_jaw_{sz}", arc, [0.026] * 7, sides=4, mat=m["ember_red"]))
        for k in range(5):
            u = (k + 0.5) / 5.0
            a = -pi * 0.30 + pi * 0.60 * u
            bx, bz = cos(a) * 0.32, sz * (0.08 + sin(u * pi) * 0.14)
            parts.append(_shard(f"snap_tooth_{sz}_{k}", (bx, -0.06, bz), (bx * 0.85, -0.10, bz - sz * 0.14), 0.036, 0.016, m["bone"]))
    # Radial amber-red shock spikes
    for i in range(8):
        a = tau * i / 8.0
        parts.append(_shard(f"snap_ray_{i}", (cos(a) * 0.16, 0, sin(a) * 0.16), (cos(a) * 0.48, -0.08, sin(a) * 0.48), 0.034, 0.014, m["amber"] if i % 2 else m["ember_red"]))
    return rk.join_objects(parts, "fx_mimic_snap", ground_to_z0=False, apply_ao=True)


# 11. fx_doppelganger_shatter — Cracked obsidian & mirror shard explosion
def build_fx_doppelganger_shatter() -> bpy.types.Object:
    m = fx_materials()
    parts = []
    # Exploding radial cluster of sharp cracked obsidian & silver mirror shards
    for i in range(14):
        a = tau * i / 14.0
        elev = -0.55 + 1.10 * ((i * 5) % 7) / 6.0
        dist = 0.18 + 0.24 * ((i * 3) % 5) / 4.0
        px = cos(a) * dist
        py = sin(a) * dist * 0.65
        pz = elev * 0.36
        poly = [(-0.07, -0.09), (0.08, -0.04), (0.03, 0.11), (-0.05, 0.06)]
        mat = m["mirror"] if i % 2 == 0 else m["obsidian"]
        sh = rk.craggy_extrude(f"mirror_shard_{i}", poly, depth=0.014, loc=(px, py, pz), rot=(elev, a * 0.7, a), taper_front=0.72, jitter=0.008, seed=i + 120, mat=mat)
        parts.append(sh)
    # Central fracture flash core
    parts.append(rk.chiseled_prism("shatter_core", size=(0.12, 0.12, 0.16), loc=(0, 0, 0), sides=6, chamfer=0.014, mat=m["ice"]))
    return rk.join_objects(parts, "fx_doppelganger_shatter", ground_to_z0=False, apply_ao=True)


# ===========================================================================
# Registry & Main Runner
# ===========================================================================
SPECS = [
    ("impact_edge",            "Impact: Edge Slash",        "accent",  "Edge",         ["player_edge", "melee_arc"],                      24.0, 14.0, build_impact_edge),
    ("impact_point_weakpoint", "Impact: Point / Weakpoint", "accent",  "Point",        ["player_point", "player_shot", "weakpoint_hit"],  48.0, 16.0, build_impact_point_weakpoint),
    ("impact_blunt_stagger",   "Impact: Blunt / Stagger",   "accent",  "Blunt",        ["player_blunt", "stagger_break"],                 22.0, 14.0, build_impact_blunt_stagger),
    ("impact_parry_catch",     "Impact: Parry / Catch",     "accent",  "Parry",        ["player_parry", "intercept_spark", "player_catch"], 20.0, 12.0, build_impact_parry_catch),
    ("impact_counter",         "Impact: Counter Strike",    "accent",  "Counter",      ["player_counter", "counter_open"],                34.0, 18.0, build_impact_counter),
    ("impact_cast_rune",       "Impact: Cast Rune Sigil",   "accent",  "Cast",         ["player_cast", "player_loose", "player_focus"],   20.0, 12.0, build_impact_cast_rune),
    ("fx_tackle_shockwave",    "FX: Tackle Shockwave",      "special", "Tackle",       ["tackle_dust"],                                   26.0, 24.0, build_fx_tackle_shockwave),
    ("fx_rupture_spray",       "FX: Rupture Ichor Spray",   "special", "Rupture",      ["rupture_spray"],                                 38.0, 18.0, build_fx_rupture_spray),
    ("fx_lantern_cone",        "FX: Volumetric Lantern",    "special", "Lantern",      ["lantern_cone"],                                  58.0, 14.0, build_fx_lantern_cone),
    ("fx_mimic_snap",          "FX: Mimic Reveal Snap",     "special", "Mimic",        ["mimic_snap"],                                    22.0, 14.0, build_fx_mimic_snap),
    ("fx_doppelganger_shatter","FX: Doppelganger Shatter",  "special", "Doppelganger", ["doppelganger_shatter"],                          26.0, 16.0, build_fx_doppelganger_shatter),
]


def _make_flipbook_preview_tile(flipbooks: dict[str, str], res=(420, 420)) -> Image.Image:
    im = Image.new("RGB", res, (14, 18, 20))
    draw = ImageDraw.Draw(im)
    draw.text((14, 12), "64x64 NEAREST PIXEL-ART FLIPBOOKS (6 FRAMES)", fill=(214, 198, 168))
    y = 44
    for key, rel in flipbooks.items():
        strip = Image.open(HERE / rel).convert("RGBA")
        # Scale 1:1 horizontally to fit 384px inside 420px cleanly!
        draw.text((18, y), key.upper(), fill=(140, 170, 162))
        y += 14
        bg = Image.new("RGBA", strip.size, (8, 10, 12, 255))
        bg.alpha_composite(strip)
        im.paste(bg.convert("RGB"), (18, y))
        draw.rectangle([18, y, 18 + strip.width - 1, y + strip.height - 1], outline=(56, 68, 66))
        y += strip.height + 12
    return im


def main():
    GLB_DIR.mkdir(parents=True, exist_ok=True)
    RENDER_DIR.mkdir(parents=True, exist_ok=True)
    flipbooks = generate_flipbooks()
    print(f"[vfx-build] Generated {len(flipbooks)} 64x64x6 NEAREST pixel-art flipbooks in {TEX_DIR}")

    manifest_assets = []
    cells = []

    for slug, name, kind_group, accent, events, az, el, fn in SPECS:
        rk.reset_scene()
        obj = fn()
        # Strip any zero-area triangles cleanly while keeping flat shading + COLOR_0 + UVs
        bm = bmesh.new()
        bm.from_mesh(obj.data)
        bmesh.ops.triangulate(bm, faces=bm.faces)
        bad = [f for f in bm.faces if f.calc_area() < 1e-8]
        if bad:
            bmesh.ops.delete(bm, geom=bad, context="FACES")
            bm.to_mesh(obj.data)
            for p in obj.data.polygons:
                p.use_smooth = False
            obj.data.update()
        bm.free()

        glb_path = GLB_DIR / f"{slug}.glb"
        info = rk.export_glb(obj, glb_path)
        tris = info["tris"]
        assert 0 < tris <= MAX_TRIS, f"{slug} exceeded {MAX_TRIS} tris: {tris}"
        print(f"[vfx-build] {slug:26s} | {accent:12s} | {tris:4d} tris | {info['size_kb']:5.1f} KB | OK")

        img = rk.render_retro_single(obj, azimuth_deg=az, elev_deg=el, dist_mult=2.35, res=(420, 420), dither=True)
        cells.append((name.upper(), f"{accent.upper()} | {tris} TRIS", img))

        manifest_assets.append({
            "id": slug,
            "name": name,
            "group": kind_group,
            "accent": accent,
            "combat_events": events,
            "glb": f"glb/{slug}.glb",
            "triangles": tris,
            "max_triangles": MAX_TRIS,
        })

    # Add 12th tile showing all 4 pixel-art flipbook strips cleanly!
    cells.append(("PIXEL-ART FLIPBOOK STRIPS", "64x64 x 6 FRAMES | NEAREST", _make_flipbook_preview_tile(flipbooks)))

    sheet_path = rk.compose_retro_grid(
        cells,
        RENDER_DIR / "impacts_spells_sheet.png",
        title="SATURN / DREAMCAST / PSX IMPACTS, SPELL RUNES & HORROR SPECIAL FX (11 GLBs + 4 FLIPBOOKS)",
        cols=4,
    )
    brain_out = Path("/home/blux/.gemini/antigravity-cli/brain/3498f3f9-a569-45d9-8cfe-48b0faa94c4e/impacts_spells_sheet.png")
    brain_out.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(sheet_path, brain_out)
    print(f"[vfx-build] Copied preview sheet to {brain_out}")

    manifest = {
        "pack_id": "impacts_and_spells",
        "title": "Saturn / Dreamcast / PSX Combat Impacts, Spell Runes & Horror FX",
        "max_triangles": MAX_TRIS,
        "module": "impacts_spells.mjs",
        "exports": ["spawnImpact", "updateImpacts", "clearImpacts", "IMPACT_KINDS"],
        "render_sheet": "renders/impacts_spells_sheet.png",
        "flipbooks": {
            "hit_sparks":   {"path": flipbooks["hit_sparks"],   "cellPx": 64, "frames": 6, "fps": 18, "blend": "additive"},
            "ichor_splash": {"path": flipbooks["ichor_splash"], "cellPx": 64, "frames": 6, "fps": 16, "blend": "alpha"},
            "dither_smoke": {"path": flipbooks["dither_smoke"], "cellPx": 64, "frames": 6, "fps": 12, "blend": "alpha"},
            "rune_sigil":   {"path": flipbooks["rune_sigil"],   "cellPx": 64, "frames": 6, "fps": 12, "blend": "additive"},
        },
        "assets": manifest_assets,
    }
    MANIFEST_PATH.write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"[vfx-build] Wrote {MANIFEST_PATH} ({len(manifest_assets)} FX GLBs)")


if __name__ == "__main__":
    main()
