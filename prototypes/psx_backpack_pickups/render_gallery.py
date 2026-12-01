#!/usr/bin/env python3
"""Sega Saturn / PSX Backpack, Pickups, Caskets & Cartridges Gallery Publisher.

Merges all 24 MD3 metadata JSONs under `prototypes/psx_backpack_pickups/meta/`
into `manifest.json` and renders:
  1. `backpack_sheet.jpg` - Multi-angle views of `trail_sack` (folded f0, unfolded
                            f12, right-side lantern hook, back harness) +
                            `bullet_pouch` 5-slot waist rig + Into the Radius card
  2. `pickups_sheet.jpg`  - All 11 active pickups (with f0/f12 action poses for
                            phial, lantern & register), all 6 munition caskets
                            (f0 closed + f12 open), and all 5 loose cartridges
  3. `thumbs/*.jpg`       - Individual crisp flat-shaded thumbnails
  4. `index.html`         - Interactive gallery documenting Into the Radius usage
                            rules and linking to `../psx_props_armour/index.html`
                            and `../cc0_enemy_roster_psx/index.html`

Usage:
    python3 prototypes/psx_backpack_pickups/render_gallery.py
"""
from __future__ import annotations

import argparse
import html
import json
import sys
from pathlib import Path
from typing import Any

import numpy as np
from PIL import Image, ImageDraw

THIS_DIR = Path(__file__).resolve().parent
PSX_ROSTER_DIR = THIS_DIR.parent / "cc0_enemy_roster_psx"
SMOOTH_DIR = THIS_DIR.parent / "cc0_enemy_roster"
for _p in (str(THIS_DIR), str(PSX_ROSTER_DIR), str(SMOOTH_DIR)):
    if _p not in sys.path:
        sys.path.insert(0, _p)

from md3_writer import read_md3  # noqa: E402
from render_psx_roster import (  # noqa: E402
    ACCENT_BLOOD,
    ACCENT_BRASS,
    ACCENT_TEAL,
    BG_CARD,
    BG_PAGE,
    BORDER_COL,
    TEXT_DIM,
    TEXT_MAIN,
    _camera_basis,
    _paste_text,
    _project_points,
    rasterize_psx_enemy,
)

BACKPACK_ORDER = ["trail_sack", "bullet_pouch"]
PICKUP_ORDER = [
    "mercy_phial",
    "pilgrim_lantern",
    "wake_register",
    "incense_cone",
    "suture_spool",
    "salt_purse",
    "armour_patchwork",
    "sharpening_stone",
    "mourning_coin",
    "wax_pass",
    "lancet_key",
]
CASKET_ORDER = [
    "munition_casket_empty",
    "casket_plain",
    "casket_heavy",
    "casket_cinder",
    "casket_bile",
    "casket_aether",
]
ROUND_ORDER = [
    "round_plain",
    "round_heavy",
    "round_cinder",
    "round_bile",
    "round_aether",
]

AMMO_COLORS: dict[str, tuple[int, int, int]] = {
    "plain": (212, 178, 104),
    "heavy": (164, 186, 230),
    "cinder": (245, 108, 42),
    "bile": (136, 224, 62),
    "aether": (188, 114, 248),
}


def _auto_scale(
    md3_doc: dict[str, Any],
    width: int,
    height: int,
    yaw_deg: float,
    pitch_deg: float,
    fill: float = 0.78,
) -> float:
    """Compute tight projected scale even for tiny props (e.g. 4.5 cm rounds)."""
    right, up, depth_v = _camera_basis(yaw_deg=yaw_deg, pitch_deg=pitch_deg)
    all_pts = np.concatenate([s["points_m"] for s in md3_doc["surfaces"]], axis=0)
    px, py, _ = _project_points(all_pts, right, up, depth_v)
    span_x = max(float(px.max() - px.min()), 0.012)
    span_y = max(float(py.max() - py.min()), 0.012)
    return min((width * fill) / span_x, (height * fill) / span_y)


def render_item(
    md3_doc: dict[str, Any],
    base_dir: Path,
    tex_cache: dict[Path, np.ndarray],
    width: int,
    height: int,
    yaw_deg: float = -30.0,
    pitch_deg: float = 16.0,
    fill: float = 0.78,
) -> Image.Image:
    sc = _auto_scale(md3_doc, width, height, yaw_deg=yaw_deg, pitch_deg=pitch_deg, fill=fill)
    return rasterize_psx_enemy(
        md3_doc,
        base_dir,
        tex_cache,
        width=width,
        height=height,
        scale_px_per_m=sc,
        yaw_deg=yaw_deg,
        pitch_deg=pitch_deg,
    )


def load_all_metadata(base_dir: Path) -> dict[str, list[dict[str, Any]]]:
    meta_dir = base_dir / "meta"
    by_id: dict[str, dict[str, Any]] = {}
    for mp in sorted(meta_dir.glob("*.json")):
        doc = json.loads(mp.read_text(encoding="utf-8"))
        # Normalize title/name so downstream consumers always have both
        title = str(doc.get("title") or doc.get("name") or doc["id"])
        doc["title"] = title
        doc["name"] = title
        by_id[str(doc["id"])] = doc

    def _collect(order: list[str], cat: str) -> list[dict[str, Any]]:
        out: list[dict[str, Any]] = []
        for mid in order:
            if mid not in by_id:
                raise SystemExit(f"Missing expected metadata JSON: meta/{mid}.json")
            item = by_id[mid]
            item["category"] = cat
            out.append(item)
        return out

    return {
        "backpack": _collect(BACKPACK_ORDER, "backpack"),
        "pickup": _collect(PICKUP_ORDER, "pickup"),
        "casket": _collect(CASKET_ORDER, "casket"),
        "round": _collect(ROUND_ORDER, "round"),
    }


