#!/usr/bin/env python3
"""Sega Saturn / PSX strictly-angular BMesh builders for the 6 active Vesper Ossuary armour sets.

Coordinate & proportion contract:
  - +X forward, +Y left, +Z up, floor at z = 0.000 m, standing height ~1.78 m
  - STRICTLY ZERO spheres, icospheres, capsules, or smooth cylinders (>6 sides)
  - Every part is built from flat-faceted 3-, 4-, or 6-sided angular polyhedra,
    tapered prisms, wedges, coffin-prisms, and folded quad plates
  - Each armour piece is positioned at its exact canonical wear height so
    head + body + arms + legs assemble seamlessly onto the Doppelganger with
    zero gaps or overlap
  - Every part carries a bone group (`head`, `torso`, `arm_u_l`, `arm_f_l`,
    `arm_u_r`, `arm_f_r`, `pelvis`, `leg_u_l`, `leg_l_l`, `leg_u_r`, `leg_l_r`)
    and a 4-quadrant Saturn/PSX atlas zone (`primary`, `secondary`, `bone_horn`,
    `weak_accent`)

Designed to run inside Blender 5.4 (`bmesh`, `mathutils`).
"""
from __future__ import annotations

import math
from typing import Any

import bmesh
from mathutils import Matrix, Vector

# ---------------------------------------------------------------------------
# Canonical Champion Proportions & Joint Pivots (metres, +X fwd, +Y left, +Z up)
# ---------------------------------------------------------------------------

STANDING_HEIGHT_M = 1.78

JOINTS: dict[str, tuple[float, float, float]] = {
    "pelvis": (0.0, 0.0, 0.90),
    "torso": (0.0, 0.0, 1.00),
    "head": (0.0, 0.0, 1.52),
    "arm_u_l": (0.0, 0.215, 1.42),
    "arm_f_l": (-0.015, 0.255, 1.13),
    "arm_u_r": (0.0, -0.215, 1.42),
    "arm_f_r": (-0.015, -0.255, 1.13),
    "leg_u_l": (0.0, 0.105, 0.88),
    "leg_l_l": (0.012, 0.110, 0.48),
    "leg_u_r": (0.0, -0.105, 0.88),
    "leg_l_r": (0.012, -0.110, 0.48),
}

WRIST_L = (0.038, 0.270, 0.84)
WRIST_R = (0.038, -0.270, 0.84)
HAND_L = (0.052, 0.270, 0.80)
HAND_R = (0.052, -0.270, 0.80)
ANKLE_L = (0.0, 0.115, 0.10)
ANKLE_R = (0.0, -0.115, 0.10)

SLOTS = ("head", "body", "arms", "legs")

ACTIVE_SETS: dict[str, dict[str, Any]] = {
    "candle_novice": {
        "name": "Candle Novice",
        "weight_class": "cloth",
        "emblem": "flame",
        "materials": {
            "primary": "stained_apron",
            "secondary": "stained_apron",
            "bone": "tarnished_brass",
            "accent": "charred_ember",
        },
        "palette": {
            "primary": "#C4B490",
            "primary_accent": "#7A6A4E",
            "secondary": "#6E2024",
            "secondary_accent": "#3C1014",
            "bone": "#C29B44",
            "accent": "#FF8C24",
        },
    },
    "gutter_lamplighter": {
        "name": "Gutter Lamplighter",
        "weight_class": "leather",
        "emblem": "flame",
        "materials": {
            "primary": "butcher_apron",
            "secondary": "void_shadow",
            "bone": "tarnished_brass",
            "accent": "charred_ember",
        },
        "palette": {
            "primary": "#524030",
            "primary_accent": "#2E2218",
            "secondary": "#2B323A",
            "secondary_accent": "#181C22",
            "bone": "#CFA240",
            "accent": "#FFBC3C",
        },
    },
    "blind_suturer": {
        "name": "Blind Suturer",
        "weight_class": "leather",
        "emblem": "stitch",
        "materials": {
            "primary": "necrotic_skin",
            "secondary": "butcher_apron",
            "bone": "rusted_iron",
            "accent": "bone_ivory",
        },
        "palette": {
            "primary": "#867460",
            "primary_accent": "#5A1818",
            "secondary": "#5E1E22",
            "secondary_accent": "#2C0E10",
            "bone": "#AEB8C2",
            "accent": "#DFD5BC",
        },
    },
    "reliquary_escort": {
        "name": "Reliquary Escort",
        "weight_class": "mail",
        "emblem": "arch",
        "materials": {
            "primary": "tarnished_brass",
            "secondary": "butcher_apron",
            "bone": "bone_ivory",
            "accent": "sickly_glow",
        },
        "palette": {
            "primary": "#B08B46",
            "primary_accent": "#6E5224",
            "secondary": "#6A222A",
            "secondary_accent": "#3A1016",
            "bone": "#D8CEB8",
            "accent": "#4EC8B4",
        },
    },
    "gate_custodian": {
        "name": "Gate Custodian",
        "weight_class": "plate",
        "emblem": "key",
        "materials": {
            "primary": "rusted_iron",
            "secondary": "void_shadow",
            "bone": "tarnished_brass",
            "accent": "blood_maw",
        },
        "palette": {
            "primary": "#444850",
            "primary_accent": "#6A361E",
            "secondary": "#282C32",
            "secondary_accent": "#14161A",
            "bone": "#BA9040",
            "accent": "#B83428",
        },
    },
    "moon_paladin": {
        "name": "Moon Paladin",
        "weight_class": "plate",
        "emblem": "moon",
        "materials": {
            "primary": "rusted_iron",
            "secondary": "abyssal_flesh",
            "bone": "tarnished_brass",
            "accent": "sickly_glow",
        },
        "palette": {
            "primary": "#B8C4D2",
            "primary_accent": "#6C7C90",
            "secondary": "#2A3E4E",
            "secondary_accent": "#162430",
            "bone": "#DFBE5E",
            "accent": "#7AE8DC",
        },
    },
}

SET_ORDER = (
    "candle_novice",
    "gutter_lamplighter",
    "blind_suturer",
    "reliquary_escort",
    "gate_custodian",
    "moon_paladin",
)


# ---------------------------------------------------------------------------
# Strictly-Angular BMesh Primitive Builder (3-/4-/6-sided polyhedra ONLY)
# ---------------------------------------------------------------------------

