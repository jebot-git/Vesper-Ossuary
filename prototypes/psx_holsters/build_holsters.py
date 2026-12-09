#!/usr/bin/env python3
"""Build Saturn/PSX low-poly MD3 player holsters & 256x256 RGB555+Bayer TGA skins.

Replaces primitive flat-shaded box holsters & brass hook geometry in native/controls_scene.cpp:
  1. models/holster_pistol.md3  + skins/holster_pistol.tga   (Curved oxblood/saddle leather revolver holster)
  2. models/holster_sword.md3   + skins/holster_sword.tga    (Angled sword frog & brass-locket scabbard throat)
  3. models/holster_longarm.md3 + skins/holster_longarm.tga  (Twin-strap rifle/polearm sling cradle with buckles)
  4. models/holster_lantern.md3 + skins/holster_lantern.tga  (Forged iron & tarnished brass lantern J-hook bracket)

Coordinate contract:
  - Authored in native Vesper engine metres (+X right, +Y up, -Z forward).
  - Converted via exact inverse of vesper::md3::Model direction(-y, z, -x) into MD3 space
    (+X forward, +Y left, +Z up @ 32 MD3 units/m).
  - Hip holsters (pistol, sword, longarm) are authored in Right-Hip (h=1) body space:
      -X = inward hip side (belt loop/backplate), +X = outward display side (buckles/flap/medallion).
      Left-Hip (h=0) mirrors cleanly across X (reflected=true in RelicWeapon::draw).
  - Lantern hook (holster_lantern) is authored in lanternHook() space:
      -X = trail sack mounting flank, tag_mount = (0, 0, 0) where pilgrim_lantern bail seats.
  - Every holster carries tag_origin = (0,0,0) and tag_mount = (0,0,0), <= 600 tris, 1 surface.

Usage:
    python3 prototypes/psx_holsters/build_holsters.py
"""
from __future__ import annotations

import hashlib
import json
import math
import struct
import sys
from pathlib import Path
from typing import Any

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

MAX_TRIS = 600
TEX_SIZE = 256

# Padded 2x2 UV quadrants in 256x256 skins/<name>.tga (top-down MD3 UV space)
# Each holster skin uses the same clean 4-zone atlas layout with bespoke pixel art per zone:
#   Q1 (TL): Primary leather (aged oxblood / stitched welt / laced sheath)
#   Q2 (TR): Secondary leather (dark oiled saddle leather / straps / dark lining)
#   Q3 (BL): Tarnished brass (chased lockets, roller buckles, rivets, chapes, studs)
#   Q4 (BR): Forged iron & chalky bone accent (top half iron, bottom half carved bone/stitch)
UV_ZONES: dict[str, tuple[float, float, float, float]] = {
    "oxblood": (0.020, 0.480, 0.020, 0.480),
    "saddle":  (0.520, 0.980, 0.020, 0.480),
    "brass":   (0.020, 0.480, 0.520, 0.980),
    "iron":    (0.520, 0.980, 0.520, 0.730),
    "bone":    (0.520, 0.980, 0.770, 0.980),
}


