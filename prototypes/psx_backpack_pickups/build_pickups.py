#!/usr/bin/env python3
"""Build all 22 Sega Saturn / PSX angular pickup, munition casket, and cartridge MD3s.

Run in Blender 5.4:
    blender --background --factory-startup --python-exit-code 1 \
        --python prototypes/psx_backpack_pickups/build_pickups.py

Outputs under prototypes/psx_backpack_pickups/:
  - models/pickups/<id>.md3   (11 active inventory pickups)
  - models/caskets/<id>.md3   (6 munition caskets, 16 frames @ 15 fps)
  - models/rounds/<id>.md3    (5 loose cartridges, 1 frame)
  - skins/<prefix>_<hash>.tga (256x256 RGB555 + 4x4 Bayer ordered-dither TGA)
  - meta/<id>.json            (22 metadata JSONs with md3_sha256, bounds, tags)

Strict angular purity:
  - Zero spherical or cylindrical Blender primitives (pure BMesh angular polygons)
  - Per-face flat normals (hard-edged Sega Saturn / PSX shading)
  - Grounded at support origin z_min = 0.000 m, +X forward, +Y left, +Z up
  - 32 MD3 units = 1 metre, tag_origin + tag_grip on every model
  - <= 350 tris per pickup/round, <= 550 tris per loaded casket
"""
from __future__ import annotations

import hashlib
import json
import math
import sys
from pathlib import Path
from typing import Any, Callable

import bmesh
from mathutils import Euler, Matrix, Vector
import numpy as np

THIS_DIR = Path(__file__).resolve().parent
PROTOTYPES_DIR = THIS_DIR.parent
SMOOTH_DIR = PROTOTYPES_DIR / "cc0_enemy_roster"
PSX_DIR = PROTOTYPES_DIR / "cc0_enemy_roster_psx"

for _p in (str(SMOOTH_DIR), str(PSX_DIR)):
    if _p not in sys.path:
        sys.path.insert(0, _p)

from md3_writer import read_md3, write_md3  # noqa: E402
from psx_painter import (  # noqa: E402
    ATLAS_ZONES,
    _render_psx_tile,
    quantize_rgb555_bayer,
    save_hashed_tga,
)

ZONE_KEYS = ("primary", "secondary", "bone_horn", "weak_accent")
FPS = 15
ANIM_FRAMES = 16


# ---------------------------------------------------------------------------
# Pure-NumPy 128x128 RGB555 Bayer-dithered specialty tiles for pickups
# ---------------------------------------------------------------------------

