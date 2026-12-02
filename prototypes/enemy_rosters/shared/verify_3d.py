#!/usr/bin/env python3
"""Structural validator for Vesper Ossuary PSX/Saturn rigged T-pose .glb + animated .md3 models.

Usage:
  python3 verify_3d.py <model.glb> <model.md3>
  python3 verify_3d.py <models_dir>
"""

from __future__ import annotations

import json
import math
import struct
import sys
from pathlib import Path

CLIPS = [
    ("idle", 0, 12),
    ("walk", 12, 12),
    ("attack", 24, 12),
    ("guard", 36, 12),
    ("death", 48, 12),
]
REQUIRED_TAGS = {"tag_head", "tag_weapon", "tag_weakpoint"}


def verify_glb(path: Path) -> dict:
    errors: list[str] = []
    data = path.read_bytes()
    if len(data) < 20:
        return {"path": str(path), "ok": False, "errors": ["File too small for GLB header"]}

    magic, version, total_len = struct.unpack_from("<4sII", data, 0)
    if magic != b"glTF" or version != 2:
        errors.append(f"Invalid GLB header: magic={magic!r}, version={version}")
    if total_len != len(data):
        errors.append(f"GLB length mismatch: header={total_len}, actual={len(data)}")

    json_len, json_type = struct.unpack_from("<I4s", data, 12)
    if json_type != b"JSON":
        errors.append(f"Expected JSON chunk, got {json_type!r}")
        return {"path": str(path), "ok": False, "errors": errors}

    gltf = json.loads(data[20 : 20 + json_len].decode("utf-8"))
    bin_off = 20 + json_len
    bin_len, bin_type = struct.unpack_from("<I4s", data, bin_off)
    if bin_type != b"BIN\x00":
        errors.append(f"Expected BIN chunk, got {bin_type!r}")
    bin_data = data[bin_off + 8 : bin_off + 8 + bin_len]

    skins = gltf.get("skins", [])
    if not skins or not skins[0].get("joints"):
        errors.append("Missing glTF skin / joints")
    num_joints = len(skins[0]["joints"]) if skins else 0

    samplers = gltf.get("samplers", [])
    if not samplers or samplers[0].get("magFilter") != 9728:
        errors.append(f"Missing NEAREST (9728) sampler: {samplers}")

    meshes = gltf.get("meshes", [])
    if not meshes or not meshes[0].get("primitives"):
        errors.append("Missing mesh primitives")
        return {"path": str(path), "ok": False, "errors": errors}

    prim = meshes[0]["primitives"][0]
    attrs = prim.get("attributes", {})
    for req in ("POSITION", "NORMAL", "TEXCOORD_0", "JOINTS_0", "WEIGHTS_0"):
        if req not in attrs:
            errors.append(f"Missing required vertex attribute {req}")

    accessors = gltf.get("accessors", [])
    buffer_views = gltf.get("bufferViews", [])

    # Triangle count
    if "indices" in prim:
        tri_count = accessors[prim["indices"]]["count"] // 3
    else:
        tri_count = accessors[attrs["POSITION"]]["count"] // 3

    if tri_count <= 0 or tri_count > 5000:
        errors.append(f"Triangle count {tri_count} outside (0, 5000]")

    # Inspect POSITION buffer for NaNs and T-pose bounding box
    pos_acc = accessors[attrs["POSITION"]]
    bv = buffer_views[pos_acc["bufferView"]]
    start = bv.get("byteOffset", 0) + pos_acc.get("byteOffset", 0)
    stride = bv.get("byteStride", 12)
    count = pos_acc["count"]
    min_v = [float("inf")] * 3
    max_v = [float("-inf")] * 3
    nan_count = 0
    for i in range(count):
        x, y, z = struct.unpack_from("<fff", bin_data, start + i * stride)
        if not (math.isfinite(x) and math.isfinite(y) and math.isfinite(z)):
            nan_count += 1
            continue
        if x < min_v[0]: min_v[0] = x
        if x > max_v[0]: max_v[0] = x
        if y < min_v[1]: min_v[1] = y
        if y > max_v[1]: max_v[1] = y
        if z < min_v[2]: min_v[2] = z
        if z > max_v[2]: max_v[2] = z

    if nan_count > 0:
        errors.append(f"Found {nan_count} non-finite vertex positions")

    width = max_v[0] - min_v[0]
    height = max_v[1] - min_v[1]
    depth = max_v[2] - min_v[2]
    ratio = width / height if height > 1e-6 else 0.0
    if ratio <= 0.65:
        errors.append(f"T-pose width/height ratio too narrow: {ratio:.3f} (width={width:.3f}m, height={height:.3f}m; need >0.65)")

    return {
        "path": str(path),
        "ok": len(errors) == 0,
        "bytes": len(data),
        "triangles": tri_count,
        "joints": num_joints,
        "bounds_m": [round(width, 3), round(height, 3), round(depth, 3)],
        "tpose_ratio": round(ratio, 3),
        "errors": errors,
    }


