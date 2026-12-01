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

NUM_FRAMES = 36
FPS = 15
CLIPS = {
    "rest": {"start": 0, "count": 1},
    "idle": {"start": 1, "count": 12},
    "tell_strike": {"start": 13, "count": 12},
    "stagger": {"start": 25, "count": 11},
}
ATTACK_PEAK_FRAME = 20
PSX_MAX_TRIS_HARD = 1200

FRAME_NAMES = (
    ["rest"]
    + [f"idle_{i:02d}" for i in range(1, 13)]
    + [f"tell_{i:02d}" for i in range(1, 7)]
    + [f"strike_{i:02d}" for i in range(1, 7)]
    + [f"stagger_{i:02d}" for i in range(1, 12)]
)


# ---------------------------------------------------------------------------
# Math, Envelopes & Flat-Facet Normal Splitting
# ---------------------------------------------------------------------------

def _smoothstep(t: float) -> float:
    t = max(0.0, min(1.0, float(t)))
    return t * t * (3.0 - 2.0 * t)


def frame_weights(f: int) -> dict[str, float]:
    """Canonical 36-frame animation channel weights (15 fps)."""
    if f == 0:
        return {"idle_s": 0.0, "idle_c": 0.0, "tell": 0.0, "strike": 0.0, "stagger": 0.0}
    if 1 <= f <= 12:
        phase = (f - 1) / 12.0 * 2.0 * math.pi
        return {
            "idle_s": math.sin(phase),
            "idle_c": 0.5 - 0.5 * math.cos(phase),
            "tell": 0.0,
            "strike": 0.0,
            "stagger": 0.0,
        }
    if 13 <= f <= 24:
        if f <= 18:
            t = _smoothstep((f - 12) / 6.0)
            return {"idle_s": 0.0, "idle_c": 0.0, "tell": t, "strike": 0.0, "stagger": 0.0}
        if f == 19:
            return {"idle_s": 0.0, "idle_c": 0.0, "tell": 0.35, "strike": 0.65, "stagger": 0.0}
        if f == 20:
            return {"idle_s": 0.0, "idle_c": 0.0, "tell": 0.0, "strike": 1.0, "stagger": 0.0}
        if f == 21:
            return {"idle_s": 0.0, "idle_c": 0.0, "tell": 0.0, "strike": 0.78, "stagger": 0.0}
        rec = _smoothstep((24 - f) / 3.0)
        return {"idle_s": 0.0, "idle_c": 0.0, "tell": 0.0, "strike": 0.55 * rec, "stagger": 0.0}
    if f <= 28:
        st = _smoothstep((f - 24) / 4.0)
    elif f <= 30:
        st = 1.0 - 0.12 * (f - 28)
    else:
        st = 0.76 * _smoothstep((35 - f) / 5.0)
    return {"idle_s": 0.0, "idle_c": 0.0, "tell": 0.0, "strike": 0.0, "stagger": st}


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
# Hierarchical FK Part Transform Evaluator
# ---------------------------------------------------------------------------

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

    R = _rot_matrix_xyz(tuple(base_rot + drot))
    return R, base_pos + dpos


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

    if not floating:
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

    for f in range(NUM_FRAMES):
        pos_indexed, head_m, weak_m, weapon_m = _deform_3d_psx(
            verts_norm, f, attack_style=attack_style, floating=floating
        )
        pos_flat = pos_indexed[unrolled_v_src]
        norm_flat = _compute_flat_normals_unrolled(pos_flat)
        frames_pn.append((pos_flat, norm_flat))
        tag_head_f.append((head_m, eye3))
        tag_weak_f.append((weak_m, eye3))
        tag_weap_f.append((weapon_m, eye3))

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

    for f in range(NUM_FRAMES):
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
        if not floating and f == 0:
            pos_f[:, 2] -= float(pos_f[:, 2].min())
        # Pure per-triangle flat-faceted normals
        norm_f = _compute_flat_normals_unrolled(pos_f)
        frames_pn.append((pos_f, norm_f))

        for tid, bag in ((head_id, tag_head_f), (weak_id, tag_weak_f), (weap_id, tag_weap_f)):
            Rw, tw = xff[tid]
            orig = np.array([(tw[0] - cx) * scale, (tw[1] - cy) * scale, (tw[2] - z_floor) * scale + floating_z], dtype=np.float64)
            bag.append((orig, Rw))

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
    }

    meta_dir = out_dir / "meta"
    meta_dir.mkdir(parents=True, exist_ok=True)
    meta_path = meta_dir / f"{enemy_id}.json"
    meta_path.write_text(json.dumps(entry, indent=2) + "\n", encoding="utf-8")
    print(
        f"[build_psx_enemy] OK {enemy_id} ({path_kind}): "
        f"{summary['triangles']} tris, {summary['surfaces']} surf, "
        f"h={validation['height_m']:.2f}m, z_min={validation['z_min_m']:.3f}m, tex={tex_size}px -> {md3_path.name}"
    )
    return entry


def parse_args(argv: list[str]) -> argparse.Namespace:
    if "--" in argv:
        argv = argv[argv.index("--") + 1 :]
    else:
        argv = []
    ap = argparse.ArgumentParser(description="Build Sega Saturn / PSX angular low-poly enemy MD3s in Blender 5.4")
    ap.add_argument("--recipe", type=str, help="Single enemy recipe JSON path")
    ap.add_argument("--roster", type=str, help="Roster JSON path containing 'enemies' list")
    ap.add_argument("--enemy-id", type=str, help="Filter to a single enemy id from --roster")
    ap.add_argument("--batch", type=int, help="Filter to batch number (1, 2, or 3) from --roster")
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
    elif args.roster:
        doc = json.loads(Path(args.roster).read_text(encoding="utf-8"))
        recipes = list(doc.get("enemies") or [])
    else:
        raise SystemExit("Provide --recipe <file.json> or --roster <roster.json>")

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