class AngularPartCollector:
    """Collects tagged strictly-angular BMesh parts (bone_group, uv_zone, bmesh)."""

    def __init__(self) -> None:
        self.parts: list[dict[str, Any]] = []

    def _add_bm(self, bm: bmesh.types.BMesh, bone: str, zone: str) -> None:
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        self.parts.append({"bone": bone, "zone": zone, "bm": bm})

    def add_box(
        self,
        center: tuple[float, float, float],
        size: tuple[float, float, float],
        bone: str,
        zone: str,
        rot_deg: tuple[float, float, float] = (0.0, 0.0, 0.0),
    ) -> None:
        """Axis-aligned or rotated 4-sided angular box."""
        bm = bmesh.new()
        sx, sy, sz = size[0] * 0.5, size[1] * 0.5, size[2] * 0.5
        coords = [
            (-sx, -sy, -sz), (sx, -sy, -sz), (sx, sy, -sz), (-sx, sy, -sz),
            (-sx, -sy, sz), (sx, -sy, sz), (sx, sy, sz), (-sx, sy, sz),
        ]
        verts = [bm.verts.new(c) for c in coords]
        faces = [
            (0, 3, 2, 1), (4, 5, 6, 7),
            (0, 1, 5, 4), (2, 3, 7, 6),
            (1, 2, 6, 5), (3, 0, 4, 7),
        ]
        for f in faces:
            bm.faces.new([verts[i] for i in f])
        mat = _trs_matrix(center, rot_deg)
        bmesh.ops.transform(bm, matrix=mat, verts=bm.verts)
        self._add_bm(bm, bone, zone)

    def add_loft(
        self,
        rings: list[tuple[float, float, float, float, float]],
        sides: int,
        bone: str,
        zone: str,
        cap_bottom: bool = True,
        cap_top: bool = True,
        angle_offset: float | None = None,
        notch_front_rows: set[int] | None = None,
    ) -> None:
        """Angular 3-, 4-, or 6-sided vertical loft along Z.

        Each ring is `(z, rx_fwd, ry_side, x_off, y_off)`.
        `sides` MUST be 3, 4, or 6 (strictly angular Saturn/PSX rule).
        """
        if sides not in (3, 4, 6):
            raise ValueError(f"Saturn/PSX angular rule violated: sides={sides} (must be 3, 4, or 6)")
        bm = bmesh.new()
        a0 = angle_offset if angle_offset is not None else (math.pi / sides if sides == 4 else 0.0)
        ring_verts: list[list[bmesh.types.BMVert]] = []
        for z, rx, ry, xo, yo in rings:
            rv = []
            for i in range(sides):
                a = a0 + i * (2.0 * math.pi / sides)
                vx = xo + math.cos(a) * rx
                vy = yo + math.sin(a) * ry
                rv.append(bm.verts.new((vx, vy, z)))
            ring_verts.append(rv)

        notch = notch_front_rows or set()
        for r in range(len(ring_verts) - 1):
            r0 = ring_verts[r]
            r1 = ring_verts[r + 1]
            for i in range(sides):
                j = (i + 1) % sides
                # Skip front-facing quad (+X face) when creating a helm/hood aperture
                if r in notch:
                    cx = 0.25 * (r0[i].co.x + r0[j].co.x + r1[i].co.x + r1[j].co.x)
                    cy = 0.25 * (r0[i].co.y + r0[j].co.y + r1[i].co.y + r1[j].co.y)
                    if cx > 0.0 and abs(cy) < cx * 0.95:
                        continue
                bm.faces.new((r0[i], r0[j], r1[j], r1[i]))

        if cap_bottom and len(ring_verts[0]) >= 3:
            bm.faces.new(list(reversed(ring_verts[0])))
        if cap_top and len(ring_verts[-1]) >= 3:
            bm.faces.new(ring_verts[-1])
        self._add_bm(bm, bone, zone)

    def add_prism_seg(
        self,
        p0: tuple[float, float, float],
        p1: tuple[float, float, float],
        r0: tuple[float, float],
        r1: tuple[float, float],
        sides: int,
        bone: str,
        zone: str,
        cap_start: bool = True,
        cap_end: bool = True,
    ) -> None:
        """Tapered 3-, 4-, or 6-sided angular prism between 3D points p0 and p1."""
        if sides not in (3, 4, 6):
            raise ValueError(f"Saturn/PSX angular rule violated: sides={sides}")
        v0 = Vector(p0)
        v1 = Vector(p1)
        axis = v1 - v0
        length = axis.length
        if length < 1e-5:
            return
        z_dir = axis / length
        ref = Vector((1.0, 0.0, 0.0)) if abs(z_dir.x) < 0.85 else Vector((0.0, 1.0, 0.0))
        y_dir = z_dir.cross(ref).normalized()
        x_dir = y_dir.cross(z_dir).normalized()

        bm = bmesh.new()
        a0 = math.pi / sides if sides == 4 else 0.0
        ring0: list[bmesh.types.BMVert] = []
        ring1: list[bmesh.types.BMVert] = []
        for i in range(sides):
            a = a0 + i * (2.0 * math.pi / sides)
            ca, sa = math.cos(a), math.sin(a)
            pt0 = v0 + x_dir * (ca * r0[0]) + y_dir * (sa * r0[1])
            pt1 = v1 + x_dir * (ca * r1[0]) + y_dir * (sa * r1[1])
            ring0.append(bm.verts.new(pt0))
            ring1.append(bm.verts.new(pt1))

        for i in range(sides):
            j = (i + 1) % sides
            bm.faces.new((ring0[i], ring0[j], ring1[j], ring1[i]))
        if cap_start:
            bm.faces.new(list(reversed(ring0)))
        if cap_end:
            bm.faces.new(ring1)
        self._add_bm(bm, bone, zone)

    def add_pyramid(
        self,
        base_center: tuple[float, float, float],
        tip: tuple[float, float, float],
        rx: float,
        ry: float,
        sides: int,
        bone: str,
        zone: str,
    ) -> None:
        """Angular 3- or 4-sided pyramid/spike/flame prism."""
        if sides not in (3, 4, 6):
            raise ValueError(f"Saturn/PSX angular rule violated: sides={sides}")
        v0 = Vector(base_center)
        v1 = Vector(tip)
        axis = v1 - v0
        if axis.length < 1e-5:
            return
        z_dir = axis.normalized()
        ref = Vector((1.0, 0.0, 0.0)) if abs(z_dir.x) < 0.85 else Vector((0.0, 1.0, 0.0))
        y_dir = z_dir.cross(ref).normalized()
        x_dir = y_dir.cross(z_dir).normalized()

        bm = bmesh.new()
        a0 = math.pi / sides if sides == 4 else 0.0
        base_v = []
        for i in range(sides):
            a = a0 + i * (2.0 * math.pi / sides)
            pt = v0 + x_dir * (math.cos(a) * rx) + y_dir * (math.sin(a) * ry)
            base_v.append(bm.verts.new(pt))
        tip_v = bm.verts.new(v1)
        for i in range(sides):
            j = (i + 1) % sides
            bm.faces.new((base_v[i], base_v[j], tip_v))
        bm.faces.new(list(reversed(base_v)))
        self._add_bm(bm, bone, zone)

    def add_plate_slab(
        self,
        corners_front: list[tuple[float, float, float]],
        thickness_vec: tuple[float, float, float],
        bone: str,
        zone: str,
    ) -> None:
        """Extruded planar polygon plate (3-6 corners) with crisp thickness."""
        bm = bmesh.new()
        tv = Vector(thickness_vec)
        front = [bm.verts.new(c) for c in corners_front]
        back = [bm.verts.new(Vector(c) + tv) for c in corners_front]
        n = len(front)
        bm.faces.new(front)
        bm.faces.new(list(reversed(back)))
        for i in range(n):
            j = (i + 1) % n
            bm.faces.new((front[i], back[i], back[j], front[j]))
        self._add_bm(bm, bone, zone)

    def add_wedge(
        self,
        center: tuple[float, float, float],
        size: tuple[float, float, float],
        bone: str,
        zone: str,
        rot_deg: tuple[float, float, float] = (0.0, 0.0, 0.0),
    ) -> None:
        """Triangular-prism angular wedge pointing toward +X."""
        bm = bmesh.new()
        hx, hy, hz = size[0] * 0.5, size[1] * 0.5, size[2] * 0.5
        coords = [
            (-hx, -hy, -hz), (hx, 0.0, -hz), (-hx, hy, -hz),
            (-hx, -hy, hz), (hx, 0.0, hz), (-hx, hy, hz),
        ]
        v = [bm.verts.new(c) for c in coords]
        bm.faces.new((v[0], v[2], v[1]))
        bm.faces.new((v[3], v[4], v[5]))
        bm.faces.new((v[0], v[1], v[4], v[3]))
        bm.faces.new((v[1], v[2], v[5], v[4]))
        bm.faces.new((v[2], v[0], v[3], v[5]))
        mat = _trs_matrix(center, rot_deg)
        bmesh.ops.transform(bm, matrix=mat, verts=bm.verts)
        self._add_bm(bm, bone, zone)


