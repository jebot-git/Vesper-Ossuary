#!/usr/bin/env python3
"""Build all alternate PSX/Saturn MD3 pistols/revolvers from /home/blux/Downloads/protogun.

Run via Blender in background mode:
  TMPDIR="$PWD/build/.tmp" blender -b -Y --factory-startup --python-exit-code 1 \
      -P prototypes/protogun_weapons/build_pistols.py

Outputs (strictly under prototypes/protogun_weapons/):
  models/pistol_NN_<slug>.md3       (60 frames @ 15 fps, <= 2,800 tris, 5 tags)
  skins/pistol_NN_<slug>.tga        (256x256 uncompressed 32-bit RGB555 + 4x4 Bayer TGA)
  renders/pistol_NN_<slug>_views.png (4-panel render from exported MD3+TGA)
  meta_pistols.json                 (authoritative pistol manifest metadata)
"""

import hashlib
import json
import math
import os
import struct
import sys
import tempfile
import zlib
from pathlib import Path

import bpy
import bmesh
import numpy as np

REPO_ROOT = Path(__file__).resolve().parents[2]
SRC_DIR = Path("/home/blux/Downloads/protogun")
OUT_DIR = REPO_ROOT / "prototypes" / "protogun_weapons"
MODELS_DIR = OUT_DIR / "models"
SKINS_DIR = OUT_DIR / "skins"
RENDERS_DIR = OUT_DIR / "renders"

MD3_SCALE = 32.0  # 32 MD3 units == 1.0 metre
NUM_FRAMES = 60
FPS = 15
MAX_TRIS = 2800

# 4x4 Bayer ordered dithering threshold matrix normalized to [-0.5, +0.5]
BAYER_4X4 = (
    np.array(
        [
            [0, 8, 2, 10],
            [12, 4, 14, 6],
            [3, 11, 1, 9],
            [15, 7, 13, 5],
        ],
        dtype=np.float32,
    )
    / 16.0
    - 0.46875
)

# Final 6 pistols/revolvers from /home/blux/Downloads/protogun mapped 1-to-1 across
# the 6 game pistol balance slots & capacities {4, 5, 6, 8, 10, 12} (matching combat/balance.json &
# prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic/manifest.json).
PISTOL_SPECS = [
    {
        "code": "P01",
        "id": "pistol_01_revolver",
        "slug": "revolver",
        "label": "Relic Revolver",
        "source_file": "revolver.glb",
        "capacity": 6,
        "balance_slot_match": "baroness_glass",
        "orient": "pos_x",
        "target_length_m": 0.36,
        "pitch_deg": -0.8,
        "yaw_deg": 0.0,
        "grip_pre_xz": (0.048, 0.070),
        "cyl_pre_xz": (0.146, 0.148),
        "r_out": 0.0275,
        "drum_len": 0.054,
        "bore_r": 0.0085,
        "muzzle_z_pre": 0.1645,
        "bores": [
            {"name": "main", "y": 0.0000, "z_pre": 0.1645, "r_bore": 0.0085, "r_crown": 0.0120, "segs": 12, "rim_style": "brass"},
        ],
        "steel_rgb": (0.28, 0.29, 0.32),
        "brass_rgb": (0.64, 0.50, 0.28),
    },
    {
        "code": "P02",
        "id": "pistol_02_flintover",
        "slug": "flintover",
        "label": "Flintover Longarm",
        "source_file": "flintover.glb",
        "capacity": 5,
        "balance_slot_match": "pilgrims_compass",
        "orient": "pos_x",
        "target_length_m": 0.40,
        "pitch_deg": -1.2,
        "yaw_deg": 0.0,
        "grip_pre_xz": (0.055, 0.064),
        "cyl_pre_xz": (0.152, 0.134),
        "r_out": 0.0235,
        "drum_len": 0.046,
        "bore_r": 0.0080,
        "muzzle_z_pre": 0.1495,
        "bores": [
            {"name": "main", "y": 0.0000, "z_pre": 0.1495, "r_bore": 0.0080, "r_crown": 0.0114, "segs": 12, "rim_style": "brass"},
        ],
        "steel_rgb": (0.31, 0.30, 0.28),
        "brass_rgb": (0.68, 0.54, 0.32),
    },
    {
        "code": "P03",
        "id": "pistol_03_dredvolver",
        "slug": "dredvolver",
        "label": "Dredvolver",
        "source_file": "dredvolver.glb",
        "capacity": 4,
        "balance_slot_match": "condemned_visage",
        "orient": "neg_x",
        "target_length_m": 0.39,
        "pitch_deg": 0.4,
        "yaw_deg": 0.4,
        "grip_pre_xz": (0.076, 0.072),
        "cyl_pre_xz": (0.174, 0.140),
        "r_out": 0.0260,
        "drum_len": 0.050,
        "bore_r": 0.0102,
        "muzzle_z_pre": 0.1550,
        "bores": [
            {"name": "main", "y": -0.0005, "z_pre": 0.1550, "r_bore": 0.0102, "r_crown": 0.0142, "segs": 12, "rim_style": "brass"},
        ],
        "steel_rgb": (0.27, 0.30, 0.34),
        "brass_rgb": (0.66, 0.56, 0.36),
    },
    {
        "code": "P04",
        "id": "pistol_04_ivory",
        "slug": "ivory",
        "label": "Ivory Chimera",
        "source_file": "ivory.glb",
        "capacity": 8,
        "balance_slot_match": "sigil_fingers",
        "orient": "neg_x",
        "target_length_m": 0.34,
        "pitch_deg": -1.8,
        "yaw_deg": 0.0,
        "grip_pre_xz": (0.058, 0.074),
        "cyl_pre_xz": (0.148, 0.150),
        "r_out": 0.0280,
        "drum_len": 0.050,
        "bore_r": 0.0098,
        "muzzle_z_pre": 0.1616,
        "bores": [
            # Triple vertical barrel arrangement measured directly from ivory.glb front cross-section
            {"name": "top", "y": 0.0000, "z_pre": 0.1962, "r_bore": 0.0068, "r_crown": 0.0092, "segs": 10, "rim_style": "steel"},
            {"name": "center", "y": 0.0005, "z_pre": 0.1616, "r_bore": 0.0098, "r_crown": 0.0134, "segs": 12, "rim_style": "brass"},
            {"name": "bottom", "y": 0.0000, "z_pre": 0.1250, "r_bore": 0.0060, "r_crown": 0.0082, "segs": 10, "rim_style": "steel"},
        ],
        "steel_rgb": (0.34, 0.34, 0.36),
        "brass_rgb": (0.74, 0.62, 0.34),
    },
    {
        "code": "P05",
        "id": "pistol_05_skeletor",
        "slug": "skeletor",
        "label": "Skeletor",
        "source_file": "skeletor.glb",
        "capacity": 10,
        "balance_slot_match": "borrowed_minute",
        "orient": "pos_x",
        "target_length_m": 0.34,
        "pitch_deg": 6.8,
        "yaw_deg": -3.2,
        "grip_pre_xz": (0.058, 0.068),
        "cyl_pre_xz": (0.162, 0.132),
        "r_out": 0.0295,
        "drum_len": 0.050,
        "bore_r": 0.0072,
        "muzzle_z_pre": 0.1430,
        "bores": [
            # Over-under twin barrels measured directly from skeletor.glb front cross-section
            {"name": "upper", "y": -0.0012, "z_pre": 0.1598, "r_bore": 0.0072, "r_crown": 0.0098, "segs": 10, "rim_style": "steel"},
            {"name": "lower", "y": +0.0015, "z_pre": 0.1260, "r_bore": 0.0070, "r_crown": 0.0094, "segs": 10, "rim_style": "steel"},
        ],
        "steel_rgb": (0.26, 0.27, 0.25),
        "brass_rgb": (0.68, 0.58, 0.34),
    },
    {
        "code": "P06",
        "id": "pistol_06_rock",
        "slug": "rock",
        "label": "Ossuary Maul-Revolver",
        "source_file": "rock.glb",
        "capacity": 12,
        "balance_slot_match": "vesper_bellows",
        "orient": "neg_x",
        "target_length_m": 0.35,
        "pitch_deg": 0.2,
        "yaw_deg": -16.5,
        "grip_pre_xz": (0.055, 0.072),
        "cyl_pre_xz": (0.152, 0.166),
        "r_out": 0.0325,
        "drum_len": 0.054,
        "bore_r": 0.0062,
        "muzzle_z_pre": 0.1735,
        "bores": [
            # Hexagonal 6-barrel cluster measured directly from rock.glb front cross-section
            {"name": "mid_left", "y": +0.0238, "z_pre": 0.1735, "r_bore": 0.0062, "r_crown": 0.0085, "segs": 8, "rim_style": "steel", "lean": True},
            {"name": "top_left", "y": +0.0118, "z_pre": 0.1915, "r_bore": 0.0062, "r_crown": 0.0085, "segs": 8, "rim_style": "steel", "lean": True},
            {"name": "top_right", "y": -0.0118, "z_pre": 0.1915, "r_bore": 0.0062, "r_crown": 0.0085, "segs": 8, "rim_style": "steel", "lean": True},
            {"name": "mid_right", "y": -0.0238, "z_pre": 0.1735, "r_bore": 0.0062, "r_crown": 0.0085, "segs": 8, "rim_style": "steel", "lean": True},
            {"name": "bot_right", "y": -0.0118, "z_pre": 0.1555, "r_bore": 0.0062, "r_crown": 0.0085, "segs": 8, "rim_style": "steel", "lean": True},
            {"name": "bot_left", "y": +0.0118, "z_pre": 0.1555, "r_bore": 0.0062, "r_crown": 0.0085, "segs": 8, "rim_style": "steel", "lean": True},
        ],
        "steel_rgb": (0.42, 0.38, 0.33),
        "brass_rgb": (0.66, 0.54, 0.36),
    },
]

RETIRED_PISTOLS = [
    {
        "previous_id": "pistol_02_blunt",
        "label": "Blunt Snub-Cannon",
        "source_file": "blunt.glb",
        "reason": "Retired in final 6-pistol selection",
    },
    {
        "previous_id": "pistol_05_goldie",
        "label": "Gilded Ossuary",
        "source_file": "goldie.glb",
        "reason": "Retired in final 6-pistol selection",
    },
]

OMITTED_RIFLES = [
    {"source_file": "acidgun.glb", "reason": "Rifle/long gun omitted per user instruction"},
    {"source_file": "clockrifle.glb", "reason": "Rifle/long gun omitted per user instruction"},
]


# ---------------------------------------------------------------------------
# Tiny dependency-free 3x5 bitmap font for clean render annotations
# ---------------------------------------------------------------------------
GLYPHS = {
    "0": ["111", "101", "101", "101", "111"],
    "1": ["010", "110", "010", "010", "111"],
    "2": ["111", "001", "111", "100", "111"],
    "3": ["111", "001", "111", "001", "111"],
    "4": ["101", "101", "111", "001", "001"],
    "5": ["111", "100", "111", "001", "111"],
    "6": ["111", "100", "111", "101", "111"],
    "7": ["111", "001", "010", "010", "010"],
    "8": ["111", "101", "111", "101", "111"],
    "9": ["111", "101", "111", "001", "111"],
    "A": ["010", "101", "111", "101", "101"],
    "B": ["110", "101", "110", "101", "110"],
    "C": ["011", "100", "100", "100", "011"],
    "D": ["110", "101", "101", "101", "110"],
    "E": ["111", "100", "110", "100", "111"],
    "F": ["111", "100", "110", "100", "100"],
    "G": ["011", "100", "101", "101", "011"],
    "H": ["101", "101", "111", "101", "101"],
    "I": ["111", "010", "010", "010", "111"],
    "J": ["001", "001", "001", "101", "010"],
    "K": ["101", "101", "110", "101", "101"],
    "L": ["100", "100", "100", "100", "111"],
    "M": ["101", "111", "111", "101", "101"],
    "N": ["110", "101", "101", "101", "101"],
    "O": ["010", "101", "101", "101", "010"],
    "P": ["110", "101", "110", "100", "100"],
    "Q": ["010", "101", "101", "111", "001"],
    "R": ["110", "101", "110", "101", "101"],
    "S": ["011", "100", "010", "001", "110"],
    "T": ["111", "010", "010", "010", "010"],
    "U": ["101", "101", "101", "101", "111"],
    "V": ["101", "101", "101", "101", "010"],
    "W": ["101", "101", "111", "111", "101"],
    "X": ["101", "101", "010", "101", "101"],
    "Y": ["101", "101", "010", "010", "010"],
    "Z": ["111", "001", "010", "100", "111"],
    ".": ["000", "000", "000", "000", "010"],
    "-": ["000", "000", "111", "000", "000"],
    "_": ["000", "000", "000", "000", "111"],
    "(": ["010", "100", "100", "100", "010"],
    ")": ["010", "001", "001", "001", "010"],
    "/": ["001", "001", "010", "100", "100"],
    ":": ["000", "010", "000", "010", "000"],
    "|": ["010", "010", "010", "010", "010"],
    "+": ["000", "010", "111", "010", "000"],
    "@": ["111", "101", "111", "100", "111"],
    " ": ["000", "000", "000", "000", "000"],
}


def save_png(path: Path, rgb: np.ndarray):
    """Write an (H, W, 3) uint8 RGB numpy array to a valid PNG file using stdlib zlib."""
    h, w, c = rgb.shape
    assert c == 3 and rgb.dtype == np.uint8
    raw = b"".join(b"\x00" + rgb[y].tobytes() for y in range(h))

    def chunk(tag: bytes, data: bytes) -> bytes:
        crc = zlib.crc32(tag + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", crc)

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b"")
    path.write_bytes(png)


