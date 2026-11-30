"""Produce the 128 modular armour GLBs, their shared detail atlas and their catalogue."""
from hashlib import sha256
import json
from pathlib import Path
import sys
from PIL import Image, ImageDraw

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from library.armour_sets import SETS,SLOTS
from library.equipment_selection import ARMOUR
from library.equipment_selection import ARMOUR
from library.armour import piece
from library.armour_gltf import export
from library.materials import CELL,GUTTER,NAMES


def armour_atlas():
    image=Image.open(ROOT/'textures/ward_detail.png').convert('RGB')
    n=CELL-2*GUTTER
    for i,name in enumerate(NAMES):
        x=(i%4)*CELL; y=(i//4)*CELL
        tile=image.crop((x+GUTTER,y+GUTTER,x+CELL-GUTTER,y+CELL-GUTTER))
        relief=Image.new('RGBA',(n,n)); pen=ImageDraw.Draw(relief)
        if name in ('scale','iron'):
            # Staggered links: cut the bottom edge into the row below.
            for row in range(-1,10):
                for col in range(-1,10):
                    a=col*14+(row%2)*7; b=row*12
                    pen.ellipse((a,b,a+12,b+9),outline=(30,29,38,94),width=3)
                    pen.arc((a+1,b+1,a+11,b+8),190,315,fill=(255,255,248,135),width=2)
        if name in ('leather','hide','cloth','velvet'):
            step=21 if name in ('hide','leather') else 13
            for d in range(-n,n*2,step):
                pen.line((d,0,d-n,n),fill=(55,43,52,80),width=2)
                pen.line((d+2,0,d-n+2,n),fill=(255,245,220,77),width=1)
                pen.line((d,0,d+n,n),fill=(75,55,61,64),width=1)
        if name in ('brass','steel','ceramic','bone'):
            for b in range(-4,n,24):
                for a in range(-12,n,24):
                    pen.line([(a,b),(a+7,b+4),(a+14,b),(a+18,b+3),(a+24,b)],fill=(80,68,63,65),width=2)
                    pen.line([(a+4,b+3),(a+7,b+5),(a+13,b+2)],fill=(255,249,231,111),width=1)
        tile=Image.alpha_composite(tile.convert('RGBA'),relief).convert('RGB')
        cell=tile.resize((CELL,CELL))
        cell.paste(tile,(GUTTER,GUTTER))
        for end in (0,n-1):
            dest=0 if end==0 else n+GUTTER
            cell.paste(tile.crop((end,0,end+1,n)).resize((GUTTER,n)),(dest,GUTTER))
        for end in (GUTTER,CELL-GUTTER-1):
            dest=0 if end==GUTTER else CELL-GUTTER
            cell.paste(cell.crop((0,end,CELL,end+1)).resize((CELL,GUTTER)),(0,dest))
        image.paste(cell,(x,y))
    image.save(ROOT/'textures/armour_detail.png',optimize=True)


def main():
    armour_atlas()
    selected='--selected' in sys.argv
    catalog_path=ROOT/'armour/catalog.json'
    sets=json.loads(catalog_path.read_text())['sets'] if selected and catalog_path.exists() else {}
    for slug,design in SETS.items():
        if selected and slug not in ARMOUR: continue
        chunks={}
        for slot in SLOTS:
            k=piece(slug,slot)
            rel=Path('armour/assets')/slug/(slot+'.glb')
            path=ROOT/rel
            tris=export(path,k,ROOT/'textures',design.name+' '+slot)
            if tris>1600: raise ValueError((slug,slot,tris))
            chunks[slot]={'asset':str(rel),'triangles':tris,'sha256':sha256(path.read_bytes()).hexdigest(),
                          'joints':list(dict.fromkeys(k.weights))}
        sets[slug]={'available':slug in ARMOUR,'name':design.name,'weightClass':design.weight_class,'emblem':design.emblem,'pieces':chunks}
    catalog_path.write_text(json.dumps({'version':1,'sets':sets},indent=2)+'\n')
    count=len(ARMOUR) if selected else len(sets)
    print(f'{count} armour sets built, {count*len(SLOTS)} wearable pieces')


if __name__=='__main__':
    main()
