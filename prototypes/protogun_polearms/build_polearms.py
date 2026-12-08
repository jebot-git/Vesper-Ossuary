#!/usr/bin/env python3
"""Build all 6 polearm models from /home/blux/Downloads into Sega Saturn / PSX MD3
format with rigid two-hand shafts (0.000 mm drift at tag_grip & tag_support),
smooth Gorn-style quadratic cantilever upper-shaft & weapon-head flex,
256x256 uncompressed RGB555 + 4x4 Bayer-dithered TGA skins, 24-frame @ 15 fps
animations, and 4-panel studio inspection renders.

Outputs (strictly under prototypes/protogun_polearms/):
  - models/polearm_01..06_<slug>.md3
  - skins/polearm_01..06_<slug>.tga
  - renders/polearm_01..06_<slug>_views.png
  - manifest.json
"""

from __future__ import annotations

import hashlib
import io
import json
import math
import struct
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

REPO_ROOT = Path(__file__).resolve().parents[2]
SRC_DIR = Path("/home/blux/Downloads")
OUT_DIR = REPO_ROOT / "prototypes" / "protogun_polearms"
MODELS_DIR = OUT_DIR / "models"
SKINS_DIR = OUT_DIR / "skins"
RENDERS_DIR = OUT_DIR / "renders"

MD3_SCALE = 32.0  # 32 MD3 units = 1 metre (+X forward, +Y left, +Z up)
NUM_FRAMES = 24
FPS = 15
DISTAL_SLICES = 12  # 12 lengthwise segments = >=13 transverse rings from hilt_span to tip
PEAK_FLEX_FRAME = 6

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
    - 0.5
)

# 6 polearms mapped 1-to-1 onto the 6 existing 2H polearm slots in set_01_infirmary_relic.
# MD3 canonical weapon axes: +X forward (toward head/tip), +Y left, +Z up.
# Native engine axes (vesper::md3::Model): native = (-md3_y, md3_z, -md3_x) -> +X right, +Y up, -Z forward.
# Cutting edge faces -Z in MD3 (= -Y downward in native space), blade flat normal = +X native (-Y MD3).
POLEARM_SPECS = [
    {
        "code": "PA01",
        "id": "polearm_01_scythe",
        "slug": "scythe",
        "label": "Ossuary War Scythe",
        "archetype": "Sweeping Gothic War Scythe",
        "balance_slot": "merchant_scales",
        "legacy_label": "Merchant's Scales",
        "balance_family": "scythe",
        "source_file": "scythe.glb",
        "flip_x": True,
        "flip_z": True,
        "shaft_fit_range": (0.14, 0.54),
        "total_length_m": 1.44,
        "buttcap_end_t": 0.14,
        "grip_t": 0.25,
        "support_t": 0.49,
        "hilt_span_t": 0.54,
        "head_t": 0.67,
        "collar_half_t": 0.055,
        "double_edged": False,
        "blade_shape": "hooked_scythe",
        "tip_mode": "scythe_crescent_tip",  # razor scythe point at deepest -Z crescent apex
        "tip_stab_mode": "hook_tangent",
        "flex_lat_ratio": 0.165,
        "flex_arc_ratio": 0.050,
        "palette": {
            "blade_tint": (0.80, 0.84, 0.90),    # dark crucible iron
            "blade_dark": (0.11, 0.12, 0.16),
            "blade_edge": (0.93, 0.94, 0.96),    # bone-bright honed crescent edge
            "blade_src_mix": 0.36,
            "collar_tint": (0.94, 0.78, 0.50),   # tarnished antique brass & blackened iron
            "collar_patina": (0.20, 0.36, 0.33), # infirmary verdigris
            "shaft_tint": (0.34, 0.27, 0.23),    # charred ash / ebony pole
            "shaft_dark": (0.09, 0.08, 0.08),
            "grip_rgb": (0.48, 0.13, 0.12),      # worn oxblood leather wrap
            "grip_dark": (0.15, 0.04, 0.05),
        },
    },
    {
        "code": "PA02",
        "id": "polearm_02_halb",
        "slug": "halb",
        "label": "Abbey Crown Halberd",
        "archetype": "Heavy Gothic Axe-Fluke-Spear Halberd",
        "balance_slot": "sunken_abbot",
        "legacy_label": "Proscenium Shear-Halberd",
        "balance_family": "halberd",
        "source_file": "halb.glb",
        "flip_x": True,
        "flip_z": False,
        "shaft_fit_range": (0.14, 0.56),
        "total_length_m": 1.50,
        "buttcap_end_t": 0.14,
        "grip_t": 0.25,
        "support_t": 0.48,
        "hilt_span_t": 0.53,
        "head_t": 0.64,
        "collar_half_t": 0.045,
        "double_edged": True,
        "blade_shape": "halberd_axe_spear",
        "tip_mode": "max_x",
        "tip_stab_mode": "forward",
        "flex_lat_ratio": 0.145,
        "flex_arc_ratio": 0.045,
        "palette": {
            "blade_tint": (0.84, 0.88, 0.94),    # cathedral quenched steel
            "blade_dark": (0.13, 0.15, 0.19),
            "blade_edge": (0.94, 0.95, 0.97),    # honed axe & spear bevels
            "blade_src_mix": 0.38,
            "collar_tint": (1.02, 0.84, 0.52),   # antique tarnished brass crown
            "collar_patina": (0.21, 0.37, 0.34),
            "shaft_tint": (0.40, 0.30, 0.22),    # dark walnut pole
            "shaft_dark": (0.11, 0.08, 0.06),
            "grip_rgb": (0.46, 0.14, 0.13),      # infirmary oxblood wrap
            "grip_dark": (0.14, 0.04, 0.05),
        },
    },
    {
        "code": "PA03",
        "id": "polearm_03_axe",
        "slug": "axe",
        "label": "Brass-Hafted Bardiche",
        "archetype": "Heavy Bearded Gothic Poleaxe / Bardiche",
        "balance_slot": "tithe_chisel",
        "legacy_label": "Tithe Chisel",
        "balance_family": "halberd",
        "source_file": "axe.glb",
        "flip_x": True,
        "flip_z": False,
        "shaft_fit_range": (0.14, 0.58),
        "total_length_m": 1.46,
        "buttcap_end_t": 0.10,
        "grip_t": 0.24,
        "support_t": 0.47,
        "hilt_span_t": 0.52,
        "head_t": 0.62,
        "collar_half_t": 0.045,
        "double_edged": False,
        "blade_shape": "bearded_bardiche",
        "tip_mode": "max_x",
        "tip_stab_mode": "head_to_tip",
        "flex_lat_ratio": 0.145,
        "flex_arc_ratio": 0.045,
        "palette": {
            "blade_tint": (0.96, 0.84, 0.62),    # tarnished bronze-steel bearded cleaver
            "blade_dark": (0.18, 0.14, 0.10),
            "blade_edge": (0.94, 0.92, 0.86),    # razor-bright forged steel bevel
            "blade_src_mix": 0.48,
            "collar_tint": (1.06, 0.86, 0.48),   # aged brass collar & buttcap
            "collar_patina": (0.20, 0.38, 0.33), # rich verdigris patina
            "shaft_tint": (0.46, 0.33, 0.20),    # oiled oak / walnut haft
            "shaft_dark": (0.13, 0.09, 0.06),
            "grip_rgb": (0.49, 0.14, 0.12),      # oxblood linen hand-wraps
            "grip_dark": (0.16, 0.05, 0.05),
        },
    },
    {
        "code": "PA04",
        "id": "polearm_04_lanc",
        "slug": "lanc",
        "label": "Verdigris Winged Lance",
        "archetype": "Barbed Gothic Winged War Spear / Lance",
        "balance_slot": "bone_ladder",
        "legacy_label": "Bone Ladder",
        "balance_family": "halberd",
        "source_file": "lanc.glb",
        "flip_x": True,
        "flip_z": False,
        "shaft_fit_range": (0.18, 0.54),
        "total_length_m": 1.52,
        "buttcap_end_t": 0.18,
        "grip_t": 0.27,
        "support_t": 0.49,
        "hilt_span_t": 0.54,
        "head_t": 0.66,
        "collar_half_t": 0.048,
        "double_edged": True,
        "blade_shape": "winged_lance",
        "tip_mode": "max_x",
        "tip_stab_mode": "forward",
        "flex_lat_ratio": 0.160,
        "flex_arc_ratio": 0.045,
        "palette": {
            "blade_tint": (0.56, 0.82, 0.78),    # desaturated infirmary verdigris-steel
            "blade_dark": (0.09, 0.17, 0.17),
            "blade_edge": (0.82, 0.95, 0.92),    # bright honed teal-silver twin edges
            "blade_src_mix": 0.46,
            "collar_tint": (0.64, 0.76, 0.72),   # oxidized pewter-verdigris lugs
            "collar_patina": (0.18, 0.42, 0.39),
            "shaft_tint": (0.24, 0.30, 0.30),    # dark blackened iron-ash pole
            "shaft_dark": (0.07, 0.10, 0.11),
            "grip_rgb": (0.42, 0.13, 0.14),      # deep charcoal-oxblood leather wrap
            "grip_dark": (0.13, 0.04, 0.05),
        },
    },
    {
        "code": "PA05",
        "id": "polearm_05_yagi",
        "slug": "yagi",
        "label": "Sun-Cross Naginata",
        "archetype": "Curved Gothic Naginata / Sun-Guard Glaive",
        "balance_slot": "requiem_crook",
        "legacy_label": "Requiem Crook",
        "balance_family": "scythe",
        "source_file": "yagi.glb",
        "flip_x": True,
        "flip_z": False,
        "shaft_fit_range": (0.16, 0.64),
        "total_length_m": 1.44,
        "buttcap_end_t": 0.15,
        "grip_t": 0.26,
        "support_t": 0.49,
        "hilt_span_t": 0.55,
        "head_t": 0.72,
        "collar_half_t": 0.055,
        "collar_max_z_m": 0.16,
        "double_edged": False,
        "blade_shape": "curved_naginata",
        "tip_mode": "max_x",
        "tip_stab_mode": "head_to_tip",
        "flex_lat_ratio": 0.170,                 # slender agile naginata whips crisp!
        "flex_arc_ratio": 0.055,
        "palette": {
            "blade_tint": (0.82, 0.87, 0.95),    # blued steel naginata blade
            "blade_dark": (0.12, 0.14, 0.19),
            "blade_edge": (0.93, 0.95, 0.98),    # razor-honed curved cutting edge
            "blade_src_mix": 0.36,
            "collar_tint": (0.96, 0.82, 0.54),   # tarnished pewter-brass sun-cross tsuba
            "collar_patina": (0.21, 0.38, 0.35),
            "shaft_tint": (0.30, 0.25, 0.24),    # blackened ironwood pole
            "shaft_dark": (0.09, 0.08, 0.08),
            "grip_rgb": (0.47, 0.13, 0.13),      # crimson-oxblood cord wrap
            "grip_dark": (0.14, 0.04, 0.05),
        },
    },
    {
        "code": "PA06",
        "id": "polearm_06_flam",
        "slug": "flam",
        "label": "Oxblood Flamberge Glaive",
        "archetype": "Sinuous Crimson-Veined Flamberge Glaive",
        "balance_slot": "mourning_oar",
        "legacy_label": "Mourning Oar",
        "balance_family": "scythe",
        "source_file": "flam.glb",
        "flip_x": True,
        "flip_z": False,
        "shaft_fit_range": (0.06, 0.42),
        "total_length_m": 1.44,
        "buttcap_end_t": 0.08,
        "grip_t": 0.16,
        "support_t": 0.38,
        "hilt_span_t": 0.44,
        "head_t": 0.53,
        "collar_half_t": 0.060,
        "double_edged": False,
        "blade_shape": "curved_glaive",
        "tip_mode": "curved_glaive_tip",
        "tip_stab_mode": "head_to_tip",
        "flex_lat_ratio": 0.165,
        "flex_arc_ratio": 0.055,
        "palette": {
            "blade_tint": (0.76, 0.30, 0.28),    # oxblood-veined blackened flame steel
            "blade_dark": (0.14, 0.05, 0.06),
            "blade_edge": (0.95, 0.91, 0.88),    # honed pale-steel razor cutting belly
            "blade_src_mix": 0.46,
            "edge_glint_boost": 0.62,
            "collar_tint": (0.86, 0.68, 0.46),   # blackened wrought-iron & brass thorny bolster
            "collar_patina": (0.20, 0.34, 0.30),
            "shaft_tint": (0.33, 0.24, 0.22),    # dark stained ash shaft
            "shaft_dark": (0.09, 0.07, 0.07),
            "grip_rgb": (0.50, 0.13, 0.12),      # rich oxblood leather wrap
            "grip_dark": (0.16, 0.04, 0.05),
        },
    },
]