def write_manifest(groups: dict[str, list[dict[str, Any]]], out_path: Path) -> dict[str, Any]:
    all_entries = (
        groups["backpack"]
        + groups["pickup"]
        + groups["casket"]
        + groups["round"]
    )
    skins_used: set[str] = set()
    sha_set: set[str] = set()
    for e in all_entries:
        if e.get("skin"):
            skins_used.add(str(e["skin"]))
        if e.get("md3_sha256"):
            sha_set.add(str(e["md3_sha256"]))

    manifest = {
        "schema_version": 1,
        "style": "saturn_psx_angular",
        "counts": {
            "total": len(all_entries),
            "backpack": len(groups["backpack"]),
            "pickup": len(groups["pickup"]),
            "casket": len(groups["casket"]),
            "round": len(groups["round"]),
            "unique_skins": len(skins_used),
            "unique_md3_sha256": len(sha_set),
        },
        "sheets": {
            "backpack": "backpack_sheet.jpg",
            "pickups": "pickups_sheet.jpg",
        },
        "into_the_radius_contract": {
            "design_doc": "DESIGN.md",
            "handle_height_m": 0.177,
            "pocket_grid": "4x6 open bay (24 spatial slots)",
            "trail_sack_tags": [
                "tag_origin",
                "tag_handle",
                "tag_pocket_center",
                "tag_lantern_hook",
                "tag_grimoire_dock",
                "tag_map_panel",
                "tag_doll_zone",
            ],
            "bullet_pouch_slots_lr": ["plain", "heavy", "cinder", "bile", "aether"],
        },
        "entries": all_entries,
    }
    out_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"[render_gallery] Saved {out_path} ({len(all_entries)} entries, {len(sha_set)} unique SHA-256)")
    return manifest


def _draw_badge(canvas: Image.Image, draw: ImageDraw.ImageDraw, x: int, y: int, label: str, col: tuple[int, int, int]) -> None:
    bw = len(label) * 6 + 14
    draw.rectangle([x, y, x + bw, y + 18], fill=(10, 12, 16, 230), outline=col)
    _paste_text(canvas, (x + 6, y + 4), label, 1, col)


