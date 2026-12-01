"""gun_05_napbreaker.py — Study 05 ("The Velvet Sleep") bespoke usable revolver body.

Exports `build_body(spec)` returning a list of Blender mesh objects in Blender grip-space
(+Y muzzle, +Z up, +X right, grip center at (0, 0, 0)).

Geometry & Clearance Contract (10-round cylinder):
  - Shared cylinder clearance envelope (100% EMPTY):
      Y in [0.062, 0.114], X in [-0.037, +0.037], Z in [0.023, 0.093]
      (Cylinder center (0, 0.088, 0.058), R_outer = 0.0305 m, r_chamber = 0.0210 m)
  - Barrel bore axis: strictly Z = 0.0790 m, starting at Y = 0.116 m, L = 0.195 m (to Y = 0.311 m).
  - Distinct Study 05 Silhouette:
      * Long, elegant tapered Victorian duelling barrel (0.195 m) in tarnished silver with brass collars.
      * Sculpted tarnished-brass scalloped under-barrel theatre-fan / stage-fin lug beneath the muzzle
        (strictly BELOW the barrel Z <= 0.067 m — never obstructing the sightline).
      * Swept curved saw-handle duelling grip wrapped in deep oxblood rotten_velvet with brass pommel finial.
      * Ornate spur-backed Victorian trigger guard and curved trigger.
      * 100% unobstructed sightline: slim raised brass rear notch to delicate front blade.
"""

from __future__ import annotations

import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
NIGHT_ROOT = HERE.parents[1]
if str(NIGHT_ROOT) not in sys.path:
    sys.path.insert(0, str(NIGHT_ROOT))

import retro_kit as rk


def _pearl_bead(name: str, center: tuple[float, float, float], r: float, mat):
    """6-sided faceted pearl stud (strictly zero UV spheres)."""
    return rk.faceted_vessel(
        name,
        [(-r, r * 0.25), (-r * 0.45, r * 0.92), (r * 0.45, r * 0.92), (r, r * 0.25)],
        sides=6,
        loc=center,
        mat=mat,
    )


