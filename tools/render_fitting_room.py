"""Capture three matching first-person poses from the native EGL fitting room."""
import argparse
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]


def render(executable, output):
    sets = json.loads((ROOT / 'armour/catalog.json').read_text())['sets']
    armour = json.loads((ROOT / 'combat/balance.json').read_text())['armour']
    rows = [('bare', 'Bare hands', 'Unequipped', 0, 0)]
    for key in ('candle_novice', 'gate_custodian'):
        piece = armour[key]['pieces']['arms']
        rows.append((key, sets[key]['name'], sets[key]['weightClass'].capitalize(),
                     piece['weightKg'], piece['defence']['physical']))
    rows.append(('controller_fist', 'Controller fist', 'Bare hands', 0, 0))
    with TemporaryDirectory() as directory:
        subprocess.run([str(executable), '--root', str(ROOT), '--review', directory], check=True)
        width, height, top, bottom, gutter = 560, 520, 66, 72, 5
        sheet = Image.new('RGB', (len(rows) * width + (len(rows) - 1) * gutter, top + height + bottom),
                          '#24252a')
        # Scale the bitmap font by integer pixels, preserving its grid.
        font = ImageFont.load_default_imagefont()

        def label(x, y, text, color, scale=2):
            ink = Image.new('RGBA', (int(font.getlength(text)) + 3, 15))
            ImageDraw.Draw(ink).text((0, 0), text, font=font, fill=color)
            ink = ink.resize((ink.width * scale, ink.height * scale), Image.Resampling.NEAREST)
            sheet.paste(ink, (x, y), ink)

        label(18, 7, 'FIRST-PERSON ARMOUR FIT', '#f3e8cc')
        label(20, 38, 'Controller poses: point / open, then fists. Same camera in each view.', '#c1bab0')
        for i, (key, title, kind, kg, defence) in enumerate(rows):
            x = i * (width + gutter)
            with Image.open(Path(directory) / (key + '.png')) as frame:
                sheet.paste(frame, (x, top))
            label(x + 18, top + height + 7, title, '#f3e8cc')
            label(x + 18, top + height + 39, f'{kind}  |  {kg:.2f} kg  |  Physical defence {defence}', '#c1bab0')
        sheet.save(output, quality=93, subsampling=0)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('--output', type=Path, default=ROOT / 'review/first-person-armour.jpg')
    args = parser.parse_args()
    render(args.executable.resolve(), args.output)
