#!/usr/bin/env python3
"""Build 12 Sega Saturn / PSX angular low-poly MD3 gothic city-street decorations
for the Vesper Ossuary exterior city navigation prototype.

Run in Blender 5.4:
    TMPDIR="$PWD/build/.tmp" blender -b --factory-startup --python-exit-code 1 \
        -P prototypes/psx_city_decor/build_city_decor.py

Strict style & engine contract:
  - Strictly ZERO spheres or smooth cylinders: every prop is built from crisp
    flat-faceted 3-/4-/6-/8-sided angular polyhedra via Blender bmesh with
    per-face flat normals.
  - Authored in MD3 space (+X forward, +Y left, +Z up, floor z_min = 0.000 m,
    32 MD3 units = 1 m), which vesper::md3::Model decodes directly into native
    engine space (+X right, +Y up, -Z forward, floor Y = 0.000 m).
  - 256x256 uncompressed 32-bit top-left TGA skins in skins/<id>.tga with strict
    RGB555 quantization + 4x4 Bayer ordered dithering.
  - 16-frame seamless looping animations @ 12 fps on swaying/moving street props
    (streetlamp, apothecary sign, oxblood banner, stone fountain, reliquary
    shrine candles, bollard chain, market stall awning), 1-frame static on rigid
    heavy props.
  - Standard MD3 tags (tag_origin, tag_center, tag_top, tag_head, tag_weakpoint,
    tag_weapon; plus tag_light on glowing lantern/shrine props).
"""
from __future__ import annotations

import hashlib
import json
import math
import struct
import sys
from pathlib import Path
from typing import Any, Callable

import bmesh
import bpy
import numpy as np
from mathutils import Euler, Vector

THIS_DIR = Path(__file__).resolve().parent
PROTOTYPES_DIR = THIS_DIR.parent
ROSTER_DIR = PROTOTYPES_DIR / "cc0_enemy_roster"
PSX_DIR = PROTOTYPES_DIR / "cc0_enemy_roster_psx"
for _p in (str(ROSTER_DIR), str(PSX_DIR)):
    if _p not in sys.path:
        sys.path.insert(0, _p)

from md3_writer import read_md3, validate_md3, write_md3  # noqa: E402
from psx_painter import ATLAS_ZONES, quantize_rgb555_bayer  # noqa: E402

ANIM_FRAMES = 16
ANIM_FPS = 12
MAX_TRIS = 600


# ---------------------------------------------------------------------------
# City-Street Saturn / PSX Texture Painter (256x256 RGB555 + 4x4 Bayer TGA)
# ---------------------------------------------------------------------------
def _pixel_noise(h: int, w: int, gy: int, gx: int, rng: np.random.Generator) -> np.ndarray:
    grid = rng.random((gy, gx), dtype=np.float32)
    yi = np.floor(np.linspace(0.0, gy, h, endpoint=False)).astype(np.int32) % gy
    xi = np.floor(np.linspace(0.0, gx, w, endpoint=False)).astype(np.int32) % gx
    return grid[yi[:, None], xi[None, :]]


def _crisp_fbm(
    h: int,
    w: int,
    rng: np.random.Generator,
    octaves: tuple[tuple[int, int, float], ...],
) -> np.ndarray:
    acc = np.zeros((h, w), dtype=np.float32)
    wsum = 0.0
    for gy, gx, wt in octaves:
        acc += _pixel_noise(h, w, gy, gx, rng) * wt
        wsum += wt
    return acc / max(wsum, 1e-6)


CITY_FINISHES: dict[str, dict[str, Any]] = {
    "ashlar_stone": {
        "base": (0.44, 0.43, 0.41),
        "dark": (0.14, 0.14, 0.16),
        "hi": (0.72, 0.70, 0.65),
        "accent": (0.24, 0.34, 0.28),
        "pattern": "ashlar",
        "dither": 0.072,
    },
    "wet_slate": {
        "base": (0.26, 0.30, 0.34),
        "dark": (0.07, 0.09, 0.12),
        "hi": (0.56, 0.62, 0.68),
        "accent": (0.18, 0.28, 0.30),
        "pattern": "slate",
        "dither": 0.072,
    },
    "wrought_iron": {
        "base": (0.22, 0.23, 0.26),
        "dark": (0.05, 0.06, 0.08),
        "hi": (0.54, 0.56, 0.60),
        "accent": (0.44, 0.21, 0.10),
        "pattern": "iron",
        "dither": 0.070,
    },
    "tarnished_brass": {
        "base": (0.64, 0.49, 0.24),
        "dark": (0.20, 0.14, 0.06),
        "hi": (0.94, 0.82, 0.46),
        "accent": (0.22, 0.45, 0.38),
        "pattern": "iron",
        "dither": 0.068,
    },
    "aged_timber": {
        "base": (0.38, 0.26, 0.17),
        "dark": (0.11, 0.07, 0.05),
        "hi": (0.62, 0.46, 0.31),
        "accent": (0.22, 0.19, 0.15),
        "pattern": "timber",
        "dither": 0.075,
    },
    "oxblood_cloth": {
        "base": (0.48, 0.12, 0.14),
        "dark": (0.16, 0.03, 0.05),
        "hi": (0.76, 0.28, 0.26),
        "accent": (0.82, 0.74, 0.58),
        "pattern": "cloth",
        "dither": 0.074,
    },
    "amber_glass": {
        "base": (0.94, 0.68, 0.22),
        "dark": (0.28, 0.14, 0.04),
        "hi": (1.00, 0.96, 0.72),
        "accent": (1.00, 0.86, 0.42),
        "pattern": "leaded_glass",
        "emissive": 0.85,
        "dither": 0.055,
    },
    "rippling_water": {
        "base": (0.16, 0.34, 0.38),
        "dark": (0.04, 0.11, 0.15),
        "hi": (0.64, 0.84, 0.86),
        "accent": (0.40, 0.66, 0.68),
        "pattern": "water",
        "dither": 0.068,
    },
    "verdigris_copper": {
        "base": (0.26, 0.48, 0.42),
        "dark": (0.07, 0.16, 0.15),
        "hi": (0.58, 0.78, 0.68),
        "accent": (0.46, 0.36, 0.20),
        "pattern": "iron",
        "dither": 0.070,
    },
    "chalky_bone": {
        "base": (0.78, 0.73, 0.62),
        "dark": (0.28, 0.24, 0.18),
        "hi": (0.96, 0.94, 0.86),
        "accent": (0.48, 0.16, 0.14),
        "pattern": "bone",
        "dither": 0.068,
    },
    "painted_sign": {
        "base": (0.42, 0.13, 0.14),
        "dark": (0.13, 0.04, 0.05),
        "hi": (0.72, 0.30, 0.26),
        "accent": (0.86, 0.80, 0.64),
        "pattern": "guild_sign",
        "dither": 0.070,
    },
    "wax_candle": {
        "base": (0.88, 0.80, 0.58),
        "dark": (0.34, 0.24, 0.12),
        "hi": (1.00, 0.96, 0.78),
        "accent": (1.00, 0.72, 0.18),
        "pattern": "candle_flame",
        "emissive": 0.78,
        "dither": 0.058,
    },
    "awning_stripe": {
        "base": (0.46, 0.13, 0.14),
        "dark": (0.15, 0.04, 0.05),
        "hi": (0.74, 0.28, 0.26),
        "accent": (0.28, 0.32, 0.36),
        "pattern": "striped_cloth",
        "dither": 0.072,
    },
}


def _hex_to_rgb01(val: Any) -> tuple[float, float, float] | None:
    if val is None:
        return None
    if isinstance(val, str):
        s = val.strip().lstrip("#")
        if len(s) == 6:
            return (
                int(s[0:2], 16) / 255.0,
                int(s[2:4], 16) / 255.0,
                int(s[4:6], 16) / 255.0,
            )
    return None


