#!/usr/bin/env python3
"""Build 16 destructible Sega Saturn / PSX angular MD3 environmental decorations
(2 per floor across all 8 Vesper Ossuary floors).

Run in Blender 5.4:
    blender -b --factory-startup --python-exit-code 1 -P prototypes/psx_decorations/build_decorations.py

Strict style & technical rules:
  - STRICTLY ZERO spherical or cylindrical shapes: every statue, urn, coffin,
    machine, gargoyle, brazier, and rubble chunk is constructed from flat-faceted
    3-/4-/6-sided angular polyhedra via direct bmesh vertex/face construction
    with per-face flat normals (<= 450 tris per decoration).
  - Grounded at z_min = 0.000 m, +X forward, +Z up, 32 MD3 units = 1 m.
  - Tags: tag_origin, tag_center, tag_top (plus standard MD3 validator tags
    tag_head, tag_weakpoint, tag_weapon).
  - Destructible 20-frame animation @ 15 fps:
      * f0     : intact (rest, standing cleanly on z = 0.000 m)
      * f1..14 : shatter (structural pieces fracture cleanly, fly outward on
                 distinct parabolic arcs with lively tumble, and bounce once
                 onto z = 0.000 m)
      * f15..19: rubble (settled flat fragments resting cleanly on z = 0.000 m,
                 height strictly < 30% of intact height)
  - 256x256 RGB555 + 4x4 Bayer ordered-dither TGA skins in skins/.
"""
from __future__ import annotations

import hashlib
import json
import math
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

from md3_writer import validate_md3, write_md3  # noqa: E402
from psx_painter import ATLAS_ZONES, author_psx_atlas, save_hashed_tga  # noqa: E402

NUM_FRAMES = 20
FPS = 15
MAX_TRIS = 450
MAX_RUBBLE_RATIO = 0.295  # strictly < 30% of intact height


# ---------------------------------------------------------------------------
# Pure Angular Polyhedra Mesh Collector (ZERO spheres, ZERO cylinders)
# ---------------------------------------------------------------------------
class AngularCollector:
    """Builds flat-faceted 3-/4-/6-sided angular polyhedra via Blender bmesh."""

    def __init__(self) -> None:
        self.chunks: list[dict[str, Any]] = []

    def _commit_bmesh(
        self,
        bm: bmesh.types.BMesh,
        group: str,
        zone: str,
        uv_scale: float = 1.6,
    ) -> None:
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bmesh.ops.triangulate(bm, faces=bm.faces)
        bm.faces.ensure_lookup_table()

        u0, u1, v0, v1 = ATLAS_ZONES[zone]
        du = u1 - u0
        dv = v1 - v0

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
            self.chunks.append(
                {
                    "group": group,
                    "zone": zone,
                    "tris_v": np.asarray(tris_v, dtype=np.float64),
                    "tris_uv": np.asarray(tris_uv, dtype=np.float32),
                }
            )

    def add_box(
        self,
        group: str,
        zone: str,
        center: tuple[float, float, float],
        size: tuple[float, float, float],
        rot_euler: tuple[float, float, float] = (0.0, 0.0, 0.0),
        uv_scale: float = 1.6,
    ) -> None:
        """4-sided rectangular prism (12 tris)."""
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
        for fi in (
            (0, 3, 2, 1), (4, 5, 6, 7),
            (0, 1, 5, 4), (2, 3, 7, 6),
            (1, 2, 6, 5), (3, 0, 4, 7),
        ):
            bm.faces.new([vs[i] for i in fi])
        self._commit_bmesh(bm, group, zone, uv_scale=uv_scale)

    def add_frustum(
        self,
        group: str,
        zone: str,
        center_xy: tuple[float, float],
        z_bot: float,
        z_top: float,
        size_bot: tuple[float, float],
        size_top: tuple[float, float],
        top_offset_xy: tuple[float, float] = (0.0, 0.0),
        rot_z: float = 0.0,
        uv_scale: float = 1.6,
    ) -> None:
        """4-sided tapered prism / beveled frustum (12 tris)."""
        cx, cy = center_xy
        bx, by = size_bot[0] * 0.5, size_bot[1] * 0.5
        tx, ty = size_top[0] * 0.5, size_top[1] * 0.5
        ox, oy = top_offset_xy
        cz = math.cos(rot_z)
        sz = math.sin(rot_z)

        def _r(x: float, y: float, z: float) -> tuple[float, float, float]:
            return (cx + x * cz - y * sz, cy + x * sz + y * cz, z)

        bm = bmesh.new()
        coords = [
            _r(-bx, -by, z_bot), _r(bx, -by, z_bot),
            _r(bx, by, z_bot), _r(-bx, by, z_bot),
            _r(ox - tx, oy - ty, z_top), _r(ox + tx, oy - ty, z_top),
            _r(ox + tx, oy + ty, z_top), _r(ox - tx, oy + ty, z_top),
        ]
        vs = [bm.verts.new(c) for c in coords]
        for fi in (
            (0, 3, 2, 1), (4, 5, 6, 7),
            (0, 1, 5, 4), (2, 3, 7, 6),
            (1, 2, 6, 5), (3, 0, 4, 7),
        ):
            bm.faces.new([vs[i] for i in fi])
        self._commit_bmesh(bm, group, zone, uv_scale=uv_scale)

    def add_hex_frustum(
        self,
        group: str,
        zone: str,
        center_xy: tuple[float, float],
        z_bot: float,
        z_top: float,
        rad_bot: float | tuple[float, float],
        rad_top: float | tuple[float, float],
        rot_z: float = 0.0,
        top_offset_xy: tuple[float, float] = (0.0, 0.0),
        uv_scale: float = 1.6,
    ) -> None:
        """Strictly 6-sided flat-faceted hexagonal prism/frustum (20 tris)."""
        cx, cy = center_xy
        rbx, rby = rad_bot if isinstance(rad_bot, tuple) else (rad_bot, rad_bot)
        rtx, rty = rad_top if isinstance(rad_top, tuple) else (rad_top, rad_top)
        ox, oy = top_offset_xy
        bm = bmesh.new()
        vb = []
        vt = []
        for i in range(6):
            a = rot_z + i * (math.pi / 3.0)
            ca, sa = math.cos(a), math.sin(a)
            vb.append(bm.verts.new((cx + rbx * ca, cy + rby * sa, z_bot)))
            vt.append(bm.verts.new((cx + ox + rtx * ca, cy + oy + rty * sa, z_top)))
        bm.faces.new(vb[::-1])
        bm.faces.new(vt)
        for i in range(6):
            j = (i + 1) % 6
            bm.faces.new([vb[i], vb[j], vt[j], vt[i]])
        self._commit_bmesh(bm, group, zone, uv_scale=uv_scale)

    def add_half_hex_frustum(
        self,
        group: str,
        zone: str,
        center_xy: tuple[float, float],
        z_bot: float,
        z_top: float,
        rad_bot: float | tuple[float, float],
        rad_top: float | tuple[float, float],
        side: int = 1,
        rot_z: float = 0.0,
        uv_scale: float = 1.6,
    ) -> None:
        """Half of a 6-sided frustum (4-sided trapezoidal prism, 12 tris).

        Two halves (side=+1 and side=-1) form a seamless 6-sided vessel at f0
        that splits cleanly into two flat-lying fracture shards on shatter.
        """
        cx, cy = center_xy
        rbx, rby = rad_bot if isinstance(rad_bot, tuple) else (rad_bot, rad_bot)
        rtx, rty = rad_top if isinstance(rad_top, tuple) else (rad_top, rad_top)
        indices = (0, 1, 2, 3) if side >= 0 else (3, 4, 5, 0)
        bm = bmesh.new()
        vb = []
        vt = []
        for idx in indices:
            a = rot_z + idx * (math.pi / 3.0)
            ca, sa = math.cos(a), math.sin(a)
            vb.append(bm.verts.new((cx + rbx * ca, cy + rby * sa, z_bot)))
            vt.append(bm.verts.new((cx + rtx * ca, cy + rty * sa, z_top)))
        bm.faces.new(vb[::-1])
        bm.faces.new(vt)
        for i in range(4):
            j = (i + 1) % 4
            bm.faces.new([vb[i], vb[j], vt[j], vt[i]])
        self._commit_bmesh(bm, group, zone, uv_scale=uv_scale)

    def add_profile_extrude_y(
        self,
        group: str,
        zone: str,
        xz_profile: list[tuple[float, float]],
        y_min: float,
        y_max: float,
        end_taper: float = 1.0,
        uv_scale: float = 1.6,
    ) -> None:
        """Extrude a 3-/4-/6-sided XZ polygon along Y."""
        n = len(xz_profile)
        assert 3 <= n <= 6, f"Profile must have 3..6 sides, got {n}"
        cx = sum(p[0] for p in xz_profile) / n
        cz = sum(p[1] for p in xz_profile) / n
        bm = bmesh.new()
        v_lo = []
        v_hi = []
        for x, z in xz_profile:
            ex = cx + (x - cx) * end_taper
            ez = cz + (z - cz) * end_taper
            v_lo.append(bm.verts.new((ex, y_min, ez)))
            v_hi.append(bm.verts.new((ex, y_max, ez)))
        bm.faces.new(v_lo[::-1])
        bm.faces.new(v_hi)
        for i in range(n):
            j = (i + 1) % n
            bm.faces.new([v_lo[i], v_lo[j], v_hi[j], v_hi[i]])
        self._commit_bmesh(bm, group, zone, uv_scale=uv_scale)

    def add_profile_extrude_x(
        self,
        group: str,
        zone: str,
        yz_profile: list[tuple[float, float]],
        x_min: float,
        x_max: float,
        end_taper_hi: float = 1.0,
        end_taper_lo: float = 1.0,
        uv_scale: float = 1.6,
    ) -> None:
        """Extrude a 3-/4-/6-sided YZ polygon along X."""
        n = len(yz_profile)
        assert 3 <= n <= 6, f"Profile must have 3..6 sides, got {n}"
        cy = sum(p[0] for p in yz_profile) / n
        cz = sum(p[1] for p in yz_profile) / n
        bm = bmesh.new()
        v_lo = []
        v_hi = []
        for y, z in yz_profile:
            v_lo.append(bm.verts.new((x_min, cy + (y - cy) * end_taper_lo, cz + (z - cz) * end_taper_lo)))
            v_hi.append(bm.verts.new((x_max, cy + (y - cy) * end_taper_hi, cz + (z - cz) * end_taper_hi)))
        bm.faces.new(v_lo[::-1])
        bm.faces.new(v_hi)
        for i in range(n):
            j = (i + 1) % n
            bm.faces.new([v_lo[i], v_lo[j], v_hi[j], v_hi[i]])
        self._commit_bmesh(bm, group, zone, uv_scale=uv_scale)

    def add_profile_extrude_z(
        self,
        group: str,
        zone: str,
        xy_profile: list[tuple[float, float]],
        z_min: float,
        z_max: float,
        taper_top: float = 1.0,
        taper_bot: float = 1.0,
        uv_scale: float = 1.6,
    ) -> None:
        """Extrude a 3-/4-/6-sided XY polygon along Z."""
        n = len(xy_profile)
        assert 3 <= n <= 6, f"Profile must have 3..6 sides, got {n}"
        cx = sum(p[0] for p in xy_profile) / n
        cy = sum(p[1] for p in xy_profile) / n
        bm = bmesh.new()
        v_lo = []
        v_hi = []
        for x, y in xy_profile:
            v_lo.append(bm.verts.new((cx + (x - cx) * taper_bot, cy + (y - cy) * taper_bot, z_min)))
            v_hi.append(bm.verts.new((cx + (x - cx) * taper_top, cy + (y - cy) * taper_top, z_max)))
        bm.faces.new(v_lo[::-1])
        bm.faces.new(v_hi)
        for i in range(n):
            j = (i + 1) % n
            bm.faces.new([v_lo[i], v_lo[j], v_hi[j], v_hi[i]])
        self._commit_bmesh(bm, group, zone, uv_scale=uv_scale)

    def add_pyramid(
        self,
        group: str,
        zone: str,
        base_center: tuple[float, float, float],
        base_size: tuple[float, float],
        apex: tuple[float, float, float],
        uv_scale: float = 2.0,
    ) -> None:
        """4-sided sharp angular pyramid (6 tris)."""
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
        self._commit_bmesh(bm, group, zone, uv_scale=uv_scale)

    def add_octahedron(
        self,
        group: str,
        zone: str,
        center: tuple[float, float, float],
        radii: tuple[float, float, float],
        rot_euler: tuple[float, float, float] = (0.0, 0.0, 0.0),
        uv_scale: float = 2.2,
    ) -> None:
        """4-sided bi-pyramid / faceted crystal octahedron (8 tris)."""
        cx, cy, cz = center
        rx, ry, rz = radii
        rot = Euler(rot_euler, "XYZ").to_matrix()
        cvec = Vector((cx, cy, cz))

        def _v(x: float, y: float, z: float) -> Vector:
            return cvec + (rot @ Vector((x, y, z)))

        bm = bmesh.new()
        px = bm.verts.new(_v(rx, 0.0, 0.0))
        nx = bm.verts.new(_v(-rx, 0.0, 0.0))
        py = bm.verts.new(_v(0.0, ry, 0.0))
        ny = bm.verts.new(_v(0.0, -ry, 0.0))
        pz = bm.verts.new(_v(0.0, 0.0, rz))
        nz = bm.verts.new(_v(0.0, 0.0, -rz))
        for tri in (
            (px, py, pz), (py, nx, pz), (nx, ny, pz), (ny, px, pz),
            (py, px, nz), (nx, py, nz), (ny, nx, nz), (px, ny, nz),
        ):
            bm.faces.new(tri)
        self._commit_bmesh(bm, group, zone, uv_scale=uv_scale)

    def add_strut(
        self,
        group: str,
        zone: str,
        p_start: tuple[float, float, float],
        p_end: tuple[float, float, float],
        radius_a: float,
        radius_b: float | None = None,
        uv_scale: float = 2.0,
    ) -> None:
        """4-sided angular bar connecting p_start -> p_end (12 tris)."""
        rb = radius_a if radius_b is None else radius_b
        p0 = np.array(p_start, dtype=np.float64)
        p1 = np.array(p_end, dtype=np.float64)
        d = p1 - p0
        length = float(np.linalg.norm(d))
        if length < 1e-6:
            return
        z_ax = d / length
        up_ref = np.array([0.0, 0.0, 1.0], dtype=np.float64)
        if abs(float(np.dot(z_ax, up_ref))) > 0.94:
            up_ref = np.array([1.0, 0.0, 0.0], dtype=np.float64)
        x_ax = np.cross(up_ref, z_ax)
        x_ax /= max(float(np.linalg.norm(x_ax)), 1e-8)
        y_ax = np.cross(z_ax, x_ax)

        offsets = [
            (-1.0, -1.0), (1.0, -1.0), (1.0, 1.0), (-1.0, 1.0),
        ]
        bm = bmesh.new()
        v0 = [bm.verts.new(tuple(p0 + (ox * radius_a) * x_ax + (oy * radius_a) * y_ax)) for ox, oy in offsets]
        v1 = [bm.verts.new(tuple(p1 + (ox * rb) * x_ax + (oy * rb) * y_ax)) for ox, oy in offsets]
        bm.faces.new(v0[::-1])
        bm.faces.new(v1)
        for i in range(4):
            j = (i + 1) % 4
            bm.faces.new([v0[i], v0[j], v1[j], v1[i]])
        self._commit_bmesh(bm, group, zone, uv_scale=uv_scale)

    def add_split_plinth(
        self,
        prefix: str,
        zone_main: str,
        zone_trim: str,
        z_bot: float,
        z_top: float,
        width_x: float,
        width_y: float,
        stepped: bool = True,
    ) -> None:
        """Add a fractured plinth split into left/right + upper slab so rubble lies <22% H."""
        h = z_top - z_bot
        if stepped:
            foot_h = h * 0.28
            cap_h = h * 0.22
            mid_h = h - foot_h - cap_h
            # Split base & shaft into front-left / back-right or left / right slabs
            for s, tag in ((-1.0, "l"), (1.0, "r")):
                self.add_box(
                    f"{prefix}_foot_{tag}", zone_trim,
                    (0.0, s * width_y * 0.25, z_bot + foot_h * 0.5),
                    (width_x * 1.06, width_y * 0.53, foot_h),
                )
                self.add_box(
                    f"{prefix}_mid_{tag}", zone_main,
                    (0.0, s * width_y * 0.23, z_bot + foot_h + mid_h * 0.5),
                    (width_x * 0.88, width_y * 0.46, mid_h),
                )
            self.add_box(
                f"{prefix}_cap", zone_trim,
                (0.0, 0.0, z_top - cap_h * 0.5),
                (width_x * 1.04, width_y * 1.04, cap_h),
            )
        else:
            for s, tag in ((-1.0, "l"), (1.0, "r")):
                self.add_box(
                    f"{prefix}_{tag}", zone_main,
                    (0.0, s * width_y * 0.25, z_bot + h * 0.5),
                    (width_x, width_y * 0.5, h),
                )

    def normalize_grounded_height(self, target_height_m: float) -> None:
        """Shift to exact z_min = 0.000 m and match target intact height cleanly."""
        all_z = np.concatenate([c["tris_v"][:, :, 2].ravel() for c in self.chunks])
        z0 = float(all_z.min())
        z1 = float(all_z.max())
        cur_h = max(z1 - z0, 1e-6)
        scale = target_height_m / cur_h
        for c in self.chunks:
            v = c["tris_v"].copy()
            v[:, :, 2] -= z0
            v *= scale
            c["tris_v"] = v

    def transform_all(self, rot_euler: tuple[float, float, float], pivot: tuple[float, float, float]) -> None:
        """Rotate all accumulated vertices around a pivot (useful for tilted coffins)."""
        rot = np.array(Euler(rot_euler, "XYZ").to_matrix(), dtype=np.float64)
        piv = np.array(pivot, dtype=np.float64)
        for c in self.chunks:
            v = c["tris_v"]
            orig_shape = v.shape
            pts = v.reshape(-1, 3)
            pts = (pts - piv) @ rot.T + piv
            c["tris_v"] = pts.reshape(orig_shape)


