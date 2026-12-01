#!/usr/bin/env python3
"""Pure Python (NumPy + Pillow) software MD3+TGA rasterizer & gallery generator for CC0 enemies.

Generates:
  1. `roster_rest.jpg`   - Contact sheet at frame 0 (rest), grouped by Floor 1-8 + Roamers/Specials
  2. `roster_attack.jpg` - Contact sheet at attack peak frame 20 (tell_strike), same grouping
  3. `lineup.jpg`        - Common-scale lineup strip on a shared floor line with metre scale markers
  4. `index.html`        - Self-contained interactive HTML gallery with rest/attack toggle, filters,
                           floor casting, combat notes, and full CC0 source attribution

Usage:
    python3 prototypes/cc0_enemy_roster/render_roster.py \
        --dir prototypes/cc0_enemy_roster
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
if str(THIS_DIR) not in sys.path:
    sys.path.insert(0, str(THIS_DIR))

from md3_writer import read_md3  # noqa: E402

# Palette (Vesper Ossuary dark gothic infirmary)
BG_PAGE = (18, 20, 23)
BG_CARD = (26, 29, 34)
BG_CELL = (22, 25, 30)
BORDER_COL = (56, 62, 70)
ACCENT_BRASS = (214, 178, 108)
ACCENT_TEAL = (114, 184, 170)
ACCENT_BLOOD = (196, 84, 78)
TEXT_MAIN = (232, 228, 218)
TEXT_DIM = (158, 162, 168)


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


def _camera_basis(yaw_deg: float = -34.0, pitch_deg: float = 14.0) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    """Return (right, up, depth_toward_cam) orthonormal basis for +X fwd, +Y left, +Z up."""
    # Look from front-right (+X, -Y, +Z) toward origin so enemy faces front-left nicely
    yaw = math.radians(yaw_deg)
    pitch = math.radians(pitch_deg)
    # Camera forward direction (from origin toward camera)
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


def rasterize_enemy(
    md3_doc: dict[str, Any],
    base_dir: Path,
    tex_cache: dict[Path, np.ndarray],
    width: int = 300,
    height: int = 270,
    scale_px_per_m: float | None = None,
    floor_y_px: float | None = None,
    yaw_deg: float = -34.0,
    pitch_deg: float = 12.0,
    bg_rgb: tuple[int, int, int] = BG_CELL,
) -> Image.Image:
    """Rasterize an MD3 enemy into an RGB Pillow image with candlelight key + cool rim lighting."""
    img = np.empty((height, width, 3), dtype=np.uint8)
    # Subtle vertical gradient backdrop
    grad = np.linspace(1.12, 0.80, height, dtype=np.float32)[:, None, None]
    img[:] = np.clip(np.array(bg_rgb, dtype=np.float32)[None, None, :] * grad, 0, 255).astype(np.uint8)
    zbuf = np.full((height, width), -np.inf, dtype=np.float64)

    right, up, depth_v = _camera_basis(yaw_deg=yaw_deg, pitch_deg=pitch_deg)
    all_pts = np.concatenate([s["points_m"] for s in md3_doc["surfaces"]], axis=0)
    px, py, _ = _project_points(all_pts, right, up, depth_v)
    min_x, max_x = float(px.min()), float(px.max())
    min_y, max_y = float(py.min()), float(py.max())
    span_x = max(max_x - min_x, 0.15)
    span_y = max(max_y - min_y, 0.15)

    if scale_px_per_m is None:
        scale = min((width * 0.80) / span_x, (height * 0.80) / span_y)
    else:
        scale = float(scale_px_per_m)

    cx = 0.5 * (min_x + max_x)
    if floor_y_px is not None:
        # Align z = 0 floor line at floor_y_px
        origin_py = float(np.dot(np.array([0.0, 0.0, 0.0]), up))
        cy_screen = float(floor_y_px)
        cy_world = origin_py
    else:
        cy_screen = height * 0.52
        cy_world = 0.5 * (min_y + max_y)

    # Soft floor shadow ellipse at z = 0
    sh_y = int(round(cy_screen + (cy_world - 0.0) * scale)) if floor_y_px is None else int(round(floor_y_px))
    if 0 <= sh_y < height:
        rx_sh = max(14, int(span_x * scale * 0.36))
        ry_sh = max(5, int(rx_sh * 0.24))
        yy_s, xx_s = np.mgrid[max(0, sh_y - ry_sh) : min(height, sh_y + ry_sh + 1), max(0, width // 2 - rx_sh) : min(width, width // 2 + rx_sh + 1)]
        d2 = ((xx_s - width / 2.0) / float(rx_sh)) ** 2 + ((yy_s - sh_y) / float(ry_sh)) ** 2
        sh_mask = d2 < 1.0
        if sh_mask.any():
            atten = 1.0 - 0.45 * (1.0 - d2[sh_mask])
            sub = img[max(0, sh_y - ry_sh) : min(height, sh_y + ry_sh + 1), max(0, width // 2 - rx_sh) : min(width, width // 2 + rx_sh + 1)]
            sub[sh_mask] = np.clip(sub[sh_mask].astype(np.float32) * atten[:, None], 0, 255).astype(np.uint8)

    # Warm candlelight key + cool abyssal rim
    key_dir = np.array([0.52, -0.58, 0.63], dtype=np.float64)
    key_dir /= np.linalg.norm(key_dir)
    rim_dir = np.array([-0.55, 0.65, 0.52], dtype=np.float64)
    rim_dir /= np.linalg.norm(rim_dir)
    key_col = np.array([1.08, 0.98, 0.86], dtype=np.float32)
    rim_col = np.array([0.30, 0.46, 0.52], dtype=np.float32)
    amb_col = np.array([0.34, 0.35, 0.38], dtype=np.float32)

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

            # Face normal (MD3 tris are CW, so flip cross for outward normal)
            fn = np.cross(pts[c] - pts[a], pts[b] - pts[a])
            fn_len = np.linalg.norm(fn)
            if fn_len > 1e-8:
                n = fn / fn_len
                # Two-sided safety so thin sheets/aprons stay well-lit
                ndotk = max(0.0, float(np.dot(n, key_dir)))
                if ndotk == 0.0:
                    ndotk = 0.35 * abs(float(np.dot(n, key_dir)))
                ndotr = max(0.0, float(np.dot(n, rim_dir)))
                light_rgb = amb_col + key_col * (0.72 * ndotk) + rim_col * (0.48 * ndotr)
            else:
                light_rgb = np.array([0.85, 0.85, 0.85], dtype=np.float32)

            tu = wa * uv[a, 0] + wb * uv[b, 0] + wc * uv[c, 0]
            tv = wa * uv[a, 1] + wb * uv[b, 1] + wc * uv[c, 1]
            tx = np.floor((tu % 1.0) * tw).astype(np.int32)
            ty = np.floor((tv % 1.0) * th).astype(np.int32)
            texels = tex[ty, tx]
            mask &= texels[..., 3] >= 128
            if not mask.any():
                continue

            rgb = np.clip(texels[..., :3].astype(np.float32) * light_rgb[None, None, :], 0, 255).astype(np.uint8)
            sub_img = img[y0 : y1 + 1, x0 : x1 + 1]
            sub_img[mask] = rgb[mask]
            zslice[mask] = depth[mask]

    return Image.fromarray(img, mode="RGB")


def load_roster_entries(base_dir: Path, manifest_path: Path | None = None) -> list[dict[str, Any]]:
    """Load enemy metadata from manifest.json or meta/*.json, enriched with roster.json if present."""
    entries: list[dict[str, Any]] = []
    if manifest_path and manifest_path.is_file():
        doc = json.loads(manifest_path.read_text(encoding="utf-8"))
        entries = list(doc.get("enemies") or [])
    else:
        meta_dir = base_dir / "meta"
        if meta_dir.is_dir():
            for mp in sorted(meta_dir.glob("*.json")):
                entries.append(json.loads(mp.read_text(encoding="utf-8")))

    # Optional enrichment / canonical order from roster.json
    roster_file = base_dir / "roster.json"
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
    out_path: Path,
    frame_idx: int,
    title: str,
    thumbs_dir: Path | None = None,
    thumb_suffix: str = "rest",
) -> None:
    """Render grouped contact sheet (Floor 1-8 + Roamers/Specials) at frame_idx."""
    groups: dict[str, list[dict[str, Any]]] = {}
    for e in entries:
        g = _canonical_floor_group(e.get("floor"))
        groups.setdefault(g, []).append(e)
    ordered_groups = sorted(groups.keys(), key=_floor_sort_key)

    cols = 6
    cell_w, cell_h = 280, 260
    pad_x, pad_y = 14, 14
    margin = 26
    header_h = 68
    group_hdr_h = 34

    total_h = margin + header_h
    for g in ordered_groups:
        rows_g = math.ceil(len(groups[g]) / float(cols))
        total_h += group_hdr_h + rows_g * (cell_h + pad_y) + 12
    total_h += margin
    total_w = margin * 2 + cols * cell_w + (cols - 1) * pad_x

    sheet = Image.new("RGBA", (total_w, total_h), BG_PAGE + (255,))
    draw = ImageDraw.Draw(sheet)

    _paste_text(sheet, (margin, 16), title.upper(), 3, ACCENT_BRASS)
    subtitle = f"{len(entries)} ENEMIES  |  FRAME {frame_idx}  |  MD3 v15 (32u=1m, +X FWD, +Z UP)  |  ALL CC0"
    _paste_text(sheet, (margin, 48), subtitle, 1, TEXT_DIM)
    draw.line([(margin, header_h + 4), (total_w - margin, header_h + 4)], fill=BORDER_COL, width=2)

    if thumbs_dir is not None:
        thumbs_dir.mkdir(parents=True, exist_ok=True)

    y = margin + header_h
    for g in ordered_groups:
        items = groups[g]
        draw.rectangle([margin, y, total_w - margin, y + group_hdr_h - 6], fill=(32, 36, 43, 255))
        _paste_text(sheet, (margin + 10, y + 6), f"{g.upper()} ({len(items)})", 2, ACCENT_TEAL)
        y += group_hdr_h

        for idx, e in enumerate(items):
            r = idx // cols
            c = idx % cols
            x0 = margin + c * (cell_w + pad_x)
            y0 = y + r * (cell_h + pad_y)

            draw.rectangle([x0, y0, x0 + cell_w, y0 + cell_h], fill=BG_CARD + (255,), outline=BORDER_COL, width=1)
            md3_path = (base_dir / e["model"]).resolve()
            md3_doc = read_md3(md3_path, frame=frame_idx)
            render_img = rasterize_enemy(md3_doc, base_dir, tex_cache, width=cell_w - 8, height=cell_h - 66)
            sheet.paste(render_img.convert("RGBA"), (x0 + 4, y0 + 4))

            if thumbs_dir is not None:
                render_img.save(thumbs_dir / f"{e['id']}_{thumb_suffix}.png")

            # Info footer
            fy = y0 + cell_h - 58
            draw.line([(x0 + 4, fy - 2), (x0 + cell_w - 4, fy - 2)], fill=BORDER_COL, width=1)
            name = str(e.get("name", e["id"]))[:28]
            _paste_text(sheet, (x0 + 8, fy + 2), name, 1, TEXT_MAIN)

            h_m = (e.get("validation") or {}).get("height_m") or e.get("target_height_m", 0.0)
            tris = e.get("triangles", 0)
            p_tag = "3D" if e.get("build_path") == "cc0_3d" else "2D-SCULPT"
            stats = f"{h_m:.2f}m | {tris} tris | {p_tag}"
            _paste_text(sheet, (x0 + 8, fy + 18), stats, 1, ACCENT_BRASS)

            src = e.get("source") or {}
            src_lbl = src.get("author") or src.get("title") or src.get("source_id") or "CC0"
            _paste_text(sheet, (x0 + 8, fy + 34), f"CC0: {str(src_lbl)[:30]}", 1, TEXT_DIM)

        rows_g = math.ceil(len(items) / float(cols))
        y += rows_g * (cell_h + pad_y) + 12

    sheet.convert("RGB").save(out_path, quality=92)
    print(f"[render_roster] Wrote {out_path}")


def render_lineup(
    entries: list[dict[str, Any]],
    base_dir: Path,
    tex_cache: dict[Path, np.ndarray],
    out_path: Path,
) -> None:
    """Render common-scale lineup strip on shared floor lines with metre scale markers."""
    per_row = min(12, max(1, len(entries)))
    n_rows = math.ceil(len(entries) / float(per_row))
    px_per_m = 115.0  # 2.5m enemy = 287 px tall
    slot_w = 185
    row_h = 350
    floor_offset_from_row_top = 300
    margin_l = 76
    margin_r = 28
    margin_t = 74
    margin_b = 26

    total_w = max(1080, margin_l + per_row * slot_w + margin_r)
    total_h = margin_t + n_rows * row_h + margin_b

    canvas = Image.new("RGBA", (total_w, total_h), BG_PAGE + (255,))
    draw = ImageDraw.Draw(canvas)

    _paste_text(canvas, (24, 16), "VESPER OSSUARY - COMMON-SCALE ENEMY LINEUP (METRES)", 2, ACCENT_BRASS)
    _paste_text(canvas, (24, 48), f"{len(entries)} ENEMIES AT TRUE RELATIVE SCALE  |  SHARED FLOOR z=0.0m  |  FRAME 0 (REST)", 1, TEXT_DIM)

    for r in range(n_rows):
        row_items = entries[r * per_row : (r + 1) * per_row]
        ry0 = margin_t + r * row_h
        floor_y = ry0 + floor_offset_from_row_top

        # Draw metre scale gridlines (0.0m .. 2.5m)
        for m_step in (0.0, 0.5, 1.0, 1.5, 2.0, 2.5):
            gy = int(round(floor_y - m_step * px_per_m))
            col = ACCENT_BRASS if m_step == 0.0 else (46, 52, 60)
            w_line = 2 if m_step == 0.0 else 1
            draw.line([(margin_l - 8, gy), (total_w - margin_r, gy)], fill=col, width=w_line)
            _paste_text(canvas, (14, gy - 6), f"{m_step:.1f}m", 1, ACCENT_BRASS if m_step == 0.0 else TEXT_DIM)

        for c, e in enumerate(row_items):
            x0 = margin_l + c * slot_w
            md3_path = (base_dir / e["model"]).resolve()
            md3_doc = read_md3(md3_path, frame=0)
            tile = rasterize_enemy(
                md3_doc,
                base_dir,
                tex_cache,
                width=slot_w - 4,
                height=floor_offset_from_row_top + 10,
                scale_px_per_m=px_per_m,
                floor_y_px=floor_offset_from_row_top - 4,
                yaw_deg=-26.0,
                pitch_deg=4.0,
                bg_rgb=BG_PAGE,
            )
            # Composite enemy onto lineup
            canvas.paste(tile.convert("RGBA"), (x0 + 2, ry0))
            # Re-draw crisp floor line segment
            draw.line([(x0, floor_y), (x0 + slot_w, floor_y)], fill=ACCENT_BRASS, width=2)

            name = str(e.get("name", e["id"]))[:22]
            h_m = (e.get("validation") or {}).get("height_m") or e.get("target_height_m", 0.0)
            _paste_text(canvas, (x0 + 6, floor_y + 8), name, 1, TEXT_MAIN)
            _paste_text(canvas, (x0 + 6, floor_y + 24), f"{e.get('floor', '')} | {h_m:.2f}m", 1, ACCENT_TEAL)

    canvas.convert("RGB").save(out_path, quality=92)
    print(f"[render_roster] Wrote {out_path}")


def write_html_gallery(entries: list[dict[str, Any]], out_path: Path) -> None:
    """Write self-contained interactive HTML gallery (`index.html`)."""
    floors = sorted({_canonical_floor_group(e.get("floor")) for e in entries}, key=_floor_sort_key)
    cards_html = []
    for e in entries:
        eid = html.escape(str(e["id"]))
        name = html.escape(str(e.get("name", eid)))
        floor_grp = _canonical_floor_group(e.get("floor"))
        floor_raw = html.escape(str(e.get("floor", "Roamer")))
        bpath = str(e.get("build_path", "sculpt_from_2d"))
        p_badge = "CC0 3D" if bpath == "cc0_3d" else "2D Sculpt"
        h_m = (e.get("validation") or {}).get("height_m") or e.get("target_height_m", 0.0)
        tris = int(e.get("triangles", 0))
        surfs = int(e.get("surfaces", 1))
        src = e.get("source") or {}
        src_title = html.escape(str(src.get("title") or src.get("source_id") or "CC0 Source"))
        src_author = html.escape(str(src.get("author") or "CC0 Contributor"))
        src_url = html.escape(str(src.get("url") or ""))
        src_link = f'<a href="{src_url}" target="_blank" rel="noopener">{src_title}</a>' if src_url else src_title

        weak = html.escape(str(e.get("weak_point") or "—"))
        tell = html.escape(str(e.get("tell_pose") or "Wind-up frames 13–18"))
        strike = html.escape(str(e.get("strike_pose") or "Strike peak frame 20"))
        combat = html.escape(str(e.get("combat_behavior") or ""))

        cards_html.append(
            f"""
            <article class="card" data-floor="{html.escape(floor_grp)}" data-path="{html.escape(bpath)}" data-search="{html.escape((name + ' ' + eid + ' ' + floor_raw + ' ' + src_author + ' ' + combat).lower())}">
              <div class="thumb-wrap" onclick="toggleCardPose(this)">
                <img class="pose-img" src="thumbs/{eid}_rest.png" data-rest="thumbs/{eid}_rest.png" data-attack="thumbs/{eid}_attack.png" data-mode="rest" alt="{name}" loading="lazy">
                <span class="pose-pill">REST (f0)</span>
                <span class="path-pill {html.escape(bpath)}">{p_badge}</span>
              </div>
              <div class="card-body">
                <div class="card-head">
                  <h3>{name}</h3>
                  <span class="floor-tag">{floor_raw}</span>
                </div>
                <div class="stats">{h_m:.2f}m &middot; {tris:,} tris &middot; {surfs} surf &middot; 36f @ 15fps</div>
                <dl class="notes">
                  <dt>Weak Point</dt><dd>{weak}</dd>
                  <dt>Tell / Strike</dt><dd>{tell} &rarr; {strike}</dd>
                  {"<dt>Combat</dt><dd>" + combat + "</dd>" if combat else ""}
                  <dt>CC0 Source</dt><dd>{src_link} by {src_author}</dd>
                </dl>
              </div>
            </article>
            """
        )

    floor_opts = "\n".join(f'<option value="{html.escape(f)}">{html.escape(f)}</option>' for f in floors)
    total_tris = sum(int(e.get("triangles", 0)) for e in entries)
    n_3d = sum(1 for e in entries if e.get("build_path") == "cc0_3d")
    n_2d = len(entries) - n_3d

    doc = f"""<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Vesper Ossuary — CC0 Enemy Roster (MD3 v15)</title>
<style>
  :root {{
    --bg: #121417; --card: #1a1d22; --border: #383e46;
    --brass: #d6b26c; --teal: #72b8aa; --blood: #c4544e;
    --text: #e8e4da; --dim: #9ea2a8;
  }}
  * {{ box-sizing: border-box; }}
  body {{ margin: 0; font-family: system-ui, -apple-system, sans-serif; background: var(--bg); color: var(--text); }}
  header {{ padding: 24px 28px; border-bottom: 1px solid var(--border); background: #16191e; }}
  h1 {{ margin: 0 0 6px; color: var(--brass); font-size: 1.6rem; letter-spacing: 0.04em; }}
  .sub {{ color: var(--dim); font-size: 0.9rem; }}
  .sheets {{ display: flex; gap: 12px; flex-wrap: wrap; margin-top: 14px; }}
  .sheets a {{ color: var(--teal); text-decoration: none; border: 1px solid var(--border); padding: 6px 12px; border-radius: 4px; background: var(--card); font-size: 0.85rem; }}
  .sheets a:hover {{ border-color: var(--brass); color: var(--brass); }}
  .controls {{ display: flex; gap: 12px; flex-wrap: wrap; align-items: center; padding: 14px 28px; background: #15181c; border-bottom: 1px solid var(--border); position: sticky; top: 0; z-index: 10; }}
  .controls input, .controls select, .controls button {{ background: var(--card); color: var(--text); border: 1px solid var(--border); padding: 7px 11px; border-radius: 4px; font-size: 0.88rem; }}
  .controls button {{ cursor: pointer; border-color: var(--brass); color: var(--brass); }}
  .controls button:hover {{ background: #262a31; }}
  .grid {{ display: grid; grid-template-columns: repeat(auto-fill, minmax(290px, 1fr)); gap: 16px; padding: 22px 28px; }}
  .card {{ background: var(--card); border: 1px solid var(--border); border-radius: 6px; overflow: hidden; display: flex; flex-direction: column; }}
  .thumb-wrap {{ position: relative; background: #16191e; cursor: pointer; }}
  .thumb-wrap img {{ width: 100%; display: block; image-rendering: pixelated; }}
  .pose-pill, .path-pill {{ position: absolute; top: 8px; font-size: 0.72rem; font-weight: 600; padding: 3px 7px; border-radius: 3px; background: rgba(18,20,23,0.85); border: 1px solid var(--border); }}
  .pose-pill {{ left: 8px; color: var(--brass); }}
  .path-pill {{ right: 8px; color: var(--teal); }}
  .path-pill.cc0_3d {{ color: #e2b878; }}
  .card-body {{ padding: 12px 14px; flex: 1; }}
  .card-head {{ display: flex; justify-content: space-between; align-items: baseline; gap: 8px; }}
  .card-head h3 {{ margin: 0; font-size: 1rem; color: var(--text); }}
  .floor-tag {{ font-size: 0.75rem; color: var(--teal); white-space: nowrap; }}
  .stats {{ font-size: 0.78rem; color: var(--brass); margin: 4px 0 10px; font-family: monospace; }}
  dl.notes {{ margin: 0; font-size: 0.8rem; display: grid; grid-template-columns: 78px 1fr; gap: 4px 8px; }}
  dl.notes dt {{ color: var(--dim); font-weight: 600; }}
  dl.notes dd {{ margin: 0; color: var(--text); }}
  dl.notes a {{ color: var(--teal); text-decoration: none; }}
  dl.notes a:hover {{ text-decoration: underline; }}
  .hidden {{ display: none !important; }}
</style>
</head>
<body>
<header>
  <h1>VESPER OSSUARY &mdash; CC0 ENEMY ROSTER (MD3 v15)</h1>
  <div class="sub">{len(entries)} enemies ({n_3d} CC0 3D + {n_2d} 2D-Sculpt) &middot; {total_tris:,} total indexed triangles &middot; 36 frames @ 15 fps (rest / idle / tell_strike / stagger)</div>
  <div class="sheets">
    <a href="roster_rest.jpg" target="_blank">Contact Sheet: Rest (f0)</a>
    <a href="roster_attack.jpg" target="_blank">Contact Sheet: Attack Peak (f20)</a>
    <a href="lineup.jpg" target="_blank">Common-Scale Lineup (Metres)</a>
  </div>
</header>
<div class="controls">
  <input id="search" type="search" placeholder="Search name, source, combat..." oninput="applyFilter()">
  <select id="floorFilter" onchange="applyFilter()">
    <option value="">All Floors</option>
    {floor_opts}
  </select>
  <select id="pathFilter" onchange="applyFilter()">
    <option value="">All Build Paths</option>
    <option value="cc0_3d">CC0 3D</option>
    <option value="sculpt_from_2d">2D Sculpt</option>
  </select>
  <button id="toggleAllBtn" onclick="toggleAllPoses()">Show All: Attack Peak (f20)</button>
</div>
<main class="grid" id="grid">
  {"".join(cards_html)}
</main>
<script>
let globalMode = "rest";
function setCardPose(wrap, mode) {{
  const img = wrap.querySelector(".pose-img");
  const pill = wrap.querySelector(".pose-pill");
  img.dataset.mode = mode;
  img.src = mode === "attack" ? img.dataset.attack : img.dataset.rest;
  pill.textContent = mode === "attack" ? "ATTACK (f20)" : "REST (f0)";
  pill.style.color = mode === "attack" ? "#c4544e" : "#d6b26c";
}}
function toggleCardPose(wrap) {{
  const img = wrap.querySelector(".pose-img");
  setCardPose(wrap, img.dataset.mode === "rest" ? "attack" : "rest");
}}
function toggleAllPoses() {{
  globalMode = globalMode === "rest" ? "attack" : "rest";
  document.querySelectorAll(".thumb-wrap").forEach(w => setCardPose(w, globalMode));
  document.getElementById("toggleAllBtn").textContent = globalMode === "rest" ? "Show All: Attack Peak (f20)" : "Show All: Rest (f0)";
}}
function applyFilter() {{
  const q = document.getElementById("search").value.trim().toLowerCase();
  const fl = document.getElementById("floorFilter").value;
  const pt = document.getElementById("pathFilter").value;
  document.querySelectorAll(".card").forEach(c => {{
    const okQ = !q || c.dataset.search.includes(q);
    const okF = !fl || c.dataset.floor === fl;
    const okP = !pt || c.dataset.path === pt;
    c.classList.toggle("hidden", !(okQ && okF && okP));
  }});
}}
</script>
</body>
</html>
"""
    out_path.write_text(doc, encoding="utf-8")
    print(f"[render_roster] Wrote {out_path}")


def main() -> None:
    ap = argparse.ArgumentParser(description="Render CC0 MD3 enemy contact sheets, lineup, and HTML gallery")
    ap.add_argument("--dir", type=str, default=str(THIS_DIR), help="Enemy roster directory")
    ap.add_argument("--manifest", type=str, default=None, help="Optional explicit manifest.json path")
    ap.add_argument("--attack-frame", type=int, default=20, help="Attack peak frame index (default: 20)")
    args = ap.parse_args()

    base_dir = Path(args.dir).resolve()
    manifest_path = Path(args.manifest).resolve() if args.manifest else (base_dir / "manifest.json")
    entries = load_roster_entries(base_dir, manifest_path if manifest_path.is_file() else None)
    if not entries:
        raise SystemExit(f"No built enemies found in {base_dir} (checked manifest.json and meta/*.json)")

    tex_cache: dict[Path, np.ndarray] = {}
    thumbs_dir = base_dir / "thumbs"

    render_contact_sheet(
        entries,
        base_dir,
        tex_cache,
        out_path=base_dir / "roster_rest.jpg",
        frame_idx=0,
        title="Vesper Ossuary - CC0 Enemy Roster (Rest Pose)",
        thumbs_dir=thumbs_dir,
        thumb_suffix="rest",
    )
    render_contact_sheet(
        entries,
        base_dir,
        tex_cache,
        out_path=base_dir / "roster_attack.jpg",
        frame_idx=args.attack_frame,
        title=f"Vesper Ossuary - CC0 Enemy Roster (Attack Peak f{args.attack_frame})",
        thumbs_dir=thumbs_dir,
        thumb_suffix="attack",
    )
    render_lineup(entries, base_dir, tex_cache, out_path=base_dir / "lineup.jpg")
    write_html_gallery(entries, out_path=base_dir / "index.html")


if __name__ == "__main__":
    main()
