"""Procedural Blender builder for Six Night Studies Saturn/Dreamcast/PSX Elemental FX.

Run via:
    blender --background --factory-startup --python prototypes/retro_vfx/study_themes/build.py

Generates:
    prototypes/retro_vfx/study_themes/textures/fx_01..06_*.png (128x128 Bayer-dithered NEAREST)
    prototypes/retro_vfx/study_themes/glb/fx_01..06_*.glb (strictly <= 1,500 tris, NEAREST, COLOR_0)
    prototypes/retro_vfx/study_themes/renders/study_themes_sheet.png (3x2 dark-horror Bayer-dithered sheet)
    prototypes/retro_vfx/study_themes/manifest.json
"""
import json
import math
from math import cos, pi, radians, sin, tau
import random
import struct
import sys
from pathlib import Path

import bmesh
import bpy
import numpy as np
from mathutils import Euler, Matrix, Vector

ROOT = Path(__file__).resolve().parent
PROTOTYPES_DIR = ROOT.parents[1]
RETRO_KIT_DIR = PROTOTYPES_DIR / "night_study_prototypes"
if str(RETRO_KIT_DIR) not in sys.path:
    sys.path.insert(0, str(RETRO_KIT_DIR))

import retro_kit as rk
from PIL import Image

TEX_DIR = ROOT / "textures"
GLB_DIR = ROOT / "glb"
RENDER_DIR = ROOT / "renders"
for d in (TEX_DIR, GLB_DIR, RENDER_DIR):
    d.mkdir(parents=True, exist_ok=True)


# ---------------------------------------------------------------------------
# 128x128 Bayer-Dithered Procedural Retro FX Texture Synthesis
# ---------------------------------------------------------------------------
BAYER4 = (
    np.array(
        [[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]],
        dtype=np.float32,
    )
    / 16.0
    - 0.5
)