# ---------------------------------------------------------------------------
# GLB Reader
# ---------------------------------------------------------------------------
def read_glb(path: Path):
    data = path.read_bytes()
    magic, version, length = struct.unpack_from("<4sII", data, 0)
    if magic != b"glTF":
        raise ValueError(f"{path}: not a GLB file")
    off = 12
    gltf = None
    bin_chunk = b""
    while off < length:
        clen, ctype = struct.unpack_from("<II", data, off)
        off += 8
        chunk = data[off : off + clen]
        off += clen
        if ctype == 0x4E4F534A:
            gltf = json.loads(chunk.decode("utf-8"))
        elif ctype == 0x004E4942:
            bin_chunk = chunk
    if gltf is None:
        raise ValueError(f"{path}: missing JSON chunk")

    def get_acc(idx: int) -> np.ndarray:
        acc = gltf["accessors"][idx]
        bv = gltf["bufferViews"][acc["bufferView"]]
        comp_map = {5120: "i1", 5121: "u1", 5122: "<i2", 5123: "<u2", 5125: "<u4", 5126: "<f4"}
        cnt_map = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}
        dt = np.dtype(comp_map[acc["componentType"]])
        nc = cnt_map[acc["type"]]
        start = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
        stride = bv.get("byteStride", dt.itemsize * nc)
        cnt = acc["count"]
        if stride == dt.itemsize * nc:
            arr = np.frombuffer(bin_chunk, dtype=dt, count=cnt * nc, offset=start).reshape(cnt, nc)
        else:
            raw = np.frombuffer(bin_chunk, dtype=np.uint8, count=cnt * stride, offset=start).reshape(cnt, stride)
            arr = np.frombuffer(raw[:, : dt.itemsize * nc].tobytes(), dtype=dt).reshape(cnt, nc)
        return arr.copy()

    pos_list, uv_list, tri_list = [], [], []
    v_offset = 0
    for mesh in gltf.get("meshes", []):
        for prim in mesh.get("primitives", []):
            p = get_acc(prim["attributes"]["POSITION"]).astype(np.float64)
            u = (
                get_acc(prim["attributes"]["TEXCOORD_0"]).astype(np.float64)
                if "TEXCOORD_0" in prim["attributes"]
                else np.zeros((len(p), 2), dtype=np.float64)
            )
            t = get_acc(prim["indices"]).reshape(-1, 3).astype(np.int64) + v_offset
            pos_list.append(p)
            uv_list.append(u)
            tri_list.append(t)
            v_offset += len(p)

    pos = np.concatenate(pos_list, axis=0)
    uv = np.concatenate(uv_list, axis=0)
    tris = np.concatenate(tri_list, axis=0)

    images = []
    for im in gltf.get("images", []):
        bv = gltf["bufferViews"][im["bufferView"]]
        raw = bin_chunk[bv.get("byteOffset", 0) : bv.get("byteOffset", 0) + bv["byteLength"]]
        images.append(Image.open(io.BytesIO(raw)).convert("RGBA"))
    tex = images[0] if images else Image.new("RGBA", (256, 256), (140, 140, 145, 255))
    return pos, uv, tris, tex


# ---------------------------------------------------------------------------
# Orientation, Shaft Leveling, Floating-Debris Cleanup & Scaling
# ---------------------------------------------------------------------------
def signed_volume(pos: np.ndarray, tris: np.ndarray) -> float:
    v0 = pos[tris[:, 0]]
    v1 = pos[tris[:, 1]]
    v2 = pos[tris[:, 2]]
    return float(np.sum(np.einsum("ij,ij->i", v0, np.cross(v1, v2))) / 6.0)


def remove_flam_tip_flame_and_speck(pos: np.ndarray, uv: np.ndarray, tris: np.ndarray):
    """Remove BOTH the 109-tri upturned tip flame decoration (separate connected shell above the
    blade tip) and the 15-tri detached floating speck beneath the flamberge blade, keeping ONLY
    the single watertight main glaive blade+shaft mesh so PA06 terminates in a clean sharp point.
    """
    q = np.round(pos * 10000.0).astype(np.int64)
    _, inv = np.unique(q, axis=0, return_inverse=True)
    wt = inv[tris]
    nw = int(inv.max()) + 1
    adj: list[list[int]] = [[] for _ in range(nw)]
    for a, b, c in wt:
        ia, ib, ic = int(a), int(b), int(c)
        adj[ia].extend((ib, ic))
        adj[ib].extend((ia, ic))
        adj[ic].extend((ia, ib))

    comp = np.full(nw, -1, dtype=np.int64)
    cid = 0
    best_cid = -1
    best_nt = -1
    for v in range(nw):
        if comp[v] >= 0:
            continue
        stack = [v]
        comp[v] = cid
        while stack:
            u = stack.pop()
            for nb in adj[u]:
                if comp[nb] < 0:
                    comp[nb] = cid
                    stack.append(nb)
        nt = int((comp[wt[:, 0]] == cid).sum())
        if nt > best_nt:
            best_nt = nt
            best_cid = cid
        cid += 1

    keep = comp[wt[:, 0]] == best_cid
    kept_tris = tris[keep]
    used_v, new_inv = np.unique(kept_tris.reshape(-1), return_inverse=True)
    new_pos = pos[used_v].copy()
    new_uv = uv[used_v].copy()
    new_tris = new_inv.reshape(-1, 3).astype(np.int64)

    # Verify the cleaned distal blade & tip (top 35% of X) is strictly watertight (0 boundary edges)
    q2 = np.round(new_pos * 10000.0).astype(np.int64)
    _, inv2 = np.unique(q2, axis=0, return_inverse=True)
    wt2 = inv2[new_tris]
    x0, x1 = float(new_pos[:, 0].min()), float(new_pos[:, 0].max())
    tip_cut = x0 + 0.65 * (x1 - x0)
    wpos = np.zeros((int(inv2.max()) + 1, 3), dtype=np.float64)
    wpos[inv2] = new_pos
    edge_cnt: dict[tuple[int, int], int] = {}
    for a, b, c in wt2:
        for u0, v0 in ((int(a), int(b)), (int(b), int(c)), (int(c), int(a))):
            k = (u0, v0) if u0 < v0 else (v0, u0)
            edge_cnt[k] = edge_cnt.get(k, 0) + 1
    tip_open = [
        k for k, cnt in edge_cnt.items()
        if cnt != 2 and max(wpos[k[0], 0], wpos[k[1], 0]) > tip_cut
    ]
    if tip_open:
        raise ValueError(f"flam.glb tip not watertight after flame removal: {len(tip_open)} open edges")

    return new_pos, new_uv, new_tris


