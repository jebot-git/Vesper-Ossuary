"""Build a themed 24-weapon MD3+TGA set from CC0 sources with multi-part kitbashing and surface grading.

Usage:
    blender -b --factory-startup --python-exit-code 1 \
        -P prototypes/cc0_weapon_studies/build_set.py -- \
        <source_cache> --recipe <set_recipe.json> --out <set_out_dir>
"""
import argparse
from collections import defaultdict
import fnmatch
import hashlib
import json
import math
from pathlib import Path
import struct
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Vector

HERE = Path(__file__).resolve().parent
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))

import texture_author

MD3_SCALE = 32.0  # 32 MD3 units = 1 metre (+X forward, +Y left, +Z up)

ALLOWED_CLASSES = frozenset({"sword", "polearm", "pistol", "rifle"})

# Strict denylist: NO blunt weapons, NO crossbows, NO non-category props/arms.
DENYLIST_OBJECTS = frozenset({
    "weapon_slash_cudgel",
    "weapon_slash_heracles",
    "weapon_small_ballistae",
    "weapon_throw_flask",
    "weapon_throw_thunderbolt",
    "weapon_arrow",
    "weapon_throw_shears",
    "weapon_throw_kunai",
    "weapon_medium_anopek",
    "weapon_medium_anopek_crystalball",
    "weapon_medium_caduceus",
    "weapon_small_pystal_crystal",
    "player_arm_left",
    "player_arm_right",
})

# Multi-weapon pack files where selecting >1 object would combine distinct weapons.
MULTI_WEAPON_FILES = frozenset({
    "player_weapons_tileset.blend",
    "antique guns.blend",
    "weapons.blend",
})

# Canonical 24-slot Night Study lookup (canonical slot_id -> night_study_id, night_study_label, capacity)
NIGHT_STUDY_MAP = {
    # 6 Pistols (explicitly mapped to chamber capacities 4/5/6/8/10/12)
    "condemned_visage": ("breathmark_pistol", "Breathmark Pistol", 4),
    "pilgrims_compass": ("azimuth_palm", "Azimuth Palm", 5),
    "baroness_glass": ("grafting_knuckle", "Grafting Knuckle", 6),
    "sigil_fingers": ("soot_cup", "Soot Cup", 8),
    "borrowed_minute": ("napbreaker", "Napbreaker", 10),
    "vesper_bellows": ("offset_palm", "Offset Palm", 12),
    # 6 Polearms (sunken_abbot -> proscenium_halberd / Proscenium Shear-Halberd)
    "bone_ladder": ("caisson_gaff_halberd", "Caisson Gaff-Halberd", None),
    "merchant_scales": ("meridian_halberd", "Meridian Transit Halberd", None),
    "mourning_oar": ("pruning_crown_halberd", "Pruning-Crown Halberd", None),
    "requiem_crook": ("kiln_peel_glaive", "Kiln-Peel Glaive", None),
    "sunken_abbot": ("proscenium_halberd", "Proscenium Shear-Halberd", None),
    "tithe_chisel": ("imposition_glaive", "Imposition Glaive", None),
    # 6 Swords
    "hourhand_rapier": ("tideglass_hanger", "Tideglass Hanger", None),
    "last_processional": ("dipfoil", "Dipfoil", None),
    "pallid_moon": ("pith_sabre", "Pith Sabre", None),
    "sainted_sabre": ("craquelure_edge", "Craquelure Edge", None),
    "twilight_shear": ("seamstress_moon", "Seamstress Moon", None),
    "vestry_shard": ("chase_blade", "Chase Blade", None),
    # 6 Lever-Action Rifles
    "abbey_positive": ("barometric_lever_rifle", "Barometric Lever-Rifle", 6),
    "chimes_of_ice": ("lodestone_carbine", "Lodestone Lever-Carbine", 5),
    "comet_brood": ("orangery_pip_rifle", "Orangery Pip-Rifle", 4),
    "dolmen_oracle": ("pyrometer_carbine", "Pyrometer Carbine", 4),
    "rook_of_frost": ("footlight_carbine", "Footlight Lever-Carbine", 6),
    "triune_obelisk": ("linotype_carbine", "Linotype Carbine", 5),
}

PISTOL_DRUM_RADII = {
    4: 0.0255,
    5: 0.0265,
    6: 0.0275,
    8: 0.0295,
    10: 0.0310,
    12: 0.0325,
}

LEVER_REARM_KEYS = (
    (0.0, 0.0),
    (3.0, 0.04),
    (10.0, 0.90),
    (13.0, 1.0),
    (15.0, 1.0),
    (20.0, 0.20),
    (24.0, 0.0),
)

DEFAULT_GRADE = {
    "max_tex_size": 512,
    "hue_shift_deg": 0.0,
    "saturation": 0.76,
    "contrast": 1.0,
    "brightness": 0.0,
    "gamma": 1.0,
    "tint_rgb": [0.90, 0.85, 0.79],
    "shadow_rgb": [0.035, 0.032, 0.034],
    "highlight_rgb": [1.0, 1.0, 1.0],
    "metal_sheen": 0.0,
    "grain": 0.0,
    "dither": 0.0,
    "posterize_bits": 5,
}

BAYER_4X4 = (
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

AXIS_MAP = {"x": 0, "y": 1, "z": 2}


def merge_grade(*grades):
    out = dict(DEFAULT_GRADE)
    for g in grades:
        if not g:
            continue
        for k, v in g.items():
            if v is not None:
                out[k] = v
    return out


class SourceLoader:
    """Loads CC0 source files into Blender, caching the currently open file."""

    def __init__(self):
        self.current = None
        self._sha_cache = {}

    def sha256(self, path):
        key = str(path)
        if key not in self._sha_cache:
            self._sha_cache[key] = hashlib.sha256(path.read_bytes()).hexdigest()
        return self._sha_cache[key]

    def load(self, path):
        resolved = path.resolve()
        if self.current == resolved:
            return
        suffix = resolved.suffix.lower()
        if suffix == ".blend":
            bpy.ops.wm.open_mainfile(filepath=str(resolved), load_ui=False, use_scripts=False)
        else:
            bpy.ops.wm.read_factory_settings(use_empty=True)
            if suffix == ".obj":
                bpy.ops.wm.obj_import(filepath=str(resolved))
            elif suffix == ".fbx":
                bpy.ops.import_scene.fbx(filepath=str(resolved), use_anim=False)
            elif suffix in (".glb", ".gltf"):
                bpy.ops.import_scene.gltf(filepath=str(resolved))
            else:
                raise ValueError(f"Unknown source format: {resolved}")
        self.current = resolved


def base_color_image(material):
    if not material or not material.node_tree:
        return None
    nodes = material.node_tree.nodes
    shader = next((node for node in nodes if node.type == "BSDF_PRINCIPLED"), None)
    if shader:
        todo = [link.from_node for link in shader.inputs["Base Color"].links]
        seen = set()
        while todo:
            node = todo.pop()
            if node in seen:
                continue
            seen.add(node)
            if node.type == "TEX_IMAGE" and node.image:
                return node.image
            todo.extend(link.from_node for socket in node.inputs for link in socket.links)
    return None


def rotate_hue(rgb, deg):
    if abs(deg) < 1e-6:
        return rgb
    rad = math.radians(deg)
    c = math.cos(rad)
    s = math.sin(rad)
    k = 1.0 / 3.0
    sq = math.sqrt(k)
    m = np.array(
        [
            [c + (1 - c) * k, k * (1 - c) - sq * s, k * (1 - c) + sq * s],
            [k * (1 - c) + sq * s, c + (1 - c) * k, k * (1 - c) - sq * s],
            [k * (1 - c) - sq * s, k * (1 - c) + sq * s, c + (1 - c) * k],
        ],
        dtype=np.float32,
    )
    return rgb @ m.T


def resolve_texture_style(set_style, slot_style, set_id="infirmary_relic"):
    """Merge set-level and slot-level texture_style configs into a normalized dict."""
    out = {
        "theme": texture_author.resolve_theme_name(set_id),
        "size": 512,
        "blend_strength": None,  # None -> theme default
        "force_authored": False,
        "material_zones": {},
        "zone_hint": "metal",
    }
    for cfg in (set_style, slot_style):
        if not cfg:
            continue
        if isinstance(cfg, str):
            out["theme"] = texture_author.resolve_theme_name(cfg)
        elif isinstance(cfg, dict):
            if cfg.get("theme"):
                out["theme"] = texture_author.resolve_theme_name(cfg["theme"])
            if cfg.get("size") is not None:
                out["size"] = int(cfg["size"])
            if cfg.get("blend_strength") is not None:
                out["blend_strength"] = float(cfg["blend_strength"])
            if cfg.get("force_authored") is not None:
                out["force_authored"] = bool(cfg["force_authored"])
            if cfg.get("zone_hint"):
                out["zone_hint"] = str(cfg["zone_hint"])
            if cfg.get("material_zones"):
                merged = dict(out["material_zones"])
                merged.update(cfg["material_zones"])
                out["material_zones"] = merged
    return out


def authored_atlas_skin(tex_style, grade, skins_written, skin_cache):
    """Build and cache a themed 512x512 (or 256x256) multi-zone authored TGA atlas."""
    theme = tex_style["theme"]
    size = int(tex_style.get("size", 512))
    g_key = json.dumps(grade, sort_keys=True) if grade else ""
    key = ("__authored_atlas__", theme, size, g_key)
    if key not in skin_cache:
        data = texture_author.build_authored_atlas(theme, size=size, grade=grade, seed_key=theme)
        digest = hashlib.sha256(data).hexdigest()[:20]
        skin_path = f"skins/{digest}.tga"
        skin_cache[key] = skin_path
        skins_written[skin_path] = data
    return skin_cache[key]


def graded_skin(
    material,
    image,
    grade,
    *,
    material_tint=None,
    override_base_color=None,
    tex_style=None,
    zone_hint="metal",
    seed_key="skin",
):
    """Sample a material or image, blend authored theme brushwork, apply grading, and encode 32-bit TGA."""
    max_size = int(grade.get("max_tex_size", 512))
    if image:
        if not len(image.pixels) or min(image.size) == 0:
            raise ValueError(f"Missing source image pixels: {image.name}")
        width, height = image.size
        rgba = np.empty(width * height * 4, np.float32)
        image.pixels.foreach_get(rgba)
        rgba = rgba.reshape(height, width, 4)
        scale = min(1.0, max_size / max(width, height))
        w, h = max(1, round(width * scale)), max(1, round(height * scale))
        ix = np.minimum(((np.arange(w) + 0.5) * width / w).astype(int), width - 1)
        iy = np.minimum(((np.arange(h) + 0.5) * height / h).astype(int), height - 1)
        rgba = rgba[iy[:, None], ix].copy()
        # Convert linear Blender pixel buffer to sRGB before painterly blending.
        rgb = np.clip(rgba[:, :, :3], 0.0, 1.0)
        rgba[:, :, :3] = np.where(rgb <= 0.0031308, 12.92 * rgb, 1.055 * (rgb ** (1.0 / 2.4)) - 0.055)
        if tex_style:
            rgba = texture_author.blend_authored_detail(
                rgba,
                tex_style["theme"],
                zone=zone_hint,
                strength=tex_style.get("blend_strength"),
                seed_key=seed_key,
            )
        return encode_graded_rgba_tga(rgba, grade, material_tint=material_tint, untextured=False, linear_input=False)
    else:
        # Untextured material fallback: author rich procedural material zone texture.
        theme = tex_style["theme"] if tex_style else "infirmary_relic"
        size = min(max_size, int(tex_style.get("size", 256)) if tex_style else 256)
        return texture_author.build_zone_texture(
            theme, zone=zone_hint, size=size, grade=grade, seed_key=seed_key
        )


def encode_graded_rgba_tga(rgba, grade, *, material_tint=None, untextured=False, linear_input=True):
    """Apply set/slot surface grading to an (H, W, 4) float32 RGBA image (bottom-left origin) and pack 32-bit TGA."""
    rgba = rgba.copy()
    rgb = np.clip(rgba[:, :, :3], 0.0, 1.0)
    if linear_input:
        rgb = np.where(rgb <= 0.0031308, 12.92 * rgb, 1.055 * (rgb ** (1.0 / 2.4)) - 0.055)

    # Hue shift
    hue_deg = float(grade.get("hue_shift_deg", 0.0))
    if abs(hue_deg) > 1e-6:
        rgb = np.clip(rotate_hue(rgb, hue_deg), 0.0, 1.0)

    # Saturation
    sat = float(grade.get("saturation", 0.76))
    luma = rgb @ np.array([0.2126, 0.7152, 0.0722], dtype=np.float32)
    rgb = sat * rgb + (1.0 - sat) * luma[:, :, None]

    # Contrast, brightness, gamma
    contrast = float(grade.get("contrast", 1.0))
    brightness = float(grade.get("brightness", 0.0))
    gamma = float(grade.get("gamma", 1.0))
    if abs(contrast - 1.0) > 1e-6 or abs(brightness) > 1e-6:
        rgb = (rgb - 0.5) * contrast + 0.5 + brightness
    rgb = np.clip(rgb, 0.0, 1.0)
    if abs(gamma - 1.0) > 1e-6:
        rgb = rgb ** max(gamma, 0.05)

    # Color tint + split-tone shadows/highlights
    tint = np.asarray(grade.get("tint_rgb", [0.90, 0.85, 0.79]), dtype=np.float32)
    shadow = np.asarray(grade.get("shadow_rgb", [0.035, 0.032, 0.034]), dtype=np.float32)
    highlight = np.asarray(grade.get("highlight_rgb", [1.0, 1.0, 1.0]), dtype=np.float32)
    rgb = rgb * tint
    luma2 = np.clip(rgb @ np.array([0.2126, 0.7152, 0.0722], dtype=np.float32), 0.0, 1.0)
    rgb = shadow * (1.0 - luma2[:, :, None]) + rgb * highlight

    # Optional per-part material tint
    if material_tint is not None:
        rgb = rgb * np.asarray(material_tint, dtype=np.float32)

    # Metallic sheen highlight lift
    sheen = float(grade.get("metal_sheen", 0.0))
    if abs(sheen) > 1e-6:
        spec = np.clip((luma2 - 0.45) / 0.55, 0.0, 1.0) ** 2
        rgb = rgb + sheen * spec[:, :, None] * highlight

    # Procedural surface grain (always subtle on untextured materials)
    grain_amt = float(grade.get("grain", 0.0))
    if untextured and grain_amt == 0.0:
        grain_amt = 0.015
    if grain_amt > 0.0:
        y, x = np.indices(rgb.shape[:2], dtype=np.float32)
        pat = (
            np.sin(x * 1.23 + y * 0.21) * 0.45
            + np.cos(x * 0.22 - y * 0.53) * 0.55
            + np.sin((x + y) * 0.77) * 0.25
        )
        rgb = rgb + (pat * grain_amt)[:, :, None]

    # Ordered Bayer dithering before posterization
    dither_amt = float(grade.get("dither", 0.0))
    if dither_amt > 0.0:
        h, w = rgb.shape[:2]
        bayer = BAYER_4X4[np.arange(h)[:, None] % 4, np.arange(w)[None, :] % 4]
        rgb = rgb + (bayer * dither_amt)[:, :, None]

    # Bit-depth posterization (default 5-bit = 32 levels like RGB555)
    bits = int(grade.get("posterize_bits", 5))
    bits = max(2, min(8, bits))
    levels = float((1 << bits) - 1)
    rgba[:, :, :3] = np.round(np.clip(rgb, 0.0, 1.0) * levels) / levels

    pixels = np.rint(np.clip(rgba, 0.0, 1.0) * 255.0).astype("u1")
    h, w = pixels.shape[:2]
    # Blender pixels start at the lower left; TGA descriptor 8 keeps bottom-left origin.
    return struct.pack("<BBB5xHHHHBB", 0, 0, 2, 0, 0, w, h, 32, 8) + pixels[:, :, [2, 1, 0, 3]].tobytes()


def mechanism_metal_skin(grade, skins_written, skin_cache, theme_name="infirmary_relic"):
    """Build a theme-authored 256x256 metallic TGA skin with steel, hammered brass, and soot bore bands.

    UV v-bands (top-down MD3 UV space):
      v in [0.00, 0.70]: brushed/forged theme steel (cylinder body, cradle, lever, bolt, ferrule)
      v in [0.70, 0.86]: hammered brass/gold/copper accent (cartridge rims, ejector knob, pivots)
      v in [0.86, 1.00]: deep soot-darkened recess (recessed chamber bores)
    """
    tname = texture_author.resolve_theme_name(theme_name)
    mech_grade = merge_grade(grade)
    key = ("__mechanism_metal_v2__", tname, json.dumps(mech_grade, sort_keys=True))
    if key in skin_cache:
        return skin_cache[key]

    data = texture_author.build_mechanism_skin(tname, grade=mech_grade, size=256)
    digest = hashlib.sha256(data).hexdigest()[:20]
    skin_path = f"skins/{digest}.tga"
    skin_cache[key] = skin_path
    skins_written[skin_path] = data
    return skin_path


def rifle_receiver_skin(grade, skins_written, skin_cache, theme_name="infirmary_relic"):
    """Build a dedicated high-contrast 256x256 TGA skin for rifle loading slots & engraved glyph channels.

    UV v-bands (top-down MD3 UV space):
      v in [0.00, 0.34]: forged gunmetal receiver cheek plate
      v in [0.34, 0.56]: bright hammered brass loading-gate bezel & channel trim
      v in [0.56, 0.74]: deep soot-black recessed cartridge throat interior
      v in [0.74, 0.88]: brushed spring-steel loading gate spoon with feed chevrons (>>>)
      v in [0.88, 1.00]: dark etched rune-channel recess floor with brass micro-border trim
    """
    tname = texture_author.resolve_theme_name(theme_name)
    recv_grade = merge_grade(grade)
    key = ("__rifle_receiver_v1__", tname, json.dumps(recv_grade, sort_keys=True))
    if key in skin_cache:
        return skin_cache[key]

    data = texture_author.build_rifle_receiver_skin(tname, grade=recv_grade, size=256)
    digest = hashlib.sha256(data).hexdigest()[:20]
    skin_path = f"skins/{digest}.tga"
    skin_cache[key] = skin_path
    skins_written[skin_path] = data
    return skin_path


def euler_xyz_matrix(rot_deg):
    rx, ry, rz = [math.radians(float(a)) for a in rot_deg]
    cx, sx = math.cos(rx), math.sin(rx)
    cy, sy = math.cos(ry), math.sin(ry)
    cz, sz = math.cos(rz), math.sin(rz)
    mx = np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]], dtype=np.float64)
    my = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]], dtype=np.float64)
    mz = np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]], dtype=np.float64)
    return mz @ my @ mx


