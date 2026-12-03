"""Build and validate the 20-second combat previews and their six-frame contact sheets."""

import io
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image, ImageDraw, ImageFont


def probe(video):
    raw = subprocess.check_output([
        "ffprobe", "-v", "error", "-show_streams", "-show_format", "-of", "json", video
    ])
    info = json.loads(raw)
    picture, sound = info["streams"]
    expected = ("h264", "yuv420p", 1280, 720, "30/1", "600")
    actual = tuple(picture[k] for k in ("codec_name", "pix_fmt", "width", "height", "r_frame_rate", "nb_frames"))
    if actual != expected or float(info["format"]["duration"]) != 20:
        raise ValueError(f"{video}: unexpected video specifications {actual}")
    if sound["codec_name"] != "aac" or sound["channels"] != 2:
        raise ValueError(f"{video}: expected stereo AAC")
    print(json.dumps({"video": actual, "audio": "stereo AAC", "seconds": 20}))


def contact_sheet(video, destination):
    sheet = Image.new("RGB", (1968, 756), "#0c1016")
    draw = ImageDraw.Draw(sheet)
    font = ImageFont.load_default_imagefont()
    for i, t in enumerate((2.0, 5.2, 8.4, 11.6, 14.8, 18.0)):
        png = subprocess.check_output([
            "ffmpeg", "-v", "error", "-ss", str(t), "-i", video, "-frames:v", "1",
            "-vf", "scale=640:360:flags=lanczos", "-f", "image2pipe", "-vcodec", "png", "-"
        ])
        x, y = 12 + (i % 3) * 652, 12 + (i // 3) * 372
        with Image.open(io.BytesIO(png)) as frame:
            sheet.paste(frame, (x, y))
        label = f"{t:.1f} s"
        draw.rectangle((x+287, y+334, x+353, y+358), fill="#101722", outline="#afa28c")
        badge = Image.new("RGB", (32, 12), "#101722")
        ImageDraw.Draw(badge).text((1, 0), label, font=font, fill="#faf2db")
        sheet.paste(badge.resize((64, 24), Image.Resampling.NEAREST), (x+288, y+335))
    sheet.save(destination, quality=92, optimize=True)


def run_demo(entry, audio_name):
    folder = entry.resolve().parent
    root = folder.parents[2]
    audio = root / "audio" / "rhythm" / audio_name
    video = folder / "demo_preview.mp4"
    with tempfile.TemporaryDirectory(dir=folder) as temp:
        temp = Path(temp)
        candidate = temp / video.name
        sheet = temp / "demo_frames.jpg"
        if "--sheet-only" in sys.argv:
            candidate = video
        else:
            binary = temp / "renderer"
            subprocess.run([
                os.environ.get("CXX", "g++"), "-std=c++20", "-O3", "-Wall", "-Wextra",
                "-I", root / "native", "-I", os.environ.get("IRON_INCLUDE", "/home/blux/de-xr/Iron-Soldier-XR/include"),
                folder / "render_demo_native.cpp", "-o", binary
            ], cwd=root, check=True)
            with subprocess.Popen([binary], cwd=root, stdout=subprocess.PIPE) as renderer:
                try:
                    subprocess.run([
                        "ffmpeg", "-v", "error", "-f", "rawvideo", "-pix_fmt", "rgb24",
                        "-s", "1280x720", "-r", "30", "-i", "-", "-i", audio, "-map", "0:v",
                        "-map", "1:a", "-c:v", "libx264", "-pix_fmt", "yuv420p", "-crf", "20",
                        "-movflags", "+faststart", "-c:a", "aac", "-ac", "2", "-b:a", "160k",
                        "-shortest", candidate
                    ], stdin=renderer.stdout, check=True)
                finally:
                    renderer.stdout.close()
                if renderer.wait():
                    raise RuntimeError(f"{folder.name} renderer failed")
        probe(candidate)
        contact_sheet(candidate, sheet)
        if candidate != video:
            candidate.replace(video)
        sheet.replace(folder / sheet.name)