def draw_label(img: np.ndarray, x: int, y: int, text: str, color=(244, 232, 192), scale=2):
    h, w = img.shape[:2]
    cx = x
    for ch in text.upper():
        g = GLYPHS.get(ch, GLYPHS[" "])
        for ry, row in enumerate(g):
            for rx, bit in enumerate(row):
                if bit == "1":
                    x0, y0 = cx + rx * scale, y + ry * scale
                    x1, y1 = min(w, x0 + scale), min(h, y0 + scale)
                    if x0 < w and y0 < h and x1 > 0 and y1 > 0:
                        img[max(0, y0) : y1, max(0, x0) : x1] = color
        cx += 4 * scale


def decode_image_bytes_topdown(img_bytes: bytes, target_w: int, target_h: int) -> np.ndarray:
    """Decode embedded GLB PNG/JPEG via Blender bpy.data.images and resize to (target_h, target_w, 3) float32 top-down."""
    ext = ".png" if img_bytes[:4] == b"\x89PNG" else ".jpg"
    with tempfile.NamedTemporaryFile(suffix=ext, delete=False) as tf:
        tf.write(img_bytes)
        tmp_path = tf.name
    try:
        bimg = bpy.data.images.load(tmp_path, check_existing=False)
        bimg.scale(target_w, target_h)
        arr = np.empty(target_w * target_h * 4, dtype=np.float32)
        bimg.pixels.foreach_get(arr)
        bpy.data.images.remove(bimg)
        rgba_bu = arr.reshape(target_h, target_w, 4)
        # Flip bottom-up Blender pixels -> top-down MD3 texture layout
        return np.clip(rgba_bu[::-1, :, :3].copy(), 0.0, 1.0)
    finally:
        try:
            os.unlink(tmp_path)
        except OSError:
            pass


# ---------------------------------------------------------------------------
# GLB Loading & Alignment
# ---------------------------------------------------------------------------
def load_glb(path: Path):
    with open(path, "rb") as f:
        magic, ver, length = struct.unpack("<4sII", f.read(12))
        if magic != b"glTF":
            raise ValueError(f"Not a GLB file: {path}")
        c0_len, _ = struct.unpack("<II", f.read(8))
        gltf = json.loads(f.read(c0_len))
        c1_len, _ = struct.unpack("<II", f.read(8))
        bin_data = f.read(c1_len)

    tex_bytes = None
    if gltf.get("images"):
        im0 = gltf["images"][0]
        if "bufferView" in im0:
            bv = gltf["bufferViews"][im0["bufferView"]]
            off = bv.get("byteOffset", 0)
            tex_bytes = bin_data[off : off + bv["byteLength"]]

    def read_acc(idx):
        acc = gltf["accessors"][idx]
        bv = gltf["bufferViews"][acc["bufferView"]]
        off = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
        ctype = {
            5120: np.int8,
            5121: np.uint8,
            5122: np.int16,
            5123: np.uint16,
            5125: np.uint32,
            5126: np.float32,
        }[acc["componentType"]]
        ncomp = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[acc["type"]]
        stride = bv.get("byteStride")
        itemsize = np.dtype(ctype).itemsize * ncomp
        if stride and stride != itemsize:
            arr = np.zeros((acc["count"], ncomp), dtype=ctype)
            for i in range(acc["count"]):
                arr[i] = np.frombuffer(bin_data, dtype=ctype, count=ncomp, offset=off + i * stride)
            return arr
        return np.frombuffer(bin_data, dtype=ctype, count=acc["count"] * ncomp, offset=off).reshape(
            acc["count"], ncomp
        )

    all_v, all_uv, all_f = [], [], []
    base = 0
    for m in gltf.get("meshes", []):
        for p in m.get("primitives", []):
            v = read_acc(p["attributes"]["POSITION"]).astype(np.float64)
            uv = (
                read_acc(p["attributes"]["TEXCOORD_0"]).astype(np.float64)
                if "TEXCOORD_0" in p["attributes"]
                else np.zeros((len(v), 2), dtype=np.float64)
            )
            if "indices" in p:
                idx = read_acc(p["indices"]).reshape(-1, 3).astype(np.int32)
            else:
                idx = np.arange(len(v), dtype=np.int32).reshape(-1, 3)
            all_v.append(v)
            all_uv.append(uv)
            all_f.append(idx + base)
            base += len(v)
    return np.vstack(all_v), np.vstack(all_uv), np.vstack(all_f), tex_bytes


def align_vertices(v, spec):
    """Align GLB vertices into canonical MD3 weapon space (+X fwd, +Y left, +Z up) in metres."""
    orient = spec["orient"]
    if orient == "pos_x":
        m = np.stack([v[:, 0], -v[:, 2], v[:, 1]], axis=1)
    elif orient == "neg_x":
        m = np.stack([-v[:, 0], v[:, 2], v[:, 1]], axis=1)
    elif orient == "pos_z":
        m = np.stack([v[:, 2], v[:, 0], v[:, 1]], axis=1)
    else:
        raise ValueError(f"Unknown orient {orient}")

    yaw_deg = float(spec.get("yaw_deg", 0.0))
    if abs(yaw_deg) > 1e-6:
        r = math.radians(yaw_deg)
        c, s = math.cos(r), math.sin(r)
        m = m @ np.array([[c, -s, 0.0], [s, c, 0.0], [0.0, 0.0, 1.0]]).T

    pitch_deg = float(spec.get("pitch_deg", 0.0))
    if abs(pitch_deg) > 1e-6:
        r = math.radians(pitch_deg)
        c, s = math.cos(r), math.sin(r)
        m = m @ np.array([[c, 0.0, s], [0.0, 1.0, 0.0], [-s, 0.0, c]]).T

    # Scale uniformly to target_length_m along +X
    span_x = max(float(m[:, 0].max() - m[:, 0].min()), 1e-6)
    m = m * (float(spec["target_length_m"]) / span_x)

    # Shift into pre-grip frame: x_min = 0, z_min = 0, y centered on front barrel median
    m[:, 0] -= float(m[:, 0].min())
    m[:, 2] -= float(m[:, 2].min())
    top_front = m[(m[:, 0] > 0.55 * float(spec["target_length_m"])) & (m[:, 2] > float(np.percentile(m[:, 2], 40)))]
    y_center = float(np.median(top_front[:, 1])) if len(top_front) else float(np.median(m[:, 1]))
    m[:, 1] -= y_center

    # Shift grip origin to (0, 0, 0)
    gx, gz = spec["grip_pre_xz"]
    m[:, 0] -= gx
    m[:, 2] -= gz

    cyl_x = spec["cyl_pre_xz"][0] - gx
    cyl_z = spec["cyl_pre_xz"][1] - gz
    muzz_z = spec["muzzle_z_pre"] - gz
    return m, np.array([cyl_x, 0.0, cyl_z], dtype=np.float64), muzz_z


def _raycast_front_x(verts, faces, y_q: float, z_q: float):
    """Raycast from +X toward -X at (y_q, z_q) on the aligned source mesh to locate exact front barrel cap X."""
    best_x = -1e9
    for tri in faces:
        p0, p1, p2 = verts[tri[0]], verts[tri[1]], verts[tri[2]]
        y0, z0 = p0[1], p0[2]
        y1, z1 = p1[1], p1[2]
        y2, z2 = p2[1], p2[2]
        det = (y1 - y0) * (z2 - z0) - (z1 - z0) * (y2 - y0)
        if abs(det) < 1e-12:
            continue
        u = ((y_q - y0) * (z2 - z0) - (z_q - z0) * (y2 - y0)) / det
        w = ((y1 - y0) * (z_q - z0) - (z1 - z0) * (y_q - y0)) / det
        if u >= -1e-6 and w >= -1e-6 and (u + w) <= 1.0 + 1e-6:
            xh = p0[0] + u * (p1[0] - p0[0]) + w * (p2[0] - p0[0])
            if xh > best_x:
                best_x = xh
    return best_x if best_x > -1e8 else None


def resolve_bores(verts, faces, spec: dict):
    """Resolve exact physical (x_face, y, z, r_bore, r_crown, segs, rim_style) for every bore on the gun."""
    _, gz = spec["grip_pre_xz"]
    x_global_max = float(verts[:, 0].max())
    resolved = []
    for b in spec["bores"]:
        by = float(b["y"])
        bz = float(b["z_pre"]) - gz
        rb = float(b["r_bore"])
        rc = float(b["r_crown"])
        # Sample center + 4 tiny ring offsets to get a rock-solid barrel end-cap X
        hits = []
        for dy, dz in [(0.0, 0.0), (rb * 0.45, 0.0), (-rb * 0.45, 0.0), (0.0, rb * 0.45), (0.0, -rb * 0.45)]:
            xh = _raycast_front_x(verts, faces, by + dy, bz + dz)
            if xh is not None:
                hits.append(xh)
        x_face = float(np.median(hits)) if hits else x_global_max
        resolved.append(
            {
                "name": b["name"],
                "x_face": x_face,
                "y": by,
                "z": bz,
                "r_bore": rb,
                "r_crown": rc,
                "segs": int(b.get("segs", 12)),
                "rim_style": b.get("rim_style", "brass"),
                "lean": bool(b.get("lean", False)),
                "depth": float(b.get("depth", 0.044)),
            }
        )
    return resolved


def _paint_muzzle_bore_rings_on_atlas(atlas, src_h, v_aligned, uv_raw, f_raw, resolved_bores):
    """Paint crisp dark bore rings & chamfered steel muzzle rims onto front muzzle face texels of the 256x192 source atlas."""
    H, W = atlas.shape[:2]
    for b in resolved_bores:
        xf, by, bz = b["x_face"], b["y"], b["z"]
        rb, rc = b["r_bore"], b["r_crown"]
        r_halo = rc * 1.24
        for tri in f_raw:
            p0, p1, p2 = v_aligned[tri[0]], v_aligned[tri[1]], v_aligned[tri[2]]
            # Only touch front-facing muzzle cap triangles right near this bore's x_face
            if max(p0[0], p1[0], p2[0]) < xf - 0.012:
                continue
            fn = np.cross(p1 - p0, p2 - p0)
            fn_l = float(np.linalg.norm(fn))
            if fn_l < 1e-12 or (fn[0] / fn_l) < 0.35:
                continue
            # Quick bounding check in YZ
            if (
                max(p0[1], p1[1], p2[1]) < by - r_halo
                or min(p0[1], p1[1], p2[1]) > by + r_halo
                or max(p0[2], p1[2], p2[2]) < bz - r_halo
                or min(p0[2], p1[2], p2[2]) > bz + r_halo
            ):
                continue

            # Map triangle UVs into top 256x192 atlas pixel coords (matching _bmesh_from_arrays: v_atlas = 0.005 + v_src * 0.730)
            uvs_px = []
            for vi in tri:
                u_s = float(uv_raw[vi, 0]) % 1.0
                v_s = float(uv_raw[vi, 1]) % 1.0
                v_a = 0.005 + v_s * 0.730
                uvs_px.append((u_s * W, v_a * H))
            (x0, y0), (x1, y1), (x2, y2) = uvs_px
            area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0)
            if abs(area) < 1e-6:
                continue

            min_x = max(0, int(math.floor(min(x0, x1, x2))) - 1)
            max_x = min(W - 1, int(math.ceil(max(x0, x1, x2))) + 1)
            min_y = max(0, int(math.floor(min(y0, y1, y2))) - 1)
            max_y = min(src_h - 2, int(math.ceil(max(y0, y1, y2))) + 1)
            if min_x > max_x or min_y > max_y:
                continue

            xs = np.arange(min_x, max_x + 1, dtype=np.float64)[None, :] + 0.5
            ys = np.arange(min_y, max_y + 1, dtype=np.float64)[:, None] + 0.5
            w0 = ((x1 - xs) * (y2 - ys) - (y1 - ys) * (x2 - xs)) / area
            w1 = ((x2 - xs) * (y0 - ys) - (y2 - ys) * (x0 - xs)) / area
            w2 = 1.0 - w0 - w1
            inside = (w0 >= -0.08) & (w1 >= -0.08) & (w2 >= -0.08)
            if not np.any(inside):
                continue

            # Interpolate 3D (y, z) on the triangle for each texel
            py_3d = w0 * p0[1] + w1 * p1[1] + w2 * p2[1]
            pz_3d = w0 * p0[2] + w1 * p1[2] + w2 * p2[2]
            dist = np.hypot(py_3d - by, pz_3d - bz)

            sub = atlas[min_y : max_y + 1, min_x : max_x + 1]
            # Inner bore dark soot disk (dist <= rb * 1.06)
            m_bore = inside & (dist <= rb * 1.06)
            if np.any(m_bore):
                sub[m_bore] = np.array([0.025, 0.025, 0.030], dtype=np.float32)
            # Darkened steel muzzle ring surround (rb * 1.06 < dist <= r_halo)
            m_rim = inside & (dist > rb * 1.06) & (dist <= r_halo)
            if np.any(m_rim):
                t = np.clip((dist[m_rim] - rb * 1.06) / max(r_halo - rb * 1.06, 1e-6), 0.0, 1.0).astype(np.float32)
                # Dark soot ring right at collar base blending smoothly into surrounding barrel skin
                dark_factor = (0.30 + 0.70 * t)[:, None]
                sub[m_rim] = np.clip(sub[m_rim] * dark_factor, 0.02, 1.0)


