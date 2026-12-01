"""retro_kit.py — Shared Sega Saturn / PSX / Dreamcast realistic horror 3D kit.

Designed for Blender 5.x headless builds (uses bpy, bmesh, mathutils, numpy, PIL).
Enforces:
  - Strict anti-round, angular, chiseled, faceted geometry (4-8 sided cross-sections,
    flat/hard-creased normals, zero UV/ico spheres, zero smooth blobs).
  - Gritty realistic procedural bitmap textures (256x256 / 512x512) with NEAREST
    ('Closest') filtering in Blender and glTF 2.0, roughness 0.76-0.96, and baked
    Gouraud-style vertex-color ambient occlusion / crevice darkening.
  - Dark gothic horror lighting and optional subtle 5/6-bit Bayer dither post-process.
"""

from __future__ import annotations

import math
import os
import random
from pathlib import Path
from typing import Iterable, Sequence

import bmesh
import bpy
import numpy as np
from mathutils import Euler, Matrix, Vector

try:
    from PIL import Image, ImageDraw, ImageFont, PngImagePlugin  # noqa: F401
except ModuleNotFoundError:
    import glob as _glob
    import sys as _sys

    for _sp in sorted(_glob.glob(os.path.expanduser("~/.config/blender/*/extensions/.local/lib/python*/site-packages")), reverse=True):
        if _sp not in _sys.path:
            _sys.path.append(_sp)
    from PIL import Image, ImageDraw, ImageFont, PngImagePlugin  # noqa: F401

# ---------------------------------------------------------------------------
# Global texture cache directory (beside retro_kit.py)
# ---------------------------------------------------------------------------
_KIT_DIR = Path(__file__).resolve().parent
_TEX_CACHE_DIR = _KIT_DIR / "_tex_cache"
_MAT_CACHE: dict[tuple, bpy.types.Material] = {}


