#!/usr/bin/env python3
"""Assemble 3 high-res offscreen OpenGL preview contact sheets for the Floor Boss Choreography prototype."""
from __future__ import annotations

import argparse
import json
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

BASE_FONT = ImageFont.load_default_imagefont()


def measure_text(text: str, scale: int = 2) -> tuple[int, int]:
    bbox = BASE_FONT.getbbox(text)
    tw = max(1, int(bbox[2] - bbox[0]))
    th = max(1, int(bbox[3] - bbox[1]))
    return tw * scale, th * scale


def draw_text_scaled(
    canvas: Image.Image,
    x: int,
    y: int,
    text: str,
    fill: tuple[int, int, int],
    scale: int = 2,
    bold: bool = False,
) -> tuple[int, int]:
    if not text:
        return (0, 0)
    bbox = BASE_FONT.getbbox(text)
    tw = max(1, int(bbox[2] - bbox[0]) + 2)
    th = max(1, int(bbox[3] - bbox[1]) + 2)
    tmp = Image.new("RGBA", (tw, th), (0, 0, 0, 0))
    pen = ImageDraw.Draw(tmp)
    ox, oy = -int(bbox[0]), -int(bbox[1])
    # Single-stamp crisp bitmap pixels (no muddy double-stamp)
    pen.text((ox, oy), text, fill=(*fill, 255), font=BASE_FONT)
    scaled = tmp.resize((tw * scale, th * scale), Image.Resampling.NEAREST)
    canvas.paste(scaled, (int(x), int(y)), scaled)
    return scaled.size


def decode_weakpoint_mask(mask: int) -> str:
    # Exact enum class HitZone bit layout from native/surgical_dismemberment.hpp
    names = {
        1 << 0: "HeadBell",
        1 << 1: "WeaponArm",
        1 << 2: "LegsStilts",
        1 << 3: "CoreSeal",
        1 << 4: "OffhandArm",
    }
    active = [label for bit, label in names.items() if mask & bit]
    return " + ".join(active) if active else "None"


def draw_header(sheet: Image.Image, draw: ImageDraw.ImageDraw, title: str, subtitle: str, header_h: int) -> None:
    width = sheet.width
    draw.rectangle([0, 0, width, header_h], fill=(16, 14, 18))
    draw.line([(0, header_h - 3), (width, header_h - 3)], fill=(182, 138, 64), width=3)
    draw_text_scaled(sheet, 26, 18, title, (244, 234, 208), scale=3, bold=True)
    draw_text_scaled(sheet, 26, 62, subtitle, (194, 184, 168), scale=2, bold=False)


def draw_badge(
    sheet: Image.Image,
    draw: ImageDraw.ImageDraw,
    x: int,
    y: int,
    text: str,
    bg: tuple[int, int, int],
    fg: tuple[int, int, int] = (248, 244, 236),
    scale: int = 2,
) -> int:
    tw, th = measure_text(text, scale=scale)
    pad_x, pad_y = 10, 6
    box_w = tw + pad_x * 2 + scale
    box_h = th + pad_y * 2
    draw.rounded_rectangle([x, y, x + box_w, y + box_h], radius=5, fill=bg, outline=(220, 204, 178), width=1)
    draw_text_scaled(sheet, x + pad_x, y + pad_y, text, fg, scale=scale, bold=True)
    return x + box_w + 8


