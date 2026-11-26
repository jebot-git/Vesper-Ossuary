"""Produce browsable game-scale art sheets from the rendered exports and catalog."""
from pathlib import Path
import json
from PIL import Image,ImageDraw,ImageFont
ROOT=Path(__file__).resolve().parents[1]
DATA=json.loads((ROOT/'review/catalog.json').read_text())
FONT=ImageFont.load_default_imagefont()

def make(title,roles,stem):
    cards=sorted(((id,row) for id,row in DATA.items() if row['role'] in roles),
                 key=lambda item:item[1]['name'].lower())
    columns=5
    w,h=224,222
    sheet=Image.new('RGB',(w*columns,h*((len(cards)+columns-1)//columns)+54),'#18161a')
    draw=ImageDraw.Draw(sheet)
    def caption(x,y,text,scale,color):
        text=text.replace("’","'")
        box=FONT.getbbox(text)
        label=Image.new('RGBA',(box[2]+2,16))
        ImageDraw.Draw(label).text((0,0),text,font=FONT,fill=color)
        label=label.resize((label.width*scale,label.height*scale),Image.Resampling.NEAREST)
        sheet.paste(label,(x,y),label)
    caption(14,17,f'VESPER OSSUARY   /   {title.upper()}   /   {len(cards)}',2,'#decfb9')
    for i,(id,row) in enumerate(cards):
        x=(i%columns)*w
        y=54+(i//columns)*h
        draw.rectangle((x+4,y+3,x+w-4,y+h-3),fill='#27262b')
        sub=Path(row['file']).relative_to('assets').with_suffix('.png')
        path=ROOT/('icons' if row['role'] in ('inventory','melee','ranged') else 'review/cutouts')/sub
        art=Image.open(path).convert('RGBA')
        art.thumbnail((191,173),Image.Resampling.LANCZOS)
        sheet.paste(art,(x+(w-art.width)//2,y+7),art)
        caption(x+12,y+180,row['name'],1,'#f8edda')
        caption(x+12,y+198,f"{row['triangles']:,} tris",1,'#bdac9a')
    sheet.save(ROOT/'review'/f'{stem}.jpg',quality=90)

for title,roles,stem in [('Ward denizens',('denizen','apparition'),'denizens'),('Bestiary',('beast',),'beasts'),
                         ('Melee relics',('melee',),'melee'),('Ranged relics',('ranged',),'ranged'),
                         ('Dungeon fittings and inventory',('inventory','dungeon'),'dungeon')]:
    make(title,roles,stem)
