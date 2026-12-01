"""Bespoke Study 06 ("The Carbon Parish") usable revolver body for offset_palm (12 rounds).

Exports build_body(spec) -> list[bpy.types.Object] in Blender grip-space:
  +X right, +Y toward muzzle, +Z up, grip centered at (0, 0, 0).

Clearance & alignment contract:
  - Cylinder clearance envelope (100% empty):
      Y in [0.062, 0.114], X in [-0.039, +0.039], Z in [0.022, 0.094]
      (cylinder center (0, 0.088, 0.058), R_outer = 0.0320 m, r_chamber = 0.0225 m).
  - Barrel bore axis: Z = 0.0805 m, starting at Y = 0.116 m (L = 0.175 m -> muzzle Y = 0.291 m).
  - Sightline: flat machined top press rib (Z = 0.104 m) with open iron rear notch to front post;
    ZERO dorsal spikes or obstructions.
"""
from __future__ import annotations

import math
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Euler, Matrix, Vector

_HERE = Path(__file__).resolve().parent
_NIGHT_ROOT = _HERE.parents[1]
if str(_NIGHT_ROOT) not in sys.path:
    sys.path.insert(0, str(_NIGHT_ROOT))

import retro_kit as rk


def _slab(
    name: str,
    size: tuple[float, float, float],
    loc: tuple[float, float, float],
    rot: tuple[float, float, float] = (0.0, 0.0, 0.0),
    chamfer: float = 0.0025,
    mat: bpy.types.Material | None = None,
    uv_scale: float = 3.0,
) -> bpy.types.Object:
    """Axis-aligned chamfered rectangular slab (exact sx, sy, sz without 45-deg prism rotation)."""
    sx, sy, sz = size
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0, matrix=Matrix.Diagonal((sx, sy, sz, 1.0)))
    if chamfer > 0.0:
        bmesh.ops.bevel(
            bm,
            geom=list(bm.edges),
            offset=min(chamfer, min(sx, sy, sz) * 0.28),
            segments=1,
            affect="EDGES",
            clamp_overlap=True,
        )
    obj = rk._finalize_bmesh(bm, name, loc=loc, rot=rot, mat=mat, uv_scale=uv_scale)
    return obj


def _rivet_line(
    name: str,
    p0: tuple[float, float, float],
    p1: tuple[float, float, float],
    count: int,
    size: float,
    mat: bpy.types.Material,
) -> bpy.types.Object:
    v0, v1 = Vector(p0), Vector(p1)
    bm = bmesh.new()
    for i in range(count):
        t = (i + 0.5) / float(count)
        bmesh.ops.create_cube(bm, size=size * 2.0, matrix=Matrix.Translation(v0.lerp(v1, t)))
    return rk._finalize_bmesh(bm, name, mat=mat, uv_scale=5.0)


