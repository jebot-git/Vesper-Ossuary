#!/usr/bin/env python3
"""Build all alternate swords from /home/blux/Downloads/protogun into
Sega Saturn / PSX MD3 format with Gorn-style flexible bending blades,
256x256 uncompressed RGB555 + 4x4 Bayer-dithered TGA skins,
24-frame @ 15 fps flex preview animations, and 4-panel studio renders.

Outputs (strictly under prototypes/protogun_weapons/):
  - models/sword_NN_<slug>.md3
  - skins/sword_NN_<slug>.tga
  - renders/sword_NN_<slug>_views.png
  - meta_swords.json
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
SRC_DIR = Path("/home/blux/Downloads/protogun")
OUT_DIR = REPO_ROOT / "prototypes" / "protogun_weapons"
MODELS_DIR = OUT_DIR / "models"
SKINS_DIR = OUT_DIR / "skins"
RENDERS_DIR = OUT_DIR / "renders"

MD3_SCALE = 32.0  # 32 MD3 units = 1 metre (+X forward, +Y left, +Z up)
NUM_FRAMES = 24
FPS = 15
BLADE_SLICES = 12  # 12 lengthwise blade segments = 13 clean transverse rings from hilt_span to tip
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

# Per-sword specs tuned from source geometry inspection (normalized t in [0, 1] along PCA length).
# flip_x=True rotates 180 deg around Z (x->-x, y->-y, z->+z) so hilt sits at -X, tip at +X,
# and knuckle-bows/cutting-edges stay on -Z while curved tips sweep +Z (matching Vesper Ossuary).
SWORD_SPECS = [
    {
        "code": "S01",
        "id": "sword_01_gladi",
        "slug": "gladi",
        "label": "Ossuary Gladius",
        "archetype": "Broad Gladius / Short Broadsword",
        "source_file": "gladi.glb",
        "flip_x": False,
        "flip_z": False,
        "total_length_m": 0.74,
        "pommel_t": 0.065,
        "grip_t": 0.115,
        "grip_fit_range": (0.070, 0.175),
        "guard_t": 0.240,
        "hilt_span_t": 0.272,
        "pitch_deg_extra": 0.0,
        "flex_lat_ratio": 0.175,
        "flex_arc_ratio": 0.055,
        "palette": {
            "blade_tint": (0.86, 0.90, 0.96),     # aged cold steel
            "blade_dark": (0.14, 0.16, 0.20),
            "blade_edge": (0.88, 0.91, 0.95),
            "guard_tint": (1.06, 0.88, 0.54),     # tarnished antique brass
            "guard_patina": (0.20, 0.34, 0.31),   # infirmary verdigris
            "grip_rgb": (0.46, 0.14, 0.13),       # worn oxblood leather
            "grip_dark": (0.16, 0.05, 0.05),
        },
    },
    {
        "code": "S02",
        "id": "sword_02_rapier",
        "slug": "rapier",
        "label": "Lantern Swept Rapier",
        "archetype": "Swept-Hilt Dueling Rapier",
        "source_file": "rapier.glb",
        "flip_x": True,
        "flip_z": False,
        "total_length_m": 0.86,
        "pommel_t": 0.060,
        "grip_t": 0.125,
        "grip_fit_range": (0.068, 0.185),
        "guard_t": 0.210,
        "hilt_span_t": 0.305,
        "pitch_deg_extra": 0.0,
        "flex_lat_ratio": 0.205,                  # slender rapier flexes extra whippy!
        "flex_arc_ratio": 0.060,
        "palette": {
            "blade_tint": (0.82, 0.89, 0.99),     # blued dueling steel
            "blade_dark": (0.13, 0.16, 0.23),
            "blade_edge": (0.90, 0.94, 0.99),
            "guard_tint": (0.92, 0.84, 0.66),     # tarnished pewter-brass basket
            "guard_patina": (0.22, 0.36, 0.35),
            "grip_rgb": (0.30, 0.12, 0.13),       # dark charcoal-oxblood wire grip
            "grip_dark": (0.10, 0.05, 0.06),
        },
    },
    {
        "code": "S03",
        "id": "sword_03_sabre",
        "slug": "sabre",
        "label": "Ward Cavalry Sabre",
        "archetype": "Curved D-Guard Cavalry Sabre",
        "source_file": "sabre.glb",
        "flip_x": False,
        "flip_z": False,
        "total_length_m": 0.84,
        "pommel_t": 0.045,
        "grip_t": 0.105,
        "grip_fit_range": (0.055, 0.145),
        "guard_t": 0.175,
        "hilt_span_t": 0.225,
        "pitch_deg_extra": 0.0,
        "flex_lat_ratio": 0.185,
        "flex_arc_ratio": 0.065,
        "palette": {
            "blade_tint": (0.85, 0.88, 0.93),     # forged cavalry steel
            "blade_dark": (0.14, 0.15, 0.18),
            "blade_edge": (0.91, 0.92, 0.94),
            "guard_tint": (1.02, 0.84, 0.52),     # weathered brass-iron D-guard
            "guard_patina": (0.22, 0.35, 0.31),
            "grip_rgb": (0.48, 0.14, 0.12),       # oxblood leather wrap
            "grip_dark": (0.17, 0.05, 0.05),
        },
    },
    {
        "code": "S04",
        "id": "sword_04_scim",
        "slug": "scim",
        "label": "Blighthook Scimitar",
        "archetype": "Deep-Curved Gothic Spiked Scimitar",
        "source_file": "scim.glb",
        "flip_x": True,
        "flip_z": False,
        "total_length_m": 0.78,
        "pommel_t": 0.080,
        "grip_t": 0.155,
        "grip_fit_range": (0.090, 0.225),
        "guard_t": 0.265,
        "guard_color_end_t": 0.312,
        "hilt_span_t": 0.358,
        "pitch_deg_extra": 0.0,
        "flex_lat_ratio": 0.180,
        "flex_arc_ratio": 0.065,
        "palette": {
            "blade_tint": (0.76, 0.82, 0.90),     # dark blued/etched iron steel
            "blade_dark": (0.11, 0.12, 0.15),
            "blade_edge": (0.86, 0.89, 0.93),
            "guard_tint": (0.86, 0.70, 0.48),     # blackened bronze-iron spikes
            "guard_patina": (0.21, 0.32, 0.29),
            "grip_rgb": (0.38, 0.12, 0.12),       # charred oxblood hide wrap
            "grip_dark": (0.12, 0.04, 0.05),
        },
    },
    {
        "code": "S05",
        "id": "sword_05_shwert",
        "slug": "shwert",
        "label": "Vespers Cruciform Longsword",
        "archetype": "Straight Gothic Cruciform Longsword",
        "source_file": "shwert.glb",
        "flip_x": False,
        "flip_z": False,
        "total_length_m": 0.90,
        "pommel_t": 0.095,
        "grip_t": 0.165,
        "grip_fit_range": (0.105, 0.225),
        "guard_t": 0.275,
        "hilt_span_t": 0.328,
        "pitch_deg_extra": 0.0,
        "flex_lat_ratio": 0.180,
        "flex_arc_ratio": 0.055,
        "palette": {
            "blade_tint": (0.83, 0.87, 0.94),     # oil-quenched longsword steel
            "blade_dark": (0.13, 0.15, 0.19),
            "blade_edge": (0.90, 0.92, 0.95),
            "guard_tint": (0.94, 0.80, 0.56),     # dark forged iron & brass highlights
            "guard_patina": (0.21, 0.34, 0.32),
            "grip_rgb": (0.47, 0.13, 0.12),       # classic infirmary oxblood wrap
            "grip_dark": (0.15, 0.04, 0.05),
        },
    },
    {
        "code": "S06",
        "id": "sword_06_swert",
        "slug": "swert",
        "label": "Reliquary Filigree Broadsword",
        "archetype": "Ornate Gothic Filigree Broadsword",
        "source_file": "swert.glb",
        "flip_x": False,
        "flip_z": False,
        "total_length_m": 0.82,
        "pommel_t": 0.075,
        "grip_t": 0.135,
        "grip_fit_range": (0.085, 0.180),
        "guard_t": 0.260,
        "hilt_span_t": 0.330,
        "pitch_deg_extra": 0.0,
        "flex_lat_ratio": 0.180,
        "flex_arc_ratio": 0.055,
        "palette": {
            "blade_tint": (0.84, 0.88, 0.93),     # etched reliquary steel
            "blade_dark": (0.14, 0.15, 0.18),
            "blade_edge": (0.90, 0.92, 0.94),
            "guard_tint": (1.05, 0.86, 0.50),     # antique gilded brass filigree
            "guard_patina": (0.22, 0.44, 0.41),   # rich oxidized infirmary teal inlays
            "grip_rgb": (0.34, 0.13, 0.13),       # dark oxblood-charcoal grip
            "grip_dark": (0.11, 0.05, 0.05),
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

    # Merge all primitives (these Tripo GLBs have 1 mesh / 1 primitive)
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
# Orientation, Grip Leveling & Scaling into Canonical MD3 Weapon Space
# ---------------------------------------------------------------------------
def signed_volume(pos: np.ndarray, tris: np.ndarray) -> float:
    v0 = pos[tris[:, 0]]
    v1 = pos[tris[:, 1]]
    v2 = pos[tris[:, 2]]
    return float(np.sum(np.einsum("ij,ij->i", v0, np.cross(v1, v2))) / 6.0)


def align_sword(pos: np.ndarray, tris: np.ndarray, spec: dict):
    """Orient sword strictly right-handed into MD3 weapon space (+X fwd, +Y left, +Z up),
    level the grip cylinder along +X, scale to target total_length_m, and place tag_grip at (0,0,0).
    """
    center = pos.mean(axis=0)
    cov = np.cov((pos - center).T)
    eigvals, eigvecs = np.linalg.eigh(cov)
    eigvecs = eigvecs[:, np.argsort(eigvals)[::-1]]

    # Build strictly right-handed basis: ex = longest (+X), ez = 2nd (+Z), ey = ez x ex (+Y)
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
    basis = np.column_stack([ex, ey, ez])  # det == +1 guaranteed!
    assert np.linalg.det(basis) > 0.999

    p = (pos - center) @ basis

    # Normalized t along raw X
    x_min, x_max = p[:, 0].min(), p[:, 0].max()
    L_raw = x_max - x_min
    t = (p[:, 0] - x_min) / L_raw

    # Fit grip/blade centerline in XZ to remove any PCA pitch tilt caused by knuckle-bows or curved blades.
    if spec["slug"] == "rapier":
        # Rapier blade has sparse vertices (ricasso to tip at t=1.0); include tip so line fit is exact!
        blade_mask = t >= 0.32
        slope_xz, _ = np.polyfit(p[blade_mask, 0], p[blade_mask, 2], 1)
        pitch_rad = -math.atan(slope_xz) + math.radians(spec.get("pitch_deg_extra", 0.0))
        pitch_rad = max(-math.radians(16.0), min(math.radians(16.0), pitch_rad))
        cp, sp = math.cos(pitch_rad), math.sin(pitch_rad)
        px = p[:, 0] * cp - p[:, 2] * sp
        pz = p[:, 0] * sp + p[:, 2] * cp
        p[:, 0] = px
        p[:, 2] = pz
    else:
        g0, g1 = spec["grip_fit_range"]
        grip_mask = (t >= g0) & (t <= g1)
        gx = p[grip_mask, 0]
        gz = p[grip_mask, 2]
        z_q95 = np.percentile(gz, 95)
        if spec["slug"] == "sabre":
            shaft_mask = gz >= (z_q95 - 0.045 * L_raw)
        else:
            z_med = np.median(gz)
            shaft_mask = np.abs(gz - z_med) <= 0.045 * L_raw
        if shaft_mask.sum() >= 6:
            slope_xz, _ = np.polyfit(gx[shaft_mask], gz[shaft_mask], 1)
            pitch_rad = -math.atan(slope_xz) + math.radians(spec.get("pitch_deg_extra", 0.0))
            pitch_rad = max(-math.radians(16.0), min(math.radians(16.0), pitch_rad))
            cp, sp = math.cos(pitch_rad), math.sin(pitch_rad)
            px = p[:, 0] * cp - p[:, 2] * sp
            pz = p[:, 0] * sp + p[:, 2] * cp
            p[:, 0] = px
            p[:, 2] = pz

    # Recompute normalized t after leveling
    x_min, x_max = p[:, 0].min(), p[:, 0].max()
    L_leveled = x_max - x_min
    scale = spec["total_length_m"] / L_leveled
    p = p * scale
    x_min, x_max = p[:, 0].min(), p[:, 0].max()
    L_m = x_max - x_min

    # Locate exact grip origin (x_grip, y_grip, z_grip)
    x_grip = x_min + spec["grip_t"] * L_m
    near_grip = np.abs(p[:, 0] - x_grip) <= 0.028
    if near_grip.sum() >= 4:
        gy = float(np.median(p[near_grip, 1]))
        gz_vals = p[near_grip, 2]
        if spec["slug"] == "rapier":
            # Rapier grip shaft is collinear with the straight leveled blade centerline (ricasso..tip)
            blade_m = (p[:, 0] - x_min) >= 0.33 * L_m
            gz_c = float(np.median(p[blade_m, 2]))
            gy = float(np.median(p[blade_m, 1]))
        elif spec["slug"] == "sabre":
            gz_top = np.percentile(gz_vals, 92)
            shaft_pts = gz_vals[gz_vals >= gz_top - 0.036]
            gz_c = float(np.mean(shaft_pts)) if len(shaft_pts) > 0 else float(np.median(gz_vals))
        else:
            gz_c = float(np.median(gz_vals))
    else:
        gy, gz_c = 0.0, 0.0

    p[:, 0] -= x_grip
    p[:, 1] -= gy
    p[:, 2] -= gz_c

    # Verify outward CCW winding (signed volume > 0)
    tris_out = tris.copy()
    if signed_volume(p, tris_out) < 0.0:
        tris_out = tris_out[:, [0, 2, 1]]

    # Exact metric landmarks relative to tag_grip = (0, 0, 0)
    pommel_end_m = float(p[:, 0].min() + spec["pommel_t"] * L_m)
    guard_x_m = float(p[:, 0].min() + spec["guard_t"] * L_m)
    guard_color_end_m = float(p[:, 0].min() + spec.get("guard_color_end_t", spec["hilt_span_t"]) * L_m)
    hilt_span_m = float(p[:, 0].min() + spec["hilt_span_t"] * L_m)
    tip_idx = int(np.argmax(p[:, 0]))
    tip_pos_m = p[tip_idx].copy()

    landmarks = {
        "x_min_m": float(p[:, 0].min()),
        "x_max_m": float(p[:, 0].max()),
        "total_length_m": float(p[:, 0].max() - p[:, 0].min()),
        "pommel_end_m": pommel_end_m,
        "guard_x_m": guard_x_m,
        "guard_color_end_m": guard_color_end_m,
        "hilt_span_m": hilt_span_m,
        "blade_length_m": float(p[:, 0].max() - hilt_span_m),
        "tip_pos_m": tip_pos_m,
    }
    return p, tris_out, landmarks


def remove_detached_guard_chain(pos: np.ndarray, uv: np.ndarray, tris: np.ndarray):
    """Remove the small detached hanging chain, ring, and guard eyelet from Blighthook Scimitar
    so the spiked gothic knuckle-bow silhouette stays crisp in VR without a stiff floating wire.
    """
    n_verts = len(pos)
    adj: list[list[int]] = [[] for _ in range(n_verts)]
    for a, b, c in tris:
        ia, ib, ic = int(a), int(b), int(c)
        adj[ia].extend((ib, ic))
        adj[ib].extend((ia, ic))
        adj[ic].extend((ia, ib))

    comp_id = np.full(n_verts, -1, dtype=np.int64)
    cid = 0
    drop_cids: set[int] = set()
    for v in range(n_verts):
        if comp_id[v] >= 0:
            continue
        stack = [v]
        comp_id[v] = cid
        verts = []
        while stack:
            u = stack.pop()
            verts.append(u)
            for nb in adj[u]:
                if comp_id[nb] < 0:
                    comp_id[nb] = cid
                    stack.append(nb)
        vs = np.asarray(verts, dtype=np.int64)
        nt = int((comp_id[tris[:, 0]] == cid).sum())
        lo = pos[vs].min(axis=0)
        hi = pos[vs].max(axis=0)
        # Detached hanging chain links, brass ring & eyelet sit strictly inside x in [0.075, 0.175], z <= -0.020
        if nt < 40 and lo[0] >= 0.075 and hi[0] <= 0.175 and hi[2] <= -0.020:
            drop_cids.add(cid)
        cid += 1

    if not drop_cids:
        return pos, uv, tris

    tri_cids = comp_id[tris[:, 0]]
    keep_tri = ~np.isin(tri_cids, list(drop_cids))
    kept_tris = tris[keep_tri]

    used_verts, inv = np.unique(kept_tris.reshape(-1), return_inverse=True)
    new_pos = pos[used_verts].copy()
    new_uv = uv[used_verts].copy()
    new_tris = inv.reshape(-1, 3).astype(np.int64)
    return new_pos, new_uv, new_tris


# ---------------------------------------------------------------------------
# Exact Watertight Transverse Plane Slicing (UV-preserving, Crack-free)
# ---------------------------------------------------------------------------
def slice_mesh_at_x(pos: np.ndarray, uv: np.ndarray, tris: np.ndarray, xc: float, eps: float = 1e-5):
    """Split every triangle crossing plane x = xc cleanly into sub-triangles,
    sharing split vertices per (u, v) edge for watertight, UV-continuous topology.
    """
    pos_list = pos.tolist()
    uv_list = uv.tolist()

    # Snap vertices already within eps of xc to xc so we never create microscopic sliver tris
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
            # 1 vertex on plane, 1 negative, 1 positive -> split opposite edge into 2 triangles!
            # Cyclic order: z0, next1, next2
            z0 = zero[0]
            a = v[z0]
            b = v[(z0 + 1) % 3]
            c = v[(z0 + 2) % 3]
            m = split_edge(b, c)
            new_tris.append([a, b, m])
            new_tris.append([a, m, c])
        else:
            # 1 vertex strictly on lone side, 2 on pair side -> split into 3 triangles!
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


def subdivide_blade_longitudinally(pos: np.ndarray, uv: np.ndarray, tris: np.ndarray, hilt_span_m: float, x_max_m: float, n_slices: int = BLADE_SLICES):
    """Slice cleanly right at hilt_span_m (so ZERO triangles cross the rigid/flex seam)
    and across n_slices-1 interior planes from hilt_span_m to x_max_m.
    """
    blade_span = x_max_m - hilt_span_m
    cut_xs = [hilt_span_m] + [
        hilt_span_m + blade_span * (k / float(n_slices))
        for k in range(1, n_slices)
    ]
    p, u, t = pos.copy(), uv.copy(), tris.copy()
    for xc in cut_xs:
        p, u, t = slice_mesh_at_x(p, u, t, xc)

    # Remove any degenerate zero-area triangles
    v0 = p[t[:, 0]]
    v1 = p[t[:, 1]]
    v2 = p[t[:, 2]]
    areas2 = np.linalg.norm(np.cross(v1 - v0, v2 - v0), axis=1)
    t = t[areas2 > 1e-11]
    return p, u, t, cut_xs


# ---------------------------------------------------------------------------
# Normals & Gorn Quadratic Cantilever Blade Flex (Matching BladeFlexState)
# ---------------------------------------------------------------------------
def compute_vertex_normals(pos: np.ndarray, tris: np.ndarray) -> np.ndarray:
    """Area-weighted smooth normals with safe fallback for tiny triangles."""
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
    bad = (lens[:, 0] <= 1e-12)
    if np.any(bad):
        out[bad] = np.array([0.0, 1.0, 0.0])
    return out


def flex_schedule_24(blade_span_m: float, lat_ratio: float, arc_ratio: float):
    """24-frame @ 15 fps smooth Gorn whip-flex curve:
      f0      : exact rigid rest pose (0, 0)
      f1..8   : swing flex LEFT (+Y) with upward arc (+Z), peak at f6
      f9..16  : whip-through RIGHT (-Y) with downward arc (-Z), peak at f14
      f17..21 : damped rebound (+Y)
      f22..23 : smooth settle back toward rest (0, 0)
    """
    lat_amp = blade_span_m * lat_ratio
    arc_amp = blade_span_m * arc_ratio
    schedule = []
    for f in range(NUM_FRAMES):
        if f == 0:
            by, bz = 0.0, 0.0
        elif f <= 6:
            s = math.sin(0.5 * math.pi * (f / 6.0))
            by = lat_amp * s
            bz = arc_amp * s
        elif f <= 14:
            # Smooth cosine transition from +1 (f=6) to -1 (f=14)
            u = (f - 6) / 8.0
            c = math.cos(math.pi * u)
            by = lat_amp * c
            bz = arc_amp * c
        elif f <= 19:
            # Damped rebound from -1 (f=14) to +0.42 (f=19)
            u = (f - 14) / 5.0
            c = math.cos(math.pi * u)
            by = lat_amp * (-0.29 + 0.71 * (-c))
            bz = arc_amp * (-0.25 + 0.60 * (-c))
        else:
            # Smooth settle from +0.42 (f=19) back toward 0 (f=24 == f0)
            u = (f - 19) / 5.0
            s = 0.5 * (1.0 + math.cos(math.pi * u))
            by = lat_amp * 0.42 * s
            bz = arc_amp * 0.35 * s
        schedule.append((by, bz))
    return schedule


def apply_blade_flex(
    base_pos: np.ndarray,
    base_norm: np.ndarray,
    hilt_span_m: float,
    blade_span_m: float,
    by: float,
    bz: float,
):
    """Exact match to BladeFlexState in native/controls_scene.cpp:
      w(x) = 0                            for x <= hilt_span_m  (STRICTLY RIGID HILT!)
      u = (x - hilt_span_m) / blade_span_m
      w(x) = u^2                          for u <= 1.25
      P(x) = x + (0, by, bz) * w(x)
      n'(x) = unit(n - (1, 0, 0) * (dw/dx * (by*ny + bz*nz)))
    """
    pos = base_pos.copy()
    norm = base_norm.copy()
    if abs(by) < 1e-9 and abs(bz) < 1e-9:
        return pos, norm

    inv_span = 1.0 / max(0.05, blade_span_m)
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


def tip_frame_for_bend(tip_pos_m: np.ndarray, hilt_span_m: float, blade_span_m: float, by: float, bz: float):
    """Compute flexed tip position and right-handed tangent orientation matrix (3x3 columns)."""
    inv_span = 1.0 / max(0.05, blade_span_m)
    u = max(0.0, (float(tip_pos_m[0]) - hilt_span_m) * inv_span)
    w = u * u if u <= 1.25 else (1.5625 + 2.5 * (u - 1.25))
    dw_dx = (2.0 * u if u <= 1.25 else 2.5) * inv_span

    p = tip_pos_m.copy()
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
def rasterize_uv_zone_masks(pos: np.ndarray, uv: np.ndarray, tris: np.ndarray, landmarks: dict, size: int = 256):
    """Project 3D sword zones (grip, guard/pommel, blade, blade_edge_factor) into UV space
    so we can grade each part authentically into Vesper Ossuary's dark-gothic infirmary palette
    while preserving 100% of each source model's fine forged markings & filigree detail!
    """
    # Zone IDs: 0=unmapped, 1=blade, 2=guard/pommel, 3=grip
    zone = np.zeros((size, size), dtype=np.uint8)
    edge_score = np.zeros((size, size), dtype=np.float32)

    pom_end = landmarks["pommel_end_m"]
    hilt_span = landmarks["hilt_span_m"]
    guard_color_end = landmarks.get("guard_color_end_m", hilt_span)
    guard_x = landmarks["guard_x_m"]
    grip_end = guard_x - 0.024  # cleanly stops before crossguard shoulder

    # Compute local blade half-width (|z|) profile along X so we know where the outer cutting edge is!
    blade_pts = pos[pos[:, 0] > hilt_span]
    n_bins = 24
    x_lo = hilt_span
    x_hi = landmarks["x_max_m"]
    bin_z_min = np.full(n_bins, -0.02, dtype=np.float64)
    bin_z_max = np.full(n_bins, +0.02, dtype=np.float64)
    if len(blade_pts) > 0:
        for b in range(n_bins):
            bx0 = x_lo + (x_hi - x_lo) * (b / n_bins)
            bx1 = x_lo + (x_hi - x_lo) * ((b + 1) / n_bins)
            m = (blade_pts[:, 0] >= bx0) & (blade_pts[:, 0] <= bx1)
            if m.any():
                bin_z_min[b] = blade_pts[m, 2].min()
                bin_z_max[b] = blade_pts[m, 2].max()

    # Precompute per-vertex zone and edge glint score [0..1]
    v_edge = np.zeros(len(pos), dtype=np.float32)
    for i, p in enumerate(pos):
        if p[0] > hilt_span:
            bf = (p[0] - x_lo) / max(x_hi - x_lo, 1e-6)
            bi = max(0, min(n_bins - 1, int(bf * n_bins)))
            z_lo, z_hi = bin_z_min[bi], bin_z_max[bi]
            z_mid = 0.5 * (z_lo + z_hi)
            half_w = max(0.5 * (z_hi - z_lo), 0.005)
            # Edge factor peaks near outer Z edges (cutting edge) and drops in center fuller!
            rel = min(1.0, abs(p[2] - z_mid) / half_w)
            v_edge[i] = rel ** 1.3

    for a, b, c in tris:
        cx = (pos[a, 0] + pos[b, 0] + pos[c, 0]) / 3.0
        cz = (pos[a, 2] + pos[b, 2] + pos[c, 2]) / 3.0
        if cx > guard_color_end - 0.002 and cz > -0.045:
            z_id = 1  # blade (excludes dangling guard chain below -0.045 on scimitar)
        elif cx > hilt_span - 0.002:
            z_id = 1  # blade
        elif pom_end < cx < grip_end and abs(cz) < 0.022:
            z_id = 3  # grip wrap (strictly grip shaft; excludes D-guard / swept basket loops!)
        else:
            z_id = 2  # guard / pommel / basket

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
        sub_z = zone[y0 : y1 + 1, x0 : x1 + 1]
        sub_z[m] = z_id
        if z_id == 1:
            es = np.clip(wa * v_edge[a] + wb * v_edge[b] + wc * v_edge[c], 0.0, 1.0)
            sub_e = edge_score[y0 : y1 + 1, x0 : x1 + 1]
            sub_e[m] = es[m]

    # Dilate zone masks by 4 pixels into unmapped UV bleed borders so mip/sampling never hits seams
    for _ in range(4):
        unmapped = zone == 0
        if not unmapped.any():
            break
        for dy, dx in ((-1, 0), (1, 0), (0, -1), (0, 1)):
            shifted_z = np.roll(np.roll(zone, dy, axis=0), dx, axis=1)
            shifted_e = np.roll(np.roll(edge_score, dy, axis=0), dx, axis=1)
            fill = unmapped & (shifted_z > 0)
            zone[fill] = shifted_z[fill]
            edge_score[fill] = shifted_e[fill]
            unmapped = zone == 0

    return zone, edge_score


def author_psx_skin(src_img: Image.Image, pos: np.ndarray, uv: np.ndarray, tris: np.ndarray, landmarks: dict, spec: dict) -> bytes:
    """Author a crisp 256x256 uncompressed 32-bit TGA with RGB555 + 4x4 Bayer dithering,
    preserving each sword's forged detail while matching Vesper Ossuary's dark-gothic infirmary palette.
    """
    size = 256
    # Sharpen lightly before downsampling to 256x256 so PSX/Saturn facets & filigree stay razor-crisp
    resized = src_img.convert("RGB").resize((size, size), Image.Resampling.LANCZOS)
    resized = resized.filter(ImageFilter.UnsharpMask(radius=1.1, percent=135, threshold=3))
    src = np.asarray(resized, dtype=np.float32) / 255.0

    zone, edge_score = rasterize_uv_zone_masks(pos, uv, tris, landmarks, size=size)
    pal = spec["palette"]

    # Source luminance & local micro-detail contrast
    luma = src @ np.array([0.2126, 0.7152, 0.0722], dtype=np.float32)
    # Normalize luminance smoothly per zone to bring out crisp PSX contrast
    yy, xx = np.mgrid[0:size, 0:size].astype(np.float32)
    fine_grain = (
        np.sin(xx * 0.73 + yy * 0.31) * np.cos(xx * 0.29 - yy * 0.67) * 0.022
    ).astype(np.float32)

    out = src.copy()

    # 1. BLADE ZONE (zone == 1 or fallback zone == 0): aged/blued steel + dark fuller + bright edge glint
    m_blade = (zone == 1) | (zone == 0)
    if m_blade.any():
        bl_luma = np.clip((luma - 0.12) * 1.28 + 0.08, 0.0, 1.0)
        # Boost contrast between shadowed central fuller and sharpened outer cutting edge
        fuller_dip = 0.76 + 0.34 * edge_score
        edge_glint = np.clip((edge_score - 0.62) / 0.38, 0.0, 1.0) ** 1.4
        steel_tone = np.clip(bl_luma * fuller_dip + fine_grain, 0.0, 1.0)

        dark = np.asarray(pal["blade_dark"], dtype=np.float32)
        tint = np.asarray(pal["blade_tint"], dtype=np.float32)
        edge_c = np.asarray(pal["blade_edge"], dtype=np.float32)

        # Preserve 42% of source chromatic character + 58% aged/blued steel ramp
        steel_ramp = dark * (1.0 - steel_tone[..., None]) + tint * (steel_tone[..., None] * 0.92)
        blade_rgb = 0.40 * (src * tint) + 0.60 * steel_ramp
        # Crisp metallic highlight glint along cutting edge
        blade_rgb = blade_rgb * (1.0 - 0.42 * edge_glint[..., None]) + edge_c * (0.42 * edge_glint[..., None] * (0.55 + 0.45 * bl_luma[..., None]))
        out[m_blade] = np.clip(blade_rgb[m_blade], 0.0, 1.0)

    # 2. GUARD & POMMEL ZONE (zone == 2): tarnished brass / blackened wrought iron + verdigris patina
    m_guard = zone == 2
    if m_guard.any():
        gd_luma = np.clip((luma - 0.08) * 1.24 + 0.06, 0.0, 1.0)
        gtint = np.asarray(pal["guard_tint"], dtype=np.float32)
        patina = np.asarray(pal["guard_patina"], dtype=np.float32)
        # Preserve warm gold/brass & cool teal inlays already in source (e.g. gladi brass, swert teal!)
        # while enriching dark recesses with infirmary verdigris patina
        guard_rgb = np.clip(src * (0.55 + 0.55 * gtint), 0.0, 1.0)
        brass_hi = np.clip(gd_luma[..., None] * gtint * 0.95, 0.0, 1.0)
        guard_rgb = 0.52 * guard_rgb + 0.48 * brass_hi
        recess = np.clip((0.36 - gd_luma) / 0.36, 0.0, 1.0) * 0.42
        guard_rgb = guard_rgb * (1.0 - recess[..., None]) + patina * recess[..., None]
        out[m_guard] = np.clip(guard_rgb[m_guard], 0.0, 1.0)

    # 3. GRIP ZONE (zone == 3): worn oxblood / charcoal leather wrap with diagonal wrap crease shading
    m_grip = zone == 3
    if m_grip.any():
        gr_luma = np.clip((luma - 0.06) * 1.32 + 0.05, 0.0, 1.0)
        g_hi = np.asarray(pal["grip_rgb"], dtype=np.float32)
        g_lo = np.asarray(pal["grip_dark"], dtype=np.float32)
        # Subtle diagonal stitched leather rib texture blended with source grip relief
        rib = 0.5 + 0.5 * np.sin((xx * 0.45 + yy * 0.32))
        tone = np.clip(0.75 * gr_luma + 0.25 * rib, 0.0, 1.0)
        grip_rgb = g_lo * (1.0 - tone[..., None]) + g_hi * (tone[..., None] * 1.15)
        # Blend 28% source shading to keep rings/ferrules/bindings intact
        grip_rgb = 0.72 * grip_rgb + 0.28 * (src * np.array([1.05, 0.65, 0.60], dtype=np.float32))
        out[m_grip] = np.clip(grip_rgb[m_grip], 0.0, 1.0)

    # Final subtle gothic contrast lift so silhouettes & details pop under cool + candlelight
    out = np.clip((out - 0.5) * 1.10 + 0.5, 0.0, 1.0)

    # Authentic Sega Saturn / PSX 4x4 Bayer ordered dither + exact RGB555 (5-bit/channel) quantization!
    bayer = BAYER_4X4[np.arange(size)[:, None] % 4, np.arange(size)[None, :] % 4]
    levels = 31.0  # 5-bit per channel = 32 levels (RGB555)
    out_dithered = out + (bayer / levels)[..., None] * 1.15
    rgb555 = np.round(np.clip(out_dithered, 0.0, 1.0) * levels) / levels

    # Pack uncompressed 32-bit BGRA bottom-left TGA (matching vesper::vr::decodeRelicTga & render_gallery.py)
    rgba = np.ones((size, size, 4), dtype=np.float32)
    rgba[:, :, :3] = rgb555
    rgba_bottomup = rgba[::-1].copy()
    pixels = np.rint(rgba_bottomup * 255.0).astype(np.uint8)
    header = struct.pack("<BBB5xHHHHBB", 0, 0, 2, 0, 0, size, size, 32, 8)
    return header + pixels[:, :, [2, 1, 0, 3]].tobytes(), rgb555


# ---------------------------------------------------------------------------
# Compliant Multi-Frame MD3 v15 Exporter (matches native/md3.cpp & build_set.py)
# ---------------------------------------------------------------------------
def write_md3(path: Path, surf_name: str, shader_path: str, uv: np.ndarray, tris: np.ndarray, frames_pn: list, tags: list, frame_names: list[str]):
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

    # Reverse triangle winding on write because native/md3.cpp reads {d, c, a} back to CCW!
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
# Crisp Nearest-Neighbor PSX / Saturn Multi-Angle Studio Renderer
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
    """Read back the actual exported quantized MD3 frame so renders prove real export fidelity."""
    data = md3_path.read_bytes()
    hdr = struct.unpack_from("<4si64s9i", data)
    os = hdr[10]
    sf = struct.unpack_from("<4s64s10i", data, os)
    _, _, _, frames, _, verts, triangles, tri_off, _, uv_off, xyz_off, _ = sf
    f_idx = max(0, min(frame, frames - 1))
    # Reverse triangles back to CCW just like native/md3.cpp!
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
    wire_alpha: float = 0.0,
    hilt_span_m: float | None = None,
):
    right = right / np.linalg.norm(right)
    up = up - np.dot(up, right) * right
    up = up / np.linalg.norm(up)
    depth_dir = np.cross(right, up)

    # Dark studio vertical gradient backdrop
    grad = np.linspace(0.0, 1.0, height, dtype=np.float32)[:, None, None]
    bg = (np.asarray(bg_top, dtype=np.float32) * (1.0 - grad) + np.asarray(bg_bot, dtype=np.float32) * grad)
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

    # Subtle studio grid lines
    pil_bg = Image.fromarray(img)
    bg_draw = ImageDraw.Draw(pil_bg)
    for gx in range(40, width, 40):
        bg_draw.line([(gx, 0), (gx, height)], fill=(29, 32, 39))
    for gy in range(40, height, 40):
        bg_draw.line([(0, gy), (width, gy)], fill=(29, 32, 39))

    # Optional ghost rest-pose silhouette for the live Gorn flex comparison panel!
    if ghost_pts is not None:
        gpx, gpy, _ = proj(ghost_pts)
        for a, b, c in tris:
            poly = [(float(gpx[a]), float(gpy[a])), (float(gpx[b]), float(gpy[b])), (float(gpx[c]), float(gpy[c]))]
            bg_draw.polygon(poly, fill=(38, 44, 56), outline=(56, 66, 84))

    img = np.asarray(pil_bg).copy()

    # Rasterize textured PSX/Saturn mesh (nearest-neighbor sampling, dual gothic key+cool rim lighting)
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
            # Warm candlelight key + cool infirmary moon rim
            nd1 = max(0.0, abs(float(np.dot(fn, key_dir))))
            nd2 = max(0.0, abs(float(np.dot(fn, rim_dir))))
            lit_rgb = (
                np.array([0.46, 0.47, 0.51], dtype=np.float32)
                + np.array([0.74, 0.68, 0.58], dtype=np.float32) * nd1
                + np.array([0.22, 0.30, 0.36], dtype=np.float32) * (nd2 ** 1.4)
            )
        col = np.clip(tex * lit_rgb[None, None, :], 0, 255).astype(np.uint8)
        target = img[y0 : y1 + 1, x0 : x1 + 1]
        target[mask] = col[mask]
        zbuf[y0 : y1 + 1, x0 : x1 + 1][mask] = dp[mask]

    pil_out = Image.fromarray(img)
    odraw = ImageDraw.Draw(pil_out)

    # Mark tag_grip=(0,0,0) and rigid/flex boundary plane x=hilt_span_m when requested
    if hilt_span_m is not None:
        p_grip, p_hilt_lo, p_hilt_hi = np.array([[0.0, 0.0, 0.0]]), np.array([[hilt_span_m, 0.0, -0.09]]), np.array([[hilt_span_m, 0.0, 0.09]])
        gx, gy, _ = proj(p_grip)
        hx0, hy0, _ = proj(p_hilt_lo)
        hx1, hy1, _ = proj(p_hilt_hi)
        # Rigid hilt / flex boundary dashed amber line
        for k in range(0, 12, 2):
            t0, t1 = k / 12.0, (k + 1) / 12.0
            odraw.line(
                [
                    (hx0[0] + t0 * (hx1[0] - hx0[0]), hy0[0] + t0 * (hy1[0] - hy0[0])),
                    (hx0[0] + t1 * (hx1[0] - hx0[0]), hy0[0] + t1 * (hy1[0] - hy0[0])),
                ],
                fill=(230, 175, 78),
                width=2,
            )
        # Grip crosshair
        odraw.ellipse([(gx[0] - 5, gy[0] - 5), (gx[0] + 5, gy[0] + 5)], outline=(235, 95, 85), width=2)

    return pil_out


def render_4view_sheet(md3_path: Path, skin_tga_path: Path, out_png: Path, spec: dict, landmarks: dict, stats: dict):
    """Render 4-panel studio inspection sheet:
      TL: Full Left Side Profile (f0 rest)
      TR: Right 3/4 Perspective View (f0 rest)
      BL: Hilt & Crossguard Macro Close-Up (f0 rest)
      BR: Live Gorn Flexible-Blade Bend Pose (f6 peak flex vs ghost f0 rest)
    """
    pts0, tris, uv = read_md3_frame(md3_path, 0)
    pts_flex, _, _ = read_md3_frame(md3_path, PEAK_FLEX_FRAME)
    tex_u8 = np.asarray(Image.open(skin_tga_path).convert("RGB"))

    hilt_span = landmarks["hilt_span_m"]
    # Panel 1: Left Side Profile (+X right, +Z up)
    p1 = raster_view(
        pts0, tris, uv, tex_u8,
        right=np.array([1.0, 0.0, 0.0]),
        up=np.array([0.0, 0.0, 1.0]),
        hilt_span_m=hilt_span,
    )
    # Panel 2: Right 3/4 View (angled to show blade bevels, guard depth, fuller & skin)
    p2 = raster_view(
        pts0, tris, uv, tex_u8,
        right=np.array([0.86, -0.51, 0.0]),
        up=np.array([0.16, 0.27, 0.95]),
    )
    # Panel 3: Hilt & Crossguard Close-Up (3/4 macro zoom on pommel, grip, guard, ricasso)
    hilt_crop = pts0[:, 0] <= (hilt_span + 0.075)
    p3 = raster_view(
        pts0, tris, uv, tex_u8,
        right=np.array([0.84, -0.54, 0.0]),
        up=np.array([0.14, 0.22, 0.96]),
        pad=0.10,
        crop_mask=hilt_crop,
        hilt_span_m=hilt_span,
    )
    # Panel 4: Live Gorn Flexible-Blade Bend Pose (elevated top-oblique 3/4 so lateral +Y & arc +Z curve pops!)
    p4 = raster_view(
        pts_flex, tris, uv, tex_u8,
        right=np.array([0.96, 0.20, 0.18]),
        up=np.array([-0.24, 0.90, 0.36]),
        pad=0.09,
        ghost_pts=pts0,
        hilt_span_m=hilt_span,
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
        f"{spec['code']} {spec['label'].upper()} ({spec['source_file']}) | "
        f"{stats['triangles']} TRIS | LEN {landmarks['total_length_m']*100:.0f}CM | "
        f"HILT {hilt_span*100:.1f}CM | FLEX {stats['max_tip_flex_cm']:.1f}CM"
    )
    draw_scaled_text(canvas, (margin, 14), header_str, 2, (234, 220, 188), max_width=cw - margin * 2)

    panels = [
        (0, 0, p1, f"1. LEFT SIDE PROFILE (F0 REST | GRIP=RED, HILT SPAN={hilt_span*100:.1f}CM)"),
        (1, 0, p2, f"2. RIGHT 3/4 VIEW (256X256 RGB555/BAYER TGA SKIN)"),
        (0, 1, p3, f"3. HILT & CROSSGUARD CLOSE-UP (RIGID REGION X <= {hilt_span*100:.1f}CM)"),
        (1, 1, p4, f"4. LIVE GORN FLEX POSE F{PEAK_FLEX_FRAME} (HILT DRIFT {stats['max_hilt_drift_mm']:.2f}MM | TIP {stats['max_tip_flex_cm']:.1f}CM)"),
    ]
    for col, row, tile, caption in panels:
        x0 = margin + col * (pw + margin)
        y0 = head_h + row * (ph + label_h + margin)
        draw.rectangle([(x0 - 1, y0 - 1), (x0 + pw, y0 + ph + label_h)], outline=(52, 58, 68))
        canvas.paste(tile, (x0, y0))
        draw.rectangle([(x0, y0 + ph), (x0 + pw - 1, y0 + ph + label_h - 1)], fill=(18, 21, 26))
        draw_scaled_text(canvas, (x0 + 8, y0 + ph + 5), caption, 1, (215, 198, 154))

    canvas.save(out_png)


# ---------------------------------------------------------------------------
# Main Build Pipeline
# ---------------------------------------------------------------------------
def sha256_file(p: Path) -> str:
    return hashlib.sha256(p.read_bytes()).hexdigest()


def build_all(only_slugs: set[str] | None = None):
    MODELS_DIR.mkdir(parents=True, exist_ok=True)
    SKINS_DIR.mkdir(parents=True, exist_ok=True)
    RENDERS_DIR.mkdir(parents=True, exist_ok=True)

    meta_path = OUT_DIR / "meta_swords.json"
    existing_by_id = {}
    if only_slugs and meta_path.is_file():
        for row in json.loads(meta_path.read_text()).get("swords", []):
            existing_by_id[row["id"]] = row

    sword_records = []

    for spec in SWORD_SPECS:
        if only_slugs and spec["slug"] not in only_slugs:
            if spec["id"] in existing_by_id:
                sword_records.append(existing_by_id[spec["id"]])
            continue
        src_path = SRC_DIR / spec["source_file"]
        raw_pos, raw_uv, raw_tris, src_tex = read_glb(src_path)

        # 1. Align into canonical MD3 weapon space (+X fwd, +Y left, +Z up, grip=(0,0,0))
        pos_aligned, tris_aligned, lm = align_sword(raw_pos, raw_tris, spec)
        uv_aligned = raw_uv
        if spec["slug"] == "scim":
            pos_aligned, uv_aligned, tris_aligned = remove_detached_guard_chain(
                pos_aligned, uv_aligned, tris_aligned
            )

        # 2. Slice blade longitudinally into 12 clean segments (exact seam at x=hilt_span_m)
        pos0, uv0, tris0, cut_xs = subdivide_blade_longitudinally(
            pos_aligned, uv_aligned, tris_aligned, lm["hilt_span_m"], lm["x_max_m"], n_slices=BLADE_SLICES
        )
        norm0 = compute_vertex_normals(pos0, tris0)

        # 3. Author 256x256 uncompressed RGB555 + 4x4 Bayer-dithered TGA skin
        skin_rel = f"skins/{spec['id']}.tga"
        skin_path = OUT_DIR / skin_rel
        tga_bytes, _ = author_psx_skin(src_tex, pos0, uv0, tris0, lm, spec)
        skin_path.write_bytes(tga_bytes)

        # 4. Generate 24-frame @ 15 fps Gorn quadratic cantilever flex animation
        schedule = flex_schedule_24(lm["blade_length_m"], spec["flex_lat_ratio"], spec["flex_arc_ratio"])
        frames_pn = []
        eye3 = np.eye(3, dtype=np.float64)
        zero3 = np.zeros(3, dtype=np.float64)
        guard_pos = np.array([lm["guard_x_m"], 0.0, 0.0], dtype=np.float64)

        tag_tip_frames = []
        frame_names = []
        for f, (by, bz) in enumerate(schedule):
            pf, nf = apply_blade_flex(pos0, norm0, lm["hilt_span_m"], lm["blade_length_m"], by, bz)
            frames_pn.append((pf, nf))
            tp, tr = tip_frame_for_bend(lm["tip_pos_m"], lm["hilt_span_m"], lm["blade_length_m"], by, bz)
            tag_tip_frames.append((tp, tr))
            frame_names.append("rest_00" if f == 0 else f"flex_{f:02d}")

        tags = [
            ("tag_origin", [(zero3, eye3)] * NUM_FRAMES),
            ("tag_grip", [(zero3, eye3)] * NUM_FRAMES),
            ("tag_guard", [(guard_pos, eye3)] * NUM_FRAMES),
            ("tag_tip", tag_tip_frames),
        ]

        # 5. Export MD3
        md3_rel = f"models/{spec['id']}.md3"
        md3_path = OUT_DIR / md3_rel
        write_md3(md3_path, spec["id"], skin_rel, uv0, tris0, frames_pn, tags, frame_names)

        # 6. Measure post-quantization rigid hilt drift & peak blade-tip flex directly from exported MD3!
        q0, _, _ = read_md3_frame(md3_path, 0)
        hilt_mask_q = q0[:, 0] <= lm["hilt_span_m"] + 1e-4
        max_hilt_drift_m = 0.0
        max_tip_flex_m = 0.0
        for f in range(1, NUM_FRAMES):
            qf, _, _ = read_md3_frame(md3_path, f)
            disp = np.linalg.norm(qf - q0, axis=1)
            if hilt_mask_q.any():
                max_hilt_drift_m = max(max_hilt_drift_m, float(disp[hilt_mask_q].max()))
            max_tip_flex_m = max(max_tip_flex_m, float(disp.max()))

        # Count distinct X rings along the blade (> hilt_span_m)
        blade_xs = np.round(q0[q0[:, 0] >= lm["hilt_span_m"] - 1e-3, 0], 3)
        blade_rings = int(len(np.unique(blade_xs)))

        stats = {
            "vertices": int(len(pos0)),
            "triangles": int(len(tris0)),
            "source_triangles": int(len(raw_tris)),
            "blade_slices": BLADE_SLICES,
            "blade_rings": blade_rings,
            "max_hilt_drift_mm": round(max_hilt_drift_m * 1000.0, 4),
            "max_tip_flex_cm": round(max_tip_flex_m * 100.0, 2),
        }

        # 7. Render 4-angle + live Gorn flex sheet
        render_rel = f"renders/{spec['id']}_views.png"
        render_path = OUT_DIR / render_rel
        render_4view_sheet(md3_path, skin_path, render_path, spec, lm, stats)

        rec = {
            "code": spec["code"],
            "id": spec["id"],
            "slot_id": spec["id"],
            "slug": spec["slug"],
            "label": spec["label"],
            "archetype": spec["archetype"],
            "class": "sword",
            "source_file": spec["source_file"],
            "source_sha256": sha256_file(src_path),
            "model": md3_rel,
            "md3_sha256": sha256_file(md3_path),
            "skin": skin_rel,
            "skins": [skin_rel],
            "skin_size": [256, 256],
            "skin_format": "uncompressed_32bit_tga_rgb555_bayer4x4",
            "render_views": render_rel,
            "frames": NUM_FRAMES,
            "fps": FPS,
            "clips": {
                "rest": {"start": 0, "count": 1},
                "flex_preview": {"start": 0, "count": NUM_FRAMES},
            },
            "tags": ["tag_origin", "tag_grip", "tag_guard", "tag_tip"],
            "vertices": stats["vertices"],
            "triangles": stats["triangles"],
            "source_triangles": stats["source_triangles"],
            "length_m": round(lm["total_length_m"], 4),
            "total_length_m": round(lm["total_length_m"], 4),
            "hilt_span_m": round(lm["hilt_span_m"], 4),
            "blade_length_m": round(lm["blade_length_m"], 4),
            "guard_x_m": round(lm["guard_x_m"], 4),
            "tip_pos_m": [round(float(v), 4) for v in lm["tip_pos_m"]],
            "blade_flex": {
                "model": "BladeFlexState_quadratic_cantilever",
                "blade_slices": BLADE_SLICES,
                "blade_rings": blade_rings,
                "peak_flex_frame": PEAK_FLEX_FRAME,
                "max_hilt_drift_mm": stats["max_hilt_drift_mm"],
                "max_tip_flex_cm": stats["max_tip_flex_cm"],
            },
        }
        sword_records.append(rec)
        print(
            f"[{spec['code']}] {spec['id']:16s} tris={stats['triangles']:4d} (src {stats['source_triangles']:4d}) "
            f"verts={stats['vertices']:4d} len={lm['total_length_m']:.3f}m hilt={lm['hilt_span_m']:.3f}m "
            f"blade={lm['blade_length_m']:.3f}m rings={blade_rings} "
            f"hilt_drift={stats['max_hilt_drift_mm']:.4f}mm tip_flex={stats['max_tip_flex_cm']:.2f}cm"
        )

    meta = {
        "class": "sword",
        "count": len(sword_records),
        "style": "sega_saturn_psx_dark_gothic_infirmary",
        "coordinate_convention": {
            "md3_space": "+X forward, +Y left, +Z up, 32 units = 1 m",
            "native_engine_space": "+X right, +Y up, -Z forward (vesper::md3::Model)",
            "grip_origin": "tag_grip = (0, 0, 0)",
        },
        "swords": sword_records,
    }
    meta_path = OUT_DIR / "meta_swords.json"
    meta_path.write_text(json.dumps(meta, indent=2) + "\n")
    print(f"Wrote {meta_path} ({len(sword_records)} swords)")


if __name__ == "__main__":
    import sys
    only = set(sys.argv[1:]) if len(sys.argv) > 1 else None
    build_all(only)
