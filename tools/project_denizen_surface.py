"""Project confidence-limited Tripo base-color detail onto original enemy vertices.

Run in Blender's Python (for the triangle BVH):
 blender -b --factory-startup -t 2 --python-exit-code 1 -P tools/project_denizen_surface.py
No target GLBs or donor files are changed. Output is a linear RGB byte array in
canonical POSITION order plus a manifest; the shared postprocessor checks the
layout fingerprint before attaching it to a copy of the original GLB.
"""
from pathlib import Path
from io import BytesIO
import hashlib,json,sys
import numpy as np
from PIL import Image
from mathutils import Vector
from mathutils.bvhtree import BVHTree
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from original_surface import load_glb,read_array,layout_hash
from tissue_surfaces import tissue_mask,wet_eye_mask
from membrane_surfaces import membrane_mask
OUT=ROOT/'art-upgrades/denizens'
OUT.mkdir(parents=True,exist_ok=True)

def digest(path):return hashlib.sha256(path.read_bytes()).hexdigest()
def linear(rgb):
    rgb=np.asarray(rgb,dtype=np.float64)
    return np.where(rgb<=.04045,rgb/12.92,((rgb+.055)/1.055)**2.4)
def decoded(doc,blob,index):
    a=doc['accessors'][index];data=read_array(doc,blob,index).astype(np.float64)
    if a.get('normalized'):
        maximum={5121:255,5123:65535}.get(a['componentType'])
        if maximum is None:raise ValueError('unsupported normalized accessor')
        data/=maximum
    return data

def texture(doc,blob,primitive,path):
    material=doc['materials'][primitive['material']]['pbrMetallicRoughness']
    tex=material['baseColorTexture'];image=doc['images'][doc['textures'][tex['index']]['source']]
    if 'uri' in image:
        if image['uri'].startswith('data:'):raise ValueError('unsupported embedded data URI')
        src=path.parent/image['uri'];pic=Image.open(src)
    else:
        view=doc['bufferViews'][image['bufferView']];off=view.get('byteOffset',0)
        pic=Image.open(BytesIO(blob[off:off+view['byteLength']]))
    pixels=np.asarray(pic.convert('RGB'),dtype=np.float64)/255
    return linear(pixels),np.asarray(material.get('baseColorFactor',[1,1,1,1])[:3],dtype=np.float64)

def sample(pixels,uv):
    # glTF accessor UVs follow the same orientation as the existing native
    # HD sampler. Repeat wrapping is inherited from the donor's standard GLB.
    h,w=pixels.shape[:2];u=uv[:,0]%1;v=uv[:,1]%1
    x=u*w-.5;y=v*h-.5;x0=np.floor(x).astype(int);y0=np.floor(y).astype(int)
    fx=(x-x0)[:,None];fy=(y-y0)[:,None]
    a=pixels[y0%h,x0%w]*(1-fx)+pixels[y0%h,(x0+1)%w]*fx
    b=pixels[(y0+1)%h,x0%w]*(1-fx)+pixels[(y0+1)%h,(x0+1)%w]*fx
    return a*(1-fy)+b*fy

