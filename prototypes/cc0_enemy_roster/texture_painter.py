#!/usr/bin/env python3
"""Procedural painterly 512x512 TGA enemy texture author (pure NumPy, Blender 5.4 compatible).

Supports organic horror / gothic / mutant finishes with baked curvature, height & AO shading,
5-bit color quantization, and subtle 4x4 Bayer dithering:
  - abyssal_flesh   : wet abyssal flesh, dark veins, mucoid specular sheen
  - chitin_carapace : iridescent beetle/arachnid carapace plates, crevice grime
  - necrotic_skin   : pale parchment / flayed skin, oxblood sinew striations
  - rusted_iron     : forged kiru-bot iron, oxide streaks, verdigris & rivets
  - charred_ember   : cracked volcanic charcoal hide with glowing molten fissures
  - bone_ivory      : chalky bone/ivory tusks, teeth, spines, marrow striations
  - toad_slime      : mottled warty amphibian hide with pustules & wet shine
  - butcher_apron   : stained waxed linen/leather apron with dried oxblood splatter
  - blood_maw       : raw interior flesh / gums / sinew for jaws & wounds
  - sickly_glow     : bioluminescent infirmary teal / toxic amber lure & weakpoints
  - fungal_mycelia  : pale damp mycelium gill folds & bruised spore caps
  - tarnished_brass : corroded altar brass / reliquary trim
  - void_shadow     : oil-slick abyssal shadow hide with faint indigo rim

Also provides `grade_source_texture()` to harmonize existing 3D CC0 source textures into
the cohesive dark-gothic MD3 palette while preserving original artist brushwork.
"""
from __future__ import annotations

import hashlib
import struct
from pathlib import Path
from typing import Any

import numpy as np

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

# 4-quadrant 512x512 Enemy Atlas UV zones (u in [0,1], v in [0,1], top-down MD3 UV space)
ATLAS_ZONES: dict[str, tuple[float, float, float, float]] = {
    "primary": (0.015, 0.485, 0.015, 0.485),      # Main body / hide / chassis
    "secondary": (0.515, 0.985, 0.015, 0.485),    # Carapace / apron / armor / limbs
    "bone_horn": (0.015, 0.485, 0.515, 0.985),    # Tusks / teeth / claws / spines / blades
    "weak_accent": (0.515, 0.985, 0.515, 0.985),  # Weakpoint / maw / eyes / lure / ember
}

