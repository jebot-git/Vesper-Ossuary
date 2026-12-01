#!/usr/bin/env python3
"""Bake the 34 static retro VFX GLBs into the native RVF1 corner-colour pack.

Positions retain glTF +Y up, +Z forward. Each complete model is centred on
its AABB and divided by its longest AABB dimension. Texture RGB is sampled at
vertex UVs in linear light and multiplied by material and vertex colours.
"""
import io
import json
from pathlib import Path
import struct
import tempfile

import numpy as np
from PIL import Image
from original_surface import load_glb, read_array

ROOT=Path(__file__).resolve().parents[1]
SOURCE=ROOT/'prototypes/retro_vfx'
OUTPUT=ROOT/'effects/retro-vfx.bin'
PACKS=('melee_cues','projectiles','impacts_and_spells','study_themes')


def linear(rgb):
    rgb=np.asarray(rgb,dtype=np.float64)
    return np.where(rgb<=.04045,rgb/12.92,((rgb+.055)/1.055)**2.4)


def accessor(doc,blob,index):
    value=read_array(doc,blob,index).copy()
    spec=doc['accessors'][index]
    if spec.get('normalized'):
        typ=spec['componentType']; divisor={5120:127.,5121:255.,5122:32767.,5123:65535.}.get(typ)
        if divisor is None:raise ValueError('unsupported normalized accessor')
        value=np.maximum(value.astype(np.float64)/divisor,-1.)
    return value


def image_for(doc,blob,index):
    texture=doc['textures'][index]
    image=doc['images'][texture['source']]
    if 'bufferView' not in image:raise ValueError('texture must be embedded')
    view=doc['bufferViews'][image['bufferView']]
    begin=view.get('byteOffset',0);data=blob[begin:begin+view['byteLength']]
    with Image.open(io.BytesIO(data)) as im:return np.asarray(im.convert('RGBA'),dtype=np.float64)/255.


def matrix(node):
    if 'matrix' in node:return np.asarray(node['matrix'],dtype=np.float64).reshape(4,4).T
    x,y,z,w=node.get('rotation',[0,0,0,1]);sx,sy,sz=node.get('scale',[1,1,1]);tx,ty,tz=node.get('translation',[0,0,0])
    rot=np.array([[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w)],
                  [2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w)],
                  [2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)]],dtype=np.float64)
    result=np.eye(4);result[:3,:3]=rot@np.diag([sx,sy,sz]);result[:3,3]=[tx,ty,tz];return result


