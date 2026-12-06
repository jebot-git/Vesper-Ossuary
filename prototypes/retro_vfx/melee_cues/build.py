"""build.py — Saturn / Dreamcast / PSX Directional Melee Cues & Weapon Trails.

Generates:
  - 6 crisp 64x64 / 128x128 NEAREST procedural retro FX textures in textures/
  - 6 angular faceted low-poly GLBs (<= 1,500 tris each, NEAREST magFilter=9728, COLOR_0) in glb/
  - manifest.json mapping every FX to effects/combat.json, native/melee_cue.hpp, and native/combat_fx.hpp
  - Dark-horror Bayer-dithered 6-panel preview sheet in renders/melee_cues_sheet.png

Run via:
  blender --background --factory-startup --python prototypes/retro_vfx/melee_cues/build.py
"""

from __future__ import annotations

import json
import math
import os
import struct
import sys
from pathlib import Path

import bmesh
import bpy
import numpy as np
from mathutils import Euler, Matrix, Vector

try:
    from PIL import Image, ImageDraw, PngImagePlugin  # noqa: F401
except ModuleNotFoundError:
    import glob as _glob

    for _sp in sorted(_glob.glob(os.path.expanduser("~/.config/blender/*/extensions/.local/lib/python*/site-packages")), reverse=True):
        if _sp not in sys.path:
            sys.path.append(_sp)
    from PIL import Image, ImageDraw, PngImagePlugin  # noqa: F401

HERE = Path(__file__).resolve().parent
GLB_DIR = HERE / "glb"
TEX_DIR = HERE / "textures"
RENDERS_DIR = HERE / "renders"

# Exact Vesper Ossuary palette anchors from native/melee_cue.hpp & native/combat_fx.hpp
AMBER = np.array([0.82, 0.58, 0.28], dtype=np.float32)       # amber (.65,.51,.32) lifted for emissive core
AMBER_HOT = np.array([0.98, 0.84, 0.54], dtype=np.float32)
OXBLOOD = np.array([0.48, 0.14, 0.10], dtype=np.float32)
ICE = np.array([0.68, 0.82, 0.78], dtype=np.float32)         # ice (.65,.66,.62) lifted for crisp Saturn readability
ICE_HOT = np.array([0.92, 0.96, 0.92], dtype=np.float32)
WHITE = np.array([0.90, 0.85, 0.74], dtype=np.float32)       # white (.85,.80,.69)
LEAD_DARK = np.array([0.07, 0.045, 0.095], dtype=np.float32) # leaded backing (.055,.030,.075)
LEAD_EDGE = np.array([0.24, 0.21, 0.26], dtype=np.float32)


