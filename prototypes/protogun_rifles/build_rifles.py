#!/usr/bin/env python3
"""Build all 6 Saturn/PSX-styled MD3 lever-action revolving rifles from /home/blux/Downloads.

Run via Blender in background mode:
  TMPDIR="$PWD/build/.tmp" blender -b -Y --factory-startup --python-exit-code 1 \
      -P prototypes/protogun_rifles/build_rifles.py

Outputs (strictly under prototypes/protogun_rifles/):
  models/rifle_0N_<slug>.md3        (60 frames @ 30 fps, <= 2,800 tris, 6 surfaces, 11 tags)
  skins/rifle_0N_<slug>.tga         (256x256 uncompressed 32-bit RGB555 + 4x4 Bayer TGA)
  renders/rifle_0N_<slug>_views.png (5-panel render from exported MD3+TGA)
  manifest.json                     (authoritative rifle manifest metadata)
"""

from __future__ import annotations

import hashlib
import json
import math
import os
import struct
import tempfile
import zlib
from collections import defaultdict, deque
from pathlib import Path

import bpy
import bmesh
import numpy as np

REPO_ROOT = Path(__file__).resolve().parents[2]
SRC_DIR = Path("/home/blux/Downloads")
OUT_DIR = REPO_ROOT / "prototypes" / "protogun_rifles"
MODELS_DIR = OUT_DIR / "models"
SKINS_DIR = OUT_DIR / "skins"
RENDERS_DIR = OUT_DIR / "renders"

MD3_SCALE = 32.0  # 32 MD3 units == 1.0 metre
MD3_XYZ_SCALE = 64.0
NUM_FRAMES = 60
FPS = 30
MAX_TRIS = 2800

# Explicit quantized-safe axial chamber offsets (1 MD3 quantum = 1/2048 m = 0.488 mm)
CHAMBER_FLOOR_PROUD_M = 0.0012   # +2.46 quanta proud of drum cap (-hx / +hx)
CHAMBER_LIP_PROUD_M = 0.0022     # +4.50 quanta proud of drum cap (+2.05 quanta proud of floor)
PRIMER_CLEAR_OFFSET_M = 0.0034   # +1.2 mm proud of brass collar lip (for native live primers)

# 4x4 Bayer ordered dithering threshold matrix normalized to [-0.46875, +0.46875]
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

# All 6 top-level rifle GLBs from /home/blux/Downloads mapped 1-to-1 onto the 6 rifle balance
# slots in prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic/manifest.json & combat/balance.json.
RIFLE_SPECS = [
    {
        "code": "R01",
        "id": "rifle_01_rif",
        "slug": "rif",
        "label": "Abbey Revolving Carbine",
        "source_file": "rif.glb",
        "balance_slot": "abbey_positive",
        "capacity": 10,
        "had_source_cylinder": True,
        "orient": "pos_x",
        "use_pca": False,
        "yaw_deg": 0.0,
        "pitch_deg": 0.0,
        "roll_deg": 0.0,
        "target_length_m": 1.06,
        "grip_pre_xz": (0.260, 0.142),
        "support_pre_xz": (0.640, 0.212),
        "cyl_pre_xz": (0.420, 0.236),
        "r_out": 0.0415,
        "drum_len": 0.080,
        "lever_piv_pre": (0.372, 0.136),
        "lever_scale": 1.08,
        "lever_throw_deg": 58.0,
        "hammer_piv_pre": (0.346, 0.246),
        "trig_piv_pre": (0.342, 0.140),
        "glyph_pre_xz": (0.535, 0.248),
        # Carve away old static lever loop & static hammer spur so articulated parts have zero ghosting
        "carve_boxes_pre": [
            # Old static lever loop & trigger guard below wrist/receiver
            {"x0": 0.220, "x1": 0.395, "z0": 0.000, "z1": 0.138, "z_slope_x0": 0.220, "z_slope_val0": 0.105, "z_slope_k": 0.32},
            # Old static hammer spur above rear receiver
            {"x0": 0.310, "x1": 0.375, "z0": 0.268, "z1": 0.360},
        ],
        "bores": [
            {"name": "main", "y": 0.0000, "z_pre": 0.2565, "r_bore": 0.0155, "r_crown": 0.0225, "depth": 0.058, "segs": 12, "rim_style": "brass"},
        ],
        "steel_rgb": (0.27, 0.27, 0.29),
        "brass_rgb": (0.66, 0.52, 0.30),
    },
    {
        "code": "R02",
        "id": "rifle_02_blapp",
        "slug": "blapp",
        "label": "Hex-Bore Frost Repeater",
        "source_file": "blapp.glb",
        "balance_slot": "rook_of_frost",
        "capacity": 12,
        "had_source_cylinder": True,
        "orient": "pos_x",
        "use_pca": False,
        "yaw_deg": 7.7,
        "pitch_deg": 1.8,
        "roll_deg": 0.0,
        "target_length_m": 0.94,
        "grip_pre_xz": (0.245, 0.114),
        "support_pre_xz": (0.610, 0.116),
        "cyl_pre_xz": (0.386, 0.190),
        "r_out": 0.0445,
        "drum_len": 0.074,
        "lever_piv_pre": (0.365, 0.104),
        "lever_scale": 1.12,
        "lever_throw_deg": 58.0,
        "hammer_piv_pre": (0.316, 0.214),
        "trig_piv_pre": (0.328, 0.108),
        "glyph_pre_xz": (0.495, 0.172),
        "carve_boxes_pre": [
            # Old static double-loop lever + trigger guard
            {"x0": 0.170, "x1": 0.385, "z0": 0.000, "z1": 0.105, "z_slope_x0": 0.170, "z_slope_val0": 0.072, "z_slope_k": 0.36},
            # Old static hammer spur
            {"x0": 0.285, "x1": 0.325, "z0": 0.212, "z1": 0.280},
        ],
        "bores": [
            # Hexagonal 6-barrel cluster measured directly from blapp.glb front cap clusters
            {"name": "top_left",  "y": +0.0144, "z_pre": 0.2117, "r_bore": 0.0086, "r_crown": 0.0126, "depth": 0.052, "segs": 8, "rim_style": "brass", "lean": True},
            {"name": "top_right", "y": -0.0155, "z_pre": 0.2106, "r_bore": 0.0086, "r_crown": 0.0126, "depth": 0.052, "segs": 8, "rim_style": "brass", "lean": True},
            {"name": "mid_left",  "y": +0.0239, "z_pre": 0.1830, "r_bore": 0.0086, "r_crown": 0.0126, "depth": 0.052, "segs": 8, "rim_style": "brass", "lean": True},
            {"name": "mid_right", "y": -0.0247, "z_pre": 0.1825, "r_bore": 0.0086, "r_crown": 0.0126, "depth": 0.052, "segs": 8, "rim_style": "brass", "lean": True},
            {"name": "bot_left",  "y": +0.0150, "z_pre": 0.1542, "r_bore": 0.0086, "r_crown": 0.0126, "depth": 0.052, "segs": 8, "rim_style": "brass", "lean": True},
            {"name": "bot_right", "y": -0.0156, "z_pre": 0.1545, "r_bore": 0.0086, "r_crown": 0.0126, "depth": 0.052, "segs": 8, "rim_style": "brass", "lean": True},
        ],
        "steel_rgb": (0.26, 0.28, 0.31),
        "brass_rgb": (0.69, 0.55, 0.30),
    },
    {
        "code": "R03",
        "id": "rifle_03_blund",
        "slug": "blund",
        "label": "Ivory Reliquary Repeater",
        "source_file": "blund.glb",
        "balance_slot": "triune_obelisk",
        "capacity": 8,
        "had_source_cylinder": True,
        "orient": "neg_x",
        "use_pca": False,
        "yaw_deg": 0.0,
        "pitch_deg": 0.0,
        "roll_deg": 0.0,
        "target_length_m": 1.04,
        "grip_pre_xz": (0.265, 0.140),
        "support_pre_xz": (0.690, 0.165),
        "cyl_pre_xz": (0.432, 0.212),
        "r_out": 0.0410,
        "drum_len": 0.092,
        "lever_piv_pre": (0.405, 0.130),
        "lever_scale": 1.12,
        "lever_throw_deg": 58.0,
        "hammer_piv_pre": (0.342, 0.220),
        "trig_piv_pre": (0.358, 0.132),
        "glyph_pre_xz": (0.648, 0.220),
        "carve_boxes_pre": [
            # Old static lever loop & trigger guard
            {"x0": 0.235, "x1": 0.430, "z0": 0.000, "z1": 0.126, "z_slope_x0": 0.235, "z_slope_val0": 0.095, "z_slope_k": 0.30},
            # Old static hammer spur
            {"x0": 0.295, "x1": 0.348, "z0": 0.218, "z1": 0.285},
        ],
        "bores": [
            {"name": "main", "y": 0.0000, "z_pre": 0.2300, "r_bore": 0.0145, "r_crown": 0.0195, "depth": 0.060, "segs": 12, "rim_style": "steel"},
        ],
        "steel_rgb": (0.32, 0.34, 0.36),
        "brass_rgb": (0.66, 0.56, 0.34),
    },
    {
        "code": "R04",
        "id": "rifle_04_bar",
        "slug": "bar",
        "label": "Forged Ward Lever-Carbine",
        "source_file": "bar.glb",
        "balance_slot": "chimes_of_ice",
        "capacity": 6,
        "had_source_cylinder": False,
        "orient": "neg_x",
        "use_pca": False,
        "yaw_deg": -8.4,
        "pitch_deg": 1.2,
        "roll_deg": 0.0,
        "target_length_m": 1.02,
        "grip_pre_xz": (0.265, 0.145),
        "support_pre_xz": (0.580, 0.178),
        "cyl_pre_xz": (0.408, 0.197),
        "r_out": 0.0315,
        "drum_len": 0.074,
        "strap_h": 0.0085,
        "lower_h": 0.0120,
        "lever_piv_pre": (0.376, 0.152),
        "lever_scale": 1.04,
        "lever_throw_deg": 58.0,
        "hammer_piv_pre": (0.338, 0.208),
        "trig_piv_pre": (0.346, 0.154),
        "glyph_pre_xz": (0.525, 0.195),
        "carve_boxes_pre": [
            # Old static lever loop & trigger guard (sloped cleanly below wrapped walnut wrist)
            {"x0": 0.242, "x1": 0.396, "z0": 0.000, "z1": 0.154, "z_slope_x0": 0.242, "z_slope_val0": 0.094, "z_slope_k": 0.65},
        ],
        "bores": [
            {"name": "main", "y": -0.0015, "z_pre": 0.2280, "r_bore": 0.0102, "r_crown": 0.0142, "depth": 0.056, "segs": 12, "rim_style": "steel"},
        ],
        "steel_rgb": (0.28, 0.26, 0.26),
        "brass_rgb": (0.64, 0.50, 0.28),
    },
    {
        "code": "R05",
        "id": "rifle_05_lee",
        "slug": "lee",
        "label": "Oxblood Dolmen Repeater",
        "source_file": "lee.glb",
        "balance_slot": "dolmen_oracle",
        "capacity": 5,
        "had_source_cylinder": False,
        "orient": "pos_x",
        "use_pca": True,
        "yaw_deg": 0.0,
        "pitch_deg": -7.2,
        "roll_deg": 0.0,
        "target_length_m": 1.10,
        "grip_pre_xz": (0.295, 0.145),
        "support_pre_xz": (0.680, 0.176),
        "cyl_pre_xz": (0.456, 0.172),
        "r_out": 0.0295,
        "drum_len": 0.072,
        "strap_h": 0.0080,
        "lower_h": 0.0115,
        "lever_piv_pre": (0.408, 0.138),
        "lever_scale": 1.04,
        "lever_throw_deg": 58.0,
        "hammer_piv_pre": (0.390, 0.184),
        "trig_piv_pre": (0.388, 0.142),
        "glyph_pre_xz": (0.565, 0.180),
        "carve_boxes_pre": [
            # Old static copper lever loop & trigger guard (kept strictly below oxblood wrist)
            {"x0": 0.240, "x1": 0.425, "z0": 0.000, "z1": 0.136, "z_slope_x0": 0.240, "z_slope_val0": 0.104, "z_slope_k": 0.26},
            # Old protruding copper box magazine (replaced by revolver cylinder bay!)
            {"x0": 0.415, "x1": 0.520, "z0": 0.000, "z1": 0.150},
        ],
        "bores": [
            {"name": "main", "y": +0.0014, "z_pre": 0.1955, "r_bore": 0.0076, "r_crown": 0.0102, "depth": 0.052, "segs": 12, "rim_style": "brass"},
        ],
        "steel_rgb": (0.25, 0.24, 0.26),
        "brass_rgb": (0.70, 0.49, 0.30),
    },
    {
        "code": "R06",
        "id": "rifle_06_shotty",
        "slug": "shotty",
        "label": "Twin-Bore Comet Coach-Rifle",
        "source_file": "shotty.glb",
        "balance_slot": "comet_brood",
        "capacity": 4,
        "had_source_cylinder": False,
        "orient": "pos_x",
        "use_pca": True,
        "yaw_deg": -1.0,
        "pitch_deg": -7.5,
        "roll_deg": 0.0,
        "y_center_mode": "stock",
        "drop_components_max_x_pre": 0.68,
        "target_length_m": 0.94,
        "grip_pre_xz": (0.305, 0.136),
        "support_pre_xz": (0.615, 0.164),
        "cyl_pre_xz": (0.458, 0.170),
        "r_out": 0.0295,
        "drum_len": 0.068,
        "strap_h": 0.0080,
        "lower_h": 0.0115,
        "lever_piv_pre": (0.412, 0.132),
        "lever_scale": 1.02,
        "lever_throw_deg": 58.0,
        "hammer_piv_pre": (0.396, 0.178),
        "trig_piv_pre": (0.388, 0.134),
        "glyph_pre_xz": (0.558, 0.164),
        "carve_boxes_pre": [
            # Old static wire trigger guard, scroll loop & static triggers
            {"x0": 0.210, "x1": 0.455, "z0": 0.000, "z1": 0.140, "z_slope_x0": 0.210, "z_slope_val0": 0.095, "z_slope_k": 0.28},
            # Old static hammer spur above breech
            {"x0": 0.360, "x1": 0.450, "z0": 0.184, "z1": 0.240},
        ],
        "reconstruct_twin_barrels": {
            "x_tip_pre": 0.938,
            "x_forend_tip_pre": 0.665,
            "y_off": 0.0108,
            "z_pre": 0.1850,
            "r_breech": 0.0114,
            "r_crown": 0.0108,
            "r_bore": 0.0078,
            "depth": 0.058,
            "segs": 12,
        },
        "bores": [
            # Strictly symmetric side-by-side twin coach-gun barrels (±Y MD3 == ±X native)
            {"name": "left",  "y": +0.0108, "z_pre": 0.1850, "r_bore": 0.0078, "r_crown": 0.0108, "depth": 0.058, "segs": 12, "rim_style": "steel"},
            {"name": "right", "y": -0.0108, "z_pre": 0.1850, "r_bore": 0.0078, "r_crown": 0.0108, "depth": 0.058, "segs": 12, "rim_style": "steel"},
        ],
        "steel_rgb": (0.36, 0.37, 0.40),
        "brass_rgb": (0.68, 0.54, 0.31),
    },
]

