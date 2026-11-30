"""Draw the Vesper surface atlas. RGB detail is combined with each mesh's vertex tint."""
from pathlib import Path
import sys
import math
import numpy as np
from PIL import Image, ImageDraw
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from library.materials import SURFACES,CELL,GUTTER,SIZE
from library.paid_microdetail import apply as paid_microdetail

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
    elif name in ('leather','stone','ceramic'):
        field+=8*np.cos(y*.22+warp)*np.sin(x*.27+warp)
    elif name in ('iron','brass','steel'):
        field+=5*np.cos(y*1.5)+8*np.sin(x*.07+y*.05)
    elif name=='glass':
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
    if name in ('bone','stone','ceramic'):
        for _ in range({'bone':4,'stone':9,'ceramic':7}[name]):
            a,b=map(int,rng.integers(0,n,2))
            pts=[(a,b)]
            for step in range(5):
                a+=int(rng.integers(-7,8)); b+=int(rng.integers(3,11))
                pts.append((a,b))
            d.line(pts,fill=169 if name=='stone' else 188)
            a,b=pts[2]
            d.line([(a,b),(a-6,b+2),(a-10,b+8)],fill=188)
    if name in ('wax','wood'):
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

def organic_tile(name, idx):
    n=CELL-2*GUTTER
    y,x=(np.mgrid[:n,:n]+.5)/n
    rng=np.random.default_rng(709+idx)
    grain=rng.normal(0,2.3,(n,n))
    tau=2*math.pi
    if name=='hide':
        # Swept brindling changes direction down the flank. The pale forehead
        # blaze sits on the -Y meridian of the kit's ellipsoid unwrap.
        wave=5*x+.55*y+.23*np.sin(tau*(y+.16*np.sin(tau*x)))
        brindle=np.maximum(0,np.cos(tau*wave))**2
        blaze=np.exp(-((x-.75)/(.023+.045*y))**2)
        tear=np.exp(-((np.abs(x-.75)-.09-.024*y)/.023)**2)*(1-blaze)
        value=217-55*brindle-29*tear+25*blaze+grain
        # Short, tapering guard hairs sit in tufts and follow the stripe flow.
        hair=Image.new('L',(n,n),128)
        draw=ImageDraw.Draw(hair)
        for _ in range(780):
            u,v=rng.integers(0,n,2)
            height=int(rng.integers(2,7))
            dx=round(height*(.32+.48*math.cos(tau*v/n)))
            draw.line([(u,v),(u+dx,v+height)],fill=int(rng.choice((103,114,140,151))))
        value+=np.asarray(hair).astype(float)-128
        rgb=np.stack((value+5,value+1,value-4-7*brindle),axis=-1)
        rough=203+23*brindle-11*blaze+grain
        metal=np.zeros_like(x)
    elif name=='scale':
        # Accretion lines wrap around radiating flutes. Pitch and thickness
        # vary along each ridge, leaving smaller worn lamellae at the lip.
        dx=x-.5
        dy=1.09-y
        radius=np.hypot(dx,dy)
        theta=np.arctan2(dx,dy)
        flute=.5+.5*np.cos(18*theta+.32*np.sin(5*radius+2*theta))
        growth=radius*8+.12*np.sin(13*theta)+.06*np.sin(29*theta)
        phase=growth%1.
        lip=np.exp(-((phase-.31)/.14)**2)
        seam=np.exp(-((phase-.51)/.11)**2)
        pearl=np.sin(18*radius+4*theta)
        value=183+43*flute+23*lip-37*seam+grain
        rgb=np.stack((value+7*pearl,value+5*flute,value-8*pearl),axis=-1)
        rough=159-56*lip-26*flute+28*seam+grain
        metal=14+13*flute
    else:
        # Bundles of fine, curved mantle fibres gather into wider wet folds.
        flow=x+.10*np.sin(tau*(y*.76+x*.25))+.032*np.sin(tau*(2*y-x))
        fold=(1+np.cos(tau*6*flow))*.5
        fibre=(1+np.cos(tau*(28*flow+.12*np.sin(tau*y))))*.5
        branch=np.abs(x-.44-.18*np.sin(tau*y*.71)-.11*np.abs(np.sin(tau*y*2.1)))
        vein=np.exp(-(branch/.013)**2)
        value=176+44*fold+19*fibre-32*vein+grain
        rgb=np.stack((value+13,value-8+3*fibre,value-3+7*vein),axis=-1)
        rough=115-44*fold-16*fibre+18*vein+grain
        metal=np.zeros_like(x)
    detail=np.clip(rgb,0,255).astype('uint8')
    orm=np.stack((np.full_like(x,255),rough,metal),axis=-1)
    return detail,np.clip(orm,0,255).astype('uint8')