def align_polearm(pos: np.ndarray, uv: np.ndarray, tris: np.ndarray, spec: dict):
    """Orient polearm strictly right-handed into MD3 weapon space (+X fwd, +Y left, +Z up),
    level the shaft centerline along +X (0 deg pitch & yaw), scale to target total_length_m,
    and place tag_grip at (0, 0, 0).
    """
    center = pos.mean(axis=0)
    cov = np.cov((pos - center).T)
    eigvals, eigvecs = np.linalg.eigh(cov)
    eigvecs = eigvecs[:, np.argsort(eigvals)[::-1]]

    ex = eigvecs[:, 0].copy()
    ez = eigvecs[:, 1].copy()
    if spec.get("flip_x"):
        ex = -ex
    if spec.get("flip_z"):
        ez = -ez
    ey = np.cross(ez, ex)
    ey /= np.linalg.norm(ey)
    ez = np.cross(ex, ey)
    ez /= np.linalg.norm(ez)
    basis = np.column_stack([ex, ey, ez])
    assert np.linalg.det(basis) > 0.999

    p = (pos - center) @ basis

    # Iterative shaft-inlier pitch & yaw leveling so the pole runs dead straight along +X!
    f0, f1 = spec["shaft_fit_range"]
    for _ in range(2):
        x_min, x_max = p[:, 0].min(), p[:, 0].max()
        L_raw = max(x_max - x_min, 1e-6)
        t = (p[:, 0] - x_min) / L_raw
        sm = (t >= f0) & (t <= f1)
        if sm.sum() < 6:
            break
        z_med = np.median(p[sm, 2])
        y_med = np.median(p[sm, 1])
        inl = sm & (np.abs(p[:, 2] - z_med) < 0.045 * L_raw) & (np.abs(p[:, 1] - y_med) < 0.045 * L_raw)
        if inl.sum() < 6:
            inl = sm
        slope_z, _ = np.polyfit(p[inl, 0], p[inl, 2], 1)
        slope_y, _ = np.polyfit(p[inl, 0], p[inl, 1], 1)
        pitch_rad = max(-math.radians(18.0), min(math.radians(18.0), -math.atan(slope_z)))
        yaw_rad = max(-math.radians(12.0), min(math.radians(12.0), -math.atan(slope_y)))
        cp, sp = math.cos(pitch_rad), math.sin(pitch_rad)
        px = p[:, 0] * cp - p[:, 2] * sp
        pz = p[:, 0] * sp + p[:, 2] * cp
        p[:, 0], p[:, 2] = px, pz
        cy, sy = math.cos(yaw_rad), math.sin(yaw_rad)
        px = p[:, 0] * cy - p[:, 1] * sy
        py = p[:, 0] * sy + p[:, 1] * cy
        p[:, 0], p[:, 1] = px, py

    # Remove upturned flame ornament & tiny detached speck on flamberge before final scaling
    tris_out = tris.copy()
    uv_out = uv.copy()
    if spec["slug"] == "flam":
        p, uv_out, tris_out = remove_flam_tip_flame_and_speck(p, uv_out, tris_out)

    # Bilateral Y-symmetry yaw refinement across 12 lengthwise bins so shaft & tip lie dead-on Y=0
    bx0, bx1 = float(p[:, 0].min()), float(p[:, 0].max())
    bxs, bys = [], []
    for k in range(12):
        lo_k = bx0 + (bx1 - bx0) * (k / 12.0)
        hi_k = bx0 + (bx1 - bx0) * ((k + 1) / 12.0)
        mk = (p[:, 0] >= lo_k) & (p[:, 0] <= hi_k)
        if mk.sum() >= 3:
            bxs.append(0.5 * (lo_k + hi_k))
            bys.append(float(np.median(p[mk, 1])))
    if len(bxs) >= 4:
        slope_sym, _ = np.polyfit(bxs, bys, 1)
        yaw_sym = max(-math.radians(3.0), min(math.radians(3.0), -math.atan(slope_sym)))
        cy, sy = math.cos(yaw_sym), math.sin(yaw_sym)
        px = p[:, 0] * cy - p[:, 1] * sy
        py = p[:, 0] * sy + p[:, 1] * cy
        p[:, 0], p[:, 1] = px, py

    # Scale to exact target total_length_m
    x_min, x_max = p[:, 0].min(), p[:, 0].max()
    L_leveled = max(x_max - x_min, 1e-6)
    scale = spec["total_length_m"] / L_leveled
    p = p * scale
    x_min, x_max = p[:, 0].min(), p[:, 0].max()
    L_m = x_max - x_min
    t = (p[:, 0] - x_min) / L_m

    # Center shaft cylinder at y = 0, z = 0 using inlier shaft rings
    sm_c = (t >= f0) & (t <= f1)
    if sm_c.sum() >= 6:
        z_med = np.median(p[sm_c, 2])
        y_med = np.median(p[sm_c, 1])
        inl_c = sm_c & (np.abs(p[:, 2] - z_med) < 0.04 * L_m)
        if inl_c.sum() >= 6:
            gy = float(np.median(p[inl_c, 1]))
            gz = float(np.median(p[inl_c, 2]))
        else:
            gy, gz = float(y_med), float(z_med)
    else:
        gy, gz = 0.0, 0.0

    x_grip = x_min + spec["grip_t"] * L_m
    p[:, 0] -= x_grip
    p[:, 1] -= gy
    p[:, 2] -= gz

    # Verify outward CCW winding (signed volume > 0)
    if signed_volume(p, tris_out) < 0.0:
        tris_out = tris_out[:, [0, 2, 1]]

    # Exact metric landmarks relative to tag_grip = (0, 0, 0)
    x_lo = float(p[:, 0].min())
    x_hi = float(p[:, 0].max())
    L_final = x_hi - x_lo
    buttcap_end_m = float(x_lo + spec["buttcap_end_t"] * L_final)
    support_x_m = float(x_lo + spec["support_t"] * L_final)
    hilt_span_m = float(x_lo + spec["hilt_span_t"] * L_final)
    head_x_m = float(x_lo + spec["head_t"] * L_final)
    collar_half_m = float(spec["collar_half_t"] * L_final)

    max_x_idx = int(np.argmax(p[:, 0]))
    muzzle_pos_m = p[max_x_idx].copy()

    tip_mode = spec.get("tip_mode", "max_x")
    if tip_mode == "scythe_crescent_tip":
        # War scythe's razor striking point is the deepest -Z crescent blade tip!
        blade_mask = p[:, 0] >= hilt_span_m
        cand = np.where(blade_mask)[0]
        tip_idx = int(cand[np.argmin(p[cand, 2])])
        tip_pos_m = p[tip_idx].copy()
    elif tip_mode == "curved_glaive_tip":
        # Swept upturned glaive blade terminates at the sharpest apex maximizing (x + z) near x_max!
        cand = np.where(p[:, 0] >= x_hi - 0.05)[0]
        tip_idx = int(cand[np.argmax(p[cand, 0] + p[cand, 2])])
        tip_pos_m = p[tip_idx].copy()
        muzzle_pos_m = tip_pos_m.copy()
    else:
        tip_pos_m = muzzle_pos_m.copy()

    # Compute exact tip stab/hook direction in MD3 XZ symmetry plane (native YZ blade plane)
    stab_mode = spec.get("tip_stab_mode", "forward")
    if stab_mode == "forward":
        tip_stab_dir_md3 = np.array([1.0, 0.0, 0.0], dtype=np.float64)
    elif stab_mode == "hook_tangent":
        dists = np.linalg.norm(p - tip_pos_m, axis=1)
        ring = (dists >= 0.04) & (dists <= 0.14) & (p[:, 2] > tip_pos_m[2] + 0.01)
        back_pt = np.median(p[ring], axis=0)
        v = tip_pos_m - back_pt
        v[1] = 0.0
        tip_stab_dir_md3 = v / max(np.linalg.norm(v), 1e-6)
    else:
        # head_to_tip: natural thrust direction from blade collar toward curved blade apex
        v = tip_pos_m - np.array([head_x_m, 0.0, 0.0], dtype=np.float64)
        v[1] = 0.0
        tip_stab_dir_md3 = v / max(np.linalg.norm(v), 1e-6)

    landmarks = {
        "x_min_m": x_lo,
        "x_max_m": x_hi,
        "total_length_m": L_final,
        "buttcap_end_m": buttcap_end_m,
        "support_x_m": support_x_m,
        "hilt_span_m": hilt_span_m,
        "head_x_m": head_x_m,
        "collar_half_m": collar_half_m,
        "distal_length_m": float(x_hi - hilt_span_m),
        "tip_pos_m": tip_pos_m,
        "muzzle_pos_m": muzzle_pos_m,
        "tip_stab_dir_md3": tip_stab_dir_md3,
    }
    return p, uv_out, tris_out, landmarks


# ---------------------------------------------------------------------------
# Exact Watertight Transverse Plane Slicing (UV-preserving, Crack-free)
# ---------------------------------------------------------------------------
def slice_mesh_at_x(pos: np.ndarray, uv: np.ndarray, tris: np.ndarray, xc: float, eps: float = 1e-5):
    """Split every triangle crossing plane x = xc cleanly into sub-triangles,
    sharing split vertices per (u, v) edge for watertight, UV-continuous topology.
    """
    pos_list = pos.tolist()
    uv_list = uv.tolist()

    for i in range(len(pos_list)):
        if abs(pos_list[i][0] - xc) < eps:
            pos_list[i][0] = float(xc)

    edge_cache: dict[tuple[int, int], int] = {}

    def split_edge(a: int, b: int) -> int:
        key = (a, b) if a < b else (b, a)
        if key in edge_cache:
            return edge_cache[key]
        pa = pos_list[a]
        pb = pos_list[b]
        dx = pb[0] - pa[0]
        alpha = (xc - pa[0]) / dx if abs(dx) > 1e-12 else 0.5
        alpha = max(0.0, min(1.0, alpha))
        new_p = [
            float(xc),
            pa[1] + alpha * (pb[1] - pa[1]),
            pa[2] + alpha * (pb[2] - pa[2]),
        ]
        ua = uv_list[a]
        ub = uv_list[b]
        new_u = [
            ua[0] + alpha * (ub[0] - ua[0]),
            ua[1] + alpha * (ub[1] - ua[1]),
        ]
        idx_new = len(pos_list)
        pos_list.append(new_p)
        uv_list.append(new_u)
        edge_cache[key] = idx_new
        return idx_new

    new_tris = []
    for tri in tris:
        v = [int(tri[0]), int(tri[1]), int(tri[2])]
        s = [pos_list[k][0] - xc for k in v]
        neg = [k for k in range(3) if s[k] < 0.0]
        pos_s = [k for k in range(3) if s[k] > 0.0]
        if not neg or not pos_s:
            new_tris.append(v)
            continue

        zero = [k for k in range(3) if s[k] == 0.0]
        if len(zero) == 1:
            z0 = zero[0]
            a = v[z0]
            b = v[(z0 + 1) % 3]
            c = v[(z0 + 2) % 3]
            m = split_edge(b, c)
            new_tris.append([a, b, m])
            new_tris.append([a, m, c])
        else:
            lone_local = neg[0] if len(neg) == 1 else pos_s[0]
            a = v[lone_local]
            b = v[(lone_local + 1) % 3]
            c = v[(lone_local + 2) % 3]
            mab = split_edge(a, b)
            mac = split_edge(a, c)
            new_tris.append([a, mab, mac])
            new_tris.append([mab, b, c])
            new_tris.append([mab, c, mac])

    return (
        np.asarray(pos_list, dtype=np.float64),
        np.asarray(uv_list, dtype=np.float64),
        np.asarray(new_tris, dtype=np.int64),
    )


def subdivide_distal_shaft_and_head(
    pos: np.ndarray,
    uv: np.ndarray,
    tris: np.ndarray,
    hilt_span_m: float,
    x_max_m: float,
    n_slices: int = DISTAL_SLICES,
):
    """Slice cleanly right at hilt_span_m (so ZERO triangles cross the rigid/flex seam)
    and across n_slices-1 interior planes from hilt_span_m to x_max_m so both upper shaft
    and weapon head bend smoothly with >= 10 lengthwise rings.
    """
    distal_span = x_max_m - hilt_span_m
    cut_xs = [hilt_span_m] + [
        hilt_span_m + distal_span * (k / float(n_slices))
        for k in range(1, n_slices)
    ]
    p, u, t = pos.copy(), uv.copy(), tris.copy()
    for xc in cut_xs:
        p, u, t = slice_mesh_at_x(p, u, t, xc)

    v0 = p[t[:, 0]]
    v1 = p[t[:, 1]]
    v2 = p[t[:, 2]]
    areas2 = np.linalg.norm(np.cross(v1 - v0, v2 - v0), axis=1)
    t = t[areas2 > 1e-11]
    return p, u, t, cut_xs


# ---------------------------------------------------------------------------
# Normals & Gorn Quadratic Cantilever Polearm Flex (Matching BladeFlexState)
# ---------------------------------------------------------------------------
def compute_vertex_normals(pos: np.ndarray, tris: np.ndarray) -> np.ndarray:
    v0 = pos[tris[:, 0]]
    v1 = pos[tris[:, 1]]
    v2 = pos[tris[:, 2]]
    fn = np.cross(v1 - v0, v2 - v0)
    norms = np.zeros_like(pos)
    for k in range(3):
        np.add.at(norms, tris[:, k], fn)
    lens = np.linalg.norm(norms, axis=1, keepdims=True)
    safe = np.where(lens > 1e-12, lens, 1.0)
    out = norms / safe
    bad = lens[:, 0] <= 1e-12
    if np.any(bad):
        out[bad] = np.array([0.0, 1.0, 0.0])
    return out