# ---------------------------------------------------------------------------
# PSX/Saturn 256x256 RGB555 + 4x4 Bayer TGA Skin Authoring
# ---------------------------------------------------------------------------
def build_psx_pistol_skin(src_tex_bytes, spec: dict, out_path: Path, v_aligned=None, uv_raw=None, f_raw=None, resolved_bores=None):
    """Build 256x256 uncompressed 32-bit RGB555 + 4x4 Bayer TGA atlas.

    Layout in MD3 top-down UV space (u in [0,1], v in [0,1]):
      v in [0.00, 0.74]: Resampled source weapon skin (crisp PSX/Saturn graded + baked dark muzzle bore rings)
      v in [0.76, 0.99]:
        u in [0.00, 0.36]: Brushed forged steel (cylinder, crane, frame rails, hammer, steel muzzle rims)
        u in [0.36, 0.68]: Tarnished brass/gold accent (rims, trigger, hinge, crown lip)
        u in [0.68, 0.84]: Dark rifled bore wall gradient (muzzle inner tube & chamber wall)
        u in [0.84, 1.00]: Pure deep soot-black cavity floor (bore backplate & dark chambers)
    """
    W, H = 256, 256
    atlas = np.zeros((H, W, 3), dtype=np.float32)

    # Top 192 rows: resampled source texture with crisp contrast & PSX/Saturn grit
    src_h = 192
    if src_tex_bytes is not None:
        arr = decode_image_bytes_topdown(src_tex_bytes, W, src_h)
        # Slight PSX contrast punch + subtle warm-gothic grade without washing out unique colors
        arr = np.clip((arr - 0.5) * 1.12 + 0.5, 0.0, 1.0)
        arr = np.power(np.clip(arr, 1e-4, 1.0), 1.04)
        atlas[:src_h, :, :] = arr
    else:
        atlas[:src_h, :, :] = np.asarray(spec["steel_rgb"], dtype=np.float32)[None, None, :]

    # Bake crisp matching dark bore rings onto the source skin muzzle-face texels before RGB555/Bayer quantization
    if v_aligned is not None and uv_raw is not None and f_raw is not None and resolved_bores:
        _paint_muzzle_bore_rings_on_atlas(atlas, src_h, v_aligned, uv_raw, f_raw, resolved_bores)

    # Bottom 64 rows (y = 192..255): dedicated mechanism & bore patches
    ph = H - src_h
    rng = np.random.default_rng(abs(hash(spec["id"])) % (2**31))
    yy = np.linspace(0.0, 1.0, ph, dtype=np.float32)[:, None]

    # Patch 1: Forged brushed steel (x = 0..91)
    w1 = 92
    xx1 = np.linspace(0.0, 1.0, w1, dtype=np.float32)[None, :]
    steel_base = np.asarray(spec["steel_rgb"], dtype=np.float32)[None, None, :]
    grain1 = (rng.uniform(-0.04, 0.04, (ph, w1)).astype(np.float32) + 0.06 * np.sin(yy * 40.0) + 0.08 * np.cos((xx1 - 0.5) * math.pi))
    flute_shade = 0.78 + 0.32 * (1.0 - np.abs(2.0 * yy - 1.0)) + grain1
    atlas[src_h:, :w1, :] = np.clip(steel_base * flute_shade[..., None], 0.04, 0.92)

    # Patch 2: Tarnished brass / gold trim (x = 92..173)
    w2 = 82
    xx2 = np.linspace(0.0, 1.0, w2, dtype=np.float32)[None, :]
    brass_base = np.asarray(spec["brass_rgb"], dtype=np.float32)[None, None, :]
    grain2 = rng.uniform(-0.045, 0.045, (ph, w2)).astype(np.float32)
    spec_band = 0.80 + 0.34 * np.exp(-((yy - 0.45) / 0.28) ** 2) + 0.08 * np.sin(xx2 * 18.0) + grain2
    atlas[src_h:, w1 : w1 + w2, :] = np.clip(brass_base * spec_band[..., None], 0.06, 0.96)

    # Patch 3: Dark rifled bore inner wall gradient (x = 174..215)
    # v goes from outer rim (y = src_h, lighter gunmetal 0.16) to deep inside bore (y = 255, near-black 0.025)
    w3 = 42
    xx3 = np.linspace(0.0, 1.0, w3, dtype=np.float32)[None, :]
    rifling = 0.015 * np.sin((xx3 * 12.0 + yy * 3.0) * 2.0 * math.pi)
    depth_falloff = np.clip(0.17 * ((1.0 - yy) ** 1.7) + 0.018 + rifling, 0.012, 0.22)
    bore_wall = np.stack([depth_falloff * 0.95, depth_falloff * 0.97, depth_falloff * 1.05], axis=-1)
    atlas[src_h:, w1 + w2 : w1 + w2 + w3, :] = bore_wall

    # Patch 4: Pure deep soot-black bore cavity floor & recessed chamber holes (x = 216..255)
    w4 = W - (w1 + w2 + w3)
    soot_noise = rng.uniform(0.0, 0.012, (ph, w4, 1)).astype(np.float32)
    atlas[src_h:, w1 + w2 + w3 :, :] = np.array([0.014, 0.014, 0.018], dtype=np.float32)[None, None, :] + soot_noise

    # 2px bleed buffer at y=191/192 so UV clamp never leaks
    atlas[src_h - 1, :, :] = atlas[src_h - 2, :, :]

    # Apply 4x4 Bayer ordered dithering + 5-bit RGB555 quantization (32 levels per channel)
    bayer = BAYER_4X4[np.arange(H)[:, None] % 4, np.arange(W)[None, :] % 4]
    dithered = atlas + (bayer * (1.0 / 31.0))[..., None]
    quant = np.round(np.clip(dithered, 0.0, 1.0) * 31.0) / 31.0

    # Pack uncompressed 32-bit bottom-left BGRA TGA (image_type=2, 32 bpp)
    rgba = np.ones((H, W, 4), dtype=np.float32)
    rgba[:, :, :3] = quant
    rgba_bu = rgba[::-1].copy()
    px = np.rint(rgba_bu * 255.0).astype(np.uint8)
    header = struct.pack("<BBB5xHHHHBB", 0, 0, 2, 0, 0, W, H, 32, 8)
    out_path.write_bytes(header + px[:, :, [2, 1, 0, 3]].tobytes())
    return quant


# ---------------------------------------------------------------------------
# Procedural Low-Poly Geometry Helpers (all UVs mapped to bottom atlas strip)
# ---------------------------------------------------------------------------
UV_STEEL = (0.04, 0.32, 0.78, 0.96)
UV_BRASS = (0.40, 0.64, 0.78, 0.96)
UV_BORE_WALL = (0.71, 0.81, 0.78, 0.97)  # v=0.78 rim -> v=0.97 deep dark
UV_BORE_DARK = (0.87, 0.97, 0.80, 0.96)  # pure deep soot-black


def _concat_meshes(parts):
    p_all, n_all, uv_all, t_all = [], [], [], []
    off = 0
    for p, n, uv, t in parts:
        p_all.append(p)
        n_all.append(n)
        uv_all.append(uv)
        t_all.append(t + off)
        off += len(p)
    return (
        np.concatenate(p_all, axis=0),
        np.concatenate(n_all, axis=0),
        np.concatenate(uv_all, axis=0),
        np.concatenate(t_all, axis=0),
    )


def _make_box(cx, cy, cz, sx, sy, sz, uv_box=UV_STEEL):
    u0, u1, v0, v1 = uv_box
    hx, hy, hz = sx * 0.5, sy * 0.5, sz * 0.5
    faces = [
        ([+1, 0, 0], [[+hx, -hy, -hz], [+hx, +hy, -hz], [+hx, +hy, +hz], [+hx, -hy, +hz]]),
        ([-1, 0, 0], [[-hx, +hy, -hz], [-hx, -hy, -hz], [-hx, -hy, +hz], [-hx, +hy, +hz]]),
        ([0, +1, 0], [[+hx, +hy, -hz], [-hx, +hy, -hz], [-hx, +hy, +hz], [+hx, +hy, +hz]]),
        ([0, -1, 0], [[-hx, -hy, -hz], [+hx, -hy, -hz], [+hx, -hy, +hz], [-hx, -hy, +hz]]),
        ([0, 0, +1], [[-hx, -hy, +hz], [+hx, -hy, +hz], [+hx, +hy, +hz], [-hx, +hy, +hz]]),
        ([0, 0, -1], [[-hx, +hy, -hz], [+hx, +hy, -hz], [+hx, -hy, -hz], [-hx, -hy, -hz]]),
    ]
    pos, norm, uv, tris = [], [], [], []
    for n, corners in faces:
        base = len(pos)
        for (px, py, pz), (uu, vv) in zip(corners, [(u0, v0), (u1, v0), (u1, v1), (u0, v1)]):
            pos.append([cx + px, cy + py, cz + pz])
            norm.append(n)
            uv.append([uu, vv])
        tris.append([base, base + 1, base + 2])
        tris.append([base, base + 2, base + 3])
    return (
        np.asarray(pos, dtype=np.float64),
        np.asarray(norm, dtype=np.float64),
        np.asarray(uv, dtype=np.float64),
        np.asarray(tris, dtype=np.int32),
    )


def _make_tube_segment(p0, p1, r0, r1=None, segs=8, caps=True, uv_box=UV_STEEL):
    if r1 is None:
        r1 = r0
    u0, u1, v0, v1 = uv_box
    p0 = np.asarray(p0, dtype=np.float64)
    p1 = np.asarray(p1, dtype=np.float64)
    axis = p1 - p0
    length = float(np.linalg.norm(axis))
    if length < 1e-9:
        axis = np.array([1.0, 0.0, 0.0])
    else:
        axis /= length
    ref = np.array([0.0, 0.0, 1.0]) if abs(axis[2]) < 0.9 else np.array([0.0, 1.0, 0.0])
    u_vec = np.cross(ref, axis)
    u_vec /= max(float(np.linalg.norm(u_vec)), 1e-9)
    v_vec = np.cross(axis, u_vec)

    pos, norm, uv, tris = [], [], [], []
    angles = np.linspace(0.0, 2.0 * math.pi, segs, endpoint=False)
    for k, ang in enumerate(angles):
        ca, sa = math.cos(ang), math.sin(ang)
        rad_dir = ca * u_vec + sa * v_vec
        pos.append(p0 + r0 * rad_dir)
        norm.append(rad_dir)
        uv.append([u0 + (u1 - u0) * (k / float(segs)), v0])
    for k, ang in enumerate(angles):
        ca, sa = math.cos(ang), math.sin(ang)
        rad_dir = ca * u_vec + sa * v_vec
        pos.append(p1 + r1 * rad_dir)
        norm.append(rad_dir)
        uv.append([u0 + (u1 - u0) * (k / float(segs)), v1])
    for k in range(segs):
        kn = (k + 1) % segs
        tris.append([k, kn, segs + kn])
        tris.append([k, segs + kn, segs + k])

    if caps:
        um, vm = 0.5 * (u0 + u1), 0.5 * (v0 + v1)
        # Start cap (-axis)
        c0 = len(pos)
        pos.append(p0)
        norm.append(-axis)
        uv.append([um, vm])
        s0 = len(pos)
        for ang in angles:
            rad_dir = math.cos(ang) * u_vec + math.sin(ang) * v_vec
            pos.append(p0 + r0 * rad_dir)
            norm.append(-axis)
            uv.append([um + 0.35 * (u1 - u0) * math.cos(ang), vm + 0.35 * (v1 - v0) * math.sin(ang)])
        for k in range(segs):
            kn = (k + 1) % segs
            tris.append([c0, s0 + kn, s0 + k])
        # End cap (+axis)
        c1 = len(pos)
        pos.append(p1)
        norm.append(axis)
        uv.append([um, vm])
        s1 = len(pos)
        for ang in angles:
            rad_dir = math.cos(ang) * u_vec + math.sin(ang) * v_vec
            pos.append(p1 + r1 * rad_dir)
            norm.append(axis)
            uv.append([um + 0.35 * (u1 - u0) * math.cos(ang), vm + 0.35 * (v1 - v0) * math.sin(ang)])
        for k in range(segs):
            kn = (k + 1) % segs
            tris.append([c1, s1 + k, s1 + kn])

    return (
        np.asarray(pos, dtype=np.float64),
        np.asarray(norm, dtype=np.float64),
        np.asarray(uv, dtype=np.float64),
        np.asarray(tris, dtype=np.int32),
    )