def apply_deform(positions, deform):
    """Apply smooth parametric deformations in MD3 weapon space (+X forward, +Y left, +Z up)."""
    if not deform:
        return positions
    pos = positions.copy()
    x = pos[:, 0]
    x_min, x_max = float(x.min()), float(x.max())
    span = max(x_max - x_min, 1e-6)
    t = (x - x_min) / span

    # Optional stretch along +X past a normalized threshold (e.g., lengthen barrel or blade).
    stretch = deform.get("stretch_x")
    if stretch is not None:
        s_start, s_factor = float(stretch[0]), float(stretch[1])
        x_pivot = x_min + s_start * span
        mask = pos[:, 0] > x_pivot
        pos[mask, 0] = x_pivot + (pos[mask, 0] - x_pivot) * s_factor
        x_min, x_max = float(pos[:, 0].min()), float(pos[:, 0].max())
        span = max(x_max - x_min, 1e-6)
        t = (pos[:, 0] - x_min) / span

    start_t = float(deform.get("start_t", 0.0))
    denom = max(1.0 - start_t, 1e-6)
    u = np.clip((t - start_t) / denom, 0.0, 1.0)

    taper_y = float(deform.get("taper_y", 0.0))
    if abs(taper_y) > 1e-6:
        pos[:, 1] *= np.maximum(1.0 + taper_y * u, 0.05)

    taper_z = float(deform.get("taper_z", 0.0))
    if abs(taper_z) > 1e-6:
        pos[:, 2] *= np.maximum(1.0 + taper_z * u, 0.05)

    twist_deg = float(deform.get("twist_x_deg", 0.0))
    if abs(twist_deg) > 1e-6:
        ang = np.radians(twist_deg) * u
        ca, sa = np.cos(ang), np.sin(ang)
        y0, z0 = pos[:, 1].copy(), pos[:, 2].copy()
        pos[:, 1] = ca * y0 - sa * z0
        pos[:, 2] = sa * y0 + ca * z0

    curve_y = float(deform.get("curve_y", 0.0))
    if abs(curve_y) > 1e-6:
        pos[:, 1] += curve_y * (u ** 2)

    curve_z = float(deform.get("curve_z", 0.0))
    if abs(curve_z) > 1e-6:
        pos[:, 2] += curve_z * (u ** 2)

    wave_y = deform.get("wave_y")
    if wave_y is not None:
        amp, cycles = float(wave_y[0]), float(wave_y[1])
        env = u * u * (3.0 - 2.0 * u)
        pos[:, 1] += amp * np.sin(2.0 * math.pi * cycles * u) * env

    wave_z = deform.get("wave_z")
    if wave_z is not None:
        amp, cycles = float(wave_z[0]), float(wave_z[1])
        env = u * u * (3.0 - 2.0 * u)
        pos[:, 2] += amp * np.sin(2.0 * math.pi * cycles * u) * env

    return pos


def select_objects(object_names, exclude=None, source_file="", slot_id=""):
    exclude_set = set(exclude or [])
    chosen = []
    seen = set()
    all_meshes = [o for o in bpy.data.objects if o.type == "MESH"]
    for pattern in object_names:
        if pattern in DENYLIST_OBJECTS or pattern.lower() in DENYLIST_OBJECTS:
            raise ValueError(
                f"Slot '{slot_id}': denylisted object '{pattern}' is forbidden "
                "(no blunt weapons, crossbows, or non-category props)"
            )
        if any(ch in pattern for ch in "*?[]"):
            matches = [o for o in all_meshes if fnmatch.fnmatch(o.name, pattern)]
        else:
            obj = bpy.data.objects.get(pattern)
            if obj is None:
                available = sorted(o.name for o in all_meshes)
                raise ValueError(f"Object '{pattern}' not found. Available meshes: {available}")
            matches = [obj]
        for o in matches:
            if o.name in exclude_set or o.name in seen:
                continue
            if o.name in DENYLIST_OBJECTS or o.name.lower() in DENYLIST_OBJECTS:
                raise ValueError(
                    f"Slot '{slot_id}': matched denylisted object '{o.name}' is forbidden"
                )
            if o.type != "MESH":
                raise ValueError(f"Object '{o.name}' is type {o.type}, expected MESH")
            chosen.append(o)
            seen.add(o.name)
    if not chosen:
        raise ValueError(f"No mesh objects matched {object_names}")
    if source_file and Path(source_file).name.lower() in MULTI_WEAPON_FILES and len(chosen) > 1:
        raise ValueError(
            f"Slot '{slot_id}': combining multiple weapons from '{Path(source_file).name}' "
            f"is forbidden (selected {[o.name for o in chosen]}, must be 1)"
        )
    return chosen


def recompute_deformed_normals(corners_pos, tri_count):
    """Compute flat/face normals for deformed triangles (shape: (tri_count, 3, 3))."""
    p0 = corners_pos[:, 0, :]
    p1 = corners_pos[:, 1, :]
    p2 = corners_pos[:, 2, :]
    n = np.cross(p1 - p0, p2 - p0)
    lens = np.linalg.norm(n, axis=1, keepdims=True)
    n = np.where(lens > 1e-12, n / np.maximum(lens, 1e-12), np.array([0.0, 0.0, 1.0]))
    return np.repeat(n[:, None, :], 3, axis=1)


def _box_triplanar_uv_for_tri(p0, p1, p2, lo, hi, zone):
    """Compute clean box/triplanar MD3 UVs (top-down) mapped into the zone quadrant of the authored atlas."""
    fn = np.cross(p1 - p0, p2 - p0)
    afn = np.abs(fn)
    span_x = max(float(hi[0] - lo[0]), 1e-6)
    span_y = max(float(hi[1] - lo[1]), 1e-6)
    span_z = max(float(hi[2] - lo[2]), 1e-6)

    u0, u1, v0, v1 = texture_author.ATLAS_ZONES.get(zone, texture_author.ATLAS_ZONES["metal"])
    uv_tri = []
    tile_x = max(1.0, span_x / max(span_z * 2.2, 0.12))
    for p in (p0, p1, p2):
        if afn[1] >= afn[0] and afn[1] >= afn[2]:
            uu = ((float(p[0]) - float(lo[0])) / span_x) * tile_x
            vv = 1.0 - (float(p[2]) - float(lo[2])) / span_z
        elif afn[2] >= afn[0] and afn[2] >= afn[1]:
            uu = ((float(p[0]) - float(lo[0])) / span_x) * tile_x
            vv = 0.25 if fn[2] >= 0.0 else 0.78
            vv = float(np.clip(vv + 0.18 * ((float(p[1]) - float(lo[1])) / span_y - 0.5), 0.02, 0.98))
        else:
            uu = (float(p[1]) - float(lo[1])) / span_y
            vv = 1.0 - (float(p[2]) - float(lo[2])) / span_z
        uu_mod = uu % 2.0
        uu_f = uu_mod if uu_mod <= 1.0 else (2.0 - uu_mod)
        vv_f = max(0.0, min(1.0, float(vv)))
        uv_tri.append((u0 + uu_f * (u1 - u0), v0 + vv_f * (v1 - v0)))
    return uv_tri


def extract_part(
    part,
    slot_id,
    slot_class,
    cache,
    loader,
    set_grade,
    slot_grade,
    tex_style,
    skins,
    skin_cache,
    source_lookup,
):
    source = cache / part["source_file"]
    if not source.is_file():
        raise FileNotFoundError(f"Missing source file for {slot_id}: {source}")
    loader.load(source)
    chosen = select_objects(
        part["object_names"],
        part.get("exclude_objects"),
        source_file=part["source_file"],
        slot_id=slot_id,
    )

    # Canonical weapon space = MD3 space: +X forward, +Y left, +Z up.
    fwd = Vector(part["source_forward"]).normalized()
    up = Vector(part["source_up"]).normalized()
    if abs(up.dot(fwd)) > 0.05:
        raise ValueError(f"Nonorthogonal source axes for {slot_id} ({part['source_file']})")
    left = up.cross(fwd).normalized()
    up_ortho = fwd.cross(left).normalized()
    basis = np.array([fwd, left, up_ortho], dtype=np.float64)
    origin = np.array(part.get("grip_point_source", [0.0, 0.0, 0.0]), dtype=np.float64)

    part_grade = merge_grade(set_grade, slot_grade, part.get("grade"))
    material_tint = part.get("material_tint")
    override_base_color = part.get("override_base_color")
    material_colors = part.get("material_colors", {})
    mapping = part.get("texture_map", {})
    decimate_ratio = part.get("decimate_ratio")
    force_authored = bool(tex_style.get("force_authored", False))
    mat_zones = tex_style.get("material_zones") or {}

    eval_records = []
    all_pts_list = []
    for obj in chosen:
        mod = None
        if decimate_ratio is not None and 0.0 < float(decimate_ratio) < 1.0:
            mod = obj.modifiers.new(name="_build_set_decimate", type="DECIMATE")
            mod.ratio = float(decimate_ratio)
        graph = bpy.context.evaluated_depsgraph_get()
        evaluated = obj.evaluated_get(graph)
        mesh = evaluated.to_mesh()
        mesh.calc_loop_triangles()

        world = np.array(evaluated.matrix_world, dtype=np.float64)
        orientation = basis @ world[:3, :3]
        normal_basis = np.linalg.inv(orientation).T
        positions = np.asarray([v.co[:] for v in mesh.vertices], dtype=np.float64) @ orientation.T
        positions += basis @ (world[:3, 3] - origin)
        normals = np.asarray([v.vector[:] for v in mesh.corner_normals], dtype=np.float64) @ normal_basis.T
        normals /= np.maximum(np.linalg.norm(normals, axis=1, keepdims=True), 1e-12)
        all_pts_list.append(positions)
        eval_records.append((obj, mod, evaluated, mesh, positions, normals, orientation))

    combined_pts = np.concatenate(all_pts_list, axis=0)
    bbox_lo = combined_pts.min(axis=0)
    bbox_hi = combined_pts.max(axis=0)

    # Collect raw triangles in canonical MD3 space (before part-level transforms).
    tri_pos = []
    tri_norm = []
    tri_uv = []
    tri_skin = []
    used_objects = []

    atlas_skin_path = None
    grade_key = json.dumps(
        [part_grade, material_tint, override_base_color, tex_style], sort_keys=True
    )

    for obj, mod, evaluated, mesh, positions, normals, orientation in eval_records:
        texcoords = mesh.uv_layers.active
        mirrored = np.linalg.det(orientation) < 0

        for tri in mesh.loop_triangles:
            slot_idx = tri.material_index
            mat = obj.material_slots[slot_idx].material if slot_idx < len(obj.material_slots) else None
            mat_name = mat.name if mat else ""
            override = mapping.get(mat_name, mapping.get(obj.name, mapping.get("*")))
            mat_base_color = material_colors.get(
                mat_name, material_colors.get(obj.name, material_colors.get("*", override_base_color))
            )

            image = None
            if not force_authored:
                if override and isinstance(override, str) and override.startswith("packed:"):
                    img_name = override[len("packed:") :]
                    image = bpy.data.images.get(img_name)
                    if image is None:
                        raise ValueError(
                            f"Packed image '{img_name}' not found in {source.name}. "
                            f"Available: {sorted(bpy.data.images.keys())}"
                        )
                elif override:
                    image = bpy.data.images.load(str(cache / override), check_existing=True)
                else:
                    image = base_color_image(mat)

            loops = list(tri.loops)
            if mirrored:
                loops.reverse()
            p_tri = [positions[mesh.loops[lp].vertex_index] for lp in loops]
            n_tri = [normals[lp] for lp in loops]
            centroid = (p_tri[0] + p_tri[1] + p_tri[2]) / 3.0

            use_authored_atlas = (image is None) or (texcoords is None) or force_authored
            if use_authored_atlas:
                if atlas_skin_path is None:
                    atlas_skin_path = authored_atlas_skin(tex_style, part_grade, skins, skin_cache)
                skin = atlas_skin_path
                zone = mat_zones.get(
                    mat_name,
                    mat_zones.get(
                        obj.name,
                        texture_author.classify_material_zone(
                            mat_name,
                            centroid,
                            float(bbox_lo[0]),
                            float(bbox_hi[0]),
                            float(bbox_lo[2]),
                            float(bbox_hi[2]),
                            slot_class,
                        ),
                    ),
                )
                uv_tri = _box_triplanar_uv_for_tri(p_tri[0], p_tri[1], p_tri[2], bbox_lo, bbox_hi, zone)
            else:
                zone_hint = mat_zones.get(mat_name, tex_style.get("zone_hint", "metal"))
                key = (
                    str(source.resolve()),
                    mat_name,
                    override,
                    grade_key,
                    zone_hint,
                    tuple(mat_base_color) if mat_base_color else None,
                )
                if key not in skin_cache:
                    data = graded_skin(
                        mat,
                        image,
                        part_grade,
                        material_tint=material_tint,
                        override_base_color=mat_base_color,
                        tex_style=tex_style,
                        zone_hint=zone_hint,
                        seed_key=f"{slot_id}:{mat_name}",
                    )
                    digest = hashlib.sha256(data).hexdigest()[:20]
                    skin_path = f"skins/{digest}.tga"
                    skin_cache[key] = skin_path
                    skins[skin_path] = data
                skin = skin_cache[key]
                uv_tri = []
                for lp in loops:
                    uv = texcoords.data[lp].uv[:]
                    uv_tri.append((uv[0], 1.0 - uv[1]))

            tri_pos.append(p_tri)
            tri_norm.append(n_tri)
            tri_uv.append(uv_tri)
            tri_skin.append(skin)

        used_objects.append(obj.name)
        evaluated.to_mesh_clear()
        if mod is not None:
            obj.modifiers.remove(mod)

    if not tri_pos:
        raise ValueError(f"Part produced zero triangles for {slot_id} ({part['source_file']})")

    pos_arr = np.asarray(tri_pos, dtype=np.float64)    # (T, 3, 3)
    norm_arr = np.asarray(tri_norm, dtype=np.float64)  # (T, 3, 3)
    uv_arr = np.asarray(tri_uv, dtype=np.float64)      # (T, 3, 2)

    # Optional per-part length normalization (in metres) before local transforms,
    # making cross-source kitbashing scale-consistent.
    norm_len = part.get("normalize_length")
    if norm_len is not None:
        span_x = float(np.ptp(pos_arr[:, :, 0]))
        if span_x < 1e-6:
            span_x = float(max(np.ptp(pos_arr[:, :, 1]), np.ptp(pos_arr[:, :, 2]), 1e-6))
        pos_arr *= float(norm_len) / span_x

    # Local non-uniform scale in MD3 weapon space (+X fwd, +Y left, +Z up)
    local_scale = part.get("local_scale")
    flip_winding = False
    if local_scale is not None:
        sc = np.asarray(local_scale, dtype=np.float64)
        if sc.shape != (3,):
            raise ValueError(f"local_scale must have 3 floats for {slot_id}")
        pos_arr *= sc[None, None, :]
        inv_sc = np.where(np.abs(sc) > 1e-9, 1.0 / sc, 1.0)
        norm_arr *= inv_sc[None, None, :]
        norm_arr /= np.maximum(np.linalg.norm(norm_arr, axis=2, keepdims=True), 1e-12)
        if np.prod(sc) < 0:
            flip_winding = not flip_winding

    # Parametric deformations (taper, curve, wave, stretch, twist)
    deform = part.get("deform")
    if deform:
        flat_pos = pos_arr.reshape(-1, 3)
        flat_pos = apply_deform(flat_pos, deform)
        pos_arr = flat_pos.reshape(pos_arr.shape)
        norm_arr = recompute_deformed_normals(pos_arr, len(pos_arr))

    # Local rotation (degrees, XYZ Euler in MD3 weapon space)
    local_rot = part.get("local_rot_deg")
    if local_rot is not None:
        rmat = euler_xyz_matrix(local_rot)
        pos_arr = pos_arr @ rmat.T
        norm_arr = norm_arr @ rmat.T
        norm_arr /= np.maximum(np.linalg.norm(norm_arr, axis=2, keepdims=True), 1e-12)

    # Optional mirror (single axis or list of axes)
    mirror = part.get("mirror")
    if mirror:
        axes = [mirror] if isinstance(mirror, str) else list(mirror)
        for ax_name in axes:
            ax = AXIS_MAP[ax_name.lower()]
            pos_arr[:, :, ax] *= -1.0
            norm_arr[:, :, ax] *= -1.0
            flip_winding = not flip_winding

    # Local offset in MD3 weapon space
    local_offset = part.get("local_offset")
    if local_offset is not None:
        off = np.asarray(local_offset, dtype=np.float64)
        pos_arr += off[None, None, :]

    if flip_winding:
        pos_arr = pos_arr[:, ::-1, :]
        norm_arr = norm_arr[:, ::-1, :]
        uv_arr = uv_arr[:, ::-1, :]

    # Optional bilateral mirror duplication (keeps original + adds mirrored copy)
    mirror_dup = part.get("mirror_duplicate")
    if mirror_dup:
        ax = AXIS_MAP[mirror_dup.lower()]
        m_pos = pos_arr.copy()
        m_norm = norm_arr.copy()
        m_pos[:, :, ax] *= -1.0
        m_norm[:, :, ax] *= -1.0
        m_pos = m_pos[:, ::-1, :]
        m_norm = m_norm[:, ::-1, :]
        m_uv = uv_arr[:, ::-1, :]
        pos_arr = np.concatenate([pos_arr, m_pos], axis=0)
        norm_arr = np.concatenate([norm_arr, m_norm], axis=0)
        uv_arr = np.concatenate([uv_arr, m_uv], axis=0)
        tri_skin = tri_skin + list(tri_skin)

    source_page = part.get("source_page") or source_lookup.get(part["source_file"], "")
    provenance = {
        "source_page": source_page,
        "source_file": part["source_file"],
        "source_sha256": loader.sha256(source),
        "source_objects": used_objects,
        "triangles": int(len(pos_arr)),
    }
    return pos_arr, norm_arr, uv_arr, tri_skin, provenance