def flex_schedule_24(distal_span_m: float, lat_ratio: float, arc_ratio: float):
    """24-frame @ 15 fps smooth Gorn whip-flex curve:
      f0      : exact rigid rest pose (0, 0)
      f1..8   : swing flex LEFT (+Y) with upward arc (+Z), peak at f6
      f9..16  : whip-through RIGHT (-Y) with downward arc (-Z), peak at f14
      f17..21 : damped rebound (+Y)
      f22..23 : smooth settle back toward rest (0, 0)
    """
    lat_amp = distal_span_m * lat_ratio
    arc_amp = distal_span_m * arc_ratio
    schedule = []
    for f in range(NUM_FRAMES):
        if f == 0:
            by, bz = 0.0, 0.0
        elif f <= 6:
            s = math.sin(0.5 * math.pi * (f / 6.0))
            by = lat_amp * s
            bz = arc_amp * s
        elif f <= 14:
            u = (f - 6) / 8.0
            c = math.cos(math.pi * u)
            by = lat_amp * c
            bz = arc_amp * c
        elif f <= 19:
            u = (f - 14) / 5.0
            c = math.cos(math.pi * u)
            by = lat_amp * (-0.29 + 0.71 * (-c))
            bz = arc_amp * (-0.25 + 0.60 * (-c))
        else:
            u = (f - 19) / 5.0
            s = 0.5 * (1.0 + math.cos(math.pi * u))
            by = lat_amp * 0.42 * s
            bz = arc_amp * 0.35 * s
        schedule.append((by, bz))
    return schedule


def apply_polearm_flex(
    base_pos: np.ndarray,
    base_norm: np.ndarray,
    hilt_span_m: float,
    distal_span_m: float,
    by: float,
    bz: float,
):
    """Exact match to BladeFlexState in native/controls_scene.cpp:
      w(x) = 0                             for x <= hilt_span_m  (STRICTLY RIGID 2H GRIP SPAN!)
      u = (x - hilt_span_m) / distal_span_m
      w(x) = u^2                           for u <= 1.25
      P(x) = x + (0, by, bz) * w(x)
      n'(x) = unit(n - (1, 0, 0) * (dw/dx * (by*ny + bz*nz)))
    """
    pos = base_pos.copy()
    norm = base_norm.copy()
    if abs(by) < 1e-9 and abs(bz) < 1e-9:
        return pos, norm

    inv_span = 1.0 / max(0.05, distal_span_m)
    flex_mask = base_pos[:, 0] > hilt_span_m + 1e-7
    if not np.any(flex_mask):
        return pos, norm

    u = (base_pos[flex_mask, 0] - hilt_span_m) * inv_span
    w = np.where(u <= 1.25, u * u, 1.5625 + 2.5 * (u - 1.25))
    dw_dx = np.where(u <= 1.25, 2.0 * u, 2.5) * inv_span

    pos[flex_mask, 1] += by * w
    pos[flex_mask, 2] += bz * w

    bn = base_norm[flex_mask]
    dot_bn = by * bn[:, 1] + bz * bn[:, 2]
    nn = bn.copy()
    nn[:, 0] -= dw_dx * dot_bn
    nlen = np.linalg.norm(nn, axis=1, keepdims=True)
    nn = np.where(nlen > 1e-12, nn / np.where(nlen > 1e-12, nlen, 1.0), bn)
    norm[flex_mask] = nn
    return pos, norm


def point_frame_for_bend(pt_m: np.ndarray, hilt_span_m: float, distal_span_m: float, by: float, bz: float):
    """Compute flexed tag position and right-handed tangent orientation matrix (3x3 columns)."""
    inv_span = 1.0 / max(0.05, distal_span_m)
    u = max(0.0, (float(pt_m[0]) - hilt_span_m) * inv_span)
    w = u * u if u <= 1.25 else (1.5625 + 2.5 * (u - 1.25))
    dw_dx = (2.0 * u if u <= 1.25 else 2.5) * inv_span

    p = pt_m.copy()
    p[1] += by * w
    p[2] += bz * w

    ex = np.array([1.0, dw_dx * by, dw_dx * bz], dtype=np.float64)
    ex /= np.linalg.norm(ex)
    up_ref = np.array([0.0, 0.0, 1.0], dtype=np.float64)
    ey = np.cross(up_ref, ex)
    ey /= np.linalg.norm(ey)
    ez = np.cross(ex, ey)
    ez /= np.linalg.norm(ez)
    rot = np.column_stack([ex, ey, ez])
    return p, rot


# ---------------------------------------------------------------------------
# 256x256 PSX / Saturn RGB555 + 4x4 Bayer-Dithered TGA Skin Authoring
# ---------------------------------------------------------------------------
def rasterize_uv_zone_masks(pos: np.ndarray, uv: np.ndarray, tris: np.ndarray, landmarks: dict, spec: dict, size: int = 256):
    """Project 3D polearm zones into UV space:
      1 = blade / weapon head (with outer cutting-edge glint score)
      2 = collar / tsuba / buttcap finial / metal fittings
      3 = primary & support oxblood leather hand wraps
      4 = pole shaft (dark aged wood / iron-ash)
    """
    zone = np.zeros((size, size), dtype=np.uint8)
    edge_score = np.zeros((size, size), dtype=np.float32)

    butt_end = landmarks["buttcap_end_m"]
    sup_x = landmarks["support_x_m"]
    head_x = landmarks["head_x_m"]
    col_h = landmarks["collar_half_m"]
    x_hi = landmarks["x_max_m"]
    double_edged = bool(spec["double_edged"])

    # Compute local head Z-extents along X to highlight sharpened cutting edges!
    head_pts = pos[pos[:, 0] >= head_x - col_h]
    n_bins = 28
    x_lo_b = head_x - col_h
    bin_z_min = np.full(n_bins, -0.02, dtype=np.float64)
    bin_z_max = np.full(n_bins, +0.02, dtype=np.float64)
    if len(head_pts) > 0:
        for b in range(n_bins):
            bx0 = x_lo_b + (x_hi - x_lo_b) * (b / n_bins)
            bx1 = x_lo_b + (x_hi - x_lo_b) * ((b + 1) / n_bins)
            m = (head_pts[:, 0] >= bx0) & (head_pts[:, 0] <= bx1)
            if m.any():
                bin_z_min[b] = head_pts[m, 2].min()
                bin_z_max[b] = head_pts[m, 2].max()

    v_edge = np.zeros(len(pos), dtype=np.float32)
    for i, p in enumerate(pos):
        if p[0] >= x_lo_b:
            bf = (p[0] - x_lo_b) / max(x_hi - x_lo_b, 1e-6)
            bi = max(0, min(n_bins - 1, int(bf * n_bins)))
            z_lo, z_hi = bin_z_min[bi], bin_z_max[bi]
            span = max(z_hi - z_lo, 0.012)
            if double_edged:
                z_mid = 0.5 * (z_lo + z_hi)
                rel = min(1.0, abs(p[2] - z_mid) / (0.5 * span))
            else:
                # Single-edged: cutting edge is along -Z (bottom contour) + forward tip!
                rel_edge = 1.0 - np.clip((p[2] - z_lo) / (0.45 * span), 0.0, 1.0)
                rel_tip = np.clip((bf - 0.82) / 0.18, 0.0, 1.0)
                rel = max(rel_edge, rel_tip)
            v_edge[i] = float(rel ** 1.35)

    for a, b, c in tris:
        tri_uv = uv[[a, b, c]] % 1.0
        ux = tri_uv[:, 0] * size
        uy = tri_uv[:, 1] * size
        x0 = max(0, int(math.floor(ux.min())))
        x1 = min(size - 1, int(math.ceil(ux.max())))
        y0 = max(0, int(math.floor(uy.min())))
        y1 = min(size - 1, int(math.ceil(uy.max())))
        if x0 > x1 or y0 > y1:
            continue
        den = (uy[1] - uy[2]) * (ux[0] - ux[2]) + (ux[2] - ux[1]) * (uy[0] - uy[2])
        if abs(den) < 1e-8:
            continue
        yy, xx = np.mgrid[y0 : y1 + 1, x0 : x1 + 1]
        xx = xx + 0.5
        yy = yy + 0.5
        wa = ((uy[1] - uy[2]) * (xx - ux[2]) + (ux[2] - ux[1]) * (yy - uy[2])) / den
        wb = ((uy[2] - uy[0]) * (xx - ux[2]) + (ux[0] - ux[2]) * (yy - uy[2])) / den
        wc = 1.0 - wa - wb
        m = (wa >= -1e-4) & (wb >= -1e-4) & (wc >= -1e-4)
        if not m.any():
            continue

        # Per-pixel barycentric 3D (px, pz) ensures razor-crisp leather grip bands & collar
        # boundaries even across long low-poly shaft triangles!
        px = wa * pos[a, 0] + wb * pos[b, 0] + wc * pos[c, 0]
        pz = wa * pos[a, 2] + wb * pos[b, 2] + wc * pos[c, 2]
        col_max_z = float(spec.get("collar_max_z_m", 0.042))

        z_px = np.full(px.shape, 4, dtype=np.uint8)  # default: pole shaft
        # 3: primary & support oxblood leather hand wraps (strictly on shaft)
        m_g = ((np.abs(px) < 0.072) | (np.abs(px - sup_x) < 0.072)) & (np.abs(pz) < 0.034)
        z_px[m_g] = 3
        # 2: buttcap finial and shaft-to-blade collar / tsuba / bolster
        m_c = (px < butt_end) | ((np.abs(px - head_x) <= col_h) & (np.abs(pz) <= col_max_z))
        z_px[m_c] = 2
        # 1: weapon head / blade (overrides collar wherever curved blade horns sweep back outside collar_max_z!)
        m_b = px > (head_x + col_h * 0.55)
        if spec["slug"] == "scythe":
            m_b = m_b | (pz < -0.045)
        else:
            m_b = m_b | ((px > head_x - col_h * 1.4) & (np.abs(pz) > col_max_z))
        z_px[m_b] = 1

        sub_z = zone[y0 : y1 + 1, x0 : x1 + 1]
        sub_z[m] = z_px[m]
        m_be = m & (z_px == 1)
        if m_be.any():
            es = np.clip(wa * v_edge[a] + wb * v_edge[b] + wc * v_edge[c], 0.0, 1.0)
            sub_e = edge_score[y0 : y1 + 1, x0 : x1 + 1]
            sub_e[m_be] = es[m_be]

    # Dilate zone masks by 4 px into UV gutter bleed so nearest/linear sampling never hits seams
    for _ in range(4):
        unmapped = zone == 0
        if not unmapped.any():
            break
        for dy, dx in ((-1, 0), (1, 0), (0, -1), (0, 1)):
            sz = np.roll(np.roll(zone, dy, axis=0), dx, axis=1)
            se = np.roll(np.roll(edge_score, dy, axis=0), dx, axis=1)
            fill = unmapped & (sz > 0)
            zone[fill] = sz[fill]
            edge_score[fill] = se[fill]
            unmapped = zone == 0

    return zone, edge_score


