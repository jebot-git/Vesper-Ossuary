#!/usr/bin/env python3
"""Sega Saturn / PSX Props & Armour Gallery Renderer and Manifest Publisher.

Merges all 47 MD3 metadata JSONs under `prototypes/psx_props_armour/meta/` into
`manifest.json` and renders:
  1. `armour_sheet.jpg`        - 6 armour sets x 4 modular pieces (24 tiles)
  2. `chests_mimics_sheet.jpg` - 8 floors x [Chest Closed f0, Chest Open f12, Mimic Revealed f20]
  3. `doppelgangers_sheet.jpg` - 7 armour-wearing doppelgangers (Rest f0 + Attack f20)
  4. `thumbs/*.jpg`            - Individual nearest-neighbor flat-shaded thumbnails
  5. `index.html`              - Interactive Saturn/PSX gallery linking back to
                                 `../cc0_enemy_roster_psx/index.html`

Usage:
    python3 prototypes/psx_props_armour/render_gallery.py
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
    BG_CELL,
    BG_PAGE,
    BORDER_COL,
    TEXT_DIM,
    TEXT_MAIN,
    _paste_text,
    rasterize_psx_enemy,
)

SET_ORDER = [
    "candle_novice",
    "gutter_lamplighter",
    "blind_suturer",
    "gate_custodian",
    "reliquary_escort",
    "moon_paladin",
]
SLOT_ORDER = ["head", "body", "arms", "legs"]
DOPPEL_ORDER = SET_ORDER + ["patchwork"]


def load_all_metadata(base_dir: Path) -> dict[str, list[dict[str, Any]]]:
    meta_dir = base_dir / "meta"
    armour: list[dict[str, Any]] = []
    chests: list[dict[str, Any]] = []
    mimics: list[dict[str, Any]] = []
    doppelgangers: list[dict[str, Any]] = []

    for mp in sorted(meta_dir.glob("*.json")):
        doc = json.loads(mp.read_text(encoding="utf-8"))
        mid = str(doc.get("id", ""))
        if mid.startswith("armour_"):
            doc["category"] = "armour"
            armour.append(doc)
        elif mid.startswith("chest_"):
            doc["category"] = "chest"
            chests.append(doc)
        elif mid.startswith("mimic_"):
            doc["category"] = "mimic"
            mimics.append(doc)
        elif mid.startswith("doppelganger_"):
            doc["category"] = "doppelganger"
            doppelgangers.append(doc)

    set_idx = {s: i for i, s in enumerate(SET_ORDER)}
    slot_idx = {s: i for i, s in enumerate(SLOT_ORDER)}
    dop_idx = {s: i for i, s in enumerate(DOPPEL_ORDER)}

    armour.sort(key=lambda e: (set_idx.get(str(e.get("set_id")), 99), slot_idx.get(str(e.get("slot")), 99), str(e["id"])))
    chests.sort(key=lambda e: (int(e.get("floor_num", 99)), str(e["id"])))
    mimics.sort(key=lambda e: (int(e.get("floor_num", 99)), str(e["id"])))
    doppelgangers.sort(key=lambda e: (dop_idx.get(str(e.get("variant")), 99), str(e["id"])))

    return {
        "armour": armour,
        "chests": chests,
        "mimics": mimics,
        "doppelgangers": doppelgangers,
    }


def write_manifest(groups: dict[str, list[dict[str, Any]]], out_path: Path) -> dict[str, Any]:
    all_entries = (
        groups["armour"]
        + groups["chests"]
        + groups["mimics"]
        + groups["doppelgangers"]
    )
    skins_used: set[str] = set()
    for e in all_entries:
        if e.get("skin"):
            skins_used.add(str(e["skin"]))
        for s in e.get("skins") or []:
            skins_used.add(str(s))

    manifest = {
        "schema_version": 1,
        "style": "saturn_psx_angular",
        "counts": {
            "total": len(all_entries),
            "armour": len(groups["armour"]),
            "chests": len(groups["chests"]),
            "mimics": len(groups["mimics"]),
            "doppelgangers": len(groups["doppelgangers"]),
            "unique_skins": len(skins_used),
        },
        "sheets": {
            "armour": "armour_sheet.jpg",
            "chests_mimics": "chests_mimics_sheet.jpg",
            "doppelgangers": "doppelgangers_sheet.jpg",
        },
        "entries": all_entries,
    }
    out_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"[render_gallery] Saved {out_path} ({len(all_entries)} entries)")
    return manifest


def render_armour_sheet(
    armour_entries: list[dict[str, Any]],
    base_dir: Path,
    tex_cache: dict[Path, np.ndarray],
    thumbs_dir: Path,
    out_path: Path,
) -> None:
    by_set: dict[str, list[dict[str, Any]]] = {}
    for e in armour_entries:
        by_set.setdefault(str(e["set_id"]), []).append(e)

    ordered_sets = [s for s in SET_ORDER if s in by_set]
    cols = 4
    cell_w, cell_h = 280, 270
    img_w, img_h = 264, 206
    pad_x, pad_y = 14, 12
    header_h = 80
    row_hdr_h = 30

    total_w = pad_x + cols * (cell_w + pad_x)
    total_h = header_h + pad_y + len(ordered_sets) * (row_hdr_h + cell_h + pad_y)

    canvas = Image.new("RGBA", (total_w, total_h), BG_PAGE + (255,))
    draw = ImageDraw.Draw(canvas)

    _paste_text(canvas, (pad_x, 14), "VESPER OSSUARY - SATURN / PSX MODULAR ARMOUR SETS (24 MD3S)", 2, ACCENT_BRASS)
    _paste_text(
        canvas,
        (pad_x, 46),
        "6 armour sets x 4 slots (Head, Body, Arms, Legs) | 104-164 tris | flat-faceted angular polyhedra | 256px RGB555 Bayer TGA",
        1,
        TEXT_DIM,
    )
    draw.line([(pad_x, header_h - 6), (total_w - pad_x, header_h - 6)], fill=BORDER_COL, width=2)

    y_cur = header_h + 6
    for sid in ordered_sets:
        items = by_set[sid]
        set_name = str(items[0].get("set_name", sid)).upper()
        wclass = str(items[0].get("weight_class", "")).upper()
        set_tris = sum(int(x.get("triangles", 0)) for x in items)

        draw.rectangle([pad_x, y_cur, total_w - pad_x, y_cur + row_hdr_h - 4], fill=(24, 29, 36, 255), outline=BORDER_COL)
        _paste_text(canvas, (pad_x + 10, y_cur + 6), f"{set_name}  [{wclass}]  ({set_tris} TRIS TOTAL)", 2, ACCENT_TEAL)
        y_cur += row_hdr_h

        for c, e in enumerate(items[:4]):
            x0 = pad_x + c * (cell_w + pad_x)
            y0 = y_cur
            draw.rectangle([x0, y0, x0 + cell_w, y0 + cell_h], fill=BG_CARD + (255,), outline=BORDER_COL, width=1)

            doc = read_md3(base_dir / e["model"], frame=0)
            ren = rasterize_psx_enemy(
                doc, base_dir, tex_cache, width=img_w, height=img_h, yaw_deg=-32.0, pitch_deg=15.0
            )
            canvas.paste(ren.convert("RGBA"), (x0 + 8, y0 + 8))
            ren.save(thumbs_dir / f"{e['id']}_rest.jpg", quality=92)

            slot = str(e.get("slot", "")).upper()
            draw.rectangle([x0 + 12, y0 + 12, x0 + 62, y0 + 28], fill=(10, 12, 16, 225), outline=ACCENT_BRASS)
            _paste_text(canvas, (x0 + 17, y0 + 15), slot, 1, ACCENT_BRASS)

            sz = (e.get("bounds_rest_m") or {}).get("size", [0, 0, 0])
            tris = int(e.get("triangles", 0))
            _paste_text(canvas, (x0 + 10, y0 + img_h + 14), f"{e.get('set_name', sid)} - {slot.title()}", 1, TEXT_MAIN)
            _paste_text(
                canvas,
                (x0 + 10, y0 + img_h + 32),
                f"{tris} tris | H={sz[2]:.2f}m | z_wear={e.get('wear_z_offset_m', 0.0):.2f}m",
                1,
                ACCENT_BRASS,
            )

        y_cur += cell_h + pad_y

    canvas.convert("RGB").save(out_path, quality=92)
    print(f"[render_gallery] Saved {out_path} ({total_w}x{total_h})")


def render_chests_mimics_sheet(
    chests: list[dict[str, Any]],
    mimics: list[dict[str, Any]],
    base_dir: Path,
    tex_cache: dict[Path, np.ndarray],
    thumbs_dir: Path,
    out_path: Path,
) -> None:
    mimic_by_floor = {int(m["floor_num"]): m for m in mimics}
    cols = 3  # Chest Closed f0, Chest Open f12, Mimic Revealed f20
    cell_w, cell_h = 330, 274
    img_w, img_h = 314, 212
    pad_x, pad_y = 14, 12
    header_h = 80
    row_hdr_h = 30

    total_w = pad_x + cols * (cell_w + pad_x)
    total_h = header_h + pad_y + len(chests) * (row_hdr_h + cell_h + pad_y)

    canvas = Image.new("RGBA", (total_w, total_h), BG_PAGE + (255,))
    draw = ImageDraw.Draw(canvas)

    _paste_text(canvas, (pad_x, 14), "VESPER OSSUARY - SATURN / PSX FLOOR CHESTS & MIMICS (16 MD3S)", 2, ACCENT_BRASS)
    _paste_text(
        canvas,
        (pad_x, 46),
        "8 floors x [Chest Closed f0 | Chest Open f12 | Mimic Revealed f20] | exact disguise geometry | 256px RGB555 Bayer TGA",
        1,
        TEXT_DIM,
    )
    draw.line([(pad_x, header_h - 6), (total_w - pad_x, header_h - 6)], fill=BORDER_COL, width=2)

    y_cur = header_h + 6
    for ch in chests:
        fnum = int(ch["floor_num"])
        mi = mimic_by_floor[fnum]
        district = str(ch.get("district", "")).upper()
        cname = str(ch.get("name", ch["id"]))
        mname = str(mi.get("name", mi["id"]))

        draw.rectangle([pad_x, y_cur, total_w - pad_x, y_cur + row_hdr_h - 4], fill=(24, 29, 36, 255), outline=BORDER_COL)
        _paste_text(
            canvas,
            (pad_x + 10, y_cur + 6),
            f"FLOOR {fnum}: {district}  -  {cname.upper()}",
            2,
            ACCENT_TEAL,
        )
        y_cur += row_hdr_h

        # Also save mimic disguised f0 thumb for the interactive gallery toggle
        mi_doc0 = read_md3(base_dir / mi["model"], frame=0)
        mi_ren0 = rasterize_psx_enemy(
            mi_doc0, base_dir, tex_cache, width=img_w, height=img_h, yaw_deg=-34.0, pitch_deg=16.0
        )
        mi_ren0.save(thumbs_dir / f"{mi['id']}_rest.jpg", quality=92)

        panels = [
            (
                ch,
                0,
                "CHEST CLOSED (F0)",
                ACCENT_BRASS,
                f"{cname} | {ch['triangles']} tris | 24f",
                f"H={ch['validation']['height_m']:.2f}m | z_min=0.00m | closed",
                f"{ch['id']}_rest.jpg",
            ),
            (
                ch,
                12,
                "CHEST OPEN (F12)",
                ACCENT_TEAL,
                f"{cname} | lid open ~82 deg",
                f"tags: origin, lid, loot | {ch['triangles']} tris",
                f"{ch['id']}_open.jpg",
            ),
            (
                mi,
                20,
                "MIMIC REVEALED (F20)",
                ACCENT_BLOOD,
                f"{mname} | {mi['triangles']} tris | {mi.get('leg_count', 4)} legs",
                f"36f @ 15fps | lunge peak f20 | z_min=0.00m",
                f"{mi['id']}_attack.jpg",
            ),
        ]

        for c, (entry, fidx, badge, bcol, line1, line2, thumb_name) in enumerate(panels):
            x0 = pad_x + c * (cell_w + pad_x)
            y0 = y_cur
            draw.rectangle([x0, y0, x0 + cell_w, y0 + cell_h], fill=BG_CARD + (255,), outline=BORDER_COL, width=1)

            doc = read_md3(base_dir / entry["model"], frame=fidx)
            ren = rasterize_psx_enemy(
                doc, base_dir, tex_cache, width=img_w, height=img_h, yaw_deg=-34.0, pitch_deg=16.0
            )
            canvas.paste(ren.convert("RGBA"), (x0 + 8, y0 + 8))
            ren.save(thumbs_dir / thumb_name, quality=92)

            bw = len(badge) * 6 + 14
            draw.rectangle([x0 + 12, y0 + 12, x0 + 12 + bw, y0 + 28], fill=(10, 12, 16, 225), outline=bcol)
            _paste_text(canvas, (x0 + 17, y0 + 15), badge, 1, bcol)

            _paste_text(canvas, (x0 + 10, y0 + img_h + 14), line1[:46], 1, TEXT_MAIN)
            _paste_text(canvas, (x0 + 10, y0 + img_h + 32), line2[:48], 1, bcol)

        y_cur += cell_h + pad_y

    canvas.convert("RGB").save(out_path, quality=92)
    print(f"[render_gallery] Saved {out_path} ({total_w}x{total_h})")


def render_doppelgangers_sheet(
    doppelgangers: list[dict[str, Any]],
    base_dir: Path,
    tex_cache: dict[Path, np.ndarray],
    thumbs_dir: Path,
    out_path: Path,
) -> None:
    # 2 doppelgangers per row; each card displays [Rest f0 | Attack f20] side-by-side
    pair_cols = 2
    img_w, img_h = 264, 240
    inner_gap = 8
    card_w = img_w * 2 + inner_gap + 16
    card_h = img_h + 68
    pad_x, pad_y = 16, 14
    header_h = 84

    rows = (len(doppelgangers) + pair_cols - 1) // pair_cols
    total_w = pad_x + pair_cols * (card_w + pad_x)
    total_h = header_h + pad_y + rows * (card_h + pad_y)

    canvas = Image.new("RGBA", (total_w, total_h), BG_PAGE + (255,))
    draw = ImageDraw.Draw(canvas)

    _paste_text(canvas, (pad_x, 14), "VESPER OSSUARY - SATURN / PSX ARMOUR-WEARING DOPPELGANGERS (7 MD3S)", 2, ACCENT_BRASS)
    _paste_text(
        canvas,
        (pad_x, 48),
        "6 full-set loadouts + 1 Patchwork mix | Rest (f0) vs Attack Strike Peak (f20) | 760-832 tris | exact modular armour geometry",
        1,
        TEXT_DIM,
    )
    draw.line([(pad_x, header_h - 6), (total_w - pad_x, header_h - 6)], fill=BORDER_COL, width=2)

    for idx, e in enumerate(doppelgangers):
        r = idx // pair_cols
        c = idx % pair_cols
        x0 = pad_x + c * (card_w + pad_x)
        y0 = header_h + pad_y + r * (card_h + pad_y)

        draw.rectangle([x0, y0, x0 + card_w, y0 + card_h], fill=BG_CARD + (255,), outline=BORDER_COL, width=1)

        doc0 = read_md3(base_dir / e["model"], frame=0)
        doc20 = read_md3(base_dir / e["model"], frame=20)
        ren0 = rasterize_psx_enemy(doc0, base_dir, tex_cache, width=img_w, height=img_h, yaw_deg=-34.0, pitch_deg=12.0)
        ren20 = rasterize_psx_enemy(doc20, base_dir, tex_cache, width=img_w, height=img_h, yaw_deg=-34.0, pitch_deg=12.0)

        ren0.save(thumbs_dir / f"{e['id']}_rest.jpg", quality=92)
        ren20.save(thumbs_dir / f"{e['id']}_attack.jpg", quality=92)

        canvas.paste(ren0.convert("RGBA"), (x0 + 8, y0 + 8))
        canvas.paste(ren20.convert("RGBA"), (x0 + 8 + img_w + inner_gap, y0 + 8))

        draw.rectangle([x0 + 12, y0 + 12, x0 + 84, y0 + 28], fill=(10, 12, 16, 225), outline=ACCENT_TEAL)
        _paste_text(canvas, (x0 + 17, y0 + 15), "REST (F0)", 1, ACCENT_TEAL)

        rx = x0 + 8 + img_w + inner_gap
        draw.rectangle([rx + 4, y0 + 12, rx + 96, y0 + 28], fill=(10, 12, 16, 225), outline=ACCENT_BLOOD)
        _paste_text(canvas, (rx + 9, y0 + 15), "STRIKE (F20)", 1, ACCENT_BLOOD)

        name = str(e.get("name", e["id"]))
        h_m = float((e.get("validation") or {}).get("height_m", e.get("target_height_m", 1.8)))
        tris = int(e.get("triangles", 0))
        surfs = int(e.get("surfaces", 2))
        lo = e.get("armour_loadout") or {}
        if len(set(lo.values())) == 1:
            lo_str = f"Full Set: {next(iter(lo.values()))}"
        else:
            lo_str = " / ".join(f"{k[0].upper()}:{v}" for k, v in lo.items())

        _paste_text(canvas, (x0 + 10, y0 + img_h + 14), f"{name}  |  {tris} tris  |  {surfs} surfaces  |  H={h_m:.2f}m", 1, TEXT_MAIN)
        _paste_text(canvas, (x0 + 10, y0 + img_h + 34), f"Loadout: {lo_str}", 1, ACCENT_BRASS)

    canvas.convert("RGB").save(out_path, quality=92)
    print(f"[render_gallery] Saved {out_path} ({total_w}x{total_h})")


def write_index_html(manifest: dict[str, Any], out_path: Path) -> None:
    entries: list[dict[str, Any]] = manifest["entries"]
    counts = manifest["counts"]
    cards_html: list[str] = []

    for e in entries:
        eid = html.escape(str(e["id"]))
        cat = str(e["category"])
        tris = int(e.get("triangles", 0))
        frames = int(e.get("frames", 1))
        surfs = int(e.get("surfaces", 1))
        sha_short = html.escape(str(e.get("md3_sha256", ""))[:12])

        if cat == "armour":
            title = html.escape(f"{e.get('set_name', '')} — {str(e.get('slot', '')).title()}")
            badge = html.escape(str(e.get("slot", "ARMOUR")).upper())
            badge_cls = "badge-armour"
            pill = html.escape(str(e.get("weight_class", "armour")).upper())
            rest_src = f"thumbs/{eid}_rest.jpg"
            alt_src = rest_src
            sz = (e.get("bounds_rest_m") or {}).get("size", [0, 0, 0])
            stats = f"{tris} tris &middot; 1f static &middot; H={sz[2]:.2f}m &middot; 256px RGB555"
            detail = f"<strong>Set:</strong> {html.escape(str(e.get('set_name', '')))} ({html.escape(str(e.get('weight_class', '')))}) &middot; <strong>Wear Z:</strong> {float(e.get('wear_z_offset_m', 0.0)):.2f}m"
            skin_s = html.escape(str(e.get("skin", "")))
        elif cat == "chest":
            title = html.escape(str(e.get("name", eid)))
            badge = "CHEST"
            badge_cls = "badge-chest"
            pill = html.escape(f"Floor {e.get('floor_num', '')}")
            rest_src = f"thumbs/{eid}_rest.jpg"
            alt_src = f"thumbs/{eid}_open.jpg"
            h_m = float((e.get("validation") or {}).get("height_m", 0.65))
            stats = f"{tris} tris &middot; {frames}f @ 15fps &middot; H={h_m:.2f}m &middot; 256px RGB555"
            detail = f"<strong>{html.escape(str(e.get('district', '')))}:</strong> {html.escape(str(e.get('theme', '')))}"
            skin_s = html.escape(str(e.get("skin", "")))
        elif cat == "mimic":
            title = html.escape(str(e.get("name", eid)))
            badge = "MIMIC"
            badge_cls = "badge-mimic"
            pill = html.escape(f"Floor {e.get('floor_num', '')}")
            rest_src = f"thumbs/{eid}_rest.jpg"
            alt_src = f"thumbs/{eid}_attack.jpg"
            h_m = float((e.get("validation") or {}).get("height_m", 0.65))
            stats = f"{tris} tris &middot; {frames}f @ 15fps &middot; {e.get('leg_count', 4)} legs &middot; H={h_m:.2f}m"
            detail = f"<strong>Disguise:</strong> {html.escape(str(e.get('paired_id', '')))} ({html.escape(str(e.get('district', '')))})"
            skin_s = html.escape(str(e.get("skin", "")))
        else:
            title = html.escape(str(e.get("name", eid)))
            badge = "DOPPELGANGER"
            badge_cls = "badge-doppel"
            pill = f"{surfs} SURFS"
            rest_src = f"thumbs/{eid}_rest.jpg"
            alt_src = f"thumbs/{eid}_attack.jpg"
            h_m = float((e.get("validation") or {}).get("height_m", 1.85))
            stats = f"{tris} tris &middot; {frames}f @ 15fps &middot; H={h_m:.2f}m &middot; {surfs} surfaces"
            lo = e.get("armour_loadout") or {}
            lo_str = ", ".join(f"{k}={v}" for k, v in lo.items())
            detail = f"<strong>Armour Loadout:</strong> {html.escape(lo_str)}"
            skin_s = html.escape(", ".join(e.get("skins") or []))

        cards_html.append(
            f"""
            <article class="card" data-cat="{html.escape(cat)}">
              <div class="thumb-wrap">
                <img class="thumb" src="{rest_src}" data-rest="{rest_src}" data-alt="{alt_src}" alt="{title}" loading="lazy">
                <span class="badge {badge_cls}">{badge}</span>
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
<title>Vesper Ossuary — Sega Saturn / PSX Armour, Chests, Mimics &amp; Doppelgangers ({counts['total']} MD3s)</title>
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
  a.btn-back {{ border-color:var(--teal); color:var(--teal); }}
  a.btn-back:hover {{ background:#162426; }}
  .sheets {{ padding:12px 28px; display:flex; flex-wrap:wrap; gap:10px; border-bottom:1px solid var(--border); background:#101318; align-items:center; }}
  .sheets a {{ color:var(--teal); text-decoration:none; font-size:0.84rem; border:1px solid var(--border); padding:5px 11px; border-radius:4px; }}
  .sheets a:hover {{ border-color:var(--brass); color:var(--brass); }}
  .filter-bar {{ padding:12px 28px; display:flex; flex-wrap:wrap; gap:8px; border-bottom:1px solid var(--border); background:#0f1217; }}
  main {{ padding:22px 28px; display:grid; grid-template-columns:repeat(auto-fill,minmax(300px,1fr)); gap:16px; }}
  .card {{ background:var(--card); border:1px solid var(--border); border-radius:4px; overflow:hidden; display:flex; flex-direction:column; }}
  .thumb-wrap {{ position:relative; background:#0b0d10; }}
  .thumb {{ width:100%; height:226px; object-fit:cover; display:block; image-rendering:pixelated; }}
  .badge {{ position:absolute; top:8px; left:8px; font-size:0.68rem; font-weight:700; padding:3px 7px; border-radius:2px; background:rgba(10,12,16,0.9); border:1px solid; }}
  .badge-armour {{ color:var(--brass); border-color:var(--brass); }}
  .badge-chest {{ color:var(--teal); border-color:var(--teal); }}
  .badge-mimic {{ color:var(--blood); border-color:var(--blood); }}
  .badge-doppel {{ color:var(--violet); border-color:var(--violet); }}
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
    <h1>VESPER OSSUARY &mdash; SATURN / PSX PROPS, ARMOUR &amp; DOPPELGANGERS</h1>
    <div class="sub">{counts['total']} angular low-poly MD3s ({counts['armour']} Armour &middot; {counts['chests']} Chests &middot; {counts['mimics']} Mimics &middot; {counts['doppelgangers']} Doppelgangers) &middot; {counts['unique_skins']} RGB555 Bayer TGA skins &middot; zero spheres/cylinders</div>
  </div>
  <div class="controls">
    <button id="btnRest" class="active" onclick="setPose('rest')">Rest / Closed / Disguised (f0)</button>
    <button id="btnAlt" onclick="setPose('alt')">Open / Revealed / Attack (f12 / f20)</button>
    <a class="btn btn-back" href="../cc0_enemy_roster_psx/index.html">&larr; PSX Enemy Roster (36 MD3s)</a>
  </div>
</header>
<div class="sheets">
  <a href="armour_sheet.jpg" target="_blank">Contact Sheet: Modular Armour (24)</a>
  <a href="chests_mimics_sheet.jpg" target="_blank">Contact Sheet: Floor Chests &amp; Mimics (16)</a>
  <a href="doppelgangers_sheet.jpg" target="_blank">Contact Sheet: Armoured Doppelgangers (7)</a>
  <a href="manifest.json" target="_blank">manifest.json (47 MD3s)</a>
</div>
<div class="filter-bar">
  <button class="cat-btn active" data-cat="all" onclick="filterCat('all')">All ({counts['total']})</button>
  <button class="cat-btn" data-cat="armour" onclick="filterCat('armour')">Modular Armour ({counts['armour']})</button>
  <button class="cat-btn" data-cat="chest" onclick="filterCat('chest')">Floor Chests ({counts['chests']})</button>
  <button class="cat-btn" data-cat="mimic" onclick="filterCat('mimic')">Floor Mimics ({counts['mimics']})</button>
  <button class="cat-btn" data-cat="doppelganger" onclick="filterCat('doppelganger')">Doppelgangers ({counts['doppelgangers']})</button>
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
    ap = argparse.ArgumentParser(description="Merge manifest and render Saturn/PSX props & armour gallery")
    ap.add_argument("--dir", type=str, default=str(THIS_DIR), help="Props/armour directory")
    args = ap.parse_args()

    base_dir = Path(args.dir).resolve()
    groups = load_all_metadata(base_dir)
    total = sum(len(v) for v in groups.values())
    if total != 47:
        raise SystemExit(f"Expected 47 metadata entries under {base_dir / 'meta'}, found {total}")

    manifest = write_manifest(groups, base_dir / "manifest.json")
    thumbs_dir = base_dir / "thumbs"
    thumbs_dir.mkdir(parents=True, exist_ok=True)
    tex_cache: dict[Path, np.ndarray] = {}

    render_armour_sheet(groups["armour"], base_dir, tex_cache, thumbs_dir, base_dir / "armour_sheet.jpg")
    render_chests_mimics_sheet(
        groups["chests"], groups["mimics"], base_dir, tex_cache, thumbs_dir, base_dir / "chests_mimics_sheet.jpg"
    )
    render_doppelgangers_sheet(
        groups["doppelgangers"], base_dir, tex_cache, thumbs_dir, base_dir / "doppelgangers_sheet.jpg"
    )
    write_index_html(manifest, base_dir / "index.html")


if __name__ == "__main__":
    main()
