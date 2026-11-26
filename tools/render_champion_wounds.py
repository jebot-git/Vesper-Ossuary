"""Capture the champion's health progression through the native fitting-room renderer."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess

from PIL import Image, ImageDraw, ImageFont

ROOT=Path(__file__).resolve().parents[1]
STAGES=[('Uninjured',75),('Bruised',54),('Split',34),('Avulsed',15),('Death',0)]

def main():
    w,h=330,306
    sheet=Image.new('RGB',(w*len(STAGES),(h+28)*2),(22,23,25))
    d=ImageDraw.Draw(sheet)
    font=ImageFont.load_default_imagefont()
    with TemporaryDirectory() as directory:
        subprocess.run([str(ROOT/'build/fitting_room'),'--root',str(ROOT),
                        '--review-injuries',directory],check=True)
        for row,(label,file_id) in enumerate([('Bare','bare'),('Gilded Scarab','gilded_scarab')]):
            top=row*(h+28)
            for col,(stage,hp) in enumerate(STAGES):
                shot=Image.open(Path(directory)/f'{file_id}-{hp}.png')
                sheet.paste(shot.resize((w,h),Image.Resampling.LANCZOS),(col*w,top))
                d.text((col*w+8,top+h+5),f'{label}  /  {stage}  /  {hp} HP',fill=(225,207,180),font=font)
    sheet.save(ROOT/'review/champion-wounds.jpg',quality=92)

if __name__=='__main__':
    main()