def _make_recessed_muzzle_bore(
    x_tip,
    y_bore,
    z_bore,
    r_bore,
    r_crown,
    depth=0.044,
    segs=12,
    rim_style="brass",
    lean=False,
):
    """Build a REAL physical 3D dark recessed barrel bore opening + machined crown collar.

    Oriented along +X at (x_tip, y_bore, z_bore):
      1. Outer beveled muzzle crown collar wrapping into the barrel tip with radius r_crown
      2. Chamfered steel/brass muzzle rim connecting r_crown -> r_bore at x_tip + 0.0018
      3. Inward-facing dark recessed bore tube plunging from x_tip + 0.0018 deep to x_tip - depth
      4. Deep matte soot-black bore backplate facing +X at x_tip - depth
    """
    x_front = x_tip + 0.0018
    x_back_collar = x_tip - 0.0065
    x_deep = x_tip - depth
    r_deep = r_bore * 0.84
    r_mid = r_bore * 0.94
    x_mid = x_tip - depth * 0.35

    angles = np.linspace(0.0, 2.0 * math.pi, segs, endpoint=False)
    pos, norm, uv, tris = [], [], [], []

    # Helper to add ring vertices (axis=+X, u=+Y, v=+Z -> u x v = +X)
    def add_ring(x_val, r_val, n_dir_radial, n_axial, u_rng, v_val):
        start = len(pos)
        u0, u1 = u_rng
        for k, ang in enumerate(angles):
            cy, cz = math.cos(ang), math.sin(ang)
            pos.append([x_val, y_bore + r_val * cy, z_bore + r_val * cz])
            n = np.array([n_axial, n_dir_radial * cy, n_dir_radial * cz], dtype=np.float64)
            n /= max(float(np.linalg.norm(n)), 1e-9)
            norm.append(n)
            uv.append([u0 + (u1 - u0) * (k / float(segs)), v_val])
        return start

    def bridge(r_a, r_b, flip=False):
        for k in range(segs):
            kn = (k + 1) % segs
            if not flip:
                tris.append([r_a + k, r_a + kn, r_b + kn])
                tris.append([r_a + k, r_b + kn, r_b + k])
            else:
                tris.append([r_a + k, r_b + kn, r_a + kn])
                tris.append([r_a + k, r_b + k, r_b + kn])

    rim_uv = UV_STEEL if rim_style == "steel" else UV_BRASS
    wu0, wu1, wv0, wv1 = UV_BORE_WALL

    # 1. Outer crown sleeve (forged steel collar wrapping into the physical barrel tip)
    u0, u1, v0, v1 = UV_STEEL
    r_outer_back = add_ring(x_back_collar, r_crown * 1.03, 1.0, 0.0, (u0, u1), v0)
    r_outer_front = add_ring(x_front - 0.0012, r_crown, 1.0, 0.2, (u0, u1), v1)
    bridge(r_outer_back, r_outer_front, flip=False)

    # 2. Chamfered metallic crown bevel + front annular face (steel or tarnished brass rim around bore)
    bu0, bu1, bv0, bv1 = rim_uv
    if lean:
        # Lean 4-bridge assembly for 6-barrel cluster (saves 2*segs tris/bore while keeping crisp bevel + deep bore!)
        r_chamfer_out = add_ring(x_front - 0.0012, r_crown, 0.45, 0.9, (bu0, bu1), bv0)
        r_chamfer_in = add_ring(x_front, r_bore, 0.0, 1.0, (bu0, bu1), bv1)
        bridge(r_chamfer_out, r_chamfer_in, flip=False)

        # Inward-facing dark recessed rifled bore tube (1 deep tapered stage to x_deep)
        r_bore_0 = add_ring(x_front, r_bore, -1.0, 0.0, (wu0, wu1), wv0 + 0.03)
        r_bore_2 = add_ring(x_deep, r_deep, -1.0, 0.0, (wu0, wu1), wv1)
        bridge(r_bore_0, r_bore_2, flip=False)
    else:
        r_chamfer_out = add_ring(x_front - 0.0012, r_crown, 0.45, 0.9, (bu0, bu1), bv0)
        r_chamfer_in = add_ring(x_front, r_bore * 1.12, 0.0, 1.0, (bu0, bu1), bv1)
        bridge(r_chamfer_out, r_chamfer_in, flip=False)

        # Dark inner lip ring stepping cleanly from crown bevel into the dark bore aperture
        r_lip_out = add_ring(x_front, r_bore * 1.12, 0.0, 1.0, (wu0, wu1), wv0)
        r_lip_in = add_ring(x_front, r_bore, -0.35, 0.93, (wu0, wu1), wv0 + 0.02)
        bridge(r_lip_out, r_lip_in, flip=False)

        # 3. Inward-facing 2-stage dark recessed rifled bore tube (normals point INWARD toward centerline!)
        r_bore_0 = add_ring(x_front, r_bore, -1.0, 0.0, (wu0, wu1), wv0 + 0.02)
        r_bore_1 = add_ring(x_mid, r_mid, -1.0, 0.0, (wu0, wu1), 0.5 * (wv0 + wv1))
        r_bore_2 = add_ring(x_deep, r_deep, -1.0, 0.0, (wu0, wu1), wv1)
        bridge(r_bore_0, r_bore_1, flip=False)
        bridge(r_bore_1, r_bore_2, flip=False)

    # 4. Deep soot-black bore backplate facing +X at x_deep (clearly visible looking straight down barrel!)
    du0, du1, dv0, dv1 = UV_BORE_DARK
    dum, dvm = 0.5 * (du0 + du1), 0.5 * (dv0 + dv1)
    c_idx = len(pos)
    pos.append([x_deep, y_bore, z_bore])
    norm.append([1.0, 0.0, 0.0])
    uv.append([dum, dvm])
    s_cap = len(pos)
    for ang in angles:
        cy, cz = math.cos(ang), math.sin(ang)
        pos.append([x_deep, y_bore + r_deep * cy, z_bore + r_deep * cz])
        norm.append([1.0, 0.0, 0.0])
        uv.append([dum + 0.3 * (du1 - du0) * cy, dvm + 0.3 * (dv1 - dv0) * cz])
    for k in range(segs):
        kn = (k + 1) % segs
        # +X normal: (+Y) x (+Z) = +X -> [c_idx, s_cap + k, s_cap + kn]
        tris.append([c_idx, s_cap + k, s_cap + kn])

    return (
        np.asarray(pos, dtype=np.float64),
        np.asarray(norm, dtype=np.float64),
        np.asarray(uv, dtype=np.float64),
        np.asarray(tris, dtype=np.int32),
    )


def _make_chamber_recess(x_face, cy, cz, bore_r, rim_r, face_sign=-1.0, segs=6, lean=False):
    """Build a crisp low-poly recessed chamber bore + metallic cartridge rim collar on a cylinder face.

    face_sign = -1.0 for rear face (-X facing), +1.0 for front face (+X facing).
    """
    angles = np.linspace(0.0, 2.0 * math.pi, segs, endpoint=False)
    pos, norm, uv, tris = [], [], [], []

    # Collar protrudes 2.0 mm outward from x_face; dark bore floor sits 0.35 mm proud of x_face
    # so the chamber has a real 1.65 mm recessed physical pocket with zero z-fighting!
    x_lip = x_face + face_sign * 0.0022
    x_base = x_face - face_sign * 0.0004
    x_floor = x_face + face_sign * 0.00035

    uv_collar = UV_BRASS if face_sign < 0 else UV_STEEL
    u0, u1, v0, v1 = uv_collar
    du0, du1, dv0, dv1 = UV_BORE_DARK
    dum, dvm = 0.5 * (du0 + du1), 0.5 * (dv0 + dv1)

    def add_r(xv, rv, nr, nx, ur, vv):
        st = len(pos)
        for k, ang in enumerate(angles):
            c, s = math.cos(ang), math.sin(ang)
            pos.append([xv, cy + rv * c, cz + rv * s])
            n = np.array([nx, nr * c, nr * s], dtype=np.float64)
            n /= max(float(np.linalg.norm(n)), 1e-9)
            norm.append(n)
            uv.append([ur[0] + (ur[1] - ur[0]) * (k / float(segs)), vv])
        return st

    def bridge(a, b, flip):
        for k in range(segs):
            kn = (k + 1) % segs
            if not flip:
                tris.append([a + k, a + kn, b + kn])
                tris.append([a + k, b + kn, b + k])
            else:
                tris.append([a + k, b + kn, a + kn])
                tris.append([a + k, b + k, b + kn])

    out_flip = face_sign < 0.0

    if lean:
        # Chamfered rim collar (1 clean beveled bridge from x_base rim_r -> x_lip bore_r)
        r_ob = add_r(x_base, rim_r, 0.55, face_sign * 0.83, (u0, u1), v0)
        r_li = add_r(x_lip, bore_r, 0.0, face_sign, (u0, u1), v1)
        bridge(r_ob, r_li, flip=out_flip)
    else:
        # Outer collar wall
        r_ob = add_r(x_base, rim_r, 1.0, 0.0, (u0, u1), v0)
        r_ol = add_r(x_lip, rim_r * 0.96, 0.85, face_sign * 0.5, (u0, u1), v1)
        bridge(r_ob, r_ol, flip=out_flip)

        # Annular rim lip face
        r_lo = add_r(x_lip, rim_r * 0.96, 0.0, face_sign, (u0, u1), v0)
        r_li = add_r(x_lip, bore_r, 0.0, face_sign, (u0, u1), v1)
        bridge(r_lo, r_li, flip=out_flip)

    # Inward recessed dark bore wall (from x_lip back toward x_floor)
    wu0, wu1, wv0, wv1 = UV_BORE_WALL
    r_wi0 = add_r(x_lip, bore_r, -1.0, 0.0, (wu0, wu1), wv0)
    r_wi1 = add_r(x_floor, bore_r * 0.88, -1.0, 0.0, (wu0, wu1), wv1)
    bridge(r_wi0, r_wi1, flip=out_flip)

    # Deep dark recessed bore floor disk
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


def _make_fluted_drum(capacity, r_out, length):
    """Build a crisp PSX/Saturn N-chamber fluted revolver drum centered at (0,0,0) along +X."""
    # Angular PSX/Saturn fluting: 4 segs per chamber for cap<=5, 3 segs per chamber for cap>=6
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

    # Rear (-X) and front (+X) end caps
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

    # Exact N recessed chamber bores on rear face (with brass rim collars) and front face
    r_ch = r_out * 0.62
    bore_r = min(r_out * 0.22, (math.pi * r_ch / capacity) * 0.68)
    rim_r = bore_r * 1.24
    ch_segs = 8 if capacity <= 6 else 6
    lean_ch = capacity >= 10
    for k in range(capacity):
        ang = k * (2.0 * math.pi / capacity)
        # Put chamber 0 at top (+Z -> cos=0, sin=1 -> ang + pi/2) so top chamber aligns with barrel!
        ang_top = ang + 0.5 * math.pi
        cy = r_ch * math.cos(ang_top)
        cz = r_ch * math.sin(ang_top)
        parts.append(_make_chamber_recess(-hx, cy, cz, bore_r, rim_r, face_sign=-1.0, segs=ch_segs, lean=lean_ch))
        parts.append(_make_chamber_recess(+hx, cy, cz, bore_r * 0.92, rim_r * 1.05, face_sign=+1.0, segs=ch_segs, lean=lean_ch))

    # Central ratchet star hub (rear) + ejector rod (front) + brass ejector knob
    parts.append(
        _make_tube_segment(
            [-hx - 0.0045, 0.0, 0.0],
            [hx + 0.028, 0.0, 0.0],
            r_out * 0.17,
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
            r_out * 0.23,
            r_out * 0.20,
            segs=6,
            caps=True,
            uv_box=UV_BRASS,
        )
    )
    return _concat_meshes(parts)


# ---------------------------------------------------------------------------
# BMesh Operations: Cylinder Window Carve + Real Muzzle Bore Opening
# ---------------------------------------------------------------------------
def _bmesh_from_arrays(verts, uvs, faces):
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")
    # Weld vertices at 1e-5 m for clean BMesh bisection
    vmap = {}
    for tri in faces:
        fverts = []
        for vi in tri:
            p = verts[vi]
            vkey = (round(float(p[0]) * 1e5), round(float(p[1]) * 1e5), round(float(p[2]) * 1e5))
            v = vmap.get(vkey)
            if v is None:
                v = bm.verts.new((float(p[0]), float(p[1]), float(p[2])))
                vmap[vkey] = v
            fverts.append(v)
        if fverts[0] == fverts[1] or fverts[1] == fverts[2] or fverts[2] == fverts[0]:
            continue
        try:
            face = bm.faces.new(fverts)
        except ValueError:
            continue
        for lp, vi in zip(face.loops, tri):
            # Remap source UV v_md3 into top [0.005, 0.735] of the 256x256 atlas
            u_src = float(uvs[vi, 0]) % 1.0
            v_src = float(uvs[vi, 1]) % 1.0
            v_atlas = 0.005 + v_src * 0.730
            # Store bottom-left UV in Blender so conversion back to top-down MD3 is exact
            lp[uv_layer].uv = (u_src, 1.0 - v_atlas)
    bm.verts.ensure_lookup_table()
    bm.faces.ensure_lookup_table()
    return bm, uv_layer


def _dedup_surface(pos, norm, uv, tris, keep_creases=True):
    """Weld identical (pos, uv[, normal-bucket]) vertices so MD3 surfaces stay well under 4,096 verts."""
    vmap = {}
    out_p, out_n, out_uv, out_t = [], [], [], []
    n_accum = []
    for tri in tris:
        new_tri = []
        for vi in tri:
            p = pos[vi]
            n = norm[vi]
            u = uv[vi]
            if keep_creases:
                key = (
                    round(float(p[0]) * 1e4),
                    round(float(p[1]) * 1e4),
                    round(float(p[2]) * 1e4),
                    round(float(u[0]) * 2048),
                    round(float(u[1]) * 2048),
                    round(float(n[0]) * 2.5),
                    round(float(n[1]) * 2.5),
                    round(float(n[2]) * 2.5),
                )
            else:
                key = (
                    round(float(p[0]) * 1e4),
                    round(float(p[1]) * 1e4),
                    round(float(p[2]) * 1e4),
                    round(float(u[0]) * 2048),
                    round(float(u[1]) * 2048),
                )
            idx = vmap.get(key)
            if idx is None:
                idx = len(out_p)
                vmap[key] = idx
                out_p.append(p)
                n_accum.append(n.copy())
                out_uv.append(u)
            else:
                n_accum[idx] += n
            new_tri.append(idx)
        if new_tri[0] != new_tri[1] and new_tri[1] != new_tri[2] and new_tri[2] != new_tri[0]:
            out_t.append(new_tri)
    out_n = np.asarray(n_accum, dtype=np.float64)
    out_n /= np.maximum(np.linalg.norm(out_n, axis=1, keepdims=True), 1e-12)
    return (
        np.asarray(out_p, dtype=np.float64),
        out_n,
        np.asarray(out_uv, dtype=np.float64),
        np.asarray(out_t, dtype=np.int32),
    )


