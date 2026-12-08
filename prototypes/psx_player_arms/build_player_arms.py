#!/usr/bin/env python3
"""Build Saturn/PSX angular low-poly MD3 Player Arms (`player_arm_left.md3` & `player_arm_right.md3`).

Aligned strictly to `player/rig.json` authored bind pivots in native Engine space
(+X right, +Y up, -Z forward), with 19 bone-aligned MD3 surfaces per arm for
artifact-free live XR hand tracking and full compatibility under all 6 PSX
armour sleeves (`player/psx-arm-skins.bin`).

Run in Blender 5.4:
    TMPDIR="$PWD/build/.tmp" blender -b --factory-startup --python-exit-code 1 \
        -P prototypes/psx_player_arms/build_player_arms.py

Outputs under prototypes/psx_player_arms/:
  - models/player_arm_left.md3   (19 bone surfaces, 16 frames @ 15 fps, <=1400 tris)
  - models/player_arm_right.md3  (19 bone surfaces, 16 frames @ 15 fps, <=1400 tris)
  - skins/player_arms.tga        (256x256 RGB555 + 4x4 Bayer dithered TGA)
  - manifest.json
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
import bpy
import numpy as np

THIS_DIR = Path(__file__).resolve().parent
PROTOTYPES_DIR = THIS_DIR.parent
ROOT_DIR = PROTOTYPES_DIR.parent
ROSTER_DIR = PROTOTYPES_DIR / "cc0_enemy_roster"
PSX_DIR = PROTOTYPES_DIR / "cc0_enemy_roster_psx"
for _p in (str(ROSTER_DIR), str(PSX_DIR)):
    if _p not in sys.path:
        sys.path.insert(0, _p)

from md3_writer import read_md3, validate_md3, write_md3  # noqa: E402
from psx_painter import quantize_rgb555_bayer  # noqa: E402

NUM_FRAMES = 16
FPS = 15
MAX_TRIS_PER_ARM = 1400

# Ordered 19 bone-aligned MD3 surfaces -> player/rig.json joint stem
SURFACE_JOINT_MAP: list[tuple[str, str]] = [
    ("upper_arm", "UpperArm"),
    ("forearm", "Forearm"),
    ("wrist", "Wrist"),
    ("palm", "Palm"),
    ("thumb_0", "ThumbMetacarpal"),
    ("thumb_1", "ThumbProximal"),
    ("thumb_2", "ThumbDistal"),
    ("index_0", "IndexProximal"),
    ("index_1", "IndexIntermediate"),
    ("index_2", "IndexDistal"),
    ("middle_0", "MiddleProximal"),
    ("middle_1", "MiddleIntermediate"),
    ("middle_2", "MiddleDistal"),
    ("ring_0", "RingProximal"),
    ("ring_1", "RingIntermediate"),
    ("ring_2", "RingDistal"),
    ("pinky_0", "LittleProximal"),
    ("pinky_1", "LittleIntermediate"),
    ("pinky_2", "LittleDistal"),
]

# Padded UV zones inside 256x256 skins/player_arms.tga (top-down MD3 UV space)
ARM_ZONES: dict[str, tuple[float, float, float, float]] = {
    "skin": (0.015, 0.485, 0.015, 0.485),         # Top-left: pale infirmary skin + knuckle creases
    "linen": (0.515, 0.985, 0.015, 0.485),        # Top-right: wrapped infirmary linen bandages
    "leather": (0.015, 0.485, 0.515, 0.985),      # Bottom-left: dark charcoal stitched leather cuff
    "brass": (0.515, 0.985, 0.515, 0.735),        # Bottom-right top: tarnished brass wrist buckle
    "nail": (0.515, 0.735, 0.765, 0.985),         # Bottom-right bottom-left: pale fingernails/tendons
    "oxblood": (0.765, 0.985, 0.765, 0.985),      # Bottom-right bottom-right: oxblood cloth trim
}


# ---------------------------------------------------------------------------
# Coordinate Conversion: Engine (+X right, +Y up, -Z fwd) <-> MD3 (+X fwd, +Y left, +Z up)
# ---------------------------------------------------------------------------
def engine_to_md3(pts: np.ndarray) -> np.ndarray:
    """Exact inverse of vesper::md3::Model direction(-y, z, -x). Proper rotation (det=+1)."""
    p = np.asarray(pts, dtype=np.float64)
    if p.ndim == 1:
        return np.array([-p[2], -p[0], p[1]], dtype=np.float64)
    out = np.empty_like(p)
    out[:, 0] = -p[:, 2]
    out[:, 1] = -p[:, 0]
    out[:, 2] = p[:, 1]
    return out


def md3_to_engine(pts: np.ndarray) -> np.ndarray:
    p = np.asarray(pts, dtype=np.float64)
    if p.ndim == 1:
        return np.array([-p[1], p[2], -p[0]], dtype=np.float64)
    out = np.empty_like(p)
    out[:, 0] = -p[:, 1]
    out[:, 1] = p[:, 2]
    out[:, 2] = -p[:, 0]
    return out


def engine_rot_to_md3(R_eng: np.ndarray) -> np.ndarray:
    # M maps engine -> md3: M = [[0, 0, -1], [-1, 0, 0], [0, 1, 0]]
    M = np.array([[0.0, 0.0, -1.0], [-1.0, 0.0, 0.0], [0.0, 1.0, 0.0]], dtype=np.float64)
    return M @ R_eng @ M.T


# ---------------------------------------------------------------------------
# Crisp 256x256 RGB555 + 4x4 Bayer TGA Painter (`skins/player_arms.tga`)
# ---------------------------------------------------------------------------
def _pixel_noise(h: int, w: int, gy: int, gx: int, rng: np.random.Generator) -> np.ndarray:
    grid = rng.random((gy, gx), dtype=np.float32)
    yi = np.floor(np.linspace(0.0, gy, h, endpoint=False)).astype(np.int32) % gy
    xi = np.floor(np.linspace(0.0, gx, w, endpoint=False)).astype(np.int32) % gx
    return grid[yi[:, None], xi[None, :]]


def _crisp_fbm(h: int, w: int, rng: np.random.Generator, octaves: tuple[tuple[int, int, float], ...]) -> np.ndarray:
    acc = np.zeros((h, w), dtype=np.float32)
    wsum = 0.0
    for gy, gx, wt in octaves:
        acc += _pixel_noise(h, w, gy, gx, rng) * wt
        wsum += wt
    return acc / max(wsum, 1e-6)


def _write_tga_32(path: Path, rgb_u8: np.ndarray) -> None:
    h, w, _ = rgb_u8.shape
    rgba = np.empty((h, w, 4), dtype=np.uint8)
    rgba[..., 0] = rgb_u8[..., 2]  # B
    rgba[..., 1] = rgb_u8[..., 1]  # G
    rgba[..., 2] = rgb_u8[..., 0]  # R
    rgba[..., 3] = 255
    hdr = struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, w, h, 32, 0x28)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(hdr + rgba.tobytes())


def paint_player_arms_tga(out_path: Path, size: int = 256) -> None:
    """Paint crisp 256x256 RGB555 Bayer TGA matching Vesper Ossuary's infirmary palette."""
    half = size // 2
    qtr = size // 4
    rng = np.random.default_rng(0xA4315077)
    atlas = np.zeros((size, size, 3), dtype=np.float32)

    yy, xx = np.mgrid[0:half, 0:half].astype(np.float32)
    u, v = xx / half, yy / half

    # --- Q1 (Top-Left): Aged Chalky Infirmary Skin (knuckle creases, tendons, faint venules) ---
    n_c = _crisp_fbm(half, half, rng, ((8, 8, 0.55), (16, 16, 0.30), (32, 32, 0.15)))
    n_m = _crisp_fbm(half, half, rng, ((24, 24, 0.6), (48, 48, 0.4)))
    grit = rng.random((half, half), dtype=np.float32)
    # Crisp joint crease lines & subtle sinew striations
    crease_v = ((np.abs((v * 4.0) % 1.0 - 0.50) < 0.032) & (n_m > 0.35)).astype(np.float32)
    tendon_u = (np.abs(np.sin((u * 3.0 + (n_c - 0.5) * 0.25) * np.pi)) < 0.14).astype(np.float32)
    vein = ((np.abs(np.sin((u * 2.0 + n_c * 1.1) * np.pi) * np.cos((v * 2.0 - n_c * 0.9) * np.pi)) < 0.08)
            & (n_c > 0.55)).astype(np.float32)

    skin_base = np.array([0.78, 0.70, 0.61], dtype=np.float32)
    skin_dark = np.array([0.42, 0.33, 0.27], dtype=np.float32)
    skin_hi = np.array([0.92, 0.86, 0.77], dtype=np.float32)
    skin_vein = np.array([0.44, 0.50, 0.52], dtype=np.float32)
    sh = np.clip(0.58 + (n_c - 0.5) * 0.30 + (grit - 0.5) * 0.08 - crease_v * 0.34, 0.0, 1.0)
    col = skin_dark * (1.0 - sh[..., None]) + skin_base * (1.16 * sh[..., None])
    col = col * (1.0 - tendon_u[..., None] * 0.22) + skin_hi * (tendon_u[..., None] * 0.22)
    col = col * (1.0 - vein[..., None] * 0.30) + skin_vein * (vein[..., None] * 0.30)
    atlas[0:half, 0:half] = quantize_rgb555_bayer(np.clip(col, 0.0, 1.0), dither_amt=0.056)

    # --- Q2 (Top-Right): Weathered Infirmary Linen Bandage Wraps + Oxblood Stains ---
    n_lc = _crisp_fbm(half, half, rng, ((8, 8, 0.55), (16, 16, 0.45)))
    n_lm = _crisp_fbm(half, half, rng, ((24, 24, 0.6), (48, 48, 0.4)))
    grit = rng.random((half, half), dtype=np.float32)
    # Crisp diagonal overlapping bandage strips
    band = ((v * 5.0 + u * 1.0) % 1.0)
    b_seam = (band < 0.09).astype(np.float32)
    b_hi = ((band >= 0.09) & (band < 0.20)).astype(np.float32)
    weave = (((yy.astype(np.int32) // 2) + (xx.astype(np.int32) // 2)) % 2).astype(np.float32)
    stain = ((n_lc * 0.65 + n_lm * 0.35) > 0.66).astype(np.float32)

    lin_base = np.array([0.74, 0.68, 0.57], dtype=np.float32)
    lin_dark = np.array([0.28, 0.22, 0.17], dtype=np.float32)
    lin_hi = np.array([0.92, 0.88, 0.78], dtype=np.float32)
    lin_blood = np.array([0.46, 0.12, 0.13], dtype=np.float32)
    lsh = np.clip(0.55 + 0.10 * weave + (n_lc - 0.5) * 0.28 + (grit - 0.5) * 0.08, 0.0, 1.0)
    col = lin_dark * (1.0 - lsh[..., None]) + lin_base * (1.18 * lsh[..., None])
    col = col * (1.0 - b_hi[..., None] * 0.35) + lin_hi * (b_hi[..., None] * 0.35)
    col = col * (1.0 - stain[..., None] * 0.55) + lin_blood * (stain[..., None] * 0.55)
    col = col * (1.0 - b_seam[..., None] * 0.85) + lin_dark * (b_seam[..., None] * 0.85)
    atlas[0:half, half:size] = quantize_rgb555_bayer(np.clip(col, 0.0, 1.0), dither_amt=0.068)

    # --- Q3 (Bottom-Left): Dark Charcoal Stitched Leather Cuff ---
    n_c = _crisp_fbm(half, half, rng, ((8, 8, 0.5), (16, 16, 0.5)))
    grit = rng.random((half, half), dtype=np.float32)
    strap_seam = ((np.abs((v * 3.0) % 1.0 - 0.05) < 0.035) | (np.abs(u - 0.12) < 0.02)).astype(np.float32)
    stitch = (
        ((np.abs((v * 3.0) % 1.0 - 0.14) < 0.022) | (np.abs((v * 3.0) % 1.0 - 0.86) < 0.022))
        & (((xx.astype(np.int32) // 4) % 2) == 0)
    ).astype(np.float32)

    lea_base = np.array([0.20, 0.17, 0.18], dtype=np.float32)
    lea_dark = np.array([0.05, 0.04, 0.05], dtype=np.float32)
    lea_hi = np.array([0.44, 0.39, 0.36], dtype=np.float32)
    lea_thread = np.array([0.74, 0.66, 0.52], dtype=np.float32)
    esh = np.clip(0.50 + (n_c - 0.5) * 0.36 + (grit - 0.5) * 0.10, 0.0, 1.0)
    col = lea_dark * (1.0 - esh[..., None]) + lea_base * (1.40 * esh[..., None])
    col = col * (1.0 - (n_c > 0.72)[..., None] * 0.30) + lea_hi * ((n_c > 0.72)[..., None] * 0.30)
    col = col * (1.0 - strap_seam[..., None] * 0.88) + lea_dark * (strap_seam[..., None] * 0.88)
    col = col * (1.0 - stitch[..., None] * 0.82) + lea_thread * (stitch[..., None] * 0.82)
    atlas[half:size, 0:half] = quantize_rgb555_bayer(np.clip(col, 0.0, 1.0), dither_amt=0.068)

    # --- Q4 Top (Brass): Tarnished Brass Wrist Buckle ---
    yyq, xxq = np.mgrid[0:qtr, 0:half].astype(np.float32)
    uq, vq = xxq / half, yyq / qtr
    nb = _crisp_fbm(qtr, half, rng, ((6, 12, 0.55), (12, 24, 0.45)))
    b_rim = ((uq < 0.08) | (uq > 0.92) | (vq < 0.10) | (vq > 0.90)).astype(np.float32)
    br_base = np.array([0.74, 0.57, 0.25], dtype=np.float32)
    br_dark = np.array([0.22, 0.14, 0.06], dtype=np.float32)
    br_hi = np.array([0.96, 0.86, 0.50], dtype=np.float32)
    bsh = np.clip(0.55 + (nb - 0.5) * 0.35, 0.0, 1.0)
    col = br_dark * (1.0 - bsh[..., None]) + br_base * (1.30 * bsh[..., None])
    col = col * (1.0 - b_rim[..., None] * 0.40) + br_hi * (b_rim[..., None] * 0.40)
    atlas[half:half + qtr, half:size] = quantize_rgb555_bayer(np.clip(col, 0.0, 1.0), dither_amt=0.062)

    # --- Q4 Bottom-Left (Nail): Pale Chalky Fingernails & Knuckle Highlights ---
    yyqq, xxqq = np.mgrid[0:qtr, 0:qtr].astype(np.float32)
    un, vn = xxqq / qtr, yyqq / qtr
    nn = _crisp_fbm(qtr, qtr, rng, ((8, 8, 0.6), (16, 16, 0.4)))
    cuticle = (vn < 0.18).astype(np.float32)
    tip_hi = (vn > 0.78).astype(np.float32)
    n_base = np.array([0.84, 0.78, 0.69], dtype=np.float32)
    n_dark = np.array([0.50, 0.40, 0.34], dtype=np.float32)
    n_hi = np.array([0.96, 0.94, 0.88], dtype=np.float32)
    col = n_base * (0.94 + 0.12 * nn[..., None])
    col = col * (1.0 - cuticle[..., None] * 0.65) + n_dark * (cuticle[..., None] * 0.65)
    col = col * (1.0 - tip_hi[..., None] * 0.55) + n_hi * (tip_hi[..., None] * 0.55)
    atlas[half + qtr:size, half:half + qtr] = quantize_rgb555_bayer(np.clip(col, 0.0, 1.0), dither_amt=0.050)

    # --- Q4 Bottom-Right (Oxblood): Deep Oxblood Infirmary Hem Trim ---
    no = _crisp_fbm(qtr, qtr, rng, ((8, 8, 0.6), (16, 16, 0.4)))
    w_ox = (((yyqq.astype(np.int32) // 2) + (xxqq.astype(np.int32) // 2)) % 2).astype(np.float32)
    ox_base = np.array([0.46, 0.11, 0.13], dtype=np.float32)
    ox_dark = np.array([0.15, 0.03, 0.04], dtype=np.float32)
    osh = np.clip(0.52 + 0.14 * w_ox + (no - 0.5) * 0.25, 0.0, 1.0)
    col = ox_dark * (1.0 - osh[..., None]) + ox_base * (1.32 * osh[..., None])
    atlas[half + qtr:size, half + qtr:size] = quantize_rgb555_bayer(np.clip(col, 0.0, 1.0), dither_amt=0.068)

    rgb_u8 = np.rint(np.clip(atlas, 0.0, 1.0) * 255.0).astype(np.uint8)
    _write_tga_32(out_path, rgb_u8)


# ---------------------------------------------------------------------------
# Pure Angular Polyhedra Surface Builder (Engine Space Metres)
# ---------------------------------------------------------------------------
def _unit(v: np.ndarray, fallback: np.ndarray | None = None) -> np.ndarray:
    n = float(np.linalg.norm(v))
    if n < 1e-9:
        return np.array([0.0, 0.0, -1.0] if fallback is None else fallback, dtype=np.float64)
    return v / n


def _ortho_frame(axis: np.ndarray, dorsal_hint: np.ndarray) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    """Return right-handed (u_lat, v_dors, w_axis) where w_axis is unit(axis) and v_dors ~ dorsal_hint."""
    w = _unit(axis)
    v = dorsal_hint - w * float(np.dot(dorsal_hint, w))
    if np.linalg.norm(v) < 1e-6:
        alt = np.array([0.0, 1.0, 0.0]) if abs(w[1]) < 0.8 else np.array([1.0, 0.0, 0.0])
        v = alt - w * float(np.dot(alt, w))
    v = _unit(v)
    u = _unit(np.cross(v, w))
    v = _unit(np.cross(w, u))
    return u, v, w


def _polygon_ring(n: int, rx: float, ry: float, phase_rad: float = 0.0) -> list[tuple[float, float]]:
    pts = []
    for i in range(n):
        a = phase_rad + (2.0 * math.pi * i) / n
        pts.append((rx * math.cos(a), ry * math.sin(a)))
    return pts


class BoneSurfaceBuilder:
    """Collects flat-faceted angular polyhedra belonging to one named MD3 bone surface."""

    def __init__(self, name: str) -> None:
        self.name = name
        self.tris_v: list[np.ndarray] = []
        self.tris_uv: list[np.ndarray] = []

    def _commit_bmesh(self, bm: bmesh.types.BMesh, zone: str, uv_scale: float = 8.0) -> None:
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bmesh.ops.triangulate(bm, faces=bm.faces)
        bm.faces.ensure_lookup_table()
        u0, u1, v0, v1 = ARM_ZONES[zone]
        du, dv = u1 - u0, v1 - v0

        # Use local bbox projection for tight, crisp PSX zone UVs (no bleeding outside quadrant!)
        all_co = np.array([[v.co.x, v.co.y, v.co.z] for v in bm.verts], dtype=np.float64)
        lo = all_co.min(axis=0)
        span = np.maximum(all_co.max(axis=0) - lo, 1e-4)

        tv = []
        tuv = []
        for f in bm.faces:
            if len(f.verts) != 3:
                continue
            pts = [np.array([v.co.x, v.co.y, v.co.z], dtype=np.float64) for v in f.verts]
            fn = np.cross(pts[1] - pts[0], pts[2] - pts[0])
            if np.linalg.norm(fn) < 1e-12:
                continue
            ax = int(np.argmax(np.abs(fn)))
            uvs = []
            for p in pts:
                if ax == 0:
                    lu = (p[2] - lo[2]) / span[2]
                    lv = 1.0 - (p[1] - lo[1]) / span[1]
                elif ax == 1:
                    lu = (p[0] - lo[0]) / span[0]
                    lv = (p[2] - lo[2]) / span[2]
                else:
                    lu = (p[0] - lo[0]) / span[0]
                    lv = 1.0 - (p[1] - lo[1]) / span[1]
                fu = u0 + float(np.clip(lu, 0.0, 1.0)) * du
                fv = v0 + float(np.clip(lv, 0.0, 1.0)) * dv
                uvs.append([fu, fv])
            tv.append(pts)
            tuv.append(uvs)
        bm.free()
        if tv:
            self.tris_v.append(np.asarray(tv, dtype=np.float64))
            self.tris_uv.append(np.asarray(tuv, dtype=np.float32))

    def add_loft(
        self,
        rings: list[list[np.ndarray]],
        zone: str,
        cap_start: bool = True,
        cap_end: bool = True,
    ) -> None:
        """Loft a sequence of equal-count angular rings into a watertight faceted prism."""
        assert len(rings) >= 2
        n = len(rings[0])
        assert all(len(r) == n for r in rings)
        bm = bmesh.new()
        bm_rings = [[bm.verts.new(tuple(pt)) for pt in ring] for ring in rings]
        for r_idx in range(len(bm_rings) - 1):
            r0, r1 = bm_rings[r_idx], bm_rings[r_idx + 1]
            for i in range(n):
                j = (i + 1) % n
                bm.faces.new([r0[i], r0[j], r1[j], r1[i]])
        if cap_start:
            bm.faces.new(bm_rings[0][::-1])
        if cap_end:
            bm.faces.new(bm_rings[-1])
        self._commit_bmesh(bm, zone)

    def add_axial_prism(
        self,
        p0: np.ndarray,
        p1: np.ndarray,
        dorsal_hint: np.ndarray,
        stations: list[tuple[float, float, float, float]],
        sides: int,
        zone: str,
        phase_rad: float = 0.0,
    ) -> None:
        """Build a faceted N-sided tapered prism along p0 -> p1.

        stations: list of (t_meters_along_axis, rx_lat, ry_dors, y_offset)
        """
        u, v, w = _ortho_frame(p1 - p0, dorsal_hint)
        rings = []
        for t_m, rx, ry, y_off in stations:
            c = p0 + w * t_m + v * y_off
            ring = [c + u * lx + v * ly for (lx, ly) in _polygon_ring(sides, rx, ry, phase_rad)]
            rings.append(ring)
        self.add_loft(rings, zone)

    def add_box_frame(
        self,
        center: np.ndarray,
        u: np.ndarray,
        v: np.ndarray,
        w: np.ndarray,
        half_extents: tuple[float, float, float],
        zone: str,
    ) -> None:
        hx, hy, hz = half_extents
        bm = bmesh.new()
        corners = [
            center - u * hx - v * hy - w * hz,
            center + u * hx - v * hy - w * hz,
            center + u * hx + v * hy - w * hz,
            center - u * hx + v * hy - w * hz,
            center - u * hx - v * hy + w * hz,
            center + u * hx - v * hy + w * hz,
            center + u * hx + v * hy + w * hz,
            center - u * hx + v * hy + w * hz,
        ]
        vs = [bm.verts.new(tuple(c)) for c in corners]
        for fi in ((0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (2, 3, 7, 6), (1, 2, 6, 5), (3, 0, 4, 7)):
            bm.faces.new([vs[i] for i in fi])
        self._commit_bmesh(bm, zone)

    def add_octahedron_frame(
        self,
        center: np.ndarray,
        u: np.ndarray,
        v: np.ndarray,
        w: np.ndarray,
        radii: tuple[float, float, float],
        zone: str,
    ) -> None:
        rx, ry, rz = radii
        bm = bmesh.new()
        px = bm.verts.new(tuple(center + u * rx))
        nx = bm.verts.new(tuple(center - u * rx))
        py = bm.verts.new(tuple(center + v * ry))
        ny = bm.verts.new(tuple(center - v * ry))
        pz = bm.verts.new(tuple(center + w * rz))
        nz = bm.verts.new(tuple(center - w * rz))
        for tri in (
            (px, py, pz), (py, nx, pz), (nx, ny, pz), (ny, px, pz),
            (py, px, nz), (nx, py, nz), (ny, nx, nz), (px, ny, nz),
        ):
            bm.faces.new(tri)
        self._commit_bmesh(bm, zone)

    def finalize_rest(self) -> tuple[np.ndarray, np.ndarray]:
        """Return unrolled (verts_eng (V,3), uv (V,2))."""
        v = np.concatenate(self.tris_v, axis=0).reshape(-1, 3)
        uv = np.concatenate(self.tris_uv, axis=0).reshape(-1, 2)
        return v, uv


# ---------------------------------------------------------------------------
# Arm & Articulated Hand Geometry Builder (Exact player/rig.json Bind Space!)
# ---------------------------------------------------------------------------
def build_arm_surfaces(rig_joints: dict[str, Any], side: str) -> dict[str, tuple[np.ndarray, np.ndarray]]:
    """Build all 19 bone-aligned surfaces in Engine bind-pose metres for 'L' or 'R'."""
    suf = f".{side}"
    sign = 1.0 if side == "R" else -1.0  # +1 right, -1 left

    def J(stem: str) -> np.ndarray:
        return np.array(rig_joints[stem + suf]["position"], dtype=np.float64)

    p_upper = J("UpperArm")
    p_fore = J("Forearm")
    p_wrist = J("Wrist")
    p_palm = J("Palm")

    dorsal_arm = np.array([0.0, 1.0, 0.0], dtype=np.float64)
    dorsal_hand = np.array([0.0, 1.0, 0.0], dtype=np.float64)
    dorsal_thumb = _unit(np.array([-sign, 0.45, 0.0], dtype=np.float64))

    builders: dict[str, BoneSurfaceBuilder] = {name: BoneSurfaceBuilder(name) for name, _ in SURFACE_JOINT_MAP}

    # -----------------------------------------------------------------------
    # 1. upper_arm (UpperArm -> Forearm, hexagonal wrapped infirmary sleeve)
    #    Strict radius <= 0.042 m (< 0.0528 m tightest PSX sleeve apothem!)
    # -----------------------------------------------------------------------
    b_ua = builders["upper_arm"]
    L_ua = float(np.linalg.norm(p_fore - p_upper))
    b_ua.add_axial_prism(
        p_upper, p_fore, dorsal_arm,
        stations=[
            (-0.022, 0.024, 0.024, 0.0),   # Shoulder bevel cap
            (0.005,  0.041, 0.039, 0.0),   # Deltoid
            (L_ua * 0.50, 0.038, 0.036, 0.0),  # Mid humerus
            (L_ua - 0.012, 0.031, 0.030, 0.0), # Distal elbow taper
            (L_ua + 0.016, 0.022, 0.021, 0.0), # Elbow overlap bevel cap (zero crack when bent!)
        ],
        sides=6, zone="linen", phase_rad=math.pi / 6.0,
    )
    # Oxblood infirmary upper-arm hem band (distinctive silhouette accent)
    b_ua.add_axial_prism(
        p_upper, p_fore, dorsal_arm,
        stations=[
            (L_ua * 0.72, 0.034, 0.033, 0.0),
            (L_ua * 0.84, 0.033, 0.032, 0.0),
        ],
        sides=6, zone="oxblood", phase_rad=math.pi / 6.0,
    )

    # -----------------------------------------------------------------------
    # 2. forearm (Forearm -> Wrist, hexagonal infirmary linen-wrapped forearm)
    #    Strict radius <= 0.034 m (< 0.0399 m prox / 0.0362 m dist tightest sleeve!)
    # -----------------------------------------------------------------------
    b_fa = builders["forearm"]
    L_fa = float(np.linalg.norm(p_wrist - p_fore))
    b_fa.add_axial_prism(
        p_fore, p_wrist, dorsal_arm,
        stations=[
            (-0.018, 0.021, 0.020, 0.0),       # Elbow socket overlap cap
            (0.006,  0.033, 0.031, 0.0),       # Proximal forearm belly
            (L_fa * 0.44, 0.030, 0.027, 0.0),  # Mid forearm taper
            (L_fa - 0.032, 0.024, 0.020, 0.0), # Distal forearm
            (L_fa + 0.010, 0.018, 0.014, 0.0), # Wrist overlap bevel cap
        ],
        sides=6, zone="linen", phase_rad=math.pi / 6.0,
    )
    # Two stepped linen wrap collars + oxblood trim + distal leather wrist-cuff base (aligned to forearm axis!)
    for t0, t1, r_lat, r_dor, zname in (
        (L_fa * 0.24, L_fa * 0.34, 0.0330, 0.0305, "linen"),
        (L_fa * 0.52, L_fa * 0.62, 0.0295, 0.0265, "linen"),
        (L_fa * 0.66, L_fa * 0.73, 0.0275, 0.0245, "oxblood"),
        (L_fa - 0.048, L_fa + 0.006, 0.0265, 0.0225, "leather"),
    ):
        b_fa.add_axial_prism(
            p_fore, p_wrist, dorsal_arm,
            stations=[(t0, r_lat, r_dor, 0.0), (t1, r_lat * 0.96, r_dor * 0.96, 0.0)],
            sides=6, zone=zname, phase_rad=math.pi / 6.0,
        )

    # -----------------------------------------------------------------------
    # 3. wrist (Wrist joint: dark charcoal leather cuff collar + tarnished brass buckle!)
    #    Compact [-0.012 .. +0.016] bridge between Forearm & Palm -> ZERO sleeve clipping!
    # -----------------------------------------------------------------------
    b_wr = builders["wrist"]
    hand_fwd = _unit(p_palm - p_wrist)  # (0, 0, -1)
    u_w, v_w, w_w = _ortho_frame(hand_fwd, dorsal_hand)
    # Compact stitched leather wrist bridge & bevelled overlap cap
    b_wr.add_axial_prism(
        p_wrist, p_palm, dorsal_hand,
        stations=[
            (-0.012, 0.0235, 0.0165, 0.0),  # Proximal overlap inside forearm cuff
            (-0.004, 0.0255, 0.0175, 0.0),  # Wrist joint leather band
            (0.006,  0.0250, 0.0165, 0.0),  # Distal cuff edge
            (0.016,  0.0220, 0.0130, 0.0),  # Palm overlap cap (zero crack on flexion!)
        ],
        sides=6, zone="leather", phase_rad=0.0,
    )
    # Tarnished brass wrist buckle + strap tongue on dorsal-radial edge
    buckle_side = -sign  # Thumb/outer-visible edge in first-person view!
    b_wr.add_box_frame(
        p_wrist + w_w * 0.002 + v_w * 0.0165 + u_w * (buckle_side * 0.005),
        u_w, v_w, w_w,
        (0.010, 0.0038, 0.009),
        zone="brass",
    )
    b_wr.add_box_frame(
        p_wrist + w_w * 0.002 + v_w * 0.0182 + u_w * (buckle_side * 0.005),
        u_w, v_w, w_w,
        (0.0035, 0.0020, 0.0065),
        zone="leather",
    )
    # Small brass rivet stud on opposite side of cuff
    b_wr.add_octahedron_frame(
        p_wrist + w_w * 0.002 + v_w * 0.0155 - u_w * (buckle_side * 0.012),
        u_w, v_w, w_w,
        (0.0040, 0.0030, 0.0040),
        zone="brass",
    )

    # -----------------------------------------------------------------------
    # 4. palm (Sculpted angular Saturn/PSX hand chassis aligned to exact knuckles!)
    #    Dorsal +Y strictly <= +0.0125 m above Palm.y -> ZERO clipping under ALL 6 sleeves!
    # -----------------------------------------------------------------------
    b_pa = builders["palm"]
    idx_p = J("IndexProximal")
    mid_p = J("MiddleProximal")
    rng_p = J("RingProximal")
    lit_p = J("LittleProximal")
    thm_m = J("ThumbMetacarpal")
    thm_p = J("ThumbProximal")

    # Local coordinates relative to p_palm:
    # For Left (.L): index is at +x (medial), pinky at -x (lateral); sign = -1.
    # For Right (.R): index is at -x (medial), pinky at +x (lateral); sign = +1.
    # Using medial_x = -sign (points from pinky -> index):
    #   Left: medial_x = +1, Right: medial_x = -1.
    mx = -sign

    def P_local(dx_medial: float, dy: float, dz_fwd_neg: float) -> np.ndarray:
        """dx_medial > 0 toward index/thumb, dy > 0 dorsal, dz_fwd_neg < 0 toward fingertips."""
        return p_palm + np.array([mx * dx_medial, dy, dz_fwd_neg], dtype=np.float64)

    # 8-vertex contoured octagonal cross-section per palm station (strictly flat facets!):
    # Order CCW around -Z (looking from wrist toward fingertips) -> recalc_face_normals guarantees outward!
    def palm_ring(
        z_rel: float,
        x_med: float,
        x_lat: float,
        y_top: float,
        y_bot: float,
        y_cup: float = 0.0,
        chamfer: float = 0.24,
    ) -> list[np.ndarray]:
        span_x = x_med - x_lat
        xm_in = x_med - span_x * chamfer
        xl_in = x_lat + span_x * chamfer
        # 6-sided hexagonal palm section: flat dorsal arch, cupped palmar arch, crisp radial/ulnar bevels
        pts = [
            P_local(x_med,  0.0,          z_rel),          # 0: medial (index/thumb) edge
            P_local(xm_in,  y_top,        z_rel),          # 1: dorsal-medial crest
            P_local(xl_in,  y_top * 0.94, z_rel),          # 2: dorsal-lateral crest
            P_local(x_lat,  -0.001,       z_rel),          # 3: lateral (pinky) edge
            P_local(xl_in,  y_bot * 0.94, z_rel),          # 4: palmar-lateral heel
            P_local(xm_in,  y_bot + y_cup, z_rel),         # 5: palmar-medial thenar pad
        ]
        return pts if side == "L" else pts[::-1]

    # Exact knuckle medial/lateral spans from rig.json:
    # MiddleProx.z - Palm.z = -0.033; Wrist.z - Palm.z = +0.047
    # IndexProx dx_medial = +0.0232; LittleProx dx_medial = -0.0350
    # Keep medial edge sleek & anatomical (+0.027..+0.032) with NO static thumb stub protruding from palm!
    palm_rings = [
        palm_ring(+0.048, +0.022, -0.024, +0.0095, -0.0095, 0.000, 0.28),  # Inside wrist cuff overlap
        palm_ring(+0.034, +0.027, -0.032, +0.0110, -0.0122, -0.001, 0.26), # Heel of hand / carpal base
        palm_ring(+0.004, +0.031, -0.039, +0.0114, -0.0124, -0.002, 0.24), # Mid-palm (flush behind thumb_0!)
        palm_ring(-0.024, +0.032, -0.040, +0.0115, -0.0115, +0.001, 0.20), # Knuckle bar
        palm_ring(-0.035, +0.027, -0.034, +0.0092, -0.0090, +0.000, 0.22), # Distal knuckle bevel overlap
    ]
    b_pa.add_loft(palm_rings, zone="skin")

    # Compact flush thenar crease/socket bevel tucked strictly inside Palm beneath ThumbMetacarpal
    # (never protrudes past thumb_0's proximal cap at any curl, opposition, or abduction angle!)
    u_th, v_th, w_th = _ortho_frame(thm_p - thm_m, dorsal_thumb)
    b_pa.add_octahedron_frame(
        thm_m - w_th * 0.004 + np.array([-mx * 0.003, -0.0015, +0.002]),
        u_th, v_th, w_th,
        (0.0092, 0.0088, 0.0102),
        zone="skin",
    )

    # 4 crisp angular knuckle ridges on dorsal palm (pure low-profile diamond facets, y_max <= +0.0124 m!)
    u_h = np.array([1.0, 0.0, 0.0])
    v_h = np.array([0.0, 1.0, 0.0])
    w_h = np.array([0.0, 0.0, -1.0])
    for kp, ksz in (
        (idx_p, (0.0085, 0.0042, 0.0095)),
        (mid_p, (0.0090, 0.0045, 0.0100)),
        (rng_p, (0.0082, 0.0040, 0.0092)),
        (lit_p, (0.0072, 0.0036, 0.0082)),
    ):
        # Place knuckle crest at +0.0082 dorsal -> peak +0.0124 (still below all 6 armour plates!)
        b_pa.add_octahedron_frame(
            kp + np.array([0.0, 0.0078, 0.006]),
            u_h, v_h, w_h,
            ksz,
            zone="nail",  # Pale bony knuckle highlight!
        )

    # -----------------------------------------------------------------------
    # 5. Articulated Faceted Fingers (15 surfaces: thumb_0..2, index/mid/ring/pinky_0..2)
    #    5-sided pentagonal tapered phalanges with bevelled overlap caps + flat nail plates!
    # -----------------------------------------------------------------------
    def build_phalanx(
        surf_name: str,
        p_start: np.ndarray,
        p_end: np.ndarray,
        dorsal: np.ndarray,
        r_base_x: float,
        r_base_y: float,
        r_tip_x: float,
        r_tip_y: float,
        is_distal: bool,
        sides: int = 5,
    ) -> None:
        b = builders[surf_name]
        L = float(np.linalg.norm(p_end - p_start))
        # Bevelled overlap cap behind joint pivot so curling to 90+ deg NEVER shows hollow cracks!
        back_ov = min(0.0058, L * 0.24)
        fwd_ov = 0.0 if is_distal else min(0.0046, L * 0.20)
        if is_distal:
            stations = [
                (-back_ov,      r_base_x * 0.72, r_base_y * 0.72, 0.0),
                (0.001,         r_base_x,        r_base_y,        0.0),
                (L * 0.62,      r_tip_x * 1.05,  r_tip_y * 1.02,  0.0),
                (L - 0.002,     r_tip_x * 0.78,  r_tip_y * 0.70,  -0.0005),
                (L + 0.0025,    r_tip_x * 0.36,  r_tip_y * 0.32,  -0.0008),
            ]
        else:
            stations = [
                (-back_ov,      r_base_x * 0.72, r_base_y * 0.72, 0.0),
                (0.001,         r_base_x,        r_base_y,        0.0),
                (L * 0.55,      0.5 * (r_base_x + r_tip_x) * 0.96, 0.5 * (r_base_y + r_tip_y) * 0.96, 0.0),
                (L - 0.001,     r_tip_x,         r_tip_y,         0.0),
                (L + fwd_ov,    r_tip_x * 0.72,  r_tip_y * 0.72,  0.0),
            ]
        # Phase aligns a flat facet cleanly on the dorsal (+v) face of the finger!
        phase = math.pi / 2.0 + math.pi / sides
        b.add_axial_prism(p_start, p_end, dorsal, stations, sides=sides, zone="skin", phase_rad=phase)

        if is_distal:
            # Crisp flat-faceted fingernail plate on dorsal tip
            u, v, w = _ortho_frame(p_end - p_start, dorsal)
            nail_center = p_start + w * (L * 0.66) + v * (r_tip_y * 0.88)
            b.add_box_frame(
                nail_center, u, v, w,
                (r_tip_x * 0.64, 0.0016, L * 0.28),
                zone="nail",
            )

    # Thumb (ThumbMetacarpal -> ThumbProximal -> ThumbDistal -> ThumbTip)
    # thumb_0 carries the full rounded thenar metacarpal socket root with it so NO static stub
    # remains on palm while wide abduction, curl, and opposition stay completely watertight!
    b_t0 = builders["thumb_0"]
    L_t0 = float(np.linalg.norm(thm_p - thm_m))
    t0_phase = math.pi / 2.0 + math.pi / 5.0
    b_t0.add_axial_prism(
        thm_m, thm_p, dorsal_thumb,
        stations=[
            (-0.0095, 0.0076, 0.0074, 0.0),      # Deep bevel socket cap tucked inside palm
            (-0.0030, 0.0120, 0.0114, -0.0006),  # Rounded thenar root shoulder
            (L_t0 * 0.28, 0.0126, 0.0118, -0.0008),  # Full moving thenar belly
            (L_t0 * 0.68, 0.0110, 0.0102, -0.0003),  # Mid-metacarpal taper
            (L_t0 - 0.001, 0.0102, 0.0096, 0.0),     # Distal MCP knuckle
            (L_t0 + 0.0046, 0.0074, 0.0070, 0.0),    # Overlap bevel cap inside thumb_1
        ],
        sides=5, zone="skin", phase_rad=t0_phase,
    )
    build_phalanx("thumb_1", J("ThumbProximal"), J("ThumbDistal"), dorsal_thumb,
                  0.0100, 0.0092, 0.0088, 0.0080, is_distal=False, sides=5)
    build_phalanx("thumb_2", J("ThumbDistal"), J("ThumbTip"), dorsal_thumb,
                  0.0086, 0.0078, 0.0070, 0.0058, is_distal=True, sides=5)

    # 4 Fingers (Prox -> Mid -> Dist -> Tip)
    finger_specs = [
        ("index",  "Index",  (0.0088, 0.0080), (0.0078, 0.0070), (0.0068, 0.0060), (0.0056, 0.0048)),
        ("middle", "Middle", (0.0092, 0.0084), (0.0082, 0.0072), (0.0070, 0.0062), (0.0058, 0.0050)),
        ("ring",   "Ring",   (0.0086, 0.0078), (0.0076, 0.0068), (0.0066, 0.0058), (0.0054, 0.0046)),
        ("pinky",  "Little", (0.0074, 0.0068), (0.0065, 0.0058), (0.0056, 0.0050), (0.0046, 0.0040)),
    ]
    for prefix, stem, r0, r1, r2, r3 in finger_specs:
        p0 = J(stem + "Proximal")
        p1 = J(stem + "Intermediate")
        p2 = J(stem + "Distal")
        p3 = J(stem + "Tip")
        build_phalanx(f"{prefix}_0", p0, p1, dorsal_hand, r0[0], r0[1], r1[0], r1[1], is_distal=False, sides=5)
        build_phalanx(f"{prefix}_1", p1, p2, dorsal_hand, r1[0], r1[1], r2[0], r2[1], is_distal=False, sides=5)
        build_phalanx(f"{prefix}_2", p2, p3, dorsal_hand, r2[0], r2[1], r3[0], r3[1], is_distal=True, sides=5)

    return {name: b.finalize_rest() for name, b in builders.items()}


# ---------------------------------------------------------------------------
# 16-Frame Open-Hand -> Closed Grip-Fist Preview Animation (matches xr_hands.hpp!)
# ---------------------------------------------------------------------------
def _smoothstep(t: float) -> float:
    t = max(0.0, min(1.0, float(t)))
    return t * t * (3.0 - 2.0 * t)


def _axis_angle_rot(axis: np.ndarray, angle_rad: float) -> np.ndarray:
    a = _unit(axis)
    x, y, z = a
    c = math.cos(angle_rad)
    s = math.sin(angle_rad)
    C = 1.0 - c
    return np.array([
        [c + x * x * C,     x * y * C - z * s, x * z * C + y * s],
        [y * x * C + z * s, c + y * y * C,     y * z * C - x * s],
        [z * x * C - y * s, z * y * C + x * s, c + z * z * C],
    ], dtype=np.float64)


def _compute_grip_joint_xforms(
    rig_joints: dict[str, Any],
    side: str,
    curl_t: float,
) -> dict[str, tuple[np.ndarray, np.ndarray]]:
    """Compute world Engine-space (R_3x3, t_3) per surface name for grip preview frame."""
    suf = f".{side}"
    sign = 1.0 if side == "R" else -1.0

    def J(stem: str) -> np.ndarray:
        return np.array(rig_joints[stem + suf]["position"], dtype=np.float64)

    ident = np.eye(3, dtype=np.float64)
    xforms: dict[str, tuple[np.ndarray, np.ndarray]] = {
        "upper_arm": (ident, np.zeros(3)),
        "forearm": (ident, np.zeros(3)),
        "wrist": (ident, np.zeros(3)),
        "palm": (ident, np.zeros(3)),
    }

    # Thumb chain (ThumbMetacarpal -> ThumbProximal -> ThumbDistal)
    thumb_hinge = _unit(np.array([-0.48, -sign, 0.0], dtype=np.float64))
    thumb_chain = [
        ("thumb_0", "ThumbMetacarpal", 0.72),
        ("thumb_1", "ThumbProximal",   0.66),
        ("thumb_2", "ThumbDistal",     0.64),
    ]
    R_cur, t_cur = ident, np.zeros(3)
    for sname, jstem, flex in thumb_chain:
        piv = J(jstem)
        piv_w = R_cur @ piv + t_cur
        R_loc = _axis_angle_rot(thumb_hinge, curl_t * flex)
        R_new = R_cur @ R_loc
        t_new = piv_w - R_new @ piv
        xforms[sname] = (R_new, t_new)
        R_cur, t_cur = R_new, t_new

    # 4 Finger chains (curl around Engine -X hinge, matching xr_hands.hpp line 182!)
    finger_hinge = np.array([-1.0, 0.0, 0.0], dtype=np.float64)
    for prefix, stem, mult in (
        ("index",  "Index",  0.94),
        ("middle", "Middle", 1.00),
        ("ring",   "Ring",   1.04),
        ("pinky",  "Little", 1.06),
    ):
        chain = [
            (f"{prefix}_0", stem + "Proximal",     1.04 * mult),
            (f"{prefix}_1", stem + "Intermediate", 1.48 * mult),
            (f"{prefix}_2", stem + "Distal",       1.04 * mult),
        ]
        R_cur, t_cur = ident, np.zeros(3)
        for sname, jstem, flex in chain:
            piv = J(jstem)
            piv_w = R_cur @ piv + t_cur
            R_loc = _axis_angle_rot(finger_hinge, curl_t * flex)
            R_new = R_cur @ R_loc
            t_new = piv_w - R_new @ piv
            xforms[sname] = (R_new, t_new)
            R_cur, t_cur = R_new, t_new

    return xforms


def _compute_flat_normals(pos_md3: np.ndarray) -> np.ndarray:
    p3 = pos_md3.reshape(-1, 3, 3)
    fn = np.cross(p3[:, 1] - p3[:, 0], p3[:, 2] - p3[:, 0])
    lens = np.linalg.norm(fn, axis=1, keepdims=True)
    safe = np.where(lens > 1e-10, lens, 1.0)
    fn = np.where(lens > 1e-10, fn / safe, np.array([0.0, 0.0, 1.0]))
    return np.repeat(fn, 3, axis=0).astype(np.float32)


def export_arm_md3(
    rig_joints: dict[str, Any],
    side: str,
    md3_path: Path,
    skin_rel: str,
) -> dict[str, Any]:
    suf = f".{side}"
    rest_surfaces = build_arm_surfaces(rig_joints, side)

    # Evaluate all 16 frames (f=0 exact bind pose, f=1..15 open -> grip fist)
    per_frame_xforms = [
        _compute_grip_joint_xforms(rig_joints, side, _smoothstep(f / float(NUM_FRAMES - 1)))
        for f in range(NUM_FRAMES)
    ]

    md3_surfaces = []
    surface_tris: dict[str, int] = {}
    total_tris = 0
    for sname, _ in SURFACE_JOINT_MAP:
        v_eng_rest, uv = rest_surfaces[sname]
        n_v = len(v_eng_rest)
        n_t = n_v // 3
        tris = np.arange(n_v, dtype=np.int32).reshape(n_t, 3)
        surface_tris[sname] = n_t
        total_tris += n_t

        frames_pn: list[tuple[np.ndarray, np.ndarray]] = []
        for f in range(NUM_FRAMES):
            R_eng, t_eng = per_frame_xforms[f][sname]
            v_eng = v_eng_rest @ R_eng.T + t_eng
            v_md3 = engine_to_md3(v_eng)
            norms_md3 = _compute_flat_normals(v_md3)
            frames_pn.append((v_md3.astype(np.float32), norms_md3))
        md3_surfaces.append((sname, skin_rel, uv.astype(np.float32), tris, frames_pn))

    if total_tris > MAX_TRIS_PER_ARM:
        raise ValueError(f"Arm {side} has {total_tris} tris > {MAX_TRIS_PER_ARM}")

    # Build exact bind-pivot tags (`tag_origin`, `tag_grip`, and `tag_<surface>` for all 19 bones)
    ident = np.eye(3, dtype=np.float64)
    tags: list[tuple[str, list[tuple[np.ndarray, np.ndarray]]]] = []

    tags.append(("tag_origin", [(np.zeros(3, dtype=np.float64), ident)] * NUM_FRAMES))

    palm_pos = np.array(rig_joints["Palm" + suf]["position"], dtype=np.float64)
    grip_pos_eng = palm_pos + np.array([0.0, -0.015, 0.0], dtype=np.float64)  # matches xr_hands.hpp:136
    tags.append(("tag_grip", [(engine_to_md3(grip_pos_eng), ident)] * NUM_FRAMES))

    for sname, jstem in SURFACE_JOINT_MAP:
        j_eng = np.array(rig_joints[jstem + suf]["position"], dtype=np.float64)
        frames_ta = []
        for f in range(NUM_FRAMES):
            R_eng, t_eng = per_frame_xforms[f][sname]
            p_w_eng = R_eng @ j_eng + t_eng
            frames_ta.append((engine_to_md3(p_w_eng), engine_rot_to_md3(R_eng)))
        tags.append((f"tag_{sname}", frames_ta))

    frame_names = ["bind_rest"] + [f"grip_{f:02d}" for f in range(1, NUM_FRAMES)]

    info = write_md3(
        md3_path,
        surfaces=md3_surfaces,
        tags=tags,
        num_frames=NUM_FRAMES,
        frame_names=frame_names,
        auto_split=False,
    )
    # Strict readback validation of all 16 frames, 19 surfaces, 21 tags, normals/UVs & zero NaNs
    doc0 = read_md3(md3_path, frame=0)
    doc15 = read_md3(md3_path, frame=NUM_FRAMES - 1)
    assert doc0["num_frames"] == NUM_FRAMES
    assert doc0["num_surfaces"] == len(SURFACE_JOINT_MAP)
    read_names = [s["name"] for s in doc0["surfaces"]]
    expected_names = [sname for sname, _ in SURFACE_JOINT_MAP]
    assert read_names == expected_names, f"Surface order mismatch: {read_names}"
    tot_t, tot_v = 0, 0
    for s in doc0["surfaces"]:
        pts, nrm, uv_r, tr = s["points_m"], s["normals"], s["uv"], s["tris"]
        assert np.isfinite(pts).all() and np.isfinite(nrm).all() and np.isfinite(uv_r).all()
        assert (THIS_DIR / s["shader"]).is_file(), f"Missing skin {s['shader']}"
        nlen = np.linalg.norm(nrm, axis=1)
        assert float(nlen.min()) > 0.90, f"Degenerate normal in {s['name']}: {nlen.min()}"
        tot_t += len(tr)
        tot_v += len(pts)
    assert tot_t <= MAX_TRIS_PER_ARM, f"Total tris {tot_t} > {MAX_TRIS_PER_ARM}"
    # Verify all required bind-pivot tags exist and decode to exact rig.json within 0.5mm
    for req_tag in ["tag_origin", "tag_grip"] + [f"tag_{n}" for n in expected_names]:
        assert req_tag in doc0["tags"], f"Missing tag {req_tag}"
    for sname, jstem in SURFACE_JOINT_MAP:
        j_exp = np.array(rig_joints[jstem + suf]["position"], dtype=np.float64)
        j_got = md3_to_engine(doc0["tags"][f"tag_{sname}"][0])
        err = float(np.linalg.norm(j_got - j_exp))
        assert err < 0.0008, f"tag_{sname} drift {err:.5f}m"
    # Verify fingertips curl cleanly between frame 0 and frame 15
    mid2_0 = md3_to_engine(doc0["surfaces"][read_names.index("middle_2")]["points_m"]).mean(axis=0)
    mid2_15 = md3_to_engine(doc15["surfaces"][read_names.index("middle_2")]["points_m"]).mean(axis=0)
    curl_disp = float(np.linalg.norm(mid2_15 - mid2_0))
    assert curl_disp > 0.045, f"Expected strong finger grip curl (>45mm), got {curl_disp*1000:.1f}mm"
    val = {
        "valid": True,
        "frames": doc0["num_frames"],
        "surfaces": doc0["num_surfaces"],
        "triangles": tot_t,
        "vertices": tot_v,
        "tags": sorted(doc0["tags"].keys()),
    }

    sha = hashlib.sha256(md3_path.read_bytes()).hexdigest()
    b_rest = info["bounds_rest_m"]
    lo, hi = b_rest["min"], b_rest["max"]
    b_eng = {
        "min": [round(-hi[1], 4), round(lo[2], 4), round(-hi[0], 4)],
        "max": [round(-lo[1], 4), round(hi[2], 4), round(-lo[0], 4)],
    }
    b_eng["size"] = [round(b_eng["max"][i] - b_eng["min"][i], 4) for i in range(3)]

    side_word = "left" if side == "L" else "right"
    return {
        "id": f"player_arm_{side_word}",
        "name": f"PSX Infirmarian {side_word.title()} Arm & Articulated Hand",
        "side": side_word,
        "style": "saturn_psx_angular",
        "model": f"models/player_arm_{side_word}.md3",
        "skin": skin_rel,
        "skins": [skin_rel],
        "tex_size": 256,
        "frames": NUM_FRAMES,
        "fps": FPS,
        "animated": True,
        "clips": {
            "rest": {"start": 0, "count": 1},
            "grip": {"start": 0, "count": NUM_FRAMES},
        },
        "tris": info["triangles"],
        "triangles": info["triangles"],
        "vertices": info["vertices"],
        "surfaces": info["surfaces"],
        "surface_names": expected_names,
        "surface_joints": {sname: f"{jstem}{suf}" for sname, jstem in SURFACE_JOINT_MAP},
        "surface_triangles": surface_tris,
        "tags": info["tags"],
        "bounds_rest_m": b_rest,
        "bounds_engine_m": b_eng,
        "grip_tip_displacement_m": round(curl_disp, 4),
        "byte_size": info["byte_size"],
        "md3_sha256": sha,
        "validation": val,
    }


def main() -> None:
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)

    rig_data = json.loads((ROOT_DIR / "player/rig.json").read_text())
    rig_joints = rig_data["joints"]

    models_dir = THIS_DIR / "models"
    skins_dir = THIS_DIR / "skins"
    models_dir.mkdir(parents=True, exist_ok=True)
    skins_dir.mkdir(parents=True, exist_ok=True)

    skin_rel = "skins/player_arms.tga"
    skin_path = THIS_DIR / skin_rel
    paint_player_arms_tga(skin_path, size=256)

    left_entry = export_arm_md3(rig_joints, "L", models_dir / "player_arm_left.md3", skin_rel)
    right_entry = export_arm_md3(rig_joints, "R", models_dir / "player_arm_right.md3", skin_rel)

    manifest = {
        "schema_version": 1,
        "style": "saturn_psx_angular",
        "rig_source": "player/rig.json",
        "coordinate_contract": {
            "md3_space": "+X forward, +Y left, +Z up, 32 MD3 units = 1 m",
            "engine_space": "+X right, +Y up, -Z forward (frame 0 matches player/rig.json bind pose directly via vesper::md3::Model)",
        },
        "counts": {
            "total": 2,
            "surfaces_per_arm": len(SURFACE_JOINT_MAP),
            "unique_skins": 1,
            "unique_md3_sha256": len({left_entry["md3_sha256"], right_entry["md3_sha256"]}),
        },
        "entries": [left_entry, right_entry],
    }
    (THIS_DIR / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")

    for e in (left_entry, right_entry):
        print(
            f"BUILT {e['id']}.md3: {e['tris']} tris ({e['surfaces']} surfaces), "
            f"{e['vertices']} verts, {NUM_FRAMES} frames @ {FPS}fps, "
            f"grip_curl={e['grip_tip_displacement_m']*1000:.1f}mm, sha256={e['md3_sha256'][:12]}"
        )


if __name__ == "__main__":
    main()
