"""Paint both hands into the shipping skin atlas, in bind-pose anatomical UVs."""
from math import pi
from pathlib import Path
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from library.skin_uv import DIGITS, SIZE, rect

# Each trunk runs shoulder to wrist, or wrist to metacarpals. Shared endpoints
# cross the seam between the forearm and hand. Side branches taper and dissolve.
TRUNKS = {
    'L': [(.24,.33,.19,.29,.33,.26,.31),(.71,.64,.78,.72,.59,.65,.67)],
    'R': [(.19,.22,.33,.39,.26,.34,.24),(.70,.81,.73,.61,.72,.67,.72)],
}
PALM = {
    'L': [(.31,.28,.34,.29,.19),(.67,.70,.64,.78,.77)],
    'R': [(.24,.33,.29,.24,.33),(.72,.63,.70,.76,.67)],
}


def interpolate(points):
    """Catmull–Rom curve through authored points in cylindrical UV space."""
    pts=np.array(points)
    seq=np.vstack((pts[0],pts,pts[-1]))
    out=[]
    for a,b,c,d in zip(seq,seq[1:],seq[2:],seq[3:]):
        for t in np.linspace(0,1,13,endpoint=False):
            out.append(.5*(2*b+(-a+c)*t+(2*a-5*b+4*c-d)*t*t+(-a+3*b-3*c+d)*t*t*t))
    return np.asarray([*out,pts[-1]])