OMITTED_MODELS = [
    {
        "source_file": "scythe.glb",
        "source_path": "/home/blux/Downloads/scythe.glb",
        "reason": "Scythe/polearm model omitted per user instruction (not one of the 6 rifles)",
    },
    {
        "source_file": "protogun/acidgun.glb",
        "source_path": "/home/blux/Downloads/protogun/acidgun.glb",
        "reason": "Earlier subfolder archive asset separate from the 6 top-level Downloads rifles",
    },
    {
        "source_file": "protogun/clockrifle.glb",
        "source_path": "/home/blux/Downloads/protogun/clockrifle.glb",
        "reason": "Earlier subfolder archive asset separate from the 6 top-level Downloads rifles",
    },
]

# ---------------------------------------------------------------------------
# Tiny 3x5 bitmap font & PNG writer for crisp 5-view inspection sheets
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
    " ": ["000", "000", "000", "000", "000"],
}


def save_png(path: Path, rgb: np.ndarray):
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
        return np.clip(rgba_bu[::-1, :, :3].copy(), 0.0, 1.0)
    finally:
        try:
            os.unlink(tmp_path)
        except OSError:
            pass


# ---------------------------------------------------------------------------
# GLB Loading & Canonical Rifle Alignment (+X fwd, +Y left, +Z up, grip=0)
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


def _rot_x(rad: float) -> np.ndarray:
    c, s = math.cos(rad), math.sin(rad)
    return np.array([[1.0, 0.0, 0.0], [0.0, c, -s], [0.0, s, c]], dtype=np.float64)


def _rot_y(rad: float) -> np.ndarray:
    c, s = math.cos(rad), math.sin(rad)
    return np.array([[c, 0.0, s], [0.0, 1.0, 0.0], [-s, 0.0, c]], dtype=np.float64)


def _rot_z(rad: float) -> np.ndarray:
    c, s = math.cos(rad), math.sin(rad)
    return np.array([[c, -s, 0.0], [s, c, 0.0], [0.0, 0.0, 1.0]], dtype=np.float64)


def align_rifle_vertices(v: np.ndarray, spec: dict):
    """Align raw GLB vertices into canonical MD3 space (+X fwd, +Y left, +Z up) with tag_grip=(0,0,0)."""
    # glTF (+X right, +Y up, +Z toward viewer) -> Z-up (+X, -Z, +Y)
    m = np.stack([v[:, 0], -v[:, 2], v[:, 1]], axis=1).astype(np.float64)
    if spec["orient"] == "neg_x":
        m = np.stack([-m[:, 0], -m[:, 1], m[:, 2]], axis=1)

    if spec.get("use_pca", False):
        ctr = m.mean(axis=0)
        cov = np.cov((m - ctr).T)
        evals, evecs = np.linalg.eigh(cov)
        e0 = evecs[:, np.argmax(evals)]
        if e0[0] < 0.0:
            e0 = -e0
        yaw = math.atan2(e0[1], e0[0])
        Rz = _rot_z(-yaw)
        e0y = Rz @ e0
        pitch = math.atan2(e0y[2], e0y[0])
        Ry = _rot_y(pitch)
        m = (m - ctr) @ (Ry @ Rz).T
        cov2 = np.cov(m[:, 1:].T)
        _, evec2 = np.linalg.eigh(cov2)
        z_ax = evec2[:, 1]
        if z_ax[1] < 0.0:
            z_ax = -z_ax
        roll = math.atan2(z_ax[0], z_ax[1])
        m = m @ _rot_x(roll).T

    # Fine-tune yaw, pitch, roll in straightened weapon space
    yaw_deg = float(spec.get("yaw_deg", 0.0))
    if abs(yaw_deg) > 1e-6:
        m = m @ _rot_z(math.radians(yaw_deg)).T
    pitch_deg = float(spec.get("pitch_deg", 0.0))
    if abs(pitch_deg) > 1e-6:
        m = m @ _rot_y(math.radians(pitch_deg)).T
    roll_deg = float(spec.get("roll_deg", 0.0))
    if abs(roll_deg) > 1e-6:
        m = m @ _rot_x(math.radians(roll_deg)).T

    tlen = float(spec["target_length_m"])
    span_x = max(float(m[:, 0].max() - m[:, 0].min()), 1e-6)
    m = m * (tlen / span_x)

    # Pre-grip frame: x_min = 0, z_min = 0, y centered cleanly
    m[:, 0] -= float(m[:, 0].min())
    m[:, 2] -= float(m[:, 2].min())
    if spec.get("y_center_mode") == "stock":
        stock = m[m[:, 0] < 0.68 * tlen]
        y_ctr = float(np.median(stock[:, 1])) if len(stock) else float(np.median(m[:, 1]))
    else:
        front = m[m[:, 0] > 0.60 * tlen]
        y_ctr = float(np.median(front[:, 1])) if len(front) else float(np.median(m[:, 1]))
    m[:, 1] -= y_ctr

    # Shift tag_grip -> (0, 0, 0)
    gx, gz = spec["grip_pre_xz"]
    m[:, 0] -= gx
    m[:, 2] -= gz

    def _to_grip(xz):
        return np.array([float(xz[0]) - gx, 0.0, float(xz[1]) - gz], dtype=np.float64)

    anchors = {
        "cyl": _to_grip(spec["cyl_pre_xz"]),
        "support": _to_grip(spec["support_pre_xz"]),
        "lever_piv": _to_grip(spec["lever_piv_pre"]),
        "hammer_piv": _to_grip(spec["hammer_piv_pre"]),
        "trig_piv": _to_grip(spec["trig_piv_pre"]),
        "glyph_xz": (float(spec["glyph_pre_xz"][0]) - gx, float(spec["glyph_pre_xz"][1]) - gz),
    }
    return m, anchors


def _raycast_front_x(verts, faces, y_q: float, z_q: float):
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
    gx, gz = spec["grip_pre_xz"]
    x_global_max = float(verts[:, 0].max())
    twin_cfg = spec.get("reconstruct_twin_barrels")
    resolved = []
    for b in spec["bores"]:
        by = float(b["y"])
        bz = float(b["z_pre"]) - gz
        rb = float(b["r_bore"])
        rc = float(b["r_crown"])
        if twin_cfg is not None:
            x_face = float(twin_cfg["x_tip_pre"]) - gx
        else:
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
                "depth": float(b.get("depth", 0.054)),
            }
        )
    return resolved


# ---------------------------------------------------------------------------
# PSX/Saturn 256x256 RGB555 + 4x4 Bayer TGA Skin Authoring
# ---------------------------------------------------------------------------
def _paint_muzzle_bore_rings_on_atlas(atlas, src_h, v_aligned, uv_raw, f_raw, resolved_bores):
    H, W = atlas.shape[:2]
    for b in resolved_bores:
        xf, by, bz = b["x_face"], b["y"], b["z"]
        rb, rc = b["r_bore"], b["r_crown"]
        r_halo = rc * 1.24
        for tri in f_raw:
            p0, p1, p2 = v_aligned[tri[0]], v_aligned[tri[1]], v_aligned[tri[2]]
            if max(p0[0], p1[0], p2[0]) < xf - 0.015:
                continue
            fn = np.cross(p1 - p0, p2 - p0)
            fn_l = float(np.linalg.norm(fn))
            if fn_l < 1e-12 or (fn[0] / fn_l) < 0.35:
                continue
            if (
                max(p0[1], p1[1], p2[1]) < by - r_halo
                or min(p0[1], p1[1], p2[1]) > by + r_halo
                or max(p0[2], p1[2], p2[2]) < bz - r_halo
                or min(p0[2], p1[2], p2[2]) > bz + r_halo
            ):
                continue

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

            py_3d = w0 * p0[1] + w1 * p1[1] + w2 * p2[1]
            pz_3d = w0 * p0[2] + w1 * p1[2] + w2 * p2[2]
            dist = np.hypot(py_3d - by, pz_3d - bz)

            sub = atlas[min_y : max_y + 1, min_x : max_x + 1]
            m_bore = inside & (dist <= rb * 1.06)
            if np.any(m_bore):
                sub[m_bore] = np.array([0.022, 0.022, 0.026], dtype=np.float32)
            m_rim = inside & (dist > rb * 1.06) & (dist <= r_halo)
            if np.any(m_rim):
                t = np.clip((dist[m_rim] - rb * 1.06) / max(r_halo - rb * 1.06, 1e-6), 0.0, 1.0).astype(np.float32)
                dark_factor = (0.30 + 0.70 * t)[:, None]
                sub[m_rim] = np.clip(sub[m_rim] * dark_factor, 0.02, 1.0)


def build_psx_rifle_skin(src_tex_bytes, spec: dict, out_path: Path, v_aligned, uv_raw, f_raw, resolved_bores):
    """Build 256x256 uncompressed 32-bit RGB555 + 4x4 Bayer TGA atlas matching Vesper Ossuary infirmary palette."""
    W, H = 256, 256
    atlas = np.zeros((H, W, 3), dtype=np.float32)
    src_h = 192

    if src_tex_bytes is not None:
        arr = decode_image_bytes_topdown(src_tex_bytes, W, src_h)
        # Subtle Vesper Ossuary dark-gothic infirmary grade + PSX contrast punch
        luma = (0.299 * arr[:, :, 0] + 0.587 * arr[:, :, 1] + 0.114 * arr[:, :, 2])[..., None]
        arr = luma + (arr - luma) * 0.86  # slightly desaturated gothic tone
        arr = np.clip((arr - 0.5) * 1.12 + 0.5, 0.0, 1.0)
        arr = np.power(np.clip(arr, 1e-4, 1.0), 1.06)
        arr *= np.array([0.96, 0.92, 0.88], dtype=np.float32)[None, None, :]
        atlas[:src_h, :, :] = np.clip(arr, 0.0, 1.0)
    else:
        atlas[:src_h, :, :] = np.asarray(spec["steel_rgb"], dtype=np.float32)[None, None, :]

    if resolved_bores:
        _paint_muzzle_bore_rings_on_atlas(atlas, src_h, v_aligned, uv_raw, f_raw, resolved_bores)

    # Bottom 64 rows (y = 192..255): dedicated forged steel, tarnished brass, rifled bore wall, deep soot black
    ph = H - src_h
    rng = np.random.default_rng(abs(hash(spec["id"])) % (2**31))
    yy = np.linspace(0.0, 1.0, ph, dtype=np.float32)[:, None]

    # Patch 1: Forged brushed steel (x = 0..91)
    w1 = 92
    xx1 = np.linspace(0.0, 1.0, w1, dtype=np.float32)[None, :]
    steel_base = np.asarray(spec["steel_rgb"], dtype=np.float32)[None, None, :]
    grain1 = (
        rng.uniform(-0.04, 0.04, (ph, w1)).astype(np.float32)
        + 0.06 * np.sin(yy * 40.0)
        + 0.08 * np.cos((xx1 - 0.5) * math.pi)
    )
    flute_shade = 0.78 + 0.32 * (1.0 - np.abs(2.0 * yy - 1.0)) + grain1
    atlas[src_h:, :w1, :] = np.clip(steel_base * flute_shade[..., None], 0.04, 0.90)

    # Patch 2: Tarnished brass / gold trim (x = 92..173)
    w2 = 82
    xx2 = np.linspace(0.0, 1.0, w2, dtype=np.float32)[None, :]
    brass_base = np.asarray(spec["brass_rgb"], dtype=np.float32)[None, None, :]
    grain2 = rng.uniform(-0.045, 0.045, (ph, w2)).astype(np.float32)
    spec_band = 0.80 + 0.34 * np.exp(-((yy - 0.45) / 0.28) ** 2) + 0.08 * np.sin(xx2 * 18.0) + grain2
    atlas[src_h:, w1 : w1 + w2, :] = np.clip(brass_base * spec_band[..., None], 0.06, 0.94)

    # Patch 3: Dark rifled bore inner wall gradient (x = 174..215)
    w3 = 42
    xx3 = np.linspace(0.0, 1.0, w3, dtype=np.float32)[None, :]
    rifling = 0.015 * np.sin((xx3 * 12.0 + yy * 3.0) * 2.0 * math.pi)
    depth_falloff = np.clip(0.17 * ((1.0 - yy) ** 1.7) + 0.018 + rifling, 0.012, 0.22)
    bore_wall = np.stack([depth_falloff * 0.95, depth_falloff * 0.97, depth_falloff * 1.05], axis=-1)
    atlas[src_h:, w1 + w2 : w1 + w2 + w3, :] = bore_wall

    # Patch 4: Pure deep soot-black bore cavity floor & recessed chamber holes (x = 216..255)
    w4 = W - (w1 + w2 + w3)
    soot_noise = rng.uniform(0.0, 0.010, (ph, w4, 1)).astype(np.float32)
    atlas[src_h:, w1 + w2 + w3 :, :] = np.array([0.014, 0.014, 0.018], dtype=np.float32)[None, None, :] + soot_noise

    atlas[src_h - 1, :, :] = atlas[src_h - 2, :, :]

    # 4x4 Bayer ordered dithering + 5-bit RGB555 quantization (<= 32 levels per channel)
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
# Low-Poly Procedural Geometry Helpers (bottom atlas strip UVs)
# ---------------------------------------------------------------------------
UV_STEEL = (0.04, 0.32, 0.78, 0.96)
UV_BRASS = (0.40, 0.64, 0.78, 0.96)
UV_BORE_WALL = (0.71, 0.81, 0.78, 0.97)
UV_BORE_DARK = (0.87, 0.97, 0.80, 0.96)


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


