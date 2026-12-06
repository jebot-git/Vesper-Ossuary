#!/usr/bin/env python3
"""Extract small UV-occupied donor albedo patches for reproducible atlas detail.

Run only when intentionally refreshing donor swatches. Normal texture rebuilds
consume the committed small PNGs and never require paid donor files.
"""
import hashlib,json,sys
from io import BytesIO
from pathlib import Path
import numpy as np
from PIL import Image,ImageDraw
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT/'tools'))
from prepare_hd_equipment import read_glb,array
manifest=json.loads((ROOT/'art-upgrades/equipment/manifest.json').read_text())['models']
DONORS={'leather':'trail_sack','cloth':'blind_suturer__body',
        'bone':'condemned_visage','metal':'sigil_fingers'}
OUT=ROOT/'textures/paid-equipment-swatches';OUT.mkdir(parents=True,exist_ok=True)
records={}
for kind,slug in DONORS.items():
    donor=ROOT/manifest[slug]['donor'];doc,blob=read_glb(donor);best=None
    for mesh in doc.get('meshes',[]):
      for prim in mesh.get('primitives',[]):
        attrs=prim.get('attributes',{});material=prim.get('material')
        if material is None or 'TEXCOORD_0' not in attrs or 'indices' not in prim:continue
        mat=doc['materials'][material].get('pbrMetallicRoughness',{});tex=mat.get('baseColorTexture')
        if tex is None:continue
        im=doc['images'][doc['textures'][tex['index']]['source']]
        if 'bufferView' not in im:continue
        view=doc['bufferViews'][im['bufferView']];off=view.get('byteOffset',0)
        image=Image.open(BytesIO(bytes(blob[off:off+view['byteLength']]))).convert('RGB')
        width,height=image.size;uv=array(doc,blob,attrs['TEXCOORD_0'])%1
        triangles=array(doc,blob,prim['indices']).reshape(-1,3)
        mask=Image.new('1',(width,height));pen=ImageDraw.Draw(mask)
        for tri in triangles:
            points=[(int(uv[i,0]*(width-1)),int(uv[i,1]*(height-1))) for i in tri]
            # Avoid painting across a texture wrap seam.
            if max(p[0] for p in points)-min(p[0] for p in points)>width*.5:continue
            if max(p[1] for p in points)-min(p[1] for p in points)>height*.5:continue
            pen.polygon(points,fill=1)
        rgb=np.asarray(image,dtype=np.float32);occupied=np.asarray(mask,dtype=bool)
        n=64
        for y in range(0,height-n+1,32):
          for x in range(0,width-n+1,32):
            coverage=float(occupied[y:y+n,x:x+n].mean())
            if coverage<.98:continue
            patch=rgb[y:y+n,x:x+n];lum=patch.mean(axis=2);std=float(lum.std());mean=float(lum.mean())
            if not 8<std<55 or not 35<mean<220:continue
            chroma=float(np.mean(np.ptp(patch,axis=2)))
            macro=float(lum.reshape(8,8,8,8).mean(axis=(1,3)).std())
            # Favour occupied, moderately textured, low-chroma areas over
            # bright painted symbols and empty UV padding.
            score=coverage*20-abs(std-20)*.3-chroma*.07-macro*.65
            if best is None or score>best[0]:best=(score,image.crop((x,y,x+n,y+n)),x,y,width,height,coverage,std)
    if best is None:raise ValueError(f'{slug}: no coherent UV-occupied patch')
    _,patch,x,y,width,height,coverage,std=best;out=OUT/(kind+'.png');patch.save(out,optimize=True)
    records[kind]={'donor':str(donor.relative_to(ROOT)),'donor_sha256':hashlib.sha256(donor.read_bytes()).hexdigest(),
      'source_slug':slug,'patch_xywh':[x,y,64,64],'texture_size':[width,height],
      'uv_coverage':coverage,'luminance_std':std,'swatch_sha256':hashlib.sha256(out.read_bytes()).hexdigest(),
      'note':'UV-occupied albedo patch; used as neutral centered microdetail, not copied as a new color'}
    print('SWATCH',kind,slug,x,y,coverage,flush=True)
(OUT/'provenance.json').write_text(json.dumps({'swatches':records},indent=2,sort_keys=True)+'\n')