def _smoothstep(t):
    t = max(0.0, min(1.0, float(t)))
    return t * t * (3.0 - 2.0 * t)


def _eval_piecewise(keys, t):
    if t <= keys[0][0]:
        return keys[0][1]
    for (t0, v0), (t1, v1) in zip(keys, keys[1:]):
        if t <= t1:
            u = (t - t0) / max(t1 - t0, 1e-9)
            return v0 + (v1 - v0) * u
    return keys[-1][1]


def _rot_x_mat(rad):
    c, s = math.cos(rad), math.sin(rad)
    return np.array([[1.0, 0.0, 0.0], [0.0, c, -s], [0.0, s, c]], dtype=np.float64)


def _rot_y_mat(rad):
    c, s = math.cos(rad), math.sin(rad)
    return np.array([[c, 0.0, s], [0.0, 1.0, 0.0], [-s, 0.0, c]], dtype=np.float64)


def _concat_meshes(parts):
    """Concatenate list of (pos, norm, uv, tris) tuples into one surface tuple."""
    all_p, all_n, all_uv, all_t = [], [], [], []
    v_off = 0
    for p, n, uv, t in parts:
        all_p.append(np.asarray(p, dtype=np.float64))
        all_n.append(np.asarray(n, dtype=np.float64))
        all_uv.append(np.asarray(uv, dtype=np.float64))
        all_t.append(np.asarray(t, dtype=np.int32) + v_off)
        v_off += len(p)
    return (
        np.concatenate(all_p, axis=0),
        np.concatenate(all_n, axis=0),
        np.concatenate(all_uv, axis=0),
        np.concatenate(all_t, axis=0),
    )


def _make_box(cx, cy, cz, sx, sy, sz, v_range=(0.05, 0.65)):
    """CCW outward-facing box centered at (cx, cy, cz) with full extents (sx, sy, sz)."""
    hx, hy, hz = sx * 0.5, sy * 0.5, sz * 0.5
    v0, v1 = v_range
    faces = [
        # (normal, 4 corners CCW when viewed from outside)
        ((1, 0, 0), [(hx, -hy, -hz), (hx, hy, -hz), (hx, hy, hz), (hx, -hy, hz)]),
        ((-1, 0, 0), [(-hx, hy, -hz), (-hx, -hy, -hz), (-hx, -hy, hz), (-hx, hy, hz)]),
        ((0, 1, 0), [(hx, hy, -hz), (-hx, hy, -hz), (-hx, hy, hz), (hx, hy, hz)]),
        ((0, -1, 0), [(-hx, -hy, -hz), (hx, -hy, -hz), (hx, -hy, hz), (-hx, -hy, hz)]),
        ((0, 0, 1), [(-hx, -hy, hz), (hx, -hy, hz), (hx, hy, hz), (-hx, hy, hz)]),
        ((0, 0, -1), [(-hx, hy, -hz), (hx, hy, -hz), (hx, -hy, -hz), (-hx, -hy, -hz)]),
    ]
    pos, norm, uv, tris = [], [], [], []
    base = 0
    for n, corners in faces:
        for (px, py, pz), (uu, vv) in zip(corners, [(0.05, v0), (0.95, v0), (0.95, v1), (0.05, v1)]):
            pos.append([cx + px, cy + py, cz + pz])
            norm.append(list(n))
            uv.append([uu, vv])
        tris.append([base, base + 1, base + 2])
        tris.append([base, base + 2, base + 3])
        base += 4
    return (
        np.asarray(pos, dtype=np.float64),
        np.asarray(norm, dtype=np.float64),
        np.asarray(uv, dtype=np.float64),
        np.asarray(tris, dtype=np.int32),
    )


def _make_tube_segment(p0, p1, r0, r1=None, segs=10, caps=True, v_range=(0.08, 0.62)):
    """CCW outward-facing tapered cylinder/tube from p0 to p1."""
    if r1 is None:
        r1 = r0
    p0 = np.asarray(p0, dtype=np.float64)
    p1 = np.asarray(p1, dtype=np.float64)
    axis = p1 - p0
    length = float(np.linalg.norm(axis))
    if length < 1e-8:
        axis = np.array([1.0, 0.0, 0.0], dtype=np.float64)
    else:
        axis = axis / length
    ref = np.array([0.0, 0.0, 1.0]) if abs(axis[2]) < 0.9 else np.array([0.0, 1.0, 0.0])
    u_vec = np.cross(ref, axis)
    u_vec /= np.linalg.norm(u_vec)
    v_vec = np.cross(axis, u_vec)

    v0, v1 = v_range
    angles = np.linspace(0.0, 2.0 * math.pi, segs, endpoint=False)
    cos_a, sin_a = np.cos(angles), np.sin(angles)

    pos, norm, uv, tris = [], [], [], []
    # Side ring 0 (at p0) and ring 1 (at p1)
    for k in range(segs):
        radial = cos_a[k] * u_vec + sin_a[k] * v_vec
        pos.append(p0 + r0 * radial)
        norm.append(radial)
        uv.append([k / float(segs), v0])
    for k in range(segs):
        radial = cos_a[k] * u_vec + sin_a[k] * v_vec
        pos.append(p1 + r1 * radial)
        norm.append(radial)
        uv.append([k / float(segs), v1])
    # Winding: u_vec x v_vec = axis, so (p0[k], p0[k+1], p1[k+1]) has outward normal!
    # Wait: (p0[k+1]-p0[k]) is +tangent, (p1[k]-p0[k]) is +axis; tangent x axis = +radial (outward)!
    for k in range(segs):
        kn = (k + 1) % segs
        a, b, c, d = k, kn, segs + kn, segs + k
        tris.append([a, b, c])
        tris.append([a, c, d])

    if caps:
        # Cap at p0 (normal = -axis)
        c0 = len(pos)
        pos.append(p0)
        norm.append(-axis)
        uv.append([0.5, 0.5 * (v0 + v1)])
        r0_start = len(pos)
        for k in range(segs):
            radial = cos_a[k] * u_vec + sin_a[k] * v_vec
            pos.append(p0 + r0 * radial)
            norm.append(-axis)
            uv.append([0.5 + 0.4 * cos_a[k], 0.5 * (v0 + v1)])
        for k in range(segs):
            kn = (k + 1) % segs
            tris.append([c0, r0_start + kn, r0_start + k])

        # Cap at p1 (normal = +axis)
        c1 = len(pos)
        pos.append(p1)
        norm.append(axis)
        uv.append([0.5, 0.5 * (v0 + v1)])
        r1_start = len(pos)
        for k in range(segs):
            radial = cos_a[k] * u_vec + sin_a[k] * v_vec
            pos.append(p1 + r1 * radial)
            norm.append(axis)
            uv.append([0.5 + 0.4 * cos_a[k], 0.5 * (v0 + v1)])
        for k in range(segs):
            kn = (k + 1) % segs
            tris.append([c1, r1_start + k, r1_start + kn])

    return (
        np.asarray(pos, dtype=np.float64),
        np.asarray(norm, dtype=np.float64),
        np.asarray(uv, dtype=np.float64),
        np.asarray(tris, dtype=np.int32),
    )


def _make_fluted_drum(capacity, r_out, length):
    """Build a crisp N-chamber fluted revolver drum centered at local (0, 0, 0) along +X."""
    segs = max(24, capacity * 6)
    hx = length * 0.5
    rim = min(0.0055, length * 0.14)
    # Axial profile: rear face rim -> rear flute shoulder -> front flute shoulder -> front rim
    xs = [-hx, -hx + rim, hx - rim, hx]
    flute_weights = [0.0, 1.0, 1.0, 0.0]

    angles = np.linspace(0.0, 2.0 * math.pi, segs, endpoint=False)
    # Chamber centers sit at k * 2*pi/N; flutes are carved halfway between chambers!
    phase = angles * capacity
    # -cos(phase) is +1 between chambers (flute center), -1 at chamber lobes
    flute_depth = np.clip(-np.cos(phase), 0.0, 1.0) ** 1.4
    flute_cut = 0.145 * r_out

    pos, norm, uv, tris = [], [], [], []
    ring_offsets = []
    for ri, (x_val, fw) in enumerate(zip(xs, flute_weights)):
        ring_offsets.append(len(pos))
        v_coord = 0.06 + 0.58 * (ri / float(len(xs) - 1))
        for k, ang in enumerate(angles):
            r = r_out - fw * flute_cut * flute_depth[k]
            cy = math.cos(ang)
            cz = math.sin(ang)
            pos.append([x_val, r * cy, r * cz])
            norm.append([0.0, cy, cz])
            uv.append([k / float(segs), v_coord])

    # Connect rings (axis is +X, u=+Y, v=+Z -> u x v = +X, so (r0[k], r0[k+1], r1[k+1]) is outward!)
    for ri in range(len(xs) - 1):
        o0 = ring_offsets[ri]
        o1 = ring_offsets[ri + 1]
        for k in range(segs):
            kn = (k + 1) % segs
            tris.append([o0 + k, o0 + kn, o1 + kn])
            tris.append([o0 + k, o1 + kn, o1 + k])

    # Rear cap (-X) and front cap (+X)
    for x_val, n_sign, flip in [(-hx, -1.0, True), (hx, 1.0, False)]:
        c_idx = len(pos)
        pos.append([x_val, 0.0, 0.0])
        norm.append([n_sign, 0.0, 0.0])
        uv.append([0.5, 0.35])
        start = len(pos)
        for k, ang in enumerate(angles):
            cy, cz = math.cos(ang), math.sin(ang)
            pos.append([x_val, r_out * cy, r_out * cz])
            norm.append([n_sign, 0.0, 0.0])
            uv.append([0.5 + 0.4 * cy, 0.35 + 0.25 * cz])
        for k in range(segs):
            kn = (k + 1) % segs
            if flip:
                tris.append([c_idx, start + kn, start + k])
            else:
                tris.append([c_idx, start + k, start + kn])

    parts = [
        (
            np.asarray(pos, dtype=np.float64),
            np.asarray(norm, dtype=np.float64),
            np.asarray(uv, dtype=np.float64),
            np.asarray(tris, dtype=np.int32),
        )
    ]

    # N rear chamber bores (dark recess) + brass cartridge rim collars + front muzzle chambers
    r_ch = r_out * 0.61
    bore_r = min(r_out * 0.23, (math.pi * r_ch / capacity) * 0.72)
    rim_r = bore_r * 1.18
    for k in range(capacity):
        ang = k * (2.0 * math.pi / capacity)
        cy = r_ch * math.cos(ang)
        cz = r_ch * math.sin(ang)
        # Rear brass cartridge rim
        parts.append(
            _make_tube_segment(
                [-hx - 0.0022, cy, cz],
                [-hx + 0.0010, cy, cz],
                rim_r,
                rim_r,
                segs=8,
                caps=True,
                v_range=(0.73, 0.83),
            )
        )
        # Rear recessed dark bore / primer cup
        parts.append(
            _make_tube_segment(
                [-hx - 0.0028, cy, cz],
                [-hx - 0.0012, cy, cz],
                bore_r * 0.78,
                bore_r * 0.78,
                segs=8,
                caps=True,
                v_range=(0.90, 0.98),
            )
        )
        # Front chamber bore face (dark)
        parts.append(
            _make_tube_segment(
                [hx - 0.0010, cy, cz],
                [hx + 0.0015, cy, cz],
                bore_r * 0.86,
                bore_r * 0.86,
                segs=8,
                caps=True,
                v_range=(0.90, 0.98),
            )
        )

    # Central ratchet star hub (rear) + ejector rod (front) + brass ejector knob
    parts.append(
        _make_tube_segment(
            [-hx - 0.0045, 0.0, 0.0],
            [hx + 0.032, 0.0, 0.0],
            r_out * 0.18,
            r_out * 0.14,
            segs=8,
            caps=True,
            v_range=(0.15, 0.55),
        )
    )
    parts.append(
        _make_tube_segment(
            [hx + 0.028, 0.0, 0.0],
            [hx + 0.037, 0.0, 0.0],
            r_out * 0.24,
            r_out * 0.22,
            segs=8,
            caps=True,
            v_range=(0.73, 0.83),
        )
    )
    return _concat_meshes(parts)


def _transform_surface(pos, norm, pivot, rot_mat, translation):
    """Apply rigid transform: p' = pivot + (p - pivot) @ rot_mat.T + translation."""
    p_out = (pos - pivot) @ rot_mat.T + pivot + translation
    n_out = norm @ rot_mat.T
    n_out /= np.maximum(np.linalg.norm(n_out, axis=1, keepdims=True), 1e-12)
    return p_out, n_out


def _bmesh_from_tris(pos_arr, uv_arr, tri_skins):
    """Build a welded BMesh with UV layer and per-face skin_index from (T, 3, 3) triangle arrays."""
    unique_skins = []
    skin_to_idx = {}
    for s in tri_skins:
        if s not in skin_to_idx:
            skin_to_idx[s] = len(unique_skins)
            unique_skins.append(s)

    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")
    skin_layer = bm.faces.layers.int.new("skin_idx")

    # Weld vertices within 1e-5 m so BMesh bisect / Boolean sees a connected surface.
    vert_map = {}
    for i in range(len(pos_arr)):
        fverts = []
        for k in range(3):
            p = pos_arr[i, k]
            vkey = (round(float(p[0]) * 1e5), round(float(p[1]) * 1e5), round(float(p[2]) * 1e5))
            v = vert_map.get(vkey)
            if v is None:
                v = bm.verts.new((float(p[0]), float(p[1]), float(p[2])))
                vert_map[vkey] = v
            fverts.append(v)
        if fverts[0] == fverts[1] or fverts[1] == fverts[2] or fverts[2] == fverts[0]:
            continue
        try:
            face = bm.faces.new(fverts)
        except ValueError:
            continue
        sidx = skin_to_idx[tri_skins[i]]
        face[skin_layer] = sidx
        face.material_index = sidx
        for lp, k in zip(face.loops, range(3)):
            # Store Blender bottom-left UV (1 - v_md3) so MD3 conversion stays consistent.
            lp[uv_layer].uv = (float(uv_arr[i, k, 0]), 1.0 - float(uv_arr[i, k, 1]))

    bm.verts.ensure_lookup_table()
    bm.faces.ensure_lookup_table()
    return bm, uv_layer, skin_layer, unique_skins


def _tris_from_bmesh(bm, uv_layer, skin_layer, unique_skins, fallback_skin):
    """Triangulate a BMesh and extract (pos_arr, norm_arr, uv_arr, tri_skins) in MD3 convention."""
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bm.normal_update()
    tri_pos, tri_norm, tri_uv, tri_skin = [], [], [], []
    for face in bm.faces:
        if len(face.loops) != 3:
            continue
        pts = [np.array(lp.vert.co[:], dtype=np.float64) for lp in face.loops]
        # Skip degenerate zero-area triangles
        area2 = float(np.linalg.norm(np.cross(pts[1] - pts[0], pts[2] - pts[0])))
        if area2 < 1e-12:
            continue
        fn = np.array(face.normal[:], dtype=np.float64)
        fn_len = float(np.linalg.norm(fn))
        if fn_len < 1e-12:
            fn = np.cross(pts[1] - pts[0], pts[2] - pts[0])
            fn /= max(float(np.linalg.norm(fn)), 1e-12)
        else:
            fn /= fn_len
        uvs = [(float(lp[uv_layer].uv[0]), 1.0 - float(lp[uv_layer].uv[1])) for lp in face.loops]
        sidx = face[skin_layer] if skin_layer is not None else face.material_index
        skin = unique_skins[sidx] if 0 <= sidx < len(unique_skins) else fallback_skin
        tri_pos.append(pts)
        tri_norm.append([fn, fn, fn])
        tri_uv.append(uvs)
        tri_skin.append(skin)
    if not tri_pos:
        return (
            np.zeros((0, 3, 3), dtype=np.float64),
            np.zeros((0, 3, 3), dtype=np.float64),
            np.zeros((0, 3, 2), dtype=np.float64),
            [],
        )
    return (
        np.asarray(tri_pos, dtype=np.float64),
        np.asarray(tri_norm, dtype=np.float64),
        np.asarray(tri_uv, dtype=np.float64),
        tri_skin,
    )