def build_body(spec: dict) -> list:
    """Build the Study 05 Napbreaker Victorian theatrical duelling revolver body."""
    seed = int(spec.get("seed", 505))
    bore_z = 0.0790
    barrel_y0 = 0.116
    barrel_len = 0.195
    barrel_y1 = barrel_y0 + barrel_len  # 0.311 m

    # Study 05 gritty Saturn/PSX/Dreamcast materials (NEAREST 256px + COLOR_0 Gouraud AO)
    m_brass = rk.get_material("aged_brass", tint=(0.58, 0.46, 0.25), seed=seed + 11, res=256, name="nap_brass")
    m_silver = rk.get_material("tarnished_silver", tint=(0.50, 0.48, 0.54), seed=seed + 12, res=256, name="nap_silver")
    m_velvet = rk.get_material("rotten_velvet", tint=(0.30, 0.10, 0.16), seed=seed + 13, res=256, name="nap_velvet")
    m_iron = rk.get_material("rusted_iron", tint=(0.24, 0.22, 0.26), seed=seed + 14, res=256, name="nap_iron")
    m_ivory = rk.get_material("weathered_bone", tint=(0.66, 0.60, 0.48), seed=seed + 15, res=256, name="nap_ivory")
    m_mask = rk.get_material("cracked_porcelain", tint=(0.62, 0.56, 0.53), seed=seed + 16, res=256, name="nap_mask")
    m_pearl = rk.get_material("sickly_glow", tint=(0.78, 0.70, 0.42), seed=seed + 17, res=256, emissive_strength=1.35, name="nap_pearl")
    m_bore = rk.get_material("petrol_rubber", tint=(0.05, 0.04, 0.05), seed=seed + 18, res=128, name="nap_bore")

    parts = []

    # -----------------------------------------------------------------------
    # 1. OPEN-WINDOW RECEIVER FRAME
    #    Clearance envelope: Y in [0.062, 0.114], X in [-0.037, +0.037], Z in [0.023, 0.093]
    #    Every frame member sits >= 2-3 mm outside that box!
    # -----------------------------------------------------------------------
    # Rear recoil shield: Y in [0.046, 0.059] (3 mm clear behind 0.062), Z in [0.013, 0.100]
    parts.append(rk.chiseled_prism(
        "nap_recoil_shield", size=(0.044, 0.013, 0.087), loc=(0.0, 0.0525, 0.0565),
        sides=4, chamfer=0.0025, mat=m_brass,
    ))
    # Subtle flush cracked-porcelain sleeping-mask cameos on left & right recoil cheeks
    for sx in (-1, 1):
        parts.append(rk.chiseled_prism(
            f"nap_cheek_cameo_{sx}", size=(0.005, 0.010, 0.024), loc=(sx * 0.0225, 0.0525, 0.058),
            sides=6, chamfer=0.001, mat=m_mask,
        ))
    # Forward forcing-cone / barrel lug: Y in [0.116, 0.130] (2 mm clear ahead of 0.114), Z in [0.013, 0.100]
    parts.append(rk.chiseled_prism(
        "nap_front_lug", size=(0.036, 0.014, 0.087), loc=(0.0, 0.123, 0.0565),
        sides=4, chamfer=0.0025, mat=m_brass,
    ))
    # Top strap: Z in [0.096, 0.104] (3 mm clear above 0.093), Y in [0.046, 0.130]
    parts.append(rk.chiseled_prism(
        "nap_top_strap", size=(0.022, 0.084, 0.008), loc=(0.0, 0.088, 0.100),
        sides=4, chamfer=0.0018, mat=m_brass,
    ))
    # Lower frame rail: Z in [0.012, 0.020] (3 mm clear below 0.023), Y in [0.046, 0.130]
    parts.append(rk.chiseled_prism(
        "nap_lower_rail", size=(0.026, 0.084, 0.008), loc=(0.0, 0.088, 0.016),
        sides=4, chamfer=0.0018, mat=m_brass,
    ))
    # Low-profile swept brass hammer spur behind recoil shield (stays below Z=0.098, clear of sights)
    parts.append(rk.tapered_limb(
        "nap_hammer",
        [(0.0, 0.047, 0.072), (0.0, 0.034, 0.088), (0.0, 0.023, 0.095)],
        [(0.0055, 0.006), (0.005, 0.0055), (0.004, 0.0035)],
        sides=4, mat=m_iron,
    ))

    # -----------------------------------------------------------------------
    # 2. LONG, ELEGANT TAPERED VICTORIAN DUELLING BARREL (L = 0.195 m)
    #    Strictly centered at Z = 0.0790 m from Y = 0.116 to Y = 0.311 m
    # -----------------------------------------------------------------------
    parts.append(rk.faceted_vessel(
        "nap_barrel_tube",
        [(0.0, 0.0138), (0.045, 0.0128), (0.125, 0.0114), (barrel_len, 0.0102)],
        sides=8, loc=(0.0, barrel_y0, bore_z), rot=(-math.pi * 0.5, 0.0, 0.0),
        hollow_top=True, wall=0.0032, mat=m_silver,
    ))
    # Dark interior bore plug just behind muzzle opening for crisp depth read
    parts.append(rk.faceted_vessel(
        "nap_bore_plug", [(0.0, 0.0068), (0.006, 0.0068)], sides=8,
        loc=(0.0, barrel_y1 - 0.016, bore_z), rot=(-math.pi * 0.5, 0.0, 0.0), mat=m_bore,
    ))
    # Decorative octagonal tarnished-brass duelling barrel bands
    for bi, (by, br) in enumerate([(0.142, 0.0148), (0.215, 0.0132), (0.296, 0.0122)]):
        parts.append(rk.faceted_vessel(
            f"nap_barrel_band_{bi}", [(-0.0055, br), (0.0055, br)], sides=8,
            loc=(0.0, by, bore_z), rot=(-math.pi * 0.5, 0.0, 0.0), mat=m_brass,
        ))
    # Slim brass under-barrel rib linking front lug to the under-barrel theatre fan (Z <= 0.067 m)
    parts.append(rk.tapered_limb(
        "nap_under_rib",
        [(0.0, 0.126, 0.062), (0.0, 0.220, 0.063), (0.0, 0.300, 0.065)],
        [(0.0065, 0.0055), (0.0055, 0.0050), (0.0050, 0.0045)],
        sides=4, mat=m_brass,
    ))

    # -----------------------------------------------------------------------
    # 3. SCULPTED TARNISHED-BRASS SCALLOPED UNDER-BARREL THEATRE-FAN LUG
    #    Placed strictly BELOW the barrel (Z in [0.018, 0.065]) — NEVER above sightline!
    # -----------------------------------------------------------------------
    fan_hub = (0.0, 0.258, 0.061)
    parts.append(rk.chiseled_prism(
        "nap_fan_hub", size=(0.018, 0.044, 0.016), loc=fan_hub,
        sides=6, chamfer=0.0025, mat=m_brass,
    ))
    # 7 radiating faceted fan blades sweeping downward and forward beneath the muzzle
    n_ribs = 7
    for ri in range(n_ribs):
        # Angle from -68 deg (rearward-down) to +68 deg (forward-down beneath muzzle)
        ang = math.radians(-68.0 + ri * (136.0 / (n_ribs - 1)))
        reach = 0.040 + 0.010 * math.cos(ang * 0.8)
        dy = math.sin(ang) * reach
        dz = -math.cos(ang) * reach
        p0 = (0.0, fan_hub[1] + dy * 0.22, fan_hub[2] + dz * 0.22)
        p1 = (0.0, fan_hub[1] + dy, fan_hub[2] + dz)
        mat_rib = m_brass if ri % 2 == 0 else m_ivory
        parts.append(rk.tapered_limb(
            f"nap_fan_rib_{ri}", [p0, p1],
            [(0.0032, 0.0048), (0.0024, 0.0072)],
            sides=4, mat=mat_rib,
        ))
        parts.append(_pearl_bead(f"nap_fan_stud_{ri}", p1, 0.0042, m_pearl))

    # Sculpted curved brass scallop web tying the fan ribs together
    web_pts = []
    for ri in range(n_ribs):
        ang = math.radians(-68.0 + ri * (136.0 / (n_ribs - 1)))
        reach = (0.040 + 0.010 * math.cos(ang * 0.8)) * 0.72
        web_pts.append((0.0, fan_hub[1] + math.sin(ang) * reach, fan_hub[2] - math.cos(ang) * reach))
    parts.append(rk.tapered_limb(
        "nap_fan_web", web_pts, [(0.0052, 0.0040)] * len(web_pts), sides=4, mat=m_velvet,
    ))

    # -----------------------------------------------------------------------
    # 4. SWEPT CURVED SAW-HANDLE VICTORIAN DUELLING GRIP (oxblood rotten_velvet)
    #    Centered cleanly around (0, 0, 0) for VR hand tracking
    # -----------------------------------------------------------------------
    grip_pts = [
        (0.0, 0.046, 0.036),   # frame tang
        (0.0, 0.020, 0.032),   # upper wrist neck
        (0.0, 0.000, 0.000),   # VR grip origin
        (0.0, -0.022, -0.044), # mid swell
        (0.0, -0.052, -0.088), # swept duelling curve
    ]
    grip_rads = [
        (0.014, 0.017),
        (0.013, 0.015),
        (0.016, 0.021),
        (0.017, 0.023),
        (0.015, 0.020),
    ]
    parts.append(rk.tapered_limb(
        "nap_velvet_grip", grip_pts, grip_rads, sides=6, mat=m_velvet,
    ))
    # Tarnished brass backstrap & sweeping saw-handle thumb spur (distinct Victorian silhouette!)
    parts.append(rk.tapered_limb(
        "nap_backstrap",
        [(0.0, 0.046, 0.048), (0.0, 0.016, 0.048), (0.0, -0.018, 0.046), (0.0, -0.008, 0.024)],
        [(0.010, 0.006), (0.010, 0.006), (0.009, 0.0055), (0.008, 0.005)],
        sides=4, mat=m_brass,
    ))
    # Faceted brass pommel cap & sulphur-pearl finial at grip base
    parts.append(rk.chiseled_prism(
        "nap_pommel_cap", size=(0.034, 0.044, 0.018), loc=(0.0, -0.056, -0.096),
        rot=(math.radians(30), 0.0, 0.0), sides=6, chamfer=0.003, mat=m_brass,
    ))
    parts.append(_pearl_bead("nap_pommel_pearl", (0.0, -0.064, -0.108), 0.0085, m_pearl))

    # -----------------------------------------------------------------------
    # 5. ORNATE SPUR-BACKED TRIGGER GUARD & CURVED TRIGGER
    # -----------------------------------------------------------------------
    parts.append(rk.tapered_limb(
        "nap_trigger_guard",
        [
            (0.0, 0.082, 0.016),   # forward mount on lower rail
            (0.0, 0.076, -0.014),  # front bow curve
            (0.0, 0.046, -0.028),  # bottom bow
            (0.0, 0.016, -0.016),  # rear bow
            (0.0, 0.012, 0.012),   # grip tang return
        ],
        [(0.0055, 0.0040)] * 5,
        sides=4, mat=m_brass,
    ))
    # Victorian duelling finger-rest spur sweeping back & down from the trigger guard
    parts.append(rk.tapered_limb(
        "nap_guard_spur",
        [(0.0, 0.022, -0.022), (0.0, 0.012, -0.044), (0.0, -0.004, -0.050)],
        [(0.005, 0.004), (0.0042, 0.0035), (0.0032, 0.0028)],
        sides=4, mat=m_brass,
    ))
    # Crisp curved blackened-iron trigger
    parts.append(rk.tapered_limb(
        "nap_trigger",
        [(0.0, 0.052, 0.014), (0.0, 0.046, -0.002), (0.0, 0.050, -0.018)],
        [(0.0035, 0.0045), (0.0032, 0.0040), (0.0025, 0.0032)],
        sides=4, mat=m_iron,
    ))

    # -----------------------------------------------------------------------
    # 6. 100% UNOBSTRUCTED SIGHTLINE
    #    Slim raised brass rear notch (Y=0.050, Z=0.104..0.111) to delicate front blade (Y=0.303)
    # -----------------------------------------------------------------------
    for sx in (-0.0065, 0.0065):
        parts.append(rk.chiseled_prism(
            f"nap_rear_sight_{sx:+.4f}", size=(0.0042, 0.007, 0.0075), loc=(sx, 0.050, 0.1075),
            sides=4, chamfer=0.0008, mat=m_brass,
        ))
    # Delicate tapered front blade sight at muzzle (aligns cleanly down the notch)
    parts.append(rk.chiseled_prism(
        "nap_front_sight", size=(0.0032, 0.014, 0.016), loc=(0.0, barrel_y1 - 0.008, bore_z + 0.0175),
        sides=4, taper=0.55, chamfer=0.0006, mat=m_brass,
    ))

    return parts