def render_city_tile(
    finish_name: str,
    size: int = 128,
    seed: int = 0,
    color_override: tuple[float, float, float] | None = None,
    accent_override: tuple[float, float, float] | None = None,
) -> np.ndarray:
    """Render one crisp Saturn/PSX architectural tile (size x size x 3 float32)."""
    spec = dict(CITY_FINISHES[finish_name])
    base = np.array(color_override or spec["base"], dtype=np.float32)
    dark = np.array(spec["dark"], dtype=np.float32)
    hi = np.array(spec["hi"], dtype=np.float32)
    if color_override is not None:
        dark = np.clip(base * 0.30, 0.02, 1.0)
        hi = np.clip(base * 1.55 + 0.07, 0.0, 1.0)
    accent = np.array(accent_override or spec["accent"], dtype=np.float32)

    rng = np.random.default_rng((seed * 2654435761 + abs(hash(finish_name)) + 0xC17A) & 0xFFFFFFFF)
    h = w = size
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    u = xx / float(w)
    v = yy / float(h)

    n_coarse = _crisp_fbm(h, w, rng, ((4, 4, 0.55), (8, 8, 0.30), (16, 16, 0.15)))
    n_mid = _crisp_fbm(h, w, rng, ((16, 16, 0.55), (32, 32, 0.45)))
    n_grit = rng.random((h, w), dtype=np.float32)

    pat = spec["pattern"]
    shade = np.full((h, w), 0.50, dtype=np.float32)
    seam_mask = np.zeros((h, w), dtype=np.float32)
    hi_mask = np.zeros((h, w), dtype=np.float32)
    accent_mask = np.zeros((h, w), dtype=np.float32)

    if pat == "ashlar":
        row = np.floor(v * 5.0).astype(np.int32)
        stagger = (row % 2) * 0.5
        bu = (u * 3.0 + stagger) % 1.0
        bv = (v * 5.0) % 1.0
        mortar = ((bu < 0.06) | (bv < 0.09)).astype(np.float32)
        bevel = (((bu >= 0.06) & (bu < 0.12)) | ((bv >= 0.09) & (bv < 0.16))).astype(np.float32)
        block_id = (row * 7 + np.floor(u * 3.0 + stagger).astype(np.int32)) % 5
        block_var = (block_id.astype(np.float32) - 2.0) * 0.06
        shade = 0.50 + block_var + 0.18 * (n_coarse > 0.54).astype(np.float32) - 0.18 * (n_coarse < 0.36).astype(np.float32)
        seam_mask = mortar * 0.94
        hi_mask = bevel * 0.62
        accent_mask = ((v > 0.62) & (n_coarse > 0.50)).astype(np.float32) * 0.65

    elif pat == "slate":
        row = np.floor(v * 6.0).astype(np.int32)
        stagger = (row % 2) * 0.5
        bu = (u * 4.0 + stagger) % 1.0
        bv = (v * 6.0) % 1.0
        seam = ((bu < 0.05) | (bv < 0.10)).astype(np.float32)
        sheen = ((n_mid > 0.62) & (bv > 0.12) & (bv < 0.42)).astype(np.float32)
        shade = 0.46 + 0.24 * (1.0 - bv) - 0.18 * (n_coarse < 0.40).astype(np.float32)
        seam_mask = seam * 0.92
        hi_mask = sheen * 0.72
        accent_mask = (n_coarse > 0.62).astype(np.float32) * 0.50

    elif pat == "iron":
        pu = (u * 3.0) % 1.0
        pv = (v * 3.0) % 1.0
        seam = ((pu < 0.055) | (pv < 0.055)).astype(np.float32)
        bevel = (((pu >= 0.055) & (pu < 0.12)) | ((pv >= 0.055) & (pv < 0.12))).astype(np.float32)
        ru = np.abs(((u * 12.0 + 0.5) % 1.0) - 0.5)
        rv = np.abs(((v * 12.0 + 0.5) % 1.0) - 0.5)
        border = ((pu > 0.11) & (pu < 0.22)) | ((pv > 0.11) & (pv < 0.22))
        rivet = ((ru < 0.18) & (rv < 0.18) & border).astype(np.float32)
        patina = ((n_coarse * 0.65 + n_mid * 0.35) > 0.58).astype(np.float32)
        shade = 0.48 + 0.20 * (n_mid > 0.50).astype(np.float32) - 0.20 * (n_coarse < 0.35).astype(np.float32)
        seam_mask = seam * 0.94
        hi_mask = np.clip(bevel * 0.72 + rivet * 0.92, 0.0, 1.0)
        accent_mask = np.clip(patina * 0.78 + seam * 0.22, 0.0, 1.0)

    elif pat == "timber":
        plank_u = (u * 4.0) % 1.0
        grain = _crisp_fbm(h, w, rng, ((8, 32, 0.55), (16, 48, 0.45)))
        seam = (plank_u < 0.06).astype(np.float32)
        cross_seam = ((np.abs(v - 0.50) < 0.015) & ((np.floor(u * 4.0).astype(np.int32) % 2) == 0)).astype(np.float32)
        nail = ((np.abs(plank_u - 0.14) < 0.03) & (np.abs(((v * 4.0) % 1.0) - 0.14) < 0.04)).astype(np.float32)
        shade = 0.50 + 0.24 * (grain > 0.56).astype(np.float32) - 0.26 * (grain < 0.34).astype(np.float32)
        seam_mask = np.clip(seam * 0.95 + cross_seam * 0.85 + nail * 0.90, 0.0, 1.0)
        hi_mask = ((plank_u >= 0.06) & (plank_u < 0.12)).astype(np.float32) * 0.55
        accent_mask = ((v > 0.74) & (n_coarse > 0.42)).astype(np.float32) * 0.60

    elif pat == "cloth":
        weave = (((yy.astype(np.int32) // 2) + (xx.astype(np.int32) // 2)) % 2).astype(np.float32)
        fold = np.sin(u * 6.0 * np.pi) * 0.14
        border_hem = ((u < 0.08) | (u > 0.92) | (v > 0.86)).astype(np.float32)
        cross_v = (np.abs(u - 0.50) < 0.065) & (v > 0.18) & (v < 0.74)
        cross_h = (np.abs(v - 0.38) < 0.055) & (u > 0.24) & (u < 0.76)
        emblem = (cross_v | cross_h).astype(np.float32)
        shade = 0.50 + 0.09 * weave + fold - 0.18 * (v > 0.78).astype(np.float32)
        seam_mask = ((np.abs(u - 0.08) < 0.015) | (np.abs(u - 0.92) < 0.015)).astype(np.float32) * 0.85
        accent_mask = np.clip(emblem * 0.92 + border_hem * 0.42, 0.0, 1.0)
        hi_mask = (emblem * (n_mid > 0.52).astype(np.float32)) * 0.35

    elif pat == "striped_cloth":
        weave = (((yy.astype(np.int32) // 2) + (xx.astype(np.int32) // 2)) % 2).astype(np.float32)
        stripe = ((np.floor(u * 6.0).astype(np.int32) % 2) == 1).astype(np.float32)
        seam = (np.abs((u * 6.0) % 1.0 - 0.02) < 0.03).astype(np.float32)
        shade = 0.52 + 0.08 * weave - 0.16 * (n_coarse < 0.38).astype(np.float32) - 0.14 * (v > 0.78).astype(np.float32)
        seam_mask = seam * 0.72
        accent_mask = stripe * 0.92
        hi_mask = ((v < 0.14) & (weave > 0.5)).astype(np.float32) * 0.25

    elif pat == "leaded_glass":
        du = np.abs(u - 0.5)
        dv = np.abs(v - 0.5)
        lead_frame = ((u < 0.09) | (u > 0.91) | (v < 0.09) | (v > 0.91)).astype(np.float32)
        lead_cross = ((np.abs(du - dv) < 0.045) | (np.abs(u - 0.5) < 0.035) | (np.abs(v - 0.5) < 0.035)).astype(np.float32)
        dist_c = np.sqrt(du * du + dv * dv)
        core = np.clip(1.0 - dist_c * 1.9, 0.0, 1.0)
        shade = 0.55 + 0.40 * core
        seam_mask = np.clip(lead_frame * 0.98 + lead_cross * 0.90, 0.0, 1.0)
        accent_mask = np.clip((1.0 - seam_mask) * (0.65 + 0.35 * core), 0.0, 1.0)
        hi_mask = ((1.0 - seam_mask) * (dist_c < 0.22).astype(np.float32)) * 0.95

    elif pat == "water":
        ripple = np.sin((u * 5.0 + n_coarse * 1.4) * np.pi) * np.cos((v * 5.0 - n_mid * 1.2) * np.pi)
        crest = (ripple > 0.42).astype(np.float32)
        trough = (ripple < -0.36).astype(np.float32)
        shade = 0.48 + 0.28 * crest - 0.26 * trough
        hi_mask = ((ripple > 0.66) | ((n_grit > 0.88) & (crest > 0.5))).astype(np.float32) * 0.90
        accent_mask = crest * 0.72

    elif pat == "bone":
        grain = _crisp_fbm(h, w, rng, ((16, 4, 0.55), (32, 8, 0.45)))
        grooves = (grain < 0.32).astype(np.float32)
        ridges = (grain > 0.68).astype(np.float32)
        shade = 0.58 + 0.22 * ridges - 0.28 * grooves
        seam_mask = grooves * 0.45
        hi_mask = ridges * 0.55
        accent_mask = ((v > 0.72) & (n_mid > 0.48)).astype(np.float32) * 0.55

    elif pat == "guild_sign":
        border = ((u < 0.11) | (u > 0.89) | (v < 0.11) | (v > 0.89)).astype(np.float32)
        inner_line = (
            ((u >= 0.11) & (u < 0.15)) | ((u > 0.85) & (u <= 0.89))
            | ((v >= 0.11) & (v < 0.15)) | ((v > 0.85) & (v <= 0.89))
        ).astype(np.float32)
        # Apothecary mortar + pestle / gothic plague-cross glyph in center
        bowl = ((np.abs(u - 0.50) < 0.22) & (v > 0.52) & (v < 0.72) & (np.abs(u - 0.50) < 0.24 - (v - 0.52) * 0.45))
        pestle = ((np.abs((u - 0.50) - (0.52 - v) * 0.55) < 0.055) & (v > 0.26) & (v < 0.56))
        cross_t = ((np.abs(u - 0.50) < 0.045) & (v > 0.22) & (v < 0.46)) | ((np.abs(v - 0.32) < 0.045) & (np.abs(u - 0.50) < 0.14))
        emblem = (bowl | pestle | cross_t).astype(np.float32)
        shade = 0.48 + 0.16 * (n_mid > 0.54).astype(np.float32) - 0.18 * (n_coarse < 0.34).astype(np.float32)
        seam_mask = border * 0.85
        accent_mask = np.clip(emblem * 0.96 + inner_line * 0.90, 0.0, 1.0)
        hi_mask = emblem * 0.40

    elif pat == "candle_flame":
        flame_band = (v < 0.45).astype(np.float32)
        drip = (np.sin(u * 10.0 * np.pi) * 0.08 + 0.52 > v).astype(np.float32) * (1.0 - flame_band)
        shade = 0.54 + 0.30 * flame_band + 0.12 * drip - 0.18 * (v > 0.76).astype(np.float32)
        accent_mask = flame_band * 0.95
        hi_mask = (v < 0.26).astype(np.float32) * 0.95

    shade = np.clip(shade + (n_grit - 0.5) * 0.14 - 0.12 * v, 0.0, 1.0)
    band = np.floor(shade * 4.0) / 3.0
    t_col = band[..., None]
    col = np.where(
        t_col < 0.5,
        dark * (1.0 - 2.0 * t_col) + base * (2.0 * t_col),
        base * (2.0 - 2.0 * t_col) + hi * (2.0 * t_col - 1.0),
    )

    am = np.clip(accent_mask, 0.0, 1.0)[..., None]
    emissive = float(spec.get("emissive", 0.0))
    if emissive > 0.0:
        col = col * (1.0 - am * 0.85) + accent * (am * (0.78 + emissive * 0.42))
    else:
        col = col * (1.0 - am * 0.84) + accent * (am * 0.84)

    col = col * (1.0 - 0.78 * seam_mask[..., None]) + dark * (0.20 * seam_mask[..., None])
    col = np.clip(col + hi * (0.45 * hi_mask[..., None]), 0.0, 1.0)
    return quantize_rgb555_bayer(col, dither_amt=float(spec.get("dither", 0.072)))


def author_city_atlas(
    finishes: tuple[str, str, str, str],
    palette_override: dict[str, Any] | None = None,
    seed: int = 0,
    size: int = 256,
) -> np.ndarray:
    """Build a 256x256 4-quadrant RGBA uint8 Saturn/PSX city prop texture atlas."""
    pal = palette_override or {}
    half = size // 2
    atlas = np.zeros((size, size, 4), dtype=np.uint8)
    atlas[..., 3] = 255
    f_p, f_s, f_b, f_a = finishes
    tiles = [
        (0, 0, f_p, _hex_to_rgb01(pal.get("primary")), _hex_to_rgb01(pal.get("primary_accent")), seed + 1),
        (0, half, f_s, _hex_to_rgb01(pal.get("secondary")), _hex_to_rgb01(pal.get("secondary_accent")), seed + 2),
        (half, 0, f_b, _hex_to_rgb01(pal.get("bone")), _hex_to_rgb01(pal.get("bone_accent")), seed + 3),
        (half, half, f_a, _hex_to_rgb01(pal.get("accent")), _hex_to_rgb01(pal.get("accent_accent")), seed + 4),
    ]
    for y0, x0, fin, c_ov, a_ov, s in tiles:
        rgb = render_city_tile(fin, size=half, seed=s, color_override=c_ov, accent_override=a_ov)
        atlas[y0 : y0 + half, x0 : x0 + half, :3] = np.rint(rgb * 255.0).astype(np.uint8)
    return atlas


def save_exact_tga(skins_dir: Path, prop_id: str, rgba_u8: np.ndarray) -> tuple[Path, str]:
    """Write uncompressed 32-bit top-left TGA strictly to skins/<id>.tga."""
    arr = np.asarray(rgba_u8, dtype=np.uint8)
    h, w, c = arr.shape
    rgba = arr if c == 4 else np.concatenate([arr, np.full((h, w, 1), 255, dtype=np.uint8)], axis=-1)
    bgra = rgba[..., [2, 1, 0, 3]]
    header = struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, w, h, 32, 0x28)
    payload = header + bgra.tobytes()
    skins_dir.mkdir(parents=True, exist_ok=True)
    out_path = skins_dir / f"{prop_id}.tga"
    out_path.write_bytes(payload)
    return out_path, f"skins/{prop_id}.tga"


# ---------------------------------------------------------------------------
# Pure Angular Polyhedra Collector (ZERO spheres, ZERO smooth cylinders)
# ---------------------------------------------------------------------------
class AngularCollector:
    """Flat-faceted 3-/4-/6-/8-sided angular polyhedra builder via Blender bmesh."""

    def __init__(self) -> None:
        self.chunks: list[dict[str, Any]] = []

    def _commit_bmesh(
        self,
        bm: bmesh.types.BMesh,
        group: str,
        zone: str,
        uv_scale: float = 1.6,
        uv_mode: str = "triplanar",
        uv_bounds: tuple[float, float, float, float] | None = None,
    ) -> None:
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bmesh.ops.triangulate(bm, faces=bm.faces)
        bm.faces.ensure_lookup_table()

        u0, u1, v0, v1 = ATLAS_ZONES[zone]
        du = u1 - u0
        dv = v1 - v0

        tris_v = []
        tris_uv = []
        for f in bm.faces:
            if len(f.verts) != 3:
                continue
            pts = [np.array([v.co.x, v.co.y, v.co.z], dtype=np.float64) for v in f.verts]
            fn = np.cross(pts[1] - pts[0], pts[2] - pts[0])
            if np.linalg.norm(fn) < 1e-10:
                continue
            ax = int(np.argmax(np.abs(fn)))
            uvs = []
            for p in pts:
                if uv_mode == "panel_yz" and uv_bounds is not None:
                    ylo, yhi, zlo, zhi = uv_bounds
                    su = np.clip((p[1] - ylo) / max(yhi - ylo, 1e-6), 0.02, 0.98)
                    sv = np.clip((p[2] - zlo) / max(zhi - zlo, 1e-6), 0.02, 0.98)
                    fu = u0 + su * du
                    fv = v0 + (1.0 - sv) * dv
                elif uv_mode == "panel_xz" and uv_bounds is not None:
                    xlo, xhi, zlo, zhi = uv_bounds
                    su = np.clip((p[0] - xlo) / max(xhi - xlo, 1e-6), 0.02, 0.98)
                    sv = np.clip((p[2] - zlo) / max(zhi - zlo, 1e-6), 0.02, 0.98)
                    fu = u0 + su * du
                    fv = v0 + (1.0 - sv) * dv
                else:
                    if ax == 0:
                        su, sv = p[1] * uv_scale + 0.5, p[2] * uv_scale + 0.5
                    elif ax == 1:
                        su, sv = p[0] * uv_scale + 0.5, p[2] * uv_scale + 0.5
                    else:
                        su, sv = p[0] * uv_scale + 0.5, p[1] * uv_scale + 0.5
                    fu = u0 + (su % 1.0) * du
                    fv = v0 + (1.0 - (sv % 1.0)) * dv
                uvs.append([float(fu), float(fv)])
            tris_v.append(pts)
            tris_uv.append(uvs)

        bm.free()
        if tris_v:
            self.chunks.append(
                {
                    "group": group,
                    "zone": zone,
                    "tris_v": np.asarray(tris_v, dtype=np.float64),
                    "tris_uv": np.asarray(tris_uv, dtype=np.float32),
                }
            )

    def add_box(
        self,
        group: str,
        zone: str,
        center: tuple[float, float, float],
        size: tuple[float, float, float],
        rot_euler: tuple[float, float, float] = (0.0, 0.0, 0.0),
        uv_scale: float = 1.6,
        uv_mode: str = "triplanar",
        uv_bounds: tuple[float, float, float, float] | None = None,
    ) -> None:
        cx, cy, cz = center
        sx, sy, sz = size[0] * 0.5, size[1] * 0.5, size[2] * 0.5
        bm = bmesh.new()
        coords = [
            (-sx, -sy, -sz), (sx, -sy, -sz), (sx, sy, -sz), (-sx, sy, -sz),
            (-sx, -sy, sz), (sx, -sy, sz), (sx, sy, sz), (-sx, sy, sz),
        ]
        rot = Euler(rot_euler, "XYZ").to_matrix()
        cvec = Vector((cx, cy, cz))
        vs = [bm.verts.new(cvec + (rot @ Vector(c))) for c in coords]
        for fi in (
            (0, 3, 2, 1), (4, 5, 6, 7),
            (0, 1, 5, 4), (2, 3, 7, 6),
            (1, 2, 6, 5), (3, 0, 4, 7),
        ):
            bm.faces.new([vs[i] for i in fi])
        self._commit_bmesh(bm, group, zone, uv_scale=uv_scale, uv_mode=uv_mode, uv_bounds=uv_bounds)

    def add_frustum(
        self,
        group: str,
        zone: str,
        center_xy: tuple[float, float],
        z_bot: float,
        z_top: float,
        size_bot: tuple[float, float],
        size_top: tuple[float, float],
        top_offset_xy: tuple[float, float] = (0.0, 0.0),
        rot_z: float = 0.0,
        uv_scale: float = 1.6,
    ) -> None:
        cx, cy = center_xy
        bx, by = size_bot[0] * 0.5, size_bot[1] * 0.5
        tx, ty = size_top[0] * 0.5, size_top[1] * 0.5
        ox, oy = top_offset_xy
        cz = math.cos(rot_z)
        sz = math.sin(rot_z)

        def _r(x: float, y: float, z: float) -> tuple[float, float, float]:
            return (cx + x * cz - y * sz, cy + x * sz + y * cz, z)

        bm = bmesh.new()
        coords = [
            _r(-bx, -by, z_bot), _r(bx, -by, z_bot),
            _r(bx, by, z_bot), _r(-bx, by, z_bot),
            _r(ox - tx, oy - ty, z_top), _r(ox + tx, oy - ty, z_top),
            _r(ox + tx, oy + ty, z_top), _r(ox - tx, oy + ty, z_top),
        ]
        vs = [bm.verts.new(c) for c in coords]
        for fi in (
            (0, 3, 2, 1), (4, 5, 6, 7),
            (0, 1, 5, 4), (2, 3, 7, 6),
            (1, 2, 6, 5), (3, 0, 4, 7),
        ):
            bm.faces.new([vs[i] for i in fi])
        self._commit_bmesh(bm, group, zone, uv_scale=uv_scale)

    def add_ngon_frustum(
        self,
        group: str,
        zone: str,
        sides: int,
        center_xy: tuple[float, float],
        z_bot: float,
        z_top: float,
        rad_bot: float | tuple[float, float],
        rad_top: float | tuple[float, float],
        rot_z: float = 0.0,
        top_offset_xy: tuple[float, float] = (0.0, 0.0),
        uv_scale: float = 1.6,
    ) -> None:
        """Flat-faceted N-sided (3/4/6/8) angular frustum."""
        assert sides in (3, 4, 6, 8)
        cx, cy = center_xy
        rbx, rby = rad_bot if isinstance(rad_bot, tuple) else (rad_bot, rad_bot)
        rtx, rty = rad_top if isinstance(rad_top, tuple) else (rad_top, rad_top)
        ox, oy = top_offset_xy
        bm = bmesh.new()
        vb, vt = [], []
        for i in range(sides):
            a = rot_z + i * (2.0 * math.pi / sides)
            ca, sa = math.cos(a), math.sin(a)
            vb.append(bm.verts.new((cx + rbx * ca, cy + rby * sa, z_bot)))
            vt.append(bm.verts.new((cx + ox + rtx * ca, cy + oy + rty * sa, z_top)))
        bm.faces.new(vb[::-1])
        bm.faces.new(vt)
        for i in range(sides):
            j = (i + 1) % sides
            bm.faces.new([vb[i], vb[j], vt[j], vt[i]])
        self._commit_bmesh(bm, group, zone, uv_scale=uv_scale)

    def add_ngon_ring(
        self,
        group: str,
        zone: str,
        sides: int,
        center_xy: tuple[float, float],
        z_bot: float,
        z_top: float,
        r_outer: float,
        r_inner: float,
        rot_z: float = 0.0,
        uv_scale: float = 1.6,
    ) -> None:
        """Hollow flat-faceted angular wall ring (e.g. octagonal stone basin or drain rim)."""
        assert sides in (4, 6, 8)
        cx, cy = center_xy
        bm = bmesh.new()
        ob, ot, ib, it = [], [], [], []
        for i in range(sides):
            a = rot_z + i * (2.0 * math.pi / sides)
            ca, sa = math.cos(a), math.sin(a)
            ob.append(bm.verts.new((cx + r_outer * ca, cy + r_outer * sa, z_bot)))
            ot.append(bm.verts.new((cx + r_outer * ca, cy + r_outer * sa, z_top)))
            ib.append(bm.verts.new((cx + r_inner * ca, cy + r_inner * sa, z_bot)))
            it.append(bm.verts.new((cx + r_inner * ca, cy + r_inner * sa, z_top)))
        for i in range(sides):
            j = (i + 1) % sides
            bm.faces.new([ob[i], ob[j], ot[j], ot[i]])  # outer wall
            bm.faces.new([ib[j], ib[i], it[i], it[j]])  # inner wall
            bm.faces.new([ot[i], ot[j], it[j], it[i]])  # top cap
            bm.faces.new([ib[i], ib[j], ob[j], ob[i]])  # bottom cap
        self._commit_bmesh(bm, group, zone, uv_scale=uv_scale)

    def add_pyramid(
        self,
        group: str,
        zone: str,
        base_center: tuple[float, float, float],
        base_size: tuple[float, float],
        apex: tuple[float, float, float],
        rot_z: float = 0.0,
        uv_scale: float = 2.0,
    ) -> None:
        bx, by, bz = base_center
        hx, hy = base_size[0] * 0.5, base_size[1] * 0.5
        cz, sz = math.cos(rot_z), math.sin(rot_z)

        def _r(x: float, y: float) -> tuple[float, float, float]:
            return (bx + x * cz - y * sz, by + x * sz + y * cz, bz)

        bm = bmesh.new()
        b0 = bm.verts.new(_r(-hx, -hy))
        b1 = bm.verts.new(_r(hx, -hy))
        b2 = bm.verts.new(_r(hx, hy))
        b3 = bm.verts.new(_r(-hx, hy))
        ap = bm.verts.new(apex)
        bm.faces.new([b0, b3, b2, b1])
        bm.faces.new([b0, b1, ap])
        bm.faces.new([b1, b2, ap])
        bm.faces.new([b2, b3, ap])
        bm.faces.new([b3, b0, ap])
        self._commit_bmesh(bm, group, zone, uv_scale=uv_scale)

    def add_ngon_cone(
        self,
        group: str,
        zone: str,
        sides: int,
        base_center: tuple[float, float, float],
        radius: float,
        apex: tuple[float, float, float],
        rot_z: float = 0.0,
        uv_scale: float = 2.0,
    ) -> None:
        assert sides in (3, 4, 6, 8)
        bx, by, bz = base_center
        bm = bmesh.new()
        ring = []
        for i in range(sides):
            a = rot_z + i * (2.0 * math.pi / sides)
            ring.append(bm.verts.new((bx + radius * math.cos(a), by + radius * math.sin(a), bz)))
        ap = bm.verts.new(apex)
        bm.faces.new(ring[::-1])
        for i in range(sides):
            j = (i + 1) % sides
            bm.faces.new([ring[i], ring[j], ap])
        self._commit_bmesh(bm, group, zone, uv_scale=uv_scale)

    def add_octahedron(
        self,
        group: str,
        zone: str,
        center: tuple[float, float, float],
        radii: tuple[float, float, float],
        rot_euler: tuple[float, float, float] = (0.0, 0.0, 0.0),
        uv_scale: float = 2.2,
    ) -> None:
        cx, cy, cz = center
        rx, ry, rz = radii
        rot = Euler(rot_euler, "XYZ").to_matrix()
        cvec = Vector((cx, cy, cz))

        def _v(x: float, y: float, z: float) -> Vector:
            return cvec + (rot @ Vector((x, y, z)))

        bm = bmesh.new()
        px, nx = bm.verts.new(_v(rx, 0, 0)), bm.verts.new(_v(-rx, 0, 0))
        py, ny = bm.verts.new(_v(0, ry, 0)), bm.verts.new(_v(0, -ry, 0))
        pz, nz = bm.verts.new(_v(0, 0, rz)), bm.verts.new(_v(0, 0, -rz))
        for tri in (
            (px, py, pz), (py, nx, pz), (nx, ny, pz), (ny, px, pz),
            (py, px, nz), (nx, py, nz), (ny, nx, nz), (px, ny, nz),
        ):
            bm.faces.new(tri)
        self._commit_bmesh(bm, group, zone, uv_scale=uv_scale)

    def add_strut(
        self,
        group: str,
        zone: str,
        p0: tuple[float, float, float],
        p1: tuple[float, float, float],
        thickness: float = 0.035,
        uv_scale: float = 2.0,
    ) -> None:
        v0 = Vector(p0)
        v1 = Vector(p1)
        d = v1 - v0
        length = d.length
        if length < 1e-5:
            return
        z_ax = d.normalized()
        up = Vector((0.0, 0.0, 1.0)) if abs(z_ax.z) < 0.92 else Vector((1.0, 0.0, 0.0))
        x_ax = up.cross(z_ax).normalized()
        y_ax = z_ax.cross(x_ax).normalized()
        h = thickness * 0.5
        bm = bmesh.new()
        offs = ((-h, -h), (h, -h), (h, h), (-h, h))
        vb = [bm.verts.new(v0 + x_ax * ox + y_ax * oy) for ox, oy in offs]
        vt = [bm.verts.new(v1 + x_ax * ox + y_ax * oy) for ox, oy in offs]
        bm.faces.new(vb[::-1])
        bm.faces.new(vt)
        for i in range(4):
            j = (i + 1) % 4
            bm.faces.new([vb[i], vb[j], vt[j], vt[i]])
        self._commit_bmesh(bm, group, zone, uv_scale=uv_scale)

    def add_profile_extrude_y(
        self,
        group: str,
        zone: str,
        xz_profile: list[tuple[float, float]],
        y_min: float,
        y_max: float,
        end_taper: float = 1.0,
        uv_scale: float = 1.6,
        uv_mode: str = "triplanar",
        uv_bounds: tuple[float, float, float, float] | None = None,
    ) -> None:
        n = len(xz_profile)
        assert 3 <= n <= 8
        cx = sum(p[0] for p in xz_profile) / n
        cz = sum(p[1] for p in xz_profile) / n
        bm = bmesh.new()
        v_lo, v_hi = [], []
        for x, z in xz_profile:
            ex = cx + (x - cx) * end_taper
            ez = cz + (z - cz) * end_taper
            v_lo.append(bm.verts.new((ex, y_min, ez)))
            v_hi.append(bm.verts.new((ex, y_max, ez)))
        bm.faces.new(v_lo[::-1])
        bm.faces.new(v_hi)
        for i in range(n):
            j = (i + 1) % n
            bm.faces.new([v_lo[i], v_lo[j], v_hi[j], v_hi[i]])
        self._commit_bmesh(bm, group, zone, uv_scale=uv_scale, uv_mode=uv_mode, uv_bounds=uv_bounds)

    def add_profile_extrude_x(
        self,
        group: str,
        zone: str,
        yz_profile: list[tuple[float, float]],
        x_min: float,
        x_max: float,
        end_taper: float = 1.0,
        uv_scale: float = 1.6,
        uv_mode: str = "triplanar",
        uv_bounds: tuple[float, float, float, float] | None = None,
    ) -> None:
        n = len(yz_profile)
        assert 3 <= n <= 8
        cy = sum(p[0] for p in yz_profile) / n
        cz = sum(p[1] for p in yz_profile) / n
        bm = bmesh.new()
        v_lo, v_hi = [], []
        for y, z in yz_profile:
            ey = cy + (y - cy) * end_taper
            ez = cz + (z - cz) * end_taper
            v_lo.append(bm.verts.new((x_min, ey, ez)))
            v_hi.append(bm.verts.new((x_max, ey, ez)))
        bm.faces.new(v_lo[::-1])
        bm.faces.new(v_hi)
        for i in range(n):
            j = (i + 1) % n
            bm.faces.new([v_lo[i], v_lo[j], v_hi[j], v_hi[i]])
        self._commit_bmesh(bm, group, zone, uv_scale=uv_scale, uv_mode=uv_mode, uv_bounds=uv_bounds)

    def add_angled_prism_wheel(
        self,
        group: str,
        zone: str,
        center: tuple[float, float, float],
        radius: float,
        width_y: float,
        sides: int = 6,
        rot_angle: float = 0.0,
        uv_scale: float = 2.0,
    ) -> None:
        """6- or 8-sided faceted wagon wheel aligned in XZ plane, extruded along Y."""
        assert sides in (6, 8)
        cx, cy, cz = center
        y0, y1 = cy - width_y * 0.5, cy + width_y * 0.5
        r_in = radius * 0.72
        # Build flat-faceted hollow rim segments + central hub + 3 diametral spokes
        for i in range(sides):
            a0 = rot_angle + i * (2.0 * math.pi / sides)
            a1 = rot_angle + (i + 1) * (2.0 * math.pi / sides)
            p_out0 = (cx + radius * math.cos(a0), cz + radius * math.sin(a0))
            p_out1 = (cx + radius * math.cos(a1), cz + radius * math.sin(a1))
            p_in1 = (cx + r_in * math.cos(a1), cz + r_in * math.sin(a1))
            p_in0 = (cx + r_in * math.cos(a0), cz + r_in * math.sin(a0))
            self.add_profile_extrude_y(group, zone, [p_out0, p_out1, p_in1, p_in0], y0, y1, uv_scale=uv_scale)


# ---------------------------------------------------------------------------
# Animation Helpers (Seamless 16-frame periodic transforms)
# ---------------------------------------------------------------------------
def _rot_matrix_x(a: float) -> np.ndarray:
    c, s = math.cos(a), math.sin(a)
    return np.array([[1.0, 0.0, 0.0], [0.0, c, -s], [0.0, s, c]], dtype=np.float64)


def _rot_matrix_y(a: float) -> np.ndarray:
    c, s = math.cos(a), math.sin(a)
    return np.array([[c, 0.0, s], [0.0, 1.0, 0.0], [-s, 0.0, c]], dtype=np.float64)


def _rot_matrix_z(a: float) -> np.ndarray:
    c, s = math.cos(a), math.sin(a)
    return np.array([[c, -s, 0.0], [s, c, 0.0], [0.0, 0.0, 1.0]], dtype=np.float64)


def _rotate_around(pts: np.ndarray, pivot: np.ndarray, rot: np.ndarray) -> np.ndarray:
    return (pts - pivot) @ rot.T + pivot


# ---------------------------------------------------------------------------
# 12 Gothic City-Street Prop Builders
# ---------------------------------------------------------------------------
def build_iron_streetlamp() -> AngularCollector:
    """1. Tall gothic wrought-iron gas lamp post with swaying brass lantern (~2.60 m)."""
    c = AngularCollector()
    # Stepped hexagonal ashlar plinth & cast-iron base collar
    c.add_ngon_frustum("post", "bone_horn", 6, (0.0, 0.0), 0.0, 0.16, 0.21, 0.18, rot_z=math.pi / 6)
    c.add_ngon_frustum("post", "primary", 6, (0.0, 0.0), 0.16, 0.42, 0.15, 0.10, rot_z=math.pi / 6)
    c.add_ngon_frustum("post", "secondary", 6, (0.0, 0.0), 0.40, 0.47, 0.12, 0.11, rot_z=math.pi / 6)
    # Tapered 6-sided iron shaft up to 2.38 m
    c.add_ngon_frustum("post", "primary", 6, (0.0, 0.0), 0.47, 1.48, 0.072, 0.056, rot_z=math.pi / 6)
    c.add_ngon_frustum("post", "secondary", 6, (0.0, 0.0), 1.44, 1.52, 0.082, 0.078, rot_z=math.pi / 6)
    c.add_ngon_frustum("post", "primary", 6, (0.0, 0.0), 1.52, 2.36, 0.054, 0.044, rot_z=math.pi / 6)
    # Top gothic spear finial at z=2.60 m
    c.add_ngon_frustum("post", "secondary", 6, (0.0, 0.0), 2.34, 2.40, 0.078, 0.062, rot_z=math.pi / 6)
    c.add_pyramid("post", "primary", (0.0, 0.0, 2.40), (0.08, 0.08), (0.0, 0.0, 2.60))
    # Cantilevered gothic bracket arm extending along +X to hook at (0.31, 0.0, 2.28)
    c.add_strut("post", "primary", (0.0, 0.0, 2.28), (0.33, 0.0, 2.31), thickness=0.036)
    c.add_strut("post", "primary", (0.02, 0.0, 1.94), (0.24, 0.0, 2.29), thickness=0.028)
    c.add_strut("post", "secondary", (0.04, 0.0, 2.12), (0.14, 0.0, 2.20), thickness=0.022)
    c.add_pyramid("post", "secondary", (0.33, 0.0, 2.31), (0.045, 0.045), (0.39, 0.0, 2.32))
    # Counter-scroll spur on rear (-X) for gothic silhouette balance
    c.add_strut("post", "primary", (-0.02, 0.0, 2.24), (-0.15, 0.0, 2.14), thickness=0.024)
    c.add_strut("post", "secondary", (-0.15, 0.0, 2.14), (-0.11, 0.0, 2.04), thickness=0.020)

    # Hanging brass lantern cage (pivot at (0.31, 0.0, 2.28))
    lx = 0.31
    c.add_strut("lantern", "secondary", (lx, 0.0, 2.28), (lx, 0.0, 2.16), thickness=0.022)
    c.add_ngon_cone("lantern", "secondary", 6, (lx, 0.0, 2.02), 0.145, (lx, 0.0, 2.16), rot_z=math.pi / 6)
    # Glowing hexagonal amber glass core
    c.add_ngon_frustum("lantern", "weak_accent", 6, (lx, 0.0, 1.72)[0:2], 1.72, 2.02, 0.095, 0.125, rot_z=math.pi / 6)
    # 4 crisp wrought-iron corner cage ribs around glass
    for a_deg in (30, 150, 210, 330):
        a = math.radians(a_deg)
        c.add_strut(
            "lantern", "primary",
            (lx + 0.105 * math.cos(a), 0.105 * math.sin(a), 1.71),
            (lx + 0.135 * math.cos(a), 0.135 * math.sin(a), 2.02),
            thickness=0.018,
        )
    # Bottom brass bowl & finial drop
    c.add_ngon_frustum("lantern", "secondary", 6, (lx, 0.0), 1.65, 1.72, 0.055, 0.105, rot_z=math.pi / 6)
    c.add_pyramid("lantern", "secondary", (lx, 0.0, 1.65), (0.05, 0.05), (lx, 0.0, 1.56))
    # Subtle flickering inner flame diamond
    c.add_octahedron("flame", "weak_accent", (lx, 0.0, 1.86), (0.042, 0.042, 0.075))
    return c


def anim_iron_streetlamp(group: str, pts: np.ndarray, t: float) -> np.ndarray:
    pivot = np.array([0.31, 0.0, 2.28], dtype=np.float64)
    if group in ("lantern", "flame"):
        ang_x = math.radians(7.2) * math.sin(2.0 * math.pi * t)
        ang_y = math.radians(2.4) * math.cos(2.0 * math.pi * t)
        out = pts.copy()
        if group == "flame":
            pulse = 1.0 + 0.18 * math.sin(4.0 * math.pi * t + 0.5)
            fc = np.array([0.31, 0.0, 1.86], dtype=np.float64)
            out = (out - fc) * np.array([1.0, 1.0, pulse]) + fc
        rot = _rot_matrix_x(ang_x) @ _rot_matrix_y(ang_y)
        return _rotate_around(out, pivot, rot)
    return pts


def build_hanging_apothecary_sign() -> AngularCollector:
    """2. Facade stanchion & wrought-iron scroll bracket with swaying plague-ward sign (~1.12 m)."""
    c = AngularCollector()
    # Grounded wall-cheek stone/iron pilaster stanchion at x=-0.18 so sign hangs cleanly near x=+0.08
    px = -0.18
    c.add_frustum("frame", "bone_horn", (px, 0.0), 0.0, 0.14, (0.18, 0.20), (0.14, 0.16))
    c.add_box("frame", "primary", (px, 0.0, 0.62), (0.085, 0.095, 0.96))
    c.add_pyramid("frame", "secondary", (px, 0.0, 1.10), (0.09, 0.09), (px, 0.0, 1.22))
    # Forged iron horizontal bracket bar + diagonal scroll strut
    c.add_strut("frame", "primary", (px, 0.0, 1.02), (0.34, 0.0, 1.02), thickness=0.032)
    c.add_strut("frame", "primary", (px + 0.02, 0.0, 0.68), (0.24, 0.0, 1.02), thickness=0.024)
    c.add_strut("frame", "secondary", (px + 0.03, 0.0, 0.88), (0.06, 0.0, 0.96), thickness=0.018)
    c.add_pyramid("frame", "secondary", (0.34, 0.0, 1.02), (0.04, 0.04), (0.41, 0.0, 1.02))
    # Hanging chain rings (swaying sign pivot z = 1.00)
    for sx in (-0.02, 0.22):
        c.add_strut("sign", "secondary", (sx, 0.0, 1.00), (sx, 0.0, 0.88), thickness=0.018)
    # Notched hexagonal/shield-shaped painted timber apothecary guild signboard
    # Faces along +-Y so passers-by down the street read both painted sides clearly!
    sign_xz = [
        (-0.08, 0.88), (0.28, 0.88), (0.31, 0.78), (0.31, 0.52),
        (0.24, 0.42), (-0.04, 0.42), (-0.11, 0.52), (-0.11, 0.78),
    ]
    c.add_profile_extrude_y(
        "sign", "weak_accent", sign_xz, -0.024, 0.024,
        uv_mode="panel_xz", uv_bounds=(-0.11, 0.31, 0.42, 0.88),
    )
    # Heavy aged-timber frame molding bars + brass corner clasps around signboard
    c.add_box("sign", "secondary", (0.10, 0.0, 0.88), (0.40, 0.064, 0.042))
    c.add_box("sign", "secondary", (0.10, 0.0, 0.42), (0.32, 0.064, 0.042))
    c.add_box("sign", "primary", (-0.10, 0.0, 0.65), (0.038, 0.062, 0.30))
    c.add_box("sign", "primary", (0.30, 0.0, 0.65), (0.038, 0.062, 0.30))
    # Lower hanging brass mortar charm
    c.add_octahedron("sign", "secondary", (0.10, 0.0, 0.34), (0.045, 0.032, 0.055))
    return c


def anim_hanging_apothecary_sign(group: str, pts: np.ndarray, t: float) -> np.ndarray:
    if group == "sign":
        pivot = np.array([0.10, 0.0, 1.00], dtype=np.float64)
        ang_x = math.radians(9.5) * math.sin(2.0 * math.pi * t)
        return _rotate_around(pts, pivot, _rot_matrix_x(ang_x))
    return pts


def build_oxblood_street_banner() -> AngularCollector:
    """3. Vertical wrought-iron pole with gently billowing notched oxblood banner (~2.40 m)."""
    c = AngularCollector()
    # Carved octagonal stone socket plinth
    c.add_ngon_frustum("pole", "bone_horn", 8, (0.0, 0.0), 0.0, 0.24, 0.21, 0.17, rot_z=math.pi / 8)
    c.add_ngon_frustum("pole", "primary", 6, (0.0, 0.0), 0.24, 0.36, 0.14, 0.08, rot_z=math.pi / 6)
    # Vertical iron pole up to 2.22 m + gothic spear finial to 2.40 m
    c.add_ngon_frustum("pole", "primary", 4, (0.0, 0.0), 0.36, 2.20, 0.052, 0.038, rot_z=math.pi / 4)
    c.add_ngon_frustum("pole", "secondary", 4, (0.0, 0.0), 2.16, 2.24, 0.068, 0.060, rot_z=math.pi / 4)
    c.add_pyramid("pole", "secondary", (0.0, 0.0, 2.24), (0.075, 0.075), (0.0, 0.0, 2.42))
    # Horizontal brass-tipped crossbar at z = 2.08 m (along Y)
    c.add_box("pole", "primary", (0.055, 0.0, 2.08), (0.034, 0.62, 0.034))
    c.add_strut("pole", "secondary", (0.0, 0.0, 2.08), (0.06, 0.0, 2.08), thickness=0.038)
    for sy in (-0.33, 0.33):
        c.add_octahedron("pole", "secondary", (0.055, sy, 2.08), (0.034, 0.045, 0.034))
    # Hanging oxblood cloth banner in 5 articulated horizontal strips + twin swallowtails
    # Faces +X / -X with crisp width 0.50 m (y in [-0.25, +0.25])
    z_levels = [2.06, 1.78, 1.50, 1.22, 0.94]
    for i in range(4):
        z_hi = z_levels[i]
        z_lo = z_levels[i + 1]
        c.add_box(
            "cloth", "weak_accent",
            (0.062, 0.0, 0.5 * (z_hi + z_lo)),
            (0.018, 0.50, (z_hi - z_lo) + 0.004),
            uv_mode="panel_yz", uv_bounds=(-0.25, 0.25, 0.64, 2.06),
        )
    # Notched swallowtail lower tips (left and right triangular banners with central V-notch)
    for side in (-1.0, 1.0):
        yz_tail = [
            (side * 0.25, 0.945),
            (side * 0.02, 0.945),
            (side * 0.14, 0.62),
        ]
        c.add_profile_extrude_x(
            "cloth", "weak_accent", yz_tail, 0.053, 0.071,
            uv_mode="panel_yz", uv_bounds=(-0.25, 0.25, 0.62, 2.06),
        )
        # Brass tassel drop at each swallowtail point
        c.add_octahedron("cloth", "secondary", (0.062, side * 0.14, 0.57), (0.022, 0.022, 0.048))
    return c


def anim_oxblood_street_banner(group: str, pts: np.ndarray, t: float) -> np.ndarray:
    if group != "cloth":
        return pts
    out = pts.copy()
    z_top = 2.06
    drop = np.clip((z_top - out[:, 2]) / 1.48, 0.0, 1.0)
    phase = 2.0 * math.pi * t - drop * 2.6
    # Travelling billow in X + subtle lateral sway in Y
    out[:, 0] += (drop ** 1.35) * (0.055 + 0.065 * np.sin(phase) + 0.022 * np.cos(phase * 2.0 + out[:, 1] * 4.0))
    out[:, 1] += (drop ** 1.4) * 0.024 * np.cos(phase + 0.6)
    return out


def build_plague_handcart() -> AngularCollector:
    """4. Faceted timber street handcart laden with waxed crates & hooped cask (~1.36 m long)."""
    c = AngularCollector()
    # Two 6-sided iron-rimmed wooden wheels at x = -0.14, y = +-0.36, radius = 0.29 m (bottom z = 0.0)
    w_rad = 0.29
    wx = -0.14
    for sy in (-0.36, 0.36):
        c.add_angled_prism_wheel("cart", "secondary", (wx, sy, w_rad), w_rad, 0.06, sides=6, rot_angle=math.pi / 6)
        c.add_box("cart", "primary", (wx, sy, w_rad), (0.10, 0.085, 0.10))
        for k in range(3):
            a = k * (math.pi / 3.0) + math.pi / 6.0
            dx, dz = (w_rad * 0.78) * math.cos(a), (w_rad * 0.78) * math.sin(a)
            c.add_strut("cart", "primary", (wx - dx, sy, w_rad - dz), (wx + dx, sy, w_rad + dz), thickness=0.028)
    # Axle bar
    c.add_box("cart", "secondary", (wx, 0.0, w_rad), (0.06, 0.78, 0.06))
    # Cart bed & timber slatted side rails (x in [-0.58, +0.26], z_floor = 0.34 m)
    c.add_box("cart", "primary", (-0.16, 0.0, 0.35), (0.86, 0.62, 0.06))
    for sy in (-0.29, 0.29):
        c.add_box("cart", "primary", (-0.16, sy, 0.50), (0.86, 0.045, 0.24))
        c.add_box("cart", "secondary", (-0.16, sy, 0.62), (0.88, 0.058, 0.036))
    # Rear headboard & front gate
    c.add_box("cart", "primary", (-0.57, 0.0, 0.52), (0.048, 0.62, 0.28))
    c.add_box("cart", "primary", (0.25, 0.0, 0.48), (0.045, 0.62, 0.20))
    # Two front timber rest legs reaching cleanly to z = 0.000 m + two pulling shafts to x = +0.78 m
    for sy in (-0.25, 0.25):
        c.add_strut("cart", "primary", (0.22, sy, 0.34), (0.26, sy, 0.0), thickness=0.052)
        c.add_strut("cart", "primary", (0.18, sy, 0.36), (0.76, sy * 0.92, 0.44), thickness=0.048)
    # Cargo: waxed wooden crate, hooped 6-sided oak cask, and folded oxblood quarantine cloth
    c.add_box("cargo", "bone_horn", (-0.34, -0.06, 0.58), (0.38, 0.42, 0.38), rot_euler=(0.0, 0.0, 0.08))
    c.add_box("cargo", "secondary", (-0.34, -0.06, 0.58), (0.40, 0.44, 0.05), rot_euler=(0.0, 0.0, 0.08))
    c.add_ngon_frustum("cargo", "primary", 6, (0.04, 0.05), 0.38, 0.86, 0.16, 0.15, rot_z=0.25)
    c.add_ngon_frustum("cargo", "secondary", 6, (0.04, 0.05), 0.48, 0.53, 0.168, 0.168, rot_z=0.25)
    c.add_ngon_frustum("cargo", "secondary", 6, (0.04, 0.05), 0.72, 0.77, 0.164, 0.164, rot_z=0.25)
    # Draped oxblood plague cloth folded over rear crate corner
    c.add_box("cargo", "weak_accent", (-0.42, 0.10, 0.80), (0.34, 0.32, 0.10), rot_euler=(0.14, -0.10, 0.18))
    c.add_box("cargo", "weak_accent", (-0.54, 0.16, 0.66), (0.10, 0.26, 0.26), rot_euler=(0.0, 0.18, 0.05))
    return c


def build_gothic_stone_fountain() -> AngularCollector:
    """5. Octagonal carved stone plaza cistern/fountain with spout & rippling water (~1.50 m)."""
    c = AngularCollector()
    rot8 = math.pi / 8.0
    # Stepped octagonal stone curb plinth
    c.add_ngon_frustum("stone", "primary", 8, (0.0, 0.0), 0.0, 0.14, 0.74, 0.70, rot_z=rot8)
    # Hollow octagonal cistern basin wall + beveled top rim
    c.add_ngon_ring("stone", "primary", 8, (0.0, 0.0), 0.14, 0.56, 0.65, 0.52, rot_z=rot8)
    c.add_ngon_ring("stone", "bone_horn", 8, (0.0, 0.0), 0.56, 0.64, 0.69, 0.50, rot_z=rot8)
    # Dark cistern floor beneath water
    c.add_ngon_frustum("stone", "secondary", 8, (0.0, 0.0), 0.14, 0.22, 0.54, 0.54, rot_z=rot8)
    # Central tiered gothic spire pedestal rising to 1.50 m
    c.add_ngon_frustum("stone", "primary", 8, (0.0, 0.0), 0.22, 0.68, 0.24, 0.18, rot_z=rot8)
    c.add_ngon_frustum("stone", "bone_horn", 8, (0.0, 0.0), 0.68, 0.78, 0.28, 0.24, rot_z=rot8)
    c.add_ngon_frustum("stone", "primary", 4, (0.0, 0.0), 0.78, 1.24, 0.16, 0.12, rot_z=math.pi / 4)
    c.add_ngon_frustum("stone", "bone_horn", 4, (0.0, 0.0), 1.22, 1.30, 0.19, 0.16, rot_z=math.pi / 4)
    c.add_pyramid("stone", "secondary", (0.0, 0.0, 1.30), (0.20, 0.20), (0.0, 0.0, 1.50))
    # 4 verdigris bronze lion/gargoyle water spouts + cascading water streams
    for k in range(4):
        a = k * (math.pi / 2.0)
        ca, sa = math.cos(a), math.sin(a)
        c.add_strut("stone", "secondary", (0.10 * ca, 0.10 * sa, 1.02), (0.24 * ca, 0.24 * sa, 0.98), thickness=0.055)
        c.add_strut(f"stream_{k}", "weak_accent", (0.23 * ca, 0.23 * sa, 0.96), (0.37 * ca, 0.37 * sa, 0.49), thickness=0.030)
    # Rippling faceted octagonal water surface made of 8 pie-wedges + inner octagon
    # so individual facets tilt and shimmer cleanly across the 16-frame loop
    for k in range(8):
        a0 = rot8 + k * (math.pi / 4.0)
        a1 = rot8 + (k + 1) * (math.pi / 4.0)
        am = 0.5 * (a0 + a1)
        wx = 0.36 * math.cos(am)
        wy = 0.36 * math.sin(am)
        c.add_box(f"water_{k}", "weak_accent", (wx, wy, 0.50), (0.25, 0.25, 0.026), rot_euler=(0.0, 0.0, am))
    return c


def anim_gothic_stone_fountain(group: str, pts: np.ndarray, t: float) -> np.ndarray:
    if group.startswith("water_"):
        idx = int(group.split("_")[1])
        out = pts.copy()
        dz = 0.016 * math.sin(2.0 * math.pi * t + idx * 0.85)
        out[:, 2] += dz
        return out
    if group.startswith("stream_"):
        idx = int(group.split("_")[1])
        out = pts.copy()
        pulse = 1.0 + 0.09 * math.sin(4.0 * math.pi * t + idx * 1.57)
        cx = out[:, 0].mean()
        cy = out[:, 1].mean()
        out[:, 0] = cx + (out[:, 0] - cx) * pulse
        out[:, 1] = cy + (out[:, 1] - cy) * pulse
        return out
    return pts


def build_street_reliquary_shrine() -> AngularCollector:
    """6. Wayside gothic stone-and-iron candle shrine with bone niche & tapers (~1.80 m)."""
    c = AngularCollector()
    # Stepped carved stone pedestal base (z = 0..0.72 m)
    c.add_frustum("shrine", "primary", (0.0, 0.0), 0.0, 0.14, (0.64, 0.56), (0.58, 0.50))
    c.add_frustum("shrine", "primary", (0.0, 0.0), 0.14, 0.64, (0.48, 0.42), (0.44, 0.38))
    c.add_frustum("shrine", "primary", (0.0, 0.0), 0.64, 0.74, (0.56, 0.48), (0.58, 0.50))
    # Rear stone niche wall + 4 slender gothic corner colonnettes
    c.add_box("shrine", "primary", (-0.17, 0.0, 1.06), (0.12, 0.44, 0.64))
    for sx in (-0.18, 0.18):
        for sy in (-0.19, 0.19):
            c.add_box("shrine", "primary", (sx, sy, 1.06), (0.068, 0.068, 0.64))
    # Wrought-iron side lattice bars
    for sy in (-0.19, 0.19):
        c.add_strut("shrine", "secondary", (-0.12, sy, 0.76), (0.14, sy, 1.34), thickness=0.018)
        c.add_strut("shrine", "secondary", (0.14, sy, 0.76), (-0.12, sy, 1.34), thickness=0.018)
    # Chalky bone reliquary casket + faceted skull relic inside niche
    c.add_box("shrine", "secondary", (-0.02, 0.0, 0.80), (0.24, 0.28, 0.10))
    c.add_ngon_frustum("shrine", "bone_horn", 6, (-0.02, 0.0), 0.85, 1.04, 0.095, 0.080)
    c.add_octahedron("shrine", "bone_horn", (0.01, 0.0, 1.12), (0.075, 0.072, 0.088))
    # Steep pitched gothic gabled stone roof (z = 1.36..1.66 m) + iron cross finial (1.80 m)
    roof_yz = [(-0.29, 1.36), (0.29, 1.36), (0.24, 1.44), (0.0, 1.66), (-0.24, 1.44)]
    c.add_profile_extrude_x("shrine", "primary", roof_yz, -0.28, 0.28)
    c.add_box("shrine", "secondary", (0.0, 0.0, 1.72), (0.032, 0.032, 0.18))
    c.add_box("shrine", "secondary", (0.0, 0.0, 1.74), (0.032, 0.15, 0.028))
    # Front offering ledge with 5 chunky wax tapers & flickering glowing flames
    candle_specs = [
        (0.24, -0.15, 0.12),
        (0.25, -0.07, 0.17),
        (0.25, 0.00, 0.14),
        (0.25, 0.08, 0.19),
        (0.24, 0.15, 0.11),
    ]
    for i, (cx, cy, ch) in enumerate(candle_specs):
        c.add_ngon_frustum("shrine", "bone_horn", 6, (cx, cy), 0.74, 0.74 + ch, 0.024, 0.020)
        c.add_octahedron(f"flame_{i}", "weak_accent", (cx, cy, 0.74 + ch + 0.042), (0.022, 0.022, 0.052))
    return c


def anim_street_reliquary_shrine(group: str, pts: np.ndarray, t: float) -> np.ndarray:
    if group.startswith("flame_"):
        idx = int(group.split("_")[1])
        out = pts.copy()
        base_z = float(out[:, 2].min())
        cx = float(out[:, 0].mean())
        cy = float(out[:, 1].mean())
        ph = 2.0 * math.pi * t + idx * 1.25
        scale_z = 1.0 + 0.24 * math.sin(ph * 2.0)
        lean_y = 0.012 * math.sin(ph)
        h_frac = np.clip((out[:, 2] - base_z) / 0.10, 0.0, 1.0)
        out[:, 2] = base_z + (out[:, 2] - base_z) * scale_z
        out[:, 1] += lean_y * h_frac
        out[:, 0] = cx + (out[:, 0] - cx) * (1.0 + 0.10 * math.cos(ph))
        return out
    return pts


def build_cobbled_stone_bollard() -> AngularCollector:
    """7. Paired carved granite curb bollards linked by a draped faceted iron chain (~0.85 m)."""
    c = AngularCollector()
    rot8 = math.pi / 8.0
    for sy in (-0.46, 0.46):
        c.add_ngon_frustum("bollard", "primary", 8, (0.0, sy), 0.0, 0.14, 0.16, 0.14, rot_z=rot8)
        c.add_ngon_frustum("bollard", "primary", 8, (0.0, sy), 0.14, 0.68, 0.125, 0.102, rot_z=rot8)
        c.add_ngon_frustum("bollard", "secondary", 8, (0.0, sy), 0.62, 0.69, 0.122, 0.122, rot_z=rot8)
        c.add_ngon_frustum("bollard", "bone_horn", 8, (0.0, sy), 0.69, 0.76, 0.115, 0.095, rot_z=rot8)
        c.add_ngon_cone("bollard", "bone_horn", 8, (0.0, sy, 0.76), 0.095, (0.0, sy, 0.85), rot_z=rot8)
        # Forged iron eye ring facing inward
        inner_y = sy - math.copysign(0.115, sy)
        c.add_box("bollard", "secondary", (0.0, inner_y, 0.65), (0.042, 0.045, 0.055))
    # 7-link draped faceted iron chain catenary between y = -0.345 and y = +0.345
    n_links = 7
    y_pts = np.linspace(-0.345, 0.345, n_links + 1)
    for i in range(n_links):
        y0, y1 = float(y_pts[i]), float(y_pts[i + 1])
        u0 = y0 / 0.345
        u1 = y1 / 0.345
        z0 = 0.65 - 0.19 * (1.0 - u0 * u0)
        z1 = 0.65 - 0.19 * (1.0 - u1 * u1)
        thick = 0.036 if (i % 2 == 0) else 0.028
        c.add_strut("chain", "secondary", (0.0, y0, z0), (0.0, y1, z1), thickness=thick)
    return c


def anim_cobbled_stone_bollard(group: str, pts: np.ndarray, t: float) -> np.ndarray:
    if group != "chain":
        return pts
    out = pts.copy()
    sag = np.clip(1.0 - (out[:, 1] / 0.345) ** 2, 0.0, 1.0)
    sway = 0.030 * math.sin(2.0 * math.pi * t)
    out[:, 0] += sway * sag
    out[:, 2] += 0.006 * (1.0 - math.cos(4.0 * math.pi * t)) * sag
    return out


def build_rain_barrel_cluster() -> AngularCollector:
    """8. Hooped oak rain barrels & stacked mortuary crates tucked against facades (~1.00 m)."""
    c = AngularCollector()
    # Tall 6-sided oak rain barrel (back-left, height = 1.00 m) with dark rainwater top
    bx, by = -0.18, -0.18
    c.add_ngon_frustum("barrel", "primary", 6, (bx, by), 0.0, 0.48, 0.23, 0.27, rot_z=0.15)
    c.add_ngon_frustum("barrel", "primary", 6, (bx, by), 0.48, 0.94, 0.27, 0.24, rot_z=0.15)
    c.add_ngon_ring("barrel", "primary", 6, (bx, by), 0.94, 1.00, 0.245, 0.195, rot_z=0.15)
    c.add_ngon_frustum("barrel", "weak_accent", 6, (bx, by), 0.90, 0.95, 0.20, 0.20, rot_z=0.15)
    for hz, hr in ((0.14, 0.258), (0.46, 0.282), (0.82, 0.262)):
        c.add_ngon_frustum("barrel", "secondary", 6, (bx, by), hz, hz + 0.048, hr, hr, rot_z=0.15)

    # Stout second cask beside it (back-right, height = 0.68 m) with plank lid slightly ajar
    c2x, c2y = -0.16, 0.26
    c.add_ngon_frustum("barrel", "primary", 6, (c2x, c2y), 0.0, 0.34, 0.18, 0.21, rot_z=0.55)
    c.add_ngon_frustum("barrel", "primary", 6, (c2x, c2y), 0.34, 0.66, 0.21, 0.19, rot_z=0.55)
    for hz, hr in ((0.12, 0.202), (0.50, 0.212)):
        c.add_ngon_frustum("barrel", "secondary", 6, (c2x, c2y), hz, hz + 0.042, hr, hr, rot_z=0.55)
    c.add_box("barrel", "bone_horn", (c2x + 0.03, c2y - 0.02, 0.68), (0.32, 0.32, 0.038), rot_euler=(0.0, 0.0, 0.32))

    # Stacked iron-strapped wooden mortuary crates (front-right, clearly visible!)
    c.add_box("crate", "bone_horn", (0.20, -0.02, 0.19), (0.34, 0.36, 0.38), rot_euler=(0.0, 0.0, -0.18))
    c.add_box("crate", "secondary", (0.20, -0.02, 0.05), (0.36, 0.38, 0.04), rot_euler=(0.0, 0.0, -0.18))
    c.add_box("crate", "secondary", (0.20, -0.02, 0.33), (0.36, 0.38, 0.04), rot_euler=(0.0, 0.0, -0.18))
    c.add_box("crate", "primary", (0.18, 0.02, 0.51), (0.26, 0.26, 0.26), rot_euler=(0.0, 0.0, 0.24))
    c.add_box("crate", "secondary", (0.18, 0.02, 0.51), (0.28, 0.28, 0.04), rot_euler=(0.0, 0.0, 0.24))
    return c


def build_iron_arch_gate() -> AngularCollector:
    """9. Ornate wrought-iron Ossuary forecourt spear-railing fence section & stone plinth (~2.20 m)."""
    c = AngularCollector()
    # Low beveled ashlar curb wall (span Y in [-0.82, +0.82], z = 0..0.44 m)
    c.add_frustum("stone", "primary", (0.0, 0.0), 0.0, 0.38, (0.30, 1.64), (0.28, 1.62))
    c.add_frustum("stone", "bone_horn", (0.0, 0.0), 0.38, 0.45, (0.34, 1.68), (0.30, 1.64))
    # Two flanked stepped gothic stone piers (y = +-0.72 m, z = 0..1.46 m)
    for sy in (-0.72, 0.72):
        c.add_frustum("stone", "primary", (0.0, sy), 0.0, 1.24, (0.34, 0.34), (0.30, 0.30))
        c.add_frustum("stone", "bone_horn", (0.0, sy), 1.24, 1.34, (0.38, 0.38), (0.34, 0.34))
        c.add_pyramid("stone", "bone_horn", (0.0, sy, 1.34), (0.30, 0.30), (0.0, sy, 1.52))
        c.add_octahedron("iron", "secondary", (0.0, sy, 1.56), (0.048, 0.048, 0.068))
    # Horizontal wrought-iron rails between the two piers
    for rz in (0.64, 1.48):
        c.add_box("iron", "secondary", (0.0, 0.0, rz), (0.048, 1.18, 0.044))
    # 7 vertical faceted spear pickets rising in a gothic arch profile
    picket_ys = np.linspace(-0.48, 0.48, 7)
    for i, py in enumerate(picket_ys):
        arch_lift = 0.28 * (1.0 - (abs(float(py)) / 0.50) ** 2)
        top_z = 1.62 + arch_lift
        c.add_box("iron", "secondary", (0.0, float(py), 0.5 * (0.45 + top_z)), (0.032, 0.032, top_z - 0.45))
        c.add_pyramid("iron", "weak_accent", (0.0, float(py), top_z), (0.056, 0.056), (0.0, float(py), top_z + 0.16))
        if i < 6:
            py_next = float(picket_ys[i + 1])
            c.add_strut("iron", "secondary", (0.0, float(py), 0.72), (0.0, py_next, 1.42), thickness=0.018)
    # Central ornate gothic arch crest & Ossuary cross finial reaching 2.20 m
    c.add_strut("iron", "secondary", (0.0, -0.48, 1.58), (0.0, 0.0, 1.98), thickness=0.036)
    c.add_strut("iron", "secondary", (0.0, 0.48, 1.58), (0.0, 0.0, 1.98), thickness=0.036)
    c.add_box("iron", "weak_accent", (0.0, 0.0, 2.08), (0.040, 0.040, 0.24))
    c.add_box("iron", "weak_accent", (0.0, 0.0, 2.11), (0.040, 0.18, 0.036))
    return c


def build_chimney_gargoyle_plinth() -> AngularCollector:
    """10. Angular perched stone gargoyle on stepped gothic corner plinth (~1.60 m)."""
    c = AngularCollector()
    # Stepped gothic corner plinth (z = 0..0.94 m)
    c.add_frustum("plinth", "primary", (0.0, 0.0), 0.0, 0.16, (0.58, 0.58), (0.52, 0.52))
    c.add_frustum("plinth", "primary", (0.0, 0.0), 0.16, 0.80, (0.44, 0.44), (0.38, 0.38))
    c.add_frustum("plinth", "bone_horn", (0.0, 0.0), 0.80, 0.94, (0.44, 0.44), (0.54, 0.52))
    # Front verdigris bronze memorial plaque on plinth face (+X)
    c.add_box("plinth", "secondary", (0.21, 0.0, 0.50), (0.035, 0.22, 0.28))
    # Crouched angular gothic stone gargoyle perched atop (z = 0.94..1.60 m), facing +X
    # Hunched haunches & angular torso
    c.add_frustum("gargoyle", "bone_horn", (-0.06, 0.0), 0.94, 1.24, (0.28, 0.28), (0.24, 0.22), top_offset_xy=(0.08, 0.0))
    c.add_box("gargoyle", "bone_horn", (0.05, 0.0, 1.24), (0.26, 0.24, 0.22), rot_euler=(0.0, 0.28, 0.0))
    # Clawed forelegs gripping the front cornice edge
    for sy in (-0.12, 0.12):
        c.add_strut("gargoyle", "primary", (0.10, sy, 1.24), (0.22, sy * 1.1, 0.95), thickness=0.072)
        c.add_box("gargoyle", "primary", (0.24, sy * 1.1, 0.96), (0.10, 0.08, 0.05))
        c.add_strut("gargoyle", "primary", (-0.10, sy, 1.12), (-0.16, sy * 1.2, 0.96), thickness=0.082)
    # Snarling horned hound-demon head jutting forward (+X)
    c.add_box("gargoyle", "bone_horn", (0.18, 0.0, 1.38), (0.20, 0.16, 0.16), rot_euler=(0.0, 0.18, 0.0))
    c.add_pyramid("gargoyle", "bone_horn", (0.28, 0.0, 1.35), (0.10, 0.11), (0.37, 0.0, 1.32))
    # Twin swept-back angular horns
    for sy in (-0.06, 0.06):
        c.add_strut("gargoyle", "secondary", (0.16, sy, 1.44), (0.04, sy * 2.1, 1.58), thickness=0.040)
    # Dramatic angular bat-stone wings swept upward & outward to z = 1.60 m
    for side in (-1.0, 1.0):
        # Upper wing arm strut + jagged triangular stone wing membranes
        c.add_strut("gargoyle", "primary", (0.0, side * 0.11, 1.28), (-0.12, side * 0.34, 1.58), thickness=0.048)
        wing_yz = [
            (side * 0.10, 1.28),
            (side * 0.36, 1.60),
            (side * 0.34, 1.22),
            (side * 0.18, 1.10),
        ]
        c.add_profile_extrude_x("gargoyle", "primary", wing_yz, -0.14, -0.05)
        # Secondary lower wing claw point
        c.add_pyramid(
            "gargoyle", "secondary",
            (-0.10, side * 0.34, 1.56), (0.05, 0.05),
            (-0.14, side * 0.38, 1.62),
        )
    # Glowing amber-slit eyes or recessed shadow brows (stone ridge)
    c.add_box("gargoyle", "weak_accent", (0.26, -0.042, 1.40), (0.03, 0.03, 0.025))
    c.add_box("gargoyle", "weak_accent", (0.26, 0.042, 1.40), (0.03, 0.03, 0.025))
    return c


def build_market_canvas_stall() -> AngularCollector:
    """11. Angled timber street stall frame with weathered oxblood/slate awning (~2.20 m)."""
    c = AngularCollector()
    # 4 corner timber posts (front x=+0.38 height=1.84, rear x=-0.38 height=2.20, y=+-0.72)
    for sy in (-0.72, 0.72):
        c.add_box("frame", "primary", (0.38, sy, 0.92), (0.075, 0.075, 1.84))
        c.add_box("frame", "primary", (-0.38, sy, 1.10), (0.075, 0.075, 2.20))
        # Side roof rafters & knee braces
        c.add_strut("frame", "primary", (-0.42, sy, 2.18), (0.46, sy, 1.80), thickness=0.062)
        c.add_strut("frame", "primary", (0.38, sy, 1.46), (0.12, sy, 1.84), thickness=0.042)
        c.add_box("frame", "primary", (0.0, sy, 0.44), (0.76, 0.055, 0.84))
    # Horizontal roof ridge & front eave beam
    c.add_box("frame", "primary", (-0.40, 0.0, 2.18), (0.068, 1.56, 0.068))
    c.add_box("frame", "primary", (0.44, 0.0, 1.80), (0.068, 1.56, 0.068))
    # Waist-high timber counter & front slatted skirt (z = 0..0.88 m)
    c.add_box("frame", "primary", (0.36, 0.0, 0.42), (0.055, 1.40, 0.84))
    c.add_box("frame", "bone_horn", (0.04, 0.0, 0.87), (0.86, 1.52, 0.06))
    # Counter goods: stacked timber herb crate, brass apothecary jars & mortar
    c.add_box("goods", "bone_horn", (-0.06, -0.44, 1.03), (0.34, 0.36, 0.26), rot_euler=(0.0, 0.0, 0.12))
    c.add_ngon_frustum("goods", "secondary", 6, (0.14, 0.14), 0.90, 1.12, 0.075, 0.060)
    c.add_ngon_frustum("goods", "secondary", 6, (0.06, 0.34), 0.90, 1.06, 0.062, 0.055)
    c.add_box("goods", "primary", (-0.08, 0.42, 1.00), (0.28, 0.30, 0.20), rot_euler=(0.0, 0.0, -0.15))

    # Sloped weathered oxblood & slate striped cloth awning (2 articulated slabs + 5 scalloped front valance flaps)
    c.add_box("awning", "weak_accent", (0.02, 0.0, 2.02), (0.98, 1.58, 0.045), rot_euler=(0.0, 0.40, 0.0))
    # Scalloped front valance panels hanging at x = +0.47, z = 1.60..1.80 m
    for i in range(5):
        vy = -0.60 + i * 0.30
        flap_yz = [
            (vy - 0.145, 1.80),
            (vy + 0.145, 1.80),
            (vy + 0.11, 1.62),
            (vy, 1.56),
            (vy - 0.11, 1.62),
        ]
        c.add_profile_extrude_x(f"valance_{i}", "weak_accent", flap_yz, 0.455, 0.485)
    return c


def anim_market_canvas_stall(group: str, pts: np.ndarray, t: float) -> np.ndarray:
    if group.startswith("valance_"):
        idx = int(group.split("_")[1])
        pivot = np.array([0.47, 0.0, 1.80], dtype=np.float64)
        ang_y = math.radians(6.5) * math.sin(2.0 * math.pi * t + idx * 0.95) + math.radians(3.0)
        return _rotate_around(pts, pivot, _rot_matrix_y(ang_y))
    if group == "awning":
        out = pts.copy()
        edge = np.clip((out[:, 0] + 0.42) / 0.94, 0.0, 1.0)
        out[:, 2] += 0.012 * edge * np.sin(2.0 * math.pi * t + out[:, 1] * 2.5)
        return out
    return pts


def build_iron_drain_grate() -> AngularCollector:
    """12. Recessed octagonal street culvert rim & iron storm-grate kerbstone (~0.35 m)."""
    c = AngularCollector()
    rot8 = math.pi / 8.0
    # Octagonal carved granite culvert rim collar (0.76 m across, z = 0..0.11 m)
    c.add_ngon_ring("stone", "primary", 8, (0.0, 0.0), 0.0, 0.11, 0.38, 0.25, rot_z=rot8)
    # Dark wet sunken sump basin floor inside grate
    c.add_ngon_frustum("stone", "weak_accent", 8, (0.0, 0.0), 0.0, 0.025, 0.27, 0.27, rot_z=rot8)
    # Chunky octagonal wrought-iron grate frame + 5 parallel storm bars + cross tie-bar
    c.add_ngon_ring("grate", "secondary", 8, (0.0, 0.0), 0.04, 0.095, 0.265, 0.225, rot_z=rot8)
    for by in (-0.16, -0.08, 0.0, 0.08, 0.16):
        bar_len = 0.46 if abs(by) < 0.10 else 0.38
        c.add_box("grate", "secondary", (0.0, by, 0.078), (bar_len, 0.028, 0.032))
    c.add_box("grate", "secondary", (0.0, 0.0, 0.072), (0.034, 0.46, 0.034))
    # Raised beveled gothic kerbstone back-apron & iron storm-intake hood rising to 0.35 m
    c.add_frustum("stone", "primary", (-0.28, 0.0), 0.0, 0.35, (0.24, 0.64), (0.20, 0.56))
    c.add_frustum("stone", "bone_horn", (-0.28, 0.0), 0.30, 0.36, (0.26, 0.66), (0.22, 0.58))
    # Recessed intake slot iron bars on kerbstone front face
    for ky in (-0.16, -0.05, 0.05, 0.16):
        c.add_strut("grate", "secondary", (-0.17, ky, 0.11), (-0.17, ky, 0.28), thickness=0.026)
    c.add_box("grate", "secondary", (-0.17, 0.0, 0.28), (0.04, 0.44, 0.032))
    return c


# ---------------------------------------------------------------------------
# Spec Table (Exact 12 City-Street Props)
# ---------------------------------------------------------------------------
CITY_PROP_SPECS: list[dict[str, Any]] = [
    {
        "id": "iron_streetlamp",
        "name": "Gothic Wrought-Iron Gas Streetlamp",
        "placement_role": "curb",
        "material_sound": "iron",
        "frames": ANIM_FRAMES,
        "fps": ANIM_FPS,
        "finishes": ("wrought_iron", "tarnished_brass", "ashlar_stone", "amber_glass"),
        "palette": {},
        "builder": build_iron_streetlamp,
        "animator": anim_iron_streetlamp,
        "light_tag_m": (0.31, 0.0, 1.86),
    },
    {
        "id": "hanging_apothecary_sign",
        "name": "Hanging Apothecary Plague-Ward Sign",
        "placement_role": "facade",
        "material_sound": "wood",
        "frames": ANIM_FRAMES,
        "fps": ANIM_FPS,
        "finishes": ("wrought_iron", "tarnished_brass", "ashlar_stone", "painted_sign"),
        "palette": {},
        "builder": build_hanging_apothecary_sign,
        "animator": anim_hanging_apothecary_sign,
    },
    {
        "id": "oxblood_street_banner",
        "name": "Notched Oxblood Infirmary Banner",
        "placement_role": "curb",
        "material_sound": "cloth",
        "frames": ANIM_FRAMES,
        "fps": ANIM_FPS,
        "finishes": ("wrought_iron", "tarnished_brass", "ashlar_stone", "oxblood_cloth"),
        "palette": {},
        "builder": build_oxblood_street_banner,
        "animator": anim_oxblood_street_banner,
    },
    {
        "id": "plague_handcart",
        "name": "Laden Plague-Ward Street Handcart",
        "placement_role": "alley",
        "material_sound": "wood",
        "frames": 1,
        "fps": 1,
        "finishes": ("aged_timber", "wrought_iron", "aged_timber", "oxblood_cloth"),
        "palette": {"bone": "#8a6845"},
        "builder": build_plague_handcart,
        "animator": None,
    },
    {
        "id": "gothic_stone_fountain",
        "name": "Octagonal Gothic Cistern Fountain",
        "placement_role": "plaza",
        "material_sound": "stone",
        "frames": ANIM_FRAMES,
        "fps": ANIM_FPS,
        "finishes": ("ashlar_stone", "verdigris_copper", "wet_slate", "rippling_water"),
        "palette": {"bone": "#666b70"},
        "builder": build_gothic_stone_fountain,
        "animator": anim_gothic_stone_fountain,
    },
    {
        "id": "street_reliquary_shrine",
        "name": "Wayside Candle & Bone Reliquary Shrine",
        "placement_role": "plaza",
        "material_sound": "stone",
        "frames": ANIM_FRAMES,
        "fps": ANIM_FPS,
        "finishes": ("ashlar_stone", "wrought_iron", "chalky_bone", "wax_candle"),
        "palette": {},
        "builder": build_street_reliquary_shrine,
        "animator": anim_street_reliquary_shrine,
        "light_tag_m": (0.25, 0.0, 0.94),
    },
    {
        "id": "cobbled_stone_bollard",
        "name": "Paired Granite Bollards & Iron Chain",
        "placement_role": "curb",
        "material_sound": "stone",
        "frames": ANIM_FRAMES,
        "fps": ANIM_FPS,
        "finishes": ("ashlar_stone", "wrought_iron", "wet_slate", "verdigris_copper"),
        "palette": {"primary": "#6e6c68", "bone": "#84827d"},
        "builder": build_cobbled_stone_bollard,
        "animator": anim_cobbled_stone_bollard,
    },
    {
        "id": "rain_barrel_cluster",
        "name": "Hooped Oak Rain Barrels & Crates",
        "placement_role": "facade",
        "material_sound": "wood",
        "frames": 1,
        "fps": 1,
        "finishes": ("aged_timber", "wrought_iron", "aged_timber", "rippling_water"),
        "palette": {"bone": "#7a5b3b"},
        "builder": build_rain_barrel_cluster,
        "animator": None,
    },
    {
        "id": "iron_arch_gate",
        "name": "Ossuary Forecourt Spear-Railing Gate",
        "placement_role": "gate",
        "material_sound": "iron",
        "frames": 1,
        "fps": 1,
        "finishes": ("ashlar_stone", "wrought_iron", "wet_slate", "tarnished_brass"),
        "palette": {"bone": "#7c7a74"},
        "builder": build_iron_arch_gate,
        "animator": None,
    },
    {
        "id": "chimney_gargoyle_plinth",
        "name": "Perched Gothic Gargoyle Corner Plinth",
        "placement_role": "gate",
        "material_sound": "stone",
        "frames": 1,
        "fps": 1,
        "finishes": ("ashlar_stone", "verdigris_copper", "wet_slate", "amber_glass"),
        "palette": {"primary": "#656360", "bone": "#7d7a74"},
        "builder": build_chimney_gargoyle_plinth,
        "animator": None,
    },
    {
        "id": "market_canvas_stall",
        "name": "Weathered Oxblood Market Canvas Stall",
        "placement_role": "plaza",
        "material_sound": "wood",
        "frames": ANIM_FRAMES,
        "fps": ANIM_FPS,
        "finishes": ("aged_timber", "tarnished_brass", "aged_timber", "awning_stripe"),
        "palette": {"bone": "#7b5e3e"},
        "builder": build_market_canvas_stall,
        "animator": anim_market_canvas_stall,
    },
    {
        "id": "iron_drain_grate",
        "name": "Octagonal Culvert Rim & Storm Grate",
        "placement_role": "alley",
        "material_sound": "iron",
        "frames": 1,
        "fps": 1,
        "finishes": ("wet_slate", "wrought_iron", "ashlar_stone", "rippling_water"),
        "palette": {"primary": "#4a5158", "bone": "#6c6c68"},
        "builder": build_iron_drain_grate,
        "animator": None,
    },
]


# ---------------------------------------------------------------------------
# Frame Evaluation, Packing & Export
# ---------------------------------------------------------------------------
def evaluate_frames(
    spec: dict[str, Any],
    col: AngularCollector,
) -> tuple[list[np.ndarray], list[tuple[str, list[tuple[np.ndarray, np.ndarray]]]], list[str]]:
    num_frames = int(spec["frames"])
    animator: Callable[[str, np.ndarray, float], np.ndarray] | None = spec.get("animator")

    # Ground rest pose precisely so z_min == 0.000 m
    rest_all = np.concatenate([ch["tris_v"].reshape(-1, 3) for ch in col.chunks], axis=0)
    z_shift = -float(rest_all[:, 2].min())

    ident = np.eye(3, dtype=np.float64)
    frame_positions: list[np.ndarray] = []
    frame_names: list[str] = []
    tag_origin_f, tag_center_f, tag_top_f = [], [], []
    tag_head_f, tag_weak_f, tag_weap_f = [], [], []
    tag_light_f = []

    for f in range(num_frames):
        t = (f / float(num_frames)) if num_frames > 1 else 0.0
        frame_names.append(f"idle_{f:02d}" if num_frames > 1 else "rest_00")
        parts = []
        for ch in col.chunks:
            pts = ch["tris_v"].reshape(-1, 3).copy()
            pts[:, 2] += z_shift
            if animator is not None:
                pts = animator(ch["group"], pts, t)
            parts.append(pts)
        all_p = np.concatenate(parts, axis=0)
        # Ensure zero floor penetration on every frame
        z_min_f = float(all_p[:, 2].min())
        if z_min_f < 0.0:
            all_p[:, 2] -= z_min_f
        frame_positions.append(all_p)

        lo = all_p.min(axis=0)
        hi = all_p.max(axis=0)
        center_pt = 0.5 * (lo + hi)
        top_pt = np.array([0.0, 0.0, float(hi[2])], dtype=np.float64)

        tag_origin_f.append((np.zeros(3, dtype=np.float64), ident))
        tag_center_f.append((center_pt, ident))
        tag_top_f.append((top_pt, ident))
        tag_head_f.append((top_pt, ident))
        tag_weak_f.append((center_pt, ident))
        tag_weap_f.append((center_pt, ident))
        if "light_tag_m" in spec:
            lx, ly, lz = spec["light_tag_m"]
            tag_light_f.append((np.array([lx, ly, lz + z_shift], dtype=np.float64), ident))

    tags = [
        ("tag_origin", tag_origin_f),
        ("tag_center", tag_center_f),
        ("tag_top", tag_top_f),
        ("tag_head", tag_head_f),
        ("tag_weakpoint", tag_weak_f),
        ("tag_weapon", tag_weap_f),
    ]
    if tag_light_f:
        tags.append(("tag_light", tag_light_f))
    return frame_positions, tags, frame_names


def pack_flat_surface(
    col: AngularCollector,
    frame_positions: list[np.ndarray],
) -> tuple[np.ndarray, np.ndarray, list[tuple[np.ndarray, np.ndarray]]]:
    all_uv = np.concatenate([c["tris_uv"].reshape(-1, 2) for c in col.chunks], axis=0).astype(np.float32)
    num_verts = len(all_uv)
    num_tris = num_verts // 3
    tris = np.arange(num_verts, dtype=np.int32).reshape(num_tris, 3)

    frames_pn: list[tuple[np.ndarray, np.ndarray]] = []
    for pos in frame_positions:
        p3 = pos.reshape(num_tris, 3, 3)
        fn = np.cross(p3[:, 1] - p3[:, 0], p3[:, 2] - p3[:, 0])
        lens = np.linalg.norm(fn, axis=1, keepdims=True)
        safe = np.where(lens > 1e-10, lens, 1.0)
        fn = np.where(lens > 1e-10, fn / safe, np.array([0.0, 0.0, 1.0]))
        norms = np.repeat(fn, 3, axis=0).astype(np.float32)
        frames_pn.append((pos.astype(np.float32), norms))
    return all_uv, tris, frames_pn


def _verify_all_frames(md3_path: Path, expected_frames: int) -> None:
    """Verify every frame of the exported MD3 loads cleanly with finite geometry & normals."""
    for f in range(expected_frames):
        doc = read_md3(md3_path, frame=f)
        if doc["num_frames"] != expected_frames:
            raise RuntimeError(f"{md3_path.name}: num_frames {doc['num_frames']} != {expected_frames}")
        for surf in doc["surfaces"]:
            pts = surf["points_m"]
            norms = surf["normals"]
            uv = surf["uv"]
            tris = surf["tris"]
            if not (np.isfinite(pts).all() and np.isfinite(norms).all() and np.isfinite(uv).all()):
                raise RuntimeError(f"{md3_path.name} frame {f}: NaN/Inf detected")
            if len(tris) < 1 or np.any(tris < 0) or np.any(tris >= len(pts)):
                raise RuntimeError(f"{md3_path.name} frame {f}: invalid triangle indices")
            nlens = np.linalg.norm(norms, axis=1)
            if np.any(nlens < 0.85) or np.any(nlens > 1.15):
                raise RuntimeError(f"{md3_path.name} frame {f}: abnormal decoded normal length")


def _md3_to_engine_bounds(lo_md3: list[float], hi_md3: list[float]) -> dict[str, list[float]]:
    """Convert MD3 bounds (+X fwd, +Y left, +Z up) to engine space (+X right, +Y up, -Z fwd)."""
    eng_min = [round(-hi_md3[1], 4), round(lo_md3[2], 4), round(-hi_md3[0], 4)]
    eng_max = [round(-lo_md3[1], 4), round(hi_md3[2], 4), round(-lo_md3[0], 4)]
    eng_size = [round(eng_max[i] - eng_min[i], 4) for i in range(3)]
    return {"min": eng_min, "max": eng_max, "size": eng_size}


def build_all() -> None:
    models_dir = THIS_DIR / "models"
    skins_dir = THIS_DIR / "skins"
    models_dir.mkdir(parents=True, exist_ok=True)
    skins_dir.mkdir(parents=True, exist_ok=True)

    for old_tga in skins_dir.glob("*.tga"):
        old_tga.unlink()
    for old_md3 in models_dir.glob("*.md3"):
        old_md3.unlink()

    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)

    entries: list[dict[str, Any]] = []
    seen_hashes: set[str] = set()
    role_counts: dict[str, int] = {}

    for idx, spec in enumerate(CITY_PROP_SPECS, start=1):
        prop_id = spec["id"]
        num_frames = int(spec["frames"])
        fps = int(spec["fps"])
        role = spec["placement_role"]
        role_counts[role] = role_counts.get(role, 0) + 1

        # 1. Author 256x256 RGB555 + 4x4 Bayer TGA skin at exact skins/<id>.tga
        atlas = author_city_atlas(
            finishes=spec["finishes"],
            palette_override=spec.get("palette"),
            seed=910 + idx * 43,
            size=256,
        )
        _, skin_rel = save_exact_tga(skins_dir, prop_id, atlas)

        # 2. Build flat-faceted angular geometry and evaluate frames
        col = spec["builder"]()
        frame_positions, tags, frame_names = evaluate_frames(spec, col)
        uv, tris, frames_pn = pack_flat_surface(col, frame_positions)

        rest_p = frame_positions[0]
        z_min = float(rest_p[:, 2].min())
        z_max = float(rest_p[:, 2].max())
        height_m = z_max - z_min
        if abs(z_min) > 0.002:
            raise RuntimeError(f"{prop_id}: rest z_min={z_min:.4f}m != 0.000m")
        min_z_all = min(float(fp[:, 2].min()) for fp in frame_positions)
        if min_z_all < -0.002:
            raise RuntimeError(f"{prop_id}: floor penetration min_z={min_z_all:.4f}m")

        # Footprint radius in XY (tight radial envelope around origin in metres)
        footprint_r = float(np.sqrt(rest_p[:, 0] ** 2 + rest_p[:, 1] ** 2).max())

        # 3. Export MD3 v15
        md3_path = models_dir / f"{prop_id}.md3"
        info = write_md3(
            md3_path,
            surfaces=[(prop_id, skin_rel, uv, tris, frames_pn)],
            tags=tags,
            num_frames=num_frames,
            frame_names=frame_names,
        )

        # 4. Validate header, rest frame, all frames, normals, UVs, zero NaNs
        val = validate_md3(md3_path, base_dir=THIS_DIR, floating=False, max_total_tris=MAX_TRIS)
        _verify_all_frames(md3_path, num_frames)

        md3_sha = hashlib.sha256(md3_path.read_bytes()).hexdigest()
        if md3_sha in seen_hashes:
            raise RuntimeError(f"{prop_id}: duplicate md3_sha256")
        seen_hashes.add(md3_sha)

        b_rest = info["bounds_rest_m"]
        entry = {
            "id": prop_id,
            "name": spec["name"],
            "style": "saturn_psx_angular",
            "placement_role": role,
            "material_sound": spec["material_sound"],
            "model": f"models/{prop_id}.md3",
            "skin": skin_rel,
            "skins": [skin_rel],
            "tex_size": 256,
            "frames": num_frames,
            "fps": fps,
            "animated": num_frames > 1,
            "clips": {
                "idle": {"start": 0, "count": num_frames},
            },
            "footprint_radius_m": round(footprint_r, 4),
            "height_m": round(height_m, 4),
            "tris": int(info["triangles"]),
            "triangles": int(info["triangles"]),
            "vertices": int(info["vertices"]),
            "surfaces": int(info["surfaces"]),
            "tags": info["tags"],
            "bounds_rest_m": b_rest,
            "bounds_engine_m": _md3_to_engine_bounds(b_rest["min"], b_rest["max"]),
            "bounds_all_m": info["bounds_all_m"],
            "byte_size": int(info["byte_size"]),
            "md3_sha256": md3_sha,
            "validation": val,
        }
        entries.append(entry)
        print(
            f"[{idx:02d}] {prop_id:24s} | {role:6s} | {info['triangles']:3d} tris | "
            f"{num_frames:2d}f@{fps:2d}fps | H={height_m:.2f}m R={footprint_r:.2f}m | sha={md3_sha[:12]}"
        )

    assert len(entries) == 12
    assert len(seen_hashes) == 12

    manifest = {
        "schema_version": 1,
        "style": "saturn_psx_angular",
        "coordinate_contract": {
            "md3_space": "+X forward, +Y left, +Z up, 32 MD3 units = 1 m, z_min = 0.000 m",
            "engine_space": "+X right, +Y up, -Z forward, floor Y = 0.000 m (via vesper::md3::Model)",
        },
        "counts": {
            "total": len(entries),
            "animated": sum(1 for e in entries if e["animated"]),
            "static": sum(1 for e in entries if not e["animated"]),
            "unique_skins": len(entries),
            "unique_md3_sha256": len(seen_hashes),
            "by_role": role_counts,
        },
        "entries": entries,
    }
    manifest_path = THIS_DIR / "manifest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"\nWrote {manifest_path} with {len(entries)}/12 validated gothic city MD3 decorations.")


if __name__ == "__main__":
    build_all()