def engine_to_md3(pts: np.ndarray) -> np.ndarray:
    """Exact inverse of vesper::md3::Model direction(-y, z, -x). Proper rotation (det = +1)."""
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
# Procedural Low-Poly Mesh Builder (Engine Space: +X right, +Y up, -Z fwd)
# ---------------------------------------------------------------------------
class MeshBuilder:
    """Crisp Saturn/PSX faceted low-poly mesh builder with guaranteed outward CCW winding."""

    def __init__(self) -> None:
        self.verts: list[tuple[float, float, float]] = []
        self.norms: list[tuple[float, float, float]] = []
        self.uvs: list[tuple[float, float]] = []
        self.tris: list[tuple[int, int, int]] = []

    def _map_uv(self, zone: str, u: float, v: float) -> tuple[float, float]:
        u0, u1, v0, v1 = UV_ZONES[zone]
        return (u0 + (u1 - u0) * float(np.clip(u, 0.0, 1.0)),
                v0 + (v1 - v0) * float(np.clip(v, 0.0, 1.0)))

    def add_tri(
        self,
        p0: np.ndarray,
        p1: np.ndarray,
        p2: np.ndarray,
        zone: str,
        uv0: tuple[float, float] = (0.0, 0.0),
        uv1: tuple[float, float] = (1.0, 0.0),
        uv2: tuple[float, float] = (1.0, 1.0),
    ) -> None:
        a = np.asarray(p0, dtype=np.float64)
        b = np.asarray(p1, dtype=np.float64)
        c = np.asarray(p2, dtype=np.float64)
        n = np.cross(b - a, c - a)
        ln = float(np.linalg.norm(n))
        if ln < 1e-10:
            return
        n = n / ln
        base = len(self.verts)
        for pt, uv in ((a, uv0), (b, uv1), (c, uv2)):
            self.verts.append((float(pt[0]), float(pt[1]), float(pt[2])))
            self.norms.append((float(n[0]), float(n[1]), float(n[2])))
            self.uvs.append(self._map_uv(zone, uv[0], uv[1]))
        self.tris.append((base, base + 1, base + 2))

    def add_quad(
        self,
        p0: np.ndarray,
        p1: np.ndarray,
        p2: np.ndarray,
        p3: np.ndarray,
        zone: str,
        u0: float = 0.0,
        u1: float = 1.0,
        v0: float = 0.0,
        v1: float = 1.0,
    ) -> None:
        """Add a CCW quad (p0 -> p1 -> p2 -> p3) with crisp flat normal."""
        self.add_tri(p0, p1, p2, zone, (u0, v0), (u1, v0), (u1, v1))
        self.add_tri(p0, p2, p3, zone, (u0, v0), (u1, v1), (u0, v1))

    def add_box(
        self,
        center: tuple[float, float, float],
        half: tuple[float, float, float],
        zone: str,
        rot_x: float = 0.0,
        rot_y: float = 0.0,
        rot_z: float = 0.0,
    ) -> None:
        cx, cy, cz = center
        hx, hy, hz = half
        corners = np.array([
            [-hx, -hy, -hz], [+hx, -hy, -hz], [+hx, +hy, -hz], [-hx, +hy, -hz],
            [-hx, -hy, +hz], [+hx, -hy, +hz], [+hx, +hy, +hz], [-hx, +hy, +hz],
        ], dtype=np.float64)
        R = _euler_xyz(rot_x, rot_y, rot_z)
        pts = (corners @ R.T) + np.array([cx, cy, cz], dtype=np.float64)
        # 6 outward-facing CCW faces
        faces = (
            (0, 3, 2, 1),  # -Z (front)
            (4, 5, 6, 7),  # +Z (back)
            (0, 4, 7, 3),  # -X (left)
            (1, 2, 6, 5),  # +X (right)
            (3, 7, 6, 2),  # +Y (top)
            (0, 1, 5, 4),  # -Y (bottom)
        )
        for i0, i1, i2, i3 in faces:
            self.add_quad(pts[i0], pts[i1], pts[i2], pts[i3], zone)

    def add_bevel_plate(
        self,
        x_in: float,
        x_out: float,
        profile_yz: list[tuple[float, float]],
        zone: str,
    ) -> None:
        """Extrude a closed 2D polygon in (Y, Z) from x_in to x_out.

        profile_yz must be ordered CCW when viewed from +X (i.e. +Y up, +Z right -> area > 0 in (Z, Y)).
        """
        n = len(profile_yz)
        if n < 3:
            return
        # Ensure signed area in (z, y) is positive so +X face is outward CCW
        area2 = 0.0
        for i in range(n):
            y0, z0 = profile_yz[i]
            y1, z1 = profile_yz[(i + 1) % n]
            area2 += z0 * y1 - z1 * y0
        pts_yz = list(profile_yz) if area2 < 0 else list(reversed(profile_yz))
        # Let's verify cross product directly on a sample triangle for +X normal:
        # In (X, Y, Z), (0, dy1, dz1) x (0, dy2, dz2) = (dy1*dz2 - dz1*dy2, 0, 0).
        # So +X normal requires dy1*dz2 - dz1*dy2 > 0, i.e., area in (y, z) > 0!
        area_yz = 0.0
        for i in range(n):
            y0, z0 = profile_yz[i]
            y1, z1 = profile_yz[(i + 1) % n]
            area_yz += y0 * z1 - z0 * y1
        pts_yz = list(profile_yz) if area_yz > 0 else list(reversed(profile_yz))

        p_in = [np.array([x_in, y, z], dtype=np.float64) for (y, z) in pts_yz]
        p_out = [np.array([x_out, y, z], dtype=np.float64) for (y, z) in pts_yz]
        c_in = np.mean(p_in, axis=0)
        c_out = np.mean(p_out, axis=0)

        ys = [y for (y, _) in pts_yz]
        zs = [z for (_, z) in pts_yz]
        y_lo, y_hi = min(ys), max(ys)
        z_lo, z_hi = min(zs), max(zs)
        dy = max(y_hi - y_lo, 1e-5)
        dz = max(z_hi - z_lo, 1e-5)

        def fuv(pt: np.ndarray) -> tuple[float, float]:
            return ((pt[2] - z_lo) / dz, 1.0 - (pt[1] - y_lo) / dy)

        # +X cap (outward) and -X cap (outward)
        for i in range(n):
            j = (i + 1) % n
            self.add_tri(c_out, p_out[i], p_out[j], zone, fuv(c_out), fuv(p_out[i]), fuv(p_out[j]))
            self.add_tri(c_in, p_in[j], p_in[i], zone, fuv(c_in), fuv(p_in[j]), fuv(p_in[i]))
            # Perimeter wall (outward)
            u0 = i / n
            u1 = (i + 1) / n
            self.add_quad(p_out[i], p_in[i], p_in[j], p_out[j], zone, u0, u1, 0.1, 0.9)

    def add_hollow_sleeve(
        self,
        rings_outer: list[np.ndarray],
        rings_inner: list[np.ndarray],
        zone_outer: str,
        zone_inner: str,
        zone_rim: str,
        cap_top: bool = True,
        cap_bottom: bool = True,
        include_inner: bool = True,
    ) -> None:
        """Build a double-walled hollow sleeve from stacked closed rings (top to bottom).

        When include_inner=False (for external decorative collars/bands wrapped tightly over a sleeve),
        omits the occluded inner wall while keeping outward top/bottom bevel rims crisp and watertight.
        """
        num_rings = len(rings_outer)
        m = len(rings_outer[0])
        for r in range(num_rings - 1):
            v0 = r / max(num_rings - 1, 1)
            v1 = (r + 1) / max(num_rings - 1, 1)
            ro0, ro1 = rings_outer[r], rings_outer[r + 1]
            ri0, ri1 = rings_inner[r], rings_inner[r + 1]
            for i in range(m):
                j = (i + 1) % m
                u0, u1 = i / m, (i + 1) / m
                # Outer wall (outward normal)
                self.add_quad(ro0[i], ro1[i], ro1[j], ro0[j], zone_outer, u0, u1, v0, v1)
                if include_inner:
                    # Inner wall (inward normal into hollow channel)
                    self.add_quad(ri0[i], ri0[j], ri1[j], ri1[i], zone_inner, u0, u1, v0, v1)
        if cap_top:
            ro, ri = rings_outer[0], rings_inner[0]
            for i in range(m):
                j = (i + 1) % m
                u0, u1 = i / m, (i + 1) / m
                self.add_quad(ro[i], ro[j], ri[j], ri[i], zone_rim, u0, u1, 0.0, 0.25)
        if cap_bottom:
            ro, ri = rings_outer[-1], rings_inner[-1]
            for i in range(m):
                j = (i + 1) % m
                u0, u1 = i / m, (i + 1) / m
                self.add_quad(ro[i], ri[i], ri[j], ro[j], zone_rim, u0, u1, 0.75, 1.0)

    def add_rivet(
        self,
        pos: tuple[float, float, float],
        normal: tuple[float, float, float],
        radius: float,
        height: float,
        zone: str = "brass",
        sides: int = 5,
    ) -> None:
        """Low-poly faceted brass dome rivet / stud (2*sides tris -> 10 tris for 5-sided)."""
        c = np.asarray(pos, dtype=np.float64)
        n = np.asarray(normal, dtype=np.float64)
        n = n / max(float(np.linalg.norm(n)), 1e-8)
        ref = np.array([0.0, 1.0, 0.0]) if abs(n[1]) < 0.9 else np.array([1.0, 0.0, 0.0])
        t1 = np.cross(ref, n)
        t1 /= np.linalg.norm(t1)
        t2 = np.cross(n, t1)
        base_ring = []
        for i in range(sides):
            a = 2.0 * math.pi * i / sides
            base_ring.append(c + (t1 * math.cos(a) + t2 * math.sin(a)) * radius)
        apex = c + n * height
        for i in range(sides):
            j = (i + 1) % sides
            self.add_tri(base_ring[i], base_ring[j], apex, zone, (0.2, 0.2), (0.8, 0.2), (0.5, 0.85))

    def add_tube(
        self,
        spine: list[tuple[float, float, float]],
        radii: list[tuple[float, float]] | tuple[float, float],
        zone: str,
        sides: int = 6,
        closed_loop: bool = False,
        cap_ends: bool = True,
        up_hint: tuple[float, float, float] = (0.0, 1.0, 0.0),
    ) -> None:
        """Sweep a rectangular/elliptical cross-section along a 3D spine with parallel transport."""
        pts = [np.asarray(p, dtype=np.float64) for p in spine]
        n_pts = len(pts)
        if n_pts < 2:
            return
        if isinstance(radii, tuple):
            rad_list = [radii] * n_pts
        else:
            rad_list = list(radii)

        tangents = []
        for i in range(n_pts):
            if closed_loop:
                t = pts[(i + 1) % n_pts] - pts[(i - 1) % n_pts]
            elif i == 0:
                t = pts[1] - pts[0]
            elif i == n_pts - 1:
                t = pts[-1] - pts[-2]
            else:
                t = pts[i + 1] - pts[i - 1]
            ln = float(np.linalg.norm(t))
            tangents.append(t / max(ln, 1e-8))

        hint = np.asarray(up_hint, dtype=np.float64)
        if abs(float(np.dot(tangents[0], hint))) > 0.92:
            hint = np.array([1.0, 0.0, 0.0]) if abs(tangents[0][0]) < 0.9 else np.array([0.0, 0.0, 1.0])
        b1 = np.cross(hint, tangents[0])
        b1 /= max(float(np.linalg.norm(b1)), 1e-8)
        b2 = np.cross(tangents[0], b1)

        rings = []
        for i in range(n_pts):
            if i > 0:
                # Parallel transport b1 onto plane orthogonal to tangents[i]
                t = tangents[i]
                b1 = b1 - t * float(np.dot(b1, t))
                ln = float(np.linalg.norm(b1))
                if ln < 1e-6:
                    ref = np.array([0.0, 1.0, 0.0]) if abs(t[1]) < 0.9 else np.array([1.0, 0.0, 0.0])
                    b1 = np.cross(ref, t)
                    ln = float(np.linalg.norm(b1))
                b1 /= ln
                b2 = np.cross(t, b1)
            rx, ry = rad_list[i]
            ring = []
            for s in range(sides):
                a = 2.0 * math.pi * s / sides + (math.pi / sides if sides == 4 else 0.0)
                ring.append(pts[i] + b1 * (math.cos(a) * rx) + b2 * (math.sin(a) * ry))
            rings.append(ring)

        seg_count = n_pts if closed_loop else n_pts - 1
        for k in range(seg_count):
            r0 = rings[k]
            r1 = rings[(k + 1) % n_pts]
            v0 = k / max(seg_count, 1)
            v1 = (k + 1) / max(seg_count, 1)
            for s in range(sides):
                s2 = (s + 1) % sides
                u0, u1 = s / sides, (s + 1) / sides
                # Check winding: (r0[s2] - r0[s]) is +angle (around +tangent), (r1[s] - r0[s]) is +tangent.
                # angle x tangent = OUTWARD! So quad (r0[s], r0[s2], r1[s2], r1[s]) faces outward!
                self.add_quad(r0[s], r0[s2], r1[s2], r1[s], zone, u0, u1, v0, v1)

        if cap_ends and not closed_loop:
            c0 = pts[0]
            c1 = pts[-1]
            for s in range(sides):
                s2 = (s + 1) % sides
                self.add_tri(c0, rings[0][s2], rings[0][s], zone)
                self.add_tri(c1, rings[-1][s], rings[-1][s2], zone)

    def add_buckle(
        self,
        center: tuple[float, float, float],
        half_y: float,
        half_z: float,
        thick_x: float = 0.005,
        bar_w: float = 0.0045,
        zone: str = "brass",
    ) -> None:
        """Chunky Saturn/PSX tarnished brass roller buckle facing +X."""
        cx, cy, cz = center
        # Top & bottom horizontal bars
        self.add_box((cx, cy + half_y - bar_w * 0.5, cz), (thick_x, bar_w * 0.5, half_z), zone)
        self.add_box((cx, cy - half_y + bar_w * 0.5, cz), (thick_x, bar_w * 0.5, half_z), zone)
        # Front & rear vertical bars (roller)
        self.add_box((cx, cy, cz - half_z + bar_w * 0.5), (thick_x * 1.15, half_y, bar_w * 0.5), zone)
        self.add_box((cx, cy, cz + half_z - bar_w * 0.5), (thick_x, half_y, bar_w * 0.5), zone)
        # Central tongue pin
        self.add_box((cx + thick_x * 0.4, cy, cz), (thick_x * 0.45, bar_w * 0.38, half_z * 0.85), zone)

    def add_ring_loop(
        self,
        center: tuple[float, float, float],
        rx: float,
        ry: float,
        tube_r: float,
        normal_axis: str = "x",
        zone: str = "brass",
        segs: int = 8,
    ) -> None:
        """Low-poly tarnished brass O-ring / D-ring loop."""
        cx, cy, cz = center
        spine = []
        for i in range(segs):
            a = 2.0 * math.pi * i / segs
            ca, sa = math.cos(a), math.sin(a)
            if normal_axis == "x":
                spine.append((cx, cy + sa * ry, cz + ca * rx))
            elif normal_axis == "z":
                spine.append((cx + ca * rx, cy + sa * ry, cz))
            else:
                spine.append((cx + ca * rx, cy, cz + sa * ry))
        hint = (1.0, 0.0, 0.0) if normal_axis == "x" else (0.0, 0.0, 1.0) if normal_axis == "z" else (0.0, 1.0, 0.0)
        self.add_tube(spine, (tube_r, tube_r), zone, sides=4, closed_loop=True, cap_ends=False, up_hint=hint)

    def to_arrays(self) -> tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray]:
        pos = np.asarray(self.verts, dtype=np.float64)
        nrm = np.asarray(self.norms, dtype=np.float64)
        uv = np.asarray(self.uvs, dtype=np.float32)
        tris = np.asarray(self.tris, dtype=np.int32)
        return pos, nrm, uv, tris