def _bayer4(h: int, w: int) -> np.ndarray:
    b = (
        np.array(
            [
                [0, 8, 2, 10],
                [12, 4, 14, 6],
                [3, 11, 1, 9],
                [15, 7, 13, 5],
            ],
            dtype=np.float32,
        )
        / 16.0
        - 0.5
    )
    return np.tile(b, (h // 4 + 1, w // 4 + 1))[:h, :w]


def _quantize_5bit(rgb: np.ndarray, levels: int = 24) -> np.ndarray:
    h, w, _ = rgb.shape
    d = _bayer4(h, w)[..., None] / float(levels)
    return np.clip(np.floor((rgb + d * 0.75) * levels + 0.5) / float(levels), 0.0, 1.0)


def _save_png(arr: np.ndarray, path: Path) -> Path:
    path.parent.mkdir(parents=True, exist_ok=True)
    img = Image.fromarray((np.clip(arr, 0.0, 1.0) * 255.0).astype(np.uint8), mode="RGB")
    img.save(path, format="PNG")
    return path


def generate_textures() -> dict[str, Path]:
    """Synthesize 6 crisp 64x64 / 128x128 NEAREST retro VFX textures."""
    TEX_DIR.mkdir(parents=True, exist_ok=True)
    rng = np.random.default_rng(100)
    out: dict[str, Path] = {}

    # 1. fx_amber_rail_128.png — Leaded gothic amber guard rail / closing bracket energy
    res = 128
    yy, xx = np.mgrid[0:res, 0:res].astype(np.float32) / float(res)
    center_band = np.clip(1.0 - np.abs(yy - 0.5) * 2.4, 0.0, 1.0)
    chevron = 0.5 + 0.5 * np.sin((xx * 6.0 + np.abs(yy - 0.5) * 4.0) * 2.0 * math.pi)
    noise = rng.random((res, res), dtype=np.float32) * 0.12
    # Lead gothic framing border along top & bottom edges (subtle, keeps bright amber center wide)
    border = ((yy < 0.06) | (yy > 0.94)).astype(np.float32)
    core = np.clip(center_band * (0.65 + 0.35 * chevron) + noise - 0.05, 0.0, 1.0)
    rgb = AMBER * (0.35 + 0.65 * core[..., None]) + AMBER_HOT * (np.clip(core - 0.58, 0.0, 1.0) * 1.4)[..., None]
    rgb = rgb * (1.0 - border[..., None]) + LEAD_DARK * border[..., None]
    out["amber_rail"] = _save_png(_quantize_5bit(rgb, 20), TEX_DIR / "fx_amber_rail_128.png")

    # 2. fx_ice_cut_128.png — Signed directional ice-silver slash & thrust energy with chevron bands
    chevron_dir = 0.5 + 0.5 * np.sin((xx * 8.0 - np.abs(yy - 0.5) * 5.0) * 2.0 * math.pi)
    spine = np.clip(1.0 - np.abs(yy - 0.5) * 2.2, 0.0, 1.0) ** 1.3
    scan = 0.86 + 0.14 * ((np.floor(yy * res) % 2) == 0).astype(np.float32)
    lead_trim = ((yy < 0.09) | (yy > 0.91)).astype(np.float32)
    energy = np.clip(spine * (0.55 + 0.45 * chevron_dir) * scan, 0.0, 1.0)
    rgb = LEAD_DARK * (1.0 - energy[..., None]) + ICE * energy[..., None]
    rgb += ICE_HOT * (np.clip(energy - 0.62, 0.0, 1.0) * 1.5)[..., None]
    rgb = rgb * (1.0 - lead_trim[..., None]) + LEAD_EDGE * lead_trim[..., None]
    out["ice_cut"] = _save_png(_quantize_5bit(rgb, 20), TEX_DIR / "fx_ice_cut_128.png")

    # 3. fx_dodge_shear_128.png — Paired angular wind-shear amber/bone directional stripes
    shear = np.clip(np.sin((xx * 7.0 - yy * 2.5) * 2.0 * math.pi) * 0.5 + 0.5, 0.0, 1.0)
    taper = np.clip(1.0 - np.abs(yy - 0.5) * 2.0, 0.0, 1.0)
    step = (shear > (0.35 + 0.35 * _bayer4(res, res))).astype(np.float32)
    rgb = LEAD_DARK * 0.8 + AMBER * (taper * (0.45 + 0.55 * step))[..., None]
    rgb += WHITE * (np.clip(taper - 0.55, 0.0, 1.0) * step * 0.9)[..., None]
    out["dodge_shear"] = _save_png(_quantize_5bit(rgb, 18), TEX_DIR / "fx_dodge_shear_128.png")

    # 4. fx_edge_trail_128.png — Angular weapon-swing trail strip (hot amber leading edge -> oxblood dither tail)
    lead_edge = np.clip(1.0 - yy * 1.8, 0.0, 1.0)
    streaks = 0.5 + 0.5 * np.sin((yy * 18.0 + rng.random((res, 1), dtype=np.float32) * 0.4) * math.pi)
    fade_x = np.clip(xx * 1.25, 0.0, 1.0) ** 0.75
    tail_dith = (fade_x * (1.0 - yy * 0.65) > (0.28 + 0.45 * _bayer4(res, res))).astype(np.float32)
    rgb = LEAD_DARK * (1.0 - tail_dith[..., None])
    trail_col = OXBLOOD * (1.0 - lead_edge[..., None]) + AMBER * lead_edge[..., None]
    trail_col += AMBER_HOT * (np.clip(lead_edge - 0.60, 0.0, 1.0) * 1.6)[..., None]
    rgb += trail_col * tail_dith[..., None] * (0.72 + 0.28 * streaks[..., None])
    out["edge_trail"] = _save_png(_quantize_5bit(rgb, 20), TEX_DIR / "fx_edge_trail_128.png")

    # 5. fx_parry_fan_128.png — Ice-white crystalline deflection fan with radial fracture streaks
    dx = (xx - 0.5) * 2.0
    dy = yy
    ang = np.arctan2(dy, dx)
    rad = np.sqrt(dx * dx + dy * dy)
    rays = np.clip(0.5 + 0.5 * np.cos(ang * 14.0), 0.0, 1.0) ** 2.0
    ring = np.clip(1.0 - np.abs(rad - 0.65) * 2.6, 0.0, 1.0)
    core_flash = np.clip(1.0 - rad * 1.25, 0.0, 1.0)
    intensity = np.clip(core_flash * 0.95 + rays * 0.65 + ring * 0.55, 0.0, 1.0)
    rgb = LEAD_DARK * (1.0 - intensity[..., None]) + ICE * intensity[..., None]
    rgb += ICE_HOT * (np.clip(intensity - 0.55, 0.0, 1.0) * 1.6)[..., None]
    out["parry_fan"] = _save_png(_quantize_5bit(rgb, 20), TEX_DIR / "fx_parry_fan_128.png")

    # 6. fx_leaded_iron_64.png — Dark leaded gothic backing iron (keeps cues readable on lit masonry)
    res64 = 64
    g = rng.random((res64, res64), dtype=np.float32)
    yy64, xx64 = np.mgrid[0:res64, 0:res64].astype(np.float32) / float(res64)
    seam = ((np.abs(xx64 - 0.5) < 0.03) | (np.abs(yy64 - 0.5) < 0.03)).astype(np.float32)
    rgb64 = LEAD_DARK * (0.7 + 0.6 * g[..., None]) + LEAD_EDGE * (0.28 * g[..., None] + 0.25 * seam[..., None])
    out["leaded_iron"] = _save_png(_quantize_5bit(rgb64, 16), TEX_DIR / "fx_leaded_iron_64.png")

    return out


# ---------------------------------------------------------------------------
# Blender scene & retro NEAREST material setup
# ---------------------------------------------------------------------------
_MATS: dict[str, bpy.types.Material] = {}


def reset_scene() -> None:
    _MATS.clear()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.view_settings.view_transform = "Standard"
    scene.view_settings.exposure = 0.25
    world = bpy.data.worlds.new("VFXWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.016, 0.020, 0.024, 1.0)
        bg.inputs["Strength"].default_value = 0.65


def make_fx_material(
    name: str,
    tex_path: Path,
    emission_strength: float = 1.6,
    roughness: float = 0.82,
    metallic: float = 0.15,
) -> bpy.types.Material:
    if name in _MATS and _MATS[name].name in bpy.data.materials:
        return _MATS[name]

    img = bpy.data.images.load(str(tex_path), check_existing=True)
    img.colorspace_settings.name = "sRGB"
    try:
        img.pack()
    except Exception:
        pass

    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()

    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Roughness"].default_value = roughness
    bsdf.inputs["Metallic"].default_value = metallic
    if "Specular IOR Level" in bsdf.inputs:
        bsdf.inputs["Specular IOR Level"].default_value = 0.2

    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = img
    tex.interpolation = "Closest"  # Exports GL_NEAREST (magFilter=9728) in glTF!
    tex.extension = "REPEAT"

    vcol = nt.nodes.new("ShaderNodeVertexColor")
    vcol.layer_name = "Col"

    mix = nt.nodes.new("ShaderNodeMix")
    mix.data_type = "RGBA"
    mix.blend_type = "MULTIPLY"
    mix.inputs["Factor"].default_value = 0.90

    nt.links.new(tex.outputs["Color"], mix.inputs[6])
    nt.links.new(vcol.outputs["Color"], mix.inputs[7])
    nt.links.new(mix.outputs[2], bsdf.inputs["Base Color"])

    if emission_strength > 0.0 and "Emission Color" in bsdf.inputs:
        nt.links.new(mix.outputs[2], bsdf.inputs["Emission Color"])
        bsdf.inputs["Emission Strength"].default_value = emission_strength

    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    _MATS[name] = mat
    return mat


# ---------------------------------------------------------------------------
# Angular faceted FX mesh primitives (ZERO spheres, ZERO smooth shading)
# ---------------------------------------------------------------------------
def _finish_mesh(
    bm: bmesh.types.BMesh,
    name: str,
    mat: bpy.types.Material,
    uv_mode: str = "box",
    uv_scale: float = 2.0,
    vcol_fn=None,
) -> bpy.types.Object:
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.faces.ensure_lookup_table()
    bm.verts.ensure_lookup_table()

    uv_layer = bm.loops.layers.uv.verify()
    col_layer = bm.loops.layers.color.get("Col") or bm.loops.layers.color.new("Col")

    # Compute bounds for normalized UV / Gouraud coloring
    xs = [v.co.x for v in bm.verts]
    ys = [v.co.y for v in bm.verts]
    zs = [v.co.z for v in bm.verts]
    mn = Vector((min(xs), min(ys), min(zs)))
    mx = Vector((max(xs), max(ys), max(zs)))
    span = Vector((max(mx.x - mn.x, 1e-4), max(mx.y - mn.y, 1e-4), max(mx.z - mn.z, 1e-4)))

    for f in bm.faces:
        f.smooth = False
        n = f.normal
        ax, ay, az = abs(n.x), abs(n.y), abs(n.z)
        # Subtle facet-normal Gouraud lighting baked into vertex color
        facet_shade = 0.78 + 0.22 * max(0.0, n.dot(Vector((0.35, -0.65, 0.67)).normalized()))
        for loop in f.loops:
            co = loop.vert.co
            if uv_mode == "xz":
                u = (co.x - mn.x) / span.x
                v = (co.z - mn.z) / span.z
            elif uv_mode == "xy":
                u = (co.x - mn.x) / span.x
                v = (co.y - mn.y) / span.y
            elif uv_mode == "keep":
                u, v = loop[uv_layer].uv
            else:
                if az >= ax and az >= ay:
                    u, v = co.x * uv_scale, co.y * uv_scale
                elif ax >= ay and ax >= az:
                    u, v = co.y * uv_scale, co.z * uv_scale
                else:
                    u, v = co.x * uv_scale, co.z * uv_scale
            if uv_mode != "keep":
                loop[uv_layer].uv = (u, v)

            if vcol_fn is not None:
                c = vcol_fn(co, n, mn, span)
                loop[col_layer] = (c[0] * facet_shade, c[1] * facet_shade, c[2] * facet_shade, 1.0)
            else:
                loop[col_layer] = (facet_shade, facet_shade, facet_shade, 1.0)

    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    mesh.materials.append(mat)
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    return obj


def add_faceted_beam(bm: bmesh.types.BMesh, a: Vector, b: Vector, rx: float, ry: float, sides: int = 4) -> None:
    """Add an angular 4-6 sided beam from a to b directly into bm."""
    d = b - a
    if d.length < 1e-5:
        return
    t = d.normalized()
    ref = Vector((0, 0, 1)) if abs(t.z) < 0.92 else Vector((1, 0, 0))
    u = t.cross(ref).normalized()
    v = u.cross(t).normalized()
    r0, r1 = [], []
    for i in range(sides):
        ang = math.pi / sides + 2.0 * math.pi * i / sides
        off = u * (math.cos(ang) * rx) + v * (math.sin(ang) * ry)
        r0.append(bm.verts.new(a + off))
        r1.append(bm.verts.new(b + off))
    for i in range(sides):
        ni = (i + 1) % sides
        bm.faces.new((r0[i], r0[ni], r1[ni], r1[i]))
    bm.faces.new(list(reversed(r0)))
    bm.faces.new(r1)


def add_lancet_diamond(
    bm: bmesh.types.BMesh,
    base: Vector,
    axis_len: Vector,
    half_width: Vector,
    depth_vec: Vector,
) -> None:
    """Chiseled 3D gothic leaded-glass lancet (matching melee_cue.hpp::lancet)."""
    p_base = base
    p_tip = base + axis_len
    p_sh_l = base + axis_len * 0.34 - half_width
    p_sh_r = base + axis_len * 0.34 + half_width
    p_ridge_f = base + axis_len * 0.40 + depth_vec
    p_ridge_b = base + axis_len * 0.40 - depth_vec

    vb = bm.verts.new(p_base)
    vt = bm.verts.new(p_tip)
    vl = bm.verts.new(p_sh_l)
    vr = bm.verts.new(p_sh_r)
    vf = bm.verts.new(p_ridge_f)
    vk = bm.verts.new(p_ridge_b)

    # Front 4 facets
    bm.faces.new((vb, vl, vf))
    bm.faces.new((vl, vt, vf))
    bm.faces.new((vb, vf, vr))
    bm.faces.new((vf, vt, vr))
    # Back 4 facets
    bm.faces.new((vb, vk, vl))
    bm.faces.new((vl, vk, vt))
    bm.faces.new((vb, vr, vk))
    bm.faces.new((vk, vr, vt))


def join_fx_parts(parts: list[bpy.types.Object], name: str) -> bpy.types.Object:
    bpy.ops.object.select_all(action="DESELECT")
    for p in parts:
        p.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    if len(parts) > 1:
        bpy.ops.object.join()
    obj = bpy.context.view_layer.objects.active
    obj.name = name
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    for poly in obj.data.polygons:
        poly.use_smooth = False
    obj.data.update()
    return obj


# ---------------------------------------------------------------------------
# 6 Melee Cue & Trail Builders (Blender Z-up -> glTF Y-up)
# ---------------------------------------------------------------------------
def build_cue_block_rail(mats: dict[str, bpy.types.Material]) -> bpy.types.Object:
    """1. cue_block_rail.glb — Closing faceted guard brackets along guardAxis (X) + beat pips."""
    bm_glow = bmesh.new()
    bm_lead = bmesh.new()

    # Main central guard rail (-0.22..+0.22 along X, matching melee_cue.hpp::guard)
    add_faceted_beam(bm_glow, Vector((-0.22, 0.0, 0.0)), Vector((0.22, 0.0, 0.0)), 0.017, 0.015, sides=6)
    # Dark leaded backing spine slightly behind (+Y) for contrast against bright stone
    add_faceted_beam(bm_lead, Vector((-0.245, 0.012, 0.0)), Vector((0.245, 0.012, 0.0)), 0.025, 0.008, sides=4)

    for sign in (-1.0, 1.0):
        # End jamb cap bars along Z
        end_x = sign * 0.22
        add_faceted_beam(bm_lead, Vector((end_x, 0.006, -0.056)), Vector((end_x, 0.006, 0.056)), 0.014, 0.012, sides=4)
        # Outer gothic lancet finials pointing outward along guardAxis
        add_lancet_diamond(
            bm_glow,
            base=Vector((end_x, 0.0, 0.0)),
            axis_len=Vector((sign * 0.072, 0.0, 0.0)),
            half_width=Vector((0.0, 0.0, 0.036)),
            depth_vec=Vector((0.0, -0.016, 0.0)),
        )
        # Closing faceted guard brackets above/below rail (sliding inward on beat)
        bz = sign * 0.115
        add_lancet_diamond(
            bm_glow,
            base=Vector((0.0, -0.006, bz + sign * 0.055)),
            axis_len=Vector((0.0, 0.0, -sign * 0.082)),
            half_width=Vector((0.052, 0.0, 0.0)),
            depth_vec=Vector((0.0, -0.018, 0.0)),
        )
        # Bracket corner wings framing the closing corridor
        for wx in (-0.135, 0.135):
            add_faceted_beam(
                bm_lead,
                Vector((wx, 0.0, bz + sign * 0.028)),
                Vector((wx + (-0.055 if wx > 0 else 0.055), 0.0, bz)),
                0.010,
                0.010,
                sides=4,
            )

    # 3 overhead beat-accent lancet pips (matching melee_cue.hpp::beatAccent)
    for i in range(3):
        px = (i - 1) * 0.062
        sc = 0.036 if i == 1 else 0.026
        add_lancet_diamond(
            bm_glow,
            base=Vector((px, -0.005, 0.24 - sc)),
            axis_len=Vector((0.0, 0.0, sc * 2.1)),
            half_width=Vector((sc * 0.52, 0.0, 0.0)),
            depth_vec=Vector((0.0, -0.012, 0.0)),
        )

    o_glow = _finish_mesh(bm_glow, "block_rail_glow", mats["amber_rail"], uv_mode="xz")
    # Remap V into [0.18, 0.82] so main rail, brackets, and all 3 beat pips stay in the hot amber core
    for poly in o_glow.data.polygons:
        for li in poly.loop_indices:
            uv = o_glow.data.uv_layers.active.data[li].uv
            uv.y = 0.22 + 0.56 * uv.y
    o_lead = _finish_mesh(bm_lead, "block_rail_lead", mats["leaded_iron"], uv_mode="box", uv_scale=4.0)
    return join_fx_parts([o_glow, o_lead], "cue_block_rail")


def build_cue_dodge_arrows(mats: dict[str, bpy.types.Material]) -> bpy.types.Object:
    """2. cue_dodge_arrows.glb — Paired angular lateral wind-shear dodge arrows + center pin."""
    bm_glow = bmesh.new()
    bm_lead = bmesh.new()

    for sign in (-1.0, 1.0):
        # Vertical jamb post at +-0.125 m (matching melee_cue.hpp::evade)
        jx = sign * 0.125
        add_faceted_beam(bm_lead, Vector((jx, 0.008, -0.068)), Vector((jx, 0.008, 0.068)), 0.010, 0.010, sides=4)

        # Primary swept wind-shear chevron arrow pointing outward (+X / -X)
        base_x = sign * 0.145
        tip_x = sign * 0.32
        add_lancet_diamond(
            bm_glow,
            base=Vector((base_x, 0.0, 0.0)),
            axis_len=Vector((tip_x - base_x, 0.0, 0.0)),
            half_width=Vector((0.0, 0.0, 0.072)),
            depth_vec=Vector((0.0, -0.020, 0.0)),
        )
        # Secondary trailing wind-shear chevron fin behind it
        add_faceted_beam(
            bm_glow,
            Vector((sign * 0.14, -0.004, 0.088)),
            Vector((sign * 0.245, -0.004, 0.022)),
            0.011,
            0.010,
            sides=4,
        )
        add_faceted_beam(
            bm_glow,
            Vector((sign * 0.14, -0.004, -0.088)),
            Vector((sign * 0.245, -0.004, -0.022)),
            0.011,
            0.010,
            sides=4,
        )
        # Leaded backing struts on the wings
        add_faceted_beam(
            bm_lead,
            Vector((sign * 0.13, 0.010, 0.098)),
            Vector((sign * 0.27, 0.010, 0.0)),
            0.008,
            0.008,
            sides=4,
        )
        add_faceted_beam(
            bm_lead,
            Vector((sign * 0.13, 0.010, -0.098)),
            Vector((sign * 0.27, 0.010, 0.0)),
            0.008,
            0.008,
            sides=4,
        )

    # Central dodge-progress pin (vertical paired lancets)
    for vz in (-1.0, 1.0):
        add_lancet_diamond(
            bm_glow,
            base=Vector((0.0, -0.006, vz * 0.018)),
            axis_len=Vector((0.0, 0.0, vz * 0.056)),
            half_width=Vector((0.022, 0.0, 0.0)),
            depth_vec=Vector((0.0, -0.012, 0.0)),
        )

    o_glow = _finish_mesh(bm_glow, "dodge_glow", mats["dodge_shear"], uv_mode="xz")
    o_lead = _finish_mesh(bm_lead, "dodge_lead", mats["leaded_iron"], uv_mode="box", uv_scale=4.0)
    return join_fx_parts([o_glow, o_lead], "cue_dodge_arrows")


def build_cue_cut_ribbon(mats: dict[str, bpy.types.Material]) -> bpy.types.Object:
    """3. cue_cut_ribbon.glb — Signed directional faceted slash arc ribbon + open pointed finial."""
    bm_glow = bmesh.new()
    bm_lead = bmesh.new()
    uv_layer = bm_glow.loops.layers.uv.verify()

    # Sweeping diagonal/horizontal angular ribbon arc (8 flat segments, razor diamond cross-section)
    segs = 8
    r_inner = 0.22
    r_outer = 0.33
    a_start = math.radians(-145.0)
    a_end = math.radians(-22.0)

    rings = []
    for i in range(segs + 1):
        t = i / float(segs)
        ang = a_start + (a_end - a_start) * t
        # Taper tail narrow, swell toward arrowhead
        w_scale = 0.30 + 0.85 * math.sin(t * math.pi * 0.72)
        rm = (r_inner + r_outer) * 0.5
        hw = (r_outer - r_inner) * 0.5 * w_scale
        thick = 0.016 * (0.45 + 0.55 * t)

        cx, cz = math.cos(ang), math.sin(ang)
        # Slight forward curve in Y
        cy = -0.045 * math.sin(t * math.pi)
        p_in = Vector((cx * (rm - hw), cy, cz * (rm - hw) + 0.24))
        p_out = Vector((cx * (rm + hw), cy, cz * (rm + hw) + 0.24))
        p_mid_f = Vector((cx * rm, cy - thick, cz * rm + 0.24))
        p_mid_b = Vector((cx * rm, cy + thick, cz * rm + 0.24))
        rings.append((t, [bm_glow.verts.new(p_in), bm_glow.verts.new(p_mid_f), bm_glow.verts.new(p_out), bm_glow.verts.new(p_mid_b)]))

    for i in range(segs):
        t0, r0 = rings[i]
        t1, r1 = rings[i + 1]
        for s in range(4):
            ns = (s + 1) % 4
            f = bm_glow.faces.new((r0[s], r0[ns], r1[ns], r1[s]))
            v0 = s / 4.0
            v1 = (s + 1) / 4.0
            f.loops[0][uv_layer].uv = (t0, v0)
            f.loops[1][uv_layer].uv = (t0, v1)
            f.loops[2][uv_layer].uv = (t1, v1)
            f.loops[3][uv_layer].uv = (t1, v0)
    bm_glow.faces.new(list(reversed(rings[0][1])))
    bm_glow.faces.new(rings[-1][1])

    # Open pointed gothic arrowhead finial at the leading end (t=1)
    ang_end = a_end
    tangent = Vector((-math.sin(ang_end), 0.0, math.cos(ang_end))).normalized()
    radial = Vector((math.cos(ang_end), 0.0, math.sin(ang_end))).normalized()
    end_center = Vector((math.cos(ang_end) * 0.275, -0.015, math.sin(ang_end) * 0.275 + 0.24))
    prev_faces = len(bm_glow.faces)
    add_lancet_diamond(
        bm_glow,
        base=end_center - tangent * 0.02,
        axis_len=tangent * 0.145,
        half_width=radial * 0.082,
        depth_vec=Vector((0.0, -0.022, 0.0)),
    )
    bm_glow.faces.ensure_lookup_table()
    for f in bm_glow.faces[prev_faces:]:
        for idx_l, loop in enumerate(f.loops):
            loop[uv_layer].uv = (0.75 if idx_l == 1 else 0.5, 0.50)
    # Leaded gothic shoulder brackets framing the cut direction
    for s in (-1.0, 1.0):
        sh = end_center - tangent * 0.035 + radial * (s * 0.088)
        tip = end_center + tangent * 0.135
        add_faceted_beam(bm_lead, sh + Vector((0, 0.014, 0)), tip + Vector((0, 0.014, 0)), 0.009, 0.009, sides=4)

    def _vcol_cut(co, n, mn, span):
        # Brighter toward the leading arrowhead (+X)
        tx = (co.x - mn.x) / span.x
        b = 0.55 + 0.45 * tx
        return (b * 0.92, b, b * 0.98)

    o_glow = _finish_mesh(bm_glow, "cut_ribbon_glow", mats["ice_cut"], uv_mode="keep", vcol_fn=_vcol_cut)
    o_lead = _finish_mesh(bm_lead, "cut_ribbon_lead", mats["leaded_iron"], uv_mode="box", uv_scale=4.0)
    return join_fx_parts([o_glow, o_lead], "cue_cut_ribbon")


def build_cue_thrust_arches(mats: dict[str, bpy.types.Material]) -> bpy.types.Object:
    """4. cue_thrust_arches.glb — 3 angular pointed-ogive depth arches inviting forward thrust."""
    bm_glow = bmesh.new()
    bm_lead = bmesh.new()

    # 3 concentric pointed gothic arches spaced in depth along Y (-0.11, 0.0, +0.11)
    # Matching melee_cue.hpp::counter (sizes 0.145 -> 0.105 -> 0.065)
    for idx in range(3):
        y_depth = (idx - 1) * 0.105
        sz = 0.148 - 0.038 * idx
        thick = 0.013 - 0.0018 * idx

        # 6-point pointed ogive arch ring (open center for clear blade depth target!)
        pts = [
            Vector((0.0, y_depth, -sz)),
            Vector((sz * 0.96, y_depth, -sz * 0.18)),
            Vector((sz * 0.76, y_depth, sz * 0.46)),
            Vector((0.0, y_depth, sz * 1.12)),
            Vector((-sz * 0.76, y_depth, sz * 0.46)),
            Vector((-sz * 0.96, y_depth, -sz * 0.18)),
        ]
        for k in range(len(pts)):
            a, b = pts[k], pts[(k + 1) % len(pts)]
            add_faceted_beam(bm_glow, a, b, thick, thick * 0.9, sides=4)
            # Dark leaded outer trim slightly behind each arch
            add_faceted_beam(
                bm_lead,
                a + Vector((0, 0.010, 0)),
                b + Vector((0, 0.010, 0)),
                thick * 0.75,
                thick * 0.55,
                sides=4,
            )

        # Top gothic finial lancet spire on each arch
        add_lancet_diamond(
            bm_glow,
            base=Vector((0.0, y_depth, sz * 1.06)),
            axis_len=Vector((0.0, 0.0, sz * 0.34)),
            half_width=Vector((sz * 0.18, 0.0, 0.0)),
            depth_vec=Vector((0.0, -0.010, 0.0)),
        )

    # 2 side depth-guide rails linking the outer shoulders to emphasize the forward thrust tunnel
    for sign in (-1.0, 1.0):
        add_faceted_beam(
            bm_lead,
            Vector((sign * 0.142, -0.105, -0.025)),
            Vector((sign * 0.068, 0.105, -0.012)),
            0.006,
            0.006,
            sides=4,
        )

    def _vcol_thrust(co, n, mn, span):
        # Brightest on the innermost/deepest arch (+Y) to draw the eye into the thrust!
        ty = (co.y - mn.y) / span.y
        b = 0.62 + 0.38 * ty
        return (b * 0.90, b, b * 0.98)

    o_glow = _finish_mesh(bm_glow, "thrust_arches_glow", mats["ice_cut"], uv_mode="xz", vcol_fn=_vcol_thrust)
    o_lead = _finish_mesh(bm_lead, "thrust_arches_lead", mats["leaded_iron"], uv_mode="box", uv_scale=4.0)
    return join_fx_parts([o_glow, o_lead], "cue_thrust_arches")


def build_trail_edge_slash(mats: dict[str, bpy.types.Material]) -> bpy.types.Object:
    """5. trail_edge_slash.glb — Angular polygonal weapon-swing trail strip (~0.85m melee_arc)."""
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.verify()

    segs = 10
    r_outer = 0.43
    r_inner = 0.21
    a0 = math.radians(-155.0)
    a1 = math.radians(15.0)

    rings = []
    for i in range(segs + 1):
        t = i / float(segs)
        ang = a0 + (a1 - a0) * t
        # Jagged retro sawtooth on inner trailing edge for authentic Saturn/PSX slash energy!
        saw = 0.032 * (1.0 if i % 2 == 0 else -0.6) * (1.0 - t * 0.5)
        w_env = math.sin(t * math.pi * 0.85) ** 0.55
        ro = r_outer * (0.92 + 0.08 * t)
        ri = ro - (r_outer - r_inner) * max(0.18, w_env) + saw
        rm = (ro + ri) * 0.5
        # Subtle helical blade pitch sweep along Z (clamp thick > 0 so end-caps never degenerate)
        z_off = (t - 0.5) * 0.14
        thick = max(0.0035, 0.014 * w_env)

        cx, cy = math.cos(ang), math.sin(ang)
        v_out = bm.verts.new((cx * ro, cy * ro, z_off))
        v_in = bm.verts.new((cx * ri, cy * ri, z_off - 0.015))
        v_top = bm.verts.new((cx * rm, cy * rm, z_off + thick))
        v_bot = bm.verts.new((cx * rm, cy * rm, z_off - thick))
        rings.append((t, [v_out, v_top, v_in, v_bot]))

    for i in range(segs):
        t0, r0 = rings[i]
        t1, r1 = rings[i + 1]
        for s in range(4):
            ns = (s + 1) % 4
            f = bm.faces.new((r0[s], r0[ns], r1[ns], r1[s]))
            # V=0 at outer hot leading edge, V=1 at inner smoky tail
            v_map = [0.0, 0.35, 1.0, 0.35]
            f.loops[0][uv_layer].uv = (t0, v_map[s])
            f.loops[1][uv_layer].uv = (t0, v_map[ns])
            f.loops[2][uv_layer].uv = (t1, v_map[ns])
            f.loops[3][uv_layer].uv = (t1, v_map[s])
    bm.faces.new(list(reversed(rings[0][1])))
    bm.faces.new(rings[-1][1])

    # Leading razor spark crest at the front of the swing
    p_front = Vector((math.cos(a1) * r_outer, math.sin(a1) * r_outer, 0.07))
    tang = Vector((-math.sin(a1), math.cos(a1), 0.15)).normalized()
    add_lancet_diamond(
        bm,
        base=p_front - tang * 0.03,
        axis_len=tang * 0.12,
        half_width=Vector((math.cos(a1) * 0.045, math.sin(a1) * 0.045, 0.0)),
        depth_vec=Vector((0.0, 0.0, 0.016)),
    )

    def _vcol_trail(co, n, mn, span):
        r = math.hypot(co.x, co.y)
        r_norm = min(1.0, max(0.0, (r - 0.18) / 0.28))
        return (0.55 + 0.45 * r_norm, 0.40 + 0.55 * r_norm, 0.28 + 0.55 * r_norm)

    return _finish_mesh(bm, "trail_edge_slash", mats["edge_trail"], uv_mode="keep", vcol_fn=_vcol_trail)


def build_trail_parry_arc(mats: dict[str, bpy.types.Material]) -> bpy.types.Object:
    """6. trail_parry_arc.glb — Ice-white faceted parry deflection fan + crystal shards."""
    bm_glow = bmesh.new()
    bm_lead = bmesh.new()

    # Central horizontal guard-impact clash bar (matching combat_fx.hpp::Accent::Parry)
    add_faceted_beam(bm_glow, Vector((-0.24, 0.0, 0.0)), Vector((0.24, 0.0, 0.0)), 0.018, 0.014, sides=6)
    for sign in (-1.0, 1.0):
        add_faceted_beam(bm_lead, Vector((sign * 0.24, 0.010, -0.095)), Vector((sign * 0.24, 0.010, 0.095)), 0.012, 0.010, sides=4)

    # 7 radiating faceted ice-white deflection fan blades (fanning upward & outward in XZ)
    fan_angles = [-68, -44, -22, 0, 22, 44, 68]
    for idx, deg in enumerate(fan_angles):
        rad = math.radians(deg)
        dir_v = Vector((math.sin(rad), -0.025, math.cos(rad))).normalized()
        perp_v = Vector((math.cos(rad), 0.0, -math.sin(rad))).normalized()
        length = 0.27 if idx == 3 else (0.23 if idx in (2, 4) else (0.19 if idx in (1, 5) else 0.15))
        width = 0.032 if idx == 3 else 0.024
        add_lancet_diamond(
            bm_glow,
            base=Vector((math.sin(rad) * 0.02, -0.008, 0.01)),
            axis_len=dir_v * length,
            half_width=perp_v * width,
            depth_vec=Vector((0.0, -0.014, 0.0)),
        )

    # Lower counter-deflection shock chevron below the clash bar
    for sign in (-1.0, 1.0):
        add_lancet_diamond(
            bm_glow,
            base=Vector((sign * 0.04, -0.005, -0.012)),
            axis_len=Vector((sign * 0.12, -0.015, -0.085)),
            half_width=Vector((0.018, 0.0, 0.022)),
            depth_vec=Vector((0.0, -0.010, 0.0)),
        )

    # Dark leaded gothic arch frame behind the fan
    add_faceted_beam(bm_lead, Vector((-0.24, 0.016, 0.0)), Vector((0.0, 0.016, 0.25)), 0.009, 0.009, sides=4)
    add_faceted_beam(bm_lead, Vector((0.24, 0.016, 0.0)), Vector((0.0, 0.016, 0.25)), 0.009, 0.009, sides=4)

    def _vcol_parry(co, n, mn, span):
        dist = math.hypot(co.x, co.z)
        core = max(0.0, 1.0 - dist * 2.2)
        return (0.72 + 0.28 * core, 0.85 + 0.15 * core, 0.90 + 0.10 * core)

    o_glow = _finish_mesh(bm_glow, "parry_fan_glow", mats["parry_fan"], uv_mode="xz", vcol_fn=_vcol_parry)
    o_lead = _finish_mesh(bm_lead, "parry_fan_lead", mats["leaded_iron"], uv_mode="box", uv_scale=4.0)
    return join_fx_parts([o_glow, o_lead], "trail_parry_arc")


# ---------------------------------------------------------------------------
# Export, GLB audit, and Dark Horror Preview Sheet Renderer
# ---------------------------------------------------------------------------
def inspect_glb(glb_path: Path) -> dict:
    data = glb_path.read_bytes()
    magic, _, _ = struct.unpack_from("<4sII", data, 0)
    assert magic == b"glTF"
    chunk_len, _ = struct.unpack_from("<II", data, 12)
    gltf = json.loads(data[20 : 20 + chunk_len].decode("utf-8"))
    samplers = gltf.get("samplers", [])
    prims = gltf.get("meshes", [{}])[0].get("primitives", [])
    attrs = sorted({k for p in prims for k in p.get("attributes", {}).keys()})
    return {
        "magFilters": [s.get("magFilter") for s in samplers],
        "attributes": attrs,
        "images": len(gltf.get("images", [])),
    }


def export_fx(obj: bpy.types.Object, glb_path: Path) -> dict:
    glb_path.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.gltf(
        filepath=str(glb_path),
        export_format="GLB",
        use_selection=True,
        export_apply=True,
        export_texcoords=True,
        export_normals=True,
        export_materials="EXPORT",
        export_image_format="AUTO",
    )
    obj.data.calc_loop_triangles()
    meta = inspect_glb(glb_path)
    return {
        "tris": len(obj.data.loop_triangles),
        "verts": len(obj.data.vertices),
        "size_kb": round(glb_path.stat().st_size / 1024.0, 1),
        **meta,
    }


def render_preview_cell(obj: bpy.types.Object, az_deg: float, el_deg: float, res: tuple[int, int] = (460, 420)) -> Image.Image:
    # Hide all other meshes
    for o in bpy.data.objects:
        if o.type == "MESH":
            o.hide_render = (o != obj)

    pts = [obj.matrix_world @ Vector(c) for c in obj.bound_box]
    mn = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
    mx = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
    center = (mn + mx) * 0.5
    radius = max((mx - mn).length * 0.5, 0.14)

    # Dark dungeon stone floor plane below cue
    bm_f = bmesh.new()
    s = radius * 5.0
    z_fl = mn.z - radius * 0.35
    bmesh.ops.create_grid(bm_f, x_segments=1, y_segments=1, size=s, matrix=Matrix.Translation((center.x, center.y, z_fl)))
    m_floor = bpy.data.materials.new("_tmp_floor_mat")
    m_floor.use_nodes = True
    bsdf = m_floor.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = (0.025, 0.030, 0.032, 1.0)
        bsdf.inputs["Roughness"].default_value = 0.94
    floor_obj = _finish_mesh(bm_f, "_tmp_floor", m_floor)
    floor_obj.hide_render = False

    # Warm lantern key + cold rim light
    created_lights = []
    for lname, energy, col, offset in (
        ("_k", 28.0 * radius * radius, (1.0, 0.80, 0.56), Vector((radius * 1.6, -radius * 1.8, radius * 1.4))),
        ("_r", 22.0 * radius * radius, (0.45, 0.78, 0.78), Vector((-radius * 1.5, radius * 1.6, radius * 1.0))),
    ):
        ld = bpy.data.lights.new(lname, type="AREA")
        ld.energy = energy
        ld.color = col
        ld.size = radius * 0.8
        lo = bpy.data.objects.new(lname, ld)
        lo.location = center + offset
        lo.rotation_euler = (center - lo.location).to_track_quat("-Z", "Y").to_euler()
        bpy.context.scene.collection.objects.link(lo)
        created_lights.append((lo, ld))

    az, el = math.radians(az_deg), math.radians(el_deg)
    dist = radius * 2.55
    cam_pos = center + Vector((math.sin(az) * math.cos(el) * dist, -math.cos(az) * math.cos(el) * dist, math.sin(el) * dist))
    cd = bpy.data.cameras.new("_tmp_cam")
    cd.lens = 48.0
    co = bpy.data.objects.new("_tmp_cam", cd)
    co.location = cam_pos
    co.rotation_euler = (center - cam_pos).to_track_quat("-Z", "Y").to_euler()
    bpy.context.scene.collection.objects.link(co)

    scene = bpy.context.scene
    scene.camera = co
    scene.render.resolution_x, scene.render.resolution_y = res
    tmp_png = RENDERS_DIR / "_tmp_cell.png"
    RENDERS_DIR.mkdir(parents=True, exist_ok=True)
    scene.render.filepath = str(tmp_png)
    bpy.ops.render.render(write_still=True)

    im = Image.open(tmp_png).convert("RGB")
    arr = np.asarray(im, dtype=np.float32) / 255.0
    # Dark gothic vignette + 5.5-bit Saturn/PSX Bayer ordered dither
    h, w, _ = arr.shape
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    dist2 = ((yy / max(h - 1, 1) - 0.5) * 2.0) ** 2 + ((xx / max(w - 1, 1) - 0.5) * 2.0) ** 2
    arr *= np.clip(1.0 - 0.38 * (dist2 ** 1.05), 0.35, 1.0)[..., None]
    arr = _quantize_5bit(arr, levels=32)
    im_out = Image.fromarray((arr * 255.0).astype(np.uint8), mode="RGB")

    # Cleanup stage temps
    bpy.data.objects.remove(co, do_unlink=True)
    bpy.data.cameras.remove(cd, do_unlink=True)
    bpy.data.objects.remove(floor_obj, do_unlink=True)
    bpy.data.materials.remove(m_floor, do_unlink=True)
    for lo, ld in created_lights:
        bpy.data.objects.remove(lo, do_unlink=True)
        bpy.data.lights.remove(ld, do_unlink=True)
    if tmp_png.exists():
        tmp_png.unlink()

    return im_out


def main() -> None:
    reset_scene()
    tex_paths = generate_textures()

    mats = {
        "amber_rail": make_fx_material("mat_amber_rail", tex_paths["amber_rail"], emission_strength=1.55, roughness=0.80),
        "ice_cut": make_fx_material("mat_ice_cut", tex_paths["ice_cut"], emission_strength=1.65, roughness=0.78),
        "dodge_shear": make_fx_material("mat_dodge_shear", tex_paths["dodge_shear"], emission_strength=1.50, roughness=0.82),
        "edge_trail": make_fx_material("mat_edge_trail", tex_paths["edge_trail"], emission_strength=1.70, roughness=0.78),
        "parry_fan": make_fx_material("mat_parry_fan", tex_paths["parry_fan"], emission_strength=1.85, roughness=0.76),
        "leaded_iron": make_fx_material("mat_leaded_iron", tex_paths["leaded_iron"], emission_strength=0.0, roughness=0.92, metallic=0.45),
    }

    specs = [
        ("cue_block_rail", build_cue_block_rail, 20.0, 12.0, "BLOCK RAIL (tell_guard)", "melee_cue::guard | Closing amber/ice brackets + beat pips"),
        ("cue_dodge_arrows", build_cue_dodge_arrows, 14.0, 10.0, "DODGE ARROWS (tell_dodge)", "melee_cue::evade | Paired lateral wind-shear chevrons"),
        ("cue_cut_ribbon", build_cue_cut_ribbon, 18.0, 12.0, "CUT RIBBON (melee_arc / CUT)", "melee_cue::counter(CUT) | Signed directional ice arc"),
        ("cue_thrust_arches", build_cue_thrust_arches, 34.0, 16.0, "THRUST ARCHES (THRUST)", "melee_cue::counter(THRUST) | 3 pointed-ogive depth rings"),
        ("trail_edge_slash", build_trail_edge_slash, 22.0, 32.0, "EDGE SLASH TRAIL (Edge)", "combat_fx::Edge | Polygonal sawtooth swing strip"),
        ("trail_parry_arc", build_trail_parry_arc, 18.0, 12.0, "PARRY DEFLECTION FAN (Parry)", "combat_fx::Parry | Ice-white faceted shard fan"),
    ]

    manifest_assets = []
    cells = []
    for asset_id, builder, az, el, label, desc in specs:
        obj = builder(mats)
        glb_path = GLB_DIR / f"{asset_id}.glb"
        stats = export_fx(obj, glb_path)
        assert stats["tris"] <= 1500, f"{asset_id} exceeded 1500 tris: {stats['tris']}"
        assert 9728 in stats["magFilters"], f"{asset_id} missing NEAREST magFilter=9728"
        assert "COLOR_0" in stats["attributes"], f"{asset_id} missing COLOR_0 vertex colors"

        img = render_preview_cell(obj, az_deg=az, el_deg=el, res=(460, 400))
        cells.append((label, f"{stats['tris']} tris | {stats['size_kb']} KB | NEAREST", img))
        manifest_assets.append(
            {
                "id": asset_id,
                "glb": f"glb/{asset_id}.glb",
                "label": label,
                "reference": desc,
                **stats,
            }
        )

    # Compose 3x2 dark gothic contact sheet
    cols = 3
    cw, ch = 460, 400
    pad, header_h, label_h = 12, 54, 34
    rows = 2
    canvas = Image.new("RGB", (pad + cols * (cw + pad), header_h + rows * (ch + label_h + pad) + pad), (10, 12, 14))
    draw = ImageDraw.Draw(canvas)
    draw.text((pad + 4, 10), "SATURN / DREAMCAST / PSX - DIRECTIONAL MELEE CUES & WEAPON TRAILS", fill=(218, 200, 166))
    draw.text((pad + 4, 30), "VESPER OSSUARY 100 BPM COMBAT DEFINITIONS  |  FACETED LOW-POLY  |  NEAREST TEXELS  |  BAYER DITHER", fill=(132, 158, 152))

    for idx, (label, sub, im) in enumerate(cells):
        r, c = divmod(idx, cols)
        x0 = pad + c * (cw + pad)
        y0 = header_h + r * (ch + label_h + pad)
        canvas.paste(im, (x0, y0))
        draw.rectangle([x0, y0, x0 + cw - 1, y0 + ch - 1], outline=(52, 62, 60), width=1)
        draw.text((x0 + 6, y0 + ch + 4), label, fill=(216, 198, 164))
        draw.text((x0 + 6, y0 + ch + 18), sub, fill=(134, 156, 150))

    sheet_path = RENDERS_DIR / "melee_cues_sheet.png"
    canvas.save(sheet_path, format="PNG")

    manifest = {
        "pack": "melee_cues",
        "style": "Sega Saturn / Sega Dreamcast / PSX realistic gothic horror",
        "bpm": 100,
        "beatSeconds": 0.6,
        "windupBeats": 2,
        "module": "melee_cues.mjs",
        "sheet": "renders/melee_cues_sheet.png",
        "textures": {k: f"textures/{v.name}" for k, v in tex_paths.items()},
        "assets": manifest_assets,
    }
    (HERE / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print("=== MELEE CUES BUILD COMPLETE ===")
    for a in manifest_assets:
        print(f"  {a['id']}: {a['tris']} tris, {a['verts']} verts, {a['size_kb']} KB, magFilters={a['magFilters']}, attrs={a['attributes']}")


if __name__ == "__main__":
    main()
