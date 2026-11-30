"""Cook and verify native equipment review archives from the Three.js GLBs."""
import argparse
from contextlib import ExitStack
from hashlib import sha256
import json
from pathlib import Path
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
from unittest.mock import patch

import numpy as np

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT/'tools'))
from build_attacks import Skin
from records import available, item_ids
import cook_avatar
import cook_controls
import cook_weapon_motion


def read(path):
    return json.loads(path.read_text())


def digest(path):
    return sha256(path.read_bytes()).hexdigest()


def write_json(path, obj):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(obj, indent=2, sort_keys=True)+'\n')


def sources(pack):
    assets = read(pack/'manifest.json')['assets']
    weapons = {a['id']: a for a in assets if a['category'] in ('melee', 'ranged')}
    sleeves = {a['setId']: a for a in assets if a['category'] == 'armour' and a['slot'] == 'arms'}
    actions = read(ROOT/'combat/player-weapons.json')
    suits = read(ROOT/'armour/catalog.json')
    actions = {**actions,'weapons':available(actions['weapons'])}
    suits = {**suits,'sets':available(suits['sets'])}
    expected = (item_ids(read(ROOT/'review/catalog.json')) | set(actions['weapons']) |
                {set_name+'__'+slot for set_name,row in suits['sets'].items() for slot in row['pieces']})
    if (len(assets) != len(expected) or {r['id'] for r in assets} != expected or
            set(weapons) != set(actions['weapons']) or set(sleeves) != set(suits['sets'])):
        raise ValueError('Experimental equipment differs from the active VR inventory and support props')
    # The gameplay inventory uses one model for all five loaded caskets.
    # Give each experimental look its own inspectable key while retaining
    # player/munition-casket.glb for the canonical empty casket.
    kinds = ('plain','heavy','cinder','bile','aether')
    aliases = {f'{kind}_cartridges':f'player/casket-{kind}.glb' for kind in kinds}
    records = {}
    for asset in assets:
        id = asset['id']
        key = aliases.get(id,asset['original'])
        if key in records:
            raise ValueError(f'Duplicate native binding {key}')
        records[key] = asset
    for id, record in weapons.items():
        if record['original'] != actions['weapons'][id]['asset']:
            raise ValueError(f'{id}: incompatible weapon key')
    for set_name, record in sleeves.items():
        if record['original'] != suits['sets'][set_name]['pieces']['arms']['asset']:
            raise ValueError(f'{set_name}: incompatible sleeve key')
    if set(aliases) - {r['id'] for r in assets}:
        raise ValueError('Missing a loaded casket variant')
    return weapons, sleeves, records, aliases, actions, suits


def source_files(pack, records):
    files = {key:pack/asset['file'] for key,asset in records.items()}
    # Avatar composites the remodelled sleeves over the original bare skin.
    files['player/arms.glb'] = ROOT/'player/arms.glb'
    return files


def write_rest(root, records, pack):
    # VWM1 references expanded triangle corners, so its VCR2 rest mesh must
    # come from the same GLB. The original cooker supplies each VCR2 record.
    with (root/'player/controls-models.bin').open('wb') as out:
        out.write(b'VCR2'+struct.pack('<I', len(records)))
        for path,record in sorted(records.items()):
            role = record['category']
            if role == 'item':
                role = 'backpack' if record['id']=='trail_sack' else 'inventory'
            stopper = 'Stopper' if record['id']=='mercy_phial' else None
            data, _ = cook_controls.model(pack/record['file'], role, stopper_joint=stopper)
            key = path.encode()
            out.write(struct.pack('<H', len(key))+key+data)


def field(stream, spec):
    return struct.unpack(spec, stream.read(struct.calcsize(spec)))


def name(stream, width):
    length, = field(stream, '<'+width)
    return stream.read(length).decode()


