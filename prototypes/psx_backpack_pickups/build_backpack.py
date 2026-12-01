#!/usr/bin/env python3
"""Build Sega Saturn / PSX angular Trail Sack (24f) and 5-Pocket Belt Purse (1f) MD3s.

Strictly preserves Vesper Ossuary's Into the Radius spatial VR backpack rules and
exact socket geometry (see DESIGN.md, native/controls_scene.cpp, player/trail-sack.glb).

Pure flat-faceted 3-/4-/6-sided polyhedra, wedges, bevelled slabs, and folded quad
strips — ZERO spherical or cylindrical primitives.

Runs inside Blender 5.4:
    blender -b --factory-startup --python-exit-code 1 \
        -P prototypes/psx_backpack_pickups/build_backpack.py

Outputs under prototypes/psx_backpack_pickups/:
  - skins/trail_sack_<hash>.tga   (256x256 RGB555 + 4x4 Bayer ordered-dither TGA)
  - skins/bullet_pouch_<hash>.tga (256x256 RGB555 + 4x4 Bayer ordered-dither TGA)
  - models/trail_sack.md3         (24 frames @ 15fps, <= 850 tris, 7 Into the Radius tags)
  - models/bullet_pouch.md3       (1 frame, <= 350 tris, 6 waist-slot tags)
  - meta/trail_sack.json
  - meta/bullet_pouch.json
"""
from __future__ import annotations

import hashlib
import json
import math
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
    save_hashed_tga,
)

# ---------------------------------------------------------------------------
# Constants & Into the Radius Spatial Contract (MD3: +X front, +Y right, +Z up)
# ---------------------------------------------------------------------------

SACK_NUM_FRAMES = 24
SACK_FPS = 15
MAX_SACK_TRIS = 850
MAX_POUCH_TRIS = 350

SACK_CLIPS = {
    "held_folded": {"start": 0, "count": 1},
    "unfold": {"start": 1, "count": 12},
    "open_idle": {"start": 13, "count": 11},
}

SACK_FRAME_NAMES = (
    ["held_folded"]
    + [f"unfold_{i:02d}" for i in range(1, 13)]
    + [f"open_idle_{i:02d}" for i in range(1, 12)]
)

# Exact runtime sockets mapped via (x_md3, y_md3, z_md3) = (gz, gx, gy)
HANDLE_POS = np.array([0.0, 0.0, 0.177], dtype=np.float64)
POCKET_CENTER_POS = np.array([0.027, 0.0, -0.0475], dtype=np.float64)
LANTERN_HOOK_POS = np.array([-0.064, 0.237, 0.095], dtype=np.float64)
GRIMOIRE_DOCK_POS = np.array([0.040, 0.0, -0.330], dtype=np.float64)
DOLL_ZONE_POS = np.array([0.040, -0.320, 0.003], dtype=np.float64)
MAP_HINGE_POS = np.array([0.0, 0.0, 0.191], dtype=np.float64)
MAP_PANEL_REST_OFFSET = np.array([0.012, 0.0, 0.071], dtype=np.float64)  # center at z=0.262
MAP_FOLD_RAD = -1.77  # folds cleanly backward (-X) behind the top rim

# Exact 5-slot waist belt ammo order & colours from native/ammunition.hpp
AMMO_SLOTS: list[tuple[str, str, tuple[float, float, float]]] = [
    ("plain", "tag_slot_plain", (0.83, 0.70, 0.41)),
    ("heavy", "tag_slot_heavy", (0.64, 0.73, 0.90)),
    ("cinder", "tag_slot_cinder", (1.00, 0.34, 0.085)),
    ("bile", "tag_slot_bile", (0.53, 0.90, 0.18)),
    ("aether", "tag_slot_aether", (0.74, 0.40, 1.00)),
]

# Trail Sack 256x256 UV Atlas Zones (u0, u1, v0, v1) in top-down MD3 UV space
SACK_UV_ZONES: dict[str, tuple[float, float, float, float]] = {
    "leather": (0.02, 0.48, 0.02, 0.48),       # Top-left: dark stitched leather
    "oxblood": (0.52, 0.98, 0.02, 0.23),       # Top-right upper: oxblood cloth
    "canvas": (0.52, 0.98, 0.27, 0.48),        # Top-right lower: patched canvas lining
    "brass": (0.02, 0.48, 0.52, 0.98),         # Bottom-left: tarnished brass & rivets
    "vellum_map": (0.515, 0.985, 0.515, 0.985),  # Bottom-right: inked floor survey map
    "vellum_back": (0.87, 0.93, 0.87, 0.93),   # Clean aged parchment patch for map back/edges
}

# Belt Purse 256x256 UV Atlas Zones
POUCH_UV_ZONES: dict[str, tuple[float, float, float, float]] = {
    "leather": (0.02, 0.48, 0.02, 0.48),
    "brass": (0.52, 0.98, 0.02, 0.48),
    "plain": (0.02, 0.18, 0.52, 0.98),
    "heavy": (0.22, 0.38, 0.52, 0.98),
    "cinder": (0.42, 0.58, 0.52, 0.98),
    "bile": (0.62, 0.78, 0.52, 0.98),
    "aether": (0.82, 0.98, 0.52, 0.98),
}


# ---------------------------------------------------------------------------
# Math & Utility Helpers
# ---------------------------------------------------------------------------