def _euler_xyz(rx: float, ry: float, rz: float) -> np.ndarray:
    cx, sx = math.cos(rx), math.sin(rx)
    cy, sy = math.cos(ry), math.sin(ry)
    cz, sz = math.cos(rz), math.sin(rz)
    Rx = np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]], dtype=np.float64)
    Ry = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]], dtype=np.float64)
    Rz = np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]], dtype=np.float64)
    return Rz @ Ry @ Rx


def _oval_ring_ccw_top(
    cx: float,
    cz: float,
    rx: float,
    rz: float,
    y_fn,
    m: int = 8,
    front_pinch: float = 0.0,
) -> np.ndarray:
    """Create an (M, 3) ring ordered CCW when viewed from +Y (looking down).

    In Engine (+X right, +Y up, -Z forward), looking down from +Y:
    +X is right, -Z is up (north), +Z is down (south).
    CCW from +Y means angle advances from +X -> -Z -> -X -> +Z, i.e., x = rx*cos(a), z = -rz*sin(a)!
    Let's verify cross product: tangent along +a at a=0 is (0, 0, -1); going down (-Y) is (0, -1, 0).
    In add_hollow_sleeve: quad (ro0[i], ro1[i], ro1[j], ro0[j]):
    edge1 = ro1[i] - ro0[i] = (0, -1, 0)
    edge2 = ro1[j] - ro0[i] = (0, -1, -1)
    edge1 x edge2 = (0,-1,0) x (0,-1,-1) = (+1, 0, 0) = OUTWARD! Exact!
    """
    pts = np.zeros((m, 3), dtype=np.float64)
    for i in range(m):
        a = 2.0 * math.pi * i / m
        ca = math.cos(a)
        sa = math.sin(a)
        # Optional leather holster teardrop/welt pinch toward -Z front
        x_scale = 1.0 - front_pinch * max(0.0, sa) ** 1.6
        x = cx + rx * ca * x_scale
        z = cz - rz * sa
        y = float(y_fn(x, z))
        pts[i] = (x, y, z)
    return pts