def build_body(spec: dict | None = None) -> list[bpy.types.Object]:
    """Build Study 06's heavy printing-press block revolver body for offset_palm (12 rounds)."""
    spec = spec or {}
    seed = int(spec.get("seed", 606))
    z_bore = 0.0805  # Exact top-chamber axis: 0.058 + 0.0225
    y_barrel_start = 0.116
    barrel_len = 0.175
    y_muzzle = y_barrel_start + barrel_len  # 0.291 m

    # Study 06 gritty Saturn/PSX/DC materials (NEAREST 256px + COLOR_0 AO)
    m_iron = rk.get_material("rusted_iron", tint=(0.20, 0.21, 0.23), seed=seed, name="op6_press_iron")
    m_slate = rk.get_material("dark_stone", tint=(0.16, 0.19, 0.23), seed=seed + 1, name="op6_dark_slate")
    m_brass = rk.get_material("aged_brass", tint=(0.64, 0.54, 0.34), seed=seed + 2, name="op6_reg_brass")
    m_wood = rk.get_material("charred_wood", tint=(0.22, 0.18, 0.15), seed=seed + 3, name="op6_charred_grip")
    m_ivory = rk.get_material("stitched_linen", tint=(0.76, 0.73, 0.65), seed=seed + 4, name="op6_newsprint_plate")
    m_blue = rk.get_material("rotten_velvet", tint=(0.18, 0.28, 0.40), seed=seed + 5, name="op6_prussian_inlay")
    m_vermilion = rk.get_material("cracked_porcelain", tint=(0.74, 0.24, 0.16), seed=seed + 6, name="op6_vermilion_mark")
    m_bore = rk.get_material("petrol_rubber", tint=(0.06, 0.07, 0.08), seed=seed + 7, name="op6_lampblack_bore")

    parts: list[bpy.types.Object] = []

    # -----------------------------------------------------------------------
    # 1. VERTICAL-CANT (~14 deg) CHARRED-WOOD & DARK-SLATE GRIP (origin 0,0,0)
    # -----------------------------------------------------------------------
    cant = math.radians(-14.0)  # Tilts grip bottom back toward -Y
    # Main chamfered grip core centered at (0, 0, 0)
    parts.append(_slab("op6_grip_core", (0.028, 0.044, 0.114), (0.0, -0.008, -0.030), rot=(cant, 0.0, 0.0), chamfer=0.0045, mat=m_wood))
    # Dark-slate frontstrap & backstrap spine plates
    parts.append(_slab("op6_backstrap", (0.018, 0.010, 0.116), (0.0, -0.028, -0.026), rot=(cant, 0.0, 0.0), chamfer=0.002, mat=m_slate))
    parts.append(_slab("op6_frontstrap", (0.018, 0.008, 0.094), (0.0, 0.013, -0.036), rot=(cant, 0.0, 0.0), chamfer=0.002, mat=m_iron))
    # Study 06 laminated newsprint-ivory side grip panels with recessed Prussian-blue registration bars
    for sx in (-1, 1):
        parts.append(_slab(f"op6_gpanel_{sx}", (0.005, 0.032, 0.088), (sx * 0.0155, -0.008, -0.032), rot=(cant, 0.0, 0.0), chamfer=0.0012, mat=m_ivory))
        parts.append(_slab(f"op6_ginlay_{sx}", (0.003, 0.014, 0.056), (sx * 0.0178, -0.008, -0.034), rot=(cant, 0.0, 0.0), chamfer=0.0006, mat=m_blue))
    # Heavy squared cast-iron pommel butt-cap & lanyard stud
    parts.append(_slab("op6_pommel", (0.034, 0.052, 0.014), (0.0, -0.022, -0.088), rot=(cant, 0.0, 0.0), chamfer=0.0025, mat=m_iron))
    parts.append(_slab("op6_pom_screw", (0.012, 0.012, 0.006), (0.0, -0.024, -0.096), rot=(cant, 0.0, 0.0), chamfer=0.001, mat=m_brass))

    # -----------------------------------------------------------------------
    # 2. RECEIVER FRAME (strictly outside Y in [0.062, 0.114], Z in [0.022, 0.094])
    # -----------------------------------------------------------------------
    # Rear standing breech / heavy recoil shield (Y in [0.010, 0.058] -> 4mm clear of Y=0.062!)
    parts.append(_slab("op6_breech", (0.036, 0.048, 0.082), (0.0, 0.034, 0.056), chamfer=0.004, mat=m_iron))
    # Stepped Prussian-blue offset cheek plates on rear breech flanks (Study 06 hallmark!)
    parts.append(_slab("op6_breech_l", (0.005, 0.036, 0.056), (-0.019, 0.034, 0.056), chamfer=0.0015, mat=m_blue))
    parts.append(_slab("op6_breech_r", (0.005, 0.036, 0.056), ( 0.019, 0.034, 0.056), chamfer=0.0015, mat=m_ivory))
    # Tang transition into grip top
    parts.append(_slab("op6_tang", (0.030, 0.034, 0.028), (0.0, 0.012, 0.028), rot=(0.25, 0.0, 0.0), chamfer=0.003, mat=m_iron))

    # Low-profile checkered spur hammer behind standing breech (strictly below sightline Z=0.104!)
    parts.append(rk.tapered_limb(
        "op6_hammer",
        [(0.0, 0.014, 0.074), (0.0, 0.002, 0.084), (0.0, -0.012, 0.089)],
        [(0.005, 0.007), (0.0045, 0.006), (0.004, 0.0045)],
        sides=4,
        mat=m_brass,
    ))

    # Bottom frame bar (Z in [0.006, 0.019] -> 3mm clear below Z=0.022!)
    parts.append(_slab("op6_bot_rail", (0.028, 0.126, 0.013), (0.0, 0.072, 0.0125), chamfer=0.002, mat=m_iron))
    # Front lower lug joining bottom rail to barrel block (Y >= 0.117 -> clear of Y=0.114!)
    parts.append(_slab("op6_front_pillar", (0.034, 0.022, 0.086), (0.0, 0.127, 0.056), chamfer=0.003, mat=m_iron))

    # Squared heavy industrial trigger guard & crisp angular trigger
    parts.append(rk.tapered_limb(
        "op6_tguard",
        [
            (0.0, 0.014, -0.006),
            (0.0, 0.024, -0.026),
            (0.0, 0.074, -0.026),
            (0.0, 0.084, -0.014),
            (0.0, 0.084,  0.008),
        ],
        [(0.0055, 0.0035)] * 5,
        sides=4,
        mat=m_iron,
    ))
    parts.append(rk.tapered_limb(
        "op6_trigger",
        [(0.0, 0.048, 0.008), (0.0, 0.042, -0.008), (0.0, 0.049, -0.018)],
        [(0.0032, 0.0042), (0.0030, 0.0038), (0.0026, 0.0032)],
        sides=4,
        mat=m_brass,
    ))

    # Top press-frame strap bridging breech to barrel (Z in [0.096, 0.105] -> 2mm clear above Z=0.094!)
    parts.append(_slab("op6_top_strap", (0.030, 0.118, 0.009), (0.0, 0.074, 0.1005), chamfer=0.0018, mat=m_iron))

    # -----------------------------------------------------------------------
    # 3. HEAVY SLAB-SIDED IRON PRINTING-PRESS BLOCK BARREL (L = 0.175 m, Z_bore = 0.0805 m)
    # -----------------------------------------------------------------------
    y_bmid = y_barrel_start + barrel_len * 0.5  # 0.2035 m
    # Main rectangular iron press-block barrel housing (Y = 0.116 .. 0.291, Z = 0.0625 .. 0.0985)
    parts.append(_slab("op6_barrel_block", (0.032, barrel_len, 0.036), (0.0, y_bmid, z_bore), chamfer=0.0032, mat=m_iron))
    # Stepped cold-newsprint-ivory laminated plate bolted to left side + Prussian-blue plate on right (Study 06 offset!)
    parts.append(_slab("op6_bplate_l", (0.004, 0.132, 0.024), (-0.0175, 0.198, z_bore + 0.001), chamfer=0.001, mat=m_ivory))
    parts.append(_slab("op6_bplate_r", (0.004, 0.132, 0.024), ( 0.0175, 0.204, z_bore - 0.001), chamfer=0.001, mat=m_slate))
    # Heavy machined muzzle collar & recessed dark lampblack bore aligned dead-on Z = 0.0805 m!
    parts.append(_slab("op6_muzzle_collar", (0.036, 0.016, 0.040), (0.0, y_muzzle - 0.008, z_bore), chamfer=0.0025, mat=m_slate))
    parts.append(rk.tapered_limb("op6_bore_mouth", [(0.0, y_muzzle - 0.003, z_bore), (0.0, y_muzzle + 0.002, z_bore)], [0.0072, 0.0072], sides=6, mat=m_bore))

    # Twin side-mounted tarnished-brass type-bar registration rails along BOTH barrel flanks!
    for sx in (-1, 1):
        parts.append(_slab(f"op6_reg_rail_{sx}", (0.006, 0.150, 0.008), (sx * 0.020, 0.204, z_bore - 0.009), chamfer=0.0012, mat=m_brass))
        parts.append(_rivet_line(f"op6_rail_riv_{sx}", (sx * 0.0235, 0.136, z_bore - 0.009), (sx * 0.0235, 0.270, z_bore - 0.009), 6, 0.0020, m_iron))
        # Upper registration index bar
        parts.append(_slab(f"op6_idx_bar_{sx}", (0.004, 0.120, 0.005), (sx * 0.0185, 0.198, z_bore + 0.012), chamfer=0.0008, mat=m_brass))

    # Compact under-barrel angular recoil weight / press-platen lug (Y = 0.126 .. 0.262, Z = 0.044 .. 0.062)
    # Tightly integrated below the slab barrel — NO dangling bulky tank!
    parts.append(_slab("op6_recoil_lug", (0.024, 0.134, 0.019), (0.0, 0.194, 0.0535), chamfer=0.0028, mat=m_slate))
    parts.append(_slab("op6_lug_bevel", (0.022, 0.022, 0.016), (0.0, 0.264, 0.0565), rot=(0.45, 0.0, 0.0), chamfer=0.002, mat=m_iron))
    for sx in (-1, 1):
        parts.append(_slab(f"op6_lug_inlay_{sx}", (0.003, 0.106, 0.010), (sx * 0.0125, 0.194, 0.0535), chamfer=0.0006, mat=m_blue))

    # -----------------------------------------------------------------------
    # 4. 100% UNOBSTRUCTED FLAT MACHINED TOP PRESS RIB & OPEN IRON SIGHTS
    # -----------------------------------------------------------------------
    # Continuous low flat machined top press rib (Y = 0.018 .. 0.288, Z = 0.098 .. 0.105)
    parts.append(_slab("op6_top_rib", (0.020, 0.268, 0.006), (0.0, 0.153, 0.102), chamfer=0.0012, mat=m_slate))
    # Flush vermilion registration hairline inlaid along top rib (zero obstruction!)
    parts.append(_slab("op6_reg_line", (0.004, 0.220, 0.002), (0.0, 0.154, 0.1052), chamfer=0.0004, mat=m_vermilion))

    # Rear open-notch iron sight (Y = 0.024, twin square ears at X = +-0.0075 leaving wide open center channel!)
    for sx in (-1, 1):
        parts.append(_slab(f"op6_rsight_{sx}", (0.0055, 0.010, 0.0075), (sx * 0.0075, 0.024, 0.1085), chamfer=0.0008, mat=m_iron))
    # Front iron post sight with vermilion registration bead (Y = 0.281, centered X = 0.0)
    parts.append(_slab("op6_fsight_base", (0.006, 0.014, 0.005), (0.0, 0.281, 0.107), chamfer=0.0008, mat=m_iron))
    parts.append(_slab("op6_fsight_post", (0.0036, 0.007, 0.0065), (0.0, 0.282, 0.1105), chamfer=0.0006, mat=m_vermilion))

    return parts