def build_intros_sheet(raw_dir: Path, meta: dict, out_path: Path) -> None:
    rows_data = meta["intros"]
    cols, rows = 4, 2
    tile_w, tile_h = 800, 600
    cap_h = 98
    pad = 18
    header_h = 104
    sheet_w = pad + cols * (tile_w + pad)
    sheet_h = header_h + pad + rows * (tile_h + cap_h + pad)

    sheet = Image.new("RGB", (sheet_w, sheet_h), (11, 10, 13))
    draw = ImageDraw.Draw(sheet)
    draw_header(
        sheet,
        draw,
        "VESPER OSSUARY PROTOTYPE - ALL 8 FLOOR BOSS INTROS (CINEMATIC CAMERA)",
        "Live offscreen OpenGL (ControlsGL + bossCinematicCameraPose, roll == 0.000 deg) against staged runtime",
        header_h,
    )

    for idx, item in enumerate(rows_data):
        c = idx % cols
        r = idx // cols
        x0 = pad + c * (tile_w + pad)
        y0 = header_h + pad + r * (tile_h + cap_h + pad)

        img = Image.open(raw_dir / item["file"]).convert("RGB").resize((tile_w, tile_h), Image.Resampling.LANCZOS)
        sheet.paste(img, (x0, y0))
        draw.rectangle([x0, y0, x0 + tile_w - 1, y0 + tile_h + cap_h - 1], outline=(118, 96, 64), width=2)

        bx = draw_badge(sheet, draw, x0 + 12, y0 + 12, f"F{item['floor'] + 1} {item['bossId']}", (122, 34, 34))
        draw_badge(sheet, draw, bx, y0 + 12, f"ROLL {item['camRollY']:.4f}", (28, 70, 82))

        cy = y0 + tile_h
        draw.rectangle([x0 + 2, cy, x0 + tile_w - 3, cy + cap_h - 2], fill=(22, 19, 25))
        draw_text_scaled(sheet, x0 + 12, cy + 10, item["displayName"], (246, 234, 206), scale=2, bold=True)
        draw_text_scaled(
            sheet,
            x0 + 12,
            cy + 40,
            f"Intro: {item['introName']} | {item['district']}",
            (212, 182, 128),
            scale=2,
        )
        draw_text_scaled(
            sheet,
            x0 + 12,
            cy + 68,
            f"Height {item['bossHeightM']:.2f}m | S1 Covers {item['covers']} | t={item['t']:.2f}",
            (168, 178, 188),
            scale=2,
        )

    out_path.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(out_path, quality=92, optimize=True)


