"""Ray-test the actual exported tell poses from a neighbouring dungeon square."""
from math import floor
from pathlib import Path
import bpy
from mathutils import Vector

ROOT=Path(__file__).resolve().parents[1]

def check(slug,target,guard):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene=bpy.context.scene
    bpy.ops.import_scene.gltf(filepath=str(ROOT/'assets/enemies'/f'{slug}.glb'))
    obj=next(o for o in scene.objects if o.type=='MESH')
    rig=obj.parent
    clip=bpy.data.actions['omen']
    rig.animation_data.action=clip
    rig.animation_data.action_slot=clip.slots[0]
    heights=[]
    for phase in (0,.35,.5,.625,.75,.875,1):
        f=clip.frame_range[0]+phase*(clip.frame_range[1]-clip.frame_range[0])
        scene.frame_set(floor(f),subframe=f%1)
        deps=bpy.context.evaluated_depsgraph_get()
        mesh=obj.evaluated_get(deps)
        groups={v.index:obj.vertex_groups[max(v.groups,key=lambda g:g.weight).group].name for v in mesh.data.vertices}
        if slug=='pallbearer_sow':
            points=[mesh.matrix_world@v.co for v in mesh.data.vertices]
            assert abs(min(p.z for p in points))<.0011, (slug,phase,'hoof clearance')
            heights.append(max(p.z for i,p in enumerate(points) if groups[i]=='sweep_tusk'))
            continue
        head=rig.evaluated_get(deps).pose.bones[target].head
        point=rig.matrix_world@head
        eye=Vector((0,-2.12,1.52))
        probes=[point]
        if slug=='lamp_medusa':
            lens=[(mesh.matrix_world@v.co).z for v in mesh.data.vertices if groups[v.index]=='lens']
            probes=[Vector((x,-.4,(min(lens)+max(lens))/2)) for x in (-.04,.04)]
            eye=Vector((0,-2.4,1.55))
        if slug=='widows_oculus':
            # Mount the bottom of the housing 0.86 m above the floor.
            eye=Vector((0,-2,.69))
            probes=[Vector((.015,-.15,point.z+delta)) for delta in (-.028,.028)]
        for probe in probes:
            hit,_,_,poly,hit_object,_=scene.ray_cast(deps,eye,(probe-eye).normalized())
            assert hit and hit_object==obj,(slug,phase,'miss')
            first=groups[mesh.data.polygons[poly].vertices[0]]
            if phase in (0,1):
                assert first in guard,(slug,phase,first)
            elif phase==.625:
                assert first==target,(slug,phase,first)
    if heights:
        assert heights[3]-heights[0]>.30,(slug,heights)
    print('POSE PASS',slug)

for slug,target,guard in [
    ('pallbearer_sow',None,()),
    ('latch_bailiff','WardSeal',('GateGuard',)),
    ('mirrorgraft','ReturnIris',('MirrorLid.L','MirrorLid.R')),
    ('lamp_medusa','lens',('shutter.L','shutter.R')),
    ('widows_oculus','Lens',('UpperLid','LowerLid')),
]:
    check(slug,target,guard)

def check_weapon(path):
    import json
    import struct
    from mathutils.bvhtree import BVHTree
    raw=path.read_bytes()
    size=struct.unpack_from('<I',raw,12)[0]
    anchors=json.loads(raw[20:20+size])['meshes'][0]['extras']['vesperCombat']
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(path))
    obj=next(o for o in bpy.context.scene.objects if o.type=='MESH')
    mesh=BVHTree.FromObject(obj,bpy.context.evaluated_depsgraph_get())
    def local(xyz):
        x,y,z=xyz
        return obj.matrix_world.inverted()@Vector((x,-z,y))
    def near(point,tolerance):
        distance=mesh.find_nearest(point)[3]
        assert distance<tolerance,(path.stem,'detached contact',point,distance)
    for grip in (anchors['grip'],anchors['supportGrip']):
        if grip is not None:
            near(local(grip),.04)
    if 'guardSegment' in anchors:
        a,b=map(local,anchors['guardSegment'])
        for i in range(11):
            near(a.lerp(b,i/10),.025)
        near(local(anchors['strikeFace']['center']),.016)
    else:
        catch=local(anchors['interceptDisk']['center'])
        release=local(anchors['returnSocket']['center'])
        axis=(release-catch).normalized()
        if path.stem=='rose_window':
            assert abs((release-catch).length-.134)<.001
        assert mesh.ray_cast(catch-axis*.65,axis,2)[0] is None,(path.stem,'blocked return sight')
    print('CONTACT PASS',path.stem)

for weapon in [ROOT/'assets/vesper_tollfork.glb',*sorted((ROOT/'assets/weapons').glob('*.glb'))]:
    check_weapon(weapon)
