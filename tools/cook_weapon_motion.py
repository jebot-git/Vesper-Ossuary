"""Bake held-weapon joint transforms in the same triangle order as ControlsArt."""
import json
from pathlib import Path
import struct
import numpy as np
from build_attacks import Skin
from cook_dungeon_motion import bake

ROOT=Path(__file__).resolve().parents[1]

def main():
    from cook_final_pistols import cook as cook_final_pistol
    from library.final_pistols import FINAL_PISTOLS
    weapons=json.loads((ROOT/'combat/player-weapons.json').read_text())['weapons']
    paths=sorted({w['asset'] for w in weapons.values()})
    output=bytearray(b'VWM1'+struct.pack('<I',len(paths)))
    for path in paths:
        slug = Path(path).stem
        if path == f'assets/weapons/{slug}.glb' and slug in FINAL_PISTOLS:
            _, body = cook_final_pistol(FINAL_PISTOLS[slug])
            name=path.encode(); output.extend(struct.pack('<H',len(name))+name+body)
            continue
        skin=Skin(ROOT/path)
        raw=(ROOT/path).read_bytes(); doc=json.loads(raw[20:20+struct.unpack_from('<I',raw,12)[0]])
        attrs=doc['meshes'][0]['primitives'][0]['attributes']
        weights=skin.array(attrs['WEIGHTS_0'])
        if not np.all((weights>0).sum(axis=1)==1) or not np.allclose(weights.sum(axis=1),1):
            raise ValueError(f'{path}: expected rigid weighted weapon parts')
        membership=skin.joint[skin.triangles].ravel().astype('u1')
        name=path.encode(); output.extend(struct.pack('<H',len(name))+name)
        output.extend(struct.pack('<IB',len(membership),len(skin.names)))
        output.extend(membership.tobytes())
        cylinder=skin.names.index('Cylinder') if 'Cylinder' in skin.names else 255
        output.extend(struct.pack('<BB',cylinder,len(skin.clips)))
        for label in sorted(skin.clips):
            poses=bake(skin,label,False)
            encoded=label.encode();output.extend(struct.pack('<B',len(encoded))+encoded)
            output.extend(struct.pack('<H',len(poses))+poses.tobytes())
    target=ROOT/'player/weapon-motion.bin';target.write_bytes(output)
    print(f'{len(paths)} weapons, {len(output):,} bytes')

if __name__=='__main__':main()
