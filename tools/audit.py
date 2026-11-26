"""Inspect runtime GLBs, without Blender or a display."""
import argparse
from hashlib import sha256
import json
from math import isfinite
from pathlib import Path
import struct

ROOT = Path(__file__).resolve().parents[1]
CAPS = {'warden': 3000, 'vesper_tollfork': 500, 'mercy_phial': 500,
        'lancet_key': 500, 'wake_register': 500, 'vigil_arch': 800,
        'ward_sconce': 800, 'gallery_bay': 800, 'offering_font': 1800}

def audit(path):
    data = path.read_bytes()
    magic, version, total, size, chunk = struct.unpack_from('<4sIII4s', data)
    assert (magic,version,total,chunk) == (b'glTF',2,len(data),b'JSON')
    doc = json.loads(data[20:20+size])
    binary = data[28+size:]
    def rows(index):
        a = doc['accessors'][index]
        v = doc['bufferViews'][a['bufferView']]
        count = {'VEC3':3,'SCALAR':1}[a['type']]
        fmt = struct.Struct('<'+{5121:'B',5123:'H',5125:'I',5126:'f'}[a['componentType']]*count)
        offset = v.get('byteOffset',0) + a.get('byteOffset',0)
        stride = v.get('byteStride',fmt.size)
        return [fmt.unpack_from(binary,offset+i*stride) for i in range(a['count'])]
    tris = 0
    surfaces = 0
    for mesh in doc['meshes']:
        for p in mesh['primitives']:
            assert p.get('mode',4)==4 and 'COLOR_0' in p['attributes']
            pos = rows(p['attributes']['POSITION'])
            assert all(isfinite(x) for v in pos for x in v)
            indices = [v[0] for v in rows(p['indices'])]
            assert len(indices)%3==0 and max(indices)<len(pos)
            tris += len(indices)//3
            surfaces += 1
    cap = CAPS[path.stem]
    assert 0 < tris <= cap and surfaces==1, (path,tris,cap,surfaces)
    assert len(doc.get('images',[]))==0
    anim = [a.get('name','') for a in doc.get('animations',[])]
    if path.stem=='warden':
        assert doc.get('skins') and len(anim)>=2
    return {'triangles':tris,'triangle_cap':cap,'surfaces':surfaces,'clips':anim,
            'bytes':len(data),'sha256':sha256(data).hexdigest()}

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--record', action='store_true')
    args=parser.parse_args()
    files=sorted((ROOT/'assets').glob('*.glb'))
    assert set(p.stem for p in files)==set(CAPS), 'Asset list and declared budgets must match'
    catalog={p.stem:audit(p) for p in files}
    record=ROOT/'review/catalog.json'
    if args.record:
        record.write_text(json.dumps(catalog,indent=2)+'\n')
    else:
        assert catalog==json.loads(record.read_text()), 'Catalog differs from checked assets'
    print(f'{len(catalog)} GLBs, {sum(d["triangles"] for d in catalog.values())} triangles across one of each')

if __name__=='__main__':
    main()
