#!/usr/bin/env python3
"""Render packed MD3/TGA weapons into a consistent-scale four-class contact sheet.

Usage:
    python3 prototypes/cc0_weapon_studies/render_gallery.py \
        --manifest prototypes/cc0_weapon_studies/sets/<set_id>/manifest.json \
        --output prototypes/cc0_weapon_studies/sets/<set_id>/gallery.jpg \
        --title "SET TITLE"

Model and shader paths are resolved relative to the manifest's parent directory.
"""
import argparse
import json
import math
import struct
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent
CLASS_ORDER = ("sword", "polearm", "pistol", "rifle")


def canonical_class(name):
    key = str(name).strip().lower()
    if key.endswith("s") and key[:-1] in CLASS_ORDER:
        return key[:-1]
    return key


def cstring(value):
    return value.split(b"\0", 1)[0].decode("utf-8")


def inside(path, base_dir=ROOT):
    path = path.resolve()
    base = Path(base_dir).resolve()
    if not path.is_relative_to(base):
        raise ValueError(f"path escapes package ({base}): {path}")
    return path


def read_md3(path, base_dir=ROOT, frame=0):
    data = path.read_bytes()
    header = struct.unpack_from("<4si64s9i", data)
    magic, version = header[:2]
    if magic != b"IDP3" or version != 15:
        raise ValueError(f"{path}: expected MD3 v15")
    surface_count, surface_offset, file_end = header[6], header[10], header[11]
    if file_end > len(data) or surface_count < 1:
        raise ValueError(f"{path}: invalid header")
    result = []
    off = surface_offset
    for _ in range(surface_count):
        fields = struct.unpack_from("<4s64s10i", data, off)
        if fields[0] != b"IDP3":
            raise ValueError(f"{path}: bad surface")
        _, _, flags, frames, shaders, verts, triangles, tri_off, shader_off, uv_off, xyz_off, end = fields
        if frames < 1 or shaders < 1 or end < 108 or off + end > len(data):
            raise ValueError(f"{path}: malformed surface")
        f_idx = max(0, min(int(frame), frames - 1))
        name = cstring(struct.unpack_from("<64si", data, off + shader_off)[0])
        texture = inside(Path(base_dir) / name, base_dir)
        if not texture.is_file() and not texture.suffix:
            texture = texture.with_suffix(".tga")
        with Image.open(texture) as image:
            image = np.asarray(image.convert("RGBA")).copy()
        index = np.frombuffer(data, dtype="<i4", count=triangles * 3, offset=off + tri_off).reshape(-1, 3).copy()
        uv = np.frombuffer(data, dtype="<f4", count=verts * 2, offset=off + uv_off).reshape(-1, 2).copy()
        frame_byte_off = off + xyz_off + f_idx * verts * 8
        raw = np.frombuffer(data, dtype="<i2", count=verts * 4, offset=frame_byte_off).reshape(-1, 4)
        points = raw[:, :3].astype(float) / 64.0
        if np.any(index < 0) or np.any(index >= verts) or not np.isfinite(uv).all():
            raise ValueError(f"{path}: invalid indices or UV")
        result.append((points, index, uv, image))
        off += end
    return result


def text(draw, xy, value, scale, colour):
    font = ImageFont.load_default_imagefont()
    value = str(value).replace("–", "-").replace("—", "-").replace("’", "'")
    box = font.getbbox(value)
    tile = Image.new("RGBA", (box[2] - box[0] + 2, box[3] - box[1] + 2))
    ImageDraw.Draw(tile).text((1 - box[0], 1 - box[1]), value, font=font, fill=colour)
    tile = tile.resize((tile.width * scale, tile.height * scale), Image.Resampling.NEAREST)
    return tile


def project(points):
    # MD3 source convention: +X is forward and +Z is up.
    right = np.array([0.957826, 0.287348, 0.0])
    up = np.array([-0.1285, 0.4284, 0.8944])
    depth = np.cross(right, up)
    return points @ right, points @ up, points @ depth