def apply_extend_pole(pos_arr, norm_arr, uv_arr, tri_skins, cfg, target_length_m, mech_skin):
    """Extend a polearm shaft cleanly via BMesh bisection while keeping the blade head undistorted."""
    final_len = float(cfg.get("target_length_m", target_length_m))
    head_split_frac = float(cfg.get("head_split_frac", 0.68))
    head_scale = float(cfg.get("head_scale", 1.0))
    shaft_radius_scale = float(cfg.get("shaft_radius_scale", 1.0))
    grip_frac = float(cfg.get("grip_frac", 0.36))
    grip_swell = float(cfg.get("grip_swell", 0.14))
    add_ferrule = bool(cfg.get("ferrule_cap", True))

    # Step 1: Uniformly scale source mesh to a natural head-sized baseline before stretching the shaft.
    raw_span = max(float(np.ptp(pos_arr[:, :, 0])), 1e-6)
    if cfg.get("head_length_m") is not None:
        base_scale = float(cfg["head_length_m"]) / max(raw_span * max(1.0 - head_split_frac, 0.08), 1e-6)
    else:
        base_len = float(cfg.get("base_length_m", min(final_len, 0.72)))
        base_scale = (base_len / raw_span) * head_scale
    pos = pos_arr * base_scale

    x_min = float(pos[:, :, 0].min())
    x_max = float(pos[:, :, 0].max())
    span = max(x_max - x_min, 1e-6)
    if cfg.get("head_split_x") is not None:
        x_split = float(cfg["head_split_x"])
    else:
        x_split = x_min + head_split_frac * span

    # Step 2: Bisect the shaft in BMesh at 8 x-stations so even low-poly shafts stretch & swell smoothly.
    bm, uv_layer, skin_layer, unique_skins = _bmesh_from_tris(pos, uv_arr, tri_skins)
    if x_split > x_min + 1e-4:
        for frac in np.linspace(0.08, 0.96, 8):
            x_cut = x_min + float(frac) * (x_split - x_min)
            geom = bm.verts[:] + bm.edges[:] + bm.faces[:]
            bmesh.ops.bisect_plane(
                bm,
                geom=geom,
                dist=1e-5,
                plane_co=(x_cut, 0.0, 0.0),
                plane_no=(1.0, 0.0, 0.0),
                clear_inner=False,
                clear_outer=False,
            )

    # Step 3: Compute shaft centerline & stretch shaft vertices while translating head rigidly.
    bm.verts.ensure_lookup_table()
    shaft_verts = [v for v in bm.verts if v.co.x < x_split - 1e-5]
    if shaft_verts:
        cy = float(np.median([v.co.y for v in shaft_verts]))
        cz = float(np.median([v.co.z for v in shaft_verts]))
    else:
        cy, cz = 0.0, 0.0

    head_len = max(x_max - x_split, 0.02)
    ferrule_ext = 0.048 if add_ferrule else 0.0
    shaft_target_len = max(0.35, final_len - head_len - ferrule_ext)
    x_butt_new = -grip_frac * final_len + ferrule_ext
    x_split_new = x_butt_new + shaft_target_len
    dx_head = x_split_new - x_split
    old_shaft_span = max(x_split - x_min, 1e-6)

    for v in bm.verts:
        vx = float(v.co.x)
        if vx >= x_split - 1e-5:
            v.co.x = vx + dx_head
        else:
            s = max(0.0, min(1.0, (vx - x_min) / old_shaft_span))
            x_new = x_butt_new + s * shaft_target_len
            v.co.x = x_new
            # Smoothly fade radial modulation near x_split so the head socket stays exact.
            head_fade = _smoothstep(min(1.0, (1.0 - s) / 0.14))
            swell = 1.0 + grip_swell * math.exp(-((x_new / 0.11) ** 2)) * head_fade
            rad_sc = (1.0 + (shaft_radius_scale - 1.0) * head_fade) * swell
            v.co.y = cy + (float(v.co.y) - cy) * rad_sc
            v.co.z = cz + (float(v.co.z) - cz) * rad_sc

    out_pos, out_norm, out_uv, out_skins = _tris_from_bmesh(
        bm, uv_layer, skin_layer, unique_skins, tri_skins[0]
    )
    bm.free()

    # Step 4: Add tapered metallic butt ferrule cap at x_butt_new.
    if add_ferrule and len(out_pos) > 0:
        flat_p = out_pos.reshape(-1, 3)
        butt_mask = flat_p[:, 0] <= x_butt_new + 0.06
        if np.any(butt_mask):
            bp = flat_p[butt_mask]
            r_est = float(np.percentile(np.hypot(bp[:, 1] - cy, bp[:, 2] - cz), 75))
            r_butt = max(0.011, min(0.028, r_est * 1.12))
        else:
            r_butt = 0.016
        ferrule_parts = [
            _make_tube_segment(
                [x_butt_new - 0.048, cy, cz],
                [x_butt_new + 0.020, cy, cz],
                r_butt * 0.86,
                r_butt * 1.04,
                segs=10,
                caps=True,
                v_range=(0.12, 0.62),
            ),
            # Brass collar ring at top of ferrule
            _make_tube_segment(
                [x_butt_new + 0.016, cy, cz],
                [x_butt_new + 0.032, cy, cz],
                r_butt * 1.10,
                r_butt * 1.08,
                segs=10,
                caps=True,
                v_range=(0.73, 0.83),
            ),
        ]
        fp, fn, fuv, ft = _concat_meshes(ferrule_parts)
        f_pos = fp[ft]
        f_norm = fn[ft]
        f_uv = fuv[ft]
        out_pos = np.concatenate([out_pos, f_pos], axis=0)
        out_norm = np.concatenate([out_norm, f_norm], axis=0)
        out_uv = np.concatenate([out_uv, f_uv], axis=0)
        out_skins = out_skins + [mech_skin] * len(ft)

    return out_pos, out_norm, out_uv, out_skins


def apply_blade_reshape(pos_arr, norm_arr, cfg):
    """Reshape a sword blade region (x > guard_split_x) for distinct single-mesh silhouettes."""
    pos = pos_arr.copy()
    x = pos[:, :, 0]
    x_min, x_max = float(x.min()), float(x.max())
    span = max(x_max - x_min, 1e-6)
    if cfg.get("guard_split_x") is not None:
        g_x = float(cfg["guard_split_x"])
    else:
        g_x = x_min + float(cfg.get("guard_split_frac", 0.24)) * span

    # Optional crossguard flare/trim around guard_split_x
    g_scale = cfg.get("guard_scale_yz")
    if g_scale is not None:
        if isinstance(g_scale, (int, float)):
            gsy, gsz = float(g_scale), float(g_scale)
        else:
            gsy, gsz = float(g_scale[0]), float(g_scale[1])
        band = max(0.045 * span, 0.025)
        gw = np.exp(-(((pos[:, :, 0] - g_x) / band) ** 2))
        pos[:, :, 1] *= 1.0 + (gsy - 1.0) * gw
        pos[:, :, 2] *= 1.0 + (gsz - 1.0) * gw

    blade_mask = pos[:, :, 0] > g_x
    if np.any(blade_mask):
        b_pts = pos[blade_mask]
        cy = float(np.median(b_pts[:, 1]))
        cz = float(np.median(b_pts[:, 2]))
        ptp_y = float(np.ptp(b_pts[:, 1]))
        ptp_z = float(np.ptp(b_pts[:, 2]))
        width_ax = 2 if ptp_z >= ptp_y else 1
        thick_ax = 1 if width_ax == 2 else 2
        c_w = cz if width_ax == 2 else cy
        c_t = cy if thick_ax == 1 else cz

        blade_span = max(float(b_pts[:, 0].max()) - g_x, 1e-6)
        u = np.clip((pos[:, :, 0] - g_x) / blade_span, 0.0, 1.0)
        env = np.clip(u / 0.10, 0.0, 1.0)

        len_sc = float(cfg.get("blade_length_scale", 1.0))
        if abs(len_sc - 1.0) > 1e-6:
            pos[:, :, 0] = np.where(blade_mask, g_x + (pos[:, :, 0] - g_x) * len_sc, pos[:, :, 0])

        w_sc = float(cfg.get("blade_width_scale", 1.0))
        t_sc = float(cfg.get("blade_thick_scale", 1.0))
        tip_taper = float(cfg.get("tip_taper", 0.0))
        w_mult = (1.0 + (w_sc - 1.0) * env) * np.maximum(0.08, 1.0 - tip_taper * (u ** 1.4) * env)
        t_mult = 1.0 + (t_sc - 1.0) * env

        pos[:, :, width_ax] = np.where(
            blade_mask, c_w + (pos[:, :, width_ax] - c_w) * w_mult, pos[:, :, width_ax]
        )
        pos[:, :, thick_ax] = np.where(
            blade_mask, c_t + (pos[:, :, thick_ax] - c_t) * t_mult, pos[:, :, thick_ax]
        )

        belly_z = float(cfg.get("belly_z", 0.0))
        if abs(belly_z) > 1e-6:
            pos[:, :, 2] += np.where(blade_mask, belly_z * np.sin(math.pi * u) * env, 0.0)

        curve_z = float(cfg.get("curve_z", 0.0))
        if abs(curve_z) > 1e-6:
            pos[:, :, 2] += np.where(blade_mask, curve_z * (u ** 2), 0.0)

    return pos, recompute_deformed_normals(pos, len(pos))


def apply_barrel_reshape(pos_arr, norm_arr, cfg):
    """Reshape barrel & receiver body of a pistol or rifle without distorting cylinder/lever fit."""
    pos = pos_arr.copy()
    x = pos[:, :, 0]
    x_min, x_max = float(x.min()), float(x.max())
    span = max(x_max - x_min, 1e-6)
    if cfg.get("barrel_split_x") is not None:
        b_x = float(cfg["barrel_split_x"])
    else:
        b_x = x_min + float(cfg.get("barrel_split_frac", 0.50)) * span

    # Optional body_scale [sx, sy, sz] applied to receiver/stock (x <= b_x), shifting barrel seamlessly.
    body_scale = cfg.get("body_scale")
    if body_scale is not None:
        bs = [float(v) for v in body_scale]
        if len(bs) != 3:
            raise ValueError("barrel_reshape.body_scale must be [sx, sy, sz]")
        bsx, bsy, bsz = bs
        dx_shift = b_x * (bsx - 1.0)
        trans_w = max(0.018, 0.04 * span)
        # Smoothly blend Y/Z body scale into barrel across trans_w
        body_w = np.clip((b_x + trans_w - pos[:, :, 0]) / (2.0 * trans_w), 0.0, 1.0)
        body_w = body_w * body_w * (3.0 - 2.0 * body_w)
        is_body = pos[:, :, 0] <= b_x
        pos[:, :, 0] = np.where(is_body, pos[:, :, 0] * bsx, pos[:, :, 0] + dx_shift)
        pos[:, :, 1] *= 1.0 + (bsy - 1.0) * body_w
        pos[:, :, 2] *= 1.0 + (bsz - 1.0) * body_w
        b_x = b_x * bsx

    barrel_mask = pos[:, :, 0] > b_x
    if np.any(barrel_mask):
        b_pts = pos[barrel_mask]
        cy = float(np.median(b_pts[:, 1]))
        cz = float(np.median(b_pts[:, 2]))
        barrel_span = max(float(b_pts[:, 0].max()) - b_x, 1e-6)
        u = np.clip((pos[:, :, 0] - b_x) / barrel_span, 0.0, 1.0)
        env = np.clip(u / 0.14, 0.0, 1.0)

        len_sc = float(cfg.get("barrel_length_scale", 1.0))
        if abs(len_sc - 1.0) > 1e-6:
            pos[:, :, 0] = np.where(barrel_mask, b_x + (pos[:, :, 0] - b_x) * len_sc, pos[:, :, 0])

        r_sc = float(cfg.get("barrel_radius_scale", 1.0))
        flare = float(cfg.get("muzzle_flare", 0.0))
        flare_u = np.clip((u - 0.65) / 0.35, 0.0, 1.0)
        rad_mult = (1.0 + (r_sc - 1.0) * env) * (1.0 + flare * (flare_u ** 2))
        pos[:, :, 1] = np.where(barrel_mask, cy + (pos[:, :, 1] - cy) * rad_mult, pos[:, :, 1])
        pos[:, :, 2] = np.where(barrel_mask, cz + (pos[:, :, 2] - cz) * rad_mult, pos[:, :, 2])

    return pos, recompute_deformed_normals(pos, len(pos))


def compute_pistol_cylinder_layout(slot, base_pts):
    """Compute canonical revolver cylinder anchor, radius, length, scale, and capacity for a pistol."""
    slot_id = slot["slot_id"]
    ns_info = NIGHT_STUDY_MAP.get(slot_id)
    capacity = int(slot.get("capacity") or (ns_info[2] if ns_info and ns_info[2] else 6))
    base_r = PISTOL_DRUM_RADII.get(capacity, 0.028)

    lo = base_pts.min(axis=0)
    hi = base_pts.max(axis=0)
    length_m = float(slot["target_length_m"])

    auto_scale = max(0.88, min(1.22, length_m / 0.34))
    cyl_scale = float(slot.get("cylinder_scale", auto_scale))
    r_out = base_r * cyl_scale
    drum_len = 0.048 * cyl_scale

    if slot.get("cylinder_anchor") is not None:
        anchor = np.asarray(slot["cylinder_anchor"], dtype=np.float64)
    else:
        x_lo_w = max(0.025, float(hi[0]) * 0.16)
        x_hi_w = min(0.145, float(hi[0]) * 0.46)
        mask = (base_pts[:, 0] >= x_lo_w) & (base_pts[:, 0] <= x_hi_w)
        if np.any(mask):
            win = base_pts[mask]
            z_lo_w, z_hi_w = float(win[:, 2].min()), float(win[:, 2].max())
            cyl_z = 0.56 * z_hi_w + 0.44 * z_lo_w
            cyl_z = max(0.014, min(float(hi[2]) - r_out * 0.55, cyl_z))
            cyl_x = 0.5 * (x_lo_w + x_hi_w)
        else:
            cyl_x = max(0.065, min(0.125, 0.055 + 0.16 * float(hi[0])))
            cyl_z = max(0.022, min(float(hi[2]) - r_out * 0.6, 0.042))
        anchor = np.array([cyl_x, 0.0, cyl_z], dtype=np.float64)

    return {
        "capacity": capacity,
        "cyl_scale": cyl_scale,
        "r_out": r_out,
        "drum_len": drum_len,
        "anchor": anchor,
        "lo": lo,
        "hi": hi,
    }


