"""Draw the Vesper surface atlas. RGB detail is combined with each mesh's vertex tint."""
from pathlib import Path
import sys
import math
import numpy as np
from PIL import Image, ImageDraw
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from library.materials import SURFACES,CELL,GUTTER,SIZE

def pattern(name,idx):
    n=CELL-2*GUTTER
    y,x=np.mgrid[:n,:n]
    rng=np.random.default_rng(239+idx)
    noise=rng.normal(0,4,(n,n))
    warp=np.sin(y*.071)+np.sin(x*.049)
    field=np.full((n,n),229.)
    if name in ('cloth','velvet'):
        field+=8*np.sin(x*1.53)*np.cos(y*1.61)+7*np.cos(x*.28+warp)
    elif name in ('wood','bone','wax'):
        field+=9*np.sin(x*.34+3*np.sin(y*.06)+warp)+6*np.cos(x*.13+warp)
    elif name in ('hide','leather','stone','ceramic'):
        field+=8*np.cos(y*.22+warp)*np.sin(x*.27+warp)
    elif name in ('iron','brass','steel'):
        field+=5*np.cos(y*1.5)+8*np.sin(x*.07+y*.05)
    elif name in ('glass','blood'):
        field+=10*np.sin(x*.16+y*.12+warp)+4*np.sin(y*.38)
    im=Image.fromarray(np.clip(field+noise,0,255).astype('uint8'))
    d=ImageDraw.Draw(im)
    if name=='cloth':
        for y0 in (9,n-10):
            d.line((0,y0,n,y0),fill=166,width=2)
            for i in range(0,n,9): d.line((i,y0-2,i+4,y0+2),fill=247)
    if name in ('iron','brass','steel'):
        for _ in range(32):
            a,b=map(int,rng.integers(2,n-2,2))
            d.line((a,b,a+int(rng.integers(4,19)),b-2),fill=int(rng.integers(165,222)))
        if name=='iron':
            for a in (9,n-10):
                for b in (9,n-10):
                    d.ellipse((a-3,b-2,a+3,b+3),fill=150)
                    d.ellipse((a-2,b-3,a+2,b+1),fill=244)
        if name=='brass':
            for a in (9,n-10):
                d.line((a,0,a,n),fill=155,width=2)
                for b in range(5,n,14): d.polygon([(a,b),(a+4,b+6),(a,b+10),(a-4,b+6)],fill=205)
    if name in ('bone','stone','ceramic','blood'):
        for _ in range({'bone':4,'stone':9,'ceramic':7,'blood':12}[name]):
            a,b=map(int,rng.integers(0,n,2))
            pts=[(a,b)]
            for step in range(5):
                a+=int(rng.integers(-7,8)); b+=int(rng.integers(3,11))
                pts.append((a,b))
            d.line(pts,fill=169 if name in ('stone','blood') else 188)
            a,b=pts[2]
            d.line([(a,b),(a-6,b+2),(a-10,b+8)],fill=188)
    if name=='scale':
        for j,y0 in enumerate(range(-10,n+10,12)):
            for a in range(-18,n+18,21):
                a+=10*(j%2)
                d.arc((a,y0-5,a+20,y0+14),0,180,fill=141,width=2)
                d.arc((a+1,y0-6,a+19,y0+11),10,168,fill=248)
    if name in ('hide','wax','wood'):
        for _ in range(14):
            a,b=map(int,rng.integers(1,n-1,2))
            d.arc((a-4,b-10,a+5,b+8),25,207,fill=191)
    if name=='parchment':
        for b in range(16,100,10):
            d.line((12,b,27+int(rng.integers(28,70)),b),fill=155)
        d.ellipse((77,73,94,90),outline=165,width=2)
    if name=='leather':
        for a in (7,n-9):
            d.line((a,0,a,n),fill=145)
            for b in range(0,n,8): d.line((a+2,b,a+3,b+4),fill=245,width=2)
    if name in ('velvet','glass'):
        for a,b in [(30,29),(86,86)]:
            w=10 if name=='velvet' else 3
            d.line([(a,b-15),(a+w,b),(a,b+15),(a-w,b),(a,b-15)],fill=203)
    return np.asarray(im)

def main():
    base=np.zeros((SIZE,SIZE,3),dtype=np.uint8)
    orm=np.zeros_like(base)
    for idx,(name,(_,roughness,metalness)) in enumerate(SURFACES.items()):
        value=np.pad(pattern(name,idx),GUTTER,mode='edge')
        j,i=divmod(idx,4)
        region=np.s_[j*CELL:(j+1)*CELL,i*CELL:(i+1)*CELL]
        base[region]=value[:,:,None]
        tile=orm[region]
        tile[:,:,0]=255
        tile[:,:,1]=np.clip(roughness*255+(225.-value)*.43,0,255)
        tile[:,:,2]=np.clip(metalness*255-np.maximum(0,196.-value)*.8,0,255)
    out=ROOT/'textures'
    out.mkdir(exist_ok=True)
    for name,array in [('ward_detail',base),('ward_orm',orm)]:
        Image.fromarray(array).save(out/(name+'.png'),optimize=True)

if __name__=='__main__': main()
