"""Validate published modular meshes, joint-local binds and independent arm movement."""
from collections import Counter
from pathlib import Path
import json
import sys
import numpy as np
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
sys.path.insert(0,str(ROOT))
from audit import audit
from build_attacks import Skin
from library.armour import joints
from library.armour_sets import SETS,SLOTS


def check_skin(path,slot,metadata,avatar):
    skin=Skin(path)
    expected=joints(slot)
    assert set(expected)==set(skin.names)
    owners=set()
    for i,name in enumerate(skin.names):
        parent,origin=expected[name]
        bind=np.linalg.inv(skin.inverse[i])
        assert np.allclose(bind[:3,:3],np.eye(3)) and np.allclose(bind[:3,3],origin), (path,name,'bind')
        n=skin.node_ids[i]
        ancestors=skin.parent.get(n)
        assert parent==(None if ancestors is None else skin.nodes[ancestors]['name'])
        local=skin.nodes[n]['translation']
        absolute=np.array(local)+(expected[parent][1] if parent is not None else np.zeros(3))
        assert np.allclose(absolute,origin)
        if (skin.joint==i).any():
            owners.add(name)
        if slot=='arms':
            assert np.allclose(avatar[name]['position'],origin) and avatar[name]['parent']==parent
    assert set(metadata['joints'])==owners
    if slot!='arms':
        return
    assert len(owners)==8
    # Flex only the right forearm. Its wrist and hand plate must follow, while
    # the upper arm and the other sleeve remain rigidly in place.
    angle=np.deg2rad(72)
    rotate=np.array([[1,0,0],[0,np.cos(angle),-np.sin(angle)],[0,np.sin(angle),np.cos(angle)]])
    pose={}
    for i,key in enumerate(skin.names):
        parent=expected[key][0]
        local=np.eye(4)
        local[:3,3]=skin.nodes[skin.node_ids[i]]['translation']
        if key=='Forearm.R':
            local[:3,:3]=rotate
        pose[key]=(pose[parent]@local) if parent else local
        verts=skin.verts[skin.joint==i]
        if not len(verts):
            continue
        model=pose[key]@skin.inverse[i]
        moved=verts@model[:3,:3].T+model[:3,3]-verts
        displacement=np.linalg.norm(moved,axis=1).max()
        if key in ('Forearm.R','Wrist.R','Palm.R'):
            assert displacement>.075, (path,key,'stuck armour')
        else:
            assert displacement<1e-6,(path,key,'crossed skin weights')


def main():
    avatar=json.loads((ROOT/'player/rig.json').read_text())['joints']
    sets=json.loads((ROOT/'armour/catalog.json').read_text())['sets']
    assert set(sets)==set(SETS) and len(sets)==32
    assert Counter(d['weightClass'] for d in sets.values())==dict.fromkeys(('cloth','leather','mail','plate'),8)
    hashes=set();assets=set();counts=[]
    for slug,record in sets.items():
        assert set(record['pieces'])==set(SLOTS)
        for slot,metadata in record['pieces'].items():
            path=ROOT/'armour/assets'/slug/(slot+'.glb')
            assert metadata['asset']==path.relative_to(ROOT).as_posix()
            result=audit(path,{'role':'armour','triangle_cap':1600},base_texture='armour_detail')
            assert result['sha256']==metadata['sha256'] and result['triangles']==metadata['triangles']
            assert result['geometry_sha256'] not in hashes,(slug,slot,'duplicate geometry')
            assert result['atlas_tiles']>=2
            assets.add(path);hashes.add(result['geometry_sha256']);counts.append(result['triangles'])
            check_skin(path,slot,metadata,avatar)
    assert assets==set((ROOT/'armour/assets').rglob('*.glb'))
    print(f'{len(sets)} sets, {len(assets)} distinct skinned pieces, {min(counts)}–{max(counts)} triangles. 32/32 arm flexes passed.')


if __name__=='__main__':
    main()
