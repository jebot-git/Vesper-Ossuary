#!/usr/bin/env python3
"""Stage the opt-in native equipment archive.

Run from any directory: python3 tools/prepare_hd_equipment.py
Copies canonical archives and cooks selected swords, pistols and three pickups. Base colour is
sampled at each indexed UV and collapsed to vertex colour; UV points at a near
white swatch of the existing ward atlas. Each vertex uses its dominant bone.
This discards PBR/texture detail and smooth skinning and requires VR validation.
Never modifies shipping archives or game asset GLBs.
"""
from pathlib import Path
from io import BytesIO
import argparse, hashlib, json, struct, sys, shutil
import numpy as np
from PIL import Image
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / 'tools'))
from build_attacks import Skin
from cook_dungeon_motion import bake, matrix
from library.equipment_selection import SWORDS
HD = ROOT / 'hd'
INDEX = ROOT / 'prototypes/hd-equipment/concept-roster/current-fits.json'
DTYPE = {5121: 'u1', 5123: '<u2', 5125: '<u4', 5126: '<f4'}
LANES = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}

def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()

def read_glb(path):
    raw = path.read_bytes()
    n = struct.unpack_from('<I', raw, 12)[0]
    return (json.loads(raw[20:20 + n]), memoryview(raw)[28 + n:])

def array(doc, blob, i):
    a = doc['accessors'][i]
    v = doc['bufferViews'][a['bufferView']]
    dt = np.dtype(DTYPE[a['componentType']])
    lanes = LANES[a['type']]
    x = np.ndarray((a['count'], lanes), dtype=dt, buffer=blob, offset=v.get('byteOffset', 0) + a.get('byteOffset', 0), strides=(v.get('byteStride', lanes * dt.itemsize), dt.itemsize))
    return x / np.iinfo(dt).max if a.get('normalized') else x

def atlas_point():
    a = np.asarray(Image.open(ROOT / 'textures/ward_detail.png').convert('RGB'), dtype=float) / 255
    avg = sum((a[dy:a.shape[0] - 2 + dy, dx:a.shape[1] - 2 + dx] for dy in range(3) for dx in range(3))) / 9
    score = avg.min(axis=2)
    y, x = np.unravel_index(score.argmax(), score.shape)
    return (((x + 1.5) / a.shape[1], 1 - (y + 1.5) / a.shape[0]), avg[y, x])

def colour_mesh(path, atlas_uv, atlas_rgb):
    doc, blob = read_glb(path)
    prims = doc['meshes'][0]['primitives']
    if len(prims) != 1:
        raise ValueError('multiple primitives')
    pr = prims[0]
    at = pr['attributes']
    pos = array(doc, blob, at['POSITION']).astype('<f4')
    uv = array(doc, blob, at['TEXCOORD_0'])
    idx = array(doc, blob, pr['indices']).reshape(-1)
    if len(pos) >= 65536 or idx.max() >= len(pos) or len(idx) % 3:
        raise ValueError('VCR index limit')
    mat = doc['materials'][pr['material']]['pbrMetallicRoughness']
    tex = mat.get('baseColorTexture')
    if not tex:
        raise ValueError('missing base colour texture')
    image = doc['images'][doc['textures'][tex['index']]['source']]
    view = doc['bufferViews'][image['bufferView']]
    start = view.get('byteOffset', 0)
    raw = bytes(blob[start:start + view['byteLength']])
    pixels = np.asarray(Image.open(BytesIO(raw)).convert('RGB'), dtype=float) / 255
    h, w = pixels.shape[:2]
    u = uv[:, 0] % 1
    v = uv[:, 1] % 1
    x = np.minimum((u * w).astype(int), w - 1)
    y = np.minimum((v * h).astype(int), h - 1)
    factor = np.array(mat.get('baseColorFactor', [1, 1, 1, 1])[:3])
    rgb = np.clip(pixels[y, x] * factor / np.maximum(atlas_rgb, 0.1), 0, 1)
    dtype = np.dtype([('p', '<f4', 3), ('uv', '<f4', 2), ('rgb', 'u1', 3), ('marker', 'u1')])
    vtx = np.empty(len(pos), dtype=dtype)
    vtx['p'] = pos
    vtx['uv'] = atlas_uv
    vtx['rgb'] = np.rint(rgb * 255).astype('u1')
    vtx['marker'] = 2
    return struct.pack('<II', len(pos), len(idx)) + vtx.tobytes() + idx.astype('<u2').tobytes()

