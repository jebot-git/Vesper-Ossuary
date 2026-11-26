"""Fit the archived P2 offering font to the chapel and bake its stone palette."""
from pathlib import Path
from collections import Counter
import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from library.finish import legacy_uv, bind_atlas

import bpy
from mathutils import Matrix, Vector

root = Path(__file__).resolve().parents[1]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.wm.fbx_import(filepath=str(root/'reference/tripo-out/offering-font-1ad392a9/model.fbx'))
obj, = [o for o in bpy.context.scene.objects if o.type == 'MESH']
mesh = obj.data
mesh.transform(obj.matrix_world)
obj.matrix_world = Matrix.Identity(4)
topology = Counter(len(f.vertices) for f in mesh.polygons)
assert topology == {4:752, 3:216}, topology
lo = Vector([min(v.co[k] for v in mesh.vertices) for k in range(3)])
hi = Vector([max(v.co[k] for v in mesh.vertices) for k in range(3)])
pivot = Vector(((lo.x+hi.x)/2, (lo.y+hi.y)/2, lo.z))
for v in mesh.vertices:
    v.co = (v.co-pivot)*(.88/(hi.z-lo.z))
mesh.update()
obj.name = 'Offering font'
mesh.materials.clear()
while len(mesh.color_attributes):
    mesh.color_attributes.remove(mesh.color_attributes[0])
attr = mesh.color_attributes.new(name='Basalt', type='BYTE_COLOR', domain='CORNER')
for poly in mesh.polygons:
    p = poly.center
    color = (.19,.155,.155)
    if p.z > .75 or p.z < .075:
        color = (.34,.29,.25)
    elif abs(p.z-.405)<.018:
        color = (.39,.28,.175)
    elif .38 < p.z < .70 and ((abs(p.x)<.115 and abs(p.y)>.443) or (abs(p.y)<.115 and abs(p.x)>.398)):
        color = (.58,.49,.37)
    for i in poly.loop_indices:
        attr.data[i].color = (*color,1)
mat = bpy.data.materials.new('Offering stone')
mat.use_nodes=True
mat.use_backface_culling=True
shader = next(n for n in mat.node_tree.nodes if n.type=='BSDF_PRINCIPLED')
col = mat.node_tree.nodes.new('ShaderNodeVertexColor')
col.layer_name=attr.name
mat.node_tree.links.new(col.outputs['Color'], shader.inputs['Base Color'])
shader.inputs['Roughness'].default_value=.90
mesh.materials.append(mat)
legacy_uv(mesh, 'offering_font')
bpy.ops.export_scene.gltf(filepath=str(root/'assets/offering_font.glb'), export_texcoords=True)

bind_atlas(Path(__file__).resolve().parents[1] / "assets" / ('offering_font' + ".glb"))
