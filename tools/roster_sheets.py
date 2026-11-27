"""Produce browsable game-scale art sheets from the rendered exports and catalog."""
import argparse
from io import BytesIO
import json
from pathlib import Path
import subprocess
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

# Focus is a fraction of each silhouette's width and height. Crop width
# uses its longest extent so the original aspect ratio survives framing.
BASELINE='4ef237cd38ffcde0f46361ae546cc938f8f2403a'
COMPARISONS=(
    ('ambulance_star','Tube feet under the rays',(.58,.62),.79),
    ('hem_threader','Recessed, three-jawed sucker',(.48,.74),.65),
    ('font_hydra','Gill fans behind the three jaws',(.50,.28),.78),
    ('ink_surgeon','Retracted cheek and open chest',(.64,.26),.59),
    ('carrion_chandler','Feeding mouth under the wick eye',(.34,.64),.61),
    ('last_visitor','Webbing inside the six elbows',(.51,.30),.81),
)


# The renewed crawler's head has turned left within the silhouette.
REVISED_FOCUS={'hem_threader':(.115,.65)}


def comparison_caption(sheet,position,label,scale,colour):
    # Use the roster's bundled bitmap font, including on headless builders.
    bounds=FONT.getbbox(label)
    layer=Image.new('RGBA',(bounds[2]-bounds[0],bounds[3]-bounds[1]))
    ImageDraw.Draw(layer).text((-bounds[0],-bounds[1]),label,fill=colour,font=FONT)
    layer=layer.resize((layer.width*scale,layer.height*scale),Image.Resampling.NEAREST)
    sheet.paste(layer,position,layer)


def closeup(picture,focus,span,size):
    rgba=picture.convert('RGBA')
    left,top,right,bottom=rgba.getchannel('A').getbbox()
    width,height=right-left,bottom-top
    x=left+focus[0]*width
    y=top+focus[1]*height
    side=span*max(width,height)
    # PIL supplies transparent pixels where a close crop crosses the frame.
    box=(round(x-side/2),round(y-side/2),round(x+side/2),round(y+side/2))
    return rgba.crop(box).resize((size,size),Image.Resampling.LANCZOS)


def compare_enemies(baseline_dir):
    cell=208
    card=cell*2+6
    row=268
    margin=20
    gap=22
    page=Image.new('RGB',(margin*2+card*2+gap,76+3*row+12),'#1b191e')
    draw=ImageDraw.Draw(page)
    comparison_caption(page,(margin,15),'Enemy anatomy',3,'#f3e6cc')
    for col in range(2):
        x=margin+col*(card+gap)
        comparison_caption(page,(x,52),'Archived',2,'#bbb1a2')
        comparison_caption(page,(x+cell+6,52),'Revised',2,'#e1b779')
    for i,(slug,detail,focus,span) in enumerate(COMPARISONS):
        path=Path('review/cutouts/enemies')/(slug+'.png')
        archived=baseline_dir/path if baseline_dir else BytesIO(
            subprocess.check_output(['git','show',f'{BASELINE}:{path.as_posix()}'],cwd=ROOT))
        x=margin+(i%2)*(card+gap)
        y=76+(i//2)*row
        for col,source in enumerate((archived,ROOT/path)):
            with Image.open(source) as image:
                center=REVISED_FOCUS.get(slug,focus) if col else focus
                art=closeup(image,center,span,cell)
            left=x+col*(cell+6)
            draw.rectangle((left,y,left+cell-1,y+cell-1),fill='#302d32')
            page.paste(art,(left,y),art)
        comparison_caption(page,(x,y+cell+9),DATA[slug]['name'],2,'#f3e6cc')
        comparison_caption(page,(x,y+cell+31),detail,2,'#c6b8a7')
    page.save(ROOT/'review/roster-refinement.jpg',quality=94,subsampling=0)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--compare-enemies',action='store_true',help='build the six-pair enemy anatomy sheet')
    parser.add_argument('--baseline-dir',type=Path,metavar='TREE',
                        help='read archived portraits from an extracted 4ef237c tree')
    args=parser.parse_args()
    if args.compare_enemies:
        compare_enemies(args.baseline_dir)
        return
    if args.baseline_dir:
        parser.error('--baseline-dir accompanies --compare-enemies')
    for title,roles,stem in [('Ward denizens',('denizen','apparition'),'denizens'),('Bestiary',('beast',),'beasts'),
                             ('Melee relics',('melee',),'melee'),('Ranged relics',('ranged',),'ranged'),
                             ('Dungeon fittings and inventory',('inventory','dungeon'),'dungeon')]:
        make(title,roles,stem)


if __name__=='__main__':
    main()