def _extract_bmesh(bm, uv_layer):
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bm.normal_update()
    pos, norm, uv, tris = [], [], [], []
    for face in bm.faces:
        if len(face.loops) != 3:
            continue
        pts = [np.array(lp.vert.co[:], dtype=np.float64) for lp in face.loops]
        area2 = float(np.linalg.norm(np.cross(pts[1] - pts[0], pts[2] - pts[0])))
        if area2 < 1e-12:
            continue
        fn = np.cross(pts[1] - pts[0], pts[2] - pts[0])
        fn /= max(float(np.linalg.norm(fn)), 1e-12)
        base = len(pos)
        for lp, pt in zip(face.loops, pts):
            pos.append(pt)
            norm.append(fn)
            uv.append([float(lp[uv_layer].uv[0]), 1.0 - float(lp[uv_layer].uv[1])])
        tris.append([base, base + 1, base + 2])
    p = np.asarray(pos, dtype=np.float64)
    n = np.asarray(norm, dtype=np.float64)
    u = np.asarray(uv, dtype=np.float64)
    t = np.asarray(tris, dtype=np.int32)
    p, n, u, t = _dedup_surface(p, n, u, t, keep_creases=True)
    if len(p) > 3600:
        p, n, u, t = _dedup_surface(p, n, u, t, keep_creases=False)
    return p, n, u, t


def carve_receiver_and_muzzle(verts, uvs, faces, cyl_anchor, r_out, drum_len, resolved_bores, max_recv_tris):
    """Carve hollow cylinder window AND physically open EVERY barrel muzzle cap, adding crisp rails + deep dark bores."""
    bm, uv_layer = _bmesh_from_arrays(verts, uvs, faces)

    # 1. Carve cylinder window cleanly via BMesh bisect-and-delete
    cx, cy, cz = float(cyl_anchor[0]), float(cyl_anchor[1]), float(cyl_anchor[2])
    cut_hx = drum_len * 0.56
    cut_hz = r_out * 1.04

    bay_verts = [v for v in bm.verts if (cx - cut_hx * 1.35 <= v.co.x <= cx + cut_hx * 1.35)]
    if bay_verts:
        z_lo_w = min(v.co.z for v in bay_verts)
        z_hi_w = max(v.co.z for v in bay_verts)
        y_half = max(max(abs(v.co.y) for v in bay_verts), r_out)
    else:
        z_lo_w, z_hi_w, y_half = cz - r_out * 1.3, cz + r_out * 1.3, r_out * 1.1

    strap_min = 0.0075
    z_cut_hi = min(cz + cut_hz, z_hi_w - strap_min) if (z_hi_w - cz) > r_out * 0.92 else cz + cut_hz
    z_cut_lo = max(cz - cut_hz, z_lo_w + strap_min) if (cz - z_lo_w) > r_out * 0.92 else cz - cut_hz
    if z_cut_hi - z_cut_lo < r_out * 1.65:
        z_cut_hi = cz + cut_hz
        z_cut_lo = cz - cut_hz
    z_mid = 0.5 * (z_cut_lo + z_cut_hi)
    z_ext = max(0.015, z_cut_hi - z_cut_lo)

    for pco, pno in [
        ((cx - cut_hx, 0.0, 0.0), (1.0, 0.0, 0.0)),
        ((cx + cut_hx, 0.0, 0.0), (1.0, 0.0, 0.0)),
        ((0.0, 0.0, z_cut_lo), (0.0, 0.0, 1.0)),
        ((0.0, 0.0, z_cut_hi), (0.0, 0.0, 1.0)),
    ]:
        geom = bm.verts[:] + bm.edges[:] + bm.faces[:]
        bmesh.ops.bisect_plane(
            bm, geom=geom, dist=1e-5, plane_co=pco, plane_no=pno, clear_inner=False, clear_outer=False
        )

    del_cyl = [
        f
        for f in bm.faces
        if (cx - cut_hx + 1e-4 < f.calc_center_median().x < cx + cut_hx - 1e-4)
        and (z_cut_lo + 1e-4 < f.calc_center_median().z < z_cut_hi - 1e-4)
    ]
    if del_cyl:
        bmesh.ops.delete(bm, geom=del_cyl, context="FACES")

    # 2. Physically OPEN the flat Tripo muzzle front cap around EVERY resolved bore (x_face, y, z)
    # Localize bisection strictly to the neighborhood of each bore so multi-barrel cuts never bloat the receiver!
    def _delete_blocking_bore_faces(bm_cur, bores_list, r_scale=1.06):
        to_del = []
        for f in bm_cur.faces:
            fc = f.calc_center_median()
            for b in bores_list:
                xf, by, bz, rb = b["x_face"], b["y"], b["z"], b["r_bore"]
                if (xf - 0.0155) < fc.x < (xf + 0.0085):
                    if math.hypot(fc.y - by, fc.z - bz) < rb * r_scale:
                        to_del.append(f)
                        break
        if to_del:
            bmesh.ops.delete(bm_cur, geom=to_del, context="FACES")

    for b in resolved_bores:
        xf, by, bz, rb, rc = b["x_face"], b["y"], b["z"], b["r_bore"], b["r_crown"]
        r_cut = rb * 0.94
        local_r = rc * 1.45
        muzzle_planes = [
            ((xf - 0.015, 0.0, 0.0), (1.0, 0.0, 0.0)),
            ((0.0, by - r_cut, 0.0), (0.0, 1.0, 0.0)),
            ((0.0, by + r_cut, 0.0), (0.0, 1.0, 0.0)),
            ((0.0, 0.0, bz - r_cut), (0.0, 0.0, 1.0)),
            ((0.0, 0.0, bz + r_cut), (0.0, 0.0, 1.0)),
        ]
        for pco, pno in muzzle_planes:
            local_faces = []
            for f in bm.faces:
                xs = [v.co.x for v in f.verts]
                if max(xs) < xf - 0.024 or min(xs) > xf + 0.012:
                    continue
                ys = [v.co.y for v in f.verts]
                zs = [v.co.z for v in f.verts]
                if max(ys) < by - local_r or min(ys) > by + local_r:
                    continue
                if max(zs) < bz - local_r or min(zs) > bz + local_r:
                    continue
                local_faces.append(f)
            if not local_faces:
                continue
            f_verts = list({v for f in local_faces for v in f.verts})
            f_edges = list({e for f in local_faces for e in f.edges})
            bmesh.ops.bisect_plane(
                bm,
                geom=f_verts + f_edges + local_faces,
                dist=1e-5,
                plane_co=pco,
                plane_no=pno,
                clear_inner=False,
                clear_outer=False,
            )

    _delete_blocking_bore_faces(bm, resolved_bores, r_scale=1.08)

    # Also remove any tiny loose vertices/edges left behind
    loose_v = [v for v in bm.verts if not v.link_faces]
    if loose_v:
        bmesh.ops.delete(bm, geom=loose_v, context="VERTS")

    # 3. If receiver alone exceeds max_recv_tris, apply clean collapse decimate in Blender
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    if len(bm.faces) > max_recv_tris:
        ratio = max(0.45, (max_recv_tris - 24) / float(len(bm.faces)))
        tmp_mesh = bpy.data.meshes.new("_tmp_dec_recv")
        bm.to_mesh(tmp_mesh)
        bm.free()
        tmp_obj = bpy.data.objects.new("_tmp_dec_recv", tmp_mesh)
        bpy.context.scene.collection.objects.link(tmp_obj)
        mod = tmp_obj.modifiers.new(name="_dec", type="DECIMATE")
        mod.decimate_type = "COLLAPSE"
        mod.ratio = ratio
        mod.use_collapse_triangulate = True
        deps = bpy.context.evaluated_depsgraph_get()
        ev_obj = tmp_obj.evaluated_get(deps)
        ev_mesh = ev_obj.to_mesh()
        bm = bmesh.new()
        bm.from_mesh(ev_mesh)
        uv_layer = bm.loops.layers.uv.active or bm.loops.layers.uv.new("UVMap")
        ev_obj.to_mesh_clear()
        bpy.data.objects.remove(tmp_obj, do_unlink=True)
        bpy.data.meshes.remove(tmp_mesh, do_unlink=True)

        # Post-decimate safety pass: ensure no collapsed face bridged back across any carved bore opening!
        _delete_blocking_bore_faces(bm, resolved_bores, r_scale=0.95)
        loose_v = [v for v in bm.verts if not v.link_faces]
        if loose_v:
            bmesh.ops.delete(bm, geom=loose_v, context="VERTS")

    recv_p, recv_n, recv_uv, recv_t = _extract_bmesh(bm, uv_layer)
    bm.free()

    # Final exact ray-clear safety filter on extracted triangles: remove any receiver triangle
    # whose plane intersects a bore's central ray within [x_face - 0.032, x_face + 0.006]
    keep_mask = np.ones(len(recv_t), dtype=bool)
    for ti, tri in enumerate(recv_t):
        p0, p1, p2 = recv_p[tri[0]], recv_p[tri[1]], recv_p[tri[2]]
        y0, z0 = p0[1], p0[2]
        y1, z1 = p1[1], p1[2]
        y2, z2 = p2[1], p2[2]
        det = (y1 - y0) * (z2 - z0) - (z1 - z0) * (y2 - y0)
        if abs(det) < 1e-12:
            continue
        for b in resolved_bores:
            xf, by, bz, rb = b["x_face"], b["y"], b["z"], b["r_bore"]
            # Check center and 4 inner probe points inside 0.55*r_bore so bore aperture is 100% unobstructed
            blocked = False
            for py_q, pz_q in [
                (by, bz),
                (by + 0.52 * rb, bz),
                (by - 0.52 * rb, bz),
                (by, bz + 0.52 * rb),
                (by, bz - 0.52 * rb),
            ]:
                u = ((py_q - y0) * (z2 - z0) - (pz_q - z0) * (y2 - y0)) / det
                w = ((y1 - y0) * (pz_q - z0) - (z1 - z0) * (py_q - y0)) / det
                if u >= -1e-5 and w >= -1e-5 and (u + w) <= 1.0 + 1e-5:
                    xh = p0[0] + u * (p1[0] - p0[0]) + w * (p2[0] - p0[0])
                    if (xf - 0.034) < xh < (xf + 0.008):
                        blocked = True
                        break
            if blocked:
                keep_mask[ti] = False
                break
    if not np.all(keep_mask):
        recv_t = recv_t[keep_mask]

    # 4. Add machined receiver window frame rails (top strap, lower bridge, recoil & forcing shields)
    strap_w = max(0.015, min(0.025, y_half * 0.95))
    strap_h = 0.0075
    wall_t = 0.0052
    frame_parts = [
        (recv_p, recv_n, recv_uv, recv_t),
        # Top strap rail
        _make_box(cx, cy, z_cut_hi + strap_h * 0.45, 2.0 * cut_hx + 0.016, strap_w, strap_h, UV_STEEL),
        # Lower frame bridge
        _make_box(cx, cy, z_cut_lo - strap_h * 0.45, 2.0 * cut_hx + 0.016, strap_w, strap_h, UV_STEEL),
        # Rear recoil shield wall
        _make_box(cx - cut_hx - wall_t * 0.45, cy, z_mid, wall_t, strap_w, z_ext + strap_h, UV_STEEL),
        # Front forcing-cone end wall
        _make_box(cx + cut_hx + wall_t * 0.45, cy, z_mid, wall_t, strap_w, z_ext + strap_h, UV_STEEL),
    ]

    # 5. Add EVERY physical 3D dark recessed barrel bore + machined crown collar!
    for b in resolved_bores:
        frame_parts.append(
            _make_recessed_muzzle_bore(
                b["x_face"],
                b["y"],
                b["z"],
                b["r_bore"],
                b["r_crown"],
                depth=b["depth"],
                segs=b["segs"],
                rim_style=b["rim_style"],
                lean=b["lean"],
            )
        )

    out_p, out_n, out_uv, out_t = _concat_meshes(frame_parts)
    # Tag muzzle at the geometric center of the bore cluster front mouths
    mx = float(np.mean([b["x_face"] + 0.0018 for b in resolved_bores]))
    my = float(np.mean([b["y"] for b in resolved_bores]))
    mz = float(np.mean([b["z"] for b in resolved_bores]))
    muzzle_tip = np.array([mx, my, mz], dtype=np.float64)
    return out_p, out_n, out_uv, out_t, muzzle_tip


# ---------------------------------------------------------------------------
# 60-Frame @ 15 fps Revolver Mechanism & Animation
# ---------------------------------------------------------------------------
def _smoothstep(t):
    t = max(0.0, min(1.0, float(t)))
    return t * t * (3.0 - 2.0 * t)


def _rot_x(rad):
    c, s = math.cos(rad), math.sin(rad)
    return np.array([[1.0, 0.0, 0.0], [0.0, c, -s], [0.0, s, c]], dtype=np.float64)


def _rot_y(rad):
    c, s = math.cos(rad), math.sin(rad)
    return np.array([[c, 0.0, s], [0.0, 1.0, 0.0], [-s, 0.0, c]], dtype=np.float64)


def _transform_pn(pos, norm, pivot, rot_mat, trans):
    p_out = (pos - pivot) @ rot_mat.T + pivot + trans
    n_out = norm @ rot_mat.T
    n_out /= np.maximum(np.linalg.norm(n_out, axis=1, keepdims=True), 1e-12)
    return p_out, n_out