def vessel_field(side,region,w,h,rng):
    strokes=[]
    if region in ('arm','palm'):
        network=(TRUNKS if region=='arm' else PALM)[side]
        for n,xs in enumerate(network):
            pts=np.stack((xs,np.linspace(0,1,len(xs))),axis=1)
            trunk=interpolate(pts)
            strokes.append((pts,3.1 if region=='arm' else 2.55,False))
            for j,t in enumerate((.18,.37,.56,.71,.86)):
                if region=='palm' and j%2: continue
                x=np.interp(t,trunk[:,1],trunk[:,0])
                sign=(-1)**(j+n+(side=='L'))
                extent=rng.uniform(.074,.145)*sign
                start=max(.015,t-rng.uniform(.08,.17))
                branch=[(x+extent,start),(x+extent*.72,start+.018),(x+extent*.30,t-.012),(x,t)]
                strokes.append((branch,1.65,True))
                if j%2==0:
                    strokes.append(([(x+extent*1.08,start+.07),(x+extent*.77,start+.03),
                                     (x+extent*.72,start+.018)],.95,True))
        # Oblique connecting veins on the radial/ulnar sides remain visible as
        # the wearer turns the wrist. The back of each hand has its own fan.
        if region=='arm':
            left=side=='L'
            diagonals=([(.96,.16),(.93,.28),(.83,.39),(.81,.46),(.72,.50)],
                       [(.32,.34),(.43,.43),(.47,.58),(.53,.70),(.62,.78)],
                       [(.04,.57),(.075,.66),(.06,.76),(.17,.88),(.25,.94)]) if left else (
                       [(.48,.16),(.49,.28),(.57,.41),(.64,.51)],
                       [(.91,.48),(.87,.56),(.91,.69),(.84,.79),(.67,.88)],
                       [(.028,.43),(.08,.54),(.07,.70),(.18,.83),(.32,.92)])
        else:
            diagonals=([(.30,.16),(.37,.28),(.42,.49),(.48,.61),(.50,.88)],
                       [(.33,.42),(.23,.50),(.16,.66),(.07,.78),(.045,.94)],
                       [(.68,.36),(.62,.49),(.59,.69),(.54,.85)]) if side=='L' else (
                       [(.24,0),(.16,.18),(.14,.38),(.05,.60),(.035,.93)],
                       [(.30,.43),(.37,.50),(.41,.74),(.49,.90)],
                       [(.74,.52),(.83,.58),(.88,.77),(.90,.91)])
        for poly in diagonals:
            strokes.append((poly,2.35 if region=='arm' else 1.95,False))
        # The radial branch sweeps across the distal forearm and forks over the
        # carpals. The right arm crosses u=1; wrap the brush onto the other edge.
        if region=='arm' and side=='L':
            radial=[(.64,.43),(.57,.53),(.58,.61),(.49,.70),(.46,.79),(.40,.84),(.42,.91),(.46,1)]
            tributaries=[[(.32,.71),(.37,.74),(.40,.79),(.405,.84)],
                         [(.60,.78),(.57,.82),(.52,.84),(.46,.92),(.425,.94)],
                         [(.28,.90),(.34,.92),(.36,.96),(.455,.99)]]
        elif region=='arm':
            radial=[(1.10,.40),(1.04,.52),(1.07,.62),(1.035,.70),(.985,.765),(.98,.81),
                    (1.025,.875),(1.012,.94),(.99,1)]
            tributaries=[[(.82,.68),(.86,.72),(.89,.78),(.94,.79),(.98,.81)],
                         [(1.18,.72),(1.14,.77),(1.10,.80),(1.095,.835),(1.023,.875)],
                         [(.89,.88),(.91,.91),(.97,.94),(1.004,.955)]]
        elif side=='L':
            radial=[(.46,0),(.42,.15),(.45,.26),(.39,.39),(.37,.56),(.39,.70),(.42,.91)]
            tributaries=[[(.19,.92),(.21,.77),(.25,.70),(.27,.62),(.37,.55)],
                         [(.49,.85),(.48,.74),(.44,.68),(.38,.64)]]
        else:
            radial=[(.99,0),(1.06,.09),(1.09,.23),(1.16,.34),(1.19,.48),(1.21,.61),(1.21,.80),(1.18,.96)]
            tributaries=[[(1.04,.89),(1.06,.77),(1.06,.69),(1.12,.59),(1.19,.48)],
                         [(1.35,.93),(1.32,.79),(1.28,.72),(1.25,.58),(1.185,.46)],
                         [(.98,.71),(1.01,.57),(1.02,.48),(1.09,.36),(1.115,.27)]]
        strokes.append((radial,3.5 if region=='arm' else 2.85,False))
        for poly in tributaries:
            strokes.append((poly,2.35,True))
    elif region in DIGITS:
        k=DIGITS.index(region)
        x=.20+.025*k+(.08 if side=='R' else 0)
        strokes.append(([(x+.07,0),(x,.20),(x+.10,.46),(x+.065,.66),(x+.17,.90)],1.3,False))
        strokes.append(([(x-.09,.34),(x+.03,.43),(x+.10,.46)],.8,True))
    scale=4
    mask=Image.new('L',(w*scale,h*scale))
    draw=ImageDraw.Draw(mask)
    for points,width,branch in strokes:
        curve=interpolate(points)*[w*scale,h*scale]
        for j,(a,b) in enumerate(zip(curve,curve[1:])):
            t=j/(len(curve)-1)
            taper=.18+.82*t if branch else (.59+.36*np.sin(pi*t)+.05*np.sin(7*pi*t))
            for shift in [-w*scale,0,w*scale]:
                if min(a[0],b[0])+shift>w*scale or max(a[0],b[0])+shift<0:
                    continue
                draw.line(((a[0]+shift,a[1]),(b[0]+shift,b[1])),fill=int(140+110*taper),
                          width=max(1,round(scale*width*taper)))
    return mask.resize((w,h),Image.Resampling.LANCZOS)