# ---------------------------------------------------------------------------
# 16 Floor-Specific Destructible Geometry Builders
# ---------------------------------------------------------------------------
def build_f1_plague_urn() -> AngularCollector:
    """Floor 1: 0.75 m faceted funerary urn with oxblood wax seal & quarantine finial."""
    col = AngularCollector()
    # Stepped split base plinth (0.00..0.11)
    for s, tag in ((-1.0, "l"), (1.0, "r")):
        col.add_box(f"base_{tag}", "secondary", (0.0, s * 0.095, 0.042), (0.34, 0.19, 0.084))
    # Pedestal collar (0.08..0.18)
    col.add_half_hex_frustum("stem_l", "secondary", (0.0, 0.0), 0.084, 0.185, 0.135, 0.105, side=1)
    col.add_half_hex_frustum("stem_r", "secondary", (0.0, 0.0), 0.084, 0.185, 0.135, 0.105, side=-1)
    # Lower urn belly (0.185..0.38) split into front/back rotated halves for rich fracture
    col.add_half_hex_frustum("belly_lo_a", "primary", (0.0, 0.0), 0.185, 0.375, 0.105, 0.215, side=1, rot_z=math.pi / 6.0)
    col.add_half_hex_frustum("belly_lo_b", "primary", (0.0, 0.0), 0.185, 0.375, 0.105, 0.215, side=-1, rot_z=math.pi / 6.0)
    # Upper urn shoulder (0.375..0.54) split left/right
    col.add_half_hex_frustum("belly_hi_l", "primary", (0.0, 0.0), 0.375, 0.535, 0.215, 0.125, side=1)
    col.add_half_hex_frustum("belly_hi_r", "primary", (0.0, 0.0), 0.375, 0.535, 0.215, 0.125, side=-1)
    # Oxblood quarantine wax seal medallion on front (+X)
    col.add_octahedron("wax_seal", "weak_accent", (0.195, 0.0, 0.385), (0.030, 0.055, 0.068))
    # Twin angular lug handles along +/-Y
    for s, tag in ((-1.0, "l"), (1.0, "r")):
        col.add_strut(f"handle_{tag}", "secondary", (0.0, s * 0.185, 0.32), (0.0, s * 0.255, 0.42), 0.022)
        col.add_strut(f"handle_{tag}", "secondary", (0.0, s * 0.255, 0.42), (0.0, s * 0.155, 0.51), 0.022)
    # Flared faceted neck + stepped lid + quarantine cross finial (0.535..0.75)
    col.add_half_hex_frustum("neck_l", "bone_horn", (0.0, 0.0), 0.535, 0.615, 0.125, 0.145, side=1)
    col.add_half_hex_frustum("neck_r", "bone_horn", (0.0, 0.0), 0.535, 0.615, 0.125, 0.145, side=-1)
    col.add_hex_frustum("lid", "secondary", (0.0, 0.0), 0.615, 0.675, 0.155, 0.055)
    col.add_box("lid", "weak_accent", (0.0, 0.0, 0.715), (0.028, 0.028, 0.075))
    col.add_box("lid", "weak_accent", (0.0, 0.0, 0.722), (0.026, 0.076, 0.024))
    col.normalize_grounded_height(0.75)
    return col


def build_f1_quarantine_coffin() -> AngularCollector:
    """Floor 1: 1.15 m upright/tilted iron-bound wooden coffin on timber prop wedge."""
    col = AngularCollector()
    # Upright coffin profile in YZ (classic hexagonal coffin contour), built from
    # lower/upper split halves so every broken plank lies flat (< 22% height)
    # Lower half (z = 0.02 .. 0.58)
    lo_prof = [
        (-0.14, 0.02), (0.14, 0.02),
        (0.24, 0.58), (-0.24, 0.58),
    ]
    # Upper half (z = 0.58 .. 1.15)
    hi_prof = [
        (-0.24, 0.58), (0.24, 0.58),
        (0.26, 0.80), (0.15, 1.14),
        (-0.15, 1.14), (-0.26, 0.80),
    ]
    # Back hull split lower/upper (-0.12 .. -0.02)
    col.add_profile_extrude_x("hull_lo", "primary", lo_prof, -0.12, -0.01)
    col.add_profile_extrude_x("hull_hi", "primary", hi_prof, -0.12, -0.01)
    # Front lid panel split lower/upper (-0.01 .. +0.10, beveled outward)
    col.add_profile_extrude_x("lid_lo", "primary", lo_prof, -0.01, 0.095, end_taper_hi=0.84)
    col.add_profile_extrude_x("lid_hi", "primary", hi_prof, -0.01, 0.095, end_taper_hi=0.84)
    # Heavy riveted iron straps across front and sides
    col.add_box("band_lo", "secondary", (0.01, 0.0, 0.26), (0.215, 0.37, 0.055))
    col.add_box("band_mid", "secondary", (0.01, 0.0, 0.58), (0.225, 0.495, 0.062))
    col.add_box("band_hi", "secondary", (0.01, 0.0, 0.86), (0.215, 0.495, 0.058))
    # Oxblood quarantine cross plate on chest
    col.add_box("cross_v", "weak_accent", (0.102, 0.0, 0.77), (0.026, 0.052, 0.29))
    col.add_box("cross_h", "weak_accent", (0.102, 0.0, 0.82), (0.026, 0.20, 0.050))
    # Bone nails / side iron carry cleats
    for s, tag in ((-1.0, "l"), (1.0, "r")):
        col.add_box(f"cleat_{tag}", "bone_horn", (-0.01, s * 0.258, 0.72), (0.065, 0.042, 0.11))
    # Slight authentic leaning tilt (~6.5 deg backward) so it feels propped in a quarantine corridor
    col.transform_all((0.0, -math.radians(6.5), math.radians(4.0)), (0.0, 0.0, 0.02))
    # Grounded angular timber chock/plinth under rear foot so it stands squarely on z=0
    col.add_box("prop_wedge_l", "secondary", (-0.11, -0.10, 0.042), (0.26, 0.16, 0.084))
    col.add_box("prop_wedge_r", "secondary", (-0.11, 0.10, 0.042), (0.26, 0.16, 0.084))
    col.normalize_grounded_height(1.15)
    return col