def _trs_matrix(pos: tuple[float, float, float], rot_deg: tuple[float, float, float]) -> Matrix:
    rx, ry, rz = [math.radians(a) for a in rot_deg]
    mat = Matrix.Translation(Vector(pos))
    mat = mat @ Matrix.Rotation(rz, 4, "Z") @ Matrix.Rotation(ry, 4, "Y") @ Matrix.Rotation(rx, 4, "X")
    return mat


def _lerp3(a: tuple[float, float, float], b: tuple[float, float, float], t: float) -> tuple[float, float, float]:
    return (
        a[0] + (b[0] - a[0]) * t,
        a[1] + (b[1] - a[1]) * t,
        a[2] + (b[2] - a[2]) * t,
    )


# ---------------------------------------------------------------------------
# HEAD Builders (6 sets, each <= 185 tris, exact wear height z ~ 1.48..1.90)
# ---------------------------------------------------------------------------

def _build_head(c: AngularPartCollector, set_id: str) -> None:
    b = "head"
    if set_id == "candle_novice":
        # Wax-dripped pointed gothic cowl with angular sunburst halo & 3 candles
        c.add_loft(
            [
                (1.47, 0.125, 0.135, -0.01, 0.0),
                (1.56, 0.130, 0.130, 0.00, 0.0),
                (1.69, 0.122, 0.118, 0.005, 0.0),
                (1.78, 0.075, 0.072, -0.025, 0.0),
                (1.86, 0.018, 0.018, -0.065, 0.0),
            ],
            sides=6,
            bone=b,
            zone="primary",
            notch_front_rows={1},
        )
        # Oxblood hood trim collar
        c.add_loft(
            [(1.46, 0.132, 0.142, -0.01, 0.0), (1.51, 0.126, 0.134, -0.01, 0.0)],
            sides=6,
            bone=b,
            zone="secondary",
            cap_bottom=False,
            cap_top=False,
        )
        # Angular 5-spike brass sunburst halo behind head
        for i in range(5):
            ang = -1.10 + i * 0.55
            p0 = (-0.075, math.sin(ang) * 0.12, 1.69 + math.cos(ang) * 0.12)
            p1 = (-0.080, math.sin(ang) * 0.24, 1.69 + math.cos(ang) * 0.24)
            c.add_pyramid(p0, p1, 0.012, 0.012, 4, b, "bone_horn")
        # 3 faceted tallow candles + diamond ember flames
        for cx, cy, cz, ch in [(0.02, 0.0, 1.77, 0.095), (0.01, 0.085, 1.72, 0.075), (0.01, -0.085, 1.72, 0.075)]:
            c.add_prism_seg((cx, cy, cz), (cx, cy, cz + ch), (0.015, 0.015), (0.012, 0.012), 4, b, "primary")
            c.add_pyramid((cx, cy, cz + ch), (cx, cy, cz + ch + 0.042), 0.011, 0.011, 4, b, "weak_accent")

    elif set_id == "gutter_lamplighter":
        # Wide-brimmed angular lantern-hat + brow lantern clasp
        c.add_loft(
            [
                (1.48, 0.095, 0.095, 0.0, 0.0),
                (1.56, 0.105, 0.102, 0.0, 0.0),
                (1.69, 0.112, 0.108, 0.0, 0.0),
            ],
            sides=6,
            bone=b,
            zone="secondary",
            notch_front_rows={1},
        )
        # Wide hexagonal angular brim
        c.add_loft(
            [
                (1.685, 0.235, 0.245, 0.015, 0.0),
                (1.705, 0.240, 0.250, 0.015, 0.0),
                (1.725, 0.120, 0.120, 0.0, 0.0),
            ],
            sides=6,
            bone=b,
            zone="primary",
        )
        # Tapered 4-sided angular hat crown
        c.add_loft(
            [
                (1.715, 0.115, 0.115, 0.0, 0.0),
                (1.815, 0.092, 0.092, -0.015, 0.0),
                (1.855, 0.055, 0.055, -0.025, 0.0),
            ],
            sides=4,
            bone=b,
            zone="primary",
        )
        # Brass hatband & square brow lantern cage + glowing amber core
        c.add_box((0.125, 0.0, 1.745), (0.055, 0.058, 0.068), b, "bone_horn")
        c.add_box((0.135, 0.0, 1.745), (0.044, 0.038, 0.046), b, "weak_accent")

    elif set_id == "blind_suturer":
        # Blindfolded surgeon's mitre/visor with stitched slits
        c.add_loft(
            [
                (1.47, 0.120, 0.125, -0.01, 0.0),
                (1.57, 0.122, 0.118, 0.0, 0.0),
                (1.70, 0.118, 0.114, 0.0, 0.0),
                (1.82, 0.072, 0.065, -0.01, 0.0),
                (1.90, 0.015, 0.045, -0.015, 0.0),
            ],
            sides=6,
            bone=b,
            zone="secondary",
        )
        # Angular blindfold visor wrap across eyes
        c.add_loft(
            [
                (1.615, 0.128, 0.122, 0.008, 0.0),
                (1.675, 0.130, 0.124, 0.008, 0.0),
            ],
            sides=6,
            bone=b,
            zone="primary",
            cap_bottom=False,
            cap_top=False,
        )
        # Recessed horizontal steel slit bar + 4 chalky bone vertical cross-sutures
        c.add_box((0.126, 0.0, 1.645), (0.018, 0.150, 0.012), b, "bone_horn")
        for sy in (-0.048, -0.016, 0.016, 0.048):
            c.add_box((0.134, sy, 1.645), (0.012, 0.010, 0.056), b, "weak_accent")

    elif set_id == "reliquary_escort":
        # Peaked gothic sallet + miniature reliquary cage crest
        c.add_loft(
            [
                (1.51, 0.105, 0.105, -0.01, 0.0),
                (1.59, 0.125, 0.115, -0.015, 0.0),
                (1.68, 0.132, 0.118, 0.005, 0.0),
                (1.76, 0.105, 0.095, 0.0, 0.0),
                (1.81, 0.040, 0.036, 0.0, 0.0),
            ],
            sides=6,
            bone=b,
            zone="primary",
            notch_front_rows={1},
        )
        # Swept angular sallet rear neck-tail & pointed front visor beak
        c.add_wedge((-0.115, 0.0, 1.565), (0.11, 0.15, 0.065), b, "primary", rot_deg=(0.0, 22.0, 180.0))
        c.add_wedge((0.130, 0.0, 1.685), (0.075, 0.135, 0.042), b, "bone_horn", rot_deg=(0.0, 14.0, 0.0))
        # Reliquary cage crest on crown (4 corner ribs + glowing teal relic prism)
        c.add_box((0.0, 0.0, 1.815), (0.064, 0.064, 0.016), b, "bone_horn")
        c.add_pyramid((0.0, 0.0, 1.895), (0.0, 0.0, 1.945), 0.036, 0.036, 4, b, "primary")
        c.add_box((0.0, 0.0, 1.855), (0.036, 0.036, 0.068), b, "weak_accent")
        for sx in (-0.026, 0.026):
            for sy in (-0.026, 0.026):
                c.add_box((sx, sy, 1.855), (0.009, 0.009, 0.078), b, "bone_horn")

    elif set_id == "gate_custodian":
        # Heavy flat-topped iron kettle/portcullis helm
        c.add_loft(
            [
                (1.53, 0.112, 0.112, 0.0, 0.0),
                (1.66, 0.120, 0.118, 0.0, 0.0),
                (1.73, 0.125, 0.122, 0.0, 0.0),
            ],
            sides=6,
            bone=b,
            zone="secondary",
            notch_front_rows={0, 1},
        )
        # Wide flat-topped iron kettle brim & chunky boiler pot crown
        c.add_loft(
            [
                (1.715, 0.185, 0.185, 0.0, 0.0),
                (1.740, 0.188, 0.188, 0.0, 0.0),
                (1.755, 0.130, 0.128, 0.0, 0.0),
                (1.835, 0.118, 0.116, 0.0, 0.0),
            ],
            sides=6,
            bone=b,
            zone="primary",
        )
        # Short angular spire finial
        c.add_pyramid((0.0, 0.0, 1.835), (0.0, 0.0, 1.925), 0.024, 0.024, 4, b, "bone_horn")
        # Portcullis visor grille (4 vertical brass bars + 1 cross-bar)
        for sy in (-0.054, -0.018, 0.018, 0.054):
            c.add_box((0.126, sy, 1.635), (0.014, 0.012, 0.165), b, "bone_horn")
        c.add_box((0.130, 0.0, 1.640), (0.016, 0.140, 0.016), b, "bone_horn")

    elif set_id == "moon_paladin":
        # Crescent-crested angular barbute helm
        c.add_loft(
            [
                (1.52, 0.106, 0.102, 0.0, 0.0),
                (1.62, 0.122, 0.114, 0.008, 0.0),
                (1.72, 0.126, 0.116, 0.005, 0.0),
                (1.79, 0.095, 0.088, -0.005, 0.0),
                (1.83, 0.032, 0.030, -0.008, 0.0),
            ],
            sides=6,
            bone=b,
            zone="primary",
            notch_front_rows={0, 1},
        )
        # Sharp cheek guards framing T-opening + central nasal ridge
        for s in (-1.0, 1.0):
            c.add_box((0.102, s * 0.058, 1.595), (0.042, 0.048, 0.115), b, "primary", rot_deg=(0.0, 0.0, -s * 20.0))
        c.add_box((0.128, 0.0, 1.675), (0.022, 0.016, 0.085), b, "bone_horn")
        # Bold sweeping gilded crescent-moon crest rising from crown
        c.add_box((0.02, 0.0, 1.835), (0.024, 0.090, 0.028), b, "bone_horn")
        for s in (-1.0, 1.0):
            c.add_prism_seg(
                (0.02, s * 0.032, 1.840),
                (0.02, s * 0.125, 1.880),
                (0.014, 0.018),
                (0.011, 0.013),
                4,
                b,
                "bone_horn",
            )
            c.add_pyramid(
                (0.02, s * 0.125, 1.880),
                (0.02, s * 0.140, 1.955),
                0.012,
                0.012,
                4,
                b,
                "weak_accent",
            )
    else:
        raise ValueError(f"Unknown armour set: {set_id}")


