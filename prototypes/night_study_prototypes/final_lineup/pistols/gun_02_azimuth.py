"""Study 02 — Meridian of Needles: Azimuth Palm (5-round polar compass revolver).

Exports `build_body(spec)` returning a list of Blender mesh objects in Blender
grip-space (+Y muzzle, +Z up, +X right, grip top near (0, 0, 0)).

Strict contracts:
- Shared cylinder clearance envelope stays 100% empty:
    Y in [0.062, 0.114], X in [-0.030, +0.030], Z in [0.030, 0.086]
    (cylinder center (0, 0.088, 0.058), R_outer=0.0235 m, r_chamber=0.0140 m)
- Barrel bore axis strictly aligned to Z = 0.0720 m, starting at Y = 0.116 m.
- 100% unobstructed sightline along Z = 0.090..0.098 m from rear notch to front
  needle blade — zero protrusions above Z = 0.094 m between sights.
- Study 02 palette: ink-blue felt (#202B48), glacial ivory (#D8DDD1),
  matte magnetite (#403F43), cold tarnished silver (#687785), needle-red enamel (#AA363D).
"""

from __future__ import annotations

import math
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Vector

HERE = Path(__file__).resolve().parent
NIGHT_ROOT = HERE.parents[1]
if str(NIGHT_ROOT) not in sys.path:
    sys.path.insert(0, str(NIGHT_ROOT))

import retro_kit as rk


def _get_mat(preset: str, tint: tuple[float, float, float] | None, seed: int, name: str, res: int = 256):
    return rk.get_material(preset, tint=tint, seed=seed, res=res, name=name)


def _faceted_ring(
    name: str,
    center: tuple[float, float, float] | Vector,
    radius: float,
    tube_r: float,
    normal_axis: str = "X",
    major_seg: int = 8,
    minor_seg: int = 4,
    mat: bpy.types.Material | None = None,
) -> bpy.types.Object:
    """Create a crisp flat-faceted Saturn/PSX polygonal ring."""
    bm = bmesh.new()
    c = Vector(center)
    ax = normal_axis.upper()
    if ax == "X":
        u_vec, v_vec, n_vec = Vector((0, 1, 0)), Vector((0, 0, 1)), Vector((1, 0, 0))
    elif ax == "Y":
        u_vec, v_vec, n_vec = Vector((1, 0, 0)), Vector((0, 0, 1)), Vector((0, 1, 0))
    else:
        u_vec, v_vec, n_vec = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))

    rings = []
    for i in range(major_seg):
        a = math.tau * i / major_seg
        rad_dir = u_vec * math.cos(a) + v_vec * math.sin(a)
        rc = c + rad_dir * radius
        ring = []
        for j in range(minor_seg):
            b = math.tau * j / minor_seg + math.pi * 0.25
            pt = rc + rad_dir * (tube_r * math.cos(b)) + n_vec * (tube_r * math.sin(b))
            ring.append(bm.verts.new(pt))
        rings.append(ring)

    for i in range(major_seg):
        r0 = rings[i]
        r1 = rings[(i + 1) % major_seg]
        for j in range(minor_seg):
            jn = (j + 1) % minor_seg
            bm.faces.new((r0[j], r1[j], r1[jn], r0[jn]))

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return rk._finalize_bmesh(bm, name, mat=mat, uv_scale=6.0)