def build_stages_sheet(raw_dir: Path, meta: dict, out_path: Path) -> None:
    items = meta["stages"]
    cols, rows = 5, 2
    tile_w, tile_h = 640, 480
    cap_h = 98
    row_hdr_h = 46
    pad = 14
    header_h = 104
    sheet_w = pad + cols * (tile_w + pad)
    sheet_h = header_h + pad + rows * (row_hdr_h + tile_h + cap_h + pad)

    sheet = Image.new("RGB", (sheet_w, sheet_h), (11, 10, 13))
    draw = ImageDraw.Draw(sheet)
    draw_header(
        sheet,
        draw,
        "VESPER OSSUARY PROTOTYPE - STAGE TRANSITIONS & LIVE ARENA REARRANGEMENT",
        "S1 Nave (4 cols, 6 covers) -> 1->2 Monolith Eruption -> S2 Monoliths (5 covers) -> 2->3 Climax Collapse -> S3 Pit (4 bulwarks)",
        header_h,
    )

    badge_colors = {
        "s1": (46, 74, 108),
        "s1to2": (168, 92, 24),
        "s2": (152, 102, 28),
        "s2to3": (158, 36, 36),
        "s3": (136, 28, 46),
    }

    for r in range(rows):
        row_items = items[r * cols : (r + 1) * cols]
        ry = header_h + pad + r * (row_hdr_h + tile_h + cap_h + pad)
        first = row_items[0]
        draw.rectangle([pad, ry, sheet_w - pad, ry + row_hdr_h - 4], fill=(28, 23, 30))
        draw_text_scaled(
            sheet,
            pad + 14,
            ry + 10,
            f"ARENA {r + 1}: FLOOR {first['floor'] + 1} - {first['displayName']} ({first['district']})",
            (242, 214, 148),
            scale=2,
            bold=True,
        )

        for c, item in enumerate(row_items):
            x0 = pad + c * (tile_w + pad)
            y0 = ry + row_hdr_h
            img = Image.open(raw_dir / item["file"]).convert("RGB").resize((tile_w, tile_h), Image.Resampling.LANCZOS)
            sheet.paste(img, (x0, y0))
            border = (218, 148, 56) if item["transitionActive"] else (106, 90, 68)
            draw.rectangle([x0, y0, x0 + tile_w - 1, y0 + tile_h + cap_h - 1], outline=border, width=2)

            bcol = badge_colors.get(item["tag"], (64, 64, 72))
            btxt = "TRANSITION" if item["transitionActive"] else f"ARENA STAGE {item['arenaStage'] + 1}"
            bx = draw_badge(sheet, draw, x0 + 10, y0 + 10, btxt, bcol, scale=2)
            draw_badge(sheet, draw, bx, y0 + 10, f"COVERS {item['covers']}", (30, 36, 44), scale=2)

            cy = y0 + tile_h
            draw.rectangle([x0 + 2, cy, x0 + tile_w - 3, cy + cap_h - 2], fill=(22, 19, 25))
            draw_text_scaled(sheet, x0 + 10, cy + 8, item["label"], (246, 234, 206), scale=2, bold=True)
            draw_text_scaled(
                sheet,
                x0 + 10,
                cy + 38,
                f"Boss Stage {item['bossStage']} | Move: {item['pattern']}",
                (210, 184, 134),
                scale=2,
            )
            detail = (
                "Cinematic roar + rising/sinking columns"
                if item["transitionActive"]
                else (
                    "4 nave columns | 6 outer covers | brass ring"
                    if item["arenaStage"] == 0
                    else (
                        "Twin monoliths + obelisks | 5 covers | amber ring"
                        if item["arenaStage"] == 1
                        else "4 perimeter plinths | 4 bulwarks | crimson-gold"
                    )
                )
            )
            draw_text_scaled(sheet, x0 + 10, cy + 66, detail, (168, 178, 188), scale=2)

    out_path.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(out_path, quality=92, optimize=True)