def author_psx_skin(src_img: Image.Image, pos: np.ndarray, uv: np.ndarray, tris: np.ndarray, landmarks: dict, spec: dict):
    """Author a crisp 256x256 uncompressed 32-bit TGA with RGB555 (<=32 levels/ch)
    + 4x4 Bayer ordered dithering in Vesper Ossuary's dark-gothic infirmary palette.
    """
    size = 256
    resized = src_img.convert("RGB").resize((size, size), Image.Resampling.LANCZOS)
    resized = resized.filter(ImageFilter.UnsharpMask(radius=1.1, percent=135, threshold=3))
    src = np.asarray(resized, dtype=np.float32) / 255.0

    zone, edge_score = rasterize_uv_zone_masks(pos, uv, tris, landmarks, spec, size=size)
    pal = spec["palette"]
    luma = src @ np.array([0.2126, 0.7152, 0.0722], dtype=np.float32)

    yy, xx = np.mgrid[0:size, 0:size].astype(np.float32)
    fine_grain = (
        np.sin(xx * 0.73 + yy * 0.31) * np.cos(xx * 0.29 - yy * 0.67) * 0.022
    ).astype(np.float32)

    out = src.copy()

    # 1. BLADE / WEAPON HEAD (zone == 1 or fallback 0)
    m_blade = (zone == 1) | (zone == 0)
    if m_blade.any():
        bl_luma = np.clip((luma - 0.10) * 1.28 + 0.09, 0.0, 1.0)
        fuller_dip = 0.78 + 0.32 * edge_score
        edge_glint = np.clip((edge_score - 0.58) / 0.42, 0.0, 1.0) ** 1.35
        steel_tone = np.clip(bl_luma * fuller_dip + fine_grain, 0.0, 1.0)

        dark = np.asarray(pal["blade_dark"], dtype=np.float32)
        tint = np.asarray(pal["blade_tint"], dtype=np.float32)
        edge_c = np.asarray(pal["blade_edge"], dtype=np.float32)
        src_mix = float(pal.get("blade_src_mix", 0.40))

        steel_ramp = dark * (1.0 - steel_tone[..., None]) + tint * (steel_tone[..., None] * 0.95)
        blade_rgb = src_mix * np.clip(src * (0.45 + 0.75 * tint), 0.0, 1.0) + (1.0 - src_mix) * steel_ramp
        glint_w = float(pal.get("edge_glint_boost", 0.46))
        blade_rgb = blade_rgb * (1.0 - glint_w * edge_glint[..., None]) + edge_c * (
            glint_w * edge_glint[..., None] * (0.60 + 0.40 * bl_luma[..., None])
        )
        out[m_blade] = np.clip(blade_rgb[m_blade], 0.0, 1.0)

    # 2. COLLAR / TSUBA / BUTTCAP FINIAL (zone == 2)
    m_col = zone == 2
    if m_col.any():
        gd_luma = np.clip((luma - 0.07) * 1.25 + 0.08, 0.0, 1.0)
        gtint = np.asarray(pal["collar_tint"], dtype=np.float32)
        patina = np.asarray(pal["collar_patina"], dtype=np.float32)
        col_rgb = np.clip(src * (0.52 + 0.58 * gtint), 0.0, 1.0)
        brass_hi = np.clip(gd_luma[..., None] * gtint * 0.95, 0.0, 1.0)
        col_rgb = 0.48 * col_rgb + 0.52 * brass_hi
        recess = np.clip((0.36 - gd_luma) / 0.36, 0.0, 1.0) * 0.44
        col_rgb = col_rgb * (1.0 - recess[..., None]) + patina * recess[..., None]
        out[m_col] = np.clip(col_rgb[m_col], 0.0, 1.0)

    # 3. TWO-HAND OXBLOOD LEATHER GRIP WRAPS (zone == 3)
    m_grip = zone == 3
    if m_grip.any():
        gr_luma = np.clip((luma - 0.05) * 1.30 + 0.08, 0.0, 1.0)
        g_hi = np.asarray(pal["grip_rgb"], dtype=np.float32)
        g_lo = np.asarray(pal["grip_dark"], dtype=np.float32)
        rib = 0.5 + 0.5 * np.sin((xx * 0.48 + yy * 0.34))
        tone = np.clip(0.72 * gr_luma + 0.28 * rib, 0.0, 1.0)
        grip_rgb = g_lo * (1.0 - tone[..., None]) + g_hi * (tone[..., None] * 1.18)
        grip_rgb = 0.74 * grip_rgb + 0.26 * (src * np.array([1.05, 0.60, 0.56], dtype=np.float32))
        out[m_grip] = np.clip(grip_rgb[m_grip], 0.0, 1.0)

    # 4. POLE SHAFT (zone == 4): aged dark walnut/ash wood & forged iron grain
    m_shaft = zone == 4
    if m_shaft.any():
        sh_luma = np.clip((luma - 0.06) * 1.26 + 0.10, 0.0, 1.0)
        s_hi = np.asarray(pal["shaft_tint"], dtype=np.float32)
        s_lo = np.asarray(pal["shaft_dark"], dtype=np.float32)
        grain = 0.5 + 0.5 * np.sin(xx * 0.18 + yy * 0.62)
        tone = np.clip(0.80 * sh_luma + 0.20 * grain, 0.0, 1.0)
        shaft_rgb = s_lo * (1.0 - tone[..., None]) + s_hi * (tone[..., None] * 1.25)
        shaft_rgb = 0.62 * shaft_rgb + 0.38 * np.clip(src * (0.65 + 0.55 * s_hi), 0.0, 1.0)
        out[m_shaft] = np.clip(shaft_rgb[m_shaft], 0.0, 1.0)

    # Subtle dark-gothic contrast lift
    out = np.clip((out - 0.5) * 1.10 + 0.5, 0.0, 1.0)

    # Authentic Sega Saturn / PSX 4x4 Bayer ordered dither + exact RGB555 (5-bit/ch = 32 levels)
    bayer = BAYER_4X4[np.arange(size)[:, None] % 4, np.arange(size)[None, :] % 4]
    levels = 31.0
    out_dithered = out + (bayer / levels)[..., None] * 1.15
    q5 = np.round(np.clip(out_dithered, 0.0, 1.0) * levels).astype(np.int32)
    # Exact 5-bit -> 8-bit expansion (guarantees <= 32 unique levels per channel!)
    u8_rgb = ((q5 << 3) | (q5 >> 2)).astype(np.uint8)

    # Pack uncompressed 32-bit BGRA bottom-left TGA (matching vesper::vr::decodeRelicTga)
    rgba = np.full((size, size, 4), 255, dtype=np.uint8)
    rgba[:, :, :3] = u8_rgb
    rgba_bottomup = rgba[::-1].copy()
    header = struct.pack("<BBB5xHHHHBB", 0, 0, 2, 0, 0, size, size, 32, 8)
    return header + rgba_bottomup[:, :, [2, 1, 0, 3]].tobytes(), u8_rgb


# ---------------------------------------------------------------------------
# Compliant Multi-Frame MD3 v15 Exporter (matches native/md3.cpp)
# ---------------------------------------------------------------------------
def write_md3(
    path: Path,
    surf_name: str,
    shader_path: str,
    uv: np.ndarray,
    tris: np.ndarray,
    frames_pn: list,
    tags: list,
    frame_names: list[str],
):
    num_frames = len(frames_pn)
    num_verts = len(uv)
    num_tris = len(tris)
    if num_verts > 4096:
        raise ValueError(f"{path.name}: vertex count {num_verts} > 4096 MD3 limit")
    if num_tris > 2800:
        raise ValueError(f"{path.name}: triangle count {num_tris} > 2800 budget")
    if not np.isfinite(uv).all():
        raise ValueError(f"{path.name}: non-finite UVs")

    pack = struct.pack
    per_frame_coords = []
    xyzn_chunks = []

    for f in range(num_frames):
        pos_m, norm = frames_pn[f]
        if not np.isfinite(pos_m).all() or not np.isfinite(norm).all():
            raise ValueError(f"{path.name}: non-finite positions/normals in frame {f}")
        pos_md3 = pos_m * MD3_SCALE
        per_frame_coords.append(pos_md3)

        nx, ny, nz = norm[:, 0], norm[:, 1], norm[:, 2]
        lat = np.rint(np.arctan2(ny, nx) * (128.0 / np.pi)).astype(np.int64) % 256
        lng = np.rint(np.arccos(np.clip(nz, -1.0, 1.0)) * (128.0 / np.pi)).astype(np.int64) % 256
        norm_code = ((lat << 8) | lng).astype(np.uint16).view(np.int16)

        xyz_q = np.rint(pos_md3 * 64.0).astype("<i2")
        xyzn = np.empty((num_verts, 4), dtype="<i2")
        xyzn[:, :3] = xyz_q
        xyzn[:, 3] = norm_code
        xyzn_chunks.append(xyzn.tobytes())

    # Reverse triangle winding on write because native/md3.cpp reads {c, b, a} back to CCW!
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
    surface_blob = surf_hdr + idx_bytes + shader_bytes + st_bytes + xyzn_bytes

    frames_blob = bytearray()
    for f in range(num_frames):
        coords = per_frame_coords[f]
        lo = coords.min(axis=0)
        hi = coords.max(axis=0)
        center = 0.5 * (lo + hi)
        radius = float(np.linalg.norm(coords - center, axis=1).max())
        fname = frame_names[f][:15]
        frames_blob.extend(
            pack(
                "<10f16s",
                float(lo[0]), float(lo[1]), float(lo[2]),
                float(hi[0]), float(hi[1]), float(hi[2]),
                float(center[0]), float(center[1]), float(center[2]),
                radius,
                fname.encode("utf-8"),
            )
        )

    num_tags = len(tags)
    tags_blob = bytearray()
    for f in range(num_frames):
        for tag_name, frames_ta in tags:
            origin_m, axis = frames_ta[f]
            orig = np.asarray(origin_m, dtype=np.float64) * MD3_SCALE
            ax = np.asarray(axis, dtype=np.float64)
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
    ofs_eof = ofs_surfaces + len(surface_blob)

    header = pack(
        "<4si64s9i",
        b"IDP3",
        15,
        path.stem.encode("utf-8")[:63],
        0,
        num_frames,
        num_tags,
        1,
        0,
        ofs_frames,
        ofs_tags,
        ofs_surfaces,
        ofs_eof,
    )
    path.write_bytes(header + frames_blob + tags_blob + surface_blob)


# ---------------------------------------------------------------------------
# Crisp Nearest-Neighbor PSX / Saturn 4-View Studio Renderer
# ---------------------------------------------------------------------------
FONT = ImageFont.load_default_imagefont()