def bake(path):
    doc,blob=load_glb(path)
    if doc.get('animations') or doc.get('skins'):raise ValueError(f'{path}: expected static unskinned asset')
    positions=[];colours=[];images={}
    def walk(index,parent):
        node=doc['nodes'][index];world=parent@matrix(node)
        if 'mesh' in node:
            for primitive in doc['meshes'][node['mesh']]['primitives']:
                if primitive.get('mode',4)!=4 or 'indices' not in primitive:raise ValueError(f'{path}: expected indexed triangles')
                attr=primitive['attributes'];pos=accessor(doc,blob,attr['POSITION']);indices=accessor(doc,blob,primitive['indices']).reshape(-1).astype(np.int64)
                if len(indices)%3 or len(pos)==0 or np.any(indices>=len(pos)) or np.any(indices<0):raise ValueError(f'{path}: invalid indices')
                transform=np.c_[pos,np.ones(len(pos))]@world.T;pos=transform[:,:3]
                colour=accessor(doc,blob,attr['COLOR_0'])[:,:3].astype(np.float64) if 'COLOR_0' in attr else np.ones((len(pos),3))
                material=doc['materials'][primitive['material']] if 'material' in primitive else {}
                if material.get('alphaMode','OPAQUE')!='OPAQUE':raise ValueError(f'{path}: unsupported alpha material')
                pbr=material.get('pbrMetallicRoughness',{});factor=np.array(pbr.get('baseColorFactor',[1,1,1,1]),dtype=float)
                if factor[3]!=1:raise ValueError(f'{path}: unsupported translucent material')
                colour*=factor[:3]
                texture=pbr.get('baseColorTexture')
                if texture:
                    if texture.get('texCoord',0)!=0 or texture.get('extensions'):raise ValueError(f'{path}: unsupported texture transform')
                    if 'TEXCOORD_0' not in attr:raise ValueError(f'{path}: missing UV')
                    idx=texture['index']
                    if idx not in images:
                        images[idx]=image_for(doc,blob,idx)
                    pixels=images[idx]
                    uv=accessor(doc,blob,attr['TEXCOORD_0'])
                    sampler=doc.get('samplers',[]);tex=doc['textures'][idx];settings=sampler[tex['sampler']] if 'sampler' in tex else {}
                    def wrap(v,mode):
                        if mode==10497:return np.mod(v,1.)
                        if mode==33071:return np.clip(v,0.,np.nextafter(1.,0.))
                        if mode==33648:
                            q=np.mod(v,2.);return np.minimum(np.where(q<=1,q,2-q),np.nextafter(1.,0.))
                        raise ValueError(f'{path}: unsupported wrap mode')
                    u=wrap(uv[:,0],settings.get('wrapS',10497));v=wrap(uv[:,1],settings.get('wrapT',10497));h,w=pixels.shape[:2]
                    rgba=pixels[np.minimum((v*h).astype(int),h-1),np.minimum((u*w).astype(int),w-1)]
                    if np.any(rgba[:,3]<.999):raise ValueError(f'{path}: unsupported alpha texture')
                    colour*=linear(rgba[:,:3])
                if not np.isfinite(pos).all() or not np.isfinite(colour).all():raise ValueError(f'{path}: nonfinite data')
                positions.append(pos[indices]);colours.append(np.rint(np.clip(colour[indices],0,1)*255).astype('u1'))
        for child in node.get('children',[]):walk(child,world)
    scene=doc['scenes'][doc.get('scene',0)]
    for node in scene['nodes']:walk(node,np.eye(4))
    if not positions:raise ValueError(f'{path}: empty scene')
    p=np.vstack(positions);c=np.vstack(colours);lo=p.min(axis=0);hi=p.max(axis=0);scale=max(hi-lo)
    if scale<=1e-9:raise ValueError(f'{path}: degenerate bounds')
    return (p-(lo+hi)*.5)/scale,c


def main():
    paths=[]
    for pack in PACKS:
        manifest=json.loads((SOURCE/pack/'manifest.json').read_text())
        entries=manifest['effects' if pack=='study_themes' else 'assets']
        for entry in entries:
            path=SOURCE/pack/entry['glb']
            if path.stem!=entry['id']:
                raise ValueError(f"{path}: model name differs from manifest")
            paths.append(path)
    paths.sort()
    if len(paths)!=34 or len({p.stem for p in paths})!=34:raise ValueError('Expected 34 unique retro VFX GLBs')
    OUTPUT.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=OUTPUT.parent,delete=False) as out:
        temp=Path(out.name)
        try:
            out.write(b'RVF1'+struct.pack('<I',len(paths)))
            for path in paths:
                p,c=bake(path);name=path.stem.encode('utf-8')
                if len(name)>128 or len(p)>4500:raise ValueError(f'{path}: model exceeds native reader limits')
                out.write(struct.pack('<H',len(name))+name+struct.pack('<I',len(p)))
                records=np.empty(len(p),dtype=[('p','<f4',(3,)),('c','u1',(3,))]);records['p']=p;records['c']=c
                out.write(records.tobytes());print(path.stem,len(p)//3)
        except BaseException:
            temp.unlink(missing_ok=True);raise
    temp.chmod(0o644)
    temp.replace(OUTPUT)
    print(OUTPUT)
    # Preserve the four authored RGBA strips verbatim. Each occupies one row;
    # unused columns make a 512x256 atlas with exact 64px frame boundaries.
    atlas=Image.new('RGBA',(512,256))
    for row,name in enumerate(('hit_sparks','ichor_splash','dither_smoke','rune_sigil')):
        source=SOURCE/'impacts_and_spells'/'textures'/('flipbook_'+name+'.png')
        with Image.open(source) as image:
            if image.size!=(384,64) or image.mode!='RGBA':raise ValueError(f'{source}: expected 384x64 RGBA')
            atlas.paste(image,(0,row*64))
    atlas.save(ROOT/'effects/retro-flipbooks.png')

if __name__=='__main__':main()
