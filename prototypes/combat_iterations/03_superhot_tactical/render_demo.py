#!/usr/bin/env python3
"""Reproducible synthetic gameplay video & contact-sheet renderer for
prototypes/combat_iterations/03_superhot_tactical/ (Stillness & Glass —
6DoF Motion-Driven Time-Dilation x 24-Weapon Tactical Ossuary).

Compiles render_demo_native.cpp (which drives the real C++20 simulation in
sim.hpp and loads the real PSX MD3 enemies + CC0 Infirmary Relic MD3 weapons),
pipes raw 1280x720 RGB24 @ 30 fps frames (600 frames = 20.0 s) into ffmpeg with
muxed stereo AAC audio from audio/rhythm/ee9c358d-c5e9-44ad-9661-6c518ee03b57.wav
(Nocte Tacita Intro), and generates a 3x2 contact sheet demo_frames.jpg from
6 evenly spaced timestamps.
"""

from __future__ import annotations

import json
import subprocess
import sys
from pathlib import Path

from PIL import Image, ImageDraw

REPO_ROOT = Path(__file__).resolve().parents[3]
PROTO_DIR = Path(__file__).resolve().parent
NATIVE_SRC = PROTO_DIR / "render_demo_native.cpp"
NATIVE_BIN = Path("/tmp/render_iter03_demo")
AUDIO_WAV = REPO_ROOT / "audio/rhythm/ee9c358d-c5e9-44ad-9661-6c518ee03b57.wav"
OUT_MP4 = PROTO_DIR / "demo_preview.mp4"
OUT_SHEET = PROTO_DIR / "demo_frames.jpg"

WIDTH = 1280
HEIGHT = 720
FPS = 30
# 6 evenly spaced timestamps (step = 3.4 s) across the 20.0 s video
SHEET_TIMESTAMPS = [1.8, 5.2, 8.6, 12.0, 15.4, 18.8]


def build_native() -> None:
    cmd = [
        "g++",
        "-std=c++20",
        "-O3",
        "-Wall",
        "-Wextra",
        "-I",
        str(REPO_ROOT / "native"),
        "-I",
        "/home/blux/de-xr/Iron-Soldier-XR/include",
        str(NATIVE_SRC),
        "-o",
        str(NATIVE_BIN),
    ]
    print("[1/3] Compiling C++20 Iteration 03 renderer:", " ".join(cmd))
    subprocess.run(cmd, cwd=REPO_ROOT, check=True)


def render_video() -> None:
    if not AUDIO_WAV.is_file():
        raise FileNotFoundError(f"Missing audio file: {AUDIO_WAV}")

    ffmpeg_cmd = [
        "ffmpeg",
        "-y",
        "-f",
        "rawvideo",
        "-pix_fmt",
        "rgb24",
        "-s",
        f"{WIDTH}x{HEIGHT}",
        "-r",
        str(FPS),
        "-i",
        "pipe:0",
        "-i",
        str(AUDIO_WAV),
        "-map",
        "0:v:0",
        "-map",
        "1:a:0",
        "-c:v",
        "libx264",
        "-pix_fmt",
        "yuv420p",
        "-crf",
        "20",
        "-movflags",
        "+faststart",
        "-c:a",
        "aac",
        "-b:a",
        "160k",
        "-shortest",
        str(OUT_MP4),
    ]
    print("[2/3] Rendering 20s 1280x720@30fps video ->", OUT_MP4)
    renderer = subprocess.Popen(
        [str(NATIVE_BIN)],
        cwd=REPO_ROOT,
        stdout=subprocess.PIPE,
    )
    encoder = subprocess.Popen(
        ffmpeg_cmd,
        cwd=REPO_ROOT,
        stdin=renderer.stdout,
    )
    assert renderer.stdout is not None
    renderer.stdout.close()
    enc_rc = encoder.wait()
    ren_rc = renderer.wait()
    if ren_rc != 0:
        raise RuntimeError(f"Native renderer failed with exit code {ren_rc}")
    if enc_rc != 0:
        raise RuntimeError(f"ffmpeg failed with exit code {enc_rc}")