def build_f2_specimen_machine() -> AngularCollector:
    """Floor 2: 1.25 m crank-driven surgical apparatus with faceted specimen jar."""
    col = AngularCollector()
    # 4 splayed angular iron table legs (0.00..0.56)
    leg_pts = [
        ((-0.20, -0.24), (-0.15, -0.20), "leg_bl"),
        ((0.20, -0.24), (0.15, -0.20), "leg_fl"),
        ((0.20, 0.24), (0.15, 0.20), "leg_fr"),
        ((-0.20, 0.24), (-0.15, 0.20), "leg_br"),
    ]
    for (bx, by), (tx, ty), grp in leg_pts:
        col.add_strut(grp, "secondary", (bx, by, 0.0), (tx, ty, 0.56), 0.026, 0.022)
    # Cross brace shelf
    col.add_box("shelf", "primary", (0.0, 0.0, 0.22), (0.34, 0.42, 0.036))
    # Tabletop split into left/right surgical limestone slabs (0.54..0.62)
    col.add_box("table_l", "primary", (0.0, -0.125, 0.58), (0.42, 0.25, 0.068))
    col.add_box("table_r", "primary", (0.0, 0.125, 0.58), (0.42, 0.25, 0.068))
    # Brass gearbox housing on -Y side (0.62..0.84)
    col.add_box("gearbox", "secondary", (0.0, -0.13, 0.72), (0.22, 0.19, 0.20))
    # Faceted 6-sided brass flywheel + crank handle protruding on -Y
    col.add_profile_extrude_y(
        "flywheel", "secondary",
        [(0.11 * math.cos(i * math.pi / 3), 0.74 + 0.11 * math.sin(i * math.pi / 3)) for i in range(6)],
        -0.265, -0.225,
    )
    col.add_strut("crank", "bone_horn", (0.0, -0.265, 0.74), (0.11, -0.285, 0.85), 0.016)
    col.add_strut("crank", "bone_horn", (0.11, -0.285, 0.85), (0.11, -0.365, 0.85), 0.018)
    # Vertical surgical gantry arches framing specimen jar on +Y side (0.62..1.25)
    col.add_strut("gantry_l", "secondary", (-0.12, 0.09, 0.62), (-0.10, 0.09, 1.18), 0.020)
    col.add_strut("gantry_r", "secondary", (0.12, 0.09, 0.62), (0.10, 0.09, 1.18), 0.020)
    col.add_box("gantry_top", "secondary", (0.0, 0.09, 1.20), (0.28, 0.11, 0.065))
    col.add_pyramid("gantry_top", "bone_horn", (0.0, 0.09, 1.23), (0.07, 0.07), (0.0, 0.09, 1.27))
    # Open-frame angular specimen cage (4 slender glass-tinted corner ribs + top/bottom hex rings)
    # so the faceted crimson anatomical specimen core is unmistakably visible at f0
    col.add_hex_frustum("jar_a", "secondary", (0.0, 0.09), 0.62, 0.67, 0.105, 0.095)
    col.add_hex_frustum("jar_b", "secondary", (0.0, 0.09), 1.04, 1.09, 0.095, 0.105)
    for idx, (sx, sy) in enumerate(((-1, -1), (1, -1), (1, 1), (-1, 1))):
        grp = "jar_a" if idx < 2 else "jar_b"
        col.add_strut(grp, "bone_horn", (sx * 0.072, 0.09 + sy * 0.072, 0.66), (sx * 0.072, 0.09 + sy * 0.072, 1.05), 0.012)
    col.add_octahedron("specimen", "weak_accent", (0.0, 0.09, 0.86), (0.068, 0.068, 0.145))
    col.normalize_grounded_height(1.25)
    return col


def build_f2_alembic_stand() -> AngularCollector:
    """Floor 2: 1.05 m angular brass/glass retort rack with burner and condenser."""
    col = AngularCollector()
    # Base plinth split left/right (0.00..0.08)
    col.add_box("base_l", "primary", (0.0, -0.14, 0.038), (0.34, 0.28, 0.076))
    col.add_box("base_r", "primary", (0.0, 0.14, 0.038), (0.34, 0.28, 0.076))
    # Burner crucible + ember flame pyramid on -Y side (0.08..0.34)
    col.add_hex_frustum("burner", "secondary", (0.0, -0.13), 0.076, 0.23, 0.105, 0.085)
    col.add_pyramid("burner", "weak_accent", (0.0, -0.13, 0.23), (0.09, 0.09), (0.0, -0.13, 0.36))
    # Tall angular brass rack uprights (3-strut frame)
    col.add_strut("post_l", "secondary", (-0.11, -0.23, 0.076), (-0.09, -0.21, 0.96), 0.020)
    col.add_strut("post_r", "secondary", (0.11, -0.23, 0.076), (0.09, -0.21, 0.96), 0.020)
    col.add_strut("post_far", "secondary", (0.0, 0.22, 0.076), (0.0, 0.19, 0.78), 0.022)
    col.add_box("crossbar", "secondary", (0.0, -0.02, 0.42), (0.12, 0.44, 0.038))
    # Faceted 6-sided glass retort bulb perched over burner (0.42..0.78)
    col.add_half_hex_frustum("retort_a", "bone_horn", (0.0, -0.13), 0.42, 0.62, 0.075, 0.145, side=1)
    col.add_half_hex_frustum("retort_b", "bone_horn", (0.0, -0.13), 0.42, 0.62, 0.075, 0.145, side=-1)
    col.add_half_hex_frustum("retort_cap_a", "bone_horn", (0.0, -0.13), 0.62, 0.86, 0.145, 0.048, side=1)
    col.add_half_hex_frustum("retort_cap_b", "bone_horn", (0.0, -0.13), 0.62, 0.86, 0.145, 0.048, side=-1)
    # Peaked alembic helm cap (0.86..1.05)
    col.add_pyramid("helm", "secondary", (0.0, -0.13, 0.86), (0.13, 0.13), (0.0, -0.13, 1.05))
    # Angular zig-zag brass condenser coil descending to +Y receiver flask
    col.add_strut("coil_1", "secondary", (0.0, -0.08, 0.90), (0.03, 0.07, 0.78), 0.017)
    col.add_strut("coil_2", "secondary", (0.03, 0.07, 0.78), (-0.03, 0.01, 0.64), 0.016)
    col.add_strut("coil_3", "secondary", (-0.03, 0.01, 0.64), (0.0, 0.15, 0.48), 0.016)
    # Receiver flask on +Y shelf
    col.add_frustum("flask", "bone_horn", (0.0, 0.15), 0.10, 0.34, (0.16, 0.16), (0.08, 0.08))
    col.add_octahedron("flask", "weak_accent", (0.0, 0.15, 0.21), (0.06, 0.06, 0.07))
    col.normalize_grounded_height(1.05)
    return col


def build_f3_boiler_machine() -> AngularCollector:
    """Floor 3: 1.35 m riveted angular steam pump with furnace mouth & smokestack."""
    col = AngularCollector()
    # Heavy riveted baseplate split front/back (0.00..0.12)
    col.add_box("base_f", "secondary", (0.12, 0.0, 0.06), (0.24, 0.56, 0.12))
    col.add_box("base_b", "secondary", (-0.12, 0.0, 0.06), (0.24, 0.56, 0.12))
    # Main 6-sided angular boiler drum on -Y side split into lower/upper front/back halves (0.12..0.90)
    col.add_half_hex_frustum("drum_lo_a", "primary", (0.0, -0.07), 0.12, 0.52, 0.21, 0.20, side=1)
    col.add_half_hex_frustum("drum_lo_b", "primary", (0.0, -0.07), 0.12, 0.52, 0.21, 0.20, side=-1)
    col.add_half_hex_frustum("drum_hi_a", "primary", (0.0, -0.07), 0.52, 0.88, 0.20, 0.16, side=1)
    col.add_half_hex_frustum("drum_hi_b", "primary", (0.0, -0.07), 0.52, 0.88, 0.20, 0.16, side=-1)
    # Glowing furnace firebox grate protruding on +X face
    col.add_box("firebox", "secondary", (0.18, -0.07, 0.30), (0.10, 0.19, 0.20))
    col.add_box("firebox", "weak_accent", (0.225, -0.07, 0.30), (0.025, 0.13, 0.13))
    # Flanking square vertical piston cylinder housing on +Y side (0.12..0.76)
    col.add_box("piston_lo", "secondary", (0.0, 0.20, 0.30), (0.18, 0.16, 0.36))
    col.add_box("piston_hi", "primary", (0.0, 0.20, 0.62), (0.16, 0.14, 0.28))
    # Overhead angular steam pipe elbow connecting boiler top to piston
    col.add_strut("pipe_1", "bone_horn", (0.0, -0.02, 0.86), (0.0, 0.09, 0.98), 0.032)
    col.add_strut("pipe_2", "bone_horn", (0.0, 0.09, 0.98), (0.0, 0.20, 0.76), 0.030)
    # Tall flared 6-sided smokestack chimney (0.88..1.35)
    col.add_half_hex_frustum("stack_a", "secondary", (-0.02, -0.07), 0.88, 1.35, 0.095, 0.125, side=1)
    col.add_half_hex_frustum("stack_b", "secondary", (-0.02, -0.07), 0.88, 1.35, 0.095, 0.125, side=-1)
    # Side diamond pressure valve wheel
    col.add_octahedron("valve", "weak_accent", (0.14, 0.20, 0.56), (0.025, 0.075, 0.075))
    col.normalize_grounded_height(1.35)
    return col


def build_f3_slag_brazier() -> AngularCollector:
    """Floor 3: 0.95 m iron coal brazier with glowing angular ember heap."""
    col = AngularCollector()
    # 4 heavy splayed forged-iron legs (0.00..0.54)
    for idx, (sx, sy) in enumerate(((-1, -1), (1, -1), (1, 1), (-1, 1))):
        col.add_strut(f"leg_{idx}", "primary", (sx * 0.26, sy * 0.26, 0.0), (sx * 0.15, sy * 0.15, 0.56), 0.028, 0.024)
        # Foot claw pad
        col.add_box(f"leg_{idx}", "secondary", (sx * 0.27, sy * 0.27, 0.022), (0.09, 0.09, 0.044))
    # Mid cross-bracing iron collar
    col.add_box("brace_a", "secondary", (0.0, 0.0, 0.26), (0.38, 0.045, 0.045))
    col.add_box("brace_b", "secondary", (0.0, 0.0, 0.26), (0.045, 0.38, 0.045))
    # Wide flared 6-sided iron fire-bowl split into 2 halves (0.48..0.78)
    col.add_half_hex_frustum("bowl_l", "primary", (0.0, 0.0), 0.48, 0.78, 0.16, 0.33, side=1)
    col.add_half_hex_frustum("bowl_r", "primary", (0.0, 0.0), 0.48, 0.78, 0.16, 0.33, side=-1)
    # 6 jagged crenellated gothic rim spikes around the fire-bowl rim (0.76..0.91)
    for i in range(6):
        a = i * (math.pi / 3.0)
        rx, ry = 0.31 * math.cos(a), 0.31 * math.sin(a)
        grp = "bowl_l" if i in (0, 1, 2) else "bowl_r"
        col.add_pyramid(grp, "secondary", (rx, ry, 0.77), (0.065, 0.065), (rx * 1.08, ry * 1.08, 0.90))
    # Heaped glowing coal/slag angular chunks + tall ember crystals in center (0.72..0.95)
    col.add_octahedron("ember_c", "weak_accent", (0.0, 0.0, 0.83), (0.14, 0.14, 0.12))
    col.add_pyramid("ember_1", "weak_accent", (0.08, 0.06, 0.76), (0.11, 0.10), (0.09, 0.07, 0.94))
    col.add_pyramid("ember_2", "secondary", (-0.09, -0.05, 0.76), (0.12, 0.11), (-0.11, -0.06, 0.91))
    col.add_octahedron("ember_3", "weak_accent", (-0.06, 0.10, 0.80), (0.08, 0.07, 0.09))
    col.add_octahedron("ember_4", "bone_horn", (0.09, -0.09, 0.79), (0.07, 0.08, 0.07))
    col.normalize_grounded_height(0.95)
    return col