def build_pistol_mechanism(spec, cyl_anchor, muzzle_tip):
    capacity = int(spec["capacity"])
    r_out = float(spec["r_out"])
    drum_len = float(spec["drum_len"])
    hx = drum_len * 0.5
    sc = r_out / 0.0275

    # 1. Fluted N-chamber revolver drum
    cyl_p, cyl_n, cyl_uv, cyl_t = _make_fluted_drum(capacity, r_out, drum_len)
    cyl_p = cyl_p + cyl_anchor[None, :]

    # 2. Realistic swing-out crane / yoke cradle (front crane arm + lower brass hinge bar;
    # rear loading face stays 100% unobstructed so all N chambers are clear to load!)
    hinge = cyl_anchor + np.array([0.0, r_out * 0.36, -r_out * 1.18], dtype=np.float64)
    cradle_parts = [
        # Front crane arm connecting front cylinder arbor to lower hinge bar
        _make_tube_segment(
            cyl_anchor + np.array([hx + 0.0050 * sc, 0.0, 0.0]),
            hinge + np.array([hx + 0.0050 * sc, 0.0, 0.0]),
            0.0046 * sc,
            0.0056 * sc,
            segs=6,
            uv_box=UV_STEEL,
        ),
        # Secondary front brace collar around arbor
        _make_tube_segment(
            cyl_anchor + np.array([hx + 0.0020 * sc, 0.0, 0.0]),
            cyl_anchor + np.array([hx + 0.0085 * sc, 0.0, 0.0]),
            0.0068 * sc,
            0.0062 * sc,
            segs=6,
            uv_box=UV_STEEL,
        ),
        # Lower brass crane hinge bar
        _make_tube_segment(
            hinge + np.array([-hx - 0.006 * sc, 0.0, 0.0]),
            hinge + np.array([hx + 0.008 * sc, 0.0, 0.0]),
            0.0052 * sc,
            0.0052 * sc,
            segs=6,
            uv_box=UV_BRASS,
        ),
    ]
    cradle_p, cradle_n, cradle_uv, cradle_t = _concat_meshes(cradle_parts)

    # 3. Articulated spur hammer behind cylinder
    hammer_piv = cyl_anchor + np.array([-hx - 0.020 * sc, 0.0, 0.005 * sc], dtype=np.float64)
    ham_parts = [
        _make_box(
            hammer_piv[0] - 0.004 * sc,
            hammer_piv[1],
            hammer_piv[2] + 0.013 * sc,
            0.011 * sc,
            0.0075 * sc,
            0.026 * sc,
            UV_STEEL,
        ),
        _make_tube_segment(
            hammer_piv + np.array([-0.004 * sc, 0.0, 0.023 * sc]),
            hammer_piv + np.array([-0.021 * sc, 0.0, 0.031 * sc]),
            0.0042 * sc,
            0.0035 * sc,
            segs=6,
            uv_box=UV_BRASS,
        ),
    ]
    ham_p, ham_n, ham_uv, ham_t = _concat_meshes(ham_parts)

    # 4. Curved trigger tucked cleanly inside trigger guard beneath rear of cylinder
    trig_piv = cyl_anchor + np.array([-hx * 0.92, 0.0, -r_out - 0.006 * sc], dtype=np.float64)
    trig_parts = [
        _make_tube_segment(
            trig_piv,
            trig_piv + np.array([-0.004 * sc, 0.0, -0.013 * sc]),
            0.0034 * sc,
            0.0030 * sc,
            segs=6,
            uv_box=UV_BRASS,
        ),
        _make_tube_segment(
            trig_piv + np.array([-0.004 * sc, 0.0, -0.013 * sc]),
            trig_piv + np.array([0.004 * sc, 0.0, -0.022 * sc]),
            0.0030 * sc,
            0.0024 * sc,
            segs=6,
            uv_box=UV_BRASS,
        ),
    ]
    trig_p, trig_n, trig_uv, trig_t = _concat_meshes(trig_parts)

    # 60-frame @ 15 fps animation timeline:
    #   f0      : rest (closed, flush in frame)
    #   f1..19  : fire (hammer cock & sharp strike, trigger pull, 1-chamber 360/capacity index rotation)
    #   f20..39 : breech_open (smooth cylinder + crane swing-out along +Y/-Z arc -> full open at f39)
    #   f40..59 : rearm (open cylinder spins freely 360 deg on f40..49, then swings smoothly closed f50..59)
    open_travel = r_out * 1.95 + 0.019
    index_step_rad = 2.0 * math.pi / float(capacity)

    cyl_frames, cradle_frames, ham_frames, trig_frames = [], [], [], []
    tag_cyl_frames, tag_load_frames = [], []

    eye3 = np.eye(3, dtype=np.float64)
    zero3 = np.zeros(3, dtype=np.float64)

    for f in range(NUM_FRAMES):
        open_s = 0.0
        spin_rad = 0.0
        hammer_rad = 0.0
        trigger_rad = 0.0
        recoil_x = 0.0

        if 1 <= f <= 19:
            # Firing cycle: cock hammer -> snap strike -> 1-chamber cylinder index -> recover
            u = (f - 1) / 18.0
            if u < 0.25:
                hammer_rad = math.radians(-30.0) * _smoothstep(u / 0.25)
            elif u < 0.45:
                hammer_rad = math.radians(-30.0) + math.radians(52.0) * _smoothstep((u - 0.25) / 0.20)
            else:
                hammer_rad = math.radians(22.0) * (1.0 - _smoothstep((u - 0.45) / 0.55))
            trigger_rad = math.radians(-26.0) * math.sin(math.pi * min(1.0, u / 0.85))
            spin_rad = index_step_rad * _smoothstep(min(1.0, max(0.0, (u - 0.10) / 0.65)))
            recoil_x = -0.0035 * math.sin(math.pi * min(1.0, max(0.0, (u - 0.25) / 0.45)))
        elif 20 <= f <= 39:
            # Smooth swing-out open -> full open at f39
            open_s = _smoothstep((f - 20) / 19.0)
            # Subtle 20-deg release turn while swinging out
            spin_rad = math.radians(20.0) * open_s
        elif 40 <= f <= 59:
            # f40..49: open cylinder spins a full 360 deg while held open; f50..59: swings smoothly back closed
            if f <= 49:
                open_s = 1.0
                u_spin = (f - 40) / 9.0
                spin_rad = math.radians(20.0) + 2.0 * math.pi * _smoothstep(u_spin)
            else:
                u_close = (f - 50) / 9.0
                open_s = 1.0 - _smoothstep(u_close)
                spin_rad = math.radians(20.0) * open_s

        trans = np.array([recoil_x, open_travel * open_s, -0.08 * open_travel * open_s], dtype=np.float64)
        swing_tilt = _rot_x(math.radians(26.0) * open_s)
        cyl_rot = swing_tilt @ _rot_x(spin_rad)

        cyl_frames.append(_transform_pn(cyl_p, cyl_n, cyl_anchor, cyl_rot, trans))
        cradle_frames.append(_transform_pn(cradle_p, cradle_n, cyl_anchor, swing_tilt, trans))
        ham_frames.append(_transform_pn(ham_p, ham_n, hammer_piv, _rot_y(hammer_rad), zero3))
        trig_frames.append(_transform_pn(trig_p, trig_n, trig_piv, _rot_y(trigger_rad), zero3))

        tag_cyl_frames.append((cyl_anchor + trans, cyl_rot))
        # Loading slot sits at the exposed rear-top chamber mouth of the cylinder
        load_offset_local = np.array([-hx - 0.004, 0.0, r_out * 0.62], dtype=np.float64)
        load_pos = cyl_anchor + trans + (swing_tilt @ load_offset_local)
        tag_load_frames.append((load_pos, swing_tilt))

    clips = {
        "rest": {"start": 0, "count": 1},
        "fire": {"start": 1, "count": 19},
        "breech_open": {"start": 20, "count": 20},
        "rearm": {"start": 40, "count": 20},
    }
    tags = [
        ("tag_origin", [(zero3, eye3)] * NUM_FRAMES),
        ("tag_grip", [(zero3, eye3)] * NUM_FRAMES),
        ("tag_muzzle", [(muzzle_tip, eye3)] * NUM_FRAMES),
        ("tag_cylinder", tag_cyl_frames),
        ("tag_load_slot", tag_load_frames),
    ]
    surfaces = [
        ("weapon_cylinder", cyl_uv, cyl_t, cyl_frames),
        ("weapon_cradle", cradle_uv, cradle_t, cradle_frames),
        ("weapon_hammer", ham_uv, ham_t, ham_frames),
        ("weapon_trigger", trig_uv, trig_t, trig_frames),
    ]
    mech_meta = {
        "type": "revolver_cylinder",
        "capacity": capacity,
        "index_deg": round(360.0 / float(capacity), 2),
        "cylinder_anchor_md3": [round(float(v), 5) for v in cyl_anchor],
        "drum_radius_m": round(float(r_out), 5),
        "drum_length_m": round(float(drum_len), 5),
        "open_travel_m": round(float(open_travel), 5),
        "open_frame": 39,
    }
    return surfaces, tags, clips, mech_meta