def carve_pistol_cylinder_window(pos_arr, norm_arr, uv_arr, tri_skins, layout, mech_skin):
    """Physically split/carve an open revolver cylinder window in the pistol receiver mesh.

    Uses Blender Boolean DIFFERENCE (EXACT -> FLOAT) with a clean BMesh bisect-and-carve
    fallback for non-manifold meshes, leaving the top strap above and lower bridge below
    intact so the articulated cylinder sits flush inside at frame 0 and swings out cleanly
    at frames 1..20 leaving a visible hollow window.
    """
    anchor = layout["anchor"]
    r_out = layout["r_out"]
    drum_len = layout["drum_len"]
    cyl_scale = layout["cyl_scale"]

    cx, cy, cz = float(anchor[0]), float(anchor[1]), float(anchor[2])
    cut_hx = drum_len * 0.57
    cut_hz = r_out * 1.05

    flat_pts = pos_arr.reshape(-1, 3)
    bay_x_mask = (flat_pts[:, 0] >= cx - cut_hx * 1.4) & (flat_pts[:, 0] <= cx + cut_hx * 1.4)
    if np.any(bay_x_mask):
        bay_pts = flat_pts[bay_x_mask]
        z_lo_w = float(bay_pts[:, 2].min())
        z_hi_w = float(bay_pts[:, 2].max())
        y_half = max(float(np.max(np.abs(bay_pts[:, 1]))), r_out)
    else:
        z_lo_w, z_hi_w = cz - r_out * 1.3, cz + r_out * 1.3
        y_half = r_out * 1.2

    cut_hy = max(0.16, y_half + 0.06)

    # Preserve top strap & lower frame bridge if the source receiver has material above/below the bay.
    strap_min = 0.0085 * cyl_scale
    z_cut_hi = cz + cut_hz
    z_cut_lo = cz - cut_hz
    has_native_top = (z_hi_w - z_cut_hi) >= strap_min
    has_native_bot = (z_cut_lo - z_lo_w) >= strap_min
    if not has_native_top and (z_hi_w - cz) > r_out * 0.96:
        z_cut_hi = z_hi_w - strap_min
        has_native_top = True
    if not has_native_bot and (cz - z_lo_w) > r_out * 0.96:
        z_cut_lo = z_lo_w + strap_min
        has_native_bot = True

    z_mid = 0.5 * (z_cut_lo + z_cut_hi)
    z_ext = max(0.012, z_cut_hi - z_cut_lo)

    unique_skins = []
    skin_to_idx = {}
    for s in tri_skins:
        if s not in skin_to_idx:
            skin_to_idx[s] = len(unique_skins)
            unique_skins.append(s)
    mech_idx = skin_to_idx.get(mech_skin)
    if mech_idx is None:
        mech_idx = len(unique_skins)
        unique_skins.append(mech_skin)

    carved = None
    method = "none"

    # Attempt 1: Blender Boolean DIFFERENCE (EXACT -> FLOAT), strictly gated on manifoldness
    # and bounding-box containment so non-manifold meshes never invert the cutter or spike.
    in_lo = flat_pts.min(axis=0)
    in_hi = flat_pts.max(axis=0)
    tmp_objs = []
    tmp_meshes = []
    tmp_mats = []
    try:
        bm, uv_layer, skin_layer, _ = _bmesh_from_tris(pos_arr, uv_arr, tri_skins)
        non_manifold_edges = sum(1 for e in bm.edges if not e.is_manifold)
        is_closed_manifold = (non_manifold_edges == 0 and len(bm.faces) >= 12)
        if is_closed_manifold:
            bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
            recv_mesh = bpy.data.meshes.new("_tmp_pistol_recv")
            bm.to_mesh(recv_mesh)
            bm.free()
            tmp_meshes.append(recv_mesh)

            for idx, _sk in enumerate(unique_skins):
                mat = bpy.data.materials.new(name=f"_tmp_skin_{idx}")
                recv_mesh.materials.append(mat)
                tmp_mats.append(mat)

            recv_obj = bpy.data.objects.new("_tmp_pistol_recv", recv_mesh)
            bpy.context.scene.collection.objects.link(recv_obj)
            tmp_objs.append(recv_obj)

            # Build closed box cutter centered at (cx, cy, z_mid)
            cbm = bmesh.new()
            bmesh.ops.create_cube(cbm, size=1.0)
            for v in cbm.verts:
                v.co.x = cx + v.co.x * (2.0 * cut_hx)
                v.co.y = cy + v.co.y * (2.0 * cut_hy)
                v.co.z = z_mid + v.co.z * z_ext
            c_uv = cbm.loops.layers.uv.new("UVMap")
            for f in cbm.faces:
                f.material_index = mech_idx
                for lp in f.loops:
                    lp[c_uv].uv = (0.35, 0.65)
            cut_mesh = bpy.data.meshes.new("_tmp_pistol_cutter")
            cbm.to_mesh(cut_mesh)
            cbm.free()
            for mat in tmp_mats:
                cut_mesh.materials.append(mat)
            tmp_meshes.append(cut_mesh)

            cut_obj = bpy.data.objects.new("_tmp_pistol_cutter", cut_mesh)
            bpy.context.scene.collection.objects.link(cut_obj)
            tmp_objs.append(cut_obj)

            for solver_name in ("EXACT", "FLOAT"):
                mod = recv_obj.modifiers.new(name="_carve_bay", type="BOOLEAN")
                mod.operation = "DIFFERENCE"
                mod.solver = solver_name
                mod.object = cut_obj
                deps = bpy.context.evaluated_depsgraph_get()
                ev_obj = recv_obj.evaluated_get(deps)
                ev_mesh = ev_obj.to_mesh()
                ev_mesh.calc_loop_triangles()

                c_pos, c_norm, c_uv_list, c_skins = [], [], [], []
                if len(ev_mesh.loop_triangles) >= 16:
                    verts_co = np.asarray([v.co[:] for v in ev_mesh.vertices], dtype=np.float64)
                    out_lo = verts_co.min(axis=0)
                    out_hi = verts_co.max(axis=0)
                    bounds_ok = bool(
                        np.all(out_lo >= in_lo - 2e-3) and np.all(out_hi <= in_hi + 2e-3)
                    )
                    if bounds_ok:
                        cnorms = np.asarray([n.vector[:] for n in ev_mesh.corner_normals], dtype=np.float64)
                        cnorms /= np.maximum(np.linalg.norm(cnorms, axis=1, keepdims=True), 1e-12)
                        uv_act = ev_mesh.uv_layers.active
                        inner_blocking = 0
                        for tri in ev_mesh.loop_triangles:
                            lps = list(tri.loops)
                            pts = [verts_co[ev_mesh.loops[lp].vertex_index] for lp in lps]
                            ctr = (pts[0] + pts[1] + pts[2]) / 3.0
                            if (
                                abs(ctr[0] - cx) < cut_hx * 0.68
                                and abs(ctr[2] - z_mid) < z_ext * 0.34
                                and abs(ctr[1] - cy) < r_out * 0.65
                            ):
                                inner_blocking += 1
                            nrm = [cnorms[lp] for lp in lps]
                            sidx = tri.material_index
                            skin = unique_skins[sidx] if 0 <= sidx < len(unique_skins) else mech_skin
                            if uv_act:
                                uvs = [(float(uv_act.data[lp].uv[0]), 1.0 - float(uv_act.data[lp].uv[1])) for lp in lps]
                            else:
                                uvs = [(0.35, 0.35), (0.45, 0.35), (0.40, 0.45)]
                            c_pos.append(pts)
                            c_norm.append(nrm)
                            c_uv_list.append(uvs)
                            c_skins.append(skin)

                        if inner_blocking == 0 and len(c_pos) >= 16:
                            carved = (
                                np.asarray(c_pos, dtype=np.float64),
                                np.asarray(c_norm, dtype=np.float64),
                                np.asarray(c_uv_list, dtype=np.float64),
                                c_skins,
                            )
                            method = f"boolean_{solver_name.lower()}"
                ev_obj.to_mesh_clear()
                recv_obj.modifiers.remove(mod)
                if carved is not None:
                    break
        else:
            bm.free()
    except Exception:
        carved = None
    finally:
        for o in tmp_objs:
            bpy.data.objects.remove(o, do_unlink=True)
        for m in tmp_meshes:
            bpy.data.meshes.remove(m, do_unlink=True)
        for mt in tmp_mats:
            bpy.data.materials.remove(mt, do_unlink=True)

    # Attempt 2: Clean BMesh bisect-and-carve fallback (bulletproof on non-manifold N64 meshes).
    if carved is None:
        bm, uv_layer, skin_layer, u_skins = _bmesh_from_tris(pos_arr, uv_arr, tri_skins)
        planes = [
            ((cx - cut_hx, 0.0, 0.0), (1.0, 0.0, 0.0)),
            ((cx + cut_hx, 0.0, 0.0), (1.0, 0.0, 0.0)),
            ((0.0, 0.0, z_cut_lo), (0.0, 0.0, 1.0)),
            ((0.0, 0.0, z_cut_hi), (0.0, 0.0, 1.0)),
        ]
        for pco, pno in planes:
            geom = bm.verts[:] + bm.edges[:] + bm.faces[:]
            bmesh.ops.bisect_plane(
                bm,
                geom=geom,
                dist=1e-5,
                plane_co=pco,
                plane_no=pno,
                clear_inner=False,
                clear_outer=False,
            )
        to_del = []
        for f in bm.faces:
            fc = f.calc_center_median()
            if (cx - cut_hx + 1e-4 < fc.x < cx + cut_hx - 1e-4) and (
                z_cut_lo + 1e-4 < fc.z < z_cut_hi - 1e-4
            ):
                to_del.append(f)
        if to_del:
            bmesh.ops.delete(bm, geom=to_del, context="FACES")
        carved = _tris_from_bmesh(bm, uv_layer, skin_layer, u_skins, tri_skins[0])
        bm.free()
        method = "bmesh_carve"

    out_pos, out_norm, out_uv, out_skins = carved

    # Add machined steel structural frame rails where needed (top strap, lower bridge, recoil/forcing shields)
    # so the split receiver window is crisp, solid, and never paper-thin.
    frame_parts = []
    strap_w = max(0.015 * cyl_scale, min(0.024 * cyl_scale, y_half * 1.15))
    strap_h = 0.0085 * cyl_scale
    wall_t = 0.0055 * cyl_scale
    if not has_native_top or method == "bmesh_carve":
        frame_parts.append(
            _make_box(
                cx,
                cy,
                z_cut_hi + strap_h * 0.5,
                2.0 * cut_hx + 0.018 * cyl_scale,
                strap_w,
                strap_h,
                v_range=(0.08, 0.58),
            )
        )
    if not has_native_bot or method == "bmesh_carve":
        frame_parts.append(
            _make_box(
                cx,
                cy,
                z_cut_lo - strap_h * 0.5,
                2.0 * cut_hx + 0.018 * cyl_scale,
                strap_w,
                strap_h,
                v_range=(0.08, 0.58),
            )
        )
    if method == "bmesh_carve":
        # Rear recoil shield & front forcing-cone window end walls
        frame_parts.append(
            _make_box(
                cx - cut_hx - wall_t * 0.5,
                cy,
                z_mid,
                wall_t,
                strap_w,
                z_ext + strap_h,
                v_range=(0.12, 0.60),
            )
        )
        frame_parts.append(
            _make_box(
                cx + cut_hx + wall_t * 0.5,
                cy,
                z_mid,
                wall_t,
                strap_w,
                z_ext + strap_h,
                v_range=(0.12, 0.60),
            )
        )

    if frame_parts:
        fp, fn, fuv, ft = _concat_meshes(frame_parts)
        out_pos = np.concatenate([out_pos, fp[ft]], axis=0)
        out_norm = np.concatenate([out_norm, fn[ft]], axis=0)
        out_uv = np.concatenate([out_uv, fuv[ft]], axis=0)
        out_skins = out_skins + [mech_skin] * len(ft)

    return out_pos, out_norm, out_uv, out_skins, method


def build_pistol_mechanism(slot, base_pts, mech_skin, layout=None):
    """Build articulated revolver cylinder, cradle, hammer, and trigger + 60-frame animation + tags."""
    if layout is None:
        layout = compute_pistol_cylinder_layout(slot, base_pts)
    capacity = layout["capacity"]
    cyl_scale = layout["cyl_scale"]
    r_out = layout["r_out"]
    drum_len = layout["drum_len"]
    anchor = layout["anchor"]
    hi = base_pts.max(axis=0)

    # 1. Fluted revolver cylinder (local -> world at anchor)
    cyl_p, cyl_n, cyl_uv, cyl_t = _make_fluted_drum(capacity, r_out, drum_len)
    cyl_p = cyl_p + anchor[None, :]

    # 2. Crane / yoke cradle connecting cylinder center to lower hinge bar
    hx = drum_len * 0.5
    hinge = anchor + np.array([0.0, r_out * 0.35, -r_out * 1.18], dtype=np.float64)
    cradle_parts = [
        # Front crane arm
        _make_tube_segment(
            anchor + np.array([hx + 0.005 * cyl_scale, 0.0, 0.0]),
            hinge + np.array([hx + 0.005 * cyl_scale, 0.0, 0.0]),
            0.0045 * cyl_scale,
            0.0055 * cyl_scale,
            segs=8,
            v_range=(0.12, 0.60),
        ),
        # Rear yoke arm
        _make_tube_segment(
            anchor + np.array([-hx - 0.004 * cyl_scale, 0.0, 0.0]),
            hinge + np.array([-hx - 0.004 * cyl_scale, 0.0, 0.0]),
            0.0040 * cyl_scale,
            0.0050 * cyl_scale,
            segs=8,
            v_range=(0.12, 0.60),
        ),
        # Lower crane hinge bar
        _make_tube_segment(
            hinge + np.array([-hx - 0.006 * cyl_scale, 0.0, 0.0]),
            hinge + np.array([hx + 0.008 * cyl_scale, 0.0, 0.0]),
            0.0058 * cyl_scale,
            0.0058 * cyl_scale,
            segs=8,
            v_range=(0.73, 0.83),
        ),
    ]
    cradle_p, cradle_n, cradle_uv, cradle_t = _concat_meshes(cradle_parts)

    # 3. Spur hammer behind cylinder
    hammer_piv = anchor + np.array([-hx - 0.022 * cyl_scale, 0.0, 0.004 * cyl_scale], dtype=np.float64)
    hammer_parts = [
        _make_box(
            hammer_piv[0] - 0.004 * cyl_scale,
            hammer_piv[1],
            hammer_piv[2] + 0.014 * cyl_scale,
            0.012 * cyl_scale,
            0.008 * cyl_scale,
            0.028 * cyl_scale,
            v_range=(0.12, 0.58),
        ),
        # Thumb spur curving rearward/upward
        _make_tube_segment(
            hammer_piv + np.array([-0.005 * cyl_scale, 0.0, 0.024 * cyl_scale]),
            hammer_piv + np.array([-0.022 * cyl_scale, 0.0, 0.032 * cyl_scale]),
            0.0045 * cyl_scale,
            0.0038 * cyl_scale,
            segs=8,
            v_range=(0.73, 0.83),
        ),
    ]
    ham_p, ham_n, ham_uv, ham_t = _concat_meshes(hammer_parts)

    # 4. Curved trigger beneath cylinder
    trig_piv = anchor + np.array([-0.006 * cyl_scale, 0.0, -r_out - 0.006 * cyl_scale], dtype=np.float64)
    trig_parts = [
        _make_tube_segment(
            trig_piv,
            trig_piv + np.array([-0.004 * cyl_scale, 0.0, -0.014 * cyl_scale]),
            0.0036 * cyl_scale,
            0.0032 * cyl_scale,
            segs=8,
            v_range=(0.73, 0.83),
        ),
        _make_tube_segment(
            trig_piv + np.array([-0.004 * cyl_scale, 0.0, -0.014 * cyl_scale]),
            trig_piv + np.array([0.004 * cyl_scale, 0.0, -0.024 * cyl_scale]),
            0.0032 * cyl_scale,
            0.0026 * cyl_scale,
            segs=8,
            v_range=(0.73, 0.83),
        ),
    ]
    trig_p, trig_n, trig_uv, trig_t = _concat_meshes(trig_parts)

    # Bake 60 frames (30 fps):
    #   0      : rest
    #   1..20  : breech_open (cylinder + cradle swing laterally out along +Y/-Z arc)
    #   21..44 : rearm (cylinder indexes 360/capacity deg around +X + hammer/trigger cycle)
    #   45..59 : fire (hammer drop + trigger pull)
    num_frames = 60
    open_travel = r_out * 1.85 + 0.018
    index_step_rad = 2.0 * math.pi / float(capacity)

    cyl_frames, cradle_frames, ham_frames, trig_frames = [], [], [], []
    tag_cyl_frames = []

    eye3 = np.eye(3, dtype=np.float64)
    zero3 = np.zeros(3, dtype=np.float64)

    for f in range(num_frames):
        open_s = 0.0
        index_rad = 0.0
        hammer_rad = 0.0
        trigger_rad = 0.0

        if 1 <= f <= 20:
            open_s = _smoothstep((f - 1) / 19.0)
        elif 21 <= f <= 44:
            u = (f - 21) / 23.0
            index_rad = index_step_rad * _smoothstep(min(1.0, u / 0.78))
            # Cock hammer smoothly on first half, release slightly on second half
            hammer_rad = math.radians(-30.0) * math.sin(math.pi * min(1.0, u))
            trigger_rad = math.radians(10.0) * math.sin(math.pi * min(1.0, u))
        elif 45 <= f <= 59:
            u = (f - 45) / 14.0
            # Brief cock then sharp hammer strike at u~0.35 then return
            if u < 0.25:
                hammer_rad = math.radians(-18.0) * _smoothstep(u / 0.25)
            elif u < 0.45:
                hammer_rad = math.radians(-18.0) + math.radians(40.0) * _smoothstep((u - 0.25) / 0.20)
            else:
                hammer_rad = math.radians(22.0) * (1.0 - _smoothstep((u - 0.45) / 0.55))
            trigger_rad = math.radians(-24.0) * math.sin(math.pi * min(1.0, u / 0.85))

        # Swing-out displacement along +Y and subtle -Z arc (clearly clears receiver!)
        trans = np.array([0.0, open_travel * open_s, -0.06 * open_travel * open_s], dtype=np.float64)
        swing_tilt = _rot_x_mat(math.radians(24.0) * open_s)
        cyl_rot = swing_tilt @ _rot_x_mat(index_rad)

        cyl_frames.append(_transform_surface(cyl_p, cyl_n, anchor, cyl_rot, trans))
        cradle_frames.append(_transform_surface(cradle_p, cradle_n, anchor, swing_tilt, trans))
        ham_frames.append(_transform_surface(ham_p, ham_n, hammer_piv, _rot_y_mat(hammer_rad), zero3))
        trig_frames.append(_transform_surface(trig_p, trig_n, trig_piv, _rot_y_mat(trigger_rad), zero3))
        tag_cyl_frames.append((anchor + trans, cyl_rot))

    extra_surfaces = [
        ("weapon_cylinder", mech_skin, cyl_uv, cyl_t, cyl_frames),
        ("weapon_cradle", mech_skin, cradle_uv, cradle_t, cradle_frames),
        ("weapon_hammer", mech_skin, ham_uv, ham_t, ham_frames),
        ("weapon_trigger", mech_skin, trig_uv, trig_t, trig_frames),
    ]

    muzzle_pos = np.array([float(hi[0]), 0.0, float(anchor[2]) + r_out * 0.45], dtype=np.float64)
    tags = [
        ("tag_grip", [(zero3, eye3)] * num_frames),
        ("tag_muzzle", [(muzzle_pos, eye3)] * num_frames),
        ("tag_cylinder", tag_cyl_frames),
    ]
    clips = {
        "rest": {"start": 0, "count": 1},
        "breech_open": {"start": 1, "count": 20},
        "rearm": {"start": 21, "count": 24},
        "fire": {"start": 45, "count": 15},
    }
    mechanism = {
        "type": "revolver_cylinder",
        "capacity": capacity,
        "index_deg": round(360.0 / float(capacity), 2),
        "cylinder_anchor": [round(float(v), 5) for v in anchor],
        "cylinder_scale": round(float(cyl_scale), 4),
        "drum_radius_m": round(float(r_out), 5),
        "open_travel_m": round(float(open_travel), 5),
    }
    return num_frames, extra_surfaces, tags, clips, mechanism, capacity


# Per-rifle receiver cheek layout in MD3 metres (+X forward, +Y left, +Z up).
# Each entry centers the engraved bullet-glyph channel bar & recessed brass cartridge loading gate
# cleanly on the actual metal receiver body (below the sliding bolt and above the lever loop).
RIFLE_RECEIVER_SPECS = {
    "abbey_positive": {
        "x_c": 0.088,
        "z_glyph": 0.106,
        "z_load": 0.079,
        "symmetric": True,
        "y_cap": 0.044,
        "z_under": 0.068,
    },
    "chimes_of_ice": {
        "x_c": 0.124,
        "z_glyph": 0.044,
        "z_load": 0.018,
        "symmetric": True,
        "y_cap": 0.056,
        "z_under": -0.008,
    },
    "comet_brood": {
        # Asymmetric side-crank gun: stock/receiver spine at y=0, dynamo drum on right (-Y) at y=-0.056
        # with crank shaft at z in [0.010, 0.031]. Place glyph bar above & loading gate below shaft.
        "x_c": 0.102,
        "z_glyph": 0.048,
        "z_load": -0.014,
        "symmetric": False,
        "y_cap_l": 0.024,
        "y_cap_r": 0.058,
        "z_under": -0.026,
    },
    "dolmen_oracle": {
        "x_c": 0.082,
        "z_glyph": 0.032,
        "z_load": 0.007,
        "symmetric": True,
        "y_cap": 0.036,
        "z_under": -0.024,
    },
    "rook_of_frost": {
        "x_c": 0.078,
        "z_glyph": 0.018,
        "z_load": -0.008,
        "symmetric": True,
        "y_cap": 0.030,
        "y_min": 0.0268,
        "z_under": -0.032,
    },
    "triune_obelisk": {
        "x_c": 0.094,
        "z_glyph": 0.018,
        "z_load": -0.008,
        "symmetric": True,
        "y_cap": 0.029,
        "z_under": -0.022,
    },
}


