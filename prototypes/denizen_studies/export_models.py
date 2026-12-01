"""Portable, bounded-triangle models from the illustrated humanoid study recipes."""
from heapq import heappush, heappop
import json
from pathlib import Path
import struct
import sys
import zlib
import numpy as np

BASE=Path(__file__).resolve().parent
sys.path.insert(0,str(BASE))
from render import topology, pose_part

pack=struct.pack
# Four or more radial samples preserve elbows and fingers. Larger surfaces
# receive the next tessellation level first according to their projected area.
LEVELS=[(4,2),(6,3),(8,4),(10,6),(12,8),(16,10)]
def samples(kind,level):
    n,m=LEVELS[level]
    return (n,max(3,m)) if kind in ('ring','cone','box','foot') else (n,m)

def tessellate(parts):
    levels=[0]*len(parts)
    def cost(i,l):
        n,m=samples(parts[i][0],l)
        return 2*n*m
    def candidate(i,l):
        dims=sorted(map(abs,parts[i][4:7]),reverse=True)
        return (-(dims[0]*dims[1])/(cost(i,l)**1.25), i)
    budget=5000-sum(cost(i,0) for i in range(len(parts)))
    heap=[]
    for i in range(len(parts)):heappush(heap,candidate(i,0))
    while heap:
        _,i=heappop(heap)
        cur=levels[i]
        delta=cost(i,cur+1)-cost(i,cur)
        if delta>budget:continue
        levels[i]+=1
        budget-=delta
        if levels[i]+1<len(LEVELS):heappush(heap,candidate(i,cur+1))
    return levels

