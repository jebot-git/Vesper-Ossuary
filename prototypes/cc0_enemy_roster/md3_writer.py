#!/usr/bin/env python3
"""Standalone multi-frame MD3 v15 (IDP3) writer, reader, and validator for CC0 enemies.

Coordinate & unit contract:
  - +X forward, +Y left, +Z up
  - Floor origin at z = 0 (unless floating)
  - 32 MD3 units = 1 metre (quantized by 64x in int16 -> 2048 steps/m, max +-15.99 m)
  - <= 32 surfaces total
  - <= 1,365 triangles and <= 4,096 vertices per surface chunk
  - Per-frame bounding boxes & radii
  - Per-frame MD3 tags (tag_origin, tag_head, tag_weakpoint, tag_weapon)

Pure NumPy + stdlib (works in both Blender 5.4 embedded Python and system Python).
"""
from __future__ import annotations

import struct
from pathlib import Path
from typing import Any

import numpy as np

MD3_MAGIC = b"IDP3"
MD3_VERSION = 15
MD3_SCALE = 32.0  # 32 MD3 units = 1 metre
MD3_XYZ_SCALE = 64.0  # MD3 int16 fixed-point scale (1/64 MD3 unit)
MAX_SURFACES = 32
MAX_TRIS_PER_SURFACE = 1365
MAX_VERTS_PER_SURFACE = 4096
MAX_COORD_M = 15.99
MAX_TOTAL_TRIS = 5000

STANDARD_TAGS = ("tag_origin", "tag_head", "tag_weakpoint", "tag_weapon")


def _cstring(raw: bytes) -> str:
    return raw.split(b"\0", 1)[0].decode("utf-8", errors="replace")


def encode_normals(normals: np.ndarray) -> np.ndarray:
    """Encode Nx3 float unit normals into MD3 int16 lat/lng codes."""
    n = np.asarray(normals, dtype=np.float64)
    lens = np.linalg.norm(n, axis=1, keepdims=True)
    safe = np.where(lens > 1e-8, lens, 1.0)
    n = np.where(lens > 1e-8, n / safe, np.array([0.0, 0.0, 1.0]))
    nx, ny, nz = n[:, 0], n[:, 1], n[:, 2]
    lat = np.rint(np.arctan2(ny, nx) * (128.0 / np.pi)).astype(np.int64) % 256
    lng = np.rint(np.arccos(np.clip(nz, -1.0, 1.0)) * (128.0 / np.pi)).astype(np.int64) % 256
    return ((lat << 8) | lng).astype(np.uint16).view(np.int16)


def decode_normals(codes: np.ndarray) -> np.ndarray:
    """Decode MD3 int16 lat/lng normal codes back into Nx3 float32 unit normals."""
    u = np.asarray(codes, dtype="<i2").view(np.uint16)
    lat = ((u >> 8) & 0xFF).astype(np.float64) * (np.pi / 128.0)
    lng = (u & 0xFF).astype(np.float64) * (np.pi / 128.0)
    sin_lng = np.sin(lng)
    nx = np.cos(lat) * sin_lng
    ny = np.sin(lat) * sin_lng
    nz = np.cos(lng)
    return np.stack([nx, ny, nz], axis=1).astype(np.float32)


def compute_vertex_normals(pos: np.ndarray, tris: np.ndarray) -> np.ndarray:
    """Compute area-weighted smooth vertex normals for a triangle mesh."""
    p = np.asarray(pos, dtype=np.float64)
    t = np.asarray(tris, dtype=np.int64)
    v0 = p[t[:, 0]]
    v1 = p[t[:, 1]]
    v2 = p[t[:, 2]]
    fn = np.cross(v1 - v0, v2 - v0)
    vn = np.zeros_like(p, dtype=np.float64)
    np.add.at(vn, t[:, 0], fn)
    np.add.at(vn, t[:, 1], fn)
    np.add.at(vn, t[:, 2], fn)
    lens = np.linalg.norm(vn, axis=1, keepdims=True)
    safe = np.where(lens > 1e-10, lens, 1.0)
    vn = np.where(lens > 1e-10, vn / safe, np.array([0.0, 0.0, 1.0]))
    return vn.astype(np.float32)


