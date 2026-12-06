"""Compare treated native assets under matched lights, including opaque controls."""
import json
import os
import subprocess
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from tempfile import TemporaryDirectory

from PIL import Image, ImageChops, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
EXAMPLES = ('peal_bat', 'last_visitor', 'rose_of_thorns', 'comet_brood', 'warden', 'sainted_sabre')


def main():
    coverage = json.loads((ROOT/'review/gouraud-coverage.json').read_text())
    subjects = [path for path, row in coverage.items() if row['tissue'] or row['membrane'] or row['wet_eye']
                or Path(path).stem in EXAMPLES or row['role'] in ('skin', 'backpack')]
    with TemporaryDirectory() as directory:
        def render(path):
            row = coverage[path]
            frames = []
            for mode in ('reference', 'gouraud'):
                file = Path(directory)/(Path(path).stem+'-'+mode+'.png')
                args = [ROOT/'build/dungeon_xr', '--root', ROOT, '--preview-model', path,
                        '--preview', file, '--shading', mode]
                if row['membrane']:
                    args.append('--preview-backlight')
                subprocess.run(args, env={**os.environ, 'SDL_VIDEODRIVER':'offscreen'}, check=True)
                with Image.open(file) as frame:
                    frames.append(frame.convert('RGB'))
            delta = ImageChops.difference(*frames)
            changed = sum(delta.convert('L').histogram()[1:])
            if changed and not (row['tissue'] or row['membrane'] or row['wet_eye']):
                raise ValueError(f'Untreated control changed: {path}')
            return path, changed

        with ThreadPoolExecutor(max_workers=3) as workers:
            results = dict(workers.map(render, subjects))
        for path, pixels in results.items():
            print(f'{path} {pixels}')
        width, height = 320, 240
        sheet = Image.new('RGB',(width*len(EXAMPLES), 2*(height+32)), '#19171a')
        for column, name in enumerate(EXAMPLES):
            for row, mode in enumerate(('reference','gouraud')):
                with Image.open(Path(directory)/f'{name}-{mode}.png') as frame:
                    sheet.paste(frame.resize((width,height), Image.Resampling.LANCZOS),
                                (column*width,row*(height+32)))
                label = Image.new('RGB',(width//2,16),'#19171a')
                ImageDraw.Draw(label).text((2,2),name.replace('_',' ').title() if row==0 else
                                          ('Opaque control' if name=='sainted_sabre' else 'Treated'),
                                          fill='#efdebf',font=ImageFont.load_default_imagefont())
                sheet.paste(label.resize((width,32), Image.Resampling.NEAREST),
                            (column*width,row*(height+32)+height))
        sheet.save(ROOT/'review/gouraud-roster.jpg',quality=95,subsampling=0)


if __name__ == '__main__':
    main()