# ---------------------------------------------------------------------------
# MD3 v15 Binary Writer (100% compatible with native/md3.hpp & RelicWeapon)
# ---------------------------------------------------------------------------
def write_md3_animated(path: Path, surfaces, tags, num_frames: int):
    pack = struct.pack
    per_frame_coords = [[] for _ in range(num_frames)]
    surfaces_blob = bytearray()

    for surf_name, shader_path, uv, tris, frames_pn in surfaces:
        if len(frames_pn) == 1 and num_frames > 1:
            frames_pn = frames_pn * num_frames
        num_verts = int(len(uv))
        num_tris = int(len(tris))
        if num_verts > 4096:
            raise ValueError(f"{path.name}/{surf_name}: verts {num_verts} > 4096")
        if not np.isfinite(uv).all():
            raise ValueError(f"{path.name}/{surf_name}: non-finite UV")

        xyzn_chunks = []
        for f in range(num_frames):
            pos_m, norm = frames_pn[f]
            if not np.isfinite(pos_m).all() or not np.isfinite(norm).all():
                raise ValueError(f"{path.name}/{surf_name} f{f}: non-finite pos/norm")
            pos_md3 = pos_m * MD3_SCALE
            per_frame_coords[f].append(pos_md3)
            nx, ny, nz = norm[:, 0], norm[:, 1], norm[:, 2]
            lat = np.rint(np.arctan2(ny, nx) * (128.0 / np.pi)).astype(np.int64) % 256
            lng = np.rint(np.arccos(np.clip(nz, -1.0, 1.0)) * (128.0 / np.pi)).astype(np.int64) % 256
            norm_code = ((lat << 8) | lng).astype(np.uint16).view(np.int16)
            xyz_q = np.rint(pos_md3 * 64.0).astype("<i2")
            xyzn = np.empty((num_verts, 4), dtype="<i2")
            xyzn[:, :3] = xyz_q
            xyzn[:, 3] = norm_code
            xyzn_chunks.append(xyzn.tobytes())

        # Quake MD3 stores clockwise triangles; native/md3.hpp flips winding to CCW on load
        idx_bytes = np.asarray(tris, dtype="<i4")[:, ::-1].tobytes()
        shader_bytes = pack("<64si", shader_path.encode("utf-8"), 0)
        st_bytes = np.asarray(uv, dtype="<f4").tobytes()
        xyzn_bytes = b"".join(xyzn_chunks)

        ofs_tris = 108
        ofs_shaders = ofs_tris + len(idx_bytes)
        ofs_st = ofs_shaders + len(shader_bytes)
        ofs_xyzn = ofs_st + len(st_bytes)
        ofs_end = ofs_xyzn + len(xyzn_bytes)

        surf_hdr = pack(
            "<4s64s10i",
            b"IDP3",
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
        surfaces_blob.extend(surf_hdr + idx_bytes + shader_bytes + st_bytes + xyzn_bytes)

    frames_blob = bytearray()
    for f in range(num_frames):
        coords = np.concatenate(per_frame_coords[f], axis=0)
        lo, hi = coords.min(axis=0), coords.max(axis=0)
        center = 0.5 * (lo + hi)
        radius = float(np.linalg.norm(coords - center, axis=1).max())
        fname = f"frame_{f:02d}".encode("utf-8")
        frames_blob.extend(
            pack(
                "<10f16s",
                float(lo[0]), float(lo[1]), float(lo[2]),
                float(hi[0]), float(hi[1]), float(hi[2]),
                float(center[0]), float(center[1]), float(center[2]),
                radius,
                fname,
            )
        )

    tags_blob = bytearray()
    for f in range(num_frames):
        for tag_name, frames_ta in tags:
            origin_m, ax = frames_ta[f]
            orig = np.asarray(origin_m, dtype=np.float64) * MD3_SCALE
            tags_blob.extend(
                pack(
                    "<64s12f",
                    tag_name.encode("utf-8")[:63],
                    float(orig[0]), float(orig[1]), float(orig[2]),
                    float(ax[0, 0]), float(ax[1, 0]), float(ax[2, 0]),
                    float(ax[0, 1]), float(ax[1, 1]), float(ax[2, 1]),
                    float(ax[0, 2]), float(ax[1, 2]), float(ax[2, 2]),
                )
            )

    ofs_frames = 108
    ofs_tags = ofs_frames + len(frames_blob)
    ofs_surfaces = ofs_tags + len(tags_blob)
    ofs_eof = ofs_surfaces + len(surfaces_blob)

    header = pack(
        "<4si64s9i",
        b"IDP3",
        15,
        path.stem.encode("utf-8")[:63],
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
    path.write_bytes(header + frames_blob + tags_blob + surfaces_blob)


# ---------------------------------------------------------------------------
# Independent MD3 + TGA Reader & Perspective Z-Buffered Renderer for Views
# ---------------------------------------------------------------------------
def read_md3_frame(md3_path: Path, frame_idx: int):
    """Parse an exported MD3 binary file back into triangles/UVs/tags at frame_idx (in MD3 metres)."""
    data = md3_path.read_bytes()
    magic, ver, name, flags, n_frames, n_tags, n_surfs, _, ofs_frames, ofs_tags, ofs_surfs, _ = struct.unpack_from(
        "<4si64s9i", data, 0
    )
    assert magic == b"IDP3" and ver == 15
    assert 0 <= frame_idx < n_frames

    tags = {}
    tag_off = ofs_tags + frame_idx * n_tags * 112
    for ti in range(n_tags):
        raw = struct.unpack_from("<64s12f", data, tag_off + ti * 112)
        tname = raw[0].split(b"\x00", 1)[0].decode("utf-8")
        tags[tname] = np.array(raw[1:4], dtype=np.float64) / MD3_SCALE

    all_v, all_n, all_uv, all_t = [], [], [], []
    base = 0
    sofs = ofs_surfs
    shader_path = None
    for _ in range(n_surfs):
        smagic, sname, sflags, snf, sns, snv, snt, ot, osh, ost, oxyzn, oend = struct.unpack_from(
            "<4s64s10i", data, sofs
        )
        assert smagic == b"IDP3"
        sh = struct.unpack_from("<64si", data, sofs + osh)[0].split(b"\x00", 1)[0].decode("utf-8")
        if shader_path is None:
            shader_path = sh
        tris = np.frombuffer(data, dtype="<i4", count=snt * 3, offset=sofs + ot).reshape(snt, 3)[:, ::-1].copy()
        uvs = np.frombuffer(data, dtype="<f4", count=snv * 2, offset=sofs + ost).reshape(snv, 2).astype(np.float64)
        xyzn = np.frombuffer(
            data, dtype="<i2", count=snv * 4, offset=sofs + oxyzn + frame_idx * snv * 8
        ).reshape(snv, 4)
        pos = xyzn[:, :3].astype(np.float64) / (64.0 * MD3_SCALE)
        ncode = xyzn[:, 3].view(np.uint16)
        lat = ((ncode >> 8) & 0xFF).astype(np.float64) * (math.pi / 128.0)
        lng = (ncode & 0xFF).astype(np.float64) * (math.pi / 128.0)
        nrm = np.stack([np.cos(lat) * np.sin(lng), np.sin(lat) * np.sin(lng), np.cos(lng)], axis=1)
        all_v.append(pos)
        all_n.append(nrm)
        all_uv.append(uvs)
        all_t.append(tris + base)
        base += snv
        sofs += oend

    return np.vstack(all_v), np.vstack(all_n), np.vstack(all_uv), np.vstack(all_t), tags, shader_path


def load_tga_topdown(tga_path: Path):
    data = tga_path.read_bytes()
    id_len, cmap, itype, _, _, w, h, bpp, desc = struct.unpack_from("<BBB5xHHHHBB", data, 0)
    assert itype == 2 and bpp == 32
    px = np.frombuffer(data, dtype=np.uint8, count=w * h * 4, offset=18 + id_len).reshape(h, w, 4)
    rgb = px[:, :, [2, 1, 0]]
    if not (desc & 0x20):  # bottom-left origin -> flip to top-down
        rgb = rgb[::-1].copy()
    return rgb


def render_perspective_panel(verts, norms, uvs, tris, tex_rgb, cam_pos, target, fov_deg=34.0, w=480, h=360, bg=(22, 24, 30)):
    """Fast exact z-buffered nearest-neighbor PSX/Saturn textured software rasterizer."""
    cam_pos = np.asarray(cam_pos, dtype=np.float64)
    target = np.asarray(target, dtype=np.float64)
    fwd = target - cam_pos
    fwd /= max(float(np.linalg.norm(fwd)), 1e-9)
    up_hint = np.array([0.0, 0.0, 1.0]) if abs(fwd[2]) < 0.96 else np.array([0.0, 1.0, 0.0])
    right = np.cross(fwd, up_hint)
    right /= max(float(np.linalg.norm(right)), 1e-9)
    up = np.cross(right, fwd)

    rel = verts - cam_pos[None, :]
    cx = rel @ right
    cy = rel @ up
    cz = rel @ fwd  # positive in front of camera

    f_len = 0.5 * h / math.tan(math.radians(fov_deg) * 0.5)
    inv_z = 1.0 / np.maximum(cz, 1e-4)
    sx = cx * inv_z * f_len + w * 0.5
    sy = -cy * inv_z * f_len + h * 0.5

    fb = np.empty((h, w, 3), dtype=np.uint8)
    fb[:, :] = bg
    # Subtle vertical studio gradient background
    grad = np.linspace(1.15, 0.78, h, dtype=np.float32)[:, None, None]
    fb = np.clip(fb.astype(np.float32) * grad, 0, 255).astype(np.uint8)
    zbuf = np.full((h, w), 1e9, dtype=np.float32)

    th, tw = tex_rgb.shape[:2]
    # Two-point studio light: warm key from upper-front-left + cool fill from right
    key_dir = (0.45 * right + 0.65 * up - 0.60 * fwd)
    key_dir /= np.linalg.norm(key_dir)
    fill_dir = (-0.65 * right + 0.25 * up - 0.50 * fwd)
    fill_dir /= np.linalg.norm(fill_dir)

    for tri in tris:
        i0, i1, i2 = int(tri[0]), int(tri[1]), int(tri[2])
        z0, z1, z2 = cz[i0], cz[i1], cz[i2]
        if z0 <= 0.005 or z1 <= 0.005 or z2 <= 0.005:
            continue
        x0, y0 = sx[i0], sy[i0]
        x1, y1 = sx[i1], sy[i1]
        x2, y2 = sx[i2], sy[i2]

        # Backface cull in screen space (CCW front faces have negative signed area in Y-down screen space)
        area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0)
        if area >= -1e-5:
            continue

        min_x = max(0, int(math.floor(min(x0, x1, x2))))
        max_x = min(w - 1, int(math.ceil(max(x0, x1, x2))))
        min_y = max(0, int(math.floor(min(y0, y1, y2))))
        max_y = min(h - 1, int(math.ceil(max(y0, y1, y2))))
        if min_x > max_x or min_y > max_y:
            continue

        # Flat PSX lighting per face
        fn = np.cross(verts[i1] - verts[i0], verts[i2] - verts[i0])
        fn_len = float(np.linalg.norm(fn))
        if fn_len < 1e-12:
            continue
        fn /= fn_len
        nd_k = max(0.0, float(np.dot(fn, key_dir)))
        nd_f = max(0.0, float(np.dot(fn, fill_dir)))
        # Warm key + cool fill + modest ambient so dark recessed bores stay ultra-dark!
        light_r = 0.28 + 0.72 * nd_k + 0.20 * nd_f
        light_g = 0.28 + 0.68 * nd_k + 0.23 * nd_f
        light_b = 0.30 + 0.62 * nd_k + 0.28 * nd_f

        xs = np.arange(min_x, max_x + 1, dtype=np.float64)[None, :] + 0.5
        ys = np.arange(min_y, max_y + 1, dtype=np.float64)[:, None] + 0.5

        w0 = ((x1 - xs) * (y2 - ys) - (y1 - ys) * (x2 - xs)) / area
        w1 = ((x2 - xs) * (y0 - ys) - (y2 - ys) * (x0 - xs)) / area
        w2 = 1.0 - w0 - w1
        mask = (w0 >= -1e-5) & (w1 >= -1e-5) & (w2 >= -1e-5)
        if not np.any(mask):
            continue

        # Perspective-correct depth and UV interpolation
        iz = w0 * inv_z[i0] + w1 * inv_z[i1] + w2 * inv_z[i2]
        z_pix = (1.0 / np.maximum(iz, 1e-9)).astype(np.float32)

        sub_z = zbuf[min_y : max_y + 1, min_x : max_x + 1]
        hit = mask & (z_pix < sub_z)
        if not np.any(hit):
            continue

        sub_z[hit] = z_pix[hit]

        u_num = w0 * (uvs[i0, 0] * inv_z[i0]) + w1 * (uvs[i1, 0] * inv_z[i1]) + w2 * (uvs[i2, 0] * inv_z[i2])
        v_num = w0 * (uvs[i0, 1] * inv_z[i0]) + w1 * (uvs[i1, 1] * inv_z[i1]) + w2 * (uvs[i2, 1] * inv_z[i2])
        u_pix = (u_num[hit] * z_pix[hit]) % 1.0
        v_pix = (v_num[hit] * z_pix[hit]) % 1.0

        # Nearest-neighbor PSX texture sampling!
        tx = np.clip((u_pix * tw).astype(np.int32), 0, tw - 1)
        ty = np.clip((v_pix * th).astype(np.int32), 0, th - 1)
        c = tex_rgb[ty, tx].astype(np.float32)
        c[:, 0] = np.clip(c[:, 0] * light_r, 0, 255)
        c[:, 1] = np.clip(c[:, 1] * light_g, 0, 255)
        c[:, 2] = np.clip(c[:, 2] * light_b, 0, 255)

        sub_fb = fb[min_y : max_y + 1, min_x : max_x + 1]
        sub_fb[hit] = c.astype(np.uint8)

    return fb


def render_pistol_4views(md3_path: Path, tga_path: Path, spec: dict, resolved_bores: list, out_png: Path):
    """Render 2x2 high-res multi-angle inspection sheet from the actual exported MD3 + TGA."""
    tex_rgb = load_tga_topdown(tga_path)
    v0, n0, uv0, t0, tags0, _ = read_md3_frame(md3_path, 0)
    v39, n39, uv39, t39, tags39, _ = read_md3_frame(md3_path, 39)

    lo, hi = v0.min(axis=0), v0.max(axis=0)
    ctr = 0.5 * (lo + hi)
    span = float(np.linalg.norm(hi - lo))
    cyl_open = tags39["tag_cylinder"]

    pw, ph = 520, 380

    # 1. Left Side Profile (f0 rest) — camera on +Y looking toward -Y
    p1 = render_perspective_panel(
        v0, n0, uv0, t0, tex_rgb,
        cam_pos=ctr + np.array([0.0, span * 1.45, 0.01]),
        target=ctr,
        fov_deg=26.0, w=pw, h=ph,
    )
    draw_label(p1, 10, 10, "1. LEFT PROFILE (F0 REST)", (240, 226, 180), 2)

    # 2. Right 3/4 Perspective View (f0 rest) — camera on front-right-top
    p2 = render_perspective_panel(
        v0, n0, uv0, t0, tex_rgb,
        cam_pos=ctr + np.array([span * 0.85, -span * 1.05, span * 0.42]),
        target=ctr + np.array([0.02, 0.0, 0.01]),
        fov_deg=28.0, w=pw, h=ph,
    )
    draw_label(p2, 10, 10, "2. RIGHT 3/4 VIEW (F0 REST)", (240, 226, 180), 2)

    # 3. Muzzle Bore Close-Up (f0) — dynamically frame ALL 1/2/3/6 bores razor-sharp with slight 3/4 depth angle!
    b_xs = [b["x_face"] + 0.0018 for b in resolved_bores]
    b_ys = [b["y"] for b in resolved_bores]
    b_zs = [b["z"] for b in resolved_bores]
    max_rc = max(b["r_crown"] for b in resolved_bores)
    b_ctr = np.array([float(np.mean(b_xs)), 0.5 * (min(b_ys) + max(b_ys)), 0.5 * (min(b_zs) + max(b_zs))], dtype=np.float64)
    span_y = (max(b_ys) - min(b_ys)) + 2.0 * max_rc
    span_z = (max(b_zs) - min(b_zs)) + 2.0 * max_rc
    # Account for 520x380 aspect ratio so vertical stacks (ivory 3-bore, skeletor 2-bore) & hex cluster (rock 6-bore) fill frame cleanly!
    aspect = pw / float(ph)
    req_h = max(span_z * 1.55, (span_y * 1.55) / aspect, 0.044)
    fov_m = 26.0
    dist_m = max(0.115, (0.5 * req_h) / math.tan(math.radians(fov_m) * 0.5))
    # Slight off-axis angle (~11 deg Y, ~7 deg Z) shows BOTH all bore openings cleanly AND 3D recessed bore walls!
    n_bores = len(resolved_bores)
    yaw_frac = 0.16 if n_bores > 1 else 0.19
    pitch_frac = 0.10 if n_bores > 1 else 0.13
    p3 = render_perspective_panel(
        v0, n0, uv0, t0, tex_rgb,
        cam_pos=b_ctr + np.array([dist_m, dist_m * yaw_frac, dist_m * pitch_frac]),
        target=b_ctr + np.array([-0.010, 0.0, 0.0]),
        fov_deg=fov_m, w=pw, h=ph,
    )
    bore_lbl = f"3. MUZZLE BORES ({n_bores}-BORE)" if n_bores > 1 else "3. MUZZLE BORE (1-BORE)"
    draw_label(p3, 10, 10, bore_lbl, (170, 235, 255), 2)

    # 4. Open Animated Cylinder Frame (f39 breech_open) — rear-left 3/4 view clearly showing swung-out drum + all N chamber bores!
    p4 = render_perspective_panel(
        v39, n39, uv39, t39, tex_rgb,
        cam_pos=cyl_open + np.array([-0.215, 0.175, 0.085]),
        target=cyl_open + np.array([0.008, -0.012, -0.002]),
        fov_deg=33.0, w=pw, h=ph,
    )
    draw_label(p4, 10, 10, f"4. OPEN CYLINDER F39 ({spec['capacity']}-SHOT)", (255, 205, 130), 2)

    # Assemble 2x2 sheet with crisp header banner
    banner_h = 36
    pad = 4
    W = pw * 2 + pad * 3
    H = banner_h + ph * 2 + pad * 3
    sheet = np.full((H, W, 3), (12, 14, 18), dtype=np.uint8)
    header_txt = (
        f"{spec['code']} | {spec['label']} ({spec['source_file']}) | "
        f"{n_bores}-BORE | {spec['capacity']}-ROUND | {len(t0)} TRIS"
    )
    draw_label(sheet, 12, 12, header_txt, (250, 238, 196), 2)
    sheet[banner_h + pad : banner_h + pad + ph, pad : pad + pw] = p1
    sheet[banner_h + pad : banner_h + pad + ph, pw + pad * 2 : pw * 2 + pad * 2] = p2
    sheet[banner_h + ph + pad * 2 : banner_h + ph * 2 + pad * 2, pad : pad + pw] = p3
    sheet[banner_h + ph + pad * 2 : banner_h + ph * 2 + pad * 2, pw + pad * 2 : pw * 2 + pad * 2] = p4
    sheet[0, :] = (72, 78, 92)
    sheet[-1, :] = (72, 78, 92)
    sheet[:, 0] = (72, 78, 92)
    sheet[:, -1] = (72, 78, 92)
    save_png(out_png, sheet)


# ---------------------------------------------------------------------------
# Multi-Barrel Bore & Motion Self-Verification
# ---------------------------------------------------------------------------
def _raycast_md3_bore(v0, uv0, t0, tex_rgb, bore_x_front, by, bz):
    ray_o = np.array([bore_x_front + 0.05, by, bz], dtype=np.float64)
    ray_d = np.array([-1.0, 0.0, 0.0], dtype=np.float64)
    best_t = 1e9
    best_uv = None
    for tri in t0:
        p0, p1, p2 = v0[tri[0]], v0[tri[1]], v0[tri[2]]
        e1, e2 = p1 - p0, p2 - p0
        h = np.cross(ray_d, e2)
        a = float(np.dot(e1, h))
        if abs(a) < 1e-12:
            continue
        f_inv = 1.0 / a
        s = ray_o - p0
        u = f_inv * float(np.dot(s, h))
        if u < -1e-6 or u > 1.0 + 1e-6:
            continue
        q = np.cross(s, e1)
        v_b = f_inv * float(np.dot(ray_d, q))
        if v_b < -1e-6 or u + v_b > 1.0 + 1e-6:
            continue
        t_hit = f_inv * float(np.dot(e2, q))
        if 0.0 < t_hit < best_t:
            best_t = t_hit
            best_uv = (1.0 - u - v_b) * uv0[tri[0]] + u * uv0[tri[1]] + v_b * uv0[tri[2]]
    if best_t >= 1e8:
        return None, None
    hit_x = ray_o[0] - best_t
    bore_depth = float(bore_x_front - hit_x)
    tx = int(np.clip((best_uv[0] % 1.0) * tex_rgb.shape[1], 0, tex_rgb.shape[1] - 1))
    ty = int(np.clip((best_uv[1] % 1.0) * tex_rgb.shape[0], 0, tex_rgb.shape[0] - 1))
    hit_luma = float(tex_rgb[ty, tx].mean())
    return bore_depth, hit_luma


def verify_pistol_export(md3_path: Path, tga_path: Path, spec: dict, resolved_bores: list):
    v0, n0, uv0, t0, tags0, sh = read_md3_frame(md3_path, 0)
    v39, _, _, _, tags39, _ = read_md3_frame(md3_path, 39)
    assert sh == f"skins/{spec['id']}.tga", f"Unexpected shader path {sh}"
    assert len(t0) <= MAX_TRIS, f"{spec['id']} exceeded triangle cap: {len(t0)} > {MAX_TRIS}"
    assert np.isfinite(v0).all() and np.isfinite(uv0).all(), f"{spec['id']} has NaNs"
    for req_tag in ("tag_origin", "tag_grip", "tag_muzzle", "tag_cylinder", "tag_load_slot"):
        assert req_tag in tags0, f"{spec['id']} missing {req_tag}"
    grip_err = float(np.linalg.norm(tags0["tag_grip"]))
    assert grip_err < 1e-4, f"{spec['id']} tag_grip not at origin: {grip_err}"
    cyl_motion = float(np.linalg.norm(tags39["tag_cylinder"] - tags0["tag_cylinder"]))
    assert cyl_motion > 0.04, f"{spec['id']} cylinder motion too small: {cyl_motion:.4f} m"

    tex_rgb = load_tga_topdown(tga_path)
    per_bore = []
    bore_centers_m = []
    for b in resolved_bores:
        x_front = b["x_face"] + 0.0018
        depth, luma = _raycast_md3_bore(v0, uv0, t0, tex_rgb, x_front, b["y"], b["z"])
        assert depth is not None, f"{spec['id']} bore '{b['name']}' ray missed entirely!"
        assert depth >= 0.030, f"{spec['id']} bore '{b['name']}' shallow/blocked! depth={depth:.4f} m"
        assert luma <= 32.0, f"{spec['id']} bore '{b['name']}' center not dark! luma={luma:.1f}"
        center_xyz = [round(float(x_front), 5), round(float(b["y"]), 5), round(float(b["z"]), 5)]
        bore_centers_m.append(center_xyz)
        per_bore.append(
            {
                "name": b["name"],
                "center_m": center_xyz,
                "radius_m": round(float(b["r_bore"]), 5),
                "crown_radius_m": round(float(b["r_crown"]), 5),
                "depth_m": round(float(depth), 4),
                "center_luma": round(float(luma), 1),
            }
        )

    min_depth = min(pb["depth_m"] for pb in per_bore)
    max_luma = max(pb["center_luma"] for pb in per_bore)
    muzz = tags0["tag_muzzle"]
    return {
        "tris": int(len(t0)),
        "verts": int(len(v0)),
        "cylinder_swing_m": round(cyl_motion, 4),
        "bore_count": len(per_bore),
        "bore_centers_m": bore_centers_m,
        "per_bore": per_bore,
        "bore_depth_m": round(min_depth, 4),
        "bore_center_luma": round(max_luma, 1),
        "bounds_md3_min": [round(float(x), 4) for x in v0.min(axis=0)],
        "bounds_md3_max": [round(float(x), 4) for x in v0.max(axis=0)],
        "tag_muzzle_md3": [round(float(x), 5) for x in muzz],
        "tag_cylinder_rest_md3": [round(float(x), 5) for x in tags0["tag_cylinder"]],
        "tag_cylinder_open_md3": [round(float(x), 5) for x in tags39["tag_cylinder"]],
        "tag_load_slot_open_md3": [round(float(x), 5) for x in tags39["tag_load_slot"]],
    }


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def build_all():
    MODELS_DIR.mkdir(parents=True, exist_ok=True)
    SKINS_DIR.mkdir(parents=True, exist_ok=True)
    RENDERS_DIR.mkdir(parents=True, exist_ok=True)

    entries = []
    for spec in PISTOL_SPECS:
        src_path = SRC_DIR / spec["source_file"]
        n_bores = len(spec["bores"])
        print(f"\n=== Building {spec['code']} {spec['id']} ({spec['source_file']}, {n_bores}-bore, {spec['capacity']}-shot) ===")
        v_raw, uv_raw, f_raw, src_tex = load_glb(src_path)
        v_aligned, cyl_anchor, muzz_z = align_vertices(v_raw, spec)
        resolved_bores = resolve_bores(v_aligned, f_raw, spec)
        for rb in resolved_bores:
            print(
                f"  bore '{rb['name']}': x_face={rb['x_face']:.5f} y={rb['y']*1000:+5.1f}mm "
                f"z={rb['z']*1000:5.1f}mm r_bore={rb['r_bore']*1000:.1f}mm r_crown={rb['r_crown']*1000:.1f}mm ({rb['rim_style']})"
            )

        # Build 256x256 RGB555 + 4x4 Bayer TGA skin with matching dark bore rings baked on muzzle cap
        skin_rel = f"skins/{spec['id']}.tga"
        skin_path = OUT_DIR / skin_rel
        build_psx_pistol_skin(src_tex, spec, skin_path, v_aligned, uv_raw, f_raw, resolved_bores)

        # Build mechanism first so we know exact triangle budget remaining for receiver
        est_muzzle = np.array([float(v_aligned[:, 0].max()) + 0.0018, 0.0, muzz_z], dtype=np.float64)
        mech_surfs, tags, clips, mech_meta = build_pistol_mechanism(spec, cyl_anchor, est_muzzle)
        mech_tris = sum(len(s[2]) for s in mech_surfs)
        bore_tris_est = sum((7 if b["lean"] else 11) * b["segs"] for b in resolved_bores)
        # Reserve exact frame rails (48 tris) + all bore assemblies + tiny safety buffer
        max_recv_tris = max(450, MAX_TRIS - mech_tris - bore_tris_est - 64)

        recv_p, recv_n, recv_uv, recv_t, muzzle_tip = carve_receiver_and_muzzle(
            v_aligned,
            uv_raw,
            f_raw,
            cyl_anchor,
            spec["r_out"],
            spec["drum_len"],
            resolved_bores,
            max_recv_tris,
        )
        # Re-sync tags with exact carved muzzle_tip
        mech_surfs, tags, clips, mech_meta = build_pistol_mechanism(spec, cyl_anchor, muzzle_tip)

        # Assemble MD3 surfaces (all sharing the single 256x256 RGB555+Bayer TGA skin!)
        md3_surfaces = [
            ("weapon_body", skin_rel, recv_uv, recv_t, [(recv_p, recv_n)]),
        ]
        for sname, suv, stri, sframes in mech_surfs:
            md3_surfaces.append((sname, skin_rel, suv, stri, sframes))

        model_rel = f"models/{spec['id']}.md3"
        model_path = OUT_DIR / model_rel
        write_md3_animated(model_path, md3_surfaces, tags, NUM_FRAMES)

        # Verify exported MD3 + ALL bore depths/lumas + cylinder motion
        metrics = verify_pistol_export(model_path, skin_path, spec, resolved_bores)
        print(
            f"  OK: tris={metrics['tris']} (recv={len(recv_t)}, mech={mech_tris}), "
            f"bores={metrics['bore_count']} min_depth={metrics['bore_depth_m']*1000:.1f}mm "
            f"(max_luma={metrics['bore_center_luma']}), cyl_swing={metrics['cylinder_swing_m']*1000:.1f}mm"
        )

        # Render 4-angle view sheet from the ACTUAL exported MD3 + TGA
        render_rel = f"renders/{spec['id']}_views.png"
        render_path = OUT_DIR / render_rel
        render_pistol_4views(model_path, skin_path, spec, resolved_bores, render_path)

        entries.append(
            {
                "code": spec["code"],
                "slot_id": spec["id"],
                "id": spec["id"],
                "slug": spec["slug"],
                "label": spec["label"],
                "class": "pistol",
                "source_file": spec["source_file"],
                "source_path": str(src_path),
                "source_sha256": sha256_file(src_path),
                "balance_slot_match": spec["balance_slot_match"],
                "capacity": spec["capacity"],
                "bore_count": metrics["bore_count"],
                "bore_centers_m": metrics["bore_centers_m"],
                "model": model_rel,
                "skins": [skin_rel],
                "render_views": render_rel,
                "frames": NUM_FRAMES,
                "fps": FPS,
                "clips": clips,
                "tags": [t[0] for t in tags],
                "surfaces": [s[0] for s in md3_surfaces],
                "triangles": metrics["tris"],
                "vertices": metrics["verts"],
                "length_m": round(metrics["bounds_md3_max"][0] - metrics["bounds_md3_min"][0], 4),
                "mechanism": mech_meta,
                "muzzle_bore": {
                    "bore_count": metrics["bore_count"],
                    "bore_centers_m": metrics["bore_centers_m"],
                    "radius_m": spec["bore_r"],
                    "depth_m": metrics["bore_depth_m"],
                    "center_luma": metrics["bore_center_luma"],
                    "tag_muzzle_md3": metrics["tag_muzzle_md3"],
                    "bores": metrics["per_bore"],
                },
                "bounds_md3_min": metrics["bounds_md3_min"],
                "bounds_md3_max": metrics["bounds_md3_max"],
                "cylinder_swing_m": metrics["cylinder_swing_m"],
                "md3_sha256": sha256_file(model_path),
                "skin_sha256": sha256_file(skin_path),
            }
        )

    meta = {
        "schema": "vesper_protogun_pistols_v2",
        "source_dir": str(SRC_DIR),
        "style": "psx_saturn_md3_rgb555_bayer4x4",
        "md3_scale_units_per_m": MD3_SCALE,
        "coordinate_convention": "MD3 (+X fwd, +Y left, +Z up) -> Native (+X right, +Y up, -Z fwd)",
        "capacities_matched_from_balance": [4, 5, 6, 8, 10, 12],
        "count": len(entries),
        "retired_pistols": RETIRED_PISTOLS,
        "omitted_rifles": OMITTED_RIFLES,
        "pistols": entries,
    }
    meta_path = OUT_DIR / "meta_pistols.json"
    meta_path.write_text(json.dumps(meta, indent=2) + "\n", encoding="utf-8")
    print(f"\nWrote {meta_path} ({len(entries)} pistols built & verified).")


if __name__ == "__main__":
    build_all()
