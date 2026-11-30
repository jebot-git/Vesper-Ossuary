"""Check tracked contact surfaces and animated workings on reimported player weapons."""
import json
from pathlib import Path
import struct
import sys

import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from library.weapon_motion import BREECH_FRAMES,MELEE_KEYS,RANGED_KEYS


def check(path):
    raw=path.read_bytes()
    length=struct.unpack_from('<I',raw,12)[0]
    doc=json.loads(raw[20:20+length])
    profile=doc['meshes'][0]['extras']['vesperCombat']
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene=bpy.context.scene
    scene.render.fps=30
    bpy.ops.import_scene.gltf(filepath=str(path))
    obj=next(o for o in scene.objects if o.type=='MESH')
    rig=obj.parent
    fixed=obj.vertex_groups['Grip'].index
    fixed_ids=[v.index for v in obj.data.vertices if any(g.group==fixed and g.weight>.999 for g in v.groups)]
    assert fixed_ids, path
    keys=MELEE_KEYS if 'guardSegment' in profile else RANGED_KEYS
    if 'Cylinder' in rig.pose.bones:
        keys = dict(keys,breech_open=((0,0),(BREECH_FRAMES,1)))
    deps=bpy.context.evaluated_depsgraph_get()

    def local(point):
        x,y,z=point
        return obj.matrix_world.inverted()@Vector((x,-z,y))

    contacts=[(local(p),.040) for p in (profile['grip'],profile['supportGrip']) if p]
    if 'guardSegment' in profile:
        a,b=map(local,profile['guardSegment'])
        contacts.extend((a.lerp(b,i/10),.025) for i in range(11))
        contacts.append((local(profile['strikeFace']['center']),.016))
    else:
        catch=local(profile['interceptDisk']['center'])
        axis=(local(profile['returnSocket']['center'])-catch).normalized()

    poses=0
    for name,beats in keys.items():
        action=bpy.data.actions[name]
        rig.animation_data.action=action
        rig.animation_data.action_slot=action.slots[0]
        assert tuple(action.frame_range)==(0,beats[-1][0]),(path,name,tuple(action.frame_range))
        travel=0
        for frame in range(beats[-1][0]+1):
            scene.frame_set(frame)
            evaluated=obj.evaluated_get(deps)
            vertices=[v.co.copy() for v in evaluated.data.vertices]
            if frame==0:
                rest=vertices
            delta=[(a-b).length for a,b in zip(vertices,rest,strict=True)]
            travel=max(travel,max(delta))
            assert max(delta[i] for i in fixed_ids)<.0001,(path,name,frame,'grip moved')
            if frame==beats[-1][0]:
                if name=='breech_open':
                    assert .07<max(delta)<.13,(path,name,'open pose',max(delta))
                else:
                    assert max(delta)<.0001,(path,name,'seam',max(delta))
            mesh=BVHTree.FromObject(obj,deps)
            for point,tolerance in contacts:
                gap=mesh.find_nearest(point)[3]
                assert gap<tolerance,(path.stem,name,frame,point,gap)
            if 'interceptDisk' in profile:
                assert mesh.ray_cast(catch-axis*.65,axis,2)[0] is None,(path.stem,name,frame,'blocked sightline')
            poses+=1
        assert travel>.001,(path,name,'static')
    print('WEAPON MOTION PASS',path.stem,poses)
    return poses


if __name__=='__main__':
    files=[ROOT/'assets/vesper_tollfork.glb',*sorted((ROOT/'assets/weapons').glob('*.glb'))]
    print('Checked frames',sum(check(path) for path in files))