def render_backpack_sheet(
    backpacks: list[dict[str, Any]],
    base_dir: Path,
    tex_cache: dict[Path, np.ndarray],
    thumbs_dir: Path,
    out_path: Path,
) -> None:
    by_id = {e["id"]: e for e in backpacks}
    ts = by_id["trail_sack"]
    bp = by_id["bullet_pouch"]

    pad_x, pad_y = 16, 14
    header_h = 84
    row_hdr_h = 30
    cell_w, cell_h = 320, 326
    img_w, img_h = 304, 258
    cols = 4

    total_w = pad_x + cols * (cell_w + pad_x)
    # Row 1: 4 angles of trail_sack; Row 2: 2 angles of bullet_pouch + 2-col wide Into the Radius spec card
    row2_h = 286
    row2_img_h = 218
    total_h = header_h + pad_y + row_hdr_h + cell_h + pad_y + row_hdr_h + row2_h + pad_y

    canvas = Image.new("RGBA", (total_w, total_h), BG_PAGE + (255,))
    draw = ImageDraw.Draw(canvas)

    _paste_text(
        canvas,
        (pad_x, 14),
        "VESPER OSSUARY - SATURN / PSX TRAIL SACK & 5-POCKET BELT PURSE",
        2,
        ACCENT_BRASS,
    )
    _paste_text(
        canvas,
        (pad_x, 48),
        "Into the Radius spatial VR inventory | 256px RGB555 Bayer TGA | pure flat-faceted angular polyhedra | zero spheres/cylinders",
        1,
        TEXT_DIM,
    )
    draw.line([(pad_x, header_h - 6), (total_w - pad_x, header_h - 6)], fill=BORDER_COL, width=2)

    y_cur = header_h + 6
    draw.rectangle([pad_x, y_cur, total_w - pad_x, y_cur + row_hdr_h - 4], fill=(24, 29, 36, 255), outline=BORDER_COL)
    _paste_text(
        canvas,
        (pad_x + 10, y_cur + 6),
        f"DEEP-WARD TRAIL SACK  |  {ts['triangles']} TRIS  |  24F @ 15FPS  |  7 INTO THE RADIUS SOCKETS  |  MAP TRAVEL 0.22M",
        2,
        ACCENT_TEAL,
    )
    y_cur += row_hdr_h

    ts_doc0 = read_md3(base_dir / ts["model"], frame=0)
    ts_doc12 = read_md3(base_dir / ts["model"], frame=12)

    ts_views = [
        (ts_doc0, -10.0, 10.0, "FRONT FOLDED (F0)", ACCENT_BRASS,
         "Open 4x6 pocket bay + grab handle (Z=+0.177m)", "Map folded cleanly behind top collar", "trail_sack_rest.jpg"),
        (ts_doc12, -10.0, 10.0, "FRONT UNFOLDED (F12)", ACCENT_TEAL,
         "Upright inked floor survey map unfolded", "0 blocking tris in 4x6 front pocket bay", "trail_sack_alt.jpg"),
        (ts_doc12, 46.0, 14.0, "RIGHT 3/4 + LANTERN HOOK", ACCENT_TEAL,
         "Right-side brass lantern bail hook (+Y)", "tag_lantern_hook=(-0.064, +0.237, +0.095)", None),
        (ts_doc12, 152.0, 12.0, "REAR HARNESS & STRAPS", ACCENT_BLOOD,
         "Shoulder harness straps + padded spine", "Rear map hinge & under-pack grimoire dock", None),
    ]

    for c, (doc, yaw, pitch, badge, bcol, line1, line2, thumb) in enumerate(ts_views):
        x0 = pad_x + c * (cell_w + pad_x)
        y0 = y_cur
        draw.rectangle([x0, y0, x0 + cell_w, y0 + cell_h], fill=BG_CARD + (255,), outline=BORDER_COL, width=1)
        ren = render_item(doc, base_dir, tex_cache, width=img_w, height=img_h, yaw_deg=yaw, pitch_deg=pitch, fill=0.80)
        canvas.paste(ren.convert("RGBA"), (x0 + 8, y0 + 8))
        if thumb:
            ren.save(thumbs_dir / thumb, quality=92)
        _draw_badge(canvas, draw, x0 + 14, y0 + 14, badge, bcol)
        _paste_text(canvas, (x0 + 10, y0 + img_h + 14), line1[:46], 1, TEXT_MAIN)
        _paste_text(canvas, (x0 + 10, y0 + img_h + 34), line2[:48], 1, bcol)

    y_cur += cell_h + pad_y
    draw.rectangle([pad_x, y_cur, total_w - pad_x, y_cur + row_hdr_h - 4], fill=(24, 29, 36, 255), outline=BORDER_COL)
    _paste_text(
        canvas,
        (pad_x + 10, y_cur + 6),
        f"FIVE-POCKET BELT PURSE | {bp['triangles']} TRIS | 1F | 5 SLOTS L->R: PLAIN / HEAVY / CINDER / BILE / AETHER",
        2,
        ACCENT_BRASS,
    )
    y_cur += row_hdr_h

    bp_doc0 = read_md3(base_dir / bp["model"], frame=0)
    bp_views = [
        (0.0, 22.0, "FRONT VIEW (5 SLOTS L->R)", ACCENT_BRASS,
         "Plain | Heavy | Cinder | Bile | Aether", "Color-coded piping + brass keeper loops", "bullet_pouch_rest.jpg"),
        (-34.0, 26.0, "3/4 WAIST CURVE", ACCENT_TEAL,
         "Width 0.40m | Depth 0.10m | H=0.09m", "Direct waist-pull draw & 6-round casket pour", "bullet_pouch_alt.jpg"),
    ]
    for c, (yaw, pitch, badge, bcol, line1, line2, thumb) in enumerate(bp_views):
        x0 = pad_x + c * (cell_w + pad_x)
        y0 = y_cur
        draw.rectangle([x0, y0, x0 + cell_w, y0 + row2_h], fill=BG_CARD + (255,), outline=BORDER_COL, width=1)
        ren = render_item(bp_doc0, base_dir, tex_cache, width=img_w, height=row2_img_h, yaw_deg=yaw, pitch_deg=pitch, fill=0.82)
        canvas.paste(ren.convert("RGBA"), (x0 + 8, y0 + 8))
        ren.save(thumbs_dir / thumb, quality=92)
        _draw_badge(canvas, draw, x0 + 14, y0 + 14, badge, bcol)
        _paste_text(canvas, (x0 + 10, y0 + row2_img_h + 14), line1[:46], 1, TEXT_MAIN)
        _paste_text(canvas, (x0 + 10, y0 + row2_img_h + 34), line2[:48], 1, bcol)

    # Right 2 columns: Into the Radius Spatial Contract Summary Card
    sx0 = pad_x + 2 * (cell_w + pad_x)
    sw = cell_w * 2 + pad_x
    sy0 = y_cur
    draw.rectangle([sx0, sy0, sx0 + sw, sy0 + row2_h], fill=BG_CARD + (255,), outline=ACCENT_TEAL, width=1)
    _paste_text(canvas, (sx0 + 14, sy0 + 12), "INTO THE RADIUS SPATIAL VR CONTRACT (VERIFIED)", 2, ACCENT_TEAL)
    draw.line([(sx0 + 14, sy0 + 36), (sx0 + sw - 14, sy0 + 36)], fill=BORDER_COL, width=1)

    lines = [
        ("tag_handle", "(+0.000, +0.000, +0.177) m  - Over-shoulder grab handle (matches trail-sack.glb)"),
        ("tag_pocket_center", "(+0.027, +0.000, -0.048) m  - 4x6 open pocket grid (24 cells, 0 blocking tris)"),
        ("tag_lantern_hook", "(-0.064, +0.237, +0.095) m  - Right-side brass bail hook for Pilgrim Lantern"),
        ("tag_grimoire_dock", "(+0.040, +0.000, -0.330) m  - Underneath floating Wake Register / spellbook dock"),
        ("tag_map_panel", "f0->f12 travel 0.2196 m     - Rear-hinged vellum dungeon survey (never blocks bay)"),
        ("tag_doll_zone", "(+0.040, -0.320, +0.003) m  - Left-side paper-doll armour & suture clearance"),
        ("bullet_pouch slots", "5 waist pockets L->R: Plain | Heavy | Cinder | Bile | Aether (tag_slot_*)"),
    ]
    ly = sy0 + 48
    for key, desc in lines:
        _paste_text(canvas, (sx0 + 16, ly), f"{key:18s}:", 1, ACCENT_BRASS)
        _paste_text(canvas, (sx0 + 146, ly), desc, 1, TEXT_MAIN)
        ly += 24

    # Color swatches for the 5 ammo pockets
    ly += 10
    _paste_text(canvas, (sx0 + 16, ly), "AMMO COLOR CODE:", 1, TEXT_DIM)
    cx = sx0 + 130
    for ak in ["plain", "heavy", "cinder", "bile", "aether"]:
        col = AMMO_COLORS[ak]
        draw.rectangle([cx, ly - 1, cx + 14, ly + 11], fill=col + (255,), outline=(240, 240, 240))
        _paste_text(canvas, (cx + 18, ly), ak.upper(), 1, col)
        cx += 96

    canvas.convert("RGB").save(out_path, quality=92)
    print(f"[render_gallery] Saved {out_path} ({total_w}x{total_h})")