def draw_scaled_text(canvas: Image.Image, xy: tuple[int, int], value: str, scale: int, colour: tuple[int, int, int], max_width: int | None = None):
    box = FONT.getbbox(value)
    tile = Image.new("RGBA", (box[2] - box[0] + 2, box[3] - box[1] + 2))
    ImageDraw.Draw(tile).text((1 - box[0], 1 - box[1]), value, font=FONT, fill=colour)
    tw, th = tile.width * scale, tile.height * scale
    if max_width is not None and tw > max_width:
        th = max(1, int(round(th * max_width / float(tw))))
        tw = max_width
    tile = tile.resize((tw, th), Image.Resampling.NEAREST)
    canvas.paste(tile, xy, tile)


def read_md3_frame(md3_path: Path, frame: int):
    data = md3_path.read_bytes()
    hdr = struct.unpack_from("<4si64s9i", data)
    os = hdr[10]
    sf = struct.unpack_from("<4s64s10i", data, os)
    _, _, _, frames, _, verts, triangles, tri_off, _, uv_off, xyz_off, _ = sf
    f_idx = max(0, min(frame, frames - 1))
    tris = np.frombuffer(data, dtype="<i4", count=triangles * 3, offset=os + tri_off).reshape(-1, 3)[:, ::-1].copy()
    uv = np.frombuffer(data, dtype="<f4", count=verts * 2, offset=os + uv_off).reshape(-1, 2).copy()
    raw = np.frombuffer(data, dtype="<i2", count=verts * 4, offset=os + xyz_off + f_idx * verts * 8).reshape(-1, 4)
    pts = raw[:, :3].astype(np.float64) / (64.0 * MD3_SCALE)
    return pts, tris, uv


def raster_view(
    pts: np.ndarray,
    tris: np.ndarray,
    uv: np.ndarray,
    tex_rgb_u8: np.ndarray,
    right: np.ndarray,
    up: np.ndarray,
    width: int = 620,
    height: int = 430,
    pad: float = 0.08,
    crop_mask: np.ndarray | None = None,
    ghost_pts: np.ndarray | None = None,
    bg_top=(24, 27, 33),
    bg_bot=(15, 17, 21),
    markers: dict | None = None,
):
    right = right / np.linalg.norm(right)
    up = up - np.dot(up, right) * right
    up = up / np.linalg.norm(up)
    depth_dir = np.cross(right, up)

    grad = np.linspace(0.0, 1.0, height, dtype=np.float32)[:, None, None]
    bg = np.asarray(bg_top, dtype=np.float32) * (1.0 - grad) + np.asarray(bg_bot, dtype=np.float32) * grad
    img = np.broadcast_to(bg, (height, width, 3)).astype(np.uint8).copy()
    zbuf = np.full((height, width), -np.inf, dtype=np.float64)

    fit_pts = pts[crop_mask] if (crop_mask is not None and crop_mask.any()) else pts
    if ghost_pts is not None:
        fit_pts = np.concatenate([fit_pts, ghost_pts], axis=0)

    fx = fit_pts @ right
    fy = fit_pts @ up
    span_x = max(np.ptp(fx), 1e-5)
    span_y = max(np.ptp(fy), 1e-5)
    sc = min((width * (1.0 - 2 * pad)) / span_x, (height * (1.0 - 2 * pad)) / span_y)
    cx = 0.5 * (fx.min() + fx.max())
    cy = 0.5 * (fy.min() + fy.max())

    def proj(p_arr):
        px = (p_arr @ right - cx) * sc + width * 0.5
        py = height * 0.5 - (p_arr @ up - cy) * sc
        pz = p_arr @ depth_dir
        return px, py, pz

    pil_bg = Image.fromarray(img)
    bg_draw = ImageDraw.Draw(pil_bg)
    for gx in range(40, width, 40):
        bg_draw.line([(gx, 0), (gx, height)], fill=(29, 32, 39))
    for gy in range(40, height, 40):
        bg_draw.line([(0, gy), (width, gy)], fill=(29, 32, 39))

    if ghost_pts is not None:
        gpx, gpy, _ = proj(ghost_pts)
        for a, b, c in tris:
            poly = [(float(gpx[a]), float(gpy[a])), (float(gpx[b]), float(gpy[b])), (float(gpx[c]), float(gpy[c]))]
            bg_draw.polygon(poly, fill=(38, 44, 56), outline=(58, 68, 86))

    img = np.asarray(pil_bg).copy()

    x, y, z = proj(pts)
    th, tw = tex_rgb_u8.shape[:2]
    key_dir = np.array([0.35, -0.58, 0.74])
    key_dir /= np.linalg.norm(key_dir)
    rim_dir = np.array([-0.52, 0.72, -0.45])
    rim_dir /= np.linalg.norm(rim_dir)

    for a, b, c in tris:
        x0 = max(0, int(math.floor(min(x[a], x[b], x[c]))))
        x1 = min(width - 1, int(math.ceil(max(x[a], x[b], x[c]))))
        y0 = max(0, int(math.floor(min(y[a], y[b], y[c]))))
        y1 = min(height - 1, int(math.ceil(max(y[a], y[b], y[c]))))
        if x0 > x1 or y0 > y1:
            continue
        den = (y[b] - y[c]) * (x[a] - x[c]) + (x[c] - x[b]) * (y[a] - y[c])
        if abs(den) < 1e-8:
            continue
        yy, xx = np.mgrid[y0 : y1 + 1, x0 : x1 + 1]
        xx = xx + 0.5
        yy = yy + 0.5
        wa = ((y[b] - y[c]) * (xx - x[c]) + (x[c] - x[b]) * (yy - y[c])) / den
        wb = ((y[c] - y[a]) * (xx - x[c]) + (x[a] - x[c]) * (yy - y[c])) / den
        wc = 1.0 - wa - wb
        dp = wa * z[a] + wb * z[b] + wc * z[c]
        mask = (wa >= -1e-5) & (wb >= -1e-5) & (wc >= -1e-5) & (dp > zbuf[y0 : y1 + 1, x0 : x1 + 1])
        if not mask.any():
            continue

        t = wa[..., None] * uv[a] + wb[..., None] * uv[b] + wc[..., None] * uv[c]
        tx = np.clip(np.floor((t[..., 0] % 1.0) * tw).astype(int), 0, tw - 1)
        ty = np.clip(np.floor((t[..., 1] % 1.0) * th).astype(int), 0, th - 1)
        tex = tex_rgb_u8[ty, tx].astype(np.float32)

        fn = np.cross(pts[b] - pts[a], pts[c] - pts[a])
        nl = np.linalg.norm(fn)
        if nl < 1e-12:
            lit_rgb = np.array([1.0, 0.98, 0.95], dtype=np.float32)
        else:
            fn = fn / nl
            nd1 = max(0.0, abs(float(np.dot(fn, key_dir))))
            nd2 = max(0.0, abs(float(np.dot(fn, rim_dir))))
            lit_rgb = (
                np.array([0.48, 0.49, 0.53], dtype=np.float32)
                + np.array([0.74, 0.68, 0.58], dtype=np.float32) * nd1
                + np.array([0.24, 0.32, 0.38], dtype=np.float32) * (nd2 ** 1.4)
            )
        col = np.clip(tex * lit_rgb[None, None, :], 0, 255).astype(np.uint8)
        target = img[y0 : y1 + 1, x0 : x1 + 1]
        target[mask] = col[mask]
        zbuf[y0 : y1 + 1, x0 : x1 + 1][mask] = dp[mask]

    pil_out = Image.fromarray(img)
    odraw = ImageDraw.Draw(pil_out)

    if markers:
        # Dashed amber rigid/flex boundary at x = hilt_span_m
        if "hilt_span_m" in markers:
            hs = markers["hilt_span_m"]
            half_bar = markers.get("bar_half_m", 0.14)
            p_lo = np.array([[hs, 0.0, -half_bar]])
            p_hi = np.array([[hs, 0.0, +half_bar]])
            hx0, hy0, _ = proj(p_lo)
            hx1, hy1, _ = proj(p_hi)
            for k in range(0, 12, 2):
                t0, t1 = k / 12.0, (k + 1) / 12.0
                odraw.line(
                    [
                        (hx0[0] + t0 * (hx1[0] - hx0[0]), hy0[0] + t0 * (hy1[0] - hy0[0])),
                        (hx0[0] + t1 * (hx1[0] - hx0[0]), hy0[0] + t1 * (hy1[0] - hy0[0])),
                    ],
                    fill=(235, 178, 76),
                    width=2,
                )

        # Blade segment line (head -> tip) in subtle dashed emerald
        if "head" in markers and "tip" in markers and markers.get("draw_blade_seg"):
            h_pt = np.array([markers["head"]], dtype=np.float64)
            t_pt = np.array([markers["tip"]], dtype=np.float64)
            hx0, hy0, _ = proj(h_pt)
            tx0, ty0, _ = proj(t_pt)
            for k in range(0, 14, 2):
                a0, a1 = k / 14.0, (k + 1) / 14.0
                odraw.line(
                    [
                        (hx0[0] + a0 * (tx0[0] - hx0[0]), hy0[0] + a0 * (ty0[0] - hy0[0])),
                        (hx0[0] + a1 * (tx0[0] - hx0[0]), hy0[0] + a1 * (ty0[0] - hy0[0])),
                    ],
                    fill=(88, 214, 128),
                    width=1,
                )

        def draw_arrow_3d(origin_3d, dir_3d, length_m, color, width=2):
            p0 = np.array([origin_3d], dtype=np.float64)
            p1 = np.array([np.asarray(origin_3d, dtype=np.float64) + np.asarray(dir_3d, dtype=np.float64) * length_m], dtype=np.float64)
            ax0, ay0, _ = proj(p0)
            ax1, ay1, _ = proj(p1)
            x0a, y0a, x1a, y1a = float(ax0[0]), float(ay0[0]), float(ax1[0]), float(ay1[0])
            odraw.line([(x0a, y0a), (x1a, y1a)], fill=color, width=width)
            dx, dy = x1a - x0a, y1a - y0a
            ln = math.hypot(dx, dy)
            if ln > 4.0:
                ux, uy = dx / ln, dy / ln
                px, py = -uy, ux
                ah = 7.0
                aw = 4.0
                odraw.polygon(
                    [
                        (x1a, y1a),
                        (x1a - ux * ah + px * aw, y1a - uy * ah + py * aw),
                        (x1a - ux * ah - px * aw, y1a - uy * ah - py * aw),
                    ],
                    fill=color,
                )

        # Edge normal arrow(s): -Z MD3 (= -Y native) crimson; +Z MD3 (= +Y native) cyan if double-edged
        if "edge_anchor" in markers:
            ea = markers["edge_anchor"]
            alen = markers.get("arrow_len_m", 0.085)
            draw_arrow_3d(ea, [0.0, 0.0, -1.0], alen, (244, 92, 76), width=2)
            if markers.get("double_edged"):
                ea_top = markers.get("edge_anchor_top", ea)
                draw_arrow_3d(ea_top, [0.0, 0.0, +1.0], alen, (96, 216, 248), width=2)

        # Tip stab/hook direction arrow from tag_tip in bright gold
        if "tip" in markers and "tip_stab_dir_md3" in markers:
            alen_t = markers.get("tip_arrow_len_m", 0.09)
            draw_arrow_3d(markers["tip"], markers["tip_stab_dir_md3"], alen_t, (250, 218, 88), width=2)

        # Tag markers: grip (RED), support (CYAN), head/guard (GREEN), tip (GOLD diamond)
        if "grip" in markers:
            gx, gy, _ = proj(np.array([markers["grip"]]))
            odraw.ellipse([(gx[0] - 6, gy[0] - 6), (gx[0] + 6, gy[0] + 6)], outline=(240, 88, 80), width=2)
            odraw.line([(gx[0] - 9, gy[0]), (gx[0] + 9, gy[0])], fill=(240, 88, 80), width=1)
        if "support" in markers:
            sx, sy, _ = proj(np.array([markers["support"]]))
            odraw.ellipse([(sx[0] - 6, sy[0] - 6), (sx[0] + 6, sy[0] + 6)], outline=(78, 215, 232), width=2)
            odraw.line([(sx[0] - 9, sy[0]), (sx[0] + 9, sy[0])], fill=(78, 215, 232), width=1)
        if "head" in markers:
            hx, hy, _ = proj(np.array([markers["head"]]))
            odraw.rectangle([(hx[0] - 5, hy[0] - 5), (hx[0] + 5, hy[0] + 5)], outline=(112, 224, 132), width=2)
        if "tip" in markers:
            tx, ty, _ = proj(np.array([markers["tip"]]))
            d = 6
            odraw.polygon(
                [(tx[0], ty[0] - d), (tx[0] + d, ty[0]), (tx[0], ty[0] + d), (tx[0] - d, ty[0])],
                outline=(248, 214, 96),
            )

    return pil_out


