"""Build an isolated GLB from a Kit with one atlas surface and one optional rig."""
from hashlib import sha256
from math import cos,sin,tau,radians
from pathlib import Path
import json
import bpy
from mathutils import Vector
from .materials import atlas_uv,surface_tint
from .finish import bind_atlas
from .combat_motion import BEAST_CYCLES, HOVER, SLIDES, FloorContact, advance_angles, bake_combat

ROOT=Path(__file__).resolve().parents[1]
SWAY=json.loads((ROOT/'motion/kimodo-sway.json').read_text())['lateral']
BRACE=json.loads((ROOT/'motion/brace.json').read_text())['shoulder']

def sample(curve,t):
    x=max(0,min(1,t))*(len(curve)-1)
    i=int(x)
    return curve[i]+(curve[min(i+1,len(curve)-1)]-curve[i])*(x-i)

def bind_rigid_rig(obj,k,slug):
    rig_data=bpy.data.armatures.new('Skeleton')
    rig=bpy.data.objects.new('Skeleton',rig_data)
    bpy.context.collection.objects.link(rig)
    bpy.context.view_layer.objects.active=rig
    rig.select_set(True)
    bpy.ops.object.mode_set(mode='EDIT')
    for name,(head,parent) in k.parts.items():
        bone=rig_data.edit_bones.new(name)
        bone.head=head
        bone.tail=Vector(head)+Vector((0,0,.08))
        if parent: bone.parent=rig_data.edit_bones[parent]
    bpy.ops.object.mode_set(mode='OBJECT')
    for name in k.parts:
        vg=obj.vertex_groups.new(name=name)
        members=[i for i,j in enumerate(k.weights) if j==name]
        if members: vg.add(members,1.,'REPLACE')
    if any(w is None for w in k.weights):
        raise ValueError(f'{slug}: unweighted geometry')
    obj.parent=rig
    obj.modifiers.new('Rigid articulation','ARMATURE').object=rig
    return rig

def animate(obj,k,slug):
    rig=bind_rigid_rig(obj,k,slug)
    scene=bpy.context.scene
    scene.render.fps=30
    if hasattr(k,'weapon_motion'):
        from .weapon_motion import bake_weapon
        bake_weapon(rig,k)
        return
    # Same G1 offline transfer and periodic endpoints as the first warden.
    seed=sha256(slug.encode()).digest()[0]
    root=next(iter(k.parts))
    cycle=BEAST_CYCLES.get(slug)
    airborne=slug in HOVER or slug=='pulpit_runner'
    planted=None if airborne or slug in ('choir_clam','widows_oculus') else FloorContact(rig,obj)
    for clip,frames in [('idle',60+seed%20),('advance',36+seed%15),('omen',42+seed%18)]:
        action=bpy.data.actions.new(clip)
        rig.animation_data_create().action=action
        samples=frames if cycle or (planted and clip!='omen') else 16
        for j in range(samples+1):
            phase=j/samples
            frame=frames*phase
            wave=sin(tau*phase)
            sway=sample(SWAY,phase)-SWAY[0]
            tell=sample(BRACE,phase/.62) if phase<=.62 else max(0,1-(phase-.62)/.38)
            for i,(name,(pivot,parent)) in enumerate(k.parts.items()):
                p=rig.pose.bones[name]
                p.rotation_mode='XYZ'
                lname=name.lower()
                sign=-1 if lname.endswith(('.r','_r','right')) else 1
                if cycle:
                    a,offset=cycle(clip,phase,name,sway,tell)
                elif clip=='idle':
                    a=(wave*(1.4 if parent is None else 2.8),0,sign*wave*1.2)
                    offset=(0,.009*(1-cos(tau*phase)),0)
                elif clip=='advance':
                    step=sign*wave
                    if any(x in lname for x in ('shin','thigh','leg','paw','arm','fore','claw','wing','fin')):
                        a=(step*(16 if 'shin' not in lname else -20),0,sign*sway*3)
                    elif 'tail' in lname or 'pendulum' in lname:
                        a=(3*wave,15*sway,0)
                    else:
                        a=(wave*2,2*sway,3*sway)
                    offset=(sway*.019,.009*(1-cos(2*tau*phase)),0)
                else:
                    cue=k.motion.get(name)
                    if cue is None:
                        amp=5 if parent is None else (24 if any(x in lname for x in ('arm','wing','head','jaw','fore')) else 9)
                        a=(amp*tell,sign*3*tell,sign*amp*.25*tell)
                    else:
                        # All bones point up in rest pose: local X/Y/Z correspond
                        # to Blender world X/Z/-Y.
                        a=(cue[0]*tell,cue[2]*tell,-cue[1]*tell)
                    offset=(0,getattr(k,'omen_root_dip',-.045)*tell,0)
                if hasattr(k,'pose'):
                    a,offset=k.pose(clip,phase,name)
                if clip=='advance' and not cycle:
                    a=advance_angles(slug,name,phase,sway,a)
                slide=SLIDES.get((slug,name))
                if slide:
                    # Keep the press platen and organ pipes on their guide rails.
                    a=(0,0,0)
                    travel=tell if clip=='omen' else (.35 if clip=='advance' else .12)*(.5-.5*cos(tau*phase))
                    offset=(0,slide[0]*travel,0)
                p.rotation_euler=tuple(map(radians,a))
                p.keyframe_insert('rotation_euler',frame=frame,group=name)
                if name==root or slide or (slug,name)==('choir_clam','choir'):
                    p.location=offset
                    p.keyframe_insert('location',frame=frame,group=name)
            if planted:
                body=rig.pose.bones[root]
                body.location.y+=planted.correction(rig.pose.bones)
                body.keyframe_insert('location',frame=frame,group=root)
        track=rig.animation_data.nla_tracks.new()
        track.strips.new(clip,0,action)
        track.mute=True
        rig.animation_data.action=None
    bake_combat(rig,obj,slug,k.motion)
    for p in rig.pose.bones:
        p.location=(0,0,0); p.rotation_euler=(0,0,0)
    scene.frame_set(0)

