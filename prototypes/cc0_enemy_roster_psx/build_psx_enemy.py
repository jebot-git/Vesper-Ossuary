#!/usr/bin/env python3
"""Sega Saturn / PSX angular low-poly multi-frame MD3 enemy builder (Blender 5.4).

Strictly angular, faceted, flat-planar geometry — ZERO spheres, ZERO icospheres,
ZERO smooth cones (>4 sides), and ZERO round tubes/capsules. Every polygon facet
uses split hard-edge per-face flat normals for authentic Saturn / PSX shading
(Silent Hill 1, Baroque, Panzer Dragoon Saga, Nightmare Creatures).

Usage:
    blender -b --factory-startup --python-exit-code 1 \
        -P prototypes/cc0_enemy_roster_psx/build_psx_enemy.py -- \
        --recipe path/to/recipe.json --out-dir prototypes/cc0_enemy_roster_psx

    blender -b --factory-startup --python-exit-code 1 \
        -P prototypes/cc0_enemy_roster_psx/build_psx_enemy.py -- \
        --roster prototypes/cc0_enemy_roster/roster.json --batch 1 \
        --out-dir prototypes/cc0_enemy_roster_psx --merge-manifest
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import re
import sys
from pathlib import Path
from typing import Any

import bmesh
import bpy
import numpy as np

THIS_DIR = Path(__file__).resolve().parent
SMOOTH_DIR = THIS_DIR.parent / "cc0_enemy_roster"
for _p in (str(THIS_DIR), str(SMOOTH_DIR)):
    if _p not in sys.path:
        sys.path.insert(0, _p)

from md3_writer import validate_md3, write_md3  # noqa: E402
from psx_painter import (  # noqa: E402
    ATLAS_ZONES,
    author_psx_atlas,
    grade_psx_source_texture,
    save_hashed_tga,
)

NUM_FRAMES = 64
FPS = 15
CLIPS = {
    "rest": {"start": 0, "count": 1},
    "idle": {"start": 1, "count": 12},
    "tell_strike": {"start": 13, "count": 12},
    "stagger": {"start": 25, "count": 11},
    "injured": {"start": 36, "count": 12},
    "gibbing": {"start": 48, "count": 12},
    "corpse": {"start": 60, "count": 4},
}
ATTACK_PEAK_FRAME = 20
PSX_MAX_TRIS_HARD = 1200

FRAME_NAMES = (
    ["rest"]
    + [f"idle_{i:02d}" for i in range(1, 13)]
    + [f"tell_{i:02d}" for i in range(1, 7)]
    + [f"strike_{i:02d}" for i in range(1, 7)]
    + [f"stagger_{i:02d}" for i in range(1, 12)]
    + [f"injured_{i:02d}" for i in range(1, 13)]
    + [f"gibbing_{i:02d}" for i in range(1, 13)]
    + [f"corpse_{i:02d}" for i in range(1, 5)]
)


# ---------------------------------------------------------------------------
# Math, Envelopes & Flat-Facet Normal Splitting
# ---------------------------------------------------------------------------

def _smoothstep(t: float) -> float:
    t = max(0.0, min(1.0, float(t)))
    return t * t * (3.0 - 2.0 * t)


def frame_weights(f: int) -> dict[str, float]:
    """Canonical 64-frame animation channel weights (15 fps).

    Frames 0..35 are bit-for-bit identical to the legacy 36-frame layout:
      0      : rest
      1..12  : idle
      13..24 : tell_strike (peak f20)
      25..35 : stagger
      36..47 : injured (wounded limp/hunch/tremor loop)
      48..59 : gibbing (angular dismemberment & collapse burst)
      60..63 : corpse (settled collapsed corpse + scattered gibs on z=0)
    """
    base = {
        "idle_s": 0.0,
        "idle_c": 0.0,
        "tell": 0.0,
        "strike": 0.0,
        "stagger": 0.0,
        "injured": 0.0,
        "injured_s": 0.0,
        "injured_c": 0.0,
        "injured_limp": 0.0,
        "injured_stride": 0.0,
        "injured_tremble": 0.0,
        "injured_slash": 0.0,
        "injured_twitch": 0.0,
        "gib_t": 0.0,
        "corpse": 0.0,
    }
    if f == 0:
        return base
    if 1 <= f <= 12:
        phase = (f - 1) / 12.0 * 2.0 * math.pi
        base["idle_s"] = math.sin(phase)
        base["idle_c"] = 0.5 - 0.5 * math.cos(phase)
        return base
    if 13 <= f <= 24:
        if f <= 18:
            base["tell"] = _smoothstep((f - 12) / 6.0)
        elif f == 19:
            base["tell"] = 0.35
            base["strike"] = 0.65
        elif f == 20:
            base["strike"] = 1.0
        elif f == 21:
            base["strike"] = 0.78
        else:
            rec = _smoothstep((24 - f) / 3.0)
            base["strike"] = 0.55 * rec
        return base
    if 25 <= f <= 35:
        if f <= 28:
            st = _smoothstep((f - 24) / 4.0)
        elif f <= 30:
            st = 1.0 - 0.12 * (f - 28)
        else:
            st = 0.76 * _smoothstep((35 - f) / 5.0)
        base["stagger"] = st
        return base
    if 36 <= f <= 47:
        phase = (f - 36) / 12.0 * 2.0 * math.pi
        base["injured"] = 1.0
        base["injured_s"] = math.sin(phase)
        base["injured_c"] = 0.5 - 0.5 * math.cos(phase)
        # Asymmetric wounded limp drop: sharp dip on crippled step, labored recovery
        base["injured_limp"] = max(0.0, math.sin(phase - 0.35)) ** 1.5
        # Asymmetric dragging stride
        base["injured_stride"] = math.sin(phase) + 0.38 * math.sin(2.0 * phase)
        # Jagged high-frequency wounded tremor
        base["injured_tremble"] = 0.72 * math.sin(phase * 3.0 + 0.4) + 0.28 * math.cos(phase * 5.0 - 0.3)
        # Erratic wounded weapon swing / desperate threat lunge
        base["injured_slash"] = math.sin(phase - 1.05) ** 3
        # Sharp periodic neck spasm / head twitch
        base["injured_twitch"] = math.sin(phase * 2.0 + 0.7) * abs(math.sin(phase * 3.0))
        return base
    if 48 <= f <= 59:
        base["gib_t"] = (f - 48) / 11.0
        return base
    # 60..63: corpse (fully settled flat & scattered on z=0)
    base["gib_t"] = 1.0
    base["corpse"] = 1.0
    return base


def _rot_matrix_xyz(deg: tuple[float, float, float]) -> np.ndarray:
    rx, ry, rz = [math.radians(float(a)) for a in deg]
    cx, sx = math.cos(rx), math.sin(rx)
    cy, sy = math.cos(ry), math.sin(ry)
    cz, sz = math.cos(rz), math.sin(rz)
    mx = np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]], dtype=np.float64)
    my = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]], dtype=np.float64)
    mz = np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]], dtype=np.float64)
    return mz @ my @ mx


def _stable_seed(text: str) -> int:
    return int(hashlib.sha256(text.encode("utf-8")).hexdigest()[:8], 16)


def _clear_scene() -> None:
    bpy.ops.wm.read_factory_settings(use_empty=True)


def _compute_flat_normals_unrolled(pos: np.ndarray) -> np.ndarray:
    """Compute exact per-triangle flat normals for an unrolled (3*T, 3) vertex buffer."""
    p = pos.reshape(-1, 3, 3).astype(np.float64)
    fn = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
    lens = np.linalg.norm(fn, axis=1, keepdims=True)
    safe = np.where(lens > 1e-10, lens, 1.0)
    fn = np.where(lens > 1e-10, fn / safe, np.array([0.0, 0.0, 1.0]))
    return np.repeat(fn, 3, axis=0).astype(np.float32)


def _resolve_finishes(recipe: dict[str, Any]) -> tuple[str, str, str, str, dict[str, Any]]:
    mat = recipe.get("materials") or {}
    pal = recipe.get("palette") or {}
    if isinstance(pal, list):
        pal_dict: dict[str, Any] = {}
        for k, v in zip(("primary", "secondary", "bone", "accent"), pal):
            pal_dict[k] = v
        pal = pal_dict
    primary = str(mat.get("primary") or recipe.get("primary_finish") or "necrotic_skin")
    secondary = str(mat.get("secondary") or recipe.get("secondary_finish") or "butcher_apron")
    bone = str(mat.get("bone") or mat.get("bone_horn") or recipe.get("bone_finish") or "bone_ivory")
    accent = str(mat.get("accent") or mat.get("weak_accent") or recipe.get("accent_finish") or "blood_maw")
    return primary, secondary, bone, accent, pal


def _map_uv_to_zone(uv: np.ndarray, zone: str) -> np.ndarray:
    u0, u1, v0, v1 = ATLAS_ZONES.get(zone, ATLAS_ZONES["primary"])
    out = np.empty_like(uv, dtype=np.float32)
    out[:, 0] = u0 + np.clip(uv[:, 0], 0.0, 1.0) * (u1 - u0)
    out[:, 1] = v0 + np.clip(uv[:, 1], 0.0, 1.0) * (v1 - v0)
    return out


# ---------------------------------------------------------------------------
# Pure Angular Polyhedron Geometry Helpers (ZERO spheres / ZERO cylinders!)
# ---------------------------------------------------------------------------

def _box_project_uvs(verts: np.ndarray, tris: np.ndarray, zone: str) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    """Unroll indexed mesh into crisp per-triangle flat vertices with clean box-projected zone UVs."""
    lo = verts.min(axis=0)
    span = np.maximum(verts.max(axis=0) - lo, 1e-4)
    n_t = len(tris)
    v_out = np.empty((n_t * 3, 3), dtype=np.float64)
    uv_out = np.empty((n_t * 3, 2), dtype=np.float32)
    t_out = np.arange(n_t * 3, dtype=np.int32).reshape(n_t, 3)

    for ti in range(n_t):
        i0, i1, i2 = int(tris[ti, 0]), int(tris[ti, 1]), int(tris[ti, 2])
        p0, p1, p2 = verts[i0], verts[i1], verts[i2]
        v_out[ti * 3 + 0] = p0
        v_out[ti * 3 + 1] = p1
        v_out[ti * 3 + 2] = p2
        fn = np.cross(p1 - p0, p2 - p0)
        an = np.abs(fn)
        for k, p in enumerate((p0, p1, p2)):
            nx = (p[0] - lo[0]) / span[0]
            ny = (p[1] - lo[1]) / span[1]
            nz = (p[2] - lo[2]) / span[2]
            if an[2] >= an[0] and an[2] >= an[1]:
                u, v = nx, ny
            elif an[0] >= an[1]:
                u, v = ny, 1.0 - nz
            else:
                u, v = nx, 1.0 - nz
            uv_out[ti * 3 + k] = (float(u), float(v))

    return v_out, _map_uv_to_zone(uv_out, zone), t_out


def _ensure_outward_winding(verts: np.ndarray, tris: np.ndarray) -> np.ndarray:
    """Verify closed polyhedron signed volume is positive (CCW outward); flip if negative."""
    v0 = verts[tris[:, 0]]
    v1 = verts[tris[:, 1]]
    v2 = verts[tris[:, 2]]
    vol6 = float(np.sum(np.einsum("ij,ij->i", v0, np.cross(v1, v2))))
    if vol6 < 0.0:
        return tris[:, [0, 2, 1]].copy()
    return tris


def _build_loft_rings(
    rings: list[np.ndarray],
    cap_start: bool = True,
    cap_end: bool = True,
    tip_start: np.ndarray | None = None,
    tip_end: np.ndarray | None = None,
) -> tuple[np.ndarray, np.ndarray]:
    """Loft a sequence of equal-count angular polygon rings (3, 4, or 6 verts per ring) into crisp quads/tris."""
    n_r = len(rings)
    sides = len(rings[0])
    v_list: list[np.ndarray] = [r.astype(np.float64) for r in rings]
    tris: list[tuple[int, int, int]] = []

    for ri in range(n_r - 1):
        b0 = ri * sides
        b1 = (ri + 1) * sides
        for si in range(sides):
            sn = (si + 1) % sides
            tris.append((b0 + si, b0 + sn, b1 + sn))
            tris.append((b0 + si, b1 + sn, b1 + si))

    total_ring_v = n_r * sides
    extra_verts: list[np.ndarray] = []

    if tip_start is not None:
        c_idx = total_ring_v + len(extra_verts)
        extra_verts.append(np.asarray(tip_start, dtype=np.float64).reshape(1, 3))
        for si in range(sides):
            sn = (si + 1) % sides
            tris.append((c_idx, sn, si))
    elif cap_start:
        for si in range(1, sides - 1):
            tris.append((0, si + 1, si))

    if tip_end is not None:
        c_idx = total_ring_v + len(extra_verts)
        extra_verts.append(np.asarray(tip_end, dtype=np.float64).reshape(1, 3))
        b = (n_r - 1) * sides
        for si in range(sides):
            sn = (si + 1) % sides
            tris.append((b + si, b + sn, c_idx))
    elif cap_end:
        b = (n_r - 1) * sides
        for si in range(1, sides - 1):
            tris.append((b, b + si, b + si + 1))

    all_v = np.vstack(v_list + extra_verts)
    tri_arr = _ensure_outward_winding(all_v, np.array(tris, dtype=np.int32))
    return all_v, tri_arr


def _ring_quad(cx: float, cy: float, cz: float, rx: float, ry: float, keel_x: float = 0.0) -> np.ndarray:
    """4-vertex angular trapezoid/box ring around (cx, cy, cz) in XY plane."""
    return np.array(
        [
            [cx + rx + keel_x, cy - ry * 0.85, cz],
            [cx + rx + keel_x, cy + ry * 0.85, cz],
            [cx - rx, cy + ry, cz],
            [cx - rx, cy - ry, cz],
        ],
        dtype=np.float64,
    )


def _ring_diamond(cx: float, cy: float, cz: float, rx: float, ry: float) -> np.ndarray:
    """4-vertex sharp diamond cross-section ring in XY plane."""
    return np.array(
        [
            [cx + rx, cy, cz],
            [cx, cy + ry, cz],
            [cx - rx, cy, cz],
            [cx, cy - ry, cz],
        ],
        dtype=np.float64,
    )


def _ring_hex_coffin(cx: float, cy: float, cz: float, rx: float, ry: float, keel_front: float = 1.15) -> np.ndarray:
    """6-vertex angular coffin/keel cross-section ring (sharp front sternum & rear spine ridge)."""
    return np.array(
        [
            [cx + rx * keel_front, cy, cz],
            [cx + rx * 0.45, cy + ry, cz],
            [cx - rx * 0.55, cy + ry * 0.85, cz],
            [cx - rx * 1.10, cy, cz],
            [cx - rx * 0.55, cy - ry * 0.85, cz],
            [cx + rx * 0.45, cy - ry, cz],
        ],
        dtype=np.float64,
    )


def _polyline_prism(
    points: list[list[float]],
    radii: list[float],
    sides: int = 4,
    aspect_y: float = 1.0,
    cap_tip: bool = True,
) -> tuple[np.ndarray, np.ndarray]:
    """Sweep a strictly 3-sided (triangle) or 4-sided (diamond) angular prism along a 3D polyline."""
    sides = 3 if int(sides) <= 3 else 4
    pts = np.asarray(points, dtype=np.float64)
    if len(pts) < 2:
        pts = np.array([[0.0, 0.0, 0.0], [0.0, 0.0, -0.3]], dtype=np.float64)
    rads = [float(r) for r in radii]
    if len(rads) < len(pts):
        rads = rads + [rads[-1]] * (len(pts) - len(rads))

    # Build orthonormal frames along polyline
    rings: list[np.ndarray] = []
    # Base cross-section angles (diamond for 4-sided, sharp keel for 3-sided)
    if sides == 3:
        ang = np.array([0.0, 2.0 * math.pi / 3.0, 4.0 * math.pi / 3.0], dtype=np.float64)
    else:
        ang = np.array([0.0, 0.5 * math.pi, math.pi, 1.5 * math.pi], dtype=np.float64)

    prev_n = None
    for i in range(len(pts)):
        if i == 0:
            t = pts[1] - pts[0]
        elif i == len(pts) - 1:
            t = pts[-1] - pts[-2]
        else:
            t = pts[i + 1] - pts[i - 1]
        t_len = float(np.linalg.norm(t))
        t = t / t_len if t_len > 1e-8 else np.array([0.0, 0.0, 1.0])

        if prev_n is None:
            ref = np.array([1.0, 0.0, 0.0]) if abs(t[0]) < 0.85 else np.array([0.0, 1.0, 0.0])
            n1 = np.cross(t, ref)
            n1 /= max(float(np.linalg.norm(n1)), 1e-8)
        else:
            n1 = prev_n - t * float(np.dot(prev_n, t))
            n1_len = float(np.linalg.norm(n1))
            if n1_len < 1e-6:
                ref = np.array([0.0, 0.0, 1.0]) if abs(t[2]) < 0.85 else np.array([1.0, 0.0, 0.0])
                n1 = np.cross(t, ref)
                n1_len = max(float(np.linalg.norm(n1)), 1e-8)
            n1 /= n1_len
        n2 = np.cross(t, n1)
        prev_n = n1

        r = max(0.006, rads[i])
        ring = np.empty((sides, 3), dtype=np.float64)
        for si in range(sides):
            ring[si] = pts[i] + n1 * (math.cos(ang[si]) * r) + n2 * (math.sin(ang[si]) * r * aspect_y)
        rings.append(ring)

    tip_end = None
    if cap_tip and len(pts) >= 2:
        t_last = pts[-1] - pts[-2]
        t_last_len = float(np.linalg.norm(t_last))
        if t_last_len > 1e-6:
            tip_end = pts[-1] + (t_last / t_last_len) * (rads[-1] * 1.15)
    return _build_loft_rings(rings, cap_start=True, cap_end=(tip_end is None), tip_end=tip_end)


def _merge_submeshes(parts: list[tuple[np.ndarray, np.ndarray]]) -> tuple[np.ndarray, np.ndarray]:
    v_chunks, t_chunks = [], []
    off = 0
    for v, t in parts:
        v_chunks.append(v)
        t_chunks.append(t + off)
        off += len(v)
    return np.vstack(v_chunks), np.vstack(t_chunks)


# ---------------------------------------------------------------------------
# Angular Saturn / PSX Primitive Library
# ---------------------------------------------------------------------------

def build_angular_primitive(part: dict[str, Any]) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    """Construct one angular flat-faceted Saturn/PSX part in local coordinates.

    Returns (verts_unrolled, uv_unrolled, tris_unrolled).
    """
    kind = str(part.get("type", "wedge_torso")).lower()
    zone = str(part.get("zone", "primary"))
    sz = part.get("size") or [0.22, 0.24, 0.42]

    if kind == "wedge_torso":
        # Chiseled 4-sided tapered coffin-chest with sharp sternum keel
        tw = float(part.get("top_w", sz[1] * 1.15)) * 0.5
        td = float(part.get("top_d", sz[0] * 1.05)) * 0.5
        bw = float(part.get("bot_w", sz[1] * 0.62)) * 0.5
        bd = float(part.get("bot_d", sz[0] * 0.68)) * 0.5
        h = float(part.get("h", sz[2]))
        hunch = float(part.get("hunch", 0.04))
        keel = float(part.get("keel", 0.03))
        rings = [
            _ring_quad(0.0, 0.0, -0.5 * h, bd, bw, keel_x=keel * 0.4),
            _ring_quad(hunch * 0.5, 0.0, 0.08 * h, td * 1.08, tw * 1.05, keel_x=keel),
            _ring_quad(hunch, 0.0, 0.5 * h, td * 0.78, tw * 0.85, keel_x=keel * 0.6),
        ]
        verts, tris = _build_loft_rings(rings, cap_start=True, cap_end=True)

    elif kind == "trapezoid_chest":
        # Broad-shouldered angular trapezoid chest with sharp clavicle ridge
        rx, ry, h = float(sz[0]) * 0.5, float(sz[1]) * 0.5, float(sz[2])
        rings = [
            _ring_quad(-0.02 * rx, 0.0, -0.5 * h, rx * 0.62, ry * 0.55, keel_x=0.01),
            _ring_quad(0.05 * rx, 0.0, 0.18 * h, rx * 1.05, ry * 1.12, keel_x=rx * 0.22),
            _ring_quad(0.02 * rx, 0.0, 0.50 * h, rx * 0.72, ry * 0.90, keel_x=rx * 0.08),
        ]
        verts, tris = _build_loft_rings(rings, cap_start=True, cap_end=True)

    elif kind == "coffin_hunch":
        # 6-sided angular coffin-prism hunchback with sharp dorsal spine keel
        rx, ry, h = float(sz[0]) * 0.5, float(sz[1]) * 0.5, float(sz[2])
        hunch = float(part.get("hunch", 0.06))
        rings = [
            _ring_hex_coffin(0.0, 0.0, -0.5 * h, rx * 0.65, ry * 0.62, keel_front=1.1),
            _ring_hex_coffin(hunch * 0.5, 0.0, 0.12 * h, rx * 1.08, ry * 1.05, keel_front=1.22),
            _ring_hex_coffin(hunch, 0.0, 0.50 * h, rx * 0.68, ry * 0.72, keel_front=1.05),
        ]
        verts, tris = _build_loft_rings(rings, cap_start=True, cap_end=True)

    elif kind == "slab_ribcage":
        # Angular core sternum slab + jagged protruding angular rib fins
        rx, ry, h = float(sz[0]) * 0.5, float(sz[1]) * 0.5, float(sz[2])
        n_ribs = max(2, min(4, int(part.get("ribs", 3))))
        sub: list[tuple[np.ndarray, np.ndarray]] = []
        # Central angular keel spine-slab
        core_rings = [
            _ring_diamond(-rx * 0.25, 0.0, -0.5 * h, rx * 0.55, ry * 0.55),
            _ring_diamond(-rx * 0.15, 0.0, 0.15 * h, rx * 0.80, ry * 0.80),
            _ring_diamond(-rx * 0.20, 0.0, 0.50 * h, rx * 0.58, ry * 0.65),
        ]
        sub.append(_build_loft_rings(core_rings, cap_start=True, cap_end=True))
        # Protruding angular rib blades on left/right
        for ri in range(n_ribs):
            fz = -0.32 * h + (0.64 * h) * (ri / max(n_ribs - 1, 1))
            for sgn in (-1.0, 1.0):
                pts = [
                    [-rx * 0.25, sgn * ry * 0.35, fz + 0.02 * h],
                    [rx * 0.45, sgn * ry * 1.15, fz],
                    [rx * 0.95, sgn * ry * 0.42, fz - 0.03 * h],
                ]
                sub.append(_polyline_prism(pts, [ry * 0.16, ry * 0.14, ry * 0.07], sides=3, cap_tip=True))
        verts, tris = _merge_submeshes(sub)

    elif kind == "faceted_gut":
        # Heavy angular diamond-section belly prism (2-tier sharp faceted diamond — NEVER a sphere!)
        rx, ry, h = float(sz[0]) * 0.5, float(sz[1]) * 0.5, float(sz[2])
        rings = [
            _ring_diamond(0.0, 0.0, -0.50 * h, rx * 0.48, ry * 0.52),
            _ring_diamond(rx * 0.18, 0.0, -0.10 * h, rx * 1.10, ry * 1.08),
            _ring_diamond(rx * 0.06, 0.0, 0.50 * h, rx * 0.68, ry * 0.72),
        ]
        verts, tris = _build_loft_rings(rings, cap_start=True, cap_end=True)

    elif kind == "box_chassis":
        # Angular riveted mecha/construct trapezoid box with angled visor brow
        rx, ry, h = float(sz[0]) * 0.5, float(sz[1]) * 0.5, float(sz[2])
        rings = [
            _ring_quad(0.0, 0.0, -0.50 * h, rx * 0.75, ry * 0.80, keel_x=0.0),
            _ring_quad(0.04 * rx, 0.0, 0.22 * h, rx * 1.05, ry * 1.05, keel_x=0.14 * rx),
            _ring_quad(-0.02 * rx, 0.0, 0.50 * h, rx * 0.82, ry * 0.88, keel_x=0.04 * rx),
        ]
        verts, tris = _build_loft_rings(rings, cap_start=True, cap_end=True)

    elif kind == "faceted_carapace":
        # Gabled angular beetle/arachnid carapace shell (6-sided roof-ridge slab, zero domes!)
        rx, ry, h = float(sz[0]) * 0.5, float(sz[1]) * 0.5, float(sz[2])
        rings = [
            _ring_hex_coffin(0.0, 0.0, -0.35 * h, rx * 0.96, ry * 0.96, keel_front=1.18),
            _ring_hex_coffin(-0.04 * rx, 0.0, 0.22 * h, rx * 0.88, ry * 0.82, keel_front=1.15),
            _ring_hex_coffin(-0.08 * rx, 0.0, 0.55 * h, rx * 0.42, ry * 0.30, keel_front=1.10),
        ]
        verts, tris = _build_loft_rings(rings, cap_start=True, cap_end=True)

    elif kind == "angular_head":
        # Chiseled 4-sided coffin-skull / helmet with sharp brow ridge & pointed chin
        rx, ry, h = float(sz[0]) * 0.5, float(sz[1]) * 0.5, float(sz[2])
        rings = [
            _ring_diamond(rx * 0.15, 0.0, -0.50 * h, rx * 0.55, ry * 0.52),
            _ring_quad(rx * 0.08, 0.0, 0.05 * h, rx * 1.02, ry * 0.96, keel_x=rx * 0.22),
            _ring_quad(-rx * 0.04, 0.0, 0.50 * h, rx * 0.80, ry * 0.78, keel_x=rx * 0.10),
        ]
        verts, tris = _build_loft_rings(rings, cap_start=True, cap_end=True)

    elif kind == "chisel_skull":
        # Gaunt faceted skull with sharp cheek planes, overhanging brow, and V-tapered jaw
        rx, ry, h = float(sz[0]) * 0.5, float(sz[1]) * 0.5, float(sz[2])
        rings = [
            _ring_diamond(rx * 0.28, 0.0, -0.50 * h, rx * 0.48, ry * 0.40),
            _ring_hex_coffin(rx * 0.10, 0.0, -0.05 * h, rx * 0.88, ry * 0.92, keel_front=1.28),
            _ring_hex_coffin(rx * 0.02, 0.0, 0.28 * h, rx * 1.05, ry * 0.96, keel_front=1.22),
            _ring_diamond(-rx * 0.10, 0.0, 0.55 * h, rx * 0.62, ry * 0.58),
        ]
        verts, tris = _build_loft_rings(rings, cap_start=True, cap_end=True)

    elif kind in ("wedge_jaw_upper", "wedge_jaw_lower"):
        # Sharp V-shaped upper snout or lower mandible wedge + optional triangular saw-teeth
        length = float(part.get("length", sz[0]))
        width = float(part.get("width", sz[1])) * 0.5
        thick = float(part.get("thick", sz[2])) * 0.5
        is_lower = (kind == "wedge_jaw_lower")
        sgn_z = -1.0 if is_lower else 1.0
        # Loft along +X from base (0) to sharp snout tip (length)
        r0 = np.array(
            [
                [0.0, -width, -thick],
                [0.0, width, -thick],
                [0.0, width * 0.72, thick],
                [0.0, -width * 0.72, thick],
            ],
            dtype=np.float64,
        )
        r1 = np.array(
            [
                [length * 0.65, -width * 0.62, -thick * 0.70],
                [length * 0.65, width * 0.62, -thick * 0.70],
                [length * 0.65, width * 0.40, thick * 0.70],
                [length * 0.65, -width * 0.40, thick * 0.70],
            ],
            dtype=np.float64,
        )
        tip = np.array([length, 0.0, -sgn_z * thick * 0.15], dtype=np.float64)
        sub = [_build_loft_rings([r0, r1], cap_start=True, cap_end=False, tip_end=tip)]

        n_teeth = int(part.get("teeth", 0))
        if n_teeth > 0:
            n_teeth = min(n_teeth, 5)
            tooth_h = float(part.get("tooth_len", thick * 1.45))
            for ti in range(n_teeth):
                frac = 0.25 + 0.62 * (ti / max(n_teeth - 1, 1))
                tx = length * frac
                tw = width * (0.75 - 0.52 * frac)
                for sy in (-1.0, 1.0):
                    tb = np.array(
                        [
                            [tx - 0.022, sy * tw, -sgn_z * thick * 0.70],
                            [tx + 0.022, sy * tw, -sgn_z * thick * 0.70],
                            [tx, sy * (tw * 0.70), -sgn_z * thick * 0.70],
                        ],
                        dtype=np.float64,
                    )
                    ttip = np.array([tx + 0.012, sy * tw * 0.92, -sgn_z * (thick * 0.70 + tooth_h)], dtype=np.float64)
                    sub.append(_build_loft_rings([tb], cap_start=True, cap_end=False, tip_end=ttip))
        verts, tris = _merge_submeshes(sub)

    elif kind in ("diamond_eye", "crystal_lure"):
        # Sharp 4-sided bipyramid jewel/eye/crystal (8 tris!)
        rx, ry, rz = float(sz[0]) * 0.5, float(sz[1]) * 0.5, float(sz[2]) * 0.5
        mid = _ring_diamond(0.0, 0.0, 0.0, rx, ry)
        top_z = rz * (1.25 if kind == "crystal_lure" else 1.0)
        bot_z = -rz * (1.45 if kind == "crystal_lure" else 1.0)
        verts, tris = _build_loft_rings(
            [mid],
            cap_start=False,
            cap_end=False,
            tip_start=np.array([0.0, 0.0, bot_z]),
            tip_end=np.array([0.0, 0.0, top_z]),
        )

    elif kind == "prism_limb":
        pts = part.get("points") or [[0.0, 0.0, 0.0], [0.04, 0.0, -0.28], [0.08, 0.0, -0.56]]
        rads = part.get("radii") or [0.065, 0.048, 0.032]
        sides = 3 if int(part.get("sides", 4)) <= 3 else 4
        verts, tris = _polyline_prism(pts, rads, sides=sides, aspect_y=float(part.get("aspect_y", 0.92)), cap_tip=True)

    elif kind == "angular_spine":
        pts = part.get("points") or [[0.0, 0.0, 0.0], [-0.08, 0.0, 0.16], [0.02, 0.0, 0.34]]
        rads = part.get("radii") or [0.075, 0.060, 0.042]
        sub = [_polyline_prism(pts, rads, sides=3, aspect_y=0.85, cap_tip=True)]
        if part.get("fins", True):
            fin_h = float(part.get("fin_height", 0.07))
            for i in range(len(pts) - 1):
                p0 = np.asarray(pts[i], dtype=np.float64)
                p1 = np.asarray(pts[i + 1], dtype=np.float64)
                pm = 0.5 * (p0 + p1)
                fin_base = np.array(
                    [
                        [p0[0], -0.012, p0[2]],
                        [p1[0], 0.012, p1[2]],
                        [p0[0], 0.012, p0[2]],
                    ],
                    dtype=np.float64,
                )
                ftip = pm + np.array([-fin_h, 0.0, fin_h * 0.45])
                sub.append(_build_loft_rings([fin_base], cap_start=True, cap_end=False, tip_end=ftip))
        verts, tris = _merge_submeshes(sub)

    elif kind == "diamond_tail":
        pts = part.get("points") or [[0.0, 0.0, 0.0], [-0.24, 0.0, 0.06], [-0.46, 0.0, 0.18], [-0.62, 0.0, 0.32]]
        rads = part.get("radii") or [0.075, 0.055, 0.036, 0.016]
        verts, tris = _polyline_prism(pts, rads, sides=4, aspect_y=0.90, cap_tip=True)

    elif kind == "folded_worm":
        # Segmented angular 4-sided diamond accordion worm body (alternating wide/narrow rings!)
        pts = np.asarray(
            part.get("points")
            or [[-0.48, 0.0, 0.10], [-0.20, 0.0, 0.12], [0.05, 0.0, 0.24], [0.22, 0.0, 0.56], [0.34, 0.0, 0.88]],
            dtype=np.float64,
        )
        base_rads = list(part.get("radii") or [0.08, 0.13, 0.15, 0.13, 0.10])
        if len(base_rads) < len(pts):
            base_rads += [base_rads[-1]] * (len(pts) - len(base_rads))
        # Subdivide each segment with an angular pinched crease ring for crisp accordion armor
        acc_pts: list[list[float]] = []
        acc_rads: list[float] = []
        pinch = float(part.get("pinch", 0.74))
        for i in range(len(pts) - 1):
            acc_pts.append(pts[i].tolist())
            acc_rads.append(float(base_rads[i]))
            mid_p = 0.5 * (pts[i] + pts[i + 1])
            mid_r = 0.5 * (float(base_rads[i]) + float(base_rads[i + 1])) * pinch
            acc_pts.append(mid_p.tolist())
            acc_rads.append(mid_r)
        acc_pts.append(pts[-1].tolist())
        acc_rads.append(float(base_rads[-1]))
        verts, tris = _polyline_prism(acc_pts, acc_rads, sides=4, aspect_y=1.08, cap_tip=True)

    elif kind == "diamond_blade":
        # Sharp 4-sided diamond-section blade extending along +X (or custom dir)
        length = float(part.get("length", sz[0] if sz[0] > 0.1 else 0.72))
        width = float(part.get("width", sz[2] if len(sz) > 2 else 0.10)) * 0.5
        thick = float(part.get("thick", 0.024)) * 0.5
        r0 = np.array(
            [[0.0, 0.0, -width * 0.8], [0.0, thick, 0.0], [0.0, 0.0, width * 0.8], [0.0, -thick, 0.0]],
            dtype=np.float64,
        )
        r1 = np.array(
            [
                [length * 0.62, 0.0, -width * 1.15],
                [length * 0.62, thick * 0.85, 0.0],
                [length * 0.62, 0.0, width * 1.15],
                [length * 0.62, -thick * 0.85, 0.0],
            ],
            dtype=np.float64,
        )
        tip = np.array([length, 0.0, 0.0], dtype=np.float64)
        verts, tris = _build_loft_rings([r0, r1], cap_start=True, cap_end=False, tip_end=tip)

    elif kind == "flat_cleaver":
        # Chunky chiseled butcher cleaver / bone axe with beveled edge along -Z
        length = float(part.get("length", 0.68))
        depth = float(part.get("depth", 0.22))
        thick = float(part.get("thick", 0.026)) * 0.5
        r0 = np.array(
            [
                [0.0, -thick, depth * 0.35],
                [0.0, thick, depth * 0.35],
                [0.0, thick * 0.35, -depth * 0.55],
                [0.0, -thick * 0.35, -depth * 0.55],
            ],
            dtype=np.float64,
        )
        r1 = np.array(
            [
                [length * 0.78, -thick, depth * 0.45],
                [length * 0.78, thick, depth * 0.45],
                [length * 0.78, thick * 0.20, -depth * 0.78],
                [length * 0.78, -thick * 0.20, -depth * 0.78],
            ],
            dtype=np.float64,
        )
        r2 = np.array(
            [
                [length, -thick * 0.35, depth * 0.28],
                [length, thick * 0.35, depth * 0.28],
                [length * 0.94, 0.0, -depth * 0.68],
                [length * 0.94, 0.0, -depth * 0.68],
            ],
            dtype=np.float64,
        )
        verts, tris = _build_loft_rings([r0, r1, r2], cap_start=True, cap_end=True)

    elif kind == "angular_scythe":
        # 3-segment angular crescent scythe blade
        length = float(part.get("length", 0.85))
        pts = [
            [0.0, 0.0, 0.0],
            [length * 0.38, 0.0, length * 0.14],
            [length * 0.76, 0.0, -length * 0.08],
            [length, 0.0, -length * 0.42],
        ]
        rads = [0.055, 0.068, 0.046, 0.014]
        verts, tris = _polyline_prism(pts, rads, sides=4, aspect_y=0.35, cap_tip=True)

    elif kind == "wedge_tusk":
        # 3- or 4-sided curved/angled tapered tusk, fang, or claw
        length = float(part.get("length", 0.30))
        bw = float(part.get("base_w", 0.055))
        curve = float(part.get("curve", 0.09))
        sides = 3 if int(part.get("sides", 4)) <= 3 else 4
        pts = [
            [0.0, 0.0, 0.0],
            [length * 0.45, 0.0, curve * 0.35],
            [length * 0.85, 0.0, curve],
        ]
        rads = [bw, bw * 0.58, bw * 0.18]
        verts, tris = _polyline_prism(pts, rads, sides=sides, aspect_y=0.85, cap_tip=True)

    elif kind == "pyramid_horn":
        # Sharp 4-sided pyramid horn / spike / tooth pointing +Z (or rotated via part rot)
        bw = float(part.get("base_w", sz[0] * 0.5 if len(sz) >= 1 else 0.05))
        bd = float(part.get("base_d", bw))
        h = float(part.get("length", sz[2] if len(sz) >= 3 else 0.22))
        lean_x = float(part.get("lean_x", 0.0))
        base = _ring_diamond(0.0, 0.0, 0.0, bw, bd)
        tip = np.array([lean_x, 0.0, h], dtype=np.float64)
        verts, tris = _build_loft_rings([base], cap_start=True, cap_end=False, tip_end=tip)

    elif kind == "blade_frill":
        # Angular fan of sharp flat triangular/diamond fins/wings/ribs
        count = max(2, min(7, int(part.get("count", 5))))
        span_deg = float(part.get("span_deg", 120.0))
        length = float(part.get("length", 0.36))
        width = float(part.get("width", 0.05))
        sub = []
        for i in range(count):
            t = 0.0 if count == 1 else (i / float(count - 1) - 0.5)
            ang = math.radians(t * span_deg)
            dy = math.sin(ang) * length
            dz = math.cos(ang) * length
            pts = [[0.0, 0.0, 0.0], [-0.03, dy * 0.55, dz * 0.55], [-0.06, dy, dz]]
            sub.append(_polyline_prism(pts, [width, width * 0.72, width * 0.18], sides=3, aspect_y=0.45, cap_tip=True))
        verts, tris = _merge_submeshes(sub)

    elif kind == "folded_apron":
        # Angular folded cloth / butcher apron / robe skirt (3-5 crisp flat planar panels)
        top_w = float(part.get("top_w", sz[1])) * 0.5
        bot_w = float(part.get("bot_w", sz[1] * 1.35)) * 0.5
        h = float(part.get("h", sz[2]))
        flare_x = float(part.get("flare_x", 0.08))
        depth = float(part.get("depth", sz[0])) * 0.5
        rings = [
            _ring_quad(flare_x, 0.0, -h, depth * 1.15, bot_w, keel_x=0.03),
            _ring_quad(flare_x * 0.4, 0.0, -0.45 * h, depth * 0.96, 0.5 * (top_w + bot_w), keel_x=0.02),
            _ring_quad(0.0, 0.0, 0.0, depth * 0.80, top_w, keel_x=0.01),
        ]
        verts, tris = _build_loft_rings(rings, cap_start=True, cap_end=True)

    else:
        # Fallback: angular wedge_torso
        rx, ry, h = float(sz[0]) * 0.5, float(sz[1]) * 0.5, float(sz[2])
        rings = [
            _ring_quad(0.0, 0.0, -0.5 * h, rx * 0.75, ry * 0.75),
            _ring_quad(0.0, 0.0, 0.5 * h, rx, ry),
        ]
        verts, tris = _build_loft_rings(rings, cap_start=True, cap_end=True)

    return _box_project_uvs(verts, tris, zone)


# ---------------------------------------------------------------------------
# Built-in Angular Saturn / PSX Archetype Presets (100% Angular, 220-560 tris)
# ---------------------------------------------------------------------------

def _archetype_parts(archetype: str, recipe: dict[str, Any]) -> list[dict[str, Any]]:
    """Return a strictly angular Saturn/PSX hierarchical part recipe for any archetype."""
    arch = str(archetype or "biped_brute").lower()
    notes = str(recipe.get("silhouette_notes", "")).lower()
    has_cleaver = any(k in notes for k in ("cleaver", "axe", "butcher", "knife"))
    has_scythe = any(k in notes for k in ("scythe", "sickle", "hook", "halberd"))
    has_blades = any(k in notes for k in ("blade", "mantis", "claw", "sword", "spear"))

    if arch == "serpent_worm":
        return [
            {
                "id": "worm_body",
                "type": "folded_worm",
                "zone": "primary",
                "pos": [0.0, 0.0, 0.0],
                "points": [[-0.55, 0.0, 0.08], [-0.26, 0.0, 0.11], [-0.02, 0.0, 0.22], [0.16, 0.0, 0.56], [0.28, 0.0, 0.92]],
                "radii": [0.075, 0.125, 0.155, 0.140, 0.115],
                "pinch": 0.72,
                "anim": {"idle_rot": [0, 5, 8], "tell_rot": [0, -24, 0], "strike_rot": [0, 28, 0], "strike_pos": [0.22, 0, -0.06], "stagger_rot": [0, -22, 12]},
            },
            {
                "id": "dorsal_spines",
                "parent": "worm_body",
                "type": "angular_spine",
                "zone": "bone_horn",
                "pos": [0.0, 0.0, 0.0],
                "points": [[-0.24, 0.0, 0.22], [0.02, 0.0, 0.42], [0.18, 0.0, 0.78]],
                "radii": [0.045, 0.040, 0.030],
                "fin_height": 0.11,
            },
            {
                "id": "head",
                "parent": "worm_body",
                "role": "head",
                "type": "angular_head",
                "zone": "secondary",
                "pos": [0.30, 0.0, 0.96],
                "size": [0.30, 0.28, 0.24],
                "anim": {"idle_rot": [0, 6, 0], "tell_rot": [0, -18, 0], "strike_rot": [0, 14, 0]},
            },
            {
                "id": "jaw_upper",
                "parent": "head",
                "role": "weapon",
                "type": "wedge_jaw_upper",
                "zone": "bone_horn",
                "pos": [0.10, 0.0, 0.05],
                "length": 0.30,
                "width": 0.24,
                "thick": 0.08,
                "teeth": 3,
                "anim": {"tell_rot": [0, -26, 0], "strike_rot": [0, 8, 0]},
            },
            {
                "id": "jaw_lower",
                "parent": "head",
                "type": "wedge_jaw_lower",
                "zone": "weak_accent",
                "pos": [0.08, 0.0, -0.06],
                "length": 0.28,
                "width": 0.22,
                "thick": 0.07,
                "teeth": 3,
                "anim": {"tell_rot": [0, 38, 0], "strike_rot": [0, -10, 0]},
            },
            {
                "id": "eye_l",
                "parent": "head",
                "role": "weakpoint",
                "type": "diamond_eye",
                "zone": "weak_accent",
                "pos": [0.12, 0.11, 0.06],
                "size": [0.09, 0.07, 0.09],
            },
            {
                "id": "eye_r",
                "parent": "head",
                "type": "diamond_eye",
                "zone": "weak_accent",
                "pos": [0.12, -0.11, 0.06],
                "size": [0.09, 0.07, 0.09],
            },
            {
                "id": "tail_spike",
                "parent": "worm_body",
                "type": "diamond_tail",
                "zone": "secondary",
                "pos": [-0.52, 0.0, 0.08],
                "points": [[0.0, 0.0, 0.0], [-0.26, 0.04, 0.14], [-0.46, 0.0, 0.34]],
                "radii": [0.070, 0.046, 0.016],
                "anim": {"idle_rot": [0, 0, 14], "tell_rot": [0, 20, 0], "strike_rot": [0, -25, 0]},
            },
        ]

    if arch == "arachnid_carapace":
        parts = [
            {
                "id": "carapace",
                "type": "faceted_carapace",
                "zone": "primary",
                "pos": [0.0, 0.0, 0.48],
                "size": [0.68, 0.56, 0.32],
                "anim": {"idle_pos": [0, 0, 0.02], "tell_rot": [0, -16, 0], "strike_rot": [0, 18, 0], "strike_pos": [0.22, 0, -0.05], "stagger_rot": [0, -20, 8]},
            },
            {
                "id": "abdomen",
                "parent": "carapace",
                "type": "coffin_hunch",
                "zone": "secondary",
                "pos": [-0.42, 0.0, 0.04],
                "size": [0.46, 0.44, 0.32],
                "rot": [0, 14, 0],
            },
            {
                "id": "head",
                "parent": "carapace",
                "role": "head",
                "type": "angular_head",
                "zone": "secondary",
                "pos": [0.34, 0.0, -0.02],
                "size": [0.24, 0.26, 0.20],
            },
            {
                "id": "oculus",
                "parent": "carapace",
                "role": "weakpoint",
                "type": "diamond_eye",
                "zone": "weak_accent",
                "pos": [0.10, 0.0, 0.18],
                "size": [0.22, 0.22, 0.16],
            },
            {
                "id": "mandible_l",
                "parent": "head",
                "role": "weapon",
                "type": "wedge_tusk",
                "zone": "bone_horn",
                "pos": [0.10, 0.10, -0.04],
                "rot": [0, 8, -18],
                "length": 0.26,
                "base_w": 0.042,
                "curve": -0.05,
                "anim": {"tell_rot": [0, 0, 24], "strike_rot": [0, 0, -26]},
            },
            {
                "id": "mandible_r",
                "parent": "head",
                "type": "wedge_tusk",
                "zone": "bone_horn",
                "pos": [0.10, -0.10, -0.04],
                "rot": [0, 8, 18],
                "length": 0.26,
                "base_w": 0.042,
                "curve": -0.05,
                "anim": {"tell_rot": [0, 0, -24], "strike_rot": [0, 0, 26]},
            },
        ]
        # 6 angular 3-sided insect legs
        for idx, (lx, ly_spread) in enumerate([(0.20, 0.24), (-0.02, 0.28), (-0.24, 0.24)]):
            for sgn, side in ((1.0, "l"), (-1.0, "r")):
                parts.append(
                    {
                        "id": f"leg_{idx}_{side}",
                        "parent": "carapace",
                        "type": "prism_limb",
                        "zone": "secondary",
                        "sides": 3,
                        "pos": [lx, sgn * ly_spread, -0.06],
                        "points": [
                            [0.0, 0.0, 0.0],
                            [lx * 0.25, sgn * 0.28, 0.14],
                            [lx * 0.40, sgn * 0.42, -0.42],
                        ],
                        "radii": [0.044, 0.034, 0.016],
                        "anim": {"idle_rot": [sgn * 6 * (1 if idx % 2 == 0 else -1), 0, 0]},
                    }
                )
        return parts

    if arch == "quadruped_stalker":
        return [
            {
                "id": "torso",
                "type": "coffin_hunch",
                "zone": "primary",
                "pos": [0.0, 0.0, 0.62],
                "rot": [0, 76, 0],
                "size": [0.38, 0.44, 0.78],
                "anim": {"idle_pos": [0, 0, 0.02], "tell_rot": [0, -14, 0], "strike_pos": [0.26, 0, -0.04], "strike_rot": [0, 12, 0], "stagger_pos": [-0.18, 0, 0], "stagger_rot": [0, -18, 8]},
            },
            {
                "id": "spine",
                "parent": "torso",
                "type": "angular_spine",
                "zone": "bone_horn",
                "pos": [0.16, 0.0, -0.25],
                "points": [[0.0, 0.0, 0.0], [0.04, 0.0, 0.26], [0.0, 0.0, 0.52]],
                "radii": [0.055, 0.050, 0.040],
                "fin_height": 0.09,
            },
            {
                "id": "head",
                "parent": "torso",
                "role": "head",
                "type": "chisel_skull",
                "zone": "primary",
                "pos": [-0.04, 0.0, 0.48],
                "rot": [0, -68, 0],
                "size": [0.34, 0.30, 0.28],
                "anim": {"tell_rot": [0, -18, 0], "strike_rot": [0, 16, 0]},
            },
            {
                "id": "jaw_upper",
                "parent": "head",
                "role": "weapon",
                "type": "wedge_jaw_upper",
                "zone": "bone_horn",
                "pos": [0.12, 0.0, 0.04],
                "length": 0.26,
                "width": 0.22,
                "thick": 0.08,
                "teeth": 3,
            },
            {
                "id": "jaw_lower",
                "parent": "head",
                "role": "weakpoint",
                "type": "wedge_jaw_lower",
                "zone": "weak_accent",
                "pos": [0.10, 0.0, -0.06],
                "length": 0.24,
                "width": 0.20,
                "thick": 0.06,
                "teeth": 3,
                "anim": {"tell_rot": [0, 32, 0], "strike_rot": [0, -12, 0]},
            },
            {
                "id": "horn_l",
                "parent": "head",
                "type": "pyramid_horn",
                "zone": "bone_horn",
                "pos": [-0.04, 0.11, 0.12],
                "rot": [18, 22, 0],
                "base_w": 0.04,
                "length": 0.20,
            },
            {
                "id": "horn_r",
                "parent": "head",
                "type": "pyramid_horn",
                "zone": "bone_horn",
                "pos": [-0.04, -0.11, 0.12],
                "rot": [-18, 22, 0],
                "base_w": 0.04,
                "length": 0.20,
            },
            {
                "id": "leg_fl",
                "type": "prism_limb",
                "zone": "secondary",
                "sides": 4,
                "pos": [0.28, 0.22, 0.56],
                "points": [[0.0, 0.0, 0.0], [0.06, 0.04, -0.26], [0.12, 0.02, -0.56]],
                "radii": [0.075, 0.056, 0.040],
                "anim": {"tell_rot": [0, -28, 0], "strike_rot": [0, 36, 0]},
            },
            {
                "id": "leg_fr",
                "type": "prism_limb",
                "zone": "secondary",
                "sides": 4,
                "pos": [0.28, -0.22, 0.56],
                "points": [[0.0, 0.0, 0.0], [0.06, -0.04, -0.26], [0.12, -0.02, -0.56]],
                "radii": [0.075, 0.056, 0.040],
                "anim": {"tell_rot": [0, -24, 0], "strike_rot": [0, 34, 0]},
            },
            {
                "id": "leg_bl",
                "type": "prism_limb",
                "zone": "secondary",
                "sides": 4,
                "pos": [-0.30, 0.20, 0.52],
                "points": [[0.0, 0.0, 0.0], [-0.10, 0.02, -0.24], [-0.04, 0.02, -0.52]],
                "radii": [0.080, 0.055, 0.038],
            },
            {
                "id": "leg_br",
                "type": "prism_limb",
                "zone": "secondary",
                "sides": 4,
                "pos": [-0.30, -0.20, 0.52],
                "points": [[0.0, 0.0, 0.0], [-0.10, -0.02, -0.24], [-0.04, -0.02, -0.52]],
                "radii": [0.080, 0.055, 0.038],
            },
            {
                "id": "tail",
                "parent": "torso",
                "type": "diamond_tail",
                "zone": "secondary",
                "pos": [0.02, 0.0, -0.38],
                "rot": [0, -76, 0],
                "points": [[0.0, 0.0, 0.0], [-0.22, 0.0, 0.12], [-0.42, 0.0, 0.04]],
                "radii": [0.055, 0.036, 0.015],
                "anim": {"idle_rot": [0, 0, 16]},
            },
        ]

    if arch == "toad_bloater":
        return [
            {
                "id": "gut",
                "type": "faceted_gut",
                "zone": "primary",
                "pos": [0.0, 0.0, 0.44],
                "size": [0.76, 0.72, 0.56],
                "anim": {"idle_pos": [0, 0, 0.03], "tell_rot": [0, -18, 0], "strike_pos": [0.24, 0, 0.10], "strike_rot": [0, 14, 0], "stagger_rot": [0, -22, 6]},
            },
            {
                "id": "back_hunch",
                "parent": "gut",
                "type": "faceted_carapace",
                "zone": "secondary",
                "pos": [-0.08, 0.0, 0.22],
                "size": [0.64, 0.60, 0.28],
            },
            {
                "id": "head",
                "parent": "gut",
                "role": "head",
                "type": "angular_head",
                "zone": "primary",
                "pos": [0.30, 0.0, 0.14],
                "size": [0.32, 0.44, 0.24],
            },
            {
                "id": "jaw_lower",
                "parent": "head",
                "role": "weapon",
                "type": "wedge_jaw_lower",
                "zone": "weak_accent",
                "pos": [0.06, 0.0, -0.09],
                "length": 0.34,
                "width": 0.40,
                "thick": 0.08,
                "teeth": 3,
                "anim": {"tell_rot": [0, 38, 0], "strike_rot": [0, -6, 0]},
            },
            {
                "id": "eye_l",
                "parent": "head",
                "role": "weakpoint",
                "type": "diamond_eye",
                "zone": "weak_accent",
                "pos": [0.06, 0.18, 0.14],
                "size": [0.13, 0.11, 0.13],
            },
            {
                "id": "eye_r",
                "parent": "head",
                "type": "diamond_eye",
                "zone": "weak_accent",
                "pos": [0.06, -0.18, 0.14],
                "size": [0.13, 0.11, 0.13],
            },
            {
                "id": "leg_fl",
                "type": "prism_limb",
                "zone": "secondary",
                "sides": 4,
                "pos": [0.22, 0.32, 0.32],
                "points": [[0.0, 0.0, 0.0], [0.08, 0.10, -0.16], [0.18, 0.08, -0.32]],
                "radii": [0.085, 0.065, 0.050],
            },
            {
                "id": "leg_fr",
                "type": "prism_limb",
                "zone": "secondary",
                "sides": 4,
                "pos": [0.22, -0.32, 0.32],
                "points": [[0.0, 0.0, 0.0], [0.08, -0.10, -0.16], [0.18, -0.08, -0.32]],
                "radii": [0.085, 0.065, 0.050],
            },
            {
                "id": "leg_bl",
                "type": "prism_limb",
                "zone": "secondary",
                "sides": 4,
                "pos": [-0.26, 0.34, 0.34],
                "points": [[0.0, 0.0, 0.0], [-0.14, 0.10, -0.10], [-0.02, 0.08, -0.34]],
                "radii": [0.105, 0.075, 0.055],
            },
            {
                "id": "leg_br",
                "type": "prism_limb",
                "zone": "secondary",
                "sides": 4,
                "pos": [-0.26, -0.34, 0.34],
                "points": [[0.0, 0.0, 0.0], [-0.14, -0.10, -0.10], [-0.02, -0.08, -0.34]],
                "radii": [0.105, 0.075, 0.055],
            },
        ]

    if arch == "construct_bot":
        return [
            {
                "id": "chassis",
                "type": "box_chassis",
                "zone": "primary",
                "pos": [0.0, 0.0, 1.05],
                "size": [0.46, 0.56, 0.56],
                "anim": {"idle_rot": [0, 3, 5], "tell_rot": [0, -14, -22], "strike_rot": [0, 18, 28], "stagger_rot": [0, -18, -10]},
            },
            {
                "id": "visor_core",
                "parent": "chassis",
                "role": "weakpoint",
                "type": "crystal_lure",
                "zone": "weak_accent",
                "pos": [0.25, 0.0, 0.04],
                "size": [0.10, 0.24, 0.14],
            },
            {
                "id": "head",
                "parent": "chassis",
                "role": "head",
                "type": "angular_head",
                "zone": "secondary",
                "pos": [0.02, 0.0, 0.38],
                "size": [0.24, 0.26, 0.22],
            },
            {
                "id": "arm_r",
                "parent": "chassis",
                "type": "prism_limb",
                "zone": "secondary",
                "sides": 4,
                "pos": [0.0, -0.34, 0.14],
                "points": [[0.0, 0.0, 0.0], [0.08, -0.06, -0.28], [0.22, -0.04, -0.52]],
                "radii": [0.085, 0.068, 0.055],
                "anim": {"tell_rot": [0, -78, 0], "strike_rot": [0, 52, 0]},
            },
            {
                "id": "weapon_r",
                "parent": "arm_r",
                "role": "weapon",
                "type": "diamond_blade",
                "zone": "bone_horn",
                "pos": [0.22, -0.04, -0.52],
                "rot": [0, 22, 0],
                "length": 0.62,
                "width": 0.14,
            },
            {
                "id": "arm_l",
                "parent": "chassis",
                "type": "prism_limb",
                "zone": "secondary",
                "sides": 4,
                "pos": [0.0, 0.34, 0.14],
                "points": [[0.0, 0.0, 0.0], [0.10, 0.06, -0.26], [0.24, 0.04, -0.46]],
                "radii": [0.085, 0.068, 0.055],
                "anim": {"tell_rot": [0, -35, 0], "strike_rot": [0, 25, 0]},
            },
            {
                "id": "leg_l",
                "type": "prism_limb",
                "zone": "secondary",
                "sides": 4,
                "pos": [0.0, 0.18, 0.74],
                "points": [[0.0, 0.0, 0.0], [-0.08, 0.02, -0.36], [0.04, 0.02, -0.74]],
                "radii": [0.095, 0.072, 0.068],
            },
            {
                "id": "leg_r",
                "type": "prism_limb",
                "zone": "secondary",
                "sides": 4,
                "pos": [0.0, -0.18, 0.74],
                "points": [[0.0, 0.0, 0.0], [-0.08, -0.02, -0.36], [0.04, -0.02, -0.74]],
                "radii": [0.095, 0.072, 0.068],
            },
        ]

    if arch == "floating_horror":
        return [
            {
                "id": "torso",
                "type": "coffin_hunch",
                "zone": "primary",
                "pos": [0.0, 0.0, 0.92],
                "size": [0.36, 0.44, 0.62],
                "anim": {"idle_pos": [0, 0, 0.07], "tell_rot": [0, -22, 0], "strike_pos": [0.24, 0, -0.04], "strike_rot": [0, 20, 0], "stagger_rot": [0, -24, 12]},
            },
            {
                "id": "head",
                "parent": "torso",
                "role": "head",
                "type": "chisel_skull",
                "zone": "bone_horn",
                "pos": [0.08, 0.0, 0.42],
                "size": [0.28, 0.24, 0.30],
            },
            {
                "id": "core",
                "parent": "torso",
                "role": "weakpoint",
                "type": "crystal_lure",
                "zone": "weak_accent",
                "pos": [0.22, 0.0, 0.02],
                "size": [0.16, 0.16, 0.26],
            },
            {
                "id": "wings",
                "parent": "torso",
                "type": "blade_frill",
                "zone": "secondary",
                "pos": [-0.14, 0.0, 0.14],
                "count": 5,
                "span_deg": 150.0,
                "length": 0.68,
                "width": 0.065,
                "anim": {"idle_rot": [0, 8, 0], "tell_rot": [0, -24, 0], "strike_rot": [0, 26, 0]},
            },
            {
                "id": "shroud",
                "parent": "torso",
                "type": "folded_apron",
                "zone": "secondary",
                "pos": [0.0, 0.0, -0.24],
                "size": [0.30, 0.36, 0.56],
                "bot_w": 0.22,
                "flare_x": -0.08,
            },
            {
                "id": "tendril_r",
                "parent": "torso",
                "role": "weapon",
                "type": "diamond_tail",
                "zone": "bone_horn",
                "pos": [0.10, -0.22, 0.04],
                "points": [[0.0, 0.0, 0.0], [0.24, -0.14, -0.10], [0.54, -0.06, -0.06]],
                "radii": [0.045, 0.032, 0.012],
                "anim": {"tell_rot": [0, -36, -24], "strike_rot": [0, 28, 32]},
            },
            {
                "id": "tendril_l",
                "parent": "torso",
                "type": "diamond_tail",
                "zone": "bone_horn",
                "pos": [0.10, 0.22, 0.04],
                "points": [[0.0, 0.0, 0.0], [0.24, 0.14, -0.10], [0.54, 0.06, -0.06]],
                "radii": [0.045, 0.032, 0.012],
                "anim": {"tell_rot": [0, -32, 24], "strike_rot": [0, 26, -30]},
            },
        ]

    if arch == "many_headed":
        parts = [
            {
                "id": "torso",
                "type": "slab_ribcage",
                "zone": "primary",
                "pos": [0.0, 0.0, 0.96],
                "size": [0.42, 0.56, 0.64],
                "ribs": 3,
                "anim": {"idle_rot": [0, 4, 6], "tell_rot": [0, -18, 0], "strike_rot": [0, 20, 0], "stagger_rot": [0, -22, 10]},
            },
            {
                "id": "core",
                "parent": "torso",
                "role": "weakpoint",
                "type": "diamond_eye",
                "zone": "weak_accent",
                "pos": [0.18, 0.0, 0.02],
                "size": [0.16, 0.18, 0.20],
            },
            {
                "id": "leg_l",
                "type": "prism_limb",
                "zone": "secondary",
                "sides": 4,
                "pos": [0.0, 0.18, 0.66],
                "points": [[0.0, 0.0, 0.0], [0.06, 0.04, -0.32], [0.02, 0.02, -0.66]],
                "radii": [0.090, 0.068, 0.052],
            },
            {
                "id": "leg_r",
                "type": "prism_limb",
                "zone": "secondary",
                "sides": 4,
                "pos": [0.0, -0.18, 0.66],
                "points": [[0.0, 0.0, 0.0], [0.06, -0.04, -0.32], [0.02, -0.02, -0.66]],
                "radii": [0.090, 0.068, 0.052],
            },
        ]
        for idx, (hy, hz, yaw) in enumerate([(0.0, 0.44, 0.0), (0.26, 0.34, 24.0), (-0.26, 0.34, -24.0)]):
            nid = f"neck_{idx}"
            hid = "head" if idx == 0 else f"head_{idx}"
            parts.append(
                {
                    "id": nid,
                    "parent": "torso",
                    "type": "prism_limb",
                    "zone": "primary",
                    "sides": 3,
                    "pos": [0.04, hy * 0.65, 0.24],
                    "points": [[0.0, 0.0, 0.0], [0.08, hy * 0.35, 0.14], [0.16, hy * 0.45, hz - 0.16]],
                    "radii": [0.068, 0.056, 0.046],
                    "anim": {"tell_rot": [0, -24, yaw * 0.4], "strike_rot": [0, 32, -yaw * 0.3]},
                }
            )
            parts.append(
                {
                    "id": hid,
                    "parent": nid,
                    "role": "head" if idx == 0 else ("weapon" if idx == 1 else "detail"),
                    "type": "chisel_skull",
                    "zone": "bone_horn" if idx == 0 else "secondary",
                    "pos": [0.16, hy * 0.45, hz - 0.14],
                    "rot": [0, 0, yaw],
                    "size": [0.24, 0.20, 0.22],
                }
            )
        return parts

    # Default: angular Saturn/PSX biped_brute (Silent Hill / Baroque / Nightmare Creatures)
    weap_type = "flat_cleaver" if has_cleaver else ("angular_scythe" if has_scythe else ("diamond_blade" if has_blades else "wedge_tusk"))
    weap_spec: dict[str, Any] = {
        "id": "weapon_r",
        "parent": "arm_r",
        "role": "weapon",
        "type": weap_type,
        "zone": "bone_horn",
        "pos": [0.16, -0.06, -0.60],
        "rot": [0, 26, 0],
        "length": 0.66 if weap_type != "wedge_tusk" else 0.34,
    }
    return [
        {
            "id": "pelvis",
            "type": "wedge_torso",
            "zone": "secondary",
            "pos": [0.0, 0.0, 0.76],
            "size": [0.28, 0.36, 0.24],
            "anim": {"idle_pos": [0, 0, 0.015], "tell_rot": [0, -10, -14], "strike_rot": [0, 14, 18], "stagger_rot": [0, -16, 8]},
        },
        {
            "id": "torso",
            "parent": "pelvis",
            "type": "slab_ribcage" if "rib" in notes else "trapezoid_chest",
            "zone": "primary",
            "pos": [0.04, 0.0, 0.34],
            "size": [0.36, 0.54, 0.52],
            "anim": {"idle_rot": [0, 4, 0], "tell_rot": [0, -16, -18], "strike_rot": [0, 22, 24], "stagger_rot": [0, -20, 10]},
        },
        {
            "id": "sternum_weak",
            "parent": "torso",
            "role": "weakpoint",
            "type": "diamond_eye",
            "zone": "weak_accent",
            "pos": [0.19, 0.0, 0.02],
            "size": [0.12, 0.16, 0.22],
        },
        {
            "id": "apron",
            "parent": "pelvis",
            "type": "folded_apron",
            "zone": "secondary",
            "pos": [0.04, 0.0, 0.02],
            "size": [0.24, 0.38, 0.44],
        },
        {
            "id": "head",
            "parent": "torso",
            "role": "head",
            "type": "chisel_skull",
            "zone": "bone_horn",
            "pos": [0.08, 0.0, 0.38],
            "size": [0.26, 0.22, 0.28],
            "anim": {"idle_rot": [0, 5, 6], "tell_rot": [0, -18, 0], "strike_rot": [0, 16, 0]},
        },
        {
            "id": "arm_r",
            "parent": "torso",
            "type": "prism_limb",
            "zone": "primary",
            "sides": 4,
            "pos": [0.02, -0.32, 0.16],
            "points": [[0.0, 0.0, 0.0], [0.06, -0.08, -0.30], [0.16, -0.06, -0.60]],
            "radii": [0.082, 0.062, 0.046],
            "anim": {"idle_rot": [0, 6, 0], "tell_rot": [0, -82, -18], "strike_rot": [0, 58, 22], "stagger_rot": [0, -24, 0]},
        },
        weap_spec,
        {
            "id": "arm_l",
            "parent": "torso",
            "type": "prism_limb",
            "zone": "primary",
            "sides": 4,
            "pos": [0.02, 0.32, 0.16],
            "points": [[0.0, 0.0, 0.0], [0.10, 0.08, -0.28], [0.22, 0.04, -0.54]],
            "radii": [0.080, 0.060, 0.044],
            "anim": {"idle_rot": [0, -6, 0], "tell_rot": [0, -52, 16], "strike_rot": [0, 44, -18], "stagger_rot": [0, -18, 0]},
        },
        {
            "id": "leg_l",
            "type": "prism_limb",
            "zone": "secondary",
            "sides": 4,
            "pos": [0.0, 0.16, 0.74],
            "points": [[0.0, 0.0, 0.0], [0.06, 0.02, -0.36], [0.02, 0.02, -0.74]],
            "radii": [0.095, 0.070, 0.056],
        },
        {
            "id": "leg_r",
            "type": "prism_limb",
            "zone": "secondary",
            "sides": 4,
            "pos": [0.0, -0.16, 0.74],
            "points": [[0.0, 0.0, 0.0], [0.06, -0.02, -0.36], [0.02, -0.02, -0.74]],
            "radii": [0.095, 0.070, 0.056],
        },
    ]


# ---------------------------------------------------------------------------
# Hierarchical FK Part Transform Evaluator & Gib/Corpse Kinematics
# ---------------------------------------------------------------------------

def _classify_part_role(part: dict[str, Any]) -> str:
    """Classify a sculpted part into a semantic anatomical role for injured/gib animation."""
    pid = str(part.get("id", "")).lower()
    role = str(part.get("role", "")).lower()
    parent = part.get("parent")
    if role == "head" or any(k in pid for k in ("head", "skull", "mask", "helm", "crown", "snout", "face_crest")):
        return "head"
    if any(k in pid for k in ("jaw", "mandible", "maw", "beak")):
        return "jaw"
    if role == "weapon" or any(
        k in pid
        for k in (
            "weapon",
            "blade",
            "cleaver",
            "scythe",
            "axe",
            "spear",
            "staff",
            "club",
            "hook",
            "sickle",
            "pipe_barrel",
            "pipe_cannon",
            "anchor",
        )
    ):
        return "weapon"
    if any(
        k in pid
        for k in (
            "arm_r",
            "arm_upper_r",
            "arm_aux_r",
            "morph_arm_r",
            "right_arm",
            "shoulder_r",
            "tendril_r",
            "forearm_r",
            "hand_r",
            "pincer_r",
            "claw_r",
            "claw_ur",
            "pseudopod_r",
            "fist_r",
        )
    ) or (any(k in pid for k in ("arm", "claw", "fist", "pincer", "tendril")) and (pid.endswith("_r") or "_r_" in pid)):
        return "arm_r"
    if any(
        k in pid
        for k in (
            "arm_l",
            "arm_upper_l",
            "arm_aux_l",
            "morph_arm_l",
            "left_arm",
            "shoulder_l",
            "tendril_l",
            "forearm_l",
            "hand_l",
            "pincer_l",
            "claw_l",
            "claw_ul",
            "pseudopod_l",
            "fist_l",
        )
    ) or (any(k in pid for k in ("arm", "claw", "fist", "pincer", "tendril")) and (pid.endswith("_l") or "_l_" in pid)):
        return "arm_l"
    if any(
        k in pid for k in ("leg_r", "leg_fr", "leg_br", "leg_rr", "foreleg_r", "hindleg_r", "knee_r", "foot_r", "hind_r")
    ) or (("leg" in pid or "foot" in pid) and pid.endswith("_r")):
        return "leg_r"
    if any(
        k in pid for k in ("leg_l", "leg_fl", "leg_bl", "leg_rl", "foreleg_l", "hindleg_l", "knee_l", "foot_l", "hind_l")
    ) or (("leg" in pid or "foot" in pid) and pid.endswith("_l")):
        return "leg_l"
    if any(k in pid for k in ("wing", "frill", "fin", "mantle", "halo", "crest")):
        return "wing"
    if any(k in pid for k in ("tail", "tendril", "tentacle", "stalk")):
        return "tail"
    if not parent:
        return "root"
    if any(
        k in pid
        for k in (
            "torso",
            "chest",
            "rib",
            "hunch",
            "gut",
            "belly",
            "chassis",
            "body",
            "carapace",
            "abdomen",
            "pelvis",
            "spine",
            "neck",
            "haunch",
            "shoulders",
        )
    ):
        return "torso"
    return "detail"


def _eval_part_transform(part: dict[str, Any], frame_idx: int) -> tuple[np.ndarray, np.ndarray]:
    base_pos = np.asarray(part.get("pos") or [0.0, 0.0, 0.0], dtype=np.float64)
    base_rot = np.asarray(part.get("rot") or [0.0, 0.0, 0.0], dtype=np.float64)
    anim = part.get("anim") or {}
    fw = frame_weights(frame_idx)

    dpos = np.zeros(3, dtype=np.float64)
    drot = np.zeros(3, dtype=np.float64)
    if "idle_pos" in anim:
        dpos += np.asarray(anim["idle_pos"], dtype=np.float64) * fw["idle_s"]
    if "idle_rot" in anim:
        drot += np.asarray(anim["idle_rot"], dtype=np.float64) * fw["idle_s"]
    if "tell_pos" in anim:
        dpos += np.asarray(anim["tell_pos"], dtype=np.float64) * fw["tell"]
    if "tell_rot" in anim:
        drot += np.asarray(anim["tell_rot"], dtype=np.float64) * fw["tell"]
    if "strike_pos" in anim:
        dpos += np.asarray(anim["strike_pos"], dtype=np.float64) * fw["strike"]
    if "strike_rot" in anim:
        drot += np.asarray(anim["strike_rot"], dtype=np.float64) * fw["strike"]
    if "stagger_pos" in anim:
        dpos += np.asarray(anim["stagger_pos"], dtype=np.float64) * fw["stagger"]
    if "stagger_rot" in anim:
        drot += np.asarray(anim["stagger_rot"], dtype=np.float64) * fw["stagger"]

    if fw["injured"] > 0.0:
        inj = fw["injured"]
        limp = fw["injured_limp"]
        stride = fw["injured_stride"]
        trem = fw["injured_tremble"]
        slash = fw["injured_slash"]
        twitch = fw["injured_twitch"]
        cat = _classify_part_role(part)
        if cat == "root":
            # Deep asymmetric limp: sharp hip drop on crippled step + forward crouch (upright, never falling over)
            drot += np.array(
                [10.0 + 9.0 * limp, 13.0 + 6.0 * limp, -9.0 * stride + 3.5 * trem], dtype=np.float64
            ) * inj
            dpos += np.array(
                [0.04 * stride, 0.055 * limp - 0.02, -0.07 - 0.05 * limp], dtype=np.float64
            ) * inj
        elif cat == "torso":
            # Hunched spine + asymmetric shoulder dip + twist into erratic wounded swing
            drot += np.array(
                [7.0 + 6.0 * limp, 14.0 + 5.5 * limp, 12.0 * slash + 4.5 * trem], dtype=np.float64
            ) * inj
        elif cat == "head":
            # Drooping wounded head + unmistakable erratic neck twitch
            drot += np.array(
                [-14.0 + 7.0 * limp, 22.0 + 6.0 * limp, 18.0 * twitch + 8.0 * trem], dtype=np.float64
            ) * inj
        elif cat == "jaw":
            # Gasping/chattering wounded mandible
            drot += np.array([0.0, 24.0 + 13.0 * limp + 6.5 * trem, 0.0], dtype=np.float64) * inj
        elif cat == "arm_r":
            # Drooping, trembling weapon arm that still swings erratically in a desperate threat arc
            drot += np.array(
                [-17.0 + 7.5 * trem, 36.0 - 58.0 * slash + 11.0 * trem, -13.0 + 21.0 * slash + 6.0 * trem],
                dtype=np.float64,
            ) * inj
        elif cat == "arm_l":
            # Crooked off-arm hanging for balance during the limp
            drot += np.array(
                [17.0 + 8.0 * limp, 36.0 - 16.0 * stride + 7.0 * trem, 13.0 - 8.0 * slash], dtype=np.float64
            ) * inj
        elif cat == "weapon":
            # Heavy sagging weapon with jagged erratic follow-through whip
            drot += np.array(
                [7.0 * trem, 26.0 - 32.0 * slash + 10.0 * trem, 6.0 * slash], dtype=np.float64
            ) * inj
        elif cat == "leg_l":
            # Supporting leg taking a deep labored stride
            drot += np.array([6.0, 17.0 + 24.0 * stride, 0.0], dtype=np.float64) * inj
            dpos += np.array([0.04 * stride, 0.0, 0.03 * max(0.0, stride)], dtype=np.float64) * inj
        elif cat == "leg_r":
            # Crippled right leg dragging crookedly behind
            drot += np.array([-14.0 - 6.0 * limp, -24.0 - 11.0 * limp + 4.5 * trem, -12.0], dtype=np.float64) * inj
            dpos += np.array([-0.08 - 0.045 * limp, -0.025, 0.0], dtype=np.float64) * inj
        elif cat in ("wing", "tail"):
            # Sagging, twitching appendages
            drot += np.array([15.0 + 11.0 * limp, 27.0 + 9.0 * limp, 11.0 * trem], dtype=np.float64) * inj

    R = _rot_matrix_xyz(tuple(base_rot + drot))
    return R, base_pos + dpos


def _rodrigues(axis: np.ndarray, theta: float) -> np.ndarray:
    """3x3 rotation matrix around unit axis by theta radians."""
    ax = np.asarray(axis, dtype=np.float64)
    n = float(np.linalg.norm(ax))
    if n < 1e-10 or abs(theta) < 1e-10:
        return np.eye(3, dtype=np.float64)
    kx, ky, kz = ax / n
    K = np.array([[0.0, -kz, ky], [kz, 0.0, -kx], [-ky, kx, 0.0]], dtype=np.float64)
    return np.eye(3, dtype=np.float64) + math.sin(theta) * K + (1.0 - math.cos(theta)) * (K @ K)


def _rot_to_axis_angle(R: np.ndarray) -> tuple[np.ndarray, float]:
    """Extract (unit_axis, theta_rad) from a 3x3 proper rotation matrix."""
    tr = max(-1.0, min(1.0, (float(np.trace(R)) - 1.0) * 0.5))
    theta = math.acos(tr)
    if theta < 1e-6:
        return np.array([0.0, 0.0, 1.0], dtype=np.float64), 0.0
    if abs(math.pi - theta) < 1e-4:
        diag = np.maximum(0.5 * (np.diag(R) + 1.0), 0.0)
        ax = np.sqrt(diag)
        if ax[0] >= ax[1] and ax[0] >= ax[2]:
            ax[1] = math.copysign(ax[1], R[0, 1])
            ax[2] = math.copysign(ax[2], R[0, 2])
        elif ax[1] >= ax[2]:
            ax[0] = math.copysign(ax[0], R[0, 1])
            ax[2] = math.copysign(ax[2], R[1, 2])
        else:
            ax[0] = math.copysign(ax[0], R[0, 2])
            ax[1] = math.copysign(ax[1], R[1, 2])
        n = float(np.linalg.norm(ax))
        return (ax / n if n > 1e-8 else np.array([0.0, 1.0, 0.0])), theta
    ax = np.array([R[2, 1] - R[1, 2], R[0, 2] - R[2, 0], R[1, 0] - R[0, 1]], dtype=np.float64) / (2.0 * math.sin(theta))
    n = float(np.linalg.norm(ax))
    return (ax / n if n > 1e-8 else np.array([0.0, 1.0, 0.0])), theta


def _pick_flat_rotation(local_verts: np.ndarray, is_torso: bool, yaw_deg: float) -> np.ndarray:
    """Choose a natural flat resting rotation that minimizes Z height on the floor."""
    if is_torso:
        candidates = [
            (0.0, -88.0, yaw_deg),
            (0.0, 88.0, yaw_deg),
            (88.0, 0.0, yaw_deg),
            (-88.0, 0.0, yaw_deg),
        ]
    else:
        candidates = [
            (0.0, 0.0, yaw_deg),
            (90.0, 0.0, yaw_deg),
            (0.0, 90.0, yaw_deg),
            (90.0, 90.0, yaw_deg),
            (0.0, -90.0, yaw_deg),
        ]
    best_R = _rot_matrix_xyz(candidates[0])
    best_h = float("inf")
    for deg in candidates:
        R = _rot_matrix_xyz(deg)
        z = (local_verts @ R.T)[:, 2]
        h = float(z.max() - z.min())
        if h < best_h:
            best_h = h
            best_R = R
    return best_R


def _make_gib_plan(
    cluster_id: str,
    role: str,
    rest_verts: np.ndarray,
    standing_h: float,
    enemy_id: str,
) -> dict[str, Any]:
    """Precompute deterministic Saturn/PSX 4-phase dismemberment & corpse kinematics for one cluster.

    Timeline across frames 48..59 (gib_t in [0, 1]) and 60..63 (corpse, gib_t = 1.0):
      f48..50 (t in [0.00, 0.20]): violent impact jolt + initial fracture separation along joints
      f51..56 (t in [0.27, 0.73]): high ballistic parabolic arcs + lively 3D tumbling; torso buckles & topples
      f57..59 (t in [0.82, 1.00]): single crisp floor bounce + clean settle on z = 0.000 m
      f60..63 (corpse)           : flat, scattered, unmistakable dismembered corpse (< 40% standing height)
    """
    rng = np.random.default_rng(_stable_seed(f"{enemy_id}:gib:{cluster_id}"))
    c0 = rest_verts.mean(axis=0).astype(np.float64)
    local_v = (rest_verts - c0).astype(np.float64)
    is_torso = (role == "torso")

    yaw_deg = float(rng.uniform(-45.0, 45.0)) if is_torso else float(rng.uniform(-170.0, 170.0))
    R_flat = _pick_flat_rotation(local_v, is_torso=is_torso, yaw_deg=yaw_deg)
    axis, theta = _rot_to_axis_angle(R_flat)

    # Secondary oblique wobble axis (vanishes at u=0 and u=1) for lively 3D mid-air tumbling
    wobble_axis = rng.normal(size=3)
    wn = float(np.linalg.norm(wobble_axis))
    wobble_axis = wobble_axis / wn if wn > 1e-6 else np.array([1.0, 0.0, 0.0], dtype=np.float64)

    # Guarantee corpse height is strictly collapsed (< 40% of standing height, well under 45% cap)
    flat_z = (local_v @ R_flat.T)[:, 2]
    flat_h = max(float(flat_z.max() - flat_z.min()), 1e-4)
    max_corpse_h = max(0.16, 0.39 * standing_h)
    if flat_h > max_corpse_h:
        squash_z = max(0.28, max_corpse_h / flat_h)
    elif is_torso:
        squash_z = 0.80
    else:
        squash_z = 0.92

    h_scale = max(0.68, min(1.30, standing_h / 1.75))
    if is_torso:
        # Torso jolts back on impact, buckles at knees, and collapses backward/sideways
        dx = float(rng.uniform(-0.42, -0.24)) * h_scale
        dy = float(rng.uniform(-0.20, 0.20)) * h_scale
        peak_add = 0.02 * standing_h
        extra_turns = 0
        wobble_amp = 0.28
        fracture_kick = np.array([-0.075 * h_scale, float(rng.uniform(-0.04, 0.04)) * h_scale, -0.05 * h_scale])
        t_hit1 = 0.67
        t_hit2 = 0.90
        bounce_frac = 0.16
    else:
        # Distinct angular sectors per anatomical role so severed limbs scatter cleanly without clumping
        radial = np.array([c0[0], c0[1]], dtype=np.float64)
        r_len = float(np.linalg.norm(radial))
        if role == "head":
            ang = float(rng.uniform(-0.55, 0.55))
            dir_xy = np.array([math.cos(ang), math.sin(ang)], dtype=np.float64)
            dist = float(rng.uniform(0.75, 1.15)) * h_scale
            peak_add = float(rng.uniform(0.50, 0.76)) * h_scale
            extra_turns = 2 if rng.random() > 0.5 else -2
            wobble_amp = float(rng.uniform(0.85, 1.35))
        elif role == "weapon":
            side = -1.0 if c0[1] <= 0.02 else 1.0
            ang = side * float(rng.uniform(0.65, 1.45))
            dir_xy = np.array([math.cos(ang), math.sin(ang)], dtype=np.float64)
            dist = float(rng.uniform(0.88, 1.32)) * h_scale
            peak_add = float(rng.uniform(0.46, 0.72)) * h_scale
            extra_turns = 2 if rng.random() > 0.5 else -2
            wobble_amp = float(rng.uniform(0.75, 1.25))
        elif role == "arm_l":
            ang = float(rng.uniform(0.95, 1.85))
            dir_xy = np.array([math.cos(ang), math.sin(ang)], dtype=np.float64)
            dist = float(rng.uniform(0.68, 1.08)) * h_scale
            peak_add = float(rng.uniform(0.40, 0.62)) * h_scale
            extra_turns = 2 if rng.random() > 0.5 else -2
            wobble_amp = float(rng.uniform(0.70, 1.15))
        elif role == "arm_r":
            ang = float(rng.uniform(-1.85, -0.95))
            dir_xy = np.array([math.cos(ang), math.sin(ang)], dtype=np.float64)
            dist = float(rng.uniform(0.68, 1.08)) * h_scale
            peak_add = float(rng.uniform(0.40, 0.62)) * h_scale
            extra_turns = 2 if rng.random() > 0.5 else -2
            wobble_amp = float(rng.uniform(0.70, 1.15))
        elif role in ("leg_l", "leg_r"):
            side = 1.0 if role == "leg_l" else -1.0
            ang = side * float(rng.uniform(1.85, 2.65))
            dir_xy = np.array([math.cos(ang), math.sin(ang)], dtype=np.float64)
            dist = float(rng.uniform(0.44, 0.74)) * h_scale
            peak_add = float(rng.uniform(0.20, 0.34)) * h_scale
            extra_turns = 1 if rng.random() > 0.5 else -1
            wobble_amp = float(rng.uniform(0.45, 0.80))
        else:
            # Wings, tails, secondary heads, tendrils
            if r_len > 0.05:
                base_ang = math.atan2(radial[1], radial[0]) + float(rng.uniform(-0.40, 0.40))
            else:
                base_ang = float(rng.uniform(-math.pi, math.pi))
            dir_xy = np.array([math.cos(base_ang), math.sin(base_ang)], dtype=np.float64)
            dist = float(rng.uniform(0.58, 1.02)) * h_scale
            peak_add = float(rng.uniform(0.34, 0.56)) * h_scale
            extra_turns = 1 if rng.random() > 0.5 else -1
            wobble_amp = float(rng.uniform(0.55, 1.00))
        dx = float(dir_xy[0] * dist)
        dy = float(dir_xy[1] * dist)
        fracture_kick = np.array([dir_xy[0] * 0.095 * h_scale, dir_xy[1] * 0.095 * h_scale, 0.045 * h_scale])
        # Land around f56 (t ~ 0.70..0.76), single bounce f57..58, settled by f59 (t = 1.0)
        t_hit1 = float(rng.uniform(0.70, 0.76))
        t_hit2 = float(rng.uniform(0.92, 0.97))
        bounce_frac = 0.28

    return {
        "id": cluster_id,
        "role": role,
        "is_torso": is_torso,
        "c0": c0,
        "local_v": local_v,
        "axis": axis,
        "theta": theta,
        "extra_turns": extra_turns,
        "wobble_axis": wobble_axis,
        "wobble_amp": wobble_amp,
        "fracture_kick": fracture_kick,
        "squash_z": squash_z,
        "dx": dx,
        "dy": dy,
        "peak_add": peak_add,
        "t_hit1": t_hit1,
        "t_hit2": t_hit2,
        "bounce_frac": bounce_frac,
    }


def _eval_gib_cluster(plan: dict[str, Any], gib_t: float) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    """Evaluate a gib cluster at gib_t in [0, 1]. Returns (verts_world, center_world, R_world)."""
    t = max(0.0, min(1.0, float(gib_t)))
    t_hit1 = plan["t_hit1"]
    t_hit2 = plan["t_hit2"]
    is_torso = plan["is_torso"]

    # Immediate impact jolt / fracture kick on f48..50 (t in [0.0, 0.20]) that blends cleanly into flight
    jolt_env = math.exp(-t * 6.5) * (1.0 - t)
    u_rot_raw = min(1.0, (t + 0.055 * jolt_env) / max(t_hit2, 1e-4))
    u_rot = _smoothstep(u_rot_raw)
    total_angle = plan["theta"] + 2.0 * math.pi * float(plan["extra_turns"])
    R_main = _rodrigues(plan["axis"], total_angle * u_rot)
    # 3D tumbling wobble during flight (f51..56) that vanishes smoothly at rest (u=1)
    R_wob = _rodrigues(plan["wobble_axis"], plan["wobble_amp"] * math.sin(math.pi * u_rot))
    R = R_main @ R_wob

    # Impact compression / flatten on landing (keeps corpse strictly flat < 40% height)
    impact_u = _smoothstep((t - t_hit1 * 0.62) / max(1.0 - t_hit1 * 0.62, 1e-4))
    sz = 1.0 + (plan["squash_z"] - 1.0) * impact_u
    sxy = 1.0 + 0.24 * (1.0 - sz)

    v_rot = plan["local_v"] @ R.T
    v_rot[:, 0] *= sxy
    v_rot[:, 1] *= sxy
    v_rot[:, 2] *= sz

    # Exact floor contact height so EVERY vertex stays >= 0.000 m
    z_ground = -float(v_rot[:, 2].min())
    c0 = plan["c0"]
    z0 = max(float(c0[2]), z_ground)
    fk = plan["fracture_kick"]

    # Horizontal ballistic scatter: crisp initial fracture kick (f48..50) + fast arc + slide to rest by t_hit2
    h_u = min(1.0, t / max(t_hit2, 1e-4))
    h_prog = 1.0 - (1.0 - h_u) ** 1.65
    cx = float(c0[0]) + plan["dx"] * h_prog + float(fk[0]) * jolt_env
    cy = float(c0[1]) + plan["dy"] * h_prog + float(fk[1]) * jolt_env

    # Vertical trajectory:
    # - Torso: violent impact jolt + knee buckle collapse onto floor at t_hit1 + thud settle
    # - Severed limbs: sharp fracture pop + high parabolic flight (f51..56) + single crisp bounce (f57..58) + flat settle (f59..63)
    if t <= t_hit1:
        u = t / max(t_hit1, 1e-4)
        if is_torso:
            # Rapid knee-buckle collapse (gravity drop u^1.8)
            z_arc = z0 * (1.0 - u ** 1.85) + z_ground * (u ** 1.85) + float(fk[2]) * jolt_env
        else:
            z_lin = z0 * (1.0 - u) + z_ground * u
            z_arc = z_lin + 4.0 * plan["peak_add"] * u * (1.0 - u) + float(fk[2]) * jolt_env
    elif t <= t_hit2:
        u = (t - t_hit1) / max(t_hit2 - t_hit1, 1e-4)
        bounce_h = (0.075 if is_torso else plan["bounce_frac"] * plan["peak_add"])
        z_arc = z_ground + bounce_h * math.sin(math.pi * u)
    else:
        z_arc = z_ground

    cz = max(z_ground, z_arc)
    center = np.array([cx, cy, cz], dtype=np.float64)
    return v_rot + center, center, R


# ---------------------------------------------------------------------------
# Path A: Angularized 3D CC0 Import (Collapse + Planar + PSX Snap + Flat Normals)
# ---------------------------------------------------------------------------

def _import_3d_source(src_path: Path) -> list[bpy.types.Object]:
    ext = src_path.suffix.lower()
    before = set(bpy.data.objects)
    if ext == ".obj":
        bpy.ops.wm.obj_import(filepath=str(src_path))
    elif ext == ".fbx":
        bpy.ops.import_scene.fbx(filepath=str(src_path))
    elif ext in (".glb", ".gltf"):
        bpy.ops.import_scene.gltf(filepath=str(src_path))
    elif ext == ".dae":
        bpy.ops.wm.collada_import(filepath=str(src_path))
    elif ext == ".blend":
        with bpy.data.libraries.load(str(src_path), link=False) as (data_from, data_to):
            data_to.objects = list(data_from.objects)
        for obj in data_to.objects:
            if obj is not None and obj.name not in bpy.context.scene.collection.objects:
                bpy.context.scene.collection.objects.link(obj)
    else:
        raise ValueError(f"Unsupported 3D source format: {src_path}")
    return [o for o in bpy.data.objects if o not in before]


def _filter_mesh_objects(objs: list[bpy.types.Object], recipe: dict[str, Any]) -> list[bpy.types.Object]:
    includes = recipe.get("mesh_include") or []
    excludes = recipe.get("mesh_exclude") or []
    default_skip = ("camera", "light", "lamp", "sun", "ground", "floor", "plane", "backdrop", "icosphere_light")
    selected = []
    for o in objs:
        if o.type != "MESH" or o.data is None or len(o.data.polygons) == 0:
            continue
        lname = o.name.lower()
        if includes:
            if not any(re.search(pat, o.name, re.I) for pat in includes):
                continue
        else:
            if any(k == lname or lname.startswith(k + ".") for k in default_skip):
                continue
        if excludes and any(re.search(pat, o.name, re.I) for pat in excludes):
            continue
        selected.append(o)
    if not selected:
        selected = [o for o in objs if o.type == "MESH" and o.data and len(o.data.polygons) > 0]
    return selected


def _extract_blender_image_rgba(img: bpy.types.Image) -> np.ndarray | None:
    try:
        w, h = img.size[0], img.size[1]
        if w <= 0 or h <= 0:
            return None
        px = np.array(img.pixels[:], dtype=np.float32).reshape(h, w, 4)
        px = np.flipud(px)
        return np.rint(np.clip(px, 0.0, 1.0) * 255.0).astype(np.uint8)
    except Exception:
        return None


def _find_source_texture_rgba(
    mesh_objs: list[bpy.types.Object], recipe: dict[str, Any], source_dir: Path
) -> np.ndarray | None:
    if recipe.get("force_atlas"):
        return None
    explicit = recipe.get("source_texture")
    if explicit:
        tp = Path(explicit)
        if not tp.is_absolute():
            tp = (source_dir / tp).resolve()
        if tp.is_file():
            img = bpy.data.images.load(str(tp), check_existing=True)
            rgba = _extract_blender_image_rgba(img)
            if rgba is not None:
                return rgba
    for obj in mesh_objs:
        for slot in obj.material_slots:
            mat = slot.material
            if not mat or not mat.use_nodes or not mat.node_tree:
                continue
            for node in mat.node_tree.nodes:
                if node.type == "TEX_IMAGE" and node.image is not None:
                    rgba = _extract_blender_image_rgba(node.image)
                    if rgba is not None:
                        return rgba
    return None


def _deform_3d_psx(
    rest_pos: np.ndarray, frame_idx: int, attack_style: str = "lunge_bite", floating: bool = False
) -> tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray]:
    p = rest_pos.astype(np.float64).copy()
    lo = rest_pos.min(axis=0)
    hi = rest_pos.max(axis=0)
    span = np.maximum(hi - lo, 1e-4)
    z0 = float(lo[2])
    height = float(span[2])
    h = np.clip((rest_pos[:, 2] - z0) / height, 0.0, 1.0)
    y_norm = rest_pos[:, 1] / max(0.5 * float(span[1]), 0.12)
    x_norm = rest_pos[:, 0] / max(0.5 * float(span[0]), 0.12)

    w_body = np.ones_like(h) if floating else np.clip((h - 0.10) / 0.35, 0.0, 1.0) ** 1.4
    w_upper = np.clip((h - 0.42) / 0.40, 0.0, 1.0) ** 1.2
    w_right = np.clip((-y_norm - 0.25) / 0.65, 0.0, 1.0) * np.clip((h - 0.25) / 0.45, 0.0, 1.0)
    w_left = np.clip((y_norm - 0.25) / 0.65, 0.0, 1.0) * np.clip((h - 0.25) / 0.45, 0.0, 1.0)
    w_front = np.clip((x_norm - 0.15) / 0.70, 0.0, 1.0) * w_upper

    fw = frame_weights(frame_idx)
    idle_s, idle_c = fw["idle_s"], fw["idle_c"]
    tell, strike, stagger = fw["tell"], fw["strike"], fw["stagger"]

    breath = 0.025 * idle_c * w_body
    p[:, 0] += rest_pos[:, 0] * breath
    p[:, 1] += rest_pos[:, 1] * breath + 0.032 * height * idle_s * w_upper
    p[:, 2] += 0.045 * idle_s if floating else 0.014 * height * idle_c * w_body

    if tell > 0.0 or strike > 0.0:
        if attack_style in ("cleave_right", "double_claw"):
            yaw = math.radians(-26.0 * tell + 34.0 * strike) * w_upper
            pitch = math.radians(-14.0 * tell + 22.0 * strike) * w_body
            piv = np.array([0.0, 0.0, z0 + 0.35 * height])
            rel = p - piv
            cy, sy = np.cos(yaw), np.sin(yaw)
            rx = rel[:, 0] * cy - rel[:, 1] * sy
            ry = rel[:, 0] * sy + rel[:, 1] * cy
            rel[:, 0], rel[:, 1] = rx, ry
            cp, sp = np.cos(pitch), np.sin(pitch)
            px = rel[:, 0] * cp + rel[:, 2] * sp
            pz = -rel[:, 0] * sp + rel[:, 2] * cp
            rel[:, 0], rel[:, 2] = px, pz
            p = piv + rel
            p[:, 2] += (0.28 * height * tell - 0.16 * height * strike) * w_right
            p[:, 0] += (-0.12 * height * tell + 0.30 * height * strike) * w_right
            if attack_style == "double_claw":
                p[:, 2] += (0.24 * height * tell - 0.14 * height * strike) * w_left
                p[:, 0] += (-0.10 * height * tell + 0.26 * height * strike) * w_left
        else:
            p[:, 0] += (-0.18 * height * tell + 0.34 * height * strike) * w_body
            p[:, 2] += (0.10 * height * tell - 0.10 * height * strike) * w_upper
            p[:, 0] += 0.14 * height * strike * w_front
            p[:, 2] += 0.08 * height * tell * w_front

    if stagger > 0.0:
        p[:, 0] -= 0.22 * height * stagger * w_body
        p[:, 2] -= 0.09 * height * stagger * w_upper
        p[:, 1] += 0.06 * height * stagger * np.sin(h * math.pi)

    if fw["injured"] > 0.0:
        inj = fw["injured"]
        limp = fw["injured_limp"]
        stride = fw["injured_stride"]
        trem = fw["injured_tremble"]
        slash = fw["injured_slash"]
        twitch = fw["injured_twitch"]
        # Deep asymmetric wounded hunch + sharp hip/shoulder drop on crippled step + erratic twist
        pitch = math.radians(18.0 + 7.5 * limp) * w_body * inj
        roll = math.radians(12.0 + 8.5 * limp) * w_body * inj
        yaw = math.radians(-10.0 * stride + 14.0 * slash + 4.5 * trem) * w_upper * inj
        piv = np.array([0.0, 0.0, z0 + 0.28 * height])
        rel = p - piv
        # Pitch around Y (+X forward, +Z up)
        cp, sp = np.cos(pitch), np.sin(pitch)
        px = rel[:, 0] * cp + rel[:, 2] * sp
        pz = -rel[:, 0] * sp + rel[:, 2] * cp
        rel[:, 0], rel[:, 2] = px, pz
        # Roll around X (sharp sideways wounded drop)
        cr, sr = np.cos(roll), np.sin(roll)
        ry = rel[:, 1] * cr - rel[:, 2] * sr
        rz = rel[:, 1] * sr + rel[:, 2] * cr
        rel[:, 1], rel[:, 2] = ry, rz
        # Yaw twist + tremor
        cy, sy = np.cos(yaw), np.sin(yaw)
        rx = rel[:, 0] * cy - rel[:, 1] * sy
        ry2 = rel[:, 0] * sy + rel[:, 1] * cy
        rel[:, 0], rel[:, 1] = rx, ry2
        p = piv + rel

        # Distinct limb & head wounded masks
        w_head = np.clip((h - 0.70) / 0.24, 0.0, 1.0)
        w_leg_r = np.clip((-y_norm - 0.12) / 0.55, 0.0, 1.0) * np.clip((0.40 - h) / 0.30, 0.0, 1.0)
        w_leg_l = np.clip((y_norm - 0.12) / 0.55, 0.0, 1.0) * np.clip((0.40 - h) / 0.30, 0.0, 1.0)

        # Wounded hip sag & lateral lurch
        p[:, 2] -= (0.055 * height + 0.042 * height * limp) * w_body * inj
        p[:, 1] += (0.045 * height * limp - 0.015 * height) * w_body * inj
        # Drooping, trembling weapon arm (right) that still hacks/lunges erratically on slash
        p[:, 2] -= (0.18 * height - 0.24 * height * slash + 0.03 * height * trem) * w_right * inj
        p[:, 0] += (-0.04 * height + 0.26 * height * slash + 0.025 * height * trem) * w_right * inj
        # Crooked off-arm hanging for balance
        p[:, 2] -= (0.13 * height + 0.04 * height * limp) * w_left * inj
        p[:, 0] += (0.06 * height - 0.05 * height * stride) * w_left * inj
        # Crippled right leg dragging behind crookedly; left leg taking labored stride
        p[:, 0] -= (0.11 * height + 0.05 * height * limp) * w_leg_r * inj
        p[:, 1] -= 0.04 * height * w_leg_r * inj
        p[:, 0] += 0.09 * height * stride * w_leg_l * inj
        p[:, 2] += 0.035 * height * max(0.0, stride) * w_leg_l * inj
        # Erratic twitching, drooping head
        p[:, 2] -= (0.08 * height + 0.03 * height * limp) * w_head * inj
        p[:, 0] += (0.085 * height + 0.025 * height * twitch) * w_head * inj
        p[:, 1] += (0.055 * height * twitch + 0.028 * height * trem) * w_head * inj

    if not floating:
        if fw["injured"] > 0.0:
            z_min_cur = float(p[:, 2].min())
            if z_min_cur < 0.0:
                p[:, 2] -= z_min_cur
        else:
            p[:, 2] = np.maximum(p[:, 2], np.where(h < 0.08, 0.0, p[:, 2]))

    top_mask = h >= 0.72
    mid_mask = (h >= 0.45) & (h <= 0.75)
    head_m = p[top_mask].mean(axis=0) if np.any(top_mask) else np.array([0.0, 0.0, z0 + 0.85 * height])
    weak_m = p[mid_mask].mean(axis=0) if np.any(mid_mask) else np.array([0.05 * height, 0.0, z0 + 0.60 * height])
    front_idx = int(np.argmax(p[:, 0] - 0.25 * p[:, 1] + 0.25 * p[:, 2]))
    weapon_m = p[front_idx].copy()
    return p.astype(np.float32), head_m, weak_m, weapon_m


def build_from_cc0_3d_psx(
    recipe: dict[str, Any], out_dir: Path, source_dir: Path, tex_size: int = 256, max_tris_cap: int = PSX_MAX_TRIS_HARD
) -> tuple[dict[str, Any], Path, str]:
    """Path A (PSX Angularized): Decimate to ~650-850 tris, planar angularize, PSX grid-snap, flat normals."""
    _clear_scene()
    enemy_id = str(recipe["id"])
    src_rel = recipe.get("source_path") or recipe.get("source_file") or (recipe.get("source") or {}).get("source_path")
    if not src_rel:
        raise ValueError(f"Enemy '{enemy_id}' (cc0_3d) missing 'source_path'")
    src_path = Path(src_rel)
    if not src_path.is_absolute():
        src_path = (source_dir / src_path).resolve()
    if not src_path.is_file():
        raise FileNotFoundError(f"Enemy '{enemy_id}': 3D source not found: {src_path}")

    imported = _import_3d_source(src_path)
    mesh_objs = _filter_mesh_objects(imported, recipe)
    if not mesh_objs:
        raise ValueError(f"Enemy '{enemy_id}': no mesh objects found in {src_path}")

    src_tex_rgba = _find_source_texture_rgba(mesh_objs, recipe, source_dir)
    primary, secondary, bone, accent, pal = _resolve_finishes(recipe)
    seed = _stable_seed(enemy_id)

    depsgraph = bpy.context.evaluated_depsgraph_get()
    merged = bpy.data.meshes.new(f"{enemy_id}_psx_merged")
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")
    has_source_uv = False

    for obj in mesh_objs:
        eval_obj = obj.evaluated_get(depsgraph)
        me = eval_obj.to_mesh()
        if me is None or len(me.polygons) == 0:
            eval_obj.to_mesh_clear()
            continue
        me.transform(obj.matrix_world)
        src_uv = me.uv_layers.active.data if me.uv_layers.active else None
        if src_uv is not None:
            has_source_uv = True
        v_map = [bm.verts.new(v.co) for v in me.vertices]
        for poly in me.polygons:
            verts = [v_map[vi] for vi in poly.vertices]
            try:
                f = bm.faces.new(verts)
            except ValueError:
                continue
            if src_uv is not None:
                for loop, li in zip(f.loops, poly.loop_indices):
                    u, v = src_uv[li].uv
                    loop[uv_layer].uv = (float(u), float(v))
        eval_obj.to_mesh_clear()

    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bm.to_mesh(merged)
    bm.free()

    obj = bpy.data.objects.new(enemy_id, merged)
    bpy.context.scene.collection.objects.link(obj)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)

    # 1. Aggressive Saturn/PSX Collapse Decimation (target ~680 tris, cap <= 1200)
    target_tris = min(int(recipe.get("psx_target_tris", 720)), min(int(recipe.get("max_tris", max_tris_cap)), PSX_MAX_TRIS_HARD))
    for _ in range(5):
        cur_tris = len(obj.data.polygons)
        if cur_tris <= target_tris:
            break
        ratio = max(0.02, (target_tris / float(cur_tris)) * 0.94)
        mod = obj.modifiers.new("PSXCollapse", "DECIMATE")
        mod.decimate_type = "COLLAPSE"
        mod.ratio = ratio
        mod.use_collapse_triangulate = True
        bpy.ops.object.modifier_apply(modifier=mod.name)

    # 2. Planar angular collapse (flattens curved patches into crisp Saturn/PSX facets)
    planar_deg = float(recipe.get("psx_planar_deg", 14.0))
    if planar_deg > 0.0 and len(obj.data.polygons) > 320:
        mod_p = obj.modifiers.new("PSXPlanar", "DECIMATE")
        mod_p.decimate_type = "DISSOLVE"
        mod_p.angle_limit = math.radians(planar_deg)
        mod_p.use_dissolve_boundaries = False
        bpy.ops.object.modifier_apply(modifier=mod_p.name)
        mod_t = obj.modifiers.new("PSXTri", "TRIANGULATE")
        bpy.ops.object.modifier_apply(modifier=mod_t.name)

    # Final safety collapse if triangulation exceeded hard cap
    if len(obj.data.polygons) > max_tris_cap:
        mod = obj.modifiers.new("PSXHardCap", "DECIMATE")
        mod.decimate_type = "COLLAPSE"
        mod.ratio = max(0.05, (max_tris_cap / float(len(obj.data.polygons))) * 0.95)
        mod.use_collapse_triangulate = True
        bpy.ops.object.modifier_apply(modifier=mod.name)

    me = obj.data
    me.calc_loop_triangles()
    verts_raw = np.array([v.co[:] for v in me.vertices], dtype=np.float64)

    rot_deg = recipe.get("rotate_deg") or [0.0, 0.0, 0.0]
    yaw_deg = float(recipe.get("yaw_deg", 0.0))
    if recipe.get("flip_forward"):
        yaw_deg += 180.0
    R = _rot_matrix_xyz((rot_deg[0], rot_deg[1], rot_deg[2] + yaw_deg))
    verts_raw = verts_raw @ R.T

    lo = verts_raw.min(axis=0)
    hi = verts_raw.max(axis=0)
    cur_h = max(float(hi[2] - lo[2]), 1e-4)
    target_h = float(recipe.get("target_height_m", 1.75))
    floating = bool(recipe.get("floating", False))
    floating_z = float(recipe.get("floating_z_m", 0.28)) if floating else 0.0

    scale = target_h / cur_h
    cx = 0.5 * (lo[0] + hi[0])
    cy = 0.5 * (lo[1] + hi[1])
    verts_norm = np.empty_like(verts_raw)
    verts_norm[:, 0] = (verts_raw[:, 0] - cx) * scale
    verts_norm[:, 1] = (verts_raw[:, 1] - cy) * scale
    verts_norm[:, 2] = (verts_raw[:, 2] - lo[2]) * scale + floating_z

    # 3. Subtle PSX vertex-grid quantization (~1.5 cm) for crisp Saturn/PS1 angular snap
    snap_m = float(recipe.get("psx_grid_snap_m", 0.015))
    if snap_m > 0.0:
        verts_norm = np.rint(verts_norm / snap_m) * snap_m
        if not floating:
            verts_norm[:, 2] -= float(verts_norm[:, 2].min())

    uv_data = me.uv_layers.active.data if me.uv_layers.active else None
    use_source_skin = (src_tex_rgba is not None) and has_source_uv and (uv_data is not None)

    # Unroll vertices per triangle for crisp flat-faceted Saturn/PSX normals
    n_lt = len(me.loop_triangles)
    unrolled_v_src = np.empty(n_lt * 3, dtype=np.int32)
    uv_unrolled = np.empty((n_lt * 3, 2), dtype=np.float32)
    tris_unrolled = np.arange(n_lt * 3, dtype=np.int32).reshape(n_lt, 3)

    v_lo = verts_norm.min(axis=0)
    v_span = np.maximum(verts_norm.max(axis=0) - v_lo, 1e-4)
    for ti, lt in enumerate(me.loop_triangles):
        v_ids = lt.vertices
        unrolled_v_src[ti * 3 + 0] = v_ids[0]
        unrolled_v_src[ti * 3 + 1] = v_ids[1]
        unrolled_v_src[ti * 3 + 2] = v_ids[2]
        if use_source_skin and uv_data is not None:
            for k, li in enumerate(lt.loops):
                u, v = uv_data[li].uv
                uv_unrolled[ti * 3 + k] = (float(u), 1.0 - float(v))
        else:
            p0, p1, p2 = verts_norm[v_ids[0]], verts_norm[v_ids[1]], verts_norm[v_ids[2]]
            fn = np.cross(p1 - p0, p2 - p0)
            an = np.abs(fn)
            for k, p in enumerate((p0, p1, p2)):
                nx = (p[0] - v_lo[0]) / v_span[0]
                ny = (p[1] - v_lo[1]) / v_span[1]
                nz = (p[2] - v_lo[2]) / v_span[2]
                if an[2] >= an[0] and an[2] >= an[1]:
                    u, v = nx, ny
                elif an[0] >= an[1]:
                    u, v = ny, 1.0 - nz
                else:
                    u, v = nx, 1.0 - nz
                uv_unrolled[ti * 3 + k] = (float(u), float(v))

    if not use_source_skin:
        uv_unrolled = _map_uv_to_zone(uv_unrolled, "primary")

    # Author or grade crisp 128x128/256x256 RGB555 Bayer TGA skin
    if use_source_skin and src_tex_rgba is not None:
        skin_rgba = grade_psx_source_texture(
            src_tex_rgba, finish=primary, palette_override=pal, blend=0.32, seed=seed, target_size=tex_size
        )
    else:
        skin_rgba = author_psx_atlas(
            primary_finish=primary,
            secondary_finish=secondary,
            bone_finish=bone,
            accent_finish=accent,
            palette_override=pal,
            seed=seed,
            size=tex_size,
        )
    _, shader_rel = save_hashed_tga(out_dir / "skins", skin_rgba, prefix=enemy_id[:16])

    attack_style = str(recipe.get("attack_style") or "cleave_right")
    frames_pn: list[tuple[np.ndarray, np.ndarray]] = []
    eye3 = np.eye(3, dtype=np.float64)
    zero3 = np.zeros(3, dtype=np.float64)
    tag_head_f, tag_weak_f, tag_weap_f = [], [], []

    # Precompute vertex-region gib clusters on the unrolled triangles for frames 48..63
    rest_flat = verts_norm[unrolled_v_src].astype(np.float64)
    rest_lo = rest_flat.min(axis=0)
    rest_hi = rest_flat.max(axis=0)
    standing_h = max(float(rest_hi[2] - rest_lo[2]), 1e-4)
    half_y = max(0.5 * float(rest_hi[1] - rest_lo[1]), 0.12)
    tri_centers = rest_flat.reshape(n_lt, 3, 3).mean(axis=1)
    tri_hz = (tri_centers[:, 2] - float(rest_lo[2])) / standing_h
    tri_hy = tri_centers[:, 1] / half_y

    zone_names = ("head", "arm_l", "arm_r", "leg_l", "leg_r", "torso")
    zone_tri_indices: dict[str, list[int]] = {z: [] for z in zone_names}
    for ti in range(n_lt):
        hz = float(tri_hz[ti])
        hy = float(tri_hy[ti])
        if hz >= 0.74:
            zname = "head"
        elif hz < 0.34:
            zname = "leg_l" if hy >= 0.0 else "leg_r"
        elif hy >= 0.30:
            zname = "arm_l"
        elif hy <= -0.30:
            zname = "arm_r"
        else:
            zname = "torso"
        zone_tri_indices[zname].append(ti)

    gib_plans_3d: list[tuple[np.ndarray, dict[str, Any]]] = []
    gib_plan_by_zone: dict[str, dict[str, Any]] = {}
    for zname in zone_names:
        t_ids = zone_tri_indices[zname]
        if not t_ids:
            continue
        v_idx = np.concatenate([np.arange(ti * 3, ti * 3 + 3, dtype=np.int32) for ti in t_ids])
        plan = _make_gib_plan(zname, zname, rest_flat[v_idx], standing_h=standing_h, enemy_id=enemy_id)
        gib_plans_3d.append((v_idx, plan))
        gib_plan_by_zone[zname] = plan

    for f in range(NUM_FRAMES):
        if f < 48:
            pos_indexed, head_m, weak_m, weapon_m = _deform_3d_psx(
                verts_norm, f, attack_style=attack_style, floating=floating
            )
            pos_flat = pos_indexed[unrolled_v_src]
            norm_flat = _compute_flat_normals_unrolled(pos_flat)
            frames_pn.append((pos_flat, norm_flat))
            tag_head_f.append((head_m, eye3))
            tag_weak_f.append((weak_m, eye3))
            tag_weap_f.append((weapon_m, eye3))
        else:
            gib_t = frame_weights(f)["gib_t"]
            pos_flat_64 = np.empty_like(rest_flat)
            zone_centers: dict[str, tuple[np.ndarray, np.ndarray]] = {}
            for v_idx, plan in gib_plans_3d:
                vw, center, Rw = _eval_gib_cluster(plan, gib_t)
                pos_flat_64[v_idx] = vw
                zone_centers[plan["id"]] = (center, Rw)
            pos_flat = pos_flat_64.astype(np.float32)
            norm_flat = _compute_flat_normals_unrolled(pos_flat)
            frames_pn.append((pos_flat, norm_flat))

            fallback = zone_centers.get("torso") or next(iter(zone_centers.values()))
            tag_head_f.append(zone_centers.get("head", fallback))
            tag_weak_f.append(zone_centers.get("torso", fallback))
            tag_weap_f.append(zone_centers.get("arm_r", fallback))

    tags = [
        ("tag_origin", [(zero3, eye3)] * NUM_FRAMES),
        ("tag_head", tag_head_f),
        ("tag_weakpoint", tag_weak_f),
        ("tag_weapon", tag_weap_f),
    ]
    md3_path = out_dir / "models" / f"{enemy_id}.md3"
    summary = write_md3(
        md3_path,
        surfaces=[("enemy_body", shader_rel, uv_unrolled, tris_unrolled, frames_pn)],
        tags=tags,
        num_frames=NUM_FRAMES,
        frame_names=FRAME_NAMES,
        auto_split=True,
    )
    return summary, md3_path, shader_rel


# ---------------------------------------------------------------------------
# Path B: Pure Angular Sculpted Saturn / PSX Creature Builder
# ---------------------------------------------------------------------------

def build_from_sculpt_psx(
    recipe: dict[str, Any], out_dir: Path, tex_size: int = 256, max_tris_cap: int = PSX_MAX_TRIS_HARD
) -> tuple[dict[str, Any], Path, str]:
    """Path B (PSX Angular): Build articulated angular polyhedra with split flat normals."""
    enemy_id = str(recipe["id"])
    seed = _stable_seed(enemy_id)

    parts = recipe.get("parts")
    if not parts:
        parts = _archetype_parts(str(recipe.get("archetype") or "biped_brute"), recipe)

    part_by_id = {p["id"]: p for p in parts}
    part_meshes: list[tuple[dict[str, Any], np.ndarray, np.ndarray, np.ndarray]] = []
    uv_chunks, tri_chunks = [], []
    v_offset = 0

    for p in parts:
        v_loc, uv_loc, t_loc = build_angular_primitive(p)
        part_meshes.append((p, v_loc, uv_loc, t_loc))
        uv_chunks.append(uv_loc)
        tri_chunks.append(t_loc + v_offset)
        v_offset += len(v_loc)

    uv_all = np.vstack(uv_chunks).astype(np.float32)
    tris_all = np.vstack(tri_chunks).astype(np.int32)

    if len(tris_all) > max_tris_cap:
        raise ValueError(
            f"PSX enemy '{enemy_id}' generated {len(tris_all)} tris > {max_tris_cap} Saturn/PSX cap!"
        )

    def eval_world_transforms(f_idx: int) -> dict[str, tuple[np.ndarray, np.ndarray]]:
        cache: dict[str, tuple[np.ndarray, np.ndarray]] = {}

        def get_xform(pid: str) -> tuple[np.ndarray, np.ndarray]:
            if pid in cache:
                return cache[pid]
            p = part_by_id[pid]
            Rl, tl = _eval_part_transform(p, f_idx)
            parent_id = p.get("parent")
            if parent_id and parent_id in part_by_id:
                Rp, tp = get_xform(parent_id)
                Rw = Rp @ Rl
                tw = Rp @ tl + tp
            else:
                Rw, tw = Rl, tl
            cache[pid] = (Rw, tw)
            return Rw, tw

        for p in parts:
            get_xform(p["id"])
        return cache

    xf0 = eval_world_transforms(0)
    rest_all = np.vstack([v_loc @ xf0[p["id"]][0].T + xf0[p["id"]][1] for p, v_loc, _, _ in part_meshes])
    lo = rest_all.min(axis=0)
    hi = rest_all.max(axis=0)
    cur_h = max(float(hi[2] - lo[2]), 1e-4)
    target_h = float(recipe.get("target_height_m", 1.75))
    floating = bool(recipe.get("floating", str(recipe.get("archetype", "")).lower() == "floating_horror"))
    floating_z = float(recipe.get("floating_z_m", 0.28)) if floating else 0.0

    scale = target_h / cur_h
    cx = 0.5 * (lo[0] + hi[0])
    cy = 0.5 * (lo[1] + hi[1])
    z_floor = float(lo[2])

    head_id = next((p["id"] for p in parts if str(p.get("role", "")).lower() == "head" or "head" in p["id"].lower()), parts[0]["id"])
    weak_id = next((p["id"] for p in parts if str(p.get("role", "")).lower() == "weakpoint" or p.get("zone") == "weak_accent"), head_id)
    weap_id = next((p["id"] for p in parts if str(p.get("role", "")).lower() == "weapon" or any(k in p["id"].lower() for k in ("blade", "cleaver", "scythe", "claw", "jaw", "weapon"))), head_id)

    frames_pn: list[tuple[np.ndarray, np.ndarray]] = []
    eye3 = np.eye(3, dtype=np.float64)
    zero3 = np.zeros(3, dtype=np.float64)
    tag_head_f, tag_weak_f, tag_weap_f = [], [], []

    # Precompute rest-pose normalized part vertices & anatomical gib clusters for frames 48..63
    rest_part_verts: dict[str, np.ndarray] = {}
    part_v_slices: dict[str, tuple[int, int]] = {}
    v_cursor = 0
    for p, v_loc, _, _ in part_meshes:
        Rw, tw = xf0[p["id"]]
        vw = v_loc @ Rw.T + tw
        vw_n = np.empty_like(vw)
        vw_n[:, 0] = (vw[:, 0] - cx) * scale
        vw_n[:, 1] = (vw[:, 1] - cy) * scale
        vw_n[:, 2] = (vw[:, 2] - z_floor) * scale + floating_z
        rest_part_verts[p["id"]] = vw_n
        part_v_slices[p["id"]] = (v_cursor, v_cursor + len(vw_n))
        v_cursor += len(vw_n)

    rest_norm_all = np.vstack([rest_part_verts[p["id"]] for p, _, _, _ in part_meshes])
    if not floating:
        z_shift0 = float(rest_norm_all[:, 2].min())
        if abs(z_shift0) > 1e-9:
            for pid in rest_part_verts:
                rest_part_verts[pid][:, 2] -= z_shift0
            rest_norm_all[:, 2] -= z_shift0
    standing_h = max(float(rest_norm_all[:, 2].max() - rest_norm_all[:, 2].min()), 1e-4)

    detach_roles = {"head", "weapon", "arm_l", "arm_r", "leg_l", "leg_r", "wing", "tail"}

    def _cluster_for_part(pid: str) -> tuple[str, str]:
        p = part_by_id[pid]
        role = _classify_part_role(p)
        # Main body root (even if named e.g. 'head_body') stays in the torso collapse cluster
        if not p.get("parent") and role not in ("leg_l", "leg_r"):
            return "torso", "torso"
        # Weapons detach as their own flying angular gibs
        if role == "weapon":
            return pid, "weapon"
        # Walk up parent chain and keep the highest (closest-to-torso) detachable limb/head/tail/wing root
        # so e.g. skull+jaw and arm+hand tumble together as cohesive, readable chunks
        cur = pid
        visited: set[str] = set()
        best: tuple[str, str] | None = None
        while cur and cur not in visited:
            visited.add(cur)
            cp = part_by_id[cur]
            crole = _classify_part_role(cp)
            is_main_root = (not cp.get("parent")) and crole not in ("leg_l", "leg_r")
            if not is_main_root and crole in detach_roles:
                best = (cur, crole)
            cur = cp.get("parent")
        return best if best is not None else ("torso", "torso")

    part_to_cluster: dict[str, str] = {}
    cluster_roles: dict[str, str] = {}
    cluster_parts: dict[str, list[str]] = {}
    for p, _, _, _ in part_meshes:
        cid, crole = _cluster_for_part(p["id"])
        part_to_cluster[p["id"]] = cid
        cluster_roles[cid] = crole
        cluster_parts.setdefault(cid, []).append(p["id"])

    gib_plans_sculpt: dict[str, tuple[list[str], dict[str, Any]]] = {}
    for cid, pids in cluster_parts.items():
        c_verts = np.vstack([rest_part_verts[pid] for pid in pids])
        plan = _make_gib_plan(cid, cluster_roles[cid], c_verts, standing_h=standing_h, enemy_id=enemy_id)
        gib_plans_sculpt[cid] = (pids, plan)

    for f in range(NUM_FRAMES):
        if f < 48:
            xff = eval_world_transforms(f)
            f_chunks = []
            for p, v_loc, _, _ in part_meshes:
                Rw, tw = xff[p["id"]]
                vw = v_loc @ Rw.T + tw
                vw_n = np.empty_like(vw)
                vw_n[:, 0] = (vw[:, 0] - cx) * scale
                vw_n[:, 1] = (vw[:, 1] - cy) * scale
                vw_n[:, 2] = (vw[:, 2] - z_floor) * scale + floating_z
                f_chunks.append(vw_n)
            pos_f = np.vstack(f_chunks).astype(np.float32)
            z_ground_shift = 0.0
            if not floating and (f == 0 or 36 <= f <= 47):
                z_ground_shift = float(pos_f[:, 2].min())
                pos_f[:, 2] -= z_ground_shift
            elif floating and 36 <= f <= 47:
                z_min_cur = float(pos_f[:, 2].min())
                if z_min_cur < 0.05:
                    z_ground_shift = z_min_cur - 0.05
                    pos_f[:, 2] -= z_ground_shift
            # Pure per-triangle flat-faceted normals
            norm_f = _compute_flat_normals_unrolled(pos_f)
            frames_pn.append((pos_f, norm_f))

            for tid, bag in ((head_id, tag_head_f), (weak_id, tag_weak_f), (weap_id, tag_weap_f)):
                Rw, tw = xff[tid]
                orig = np.array(
                    [(tw[0] - cx) * scale, (tw[1] - cy) * scale, (tw[2] - z_floor) * scale + floating_z - z_ground_shift],
                    dtype=np.float64,
                )
                bag.append((orig, Rw))
        else:
            gib_t = frame_weights(f)["gib_t"]
            pos_f_64 = np.empty((v_cursor, 3), dtype=np.float64)
            cluster_pose: dict[str, tuple[np.ndarray, np.ndarray]] = {}
            for cid, (pids, plan) in gib_plans_sculpt.items():
                vw_cluster, center, Rw = _eval_gib_cluster(plan, gib_t)
                cluster_pose[cid] = (center, Rw)
                off = 0
                for pid in pids:
                    v0, v1 = part_v_slices[pid]
                    n_v = v1 - v0
                    pos_f_64[v0:v1] = vw_cluster[off : off + n_v]
                    off += n_v
            pos_f = pos_f_64.astype(np.float32)
            norm_f = _compute_flat_normals_unrolled(pos_f)
            frames_pn.append((pos_f, norm_f))

            for tid, bag in ((head_id, tag_head_f), (weak_id, tag_weak_f), (weap_id, tag_weap_f)):
                cid = part_to_cluster[tid]
                bag.append(cluster_pose[cid])

    primary, secondary, bone, accent, pal = _resolve_finishes(recipe)
    skin_rgba = author_psx_atlas(
        primary_finish=primary,
        secondary_finish=secondary,
        bone_finish=bone,
        accent_finish=accent,
        palette_override=pal,
        seed=seed,
        size=tex_size,
    )
    _, shader_rel = save_hashed_tga(out_dir / "skins", skin_rgba, prefix=enemy_id[:16])

    tags = [
        ("tag_origin", [(zero3, eye3)] * NUM_FRAMES),
        ("tag_head", tag_head_f),
        ("tag_weakpoint", tag_weak_f),
        ("tag_weapon", tag_weap_f),
    ]
    md3_path = out_dir / "models" / f"{enemy_id}.md3"
    summary = write_md3(
        md3_path,
        surfaces=[("enemy_body", shader_rel, uv_all, tris_all, frames_pn)],
        tags=tags,
        num_frames=NUM_FRAMES,
        frame_names=FRAME_NAMES,
        auto_split=True,
    )
    return summary, md3_path, shader_rel


# ---------------------------------------------------------------------------
# Entrypoint & Metadata Writer
# ---------------------------------------------------------------------------

def build_enemy(
    recipe: dict[str, Any], out_dir: Path, source_dir: Path, tex_size: int = 256, max_tris_cap: int = PSX_MAX_TRIS_HARD
) -> dict[str, Any]:
    enemy_id = str(recipe["id"])
    path_kind = str(recipe.get("build_path") or recipe.get("build_mode") or recipe.get("path") or "sculpt_from_2d").lower()
    floating = bool(recipe.get("floating", str(recipe.get("archetype", "")).lower() == "floating_horror"))

    if path_kind == "cc0_3d":
        summary, md3_path, shader_rel = build_from_cc0_3d_psx(
            recipe, out_dir, source_dir, tex_size=tex_size, max_tris_cap=max_tris_cap
        )
    elif path_kind in ("sculpt_from_2d", "psx_angular"):
        summary, md3_path, shader_rel = build_from_sculpt_psx(
            recipe, out_dir, tex_size=tex_size, max_tris_cap=max_tris_cap
        )
    else:
        raise ValueError(f"Enemy '{enemy_id}': unknown build_path '{path_kind}'")

    validation = validate_md3(md3_path, base_dir=out_dir, floating=floating, max_total_tris=max_tris_cap)
    md3_sha256 = hashlib.sha256(md3_path.read_bytes()).hexdigest()

    entry = {
        "id": enemy_id,
        "name": recipe.get("name", enemy_id.replace("_", " ").title()),
        "floor": recipe.get("floor", "Roamer"),
        "batch": recipe.get("batch", 1),
        "style": "saturn_psx_angular",
        "build_path": path_kind,
        "archetype": recipe.get("archetype"),
        "floating": floating,
        "target_height_m": float(recipe.get("target_height_m", 1.75)),
        "model": f"models/{enemy_id}.md3",
        "skin": shader_rel,
        "tex_size": tex_size,
        "frames": NUM_FRAMES,
        "fps": FPS,
        "attack_peak_frame": ATTACK_PEAK_FRAME,
        "clips": CLIPS,
        "tags": summary["tags"],
        "surfaces": summary["surfaces"],
        "triangles": summary["triangles"],
        "vertices": summary["vertices"],
        "bounds_rest_m": summary["bounds_rest_m"],
        "byte_size": summary["byte_size"],
        "validation": validation,
        "weak_point": recipe.get("weak_point", ""),
        "tell_pose": recipe.get("tell_pose", ""),
        "strike_pose": recipe.get("strike_pose", ""),
        "combat_behavior": recipe.get("combat_behavior", ""),
        "silhouette_notes": recipe.get("silhouette_notes", ""),
        "source": recipe.get("source") or {
            "source_id": recipe.get("source_id", ""),
            "title": recipe.get("source_title", ""),
            "author": recipe.get("source_author", ""),
            "url": recipe.get("source_url", ""),
            "license": recipe.get("license", "CC0 1.0"),
            "source_path": recipe.get("source_path", ""),
        },
        "md3_sha256": md3_sha256,
    }

    meta_dir = out_dir / "meta"
    meta_dir.mkdir(parents=True, exist_ok=True)
    meta_path = meta_dir / f"{enemy_id}.json"
    meta_path.write_text(json.dumps(entry, indent=2) + "\n", encoding="utf-8")
    print(
        f"[build_psx_enemy] OK {enemy_id} ({path_kind}): "
        f"{summary['triangles']} tris, {summary['surfaces']} surf, "
        f"frames={NUM_FRAMES}, h={validation['height_m']:.2f}m, z_min={validation['z_min_m']:.3f}m, tex={tex_size}px -> {md3_path.name}"
    )
    return entry


def parse_args(argv: list[str]) -> argparse.Namespace:
    if "--" in argv:
        argv = argv[argv.index("--") + 1 :]
    else:
        argv = []
    ap = argparse.ArgumentParser(description="Build Sega Saturn / PSX angular low-poly enemy MD3s in Blender 5.4")
    ap.add_argument("--recipe", type=str, help="Single enemy recipe JSON path")
    ap.add_argument("--recipes-dir", type=str, help="Directory of recipe JSON files (recursively globs *.json)")
    ap.add_argument("--roster", type=str, help="Roster JSON path containing 'enemies' list")
    ap.add_argument("--enemy-id", type=str, help="Filter to a single enemy id from --roster or --recipes-dir")
    ap.add_argument("--batch", type=int, help="Filter to batch number (1, 2, or 3)")
    ap.add_argument("--out-dir", type=str, default=str(THIS_DIR), help="Output root directory")
    ap.add_argument("--source-dir", type=str, default=str(THIS_DIR), help="Base dir for relative source_path")
    ap.add_argument("--tex-size", type=int, default=256, choices=(128, 256), help="PSX TGA texture size (128 or 256)")
    ap.add_argument("--max-tris", type=int, default=PSX_MAX_TRIS_HARD, help="Hard triangle cap (default 1200)")
    ap.add_argument("--merge-manifest", action="store_true", help="Merge meta/*.json into manifest.json after build")
    return ap.parse_args(argv)


def main() -> None:
    args = parse_args(sys.argv)
    out_dir = Path(args.out_dir).resolve()
    source_dir = Path(args.source_dir).resolve()
    max_tris_cap = min(int(args.max_tris), PSX_MAX_TRIS_HARD)

    recipes: list[dict[str, Any]] = []
    if args.recipe:
        doc = json.loads(Path(args.recipe).read_text(encoding="utf-8"))
        recipes = doc["enemies"] if ("enemies" in doc and isinstance(doc["enemies"], list)) else [doc]
    elif args.recipes_dir:
        rdir = Path(args.recipes_dir).resolve()
        for rp in sorted(rdir.rglob("*.json")):
            doc = json.loads(rp.read_text(encoding="utf-8"))
            if "enemies" in doc and isinstance(doc["enemies"], list):
                recipes.extend(doc["enemies"])
            else:
                recipes.append(doc)
    elif args.roster:
        doc = json.loads(Path(args.roster).read_text(encoding="utf-8"))
        recipes = list(doc.get("enemies") or [])
    else:
        raise SystemExit("Provide --recipe <file.json>, --recipes-dir <dir>, or --roster <roster.json>")

    # Dedicated runtime mimic and doppelganger assets are built by the props pack.
    recipes = [r for r in recipes if str(r.get("id")) not in {"special_mimic", "special_doppelganger"}]
    if args.enemy_id:
        recipes = [r for r in recipes if str(r.get("id")) == args.enemy_id]
    if args.batch is not None:
        recipes = [r for r in recipes if int(r.get("batch", 0)) == args.batch]

    if not recipes:
        raise SystemExit("No matching enemies found to build")

    for rec in recipes:
        build_enemy(rec, out_dir=out_dir, source_dir=source_dir, tex_size=args.tex_size, max_tris_cap=max_tris_cap)

    if args.merge_manifest:
        meta_dir = out_dir / "meta"
        entries = []
        if meta_dir.is_dir():
            for mp in sorted(meta_dir.glob("*.json")):
                entry = json.loads(mp.read_text(encoding="utf-8"))
                if entry.get("id") not in {"special_mimic", "special_doppelganger"}:
                    entries.append(entry)
        manifest = {
            "title": "Vesper Ossuary — Sega Saturn / PSX Angular Enemy Roster (MD3 v15)",
            "style": "saturn_psx_angular",
            "frames": NUM_FRAMES,
            "fps": FPS,
            "clips": CLIPS,
            "count": len(entries),
            "enemies": entries,
        }
        (out_dir / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
        print(f"[build_psx_enemy] Merged {len(entries)} entries -> {out_dir / 'manifest.json'}")


if __name__ == "__main__":
    main()
