"""Study 01 — The Ninth Caisson: Breathmark Pistol (4-round heavy caisson revolver body).

Exports `build_body(spec)` returning a list of angular 4-8 sided Saturn/PSX/Dreamcast
Blender mesh objects (built with retro_kit.py, 256px NEAREST textures + COLOR_0 AO)
in Blender grip-space (+Y muzzle, +Z up, +X right, grip center at (0, 0, 0)).

Hard geometric contracts:
  - Cylinder clearance envelope 100% EMPTY:
      Y in [0.062, 0.114], X in [-0.032, +0.032], Z in [0.029, 0.087]
  - Barrel bore strictly aligned to Z = 0.0725 m, starting at Y = 0.116 m.
  - Unobstructed sightline along Z = 0.092..0.100 m from rear notch (Y = 0.048 m)
    to front blade (Y = 0.250 m); nothing taller than Z = 0.095 m between them.
"""
from __future__ import annotations

import math
import sys
from math import cos, pi, sin
from pathlib import Path

import bpy

HERE = Path(__file__).resolve().parent
NIGHT_ROOT = HERE.parents[1]
if str(NIGHT_ROOT) not in sys.path:
    sys.path.insert(0, str(NIGHT_ROOT))

import retro_kit as rk


def _materials() -> dict[str, bpy.types.Material]:
    return {
        "brass":  rk.get_material("aged_brass", seed=101, res=256),
        "iron":   rk.get_material("rusted_iron", seed=102, res=256),
        "copper": rk.get_material("oxidized_copper", seed=103, res=256),
        "rubber": rk.get_material("petrol_rubber", seed=104, res=256),
        "linen":  rk.get_material("stitched_linen", tint=(0.76, 0.72, 0.62), seed=105, res=256),
        "flesh":  rk.get_material("wet_flesh", tint=(0.82, 0.56, 0.52), seed=106, res=256),
        "glow":   rk.get_material("sickly_glow", tint=(0.36, 0.88, 0.80), seed=107, res=128, emissive_strength=1.15),
    }


