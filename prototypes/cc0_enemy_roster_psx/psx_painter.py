#!/usr/bin/env python3
"""Authentic Sega Saturn / PSX low-res TGA enemy texture painter (pure NumPy).

Produces crisp 128x128 or 256x256 uncompressed 32-bit TGA skins with:
  - Strict RGB555 (5-bit per channel = 32 levels) color quantization
  - Bold 4x4 Bayer ordered dithering
  - Hard-stepped shading bands (no blurry modern gradients)
  - Pixel-crisp seams, ribs, stitched sutures, recessed eye sockets, chipped rust,
    and gritty 1px surface grain

Supports the 4-quadrant enemy atlas layout (`primary`, `secondary`, `bone_horn`,
`weak_accent`) and `grade_source_texture()` to convert 3D CC0 source textures into
authentic 128x128 or 256x256 RGB555 Bayer-dithered Saturn/PSX skins.
"""
from __future__ import annotations

import hashlib
import struct
from pathlib import Path
from typing import Any

import numpy as np

# 4x4 Bayer ordered dithering matrix normalized to [-0.5, +0.5)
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

# 4-quadrant Enemy Atlas UV zones (u in [0,1], v in [0,1], top-down MD3 UV space)
ATLAS_ZONES: dict[str, tuple[float, float, float, float]] = {
    "primary": (0.015, 0.485, 0.015, 0.485),      # Main body / hide / chassis
    "secondary": (0.515, 0.985, 0.015, 0.485),    # Carapace / apron / armor / limbs
    "bone_horn": (0.015, 0.485, 0.515, 0.985),    # Tusks / teeth / claws / spines / blades
    "weak_accent": (0.515, 0.985, 0.515, 0.985),  # Weakpoint / maw / eyes / lure / ember
}

# High-contrast Saturn / PSX gothic horror material presets (RGB in 0..1)
FINISHES: dict[str, dict[str, Any]] = {
    "abyssal_flesh": {
        "base": (0.29, 0.33, 0.39),
        "dark": (0.07, 0.09, 0.13),
        "hi": (0.64, 0.72, 0.78),
        "accent": (0.46, 0.13, 0.20),
        "pattern": "veins_sutures",
        "dither": 0.078,
    },
    "chitin_carapace": {
        "base": (0.19, 0.27, 0.24),
        "dark": (0.05, 0.08, 0.08),
        "hi": (0.54, 0.70, 0.58),
        "accent": (0.44, 0.32, 0.14),
        "pattern": "chitin_plates",
        "dither": 0.072,
    },
    "necrotic_skin": {
        "base": (0.53, 0.47, 0.39),
        "dark": (0.16, 0.11, 0.10),
        "hi": (0.78, 0.72, 0.61),
        "accent": (0.58, 0.12, 0.11),
        "pattern": "flayed_ribs",
        "dither": 0.082,
    },
    "rusted_iron": {
        "base": (0.34, 0.33, 0.35),
        "dark": (0.09, 0.09, 0.11),
        "hi": (0.70, 0.68, 0.66),
        "accent": (0.58, 0.24, 0.09),
        "pattern": "riveted_rust",
        "dither": 0.076,
    },
    "charred_ember": {
        "base": (0.14, 0.12, 0.12),
        "dark": (0.03, 0.03, 0.04),
        "hi": (0.34, 0.28, 0.25),
        "accent": (1.00, 0.46, 0.08),
        "pattern": "ember_cracks",
        "emissive_accent": 0.90,
        "dither": 0.068,
    },
    "bone_ivory": {
        "base": (0.77, 0.71, 0.58),
        "dark": (0.28, 0.22, 0.16),
        "hi": (0.96, 0.93, 0.83),
        "accent": (0.48, 0.26, 0.14),
        "pattern": "bone_grain",
        "dither": 0.070,
    },
    "toad_slime": {
        "base": (0.30, 0.38, 0.20),
        "dark": (0.09, 0.13, 0.06),
        "hi": (0.68, 0.76, 0.42),
        "accent": (0.68, 0.48, 0.14),
        "pattern": "warty_slime",
        "dither": 0.075,
    },
    "butcher_apron": {
        "base": (0.47, 0.39, 0.32),
        "dark": (0.14, 0.11, 0.09),
        "hi": (0.68, 0.60, 0.50),
        "accent": (0.54, 0.08, 0.08),
        "pattern": "stained_apron",
        "dither": 0.082,
    },
    "blood_maw": {
        "base": (0.56, 0.11, 0.12),
        "dark": (0.15, 0.02, 0.03),
        "hi": (0.88, 0.34, 0.30),
        "accent": (0.78, 0.58, 0.44),
        "pattern": "blood_socket",
        "dither": 0.072,
    },
    "sickly_glow": {
        "base": (0.22, 0.66, 0.58),
        "dark": (0.06, 0.20, 0.19),
        "hi": (0.78, 1.00, 0.88),
        "accent": (0.94, 0.86, 0.28),
        "pattern": "lure_crystal",
        "emissive_accent": 0.80,
        "dither": 0.064,
    },
    "fungal_mycelia": {
        "base": (0.58, 0.53, 0.45),
        "dark": (0.18, 0.16, 0.20),
        "hi": (0.84, 0.80, 0.72),
        "accent": (0.28, 0.46, 0.41),
        "pattern": "flayed_ribs",
        "dither": 0.076,
    },
    "tarnished_brass": {
        "base": (0.66, 0.51, 0.26),
        "dark": (0.20, 0.14, 0.06),
        "hi": (0.94, 0.82, 0.48),
        "accent": (0.20, 0.42, 0.36),
        "pattern": "riveted_rust",
        "dither": 0.070,
    },
    "void_shadow": {
        "base": (0.13, 0.13, 0.18),
        "dark": (0.03, 0.03, 0.05),
        "hi": (0.36, 0.38, 0.50),
        "accent": (0.58, 0.18, 0.32),
        "pattern": "veins_sutures",
        "dither": 0.080,
    },
}