def quantize_bayer(rgb: np.ndarray, levels: int = 18) -> np.ndarray:
    h, w, _ = rgb.shape
    dith = np.tile(BAYER4, (h // 4 + 1, w // 4 + 1))[:h, :w, None]
    step = 1.0 / float(levels)
    return np.clip(np.floor((rgb + dith * step * 0.85) * levels + 0.5) / float(levels), 0.0, 1.0)


def generate_fx_textures() -> dict[str, Path]:
    """Synthesize 6 crisp 128x128 Saturn/Dreamcast/PSX elemental FX textures."""
    res = 128
    yy, xx = np.mgrid[0:res, 0:res].astype(np.float32)
    u = xx / float(res)
    v = yy / float(res)
    paths = {}

    specs = [
        ("fx_01_caisson_brine", 101),
        ("fx_02_meridian_aurora", 102),
        ("fx_03_orchard_spore", 103),
        ("fx_04_glaze_kiln", 104),
        ("fx_05_velvet_moth", 105),
        ("fx_06_carbon_ink", 106),
    ]

    for name, seed in specs:
        rng = np.random.default_rng(seed)
        noise = rk._fbm(res, [(6, 0.5), (16, 0.3), (40, 0.2)], rng)
        streaks = rk._vertical_streaks(res, 32, 6, rng)
        cracks = rk._crack_map(res, 18, rng, width=0.05)

        if name == "fx_01_caisson_brine":
            # Pressurized cyan-salt steam streaks + brass spark flecks
            c0 = np.array([0.07, 0.16, 0.17], dtype=np.float32)
            c1 = np.array([0.42, 0.78, 0.74], dtype=np.float32)
            spark = np.array([0.92, 0.72, 0.36], dtype=np.float32)
            m = np.clip(streaks * 0.65 + noise * 0.35, 0.0, 1.0)
            rgb = c0 * (1.0 - m[..., None]) + c1 * m[..., None]
            sp = (noise > 0.74).astype(np.float32)
            rgb = rgb * (1.0 - sp[..., None]) + spark * sp[..., None]

        elif name == "fx_02_meridian_aurora":
            # Jagged cyanotype-white lightning bands + needle-red magnetic core
            c0 = np.array([0.08, 0.13, 0.26], dtype=np.float32)
            c1 = np.array([0.74, 0.88, 0.96], dtype=np.float32)
            red = np.array([0.88, 0.22, 0.24], dtype=np.float32)
            bolt = np.clip(1.0 - np.abs((u - 0.5) + 0.18 * np.sin(v * 22.0 + noise * 5.0)) * 5.5, 0.0, 1.0)
            rgb = c0 * (1.0 - bolt[..., None]) + c1 * bolt[..., None]
            r_band = np.clip(cracks * 0.9, 0.0, 1.0)
            rgb = rgb * (1.0 - r_band[..., None] * 0.7) + red * (r_band[..., None] * 0.7)

        elif name == "fx_03_orchard_spore":
            # Chartreuse pollen haze, bitter-orange sap veins, chalky enamel flecks
            c0 = np.array([0.24, 0.14, 0.20], dtype=np.float32)
            c1 = np.array([0.66, 0.64, 0.24], dtype=np.float32)
            sap = np.array([0.84, 0.42, 0.14], dtype=np.float32)
            rgb = c0 * (1.0 - noise[..., None]) + c1 * noise[..., None]
            rgb = rgb * (1.0 - cracks[..., None] * 0.8) + sap * (cracks[..., None] * 0.8)

        elif name == "fx_04_glaze_kiln":
            # White-hot kiln core fading to ember-orange & soot-cracked porcelain
            c0 = np.array([0.16, 0.08, 0.07], dtype=np.float32)
            c1 = np.array([0.92, 0.44, 0.12], dtype=np.float32)
            hot = np.array([0.98, 0.92, 0.72], dtype=np.float32)
            radial = np.clip(1.0 - np.hypot(u - 0.5, v - 0.5) * 1.65, 0.0, 1.0)
            rgb = c0 * (1.0 - radial[..., None]) + c1 * radial[..., None]
            rgb = np.where((radial + noise * 0.35)[..., None] > 0.78, hot, rgb)
            rgb *= (1.0 - cracks[..., None] * 0.65)

        elif name == "fx_05_velvet_moth":
            # Dithered dusty theatre-spotlight gold over rotten oxblood velvet ash
            c0 = np.array([0.16, 0.05, 0.08], dtype=np.float32)
            c1 = np.array([0.78, 0.68, 0.44], dtype=np.float32)
            mote = np.clip(streaks * 0.55 + (1.0 - v) * 0.45, 0.0, 1.0)
            rgb = c0 * (1.0 - mote[..., None]) + c1 * mote[..., None]
            speck = (noise > 0.72).astype(np.float32) * 0.35
            rgb = np.clip(rgb + speck[..., None], 0.0, 1.0)

        else:  # fx_06_carbon_ink
            # Lampblack soot-ink slash streaks, charred newsprint ivory, vermilion wax cracks
            c0 = np.array([0.05, 0.05, 0.06], dtype=np.float32)
            c1 = np.array([0.76, 0.72, 0.62], dtype=np.float32)
            wax = np.array([0.82, 0.16, 0.12], dtype=np.float32)
            rgb = c0 * (1.0 - streaks[..., None] * 0.75) + c1 * (streaks[..., None] * 0.75)
            rgb = rgb * (1.0 - cracks[..., None] * 0.85) + wax * (cracks[..., None] * 0.85)

        rgb = quantize_bayer(rgb, levels=16)
        out = TEX_DIR / f"{name}.png"
        Image.fromarray((rgb * 255.0).astype(np.uint8), mode="RGB").save(out)
        paths[name] = out
    return paths


def make_fx_material(tex_path: Path, name: str, emissive_strength: float = 0.85, metallic: float = 0.0) -> bpy.types.Material:
    """Create a NEAREST-filtered Blender material with vertex-color COLOR_0 multiply & optional glow."""
    img = bpy.data.images.load(str(tex_path), check_existing=True)
    img.colorspace_settings.name = "sRGB"
    try:
        img.pack()
    except Exception:
        pass

    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()

    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Metallic"].default_value = metallic
    bsdf.inputs["Roughness"].default_value = 0.82

    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = img
    tex.interpolation = "Closest"  # Exports magFilter=9728 (NEAREST) in glTF 2.0!
    tex.extension = "REPEAT"

    vcol = nt.nodes.new("ShaderNodeVertexColor")
    vcol.layer_name = "Col"

    mix = nt.nodes.new("ShaderNodeMix")
    mix.data_type = "RGBA"
    mix.blend_type = "MULTIPLY"
    mix.inputs["Factor"].default_value = 0.85

    nt.links.new(tex.outputs["Color"], mix.inputs[6])
    nt.links.new(vcol.outputs["Color"], mix.inputs[7])
    nt.links.new(mix.outputs[2], bsdf.inputs["Base Color"])

    if emissive_strength > 0.0 and "Emission Color" in bsdf.inputs:
        nt.links.new(tex.outputs["Color"], bsdf.inputs["Emission Color"])
        bsdf.inputs["Emission Strength"].default_value = emissive_strength

    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    return mat


def clean_and_bake(obj: bpy.types.Object) -> bpy.types.Object:
    """Eliminate degenerate triangles, enforce flat shading, and bake COLOR_0 Gouraud AO."""
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bmesh.ops.dissolve_degenerate(bm, dist=1e-4, edges=list(bm.edges))
    bad = [f for f in bm.faces if f.calc_area() < 1e-8]
    if bad:
        bmesh.ops.delete(bm, geom=bad, context="FACES")
    bm.to_mesh(obj.data)
    bm.free()
    obj.data.update()
    rk.bake_gouraud_ao(obj, ground_darkening=0.22, crevice_strength=0.35)
    for poly in obj.data.polygons:
        poly.use_smooth = False
    obj.data.update()
    return obj


# ---------------------------------------------------------------------------
# 6 Elemental Study FX Builders (strictly angular, ZERO smooth spheres, <= 1,500 tris)
# ---------------------------------------------------------------------------

def build_fx_01_caisson_brine_vent(texs):
    """Study 01: Pressurized brine-steam jet, rusted valve spark & bubble-shard burst."""
    m_brine = make_fx_material(texs["fx_01_caisson_brine"], "fx01_brine", emissive_strength=0.95)
    m_brass = rk.get_material("aged_brass", seed=11, name="fx01_brass")
    m_spark = rk.get_material("sickly_glow", tint=(0.95, 0.76, 0.36), seed=12, emissive_strength=1.4, name="fx01_spark")

    parts = []
    # Rusted pressure valve nozzle collar at base
    parts.append(rk.faceted_vessel("c_nozzle", [(0.0, 0.16), (0.09, 0.13), (0.16, 0.17)], sides=6, hollow_top=True, wall=0.03, mat=m_brass))
    parts.append(rk.bolt_ring("c_bolts", (0, 0, 0.13), radius=0.15, count=6, normal_axis="Z", size=0.018, mat=m_brass))

    # 3 Tiered angular 5-sided pressurized steam jet plumes shooting upward/forward
    for i, (z0, z1, r0, r1, tilt) in enumerate([(0.14, 0.62, 0.08, 0.24, 6), (0.48, 1.04, 0.14, 0.34, 10), (0.86, 1.48, 0.18, 0.42, 14)]):
        parts.append(rk.faceted_vessel(f"c_jet_{i}", [(z0, r0), ((z0 + z1) * 0.5, (r0 + r1) * 0.55), (z1, r1)], sides=5, rot=(radians(tilt), 0, radians(i * 28)), jitter=0.025, seed=10 + i, hollow_top=True, wall=0.02, mat=m_brine))

    # 8 Angular diamond-faceted brine bubble-shards bursting around the jet
    for i in range(8):
        a = tau * i / 8 + 0.25
        rad = 0.26 + (i % 3) * 0.14
        z = 0.45 + (i % 4) * 0.24
        parts.append(rk.chiseled_prism(f"c_shard_{i}", (0.09, 0.09, 0.13), (rad * cos(a), rad * sin(a), z), rot=(radians(28 * i), radians(42), a), sides=4, taper=0.35, chamfer=0.012, mat=m_brine))

    # 6 Jagged brass valve spark needles radiating from the nozzle rim
    for i in range(6):
        a = tau * i / 6
        p0 = (0.14 * cos(a), 0.14 * sin(a), 0.18)
        p1 = (0.44 * cos(a), 0.44 * sin(a), 0.38 + (i % 2) * 0.12)
        parts.append(rk.tapered_limb(f"c_spark_{i}", [p0, p1], [0.018, 0.003], sides=3, mat=m_spark))

    return clean_and_bake(rk.join_objects(parts, "fx_01_caisson_brine_vent", ground_to_z0=True, apply_ao=False))


def build_fx_02_meridian_aurora_arc(texs):
    """Study 02: Jagged magnetic needle lightning arc & iron-filing compass vortex."""
    m_arc = make_fx_material(texs["fx_02_meridian_aurora"], "fx02_aurora", emissive_strength=1.35)
    m_iron = rk.get_material("rusted_iron", tint=(0.24, 0.30, 0.38), seed=21, name="fx02_iron")
    m_red = rk.get_material("sickly_glow", tint=(0.90, 0.20, 0.22), seed=22, emissive_strength=1.4, name="fx02_red")

    parts = []
    # Split angular compass-ring vortex base (Z = 0.12)
    for sx in (-1, 1):
        arc_pts = [(sx * (0.48 * cos(radians(-65 + k * 26))), 0.48 * sin(radians(-65 + k * 26)), 0.12 + k * 0.015) for k in range(6)]
        parts.append(rk.tapered_limb(f"m_ring_{sx}", arc_pts, [0.024] * 6, sides=4, mat=m_iron))

    # 4 Razor-sharp 3-sided zig-zag aurora lightning bolts arching overhead (Z = 0.14 to 1.48)
    for b_i in range(4):
        a = tau * b_i / 4 + 0.35
        ca, sa = cos(a), sin(a)
        pts = [
            (0.42 * ca, 0.42 * sa, 0.14),
            (0.54 * ca - 0.12 * sa, 0.54 * sa + 0.12 * ca, 0.52),
            (0.28 * ca + 0.14 * sa, 0.28 * sa - 0.14 * ca, 0.92),
            (0.18 * ca - 0.08 * sa, 0.18 * sa + 0.08 * ca, 1.24),
            (0.0, 0.0, 1.48),
        ]
        parts.append(rk.tapered_limb(f"m_bolt_{b_i}", pts, [0.028, 0.036, 0.030, 0.022, 0.010], sides=3, mat=m_arc))

    # Central crimson magnetic compass needle suspended at Z = 0.78
    parts.append(rk.beveled_blade("m_needle_up", length=0.58, width=0.08, thickness=0.024, loc=(0, 0, 0.78), segments=4, mat=m_red))
    parts.append(rk.beveled_blade("m_needle_dn", length=0.52, width=0.07, thickness=0.022, loc=(0, 0, 0.78), rot=(radians(180), 0, 0), segments=4, mat=m_iron))

    # 10 Swirling iron-filing needle-shards orbiting in a spiral vortex
    for i in range(10):
        t = i / 9.0
        a = t * tau * 1.6
        r = 0.34 + 0.24 * sin(t * pi)
        z = 0.24 + t * 0.98
        parts.append(rk.chiseled_prism(f"m_filing_{i}", (0.025, 0.14, 0.025), (r * cos(a), r * sin(a), z), rot=(radians(18), 0, a), sides=3, taper=0.2, chamfer=0.0, mat=m_iron))

    return clean_and_bake(rk.join_objects(parts, "fx_02_meridian_aurora_arc", ground_to_z0=True, apply_ao=False))


def build_fx_03_orchard_dental_spore(texs):
    """Study 03: Split-husk pollen cloud cards, falling enamel shards & sap splatter."""
    m_spore = make_fx_material(texs["fx_03_orchard_spore"], "fx03_spore", emissive_strength=0.90)
    m_enamel = rk.get_material("cracked_porcelain", tint=(0.78, 0.74, 0.60), seed=31, name="fx03_enamel")
    m_sap = rk.get_material("wet_flesh", tint=(0.48, 0.16, 0.22), seed=32, name="fx03_sap")

    parts = []
    # Split-open 6-sided citrus spore-husk crater at base (Z = 0..0.32)
    parts.append(rk.faceted_vessel("o_crater", [(0.0, 0.32), (0.16, 0.38), (0.30, 0.28)], sides=6, jitter=0.025, seed=3, hollow_top=True, wall=0.04, mat=m_spore))

    # 6 Crossed angular hexagonal pollen cloud cards rising in a swirling plume (Z = 0.30..1.35)
    cloud_poly = [(-0.22, 0.0), (-0.14, 0.26), (0.08, 0.34), (0.26, 0.18), (0.20, -0.08), (-0.06, -0.14)]
    for i in range(6):
        a = tau * i / 6
        z = 0.42 + i * 0.15
        parts.append(rk.craggy_extrude(f"o_cloud_{i}", cloud_poly, depth=0.020, loc=(0.14 * cos(a), 0.14 * sin(a), z), rot=(radians(14), radians(-12), a), taper_front=0.88, jitter=0.015, seed=20 + i, mat=m_spore))

    # 10 Falling chiseled 4-sided enamel molar-tooth shards tumbling around the plume
    for i in range(10):
        a = tau * i / 10 + 0.2
        r = 0.32 + (i % 3) * 0.12
        z = 0.22 + (i % 5) * 0.22
        parts.append(rk.faceted_vessel(f"o_tooth_{i}", [(-0.045, 0.015), (-0.008, 0.036), (0.030, 0.046), (0.048, 0.028)], sides=4, loc=(r * cos(a), r * sin(a), z), rot=(radians(35 * i), radians(22 * i), a), jitter=0.005, seed=30 + i, mat=m_enamel))

    # 6 Jagged plum-sap splatter blades bursting radially from the husk rim
    for i in range(6):
        a = tau * i / 6 + 0.5
        p0 = (0.22 * cos(a), 0.22 * sin(a), 0.26)
        p1 = (0.58 * cos(a), 0.58 * sin(a), 0.56 + (i % 2) * 0.18)
        parts.append(rk.tapered_limb(f"o_sap_{i}", [p0, p1], [0.032, 0.005], sides=3, mat=m_sap))

    return clean_and_bake(rk.join_objects(parts, "fx_03_orchard_dental_spore", ground_to_z0=True, apply_ao=False))


def build_fx_04_glaze_kiln_shatter(texs):
    """Study 04: White-hot kiln ember burst & cracked porcelain shard eruption."""
    m_kiln = make_fx_material(texs["fx_04_glaze_kiln"], "fx04_kiln", emissive_strength=1.45)
    m_porc = rk.get_material("cracked_porcelain", tint=(0.76, 0.72, 0.64), seed=41, name="fx04_porcelain")

    parts = []
    # Jagged white-hot kiln ember star-core at center (Z = 0.55)
    parts.append(rk.chiseled_prism("g_core", (0.32, 0.32, 0.38), (0, 0, 0.52), sides=6, chamfer=0.04, jitter=0.02, seed=4, mat=m_kiln))
    for i in range(8):
        a = tau * i / 8
        elev = radians(18 + (i % 3) * 24)
        p0 = (0, 0, 0.52)
        p1 = (0.68 * cos(elev) * cos(a), 0.68 * cos(elev) * sin(a), 0.52 + 0.68 * sin(elev))
        parts.append(rk.tapered_limb(f"g_spike_{i}", [p0, p1], [0.045, 0.006], sides=4, mat=m_kiln))

    # 10 Erupting curved angular cracked-porcelain kiln shard plates blasting outward
    for i in range(10):
        a = tau * i / 10 + 0.18
        r = 0.42 + (i % 3) * 0.16
        z = 0.18 + (i % 4) * 0.26
        parts.append(rk.angular_armor_plate(f"g_shard_{i}", width=0.22, height=0.26, thickness=0.022, loc=(r * cos(a), r * sin(a), z), rot=(radians(28 * i), radians(42), a), bend_angle=0.85, ridge=0.02, panels=3, mat=m_porc))

    return clean_and_bake(rk.join_objects(parts, "fx_04_glaze_kiln_shatter", ground_to_z0=True, apply_ao=False))


def build_fx_05_velvet_stage_moth(texs):
    """Study 05: Dithered dusty theatre-spotlight cone, tattered velvet ash & angular moth-wing burst."""
    m_spot = make_fx_material(texs["fx_05_velvet_moth"], "fx05_spot", emissive_strength=1.05)
    m_velvet = rk.get_material("rotten_velvet", tint=(0.36, 0.10, 0.14), seed=51, name="fx05_velvet")
    m_gold = rk.get_material("aged_brass", seed=52, name="fx05_brass")

    parts = []
    # Top theatre lamp housing collar (Z = 1.48..1.66)
    parts.append(rk.faceted_vessel("v_lamp", [(1.46, 0.18), (1.64, 0.11)], sides=6, mat=m_gold))
    # 6-Sided faceted volumetric-style dusty theatre spotlight cone descending to Z = 0.02
    parts.append(rk.faceted_vessel("v_cone", [(0.02, 0.56), (0.76, 0.34), (1.46, 0.15)], sides=6, hollow_top=True, wall=0.018, mat=m_spot))

    # 3 Tattered oxblood velvet ash-ribbons spiraling downward around the light shaft
    for i in range(3):
        a = tau * i / 3
        parts.append(rk.jagged_drapery(f"v_ribbon_{i}", width=0.28, height=0.82, segments_x=4, segments_y=4, loc=(0.36 * cos(a), 0.36 * sin(a), 1.18 - i * 0.12), rot=(radians(12), 0, a), tatters=0.18, fold_depth=0.035, seed=50 + i, mat=m_velvet))

    # 8 Sharp angular moth-wing silhouettes bursting out of the spotlight beam
    wing_poly = [(0.0, 0.0), (0.12, 0.10), (0.18, 0.02), (0.10, -0.09), (0.0, -0.04), (-0.10, -0.09), (-0.18, 0.02), (-0.12, 0.10)]
    for i in range(8):
        a = tau * i / 8 + 0.3
        r = 0.34 + (i % 3) * 0.16
        z = 0.36 + (i % 4) * 0.24
        parts.append(rk.craggy_extrude(f"v_moth_{i}", wing_poly, depth=0.012, loc=(r * cos(a), r * sin(a), z), rot=(radians(32), radians(18 * (1 if i % 2 else -1)), a), taper_front=0.92, mat=m_spot if i % 2 == 0 else m_velvet))

    return clean_and_bake(rk.join_objects(parts, "fx_05_velvet_stage_moth", ground_to_z0=True, apply_ao=False))


def build_fx_06_carbon_ink_duplication(texs):
    """Study 06: Soot-ink slash smear, fluttering charred carbon-paper slips & wax-seal fracture."""
    m_ink = make_fx_material(texs["fx_06_carbon_ink"], "fx06_ink", emissive_strength=0.65)
    m_paper = rk.get_material("stitched_linen", tint=(0.68, 0.64, 0.54), seed=61, name="fx06_paper")
    m_wax = rk.get_material("sickly_glow", tint=(0.86, 0.18, 0.14), seed=62, emissive_strength=1.25, name="fx06_wax")

    parts = []
    # Sweeping jagged soot-ink crescent slash arc (Z = 0.35..1.25)
    arc_pts = []
    arc_rads = []
    for i in range(9):
        t = i / 8.0
        a = radians(-105 + t * 210)
        arc_pts.append((0.58 * cos(a), 0.18 * sin(a * 1.5), 0.78 + 0.52 * sin(a)))
        arc_rads.append((0.022, 0.095 * sin(t * pi) + 0.015))
    parts.append(rk.tapered_limb("k_slash", arc_pts, arc_rads, sides=4, jitter=0.018, seed=6, mat=m_ink))

    # 8 Fluttering charred carbon-paper slips drifting off the slash wake
    for i in range(8):
        a = tau * i / 8 + 0.25
        r = 0.28 + (i % 3) * 0.18
        z = 0.26 + (i % 4) * 0.24
        parts.append(rk.jagged_drapery(f"k_slip_{i}", width=0.22, height=0.28, segments_x=3, segments_y=3, loc=(r * cos(a), r * sin(a), z), rot=(radians(24 * i), radians(32), a), tatters=0.05, fold_depth=0.028, thickness=0.008, seed=60 + i, mat=m_paper if i % 2 == 0 else m_ink))

    # Fractured vermilion wax-seal shard burst at the impact center (Z = 0.68)
    for i in range(6):
        a = tau * i / 6
        parts.append(rk.chiseled_prism(f"k_wax_{i}", (0.11, 0.032, 0.12), (0.16 * cos(a), -0.06 + 0.12 * sin(a), 0.68 + 0.14 * sin(a * 2)), rot=(radians(18 * i), radians(25), a), sides=5, chamfer=0.008, mat=m_wax))

    return clean_and_bake(rk.join_objects(parts, "fx_06_carbon_ink_duplication", ground_to_z0=True, apply_ao=False))


FX_SPECS = [
    dict(
        id="fx_01_caisson_brine_vent",
        study_id="01_the_ninth_caisson",
        name="Caisson Brine Vent",
        texture="textures/fx_01_caisson_brine.png",
        builder=build_fx_01_caisson_brine_vent,
        az=32, el=16, dist=2.35,
        description="Pressurized 5-sided cyan-salt brine-steam jet, brass valve spark needles, and diamond bubble-shard burst.",
    ),
    dict(
        id="fx_02_meridian_aurora_arc",
        study_id="02_meridian_of_needles",
        name="Meridian Aurora Arc",
        texture="textures/fx_02_meridian_aurora.png",
        builder=build_fx_02_meridian_aurora_arc,
        az=34, el=16, dist=2.35,
        description="Jagged 3-sided cyanotype magnetic-needle lightning arcs, crimson compass needle, and iron-filing vortex.",
    ),
    dict(
        id="fx_03_orchard_dental_spore",
        study_id="03_orchard_of_the_second_mouth",
        name="Orchard Dental Spore",
        texture="textures/fx_03_orchard_spore.png",
        builder=build_fx_03_orchard_dental_spore,
        az=30, el=18, dist=2.35,
        description="Split citrus spore-husk crater emitting crossed chartreuse pollen cloud cards, tumbling enamel molar shards, and plum sap spikes.",
    ),
    dict(
        id="fx_04_glaze_kiln_shatter",
        study_id="04_the_glaze_debt",
        name="Glaze Kiln Shatter",
        texture="textures/fx_04_glaze_kiln.png",
        builder=build_fx_04_glaze_kiln_shatter,
        az=28, el=18, dist=2.35,
        description="White-hot kiln ember star-core erupting through ten curved angular cracked-porcelain shard plates.",
    ),
    dict(
        id="fx_05_velvet_stage_moth",
        study_id="05_the_velvet_sleep",
        name="Velvet Stage Moth",
        texture="textures/fx_05_velvet_moth.png",
        builder=build_fx_05_velvet_stage_moth,
        az=30, el=14, dist=2.35,
        description="Dithered 6-sided dusty theatre-spotlight cone, tattered oxblood velvet ash-ribbons, and angular moth-wing burst.",
    ),
    dict(
        id="fx_06_carbon_ink_duplication",
        study_id="06_the_carbon_parish",
        name="Carbon Ink Duplication",
        texture="textures/fx_06_carbon_ink.png",
        builder=build_fx_06_carbon_ink_duplication,
        az=26, el=16, dist=2.35,
        description="Sweeping jagged soot-ink crescent slash smear, fluttering charred carbon-paper slips, and fractured vermilion wax-seal shards.",
    ),
]


def count_glb_triangles(glb_path: Path) -> int:
    data = glb_path.read_bytes()
    jlen, _ = struct.unpack_from("<II", data, 12)
    gltf = json.loads(data[20 : 20 + jlen].decode("utf-8"))
    accessors = gltf.get("accessors", [])
    tris = 0
    for mesh in gltf.get("meshes", []):
        for prim in mesh.get("primitives", []):
            if prim.get("mode", 4) != 4:
                continue
            if "indices" in prim:
                tris += accessors[prim["indices"]]["count"] // 3
            else:
                tris += accessors[prim["attributes"]["POSITION"]]["count"] // 3
    return tris


def main():
    import shutil
    tmp_cache = ROOT / "_tmp_render_cache"
    tmp_cache.mkdir(parents=True, exist_ok=True)
    rk._TEX_CACHE_DIR = tmp_cache
    texs = generate_fx_textures()
    manifest_items = []
    cells = []

    for spec in FX_SPECS:
        rk.reset_scene()
        obj = spec["builder"](texs)
        glb_path = GLB_DIR / f"{spec['id']}.glb"
        info = rk.export_glb(obj, glb_path)
        tris = count_glb_triangles(glb_path)
        assert 0 < tris <= 1500, f"{spec['id']} exceeds 1,500-tri FX cap: {tris}"
        print(f"[OK] {spec['id']:32s} ({spec['study_id']:30s}) tris={tris:4d} size={info['size_kb']:5.1f} KB")

        thumb = rk.render_retro_single(
            obj,
            azimuth_deg=spec["az"],
            elev_deg=spec["el"],
            dist_mult=spec["dist"],
            res=(440, 440),
            dither=True,
        )
        cells.append((f"{spec['name']} ({spec['study_id'][:2]})", f"{tris} TRIS | 128px NEAREST | {info['size_kb']} KB", thumb))

        manifest_items.append(
            dict(
                id=spec["id"],
                study_id=spec["study_id"],
                name=spec["name"],
                category="study_theme_fx",
                glb=f"glb/{spec['id']}.glb",
                texture=spec["texture"],
                triangles=tris,
                max_triangles=1500,
                description=spec["description"],
            )
        )

    rk.compose_retro_grid(
        cells,
        RENDER_DIR / "study_themes_sheet.png",
        title="SIX NIGHT STUDIES ELEMENTAL FX - SATURN / DREAMCAST / PSX",
        cols=3,
    )

    manifest = dict(
        pack_id="study_themes",
        title="Six Night Studies Elemental FX",
        max_triangles=1500,
        module="study_themes.mjs",
        exports=["STUDY_FX_IDS", "STUDY_FX_CATALOG", "createStudyFX", "updateStudyFX", "triggerStudyBurst"],
        preview_sheet="renders/study_themes_sheet.png",
        effects=manifest_items,
    )
    (ROOT / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    shutil.rmtree(tmp_cache, ignore_errors=True)
    print(f"\nDONE! Wrote {ROOT / 'manifest.json'} + 6 GLBs + 6 textures + preview sheet.")


if __name__ == "__main__":
    main()
