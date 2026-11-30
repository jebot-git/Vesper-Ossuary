"""Collect asset briefs, authored sockets and fitting metadata for the Three.js builders."""
import json
from hashlib import sha256
from pathlib import Path
import struct
import sys

import numpy as np

ROOT = Path(__file__).resolve().parents[3]
sys.path[:0] = [str(ROOT), str(ROOT/'tools')]
from library.weapon_profiles import profiles
from library.armour_sets import SETS
from build_attacks import Skin

LOADS = ('plain','heavy','cinder','bile','aether')
# Inventory::retired includes the same string table for legacy save migration.
RETIRED_PICKUPS = frozenset(json.loads('['+(ROOT/'combat/retired-pickups.inc').read_text().strip().rstrip(',')+']'))
SUPPLY_PROPS = {
    'trail_sack': ('Trail sack',1200),
    'bullet_pouch': ('Cartridge purse',650),
    'munition_casket': ('Empty cartridge casket',420),
}


def available(entries):
    return {id:row for id,row in entries.items() if row.get('available', True)}


def pickup_rows(catalog):
    return {id:row for id,row in catalog.items() if row['role']=='inventory' and id not in RETIRED_PICKUPS}


def item_ids(catalog):
    return (set(pickup_rows(catalog)) | SUPPLY_PROPS.keys() |
            {'round_'+kind for kind in LOADS} | {kind+'_cartridges' for kind in LOADS})

def read(path):
    return json.loads((ROOT/path).read_text())


def bounds(path):
    with (ROOT/path).open('rb') as stream:
        length, = struct.unpack_from('<I', stream.read(20),12)
        gltf = json.loads(stream.read(length))
    position = gltf['meshes'][0]['primitives'][0]['attributes']['POSITION']
    return [gltf['accessors'][position][k] for k in ('min','max')]


def records():
    catalog = read('review/catalog.json')
    actions = available(read('combat/player-weapons.json')['weapons'])
    rows = []
    for id in sorted(set(actions) | set(pickup_rows(catalog))):
        entry = catalog[id]
        role = entry['role']
        row = dict(id=id,name=entry['name'],category='item' if role=='inventory' else role,
                   original=entry['file'],cap=min(entry['triangle_cap'],1200 if role=='inventory' else 2000))
        if role!='inventory':
            skin = Skin(ROOT/entry['file'])
            row.update(profile=profiles()[id],actions=actions[id],clips=list(skin.clips),
                       joints={n:np.linalg.inv(m)[:3,3].tolist() for n,m in zip(skin.names,skin.inverse)})
        rows.append(row)
    for id,(name,cap) in SUPPLY_PROPS.items():
        rows.append(dict(id=id,name=name,category='item',cap=cap,original='player/'+id.replace('_','-')+'.glb'))
    for kind in LOADS:
        rows.append(dict(id='round_'+kind,name=kind.title()+' ward round',category='item',cap=320,original='player/round-'+kind+'.glb'))
        rows.append(dict(id=kind+'_cartridges',name=kind.title()+' cartridge casket',category='item',cap=1200,original='player/munition-casket.glb'))
    rig = read('player/rig.json')
    balance=read('combat/balance.json')['armour']
    for set_id,recipe in available(read('armour/catalog.json')['sets']).items():
        for slot,piece in recipe['pieces'].items():
            rows.append(dict(id=set_id+'__'+slot,name=recipe['name']+' · '+slot.title(),
                             category='armour',setId=set_id,slot=slot,recipe=recipe,piece=piece,
                             rig=rig,workshop=vars(SETS[set_id]),cap=1600,original=piece['asset'],balance=balance.get(set_id)))
    donors=read('art-upgrades/equipment/manifest.json')['models']
    for row in rows:
        row['bounds']=bounds(row['original'])
        row['tints']={}
        donor=donors.get(row['id'])
        if donor and donor.get('rgb'):
            rgb=ROOT/donor['rgb']
            if sha256(rgb.read_bytes()).hexdigest()!=donor['rgb_sha256']:
                raise ValueError(f'Altered HD projection {rgb}')
            sample=np.load(rgb).reshape(-1,3)/255
            # Preserve the new pigments' identity while taking subtle hue
            # variation from the nearest colors in the archived HD projection.
            pigments={'bone':(204,188,148),'brass':(174,129,63),'iron':(81,89,95),
                      'cloth':(116,44,54),'skin':(171,110,101),'glass':(71,141,147),
                      'ember':(251,164,78),'hide':(109,76,65),'wax':(209,166,124),'teal':(56,105,105)}
            for key,colour in pigments.items():
                linear=((np.array(colour)/255+.055)/1.055)**2.4
                d=((sample-linear)**2).sum(axis=1)
                near=sample[d<=np.quantile(d,.07)].mean(axis=0)
                row['tints'][key]=(.77+.23*np.clip(near/linear,.18,1)).round(4).tolist()
            row['hdProjectionSHA256']=donor['rgb_sha256']
    return rows

if __name__=='__main__':
    print(json.dumps(records()))
