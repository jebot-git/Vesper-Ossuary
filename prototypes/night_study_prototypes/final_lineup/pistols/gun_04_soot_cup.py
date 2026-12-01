"""Study 04 — The Glaze Debt: Usable 8-round revolver body for `soot_cup`.

Exports:
    build_body(spec: dict) -> list[bpy.types.Object]

Coordinate convention (Blender grip-space):
    +Y = muzzle forward, +Z = up, +X = right, grip center = (0, 0, 0).

Hard mechanical contracts:
    - Shared cylinder clearance envelope MUST remain 100% empty:
        Y in [0.062, 0.114], X in [-0.035, +0.035], Z in [0.026, 0.090]
      (Cylinder center (0, 0.088, 0.058), R_outer = 0.0280 m, r_chamber = 0.0185 m.)
    - Barrel bore axis strictly aligned to Z = 0.0765 m, starting at Y = 0.116 m.
    - 100% unobstructed sightline from rear iron notch (Y=0.044) to front blade
      sight (Y=0.238) along a low, flat top rib (Z <= 0.099 m in between).
    - Strictly angular 4-8 sided Saturn/PSX/Dreamcast geometry via `retro_kit.py`
      (ZERO smooth spheres, NEAREST 256px textures + COLOR_0 Gouraud AO).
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


def _get_materials(seed: int) -> dict[str, bpy.types.Material]:
    return {
        "porcelain": rk.get_material(
            "cracked_porcelain", tint=(0.82, 0.74, 0.62), seed=seed + 1, res=256, name="sc04_porcelain"
        ),
        "porcelain_soot": rk.get_material(
            "cracked_porcelain", tint=(0.50, 0.44, 0.40), seed=seed + 2, res=256, name="sc04_porcelain_soot"
        ),
        "persimmon": rk.get_material(
            "cracked_porcelain", tint=(0.68, 0.27, 0.14), seed=seed + 3, res=256, name="sc04_persimmon"
        ),
        "cobalt": rk.get_material(
            "cracked_porcelain", tint=(0.20, 0.30, 0.52), seed=seed + 4, res=256, name="sc04_cobalt"
        ),
        "iron": rk.get_material(
            "rusted_iron", tint=(0.24, 0.22, 0.21), seed=seed + 5, res=256, name="sc04_soot_iron"
        ),
        "clay_sinew": rk.get_material(
            "wet_flesh", tint=(0.48, 0.42, 0.38), seed=seed + 6, res=256, name="sc04_clay_sinew"
        ),
        "ember": rk.get_material(
            "sickly_glow", tint=(0.96, 0.46, 0.14), seed=seed + 7, res=256,
            emissive_strength=1.55, name="sc04_ember"
        ),
        "bore": rk.get_material(
            "petrol_rubber", tint=(0.05, 0.05, 0.05), seed=seed + 8, res=128, name="sc04_bore"
        ),
    }


def _angular_muzzle_shroud(name: str, y0: float, y1: float, bore_z: float,
                           mat: bpy.types.Material) -> bpy.types.Object:
    """Restrained angular flared soot-cup muzzle shroud: flares outward (+/-X) and
    downward (-Z) into a stout kiln-cup contour while staying LOW and FLAT on top
    so the top sight corridor remains 100% unobstructed.
    """
    bm = bmesh.new()
    # 8-vertex asymmetric cross-section: flat top at z_top = bore_z + 0.0175 (0.094 m)
    # flares gently outward and downward toward muzzle y1
    stations = [
        # (y, half_w_top, half_w_mid, z_top, z_bot)
        (y0,        0.0155, 0.0195, bore_z + 0.0165, bore_z - 0.0205),
        (y0 + 0.016, 0.0175, 0.0240, bore_z + 0.0170, bore_z - 0.0255),
        (y1 - 0.004, 0.0190, 0.0275, bore_z + 0.0175, bore_z - 0.0295),
        (y1,        0.0175, 0.0255, bore_z + 0.0165, bore_z - 0.0275),
    ]
    rings = []
    for y, wt, wm, zt, zb in stations:
        zm_hi = bore_z + 0.007
        zm_lo = bore_z - 0.010
        wb = wt * 0.85
        pts = [
            (-wt, y, zt),    # top-left (flat top)
            (wt,  y, zt),    # top-right (flat top)
            (wm,  y, zm_hi), # upper-right flare
            (wm,  y, zm_lo), # lower-right flare
            (wb,  y, zb),    # bottom-right
            (-wb, y, zb),    # bottom-left
            (-wm, y, zm_lo), # lower-left flare
            (-wm, y, zm_hi), # upper-left flare
        ]
        rings.append([bm.verts.new(p) for p in pts])

    for i in range(len(rings) - 1):
        r0, r1 = rings[i], rings[i + 1]
        for s in range(8):
            ns = (s + 1) % 8
            bm.faces.new((r0[s], r0[ns], r1[ns], r1[s]))
    bm.faces.new(list(reversed(rings[0])))

    # Recessed hollow soot-cup muzzle face at y1 (aligned to bore_z)
    inner_r = 0.0125
    inner_y = y1 - 0.014
    rim_in = []
    deep_in = []
    for s in range(8):
        ang = math.pi * 0.625 - (2.0 * math.pi * s) / 8.0
        ix = math.cos(ang) * inner_r
        iz = bore_z + math.sin(ang) * inner_r
        rim_in.append(bm.verts.new((ix, y1, iz)))
        deep_in.append(bm.verts.new((ix * 0.65, inner_y, bore_z + math.sin(ang) * inner_r * 0.65)))
    last = rings[-1]
    for s in range(8):
        ns = (s + 1) % 8
        bm.faces.new((last[s], last[ns], rim_in[ns], rim_in[s]))
        bm.faces.new((rim_in[s], rim_in[ns], deep_in[ns], deep_in[s]))
    bm.faces.new(deep_in)

    return rk._finalize_bmesh(bm, name, mat=mat, uv_scale=3.2)


def build_body(spec: dict | None = None) -> list[bpy.types.Object]:
    """Build the Study 04 `soot_cup` (8-round) revolver body parts in grip-space.

    Returns a list of flat-faceted Blender mesh objects (caller joins into
    ReceiverFrame alongside the animated cylinder assembly).
    """
    spec = spec or {}
    seed = int(spec.get("seed", 404))
    m = _get_materials(seed)
    parts: list[bpy.types.Object] = []

    # Shared mechanical constants
    bore_z = 0.0765          # strict top-chamber bore alignment
    y_cyl_min = 0.062        # forbidden cylinder window start
    y_cyl_max = 0.114        # forbidden cylinder window end
    y_barrel_start = 0.116   # 2 mm clear ahead of cylinder window
    barrel_len = 0.130       # compact stout kiln barrel (~0.13 m)
    y_muzzle = y_barrel_start + barrel_len  # 0.246 m

    # ------------------------------------------------------------------
    # 1. Stacked Kiln-Ceramic Ribbed Grip + Charred-Iron Backstrap + Heavy Terracotta Pommel
    # ------------------------------------------------------------------
    grip_top = Vector((0.0, 0.004, 0.022))
    grip_bot = Vector((0.0, -0.036, -0.094))

    # Inner clay-sinew core visible in the shrinkage seams between stacked ceramic grip ribs
    parts.append(rk.tapered_limb(
        "sc_grip_core",
        points=[grip_bot, grip_bot.lerp(grip_top, 0.5), grip_top],
        radii=[(0.0135, 0.0195), (0.0125, 0.0175), (0.0130, 0.0180)],
        sides=6, mat=m["clay_sinew"]
    ))

    # 4 stacked angular kiln-ceramic grip ribs (alternating bisque & cobalt slip)
    for i in range(4):
        t0 = 0.08 + i * 0.21
        t1 = t0 + 0.17
        p0 = grip_bot.lerp(grip_top, t0)
        p1 = grip_bot.lerp(grip_top, t1)
        mid = p0.lerp(p1, 0.5)
        w = 0.032 - i * 0.0012
        d = 0.043 - i * 0.0015
        parts.append(rk.chiseled_prism(
            f"sc_grip_rib_{i}",
            size=(w, d, 0.021),
            loc=mid,
            rot=(-0.33, 0.0, 0.0),
            sides=6, taper=0.92, chamfer=0.003,
            mat=m["cobalt"] if i in (1, 3) else m["porcelain"]
        ))

    # Charred-iron backstrap spine running up the rear of the grip into the recoil shield
    parts.append(rk.tapered_limb(
        "sc_backstrap",
        points=[
            (0.0, -0.056, -0.092),
            (0.0, -0.034, -0.035),
            (0.0, -0.010, 0.020),
            (0.0, 0.016, 0.056),
            (0.0, 0.036, 0.088),
        ],
        radii=[(0.0085, 0.007), (0.008, 0.0065), (0.0085, 0.007), (0.010, 0.008), (0.010, 0.007)],
        sides=4, mat=m["iron"]
    ))

    # Heavy faceted terracotta / persimmon kiln pommel + iron lanyard lug
    parts.append(rk.chiseled_prism(
        "sc_pommel",
        size=(0.040, 0.052, 0.024),
        loc=(0.0, -0.040, -0.104),
        rot=(-0.28, 0.0, 0.0),
        sides=6, taper=0.82, chamfer=0.004, mat=m["persimmon"]
    ))
    parts.append(rk.chiseled_prism(
        "sc_pommel_cap",
        size=(0.022, 0.026, 0.010),
        loc=(0.0, -0.043, -0.118),
        rot=(-0.28, 0.0, 0.0),
        sides=4, chamfer=0.002, mat=m["iron"]
    ))

    # ------------------------------------------------------------------
    # 2. Stout Iron Trigger Guard & Curved Trigger (strictly below Z <= 0.024)
    # ------------------------------------------------------------------
    parts.append(rk.tapered_limb(
        "sc_trigger_guard",
        points=[
            (0.0, 0.004, -0.022),
            (0.0, 0.026, -0.028),
            (0.0, 0.062, -0.025),
            (0.0, 0.076, -0.006),
            (0.0, 0.078, 0.018),
        ],
        radii=[(0.0055, 0.0042)] * 5,
        sides=4, mat=m["iron"]
    ))
    parts.append(rk.tapered_limb(
        "sc_trigger",
        points=[
            (0.0, 0.046, 0.016),
            (0.0, 0.043, 0.002),
            (0.0, 0.036, -0.013),
        ],
        radii=[(0.0038, 0.0045), (0.0032, 0.0040), (0.0024, 0.0030)],
        sides=4, mat=m["iron"]
    ))

    # ------------------------------------------------------------------
    # 3. Open Receiver Frame (100% clear of Y in [0.062, 0.114], X in [-0.035, 0.035], Z in [0.026, 0.090])
    # ------------------------------------------------------------------
    # Rear recoil shield & frame tang (strictly Y <= 0.0595)
    parts.append(rk.chiseled_prism(
        "sc_recoil_shield",
        size=(0.046, 0.036, 0.072),
        loc=(0.0, 0.040, 0.058),
        sides=6, chamfer=0.004, mat=m["porcelain"]
    ))
    # Dark soot-iron breech recoil face (Y = 0.0555..0.0595)
    parts.append(rk.chiseled_prism(
        "sc_breech_face",
        size=(0.040, 0.004, 0.058),
        loc=(0.0, 0.0575, 0.058),
        sides=6, chamfer=0.001, mat=m["iron"]
    ))
    # Rear porcelain cheek accents & subtle persimmon glaze collar at grip junction
    for side in (-1, 1):
        parts.append(rk.chiseled_prism(
            f"sc_rear_cheek_{side}",
            size=(0.007, 0.028, 0.030),
            loc=(side * 0.022, 0.036, 0.056),
            sides=4, chamfer=0.0015, mat=m["cobalt"]
        ))
    parts.append(rk.chiseled_prism(
        "sc_tang_glaze",
        size=(0.034, 0.034, 0.018),
        loc=(0.0, 0.018, 0.022),
        sides=6, chamfer=0.003, mat=m["persimmon"]
    ))

    # Angular iron spur hammer behind rear sight (strictly Y <= 0.038, low enough not to block sight notch)
    parts.append(rk.tapered_limb(
        "sc_hammer",
        points=[(0.0, 0.034, 0.084), (0.0, 0.018, 0.096), (0.0, 0.008, 0.093)],
        radii=[(0.006, 0.007), (0.0055, 0.006), (0.0045, 0.004)],
        sides=4, mat=m["iron"]
    ))

    # Bottom frame rail under cylinder window (strictly Z in [0.0145, 0.0245], 1.5 mm below Z=0.026!)
    parts.append(rk.chiseled_prism(
        "sc_bottom_rail",
        size=(0.030, 0.096, 0.010),
        loc=(0.0, 0.088, 0.0195),
        sides=4, chamfer=0.0015, mat=m["iron"]
    ))

    # Low, flat top strap bridging recoil shield to barrel (strictly Z in [0.0915, 0.0990], 1.5 mm above Z=0.090!)
    parts.append(rk.chiseled_prism(
        "sc_top_strap",
        size=(0.026, 0.092, 0.0075),
        loc=(0.0, 0.088, 0.09525),
        sides=4, chamfer=0.0012, mat=m["iron"]
    ))

    # Front receiver bridge / forcing-cone housing (strictly Y in [0.116, 0.134])
    parts.append(rk.chiseled_prism(
        "sc_front_bridge",
        size=(0.040, 0.018, 0.078),
        loc=(0.0, 0.125, 0.057),
        sides=6, chamfer=0.003, mat=m["porcelain_soot"]
    ))
    parts.append(rk.chiseled_prism(
        "sc_front_iron_collar",
        size=(0.043, 0.008, 0.036),
        loc=(0.0, 0.122, bore_z),
        sides=6, chamfer=0.0015, mat=m["iron"]
    ))

    # ------------------------------------------------------------------
    # 4. Compact Stout Octagonal Cracked-Porcelain & Soot-Iron Kiln Barrel (L ~ 0.13 m)
    #    Aligned strictly to bore_z = 0.0765 m, Y = 0.116 .. 0.246 m
    # ------------------------------------------------------------------
    # Main octagonal cracked-porcelain kiln barrel jacket (Y = 0.130 .. 0.214)
    parts.append(rk.tapered_limb(
        "sc_barrel_porcelain",
        points=[(0.0, 0.130, bore_z), (0.0, 0.214, bore_z)],
        radii=[(0.0195, 0.0175), (0.0185, 0.0170)],
        sides=8, mat=m["porcelain"]
    ))

    # Soot-iron clamping kiln hoops along the compact barrel
    for hy in (0.140, 0.176, 0.208):
        parts.append(rk.chiseled_prism(
            f"sc_barrel_hoop_{hy:.3f}",
            size=(0.041, 0.009, 0.035),
            loc=(0.0, hy, bore_z),
            sides=8, chamfer=0.0015, mat=m["iron"]
        ))

    # Study 04 signature: cobalt Delftware side panels + luminous ember vessel slits on barrel cheeks
    for side in (-1, 1):
        parts.append(rk.chiseled_prism(
            f"sc_barrel_cobalt_{side}",
            size=(0.005, 0.068, 0.020),
            loc=(side * 0.0195, 0.172, bore_z),
            sides=4, chamfer=0.001, mat=m["cobalt"]
        ))
        parts.append(rk.chiseled_prism(
            f"sc_vessel_slit_{side}",
            size=(0.004, 0.052, 0.0075),
            loc=(side * 0.0212, 0.172, bore_z),
            sides=4, chamfer=0.0005, mat=m["ember"]
        ))
        # Persimmon glaze seam rim framing the vessel slit
        parts.append(rk.chiseled_prism(
            f"sc_slit_glaze_{side}",
            size=(0.004, 0.058, 0.0035),
            loc=(side * 0.0205, 0.172, bore_z + 0.0065),
            sides=4, chamfer=0.0005, mat=m["persimmon"]
        ))

    # Stout under-barrel kiln lug / ejector shroud (echoing Soot Cup's ceramic front foot, Y = 0.132 .. 0.214)
    parts.append(rk.chiseled_prism(
        "sc_under_lug",
        size=(0.026, 0.078, 0.028),
        loc=(0.0, 0.172, 0.048),
        sides=6, taper=0.84, chamfer=0.004, mat=m["porcelain_soot"]
    ))
    parts.append(rk.chiseled_prism(
        "sc_under_foot",
        size=(0.028, 0.024, 0.026),
        loc=(0.0, 0.204, 0.034),
        sides=4, taper=0.78, chamfer=0.004, mat=m["persimmon"]
    ))

    # Restrained, angular flared soot-cup muzzle shroud (Y = 0.210 .. 0.246)
    # Flares gently outward & downward while staying low/flat on top (Z <= 0.094 m)!
    parts.append(_angular_muzzle_shroud(
        "sc_muzzle_shroud", y0=0.210, y1=y_muzzle, bore_z=bore_z, mat=m["porcelain_soot"]
    ))
    # Persimmon glaze lip along the lower/side rim of the muzzle cup (stays strictly below top flat!)
    for side in (-1, 1):
        parts.append(rk.chiseled_prism(
            f"sc_muzzle_glaze_{side}",
            size=(0.006, 0.012, 0.032),
            loc=(side * 0.0255, y_muzzle - 0.008, bore_z - 0.006),
            sides=4, chamfer=0.001, mat=m["persimmon"]
        ))
    # Dark octagonal bore throat + deep ember furnace glow centered strictly at bore_z = 0.0765 m
    parts.append(rk.chiseled_prism(
        "sc_muzzle_bore",
        size=(0.015, 0.010, 0.015),
        loc=(0.0, y_muzzle - 0.015, bore_z),
        sides=8, chamfer=0.001, mat=m["bore"]
    ))
    parts.append(rk.chiseled_prism(
        "sc_muzzle_ember",
        size=(0.011, 0.004, 0.011),
        loc=(0.0, y_muzzle - 0.019, bore_z),
        sides=6, chamfer=0.001, mat=m["ember"]
    ))

    # ------------------------------------------------------------------
    # 5. Low Flat Top Sight Rib + 100% Unobstructed Iron Sights
    # ------------------------------------------------------------------
    # Continuous low flat top rib from front bridge to muzzle (Z in [0.093, 0.0985])
    parts.append(rk.chiseled_prism(
        "sc_top_rib",
        size=(0.016, 0.118, 0.0055),
        loc=(0.0, 0.184, 0.09575),
        sides=4, chamfer=0.001, mat=m["iron"]
    ))
    # Crisp iron rear U-notch sight at Y = 0.044 (twin posts leaving 8 mm clear notch!)
    for side in (-1, 1):
        parts.append(rk.chiseled_prism(
            f"sc_rear_sight_{side}",
            size=(0.0045, 0.007, 0.0095),
            loc=(side * 0.0065, 0.044, 0.1025),
            sides=4, chamfer=0.0008, mat=m["iron"]
        ))
    # Crisp front blade sight at Y = 0.238 (persimmon-glazed iron blade aligned with rear notch)
    parts.append(rk.chiseled_prism(
        "sc_front_sight_base",
        size=(0.006, 0.012, 0.004),
        loc=(0.0, 0.236, 0.0995),
        sides=4, chamfer=0.0006, mat=m["iron"]
    ))
    parts.append(rk.chiseled_prism(
        "sc_front_sight_blade",
        size=(0.0028, 0.008, 0.0075),
        loc=(0.0, 0.238, 0.1035),
        sides=4, taper=0.70, chamfer=0.0004, mat=m["persimmon"]
    ))

    return parts


if __name__ == "__main__":
    rk.reset_scene()
    objs = build_body({"seed": 404})
    merged = rk.join_objects(objs, "soot_cup_body_test", ground_to_z0=False, apply_ao=True)
    st = rk.mesh_stats(merged)

    # Strict clearance check against shared cylinder window:
    # Y in [0.062, 0.114], X in [-0.035, 0.035], Z in [0.026, 0.090]
    violations = 0
    for v in merged.data.vertices:
        x, y, z = v.co.x, v.co.y, v.co.z
        if 0.062 <= y <= 0.114 and -0.035 <= x <= 0.035 and 0.026 <= z <= 0.090:
            violations += 1
    assert violations == 0, f"Cylinder clearance violated by {violations} vertices!"

    # Sightline check: nothing between Y=0.050 and Y=0.230 within |X|<=0.004 above Z=0.0995
    sight_blocks = 0
    for v in merged.data.vertices:
        x, y, z = v.co.x, v.co.y, v.co.z
        if 0.050 <= y <= 0.230 and abs(x) <= 0.004 and z > 0.0995:
            sight_blocks += 1
    assert sight_blocks == 0, f"Sightline corridor blocked by {sight_blocks} vertices!"

    print(
        f"[OK] gun_04_soot_cup.py self-test PASS: {st['tris']} tris, {st['verts']} verts, "
        f"{st['materials']} mats, 0 cylinder violations, 0 sightline obstructions."
    )