def render_4view_sheet(md3_path: Path, skin_tga_path: Path, out_png: Path, spec: dict, landmarks: dict, stats: dict):
    """Render 4-panel studio inspection sheet per polearm:
      TL: 1. Left Side Full Profile (f0 rest, grip=RED, support=CYAN, rigid seam=AMBER, head=GREEN, tip=GOLD)
      TR: 2. Right 3/4 Perspective View (f0 rest, full weapon & RGB555/Bayer TGA skin)
      BL: 3. Blade / Weapon-Head Macro Close-Up (3/4 zoom on shaft-to-blade collar & head)
      BR: 4. Two-Hand Grip + Gorn Flex Preview (f6 peak flex vs f0 rest ghost, 0.000mm rigid 2H shaft)
    """
    pts0, tris, uv = read_md3_frame(md3_path, 0)
    pts_flex, _, _ = read_md3_frame(md3_path, PEAK_FLEX_FRAME)
    tex_u8 = np.asarray(Image.open(skin_tga_path).convert("RGB"))

    hilt_span = landmarks["hilt_span_m"]
    sup_x = landmarks["support_x_m"]
    head_x = landmarks["head_x_m"]
    tip_p = landmarks["tip_pos_m"]
    stab_dir_md3 = landmarks["tip_stab_dir_md3"].tolist()

    # Anchor edge normal arrow on actual mid-blade cutting edge contour (-Z bottom, +Z top if double-edged)
    mid_x = 0.5 * (head_x + landmarks["x_max_m"])
    if spec["slug"] == "scythe":
        mid_m = (pts0[:, 0] >= head_x + 0.10) & (pts0[:, 2] < -0.10) & (pts0[:, 2] > -0.35)
    else:
        mid_m = np.abs(pts0[:, 0] - mid_x) < 0.06
    if mid_m.any():
        edge_bot_z = float(pts0[mid_m, 2].min())
        edge_top_z = float(pts0[mid_m, 2].max())
        edge_mid_x = float(np.median(pts0[mid_m, 0]))
    else:
        edge_bot_z, edge_top_z, edge_mid_x = -0.05, +0.05, mid_x
    edge_anchor_bot = [edge_mid_x, 0.0, edge_bot_z]
    edge_anchor_top = [edge_mid_x, 0.0, edge_top_z]

    profile_markers = {
        "grip": [0.0, 0.0, 0.0],
        "support": [sup_x, 0.0, 0.0],
        "head": [head_x, 0.0, 0.0],
        "tip": tip_p.tolist(),
        "draw_blade_seg": True,
        "edge_anchor": edge_anchor_bot,
        "edge_anchor_top": edge_anchor_top,
        "double_edged": bool(spec["double_edged"]),
        "tip_stab_dir_md3": stab_dir_md3,
        "arrow_len_m": 0.09,
        "tip_arrow_len_m": 0.10,
        "hilt_span_m": hilt_span,
        "bar_half_m": 0.16,
    }

    # Panel 1: Left Side Full Profile (+X right, +Z up)
    p1 = raster_view(
        pts0, tris, uv, tex_u8,
        right=np.array([1.0, 0.0, 0.0]),
        up=np.array([0.0, 0.0, 1.0]),
        pad=0.09,
        markers=profile_markers,
    )

    # Panel 2: Right 3/4 View (angled to show bevels, head relief, collars & skin)
    p2 = raster_view(
        pts0, tris, uv, tex_u8,
        right=np.array([0.88, -0.47, 0.0]),
        up=np.array([0.14, 0.26, 0.95]),
        pad=0.07,
    )

    # Panel 3: Blade / Weapon-Head Macro Close-Up
    head_crop = pts0[:, 0] >= (head_x - 0.10)
    if spec["slug"] == "scythe":
        head_crop = head_crop | (pts0[:, 2] < -0.04)
    p3 = raster_view(
        pts0, tris, uv, tex_u8,
        right=np.array([0.88, -0.47, 0.0]),
        up=np.array([0.13, 0.24, 0.96]),
        pad=0.11,
        crop_mask=head_crop,
        markers={
            "head": [head_x, 0.0, 0.0],
            "tip": tip_p.tolist(),
            "draw_blade_seg": True,
            "edge_anchor": edge_anchor_bot,
            "edge_anchor_top": edge_anchor_top,
            "double_edged": bool(spec["double_edged"]),
            "tip_stab_dir_md3": stab_dir_md3,
            "arrow_len_m": 0.065,
            "tip_arrow_len_m": 0.075,
        },
    )

    # Panel 4: Two-Hand Grip + Live Gorn Flex Preview (elevated top-oblique 3/4)
    p4 = raster_view(
        pts_flex, tris, uv, tex_u8,
        right=np.array([0.96, 0.20, 0.16]),
        up=np.array([-0.24, 0.91, 0.34]),
        pad=0.08,
        ghost_pts=pts0,
        markers={
            "grip": [0.0, 0.0, 0.0],
            "support": [sup_x, 0.0, 0.0],
            "hilt_span_m": hilt_span,
            "bar_half_m": 0.14,
        },
    )

    pw, ph = 620, 430
    margin = 16
    head_h = 54
    label_h = 24
    cw = margin * 3 + pw * 2
    ch = head_h + margin * 2 + (ph + label_h) * 2
    canvas = Image.new("RGB", (cw, ch), (11, 13, 16))
    draw = ImageDraw.Draw(canvas)

    header_str = (
        f"{spec['code']} {spec['label'].upper()} ({spec['source_file']} -> {spec['balance_slot'].upper()}) | "
        f"{stats['triangles']} TRIS | LEN {landmarks['total_length_m']*100:.0f}CM | "
        f"2H SPAN {sup_x*100:.0f}CM | FLEX {stats['max_tip_flex_cm']:.1f}CM"
    )
    draw_scaled_text(canvas, (margin, 14), header_str, 2, (234, 220, 188), max_width=cw - margin * 2)

    panels = [
        (0, 0, p1, f"1. LEFT FULL PROFILE (GRIP=RED, SUP={sup_x*100:.0f}CM CYAN, SEAM={hilt_span*100:.0f}CM, HEAD=GRN)"),
        (1, 0, p2, "2. RIGHT 3/4 FULL VIEW (256X256 RGB555 + 4X4 BAYER TGA SKIN)"),
        (0, 1, p3, f"3. BLADE / WEAPON-HEAD CLOSE-UP (HEAD X={head_x*100:.0f}CM | TIP DIAMOND)"),
        (1, 1, p4, f"4. 2H GRIP + GORN FLEX F{PEAK_FLEX_FRAME} (GRIP/SUP DRIFT {stats['max_hilt_drift_mm']:.3f}MM | FLEX {stats['max_tip_flex_cm']:.1f}CM)"),
    ]
    for col, row, tile, caption in panels:
        x0 = margin + col * (pw + margin)
        y0 = head_h + row * (ph + label_h + margin)
        draw.rectangle([(x0 - 1, y0 - 1), (x0 + pw, y0 + ph + label_h)], outline=(52, 58, 68))
        canvas.paste(tile, (x0, y0))
        draw.rectangle([(x0, y0 + ph), (x0 + pw - 1, y0 + ph + label_h - 1)], fill=(18, 21, 26))
        draw_scaled_text(canvas, (x0 + 8, y0 + ph + 5), caption, 1, (215, 198, 154), max_width=pw - 16)

    canvas.save(out_png)


# ---------------------------------------------------------------------------
# Main Build Pipeline
# ---------------------------------------------------------------------------
def sha256_file(p: Path) -> str:
    return hashlib.sha256(p.read_bytes()).hexdigest()


def md3_to_native_vec(v: np.ndarray) -> list[float]:
    # native = (-md3_y, md3_z, -md3_x)
    return [round(float(-v[1]), 4), round(float(v[2]), 4), round(float(-v[0]), 4)]