def build_counter_sheet(raw_dir: Path, meta: dict, out_path: Path) -> None:
    items = meta["counter"]
    cols, rows = 3, 2
    tile_w, tile_h = 840, 630
    cap_h = 110
    pad = 18
    header_h = 104
    sheet_w = pad + cols * (tile_w + pad)
    sheet_h = header_h + pad + rows * (tile_h + cap_h + pad)

    sheet = Image.new("RGB", (sheet_w, sheet_h), (11, 10, 13))
    draw = ImageDraw.Draw(sheet)
    draw_header(
        sheet,
        draw,
        "VESPER OSSUARY PROTOTYPE - CHIP DAMAGE VS. COUNTER / EXPOSED WEAKPOINT LOOP",
        "Closed guard = 18% chip (0 sever) | Counter/Avoid -> 0.32x bullet-time & ~3.2s golden weakpoint window (27 deg FOV) -> Sever & Core Seal",
        header_h,
    )

    for idx, item in enumerate(items):
        c = idx % cols
        r = idx // cols
        x0 = pad + c * (tile_w + pad)
        y0 = header_h + pad + r * (tile_h + cap_h + pad)

        img = Image.open(raw_dir / item["file"]).convert("RGB").resize((tile_w, tile_h), Image.Resampling.LANCZOS)
        sheet.paste(img, (x0, y0))
        border = (228, 178, 56) if item["weakpointExposed"] else ((192, 66, 54) if item["mode"] == 1 else (112, 114, 124))
        draw.rectangle([x0, y0, x0 + tile_w - 1, y0 + tile_h + cap_h - 1], outline=border, width=3)

        if item["mode"] == 0:
            bx = draw_badge(sheet, draw, x0 + 12, y0 + 12, "CHIP HIT: 18% HP / 0 SEVER", (94, 96, 106))
            draw_badge(sheet, draw, bx, y0 + 12, "GUARD CLOSED", (64, 52, 56))
        elif item["mode"] == 1:
            bx = draw_badge(sheet, draw, x0 + 12, y0 + 12, f"TELEGRAPH: {item['telegraph']}", (168, 42, 34))
            draw_badge(sheet, draw, bx, y0 + 12, f"NEED: {item['response']}", (146, 98, 22))
        elif item["mode"] == 2:
            bx = draw_badge(sheet, draw, x0 + 12, y0 + 12, f"PARRY {item['worldTimeScale']:.2f}x BULLET-TIME", (34, 118, 134))
            draw_badge(sheet, draw, bx, y0 + 12, f"OPEN {item['exposureRemaining']:.1f}s", (184, 136, 26))
        else:
            stage_num = item["stage"] + 1
            bx = draw_badge(sheet, draw, x0 + 12, y0 + 12, f"STAGE {stage_num} EXPOSED ({item['exposureRemaining']:.1f}s)", (186, 134, 24))
            if item["coreExposed"]:
                draw_badge(sheet, draw, bx, y0 + 12, "CORE SEAL OPEN", (176, 38, 46))
            elif item["weaponArmSevered"]:
                draw_badge(sheet, draw, bx, y0 + 12, "WEAPON ARM SEVERED", (156, 52, 38))
            else:
                draw_badge(sheet, draw, bx, y0 + 12, "27 DEG DIRECT FOV", (46, 96, 74))

        cy = y0 + tile_h
        draw.rectangle([x0 + 2, cy, x0 + tile_w - 3, cy + cap_h - 2], fill=(22, 19, 25))
        draw_text_scaled(sheet, x0 + 14, cy + 10, item["title"], (246, 236, 208), scale=2, bold=True)
        wp_str = decode_weakpoint_mask(item["activeWeakpointsMask"])
        draw_text_scaled(
            sheet,
            x0 + 14,
            cy + 42,
            f"S{item['stage'] + 1} Active Weakpoints: {wp_str} | Move: {item['pattern']}",
            (220, 188, 118),
            scale=2,
        )
        sever_bits = []
        if item["weaponArmSevered"]:
            sever_bits.append("Weapon OFF")
        if item["offhandSevered"]:
            sever_bits.append("Offhand OFF")
        if item["coreExposed"]:
            sever_bits.append("Core OPEN")
        sever_txt = ", ".join(sever_bits) if sever_bits else "Intact anatomy"
        draw_text_scaled(
            sheet,
            x0 + 14,
            cy + 74,
            f"HP {item['bossHp']:.0f}/{item['bossMaxHp']:.0f} | chip={int(item['lastHitWasChip'])} | t={item['worldTimeScale']:.2f}x | {sever_txt}",
            (168, 180, 190),
            scale=2,
        )

    out_path.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(out_path, quality=92, optimize=True)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("raw_dir", type=Path)
    parser.add_argument("review_dir", type=Path)
    parser.add_argument("--artifact-dir", type=Path, default=None)
    args = parser.parse_args()

    meta = json.loads((args.raw_dir / "meta.json").read_text())
    outputs = []
    if "intros" in meta:
        p = args.review_dir / "boss-proto-intros.jpg"
        build_intros_sheet(args.raw_dir, meta, p)
        outputs.append(p)
    if "stages" in meta:
        p = args.review_dir / "boss-proto-stages-arenas.jpg"
        build_stages_sheet(args.raw_dir, meta, p)
        outputs.append(p)
    if "counter" in meta:
        p = args.review_dir / "boss-proto-counter-loop.jpg"
        build_counter_sheet(args.raw_dir, meta, p)
        outputs.append(p)

    for p in outputs:
        print(f"Wrote {p} ({p.stat().st_size} bytes)")
        if args.artifact_dir:
            args.artifact_dir.mkdir(parents=True, exist_ok=True)
            dst = args.artifact_dir / p.name
            dst.write_bytes(p.read_bytes())
            print(f"Copied to {dst}")


if __name__ == "__main__":
    main()