def build_f4_weeping_statue() -> AngularCollector:
    """Floor 4: 1.65 m hooded angular stone saint statue on tiered conservatory plinth."""
    col = AngularCollector()
    # Tiered split plinth (0.00..0.44)
    col.add_split_plinth("plinth", "primary", "secondary", 0.0, 0.44, 0.54, 0.54, stepped=True)
    # Flared draped robe skirt split left/right (0.44..0.98) — wide gothic hem tapering cleanly to waist
    col.add_half_hex_frustum("robe_lo_l", "primary", (0.0, 0.0), 0.44, 0.98, (0.24, 0.27), (0.14, 0.16), side=1)
    col.add_half_hex_frustum("robe_lo_r", "primary", (0.0, 0.0), 0.44, 0.98, (0.24, 0.27), (0.14, 0.16), side=-1)
    # Upper robe torso & broad hunched cloaked mantle shoulders (0.98..1.38)
    col.add_half_hex_frustum("torso_l", "primary", (0.0, 0.0), 0.98, 1.38, (0.15, 0.17), (0.17, 0.28), side=1)
    col.add_half_hex_frustum("torso_r", "primary", (0.0, 0.0), 0.98, 1.38, (0.15, 0.17), (0.17, 0.28), side=-1)
    # Draped angular sleeves & folded weeping arms cradling a verdigris chalice (+X front)
    for s, tag in ((-1.0, "l"), (1.0, "r")):
        col.add_strut(f"arm_{tag}", "bone_horn", (0.0, s * 0.25, 1.32), (0.16, s * 0.11, 1.10), 0.055, 0.038)
    col.add_frustum("chalice", "secondary", (0.18, 0.0), 1.04, 1.23, (0.060, 0.060), (0.115, 0.115))
    col.add_octahedron("chalice", "weak_accent", (0.18, 0.0, 1.25), (0.045, 0.045, 0.06))
    # Prominent forward-bowed angular gothic cowl hood & dark recessed face hollow (1.34..1.65)
    hood_prof = [
        (-0.16, 1.33), (0.12, 1.32), (0.21, 1.47),
        (0.06, 1.65), (-0.13, 1.61), (-0.20, 1.46),
    ]
    col.add_profile_extrude_y("hood", "bone_horn", hood_prof, -0.145, 0.145, end_taper=0.72)
    col.add_box("hood", "secondary", (0.10, 0.0, 1.45), (0.10, 0.12, 0.14))
    col.normalize_grounded_height(1.65)
    return col


def build_f4_stone_urn() -> AngularCollector:
    """Floor 4: 0.85 m carved conservatory planter urn with angular winter thorn-fronds."""
    col = AngularCollector()
    # Wide stepped stone base split left/right (0.00..0.12)
    col.add_box("base_l", "primary", (0.0, -0.11, 0.06), (0.40, 0.22, 0.12))
    col.add_box("base_r", "primary", (0.0, 0.11, 0.06), (0.40, 0.22, 0.12))
    # Slender flared pedestal stem (0.12..0.32)
    col.add_half_hex_frustum("stem_l", "primary", (0.0, 0.0), 0.12, 0.32, 0.15, 0.10, side=1)
    col.add_half_hex_frustum("stem_r", "primary", (0.0, 0.0), 0.12, 0.32, 0.15, 0.10, side=-1)
    # Broad 6-sided carved planter basin (0.32..0.60) split into left/right halves
    col.add_half_hex_frustum("basin_l", "primary", (0.0, 0.0), 0.32, 0.58, 0.11, 0.27, side=1)
    col.add_half_hex_frustum("basin_r", "primary", (0.0, 0.0), 0.32, 0.58, 0.11, 0.27, side=-1)
    # Heavy overhanging angular stone lip molding (0.58..0.66)
    col.add_half_hex_frustum("rim_l", "bone_horn", (0.0, 0.0), 0.58, 0.66, 0.29, 0.26, side=1)
    col.add_half_hex_frustum("rim_r", "bone_horn", (0.0, 0.0), 0.58, 0.66, 0.29, 0.26, side=-1)
    # Corner carved leaf-finial wedges around rim
    for i in range(4):
        a = (i + 0.5) * (math.pi / 2.0)
        rx, ry = 0.27 * math.cos(a), 0.27 * math.sin(a)
        grp = "rim_l" if ry >= 0 else "rim_r"
        col.add_pyramid(grp, "secondary", (rx, ry, 0.60), (0.07, 0.07), (rx * 1.18, ry * 1.18, 0.50))
    # Angular conservatory thorn-fronds / frozen crystal spears rising from basin (0.58..0.85)
    col.add_pyramid("frond_c", "weak_accent", (0.0, 0.0, 0.58), (0.11, 0.11), (0.0, 0.0, 0.85))
    col.add_pyramid("frond_1", "secondary", (0.09, 0.06, 0.58), (0.08, 0.08), (0.18, 0.12, 0.81))
    col.add_pyramid("frond_2", "secondary", (-0.09, 0.07, 0.58), (0.08, 0.08), (-0.17, 0.14, 0.79))
    col.add_pyramid("frond_3", "weak_accent", (0.05, -0.10, 0.58), (0.08, 0.08), (0.11, -0.19, 0.80))
    col.add_pyramid("frond_4", "secondary", (-0.08, -0.08, 0.58), (0.08, 0.08), (-0.16, -0.15, 0.77))
    col.normalize_grounded_height(0.85)
    return col


def build_f5_nave_gargoyle() -> AngularCollector:
    """Floor 5: 1.15 m crouched angular stone gargoyle on church pedestal."""
    col = AngularCollector()
    # Weathered stone pedestal split left/right + cornice slab (0.00..0.44)
    col.add_split_plinth("ped", "primary", "secondary", 0.0, 0.44, 0.52, 0.46, stepped=True)
    # Crouched muscular angular haunches (back) & hunched ribcage (forward +X)
    col.add_box("haunch_l", "primary", (-0.11, -0.11, 0.57), (0.22, 0.14, 0.24), (0.0, 0.22, 0.0))
    col.add_box("haunch_r", "primary", (-0.11, 0.11, 0.57), (0.22, 0.14, 0.24), (0.0, 0.22, 0.0))
    col.add_frustum("chest", "primary", (0.04, 0.0), 0.54, 0.82, (0.24, 0.26), (0.20, 0.22), top_offset_xy=(0.06, 0.0))
    # Braced angular forelegs gripping the pedestal ledge
    for s, tag in ((-1.0, "l"), (1.0, "r")):
        col.add_strut(f"foreleg_{tag}", "bone_horn", (0.11, s * 0.13, 0.72), (0.20, s * 0.14, 0.46), 0.036, 0.028)
        col.add_pyramid(f"foreleg_{tag}", "bone_horn", (0.22, s * 0.14, 0.45), (0.08, 0.07), (0.29, s * 0.15, 0.44))
    # Fierce jutting horned head (+X) with angular jaws & glowing eyes
    col.add_box("head", "bone_horn", (0.21, 0.0, 0.84), (0.20, 0.15, 0.15), (0.0, 0.18, 0.0))
    col.add_box("head", "secondary", (0.28, 0.0, 0.77), (0.13, 0.11, 0.055), (0.0, 0.35, 0.0))
    for s in (-1.0, 1.0):
        col.add_pyramid("head", "secondary", (0.16, s * 0.06, 0.91), (0.045, 0.045), (0.06, s * 0.14, 1.03))
        col.add_octahedron("head", "weak_accent", (0.28, s * 0.048, 0.86), (0.018, 0.018, 0.018))
    # Sharp folded angular bat-wings swept up and back (0.72..1.15)
    wing_prof = [(-0.02, 0.74), (0.06, 0.84), (-0.14, 1.15), (-0.28, 1.02), (-0.24, 0.72)]
    for s, tag in ((-1.0, "l"), (1.0, "r")):
        y0, y1 = (s * 0.11, s * 0.16) if s > 0 else (s * 0.16, s * 0.11)
        col.add_profile_extrude_y(f"wing_{tag}", "secondary", wing_prof, y0, y1)
        col.add_strut(f"wing_{tag}", "bone_horn", (0.02, s * 0.14, 0.78), (-0.14, s * 0.21, 1.15), 0.022, 0.014)
    # Angular ridged tail curling over rear edge
    col.add_strut("tail", "secondary", (-0.18, 0.0, 0.54), (-0.28, 0.0, 0.64), 0.026, 0.016)
    col.normalize_grounded_height(1.15)
    return col


def build_f5_stone_coffin() -> AngularCollector:
    """Floor 5: 0.90 m carved stone sarcophagus resting on angular paw blocks."""
    col = AngularCollector()
    # 4 chunky stone lion-paw corner blocks (0.00..0.14)
    for idx, (sx, sy) in enumerate(((-1, -1), (1, -1), (1, 1), (-1, 1))):
        col.add_frustum(f"paw_{idx}", "secondary", (sx * 0.22, sy * 0.44), 0.0, 0.14, (0.16, 0.18), (0.13, 0.15))
    # Heavy tapered hexagonal-plan stone sarcophagus trough (0.14..0.60) split into 4 wall slabs
    # (length along Y: -0.58 to +0.58 -> 1.16 m wide horizontal monument, depth along X: 0.64 m)
    col.add_box("trough_f", "primary", (0.21, 0.0, 0.37), (0.16, 1.12, 0.46))
    col.add_box("trough_b", "primary", (-0.21, 0.0, 0.37), (0.16, 1.12, 0.46))
    col.add_box("trough_l", "primary", (0.0, -0.49, 0.37), (0.46, 0.16, 0.46))
    col.add_box("trough_r", "primary", (0.0, 0.49, 0.37), (0.46, 0.16, 0.46))
    # Bottom floor stone inside trough
    col.add_box("trough_bot", "secondary", (0.0, 0.0, 0.20), (0.36, 0.92, 0.12))
    # Gabled carved stone slab lid (0.60..0.90) split into left/right halves along Y
    lid_xz = [(-0.34, 0.60), (0.34, 0.60), (0.29, 0.72), (0.0, 0.87), (-0.29, 0.72)]
    col.add_profile_extrude_y("lid_l", "bone_horn", lid_xz, -0.60, 0.0)
    col.add_profile_extrude_y("lid_r", "bone_horn", lid_xz, 0.0, 0.60)
    # Carved relief sword/cross emblem & teal chancel seal along ridge top (0.85..0.90)
    col.add_box("relief", "secondary", (0.0, 0.0, 0.865), (0.075, 0.76, 0.055))
    col.add_box("relief", "secondary", (0.0, 0.18, 0.865), (0.26, 0.075, 0.055))
    col.add_octahedron("seal", "weak_accent", (0.0, 0.18, 0.88), (0.05, 0.05, 0.04))
    col.normalize_grounded_height(0.90)
    return col