def build_body(spec: dict | None = None) -> list[bpy.types.Object]:
    """Build the Study 01 Breathmark Pistol frame, grip, pressure barrel, gauge & sights."""
    m = _materials()
    parts: list[bpy.types.Object] = []

    z_bore = float((spec or {}).get("barrel_z", 0.0725))

    # ------------------------------------------------------------------
    # 1. Ergonomic 16-deg Petrol-Rubber & Dry-Linen Wrapped Grip + Brass Pommel Ring
    #    Centered around (0, 0, 0) so the hand wraps cleanly around origin.
    # ------------------------------------------------------------------
    tilt = math.radians(16.0)
    dy_g = -math.sin(tilt)
    dz_g = math.cos(tilt)
    grip_pts = [
        (0.0,  0.000 + dy_g * (-0.092), 0.000 + dz_g * (-0.092)),
        (0.0,  0.000 + dy_g * (-0.045), 0.000 + dz_g * (-0.045)),
        (0.0,  0.000,                   0.000),
        (0.0,  0.000 + dy_g * ( 0.036), 0.000 + dz_g * ( 0.036)),
        (0.0,  0.022,                   0.046),
    ]
    grip_rads = [(0.017, 0.024), (0.016, 0.022), (0.0155, 0.0215), (0.016, 0.022), (0.018, 0.024)]
    parts.append(rk.tapered_limb("bm_grip_core", grip_pts, grip_rads, sides=6, mat=m["rubber"], uv_scale=3.5))

    # Angular dry-linen bandage wraps around the middle of the grip
    for idx, t_h in enumerate((-0.068, -0.044, -0.020, 0.004, 0.024)):
        gy = dy_g * t_h
        gz = dz_g * t_h
        parts.append(rk.chiseled_prism(
            f"bm_wrap_{idx}",
            size=(0.034, 0.046, 0.016),
            loc=(0.0, gy, gz),
            rot=(-tilt + (0.08 if idx % 2 else -0.08), 0.0, 0.0),
            sides=6, chamfer=0.003, mat=m["linen"], uv_scale=4.5,
        ))

    # Heavy brass butt cap & lanyard pommel ring at grip base
    butt_y = dy_g * (-0.098)
    butt_z = dz_g * (-0.098)
    parts.append(rk.chiseled_prism(
        "bm_pommel_cap",
        size=(0.038, 0.052, 0.018),
        loc=(0.0, butt_y, butt_z),
        rot=(-tilt, 0.0, 0.0),
        sides=6, chamfer=0.004, mat=m["brass"], uv_scale=4.0,
    ))
    parts.append(rk.faceted_vessel(
        "bm_pommel_ring",
        profile=[(-0.005, 0.014), (0.005, 0.014)],
        sides=6,
        loc=(0.0, butt_y - 0.006, butt_z - 0.018),
        rot=(0.0, pi * 0.5, 0.0),
        hollow_top=True, wall=0.0045, mat=m["brass"], uv_scale=5.0,
    ))

    # ------------------------------------------------------------------
    # 2. Heavy Bolted Caisson Diving-Frame (100% clear of cylinder envelope!)
    #    Clearance envelope: Y in [0.062, 0.114], X in [-0.032, +0.032], Z in [0.029, 0.087]
    # ------------------------------------------------------------------
    # Rear standing breech block: Y in [0.020, 0.058] (4mm behind 0.062), Z in [0.024, 0.092]
    parts.append(rk.chiseled_prism(
        "bm_breech",
        size=(0.036, 0.038, 0.068),
        loc=(0.0, 0.039, 0.058),
        sides=4, chamfer=0.005, mat=m["brass"], uv_scale=3.2,
    ))
    # Rear recoil tang / beaver-tail over web of hand (Y in [0.002, 0.024], Z in [0.044, 0.066])
    parts.append(rk.chiseled_prism(
        "bm_tang",
        size=(0.026, 0.024, 0.020),
        loc=(0.0, 0.012, 0.055),
        rot=(0.22, 0.0, 0.0),
        sides=4, chamfer=0.003, mat=m["iron"], uv_scale=4.0,
    ))
    # Low iron hammer spur behind standing breech (stays <= Z=0.090 so rear notch sight is clear!)
    parts.append(rk.chiseled_prism(
        "bm_hammer",
        size=(0.010, 0.022, 0.022),
        loc=(0.0, 0.015, 0.078),
        rot=(-0.55, 0.0, 0.0),
        sides=4, chamfer=0.002, mat=m["iron"], uv_scale=5.0,
    ))

    # Top strap bridging cleanly ABOVE cylinder (Z in [0.089, 0.095], Y in [0.044, 0.132])
    parts.append(rk.chiseled_prism(
        "bm_topstrap",
        size=(0.018, 0.088, 0.006),
        loc=(0.0, 0.088, 0.092),
        sides=4, chamfer=0.001, mat=m["brass"], uv_scale=4.0,
    ))

    # Lower frame bridge cleanly BELOW cylinder (Z in [0.015, 0.026], Y in [0.040, 0.134])
    parts.append(rk.chiseled_prism(
        "bm_lowframe",
        size=(0.024, 0.094, 0.011),
        loc=(0.0, 0.087, 0.0205),
        sides=4, chamfer=0.002, mat=m["iron"], uv_scale=4.0,
    ))

    # Front bolted barrel lug starting at Y = 0.116 (2mm clear ahead of 0.114!), Z in [0.022, 0.094]
    parts.append(rk.chiseled_prism(
        "bm_frontlug",
        size=(0.036, 0.024, 0.072),
        loc=(0.0, 0.128, 0.058),
        sides=4, chamfer=0.004, mat=m["brass"], uv_scale=3.5,
    ))

    # Enclosed brass trigger guard & reachable curved iron trigger
    parts.append(rk.tapered_limb(
        "bm_tguard",
        [(0.0, 0.018, 0.020), (0.0, 0.026, -0.020), (0.0, 0.074, -0.020), (0.0, 0.082, 0.016)],
        [0.0052, 0.0052, 0.0052, 0.0052], sides=4, mat=m["brass"], uv_scale=5.0,
    ))
    parts.append(rk.tapered_limb(
        "bm_trigger",
        [(0.0, 0.052, 0.018), (0.0, 0.048, 0.002), (0.0, 0.042, -0.010)],
        [0.0045, 0.0040, 0.0032], sides=4, mat=m["iron"], uv_scale=5.0,
    ))

    # ------------------------------------------------------------------
    # 3. Compact Side-Mounted Brass Pressure Gauge on Right Cheek (Z <= 0.065 m)
    #    Mounted cleanly on rear standing breech (+X cheek at Y=0.039, Z=0.052)
    # ------------------------------------------------------------------
    gx, gy, gz = 0.021, 0.039, 0.050
    parts.append(rk.faceted_vessel(
        "bm_gauge_bezel",
        profile=[(0.0, 0.0145), (0.008, 0.0155), (0.012, 0.0135)],
        sides=7, loc=(gx, gy, gz), rot=(0.0, pi * 0.5, 0.0),
        hollow_top=True, wall=0.003, mat=m["brass"], uv_scale=5.0,
    ))
    parts.append(rk.chiseled_prism(
        "bm_gauge_face",
        size=(0.003, 0.020, 0.020),
        loc=(gx + 0.009, gy, gz),
        sides=7, chamfer=0.0, mat=m["glow"], uv_scale=6.0,
    ))
    parts.append(rk.bolt_ring(
        "bm_gauge_bolts",
        center=(gx + 0.011, gy, gz),
        radius=0.0135, count=6, normal_axis="X", size=0.0024, mat=m["iron"],
    ))

    # ------------------------------------------------------------------
    # 4. Heavy Stubby Riveted Caisson Pressure Barrel (L ~ 0.14 m, Y = 0.116..0.256)
    #    Bore axis strictly aligned to Z = 0.0725 m!
    # ------------------------------------------------------------------
    # Inner heavy iron barrel tube (Y = 0.116 .. 0.256)
    parts.append(rk.faceted_vessel(
        "bm_barrel_tube",
        profile=[(0.0, 0.0135), (0.140, 0.0135)],
        sides=8, loc=(0.0, 0.116, z_bore), rot=(-pi * 0.5, 0.0, 0.0),
        hollow_top=True, wall=0.0042, mat=m["iron"], uv_scale=4.0,
    ))

    # Vented oxidized-copper cooling shroud around mid-barrel (Y = 0.140 .. 0.224, top Z <= 0.093)
    parts.append(rk.faceted_vessel(
        "bm_copper_shroud",
        profile=[(0.0, 0.0195), (0.012, 0.0205), (0.072, 0.0205), (0.084, 0.0190)],
        sides=7, loc=(0.0, 0.140, z_bore), rot=(-pi * 0.5, 0.0, 0.0),
        hollow_top=True, wall=0.004, mat=m["copper"], uv_scale=3.8,
    ))
    # 4 riveted brass barrel cooling rings along the shroud
    for ry in (0.148, 0.172, 0.196, 0.220):
        parts.append(rk.faceted_vessel(
            f"bm_shroud_ring_{ry:.3f}",
            profile=[(-0.004, 0.0218), (0.004, 0.0218)],
            sides=7, loc=(0.0, ry, z_bore), rot=(-pi * 0.5, 0.0, 0.0),
            hollow_top=True, wall=0.003, mat=m["brass"], uv_scale=5.0,
        ))

    # Heavy flanged caisson brass muzzle collar (Y = 0.226 .. 0.256, max Z = 0.0725 + 0.022 = 0.0945 <= 0.095)
    parts.append(rk.faceted_vessel(
        "bm_muzzle_flange",
        profile=[(0.0, 0.018), (0.016, 0.021), (0.024, 0.0225), (0.030, 0.0225)],
        sides=7, loc=(0.0, 0.226, z_bore), rot=(-pi * 0.5, 0.0, 0.0),
        hollow_top=True, wall=0.0055, mat=m["brass"], uv_scale=4.5,
    ))
    parts.append(rk.bolt_ring(
        "bm_muzzle_bolts",
        center=(0.0, 0.253, z_bore),
        radius=0.0205, count=7, normal_axis="Y", size=0.0028, mat=m["iron"],
    ))

    # Study 01 signature under-barrel looped petrol-rubber equalizer hose + cheek flesh weld (strictly Y >= 0.130!)
    parts.append(rk.tapered_limb(
        "bm_under_hose",
        [(0.0, 0.132, 0.028), (0.0, 0.156, 0.014), (0.0, 0.196, 0.018), (0.0, 0.224, 0.048)],
        [0.0085, 0.0095, 0.0090, 0.0080], sides=6, mat=m["rubber"], uv_scale=4.5,
    ))
    # Subtle side-cheek translucent prawn-pink organic caisson seal on left barrel lug (Z <= 0.088)
    parts.append(rk.chiseled_prism(
        "bm_flesh_seal",
        size=(0.010, 0.046, 0.026),
        loc=(-0.021, 0.168, 0.068),
        rot=(0.0, 0.15, 0.0),
        sides=6, taper=0.78, chamfer=0.003, jitter=0.002, seed=109, mat=m["flesh"], uv_scale=4.0,
    ))

    # ------------------------------------------------------------------
    # 5. 100% Unobstructed Open Iron Sights (Z = 0.092..0.100 m)
    #    Rear notch at Y = 0.048 m, front blade at Y = 0.250 m.
    # ------------------------------------------------------------------
    # Twin rear notch ears leaving a crisp open central aiming channel (X in [-0.003, +0.003])
    for sx in (-1, 1):
        parts.append(rk.chiseled_prism(
            f"bm_rear_sight_{sx}",
            size=(0.0045, 0.008, 0.008),
            loc=(sx * 0.0055, 0.048, 0.096),
            sides=4, chamfer=0.0008, mat=m["iron"], uv_scale=6.0,
        ))
    # Front iron blade sight at Y = 0.250 m (Z = 0.093 .. 0.100 m)
    parts.append(rk.chiseled_prism(
        "bm_front_sight",
        size=(0.0032, 0.010, 0.008),
        loc=(0.0, 0.250, 0.0965),
        sides=4, taper=0.65, chamfer=0.0006, mat=m["iron"], uv_scale=6.0,
    ))

    return parts
