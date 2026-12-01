#!/usr/bin/env python3
"""Sega Saturn / PSX nearest-neighbor flat-shaded MD3+TGA rasterizer & gallery generator.

Generates:
  1. `roster_rest.jpg`   - Contact sheet at frame 0 (rest), grouped by Floor 1-8 + Roamers/Specials
  2. `roster_attack.jpg` - Contact sheet at attack peak frame 20 (tell_strike)
  3. `lineup.jpg`        - Common-scale lineup strip on a shared floor line with metre scale markers
  4. `thumbs/*.jpg`      - Per-enemy rest & attack thumbnails
  5. `index.html`        - Interactive PSX/Saturn gallery with Rest/Attack toggle, filters,
                           triangle stats, and a direct link to compare against `../cc0_enemy_roster/index.html`

Usage:
    python3 prototypes/cc0_enemy_roster_psx/render_psx_roster.py \
        --dir prototypes/cc0_enemy_roster_psx
"""
from __future__ import annotations

import argparse
import html
import json
import math
import re
import sys
from pathlib import Path
from typing import Any

import numpy as np
from PIL import Image, ImageDraw, ImageFont

THIS_DIR = Path(__file__).resolve().parent
SMOOTH_DIR = THIS_DIR.parent / "cc0_enemy_roster"
for _p in (str(THIS_DIR), str(SMOOTH_DIR)):
    if _p not in sys.path:
        sys.path.insert(0, _p)

from md3_writer import read_md3  # noqa: E402
from psx_painter import BAYER_4X4  # noqa: E402

# Saturn / PSX dark fog horror palette
BG_PAGE = (14, 16, 20)
BG_CARD = (20, 23, 28)
BG_CELL = (18, 22, 27)
FOG_COL = np.array([17.0, 21.0, 26.0], dtype=np.float32)
BORDER_COL = (52, 60, 68)
ACCENT_BRASS = (218, 178, 102)
ACCENT_TEAL = (104, 192, 178)
ACCENT_BLOOD = (204, 78, 72)
TEXT_MAIN = (232, 228, 216)
TEXT_DIM = (148, 156, 166)


def _floor_sort_key(floor_label: Any) -> tuple[int, str]:
    s = str(floor_label or "Roamer").strip()
    m = re.search(r"(\d+)", s)
    if m:
        return (int(m.group(1)), s)
    low = s.lower()
    if "roam" in low:
        return (90, s)
    if "special" in low or "boss" in low:
        return (95, s)
    return (99, s)


def _canonical_floor_group(floor_label: Any) -> str:
    s = str(floor_label or "Roamer").strip()
    m = re.search(r"(\d+)", s)
    if m:
        return f"Floor {int(m.group(1))}"
    if "special" in s.lower() or "boss" in s.lower():
        return "Specials"
    return "Roamers & Specials"


def _load_texture(path: Path, cache: dict[Path, np.ndarray]) -> np.ndarray:
    rp = path.resolve()
    if rp not in cache:
        with Image.open(rp) as im:
            cache[rp] = np.asarray(im.convert("RGBA")).copy()
    return cache[rp]


def _draw_pixel_text(value: str, scale: int, colour: tuple[int, int, int]) -> Image.Image:
    font = ImageFont.load_default_imagefont()
    clean = (
        str(value)
        .replace("–", "-")
        .replace("—", "-")
        .replace("’", "'")
        .replace("“", '"')
        .replace("”", '"')
    )
    box = font.getbbox(clean)
    w = max(1, box[2] - box[0] + 2)
    h = max(1, box[3] - box[1] + 2)
    tile = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    ImageDraw.Draw(tile).text((1 - box[0], 1 - box[1]), clean, font=font, fill=colour + (255,))
    if scale > 1:
        tile = tile.resize((w * scale, h * scale), Image.Resampling.NEAREST)
    return tile


def _paste_text(canvas: Image.Image, xy: tuple[int, int], value: str, scale: int, colour: tuple[int, int, int]) -> int:
    tile = _draw_pixel_text(value, scale, colour)
    canvas.alpha_composite(tile, xy)
    return tile.width


