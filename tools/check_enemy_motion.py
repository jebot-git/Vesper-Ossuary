"""Check the published enemy GLBs with the 30 Hz matrix sampler used by the native cooker."""
import argparse
import json

import numpy as np

from build_attacks import ROOT, Skin
from build_injury_motion import REMOVABLE
from cook_dungeon_motion import bake
from library.combat_motion import HOVER, PROFILES, SLIDES
from library.roster import all_assets


def check(slug,path,anatomy):
    skin=Skin(path)
    roles=skin.injury['muscleRoles']
    assert REMOVABLE[slug] in roles, (slug,'detached joint has no wound motion')
    vertices=np.c_[skin.verts,np.ones(len(skin.verts))]
    cut=skin.joint==skin.names.index(anatomy['part'])
    candidates=skin.triangles.ravel()[np.asarray(anatomy['separationSupportCorners'],dtype=int)]
    def verify_support(poses):
        heights=np.einsum('fvj,vj->fv',poses[:,skin.joint,1,:],vertices)
        exact=heights[:,~cut].min(axis=1)-heights.min(axis=1)
        if len(candidates):
            sample=heights[:,candidates]
            solved=sample[:,~cut[candidates]].min(axis=1)-sample.min(axis=1)
        else:
            solved=0.
        assert np.max(abs(exact-solved))<.0001,(slug,'severed body support differs from indexed mesh')
    def clearance(poses):
        return np.einsum('fvj,vj->fv',poses[:,skin.joint,1,:],vertices).min(axis=1)

    pairs=[
        ('vigil' if slug=='warden' else 'idle','rupture_idle',True),
        ('procession' if slug=='warden' else 'advance','rupture_advance',True),
        ('attack_'+PROFILES[slug].attack,'rupture_attack',False),
        ('counter','rupture_counter',False),
    ]
    gait=[]
    for base,injury,loop in pairs:
        intact=bake(skin,base,loop)
        wounded=bake(skin,injury,loop)
        verify_support(wounded)
        if loop:gait.append(wounded)
        assert intact.shape==wounded.shape,(slug,injury,'duration differs from base take')
        assert np.max(abs(intact-wounded))>.001,(slug,injury,'identical to intact take')
        if slug=='widows_oculus':
            mount=skin.names.index('Masonry')
            assert np.max(abs(wounded[:,mount]-intact[0,mount]))<1e-5,(slug,injury,'mount moved')
        else:
            floor=clearance(intact)
            assert np.max(abs(floor-clearance(wounded)))<.001,(slug,injury,'changed ground clearance')
            if loop and slug not in HOVER and slug not in ('warden','pulpit_runner'):
                assert np.max(abs(floor-skin.verts[:,1].min()))<.001,(slug,base,'feet left support')
        for joint in skin.names:
            if (slug,joint) not in SLIDES:
                continue
            node=skin.node_ids[skin.names.index(joint)]
            for clip in (base,injury):
                anim=skin.clips[clip]
                for channel in anim['channels']:
                    if channel['target']!={'node':node,'path':'rotation'}:
                        continue
                    quats=skin.array(anim['samplers'][channel['sampler']]['output'])
                    rest=skin.nodes[node].get('rotation',[0,0,0,1])
                    assert np.min(abs(quats@rest))>.99999,(slug,clip,'slide rotated off guide')
    # Check a moving body between clip clocks, after the survivor loses a limb.
    count=min(len(gait[0]),len(gait[1])-1)
    verify_support(.37*gait[0][:count]+.63*gait[1][1:count+1])


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('enemies',nargs='*',help='enemy IDs, or omit for the whole roster')
    enemies=parser.parse_args().enemies or sorted(PROFILES)
    rows=all_assets()
    anatomy=json.loads((ROOT/'combat/anatomy.json').read_text())
    for slug in enemies:
        check(slug,ROOT/rows[slug]['file'],anatomy[slug])
    print(f'{len(enemies)} enemy rigs passed loop, injury, surviving support and fixed mechanism checks.')