def build_body(spec: dict | None = None) -> list[bpy.types.Object]:
    """Build the Azimuth Palm (Study 02, 5-round) revolver body as Blender mesh objects."""
    spec = spec or {}
    seed = int(spec.get("seed", 202))
    slug = str(spec.get("slug", "azimuth_palm"))

    # Study 02: Meridian of Needles palette (#202B48, #D8DDD1, #403F43, #AA363D, #687785)
    m_silver = _get_mat("tarnished_silver", (0.46, 0.52, 0.58), seed + 1, f"{slug}_cold_silver")
    m_bone = _get_mat("weathered_bone", (0.82, 0.85, 0.80), seed + 2, f"{slug}_glacial_ivory")
    m_magnetite = _get_mat("rusted_iron", (0.23, 0.24, 0.27), seed + 3, f"{slug}_magnetite")
    m_felt = _get_mat("rotten_velvet", (0.14, 0.19, 0.33), seed + 4, f"{slug}_ink_felt")
    m_red = _get_mat("aged_brass", (0.68, 0.19, 0.22), seed + 5, f"{slug}_needle_red")
    m_brass = _get_mat("aged_brass", (0.64, 0.56, 0.36), seed + 6, f"{slug}_compass_brass")
    m_bore = _get_mat("petrol_rubber", (0.05, 0.05, 0.06), seed + 7, f"{slug}_bore_dark", res=128)

    # Strict geometry coordinates
    bore_z = 0.0720           # 12 o'clock top chamber (0.058 + 0.0140)
    win_y0 = 0.0600           # rear recoil shield front face (2 mm behind 0.062)
    win_y1 = 0.1160           # front receiver bridge rear face (2 mm ahead of 0.114)
    bot_rail_top = 0.0280     # 2 mm below 0.030 clearance envelope
    bot_rail_bot = 0.0170
    top_strap_bot = 0.0875    # 1.5 mm above 0.086 clearance envelope
    top_strap_top = 0.0935    # stays strictly <= 0.094 sight floor
    barrel_len = 0.210        # long needle-slender skeletonized barrel (Y=0.116..0.326)
    muzzle_y = win_y1 + barrel_len

    parts: list[bpy.types.Object] = []

    # ------------------------------------------------------------------
    # 1. Slim Tapered 17-Degree Grip (Ink-Blue Felt + Glacial Ivory Spine + Lanyard Loop Pommel)
    # ------------------------------------------------------------------
    # 17 deg rake: tan(17 deg) ~= 0.3057
    grip_top = Vector((0.0, 0.014, 0.024))
    grip_mid = Vector((0.0, -0.005, -0.038))
    grip_bot = Vector((0.0, -0.025, -0.102))

    parts.append(
        rk.tapered_limb(
            "azimuth_grip_felt",
            points=[grip_bot, grip_mid, grip_top],
            radii=[(0.0135, 0.0185), (0.0130, 0.0175), (0.0130, 0.0180)],
            sides=6,
            mat=m_felt,
            uv_scale=4.5,
        )
    )
    # Glacial ivory skeletal backstrap & frontstrap ribs
    parts.append(
        rk.tapered_limb(
            "azimuth_grip_backstrap",
            points=[
                grip_bot + Vector((0.0, -0.016, 0.002)),
                grip_mid + Vector((0.0, -0.015, 0.0)),
                Vector((0.0, 0.002, 0.044)),
            ],
            radii=[(0.0070, 0.0050), (0.0075, 0.0050), (0.0105, 0.0070)],
            sides=4,
            mat=m_bone,
            uv_scale=5.0,
        )
    )
    parts.append(
        rk.tapered_limb(
            "azimuth_grip_frontstrap",
            points=[
                grip_bot + Vector((0.0, 0.015, 0.004)),
                grip_mid + Vector((0.0, 0.014, 0.0)),
                Vector((0.0, 0.026, 0.018)),
            ],
            radii=[(0.0065, 0.0045), (0.0068, 0.0045), (0.0080, 0.0055)],
            sides=4,
            mat=m_silver,
            uv_scale=5.0,
        )
    )
    # Crossed needle-red enamel stitch accents on both grip cheeks
    for sx in (-1.0, 1.0):
        for i in range(3):
            t = 0.22 + i * 0.26
            p_c = grip_bot.lerp(grip_top, t)
            parts.append(
                rk.chiseled_prism(
                    f"azimuth_grip_stitch_{int(sx)}_{i}",
                    size=(0.0022, 0.0095, 0.0024),
                    loc=p_c + Vector((sx * 0.0132, 0.0, 0.0)),
                    rot=(math.radians(32.0 if i % 2 == 0 else -32.0), 0.0, 0.0),
                    sides=4,
                    chamfer=0.0004,
                    mat=m_red,
                    uv_scale=6.0,
                )
            )

    # Tapered tarnished-silver pommel cap + bone/brass lanyard loop
    parts.append(
        rk.chiseled_prism(
            "azimuth_pommel_cap",
            size=(0.027, 0.039, 0.011),
            loc=grip_bot + Vector((0.0, -0.001, -0.005)),
            rot=(math.radians(-17.0), 0.0, 0.0),
            sides=6,
            chamfer=0.0025,
            mat=m_silver,
            uv_scale=5.0,
        )
    )
    lanyard_center = grip_bot + Vector((0.0, -0.014, -0.017))
    parts.append(
        _faceted_ring(
            "azimuth_lanyard_loop",
            center=lanyard_center,
            radius=0.0095,
            tube_r=0.0024,
            normal_axis="X",
            major_seg=6,
            minor_seg=4,
            mat=m_brass,
        )
    )

    # ------------------------------------------------------------------
    # 2. Sleek Angular Trigger Guard & Curved Reachable Trigger
    # ------------------------------------------------------------------
    tg_pts = [
        Vector((0.0, 0.021, -0.026)),
        Vector((0.0, 0.045, -0.028)),
        Vector((0.0, 0.072, -0.022)),
        Vector((0.0, 0.084, bot_rail_bot + 0.003)),
    ]
    parts.append(
        rk.tapered_limb(
            "azimuth_trigger_guard",
            points=tg_pts,
            radii=[(0.0055, 0.0038)] * len(tg_pts),
            sides=4,
            mat=m_bone,
            uv_scale=5.0,
        )
    )
    trig_pts = [
        Vector((0.0, 0.052, bot_rail_bot + 0.003)),
        Vector((0.0, 0.049, -0.004)),
        Vector((0.0, 0.043, -0.016)),
        Vector((0.0, 0.047, -0.021)),
    ]
    parts.append(
        rk.tapered_limb(
            "azimuth_trigger",
            points=trig_pts,
            radii=[(0.0035, 0.0040), (0.0033, 0.0038), (0.0030, 0.0034), (0.0022, 0.0022)],
            sides=4,
            mat=m_red,
            uv_scale=6.0,
        )
    )

    # ------------------------------------------------------------------
    # 3. Clean Open Receiver Window (ZERO cylinder envelope overlap!)
    # ------------------------------------------------------------------
    # Rear recoil shield block (Y = 0.008..0.060, safely behind Y=0.062)
    rear_y0 = 0.008
    rear_len = win_y0 - rear_y0
    rear_h = top_strap_top - bot_rail_bot
    parts.append(
        rk.chiseled_prism(
            "azimuth_recoil_shield",
            size=(0.028, rear_len, rear_h),
            loc=(0.0, rear_y0 + rear_len * 0.5, bot_rail_bot + rear_h * 0.5),
            sides=4,
            chamfer=0.0030,
            mat=m_silver,
            uv_scale=4.5,
        )
    )
    # Glacial ivory side cheek-plates on rear frame (behind Y=0.059)
    for sx in (-1.0, 1.0):
        parts.append(
            rk.chiseled_prism(
                f"azimuth_cheek_plate_{int(sx)}",
                size=(0.0040, 0.036, 0.048),
                loc=(sx * 0.0142, 0.036, 0.054),
                sides=4,
                chamfer=0.0012,
                mat=m_bone,
                uv_scale=5.0,
            )
        )

    # Compact low-profile hammer behind recoil shield (strictly Z <= 0.086 so sightline is 100% clear)
    parts.append(
        rk.tapered_limb(
            "azimuth_hammer",
            points=[
                Vector((0.0, 0.016, 0.066)),
                Vector((0.0, 0.002, 0.078)),
                Vector((0.0, -0.008, 0.083)),
            ],
            radii=[(0.0055, 0.0065), (0.0045, 0.0052), (0.0040, 0.0035)],
            sides=4,
            mat=m_magnetite,
            uv_scale=6.0,
        )
    )

    # Front receiver bridge (Y = 0.116..0.136, safely ahead of Y=0.114)
    front_len = 0.020
    parts.append(
        rk.chiseled_prism(
            "azimuth_front_bridge",
            size=(0.028, front_len, rear_h),
            loc=(0.0, win_y1 + front_len * 0.5, bot_rail_bot + rear_h * 0.5),
            sides=4,
            chamfer=0.0030,
            mat=m_silver,
            uv_scale=4.5,
        )
    )

    # Lower receiver rail (Z = 0.017..0.028, strictly below Z=0.030)
    span_y0 = rear_y0 + 0.004
    span_y1 = win_y1 + front_len - 0.002
    span_len = span_y1 - span_y0
    parts.append(
        rk.chiseled_prism(
            "azimuth_bottom_rail",
            size=(0.024, span_len, bot_rail_top - bot_rail_bot),
            loc=(0.0, span_y0 + span_len * 0.5, 0.5 * (bot_rail_bot + bot_rail_top)),
            sides=4,
            chamfer=0.0020,
            mat=m_magnetite,
            uv_scale=5.0,
        )
    )

    # Slim top sight strap (Z = 0.0875..0.0935, strictly above Z=0.086 and <= 0.094)
    parts.append(
        rk.chiseled_prism(
            "azimuth_top_strap",
            size=(0.017, span_len, top_strap_top - top_strap_bot),
            loc=(0.0, span_y0 + span_len * 0.5, 0.5 * (top_strap_bot + top_strap_top)),
            sides=4,
            chamfer=0.0015,
            mat=m_silver,
            uv_scale=5.0,
        )
    )

    # ------------------------------------------------------------------
    # 4. Flush Low-Profile Brass Compass-Rose Dial on Right Frame Cheek
    #    (Y=0.038, Z=0.056, X=+0.0165..+0.0205 — strictly behind Y=0.062 & below top strap!)
    # ------------------------------------------------------------------
    dial_c = Vector((0.0172, 0.038, 0.056))
    parts.append(
        _faceted_ring(
            "azimuth_compass_bezel",
            center=dial_c,
            radius=0.0125,
            tube_r=0.0020,
            normal_axis="X",
            major_seg=8,
            minor_seg=4,
            mat=m_brass,
        )
    )
    parts.append(
        rk.chiseled_prism(
            "azimuth_compass_face",
            size=(0.0024, 0.021, 0.021),
            loc=dial_c + Vector((-0.0005, 0.0, 0.0)),
            sides=8,
            chamfer=0.0005,
            mat=m_felt,
            uv_scale=6.0,
        )
    )
    # Crossed needle-red enamel compass pointers flush on the dial
    for ang_deg, idx in ((28.0, 0), (-62.0, 1)):
        parts.append(
            rk.chiseled_prism(
                f"azimuth_compass_needle_{idx}",
                size=(0.0018, 0.0195, 0.0024),
                loc=dial_c + Vector((0.0015, 0.0, 0.0)),
                rot=(math.radians(ang_deg), 0.0, 0.0),
                sides=4,
                chamfer=0.0003,
                mat=m_red,
                uv_scale=6.0,
            )
        )
    parts.append(
        rk.chiseled_prism(
            "azimuth_compass_pivot",
            size=(0.0032, 0.0040, 0.0040),
            loc=dial_c + Vector((0.0018, 0.0, 0.0)),
            sides=6,
            chamfer=0.0004,
            mat=m_brass,
            uv_scale=6.0,
        )
    )

    # ------------------------------------------------------------------
    # 5. Long, Needle-Slender Skeletonized Steel/Silver Barrel (L = 0.21 m, Z = 0.0720 m)
    #    + Twin Exposed Parallel Magnetic Guide Rods Underneath
    # ------------------------------------------------------------------
    # Forcing cone & breech collar aligned strictly to 12 o'clock chamber (Y=0.116, Z=0.0720)
    parts.append(
        rk.tapered_limb(
            "azimuth_forcing_cone",
            points=[Vector((0.0, win_y1, bore_z)), Vector((0.0, win_y1 + 0.024, bore_z))],
            radii=[(0.0112, 0.0112), (0.0120, 0.0120)],
            sides=8,
            mat=m_magnetite,
            uv_scale=5.0,
        )
    )
    # Slender octagonal magnetite inner needle-barrel (Y=0.136..0.326, Z=0.0720)
    parts.append(
        rk.tapered_limb(
            "azimuth_inner_barrel",
            points=[
                Vector((0.0, win_y1 + 0.020, bore_z)),
                Vector((0.0, win_y1 + 0.135, bore_z)),
                Vector((0.0, muzzle_y, bore_z)),
            ],
            radii=[(0.0096, 0.0096), (0.0086, 0.0086), (0.0078, 0.0078)],
            sides=8,
            mat=m_magnetite,
            uv_scale=5.0,
        )
    )
    # Recessed dark muzzle bore face
    parts.append(
        rk.tapered_limb(
            "azimuth_muzzle_bore",
            points=[Vector((0.0, muzzle_y - 0.004, bore_z)), Vector((0.0, muzzle_y + 0.001, bore_z))],
            radii=[(0.0046, 0.0046), (0.0046, 0.0046)],
            sides=6,
            mat=m_bore,
            uv_scale=8.0,
        )
    )
    # Needle-red enamel muzzle alignment ring
    parts.append(
        _faceted_ring(
            "azimuth_muzzle_ring",
            center=(0.0, muzzle_y - 0.006, bore_z),
            radius=0.0086,
            tube_r=0.0015,
            normal_axis="Y",
            major_seg=8,
            minor_seg=4,
            mat=m_red,
        )
    )

    # Skeletonized glacial-ivory & silver upper/side barrel shroud ribs (leaves open air along barrel!)
    # Low flat upper sighting spine (Z = 0.083..0.0885, strictly below sightline!)
    parts.append(
        rk.chiseled_prism(
            "azimuth_barrel_top_rib",
            size=(0.0095, barrel_len - 0.016, 0.0055),
            loc=(0.0, win_y1 + 0.012 + (barrel_len - 0.016) * 0.5, 0.0858),
            sides=4,
            chamfer=0.0010,
            mat=m_silver,
            uv_scale=5.0,
        )
    )
    # Twin side skeletonized bone struts flanking the slender barrel
    for sx in (-1.0, 1.0):
        parts.append(
            rk.tapered_limb(
                f"azimuth_barrel_strut_{int(sx)}",
                points=[
                    Vector((sx * 0.0125, win_y1 + 0.018, bore_z + 0.002)),
                    Vector((sx * 0.0110, win_y1 + 0.130, bore_z + 0.001)),
                    Vector((sx * 0.0095, muzzle_y - 0.012, bore_z)),
                ],
                radii=[(0.0026, 0.0036), (0.0024, 0.0032), (0.0020, 0.0026)],
                sides=4,
                mat=m_bone,
                uv_scale=6.0,
            )
        )

    # Twin exposed parallel magnetic guide rods underneath the barrel (Z = 0.052 m)
    rod_z = 0.0520
    for sx in (-1.0, 1.0):
        parts.append(
            rk.tapered_limb(
                f"azimuth_mag_rod_{int(sx)}",
                points=[
                    Vector((sx * 0.0095, win_y1 + 0.016, rod_z)),
                    Vector((sx * 0.0085, muzzle_y - 0.016, rod_z + 0.002)),
                ],
                radii=[(0.0026, 0.0026), (0.0022, 0.0022)],
                sides=6,
                mat=m_silver,
                uv_scale=6.0,
            )
        )
    # Central thin under-barrel magnetic core needle (protruding slightly to an angular tip)
    parts.append(
        rk.tapered_limb(
            "azimuth_mag_core_needle",
            points=[
                Vector((0.0, win_y1 + 0.018, rod_z - 0.004)),
                Vector((0.0, muzzle_y - 0.020, rod_z - 0.001)),
                Vector((0.0, muzzle_y + 0.014, rod_z + 0.001)),
            ],
            radii=[(0.0024, 0.0024), (0.0020, 0.0020), (0.0005, 0.0005)],
            sides=4,
            mat=m_red,
            uv_scale=6.0,
        )
    )

    # Three spaced glacial-ivory & brass skeletal field-coil bridge collars tying barrel to guide rods
    for idx, cy_col in enumerate((win_y1 + 0.068, win_y1 + 0.138, muzzle_y - 0.018)):
        parts.append(
            rk.chiseled_prism(
                f"azimuth_field_collar_{idx}",
                size=(0.025 - idx * 0.0015, 0.011, 0.036 - idx * 0.002),
                loc=(0.0, cy_col, 0.0655),
                sides=6,
                chamfer=0.0018,
                mat=m_bone if idx != 1 else m_brass,
                uv_scale=5.5,
            )
        )

    # ------------------------------------------------------------------
    # 6. 100% Unobstructed Open Iron Sights (Z = 0.090..0.098 m)
    # ------------------------------------------------------------------
    # Rear open notch sight: two crisp flanking ears at Y = 0.044 m, open notch at X = 0
    for sx in (-1.0, 1.0):
        parts.append(
            rk.chiseled_prism(
                f"azimuth_rear_sight_ear_{int(sx)}",
                size=(0.0034, 0.0065, 0.0060),
                loc=(sx * 0.0052, 0.044, top_strap_top + 0.0022),
                sides=4,
                chamfer=0.0005,
                mat=m_magnetite,
                uv_scale=6.0,
            )
        )
    # Fine needle front blade sight at Y = muzzle_y - 0.008 m, tip at Z = 0.098 m
    parts.append(
        rk.chiseled_prism(
            "azimuth_front_sight_base",
            size=(0.0044, 0.0120, 0.0065),
            loc=(0.0, muzzle_y - 0.010, 0.0890),
            sides=4,
            chamfer=0.0006,
            mat=m_magnetite,
            uv_scale=6.0,
        )
    )
    parts.append(
        rk.chiseled_prism(
            "azimuth_front_sight_needle",
            size=(0.0020, 0.0065, 0.0085),
            loc=(0.0, muzzle_y - 0.008, 0.0938),
            sides=4,
            chamfer=0.0003,
            mat=m_red,
            uv_scale=6.0,
        )
    )

    return parts
