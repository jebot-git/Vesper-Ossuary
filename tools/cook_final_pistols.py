"""Convert Night Study pistol GLBs into native VCR2/VWM1 records.

The grip, rotor, cradle, hammer and trigger have independent rigid bindings.
"""
import struct
import numpy as np
from cook_dungeon_motion import matrix
from prepare_hd_equipment import read_glb, array
from library.final_pistols import PISTOL_DIR, fitted_contacts, pistol_manifest
from library.weapon_motion import BREECH_FRAMES, RANGED_KEYS

def joint_for_node(name):
    if name == 'RevolverCylinder' or name.startswith('Chamber_'):
        return 1
    if name in ('CylinderCradle', 'MovingCylinderSaddle'):
        return 2
    if name == 'CradleGuide':
        return 5
    if 'hammer' in name.lower():
        return 3
    if 'trigger' in name.lower():
        return 4
    return 0


def cook(slug):
    info = pistol_manifest()[slug]
    from pistol_materials import material_markers
    path = PISTOL_DIR / 'runtime-parts' / (slug + '.glb')
    doc, blob = read_glb(path)
    nodes = doc['nodes']
    # Sample both parts from the same authored opening. The guide scales
    # about its fixed receiver end while the cylinder and lever slide.
    tracks = {}
    for animation in doc.get('animations', []):
        if animation.get('name') != 'breech_open':
            continue
        for channel in animation['channels']:
            target = channel['target']
            key = (nodes[target['node']].get('name'), target['path'])
            if key not in (('CylinderPivot', 'translation'), ('CradleGuide', 'scale')):
                continue
            sampler = animation['samplers'][channel['sampler']]
            times = array(doc, blob, sampler['input']).reshape(-1)
            values = array(doc, blob, sampler['output'])[:, 0]
            tracks[key] = times, values
    if len(tracks) != 2:
        raise ValueError(f'{slug}: missing cylinder or guide opening motion')
    slide_times, slides = tracks['CylinderPivot', 'translation']
    guide_times, scales = tracks['CradleGuide', 'scale']
    start_time = slide_times[0]
    open_time = slide_times[np.argmax(slides)]
    if open_time <= start_time or scales.max() <= 1:
        raise ValueError(f'{slug}: missing opening travel')
    parent = {child: i for i, n in enumerate(nodes) for child in n.get('children', [])}
    def world(i):
        local = matrix(nodes[i], {})
        return world(parent[i]) @ local if i in parent else local
    markers = material_markers(slug)
    vertex_dtype = np.dtype([('p','<f4',3),('uv','<f4',2),('rgb','u1',3),('marker','u1')])
    vertices, indices, memberships = [], [], []
    count = 0
    control_points = {}
    guide_anchor = None
    for node_id, node in enumerate(nodes):
        if 'mesh' not in node:
            continue
        name = node.get('name','')
        joint = joint_for_node(name)
        transform = world(node_id)
        if joint == 5:
            guide_anchor = transform[0, 3]
        for primitive in doc['meshes'][node['mesh']]['primitives']:
            if primitive.get('mode',4) != 4: raise ValueError(f'{slug}: non-triangle primitive')
            attrs = primitive['attributes']
            pos = array(doc,blob,attrs['POSITION'])
            uv = array(doc,blob,attrs['TEXCOORD_0'])
            colour = array(doc,blob,attrs['COLOR_0'])[:,:3] if 'COLOR_0' in attrs else np.ones((len(pos),3))
            mat_name = doc['materials'][primitive['material']]['name']
            if mat_name not in markers:
                raise ValueError(f'{slug}: no atlas marker for material {mat_name}')
            v = np.empty(len(pos),dtype=vertex_dtype)
            v['p'] = (np.c_[pos,np.ones(len(pos))] @ transform.T)[:,:3]
            if joint in (3, 4):
                control_points.setdefault(joint, []).append(v['p'].copy())
            v['uv'] = uv
            v['rgb'] = np.rint(np.clip(colour, 0, 1)*255).astype('u1')
            v['marker'] = markers[mat_name]
            idx = array(doc,blob,primitive['indices']).reshape(-1).astype(np.int64)
            vertices.append(v)
            indices.append(idx+count)
            memberships.append(np.full(len(idx), joint, dtype='u1'))
            count += len(v)
    vertices = np.concatenate(vertices)
    indices = np.concatenate(indices)
    membership = np.concatenate(memberships)
    if count>=65536 or indices.max()>=count: raise ValueError(f'{slug}: exceeds 16-bit vertex limit')
    rest=struct.pack('<II',count,len(indices))+vertices.tobytes()+indices.astype('<u2').tobytes()
    identity=np.eye(4,dtype=np.float32)[:3]
    if set(control_points) != {3,4}: raise ValueError(f'{slug}: missing hammer or trigger')
    pivots={}
    for joint, chunks in control_points.items():
        points=np.concatenate(chunks); pivot=points.mean(axis=0)
        pivot[1]=points[:,1].min() if joint==3 else points[:,1].max()
        pivots[joint]=pivot
    if guide_anchor is None:
        raise ValueError(f'{slug}: missing guide geometry')
    joint_count = 6
    clips={}
    for name in ('breech_open','rearm','fire','intercept','riposte'):
        frames = BREECH_FRAMES if name=='breech_open' else RANGED_KEYS[name][-1][0]
        poses=np.tile(identity,(frames+1,joint_count,1,1))
        for frame in range(frames+1):
            t=frame/frames
            if name=='breech_open':
                sample_time = start_time + t * (open_time - start_time)
                slide = np.interp(sample_time, slide_times, slides) - slides[0]
                scale = np.interp(sample_time, guide_times, scales) / scales[0]
                poses[frame,5,0,0] = scale
                poses[frame,5,0,3] = guide_anchor * (1 - scale)
                poses[frame,1,0,3]=poses[frame,2,0,3]=slide
            else:
                beats=RANGED_KEYS[name]
                amount=float(np.interp(frame,[x[0] for x in beats],[x[1] for x in beats]))
                for joint in (3,4):
                    angle=amount*(.22 if joint==3 else -.14)
                    c,s=np.cos(angle),np.sin(angle)
                    rot=np.array([[1,0,0],[0,c,-s],[0,s,c]])
                    pivot=pivots[joint]
                    poses[frame,joint,:3,:3]=rot; poses[frame,joint,:,3]=pivot-rot@pivot
                if name=='rearm':
                    # Source wells advance clockwise from +Y, i.e. negative glTF Z.
                    angle=-np.deg2rad(info['index_deg'])*t
                    c,s=np.cos(angle),np.sin(angle)
                    rot=np.array([[c,-s,0],[s,c,0],[0,0,1]])
                    pivot=np.array(fitted_contacts(slug)['cylinderPivot'])
                    poses[frame,1,:3,:3]=rot; poses[frame,1,:,3]=pivot-rot@pivot
        clips[name]=poses.astype('<f4')
    motion=bytearray(struct.pack('<IB',len(membership),joint_count)+membership.tobytes()+struct.pack('<BB',1,len(clips)))
    for name,poses in sorted(clips.items()):
        encoded = name.encode()
        motion.extend(struct.pack('<B', len(encoded)) + encoded)
        motion.extend(struct.pack('<H', len(poses)) + poses.tobytes())
    return rest,bytes(motion)