def verify_md3(path: Path) -> dict:
    errors: list[str] = []
    data = path.read_bytes()
    if len(data) < 108:
        return {"path": str(path), "ok": False, "errors": ["File too small for MD3 header"]}

    ident, version = struct.unpack_from("<4si", data, 0)
    if ident != b"IDP3" or version != 15:
        errors.append(f"Invalid MD3 header: ident={ident!r}, version={version}")

    flags, num_frames, num_tags, num_surfs, num_skins, ofs_frames, ofs_tags, ofs_surfs, ofs_end = struct.unpack_from(
        "<9i", data, 72
    )
    if ofs_end != len(data):
        errors.append(f"MD3 ofs_end mismatch: header={ofs_end}, actual={len(data)}")
    if num_frames != 60:
        errors.append(f"Expected 60 frames, got {num_frames}")
    if num_tags < 3:
        errors.append(f"Expected >=3 tags, got {num_tags}")
    if num_surfs < 1:
        errors.append("MD3 has 0 surfaces")

    # Read tag names from frame 0
    tag_names: list[str] = []
    for t in range(num_tags):
        off = ofs_tags + t * 112
        raw_name = data[off : off + 64].split(b"\x00", 1)[0].decode("ascii", errors="replace")
        tag_names.append(raw_name)
    missing_tags = REQUIRED_TAGS - set(tag_names)
    if missing_tags:
        errors.append(f"Missing required MD3 tags: {sorted(missing_tags)}")

    # Parse first surface
    s_ident = data[ofs_surfs : ofs_surfs + 4]
    if s_ident != b"IDP3":
        errors.append(f"Invalid MD3 surface ident: {s_ident!r}")
    s_flags, s_frames, s_shaders, s_verts, s_tris, s_ofs_tris, s_ofs_shaders, s_ofs_st, s_ofs_xyz, s_ofs_end = (
        struct.unpack_from("<10i", data, ofs_surfs + 68)
    )
    if s_frames != num_frames:
        errors.append(f"Surface frame count {s_frames} != header {num_frames}")
    if s_tris <= 0 or s_tris > 5000:
        errors.append(f"Surface tri count {s_tris} outside (0, 5000]")

    # Validate triangle indices
    bad_idx = 0
    tri_base = ofs_surfs + s_ofs_tris
    for t in range(s_tris):
        a, b, c = struct.unpack_from("<iii", data, tri_base + t * 12)
        if not (0 <= a < s_verts and 0 <= b < s_verts and 0 <= c < s_verts):
            bad_idx += 1
    if bad_idx > 0:
        errors.append(f"Found {bad_idx} out-of-range triangle indices")

    # Verify non-zero vertex delta in every clip
    xyz_base = ofs_surfs + s_ofs_xyz
    frame_stride = s_verts * 8
    clip_deltas: dict[str, float] = {}
    for clip_name, start_f, length in CLIPS:
        if start_f + length > num_frames:
            errors.append(f"Clip {clip_name} exceeds num_frames={num_frames}")
            continue
        f0_off = xyz_base + start_f * frame_stride
        max_delta = 0.0
        for f in range(start_f + 1, start_f + length):
            ff_off = xyz_base + f * frame_stride
            # Sample up to 200 vertices evenly for fast accurate motion check
            step = max(1, s_verts // 200)
            for v in range(0, s_verts, step):
                x0, y0, z0 = struct.unpack_from("<hhh", data, f0_off + v * 8)
                x1, y1, z1 = struct.unpack_from("<hhh", data, ff_off + v * 8)
                d = math.sqrt((x1 - x0) ** 2 + (y1 - y0) ** 2 + (z1 - z0) ** 2) / 64.0
                if d > max_delta:
                    max_delta = d
        clip_deltas[clip_name] = round(max_delta, 3)
        if max_delta < 0.05:
            errors.append(f"Clip {clip_name} has near-zero motion (max_delta={max_delta:.4f} Q3 units)")

    return {
        "path": str(path),
        "ok": len(errors) == 0,
        "bytes": len(data),
        "frames": num_frames,
        "tags": tag_names,
        "vertices": s_verts,
        "triangles": s_tris,
        "clip_max_delta_q3": clip_deltas,
        "errors": errors,
    }


def main() -> int:
    args = sys.argv[1:]
    pairs: list[tuple[Path, Path]] = []
    if len(args) == 1 and Path(args[0]).is_dir():
        d = Path(args[0])
        for glb in sorted(d.glob("*.glb")):
            pairs.append((glb, glb.with_suffix(".md3")))
        if not pairs:
            print(json.dumps({"ok": False, "error": f"No .glb files found in {d}"}, indent=2))
            return 1
    elif len(args) == 2:
        pairs.append((Path(args[0]), Path(args[1])))
    else:
        print("Usage: verify_3d.py <model.glb> <model.md3> | verify_3d.py <models_dir>", file=sys.stderr)
        return 2

    results = []
    all_ok = True
    for glb_p, md3_p in pairs:
        glb_r = verify_glb(glb_p) if glb_p.exists() else {"path": str(glb_p), "ok": False, "errors": ["Missing GLB"]}
        md3_r = verify_md3(md3_p) if md3_p.exists() else {"path": str(md3_p), "ok": False, "errors": ["Missing MD3"]}
        pair_ok = glb_r["ok"] and md3_r["ok"]
        if not pair_ok:
            all_ok = False
        results.append({"name": glb_p.stem, "ok": pair_ok, "glb": glb_r, "md3": md3_r})

    print(json.dumps({"ok": all_ok, "count": len(results), "results": results}, indent=2))
    return 0 if all_ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