# ---------------------------------------------------------------------------
# 1. PISTOL HOLSTER (`holster_pistol.md3`)
# ---------------------------------------------------------------------------
def build_holster_pistol() -> MeshBuilder:
    """Curved open-top oxblood/saddle leather cavalry revolver holster with brass bands, flap & studs.

    Clears ALL 6 pistols in holstered space (pitch=-pi/2 around tag_grip=(0,0,0)):
      - Cylinder/frame Y[-0.14,-0.04]: max X[-0.038,+0.039], Z[-0.155,+0.014]
      - Barrel         Y[-0.25,-0.14]: max X[-0.027,+0.028], Z[-0.150,-0.019]
      - Grip           Y[-0.03,+0.08]: completely unobstructed above angled mouth!
    """
    mb = MeshBuilder()

    # Angled leather pouch sleeve (4 stacked rings from top mouth down to open muzzle toe)
    # Mouth slopes down from front (-Z) to rear (+Z) so grip/trigger stay wide open!
    def y_mouth(x: float, z: float) -> float:
        t = np.clip((z - (-0.166)) / (0.026 - (-0.166)), 0.0, 1.0)
        return -0.024 - 0.030 * t

    ring_specs = [
        # (cz,   rx_in, rz_in, thick,  y_fn,                  pinch)
        (-0.070, 0.044, 0.096, 0.008, y_mouth,                0.10),  # Top angled mouth
        (-0.074, 0.044, 0.095, 0.008, lambda x, z: -0.095,    0.12),  # Cylinder bulge
        (-0.080, 0.038, 0.084, 0.008, lambda x, z: -0.168,    0.16),  # Barrel taper
        (-0.085, 0.032, 0.074, 0.008, lambda x, z: -0.244,    0.18),  # Open muzzle toe
    ]
    rings_out = []
    rings_in = []
    for cz, rxi, rzi, th, yfn, pinch in ring_specs:
        rings_in.append(_oval_ring_ccw_top(0.0, cz, rxi, rzi, yfn, m=8, front_pinch=pinch))
        rings_out.append(_oval_ring_ccw_top(0.0, cz, rxi + th, rzi + th, yfn, m=8, front_pinch=pinch))

    mb.add_hollow_sleeve(rings_out, rings_in, "oxblood", "saddle", "brass", cap_top=True, cap_bottom=True)

    # Tarnished brass mouth-reinforcement collar band around the angled top lip
    mouth_top = _oval_ring_ccw_top(0.0, -0.070, 0.0545, 0.1065, lambda x, z: y_mouth(x, z) + 0.003, m=8, front_pinch=0.10)
    mouth_bot = _oval_ring_ccw_top(0.0, -0.070, 0.0545, 0.1065, lambda x, z: y_mouth(x, z) - 0.017, m=8, front_pinch=0.10)
    mouth_in_t = _oval_ring_ccw_top(0.0, -0.070, 0.0445, 0.0965, lambda x, z: y_mouth(x, z) + 0.003, m=8, front_pinch=0.10)
    mouth_in_b = _oval_ring_ccw_top(0.0, -0.070, 0.0445, 0.0965, lambda x, z: y_mouth(x, z) - 0.017, m=8, front_pinch=0.10)
    mb.add_hollow_sleeve([mouth_top, mouth_bot], [mouth_in_t, mouth_in_b], "brass", "brass", "brass", include_inner=False)

    # Tarnished brass open muzzle-toe chape cuff (bottom Y = -0.248 .. -0.214)
    chape_top_o = _oval_ring_ccw_top(0.0, -0.083, 0.044, 0.086, lambda x, z: -0.214, m=8, front_pinch=0.17)
    chape_bot_o = _oval_ring_ccw_top(0.0, -0.085, 0.042, 0.084, lambda x, z: -0.248, m=8, front_pinch=0.18)
    chape_top_i = _oval_ring_ccw_top(0.0, -0.083, 0.038, 0.080, lambda x, z: -0.214, m=8, front_pinch=0.17)
    chape_bot_i = _oval_ring_ccw_top(0.0, -0.085, 0.031, 0.073, lambda x, z: -0.248, m=8, front_pinch=0.18)
    mb.add_hollow_sleeve([chape_top_o, chape_bot_o], [chape_top_i, chape_bot_i], "brass", "brass", "brass", include_inner=False)

    # Stitched front leather welt seam ridge along -Z (with 4 brass welt rivets)
    mb.add_box((0.0, -0.134, -0.174), (0.006, 0.095, 0.007), "saddle", rot_x=0.04)
    for ry in (-0.060, -0.108, -0.156, -0.200):
        mb.add_rivet((0.0, ry, -0.181), (0.0, 0.0, -1.0), 0.0055, 0.0038, "brass", sides=5)

    # High contoured oxblood leather back-skirt & waist belt-hanger on inward -X hip side
    back_profile = [
        (0.072, -0.105),
        (0.072, +0.035),
        (0.020, +0.052),
        (-0.080, +0.036),
        (-0.185, -0.004),
        (-0.210, -0.145),
        (-0.030, -0.152),
        (0.035, -0.130),
    ]
    mb.add_bevel_plate(-0.060, -0.050, back_profile, "saddle")

    # Stitched horizontal waist-belt loop tunnel behind back-skirt (-X)
    mb.add_box((-0.072, 0.036, -0.036), (0.005, 0.032, 0.062), "oxblood")
    mb.add_box((-0.065, 0.065, -0.036), (0.009, 0.006, 0.062), "oxblood")
    mb.add_box((-0.065, 0.007, -0.036), (0.009, 0.006, 0.062), "oxblood")

    # Scalloped curved saddle-leather outer decorative flap & Sam Browne brass stud on +X cheek
    flap_profile = [
        (-0.056, -0.135),
        (-0.068, -0.008),
        (-0.130, -0.015),
        (-0.158, -0.076),
        (-0.132, -0.138),
    ]
    mb.add_bevel_plate(0.049, 0.058, flap_profile, "saddle")
    # Raised tarnished brass Sam Browne stud + bone washer on outer flap apex
    mb.add_rivet((0.058, -0.138, -0.076), (1.0, 0.0, 0.0), 0.0095, 0.0045, "bone", sides=6)
    mb.add_rivet((0.062, -0.138, -0.076), (1.0, 0.0, 0.0), 0.0065, 0.0055, "brass", sides=6)

    # Raised tarnished brass infirmary cross emblem on outer +X cheek
    mb.add_box((0.060, -0.098, -0.074), (0.003, 0.022, 0.0055), "brass")
    mb.add_box((0.060, -0.096, -0.074), (0.003, 0.0055, 0.018), "brass")

    # Upper-rear brass D-ring retention lug on back-skirt (clears pistol grip completely)
    mb.add_box((-0.053, 0.054, 0.038), (0.006, 0.012, 0.012), "oxblood")
    mb.add_ring_loop((-0.046, 0.054, 0.048), 0.012, 0.012, 0.0032, normal_axis="x", zone="brass", segs=6)

    return mb


# ---------------------------------------------------------------------------
# 2. SWORD FROG & SCABBARD THROAT (`holster_sword.md3`)
# ---------------------------------------------------------------------------
def build_holster_sword() -> MeshBuilder:
    """Angled gothic-infirmary sword frog, chased brass locket throat & oxblood laced sheath.

    Clears ALL 6 swords in holstered space (pitch=-pi/2 around tag_grip=(0,0,0)):
      - Crossguard zone Y[-0.148,+0.040]: wide open! Frog hanger rides on inward -X hip side.
      - Blade channel   Y[-0.340,-0.148]: inner X[-0.021,+0.021], Z[-0.058,+0.078]
        clears every sword blade (max blade X[-0.012,+0.015], Z[-0.049,+0.072]).
    """
    mb = MeshBuilder()

    # Tapered hollow oxblood scabbard sheath sleeve (Y = -0.152 down to -0.338)
    sheath_specs = [
        # (cz,   rx_in, rz_in, thick,  y)
        (0.010, 0.021, 0.070, 0.0085, -0.152),
        (0.010, 0.020, 0.069, 0.0085, -0.235),
        (0.010, 0.019, 0.066, 0.0085, -0.336),
    ]
    rings_out = []
    rings_in = []
    for cz, rxi, rzi, th, y in sheath_specs:
        rings_in.append(_oval_ring_ccw_top(0.0, cz, rxi, rzi, lambda _x, _z, yy=y: yy, m=8))
        rings_out.append(_oval_ring_ccw_top(0.0, cz, rxi + th, rzi + th, lambda _x, _z, yy=y: yy, m=8))
    mb.add_hollow_sleeve(rings_out, rings_in, "oxblood", "saddle", "brass", cap_top=True, cap_bottom=True)

    # Flared Gothic Tarnished Brass Locket Throat (crowns mouth at Y = -0.148 .. -0.188)
    locket_o = [
        _oval_ring_ccw_top(0.0, 0.010, 0.0345, 0.085, lambda x, z: -0.148, m=8),
        _oval_ring_ccw_top(0.0, 0.010, 0.0315, 0.081, lambda x, z: -0.188, m=8),
    ]
    locket_i = [
        _oval_ring_ccw_top(0.0, 0.010, 0.0215, 0.070, lambda x, z: -0.148, m=8),
        _oval_ring_ccw_top(0.0, 0.010, 0.0285, 0.077, lambda x, z: -0.188, m=8),
    ]
    mb.add_hollow_sleeve(locket_o, locket_i, "brass", "brass", "brass", include_inner=False)

    # Gothic raised finial studs on front & back of brass locket
    mb.add_rivet((0.034, -0.168, 0.010), (1.0, 0.0, 0.0), 0.007, 0.005, "brass", sides=5)
    mb.add_rivet((0.0, -0.168, -0.075), (0.0, 0.0, -1.0), 0.006, 0.0045, "bone", sides=5)
    mb.add_rivet((0.0, -0.168, +0.095), (0.0, 0.0, +1.0), 0.006, 0.0045, "bone", sides=5)

    # Open Tarnished Brass Lower Chape Band (Y = -0.312 .. -0.342)
    chape_o = [
        _oval_ring_ccw_top(0.0, 0.010, 0.0315, 0.078, lambda x, z: -0.312, m=8),
        _oval_ring_ccw_top(0.0, 0.010, 0.0300, 0.076, lambda x, z: -0.342, m=8),
    ]
    chape_i = [
        _oval_ring_ccw_top(0.0, 0.010, 0.0270, 0.074, lambda x, z: -0.312, m=8),
        _oval_ring_ccw_top(0.0, 0.010, 0.0190, 0.065, lambda x, z: -0.342, m=8),
    ]
    mb.add_hollow_sleeve(chape_o, chape_i, "brass", "brass", "brass", include_inner=False)

    # Twin cinched dark-saddle leather binding straps wrapping the sheath + brass buckles on +X
    for sy in (-0.222, -0.284):
        band_o = [
            _oval_ring_ccw_top(0.0, 0.010, 0.0325, 0.081, lambda x, z, yy=sy + 0.012: yy, m=8),
            _oval_ring_ccw_top(0.0, 0.010, 0.0325, 0.081, lambda x, z, yy=sy - 0.012: yy, m=8),
        ]
        band_i = [
            _oval_ring_ccw_top(0.0, 0.010, 0.0280, 0.076, lambda x, z, yy=sy + 0.012: yy, m=8),
            _oval_ring_ccw_top(0.0, 0.010, 0.0280, 0.076, lambda x, z, yy=sy - 0.012: yy, m=8),
        ]
        mb.add_hollow_sleeve(band_o, band_i, "saddle", "saddle", "saddle", include_inner=False)
        mb.add_buckle((0.036, sy, 0.010), 0.015, 0.018, thick_x=0.0045, bar_w=0.004, zone="brass")

    # Upper Waist Belt Frog Yoke & Twin Angled Suspension Straps on inward -X hip side
    # Clears crossguards (which sit at X in [-0.025,+0.025], except hourhand_rapier basket on -X to -0.049)
    # Place hip belt-yoke plate at X = -0.058 .. -0.049 so even rapier basket clears cleanly!
    yoke_profile = [
        (0.068, -0.048),
        (0.068, +0.068),
        (0.010, +0.078),
        (-0.025, +0.060),
        (-0.025, -0.042),
        (0.010, -0.058),
    ]
    mb.add_bevel_plate(-0.060, -0.051, yoke_profile, "saddle")
    # Waist belt tunnel loop on back of yoke (-X)
    mb.add_box((-0.072, 0.036, 0.010), (0.0045, 0.028, 0.048), "oxblood")
    mb.add_box((-0.066, 0.061, 0.010), (0.007, 0.005, 0.048), "oxblood")
    mb.add_box((-0.066, 0.011, 0.010), (0.007, 0.005, 0.048), "oxblood")
    # Brass frog ring & yoke rivets
    mb.add_ring_loop((-0.051, 0.002, 0.010), 0.018, 0.018, 0.0038, normal_axis="x", zone="brass", segs=6)
    for rz in (-0.032, +0.052):
        mb.add_rivet((-0.050, 0.048, rz), (1.0, 0.0, 0.0), 0.005, 0.0035, "brass", sides=5)

    # Twin angled oxblood leather suspension straps descending directly from brass frog ring to locket (-X side)
    strap_front = [
        (-0.051, -0.005, +0.000),
        (-0.055, -0.088, -0.044),
        (-0.032, -0.168, -0.046),
    ]
    strap_rear = [
        (-0.051, -0.005, +0.020),
        (-0.055, -0.088, +0.064),
        (-0.032, -0.168, +0.066),
    ]
    mb.add_tube(strap_front, (0.0045, 0.012), "oxblood", sides=4, up_hint=(1.0, 0.0, 0.0))
    mb.add_tube(strap_rear, (0.0045, 0.012), "oxblood", sides=4, up_hint=(1.0, 0.0, 0.0))

    return mb