def vcr_entries(path):
    b = path.read_bytes()
    assert b[:4] == b'VCR2'
    count = struct.unpack_from('<I', b, 4)[0]
    off = 8
    out = {}
    for _ in range(count):
        n = struct.unpack_from('<H', b, off)[0]
        off += 2
        name = b[off:off + n].decode()
        off += n
        start = off
        nv, ni = struct.unpack_from('<II', b, off)
        off += 8 + nv * 24 + ni * 2
        out[name] = b[start:off]
    if off != len(b):
        raise ValueError('VCR trailing data')
    return out

def vwm_entries(path):
    b = path.read_bytes()
    assert b[:4] == b'VWM1'
    count = struct.unpack_from('<I', b, 4)[0]
    off = 8
    out = {}
    for _ in range(count):
        n = struct.unpack_from('<H', b, off)[0]
        off += 2
        name = b[off:off + n].decode()
        off += n
        start = off
        corners, joints = struct.unpack_from('<IB', b, off)
        off += 5 + corners
        cylinder, clips = struct.unpack_from('<BB', b, off)
        off += 2
        for i in range(clips):
            length = b[off]
            off += 1 + length
            frames = struct.unpack_from('<H', b, off)[0]
            off += 2 + frames * joints * 48
        out[name] = b[start:off]
    if off != len(b):
        raise ValueError('VWM trailing data')
    return out

def motion(path):
    skin = Skin(path)
    membership = skin.joint[skin.triangles].ravel()
    joints = len(skin.names)
    if joints >= 256 or membership.max() >= joints:
        raise ValueError('joint limit')
    o = bytearray(struct.pack('<IB', len(membership), joints) + membership.astype('u1').tobytes())
    cylinder = skin.names.index('Cylinder') if 'Cylinder' in skin.names else 255
    o.extend(struct.pack('<BB', cylinder, len(skin.clips)))
    for label in sorted(skin.clips):
        frames = bake(skin, label, False)
        s = label.encode()
        o.extend(struct.pack('<B', len(s)) + s + struct.pack('<H', len(frames)) + frames.tobytes())
    return bytes(o)

def archive(magic, entries, path):
    data = bytearray(magic + struct.pack('<I', len(entries)))
    for name, body in sorted(entries.items()):
        k = name.encode()
        data.extend(struct.pack('<H', len(k)) + k + body)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)

def add_pistol_actions(vcr, vwm, uv, atlas_rgb):
    """Cook the three fitted action models into the optional graphics pack."""
    actions = {}
    for slug in ('condemned_visage', 'sigil_fingers', 'vesper_bellows'):
        key = f'assets/weapons/{slug}.glb'
        model = ROOT / 'prototypes/hd-equipment/concept-roster/physical-pass/mechanical' / (slug+'.final.glb')
        skin = Skin(model)
        def world(i):
            m = matrix(skin.nodes[i], {})
            return world(skin.parent[i]) @ m if i in skin.parent else m
        def socket(name):
            node = next(i for i,n in enumerate(skin.nodes) if n.get('name') == name)
            return world(node)[:3,3]
        action = {'source': str(model.relative_to(ROOT)), 'sha256': digest(model),
                  'muzzle': socket('MuzzleSocket').tolist()}
        if slug == 'sigil_fingers':
            face = socket('LoadSocket')
            cylinder = skin.names.index('Cylinder')
            local = skin.inverse[cylinder] @ [*face, 1.]
            end = skin.pose_point('breech_open', skin.duration_frames('breech_open'),
                                  {'joint':'Cylinder','offsetM':local[:3]})
            action.update(cylinderFace=face.tolist(), openSide=1 if end[0]>face[0] else -1)
        vcr[key] = colour_mesh(model, uv, atlas_rgb)
        vwm[key] = motion(model)
        actions[key] = action
    return actions


def update_pistols():
    # Preserve the denizen merge and independently cooked equipment.
    path = HD / 'manifest.json'
    manifest = json.loads(path.read_text())
    vcr = vcr_entries(HD / 'player/controls-models.bin')
    vwm = vwm_entries(HD / 'player/weapon-motion.bin')
    manifest['pistolActions'] = add_pistol_actions(vcr, vwm, *atlas_point())
    manifest['weapons'] = sorted(set(manifest['weapons']) | set(manifest['pistolActions']))
    archive(b'VCR2', vcr, HD / 'player/controls-models.bin')
    archive(b'VWM1', vwm, HD / 'player/weapon-motion.bin')
    path.write_text(json.dumps(manifest, indent=2)+'\n')