def make(slug,row):
    target=ROOT/row['file']
    donor=(ROOT/'prototypes/hd-denizens/pilots/ink_surgeon_concept/ink_surgeon_concept.glb' if slug=='ink_surgeon'
           else ROOT/'prototypes/hd-denizens/concept-roster/fitted'/f'{slug}.glb')
    src,sblob=load_glb(target);ddoc,dblob=load_glb(donor)
    sp=src['meshes'][0]['primitives'];dp=ddoc['meshes'][0]['primitives']
    if len(sp)!=1 or len(dp)!=1:raise ValueError('expected one primitive each')
    sp,dp=sp[0],dp[0];sa,da=sp['attributes'],dp['attributes']
    pos=decoded(src,sblob,sa['POSITION']);norm=decoded(src,sblob,sa['NORMAL']);uv=decoded(src,sblob,sa['TEXCOORD_0'])
    base=decoded(src,sblob,sa.get('_VESPER_BASE_COLOR',sa['COLOR_0']))[:,:3]
    indices=read_array(src,sblob,sp['indices']).reshape(-1).astype(np.int64)
    skin=src['skins'][next(n for n in src['nodes'] if n.get('mesh')==0)['skin']]
    names=np.asarray([src['nodes'][i]['name'] for i in skin['joints']])
    joint_ids=read_array(src,sblob,sa['JOINTS_0']).astype(int)
    weights=decoded(src,sblob,sa['WEIGHTS_0']);joints=names[joint_ids[np.arange(len(pos)),weights.argmax(axis=1)]]
    tiles=np.floor(uv[:,0]*4).astype(int)+4*np.floor(uv[:,1]*4).astype(int)
    base_bytes=np.rint(np.clip(base,0,1)*255).astype('u1')
    protected=(np.isin(tiles,[5,7]) | tissue_mask(slug,row['role'],tiles,base_bytes,joints) |
               wet_eye_mask(slug,row['role'],tiles,base_bytes,joints,pos) |
               membrane_mask(slug,tiles,base_bytes,joints,pos,indices) |
               np.array([any(x in name.lower() for x in ('eye','iris','pupil','lens','weakpoint')) for name in joints]))
    dpos=decoded(ddoc,dblob,da['POSITION']);duv=decoded(ddoc,dblob,da['TEXCOORD_0'])
    inds=read_array(ddoc,dblob,dp['indices']).reshape(-1).astype(np.int64)
    if len(inds)%3:raise ValueError('nontriangular donor')
    tris=inds.reshape(-1,3)
    tree=BVHTree.FromPolygons([Vector(x) for x in dpos],tris.tolist(),all_triangles=True)
    height=max(.05,float(np.ptp(pos[:,1])));limit=min(.12,max(.025,height*.06))
    chosen=[];nearuv=[];confidence=[];distances=[]
    for index,(point,n) in enumerate(zip(pos,norm)):
        if protected[index]:continue
        result=tree.find_nearest(Vector(point),limit)
        if result[0] is None:continue
        hit,face_normal,tri_i,distance=result;dot=float(np.dot(n,np.asarray(face_normal)))
        if dot<.25:continue
        ids=tris[tri_i];a,b,c=dpos[ids];hit=np.asarray(hit);v0=b-a;v1=c-a;v2=hit-a
        d00=np.dot(v0,v0);d01=np.dot(v0,v1);d11=np.dot(v1,v1);d20=np.dot(v2,v0);d21=np.dot(v2,v1);den=d00*d11-d01*d01
        if abs(den)<1e-14:continue
        v=(d11*d20-d01*d21)/den;w=(d00*d21-d01*d20)/den
        nearuv.append((1-v-w)*duv[ids[0]]+v*duv[ids[1]]+w*duv[ids[2]])
        chosen.append(index);distances.append(float(distance))
        confidence.append(.32*(1.-distance/limit)**2*min(1.,max(0.,(dot-.25)/.75)))
    result=base.copy()
    tex,factor=texture(ddoc,dblob,dp,donor);atlas,afactor=texture(src,sblob,sp,target)
    direct=set(chosen);fallback=0
    if chosen:
        chosen=np.asarray(chosen);donorRGB=sample(tex,np.asarray(nearuv))*factor
        atlasRGB=sample(atlas,uv[chosen])*afactor
        # The original shared ward texel still multiplies COLOR_0 at runtime.
        # Compensate conservatively without over-brightening the original tint.
        targetRGB=np.clip(donorRGB/np.maximum(atlasRGB,.15),0,1)
        targetRGB=np.minimum(targetRGB,np.minimum(1.,base[chosen]*1.8+.08))
        alpha=np.asarray(confidence)[:,None]
        result[chosen]=base[chosen]*(1-alpha)+targetRGB*alpha
    # Shape-space material fallback only for low-correspondence models. It is
    # deliberately bounded by each original palette's channel envelope and
    # excludes fragile eyes, translucent tissue and other semantic markers.
    if len(direct)<len(pos)*.10:
        lo=pos.min(axis=0);span=np.maximum(pos.max(axis=0)-lo,1e-6)
        dlo=dpos.min(axis=0);dspan=np.maximum(dpos.max(axis=0)-dlo,1e-6)
        fallback_ids=[];fallback_uv=[]
        for i,point in enumerate(pos):
            if protected[i] or i in direct:continue
            mapped=dlo+(point-lo)/span*dspan
            hit,normal,tri_i,distance=tree.find_nearest(Vector(mapped))
            if hit is None:continue
            ids=tris[tri_i];a,b,c=dpos[ids];q=np.asarray(hit);v0=b-a;v1=c-a;v2=q-a
            d00=np.dot(v0,v0);d01=np.dot(v0,v1);d11=np.dot(v1,v1);d20=np.dot(v2,v0);d21=np.dot(v2,v1);den=d00*d11-d01*d01
            if abs(den)<1e-14:continue
            v=(d11*d20-d01*d21)/den;w=(d00*d21-d01*d20)/den
            fallback_ids.append(i);fallback_uv.append((1-v-w)*duv[ids[0]]+v*duv[ids[1]]+w*duv[ids[2]])
        if fallback_ids:
            ix=np.asarray(fallback_ids);sampled=sample(tex,np.asarray(fallback_uv))*factor
            atlasRGB=sample(atlas,uv[ix])*afactor
            proposed=np.clip(sampled/np.maximum(atlasRGB,.15),0,1)
            # Retain material families/contrast while introducing mapped
            # donor pigment variation instead of mismatched anatomy.
            low=np.maximum(0,base[ix]*.45-.03);high=np.minimum(1,base[ix]*1.60+.06)
            proposed=np.minimum(high,np.maximum(low,proposed))
            result[ix]=base[ix]*.40+proposed*.60
            fallback=len(ix)
    rgb=np.rint(np.clip(result,0,1)*255).astype(np.uint8)
    path=OUT/f'{slug}.npy';np.save(path,rgb,allow_pickle=False)
    changed=int(np.count_nonzero(np.any(rgb!=np.rint(np.clip(base,0,1)*255).astype(np.uint8),axis=1)))
    return {'target':str(target.relative_to(ROOT)),'rgb':str(path.relative_to(ROOT)),
        'layout_sha256':layout_hash(src,sblob,sp),'donor':str(donor.relative_to(ROOT)),
        'donor_sha256':digest(donor),'rgb_sha256':digest(path),'target_sha256':digest(target),'vertices':len(pos),
        'projected_vertices':len(chosen),'fallback_material_vertices':fallback,'protected_vertices':int(protected.sum()),'changed_vertices':changed,'max_projection_distance_m':limit,
        'projection_distance_p95_m':float(np.percentile(distances,95)) if distances else None,
        'method':'direct: nearest donor triangle, sRGB-to-linear, shared-atlas compensation, distance/normal gated <=0.32 blend; low-coverage fallback: normalized body-space donor sampling bounded to source material palette, 0.60 blend; semantic markers protected',
        'quality':'automatic surface correspondence; visual review required'}

catalog=json.loads((ROOT/'review/catalog.json').read_text())
selected=set(sys.argv[sys.argv.index('--')+1:]) if '--' in sys.argv else set()
eligible={slug for slug,row in catalog.items() if row['role'] in ('denizen','beast','apparition')}
if selected-eligible:
    raise ValueError(f'Unknown denizen IDs: {selected-eligible}')
manifest=OUT/'manifest.json'
models=json.loads(manifest.read_text())['models'] if selected else {}
errors={}
for slug,row in sorted(catalog.items()):
    if slug not in eligible or (selected and slug not in selected):continue
    try:
        models[slug]=make(slug,row);print('PROJECTED',slug,models[slug]['changed_vertices'],'/',models[slug]['vertices'],flush=True)
    except Exception as e:
        errors[slug]=str(e);print('ERROR',slug,type(e).__name__,e,flush=True)
(OUT/'manifest.json').write_text(json.dumps({'models':models,'errors':errors},indent=2,sort_keys=True)+'\n')
if errors:raise SystemExit('Some donor projections failed; inspect manifest errors')
