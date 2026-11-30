"""Capture a native guard exchange and ranged volley for the player manual and review."""
import argparse
import os
import subprocess
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
ENCOUNTERS = (("guard", "Warden"), ("volley", "Lamp Medusa"))
FRAMES = range(0, 145, 4)
BACKGROUND = "#171718"


def panel(directory, frame, width, title):
    path = directory / f"{frame}.png"
    if directory.name == "volley":
        aimed = directory / f"bolt-{frame}.png"
        if aimed.is_file():
            path = aimed
            title += " / flight view"
    with Image.open(path) as source:
        height = round(width * source.height / source.width)
        content = source.convert("RGB").resize((width, height), Image.Resampling.LANCZOS)
    result = Image.new("RGB", (width, height + 29), BACKGROUND)
    result.paste(content, (0, 29))
    font = ImageFont.load_default_imagefont()
    # Use the bitmap text face also used by the district galleries.
    strip = Image.new("RGB", (width // 2, 14), BACKGROUND)
    label = ImageDraw.Draw(strip)
    label.text((4, 1), title, fill="#eee5d1", font=font)
    label.text((strip.width-37, 1), f"{frame / 60:.2f}s", fill="#c6bbaa", font=font)
    result.paste(strip.resize((width, 28), Image.Resampling.NEAREST), (0, 0))
    return result


def produce(executable, output):
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        captures = Path(tmp)
        for key, _ in ENCOUNTERS:
            subprocess.run([executable, "--root", ROOT, "--asset-mode", "standard",
                            "--preview-combat", key, "--preview", captures / key],
                           env={**os.environ, "SDL_VIDEODRIVER": "offscreen"}, check=True)
        frames = []
        for frame in FRAMES:
            pair = [panel(captures / key, frame, 480, name) for key, name in ENCOUNTERS]
            page = Image.new("RGB", (pair[0].width * 2 + 4, pair[0].height), BACKGROUND)
            for i, tile in enumerate(pair):
                page.paste(tile, (i * (tile.width + 4), 0))
            frames.append(page)
        durations = [round((i + 1) * 1000 / 15) - round(i * 1000 / 15) for i in range(len(frames))]
        frames[0].save(output / "combat-phrase.webp", save_all=True, append_images=frames[1:],
                       duration=durations, loop=0, quality=85, method=4)
        rows = []
        for (key, name), ticks in zip(ENCOUNTERS, ((0, 84, 140), (0, 88, 120))):
            rows.append([panel(captures / key, tick, 448, name) for tick in ticks])
        width, height = rows[0][0].size
        sheet = Image.new("RGB", (3 * width + 8, 2 * height + 4), BACKGROUND)
        for y, row in enumerate(rows):
            for x, tile in enumerate(row):
                sheet.paste(tile, (x * (width + 4), y * (height + 4)))
        sheet.save(output / "combat-phrase.jpg", quality=92, optimize=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--executable", type=Path, default=ROOT / "build/dungeon_xr")
    parser.add_argument("--output", type=Path, default=ROOT / "review")
    args = parser.parse_args()
    produce(args.executable.resolve(), args.output)