def export(module,slug,path,cap):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    k=module.build(slug)
    mesh=bpy.data.meshes.new(slug)
    mesh.from_pydata(k.verts,[],k.faces)
    mesh.update()
    mesh.calc_loop_triangles()
    if not 0<len(mesh.loop_triangles)<=cap:
        raise ValueError((slug,len(mesh.loop_triangles),cap))
    obj=bpy.data.objects.new(module.ROSTER[slug],mesh)
    bpy.context.collection.objects.link(obj)
    layer=mesh.uv_layers.new(name='Ward atlas')
    attr=mesh.color_attributes.new(name='Palette',type='BYTE_COLOR',domain='CORNER')
    for f,material,uv in zip(mesh.polygons,k.materials,k.uv,strict=True):
        rgb=surface_tint(material)
        rgba=tuple(int(rgb[i:i+2],16)/255 for i in (0,2,4))+(1.,)
        for i,xy in zip(f.loop_indices,uv,strict=True):
            layer.data[i].uv=atlas_uv(material,xy)
            pigment=k.vertex_tints.get(mesh.loops[i].vertex_index)
            attr.data[i].color_srgb=(*pigment,1.) if pigment is not None else rgba
    mat=bpy.data.materials.new('Ward atlas')
    mat.use_nodes=True
    vc=mat.node_tree.nodes.new('ShaderNodeVertexColor')
    vc.layer_name=attr.name
    pbr=next(n for n in mat.node_tree.nodes if n.type=='BSDF_PRINCIPLED')
    mat.node_tree.links.new(vc.outputs['Color'],pbr.inputs['Base Color'])
    mesh.materials.append(mat)
    if k.parts: animate(obj,k,slug)
    path.parent.mkdir(parents=True,exist_ok=True)
    bpy.ops.export_scene.gltf(filepath=str(path),export_format='GLB',export_animation_mode='ACTIONS',
                              export_animations=bool(k.parts),export_frame_range=False)
    bind_atlas(path)
