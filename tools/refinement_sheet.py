"""Lay out exported asset renders with their original silhouettes."""
import io
from pathlib import Path
import subprocess
import sys
from PIL import Image,ImageDraw,ImageFont
ROOT=Path(__file__).resolve().parents[1]
dst=Path(sys.argv[1])
rows=[('latch_bailiff','Latch Bailiff'),('mirrorgraft','Mirrorgraft'),('pallbearer_sow','Pallbearer Sow'),('lamp_medusa','Lamp Medusa'),('widows_oculus','Widow’s Oculus'),('court_seal','Court Seal'),('rose_window','Rose Window')]
cell=235
out=Image.new('RGB',(3*cell,36+len(rows)*(cell+25)),'#1b191e')
d=ImageDraw.Draw(out)
font=ImageFont.load_default_imagefont()
def caption(x,y,s):
    d.text((x,y),s.replace('’',"'"),fill='#e8dacb',font=font)
for i,title in enumerate(['Original / concept','Refined / rest','Telegraph / alternate view']):
    caption(i*cell+9,11,title)
for row,(slug,name) in enumerate(rows):
    y=36+row*(cell+25)
    if slug=='widows_oculus':
        before=Image.open(ROOT/'reference/oculus/concept.png')
    else:
        path=('icons/weapons/' if row>=5 else 'review/cutouts/enemies/')+slug+'.png'
        before=Image.open(io.BytesIO(subprocess.check_output(['git','show','1743a66:'+path],cwd=ROOT)))
    for i,im in enumerate((before, Image.open(dst/(slug+'-0.png')),Image.open(dst/(slug+'-1.png')))):
        im=im.convert('RGBA')
        im.thumbnail((cell-12,cell-12),Image.Resampling.LANCZOS)
        x=i*cell
        d.rectangle((x+2,y,x+cell-2,y+cell-2),fill='#29282e')
        out.paste(im,(x+(cell-im.width)//2,y+(cell-im.height)//2),im)
    caption(8,y+cell+3,name)
out.save(ROOT/'review/combat-refinement.jpg',quality=92)