def _hex_to_rgb01(val: Any) -> tuple[float, float, float] | None:
    if val is None:
        return None
    if isinstance(val, (list, tuple)) and len(val) >= 3:
        c = [float(x) for x in val[:3]]
        if max(c) > 1.0:
            c = [x / 255.0 for x in c]
        return (
            max(0.0, min(1.0, c[0])),
            max(0.0, min(1.0, c[1])),
            max(0.0, min(1.0, c[2])),
        )
    if isinstance(val, str):
        s = val.strip().lstrip("#")
        if len(s) == 6:
            return (
                int(s[0:2], 16) / 255.0,
                int(s[2:4], 16) / 255.0,
                int(s[4:6], 16) / 255.0,
            )
    return None


def _pixel_noise(h: int, w: int, grid_y: int, grid_x: int, rng: np.random.Generator) -> np.ndarray:
    """Nearest-neighbor blocky pixel noise in [0, 1] (zero blur)."""
    grid = rng.random((grid_y, grid_x), dtype=np.float32)
    yi = np.floor(np.linspace(0.0, grid_y, h, endpoint=False)).astype(np.int32) % grid_y
    xi = np.floor(np.linspace(0.0, grid_x, w, endpoint=False)).astype(np.int32) % grid_x
    return grid[yi[:, None], xi[None, :]]


def _crisp_fbm(h: int, w: int, rng: np.random.Generator, octaves: tuple[tuple[int, int, float], ...]) -> np.ndarray:
    """Multi-octave blocky noise with crisp pixel steps."""
    acc = np.zeros((h, w), dtype=np.float32)
    wsum = 0.0
    for gy, gx, wt in octaves:
        acc += _pixel_noise(h, w, gy, gx, rng) * wt
        wsum += wt
    return acc / max(wsum, 1e-6)


