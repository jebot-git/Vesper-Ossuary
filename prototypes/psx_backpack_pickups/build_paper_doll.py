#!/usr/bin/env python3
"""Build Saturn/PSX angular low-poly MD3 Paper Doll (`models/paper_doll.md3` + `skins/paper_doll.tga`).

Articulated aged-wood, chalky-bone, oxblood-linen & tarnished-brass dressmaker's mannequin
calibrated strictly to all 6 PSX armour sets (`prototypes/psx_props_armour/`) at the native
doll scale (`0.151`), with feet anchored at `tag_origin = (0, 0, 0)` facing Engine -Z (+X MD3)
so `placeArmour(origin, 0.151f, false, true, wear)` wraps squarely around the mannequin with
zero floating or clipping.

Run in Blender 5.4:
    TMPDIR="$PWD/build/.tmp" blender -b --factory-startup --python-exit-code 1 \
        -P prototypes/psx_backpack_pickups/build_paper_doll.py

Outputs:
  - prototypes/psx_backpack_pickups/models/paper_doll.md3
  - prototypes/psx_backpack_pickups/skins/paper_doll.tga
  - Updates prototypes/psx_backpack_pickups/manifest.json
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

from md3_writer import read_md3, write_md3  # noqa: E402
from psx_painter import quantize_rgb555_bayer  # noqa: E402

DOLL_SCALE = 0.151  # Exact worn-armour scale in native/controls_scene.cpp:13656
MAX_TRIS = 1200

# Padded UV quadrants in 256x256 skins/paper_doll.tga (top-down MD3 UV space)
DOLL_ZONES: dict[str, tuple[float, float, float, float]] = {
    "wood":    (0.015, 0.485, 0.015, 0.485),  # Q1: Aged carved ash dressmaker's wood (limbs)
    "bone":    (0.515, 0.985, 0.015, 0.485),  # Q2: Chalky carved bone/ivory (sculpted head)
    "oxblood": (0.015, 0.485, 0.515, 0.985),  # Q3: Stitched oxblood tailor's canvas bust (torso)
    "brass":   (0.515, 0.985, 0.515, 0.735),  # Q4-top: Tarnished brass articulated ball-joints
    "walnut":  (0.515, 0.985, 0.765, 0.985),  # Q4-bot: Deep dark walnut stand pedestal
}

# Authoritative slot anchor positions in full-scale human metres (feet at Y=0, facing -Z Engine),
# multiplied by DOLL_SCALE (0.151) when written as MD3 tags!
SLOT_ANCHORS_HUMAN_ENG: dict[str, tuple[float, float, float]] = {
    "tag_origin":     (0.000, 0.000,  0.000),
    "tag_slot_head":  (0.000, 1.670,  0.000),
    "tag_slot_chest": (0.000, 1.180,  0.000),
    "tag_slot_arms":  (0.250, 1.100, -0.012),
    "tag_slot_legs":  (0.000, 0.470, -0.010),
}


def engine_to_md3(pts: np.ndarray) -> np.ndarray:
    """Exact inverse of vesper::md3::Model direction(-y, z, -x)."""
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


# ---------------------------------------------------------------------------
# Crisp 256x256 RGB555 + 4x4 Bayer TGA Painter (`skins/paper_doll.tga`)
# ---------------------------------------------------------------------------
def _pixel_noise(h: int, w: int, gy: int, gx: int, rng: np.random.Generator) -> np.ndarray:
    grid = rng.random((gy, gx), dtype=np.float32)
    yi = np.floor(np.linspace(0.0, gy, h, endpoint=False)).astype(np.int32) % gy
    xi = np.floor(np.linspace(0.0, gx, w, endpoint=False)).astype(np.int32) % gx
    return grid[yi[:, None], xi[None, :]]


def _fbm(h: int, w: int, rng: np.random.Generator, octaves: tuple[tuple[int, int, float], ...]) -> np.ndarray:
    acc = np.zeros((h, w), dtype=np.float32)
    ws = 0.0
    for gy, gx, wt in octaves:
        acc += _pixel_noise(h, w, gy, gx, rng) * wt
        ws += wt
    return acc / max(ws, 1e-6)


def _write_tga_32(path: Path, rgb_u8: np.ndarray) -> None:
    h, w, _ = rgb_u8.shape
    rgba = np.empty((h, w, 4), dtype=np.uint8)
    rgba[..., 0] = rgb_u8[..., 2]
    rgba[..., 1] = rgb_u8[..., 1]
    rgba[..., 2] = rgb_u8[..., 0]
    rgba[..., 3] = 255
    hdr = struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, w, h, 32, 0x28)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(hdr + rgba.tobytes())


def paint_paper_doll_tga(out_path: Path, size: int = 256) -> None:
    half = size // 2
    qtr = size // 4
    rng = np.random.default_rng(0xD011F177)
    atlas = np.zeros((size, size, 3), dtype=np.float32)

    yy, xx = np.mgrid[0:half, 0:half].astype(np.float32)
    u, v = xx / half, yy / half

    # Q1 (Top-Left): Aged Carved Ash Dressmaker's Wood (fine vertical grain + joint lathe rings)
    n_w = _fbm(half, half, rng, ((8, 32, 0.55), (16, 64, 0.30), (32, 16, 0.15)))
    grit = rng.random((half, half), dtype=np.float32)
    grain = 0.5 + 0.5 * np.sin((u * 14.0 + n_w * 2.4) * math.pi)
    lathe = (np.abs((v * 4.0) % 1.0 - 0.5) < 0.025).astype(np.float32)
    w_base = np.array([0.62, 0.50, 0.36], dtype=np.float32)
    w_dark = np.array([0.27, 0.19, 0.12], dtype=np.float32)
    w_hi = np.array([0.78, 0.67, 0.50], dtype=np.float32)
    sh = np.clip(0.48 + 0.24 * grain + (n_w - 0.5) * 0.22 + (grit - 0.5) * 0.08 - lathe * 0.30, 0.0, 1.0)
    col = w_dark * (1.0 - sh[..., None]) + w_base * (1.22 * sh[..., None])
    col = col * (1.0 - (grain > 0.80)[..., None] * 0.22) + w_hi * ((grain > 0.80)[..., None] * 0.22)
    atlas[0:half, 0:half] = quantize_rgb555_bayer(np.clip(col, 0.0, 1.0), dither_amt=0.062)

    # Q2 (Top-Right): Chalky Aged Bone / Carved Ivory Head (tailor's centerline & brow guide)
    n_b = _fbm(half, half, rng, ((8, 8, 0.55), (16, 16, 0.30), (32, 32, 0.15)))
    grit = rng.random((half, half), dtype=np.float32)
    seam_v = (np.abs(u - 0.50) < 0.018).astype(np.float32)
    seam_h = (np.abs(v - 0.44) < 0.016).astype(np.float32)
    b_base = np.array([0.82, 0.77, 0.67], dtype=np.float32)
    b_dark = np.array([0.46, 0.40, 0.33], dtype=np.float32)
    b_seam = np.array([0.36, 0.26, 0.21], dtype=np.float32)
    bsh = np.clip(0.62 + (n_b - 0.5) * 0.26 + (grit - 0.5) * 0.07, 0.0, 1.0)
    col = b_dark * (1.0 - bsh[..., None]) + b_base * (1.14 * bsh[..., None])
    seam = np.maximum(seam_v, seam_h) * 0.55
    col = col * (1.0 - seam[..., None]) + b_seam * seam[..., None]
    atlas[0:half, half:size] = quantize_rgb555_bayer(np.clip(col, 0.0, 1.0), dither_amt=0.056)

    # Q3 (Bottom-Left): Stitched Oxblood Infirmary Tailor's Linen Bust (princess seams + waist tape)
    n_c = _fbm(half, half, rng, ((8, 8, 0.55), (24, 24, 0.45)))
    grit = rng.random((half, half), dtype=np.float32)
    weave = (((yy.astype(np.int32) // 2) + (xx.astype(np.int32) // 2)) % 2).astype(np.float32)
    seam_u = ((np.abs(u - 0.25) < 0.016) | (np.abs(u - 0.50) < 0.018) | (np.abs(u - 0.75) < 0.016)).astype(np.float32)
    stitch = (seam_u > 0.5) & (((yy.astype(np.int32) // 4) % 2) == 0)
    waist_tape = (np.abs(v - 0.78) < 0.036).astype(np.float32)
    ox_base = np.array([0.50, 0.16, 0.17], dtype=np.float32)
    ox_dark = np.array([0.19, 0.05, 0.06], dtype=np.float32)
    ox_thread = np.array([0.85, 0.77, 0.62], dtype=np.float32)
    ox_tape = np.array([0.22, 0.18, 0.16], dtype=np.float32)
    osh = np.clip(0.54 + 0.10 * weave + (n_c - 0.5) * 0.26 + (grit - 0.5) * 0.08, 0.0, 1.0)
    col = ox_dark * (1.0 - osh[..., None]) + ox_base * (1.28 * osh[..., None])
    col = col * (1.0 - seam_u[..., None] * 0.55) + ox_dark * (seam_u[..., None] * 0.55)
    col = col * (1.0 - stitch[..., None].astype(np.float32) * 0.82) + ox_thread * (stitch[..., None].astype(np.float32) * 0.82)
    col = col * (1.0 - waist_tape[..., None] * 0.85) + ox_tape * (waist_tape[..., None] * 0.85)
    atlas[half:size, 0:half] = quantize_rgb555_bayer(np.clip(col, 0.0, 1.0), dither_amt=0.066)

    # Q4 Top (Brass): Tarnished Brass Articulated Ball-Joints & Trim
    yyq, xxq = np.mgrid[0:qtr, 0:half].astype(np.float32)
    uq, vq = xxq / half, yyq / qtr
    nb = _fbm(qtr, half, rng, ((6, 12, 0.55), (12, 24, 0.45)))
    rim = ((uq < 0.07) | (uq > 0.93) | (vq < 0.10) | (vq > 0.90)).astype(np.float32)
    br_base = np.array([0.76, 0.60, 0.27], dtype=np.float32)
    br_dark = np.array([0.25, 0.17, 0.07], dtype=np.float32)
    br_hi = np.array([0.95, 0.86, 0.52], dtype=np.float32)
    msh = np.clip(0.56 + (nb - 0.5) * 0.34, 0.0, 1.0)
    col = br_dark * (1.0 - msh[..., None]) + br_base * (1.26 * msh[..., None])
    col = col * (1.0 - rim[..., None] * 0.38) + br_hi * (rim[..., None] * 0.38)
    atlas[half:half + qtr, half:size] = quantize_rgb555_bayer(np.clip(col, 0.0, 1.0), dither_amt=0.062)

    # Q4 Bottom (Walnut): Deep Dark Stained Walnut Tailor's Pedestal Base
    nw = _fbm(qtr, half, rng, ((6, 20, 0.6), (12, 40, 0.4)))
    gr = 0.5 + 0.5 * np.sin((uq * 12.0 + nw * 2.0) * math.pi)
    wa_base = np.array([0.24, 0.17, 0.12], dtype=np.float32)
    wa_dark = np.array([0.09, 0.06, 0.05], dtype=np.float32)
    wa_hi = np.array([0.38, 0.28, 0.20], dtype=np.float32)
    wsh = np.clip(0.50 + 0.26 * gr + (nw - 0.5) * 0.25, 0.0, 1.0)
    col = wa_dark * (1.0 - wsh[..., None]) + wa_base * (1.35 * wsh[..., None])
    col = col * (1.0 - (gr > 0.82)[..., None] * 0.28) + wa_hi * ((gr > 0.82)[..., None] * 0.28)
    atlas[half + qtr:size, half:size] = quantize_rgb555_bayer(np.clip(col, 0.0, 1.0), dither_amt=0.064)

    rgb_u8 = np.rint(np.clip(atlas, 0.0, 1.0) * 255.0).astype(np.uint8)
    _write_tga_32(out_path, rgb_u8)


# ---------------------------------------------------------------------------
# Pure Angular Saturn/PSX Mannequin Builder (Engine Space, Full Human Metres -> *DOLL_SCALE)
# ---------------------------------------------------------------------------
def _unit(v: np.ndarray) -> np.ndarray:
    n = float(np.linalg.norm(v))
    return v / n if n > 1e-9 else np.array([0.0, 1.0, 0.0], dtype=np.float64)


def _ortho_frame(axis: np.ndarray, hint: np.ndarray) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    w = _unit(axis)
    v = hint - w * float(np.dot(hint, w))
    if np.linalg.norm(v) < 1e-6:
        alt = np.array([0.0, 0.0, -1.0]) if abs(w[2]) < 0.8 else np.array([1.0, 0.0, 0.0])
        v = alt - w * float(np.dot(alt, w))
    v = _unit(v)
    u = _unit(np.cross(v, w))
    v = _unit(np.cross(w, u))
    return u, v, w


class MannequinBuilder:
    def __init__(self) -> None:
        self.tris_v: list[np.ndarray] = []
        self.tris_uv: list[np.ndarray] = []

    def _commit_bmesh(self, bm: bmesh.types.BMesh, zone: str) -> None:
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bmesh.ops.triangulate(bm, faces=bm.faces)
        bm.faces.ensure_lookup_table()
        u0, u1, v0, v1 = DOLL_ZONES[zone]
        du, dv = u1 - u0, v1 - v0

        all_co = np.array([[v.co.x, v.co.y, v.co.z] for v in bm.verts], dtype=np.float64)
        lo = all_co.min(axis=0)
        span = np.maximum(all_co.max(axis=0) - lo, 1e-4)

        tv, tuv = [], []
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
                uvs.append([u0 + float(np.clip(lu, 0.0, 1.0)) * du, v0 + float(np.clip(lv, 0.0, 1.0)) * dv])
            tv.append(pts)
            tuv.append(uvs)
        bm.free()
        if tv:
            self.tris_v.append(np.asarray(tv, dtype=np.float64))
            self.tris_uv.append(np.asarray(tuv, dtype=np.float32))

    def add_vertical_loft(
        self,
        stations: list[tuple[float, float, float, float, float]],
        sides: int,
        zone: str,
        phase_rad: float = 0.0,
    ) -> None:
        """Loft stations = [(y, cx, cz, rx, rz), ...] in Engine Y-up metres."""
        bm = bmesh.new()
        rings = []
        for y, cx, cz, rx, rz in stations:
            ring = []
            for i in range(sides):
                a = phase_rad + 2.0 * math.pi * i / sides
                ring.append(bm.verts.new((cx + rx * math.cos(a), y, cz + rz * math.sin(a))))
            rings.append(ring)
        for ri in range(len(rings) - 1):
            r0, r1 = rings[ri], rings[ri + 1]
            for i in range(sides):
                j = (i + 1) % sides
                bm.faces.new([r0[i], r0[j], r1[j], r1[i]])
        bm.faces.new(rings[0][::-1])
        bm.faces.new(rings[-1])
        self._commit_bmesh(bm, zone)

    def add_limb_prism(
        self,
        p0: tuple[float, float, float],
        p1: tuple[float, float, float],
        r0: tuple[float, float],
        r1: tuple[float, float],
        sides: int,
        zone: str,
        fwd_hint: tuple[float, float, float] = (0.0, 0.0, -1.0),
        phase_rad: float = 0.0,
    ) -> None:
        a = np.asarray(p0, dtype=np.float64)
        b = np.asarray(p1, dtype=np.float64)
        u, v, w = _ortho_frame(b - a, np.asarray(fwd_hint, dtype=np.float64))
        bm = bmesh.new()
        rings = []
        for pt, (rx, rz) in ((a, r0), (b, r1)):
            ring = []
            for i in range(sides):
                ang = phase_rad + 2.0 * math.pi * i / sides
                c = pt + u * (rx * math.cos(ang)) + v * (rz * math.sin(ang))
                ring.append(bm.verts.new(tuple(c)))
            rings.append(ring)
        r0_v, r1_v = rings
        for i in range(sides):
            j = (i + 1) % sides
            bm.faces.new([r0_v[i], r0_v[j], r1_v[j], r1_v[i]])
        bm.faces.new(r0_v[::-1])
        bm.faces.new(r1_v)
        self._commit_bmesh(bm, zone)

    def add_octa_joint(
        self,
        center: tuple[float, float, float],
        radii: tuple[float, float, float],
        zone: str = "brass",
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
        self._commit_bmesh(bm, zone)

    def add_box(
        self,
        center: tuple[float, float, float],
        half: tuple[float, float, float],
        zone: str,
    ) -> None:
        cx, cy, cz = center
        hx, hy, hz = half
        bm = bmesh.new()
        cs = [
            (cx - hx, cy - hy, cz - hz), (cx + hx, cy - hy, cz - hz),
            (cx + hx, cy + hy, cz - hz), (cx - hx, cy + hy, cz - hz),
            (cx - hx, cy - hy, cz + hz), (cx + hx, cy - hy, cz + hz),
            (cx + hx, cy + hy, cz + hz), (cx - hx, cy + hy, cz + hz),
        ]
        vs = [bm.verts.new(c) for c in cs]
        for fi in ((0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (2, 3, 7, 6), (1, 2, 6, 5), (3, 0, 4, 7)):
            bm.faces.new([vs[i] for i in fi])
        self._commit_bmesh(bm, zone)

    def finalize_scaled(self, scale: float) -> tuple[np.ndarray, np.ndarray]:
        v = np.concatenate(self.tris_v, axis=0).reshape(-1, 3) * scale
        uv = np.concatenate(self.tris_uv, axis=0).reshape(-1, 2)
        return v, uv


def build_paper_doll_geometry() -> tuple[np.ndarray, np.ndarray]:
    """Construct angular Saturn/PSX articulated dressmaker's mannequin in Engine space (doll scale)."""
    mb = MannequinBuilder()

    # 1. Octagonal dark walnut tailor's pedestal plinth + tarnished brass trim ring (strictly y <= 0.002)
    mb.add_vertical_loft(
        stations=[
            (-0.030, 0.0, -0.020, 0.168, 0.150),
            (-0.012, 0.0, -0.020, 0.162, 0.145),
            (0.000,  0.0, -0.020, 0.146, 0.132),
        ],
        sides=8, zone="walnut", phase_rad=math.pi / 8.0,
    )
    mb.add_vertical_loft(
        stations=[
            (-0.014, 0.0, -0.020, 0.166, 0.149),
            (-0.006, 0.0, -0.020, 0.162, 0.145),
        ],
        sides=8, zone="brass", phase_rad=math.pi / 8.0,
    )

    # 2. Articulated Dressmaker's Torso / Bust (oxblood stitched canvas, strictly inside all 6 body armours!)
    #    Safe inner bounds verified across all 6 sets:
    #    waist y=0.95: rx<=0.125, rz<=0.098 | chest y=1.18: rx<=0.140, rz<=0.104 | shoulders y=1.40: rx<=0.156, rz<=0.095
    mb.add_vertical_loft(
        stations=[
            (0.810, 0.0, -0.004, 0.124, 0.088),  # Pelvis base
            (0.920, 0.0, -0.006, 0.114, 0.084),  # Sculpted narrow waist
            (1.120, 0.0, -0.008, 0.132, 0.096),  # Ribcage taper
            (1.280, 0.0, -0.008, 0.142, 0.098),  # Broad chest / sternum
            (1.410, 0.0, -0.004, 0.152, 0.086),  # Shoulder yoke
            (1.455, 0.0, -0.002, 0.076, 0.066),  # Collar bevel
        ],
        sides=8, zone="oxblood", phase_rad=math.pi / 8.0,
    )
    # Tarnished brass collar ring & waist belt hoop on the mannequin torso
    mb.add_vertical_loft(
        stations=[
            (1.432, 0.0, -0.002, 0.062, 0.058),
            (1.468, 0.0, -0.002, 0.058, 0.054),
        ],
        sides=8, zone="brass", phase_rad=math.pi / 8.0,
    )
    mb.add_vertical_loft(
        stations=[
            (0.908, 0.0, -0.006, 0.118, 0.088),
            (0.938, 0.0, -0.006, 0.118, 0.088),
        ],
        sides=8, zone="brass", phase_rad=math.pi / 8.0,
    )

    # 3. Neck dowel & Sculpted Angular Chalky-Bone Mannequin Head (y=1.46..1.815, inside all 6 helmets!)
    mb.add_vertical_loft(
        stations=[
            (1.455, 0.0, -0.002, 0.044, 0.044),
            (1.545, 0.0, -0.002, 0.046, 0.046),
        ],
        sides=6, zone="wood", phase_rad=math.pi / 6.0,
    )
    mb.add_vertical_loft(
        stations=[
            (1.540, 0.0, -0.010, 0.052, 0.062),  # Chin / jaw taper
            (1.615, 0.0, -0.006, 0.070, 0.080),  # Cheekbones
            (1.705, 0.0, -0.004, 0.074, 0.084),  # Brow / cranium max (< 0.088 tightest helmet!)
            (1.775, 0.0, +0.000, 0.062, 0.068),  # Upper skull bevel
            (1.815, 0.0, +0.002, 0.032, 0.036),  # Crown cap (< 1.855 tightest helmet!)
        ],
        sides=8, zone="bone", phase_rad=math.pi / 8.0,
    )
    # Subtle brass crown finial stud (dressmaker's top cap)
    mb.add_octa_joint((0.0, 1.822, 0.002), (0.018, 0.016, 0.018), zone="brass")

    # 4. Articulated Legs + Brass Hip/Knee/Ankle Joints + Sculpted Wooden Boots (strictly inside all 6 leg sets!)
    for s in (-1.0, 1.0):
        hip = (s * 0.100, 0.805, -0.004)
        knee = (s * 0.110, 0.455, -0.010)
        ankle = (s * 0.112, 0.105, -0.014)

        # Brass hip & knee joints
        mb.add_octa_joint(hip, (0.042, 0.042, 0.042), zone="brass")
        mb.add_octa_joint(knee, (0.038, 0.038, 0.038), zone="brass")

        # Faceted hexagonal ash-wood thigh & shin
        mb.add_limb_prism(hip, knee, (0.042, 0.044), (0.035, 0.036), sides=6, zone="wood")
        mb.add_limb_prism(knee, ankle, (0.034, 0.035), (0.028, 0.030), sides=6, zone="wood")

        # Angular wooden mannequin foot (y=0.000..0.095, z=-0.110..+0.038 -> strictly inside all 6 boots!)
        mb.add_box((s * 0.112, 0.045, -0.036), (0.032, 0.045, 0.068), zone="wood")

    # 5. Articulated Hanging Arms + Brass Shoulder/Elbow/Wrist Joints + Sculpted Wooden Hands
    #    Follows exact armour sleeve centerline: shoulder (+-0.205, 1.38, 0) -> elbow (+-0.252, 1.07, -0.006)
    #    -> wrist (+-0.266, 0.815, -0.042) -> mitten hand (+-0.268, 0.725, -0.052)
    for s in (-1.0, 1.0):
        sh_in = (s * 0.156, 1.385, -0.004)
        sh = (s * 0.208, 1.375, -0.002)
        el = (s * 0.252, 1.070, -0.006)
        wr = (s * 0.266, 0.815, -0.042)
        hand_tip = (s * 0.268, 0.715, -0.056)

        # Brass shoulder connector dowel + ball joint
        mb.add_limb_prism(sh_in, sh, (0.026, 0.026), (0.028, 0.028), sides=5, zone="brass", fwd_hint=(0.0, 1.0, 0.0))
        mb.add_octa_joint(sh, (0.036, 0.036, 0.036), zone="brass")
        mb.add_octa_joint(el, (0.031, 0.031, 0.031), zone="brass")
        mb.add_octa_joint(wr, (0.024, 0.024, 0.024), zone="brass")

        # Faceted hexagonal ash-wood upper arm & forearm
        mb.add_limb_prism(sh, el, (0.032, 0.032), (0.027, 0.027), sides=6, zone="wood")
        mb.add_limb_prism(el, wr, (0.026, 0.026), (0.021, 0.021), sides=6, zone="wood")

        # Sculpted angular wooden mitten hand peeking cleanly below all 6 armour cuffs
        mb.add_limb_prism(wr, hand_tip, (0.018, 0.026), (0.012, 0.018), sides=5, zone="bone")

    return mb.finalize_scaled(DOLL_SCALE)