def _camera_basis(yaw_deg: float = -34.0, pitch_deg: float = 13.0) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    yaw = math.radians(yaw_deg)
    pitch = math.radians(pitch_deg)
    cam_dir = np.array(
        [
            math.cos(pitch) * math.cos(yaw),
            math.cos(pitch) * math.sin(yaw),
            math.sin(pitch),
        ],
        dtype=np.float64,
    )
    world_up = np.array([0.0, 0.0, 1.0], dtype=np.float64)
    right = np.cross(world_up, cam_dir)
    right /= max(np.linalg.norm(right), 1e-8)
    up = np.cross(cam_dir, right)
    up /= max(np.linalg.norm(up), 1e-8)
    return right, up, cam_dir


def _project_points(points: np.ndarray, right: np.ndarray, up: np.ndarray, depth: np.ndarray) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    return points @ right, points @ up, points @ depth


def rasterize_psx_enemy(
    md3_doc: dict[str, Any],
    base_dir: Path,
    tex_cache: dict[Path, np.ndarray],
    width: int = 300,
    height: int = 270,
    scale_px_per_m: float | None = None,
    floor_y_px: float | None = None,
    yaw_deg: float = -34.0,
    pitch_deg: float = 13.0,
    bg_rgb: tuple[int, int, int] = BG_CELL,
) -> Image.Image:
    """Crisp nearest-neighbor flat-shaded Saturn/PSX rasterizer with Bayer-dithered fog backdrop."""
    # Dithered Saturn/PSX dark fog backdrop with subtle CRT scanline modulation
    grad = np.linspace(1.22, 0.68, height, dtype=np.float32)[:, None, None]
    bayer = np.tile(BAYER_4X4, (height // 4 + 1, width // 4 + 1))[:height, :width, None]
    scan = np.where((np.arange(height) % 2) == 0, 1.0, 0.94).astype(np.float32)[:, None, None]
    bg = np.array(bg_rgb, dtype=np.float32)[None, None, :] * grad * scan + bayer * 9.0
    img = np.clip(np.rint(bg / 8.0) * 8.0, 0, 255).astype(np.uint8)
    zbuf = np.full((height, width), -np.inf, dtype=np.float64)

    right, up, depth_v = _camera_basis(yaw_deg=yaw_deg, pitch_deg=pitch_deg)
    all_pts = np.concatenate([s["points_m"] for s in md3_doc["surfaces"]], axis=0)
    px, py, pz = _project_points(all_pts, right, up, depth_v)
    min_x, max_x = float(px.min()), float(px.max())
    min_y, max_y = float(py.min()), float(py.max())
    min_z, max_z = float(pz.min()), float(pz.max())
    span_x = max(max_x - min_x, 0.15)
    span_y = max(max_y - min_y, 0.15)
    span_z = max(max_z - min_z, 0.15)

    scale = min((width * 0.80) / span_x, (height * 0.80) / span_y) if scale_px_per_m is None else float(scale_px_per_m)
    cx = 0.5 * (min_x + max_x)
    if floor_y_px is not None:
        cy_screen = float(floor_y_px)
        cy_world = 0.0
    else:
        cy_screen = height * 0.52
        cy_world = 0.5 * (min_y + max_y)

    # Crisp angular diamond floor shadow at z = 0
    sh_y = int(round(cy_screen + (cy_world - 0.0) * scale)) if floor_y_px is None else int(round(floor_y_px))
    if 0 <= sh_y < height:
        rx_sh = max(14, int(span_x * scale * 0.36))
        ry_sh = max(5, int(rx_sh * 0.24))
        y_a, y_b = max(0, sh_y - ry_sh), min(height, sh_y + ry_sh + 1)
        x_a, x_b = max(0, width // 2 - rx_sh), min(width, width // 2 + rx_sh + 1)
        yy_s, xx_s = np.mgrid[y_a:y_b, x_a:x_b]
        d_diamond = np.abs(xx_s - width / 2.0) / float(rx_sh) + np.abs(yy_s - sh_y) / float(ry_sh)
        sh_mask = d_diamond < 1.0
        if sh_mask.any():
            sub = img[y_a:y_b, x_a:x_b]
            sub[sh_mask] = np.clip(sub[sh_mask].astype(np.float32) * 0.55, 0, 255).astype(np.uint8)

    # High-contrast Saturn/PSX flat-facet directional lighting (sharp facet separation!)
    key_dir = np.array([0.55, -0.56, 0.62], dtype=np.float64)
    key_dir /= np.linalg.norm(key_dir)
    rim_dir = np.array([-0.58, 0.64, 0.50], dtype=np.float64)
    rim_dir /= np.linalg.norm(rim_dir)
    key_col = np.array([1.26, 1.12, 0.94], dtype=np.float32)
    rim_col = np.array([0.44, 0.72, 0.80], dtype=np.float32)
    amb_col = np.array([0.28, 0.29, 0.34], dtype=np.float32)

    for surf in md3_doc["surfaces"]:
        pts = surf["points_m"].astype(np.float64)
        tris = surf["tris"]
        uv = surf["uv"]
        tex_path = (base_dir / surf["shader"]).resolve()
        tex = _load_texture(tex_path, tex_cache)
        th, tw = tex.shape[0], tex.shape[1]

        sx, sy, sz = _project_points(pts, right, up, depth_v)
        sx = (sx - cx) * scale + width * 0.5
        sy = cy_screen - (sy - cy_world) * scale

        for tri in tris:
            a, b, c = int(tri[0]), int(tri[1]), int(tri[2])
            xa, xb, xc = sx[a], sx[b], sx[c]
            ya, yb, yc = sy[a], sy[b], sy[c]
            x0 = max(0, int(math.floor(min(xa, xb, xc))))
            x1 = min(width - 1, int(math.ceil(max(xa, xb, xc))))
            y0 = max(0, int(math.floor(min(ya, yb, yc))))
            y1 = min(height - 1, int(math.ceil(max(ya, yb, yc))))
            if x0 > x1 or y0 > y1:
                continue
            den = (yb - yc) * (xa - xc) + (xc - xb) * (ya - yc)
            if abs(den) < 1e-7:
                continue

            yy, xx = np.mgrid[y0 : y1 + 1, x0 : x1 + 1]
            pxc = xx + 0.5
            pyc = yy + 0.5
            wa = ((yb - yc) * (pxc - xc) + (xc - xb) * (pyc - yc)) / den
            wb = ((yc - ya) * (pxc - xc) + (xa - xc) * (pyc - yc)) / den
            wc = 1.0 - wa - wb
            depth = wa * sz[a] + wb * sz[b] + wc * sz[c]
            zslice = zbuf[y0 : y1 + 1, x0 : x1 + 1]
            mask = (wa >= -1e-5) & (wb >= -1e-5) & (wc >= -1e-5) & (depth > zslice)
            if not mask.any():
                continue

            # Pure flat-facet face normal (MD3 tris are CW -> flip cross for outward normal)
            fn = np.cross(pts[c] - pts[a], pts[b] - pts[a])
            fn_len = np.linalg.norm(fn)
            if fn_len > 1e-8:
                n = fn / fn_len
                ndotk = max(0.0, float(np.dot(n, key_dir)))
                if ndotk == 0.0:
                    ndotk = 0.20 * abs(float(np.dot(n, key_dir)))
                ndotr = max(0.0, float(np.dot(n, rim_dir)))
                light_rgb = amb_col + key_col * (0.82 * ndotk) + rim_col * (0.52 * ndotr)
            else:
                light_rgb = np.array([0.80, 0.80, 0.80], dtype=np.float32)

            # Nearest-neighbor texel lookup (crisp PSX pixels!)
            tu = wa * uv[a, 0] + wb * uv[b, 0] + wc * uv[c, 0]
            tv = wa * uv[a, 1] + wb * uv[b, 1] + wc * uv[c, 1]
            tx = np.floor((tu % 1.0) * tw).astype(np.int32)
            ty = np.floor((tv % 1.0) * th).astype(np.int32)
            texels = tex[ty, tx]
            mask &= texels[..., 3] >= 128
            if not mask.any():
                continue

            # Subtle Saturn/PSX depth fog (far facets fade slightly into dark mist)
            fog_t = np.clip((max_z - depth) / (span_z * 3.6), 0.0, 0.24).astype(np.float32)[..., None]
            lit = texels[..., :3].astype(np.float32) * light_rgb[None, None, :]
            fogged = lit * (1.0 - fog_t) + FOG_COL[None, None, :] * fog_t
            rgb = np.clip(fogged, 0, 255).astype(np.uint8)

            sub_img = img[y0 : y1 + 1, x0 : x1 + 1]
            sub_img[mask] = rgb[mask]
            zslice[mask] = depth[mask]

    return Image.fromarray(img, mode="RGB")


def load_roster_entries(base_dir: Path, manifest_path: Path | None = None) -> list[dict[str, Any]]:
    entries: list[dict[str, Any]] = []
    if manifest_path and manifest_path.is_file():
        doc = json.loads(manifest_path.read_text(encoding="utf-8"))
        entries = list(doc.get("enemies") or [])
    else:
        meta_dir = base_dir / "meta"
        if meta_dir.is_dir():
            for mp in sorted(meta_dir.glob("*.json")):
                entries.append(json.loads(mp.read_text(encoding="utf-8")))

    roster_file = base_dir / "roster.json"
    if not roster_file.is_file():
        roster_file = SMOOTH_DIR / "roster.json"
    order_map: dict[str, int] = {}
    if roster_file.is_file():
        rdoc = json.loads(roster_file.read_text(encoding="utf-8"))
        rlist = rdoc.get("enemies") or []
        by_id = {str(r["id"]): (i, r) for i, r in enumerate(rlist) if "id" in r}
        for e in entries:
            eid = str(e.get("id", ""))
            if eid in by_id:
                idx, r = by_id[eid]
                order_map[eid] = idx
                for k in ("name", "floor", "weak_point", "tell_pose", "strike_pose", "combat_behavior", "silhouette_notes"):
                    if not e.get(k) and r.get(k):
                        e[k] = r[k]
                if not (e.get("source") or {}).get("title") and r.get("source"):
                    e["source"] = r["source"]

    entries.sort(key=lambda e: (_floor_sort_key(e.get("floor")), order_map.get(str(e.get("id")), 9999), str(e.get("id"))))
    return entries


def render_contact_sheet(
    entries: list[dict[str, Any]],
    base_dir: Path,
    tex_cache: dict[Path, np.ndarray],
    frame_idx: int,
    title: str,
    subtitle: str,
    out_path: Path,
    thumbs_dir: Path | None = None,
    thumb_suffix: str = "rest",
) -> None:
    cols = min(4, max(1, len(entries)))
    cell_w, cell_h = 320, 315
    img_w, img_h = 304, 240
    pad_x, pad_y = 16, 14
    header_h = 84
    group_hdr_h = 34

    groups: list[tuple[str, list[dict[str, Any]]]] = []
    cur_g = None
    for e in entries:
        g = _canonical_floor_group(e.get("floor"))
        if g != cur_g:
            groups.append((g, [e]))
            cur_g = g
        else:
            groups[-1][1].append(e)

    total_h = header_h + pad_y
    for _, items in groups:
        rows = (len(items) + cols - 1) // cols
        total_h += group_hdr_h + rows * (cell_h + pad_y)
    total_w = pad_x + cols * (cell_w + pad_x)

    canvas = Image.new("RGBA", (total_w, total_h), BG_PAGE + (255,))
    draw = ImageDraw.Draw(canvas)

    _paste_text(canvas, (pad_x, 16), title, 3, ACCENT_BRASS)
    _paste_text(canvas, (pad_x, 54), subtitle, 1, TEXT_DIM)
    draw.line([(pad_x, header_h - 6), (total_w - pad_x, header_h - 6)], fill=BORDER_COL, width=2)

    if thumbs_dir:
        thumbs_dir.mkdir(parents=True, exist_ok=True)

    y_cur = header_h + 6
    for gname, items in groups:
        draw.rectangle([pad_x, y_cur, total_w - pad_x, y_cur + group_hdr_h - 6], fill=(24, 29, 36, 255), outline=BORDER_COL)
        _paste_text(canvas, (pad_x + 10, y_cur + 6), f"{gname.upper()}  ({len(items)} PSX ENEMIES)", 2, ACCENT_TEAL)
        y_cur += group_hdr_h

        for idx, e in enumerate(items):
            r = idx // cols
            c = idx % cols
            x0 = pad_x + c * (cell_w + pad_x)
            y0 = y_cur + r * (cell_h + pad_y)
            draw.rectangle([x0, y0, x0 + cell_w, y0 + cell_h], fill=BG_CARD + (255,), outline=BORDER_COL, width=1)

            md3_path = base_dir / e["model"]
            doc = read_md3(md3_path, frame=frame_idx)
            ren = rasterize_psx_enemy(doc, base_dir, tex_cache, width=img_w, height=img_h)
            canvas.paste(ren.convert("RGBA"), (x0 + 8, y0 + 8))

            if thumbs_dir:
                ren.save(thumbs_dir / f"{e['id']}_{thumb_suffix}.jpg", quality=92)

            path_tag = "PSX-3D" if e.get("build_path") == "cc0_3d" else "SATURN"
            tag_col = ACCENT_TEAL if path_tag == "PSX-3D" else ACCENT_BRASS
            draw.rectangle([x0 + 12, y0 + 12, x0 + 70, y0 + 28], fill=(10, 12, 16, 225), outline=tag_col)
            _paste_text(canvas, (x0 + 17, y0 + 15), path_tag, 1, tag_col)

            name_s = str(e.get("name", e["id"]))[:28]
            _paste_text(canvas, (x0 + 10, y0 + img_h + 14), name_s, 1, TEXT_MAIN)
            h_m = float((e.get("validation") or {}).get("height_m", e.get("target_height_m", 1.75)))
            tris = int(e.get("triangles", 0))
            tex_s = int(e.get("tex_size", 256))
            _paste_text(canvas, (x0 + 10, y0 + img_h + 32), f"{h_m:.2f}m | {tris} tris | {tex_s}px RGB555", 1, ACCENT_BRASS)
            src = e.get("source") or {}
            src_label = f"CC0: {str(src.get('title') or e['id'])[:34]}"
            _paste_text(canvas, (x0 + 10, y0 + img_h + 48), src_label, 1, TEXT_DIM)

        rows = (len(items) + cols - 1) // cols
        y_cur += rows * (cell_h + pad_y)

    canvas.convert("RGB").save(out_path, quality=92)
    print(f"[render_psx_roster] Saved {out_path} ({total_w}x{total_h})")


def render_lineup(
    entries: list[dict[str, Any]],
    base_dir: Path,
    tex_cache: dict[Path, np.ndarray],
    out_path: Path,
) -> None:
    per_row = min(9, max(1, len(entries)))
    rows = (len(entries) + per_row - 1) // per_row
    slot_w = 220
    row_h = 340
    scale_px_per_m = 105.0
    floor_rel_y = 265
    pad = 24
    header_h = 74
    total_w = max(940, pad * 2 + per_row * slot_w)
    total_h = header_h + rows * row_h + pad

    canvas = Image.new("RGBA", (total_w, total_h), BG_PAGE + (255,))
    draw = ImageDraw.Draw(canvas)
    _paste_text(canvas, (pad, 14), "VESPER OSSUARY — SATURN / PSX COMMON-SCALE LINEUP (1m GRID)", 2, ACCENT_BRASS)
    _paste_text(canvas, (pad, 44), f"{len(entries)} angular low-poly MD3 enemies | flat-faceted normals | RGB555 Bayer textures", 1, TEXT_DIM)

    for row in range(rows):
        y_top = header_h + row * row_h
        fy = y_top + floor_rel_y
        draw.rectangle([pad, y_top + 6, total_w - pad, y_top + row_h - 10], fill=BG_CELL + (255,), outline=BORDER_COL)
        for m in (0.0, 0.5, 1.0, 1.5, 2.0):
            gy = int(round(fy - m * scale_px_per_m))
            if y_top + 10 <= gy <= fy + 2:
                col = ACCENT_BRASS if m == 0.0 else (46, 54, 64)
                draw.line([(pad + 6, gy), (total_w - pad - 6, gy)], fill=col, width=2 if m == 0.0 else 1)
                _paste_text(canvas, (pad + 10, gy - 12), f"{m:.1f}m", 1, ACCENT_BRASS if m == 0.0 else TEXT_DIM)

        row_items = entries[row * per_row : (row + 1) * per_row]
        for ci, e in enumerate(row_items):
            x0 = pad + ci * slot_w
            doc = read_md3(base_dir / e["model"], frame=0)
            ren = rasterize_psx_enemy(
                doc,
                base_dir,
                tex_cache,
                width=slot_w - 8,
                height=floor_rel_y + 12,
                scale_px_per_m=scale_px_per_m,
                floor_y_px=float(floor_rel_y - 6),
                yaw_deg=-26.0,
                pitch_deg=8.0,
                bg_rgb=BG_CELL,
            )
            arr = np.asarray(ren)
            bg_ref = arr[0, 0].astype(np.int16)
            diff = np.abs(arr.astype(np.int16) - bg_ref[None, None, :]).sum(axis=2)
            alpha = np.where(diff > 14, 255, 0).astype(np.uint8)
            rgba = np.dstack([arr, alpha])
            canvas.alpha_composite(Image.fromarray(rgba, mode="RGBA"), (x0 + 4, y_top + 6))

            h_m = float((e.get("validation") or {}).get("height_m", e.get("target_height_m", 1.75)))
            _paste_text(canvas, (x0 + 10, fy + 10), str(e.get("name", e["id"]))[:22], 1, TEXT_MAIN)
            _paste_text(canvas, (x0 + 10, fy + 26), f"{e.get('floor', '')} | {h_m:.2f}m | {e.get('triangles', 0)}t", 1, ACCENT_TEAL)

    canvas.convert("RGB").save(out_path, quality=92)
    print(f"[render_psx_roster] Saved {out_path} ({total_w}x{total_h})")


def write_index_html(entries: list[dict[str, Any]], out_path: Path) -> None:
    floors = sorted({_canonical_floor_group(e.get("floor")) for e in entries}, key=_floor_sort_key)
    total_tris = sum(int(e.get("triangles", 0)) for e in entries)
    avg_tris = total_tris // max(1, len(entries))
    cards_html = []
    for e in entries:
        eid = html.escape(str(e["id"]))
        name = html.escape(str(e.get("name", eid)))
        floor_grp = html.escape(_canonical_floor_group(e.get("floor")))
        floor_raw = html.escape(str(e.get("floor", "Roamer")))
        path_kind = str(e.get("build_path", "sculpt_from_2d"))
        badge = "PSX-3D" if path_kind == "cc0_3d" else "SATURN ANGULAR"
        badge_cls = "badge-3d" if path_kind == "cc0_3d" else "badge-2d"
        h_m = float((e.get("validation") or {}).get("height_m", e.get("target_height_m", 1.75)))
        tris = int(e.get("triangles", 0))
        tex_s = int(e.get("tex_size", 256))
        weak = html.escape(str(e.get("weak_point") or "Head / core weakpoint"))
        tell = html.escape(str(e.get("tell_pose") or "Wind-up telegraph (f13-18)"))
        strike = html.escape(str(e.get("strike_pose") or "Attack peak (f20)"))
        behavior = html.escape(str(e.get("combat_behavior") or ""))
        src = e.get("source") or {}
        src_title = html.escape(str(src.get("title") or eid))
        src_author = html.escape(str(src.get("author") or "CC0 Author"))
        src_url = html.escape(str(src.get("url") or "#"))
        cards_html.append(
            f"""
            <article class="card" data-floor="{floor_grp}" data-path="{html.escape(path_kind)}">
              <div class="thumb-wrap">
                <img class="thumb" src="thumbs/{eid}_rest.jpg" data-rest="thumbs/{eid}_rest.jpg" data-attack="thumbs/{eid}_attack.jpg" alt="{name}" loading="lazy">
                <span class="badge {badge_cls}">{badge}</span>
                <span class="floor-pill">{floor_raw}</span>
              </div>
              <div class="card-body">
                <h3>{name}</h3>
                <div class="stats">{h_m:.2f}m &middot; {tris:,} tris &middot; {tex_s}px RGB555 &middot; Flat Facets</div>
                <p class="note"><strong>Weakpoint:</strong> {weak}</p>
                <p class="note"><strong>Tell &rarr; Strike:</strong> {tell} &rarr; {strike}</p>
                {f'<p class="note">{behavior}</p>' if behavior else ''}
                <div class="src">CC0 Source: <a href="{src_url}" target="_blank" rel="noopener">{src_title}</a> ({src_author})</div>
              </div>
            </article>
            """
        )

    floor_opts = "".join(f'<option value="{html.escape(f)}">{html.escape(f)}</option>' for f in floors)
    page = f"""<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Vesper Ossuary — Sega Saturn / PSX Angular Enemy Roster ({len(entries)} MD3s)</title>
<style>
  :root {{
    --bg:#0e1014; --card:#14171c; --border:#343c44; --brass:#dab266; --teal:#68c0b2; --blood:#cc4e48; --text:#e8e4d8; --dim:#949ca6;
  }}
  * {{ box-sizing:border-box; }}
  body {{ margin:0; font-family:ui-monospace,SFMono-Regular,Menlo,Consolas,monospace; background:var(--bg); color:var(--text); }}
  header {{ padding:20px 28px; border-bottom:1px solid var(--border); background:#111419; display:flex; flex-wrap:wrap; gap:16px; align-items:center; justify-content:space-between; }}
  h1 {{ margin:0; font-size:1.3rem; color:var(--brass); letter-spacing:0.05em; }}
  .sub {{ color:var(--dim); font-size:0.84rem; margin-top:4px; }}
  .controls {{ display:flex; flex-wrap:wrap; gap:10px; align-items:center; }}
  button, select, a.btn {{ background:#1b2028; color:var(--text); border:1px solid var(--border); padding:8px 13px; border-radius:4px; cursor:pointer; font-family:inherit; font-size:0.84rem; text-decoration:none; }}
  button.active {{ border-color:var(--brass); color:var(--brass); background:#252119; }}
  a.btn-compare {{ border-color:var(--teal); color:var(--teal); }}
  a.btn-compare:hover {{ background:#162426; }}
  .sheets {{ padding:14px 28px; display:flex; flex-wrap:wrap; gap:12px; border-bottom:1px solid var(--border); background:#101318; }}
  .sheets a {{ color:var(--teal); text-decoration:none; font-size:0.86rem; border:1px solid var(--border); padding:6px 12px; border-radius:4px; }}
  .sheets a:hover {{ border-color:var(--brass); color:var(--brass); }}
  main {{ padding:22px 28px; display:grid; grid-template-columns:repeat(auto-fill,minmax(300px,1fr)); gap:18px; }}
  .card {{ background:var(--card); border:1px solid var(--border); border-radius:4px; overflow:hidden; display:flex; flex-direction:column; }}
  .thumb-wrap {{ position:relative; background:#0b0d10; }}
  .thumb {{ width:100%; height:240px; object-fit:cover; display:block; image-rendering:pixelated; }}
  .badge {{ position:absolute; top:8px; left:8px; font-size:0.70rem; font-weight:700; padding:3px 7px; border-radius:2px; background:rgba(10,12,16,0.9); border:1px solid; }}
  .badge-3d {{ color:var(--teal); border-color:var(--teal); }}
  .badge-2d {{ color:var(--brass); border-color:var(--brass); }}
  .floor-pill {{ position:absolute; top:8px; right:8px; font-size:0.70rem; padding:3px 7px; border-radius:2px; background:rgba(10,12,16,0.9); color:var(--text); border:1px solid var(--border); }}
  .card-body {{ padding:12px 14px 14px; display:flex; flex-direction:column; gap:6px; flex:1; }}
  .card-body h3 {{ margin:0; font-size:1.0rem; color:var(--text); }}
  .stats {{ font-size:0.78rem; color:var(--brass); }}
  .note {{ margin:0; font-size:0.78rem; color:#c8c4b8; line-height:1.38; }}
  .src {{ margin-top:auto; padding-top:8px; border-top:1px solid #262c34; font-size:0.74rem; color:var(--dim); }}
  .src a {{ color:var(--teal); text-decoration:none; }}
</style>
</head>
<body>
<header>
  <div>
    <h1>VESPER OSSUARY &mdash; SEGA SATURN / PSX ANGULAR ENEMY ROSTER</h1>
    <div class="sub">{len(entries)} angular low-poly MD3 enemies &middot; avg {avg_tris} tris &middot; flat-faceted normals &middot; RGB555 Bayer TGA &middot; zero spheres/cylinders</div>
  </div>
  <div class="controls">
    <button id="btnRest" class="active" onclick="setPose('rest')">Rest Pose (f0)</button>
    <button id="btnAttack" onclick="setPose('attack')">Attack Peak (f20)</button>
    <select id="floorFilter" onchange="applyFilters()"><option value="ALL">All Floors</option>{floor_opts}</select>
    <select id="pathFilter" onchange="applyFilters()"><option value="ALL">All Paths</option><option value="cc0_3d">PSX Angularized 3D</option><option value="sculpt_from_2d">Saturn Angular Sculpt</option></select>
    <a class="btn btn-compare" href="../cc0_enemy_roster/index.html">Compare vs Smooth Roster &rarr;</a>
  </div>
</header>
<div class="sheets">
  <a href="roster_rest.jpg" target="_blank">Contact Sheet: Rest (f0)</a>
  <a href="roster_attack.jpg" target="_blank">Contact Sheet: Attack Peak (f20)</a>
  <a href="lineup.jpg" target="_blank">Common-Scale Lineup (1m Grid)</a>
  <a href="manifest.json" target="_blank">manifest.json</a>
</div>
<main id="grid">
{''.join(cards_html)}
</main>
<script>
function setPose(mode) {{
  document.getElementById('btnRest').classList.toggle('active', mode === 'rest');
  document.getElementById('btnAttack').classList.toggle('active', mode === 'attack');
  document.querySelectorAll('img.thumb').forEach(img => {{
    img.src = mode === 'attack' ? img.dataset.attack : img.dataset.rest;
  }});
}}
function applyFilters() {{
  const fl = document.getElementById('floorFilter').value;
  const pt = document.getElementById('pathFilter').value;
  document.querySelectorAll('.card').forEach(c => {{
    const okF = (fl === 'ALL' || c.dataset.floor === fl);
    const okP = (pt === 'ALL' || c.dataset.path === pt);
    c.style.display = (okF && okP) ? '' : 'none';
  }});
}}
</script>
</body>
</html>
"""
    out_path.write_text(page, encoding="utf-8")
    print(f"[render_psx_roster] Saved {out_path}")


def main() -> None:
    ap = argparse.ArgumentParser(description="Render Sega Saturn / PSX angular MD3 roster sheets & gallery")
    ap.add_argument("--dir", type=str, default=str(THIS_DIR), help="PSX roster root directory")
    ap.add_argument("--manifest", type=str, default="", help="Optional manifest.json path")
    args = ap.parse_args()

    base_dir = Path(args.dir).resolve()
    manifest_path = Path(args.manifest).resolve() if args.manifest else (base_dir / "manifest.json")
    entries = load_roster_entries(base_dir, manifest_path if manifest_path.is_file() else None)
    if not entries:
        raise SystemExit(f"No built PSX enemy metadata found under {base_dir}")

    tex_cache: dict[Path, np.ndarray] = {}
    thumbs_dir = base_dir / "thumbs"

    render_contact_sheet(
        entries,
        base_dir,
        tex_cache,
        frame_idx=0,
        title="VESPER OSSUARY — SATURN / PSX ROSTER (REST POSE, F0)",
        subtitle=f"{len(entries)} angular low-poly MD3 enemies | flat-faceted normals | RGB555 Bayer TGA",
        out_path=base_dir / "roster_rest.jpg",
        thumbs_dir=thumbs_dir,
        thumb_suffix="rest",
    )
    render_contact_sheet(
        entries,
        base_dir,
        tex_cache,
        frame_idx=20,
        title="VESPER OSSUARY — SATURN / PSX ROSTER (ATTACK PEAK, F20)",
        subtitle=f"{len(entries)} angular low-poly MD3 enemies | tell_strike peak frame 20",
        out_path=base_dir / "roster_attack.jpg",
        thumbs_dir=thumbs_dir,
        thumb_suffix="attack",
    )
    render_lineup(entries, base_dir, tex_cache, out_path=base_dir / "lineup.jpg")
    write_index_html(entries, out_path=base_dir / "index.html")


if __name__ == "__main__":
    main()
