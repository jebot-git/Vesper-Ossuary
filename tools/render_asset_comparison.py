"""Render before/after asset cards from archived and current GLBs.

blender -b --factory-startup --python-exit-code 1 -P tools/render_asset_comparison.py -- /tmp/vesper-review-before SLUG [SLUG ...]
The archive must contain assets/ and textures/. Cards use the existing review
camera and lighting, and show each version with its own framing. Output is
review/asset-comparison.jpg. This script never modifies the archived GLBs.
"""
from pathlib import Path
from tempfile import TemporaryDirectory
import json
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))

def assemble(directory, rows, output):
    from PIL import Image, ImageDraw, ImageFont

    page = Image.new('RGB', (640, 48 + len(rows) * 350), '#211f26')
    draw = ImageDraw.Draw(page)
    font = ImageFont.load_default_imagefont()
    for column, phase in enumerate(('before', 'after')):
        x = column * 320
        draw.text((x + 12, 12), phase.upper(), font=font, fill='#e1b781')
        for i, row in enumerate(rows):
            y = 40 + i * 350
            with Image.open(directory / f"{row['slug']}-{phase}.png") as sprite:
                page.paste(sprite, (x, y), sprite)
            if column == 0:
                draw.text((12, y + 320), row['name'], font=font, fill='#f0e4cf')
    page.save(output, quality=92, subsampling=0)


def render_cards():
    import render_review

    args = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
    if len(args) < 2:
        raise SystemExit('Supply an archive root and one or more catalog slugs')
    archive = Path(args[0]).resolve()
    catalog = json.loads((ROOT / 'review/catalog.json').read_text())
    with TemporaryDirectory() as temp:
        tmp = Path(temp)
        rows = []
        for slug in args[1:]:
            row = catalog[slug]
            rel = Path(row['file']).relative_to('assets').with_suffix('').as_posix()
            for phase, source in [('before', archive), ('after', ROOT)]:
                # icon writes under ROOT. Use a temporary view of the same files
                # to avoid replacing normal review icons and catalog material.
                view = tmp / phase
                view.mkdir(exist_ok=True)
                for name in ('assets', 'textures'):
                    link = view / name
                    if not link.exists(): link.symlink_to(source / name, target_is_directory=True)
                render_review.ROOT = view
                rendered = render_review.icon(rel, row['role'])
                shutil.copy2(rendered['path'], tmp / f'{slug}-{phase}.png')
            rows.append({'slug':slug, 'name':row['name']})
        # The host Python provides Pillow while Blender owns the rendering context.
        subprocess.run(['python3', __file__, '--assemble', str(tmp), json.dumps(rows)], check=True)


if __name__ == '__main__':
    if sys.argv[1:2] == ['--assemble']:
        assemble(Path(sys.argv[2]), json.loads(sys.argv[3]), ROOT / 'review/asset-comparison.jpg')
    else:
        render_cards()
