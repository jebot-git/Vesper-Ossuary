"""Bespoke Study 03 (Orchard of the Second Mouth) usable revolver body for grafting_knuckle (6 rounds).

Blender grip-space coordinates:
  +Y : forward toward muzzle
  +Z : up
  +X : right
  (0, 0, 0) : primary grip center

Shared 6-round cylinder clearance envelope (guaranteed 100% empty):
  Y in [0.062, 0.114], X in [-0.032, +0.032], Z in [0.028, 0.088]
  (cylinder center (0, 0.088, 0.058), R_outer = 0.0255 m, r_chamber = 0.0160 m)

Barrel bore axis: strictly aligned to Z = 0.0740 m, starting at Y = 0.116 m (L = 0.150 m).
"""
from __future__ import annotations

import math
from math import cos, radians, sin
import sys
from pathlib import Path

from mathutils import Vector

_NIGHT_ROOT = Path(__file__).resolve().parents[2]
if str(_NIGHT_ROOT) not in sys.path:
    sys.path.insert(0, str(_NIGHT_ROOT))

import retro_kit as rk


def _bezier_pts(p0, p1, p2, steps: int = 5):
    v0, v1, v2 = Vector(p0), Vector(p1), Vector(p2)
    return [(1 - t) ** 2 * v0 + 2 * (1 - t) * t * v1 + t ** 2 * v2 for t in (i / float(steps) for i in range(steps + 1))]