def _compute_flat_normals(pos_md3: np.ndarray) -> np.ndarray:
    p3 = pos_md3.reshape(-1, 3, 3)
    fn = np.cross(p3[:, 1] - p3[:, 0], p3[:, 2] - p3[:, 0])
    lens = np.linalg.norm(fn, axis=1, keepdims=True)
    safe = np.where(lens > 1e-10, lens, 1.0)
    fn = np.where(lens > 1e-10, fn / safe, np.array([0.0, 0.0, 1.0]))
    return np.repeat(fn, 3, axis=0).astype(np.float32)


def main() -> None:
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)

    models_dir = THIS_DIR / "models"
    skins_dir = THIS_DIR / "skins"
    models_dir.mkdir(parents=True, exist_ok=True)
    skins_dir.mkdir(parents=True, exist_ok=True)

    skin_rel = "skins/paper_doll.tga"
    skin_path = THIS_DIR / skin_rel
    paint_paper_doll_tga(skin_path, size=256)

    v_eng, uv = build_paper_doll_geometry()
    v_md3 = engine_to_md3(v_eng)
    n_md3 = _compute_flat_normals(v_md3)
    n_v = len(v_md3)
    n_t = n_v // 3
    assert n_t <= MAX_TRIS, f"paper_doll has {n_t} tris > {MAX_TRIS}"
    tris = np.arange(n_v, dtype=np.int32).reshape(n_t, 3)

    ident = np.eye(3, dtype=np.float64)
    tags = []
    native_sockets_m: dict[str, list[float]] = {}
    md3_sockets_m: dict[str, list[float]] = {}
    for tname, h_eng in SLOT_ANCHORS_HUMAN_ENG.items():
        p_eng = np.asarray(h_eng, dtype=np.float64) * DOLL_SCALE
        p_md3 = engine_to_md3(p_eng)
        tags.append((tname, [(p_md3, ident)]))
        native_sockets_m[tname] = [round(float(x), 5) for x in p_eng]
        md3_sockets_m[tname] = [round(float(x), 5) for x in p_md3]

    md3_path = models_dir / "paper_doll.md3"
    info = write_md3(
        md3_path,
        surfaces=[("paper_doll", skin_rel, uv.astype(np.float32), tris, [(v_md3.astype(np.float32), n_md3)])],
        tags=tags,
        num_frames=1,
        frame_names=["rest"],
        auto_split=False,
    )

    # Strict readback validation
    doc = read_md3(md3_path, frame=0)
    assert doc["num_frames"] == 1 and doc["num_surfaces"] == 1
    s0 = doc["surfaces"][0]
    pts_md3 = s0["points_m"]
    pts_eng = md3_to_engine(pts_md3)
    assert np.isfinite(pts_md3).all() and np.isfinite(s0["normals"]).all() and np.isfinite(s0["uv"]).all()
    for req_tag in SLOT_ANCHORS_HUMAN_ENG:
        assert req_tag in doc["tags"], f"Missing tag {req_tag}"
        got_eng = md3_to_engine(doc["tags"][req_tag][0])
        exp_eng = np.asarray(SLOT_ANCHORS_HUMAN_ENG[req_tag]) * DOLL_SCALE
        assert float(np.linalg.norm(got_eng - exp_eng)) < 0.0008, f"Tag {req_tag} drift"

    lo_e, hi_e = pts_eng.min(axis=0), pts_eng.max(axis=0)
    b_eng = {
        "min": [round(float(x), 4) for x in lo_e],
        "max": [round(float(x), 4) for x in hi_e],
        "size": [round(float(hi_e[i] - lo_e[i]), 4) for i in range(3)],
    }

    sha = hashlib.sha256(md3_path.read_bytes()).hexdigest()
    entry = {
        "id": "paper_doll",
        "name": "Articulated Infirmary Dressmaker's Mannequin",
        "title": "Articulated Infirmary Dressmaker's Mannequin",
        "category": "backpack",
        "style": "saturn_psx_angular",
        "model": "models/paper_doll.md3",
        "skin": skin_rel,
        "tex_size": 256,
        "frames": 1,
        "fps": 15,
        "clips": {"rest": {"start": 0, "count": 1}},
        "tags": list(SLOT_ANCHORS_HUMAN_ENG.keys()),
        "armour_scale": DOLL_SCALE,
        "native_axes": "+X right, +Y up, -Z forward (matches worn PSX armour origin at feet)",
        "native_sockets_m": native_sockets_m,
        "sockets_m": md3_sockets_m,
        "native_bounds_m": b_eng,
        "surfaces": info["surfaces"],
        "triangles": info["triangles"],
        "tris": info["triangles"],
        "vertices": info["vertices"],
        "bounds_rest_m": info["bounds_rest_m"],
        "bounds_all_m": info["bounds_all_m"],
        "byte_size": info["byte_size"],
        "md3_sha256": sha,
    }

    # Register/update cleanly inside prototypes/psx_backpack_pickups/manifest.json
    manifest_path = THIS_DIR / "manifest.json"
    manifest = json.loads(manifest_path.read_text())
    entries = [e for e in manifest["entries"] if e.get("id") != "paper_doll"]
    # Insert right after grimoire in the backpack group
    insert_idx = 0
    for idx, e in enumerate(entries):
        if e.get("category") == "backpack":
            insert_idx = idx + 1
    entries.insert(insert_idx, entry)
    manifest["entries"] = entries
    counts = {
        name: sum(e.get("category") == name for e in entries)
        for name in ("backpack", "pickup", "casket", "round")
    }
    counts.update(
        total=len(entries),
        unique_skins=len({e["skin"] for e in entries}),
        unique_md3_sha256=len({e["md3_sha256"] for e in entries}),
    )
    manifest["counts"] = counts
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n")

    print(
        f"BUILT paper_doll.md3: {info['triangles']} tris, {info['vertices']} verts, "
        f"native_bounds={b_eng['min']}..{b_eng['max']} (size {b_eng['size']}), sha256={sha[:12]}"
    )
    for k, v in native_sockets_m.items():
        print(f"  {k:16s} native={v}  md3={md3_sockets_m[k]}")


if __name__ == "__main__":
    main()
