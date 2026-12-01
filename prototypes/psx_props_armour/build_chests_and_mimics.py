#!/usr/bin/env python3
"""Build 8 Sega Saturn / PSX angular Floor Chest MD3s and 8 matching Floor Mimic MD3s.

Run in Blender 5.4:
    blender -b --factory-startup --python-exit-code 1 -P prototypes/psx_props_armour/build_chests_and_mimics.py

Strict style & technical rules:
  - STRICTLY ZERO spherical or cylindrical shapes: every chest body, lid, strap,
    clasp, padlock, hinge, tooth, tongue, eye, and spider leg is built from
    flat-faceted 3-/4-/6-sided angular polyhedra via direct bmesh vertex/face
    construction with per-face flat normals.
  - Chests: <= 450 tris, 24 MD3 frames @ 15 fps (0 closed, 1..12 open ~82 deg,
    13..23 opened_idle), grounded z_min = 0.000 m, +X forward.
  - Mimics: <= 850 tris, built from the EXACT matching floor chest geometry so
    frame 0 (disguised) is virtually indistinguishable from chest_floor_NN;
    36 MD3 frames @ 15 fps (0 disguised, 1..12 awaken, 13..24 bite_lunge peak f20,
    25..35 stagger), grounded z_min = 0.000 m, +X forward.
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

CHEST_FRAMES = 24
MIMIC_FRAMES = 36
FPS = 15

# ---------------------------------------------------------------------------
# 8 Gothic Dungeon Floor Specifications
# ---------------------------------------------------------------------------
FLOOR_SPECS: list[dict[str, Any]] = [
    {
        "floor_num": 1,
        "floor": "Floor 1",
        "district": "Quarantine Close",
        "chest_name": "Plague Supply Trunk",
        "mimic_name": "Quarantine Trunk Mimic",
        "theme": "Iron-bound plague supply trunk (peaked lid, quarantine cross plate)",
        "width": 0.84,
        "depth": 0.50,
        "body_h": 0.38,
        "lid_h": 0.24,
        "lid_style": "peaked",
        "body_style": "rect",
        "front_emblem": "quarantine_cross",
        "leg_count": 4,
        "eye_count": 2,
        "finishes": ("stained_apron", "rusted_iron", "bone_ivory", "blood_maw"),
        "palette_chest": {
            "primary": "#3e4648",
            "primary_accent": "#282e30",
            "secondary": "#524e50",
            "secondary_accent": "#7a361a",
            "bone": "#c8bfa0",
            "accent": "#8c2224",
        },
        "palette_mimic": {
            "primary": "#3e4648",
            "primary_accent": "#282e30",
            "secondary": "#524e50",
            "secondary_accent": "#7a361a",
            "bone": "#dfd6ba",
            "accent": "#b82428",
        },
    },
    {
        "floor_num": 2,
        "floor": "Floor 2",
        "district": "Anatomical Theatre",
        "chest_name": "Surgical Instrument Coffer",
        "mimic_name": "Surgical Coffer Mimic",
        "theme": "Brass-cornered surgical instrument coffer (beveled flat lid, clasp bars)",
        "width": 0.82,
        "depth": 0.48,
        "body_h": 0.38,
        "lid_h": 0.19,
        "lid_style": "beveled_flat",
        "body_style": "rect",
        "front_emblem": "surgical_bars",
        "leg_count": 4,
        "eye_count": 3,
        "finishes": ("bone_grain", "tarnished_brass", "bone_ivory", "blood_maw"),
        "palette_chest": {
            "primary": "#9aa494",
            "primary_accent": "#666e60",
            "secondary": "#b28c42",
            "secondary_accent": "#386858",
            "bone": "#ddd4bc",
            "accent": "#982026",
        },
        "palette_mimic": {
            "primary": "#9aa494",
            "primary_accent": "#666e60",
            "secondary": "#b28c42",
            "secondary_accent": "#386858",
            "bone": "#ebe2ca",
            "accent": "#c41e26",
        },
    },
    {
        "floor_num": 3,
        "floor": "Floor 3",
        "district": "Cinder Pumpworks",
        "chest_name": "Boiler-Iron Coal Strongbox",
        "mimic_name": "Furnace Strongbox Mimic",
        "theme": "Riveted boiler-iron coal strongbox (angled furnace hood, heavy hasp)",
        "width": 0.80,
        "depth": 0.52,
        "body_h": 0.40,
        "lid_h": 0.24,
        "lid_style": "furnace_hood",
        "body_style": "rect",
        "front_emblem": "furnace_grille",
        "leg_count": 6,
        "eye_count": 2,
        "finishes": ("rusted_iron", "charred_ember", "bone_ivory", "charred_ember"),
        "palette_chest": {
            "primary": "#443a38",
            "primary_accent": "#7c381c",
            "secondary": "#5c3626",
            "secondary_accent": "#d05a18",
            "bone": "#c4b49c",
            "accent": "#f06818",
        },
        "palette_mimic": {
            "primary": "#443a38",
            "primary_accent": "#7c381c",
            "secondary": "#5c3626",
            "secondary_accent": "#d05a18",
            "bone": "#e0d0b4",
            "accent": "#ff6a14",
        },
    },
    {
        "floor_num": 4,
        "floor": "Floor 4",
        "district": "Winter Conservatory",
        "chest_name": "Glasshouse Seed-Chest",
        "mimic_name": "Conservatory Seed-Chest Mimic",
        "theme": "Verdigris copper & slatted glasshouse seed-chest (gabled frame lid)",
        "width": 0.86,
        "depth": 0.50,
        "body_h": 0.38,
        "lid_h": 0.27,
        "lid_style": "gabled_frame",
        "body_style": "slatted",
        "front_emblem": "conservatory_diamond",
        "leg_count": 6,
        "eye_count": 3,
        "finishes": ("chitin_carapace", "tarnished_brass", "bone_ivory", "sickly_glow"),
        "palette_chest": {
            "primary": "#386e64",
            "primary_accent": "#244842",
            "secondary": "#866a42",
            "secondary_accent": "#347868",
            "bone": "#ced8cc",
            "accent": "#4cc88e",
        },
        "palette_mimic": {
            "primary": "#386e64",
            "primary_accent": "#244842",
            "secondary": "#866a42",
            "secondary_accent": "#347868",
            "bone": "#e2eadc",
            "accent": "#58e09e",
        },
    },
    {
        "floor_num": 5,
        "floor": "Floor 5",
        "district": "Flooded Chancel",
        "chest_name": "Barnacle Reliquary Sea-Chest",
        "mimic_name": "Chancel Sea-Chest Mimic",
        "theme": "Barnacle-encrusted oak & rusted-band reliquary sea-chest (chamfered lid)",
        "width": 0.88,
        "depth": 0.52,
        "body_h": 0.38,
        "lid_h": 0.22,
        "lid_style": "chamfered_hex",
        "body_style": "barnacle",
        "front_emblem": "anchor_padlock",
        "leg_count": 4,
        "eye_count": 2,
        "finishes": ("butcher_apron", "rusted_iron", "bone_ivory", "sickly_glow"),
        "palette_chest": {
            "primary": "#44362a",
            "primary_accent": "#263834",
            "secondary": "#663c28",
            "secondary_accent": "#8c441e",
            "bone": "#c2bca4",
            "accent": "#2e968c",
        },
        "palette_mimic": {
            "primary": "#44362a",
            "primary_accent": "#263834",
            "secondary": "#663c28",
            "secondary_accent": "#8c441e",
            "bone": "#ded8be",
            "accent": "#34c2b2",
        },
    },
    {
        "floor_num": 6,
        "floor": "Floor 6",
        "district": "Astral Scriptorium",
        "chest_name": "Gilded Ledger-Vault Chest",
        "mimic_name": "Astral Vault Mimic",
        "theme": "Gilded ledger-vault & astrolabe-clasp archive chest (stepped pyramid lid)",
        "width": 0.78,
        "depth": 0.52,
        "body_h": 0.40,
        "lid_h": 0.24,
        "lid_style": "stepped_pyramid",
        "body_style": "rect",
        "front_emblem": "astrolabe_clasp",
        "leg_count": 4,
        "eye_count": 3,
        "finishes": ("void_shadow", "tarnished_brass", "bone_ivory", "sickly_glow"),
        "palette_chest": {
            "primary": "#242c44",
            "primary_accent": "#3a4668",
            "secondary": "#cfa244",
            "secondary_accent": "#467088",
            "bone": "#e0d4b2",
            "accent": "#48bcd4",
        },
        "palette_mimic": {
            "primary": "#242c44",
            "primary_accent": "#3a4668",
            "secondary": "#cfa244",
            "secondary_accent": "#467088",
            "bone": "#efe4c6",
            "accent": "#58dcfa",
        },
    },
    {
        "floor_num": 7,
        "floor": "Floor 7",
        "district": "Mourning Viaduct",
        "chest_name": "Basalt Ossuary Coffin-Chest",
        "mimic_name": "Ossuary Coffin Mimic",
        "theme": "Charcoal basalt & pewter ossuary coffin-chest (hex-prism sarcophagus lid)",
        "width": 0.90,
        "depth": 0.48,
        "body_h": 0.38,
        "lid_h": 0.24,
        "lid_style": "coffin_hex",
        "body_style": "coffin_taper",
        "front_emblem": "viaduct_braces",
        "leg_count": 6,
        "eye_count": 2,
        "finishes": ("abyssal_flesh", "rusted_iron", "bone_ivory", "blood_maw"),
        "palette_chest": {
            "primary": "#32363c",
            "primary_accent": "#1e2026",
            "secondary": "#747c86",
            "secondary_accent": "#484e58",
            "bone": "#d2c8b0",
            "accent": "#8a2848",
        },
        "palette_mimic": {
            "primary": "#32363c",
            "primary_accent": "#1e2026",
            "secondary": "#747c86",
            "secondary_accent": "#484e58",
            "bone": "#e6dcc4",
            "accent": "#c02c56",
        },
    },
    {
        "floor_num": 8,
        "floor": "Floor 8",
        "district": "Inverted Reliquary",
        "chest_name": "Cathedral Reliquary Shrine-Chest",
        "mimic_name": "Cathedral Shrine Mimic",
        "theme": "Crimson-velvet & gold cathedral reliquary shrine-chest (spire-gabled lid)",
        "width": 0.84,
        "depth": 0.50,
        "body_h": 0.37,
        "lid_h": 0.25,
        "lid_style": "spire_gabled",
        "body_style": "rect",
        "front_emblem": "cathedral_chain",
        "leg_count": 6,
        "eye_count": 3,
        "finishes": ("blood_maw", "tarnished_brass", "bone_ivory", "blood_maw"),
        "palette_chest": {
            "primary": "#661820",
            "primary_accent": "#380a0e",
            "secondary": "#d4a63c",
            "secondary_accent": "#8c5c18",
            "bone": "#e4d8ba",
            "accent": "#e43438",
        },
        "palette_mimic": {
            "primary": "#661820",
            "primary_accent": "#380a0e",
            "secondary": "#d4a63c",
            "secondary_accent": "#8c5c18",
            "bone": "#f2e6ca",
            "accent": "#ff383c",
        },
    },
]


# ---------------------------------------------------------------------------
# Pure Angular Polyhedra Mesh Builder (ZERO spheres, ZERO cylinders)
# ---------------------------------------------------------------------------
class AngularPartCollector:
    """Builds flat-faceted 3-/4-/6-sided angular polyhedra via Blender bmesh."""

    def __init__(self) -> None:
        # List of dicts: {group, zone, tris_v (T,3,3), tris_uv (T,3,2)}
        self.chunks: list[dict[str, Any]] = []

    def _commit_bmesh(self, bm: bmesh.types.BMesh, group: str, zone: str, uv_scale: float = 1.6) -> None:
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
                # Keep inside quadrant bounds with gentle tile wrap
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
        """4-sided rectangular prism (box)."""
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
        faces = [
            (0, 3, 2, 1), (4, 5, 6, 7),
            (0, 1, 5, 4), (2, 3, 7, 6),
            (1, 2, 6, 5), (3, 0, 4, 7),
        ]
        for fi in faces:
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
        uv_scale: float = 1.6,
    ) -> None:
        """4-sided tapered prism / beveled frustum."""
        cx, cy = center_xy
        bx, by = size_bot[0] * 0.5, size_bot[1] * 0.5
        tx, ty = size_top[0] * 0.5, size_top[1] * 0.5
        ox, oy = top_offset_xy
        bm = bmesh.new()
        coords = [
            (cx - bx, cy - by, z_bot), (cx + bx, cy - by, z_bot),
            (cx + bx, cy + by, z_bot), (cx - bx, cy + by, z_bot),
            (cx + ox - tx, cy + oy - ty, z_top), (cx + ox + tx, cy + oy - ty, z_top),
            (cx + ox + tx, cy + oy + ty, z_top), (cx + ox - tx, cy + oy + ty, z_top),
        ]
        vs = [bm.verts.new(c) for c in coords]
        faces = [
            (0, 3, 2, 1), (4, 5, 6, 7),
            (0, 1, 5, 4), (2, 3, 7, 6),
            (1, 2, 6, 5), (3, 0, 4, 7),
        ]
        for fi in faces:
            bm.faces.new([vs[i] for i in fi])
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
        """Extrude a 3-/4-/6-sided XZ polygon along Y (from y_min to y_max)."""
        n = len(xz_profile)
        assert 3 <= n <= 6, f"Profile must be 3..6 sides, got {n}"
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

    def add_pyramid(
        self,
        group: str,
        zone: str,
        base_center: tuple[float, float, float],
        base_size: tuple[float, float],
        apex: tuple[float, float, float],
        uv_scale: float = 2.0,
    ) -> None:
        """4-sided sharp angular pyramid (for teeth, barnacles, spires)."""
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
        uv_scale: float = 2.5,
    ) -> None:
        """4-sided bi-pyramid / faceted diamond (for glowing mimic eyes & gems)."""
        cx, cy, cz = center
        rx, ry, rz = radii
        bm = bmesh.new()
        px = bm.verts.new((cx + rx, cy, cz))
        nx = bm.verts.new((cx - rx, cy, cz))
        py = bm.verts.new((cx, cy + ry, cz))
        ny = bm.verts.new((cx, cy - ry, cz))
        pz = bm.verts.new((cx, cy, cz + rz))
        nz = bm.verts.new((cx, cy, cz - rz))
        for tri in [
            (px, py, pz), (py, nx, pz), (nx, ny, pz), (ny, px, pz),
            (py, px, nz), (nx, py, nz), (ny, nx, nz), (px, ny, nz),
        ]:
            bm.faces.new(tri)
        self._commit_bmesh(bm, group, zone, uv_scale=uv_scale)

    def add_canonical_segment(
        self,
        group: str,
        zone: str,
        r0: tuple[float, float],
        r1: tuple[float, float],
        uv_scale: float = 2.0,
    ) -> None:
        """4-sided diamond-section tapered prism from z=0 to z=1 (for spider legs & tongue)."""
        rx0, ry0 = r0
        rx1, ry1 = r1
        bm = bmesh.new()
        b = [
            bm.verts.new((rx0, 0.0, 0.0)),
            bm.verts.new((0.0, ry0, 0.0)),
            bm.verts.new((-rx0, 0.0, 0.0)),
            bm.verts.new((0.0, -ry0, 0.0)),
        ]
        t = [
            bm.verts.new((rx1, 0.0, 1.0)),
            bm.verts.new((0.0, ry1, 1.0)),
            bm.verts.new((-rx1, 0.0, 1.0)),
            bm.verts.new((0.0, -ry1, 1.0)),
        ]
        bm.faces.new(b[::-1])
        bm.faces.new(t)
        for i in range(4):
            j = (i + 1) % 4
            bm.faces.new([b[i], b[j], t[j], t[i]])
        self._commit_bmesh(bm, group, zone, uv_scale=uv_scale)


# ---------------------------------------------------------------------------
# Chest & Mimic Geometry Assembly (Shared Exterior Shell!)
# ---------------------------------------------------------------------------
def build_shared_chest_geometry(spec: dict[str, Any], is_mimic: bool) -> AngularPartCollector:
    """Build the exact floor chest geometry; if is_mimic, add hidden teeth, eyes, tongue & legs."""
    col = AngularPartCollector()
    w = spec["width"]
    d = spec["depth"]
    bh = spec["body_h"]
    lh = spec["lid_h"]
    hw = w * 0.5
    hd = d * 0.5
    wall_t = 0.048
    floor_z = 0.042  # raised angular foot clearance

    # 1. Grounded angular corner feet (4 boxy corner blocks touching z = 0.000)
    foot_h = floor_z
    foot_dx = 0.075
    foot_dy = 0.085
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            col.add_box(
                "body",
                "secondary",
                (sx * (hd - foot_dx * 0.52), sy * (hw - foot_dy * 0.52), foot_h * 0.5),
                (foot_dx, foot_dy, foot_h),
            )

    # 2. Hollow Lower Chest Body (4 outer walls + bottom slab so opening reveals real cavity)
    body_z0 = foot_h
    body_z1 = bh
    body_mid_z = 0.5 * (body_z0 + body_z1)
    body_span_z = body_z1 - body_z0

    if spec["body_style"] == "coffin_taper":
        # Floor 7: tapered coffin-profile lower hull (narrower at base, wider at rim)
        # Outer tapered shell + raised hollow rim walls framing a deep recessed cavity
        col.add_frustum(
            "body", "primary", (0.0, 0.0), body_z0, body_z1 - 0.075,
            (d * 0.84, w * 0.88), (d * 0.96, w * 0.98),
        )
        # Four recessed upper perimeter walls creating a real dark interior cavity
        for sy in (-1.0, 1.0):
            col.add_box("body", "primary", (0.0, sy * (hw - 0.026), body_z1 - 0.038), (d, 0.052, 0.076))
        for sx in (-1.0, 1.0):
            col.add_box("body", "primary", (sx * (hd - 0.026), 0.0, body_z1 - 0.038), (0.052, w - 0.10, 0.076))
        # Dark recessed interior floor (sunken 0.072m below rim)
        col.add_box("body", "secondary", (0.0, 0.0, body_z1 - 0.072), (d - 0.10, w - 0.10, 0.014))
    else:
        # True recessed hollow box: bottom plate + 4 perimeter walls
        col.add_box("body", "primary", (0.0, 0.0, body_z0 + 0.032), (d, w, 0.064))
        # Front (+X) & Back (-X) walls
        for sx in (-1.0, 1.0):
            col.add_box(
                "body", "primary",
                (sx * (hd - wall_t * 0.5), 0.0, body_mid_z + 0.015),
                (wall_t, w, body_span_z - 0.030),
            )
        # Left (+Y) & Right (-Y) walls
        for sy in (-1.0, 1.0):
            col.add_box(
                "body", "primary",
                (0.0, sy * (hw - wall_t * 0.5), body_mid_z + 0.015),
                (d - 2.0 * wall_t, wall_t, body_span_z - 0.030),
            )
        # Inner cavity lining plate
        col.add_box(
            "body", "weak_accent" if is_mimic else "secondary",
            (0.0, 0.0, body_z0 + 0.070),
            (d - 2.0 * wall_t - 0.01, w - 2.0 * wall_t - 0.01, 0.014),
        )

    # Body style extra structural trim
    if spec["body_style"] == "slatted":
        # Floor 4: vertical slatted greenhouse corner posts + horizontal side rails
        for sy in (-1.0, 1.0):
            col.add_box("body", "secondary", (0.0, sy * (hw + 0.008), body_mid_z), (d * 0.92, 0.020, 0.036))
            col.add_box("body", "secondary", (0.0, sy * (hw + 0.008), body_mid_z), (d * 0.80, 0.018, 0.028), rot_euler=(0.0, 0.42, 0.0))
    elif spec["body_style"] == "barnacle":
        # Floor 5: angular pyramidal barnacle clusters encrusted on lower corners
        barnacle_pts = [
            (hd + 0.005, -hw * 0.72, body_z0 + 0.09, (0.04, 0.055), (hd + 0.055, -hw * 0.76, body_z0 + 0.11)),
            (hd + 0.005, hw * 0.68, body_z0 + 0.14, (0.045, 0.05), (hd + 0.058, hw * 0.72, body_z0 + 0.17)),
            (-hd * 0.35, -hw - 0.005, body_z0 + 0.12, (0.06, 0.04), (-hd * 0.38, -hw - 0.055, body_z0 + 0.14)),
            (hd * 0.28, hw + 0.005, body_z0 + 0.10, (0.055, 0.04), (hd * 0.30, hw + 0.052, body_z0 + 0.12)),
        ]
        for bx, by, bz, bsz, ap in barnacle_pts:
            col.add_pyramid("body", "bone_horn", (bx, by, bz), bsz, ap)

    # 3. Vertical iron/brass bands on body (front + back + corners)
    band_ys = [-hw * 0.68, hw * 0.68]
    for by in band_ys:
        col.add_box("body", "secondary", (hd + 0.009, by, body_mid_z), (0.020, 0.048, body_span_z))
        col.add_box("body", "secondary", (-hd - 0.009, by, body_mid_z), (0.020, 0.048, body_span_z))
    # Horizontal rim collar around top of body
    col.add_box("body", "secondary", (hd + 0.006, 0.0, bh - 0.020), (0.018, w + 0.014, 0.036))
    col.add_box("body", "secondary", (-hd - 0.006, 0.0, bh - 0.020), (0.018, w + 0.014, 0.036))
    for sy in (-1.0, 1.0):
        col.add_box("body", "secondary", (0.0, sy * (hw + 0.006), bh - 0.020), (d + 0.014, 0.018, 0.036))

    # Rear hinge blocks at (-hd, y, bh)
    for by in (-hw * 0.56, hw * 0.56):
        col.add_box("body", "secondary", (-hd - 0.014, by, bh - 0.004), (0.034, 0.072, 0.044))

    # 4. Floor-specific Front (+X) Emblem on body
    emb = spec["front_emblem"]
    fx = hd + 0.018
    ez = body_mid_z - 0.01
    if emb == "quarantine_cross":
        col.add_box("body", "weak_accent", (fx, 0.0, ez), (0.022, 0.145, 0.036))
        col.add_box("body", "weak_accent", (fx, 0.0, ez), (0.022, 0.036, 0.145))
        col.add_box("body", "bone_horn", (fx + 0.006, 0.0, ez), (0.014, 0.042, 0.042))
    elif emb == "surgical_bars":
        col.add_octahedron("body", "secondary", (fx + 0.004, 0.0, ez), (0.018, 0.075, 0.068))
        for sy in (-1.0, 1.0):
            col.add_box("body", "secondary", (fx, sy * 0.18, ez + 0.02), (0.022, 0.032, 0.14))
    elif emb == "furnace_grille":
        col.add_box("body", "secondary", (fx, 0.0, ez), (0.020, 0.22, 0.13))
        for iz in (-0.036, 0.0, 0.036):
            col.add_box("body", "weak_accent", (fx + 0.010, 0.0, ez + iz), (0.012, 0.17, 0.018))
    elif emb == "conservatory_diamond":
        col.add_octahedron("body", "weak_accent", (fx + 0.006, 0.0, ez), (0.020, 0.095, 0.085))
        col.add_box("body", "secondary", (fx, 0.0, ez), (0.016, 0.26, 0.022))
    elif emb == "anchor_padlock":
        col.add_frustum("body", "secondary", (fx + 0.004, 0.0), ez - 0.065, ez + 0.045, (0.026, 0.115), (0.026, 0.065))
        col.add_box("body", "bone_horn", (fx + 0.014, 0.0, ez - 0.01), (0.012, 0.024, 0.052))
    elif emb == "astrolabe_clasp":
        col.add_octahedron("body", "secondary", (fx + 0.004, 0.0, ez), (0.018, 0.105, 0.105))
        col.add_octahedron("body", "weak_accent", (fx + 0.014, 0.0, ez), (0.014, 0.048, 0.048))
    elif emb == "viaduct_braces":
        for sy in (-1.0, 1.0):
            col.add_box("body", "secondary", (fx, sy * 0.15, ez), (0.022, 0.044, 0.22), rot_euler=(sy * 0.36, 0.0, 0.0))
        col.add_octahedron("body", "bone_horn", (fx + 0.008, 0.0, ez), (0.018, 0.048, 0.062))
    elif emb == "cathedral_chain":
        for i in range(5):
            t = (i - 2) * 0.105
            col.add_box(
                "body", "secondary",
                (fx + 0.006, t, ez + t * 0.24),
                (0.020, 0.072, 0.024),
                rot_euler=(0.45 if i % 2 == 0 else -0.45, 0.0, 0.0),
            )
        col.add_octahedron("body", "weak_accent", (fx + 0.012, 0.0, ez), (0.018, 0.048, 0.068))

    # 5. Articulated Front Clasp (swings up on chest open / mimic reveal)
    col.add_box("clasp", "secondary", (hd + 0.022, 0.0, bh - 0.018), (0.024, 0.088, 0.082))
    col.add_box("clasp", "bone_horn", (hd + 0.032, 0.0, bh - 0.026), (0.012, 0.026, 0.036))

    # 6. Floor-Specific Angular Lid Geometry (ALL 3-/4-/6-sided polyhedra!)
    ls = spec["lid_style"]
    lz0 = bh
    lz1 = bh + lh

    if ls == "peaked":
        # Floor 1: 3-sided triangular pitched gable roof + ridge beam + straps
        prof = [(-hd, lz0), (hd, lz0), (0.0, lz1)]
        col.add_profile_extrude_y("lid", "primary", prof, -hw, hw)
        col.add_box("lid", "secondary", (0.0, 0.0, lz1 + 0.004), (0.044, w + 0.024, 0.034))
        for by in band_ys:
            col.add_profile_extrude_y(
                "lid", "secondary",
                [(-hd - 0.008, lz0), (hd + 0.008, lz0), (0.0, lz1 + 0.012)],
                by - 0.024, by + 0.024,
            )
    elif ls == "beveled_flat":
        # Floor 2: 4-sided beveled flat surgical frustum + brass corner brackets
        col.add_frustum("lid", "primary", (0.0, 0.0), lz0, lz1, (d + 0.01, w + 0.01), (d * 0.72, w * 0.78))
        col.add_box("lid", "secondary", (0.0, 0.0, lz1 + 0.008), (d * 0.66, w * 0.72, 0.018))
        for by in band_ys:
            col.add_frustum("lid", "secondary", (0.0, by), lz0, lz1 + 0.012, (d + 0.022, 0.048), (d * 0.75, 0.048))
    elif ls == "furnace_hood":
        # Floor 3: asymmetric 4-sided angled boiler furnace hood (tall rear, sloped front)
        prof = [(-hd, lz0), (hd, lz0), (hd * 0.55, lz0 + lh * 0.42), (-hd * 0.85, lz1)]
        col.add_profile_extrude_y("lid", "primary", prof, -hw, hw)
        for by in band_ys:
            p2 = [(-hd - 0.01, lz0), (hd + 0.01, lz0), (hd * 0.58, lz0 + lh * 0.46), (-hd * 0.88, lz1 + 0.014)]
            col.add_profile_extrude_y("lid", "secondary", p2, by - 0.026, by + 0.026)
        # Chimney-style angular exhaust ridge at back of hood
        col.add_box("lid", "secondary", (-hd * 0.68, 0.0, lz1 + 0.018), (0.11, w * 0.54, 0.042))
    elif ls == "gabled_frame":
        # Floor 4: 5-point? Wait: keep strictly <= 6 sides! 5-sided greenhouse gable (wall + peaked roof)
        prof = [(-hd, lz0), (hd, lz0), (hd, lz0 + lh * 0.28), (0.0, lz1), (-hd, lz0 + lh * 0.28)]
        col.add_profile_extrude_y("lid", "primary", prof, -hw, hw)
        # Exposed copper greenhouse frame ribs
        for by in (-hw + 0.02, -hw * 0.34, hw * 0.34, hw - 0.02):
            p2 = [
                (-hd - 0.008, lz0), (hd + 0.008, lz0),
                (hd + 0.008, lz0 + lh * 0.30), (0.0, lz1 + 0.014),
                (-hd - 0.008, lz0 + lh * 0.30),
            ]
            col.add_profile_extrude_y("lid", "secondary", p2, by - 0.016, by + 0.016)
        col.add_box("lid", "secondary", (0.0, 0.0, lz1 + 0.012), (0.036, w + 0.024, 0.030))
    elif ls == "chamfered_hex":
        # Floor 5: 6-sided chamfered half-hex sea-chest arch lid (zero curves!)
        prof = [
            (-hd, lz0), (hd, lz0),
            (hd, lz0 + lh * 0.34), (hd * 0.50, lz1),
            (-hd * 0.50, lz1), (-hd, lz0 + lh * 0.34),
        ]
        col.add_profile_extrude_y("lid", "primary", prof, -hw, hw)
        for by in band_ys:
            p2 = [
                (-hd - 0.009, lz0), (hd + 0.009, lz0),
                (hd + 0.009, lz0 + lh * 0.36), (hd * 0.52, lz1 + 0.012),
                (-hd * 0.52, lz1 + 0.012), (-hd - 0.009, lz0 + lh * 0.36),
            ]
            col.add_profile_extrude_y("lid", "secondary", p2, by - 0.024, by + 0.024)
        # Barnacle spire on lid corner
        col.add_pyramid("lid", "bone_horn", (hd * 0.35, -hw * 0.78, lz1 - 0.01), (0.055, 0.055), (hd * 0.42, -hw * 0.82, lz1 + 0.068))
    elif ls == "stepped_pyramid":
        # Floor 6: 2-tier stepped ziggurat pyramid lid + gilded capstone
        mid_z = lz0 + lh * 0.52
        col.add_frustum("lid", "primary", (0.0, 0.0), lz0, mid_z, (d + 0.012, w + 0.012), (d * 0.80, w * 0.84))
        col.add_box("lid", "secondary", (0.0, 0.0, mid_z + 0.006), (d * 0.82, w * 0.86, 0.018))
        col.add_frustum("lid", "primary", (0.0, 0.0), mid_z + 0.012, lz1, (d * 0.64, w * 0.68), (d * 0.32, w * 0.38))
        col.add_octahedron("lid", "secondary", (0.0, 0.0, lz1 + 0.018), (0.055, 0.075, 0.032))
    elif ls == "coffin_hex":
        # Floor 7: hex-prism sarcophagus coffin lid (6-sided faceted lid with raised crest)
        prof = [
            (-hd, lz0), (hd, lz0),
            (hd * 0.82, lz0 + lh * 0.48), (hd * 0.28, lz1),
            (-hd * 0.28, lz1), (-hd * 0.82, lz0 + lh * 0.48),
        ]
        col.add_profile_extrude_y("lid", "primary", prof, -hw, hw, end_taper=0.94)
        col.add_box("lid", "secondary", (0.0, 0.0, lz1 + 0.008), (0.09, w * 0.88, 0.024))
        for by in band_ys:
            p2 = [
                (-hd - 0.008, lz0), (hd + 0.008, lz0),
                (hd * 0.85, lz0 + lh * 0.50), (hd * 0.30, lz1 + 0.012),
                (-hd * 0.30, lz1 + 0.012), (-hd * 0.85, lz0 + lh * 0.50),
            ]
            col.add_profile_extrude_y("lid", "secondary", p2, by - 0.022, by + 0.022)
    elif ls == "spire_gabled":
        # Floor 8: steep cathedral spire-gabled shrine roof + twin 4-sided pyramid end-finials
        prof = [(-hd, lz0), (hd, lz0), (hd * 0.88, lz0 + lh * 0.22), (0.0, lz1 - 0.04), (-hd * 0.88, lz0 + lh * 0.22)]
        col.add_profile_extrude_y("lid", "primary", prof, -hw, hw)
        col.add_box("lid", "secondary", (0.0, 0.0, lz1 - 0.036), (0.044, w + 0.03, 0.034))
        # Twin cathedral end-finials (4-sided pyramids)
        for sy in (-1.0, 1.0):
            col.add_pyramid(
                "lid", "secondary",
                (0.0, sy * (hw - 0.03), lz1 - 0.03),
                (0.064, 0.064),
                (0.0, sy * (hw - 0.03), lz1 + 0.062),
            )
        # Central shrine finial
        col.add_pyramid("lid", "bone_horn", (0.0, 0.0, lz1 - 0.03), (0.052, 0.052), (0.0, 0.0, lz1 + 0.048))
        for by in band_ys:
            p2 = [
                (-hd - 0.008, lz0), (hd + 0.008, lz0),
                (hd * 0.90, lz0 + lh * 0.24), (0.0, lz1 - 0.028),
                (-hd * 0.90, lz0 + lh * 0.24),
            ]
            col.add_profile_extrude_y("lid", "secondary", p2, by - 0.020, by + 0.020)

    # 7. If Mimic: Add Hidden Interior Maw, Teeth, Glowing Diamond Eyes, Tongue & Spider Legs
    if is_mimic:
        # Upper teeth (6 jagged 4-sided pyramids along front + sides of lid rim, inset inside hull)
        upper_teeth_pts = [
            (hd - 0.055, -hw * 0.62, 0.082),
            (hd - 0.052, -hw * 0.34, 0.095),
            (hd - 0.050, -hw * 0.11, 0.078),
            (hd - 0.050, hw * 0.11, 0.078),
            (hd - 0.052, hw * 0.34, 0.095),
            (hd - 0.055, hw * 0.62, 0.082),
            (hd * 0.15, -hw + 0.060, 0.075),
            (hd * 0.15, hw - 0.060, 0.075),
        ]
        for tx, ty, tlen in upper_teeth_pts:
            col.add_pyramid(
                "upper_teeth", "bone_horn",
                (tx, ty, bh + 0.005),
                (0.044, 0.046),
                (tx + 0.010, ty, bh - tlen),
            )

        # Lower teeth (6 jagged 4-sided pyramids along body rim, staggered with upper teeth)
        lower_teeth_pts = [
            (hd - 0.058, -hw * 0.48, 0.088),
            (hd - 0.054, -hw * 0.22, 0.076),
            (hd - 0.054, 0.0, 0.094),
            (hd - 0.054, hw * 0.22, 0.076),
            (hd - 0.058, hw * 0.48, 0.088),
            (-hd * 0.05, -hw + 0.062, 0.072),
            (-hd * 0.05, hw - 0.062, 0.072),
        ]
        for tx, ty, tlen in lower_teeth_pts:
            col.add_pyramid(
                "lower_teeth", "bone_horn",
                (tx, ty, bh - 0.012),
                (0.042, 0.044),
                (tx + 0.008, ty, bh + tlen),
            )

        # Inner glowing diamond eyes mounted on the underside of the lid so they
        # sit tucked inside the hollow body at f=0 and glare straight out when lid opens!
        eye_count = int(spec["eye_count"])
        eye_ys = [-hw * 0.28, hw * 0.28] if eye_count == 2 else [-hw * 0.36, 0.0, hw * 0.36]
        for ey in eye_ys:
            ex_e = 0.04 if abs(ey) > 0.05 else 0.09
            col.add_octahedron(
                "eyes", "weak_accent",
                (ex_e, ey, bh - 0.034),
                (0.046, 0.054, 0.042),
            )

        # 4-segment articulated angular folded-prism tongue (canonical z in [0, 1] segments)
        tongue_radii = [
            ((0.044, 0.064), (0.038, 0.054)),
            ((0.038, 0.054), (0.032, 0.044)),
            ((0.032, 0.044), (0.024, 0.032)),
            ((0.024, 0.032), (0.006, 0.008)),
        ]
        for ti, (r0, r1) in enumerate(tongue_radii):
            col.add_canonical_segment(f"tongue_{ti}", "weak_accent", r0, r1)

        # 4 or 6 articulated 4-sided angular spider legs (femur + tibia per leg)
        leg_count = int(spec["leg_count"])
        for li in range(leg_count):
            col.add_canonical_segment(f"leg_{li}_femur", "secondary", (0.042, 0.042), (0.032, 0.032))
            col.add_canonical_segment(f"leg_{li}_tibia", "secondary", (0.032, 0.032), (0.011, 0.011))

    return col


# ---------------------------------------------------------------------------
# Kinematics & Per-Frame Evaluation Helpers
# ---------------------------------------------------------------------------
def _smoothstep(t: float) -> float:
    t = max(0.0, min(1.0, t))
    return t * t * (3.0 - 2.0 * t)


def _rot_y_matrix(angle_rad: float) -> np.ndarray:
    c = math.cos(angle_rad)
    s = math.sin(angle_rad)
    return np.array([[c, 0.0, s], [0.0, 1.0, 0.0], [-s, 0.0, c]], dtype=np.float64)


def _rot_x_matrix(angle_rad: float) -> np.ndarray:
    c = math.cos(angle_rad)
    s = math.sin(angle_rad)
    return np.array([[1.0, 0.0, 0.0], [0.0, c, -s], [0.0, s, c]], dtype=np.float64)


def _transform_points_rigid(pts: np.ndarray, rot: np.ndarray, pivot: np.ndarray, trans: np.ndarray) -> np.ndarray:
    return (pts - pivot) @ rot.T + pivot + trans


def _place_canonical_segment(pts: np.ndarray, p_start: np.ndarray, p_end: np.ndarray) -> np.ndarray:
    """Map canonical segment (z in [0,1]) onto segment p_start -> p_end with orthogonal frame."""
    d = p_end - p_start
    length = float(np.linalg.norm(d))
    if length < 1e-6:
        return np.broadcast_to(p_start, pts.shape).copy()
    z_ax = d / length
    up_ref = np.array([0.0, 0.0, 1.0], dtype=np.float64)
    if abs(float(np.dot(z_ax, up_ref))) > 0.94:
        up_ref = np.array([1.0, 0.0, 0.0], dtype=np.float64)
    x_ax = np.cross(up_ref, z_ax)
    x_ax /= max(float(np.linalg.norm(x_ax)), 1e-8)
    y_ax = np.cross(z_ax, x_ax)
    return (
        p_start[None, :]
        + pts[:, 0:1] * x_ax[None, :]
        + pts[:, 1:2] * y_ax[None, :]
        + pts[:, 2:3] * d[None, :]
    )


def _solve_spider_leg_ik(hip: np.ndarray, foot: np.ndarray, l1: float, l2: float) -> np.ndarray:
    """Analytical 2-bone spider leg IK with knee arched cleanly upward (+Z) and outward."""
    vec = foot - hip
    dist = float(np.linalg.norm(vec))
    max_reach = max(l1 + l2 - 0.015, 0.05)
    min_reach = abs(l1 - l2) + 0.02
    dist_clamped = max(min_reach, min(max_reach, dist))
    if dist < 1e-6:
        return hip + np.array([0.0, 0.0, l1], dtype=np.float64)
    dir_v = vec / dist
    # Upward bend direction in the vertical plane containing hip and foot
    up = np.array([0.0, 0.0, 1.0], dtype=np.float64)
    bend = up - dir_v * float(np.dot(up, dir_v))
    bnorm = float(np.linalg.norm(bend))
    if bnorm < 1e-5:
        bend = np.array([0.0, 1.0 if hip[1] >= 0.0 else -1.0, 0.0], dtype=np.float64)
    else:
        bend /= bnorm
    cos_a = (l1 * l1 + dist_clamped * dist_clamped - l2 * l2) / (2.0 * l1 * dist_clamped)
    cos_a = max(-1.0, min(1.0, cos_a))
    sin_a = math.sqrt(max(0.0, 1.0 - cos_a * cos_a))
    return hip + dir_v * (l1 * cos_a) + bend * (l1 * sin_a)


def _pack_flat_surface(
    col: AngularPartCollector,
    frame_positions: list[np.ndarray],
) -> tuple[np.ndarray, np.ndarray, list[tuple[np.ndarray, np.ndarray]]]:
    """Pack per-triangle split flat vertices, UVs, tris, and per-frame flat normals."""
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


# ---------------------------------------------------------------------------
# Chest Animation Evaluator (24 frames @ 15 fps)
# ---------------------------------------------------------------------------
def evaluate_chest_frames(
    spec: dict[str, Any],
    col: AngularPartCollector,
) -> tuple[list[np.ndarray], list[tuple[str, list[tuple[np.ndarray, np.ndarray]]]], list[str]]:
    hd = spec["depth"] * 0.5
    bh = spec["body_h"]
    lh = spec["lid_h"]
    hinge_pivot = np.array([-hd, 0.0, bh], dtype=np.float64)
    clasp_pivot = np.array([hd + 0.018, 0.0, bh + 0.018], dtype=np.float64)
    ident = np.eye(3, dtype=np.float64)

    frame_positions: list[np.ndarray] = []
    frame_names: list[str] = []
    tag_origin_f: list[tuple[np.ndarray, np.ndarray]] = []
    tag_lid_f: list[tuple[np.ndarray, np.ndarray]] = []
    tag_loot_f: list[tuple[np.ndarray, np.ndarray]] = []
    tag_head_f: list[tuple[np.ndarray, np.ndarray]] = []
    tag_weak_f: list[tuple[np.ndarray, np.ndarray]] = []
    tag_weap_f: list[tuple[np.ndarray, np.ndarray]] = []

    for f in range(CHEST_FRAMES):
        if f == 0:
            lid_deg = 0.0
            clasp_deg = 0.0
            frame_names.append("closed_00")
        elif f <= 12:
            t = _smoothstep(f / 12.0)
            lid_deg = 82.0 * t
            clasp_deg = 52.0 * _smoothstep(min(1.0, f / 4.0))
            frame_names.append(f"open_{f:02d}")
        else:
            # Subtle settle bounce on opened_idle
            dt = (f - 12) / 11.0
            settle = math.sin(dt * math.pi * 2.0) * math.exp(-dt * 3.5) * 2.2
            lid_deg = 82.0 + settle
            clasp_deg = 52.0 + settle * 0.5
            frame_names.append(f"opened_{f:02d}")

        # Negative Y rotation hinges lid cleanly UP & BACK around rear hinge (-hd, 0, bh)
        rot_lid = _rot_y_matrix(-math.radians(lid_deg))
        rot_clasp_local = _rot_y_matrix(-math.radians(clasp_deg))

        parts_out = []
        for ch in col.chunks:
            pts = ch["tris_v"].reshape(-1, 3)
            grp = ch["group"]
            if grp == "lid":
                pts = _transform_points_rigid(pts, rot_lid, hinge_pivot, np.zeros(3))
            elif grp == "clasp":
                pts = _transform_points_rigid(pts, rot_clasp_local, clasp_pivot, np.zeros(3))
                pts = _transform_points_rigid(pts, rot_lid, hinge_pivot, np.zeros(3))
            parts_out.append(pts)

        all_p = np.concatenate(parts_out, axis=0)
        # Ensure frame 0 grounded at exact z_min = 0.000
        if f == 0:
            z0_shift = -float(all_p[:, 2].min())
            all_p = all_p + np.array([0.0, 0.0, z0_shift])
        frame_positions.append(all_p)

        lid_center = _transform_points_rigid(
            np.array([[0.0, 0.0, bh + lh * 0.5]]), rot_lid, hinge_pivot, np.zeros(3)
        )[0]
        lid_crest = _transform_points_rigid(
            np.array([[0.0, 0.0, bh + lh]]), rot_lid, hinge_pivot, np.zeros(3)
        )[0]
        clasp_pos = _transform_points_rigid(
            np.array([[hd + 0.025, 0.0, bh - 0.015]]), rot_lid, hinge_pivot, np.zeros(3)
        )[0]

        tag_origin_f.append((np.zeros(3), ident))
        tag_lid_f.append((lid_center, rot_lid))
        tag_loot_f.append((np.array([0.0, 0.0, bh * 0.68]), ident))
        tag_head_f.append((lid_crest, rot_lid))
        tag_weak_f.append((clasp_pos, rot_lid))
        tag_weap_f.append((clasp_pos, rot_lid))

    tags = [
        ("tag_origin", tag_origin_f),
        ("tag_lid", tag_lid_f),
        ("tag_loot", tag_loot_f),
        ("tag_head", tag_head_f),
        ("tag_weakpoint", tag_weak_f),
        ("tag_weapon", tag_weap_f),
    ]
    return frame_positions, tags, frame_names


# ---------------------------------------------------------------------------
# Mimic Animation Evaluator (36 frames @ 15 fps)
# ---------------------------------------------------------------------------
def evaluate_mimic_frames(
    spec: dict[str, Any],
    col: AngularPartCollector,
) -> tuple[list[np.ndarray], list[tuple[str, list[tuple[np.ndarray, np.ndarray]]]], list[str]]:
    w = spec["width"]
    d = spec["depth"]
    bh = spec["body_h"]
    lh = spec["lid_h"]
    hw = w * 0.5
    hd = d * 0.5
    leg_count = int(spec["leg_count"])

    hinge_pivot = np.array([-hd, 0.0, bh], dtype=np.float64)
    clasp_pivot = np.array([hd + 0.018, 0.0, bh + 0.018], dtype=np.float64)
    body_pivot = np.array([0.0, 0.0, bh * 0.5], dtype=np.float64)
    ident = np.eye(3, dtype=np.float64)

    # Spider leg hip & planted foot layout (4 or 6 legs)
    if leg_count == 4:
        leg_defs = [
            # (side_y, hip_x, foot_x, foot_y_reach)
            (-1.0, hd * 0.52, hd * 0.95, hw + 0.25),
            (1.0, hd * 0.52, hd * 0.95, hw + 0.25),
            (-1.0, -hd * 0.52, -hd * 0.98, hw + 0.27),
            (1.0, -hd * 0.52, -hd * 0.98, hw + 0.27),
        ]
    else:
        leg_defs = [
            (-1.0, hd * 0.62, hd * 1.08, hw + 0.24),
            (1.0, hd * 0.62, hd * 1.08, hw + 0.24),
            (-1.0, 0.0, 0.02, hw + 0.30),
            (1.0, 0.0, 0.02, hw + 0.30),
            (-1.0, -hd * 0.62, -hd * 1.05, hw + 0.25),
            (1.0, -hd * 0.62, -hd * 1.05, hw + 0.25),
        ]

    frame_positions: list[np.ndarray] = []
    frame_names: list[str] = []
    tag_origin_f: list[tuple[np.ndarray, np.ndarray]] = []
    tag_head_f: list[tuple[np.ndarray, np.ndarray]] = []
    tag_weak_f: list[tuple[np.ndarray, np.ndarray]] = []
    tag_weap_f: list[tuple[np.ndarray, np.ndarray]] = []

    l1_leg = 0.25
    l2_leg = 0.34

    for f in range(MIMIC_FRAMES):
        if f == 0:
            # Disguised: 100% identical closed chest silhouette
            unfold = 0.0
            body_lift = 0.0
            body_x = 0.0
            body_pitch_deg = 0.0
            body_roll_deg = 0.0
            lid_deg = 0.0
            tongue_ext = 0.0
            tongue_whip = 0.0
            front_leg_lift = 0.0
            frame_names.append("disguised_00")
        elif f <= 12:
            # Awaken: legs unfold & hoist chest off floor, lid snaps open, tongue uncoils
            t = _smoothstep(f / 12.0)
            unfold = t
            body_lift = 0.26 * t
            body_x = 0.04 * t
            body_pitch_deg = -6.0 * t
            body_roll_deg = math.sin(t * math.pi * 2.0) * 3.0
            lid_deg = 64.0 * _smoothstep(min(1.0, max(0.0, (f - 1.5) / 9.0)))
            tongue_ext = _smoothstep(min(1.0, max(0.0, (f - 3.0) / 8.0))) * 0.62
            tongue_whip = math.sin(t * math.pi) * 0.06
            front_leg_lift = 0.0
            frame_names.append(f"awaken_{f:02d}")
        elif f <= 24:
            # Bite lunge (peak f20): windup f13..17 -> explosive lunge f18..20 -> snap/recoil f21..24
            unfold = 1.0
            if f <= 17:
                t = _smoothstep((f - 12) / 5.0)
                body_lift = 0.26 - 0.06 * t
                body_x = 0.04 - 0.10 * t
                body_pitch_deg = -6.0 - 8.0 * t
                body_roll_deg = 0.0
                lid_deg = 64.0 + 18.0 * t
                tongue_ext = 0.62 - 0.22 * t
                tongue_whip = -0.05 * t
                front_leg_lift = 0.04 * t
            elif f <= 20:
                t = _smoothstep((f - 17) / 3.0)
                body_lift = 0.20 + 0.11 * t
                body_x = -0.06 + 0.28 * t  # Lunges +0.22m forward at f20!
                body_pitch_deg = -14.0 + 26.0 * t  # Pitches +12 deg forward
                body_roll_deg = 0.0
                lid_deg = 82.0 - 12.0 * t  # Wide snapping jaw (70 deg at f20!)
                tongue_ext = 0.40 + 0.60 * t  # Full 1.0 whip extension at f20!
                tongue_whip = 0.11 * t
                front_leg_lift = 0.04 + 0.10 * t  # Front spider legs rear slightly on lunge
            else:
                t = _smoothstep((f - 20) / 4.0)
                body_lift = 0.31 - 0.05 * t
                body_x = 0.22 - 0.18 * t
                body_pitch_deg = 12.0 - 18.0 * t
                body_roll_deg = 0.0
                # Snap jaw shut briefly around f22 then reopen to stance
                snap = math.sin(t * math.pi)
                lid_deg = 70.0 - 44.0 * snap - 6.0 * t
                tongue_ext = 1.0 - 0.38 * t
                tongue_whip = 0.11 * (1.0 - t)
                front_leg_lift = 0.14 * (1.0 - t)
            frame_names.append(f"bite_{f:02d}")
        else:
            # Stagger f25..35: knocked backward, lid flops back, legs splay grounded
            t = (f - 24) / 11.0
            hit = math.sin(min(1.0, t * 1.45) * math.pi)
            unfold = 1.0
            body_lift = 0.26 - 0.08 * hit
            body_x = 0.04 - 0.15 * hit
            body_pitch_deg = -6.0 - 15.0 * hit
            body_roll_deg = 10.0 * math.sin(t * math.pi * 2.0) * (1.0 - 0.5 * t)
            lid_deg = 64.0 + 18.0 * hit
            tongue_ext = 0.62 - 0.15 * hit
            tongue_whip = -0.10 * hit
            front_leg_lift = 0.0
            frame_names.append(f"stagger_{f:02d}")

        rot_body = _rot_y_matrix(math.radians(body_pitch_deg)) @ _rot_x_matrix(math.radians(body_roll_deg))
        body_trans = np.array([body_x, 0.0, body_lift], dtype=np.float64)
        rot_lid = _rot_y_matrix(-math.radians(lid_deg))
        clasp_deg = min(55.0, lid_deg * 0.9)
        rot_clasp = _rot_y_matrix(-math.radians(clasp_deg))

        # Compute world-space spider leg joints (tucked inside body at f=0, planted at z=0 when unfolded)
        leg_joints: list[tuple[np.ndarray, np.ndarray, np.ndarray]] = []
        for li, (sy, hx, fx_tgt, fy_reach) in enumerate(leg_defs):
            hip_local = np.array([hx, sy * (hw - 0.05), 0.075], dtype=np.float64)
            hip_world = _transform_points_rigid(hip_local[None, :], rot_body, body_pivot, body_trans)[0]

            # Tucked interior coordinates (strictly inside chest hull at frame 0)
            tuck_hip = np.array([hx * 0.55, sy * (hw * 0.42), 0.11], dtype=np.float64)
            tuck_knee = np.array([hx * 0.45, sy * (hw * 0.64), 0.14], dtype=np.float64)
            tuck_foot = np.array([hx * 0.30, sy * (hw * 0.38), 0.09], dtype=np.float64)

            if unfold <= 1e-4:
                leg_joints.append((tuck_hip, tuck_knee, tuck_foot))
            else:
                is_front = li < 2
                fz = front_leg_lift if is_front else 0.0
                step_x = body_x * (0.65 if is_front else 0.25)
                foot_world = np.array([fx_tgt + step_x, sy * fy_reach, fz], dtype=np.float64)
                knee_world = _solve_spider_leg_ik(hip_world, foot_world, l1_leg, l2_leg)

                h_p = tuck_hip * (1.0 - unfold) + hip_world * unfold
                k_p = tuck_knee * (1.0 - unfold) + knee_world * unfold
                f_p = tuck_foot * (1.0 - unfold) + foot_world * unfold
                # Ensure grounded feet touch z=0.000 once unfolded
                if unfold > 0.85 and not is_front:
                    f_p[2] = 0.0
                leg_joints.append((h_p, k_p, f_p))

        # Compute 5 spine control points for the 4-segment angular folded-prism tongue
        tongue_base_local = np.array([-hd * 0.15, 0.0, bh - 0.09], dtype=np.float64)
        t_pts_local = [tongue_base_local]
        if tongue_ext <= 1e-4:
            # Coiled neatly inside closed chest cavity
            t_pts_local.extend([
                np.array([0.02, 0.04, bh - 0.08]),
                np.array([0.08, -0.04, bh - 0.06]),
                np.array([0.00, 0.03, bh - 0.05]),
                np.array([-0.05, 0.00, bh - 0.05]),
            ])
        else:
            reach = 0.56 * tongue_ext
            for si in range(1, 5):
                u = si / 4.0
                tx = tongue_base_local[0] + (hd * 0.72 + reach) * u
                ty = math.sin(u * math.pi * 1.5 + f * 0.35) * (0.045 + 0.055 * tongue_ext) + tongue_whip * u
                tz = (bh - 0.08) + math.sin(u * math.pi) * (0.11 * tongue_ext) - 0.05 * u * u
                t_pts_local.append(np.array([tx, ty, tz], dtype=np.float64))
        t_pts_world = [
            _transform_points_rigid(p[None, :], rot_body, body_pivot, body_trans)[0]
            for p in t_pts_local
        ]

        # Reveal retraction factor for teeth & eyes (hidden deeper inside cavity at f=0)
        tooth_retract = 1.0 - min(1.0, lid_deg / 18.0)

        parts_out = []
        for ch in col.chunks:
            pts = ch["tris_v"].reshape(-1, 3)
            grp = ch["group"]
            if grp == "body":
                pts = _transform_points_rigid(pts, rot_body, body_pivot, body_trans)
            elif grp == "lower_teeth":
                # Retract slightly inward/downward at f=0 so 0 clipping
                pts = pts + np.array([-0.025 * tooth_retract, 0.0, -0.095 * tooth_retract])
                pts = _transform_points_rigid(pts, rot_body, body_pivot, body_trans)
            elif grp == "lid":
                pts = _transform_points_rigid(pts, rot_lid, hinge_pivot, np.zeros(3))
                pts = _transform_points_rigid(pts, rot_body, body_pivot, body_trans)
            elif grp == "upper_teeth":
                pts = pts + np.array([-0.025 * tooth_retract, 0.0, 0.060 * tooth_retract])
                pts = _transform_points_rigid(pts, rot_lid, hinge_pivot, np.zeros(3))
                pts = _transform_points_rigid(pts, rot_body, body_pivot, body_trans)
            elif grp == "eyes":
                pts = pts + np.array([-0.045 * tooth_retract, 0.0, 0.025 * tooth_retract])
                pts = _transform_points_rigid(pts, rot_lid, hinge_pivot, np.zeros(3))
                pts = _transform_points_rigid(pts, rot_body, body_pivot, body_trans)
            elif grp == "clasp":
                pts = _transform_points_rigid(pts, rot_clasp, clasp_pivot, np.zeros(3))
                pts = _transform_points_rigid(pts, rot_lid, hinge_pivot, np.zeros(3))
                pts = _transform_points_rigid(pts, rot_body, body_pivot, body_trans)
            elif grp.startswith("tongue_"):
                ti = int(grp.split("_")[1])
                pts = _place_canonical_segment(pts, t_pts_world[ti], t_pts_world[ti + 1])
            elif grp.startswith("leg_"):
                tokens = grp.split("_")
                li = int(tokens[1])
                seg = tokens[2]
                hp, kp, fp = leg_joints[li]
                if seg == "femur":
                    pts = _place_canonical_segment(pts, hp, kp)
                else:
                    pts = _place_canonical_segment(pts, kp, fp)
            parts_out.append(pts)

        all_p = np.concatenate(parts_out, axis=0)
        # Keep every frame cleanly grounded at z_min = 0.000
        z_min_f = float(all_p[:, 2].min())
        if abs(z_min_f) > 1e-4:
            all_p = all_p + np.array([0.0, 0.0, -z_min_f])
            z_corr = -z_min_f
        else:
            z_corr = 0.0
        frame_positions.append(all_p)

        # Tags
        lid_crest = _transform_points_rigid(
            _transform_points_rigid(np.array([[0.0, 0.0, bh + lh]]), rot_lid, hinge_pivot, np.zeros(3)),
            rot_body, body_pivot, body_trans,
        )[0] + np.array([0.0, 0.0, z_corr])
        maw_pos = t_pts_world[1] + np.array([0.0, 0.0, z_corr])
        jaw_pos = (t_pts_world[4] if tongue_ext > 0.2 else _transform_points_rigid(
            np.array([[hd, 0.0, bh]]), rot_body, body_pivot, body_trans
        )[0]) + np.array([0.0, 0.0, z_corr])

        tag_origin_f.append((np.zeros(3), ident))
        tag_head_f.append((lid_crest, rot_body @ rot_lid))
        tag_weak_f.append((maw_pos, rot_body))
        tag_weap_f.append((jaw_pos, rot_body))

    tags = [
        ("tag_origin", tag_origin_f),
        ("tag_head", tag_head_f),
        ("tag_weakpoint", tag_weak_f),
        ("tag_weapon", tag_weap_f),
    ]
    return frame_positions, tags, frame_names


# ---------------------------------------------------------------------------
# Main Builder
# ---------------------------------------------------------------------------
def _sha256_file(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def build_all() -> None:
    chests_dir = THIS_DIR / "models" / "chests"
    mimics_dir = THIS_DIR / "models" / "mimics"
    skins_dir = THIS_DIR / "skins"
    meta_dir = THIS_DIR / "meta"
    for d in (chests_dir, mimics_dir, skins_dir, meta_dir):
        d.mkdir(parents=True, exist_ok=True)

    # Clear default Blender startup objects
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)

    summary = []
    for spec in FLOOR_SPECS:
        fn = spec["floor_num"]
        chest_id = f"chest_floor_{fn:02d}"
        mimic_id = f"mimic_floor_{fn:02d}"
        fin_p, fin_s, fin_b, fin_a = spec["finishes"]

        # 1. Paint 256x256 RGB555 Bayer TGA skins
        chest_atlas = author_psx_atlas(
            primary_finish=fin_p,
            secondary_finish=fin_s,
            bone_finish=fin_b,
            accent_finish=fin_a,
            palette_override=spec["palette_chest"],
            seed=100 + fn * 17,
            size=256,
        )
        _, chest_skin_rel = save_hashed_tga(skins_dir, chest_atlas, prefix=chest_id)

        mimic_atlas = author_psx_atlas(
            primary_finish=fin_p,
            secondary_finish=fin_s,
            bone_finish=fin_b,
            accent_finish=fin_a,
            palette_override=spec["palette_mimic"],
            seed=100 + fn * 17,  # Exact same exterior grain seed as matching chest!
            size=256,
        )
        _, mimic_skin_rel = save_hashed_tga(skins_dir, mimic_atlas, prefix=mimic_id)

        # 2. Build & Export Floor Chest MD3 (24 frames @ 15 fps)
        chest_col = build_shared_chest_geometry(spec, is_mimic=False)
        chest_frames_pos, chest_tags, chest_fnames = evaluate_chest_frames(spec, chest_col)
        chest_uv, chest_tris, chest_frames_pn = _pack_flat_surface(chest_col, chest_frames_pos)
        chest_md3_path = chests_dir / f"{chest_id}.md3"
        chest_info = write_md3(
            chest_md3_path,
            surfaces=[(chest_id, chest_skin_rel, chest_uv, chest_tris, chest_frames_pn)],
            tags=chest_tags,
            num_frames=CHEST_FRAMES,
            frame_names=chest_fnames,
        )
        chest_val = validate_md3(chest_md3_path, base_dir=THIS_DIR, floating=False, max_total_tris=450)
        chest_sha = _sha256_file(chest_md3_path)

        chest_meta = {
            "id": chest_id,
            "name": spec["chest_name"],
            "category": "chest",
            "floor": spec["floor"],
            "floor_num": fn,
            "district": spec["district"],
            "theme": spec["theme"],
            "paired_id": mimic_id,
            "style": "saturn_psx_angular",
            "floating": False,
            "model": f"models/chests/{chest_id}.md3",
            "skin": chest_skin_rel,
            "tex_size": 256,
            "frames": CHEST_FRAMES,
            "fps": FPS,
            "open_peak_frame": 12,
            "clips": {
                "closed": {"start": 0, "count": 1},
                "open": {"start": 1, "count": 12},
                "opened_idle": {"start": 13, "count": 11},
            },
            "tags": chest_info["tags"],
            "surfaces": chest_info["surfaces"],
            "triangles": chest_info["triangles"],
            "vertices": chest_info["vertices"],
            "bounds_rest_m": chest_info["bounds_rest_m"],
            "bounds_all_m": chest_info["bounds_all_m"],
            "byte_size": chest_info["byte_size"],
            "md3_sha256": chest_sha,
            "validation": chest_val,
        }
        (meta_dir / f"{chest_id}.json").write_text(json.dumps(chest_meta, indent=2) + "\n")

        # 3. Build & Export Matching Floor Mimic MD3 (36 frames @ 15 fps)
        mimic_col = build_shared_chest_geometry(spec, is_mimic=True)
        mimic_frames_pos, mimic_tags, mimic_fnames = evaluate_mimic_frames(spec, mimic_col)
        mimic_uv, mimic_tris, mimic_frames_pn = _pack_flat_surface(mimic_col, mimic_frames_pos)
        mimic_md3_path = mimics_dir / f"{mimic_id}.md3"
        mimic_info = write_md3(
            mimic_md3_path,
            surfaces=[(mimic_id, mimic_skin_rel, mimic_uv, mimic_tris, mimic_frames_pn)],
            tags=mimic_tags,
            num_frames=MIMIC_FRAMES,
            frame_names=mimic_fnames,
        )
        mimic_val = validate_md3(mimic_md3_path, base_dir=THIS_DIR, floating=False, max_total_tris=850)
        mimic_sha = _sha256_file(mimic_md3_path)

        mimic_meta = {
            "id": mimic_id,
            "name": spec["mimic_name"],
            "category": "mimic",
            "floor": spec["floor"],
            "floor_num": fn,
            "district": spec["district"],
            "theme": spec["theme"],
            "paired_id": chest_id,
            "leg_count": spec["leg_count"],
            "style": "saturn_psx_angular",
            "floating": False,
            "model": f"models/mimics/{mimic_id}.md3",
            "skin": mimic_skin_rel,
            "tex_size": 256,
            "frames": MIMIC_FRAMES,
            "fps": FPS,
            "attack_peak_frame": 20,
            "clips": {
                "disguised": {"start": 0, "count": 1},
                "awaken": {"start": 1, "count": 12},
                "bite_lunge": {"start": 13, "count": 12},
                "stagger": {"start": 25, "count": 11},
            },
            "tags": mimic_info["tags"],
            "surfaces": mimic_info["surfaces"],
            "triangles": mimic_info["triangles"],
            "vertices": mimic_info["vertices"],
            "bounds_rest_m": mimic_info["bounds_rest_m"],
            "bounds_all_m": mimic_info["bounds_all_m"],
            "byte_size": mimic_info["byte_size"],
            "md3_sha256": mimic_sha,
            "validation": mimic_val,
        }
        (meta_dir / f"{mimic_id}.json").write_text(json.dumps(mimic_meta, indent=2) + "\n")

        summary.append(
            f"F{fn}: {chest_id} ({chest_info['triangles']}T, H={chest_val['height_m']:.2f}m, z0={chest_val['z_min_m']:.4f}) | "
            f"{mimic_id} ({mimic_info['triangles']}T, H={mimic_val['height_m']:.2f}m, z0={mimic_val['z_min_m']:.4f}, legs={spec['leg_count']})"
        )

    print("BUILT 8 FLOOR CHESTS + 8 MATCHING FLOOR MIMICS:")
    for line in summary:
        print(" ", line)


if __name__ == "__main__":
    build_all()