def verify_records(path, magic, files):
    # Check the serialized representation against the indexed GLB, independent
    # of the native header readers. A content hash alone misses stale bindings.
    result = {}
    with path.open('rb') as stream:
        tag, count = field(stream, '<4sI')
        if tag != magic or count != len(files):
            raise ValueError(f'Wrong header in {path.name}')
        for _ in range(count):
            key = name(stream, 'H')
            if key in result or key not in files:
                raise ValueError(f'Unexpected or duplicate binding {key} in {path.name}')
            start = stream.tell()
            skin = Skin(files[key])
            indices = skin.triangles.ravel()
            if tag == b'VWM1':
                corners, bones = field(stream, '<IB')
                corners_to_bone = stream.read(corners)
                cylinder, clips = field(stream, '<BB')
                cylinder_id = skin.names.index('Cylinder') if 'Cylinder' in skin.names else 255
                if (corners != len(indices) or bones != len(skin.names) or cylinder != cylinder_id or
                        corners_to_bone != skin.joint[indices].astype('u1').tobytes()):
                    raise ValueError(f'{key}: motion joint or corner-order mismatch')
                labels = set()
                for _ in range(clips):
                    clip = name(stream, 'B')
                    frames, = field(stream, '<H')
                    if clip in labels or clip not in skin.clips or frames != skin.duration_frames(clip)+1:
                        raise ValueError(f'{key}: invalid motion clip {clip}')
                    labels.add(clip)
                    count_bytes = frames*bones*12*4
                    matrices = np.frombuffer(stream.read(count_bytes), dtype='<f4').reshape(frames,bones,3,4)
                    bind = np.broadcast_to(np.eye(4)[:3], (bones,3,4))
                    if (not np.isfinite(matrices).all() or
                            not np.allclose(matrices[0], bind, atol=.0001) or
                            not np.allclose(matrices[:,skin.names.index('Grip')], bind[0], atol=.0001)):
                        raise ValueError(f'{key}/{clip}: invalid frame or displaced grip')
                    if clip == 'breech_open':
                        travel = matrices[:, cylinder, :, 3]
                        if not (travel[2,2]>.002 and abs(travel[2,0])<.001 and
                                travel[-1,0]<-.07 and travel[-1,1]<-.04):
                            raise ValueError(f'{key}: native cylinder unlatch or opening motion is missing')
                if labels != set(skin.clips):
                    raise ValueError(f'{key}: missing clip in archive')
            elif tag == b'VCR2':
                vertices, corners = field(stream, '<II')
                raw = stream.read(vertices*24)
                points = np.ndarray((vertices,3),dtype='<f4',buffer=raw,strides=(24,4))
                actual = np.frombuffer(stream.read(corners*2),dtype='<u2')
                if key == 'assets/mercy_phial.glb':
                    markers = np.ndarray((vertices,),dtype='u1',buffer=raw,offset=23,strides=(24,))
                    if not np.array_equal(markers == 9, skin.joint == skin.names.index('Stopper')):
                        raise ValueError('Native phial stopper mask differs from the weighted surface')
                if not np.array_equal(actual,indices) or not np.array_equal(points,skin.verts):
                    raise ValueError(f'{key}: rest mesh or triangle order differs')
            else:
                bones, vertices, corners = field(stream, '<III')
                if [name(stream,'H') for _ in range(bones)] != skin.names:
                    raise ValueError(f'{key}: changed sleeve rig')
                raw = stream.read(vertices*52)
                points = np.ndarray((vertices,3),dtype='<f4',buffer=raw,strides=(52,4))
                joints = np.ndarray((vertices,4),dtype='u1',buffer=raw,offset=32,strides=(52,1))
                weights = np.ndarray((vertices,4),dtype='<f4',buffer=raw,offset=36,strides=(52,4))
                actual = np.frombuffer(stream.read(corners*4), dtype='<u4')
                if (not np.array_equal(actual,indices) or not np.array_equal(points,skin.verts) or
                        not np.allclose(weights.sum(axis=1),1,atol=1e-4) or joints.max()>=bones or
                        not np.array_equal(joints[np.arange(vertices),weights.argmax(axis=1)],skin.joint)):
                    raise ValueError(f'{key}: sleeve positions, weights or triangle order differ')
            end = stream.tell()
            stream.seek(start)
            result[key] = sha256(stream.read(end-start)).hexdigest()
        if stream.read(1):
            raise ValueError(f'{path.name} has trailing bytes')
    return result