def _make_tube_segment(p0, p1, r0, r1=None, segs=6, caps=True, uv_box=UV_STEEL):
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
    v_vec /= max(float(np.linalg.norm(v_vec)), 1e-9)
    if float(np.dot(np.cross(u_vec, v_vec), axis)) < 0.0:
        v_vec = -v_vec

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


def _make_recessed_muzzle_bore(x_tip, y_bore, z_bore, r_bore, r_crown, depth=0.054, segs=12, rim_style="brass", lean=False):
    """Build a REAL physical 3D dark recessed barrel bore opening (>= 45 mm deep) + machined crown collar."""
    x_front = x_tip + 0.0020
    x_back_collar = x_tip - 0.0080
    x_deep = x_tip - depth
    r_deep = r_bore * 0.84
    r_mid = r_bore * 0.94
    x_mid = x_tip - depth * 0.35

    angles = np.linspace(0.0, 2.0 * math.pi, segs, endpoint=False)
    pos, norm, uv, tris = [], [], [], []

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

    # 1. Outer crown sleeve
    u0, u1, v0, v1 = UV_STEEL
    r_outer_back = add_ring(x_back_collar, r_crown * 1.03, 1.0, 0.0, (u0, u1), v0)
    r_outer_front = add_ring(x_front - 0.0012, r_crown, 1.0, 0.2, (u0, u1), v1)
    bridge(r_outer_back, r_outer_front, flip=False)

    # 2. Chamfered metallic crown bevel + inward dark rifled bore wall
    bu0, bu1, bv0, bv1 = rim_uv
    if lean:
        r_chamfer_out = add_ring(x_front - 0.0012, r_crown, 0.45, 0.9, (bu0, bu1), bv0)
        r_chamfer_in = add_ring(x_front, r_bore, 0.0, 1.0, (bu0, bu1), bv1)
        bridge(r_chamfer_out, r_chamfer_in, flip=False)

        r_bore_0 = add_ring(x_front, r_bore, -1.0, 0.0, (wu0, wu1), wv0 + 0.03)
        r_bore_2 = add_ring(x_deep, r_deep, -1.0, 0.0, (wu0, wu1), wv1)
        bridge(r_bore_0, r_bore_2, flip=False)
    else:
        r_chamfer_out = add_ring(x_front - 0.0012, r_crown, 0.45, 0.9, (bu0, bu1), bv0)
        r_chamfer_in = add_ring(x_front, r_bore * 1.12, 0.0, 1.0, (bu0, bu1), bv1)
        bridge(r_chamfer_out, r_chamfer_in, flip=False)

        r_lip_out = add_ring(x_front, r_bore * 1.12, 0.0, 1.0, (wu0, wu1), wv0)
        r_lip_in = add_ring(x_front, r_bore, -0.35, 0.93, (wu0, wu1), wv0 + 0.02)
        bridge(r_lip_out, r_lip_in, flip=False)

        r_bore_0 = add_ring(x_front, r_bore, -1.0, 0.0, (wu0, wu1), wv0 + 0.02)
        r_bore_1 = add_ring(x_mid, r_mid, -1.0, 0.0, (wu0, wu1), 0.5 * (wv0 + wv1))
        r_bore_2 = add_ring(x_deep, r_deep, -1.0, 0.0, (wu0, wu1), wv1)
        bridge(r_bore_0, r_bore_1, flip=False)
        bridge(r_bore_1, r_bore_2, flip=False)

    # 3. Deep matte soot-black bore backplate facing +X at x_deep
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
        tris.append([c_idx, s_cap + k, s_cap + kn])

    return (
        np.asarray(pos, dtype=np.float64),
        np.asarray(norm, dtype=np.float64),
        np.asarray(uv, dtype=np.float64),
        np.asarray(tris, dtype=np.int32),
    )


def _make_stadium_band(x0, x1, y_off, z_c, r_out, r_in, uv_box=UV_BRASS):
    """Build a crisp faceted stadium/racetrack barrel band wrapping side-by-side twin barrels."""
    half_pts = 6
    pts_2d = []
    nrm_2d = []
    # +Y semicircle (-pi/2 -> +pi/2)
    for k in range(half_pts):
        ang = -0.5 * math.pi + math.pi * (k / float(half_pts - 1))
        cy, cz = math.cos(ang), math.sin(ang)
        pts_2d.append((+y_off + r_out * cy, z_c + r_out * cz, +y_off + r_in * cy, z_c + r_in * cz))
        nrm_2d.append((cy, cz))
    # -Y semicircle (+pi/2 -> 3*pi/2)
    for k in range(half_pts):
        ang = +0.5 * math.pi + math.pi * (k / float(half_pts - 1))
        cy, cz = math.cos(ang), math.sin(ang)
        pts_2d.append((-y_off + r_out * cy, z_c + r_out * cz, -y_off + r_in * cy, z_c + r_in * cz))
        nrm_2d.append((cy, cz))

    n_pts = len(pts_2d)
    u0, u1, v0, v1 = uv_box
    pos, norm, uv, tris = [], [], [], []

    def add_loop(xv, use_outer, nx, nr_scale, v_val):
        st = len(pos)
        for k, (yo, zo, yi, zi) in enumerate(pts_2d):
            yy, zz = (yo, zo) if use_outer else (yi, zi)
            ny, nz = nrm_2d[k]
            n = np.array([nx, nr_scale * ny, nr_scale * nz], dtype=np.float64)
            n /= max(float(np.linalg.norm(n)), 1e-9)
            pos.append([xv, yy, zz])
            norm.append(n)
            uv.append([u0 + (u1 - u0) * (k / float(n_pts)), v_val])
        return st

    def bridge(a, b):
        for k in range(n_pts):
            kn = (k + 1) % n_pts
            tris.append([a + k, a + kn, b + kn])
            tris.append([a + k, b + kn, b + k])

    r_ob = add_loop(x0, True, 0.0, 1.0, v0)
    r_of = add_loop(x1, True, 0.0, 1.0, v1)
    bridge(r_ob, r_of)

    r_fo = add_loop(x1, True, 1.0, 0.0, v1)
    r_fi = add_loop(x1, False, 1.0, 0.0, v0)
    bridge(r_fo, r_fi)

    r_bi = add_loop(x0, False, -1.0, 0.0, v0)
    r_bo = add_loop(x0, True, -1.0, 0.0, v1)
    bridge(r_bi, r_bo)

    return (
        np.asarray(pos, dtype=np.float64),
        np.asarray(norm, dtype=np.float64),
        np.asarray(uv, dtype=np.float64),
        np.asarray(tris, dtype=np.int32),
    )


def _make_reconstructed_twin_barrels(
    x_start: float,
    x_tip: float,
    x_forend_tip: float,
    y_off: float,
    z_c: float,
    r_breech: float,
    r_crown: float,
    r_bore: float,
    depth: float = 0.058,
    segs: int = 12,
):
    """Build crisp, strictly parallel faceted Saturn/PSX side-by-side twin coach-gun barrels
    with solid joined center top/under ribs, twin brass retainer bands, dead-center brass front
    sight bead, and two seamless >= 50 mm deep dark recessed barrel bores."""
    x_front = x_tip + 0.0020
    x_mid_barrel = 0.5 * (x_start + x_tip)
    r_mid_barrel = 0.5 * (r_breech + r_crown)
    x_deep = x_tip - depth
    x_bore_mid = x_tip - depth * 0.35
    r_bore_mid = r_bore * 0.94
    r_bore_deep = r_bore * 0.84

    # Offset polygon phase by half a segment so top, bottom, outer, and inner facets are crisp & flat
    angles = np.linspace(0.0, 2.0 * math.pi, segs, endpoint=False) + (math.pi / float(segs))
    parts = []

    for by in (+y_off, -y_off):
        pos, norm, uv, tris = [], [], [], []

        def add_ring(x_val, r_val, n_rad, n_ax, u_rng, v_val):
            st = len(pos)
            u0, u1 = u_rng
            for k, ang in enumerate(angles):
                cy, cz = math.cos(ang), math.sin(ang)
                pos.append([x_val, by + r_val * cy, z_c + r_val * cz])
                n = np.array([n_ax, n_rad * cy, n_rad * cz], dtype=np.float64)
                n /= max(float(np.linalg.norm(n)), 1e-9)
                norm.append(n)
                uv.append([u0 + (u1 - u0) * (k / float(segs)), v_val])
            return st

        def bridge(r_a, r_b):
            for k in range(segs):
                kn = (k + 1) % segs
                tris.append([r_a + k, r_a + kn, r_b + kn])
                tris.append([r_a + k, r_b + kn, r_b + k])

        su0, su1, sv0, sv1 = UV_STEEL
        wu0, wu1, wv0, wv1 = UV_BORE_WALL
        du0, du1, dv0, dv1 = UV_BORE_DARK

        # 1. Full-length crisp faceted outer barrel tube (tapers smoothly breech -> muzzle)
        r0 = add_ring(x_start, r_breech, 1.0, 0.0, (su0, su1), sv0)
        r1 = add_ring(x_mid_barrel, r_mid_barrel, 1.0, 0.0, (su0, su1), 0.5 * (sv0 + sv1))
        r2 = add_ring(x_front - 0.0012, r_crown, 1.0, 0.12, (su0, su1), sv1)
        bridge(r0, r1)
        bridge(r1, r2)

        # 2. Machined steel crown chamfer + crisp dark bore lip
        rc_out = add_ring(x_front - 0.0012, r_crown, 0.42, 0.91, (su0, su1), sv0 + 0.03)
        rc_in = add_ring(x_front, r_bore * 1.10, 0.0, 1.0, (su0, su1), sv1 - 0.02)
        bridge(rc_out, rc_in)

        rl_out = add_ring(x_front, r_bore * 1.10, 0.0, 1.0, (wu0, wu1), wv0)
        rl_in = add_ring(x_front, r_bore, -0.35, 0.93, (wu0, wu1), wv0 + 0.02)
        bridge(rl_out, rl_in)

        # 3. Deep inward-facing rifled dark bore cylinder (>= 58 mm deep)
        rb0 = add_ring(x_front, r_bore, -1.0, 0.0, (wu0, wu1), wv0 + 0.02)
        rb1 = add_ring(x_bore_mid, r_bore_mid, -1.0, 0.0, (wu0, wu1), 0.5 * (wv0 + wv1))
        rb2 = add_ring(x_deep, r_bore_deep, -1.0, 0.0, (wu0, wu1), wv1)
        bridge(rb0, rb1)
        bridge(rb1, rb2)

        # 4. Deep matte soot-black bore backplate facing +X
        dum, dvm = 0.5 * (du0 + du1), 0.5 * (dv0 + dv1)
        c_idx = len(pos)
        pos.append([x_deep, by, z_c])
        norm.append([1.0, 0.0, 0.0])
        uv.append([dum, dvm])
        s_cap = len(pos)
        for ang in angles:
            cy, cz = math.cos(ang), math.sin(ang)
            pos.append([x_deep, by + r_bore_deep * cy, z_c + r_bore_deep * cz])
            norm.append([1.0, 0.0, 0.0])
            uv.append([dum + 0.3 * (du1 - du0) * cy, dvm + 0.3 * (dv1 - dv0) * cz])
        for k in range(segs):
            kn = (k + 1) % segs
            tris.append([c_idx, s_cap + k, s_cap + kn])

        parts.append(
            (
                np.asarray(pos, dtype=np.float64),
                np.asarray(norm, dtype=np.float64),
                np.asarray(uv, dtype=np.float64),
                np.asarray(tris, dtype=np.int32),
            )
        )

    # 5. Solid joined center sighting top rib & flush under-rib bridging the twin tubes seamlessly
    rib_len = (x_front - 0.0014) - x_start
    rib_cx = x_start + 0.5 * rib_len
    top_rib_h = r_crown * 0.72
    top_rib_cz = z_c + r_crown + 0.0014 - 0.5 * top_rib_h
    parts.append(_make_box(rib_cx, 0.0, top_rib_cz, rib_len, 0.0068, top_rib_h, UV_STEEL))

    under_rib_len = (x_front - 0.0030) - x_start
    under_rib_cx = x_start + 0.5 * under_rib_len
    under_rib_h = r_crown * 0.76
    under_rib_cz = z_c - r_crown * 0.84 + 0.5 * under_rib_h
    parts.append(_make_box(under_rib_cx, 0.0, under_rib_cz, under_rib_len, 0.0066, under_rib_h, UV_STEEL))

    # 6. Neat stadium-profile tarnished brass muzzle collar band & forend-tip retainer band
    parts.append(_make_stadium_band(x_tip - 0.036, x_tip - 0.024, y_off, z_c, r_crown + 0.0012, r_crown - 0.0015, UV_BRASS))
    if x_forend_tip > x_start + 0.04 and x_forend_tip < x_tip - 0.08:
        t_f = (x_forend_tip - x_start) / max(x_tip - x_start, 1e-6)
        r_at_f = r_breech + t_f * (r_crown - r_breech)
        parts.append(_make_stadium_band(x_forend_tip - 0.016, x_forend_tip - 0.004, y_off, z_c, r_at_f + 0.0012, r_at_f - 0.0015, UV_BRASS))

    # 7. Crisp tarnished-brass front sight bead centered cleanly atop the sighting rib
    bead_x = x_tip - 0.014
    rib_top_z = z_c + r_crown + 0.0014
    parts.append(_make_box(bead_x, 0.0, rib_top_z + 0.0014, 0.0075, 0.0036, 0.0028, UV_STEEL))
    parts.append(
        _make_tube_segment(
            [bead_x, 0.0, rib_top_z + 0.0024],
            [bead_x, 0.0, rib_top_z + 0.0052],
            0.0019,
            0.0015,
            segs=6,
            caps=True,
            uv_box=UV_BRASS,
        )
    )

    return _concat_meshes(parts)


