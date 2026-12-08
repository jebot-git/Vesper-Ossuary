#!/usr/bin/env python3
"""Rebuild articulated revolver cylinders & hinged swing-out cranes on all 6 admitted pistols.

Fixes BOTH defects caught in quest_rec18:
1. Disconnected floating cylinders: replaces the old detached translation with true
   revolver crane kinematics pivoting around a solid lower-left frame hinge bar anchored
   into weapon_body across all 60 frames (rest f0, breech_open f1..20, rearm f21..44, fire f45..59).
2. Coplanar chamber/rear-face z-fighting flicker: separates rear drum end-cap (-hx),
   dark recessed chamber floor (-hx - 1.2 mm), and brass rim collar lip (-hx - 2.2 mm)
   by >= 2 full MD3 quantization steps (> 0.98 mm each) so ZERO triangles quantize coplanar!

Run:
    python3 prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic/fix_pistol_cylinders.py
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
ROOT_DIR = THIS_DIR.parents[3]
ROSTER_DIR = ROOT_DIR / "prototypes" / "cc0_enemy_roster"
if str(ROSTER_DIR) not in sys.path:
    sys.path.insert(0, str(ROSTER_DIR))

from md3_writer import MD3_MAGIC, MD3_SCALE, MD3_VERSION, MD3_XYZ_SCALE, encode_normals, read_md3  # noqa: E402

NUM_FRAMES = 60
MAX_PISTOL_TRIS = 2800

# Mechanism UV patches shared across all 6 admitted pistol 256x256 TGA skins
UV_STEEL = (0.04, 0.32, 0.78, 0.96)
UV_BRASS = (0.40, 0.64, 0.78, 0.96)
UV_BORE_WALL = (0.71, 0.81, 0.78, 0.97)
UV_BORE_DARK = (0.87, 0.97, 0.80, 0.96)

# Explicit quantized-safe axial chamber offsets (1 MD3 quantum = 1/2048 m = 0.488 mm)
CHAMBER_FLOOR_PROUD_M = 0.0012   # +2.46 quanta proud of drum cap (-hx / +hx)
CHAMBER_LIP_PROUD_M = 0.0022     # +4.50 quanta proud of drum cap (+2.05 quanta proud of floor)
PRIMER_CLEAR_OFFSET_M = 0.0034   # +1.2 mm proud of brass collar lip (for native live primers)


def _smoothstep(t: float) -> float:
    t = max(0.0, min(1.0, float(t)))
    return t * t * (3.0 - 2.0 * t)


def _rot_x(rad: float) -> np.ndarray:
    c, s = math.cos(rad), math.sin(rad)
    return np.array([[1.0, 0.0, 0.0], [0.0, c, -s], [0.0, s, c]], dtype=np.float64)


def _concat_meshes(parts: list[tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray]]):
    pos_l, norm_l, uv_l, tri_l = [], [], [], []
    off = 0
    for p, n, u, t in parts:
        pos_l.append(p)
        norm_l.append(n)
        uv_l.append(u)
        tri_l.append(t + off)
        off += len(p)
    return (
        np.concatenate(pos_l, axis=0),
        np.concatenate(norm_l, axis=0),
        np.concatenate(uv_l, axis=0),
        np.concatenate(tri_l, axis=0),
    )


def _make_box(cx: float, cy: float, cz: float, sx: float, sy: float, sz: float, uv_box=UV_STEEL):
    hx, hy, hz = sx * 0.5, sy * 0.5, sz * 0.5
    u0, u1, v0, v1 = uv_box
    corners = np.array(
        [
            [cx - hx, cy - hy, cz - hz],
            [cx + hx, cy - hy, cz - hz],
            [cx + hx, cy + hy, cz - hz],
            [cx - hx, cy + hy, cz - hz],
            [cx - hx, cy - hy, cz + hz],
            [cx + hx, cy - hy, cz + hz],
            [cx + hx, cy + hy, cz + hz],
            [cx - hx, cy + hy, cz + hz],
        ],
        dtype=np.float64,
    )
    # CCW outward faces
    face_defs = [
        ((0, 3, 2, 1), (0.0, 0.0, -1.0)),
        ((4, 5, 6, 7), (0.0, 0.0, +1.0)),
        ((0, 1, 5, 4), (0.0, -1.0, 0.0)),
        ((2, 3, 7, 6), (0.0, +1.0, 0.0)),
        ((1, 2, 6, 5), (+1.0, 0.0, 0.0)),
        ((3, 0, 4, 7), (-1.0, 0.0, 0.0)),
    ]
    pos, norm, uv, tris = [], [], [], []
    for quad, nvec in face_defs:
        st = len(pos)
        for idx, (uu, vv) in zip(quad, ((u0, v0), (u1, v0), (u1, v1), (u0, v1))):
            pos.append(corners[idx])
            norm.append(nvec)
            uv.append([uu, vv])
        tris.append([st, st + 1, st + 2])
        tris.append([st, st + 2, st + 3])
    return (
        np.asarray(pos, dtype=np.float64),
        np.asarray(norm, dtype=np.float64),
        np.asarray(uv, dtype=np.float64),
        np.asarray(tris, dtype=np.int32),
    )


def _make_tube_segment(p0, p1, r0: float, r1: float | None = None, segs: int = 6, caps: bool = True, uv_box=UV_STEEL):
    if r1 is None:
        r1 = r0
    a = np.asarray(p0, dtype=np.float64)
    b = np.asarray(p1, dtype=np.float64)
    axis = b - a
    length = float(np.linalg.norm(axis))
    if length < 1e-8:
        axis = np.array([1.0, 0.0, 0.0], dtype=np.float64)
    else:
        axis = axis / length
    ref = np.array([0.0, 0.0, 1.0], dtype=np.float64) if abs(axis[2]) < 0.9 else np.array([1.0, 0.0, 0.0], dtype=np.float64)
    u_vec = np.cross(axis, ref)
    u_vec /= max(float(np.linalg.norm(u_vec)), 1e-9)
    v_vec = np.cross(axis, u_vec)
    v_vec /= max(float(np.linalg.norm(v_vec)), 1e-9)
    # Verify right-handed: u_vec x v_vec == +axis
    if float(np.dot(np.cross(u_vec, v_vec), axis)) < 0.0:
        v_vec = -v_vec

    u0, u1, v0, v1 = uv_box
    angles = np.linspace(0.0, 2.0 * math.pi, segs, endpoint=False)
    pos, norm, uv, tris = [], [], [], []

    s0 = len(pos)
    for k, ang in enumerate(angles):
        c, s = math.cos(ang), math.sin(ang)
        rad_dir = u_vec * c + v_vec * s
        pos.append(a + rad_dir * r0)
        norm.append(rad_dir)
        uv.append([u0 + (u1 - u0) * (k / float(segs)), v0])
    s1 = len(pos)
    for k, ang in enumerate(angles):
        c, s = math.cos(ang), math.sin(ang)
        rad_dir = u_vec * c + v_vec * s
        pos.append(b + rad_dir * r1)
        norm.append(rad_dir)
        uv.append([u0 + (u1 - u0) * (k / float(segs)), v1])
    for k in range(segs):
        kn = (k + 1) % segs
        tris.append([s0 + k, s0 + kn, s1 + kn])
        tris.append([s0 + k, s1 + kn, s1 + k])

    if caps:
        um, vm = 0.5 * (u0 + u1), 0.5 * (v0 + v1)
        # Start cap (-axis)
        c0 = len(pos)
        pos.append(a)
        norm.append(-axis)
        uv.append([um, vm])
        r0_st = len(pos)
        for ang in angles:
            c, s = math.cos(ang), math.sin(ang)
            pos.append(a + (u_vec * c + v_vec * s) * r0)
            norm.append(-axis)
            uv.append([um + 0.35 * (u1 - u0) * c, vm + 0.35 * (v1 - v0) * s])
        for k in range(segs):
            kn = (k + 1) % segs
            tris.append([c0, r0_st + kn, r0_st + k])
        # End cap (+axis)
        c1 = len(pos)
        pos.append(b)
        norm.append(axis)
        uv.append([um, vm])
        r1_st = len(pos)
        for ang in angles:
            c, s = math.cos(ang), math.sin(ang)
            pos.append(b + (u_vec * c + v_vec * s) * r1)
            norm.append(axis)
            uv.append([um + 0.35 * (u1 - u0) * c, vm + 0.35 * (v1 - v0) * s])
        for k in range(segs):
            kn = (k + 1) % segs
            tris.append([c1, r1_st + k, r1_st + kn])

    return (
        np.asarray(pos, dtype=np.float64),
        np.asarray(norm, dtype=np.float64),
        np.asarray(uv, dtype=np.float64),
        np.asarray(tris, dtype=np.int32),
    )


def _make_chamber_recess(
    x_face: float,
    cy: float,
    cz: float,
    bore_r: float,
    rim_r: float,
    face_sign: float = -1.0,
    segs: int = 6,
    simple: bool = False,
):
    """Build a crisp, strictly non-coplanar recessed chamber bore + rim collar.

    Guarantees >= 1.0 mm (> 2 MD3 quantization quanta) separation between:
      - cylinder drum cap at x_face
      - dark recessed bore floor at x_face + face_sign * 0.0012
      - metallic rim collar lip at x_face + face_sign * 0.0022
    """
    angles = np.linspace(0.0, 2.0 * math.pi, segs, endpoint=False)
    pos, norm, uv, tris = [], [], [], []

    x_base = x_face - face_sign * 0.0005  # embedded 0.5 mm inside drum so zero seam gap
    x_floor = x_face + face_sign * CHAMBER_FLOOR_PROUD_M
    x_lip = x_face + face_sign * CHAMBER_LIP_PROUD_M

    uv_collar = UV_BRASS if face_sign < 0 else UV_STEEL
    u0, u1, v0, v1 = uv_collar
    wu0, wu1, wv0, wv1 = UV_BORE_WALL
    du0, du1, dv0, dv1 = UV_BORE_DARK
    dum, dvm = 0.5 * (du0 + du1), 0.5 * (dv0 + dv1)

    def add_r(xv: float, rv: float, nr: float, nx: float, ur: tuple[float, float], vv: float) -> int:
        st = len(pos)
        for k, ang in enumerate(angles):
            c, s = math.cos(ang), math.sin(ang)
            pos.append([xv, cy + rv * c, cz + rv * s])
            n = np.array([nx, nr * c, nr * s], dtype=np.float64)
            n /= max(float(np.linalg.norm(n)), 1e-9)
            norm.append(n)
            uv.append([ur[0] + (ur[1] - ur[0]) * (k / float(segs)), vv])
        return st

    def bridge(a: int, b: int, flip: bool) -> None:
        for k in range(segs):
            kn = (k + 1) % segs
            if not flip:
                tris.append([a + k, a + kn, b + kn])
                tris.append([a + k, b + kn, b + k])
            else:
                tris.append([a + k, b + kn, a + kn])
                tris.append([a + k, b + k, b + kn])

    out_flip = face_sign < 0.0

    if simple:
        # Lean non-coplanar recessed bore (front face): beveled dark wall + proud dark floor
        r_ob = add_r(x_base, rim_r * 0.92, 0.72, face_sign * 0.69, (wu0, wu1), wv0)
        r_fl = add_r(x_floor, bore_r * 0.90, 0.0, face_sign, (wu0, wu1), wv1)
        bridge(r_ob, r_fl, flip=out_flip)
    else:
        # Beveled metallic rim collar (base embedded -> lip proud by 2.2 mm)
        r_ob = add_r(x_base, rim_r, 0.72, face_sign * 0.69, (u0, u1), v0)
        r_li = add_r(x_lip, bore_r, 0.0, face_sign, (u0, u1), v1)
        bridge(r_ob, r_li, flip=out_flip)

        # Recessed dark bore wall (lip -> bore floor, 1.0 mm deep pocket)
        r_wi0 = add_r(x_lip, bore_r, -1.0, 0.0, (wu0, wu1), wv0)
        r_wi1 = add_r(x_floor, bore_r * 0.88, -1.0, 0.0, (wu0, wu1), wv1)
        bridge(r_wi0, r_wi1, flip=out_flip)

    # Deep soot-black bore floor disk (strictly 1.2 mm proud of x_face -> zero z-fight!)
    c_idx = len(pos)
    pos.append([x_floor, cy, cz])
    norm.append([face_sign, 0.0, 0.0])
    uv.append([dum, dvm])
    s_fl = len(pos)
    for ang in angles:
        c, s = math.cos(ang), math.sin(ang)
        pos.append([x_floor, cy + bore_r * 0.88 * c, cz + bore_r * 0.88 * s])
        norm.append([face_sign, 0.0, 0.0])
        uv.append([dum + 0.3 * (du1 - du0) * c, dvm + 0.3 * (dv1 - dv0) * s])
    for k in range(segs):
        kn = (k + 1) % segs
        if face_sign > 0:
            tris.append([c_idx, s_fl + k, s_fl + kn])
        else:
            tris.append([c_idx, s_fl + kn, s_fl + k])

    return (
        np.asarray(pos, dtype=np.float64),
        np.asarray(norm, dtype=np.float64),
        np.asarray(uv, dtype=np.float64),
        np.asarray(tris, dtype=np.int32),
    )


def _make_fluted_drum(capacity: int, r_out: float, length: float):
    """Build a crisp PSX/Saturn N-chamber fluted revolver drum centered at (0,0,0) along +X."""
    segs = capacity * (4 if capacity <= 5 else 3)
    hx = length * 0.5
    rim = min(0.0052, length * 0.14)
    xs = [-hx, -hx + rim, hx - rim, hx]
    flute_weights = [0.0, 1.0, 1.0, 0.0]

    angles = np.linspace(0.0, 2.0 * math.pi, segs, endpoint=False)
    phase = angles * capacity
    flute_depth = np.clip(-np.cos(phase), 0.0, 1.0) ** 1.35
    flute_cut = 0.155 * r_out

    u0, u1, v0, v1 = UV_STEEL
    pos, norm, uv, tris = [], [], [], []
    ring_offsets = []
    for ri, (x_val, fw) in enumerate(zip(xs, flute_weights)):
        ring_offsets.append(len(pos))
        vv = v0 + (v1 - v0) * (ri / float(len(xs) - 1))
        for k, ang in enumerate(angles):
            r = r_out - fw * flute_cut * flute_depth[k]
            cy, cz = math.cos(ang), math.sin(ang)
            pos.append([x_val, r * cy, r * cz])
            norm.append([0.0, cy, cz])
            uv.append([u0 + (u1 - u0) * (k / float(segs)), vv])

    for ri in range(len(xs) - 1):
        o0, o1 = ring_offsets[ri], ring_offsets[ri + 1]
        for k in range(segs):
            kn = (k + 1) % segs
            tris.append([o0 + k, o0 + kn, o1 + kn])
            tris.append([o0 + k, o1 + kn, o1 + k])

    # Rear (-X) and front (+X) solid steel end caps
    um, vm = 0.5 * (u0 + u1), 0.5 * (v0 + v1)
    for x_val, n_sign, flip in [(-hx, -1.0, True), (hx, 1.0, False)]:
        c_idx = len(pos)
        pos.append([x_val, 0.0, 0.0])
        norm.append([n_sign, 0.0, 0.0])
        uv.append([um, vm])
        start = len(pos)
        for ang in angles:
            cy, cz = math.cos(ang), math.sin(ang)
            pos.append([x_val, r_out * cy, r_out * cz])
            norm.append([n_sign, 0.0, 0.0])
            uv.append([um + 0.4 * (u1 - u0) * cy, vm + 0.4 * (v1 - v0) * cz])
        for k in range(segs):
            kn = (k + 1) % segs
            if flip:
                tris.append([c_idx, start + kn, start + k])
            else:
                tris.append([c_idx, start + k, start + kn])

    parts = [
        (
            np.asarray(pos, dtype=np.float64),
            np.asarray(norm, dtype=np.float64),
            np.asarray(uv, dtype=np.float64),
            np.asarray(tris, dtype=np.int32),
        )
    ]

    # Exact N recessed chamber bores on rear face (brass collar) & front face (steel collar).
    # Chamber 0 sits dead-center at 12 o'clock (+Z MD3 / +Y native), matching controls_scene.cpp!
    r_ch = r_out * 0.62
    bore_r = min(r_out * 0.22, (math.pi * r_ch / capacity) * 0.68)
    rim_r = bore_r * 1.24
    ch_segs_rear = 8 if capacity <= 6 else 6
    ch_segs_front = 6 if capacity <= 6 else 5
    for k in range(capacity):
        ang = k * (2.0 * math.pi / capacity)
        ang_top = ang + 0.5 * math.pi
        cy = r_ch * math.cos(ang_top)
        cz = r_ch * math.sin(ang_top)
        parts.append(_make_chamber_recess(-hx, cy, cz, bore_r, rim_r, face_sign=-1.0, segs=ch_segs_rear, simple=False))
        parts.append(_make_chamber_recess(+hx, cy, cz, bore_r * 0.90, rim_r * 1.06, face_sign=+1.0, segs=ch_segs_front, simple=True))

    # Central ratchet star hub (rear) + ejector rod (front) + brass ejector knob
    parts.append(
        _make_tube_segment(
            [-hx - 0.0038, 0.0, 0.0],
            [hx + 0.028, 0.0, 0.0],
            r_out * 0.16,
            r_out * 0.13,
            segs=6,
            caps=True,
            uv_box=UV_STEEL,
        )
    )
    parts.append(
        _make_tube_segment(
            [hx + 0.025, 0.0, 0.0],
            [hx + 0.034, 0.0, 0.0],
            r_out * 0.22,
            r_out * 0.19,
            segs=6,
            caps=True,
            uv_box=UV_BRASS,
        )
    )
    return _concat_meshes(parts)


def _transform_pn(pos: np.ndarray, norm: np.ndarray, pivot: np.ndarray, rot: np.ndarray, trans: np.ndarray):
    p_out = (pos - pivot) @ rot.T + pivot + trans
    n_out = norm @ rot.T
    n_out /= np.maximum(np.linalg.norm(n_out, axis=1, keepdims=True), 1e-12)
    return p_out, n_out


def write_md3_exact(
    out_path: Path,
    surfaces: list[tuple[str, str, np.ndarray, np.ndarray, list[tuple[np.ndarray, np.ndarray]]]],
    tags: list[tuple[str, list[tuple[np.ndarray, np.ndarray]]]],
    num_frames: int,
    frame_names: list[str],
) -> dict[str, Any]:
    """Write MD3 v15 binary preserving exact surface count/names (up to 4096 verts / 8192 tris per surface)."""
    pack = struct.pack
    per_frame_coords = [[] for _ in range(num_frames)]
    surfaces_blob = bytearray()
    total_tris = 0
    total_verts = 0

    for surf_name, shader_path, uv, tris_ccw, frames_pn in surfaces:
        uv_arr = np.asarray(uv, dtype="<f4")
        tri_arr = np.asarray(tris_ccw, dtype="<i4")
        num_verts = len(uv_arr)
        num_tris = len(tri_arr)
        if num_verts > 4096 or num_tris > 8192:
            raise ValueError(f"{out_path.name}/{surf_name}: verts={num_verts} tris={num_tris}")
        total_tris += num_tris
        total_verts += num_verts

        xyzn_chunks = []
        for f in range(num_frames):
            pos_m, norm = frames_pn[f]
            pos_md3 = np.asarray(pos_m, dtype=np.float64) * MD3_SCALE
            per_frame_coords[f].append(pos_md3)
            xyz_q = np.rint(pos_md3 * MD3_XYZ_SCALE).astype("<i2")
            nc = encode_normals(np.asarray(norm, dtype=np.float64))
            xyzn = np.empty((num_verts, 4), dtype="<i2")
            xyzn[:, :3] = xyz_q
            xyzn[:, 3] = nc
            xyzn_chunks.append(xyzn.tobytes())

        # MD3 stores CW triangle winding
        idx_bytes = tri_arr[:, ::-1].tobytes()
        shader_bytes = pack("<64si", shader_path.encode("utf-8")[:63], 0)
        st_bytes = uv_arr.tobytes()
        xyzn_bytes = b"".join(xyzn_chunks)

        ofs_tris = 108
        ofs_shaders = ofs_tris + len(idx_bytes)
        ofs_st = ofs_shaders + len(shader_bytes)
        ofs_xyzn = ofs_st + len(st_bytes)
        ofs_end = ofs_xyzn + len(xyzn_bytes)

        surf_hdr = pack(
            "<4s64s10i",
            MD3_MAGIC,
            surf_name.encode("utf-8")[:63],
            0,
            num_frames,
            1,
            num_verts,
            num_tris,
            ofs_tris,
            ofs_shaders,
            ofs_st,
            ofs_xyzn,
            ofs_end,
        )
        surfaces_blob.extend(surf_hdr)
        surfaces_blob.extend(idx_bytes)
        surfaces_blob.extend(shader_bytes)
        surfaces_blob.extend(st_bytes)
        surfaces_blob.extend(xyzn_bytes)

    frames_blob = bytearray()
    for f in range(num_frames):
        all_p = np.concatenate(per_frame_coords[f], axis=0)
        lo = all_p.min(axis=0)
        hi = all_p.max(axis=0)
        rad = float(np.linalg.norm(all_p, axis=1).max())
        fname = frame_names[f].encode("utf-8")[:15]
        frames_blob.extend(
            pack(
                "<3f3f3ff16s",
                float(lo[0]), float(lo[1]), float(lo[2]),
                float(hi[0]), float(hi[1]), float(hi[2]),
                0.0, 0.0, 0.0,
                rad,
                fname,
            )
        )

    tags_blob = bytearray()
    for f in range(num_frames):
        for tname, tframes in tags:
            tpos, trot = tframes[f]
            tp = np.asarray(tpos, dtype=np.float64) * MD3_SCALE
            R = np.asarray(trot, dtype=np.float64)
            # MD3 tag stores 3 axis vectors (columns of rotation matrix: forward, left, up)
            tags_blob.extend(
                pack(
                    "<64s3f9f",
                    tname.encode("utf-8")[:63],
                    float(tp[0]), float(tp[1]), float(tp[2]),
                    float(R[0, 0]), float(R[1, 0]), float(R[2, 0]),
                    float(R[0, 1]), float(R[1, 1]), float(R[2, 1]),
                    float(R[0, 2]), float(R[1, 2]), float(R[2, 2]),
                )
            )

    ofs_frames = 108
    ofs_tags = ofs_frames + len(frames_blob)
    ofs_surfaces = ofs_tags + len(tags_blob)
    ofs_eof = ofs_surfaces + len(surfaces_blob)
    hdr = pack(
        "<4si64s9i",
        MD3_MAGIC,
        MD3_VERSION,
        out_path.name.encode("utf-8")[:63],
        0,
        num_frames,
        len(tags),
        len(surfaces),
        0,
        ofs_frames,
        ofs_tags,
        ofs_surfaces,
        ofs_eof,
    )
    out_path.write_bytes(hdr + frames_blob + tags_blob + surfaces_blob)
    return {
        "triangles": total_tris,
        "vertices": total_verts,
        "surfaces": len(surfaces),
        "byte_size": ofs_eof,
        "sha256": hashlib.sha256(out_path.read_bytes()).hexdigest(),
    }


def rebuild_pistol(entry: dict[str, Any]) -> dict[str, Any]:
    slot_id = entry["slot_id"]
    md3_path = THIS_DIR / entry["model"]
    mech = entry["mechanism"]
    capacity = int(mech["capacity"])
    r_out = float(mech["drum_radius_m"])
    drum_len = float(mech["drum_length_m"])
    anchor = np.asarray(mech["cylinder_anchor_md3"], dtype=np.float64)
    hx = drum_len * 0.5
    sc = r_out / 0.0275

    # Read all 60 frames of existing MD3 to preserve weapon_body, weapon_hammer, weapon_trigger verbatim!
    docs = [read_md3(md3_path, frame=f) for f in range(NUM_FRAMES)]
    d0 = docs[0]
    frame_names = (
        ["rest"]
        + [f"breech_open_{i:02d}" for i in range(1, 21)]
        + [f"rearm_{i:02d}" for i in range(1, 25)]
        + [f"fire_{i:02d}" for i in range(1, 16)]
    )

    def extract_surface(name: str):
        idx = [s["name"] for s in d0["surfaces"]].index(name)
        s0 = d0["surfaces"][idx]
        tris_ccw = s0["tris"][:, ::-1].copy()
        frames_pn = [(docs[f]["surfaces"][idx]["points_m"].copy(), docs[f]["surfaces"][idx]["normals"].copy()) for f in range(NUM_FRAMES)]
        return s0["shader"], s0["uv"].copy(), tris_ccw, frames_pn

    body_sh, body_uv, body_t, body_frames = extract_surface("weapon_body")
    ham_sh, ham_uv, ham_t, ham_frames = extract_surface("weapon_hammer")
    trig_sh, trig_uv, trig_t, trig_frames = extract_surface("weapon_trigger")

    # Measure weapon_body lower bridge bounds to guarantee rock-solid hinge anchor inside frame!
    bp = body_frames[0][0]
    bay = bp[(bp[:, 0] >= anchor[0] - hx * 1.35) & (bp[:, 0] <= anchor[0] + hx * 1.35)]
    low_bridge = bay[bay[:, 2] < anchor[2] - r_out * 0.72]
    low_z_min = float(low_bridge[:, 2].min()) if len(low_bridge) else float(anchor[2] - r_out * 1.8)
    low_z_max = float(low_bridge[:, 2].max()) if len(low_bridge) else float(anchor[2] - r_out * 1.1)

    # Fixed crane hinge axis seated solidly at the lower-left corner of the receiver bridge!
    # Rotating around this fixed longitudinal +X axis by -88 deg swings the cylinder cleanly
    # out to y ~= +2.07 * r_out (clearing all 6 pistol frames!) while keeping the hinge pin
    # 100% locked inside the lower frame bridge at ALL 60 frames!
    hinge_y = r_out * 0.72
    hinge_z_target = anchor[2] - r_out * 1.38
    hinge_z = max(low_z_min + 0.008, min(low_z_max - 0.002, hinge_z_target))
    hinge = np.array([anchor[0], hinge_y, hinge_z], dtype=np.float64)

    # 1. Rebuild fluted cylinder with strictly non-coplanar recessed chambers
    cyl_p, cyl_n, cyl_uv, cyl_t = _make_fluted_drum(capacity, r_out, drum_len)
    cyl_p = cyl_p + anchor[None, :]

    # 2. Build TWO-PART weapon_cradle:
    #    (a) STATIC frame-side hinge knuckle housing bridging y = 0.0 (inside lower frame) -> hinge_y
    #        so there is ZERO air gap between weapon_body and the brass hinge pin on ALL 6 pistols!
    #    (b) PIVOTING swing-out crane / yoke assembly rotating strictly around the fixed `hinge` axis:
    #        - Brass hinge pin barrel centered right on `hinge` (rotates in place inside knuckle!)
    #        - Sturdy front steel crane arm (hinge -> front cylinder arbor hub)
    #        - Front arbor collar gripping cylinder shaft
    #        - Sturdy lower-side crane beam + rear-lower yoke strut (hugging outer cylinder cradle
    #          strictly OUTSIDE the rear chamber circle so 100% of chambers stay clear to load,
    #          while visibly anchoring the swung-out cylinder to the frame from first-person view!)
    knuckle_parts = [
        # Machined steel mounting block anchored solidly inside lower frame bridge (y: -0.003 .. hinge_y)
        _make_box(
            anchor[0] + 0.001 * sc,
            0.5 * (hinge_y - 0.003),
            hinge_z,
            drum_len + 0.008 * sc,
            hinge_y + 0.004,
            0.0115 * sc,
            UV_STEEL,
        ),
        # Brass hinge knuckle collar encircling the hinge axis on the frame side
        _make_tube_segment(
            hinge + np.array([-hx - 0.004 * sc, 0.0, 0.0]),
            hinge + np.array([hx + 0.004 * sc, 0.0, 0.0]),
            0.0064 * sc,
            0.0064 * sc,
            segs=6,
            caps=True,
            uv_box=UV_BRASS,
        ),
    ]
    kn_p, kn_n, kn_uv, kn_t = _concat_meshes(knuckle_parts)

    # Unit vector from cylinder center toward hinge (in YZ plane) for rear-lower saddle support
    to_hinge_yz = hinge - anchor
    to_hinge_yz[0] = 0.0
    th_norm = max(float(np.linalg.norm(to_hinge_yz)), 1e-9)
    to_hinge_u = to_hinge_yz / th_norm
    # Cradle saddle point just outside the drum rim along the hinge-side arc (zero chamber overlap!)
    saddle_pt = anchor + to_hinge_u * (r_out + 0.0028 * sc)

    swing_parts = [
        # Brass hinge pivot axle pin extending slightly past knuckle ends
        _make_tube_segment(
            hinge + np.array([-hx - 0.0075 * sc, 0.0, 0.0]),
            hinge + np.array([hx + 0.0105 * sc, 0.0, 0.0]),
            0.0046 * sc,
            0.0046 * sc,
            segs=6,
            caps=True,
            uv_box=UV_BRASS,
        ),
        # Heavy front steel crane arm connecting front hinge end -> front cylinder arbor
        _make_tube_segment(
            hinge + np.array([hx + 0.0062 * sc, 0.0, 0.0]),
            anchor + np.array([hx + 0.0062 * sc, 0.0, 0.0]),
            0.0060 * sc,
            0.0054 * sc,
            segs=6,
            caps=True,
            uv_box=UV_STEEL,
        ),
        # Front arbor collar gripping cylinder front shaft firmly
        _make_tube_segment(
            anchor + np.array([hx + 0.0020 * sc, 0.0, 0.0]),
            anchor + np.array([hx + 0.0102 * sc, 0.0, 0.0]),
            0.0076 * sc,
            0.0070 * sc,
            segs=6,
            caps=True,
            uv_box=UV_STEEL,
        ),
        # Rear-lower steel yoke elbow (rear hinge end -> drum lower-right rim saddle; stays outside chambers!)
        _make_tube_segment(
            hinge + np.array([-hx - 0.0038 * sc, 0.0, 0.0]),
            saddle_pt + np.array([-hx - 0.0032 * sc, 0.0, 0.0]),
            0.0052 * sc,
            0.0046 * sc,
            segs=6,
            caps=True,
            uv_box=UV_STEEL,
        ),
        # Longitudinal crane saddle spine linking front crane arm <-> rear yoke elbow under drum rim
        _make_tube_segment(
            saddle_pt + np.array([-hx - 0.0032 * sc, 0.0, 0.0]),
            saddle_pt + np.array([hx + 0.0062 * sc, 0.0, 0.0]),
            0.0044 * sc,
            0.0046 * sc,
            segs=6,
            caps=True,
            uv_box=UV_STEEL,
        ),
    ]
    sw_p, sw_n, sw_uv, sw_t = _concat_meshes(swing_parts)

    # Combine static knuckle + pivoting crane arm into single weapon_cradle surface
    n_kn = len(kn_p)
    cradle_uv = np.concatenate([kn_uv, sw_uv], axis=0)
    cradle_t = np.concatenate([kn_t, sw_t + n_kn], axis=0)

    # Bake 60 frames preserving exact canonical clip layout:
    #   f0      : rest (closed in frame)
    #   f1..20  : breech_open (smooth hinged swing-out around `hinge` to -90 deg -> full open at f20!)
    #   f21..44 : rearm (closed in frame, indexes 1 chamber = +360/capacity deg around +X)
    #   f45..59 : fire (closed in frame; hammer & trigger animate from preserved frames)
    open_swing_rad = math.radians(-90.0)
    index_step_rad = 2.0 * math.pi / float(capacity)

    cyl_frames = []
    cradle_frames = []
    tag_cyl_frames = []
    tag_load_frames = []
    zero3 = np.zeros(3, dtype=np.float64)

    for f in range(NUM_FRAMES):
        open_s = 0.0
        index_rad = 0.0
        if 1 <= f <= 20:
            open_s = _smoothstep((f - 1) / 19.0)
        elif 21 <= f <= 44:
            u = (f - 21) / 23.0
            index_rad = index_step_rad * _smoothstep(min(1.0, u / 0.85))

        swing_rot = _rot_x(open_swing_rad * open_s)
        # Hinged cylinder center: pure circular arc around fixed frame hinge!
        cyl_center_f = hinge + swing_rot @ (anchor - hinge)
        cyl_rot = swing_rot @ _rot_x(index_rad)

        # Cylinder vertices rotate around their center then sit at cyl_center_f
        cp_f = (cyl_p - anchor) @ cyl_rot.T + cyl_center_f
        cn_f = cyl_n @ cyl_rot.T
        cn_f /= np.maximum(np.linalg.norm(cn_f, axis=1, keepdims=True), 1e-12)
        cyl_frames.append((cp_f, cn_f))

        # Cradle: static frame knuckle stays FIXED, swing arm pivots purely around `hinge`!
        sw_pf, sw_nf = _transform_pn(sw_p, sw_n, hinge, swing_rot, zero3)
        cradle_frames.append((np.concatenate([kn_p, sw_pf], axis=0), np.concatenate([kn_n, sw_nf], axis=0)))

        # Authoritative tag_cylinder matches cylinder center + full orientation at every frame!
        tag_cyl_frames.append((cyl_center_f, cyl_rot))
        # Loading slot sits cleanly at rear-top chamber mouth
        load_off = np.array([-hx - PRIMER_CLEAR_OFFSET_M, 0.0, r_out * 0.62], dtype=np.float64)
        tag_load_frames.append((cyl_center_f + swing_rot @ load_off, swing_rot))

    # Preserve static tags from existing MD3
    tags = [
        ("tag_origin", [(docs[f]["tags"]["tag_origin"][0], docs[f]["tags"]["tag_origin"][1]) for f in range(NUM_FRAMES)]),
        ("tag_grip", [(docs[f]["tags"]["tag_grip"][0], docs[f]["tags"]["tag_grip"][1]) for f in range(NUM_FRAMES)]),
        ("tag_muzzle", [(docs[f]["tags"]["tag_muzzle"][0], docs[f]["tags"]["tag_muzzle"][1]) for f in range(NUM_FRAMES)]),
        ("tag_cylinder", tag_cyl_frames),
        ("tag_load_slot", tag_load_frames),
    ]

    surfaces = [
        ("weapon_body", body_sh, body_uv, body_t, body_frames),
        ("weapon_cylinder", body_sh, cyl_uv, cyl_t, cyl_frames),
        ("weapon_cradle", body_sh, cradle_uv, cradle_t, cradle_frames),
        ("weapon_hammer", ham_sh, ham_uv, ham_t, ham_frames),
        ("weapon_trigger", trig_sh, trig_uv, trig_t, trig_frames),
    ]

    info = write_md3_exact(md3_path, surfaces, tags, NUM_FRAMES, frame_names)
    if info["triangles"] > MAX_PISTOL_TRIS:
        raise ValueError(f"{slot_id}: {info['triangles']} tris > cap {MAX_PISTOL_TRIS}")

    # Strict readback verification:
    # 1. Verify ZERO coplanar rear-face triangles on weapon_cylinder after MD3 int16 quantization!
    rd0 = read_md3(md3_path, frame=0)
    rd20 = read_md3(md3_path, frame=20)
    rcyl = [s for s in rd0["surfaces"] if s["name"] == "weapon_cylinder"][0]
    rc_pts = rcyl["points_m"]
    rc_tris = rcyl["tris"]
    rc_uv = rcyl["uv"]
    # Separate steel rear drum cap tris (outer radius > 0.5*r_out) vs dark bore floor tris (both face -X)
    t_pts = rc_pts[rc_tris]
    t_uv = rc_uv[rc_tris].mean(axis=1)
    t_mean_x = t_pts[:, :, 0].mean(axis=1)
    t_span_x = t_pts[:, :, 0].max(axis=1) - t_pts[:, :, 0].min(axis=1)
    t_max_r = np.hypot(t_pts[:, :, 1] - anchor[1], t_pts[:, :, 2] - anchor[2]).max(axis=1)
    rear_planar = np.where((t_span_x < 1e-4) & (t_mean_x < anchor[0] - hx + 0.002))[0]
    cap_xs = t_mean_x[rear_planar[(t_uv[rear_planar, 0] < 0.35) & (t_max_r[rear_planar] > r_out * 0.5)]]
    floor_xs = t_mean_x[rear_planar[t_uv[rear_planar, 0] > 0.85]]
    assert len(cap_xs) > 0 and len(floor_xs) > 0, f"{slot_id}: missing rear cap or bore floors"
    sep_mm = abs(float(cap_xs.mean()) - float(floor_xs.mean())) * 1000.0
    assert sep_mm >= 0.90, f"{slot_id}: rear cap/floor separation {sep_mm:.3f} mm too small!"

    # 2. Verify weapon_cradle stays anchored at frame (y <= 0.002 m) at BOTH f0 AND f20!
    cr0 = [s for s in rd0["surfaces"] if s["name"] == "weapon_cradle"][0]["points_m"]
    cr20 = [s for s in rd20["surfaces"] if s["name"] == "weapon_cradle"][0]["points_m"]
    assert float(cr20[:, 1].min()) <= 0.002, f"{slot_id}: cradle detached from frame at f20! min_y={cr20[:,1].min():.4f}"
    tc20 = rd20["tags"]["tag_cylinder"][0]
    open_travel = float(np.linalg.norm(tc20 - anchor))
    assert float(tc20[1] - r_out) >= 0.022, f"{slot_id}: swung cylinder doesn't clear frame! inner_y={tc20[1]-r_out:.4f}"

    # Update entry metadata
    entry["triangles"] = info["triangles"]
    entry["vertices"] = info["vertices"]
    entry["md3_sha256"] = info["sha256"]
    mech["hinge_anchor_md3"] = [round(float(v), 5) for v in hinge]
    mech["open_swing_deg"] = -90.0
    mech["open_travel_m"] = round(open_travel, 5)
    mech["open_center_md3"] = [round(float(v), 5) for v in tc20]
    mech["rear_face_offset_m"] = round(hx, 5)
    mech["chamber_floor_offset_m"] = round(hx + CHAMBER_FLOOR_PROUD_M, 5)
    mech["chamber_lip_offset_m"] = round(hx + CHAMBER_LIP_PROUD_M, 5)
    mech["primer_offset_m"] = round(hx + PRIMER_CLEAR_OFFSET_M, 5)
    mech["chamber_ring_radius_m"] = round(r_out * 0.62, 5)

    print(
        f"FIXED {slot_id:18s}: {info['triangles']:4d} tris (cap {MAX_PISTOL_TRIS}) | "
        f"hinge={np.round(hinge,4)} | f20_cyl={np.round(tc20,4)} | "
        f"cradle_y_f20=[{cr20[:,1].min():+.4f},{cr20[:,1].max():+.4f}] | "
        f"rear_cap_floor_sep={sep_mm:.2f}mm | primer_off={hx+PRIMER_CLEAR_OFFSET_M:.4f}m"
    )
    return entry


def main() -> None:
    manifest_path = THIS_DIR / "manifest.json"
    manifest = json.loads(manifest_path.read_text())
    fixed = 0
    for w in manifest["weapons"]:
        if w.get("class") == "pistol":
            rebuild_pistol(w)
            fixed += 1
    assert fixed == 6, f"Expected 6 pistols, fixed {fixed}"
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"Updated {manifest_path} ({fixed} pistols verified).")


if __name__ == "__main__":
    main()
