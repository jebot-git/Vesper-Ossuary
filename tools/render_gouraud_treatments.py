"""Render matched native views of each organic Gouraud treatment."""
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

from PIL import Image, ImageChops, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
SUBJECTS = (
    ("Hearth Chimera", "hearth_chimera", "Damp exposed tissue", "damp"),
    ("Window Moth", "window_moth", "Backlit wing membranes", "membrane"),
    ("Lamp Medusa", "lamp_medusa", "Painted veins and bruises", "paint"),
)


def render():
    width, height = 480, 360
    sheet = Image.new("RGB", (3 * width, 2 * (height + 40) + 210), "#19171a")
    font = ImageFont.load_default_imagefont()
    with TemporaryDirectory() as temporary:
        for column, (name, model, treatment, mode) in enumerate(SUBJECTS):
            frames = []
            for row, variant in enumerate(("reference", mode)):
                output = Path(temporary) / f"{model}-{variant}.png"
                command = [ROOT / "build/dungeon_xr", "--root", ROOT, "--shading", variant,
                           "--preview-model", f"assets/enemies/{model}.glb", "--preview", output]
                if mode == "membrane":
                    command.append("--preview-backlight")
                subprocess.run(command, env={**os.environ, "SDL_VIDEODRIVER": "offscreen"}, check=True)
                with Image.open(output) as image:
                    frames.append(image.convert("RGB"))
                x, y = column * width, row * (height + 40)
                sheet.paste(frames[-1].resize((width, height), Image.Resampling.LANCZOS), (x, y))
                label = f"{name} / untreated" if row == 0 else treatment
                strip = Image.new("RGB", (width // 2, 20), "#19171a")
                ImageDraw.Draw(strip).text((5, 4), label, font=font, fill="#f2dfc5")
                sheet.paste(strip.resize((width, 40), Image.Resampling.NEAREST), (x, y + height))
            difference = ImageChops.difference(*frames)
            changed = sum(difference.convert("L").histogram()[1:])
            if not changed:
                raise RuntimeError(f"{name} has no visible response to {mode}")
            # Show the same close-up from both frames so small tissue details survive the sheet reduction.
            mask = difference.convert("L").point(lambda value: 255 if value else 0)
            size = 64 if mode == "paint" else 124
            candidates = [(x, y, x + size, y + size)
                          for x in range(0, mask.width - size + 1, 16)
                          for y in range(0, mask.height - size + 1, 16)]
            crop = max(candidates, key=lambda box: mask.crop(box).histogram()[255])
            local = mask.crop(crop).getbbox()
            left = max(0, min(mask.width - size, crop[0] + (local[0] + local[2] - size) // 2))
            top = max(0, min(mask.height - size, crop[1] + (local[1] + local[3] - size) // 2))
            crop = left, top, left + size, top + size
            for index, frame in enumerate(frames):
                detail = frame.crop(crop).resize((174, 174), Image.Resampling.NEAREST)
                sheet.paste(detail, (column * width + 49 + index * 204, 2 * (height + 40)))
            strip = Image.new("RGB", (width // 2, 18), "#19171a")
            ImageDraw.Draw(strip).text((25, 2), "Untreated detail    Treated detail", font=font, fill="#f2dfc5")
            sheet.paste(strip.resize((width, 36), Image.Resampling.NEAREST),
                        (column * width, 2 * (height + 40) + 174))
            print(f"{name}: {changed} changed luminance pixels out of {frames[0].width * frames[0].height}")
    sheet.save(ROOT / "review/gouraud-treatments.jpg", quality=95, subsampling=0)


if __name__ == "__main__":
    render()