def geometry(form):
    groups=[]
    nv=0
    pieces=[]
    for i,(p,level) in enumerate(zip(form['parts'],tessellate(form['parts']))):
        kind=p[0]
        n,m=samples(kind,level)
        xyz,quads=topology(kind,n,m)
        coords=pose_part(p,xyz,i)[0]
        # Expand the longitude seam so each face has local UVs.
        ids=np.arange(len(coords)).reshape(m+1,n)
        coords=coords[np.column_stack((ids,ids[:,0])).ravel()]
        start=(np.arange(m)[:,None]*(n+1)+np.arange(n)).ravel()
        q=np.stack((start,start+n+1,start+n+2,start+1),axis=1)
        if kind=='ring':q=q[:,::-1]
        tri=np.concatenate((q[:,[0,1,2]],q[:,[0,2,3]]))
        corner=coords[tri]
        cross=np.cross(corner[:,1]-corner[:,0],corner[:,2]-corner[:,0])
        valid=np.linalg.norm(cross,axis=1)>1e-12
        tri,cross=tri[valid],cross[valid]
        if not len(tri):continue
        _,inverse=np.unique(np.round(coords,8),axis=0,return_inverse=True)
        normals=np.zeros((inverse.max()+1,3))
        for c in range(3):np.add.at(normals,inverse[tri[:,c]],cross)
        normals/=np.maximum(np.linalg.norm(normals,axis=1,keepdims=True),1e-12)
        u,v=np.meshgrid(np.linspace(.03,.97,n+1),np.linspace(.03,.97,m+1))
        tile=int(p[7])
        uv=np.column_stack(((tile%2+u.ravel())/2,(tile//2+v.ravel())/2))
        used,indices=np.unique(tri.ravel(),return_inverse=True)
        if nv+len(used)>4096:
            groups.append(join(pieces));pieces=[];nv=0
        pieces.append((coords[used],normals[inverse[used]],uv[used],indices.reshape(-1,3)+nv))
        nv+=len(used)
    if pieces:groups.append(join(pieces))
    return groups

def join(pieces):
    return tuple(np.concatenate(k) for k in zip(*pieces))

def skins(palette):
    y,x=np.mgrid[:32,:32]
    image=np.zeros((64,64,3),dtype='uint8')
    for i,s in enumerate(palette):
        color=list(bytes.fromhex(s.lstrip('#')))
        veins=np.sin(x*.31+1.6*np.sin(y*.23+i))
        shade=.98+.05*np.sin(y*.57+x*.14)-.09*np.exp(-18*veins**2)
        image[(i//2)*32:(i//2+1)*32,(i%2)*32:(i%2+1)*32]=np.clip(shade[:,:,None]*color,0,255)
    def chunk(t,data):return pack('>I',len(data))+t+data+pack('>I',zlib.crc32(t+data))
    png=b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',pack('>2I5B',64,64,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(b''.join(b'\0'+row.tobytes() for row in image),9))+chunk(b'IEND',b'')
    return png,pack('<BBB5xHHHHBB',0,0,2,0,0,64,64,24,32)+image[:,:,::-1].tobytes()

def glb(path,parts,png,name):
    data=bytearray();views=[];access=[];prim=[]
    def view(blob,target=0):
        data.extend(bytes(-len(data)%4))
        v=dict(buffer=0,byteOffset=len(data),byteLength=len(blob))
        if target:v['target']=target
        views.append(v);data.extend(blob)
        return len(views)-1
    def acc(arr,kind,ctype,dtype,target,bounds=False):
        a=dict(bufferView=view(arr.astype(dtype).tobytes(),target),componentType=ctype,count=len(arr),type=kind)
        if bounds:a.update(min=arr.min(axis=0).tolist(),max=arr.max(axis=0).tolist())
        access.append(a);return len(access)-1
    for pos,norm,uv,tri in parts:
        pos=pos.astype('<f4')
        attr=dict(POSITION=acc(pos,'VEC3',5126,'<f4',34962,True),NORMAL=acc(norm,'VEC3',5126,'<f4',34962),
                  TEXCOORD_0=acc(uv,'VEC2',5126,'<f4',34962))
        prim.append(dict(attributes=attr,indices=acc(tri.ravel(),'SCALAR',5123,'<u2',34963),material=0))
    iv=view(png)
    doc=dict(asset=dict(version='2.0',generator='Vesper denizen studies'),scene=0,scenes=[dict(nodes=[0])],
        nodes=[dict(name=name,mesh=0)],meshes=[dict(name=name,primitives=prim)],bufferViews=views,accessors=access,
        buffers=[dict(byteLength=len(data))],materials=[dict(pbrMetallicRoughness=dict(baseColorTexture=dict(index=0),metallicFactor=0,roughnessFactor=.78))],
        textures=[dict(source=0)],images=[dict(bufferView=iv,mimeType='image/png')])
    text=json.dumps(doc,separators=(',',':'),allow_nan=False).encode()
    text+=b' '*(-len(text)%4);data.extend(bytes(-len(data)%4))
    path.write_bytes(pack('<4sII',b'glTF',2,28+len(text)+len(data))+pack('<I4s',len(text),b'JSON')+text+
                     pack('<I4s',len(data),b'BIN\0')+data)

def md3(path,parts,skin):
    surfaces=bytearray();bounds=[]
    for i,(pos,norm,uv,tri) in enumerate(parts):
        pos=pos[:,[2,0,1]]*32
        bounds.append(pos)
        nx,ny,nz=norm[:,[2,0,1]].T
        lat=np.rint(np.arctan2(ny,nx)*128/np.pi).astype(int)%256
        lng=np.rint(np.arccos(nz.clip(-1,1))*128/np.pi).astype(int)%256
        xyzn=np.column_stack((np.rint(pos*64),lat*256+lng)).astype('<i4').astype('<i2').tobytes()
        idx=tri[:,::-1].astype('<i4').tobytes()
        st=uv.astype('<f4').tobytes()
        sh=108+len(idx);tx=sh+68;vert=tx+len(st);end=vert+len(xyzn)
        surfaces.extend(pack('<4s64s10i',b'IDP3',f'anatomy_{i+1}'.encode(),0,1,1,len(pos),len(tri),108,sh,tx,vert,end))
        surfaces.extend(idx+pack('<64si',skin.encode(),0)+st+xyzn)
    coords=np.concatenate(bounds)
    lo,hi=coords.min(axis=0),coords.max(axis=0)
    center=(lo+hi)/2
    frame=pack('<10f16s',*lo,*hi,*center,np.linalg.norm(coords-center,axis=1).max(),b'pose')
    path.write_bytes(pack('<4si64s9i',b'IDP3',15,path.stem.encode(),0,1,0,len(parts),0,108,164,164,164+len(surfaces))+frame+surfaces)

def run():
    manifest=[]
    for source in sorted((BASE/'sets').glob('*.json')):
        data=json.loads(source.read_text())
        folder=BASE/'models'/'denizens'/source.stem[:2]
        folder.mkdir(parents=True,exist_ok=True)
        png,tga=skins(data['palette'])
        skin=folder/'skin.tga';skin.write_bytes(tga)
        forms=[(f'{i:02}',f,f['name']) for i,f in enumerate(data['forms'],1)]
        for kind in ('gait','attack'):
            for j,pose in enumerate(data['motion_study'][kind],1):
                forms.append((f'{kind}_{j}',pose,pose['label']))
        for key,form,name in forms:
            parts=geometry(form)
            tris=sum(len(p[3]) for p in parts)
            assert 0<tris<=5000 and all(len(p[0])<=4096 for p in parts)
            stem=folder/key
            glb(stem.with_suffix('.glb'),parts,png,name)
            md3(stem.with_suffix('.md3'),parts,skin.relative_to(BASE).as_posix())
            manifest.append(dict(collection=source.stem,form=key,name=name,triangles=tris,
                                 path=stem.relative_to(BASE).as_posix(),skin=skin.relative_to(BASE).as_posix()))
        print(source.stem,flush=True)
    (BASE/'models'/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')

if __name__=='__main__':run()
