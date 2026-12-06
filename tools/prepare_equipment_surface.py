#!/usr/bin/env python3
"""Project paid equipment albedo onto unchanged production vertex layouts.

The output RGB arrays are linear-light uint8, indexed exactly like canonical
POSITION. Low-confidence surfaces retain original colour. No source mesh,
texture, skin, animation, atlas UV, or runtime archive is modified here.
"""
import hashlib,json,sys
from io import BytesIO
from pathlib import Path
import numpy as np
from PIL import Image
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT));sys.path.insert(0,str(ROOT/'tools'))
from library.equipment_selection import SWORDS,PISTOLS,ARMOUR
from prepare_hd_equipment import read_glb,array
from original_surface import layout_hash
HERE=ROOT/'prototypes/hd-equipment/concept-roster';OUT=ROOT/'art-upgrades/equipment'
inputs=json.loads((HERE/'mesh-inputs.json').read_text())['meshes']
selected=json.loads((HERE/'current-fits.json').read_text())['assets']
physical=json.loads((HERE/'physical-pass/manifest.json').read_text())
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
def linear(x):return np.where(x<=.04045,x/12.92,((x+.055)/1.055)**2.4)
def nearest_points(target,source):
    # Bounded-memory exact nearest search; no optional SciPy dependency.
    source_norm=np.sum(source*source,axis=1)
    indices=[];distances=[]
    for start in range(0,len(target),64):
        batch=target[start:start+64]
        squared=np.maximum(0,np.sum(batch*batch,axis=1)[:,None]+source_norm[None,:]-2*(batch@source.T))
        index=np.argmin(squared,axis=1)
        indices.append(index);distances.append(np.sqrt(squared[np.arange(len(batch)),index]))
    return np.concatenate(distances),np.concatenate(indices)
def image_data(doc,blob,material):
    pbr=doc['materials'][material].get('pbrMetallicRoughness',{})
    tex=pbr.get('baseColorTexture')
    if tex is None:return None
    image=doc['images'][doc['textures'][tex['index']]['source']]
    if 'bufferView' not in image:return None
    view=doc['bufferViews'][image['bufferView']];begin=view.get('byteOffset',0)
    pixels=np.asarray(Image.open(BytesIO(bytes(blob[begin:begin+view['byteLength']]))).convert('RGB'),dtype=np.float32)/255
    return pixels,np.asarray(pbr.get('baseColorFactor',[1,1,1,1])[:3],dtype=np.float32)
def donor_points(path):
    doc,blob=read_glb(path);positions=[];colours=[]
    for mesh in doc.get('meshes',[]):
        for primitive in mesh.get('primitives',[]):
            attr=primitive.get('attributes',{})
            if 'POSITION' not in attr or 'TEXCOORD_0' not in attr or 'material' not in primitive:continue
            texture=image_data(doc,blob,primitive['material'])
            if texture is None:continue
            pos=array(doc,blob,attr['POSITION']).astype(np.float32)
            uv=array(doc,blob,attr['TEXCOORD_0']);pixels,factor=texture;h,w=pixels.shape[:2]
            x=np.minimum(((uv[:,0]%1)*w).astype(int),w-1);y=np.minimum(((uv[:,1]%1)*h).astype(int),h-1)
            positions.append(pos);colours.append(linear(pixels[y,x])*factor)
    if not positions:raise ValueError('no embedded base-colour texture')
    return np.concatenate(positions),np.concatenate(colours)
def entry(slug):
    e=inputs[slug];source=e.get('source') or next((v for v in e.get('sources',[]) if v['path'].endswith('.glb')),None)
    if not source:return None,None
    target=ROOT/source['path'];candidate=None
    if slug in physical.get('assets',{}):candidate=ROOT/physical['assets'][slug].get('path','')
    elif slug in physical.get('utilities',{}):candidate=ROOT/physical['utilities'][slug].get('path','')
    elif slug in selected and selected[slug].get('hd'):candidate=Path(selected[slug]['hd']['path'])
    return target,candidate
slugs=sorted((SWORDS|PISTOLS)|{f'{s}__{part}' for s in ARMOUR for part in ('head','body','arms','legs')}|
    {'armour_patchwork','sharpening_stone','suture_spool','incense_cone','salt_purse','mercy_phial',
     'plain_cartridges','pilgrim_lantern','bullet_pouch','trail_sack','chained_grimoire'})
OUT.mkdir(parents=True,exist_ok=True);models={};skipped={}
for slug in slugs:
    try:
        target,donor=entry(slug)
        if target is None or not target.is_file():raise ValueError('no canonical GLB (procedural or unavailable)')
        if donor is None or not donor.is_file():raise ValueError('no fitted paid donor; canonical fallback')
        doc,blob=read_glb(target);primitive,=doc['meshes'][0]['primitives'];attr=primitive['attributes']
        positions=array(doc,blob,attr['POSITION']).astype(np.float32)
        # Rebuilding after projection always starts from the stored original,
        # so applying this producer repeatedly cannot accumulate tint.
        original=array(doc,blob,attr.get('_VESPER_BASE_COLOR',attr['COLOR_0']))[:,:3].astype(np.float32)
        donor_pos,donor_rgb=donor_points(donor)
        distances,nearest=nearest_points(positions,donor_pos)
        extent=np.linalg.norm(np.ptp(positions,axis=0))
        radius=float(np.clip(extent*.12,.012,.08))
        confidence=np.clip(1-distances/radius,0,1)*.70
        projected=donor_rgb[nearest]
        result=np.rint(np.clip(original*(1-confidence[:,None])+projected*confidence[:,None],0,1)*255).astype('u1')
        out=OUT/(slug+'.npy');np.save(out,result,allow_pickle=False)
        models[slug]={'target':str(target.relative_to(ROOT)),'rgb':str(out.relative_to(ROOT)),
          'layout_sha256':layout_hash(doc,blob,primitive),'donor':str(donor.relative_to(ROOT)),
          'donor_sha256':sha(donor),'target_sha256':sha(target),'vertex_count':len(positions),
          'colour_encoding':'linear RGB uint8','method':'nearest fitted surface, distance-gated linear-light blend',
          'radius_m':radius,'matched_fraction':float(np.mean(confidence>0)),
          'mean_blend':float(np.mean(confidence)),'rgb_sha256':sha(out),
          'status':'provisional paid albedo transfer; no relief/normal/PBR texture transfer'}
        print('SURFACE',slug,'coverage',round(models[slug]['matched_fraction'],3),flush=True)
    except Exception as e:
        if slug not in {'baroness_glass','borrowed_minute','pilgrims_compass','chained_grimoire'}:
            raise RuntimeError(f'Failed to project required original {slug}') from e
        skipped[slug]=str(e);print('FALLBACK',slug,str(e),flush=True)
(OUT/'manifest.json').write_text(json.dumps({'models':models,'skipped':skipped},indent=2,sort_keys=True)+'\n')
