"""Recreate the native room comparisons listed in the lighting-studies manifest."""
import argparse
import json
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
STUDIES = ROOT / 'review' / 'lighting-studies'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--executable', type=Path, default=ROOT / 'build' / 'dungeon_xr')
    parser.add_argument('--output', type=Path, default=STUDIES)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    manifest = json.loads((STUDIES / 'manifest.json').read_text())
    width, height = manifest['resolution']
    env = {**os.environ, 'SDL_VIDEODRIVER': 'offscreen'}
    font = ImageFont.load_default_imagefont()
    with TemporaryDirectory() as tmp:
        image_path = Path(tmp) / 'view.png'
        for view in manifest['pairs']:
            sheet = Image.new('RGB', (2 * width, height + 42), '#151515')
            labels = ImageDraw.Draw(sheet)
            for i, (lamp, time) in enumerate(zip(view['lamps'], view['times'], strict=True)):
                subprocess.run([str(args.executable.resolve()), '--root', str(ROOT),
                                '--chamber', str(view['chamber']), '--seed', str(manifest['seed']),
                                '--playspace', *map(str, manifest['playspace']),
                                '--view-fraction', str(view['fraction']), '--look-yaw', str(view['yaw']),
                                '--look-pitch', str(view['pitch']), '--time', str(time),
                                '--lamp', lamp, '--preview', str(image_path)], check=True, env=env)
                with Image.open(image_path) as frame:
                    if frame.size != (width, height):
                        raise ValueError(f'Preview rendered at unexpected resolution {frame.size}')
                    sheet.paste(frame.convert('RGB'), (i * width, 42))
                labels.text((i * width + 12, 7), f"{view['title']} | {lamp} | t={time:.3f}",
                            font=font, fill='white')
            sheet.save(args.output / view['file'])


if __name__ == '__main__':
    main()