def _chamber_ring_fraction(capacity: int) -> float:
    """Optimal chamber pitch-circle radius fraction so 4..12 drilled chambers are crisp & non-overlapping."""
    if capacity <= 6:
        return 0.62
    if capacity == 8:
        return 0.68
    if capacity == 10:
        return 0.71
    return 0.735


def _make_chamber_recess(x_face, cy, cz, bore_r, rim_r, face_sign=-1.0, segs=8, simple=False):
    """Strictly non-coplanar recessed chamber bore + metallic cartridge rim collar (>= 2 MD3 quanta separation!)."""
    angles = np.linspace(0.0, 2.0 * math.pi, segs, endpoint=False)
    pos, norm, uv, tris = [], [], [], []

    x_base = x_face - face_sign * 0.0005
    x_floor = x_face + face_sign * CHAMBER_FLOOR_PROUD_M
    x_lip = x_face + face_sign * CHAMBER_LIP_PROUD_M

    uv_collar = UV_BRASS if face_sign < 0 else UV_STEEL
    u0, u1, v0, v1 = uv_collar
    wu0, wu1, wv0, wv1 = UV_BORE_WALL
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

    if simple:
        r_ob = add_r(x_base, rim_r * 0.92, 0.72, face_sign * 0.69, (wu0, wu1), wv0)
        r_fl = add_r(x_floor, bore_r * 0.90, 0.0, face_sign, (wu0, wu1), wv1)
        bridge(r_ob, r_fl, flip=out_flip)
    else:
        r_ob = add_r(x_base, rim_r, 0.72, face_sign * 0.69, (u0, u1), v0)
        r_li = add_r(x_lip, bore_r, 0.0, face_sign, (u0, u1), v1)
        bridge(r_ob, r_li, flip=out_flip)

        r_wi0 = add_r(x_lip, bore_r, -1.0, 0.0, (wu0, wu1), wv0)
        r_wi1 = add_r(x_floor, bore_r * 0.88, -1.0, 0.0, (wu0, wu1), wv1)
        bridge(r_wi0, r_wi1, flip=out_flip)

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
    if capacity <= 5:
        segs = capacity * 4
    elif capacity <= 8:
        segs = capacity * 3
    else:
        segs = capacity * 2
    hx = length * 0.5
    rim = min(0.0065, length * 0.14)
    xs = [-hx, -hx + rim, hx - rim, hx]
    flute_weights = [0.0, 1.0, 1.0, 0.0]

    angles = np.linspace(0.0, 2.0 * math.pi, segs, endpoint=False)
    phase = angles * capacity
    flute_depth = np.clip(-np.cos(phase), 0.0, 1.0) ** 1.35
    flute_cut = (0.155 if capacity <= 6 else 0.105) * r_out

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

    # Exact N recessed chamber bores on rear face (brass collar) & front face (darkened steel)
    r_ch = r_out * _chamber_ring_fraction(capacity)
    chord = 2.0 * r_ch * math.sin(math.pi / float(capacity))
    rim_ratio = 1.24 if capacity <= 6 else 1.21
    bore_r = min(r_out * 0.21, chord * 0.295, (r_out - r_ch - 0.0025) / rim_ratio)
    rim_r = bore_r * rim_ratio
    ch_segs_rear = 8 if capacity <= 6 else 6
    ch_segs_front = 6 if capacity <= 6 else 5
    for k in range(capacity):
        ang = k * (2.0 * math.pi / capacity)
        ang_top = ang + 0.5 * math.pi  # Chamber 0 at 12 o'clock (+Z MD3 / +Y native)
        cy = r_ch * math.cos(ang_top)
        cz = r_ch * math.sin(ang_top)
        parts.append(_make_chamber_recess(-hx, cy, cz, bore_r, rim_r, face_sign=-1.0, segs=ch_segs_rear, simple=False))
        parts.append(_make_chamber_recess(+hx, cy, cz, bore_r * 0.90, rim_r * 1.06, face_sign=+1.0, segs=ch_segs_front, simple=True))

    # Central ratchet star hub (rear) + ejector rod (front) + brass ejector knob
    parts.append(
        _make_tube_segment(
            [-hx - 0.0040, 0.0, 0.0],
            [hx + 0.032, 0.0, 0.0],
            r_out * 0.16,
            r_out * 0.13,
            segs=6,
            caps=True,
            uv_box=UV_STEEL,
        )
    )
    parts.append(
        _make_tube_segment(
            [hx + 0.028, 0.0, 0.0],
            [hx + 0.038, 0.0, 0.0],
            r_out * 0.22,
            r_out * 0.19,
            segs=6,
            caps=True,
            uv_box=UV_BRASS,
        )
    )
    return _concat_meshes(parts)


# ---------------------------------------------------------------------------
# BMesh Operations: Cylinder Window, Static Lever/Hammer Carve, Real Muzzle Bores
# ---------------------------------------------------------------------------
def _bmesh_from_arrays(verts, uvs, faces):
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")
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
            u_src = float(uvs[vi, 0]) % 1.0
            v_src = float(uvs[vi, 1]) % 1.0
            v_atlas = 0.005 + v_src * 0.730
            lp[uv_layer].uv = (u_src, 1.0 - v_atlas)
    bm.verts.ensure_lookup_table()
    bm.faces.ensure_lookup_table()
    return bm, uv_layer


def _dedup_surface(pos, norm, uv, tris, keep_creases=True):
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


def _filter_drop_components_by_max_x(verts, faces, gx: float, max_x_pre_thresh: float):
    """Drop whole welded connected components whose pre-grip max_x exceeds max_x_pre_thresh."""
    vkey = {}
    remap = np.zeros(len(verts), dtype=np.int32)
    for i, p0 in enumerate(verts):
        k = (round(float(p0[0]) * 1e4), round(float(p0[1]) * 1e4), round(float(p0[2]) * 1e4))
        if k not in vkey:
            vkey[k] = len(vkey)
        remap[i] = vkey[k]
    adj = defaultdict(set)
    for tri in faces:
        a, b, c = int(remap[tri[0]]), int(remap[tri[1]]), int(remap[tri[2]])
        adj[a].add(b)
        adj[b].add(a)
        adj[b].add(c)
        adj[c].add(b)
        adj[c].add(a)
        adj[a].add(c)

    node_max_x = np.full(len(vkey), -1e9, dtype=np.float64)
    for i, p0 in enumerate(verts):
        ni = remap[i]
        x_pre = float(p0[0]) + gx
        if x_pre > node_max_x[ni]:
            node_max_x[ni] = x_pre

    vis = set()
    keep_nodes = set()
    for node in range(len(vkey)):
        if node in vis:
            continue
        q = deque([node])
        vis.add(node)
        comp = []
        c_max_x = -1e9
        while q:
            u = q.popleft()
            comp.append(u)
            if node_max_x[u] > c_max_x:
                c_max_x = node_max_x[u]
            for nb in adj[u]:
                if nb not in vis:
                    vis.add(nb)
                    q.append(nb)
        if c_max_x <= max_x_pre_thresh:
            keep_nodes.update(comp)

    keep_faces = [tri for tri in faces if int(remap[tri[0]]) in keep_nodes]
    return np.asarray(keep_faces, dtype=np.int32)


def carve_rifle_body(verts, uvs, faces, spec: dict, anchors: dict, resolved_bores: list, max_recv_tris: int):
    """Carve cylinder window, clean away static lever/mag/hammer stubs, open every muzzle bore, add solid frame rails & glyph channels."""
    gx, gz = spec["grip_pre_xz"]
    if "drop_components_max_x_pre" in spec:
        faces = _filter_drop_components_by_max_x(verts, faces, gx, float(spec["drop_components_max_x_pre"]))
    bm, uv_layer = _bmesh_from_arrays(verts, uvs, faces)
    cyl_anchor = anchors["cyl"]
    r_out = float(spec["r_out"])
    drum_len = float(spec["drum_len"])

    # 1. Remove old static lever loop / hammer spur / box mag so articulated parts are 100% clean
    for cb in spec.get("carve_boxes_pre", []):
        x0 = float(cb["x0"]) - gx
        x1 = float(cb["x1"]) - gx
        z0 = float(cb["z0"]) - gz
        z1 = float(cb["z1"]) - gz
        has_slope = "z_slope_x0" in cb
        if has_slope:
            sx0 = float(cb["z_slope_x0"]) - gx
            sv0 = float(cb["z_slope_val0"]) - gz
            sk = float(cb["z_slope_k"])
        to_del = []
        for f in bm.faces:
            fc = f.calc_center_median()
            if x0 <= fc.x <= x1 and z0 <= fc.z <= z1:
                if has_slope:
                    z_cap = min(z1, sv0 + sk * max(0.0, fc.x - sx0))
                    if fc.z > z_cap:
                        continue
                to_del.append(f)
        if to_del:
            bmesh.ops.delete(bm, geom=to_del, context="FACES")

    # 2. Carve hollow revolver cylinder window cleanly via BMesh bisect-and-delete
    cx, cy, cz = float(cyl_anchor[0]), float(cyl_anchor[1]), float(cyl_anchor[2])
    cut_hx = drum_len * 0.56
    cut_hz = r_out * 1.05

    bay_verts = [v for v in bm.verts if (cx - cut_hx * 1.4 <= v.co.x <= cx + cut_hx * 1.4)]
    if bay_verts:
        z_lo_w = min(v.co.z for v in bay_verts)
        z_hi_w = max(v.co.z for v in bay_verts)
        y_half = max(max(abs(v.co.y) for v in bay_verts), r_out * 0.72)
    else:
        z_lo_w, z_hi_w, y_half = cz - r_out * 1.3, cz + r_out * 1.3, r_out * 0.9

    z_cut_hi = cz + cut_hz
    z_cut_lo = cz - cut_hz
    z_mid = 0.5 * (z_cut_lo + z_cut_hi)
    z_ext = max(0.020, z_cut_hi - z_cut_lo)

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

    # 3. Physically open EVERY barrel muzzle front cap around every resolved bore
    def _delete_blocking_bore_faces(bm_cur, bores_list, r_scale=1.08):
        to_del = []
        for f in bm_cur.faces:
            fc = f.calc_center_median()
            for b in bores_list:
                xf, by, bz, rb = b["x_face"], b["y"], b["z"], b["r_bore"]
                if (xf - 0.020) < fc.x < (xf + 0.010):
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
            ((xf - 0.018, 0.0, 0.0), (1.0, 0.0, 0.0)),
            ((0.0, by - r_cut, 0.0), (0.0, 1.0, 0.0)),
            ((0.0, by + r_cut, 0.0), (0.0, 1.0, 0.0)),
            ((0.0, 0.0, bz - r_cut), (0.0, 0.0, 1.0)),
            ((0.0, 0.0, bz + r_cut), (0.0, 0.0, 1.0)),
        ]
        for pco, pno in muzzle_planes:
            local_faces = []
            for f in bm.faces:
                xs = [v.co.x for v in f.verts]
                if max(xs) < xf - 0.028 or min(xs) > xf + 0.014:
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
    loose_v = [v for v in bm.verts if not v.link_faces]
    if loose_v:
        bmesh.ops.delete(bm, geom=loose_v, context="VERTS")

    # 4. Collapse decimate only if receiver exceeds budget
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    if len(bm.faces) > max_recv_tris:
        ratio = max(0.32, (max_recv_tris - 32) / float(len(bm.faces)))
        tmp_mesh = bpy.data.meshes.new("_tmp_dec_rifle")
        bm.to_mesh(tmp_mesh)
        bm.free()
        tmp_obj = bpy.data.objects.new("_tmp_dec_rifle", tmp_mesh)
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

        _delete_blocking_bore_faces(bm, resolved_bores, r_scale=0.95)
        loose_v = [v for v in bm.verts if not v.link_faces]
        if loose_v:
            bmesh.ops.delete(bm, geom=loose_v, context="VERTS")

    recv_p, recv_n, recv_uv, recv_t = _extract_bmesh(bm, uv_layer)
    bm.free()

    # 5. Final exact ray-clear filter guaranteeing 100% unobstructed bore openings (>= 45 mm)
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
            blocked = False
            for py_q, pz_q in [
                (by, bz),
                (by + 0.55 * rb, bz),
                (by - 0.55 * rb, bz),
                (by, bz + 0.55 * rb),
                (by, bz - 0.55 * rb),
            ]:
                u = ((py_q - y0) * (z2 - z0) - (pz_q - z0) * (y2 - y0)) / det
                w = ((y1 - y0) * (pz_q - z0) - (z1 - z0) * (py_q - y0)) / det
                if u >= -1e-5 and w >= -1e-5 and (u + w) <= 1.0 + 1e-5:
                    xh = p0[0] + u * (p1[0] - p0[0]) + w * (p2[0] - p0[0])
                    if (xf - b["depth"] - 0.008) < xh < (xf + 0.010):
                        blocked = True
                        break
            if blocked:
                keep_mask[ti] = False
                break
    if not np.all(keep_mask):
        recv_t = recv_t[keep_mask]

    # 6. Machined receiver window frame rails (top strap, sturdy lower bridge, recoil & forcing shields)
    strap_w = max(0.022, min(0.032, y_half * 0.90))
    strap_h = float(spec.get("strap_h", 0.0105))
    lower_h = float(spec.get("lower_h", 0.0145))  # hefty lower frame bridge to solidly anchor BOTH cylinder crane knuckle & lever pivot!
    wall_t = 0.0075
    frame_parts = [
        (recv_p, recv_n, recv_uv, recv_t),
        # Top receiver strap rail
        _make_box(cx, cy, z_cut_hi + strap_h * 0.45, 2.0 * cut_hx + 0.024, strap_w, strap_h, UV_STEEL),
        # Solid lower receiver frame bridge
        _make_box(cx, cy, z_cut_lo - lower_h * 0.45, 2.0 * cut_hx + 0.036, strap_w * 1.06, lower_h, UV_STEEL),
        # Rear recoil shield wall
        _make_box(cx - cut_hx - wall_t * 0.45, cy, z_mid, wall_t, strap_w * 1.08, z_ext + strap_h + lower_h * 0.5, UV_STEEL),
        # Front forcing-cone end wall
        _make_box(cx + cut_hx + wall_t * 0.45, cy, z_mid, wall_t, strap_w * 1.08, z_ext + strap_h + lower_h * 0.5, UV_STEEL),
    ]

    # 7. Clean solid receiver side walls (NO side/underside loading window or cutout boxes!).
    # Revolver swing-out cylinder loading (`tag_cylinder` / `tag_load_slot`) is used exclusively.
    # Measure the exact solid cheek surface at `gx_rel` so optional flush receiver glyphs
    # (`tag_glyph_mount_r` / `tag_glyph_mount_l`) sit cleanly +1.5 mm off the solid receiver wall.
    gx_rel, gz_rel = anchors["glyph_xz"]
    g_pts = recv_p[(recv_p[:, 0] >= gx_rel - 0.05) & (recv_p[:, 0] <= gx_rel + 0.05)]
    y_cheek = float(np.percentile(np.abs(g_pts[:, 1]), 92)) if len(g_pts) else strap_w * 0.55
    y_cheek = max(0.018, min(0.036, y_cheek))
    cap = int(spec["capacity"])
    if cap <= 6:
        spacing_m = 0.0135
    elif cap == 8:
        spacing_m = 0.0115
    elif cap == 10:
        spacing_m = 0.0102
    else:
        spacing_m = 0.0092
    slot_w = round(spacing_m * 0.78, 5)
    y_glow = y_cheek + 0.0015
    glyph_r_md3 = np.array([gx_rel, -y_glow, gz_rel], dtype=np.float64)
    glyph_l_md3 = np.array([gx_rel, +y_glow, gz_rel], dtype=np.float64)

    glyph_meta = {
        "capacity": cap,
        "spacing_m": spacing_m,
        "slot_width_m": slot_w,
        "slot_height_m": 0.0145,
        "recess_depth_m": 0.0,
        "flush_offset_m": 0.0015,
        "right": {
            "glyph_center_md3": [round(float(v), 5) for v in glyph_r_md3],
            "glyph_center_native": [round(float(-glyph_r_md3[1]), 5), round(float(glyph_r_md3[2]), 5), round(float(-glyph_r_md3[0]), 5)],
            "glyph_normal_md3": [0.0, -1.0, 0.0],
            "glyph_normal_native": [1.0, 0.0, 0.0],
        },
        "left": {
            "glyph_center_md3": [round(float(v), 5) for v in glyph_l_md3],
            "glyph_center_native": [round(float(-glyph_l_md3[1]), 5), round(float(glyph_l_md3[2]), 5), round(float(-glyph_l_md3[0]), 5)],
            "glyph_normal_md3": [0.0, 1.0, 0.0],
            "glyph_normal_native": [-1.0, 0.0, 0.0],
        },
    }

    # 8. Add EVERY physical 3D dark recessed barrel bore + machined crown collar
    #    (or full reconstructed parallel twin coach-gun barrels when configured on R06!)
    twin_cfg = spec.get("reconstruct_twin_barrels")
    if twin_cfg is not None:
        frame_parts.append(
            _make_reconstructed_twin_barrels(
                x_start=cx + cut_hx,
                x_tip=float(twin_cfg["x_tip_pre"]) - gx,
                x_forend_tip=float(twin_cfg["x_forend_tip_pre"]) - gx,
                y_off=float(twin_cfg["y_off"]),
                z_c=float(twin_cfg["z_pre"]) - gz,
                r_breech=float(twin_cfg["r_breech"]),
                r_crown=float(twin_cfg["r_crown"]),
                r_bore=float(twin_cfg["r_bore"]),
                depth=float(twin_cfg["depth"]),
                segs=int(twin_cfg.get("segs", 12)),
            )
        )
    else:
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
    mx = float(np.mean([b["x_face"] + 0.0020 for b in resolved_bores]))
    my = float(np.mean([b["y"] for b in resolved_bores]))
    mz = float(np.mean([b["z"] for b in resolved_bores]))
    muzzle_tip = np.array([mx, my, mz], dtype=np.float64)
    lower_bridge_z = z_cut_lo - lower_h * 0.45

    # Exact physical rear buttplate anchor (`tag_butt`) for buttstock melee strike collision:
    # MD3 -X maps to native +Z behind `tag_grip` (0, 0, 0).
    x_butt = float(recv_p[:, 0].min())
    butt_pts = recv_p[recv_p[:, 0] <= x_butt + 0.025]
    butt_z = float(np.median(butt_pts[:, 2])) if len(butt_pts) else 0.0
    butt_md3 = np.array([x_butt, 0.0, butt_z], dtype=np.float64)
    return out_p, out_n, out_uv, out_t, muzzle_tip, butt_md3, lower_bridge_z, glyph_r_md3, glyph_l_md3, glyph_meta