def build_f6_orrery_machine() -> AngularCollector:
    """Floor 6: 1.30 m faceted brass astrolabe/orrery machine with glowing astral core."""
    col = AngularCollector()
    # Tall indigo-slate & brass hexagonal pedestal split left/right (0.00..0.62)
    col.add_half_hex_frustum("base_l", "primary", (0.0, 0.0), 0.0, 0.14, 0.27, 0.23, side=1)
    col.add_half_hex_frustum("base_r", "primary", (0.0, 0.0), 0.0, 0.14, 0.27, 0.23, side=-1)
    col.add_half_hex_frustum("col_l", "primary", (0.0, 0.0), 0.14, 0.56, 0.16, 0.13, side=1)
    col.add_half_hex_frustum("col_r", "primary", (0.0, 0.0), 0.14, 0.56, 0.16, 0.13, side=-1)
    col.add_hex_frustum("collar", "secondary", (0.0, 0.0), 0.56, 0.65, 0.18, 0.14)
    # Arched angular brass meridian cradle supporting the astrolabe rings (center at z=0.98)
    center = np.array([0.0, 0.0, 0.98])
    col.add_strut("cradle_l", "secondary", (0.0, -0.09, 0.64), (0.0, -0.28, 0.84), 0.020)
    col.add_strut("cradle_r", "secondary", (0.0, 0.09, 0.64), (0.0, 0.28, 0.84), 0.020)
    # Outer 6-sided open brass astrolabe ring (6 angular struts, tilted 22 deg around X)
    r_out = 0.30
    rot1 = np.array(Euler((math.radians(22.0), math.radians(12.0), 0.0), "XYZ").to_matrix())
    pts1 = [center + rot1 @ np.array([r_out * math.cos(i * math.pi / 3), 0.0, r_out * math.sin(i * math.pi / 3)]) for i in range(6)]
    for i in range(6):
        grp = "ring_out_a" if i < 3 else "ring_out_b"
        col.add_strut(grp, "secondary", tuple(pts1[i]), tuple(pts1[(i + 1) % 6]), 0.017)
    # Inner intersecting 6-sided open brass ring (tilted opposite)
    r_in = 0.22
    rot2 = np.array(Euler((math.radians(-30.0), math.radians(20.0), math.radians(65.0)), "XYZ").to_matrix())
    pts2 = [center + rot2 @ np.array([r_in * math.cos(i * math.pi / 3), 0.0, r_in * math.sin(i * math.pi / 3)]) for i in range(6)]
    for i in range(6):
        grp = "ring_in_a" if i < 3 else "ring_in_b"
        col.add_strut(grp, "bone_horn", tuple(pts2[i]), tuple(pts2[(i + 1) % 6]), 0.014)
    # Glowing cyan faceted astral sun octahedron at center + 2 orbital planetoids
    col.add_octahedron("sun_core", "weak_accent", tuple(center), (0.085, 0.085, 0.095))
    col.add_strut("orbit_1", "secondary", tuple(center), (0.16, 0.14, 1.07), 0.010)
    col.add_octahedron("orbit_1", "weak_accent", (0.16, 0.14, 1.07), (0.042, 0.042, 0.042))
    col.add_strut("orbit_2", "secondary", tuple(center), (-0.15, -0.14, 0.90), 0.010)
    col.add_octahedron("orbit_2", "bone_horn", (-0.15, -0.14, 0.90), (0.038, 0.038, 0.038))
    # Top spire finial (1.24..1.30)
    col.add_pyramid("finial", "secondary", (0.0, 0.0, 1.24), (0.055, 0.055), (0.0, 0.0, 1.32))
    col.normalize_grounded_height(1.30)
    return col


def build_f6_scholar_statue() -> AngularCollector:
    """Floor 6: 1.55 m chiseled scholar bust on tall fluted column plinth."""
    col = AngularCollector()
    # Stepped base split left/right (0.00..0.16)
    col.add_box("base_l", "primary", (0.0, -0.125, 0.08), (0.44, 0.25, 0.16))
    col.add_box("base_r", "primary", (0.0, 0.125, 0.08), (0.44, 0.25, 0.16))
    # Tall 6-sided fluted column shaft split into lower & upper halves (0.16..0.94)
    col.add_half_hex_frustum("shaft_lo_l", "primary", (0.0, 0.0), 0.16, 0.56, 0.175, 0.16, side=1)
    col.add_half_hex_frustum("shaft_lo_r", "primary", (0.0, 0.0), 0.16, 0.56, 0.175, 0.16, side=-1)
    col.add_half_hex_frustum("shaft_hi_l", "primary", (0.0, 0.0), 0.56, 0.92, 0.16, 0.15, side=1)
    col.add_half_hex_frustum("shaft_hi_r", "primary", (0.0, 0.0), 0.56, 0.92, 0.16, 0.15, side=-1)
    # Capital shelf + open gilded ledger plaque on front (+X)
    col.add_frustum("capital", "secondary", (0.0, 0.0), 0.92, 1.03, (0.34, 0.34), (0.44, 0.44))
    col.add_box("ledger", "weak_accent", (0.18, 0.0, 0.72), (0.055, 0.20, 0.22), (0.0, -0.22, 0.0))
    # Chiseled scholar bust torso & draped cloak shoulders (1.03..1.34)
    col.add_frustum("bust_l", "bone_horn", (0.0, -0.105), 1.03, 1.32, (0.20, 0.18), (0.22, 0.21))
    col.add_frustum("bust_r", "bone_horn", (0.0, 0.105), 1.03, 1.32, (0.20, 0.18), (0.22, 0.21))
    col.add_box("sash", "secondary", (0.11, 0.0, 1.18), (0.045, 0.32, 0.08), (0.45, 0.0, 0.0))
    # Angular faceted bearded head gazing forward (+X) + scholar mortar/miter cap (1.32..1.55)
    col.add_hex_frustum("head", "bone_horn", (0.01, 0.0), 1.31, 1.50, (0.105, 0.095), (0.11, 0.10))
    col.add_pyramid("head", "bone_horn", (0.09, 0.0, 1.33), (0.09, 0.10), (0.12, 0.0, 1.24))  # chiseled beard
    col.add_box("head", "bone_horn", (0.115, 0.0, 1.43), (0.04, 0.032, 0.06))  # angular nose ridge
    col.add_frustum("cap", "secondary", (0.0, 0.0), 1.49, 1.56, (0.20, 0.20), (0.26, 0.26))
    col.normalize_grounded_height(1.55)
    return col


def build_f7_viaduct_gargoyle() -> AngularCollector:
    """Floor 7: 1.25 m tall winged gothic basalt gargoyle on bridge-pier corbel plinth."""
    col = AngularCollector()
    # Narrow tall buttressed bridge-pier corbel plinth (0.00..0.52)
    col.add_split_plinth("pier", "primary", "secondary", 0.0, 0.52, 0.42, 0.38, stepped=True)
    # Perched angular sentinel body leaning forward (+X) (0.52..0.96)
    col.add_frustum("body_lo", "primary", (-0.02, 0.0), 0.52, 0.74, (0.22, 0.24), (0.20, 0.22), top_offset_xy=(0.04, 0.0))
    col.add_frustum("body_hi", "primary", (0.03, 0.0), 0.74, 0.98, (0.20, 0.22), (0.18, 0.24), top_offset_xy=(0.05, 0.0))
    # Taloned perched hind legs & claws gripping front ledge
    for s, tag in ((-1.0, "l"), (1.0, "r")):
        col.add_strut(f"claw_{tag}", "secondary", (0.04, s * 0.11, 0.64), (0.16, s * 0.13, 0.52), 0.032, 0.026)
        col.add_pyramid(f"claw_{tag}", "bone_horn", (0.18, s * 0.13, 0.52), (0.06, 0.06), (0.25, s * 0.14, 0.50))
    # Horned gothic skull-like head jutting forward (+X) (0.94..1.14)
    col.add_box("head", "bone_horn", (0.15, 0.0, 1.02), (0.20, 0.14, 0.14), (0.0, 0.22, 0.0))
    for s in (-1.0, 1.0):
        col.add_pyramid("head", "secondary", (0.11, s * 0.06, 1.08), (0.045, 0.045), (-0.03, s * 0.16, 1.24))
        col.add_octahedron("head", "weak_accent", (0.22, s * 0.045, 1.03), (0.018, 0.018, 0.018))
    # Dramatic WIDE outstretched gothic wings (multi-faceted spar + angular blades, spanning Y ~ +/-0.52m, Z up to 1.25m!)
    for s, tag in ((-1.0, "l"), (1.0, "r")):
        # Upper wing spar
        col.add_strut(f"wing_up_{tag}", "secondary", (0.0, s * 0.11, 0.90), (-0.12, s * 0.46, 1.24), 0.026, 0.016)
        col.add_strut(f"wing_up_{tag}", "secondary", (-0.12, s * 0.46, 1.24), (-0.22, s * 0.54, 1.04), 0.018, 0.012)
        # Angular webbed wing blade (3-sided / 4-sided thin faceted slab)
        col.add_box(f"wing_web_{tag}", "primary", (-0.09, s * 0.30, 1.01), (0.055, 0.34, 0.22), (s * 0.38, -0.18, s * -0.25))
        col.add_pyramid(f"wing_web_{tag}", "primary", (-0.15, s * 0.44, 0.92), (0.05, 0.18), (-0.20, s * 0.52, 0.72))
    # Spiked dorsal crest
    col.add_pyramid("crest", "secondary", (-0.05, 0.0, 0.86), (0.06, 0.05), (-0.16, 0.0, 0.96))
    col.normalize_grounded_height(1.25)
    return col


def build_f7_ossuary_coffin() -> AngularCollector:
    """Floor 7: 1.10 m pewter-banded basalt ossuary casket on stepped bier-plinth."""
    col = AngularCollector()
    # Stepped basalt bier-plinth split left/right (0.00..0.16)
    col.add_box("bier_l", "secondary", (0.0, -0.15, 0.075), (0.40, 0.30, 0.15))
    col.add_box("bier_r", "secondary", (0.0, 0.15, 0.075), (0.40, 0.30, 0.15))
    # Upright monumental 6-sided basalt coffin body split into lower/upper front/back slabs (0.15..1.04)
    lo_yz = [(-0.18, 0.15), (0.18, 0.15), (0.27, 0.56), (-0.27, 0.56)]
    hi_yz = [(-0.27, 0.56), (0.27, 0.56), (0.29, 0.76), (0.17, 1.03), (-0.17, 1.03), (-0.29, 0.76)]
    col.add_profile_extrude_x("back_lo", "primary", lo_yz, -0.15, -0.01)
    col.add_profile_extrude_x("back_hi", "primary", hi_yz, -0.15, -0.01)
    col.add_profile_extrude_x("front_lo", "primary", lo_yz, -0.01, 0.13, end_taper_hi=0.80)
    col.add_profile_extrude_x("front_hi", "primary", hi_yz, -0.01, 0.13, end_taper_hi=0.80)
    # Gleaming pewter bands & corner brackets
    col.add_box("pewter_lo", "secondary", (0.0, 0.0, 0.34), (0.27, 0.48, 0.055))
    col.add_box("pewter_mid", "secondary", (0.0, 0.0, 0.62), (0.28, 0.57, 0.062))
    col.add_box("pewter_hi", "secondary", (0.0, 0.0, 0.88), (0.26, 0.50, 0.055))
    # Bone skull-and-rib reliquary emblem inset in upper front (+X)
    col.add_octahedron("emblem", "bone_horn", (0.135, 0.0, 0.77), (0.045, 0.075, 0.085))
    col.add_box("emblem", "weak_accent", (0.155, 0.0, 0.79), (0.025, 0.095, 0.026))
    # Peaked gothic gable crown finial (1.03..1.10)
    col.add_pyramid("crown", "secondary", (0.0, 0.0, 1.02), (0.16, 0.24), (0.0, 0.0, 1.12))
    col.normalize_grounded_height(1.10)
    return col