def main():
    profiles = json.loads((ROOT / 'combat/player-weapons.json').read_text())['weapons']
    roster = json.loads((ROOT / 'review/catalog.json').read_text())
    selected = json.loads(INDEX.read_text())['assets']
    vcr = vcr_entries(ROOT / 'player/controls-models.bin')
    vwm = vwm_entries(ROOT / 'player/weapon-motion.bin')
    uv, atlas_rgb = atlas_point()
    used = {}
    for slug in sorted(SWORDS):
        key = profiles[slug]['asset']
        candidate = ROOT / 'prototypes/hd-equipment/concept-roster/lod' / (slug + '.glb')
        expected = selected[slug]['lod']['sha256']
        if not candidate.is_file() or digest(candidate) != expected:
            raise ValueError(f'{slug}: missing or changed selected LOD')
        if key not in vcr or key not in vwm:
            raise ValueError(f'{slug}: missing canonical archive key')
        mesh = colour_mesh(candidate, uv, atlas_rgb)
        animation = motion(candidate)
        vcr[key] = mesh
        vwm[key] = animation
        used[slug] = {'runtime_key': key, 'lod': str(candidate.relative_to(ROOT)), 'sha256': digest(candidate), 'flags': ['dominant-bone rigidization', 'PBR reduced to vertex colour', 'grip and contact require VR review']}
    pickups = {}
    for slug in ('armour_patchwork', 'sharpening_stone', 'suture_spool'):
        candidate = ROOT / 'prototypes/hd-equipment/concept-roster/lod' / (slug + '.glb')
        key = roster[slug]['file']
        if slug == 'armour_patchwork':
            provenance = candidate.with_suffix('.json')
            expected = json.loads(provenance.read_text())['output_sha256']
        else:
            provenance = ROOT / 'prototypes/hd-equipment/concept-roster/fitted' / (slug + '.utility.json')
            expected = json.loads(provenance.read_text())['lod_sha256']
        if not candidate.is_file() or digest(candidate) != expected or key not in vcr:
            raise ValueError(f'{slug}: missing or changed selected candidate or canonical archive key')
        vcr[key] = colour_mesh(candidate, uv, atlas_rgb)
        pickups[slug] = {'runtime_key': key, 'lod': str(candidate.relative_to(ROOT)), 'sha256': digest(candidate), 'flags': ['provisional envelope fit', 'interaction requires VR review']}
    pistols = add_pistol_actions(vcr, vwm, uv, atlas_rgb)
    archive(b'VCR2', vcr, HD / 'player/controls-models.bin')
    archive(b'VWM1', vwm, HD / 'player/weapon-motion.bin')
    (HD / 'dungeon').mkdir(parents=True, exist_ok=True)
    shutil.copy2(ROOT / 'dungeon/denizen-motion.bin', HD / 'dungeon/denizen-motion.bin')
    paths = [HD / 'player/controls-models.bin', HD / 'player/weapon-motion.bin', HD / 'dungeon/denizen-motion.bin']
    report = {'status': 'equipment-stage intermediate; denizen merge changes the final archive hashes; runtime QA required', 'atlas_uv': uv, 'atlas_rgb': atlas_rgb.tolist(), 'equipment': used, 'pickups': pickups, 'other_equipment': 'canonical fallback; not approved for conversion', 'equipment_stage_files': {str(path.relative_to(ROOT)): {'sha256': digest(path), 'bytes': path.stat().st_size} for path in paths}}
    (HD / 'equipment-conversion.json').write_text(json.dumps(report, indent=2) + '\n')
    manifest = {'status': 'experimental opt-in prototype', 'weapons': sorted([item['runtime_key'] for item in used.values()] + list(pistols)), 'pistolActions': pistols, 'pickups': [item['runtime_key'] for item in pickups.values()], 'denizens': [], 'equipment_provenance': 'equipment-conversion.json'}
    (HD / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
    print(f"Converted {len(used)} swords and {len(pickups)} pickups; {sum((item['bytes'] for item in report['equipment_stage_files'].values())):,} intermediate archive bytes")
if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pistols-only', action='store_true', help='Refresh only pistol entries in the existing merged graphics pack')
    if parser.parse_args().pistols_only:
        update_pistols()
    else:
        main()