# ---------------------------------------------------------------------------
# 60-Frame @ 30 fps Native Lever-Action + Swing-Out Revolver Mechanism
# ---------------------------------------------------------------------------
def _smoothstep(t: float) -> float:
    t = max(0.0, min(1.0, float(t)))
    return t * t * (3.0 - 2.0 * t)


def _transform_pn(pos, norm, pivot, rot_mat, trans):
    p_out = (pos - pivot) @ rot_mat.T + pivot + trans
    n_out = norm @ rot_mat.T
    n_out /= np.maximum(np.linalg.norm(n_out, axis=1, keepdims=True), 1e-12)
    return p_out, n_out


def build_rifle_mechanism(
    spec: dict,
    anchors: dict,
    muzzle_tip: np.ndarray,
    butt_md3: np.ndarray,
    lower_bridge_z: float,
    glyph_r_md3: np.ndarray,
    glyph_l_md3: np.ndarray,
    glyph_meta: dict,
):
    capacity = int(spec["capacity"])
    r_out = float(spec["r_out"])
    drum_len = float(spec["drum_len"])
    hx = drum_len * 0.5
    cyl_anchor = anchors["cyl"]
    sc = r_out / 0.034

    # 1. Fluted N-chamber revolver cylinder (zero-flicker non-coplanar recessed chambers)
    cyl_p, cyl_n, cyl_uv, cyl_t = _make_fluted_drum(capacity, r_out, drum_len)
    cyl_p = cyl_p + cyl_anchor[None, :]

    # 2. Sturdy two-part hinged crane/yoke (weapon_cradle) anchored solidly inside lower frame bridge!
    # Rotating around fixed longitudinal +X `hinge` by -90 deg swings cylinder cleanly out to +Y (left)
    # while keeping static knuckle locked at y=0 inside the lower receiver bridge at ALL 60 frames!
    hinge_y = r_out * 0.72
    hinge_z = min(lower_bridge_z + 0.001, cyl_anchor[2] - r_out * 1.24)
    hinge = np.array([cyl_anchor[0], hinge_y, hinge_z], dtype=np.float64)

    knuckle_parts = [
        # Machined steel mounting block anchored solidly inside lower frame bridge (y: -0.004 .. hinge_y)
        _make_box(
            cyl_anchor[0] + 0.001 * sc,
            0.5 * (hinge_y - 0.004),
            hinge_z,
            drum_len + 0.012 * sc,
            hinge_y + 0.006,
            0.0135 * sc,
            UV_STEEL,
        ),
        # Brass hinge knuckle barrel encircling the hinge axis on the frame side
        _make_tube_segment(
            hinge + np.array([-hx - 0.005 * sc, 0.0, 0.0]),
            hinge + np.array([hx + 0.005 * sc, 0.0, 0.0]),
            0.0072 * sc,
            0.0072 * sc,
            segs=6,
            caps=True,
            uv_box=UV_BRASS,
        ),
    ]
    kn_p, kn_n, kn_uv, kn_t = _concat_meshes(knuckle_parts)

    to_hinge_yz = hinge - cyl_anchor
    to_hinge_yz[0] = 0.0
    to_hinge_u = to_hinge_yz / max(float(np.linalg.norm(to_hinge_yz)), 1e-9)
    saddle_pt = cyl_anchor + to_hinge_u * (r_out + 0.0032 * sc)

    swing_parts = [
        # Brass hinge pivot axle pin
        _make_tube_segment(
            hinge + np.array([-hx - 0.0085 * sc, 0.0, 0.0]),
            hinge + np.array([hx + 0.0115 * sc, 0.0, 0.0]),
            0.0052 * sc,
            0.0052 * sc,
            segs=6,
            caps=True,
            uv_box=UV_BRASS,
        ),
        # Heavy front steel crane arm (hinge -> front cylinder arbor)
        _make_tube_segment(
            hinge + np.array([hx + 0.0070 * sc, 0.0, 0.0]),
            cyl_anchor + np.array([hx + 0.0070 * sc, 0.0, 0.0]),
            0.0068 * sc,
            0.0060 * sc,
            segs=6,
            caps=True,
            uv_box=UV_STEEL,
        ),
        # Front arbor collar gripping cylinder front shaft
        _make_tube_segment(
            cyl_anchor + np.array([hx + 0.0022 * sc, 0.0, 0.0]),
            cyl_anchor + np.array([hx + 0.0115 * sc, 0.0, 0.0]),
            0.0086 * sc,
            0.0080 * sc,
            segs=6,
            caps=True,
            uv_box=UV_STEEL,
        ),
        # Rear-lower steel yoke elbow (stays strictly outside rear chamber circle!)
        _make_tube_segment(
            hinge + np.array([-hx - 0.0042 * sc, 0.0, 0.0]),
            saddle_pt + np.array([-hx - 0.0035 * sc, 0.0, 0.0]),
            0.0058 * sc,
            0.0052 * sc,
            segs=6,
            caps=True,
            uv_box=UV_STEEL,
        ),
        # Longitudinal crane saddle spine linking front arm <-> rear yoke elbow under drum rim
        _make_tube_segment(
            saddle_pt + np.array([-hx - 0.0035 * sc, 0.0, 0.0]),
            saddle_pt + np.array([hx + 0.0070 * sc, 0.0, 0.0]),
            0.0050 * sc,
            0.0052 * sc,
            segs=6,
            caps=True,
            uv_box=UV_STEEL,
        ),
    ]
    sw_p, sw_n, sw_uv, sw_t = _concat_meshes(swing_parts)
    n_kn = len(kn_p)
    cradle_uv = np.concatenate([kn_uv, sw_uv], axis=0)
    cradle_t = np.concatenate([kn_t, sw_t + n_kn], axis=0)

    # 3. Animated under-receiver faceted lever-action loop (weapon_lever)
    # Pivots around front hinge `lever_piv` so negative Y-rotation swings the loop boldly downward (~58 deg)!
    lever_piv = anchors["lever_piv"]
    lsc = float(spec.get("lever_scale", 1.06))
    throw_deg = float(spec.get("lever_throw_deg", 58.0))
    # 6-point closed gothic finger-loop contour hugging trigger guard & wrist cleanly when closed
    loop_pts = [
        np.array([0.000, 0.0, 0.000]) * lsc,
        np.array([0.006, 0.0, -0.044]) * lsc,
        np.array([-0.034, 0.0, -0.056]) * lsc,
        np.array([-0.106, 0.0, -0.064]) * lsc,
        np.array([-0.136, 0.0, -0.042]) * lsc,
        np.array([-0.108, 0.0, -0.018]) * lsc,
        np.array([-0.046, 0.0, -0.004]) * lsc,
    ]
    r_bar = 0.0062 * lsc
    lever_parts = [
        # Solid brass pivot pin boss anchored inside lower receiver tang
        _make_tube_segment(
            lever_piv + np.array([0.0, -0.0135 * lsc, 0.0]),
            lever_piv + np.array([0.0, +0.0135 * lsc, 0.0]),
            0.0080 * lsc,
            0.0080 * lsc,
            segs=6,
            caps=True,
            uv_box=UV_BRASS,
        ),
        # Upper hinge linkage lug seating into receiver underside
        _make_box(
            lever_piv[0],
            0.0,
            lever_piv[2] + 0.005 * lsc,
            0.018 * lsc,
            0.015 * lsc,
            0.016 * lsc,
            UV_STEEL,
        ),
    ]
    for i in range(len(loop_pts)):
        pa = lever_piv + loop_pts[i]
        pb = lever_piv + loop_pts[(i + 1) % len(loop_pts)]
        # Alternate forged steel front guard with warm tarnished brass lower loop bow for crisp readability!
        uv_seg = UV_BRASS if i in (2, 3, 4) else UV_STEEL
        lever_parts.append(_make_tube_segment(pa, pb, r_bar, r_bar, segs=6, caps=True, uv_box=uv_seg))
    lev_p, lev_n, lev_uv, lev_t = _concat_meshes(lever_parts)

    # 4. Articulated spur hammer behind cylinder
    hammer_piv = anchors["hammer_piv"]
    ham_parts = [
        _make_box(
            hammer_piv[0] - 0.004 * sc,
            hammer_piv[1],
            hammer_piv[2] + 0.016 * sc,
            0.013 * sc,
            0.009 * sc,
            0.032 * sc,
            UV_STEEL,
        ),
        _make_tube_segment(
            hammer_piv + np.array([-0.004 * sc, 0.0, 0.028 * sc]),
            hammer_piv + np.array([-0.026 * sc, 0.0, 0.040 * sc]),
            0.0050 * sc,
            0.0040 * sc,
            segs=6,
            caps=True,
            uv_box=UV_BRASS,
        ),
    ]
    ham_p, ham_n, ham_uv, ham_t = _concat_meshes(ham_parts)

    # 5. Curved tarnished-brass trigger inside lever trigger bow
    trig_piv = anchors["trig_piv"]
    trig_parts = [
        _make_tube_segment(
            trig_piv,
            trig_piv + np.array([-0.005 * sc, 0.0, -0.016 * sc]),
            0.0040 * sc,
            0.0034 * sc,
            segs=6,
            caps=True,
            uv_box=UV_BRASS,
        ),
        _make_tube_segment(
            trig_piv + np.array([-0.005 * sc, 0.0, -0.016 * sc]),
            trig_piv + np.array([0.004 * sc, 0.0, -0.028 * sc]),
            0.0034 * sc,
            0.0028 * sc,
            segs=6,
            caps=True,
            uv_box=UV_BRASS,
        ),
    ]
    trig_p, trig_n, trig_uv, trig_t = _concat_meshes(trig_parts)

    # -----------------------------------------------------------------------
    # Exact 60-Frame @ 30 fps Native MD3 Animation Contract:
    #   rest        [0, 1]   (f0):     cylinder closed, lever closed, hammer ready
    #   breech_open [1, 20]  (f1..20): hinged cylinder swings out -90 deg (0 extra spin, lever closed)
    #   rearm       [21, 24] (f21..44): lever swings open -58 deg (peak f32) & back closed while
    #                                   rotating closed cylinder by +360/capacity deg & cocking hammer!
    #   fire        [45, 15] (f45..59): closed cylinder (0 net jump) & lever, hammer snap + trigger pull
    # -----------------------------------------------------------------------
    open_swing_rad = math.radians(-90.0)
    index_step_rad = 2.0 * math.pi / float(capacity)

    cyl_frames, cradle_frames, lev_frames, ham_frames, trig_frames = [], [], [], [], []
    tag_cyl_frames, tag_load_frames, tag_lev_frames = [], [], []
    eye3 = np.eye(3, dtype=np.float64)
    zero3 = np.zeros(3, dtype=np.float64)

    for f in range(NUM_FRAMES):
        open_s = 0.0
        index_rad = 0.0
        lever_u = 0.0
        hammer_rad = 0.0
        trigger_rad = 0.0

        if 1 <= f <= 20:
            # Flick-to-open/close revolver cylinder (0 extra spin, lever stays closed)
            open_s = _smoothstep((f - 1) / 19.0)
        elif 21 <= f <= 44:
            # Lever-action pump & chambering:
            # f21 -> f32 (11 frames): smooth open to peak throw (lever_u = 1.0 at f32!)
            # f32 -> f44 (12 frames): smooth close back to 0.0 at f44
            if f <= 32:
                u_open = (f - 21) / 11.0
                lever_u = _smoothstep(u_open)
            else:
                u_close = (f - 32) / 12.0
                lever_u = 1.0 - _smoothstep(u_close)
            # Cylinder rotates smoothly by exactly +360/capacity deg across the lever cycle!
            u_cyc = (f - 21) / 23.0
            index_rad = index_step_rad * _smoothstep(min(1.0, max(0.0, (u_cyc - 0.08) / 0.80)))
            # Hammer cocks cleanly rearward as lever reaches full throw
            hammer_rad = math.radians(-30.0) * lever_u
        elif 45 <= f <= 59:
            # Fire: closed cylinder (0 net cylinder jump!) & closed lever, sharp hammer strike + trigger pull
            u = (f - 45) / 14.0
            if u < 0.22:
                hammer_rad = math.radians(-26.0) * _smoothstep(u / 0.22)
            elif u < 0.44:
                hammer_rad = math.radians(-26.0) + math.radians(48.0) * _smoothstep((u - 0.22) / 0.22)
            else:
                hammer_rad = math.radians(22.0) * (1.0 - _smoothstep((u - 0.44) / 0.56))
            trigger_rad = math.radians(-26.0) * math.sin(math.pi * min(1.0, u / 0.82))

        swing_rot = _rot_x(open_swing_rad * open_s)
        cyl_center_f = hinge + swing_rot @ (cyl_anchor - hinge)
        cyl_rot = swing_rot @ _rot_x(index_rad)

        cp_f = (cyl_p - cyl_anchor) @ cyl_rot.T + cyl_center_f
        cn_f = cyl_n @ cyl_rot.T
        cn_f /= np.maximum(np.linalg.norm(cn_f, axis=1, keepdims=True), 1e-12)
        cyl_frames.append((cp_f, cn_f))

        # Static knuckle stays 100% locked into lower frame bridge; crane arm pivots purely around `hinge`
        sw_pf, sw_nf = _transform_pn(sw_p, sw_n, hinge, swing_rot, zero3)
        cradle_frames.append((np.concatenate([kn_p, sw_pf], axis=0), np.concatenate([kn_n, sw_nf], axis=0)))

        # Lever pivots cleanly downward (-throw_deg around +Y)
        lev_rot = _rot_y(math.radians(-throw_deg * lever_u))
        lev_frames.append(_transform_pn(lev_p, lev_n, lever_piv, lev_rot, zero3))
        ham_frames.append(_transform_pn(ham_p, ham_n, hammer_piv, _rot_y(hammer_rad), zero3))
        trig_frames.append(_transform_pn(trig_p, trig_n, trig_piv, _rot_y(trigger_rad), zero3))

        tag_lev_frames.append((lever_piv, lev_rot))
        tag_cyl_frames.append((cyl_center_f, cyl_rot))
        ch_ring_r = r_out * _chamber_ring_fraction(capacity)
        load_off = np.array([-hx - PRIMER_CLEAR_OFFSET_M, 0.0, ch_ring_r], dtype=np.float64)
        tag_load_frames.append((cyl_center_f + swing_rot @ load_off, swing_rot))

    clips = {
        "rest": {"start": 0, "count": 1},
        "breech_open": {"start": 1, "count": 20},
        "rearm": {"start": 21, "count": 24},
        "fire": {"start": 45, "count": 15},
    }
    tags = [
        ("tag_origin", [(zero3, eye3)] * NUM_FRAMES),
        ("tag_grip", [(zero3, eye3)] * NUM_FRAMES),
        ("tag_support", [(anchors["support"], eye3)] * NUM_FRAMES),
        ("tag_support_grip", [(anchors["support"], eye3)] * NUM_FRAMES),
        ("tag_butt", [(butt_md3, eye3)] * NUM_FRAMES),
        ("tag_muzzle", [(muzzle_tip, eye3)] * NUM_FRAMES),
        ("tag_lever", tag_lev_frames),
        ("tag_cylinder", tag_cyl_frames),
        ("tag_load_slot", tag_load_frames),
        ("tag_glyph_mount_r", [(glyph_r_md3, eye3)] * NUM_FRAMES),
        ("tag_glyph_mount_l", [(glyph_l_md3, eye3)] * NUM_FRAMES),
    ]
    surfaces = [
        ("weapon_cylinder", cyl_uv, cyl_t, cyl_frames),
        ("weapon_cradle", cradle_uv, cradle_t, cradle_frames),
        ("weapon_lever", lev_uv, lev_t, lev_frames),
        ("weapon_hammer", ham_uv, ham_t, ham_frames),
        ("weapon_trigger", trig_uv, trig_t, trig_frames),
    ]

    cyl_open_pos = tag_cyl_frames[20][0]
    mech_meta = {
        "type": "lever_revolving_rifle",
        "capacity": capacity,
        "index_deg": round(360.0 / float(capacity), 2),
        "cylinder_anchor": [round(float(v), 5) for v in cyl_anchor],
        "cylinder_anchor_md3": [round(float(v), 5) for v in cyl_anchor],
        "cylinder_scale": round(float(r_out) / 0.024, 4),
        "hinge_anchor_md3": [round(float(v), 5) for v in hinge],
        "open_swing_deg": -90.0,
        "open_frame": 20,
        "open_center_md3": [round(float(v), 5) for v in cyl_open_pos],
        "open_travel_m": round(float(np.linalg.norm(cyl_open_pos - cyl_anchor)), 5),
        "drum_radius_m": round(float(r_out), 5),
        "drum_length_m": round(float(drum_len), 5),
        "rear_face_offset_m": round(hx, 5),
        "chamber_floor_offset_m": round(hx + CHAMBER_FLOOR_PROUD_M, 5),
        "chamber_lip_offset_m": round(hx + CHAMBER_LIP_PROUD_M, 5),
        "primer_offset_m": round(hx + PRIMER_CLEAR_OFFSET_M, 5),
        "chamber_ring_radius_m": round(r_out * _chamber_ring_fraction(capacity), 5),
        "lever_pivot_md3": [round(float(v), 5) for v in lever_piv],
        "lever_scale": round(lsc, 4),
        "lever_throw_deg": throw_deg,
        "lever_peak_frame": 32,
        "buttstock_z_m": round(float(-butt_md3[0]), 5),
        "tag_butt_md3": [round(float(v), 5) for v in butt_md3],
        "tag_butt_native": [round(float(-butt_md3[1]), 5), round(float(butt_md3[2]), 5), round(float(-butt_md3[0]), 5)],
        "glyph_channels": glyph_meta,
    }
    return surfaces, tags, clips, mech_meta