def _md3_to_native(v):
    """Convert MD3 weapon metres (+X fwd, +Y left, +Z up) to native engine metres (+X right, +Y up, -Z fwd)."""
    return [round(float(-v[1]), 5), round(float(v[2]), 5), round(float(-v[0]), 5)]


def _make_oriented_quad(p0, p1, p2, p3, out_hint, u_range=(0.05, 0.95), v_range=(0.05, 0.30)):
    """Build a single CCW outward-facing quad (2 tris) oriented toward out_hint."""
    pts = [np.asarray(p, dtype=np.float64) for p in (p0, p1, p2, p3)]
    u0, u1 = u_range
    v0, v1 = v_range
    uvs = [[u0, v0], [u1, v0], [u1, v1], [u0, v1]]
    n = np.cross(pts[1] - pts[0], pts[2] - pts[0])
    if float(np.dot(n, out_hint)) < 0.0:
        pts = [pts[0], pts[3], pts[2], pts[1]]
        uvs = [uvs[0], uvs[3], uvs[2], uvs[1]]
        n = -n
    nlen = float(np.linalg.norm(n))
    if nlen < 1e-12:
        n = np.asarray(out_hint, dtype=np.float64)
        nlen = max(float(np.linalg.norm(n)), 1e-12)
    n = n / nlen
    return (
        np.asarray(pts, dtype=np.float64),
        np.asarray([n, n, n, n], dtype=np.float64),
        np.asarray(uvs, dtype=np.float64),
        np.asarray([[0, 1, 2], [0, 2, 3]], dtype=np.int32),
    )


def _make_prism_quads(inner_ring, outer_ring, u_range=(0.05, 0.95), v_range=(0.05, 0.30), cap_outer=False, cap_inner=False):
    """Build watertight frustum/prism connecting 4 inner corners to 4 outer corners."""
    parts = []
    center = 0.125 * (sum(inner_ring) + sum(outer_ring))
    for i in range(4):
        j = (i + 1) % 4
        mid = 0.25 * (inner_ring[i] + inner_ring[j] + outer_ring[j] + outer_ring[i])
        parts.append(
            _make_oriented_quad(
                inner_ring[i], inner_ring[j], outer_ring[j], outer_ring[i],
                mid - center, u_range=u_range, v_range=v_range,
            )
        )
    if cap_outer:
        mid = 0.25 * sum(outer_ring)
        parts.append(
            _make_oriented_quad(
                outer_ring[0], outer_ring[1], outer_ring[2], outer_ring[3],
                mid - center, u_range=u_range, v_range=v_range,
            )
        )
    if cap_inner:
        mid = 0.25 * sum(inner_ring)
        parts.append(
            _make_oriented_quad(
                inner_ring[0], inner_ring[3], inner_ring[2], inner_ring[1],
                mid - center, u_range=u_range, v_range=v_range,
            )
        )
    return _concat_meshes(parts)


def _make_angled_gate_leaf(x0, x1, z0, z1, y_hinge, y_tip, thick, side_sign, v_range=(0.76, 0.86)):
    """Build watertight inward-angled spring-steel loading gate leaf inside the cartridge slot.

    x0 (rear pushing lip) angles inward toward y_tip; x1 (front hinge) sits near y_hinge.
    UV u runs from 0 at x0 (rear) to 1 at x1 (front) so etched chevrons point forward (+X).
    """
    s = float(side_sign)
    # Outer face (facing viewer) and inner face (shifted inward by thick)
    o0 = np.array([x0, s * y_tip, z0], dtype=np.float64)
    o1 = np.array([x1, s * y_hinge, z0], dtype=np.float64)
    o2 = np.array([x1, s * y_hinge, z1], dtype=np.float64)
    o3 = np.array([x0, s * y_tip, z1], dtype=np.float64)
    i0 = np.array([x0, s * (y_tip - thick), z0], dtype=np.float64)
    i1 = np.array([x1, s * (y_hinge - thick), z0], dtype=np.float64)
    i2 = np.array([x1, s * (y_hinge - thick), z1], dtype=np.float64)
    i3 = np.array([x0, s * (y_tip - thick), z1], dtype=np.float64)
    out_n = np.array([0.0, s, 0.0], dtype=np.float64)
    parts = [
        # Outer visible face: u=0 rear (x0), u=1 front (x1), v=v0 top (z1), v=v1 bottom (z0)
        _make_oriented_quad(o3, o2, o1, o0, out_n, u_range=(0.04, 0.96), v_range=v_range),
        _make_oriented_quad(i0, i1, i2, i3, -out_n, u_range=(0.04, 0.96), v_range=(0.58, 0.70)),
        _make_oriented_quad(o0, o1, i1, i0, np.array([0.0, 0.0, -1.0]), u_range=(0.04, 0.96), v_range=(0.05, 0.25)),
        _make_oriented_quad(o2, o3, i3, i2, np.array([0.0, 0.0, 1.0]), u_range=(0.04, 0.96), v_range=(0.05, 0.25)),
        _make_oriented_quad(o3, o0, i0, i3, np.array([-1.0, 0.0, 0.0]), u_range=(0.04, 0.96), v_range=(0.38, 0.52)),
        _make_oriented_quad(o1, o2, i2, i1, np.array([1.0, 0.0, 0.0]), u_range=(0.04, 0.96), v_range=(0.05, 0.25)),
    ]
    return _concat_meshes(parts)


def build_rifle_receiver_bay(slot_id, capacity, base_pts, pivot, bolt_c, lev_scale):
    """Build physically recessed bilateral cartridge loading gates, underside breech feed throat,
    and engraved bullet-glyph channel housings directly integrated into the rifle receiver.

    Returns (pos, norm, uv, tris, meta) where meta carries exact MD3 and Native model-space
    coordinates for the loading slot and engraved bullet-glyph channels.
    """
    spec = RIFLE_RECEIVER_SPECS.get(slot_id)
    lo = base_pts.min(axis=0)
    hi = base_pts.max(axis=0)

    glyph_spacing = 0.0145
    glyph_slot_w = 0.0110
    glyph_slot_h = 0.0156
    rail_h = 0.0028
    end_rib_w = 0.0044
    bar_len = capacity * glyph_spacing + (2.0 * end_rib_w - (glyph_spacing - glyph_slot_w))
    bar_hx = 0.5 * bar_len
    bar_hz = 0.5 * glyph_slot_h + rail_h  # 0.0106 m

    port_len = 0.044
    port_h = 0.0145
    bezel_w = 0.0038
    bezel_h = 0.0034
    port_outer_hx = 0.5 * port_len + bezel_w  # 0.0258 m
    port_outer_hz = 0.5 * port_h + bezel_h    # 0.01065 m

    if spec is not None:
        x_c = float(spec["x_c"])
        z_glyph = float(spec["z_glyph"])
        z_load = float(spec["z_load"])
        symmetric = bool(spec.get("symmetric", True))
        z_under_hint = float(spec["z_under"])
    else:
        x_c = float(pivot[0]) + 0.002
        z_glyph = min(float(bolt_c[2]) - 0.020, 0.5 * (float(pivot[2]) + float(bolt_c[2])) + 0.012)
        z_load = z_glyph - 0.025
        symmetric = True
        z_under_hint = float(pivot[2]) + 0.006

    # Measure actual underlying receiver surface half-widths in the exact receiver patch
    # so our machined cheek plates hug the real mesh tightly with zero burial or poke-through.
    patch_hx = max(bar_hx, port_outer_hx) + 0.005
    z_patch_lo = min(z_glyph - bar_hz, z_load - port_outer_hz) - 0.003
    z_patch_hi = max(z_glyph + bar_hz, z_load + port_outer_hz) + 0.003
    mask = (
        (base_pts[:, 0] >= x_c - patch_hx)
        & (base_pts[:, 0] <= x_c + patch_hx)
        & (base_pts[:, 2] >= z_patch_lo)
        & (base_pts[:, 2] <= z_patch_hi)
    )
    if np.any(mask):
        sub = base_pts[mask]
        if symmetric:
            y_cap = float(spec.get("y_cap", 0.060)) if spec else 0.060
            y_min = float(spec.get("y_min", 0.018)) if spec else 0.018
            ys = np.abs(sub[:, 1])
            ys_f = ys[ys <= y_cap]
            # Use max (100th percentile) within y_cap so raw mesh cheeks NEVER poke through the recess!
            y_meas = float(np.max(ys_f)) if len(ys_f) else float(np.percentile(ys, 95))
            y_base_r = max(y_min, min(y_cap, y_meas))
            y_base_l = y_base_r
        else:
            y_cap_l = float(spec.get("y_cap_l", 0.030))
            y_cap_r = float(spec.get("y_cap_r", 0.060))
            pos_y = sub[sub[:, 1] >= 0.0, 1]
            neg_y = -sub[sub[:, 1] <= 0.0, 1]
            pos_f = pos_y[pos_y <= y_cap_l]
            neg_f = neg_y[neg_y <= y_cap_r]
            y_base_l = max(0.016, min(y_cap_l, float(np.max(pos_f)) if len(pos_f) else 0.020))
            y_base_r = max(0.016, min(y_cap_r, float(np.max(neg_f)) if len(neg_f) else 0.054))
    else:
        y_base_r = y_base_l = 0.026

    # Band UVs for build_rifle_receiver_skin:
    V_STEEL = (0.04, 0.30)
    V_BRASS = (0.37, 0.53)
    V_THROAT = (0.59, 0.72)
    V_SPOON = (0.76, 0.86)
    V_GLYPH_BED = (0.90, 0.985)

    parts = []
    side_info = {}

    for side_key, side_sign, y_base in (("right", -1.0, y_base_r), ("left", +1.0, y_base_l)):
        # Depth layering strictly outside y_base so raw CC0 mesh can NEVER poke through:
        y_inner = max(0.004, y_base - 0.009)     # embedded well inside receiver core (watertight fusion)
        y_throat_floor = y_base + 0.0014         # deep pitch-black cartridge cavity floor
        y_glyph_bed = y_base + 0.0022            # recessed dark etched rune-channel floor
        y_plate_outer = y_base + 0.0064          # machined steel cheek face & divider ribs (+4.2mm walls!)
        y_bezel_outer = y_plate_outer + 0.0020   # proud gleaming brass loading-gate bezel (+6.8mm total slot depth!)
        y_glyph_glow = y_glyph_bed + 0.0009      # glowing glyph plane: +0.9mm off bed, -3.3mm recessed inside ribs!

        # 1. Engraved Bullet-Glyph Channel Housing (upper bay, centered at x_c, z_glyph)
        gx0, gx1 = x_c - bar_hx, x_c + bar_hx
        gz0, gz1 = z_glyph - bar_hz, z_glyph + bar_hz
        # Chamfered forged-steel outer skirt anchoring the glyph bar flush into the receiver body
        bevel = 0.0032
        inner_g = [
            np.array([gx0 - bevel, side_sign * y_inner, gz0 - bevel]),
            np.array([gx1 + bevel, side_sign * y_inner, gz0 - bevel]),
            np.array([gx1 + bevel, side_sign * y_inner, gz1 + bevel]),
            np.array([gx0 - bevel, side_sign * y_inner, gz1 + bevel]),
        ]
        outer_g = [
            np.array([gx0, side_sign * y_plate_outer, gz0]),
            np.array([gx1, side_sign * y_plate_outer, gz0]),
            np.array([gx1, side_sign * y_plate_outer, gz1]),
            np.array([gx0, side_sign * y_plate_outer, gz1]),
        ]
        parts.append(_make_prism_quads(inner_g, outer_g, v_range=V_STEEL, cap_outer=False, cap_inner=True))

        # Solid recessed dark etched rune-channel backplate at y_glyph_bed
        bed_thick = y_glyph_bed - y_inner
        parts.append(
            _make_box(
                x_c,
                side_sign * (y_inner + 0.5 * bed_thick),
                z_glyph,
                bar_len - 0.001,
                bed_thick,
                glyph_slot_h + 0.001,
                v_range=V_GLYPH_BED,
            )
        )

        # Raised top & bottom forged-steel channel rails (creating 4.2mm carved channel depth)
        wall_depth = y_plate_outer - y_glyph_bed
        wall_cy = side_sign * (y_glyph_bed + 0.5 * wall_depth)
        parts.append(_make_box(x_c, wall_cy, gz1 - 0.5 * rail_h, bar_len, wall_depth, rail_h, v_range=V_STEEL))
        parts.append(_make_box(x_c, wall_cy, gz0 + 0.5 * rail_h, bar_len, wall_depth, rail_h, v_range=V_STEEL))

        # Gleaming tarnished-brass inner trim strips along top & bottom edges of the rune window
        trim_h = 0.0012
        trim_d = wall_depth + 0.0005
        trim_cy = side_sign * (y_glyph_bed + 0.5 * trim_d)
        parts.append(_make_box(x_c, trim_cy, z_glyph + 0.5 * glyph_slot_h + 0.5 * trim_h, bar_len - 0.003, trim_d, trim_h, v_range=V_BRASS))
        parts.append(_make_box(x_c, trim_cy, z_glyph - 0.5 * glyph_slot_h - 0.5 * trim_h, bar_len - 0.003, trim_d, trim_h, v_range=V_BRASS))

        # N + 1 raised forged-steel vertical divider ribs framing each individual glyph slot pocket
        slot_centers_x = [x_c + (i - 0.5 * (capacity - 1)) * glyph_spacing for i in range(capacity)]
        # Rear end wall & front end wall
        parts.append(_make_box(gx0 + 0.5 * end_rib_w, wall_cy, z_glyph, end_rib_w, wall_depth, glyph_slot_h + 0.0004, v_range=V_STEEL))
        parts.append(_make_box(gx1 - 0.5 * end_rib_w, wall_cy, z_glyph, end_rib_w, wall_depth, glyph_slot_h + 0.0004, v_range=V_STEEL))
        # Inner dividers between adjacent glyph slots
        div_w = glyph_spacing - glyph_slot_w  # 0.0035 m
        for i in range(capacity - 1):
            dx = 0.5 * (slot_centers_x[i] + slot_centers_x[i + 1])
            parts.append(_make_box(dx, wall_cy, z_glyph, div_w, wall_depth, glyph_slot_h + 0.0004, v_range=V_STEEL))
            # Subtle brass pin stud at top of each divider
            parts.append(_make_box(dx, side_sign * (y_plate_outer + 0.0003), z_glyph + 0.5 * glyph_slot_h + 0.0014, 0.0018, 0.0008, 0.0014, v_range=V_BRASS))

        # 2. Recessed Physical Cartridge Loading Slot / Gate (directly below glyph bar, centered at x_c, z_load)
        lx0, lx1 = x_c - port_outer_hx, x_c + port_outer_hx
        lz0, lz1 = z_load - port_outer_hz, z_load + port_outer_hz
        ax0, ax1 = x_c - 0.5 * port_len, x_c + 0.5 * port_len
        az0, az1 = z_load - 0.5 * port_h, z_load + 0.5 * port_h

        # Chamfered forged-steel housing collar blending the loading gate solidly into the receiver cheek
        inner_l = [
            np.array([lx0 - bevel, side_sign * y_inner, lz0 - bevel]),
            np.array([lx1 + bevel, side_sign * y_inner, lz0 - bevel]),
            np.array([lx1 + bevel, side_sign * y_inner, lz1 + bevel]),
            np.array([lx0 - bevel, side_sign * y_inner, lz1 + bevel]),
        ]
        outer_l = [
            np.array([lx0, side_sign * y_plate_outer, lz0]),
            np.array([lx1, side_sign * y_plate_outer, lz0]),
            np.array([lx1, side_sign * y_plate_outer, lz1]),
            np.array([lx0, side_sign * y_plate_outer, lz1]),
        ]
        parts.append(_make_prism_quads(inner_l, outer_l, v_range=V_STEEL, cap_outer=False, cap_inner=True))

        # Deep soot-black recessed interior cartridge throat floor (strictly proud of y_base!)
        throat_back_thick = y_throat_floor - y_inner
        parts.append(
            _make_box(
                x_c,
                side_sign * (y_inner + 0.5 * throat_back_thick),
                z_load,
                port_len + 0.002,
                throat_back_thick,
                port_h + 0.002,
                v_range=V_THROAT,
            )
        )

        # Recessed dark inner throat walls (4 sides around the open aperture from y_throat_floor to y_bezel_outer)
        cav_d = y_bezel_outer - y_throat_floor
        cav_cy = side_sign * (y_throat_floor + 0.5 * cav_d)
        # Inner cavity ceiling/floor/front/rear dark liner strips (0.8mm inset inside brass bezel)
        parts.append(_make_box(x_c, cav_cy, az1 + 0.0004, port_len, cav_d - 0.0006, 0.0008, v_range=V_THROAT))
        parts.append(_make_box(x_c, cav_cy, az0 - 0.0004, port_len, cav_d - 0.0006, 0.0008, v_range=V_THROAT))
        parts.append(_make_box(ax0 - 0.0004, cav_cy, z_load, 0.0008, cav_d - 0.0006, port_h, v_range=V_THROAT))
        parts.append(_make_box(ax1 + 0.0004, cav_cy, z_load, 0.0008, cav_d - 0.0006, port_h, v_range=V_THROAT))

        # Gleaming hammered-brass outer loading-gate bezel (4 bold frame bars proud of cheek plate!)
        bez_d = y_bezel_outer - y_throat_floor
        bez_cy = side_sign * (y_throat_floor + 0.5 * bez_d)
        parts.append(_make_box(x_c, bez_cy, az1 + 0.5 * bezel_h, port_len + 2.0 * bezel_w, bez_d, bezel_h, v_range=V_BRASS))
        parts.append(_make_box(x_c, bez_cy, az0 - 0.5 * bezel_h, port_len + 2.0 * bezel_w, bez_d, bezel_h, v_range=V_BRASS))
        parts.append(_make_box(ax0 - 0.5 * bezel_w, bez_cy, z_load, bezel_w, bez_d, port_h + 0.0006, v_range=V_BRASS))
        parts.append(_make_box(ax1 + 0.5 * bezel_w, bez_cy, z_load, bezel_w, bez_d, port_h + 0.0006, v_range=V_BRASS))

        # Stepped brass rear thumb-entry lip (guides cartridge nose straight into dark opening!)
        parts.append(
            _make_box(
                ax0 - bezel_w - 0.0025,
                side_sign * (y_plate_outer + 0.0008),
                z_load,
                0.0045,
                0.0022,
                0.0090,
                v_range=V_BRASS,
            )
        )

        # Inward-angled brushed spring-steel loading gate spoon occupying front 52% of aperture,
        # leaving a bold dark 21mm x 14.5mm cartridge mouth wide open on the rear 48%!
        parts.append(
            _make_angled_gate_leaf(
                x0=x_c - 0.001,
                x1=ax1 - 0.0008,
                z0=az0 + 0.0012,
                z1=az1 - 0.0012,
                y_hinge=y_plate_outer - 0.0004,
                y_tip=y_throat_floor + 0.0018,
                thick=0.0014,
                side_sign=side_sign,
                v_range=V_SPOON,
            )
        )

        # Forged-steel connecting bridge between glyph bar bottom and loading gate top (when adjacent)
        if gz0 > lz1 - 0.001 and (gz0 - lz1) < 0.012:
            br_z0, br_z1 = lz1 - 0.0005, gz0 + 0.0005
            br_d = y_plate_outer - y_inner
            parts.append(
                _make_box(
                    x_c,
                    side_sign * (y_inner + 0.5 * br_d),
                    0.5 * (br_z0 + br_z1),
                    min(bar_len, port_len + 2.0 * bezel_w) - 0.002,
                    br_d,
                    max(0.0015, br_z1 - br_z0),
                    v_range=V_STEEL,
                )
            )

        # 4 forged square brass studs anchoring the receiver cheek plate (lean & gothic)
        for rx in (gx0 + 0.0025, gx1 - 0.0025):
            for rz in (gz1 - 0.0016, gz0 + 0.0016):
                parts.append(
                    _make_box(
                        rx,
                        side_sign * (y_plate_outer + 0.0005),
                        rz,
                        0.0024,
                        0.0018,
                        0.0024,
                        v_range=V_BRASS,
                    )
                )

        side_info[side_key] = {
            "y_base_md3": round(float(side_sign * y_base), 5),
            "y_glyph_bed_md3": round(float(side_sign * y_glyph_bed), 5),
            "y_glyph_glow_md3": round(float(side_sign * y_glyph_glow), 5),
            "y_plate_outer_md3": round(float(side_sign * y_plate_outer), 5),
            "y_bezel_outer_md3": round(float(side_sign * y_bezel_outer), 5),
            "glyph_center_md3": [round(float(x_c), 5), round(float(side_sign * y_glyph_glow), 5), round(float(z_glyph), 5)],
            "glyph_center_native": _md3_to_native([x_c, side_sign * y_glyph_glow, z_glyph]),
            "glyph_normal_md3": [0.0, float(side_sign), 0.0],
            "glyph_normal_native": [float(-side_sign), 0.0, 0.0],
            "glyph_slot_centers_native": [
                _md3_to_native([sx, side_sign * y_glyph_glow, z_glyph]) for sx in slot_centers_x
            ],
            "load_port_face_md3": [round(float(x_c), 5), round(float(side_sign * y_bezel_outer), 5), round(float(z_load), 5)],
            "load_port_face_native": _md3_to_native([x_c, side_sign * y_bezel_outer, z_load]),
        }

    # 3. Underside Breech Cartridge Feed Port (cleanly ahead of lever hinge so 40-frame swing clears it)
    x_under = max(x_c + 0.016, float(pivot[0]) + 0.036 * lev_scale)
    # Measure receiver underside Z near x_under so the brass breech port seats flush against the receiver body
    u_mask = (
        (base_pts[:, 0] >= x_under - 0.024)
        & (base_pts[:, 0] <= x_under + 0.024)
        & (np.abs(base_pts[:, 1]) <= 0.022)
    )
    if np.any(u_mask):
        z_under_meas = float(np.percentile(base_pts[u_mask, 2], 10))
        z_under = max(z_under_hint - 0.006, min(z_under_hint + 0.018, z_under_meas))
    else:
        z_under = z_under_hint

    u_len, u_w = 0.040, 0.0125
    u_bez = 0.0034
    u_depth = 0.0052
    # Embedded top of underside trough -> outer brass rim facing -Z
    z_u_top = z_under + 0.006
    z_u_throat = z_under - 0.0012
    z_u_rim = z_u_throat - u_depth
    # Dark soot underside feed trough floor
    parts.append(
        _make_box(
            x_under,
            0.0,
            0.5 * (z_u_top + z_u_throat),
            u_len + 0.002,
            u_w + 0.002,
            z_u_top - z_u_throat,
            v_range=V_THROAT,
        )
    )
    # 4 brass bezel bars framing the underside breech throat
    parts.append(_make_box(x_under, +(0.5 * u_w + 0.5 * u_bez), 0.5 * (z_u_top + z_u_rim), u_len + 2.0 * u_bez, u_bez, z_u_top - z_u_rim, v_range=V_BRASS))
    parts.append(_make_box(x_under, -(0.5 * u_w + 0.5 * u_bez), 0.5 * (z_u_top + z_u_rim), u_len + 2.0 * u_bez, u_bez, z_u_top - z_u_rim, v_range=V_BRASS))
    parts.append(_make_box(x_under - 0.5 * u_len - 0.5 * u_bez, 0.0, 0.5 * (z_u_top + z_u_rim), u_bez, u_w, z_u_top - z_u_rim, v_range=V_BRASS))
    parts.append(_make_box(x_under + 0.5 * u_len + 0.5 * u_bez, 0.0, 0.5 * (z_u_top + z_u_rim), u_bez, u_w, z_u_top - z_u_rim, v_range=V_BRASS))
    # Brushed steel underside cartridge lifter ramp in front half of underside throat
    parts.append(
        _make_box(
            x_under + 0.008,
            0.0,
            z_u_throat - 0.0016,
            0.019,
            u_w - 0.0022,
            0.0016,
            v_range=V_SPOON,
        )
    )

    bay_p, bay_n, bay_uv, bay_t = _concat_meshes(parts)
    load_center_md3 = np.array([x_c, 0.0, z_load], dtype=np.float64)
    glyph_r_md3 = np.array([x_c, - (y_base_r + 0.0031), z_glyph], dtype=np.float64)
    glyph_l_md3 = np.array([x_c, + (y_base_l + 0.0031), z_glyph], dtype=np.float64)

    meta = {
        "load_center_md3": load_center_md3,
        "glyph_r_md3": glyph_r_md3,
        "glyph_l_md3": glyph_l_md3,
        "loading_slot": {
            "center_md3": [round(float(v), 5) for v in load_center_md3],
            "center_native": _md3_to_native(load_center_md3),
            "right_face_native": side_info["right"]["load_port_face_native"],
            "left_face_native": side_info["left"]["load_port_face_native"],
            "underside_native": _md3_to_native([x_under, 0.0, z_u_rim]),
            "aperture_len_m": port_len,
            "aperture_height_m": port_h,
            "recess_depth_m": round(float((y_base_r + 0.0084) - (y_base_r + 0.0014)), 5),
        },
        "glyph_channels": {
            "capacity": capacity,
            "spacing_m": glyph_spacing,
            "slot_width_m": glyph_slot_w,
            "slot_height_m": glyph_slot_h,
            "recess_depth_m": 0.0042,
            "right": side_info["right"],
            "left": side_info["left"],
        },
    }
    return bay_p, bay_n, bay_uv, bay_t, meta