def inspect(pack, directory, weapons, sleeves, records, aliases, bindings):
    weapon_paths = {row['original'] for row in weapons.values()}
    held = {key: file for key,file in bindings.items() if key in weapon_paths}
    sleeve_paths = {r['original'] for r in sleeves.values()} | {'player/arms.glb'}
    worn = {key: file for key,file in bindings.items() if key in sleeve_paths}
    rest = {key:bindings[key] for key in records}
    banks = {}
    for file,magic,expected in [('player/weapon-motion.bin',b'VWM1',held),
                                ('player/controls-models.bin',b'VCR2',rest),
                                ('player/arm-skins.bin',b'VSK1',worn)]:
        path = directory/file
        banks[file] = dict(bytes=path.stat().st_size, sha256=digest(path),
                           records=verify_records(path,magic,expected))
    return {
        'archives': banks, 'inputs': {key:digest(file) for key,file in sorted(bindings.items())},
        'textures': {path.name:digest(path) for path in sorted((pack/'textures').glob('ward_*.png'))},
        'casketAliases': {id:{'nativeKey':key,'runtimeSource':records[key]['original']} for id,key in aliases.items()},
        'rigSHA256': digest(ROOT/'player/rig.json'),
    }


def build(pack, native, verify_only=False):
    weapons, sleeves, records, aliases, actions, suits = sources(pack)
    bindings = source_files(pack, records)
    output = pack/'native'
    if verify_only:
        if inspect(pack, output, weapons, sleeves, records, aliases, bindings) != read(output/'bindings.json'):
            raise ValueError('Native archives or their GLB inputs changed since the cook')
        return
    with TemporaryDirectory(dir=pack) as temp:
        stage = Path(temp)
        for key,file in bindings.items():
            destination = stage/key
            destination.parent.mkdir(parents=True,exist_ok=True)
            destination.symlink_to(file)
        for name_ in ('models','textures'):
            (stage/name_).symlink_to(pack/name_)
        (stage/'player/rig.json').symlink_to(ROOT/'player/rig.json')
        write_json(stage/'combat/player-weapons.json',actions)
        write_json(stage/'armour/catalog.json',suits)
        write_json(stage/'combat/attacks.json',{'actors':{}})
        catalog = {id:dict(file=r['file'],role=r['category'],clips=r['clips'],triangles=r['triangles'])
                   for id,r in weapons.items()}
        write_json(stage/'review/catalog.json',catalog)
        proc = subprocess.run([native, stage],stdout=subprocess.PIPE,text=True)
        if proc.returncode:
            raise RuntimeError('check_pack failed in weapon subset after '+proc.stdout[-160:])
        print(f'Assimp and WorldMesh verified {len(catalog)} weapons')
        with ExitStack() as context:
            for module in (cook_weapon_motion,cook_avatar):
                context.enter_context(patch.object(module,'ROOT',stage))
            cook_weapon_motion.main()
            cook_avatar.main()
        write_rest(stage,records,pack)
        manifest = inspect(pack,stage,weapons,sleeves,records,aliases,bindings)
        write_json(stage/'bindings.json',manifest)
        (output/'player').mkdir(parents=True,exist_ok=True)
        for file in [*manifest['archives'],'bindings.json']:
            (stage/file).replace(output/file)
    print(f'{len(records)} rest meshes, {len(weapons)} weapons and {len(sleeves)} sleeves with the bare avatar under {output}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pack',type=Path,default=ROOT/'review/three-equipment')
    parser.add_argument('--native',type=Path,default=ROOT/'build/check_pack')
    parser.add_argument('--verify-only',action='store_true')
    args = parser.parse_args()
    build(args.pack.resolve(),args.native.resolve(),args.verify_only)