def render_pickups_sheet(
    pickups: list[dict[str, Any]],
    caskets: list[dict[str, Any]],
    rounds: list[dict[str, Any]],
    base_dir: Path,
    tex_cache: dict[Path, np.ndarray],
    thumbs_dir: Path,
    out_path: Path,
) -> None:
    pad_x, pad_y = 14, 12
    header_h = 84
    row_hdr_h = 30

    # 5 columns grid for pickups & rounds; caskets use 3 paired cards per row (6 tiles wide equivalent)
    # Let's unify width to 5 columns of 244px + gaps = 1304px
    cols = 5
    cell_w, cell_h = 248, 232
    img_w, img_h = 232, 168
    total_w = pad_x + cols * (cell_w + pad_x)

    # Pickups tiles: 3 animated (f0 + f12 = 6 tiles) + 8 static = 14 tiles -> 3 rows of 5
    pickup_tiles: list[tuple[dict[str, Any], int, str, tuple[int, int, int], str]] = []
    for e in pickups:
        if int(e.get("frames", 1)) > 1:
            pickup_tiles.append((e, 0, "REST (F0)", ACCENT_BRASS, f"{e['id']}_rest.jpg"))
            pickup_tiles.append((e, 12, "ACTION (F12)", ACCENT_TEAL, f"{e['id']}_alt.jpg"))
        else:
            pickup_tiles.append((e, 0, "STATIC (1F)", ACCENT_BRASS, f"{e['id']}_rest.jpg"))

    p_rows = (len(pickup_tiles) + cols - 1) // cols

    # Caskets: 6 caskets, 2 rows x 3 paired cards (each card shows Closed F0 + Open F12 side by side)
    c_cols = 3
    c_card_w = (total_w - pad_x * (c_cols + 1)) // c_cols
    c_img_w = (c_card_w - 22) // 2
    c_img_h = 166
    c_card_h = c_img_h + 62
    c_rows = (len(caskets) + c_cols - 1) // c_cols

    # Rounds: 1 row x 5 columns
    r_cell_h = 224
    r_img_h = 160

    total_h = (
        header_h + pad_y
        + row_hdr_h + p_rows * (cell_h + pad_y)
        + row_hdr_h + c_rows * (c_card_h + pad_y)
        + row_hdr_h + r_cell_h + pad_y
    )

    canvas = Image.new("RGBA", (total_w, total_h), BG_PAGE + (255,))
    draw = ImageDraw.Draw(canvas)

    _paste_text(
        canvas,
        (pad_x, 14),
        "VESPER OSSUARY - SATURN / PSX PICKUPS, MUNITION CASKETS & LOOSE ROUNDS (22 MD3S)",
        2,
        ACCENT_BRASS,
    )
    _paste_text(
        canvas,
        (pad_x, 48),
        "11 active pickups (3 animated) + 6 hinged 6-round caskets (f0 closed / f12 open) + 5 color-coded loose rounds | 256px RGB555 Bayer TGA",
        1,
        TEXT_DIM,
    )
    draw.line([(pad_x, header_h - 6), (total_w - pad_x, header_h - 6)], fill=BORDER_COL, width=2)

    y_cur = header_h + 6

    # --- SECTION 1: ACTIVE PICKUPS ---
    draw.rectangle([pad_x, y_cur, total_w - pad_x, y_cur + row_hdr_h - 4], fill=(24, 29, 36, 255), outline=BORDER_COL)
    _paste_text(
        canvas,
        (pad_x + 10, y_cur + 6),
        "ACTIVE INVENTORY PICKUPS (11 MD3S, 80-288 TRIS)  -  WITH ACTION POSES FOR PHIAL, LANTERN & WAKE REGISTER",
        2,
        ACCENT_TEAL,
    )
    y_cur += row_hdr_h

    for idx, (e, fidx, badge, bcol, thumb_name) in enumerate(pickup_tiles):
        r = idx // cols
        c = idx % cols
        x0 = pad_x + c * (cell_w + pad_x)
        y0 = y_cur + r * (cell_h + pad_y)
        draw.rectangle([x0, y0, x0 + cell_w, y0 + cell_h], fill=BG_CARD + (255,), outline=BORDER_COL, width=1)

        doc = read_md3(base_dir / e["model"], frame=fidx)
        if e["id"] == "wake_register" and fidx > 0:
            yaw, pitch = 78.0, 22.0
        else:
            yaw = -24.0 if e["id"] == "wake_register" else -32.0
            pitch = 24.0 if e["id"] in ("wake_register", "armour_patchwork", "sharpening_stone", "wax_pass") else 16.0
        ren = render_item(doc, base_dir, tex_cache, width=img_w, height=img_h, yaw_deg=yaw, pitch_deg=pitch, fill=0.78)
        canvas.paste(ren.convert("RGBA"), (x0 + 8, y0 + 8))
        ren.save(thumbs_dir / thumb_name, quality=92)
        if int(e.get("frames", 1)) == 1:
            ren.save(thumbs_dir / f"{e['id']}_alt.jpg", quality=92)

        _draw_badge(canvas, draw, x0 + 12, y0 + 12, badge, bcol)
        title = str(e["title"])
        tris = int(e["triangles"])
        sz = (e.get("bounds_rest_m") or {}).get("size", [0, 0, 0])
        _paste_text(canvas, (x0 + 10, y0 + img_h + 14), title[:34], 1, TEXT_MAIN)
        extra = f"mot={e.get('motion_f0_f12_m', 0.0):.3f}m" if int(e.get("frames", 1)) > 1 else f"H={sz[2]:.2f}m"
        _paste_text(canvas, (x0 + 10, y0 + img_h + 34), f"{tris} tris | {e['frames']}f | {extra}", 1, bcol)

    y_cur += p_rows * (cell_h + pad_y)

    # --- SECTION 2: MUNITION CASKETS (6 MD3s, paired Closed F0 + Open F12) ---
    draw.rectangle([pad_x, y_cur, total_w - pad_x, y_cur + row_hdr_h - 4], fill=(24, 29, 36, 255), outline=BORDER_COL)
    _paste_text(
        canvas,
        (pad_x + 10, y_cur + 6),
        "MUNITION CASKETS (6 MD3S, 212-524 TRIS, 16F)  -  CLOSED (F0) VS HINGED OPEN SHOWING 6 CELLS (F12)",
        2,
        ACCENT_BRASS,
    )
    y_cur += row_hdr_h

    for idx, e in enumerate(caskets):
        r = idx // c_cols
        c = idx % c_cols
        x0 = pad_x + c * (c_card_w + pad_x)
        y0 = y_cur + r * (c_card_h + pad_y)
        ammo = str(e.get("ammo_type", "empty"))
        acol = AMMO_COLORS.get(ammo, ACCENT_BRASS)
        draw.rectangle([x0, y0, x0 + c_card_w, y0 + c_card_h], fill=BG_CARD + (255,), outline=BORDER_COL, width=1)

        doc0 = read_md3(base_dir / e["model"], frame=0)
        doc12 = read_md3(base_dir / e["model"], frame=12)
        ren0 = render_item(doc0, base_dir, tex_cache, width=c_img_w, height=c_img_h, yaw_deg=-34.0, pitch_deg=26.0, fill=0.80)
        ren12 = render_item(doc12, base_dir, tex_cache, width=c_img_w, height=c_img_h, yaw_deg=-26.0, pitch_deg=34.0, fill=0.82)
        ren0.save(thumbs_dir / f"{e['id']}_rest.jpg", quality=92)
        ren12.save(thumbs_dir / f"{e['id']}_alt.jpg", quality=92)

        canvas.paste(ren0.convert("RGBA"), (x0 + 8, y0 + 8))
        canvas.paste(ren12.convert("RGBA"), (x0 + 14 + c_img_w, y0 + 8))

        _draw_badge(canvas, draw, x0 + 12, y0 + 12, "CLOSED (F0)", ACCENT_BRASS)
        _draw_badge(canvas, draw, x0 + 18 + c_img_w, y0 + 12, "OPEN (F12)", acol)

        _paste_text(canvas, (x0 + 10, y0 + c_img_h + 14), f"{e['title']}  |  {e['triangles']} tris", 1, TEXT_MAIN)
        _paste_text(
            canvas,
            (x0 + 10, y0 + c_img_h + 34),
            f"16f @ 15fps | lid mot={e.get('motion_f0_f12_m', 0.0):.3f}m | ammo={ammo.upper()}",
            1,
            acol,
        )

    y_cur += c_rows * (c_card_h + pad_y)

    # --- SECTION 3: LOOSE CARTRIDGES (5 MD3s) ---
    draw.rectangle([pad_x, y_cur, total_w - pad_x, y_cur + row_hdr_h - 4], fill=(24, 29, 36, 255), outline=BORDER_COL)
    _paste_text(
        canvas,
        (pad_x + 10, y_cur + 6),
        "LOOSE CARTRIDGES (5 MD3S, 92-132 TRIS, 1F)  -  MATCHES BELT PURSE SLOTS L->R",
        2,
        ACCENT_TEAL,
    )
    y_cur += row_hdr_h

    for c, e in enumerate(rounds):
        x0 = pad_x + c * (cell_w + pad_x)
        y0 = y_cur
        ammo = str(e.get("ammo_type", "plain"))
        acol = AMMO_COLORS.get(ammo, ACCENT_BRASS)
        draw.rectangle([x0, y0, x0 + cell_w, y0 + r_cell_h], fill=BG_CARD + (255,), outline=BORDER_COL, width=1)

        doc = read_md3(base_dir / e["model"], frame=0)
        ren = render_item(doc, base_dir, tex_cache, width=img_w, height=r_img_h, yaw_deg=-28.0, pitch_deg=16.0, fill=0.76)
        canvas.paste(ren.convert("RGBA"), (x0 + 8, y0 + 8))
        ren.save(thumbs_dir / f"{e['id']}_rest.jpg", quality=92)
        ren.save(thumbs_dir / f"{e['id']}_alt.jpg", quality=92)

        _draw_badge(canvas, draw, x0 + 12, y0 + 12, ammo.upper(), acol)
        sz = (e.get("bounds_rest_m") or {}).get("size", [0, 0, 0])
        _paste_text(canvas, (x0 + 10, y0 + r_img_h + 14), e["title"][:34], 1, TEXT_MAIN)
        _paste_text(canvas, (x0 + 10, y0 + r_img_h + 34), f"{e['triangles']} tris | 1f | H={sz[2]*100:.1f}cm", 1, acol)

    canvas.convert("RGB").save(out_path, quality=92)
    print(f"[render_gallery] Saved {out_path} ({total_w}x{total_h})")


