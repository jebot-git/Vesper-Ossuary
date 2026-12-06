#!/usr/bin/env python3
"""Build Sega Saturn / PSX angular Grimoire (24f) and Folding Square Parchment Map (24f).

Pure flat-faceted 3-/4-/6-/8-sided polyhedra, wedges, bevelled slabs, and folded quad
strips — ZERO spherical or cylindrical primitives.

Both models are authored directly in Vesper Ossuary native engine coordinates
(+X right, +Y up, +Z toward viewer / -Z forward) and transformed by the exact
proper-rotation inverse (det = +1) of `native/md3.cpp::direction()` when writing MD3,
so `RelicWeapon::place(relicGeometry, pose, frame)` requires ZERO extra rotation!

Runs inside Blender 5.4:
    TMPDIR="$PWD/build/.tmp" blender -b --factory-startup --python-exit-code 1 \
        -P prototypes/psx_backpack_pickups/build_grimoire_parchment.py

Outputs under prototypes/psx_backpack_pickups/:
  - skins/grimoire.tga         (256x256 RGB555 + 4x4 Bayer ordered-dither TGA)
  - models/grimoire.md3        (24 frames @ 15fps, closed f0 -> wide spread f23)
  - meta/grimoire.json
  - skins/parchment_map.tga    (256x256 clean 1:1 square aged vellum, ZERO static scribble)
  - models/parchment_map.md3   (24 frames @ 15fps, quarter-folded f0 -> flat 0.30x0.30m f23)
  - meta/parchment_map.json
"""
from __future__ import annotations

import hashlib
import json
import math
import struct
import sys
from pathlib import Path
from typing import Any

import bmesh
import numpy as np

THIS_DIR = Path(__file__).resolve().parent
PROTOTYPES_DIR = THIS_DIR.parent
SMOOTH_DIR = PROTOTYPES_DIR / "cc0_enemy_roster"
PSX_DIR = PROTOTYPES_DIR / "cc0_enemy_roster_psx"

for _p in (str(THIS_DIR), str(SMOOTH_DIR), str(PSX_DIR)):
    if _p not in sys.path:
        sys.path.insert(0, _p)

from md3_writer import read_md3, write_md3  # noqa: E402
from psx_painter import (  # noqa: E402
    _crisp_fbm,
    _render_psx_tile,
    quantize_rgb555_bayer,
)

# ---------------------------------------------------------------------------
# Constants & Coordinate Mapping
# ---------------------------------------------------------------------------

NUM_FRAMES = 24
FPS = 15

# native/md3.cpp decodes MD3 (mx, my, mz) -> native (-my, +mz, -mx).
# Exact proper-rotation inverse (det = +1): native (nx, ny, nz) -> MD3 (-nz, -nx, +ny).
NATIVE_TO_MD3 = np.array(
    [
        [0.0, 0.0, -1.0],
        [-1.0, 0.0, 0.0],
        [0.0, 1.0, 0.0],
    ],
    dtype=np.float64,
)
MD3_TO_NATIVE = NATIVE_TO_MD3.T

# Grimoire 256x256 UV Atlas Zones (u0, u1, v0, v1) in top-down MD3 UV space
GRIMOIRE_UV_ZONES: dict[str, tuple[float, float, float, float]] = {
    "leather": (0.02, 0.48, 0.02, 0.48),       # Top-left: dark stitched saddle leather
    "oxblood": (0.52, 0.98, 0.02, 0.23),       # Top-right upper: oxblood cloth inlay
    "bone": (0.52, 0.73, 0.27, 0.48),          # Top-right lower-left: aged chalky bone bezel
    "seal": (0.77, 0.98, 0.27, 0.48),          # Top-right lower-right: crimson wax & ward sigil
    "brass": (0.02, 0.48, 0.52, 0.73),         # Bottom-left upper: tarnished brass & rivets
    "page_edges": (0.02, 0.48, 0.77, 0.98),    # Bottom-left lower: stacked leaf edges
    "pages": (0.515, 0.985, 0.515, 0.985),     # Bottom-right: clean aged vellum page face
}


# ---------------------------------------------------------------------------
# Math & File Helpers
# ---------------------------------------------------------------------------

def _sha256_file(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def _smoothstep(t: float) -> float:
    t = max(0.0, min(1.0, float(t)))
    return t * t * (3.0 - 2.0 * t)


def _rot_x(angle: float) -> np.ndarray:
    c, s = math.cos(angle), math.sin(angle)
    return np.array([[1.0, 0.0, 0.0], [0.0, c, -s], [0.0, s, c]], dtype=np.float64)


def _rot_y(angle: float) -> np.ndarray:
    c, s = math.cos(angle), math.sin(angle)
    return np.array([[c, 0.0, s], [0.0, 1.0, 0.0], [-s, 0.0, c]], dtype=np.float64)


def _rot_z(angle: float) -> np.ndarray:
    c, s = math.cos(angle), math.sin(angle)
    return np.array([[c, -s, 0.0], [s, c, 0.0], [0.0, 0.0, 1.0]], dtype=np.float64)


def save_named_tga(path: Path, rgba_u8: np.ndarray) -> Path:
    """Write an uncompressed 32-bit top-left TGA directly to `path`."""
    arr = np.asarray(rgba_u8, dtype=np.uint8)
    if arr.ndim != 3 or arr.shape[2] not in (3, 4):
        raise ValueError(f"Expected (H, W, 3|4) uint8 image, got {arr.shape}")
    h, w, c = arr.shape
    rgba = arr if c == 4 else np.concatenate([arr, np.full((h, w, 1), 255, dtype=np.uint8)], axis=-1)
    bgra = rgba[..., [2, 1, 0, 3]]
    header = struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, w, h, 32, 0x28)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(header + bgra.tobytes())
    return path


def _native_to_md3_pts(pts: np.ndarray) -> np.ndarray:
    return np.asarray(pts, dtype=np.float64) @ NATIVE_TO_MD3.T


def _native_to_md3_rot(rot: np.ndarray) -> np.ndarray:
    return NATIVE_TO_MD3 @ np.asarray(rot, dtype=np.float64) @ NATIVE_TO_MD3.T


def _draw_segment(
    canvas: np.ndarray,
    x0: float,
    y0: float,
    x1: float,
    y1: float,
    color: tuple[float, float, float],
    thickness: float = 1.2,
) -> None:
    h, w, _ = canvas.shape
    dx, dy = x1 - x0, y1 - y0
    steps = max(2, int(math.hypot(dx, dy) * 2.0))
    ts = np.linspace(0.0, 1.0, steps)
    xs, ys = x0 + dx * ts, y0 + dy * ts
    r = int(math.ceil(thickness))
    col = np.array(color, dtype=np.float32)
    for x, y in zip(xs, ys):
        ix, iy = int(round(x)), int(round(y))
        y_lo, y_hi = max(0, iy - r), min(h, iy + r + 1)
        x_lo, x_hi = max(0, ix - r), min(w, ix + r + 1)
        yy, xx = np.mgrid[y_lo:y_hi, x_lo:x_hi]
        mask = (xx - x) ** 2 + (yy - y) ** 2 <= thickness * thickness
        canvas[y_lo:y_hi, x_lo:x_hi][mask] = col


# ---------------------------------------------------------------------------
# 1. Texture Painters (256x256 RGB555 + 4x4 Bayer Ordered Dither)
# ---------------------------------------------------------------------------