def _sha256_file(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def _smoothstep(t: float) -> float:
    t = max(0.0, min(1.0, float(t)))
    return t * t * (3.0 - 2.0 * t)


def _rot_y(angle_rad: float) -> np.ndarray:
    c, s = math.cos(angle_rad), math.sin(angle_rad)
    return np.array(
        [
            [c, 0.0, s],
            [0.0, 1.0, 0.0],
            [-s, 0.0, c],
        ],
        dtype=np.float64,
    )


def _rot_x(angle_rad: float) -> np.ndarray:
    c, s = math.cos(angle_rad), math.sin(angle_rad)
    return np.array(
        [
            [1.0, 0.0, 0.0],
            [0.0, c, -s],
            [0.0, s, c],
        ],
        dtype=np.float64,
    )


def _rot_z(angle_rad: float) -> np.ndarray:
    c, s = math.cos(angle_rad), math.sin(angle_rad)
    return np.array(
        [
            [c, -s, 0.0],
            [s, c, 0.0],
            [0.0, 0.0, 1.0],
        ],
        dtype=np.float64,
    )


# ---------------------------------------------------------------------------
# Custom 256x256 RGB555 + 4x4 Bayer Ordered-Dither Texture Painters
# ---------------------------------------------------------------------------

def _draw_segment(
    canvas: np.ndarray,
    x0: float,
    y0: float,
    x1: float,
    y1: float,
    color: tuple[float, float, float],
    thickness: float = 1.6,
) -> None:
    """Draw a crisp pixel-stepped line segment onto an (H, W, 3) float canvas."""
    h, w, _ = canvas.shape
    dx = x1 - x0
    dy = y1 - y0
    steps = max(2, int(math.hypot(dx, dy) * 2.0))
    ts = np.linspace(0.0, 1.0, steps)
    xs = x0 + dx * ts
    ys = y0 + dy * ts
    r = int(math.ceil(thickness))
    col = np.array(color, dtype=np.float32)
    for x, y in zip(xs, ys):
        ix, iy = int(round(x)), int(round(y))
        y_lo, y_hi = max(0, iy - r), min(h, iy + r + 1)
        x_lo, x_hi = max(0, ix - r), min(w, ix + r + 1)
        yy, xx = np.mgrid[y_lo:y_hi, x_lo:x_hi]
        mask = (xx - x) ** 2 + (yy - y) ** 2 <= thickness * thickness
        canvas[y_lo:y_hi, x_lo:x_hi][mask] = col


def _draw_diamond(
    canvas: np.ndarray,
    cx: float,
    cy: float,
    rad: float,
    fill_color: tuple[float, float, float],
    edge_color: tuple[float, float, float] | None = None,
) -> None:
    """Draw a crisp Manhattan-distance diamond marker (visited landmark or seal)."""
    h, w, _ = canvas.shape
    r = int(math.ceil(rad + 2))
    y_lo, y_hi = max(0, int(cy) - r), min(h, int(cy) + r + 1)
    x_lo, x_hi = max(0, int(cx) - r), min(w, int(cx) + r + 1)
    yy, xx = np.mgrid[y_lo:y_hi, x_lo:x_hi]
    d = np.abs(xx - cx) + np.abs(yy - cy)
    if edge_color is not None:
        canvas[y_lo:y_hi, x_lo:x_hi][d <= rad + 1.2] = np.array(edge_color, dtype=np.float32)
    canvas[y_lo:y_hi, x_lo:x_hi][d <= rad] = np.array(fill_color, dtype=np.float32)


def paint_trail_sack_atlas() -> np.ndarray:
    """Paint bespoke 256x256 RGB555 Bayer TGA atlas for the Saturn/PSX Trail Sack."""
    size = 256
    half = 128
    atlas = np.zeros((size, size, 4), dtype=np.uint8)
    atlas[..., 3] = 255
    rng = np.random.default_rng(0x5A1C0001)

    # 1. Top-Left (0..128, 0..128): Dark stitched saddle leather
    yy, xx = np.mgrid[0:half, 0:half].astype(np.float32)
    u = xx / half
    v = yy / half
    n_c = _crisp_fbm(half, half, rng, ((4, 4, 0.55), (8, 8, 0.30), (16, 16, 0.15)))
    n_g = rng.random((half, half), dtype=np.float32)
    leather_base = np.array([0.28, 0.17, 0.11], dtype=np.float32)
    leather_dark = np.array([0.09, 0.05, 0.03], dtype=np.float32)
    leather_hi = np.array([0.50, 0.34, 0.22], dtype=np.float32)
    stitch_col = np.array([0.78, 0.68, 0.50], dtype=np.float32)

    shade = np.clip(0.48 + 0.24 * (n_c - 0.5) + 0.14 * (n_g - 0.5) - 0.10 * v, 0.0, 1.0)
    band = np.floor(shade * 4.0) / 3.0
    t = band[..., None]
    leather = np.where(
        t < 0.5,
        leather_dark * (1.0 - 2.0 * t) + leather_base * (2.0 * t),
        leather_base * (2.0 - 2.0 * t) + leather_hi * (2.0 * t - 1.0),
    )
    # Border panel seams + crisp saddle stitch dashes
    seam = (xx < 4) | (xx >= half - 4) | (yy < 4) | (yy >= half - 4) | (np.abs(yy - half * 0.5) < 1.5)
    stitch = (
        ((np.abs(xx - 8) < 1.2) | (np.abs(xx - (half - 9)) < 1.2))
        & (((yy.astype(np.int32) // 4) % 2) == 0)
    ) | (
        ((np.abs(yy - 8) < 1.2) | (np.abs(yy - (half - 9)) < 1.2))
        & (((xx.astype(np.int32) // 4) % 2) == 0)
    )
    leather[seam] = leather_dark
    leather[stitch] = stitch_col
    atlas[0:half, 0:half, :3] = np.rint(quantize_rgb555_bayer(leather, 0.072) * 255.0).astype(np.uint8)

    # 2. Top-Right (0..128, 128..256): Upper = Oxblood cloth, Lower = Patched canvas lining
    top_right = np.zeros((half, half, 3), dtype=np.float32)
    # Upper 64px: Heavy oxblood infirmary cloth with cross-hatch weave & stitched hem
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
    top_right[0:64, :] = ox[0:64, :]

    # Lower 64px: Patched desaturated canvas lining with 4x6 grid pocket seams
    cv_base = np.array([0.39, 0.37, 0.31], dtype=np.float32)
    cv_patch = np.array([0.30, 0.36, 0.34], dtype=np.float32)  # desaturated infirmary teal patch
    cv_dark = np.array([0.14, 0.12, 0.10], dtype=np.float32)
    cv_hi = np.array([0.56, 0.52, 0.44], dtype=np.float32)
    s_cv = np.clip(0.48 + 0.10 * weave + 0.20 * (n_ox - 0.5) + 0.12 * (n_g - 0.5), 0.0, 1.0)
    b_cv = (np.floor(s_cv * 4.0) / 3.0)[..., None]
    cv = np.where(
        b_cv < 0.5,
        cv_dark * (1.0 - 2.0 * b_cv) + cv_base * (2.0 * b_cv),
        cv_base * (2.0 - 2.0 * b_cv) + cv_hi * (2.0 * b_cv - 1.0),
    )
    # Add two sewn canvas patches & pocket grid guidelines
    patch_a = (yy >= 72) & (yy <= 104) & (xx >= 14) & (xx <= 54)
    patch_b = (yy >= 88) & (yy <= 120) & (xx >= 76) & (xx <= 116)
    cv[patch_a | patch_b] = cv[patch_a | patch_b] * 0.45 + cv_patch * 0.55
    grid_line = ((xx.astype(np.int32) % 32) == 0) | (((yy.astype(np.int32) - 64) % 21) == 0)
    cv[grid_line] = cv_dark
    top_right[64:half, :] = cv[64:half, :]
    atlas[0:half, half:size, :3] = np.rint(quantize_rgb555_bayer(top_right, 0.072) * 255.0).astype(np.uint8)

    # 3. Bottom-Left (128..256, 0..128): Tarnished brass & riveted iron
    brass = _render_psx_tile("tarnished_brass", size=half, seed=107)
    atlas[half:size, 0:half, :3] = np.rint(brass * 255.0).astype(np.uint8)

    # 4. Bottom-Right (128..256, 128..256): Inked Vellum Floor Survey Map
    parch = np.zeros((half, half, 3), dtype=np.float32)
    n_p = _crisp_fbm(half, half, rng, ((4, 4, 0.55), (8, 8, 0.30), (16, 16, 0.15)))
    p_base = np.array([0.84, 0.76, 0.58], dtype=np.float32)
    p_edge = np.array([0.52, 0.41, 0.27], dtype=np.float32)
    p_hi = np.array([0.95, 0.90, 0.76], dtype=np.float32)
    edge_dist = np.minimum(np.minimum(u, 1.0 - u), np.minimum(v, 1.0 - v))
    vignette = np.clip((0.14 - edge_dist) / 0.14, 0.0, 1.0)
    s_p = np.clip(0.55 + 0.22 * (n_p - 0.5) + 0.08 * (n_g - 0.5) - 0.45 * vignette, 0.0, 1.0)
    b_p = (np.floor(s_p * 5.0) / 4.0)[..., None]
    parch = np.where(
        b_p < 0.5,
        p_edge * (1.0 - 2.0 * b_p) + p_base * (2.0 * b_p),
        p_base * (2.0 - 2.0 * b_p) + p_hi * (2.0 * b_p - 1.0),
    )

    # Subtle vertical fold crease down center of survey sheet
    parch[:, 63:65] *= 0.80

    # Double-ruled sepia cartographer frame
    ink = (0.19, 0.11, 0.06)
    ink_faint = (0.45, 0.34, 0.21)
    _draw_segment(parch, 6, 6, 121, 6, ink, 1.1)
    _draw_segment(parch, 6, 121, 121, 121, ink, 1.1)
    _draw_segment(parch, 6, 6, 6, 121, ink, 1.1)
    _draw_segment(parch, 121, 6, 121, 121, ink, 1.1)
    # Faint dungeon survey grid
    for gx in range(22, 116, 18):
        _draw_segment(parch, gx, 9, gx, 118, ink_faint, 0.6)
    for gy in range(22, 116, 18):
        _draw_segment(parch, 9, gy, 118, gy, ink_faint, 0.6)

    # Inked angular dungeon floor routes (main spine, side loops, crossroads)
    routes = [
        [(18, 96), (48, 96), (48, 54), (82, 54), (82, 32), (108, 32)],
        [(30, 32), (30, 74), (96, 74), (96, 102)],
        [(48, 54), (48, 26), (72, 26), (72, 54)],  # North side loop
        [(64, 74), (64, 102), (96, 102)],          # South side loop
        [(82, 54), (108, 54), (108, 84), (96, 84)],
    ]
    for poly in routes:
        for (x0, y0), (x1, y1) in zip(poly, poly[1:]):
            _draw_segment(parch, x0, y0, x1, y1, ink, 1.9)

    # Inked visited landmark diamonds
    landmarks = [(18, 96), (48, 54), (30, 32), (72, 26), (96, 102), (108, 32)]
    for lx, ly in landmarks:
        _draw_diamond(parch, lx, ly, 4.2, (0.94, 0.88, 0.72), ink)
        _draw_diamond(parch, lx, ly, 1.8, ink)

    # Compass rose diamond in top-left corner
    _draw_segment(parch, 18, 12, 18, 28, ink, 1.0)
    _draw_segment(parch, 12, 20, 24, 20, ink, 1.0)
    _draw_diamond(parch, 18, 20, 3.0, (0.58, 0.16, 0.14), ink)

    # Bold crimson wax seal marking current player position!
    seal_x, seal_y = 82.0, 54.0
    _draw_diamond(parch, seal_x, seal_y, 7.2, (0.78, 0.13, 0.12), (0.32, 0.04, 0.04))
    _draw_diamond(parch, seal_x - 1.0, seal_y - 1.0, 3.2, (0.98, 0.42, 0.32))

    # Crisp pixel-script legend ticks along bottom hem
    for bx in range(16, 76, 6):
        _draw_segment(parch, bx, 113, bx + 3, 113, ink, 0.9)

    atlas[half:size, half:size, :3] = np.rint(quantize_rgb555_bayer(parch, 0.055) * 255.0).astype(np.uint8)
    return atlas


def paint_bullet_pouch_atlas() -> np.ndarray:
    """Paint 256x256 RGB555 Bayer TGA atlas for the 5-slot Waist Belt Purse."""
    size = 256
    half = 128
    atlas = np.zeros((size, size, 4), dtype=np.uint8)
    atlas[..., 3] = 255
    rng = np.random.default_rng(0xB011E705)

    # Top-Left: Dark stitched waist-belt leather
    yy, xx = np.mgrid[0:half, 0:half].astype(np.float32)
    n_c = _crisp_fbm(half, half, rng, ((4, 4, 0.55), (8, 8, 0.30), (16, 16, 0.15)))
    n_g = rng.random((half, half), dtype=np.float32)
    l_base = np.array([0.24, 0.15, 0.10], dtype=np.float32)
    l_dark = np.array([0.07, 0.04, 0.03], dtype=np.float32)
    l_hi = np.array([0.45, 0.31, 0.21], dtype=np.float32)
    stitch_col = np.array([0.78, 0.67, 0.48], dtype=np.float32)
    shade = np.clip(0.48 + 0.24 * (n_c - 0.5) + 0.14 * (n_g - 0.5), 0.0, 1.0)
    t = (np.floor(shade * 4.0) / 3.0)[..., None]
    leather = np.where(
        t < 0.5,
        l_dark * (1.0 - 2.0 * t) + l_base * (2.0 * t),
        l_base * (2.0 - 2.0 * t) + l_hi * (2.0 * t - 1.0),
    )
    seam = (xx < 4) | (xx >= half - 4) | (yy < 4) | (yy >= half - 4)
    stitch = ((np.abs(yy - 9) < 1.2) | (np.abs(yy - (half - 10)) < 1.2)) & (((xx.astype(np.int32) // 4) % 2) == 0)
    leather[seam] = l_dark
    leather[stitch] = stitch_col
    atlas[0:half, 0:half, :3] = np.rint(quantize_rgb555_bayer(leather, 0.072) * 255.0).astype(np.uint8)

    # Top-Right: Tarnished brass buckles & belt loops
    brass = _render_psx_tile("tarnished_brass", size=half, seed=211)
    atlas[0:half, half:size, :3] = np.rint(brass * 255.0).astype(np.uint8)

    # Bottom half (128..256, 0..256): 5 crisp color-coded ammo piping strips
    strip_w = size // 5  # 51px each
    for idx, (_key, _tag, rgb_col) in enumerate(AMMO_SLOTS):
        x0 = idx * 51
        x1 = min(size, x0 + 51)
        w = x1 - x0
        sy, sx = np.mgrid[0:half, 0:w].astype(np.float32)
        c_main = np.array(rgb_col, dtype=np.float32)
        c_dark = np.clip(c_main * 0.28, 0.02, 1.0)
        c_hi = np.clip(c_main * 1.35 + 0.14, 0.0, 1.0)
        grit = rng.random((half, w), dtype=np.float32)
        sh = np.clip(0.55 - 0.18 * (sy / half) + 0.14 * (grit - 0.5), 0.0, 1.0)
        band = (np.floor(sh * 4.0) / 3.0)[..., None]
        strip = np.where(
            band < 0.5,
            c_dark * (1.0 - 2.0 * band) + c_main * (2.0 * band),
            c_main * (2.0 - 2.0 * band) + c_hi * (2.0 * band - 1.0),
        )
        # Dark leather border + crisp highlight piping band
        border = (sx < 3) | (sx >= w - 3) | (sy < 4) | (sy >= half - 4)
        strip[border] = l_dark
        st = (np.abs(sy - 10) < 1.3) & (((sx.astype(np.int32) // 4) % 2) == 0)
        strip[st] = stitch_col
        atlas[half:size, x0:x1, :3] = np.rint(quantize_rgb555_bayer(strip, 0.064) * 255.0).astype(np.uint8)

    return atlas


# ---------------------------------------------------------------------------
# Pure Angular BMesh Geometry Primitives (ZERO spheres / ZERO round cylinders)
# ---------------------------------------------------------------------------

class AngularMeshBuilder:
    """Builds flat-faceted Saturn/PSX geometry with per-face UV zones & rig groups."""

    def __init__(self, uv_zones: dict[str, tuple[float, float, float, float]]) -> None:
        self.uv_zones = uv_zones
        self.bm = bmesh.new()
        self.zone_layer = self.bm.faces.layers.int.new("zone_id")
        self.group_layer = self.bm.faces.layers.int.new("rig_group")
        self.uv_mode_layer = self.bm.faces.layers.int.new("uv_mode")
        self.zone_names: list[str] = list(uv_zones.keys())
        self.zone_to_id: dict[str, int] = {name: i for i, name in enumerate(self.zone_names)}
        # uv_mode: 0 = box-projected within zone, 1 = planar front-map direct (y,z -> u,v)

    def _add_face(self, verts: list[Any], zone: str, group: int = 0, uv_mode: int = 0) -> None:
        try:
            f = self.bm.faces.new(verts)
        except ValueError:
            return
        f[self.zone_layer] = self.zone_to_id[zone]
        f[self.group_layer] = group
        f[self.uv_mode_layer] = uv_mode

    def add_box(
        self,
        center: tuple[float, float, float],
        size: tuple[float, float, float],
        zone: str,
        rot: np.ndarray | None = None,
        taper_top: tuple[float, float] = (1.0, 1.0),
        taper_bot: tuple[float, float] = (1.0, 1.0),
        group: int = 0,
    ) -> None:
        """Add an angular 6-face rectangular prism or tapered wedge/frustum."""
        hx, hy, hz = size[0] * 0.5, size[1] * 0.5, size[2] * 0.5
        bx, by = hx * taper_bot[0], hy * taper_bot[1]
        tx, ty = hx * taper_top[0], hy * taper_top[1]
        local_pts = np.array(
            [
                [-bx, -by, -hz],
                [+bx, -by, -hz],
                [+bx, +by, -hz],
                [-bx, +by, -hz],
                [-tx, -ty, +hz],
                [+tx, -ty, +hz],
                [+tx, +ty, +hz],
                [-tx, +ty, +hz],
            ],
            dtype=np.float64,
        )
        if rot is not None:
            local_pts = local_pts @ rot.T
        pts = local_pts + np.array(center, dtype=np.float64)
        vs = [self.bm.verts.new(tuple(p)) for p in pts]
        # Outward CCW quads
        quads = [
            (0, 3, 2, 1),  # bottom (-Z)
            (4, 5, 6, 7),  # top (+Z)
            (1, 2, 6, 5),  # front (+X)
            (3, 0, 4, 7),  # back (-X)
            (2, 3, 7, 6),  # right (+Y)
            (0, 1, 5, 4),  # left (-Y)
        ]
        for a, b, c, d in quads:
            self._add_face([vs[a], vs[b], vs[c], vs[d]], zone=zone, group=group)

    def add_quad_tube(
        self,
        points: list[tuple[float, float, float]],
        half_w: float,
        half_d: float,
        zone: str,
        group: int = 0,
        cap_ends: bool = True,
    ) -> None:
        """Sweep a strictly 4-sided rectangular cross-section along a polyline."""
        pts = [np.array(p, dtype=np.float64) for p in points]
        rings: list[list[Any]] = []
        for i, p in enumerate(pts):
            if i == 0:
                tang = pts[1] - pts[0]
            elif i == len(pts) - 1:
                tang = pts[-1] - pts[-2]
            else:
                tang = pts[i + 1] - pts[i - 1]
            t_len = float(np.linalg.norm(tang))
            tang = tang / max(t_len, 1e-8)
            ref = np.array([1.0, 0.0, 0.0]) if abs(tang[0]) < 0.85 else np.array([0.0, 1.0, 0.0])
            side1 = np.cross(tang, ref)
            side1 /= max(float(np.linalg.norm(side1)), 1e-8)
            side2 = np.cross(tang, side1)
            side2 /= max(float(np.linalg.norm(side2)), 1e-8)
            corners = [
                p - side1 * half_w - side2 * half_d,
                p + side1 * half_w - side2 * half_d,
                p + side1 * half_w + side2 * half_d,
                p - side1 * half_w + side2 * half_d,
            ]
            rings.append([self.bm.verts.new(tuple(c)) for c in corners])

        for i in range(len(rings) - 1):
            r0, r1 = rings[i], rings[i + 1]
            for k in range(4):
                kn = (k + 1) % 4
                self._add_face([r0[k], r0[kn], r1[kn], r1[k]], zone=zone, group=group)
        if cap_ends:
            self._add_face([rings[0][3], rings[0][2], rings[0][1], rings[0][0]], zone=zone, group=group)
            self._add_face([rings[-1][0], rings[-1][1], rings[-1][2], rings[-1][3]], zone=zone, group=group)

    def add_lofted_rings(
        self,
        rings_pts: list[list[tuple[float, float, float]]],
        band_zones: list[str],
        cap_start_zone: str | None = None,
        cap_end_zone: str | None = None,
        group: int = 0,
    ) -> None:
        """Connect ordered polygon rings into flat-faceted side bands + optional end caps."""
        rings = [[self.bm.verts.new(p) for p in rp] for rp in rings_pts]
        n = len(rings[0])
        for i in range(len(rings) - 1):
            r0, r1 = rings[i], rings[i + 1]
            zname = band_zones[i]
            for k in range(n):
                kn = (k + 1) % n
                self._add_face([r0[k], r0[kn], r1[kn], r1[k]], zone=zname, group=group)
        if cap_start_zone is not None:
            self._add_face(list(reversed(rings[0])), zone=cap_start_zone, group=group)
        if cap_end_zone is not None:
            self._add_face(rings[-1], zone=cap_end_zone, group=group)

    def add_map_folio_slab(
        self,
        outline_yz: list[tuple[float, float]],
        x_back: float,
        x_front: float,
        front_zone: str,
        back_zone: str,
        group: int = 1,
    ) -> None:
        """Build the chamfered vellum survey folio with direct planar UV on front (+X)."""
        front_vs = [self.bm.verts.new((x_front, y, z)) for (y, z) in outline_yz]
        back_vs = [self.bm.verts.new((x_back, y, z)) for (y, z) in outline_yz]
        # Front face (+X outward): CCW when viewed from +X (looking in -X)
        self._add_face(front_vs, zone=front_zone, group=group, uv_mode=1)
        # Back face (-X outward)
        self._add_face(list(reversed(back_vs)), zone=back_zone, group=group, uv_mode=0)
        # Thin perimeter rim quads
        n = len(outline_yz)
        for i in range(n):
            j = (i + 1) % n
            self._add_face([back_vs[i], front_vs[i], front_vs[j], back_vs[j]], zone=back_zone, group=group, uv_mode=0)

    def finalize_flat_mesh(
        self,
        map_bounds_yz: tuple[float, float, float, float] | None = None,
    ) -> tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray]:
        """Triangulate, recalculate outward normals, unroll per-face flat verts & compute UVs.

        Returns `(pos_rest, norm_rest, uv, tris, vert_groups)`.
        """
        bmesh.ops.recalc_face_normals(self.bm, faces=self.bm.faces)
        bmesh.ops.triangulate(self.bm, faces=self.bm.faces)
        self.bm.faces.ensure_lookup_table()
        self.bm.verts.ensure_lookup_table()

        pos_list: list[np.ndarray] = []
        norm_list: list[np.ndarray] = []
        uv_list: list[tuple[float, float]] = []
        tri_list: list[tuple[int, int, int]] = []
        grp_list: list[int] = []

        y_min, y_max, z_min, z_max = map_bounds_yz or (-0.155, 0.158, 0.193, 0.333)
        y_span = max(y_max - y_min, 1e-6)
        z_span = max(z_max - z_min, 1e-6)

        for face in self.bm.faces:
            vs = [v.co for v in face.verts]
            if len(vs) != 3:
                continue
            p0 = np.array([vs[0].x, vs[0].y, vs[0].z], dtype=np.float64)
            p1 = np.array([vs[1].x, vs[1].y, vs[1].z], dtype=np.float64)
            p2 = np.array([vs[2].x, vs[2].y, vs[2].z], dtype=np.float64)
            fn = np.cross(p1 - p0, p2 - p0)
            fn_len = float(np.linalg.norm(fn))
            if fn_len < 1e-10:
                continue
            fn /= fn_len

            zone_name = self.zone_names[face[self.zone_layer]]
            u0, u1, v0, v1 = self.uv_zones[zone_name]
            uv_mode = int(face[self.uv_mode_layer])
            grp = int(face[self.group_layer])

            base_idx = len(pos_list)
            pts = (p0, p1, p2)

            if uv_mode == 1:
                # Direct planar projection for the inked vellum floor survey map (+X face)
                for p in pts:
                    su = max(0.0, min(1.0, (p[1] - y_min) / y_span))
                    sv = max(0.0, min(1.0, (z_max - p[2]) / z_span))  # top z -> v0
                    uv_list.append((u0 + su * (u1 - u0), v0 + sv * (v1 - v0)))
            else:
                # Crisp tri-planar box projection mapped into the face's UV atlas zone
                an = np.abs(fn)
                if an[0] >= an[1] and an[0] >= an[2]:
                    proj = [(p[1], p[2]) for p in pts]
                elif an[1] >= an[0] and an[1] >= an[2]:
                    proj = [(p[0], p[2]) for p in pts]
                else:
                    proj = [(p[0], p[1]) for p in pts]
                us_raw = [q[0] for q in proj]
                vs_raw = [q[1] for q in proj]
                lo_u, hi_u = min(us_raw), max(us_raw)
                lo_v, hi_v = min(vs_raw), max(vs_raw)
                span = max(hi_u - lo_u, hi_v - lo_v, 0.04)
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
# 1. Build Saturn / PSX Trail Sack (24 frames @ 15fps, <= 850 tris)
# ---------------------------------------------------------------------------

def build_trail_sack(out_dir: Path) -> dict[str, Any]:
    """Build `models/trail_sack.md3`, `skins/trail_sack_<hash>.tga`, and `meta/trail_sack.json`."""
    atlas = paint_trail_sack_atlas()
    _, skin_rel = save_hashed_tga(out_dir / "skins", atlas, prefix="trail_sack")

    b = AngularMeshBuilder(SACK_UV_ZONES)

    # --- A. Main angular coffin-bevelled sack shell (group 0: rigid sack body) ---
    # Exact 8-vertex chamfered outline from tools/three_rhythm/equipment/items.mjs
    # Mapped to MD3: (x_md3, y_md3, z_md3) = (gz, gx, gy)
    def sack_ring(w: float, h: float, x_depth: float, cz: float = -0.052) -> list[tuple[float, float, float]]:
        pts_yz = [
            (-0.73 * w, cz - h),
            (+0.74 * w, cz - h),
            (+w, cz - 0.81 * h),
            (+w, cz + 0.66 * h),
            (+0.78 * w, cz + h),
            (-0.76 * w, cz + h),
            (-w, cz + 0.65 * h),
            (-w, cz - 0.81 * h),
        ]
        return [(x_depth, y, z) for (y, z) in pts_yz]

    ring_back = sack_ring(0.123, 0.176, -0.180)
    ring_mid = sack_ring(0.173, 0.220, -0.105)
    ring_outer = sack_ring(0.178, 0.229, +0.026)
    ring_rim = sack_ring(0.150, 0.206, +0.034)
    ring_lining = sack_ring(0.138, 0.194, -0.010)

    b.add_lofted_rings(
        [ring_back, ring_mid, ring_outer, ring_rim, ring_lining],
        band_zones=["leather", "oxblood", "leather", "leather"],
        cap_start_zone="leather",
        cap_end_zone="canvas",
        group=0,
    )

    # --- B. Reinforced angular leather base boot + under-sack grimoire dock tabs ---
    b.add_box(
        center=(-0.072, 0.0, -0.273),
        size=(0.185, 0.258, 0.024),
        zone="leather",
        taper_bot=(0.86, 0.88),
        group=0,
    )
    # Two brass grimoire-dock clasp brackets on the underside front edge pointing toward tag_grimoire_dock
    for side in (-1.0, 1.0):
        b.add_box(
            center=(0.012, side * 0.068, -0.285),
            size=(0.030, 0.016, 0.014),
            zone="brass",
            taper_bot=(0.75, 0.80),
            group=0,
        )

    # --- C. Stitched leather keeper straps inside the open pocket bay (unobstructed!) ---
    # 4 columns x 3 representative keeper loops sitting flush against x=-0.010..+0.002
    # so the pocket volume (x=+0.027+) remains 100% unobstructed.
    for col_y in (-0.099, -0.033, 0.033, 0.099):
        for row_z in (0.088, -0.034, -0.156):
            # Angular 3-segment keeper arch standing slightly proud of the canvas lining
            b.add_box(
                center=(-0.002, col_y, row_z),
                size=(0.011, 0.044, 0.010),
                zone="leather",
                taper_top=(0.85, 0.92),
                group=0,
            )

    # --- D. Two gusseted angular side pouches (strictly within |y| <= 0.205 for doll clearance) ---
    for side in (-1.0, 1.0):
        # Main bevelled leather gusset pouch
        b.add_box(
            center=(-0.047, side * 0.176, -0.106),
            size=(0.080, 0.050, 0.128),
            zone="leather",
            rot=_rot_x(side * -0.05),
            taper_bot=(0.90, 0.86),
            group=0,
        )
        # Angled oxblood cloth lid wedge
        b.add_box(
            center=(-0.042, side * 0.178, -0.046),
            size=(0.084, 0.054, 0.032),
            zone="oxblood",
            taper_top=(0.88, 0.85),
            group=0,
        )
        # Brass buckle clasp on front-side face of pouch
        b.add_box(
            center=(0.002, side * 0.176, -0.062),
            size=(0.008, 0.018, 0.018),
            zone="brass",
            group=0,
        )

    # --- E. Right-side brass lantern hook at exact LANTERN_HOOK_POS (-0.064, +0.237, +0.095) ---
    # Riveted brass mount plate on right upper flank
    b.add_box(
        center=(-0.064, 0.178, 0.104),
        size=(0.040, 0.016, 0.044),
        zone="brass",
        group=0,
    )
    # Angular J-hook arm protruding to y=+0.237, dipping to z=+0.084, upturned catch lip at y=+0.242
    b.add_quad_tube(
        points=[
            (-0.064, 0.180, 0.108),
            (-0.064, 0.224, 0.106),
            (-0.064, 0.237, 0.086),
            (-0.064, 0.244, 0.104),
        ],
        half_w=0.0065,
        half_d=0.0065,
        zone="brass",
        group=0,
    )
    # Left upper brass keeper ring (compact, well clear of doll at y=-0.320)
    b.add_box(
        center=(-0.025, -0.174, 0.105),
        size=(0.024, 0.014, 0.024),
        zone="brass",
        group=0,
    )

    # --- F. Angular top grab handle centered EXACTLY at tag_handle = (0.0, 0.0, +0.177) ---
    b.add_quad_tube(
        points=[
            (0.0, -0.084, 0.130),
            (0.0, -0.068, 0.177),
            (0.0, +0.068, 0.177),
            (0.0, +0.084, 0.130),
        ],
        half_w=0.010,
        half_d=0.010,
        zone="leather",
        group=0,
    )
    # Two brass handle anchor ferrules
    for side in (-1.0, 1.0):
        b.add_box(
            center=(0.004, side * 0.080, 0.138),
            size=(0.016, 0.020, 0.024),
            zone="brass",
            group=0,
        )

    # --- G. Back shoulder harness straps (group 2: subtle idle sway on back) ---
    for side in (-1.0, 1.0):
        b.add_quad_tube(
            points=[
                (-0.124, side * 0.098, +0.116),
                (-0.184, side * 0.118, +0.068),
                (-0.220, side * 0.128, -0.096),
                (-0.132, side * 0.108, -0.194),
            ],
            half_w=0.015,
            half_d=0.007,
            zone="leather",
            group=2,
        )
        # Brass harness cinch buckle
        b.add_box(
            center=(-0.212, side * 0.124, -0.024),
            size=(0.014, 0.036, 0.024),
            zone="brass",
            group=2,
        )
    # Cross-chest / yoke leather strap linking the two shoulder straps
    b.add_box(
        center=(-0.205, 0.0, 0.018),
        size=(0.010, 0.228, 0.022),
        zone="leather",
        group=2,
    )

    # --- H. Vellum Floor Survey Map Folio (group 1: hinges around MAP_HINGE_POS z=0.191) ---
    # Exact chamfered parchment silhouette from items.mjs:244
    map_outline_yz = [
        (-0.152, 0.193),
        (+0.150, 0.193),
        (+0.157, 0.302),
        (+0.140, 0.328),
        (-0.147, 0.332),
    ]
    b.add_map_folio_slab(
        outline_yz=map_outline_yz,
        x_back=0.005,
        x_front=0.014,
        front_zone="vellum_map",
        back_zone="vellum_back",
        group=1,
    )
    # Two leather hinge straps & brass clasps anchoring the survey folio at z=0.193
    for side in (-1.0, 1.0):
        b.add_box(
            center=(0.009, side * 0.095, 0.196),
            size=(0.016, 0.020, 0.016),
            zone="leather",
            group=1,
        )
        b.add_box(
            center=(0.016, side * 0.095, 0.196),
            size=(0.005, 0.012, 0.010),
            zone="brass",
            group=1,
        )

    pos_rest, norm_rest, uv, tris, vert_groups = b.finalize_flat_mesh(
        map_bounds_yz=(-0.152, 0.157, 0.193, 0.332)
    )

    num_tris = len(tris)
    if num_tris > MAX_SACK_TRIS:
        raise RuntimeError(f"trail_sack triangle count {num_tris} exceeds cap {MAX_SACK_TRIS}")

    # --- I. Animate 24 frames @ 15fps ---
    # f0: Held folded (map pitched -1.77 rad backward behind handle)
    # f1..12: Clean hinge unfold from -1.77 rad -> 0.0 rad upright
    # f13..23: Suspended open idle (subtle breath + gentle pendulum sway)
    frames_pn: list[tuple[np.ndarray, np.ndarray]] = []
    tags_per_frame: dict[str, list[tuple[np.ndarray, np.ndarray]]] = {
        "tag_origin": [],
        "tag_handle": [],
        "tag_pocket_center": [],
        "tag_lantern_hook": [],
        "tag_grimoire_dock": [],
        "tag_map_panel": [],
        "tag_doll_zone": [],
    }
    eye3 = np.eye(3, dtype=np.float64)

    map_mask = vert_groups == 1
    strap_mask = vert_groups == 2

    for f in range(SACK_NUM_FRAMES):
        if f == 0:
            map_angle = MAP_FOLD_RAD
            bob_z = 0.0
            sway_roll = 0.0
            strap_sway = 0.0
        elif f <= 12:
            u = _smoothstep(f / 12.0)
            map_angle = MAP_FOLD_RAD * (1.0 - u)
            bob_z = 0.003 * math.sin(u * math.pi)
            sway_roll = 0.0
            strap_sway = 0.015 * math.sin(u * math.pi)
        else:
            phase = ((f - 13) / 11.0) * 2.0 * math.pi
            map_angle = 0.025 * math.sin(phase)  # gentle paper flutter when open
            bob_z = 0.004 * math.sin(phase)
            sway_roll = 0.018 * math.sin(phase)
            strap_sway = 0.028 * math.sin(phase + 0.6)

        pos_f = pos_rest.copy()
        norm_f = norm_rest.copy()

        # Rotate vellum map folio (group 1) around MAP_HINGE_POS
        r_map = _rot_y(map_angle)
        rel_map = pos_f[map_mask] - MAP_HINGE_POS
        pos_f[map_mask] = (rel_map @ r_map.T) + MAP_HINGE_POS
        norm_f[map_mask] = norm_f[map_mask] @ r_map.T

        # Subtle back-strap sway (group 2) around top anchor z=+0.116
        if abs(strap_sway) > 1e-6:
            strap_pivot = np.array([-0.124, 0.0, 0.116], dtype=np.float64)
            r_strap = _rot_y(strap_sway)
            pos_f[strap_mask] = ((pos_f[strap_mask] - strap_pivot) @ r_strap.T) + strap_pivot
            norm_f[strap_mask] = norm_f[strap_mask] @ r_strap.T

        # Subtle suspended pendulum sway around tag_handle during open idle
        r_body = _rot_x(sway_roll)
        if abs(sway_roll) > 1e-6 or abs(bob_z) > 1e-6:
            pos_f = ((pos_f - HANDLE_POS) @ r_body.T) + HANDLE_POS + np.array([0.0, 0.0, bob_z])
            norm_f = norm_f @ r_body.T

        frames_pn.append((pos_f, norm_f))

        # Per-frame tag transforms (keeping tag_handle rock-steady at z=0.177 on f0 & f12!)
        def xform_pt(pt: np.ndarray) -> np.ndarray:
            return ((pt - HANDLE_POS) @ r_body.T) + HANDLE_POS + np.array([0.0, 0.0, bob_z])

        tags_per_frame["tag_origin"].append((np.array([0.0, 0.0, bob_z]), r_body))
        tags_per_frame["tag_handle"].append((HANDLE_POS + np.array([0.0, 0.0, bob_z]), r_body))
        tags_per_frame["tag_pocket_center"].append((xform_pt(POCKET_CENTER_POS), r_body))
        tags_per_frame["tag_lantern_hook"].append((xform_pt(LANTERN_HOOK_POS), r_body))
        tags_per_frame["tag_grimoire_dock"].append((xform_pt(GRIMOIRE_DOCK_POS), r_body))
        tags_per_frame["tag_doll_zone"].append((xform_pt(DOLL_ZONE_POS), r_body))

        map_center_local = (MAP_PANEL_REST_OFFSET @ r_map.T) + MAP_HINGE_POS
        tags_per_frame["tag_map_panel"].append((xform_pt(map_center_local), r_body @ r_map))

    # Measure fold -> unfold vertex travel (f0 vs f12)
    f0_pts, _ = frames_pn[0]
    f12_pts, _ = frames_pn[12]
    max_unfold_travel_m = float(np.linalg.norm(f12_pts - f0_pts, axis=1).max())

    md3_path = out_dir / "models" / "trail_sack.md3"
    tags_list = [(name, frames) for name, frames in tags_per_frame.items()]
    info = write_md3(
        path=md3_path,
        surfaces=[("trail_sack_body", skin_rel, uv, tris, frames_pn)],
        tags=tags_list,
        num_frames=SACK_NUM_FRAMES,
        frame_names=SACK_FRAME_NAMES,
        auto_split=True,
    )

    # Read back & verify f0 and f12
    doc_f0 = read_md3(md3_path, frame=0)
    doc_f12 = read_md3(md3_path, frame=12)
    handle_z_f0 = float(doc_f0["tags"]["tag_handle"][0][2])
    if abs(handle_z_f0 - 0.177) > 0.002:
        raise RuntimeError(f"tag_handle Z={handle_z_f0:.4f}m drifted from 0.177m")

    meta = {
        "id": "trail_sack",
        "name": "Deep-Ward Trail Sack",
        "category": "backpack",
        "style": "saturn_psx_angular",
        "model": "models/trail_sack.md3",
        "skin": skin_rel,
        "tex_size": 256,
        "frames": SACK_NUM_FRAMES,
        "fps": SACK_FPS,
        "clips": SACK_CLIPS,
        "tags": info["tags"],
        "sockets_m": {
            "tag_origin": [0.0, 0.0, 0.0],
            "tag_handle": [round(float(x), 4) for x in HANDLE_POS],
            "tag_pocket_center": [round(float(x), 4) for x in POCKET_CENTER_POS],
            "tag_lantern_hook": [round(float(x), 4) for x in LANTERN_HOOK_POS],
            "tag_grimoire_dock": [round(float(x), 4) for x in GRIMOIRE_DOCK_POS],
            "tag_map_panel_f0": [round(float(x), 4) for x in doc_f0["tags"]["tag_map_panel"][0]],
            "tag_map_panel_f12": [round(float(x), 4) for x in doc_f12["tags"]["tag_map_panel"][0]],
            "tag_doll_zone": [round(float(x), 4) for x in DOLL_ZONE_POS],
        },
        "map_unfold_max_travel_m": round(max_unfold_travel_m, 4),
        "surfaces": info["surfaces"],
        "triangles": info["triangles"],
        "vertices": info["vertices"],
        "bounds_rest_m": info["bounds_rest_m"],
        "bounds_all_m": info["bounds_all_m"],
        "byte_size": info["byte_size"],
        "md3_sha256": _sha256_file(md3_path),
    }

    meta_dir = out_dir / "meta"
    meta_dir.mkdir(parents=True, exist_ok=True)
    (meta_dir / "trail_sack.json").write_text(json.dumps(meta, indent=2) + "\n", encoding="utf-8")
    return meta


# ---------------------------------------------------------------------------
# 2. Build Saturn / PSX 5-Pocket Belt Purse (1 frame, <= 350 tris)
# ---------------------------------------------------------------------------

def build_bullet_pouch(out_dir: Path) -> dict[str, Any]:
    """Build `models/bullet_pouch.md3`, `skins/bullet_pouch_<hash>.tga`, and `meta/bullet_pouch.json`."""
    atlas = paint_bullet_pouch_atlas()
    _, skin_rel = save_hashed_tga(out_dir / "skins", atlas, prefix="bullet_pouch")

    b = AngularMeshBuilder(POUCH_UV_ZONES)

    # Shallow curved 5-segment angular waist belt backing (grounded at z >= 0.0)
    # 5 pockets left-to-right (-Y -> +Y): plain, heavy, cinder, bile, aether
    belt_pts: list[tuple[float, float, float]] = []
    for i in range(6):
        t = (i - 2.5) / 2.5  # -1.0 .. +1.0
        y = t * 0.195
        x = -0.022 - 0.026 * (t * t)
        belt_pts.append((x, y, 0.048))

    b.add_quad_tube(belt_pts, half_w=0.008, half_d=0.022, zone="leather", group=0)

    # Two chunky angular brass belt-keeper loops at left & right ends
    for side in (-1.0, 1.0):
        bx = -0.044
        by = side * 0.184
        b.add_box(
            center=(bx, by, 0.048),
            size=(0.022, 0.014, 0.052),
            zone="brass",
            rot=_rot_z(side * -0.22),
            group=0,
        )

    slot_tags: list[tuple[str, list[tuple[np.ndarray, np.ndarray]]]] = [
        ("tag_origin", [(np.array([0.0, 0.0, 0.0]), np.eye(3, dtype=np.float64))])
    ]

    for i, (ammo_key, tag_name, _rgb) in enumerate(AMMO_SLOTS):
        offset_idx = i - 2  # -2, -1, 0, +1, +2
        t = offset_idx / 2.0
        py = offset_idx * 0.072
        px = -0.002 - 0.024 * (t * t)
        yaw = -offset_idx * 0.12  # fan slightly outward around the waist
        rot = _rot_z(yaw)

        # 1. Angular leather cartridge pocket body (grounded at z=0.000..0.074)
        b.add_box(
            center=(px + 0.006, py, 0.037),
            size=(0.036, 0.058, 0.074),
            zone="leather",
            rot=rot,
            taper_bot=(0.82, 0.86),
            taper_top=(1.00, 1.00),
            group=0,
        )
        # 2. Angled stitched leather flap overhanging the front lip
        flap_local = np.array([0.012, 0.0, 0.076], dtype=np.float64)
        flap_pos = np.array([px, py, 0.0]) + (rot @ flap_local)
        b.add_box(
            center=tuple(flap_pos),
            size=(0.038, 0.060, 0.018),
            zone="leather",
            rot=rot @ _rot_y(0.24),
            taper_top=(0.86, 0.94),
            group=0,
        )
        # 3. Color-coded piping trim band across front of pocket (unmistakable ammo coding!)
        pipe_local = np.array([0.026, 0.0, 0.062], dtype=np.float64)
        pipe_pos = np.array([px, py, 0.0]) + (rot @ pipe_local)
        b.add_box(
            center=tuple(pipe_pos),
            size=(0.010, 0.056, 0.020),
            zone=ammo_key,
            rot=rot,
            group=0,
        )
        # 4. Angular brass clasp stud on front face
        stud_local = np.array([0.028, 0.0, 0.036], dtype=np.float64)
        stud_pos = np.array([px, py, 0.0]) + (rot @ stud_local)
        b.add_box(
            center=tuple(stud_pos),
            size=(0.008, 0.014, 0.014),
            zone="brass",
            rot=rot,
            taper_top=(0.75, 0.75),
            group=0,
        )

        # Slot tag sits at the top mouth of each cartridge pocket
        tag_local = np.array([0.010, 0.0, 0.088], dtype=np.float64)
        tag_pos = np.array([px, py, 0.0]) + (rot @ tag_local)
        slot_tags.append((tag_name, [(tag_pos, rot)]))

    pos_rest, norm_rest, uv, tris, _ = b.finalize_flat_mesh()
    # Ground cleanly at z = 0.0
    z_min = float(pos_rest[:, 2].min())
    if abs(z_min) > 1e-6:
        pos_rest[:, 2] -= z_min
        for ti in range(1, len(slot_tags)):
            tname, frames = slot_tags[ti]
            orig, ax = frames[0]
            slot_tags[ti] = (tname, [(orig - np.array([0.0, 0.0, z_min]), ax)])

    num_tris = len(tris)
    if num_tris > MAX_POUCH_TRIS:
        raise RuntimeError(f"bullet_pouch triangle count {num_tris} exceeds cap {MAX_POUCH_TRIS}")

    md3_path = out_dir / "models" / "bullet_pouch.md3"
    info = write_md3(
        path=md3_path,
        surfaces=[("bullet_pouch_rig", skin_rel, uv, tris, [(pos_rest, norm_rest)])],
        tags=slot_tags,
        num_frames=1,
        frame_names=["rest"],
        auto_split=True,
    )

    doc = read_md3(md3_path, frame=0)
    slot_positions = {
        tag: [round(float(x), 4) for x in doc["tags"][tag][0]]
        for _, tag, _ in AMMO_SLOTS
    }

    meta = {
        "id": "bullet_pouch",
        "name": "Five-Pocket Cartridge Belt Purse",
        "category": "backpack",
        "style": "saturn_psx_angular",
        "model": "models/bullet_pouch.md3",
        "skin": skin_rel,
        "tex_size": 256,
        "frames": 1,
        "fps": 15,
        "slot_order": [k for k, _, _ in AMMO_SLOTS],
        "tags": info["tags"],
        "sockets_m": slot_positions,
        "surfaces": info["surfaces"],
        "triangles": info["triangles"],
        "vertices": info["vertices"],
        "bounds_rest_m": info["bounds_rest_m"],
        "byte_size": info["byte_size"],
        "md3_sha256": _sha256_file(md3_path),
    }

    meta_dir = out_dir / "meta"
    meta_dir.mkdir(parents=True, exist_ok=True)
    (meta_dir / "bullet_pouch.json").write_text(json.dumps(meta, indent=2) + "\n", encoding="utf-8")
    return meta


def main() -> None:
    out_dir = THIS_DIR
    sack_meta = build_trail_sack(out_dir)
    pouch_meta = build_bullet_pouch(out_dir)
    print(
        f"[OK] trail_sack.md3: {sack_meta['triangles']} tris, {sack_meta['frames']}f, "
        f"handle_z={sack_meta['sockets_m']['tag_handle'][2]}m, "
        f"map_travel={sack_meta['map_unfold_max_travel_m']}m, skin={sack_meta['skin']}"
    )
    print(
        f"[OK] bullet_pouch.md3: {pouch_meta['triangles']} tris, {pouch_meta['frames']}f, "
        f"slots={pouch_meta['slot_order']}, skin={pouch_meta['skin']}"
    )


if __name__ == "__main__":
    main()
