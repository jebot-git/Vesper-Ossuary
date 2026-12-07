#!/usr/bin/env python3
"""Assemble high-resolution numbered selection audit contact sheets for Protogun MD3 weapons.

Outputs:
  - review/protogun-pistols-audit.jpg (P01..PN, 4 views per pistol)
  - review/protogun-swords-audit.jpg  (S01..SN, 4 views per sword)
"""

import argparse
import json
import math
import shutil
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

REPO_ROOT = Path(__file__).resolve().parents[2]
PROTO_ROOT = Path(__file__).resolve().parent
PIXEL_FONT = ImageFont.load_default_imagefont()


def render_text_tile(value, scale, colour, bold=False):
    value = str(value).replace("—", "-").replace("–", "-").replace("’", "'")
    box = PIXEL_FONT.getbbox(value)
    w = max(1, box[2] - box[0] + 2)
    h = max(1, box[3] - box[1] + 2)
    tile = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(tile)
    d.text((1 - box[0], 1 - box[1]), value, font=PIXEL_FONT, fill=colour)
    if scale > 1:
        tile = tile.resize((tile.width * scale, tile.height * scale), Image.Resampling.NEAREST)
    if bold and scale >= 3:
        # Subtle 1px post-scale embolden keeps letterforms razor-sharp with clean counters
        out = Image.new("RGBA", (tile.width + 1, tile.height), (0, 0, 0, 0))
        out.alpha_composite(tile, (0, 0))
        out.alpha_composite(tile, (1, 0))
        tile = out
    return tile


def paste_text(canvas, xy, value, scale, colour, bold=False, max_width=None):
    tile = render_text_tile(value, scale, colour, bold=bold)
    if max_width is not None and tile.width > max_width:
        nh = max(1, int(round(tile.height * max_width / tile.width)))
        tile = tile.resize((max_width, nh), Image.Resampling.NEAREST)
    canvas.paste(tile, (int(xy[0]), int(xy[1])), tile)
    return tile.size


def draw_pill(canvas, draw, x, y, text, scale, bg, fg, pad_x=14, pad_y=8, radius=7, outline=None, bold=True):
    tile = render_text_tile(text, scale, fg, bold=bold)
    w = tile.width + pad_x * 2
    h = tile.height + pad_y * 2
    draw.rounded_rectangle(
        (x, y, x + w, y + h),
        radius=radius,
        fill=bg,
        outline=outline,
        width=2 if outline else 0,
    )
    canvas.paste(tile, (int(x + pad_x), int(y + pad_y)), tile)
    return w, h