# ---------------------------------------------------------------------------
# BODY Builders (6 sets, each <= 210 tris, exact wear height z ~ 0.80..1.50)
# ---------------------------------------------------------------------------

def _build_body(c: AngularPartCollector, set_id: str) -> None:
    b = "torso"
    if set_id == "candle_novice":
        # Folded angular cassock vestment + oxblood stole + shoulder mantle
        c.add_loft(
            [
                (0.80, 0.148, 0.215, 0.0, 0.0),
                (0.98, 0.125, 0.172, 0.0, 0.0),
                (1.16, 0.130, 0.180, 0.0, 0.0),
                (1.36, 0.145, 0.205, 0.0, 0.0),
                (1.48, 0.105, 0.135, 0.0, 0.0),
            ],
            sides=6,
            bone=b,
            zone="primary",
        )
        # Brass waist rope-belt
        c.add_loft(
            [(0.98, 0.136, 0.182, 0.0, 0.0), (1.03, 0.136, 0.182, 0.0, 0.0)],
            sides=6,
            bone=b,
            zone="bone_horn",
            cap_bottom=False,
            cap_top=False,
        )
        # Twin oxblood front stole strips + angular shoulder capelet
        for s in (-1.0, 1.0):
            c.add_box((0.148, s * 0.072, 1.13), (0.024, 0.056, 0.62), b, "secondary")
            c.add_wedge((0.0, s * 0.175, 1.425), (0.20, 0.12, 0.085), b, "secondary", rot_deg=(s * 18.0, 0.0, 90.0))
        # Sternum flame emblem
        c.add_pyramid((0.155, 0.0, 1.28), (0.165, 0.0, 1.38), 0.028, 0.022, 4, b, "weak_accent")

    elif set_id == "gutter_lamplighter":
        # Angular oilskin coat + brass lantern clasp + shoulder crane lantern
        c.add_loft(
            [
                (0.83, 0.142, 0.205, -0.01, 0.0),
                (1.00, 0.128, 0.175, 0.0, 0.0),
                (1.22, 0.138, 0.195, 0.0, 0.0),
                (1.39, 0.152, 0.215, 0.0, 0.0),
                (1.49, 0.108, 0.135, 0.0, 0.0),
            ],
            sides=6,
            bone=b,
            zone="primary",
        )
        # High turned-up collar & angular coat lapels
        c.add_loft(
            [(1.46, 0.118, 0.142, -0.01, 0.0), (1.53, 0.128, 0.152, -0.015, 0.0)],
            sides=6,
            bone=b,
            zone="secondary",
            cap_bottom=False,
            cap_top=False,
        )
        # Belt & brass chest lantern clasp
        c.add_box((0.142, 0.0, 1.02), (0.030, 0.34, 0.048), b, "bone_horn")
        c.add_box((0.156, 0.0, 1.27), (0.036, 0.085, 0.095), b, "bone_horn")
        c.add_box((0.168, 0.0, 1.27), (0.022, 0.048, 0.058), b, "weak_accent")
        # Signature left-shoulder brass crane arm suspending an angular lantern
        c.add_prism_seg((0.0, 0.17, 1.44), (0.03, 0.31, 1.58), (0.014, 0.014), (0.011, 0.011), 4, b, "bone_horn")
        c.add_prism_seg((0.03, 0.31, 1.58), (0.05, 0.34, 1.50), (0.011, 0.011), (0.009, 0.009), 4, b, "bone_horn")
        c.add_pyramid((0.05, 0.34, 1.46), (0.05, 0.34, 1.51), 0.044, 0.044, 4, b, "bone_horn")
        c.add_box((0.05, 0.34, 1.415), (0.052, 0.052, 0.080), b, "weak_accent")

    elif set_id == "blind_suturer":
        # Butcher-apron coat & diagonal suture rib-straps
        c.add_loft(
            [
                (0.92, 0.132, 0.180, 0.0, 0.0),
                (1.06, 0.128, 0.175, 0.0, 0.0),
                (1.26, 0.140, 0.195, 0.0, 0.0),
                (1.41, 0.152, 0.212, 0.0, 0.0),
                (1.49, 0.105, 0.130, 0.0, 0.0),
            ],
            sides=6,
            bone=b,
            zone="primary",
        )
        # Heavy oxblood butcher apron slab hanging down front
        c.add_box((0.142, 0.0, 1.07), (0.026, 0.255, 0.56), b, "secondary")
        # Diagonal X-cross leather & bone suture rib-straps across chest
        c.add_prism_seg((0.152, -0.14, 1.41), (0.152, 0.14, 1.05), (0.014, 0.022), (0.014, 0.022), 4, b, "bone_horn")
        c.add_prism_seg((0.152, 0.14, 1.41), (0.152, -0.14, 1.05), (0.014, 0.022), (0.014, 0.022), 4, b, "bone_horn")
        # 3 horizontal chalky rib-suture bars + 2 hip scalpels
        for rz in (1.16, 1.24, 1.32):
            c.add_box((0.162, 0.0, rz), (0.014, 0.16, 0.014), b, "weak_accent")
        for s in (-1.0, 1.0):
            c.add_pyramid((0.14, s * 0.15, 0.99), (0.15, s * 0.16, 0.80), 0.012, 0.018, 4, b, "bone_horn")

    elif set_id == "reliquary_escort":
        # Flared brigandine cuirass & tabard + twin peaked shoulder shrines
        c.add_loft(
            [
                (0.92, 0.136, 0.185, 0.0, 0.0),
                (1.06, 0.132, 0.178, 0.0, 0.0),
                (1.26, 0.148, 0.205, 0.0, 0.0),
                (1.41, 0.160, 0.222, 0.0, 0.0),
                (1.49, 0.112, 0.138, 0.0, 0.0),
            ],
            sides=6,
            bone=b,
            zone="primary",
        )
        # Front & back oxblood tabard panels
        c.add_box((0.146, 0.0, 0.95), (0.022, 0.19, 0.36), b, "secondary")
        c.add_box((-0.142, 0.0, 0.95), (0.022, 0.20, 0.36), b, "secondary")
        # Gothic lancet chest reliquary plaque
        c.add_box((0.162, 0.0, 1.27), (0.028, 0.12, 0.19), b, "bone_horn")
        c.add_box((0.172, 0.0, 1.27), (0.016, 0.065, 0.125), b, "weak_accent")
        # Twin angular shoulder shrines
        for s in (-1.0, 1.0):
            c.add_box((0.0, s * 0.175, 1.48), (0.080, 0.075, 0.085), b, "bone_horn")
            c.add_pyramid((0.0, s * 0.175, 1.525), (0.0, s * 0.175, 1.615), 0.046, 0.044, 4, b, "primary")

    elif set_id == "gate_custodian":
        # Bolted boiler-plate breastplate + hanging brass portcullis tasset
        c.add_loft(
            [
                (0.92, 0.152, 0.205, 0.0, 0.0),
                (1.08, 0.150, 0.202, 0.0, 0.0),
                (1.28, 0.170, 0.228, 0.008, 0.0),
                (1.42, 0.174, 0.238, 0.0, 0.0),
                (1.50, 0.128, 0.155, 0.0, 0.0),
            ],
            sides=6,
            bone=b,
            zone="primary",
        )
        # Horizontal bolted boiler ribs
        for rz in (1.14, 1.26, 1.37):
            c.add_box((0.168, 0.0, rz), (0.026, 0.32, 0.028), b, "bone_horn")
        # Hanging brass portcullis tasset (3 vertical bars + 2 cross-bars)
        for sy in (-0.065, 0.0, 0.065):
            c.add_box((0.155, sy, 0.80), (0.018, 0.018, 0.26), b, "bone_horn")
        for rz in (0.87, 0.73):
            c.add_box((0.158, 0.0, rz), (0.020, 0.165, 0.018), b, "bone_horn")
        # Crimson furnace-seal sternum plate
        c.add_box((0.178, 0.0, 1.28), (0.018, 0.075, 0.095), b, "weak_accent")

    elif set_id == "moon_paladin":
        # Silvered gothic plate cuirass + crescent collar + angular split cape
        c.add_loft(
            [
                (0.92, 0.134, 0.176, 0.0, 0.0),
                (1.06, 0.130, 0.170, 0.0, 0.0),
                (1.26, 0.154, 0.208, 0.012, 0.0),
                (1.41, 0.164, 0.226, 0.008, 0.0),
                (1.49, 0.110, 0.136, 0.0, 0.0),
            ],
            sides=6,
            bone=b,
            zone="primary",
        )
        # Sharp gothic chest ridge & gilded lunar crescent collar
        c.add_wedge((0.160, 0.0, 1.26), (0.055, 0.18, 0.26), b, "primary")
        c.add_box((0.152, 0.0, 1.38), (0.032, 0.29, 0.032), b, "bone_horn")
        for s in (-1.0, 1.0):
            c.add_prism_seg((0.11, s * 0.13, 1.38), (0.03, s * 0.24, 1.48), (0.018, 0.020), (0.014, 0.016), 4, b, "bone_horn")
            # Angular split rear nocturne cape panels
            c.add_plate_slab(
                [
                    (-0.12, s * 0.03, 1.44),
                    (-0.14, s * 0.18, 1.42),
                    (-0.22, s * 0.22, 0.80),
                    (-0.18, s * 0.05, 0.74),
                ],
                (0.018, 0.0, 0.0),
                b,
                "secondary",
            )
        c.add_pyramid((0.182, 0.0, 1.22), (0.186, 0.0, 1.33), 0.024, 0.024, 4, b, "weak_accent")
    else:
        raise ValueError(f"Unknown armour set: {set_id}")


