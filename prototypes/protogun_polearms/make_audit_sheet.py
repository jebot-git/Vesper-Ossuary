#!/usr/bin/env python3
"""Assemble the high-resolution numbered selection audit contact sheet for all
6 Protogun Saturn/PSX MD3 Polearms (PA01..PA06).

Outputs:
  - review/protogun-polearms-audit.jpg
  - optional copy to --artifact-dir/protogun-polearms-audit.jpg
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
    value = str(value).replace("—", "-").replace("–", "-").replace("’", "'").replace("×", "x")
    box = PIXEL_FONT.getbbox(value)
    w = max(1, box[2] - box[0] + 2)
    h = max(1, box[3] - box[1] + 2)
    tile = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(tile)
    d.text((1 - box[0], 1 - box[1]), value, font=PIXEL_FONT, fill=colour)
    if scale > 1:
        tile = tile.resize((tile.width * scale, tile.height * scale), Image.Resampling.NEAREST)
    if bold and scale >= 2:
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


def draw_pill(canvas, draw, x, y, text, scale, bg, fg, pad_x=14, pad_y=7, radius=7, outline=None, bold=True):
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


def build_polearm_sheet(manifest, base_dir, out_path):
    items = manifest["weapons"]

    # Crop out the per-polearm top title strip (y < 52) to keep the crisp 2x2 4-view grid 1:1
    crop_box = (12, 52, 1276, 984)
    panels = []
    for item in items:
        img_path = base_dir / item["render_views"]
        with Image.open(img_path) as raw:
            raw_rgb = raw.convert("RGB")
            x0, y0, x1, y1 = crop_box
            x1 = min(raw_rgb.width, x1)
            y1 = min(raw_rgb.height, y1)
            cropped = raw_rgb.crop((x0, y0, x1, y1)).copy()
        panels.append(cropped)

    panel_w = max(im.width for im in panels)
    panel_h = max(im.height for im in panels)

    cols = 2
    rows = math.ceil(len(items) / cols)

    card_pad = 12
    card_header_h = 104
    card_w = panel_w + card_pad * 2
    card_h = card_header_h + panel_h + card_pad

    margin_x = 32
    margin_top = 28
    gap_x = 28
    gap_y = 28
    header_h = 108
    footer_h = 62

    canvas_w = margin_x * 2 + cols * card_w + (cols - 1) * gap_x
    canvas_h = margin_top + header_h + rows * card_h + (rows - 1) * gap_y + 24 + footer_h + 20

    bg_color = (11, 13, 18)
    card_bg = (19, 22, 30)
    card_hdr_bg = (25, 29, 40)
    border_col = (68, 76, 94)
    badge_bg = (108, 188, 172)   # infirmary verdigris-teal accent for polearms!
    badge_fg = (12, 16, 18)

    canvas = Image.new("RGB", (canvas_w, canvas_h), bg_color)
    draw = ImageDraw.Draw(canvas)

    # Top sheet header
    draw.rectangle((margin_x, margin_top, margin_x + 10, margin_top + 78), fill=badge_bg)
    title = f"PROTOGUN {len(items)} SATURN/PSX POLEARMS - SELECTION & GORN FLEX AUDIT (PA01-PA06)"
    subtitle = (
        "SEGA SATURN / PSX MD3 (24F @ 15FPS) | 256x256 RGB555 + 4x4 BAYER TGA | "
        "4 VIEWS/POLEARM: PROFILE, 3/4, HEAD CLOSE-UP, 2H RIGID GRIP (0.000MM DRIFT) + GORN FLEX"
    )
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
        colour=(176, 194, 210),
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
        draw.rectangle(
            (cx + 2, cy + card_header_h - 10, cx + card_w - 2, cy + card_header_h),
            fill=card_hdr_bg,
        )
        draw.line((cx + 2, cy + card_header_h, cx + card_w - 2, cy + card_header_h), fill=border_col, width=2)

        # Large numbered selection badge (PA01..PA06)
        code = item["code"]
        bw, _ = draw_pill(
            canvas,
            draw,
            cx + 14,
            cy + 20,
            code,
            scale=4,
            bg=badge_bg,
            fg=badge_fg,
            pad_x=14,
            pad_y=12,
            radius=8,
            bold=True,
        )

        # Right-side pills: (1) Edge spec, (2) Length & 2H Balance Slot Family
        edge_txt = "DOUBLE-EDGED" if item["double_edged"] else "SINGLE-EDGE -Y"
        edge_bg = (32, 58, 76) if item["double_edged"] else (78, 34, 38)
        edge_out = (116, 186, 224) if item["double_edged"] else (210, 126, 114)
        edge_fg = (224, 242, 255) if item["double_edged"] else (252, 226, 214)

        len_cm = item["total_length_m"] * 100.0
        fam_txt = f"{item['balance_family'].upper()} | {len_cm:.0f}CM"
        fam_tile = render_text_tile(fam_txt, scale=2, colour=(230, 246, 238), bold=True)
        fam_w = fam_tile.width + 24

        edge_tile = render_text_tile(edge_txt, scale=2, colour=edge_fg, bold=True)
        edge_w = edge_tile.width + 24

        right_edge = cx + card_w - 14
        draw_pill(
            canvas,
            draw,
            right_edge - fam_w,
            cy + 12,
            fam_txt,
            scale=2,
            bg=(28, 56, 52),
            fg=(230, 246, 238),
            pad_x=12,
            pad_y=7,
            radius=6,
            outline=(108, 188, 172),
            bold=True,
        )
        draw_pill(
            canvas,
            draw,
            right_edge - fam_w - 10 - edge_w,
            cy + 12,
            edge_txt,
            scale=2,
            bg=edge_bg,
            fg=edge_fg,
            pad_x=12,
            pad_y=7,
            radius=6,
            outline=edge_out,
            bold=True,
        )

        # Title + source .glb
        tx = cx + 14 + bw + 14
        avail_title_w = (right_edge - fam_w - 10 - edge_w - 14) - tx
        title_str = f"{item['label']} ({item['source_file']})"
        paste_text(
            canvas,
            (tx, cy + 14),
            title_str,
            scale=3,
            colour=(244, 238, 224),
            bold=False,
            max_width=max(220, avail_title_w),
        )

        # Telemetry line
        slot = item["balance_slot"]
        flex = item["blade_flex"]
        hilt_cm = item["hilt_span_m"] * 100.0
        sup_cm = item["support_x_m"] * 100.0
        ed = item["edge_dir"]
        edge_vec_str = f"({ed[0]:.0f},{ed[1]:.0f},{ed[2]:.0f})"
        meta_line = (
            f"SLOT: {slot.upper()} | {item['triangles']:,} TRIS | SUP {sup_cm:.0f}CM | "
            f"HILT {hilt_cm:.0f}CM (DRIFT {flex['max_hilt_drift_mm']:.3f}MM) | "
            f"FLEX {flex['max_tip_flex_cm']:.1f}CM | EDGE {edge_vec_str}"
        )
        paste_text(
            canvas,
            (tx, cy + 60),
            meta_line,
            scale=2,
            colour=(184, 198, 218),
            bold=False,
            max_width=(cx + card_w - 16) - tx,
        )

        # Paste 4-view panel block 1:1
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
    max_tris = max(it["triangles"] for it in items)
    footer_text = (
        f"LIVE-ADMITTED INTO SET_01_INFIRMARY_RELIC | 6/6 SLOTS | PA06 TIP FLAME REMOVED | "
        f"EDGE/TIP ALIGNED (RED=-Y, CYAN=+Y, GOLD=TIP STAB) | "
        f"MAX {max_tris:,} <= 2800 TRIS | RGB555 <=32 LVL/CH | 0.000MM 2H GRIP DRIFT"
    )
    paste_text(
        canvas,
        (margin_x + 20, fy + 18),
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
    ap = argparse.ArgumentParser(description="Build numbered Protogun polearms review audit sheet (PA01..PA06).")
    ap.add_argument("--manifest", type=Path, default=PROTO_ROOT / "manifest.json")
    ap.add_argument("--out", type=Path, default=REPO_ROOT / "review/protogun-polearms-audit.jpg")
    ap.add_argument("--artifact-dir", type=Path, default=None)
    args = ap.parse_args()

    manifest = json.loads(args.manifest.read_text())
    base_dir = args.manifest.resolve().parent
    out_path, size = build_polearm_sheet(manifest, base_dir, args.out)
    print(f"Wrote {out_path} ({size[0]}x{size[1]})")

    if args.artifact_dir:
        args.artifact_dir.mkdir(parents=True, exist_ok=True)
        dst = args.artifact_dir / out_path.name
        shutil.copy2(out_path, dst)
        print(f"Copied to {dst}")


if __name__ == "__main__":
    main()
