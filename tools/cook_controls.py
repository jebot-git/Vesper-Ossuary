"""Cook the native rest-mesh library and per-surface Gouraud treatment selectors."""
import json
from pathlib import Path
import struct
from tempfile import NamedTemporaryFile

import numpy as np

from membrane_surfaces import membrane_mask
from tissue_surfaces import tissue_mask, wet_eye_mask

ROOT = Path(__file__).resolve().parents[1]
DTYPE = {5121: 'u1', 5123: '<u2', 5125: '<u4', 5126: '<f4'}
LANES = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}


def model(path, role, *, stopper_joint=None):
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
    uv = read(attr['TEXCOORD_0'])
    colour = colour.astype('u1')
    tiles = np.floor(uv[:, 0]*4).astype(int) + 4*np.floor(uv[:, 1]*4).astype(int)
    if 'JOINTS_0' in attr:
        mesh_node = next(n for n in doc['nodes'] if n.get('mesh') == 0)
        skin = doc['skins'][mesh_node['skin']]
        names = np.array([doc['nodes'][j]['name'] for j in skin['joints']])
        weights = read(attr['WEIGHTS_0'])
        joints = names[read(attr['JOINTS_0'])[np.arange(len(position)), weights.argmax(axis=1)]]
    else:
        joints = np.full(len(position), '')
    indices = read(surface['indices']).reshape(-1)
    # Tissue and membrane membership comes from the original authored palette.
    selector = colour
    if '_VESPER_BASE_COLOR' in attr:
        selector = np.rint(read(attr['_VESPER_BASE_COLOR'])[:, :3].clip(0, 1)*255).astype('u1')
    marker = np.full(len(position), 2, dtype='u1')
    marker[tissue_mask(path.stem, role, tiles, selector, joints)] = 4
    marker[wet_eye_mask(path.stem, role, tiles, selector, joints, position)] = 6
    marker[membrane_mask(path.stem, tiles, selector, joints, position, indices)] = 5
    marker[joints=="Cylinder"]=8
    if path.stem == 'mercy_phial':
        if stopper_joint is None:
            # The original stopper starts inside the neck. Its fixed flange
            # stays on the bottle when the player pulls the cork.
            height = position[:, 1]
            moving = (height > .155) | np.isclose(height, .146, atol=1e-6)
        else:
            moving = joints == stopper_joint
            if not moving.any() or moving.all():
                raise ValueError(f'{path}: incomplete stopper binding {stopper_joint}')
        marker[moving] = 9
    if role == 'backpack':
        # Isolate vellum via the padded atlas swatch; thread, leather and the
        # nearby brass buckles retain the sack's normal illumination response.
        vellum=(uv[:,0]<.5) & (uv[:,1]>320/512) & (uv[:,1]<448/512)
        marker[vellum]=7
    vertices = np.empty(len(position), dtype=[('p', '<f4', 3), ('uv', '<f4', 2), ('rgb', 'u1', 3), ('marker','u1')])
    vertices['p'], vertices['uv'], vertices['rgb'], vertices['marker'] = position, uv, colour, marker
    assert indices.max() < len(vertices) < 65536 and not len(indices)%3
    triangles = marker[indices].reshape(-1, 3)
    if np.any(triangles != triangles[:, :1]):
        raise ValueError(f"{path}: mixed surface treatment within triangle")
    counts = np.bincount(triangles[:, 0], minlength=7)
    return struct.pack('<II', len(vertices), len(indices))+vertices.tobytes()+indices.astype('<u2').tobytes(), counts


def main():
    from cook_final_pistols import cook as cook_final_pistol
    from library.final_pistols import FINAL_PISTOLS
    from pistol_materials import write_atlases
    catalogue = json.loads((ROOT/'review/catalog.json').read_text())
    armour = json.loads((ROOT/'armour/catalog.json').read_text())['sets']
    retired = {'lancet_key', 'wax_pass', 'mourning_coin', 'wake_register'}
    roles = {v['file']: v['role'] for key, v in catalogue.items() if key not in retired}
    roles.update({v['asset']: 'armour' for suit in armour.values() for v in suit['pieces'].values()})
    for weapon in json.loads((ROOT/'combat/player-weapons.json').read_text())['weapons'].values():
        roles.setdefault(weapon['asset'], 'weapon')
    roles['player/trail-sack.glb'] = 'backpack'
    roles['player/munition-casket.glb'] = 'inventory'
    roles['player/bullet-pouch.glb'] = 'inventory'
    for kind in ('plain','heavy','cinder','bile','aether'):
        roles[f'player/round-{kind}.glb'] = 'inventory'
    roles['player/arms.glb'] = 'skin'
    target = ROOT/'player/controls-models.bin'
    coverage = {}
    with NamedTemporaryFile(dir=target.parent, delete=False) as out:
        temporary = Path(out.name)
        try:
            out.write(b'VCR2'+struct.pack('<I', len(roles)))
            for path, role in sorted(roles.items()):
                encoded = path.encode()
                slug = Path(path).stem
                if path == f'assets/weapons/{slug}.glb' and slug in FINAL_PISTOLS:
                    data, _ = cook_final_pistol(FINAL_PISTOLS[slug])
                    counts = np.zeros(10, dtype=int)
                    counts[2] = struct.unpack_from('<I', data, 4)[0] // 3
                else:
                    data, counts = model(ROOT/path, role)
                out.write(struct.pack('<H', len(encoded))+encoded+data)
                coverage[path] = dict(role=role, opaque=int(counts[2]+counts[7:].sum()), tissue=int(counts[4]), membrane=int(counts[5]), wet_eye=int(counts[6]))
        except BaseException:
            temporary.unlink(missing_ok=True)
            raise
    write_atlases()
    temporary.replace(target)
    (ROOT/'review/gouraud-coverage.json').write_text(json.dumps(coverage, indent=2)+'\n')
    print(f'{len(roles)} rest meshes, {target.stat().st_size:,} bytes')


if __name__ == '__main__':
    main()