def raster(surfaces, scale, width=360, height=236):
    image = np.full((height, width, 3), (28, 31, 34), dtype=np.uint8)
    zbuf = np.full((height, width), -np.inf)
    allp = np.concatenate([p for p, _, _, _ in surfaces])
    px, py, _ = project(allp)
    cx = (px.min() + px.max()) / 2
    cy = (py.min() + py.max()) / 2
    for points, tris, uv, texture in surfaces:
        x, y, z = project(points)
        x = (x - cx) * scale + width / 2
        y = height / 2 - (y - cy) * scale
        for tri in tris:
            a, b, c = tri
            x0 = max(0, int(math.floor(min(x[tri]))))
            x1 = min(width - 1, int(math.ceil(max(x[tri]))))
            y0 = max(0, int(math.floor(min(y[tri]))))
            y1 = min(height - 1, int(math.ceil(max(y[tri]))))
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
            wc = 1 - wa - wb
            depth = wa * z[a] + wb * z[b] + wc * z[c]
            mask = (wa >= -1e-6) & (wb >= -1e-6) & (wc >= -1e-6) & (depth > zbuf[y0 : y1 + 1, x0 : x1 + 1])
            if not mask.any():
                continue
            t = wa[..., None] * uv[a] + wb[..., None] * uv[b] + wc[..., None] * uv[c]
            tx = np.floor((t[..., 0] % 1) * texture.shape[1]).astype(int)
            ty = np.floor((t[..., 1] % 1) * texture.shape[0]).astype(int)
            n = np.cross(points[b] - points[a], points[c] - points[a])
            norm = np.linalg.norm(n)
            light = 0.90 if norm == 0 else 0.76 + 0.28 * abs(np.dot(n / norm, np.array([-0.35, -0.65, 0.6745])))
            texels = texture[ty, tx]
            mask &= texels[..., 3] >= 128
            if not mask.any():
                continue
            rgb = np.clip(texels[..., :3].astype(float) * light, 0, 255).astype("u1")
            target = image[y0 : y1 + 1, x0 : x1 + 1]
            target[mask] = rgb[mask]
            zbuf[y0 : y1 + 1, x0 : x1 + 1][mask] = depth[mask]
    return Image.fromarray(image)


def resolve_frame_for_row(row, frame=0, action_poses=False):
    if not action_poses:
        return int(frame)
    cls = canonical_class(row.get("class", ""))
    clips = row.get("clips") or {}
    if cls == "pistol":
        if "breech_open" in clips:
            c = clips["breech_open"]
            return int(c["start"]) + int(c["count"]) - 1
        return 20
    if cls == "rifle":
        if "rearm" in clips:
            c = clips["rearm"]
            return int(c["start"]) + min(13, max(0, int(c["count"]) - 1))
        return 14
    return int(frame)