def split_surface_chunks(
    surf_name: str,
    shader_path: str,
    uv: np.ndarray,
    tris: np.ndarray,
    frames_pn: list[tuple[np.ndarray, np.ndarray]],
    max_tris: int = MAX_TRIS_PER_SURFACE,
    max_verts: int = MAX_VERTS_PER_SURFACE,
) -> list[tuple[str, str, np.ndarray, np.ndarray, list[tuple[np.ndarray, np.ndarray]]]]:
    """Split a multi-frame surface into MD3-compliant chunks (<=1365 tris, <=4096 verts)."""
    uv_arr = np.asarray(uv, dtype=np.float32)
    tri_arr = np.asarray(tris, dtype=np.int32)
    num_tris = len(tri_arr)
    num_verts = len(uv_arr)

    if num_tris == 0:
        return []
    if num_tris <= max_tris and num_verts <= max_verts:
        return [(surf_name, shader_path, uv_arr, tri_arr, frames_pn)]

    chunks: list[tuple[str, str, np.ndarray, np.ndarray, list[tuple[np.ndarray, np.ndarray]]]] = []
    # Greedy triangle batching keeping both tri count and unique vertex count in bounds
    cur_tris: list[int] = []
    cur_verts: set[int] = set()
    chunk_idx = 0

    def flush() -> None:
        nonlocal chunk_idx, cur_tris, cur_verts
        if not cur_tris:
            return
        sub_tris = tri_arr[cur_tris]
        uniq, inv = np.unique(sub_tris, return_inverse=True)
        local_tris = inv.reshape(-1, 3).astype(np.int32)
        local_uv = uv_arr[uniq]
        local_frames = [(p[uniq], n[uniq]) for (p, n) in frames_pn]
        cname = f"{surf_name[:58]}_{chunk_idx}"
        chunks.append((cname, shader_path, local_uv, local_tris, local_frames))
        chunk_idx += 1
        cur_tris = []
        cur_verts = set()

    for ti in range(num_tris):
        a, b, c = int(tri_arr[ti, 0]), int(tri_arr[ti, 1]), int(tri_arr[ti, 2])
        new_v = (0 if a in cur_verts else 1) + (0 if b in cur_verts else 1) + (0 if c in cur_verts else 1)
        if len(cur_tris) + 1 > max_tris or len(cur_verts) + new_v > max_verts:
            flush()
        cur_tris.append(ti)
        cur_verts.add(a)
        cur_verts.add(b)
        cur_verts.add(c)
    flush()
    return chunks