def write_index_html(manifest: dict[str, Any], out_path: Path) -> None:
    entries: list[dict[str, Any]] = manifest["entries"]
    counts = manifest["counts"]
    cards_html: list[str] = []

    cat_meta = {
        "backpack": ("BACKPACK / RIG", "badge-backpack"),
        "pickup": ("ACTIVE PICKUP", "badge-pickup"),
        "casket": ("MUNITION CASKET", "badge-casket"),
        "round": ("LOOSE ROUND", "badge-round"),
    }

    for e in entries:
        eid = html.escape(str(e["id"]))
        cat = str(e["category"])
        badge_lbl, badge_cls = cat_meta.get(cat, (cat.upper(), "badge-pickup"))
        title = html.escape(str(e.get("title") or e.get("name") or eid))
        tris = int(e.get("triangles", 0))
        frames = int(e.get("frames", 1))
        sha_short = html.escape(str(e.get("md3_sha256", ""))[:12])
        skin_s = html.escape(str(e.get("skin", "")))
        tags = e.get("tags") or []
        rest_src = f"thumbs/{eid}_rest.jpg"
        alt_src = f"thumbs/{eid}_alt.jpg"
        sz = (e.get("bounds_rest_m") or {}).get("size", [0, 0, 0])
        pill = f"{frames}F ANIM" if frames > 1 else "1F STATIC"

        if eid == "trail_sack":
            detail = "<strong>Into the Radius Rig:</strong> Grab <code>tag_handle</code> (Z=+0.177m), 4&times;6 open pocket bay, right brass lantern hook, bottom grimoire dock, left doll clearance, rear-hinged unfolding floor map (0.22m travel)."
        elif eid == "bullet_pouch":
            detail = "<strong>Waist Cartridge Rig:</strong> 5 color-coded pockets left-to-right (Plain, Heavy, Cinder, Bile, Aether) with per-slot <code>tag_slot_*</code> sockets."
        elif cat == "casket":
            ammo = html.escape(str(e.get("ammo_type", "empty")).upper())
            detail = f"<strong>6-Round Divided Casket ({ammo}):</strong> Hinged lid opens f0&rarr;f12 (mot {float(e.get('motion_f0_f12_m', 0.0)):.3f}m) for pouring into belt purse or chambering."
        elif cat == "round":
            ammo = html.escape(str(e.get("ammo_type", "plain")).upper())
            detail = f"<strong>Loose Cartridge ({ammo}):</strong> Faceted hexagonal casing &amp; color-coded tip matching <code>tag_slot_{html.escape(str(e.get('ammo_type', 'plain')))}</code>."
        else:
            act = e.get("action")
            if act:
                detail = f"<strong>Action ({html.escape(str(act))}):</strong> Animated f0&rarr;f12 (mot {float(e.get('motion_f0_f12_m', 0.0)):.3f}m) &middot; tags: <code>{html.escape(', '.join(tags))}</code>."
            else:
                detail = f"<strong>Spatial Pickup:</strong> Grounded at z=0, pocket-ready silhouette &middot; tags: <code>{html.escape(', '.join(tags))}</code>."

        stats = f"{tris} tris &middot; {frames}f &middot; {sz[0]:.2f}&times;{sz[1]:.2f}&times;{sz[2]:.2f}m &middot; 256px RGB555"

        cards_html.append(
            f"""
            <article class="card" data-cat="{html.escape(cat)}">
              <div class="thumb-wrap">
                <img class="thumb" src="{rest_src}" data-rest="{rest_src}" data-alt="{alt_src}" alt="{title}" loading="lazy">
                <span class="badge {badge_cls}">{badge_lbl}</span>
                <span class="floor-pill">{pill}</span>
              </div>
              <div class="card-body">
                <h3>{title}</h3>
                <div class="stats">{stats}</div>
                <p class="note">{detail}</p>
                <div class="src">MD3: <code>{html.escape(str(e.get('model', '')))}</code> &middot; sha256 <code>{sha_short}</code><br>Skin: <code>{skin_s}</code></div>
              </div>
            </article>
            """
        )

    page = f"""<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Vesper Ossuary — Sega Saturn / PSX Backpack, Pickups, Caskets &amp; Rounds ({counts['total']} MD3s)</title>
<style>
  :root {{
    --bg:#0e1014; --card:#14171c; --border:#343c44; --brass:#dab266; --teal:#68c0b2; --blood:#cc4e48; --violet:#b88ce8; --text:#e8e4d8; --dim:#949ca6;
  }}
  * {{ box-sizing:border-box; }}
  body {{ margin:0; font-family:ui-monospace,SFMono-Regular,Menlo,Consolas,monospace; background:var(--bg); color:var(--text); }}
  header {{ padding:20px 28px; border-bottom:1px solid var(--border); background:#111419; display:flex; flex-wrap:wrap; gap:16px; align-items:center; justify-content:space-between; }}
  h1 {{ margin:0; font-size:1.25rem; color:var(--brass); letter-spacing:0.05em; }}
  .sub {{ color:var(--dim); font-size:0.82rem; margin-top:4px; }}
  .controls {{ display:flex; flex-wrap:wrap; gap:8px; align-items:center; }}
  button, a.btn {{ background:#1b2028; color:var(--text); border:1px solid var(--border); padding:7px 12px; border-radius:4px; cursor:pointer; font-family:inherit; font-size:0.82rem; text-decoration:none; }}
  button.active {{ border-color:var(--brass); color:var(--brass); background:#252119; }}
  a.btn-nav {{ border-color:var(--teal); color:var(--teal); }}
  a.btn-nav:hover {{ background:#162426; }}
  .sheets {{ padding:12px 28px; display:flex; flex-wrap:wrap; gap:10px; border-bottom:1px solid var(--border); background:#101318; align-items:center; }}
  .sheets a {{ color:var(--teal); text-decoration:none; font-size:0.84rem; border:1px solid var(--border); padding:5px 11px; border-radius:4px; }}
  .sheets a:hover {{ border-color:var(--brass); color:var(--brass); }}
  .itr-rules {{ margin:18px 28px 4px; padding:16px 20px; background:#12161d; border:1px solid var(--teal); border-radius:4px; }}
  .itr-rules h2 {{ margin:0 0 10px; font-size:0.95rem; color:var(--teal); letter-spacing:0.04em; }}
  .itr-grid {{ display:grid; grid-template-columns:repeat(auto-fit,minmax(260px,1fr)); gap:10px 18px; font-size:0.78rem; color:#d2cec2; line-height:1.42; }}
  .itr-grid strong {{ color:var(--brass); }}
  .filter-bar {{ padding:12px 28px; display:flex; flex-wrap:wrap; gap:8px; border-bottom:1px solid var(--border); background:#0f1217; margin-top:14px; }}
  main {{ padding:22px 28px; display:grid; grid-template-columns:repeat(auto-fill,minmax(290px,1fr)); gap:16px; }}
  .card {{ background:var(--card); border:1px solid var(--border); border-radius:4px; overflow:hidden; display:flex; flex-direction:column; }}
  .thumb-wrap {{ position:relative; background:#0b0d10; }}
  .thumb {{ width:100%; height:220px; object-fit:cover; display:block; image-rendering:pixelated; }}
  .badge {{ position:absolute; top:8px; left:8px; font-size:0.68rem; font-weight:700; padding:3px 7px; border-radius:2px; background:rgba(10,12,16,0.9); border:1px solid; }}
  .badge-backpack {{ color:var(--teal); border-color:var(--teal); }}
  .badge-pickup {{ color:var(--brass); border-color:var(--brass); }}
  .badge-casket {{ color:var(--blood); border-color:var(--blood); }}
  .badge-round {{ color:var(--violet); border-color:var(--violet); }}
  .floor-pill {{ position:absolute; top:8px; right:8px; font-size:0.68rem; padding:3px 7px; border-radius:2px; background:rgba(10,12,16,0.9); color:var(--text); border:1px solid var(--border); }}
  .card-body {{ padding:12px 14px 14px; display:flex; flex-direction:column; gap:6px; flex:1; }}
  .card-body h3 {{ margin:0; font-size:0.96rem; color:var(--text); }}
  .stats {{ font-size:0.76rem; color:var(--brass); }}
  .note {{ margin:0; font-size:0.76rem; color:#c8c4b8; line-height:1.38; }}
  .src {{ margin-top:auto; padding-top:8px; border-top:1px solid #262c34; font-size:0.70rem; color:var(--dim); word-break:break-all; }}
  code {{ color:#b8c4d0; }}
</style>
</head>
<body>
<header>
  <div>
    <h1>VESPER OSSUARY &mdash; SATURN / PSX BACKPACK, PICKUPS &amp; MUNITIONS</h1>
    <div class="sub">{counts['total']} angular low-poly MD3s ({counts['backpack']} Backpack/Belt &middot; {counts['pickup']} Active Pickups &middot; {counts['casket']} Munition Caskets &middot; {counts['round']} Loose Rounds) &middot; {counts['unique_skins']} RGB555 Bayer TGA skins &middot; zero spheres/cylinders</div>
  </div>
  <div class="controls">
    <button id="btnRest" class="active" onclick="setPose('rest')">Rest / Folded / Closed (f0)</button>
    <button id="btnAlt" onclick="setPose('alt')">Unfolded / Open / Action (f12)</button>
    <a class="btn btn-nav" href="../psx_props_armour/index.html">&larr; Armour, Chests &amp; Mimics (47 MD3s)</a>
    <a class="btn btn-nav" href="../cc0_enemy_roster_psx/index.html">&larr; PSX Enemy Roster (36 MD3s)</a>
  </div>
</header>
<div class="sheets">
  <a href="backpack_sheet.jpg" target="_blank">Contact Sheet: Trail Sack &amp; Belt Purse (2)</a>
  <a href="pickups_sheet.jpg" target="_blank">Contact Sheet: Pickups, Caskets &amp; Rounds (22)</a>
  <a href="manifest.json" target="_blank">manifest.json (24 MD3s)</a>
  <a href="DESIGN.md" target="_blank">DESIGN.md (Into the Radius Spatial Contract)</a>
</div>
<section class="itr-rules">
  <h2>INTO THE RADIUS SPATIAL VR INVENTORY RULES (TRAIL SACK + BELT PURSE)</h2>
  <div class="itr-grid">
    <div><strong>1. Over-Shoulder Grab:</strong> Reach over either shoulder and pull <code>tag_handle</code> (<code>Z = +0.177 m</code>, matching <code>player/trail-sack.glb</code>) to summon the Trail Sack suspended at chest height.</div>
    <div><strong>2. Unobstructed 4&times;6 Open Pocket Bay:</strong> Drop any active pickup, casket, or relic directly into the 24 spatial cells centered on <code>tag_pocket_center</code>. Zero lids or straps ever cross the front bay.</div>
    <div><strong>3. Rear-Hinged Floor Survey Map:</strong> Unfolding (<code>f0 &rarr; f12</code>, <code>0.22 m</code> travel) raises the inked dungeon map upright above the handle (<code>tag_map_panel</code>) while keeping the pocket bay 100% reachable.</div>
    <div><strong>4. Dedicated Peripheral Sockets:</strong> Clip the Pilgrim Lantern to the right-side brass bail hook (<code>tag_lantern_hook</code>), dock the Wake Register underneath (<code>tag_grimoire_dock</code>), and keep worn armour clear on the left (<code>tag_doll_zone</code>).</div>
    <div><strong>5. Five-Pocket Waist Belt Purse:</strong> Draw loose cartridges directly from the 5 color-coded hip pockets L&rarr;R (<code>plain</code>, <code>heavy</code>, <code>cinder</code>, <code>bile</code>, <code>aether</code>) or pour open 6-round Munition Caskets straight into matching slots.</div>
    <div><strong>6. Tactile Action Poses:</strong> Uncork the <code>mercy_phial</code>, lift the <code>pilgrim_lantern</code> shutter, open the <code>wake_register</code> V-spread, and hinge open all 6 <code>casket_*</code> boxes (<code>f0 &rarr; f12</code>).</div>
  </div>
</section>
<div class="filter-bar">
  <button class="cat-btn active" data-cat="all" onclick="filterCat('all')">All ({counts['total']})</button>
  <button class="cat-btn" data-cat="backpack" onclick="filterCat('backpack')">Backpack &amp; Belt ({counts['backpack']})</button>
  <button class="cat-btn" data-cat="pickup" onclick="filterCat('pickup')">Active Pickups ({counts['pickup']})</button>
  <button class="cat-btn" data-cat="casket" onclick="filterCat('casket')">Munition Caskets ({counts['casket']})</button>
  <button class="cat-btn" data-cat="round" onclick="filterCat('round')">Loose Rounds ({counts['round']})</button>
</div>
<main id="grid">
{''.join(cards_html)}
</main>
<script>
function setPose(mode) {{
  document.getElementById('btnRest').classList.toggle('active', mode === 'rest');
  document.getElementById('btnAlt').classList.toggle('active', mode === 'alt');
  document.querySelectorAll('img.thumb').forEach(img => {{
    img.src = mode === 'alt' ? img.dataset.alt : img.dataset.rest;
  }});
}}
function filterCat(cat) {{
  document.querySelectorAll('.cat-btn').forEach(b => b.classList.toggle('active', b.dataset.cat === cat));
  document.querySelectorAll('.card').forEach(c => {{
    c.style.display = (cat === 'all' || c.dataset.cat === cat) ? '' : 'none';
  }});
}}
</script>
</body>
</html>
"""
    out_path.write_text(page, encoding="utf-8")
    print(f"[render_gallery] Saved {out_path}")


def main() -> None:
    ap = argparse.ArgumentParser(description="Merge manifest and render Saturn/PSX backpack & pickups gallery")
    ap.add_argument("--dir", type=str, default=str(THIS_DIR), help="Backpack & pickups directory")
    args = ap.parse_args()

    base_dir = Path(args.dir).resolve()
    groups = load_all_metadata(base_dir)
    total = sum(len(v) for v in groups.values())
    if total != 24:
        raise SystemExit(f"Expected 24 metadata entries under {base_dir / 'meta'}, found {total}")

    manifest = write_manifest(groups, base_dir / "manifest.json")
    thumbs_dir = base_dir / "thumbs"
    thumbs_dir.mkdir(parents=True, exist_ok=True)
    tex_cache: dict[Path, np.ndarray] = {}

    render_backpack_sheet(groups["backpack"], base_dir, tex_cache, thumbs_dir, base_dir / "backpack_sheet.jpg")
    render_pickups_sheet(
        groups["pickup"],
        groups["casket"],
        groups["round"],
        base_dir,
        tex_cache,
        thumbs_dir,
        base_dir / "pickups_sheet.jpg",
    )
    write_index_html(manifest, base_dir / "index.html")


if __name__ == "__main__":
    main()