def quantize_rgb555_bayer(rgb: np.ndarray, dither_amt: float = 0.075) -> np.ndarray:
    """Apply bold 4x4 Bayer ordered dithering + strict RGB555 (5-bit/ch) quantization."""
    h, w, _ = rgb.shape
    bayer = np.tile(BAYER_4X4, (h // 4 + 1, w // 4 + 1))[:h, :w, None]
    d = np.clip(rgb + bayer * dither_amt, 0.0, 1.0)
    q = np.rint(d * 31.0) / 31.0
    return np.clip(q, 0.0, 1.0)


def _render_psx_tile(
    finish_name: str,
    size: int = 128,
    seed: int = 0,
    color_override: tuple[float, float, float] | None = None,
    accent_override: tuple[float, float, float] | None = None,
) -> np.ndarray:
    """Render one crisp Saturn/PSX tile (size x size x 3 float32 in [0,1])."""
    spec = dict(FINISHES.get(finish_name, FINISHES["necrotic_skin"]))
    base = np.array(color_override or spec["base"], dtype=np.float32)
    dark = np.array(spec["dark"], dtype=np.float32)
    hi = np.array(spec["hi"], dtype=np.float32)
    if color_override is not None:
        dark = np.clip(base * 0.30, 0.02, 1.0)
        hi = np.clip(base * 1.55 + 0.08, 0.0, 1.0)
    accent = np.array(accent_override or spec["accent"], dtype=np.float32)

    rng = np.random.default_rng((seed * 2654435761 + abs(hash(finish_name)) + 0x5A70) & 0xFFFFFFFF)
    h = w = size
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    u = xx / float(w)
    v = yy / float(h)

    n_coarse = _crisp_fbm(h, w, rng, ((4, 4, 0.55), (8, 8, 0.30), (16, 16, 0.15)))
    n_mid = _crisp_fbm(h, w, rng, ((16, 16, 0.55), (32, 32, 0.45)))
    n_grit = rng.random((h, w), dtype=np.float32)  # 1px PSX surface grit

    pat = spec["pattern"]
    shade = np.full((h, w), 0.50, dtype=np.float32)
    seam_mask = np.zeros((h, w), dtype=np.float32)
    hi_mask = np.zeros((h, w), dtype=np.float32)
    accent_mask = np.zeros((h, w), dtype=np.float32)

    if pat == "flayed_ribs":
        # Stark painted ribs / muscle bands + dark vertical suture line
        rib_phase = ((v * 6.0 + (n_coarse - 0.5) * 0.4) % 1.0)
        rib_hi = (rib_phase > 0.18) & (rib_phase < 0.46)
        rib_dark = (rib_phase <= 0.14) | (rib_phase >= 0.88)
        suture_x = np.abs(u - 0.50) < (1.6 / w)
        stitch_tick = (np.abs(u - 0.50) < (5.0 / w)) & (((yy.astype(np.int32) // 4) % 2) == 0)
        shade = 0.48 + 0.26 * rib_hi.astype(np.float32) - 0.32 * rib_dark.astype(np.float32)
        seam_mask = np.maximum(seam_mask, suture_x.astype(np.float32) * 0.95)
        hi_mask = np.maximum(hi_mask, (stitch_tick & ~suture_x).astype(np.float32) * 0.70)
        accent_mask = ((n_coarse > 0.56) & (n_mid > 0.42)).astype(np.float32) * 0.85

    elif pat == "veins_sutures":
        # Angular cracked vein web + stitched surgical seams
        vein = np.abs(np.sin((u * 3.0 + n_coarse * 1.4) * np.pi) * np.cos((v * 3.0 - n_coarse * 1.2) * np.pi))
        vein_line = (vein < 0.14).astype(np.float32)
        seam = ((np.abs((u * 2.0) % 1.0 - 0.04) < (1.5 / w)) | (np.abs((v * 2.0) % 1.0 - 0.04) < (1.5 / h))).astype(np.float32)
        shade = 0.45 + 0.30 * (n_coarse > 0.55).astype(np.float32) - 0.25 * (n_coarse < 0.32).astype(np.float32)
        seam_mask = np.maximum(seam * 0.90, vein_line * 0.45)
        accent_mask = np.clip(vein_line * 0.90 + ((n_mid > 0.76).astype(np.float32) * 0.45), 0.0, 1.0)

    elif pat == "chitin_plates":
        # Hard-edged overlapping angular carapace plates with crisp specular bevels
        pv = (v * 5.0 + (n_coarse - 0.5) * 0.18) % 1.0
        seam_mask = (pv < 0.10).astype(np.float32) * 0.95
        hi_mask = ((pv >= 0.10) & (pv < 0.24)).astype(np.float32) * 0.88
        shade = 0.52 + 0.24 * (1.0 - pv) - 0.28 * (pv > 0.78).astype(np.float32)
        accent_mask = ((pv > 0.22) & (pv < 0.40) & (n_mid > 0.48)).astype(np.float32) * 0.75

    elif pat == "riveted_rust":
        # Sharp iron armor panels, dark recessed seams, chunky pixel rivets & chipped oxide rust
        pu = (u * 3.0) % 1.0
        pv = (v * 3.0) % 1.0
        seam = ((pu < 0.06) | (pv < 0.06)).astype(np.float32)
        bevel = (((pu >= 0.06) & (pu < 0.13)) | ((pv >= 0.06) & (pv < 0.13))).astype(np.float32)
        # Pixel rivets along panel borders
        ru = np.abs(((u * 12.0 + 0.5) % 1.0) - 0.5)
        rv = np.abs(((v * 12.0 + 0.5) % 1.0) - 0.5)
        near_border = ((pu > 0.12) & (pu < 0.24)) | ((pv > 0.12) & (pv < 0.24))
        rivet = ((ru < 0.18) & (rv < 0.18) & near_border).astype(np.float32)
        rust = ((n_coarse * 0.65 + n_mid * 0.35) > 0.56).astype(np.float32)
        shade = 0.50 + 0.18 * (n_mid > 0.52).astype(np.float32) - 0.22 * (n_coarse < 0.35).astype(np.float32)
        seam_mask = seam * 0.95
        hi_mask = np.clip(bevel * 0.75 + rivet * 0.95, 0.0, 1.0)
        accent_mask = np.clip(rust * 0.92 + seam * 0.30, 0.0, 1.0)

    elif pat == "ember_cracks":
        # Jagged volcanic charcoal slabs split by bright pixel-lava fissures
        crack = np.abs(np.sin((u * 4.0 + n_coarse * 1.9) * np.pi) * np.sin((v * 4.0 + n_mid * 1.6) * np.pi))
        fissure = (crack < 0.16).astype(np.float32)
        core = (crack < 0.07).astype(np.float32)
        shade = 0.42 + 0.26 * (n_mid > 0.55).astype(np.float32) - 0.26 * (n_coarse < 0.35).astype(np.float32)
        seam_mask = ((crack >= 0.16) & (crack < 0.24)).astype(np.float32) * 0.85
        accent_mask = np.clip(fissure * 0.88 + core * 0.40, 0.0, 1.0)
        hi_mask = core * 0.75

    elif pat == "bone_grain":
        # Crisp longitudinal bone/tooth grooves + darkened root grime
        grain = _crisp_fbm(h, w, rng, ((16, 4, 0.55), (32, 8, 0.45)))
        grooves = (grain < 0.32).astype(np.float32)
        ridges = (grain > 0.70).astype(np.float32)
        root = (v > 0.68).astype(np.float32) * (0.65 + 0.35 * (n_mid > 0.45).astype(np.float32))
        shade = 0.58 + 0.24 * ridges - 0.28 * grooves
        seam_mask = grooves * 0.45
        hi_mask = ridges * 0.55
        accent_mask = root * 0.88

    elif pat == "warty_slime":
        # High-contrast blocky amphibian blotches + dark-ringed pustules
        pustule = np.zeros((h, w), dtype=np.float32)
        ring = np.zeros((h, w), dtype=np.float32)
        for _ in range(22):
            cx = float(rng.random())
            cy = float(rng.random())
            rad = float(rng.uniform(0.04, 0.09))
            du = np.minimum(np.abs(u - cx), 1.0 - np.abs(u - cx))
            dv = np.minimum(np.abs(v - cy), 1.0 - np.abs(v - cy))
            d = np.sqrt(du * du + dv * dv) / rad
            pustule = np.maximum(pustule, (d < 0.78).astype(np.float32))
            ring = np.maximum(ring, ((d >= 0.78) & (d < 1.15)).astype(np.float32))
        shade = 0.46 + 0.24 * (n_coarse > 0.55).astype(np.float32) - 0.20 * (n_coarse < 0.35).astype(np.float32)
        seam_mask = ring * 0.85
        accent_mask = np.clip(pustule * 0.90, 0.0, 1.0)
        hi_mask = ((pustule > 0.5) & (n_grit > 0.65)).astype(np.float32) * 0.65

    elif pat == "stained_apron":
        # Heavy cross-hatch cloth + crisp stitched seams + stark dried oxblood stains
        weave = (((yy.astype(np.int32) // 2) + (xx.astype(np.int32) // 2)) % 2).astype(np.float32)
        seam = (np.abs(u - 0.12) < (1.5 / w)).astype(np.float32)
        stitch = ((np.abs(u - 0.12) < (4.5 / w)) & (((yy.astype(np.int32) // 3) % 2) == 0)).astype(np.float32)
        splat = ((n_coarse * 0.65 + n_mid * 0.35) > 0.58).astype(np.float32) * (v > 0.22).astype(np.float32)
        shade = 0.48 + 0.10 * weave - 0.20 * (n_coarse < 0.32).astype(np.float32)
        seam_mask = seam * 0.90
        hi_mask = (stitch * (1.0 - seam)) * 0.65
        accent_mask = splat * 0.92

    elif pat == "blood_socket":
        # Dark recessed eye/maw socket border with raw sinew striations & wet highlight
        du = np.abs(u - 0.5)
        dv = np.abs(v - 0.5)
        diamond_d = du + dv
        socket_rim = ((diamond_d > 0.58) & (diamond_d < 0.72)).astype(np.float32)
        inner_core = (diamond_d < 0.30).astype(np.float32)
        shade = 0.46 + 0.24 * (n_mid > 0.52).astype(np.float32) - 0.30 * (diamond_d > 0.68).astype(np.float32)
        seam_mask = socket_rim * 0.92
        hi_mask = inner_core * 0.75
        accent_mask = ((n_mid > 0.60) & (diamond_d < 0.55)).astype(np.float32) * 0.75

    elif pat == "lure_crystal":
        # Faceted diamond bioluminescent crystal with dark facet edges
        du = np.abs(u - 0.5)
        dv = np.abs(v - 0.5)
        diamond_d = du + dv
        facet_edge = (np.abs(du - dv) < 0.03) | (np.abs(diamond_d - 0.42) < 0.035)
        core = (diamond_d < 0.36).astype(np.float32)
        shade = 0.52 + 0.34 * core - 0.30 * (diamond_d > 0.55).astype(np.float32)
        seam_mask = facet_edge.astype(np.float32) * 0.85
        accent_mask = core * 0.92
        hi_mask = (diamond_d < 0.18).astype(np.float32) * 0.95

    # Hard-stepped 4-band PSX shading (plus crisp 1px grit)
    shade = np.clip(shade + (n_grit - 0.5) * 0.16 - 0.14 * v, 0.0, 1.0)
    band = np.floor(shade * 4.0) / 3.0  # 4 crisp tonal steps

    t_col = band[..., None]
    col = np.where(
        t_col < 0.5,
        dark * (1.0 - 2.0 * t_col) + base * (2.0 * t_col),
        base * (2.0 - 2.0 * t_col) + hi * (2.0 * t_col - 1.0),
    )

    am = np.clip(accent_mask, 0.0, 1.0)[..., None]
    emissive = float(spec.get("emissive_accent", 0.0))
    if emissive > 0.0:
        col = col * (1.0 - am * 0.88) + accent * (am * (0.75 + emissive * 0.55))
    else:
        col = col * (1.0 - am * 0.82) + accent * (am * 0.82)

    # Apply crisp dark panel seams and stark specular highlight bands
    col = col * (1.0 - 0.78 * seam_mask[..., None]) + dark * (0.20 * seam_mask[..., None])
    col = np.clip(col + hi * (0.48 * hi_mask[..., None]), 0.0, 1.0)

    return quantize_rgb555_bayer(col, dither_amt=float(spec.get("dither", 0.075)))


def author_psx_atlas(
    primary_finish: str = "necrotic_skin",
    secondary_finish: str = "butcher_apron",
    bone_finish: str = "bone_ivory",
    accent_finish: str = "blood_maw",
    palette_override: dict[str, Any] | None = None,
    seed: int = 0,
    size: int = 256,
) -> np.ndarray:
    """Build a crisp 128x128 or 256x256 4-quadrant RGBA uint8 Saturn/PSX enemy atlas."""
    if size not in (128, 256):
        size = 256 if size > 192 else 128
    pal = palette_override or {}
    half = size // 2
    atlas = np.zeros((size, size, 4), dtype=np.uint8)
    atlas[..., 3] = 255

    tiles = [
        (0, 0, primary_finish, _hex_to_rgb01(pal.get("primary")), _hex_to_rgb01(pal.get("primary_accent")), seed + 1),
        (0, half, secondary_finish, _hex_to_rgb01(pal.get("secondary")), _hex_to_rgb01(pal.get("secondary_accent")), seed + 2),
        (half, 0, bone_finish, _hex_to_rgb01(pal.get("bone") or pal.get("bone_horn")), None, seed + 3),
        (half, half, accent_finish, _hex_to_rgb01(pal.get("accent") or pal.get("weakpoint")), None, seed + 4),
    ]
    for y0, x0, fin, c_ov, a_ov, s in tiles:
        rgb = _render_psx_tile(fin, size=half, seed=s, color_override=c_ov, accent_override=a_ov)
        atlas[y0 : y0 + half, x0 : x0 + half, :3] = np.rint(rgb * 255.0).astype(np.uint8)

    return atlas


def grade_psx_source_texture(
    rgba_u8: np.ndarray,
    finish: str = "necrotic_skin",
    palette_override: dict[str, Any] | None = None,
    blend: float = 0.32,
    seed: int = 0,
    target_size: int = 256,
) -> np.ndarray:
    """Downsample and grade a 3D CC0 source texture into a crisp 128x128/256x256 RGB555 Bayer PSX skin."""
    if target_size not in (128, 256):
        target_size = 256 if target_size > 192 else 128
    src = np.asarray(rgba_u8, dtype=np.uint8)
    if src.ndim == 2:
        src = np.stack([src, src, src, np.full_like(src, 255)], axis=-1)
    elif src.shape[2] == 3:
        src = np.concatenate([src, np.full(src.shape[:2] + (1,), 255, dtype=np.uint8)], axis=-1)

    sh, sw = src.shape[:2]
    if sh != target_size or sw != target_size:
        yi = np.floor(np.linspace(0, sh - 1, target_size)).astype(np.int32)
        xi = np.floor(np.linspace(0, sw - 1, target_size)).astype(np.int32)
        src = src[yi[:, None], xi[None, :]]

    rgb = src[..., :3].astype(np.float32) / 255.0
    alpha = src[..., 3:4]

    pal = palette_override or {}
    c_ov = _hex_to_rgb01(pal.get("primary"))
    a_ov = _hex_to_rgb01(pal.get("accent"))
    overlay = _render_psx_tile(finish, size=target_size, seed=seed, color_override=c_ov, accent_override=a_ov)

    # High-contrast Saturn/PSX horror grade + gritty 1px noise
    luma = (0.299 * rgb[..., 0] + 0.587 * rgb[..., 1] + 0.114 * rgb[..., 2])[..., None]
    desat = rgb * 0.80 + luma * 0.20
    graded = np.clip((desat - 0.48) * 1.28 + 0.45, 0.0, 1.0)
    rng = np.random.default_rng((seed * 1103515245 + 12345) & 0xFFFFFFFF)
    grit = (rng.random((target_size, target_size, 1), dtype=np.float32) - 0.5) * 0.09
    blended = np.clip(graded * (1.0 - blend) + (graded * overlay * 1.50 + overlay * 0.22) * blend + grit, 0.0, 1.0)

    q = quantize_rgb555_bayer(blended, dither_amt=0.078)
    out = np.empty((target_size, target_size, 4), dtype=np.uint8)
    out[..., :3] = np.rint(q * 255.0).astype(np.uint8)
    out[..., 3:4] = alpha
    return out


def save_hashed_tga(skins_dir: str | Path, rgba_u8: np.ndarray, prefix: str = "") -> tuple[Path, str]:
    """Write an uncompressed 32-bit top-left TGA into `skins_dir` and return `(path, 'skins/<name>.tga')`."""
    arr = np.asarray(rgba_u8, dtype=np.uint8)
    if arr.ndim != 3 or arr.shape[2] not in (3, 4):
        raise ValueError(f"Expected (H, W, 3|4) uint8 image, got {arr.shape}")
    h, w, c = arr.shape
    rgba = arr if c == 4 else np.concatenate([arr, np.full((h, w, 1), 255, dtype=np.uint8)], axis=-1)
    bgra = rgba[..., [2, 1, 0, 3]]
    header = struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, w, h, 32, 0x28)
    payload = header + bgra.tobytes()
    digest = hashlib.sha256(payload).hexdigest()[:12]
    fname = f"{prefix}_{digest}.tga" if prefix else f"{digest}.tga"
    out_dir = Path(skins_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    out_path = out_dir / fname
    if not out_path.is_file():
        out_path.write_bytes(payload)
    return out_path, f"skins/{fname}"
