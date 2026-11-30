"""Inspect runtime GLBs, without Blender or a display."""
import argparse
from hashlib import sha256
import json
from math import isfinite, dist, isclose
from pathlib import Path
import struct
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from library.roster import all_assets
from library.materials import CELL,SIZE,GUTTER
from library.kit import cross
from library.weapon_profiles import profiles
from library.weapon_motion import MELEE_KEYS, RANGED_KEYS
from library.combat_motion import PROFILES

def audit(path,entry,base_texture='ward_detail'):
    data = path.read_bytes()
    magic, version, total, size, chunk = struct.unpack_from('<4sIII4s', data)
    assert (magic,version,total,chunk) == (b'glTF',2,len(data),b'JSON')
    doc = json.loads(data[20:20+size])
    binary = data[28+size:]
    def rows(index):
        a = doc['accessors'][index]
        v = doc['bufferViews'][a['bufferView']]
        count = {'VEC2':2,'VEC3':3,'SCALAR':1}[a['type']]
        fmt = struct.Struct('<'+{5121:'B',5123:'H',5125:'I',5126:'f'}[a['componentType']]*count)
        offset = v.get('byteOffset',0) + a.get('byteOffset',0)
        stride = v.get('byteStride',fmt.size)
        return [fmt.unpack_from(binary,offset+i*stride) for i in range(a['count'])]
    tris = 0
    surfaces = 0
    geometry=sha256()
    tiles=set()
    for mesh in doc['meshes']:
        for p in mesh['primitives']:
            assert p.get('mode',4)==4 and 'COLOR_0' in p['attributes']
            pos = rows(p['attributes']['POSITION'])
            assert all(isfinite(x) for v in pos for x in v)
            indices = [v[0] for v in rows(p['indices'])]
            assert len(indices)%3==0 and max(indices)<len(pos)
            uv=rows(p['attributes']['TEXCOORD_0'])
            assert len(uv)==len(pos) and all(0<=n<=1 for pair in uv for n in pair)
            for j in range(0,len(indices),3):
                pts=[pos[i] for i in indices[j:j+3]]
                edge1=[b-a for a,b in zip(pts[0],pts[1])]
                edge2=[c-a for a,c in zip(pts[0],pts[2])]
                assert any(abs(t)>1e-13 for t in cross(edge1,edge2)),(path,'collapsed face',j//3)
                a,b,c=[uv[i] for i in indices[j:j+3]]
                assert all(GUTTER<=n*SIZE%CELL<=CELL-GUTTER for v in (a,b,c) for n in v)
                area=(b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0])
                assert abs(area)>1e-14, (path,'collapsed UV',j//3)
                corners={(int(x*SIZE)//CELL,int(y*SIZE)//CELL) for x,y in (a,b,c)}
                assert len(corners)==1, (path,'atlas seam inside triangle')
                tiles.update(corners)
            for index in indices: geometry.update(struct.pack('<3f',*pos[index]))
            tris += len(indices)//3
            surfaces += 1
    cap=entry['triangle_cap']
    assert 0 < tris <= cap and surfaces==1, (path,tris,cap,surfaces)
    assert len(doc['materials'])==1
    material=doc['materials'][0]['pbrMetallicRoughness']
    for slot,name in [('baseColorTexture',base_texture),('metallicRoughnessTexture','ward_orm')]:
        tex=doc['textures'][material[slot]['index']]
        uri=doc['images'][tex['source']]['uri']
        target=(path.parent/uri).resolve()
        assert target==ROOT/'textures'/(name+'.png') and target.is_file()
        png=target.read_bytes()[:24]
        assert png[:8]==b'\x89PNG\r\n\x1a\n' and struct.unpack('>II',png[16:24])==(SIZE,SIZE)

    anim = [a.get('name','') for a in doc.get('animations',[])]
    if entry['role'] in ('beast','denizen','apparition'):
        design=PROFILES[path.stem]
        expected={'attack_'+design.attack:48,design.movement:30,'stagger':36,'counter':36}
        joints={doc['nodes'][i]['name'] for skin in doc['skins'] for i in skin['joints']}
        assert {design.weapon,design.weak}<=joints, (path,'combat joint')
        assert set(expected)<=set(anim), (path,'combat actions',anim)
        for action in doc['animations']:
            name=action['name']
            if name in expected:
                inputs=[doc['accessors'][s['input']] for s in action['samplers']]
                duration=max(a['max'][0] for a in inputs)-min(a['min'][0] for a in inputs)
                assert isclose(duration,expected[name]/30,abs_tol=.001), (path,name,duration)
    if entry['role'] in ('melee','ranged'):
        expected=set(MELEE_KEYS if entry['role']=='melee' else RANGED_KEYS)
        if profiles()[path.stem]['family']=='pistol':
            expected.add('breech_open')
        assert set(anim)==expected and len(doc['skins'])==1,(path,'player animation set')
        assert any(doc['nodes'][i]['name']=='Grip' for i in doc['skins'][0]['joints']),(path,'tracked grip')
        spec=doc['meshes'][0]['extras']['vesperCombat']
        assert spec==profiles()[path.stem], (path,'incorrect weapon data')
        assert spec['grip']==[0,0,0] and all(spec.get(k) for k in ('family','gripStyle','reference'))
        support=spec['supportGrip']
        if support is not None:
            assert len(support)==3 and all(isfinite(n) for n in support) and dist(support,spec['grip'])>.04
        if entry['role']=='melee':
            assert dist(*spec['guardSegment'])>.015
            assert spec['strikeFace']['radius']>0 and isclose(dist(spec['strikeFace']['normal'],[0]*3),1,abs_tol=.002)
        else:
            disk=spec['interceptDisk']
            socket=spec['returnSocket']
            assert disk['radius']>0 and isclose(dist(disk['normal'],[0]*3),1,abs_tol=.002)
            assert isclose(dist(socket['direction'],[0]*3),1,abs_tol=.002)
        entry={**entry,'family':spec['family'],'grip_style':spec['gripStyle'],
               'max_grip_extent_m':round(max(dist(p,spec['grip']) for p in pos),3)}
    elif entry['role'] in ('denizen','apparition','beast'):
        entry={**entry,'rest_height_m':round(max(p[1] for p in pos)-min(p[1] for p in pos),3)}
    return {**entry,'geometry_sha256':geometry.hexdigest(),'atlas_tiles':len(tiles),'triangles':tris,'triangle_cap':cap,'surfaces':surfaces,'clips':sorted(anim),
            'bytes':len(data),'sha256':sha256(data).hexdigest()}

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--record', action='store_true')
    args=parser.parse_args()
    roster=all_assets()
    assert set(profiles())=={slug for slug,row in roster.items() if row['role'] in ('melee','ranged')}
    files=sorted((ROOT/'assets').rglob('*.glb'))
    assert {p.relative_to(ROOT).as_posix() for p in files}=={r['file'] for r in roster.values()}
    catalog={p.stem:audit(p,roster[p.stem]) for p in files}
    assert len({v['geometry_sha256'] for v in catalog.values()})==len(catalog),'Duplicate geometry'
    for roles in [('beast','denizen','apparition'),('melee','ranged')]:
        assert sum(v['role'] in roles for v in catalog.values())>=64
    record=ROOT/'review/catalog.json'
    if args.record:
        record.write_text(json.dumps(catalog,indent=2)+'\n')
    else:
        assert catalog==json.loads(record.read_text()), 'Catalog differs from checked assets'
    print(f'{len(catalog)} GLBs, {sum(d["triangles"] for d in catalog.values())} triangles across one of each')

if __name__=='__main__':
    main()