# ---------------------------------------------------------------------------
# 3. LONGARM SLING CRADLE (`holster_longarm.md3`)
# ---------------------------------------------------------------------------
def build_holster_longarm() -> MeshBuilder:
    """Twin-strap saddle-leather & tarnished-brass rifle/polearm sling cradle with roller buckles.

    Open top-and-bottom dual collar harness clearing BOTH:
      - All 6 Rifles (pitch=-pi/2):   X[-0.045,+0.044], Z[-0.157,+0.088]
      - All 6 Polearms (pitch=+pi/2): X[-0.030,+0.030], Z[-0.030,+0.044]
    """
    mb = MeshBuilder()

    # Reinforced vertical hip harness backplate on inward -X side
    plate_profile = [
        (0.074, -0.125),
        (0.074, +0.068),
        (0.018, +0.086),
        (-0.185, +0.082),
        (-0.244, +0.052),
        (-0.244, -0.118),
        (-0.185, -0.150),
        (0.018, -0.148),
    ]
    mb.add_bevel_plate(-0.063, -0.051, plate_profile, "oxblood")

    # Twin stitched hip belt loops on back of backplate (-X)
    for lz in (-0.072, +0.020):
        mb.add_box((-0.071, 0.038, lz), (0.0085, 0.028, 0.020), "saddle")

    # Upper & Lower Wide Hollow Cradle Strap Collars (inner channel clears X +-0.049, Z[-0.163,+0.095])
    collar_specs = [
        # (y_top, y_bot, cz, rx_in, rz_in, thick)
        (-0.018, -0.058, -0.034, 0.049, 0.130, 0.008),  # Upper collar
        (-0.172, -0.212, -0.038, 0.049, 0.124, 0.008),  # Lower collar
    ]
    for yt, yb, cz, rxi, rzi, th in collar_specs:
        ro = [
            _oval_ring_ccw_top(0.0, cz, rxi + th, rzi + th, lambda x, z, yy=yt: yy, m=8),
            _oval_ring_ccw_top(0.0, cz, rxi + th, rzi + th, lambda x, z, yy=yb: yy, m=8),
        ]
        ri = [
            _oval_ring_ccw_top(0.0, cz, rxi, rzi, lambda x, z, yy=yt: yy, m=8),
            _oval_ring_ccw_top(0.0, cz, rxi, rzi, lambda x, z, yy=yb: yy, m=8),
        ]
        mb.add_hollow_sleeve(ro, ri, "saddle", "oxblood", "saddle")
        # Prominent tarnished brass roller buckle & strap keeper on outer +X face
        ym = 0.5 * (yt + yb)
        mb.add_buckle((0.060, ym, cz), 0.022, 0.024, thick_x=0.005, bar_w=0.0045, zone="brass")
        mb.add_box((0.058, ym, cz + 0.036), (0.005, 0.021, 0.008), "oxblood")

    # Crossed Diagonal X-Harness Straps on outer +X side linking upper & lower collars
    mb.add_tube(
        [(0.057, -0.038, -0.102), (0.057, -0.192, +0.028)],
        (0.0045, 0.011),
        "oxblood",
        sides=4,
        up_hint=(1.0, 0.0, 0.0),
    )
    mb.add_tube(
        [(0.057, -0.038, +0.028), (0.057, -0.192, -0.102)],
        (0.0045, 0.011),
        "oxblood",
        sides=4,
        up_hint=(1.0, 0.0, 0.0),
    )
    # Central tarnished brass harness O-ring + bone boss stud where X-straps cross
    mb.add_ring_loop((0.063, -0.115, -0.036), 0.024, 0.024, 0.0045, normal_axis="x", zone="brass", segs=6)
    mb.add_rivet((0.061, -0.115, -0.036), (1.0, 0.0, 0.0), 0.009, 0.005, "bone", sides=5)

    # Top & Bottom Tarnished Brass Suspension D-Rings + leather lug tabs
    mb.add_box((-0.055, 0.072, -0.034), (0.007, 0.014, 0.020), "saddle")
    mb.add_ring_loop((-0.048, 0.084, -0.034), 0.016, 0.015, 0.0038, normal_axis="x", zone="brass", segs=6)

    mb.add_box((-0.055, -0.242, -0.038), (0.007, 0.014, 0.020), "saddle")
    mb.add_ring_loop((-0.048, -0.254, -0.038), 0.016, 0.015, 0.0038, normal_axis="x", zone="brass", segs=6)

    # Corner brass rivets on outer straps
    for ry, rz in ((-0.038, -0.105), (-0.038, +0.036), (-0.192, -0.105), (-0.192, +0.032)):
        mb.add_rivet((0.058, ry, rz), (1.0, 0.0, 0.0), 0.005, 0.0038, "brass", sides=5)

    return mb