# ---------------------------------------------------------------------------
# ARMS Builders (6 sets, each <= 210 tris, exact wear positions L & R)
# ---------------------------------------------------------------------------

def _build_arms(c: AngularPartCollector, set_id: str) -> None:
    for s, suf in ((1.0, "l"), (-1.0, "r")):
        b_u = f"arm_u_{suf}"
        b_f = f"arm_f_{suf}"
        sh = JOINTS[b_u]
        el = JOINTS[b_f]
        wr = WRIST_L if s > 0 else WRIST_R
        ha = HAND_L if s > 0 else HAND_R

        if set_id == "candle_novice":
            # Cloth sleeves + wrapped bracers + small right-shoulder candles
            c.add_prism_seg(sh, el, (0.068, 0.068), (0.056, 0.056), 4, b_u, "primary")
            c.add_prism_seg(el, wr, (0.056, 0.056), (0.044, 0.044), 4, b_f, "secondary")
            for t in (0.28, 0.68):
                p0 = _lerp3(el, wr, t)
                p1 = _lerp3(el, wr, t + 0.14)
                c.add_prism_seg(p0, p1, (0.054, 0.054), (0.050, 0.050), 4, b_f, "bone_horn")
            c.add_box(ha, (0.062, 0.052, 0.088), b_f, "primary")
            if s < 0:
                c.add_prism_seg((sh[0], sh[1] - 0.04, sh[2] + 0.05), (sh[0], sh[1] - 0.04, sh[2] + 0.13), (0.014, 0.014), (0.011, 0.011), 4, b_u, "primary")
                c.add_pyramid((sh[0], sh[1] - 0.04, sh[2] + 0.13), (sh[0], sh[1] - 0.04, sh[2] + 0.165), 0.010, 0.010, 4, b_u, "weak_accent")

        elif set_id == "gutter_lamplighter":
            # Oilskin sleeves + wide cuffed leather gloves
            c.add_prism_seg(sh, el, (0.072, 0.072), (0.058, 0.058), 4, b_u, "primary")
            c.add_box((sh[0], sh[1] + s * 0.02, sh[2] + 0.02), (0.12, 0.095, 0.085), b_u, "secondary")
            c.add_prism_seg(el, wr, (0.058, 0.058), (0.046, 0.046), 4, b_f, "primary")
            # Flared angular gauntlet cuff
            c.add_prism_seg(_lerp3(el, wr, 0.35), wr, (0.068, 0.068), (0.050, 0.050), 4, b_f, "secondary")
            c.add_box(_lerp3(el, wr, 0.75), (0.074, 0.074, 0.026), b_f, "bone_horn")
            c.add_box(ha, (0.068, 0.056, 0.092), b_f, "secondary")

        elif set_id == "blind_suturer":
            # Stitched hide sleeves + needle-cuffed forearms
            c.add_prism_seg(sh, el, (0.068, 0.068), (0.054, 0.054), 4, b_u, "primary")
            c.add_prism_seg(el, wr, (0.054, 0.054), (0.044, 0.044), 4, b_f, "secondary")
            # Forearm cuff + twin protruding steel surgical needles
            c.add_prism_seg(_lerp3(el, wr, 0.48), _lerp3(el, wr, 0.88), (0.058, 0.058), (0.052, 0.052), 4, b_f, "primary")
            mid = _lerp3(el, wr, 0.65)
            for dz in (-0.024, 0.024):
                c.add_pyramid(
                    (mid[0] + 0.02, mid[1] + s * 0.04, mid[2] + dz),
                    (mid[0] + 0.04, mid[1] + s * 0.11, mid[2] + dz + 0.05),
                    0.008,
                    0.008,
                    3,
                    b_f,
                    "bone_horn",
                )
            c.add_box(ha, (0.062, 0.052, 0.088), b_f, "primary")

        elif set_id == "reliquary_escort":
            # Angular layered pauldrons + faceted vambraces
            c.add_wedge((sh[0], sh[1] + s * 0.035, sh[2] + 0.02), (0.14, 0.13, 0.11), b_u, "primary", rot_deg=(s * 24.0, 0.0, s * 90.0))
            c.add_prism_seg(sh, el, (0.066, 0.066), (0.056, 0.056), 4, b_u, "secondary")
            c.add_box((el[0], el[1] + s * 0.02, el[2]), (0.082, 0.082, 0.064), b_f, "bone_horn")
            c.add_prism_seg(el, wr, (0.058, 0.058), (0.046, 0.046), 4, b_f, "primary")
            c.add_box(ha, (0.070, 0.058, 0.094), b_f, "primary")

        elif set_id == "gate_custodian":
            # Heavy boxy turret-pauldrons + iron vambraces + oversized boxy gauntlets
            c.add_box((sh[0], sh[1] + s * 0.035, sh[2] + 0.035), (0.145, 0.135, 0.135), b_u, "primary")
            c.add_box((sh[0], sh[1] + s * 0.035, sh[2] + 0.115), (0.115, 0.095, 0.032), b_u, "bone_horn")
            c.add_prism_seg(sh, el, (0.072, 0.072), (0.062, 0.062), 4, b_u, "secondary")
            c.add_prism_seg(el, wr, (0.066, 0.066), (0.056, 0.056), 4, b_f, "primary")
            c.add_box(ha, (0.092, 0.082, 0.112), b_f, "primary")
            c.add_box((ha[0] + 0.042, ha[1], ha[2]), (0.022, 0.076, 0.088), b_f, "bone_horn")

        elif set_id == "moon_paladin":
            # Faceted swept wing-pauldrons + gothic gauntlets
            c.add_wedge((sh[0], sh[1] + s * 0.055, sh[2] + 0.035), (0.17, 0.15, 0.11), b_u, "primary", rot_deg=(s * 28.0, -14.0, s * 90.0))
            c.add_pyramid(
                (sh[0], sh[1] + s * 0.07, sh[2] + 0.06),
                (sh[0] - 0.05, sh[1] + s * 0.17, sh[2] + 0.14),
                0.028,
                0.018,
                4,
                b_u,
                "bone_horn",
            )
            c.add_prism_seg(sh, el, (0.066, 0.066), (0.055, 0.055), 4, b_u, "secondary")
            c.add_prism_seg(el, wr, (0.060, 0.060), (0.048, 0.048), 4, b_f, "primary")
            c.add_box(ha, (0.074, 0.060, 0.098), b_f, "primary")
            c.add_box((ha[0], ha[1] + s * 0.030, ha[2] + 0.01), (0.055, 0.016, 0.070), b_f, "bone_horn")
        else:
            raise ValueError(f"Unknown armour set: {set_id}")