def build_rifle_mechanism(slot, base_pts, mech_skin, recv_skin=None):
    """Build articulated under-receiver finger-loop lever, sliding breech bolt,
    and physically recessed cartridge loading slot & engraved bullet-glyph receiver bay
    + 40-frame animation + authoritative tags.
    """
    slot_id = slot["slot_id"]
    ns_info = NIGHT_STUDY_MAP.get(slot_id)
    capacity = int(slot.get("capacity") or (ns_info[2] if ns_info and ns_info[2] else 5))

    lo = base_pts.min(axis=0)
    hi = base_pts.max(axis=0)
    length_m = float(slot["target_length_m"])

    auto_scale = max(0.88, min(1.22, length_m / 0.96))
    lev_scale = float(slot.get("lever_scale", auto_scale))

    if slot.get("lever_pivot") is not None:
        pivot = np.asarray(slot["lever_pivot"], dtype=np.float64)
        z_top_recv = float(min(hi[2], pivot[2] + 0.075 * lev_scale))
    else:
        mask = (base_pts[:, 0] >= -0.02) & (base_pts[:, 0] <= 0.14)
        if np.any(mask):
            win = base_pts[mask]
            z_lo_w, z_hi_w = float(win[:, 2].min()), float(win[:, 2].max())
        else:
            z_lo_w, z_hi_w = float(lo[2]), float(hi[2])
        piv_x = max(0.055, min(0.115, 0.085 * (length_m / 0.95)))
        piv_z = max(-0.058, min(0.008, z_lo_w + 0.016))
        pivot = np.array([piv_x, 0.0, piv_z], dtype=np.float64)
        z_top_recv = min(float(hi[2]), max(piv_z + 0.055, z_hi_w - 0.008))

    # 1. Under-receiver 5-segment closed oval/D-loop lever relative to pivot
    loop_pts_local = [
        np.array([0.000, 0.0, 0.000]) * lev_scale,
        np.array([0.008, 0.0, -0.054]) * lev_scale,
        np.array([-0.028, 0.0, -0.072]) * lev_scale,
        np.array([-0.108, 0.0, -0.068]) * lev_scale,
        np.array([-0.130, 0.0, -0.034]) * lev_scale,
        np.array([-0.086, 0.0, -0.008]) * lev_scale,
    ]
    r_bar = 0.0068 * lev_scale
    lever_parts = [
        # Receiver hinge boss / brass pivot pin
        _make_tube_segment(
            pivot + np.array([0.0, -0.013 * lev_scale, 0.0]),
            pivot + np.array([0.0, 0.013 * lev_scale, 0.0]),
            0.0085 * lev_scale,
            0.0085 * lev_scale,
            segs=8,
            v_range=(0.73, 0.83),
        ),
    ]
    for i in range(len(loop_pts_local)):
        p_a = pivot + loop_pts_local[i]
        p_b = pivot + loop_pts_local[(i + 1) % len(loop_pts_local)]
        lever_parts.append(
            _make_tube_segment(p_a, p_b, r_bar, r_bar, segs=8, caps=True, v_range=(0.10, 0.62))
        )
    lev_p, lev_n, lev_uv, lev_t = _concat_meshes(lever_parts)

    # 2. Top/side sliding breech bolt with protruding side handle (-Y camera side)
    bolt_c = np.array([pivot[0] + 0.008 * lev_scale, 0.0, z_top_recv - 0.006 * lev_scale], dtype=np.float64)
    bolt_parts = [
        _make_tube_segment(
            bolt_c + np.array([-0.048 * lev_scale, 0.0, 0.0]),
            bolt_c + np.array([0.042 * lev_scale, 0.0, 0.0]),
            0.0115 * lev_scale,
            0.0115 * lev_scale,
            segs=10,
            caps=True,
            v_range=(0.15, 0.58),
        ),
        # Side bolt handle protruding on -Y (visible in 3/4 view)
        _make_tube_segment(
            bolt_c + np.array([-0.016 * lev_scale, -0.006 * lev_scale, 0.0]),
            bolt_c + np.array([-0.022 * lev_scale, -0.032 * lev_scale, -0.004 * lev_scale]),
            0.0045 * lev_scale,
            0.0065 * lev_scale,
            segs=8,
            caps=True,
            v_range=(0.73, 0.83),
        ),
    ]
    bolt_p, bolt_n, bolt_uv, bolt_t = _concat_meshes(bolt_parts)

    # 3. Physically integrated receiver cheek plates: recessed cartridge loading gates + underside
    #    breech throat + carved bullet-glyph channels built directly into the rifle receiver.
    bay_p, bay_n, bay_uv, bay_t, bay_meta = build_rifle_receiver_bay(
        slot_id, capacity, base_pts, pivot, bolt_c, lev_scale
    )

    # Bake 40 frames (30 fps):
    #   0      : rest / closed
    #   1..24  : rearm (lever pivots downward/forward 52 deg around +Y along LEVER_REARM_KEYS; bolt slides -X)
    #   25..39 : fire (bolt recoil kick)
    num_frames = 40
    throw_deg = 52.0
    bolt_travel = 0.056 * lev_scale

    lev_frames, bolt_frames = [], []
    tag_lev_frames = []

    eye3 = np.eye(3, dtype=np.float64)
    zero3 = np.zeros(3, dtype=np.float64)

    for f in range(num_frames):
        lev_u = 0.0
        bolt_x = 0.0
        if 1 <= f <= 24:
            # Map f=1..24 -> t=0..24 so f=14 lands cleanly at peak throw (t=13.56 in [13, 15] -> 1.0)
            t_key = (f - 1) * (24.0 / 23.0)
            lev_u = _eval_piecewise(LEVER_REARM_KEYS, t_key)
            bolt_x = -bolt_travel * lev_u
        elif 25 <= f <= 39:
            u = (f - 25) / 14.0
            if u < 0.25:
                recoil = _smoothstep(u / 0.25)
            else:
                recoil = 1.0 - _smoothstep((u - 0.25) / 0.75)
            bolt_x = -0.032 * lev_scale * recoil

        # Negative rotation around +Y swings the rear of the loop forward (+X) and downward (-Z).
        lev_rot = _rot_y_mat(math.radians(-throw_deg * lev_u))
        lev_frames.append(_transform_surface(lev_p, lev_n, pivot, lev_rot, zero3))
        bolt_frames.append(_transform_surface(bolt_p, bolt_n, bolt_c, eye3, np.array([bolt_x, 0.0, 0.0])))
        tag_lev_frames.append((pivot, lev_rot))

    bay_skin = recv_skin if recv_skin is not None else mech_skin
    extra_surfaces = [
        ("weapon_receiver_bay", bay_skin, bay_uv, bay_t, [(bay_p, bay_n)]),
        ("weapon_lever", mech_skin, lev_uv, lev_t, lev_frames),
        ("weapon_bolt", mech_skin, bolt_uv, bolt_t, bolt_frames),
    ]

    muzzle_pos = np.array([float(hi[0]), 0.0, float(bolt_c[2])], dtype=np.float64)
    support_pos = np.array(
        [float(lo[0]) + 0.62 * float(hi[0] - lo[0]), 0.0, float(pivot[2]) + 0.015],
        dtype=np.float64,
    )
    load_pos = bay_meta["load_center_md3"]
    glyph_r_pos = bay_meta["glyph_r_md3"]
    glyph_l_pos = bay_meta["glyph_l_md3"]
    tags = [
        ("tag_grip", [(zero3, eye3)] * num_frames),
        ("tag_muzzle", [(muzzle_pos, eye3)] * num_frames),
        ("tag_lever", tag_lev_frames),
        ("tag_support_grip", [(support_pos, eye3)] * num_frames),
        ("tag_load_slot", [(load_pos, eye3)] * num_frames),
        ("tag_glyph_mount", [(glyph_r_pos, eye3)] * num_frames),
        ("tag_glyph_mount_r", [(glyph_r_pos, eye3)] * num_frames),
        ("tag_glyph_mount_l", [(glyph_l_pos, eye3)] * num_frames),
    ]
    clips = {
        "rest": {"start": 0, "count": 1},
        "rearm": {"start": 1, "count": 24},
        "fire": {"start": 25, "count": 15},
    }
    mechanism = {
        "type": "lever_action",
        "capacity": capacity,
        "lever_pivot": [round(float(v), 5) for v in pivot],
        "lever_scale": round(float(lev_scale), 4),
        "throw_deg": throw_deg,
        "bolt_travel_m": round(float(bolt_travel), 5),
        "loading_slot": bay_meta["loading_slot"],
        "glyph_channels": bay_meta["glyph_channels"],
    }
    return num_frames, extra_surfaces, tags, clips, mechanism, capacity