# ---------------------------------------------------------------------------
# 4. LANTERN HOOK BRACKET (`holster_lantern.md3`)
# ---------------------------------------------------------------------------
def build_holster_lantern() -> MeshBuilder:
    """Forged-iron & tarnished-brass gothic lantern J-hook bracket anchored to trail sack flank.

    Mounted at lanternHook() (right side of trail sack):
      - Back escutcheon pad at X = -0.062 .. -0.048 flushes against trail sack right side.
      - pilgrim_lantern bail wire sits in Z = 0 plane (X[-0.030,+0.030], Y[-0.020,+0.013])
        with tag_grip = (0,0,0), and lantern dome hangs below Y = -0.025.
      - Upper cantilever arches ABOVE bail (+0.026) and sweeps down behind Z = +0.015 into a
        brass J-hook cradle saddle right under tag_mount = (0,0,0) with upturned front finial!
    """
    mb = MeshBuilder()

    # Shield-shaped stitched oxblood leather mounting pad against trail sack (-X)
    pad_profile = [
        (0.044, -0.024),
        (0.044, +0.024),
        (0.014, +0.029),
        (-0.022, +0.025),
        (-0.046, 0.000),
        (-0.022, -0.025),
        (0.014, -0.029),
    ]
    mb.add_bevel_plate(-0.062, -0.054, pad_profile, "oxblood")

    # Hammered forged-iron inner escutcheon backplate layered over leather pad
    iron_profile = [
        (0.036, -0.017),
        (0.036, +0.017),
        (0.008, +0.021),
        (-0.020, +0.018),
        (-0.037, 0.000),
        (-0.020, -0.018),
        (0.008, -0.021),
    ]
    mb.add_bevel_plate(-0.054, -0.047, iron_profile, "iron")

    # 4 tarnished brass mounting rivets on the escutcheon
    for ry, rz in ((0.028, -0.012), (0.028, +0.012), (-0.016, -0.012), (-0.016, +0.012)):
        mb.add_rivet((-0.047, ry, rz), (1.0, 0.0, 0.0), 0.0042, 0.0032, "brass", sides=5)

    # Top stitched leather sack-strap lug tab & brass keeper bar
    mb.add_box((-0.056, 0.052, 0.0), (0.006, 0.012, 0.013), "saddle")
    mb.add_box((-0.055, 0.045, 0.0), (0.0075, 0.004, 0.015), "brass")

    # Forged-iron upper gothic cantilever arch arm (clears bail top Y=+0.013 and stays behind Z=+0.015)
    upper_arm = [
        (-0.049, +0.022, +0.004),
        (-0.032, +0.031, +0.010),
        (-0.012, +0.030, +0.015),
        (+0.000, +0.020, +0.016),
        (+0.000, +0.002, +0.015),
    ]
    mb.add_tube(upper_arm, (0.0058, 0.0052), "iron", sides=6, up_hint=(0.0, 1.0, 0.0))

    # Forged-iron decorative lower S-scroll brace (stays at Z=+0.015, totally clear of lantern dome)
    lower_scroll = [
        (-0.049, -0.026, +0.008),
        (-0.038, -0.028, +0.015),
        (-0.022, -0.016, +0.016),
        (-0.008, -0.008, +0.015),
        (+0.000, -0.006, +0.015),
    ]
    mb.add_tube(lower_scroll, (0.0042, 0.0042), "iron", sides=5, up_hint=(0.0, 1.0, 0.0))

    # Chased tarnished-brass neck collar joining forged iron arm to J-hook
    mb.add_box((0.000, +0.006, +0.015), (0.0085, 0.0055, 0.0080), "brass")

    # Tarnished-brass curved J-hook saddle cradling tag_mount=(0,0,0) with upturned front finial!
    # Bail wire rests cleanly in the curve at (0, -0.011, 0) between Z=+0.015 (spine) and Z=-0.017 (tip).
    j_hook = [
        (0.000, +0.004, +0.015),
        (0.000, -0.008, +0.013),
        (0.000, -0.014, +0.004),
        (0.000, -0.013, -0.007),
        (0.000, -0.004, -0.015),
        (0.000, +0.011, -0.018),
        (0.000, +0.017, -0.014),
    ]
    j_radii = [
        (0.0058, 0.0050),
        (0.0062, 0.0052),
        (0.0072, 0.0055),  # Broad saddle seat directly under bail wire
        (0.0064, 0.0050),
        (0.0055, 0.0048),
        (0.0048, 0.0045),
        (0.0042, 0.0040),
    ]
    mb.add_tube(j_hook, j_radii, "brass", sides=6, up_hint=(1.0, 0.0, 0.0))

    # Faceted brass acorn finial cap at the upturned J-hook tip
    mb.add_box((0.000, +0.018, -0.014), (0.0062, 0.0062, 0.0062), "brass", rot_x=0.45, rot_y=0.78)
    mb.add_rivet((0.000, +0.023, -0.013), (0.0, 1.0, 0.1), 0.0040, 0.0048, "bone", sides=5)

    # Decorative wrought-iron top crest curl over the cantilever shoulder
    crest_curl = [
        (-0.047, +0.032, +0.004),
        (-0.038, +0.041, +0.008),
        (-0.024, +0.039, +0.011),
        (-0.018, +0.031, +0.012),
    ]
    mb.add_tube(crest_curl, (0.0030, 0.0030), "iron", sides=4, up_hint=(0.0, 1.0, 0.0))

    return mb


# ---------------------------------------------------------------------------
# 256x256 Uncompressed 32-bit RGB555 + 4x4 Bayer TGA Skin Painter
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
    """Write uncompressed 32-bit top-down BGRA TGA (origin top-left bit 0x20 + 8-bit alpha 0x08)."""
    h, w, _ = rgb_u8.shape
    rgba = np.empty((h, w, 4), dtype=np.uint8)
    rgba[..., 0] = rgb_u8[..., 2]
    rgba[..., 1] = rgb_u8[..., 1]
    rgba[..., 2] = rgb_u8[..., 0]
    rgba[..., 3] = 255
    hdr = struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, w, h, 32, 0x28)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(hdr + rgba.tobytes())