def build_f8_sanctum_statue() -> AngularCollector:
    """Floor 8: 1.75 m tall winged reliquary angel statue with inverted sword & halo."""
    col = AngularCollector()
    # Grand stepped crimson-and-gold cathedral plinth (0.00..0.44)
    col.add_split_plinth("plinth", "primary", "secondary", 0.0, 0.44, 0.54, 0.54, stepped=True)
    # Tall regal robed angel lower figure split left/right (0.44..1.04)
    col.add_half_hex_frustum("robe_l", "primary", (0.0, 0.0), 0.44, 1.04, (0.21, 0.22), (0.15, 0.17), side=1)
    col.add_half_hex_frustum("robe_r", "primary", (0.0, 0.0), 0.44, 1.04, (0.21, 0.22), (0.15, 0.17), side=-1)
    # Golden armored torso & broad shoulders (1.04..1.42)
    col.add_frustum("torso", "secondary", (0.0, 0.0), 1.04, 1.42, (0.24, 0.26), (0.26, 0.36))
    # Stern bowed bone-ivory angel head + raised golden diamond halo crown (1.42..1.75)
    col.add_hex_frustum("head", "bone_horn", (0.02, 0.0), 1.42, 1.61, (0.095, 0.09), (0.10, 0.095))
    col.add_octahedron("halo", "secondary", (-0.06, 0.0, 1.60), (0.032, 0.17, 0.17))
    col.add_octahedron("halo", "weak_accent", (-0.05, 0.0, 1.60), (0.036, 0.065, 0.065))
    # Sweeping tall feathered angular cathedral wings (multi-blade chevron silhouette!)
    for s, tag in ((-1.0, "l"), (1.0, "r")):
        col.add_box(f"wing_hi_{tag}", "bone_horn", (-0.11, s * 0.34, 1.42), (0.06, 0.44, 0.24), (s * 0.46, 0.10, s * -0.22))
        col.add_box(f"wing_lo_{tag}", "secondary", (-0.13, s * 0.30, 1.12), (0.055, 0.34, 0.30), (s * 0.22, 0.08, s * -0.18))
        col.add_pyramid(f"wing_lo_{tag}", "bone_horn", (-0.15, s * 0.42, 0.96), (0.055, 0.18), (-0.18, s * 0.50, 0.68))
    # Arms clasping an inverted golden reliquary sword vertically in front (+X)
    for s, tag in ((-1.0, "l"), (1.0, "r")):
        col.add_strut(f"arm_{tag}", "secondary", (0.0, s * 0.19, 1.34), (0.17, s * 0.07, 1.12), 0.038, 0.030)
    col.add_box("sword", "secondary", (0.20, 0.0, 1.13), (0.04, 0.26, 0.045))  # crossguard
    col.add_pyramid("sword", "bone_horn", (0.20, 0.0, 1.11), (0.045, 0.075), (0.20, 0.0, 0.54))  # downward blade
    col.add_octahedron("sword", "weak_accent", (0.20, 0.0, 1.24), (0.035, 0.04, 0.055))  # ruby pommel
    col.normalize_grounded_height(1.75)
    return col


def build_f8_reliquary_urn() -> AngularCollector:
    """Floor 8: 0.95 m gilded cathedral funerary urn with crimson facets & gothic spire."""
    col = AngularCollector()
    # Ornate stepped crimson-marble & gold base split left/right (0.00..0.14)
    col.add_box("base_l", "primary", (0.0, -0.105, 0.05), (0.36, 0.21, 0.10))
    col.add_box("base_r", "primary", (0.0, 0.105, 0.05), (0.36, 0.21, 0.10))
    col.add_half_hex_frustum("stem_l", "secondary", (0.0, 0.0), 0.10, 0.24, 0.15, 0.095, side=1)
    col.add_half_hex_frustum("stem_r", "secondary", (0.0, 0.0), 0.10, 0.24, 0.15, 0.095, side=-1)
    # Faceted gilded 6-sided chalice-urn belly split into lower/upper halves (0.24..0.64)
    col.add_half_hex_frustum("cup_lo_l", "secondary", (0.0, 0.0), 0.24, 0.45, 0.095, 0.225, side=1)
    col.add_half_hex_frustum("cup_lo_r", "secondary", (0.0, 0.0), 0.24, 0.45, 0.095, 0.225, side=-1)
    col.add_half_hex_frustum("cup_hi_a", "primary", (0.0, 0.0), 0.45, 0.64, 0.225, 0.145, side=1, rot_z=math.pi / 6.0)
    col.add_half_hex_frustum("cup_hi_b", "primary", (0.0, 0.0), 0.45, 0.64, 0.225, 0.145, side=-1, rot_z=math.pi / 6.0)
    # Twin swept golden gothic fin-handles along +/-Y
    for s, tag in ((-1.0, "l"), (1.0, "r")):
        col.add_strut(f"fin_{tag}", "secondary", (0.0, s * 0.18, 0.34), (0.0, s * 0.30, 0.50), 0.022, 0.018)
        col.add_strut(f"fin_{tag}", "secondary", (0.0, s * 0.30, 0.50), (0.0, s * 0.17, 0.65), 0.020, 0.016)
    # Front crimson ruby heart medallion (+X)
    col.add_octahedron("ruby", "weak_accent", (0.215, 0.0, 0.46), (0.038, 0.062, 0.085))
    # Faceted crown-spired reliquary lid + sharp golden spire finial (0.64..0.95)
    col.add_hex_frustum("lid", "secondary", (0.0, 0.0), 0.64, 0.74, 0.175, 0.09)
    col.add_pyramid("spire", "bone_horn", (0.0, 0.0, 0.74), (0.11, 0.11), (0.0, 0.0, 0.95))
    col.add_octahedron("spire", "weak_accent", (0.0, 0.0, 0.81), (0.055, 0.055, 0.045))
    col.normalize_grounded_height(0.95)
    return col


# ---------------------------------------------------------------------------
# 16 Decoration Roster Specifications (2 per floor across all 8 floors)
# ---------------------------------------------------------------------------
DECOR_SPECS: list[dict[str, Any]] = [
    # Floor 1 — Quarantine Close
    {
        "floor": 1,
        "district": "Quarantine Close",
        "id": "f1_plague_urn",
        "name": "Plague Funerary Urn",
        "height_m": 0.75,
        "material_sound": "stone",
        "builder": build_f1_plague_urn,
        "finishes": ("fungal_mycelia", "rusted_iron", "bone_ivory", "blood_maw"),
        "palette": {
            "primary": "#4a504e",
            "primary_accent": "#2c3230",
            "secondary": "#544c4a",
            "secondary_accent": "#78361c",
            "bone": "#cbc2a4",
            "accent": "#941e24",
        },
    },
    {
        "floor": 1,
        "district": "Quarantine Close",
        "id": "f1_quarantine_coffin",
        "name": "Iron-Bound Quarantine Coffin",
        "height_m": 1.15,
        "material_sound": "wood",
        "builder": build_f1_quarantine_coffin,
        "finishes": ("bone_ivory", "rusted_iron", "bone_ivory", "blood_maw"),
        "palette": {
            "primary": "#4e3c2e",
            "primary_accent": "#281e16",
            "secondary": "#4c4a4e",
            "secondary_accent": "#7c381a",
            "bone": "#cfc5a8",
            "accent": "#8c1e22",
        },
    },
    # Floor 2 — Anatomical Theatre
    {
        "floor": 2,
        "district": "Anatomical Theatre",
        "id": "f2_specimen_machine",
        "name": "Crank Surgical Specimen Apparatus",
        "height_m": 1.25,
        "material_sound": "metal",
        "builder": build_f2_specimen_machine,
        "finishes": ("fungal_mycelia", "tarnished_brass", "sickly_glow", "blood_maw"),
        "palette": {
            "primary": "#8e9888",
            "primary_accent": "#586054",
            "secondary": "#b68e42",
            "secondary_accent": "#346456",
            "bone": "#6ea89c",
            "accent": "#a41e28",
        },
    },
    {
        "floor": 2,
        "district": "Anatomical Theatre",
        "id": "f2_alembic_stand",
        "name": "Brass & Glass Alembic Retort Rack",
        "height_m": 1.05,
        "material_sound": "metal",
        "builder": build_f2_alembic_stand,
        "finishes": ("rusted_iron", "tarnished_brass", "sickly_glow", "charred_ember"),
        "palette": {
            "primary": "#4a4e4c",
            "primary_accent": "#2c302e",
            "secondary": "#be9646",
            "secondary_accent": "#326658",
            "bone": "#78bcb0",
            "accent": "#e8681c",
        },
    },
    # Floor 3 — Cinder Pumpworks
    {
        "floor": 3,
        "district": "Cinder Pumpworks",
        "id": "f3_boiler_machine",
        "name": "Riveted Angular Steam Pump",
        "height_m": 1.35,
        "material_sound": "metal",
        "builder": build_f3_boiler_machine,
        "finishes": ("rusted_iron", "charred_ember", "tarnished_brass", "charred_ember"),
        "palette": {
            "primary": "#483e3c",
            "primary_accent": "#823c1c",
            "secondary": "#342a28",
            "secondary_accent": "#c85618",
            "bone": "#a8763c",
            "accent": "#ff6a14",
        },
    },
    {
        "floor": 3,
        "district": "Cinder Pumpworks",
        "id": "f3_slag_brazier",
        "name": "Iron Coal Slag Brazier",
        "height_m": 0.95,
        "material_sound": "metal",
        "builder": build_f3_slag_brazier,
        "finishes": ("rusted_iron", "charred_ember", "bone_ivory", "charred_ember"),
        "palette": {
            "primary": "#3c3638",
            "primary_accent": "#6e3218",
            "secondary": "#2a2222",
            "secondary_accent": "#9e3e14",
            "bone": "#9c8a76",
            "accent": "#ff7218",
        },
    },
    # Floor 4 — Winter Conservatory
    {
        "floor": 4,
        "district": "Winter Conservatory",
        "id": "f4_weeping_statue",
        "name": "Hooded Stone Saint Statue",
        "height_m": 1.65,
        "material_sound": "stone",
        "builder": build_f4_weeping_statue,
        "finishes": ("fungal_mycelia", "chitin_carapace", "bone_ivory", "sickly_glow"),
        "palette": {
            "primary": "#8a9894",
            "primary_accent": "#4c625e",
            "secondary": "#36685e",
            "secondary_accent": "#22443e",
            "bone": "#c8d4cc",
            "accent": "#58cca0",
        },
    },
    {
        "floor": 4,
        "district": "Winter Conservatory",
        "id": "f4_stone_urn",
        "name": "Carved Conservatory Planter Urn",
        "height_m": 0.85,
        "material_sound": "stone",
        "builder": build_f4_stone_urn,
        "finishes": ("fungal_mycelia", "chitin_carapace", "bone_ivory", "sickly_glow"),
        "palette": {
            "primary": "#7e8e88",
            "primary_accent": "#445a54",
            "secondary": "#3c7466",
            "secondary_accent": "#264e44",
            "bone": "#bfd0c6",
            "accent": "#54d49a",
        },
    },
    # Floor 5 — Flooded Chancel
    {
        "floor": 5,
        "district": "Flooded Chancel",
        "id": "f5_nave_gargoyle",
        "name": "Crouched Nave Stone Gargoyle",
        "height_m": 1.15,
        "material_sound": "stone",
        "builder": build_f5_nave_gargoyle,
        "finishes": ("abyssal_flesh", "chitin_carapace", "bone_ivory", "sickly_glow"),
        "palette": {
            "primary": "#58625e",
            "primary_accent": "#2e443e",
            "secondary": "#40504a",
            "secondary_accent": "#263c36",
            "bone": "#b6b49e",
            "accent": "#34c2b2",
        },
    },
    {
        "floor": 5,
        "district": "Flooded Chancel",
        "id": "f5_stone_coffin",
        "name": "Carved Chancel Stone Sarcophagus",
        "height_m": 0.90,
        "material_sound": "stone",
        "builder": build_f5_stone_coffin,
        "finishes": ("fungal_mycelia", "rusted_iron", "bone_ivory", "sickly_glow"),
        "palette": {
            "primary": "#626a62",
            "primary_accent": "#32443c",
            "secondary": "#4c463e",
            "secondary_accent": "#2e463e",
            "bone": "#c2bca6",
            "accent": "#2ea89c",
        },
    },
    # Floor 6 — Astral Scriptorium
    {
        "floor": 6,
        "district": "Astral Scriptorium",
        "id": "f6_orrery_machine",
        "name": "Faceted Brass Astrolabe Orrery",
        "height_m": 1.30,
        "material_sound": "metal",
        "builder": build_f6_orrery_machine,
        "finishes": ("void_shadow", "tarnished_brass", "bone_ivory", "sickly_glow"),
        "palette": {
            "primary": "#26304c",
            "primary_accent": "#3c4c72",
            "secondary": "#d4a644",
            "secondary_accent": "#467088",
            "bone": "#e0d4b0",
            "accent": "#4ad0ea",
        },
    },
    {
        "floor": 6,
        "district": "Astral Scriptorium",
        "id": "f6_scholar_statue",
        "name": "Chiseled Scholar Bust on Plinth",
        "height_m": 1.55,
        "material_sound": "stone",
        "builder": build_f6_scholar_statue,
        "finishes": ("void_shadow", "tarnished_brass", "bone_ivory", "sickly_glow"),
        "palette": {
            "primary": "#323c58",
            "primary_accent": "#1c2236",
            "secondary": "#cc9e42",
            "secondary_accent": "#446880",
            "bone": "#d8d0be",
            "accent": "#4ec8e2",
        },
    },
    # Floor 7 — Mourning Viaduct
    {
        "floor": 7,
        "district": "Mourning Viaduct",
        "id": "f7_viaduct_gargoyle",
        "name": "Winged Gothic Viaduct Gargoyle",
        "height_m": 1.25,
        "material_sound": "stone",
        "builder": build_f7_viaduct_gargoyle,
        "finishes": ("abyssal_flesh", "rusted_iron", "bone_ivory", "blood_maw"),
        "palette": {
            "primary": "#3a3e46",
            "primary_accent": "#202228",
            "secondary": "#6a727e",
            "secondary_accent": "#424852",
            "bone": "#cfc6b0",
            "accent": "#b0264c",
        },
    },
    {
        "floor": 7,
        "district": "Mourning Viaduct",
        "id": "f7_ossuary_coffin",
        "name": "Pewter-Banded Basalt Ossuary Casket",
        "height_m": 1.10,
        "material_sound": "stone",
        "builder": build_f7_ossuary_coffin,
        "finishes": ("abyssal_flesh", "rusted_iron", "bone_ivory", "blood_maw"),
        "palette": {
            "primary": "#343840",
            "primary_accent": "#1e2026",
            "secondary": "#7e8692",
            "secondary_accent": "#4c525e",
            "bone": "#d8ceb4",
            "accent": "#982648",
        },
    },
    # Floor 8 — Inverted Reliquary
    {
        "floor": 8,
        "district": "Inverted Reliquary",
        "id": "f8_sanctum_statue",
        "name": "Winged Reliquary Angel Statue",
        "height_m": 1.75,
        "material_sound": "stone",
        "builder": build_f8_sanctum_statue,
        "finishes": ("blood_maw", "tarnished_brass", "bone_ivory", "blood_maw"),
        "palette": {
            "primary": "#681822",
            "primary_accent": "#3a0c10",
            "secondary": "#d8aa3e",
            "secondary_accent": "#8c5c18",
            "bone": "#e8dec2",
            "accent": "#ec3038",
        },
    },
    {
        "floor": 8,
        "district": "Inverted Reliquary",
        "id": "f8_reliquary_urn",
        "name": "Gilded Cathedral Funerary Urn",
        "height_m": 0.95,
        "material_sound": "metal",
        "builder": build_f8_reliquary_urn,
        "finishes": ("blood_maw", "tarnished_brass", "bone_ivory", "blood_maw"),
        "palette": {
            "primary": "#721a24",
            "primary_accent": "#3c0c12",
            "secondary": "#deb042",
            "secondary_accent": "#8e5e18",
            "bone": "#ece2c6",
            "accent": "#f4343c",
        },
    },
]