# ---------------------------------------------------------------------------
# Scene lifecycle helpers
# ---------------------------------------------------------------------------
def reset_scene() -> None:
    """Wipe scene cleanly and configure BLENDER_EEVEE for dark horror renders."""
    _MAT_CACHE.clear()
    bpy.ops.wm.read_factory_settings(use_empty=True)

    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.film_transparent = False

    # High-contrast gritty color management
    scene.view_settings.view_transform = "Standard"
    try:
        scene.view_settings.look = "Medium High Contrast"
    except Exception:
        pass
    scene.view_settings.exposure = 0.55
    scene.view_settings.gamma = 1.0

    # Dark oppressive world ambient (enough subtle lift so textures never crush to pure black)
    world = bpy.data.worlds.new("RetroHorrorWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg is not None:
        bg.inputs["Color"].default_value = (0.042, 0.056, 0.058, 1.0)
        bg.inputs["Strength"].default_value = 0.85

    # EEVEE shadow & AO tuning (safe across Blender 4.x / 5.x)
    eevee = scene.eevee
    for attr, val in (
        ("use_gtao", True),
        ("gtao_distance", 0.45),
        ("use_shadows", True),
        ("taa_render_samples", 24),
        ("use_bloom", False),
    ):
        if hasattr(eevee, attr):
            try:
                setattr(eevee, attr, val)
            except Exception:
                pass


def ensure_collection(name: str) -> bpy.types.Collection:
    col = bpy.data.collections.get(name)
    if col is None:
        col = bpy.data.collections.new(name)
        bpy.context.scene.collection.children.link(col)
    return col


def _link_obj(obj: bpy.types.Object, col: bpy.types.Collection | None = None) -> bpy.types.Object:
    target = col if col is not None else bpy.context.scene.collection
    if obj.name not in target.objects:
        target.objects.link(obj)
    return obj


# ---------------------------------------------------------------------------
# Procedural gritty retro texture synthesis (NumPy + PIL)
# ---------------------------------------------------------------------------
def _value_noise(res: int, grid: int, rng: np.random.Generator) -> np.ndarray:
    """Tileable 2D bilinear value noise in [0, 1]."""
    grid = max(2, min(grid, res))
    base = rng.random((grid, grid), dtype=np.float32)
    # Bilinear tileable upsample
    y = np.linspace(0, grid, res, endpoint=False, dtype=np.float32)
    x = np.linspace(0, grid, res, endpoint=False, dtype=np.float32)
    xi = np.floor(x).astype(np.int32) % grid
    yi = np.floor(y).astype(np.int32) % grid
    xf = x - np.floor(x)
    yf = y - np.floor(y)
    # Smoothstep
    u = xf * xf * (3.0 - 2.0 * xf)
    v = yf * yf * (3.0 - 2.0 * yf)
    x1 = (xi + 1) % grid
    y1 = (yi + 1) % grid

    c00 = base[yi[:, None], xi[None, :]]
    c10 = base[yi[:, None], x1[None, :]]
    c01 = base[y1[:, None], xi[None, :]]
    c11 = base[y1[:, None], x1[None, :]]

    top = c00 * (1.0 - u[None, :]) + c10 * u[None, :]
    bot = c01 * (1.0 - u[None, :]) + c11 * u[None, :]
    return top * (1.0 - v[:, None]) + bot * v[:, None]


def _fbm(res: int, octaves: Sequence[tuple[int, float]], rng: np.random.Generator) -> np.ndarray:
    acc = np.zeros((res, res), dtype=np.float32)
    wsum = 0.0
    for grid, w in octaves:
        acc += _value_noise(res, grid, rng) * w
        wsum += w
    return acc / max(wsum, 1e-6)


def _vertical_streaks(res: int, freq_x: int, freq_y: int, rng: np.random.Generator) -> np.ndarray:
    """Anisotropic downward grime/rust/drip streaks."""
    gx = max(2, min(freq_x, res))
    gy = max(2, min(freq_y, res))
    base = rng.random((gy, gx), dtype=np.float32)
    y = np.linspace(0, gy, res, endpoint=False, dtype=np.float32)
    x = np.linspace(0, gx, res, endpoint=False, dtype=np.float32)
    xi = np.floor(x).astype(np.int32) % gx
    yi = np.floor(y).astype(np.int32) % gy
    xf = x - np.floor(x)
    yf = y - np.floor(y)
    x1 = (xi + 1) % gx
    y1 = (yi + 1) % gy
    c00 = base[yi[:, None], xi[None, :]]
    c10 = base[yi[:, None], x1[None, :]]
    c01 = base[y1[:, None], xi[None, :]]
    c11 = base[y1[:, None], x1[None, :]]
    top = c00 * (1.0 - xf[None, :]) + c10 * xf[None, :]
    bot = c01 * (1.0 - xf[None, :]) + c11 * xf[None, :]
    return top * (1.0 - yf[:, None]) + bot * yf[:, None]


def _crack_map(res: int, num_pts: int, rng: np.random.Generator, width: float = 0.06) -> np.ndarray:
    """Tileable Voronoi edge distance crackle map (1.0 on cracks, 0.0 inside cells)."""
    pts_y = rng.random(num_pts, dtype=np.float32)
    pts_x = rng.random(num_pts, dtype=np.float32)
    yy, xx = np.mgrid[0:res, 0:res].astype(np.float32) / float(res)

    d1 = np.full((res, res), 1e9, dtype=np.float32)
    d2 = np.full((res, res), 1e9, dtype=np.float32)
    for py, px in zip(pts_y, pts_x):
        dy = np.abs(yy - py)
        dy = np.minimum(dy, 1.0 - dy)
        dx = np.abs(xx - px)
        dx = np.minimum(dx, 1.0 - dx)
        dist = np.sqrt(dx * dx + dy * dy)
        smaller = dist < d1
        d2 = np.where(smaller, d1, np.minimum(d2, dist))
        d1 = np.where(smaller, dist, d1)

    edge = d2 - d1
    cracks = np.clip(1.0 - edge / max(width, 1e-4), 0.0, 1.0)
    return cracks * cracks


def _quantize_retro(rgb: np.ndarray, levels: int = 24) -> np.ndarray:
    """Subtle Saturn/PSX color depth crunch with ordered 4x4 Bayer micro-dither."""
    bayer4 = (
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
    h, w, _ = rgb.shape
    dith = np.tile(bayer4, (h // 4 + 1, w // 4 + 1))[:h, :w, None]
    step = 1.0 / float(levels)
    q = np.floor((rgb + dith * step * 0.65) * levels + 0.5) / float(levels)
    return np.clip(q, 0.0, 1.0)


def _panel_seams_and_rivets(res: int, panels: int = 2, rivets_per_edge: int = 4) -> tuple[np.ndarray, np.ndarray]:
    """Return (seam_mask, rivet_mask) in [0, 1] for industrial metal plates."""
    yy, xx = np.mgrid[0:res, 0:res]
    step = max(8, res // panels)
    dx = np.minimum(xx % step, step - (xx % step))
    dy = np.minimum(yy % step, step - (yy % step))
    seam = ((dx <= 1) | (dy <= 1)).astype(np.float32)

    rivet = np.zeros((res, res), dtype=np.float32)
    margin = max(4, step // 10)
    for py in range(panels):
        for px in range(panels):
            y0, x0 = py * step, px * step
            for i in range(rivets_per_edge):
                t = int((i + 0.5) * step / rivets_per_edge)
                coords = [
                    (y0 + margin, x0 + t),
                    (y0 + step - margin, x0 + t),
                    (y0 + t, x0 + margin),
                    (y0 + t, x0 + step - margin),
                ]
                for ry, rx in coords:
                    ry %= res
                    rx %= res
                    r2 = (yy - ry) ** 2 + (xx - rx) ** 2
                    rivet = np.maximum(rivet, (r2 <= 4).astype(np.float32))
    return seam, rivet


# Preset specification: (metallic, rough_min, rough_max, bump_strength, emission)
MATERIAL_SPECS: dict[str, tuple[float, float, float, float, float]] = {
    "aged_brass": (0.62, 0.72, 0.90, 0.28, 0.0),
    "rusted_iron": (0.50, 0.80, 0.96, 0.34, 0.0),
    "petrol_rubber": (0.04, 0.78, 0.94, 0.24, 0.0),
    "wet_flesh": (0.00, 0.66, 0.86, 0.26, 0.0),
    "weathered_bone": (0.00, 0.84, 0.96, 0.28, 0.0),
    "cracked_porcelain": (0.00, 0.72, 0.90, 0.24, 0.0),
    "stitched_linen": (0.00, 0.88, 0.97, 0.25, 0.0),
    "rotten_velvet": (0.00, 0.90, 0.98, 0.20, 0.0),
    "charred_wood": (0.00, 0.86, 0.97, 0.32, 0.0),
    "weathered_leather": (0.00, 0.82, 0.95, 0.26, 0.0),
    "oxidized_copper": (0.42, 0.78, 0.94, 0.30, 0.0),
    "dark_stone": (0.00, 0.88, 0.98, 0.35, 0.0),
    "tarnished_silver": (0.68, 0.70, 0.88, 0.24, 0.0),
    "sickly_glow": (0.00, 0.65, 0.82, 0.15, 1.35),
}


def generate_retro_texture(
    preset: str,
    res: int = 256,
    seed: int = 0,
    tint: tuple[float, float, float] | None = None,
    out_path: str | Path | None = None,
) -> Path:
    """Generate a gritty, realistic 256/512px retro PNG texture and return its path."""
    if preset not in MATERIAL_SPECS:
        raise ValueError(f"Unknown preset '{preset}'. Choose from: {sorted(MATERIAL_SPECS)}")

    _TEX_CACHE_DIR.mkdir(parents=True, exist_ok=True)
    tint_key = "none" if tint is None else f"{int(tint[0]*255):02x}{int(tint[1]*255):02x}{int(tint[2]*255):02x}"
    target = Path(out_path) if out_path is not None else (_TEX_CACHE_DIR / f"{preset}_{res}_s{seed}_{tint_key}.png")
    if target.exists() and out_path is None:
        return target

    rng = np.random.default_rng(seed + abs(hash(preset)) % 100000)
    fbm_fine = _fbm(res, [(8, 0.45), (24, 0.30), (64, 0.17), (128, 0.08)], rng)
    fbm_coarse = _fbm(res, [(4, 0.55), (12, 0.30), (32, 0.15)], rng)
    streaks = _vertical_streaks(res, 48, 6, rng)
    grime = np.clip(fbm_coarse * 0.6 + streaks * 0.4, 0.0, 1.0)
    yy, xx = np.mgrid[0:res, 0:res]

    rgb = np.zeros((res, res, 3), dtype=np.float32)

    if preset == "aged_brass":
        base = np.array([0.46, 0.36, 0.21], dtype=np.float32)
        dark = np.array([0.14, 0.11, 0.07], dtype=np.float32)
        verdigris = np.array([0.20, 0.38, 0.34], dtype=np.float32)
        seam, rivet = _panel_seams_and_rivets(res, panels=2, rivets_per_edge=4)
        mix = np.clip(fbm_fine * 0.7 + fbm_coarse * 0.3, 0.0, 1.0)
        rgb = dark * (1.0 - mix[..., None]) + base * mix[..., None]
        # Verdigris salt bloom in blotches & near seams
        bloom = np.clip((fbm_coarse - 0.56) * 2.6 + seam * 0.35, 0.0, 0.75)
        rgb = rgb * (1.0 - bloom[..., None]) + verdigris * bloom[..., None]
        # Oil streaks & seams darken
        rgb *= (1.0 - seam[..., None] * 0.65)
        rgb *= (0.72 + 0.35 * (1.0 - streaks[..., None] * 0.55))
        rgb = np.where(rivet[..., None] > 0.5, rgb * 1.25 + 0.06, rgb)

    elif preset == "rusted_iron":
        iron = np.array([0.22, 0.23, 0.24], dtype=np.float32)
        soot = np.array([0.08, 0.08, 0.09], dtype=np.float32)
        rust = np.array([0.44, 0.18, 0.08], dtype=np.float32)
        seam, rivet = _panel_seams_and_rivets(res, panels=2, rivets_per_edge=3)
        rgb = soot * (1.0 - fbm_fine[..., None]) + iron * fbm_fine[..., None]
        rust_mask = np.clip((grime - 0.44) * 2.4 + seam * 0.4, 0.0, 0.88)
        rgb = rgb * (1.0 - rust_mask[..., None]) + rust * rust_mask[..., None]
        rgb *= (1.0 - seam[..., None] * 0.7)
        rgb = np.where(rivet[..., None] > 0.5, rgb * 0.65, rgb)

    elif preset == "petrol_rubber":
        base = np.array([0.08, 0.12, 0.13], dtype=np.float32)
        scuff = np.array([0.19, 0.24, 0.24], dtype=np.float32)
        salt = np.array([0.42, 0.52, 0.50], dtype=np.float32)
        # Vulcanized horizontal ribs
        ribs = 0.5 + 0.5 * np.sin(yy * (2.0 * math.pi * 8.0 / res))
        rgb = base * (1.0 - fbm_fine[..., None] * 0.7) + scuff * (fbm_fine[..., None] * 0.7)
        rgb *= (0.82 + 0.24 * ribs[..., None])
        salt_mask = np.clip((fbm_coarse - 0.62) * 3.0, 0.0, 0.65)
        rgb = rgb * (1.0 - salt_mask[..., None]) + salt * salt_mask[..., None]

    elif preset == "wet_flesh":
        pallid = np.array([0.62, 0.44, 0.42], dtype=np.float32)
        bruise = np.array([0.28, 0.14, 0.16], dtype=np.float32)
        vein_col = np.array([0.22, 0.09, 0.12], dtype=np.float32)
        salt_bloom = np.array([0.55, 0.66, 0.64], dtype=np.float32)
        veins = _crack_map(res, 26, rng, width=0.045)
        fibers = _vertical_streaks(res, 72, 10, rng)
        mix = np.clip(fbm_fine * 0.55 + fibers * 0.45, 0.0, 1.0)
        rgb = bruise * (1.0 - mix[..., None]) + pallid * mix[..., None]
        rgb = rgb * (1.0 - veins[..., None] * 0.72) + vein_col * (veins[..., None] * 0.72)
        # Subtle cyan-white salt/mucus crust
        crust = np.clip((fbm_coarse - 0.66) * 2.8, 0.0, 0.55)
        rgb = rgb * (1.0 - crust[..., None]) + salt_bloom * crust[..., None]

    elif preset == "weathered_bone":
        chalk = np.array([0.68, 0.63, 0.52], dtype=np.float32)
        aged = np.array([0.34, 0.28, 0.21], dtype=np.float32)
        blood = np.array([0.26, 0.08, 0.07], dtype=np.float32)
        cracks = _crack_map(res, 22, rng, width=0.03)
        pores = (fbm_fine < 0.28).astype(np.float32) * 0.35
        rgb = aged * (1.0 - fbm_coarse[..., None]) + chalk * fbm_coarse[..., None]
        rgb *= (1.0 - cracks[..., None] * 0.65 - pores[..., None])
        stain = np.clip((streaks - 0.68) * 2.5, 0.0, 0.55)
        rgb = rgb * (1.0 - stain[..., None]) + blood * stain[..., None]

    elif preset == "cracked_porcelain":
        glaze = np.array([0.72, 0.69, 0.62], dtype=np.float32)
        soot = np.array([0.26, 0.23, 0.20], dtype=np.float32)
        crack_col = np.array([0.14, 0.11, 0.09], dtype=np.float32)
        cracks = _crack_map(res, 38, rng, width=0.032)
        rgb = soot * (1.0 - fbm_coarse[..., None] * 0.85) + glaze * (fbm_coarse[..., None] * 0.85)
        rgb = rgb * (1.0 - cracks[..., None] * 0.85) + crack_col * (cracks[..., None] * 0.85)
        rgb *= (0.78 + 0.25 * (1.0 - streaks[..., None] * 0.5))

    elif preset == "stitched_linen":
        cloth = np.array([0.54, 0.49, 0.40], dtype=np.float32)
        stain = np.array([0.22, 0.16, 0.12], dtype=np.float32)
        weave = 0.5 + 0.25 * np.sin(xx * math.pi * 0.5) + 0.25 * np.sin(yy * math.pi * 0.5)
        rgb = stain * (1.0 - fbm_coarse[..., None] * 0.8) + cloth * (fbm_coarse[..., None] * 0.8)
        rgb *= (0.80 + 0.26 * weave[..., None])
        # Heavy suture seam down center & horizontal
        mid = res // 2
        seam = ((np.abs(xx - mid) <= 1) | (np.abs(yy - mid) <= 1)).astype(np.float32)
        stitches = (((np.abs(xx - mid) <= 6) & ((yy % 12) <= 1)) | ((np.abs(yy - mid) <= 6) & ((xx % 12) <= 1))).astype(np.float32)
        rgb *= (1.0 - seam[..., None] * 0.65 - stitches[..., None] * 0.55)

    elif preset == "rotten_velvet":
        oxblood = np.array([0.30, 0.08, 0.10], dtype=np.float32)
        dark = np.array([0.08, 0.03, 0.04], dtype=np.float32)
        dust = np.array([0.34, 0.30, 0.26], dtype=np.float32)
        folds = _vertical_streaks(res, 18, 4, rng)
        mix = np.clip(fbm_fine * 0.5 + folds * 0.5, 0.0, 1.0)
        rgb = dark * (1.0 - mix[..., None]) + oxblood * mix[..., None]
        moth = np.clip((fbm_coarse - 0.65) * 2.5, 0.0, 0.50)
        rgb = rgb * (1.0 - moth[..., None]) + dust * moth[..., None]

    elif preset == "charred_wood":
        wood = np.array([0.26, 0.18, 0.12], dtype=np.float32)
        char = np.array([0.06, 0.05, 0.05], dtype=np.float32)
        grain = _vertical_streaks(res, 96, 8, rng)
        plank_seam = ((xx % max(16, res // 4)) <= 1).astype(np.float32)
        mix = np.clip(grain * 0.7 + fbm_fine * 0.3, 0.0, 1.0)
        rgb = char * (1.0 - mix[..., None]) + wood * mix[..., None]
        char_patch = np.clip((fbm_coarse - 0.50) * 2.2, 0.0, 0.78)
        rgb = rgb * (1.0 - char_patch[..., None]) + char * char_patch[..., None]
        rgb *= (1.0 - plank_seam[..., None] * 0.75)

    elif preset == "weathered_leather":
        leather = np.array([0.24, 0.15, 0.10], dtype=np.float32)
        dark = np.array([0.09, 0.06, 0.04], dtype=np.float32)
        scuff = np.array([0.38, 0.28, 0.20], dtype=np.float32)
        cracks = _crack_map(res, 32, rng, width=0.025)
        rgb = dark * (1.0 - fbm_fine[..., None]) + leather * fbm_fine[..., None]
        edge_wear = np.clip((fbm_coarse - 0.62) * 2.4, 0.0, 0.55)
        rgb = rgb * (1.0 - edge_wear[..., None]) + scuff * edge_wear[..., None]
        rgb *= (1.0 - cracks[..., None] * 0.55)

    elif preset == "oxidized_copper":
        copper = np.array([0.42, 0.22, 0.14], dtype=np.float32)
        patina = np.array([0.18, 0.44, 0.39], dtype=np.float32)
        dark = np.array([0.10, 0.12, 0.11], dtype=np.float32)
        seam, rivet = _panel_seams_and_rivets(res, panels=2, rivets_per_edge=3)
        rgb = dark * (1.0 - fbm_fine[..., None]) + copper * fbm_fine[..., None]
        pat_mask = np.clip(fbm_coarse * 1.15 - 0.22, 0.0, 0.85)
        rgb = rgb * (1.0 - pat_mask[..., None]) + patina * pat_mask[..., None]
        rgb *= (1.0 - seam[..., None] * 0.65)
        rgb = np.where(rivet[..., None] > 0.5, copper * 1.1, rgb)

    elif preset == "dark_stone":
        stone = np.array([0.24, 0.26, 0.25], dtype=np.float32)
        dark = np.array([0.08, 0.09, 0.10], dtype=np.float32)
        moss = np.array([0.14, 0.22, 0.18], dtype=np.float32)
        cracks = _crack_map(res, 24, rng, width=0.035)
        rgb = dark * (1.0 - fbm_fine[..., None]) + stone * fbm_fine[..., None]
        rgb *= (1.0 - cracks[..., None] * 0.65)
        m_mask = np.clip((fbm_coarse - 0.58) * 2.5, 0.0, 0.55)
        rgb = rgb * (1.0 - m_mask[..., None]) + moss * m_mask[..., None]
        rgb *= (0.75 + 0.3 * (1.0 - streaks[..., None] * 0.5))

    elif preset == "tarnished_silver":
        silver = np.array([0.56, 0.58, 0.57], dtype=np.float32)
        tarnish = np.array([0.16, 0.17, 0.18], dtype=np.float32)
        scratches = _vertical_streaks(res, 80, 12, rng)
        mix = np.clip(fbm_fine * 0.55 + scratches * 0.45, 0.0, 1.0)
        rgb = tarnish * (1.0 - mix[..., None]) + silver * mix[..., None]
        rgb *= (0.72 + 0.35 * fbm_coarse[..., None])

    elif preset == "sickly_glow":
        core = np.array([0.78, 0.72, 0.42], dtype=np.float32)
        edge = np.array([0.22, 0.28, 0.24], dtype=np.float32)
        cracks = _crack_map(res, 18, rng, width=0.04)
        rgb = edge * (1.0 - fbm_coarse[..., None]) + core * fbm_coarse[..., None]
        rgb *= (1.0 - cracks[..., None] * 0.75)

    # Optional palette tinting (multiply-blend while preserving grime contrast)
    if tint is not None:
        t_arr = np.array(tint, dtype=np.float32)[None, None, :]
        lum = np.mean(rgb, axis=2, keepdims=True)
        rgb = np.clip(rgb * 0.45 + (lum * 1.45) * t_arr * 0.55, 0.0, 1.0)

    # Subtle Saturn/PSX quantization + grain
    grain = (rng.random((res, res, 1), dtype=np.float32) - 0.5) * 0.045
    rgb = _quantize_retro(np.clip(rgb + grain, 0.0, 1.0), levels=26)

    img = Image.fromarray((rgb * 255.0).astype(np.uint8), mode="RGB")
    img.save(target)
    return target


def get_material(
    preset: str,
    tint: tuple[float, float, float] | None = None,
    seed: int = 0,
    res: int = 256,
    emissive_strength: float | None = None,
    name: str | None = None,
) -> bpy.types.Material:
    """Create or fetch a retro NEAREST-filtered Blender material with vertex-color AO multiply."""
    if preset not in MATERIAL_SPECS:
        raise ValueError(f"Unknown preset '{preset}'. Choose from: {sorted(MATERIAL_SPECS)}")

    metallic, r_min, r_max, bump_str, def_emissive = MATERIAL_SPECS[preset]
    emis = def_emissive if emissive_strength is None else emissive_strength
    cache_key = (preset, tint, seed, res, round(emis, 3), name)
    if cache_key in _MAT_CACHE and _MAT_CACHE[cache_key].name in bpy.data.materials:
        return _MAT_CACHE[cache_key]

    tex_path = generate_retro_texture(preset=preset, res=res, seed=seed, tint=tint)
    img = bpy.data.images.load(str(tex_path), check_existing=True)
    img.colorspace_settings.name = "sRGB"
    try:
        img.pack()
    except Exception:
        pass

    mat_name = name or f"mat_{preset}_s{seed}"
    mat = bpy.data.materials.new(name=mat_name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()

    out = nt.nodes.new("ShaderNodeOutputMaterial")
    out.location = (600, 0)

    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.location = (260, 0)
    bsdf.inputs["Metallic"].default_value = metallic
    bsdf.inputs["Roughness"].default_value = (r_min + r_max) * 0.5
    if "Specular IOR Level" in bsdf.inputs:
        bsdf.inputs["Specular IOR Level"].default_value = 0.28

    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.location = (-420, 120)
    tex.image = img
    tex.interpolation = "Closest"  # Exports NEAREST filtering in glTF 2.0!
    tex.extension = "REPEAT"

    vcol = nt.nodes.new("ShaderNodeVertexColor")
    vcol.location = (-420, -140)
    vcol.layer_name = "Col"

    mix = nt.nodes.new("ShaderNodeMix")
    mix.data_type = "RGBA"
    mix.blend_type = "MULTIPLY"
    mix.location = (-100, 80)
    mix.inputs["Factor"].default_value = 0.85

    nt.links.new(tex.outputs["Color"], mix.inputs[6])
    nt.links.new(vcol.outputs["Color"], mix.inputs[7])
    nt.links.new(mix.outputs[2], bsdf.inputs["Base Color"])

    # Roughness grit variation from texture luminance (clamped matte, no shiny plastic!)
    rgb2bw = nt.nodes.new("ShaderNodeRGBToBW")
    rgb2bw.location = (-140, -140)
    nt.links.new(tex.outputs["Color"], rgb2bw.inputs["Color"])

    map_r = nt.nodes.new("ShaderNodeMapRange")
    map_r.location = (40, -140)
    map_r.inputs["From Min"].default_value = 0.1
    map_r.inputs["From Max"].default_value = 0.85
    map_r.inputs["To Min"].default_value = r_max
    map_r.inputs["To Max"].default_value = r_min
    nt.links.new(rgb2bw.outputs["Val"], map_r.inputs["Value"])
    nt.links.new(map_r.outputs["Result"], bsdf.inputs["Roughness"])

    # Subtle texel bump for crisp EEVEE surface grit
    if bump_str > 0.0:
        bump = nt.nodes.new("ShaderNodeBump")
        bump.location = (40, -340)
        bump.inputs["Strength"].default_value = bump_str
        bump.inputs["Distance"].default_value = 0.015
        nt.links.new(rgb2bw.outputs["Val"], bump.inputs["Height"])
        nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])

    if emis > 0.0 and "Emission Color" in bsdf.inputs:
        nt.links.new(tex.outputs["Color"], bsdf.inputs["Emission Color"])
        bsdf.inputs["Emission Strength"].default_value = emis

    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    _MAT_CACHE[cache_key] = mat
    return mat


# ---------------------------------------------------------------------------
# Mesh finalization: flat shading, box/triplanar UVs, Gouraud crevice AO
# ---------------------------------------------------------------------------
def _apply_flat_and_uv(
    mesh: bpy.types.Mesh,
    uv_scale: float = 1.5,
) -> None:
    """Force flat shading and generate clean box/triplanar UVs for every face."""
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bm.faces.ensure_lookup_table()
    uv_layer = bm.loops.layers.uv.verify()

    for f in bm.faces:
        f.smooth = False
        n = f.normal
        ax, ay, az = abs(n.x), abs(n.y), abs(n.z)
        for loop in f.loops:
            co = loop.vert.co
            if az >= ax and az >= ay:
                u, v = co.x * uv_scale, co.y * uv_scale
            elif ax >= ay and ax >= az:
                u, v = co.y * uv_scale, co.z * uv_scale
            else:
                u, v = co.x * uv_scale, co.z * uv_scale
            loop[uv_layer].uv = (u, v)

    bm.to_mesh(mesh)
    bm.free()
    mesh.update()


def bake_gouraud_ao(
    obj: bpy.types.Object,
    ground_darkening: float = 0.32,
    crevice_strength: float = 0.45,
) -> None:
    """Bake fast geometric Gouraud crevice/underside AO into vertex color layer 'Col'."""
    mesh = obj.data
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bm.verts.ensure_lookup_table()
    bm.faces.ensure_lookup_table()
    bm.normal_update()

    if not bm.verts:
        bm.free()
        return

    zs = [v.co.z for v in bm.verts]
    z_min, z_max = min(zs), max(zs)
    z_span = max(z_max - z_min, 1e-4)

    # Compute centroid & bounding radius for proximity darkening
    center = sum((v.co for v in bm.verts), Vector((0, 0, 0))) / len(bm.verts)
    max_r = max(((v.co - center).length for v in bm.verts), default=1.0)
    max_r = max(max_r, 1e-4)

    color_layer = bm.loops.layers.color.get("Col")
    if color_layer is None:
        color_layer = bm.loops.layers.color.new("Col")

    for f in bm.faces:
        fn = f.normal
        # Downward-facing surfaces are darker (lantern-from-above / ground shadow)
        up_dot = max(-1.0, min(1.0, fn.z))
        dir_factor = 0.72 + 0.28 * (0.5 + 0.5 * up_dot)

        for loop in f.loops:
            v = loop.vert
            z_norm = (v.co.z - z_min) / z_span
            ground_f = (1.0 - ground_darkening) + ground_darkening * (z_norm ** 0.65)

            # Concave dihedral angle darkening (crevice AO)
            concave = 0.0
            for e in v.link_edges:
                if len(e.link_faces) == 2:
                    f1, f2 = e.link_faces[0], e.link_faces[1]
                    # Check if edge is concave
                    mid1 = f1.calc_center_median()
                    mid2 = f2.calc_center_median()
                    if (mid2 - mid1).dot(f1.normal) > 0.001:
                        ang = f1.normal.angle(f2.normal, 0.0)
                        concave = max(concave, min(1.0, ang / 1.5))

            # Slight radial darkening near interior joints
            r_norm = (v.co - center).length / max_r
            radial_f = 0.80 + 0.20 * min(1.0, r_norm * 1.15)

            val = dir_factor * ground_f * radial_f * (1.0 - crevice_strength * concave)
            val = max(0.22, min(1.0, val))
            # Slight cool-sepia shadow tint in deep crevices
            loop[color_layer] = (val, val * 0.985, val * 0.96, 1.0)

    bm.to_mesh(mesh)
    bm.free()
    mesh.update()


def _finalize_bmesh(
    bm: bmesh.types.BMesh,
    name: str,
    loc: Sequence[float] = (0, 0, 0),
    rot: Sequence[float] = (0, 0, 0),
    mat: bpy.types.Material | None = None,
    uv_scale: float = 1.6,
    col: bpy.types.Collection | None = None,
) -> bpy.types.Object:
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()

    _apply_flat_and_uv(mesh, uv_scale=uv_scale)
    obj = bpy.data.objects.new(name, mesh)
    obj.location = Vector(loc)
    obj.rotation_euler = Euler(rot, "XYZ")
    if mat is not None:
        obj.data.materials.append(mat)
    _link_obj(obj, col)
    return obj


def _jitter_bm(bm: bmesh.types.BMesh, amount: float, seed: int) -> None:
    if amount <= 0.0:
        return
    rng = random.Random(seed)
    for v in bm.verts:
        v.co.x += rng.uniform(-amount, amount)
        v.co.y += rng.uniform(-amount, amount)
        v.co.z += rng.uniform(-amount, amount)


# ---------------------------------------------------------------------------
# Strict anti-round angular geometry builders
# ---------------------------------------------------------------------------
def chiseled_prism(
    name: str,
    size: Sequence[float] = (0.4, 0.4, 0.6),
    loc: Sequence[float] = (0, 0, 0),
    rot: Sequence[float] = (0, 0, 0),
    sides: int = 6,
    taper: float = 1.0,
    chamfer: float = 0.04,
    jitter: float = 0.0,
    seed: int = 0,
    mat: bpy.types.Material | None = None,
    uv_scale: float = 1.6,
) -> bpy.types.Object:
    """Angular 4-8 sided chiseled prism/block with optional top taper and hard chamfer."""
    sides = max(3, min(8, int(sides)))
    sx, sy, sz = float(size[0]), float(size[1]), float(size[2])
    bm = bmesh.new()

    bot_ring = []
    top_ring = []
    phase = math.pi / sides if sides == 4 else 0.0
    for i in range(sides):
        a = phase + 2.0 * math.pi * i / sides
        cx, cy = math.cos(a), math.sin(a)
        bot_ring.append(bm.verts.new((cx * sx * 0.5, cy * sy * 0.5, -sz * 0.5)))
        top_ring.append(bm.verts.new((cx * sx * 0.5 * taper, cy * sy * 0.5 * taper, sz * 0.5)))

    for i in range(sides):
        ni = (i + 1) % sides
        bm.faces.new((bot_ring[i], bot_ring[ni], top_ring[ni], top_ring[i]))
    bm.faces.new(list(reversed(bot_ring)))
    bm.faces.new(top_ring)

    if chamfer > 0.0:
        bmesh.ops.bevel(
            bm,
            geom=list(bm.edges),
            offset=min(chamfer, min(sx, sy, sz) * 0.22),
            segments=1,
            affect="EDGES",
            clamp_overlap=True,
        )

    _jitter_bm(bm, jitter, seed)
    return _finalize_bmesh(bm, name, loc=loc, rot=rot, mat=mat, uv_scale=uv_scale)


def tapered_limb(
    name: str,
    points: Sequence[Sequence[float]],
    radii: Sequence[float | tuple[float, float]],
    sides: int = 5,
    jitter: float = 0.0,
    seed: int = 0,
    cap_ends: bool = True,
    joint_bulge: float = 0.0,
    mat: bpy.types.Material | None = None,
    uv_scale: float = 2.0,
) -> bpy.types.Object:
    """Angular faceted lofted limb, stilt, pipe, hose, spine, or horn along 3D polyline."""
    sides = max(3, min(8, int(sides)))
    pts = [Vector(p) for p in points]
    assert len(pts) >= 2 and len(pts) == len(radii), "points and radii must match and have >=2 stations"

    bm = bmesh.new()
    rings: list[list[bmesh.types.BMVert]] = []

    for idx, (pt, rad) in enumerate(zip(pts, radii)):
        if isinstance(rad, (tuple, list)):
            rx, ry = float(rad[0]), float(rad[1])
        else:
            rx = ry = float(rad)
        if joint_bulge > 0.0 and 0 < idx < len(pts) - 1:
            rx *= 1.0 + joint_bulge
            ry *= 1.0 + joint_bulge

        if idx == 0:
            tangent = (pts[1] - pts[0]).normalized()
        elif idx == len(pts) - 1:
            tangent = (pts[-1] - pts[-2]).normalized()
        else:
            tangent = (pts[idx + 1] - pts[idx - 1]).normalized()
        if tangent.length < 1e-6:
            tangent = Vector((0, 0, 1))

        ref = Vector((0, 0, 1)) if abs(tangent.z) < 0.92 else Vector((1, 0, 0))
        binorm = tangent.cross(ref).normalized()
        norm = binorm.cross(tangent).normalized()

        ring = []
        for s in range(sides):
            a = 2.0 * math.pi * s / sides
            offset = norm * (math.cos(a) * rx) + binorm * (math.sin(a) * ry)
            ring.append(bm.verts.new(pt + offset))
        rings.append(ring)

    for r_i in range(len(rings) - 1):
        r0, r1 = rings[r_i], rings[r_i + 1]
        for s in range(sides):
            ns = (s + 1) % sides
            bm.faces.new((r0[s], r0[ns], r1[ns], r1[s]))

    if cap_ends:
        bm.faces.new(list(reversed(rings[0])))
        bm.faces.new(rings[-1])

    _jitter_bm(bm, jitter, seed)
    return _finalize_bmesh(bm, name, mat=mat, uv_scale=uv_scale)


def faceted_vessel(
    name: str,
    profile: Sequence[tuple[float, float]],
    sides: int = 7,
    loc: Sequence[float] = (0, 0, 0),
    rot: Sequence[float] = (0, 0, 0),
    jitter: float = 0.0,
    seed: int = 0,
    hollow_top: bool = False,
    wall: float = 0.02,
    mat: bpy.types.Material | None = None,
    uv_scale: float = 1.8,
) -> bpy.types.Object:
    """Angular 5-8 sided revolved vessel/housing/bell/collar from (z, radius) stations."""
    sides = max(4, min(8, int(sides)))
    bm = bmesh.new()
    rings = []

    for z, r in profile:
        r_clamped = max(0.002, float(r))
        ring = []
        for s in range(sides):
            a = 2.0 * math.pi * s / sides
            ring.append(bm.verts.new((math.cos(a) * r_clamped, math.sin(a) * r_clamped, float(z))))
        rings.append(ring)

    for i in range(len(rings) - 1):
        r0, r1 = rings[i], rings[i + 1]
        for s in range(sides):
            ns = (s + 1) % sides
            bm.faces.new((r0[s], r0[ns], r1[ns], r1[s]))

    bm.faces.new(list(reversed(rings[0])))

    if hollow_top and len(profile) >= 2:
        top_z, top_r = profile[-1]
        inner_r = max(0.005, top_r - wall)
        depth_z = profile[max(0, len(profile) - 2)][0]
        rim_in = [
            bm.verts.new((math.cos(2.0 * math.pi * s / sides) * inner_r, math.sin(2.0 * math.pi * s / sides) * inner_r, top_z))
            for s in range(sides)
        ]
        bot_in = [
            bm.verts.new((math.cos(2.0 * math.pi * s / sides) * inner_r * 0.85, math.sin(2.0 * math.pi * s / sides) * inner_r * 0.85, depth_z))
            for s in range(sides)
        ]
        for s in range(sides):
            ns = (s + 1) % sides
            bm.faces.new((rings[-1][s], rings[-1][ns], rim_in[ns], rim_in[s]))
            bm.faces.new((rim_in[s], rim_in[ns], bot_in[ns], bot_in[s]))
        bm.faces.new(bot_in)
    else:
        bm.faces.new(rings[-1])

    _jitter_bm(bm, jitter, seed)
    return _finalize_bmesh(bm, name, loc=loc, rot=rot, mat=mat, uv_scale=uv_scale)


def faceted_skull(
    name: str,
    scale: Sequence[float] = (0.18, 0.22, 0.24),
    loc: Sequence[float] = (0, 0, 0),
    rot: Sequence[float] = (0, 0, 0),
    brow_ridge: bool = True,
    jaw: bool = True,
    mat: bpy.types.Material | None = None,
) -> bpy.types.Object:
    """Chiseled angular cranium, brow ridge, cheekbones, and gaunt jaw (no spheres!)."""
    sx, sy, sz = float(scale[0]), float(scale[1]), float(scale[2])
    # Built as stacked angular 6-sided asymmetric cross-sections
    stations = [
        # (z_frac, rx_frac, ry_front, ry_back)
        (-0.50, 0.42, 0.45, 0.30),  # chin / jaw base
        (-0.22, 0.62, 0.68, 0.45),  # jaw / cheeks
        (0.05, 0.82, 0.78, 0.76),   # cheekbones / eye level
        (0.25, 0.88, 0.92 if brow_ridge else 0.80, 0.88),  # brow ridge
        (0.55, 0.80, 0.74, 0.86),   # upper cranium
        (0.85, 0.42, 0.40, 0.48),   # crown
    ]
    if not jaw:
        stations = stations[2:]

    bm = bmesh.new()
    rings = []
    angles = [0.0, 0.55, 1.35, math.pi, -1.35, -0.55]  # 6 angular anatomical planes (+Y is front)
    for zf, rx, ryf, ryb in stations:
        ring = []
        for a in angles:
            # +Y is front (cos/sin mapped so angle=0 is +Y)
            x = math.sin(a) * rx * sx
            ca = math.cos(a)
            y = ca * (ryf if ca >= 0 else ryb) * sy
            z = zf * sz
            ring.append(bm.verts.new((x, y, z)))
        rings.append(ring)

    n = len(angles)
    for i in range(len(rings) - 1):
        r0, r1 = rings[i], rings[i + 1]
        for s in range(n):
            ns = (s + 1) % n
            bm.faces.new((r0[s], r0[ns], r1[ns], r1[s]))
    bm.faces.new(list(reversed(rings[0])))
    bm.faces.new(rings[-1])
    return _finalize_bmesh(bm, name, loc=loc, rot=rot, mat=mat, uv_scale=3.0)


def gaunt_torso(
    name: str,
    height: float = 0.62,
    width: float = 0.36,
    depth: float = 0.22,
    loc: Sequence[float] = (0, 0, 0),
    rot: Sequence[float] = (0, 0, 0),
    rib_ridges: int = 3,
    hunch: float = 0.05,
    mat: bpy.types.Material | None = None,
) -> bpy.types.Object:
    """Angular emaciated ribcage/torso with chiseled planes and protruding rib ridges."""
    bm = bmesh.new()
    stations = [
        (0.00, 0.62, 0.58, 0.0),          # pelvis
        (0.24, 0.52, 0.52, 0.01),         # narrow waist
        (0.50, 0.84, 0.80, hunch * 0.4),  # lower ribs
        (0.76, 1.00, 0.92, hunch * 0.8),  # chest/shoulders
        (0.94, 0.72, 0.68, hunch),        # clavicle
        (1.00, 0.36, 0.38, hunch * 1.1),  # neck base
    ]
    sides = 6
    rings = []
    for zf, wf, df, yf in stations:
        ring = []
        for s in range(sides):
            a = math.pi / sides + 2.0 * math.pi * s / sides
            x = math.cos(a) * width * 0.5 * wf
            y = math.sin(a) * depth * 0.5 * df + yf
            z = zf * height
            ring.append(bm.verts.new((x, y, z)))
        rings.append(ring)

    for i in range(len(rings) - 1):
        r0, r1 = rings[i], rings[i + 1]
        for s in range(sides):
            ns = (s + 1) % sides
            bm.faces.new((r0[s], r0[ns], r1[ns], r1[s]))
    bm.faces.new(list(reversed(rings[0])))
    bm.faces.new(rings[-1])

    # Add protruding angular rib bars across the mid-section
    for r_idx in range(rib_ridges):
        zf = 0.36 + 0.14 * r_idx
        rz = zf * height
        rw = width * (0.44 + 0.06 * r_idx)
        rd = depth * (0.44 + 0.04 * r_idx)
        ry = hunch * zf
        bmesh.ops.create_cube(
            bm,
            size=1.0,
            matrix=Matrix.Translation((0, ry, rz)) @ Matrix.Diagonal((rw * 2.05, rd * 1.95, height * 0.042, 1.0)),
        )

    return _finalize_bmesh(bm, name, loc=loc, rot=rot, mat=mat, uv_scale=2.0)


def jagged_drapery(
    name: str,
    width: float = 0.5,
    height: float = 0.7,
    segments_x: int = 5,
    segments_y: int = 5,
    loc: Sequence[float] = (0, 0, 0),
    rot: Sequence[float] = (0, 0, 0),
    tatters: float = 0.15,
    fold_depth: float = 0.045,
    curve_angle: float = 0.0,
    thickness: float = 0.012,
    seed: int = 0,
    mat: bpy.types.Material | None = None,
) -> bpy.types.Object:
    """Angular tattered cloth, webbing, shroud, or membrane with sharp folds & jagged hem."""
    rng = random.Random(seed)
    bm = bmesh.new()
    grid = []

    for iy in range(segments_y + 1):
        v = iy / float(segments_y)  # 0 at top, 1 at bottom
        row = []
        for ix in range(segments_x + 1):
            u = ix / float(segments_x) - 0.5  # -0.5..0.5
            x = u * width
            z = -v * height
            if iy == segments_y and tatters > 0.0:
                z += rng.uniform(-tatters, tatters * 0.5)
            y = math.sin(ix * 1.7 + seed) * fold_depth * (0.25 + 0.75 * v)
            if abs(curve_angle) > 1e-4:
                ang = u * curve_angle
                r_c = width / max(abs(curve_angle), 1e-4)
                x = math.sin(ang) * (r_c + y)
                y = (math.cos(ang) - 1.0) * r_c + y
            row.append(bm.verts.new((x, y, z)))
        grid.append(row)

    for iy in range(segments_y):
        for ix in range(segments_x):
            bm.faces.new((grid[iy][ix], grid[iy][ix + 1], grid[iy + 1][ix + 1], grid[iy + 1][ix]))

    if thickness > 0.0:
        bmesh.ops.solidify(bm, geom=list(bm.faces), thickness=thickness)

    return _finalize_bmesh(bm, name, loc=loc, rot=rot, mat=mat, uv_scale=2.2)


def angular_armor_plate(
    name: str,
    width: float = 0.34,
    height: float = 0.38,
    thickness: float = 0.025,
    loc: Sequence[float] = (0, 0, 0),
    rot: Sequence[float] = (0, 0, 0),
    bend_angle: float = 0.75,
    ridge: float = 0.028,
    panels: int = 4,
    mat: bpy.types.Material | None = None,
) -> bpy.types.Object:
    """Chiseled faceted armor/hull/collar plate with central ridge and hard creases."""
    bm = bmesh.new()
    panels = max(2, min(6, int(panels)))
    top_row = []
    bot_row = []
    radius = width / max(bend_angle, 0.15)
    for i in range(panels + 1):
        t = i / float(panels) - 0.5
        ang = t * bend_angle
        ridge_bump = ridge * max(0.0, 1.0 - abs(t) * 2.2)
        r = radius + ridge_bump
        x = math.sin(ang) * r
        y = math.cos(ang) * r - radius
        taper_h = height * (1.0 - 0.14 * abs(t) * 2.0)
        bot_row.append(bm.verts.new((x, y, -taper_h * 0.5)))
        top_row.append(bm.verts.new((x * 0.92, y, taper_h * 0.5)))

    for i in range(panels):
        bm.faces.new((bot_row[i], bot_row[i + 1], top_row[i + 1], top_row[i]))

    bmesh.ops.solidify(bm, geom=list(bm.faces), thickness=thickness)
    return _finalize_bmesh(bm, name, loc=loc, rot=rot, mat=mat, uv_scale=2.2)


def beveled_blade(
    name: str,
    length: float = 0.65,
    width: float = 0.075,
    thickness: float = 0.018,
    loc: Sequence[float] = (0, 0, 0),
    rot: Sequence[float] = (0, 0, 0),
    curve: float = 0.0,
    tip_ratio: float = 0.22,
    segments: int = 6,
    mat: bpy.types.Material | None = None,
) -> bpy.types.Object:
    """Sharp diamond-section weapon blade along +Z with tapered point and optional curve."""
    bm = bmesh.new()
    rings = []
    tip_start = 1.0 - tip_ratio

    for i in range(segments):
        t = i / float(segments)
        z = t * length
        x_curve = curve * (t * t)
        w = width * (1.0 if t < tip_start else max(0.18, 1.0 - (t - tip_start) / max(tip_ratio, 1e-4)))
        th = thickness * (1.0 - 0.45 * t)
        ring = [
            bm.verts.new((x_curve + w * 0.5, 0.0, z)),       # front edge
            bm.verts.new((x_curve, th * 0.5, z)),            # right spine ridge
            bm.verts.new((x_curve - w * 0.5, 0.0, z)),       # back edge
            bm.verts.new((x_curve, -th * 0.5, z)),           # left spine ridge
        ]
        rings.append(ring)

    tip = bm.verts.new((curve, 0.0, length))
    for i in range(len(rings) - 1):
        r0, r1 = rings[i], rings[i + 1]
        for s in range(4):
            ns = (s + 1) % 4
            bm.faces.new((r0[s], r0[ns], r1[ns], r1[s]))

    bm.faces.new(list(reversed(rings[0])))
    last = rings[-1]
    for s in range(4):
        ns = (s + 1) % 4
        bm.faces.new((last[s], last[ns], tip))

    return _finalize_bmesh(bm, name, loc=loc, rot=rot, mat=mat, uv_scale=2.5)


def craggy_extrude(
    name: str,
    polygon_2d: Sequence[tuple[float, float]],
    depth: float = 0.08,
    loc: Sequence[float] = (0, 0, 0),
    rot: Sequence[float] = (0, 0, 0),
    taper_front: float = 0.85,
    jitter: float = 0.0,
    seed: int = 0,
    mat: bpy.types.Material | None = None,
    uv_scale: float = 2.0,
) -> bpy.types.Object:
    """Extrude a 2D angular silhouette polygon (in XZ plane) along Y into a faceted 3D slab."""
    bm = bmesh.new()
    cx = sum(p[0] for p in polygon_2d) / len(polygon_2d)
    cz = sum(p[1] for p in polygon_2d) / len(polygon_2d)

    back_v = [bm.verts.new((px, -depth * 0.5, pz)) for px, pz in polygon_2d]
    front_v = [
        bm.verts.new((cx + (px - cx) * taper_front, depth * 0.5, cz + (pz - cz) * taper_front))
        for px, pz in polygon_2d
    ]

    n = len(polygon_2d)
    for i in range(n):
        ni = (i + 1) % n
        bm.faces.new((back_v[i], back_v[ni], front_v[ni], front_v[i]))
    bm.faces.new(list(reversed(back_v)))
    bm.faces.new(front_v)

    _jitter_bm(bm, jitter, seed)
    return _finalize_bmesh(bm, name, loc=loc, rot=rot, mat=mat, uv_scale=uv_scale)


def bolt_ring(
    name: str,
    center: Sequence[float] = (0, 0, 0),
    radius: float = 0.14,
    count: int = 8,
    normal_axis: str = "Y",
    size: float = 0.016,
    mat: bpy.types.Material | None = None,
) -> bpy.types.Object:
    """Ring of chunky 4-sided pyramid/hex rivets around a flange, porthole, or collar."""
    bm = bmesh.new()
    c = Vector(center)
    for i in range(count):
        a = 2.0 * math.pi * i / count
        if normal_axis.upper() == "Z":
            pos = c + Vector((math.cos(a) * radius, math.sin(a) * radius, 0.0))
        elif normal_axis.upper() == "X":
            pos = c + Vector((0.0, math.cos(a) * radius, math.sin(a) * radius))
        else:
            pos = c + Vector((math.cos(a) * radius, 0.0, math.sin(a) * radius))
        bmesh.ops.create_cone(
            bm,
            cap_ends=True,
            cap_tris=False,
            segments=5,
            radius1=size,
            radius2=size * 0.55,
            depth=size * 1.1,
            matrix=Matrix.Translation(pos),
        )
    return _finalize_bmesh(bm, name, mat=mat, uv_scale=4.0)


def angular_arch(
    name: str,
    width: float = 1.6,
    height: float = 2.2,
    depth: float = 0.42,
    thickness: float = 0.24,
    segments: int = 5,
    loc: Sequence[float] = (0, 0, 0),
    rot: Sequence[float] = (0, 0, 0),
    mat: bpy.types.Material | None = None,
) -> bpy.types.Object:
    """Faceted gothic archway/frame with crisp angular voussoirs."""
    half_w = width * 0.5
    spring_z = height * 0.58
    pts = [Vector((-half_w, 0.0, 0.0)), Vector((-half_w, 0.0, spring_z))]
    for i in range(1, segments):
        t = i / float(segments)
        a = math.pi * (1.0 - t)
        x = math.cos(a) * half_w
        # Slight pointed gothic peak
        z = spring_z + math.sin(a) * (height - spring_z) + (1.0 - abs(t - 0.5) * 2.0) * 0.14
        pts.append(Vector((x, 0.0, z)))
    pts.append(Vector((half_w, 0.0, spring_z)))
    pts.append(Vector((half_w, 0.0, 0.0)))
    radii = [(thickness * 0.5, depth * 0.5)] * len(pts)
    obj = tapered_limb(name, pts, radii, sides=4, mat=mat, uv_scale=1.2)
    obj.location = Vector(loc)
    obj.rotation_euler = Euler(rot, "XYZ")
    return obj


# ---------------------------------------------------------------------------
# Joining, grounding, and glTF 2.0 export
# ---------------------------------------------------------------------------
def join_objects(
    objs: Sequence[bpy.types.Object],
    name: str,
    ground_to_z0: bool = True,
    apply_ao: bool = True,
) -> bpy.types.Object:
    """Join parts into one clean mesh, optionally ground to Z=0 and bake Gouraud AO."""
    valid = [o for o in objs if o is not None and o.type == "MESH"]
    assert valid, "join_objects requires at least one mesh object"

    bpy.ops.object.select_all(action="DESELECT")
    for o in valid:
        o.select_set(True)
    bpy.context.view_layer.objects.active = valid[0]
    if len(valid) > 1:
        bpy.ops.object.join()

    merged = bpy.context.view_layer.objects.active
    merged.name = name
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    if ground_to_z0:
        min_z = min(v.co.z for v in merged.data.vertices)
        for v in merged.data.vertices:
            v.co.z -= min_z
        merged.data.update()

    if apply_ao:
        bake_gouraud_ao(merged)

    # Ensure every face stays crisp flat-shaded
    for poly in merged.data.polygons:
        poly.use_smooth = False
    merged.data.update()
    return merged


def mesh_stats(obj: bpy.types.Object) -> dict[str, int]:
    mesh = obj.data
    mesh.calc_loop_triangles()
    return {
        "verts": len(mesh.vertices),
        "faces": len(mesh.polygons),
        "tris": len(mesh.loop_triangles),
        "materials": len(mesh.materials),
    }


def export_glb(obj_or_objs: bpy.types.Object | Sequence[bpy.types.Object], filepath: str | Path) -> dict:
    """Export object(s) to glTF 2.0 binary (.glb) with embedded NEAREST-filtered textures."""
    out = Path(filepath)
    out.parent.mkdir(parents=True, exist_ok=True)

    objs = [obj_or_objs] if isinstance(obj_or_objs, bpy.types.Object) else list(obj_or_objs)
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]

    bpy.ops.export_scene.gltf(
        filepath=str(out),
        export_format="GLB",
        use_selection=True,
        export_apply=True,
        export_texcoords=True,
        export_normals=True,
        export_materials="EXPORT",
        export_image_format="AUTO",
    )

    total_tris = 0
    total_verts = 0
    for o in objs:
        if o.type == "MESH":
            st = mesh_stats(o)
            total_tris += st["tris"]
            total_verts += st["verts"]
    return {
        "path": str(out),
        "tris": total_tris,
        "verts": total_verts,
        "size_kb": round(out.stat().st_size / 1024.0, 1),
    }


# ---------------------------------------------------------------------------
# Dark Gothic Horror Render Rig & Retro Post-Processing
# ---------------------------------------------------------------------------
def _bounds_of(objs: Sequence[bpy.types.Object]) -> tuple[Vector, Vector, Vector]:
    pts = []
    for o in objs:
        if o.type == "MESH":
            for corner in o.bound_box:
                pts.append(o.matrix_world @ Vector(corner))
    if not pts:
        return Vector((0, 0, 0)), Vector((1, 1, 1)), Vector((0, 0, 0.5))
    mn = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
    mx = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
    return mn, mx, (mn + mx) * 0.5


def _setup_horror_stage(target_objs: Sequence[bpy.types.Object]) -> list[bpy.types.Object]:
    """Build dark weathered stone floor + moody directional lantern & cold rim lighting."""
    created: list[bpy.types.Object] = []
    mn, mx, center = _bounds_of(target_objs)
    span = max((mx - mn).length, 0.25)

    # Dark stone dungeon floor slab
    floor_mat = get_material("dark_stone", tint=(0.14, 0.17, 0.17), seed=91, res=256, name="mat_stage_floor")
    floor = chiseled_prism(
        "_stage_floor",
        size=(span * 6.5, span * 6.5, span * 0.08),
        loc=(center.x, center.y, mn.z - span * 0.04),
        sides=8,
        chamfer=0.0,
        mat=floor_mat,
        uv_scale=max(0.5, 2.2 / span),
    )
    bake_gouraud_ao(floor, ground_darkening=0.1, crevice_strength=0.1)
    created.append(floor)

    # Warm-amber lantern key light (high contrast, crisp shadows, strong subject readability)
    key_data = bpy.data.lights.new("_key_lantern", type="AREA")
    key_data.energy = 88.0 * (span * span)
    key_data.color = (1.0, 0.83, 0.62)
    key_data.size = span * 0.55
    key = bpy.data.objects.new("_key_lantern", key_data)
    key.location = center + Vector((span * 1.25, -span * 1.45, span * 1.20))
    key.rotation_euler = (center - key.location).to_track_quat("-Z", "Y").to_euler()
    _link_obj(key)
    created.append(key)

    # Cold sea-green / steel rim light to carve out angular silhouette & light rear 3/4
    rim_data = bpy.data.lights.new("_rim_cold", type="AREA")
    rim_data.energy = 68.0 * (span * span)
    rim_data.color = (0.48, 0.82, 0.80)
    rim_data.size = span * 0.75
    rim = bpy.data.objects.new("_rim_cold", rim_data)
    rim.location = center + Vector((-span * 1.35, span * 1.35, span * 0.95))
    rim.rotation_euler = (center - rim.location).to_track_quat("-Z", "Y").to_euler()
    _link_obj(rim)
    created.append(rim)

    # Secondary warm-ochre rear-right kicker so rear/profile views stay gritty and legible
    kick_data = bpy.data.lights.new("_kick_rear", type="AREA")
    kick_data.energy = 38.0 * (span * span)
    kick_data.color = (0.95, 0.72, 0.48)
    kick_data.size = span * 0.65
    kick = bpy.data.objects.new("_kick_rear", kick_data)
    kick.location = center + Vector((span * 1.45, span * 1.15, span * 0.65))
    kick.rotation_euler = (center - kick.location).to_track_quat("-Z", "Y").to_euler()
    _link_obj(kick)
    created.append(kick)

    # Low eerie fill from front-left so dark textures still read
    fill_data = bpy.data.lights.new("_fill_low", type="AREA")
    fill_data.energy = 24.0 * (span * span)
    fill_data.color = (0.52, 0.68, 0.66)
    fill_data.size = span * 1.3
    fill = bpy.data.objects.new("_fill_low", fill_data)
    fill.location = center + Vector((-span * 1.25, -span * 1.35, span * 0.35))
    fill.rotation_euler = (center - fill.location).to_track_quat("-Z", "Y").to_euler()
    _link_obj(fill)
    created.append(fill)

    return created


def _apply_retro_postprocess(img: Image.Image, dither: bool = True, vignette: float = 0.38) -> Image.Image:
    """Apply subtle PSX/Saturn 6-bit Bayer ordered dithering + dark dungeon vignette."""
    arr = np.asarray(img.convert("RGB"), dtype=np.float32) / 255.0
    h, w, _ = arr.shape

    if vignette > 0.0:
        yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
        ny = (yy / max(h - 1, 1) - 0.5) * 2.0
        nx = (xx / max(w - 1, 1) - 0.5) * 2.0
        dist = np.sqrt(nx * nx + ny * ny)
        vig = np.clip(1.0 - vignette * (dist ** 2.1), 0.35, 1.0)
        arr *= vig[..., None]

    if dither:
        # Subtle 5.5-bit (38-level) Bayer dither — authentic Saturn/Dreamcast/PSX crunch without destroying readability
        arr = _quantize_retro(arr, levels=38)

    return Image.fromarray((np.clip(arr, 0.0, 1.0) * 255.0).astype(np.uint8), mode="RGB")


def _render_angle_to_pil(
    target_objs: Sequence[bpy.types.Object],
    azimuth_deg: float,
    elev_deg: float,
    dist_mult: float,
    res: tuple[int, int],
    focus_z_ratio: float = 0.5,
    lens: float = 48.0,
) -> Image.Image:
    mn, mx, center = _bounds_of(target_objs)
    size = mx - mn
    radius = max(size.length * 0.5, 0.12)
    look_at = Vector((center.x, center.y, mn.z + size.z * focus_z_ratio))

    az = math.radians(azimuth_deg)
    el = math.radians(elev_deg)
    dist = radius * dist_mult
    cam_pos = look_at + Vector(
        (
            math.sin(az) * math.cos(el) * dist,
            -math.cos(az) * math.cos(el) * dist,
            math.sin(el) * dist,
        )
    )

    cam_data = bpy.data.cameras.new("_tmp_cam")
    cam_data.lens = lens
    cam_data.clip_start = 0.01
    cam_data.clip_end = 200.0
    cam = bpy.data.objects.new("_tmp_cam", cam_data)
    cam.location = cam_pos
    cam.rotation_euler = (look_at - cam_pos).to_track_quat("-Z", "Y").to_euler()
    _link_obj(cam)

    scene = bpy.context.scene
    scene.camera = cam
    scene.render.resolution_x = res[0]
    scene.render.resolution_y = res[1]
    scene.render.resolution_percentage = 100

    tmp_file = _TEX_CACHE_DIR / "_tmp_render.png"
    _TEX_CACHE_DIR.mkdir(parents=True, exist_ok=True)
    scene.render.filepath = str(tmp_file)
    bpy.ops.render.render(write_still=True)

    img = Image.open(tmp_file).convert("RGB")
    bpy.data.objects.remove(cam, do_unlink=True)
    bpy.data.cameras.remove(cam_data, do_unlink=True)
    return img


def render_retro_sheet(
    obj_or_objs: bpy.types.Object | Sequence[bpy.types.Object],
    out_path: str | Path,
    title: str = "",
    subtitle: str = "",
    panel_res: tuple[int, int] = (480, 560),
    dither: bool = True,
) -> Path:
    """Render a 3-angle dark horror turnaround sheet (Hero 3/4, Profile, Rear 3/4)."""
    objs = [obj_or_objs] if isinstance(obj_or_objs, bpy.types.Object) else list(obj_or_objs)
    stage_objs = _setup_horror_stage(objs)

    angles = [
        ("HERO 3/4", 32.0, 14.0, 2.35),
        ("SIDE PROFILE", 88.0, 10.0, 2.45),
        ("REAR 3/4", -142.0, 16.0, 2.40),
    ]
    panels = []
    for label, az, el, dm in angles:
        im = _render_angle_to_pil(objs, az, el, dm, panel_res, focus_z_ratio=0.50, lens=46.0)
        im = _apply_retro_postprocess(im, dither=dither, vignette=0.36)
        panels.append((label, im))

    for so in stage_objs:
        bpy.data.objects.remove(so, do_unlink=True)

    pad = 12
    header_h = 54 if title else 12
    pw, ph = panel_res
    total_w = pad * 4 + pw * 3
    total_h = header_h + ph + pad * 2
    canvas = Image.new("RGB", (total_w, total_h), (11, 14, 15))
    draw = ImageDraw.Draw(canvas)

    if title:
        draw.text((pad + 4, 10), title.upper(), fill=(214, 198, 168))
        if subtitle:
            draw.text((pad + 4, 30), subtitle, fill=(130, 156, 150))

    for idx, (label, im) in enumerate(panels):
        x0 = pad + idx * (pw + pad)
        y0 = header_h
        canvas.paste(im, (x0, y0))
        draw.rectangle([x0, y0, x0 + pw - 1, y0 + ph - 1], outline=(48, 58, 56), width=1)
        draw.rectangle([x0 + 8, y0 + ph - 26, x0 + 116, y0 + ph - 8], fill=(10, 13, 14))
        draw.text((x0 + 14, y0 + ph - 23), label, fill=(185, 175, 152))

    out = Path(out_path)
    out.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(out)
    return out


def render_retro_closeup(
    obj_or_objs: bpy.types.Object | Sequence[bpy.types.Object],
    out_path: str | Path,
    azimuth_deg: float = 24.0,
    elev_deg: float = 10.0,
    dist_mult: float = 1.48,
    focus_z_ratio: float = 0.56,
    res: tuple[int, int] = (768, 768),
    dither: bool = True,
) -> Path:
    """Render a dramatic tight close-up showcasing faceted geometry and NEAREST texels."""
    objs = [obj_or_objs] if isinstance(obj_or_objs, bpy.types.Object) else list(obj_or_objs)
    stage_objs = _setup_horror_stage(objs)
    im = _render_angle_to_pil(objs, azimuth_deg, elev_deg, dist_mult, res, focus_z_ratio=focus_z_ratio, lens=54.0)
    im = _apply_retro_postprocess(im, dither=dither, vignette=0.40)
    for so in stage_objs:
        bpy.data.objects.remove(so, do_unlink=True)

    out = Path(out_path)
    out.parent.mkdir(parents=True, exist_ok=True)
    im.save(out)
    return out


def render_retro_single(
    obj_or_objs: bpy.types.Object | Sequence[bpy.types.Object],
    azimuth_deg: float = 30.0,
    elev_deg: float = 14.0,
    dist_mult: float = 2.35,
    res: tuple[int, int] = (440, 440),
    dither: bool = True,
) -> Image.Image:
    """Render a single asset thumbnail PIL Image on the dark horror stage."""
    objs = [obj_or_objs] if isinstance(obj_or_objs, bpy.types.Object) else list(obj_or_objs)
    stage_objs = _setup_horror_stage(objs)
    im = _render_angle_to_pil(objs, azimuth_deg, elev_deg, dist_mult, res, focus_z_ratio=0.50, lens=46.0)
    im = _apply_retro_postprocess(im, dither=dither, vignette=0.35)
    for so in stage_objs:
        bpy.data.objects.remove(so, do_unlink=True)
    return im


def compose_retro_grid(
    cells: Sequence[tuple[str, str, Image.Image]],
    out_path: str | Path,
    title: str = "",
    cols: int = 3,
) -> Path:
    """Compose a dark gothic contact sheet from [(label, sublabel, pil_img), ...]."""
    assert cells, "compose_retro_grid requires at least one cell"
    cw, ch = cells[0][2].size
    rows = math.ceil(len(cells) / float(cols))
    pad = 12
    header_h = 46 if title else 12
    label_h = 34
    total_w = pad + cols * (cw + pad)
    total_h = header_h + rows * (ch + label_h + pad) + pad

    canvas = Image.new("RGB", (total_w, total_h), (11, 14, 15))
    draw = ImageDraw.Draw(canvas)
    if title:
        draw.text((pad + 4, 14), title.upper(), fill=(214, 198, 168))

    for idx, (label, sub, im) in enumerate(cells):
        r, c = divmod(idx, cols)
        x0 = pad + c * (cw + pad)
        y0 = header_h + r * (ch + label_h + pad)
        canvas.paste(im, (x0, y0))
        draw.rectangle([x0, y0, x0 + cw - 1, y0 + ch - 1], outline=(48, 58, 56), width=1)
        draw.text((x0 + 6, y0 + ch + 4), label, fill=(212, 196, 164))
        if sub:
            draw.text((x0 + 6, y0 + ch + 18), sub, fill=(130, 154, 148))

    out = Path(out_path)
    out.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(out)
    return out