def write_md3_animated(path, surfaces, tags, num_frames, frame_names=None):
    """Write a compliant multi-frame MD3 v15 (IDP3) file with tags and named surfaces.

    All positions are passed in metres in canonical MD3 weapon space (+X forward, +Y left, +Z up)
    and scaled by MD3_SCALE (32 units = 1 m).

    surfaces: list of (name, shader_path, uv, tris, frames_pn)
      where frames_pn is a list of length num_frames of (pos_m, norm) arrays,
      OR length 1 for static surfaces (replicated across all frames).
    tags: list of (tag_name, frames_ta)
      where frames_ta is a list of length num_frames of (origin_m, axis_3x3) tuples.
    """
    if not surfaces or len(surfaces) > 32:
        raise ValueError(f"MD3 surface count {len(surfaces)} out of [1..32] for {path.name}")
    if num_frames < 1:
        raise ValueError(f"MD3 num_frames must be >= 1 for {path.name}")

    pack = struct.pack
    per_frame_coords = [[] for _ in range(num_frames)]
    surfaces_blob = bytearray()

    for surf_name, shader_path, uv, tris, frames_pn in surfaces:
        if len(shader_path.encode("utf-8")) >= 64:
            raise ValueError(f"MD3 shader path too long: {shader_path}")
        if len(surf_name.encode("utf-8")) >= 64:
            surf_name = surf_name[:63]
        if len(frames_pn) == 1 and num_frames > 1:
            frames_pn = frames_pn * num_frames
        if len(frames_pn) != num_frames:
            raise ValueError(f"Surface {surf_name} has {len(frames_pn)} frames, expected {num_frames}")

        num_verts = int(len(uv))
        num_tris = int(len(tris))
        if num_verts > 4096:
            raise ValueError(f"MD3 surface {surf_name} vertex count {num_verts} > 4096")
        if not np.isfinite(uv).all():
            raise ValueError(f"Non-finite UVs in surface {surf_name} ({path.name})")

        xyzn_chunks = []
        for f in range(num_frames):
            pos_m, norm = frames_pn[f]
            if not np.isfinite(pos_m).all() or np.max(np.abs(pos_m)) >= 15.99:
                raise ValueError(
                    f"MD3 position out of +-15.99m range in {surf_name} frame {f}: max={np.max(np.abs(pos_m)):.3f}"
                )
            pos_md3 = pos_m * MD3_SCALE
            per_frame_coords[f].append(pos_md3)
            nx, ny, nz = norm[:, 0], norm[:, 1], norm[:, 2]
            lat = np.rint(np.arctan2(ny, nx) * (128.0 / np.pi)).astype(np.int64) % 256
            lng = np.rint(np.arccos(np.clip(nz, -1.0, 1.0)) * (128.0 / np.pi)).astype(np.int64) % 256
            norm_code = ((lat << 8) | lng).astype(np.uint16).view(np.int16)
            xyz_q = np.rint(pos_md3 * 64.0).astype("<i2")
            xyzn = np.empty((num_verts, 4), dtype="<i2")
            xyzn[:, :3] = xyz_q
            xyzn[:, 3] = norm_code
            xyzn_chunks.append(xyzn.tobytes())

        idx_bytes = np.asarray(tris, dtype="<i4")[:, ::-1].tobytes()
        shader_bytes = pack("<64si", shader_path.encode("utf-8"), 0)
        st_bytes = np.asarray(uv, dtype="<f4").tobytes()
        xyzn_bytes = b"".join(xyzn_chunks)

        ofs_tris = 108
        ofs_shaders = ofs_tris + len(idx_bytes)
        ofs_st = ofs_shaders + len(shader_bytes)
        ofs_xyzn = ofs_st + len(st_bytes)
        ofs_end = ofs_xyzn + len(xyzn_bytes)

        surf_hdr = pack(
            "<4s64s10i",
            b"IDP3",
            surf_name.encode("utf-8"),
            0,
            num_frames,
            1,
            num_verts,
            num_tris,
            ofs_tris,
            ofs_shaders,
            ofs_st,
            ofs_xyzn,
            ofs_end,
        )
        surfaces_blob.extend(surf_hdr + idx_bytes + shader_bytes + st_bytes + xyzn_bytes)

    # Per-frame bounding boxes & radii (56 bytes each)
    frames_blob = bytearray()
    for f in range(num_frames):
        coords = np.concatenate(per_frame_coords[f], axis=0)
        lo = coords.min(axis=0)
        hi = coords.max(axis=0)
        center = 0.5 * (lo + hi)
        radius = float(np.linalg.norm(coords - center, axis=1).max())
        fname = (frame_names[f] if frame_names and f < len(frame_names) else f"frame_{f:02d}")[:15]
        frames_blob.extend(
            pack(
                "<10f16s",
                float(lo[0]), float(lo[1]), float(lo[2]),
                float(hi[0]), float(hi[1]), float(hi[2]),
                float(center[0]), float(center[1]), float(center[2]),
                radius,
                fname.encode("utf-8"),
            )
        )

    # Per-frame tags (112 bytes each, frame-major order)
    num_tags = len(tags)
    tags_blob = bytearray()
    for f in range(num_frames):
        for tag_name, frames_ta in tags:
            origin_m, axis = frames_ta[f] if f < len(frames_ta) else frames_ta[0]
            orig = np.asarray(origin_m, dtype=np.float64) * MD3_SCALE
            ax = np.asarray(axis, dtype=np.float64)
            # MD3 tag stores axis[0] (X col), axis[1] (Y col), axis[2] (Z col)
            tags_blob.extend(
                pack(
                    "<64s12f",
                    tag_name.encode("utf-8")[:63],
                    float(orig[0]), float(orig[1]), float(orig[2]),
                    float(ax[0, 0]), float(ax[1, 0]), float(ax[2, 0]),
                    float(ax[0, 1]), float(ax[1, 1]), float(ax[2, 1]),
                    float(ax[0, 2]), float(ax[1, 2]), float(ax[2, 2]),
                )
            )

    ofs_frames = 108
    ofs_tags = ofs_frames + len(frames_blob)
    ofs_surfaces = ofs_tags + len(tags_blob)
    ofs_eof = ofs_surfaces + len(surfaces_blob)

    header = pack(
        "<4si64s9i",
        b"IDP3",
        15,
        path.stem.encode("utf-8")[:63],
        0,
        num_frames,
        num_tags,
        len(surfaces),
        0,
        ofs_frames,
        ofs_tags,
        ofs_surfaces,
        ofs_eof,
    )
    path.write_bytes(header + frames_blob + tags_blob + surfaces_blob)


def write_slot(
    slot,
    cache,
    out,
    loader,
    set_grade,
    set_tex_style,
    set_id,
    skins_written,
    skin_cache,
    source_lookup,
):
    slot_id = slot["slot_id"]
    slot_class = slot["class"]
    if slot_class not in ALLOWED_CLASSES:
        raise ValueError(
            f"Slot '{slot_id}': class '{slot_class}' not in allowed classes {sorted(ALLOWED_CLASSES)}"
        )

    slot_grade = slot.get("grade")
    parts_spec = slot.get("parts")
    if parts_spec is not None:
        if not isinstance(parts_spec, list) or len(parts_spec) != 1:
            raise ValueError(
                f"Slot '{slot_id}': combining multiple weapons is forbidden "
                f"(got len(parts)={len(parts_spec) if isinstance(parts_spec, list) else 'invalid'}, must be 1)"
            )
    else:
        parts_spec = [slot]

    tex_style = resolve_texture_style(set_tex_style, slot.get("texture_style"), set_id=set_id)
    part = parts_spec[0]

    pos_arr, norm_arr, uv_arr, tri_skins, prov = extract_part(
        part,
        slot_id,
        slot_class,
        cache,
        loader,
        set_grade,
        slot_grade,
        tex_style,
        skins_written,
        skin_cache,
        source_lookup,
    )
    part_provenances = [prov]
    all_objects = list(prov["source_objects"])

    target_length_m = float(slot["target_length_m"])
    mesh_ops = slot.get("mesh_ops") or part.get("mesh_ops") or {}
    merged_grade = merge_grade(set_grade, slot_grade)

    # Apply direct single-mesh alterations (mesh_ops) & length normalization.
    if slot_class == "polearm" and mesh_ops.get("extend_pole"):
        mech_skin_pole = mechanism_metal_skin(
            merged_grade, skins_written, skin_cache, theme_name=tex_style["theme"]
        )
        pos_arr, norm_arr, uv_arr, tri_skins = apply_extend_pole(
            pos_arr,
            norm_arr,
            uv_arr,
            tri_skins,
            mesh_ops["extend_pole"],
            target_length_m,
            mech_skin_pole,
        )
    else:
        span_x = float(np.ptp(pos_arr[:, :, 0]))
        if span_x < 1e-6:
            raise ValueError(f"Zero forward span for {slot_id}")
        pos_arr = pos_arr * (target_length_m / span_x)

        if slot_class == "sword" and mesh_ops.get("blade_reshape"):
            pos_arr, norm_arr = apply_blade_reshape(pos_arr, norm_arr, mesh_ops["blade_reshape"])
            span_after = float(np.ptp(pos_arr[:, :, 0]))
            if span_after > 1e-6:
                pos_arr = pos_arr * (target_length_m / span_after)
        elif slot_class in ("pistol", "rifle") and mesh_ops.get("barrel_reshape"):
            pos_arr, norm_arr = apply_barrel_reshape(pos_arr, norm_arr, mesh_ops["barrel_reshape"])
            span_after = float(np.ptp(pos_arr[:, :, 0]))
            if span_after > 1e-6:
                pos_arr = pos_arr * (target_length_m / span_after)

    # For ALL pistols: compute revolver cylinder layout, physically carve/split the open
    # cylinder window in the receiver mesh, then inset the articulated cylinder inside it.
    mechanism = None
    capacity = None
    extra_surfaces = []
    carve_method = None
    if slot_class == "pistol":
        mech_skin = mechanism_metal_skin(
            merged_grade, skins_written, skin_cache, theme_name=tex_style["theme"]
        )
        pre_pts = pos_arr.reshape(-1, 3)
        cyl_layout = compute_pistol_cylinder_layout(slot, pre_pts)
        pos_arr, norm_arr, uv_arr, tri_skins, carve_method = carve_pistol_cylinder_window(
            pos_arr, norm_arr, uv_arr, tri_skins, cyl_layout, mech_skin
        )
        base_pts = pos_arr.reshape(-1, 3)
        num_frames, extra_surfaces, tags, clips, mechanism, capacity = build_pistol_mechanism(
            slot, base_pts, mech_skin, layout=cyl_layout
        )
        mechanism["window_carve"] = carve_method
    elif slot_class == "rifle":
        mech_skin = mechanism_metal_skin(
            merged_grade, skins_written, skin_cache, theme_name=tex_style["theme"]
        )
        recv_skin = rifle_receiver_skin(
            merged_grade, skins_written, skin_cache, theme_name=tex_style["theme"]
        )
        base_pts = pos_arr.reshape(-1, 3)
        num_frames, extra_surfaces, tags, clips, mechanism, capacity = build_rifle_mechanism(
            slot, base_pts, mech_skin, recv_skin=recv_skin
        )
    else:
        base_pts = pos_arr.reshape(-1, 3)
        num_frames = 1
        eye3 = np.eye(3, dtype=np.float64)
        zero3 = np.zeros(3, dtype=np.float64)
        hi = base_pts.max(axis=0)
        lo = base_pts.min(axis=0)
        muzzle_pos = np.array([float(hi[0]), 0.0, 0.5 * float(lo[2] + hi[2])], dtype=np.float64)
        tags = [
            ("tag_grip", [(zero3, eye3)]),
            ("tag_muzzle", [(muzzle_pos, eye3)]),
        ]
        clips = {"rest": {"start": 0, "count": 1}}

    # Pack base triangles into skin-grouped MD3 surfaces (<= 1365 tris -> <= 4095 verts <= 4096).
    chunks = defaultdict(list)
    slot_skins = set()
    for i, skin in enumerate(tri_skins):
        slot_skins.add(skin)
        tri_rows = np.concatenate([pos_arr[i], norm_arr[i], uv_arr[i]], axis=1)
        chunks[skin].append(tri_rows)
    for _sname, shader, _uv, _idx, _fpn in extra_surfaces:
        slot_skins.add(shader)

    scaled_base = []
    shaders = []
    for skin, tris_list in chunks.items():
        stacked = np.asarray(tris_list, dtype=np.float64)  # (N, 3, 8)
        for start in range(0, len(stacked), 1365):
            block = stacked[start : start + 1365].reshape(-1, 8)
            verts, indices = np.unique(block, axis=0, return_inverse=True)
            if len(verts) > 4096:
                raise ValueError(f"MD3 surface vertex count {len(verts)} > 4096 for {slot_id}")
            pos = verts[:, :3].copy()
            norm = verts[:, 3:6].copy()
            uv = verts[:, 6:].copy()
            if not np.isfinite(pos).all() or np.max(np.abs(pos)) >= 15.99:
                raise ValueError(
                    f"MD3 position out of +-15.99m range for {slot_id}: max={np.max(np.abs(pos)):.3f}"
                )
            if not np.isfinite(uv).all():
                raise ValueError(f"Non-finite UVs for {slot_id}")
            scaled_base.append((pos, norm, uv, indices.reshape(-1, 3)))
            shaders.append(skin)

    if not scaled_base:
        raise ValueError(f"Zero base surfaces for {slot_id}")

    base_tris = int(len(pos_arr))

    # Assemble all named MD3 surfaces (base frame chunks + articulated mechanism surfaces).
    md3_surfaces = []
    for idx, ((pos, norm, uv, indices), shader) in enumerate(zip(scaled_base, shaders)):
        sname = "weapon_frame" if len(scaled_base) == 1 else f"weapon_frame_{idx + 1}"
        md3_surfaces.append((sname, shader, uv, indices, [(pos, norm)]))
    md3_surfaces.extend(extra_surfaces)

    extra_tris = sum(int(len(s[3])) for s in extra_surfaces)
    total_tris = base_tris + extra_tris

    if len(md3_surfaces) > 32:
        raise ValueError(
            f"MD3 surface count {len(md3_surfaces)} > 32 for {slot_id} "
            f"(base={len(scaled_base)}, mech={len(extra_surfaces)})"
        )

    model_path = Path("models") / slot_class / f"{slot_id}.md3"
    (out / model_path).parent.mkdir(parents=True, exist_ok=True)
    (out / "skins").mkdir(parents=True, exist_ok=True)
    for skin_name in slot_skins:
        skin_file = out / skin_name
        if not skin_file.exists():
            skin_file.write_bytes(skins_written[skin_name])

    write_md3_animated(out / model_path, md3_surfaces, tags, num_frames)

    # Resolve canonical Night Study ID & label (explicit recipe overrides take precedence).
    ns_info = NIGHT_STUDY_MAP.get(slot_id)
    night_study_id = slot.get("night_study_id") or (ns_info[0] if ns_info else slot_id)
    night_study_label = slot.get("night_study_label") or (ns_info[1] if ns_info else slot.get("label", slot_id))

    # Build comprehensive CC0 provenance + animation/mechanism metadata record.
    primary = part_provenances[0]
    source_pages = sorted({p["source_page"] for p in part_provenances if p["source_page"]})
    source_files = sorted({p["source_file"] for p in part_provenances})
    source_sha256s = {p["source_file"]: p["source_sha256"] for p in part_provenances}

    entry = {
        "slot_id": slot_id,
        "label": slot.get("label", slot_id),
        "night_study_id": night_study_id,
        "night_study_label": night_study_label,
        "class": slot_class,
        "model": model_path.as_posix(),
        "frames": num_frames,
        "fps": 30,
        "clips": clips,
        "tags": [t[0] for t in tags],
        "mechanism": mechanism,
        "texture_style": tex_style["theme"],
        "mesh_ops": sorted(mesh_ops.keys()) if mesh_ops else [],
        "source_page": primary["source_page"],
        "source_file": primary["source_file"],
        "source_sha256": primary["source_sha256"],
        "source_pages": source_pages,
        "source_files": source_files,
        "source_sha256s": source_sha256s,
        "source_objects": all_objects,
        "parts": part_provenances,
        "triangles": total_tris,
        "surfaces": len(md3_surfaces),
        "length_m": float(np.ptp(pos_arr[:, :, 0])),
        "skins": sorted(slot_skins),
        "md3_sha256": hashlib.sha256((out / model_path).read_bytes()).hexdigest(),
    }
    if capacity is not None:
        entry["capacity"] = capacity
    return entry


def load_source_lookup(sources_path):
    if not sources_path or not sources_path.is_file():
        return {}
    data = json.loads(sources_path.read_text())
    lookup = {}
    for entry in data.get("sources", []):
        page = entry.get("page", "")
        slug = entry.get("slug", "")
        for f in entry.get("files", []):
            name = f.get("name", "")
            if name:
                lookup[name] = page
                if slug:
                    lookup[f"{slug}/{name}"] = page
    return lookup


def main():
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else sys.argv[1:]
    parser = argparse.ArgumentParser(description="Build a themed MD3+TGA weapon set from CC0 sources.")
    parser.add_argument("source_cache", type=Path, help="Directory containing unpacked CC0 source assets")
    parser.add_argument("--recipe", type=Path, required=True, help="Set recipe JSON file")
    parser.add_argument("--out", type=Path, required=True, help="Output directory for this set")
    parser.add_argument("--sources", type=Path, default=HERE / "sources.json", help="CC0 sources.json metadata")
    parser.add_argument("--slot", action="append", default=None, help="Optional slot_id filter (repeatable)")
    args = parser.parse_args(argv)

    recipe = json.loads(args.recipe.read_text())
    set_id = recipe.get("set_id", args.out.name)
    title = recipe.get("title", set_id)
    description = recipe.get("description", "")
    set_grade = recipe.get("grade") or {}
    set_tex_style = recipe.get("texture_style")
    slots = recipe["slots"]
    if args.slot:
        wanted = set(args.slot)
        slots = [s for s in slots if s["slot_id"] in wanted]
        if not slots:
            raise ValueError(f"No slots matched --slot {args.slot}")

    cache = args.source_cache.resolve()
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    source_lookup = load_source_lookup(args.sources)

    loader = SourceLoader()
    skins_written = {}
    skin_cache = {}
    weapons = []

    for slot in slots:
        print(f"[{set_id}] Building {slot['slot_id']} ({slot.get('label', '')})", flush=True)
        weapons.append(
            write_slot(
                slot,
                cache,
                out,
                loader,
                set_grade,
                set_tex_style,
                set_id,
                skins_written,
                skin_cache,
                source_lookup,
            )
        )

    manifest = {
        "set_id": set_id,
        "title": title,
        "description": description,
        "recipe": args.recipe.name,
        "texture_style": resolve_texture_style(set_tex_style, None, set_id=set_id)["theme"],
        "grade": merge_grade(set_grade),
        "weapons": weapons,
    }
    manifest_path = out / "manifest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"[{set_id}] Wrote {len(weapons)} weapons -> {manifest_path}", flush=True)


if __name__ == "__main__":
    main()