# ---------------------------------------------------------------------------
# Rigid-Body Shatter & Settled-Rubble Physics (20 frames @ 15 fps)
# ---------------------------------------------------------------------------
def _rodrigues(axis: np.ndarray, angle: float) -> np.ndarray:
    """3x3 rotation matrix for rotation around unit axis by angle (radians)."""
    norm = float(np.linalg.norm(axis))
    if norm < 1e-10 or abs(angle) < 1e-10:
        return np.eye(3, dtype=np.float64)
    k = axis / norm
    kx, ky, kz = k[0], k[1], k[2]
    K = np.array([[0.0, -kz, ky], [kz, 0.0, -kx], [-ky, kx, 0.0]], dtype=np.float64)
    return np.eye(3, dtype=np.float64) + math.sin(angle) * K + (1.0 - math.cos(angle)) * (K @ K)


def _rot_to_axis_angle(R: np.ndarray) -> tuple[np.ndarray, float]:
    """Extract unit rotation axis and angle in [0, pi] from a 3x3 SO(3) matrix."""
    tr = float(np.trace(R))
    cos_a = max(-1.0, min(1.0, 0.5 * (tr - 1.0)))
    angle = math.acos(cos_a)
    if angle < 1e-6:
        return np.array([0.0, 0.0, 1.0], dtype=np.float64), 0.0
    if abs(angle - math.pi) < 1e-4:
        # 180-degree rotation: extract axis from diagonal of (R + I)/2
        diag = np.clip(0.5 * (np.diag(R) + 1.0), 0.0, 1.0)
        idx = int(np.argmax(diag))
        ax = np.zeros(3, dtype=np.float64)
        ax[idx] = math.sqrt(diag[idx])
        for j in range(3):
            if j != idx:
                ax[j] = R[idx, j] / max(2.0 * ax[idx], 1e-8)
        n = float(np.linalg.norm(ax))
        return (ax / n if n > 1e-8 else np.array([1.0, 0.0, 0.0])), math.pi
    ax = np.array([R[2, 1] - R[1, 2], R[0, 2] - R[2, 0], R[1, 0] - R[0, 1]], dtype=np.float64)
    ax /= max(2.0 * math.sin(angle), 1e-8)
    return ax, angle


def _flat_rest_rotation(local_pts: np.ndarray, yaw: float) -> np.ndarray:
    """Compute a 3x3 rotation placing a piece's thinnest principal axis along +Z."""
    # Search PCA axes + world axes to guarantee absolute minimum vertical thickness
    candidates: list[np.ndarray] = [
        np.array([1.0, 0.0, 0.0]),
        np.array([0.0, 1.0, 0.0]),
        np.array([0.0, 0.0, 1.0]),
    ]
    centered = local_pts - local_pts.mean(axis=0, keepdims=True)
    if len(centered) >= 3:
        _, _, vt = np.linalg.svd(centered, full_matrices=False)
        for row in vt:
            n = float(np.linalg.norm(row))
            if n > 1e-8:
                candidates.append(row / n)

    best_u = np.array([0.0, 0.0, 1.0])
    best_span = float("inf")
    for u in candidates:
        proj = centered @ u
        span = float(proj.max() - proj.min())
        if span < best_span:
            best_span = span
            best_u = u

    # Build right-handed basis where best_u maps to +Z
    z_src = best_u
    ref = np.array([1.0, 0.0, 0.0]) if abs(z_src[0]) < 0.85 else np.array([0.0, 1.0, 0.0])
    x_src = np.cross(ref, z_src)
    x_src /= max(float(np.linalg.norm(x_src)), 1e-8)
    y_src = np.cross(z_src, x_src)
    # Rows of R_flat are x_src, y_src, z_src -> maps x_src->+X, y_src->+Y, z_src->+Z
    R_flat = np.vstack([x_src, y_src, z_src])
    if np.linalg.det(R_flat) < 0:
        R_flat[1] = -R_flat[1]
    R_yaw = _rodrigues(np.array([0.0, 0.0, 1.0]), yaw)
    return R_yaw @ R_flat