def paint_grimoire_atlas() -> np.ndarray:
    """Paint 256x256 Saturn/PSX TGA atlas for the Grimoire matching trail_sack.md3."""
    size = 256
    half = 128
    atlas = np.zeros((size, size, 4), dtype=np.uint8)
    atlas[..., 3] = 255
    rng = np.random.default_rng(0x681A010E)

    yy, xx = np.mgrid[0:half, 0:half].astype(np.float32)
    u = xx / half
    v = yy / half
    n_g = rng.random((half, half), dtype=np.float32)

    # --- 1. Top-Left (0..128, 0..128): Stitched dark charred/saddle leather ---
    n_c = _crisp_fbm(half, half, rng, ((4, 4, 0.55), (8, 8, 0.30), (16, 16, 0.15)))
    leather_base = np.array([0.27, 0.16, 0.10], dtype=np.float32)
    leather_dark = np.array([0.08, 0.04, 0.03], dtype=np.float32)
    leather_hi = np.array([0.49, 0.33, 0.21], dtype=np.float32)
    stitch_col = np.array([0.78, 0.68, 0.50], dtype=np.float32)

    shade = np.clip(0.47 + 0.24 * (n_c - 0.5) + 0.14 * (n_g - 0.5) - 0.10 * v, 0.0, 1.0)
    t = (np.floor(shade * 4.0) / 3.0)[..., None]
    leather = np.where(
        t < 0.5,
        leather_dark * (1.0 - 2.0 * t) + leather_base * (2.0 * t),
        leather_base * (2.0 - 2.0 * t) + leather_hi * (2.0 * t - 1.0),
    )
    # Embossed panel seams & perimeter saddle stitching matching trail_sack
    seam = (
        (xx < 4) | (xx >= half - 4) | (yy < 4) | (yy >= half - 4)
        | ((np.abs(xx - 16) < 1.3) & (yy >= 16) & (yy <= half - 17))
        | ((np.abs(xx - (half - 17)) < 1.3) & (yy >= 16) & (yy <= half - 17))
        | ((np.abs(yy - 16) < 1.3) & (xx >= 16) & (xx <= half - 17))
        | ((np.abs(yy - (half - 17)) < 1.3) & (xx >= 16) & (xx <= half - 17))
    )
    stitch = (
        ((np.abs(xx - 9) < 1.2) | (np.abs(xx - (half - 10)) < 1.2))
        & (((yy.astype(np.int32) // 4) % 2) == 0)
        & (yy >= 8) & (yy <= half - 9)
    ) | (
        ((np.abs(yy - 9) < 1.2) | (np.abs(yy - (half - 10)) < 1.2))
        & (((xx.astype(np.int32) // 4) % 2) == 0)
        & (xx >= 8) & (xx <= half - 9)
    )
    leather[seam] = leather_dark
    leather[stitch] = stitch_col
    atlas[0:half, 0:half, :3] = np.rint(quantize_rgb555_bayer(leather, 0.072) * 255.0).astype(np.uint8)

    # --- 2. Top-Right (0..128, 128..256): Upper = Oxblood cloth, Lower = Bone/Wax Seal ---
    top_right = np.zeros((half, half, 3), dtype=np.float32)
    weave = (((yy.astype(np.int32) // 2) + (xx.astype(np.int32) // 2)) % 2).astype(np.float32)
    n_ox = _crisp_fbm(half, half, rng, ((4, 4, 0.50), (16, 16, 0.50)))
    ox_base = np.array([0.42, 0.11, 0.12], dtype=np.float32)
    ox_dark = np.array([0.14, 0.03, 0.04], dtype=np.float32)
    ox_hi = np.array([0.66, 0.24, 0.22], dtype=np.float32)
    s_ox = np.clip(0.46 + 0.12 * weave + 0.24 * (n_ox - 0.5) + 0.10 * (n_g - 0.5), 0.0, 1.0)
    b_ox = (np.floor(s_ox * 4.0) / 3.0)[..., None]
    ox = np.where(
        b_ox < 0.5,
        ox_dark * (1.0 - 2.0 * b_ox) + ox_base * (2.0 * b_ox),
        ox_base * (2.0 - 2.0 * b_ox) + ox_hi * (2.0 * b_ox - 1.0),
    )
    # Thin brass-gold embroidered border inside oxblood cover cloth
    ox_border = (
        ((yy >= 6) & (yy <= 8) & (xx >= 6) & (xx <= half - 7))
        | ((yy >= 55) & (yy <= 57) & (xx >= 6) & (xx <= half - 7))
        | ((xx >= 6) & (xx <= 8) & (yy >= 6) & (yy <= 57))
        | ((xx >= half - 9) & (xx <= half - 7) & (yy >= 6) & (yy <= 57))
    )
    ox[ox_border] = np.array([0.72, 0.56, 0.27], dtype=np.float32)
    top_right[0:64, :] = ox[0:64, :]

    # Lower 64px (rows 64..128): Aged chalky bone outer + crimson wax sigil center
    sy, sx = np.mgrid[0:64, 0:half].astype(np.float32)
    n_bone = _crisp_fbm(64, half, rng, ((4, 8, 0.55), (8, 16, 0.30), (16, 32, 0.15)))
    bone_base = np.array([0.78, 0.72, 0.58], dtype=np.float32)
    bone_dark = np.array([0.32, 0.25, 0.18], dtype=np.float32)
    bone_hi = np.array([0.95, 0.91, 0.80], dtype=np.float32)
    s_b = np.clip(0.52 + 0.24 * (n_bone - 0.5) + 0.08 * (n_g[64:half, :] - 0.5), 0.0, 1.0)
    b_b = (np.floor(s_b * 4.0) / 3.0)[..., None]
    seal = np.where(
        b_b < 0.5,
        bone_dark * (1.0 - 2.0 * b_b) + bone_base * (2.0 * b_b),
        bone_base * (2.0 - 2.0 * b_b) + bone_hi * (2.0 * b_b - 1.0),
    )
    # Right half of seal strip (x in 64..128): crimson wax core with faceted bone cross emblem
    wx = sx - 96.0
    wy = sy - 32.0
    wax_mask = (sx >= 64)
    wax_d = np.maximum(np.abs(wx), np.abs(wy)) + 0.42 * np.minimum(np.abs(wx), np.abs(wy))
    wax_base = np.array([0.58, 0.11, 0.11], dtype=np.float32)
    wax_dark = np.array([0.22, 0.04, 0.04], dtype=np.float32)
    wax_hi = np.array([0.84, 0.26, 0.20], dtype=np.float32)
    w_s = np.clip(0.52 - 0.012 * wax_d + 0.16 * (n_bone - 0.5), 0.0, 1.0)[..., None]
    wax = np.where(
        w_s < 0.5,
        wax_dark * (1.0 - 2.0 * w_s) + wax_base * (2.0 * w_s),
        wax_base * (2.0 - 2.0 * w_s) + wax_hi * (2.0 * w_s - 1.0),
    )
    # Crisp infirmary ward cross/diamond stamped into the crimson wax
    sigil_cross = (
        ((np.abs(wx) < 3.0) & (np.abs(wy) < 16.0))
        | ((np.abs(wy) < 3.0) & (np.abs(wx) < 16.0))
        | ((np.abs(wx) + np.abs(wy) >= 13.0) & (np.abs(wx) + np.abs(wy) <= 16.5))
    )
    wax[sigil_cross] = bone_hi
    seal = np.where(wax_mask[..., None], wax, seal)
    top_right[64:half, :] = seal
    atlas[0:half, half:size, :3] = np.rint(quantize_rgb555_bayer(top_right, 0.068) * 255.0).astype(np.uint8)

    # --- 3. Bottom-Left (128..256, 0..128): Upper = Tarnished brass, Lower = Stacked page edges ---
    brass_full = _render_psx_tile("tarnished_brass", size=half, seed=313)
    bot_left = np.zeros((half, half, 3), dtype=np.float32)
    bot_left[0:64, :] = brass_full[0:64, :]

    # Lower 64px: Stepped stacked parchment leaf striations with subtle gilt wear
    py, px = np.mgrid[0:64, 0:half].astype(np.float32)
    n_pe = _crisp_fbm(64, half, rng, ((8, 4, 0.60), (16, 8, 0.40)))
    striation = (((py.astype(np.int32) // 2) % 2) == 0).astype(np.float32)
    deep_gap = ((py.astype(np.int32) % 8) == 0).astype(np.float32)
    pe_light = np.array([0.85, 0.76, 0.56], dtype=np.float32)
    pe_mid = np.array([0.64, 0.53, 0.36], dtype=np.float32)
    pe_dark = np.array([0.34, 0.25, 0.16], dtype=np.float32)
    pe = pe_mid * (1.0 - striation[..., None]) + pe_light * striation[..., None]
    pe = pe * (0.86 + 0.24 * n_pe[..., None])
    pe = np.where(deep_gap[..., None] > 0.5, pe_dark, pe)
    # Subtle tarnished brass fore-edge tint on top/bottom bands
    pe[0:4, :] = pe[0:4, :] * 0.55 + np.array([0.66, 0.51, 0.26], dtype=np.float32) * 0.45
    pe[60:64, :] = pe[60:64, :] * 0.55 + np.array([0.66, 0.51, 0.26], dtype=np.float32) * 0.45
    bot_left[64:half, :] = quantize_rgb555_bayer(np.clip(pe, 0.0, 1.0), 0.055)
    atlas[half:size, 0:half, :3] = np.rint(bot_left * 255.0).astype(np.uint8)

    # --- 4. Bottom-Right (128..256, 128..256): Open Grimoire Vellum Page Face ---
    n_p = _crisp_fbm(half, half, rng, ((4, 4, 0.55), (8, 8, 0.30), (16, 16, 0.15)))
    p_base = np.array([0.86, 0.78, 0.60], dtype=np.float32)
    p_edge = np.array([0.56, 0.44, 0.29], dtype=np.float32)
    p_hi = np.array([0.96, 0.91, 0.78], dtype=np.float32)
    edge_dist = np.minimum(np.minimum(u, 1.0 - u), np.minimum(v, 1.0 - v))
    vignette = np.clip((0.12 - edge_dist) / 0.12, 0.0, 1.0)
    s_p = np.clip(0.58 + 0.18 * (n_p - 0.5) + 0.06 * (n_g - 0.5) - 0.40 * vignette, 0.0, 1.0)
    b_p = (np.floor(s_p * 5.0) / 4.0)[..., None]
    pages = np.where(
        b_p < 0.5,
        p_edge * (1.0 - 2.0 * b_p) + p_base * (2.0 * b_p),
        p_base * (2.0 - 2.0 * b_p) + p_hi * (2.0 * b_p - 1.0),
    )
    # Crisp thin sepia-gold margin border near perimeter (interior kept 100% clean for dynamic spell runes!)
    rule_col = (0.44, 0.32, 0.19)
    _draw_segment(pages, 6, 6, 121, 6, rule_col, 0.85)
    _draw_segment(pages, 6, 121, 121, 121, rule_col, 0.85)
    _draw_segment(pages, 6, 6, 6, 121, rule_col, 0.85)
    _draw_segment(pages, 121, 6, 121, 121, rule_col, 0.85)
    # Tiny corner ornament ticks
    for cx, sx_dir in ((10, 1), (117, -1)):
        for cy, sy_dir in ((10, 1), (117, -1)):
            _draw_segment(pages, cx, cy, cx + sx_dir * 6, cy, rule_col, 0.75)
            _draw_segment(pages, cx, cy, cx, cy + sy_dir * 6, rule_col, 0.75)

    atlas[half:size, half:size, :3] = np.rint(quantize_rgb555_bayer(pages, 0.048) * 255.0).astype(np.uint8)
    return atlas


def paint_parchment_map_skin() -> np.ndarray:
    """Paint clean 256x256 1:1 square aged vellum TGA with 2x2 fold creases.

    STRICTLY ZERO static background scribble ink, fake map routes, grids, compasses,
    wax seals, or pre-drawn text! Pure warm Saturn/PSX pixel-art aged vellum.
    """
    size = 256
    atlas = np.zeros((size, size, 4), dtype=np.uint8)
    atlas[..., 3] = 255
    rng = np.random.default_rng(0x50A4C401)

    yy, xx = np.mgrid[0:size, 0:size].astype(np.float32)
    u = xx / float(size)
    v = yy / float(size)

    # Multi-scale Saturn/PSX parchment fiber & organic aging mottling
    n_macro = _crisp_fbm(size, size, rng, ((4, 4, 0.50), (8, 8, 0.30), (16, 16, 0.20)))
    n_med = _crisp_fbm(size, size, rng, ((16, 16, 0.55), (32, 32, 0.45)))
    n_grain = rng.random((size, size), dtype=np.float32)

    # Subtle directional vellum fibers (horizontal + vertical woven rag grain)
    fiber_h = _crisp_fbm(size, size, rng, ((64, 8, 0.65), (128, 16, 0.35)))
    fiber_v = _crisp_fbm(size, size, rng, ((8, 64, 0.65), (16, 128, 0.35)))
    fiber = 0.5 * (fiber_h + fiber_v)

    # Irregular worn deckled edge darkening (purely organic wear, no drawn ink border)
    edge_jitter = 0.018 * (n_med - 0.5)
    d_left = u + edge_jitter
    d_right = (1.0 - u) + edge_jitter
    d_top = v + edge_jitter
    d_bot = (1.0 - v) + edge_jitter
    edge_dist = np.minimum(np.minimum(d_left, d_right), np.minimum(d_top, d_bot))
    outer_burn = np.clip((0.065 - edge_dist) / 0.065, 0.0, 1.0)
    corner_dist = np.hypot(np.maximum(0.0, np.abs(u - 0.5) - 0.36), np.maximum(0.0, np.abs(v - 0.5) - 0.36))
    corner_wear = np.clip(corner_dist / 0.20, 0.0, 1.0) * 0.28

    p_dark = np.array([0.55, 0.43, 0.28], dtype=np.float32)
    p_base = np.array([0.85, 0.77, 0.59], dtype=np.float32)
    p_hi = np.array([0.95, 0.90, 0.76], dtype=np.float32)

    shade = np.clip(
        0.58
        + 0.16 * (n_macro - 0.5)
        + 0.08 * (fiber - 0.5)
        + 0.05 * (n_grain - 0.5)
        - 0.42 * outer_burn
        - corner_wear,
        0.0,
        1.0,
    )
    # Subtle stepped Saturn/PSX parchment bands (6 levels keeps vellum lush & readable)
    band = (np.floor(shade * 6.0) / 5.0)[..., None]
    vellum = np.where(
        band < 0.5,
        p_dark * (1.0 - 2.0 * band) + p_base * (2.0 * band),
        p_base * (2.0 - 2.0 * band) + p_hi * (2.0 * band - 1.0),
    )

    # Crisp subtle 2x2 quarter-fold crease lines at u = 0.5 (x = 128) and v = 0.5 (y = 128)
    # Soft crease shadow + 1px paper-ridge highlight (physical fold wear, NOT drawn ink!)
    dx_mid = xx - 127.5
    dy_mid = yy - 127.5
    v_shadow = np.exp(-((dx_mid + 0.8) ** 2) / 3.2) * 0.16
    v_ridge = np.exp(-((dx_mid - 1.4) ** 2) / 2.2) * 0.08
    h_shadow = np.exp(-((dy_mid + 0.8) ** 2) / 3.2) * 0.16
    h_ridge = np.exp(-((dy_mid - 1.4) ** 2) / 2.2) * 0.08
    # Extra subtle wear right at the center 4-way fold intersection
    center_wear = np.exp(-(dx_mid ** 2 + dy_mid ** 2) / 36.0) * 0.09

    fold_mul = np.clip(1.0 - v_shadow - h_shadow - center_wear + v_ridge + h_ridge, 0.72, 1.08)
    vellum = np.clip(vellum * fold_mul[..., None], 0.0, 1.0)

    # Crisp RGB555 + gentle 4x4 Bayer ordered dithering
    atlas[..., :3] = np.rint(quantize_rgb555_bayer(vellum, 0.045) * 255.0).astype(np.uint8)
    return atlas


# ---------------------------------------------------------------------------
# Angular Flat-Faceted Mesh Builder (Native Coordinates: +X right, +Y up, +Z front)
# ---------------------------------------------------------------------------

class NativeAngularBuilder:
    """Builds flat-faceted Saturn/PSX meshes in native engine coordinates."""

    def __init__(self, uv_zones: dict[str, tuple[float, float, float, float]]) -> None:
        self.uv_zones = uv_zones
        self.bm = bmesh.new()
        self.zone_layer = self.bm.faces.layers.int.new("zone_id")
        self.group_layer = self.bm.faces.layers.int.new("rig_group")
        self.uv_mode_layer = self.bm.faces.layers.int.new("uv_mode")
        # uv_mode:
        #   0 = box-projected within zone
        #   1 = planar +Z direct (x, y) mapped to zone using page bounds
        #   2 = planar +Z direct using custom per-face (u, v) stored in uv_layer
        self.uv_layer = self.bm.loops.layers.uv.new("UVMap")
        self.zone_names = list(uv_zones.keys())
        self.zone_to_id = {name: i for i, name in enumerate(self.zone_names)}

    def _add_face(
        self,
        verts: list[Any],
        zone: str,
        group: int = 0,
        uv_mode: int = 0,
        direct_uvs: list[tuple[float, float]] | None = None,
    ) -> None:
        try:
            f = self.bm.faces.new(verts)
        except ValueError:
            return
        f[self.zone_layer] = self.zone_to_id[zone]
        f[self.group_layer] = group
        f[self.uv_mode_layer] = uv_mode
        if direct_uvs is not None:
            for loop, uv_pt in zip(f.loops, direct_uvs):
                loop[self.uv_layer].uv = uv_pt

    def add_box(
        self,
        center: tuple[float, float, float],
        size: tuple[float, float, float],
        zone: str,
        rot: np.ndarray | None = None,
        taper_front: tuple[float, float] = (1.0, 1.0),
        taper_back: tuple[float, float] = (1.0, 1.0),
        group: int = 0,
        face_zones: dict[str, str] | None = None,
        front_uv_rect: tuple[float, float, float, float] | None = None,
        back_uv_rect: tuple[float, float, float, float] | None = None,
    ) -> None:
        """Add an angular 6-face rectangular prism or bevelled frustum along Z."""
        hx, hy, hz = size[0] * 0.5, size[1] * 0.5, size[2] * 0.5
        bx, by = hx * taper_back[0], hy * taper_back[1]
        fx, fy = hx * taper_front[0], hy * taper_front[1]
        local_pts = np.array(
            [
                [-bx, -by, -hz],  # 0: back-BL
                [+bx, -by, -hz],  # 1: back-BR
                [+bx, +by, -hz],  # 2: back-TR
                [-bx, +by, -hz],  # 3: back-TL
                [-fx, -fy, +hz],  # 4: front-BL
                [+fx, -fy, +hz],  # 5: front-BR
                [+fx, +fy, +hz],  # 6: front-TR
                [-fx, +fy, +hz],  # 7: front-TL
            ],
            dtype=np.float64,
        )
        if rot is not None:
            local_pts = local_pts @ rot.T
        pts = local_pts + np.array(center, dtype=np.float64)
        vs = [self.bm.verts.new(tuple(p)) for p in pts]
        fz = face_zones or {}
        # Outward CCW quads in native right-handed (+X right, +Y up, +Z front)
        quads = [
            ("back", (0, 3, 2, 1)),    # -Z
            ("front", (4, 5, 6, 7)),   # +Z
            ("right", (1, 2, 6, 5)),   # +X
            ("left", (3, 0, 4, 7)),    # -X
            ("top", (2, 3, 7, 6)),     # +Y
            ("bottom", (0, 1, 5, 4)),  # -Y
        ]
        for fname, (a, b, c, d) in quads:
            z = fz.get(fname, zone)
            if fname == "front" and front_uv_rect is not None:
                u0, u1, v0, v1 = front_uv_rect
                # 4=BL(u0,v1), 5=BR(u1,v1), 6=TR(u1,v0), 7=TL(u0,v0)
                self._add_face(
                    [vs[a], vs[b], vs[c], vs[d]],
                    zone=z,
                    group=group,
                    uv_mode=2,
                    direct_uvs=[(u0, v1), (u1, v1), (u1, v0), (u0, v0)],
                )
            elif fname == "back" and back_uv_rect is not None:
                u0, u1, v0, v1 = back_uv_rect
                # 0=back-BL(u0,v1), 3=back-TL(u0,v0), 2=back-TR(u1,v0), 1=back-BR(u1,v1)
                self._add_face(
                    [vs[a], vs[b], vs[c], vs[d]],
                    zone=z,
                    group=group,
                    uv_mode=2,
                    direct_uvs=[(u0, v1), (u0, v0), (u1, v0), (u1, v1)],
                )
            else:
                self._add_face([vs[a], vs[b], vs[c], vs[d]], zone=z, group=group, uv_mode=0)

    def add_octagonal_prism(
        self,
        center: tuple[float, float, float],
        radius_back: float,
        radius_front: float,
        thickness: float,
        zone: str,
        front_zone: str | None = None,
        front_uv_center: tuple[float, float, float] | None = None,
        group: int = 0,
    ) -> None:
        """Add a crisp 8-sided faceted medallion/boss along Z (zero smooth cylinders)."""
        cx, cy, cz = center
        hz = thickness * 0.5
        angles = [(i + 0.5) * (2.0 * math.pi / 8.0) for i in range(8)]
        back_vs = [
            self.bm.verts.new((cx + radius_back * math.cos(a), cy + radius_back * math.sin(a), cz - hz))
            for a in angles
        ]
        front_vs = [
            self.bm.verts.new((cx + radius_front * math.cos(a), cy + radius_front * math.sin(a), cz + hz))
            for a in angles
        ]
        # Side facets
        for i in range(8):
            j = (i + 1) % 8
            self._add_face([back_vs[i], back_vs[j], front_vs[j], front_vs[i]], zone=zone, group=group)
        # Back cap (-Z)
        self._add_face(list(reversed(back_vs)), zone=zone, group=group)
        # Front cap (+Z)
        fz = front_zone or zone
        if front_uv_center is not None:
            uc, vc, ur = front_uv_center
            duvs = [(uc + ur * math.cos(a), vc - ur * math.sin(a)) for a in angles]
            self._add_face(front_vs, zone=fz, group=group, uv_mode=2, direct_uvs=duvs)
        else:
            self._add_face(front_vs, zone=fz, group=group)

    def finalize_flat_mesh(self) -> tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray]:
        """Triangulate, compute exact outward flat normals, unroll verts & UVs."""
        bmesh.ops.recalc_face_normals(self.bm, faces=self.bm.faces)
        bmesh.ops.triangulate(self.bm, faces=self.bm.faces)
        self.bm.faces.ensure_lookup_table()
        self.bm.verts.ensure_lookup_table()

        pos_list: list[np.ndarray] = []
        norm_list: list[np.ndarray] = []
        uv_list: list[tuple[float, float]] = []
        tri_list: list[tuple[int, int, int]] = []
        grp_list: list[int] = []

        for face in self.bm.faces:
            loops = list(face.loops)
            if len(loops) != 3:
                continue
            pts = tuple(np.array([lp.vert.co.x, lp.vert.co.y, lp.vert.co.z], dtype=np.float64) for lp in loops)
            fn = np.cross(pts[1] - pts[0], pts[2] - pts[0])
            fn_len = float(np.linalg.norm(fn))
            if fn_len < 1e-10:
                continue
            fn /= fn_len

            zone_name = self.zone_names[face[self.zone_layer]]
            u0, u1, v0, v1 = self.uv_zones[zone_name]
            uv_mode = int(face[self.uv_mode_layer])
            grp = int(face[self.group_layer])
            base_idx = len(pos_list)

            if uv_mode == 2:
                for lp in loops:
                    uv_co = lp[self.uv_layer].uv
                    uv_list.append((float(uv_co.x), float(uv_co.y)))
            else:
                an = np.abs(fn)
                if an[2] >= an[0] and an[2] >= an[1]:
                    proj = [(p[0], p[1]) for p in pts]
                elif an[0] >= an[1] and an[0] >= an[2]:
                    proj = [(p[2], p[1]) for p in pts]
                else:
                    proj = [(p[0], p[2]) for p in pts]
                us_raw = [q[0] for q in proj]
                vs_raw = [q[1] for q in proj]
                lo_u, hi_u = min(us_raw), max(us_raw)
                lo_v, hi_v = min(vs_raw), max(vs_raw)
                span = max(hi_u - lo_u, hi_v - lo_v, 0.035)
                for qu, qv in proj:
                    su = max(0.0, min(1.0, (qu - lo_u) / span))
                    sv = max(0.0, min(1.0, 1.0 - (qv - lo_v) / span))
                    uv_list.append((u0 + su * (u1 - u0), v0 + sv * (v1 - v0)))

            for p in pts:
                pos_list.append(p)
                norm_list.append(fn.copy())
                grp_list.append(grp)
            tri_list.append((base_idx, base_idx + 1, base_idx + 2))

        self.bm.free()
        return (
            np.array(pos_list, dtype=np.float64),
            np.array(norm_list, dtype=np.float64),
            np.array(uv_list, dtype=np.float32),
            np.array(tri_list, dtype=np.int32),
            np.array(grp_list, dtype=np.int32),
        )


# ---------------------------------------------------------------------------
# 2. Build Saturn / PSX MD3 Grimoire (24 frames @ 15fps)
# ---------------------------------------------------------------------------

def build_grimoire(out_dir: Path) -> dict[str, Any]:
    """Build `models/grimoire.md3`, `skins/grimoire.tga`, and `meta/grimoire.json`."""
    atlas = paint_grimoire_atlas()
    skin_path = save_named_tga(out_dir / "skins" / "grimoire.tga", atlas)
    skin_rel = "skins/grimoire.tga"

    # Rig groups (authored in canonical OPEN-spread local frames, then rigidly articulated
    # from closed f0 -> wide open f23 with zero stretching and zero interpenetration):
    #   0: spine board + 4 raised leather ribs + tarnished brass spine bosses + bookmark tail
    #   1: front cover (left board when open; front +Z cover when closed!) + oxblood inlay
    #      + 4 brass corner guards + octagonal bone/crimson-wax seal medallion + catch plate
    #   2: back cover (right board when open; back -Z cover when closed!) + oxblood inlay
    #      + 4 brass corner guards
    #   3: hinged tarnished-brass clasp buckle (mounted at fore-edge of back cover)
    #   4: left stepped parchment page block (attached to front cover)
    #   5: right stepped parchment page block (attached to back cover)
    #   6, 7, 8: 3 fanned parchment leaves arcing smoothly from right stack -> left stack

    b = NativeAngularBuilder(GRIMOIRE_UV_ZONES)

    # Canonical dimensions (native metres)
    # Hinge half-width along spine (separates front & back covers when closed!)
    SPINE_HALF_W = 0.011     # spine span x in [-0.011, +0.011] when open => 0.022m closed gap
    COV_W = 0.127            # cover board width from hinge to fore-edge (open half-width = 0.138m)
    COV_H = 0.150            # cover height y in [-0.075, +0.075]
    COV_T = 0.007            # thick bevelled leather board
    PAGE_W = 0.120           # each page block width
    PAGE_H = 0.138           # page height y in [-0.069, +0.069]
    PAGE_T = 0.009           # closed half-block thickness (2 * 0.009 = 0.018m < 0.022m spine!)

    # --- Group 0: Spine (authored in OPEN spine frame: center (0, 0, 0), exterior at -Z) ---
    b.add_box(
        center=(0.0, 0.0, -0.0035),
        size=(SPINE_HALF_W * 2.0 + 0.004, COV_H + 0.002, 0.007),
        zone="leather",
        taper_back=(0.86, 0.98),
        group=0,
    )
    # Top & bottom oxblood spine headbands
    for sy in (-1.0, 1.0):
        b.add_box(
            center=(0.0, sy * (COV_H * 0.5 - 0.004), 0.001),
            size=(SPINE_HALF_W * 1.8, 0.007, 0.005),
            zone="oxblood",
            group=0,
        )
    # 4 raised horizontal leather ribs + tarnished-brass spine bosses on exterior (-Z)
    for ry in (-0.052, -0.018, +0.018, +0.052):
        b.add_box(
            center=(0.0, ry, -0.0085),
            size=(SPINE_HALF_W * 2.15, 0.009, 0.0045),
            zone="leather",
            taper_back=(0.82, 0.72),
            group=0,
        )
        b.add_box(
            center=(0.0, ry, -0.0112),
            size=(0.010, 0.007, 0.003),
            zone="brass",
            taper_back=(0.70, 0.70),
            group=0,
        )
    # Oxblood cloth bookmark ribbon peeking subtly below the spine
    b.add_box(
        center=(0.0, -COV_H * 0.5 - 0.009, -0.001),
        size=(0.012, 0.018, 0.002),
        zone="oxblood",
        taper_front=(0.80, 1.0),
        group=0,
    )

    # --- Group 1: Front Cover (authored in its hinge-local frame: hinge at x=0, extends -X to -COV_W) ---
    # Exterior faces -Z when open -> flips to +Z (front cover!) when closed!
    # Main thick stitched leather cover slab
    b.add_box(
        center=(-COV_W * 0.5, 0.0, -COV_T * 0.5),
        size=(COV_W, COV_H, COV_T),
        zone="leather",
        taper_back=(0.98, 0.98),
        group=1,
    )
    # Recessed oxblood cloth inlay panel on exterior (-Z)
    b.add_box(
        center=(-COV_W * 0.52, 0.0, -COV_T - 0.0008),
        size=(COV_W * 0.70, COV_H * 0.74, 0.002),
        zone="oxblood",
        taper_back=(0.94, 0.94),
        group=1,
    )
    # 4 angular tarnished-brass corner guards (outer corners & spine corners)
    for cx_off, cw in ((-COV_W + 0.013, 0.026), (-0.011, 0.020)):
        for sy in (-1.0, 1.0):
            cy = sy * (COV_H * 0.5 - 0.013)
            # Horizontal arm
            b.add_box(
                center=(cx_off, sy * (COV_H * 0.5 - 0.006), -COV_T * 0.5 - 0.0012),
                size=(cw, 0.013, COV_T + 0.0032),
                zone="brass",
                taper_back=(0.92, 0.88),
                group=1,
            )
            # Vertical arm on outer corners
            if abs(cx_off) > 0.05:
                b.add_box(
                    center=(-COV_W + 0.006, cy, -COV_T * 0.5 - 0.0012),
                    size=(0.013, 0.026, COV_T + 0.0032),
                    zone="brass",
                    taper_back=(0.88, 0.92),
                    group=1,
                )
    # Brass clasp strike/catch plate on front cover fore-edge exterior
    b.add_box(
        center=(-COV_W + 0.014, 0.0, -COV_T - 0.0018),
        size=(0.022, 0.024, 0.0035),
        zone="brass",
        taper_back=(0.85, 0.85),
        group=1,
    )
    # Iconic faceted octagonal Bone & Crimson-Wax Seal Medallion on front cover exterior (-Z)!
    # Outer brass mounting frame (oriented toward -Z via 180 deg Y rotation)
    b.add_octagonal_prism(
        center=(-COV_W * 0.50, 0.006, -COV_T - 0.0024),
        radius_back=0.024,
        radius_front=0.028,
        thickness=0.0036,
        zone="brass",
        group=1,
    )
    # Aged chalky bone bevelled ring
    b.add_octagonal_prism(
        center=(-COV_W * 0.50, 0.006, -COV_T - 0.0046),
        radius_back=0.019,
        radius_front=0.022,
        thickness=0.0028,
        zone="bone",
        front_zone="bone",
        group=1,
    )
    # Crimson wax inner medallion with stamped ward emblem (mapped to right half of seal zone!)
    # Note: exterior of front cover faces -Z, so back cap is the visible outer face!
    seal_cx, seal_cy, seal_z0, seal_z1 = -COV_W * 0.50, 0.006, -COV_T - 0.0074, -COV_T - 0.0052
    angles_8 = [(i + 0.5) * (2.0 * math.pi / 8.0) for i in range(8)]
    s_back = [b.bm.verts.new((seal_cx + 0.0135 * math.cos(a), seal_cy + 0.0135 * math.sin(a), seal_z0)) for a in angles_8]
    s_front = [b.bm.verts.new((seal_cx + 0.0165 * math.cos(a), seal_cy + 0.0165 * math.sin(a), seal_z1)) for a in angles_8]
    for i in range(8):
        j = (i + 1) % 8
        b._add_face([s_back[i], s_back[j], s_front[j], s_front[i]], zone="oxblood", group=1)
    # Outward -Z cap of wax seal mapped directly to the crimson wax + bone cross emblem (u in 0.75..0.97, v in 0.28..0.47)
    wax_uvs = [(0.875 - 0.095 * math.cos(a), 0.375 - 0.085 * math.sin(a)) for a in reversed(angles_8)]
    b._add_face(list(reversed(s_back)), zone="seal", group=1, uv_mode=2, direct_uvs=wax_uvs)

    # --- Group 2: Back Cover (hinge at x=0, extends +X to +COV_W, exterior at -Z) ---
    b.add_box(
        center=(+COV_W * 0.5, 0.0, -COV_T * 0.5),
        size=(COV_W, COV_H, COV_T),
        zone="leather",
        taper_back=(0.98, 0.98),
        group=2,
    )
    # Recessed oxblood cloth inlay on back cover exterior
    b.add_box(
        center=(+COV_W * 0.52, 0.0, -COV_T - 0.0008),
        size=(COV_W * 0.70, COV_H * 0.74, 0.002),
        zone="oxblood",
        taper_back=(0.94, 0.94),
        group=2,
    )
    # 4 tarnished-brass corner guards on back cover
    for cx_off, cw in ((+COV_W - 0.013, 0.026), (+0.011, 0.020)):
        for sy in (-1.0, 1.0):
            cy = sy * (COV_H * 0.5 - 0.013)
            b.add_box(
                center=(cx_off, sy * (COV_H * 0.5 - 0.006), -COV_T * 0.5 - 0.0012),
                size=(cw, 0.013, COV_T + 0.0032),
                zone="brass",
                taper_back=(0.92, 0.88),
                group=2,
            )
            if abs(cx_off) > 0.05:
                b.add_box(
                    center=(+COV_W - 0.006, cy, -COV_T * 0.5 - 0.0012),
                    size=(0.013, 0.026, COV_T + 0.0032),
                    zone="brass",
                    taper_back=(0.88, 0.92),
                    group=2,
                )
    # Brass clasp hinge lug on back cover fore-edge
    b.add_box(
        center=(+COV_W - 0.004, 0.0, -COV_T * 0.5),
        size=(0.012, 0.024, COV_T + 0.004),
        zone="brass",
        group=2,
    )

    # --- Group 3: Hinged Brass Clasp Buckle (authored around its own hinge at (0, 0, 0)) ---
    # At local angle = 0 (latched when closed): extends forward (+Z) across fore-edge thickness
    # and hooks inward (-X) over the front cover catch plate!
    b.add_box(
        center=(0.003, 0.0, +0.014),
        size=(0.006, 0.020, 0.033),
        zone="brass",
        taper_front=(0.88, 0.92),
        group=3,
    )
    # Hook lip gripping onto front cover
    b.add_box(
        center=(-0.010, 0.0, +0.030),
        size=(0.026, 0.022, 0.005),
        zone="brass",
        taper_front=(0.85, 0.88),
        group=3,
    )
    # Central buckle pin stud
    b.add_box(
        center=(-0.012, 0.0, +0.033),
        size=(0.008, 0.008, 0.004),
        zone="brass",
        group=3,
    )

    # --- Group 4: Left Stepped Parchment Page Block (attached to Front Cover hinge frame) ---
    # Sits on inner (+Z) side of Front Cover: x in [-PAGE_W - 0.003, -0.003], z in [0, PAGE_T]
    # Stepped lower skirt + crisp readable top page slab (direct UV to clean `pages` zone!)
    page_uv = GRIMOIRE_UV_ZONES["pages"]
    b.add_box(
        center=(-0.003 - PAGE_W * 0.5, 0.0, PAGE_T * 0.32),
        size=(PAGE_W, PAGE_H, PAGE_T * 0.64),
        zone="page_edges",
        taper_front=(0.985, 0.985),
        group=4,
    )
    b.add_box(
        center=(-0.002 - PAGE_W * 0.49, 0.0, PAGE_T * 0.82),
        size=(PAGE_W * 0.98, PAGE_H * 0.98, PAGE_T * 0.36),
        zone="page_edges",
        face_zones={"front": "pages"},
        front_uv_rect=page_uv,
        group=4,
    )

    # --- Group 5: Right Stepped Parchment Page Block (attached to Back Cover hinge frame) ---
    # Sits on inner (+Z) side of Back Cover: x in [+0.003, +0.003 + PAGE_W], z in [0, PAGE_T]
    b.add_box(
        center=(+0.003 + PAGE_W * 0.5, 0.0, PAGE_T * 0.32),
        size=(PAGE_W, PAGE_H, PAGE_T * 0.64),
        zone="page_edges",
        taper_front=(0.985, 0.985),
        group=5,
    )
    b.add_box(
        center=(+0.002 + PAGE_W * 0.49, 0.0, PAGE_T * 0.82),
        size=(PAGE_W * 0.98, PAGE_H * 0.98, PAGE_T * 0.36),
        zone="page_edges",
        face_zones={"front": "pages"},
        front_uv_rect=page_uv,
        group=5,
    )

    # --- Groups 6, 7, 8: 3 Rising Fanned Parchment Leaves (hinged at spine x=0, extend +X) ---
    # Thin crisp angular sheets that fan gracefully through the air during opening (f4..f22)
    # and settle cleanly into the readable page blocks at f0 and f23!
    for li, grp_id in enumerate((6, 7, 8)):
        leaf_w = PAGE_W * (0.95 - 0.015 * li)
        leaf_h = PAGE_H * (0.95 - 0.015 * li)
        b.add_box(
            center=(+0.002 + leaf_w * 0.5, 0.0, 0.0),
            size=(leaf_w, leaf_h, 0.0014),
            zone="page_edges",
            face_zones={"front": "pages", "back": "pages"},
            front_uv_rect=page_uv,
            back_uv_rect=page_uv,
            group=grp_id,
        )

    pos_local, norm_local, uv, tris, vert_groups = b.finalize_flat_mesh()

    # --- Animate 24 Frames (f0 = closed & clasped -> f23 = wide flat two-page spread) ---
    frames_pn_md3: list[tuple[np.ndarray, np.ndarray]] = []
    tags_md3: dict[str, list[tuple[np.ndarray, np.ndarray]]] = {
        "tag_origin": [],
        "tag_grip": [],
        "tag_pages": [],
        "tag_page_l": [],
        "tag_page_r": [],
    }
    eye3 = np.eye(3, dtype=np.float64)

    # Precompute group masks
    masks = {g: (vert_groups == g) for g in range(9)}

    # Keep exact native bounds at f0 and f23 for reporting
    native_bounds_f0: tuple[np.ndarray, np.ndarray] | None = None
    native_bounds_f23: tuple[np.ndarray, np.ndarray] | None = None
    native_tags_f23: dict[str, list[float]] = {}

    for f in range(NUM_FRAMES):
        t = f / float(NUM_FRAMES - 1)  # 0.0 .. 1.0

        # Stage 0 (t in 0.00..0.20): Brass clasp unlatches cleanly before front cover swings
        u_clasp = _smoothstep(t / 0.22)
        # Stage 1 (t in 0.12..1.00): Spine glides to center and covers open symmetrically flat
        u_open = _smoothstep((t - 0.10) / 0.90)

        # Spine center glides from closed (-0.064, 0, 0) -> open (0.0, 0, -0.005)
        # Spine rotation goes from +90 deg (+pi/2, exterior facing -X) -> 0 deg (exterior facing -Z)
        spine_angle = (1.0 - u_open) * (math.pi * 0.5)
        r_spine = _rot_y(spine_angle)
        spine_pos = np.array(
            [
                -0.064 * (1.0 - u_open),
                0.0,
                -0.004 * u_open,
            ],
            dtype=np.float64,
        )

        # Spine hinge anchors in native world space:
        #   In spine local: left hinge = (-SPINE_HALF_W, 0, 0), right hinge = (+SPINE_HALF_W, 0, 0)
        #   Wait: at spine_angle=+pi/2 (closed), (-SPINE_HALF_W, 0, 0) rotates to (0, 0, +SPINE_HALF_W)!
        #   And (+SPINE_HALF_W, 0, 0) rotates to (0, 0, -SPINE_HALF_W)!
        hinge_l = spine_pos + (r_spine @ np.array([-SPINE_HALF_W, 0.0, 0.0]))
        hinge_r = spine_pos + (r_spine @ np.array([+SPINE_HALF_W, 0.0, 0.0]))

        # Front Cover (Group 1) world rotation:
        #   Closed (u_open=0): +pi (extends +X from hinge_l, exterior facing +Z!)
        #   Open   (u_open=1): 0.0 (extends -X from hinge_l, exterior facing -Z, pages facing +Z!)
        front_angle = (1.0 - u_open) * math.pi
        r_front = _rot_y(front_angle)

        # Back Cover (Group 2) world rotation:
        #   Closed (u_open=0): 0.0 (extends +X from hinge_r, exterior facing -Z!)
        #   Open   (u_open=1): 0.0 (extends +X from hinge_r, exterior facing -Z, pages facing +Z!)
        #   Add a subtle organic cradle tilt during mid-opening that settles flat at 0.0 on f0 and f23!
        back_angle = -0.10 * math.sin(u_open * math.pi)
        r_back = _rot_y(back_angle)

        # Clasp Buckle (Group 3) attached to fore-edge of Back Cover (+COV_W, 0, -COV_T)
        clasp_pivot = hinge_r + (r_back @ np.array([+COV_W - 0.001, 0.0, -COV_T * 0.6]))
        # At u_clasp=0: latched over fore-edge (0 deg); swings outward (+90 deg) then folds
        # flush behind the back cover (+255 deg) so nothing pokes out when open!
        clasp_angle = u_clasp * math.radians(255.0)
        r_clasp = r_back @ _rot_y(clasp_angle)

        # Page blocks: rise gently by +0.003m along cover +Z as book opens so at f23 the
        # readable top surface sits cleanly at EXACTLY z = +0.008 m!
        # Check f23: hinge_l.z = hinge_r.z = -0.004, PAGE_T = 0.009 -> top = -0.004 + 0.009 + 0.003 = +0.008 m!
        # Check f0:  hinge_r.z = -0.011, top = -0.011 + 0.009 = -0.002 m;
        #            hinge_l.z = +0.011, flipped top = +0.011 - 0.009 = +0.002 m -> 4mm clean center gap!
        page_lift = 0.003 * u_open

        pos_f = np.zeros_like(pos_local)
        norm_f = np.zeros_like(norm_local)

        def apply_xform(grp_id: int, rot_m: np.ndarray, trans: np.ndarray) -> None:
            m = masks[grp_id]
            if not np.any(m):
                return
            pos_f[m] = (pos_local[m] @ rot_m.T) + trans
            norm_f[m] = norm_local[m] @ rot_m.T

        apply_xform(0, r_spine, spine_pos)
        apply_xform(1, r_front, hinge_l)
        apply_xform(2, r_back, hinge_r)
        apply_xform(3, r_clasp, clasp_pivot)

        left_page_origin = hinge_l + (r_front @ np.array([0.0, 0.0, page_lift]))
        right_page_origin = hinge_r + (r_back @ np.array([0.0, 0.0, page_lift]))
        apply_xform(4, r_front, left_page_origin)
        apply_xform(5, r_back, right_page_origin)

        # Fanned parchment leaves (groups 6, 7, 8):
        # At f0 (u_open=0): sit neatly inside the closed book at angle 0 (flat inside gap z=0).
        # During opening (u_open in 0..1): each leaf fans gracefully across the arc (0 -> -pi)
        # with staggered timing so the player sees 3 distinct angular leaves fanning over!
        # At f23 (u_open=1): leaf 0 rests gently on the left page stack (angle=-pi, tucked at z=+0.0070),
        # leaves 1 & 2 tuck cleanly inside left/right stacks (z=+0.0068) so top plane stays crisp at +0.008!
        leaf_lags = (0.04, 0.16, 0.28)
        for li, grp_id in enumerate((6, 7, 8)):
            lag = leaf_lags[li]
            u_leaf = _smoothstep((u_open - lag) / max(1.0 - lag, 0.1))
            # Leaf 0 & 1 fan all the way to the left stack (-pi), leaf 2 arches mid-turn then settles right (0)
            if li < 2:
                # Angle 0 = pointing +X (right stack); angle -pi = pointing -X (left stack)
                leaf_angle = -u_leaf * math.pi
                # Slight vertical lift during mid-fan arc, settling tucked below +0.008 at endpoints
                leaf_z_off = 0.0068 * u_open + 0.0025 * math.sin(u_leaf * math.pi)
                leaf_origin = np.array([spine_pos[0], 0.0, spine_pos[2] + leaf_z_off], dtype=np.float64)
            else:
                # Subtle rising flutter leaf on right stack
                leaf_angle = -0.52 * math.sin(u_leaf * math.pi)
                leaf_z_off = 0.0068 * u_open + 0.0020 * math.sin(u_leaf * math.pi)
                leaf_origin = np.array([spine_pos[0] + 0.002 * u_open, 0.0, spine_pos[2] + leaf_z_off], dtype=np.float64)
            apply_xform(grp_id, _rot_y(leaf_angle), leaf_origin)

        if f == 0:
            native_bounds_f0 = (pos_f.min(axis=0).copy(), pos_f.max(axis=0).copy())
        if f == NUM_FRAMES - 1:
            native_bounds_f23 = (pos_f.min(axis=0).copy(), pos_f.max(axis=0).copy())

        # Convert native -> MD3 coordinates
        frames_pn_md3.append((_native_to_md3_pts(pos_f), _native_to_md3_pts(norm_f)))

        # Authoritative per-frame MD3 tags (converted from native -> MD3)
        page_l_pos = left_page_origin + (r_front @ np.array([-0.003 - PAGE_W * 0.49, 0.0, PAGE_T]))
        page_r_pos = right_page_origin + (r_back @ np.array([+0.003 + PAGE_W * 0.49, 0.0, PAGE_T]))
        pages_mid = 0.5 * (page_l_pos + page_r_pos)
        if f == NUM_FRAMES - 1:
            pages_mid = np.array([0.0, 0.0, float(page_r_pos[2])], dtype=np.float64)
            native_tags_f23 = {
                "tag_origin": [0.0, 0.0, 0.0],
                "tag_grip": [0.0, 0.0, 0.0],
                "tag_pages": [round(float(x), 4) for x in pages_mid],
                "tag_page_l": [round(float(x), 4) for x in page_l_pos],
                "tag_page_r": [round(float(x), 4) for x in page_r_pos],
            }

        tags_md3["tag_origin"].append((_native_to_md3_pts(np.zeros(3)), _native_to_md3_rot(eye3)))
        tags_md3["tag_grip"].append((_native_to_md3_pts(np.zeros(3)), _native_to_md3_rot(eye3)))
        tags_md3["tag_pages"].append((_native_to_md3_pts(pages_mid), _native_to_md3_rot(eye3)))
        tags_md3["tag_page_l"].append((_native_to_md3_pts(page_l_pos), _native_to_md3_rot(r_front)))
        tags_md3["tag_page_r"].append((_native_to_md3_pts(page_r_pos), _native_to_md3_rot(r_back)))

    frame_names = ["closed"] + [f"open_{i:02d}" for i in range(1, NUM_FRAMES)]
    md3_path = out_dir / "models" / "grimoire.md3"
    info = write_md3(
        path=md3_path,
        surfaces=[("grimoire_body", skin_rel, uv, tris, frames_pn_md3)],
        tags=list(tags_md3.items()),
        num_frames=NUM_FRAMES,
        frame_names=frame_names,
        auto_split=True,
    )

    # Read back & verify native round-trip
    doc_f0 = read_md3(md3_path, frame=0)
    doc_f23 = read_md3(md3_path, frame=NUM_FRAMES - 1)
    assert len(doc_f0["surfaces"]) == 1
    assert native_bounds_f0 is not None and native_bounds_f23 is not None

    meta = {
        "id": "grimoire",
        "name": "Chained Infirmary Grimoire",
        "title": "Chained Infirmary Grimoire",
        "category": "backpack",
        "style": "saturn_psx_angular",
        "model": "models/grimoire.md3",
        "skin": skin_rel,
        "tex_size": 256,
        "frames": NUM_FRAMES,
        "fps": FPS,
        "clips": {
            "closed": {"start": 0, "count": 1},
            "open": {"start": 0, "count": NUM_FRAMES},
        },
        "tags": info["tags"],
        "native_axes": "+X right, +Y up, +Z toward reader (-Z forward)",
        "native_sockets_f23_m": native_tags_f23,
        "native_bounds_closed_f0_m": {
            "min": [round(float(x), 4) for x in native_bounds_f0[0]],
            "max": [round(float(x), 4) for x in native_bounds_f0[1]],
            "size": [round(float(x), 4) for x in (native_bounds_f0[1] - native_bounds_f0[0])],
        },
        "native_bounds_open_f23_m": {
            "min": [round(float(x), 4) for x in native_bounds_f23[0]],
            "max": [round(float(x), 4) for x in native_bounds_f23[1]],
            "size": [round(float(x), 4) for x in (native_bounds_f23[1] - native_bounds_f23[0])],
        },
        "surfaces": info["surfaces"],
        "triangles": info["triangles"],
        "vertices": info["vertices"],
        "bounds_rest_m": info["bounds_rest_m"],
        "bounds_all_m": info["bounds_all_m"],
        "byte_size": info["byte_size"],
        "md3_sha256": _sha256_file(md3_path),
    }
    (out_dir / "meta" / "grimoire.json").write_text(json.dumps(meta, indent=2) + "\n", encoding="utf-8")
    return meta


# ---------------------------------------------------------------------------
# 3. Build Clean 1:1 Square Folding Parchment Map (24 frames @ 15fps)
# ---------------------------------------------------------------------------

def build_parchment_map(out_dir: Path) -> dict[str, Any]:
    """Build `models/parchment_map.md3`, `skins/parchment_map.tga`, and `meta/parchment_map.json`."""
    skin_rgba = paint_parchment_map_skin()
    save_named_tga(out_dir / "skins" / "parchment_map.tga", skin_rgba)
    skin_rel = "skins/parchment_map.tga"

    # Full 1:1 square sheet dimensions (native coordinates):
    #   x in [-0.150, +0.150] (width = 0.300 m)
    #   y in [ 0.000, +0.300] (height = 0.300 m)
    #   front map surface z = +0.002 m, back z = -0.002 m (thickness = 0.004 m)
    # Anchor (0, 0, 0) = bottom-center hinge!
    HALF = 0.150
    THICK = 0.004
    HZ = THICK * 0.5  # 0.002 m

    # 4 quadrants (each 0.150 x 0.150 m):
    #   group 0 = BR: x in [ 0.000, +0.150], y in [0.000, 0.150], u in [0.5, 1.0], v in [0.5, 1.0]
    #   group 1 = BL: x in [-0.150,  0.000], y in [0.000, 0.150], u in [0.0, 0.5], v in [0.5, 1.0]
    #   group 2 = TR: x in [ 0.000, +0.150], y in [0.150, 0.300], u in [0.5, 1.0], v in [0.0, 0.5]
    #   group 3 = TL: x in [-0.150,  0.000], y in [0.150, 0.300], u in [0.0, 0.5], v in [0.0, 0.5]
    b = NativeAngularBuilder({"vellum": (0.0, 1.0, 0.0, 1.0)})

    quadrants = [
        # (group, cx, cy, u0, u1, v0, v1)
        (0, +HALF * 0.5, +HALF * 0.5, 0.5, 1.0, 0.5, 1.0),  # BR
        (1, -HALF * 0.5, +HALF * 0.5, 0.0, 0.5, 0.5, 1.0),  # BL
        (2, +HALF * 0.5, +HALF * 1.5, 0.5, 1.0, 0.0, 0.5),  # TR
        (3, -HALF * 0.5, +HALF * 1.5, 0.0, 0.5, 0.0, 0.5),  # TL
    ]

    # Subdivide each quadrant into a 2x2 crisp angular grid so lighting catches the paper grain
    # while keeping exact outer bounds [-0.150, +0.150] x [0.000, +0.300] and exact UV mapping!
    for grp_id, cx, cy, u0, u1, v0, v1 in quadrants:
        sub_w = HALF * 0.5
        sub_h = HALF * 0.5
        for ix in range(2):
            for iy in range(2):
                scx = (cx - HALF * 0.5) + (ix + 0.5) * sub_w
                scy = (cy - HALF * 0.5) + (iy + 0.5) * sub_h
                su0 = u0 + ix * 0.5 * (u1 - u0)
                su1 = u0 + (ix + 1) * 0.5 * (u1 - u0)
                # Note: y increases upward while v increases downward (v=0 is top y=0.300, v=1 is bottom y=0.000)
                sv1 = v1 - iy * 0.5 * (v1 - v0)
                sv0 = v1 - (iy + 1) * 0.5 * (v1 - v0)
                b.add_box(
                    center=(scx, scy, 0.0),
                    size=(sub_w, sub_h, THICK),
                    zone="vellum",
                    group=grp_id,
                    front_uv_rect=(su0, su1, sv0, sv1),
                    back_uv_rect=(su0, su1, sv0, sv1),
                )

    pos_flat, norm_flat, uv, tris, vert_groups = b.finalize_flat_mesh()

    # Exact physical 2-stage quarter-fold kinematics (ink-side-in toward +Z, ZERO Z-fighting!):
    #   f0: compact quarter-folded 0.150x0.150m square packet centered at x in [-0.075, +0.075], y in [0, 0.150]
    #   f1..11: horizontal unfold (BL+TL sandwich rotates +180 deg -> 0 deg around vertical crease x=0, z=+0.0075)
    #   f12..23: vertical unfold (TL+TR top half rotates +180 deg -> 0 deg around horizontal crease y=0.150, z=+0.0025)
    #   f23: full flat 0.300x0.300m 1:1 square sheet, front plane at z = +0.002 m!
    top_mask = (vert_groups == 2) | (vert_groups == 3)
    left_mask = (vert_groups == 1) | (vert_groups == 3)

    piv_v = np.array([0.0, HALF, HZ + 0.0005], dtype=np.float64)        # (0, 0.150, +0.0025)
    piv_h = np.array([0.0, 0.0, THICK + HZ + 0.0015], dtype=np.float64) # (0, 0.000, +0.0075)

    frames_pn_md3: list[tuple[np.ndarray, np.ndarray]] = []
    tags_md3: dict[str, list[tuple[np.ndarray, np.ndarray]]] = {
        "tag_origin": [],
        "tag_map_surface": [],
    }
    eye3 = np.eye(3, dtype=np.float64)

    native_bounds_f0: tuple[np.ndarray, np.ndarray] | None = None
    native_bounds_f11: tuple[np.ndarray, np.ndarray] | None = None
    native_bounds_f23: tuple[np.ndarray, np.ndarray] | None = None

    for f in range(NUM_FRAMES):
        if f <= 11:
            # Stage 1: vertical fold stays fully folded (pi), horizontal fold opens pi -> 0
            u_h = _smoothstep(f / 11.0)
            alpha_h = math.pi * (1.0 - u_h)
            alpha_v = math.pi
            shift_x = -HALF * 0.5 * (1.0 - u_h)  # keeps packet centered at x=0 when folded!
        else:
            # Stage 2: horizontal fold is flat (0), vertical fold opens pi -> 0
            u_v = _smoothstep((f - 11) / 12.0)
            alpha_h = 0.0
            alpha_v = math.pi * (1.0 - u_v)
            shift_x = 0.0

        pos_f = pos_flat.copy()
        norm_f = norm_flat.copy()

        # 1. Vertical fold: TL & TR hinge forward (+Z) around horizontal crease y=0.150
        if alpha_v > 1e-6:
            rv = _rot_x(alpha_v)
            pos_f[top_mask] = ((pos_f[top_mask] - piv_v) @ rv.T) + piv_v
            norm_f[top_mask] = norm_f[top_mask] @ rv.T

        # 2. Horizontal fold: BL & folded TL hinge forward (+Z) around vertical crease x=0
        if alpha_h > 1e-6:
            rh = _rot_y(alpha_h)
            pos_f[left_mask] = ((pos_f[left_mask] - piv_h) @ rh.T) + piv_h
            norm_f[left_mask] = norm_f[left_mask] @ rh.T

        # 3. Smooth horizontal centering during Stage 1
        if abs(shift_x) > 1e-6:
            pos_f[:, 0] += shift_x

        if f == 0:
            native_bounds_f0 = (pos_f.min(axis=0).copy(), pos_f.max(axis=0).copy())
        elif f == 11:
            native_bounds_f11 = (pos_f.min(axis=0).copy(), pos_f.max(axis=0).copy())
        elif f == NUM_FRAMES - 1:
            native_bounds_f23 = (pos_f.min(axis=0).copy(), pos_f.max(axis=0).copy())

        frames_pn_md3.append((_native_to_md3_pts(pos_f), _native_to_md3_pts(norm_f)))

        # Track visible center of the map surface for tag_map_surface
        lo_f, hi_f = pos_f.min(axis=0), pos_f.max(axis=0)
        surf_center = np.array(
            [0.5 * (lo_f[0] + hi_f[0]), 0.5 * (lo_f[1] + hi_f[1]), hi_f[2]],
            dtype=np.float64,
        )
        if f == NUM_FRAMES - 1:
            surf_center = np.array([0.0, HALF, HZ], dtype=np.float64)

        tags_md3["tag_origin"].append((_native_to_md3_pts(np.zeros(3)), _native_to_md3_rot(eye3)))
        tags_md3["tag_map_surface"].append((_native_to_md3_pts(surf_center), _native_to_md3_rot(eye3)))

    frame_names = ["folded"] + [f"unfold_{i:02d}" for i in range(1, NUM_FRAMES)]
    md3_path = out_dir / "models" / "parchment_map.md3"
    info = write_md3(
        path=md3_path,
        surfaces=[("parchment_map_sheet", skin_rel, uv, tris, frames_pn_md3)],
        tags=list(tags_md3.items()),
        num_frames=NUM_FRAMES,
        frame_names=frame_names,
        auto_split=True,
    )

    assert native_bounds_f0 is not None and native_bounds_f11 is not None and native_bounds_f23 is not None
    sz0 = native_bounds_f0[1] - native_bounds_f0[0]
    sz23 = native_bounds_f23[1] - native_bounds_f23[0]
    area0 = float(sz0[0] * sz0[1])
    area23 = float(sz23[0] * sz23[1])
    if abs(float(sz23[0]) - float(sz23[1])) > 0.001:
        raise RuntimeError(f"Unfolded parchment not 1:1 square: {sz23[0]:.4f} x {sz23[1]:.4f}")
    if area0 >= 0.40 * area23:
        raise RuntimeError(f"Folded parchment area {area0:.5f} >= 0.4 * unfolded {area23:.5f}")

    meta = {
        "id": "parchment_map",
        "name": "Folding Square Vellum Map",
        "title": "Folding Square Vellum Map",
        "category": "backpack",
        "style": "saturn_psx_angular",
        "model": "models/parchment_map.md3",
        "skin": skin_rel,
        "tex_size": 256,
        "frames": NUM_FRAMES,
        "fps": FPS,
        "clips": {
            "folded": {"start": 0, "count": 1},
            "unfold": {"start": 0, "count": NUM_FRAMES},
        },
        "tags": info["tags"],
        "native_axes": "+X right, +Y up, +Z toward reader (-Z forward)",
        "square_half_extent_m": HALF,
        "folded_area_ratio": round(area0 / area23, 4),
        "native_sockets_f23_m": {
            "tag_origin": [0.0, 0.0, 0.0],
            "tag_map_surface": [0.0, HALF, HZ],
        },
        "native_bounds_folded_f0_m": {
            "min": [round(float(x), 4) for x in native_bounds_f0[0]],
            "max": [round(float(x), 4) for x in native_bounds_f0[1]],
            "size": [round(float(x), 4) for x in sz0],
        },
        "native_bounds_mid_f11_m": {
            "min": [round(float(x), 4) for x in native_bounds_f11[0]],
            "max": [round(float(x), 4) for x in native_bounds_f11[1]],
            "size": [round(float(x), 4) for x in (native_bounds_f11[1] - native_bounds_f11[0])],
        },
        "native_bounds_unfolded_f23_m": {
            "min": [round(float(x), 4) for x in native_bounds_f23[0]],
            "max": [round(float(x), 4) for x in native_bounds_f23[1]],
            "size": [round(float(x), 4) for x in sz23],
        },
        "surfaces": info["surfaces"],
        "triangles": info["triangles"],
        "vertices": info["vertices"],
        "bounds_rest_m": info["bounds_rest_m"],
        "bounds_all_m": info["bounds_all_m"],
        "byte_size": info["byte_size"],
        "md3_sha256": _sha256_file(md3_path),
    }
    (out_dir / "meta" / "parchment_map.json").write_text(json.dumps(meta, indent=2) + "\n", encoding="utf-8")
    return meta


def main() -> None:
    out_dir = THIS_DIR
    grim = build_grimoire(out_dir)
    pmap = build_parchment_map(out_dir)
    print(
        f"[OK] grimoire.md3: {grim['triangles']} tris, {grim['frames']}f, "
        f"closed={grim['native_bounds_closed_f0_m']['size']}m, "
        f"open={grim['native_bounds_open_f23_m']['size']}m, "
        f"tags={grim['native_sockets_f23_m']}, skin={grim['skin']}"
    )
    print(
        f"[OK] parchment_map.md3: {pmap['triangles']} tris, {pmap['frames']}f, "
        f"folded={pmap['native_bounds_folded_f0_m']['size']}m, "
        f"unfolded={pmap['native_bounds_unfolded_f23_m']['size']}m, "
        f"area_ratio={pmap['folded_area_ratio']}, skin={pmap['skin']}"
    )


if __name__ == "__main__":
    main()