def paint_holster_tga(out_path: Path, variant: str, seed: int) -> None:
    """Paint a crisp Saturn/PSX 256x256 RGB555 + 4x4 Bayer leather/brass/iron/bone atlas."""
    size = TEX_SIZE
    half = size // 2
    qtr = size // 4
    rng = np.random.default_rng(seed)
    atlas = np.zeros((size, size, 3), dtype=np.float32)

    yy, xx = np.mgrid[0:half, 0:half].astype(np.float32)
    u, v = xx / half, yy / half

    # --- Q1 (Top-Left): Aged Oxblood Leather with subtle horizontal edge burnishing & fine stitching ---
    n_ox = _fbm(half, half, rng, ((8, 8, 0.45), (16, 16, 0.30), (32, 32, 0.25)))
    grain = _fbm(half, half, rng, ((32, 32, 0.55), (64, 64, 0.45)))
    grit = rng.random((half, half), dtype=np.float32)
    v_edge = np.minimum(v, 1.0 - v)
    border_dark = (v_edge < 0.075).astype(np.float32)
    # Fine horizontal stitch tracks along top & bottom edges (wraps cleanly around cylindrical sleeves!)
    stitch_line = (np.abs(v_edge - 0.105) < 0.008)
    dash = ((xx.astype(np.int32) // 4) % 2) == 0
    stitch = (stitch_line & dash).astype(np.float32)

    # Variant-specific leather embossing / subtle tooling detail
    extra_groove = np.zeros((half, half), dtype=np.float32)
    if variant == "holster_sword":
        # Fine dark-burnished lacing chevrons across sheath leather
        lace = (np.abs(((u * 8.0 + v * 6.0) % 1.0) - 0.5) < 0.04) | (
            np.abs(((u * 8.0 - v * 6.0) % 1.0) - 0.5) < 0.04
        )
        center_band = (np.abs(v - 0.50) < 0.22)
        extra_groove = (lace & center_band).astype(np.float32) * 0.42
    elif variant == "holster_pistol":
        # Subtle gothic tooled diamond band along mid-body
        diag = (np.abs(((u * 6.0 + v * 6.0) % 1.0) - 0.5) < 0.03) & (v_edge > 0.18)
        extra_groove = diag.astype(np.float32) * 0.36
    elif variant == "holster_longarm":
        # Twin vertical harness crease grooves
        ribs = (np.abs(v - 0.32) < 0.014) | (np.abs(v - 0.68) < 0.014)
        extra_groove = ribs.astype(np.float32) * 0.42
    else:
        # Riveted pad subtle cross-crease
        pad_seam = (np.abs(u - 0.50) < 0.012) | (np.abs(v - 0.50) < 0.012)
        extra_groove = pad_seam.astype(np.float32) * 0.35

    ox_dark = np.array([0.13, 0.038, 0.042], dtype=np.float32)
    ox_base = np.array([0.44, 0.115, 0.120], dtype=np.float32)
    ox_worn = np.array([0.55, 0.205, 0.168], dtype=np.float32)
    thread = np.array([0.74, 0.65, 0.48], dtype=np.float32)

    sh = np.clip(0.50 + (n_ox - 0.5) * 0.34 + (grain - 0.5) * 0.24 + (grit - 0.5) * 0.09, 0.0, 1.0)
    col = ox_dark * (1.0 - sh[..., None]) + ox_base * (1.26 * sh[..., None])
    worn_mask = np.clip((sh - 0.68) * 2.4, 0.0, 1.0)[..., None]
    col = col * (1.0 - worn_mask * 0.45) + ox_worn * (worn_mask * 0.45)
    col = col * (1.0 - border_dark[..., None] * 0.45) + ox_dark * (border_dark[..., None] * 0.45)
    col = col * (1.0 - extra_groove[..., None]) + ox_dark * extra_groove[..., None]
    col = col * (1.0 - stitch[..., None] * 0.56) + thread * (stitch[..., None] * 0.56)
    atlas[0:half, 0:half] = quantize_rgb555_bayer(np.clip(col, 0.0, 1.0), dither_amt=0.064)

    # --- Q2 (Top-Right): Dark Oiled Saddle Leather (straps, welts, flaps, inner lining) ---
    n_sd = _fbm(half, half, rng, ((8, 16, 0.45), (16, 32, 0.35), (48, 48, 0.20)))
    grit = rng.random((half, half), dtype=np.float32)
    strap_edge = ((v < 0.08) | (v > 0.92)).astype(np.float32)
    st_track = ((np.abs(v - 0.13) < 0.009) | (np.abs(v - 0.87) < 0.009)) & (((xx.astype(np.int32) // 4) % 2) == 0)
    sd_dark = np.array([0.09, 0.055, 0.038], dtype=np.float32)
    sd_base = np.array([0.30, 0.180, 0.108], dtype=np.float32)
    sd_hi = np.array([0.45, 0.290, 0.178], dtype=np.float32)
    ssh = np.clip(0.52 + (n_sd - 0.5) * 0.36 + (grit - 0.5) * 0.09, 0.0, 1.0)
    col = sd_dark * (1.0 - ssh[..., None]) + sd_base * (1.28 * ssh[..., None])
    hi_m = np.clip((ssh - 0.66) * 2.2, 0.0, 1.0)[..., None]
    col = col * (1.0 - hi_m * 0.42) + sd_hi * (hi_m * 0.42)
    col = col * (1.0 - strap_edge[..., None] * 0.50) + sd_dark * (strap_edge[..., None] * 0.50)
    col = col * (1.0 - st_track[..., None].astype(np.float32) * 0.54) + thread * (st_track[..., None].astype(np.float32) * 0.54)
    atlas[0:half, half:size] = quantize_rgb555_bayer(np.clip(col, 0.0, 1.0), dither_amt=0.062)

    # --- Q3 (Bottom-Left): Tarnished Chased Brass (buckles, lockets, chapes, rivets) ---
    n_br = _fbm(half, half, rng, ((8, 8, 0.45), (20, 20, 0.35), (40, 40, 0.20)))
    patina = _fbm(half, half, rng, ((12, 12, 0.60), (24, 24, 0.40)))
    grit = rng.random((half, half), dtype=np.float32)
    bevel_hi = ((np.abs(v - 0.14) < 0.045) | (np.abs(v - 0.86) < 0.045)).astype(np.float32)
    chased = ((np.abs(v - 0.50) < 0.025) & (((xx.astype(np.int32) // 6) % 2) == 0)).astype(np.float32)
    br_dark = np.array([0.24, 0.17, 0.065], dtype=np.float32)
    br_base = np.array([0.66, 0.51, 0.21], dtype=np.float32)
    br_spec = np.array([0.92, 0.81, 0.46], dtype=np.float32)
    verdigris = np.array([0.22, 0.34, 0.29], dtype=np.float32)
    bsh = np.clip(0.54 + (n_br - 0.5) * 0.34 + 0.18 * np.sin((v * 2.0 + u * 0.4) * math.pi) + (grit - 0.5) * 0.08, 0.0, 1.0)
    col = br_dark * (1.0 - bsh[..., None]) + br_base * (1.22 * bsh[..., None])
    spec_m = np.clip(bevel_hi * 0.65 + np.clip((bsh - 0.72) * 2.8, 0.0, 1.0) * 0.55, 0.0, 1.0)[..., None]
    col = col * (1.0 - spec_m) + br_spec * spec_m
    verd_m = np.clip((patina - 0.72) * 2.8, 0.0, 1.0)[..., None] * 0.45
    col = col * (1.0 - verd_m) + verdigris * verd_m
    col = col * (1.0 - chased[..., None] * 0.40) + br_dark * (chased[..., None] * 0.40)
    atlas[half:size, 0:half] = quantize_rgb555_bayer(np.clip(col, 0.0, 1.0), dither_amt=0.058)

    # --- Q4 Top (Forged Dark Iron): Hammered wrought iron scroll/escutcheon ---
    yyq, xxq = np.mgrid[0:qtr, 0:half].astype(np.float32)
    uq, vq = xxq / half, yyq / qtr
    ni = _fbm(qtr, half, rng, ((8, 16, 0.50), (16, 32, 0.30), (32, 64, 0.20)))
    grit_q = rng.random((qtr, half), dtype=np.float32)
    ir_dark = np.array([0.11, 0.12, 0.14], dtype=np.float32)
    ir_base = np.array([0.28, 0.30, 0.33], dtype=np.float32)
    ir_edge = np.array([0.52, 0.54, 0.56], dtype=np.float32)
    edge_glint = ((vq < 0.14) | (vq > 0.86)).astype(np.float32)
    ish = np.clip(0.50 + (ni - 0.5) * 0.38 + (grit_q - 0.5) * 0.10, 0.0, 1.0)
    col_i = ir_dark * (1.0 - ish[..., None]) + ir_base * (1.24 * ish[..., None])
    col_i = col_i * (1.0 - edge_glint[..., None] * 0.38) + ir_edge * (edge_glint[..., None] * 0.38)
    atlas[half:half + qtr, half:size] = quantize_rgb555_bayer(np.clip(col_i, 0.0, 1.0), dither_amt=0.058)

    # --- Q4 Bottom (Chalky Aged Bone Accent): Carved bone studs/toggles ---
    nb = _fbm(qtr, half, rng, ((6, 12, 0.55), (16, 32, 0.45)))
    grit_b = rng.random((qtr, half), dtype=np.float32)
    bn_dark = np.array([0.44, 0.39, 0.31], dtype=np.float32)
    bn_base = np.array([0.82, 0.77, 0.66], dtype=np.float32)
    bnsh = np.clip(0.60 + (nb - 0.5) * 0.30 + (grit_b - 0.5) * 0.08, 0.0, 1.0)
    col_b = bn_dark * (1.0 - bnsh[..., None]) + bn_base * (1.16 * bnsh[..., None])
    atlas[half + qtr:size, half:size] = quantize_rgb555_bayer(np.clip(col_b, 0.0, 1.0), dither_amt=0.054)

    rgb_u8 = np.clip(np.rint(atlas * 255.0), 0, 255).astype(np.uint8)
    # Verify RGB555 level ceiling (<= 32 unique levels per channel)
    for ch in range(3):
        levels = len(np.unique(rgb_u8[..., ch]))
        if levels > 32:
            raise ValueError(f"RGB555 violation in {out_path.name} channel {ch}: {levels} > 32 levels")
    _write_tga_32(out_path, rgb_u8)


def _sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def export_holster(
    holster_id: str,
    name: str,
    slot_type: str,
    builder_fn,
    seed: int,
    description: str,
) -> dict[str, Any]:
    mb = builder_fn()
    pos_eng, nrm_eng, uv, tris = mb.to_arrays()
    n_tris = int(len(tris))
    n_verts = int(len(pos_eng))
    if n_tris > MAX_TRIS:
        raise ValueError(f"{holster_id}: {n_tris} tris exceeds cap {MAX_TRIS}")
    if n_tris < 20:
        raise ValueError(f"{holster_id}: suspiciously low tri count {n_tris}")

    # Convert positions & normals cleanly to MD3 space (+X fwd, +Y left, +Z up)
    pos_md3 = engine_to_md3(pos_eng)
    nrm_md3 = engine_to_md3(nrm_eng)
    # Normalize just in case
    nlen = np.linalg.norm(nrm_md3, axis=1, keepdims=True)
    nrm_md3 = np.where(nlen > 1e-8, nrm_md3 / np.where(nlen > 1e-8, nlen, 1.0), np.array([0.0, 0.0, 1.0]))

    skin_rel = f"skins/{holster_id}.tga"
    model_rel = f"models/{holster_id}.md3"
    skin_path = THIS_DIR / skin_rel
    model_path = THIS_DIR / model_rel
    model_path.parent.mkdir(parents=True, exist_ok=True)
    skin_path.parent.mkdir(parents=True, exist_ok=True)

    paint_holster_tga(skin_path, holster_id, seed)

    # Tags in MD3 space: tag_origin and tag_mount both anchored at (0,0,0) with identity basis
    # (so placing the holster at hip(h) or lanternHook() seats weapon tag_grip / lantern bail cleanly!)
    tags_spec = [
        ("tag_origin", [(np.array([0.0, 0.0, 0.0], dtype=np.float64), np.eye(3, dtype=np.float64))]),
        ("tag_mount", [(np.array([0.0, 0.0, 0.0], dtype=np.float64), np.eye(3, dtype=np.float64))]),
    ]

    write_md3(
        path=model_path,
        surfaces=[(holster_id, skin_rel, uv, tris, [(pos_md3, nrm_md3)])],
        tags=tags_spec,
        num_frames=1,
        frame_names=["rest_000"],
        auto_split=False,
    )

    # Round-trip read check via md3_writer.read_md3
    parsed = read_md3(model_path)
    if parsed["num_frames"] != 1 or len(parsed["surfaces"]) != 1:
        raise ValueError(f"{holster_id}: unexpected MD3 structure after export")
    if parsed["surfaces"][0]["shader"] != skin_rel:
        raise ValueError(f"{holster_id}: shader mismatch {parsed['surfaces'][0]['shader']}")

    lo_eng = pos_eng.min(axis=0)
    hi_eng = pos_eng.max(axis=0)
    sz_eng = hi_eng - lo_eng
    lo_md3 = pos_md3.min(axis=0)
    hi_md3 = pos_md3.max(axis=0)
    sz_md3 = hi_md3 - lo_md3

    return {
        "id": holster_id,
        "name": name,
        "slot_type": slot_type,
        "description": description,
        "style": "saturn_psx_angular",
        "model": model_rel,
        "skin": skin_rel,
        "skins": [skin_rel],
        "tex_size": TEX_SIZE,
        "frames": 1,
        "fps": 15,
        "animated": False,
        "clips": {"rest": {"start": 0, "count": 1}},
        "tris": n_tris,
        "triangles": n_tris,
        "vertices": n_verts,
        "surfaces": 1,
        "tags": ["tag_origin", "tag_mount"],
        "tag_origin_engine_m": [0.0, 0.0, 0.0],
        "tag_mount_engine_m": [0.0, 0.0, 0.0],
        "mirror_for_left_hip": holster_id != "holster_lantern",
        "bounds_engine_m": {
            "min": [round(float(v), 4) for v in lo_eng],
            "max": [round(float(v), 4) for v in hi_eng],
            "size": [round(float(v), 4) for v in sz_eng],
        },
        "bounds_md3_m": {
            "min": [round(float(v), 4) for v in lo_md3],
            "max": [round(float(v), 4) for v in hi_md3],
            "size": [round(float(v), 4) for v in sz_md3],
        },
        "md3_sha256": _sha256(model_path),
        "skin_sha256": _sha256(skin_path),
    }


def main() -> None:
    specs = [
        (
            "holster_pistol",
            "Oxblood Cavalry Pistol Holster",
            "hip_pistol",
            build_holster_pistol,
            0x484F4C01,
            "Curved open-top oxblood & saddle leather revolver holster with brass mouth band, open toe chape, embossed flap & Sam Browne stud.",
        ),
        (
            "holster_sword",
            "Infirmary Sword Frog & Scabbard Throat",
            "hip_sword",
            build_holster_sword,
            0x484F4C02,
            "Angled saddle-leather belt frog with suspension straps, chased tarnished brass locket throat, laced oxblood sleeve & twin buckle belts.",
        ),
        (
            "holster_longarm",
            "Dragoon Twin-Strap Longarm Cradle",
            "hip_longarm",
            build_holster_longarm,
            0x484F4C03,
            "Heavy twin-strap saddle-leather & brass roller-buckle sling cradle with crossed X-harness & suspension D-rings for rifles and upright polearms.",
        ),
        (
            "holster_lantern",
            "Forged Iron & Brass Lantern Hook Bracket",
            "lantern_hook",
            build_holster_lantern,
            0x484F4C04,
            "Shield-backed oxblood & forged-iron cantilever scroll bracket with chased tarnished brass J-hook saddle & acorn finial for the Pilgrim Lantern.",
        ),
    ]

    entries = []
    for hid, name, slot_type, fn, seed, desc in specs:
        entry = export_holster(hid, name, slot_type, fn, seed, desc)
        entries.append(entry)
        sz = entry["bounds_engine_m"]["size"]
        print(
            f"[OK] {hid:16s} tris={entry['tris']:3d}/{MAX_TRIS} verts={entry['vertices']:4d} "
            f"engine_size=({sz[0]:.3f}, {sz[1]:.3f}, {sz[2]:.3f})m"
        )

    manifest = {
        "schema_version": 1,
        "style": "saturn_psx_angular",
        "coordinate_contract": {
            "md3_space": "+X forward, +Y left, +Z up, 32 MD3 units = 1 m",
            "engine_space": "+X right, +Y up, -Z forward (via vesper::md3::Model)",
            "hip_mount_convention": (
                "Hip holsters authored in Right-Hip (h=1) body space (-X hip plate, +X outer face) "
                "with tag_origin=tag_mount=(0,0,0) matching hip(h) and stowed weapon tag_grip. "
                "Mirror across X (reflected=true) for Left-Hip (h=0)."
            ),
            "lantern_mount_convention": (
                "holster_lantern authored in lanternHook() space (-X trail sack flank) "
                "with tag_origin=tag_mount=(0,0,0) matching pilgrim_lantern bail tag_grip."
            ),
        },
        "slot_mapping": {
            "hip_pistol": "holster_pistol",
            "hip_sword": "holster_sword",
            "hip_rifle": "holster_longarm",
            "hip_polearm": "holster_longarm",
            "hip_default_left": "holster_sword",
            "hip_default_right": "holster_pistol",
            "lantern_hook": "holster_lantern",
        },
        "counts": {
            "total": len(entries),
            "unique_skins": len({e["skin"] for e in entries}),
            "unique_md3_sha256": len({e["md3_sha256"] for e in entries}),
            "max_tris": max(e["tris"] for e in entries),
        },
        "entries": entries,
    }
    manifest_path = THIS_DIR / "manifest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"[OK] Wrote {manifest_path} ({len(entries)} holsters)")


if __name__ == "__main__":
    main()