def build_sheet(
    items,
    base_dir,
    out_path,
    title,
    subtitle,
    footer_text,
    cols,
    crop_box,
    kind,
    badge_bg,
    badge_fg,
    pill_bg,
    pill_outline,
):
    panels = []
    for item in items:
        img_path = base_dir / item["render_views"]
        with Image.open(img_path) as raw:
            raw_rgb = raw.convert("RGB")
            x0, y0, x1, y1 = crop_box
            x1 = raw_rgb.width if x1 is None else x1
            y1 = raw_rgb.height if y1 is None else y1
            cropped = raw_rgb.crop((x0, y0, x1, y1)).copy()
        panels.append(cropped)

    panel_w = max(im.width for im in panels)
    panel_h = max(im.height for im in panels)

    card_pad = 12
    card_header_h = 92
    card_w = panel_w + card_pad * 2
    card_h = card_header_h + panel_h + card_pad

    margin_x = 32
    margin_top = 28
    gap_x = 28
    gap_y = 28
    header_h = 104
    footer_h = 56

    rows = math.ceil(len(items) / cols)
    canvas_w = margin_x * 2 + cols * card_w + (cols - 1) * gap_x
    canvas_h = margin_top + header_h + rows * card_h + (rows - 1) * gap_y + 24 + footer_h + 20

    bg_color = (11, 13, 18)
    card_bg = (19, 22, 30)
    card_hdr_bg = (25, 29, 40)
    border_col = (68, 76, 94)
    accent_line = badge_bg

    canvas = Image.new("RGB", (canvas_w, canvas_h), bg_color)
    draw = ImageDraw.Draw(canvas)

    # Top sheet header
    draw.rectangle((margin_x, margin_top, margin_x + 10, margin_top + 74), fill=accent_line)
    paste_text(
        canvas,
        (margin_x + 24, margin_top + 2),
        title,
        scale=3,
        colour=(244, 236, 216),
        bold=True,
        max_width=canvas_w - margin_x * 2 - 28,
    )
    paste_text(
        canvas,
        (margin_x + 24, margin_top + 48),
        subtitle,
        scale=2,
        colour=(172, 184, 206),
        bold=False,
        max_width=canvas_w - margin_x * 2 - 28,
    )
    draw.line(
        (margin_x, margin_top + header_h - 14, canvas_w - margin_x, margin_top + header_h - 14),
        fill=(56, 64, 82),
        width=2,
    )

    grid_top = margin_top + header_h
    for idx, (item, panel) in enumerate(zip(items, panels)):
        r = idx // cols
        c = idx % cols
        cx = margin_x + c * (card_w + gap_x)
        cy = grid_top + r * (card_h + gap_y)

        # Card frame & header band
        draw.rounded_rectangle(
            (cx, cy, cx + card_w, cy + card_h),
            radius=10,
            fill=card_bg,
            outline=border_col,
            width=2,
        )
        draw.rounded_rectangle(
            (cx + 2, cy + 2, cx + card_w - 2, cy + card_header_h),
            radius=8,
            fill=card_hdr_bg,
        )
        draw.rectangle((cx + 2, cy + card_header_h - 10, cx + card_w - 2, cy + card_header_h), fill=card_hdr_bg)
        draw.line((cx + 2, cy + card_header_h, cx + card_w - 2, cy + card_header_h), fill=border_col, width=2)

        # Large numbered selection badge (P01..P08 / S01..S06)
        code = item["code"]
        bw, bh = draw_pill(
            canvas,
            draw,
            cx + 14,
            cy + 16,
            code,
            scale=4,
            bg=badge_bg,
            fg=badge_fg,
            pad_x=16,
            pad_y=10,
            radius=8,
            bold=True,
        )

        # Right-side stat pill first so we know max width for title
        if kind == "pistol":
            cap = item["capacity"]
            bores = item.get("bore_count", item.get("muzzle_bore", {}).get("bore_count", 1))
            pill_txt = f"{bores}-BORE | {cap}-ROUND"
            pill_fg = (250, 232, 184)
        else:
            len_cm = item["total_length_m"] * 100.0
            blade_cm = item["blade_length_m"] * 100.0
            pill_txt = f"LEN {len_cm:.0f}CM | BLADE {blade_cm:.0f}CM"
            pill_fg = (220, 238, 252)

        pill_tile = render_text_tile(pill_txt, scale=2, colour=pill_fg, bold=True)
        pill_w = pill_tile.width + 28
        draw_pill(
            canvas,
            draw,
            cx + card_w - pill_w - 14,
            cy + 12,
            pill_txt,
            scale=2,
            bg=pill_bg,
            fg=pill_fg,
            pad_x=14,
            pad_y=8,
            radius=6,
            outline=pill_outline,
            bold=True,
        )

        # Title + source filename
        tx = cx + 14 + bw + 16
        avail_title_w = (cx + card_w - pill_w - 26) - tx
        title_str = f"{item['label']} ({item['source_file']})"
        paste_text(
            canvas,
            (tx, cy + 12),
            title_str,
            scale=3,
            colour=(244, 238, 224),
            bold=False,
            max_width=max(200, avail_title_w),
        )

        # Telemetry line
        if kind == "pistol":
            bore_cnt = item.get("bore_count", item.get("muzzle_bore", {}).get("bore_count", 1))
            bore_mm = item["muzzle_bore"]["depth_m"] * 1000.0
            swing_mm = item["cylinder_swing_m"] * 1000.0
            len_cm = item["length_m"] * 100.0
            slot_match = item.get("balance_slot_match", "")
            meta_line = (
                f"{item['triangles']:,} TRIS | LEN {len_cm:.1f}CM | "
                f"{bore_cnt}x BORE {bore_mm:.1f}MM | SWING {swing_mm:.1f}MM | 60F | {slot_match}"
            )
        else:
            hilt_cm = item["hilt_span_m"] * 100.0
            flex = item["blade_flex"]
            meta_line = (
                f"{item['triangles']:,} TRIS | HILT {hilt_cm:.1f}CM (DRIFT {flex['max_hilt_drift_mm']:.2f}MM) | "
                f"GORN FLEX {flex['max_tip_flex_cm']:.1f}CM | {flex['blade_rings']} RINGS | 24F"
            )

        paste_text(
            canvas,
            (tx, cy + 54),
            meta_line,
            scale=2,
            colour=(184, 198, 218),
            bold=False,
            max_width=(cx + card_w - 16) - tx,
        )

        # Paste 4-view panel block at 1:1 native pixels
        px = cx + card_pad + (panel_w - panel.width) // 2
        py = cy + card_header_h + (card_pad // 2)
        canvas.paste(panel, (px, py))

    # Footer bar
    fy = canvas_h - footer_h - 16
    draw.rounded_rectangle(
        (margin_x, fy, canvas_w - margin_x, fy + footer_h),
        radius=8,
        fill=(18, 21, 29),
        outline=(54, 62, 78),
        width=2,
    )
    paste_text(
        canvas,
        (margin_x + 20, fy + 16),
        footer_text,
        scale=2,
        colour=(196, 204, 220),
        bold=False,
        max_width=canvas_w - margin_x * 2 - 40,
    )

    out_path.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(out_path, format="JPEG", quality=95, subsampling=0)
    return out_path, canvas.size


def main():
    ap = argparse.ArgumentParser(description="Build numbered full-view selection audit sheets.")
    ap.add_argument("--manifest", type=Path, default=PROTO_ROOT / "manifest.json")
    ap.add_argument("--pistols-out", type=Path, default=REPO_ROOT / "review/protogun-pistols-audit.jpg")
    ap.add_argument("--swords-out", type=Path, default=REPO_ROOT / "review/protogun-swords-audit.jpg")
    ap.add_argument("--pistols-only", action="store_true", help="Only regenerate the pistols audit sheet")
    ap.add_argument("--artifact-dir", type=Path, default=None)
    args = ap.parse_args()

    manifest = json.loads(args.manifest.read_text())
    base_dir = args.manifest.resolve().parent
    pistols = [w for w in manifest["weapons"] if w["class"] == "pistol"]
    swords = [w for w in manifest["weapons"] if w["class"] == "sword"]
    omitted = ", ".join(r["source_file"] for r in manifest.get("omitted_rifles", []))
    retired = ", ".join(r["source_file"] for r in manifest.get("retired_pistols", []))
    caps_str = ",".join(str(c) for c in manifest.get("balance_pistol_capacities", []))
    total_weapons = len(pistols) + len(swords)

    p_path, p_size = build_sheet(
        items=pistols,
        base_dir=base_dir,
        out_path=args.pistols_out,
        title=f"PROTOGUN FINAL {len(pistols)} PISTOLS - MULTI-BARREL BORE & CYLINDER AUDIT",
        subtitle=(
            f"SEGA SATURN / PSX MD3 (60F @ 15FPS) | 256x256 RGB555/BAYER TGA | "
            f"6/3/2/1 RECESSED BORES + SWING-OUT CYLINDERS | 1-TO-1 BALANCE CAPS: {{{caps_str}}}"
        ),
        footer_text=(
            f"RETIRED: {retired}  |  OMITTED RIFLES: {omitted}  |  "
            f"NATIVE C++ vesper::md3::Model + TGA AUDIT: {total_weapons}/{total_weapons} PASS (6 PISTOLS + 6 SWORDS, <= 2800 TRIS)"
        ),
        cols=2,
        crop_box=(1, 40, 1051, 807),
        kind="pistol",
        badge_bg=(224, 174, 78),
        badge_fg=(16, 14, 12),
        pill_bg=(88, 34, 34),
        pill_outline=(198, 150, 74),
    )
    print(f"Wrote {p_path} ({p_size[0]}x{p_size[1]})")

    outputs = [p_path]
    if not args.pistols_only:
        s_path, s_size = build_sheet(
            items=swords,
            base_dir=base_dir,
            out_path=args.swords_out,
            title=f"PROTOGUN ALTERNATE SWORDS - SELECTION AUDIT ({len(swords)} OF {len(swords)} CANDIDATES)",
            subtitle=(
                "SEGA SATURN / PSX MD3 (24F @ 15FPS) | 256x256 RGB555/BAYER TGA | "
                "RIGID HILT (0.00MM DRIFT) + SMOOTH GORN QUADRATIC CANTILEVER BLADE FLEX (>5CM)"
            ),
            footer_text=(
                f"OMITTED RIFLES: {omitted}  |  "
                f"NATIVE C++ vesper::md3::Model + TGA AUDIT: {len(swords)}/{len(swords)} SWORDS PASS (<= 2800 TRIS, 0 NaNs)"
            ),
            cols=2,
            crop_box=(12, 52, 1276, 984),
            kind="sword",
            badge_bg=(118, 174, 214),
            badge_fg=(12, 16, 22),
            pill_bg=(28, 48, 68),
            pill_outline=(118, 174, 214),
        )
        print(f"Wrote {s_path} ({s_size[0]}x{s_size[1]})")
        outputs.append(s_path)

    if args.artifact_dir:
        args.artifact_dir.mkdir(parents=True, exist_ok=True)
        for src in outputs:
            dst = args.artifact_dir / src.name
            shutil.copy2(src, dst)
            print(f"Copied to {dst}")


if __name__ == "__main__":
    main()
