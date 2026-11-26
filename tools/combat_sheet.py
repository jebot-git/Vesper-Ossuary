"""Assemble the actual-time clip review and the printable attack pose sheet."""
from pathlib import Path
import json
import subprocess
import sys
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
src = Path(sys.argv[1])
sequence = json.loads((src/'sequence.json').read_text())
font = ImageFont.load_default_imagefont()
width = 256
paper = '#211f26'
ink = '#f0e4cf'
gold = '#e1b781'


def card(target, position, frame):
    with Image.open(src/frame['file']) as sprite:
        target.paste(sprite, position, sprite)


for i in range(len(next(iter(sequence.values())))):
    page = Image.new('RGB', (width*len(sequence), 328), paper)
    draw = ImageDraw.Draw(page)
    for column, (name, poses) in enumerate(sequence.items()):
        x = column * width
        pose = poses[i]
        draw.text((x+10,9), name.replace("’","'"), font=font, fill=ink)
        card(page, (x,32), pose)
        caption = pose['clip'].replace('_',' ').title()
        draw.text((x+10,293), f"{caption}   {pose['tick']/30:.1f} s", font=font, fill=gold)
    page.save(src/f'motion-{i:03}.png')
subprocess.run(['ffmpeg','-v','error','-y','-framerate','10','-i',str(src/'motion-%03d.png'),
                '-c:v','libwebp_anim','-quality','86','-loop','0',str(ROOT/'review/enemy-motion.webp')],check=True)

page = Image.new('RGB', (width*5, len(sequence)*287+52), paper)
draw = ImageDraw.Draw(page)
for col, title in enumerate(('Ready', 'Wind-up', 'Held tell', 'Release', 'Recovery')):
    draw.text((col*width+12, 12), title, font=font, fill=gold)
for row, (name, poses) in enumerate(sequence.items()):
    top = 48 + row*287
    attack = [p for p in poses if p['clip'].startswith('attack_')]
    for col, tick in enumerate((0,12,24,30,39)):
        pose = min(attack,key=lambda frame:abs(frame['tick']-tick))
        card(page,(col*width,top),pose)
    draw.text((12,top+256),name.replace("’","'")+'   /   '+attack[0]['clip'].replace('_',' '),font=font,fill=ink)
page.save(ROOT/'review/enemy-attacks.jpg', quality=91)