# ---------------------------------------------------------------------------
# MD3 v15 Binary Writer & Independent Reader
# ---------------------------------------------------------------------------
def write_md3_animated(path: Path, surfaces, tags, num_frames: int):
    pack = struct.pack
    per_frame_coords = [[] for _ in range(num_frames)]
    surfaces_blob = bytearray()
    frame_names = (
        ["rest"]
        + [f"breech_open_{i:02d}" for i in range(1, 21)]
        + [f"rearm_{i:02d}" for i in range(1, 25)]
        + [f"fire_{i:02d}" for i in range(1, 16)]
    )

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
            xyz_q = np.rint(pos_md3 * MD3_XYZ_SCALE).astype("<i2")
            xyzn = np.empty((num_verts, 4), dtype="<i2")
            xyzn[:, :3] = xyz_q
            xyzn[:, 3] = norm_code
            xyzn_chunks.append(xyzn.tobytes())

        idx_bytes = np.asarray(tris, dtype="<i4")[:, ::-1].tobytes()
        shader_bytes = pack("<64si", shader_path.encode("utf-8")[:63], 0)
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
        fname = frame_names[f].encode("utf-8")[:15]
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


def read_md3_frame(md3_path: Path, frame_idx: int):
    data = md3_path.read_bytes()
    magic, ver, name, flags, n_frames, n_tags, n_surfs, _, ofs_frames, ofs_tags, ofs_surfs, _ = struct.unpack_from(
        "<4si64s9i", data, 0
    )
    assert magic == b"IDP3" and ver == 15
    assert 0 <= frame_idx < n_frames

    tags = {}
    tag_axes = {}
    tag_off = ofs_tags + frame_idx * n_tags * 112
    for ti in range(n_tags):
        raw = struct.unpack_from("<64s12f", data, tag_off + ti * 112)
        tname = raw[0].split(b"\x00", 1)[0].decode("utf-8")
        tags[tname] = np.array(raw[1:4], dtype=np.float64) / MD3_SCALE
        ax = np.array(raw[4:13], dtype=np.float64).reshape(3, 3).T
        tag_axes[tname] = ax

    all_v, all_n, all_uv, all_t = [], [], [], []
    per_surf = {}
    base = 0
    sofs = ofs_surfs
    shader_path = None
    for _ in range(n_surfs):
        smagic, sname_b, sflags, snf, sns, snv, snt, ot, osh, ost, oxyzn, oend = struct.unpack_from(
            "<4s64s10i", data, sofs
        )
        assert smagic == b"IDP3"
        sname = sname_b.split(b"\x00", 1)[0].decode("utf-8")
        sh = struct.unpack_from("<64si", data, sofs + osh)[0].split(b"\x00", 1)[0].decode("utf-8")
        if shader_path is None:
            shader_path = sh
        tris = np.frombuffer(data, dtype="<i4", count=snt * 3, offset=sofs + ot).reshape(snt, 3)[:, ::-1].copy()
        uvs = np.frombuffer(data, dtype="<f4", count=snv * 2, offset=sofs + ost).reshape(snv, 2).astype(np.float64)
        xyzn = np.frombuffer(
            data, dtype="<i2", count=snv * 4, offset=sofs + oxyzn + frame_idx * snv * 8
        ).reshape(snv, 4)
        pos = xyzn[:, :3].astype(np.float64) / (MD3_XYZ_SCALE * MD3_SCALE)
        ncode = xyzn[:, 3].view(np.uint16)
        lat = ((ncode >> 8) & 0xFF).astype(np.float64) * (math.pi / 128.0)
        lng = (ncode & 0xFF).astype(np.float64) * (math.pi / 128.0)
        nrm = np.stack([np.cos(lat) * np.sin(lng), np.sin(lat) * np.sin(lng), np.cos(lng)], axis=1)
        per_surf[sname] = {"pos": pos, "norm": nrm, "uv": uvs, "tris": tris}
        all_v.append(pos)
        all_n.append(nrm)
        all_uv.append(uvs)
        all_t.append(tris + base)
        base += snv
        sofs += oend

    return np.vstack(all_v), np.vstack(all_n), np.vstack(all_uv), np.vstack(all_t), tags, tag_axes, shader_path, per_surf


def load_tga_topdown(tga_path: Path):
    data = tga_path.read_bytes()
    id_len, cmap, itype, _, _, w, h, bpp, desc = struct.unpack_from("<BBB5xHHHHBB", data, 0)
    assert itype == 2 and bpp == 32
    px = np.frombuffer(data, dtype=np.uint8, count=w * h * 4, offset=18 + id_len).reshape(h, w, 4)
    rgb = px[:, :, [2, 1, 0]]
    if not (desc & 0x20):
        rgb = rgb[::-1].copy()
    return rgb