def _make_custom_tile(kind: str, size: int = 128, seed: int = 0) -> np.ndarray:
    """Render a crisp 128x128 pixel-art Saturn/PSX tile in float32 RGB [0, 1]."""
    rng = np.random.default_rng((seed * 2654435761 + abs(hash(kind)) + 0xBEEF) & 0xFFFFFFFF)
    h = w = size
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    u = xx / float(w)
    v = yy / float(h)
    grit = (rng.random((h, w), dtype=np.float32) - 0.5) * 0.08

    if kind == "teal_glass":
        base = np.array([0.16, 0.44, 0.44], dtype=np.float32)
        dark = np.array([0.04, 0.14, 0.16], dtype=np.float32)
        hi = np.array([0.58, 0.88, 0.84], dtype=np.float32)
        diag = np.abs((u - v * 0.65) - 0.18)
        streak = (diag < 0.065).astype(np.float32)
        edge = ((u < 0.06) | (u > 0.94) | (v < 0.06) | (v > 0.94)).astype(np.float32)
        band = np.floor(np.clip(0.55 - 0.25 * v + 0.20 * (u > 0.5) + grit, 0.0, 1.0) * 4.0) / 3.0
        col = dark * (1.0 - band[..., None]) + base * band[..., None]
        col = col * (1.0 - 0.65 * edge[..., None]) + dark * (0.65 * edge[..., None])
        col = np.clip(col + hi * (0.65 * streak[..., None]), 0.0, 1.0)
        return quantize_rgb555_bayer(col, 0.070)

    if kind == "crimson_elixir":
        base = np.array([0.62, 0.10, 0.14], dtype=np.float32)
        dark = np.array([0.18, 0.02, 0.04], dtype=np.float32)
        hi = np.array([0.96, 0.42, 0.36], dtype=np.float32)
        glint = (np.abs(u - 0.28) < 0.06).astype(np.float32) * (v < 0.75).astype(np.float32)
        meniscus = (np.abs(v - 0.25) < 0.04).astype(np.float32)
        shade = np.floor(np.clip(0.62 - 0.35 * v + grit, 0.0, 1.0) * 4.0) / 3.0
        col = dark * (1.0 - shade[..., None]) + base * shade[..., None]
        col = np.clip(col + hi * (0.55 * glint[..., None] + 0.45 * meniscus[..., None]), 0.0, 1.0)
        return quantize_rgb555_bayer(col, 0.068)

    if kind == "rune_pages":
        base = np.array([0.82, 0.75, 0.60], dtype=np.float32)
        dark = np.array([0.36, 0.28, 0.18], dtype=np.float32)
        ink = np.array([0.12, 0.09, 0.08], dtype=np.float32)
        rubric = np.array([0.68, 0.12, 0.12], dtype=np.float32)
        glow = np.array([0.22, 0.72, 0.64], dtype=np.float32)
        col = np.broadcast_to(base, (h, w, 3)).copy()
        border = (u < 0.08) | (u > 0.92) | (v < 0.08) | (v > 0.92)
        col[border] = dark
        frame = ((np.abs(u - 0.11) < 0.015) | (np.abs(u - 0.89) < 0.015)
                 | (np.abs(v - 0.11) < 0.015) | (np.abs(v - 0.89) < 0.015)) & ~border
        col[frame] = rubric
        # Pixel calligraphic text rows
        row_band = ((yy.astype(np.int32) % 10) >= 2) & ((yy.astype(np.int32) % 10) <= 4)
        word_gap = (((xx.astype(np.int32) + (yy.astype(np.int32) // 10) * 7) % 14) < 10)
        in_text = (u > 0.16) & (u < 0.84) & (v > 0.18) & (v < 0.84) & row_band & word_gap
        col[in_text] = ink
        # Central arcane diamond sigil
        du = np.abs(u - 0.50)
        dv = np.abs(v - 0.50)
        sigil_ring = np.abs((du + dv) - 0.22) < 0.025
        sigil_cross = ((du < 0.018) & (dv < 0.22)) | ((dv < 0.018) & (du < 0.22))
        col[sigil_ring] = rubric
        col[sigil_cross] = glow
        col = np.clip(col + grit[..., None], 0.0, 1.0)
        return quantize_rgb555_bayer(col, 0.060)

    if kind == "vellum_script":
        base = np.array([0.84, 0.78, 0.63], dtype=np.float32)
        dark = np.array([0.42, 0.34, 0.24], dtype=np.float32)
        ink = np.array([0.16, 0.11, 0.09], dtype=np.float32)
        col = np.broadcast_to(base, (h, w, 3)).copy()
        edge = (u < 0.05) | (u > 0.95) | (v < 0.05) | (v > 0.95)
        col[edge] = dark
        crease = np.abs(v - 0.50) < 0.016
        col[crease] = dark
        row_band = ((yy.astype(np.int32) % 9) >= 2) & ((yy.astype(np.int32) % 9) <= 4)
        in_script = (u > 0.14) & (u < 0.86) & (v > 0.14) & (v < 0.44) & row_band
        col[in_script] = ink
        col = np.clip(col + grit[..., None], 0.0, 1.0)
        return quantize_rgb555_bayer(col, 0.062)

    if kind == "wax_seal":
        base = np.array([0.66, 0.11, 0.13], dtype=np.float32)
        dark = np.array([0.24, 0.03, 0.04], dtype=np.float32)
        hi = np.array([0.92, 0.30, 0.26], dtype=np.float32)
        du = np.abs(u - 0.5)
        dv = np.abs(v - 0.5)
        d = np.maximum(du, dv) * 0.65 + (du + dv) * 0.35
        rim = (d > 0.30) & (d < 0.42)
        groove = (d >= 0.24) & (d <= 0.30)
        cross = (d < 0.20) & ((du < 0.035) | (dv < 0.035))
        col = np.broadcast_to(base, (h, w, 3)).copy()
        col[rim] = hi
        col[groove] = dark
        col[cross] = hi
        col = np.clip(col + grit[..., None], 0.0, 1.0)
        return quantize_rgb555_bayer(col, 0.068)

    if kind == "wood_planks":
        base = np.array([0.30, 0.20, 0.13], dtype=np.float32)
        dark = np.array([0.09, 0.05, 0.03], dtype=np.float32)
        hi = np.array([0.48, 0.34, 0.22], dtype=np.float32)
        plank_seam = ((yy.astype(np.int32) % 32) < 2)
        grain = (((yy.astype(np.int32) // 2 + (xx.astype(np.int32) // 16)) % 4) == 0).astype(np.float32)
        shade = np.floor(np.clip(0.48 + 0.22 * grain - 0.14 * v + grit, 0.0, 1.0) * 4.0) / 3.0
        col = dark * (1.0 - shade[..., None]) + base * shade[..., None]
        col = np.where(grain[..., None] > 0.5, col * 0.85 + hi * 0.15, col)
        col[plank_seam] = dark
        return quantize_rgb555_bayer(col, 0.072)

    if kind == "dark_leather":
        base = np.array([0.28, 0.18, 0.13], dtype=np.float32)
        dark = np.array([0.08, 0.05, 0.04], dtype=np.float32)
        hi = np.array([0.50, 0.36, 0.26], dtype=np.float32)
        stitch = (
            ((np.abs(u - 0.10) < 0.02) | (np.abs(u - 0.90) < 0.02))
            & (((yy.astype(np.int32) // 5) % 2) == 0)
        )
        shade = np.floor(np.clip(0.50 - 0.20 * v + grit * 1.4, 0.0, 1.0) * 4.0) / 3.0
        col = dark * (1.0 - shade[..., None]) + base * shade[..., None]
        col[stitch] = hi
        return quantize_rgb555_bayer(col, 0.076)

    if kind == "oxblood_cloth":
        base = np.array([0.50, 0.11, 0.13], dtype=np.float32)
        dark = np.array([0.16, 0.03, 0.04], dtype=np.float32)
        hi = np.array([0.78, 0.24, 0.24], dtype=np.float32)
        weave = (((yy.astype(np.int32) // 2) + (xx.astype(np.int32) // 2)) % 2).astype(np.float32)
        band = np.floor(np.clip(0.48 + 0.16 * weave - 0.18 * v + grit, 0.0, 1.0) * 4.0) / 3.0
        col = dark * (1.0 - band[..., None]) + base * band[..., None]
        col = np.clip(col + hi * (0.12 * weave[..., None]), 0.0, 1.0)
        return quantize_rgb555_bayer(col, 0.075)

    if kind == "salt_crust":
        base = np.array([0.82, 0.84, 0.86], dtype=np.float32)
        dark = np.array([0.46, 0.50, 0.54], dtype=np.float32)
        hi = np.array([0.98, 0.99, 1.00], dtype=np.float32)
        cell = (((xx.astype(np.int32) // 4) ^ (yy.astype(np.int32) // 4)) % 3 == 0).astype(np.float32)
        shade = np.floor(np.clip(0.55 + 0.30 * cell + grit * 1.5, 0.0, 1.0) * 4.0) / 3.0
        col = dark * (1.0 - shade[..., None]) + base * shade[..., None]
        col = np.clip(col + hi * (0.25 * (cell[..., None] > 0.5)), 0.0, 1.0)
        return quantize_rgb555_bayer(col, 0.068)

    if kind == "slate_stone":
        base = np.array([0.36, 0.39, 0.42], dtype=np.float32)
        dark = np.array([0.13, 0.15, 0.17], dtype=np.float32)
        hi = np.array([0.66, 0.70, 0.74], dtype=np.float32)
        honing = (np.abs(((u + v * 0.7) * 8.0) % 1.0 - 0.5) < 0.08).astype(np.float32)
        shade = np.floor(np.clip(0.48 + 0.18 * honing - 0.16 * v + grit * 1.6, 0.0, 1.0) * 4.0) / 3.0
        col = dark * (1.0 - shade[..., None]) + base * shade[..., None]
        col = np.clip(col + hi * (0.22 * honing[..., None]), 0.0, 1.0)
        return quantize_rgb555_bayer(col, 0.074)

    if kind == "silver_pewter":
        base = np.array([0.68, 0.71, 0.75], dtype=np.float32)
        dark = np.array([0.22, 0.24, 0.28], dtype=np.float32)
        hi = np.array([0.96, 0.98, 1.00], dtype=np.float32)
        du = np.abs(u - 0.5)
        dv = np.abs(v - 0.5)
        d = np.maximum(du, dv) * 0.7 + (du + dv) * 0.3
        rim = (d > 0.38) & (d < 0.47)
        cross = (d < 0.26) & ((du < 0.04) | (dv < 0.04))
        shade = np.floor(np.clip(0.55 - 0.22 * v + grit, 0.0, 1.0) * 4.0) / 3.0
        col = dark * (1.0 - shade[..., None]) + base * shade[..., None]
        col[rim] = hi
        col[cross] = hi
        return quantize_rgb555_bayer(col, 0.065)

    if kind in ("glow_ember", "glow_bile", "glow_aether", "glow_amber"):
        pal = {
            "glow_ember": ((0.96, 0.38, 0.06), (0.34, 0.07, 0.02), (1.00, 0.88, 0.32)),
            "glow_bile": ((0.30, 0.84, 0.14), (0.06, 0.26, 0.05), (0.82, 1.00, 0.48)),
            "glow_aether": ((0.14, 0.62, 0.98), (0.04, 0.16, 0.44), (0.76, 0.96, 1.00)),
            "glow_amber": ((0.98, 0.66, 0.14), (0.42, 0.18, 0.04), (1.00, 0.96, 0.62)),
        }[kind]
        base = np.array(pal[0], dtype=np.float32)
        dark = np.array(pal[1], dtype=np.float32)
        hi = np.array(pal[2], dtype=np.float32)
        du = np.abs(u - 0.5)
        dv = np.abs(v - 0.5)
        dd = du + dv
        edge = (np.abs(du - dv) < 0.03) | (np.abs(dd - 0.46) < 0.035)
        core = dd < 0.32
        col = np.broadcast_to(base, (h, w, 3)).copy()
        col[dd > 0.52] = dark
        col[core] = hi
        col[edge] = dark
        col = np.clip(col + grit[..., None] * 0.7, 0.0, 1.0)
        return quantize_rgb555_bayer(col, 0.060)

    if kind == "charred_copper":
        base = np.array([0.52, 0.25, 0.14], dtype=np.float32)
        dark = np.array([0.12, 0.06, 0.04], dtype=np.float32)
        hi = np.array([0.84, 0.48, 0.26], dtype=np.float32)
        scorch = (v < 0.35).astype(np.float32)
        shade = np.floor(np.clip(0.55 - 0.32 * scorch + grit * 1.4, 0.0, 1.0) * 4.0) / 3.0
        col = dark * (1.0 - shade[..., None]) + base * shade[..., None]
        col = np.clip(col + hi * (0.24 * (1.0 - scorch[..., None]) * (u < 0.35)[..., None]), 0.0, 1.0)
        return quantize_rgb555_bayer(col, 0.072)

    if kind == "verdigris_brass":
        base = np.array([0.36, 0.56, 0.44], dtype=np.float32)
        dark = np.array([0.11, 0.22, 0.18], dtype=np.float32)
        hi = np.array([0.74, 0.64, 0.34], dtype=np.float32)
        patina = (((xx.astype(np.int32) // 8 + yy.astype(np.int32) // 8) % 2) == 0).astype(np.float32)
        shade = np.floor(np.clip(0.50 + 0.22 * patina - 0.18 * v + grit, 0.0, 1.0) * 4.0) / 3.0
        col = dark * (1.0 - shade[..., None]) + base * shade[..., None]
        col = np.where(patina[..., None] < 0.5, col * 0.72 + hi * 0.28, col)
        return quantize_rgb555_bayer(col, 0.072)

    if kind == "lead_pewter":
        base = np.array([0.52, 0.54, 0.58], dtype=np.float32)
        dark = np.array([0.18, 0.20, 0.23], dtype=np.float32)
        hi = np.array([0.82, 0.84, 0.88], dtype=np.float32)
        shade = np.floor(np.clip(0.52 - 0.24 * v + grit * 1.3, 0.0, 1.0) * 4.0) / 3.0
        col = dark * (1.0 - shade[..., None]) + base * shade[..., None]
        col = np.clip(col + hi * (0.28 * (u < 0.28)[..., None]), 0.0, 1.0)
        return quantize_rgb555_bayer(col, 0.070)

    # Fallback to psx_painter built-in finish
    return _render_psx_tile(kind, size=size, seed=seed)


def build_quad_atlas(
    q0: str,
    q1: str,
    q2: str,
    q3: str,
    seed: int = 0,
    size: int = 256,
) -> np.ndarray:
    """Assemble a 256x256 4-quadrant RGBA uint8 RGB555 Bayer-dithered Saturn/PSX atlas."""
    half = size // 2
    atlas = np.zeros((size, size, 4), dtype=np.uint8)
    atlas[..., 3] = 255
    specs = (
        (0, 0, q0, seed + 1),
        (0, half, q1, seed + 2),
        (half, 0, q2, seed + 3),
        (half, half, q3, seed + 4),
    )
    for y0, x0, kind, s in specs:
        rgb = _make_custom_tile(kind, size=half, seed=s)
        atlas[y0 : y0 + half, x0 : x0 + half, :3] = np.rint(rgb * 255.0).astype(np.uint8)
    return atlas


# ---------------------------------------------------------------------------
# Pure-BMesh Angular Geometry Builder (ZERO spheres / cylinders / cones)
# ---------------------------------------------------------------------------

class AngularMeshBuilder:
    """Constructs strictly flat-faceted angular polyhedra in Blender BMesh."""

    def __init__(self) -> None:
        self.bm = bmesh.new()
        self.part_layer = self.bm.faces.layers.int.new("part_id")
        self.zone_layer = self.bm.faces.layers.int.new("zone_id")
        self.part_names: list[str] = ["root"]
        self._part_map: dict[str, int] = {"root": 0}

    def _pid(self, part: str) -> int:
        if part not in self._part_map:
            self._part_map[part] = len(self.part_names)
            self.part_names.append(part)
        return self._part_map[part]

    def _add_face(self, verts: list[bmesh.types.BMVert], zone: int, part: str) -> None:
        if len(verts) < 3:
            return
        try:
            f = self.bm.faces.new(verts)
        except ValueError:
            return
        f[self.zone_layer] = int(zone)
        f[self.part_layer] = self._pid(part)

    def _xform_pts(
        self,
        pts: list[tuple[float, float, float]],
        rot_euler: tuple[float, float, float] = (0.0, 0.0, 0.0),
        pivot: tuple[float, float, float] = (0.0, 0.0, 0.0),
        offset: tuple[float, float, float] = (0.0, 0.0, 0.0),
    ) -> list[bmesh.types.BMVert]:
        mat = Euler(rot_euler, "XYZ").to_matrix()
        piv = Vector(pivot)
        off = Vector(offset)
        out: list[bmesh.types.BMVert] = []
        for p in pts:
            v = Vector(p)
            if any(rot_euler):
                v = mat @ (v - piv) + piv
            v = v + off
            out.append(self.bm.verts.new(v))
        return out

    def add_box(
        self,
        center: tuple[float, float, float],
        size: tuple[float, float, float],
        rot_euler: tuple[float, float, float] = (0.0, 0.0, 0.0),
        zone: int = 0,
        part: str = "root",
    ) -> None:
        hx, hy, hz = size[0] * 0.5, size[1] * 0.5, size[2] * 0.5
        raw = [
            (-hx, -hy, -hz),
            (hx, -hy, -hz),
            (hx, hy, -hz),
            (-hx, hy, -hz),
            (-hx, -hy, hz),
            (hx, -hy, hz),
            (hx, hy, hz),
            (-hx, hy, hz),
        ]
        vs = self._xform_pts(raw, rot_euler=rot_euler, offset=center)
        faces = (
            (0, 3, 2, 1),  # -Z
            (4, 5, 6, 7),  # +Z
            (0, 1, 5, 4),  # -Y
            (2, 3, 7, 6),  # +Y
            (1, 2, 6, 5),  # +X
            (3, 0, 4, 7),  # -X
        )
        for fi in faces:
            self._add_face([vs[i] for i in fi], zone, part)

    def add_stacked_prism(
        self,
        levels: list[tuple[float, float, float]],
        sides: int = 6,
        cx: float = 0.0,
        cy: float = 0.0,
        phase: float = 0.0,
        cap_bottom: bool = True,
        cap_top: bool = True,
        rot_euler: tuple[float, float, float] = (0.0, 0.0, 0.0),
        pivot: tuple[float, float, float] = (0.0, 0.0, 0.0),
        zone: int = 0,
        part: str = "root",
    ) -> None:
        """Lofted angular prism with strictly 3, 4, 6, or 8 flat sides."""
        if sides not in (3, 4, 6, 8):
            raise ValueError(f"sides must be 3, 4, 6, or 8, got {sides}")
        rings: list[list[bmesh.types.BMVert]] = []
        for z, rx, ry in levels:
            ring_pts = []
            for i in range(sides):
                a = phase + 2.0 * math.pi * i / sides
                ring_pts.append((cx + rx * math.cos(a), cy + ry * math.sin(a), z))
            rings.append(self._xform_pts(ring_pts, rot_euler=rot_euler, pivot=pivot))

        for j in range(len(rings) - 1):
            r0, r1 = rings[j], rings[j + 1]
            for i in range(sides):
                ni = (i + 1) % sides
                self._add_face([r0[i], r0[ni], r1[ni], r1[i]], zone, part)

        if cap_bottom and len(rings) >= 1:
            self._add_face(list(reversed(rings[0])), zone, part)
        if cap_top and len(rings) >= 1:
            self._add_face(rings[-1], zone, part)

    def add_pyramid(
        self,
        base_z: float,
        apex_z: float,
        rx: float,
        ry: float,
        sides: int = 4,
        cx: float = 0.0,
        cy: float = 0.0,
        phase: float = math.pi * 0.25,
        cap_base: bool = True,
        rot_euler: tuple[float, float, float] = (0.0, 0.0, 0.0),
        pivot: tuple[float, float, float] = (0.0, 0.0, 0.0),
        zone: int = 0,
        part: str = "root",
    ) -> None:
        if sides not in (3, 4, 6):
            raise ValueError(f"pyramid sides must be 3, 4, or 6, got {sides}")
        pts = [
            (cx + rx * math.cos(phase + 2.0 * math.pi * i / sides),
             cy + ry * math.sin(phase + 2.0 * math.pi * i / sides),
             base_z)
            for i in range(sides)
        ]
        pts.append((cx, cy, apex_z))
        vs = self._xform_pts(pts, rot_euler=rot_euler, pivot=pivot)
        base = vs[:sides]
        apex = vs[sides]
        up = apex_z >= base_z
        for i in range(sides):
            ni = (i + 1) % sides
            if up:
                self._add_face([base[i], base[ni], apex], zone, part)
            else:
                self._add_face([base[ni], base[i], apex], zone, part)
        if cap_base:
            self._add_face(list(reversed(base)) if up else base, zone, part)

    def add_diamond_gem(
        self,
        center: tuple[float, float, float],
        rx: float,
        ry: float,
        rz: float,
        sides: int = 4,
        phase: float = 0.0,
        rot_euler: tuple[float, float, float] = (0.0, 0.0, 0.0),
        zone: int = 0,
        part: str = "root",
    ) -> None:
        """Sharp angular bipyramid (flame, jewel, teardrop, stud)."""
        cx, cy, cz = center
        self.add_pyramid(
            cz, cz + rz, rx, ry, sides=sides, cx=cx, cy=cy, phase=phase,
            cap_base=False, rot_euler=rot_euler, pivot=center, zone=zone, part=part,
        )
        self.add_pyramid(
            cz, cz - rz, rx, ry, sides=sides, cx=cx, cy=cy, phase=phase,
            cap_base=False, rot_euler=rot_euler, pivot=center, zone=zone, part=part,
        )

    def add_beam(
        self,
        p0: tuple[float, float, float],
        p1: tuple[float, float, float],
        r0: float,
        r1: float | None = None,
        sides: int = 4,
        zone: int = 0,
        part: str = "root",
    ) -> None:
        """Angular 4-sided (or 3/6-sided) strut connecting p0 to p1."""
        if sides not in (3, 4, 6):
            raise ValueError(f"beam sides must be 3, 4, or 6, got {sides}")
        r_end = r0 if r1 is None else r1
        v0 = Vector(p0)
        v1 = Vector(p1)
        d = v1 - v0
        if d.length < 1e-6:
            return
        z_ax = d.normalized()
        up = Vector((0.0, 0.0, 1.0)) if abs(z_ax.z) < 0.92 else Vector((1.0, 0.0, 0.0))
        x_ax = up.cross(z_ax).normalized()
        y_ax = z_ax.cross(x_ax).normalized()

        ring0: list[bmesh.types.BMVert] = []
        ring1: list[bmesh.types.BMVert] = []
        phase = math.pi * 0.25 if sides == 4 else 0.0
        for i in range(sides):
            a = phase + 2.0 * math.pi * i / sides
            ca, sa = math.cos(a), math.sin(a)
            off0 = x_ax * (ca * r0) + y_ax * (sa * r0)
            off1 = x_ax * (ca * r_end) + y_ax * (sa * r_end)
            ring0.append(self.bm.verts.new(v0 + off0))
            ring1.append(self.bm.verts.new(v1 + off1))

        for i in range(sides):
            ni = (i + 1) % sides
            self._add_face([ring0[i], ring0[ni], ring1[ni], ring1[i]], zone, part)
        self._add_face(list(reversed(ring0)), zone, part)
        self._add_face(ring1, zone, part)

    def add_path(
        self,
        points: list[tuple[float, float, float]],
        radius: float,
        sides: int = 4,
        zone: int = 0,
        part: str = "root",
    ) -> None:
        for i in range(len(points) - 1):
            self.add_beam(points[i], points[i + 1], radius, radius, sides=sides, zone=zone, part=part)

    def add_extruded_poly_x(
        self,
        yz_pts: list[tuple[float, float]],
        x0: float,
        x1: float,
        zone: int = 0,
        part: str = "root",
    ) -> None:
        """Extrude a 2D (y, z) angular polygon along X from x0 to x1."""
        front = [self.bm.verts.new((x1, y, z)) for (y, z) in yz_pts]
        back = [self.bm.verts.new((x0, y, z)) for (y, z) in yz_pts]
        self._add_face(front, zone, part)
        self._add_face(list(reversed(back)), zone, part)
        n = len(yz_pts)
        for i in range(n):
            ni = (i + 1) % n
            self._add_face([back[i], back[ni], front[ni], front[i]], zone, part)

    def add_extruded_poly_y(
        self,
        xz_pts: list[tuple[float, float]],
        y0: float,
        y1: float,
        zone: int = 0,
        part: str = "root",
    ) -> None:
        """Extrude a 2D (x, z) angular polygon along Y from y0 to y1."""
        side1 = [self.bm.verts.new((x, y1, z)) for (x, z) in xz_pts]
        side0 = [self.bm.verts.new((x, y0, z)) for (x, z) in xz_pts]
        self._add_face(list(reversed(side1)), zone, part)
        self._add_face(side0, zone, part)
        n = len(xz_pts)
        for i in range(n):
            ni = (i + 1) % n
            self._add_face([side1[i], side1[ni], side0[ni], side0[i]], zone, part)

    def bake_flat_arrays(self) -> tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray]:
        """Extract flat-shaded, per-face-split (pos_m, uv, tris, part_ids_per_vert).

        Every triangle gets its own 3 unique vertices so flat normals are exact
        on every facet (authentic Sega Saturn / PSX hard-edged shading).
        """
        self.bm.normal_update()
        # Triangulate polygons cleanly while preserving face custom data
        bmesh.ops.triangulate(self.bm, faces=list(self.bm.faces), quad_method="BEAUTY", ngon_method="BEAUTY")
        self.bm.normal_update()

        pos_list: list[tuple[float, float, float]] = []
        uv_list: list[tuple[float, float]] = []
        tri_list: list[tuple[int, int, int]] = []
        pid_list: list[int] = []

        for f in self.bm.faces:
            verts = list(f.verts)
            if len(verts) != 3:
                continue
            p0, p1, p2 = verts[0].co, verts[1].co, verts[2].co
            e1 = p1 - p0
            e2 = p2 - p0
            fn = e1.cross(e2)
            if fn.length < 1e-10:
                continue
            fn.normalize()

            # Compute crisp face-local planar UVs mapped into the face's atlas quadrant
            z_idx = int(f[self.zone_layer]) % 4
            u0, u1, v0, v1 = ATLAS_ZONES[ZONE_KEYS[z_idx]]
            ref = Vector((0.0, 0.0, 1.0)) if abs(fn.z) < 0.85 else Vector((1.0, 0.0, 0.0))
            tu = ref.cross(fn).normalized()
            tv = fn.cross(tu).normalized()
            us = [float(v.co.dot(tu)) for v in verts]
            vs = [float(v.co.dot(tv)) for v in verts]
            umin, umax = min(us), max(us)
            vmin, vmax = min(vs), max(vs)
            uspan = max(umax - umin, 1e-5)
            vspan = max(vmax - vmin, 1e-5)

            base_idx = len(pos_list)
            pid = int(f[self.part_layer])
            for k in range(3):
                co = verts[k].co
                pos_list.append((float(co.x), float(co.y), float(co.z)))
                lu = (us[k] - umin) / uspan
                lv = (vs[k] - vmin) / vspan
                uv_list.append((u0 + lu * (u1 - u0), v0 + lv * (v1 - v0)))
                pid_list.append(pid)
            tri_list.append((base_idx, base_idx + 1, base_idx + 2))

        self.bm.free()
        pos_arr = np.array(pos_list, dtype=np.float64)
        uv_arr = np.array(uv_list, dtype=np.float32)
        tri_arr = np.array(tri_list, dtype=np.int32)
        pid_arr = np.array(pid_list, dtype=np.int32)
        return pos_arr, uv_arr, tri_arr, pid_arr


def _compute_flat_normals(pos: np.ndarray, tris: np.ndarray) -> np.ndarray:
    """Compute exact per-face flat unit normals for split-vertex triangle arrays."""
    v0 = pos[tris[:, 0]]
    v1 = pos[tris[:, 1]]
    v2 = pos[tris[:, 2]]
    fn = np.cross(v1 - v0, v2 - v0)
    lens = np.linalg.norm(fn, axis=1, keepdims=True)
    safe = np.where(lens > 1e-10, lens, 1.0)
    fn = np.where(lens > 1e-10, fn / safe, np.array([0.0, 0.0, 1.0]))
    out = np.zeros_like(pos, dtype=np.float32)
    out[tris[:, 0]] = fn
    out[tris[:, 1]] = fn
    out[tris[:, 2]] = fn
    return out


def _rot_matrix_xyz(rx: float, ry: float, rz: float) -> np.ndarray:
    cx, sx = math.cos(rx), math.sin(rx)
    cy, sy = math.cos(ry), math.sin(ry)
    cz, sz = math.cos(rz), math.sin(rz)
    mx = np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]], dtype=np.float64)
    my = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]], dtype=np.float64)
    mz = np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]], dtype=np.float64)
    return mz @ my @ mx


def _ease_open_16(f: int) -> float:
    """Smooth 16-frame action curve: f0 = 0.0 (closed), f1..7 ramp, f8..15 = 1.0 (open)."""
    if f <= 0:
        return 0.0
    if f >= 8:
        return 1.0
    t = f / 8.0
    return t * t * (3.0 - 2.0 * t)


# ---------------------------------------------------------------------------
# Cartridge helper (reused for both loose rounds and loaded 6-round caskets)
# ---------------------------------------------------------------------------

ROUND_SPECS: dict[str, dict[str, Any]] = {
    "plain": {
        "title": "Plain Lead Cartridge",
        "casing_tile": "tarnished_brass",
        "tip_tile": "lead_pewter",
        "trim_tile": "rusted_iron",
        "accent_tile": "oxblood_cloth",
        "tip_sides": 4,
        "tip_z1": 0.036,
        "tip_z2": 0.042,
        "tip_r1": 0.0072,
        "tip_r2": 0.0018,
    },
    "heavy": {
        "title": "Heavy Iron-Jacket Cartridge",
        "casing_tile": "rusted_iron",
        "tip_tile": "silver_pewter",
        "trim_tile": "tarnished_brass",
        "accent_tile": "charred_ember",
        "tip_sides": 4,
        "tip_z1": 0.035,
        "tip_z2": 0.040,
        "tip_r1": 0.0092,
        "tip_r2": 0.0056,
    },
    "cinder": {
        "title": "Cinder Ember Cartridge",
        "casing_tile": "charred_copper",
        "tip_tile": "glow_ember",
        "trim_tile": "rusted_iron",
        "accent_tile": "glow_amber",
        "tip_sides": 4,
        "tip_z1": 0.035,
        "tip_z2": 0.045,
        "tip_r1": 0.0085,
        "tip_r2": 0.0012,
    },
    "bile": {
        "title": "Bile Vitriol Cartridge",
        "casing_tile": "verdigris_brass",
        "tip_tile": "glow_bile",
        "trim_tile": "tarnished_brass",
        "accent_tile": "toad_slime",
        "tip_sides": 6,
        "tip_z1": 0.038,
        "tip_z2": 0.046,
        "tip_r1": 0.0082,
        "tip_r2": 0.0014,
    },
    "aether": {
        "title": "Aether Crystal Cartridge",
        "casing_tile": "silver_pewter",
        "tip_tile": "glow_aether",
        "trim_tile": "tarnished_brass",
        "accent_tile": "sickly_glow",
        "tip_sides": 4,
        "tip_z1": 0.036,
        "tip_z2": 0.048,
        "tip_r1": 0.0084,
        "tip_r2": 0.0008,
    },
}


def add_angular_cartridge(
    b: AngularMeshBuilder,
    kind: str,
    cx: float = 0.0,
    cy: float = 0.0,
    z_base: float = 0.0,
    casing_zone: int = 0,
    tip_zone: int = 1,
    trim_zone: int = 2,
    simple: bool = False,
    part: str = "root",
) -> None:
    """Add an upright flat-faceted angular cartridge resting at z_base."""
    spec = ROUND_SPECS[kind]
    if simple:
        # Compact 6-round casket version (~42 tris per cartridge -> ~252 tris for 6)
        # Total height <= 0.041m so all tips fit cleanly under the closed casket lid at f0
        b.add_stacked_prism(
            [
                (z_base, 0.0074, 0.0074),
                (z_base + 0.020, 0.0070, 0.0070),
            ],
            sides=6, cx=cx, cy=cy, zone=casing_zone, part=part,
        )
        t1 = min(spec["tip_z1"] - 0.004, 0.033)
        t2 = min(spec["tip_z2"] - 0.006, 0.041)
        b.add_stacked_prism(
            [
                (z_base + 0.020, 0.0064, 0.0064),
                (z_base + t1, spec["tip_r1"], spec["tip_r1"]),
                (z_base + t2, spec["tip_r2"], spec["tip_r2"]),
            ],
            sides=spec["tip_sides"], cx=cx, cy=cy, phase=math.pi * 0.25,
            zone=tip_zone, part=part,
        )
        return

    # Full detailed loose cartridge (~90-140 tris)
    # Flared hexagonal base rim
    b.add_stacked_prism(
        [
            (z_base, 0.0094, 0.0094),
            (z_base + 0.0035, 0.0094, 0.0094),
            (z_base + 0.0045, 0.0078, 0.0078),
        ],
        sides=6, cx=cx, cy=cy, zone=trim_zone, part=part,
    )
    # Main hexagonal casing
    b.add_stacked_prism(
        [
            (z_base + 0.0045, 0.0080, 0.0080),
            (z_base + 0.0245, 0.0075, 0.0075),
        ],
        sides=6, cx=cx, cy=cy, zone=casing_zone, part=part,
    )
    # Crimped collar band
    b.add_stacked_prism(
        [
            (z_base + 0.0240, 0.0084, 0.0084),
            (z_base + 0.0275, 0.0084, 0.0084),
        ],
        sides=6, cx=cx, cy=cy, zone=trim_zone, part=part,
    )
    # Extra reinforcing ribs for heavy round
    if kind == "heavy":
        for rz in (0.011, 0.018):
            b.add_stacked_prism(
                [
                    (z_base + rz, 0.0092, 0.0092),
                    (z_base + rz + 0.0028, 0.0092, 0.0092),
                ],
                sides=6, cx=cx, cy=cy, zone=trim_zone, part=part,
            )
    # Distinct faceted angular tip
    b.add_stacked_prism(
        [
            (z_base + 0.0270, 0.0066, 0.0066),
            (z_base + spec["tip_z1"], spec["tip_r1"], spec["tip_r1"]),
            (z_base + spec["tip_z2"], spec["tip_r2"], spec["tip_r2"]),
        ],
        sides=spec["tip_sides"], cx=cx, cy=cy, phase=math.pi * 0.25,
        zone=tip_zone, part=part,
    )
    # Extra flame fins for cinder round
    if kind == "cinder":
        for sy in (-1.0, 1.0):
            b.add_beam(
                (cx, cy + sy * 0.0045, z_base + 0.029),
                (cx, cy + sy * 0.0082, z_base + 0.041),
                0.0022, 0.0005, sides=4, zone=tip_zone, part=part,
            )


# ---------------------------------------------------------------------------
# 11 Active Inventory Pickups
# ---------------------------------------------------------------------------

def build_mercy_phial() -> dict[str, Any]:
    """Faceted teal glass vial with crimson elixir + animated popped cork stopper."""
    b = AngularMeshBuilder()
    # Hexagonal cut-glass vessel body (18.9 cm total height)
    b.add_stacked_prism(
        [
            (0.000, 0.022, 0.026),
            (0.018, 0.034, 0.042),
            (0.074, 0.040, 0.053),
            (0.122, 0.024, 0.028),
            (0.135, 0.014, 0.015),
            (0.158, 0.014, 0.015),
        ],
        sides=6, zone=0, part="root",
    )
    # Crimson elixir band / faceted front & back garnet panels
    b.add_stacked_prism(
        [
            (0.022, 0.036, 0.044),
            (0.074, 0.0415, 0.0545),
            (0.104, 0.031, 0.039),
        ],
        sides=6, cap_bottom=False, cap_top=False, zone=1, part="root",
    )
    # Front crimson garnet seal diamond on +X face
    b.add_diamond_gem((0.041, 0.0, 0.078), 0.006, 0.013, 0.017, sides=4, zone=1, part="root")
    # Brass neck ring & lip collar
    b.add_stacked_prism(
        [(0.128, 0.019, 0.021), (0.136, 0.019, 0.021)],
        sides=6, zone=2, part="root",
    )
    b.add_stacked_prism(
        [(0.155, 0.019, 0.020), (0.161, 0.019, 0.020)],
        sides=6, zone=2, part="root",
    )
    # Twin angular brass shoulder ribs
    for sy in (-1.0, 1.0):
        b.add_path(
            [(0.0, sy * 0.018, 0.132), (0.014, sy * 0.038, 0.100), (0.020, sy * 0.042, 0.068)],
            0.0028, sides=4, zone=2, part="root",
        )
    # Animated cork/velvet stopper (pops up + tilts for drinking in f8..15)
    b.add_stacked_prism(
        [
            (0.152, 0.012, 0.012),
            (0.168, 0.018, 0.018),
            (0.181, 0.016, 0.016),
            (0.189, 0.010, 0.010),
        ],
        sides=6, zone=3, part="stopper",
    )

    def anim(part: str, f: int) -> tuple[tuple[float, float, float], tuple[float, float, float], tuple[float, float, float]]:
        if part == "stopper":
            t = _ease_open_16(f)
            return ((0.0, 0.0, 0.160), (0.0, t * 0.36, 0.0), (t * 0.012, 0.0, t * 0.044))
        return ((0.0, 0.0, 0.0), (0.0, 0.0, 0.0), (0.0, 0.0, 0.0))

    atlas = build_quad_atlas("teal_glass", "crimson_elixir", "tarnished_brass", "dark_leather", seed=101)
    return {
        "id": "mercy_phial",
        "title": "Mercy Phial",
        "category": "pickup",
        "subdir": "pickups",
        "builder": b,
        "atlas": atlas,
        "frames": ANIM_FRAMES,
        "anim_fn": anim,
        "action": "uncork_stopper",
        "grip_m": (0.0, 0.0, 0.085),
        "max_tris": 350,
    }


def build_pilgrim_lantern() -> dict[str, Any]:
    """Angular lantern cage, tapered chimney, brass bail, incense cup, sliding shutter."""
    b = AngularMeshBuilder()
    # Hexagonal forged-iron base foot
    b.add_stacked_prism(
        [(0.000, 0.044, 0.048), (0.012, 0.054, 0.060), (0.026, 0.044, 0.048)],
        sides=6, zone=0, part="root",
    )
    # Recessed brass candle cup & glowing amber flame diamond inside cage
    b.add_stacked_prism(
        [(0.025, 0.016, 0.016), (0.036, 0.020, 0.020)],
        sides=6, zone=1, part="root",
    )
    b.add_diamond_gem((0.0, 0.0, 0.070), 0.016, 0.016, 0.032, sides=4, zone=3, part="root")
    # 4 corner brass mullions forming the angular lantern cage
    corners = ((0.040, 0.040), (0.040, -0.040), (-0.040, -0.040), (-0.040, 0.040))
    for cx, cy in corners:
        b.add_beam((cx, cy, 0.022), (cx * 0.85, cy * 0.85, 0.132), 0.0042, 0.0036, sides=4, zone=1, part="root")
    # Rear & side smoky glass panels (leaving +X front open for sliding shutter)
    b.add_box((-0.034, 0.0, 0.078), (0.004, 0.068, 0.096), zone=2, part="root")
    b.add_box((0.0, 0.034, 0.078), (0.068, 0.004, 0.096), zone=2, part="root")
    b.add_box((0.0, -0.034, 0.078), (0.068, 0.004, 0.096), zone=2, part="root")
    # Tapered 4-sided iron chimney hood
    b.add_stacked_prism(
        [(0.128, 0.056, 0.056), (0.140, 0.058, 0.058), (0.160, 0.034, 0.034), (0.172, 0.024, 0.024)],
        sides=4, phase=math.pi * 0.25, zone=0, part="root",
    )
    # Upper brass incense cup nestled at top of chimney
    b.add_stacked_prism(
        [(0.170, 0.018, 0.018), (0.184, 0.026, 0.026)],
        sides=4, phase=math.pi * 0.25, zone=1, part="root",
    )
    b.add_diamond_gem((0.0, 0.0, 0.186), 0.010, 0.010, 0.008, sides=4, zone=3, part="root")
    # Sliding front shutter on +X face (closed at f0 -> lifted open at f8..15)
    b.add_box((0.042, 0.0, 0.076), (0.006, 0.066, 0.096), zone=0, part="shutter")
    b.add_box((0.048, 0.0, 0.042), (0.008, 0.022, 0.008), zone=1, part="shutter")
    # Angular hanging brass bail (swings gently as shutter lifts)
    b.add_path(
        [
            (0.0, -0.046, 0.148),
            (0.0, -0.054, 0.194),
            (0.0, -0.028, 0.228),
            (0.0, 0.0, 0.238),
            (0.0, 0.028, 0.228),
            (0.0, 0.054, 0.194),
            (0.0, 0.046, 0.148),
        ],
        0.0042, sides=4, zone=1, part="bail",
    )

    def anim(part: str, f: int) -> tuple[tuple[float, float, float], tuple[float, float, float], tuple[float, float, float]]:
        t = _ease_open_16(f)
        if part == "shutter":
            return ((0.042, 0.0, 0.076), (0.0, 0.0, 0.0), (0.0, 0.0, t * 0.076))
        if part == "bail":
            return ((0.0, 0.0, 0.148), (0.0, t * 0.34, 0.0), (0.0, 0.0, 0.0))
        return ((0.0, 0.0, 0.0), (0.0, 0.0, 0.0), (0.0, 0.0, 0.0))

    atlas = build_quad_atlas("rusted_iron", "tarnished_brass", "teal_glass", "glow_amber", seed=102)
    return {
        "id": "pilgrim_lantern",
        "title": "Pilgrim Lantern",
        "category": "pickup",
        "subdir": "pickups",
        "builder": b,
        "atlas": atlas,
        "frames": ANIM_FRAMES,
        "anim_fn": anim,
        "action": "lift_shutter",
        "grip_m": (0.0, 0.0, 0.228),
        "max_tris": 350,
    }


def build_incense_cone() -> dict[str, Any]:
    """Vigil Incense — angular pyramidal resin cone on brass censer dish with glowing ember tip."""
    b = AngularMeshBuilder()
    # Hexagonal brass censer saucer
    b.add_stacked_prism(
        [(0.000, 0.032, 0.032), (0.009, 0.048, 0.048), (0.017, 0.038, 0.038), (0.023, 0.030, 0.030)],
        sides=6, zone=1, part="root",
    )
    # 4-sided angular pyramidal resin cone body
    b.add_stacked_prism(
        [(0.020, 0.028, 0.028), (0.054, 0.022, 0.022), (0.094, 0.012, 0.012), (0.110, 0.007, 0.007)],
        sides=4, phase=math.pi * 0.25, zone=0, part="root",
    )
    # 3 stepped angular wax/resin rings
    for idx, (rz, rr) in enumerate(((0.038, 0.027), (0.058, 0.022), (0.078, 0.017))):
        b.add_stacked_prism(
            [(rz, rr, rr), (rz + 0.004, rr, rr)],
            sides=4, phase=math.pi * 0.25, zone=2, part="root",
        )
    # Glowing ember pyramid tip
    b.add_pyramid(0.106, 0.128, 0.009, 0.009, sides=4, phase=math.pi * 0.25, zone=3, part="root")

    atlas = build_quad_atlas("charred_ember", "tarnished_brass", "bone_ivory", "glow_ember", seed=103)
    return {
        "id": "incense_cone",
        "title": "Vigil Incense",
        "category": "pickup",
        "subdir": "pickups",
        "builder": b,
        "atlas": atlas,
        "frames": 1,
        "anim_fn": None,
        "action": None,
        "grip_m": (0.0, 0.0, 0.052),
        "max_tris": 350,
    }


def build_suture_spool() -> dict[str, Any]:
    """Faceted octagonal wooden spool wound with crimson thread + tucked angular bone needle."""
    b = AngularMeshBuilder()
    # Bottom octagonal wooden flange
    b.add_stacked_prism(
        [(0.000, 0.038, 0.038), (0.011, 0.041, 0.041), (0.017, 0.024, 0.024)],
        sides=8, zone=0, part="root",
    )
    # Top octagonal wooden flange
    b.add_stacked_prism(
        [(0.073, 0.024, 0.024), (0.079, 0.041, 0.041), (0.090, 0.038, 0.038)],
        sides=8, zone=0, part="root",
    )
    # Layered octagonal crimson thread winding bands
    for i in range(4):
        z0 = 0.017 + i * 0.014
        z1 = z0 + 0.013
        rad = 0.0325 if (i % 2 == 0) else 0.0345
        b.add_stacked_prism(
            [(z0, rad - 0.002, rad - 0.002), (0.5 * (z0 + z1), rad, rad), (z1, rad - 0.002, rad - 0.002)],
            sides=8, zone=1, part="root",
        )
    # Tucked angular bone needle wedged diagonally across the crimson thread
    b.add_beam((0.033, -0.022, 0.014), (0.034, 0.024, 0.086), 0.0042, 0.0008, sides=3, zone=2, part="root")
    b.add_box((0.033, -0.022, 0.016), (0.005, 0.008, 0.010), zone=3, part="root")

    atlas = build_quad_atlas("wood_planks", "oxblood_cloth", "bone_ivory", "tarnished_brass", seed=104)
    return {
        "id": "suture_spool",
        "title": "Suture Spool",
        "category": "pickup",
        "subdir": "pickups",
        "builder": b,
        "atlas": atlas,
        "frames": 1,
        "anim_fn": None,
        "action": None,
        "grip_m": (0.0, 0.0, 0.045),
        "max_tris": 350,
    }


def build_salt_purse() -> dict[str, Any]:
    """Purse of Grey Salt — angular pinched cloth pouch with drawstring collar & pale salt crust."""
    b = AngularMeshBuilder()
    # Pinched 6-sided angular cloth pouch body
    b.add_stacked_prism(
        [
            (0.000, 0.026, 0.030),
            (0.022, 0.044, 0.055),
            (0.064, 0.046, 0.060),
            (0.092, 0.032, 0.040),
            (0.104, 0.020, 0.024),
            (0.126, 0.028, 0.034),
        ],
        sides=6, zone=0, part="root",
    )
    # Pale crystalline grey salt mound spilling from top opening
    b.add_pyramid(0.116, 0.134, 0.022, 0.026, sides=6, zone=1, part="root")
    # Encrusted salt crystal patches on lower front facets
    b.add_diamond_gem((0.044, 0.012, 0.058), 0.009, 0.015, 0.018, sides=4, zone=1, part="root")
    b.add_diamond_gem((0.038, -0.020, 0.036), 0.007, 0.012, 0.012, sides=4, zone=1, part="root")
    # Brass drawstring collar
    b.add_stacked_prism(
        [(0.100, 0.023, 0.027), (0.108, 0.023, 0.027)],
        sides=6, zone=2, part="root",
    )
    # Angular dangling oxblood drawstring & brass toggle
    b.add_path(
        [(0.018, 0.020, 0.104), (0.034, 0.036, 0.096), (0.036, 0.044, 0.066)],
        0.0032, sides=4, zone=3, part="root",
    )
    b.add_diamond_gem((0.036, 0.044, 0.058), 0.006, 0.006, 0.010, sides=4, zone=2, part="root")

    atlas = build_quad_atlas("dark_leather", "salt_crust", "tarnished_brass", "oxblood_cloth", seed=105)
    return {
        "id": "salt_purse",
        "title": "Purse of Grey Salt",
        "category": "pickup",
        "subdir": "pickups",
        "builder": b,
        "atlas": atlas,
        "frames": 1,
        "anim_fn": None,
        "action": None,
        "grip_m": (0.0, 0.0, 0.104),
        "max_tris": 350,
    }


def build_armour_patchwork() -> dict[str, Any]:
    """Folded stitched leather & riveted iron repair kit."""
    b = AngularMeshBuilder()
    # Bottom folded stitched leather pad
    b.add_box((0.0, 0.0, 0.006), (0.080, 0.102, 0.012), rot_euler=(0.0, 0.0, -0.06), zone=0, part="root")
    # Middle oxblood canvas backing slab
    b.add_box((0.0, 0.0, 0.017), (0.076, 0.096, 0.010), rot_euler=(0.0, 0.0, 0.03), zone=2, part="root")
    # Top riveted iron repair plate
    b.add_box((0.0, 0.0, 0.028), (0.072, 0.090, 0.011), rot_euler=(0.0, 0.0, 0.08), zone=1, part="root")
    # 4 chunky angular brass rivets on top corners
    for sx in (-0.024, 0.024):
        for sy in (-0.032, 0.032):
            b.add_pyramid(0.033, 0.039, 0.0055, 0.0055, sides=4, cx=sx, cy=sy, zone=3, part="root")
    # Diagonal brass binding strap & chapel diamond stud
    b.add_box((0.0, 0.0, 0.035), (0.076, 0.014, 0.005), rot_euler=(0.0, 0.0, 0.08), zone=3, part="root")
    b.add_diamond_gem((0.0, 0.0, 0.038), 0.012, 0.014, 0.006, sides=4, zone=3, part="root")

    atlas = build_quad_atlas("dark_leather", "rusted_iron", "oxblood_cloth", "tarnished_brass", seed=106)
    return {
        "id": "armour_patchwork",
        "title": "Armour Patchwork",
        "category": "pickup",
        "subdir": "pickups",
        "builder": b,
        "atlas": atlas,
        "frames": 1,
        "anim_fn": None,
        "action": None,
        "grip_m": (0.0, 0.0, 0.020),
        "max_tris": 350,
    }


def build_sharpening_stone() -> dict[str, Any]:
    """Beveled rectangular whetstone slab in strapped leather sleeve."""
    b = AngularMeshBuilder()
    # Beveled angular grey slate whetstone (16 cm long along Y, 5.2 cm tall)
    profile = [
        (-0.082, 0.014),
        (-0.068, 0.000),
        (0.066, 0.000),
        (0.080, 0.014),
        (0.064, 0.048),
        (-0.056, 0.054),
    ]
    b.add_extruded_poly_x(profile, -0.020, 0.020, zone=0, part="root")
    # Honed steel edge strip along upper bevel
    b.add_box((0.0, 0.008, 0.052), (0.034, 0.112, 0.005), rot_euler=(0.05, 0.0, 0.0), zone=2, part="root")
    # Strapped dark leather sleeve wrapping the rear half
    b.add_box((0.0, -0.046, 0.027), (0.046, 0.056, 0.052), zone=1, part="root")
    # Brass retention strap & buckle around sleeve
    b.add_box((0.0, -0.026, 0.028), (0.050, 0.012, 0.056), zone=3, part="root")
    b.add_box((0.026, -0.026, 0.028), (0.006, 0.018, 0.018), zone=3, part="root")
    # Hanging leather thumb loop at rear end
    b.add_path(
        [(0.0, -0.074, 0.022), (0.006, -0.094, 0.032), (0.0, -0.092, 0.046), (-0.004, -0.072, 0.038)],
        0.0036, sides=4, zone=1, part="root",
    )

    atlas = build_quad_atlas("slate_stone", "dark_leather", "silver_pewter", "tarnished_brass", seed=107)
    return {
        "id": "sharpening_stone",
        "title": "Sharpening Stone",
        "category": "pickup",
        "subdir": "pickups",
        "builder": b,
        "atlas": atlas,
        "frames": 1,
        "anim_fn": None,
        "action": None,
        "grip_m": (0.0, -0.042, 0.028),
        "max_tris": 350,
    }


def build_mourning_coin() -> dict[str, Any]:
    """Octagonal embossed tarnished silver/pewter funerary coin standing upright."""
    b = AngularMeshBuilder()
    # Upright octagonal coin body (radius 0.048 m, standing on flat bottom edge z=0)
    r_out = 0.048
    cz = r_out * math.cos(math.pi / 8.0)  # Exact flat-edge ground height
    oct_pts = [
        (r_out * math.cos(math.pi / 8.0 + 2.0 * math.pi * i / 8.0),
         cz + r_out * math.sin(math.pi / 8.0 + 2.0 * math.pi * i / 8.0))
        for i in range(8)
    ]
    b.add_extruded_poly_x(oct_pts, -0.006, 0.006, zone=0, part="root")
    # Raised inner octagonal bezel ring on both faces
    r_in = 0.037
    in_pts = [
        (r_in * math.cos(math.pi / 8.0 + 2.0 * math.pi * i / 8.0),
         cz + r_in * math.sin(math.pi / 8.0 + 2.0 * math.pi * i / 8.0))
        for i in range(8)
    ]
    b.add_extruded_poly_x(in_pts, -0.0085, 0.0085, zone=1, part="root")
    # Embossed angular funerary skull / diamond emblem on both faces
    for sx in (-1.0, 1.0):
        b.add_diamond_gem((sx * 0.0095, 0.0, cz + 0.004), 0.0035, 0.017, 0.023, sides=4, zone=2, part="root")
        b.add_box((sx * 0.011, 0.0, cz - 0.012), (0.003, 0.014, 0.007), zone=2, part="root")
        b.add_box((sx * 0.012, 0.006, cz + 0.006), (0.002, 0.0045, 0.0045), zone=3, part="root")
        b.add_box((sx * 0.012, -0.006, cz + 0.006), (0.002, 0.0045, 0.0045), zone=3, part="root")

    atlas = build_quad_atlas("silver_pewter", "rusted_iron", "bone_ivory", "oxblood_cloth", seed=108)
    return {
        "id": "mourning_coin",
        "title": "Mourning Coin",
        "category": "pickup",
        "subdir": "pickups",
        "builder": b,
        "atlas": atlas,
        "frames": 1,
        "anim_fn": None,
        "action": None,
        "grip_m": (0.0, 0.0, cz),
        "max_tris": 350,
    }


def build_wax_pass() -> dict[str, Any]:
    """Sealed Ward Pass — folded angular vellum warrant with crimson hexagonal wax seal & ribbon."""
    b = AngularMeshBuilder()
    # Folded angular parchment warrant standing upright (16.4 cm tall)
    sheet_pts = [
        (-0.052, 0.000),
        (0.048, 0.000),
        (0.050, 0.144),
        (0.032, 0.164),
        (-0.051, 0.156),
    ]
    b.add_extruded_poly_x(sheet_pts, -0.0035, 0.0035, zone=0, part="root")
    # Folded upper flap crease on +X front
    flap_pts = [
        (-0.049, 0.098),
        (0.047, 0.098),
        (0.048, 0.142),
        (0.031, 0.160),
        (-0.049, 0.153),
    ]
    b.add_extruded_poly_x(flap_pts, 0.0035, 0.0065, zone=0, part="root")
    # Prominent crimson hexagonal wax seal on +X front
    seal_pts = [
        (0.010 + 0.022 * math.cos(2.0 * math.pi * i / 6.0),
         0.078 + 0.022 * math.sin(2.0 * math.pi * i / 6.0))
        for i in range(6)
    ]
    b.add_extruded_poly_x(seal_pts, 0.0055, 0.0125, zone=1, part="root")
    # Raised brass stamp rim on wax seal
    rim_pts = [
        (0.010 + 0.013 * math.cos(2.0 * math.pi * i / 6.0),
         0.078 + 0.013 * math.sin(2.0 * math.pi * i / 6.0))
        for i in range(6)
    ]
    b.add_extruded_poly_x(rim_pts, 0.0120, 0.0145, zone=3, part="root")
    # Two forked oxblood velvet ribbon tails hanging from the seal
    b.add_extruded_poly_x(
        [(0.002, 0.068), (0.010, 0.068), (-0.006, 0.022), (-0.016, 0.032)],
        0.0040, 0.0075, zone=2, part="root",
    )
    b.add_extruded_poly_x(
        [(0.010, 0.068), (0.019, 0.068), (0.034, 0.026), (0.022, 0.018)],
        0.0040, 0.0075, zone=2, part="root",
    )

    atlas = build_quad_atlas("vellum_script", "wax_seal", "oxblood_cloth", "tarnished_brass", seed=109)
    return {
        "id": "wax_pass",
        "title": "Sealed Ward Pass",
        "category": "pickup",
        "subdir": "pickups",
        "builder": b,
        "atlas": atlas,
        "frames": 1,
        "anim_fn": None,
        "action": None,
        "grip_m": (0.0, 0.0, 0.090),
        "max_tris": 350,
    }


def build_lancet_key() -> dict[str, Any]:
    """Gothic lancet-bow skeleton key with angular bit wards & suspended teal enamel drop."""
    b = AngularMeshBuilder()
    # 6-sided tapered brass shaft standing on tip (18.2 cm total height)
    b.add_stacked_prism(
        [(0.000, 0.0055, 0.0055), (0.008, 0.0070, 0.0070), (0.114, 0.0085, 0.0085)],
        sides=6, zone=0, part="root",
    )
    # Brass collar ring below bow
    b.add_stacked_prism(
        [(0.106, 0.013, 0.013), (0.114, 0.013, 0.013)],
        sides=6, zone=3, part="root",
    )
    # Open gothic pointed-lancet bow (crisp angular struts framing negative space)
    arch = [
        (0.0, -0.008, 0.112),
        (0.0, -0.034, 0.132),
        (0.0, -0.036, 0.152),
        (0.0, -0.018, 0.172),
        (0.0, 0.0, 0.182),
        (0.0, 0.018, 0.172),
        (0.0, 0.036, 0.152),
        (0.0, 0.034, 0.132),
        (0.0, 0.008, 0.112),
    ]
    b.add_path(arch, 0.0058, sides=4, zone=0, part="root")
    # Suspended faceted teal enamel teardrop inside lancet negative space
    b.add_diamond_gem((0.0, 0.0, 0.146), 0.008, 0.011, 0.017, sides=4, zone=2, part="root")
    # 3 angular iron bit wards extending along +Y
    for wz, wy in ((0.014, 0.033), (0.027, 0.022), (0.040, 0.029)):
        b.add_box((0.0, wy * 0.5, wz), (0.010, wy, 0.0085), zone=1, part="root")
    # Crossbar linking bit wards for gothic ward silhouette
    b.add_box((0.0, 0.026, 0.027), (0.008, 0.007, 0.026), zone=1, part="root")

    atlas = build_quad_atlas("tarnished_brass", "rusted_iron", "teal_glass", "charred_copper", seed=110)
    return {
        "id": "lancet_key",
        "title": "Lancet Key",
        "category": "pickup",
        "subdir": "pickups",
        "builder": b,
        "atlas": atlas,
        "frames": 1,
        "anim_fn": None,
        "action": None,
        "grip_m": (0.0, 0.0, 0.144),
        "max_tris": 350,
    }


def build_wake_register() -> dict[str, Any]:
    """Grimoire / Wake Register — brass-clasped leather ledger, 16f closed -> open rune spread."""
    b = AngularMeshBuilder()
    # Upright book standing on z=0 (16.9 cm tall, 13.0 cm wide along Y, 4.2 cm thick along X)
    # Heavy dark leather spine at y = -0.062
    b.add_box((0.0, -0.063, 0.084), (0.042, 0.010, 0.168), zone=0, part="root")

    # Back cover (-X side) + left half page block (hinges slightly back when opened)
    b.add_box((-0.019, 0.000, 0.084), (0.007, 0.128, 0.168), zone=0, part="back_leaf")
    b.add_box((-0.008, -0.002, 0.084), (0.015, 0.118, 0.156), zone=1, part="back_leaf")
    for sy in (-0.052, 0.052):
        for sz in (0.012, 0.156):
            b.add_box((-0.023, sy, sz), (0.004, 0.018, 0.018), zone=2, part="back_leaf")

    # Front cover (+X side) + right half page block (hinges wide open 115 deg!)
    b.add_box((0.019, 0.000, 0.084), (0.007, 0.128, 0.168), zone=0, part="front_leaf")
    b.add_box((0.008, -0.002, 0.084), (0.015, 0.118, 0.156), zone=1, part="front_leaf")
    # Brass corner bosses on front cover
    for sy in (-0.052, 0.052):
        for sz in (0.012, 0.156):
            b.add_box((0.023, sy, sz), (0.004, 0.018, 0.018), zone=2, part="front_leaf")
    # Brass clasp strap & crimson wax medallion on front cover
    b.add_box((0.023, 0.048, 0.084), (0.006, 0.032, 0.018), zone=2, part="front_leaf")
    b.add_diamond_gem((0.025, 0.004, 0.086), 0.005, 0.022, 0.028, sides=4, zone=3, part="front_leaf")

    def anim(part: str, f: int) -> tuple[tuple[float, float, float], tuple[float, float, float], tuple[float, float, float]]:
        t = _ease_open_16(f)
        if part == "front_leaf":
            # Hinge open into a wide V-spread displaying both rune-inscribed pages toward +X/+Y
            return ((0.016, -0.058, 0.084), (0.0, 0.0, -t * 0.92), (0.0, 0.0, 0.0))
        if part == "back_leaf":
            return ((-0.016, -0.058, 0.084), (0.0, 0.0, t * 0.42), (0.0, 0.0, 0.0))
        return ((0.0, 0.0, 0.0), (0.0, 0.0, 0.0), (0.0, 0.0, 0.0))

    atlas = build_quad_atlas("oxblood_cloth", "rune_pages", "tarnished_brass", "wax_seal", seed=111)
    return {
        "id": "wake_register",
        "title": "Wake Register",
        "category": "pickup",
        "subdir": "pickups",
        "builder": b,
        "atlas": atlas,
        "frames": ANIM_FRAMES,
        "anim_fn": anim,
        "action": "open_register",
        "grip_m": (0.0, -0.058, 0.084),
        "max_tris": 350,
    }


# ---------------------------------------------------------------------------
# 6 Munition Caskets (1 empty + 5 loaded 6-round caskets, 16 frames each)
# ---------------------------------------------------------------------------

def build_casket(kind: str | None) -> dict[str, Any]:
    """Angular brass-cornered 6-cell divided ammo casket (16f lid closed -> open)."""
    b = AngularMeshBuilder()
    # Dimensions: 11.6 cm wide along Y, 6.8 cm deep along X, 4.4 cm closed height
    # Zone 0: dark lacquered wood & dividers (or cartridge casing for loaded)
    # Let's keep zones super crisp:
    #   q0 = wood_planks (box & lid)
    #   q1 = tarnished_brass (corner brackets, hinges, latch, rim)
    #   q2 = cartridge casing tile (or oxblood velvet for empty)
    #   q3 = cartridge tip tile (vivid color-coded ammo tip! or dark_leather for empty)
    # Base floor
    b.add_box((0.0, 0.0, 0.004), (0.068, 0.116, 0.008), zone=0, part="root")
    # Front (+X) & rear (-X) walls (tall enough to enclose all 6 cartridge tips cleanly at f0)
    b.add_box((0.031, 0.0, 0.027), (0.006, 0.116, 0.046), zone=0, part="root")
    b.add_box((-0.031, 0.0, 0.027), (0.006, 0.116, 0.046), zone=0, part="root")
    # Left (+Y) & right (-Y) walls
    b.add_box((0.0, 0.054, 0.027), (0.068, 0.008, 0.046), zone=0, part="root")
    b.add_box((0.0, -0.054, 0.027), (0.068, 0.008, 0.046), zone=0, part="root")
    # Internal 6-cell grid dividers (lower than cartridge tips so all 6 tips stand proud when open)
    for dy in (-0.017, 0.017):
        b.add_box((0.0, dy, 0.020), (0.056, 0.004, 0.026), zone=0, part="root")
    b.add_box((0.0, 0.0, 0.020), (0.004, 0.104, 0.026), zone=0, part="root")

    # 4 vertical brass corner brackets + front clasp + 2 rear brass hinges
    for sx in (-0.033, 0.033):
        for sy in (-0.056, 0.056):
            b.add_box((sx, sy, 0.026), (0.008, 0.008, 0.048), zone=1, part="root")
    b.add_box((0.035, 0.0, 0.038), (0.005, 0.022, 0.016), zone=1, part="root")
    for sy in (-0.034, 0.034):
        b.add_box((-0.035, sy, 0.049), (0.007, 0.016, 0.008), zone=1, part="root")

    # Hinged lid (pivots at rear top edge x = -0.033, z = 0.050; sits cleanly above cartridge tips)
    b.add_box((0.0, 0.0, 0.053), (0.068, 0.118, 0.006), zone=0, part="lid")
    b.add_box((0.033, 0.0, 0.053), (0.005, 0.120, 0.008), zone=1, part="lid")
    # Top color-coded emblem diamond on lid
    b.add_diamond_gem((0.0, 0.0, 0.057), 0.014, 0.020, 0.004, sides=4, zone=3 if kind else 1, part="lid")

    # 6 color-coded faceted cartridges inside the 6 cells (for loaded caskets)
    if kind is not None:
        for cy in (-0.035, 0.0, 0.035):
            for cx in (-0.014, 0.014):
                add_angular_cartridge(
                    b, kind, cx=cx, cy=cy, z_base=0.008,
                    casing_zone=2, tip_zone=3, trim_zone=1,
                    simple=True, part="root",
                )

    def anim(part: str, f: int) -> tuple[tuple[float, float, float], tuple[float, float, float], tuple[float, float, float]]:
        if part == "lid":
            t = _ease_open_16(f)
            # Rotate lid backward around -X rear hinge (-0.033, 0.0, 0.050) by -108 deg (-1.88 rad) around Y
            return ((-0.033, 0.0, 0.050), (0.0, -t * 1.88, 0.0), (0.0, 0.0, 0.0))
        return ((0.0, 0.0, 0.0), (0.0, 0.0, 0.0), (0.0, 0.0, 0.0))

    if kind is None:
        cid = "munition_casket_empty"
        title = "Munition Casket (Empty)"
        atlas = build_quad_atlas("wood_planks", "tarnished_brass", "oxblood_cloth", "dark_leather", seed=200)
    else:
        spec = ROUND_SPECS[kind]
        cid = f"casket_{kind}"
        title = f"Munition Casket ({kind.capitalize()})"
        atlas = build_quad_atlas(
            "wood_planks", "tarnished_brass", spec["casing_tile"], spec["tip_tile"],
            seed=201 + list(ROUND_SPECS.keys()).index(kind),
        )

    return {
        "id": cid,
        "title": title,
        "category": "casket",
        "subdir": "caskets",
        "ammo_type": kind or "empty",
        "builder": b,
        "atlas": atlas,
        "frames": ANIM_FRAMES,
        "anim_fn": anim,
        "action": "open_casket",
        "grip_m": (0.0, 0.0, 0.022),
        "max_tris": 550,
    }


# ---------------------------------------------------------------------------
# 5 Loose Cartridges (1 frame each)
# ---------------------------------------------------------------------------

def build_loose_round(kind: str) -> dict[str, Any]:
    spec = ROUND_SPECS[kind]
    b = AngularMeshBuilder()
    add_angular_cartridge(
        b, kind, cx=0.0, cy=0.0, z_base=0.0,
        casing_zone=0, tip_zone=1, trim_zone=2,
        simple=False, part="root",
    )
    atlas = build_quad_atlas(
        spec["casing_tile"], spec["tip_tile"], spec["trim_tile"], spec["accent_tile"],
        seed=301 + list(ROUND_SPECS.keys()).index(kind),
    )
    return {
        "id": f"round_{kind}",
        "title": spec["title"],
        "category": "round",
        "subdir": "rounds",
        "ammo_type": kind,
        "builder": b,
        "atlas": atlas,
        "frames": 1,
        "anim_fn": None,
        "action": None,
        "grip_m": (0.0, 0.0, 0.020),
        "max_tris": 350,
    }


# ---------------------------------------------------------------------------
# Export & Verification Driver
# ---------------------------------------------------------------------------

def export_item(spec: dict[str, Any], out_root: Path) -> dict[str, Any]:
    item_id: str = spec["id"]
    builder: AngularMeshBuilder = spec["builder"]
    part_names = list(builder.part_names)
    pos0, uv, tris, pids = builder.bake_flat_arrays()

    # Ground exact z_min = 0.000 m at rest frame f0
    z_shift = -float(pos0[:, 2].min())
    if abs(z_shift) > 1e-6:
        pos0 = pos0.copy()
        pos0[:, 2] += z_shift

    num_frames: int = int(spec["frames"])
    anim_fn: Callable | None = spec["anim_fn"]
    frames_pn: list[tuple[np.ndarray, np.ndarray]] = []
    frame_names: list[str] = []

    for f in range(num_frames):
        p_f = pos0.copy()
        if anim_fn is not None and f > 0:
            for pi, pname in enumerate(part_names):
                mask = pids == pi
                if not np.any(mask):
                    continue
                piv, rot, trans = anim_fn(pname, f)
                if not any(rot) and not any(trans):
                    continue
                pv = np.array([piv[0], piv[1], piv[2] + z_shift], dtype=np.float64)
                rmat = _rot_matrix_xyz(rot[0], rot[1], rot[2])
                tr = np.array(trans, dtype=np.float64)
                p_f[mask] = (p_f[mask] - pv) @ rmat.T + pv + tr
        norms_f = _compute_flat_normals(p_f, tris)
        frames_pn.append((p_f, norms_f))
        if num_frames == 1:
            frame_names.append("rest")
        else:
            frame_names.append(f"{spec['action']}_{f:02d}")

    # Save 256x256 RGB555 Bayer TGA skin
    skins_dir = out_root / "skins"
    _, skin_rel = save_hashed_tga(skins_dir, spec["atlas"], prefix=item_id)

    # Tags: tag_origin + tag_grip
    ident = np.eye(3, dtype=np.float64)
    gx, gy, gz = spec["grip_m"]
    grip_vec = np.array([gx, gy, gz + z_shift], dtype=np.float64)
    tags = [
        ("tag_origin", [(np.zeros(3, dtype=np.float64), ident)] * num_frames),
        ("tag_grip", [(grip_vec, ident)] * num_frames),
    ]

    md3_rel = f"models/{spec['subdir']}/{item_id}.md3"
    md3_path = out_root / md3_rel
    stats = write_md3(
        md3_path,
        surfaces=[(item_id, skin_rel, uv, tris, frames_pn)],
        tags=tags,
        num_frames=num_frames,
        frame_names=frame_names,
        auto_split=True,
    )

    # Validate binary MD3 contract
    doc0 = read_md3(md3_path, frame=0)
    total_tris = sum(len(s["tris"]) for s in doc0["surfaces"])
    if total_tris > spec["max_tris"]:
        raise ValueError(f"{item_id}: {total_tris} tris exceeds cap {spec['max_tris']}")
    z_min0 = min(float(s["points_m"][:, 2].min()) for s in doc0["surfaces"])
    if abs(z_min0) > 0.005:
        raise ValueError(f"{item_id}: z_min={z_min0:.4f}m not grounded")
    for req_tag in ("tag_origin", "tag_grip"):
        if req_tag not in doc0["tags"]:
            raise ValueError(f"{item_id}: missing {req_tag}")

    motion_max_m = 0.0
    if num_frames > 1:
        doc12 = read_md3(md3_path, frame=min(12, num_frames - 1))
        for s0, s12 in zip(doc0["surfaces"], doc12["surfaces"]):
            disp = np.linalg.norm(s12["points_m"] - s0["points_m"], axis=1).max()
            motion_max_m = max(motion_max_m, float(disp))
        if motion_max_m < 0.015:
            raise ValueError(f"{item_id}: animated motion f0->f12 too small ({motion_max_m:.4f}m)")

    sha256 = hashlib.sha256(md3_path.read_bytes()).hexdigest()
    meta: dict[str, Any] = {
        "id": item_id,
        "title": spec["title"],
        "category": spec["category"],
        "style": "saturn_psx_angular",
        "model": md3_rel,
        "skin": skin_rel,
        "tex_size": 256,
        "frames": num_frames,
        "fps": FPS,
        "action": spec["action"],
        "motion_f0_f12_m": round(motion_max_m, 4),
        "tags": sorted(doc0["tags"].keys()),
        "surfaces": stats["surfaces"],
        "triangles": stats["triangles"],
        "vertices": stats["vertices"],
        "bounds_rest_m": stats["bounds_rest_m"],
        "bounds_all_m": stats["bounds_all_m"],
        "byte_size": stats["byte_size"],
        "md3_sha256": sha256,
    }
    if "ammo_type" in spec:
        meta["ammo_type"] = spec["ammo_type"]

    meta_dir = out_root / "meta"
    meta_dir.mkdir(parents=True, exist_ok=True)
    (meta_dir / f"{item_id}.json").write_text(json.dumps(meta, indent=2) + "\n", encoding="utf-8")
    return meta


def main() -> None:
    specs = [
        # 11 Active Inventory Pickups
        build_mercy_phial(),
        build_pilgrim_lantern(),
        build_incense_cone(),
        build_suture_spool(),
        build_salt_purse(),
        build_armour_patchwork(),
        build_sharpening_stone(),
        build_mourning_coin(),
        build_wax_pass(),
        build_lancet_key(),
        build_wake_register(),
        # 6 Munition Caskets
        build_casket(None),
        build_casket("plain"),
        build_casket("heavy"),
        build_casket("cinder"),
        build_casket("bile"),
        build_casket("aether"),
        # 5 Loose Cartridges
        build_loose_round("plain"),
        build_loose_round("heavy"),
        build_loose_round("cinder"),
        build_loose_round("bile"),
        build_loose_round("aether"),
    ]

    results = []
    seen_hashes: set[str] = set()
    for sp in specs:
        meta = export_item(sp, THIS_DIR)
        if meta["md3_sha256"] in seen_hashes:
            raise ValueError(f"Duplicate MD3 hash for {meta['id']}")
        seen_hashes.add(meta["md3_sha256"])
        results.append(meta)
        print(
            f"[ok] {meta['id']:22s} | {meta['triangles']:3d} tris | "
            f"{meta['frames']:2d}f | mot={meta['motion_f0_f12_m']:.3f}m | "
            f"size={meta['bounds_rest_m']['size']} | {meta['model']}"
        )

    print(f"\nBuilt {len(results)}/22 Saturn/PSX pickup, casket & cartridge MD3s cleanly.")


if __name__ == "__main__":
    main()