def build_body(spec: dict | None = None) -> list:
    """Build Study 03 grafting_knuckle revolver body parts (excluding animated cylinder)."""
    spec = spec or {}
    seed = int(spec.get("seed", 303))
    barrel_len = float(spec.get("barrel_len", 0.150))

    # Study 03 gritty 256px NEAREST materials (bone, verdigris copper, dark rind, enamel, bark)
    m_bone = rk.get_material("weathered_bone", tint=(0.64, 0.58, 0.44), seed=seed, res=256, name="gk03_bone")
    m_verdigris = rk.get_material("oxidized_copper", tint=(0.24, 0.40, 0.30), seed=seed + 1, res=256, name="gk03_verdigris")
    m_iron = rk.get_material("rusted_iron", tint=(0.22, 0.24, 0.21), seed=seed + 2, res=256, name="gk03_iron")
    m_bark = rk.get_material("charred_wood", tint=(0.28, 0.20, 0.14), seed=seed + 3, res=256, name="gk03_bark")
    m_enamel = rk.get_material("cracked_porcelain", tint=(0.76, 0.72, 0.58), seed=seed + 4, res=256, name="gk03_enamel")
    m_rind = rk.get_material("dark_stone", tint=(0.42, 0.40, 0.16), seed=seed + 5, res=256, name="gk03_rind")

    parts = []

    # ------------------------------------------------------------------
    # 1. Ergonomic Weathered Bone & Root-Wood Grip centered at (0, 0, 0)
    # ------------------------------------------------------------------
    grip_pts = [
        (0.0, 0.024, 0.044),
        (0.0, 0.012, 0.020),
        (0.0, 0.000, 0.000),
        (0.0, -0.016, -0.042),
        (0.0, -0.028, -0.082),
        (0.0, -0.036, -0.106),
    ]
    grip_rads = [
        (0.014, 0.020),
        (0.015, 0.021),
        (0.015, 0.022),
        (0.016, 0.023),
        (0.018, 0.025),
        (0.021, 0.028),
    ]
    parts.append(rk.tapered_limb("gk03_grip_core", grip_pts, grip_rads, sides=6, jitter=0.0012, seed=seed + 10, mat=m_bone))
    # Organic bark-wood side grip scales
    for sx in (-1, 1):
        scale_pts = [(sx * 0.012, 0.006, 0.016), (sx * 0.014, -0.010, -0.036), (sx * 0.015, -0.024, -0.082)]
        parts.append(rk.tapered_limb(f"gk03_grip_scale_{sx}", scale_pts, [(0.005, 0.014), (0.006, 0.015), (0.005, 0.014)], sides=4, mat=m_bark))
    # Gnarled verdigris-bronze pommel cap
    parts.append(rk.chiseled_prism("gk03_pommel_cap", (0.038, 0.046, 0.018), (0.0, -0.038, -0.112), rot=(radians(16), 0, 0), sides=6, chamfer=0.004, mat=m_verdigris))

    # ------------------------------------------------------------------
    # 2. Full Wrap-Around Bone & Verdigris Knuckle-Bow Guard + Trigger
    #    (Sweeps cleanly from under-frame around trigger down to pommel!)
    # ------------------------------------------------------------------
    bow_pts = [
        (0.0, 0.118, 0.022),
        (0.0, 0.108, -0.008),
        (0.0, 0.086, -0.026),
        (0.0, 0.062, -0.036),
        (0.0, 0.044, -0.056),
        (0.0, 0.026, -0.082),
        (0.0, 0.000, -0.102),
        (0.0, -0.026, -0.110),
    ]
    bow_rads = [
        (0.008, 0.007),
        (0.009, 0.008),
        (0.010, 0.009),
        (0.010, 0.009),
        (0.010, 0.008),
        (0.009, 0.008),
        (0.009, 0.008),
        (0.008, 0.007),
    ]
    parts.append(rk.tapered_limb("gk03_knuckle_bow", bow_pts, bow_rads, sides=5, jitter=0.001, seed=seed + 15, mat=m_verdigris))
    # Subtle inner bone rib & 3 enamel knuckle-nodules along outer knuckle-bow
    for idx, (ny, nz) in enumerate([(0.070, -0.036), (0.046, -0.062), (0.024, -0.090)]):
        parts.append(rk.chiseled_prism(f"gk03_knuckle_stud_{idx}", (0.016, 0.014, 0.014), (0.0, ny, nz), rot=(radians(32), 0, 0), sides=4, chamfer=0.003, mat=m_enamel))
    # Inner trigger-guard rear strut separating trigger finger from knuckle-bow
    tstrut_pts = [(0.0, 0.062, -0.034), (0.0, 0.036, -0.012), (0.0, 0.028, 0.018)]
    parts.append(rk.tapered_limb("gk03_tguard_strut", tstrut_pts, [0.0055, 0.0055, 0.006], sides=4, mat=m_verdigris))
    # Curved bone trigger cleanly inside the trigger space
    trig_pts = _bezier_pts((0.0, 0.058, 0.020), (0.0, 0.060, 0.002), (0.0, 0.046, -0.012), steps=4)
    parts.append(rk.tapered_limb("gk03_trigger", trig_pts, [0.004, 0.0045, 0.0045, 0.0035, 0.003], sides=4, mat=m_bone))

    # ------------------------------------------------------------------
    # 3. Clean Open Receiver Frame (100% OUTSIDE cylinder envelope!)
    #    Clearance box: Y in [0.062, 0.114], X in [-0.032, 0.032], Z in [0.028, 0.088]
    # ------------------------------------------------------------------
    # Rear recoil shield & frame tang: Y in [0.028, 0.059] (< 0.062)
    parts.append(rk.chiseled_prism("gk03_recoil_shield", (0.038, 0.014, 0.068), (0.0, 0.052, 0.056), sides=6, chamfer=0.003, mat=m_bone))
    parts.append(rk.chiseled_prism("gk03_rear_frame", (0.028, 0.028, 0.048), (0.0, 0.036, 0.046), sides=6, chamfer=0.004, mat=m_verdigris))
    # Low sculpted hammer spur behind recoil shield (stays below rear sightline Z <= 0.095)
    ham_pts = [(0.0, 0.044, 0.068), (0.0, 0.028, 0.082), (0.0, 0.014, 0.088)]
    parts.append(rk.tapered_limb("gk03_hammer", ham_pts, [0.006, 0.0055, 0.0045], sides=4, mat=m_iron))

    # Front barrel-lug frame bridge: Y in [0.116, 0.130] (> 0.114)
    parts.append(rk.chiseled_prism("gk03_front_bridge", (0.034, 0.014, 0.068), (0.0, 0.123, 0.056), sides=6, chamfer=0.003, mat=m_verdigris))

    # Low flat top strap: Z in [0.090, 0.096] (> 0.088), Y in [0.046, 0.128]
    parts.append(rk.chiseled_prism("gk03_top_strap", (0.022, 0.082, 0.006), (0.0, 0.087, 0.093), sides=4, chamfer=0.001, mat=m_bone))

    # Bottom frame spine: Z in [0.018, 0.026] (< 0.028), Y in [0.046, 0.128]
    parts.append(rk.chiseled_prism("gk03_bottom_spine", (0.024, 0.082, 0.008), (0.0, 0.087, 0.022), sides=4, chamfer=0.0015, mat=m_verdigris))

    # ------------------------------------------------------------------
    # 4. Medium Fluted Bone-and-Oxidized-Copper Barrel (Z_bore = 0.0740 m)
    #    Starts at Y = 0.116 m, L = 0.150 m -> Y_muzzle = 0.266 m
    # ------------------------------------------------------------------
    z_bore = 0.0740
    y0 = 0.116
    y_end = y0 + barrel_len

    # Main 6-sided fluted bone barrel with hollow bore at muzzle
    parts.append(
        rk.faceted_vessel(
            "gk03_barrel_main",
            [(y0, 0.0135), (y0 + 0.045, 0.0125), (y_end - 0.016, 0.0118), (y_end, 0.0128)],
            sides=6,
            loc=(0.0, 0.0, z_bore),
            rot=(radians(-90), 0, 0),
            hollow_top=True,
            wall=0.0035,
            mat=m_bone,
        )
    )
    # Recessed iron inner bore sleeve
    parts.append(
        rk.faceted_vessel(
            "gk03_barrel_liner",
            [(y_end - 0.018, 0.0082), (y_end + 0.001, 0.0082)],
            sides=6,
            loc=(0.0, 0.0, z_bore),
            rot=(radians(-90), 0, 0),
            hollow_top=True,
            wall=0.002,
            mat=m_iron,
        )
    )
    # 3 Oxidized-copper grafting-collar bands along barrel
    for b_i, by in enumerate((y0 + 0.032, y0 + 0.078, y_end - 0.030)):
        parts.append(rk.chiseled_prism(f"gk03_collar_{b_i}", (0.027, 0.012, 0.027), (0.0, by, z_bore), sides=6, chamfer=0.002, mat=m_verdigris))

    # Subtle under-barrel ejector shroud & curved pruning-hook lug (strictly BELOW barrel!)
    parts.append(rk.chiseled_prism("gk03_under_lug", (0.016, barrel_len * 0.72, 0.016), (0.0, y0 + barrel_len * 0.38, z_bore - 0.019), sides=4, chamfer=0.002, mat=m_verdigris))
    hook_poly = [
        (0.00, 0.00),
        (0.055, 0.00),
        (0.068, -0.012),
        (0.046, -0.026),
        (0.026, -0.016),
        (0.00, -0.012),
    ]
    parts.append(
        rk.craggy_extrude(
            "gk03_pruning_hook_lug",
            hook_poly,
            depth=0.009,
            loc=(0.0, y_end - 0.066, z_bore - 0.018),
            rot=(0.0, 0.0, radians(90)),
            taper_front=0.82,
            mat=m_iron,
        )
    )

    # Split lower botanical calyx muzzle trim (3 angular petals on sides & bottom ONLY — 100% open & flat on top!)
    for idx, (ang_deg, mat_c) in enumerate([(195, m_rind), (270, m_verdigris), (345, m_rind)]):
        a = radians(ang_deg)
        px = 0.013 * cos(a)
        pz = z_bore + 0.013 * sin(a)
        tip_x = 0.022 * cos(a)
        tip_z = z_bore + 0.022 * sin(a)
        petal_pts = [(px, y_end - 0.024, pz), (px * 1.15, y_end - 0.008, z_bore + 0.015 * sin(a)), (tip_x, y_end + 0.005, tip_z)]
        parts.append(rk.tapered_limb(f"gk03_calyx_petal_{idx}", petal_pts, [0.0055, 0.007, 0.003], sides=4, mat=mat_c))

    # ------------------------------------------------------------------
    # 5. 100% Unobstructed Sightline (Low Rear Notch -> Front Enamel Blade)
    # ------------------------------------------------------------------
    # Rear twin notch ears on top strap at Y = 0.052 (open center corridor at X = 0)
    for sx in (-1, 1):
        parts.append(rk.chiseled_prism(f"gk03_rear_sight_{sx}", (0.0045, 0.008, 0.006), (sx * 0.0055, 0.052, 0.098), sides=4, chamfer=0.0008, mat=m_iron))
    # Clean front enamel tooth-blade sight at muzzle top (Y = y_end - 0.012)
    parts.append(rk.chiseled_prism("gk03_front_sight_base", (0.007, 0.016, 0.005), (0.0, y_end - 0.014, z_bore + 0.014), sides=4, chamfer=0.001, mat=m_verdigris))
    parts.append(rk.chiseled_prism("gk03_front_sight_blade", (0.0032, 0.011, 0.009), (0.0, y_end - 0.013, z_bore + 0.020), sides=4, taper=0.55, chamfer=0.0005, mat=m_enamel))

    return parts