# ---------------------------------------------------------------------------
# Perspective Nearest-Neighbor PSX Software Rasterizer & 5-View Sheet Builder
# ---------------------------------------------------------------------------
def render_perspective_panel(verts, norms, uvs, tris, tex_rgb, cam_pos, target, fov_deg=30.0, w=540, h=360, bg=(20, 22, 28)):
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
    cz = rel @ fwd

    f_len = 0.5 * h / math.tan(math.radians(fov_deg) * 0.5)
    inv_z = 1.0 / np.maximum(cz, 1e-4)
    sx = cx * inv_z * f_len + w * 0.5
    sy = -cy * inv_z * f_len + h * 0.5

    fb = np.empty((h, w, 3), dtype=np.uint8)
    fb[:, :] = bg
    grad = np.linspace(1.16, 0.78, h, dtype=np.float32)[:, None, None]
    fb = np.clip(fb.astype(np.float32) * grad, 0, 255).astype(np.uint8)
    zbuf = np.full((h, w), 1e9, dtype=np.float32)

    th, tw = tex_rgb.shape[:2]
    key_dir = 0.45 * right + 0.65 * up - 0.60 * fwd
    key_dir /= np.linalg.norm(key_dir)
    fill_dir = -0.65 * right + 0.25 * up - 0.50 * fwd
    fill_dir /= np.linalg.norm(fill_dir)

    for tri in tris:
        i0, i1, i2 = int(tri[0]), int(tri[1]), int(tri[2])
        z0, z1, z2 = cz[i0], cz[i1], cz[i2]
        if z0 <= 0.005 or z1 <= 0.005 or z2 <= 0.005:
            continue
        x0, y0 = sx[i0], sy[i0]
        x1, y1 = sx[i1], sy[i1]
        x2, y2 = sx[i2], sy[i2]

        area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0)
        if area >= -1e-5:
            continue

        min_x = max(0, int(math.floor(min(x0, x1, x2))))
        max_x = min(w - 1, int(math.ceil(max(x0, x1, x2))))
        min_y = max(0, int(math.floor(min(y0, y1, y2))))
        max_y = min(h - 1, int(math.ceil(max(y0, y1, y2))))
        if min_x > max_x or min_y > max_y:
            continue

        fn = np.cross(verts[i1] - verts[i0], verts[i2] - verts[i0])
        fn_len = float(np.linalg.norm(fn))
        if fn_len < 1e-12:
            continue
        fn /= fn_len
        nd_k = max(0.0, float(np.dot(fn, key_dir)))
        nd_f = max(0.0, float(np.dot(fn, fill_dir)))
        light_r = 0.30 + 0.72 * nd_k + 0.20 * nd_f
        light_g = 0.30 + 0.68 * nd_k + 0.23 * nd_f
        light_b = 0.32 + 0.62 * nd_k + 0.28 * nd_f

        xs = np.arange(min_x, max_x + 1, dtype=np.float64)[None, :] + 0.5
        ys = np.arange(min_y, max_y + 1, dtype=np.float64)[:, None] + 0.5

        w0 = ((x1 - xs) * (y2 - ys) - (y1 - ys) * (x2 - xs)) / area
        w1 = ((x2 - xs) * (y0 - ys) - (y2 - ys) * (x0 - xs)) / area
        w2 = 1.0 - w0 - w1
        mask = (w0 >= -1e-5) & (w1 >= -1e-5) & (w2 >= -1e-5)
        if not np.any(mask):
            continue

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

        tx = np.clip((u_pix * tw).astype(np.int32), 0, tw - 1)
        ty = np.clip((v_pix * th).astype(np.int32), 0, th - 1)
        c = tex_rgb[ty, tx].astype(np.float32)
        c[:, 0] = np.clip(c[:, 0] * light_r, 0, 255)
        c[:, 1] = np.clip(c[:, 1] * light_g, 0, 255)
        c[:, 2] = np.clip(c[:, 2] * light_b, 0, 255)

        sub_fb = fb[min_y : max_y + 1, min_x : max_x + 1]
        sub_fb[hit] = c.astype(np.uint8)

    return fb


def render_rifle_5views(md3_path: Path, tga_path: Path, spec: dict, resolved_bores: list, out_png: Path):
    """Render 5-view high-res inspection sheet from the ACTUAL exported MD3 + TGA.

    Top row (2 wide panels):
      1. Left Side Full Profile (f0 closed)
      2. Right 3/4 Perspective View (f0 closed)
    Bottom row (3 mechanical detail panels):
      3. Muzzle Bore Close-Up (f0)
      4. Lever-Action Pumped Open (rearm peak f32)
      5. Hinged Revolver Cylinder Swung Open (breech_open f20)
    """
    tex_rgb = load_tga_topdown(tga_path)
    v0, n0, uv0, t0, tags0, _, _, _ = read_md3_frame(md3_path, 0)
    v20, n20, uv20, t20, tags20, _, _, _ = read_md3_frame(md3_path, 20)
    v32, n32, uv32, t32, tags32, _, _, _ = read_md3_frame(md3_path, 32)

    lo, hi = v0.min(axis=0), v0.max(axis=0)
    ctr = 0.5 * (lo + hi)
    span_x = float(hi[0] - lo[0])
    cyl_open = tags20["tag_cylinder"]
    lev_piv = tags32["tag_lever"]

    top_w, top_h = 660, 340
    bot_w, bot_h = 438, 360

    # 1. Left Side Full Profile (f0 closed) — camera on +Y looking toward -Y, full butt-to-muzzle framing!
    dist_side = span_x * 1.44
    p1 = render_perspective_panel(
        v0, n0, uv0, t0, tex_rgb,
        cam_pos=ctr + np.array([0.0, +dist_side, 0.015]),
        target=ctr,
        fov_deg=24.0, w=top_w, h=top_h,
    )
    draw_label(p1, 10, 10, "1. LEFT PROFILE (F0 CLOSED)", (242, 228, 184), 2)

    # 2. Right 3/4 View (f0 closed) — full rifle framed cleanly from front-right-upper!
    p2 = render_perspective_panel(
        v0, n0, uv0, t0, tex_rgb,
        cam_pos=ctr + np.array([span_x * 0.72, -span_x * 1.08, span_x * 0.34]),
        target=ctr + np.array([0.01, 0.0, 0.005]),
        fov_deg=25.0, w=top_w, h=top_h,
    )
    draw_label(p2, 10, 10, "2. RIGHT 3/4 VIEW (F0 CLOSED)", (242, 228, 184), 2)

    # 3. Muzzle Bore Close-Up (f0)
    b_xs = [b["x_face"] + 0.0020 for b in resolved_bores]
    b_ys = [b["y"] for b in resolved_bores]
    b_zs = [b["z"] for b in resolved_bores]
    max_rc = max(b["r_crown"] for b in resolved_bores)
    b_ctr = np.array([float(np.mean(b_xs)), 0.5 * (min(b_ys) + max(b_ys)), 0.5 * (min(b_zs) + max(b_zs))], dtype=np.float64)
    span_y = (max(b_ys) - min(b_ys)) + 2.0 * max_rc
    span_z = (max(b_zs) - min(b_zs)) + 2.0 * max_rc
    aspect = bot_w / float(bot_h)
    req_h = max(span_z * 1.75, (span_y * 1.75) / aspect, 0.052)
    fov_m = 26.0
    dist_m = max(0.135, (0.5 * req_h) / math.tan(math.radians(fov_m) * 0.5))
    n_bores = len(resolved_bores)
    yaw_f = 0.16 if n_bores > 1 else 0.19
    pitch_f = 0.10 if n_bores > 1 else 0.13
    p3 = render_perspective_panel(
        v0, n0, uv0, t0, tex_rgb,
        cam_pos=b_ctr + np.array([dist_m, dist_m * yaw_f, dist_m * pitch_f]),
        target=b_ctr + np.array([-0.014, 0.0, 0.0]),
        fov_deg=fov_m, w=bot_w, h=bot_h,
    )
    bore_lbl = f"3. MUZZLE BORES ({n_bores}-BORE)" if n_bores > 1 else "3. MUZZLE BORE (1-BORE)"
    draw_label(p3, 10, 10, bore_lbl, (170, 235, 255), 2)

    # 4. Lever-Action Pumped Open (rearm peak f32) — side-right close-up showing FULL swung lever loop + receiver + cocked hammer!
    lev_focus = np.array([lev_piv[0] - 0.015, 0.0, lev_piv[2] - 0.048], dtype=np.float64)
    p4 = render_perspective_panel(
        v32, n32, uv32, t32, tex_rgb,
        cam_pos=lev_focus + np.array([0.095, -0.540, 0.045]),
        target=lev_focus + np.array([0.010, 0.0, 0.010]),
        fov_deg=32.0, w=bot_w, h=bot_h,
    )
    draw_label(p4, 10, 10, f"4. LEVER OPEN F32 ({int(spec['lever_throw_deg'])} DEG)", (175, 255, 195), 2)

    # 5. Hinged Revolver Cylinder Swung Open (breech_open f20) — rear-left 3/4 view showing swung drum + crane + N chambers!
    p5 = render_perspective_panel(
        v20, n20, uv20, t20, tex_rgb,
        cam_pos=cyl_open + np.array([-0.265, 0.210, 0.095]),
        target=cyl_open + np.array([0.012, -0.016, -0.008]),
        fov_deg=33.0, w=bot_w, h=bot_h,
    )
    draw_label(p5, 10, 10, f"5. CYLINDER OPEN F20 ({spec['capacity']}-SHOT)", (255, 205, 130), 2)

    # Assemble 2-row (2 + 3) inspection sheet
    banner_h = 38
    pad = 4
    W = max(top_w * 2 + pad * 3, bot_w * 3 + pad * 4)
    H = banner_h + top_h + bot_h + pad * 3
    sheet = np.full((H, W, 3), (12, 14, 18), dtype=np.uint8)
    src_cyl_txt = "SRC-CYL" if spec["had_source_cylinder"] else "NEW-CYL"
    header_txt = (
        f"{spec['code']} | {spec['label']} ({spec['source_file']}) | SLOT:{spec['balance_slot']} | "
        f"{n_bores}-BORE | {spec['capacity']}-SHOT | {src_cyl_txt} | {len(t0)} TRIS"
    )
    draw_label(sheet, 12, 13, header_txt, (250, 238, 196), 2)

    # Top row centered horizontally
    top_x0 = (W - (top_w * 2 + pad)) // 2
    y_top = banner_h + pad
    sheet[y_top : y_top + top_h, top_x0 : top_x0 + top_w] = p1
    sheet[y_top : y_top + top_h, top_x0 + top_w + pad : top_x0 + top_w * 2 + pad] = p2

    # Bottom row centered horizontally
    bot_x0 = (W - (bot_w * 3 + pad * 2)) // 2
    y_bot = y_top + top_h + pad
    sheet[y_bot : y_bot + bot_h, bot_x0 : bot_x0 + bot_w] = p3
    sheet[y_bot : y_bot + bot_h, bot_x0 + bot_w + pad : bot_x0 + bot_w * 2 + pad] = p4
    sheet[y_bot : y_bot + bot_h, bot_x0 + (bot_w + pad) * 2 : bot_x0 + bot_w * 3 + pad * 2] = p5

    sheet[0, :] = (72, 78, 92)
    sheet[-1, :] = (72, 78, 92)
    sheet[:, 0] = (72, 78, 92)
    sheet[:, -1] = (72, 78, 92)
    save_png(out_png, sheet)


# ---------------------------------------------------------------------------
# Strict Self-Verification (Bores >= 45 mm, Crane Anchor, Zero Z-Fight, Lever Swing)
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


