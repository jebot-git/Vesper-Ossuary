"""Build a repeatable two-metre passage bay. Run in a fresh background Blender."""
from pathlib import Path
from math import sqrt
import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from library.finish import legacy_uv, bind_atlas

import bpy

root = Path(__file__).resolve().parents[1]
bpy.ops.wm.read_factory_settings(use_empty=True)
verts, faces, colors = [], [], []
stone = (.16, .155, .17)
ash = (.265, .246, .235)
trim = (.33, .278, .225)

def solid(a, b, color):
    """Join two matching outward-wound rings; a faces away from the far end."""
    start = len(verts)
    count = len(a)
    verts.extend(a + b)
    local = [list(range(count)), list(reversed(range(count, count*2)))]
    for i in range(count):
        j = (i + 1) % count
        local.append([i, i+count, j+count, j])
    for poly in local:
        faces.append([start + v for v in poly])
        colors.append(color)

def box(x0, x1, y0, y1, z0, z1, color):
    xy = [(x0,y0),(x0,y1),(x1,y1),(x1,y0)]
    solid([(x,y,z0) for x,y in xy], [(x,y,z1) for x,y in xy], color)

def arc(x):
    # Two intersecting circles meet at a pointed crown.
    return 1.78 + sqrt(max(0,1.94**2-(abs(x)+.94)**2))

def ring_segment(x0, x1, y0, y1, depth, color):
    cross = [(x0,arc(x0)),(x1,arc(x1)),(x1,arc(x1)+depth),(x0,arc(x0)+depth)]
    solid([(x,y0,z) for x,z in cross], [(x,y1,z) for x,z in cross], color)

box(-1,1,-1,1,-.085,-.008,(.052,.047,.049))
for row in range(4):
    edges = [-1,-.5,0,.5,1] if row%2==0 else [-1,-.75,-.25,.25,.75,1]
    for j,(a,b) in enumerate(zip(edges,edges[1:])):
        shade = .105 + .012*((j*7+row*3)%5)
        box(a+.003,b-.003,-1+row*.5+.004,-.5+row*.5-.004,-.014,0,(shade,shade*.95,shade*.98))
for side in (-1,1):
    def sidebox(a,b,y0,y1,z0,z1,color):
        x = sorted([side*a,side*b])
        box(*x,y0,y1,z0,z1,color)
    sidebox(.986,1,-1,1,0,1.85,stone)
    sidebox(.953,1,-1,1,.10,.18,ash)
    sidebox(.965,1,-1,1,1.66,1.73,trim)
    sidebox(.84,1,-.14,.14,0,.22,ash)
    sidebox(.875,1,-.095,.095,.22,1.68,ash)
    sidebox(.836,1,-.15,.15,1.68,1.82,trim)
for i in range(12):
    x0, x1 = -1+i/6, -1+(i+1)/6
    ring_segment(x0,x1,-1,1,.12,stone if i%2==0 else (.18,.175,.18))
    # Inset rib hides the roof seam and picks up the two capitals.
    xa,xb = .88*x0,.88*x1
    cross = [(xa,arc(x0)-.04),(xb,arc(x1)-.04),(x1,arc(x1)+.01),(x0,arc(x0)+.01)]
    solid([(x,-.105,z) for x,z in cross], [(x,.105,z) for x,z in cross],ash)
mesh = bpy.data.meshes.new('Ribbed ashlar and setts')
mesh.from_pydata(verts, [], faces)
mesh.update()
obj = bpy.data.objects.new('Vesper passage • 2m bay',mesh)
bpy.context.collection.objects.link(obj)
attr = mesh.color_attributes.new(name='Palette', type='BYTE_COLOR', domain='CORNER')
for poly, rgb in zip(mesh.polygons,colors):
    for i in poly.loop_indices:
        attr.data[i].color = (*rgb,1)
mat = bpy.data.materials.new('Chapel stone')
mat.use_nodes = True
shader = next(n for n in mat.node_tree.nodes if n.type=='BSDF_PRINCIPLED')
col = mat.node_tree.nodes.new('ShaderNodeVertexColor')
col.layer_name='Palette'
mat.node_tree.links.new(col.outputs['Color'],shader.inputs['Base Color'])
shader.inputs['Roughness'].default_value=.93
mat.use_backface_culling=True
mesh.materials.append(mat)
legacy_uv(mesh, 'gallery_bay')
bpy.ops.export_scene.gltf(filepath=str(root/'assets/gallery_bay.glb'), export_yup=True)

bind_atlas(Path(__file__).resolve().parents[1] / "assets" / ('gallery_bay' + ".glb"))
