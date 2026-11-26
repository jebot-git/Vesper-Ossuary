"""Cook the rest meshes used by the native spatial inventory and practice room."""
import json
from pathlib import Path
import struct

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
DTYPE = {5121: 'u1', 5123: '<u2', 5125: '<u4', 5126: '<f4'}
LANES = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}


def model(path):
    data = path.read_bytes()
    length, = struct.unpack_from('<I', data, 12)
    doc = json.loads(data[20:20+length])
    blob = memoryview(data)[28+length:]

    def read(index):
        entry = doc['accessors'][index]
        view = doc['bufferViews'][entry['bufferView']]
        dtype = np.dtype(DTYPE[entry['componentType']])
        lanes = LANES[entry['type']]
        array = np.ndarray((entry['count'], lanes), dtype=dtype, buffer=blob,
                           offset=view.get('byteOffset', 0)+entry.get('byteOffset', 0),
                           strides=(view.get('byteStride', lanes*dtype.itemsize), dtype.itemsize))
        return array / np.iinfo(dtype).max if entry.get('normalized') else array

    surface, = doc['meshes'][0]['primitives']
    attr = surface['attributes']
    position = read(attr['POSITION'])
    colour = np.rint(read(attr['COLOR_0'])[:, :3].clip(0, 1)*255)
    vertices = np.empty(len(position), dtype=[('p', '<f4', 3), ('uv', '<f4', 2), ('rgb', 'u1', 3)])
    vertices['p'], vertices['uv'], vertices['rgb'] = position, read(attr['TEXCOORD_0']), colour
    indices = read(surface['indices']).reshape(-1)
    assert indices.max() < len(vertices) < 65536 and not len(indices)%3
    return struct.pack('<II', len(vertices), len(indices))+vertices.tobytes()+indices.astype('<u2').tobytes()


def main():
    catalogue = json.loads((ROOT/'review/catalog.json').read_text())
    armour = json.loads((ROOT/'armour/catalog.json').read_text())['sets']
    paths = {value['file'] for value in catalogue.values() if value['role'] in ('melee', 'ranged', 'inventory')}
    paths.update(v['asset'] for suit in armour.values() for v in suit['pieces'].values())
    paths.update(v['asset'] for v in json.loads((ROOT/'combat/player-weapons.json').read_text())['weapons'].values())
    from cook_dungeon_motion import DENIZENS
    paths.update(catalogue[name]['file'] for name in DENIZENS)
    paths.add('player/trail-sack.glb')
    target = ROOT/'player/controls-models.bin'
    with target.open('wb') as out:
        out.write(b'VCR1'+struct.pack('<I', len(paths)))
        for path in sorted(paths):
            encoded = path.encode()
            out.write(struct.pack('<H', len(encoded))+encoded+model(ROOT/path))
    print(f'{len(paths)} rest meshes, {target.stat().st_size:,} bytes')


if __name__ == '__main__':
    main()