def write_md3(
    path: str | Path,
    surfaces: list[tuple[str, str, np.ndarray, np.ndarray, list[tuple[np.ndarray, np.ndarray]]]],
    tags: list[tuple[str, list[tuple[np.ndarray, np.ndarray]]]],
    num_frames: int,
    frame_names: list[str] | None = None,
    auto_split: bool = True,
) -> dict[str, Any]:
    """Write a compliant multi-frame MD3 v15 (IDP3) file.

    Parameters
    ----------
    path : Path
        Output `.md3` path.
    surfaces : list of (name, shader_path, uv, tris, frames_pn)
        `uv`: (V, 2) float32; `tris`: (T, 3) int32 CCW outward winding;
        `frames_pn`: list of length `num_frames` (or 1 for static) of `(pos_m, norm)`
        where `pos_m` is (V, 3) in metres (+X fwd, +Y left, +Z up) and `norm` is (V, 3).
    tags : list of (tag_name, frames_ta)
        `frames_ta`: list of length `num_frames` (or 1 for static) of `(origin_m, axis_3x3)`.
        Columns of `axis_3x3` are the tag's X, Y, Z basis vectors.
    num_frames : int
        Total animation frames (>= 1).
    frame_names : list[str], optional
        Per-frame names (up to 15 ASCII chars each).
    auto_split : bool
        If True, automatically splits surfaces exceeding 1,365 tris or 4,096 verts.
    """
    out_path = Path(path)
    out_path.parent.mkdir(parents=True, exist_ok=True)

    if num_frames < 1:
        raise ValueError(f"MD3 num_frames must be >= 1 for {out_path.name}")
    if not surfaces:
        raise ValueError(f"MD3 must have at least 1 surface for {out_path.name}")

    expanded: list[tuple[str, str, np.ndarray, np.ndarray, list[tuple[np.ndarray, np.ndarray]]]] = []
    for surf_name, shader_path, uv, tris, frames_pn in surfaces:
        if len(frames_pn) == 1 and num_frames > 1:
            frames_pn = frames_pn * num_frames
        if len(frames_pn) != num_frames:
            raise ValueError(
                f"Surface '{surf_name}' has {len(frames_pn)} frames, expected {num_frames}"
            )
        if auto_split:
            expanded.extend(
                split_surface_chunks(surf_name, shader_path, uv, tris, frames_pn)
            )
        else:
            expanded.append((surf_name, shader_path, uv, tris, frames_pn))

    if not (1 <= len(expanded) <= MAX_SURFACES):
        raise ValueError(
            f"MD3 surface count {len(expanded)} out of [1..{MAX_SURFACES}] for {out_path.name}"
        )

    pack = struct.pack
    per_frame_coords_md3: list[list[np.ndarray]] = [[] for _ in range(num_frames)]
    surfaces_blob = bytearray()
    total_tris = 0
    total_verts = 0

    for surf_name, shader_path, uv, tris, frames_pn in expanded:
        shader_bytes_raw = shader_path.encode("utf-8")
        if len(shader_bytes_raw) >= 64:
            raise ValueError(f"MD3 shader path >= 64 bytes: {shader_path}")
        clean_name = surf_name.encode("utf-8")[:63]

        uv_arr = np.asarray(uv, dtype="<f4")
        tri_arr = np.asarray(tris, dtype="<i4")
        num_verts = int(len(uv_arr))
        num_tris = int(len(tri_arr))

        if num_verts < 3 or num_verts > MAX_VERTS_PER_SURFACE:
            raise ValueError(
                f"MD3 surface '{surf_name}' vertex count {num_verts} out of [3..{MAX_VERTS_PER_SURFACE}]"
            )
        if num_tris < 1 or num_tris > MAX_TRIS_PER_SURFACE:
            raise ValueError(
                f"MD3 surface '{surf_name}' triangle count {num_tris} out of [1..{MAX_TRIS_PER_SURFACE}]"
            )
        if not np.isfinite(uv_arr).all():
            raise ValueError(f"Non-finite UVs in surface '{surf_name}' ({out_path.name})")
        if np.any(tri_arr < 0) or np.any(tri_arr >= num_verts):
            raise ValueError(f"Out-of-range triangle indices in surface '{surf_name}'")

        total_tris += num_tris
        total_verts += num_verts

        xyzn_chunks = []
        for f in range(num_frames):
            pos_m, norm = frames_pn[f]
            pos_m = np.asarray(pos_m, dtype=np.float64)
            if pos_m.shape != (num_verts, 3):
                raise ValueError(f"Surface '{surf_name}' frame {f} pos shape {pos_m.shape} != ({num_verts}, 3)")
            if not np.isfinite(pos_m).all():
                raise ValueError(f"Non-finite coordinates in surface '{surf_name}' frame {f}")
            max_abs = float(np.max(np.abs(pos_m)))
            if max_abs >= MAX_COORD_M:
                raise ValueError(
                    f"MD3 position out of +-{MAX_COORD_M}m range in '{surf_name}' frame {f}: max={max_abs:.4f}m"
                )
            pos_md3 = pos_m * MD3_SCALE
            per_frame_coords_md3[f].append(pos_md3)
            norm_code = encode_normals(norm)
            xyz_q = np.rint(pos_md3 * MD3_XYZ_SCALE).astype("<i2")
            xyzn = np.empty((num_verts, 4), dtype="<i2")
            xyzn[:, :3] = xyz_q
            xyzn[:, 3] = norm_code
            xyzn_chunks.append(xyzn.tobytes())

        # MD3 uses reversed (CW) triangle winding
        idx_bytes = tri_arr[:, ::-1].tobytes()
        shader_bytes = pack("<64si", shader_bytes_raw, 0)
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
            clean_name,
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

    # Per-frame bounding boxes & radii (56 bytes each)
    frames_blob = bytearray()
    all_lo = np.full(3, np.inf, dtype=np.float64)
    all_hi = np.full(3, -np.inf, dtype=np.float64)
    rest_lo = np.zeros(3, dtype=np.float64)
    rest_hi = np.zeros(3, dtype=np.float64)

    for f in range(num_frames):
        coords = np.concatenate(per_frame_coords_md3[f], axis=0)
        lo = coords.min(axis=0)
        hi = coords.max(axis=0)
        if f == 0:
            rest_lo = lo / MD3_SCALE
            rest_hi = hi / MD3_SCALE
        all_lo = np.minimum(all_lo, lo / MD3_SCALE)
        all_hi = np.maximum(all_hi, hi / MD3_SCALE)
        center = 0.5 * (lo + hi)
        radius = float(np.linalg.norm(coords - center, axis=1).max())
        fname = (frame_names[f] if frame_names and f < len(frame_names) else f"frame_{f:02d}")[:15]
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

    # Per-frame tags (112 bytes each, frame-major order)
    num_tags = len(tags)
    tags_blob = bytearray()
    for f in range(num_frames):
        for tag_name, frames_ta in tags:
            origin_m, axis = frames_ta[f] if f < len(frames_ta) else frames_ta[0]
            orig = np.asarray(origin_m, dtype=np.float64) * MD3_SCALE
            ax = np.asarray(axis, dtype=np.float64)
            if ax.shape != (3, 3) or not np.isfinite(ax).all() or not np.isfinite(orig).all():
                raise ValueError(f"Invalid tag '{tag_name}' transform at frame {f}")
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
        MD3_MAGIC,
        MD3_VERSION,
        out_path.stem.encode("utf-8")[:63],
        0,
        num_frames,
        num_tags,
        len(expanded),
        0,
        ofs_frames,
        ofs_tags,
        ofs_surfaces,
        ofs_eof,
    )
    payload = header + frames_blob + tags_blob + surfaces_blob
    out_path.write_bytes(payload)

    return {
        "frames": num_frames,
        "tags": [t[0] for t in tags],
        "surfaces": len(expanded),
        "triangles": total_tris,
        "vertices": total_verts,
        "bounds_rest_m": {
            "min": [round(float(v), 4) for v in rest_lo],
            "max": [round(float(v), 4) for v in rest_hi],
            "size": [round(float(v), 4) for v in (rest_hi - rest_lo)],
        },
        "bounds_all_m": {
            "min": [round(float(v), 4) for v in all_lo],
            "max": [round(float(v), 4) for v in all_hi],
        },
        "byte_size": len(payload),
    }


