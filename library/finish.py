"""Atlas binding and UV preparation for the runtime GLB handoff."""
import json
import os
import struct
from pathlib import Path
from .materials import NAMES, SURFACES, atlas_uv
from .weapon_profiles import profiles

ROOT=Path(__file__).resolve().parents[1]

def bind_atlas(path, image_names=('ward_detail','ward_orm'), material_name='Vesper ward atlas'):
    # Blender writes a single palette surface. Reference the same two PNGs from
    # every GLB, so packaged levels and GPU caches can share them by resource URI.
    path=Path(path)
    raw=path.read_bytes()
    n=struct.unpack_from('<I',raw,12)[0]
    doc=json.loads(raw[20:20+n])
    combat=profiles().get(path.stem)
    if combat is not None:
        doc['meshes'][0].setdefault('extras',{})['vesperCombat']=combat
    assert len(doc['materials'])==1
    doc['images']=[{'uri':os.path.relpath(ROOT/'textures'/f'{name}.png',path.parent)}
                   for name in image_names]
    doc['samplers']=[{'magFilter':9728,'minFilter':9987,'wrapS':33071,'wrapT':33071}]
    doc['textures']=[{'sampler':0,'source':0},{'sampler':0,'source':1}]
    material=doc['materials'][0]
    material['name']=material_name
    material['pbrMetallicRoughness']={'baseColorTexture':{'index':0},'metallicRoughnessTexture':{'index':1},
                                     'metallicFactor':1,'roughnessFactor':1}
    info=json.dumps(doc,separators=(',',':'),ensure_ascii=False).encode()
    info+=b' '*(-len(info)%4)
    chunks=struct.pack('<I4s',len(info),b'JSON')+info+raw[20+n:]
    path.write_bytes(struct.pack('<4sII',b'glTF',2,12+len(chunks))+chunks)

def legacy_uv(mesh,name):
    from .kit import planar
    # Preserve material continuity within each connected source piece. Project
    # neighbouring polygons onto the same component bounds along the dominant axis.
    parent=list(range(len(mesh.vertices)))
    def find(i):
        while parent[i]!=i:
            parent[i]=parent[parent[i]]
            i=parent[i]
        return i
    for edge in mesh.edges:
        a,b=edge.vertices
        parent[find(b)]=find(a)
    bounds={}
    for v in mesh.vertices:
        key=find(v.index)
        lo,hi=bounds.setdefault(key,([float('inf')]*3,[-float('inf')]*3))
        for k in range(3):
            lo[k]=min(lo[k],v.co[k]); hi[k]=max(hi[k],v.co[k])
    while mesh.uv_layers:
        mesh.uv_layers.remove(mesh.uv_layers[0])
    layer=mesh.uv_layers.new(name='Ward atlas')
    source=mesh.color_attributes.active_color
    palette={mat:tuple(int(rgb[i:i+2],16)/255 for i in (0,2,4))
             for mat,(rgb,_,_) in SURFACES.items()}
    for f in mesh.polygons:
        if name in ('gallery_bay','offering_font','vigil_arch'):
            mat='stone' if max(source.data[f.loop_start].color[:3])<.45 else 'ceramic'
        else:
            col=source.data[f.loop_start].color_srgb
            mat=min(palette,key=lambda k:sum((v-c)**2 for v,c in zip(palette[k],col[:3])))
        lo,hi=bounds[find(f.vertices[0])]
        drop=max(range(3),key=lambda k:abs(f.normal[k]))
        a,b=[k for k in range(3) if k!=drop]
        span=max(hi[a]-lo[a],hi[b]-lo[b],1e-12)
        points=[mesh.vertices[j].co for j in f.vertices]
        uv=[(.5+(v[a]-(hi[a]+lo[a])*.5)/span,.5+(v[b]-(hi[b]+lo[b])*.5)/span) for v in points]
        for idx,xy in zip(f.loop_indices,uv):
            layer.data[idx].uv=atlas_uv(mat,xy)
