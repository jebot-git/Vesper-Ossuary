"""Cook indexed and weighted first-person geometry for the native WorldMesh adapter."""
import struct
import json
from pathlib import Path
from io import BytesIO
import numpy as np

ROOT=Path(__file__).resolve().parents[1]
TYPES={5121:'u1',5123:'<u2',5125:'<u4',5126:'<f4'}
LANES={'SCALAR':1,'VEC2':2,'VEC3':3,'VEC4':4,'MAT4':16}


def write_name(out,name):
    encoded=name.encode()
    out.write(struct.pack('<H',len(encoded)))
    out.write(encoded)


def cook(out,path,joint_map):
    raw=(ROOT/path).read_bytes()
    size=struct.unpack_from('<I',raw,12)[0]
    doc=json.loads(raw[20:20+size])
    binary=memoryview(raw)[28+size:]
    def read(i):
        a=doc['accessors'][i]
        v=doc['bufferViews'][a['bufferView']]
        dtype=np.dtype(TYPES[a['componentType']])
        n=LANES[a['type']]
        values=np.ndarray((a['count'],n),dtype=dtype,buffer=binary,
                          offset=v.get('byteOffset',0)+a.get('byteOffset',0),
                          strides=(v.get('byteStride',n*dtype.itemsize),dtype.itemsize))
        if a.get('normalized'):
            return values.astype(float)/np.iinfo(dtype).max
        return values
    skin,=doc['skins']
    mesh,=doc['meshes']
    surface,=mesh['primitives']
    attrs=surface['attributes']
    names=[doc['nodes'][i]['name'] for i in skin['joints']]
    bind=read(skin['inverseBindMatrices']).reshape(-1,4,4).transpose(0,2,1)
    # Allow different local bone axes from different exporters. skinPoint
    # uses mesh-space bind positions and pivots for the native pose delta.
    for i,name in enumerate(names):
        if not np.allclose(np.linalg.inv(bind[i])[:3,3],joint_map[name]['position'],atol=1e-4):
            raise ValueError(f'{path}: {name} bind pivot differs from the IK rig')
    pos=read(attrs['POSITION'])
    tint=read(attrs['COLOR_0'])[:,:3]
    uv=read(attrs['TEXCOORD_0'])
    joints=read(attrs['JOINTS_0'])
    weights=read(attrs['WEIGHTS_0'])
    indices=read(surface['indices']).reshape(-1)
    assert surface.get('mode',4)==4 and len(indices)%3==0 and max(indices)<len(pos)
    assert np.all((weights>=0)&(weights<=1)) and np.allclose(weights.sum(axis=1),1,atol=1e-4)
    assert joints.max()<len(names)<=255 and np.isfinite(pos).all()
    write_name(out,path)
    out.write(struct.pack('<III',len(names),len(pos),len(indices)))
    for name in names:
        write_name(out,name)
    record=np.dtype([('pos','<f4',3),('tint','<f4',3),('uv','<f4',2),('joints','u1',4),('weights','<f4',4)])
    verts=np.empty(len(pos),dtype=record)
    for field,value in zip(record.names,(pos,tint,uv,joints,weights)):
        verts[field]=value
    out.write(verts.tobytes())
    out.write(indices.astype('<u4').tobytes())


def main():
    catalogue=json.loads((ROOT/'armour/catalog.json').read_text())['sets']
    rig=json.loads((ROOT/'player/rig.json').read_text())['joints']
    files=['player/arms.glb']+[row['pieces']['arms']['asset'] for _,row in sorted(catalogue.items())]
    out=BytesIO()
    out.write(b'VSK1'+struct.pack('<I',len(files)))
    for path in files:
        cook(out,path,rig)
    (ROOT/'player/arm-skins.bin').write_bytes(out.getvalue())
    print(f'{len(files)} native arm skins, {out.tell():,} bytes')


if __name__=='__main__':
    main()
