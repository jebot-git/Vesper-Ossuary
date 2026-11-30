"""Build the weighted human arms and finger mesh against the wearable bind skeleton."""
import json
from math import cos, pi, sin
from pathlib import Path
import sys

import bpy
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from library.bake import bind_rigid_rig
from library.finish import bind_atlas
from library.kit import Kit
from library.skin_uv import skin_uv

rig = json.loads((ROOT/'player/rig.json').read_text())
joints = rig['joints']
kit = Kit()
blends = {}


def to_blender(position):
    x, y, z = position
    return x, -z, y


def point(name):
    return Vector(joints[name]['position'])


def tube(rings, count, side, region, dorsal=(0, 1, 0), wrist_row=None, nail_row=None):
    """Smooth, connected cross sections with a two-joint crease at each bend."""
    verts = []
    faces = []
    uvs = []
    regions = []
    offset = len(kit.verts)
    for row, (center, radius, thickness, weights) in enumerate(rings):
        before = rings[max(0, row-1)][0]
        after = rings[min(len(rings)-1, row+1)][0]
        axis = (after-before).normalized()
        # Forward-facing fingers have a broad dorsal plane. Align cross sections
        # to its normal so finger tips and palms stay flattened in a fist.
        across = Vector(dorsal).cross(axis).normalized()
        normal = axis.cross(across).normalized()
        for k in range(count):
            angle = 2*pi*k/count
            v = center + across*radius*cos(angle) + normal*thickness*sin(angle)
            verts.append(to_blender(v))
            blends[offset+len(verts)-1] = weights
        if row:
            for k in range(count):
                a = (row-1)*count+k
                b = (row-1)*count+(k+1)%count
                faces.append((a,b,b+count,a+count))
                surface = region
                u0, u1 = k/count, (k+1)/count
                start, end = 0, len(rings)-1
                if wrist_row is not None:
                    if row <= wrist_row:
                        end = wrist_row
                    else:
                        surface, start = 'palm', wrist_row
                if nail_row == row and k in (1, 2, 3):
                    # Two facets of the distal skin itself form a keratin plate.
                    # Shared vertices keep the nail seated at every flexion angle.
                    surface, start, end = 'nail', row-1, row
                    u0, u1 = (k-1)/3, k/3
                v0, v1 = (row-1-start)/(end-start), (row-start)/(end-start)
                uvs.append([(u0,v0),(u1,v0),(u1,v1),(u0,v1)])
                regions.append(side+':'+surface)
    for ids in (list(reversed(range(count))), list(range(len(verts)-count,len(verts)))):
        faces.append(ids)
        uvs.append([(.5+.45*cos(2*pi*(idx%count)/count),.5+.45*sin(2*pi*(idx%count)/count)) for idx in ids])
    kit.add(verts,faces,side+':'+region,uvs)
    kit.materials[-len(faces):] = regions + [side+':cap']*2