# ---------------------------------------------------------------------------
# LEGS Builders (6 sets, each <= 210 tris, grounded strictly at z = 0.000)
# ---------------------------------------------------------------------------

def _build_legs(c: AngularPartCollector, set_id: str) -> None:
    # Pelvis girdle (shared structure, styled per set)
    girdle_zone = "primary" if set_id in ("gate_custodian", "moon_paladin") else "secondary"
    c.add_loft(
        [
            (0.83, 0.125, 0.175, 0.0, 0.0),
            (0.93, 0.130, 0.180, 0.0, 0.0),
        ],
        sides=6,
        bone="pelvis",
        zone=girdle_zone,
    )

    for s, suf in ((1.0, "l"), (-1.0, "r")):
        b_u = f"leg_u_{suf}"
        b_l = f"leg_l_{suf}"
        hip = JOINTS[b_u]
        knee = JOINTS[b_l]
        ank = ANKLE_L if s > 0 else ANKLE_R

        if set_id == "candle_novice":
            # Cloth trousers + strapped gaiters + square-toe boots
            c.add_prism_seg(hip, knee, (0.082, 0.082), (0.066, 0.066), 4, b_u, "primary")
            c.add_prism_seg(knee, ank, (0.066, 0.066), (0.050, 0.050), 4, b_l, "secondary")
            for t in (0.22, 0.56):
                p0 = _lerp3(knee, ank, t)
                p1 = _lerp3(knee, ank, t + 0.12)
                c.add_prism_seg(p0, p1, (0.064, 0.064), (0.060, 0.060), 4, b_l, "bone_horn")
            c.add_box((ank[0] + 0.040, ank[1], 0.050), (0.185, 0.092, 0.100), b_l, "secondary")

        elif set_id == "gutter_lamplighter":
            # Breeches + tall flared buckled wading boots
            c.add_prism_seg(hip, knee, (0.086, 0.086), (0.070, 0.070), 4, b_u, "secondary")
            c.add_prism_seg(knee, ank, (0.076, 0.076), (0.056, 0.056), 4, b_l, "primary")
            # Flared angular wading boot cuff & brass buckle
            c.add_box((knee[0], knee[1], knee[2] - 0.03), (0.125, 0.125, 0.068), b_l, "primary")
            c.add_box((knee[0] + 0.065, knee[1], knee[2] - 0.03), (0.022, 0.048, 0.036), b_l, "bone_horn")
            c.add_box((ank[0] + 0.045, ank[1], 0.052), (0.200, 0.100, 0.104), b_l, "primary")

        elif set_id == "blind_suturer":
            # Stitched thigh wraps + tall surgical boots
            c.add_prism_seg(hip, knee, (0.084, 0.084), (0.068, 0.068), 4, b_u, "primary")
            c.add_prism_seg(knee, ank, (0.070, 0.070), (0.052, 0.052), 4, b_l, "secondary")
            c.add_box((knee[0] + 0.058, knee[1], knee[2]), (0.024, 0.078, 0.078), b_l, "weak_accent")
            c.add_box((ank[0] + 0.042, ank[1], 0.050), (0.195, 0.094, 0.100), b_l, "secondary")
            c.add_wedge((ank[0] + 0.145, ank[1], 0.038), (0.055, 0.082, 0.076), b_l, "bone_horn")

        elif set_id == "reliquary_escort":
            # Fluted angular greaves + diamond knee poleyns + armoured boots
            c.add_prism_seg(hip, knee, (0.088, 0.088), (0.072, 0.072), 4, b_u, "secondary")
            c.add_box((hip[0], hip[1] + s * 0.045, hip[2] - 0.11), (0.11, 0.05, 0.16), b_u, "primary")
            c.add_wedge((knee[0] + 0.064, knee[1], knee[2]), (0.048, 0.088, 0.095), b_l, "bone_horn")
            c.add_prism_seg(knee, ank, (0.074, 0.074), (0.056, 0.056), 4, b_l, "primary")
            c.add_box((ank[0] + 0.045, ank[1], 0.052), (0.200, 0.098, 0.104), b_l, "primary")

        elif set_id == "gate_custodian":
            # Heavy iron leg pillars + bolted knee blocks + broad iron-shod sabatons
            c.add_prism_seg(hip, knee, (0.096, 0.096), (0.080, 0.080), 4, b_u, "primary")
            c.add_box((knee[0] + 0.060, knee[1], knee[2]), (0.052, 0.108, 0.100), b_l, "bone_horn")
            c.add_prism_seg(knee, ank, (0.084, 0.084), (0.068, 0.068), 4, b_l, "primary")
            c.add_box((ank[0] + 0.050, ank[1], 0.055), (0.220, 0.118, 0.110), b_l, "primary")
            c.add_box((ank[0] + 0.155, ank[1], 0.045), (0.028, 0.116, 0.090), b_l, "bone_horn")

        elif set_id == "moon_paladin":
            # Silvered pointed gothic greaves + long pointed sabatons
            c.add_prism_seg(hip, knee, (0.088, 0.088), (0.072, 0.072), 4, b_u, "primary")
            c.add_wedge((knee[0] + 0.068, knee[1], knee[2]), (0.054, 0.086, 0.105), b_l, "bone_horn")
            c.add_prism_seg(knee, ank, (0.074, 0.074), (0.056, 0.056), 4, b_l, "primary")
            c.add_box((ank[0] + 0.038, ank[1], 0.050), (0.175, 0.094, 0.100), b_l, "primary")
            c.add_wedge((ank[0] + 0.148, ank[1], 0.040), (0.075, 0.088, 0.080), b_l, "bone_horn")
        else:
            raise ValueError(f"Unknown armour set: {set_id}")


