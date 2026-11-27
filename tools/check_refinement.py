"""Ray-test the actual exported tell poses from a neighbouring dungeon square."""
from math import floor
from pathlib import Path
import bpy
from mathutils import Vector

ROOT=Path(__file__).resolve().parents[1]

def check(slug,target,guard,clip_name='omen'):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene=bpy.context.scene
    scene.render.fps=30
    bpy.ops.import_scene.gltf(filepath=str(ROOT/'assets/enemies'/f'{slug}.glb'))
    obj=next(o for o in scene.objects if o.type=='MESH')
    rig=obj.parent
    clip=bpy.data.actions[clip_name]
    rig.animation_data.action=clip
    rig.animation_data.action_slot=clip.slots[0]
    heights=[]
    if clip_name=='stagger':
        # Hold frame 12 while the intercepted bolt travels back to the target.
        # Check the complete usable interval on the authored 30 Hz timeline.
        phases=[0,*(frame/36 for frame in range(8,25)),1]
    else:
        phases=(0,.35,.5,.625,.75,.875,1)
    for phase in phases:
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
                assert first in guard,(slug,clip_name,phase,first)
            elif phase==.625 or clip_name=='stagger':
                assert first==target,(slug,clip_name,phase,first)
    if heights:
        assert heights[3]-heights[0]>.30,(slug,heights)
    print('POSE PASS',slug,clip_name)

for slug,target,guard in [
    ('pallbearer_sow',None,()),
    ('latch_bailiff','WardSeal',('GateGuard',)),
    ('mirrorgraft','ReturnIris',('MirrorLid.L','MirrorLid.R')),
    ('lamp_medusa','lens',('shutter.L','shutter.R')),
    ('widows_oculus','Lens',('UpperLid','LowerLid')),
]:
    check(slug,target,guard)
    if target:
        check(slug,target,guard,'stagger')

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

# Measure actual guide travel after GLB import, independently of parent recoil.
for slug,part,attack,travel in [('last_archivist','PressJaw','crush',.148),
                                ('organ_votary','PipeBank','volley',.100)]:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene=bpy.context.scene
    scene.render.fps=30
    bpy.ops.import_scene.gltf(filepath=str(ROOT/'assets/enemies'/f'{slug}.glb'))
    rig=next(o for o in scene.objects if o.type=='ARMATURE')
    for action_name,ready,release in [('attack_'+attack,24,28),('counter',15,20)]:
        clip=bpy.data.actions[action_name]
        rig.animation_data.action=clip
        rig.animation_data.action_slot=clip.slots[0]
        positions=[]
        for tick in (0,ready,release,round(clip.frame_range[1])):
            scene.frame_set(tick)
            bone=rig.evaluated_get(bpy.context.evaluated_depsgraph_get()).pose.bones[part]
            positions.append(bone.matrix_basis.translation.copy())
        rest,lift,impact,end=positions
        assert (rest-end).length<.001 and abs((lift-impact).length-travel)<.001,(slug,positions)
        assert (lift-rest).dot(impact-rest)<0,(slug,'slide direction')
        print('SLIDE PASS',slug,action_name)

# Sample the new creatures from their published files. Keep the wounded support
# level with the intact support and verify visibility of the actual riposte socket.
def check_beast(slug):
    import json
    import sys
    sys.path.insert(0,str(ROOT/'tools'))
    from build_attacks import Skin
    path=ROOT/'assets/enemies'/f'{slug}.glb'
    skin=Skin(path)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene=bpy.context.scene
    scene.render.fps=30
    bpy.ops.import_scene.gltf(filepath=str(path))
    obj=next(o for o in scene.objects if o.type=='MESH')
    rig=obj.parent
    for name in ('idle','advance','rupture_idle','rupture_advance'):
        clip=bpy.data.actions[name]
        rig.animation_data.action=clip
        rig.animation_data.action_slot=clip.slots[0]
        for tick in range(skin.duration_frames(name)+1):
            scene.frame_set(round(clip.frame_range[0])+tick)
            mesh=obj.evaluated_get(bpy.context.evaluated_depsgraph_get())
            lowest=min((mesh.matrix_world@v.co).z for v in mesh.data.vertices)
            assert abs(lowest)<.001,(slug,name,tick,'ground contact',lowest)
    if slug=='choir_clam':
        record=json.loads((ROOT/'combat/attacks.json').read_text())['actors'][slug]
        socket=record['sockets']['weakpoint']
        clip=bpy.data.actions['stagger']
        rig.animation_data.action=clip
        rig.animation_data.action_slot=clip.slots[0]
        for tick in range(8,25):
            scene.frame_set(round(clip.frame_range[0])+tick)
            x,y,z=skin.pose_point('stagger',tick,socket)
            eye=Vector((x,-z-2,y))
            deps=bpy.context.evaluated_depsgraph_get()
            hit,_,_,index,actor,_=scene.ray_cast(deps,eye,Vector((0,1,0)))
            assert hit and actor==obj,(slug,tick,'missed exposed choir')
            vertex=obj.data.vertices[obj.data.polygons[index].vertices[0]]
            owner=obj.vertex_groups[max(vertex.groups,key=lambda g:g.weight).group].name
            assert owner==socket['joint']=='choir',(slug,tick,'occluded throat',owner)
    print('BEAST PASS',slug)

for beast in ('bridle_hound','choir_clam'):
    check_beast(beast)