def region_image(side, region):
    _,_,w,h=rect(side,region)
    index=('arm','palm',*DIGITS,'tip','nail','cap').index(region)
    rng=np.random.default_rng(7721+index*321+(521 if side=='L' else 0))
    u,v=np.meshgrid(np.linspace(0,1,w),np.linspace(0,1,h))
    warm=(1-np.sin(2*pi*u))/2
    arm=region=='arm'; palm=region=='palm'; digit=region in DIGITS
    # The finish atlas alpha packs vessel cores above neutral and skin folds below it.
    signal=np.full((h,w),128.)
    if region=='nail':
        # Root half-moon, bruised nail bed and chalky distal free edge.
        field=np.broadcast_to([186.,163.,167.],(h,w,3)).copy()
        root=np.exp(-((u-.5)/.42)**2-((v-.13)/.21)**2)
        rim=np.clip((v-.74)*6,0,1)
        field+=root[:,:,None]*[20,22,17]+rim[:,:,None]*[29,33,23]
        field+=np.cos(u*48)[:,:,None]*[1.8,1.4,1.7]
        rough=np.full((h,w),99.)
    else:
        field=np.broadcast_to([202.,201.,182.],(h,w,3)).copy()
        warmth=warm*(.85 if palm or digit else .65) if region!='tip' else np.full((h,w),.75)
        field+=warmth[:,:,None]*[12,-7,-2]
        # Subdermal mottling and old bruises have soft cores and an olive halo.
        phase=.8 if side=='R' else 2.4
        broad=np.sin(2*pi*(3*u+.55*v)+phase)*np.cos(v*14+phase)
        mottled=np.sin(2*pi*(7*u+.7*v)+phase+np.sin(v*18))*np.cos(v*23+phase)
        field+=broad[:,:,None]*[3.5,2.8,4.1]+mottled[:,:,None]*[2.2,2.5,3.]
        if arm or palm:
            for _ in range(7 if arm else 4):
                x,y=rng.uniform(.06,.94),rng.uniform(.05,.95)
                d=((u-x)/rng.uniform(.04,.12))**2+((v-y)/rng.uniform(.05,.15))**2
                field+=np.exp(-d*.6)[:,:,None]*[-4,-2,-6]+np.exp(-d*1.8)[:,:,None]*[-9,-18,1]
        mask=vessel_field(side,region,w,h,rng)
        signal+=127*np.asarray(mask.filter(ImageFilter.GaussianBlur(.60)),dtype=float)/255
        # Purple-cyan deep vein, diffuse greenish halo, sunken violet capillaries.
        for sigma,delta in [(4.2,[-25,-19,-8]),(1.45,[-44,-34,-18]),(.40,[-15,-17,-7])]:
            band=np.array(mask.filter(ImageFilter.GaussianBlur(sigma)),dtype=float)/255
            field+=band[:,:,None]*delta
        if palm or digit:
            creases=np.zeros((h,w))
            lines=(.30,.46,.69) if palm else (.27,.52,.76)
            for j,level in enumerate(lines):
                path=level+.033*np.sin(2*pi*u+phase+j)+(.045*np.sin(4*pi*u+j) if palm else 0)
                creases+=np.exp(-((v-path)/(.008 if palm else .014))**2)
            signal-=128*np.clip(creases,0,1)*(.5+.5*warm)
            field+=(creases*warm)[:,:,None]*[-31,-30,-22]
        if region=='tip':
            ridges=np.sin(v*72+np.cos(u*2*pi)*4)
            field+=ridges[:,:,None]*[2,1,1]
        rough=164+warm*21
    fine=rng.normal(0,1.65,(h,w))
    field+=fine[:,:,None]
    orm=np.stack([np.full((h,w),255),rough+fine,np.zeros((h,w)),signal],axis=2)
    return np.uint8(np.clip(field,0,255)), np.uint8(np.clip(orm,0,255))


def main():
    colour=np.full((SIZE,SIZE,3),(204,198,183),dtype=np.uint8)
    orm=np.full((SIZE,SIZE,4),(255,173,0,128),dtype=np.uint8)
    for side in ('L','R'):
        for region in ('arm','palm',*DIGITS,'tip','nail','cap'):
            x,y,w,h=rect(side,region)
            for atlas,tile in zip((colour,orm),region_image(side,region)):
                # Duplicate the edge texels, including the wrap seam, into gutters.
                atlas[y-2:y+h+2,x-2:x+w+2]=np.pad(tile,((2,2),(2,2),(0,0)),mode='edge')
    # Four five-pixel injury ribbons fit between the padded arm and palm UV islands.
    # Lengthwise streaks keep tendon and muscle legible at first-person distances.
    for index,(base,striation,roughness) in enumerate((
            ((117,32,41),(64,28,23),108), ((164,119,98),(59,49,40),125),
            ((186,161,120),(41,38,29),165), ((83,14,22),(66,27,27),70))):
        y,x=np.mgrid[:5,:128]
        filaments=(1+np.sin(.105*x+2.1*y+.8*np.sin(x*.13)))*.5
        pores=np.cos(.84*x+y*1.82)*.13
        colour[255:260,index*128:(index+1)*128]=np.clip(
            np.array(base)+(filaments+pores)[:,:,None]*striation,0,255).astype('uint8')
        orm[255:260,index*128:(index+1)*128]=[255,roughness,0,128]
    for filename,atlas in [('player_skin',colour),('player_skin_orm',orm)]:
        Image.fromarray(atlas).save(ROOT/'textures'/f'{filename}.png',compress_level=9)


if __name__=='__main__':
    main()