# ---------------------------------------------------------------------------
# Public API
# ---------------------------------------------------------------------------

def build_armour_piece(set_id: str, slot: str) -> list[dict[str, Any]]:
    """Build one armour piece in canonical wear coordinates.

    Returns a list of part dicts: `{"bone": str, "zone": str, "bm": bmesh.types.BMesh}`.
    Caller is responsible for freeing each `bm` after reading it.
    """
    if set_id not in ACTIVE_SETS:
        raise ValueError(f"Unknown active armour set '{set_id}'")
    c = AngularPartCollector()
    if slot == "head":
        _build_head(c, set_id)
    elif slot == "body":
        _build_body(c, set_id)
    elif slot == "arms":
        _build_arms(c, set_id)
    elif slot == "legs":
        _build_legs(c, set_id)
    else:
        raise ValueError(f"Unknown armour slot '{slot}'")
    return c.parts


def build_doppelganger_core() -> list[dict[str, Any]]:
    """Build the strictly-angular mirrored shadow-mannequin core & mirror-shard blade.

    Fits cleanly inside any combination of `head + body + arms + legs` armour pieces.
    """
    c = AngularPartCollector()

    # Faceted coffin-prism torso core (nested inside body armour)
    c.add_loft(
        [
            (0.92, 0.095, 0.130, 0.0, 0.0),
            (1.18, 0.100, 0.142, 0.0, 0.0),
            (1.42, 0.110, 0.160, 0.0, 0.0),
            (1.50, 0.068, 0.075, 0.0, 0.0),
        ],
        sides=6,
        bone="torso",
        zone="primary",
    )

    # Angular neck & chisel-face mirror mask (gleams through visors & hoods!)
    c.add_prism_seg((0.0, 0.0, 1.48), (0.0, 0.0, 1.56), (0.052, 0.052), (0.050, 0.050), 4, "head", "primary")
    c.add_loft(
        [
            (1.54, 0.068, 0.058, 0.015, 0.0),
            (1.64, 0.096, 0.082, 0.024, 0.0),
            (1.73, 0.088, 0.078, 0.012, 0.0),
            (1.78, 0.042, 0.042, 0.0, 0.0),
        ],
        sides=6,
        bone="head",
        zone="bone_horn",
    )
    # Recessed glowing mirror-slit eyes on the chisel mask
    for s in (-1.0, 1.0):
        c.add_box((0.098, s * 0.032, 1.655), (0.016, 0.026, 0.014), "head", "weak_accent")

    # Slender 4-sided shadow-mannequin arm & leg core prisms
    for s, suf in ((1.0, "l"), (-1.0, "r")):
        b_u = f"arm_u_{suf}"
        b_f = f"arm_f_{suf}"
        wr = WRIST_L if s > 0 else WRIST_R
        c.add_prism_seg(JOINTS[b_u], JOINTS[b_f], (0.044, 0.044), (0.038, 0.038), 4, b_u, "primary")
        c.add_prism_seg(JOINTS[b_f], wr, (0.038, 0.038), (0.032, 0.032), 4, b_f, "primary")

        l_u = f"leg_u_{suf}"
        l_l = f"leg_l_{suf}"
        ank = ANKLE_L if s > 0 else ANKLE_R
        c.add_prism_seg(JOINTS[l_u], JOINTS[l_l], (0.056, 0.056), (0.046, 0.046), 4, l_u, "primary")
        c.add_prism_seg(JOINTS[l_l], ank, (0.046, 0.046), (0.038, 0.038), 4, l_l, "primary")

    # Angular mirror-shard blade in right hand (for dramatic tell_strike slash!)
    c.add_box((HAND_R[0] + 0.05, HAND_R[1], HAND_R[2]), (0.14, 0.026, 0.028), "arm_f_r", "secondary")
    c.add_box((HAND_R[0] + 0.12, HAND_R[1], HAND_R[2]), (0.024, 0.034, 0.120), "arm_f_r", "bone_horn")
    c.add_pyramid(
        (HAND_R[0] + 0.13, HAND_R[1], HAND_R[2]),
        (HAND_R[0] + 0.78, HAND_R[1], HAND_R[2] + 0.08),
        0.016,
        0.046,
        4,
        "arm_f_r",
        "weak_accent",
    )

    return c.parts
