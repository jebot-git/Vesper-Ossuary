"""Compare native organic surface shaders with identical assets, poses and light sources."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
SUBJECTS = (("Bridle Hound", "enemies/bridle_hound"), ("Salt Purse", "items/salt_purse"))
MODES = (("Gouraud", "gouraud"), ("Wrapped diffuse", "wrap"), ("Damp sheen", "sheen"))


def render(executable, output):
    width, height = 480, 360
    sheet = Image.new("RGB", (3 * width, 2 * (height + 36)), "#19171a")
    env = {**os.environ, "SDL_VIDEODRIVER": "offscreen"}
    with tempfile.TemporaryDirectory() as tmp:
        for row, (name, subject) in enumerate(SUBJECTS):
            for col, (title, mode) in enumerate(MODES):
                frame = Path(tmp) / f"{row}-{mode}.png"
                subprocess.run([executable, "--root", ROOT, "--shading", mode, "--preview-model",
                                f"assets/{subject}.glb", "--preview", frame], env=env, check=True)
                x, y = col * width, row * (height + 36)
                with Image.open(frame) as im:
                    sheet.paste(im.convert("RGB").resize((width, height), Image.Resampling.LANCZOS), (x, y))
                strip = Image.new("RGB", (width // 2, 18), "#211e22")
                ImageDraw.Draw(strip).text((6, 3), f"{name}  /  {title}", font=ImageFont.load_default_imagefont(),
                                           fill="#f2dfc5")
                sheet.paste(strip.resize((width, 36), Image.Resampling.NEAREST), (x, y + height))
    sheet.save(output, quality=95, subsampling=0)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--executable", type=Path, default=ROOT / "build/dungeon_xr")
    parser.add_argument("--output", type=Path, default=ROOT / "review/organic-shading.jpg")
    args = parser.parse_args()
    render(args.executable.resolve(), args.output)
