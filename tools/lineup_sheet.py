"""Lay out orthographic model renders using their actual metres per pixel."""
import json
from math import ceil
from pathlib import Path
import sys
from PIL import Image,ImageDraw,ImageFont

ROOT=Path(__file__).resolve().parents[1]
cards=json.loads(Path(sys.argv[1]).read_text())
role=sys.argv[2]
metric='rest_height_m' if role=='denizen' else 'max_grip_extent_m'
cards.sort(key=lambda c:(c.get('family',''),c[metric],c['name']))
width,height,image_height=300,275,220
columns=5
header=68
canvas=Image.new('RGB',(width*columns,header+height*ceil(len(cards)/columns)),'#19181d')
pen=ImageDraw.Draw(canvas)
font=ImageFont.load_default_imagefont()

def label(x,y,s,color='#eee1cd',scale=1):
    s=s.replace('’',"'").replace('–','-')
    w=ceil(font.getlength(s))
    ink=Image.new('RGBA',(max(1,w+2),16))
    ImageDraw.Draw(ink).text((0,0),s,fill=color,font=font)
    ink=ink.resize((ink.width*scale,16*scale),Image.Resampling.NEAREST)
    canvas.paste(ink,(round(x),round(y)),ink)

# Measure the visible silhouette around the gameplay origin, including asymmetry.
margins=[0.0]*4
for c in cards:
    with Image.open(c['path']) as image:
        bounds=image.getchannel('A').point(lambda v:255 if v>6 else 0).getbbox()
    ox,oy=c['origin']
    unit=c['metres_per_pixel']
    for i,v in enumerate((ox-bounds[0],bounds[2]-ox,oy-bounds[1],bounds[3]-oy)):
        margins[i]=max(margins[i],v*unit)
left,right,above,below=margins
pixels=min((width-30)/(left+right),(image_height-16)/(above+below))
anchor_x=(width-(left+right)*pixels)/2+left*pixels
anchor_y=(image_height-(above+below)*pixels)/2+above*pixels
kind={'denizen':'ENEMY ROSTER','melee':'MELEE','ranged':'RANGED'}[role]
label(14,9,f'VESPER OSSUARY  /  {kind}',scale=2)
note='Floor origins aligned. Height includes the equipped silhouette.' if role=='denizen' else 'Grip origins aligned. Reach is the farthest mesh vertex from the primary grip.'
label(15,41,note)
scale_length=.5
bar_x=canvas.width-round(pixels*scale_length)-32
pen.line((bar_x,40,bar_x+pixels*scale_length,40),fill='#c2af93',width=2)
label(bar_x,20,'0.5 m')
for i,c in enumerate(cards):
    x=(i%columns)*width; y=header+(i//columns)*height
    pen.rectangle((x+3,y+2,x+width-3,y+height-3),fill='#28272c')
    px=x+anchor_x; py=y+anchor_y
    pen.line((x+10,py,x+width-10,py),fill='#403a3d')
    im=Image.open(c['path']).convert('RGBA')
    factor=pixels*c['metres_per_pixel']
    scaled=im.resize(tuple(max(1,round(n*factor)) for n in im.size),Image.Resampling.LANCZOS)
    canvas.paste(scaled,(round(px-c['origin'][0]*factor),round(py-c['origin'][1]*factor)),scaled)
    name=c['name'].replace('’',"'")
    label(x+13,y+image_height+2,name,scale=2 if font.getlength(name)*2<width-25 else 1)
    text=f"{c[metric]:.2f} m {'height' if role=='denizen' else 'reach'}"
    if 'family' in c: text+='  /  '+c['family']
    label(x+13,y+image_height+32,text,color='#c5b39d')
canvas.save(ROOT/'review'/f'{role}-scale.jpg',quality=92)
