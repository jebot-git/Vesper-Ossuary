"""Bake the eight district denizens' gait, offense and rupture variants at 30 Hz."""
import json
from pathlib import Path
import struct
import numpy as np

from build_attacks import Skin

ROOT = Path(__file__).resolve().parents[1]
DENIZENS = ('bridle_hound', 'ink_surgeon', 'hearth_chimera', 'window_moth',
            'salter_of_names', 'lamp_medusa', 'warden', 'vesper_astronomer')


def matrix(node, values):
    if 'matrix' in node:
        return np.array(node['matrix']).reshape(4, 4).T
    q = np.asarray(values.get('rotation', node.get('rotation', [0, 0, 0, 1])), dtype=float)
    x, y, z, w = q / np.linalg.norm(q)
    basis = np.array([[1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)],
                      [2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)],
                      [2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)]])
    result = np.eye(4)
    result[:3, :3] = basis * values.get('scale', node.get('scale', [1, 1, 1]))
    result[:3, 3] = values.get('translation', node.get('translation', [0, 0, 0]))
    return result


def bake(skin, clip, loop):
    animation = skin.clips[clip]
    frames = skin.duration_frames(clip)
    tracks = []
    for channel in animation['channels']:
        sampler = animation['samplers'][channel['sampler']]
        interpolation = sampler.get('interpolation', 'LINEAR')
        assert interpolation in ('STEP', 'LINEAR')
        tracks.append((channel['target']['node'], channel['target']['path'],
                       skin.array(sampler['input']).ravel(), skin.array(sampler['output']), interpolation))
    poses = []
    for frame in range(frames+1):
        t = frame/30
        values = [{} for _ in skin.nodes]
        for node, prop, times, samples, interpolation in tracks:
            if interpolation == 'STEP':
                key = max(0, np.searchsorted(times, t+1e-7, side='right')-1)
                values[node][prop] = samples[key]
                continue
            b = min(len(times)-1, int(np.searchsorted(times, t)))
            a = max(b-1, 0)
            blend = np.clip((t-times[a])/(times[b]-times[a]), 0, 1) if a != b else 0
            start, end = samples[a], samples[b]
            if prop == 'rotation' and np.dot(start, end) < 0:
                end = -end
            values[node][prop] = start + (end-start)*blend
        world = {}
        def transform(i):
            if i not in world:
                local = matrix(skin.nodes[i], values[i])
                world[i] = transform(skin.parent[i]) @ local if i in skin.parent else local
            return world[i]
        bones = np.array([transform(i) for i in skin.node_ids])
        poses.append((bones @ skin.inverse)[:, :3])
        if frame in (0, frames//2):
            # Cross-check against the same evaluator used to bake combat sockets.
            j = len(skin.names)//2
            local = [.023, .047, -.013]
            actual = (bones[j] @ [*local, 1])[:3]
            reference = skin.pose_point(clip, frame, {'joint': skin.names[j], 'offsetM': local})
            assert np.allclose(actual, reference, atol=1e-5), clip
    poses = np.asarray(poses, dtype='<f4')
    assert np.isfinite(poses).all(), clip
    if loop:
        assert np.max(np.abs(poses[-1]-poses[0])) < .001, clip
    assert np.max(np.abs(poses-poses[0])) > .001, clip
    return poses


def separation_support(skin,removable,clips):
    """Return indexed draw corners that can be lowest in any linear frame or gait blend."""
    # Include only indexed positions and collapse the UV/normal seams.
    corners=skin.triangles.ravel()
    points,first=np.unique(np.c_[skin.joint[corners],skin.verts[corners]],axis=0,return_index=True)
    joints=points[:,0].astype(int)
    positions=np.c_[points[:,1:],np.ones(len(points))]
    low=np.full(len(points),np.inf)
    high=np.full(len(points),-np.inf)
    for clip in clips:
        heights=np.einsum('fvj,vj->fv',clip[:,joints,1,:],positions)
        low=np.minimum(low,heights.min(axis=0))
        high=np.maximum(high,heights.max(axis=0))
    detached=joints==removable
    # One remaining point is always below the ceiling even as gait mixes.
    # If the lost limb never reaches it, this rig has zero runtime cost.
    ceiling=high[~detached].min()+1e-5
    if low[detached].min()>ceiling:
        return []
    # Within each set, discard points always above another point. Each posed
    # height is affine in the skin matrix, so the bound also covers subframes.
    keep=low<=np.where(detached,high[detached].min()+1e-5,ceiling)
    return [(joint,first[keep & (joints==joint)])
            for joint in np.unique(joints[keep])]


def main(root=None, denizens=DENIZENS, removable=None):
    from cook_injury_anatomy import CAST
    root = ROOT if root is None else root
    catalogue = json.loads((root/'review/catalog.json').read_text())
    attacks=json.loads((root/'combat/attacks.json').read_text())['actors']
    if removable is None:
        removable={slug:part for slug,part,_ in (line.split() for line in CAST.strip().splitlines())}
    output = bytearray(b'VDM4'+struct.pack('<I', len(denizens)))
    for enemy in denizens:
        path = catalogue[enemy]['file']
        skin = Skin(root/path)
        # The runtime meshes are rigid multipart skins. Refuse silently losing a
        # second weighted influence if a future character changes that contract.
        raw = (root/path).read_bytes()
        doc = json.loads(raw[20:20+struct.unpack_from('<I', raw, 12)[0]])
        attrs = doc['meshes'][0]['primitives'][0]['attributes']
        weights = skin.array(attrs['WEIGHTS_0'])
        assert np.all((weights > 0).sum(axis=1) == 1) and np.allclose(weights.sum(axis=1), 1)
        membership = skin.joint[skin.triangles].ravel()
        assert membership.max() < len(skin.names) < 256
        key = path.encode()
        output.extend(struct.pack('<H', len(key))+key)
        output.extend(struct.pack('<II', len(membership), len(skin.names)))
        output.extend(membership.astype('u1').tobytes())
        sockets=attacks[enemy]['sockets']
        output.extend(struct.pack('<B',len(sockets)))
        for name,socket in sockets.items():
            label=name.encode()
            j=skin.names.index(socket['joint'])
            point=np.linalg.inv(skin.inverse[j]) @ [*socket['offsetM'],1]
            output.extend(struct.pack('<B',len(label))+label+struct.pack('<B3f',j,*point[:3]))
        clips = ('vigil', 'procession') if enemy == 'warden' else ('idle', 'advance')
        attack = next(name for name in skin.clips if name.startswith('attack_'))
        clips += (attack, 'counter', 'rupture_idle', 'rupture_advance', 'rupture_attack', 'rupture_counter', 'stagger')
        wounded=[]
        for index, clip in enumerate(clips):
            frames = bake(skin, clip, loop=index in (0,1,4,5))
            output.extend(struct.pack('<I', len(frames)))
            output.extend(frames.tobytes())
            if 4<=index<8:wounded.append(frames)
        part=skin.names.index(removable[enemy])
        support=separation_support(skin,part,wounded)
        output.extend(struct.pack('<BB',part,len(support)))
        for joint,indices in support:
            points=skin.verts[skin.triangles.ravel()[indices]].astype('<f4')
            output.extend(struct.pack('<BH',joint,len(points)))
            output.extend(points.tobytes())
    path = root/'dungeon/denizen-motion.bin'
    path.parent.mkdir(exist_ok=True)
    path.write_bytes(output)
    print(f'{len(denizens)} denizens, {9*len(denizens)} gait, offensive and stagger takes, {len(output):,} bytes')


if __name__ == '__main__':
    main()
