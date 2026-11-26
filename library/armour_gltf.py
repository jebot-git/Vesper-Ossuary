"""Export one rigidly weighted kit with translation-only glTF joint bind frames."""
import json
import os
import struct
from .kit import cross, unit, planar
from .materials import SURFACES, atlas_uv


def gltf(point):
    x,y,z=point
    return x,z,-y


def triangles(vertices):
    """Convex fans for the common case, planar ear clipping for silhouette panels."""
    if len(vertices)==3:
        return [(0,1,2)]
    pts=planar(vertices)
    def turn(a,b,c):
        p,q,r=pts[a],pts[b],pts[c]
        return (q[0]-p[0])*(r[1]-p[1])-(q[1]-p[1])*(r[0]-p[0])
    n=len(pts)
    winding=1 if sum(pts[i][0]*pts[(i+1)%n][1]-pts[(i+1)%n][0]*pts[i][1] for i in range(n))>0 else -1
    if all(winding*turn(i-1,i,(i+1)%n)>1e-10 for i in range(n)):
        return [(0,i,i+1) for i in range(1,n-1)]
    ring=list(range(n)); out=[]
    while len(ring)>3:
        for j,b in enumerate(ring):
            a,c=ring[j-1],ring[(j+1)%len(ring)]
            if winding*turn(a,b,c)<=1e-12:
                continue
            if any(min(winding*turn(a,b,i),winding*turn(b,c,i),winding*turn(c,a,i))>=-1e-12 for i in ring if i not in (a,b,c)):
                continue
            out.append((a,b,c)); ring.pop(j)
            break
        else:
            raise ValueError(f'Untriangulable panel: {vertices}')
    return out+[tuple(ring)]


def vertex_palette():
    def linear(v):
        s=v/255
        return round(255*(s/12.92 if s<=.04045 else ((s+.055)/1.055)**2.4))
    return {name:tuple(linear(v) for v in bytes.fromhex(row[0]))+(255,) for name,row in SURFACES.items()}


def export(path,k,texture_dir,title):
    vertices={}; indices=[]
    names=list(k.parts)
    color=vertex_palette()
    for face,mat,uv in zip(k.faces,k.materials,k.uv,strict=True):
        points=[gltf(k.verts[i]) for i in face]
        for a,b,c in triangles(points):
            d=[x-y for x,y in zip(points[b],points[a])]
            e=[x-y for x,y in zip(points[c],points[a])]
            normal=unit(cross(d,e))
            for j in (a,b,c):
                u,v=atlas_uv(mat,uv[j])
                row=(points[j],tuple(round(f,6) for f in normal),(u,1-v),color[mat],names.index(k.weights[face[j]]))
                if row not in vertices:
                    vertices[row]=len(vertices)
                indices.append(vertices[row])
    buf=bytearray(); views=[]; accessors=[]
    def accessor(data,fmt,component,kind,target=None,**extras):
        while len(buf)%4: buf.append(0)
        start=len(buf)
        layout=struct.Struct('<'+fmt)
        count=0
        for item in data:
            buf.extend(layout.pack(*item));count+=1
        info={'buffer':0,'byteOffset':start,'byteLength':len(buf)-start}
        if target:info['target']=target
        views.append(info)
        accessors.append({'bufferView':len(views)-1,'componentType':component,'type':kind,'count':count,**extras})
        return len(accessors)-1
    coords=[v[0] for v in vertices]
    pos=accessor(coords,'3f',5126,'VEC3',34962,min=list(map(min,zip(*coords))),max=list(map(max,zip(*coords))))
    norm=accessor((v[1] for v in vertices),'3f',5126,'VEC3',34962)
    tex=accessor((v[2] for v in vertices),'2f',5126,'VEC2',34962)
    col=accessor((v[3] for v in vertices),'4B',5121,'VEC4',34962,normalized=True)
    joints=accessor(((v[4],0,0,0) for v in vertices),'4B',5121,'VEC4',34962)
    weights=accessor(((1.,0.,0.,0.) for v in vertices),'4f',5126,'VEC4',34962)
    ids=accessor(((i,) for i in indices),'H',5123,'SCALAR',34963)
    inv=[];nodes=[]
    for name,(pivot,parent) in k.parts.items():
        x,y,z=gltf(pivot)
        inv.append((1,0,0,0,0,1,0,0,0,0,1,0,-x,-y,-z,1))
        base=gltf(k.parts[parent][0]) if parent else (0,0,0)
        node={'name':name,'translation':[a-b for a,b in zip((x,y,z),base)]}
        kids=[i for i,n in enumerate(names) if k.parts[n][1]==name]
        if kids:node['children']=kids
        nodes.append(node)
    ibm=accessor(inv,'16f',5126,'MAT4')
    nodes.append({'name':title,'mesh':0,'skin':0})
    surface={'POSITION':pos,'NORMAL':norm,'TEXCOORD_0':tex,'COLOR_0':col,'JOINTS_0':joints,'WEIGHTS_0':weights}
    doc={'asset':{'version':'2.0','generator':'Vesper Ossuary armour workshop'},'scene':0,
         'scenes':[{'nodes':[0,len(nodes)-1]}],'nodes':nodes,
         'skins':[{'skeleton':0,'joints':list(range(len(names))),'inverseBindMatrices':ibm}],
         'meshes':[{'name':title,'primitives':[{'attributes':surface,'indices':ids,'material':0}]}],
         'materials':[{'name':'Ward armour','doubleSided':True,'pbrMetallicRoughness':{
             'baseColorTexture':{'index':0},'metallicRoughnessTexture':{'index':1},'metallicFactor':1.,'roughnessFactor':1.}}],
         'images':[{'uri':os.path.relpath(texture_dir/name,path.parent)} for name in ('armour_detail.png','ward_orm.png')],
         'samplers':[{'magFilter':9728,'minFilter':9987,'wrapS':33071,'wrapT':33071}],
         'textures':[{'sampler':0,'source':i} for i in (0,1)],
         'bufferViews':views,'accessors':accessors,'buffers':[{'byteLength':len(buf)}]}
    blob=json.dumps(doc,separators=(',',':'),ensure_ascii=False).encode()
    blob+=b' '*(-len(blob)%4)
    buf+=b'\0'*(-len(buf)%4)
    chunks=struct.pack('<I4s',len(blob),b'JSON')+blob+struct.pack('<I4s',len(buf),b'BIN\0')+buf
    path.parent.mkdir(parents=True,exist_ok=True)
    path.write_bytes(struct.pack('<4sII',b'glTF',2,12+len(chunks))+chunks)
    return len(indices)//3