def build_all(only_slugs: set[str] | None = None):
    MODELS_DIR.mkdir(parents=True, exist_ok=True)
    SKINS_DIR.mkdir(parents=True, exist_ok=True)
    RENDERS_DIR.mkdir(parents=True, exist_ok=True)

    manifest_path = OUT_DIR / "manifest.json"
    existing_by_id = {}
    if only_slugs and manifest_path.is_file():
        for row in json.loads(manifest_path.read_text()).get("weapons", []):
            existing_by_id[row["id"]] = row

    records = []

    for spec in POLEARM_SPECS:
        if only_slugs and spec["slug"] not in only_slugs:
            if spec["id"] in existing_by_id:
                records.append(existing_by_id[spec["id"]])
            continue

        src_path = SRC_DIR / spec["source_file"]
        raw_pos, raw_uv, raw_tris, src_tex = read_glb(src_path)

        # 1. Align into canonical MD3 weapon space (+X fwd, +Y left, +Z up, tag_grip=(0,0,0))
        pos_aligned, uv_aligned, tris_aligned, lm = align_polearm(raw_pos, raw_uv, raw_tris, spec)

        # 2. Subdivide upper shaft & weapon head cleanly (>=10 lengthwise rings, exact seam at x=hilt_span_m)
        pos0, uv0, tris0, cut_xs = subdivide_distal_shaft_and_head(
            pos_aligned, uv_aligned, tris_aligned, lm["hilt_span_m"], lm["x_max_m"], n_slices=DISTAL_SLICES
        )
        norm0 = compute_vertex_normals(pos0, tris0)

        # 3. Author 256x256 uncompressed 32-bit RGB555 + 4x4 Bayer-dithered TGA skin
        skin_rel = f"skins/{spec['id']}.tga"
        skin_path = OUT_DIR / skin_rel
        tga_bytes, u8_rgb = author_psx_skin(src_tex, pos0, uv0, tris0, lm, spec)
        skin_path.write_bytes(tga_bytes)
        skin_levels = [int(len(np.unique(u8_rgb[:, :, ch]))) for ch in range(3)]
        assert max(skin_levels) <= 32, f"{spec['id']}: RGB555 exceeded 32 levels: {skin_levels}"

        # 4. Generate 24-frame @ 15 fps Gorn quadratic cantilever flex animation
        schedule = flex_schedule_24(lm["distal_length_m"], spec["flex_lat_ratio"], spec["flex_arc_ratio"])
        frames_pn = []
        eye3 = np.eye(3, dtype=np.float64)
        zero3 = np.zeros(3, dtype=np.float64)
        support_pos = np.array([lm["support_x_m"], 0.0, 0.0], dtype=np.float64)
        head_pos = np.array([lm["head_x_m"], 0.0, 0.0], dtype=np.float64)

        tag_head_frames = []
        tag_tip_frames = []
        tag_muzzle_frames = []
        frame_names = []
        for f, (by, bz) in enumerate(schedule):
            pf, nf = apply_polearm_flex(pos0, norm0, lm["hilt_span_m"], lm["distal_length_m"], by, bz)
            frames_pn.append((pf, nf))
            hp, hr = point_frame_for_bend(head_pos, lm["hilt_span_m"], lm["distal_length_m"], by, bz)
            tp, tr = point_frame_for_bend(lm["tip_pos_m"], lm["hilt_span_m"], lm["distal_length_m"], by, bz)
            mp, mr = point_frame_for_bend(lm["muzzle_pos_m"], lm["hilt_span_m"], lm["distal_length_m"], by, bz)
            tag_head_frames.append((hp, hr))
            tag_tip_frames.append((tp, tr))
            tag_muzzle_frames.append((mp, mr))
            frame_names.append("rest_00" if f == 0 else f"flex_{f:02d}")

        tags = [
            ("tag_origin", [(zero3, eye3)] * NUM_FRAMES),
            ("tag_grip", [(zero3, eye3)] * NUM_FRAMES),
            ("tag_support", [(support_pos, eye3)] * NUM_FRAMES),
            ("tag_support_grip", [(support_pos, eye3)] * NUM_FRAMES),
            ("tag_guard", tag_head_frames),
            ("tag_head", tag_head_frames),
            ("tag_tip", tag_tip_frames),
            ("tag_muzzle", tag_muzzle_frames),
        ]

        # 5. Export MD3
        md3_rel = f"models/{spec['id']}.md3"
        md3_path = OUT_DIR / md3_rel
        write_md3(md3_path, spec["id"], skin_rel, uv0, tris0, frames_pn, tags, frame_names)

        # 6. Measure post-quantization rigid 2H grip drift & peak distal flex directly from exported MD3!
        q0, _, _ = read_md3_frame(md3_path, 0)
        rigid_mask_q = q0[:, 0] <= lm["hilt_span_m"] + 1e-4
        max_hilt_drift_m = 0.0
        max_tip_flex_m = 0.0
        for f in range(1, NUM_FRAMES):
            qf, _, _ = read_md3_frame(md3_path, f)
            disp = np.linalg.norm(qf - q0, axis=1)
            if rigid_mask_q.any():
                max_hilt_drift_m = max(max_hilt_drift_m, float(disp[rigid_mask_q].max()))
            max_tip_flex_m = max(max_tip_flex_m, float(disp.max()))

        # Count distinct X rings along the flexing upper shaft & head (>= hilt_span_m)
        distal_xs = np.round(q0[q0[:, 0] >= lm["hilt_span_m"] - 1e-3, 0], 3)
        distal_rings = int(len(np.unique(distal_xs)))

        stats = {
            "vertices": int(len(pos0)),
            "triangles": int(len(tris0)),
            "source_triangles": int(len(raw_tris)),
            "distal_slices": DISTAL_SLICES,
            "distal_rings": distal_rings,
            "max_hilt_drift_mm": round(max_hilt_drift_m * 1000.0, 4),
            "max_tip_flex_cm": round(max_tip_flex_m * 100.0, 2),
            "skin_unique_levels_rgb": skin_levels,
        }

        # 7. Render 4-view studio sheet
        render_rel = f"renders/{spec['id']}_views.png"
        render_path = OUT_DIR / render_rel
        render_4view_sheet(md3_path, skin_path, render_path, spec, lm, stats)

        # Edge & tip direction vectors in both native engine space and MD3 space
        edge_dir_md3 = np.array([0.0, 0.0, -1.0], dtype=np.float64)
        tip_stab_dir_md3 = lm["tip_stab_dir_md3"]
        reach_m = float(np.linalg.norm(lm["muzzle_pos_m"]))
        edge_dir_native = [0.0, -1.0, 0.0]
        tip_stab_dir_native = md3_to_native_vec(tip_stab_dir_md3)
        # Clean -0.0 -> 0.0 in JSON
        tip_stab_dir_native = [0.0 if abs(v) < 1e-9 else v for v in tip_stab_dir_native]
        tag_support_native = [0.0 if abs(v) < 1e-9 else v for v in md3_to_native_vec(support_pos)]
        tag_head_native = [0.0 if abs(v) < 1e-9 else v for v in md3_to_native_vec(head_pos)]
        tag_tip_native = [0.0 if abs(v) < 1e-9 else v for v in md3_to_native_vec(lm["tip_pos_m"])]

        rec = {
            "code": spec["code"],
            "id": spec["id"],
            "slot_id": spec["id"],
            "balance_slot": spec["balance_slot"],
            "legacy_label": spec["legacy_label"],
            "balance_family": spec["balance_family"],
            "slug": spec["slug"],
            "label": spec["label"],
            "archetype": spec["archetype"],
            "class": "polearm",
            "source_file": spec["source_file"],
            "source_path": str(src_path),
            "source_sha256": sha256_file(src_path),
            "model": md3_rel,
            "md3_sha256": sha256_file(md3_path),
            "skin": skin_rel,
            "skins": [skin_rel],
            "skin_sha256": sha256_file(skin_path),
            "skin_size": [256, 256],
            "skin_format": "uncompressed_32bit_tga_rgb555_bayer4x4",
            "skin_unique_levels_rgb": skin_levels,
            "render_views": render_rel,
            "frames": NUM_FRAMES,
            "fps": FPS,
            "clips": {
                "rest": {"start": 0, "count": 1},
                "flex_preview": {"start": 0, "count": NUM_FRAMES},
            },
            "tags": [name for name, _ in tags],
            "vertices": stats["vertices"],
            "triangles": stats["triangles"],
            "source_triangles": stats["source_triangles"],
            "surfaces": 1,
            "length_m": round(lm["total_length_m"], 4),
            "total_length_m": round(lm["total_length_m"], 4),
            "hilt_span_m": round(lm["hilt_span_m"], 4),
            "flex_start_m": round(lm["hilt_span_m"], 4),
            "support_x_m": round(lm["support_x_m"], 4),
            "head_x_m": round(lm["head_x_m"], 4),
            "distal_length_m": round(lm["distal_length_m"], 4),
            "reach_m": round(reach_m, 4),
            "bounds_md3_min": [round(float(v), 4) for v in pos0.min(axis=0)],
            "bounds_md3_max": [round(float(v), 4) for v in pos0.max(axis=0)],
            "tip_pos_m": [round(float(v), 4) for v in lm["tip_pos_m"]],
            "muzzle_pos_m": [round(float(v), 4) for v in lm["muzzle_pos_m"]],
            "blade_shape": spec["blade_shape"],
            "double_edged": bool(spec["double_edged"]),
            "blade_start_native": tag_head_native,
            "blade_tip_native": tag_tip_native,
            "tag_support_native": tag_support_native,
            "tag_head_native": tag_head_native,
            "tag_tip_native": tag_tip_native,
            "edge_dir": edge_dir_native,
            "edge_dir_native": edge_dir_native,
            "tip_dir": tip_stab_dir_native,
            "tip_dir_native": tip_stab_dir_native,
            "tip_stab_dir_native": tip_stab_dir_native,
            "blade_flat_normal": [1.0, 0.0, 0.0],
            "edge_dir_md3": [round(float(v), 4) for v in edge_dir_md3],
            "tip_dir_md3": [round(float(v), 4) for v in tip_stab_dir_md3],
            "tip_stab_dir_md3": [round(float(v), 4) for v in tip_stab_dir_md3],
            "blade_flex": {
                "model": "BladeFlexState_quadratic_cantilever",
                "blade_slices": DISTAL_SLICES,
                "blade_rings": distal_rings,
                "peak_flex_frame": PEAK_FLEX_FRAME,
                "max_hilt_drift_mm": stats["max_hilt_drift_mm"],
                "max_tip_flex_cm": stats["max_tip_flex_cm"],
            },
        }
        records.append(rec)
        print(
            f"[{spec['code']}] {spec['id']:18s} -> {spec['balance_slot']:16s} "
            f"tris={stats['triangles']:4d} (src {stats['source_triangles']:4d}) verts={stats['vertices']:4d} "
            f"len={lm['total_length_m']:.2f}m sup={lm['support_x_m']:.2f}m hilt={lm['hilt_span_m']:.2f}m "
            f"head={lm['head_x_m']:.2f}m rings={distal_rings:3d} "
            f"drift={stats['max_hilt_drift_mm']:.4f}mm flex={stats['max_tip_flex_cm']:.1f}cm "
            f"rgb555={skin_levels}"
        )

    manifest = {
        "schema": "vesper_protogun_polearms_v1",
        "set_id": "protogun_polearms",
        "title": "Protogun 6 Saturn/PSX Polearms (Prototype Review Pack)",
        "description": (
            "All 6 polearm GLBs from /home/blux/Downloads (scythe, halb, axe, lanc, yagi, flam) "
            "authored as Sega Saturn / PSX MD3 prototype replacements mapped 1-to-1 onto all 6 "
            "Vesper Ossuary 2H polearm slots, with rigid two-hand grip spans (0.000 mm drift at "
            "tag_grip & tag_support), smooth Gorn quadratic cantilever distal shaft/head flex, "
            "and 256x256 RGB555 + 4x4 Bayer-dithered TGA skins."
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
                "flex_preview": {"start": 0, "count": NUM_FRAMES},
            },
        },
        "count": len(records),
        "weapons": records,
    }
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"Wrote {manifest_path} ({len(records)} polearms)")


if __name__ == "__main__":
    import sys
    only = set(sys.argv[1:]) if len(sys.argv) > 1 else None
    build_all(only)
