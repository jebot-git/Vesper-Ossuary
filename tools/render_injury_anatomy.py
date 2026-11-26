"""Render the actual native lit anatomy geometry, using the shipped ward atlas."""
import argparse
from pathlib import Path
import subprocess
import tempfile
import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT=Path(__file__).resolve().parents[1]
ACTORS=[
    ('bridle_hound','Bridle Hound','Right foreleg  /  hinged jaw'),
    ('ink_surgeon','Ink Surgeon','Accessory forearm  /  ulna lancet'),
    ('hearth_chimera','Hearth Chimera','Hind shin  /  lung bellows'),
    ('window_moth','Window Moth','Hindwing  /  veined sail'),
    ('salter_of_names','Salter of Names','Right claw  /  antler of bone'),
    ('lamp_medusa','Lamp Medusa','Tentacle  /  coiling siphon'),
    ('warden','Warden','Right forearm  /  tooth-lined bloom'),
    ('vesper_astronomer','Vesper Astronomer','Right forearm  /  tendon harp')]
CELL,H=242,158
def label(sheet,point,text,scale,colour):
    font=ImageFont.load_default_imagefont()
    mask=Image.new('L',(round(font.getlength(text))+2,14))
    ImageDraw.Draw(mask).text((0,0),text,fill=255,font=font)
    mask=mask.resize((mask.width*scale,mask.height*scale),Image.Resampling.NEAREST)
    sheet.paste(colour,(point[0],point[1],point[0]+mask.width,point[1]+mask.height),mask)


def unit(v):
    return v/np.maximum(1e-14,np.linalg.norm(v,axis=-1,keepdims=True))


def project(v):
    eye=unit(np.array([.34,.15,1.]))
    x=unit(np.cross([0,1,0],eye))
    y=np.cross(eye,x)
    return np.stack((v@x,v@y,v@eye),axis=-1)


def raster(mesh,atlas,scale):
    world=mesh[:,:3].reshape(-1,3,3)
    proj=project(world)
    p=proj.reshape(-1,3)
    offset=(p.min(0)+p.max(0))*.5
    xy=(proj[:,:,:2]-offset[:2])*[scale,-scale]+[CELL*.5,H*.5]
    depth=np.full((H,CELL),-1e9)
    n=unit(np.cross(world[:,1]-world[:,0],world[:,2]-world[:,0]))
    # Opposite winding is used on some of the original two-sided shell parts.
    eyes=unit(np.array([.34,.15,1.]))
    n=np.where((n@eyes)[:,None]<0,-n,n)
    warm_light=np.maximum(0,n@unit(np.array([-.67,.83,.46])))
    fill=np.maximum(0,n@unit(np.array([.61,.22,-.71])))
    light=np.array([.46,.46,.50])+warm_light[:,None]*[.80,.70,.61]+fill[:,None]*[.30,.38,.44]
    rows=np.linspace(0,1,H)[:,None,None]
    pix=np.clip(np.broadcast_to([31,36,39],(H,CELL,3)) + rows*[14,11,9],0,255).astype(np.uint8)
    raw=mesh.reshape(-1,3,8)
    for i,points in enumerate(xy):
        (ax,ay),(bx,by),(cx,cy)=points
        area=(by-cy)*(ax-cx)+(cx-bx)*(ay-cy)
        if abs(area)<1e-5:continue
        x0=max(0,int(points[:,0].min())); x1=min(CELL-1,int(np.ceil(points[:,0].max())))
        y0=max(0,int(points[:,1].min())); y1=min(H-1,int(np.ceil(points[:,1].max())))
        if x1<x0 or y1<y0:continue
        y,x=np.ogrid[y0:y1+1,x0:x1+1]
        x=x+.5;y=y+.5
        a=((by-cy)*(x-cx)+(cx-bx)*(y-cy))/area
        b=((cy-ay)*(x-cx)+(ax-cx)*(y-cy))/area;c=1-a-b
        z=a*proj[i,0,2]+b*proj[i,1,2]+c*proj[i,2,2]
        buf=depth[y0:y1+1,x0:x1+1]
        valid=(a>=0)&(b>=0)&(c>=0)&(z>buf)
        if not valid.any():continue
        weights=np.stack((a[valid],b[valid],c[valid]),axis=1)
        uv=weights@raw[i,:,6:8]
        ink=atlas[(uv[:,1]*511).astype(int),(uv[:,0]*511).astype(int)]
        tint=weights@raw[i,:,3:6]
        colour=np.clip(ink*(tint*light[i]).clip(0,1.3)**(1/2.2),0,255)
        region=pix[y0:y1+1,x0:x1+1];region[valid]=colour.astype(np.uint8)
        buf[valid]=z[valid]
    return Image.fromarray(pix)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--checker',type=Path,default=ROOT/'build/check_dungeon_anatomy')
    args=parser.parse_args()
    atlas=np.asarray(Image.open(ROOT/'textures/ward_detail.png').convert('RGB'))
    sheet=Image.new('RGB',(CELL*5+36,(H+45)*8+93),(23,25,27))
    label(sheet,(18,8),'DENIZEN PHYSIOLOGY',2,'#e6d7c4')
    for j,caption in enumerate(['Resting anatomy','Exposed tissue','Weapon extension','Separation','Collapse']):
        label(sheet,(22+j*CELL,42),caption,2,'#bda890')
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run([args.checker.resolve(),ROOT,tmp],check=True)
        for i,(slug,title,description) in enumerate(ACTORS):
            row=74+i*(H+45)
            label(sheet,(18,row),title,2,'#e3d8cb')
            label(sheet,(310,row+6),description,1,'#bca58a')
            meshes=[np.fromfile(Path(tmp)/f'{slug}-{s}.bin',dtype='<f4').reshape(-1,8) for s in range(5)]
            dims=np.array([np.ptp(project(m[:,:3]),axis=0) for m in meshes])
            scale=min((CELL-13)/dims[:,0].max(),(H-11)/dims[:,1].max())
            for j,m in enumerate(meshes):
                sheet.paste(raster(m,atlas,scale),(18+j*CELL,row+28))
    sheet.save(ROOT/'review/enemy-injuries.jpg',quality=93,subsampling=0)


if __name__=='__main__':
    main()