def read_md3(path: str | Path, frame: int = 0) -> dict[str, Any]:
    """Read an MD3 v15 file at a requested frame index.

    Returns dict with keys:
      `name`, `num_frames`, `num_tags`, `num_surfaces`,
      `frame_bounds_md3`, `tags` (dict name -> (origin_m, axis_3x3)),
      `surfaces` (list of dicts: `name`, `shader`, `points_m`, `normals`, `tris`, `uv`).
    """
    p = Path(path)
    data = p.read_bytes()
    if len(data) < 108:
        raise ValueError(f"{p}: file too small ({len(data)} bytes)")
    hdr = struct.unpack_from("<4si64s9i", data, 0)
    magic, version = hdr[0], hdr[1]
    if magic != MD3_MAGIC or version != MD3_VERSION:
        raise ValueError(f"{p}: expected MD3 v15 (IDP3), got {magic!r} v{version}")
    model_name = _cstring(hdr[2])
    num_frames, num_tags, num_surfaces = hdr[4], hdr[5], hdr[6]
    ofs_frames, ofs_tags, ofs_surfaces, ofs_eof = hdr[8], hdr[9], hdr[10], hdr[11]
    if ofs_eof > len(data) or num_frames < 1 or num_surfaces < 1:
        raise ValueError(f"{p}: invalid MD3 header counts/offsets")

    f_idx = max(0, min(int(frame), num_frames - 1))

    # Frame bounds
    f_off = ofs_frames + f_idx * 56
    fb = struct.unpack_from("<10f16s", data, f_off)
    frame_info = {
        "min_m": [v / MD3_SCALE for v in fb[0:3]],
        "max_m": [v / MD3_SCALE for v in fb[3:6]],
        "origin_m": [v / MD3_SCALE for v in fb[6:9]],
        "radius_m": fb[9] / MD3_SCALE,
        "name": _cstring(fb[10]),
    }

    # Tags at f_idx
    tags_out: dict[str, tuple[np.ndarray, np.ndarray]] = {}
    t_base = ofs_tags + f_idx * num_tags * 112
    for ti in range(num_tags):
        tf = struct.unpack_from("<64s12f", data, t_base + ti * 112)
        tname = _cstring(tf[0])
        orig_m = np.array(tf[1:4], dtype=np.float32) / MD3_SCALE
        ax = np.array(
            [
                [tf[4], tf[7], tf[10]],
                [tf[5], tf[8], tf[11]],
                [tf[6], tf[9], tf[12]],
            ],
            dtype=np.float32,
        )
        tags_out[tname] = (orig_m, ax)

    # Surfaces
    surfaces_out = []
    off = ofs_surfaces
    for _ in range(num_surfaces):
        sf = struct.unpack_from("<4s64s10i", data, off)
        if sf[0] != MD3_MAGIC:
            raise ValueError(f"{p}: bad surface magic at {off}")
        sname = _cstring(sf[1])
        s_frames, s_shaders, s_verts, s_tris = sf[3], sf[4], sf[5], sf[6]
        tri_off, shader_off, uv_off, xyz_off, end_off = sf[7], sf[8], sf[9], sf[10], sf[11]
        if s_frames < 1 or s_shaders < 1 or end_off < 108 or off + end_off > len(data):
            raise ValueError(f"{p}: malformed surface '{sname}'")
        shader = _cstring(struct.unpack_from("<64si", data, off + shader_off)[0])
        tris = np.frombuffer(data, dtype="<i4", count=s_tris * 3, offset=off + tri_off).reshape(-1, 3).copy()
        uv = np.frombuffer(data, dtype="<f4", count=s_verts * 2, offset=off + uv_off).reshape(-1, 2).copy()
        sf_idx = min(f_idx, s_frames - 1)
        raw = np.frombuffer(
            data, dtype="<i2", count=s_verts * 4, offset=off + xyz_off + sf_idx * s_verts * 8
        ).reshape(-1, 4)
        points_m = raw[:, :3].astype(np.float32) / (MD3_XYZ_SCALE * MD3_SCALE)
        normals = decode_normals(raw[:, 3])
        if np.any(tris < 0) or np.any(tris >= s_verts) or not np.isfinite(uv).all():
            raise ValueError(f"{p}: invalid indices or UV in surface '{sname}'")
        surfaces_out.append(
            {
                "name": sname,
                "shader": shader,
                "points_m": points_m,
                "normals": normals,
                "tris": tris,
                "uv": uv,
            }
        )
        off += end_off

    return {
        "name": model_name,
        "num_frames": num_frames,
        "num_tags": num_tags,
        "num_surfaces": num_surfaces,
        "frame": frame_info,
        "tags": tags_out,
        "surfaces": surfaces_out,
    }