def vascular_paint(name):
    # Positions are local to the 116 px organic tile. The upper and lower
    # edges share a trunk so wraps meet along lengthwise injury tubes.
    n = CELL-2*GUTTER
    y,x = (np.mgrid[:n,:n]+.5)/n
    if name=='hide':
        x = 1.-x
        y = (y+.37)%1.
    vessels = np.zeros_like(x)
    # Discrete centreline knots keep fine tributaries joined to the main vein.
    paths = [
        (.029, .020, [(.48,-.06),(.49,.04),(.52,.13),(.47,.23),(.43,.34),
                       (.51,.47),(.55,.57),(.50,.69),(.47,.77),(.50,.90),(.48,1.06)]),
        (.020, .005, [(.43,.34),(.34,.32),(.26,.24),(.18,.22),(.13,.15),(.07,.13)]),
        (.014, .004, [(.26,.24),(.23,.16),(.25,.11),(.22,.06)]),
        (.016, .004, [(.52,.13),(.63,.15),(.70,.11),(.73,.07),(.82,.06)]),
        (.023, .006, [(.55,.57),(.66,.53),(.72,.45),(.83,.43),(.90,.33),(.94,.32)]),
        (.013, .004, [(.72,.45),(.74,.38),(.71,.32),(.74,.27)]),
        (.016, .004, [(.47,.77),(.35,.71),(.27,.72),(.20,.65),(.12,.62)]),
        (.014, .004, [(.50,.90),(.59,.82),(.70,.81),(.77,.75)]),
    ]
    for start,end,knots in paths:
        for i,((ax,ay),(bx,by)) in enumerate(zip(knots,knots[1:])):
            dx,dy = bx-ax,by-ay
            t = np.clip(((x-ax)*dx+(y-ay)*dy)/(dx*dx+dy*dy),0.,1.)
            r = start+(end-start)*(i+t)/(len(knots)-1)
            d2 = ((x-ax-t*dx)**2+(y-ay-t*dy)**2)/(r*r)
            vessels = np.maximum(vessels,.67*np.exp(-1.65*d2)+.22*np.exp(-.19*d2))
    wobble = .024*np.sin(2*math.pi*(3*y+x))+.014*np.sin(2*math.pi*(2*x-y))
    bruising = np.zeros_like(x)
    for cx,cy,rx,ry,depth in [(.29,.30,.19,.13,.61),(.71,.49,.14,.18,.47),
                               (.45,.83,.20,.085,.57),(.18,.67,.080,.067,.34)]:
        rr = ((x+wobble-cx)/rx)**2+((y-wobble*.5-cy)/ry)**2
        bruising = np.maximum(bruising,depth*np.exp(-1.4*rr))
    injury = 1.-(1.-vessels)*(1.-bruising)
    return np.rint(255*np.clip(1.-injury,.08,1.)).astype(np.uint8)

def main():
    base=np.zeros((SIZE,SIZE,3),dtype=np.uint8)
    orm=np.zeros_like(base)
    paint=np.full((SIZE,SIZE),255,dtype=np.uint8)
    for idx,(name,(_,roughness,metalness)) in enumerate(SURFACES.items()):
        j,i=divmod(idx,4)
        region=np.s_[j*CELL:(j+1)*CELL,i*CELL:(i+1)*CELL]
        if name in ('blood','hide','scale','wax'):
            # Shared RGB swatches stay intact. Only tagged living surfaces read vascular alpha.
            paint[region]=np.pad(vascular_paint(name),GUTTER,mode='edge')
        if name in ('hide','scale','blood'):
            colour,packed=organic_tile(name,idx)
            padding=((GUTTER,GUTTER),(GUTTER,GUTTER),(0,0))
            base[region]=np.pad(colour,padding,mode='edge')
            orm[region]=np.pad(packed,padding,mode='edge')
            continue
        tile_pattern=pattern(name,idx)
        original=np.pad(tile_pattern,GUTTER,mode='edge')
        value=np.pad(paid_microdetail(name,tile_pattern),GUTTER,mode='edge')
        base[region]=value[:,:,None]
        tile=orm[region]
        tile[:,:,0]=255
        tile[:,:,1]=np.clip(roughness*255+(225.-original)*.43,0,255)
        tile[:,:,2]=np.clip(metalness*255-np.maximum(0,196.-original)*.8,0,255)
    out=ROOT/'textures'
    out.mkdir(exist_ok=True)
    for name,array in [('ward_detail',np.dstack((base,paint))),('ward_orm',orm)]:
        Image.fromarray(array).save(out/(name+'.png'),optimize=True)

if __name__=='__main__': main()
