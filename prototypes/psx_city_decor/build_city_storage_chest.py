#!/usr/bin/env python3
"""Build the Saturn/PSX MD3 City Storage Vault Chest (`city_storage_chest.md3`).

Matches the exact angular Sega Saturn / PSX gothic style of the 8 dungeon floor
chests (`prototypes/psx_props_armour/build_chests_and_mimics.py`), scaled wider
and sturdier as the City Forecourt 20-slot (4x5) spatial sanctuary vault.

Run in Blender 5.4:
    TMPDIR="$PWD/build/.tmp" blender -b --factory-startup --python-exit-code 1 \
        -P prototypes/psx_city_decor/build_city_storage_chest.py

Outputs under prototypes/psx_city_decor/:
  - models/city_storage_chest.md3   (24 frames @ 15 fps, grounded z_min=0.000 m)
  - skins/city_storage_chest.tga    (256x256 RGB555 + 4x4 Bayer dithered TGA)
  - manifest.json                   (adds/updates city_storage_chest entry while
                                     preserving the existing 12 city props)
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
from mathutils import Euler, Vector

THIS_DIR = Path(__file__).resolve().parent
PROTOTYPES_DIR = THIS_DIR.parent
ROSTER_DIR = PROTOTYPES_DIR / "cc0_enemy_roster"
PSX_DIR = PROTOTYPES_DIR / "cc0_enemy_roster_psx"
for _p in (str(ROSTER_DIR), str(PSX_DIR)):
    if _p not in sys.path:
        sys.path.insert(0, _p)

from md3_writer import read_md3, validate_md3, write_md3  # noqa: E402
from psx_painter import quantize_rgb555_bayer  # noqa: E402

NUM_FRAMES = 24
FPS = 15
MAX_TRIS = 600
OPEN_ANGLE_DEG = 108.0

# Dimensions in MD3 metres (+X forward/front, +Y left, +Z up)
# Decoded by vesper::md3::Model into Engine (+X right, +Y up, -Z front):
#   width (Engine X / MD3 Y)  = 0.860 m  (with side handles ~0.91 m)
#   depth (Engine Z / MD3 X)  = 0.486 m  (with clasp/hinges ~0.54 m)
#   body_h (Engine Y / MD3 Z) = 0.370 m
#   lid_h  (Engine Y / MD3 Z) = 0.160 m  (+ 0.030 m crest/finials -> exact 0.560 m closed!)
CHEST_WIDTH = 0.860
CHEST_DEPTH = 0.486
BODY_H = 0.370
LID_H = 0.160

# Custom padded UV sub-zones inside 256x256 TGA (top-down MD3 UV space)
VAULT_ZONES: dict[str, tuple[float, float, float, float]] = {
    "oak": (0.015, 0.485, 0.015, 0.485),          # Top-left: dark riveted oak slats
    "iron": (0.515, 0.985, 0.015, 0.485),         # Top-right: heavy wrought-iron bands
    "brass": (0.015, 0.485, 0.515, 0.985),        # Bottom-left: tarnished sanctuary brass
    "velvet": (0.515, 0.985, 0.515, 0.735),       # Bottom-right top: oxblood velvet lining
    "bone": (0.515, 0.985, 0.765, 0.985),         # Bottom-right bottom: chalky ossuary bone
}


# ---------------------------------------------------------------------------
# Crisp 256x256 RGB555 + 4x4 Bayer TGA Painter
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


def _write_tga_32(path: Path, rgb_u8: np.ndarray) -> None:
    h, w, _ = rgb_u8.shape
    rgba = np.empty((h, w, 4), dtype=np.uint8)
    rgba[..., 0] = rgb_u8[..., 2]  # B
    rgba[..., 1] = rgb_u8[..., 1]  # G
    rgba[..., 2] = rgb_u8[..., 0]  # R
    rgba[..., 3] = 255             # A
    # Uncompressed 32-bit top-left TGA (image descriptor 0x28 = top-left + 8 alpha bits)
    hdr = struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, w, h, 32, 0x28)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(hdr + rgba.tobytes())


def paint_vault_chest_tga(out_path: Path, size: int = 256) -> None:
    """Paint crisp 256x256 RGB555 Bayer-dithered skin for the City Storage Vault Chest."""
    half = size // 2
    qtr = size // 4
    rng = np.random.default_rng(0x5A7C4E57)
    atlas = np.zeros((size, size, 3), dtype=np.float32)

    # --- Quadrant 1 (Top-Left): Dark Riveted Oak Slats ---
    yy, xx = np.mgrid[0:half, 0:half].astype(np.float32)
    u, v = xx / half, yy / half
    grain = _crisp_fbm(half, half, rng, ((32, 6, 0.55), (64, 12, 0.30), (16, 4, 0.15)))
    grit = rng.random((half, half), dtype=np.float32)
    plank_v = (v * 5.0) % 1.0
    seam = ((plank_v < 0.08) | (plank_v > 0.94)).astype(np.float32)
    bevel = ((plank_v >= 0.08) & (plank_v < 0.16)).astype(np.float32)
    plank_id = np.floor(v * 5.0).astype(np.int32)
    plank_var = ((plank_id * 37) % 5 - 2) * 0.045
    # Vertical plank end-butt seams staggered per row + dark nailheads
    butt_u = (u + (plank_id % 2) * 0.5) % 1.0
    butt_seam = (np.abs(butt_u - 0.50) < 0.015).astype(np.float32)
    nail = (
        ((np.abs(butt_u - 0.46) < 0.014) | (np.abs(butt_u - 0.54) < 0.014))
        & ((np.abs(plank_v - 0.32) < 0.045) | (np.abs(plank_v - 0.68) < 0.045))
    ).astype(np.float32)

    oak_base = np.array([0.33, 0.21, 0.13], dtype=np.float32)
    oak_dark = np.array([0.08, 0.05, 0.03], dtype=np.float32)
    oak_hi = np.array([0.56, 0.38, 0.24], dtype=np.float32)
    oak_nail = np.array([0.14, 0.15, 0.17], dtype=np.float32)
    shade = np.clip(0.48 + plank_var + (grain - 0.5) * 0.52 + (grit - 0.5) * 0.10, 0.0, 1.0)
    col = oak_dark * (1.0 - shade[..., None]) + oak_base * (1.35 * shade[..., None])
    col = col * (1.0 - bevel[..., None] * 0.45) + oak_hi * (bevel[..., None] * 0.45)
    seam_tot = np.clip(seam + butt_seam * 0.85, 0.0, 1.0)
    col = col * (1.0 - seam_tot[..., None] * 0.88) + oak_dark * (seam_tot[..., None] * 0.88)
    col = col * (1.0 - nail[..., None]) + oak_nail * nail[..., None]
    atlas[0:half, 0:half] = quantize_rgb555_bayer(np.clip(col, 0.0, 1.0), dither_amt=0.072)

    # --- Quadrant 2 (Top-Right): Heavy Hammered Wrought Iron + Rivets + Rust Patina ---
    n_coarse = _crisp_fbm(half, half, rng, ((6, 6, 0.55), (12, 12, 0.30), (24, 24, 0.15)))
    n_mid = _crisp_fbm(half, half, rng, ((16, 16, 0.6), (32, 32, 0.4)))
    grit = rng.random((half, half), dtype=np.float32)
    pu = (u * 3.0) % 1.0
    pv = (v * 3.0) % 1.0
    iseam = ((pu < 0.06) | (pv < 0.06)).astype(np.float32)
    ibevel = (((pu >= 0.06) & (pu < 0.13)) | ((pv >= 0.06) & (pv < 0.13))).astype(np.float32)
    ru = np.abs(((u * 12.0 + 0.5) % 1.0) - 0.5)
    rv = np.abs(((v * 12.0 + 0.5) % 1.0) - 0.5)
    near_edge = ((pu > 0.13) & (pu < 0.25)) | ((pv > 0.13) & (pv < 0.25))
    rivet_hi = ((ru < 0.17) & (rv < 0.17) & near_edge).astype(np.float32)
    rivet_sh = ((ru < 0.25) & (rv < 0.25) & near_edge & (rivet_hi < 0.5)).astype(np.float32)
    rust = ((n_coarse * 0.62 + n_mid * 0.38) > 0.63).astype(np.float32)

    iron_base = np.array([0.24, 0.25, 0.29], dtype=np.float32)
    iron_dark = np.array([0.06, 0.07, 0.09], dtype=np.float32)
    iron_hi = np.array([0.62, 0.65, 0.70], dtype=np.float32)
    iron_rust = np.array([0.46, 0.20, 0.10], dtype=np.float32)
    ish = np.clip(0.50 + 0.22 * (n_mid > 0.50) - 0.24 * (n_coarse < 0.36) + (grit - 0.5) * 0.09, 0.0, 1.0)
    col = iron_dark * (1.0 - ish[..., None]) + iron_base * (1.45 * ish[..., None])
    col = col * (1.0 - rust[..., None] * 0.65) + iron_rust * (rust[..., None] * 0.65)
    col = col * (1.0 - ibevel[..., None] * 0.55) + iron_hi * (ibevel[..., None] * 0.55)
    col = col * (1.0 - rivet_sh[..., None] * 0.75) + iron_dark * (rivet_sh[..., None] * 0.75)
    col = col * (1.0 - rivet_hi[..., None] * 0.85) + iron_hi * (rivet_hi[..., None] * 0.85)
    col = col * (1.0 - iseam[..., None] * 0.90) + iron_dark * (iseam[..., None] * 0.90)
    atlas[0:half, half:size] = quantize_rgb555_bayer(np.clip(col, 0.0, 1.0), dither_amt=0.070)

    # --- Quadrant 3 (Bottom-Left): Tarnished Sanctuary Brass + Engraved Cross Border ---
    n_c = _crisp_fbm(half, half, rng, ((6, 6, 0.5), (16, 16, 0.5)))
    grit = rng.random((half, half), dtype=np.float32)
    border = ((u < 0.08) | (u > 0.92) | (v < 0.08) | (v > 0.92)).astype(np.float32)
    inner_line = (
        (np.abs(u - 0.14) < 0.02) | (np.abs(u - 0.86) < 0.02)
        | (np.abs(v - 0.14) < 0.02) | (np.abs(v - 0.86) < 0.02)
    ).astype(np.float32)
    # Recessed gothic diamond filigree & corner rivets
    du, dv = np.abs(u - 0.5), np.abs(v - 0.5)
    filigree = (np.abs((du + dv) - 0.26) < 0.022).astype(np.float32)
    verdigris = ((n_c > 0.68) & (border > 0.5)).astype(np.float32)

    br_base = np.array([0.72, 0.55, 0.25], dtype=np.float32)
    br_dark = np.array([0.22, 0.15, 0.06], dtype=np.float32)
    br_hi = np.array([0.96, 0.86, 0.50], dtype=np.float32)
    br_verd = np.array([0.22, 0.44, 0.37], dtype=np.float32)
    bsh = np.clip(0.54 + 0.24 * (n_c > 0.52) - 0.22 * (n_c < 0.34) + (grit - 0.5) * 0.08, 0.0, 1.0)
    col = br_dark * (1.0 - bsh[..., None]) + br_base * (1.35 * bsh[..., None])
    col = col * (1.0 - border[..., None] * 0.35) + br_hi * (border[..., None] * 0.35)
    col = col * (1.0 - inner_line[..., None] * 0.80) + br_dark * (inner_line[..., None] * 0.80)
    col = col * (1.0 - filigree[..., None] * 0.65) + br_hi * (filigree[..., None] * 0.65)
    col = col * (1.0 - verdigris[..., None] * 0.72) + br_verd * (verdigris[..., None] * 0.72)
    atlas[half:size, 0:half] = quantize_rgb555_bayer(np.clip(col, 0.0, 1.0), dither_amt=0.068)

    # --- Quadrant 4 Top (Velvet): Deep Oxblood Infirmary Velvet Lining ---
    yyq, xxq = np.mgrid[0:qtr, 0:half].astype(np.float32)
    uq, vq = xxq / half, yyq / qtr
    nv = _crisp_fbm(qtr, half, rng, ((8, 8, 0.6), (16, 16, 0.4)))
    weave = (((yyq.astype(np.int32) // 2) + (xxq.astype(np.int32) // 2)) % 2).astype(np.float32)
    tuft = ((np.abs((uq * 4.0) % 1.0 - 0.5) + np.abs((vq * 2.0) % 1.0 - 0.5)) < 0.14).astype(np.float32)
    vel_base = np.array([0.46, 0.10, 0.12], dtype=np.float32)
    vel_dark = np.array([0.14, 0.02, 0.04], dtype=np.float32)
    vel_hi = np.array([0.74, 0.24, 0.24], dtype=np.float32)
    vsh = np.clip(0.46 + 0.14 * weave + 0.22 * (nv - 0.5), 0.0, 1.0)
    col = vel_dark * (1.0 - vsh[..., None]) + vel_base * (1.30 * vsh[..., None])
    col = col * (1.0 - tuft[..., None] * 0.70) + vel_dark * (tuft[..., None] * 0.70)
    col = col * (1.0 - (nv > 0.72)[..., None] * 0.25) + vel_hi * ((nv > 0.72)[..., None] * 0.25)
    atlas[half:half + qtr, half:size] = quantize_rgb555_bayer(np.clip(col, 0.0, 1.0), dither_amt=0.072)

    # --- Quadrant 4 Bottom (Bone): Chalky Ossuary Bone Ivory ---
    nb = _crisp_fbm(qtr, half, rng, ((12, 4, 0.55), (24, 8, 0.45)))
    grit_b = rng.random((qtr, half), dtype=np.float32)
    grooves = (nb < 0.30).astype(np.float32)
    ridges = (nb > 0.70).astype(np.float32)
    bone_base = np.array([0.80, 0.74, 0.62], dtype=np.float32)
    bone_dark = np.array([0.30, 0.24, 0.18], dtype=np.float32)
    bone_hi = np.array([0.96, 0.94, 0.85], dtype=np.float32)
    bsh2 = np.clip(0.56 + 0.22 * ridges - 0.28 * grooves + (grit_b - 0.5) * 0.08, 0.0, 1.0)
    col = bone_dark * (1.0 - bsh2[..., None]) + bone_base * (1.20 * bsh2[..., None])
    col = col * (1.0 - ridges[..., None] * 0.35) + bone_hi * (ridges[..., None] * 0.35)
    atlas[half + qtr:size, half:size] = quantize_rgb555_bayer(np.clip(col, 0.0, 1.0), dither_amt=0.068)

    rgb_u8 = np.rint(np.clip(atlas, 0.0, 1.0) * 255.0).astype(np.uint8)
    _write_tga_32(out_path, rgb_u8)


# ---------------------------------------------------------------------------
# Pure Angular Polyhedra Collector (ZERO spheres, ZERO cylinders)
# ---------------------------------------------------------------------------
class AngularCollector:
    def __init__(self) -> None:
        self.chunks: list[dict[str, Any]] = []

    def _commit(self, bm: bmesh.types.BMesh, group: str, zone: str, uv_scale: float = 1.6) -> None:
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bmesh.ops.triangulate(bm, faces=bm.faces)
        bm.faces.ensure_lookup_table()
        u0, u1, v0, v1 = VAULT_ZONES[zone]
        du, dv = u1 - u0, v1 - v0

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
                if ax == 0:
                    su, sv = p[1] * uv_scale + 0.5, p[2] * uv_scale + 0.5
                elif ax == 1:
                    su, sv = p[0] * uv_scale + 0.5, p[2] * uv_scale + 0.5
                else:
                    su, sv = p[0] * uv_scale + 0.5, p[1] * uv_scale + 0.5
                fu = u0 + (su % 1.0) * du
                fv = v0 + (1.0 - (sv % 1.0)) * dv
                uvs.append([fu, fv])
            tris_v.append(pts)
            tris_uv.append(uvs)
        bm.free()
        if tris_v:
            self.chunks.append({
                "group": group,
                "zone": zone,
                "tris_v": np.asarray(tris_v, dtype=np.float64),
                "tris_uv": np.asarray(tris_uv, dtype=np.float32),
            })

    def add_box(
        self,
        group: str,
        zone: str,
        center: tuple[float, float, float],
        size: tuple[float, float, float],
        rot_euler: tuple[float, float, float] = (0.0, 0.0, 0.0),
        uv_scale: float = 1.6,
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
        for fi in ((0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (2, 3, 7, 6), (1, 2, 6, 5), (3, 0, 4, 7)):
            bm.faces.new([vs[i] for i in fi])
        self._commit(bm, group, zone, uv_scale=uv_scale)

    def add_frustum(
        self,
        group: str,
        zone: str,
        center_xy: tuple[float, float],
        z_bot: float,
        z_top: float,
        size_bot: tuple[float, float],
        size_top: tuple[float, float],
        uv_scale: float = 1.6,
    ) -> None:
        cx, cy = center_xy
        bx, by = size_bot[0] * 0.5, size_bot[1] * 0.5
        tx, ty = size_top[0] * 0.5, size_top[1] * 0.5
        bm = bmesh.new()
        coords = [
            (cx - bx, cy - by, z_bot), (cx + bx, cy - by, z_bot),
            (cx + bx, cy + by, z_bot), (cx - bx, cy + by, z_bot),
            (cx - tx, cy - ty, z_top), (cx + tx, cy - ty, z_top),
            (cx + tx, cy + ty, z_top), (cx - tx, cy + ty, z_top),
        ]
        vs = [bm.verts.new(c) for c in coords]
        for fi in ((0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (2, 3, 7, 6), (1, 2, 6, 5), (3, 0, 4, 7)):
            bm.faces.new([vs[i] for i in fi])
        self._commit(bm, group, zone, uv_scale=uv_scale)

    def add_profile_extrude_y(
        self,
        group: str,
        zone: str,
        xz_profile: list[tuple[float, float]],
        y_min: float,
        y_max: float,
        uv_scale: float = 1.6,
    ) -> None:
        n = len(xz_profile)
        assert 3 <= n <= 6
        bm = bmesh.new()
        v_lo = [bm.verts.new((x, y_min, z)) for x, z in xz_profile]
        v_hi = [bm.verts.new((x, y_max, z)) for x, z in xz_profile]
        bm.faces.new(v_lo[::-1])
        bm.faces.new(v_hi)
        for i in range(n):
            j = (i + 1) % n
            bm.faces.new([v_lo[i], v_lo[j], v_hi[j], v_hi[i]])
        self._commit(bm, group, zone, uv_scale=uv_scale)

    def add_pyramid(
        self,
        group: str,
        zone: str,
        base_center: tuple[float, float, float],
        base_size: tuple[float, float],
        apex: tuple[float, float, float],
        uv_scale: float = 2.0,
    ) -> None:
        bx, by, bz = base_center
        hx, hy = base_size[0] * 0.5, base_size[1] * 0.5
        bm = bmesh.new()
        b0 = bm.verts.new((bx - hx, by - hy, bz))
        b1 = bm.verts.new((bx + hx, by - hy, bz))
        b2 = bm.verts.new((bx + hx, by + hy, bz))
        b3 = bm.verts.new((bx - hx, by + hy, bz))
        ap = bm.verts.new(apex)
        bm.faces.new([b0, b3, b2, b1])
        bm.faces.new([b0, b1, ap])
        bm.faces.new([b1, b2, ap])
        bm.faces.new([b2, b3, ap])
        bm.faces.new([b3, b0, ap])
        self._commit(bm, group, zone, uv_scale=uv_scale)

    def add_octahedron(
        self,
        group: str,
        zone: str,
        center: tuple[float, float, float],
        radii: tuple[float, float, float],
        uv_scale: float = 2.4,
    ) -> None:
        cx, cy, cz = center
        rx, ry, rz = radii
        bm = bmesh.new()
        px = bm.verts.new((cx + rx, cy, cz))
        nx = bm.verts.new((cx - rx, cy, cz))
        py = bm.verts.new((cx, cy + ry, cz))
        ny = bm.verts.new((cx, cy - ry, cz))
        pz = bm.verts.new((cx, cy, cz + rz))
        nz = bm.verts.new((cx, cy, cz - rz))
        for tri in (
            (px, py, pz), (py, nx, pz), (nx, ny, pz), (ny, px, pz),
            (py, px, nz), (nx, py, nz), (ny, nx, nz), (px, ny, nz),
        ):
            bm.faces.new(tri)
        self._commit(bm, group, zone, uv_scale=uv_scale)


# ---------------------------------------------------------------------------
# City Storage Vault Chest Geometry (Matching Dungeon Chest Family)
# ---------------------------------------------------------------------------
def build_vault_chest_geometry() -> AngularCollector:
    col = AngularCollector()
    w = CHEST_WIDTH
    d = CHEST_DEPTH
    bh = BODY_H
    lh = LID_H
    hw = w * 0.5
    hd = d * 0.5
    wall_t = 0.048
    foot_h = 0.044

    # 1. Grounded angular wrought-iron corner feet (z = 0.000..0.044)
    foot_dx, foot_dy = 0.090, 0.100
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            col.add_frustum(
                "body", "iron",
                (sx * (hd - foot_dx * 0.48), sy * (hw - foot_dy * 0.48)),
                0.0, foot_h,
                (foot_dx * 0.88, foot_dy * 0.88),
                (foot_dx * 1.04, foot_dy * 1.04),
            )

    # 2. Hollow Lower Oak Vault Body (recessed open cavity for sanctuary storage)
    bz0 = foot_h
    bz1 = bh
    bmid = 0.5 * (bz0 + bz1)
    bspan = bz1 - bz0

    # Bottom slab
    col.add_box("body", "oak", (0.0, 0.0, bz0 + 0.032), (d, w, 0.064))
    # Front (+X) & Back (-X) walls
    for sx in (-1.0, 1.0):
        col.add_box("body", "oak", (sx * (hd - wall_t * 0.5), 0.0, bmid + 0.014), (wall_t, w, bspan - 0.028))
    # Left (+Y) & Right (-Y) walls
    for sy in (-1.0, 1.0):
        col.add_box("body", "oak", (0.0, sy * (hw - wall_t * 0.5), bmid + 0.014), (d - 2.0 * wall_t, wall_t, bspan - 0.028))
    # Deep recessed oxblood velvet vault bed
    col.add_box("body", "velvet", (0.0, 0.0, bz0 + 0.072), (d - 2.0 * wall_t - 0.008, w - 2.0 * wall_t - 0.008, 0.016))

    # 3. Heavy Wrought-Iron Straps, Upper Rim Collar & Corner Brackets
    band_ys = (-hw * 0.68, hw * 0.68)
    for by in band_ys:
        col.add_box("body", "iron", (hd + 0.009, by, bmid), (0.020, 0.052, bspan + 0.006))
        col.add_box("body", "iron", (-hd - 0.009, by, bmid), (0.020, 0.052, bspan + 0.006))
    # Corner vertical iron L-post brackets
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            col.add_box(
                "body", "iron",
                (sx * (hd + 0.004), sy * (hw + 0.004), bmid),
                (0.038, 0.038, bspan + 0.006),
            )
    # Upper horizontal iron rim collar around top of body
    col.add_box("body", "iron", (hd + 0.006, 0.0, bh - 0.018), (0.018, w + 0.016, 0.036))
    col.add_box("body", "iron", (-hd - 0.006, 0.0, bh - 0.018), (0.018, w + 0.016, 0.036))
    for sy in (-1.0, 1.0):
        col.add_box("body", "iron", (0.0, sy * (hw + 0.006), bh - 0.018), (d + 0.016, 0.018, 0.036))

    # Angular side carry handles (tarnished brass brackets on +/-Y)
    for sy in (-1.0, 1.0):
        col.add_box("body", "brass", (0.0, sy * (hw + 0.018), bmid + 0.022), (0.165, 0.026, 0.026))

    # Sturdy rear iron hinge knuckles at (-hd, y, bh)
    for by in (-hw * 0.68, hw * 0.68):
        col.add_box("body", "iron", (-hd - 0.016, by, bh - 0.004), (0.036, 0.072, 0.046))

    # 4. Front (+X) Tarnished Brass Ossuary Skull & Cross Lock Escutcheon
    fx = hd + 0.018
    ez = bmid - 0.008
    # Gothic diamond brass backplate
    col.add_octahedron("body", "brass", (fx, 0.0, ez), (0.016, 0.135, 0.108))
    # Horizontal & vertical sanctuary cross bars in brass
    col.add_box("body", "brass", (fx + 0.004, 0.0, ez), (0.018, 0.210, 0.028))
    col.add_box("body", "brass", (fx + 0.004, 0.0, ez), (0.018, 0.030, 0.155))
    # Chalky bone faceted ossuary skull crest centered on the cross
    col.add_octahedron("body", "bone", (fx + 0.016, 0.0, ez + 0.012), (0.018, 0.038, 0.038))
    col.add_box("body", "bone", (fx + 0.015, 0.0, ez - 0.024), (0.016, 0.042, 0.024))
    # Dark keyhole / iron jaw slit
    col.add_box("body", "iron", (fx + 0.024, 0.0, ez - 0.028), (0.008, 0.016, 0.020))

    # 5. Articulated Brass Lock Hasp (pivots smoothly upward when vault unlocks!)
    col.add_box("clasp", "brass", (hd + 0.024, 0.0, bh - 0.016), (0.024, 0.092, 0.086))
    col.add_octahedron("clasp", "bone", (hd + 0.036, 0.0, bh - 0.022), (0.012, 0.022, 0.026))

    # 6. Faceted 6-Sided Gothic Vault Arched Lid (lz0=0.380 .. lz1=0.560)
    lz0 = bh
    lz1 = bh + lh
    # Outer oak 6-sided chamfered gothic vault profile (zero curves!)
    lid_prof = [
        (-hd, lz0),
        (hd, lz0),
        (hd * 0.94, lz0 + lh * 0.42),
        (hd * 0.44, lz1),
        (-hd * 0.44, lz1),
        (-hd * 0.94, lz0 + lh * 0.42),
    ]
    col.add_profile_extrude_y("lid", "oak", lid_prof, -hw, hw)
    # Recessed oxblood velvet underside panel on lid interior (visible when lid opens to 108 deg!)
    col.add_box("lid", "velvet", (0.0, 0.0, lz0 - 0.001), (d - 0.110, w - 0.110, 0.010))

    # Heavy wrought-iron arched lid ribs (3 ribs: left, center, right)
    rib_prof = [
        (-hd - 0.010, lz0),
        (hd + 0.010, lz0),
        (hd * 0.96 + 0.010, lz0 + lh * 0.44),
        (hd * 0.46, lz1 + 0.013),
        (-hd * 0.46, lz1 + 0.013),
        (-hd * 0.96 - 0.010, lz0 + lh * 0.44),
    ]
    for by in (-hw * 0.68, 0.0, hw * 0.68):
        col.add_profile_extrude_y("lid", "iron", rib_prof, by - 0.026, by + 0.026)

    # Tarnished brass gothic crest bar & twin 4-sided pyramid corner finials on lid crown
    col.add_box("lid", "brass", (0.0, 0.0, lz1 + 0.008), (0.064, w * 0.90, 0.018))
    for sy in (-1.0, 1.0):
        col.add_pyramid(
            "lid", "brass",
            (0.0, sy * (hw * 0.68), lz1 + 0.014),
            (0.052, 0.052),
            (0.0, sy * (hw * 0.68), lz1 + 0.030),
        )
    col.add_pyramid(
        "lid", "bone",
        (0.0, 0.0, lz1 + 0.014),
        (0.044, 0.044),
        (0.0, 0.0, lz1 + 0.028),
    )

    return col


# ---------------------------------------------------------------------------
# Animation Evaluator (24 frames @ 15 fps, 0 deg -> 108 deg backward!)
# ---------------------------------------------------------------------------
def _smoothstep(t: float) -> float:
    t = max(0.0, min(1.0, float(t)))
    return t * t * (3.0 - 2.0 * t)


def _rot_y(rad: float) -> np.ndarray:
    c, s = math.cos(rad), math.sin(rad)
    return np.array([[c, 0.0, s], [0.0, 1.0, 0.0], [-s, 0.0, c]], dtype=np.float64)


def _rigid(pts: np.ndarray, rot: np.ndarray, pivot: np.ndarray) -> np.ndarray:
    return (pts - pivot) @ rot.T + pivot


def evaluate_frames(
    col: AngularCollector,
) -> tuple[list[np.ndarray], list[tuple[str, list[tuple[np.ndarray, np.ndarray]]]], list[str]]:
    hd = CHEST_DEPTH * 0.5
    bh = BODY_H
    lh = LID_H
    hinge_pivot = np.array([-hd, 0.0, bh], dtype=np.float64)
    clasp_pivot = np.array([hd + 0.018, 0.0, bh + 0.018], dtype=np.float64)
    ident = np.eye(3, dtype=np.float64)

    # Engine (+X right, +Y up, -Z front) -> MD3 (+X front, +Y left, +Z up):
    #   tag_tray Engine = (0.0, 0.830, -0.035)  =>  MD3 = (+0.035, 0.0, 0.830)
    #   tag_rim  Engine = (0.0, 0.380,  0.000)  =>  MD3 = ( 0.000, 0.0, 0.380)
    tag_tray_md3 = np.array([0.035, 0.0, 0.830], dtype=np.float64)
    tag_rim_md3 = np.array([0.0, 0.0, bh], dtype=np.float64)
    tag_center_md3 = np.array([0.0, 0.0, 0.5 * (bh + lh)], dtype=np.float64)

    frame_positions: list[np.ndarray] = []
    frame_names: list[str] = []
    tag_origin_f: list[tuple[np.ndarray, np.ndarray]] = []
    tag_tray_f: list[tuple[np.ndarray, np.ndarray]] = []
    tag_rim_f: list[tuple[np.ndarray, np.ndarray]] = []
    tag_lid_f: list[tuple[np.ndarray, np.ndarray]] = []
    tag_center_f: list[tuple[np.ndarray, np.ndarray]] = []
    tag_top_f: list[tuple[np.ndarray, np.ndarray]] = []
    tag_head_f: list[tuple[np.ndarray, np.ndarray]] = []
    tag_weak_f: list[tuple[np.ndarray, np.ndarray]] = []
    tag_weap_f: list[tuple[np.ndarray, np.ndarray]] = []

    z0_shift = 0.0
    for f in range(NUM_FRAMES):
        if f == 0:
            lid_deg = 0.0
            clasp_deg = 0.0
            frame_names.append("closed_00")
        elif f <= 19:
            # Smooth unlatch + crisp backward vault hinge opening to 108 deg
            t = _smoothstep(f / 19.0)
            lid_deg = OPEN_ANGLE_DEG * t
            clasp_deg = 60.0 * _smoothstep(min(1.0, f / 5.0))
            frame_names.append(f"open_{f:02d}")
        else:
            # Subtle damped settle ending at exact OPEN_ANGLE_DEG on frame 23
            u = (f - 19) / float(NUM_FRAMES - 1 - 19)  # 0.25 .. 1.0
            settle = math.sin(u * math.pi) * 2.0 * (1.0 - u)
            lid_deg = OPEN_ANGLE_DEG + settle
            clasp_deg = 60.0
            frame_names.append(f"open_{f:02d}")

        rot_lid = _rot_y(-math.radians(lid_deg))
        rot_clasp = _rot_y(-math.radians(clasp_deg))

        parts_out = []
        lid_xs_open = []
        for ch in col.chunks:
            pts = ch["tris_v"].reshape(-1, 3)
            grp = ch["group"]
            if grp == "lid":
                pts = _rigid(pts, rot_lid, hinge_pivot)
                if f == NUM_FRAMES - 1:
                    lid_xs_open.append(pts[:, 0])
            elif grp == "clasp":
                pts = _rigid(pts, rot_clasp, clasp_pivot)
                pts = _rigid(pts, rot_lid, hinge_pivot)
            parts_out.append(pts)

        all_p = np.concatenate(parts_out, axis=0)
        if f == 0:
            z0_shift = -float(all_p[:, 2].min())
        all_p = all_p + np.array([0.0, 0.0, z0_shift])
        frame_positions.append(all_p)

        if f == NUM_FRAMES - 1 and lid_xs_open:
            max_lid_x = float(np.concatenate(lid_xs_open).max())
            # Verify the opened lid sits strictly behind the rear hinge plane (-hd + small tolerance)
            if max_lid_x > -hd + 0.025:
                raise RuntimeError(
                    f"Opened lid intrudes forward past rear hinge: max_x={max_lid_x:.4f} > {-hd + 0.025:.4f}"
                )

        lid_center = _rigid(np.array([[0.0, 0.0, bh + lh * 0.5]]), rot_lid, hinge_pivot)[0] + [0.0, 0.0, z0_shift]
        lid_crest = _rigid(np.array([[0.0, 0.0, bh + lh + 0.02]]), rot_lid, hinge_pivot)[0] + [0.0, 0.0, z0_shift]
        clasp_pos = _rigid(np.array([[hd + 0.028, 0.0, bh - 0.016]]), rot_lid, hinge_pivot)[0] + [0.0, 0.0, z0_shift]

        tag_origin_f.append((np.zeros(3), ident))
        tag_tray_f.append((tag_tray_md3, ident))
        tag_rim_f.append((tag_rim_md3, ident))
        tag_lid_f.append((lid_center, rot_lid))
        tag_center_f.append((tag_center_md3, ident))
        tag_top_f.append((lid_crest, rot_lid))
        tag_head_f.append((lid_crest, rot_lid))
        tag_weak_f.append((clasp_pos, rot_lid))
        tag_weap_f.append((clasp_pos, rot_lid))

    tags = [
        ("tag_origin", tag_origin_f),
        ("tag_tray", tag_tray_f),
        ("tag_rim", tag_rim_f),
        ("tag_lid", tag_lid_f),
        ("tag_center", tag_center_f),
        ("tag_top", tag_top_f),
        ("tag_head", tag_head_f),
        ("tag_weakpoint", tag_weak_f),
        ("tag_weapon", tag_weap_f),
    ]
    return frame_positions, tags, frame_names


def _pack_flat_surface(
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


def _md3_bounds_to_engine(bounds_m: dict[str, list[float]]) -> dict[str, list[float]]:
    lo = bounds_m["min"]
    hi = bounds_m["max"]
    # Engine = (-my, mz, -mx)
    elo = [round(-hi[1], 4), round(lo[2], 4), round(-hi[0], 4)]
    ehi = [round(-lo[1], 4), round(hi[2], 4), round(-lo[0], 4)]
    esz = [round(ehi[i] - elo[i], 4) for i in range(3)]
    return {"min": elo, "max": ehi, "size": esz}


def main() -> None:
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)

    models_dir = THIS_DIR / "models"
    skins_dir = THIS_DIR / "skins"
    models_dir.mkdir(parents=True, exist_ok=True)
    skins_dir.mkdir(parents=True, exist_ok=True)

    skin_rel = "skins/city_storage_chest.tga"
    model_rel = "models/city_storage_chest.md3"
    skin_path = THIS_DIR / skin_rel
    md3_path = THIS_DIR / model_rel

    paint_vault_chest_tga(skin_path, size=256)

    col = build_vault_chest_geometry()
    frame_positions, tags, frame_names = evaluate_frames(col)
    uv, tris, frames_pn = _pack_flat_surface(col, frame_positions)

    if len(tris) > MAX_TRIS:
        raise ValueError(f"city_storage_chest has {len(tris)} tris > {MAX_TRIS}")

    info = write_md3(
        md3_path,
        surfaces=[("city_storage_chest", skin_rel, uv, tris, frames_pn)],
        tags=tags,
        num_frames=NUM_FRAMES,
        frame_names=frame_names,
    )
    val = validate_md3(md3_path, base_dir=THIS_DIR, floating=False, max_total_tris=MAX_TRIS)

    # Readback check on frame 0 and frame 23
    doc0 = read_md3(md3_path, frame=0)
    doc23 = read_md3(md3_path, frame=NUM_FRAMES - 1)
    assert abs(float(doc0["surfaces"][0]["points_m"][:, 2].min())) < 0.002, "Frame 0 not grounded!"
    assert "tag_tray" in doc23["tags"] and "tag_lid" in doc23["tags"] and "tag_origin" in doc23["tags"]
    sha = hashlib.sha256(md3_path.read_bytes()).hexdigest()

    b_rest = info["bounds_rest_m"]
    b_eng = _md3_bounds_to_engine(b_rest)
    footprint_r = round(float(max(abs(b_rest["min"][0]), abs(b_rest["max"][0]),
                                  abs(b_rest["min"][1]), abs(b_rest["max"][1]))), 4)
    height_m = round(float(b_rest["max"][2] - b_rest["min"][2]), 4)

    new_entry = {
        "id": "city_storage_chest",
        "name": "Sanctuary Vault Storage Chest",
        "style": "saturn_psx_angular",
        "placement_role": "sanctuary",
        "material_sound": "wood",
        "model": model_rel,
        "skin": skin_rel,
        "skins": [skin_rel],
        "tex_size": 256,
        "frames": NUM_FRAMES,
        "fps": FPS,
        "animated": True,
        "open_angle_deg": OPEN_ANGLE_DEG,
        "clips": {
            "closed": {"start": 0, "count": 1},
            "open": {"start": 0, "count": NUM_FRAMES},
        },
        "footprint_radius_m": footprint_r,
        "height_m": height_m,
        "tris": info["triangles"],
        "triangles": info["triangles"],
        "vertices": info["vertices"],
        "surfaces": info["surfaces"],
        "tags": info["tags"],
        "tag_tray_engine_m": [0.0, 0.83, -0.035],
        "tag_rim_engine_m": [0.0, BODY_H, 0.0],
        "bounds_rest_m": b_rest,
        "bounds_engine_m": b_eng,
        "bounds_all_m": info["bounds_all_m"],
        "byte_size": info["byte_size"],
        "md3_sha256": sha,
        "validation": val,
    }

    manifest_path = THIS_DIR / "manifest.json"
    manifest = json.loads(manifest_path.read_text())
    entries = [e for e in manifest["entries"] if e["id"] != "city_storage_chest"]
    assert len(entries) == 12, f"Expected 12 existing city props, found {len(entries)}"
    entries.append(new_entry)
    manifest["entries"] = entries

    by_role: dict[str, int] = {}
    for e in entries:
        r = e["placement_role"]
        by_role[r] = by_role.get(r, 0) + 1
    manifest["counts"] = {
        "total": len(entries),
        "animated": sum(1 for e in entries if e.get("animated")),
        "static": sum(1 for e in entries if not e.get("animated")),
        "unique_skins": len({e["skin"] for e in entries}),
        "unique_md3_sha256": len({e["md3_sha256"] for e in entries}),
        "by_role": by_role,
    }
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n")

    print(
        f"BUILT city_storage_chest.md3: {info['triangles']} tris, {info['vertices']} verts, "
        f"{NUM_FRAMES} frames @ {FPS}fps, open={OPEN_ANGLE_DEG} deg, "
        f"engine_size={b_eng['size']}, z_min={val['z_min_m']:.4f}m, sha256={sha[:12]}"
    )


if __name__ == "__main__":
    main()