def render_manifest(manifest_path, output_path=None, title=None, frame=0, action_poses=False):
    manifest_path = Path(manifest_path).resolve()
    base_dir = manifest_path.parent
    if output_path is None:
        output_path = base_dir / ("gallery_action.jpg" if action_poses else "gallery.jpg")
    else:
        output_path = Path(output_path)

    doc = json.loads(manifest_path.read_text())
    rows = doc["weapons"]
    groups = {}
    for row in rows:
        model = inside(base_dir / row["model"], base_dir)
        f_idx = resolve_frame_for_row(row, frame=frame, action_poses=action_poses)
        surfaces = read_md3(model, base_dir=base_dir, frame=f_idx)
        groups.setdefault(row["class"], []).append((row, surfaces, f_idx))
    if not groups:
        raise ValueError("manifest contains no weapons")

    ordered_classes = sorted(
        groups.keys(),
        key=lambda c: (
            CLASS_ORDER.index(canonical_class(c)) if canonical_class(c) in CLASS_ORDER else len(CLASS_ORDER),
            c,
        ),
    )

    if not title:
        suffix = "ACTION POSES (BREECH OPEN / LEVER THROWN)" if action_poses else (
            f"FRAME {frame}" if frame else "PACKED MD3 + AUTHORED SKINS"
        )
        if doc.get("title"):
            title = f"{doc['title'].upper()} - {suffix}"
        else:
            title = f"CC0 WEAPON STUDIES - {suffix}"

    max_cols = max(len(groups[c]) for c in ordered_classes)
    num_rows = len(ordered_classes)
    tile_w, tile_h = 380, 290
    margin = 20
    head = 54
    row_head = 32
    canvas = Image.new("RGB", (margin * 2 + tile_w * max_cols, head + num_rows * (row_head + tile_h) + margin), (13, 15, 17))
    draw = ImageDraw.Draw(canvas)
    title_tile = text(draw, (0, 0), title, 2, (232, 220, 193))
    if title_tile.width > canvas.width - margin * 2:
        new_w = canvas.width - margin * 2
        title_tile = title_tile.resize(
            (new_w, max(1, int(title_tile.height * new_w / title_tile.width))), Image.Resampling.NEAREST
        )
    canvas.paste(title_tile, (margin, 14), title_tile)

    for gi, kind in enumerate(ordered_classes):
        entries = groups[kind]
        top = head + gi * (row_head + tile_h)
        kind_header = kind.upper()
        if action_poses and canonical_class(kind) == "pistol":
            kind_header += "  (BREECH OPEN F20)"
        elif action_poses and canonical_class(kind) == "rifle":
            kind_header += "  (LEVER THROWN F14)"
        label = text(draw, (0, 0), kind_header, 2, (213, 176, 112))
        canvas.paste(label, (margin, top), label)
        extents = []
        for _, surfaces, _ in entries:
            p = np.concatenate([s[0] for s in surfaces])
            x, y, _ = project(p)
            extents.append((np.ptp(x), np.ptp(y)))
        scale = min(
            334 / max(max(x for x, y in extents), 1e-8),
            210 / max(max(y for x, y in extents), 1e-8),
        )
        for ci, (row, surfaces, f_idx) in enumerate(entries):
            x = margin + ci * tile_w
            y = top + row_head
            canvas.paste(raster(surfaces, scale), (x + 10, y + 6))
            cap = row.get("capacity") or (row.get("mechanism") or {}).get("capacity")
            row_label = row.get("label", row["slot_id"])
            if cap and canonical_class(kind) == "pistol":
                row_label = f"{row_label} [{cap}rd]"
            elif action_poses and f_idx > 0:
                row_label = f"{row_label} [f{f_idx}]"
            lab = text(draw, (0, 0), row_label, 2, (224, 218, 203))
            if lab.width > tile_w - 20:
                lab = lab.resize(
                    (tile_w - 20, max(1, int(lab.height * (tile_w - 20) / lab.width))),
                    Image.Resampling.NEAREST,
                )
            canvas.paste(lab, (x + 10, y + 250), lab)
            draw.rectangle((x + 9, y + 5, x + 370, y + 242), outline=(76, 77, 74))

    output_path.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(output_path, quality=94, subsampling=0)
    return output_path


def main():
    ap = argparse.ArgumentParser(description="Render a 24-weapon MD3+TGA set contact sheet.")
    ap.add_argument("--manifest", type=Path, default=ROOT / "manifest.json", help="Path to set manifest.json")
    ap.add_argument(
        "--output",
        type=Path,
        default=None,
        help="Output JPEG path (default: <manifest_dir>/gallery.jpg or gallery_action.jpg)",
    )
    ap.add_argument("--title", type=str, default=None, help="Custom header title for the contact sheet")
    ap.add_argument("--frame", type=int, default=0, help="MD3 frame index to render (default: 0)")
    ap.add_argument(
        "--action-poses",
        action="store_true",
        help="Render pistols at breech_open (f20) and rifles at lever-thrown rearm (f14)",
    )
    args = ap.parse_args()
    out = render_manifest(args.manifest, args.output, args.title, frame=args.frame, action_poses=args.action_poses)
    print(out)


if __name__ == "__main__":
    main()