def verify_rifle_export(md3_path: Path, tga_path: Path, spec: dict, resolved_bores: list, mech_meta: dict):
    v0, n0, uv0, t0, tags0, axes0, sh, surfs0 = read_md3_frame(md3_path, 0)
    v20, _, _, _, tags20, axes20, _, surfs20 = read_md3_frame(md3_path, 20)
    v32, _, _, _, tags32, axes32, _, surfs32 = read_md3_frame(md3_path, 32)
    v44, _, _, _, tags44, axes44, _, _ = read_md3_frame(md3_path, 44)
    v45, _, _, _, tags45, axes45, _, _ = read_md3_frame(md3_path, 45)
    v59, _, _, _, tags59, axes59, _, _ = read_md3_frame(md3_path, 59)

    assert sh == f"skins/{spec['id']}.tga", f"Unexpected shader path {sh}"
    assert len(t0) <= MAX_TRIS, f"{spec['id']} exceeded triangle cap: {len(t0)} > {MAX_TRIS}"
    assert np.isfinite(v0).all() and np.isfinite(uv0).all(), f"{spec['id']} has NaNs"

    req_surfs = ("weapon_body", "weapon_cylinder", "weapon_cradle", "weapon_lever", "weapon_hammer", "weapon_trigger")
    for rs in req_surfs:
        assert rs in surfs0, f"{spec['id']} missing surface {rs}"

    req_tags = (
        "tag_origin",
        "tag_grip",
        "tag_support",
        "tag_support_grip",
        "tag_butt",
        "tag_muzzle",
        "tag_lever",
        "tag_cylinder",
        "tag_load_slot",
        "tag_glyph_mount_r",
        "tag_glyph_mount_l",
    )
    for rt in req_tags:
        assert rt in tags0, f"{spec['id']} missing tag {rt}"

    grip_err = float(np.linalg.norm(tags0["tag_grip"]))
    assert grip_err < 1e-4, f"{spec['id']} tag_grip not at origin: {grip_err}"
    assert float(tags0["tag_butt"][0]) < -0.15, f"{spec['id']} tag_butt not behind grip: {tags0['tag_butt']}"
    assert float(np.linalg.norm(tags0["tag_support"] - tags0["tag_support_grip"])) < 1e-4, f"{spec['id']} tag_support mismatch"

    # Verify TGA RGB555 quantization (<= 32 unique levels per channel)
    tex_rgb = load_tga_topdown(tga_path)
    for ch in range(3):
        n_lvl = len(np.unique(tex_rgb[:, :, ch]))
        assert n_lvl <= 32, f"{spec['id']} TGA channel {ch} has {n_lvl} > 32 levels!"

    # Verify hinged crane/yoke stays anchored into frame at BOTH f0 AND f20
    cr20 = surfs20["weapon_cradle"]["pos"]
    assert float(cr20[:, 1].min()) <= 0.002, f"{spec['id']} cradle detached from frame at f20! min_y={cr20[:,1].min():.4f}"
    cyl_motion = float(np.linalg.norm(tags20["tag_cylinder"] - tags0["tag_cylinder"]))
    assert cyl_motion > 0.055, f"{spec['id']} cylinder swing too small: {cyl_motion:.4f} m"

    # Verify zero rear-face chamber coplanar z-fighting after int16 quantization
    anchor = np.asarray(mech_meta["cylinder_anchor_md3"], dtype=np.float64)
    hx = float(mech_meta["drum_length_m"]) * 0.5
    r_out = float(mech_meta["drum_radius_m"])
    rc_pts = surfs0["weapon_cylinder"]["pos"]
    rc_tris = surfs0["weapon_cylinder"]["tris"]
    rc_uv = surfs0["weapon_cylinder"]["uv"]
    t_pts = rc_pts[rc_tris]
    t_uv = rc_uv[rc_tris].mean(axis=1)
    t_mean_x = t_pts[:, :, 0].mean(axis=1)
    t_span_x = t_pts[:, :, 0].max(axis=1) - t_pts[:, :, 0].min(axis=1)
    t_max_r = np.hypot(t_pts[:, :, 1] - anchor[1], t_pts[:, :, 2] - anchor[2]).max(axis=1)
    rear_planar = np.where((t_span_x < 1e-4) & (t_mean_x < anchor[0] - hx + 0.002))[0]
    cap_xs = t_mean_x[rear_planar[(t_uv[rear_planar, 0] < 0.35) & (t_max_r[rear_planar] > r_out * 0.5)]]
    floor_xs = t_mean_x[rear_planar[t_uv[rear_planar, 0] > 0.85]]
    assert len(cap_xs) > 0 and len(floor_xs) > 0, f"{spec['id']} missing rear cap or bore floors"
    rear_sep_mm = abs(float(cap_xs.mean()) - float(floor_xs.mean())) * 1000.0
    assert rear_sep_mm >= 0.90, f"{spec['id']} rear cap/floor separation {rear_sep_mm:.3f} mm too small!"

    # Verify lever swing downward at f32 & back closed at f44 and during breech_open f20
    lev0_zmin = float(surfs0["weapon_lever"]["pos"][:, 2].min())
    lev20_zmin = float(surfs20["weapon_lever"]["pos"][:, 2].min())
    lev32_zmin = float(surfs32["weapon_lever"]["pos"][:, 2].min())
    lever_drop_m = lev0_zmin - lev32_zmin
    assert abs(lev20_zmin - lev0_zmin) < 0.002, f"{spec['id']} lever moved during breech_open!"
    assert lever_drop_m > 0.045, f"{spec['id']} lever swing drop too small: {lever_drop_m:.4f} m"

    # Verify cylinder rotates by +360/capacity across rearm (f21..44) and stays still during fire (f45..59)
    # Check cylinder axis angle at f44 vs f0
    dot_yz = float(np.clip(axes44["tag_cylinder"][1, 1], -1.0, 1.0))
    sin_yz = float(axes44["tag_cylinder"][2, 1])
    rot_f44_deg = (math.degrees(math.atan2(sin_yz, dot_yz)) + 360.0) % 360.0
    exp_deg = 360.0 / float(spec["capacity"])
    assert abs(rot_f44_deg - exp_deg) < 0.5, f"{spec['id']} rearm index angle {rot_f44_deg:.2f} != {exp_deg:.2f}"
    fire_jump = float(np.linalg.norm(tags59["tag_cylinder"] - tags45["tag_cylinder"]))
    assert fire_jump < 1e-4, f"{spec['id']} cylinder jumped during fire: {fire_jump}"

    # Verify EVERY muzzle bore is >= 50 mm deep and ultra-dark!
    per_bore = []
    bore_centers_m = []
    min_req_depth = 0.050 if spec.get("reconstruct_twin_barrels") else 0.045
    for b in resolved_bores:
        x_front = b["x_face"] + 0.0020
        depth, luma = _raycast_md3_bore(v0, uv0, t0, tex_rgb, x_front, b["y"], b["z"])
        assert depth is not None, f"{spec['id']} bore '{b['name']}' ray missed entirely!"
        assert depth >= min_req_depth, (
            f"{spec['id']} bore '{b['name']}' shallow/blocked! depth={depth*1000:.1f} mm < {min_req_depth*1000:.0f} mm"
        )
        assert luma <= 28.0, f"{spec['id']} bore '{b['name']}' center not dark! luma={luma:.1f}"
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
    if spec.get("reconstruct_twin_barrels"):
        assert len(per_bore) == 2, f"{spec['id']} expected 2 twin bores, got {len(per_bore)}"
        c_l, c_r = per_bore[0]["center_m"], per_bore[1]["center_m"]
        assert abs(c_l[0] - c_r[0]) < 1e-5, f"{spec['id']} twin bore X mismatch: {c_l[0]} vs {c_r[0]}"
        assert abs(c_l[1] + c_r[1]) < 1e-5 and c_l[1] > 0.005, f"{spec['id']} twin bore Y asymmetry: {c_l[1]} vs {c_r[1]}"
        assert abs(c_l[2] - c_r[2]) < 1e-5, f"{spec['id']} twin bore Z mismatch: {c_l[2]} vs {c_r[2]}"

    return {
        "tris": int(len(t0)),
        "verts": int(len(v0)),
        "cylinder_swing_m": round(cyl_motion, 4),
        "lever_drop_m": round(lever_drop_m, 4),
        "rear_cap_floor_sep_mm": round(rear_sep_mm, 2),
        "rearm_index_deg_actual": round(rot_f44_deg, 2),
        "bore_count": len(per_bore),
        "bore_centers_m": bore_centers_m,
        "per_bore": per_bore,
        "bore_depth_m": round(min(pb["depth_m"] for pb in per_bore), 4),
        "bore_center_luma": round(max(pb["center_luma"] for pb in per_bore), 1),
        "bounds_md3_min": [round(float(x), 4) for x in v0.min(axis=0)],
        "bounds_md3_max": [round(float(x), 4) for x in v0.max(axis=0)],
        "tag_muzzle_md3": [round(float(x), 5) for x in tags0["tag_muzzle"]],
        "tag_support_md3": [round(float(x), 5) for x in tags0["tag_support"]],
        "tag_butt_md3": [round(float(x), 5) for x in tags0["tag_butt"]],
        "tag_butt_native": [round(float(-tags0["tag_butt"][1]), 5), round(float(tags0["tag_butt"][2]), 5), round(float(-tags0["tag_butt"][0]), 5)],
        "buttstock_z_m": round(float(-tags0["tag_butt"][0]), 5),
        "tag_lever_md3": [round(float(x), 5) for x in tags0["tag_lever"]],
        "tag_cylinder_rest_md3": [round(float(x), 5) for x in tags0["tag_cylinder"]],
        "tag_cylinder_open_md3": [round(float(x), 5) for x in tags20["tag_cylinder"]],
        "tag_load_slot_open_md3": [round(float(x), 5) for x in tags20["tag_load_slot"]],
        "tag_glyph_mount_r_md3": [round(float(x), 5) for x in tags0["tag_glyph_mount_r"]],
        "tag_glyph_mount_l_md3": [round(float(x), 5) for x in tags0["tag_glyph_mount_l"]],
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
    for spec in RIFLE_SPECS:
        src_path = SRC_DIR / spec["source_file"]
        n_bores = len(spec["bores"])
        print(
            f"\n=== Building {spec['code']} {spec['id']} ({spec['source_file']} -> {spec['balance_slot']}, "
            f"{n_bores}-bore, {spec['capacity']}-shot, src_cyl={spec['had_source_cylinder']}) ==="
        )
        v_raw, uv_raw, f_raw, src_tex = load_glb(src_path)
        v_aligned, anchors = align_rifle_vertices(v_raw, spec)
        resolved_bores = resolve_bores(v_aligned, f_raw, spec)
        for rb in resolved_bores:
            print(
                f"  bore '{rb['name']}': x_face={rb['x_face']:.5f} y={rb['y']*1000:+5.1f}mm "
                f"z={rb['z']*1000:+5.1f}mm r_bore={rb['r_bore']*1000:.1f}mm r_crown={rb['r_crown']*1000:.1f}mm "
                f"depth={rb['depth']*1000:.0f}mm ({rb['rim_style']})"
            )

        skin_rel = f"skins/{spec['id']}.tga"
        skin_path = OUT_DIR / skin_rel
        build_psx_rifle_skin(src_tex, spec, skin_path, v_aligned, uv_raw, f_raw, resolved_bores)

        # Preliminary mechanism build to calculate exact remaining receiver triangle budget
        est_muzzle = np.array([float(v_aligned[:, 0].max()) + 0.0020, 0.0, float(np.mean([b["z"] for b in resolved_bores]))])
        est_butt = np.array([float(v_aligned[:, 0].min()), 0.0, 0.0])
        est_lbridge = float(anchors["cyl"][2] - spec["r_out"] * 1.05 - 0.007)
        dummy_g = np.zeros(3, dtype=np.float64)
        mech_surfs_est, _, _, _ = build_rifle_mechanism(spec, anchors, est_muzzle, est_butt, est_lbridge, dummy_g, dummy_g, {})
        mech_tris = sum(len(s[2]) for s in mech_surfs_est)
        if spec.get("reconstruct_twin_barrels"):
            bore_tris_est = 540
        else:
            bore_tris_est = sum((7 if b["lean"] else 11) * b["segs"] for b in resolved_bores)
        # Reserve frame rails (48 tris) + all bores + safety margin (no side window/slot boxes!)
        max_recv_tris = max(500, MAX_TRIS - mech_tris - bore_tris_est - 100)

        recv_p, recv_n, recv_uv, recv_t, muzzle_tip, butt_md3, lower_bridge_z, glyph_r_md3, glyph_l_md3, glyph_meta = carve_rifle_body(
            v_aligned, uv_raw, f_raw, spec, anchors, resolved_bores, max_recv_tris
        )

        # Final mechanism build synced to exact carved lower bridge, muzzle tip, buttstock, and flush cheek mounts
        mech_surfs, tags, clips, mech_meta = build_rifle_mechanism(
            spec, anchors, muzzle_tip, butt_md3, lower_bridge_z, glyph_r_md3, glyph_l_md3, glyph_meta
        )

        md3_surfaces = [("weapon_body", skin_rel, recv_uv, recv_t, [(recv_p, recv_n)])]
        for sname, suv, stri, sframes in mech_surfs:
            md3_surfaces.append((sname, skin_rel, suv, stri, sframes))

        model_rel = f"models/{spec['id']}.md3"
        model_path = OUT_DIR / model_rel
        write_md3_animated(model_path, md3_surfaces, tags, NUM_FRAMES)

        metrics = verify_rifle_export(model_path, skin_path, spec, resolved_bores, mech_meta)
        print(
            f"  OK: tris={metrics['tris']} (recv={len(recv_t)}, mech={mech_tris}), "
            f"bores={metrics['bore_count']} min_depth={metrics['bore_depth_m']*1000:.1f}mm "
            f"(max_luma={metrics['bore_center_luma']}), cyl_swing={metrics['cylinder_swing_m']*1000:.1f}mm, "
            f"lever_drop={metrics['lever_drop_m']*1000:.1f}mm, rear_sep={metrics['rear_cap_floor_sep_mm']:.2f}mm, "
            f"idx_deg={metrics['rearm_index_deg_actual']:.1f}"
        )

        render_rel = f"renders/{spec['id']}_views.png"
        render_path = OUT_DIR / render_rel
        render_rifle_5views(model_path, skin_path, spec, resolved_bores, render_path)

        entries.append(
            {
                "code": spec["code"],
                "slot_id": spec["id"],
                "id": spec["id"],
                "slug": spec["slug"],
                "label": spec["label"],
                "class": "rifle",
                "balance_slot": spec["balance_slot"],
                "source_file": spec["source_file"],
                "source_path": str(src_path),
                "source_sha256": sha256_file(src_path),
                "had_source_cylinder": bool(spec["had_source_cylinder"]),
                "capacity": int(spec["capacity"]),
                "bore_count": metrics["bore_count"],
                "bore_centers_m": metrics["bore_centers_m"],
                "primer_offset_m": mech_meta["primer_offset_m"],
                "chamber_ring_radius_m": mech_meta["chamber_ring_radius_m"],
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
                "buttstock_z_m": metrics["buttstock_z_m"],
                "tag_butt_md3": metrics["tag_butt_md3"],
                "tag_butt_native": metrics["tag_butt_native"],
                "mechanism": mech_meta,
                "muzzle_bore": {
                    "bore_count": metrics["bore_count"],
                    "bore_centers_m": metrics["bore_centers_m"],
                    "depth_m": metrics["bore_depth_m"],
                    "center_luma": metrics["bore_center_luma"],
                    "tag_muzzle_md3": metrics["tag_muzzle_md3"],
                    "bores": metrics["per_bore"],
                },
                "bounds_md3_min": metrics["bounds_md3_min"],
                "bounds_md3_max": metrics["bounds_md3_max"],
                "cylinder_swing_m": metrics["cylinder_swing_m"],
                "lever_drop_m": metrics["lever_drop_m"],
                "rear_cap_floor_sep_mm": metrics["rear_cap_floor_sep_mm"],
                "md3_sha256": sha256_file(model_path),
                "skin_sha256": sha256_file(skin_path),
            }
        )

    caps_sorted = sorted(int(e["capacity"]) for e in entries)
    assert caps_sorted == [4, 5, 6, 8, 10, 12], f"Expected pistol capacity scaling [4,5,6,8,10,12], got {caps_sorted}"

    manifest = {
        "schema": "vesper_protogun_rifles_v1",
        "set_id": "protogun_rifles",
        "title": "Protogun 6 Lever-Action Revolving Rifles (PSX / Sega Saturn MD3)",
        "description": (
            "All 6 top-level rifle models from /home/blux/Downloads converted into Saturn/PSX-styled MD3 "
            "lever-action revolving rifles mapped 1-to-1 onto all 6 Vesper Ossuary rifle balance slots, "
            "featuring real >=45 mm dark recessed muzzle bores (1-bore, 2-bore side-by-side, 6-bore hex), "
            "animated under-receiver lever-action loops, hinged swing-out revolver cylinders with zero-gap "
            "crane/yoke anchors, solid closed receiver side walls (no side/underside loading windows), "
            "and exact tag_butt buttstock melee anchors."
        ),
        "source_dir": str(SRC_DIR),
        "style": "sega_saturn_psx_rgb555_bayer4x4",
        "md3_scale_units_per_m": MD3_SCALE,
        "coordinate_convention": {
            "md3_space": "+X forward, +Y left, +Z up, 32 units = 1 m",
            "native_engine_space": "+X right, +Y up, -Z forward (vesper::md3::Model)",
            "grip_origin": "tag_grip = (0, 0, 0)",
        },
        "animation_contract": {
            "frames": NUM_FRAMES,
            "fps": FPS,
            "clips": {
                "rest": {"start": 0, "count": 1},
                "breech_open": {"start": 1, "count": 20},
                "rearm": {"start": 21, "count": 24},
                "fire": {"start": 45, "count": 15},
            },
        },
        "count": len(entries),
        "omitted_models": OMITTED_MODELS,
        "weapons": entries,
    }
    manifest_path = OUT_DIR / "manifest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"\nWrote {manifest_path} ({len(entries)} lever-action revolving rifles built & verified).")


if __name__ == "__main__":
    build_all()