FONT_3X5 = {
    "0": ("111", "101", "101", "101", "111"),
    "1": ("010", "110", "010", "010", "111"),
    "2": ("111", "001", "111", "100", "111"),
    "3": ("111", "001", "111", "001", "111"),
    "4": ("101", "101", "111", "001", "001"),
    "5": ("111", "100", "111", "001", "111"),
    "6": ("111", "100", "111", "101", "111"),
    "7": ("111", "001", "001", "010", "010"),
    "8": ("111", "101", "111", "101", "111"),
    "9": ("111", "101", "111", "001", "111"),
    "t": ("111", "010", "010", "010", "010"),
    "s": ("111", "100", "111", "001", "111"),
    "=": ("000", "111", "000", "111", "000"),
    ".": ("000", "000", "000", "000", "010"),
    " ": ("000", "000", "000", "000", "000"),
}


def draw_pixel_label(draw: ImageDraw.ImageDraw, x: int, y: int, text: str, scale: int, color: tuple[int, int, int]) -> None:
    cx = x
    for ch in text:
        glyph = FONT_3X5.get(ch, FONT_3X5[" "])
        for ry, row in enumerate(glyph):
            for rx, bit in enumerate(row):
                if bit == "1":
                    draw.rectangle(
                        [cx + rx * scale, y + ry * scale, cx + (rx + 1) * scale - 1, y + (ry + 1) * scale - 1],
                        fill=color,
                    )
        cx += 4 * scale


def build_contact_sheet() -> None:
    print("[3/3] Generating 3x2 contact sheet ->", OUT_SHEET)
    tile_w, tile_h = 640, 360
    pad = 12
    cols, rows = 3, 2
    sheet_w = cols * tile_w + (cols + 1) * pad
    sheet_h = rows * tile_h + (rows + 1) * pad
    sheet = Image.new("RGB", (sheet_w, sheet_h), (10, 13, 19))
    draw = ImageDraw.Draw(sheet)

    for idx, ts in enumerate(SHEET_TIMESTAMPS):
        tmp_png = Path(f"/tmp/iter03_frame_{idx}.png")
        subprocess.run(
            [
                "ffmpeg",
                "-y",
                "-v",
                "error",
                "-ss",
                f"{ts:.2f}",
                "-i",
                str(OUT_MP4),
                "-frames:v",
                "1",
                str(tmp_png),
            ],
            check=True,
        )
        with Image.open(tmp_png) as im:
            thumb = im.convert("RGB").resize((tile_w, tile_h), Image.Resampling.LANCZOS)
        r = idx // cols
        c = idx % cols
        x0 = pad + c * (tile_w + pad)
        y0 = pad + r * (tile_h + pad)
        sheet.paste(thumb, (x0, y0))
        draw.rectangle([x0 - 1, y0 - 1, x0 + tile_w, y0 + tile_h], outline=(104, 188, 214), width=1)
        bx = x0 + tile_w // 2 - 46
        draw.rectangle([bx, y0 + tile_h - 24, bx + 92, y0 + tile_h - 4], fill=(10, 13, 19), outline=(104, 188, 214))
        draw_pixel_label(draw, bx + 8, y0 + tile_h - 19, f"t={ts:04.1f}s", 2, (124, 232, 248))
        tmp_png.unlink(missing_ok=True)

    sheet.save(OUT_SHEET, quality=92, optimize=True)


def print_ffprobe_summary() -> None:
    res = subprocess.run(
        [
            "ffprobe",
            "-v",
            "error",
            "-show_entries",
            "format=duration,size:stream=codec_type,codec_name,width,height,r_frame_rate,pix_fmt,sample_rate,channels",
            "-of",
            "json",
            str(OUT_MP4),
        ],
        capture_output=True,
        text=True,
        check=True,
    )
    info = json.loads(res.stdout)
    print("ffprobe summary:", json.dumps(info, indent=2))


def main() -> int:
    if "--sheet-only" not in sys.argv:
        build_native()
        render_video()
    build_contact_sheet()
    print_ffprobe_summary()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