def evaluate_destructible_frames(
    spec: dict[str, Any],
    col: AngularCollector,
) -> tuple[list[np.ndarray], list[tuple[str, list[tuple[np.ndarray, np.ndarray]]]], list[str]]:
    """Generate 20-frame destructible animation:
    f0: intact (z_min = 0.000 m)
    f1..14: shatter (fracture outward on distinct parabolic arcs, tumble, bounce once)
    f15..19: rubble (settled flat fragments on z = 0.000 m, height < 30% of intact height)
    """
    seed = int(hashlib.sha256(spec["id"].encode("utf-8")).hexdigest()[:8], 16)
    rng = np.random.default_rng(seed)

    # Group chunks by structural piece ID so multi-part pieces move rigidly together
    groups_order: list[str] = []
    group_chunks: dict[str, list[int]] = {}
    for ci, ch in enumerate(col.chunks):
        g = ch["group"]
        if g not in group_chunks:
            groups_order.append(g)
            group_chunks[g] = []
        group_chunks[g].append(ci)

    all_rest_pts = np.concatenate([c["tris_v"].reshape(-1, 3) for c in col.chunks], axis=0)
    intact_h = float(all_rest_pts[:, 2].max() - all_rest_pts[:, 2].min())
    max_allowed_rubble_z = intact_h * MAX_RUBBLE_RATIO

    # Precompute deterministic ballistic + landing parameters per structural piece
    piece_params: dict[str, dict[str, Any]] = {}
    n_groups = len(groups_order)
    # Sort pieces deterministically around azimuth for clean non-overlapping rubble scatter
    centroids: dict[str, np.ndarray] = {}
    pts_by_group: dict[str, np.ndarray] = {}
    for g in groups_order:
        g_pts = np.concatenate([col.chunks[ci]["tris_v"].reshape(-1, 3) for ci in group_chunks[g]], axis=0)
        pts_by_group[g] = g_pts
        centroids[g] = g_pts.mean(axis=0)

    # Assign evenly spaced fallback azimuths for pieces centered near (0, 0)
    for gi, g in enumerate(groups_order):
        c = centroids[g]
        g_pts = pts_by_group[g]
        local_pts = g_pts - c[None, :]
        h_frac = max(0.0, min(1.0, float(c[2]) / max(intact_h, 1e-4)))

        radial_xy = np.array([c[0], c[1]], dtype=np.float64)
        rad_len = float(np.linalg.norm(radial_xy))
        if rad_len > 0.035:
            az = math.atan2(radial_xy[1], radial_xy[0]) + float(rng.uniform(-0.32, 0.32))
        else:
            az = (gi / max(n_groups, 1)) * 2.0 * math.pi + float(rng.uniform(-0.22, 0.22))
        dir_xy = np.array([math.cos(az), math.sin(az)], dtype=np.float64)

        # Compact realistic scatter radius (~0.24..0.72 m) suitable for dungeon wall margins
        scale_r = 0.72 + 0.28 * min(1.3, intact_h)
        travel = float(rng.uniform(0.22, 0.56)) * scale_r * (0.78 + 0.44 * h_frac)
        rest_xy = np.array([c[0], c[1]], dtype=np.float64) + dir_xy * travel

        # Resting flat orientation so piece lies cleanly on its thinnest axis
        rest_yaw = az + float(rng.uniform(-0.8, 0.8))
        R_rest = _flat_rest_rotation(local_pts, rest_yaw)
        rot_local = local_pts @ R_rest.T
        min_z_local = float(rot_local[:, 2].min())
        max_z_local = float(rot_local[:, 2].max())
        piece_flat_h = max_z_local - min_z_local

        # If any piece's flat thickness would ever approach the 30% cap, apply a subtle
        # fracture-flattening crush factor ONLY as it shatters into rubble (0% at f0).
        crush_z = 1.0
        if piece_flat_h > max_allowed_rubble_z * 0.90:
            crush_z = (max_allowed_rubble_z * 0.86) / max(piece_flat_h, 1e-6)

        z_rest = -min_z_local * crush_z

        # Timing across f1..14 (normalized t = f / 14.0) so f7 is vividly airborne mid-shatter
        t_hit = 0.56 + 0.14 * h_frac + float(rng.uniform(-0.03, 0.03))
        t_bounce = float(rng.uniform(0.20, 0.25))
        t_settle = min(0.96, t_hit + t_bounce)

        # Parabolic arc loft & single bounce height
        arc_h = (0.20 + 0.28 * h_frac + float(rng.uniform(0.02, 0.12))) * min(1.30, 0.70 + 0.48 * intact_h)
        bounce_h = (0.055 + 0.075 * h_frac + float(rng.uniform(0.0, 0.035))) * min(1.2, 0.75 + 0.35 * intact_h)

        # Lively tumble axis (orthogonal to travel + slight chaotic twist)
        tumble_ax = np.array([-dir_xy[1], dir_xy[0], float(rng.uniform(-0.45, 0.45))], dtype=np.float64)
        tumble_ax /= max(float(np.linalg.norm(tumble_ax)), 1e-8)
        spin_dir = 1.0 if (gi % 2 == 0) else -1.0
        rest_ax, rest_ang = _rot_to_axis_angle(R_rest)

        piece_params[g] = {
            "c0": c,
            "rest_xy": rest_xy,
            "z_rest": z_rest,
            "R_rest": R_rest,
            "rest_ax": rest_ax,
            "rest_ang": rest_ang,
            "tumble_ax": tumble_ax,
            "spin_dir": spin_dir,
            "t_hit": t_hit,
            "t_bounce": t_bounce,
            "t_settle": t_settle,
            "arc_h": arc_h,
            "bounce_h": bounce_h,
            "crush_z": crush_z,
        }

    frame_positions: list[np.ndarray] = []
    frame_names: list[str] = []
    ident = np.eye(3, dtype=np.float64)

    tag_origin_f: list[tuple[np.ndarray, np.ndarray]] = []
    tag_center_f: list[tuple[np.ndarray, np.ndarray]] = []
    tag_top_f: list[tuple[np.ndarray, np.ndarray]] = []
    tag_head_f: list[tuple[np.ndarray, np.ndarray]] = []
    tag_weak_f: list[tuple[np.ndarray, np.ndarray]] = []
    tag_weap_f: list[tuple[np.ndarray, np.ndarray]] = []

    for f in range(NUM_FRAMES):
        if f == 0:
            frame_names.append("intact_00")
        elif f <= 14:
            frame_names.append(f"shatter_{f:02d}")
        else:
            frame_names.append(f"rubble_{f:02d}")

        t = f / 14.0  # f=0 -> 0.0, f=14 -> 1.0, f=15..19 -> >1.0 (settled)

        parts_out: list[np.ndarray] = []
        for ch in col.chunks:
            pts = ch["tris_v"].reshape(-1, 3)
            if f == 0:
                parts_out.append(pts.copy())
                continue

            p = piece_params[ch["group"]]
            c0 = p["c0"]
            local = pts - c0[None, :]

            t_hit = p["t_hit"]
            t_settle = p["t_settle"]
            t_bounce = p["t_bounce"]

            if t <= t_hit:
                u = t / max(t_hit, 1e-6)
                # Horizontal ballistic travel (first 78% of total scatter)
                xy_frac = 0.78 * u
                # Exact constant-gravity parabola from c0[2] to z_rest with loft arc_h
                z_cur = (1.0 - u) * c0[2] + u * p["z_rest"] + 4.0 * p["arc_h"] * u * (1.0 - u)
            elif t <= t_settle:
                w = (t - t_hit) / max(t_bounce, 1e-6)
                # Decelerating skid during single bounce (remaining 22% of scatter)
                xy_frac = 0.78 + 0.22 * (1.0 - (1.0 - w) * (1.0 - w))
                # Single parabolic floor bounce
                z_cur = p["z_rest"] + 4.0 * p["bounce_h"] * w * (1.0 - w)
            else:
                xy_frac = 1.0
                z_cur = p["z_rest"]

            xy_cur = c0[:2] * (1.0 - xy_frac) + p["rest_xy"] * xy_frac
            pos_cur = np.array([xy_cur[0], xy_cur[1], z_cur], dtype=np.float64)

            if t >= t_settle:
                R_cur = p["R_rest"]
                cur_crush = p["crush_z"]
            else:
                s = min(1.0, t / max(t_settle, 1e-6))
                # Smooth ease-out for settling into R_rest + full 2*pi lively mid-air tumble
                # (exp(tumble_ax * 2*pi) == I, so at s=1.0 it lands seamlessly on R_rest!)
                s_ease = 1.0 - (1.0 - s) * (1.0 - s)
                R_base = _rodrigues(p["rest_ax"], p["rest_ang"] * s_ease)
                R_spin = _rodrigues(p["tumble_ax"], p["spin_dir"] * 2.0 * math.pi * s_ease)
                R_cur = R_spin @ R_base
                cur_crush = 1.0 + (p["crush_z"] - 1.0) * s_ease

            world = local @ R_cur.T
            if cur_crush < 0.9999:
                world[:, 2] *= cur_crush
            world = world + pos_cur[None, :]
            parts_out.append(world)

        # Clamp each rigid piece cleanly against the dungeon floor z = 0.000 m so no
        # tumbling corner ever pokes below floor level during shatter or bounce.
        if f > 0:
            for g in groups_order:
                c_indices = group_chunks[g]
                g_min_z = min(float(parts_out[ci][:, 2].min()) for ci in c_indices)
                if g_min_z < 0.0:
                    lift = -g_min_z
                    for ci in c_indices:
                        parts_out[ci][:, 2] += lift

        all_p = np.concatenate(parts_out, axis=0)
        if f == 0:
            z0_shift = -float(all_p[:, 2].min())
            all_p[:, 2] += z0_shift
        frame_positions.append(all_p)

        lo = all_p.min(axis=0)
        hi = all_p.max(axis=0)
        center_pt = np.array([0.5 * (lo[0] + hi[0]), 0.5 * (lo[1] + hi[1]), 0.5 * (lo[2] + hi[2])], dtype=np.float64)
        top_pt = np.array([0.0, 0.0, float(hi[2])], dtype=np.float64)

        tag_origin_f.append((np.zeros(3, dtype=np.float64), ident))
        tag_center_f.append((center_pt, ident))
        tag_top_f.append((top_pt, ident))
        tag_head_f.append((top_pt, ident))
        tag_weak_f.append((center_pt, ident))
        tag_weap_f.append((center_pt, ident))

    tags = [
        ("tag_origin", tag_origin_f),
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
    """Pack per-triangle split flat vertices, UVs, tris, and exact per-frame flat normals."""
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


def _sha256_file(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def build_all() -> None:
    models_dir = THIS_DIR / "models"
    skins_dir = THIS_DIR / "skins"
    models_dir.mkdir(parents=True, exist_ok=True)
    skins_dir.mkdir(parents=True, exist_ok=True)

    # Remove stale TGA skins before rebuilding so skins/ stays clean with exactly 16 textures
    for old_tga in skins_dir.glob("*.tga"):
        old_tga.unlink()

    # Clear default Blender startup objects
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)

    entries: list[dict[str, Any]] = []
    seen_hashes: set[str] = set()
    seen_skins: set[str] = set()

    for idx, spec in enumerate(DECOR_SPECS, start=1):
        dec_id = spec["id"]
        floor_num = int(spec["floor"])
        fin_p, fin_s, fin_b, fin_a = spec["finishes"]

        # 1. Author 256x256 RGB555 + 4x4 Bayer ordered-dither TGA skin
        atlas = author_psx_atlas(
            primary_finish=fin_p,
            secondary_finish=fin_s,
            bone_finish=fin_b,
            accent_finish=fin_a,
            palette_override=spec["palette"],
            seed=700 + idx * 31,
            size=256,
        )
        _, skin_rel = save_hashed_tga(skins_dir, atlas, prefix=dec_id)

        # 2. Build pure angular flat-faceted geometry in Blender bmesh
        col = spec["builder"]()
        frame_positions, tags, frame_names = evaluate_destructible_frames(spec, col)
        uv, tris, frames_pn = _pack_flat_surface(col, frame_positions)

        # Sanity-check grounding & rubble height (< 30% intact height!)
        rest_p = frame_positions[0]
        rubble_p = frame_positions[-1]
        rest_z_min = float(rest_p[:, 2].min())
        rest_z_max = float(rest_p[:, 2].max())
        intact_h = rest_z_max - rest_z_min
        rubble_z_min = float(rubble_p[:, 2].min())
        rubble_z_max = float(rubble_p[:, 2].max())
        rubble_h = rubble_z_max - rubble_z_min
        rubble_ratio = rubble_h / max(intact_h, 1e-6)

        if abs(rest_z_min) > 0.002:
            raise RuntimeError(f"{dec_id}: intact z_min={rest_z_min:.4f}m != 0.000m")
        if abs(rubble_z_min) > 0.002:
            raise RuntimeError(f"{dec_id}: rubble z_min={rubble_z_min:.4f}m != 0.000m")
        if rubble_ratio >= 0.30:
            raise RuntimeError(
                f"{dec_id}: rubble height {rubble_h:.4f}m is {rubble_ratio*100:.1f}% >= 30% of intact {intact_h:.4f}m"
            )
        # Ensure zero floor penetration across all 20 frames
        min_z_all = min(float(fp[:, 2].min()) for fp in frame_positions)
        if min_z_all < -0.002:
            raise RuntimeError(f"{dec_id}: floor penetration min_z={min_z_all:.4f}m")

        # 3. Export MD3 v15
        md3_path = models_dir / f"{dec_id}.md3"
        info = write_md3(
            md3_path,
            surfaces=[(dec_id, skin_rel, uv, tris, frames_pn)],
            tags=tags,
            num_frames=NUM_FRAMES,
            frame_names=frame_names,
        )

        # 4. Validate via md3_writer.validate_md3()
        val = validate_md3(md3_path, base_dir=THIS_DIR, floating=False, max_total_tris=MAX_TRIS)
        for req_tag in ("tag_origin", "tag_center", "tag_top"):
            if req_tag not in val["tags"]:
                raise RuntimeError(f"{dec_id}: missing required tag {req_tag}")

        md3_sha = _sha256_file(md3_path)
        if md3_sha in seen_hashes:
            raise RuntimeError(f"{dec_id}: duplicate md3_sha256 {md3_sha}")
        seen_hashes.add(md3_sha)
        seen_skins.add(skin_rel)

        rubble_lo = rubble_p.min(axis=0)
        rubble_hi = rubble_p.max(axis=0)

        entry = {
            "floor": floor_num,
            "floor_label": f"Floor {floor_num}",
            "district": spec["district"],
            "id": dec_id,
            "name": spec["name"],
            "material_sound": spec["material_sound"],
            "style": "saturn_psx_angular",
            "model": f"models/{dec_id}.md3",
            "skin": skin_rel,
            "skins": [skin_rel],
            "tex_size": 256,
            "height_m": round(intact_h, 4),
            "rubble_height_m": round(rubble_h, 4),
            "rubble_height_ratio": round(rubble_ratio, 4),
            "tris": int(info["triangles"]),
            "triangles": int(info["triangles"]),
            "vertices": int(info["vertices"]),
            "surfaces": int(info["surfaces"]),
            "frames": NUM_FRAMES,
            "fps": FPS,
            "clips": {
                "intact": {"start": 0, "count": 1},
                "shatter": {"start": 1, "count": 14},
                "rubble": {"start": 15, "count": 5},
            },
            "tags": info["tags"],
            "bounds_rest_m": info["bounds_rest_m"],
            "bounds_rubble_m": {
                "min": [round(float(v), 4) for v in rubble_lo],
                "max": [round(float(v), 4) for v in rubble_hi],
                "size": [round(float(v), 4) for v in (rubble_hi - rubble_lo)],
            },
            "bounds_all_m": info["bounds_all_m"],
            "byte_size": int(info["byte_size"]),
            "md3_sha256": md3_sha,
            "validation": val,
        }
        entries.append(entry)
        print(
            f"[F{floor_num}] {dec_id:22s} | {info['triangles']:3d} tris | "
            f"H={intact_h:.3f}m -> rubble={rubble_h:.3f}m ({rubble_ratio*100:4.1f}%) | "
            f"z0={val['z_min_m']:.4f}m | sha={md3_sha[:12]}"
        )

    assert len(entries) == 16
    assert len(seen_hashes) == 16
    assert len(seen_skins) == 16

    manifest = {
        "schema_version": 1,
        "style": "saturn_psx_angular",
        "counts": {
            "total": len(entries),
            "floors": 8,
            "per_floor": 2,
            "unique_skins": len(seen_skins),
            "unique_md3_sha256": len(seen_hashes),
        },
        "entries": entries,
    }
    manifest_path = THIS_DIR / "manifest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"\nWrote {manifest_path} with {len(entries)}/16 validated destructible MD3 decorations.")


if __name__ == "__main__":
    build_all()
