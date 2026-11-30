"""Paint a 512 px, guttered architectural atlas for the eight dungeon districts."""
from pathlib import Path
import math
import random

import numpy as np
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
TILE, PAD, SIDE = 116, 6, 128
SWATCHES = ('ashlar', 'clinker', 'inlaid', 'oak', 'iron', 'copper', 'linen', 'marble',
            'lancet', 'lozenge', 'star', 'water', 'slate', 'tile', 'ribs', 'gilt')


def paint(name, seed):
    rng = random.Random(seed)
    n = np.random.default_rng(seed)
    y,x = np.mgrid[:TILE,:TILE]
    noise = n.normal(0, 5, (TILE,TILE))
    patch = n.integers(0,255,(8,8),dtype='uint8')
    field = Image.fromarray(np.tile(patch,(3,3))).resize((3*TILE,3*TILE),Image.Resampling.BICUBIC)
    coarse = np.asarray(field.crop((TILE,TILE,2*TILE,2*TILE)))
    base = 200 + noise + (coarse.astype(float)-127)*.16
    if name in ('oak','linen','ribs','copper'):
        base += np.sin(2*np.pi*13*x/TILE + np.sin(2*np.pi*y/TILE)*2.1)*8
    if name in ('linen','water'):
        base += np.sin(2*np.pi*11*y/TILE+np.sin(4*np.pi*x/TILE))*9
    if name in ('ashlar','clinker'):
        rows,columns = (4,2) if name=='ashlar' else (8,4)
        for row in range(rows):
            top,bottom = row*TILE//rows,(row+1)*TILE//rows
            phase = (row%2)*TILE//(columns*2)
            joints = sorted((phase+i*TILE//columns+rng.randint(-4,4))%TILE for i in range(columns))
            strip = base[top:bottom]
            for i,left in enumerate(joints):
                width = (joints[(i+1)%columns]-left)%TILE
                # Wrap the entire stone at the swatch edge, including its bevel.
                offset = (np.arange(TILE)-left)%TILE
                stone = offset<width
                strip[:,stone] += rng.uniform(-12,10)
                strip[:,offset==0] *= .59
                strip[:,offset==1] += 9
                strip[:,offset==width-1] -= 13
            strip[0] *= .57
            strip[1] += 13
            strip[-1] -= 12
    image = Image.fromarray(np.uint8(np.clip(base, 0,255))).convert('RGB')
    d = ImageDraw.Draw(image)

    def grey(v): return (v,v,v)
    def line(points, value, width=1):
        d.line(points, fill=grey(value), width=width)

    if name=='slate':
        rows,w=6,29
        for j in range(rows):
            top,bottom=j*TILE//rows,(j+1)*TILE//rows
            for i in range(-1,TILE//w+1):
                left=i*w+(j%2)*(w//2)
                right=left+w-1
                line([(left,top),(left+2,bottom-4),(left+w//2,bottom),(right,bottom-4),(right,top)],86,2)
                line([(left+3,bottom-5),(left+w//2,bottom-2),(right-2,bottom-6)],224)
    elif name in ('inlaid','gilt','tile'):
        for margin,value,width in [(2,76,2),(5,230,1),(12,145,2)]:
            d.rectangle((margin,margin,115-margin,115-margin), outline=grey(value),width=width)
        if name!='tile':
            d.polygon([(58,10),(104,58),(58,105),(12,58)],outline=grey(110),width=2)
            for angle in range(0,360,45):
                a=math.radians(angle); dx,dy=math.sin(a),math.cos(a)
                pts=[(58+dx*t-dy*s,58+dy*t+dx*s) for t,s in [(0,0),(16,3),(32,0),(19,-3)]]
                d.polygon(pts,fill=grey(148 if angle%90 else 225),outline=grey(108))
            d.ellipse((51,51,65,65),outline=grey(87),width=2)
    elif name in ('iron','copper','ribs'):
        for xx in (3,8,107,112):line([(xx,0),(xx,115)],(103 if xx%2 else 225),2)
        if name=='ribs':
            for xx in range(16,112,12):
                line([(xx,0),(xx,115)],132,4);line([(xx+3,0),(xx+3,115)],231,2)
        for xx in (8,107):
            for yy in (8,56,106):
                d.ellipse((xx-3,yy-3,xx+3,yy+3),fill=grey(104));d.point((xx-1,yy-1),fill=grey(232))
    elif name=='oak':
        for xx in (0,39,79):
            line([(xx,0),(xx+1,115)],68,3)
            for _ in range(11):
                xx0=xx+rng.randrange(4,36); yy=rng.randrange(-10,100)
                line([(xx0,yy),(xx0-1,yy+14),(xx0+1,yy+23)],rng.randrange(127,201))
    elif name=='marble':
        for _ in range(16):
            offset,phase=rng.randrange(TILE),rng.random()*math.tau
            amp=rng.uniform(4,12)
            tone=rng.randrange(120,172)
            for repeat in (-1,0,1):
                pts=[(offset+repeat*TILE+y+amp*math.sin(math.tau*y/TILE+phase)
                      +3*math.sin(3*math.tau*y/TILE-phase),y) for y in range(0,TILE+1,2)]
                line(pts,tone,1)
    elif name in ('lancet','lozenge','star'):
        # Coloured leaded panels can also break up the flash from a storm outside.
        palette={'lancet':[(171,203,214),(214,175,112),(98,138,153),(141,74,68)],
                 'lozenge':[(126,180,166),(159,202,180),(76,132,123),(150,164,130)],
                 'star':[(102,123,173),(133,115,149),(219,176,103),(75,91,136)]}[name]
        for j in range(-1,8):
            for i in range(-1,7):
                cx,cy=22*i+(j%2)*11,20*j
                pts=[(cx,cy-20),(cx+11,cy),(cx,cy+20),(cx-11,cy)]
                d.polygon(pts,fill=rng.choice(palette),outline=(54,61,60),width=2)
        if name!='lozenge':
            d.ellipse((31,31,85,85),outline=(233,186,96),width=4)
            d.ellipse((35,35,81,81),outline=(55,56,64),width=2)
            for i in range(8):
                a=i*math.pi/4
                line([(58,58),(58+24*math.sin(a),58+24*math.cos(a))],80,2)
    elif name=='water':
        for _ in range(62):
            xx,yy=rng.randint(-15,115),rng.randrange(116)
            line([(xx,yy),(xx+7,yy-1),(xx+18,yy-1)],rng.randrange(176,235))
    elif name=='linen':
        for yy in (6,109):
            for xx in range(4,TILE-3,6):line([(xx,yy),(xx+3,yy+1)],110)
    return image


if __name__=='__main__':
    atlas=np.zeros((512,512,3),np.uint8)
    for i,name in enumerate(SWATCHES):
        px,py=(i%4)*SIDE,(i//4)*SIDE
        atlas[py:py+SIDE,px:px+SIDE]=np.pad(np.asarray(paint(name,1423+i)),((PAD,PAD),(PAD,PAD),(0,0)),mode='wrap')
    Image.fromarray(atlas).save(ROOT/'textures/dungeon_detail.png',compress_level=9)
    # Only geometry marked emissive samples this mask: dark lead and details
    # in stained glass stay dark while bright panes and ember grain radiate.
    luminance=atlas.astype(np.float32) @ np.array([.2126,.7152,.0722],np.float32)
    emission=np.clip((luminance-36.)/170.,0.,1.)
    Image.fromarray(np.rint(emission*255).astype('uint8')).save(ROOT/'textures/dungeon_emission.png',compress_level=9)