# Material preset definitions (RGB in 0..1)
FINISHES: dict[str, dict[str, Any]] = {
    "abyssal_flesh": {
        "base": (0.31, 0.34, 0.39),
        "dark": (0.11, 0.13, 0.17),
        "hi": (0.60, 0.66, 0.72),
        "accent": (0.36, 0.14, 0.19),   # bruised mauve veins
        "pattern": "veins_wet",
        "spec": 0.34,
        "rough": 0.30,
        "dither": 0.032,
    },
    "chitin_carapace": {
        "base": (0.20, 0.27, 0.25),
        "dark": (0.07, 0.10, 0.10),
        "hi": (0.48, 0.62, 0.54),       # iridescent olive-teal sheen
        "accent": (0.34, 0.27, 0.15),   # amber chitin edge
        "pattern": "chitin_plates",
        "spec": 0.42,
        "rough": 0.25,
        "dither": 0.030,
    },
    "necrotic_skin": {
        "base": (0.52, 0.47, 0.40),
        "dark": (0.23, 0.17, 0.15),
        "hi": (0.72, 0.67, 0.58),
        "accent": (0.48, 0.13, 0.12),   # raw flayed oxblood sinew
        "pattern": "flayed_sinew",
        "spec": 0.18,
        "rough": 0.55,
        "dither": 0.036,
    },
    "rusted_iron": {
        "base": (0.33, 0.32, 0.33),
        "dark": (0.13, 0.12, 0.13),
        "hi": (0.64, 0.62, 0.60),
        "accent": (0.49, 0.23, 0.11),   # iron oxide rust
        "pattern": "riveted_rust",
        "spec": 0.30,
        "rough": 0.40,
        "dither": 0.034,
    },
    "charred_ember": {
        "base": (0.15, 0.13, 0.13),
        "dark": (0.05, 0.04, 0.05),
        "hi": (0.32, 0.27, 0.25),
        "accent": (0.96, 0.44, 0.11),   # glowing molten ember fissures
        "pattern": "ember_cracks",
        "spec": 0.22,
        "rough": 0.60,
        "emissive_accent": 0.85,
        "dither": 0.028,
    },
    "bone_ivory": {
        "base": (0.76, 0.71, 0.60),
        "dark": (0.38, 0.32, 0.24),
        "hi": (0.93, 0.90, 0.81),
        "accent": (0.46, 0.29, 0.18),   # stained root / marrow
        "pattern": "bone_grain",
        "spec": 0.24,
        "rough": 0.45,
        "dither": 0.030,
    },
    "toad_slime": {
        "base": (0.32, 0.38, 0.22),
        "dark": (0.13, 0.17, 0.09),
        "hi": (0.64, 0.70, 0.44),
        "accent": (0.58, 0.44, 0.18),   # pustule ochre
        "pattern": "warty_slime",
        "spec": 0.40,
        "rough": 0.22,
        "dither": 0.032,
    },
    "butcher_apron": {
        "base": (0.46, 0.39, 0.33),
        "dark": (0.20, 0.16, 0.14),
        "hi": (0.64, 0.57, 0.49),
        "accent": (0.44, 0.09, 0.08),   # dried oxblood splatter
        "pattern": "stained_apron",
        "spec": 0.16,
        "rough": 0.62,
        "dither": 0.036,
    },
    "blood_maw": {
        "base": (0.52, 0.12, 0.13),
        "dark": (0.21, 0.04, 0.05),
        "hi": (0.82, 0.32, 0.30),
        "accent": (0.72, 0.54, 0.44),   # wet tendons
        "pattern": "veins_wet",
        "spec": 0.42,
        "rough": 0.20,
        "dither": 0.030,
    },
    "sickly_glow": {
        "base": (0.26, 0.62, 0.56),
        "dark": (0.09, 0.26, 0.24),
        "hi": (0.74, 0.96, 0.86),
        "accent": (0.88, 0.82, 0.34),
        "pattern": "lure_glow",
        "spec": 0.35,
        "rough": 0.25,
        "emissive_accent": 0.70,
        "dither": 0.025,
    },
    "fungal_mycelia": {
        "base": (0.56, 0.52, 0.46),
        "dark": (0.23, 0.21, 0.24),
        "hi": (0.80, 0.77, 0.70),
        "accent": (0.31, 0.43, 0.39),   # infirmary teal spore bruise
        "pattern": "flayed_sinew",
        "spec": 0.15,
        "rough": 0.65,
        "dither": 0.034,
    },
    "tarnished_brass": {
        "base": (0.63, 0.50, 0.28),
        "dark": (0.27, 0.20, 0.10),
        "hi": (0.88, 0.77, 0.49),
        "accent": (0.23, 0.38, 0.33),   # verdigris patina
        "pattern": "riveted_rust",
        "spec": 0.38,
        "rough": 0.32,
        "dither": 0.030,
    },
    "void_shadow": {
        "base": (0.14, 0.14, 0.18),
        "dark": (0.05, 0.05, 0.07),
        "hi": (0.33, 0.34, 0.44),
        "accent": (0.48, 0.19, 0.30),
        "pattern": "veins_wet",
        "spec": 0.28,
        "rough": 0.35,
        "dither": 0.034,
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


def _value_noise(h: int, w: int, grid_y: int, grid_x: int, rng: np.random.Generator) -> np.ndarray:
    """Tileable bilinear value noise in [0, 1]."""
    grid = rng.random((grid_y, grid_x), dtype=np.float32)
    yy = np.linspace(0.0, grid_y, h, endpoint=False, dtype=np.float32)
    xx = np.linspace(0.0, grid_x, w, endpoint=False, dtype=np.float32)
    y0 = np.floor(yy).astype(np.int32) % grid_y
    x0 = np.floor(xx).astype(np.int32) % grid_x
    y1 = (y0 + 1) % grid_y
    x1 = (x0 + 1) % grid_x
    fy = (yy - np.floor(yy))[:, None]
    fx = (xx - np.floor(xx))[None, :]
    # Smoothstep
    fy = fy * fy * (3.0 - 2.0 * fy)
    fx = fx * fx * (3.0 - 2.0 * fx)
    c00 = grid[y0[:, None], x0[None, :]]
    c10 = grid[y0[:, None], x1[None, :]]
    c01 = grid[y1[:, None], x0[None, :]]
    c11 = grid[y1[:, None], x1[None, :]]
    top = c00 * (1.0 - fx) + c10 * fx
    bot = c01 * (1.0 - fx) + c11 * fx
    return top * (1.0 - fy) + bot * fy


def _fbm(h: int, w: int, rng: np.random.Generator, octaves: tuple[tuple[int, int, float], ...]) -> np.ndarray:
    acc = np.zeros((h, w), dtype=np.float32)
    wsum = 0.0
    for gy, gx, wt in octaves:
        acc += _value_noise(h, w, gy, gx, rng) * wt
        wsum += wt
    return acc / max(wsum, 1e-6)


def _quantize_dither(rgb: np.ndarray, bits: int = 5, dither_amt: float = 0.032) -> np.ndarray:
    """Apply subtle 4x4 Bayer dither and 5-bit quantization (retro MD3/PS1 feel)."""
    h, w, _ = rgb.shape
    bayer = np.tile(BAYER_4X4, (h // 4 + 1, w // 4 + 1))[:h, :w, None]
    d = np.clip(rgb + bayer * dither_amt, 0.0, 1.0)
    levels = float((1 << bits) - 1)
    q = np.rint(d * levels) / levels
    return np.clip(q, 0.0, 1.0)


def _render_finish_tile(
    finish_name: str,
    size: int = 256,
    seed: int = 0,
    color_override: tuple[float, float, float] | None = None,
    accent_override: tuple[float, float, float] | None = None,
) -> np.ndarray:
    """Render a single painterly tile (H, W, 3) float32 in [0, 1] with height/curvature/AO."""
    spec = dict(FINISHES.get(finish_name, FINISHES["necrotic_skin"]))
    base = np.array(color_override or spec["base"], dtype=np.float32)
    dark = np.array(spec["dark"], dtype=np.float32)
    hi = np.array(spec["hi"], dtype=np.float32)
    if color_override is not None:
        dark = np.clip(base * 0.42, 0.02, 1.0)
        hi = np.clip(base * 1.48 + 0.08, 0.0, 1.0)
    accent = np.array(accent_override or spec["accent"], dtype=np.float32)

    rng = np.random.default_rng((seed * 2654435761 + abs(hash(finish_name))) & 0xFFFFFFFF)
    h = w = size
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    u = xx / float(w)
    v = yy / float(h)

    n_broad = _fbm(h, w, rng, ((4, 4, 0.55), (8, 8, 0.30), (16, 16, 0.15)))
    n_fine = _fbm(h, w, rng, ((16, 16, 0.50), (32, 32, 0.35), (64, 64, 0.15)))
    n_warp = _fbm(h, w, rng, ((6, 6, 0.65), (12, 12, 0.35)))

    pat = spec["pattern"]
    height = n_broad * 0.65 + n_fine * 0.35
    accent_mask = np.zeros((h, w), dtype=np.float32)

    if pat == "veins_wet":
        # Organic branching veins + wet highlight ripples
        ridge = 1.0 - np.abs(np.sin((u * 3.0 + n_warp * 1.6) * np.pi) * np.cos((v * 2.5 - n_broad * 1.4) * np.pi))
        veins = np.clip((ridge - 0.78) / 0.22, 0.0, 1.0) ** 1.6
        accent_mask = veins * 0.85 + np.clip(n_broad - 0.62, 0.0, 1.0) * 0.45
        height = height * 0.75 + veins * 0.25

    elif pat == "chitin_plates":
        # Segmented horizontal overlapping carapace plates with dark seams
        plate_v = (v * 5.0 + n_warp * 0.35) % 1.0
        seam = np.exp(-((plate_v - 0.06) ** 2) / 0.0025)
        bevel = np.clip(1.0 - np.abs(plate_v - 0.18) * 5.0, 0.0, 1.0)
        height = np.clip(0.55 + 0.30 * bevel - 0.50 * seam + (n_fine - 0.5) * 0.18, 0.0, 1.0)
        accent_mask = np.clip(bevel * 0.55 + (1.0 - plate_v) * 0.25 * n_broad, 0.0, 1.0)

    elif pat == "flayed_sinew":
        # Longitudinal fibrous muscle/skin striations + dark bruised patches
        fib = _fbm(h, w, rng, ((6, 24, 0.55), (12, 48, 0.30), (24, 64, 0.15)))
        bruise = np.clip((n_broad - 0.52) / 0.35, 0.0, 1.0)
        height = np.clip(fib * 0.65 + n_broad * 0.35, 0.0, 1.0)
        accent_mask = np.clip(bruise * 0.85 * (0.45 + 0.55 * fib), 0.0, 1.0)

    elif pat == "riveted_rust":
        # Forged iron plates, vertical rust streaks, panel seams, and rivets
        seam_u = np.exp(-(((u * 3.0) % 1.0 - 0.03) ** 2) / 0.0012)
        seam_v = np.exp(-(((v * 3.0) % 1.0 - 0.03) ** 2) / 0.0012)
        seams = np.clip(seam_u + seam_v, 0.0, 1.0)
        # Rivets near seams
        ru = ((u * 12.0 + 0.5) % 1.0) - 0.5
        rv = ((v * 12.0 + 0.5) % 1.0) - 0.5
        rivet_grid = np.exp(-(ru * ru + rv * rv) / 0.035)
        near_seam = np.clip(
            np.exp(-(((u * 3.0) % 1.0 - 0.10) ** 2) / 0.004)
            + np.exp(-(((v * 3.0) % 1.0 - 0.10) ** 2) / 0.004),
            0.0,
            1.0,
        )
        rivets = rivet_grid * near_seam
        streak = _fbm(h, w, rng, ((4, 16, 0.6), (8, 32, 0.4)))
        rust = np.clip((streak * 0.65 + n_broad * 0.55 - 0.56) / 0.35, 0.0, 1.0)
        height = np.clip(0.55 + 0.35 * rivets - 0.45 * seams + (n_fine - 0.5) * 0.22, 0.0, 1.0)
        accent_mask = np.clip(rust * 0.90 + seams * 0.35, 0.0, 1.0)

    elif pat == "ember_cracks":
        # Cracked volcanic crust with bright glowing lava fissures
        crack_f = np.abs(np.sin((u * 4.5 + n_warp * 2.2) * np.pi) * np.sin((v * 4.5 + n_broad * 2.0) * np.pi))
        fissure = np.clip((0.18 - crack_f) / 0.18, 0.0, 1.0) ** 1.5
        height = np.clip(0.65 - fissure * 0.55 + (n_fine - 0.5) * 0.30, 0.0, 1.0)
        accent_mask = np.clip(fissure * 1.15, 0.0, 1.0)

    elif pat == "bone_grain":
        # Longitudinal ivory/bone marrow lines & darkened root gradient
        grain = _fbm(h, w, rng, ((24, 6, 0.55), (48, 12, 0.30), (64, 16, 0.15)))
        root_stain = np.clip((v - 0.65) / 0.35, 0.0, 1.0) * (0.5 + 0.5 * n_broad)
        height = np.clip(grain * 0.55 + n_broad * 0.30 + 0.15, 0.0, 1.0)
        accent_mask = np.clip(root_stain * 0.85 + (1.0 - grain) * 0.20, 0.0, 1.0)

    elif pat == "warty_slime":
        # Organic pustules / warts with dark pore rings
        bumps = np.zeros((h, w), dtype=np.float32)
        rings = np.zeros((h, w), dtype=np.float32)
        for _ in range(28):
            cx = float(rng.random())
            cy = float(rng.random())
            rad = float(rng.uniform(0.035, 0.085))
            du = np.minimum(np.abs(u - cx), 1.0 - np.abs(u - cx))
            dv = np.minimum(np.abs(v - cy), 1.0 - np.abs(v - cy))
            d2 = (du * du + dv * dv) / (rad * rad)
            b = np.exp(-d2 * 1.8)
            r = np.exp(-((np.sqrt(d2) - 0.95) ** 2) / 0.09)
            bumps = np.maximum(bumps, b)
            rings = np.maximum(rings, r)
        height = np.clip(0.42 + bumps * 0.52 - rings * 0.22 + (n_fine - 0.5) * 0.16, 0.0, 1.0)
        accent_mask = np.clip(bumps * 0.85 + (n_broad - 0.55) * 0.4, 0.0, 1.0)

    elif pat == "stained_apron":
        # Heavy cloth weave + stitched seam + dried oxblood splatter
        weave = 0.5 + 0.25 * np.sin(u * 96.0 * np.pi) * np.sin(v * 96.0 * np.pi)
        splat = np.clip((n_broad * 0.7 + n_warp * 0.5 - 0.62) / 0.28, 0.0, 1.0)
        drip = np.clip((v - 0.30) * 1.3, 0.0, 1.0) * splat
        stitch = np.exp(-(((u - 0.08) ** 2) / 0.0005)) * (0.5 + 0.5 * np.sin(v * 40.0 * np.pi))
        height = np.clip(0.50 + (weave - 0.5) * 0.18 + stitch * 0.25 + (n_fine - 0.5) * 0.20, 0.0, 1.0)
        accent_mask = np.clip(drip * 0.95 + splat * 0.35, 0.0, 1.0)

    elif pat == "lure_glow":
        # Radial bioluminescent core with organic vein web
        du = u - 0.5
        dv = v - 0.5
        rad = np.sqrt(du * du + dv * dv)
        core = np.exp(-(rad * rad) / 0.14)
        height = np.clip(0.50 + core * 0.45 + (n_fine - 0.5) * 0.15, 0.0, 1.0)
        accent_mask = np.clip(core * 0.9 + n_broad * 0.25, 0.0, 1.0)

    # Compute curvature / fake normal shading & ambient occlusion from height field
    gy = np.roll(height, -1, axis=0) - np.roll(height, 1, axis=0)
    gx = np.roll(height, -1, axis=1) - np.roll(height, 1, axis=1)
    # Laplacians for cavity/ridge curvature
    lap = (
        np.roll(height, 1, axis=0)
        + np.roll(height, -1, axis=0)
        + np.roll(height, 1, axis=1)
        + np.roll(height, -1, axis=1)
        - 4.0 * height
    )
    curvature = np.clip(-lap * 3.5, -0.35, 0.35)
    # Directional top-left painterly key light + vertical AO gradient (darker at bottom)
    ndotl = np.clip(0.68 + (-gx * 2.2 - gy * 2.6), 0.25, 1.25)
    ao = np.clip(0.76 + 0.28 * height - 0.16 * v + curvature * 0.45, 0.42, 1.15)
    spec_lobe = np.clip(ndotl - 0.82, 0.0, 1.0) ** 2.2 * float(spec.get("spec", 0.22))

    # Compose color: dark -> base -> hi driven by height & AO, then blend accent
    t_col = np.clip(height * 0.85 + curvature * 0.5, 0.0, 1.0)[..., None]
    col = np.where(
        t_col < 0.5,
        dark * (1.0 - 2.0 * t_col) + base * (2.0 * t_col),
        base * (2.0 - 2.0 * t_col) + hi * (2.0 * t_col - 1.0),
    )
    am = np.clip(accent_mask, 0.0, 1.0)[..., None]
    emissive = float(spec.get("emissive_accent", 0.0))
    if emissive > 0.0:
        lit = col * (ao * (0.65 + 0.35 * ndotl))[..., None] + hi * spec_lobe[..., None]
        col = lit * (1.0 - am * 0.85) + accent * (am * (0.65 + emissive * 0.65))
    else:
        col = col * (1.0 - am * 0.78) + accent * (am * 0.78)
        col = col * (ao * (0.62 + 0.38 * ndotl))[..., None] + hi * spec_lobe[..., None]

    # Subtle tile-edge bleed vignette (very gentle so UV seams stay clean)
    return _quantize_dither(np.clip(col, 0.0, 1.0), bits=5, dither_amt=float(spec.get("dither", 0.032)))


def author_enemy_atlas(
    primary_finish: str = "necrotic_skin",
    secondary_finish: str = "butcher_apron",
    bone_finish: str = "bone_ivory",
    accent_finish: str = "blood_maw",
    palette_override: dict[str, Any] | None = None,
    seed: int = 0,
    size: int = 512,
) -> np.ndarray:
    """Build a 512x512 4-quadrant RGBA uint8 enemy atlas.

    `palette_override` may contain hex or [r,g,b] entries for keys:
      `primary`, `secondary`, `bone`, `accent` (or `weakpoint`).
    """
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
        rgb = _render_finish_tile(fin, size=half, seed=s, color_override=c_ov, accent_override=a_ov)
        atlas[y0 : y0 + half, x0 : x0 + half, :3] = np.rint(rgb * 255.0).astype(np.uint8)

    return atlas


def grade_source_texture(
    rgba_u8: np.ndarray,
    finish: str = "necrotic_skin",
    palette_override: dict[str, Any] | None = None,
    blend: float = 0.30,
    seed: int = 0,
    target_size: int = 512,
) -> np.ndarray:
    """Grade/blend an existing 3D CC0 source texture into the dark-gothic MD3 palette.

    Preserves original artist brushwork while unifying contrast, adding organic grime/patina,
    and applying 5-bit quantization + subtle Bayer dither.
    """
    src = np.asarray(rgba_u8, dtype=np.uint8)
    if src.ndim == 2:
        src = np.stack([src, src, src, np.full_like(src, 255)], axis=-1)
    elif src.shape[2] == 3:
        src = np.concatenate([src, np.full(src.shape[:2] + (1,), 255, dtype=np.uint8)], axis=-1)

    # Nearest/area resize to target_size x target_size using pure NumPy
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
    overlay = _render_finish_tile(finish, size=target_size, seed=seed, color_override=c_ov, accent_override=a_ov)

    # Slightly desaturate & deepen darks for cohesive gothic lighting
    luma = (0.299 * rgb[..., 0] + 0.587 * rgb[..., 1] + 0.114 * rgb[..., 2])[..., None]
    desat = rgb * 0.84 + luma * 0.16
    # Gentle S-curve contrast
    graded = np.clip((desat - 0.5) * 1.12 + 0.48, 0.0, 1.0)
    # Soft-light style blend with procedural finish patina
    blended = np.clip(graded * (1.0 - blend) + (graded * overlay * 1.45 + overlay * 0.25) * blend, 0.0, 1.0)

    q = _quantize_dither(blended, bits=5, dither_amt=0.028)
    out = np.empty((target_size, target_size, 4), dtype=np.uint8)
    out[..., :3] = np.rint(q * 255.0).astype(np.uint8)
    out[..., 3:4] = alpha
    return out


def write_tga(path: str | Path, rgba_u8: np.ndarray) -> str:
    """Write uncompressed 32-bit top-left TGA (MD3 compatible, pure stdlib + NumPy)."""
    arr = np.asarray(rgba_u8, dtype=np.uint8)
    if arr.ndim != 3 or arr.shape[2] not in (3, 4):
        raise ValueError(f"Expected (H, W, 3|4) uint8 image, got {arr.shape}")
    h, w, c = arr.shape
    if c == 3:
        rgba = np.concatenate([arr, np.full((h, w, 1), 255, dtype=np.uint8)], axis=-1)
    else:
        rgba = arr
    # TGA stores BGRA; descriptor 0x28 = top-left origin + 8 alpha bits
    bgra = rgba[..., [2, 1, 0, 3]]
    header = struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, w, h, 32, 0x28)
    payload = header + bgra.tobytes()
    out_path = Path(path)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_bytes(payload)
    return hashlib.sha256(payload).hexdigest()[:12]


def save_hashed_tga(skins_dir: str | Path, rgba_u8: np.ndarray, prefix: str = "") -> tuple[Path, str]:
    """Write a content-hashed TGA into `skins_dir` and return `(path, 'skins/<name>.tga')`."""
    arr = np.asarray(rgba_u8, dtype=np.uint8)
    h, w, c = arr.shape
    if c == 3:
        rgba = np.concatenate([arr, np.full((h, w, 1), 255, dtype=np.uint8)], axis=-1)
    else:
        rgba = arr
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