def hand(side):
    def j(part):
        return part+'.'+side
    s, e, w, p = (point(j(n)) for n in ('UpperArm','Forearm','Wrist','Palm'))
    upper, fore, palm = ({j(n):1} for n in ('UpperArm','Forearm','Palm'))
    tube([(s,.063,.072,upper),(s.lerp(e,.20),.064,.065,upper),
          (s.lerp(e,.50),.063,.055,upper),(s.lerp(e,.86),.045,.042,upper),
          (e,.044,.043,{j('UpperArm'):.5,j('Forearm'):.5}),
          (e.lerp(w,.16),.049,.049,fore),(e.lerp(w,.40),.046,.047,fore),
          (e.lerp(w,.75),.035,.034,fore),
          (e.lerp(w,.93),.030,.023,{j('Forearm'):.74,j('Wrist'):.26}),
          (w,.029,.019,{j('Forearm'):.30,j('Wrist'):.70}),
          (w.lerp(p,.25),.031,.018,{j('Wrist'):.80,j('Palm'):.20}),
          (w.lerp(p,.50),.034,.017,{j('Wrist'):.6,j('Palm'):.4}),
          (w.lerp(p,.75),.038,.016,{j('Wrist'):.30,j('Palm'):.70}),
          (p,.041,.014,palm),(p+Vector((0,0,-.029)),.039,.013,palm),
          (p+Vector((0,0,-.037)),.033,.010,palm)],10,side,'arm',wrist_row=9)
    for digit,r in [('Thumb',.0115),('Index',.0095),('Middle',.010),('Ring',.0093),('Little',.008)]:
        bones=[j(n) for n in rig['xrJointOrder'] if n.startswith(digit)]
        rings=[]
        for i,bone in enumerate(bones):
            pos=point(bone)
            previous=bones[i-1] if i else j('Palm')
            widths=[1.03,1,.85,.73,.30] if digit!='Thumb' else [1.35,1,.82,.30]
            size=r*widths[i]
            # The four palm rays emerge from within the flattened palm.
            if i==0 and digit!='Thumb':
                pos=point(bones[0]).lerp(point(bones[1]),.78)
            rings.append((pos,size,size*.83,{previous:.4,bone:.6}))
            if i<len(bones)-1:
                end=point(bones[i+1])
                if i == len(bones)-2:
                    rings.append((pos.lerp(end,.26),size*.99,size*.83,{bone:1}))
                    nail_row = len(rings)
                    rings.append((pos.lerp(end,.81),size*.73,size*.61,{bone:1}))
                else:
                    rings.append((pos.lerp(end,.41),size*.94,size*.77,{bone:1}))
        # The thumbnails face the radial side when the thumb opposes the pads.
        radial = -1 if side == 'R' else 1
        dorsal = (radial,.30,0) if digit=='Thumb' else (0,1,0)
        tube(rings,8,side,digit,dorsal=dorsal,nail_row=nail_row)



def build():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    for name,joint in joints.items():
        kit.part(name,to_blender(joint['position']),joint['parent'])
    for side in ('L','R'):
        hand(side)
    mesh=bpy.data.meshes.new('Arms and hands')
    mesh.from_pydata(kit.verts,[],kit.faces)
    mesh.update()
    obj=bpy.data.objects.new('Bare arms and hands',mesh)
    bpy.context.collection.objects.link(obj)
    uv=mesh.uv_layers.new(name='Bilateral skin atlas')
    color=mesh.color_attributes.new(name='Palette',type='BYTE_COLOR',domain='CORNER')
    for f,mat,coords in zip(mesh.polygons,kit.materials,kit.uv,strict=True):
        side,region=mat.split(':')
        for i,xy in zip(f.loop_indices,coords,strict=True):
            uv.data[i].uv=skin_uv(side,region,xy)
            color.data[i].color_srgb=(1,1,1,1)
    material=bpy.data.materials.new('Ward skin and keratin')
    material.use_nodes=True
    paint=material.node_tree.nodes.new('ShaderNodeVertexColor')
    paint.layer_name=color.name
    material.node_tree.links.new(paint.outputs['Color'],material.node_tree.nodes['Principled BSDF'].inputs['Base Color'])
    mesh.materials.append(material)
    for i,weights in blends.items():
        kit.weights[i]=next(iter(weights))
    armature=bind_rigid_rig(obj,kit,'player arms')
    for i,weights in blends.items():
        for name,value in weights.items():
            obj.vertex_groups[name].add([i],value,'REPLACE')
    armature.name='Wearer'
    path=ROOT/'player/arms.glb'
    bpy.ops.export_scene.gltf(filepath=str(path),export_format='GLB',export_animations=False,
                              export_all_influences=False,export_cameras=False,export_lights=False)
    bind_atlas(path, ('player_skin','player_skin_orm'), 'Ossuary pallid skin and keratin')
    mesh.calc_loop_triangles()
    print(f'{path.name}: {len(mesh.loop_triangles)} triangles, {len(joints)} joints')


if __name__=='__main__':
    build()
