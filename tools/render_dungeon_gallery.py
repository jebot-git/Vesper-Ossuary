"""Capture all eight districts through the native renderer, with tracked poses on the playable route."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from PIL import Image, ImageDraw, ImageFont

ROOT=Path(__file__).resolve().parents[1]
# Chamber, fraction along physical traversal, relative yaw and pitch in degrees.
VIEWS=[
    ('I   Quarantine Close',1,.035,-24,-11),
    ('II   Anatomical Theatre',4,.02,-28,-9),
    ('III   Cinder Pumpworks',6,.04,-18,-7),
    ('IV   Winter Conservatory',10,.04,-18,-4),
    ('V   Flooded Chancel',14,.10,-15,-6),
    ('VI   Astral Scriptorium',15,.05,19,3),
    ('VII   Mourning Viaduct',20,.15,-22,-6),
    ('VIII   Inverted Reliquary',23,.10,-15,-4),
]


def capture(executable, output):
    font=ImageFont.load_default_imagefont()
    width,height=600,450
    margin,gap,caption=14,12,42
    canvas=Image.new('RGB',(width*2+gap+margin*2,(height+caption)*4+gap*3+margin*2),'#1a191b')
    env={**os.environ,'SDL_VIDEODRIVER':'offscreen'}
    with tempfile.TemporaryDirectory() as tmp:
        for i,(name,chamber,fraction,yaw,pitch) in enumerate(VIEWS):
            image=Path(tmp)/f'{chamber:02d}.png'
            # The viaduct photograph catches the seeded weather strike at 13.914 s.
            seconds=13.914 if chamber==20 else 0
            subprocess.run([str(executable),'--root',str(ROOT),'--dungeon','--seed','137',
                            '--playspace','4','4','--chamber',str(chamber),'--time',str(seconds),
                            '--view-fraction',str(fraction),'--look-yaw',str(yaw),'--look-pitch',str(pitch),
                            '--preview',str(image)],env=env,check=True)
            x=margin+(i%2)*(width+gap);y=margin+(i//2)*(height+caption+gap)
            with Image.open(image) as frame:
                canvas.paste(frame.convert('RGB').resize((width,height),Image.Resampling.LANCZOS),(x,y))
            label=Image.new('RGB',(width//2,caption//2),'#302c2c')
            ImageDraw.Draw(label).text((7,5),name,font=font,fill='#e8dbb7')
            canvas.paste(label.resize((width,caption),Image.Resampling.NEAREST),(x,y+height))
    canvas.save(output,quality=93,subsampling=0)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--executable',type=Path,default=ROOT/'build/dungeon_xr')
    parser.add_argument('--output',type=Path,default=ROOT/'review/dungeon-districts.jpg')
    args=parser.parse_args()
    capture(args.executable.resolve(),args.output)
