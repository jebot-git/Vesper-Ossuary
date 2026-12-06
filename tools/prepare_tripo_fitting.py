"""Reduce one archived P2 FBX in an isolated Blender process for the shared Kit."""
import json
from pathlib import Path
import sys

import bmesh
import bpy

source, output, budget = sys.argv[sys.argv.index('--') + 1:]
budget = int(budget)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.wm.fbx_import(filepath=source)
pieces = [o for o in bpy.context.scene.objects if o.type == 'MESH']
if not pieces:
    raise ValueError(f'Empty FBX: {source}')
bm = bmesh.new()
for piece in pieces:
    mesh = piece.data.copy()
    mesh.transform(piece.matrix_world)
    bm.from_mesh(mesh)
    bpy.data.meshes.remove(mesh)
bmesh.ops.remove_doubles(bm, verts=bm.verts[:], dist=1e-7)
bmesh.ops.triangulate(bm, faces=bm.faces[:])
bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
mesh = bpy.data.meshes.new('Joined fitting')
bm.to_mesh(mesh)
bm.free()
piece = bpy.data.objects.new('Reduced fitting', mesh)
bpy.context.scene.collection.objects.link(piece)
mod = piece.modifiers.new('Preserve silhouette', 'DECIMATE')
mod.ratio = min(1., budget / max(1, len(mesh.polygons)))
dg = bpy.context.evaluated_depsgraph_get()
for attempt in range(8):
    reduced = piece.evaluated_get(dg).data
    reduced.calc_loop_triangles()
    if len(reduced.loop_triangles) <= budget:
        break
    mod.ratio *= .98
    bpy.context.view_layer.update()
else:
    raise RuntimeError('Could not meet triangle budget')
vertices = [list(v.co) for v in reduced.vertices]
triangles = []
seen = set()
for tri in reduced.loop_triangles:
    key = tuple(sorted(tri.vertices))
    if tri.area > 1e-14 and key not in seen:
        triangles.append(list(tri.vertices))
        seen.add(key)
if not triangles:
    raise ValueError('No usable surface')
Path(output).write_text(json.dumps([vertices,triangles],separators=(',',':')))