def validate_md3(
    path: str | Path,
    base_dir: str | Path | None = None,
    floating: bool = False,
    max_total_tris: int = MAX_TOTAL_TRIS,
) -> dict[str, Any]:
    """Validate an exported enemy MD3 against all Vesper Ossuary constraints."""
    p = Path(path)
    doc = read_md3(p, frame=0)
    if doc["num_surfaces"] > MAX_SURFACES:
        raise ValueError(f"{p}: surface count {doc['num_surfaces']} > {MAX_SURFACES}")

    total_tris = 0
    total_verts = 0
    z_min = float("inf")
    z_max = float("-inf")
    for surf in doc["surfaces"]:
        nt = len(surf["tris"])
        nv = len(surf["points_m"])
        if nt > MAX_TRIS_PER_SURFACE:
            raise ValueError(f"{p}: surface '{surf['name']}' tris {nt} > {MAX_TRIS_PER_SURFACE}")
        if nv > MAX_VERTS_PER_SURFACE:
            raise ValueError(f"{p}: surface '{surf['name']}' verts {nv} > {MAX_VERTS_PER_SURFACE}")
        total_tris += nt
        total_verts += nv
        z_min = min(z_min, float(surf["points_m"][:, 2].min()))
        z_max = max(z_max, float(surf["points_m"][:, 2].max()))
        if base_dir is not None:
            tex = (Path(base_dir) / surf["shader"]).resolve()
            if not tex.is_file():
                raise ValueError(f"{p}: missing shader texture {surf['shader']}")

    if total_tris > max_total_tris:
        raise ValueError(f"{p}: total triangles {total_tris} > {max_total_tris}")
    if not floating and abs(z_min) > 0.02:
        raise ValueError(f"{p}: rest frame not grounded (z_min={z_min:.4f}m, expected |z_min| <= 0.02m)")

    missing_tags = [t for t in STANDARD_TAGS if t not in doc["tags"]]
    if missing_tags:
        raise ValueError(f"{p}: missing required MD3 tags: {missing_tags}")

    return {
        "valid": True,
        "frames": doc["num_frames"],
        "surfaces": doc["num_surfaces"],
        "triangles": total_tris,
        "vertices": total_verts,
        "height_m": round(z_max - z_min, 4),
        "z_min_m": round(z_min, 4),
        "z_max_m": round(z_max, 4),
        "tags": sorted(doc["tags"].keys()),
    }
