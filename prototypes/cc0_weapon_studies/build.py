"""Fit complete CC0 props in Blender and write the textured MD3 study roster."""
import argparse
from collections import defaultdict
import hashlib
import json
from pathlib import Path
import struct
import sys

import bpy
import numpy as np
from mathutils import Vector

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "denizen_studies"))
from export_models import md3


def load_source(path):
    if path.suffix.lower() == ".blend":
        bpy.ops.wm.open_mainfile(filepath=str(path), load_ui=False, use_scripts=False)
        return
    bpy.ops.wm.read_factory_settings(use_empty=True)
    if path.suffix.lower() == ".obj":
        bpy.ops.wm.obj_import(filepath=str(path))
    elif path.suffix.lower() == ".fbx":
        bpy.ops.import_scene.fbx(filepath=str(path), use_anim=False)
    else:
        raise ValueError(f"Unknown source format: {path}")


def base_color_image(material):
    if not material or not material.node_tree:
        return None
    nodes = material.node_tree.nodes
    shader = next((node for node in nodes if node.type == "BSDF_PRINCIPLED"), None)
    if shader:
        todo = [link.from_node for link in shader.inputs["Base Color"].links]
        seen = set()
        while todo:
            node = todo.pop()
            if node in seen:
                continue
            seen.add(node)
            if node.type == "TEX_IMAGE" and node.image:
                return node.image
            todo.extend(link.from_node for socket in node.inputs for link in socket.links)
    return None


FINISHES = {
    # Linear base colours for source areas with no painted albedo.
    'wood': (.17, .068, .028), 'iron': (.22, .24, .24),
    'brass': (.42, .25, .085), 'leather': (.105, .062, .046),
}


def graded_skin(material, image, finish):
    # Work in display RGB to preserve the brushwork and hue separation of
    # already-painted surfaces. Source images in Blender are scene-linear.
    if image:
        if not len(image.pixels) or min(image.size) == 0:
            raise ValueError(f"Missing source image pixels: {image.name}")
        width, height = image.size
        rgba = np.empty(width * height * 4, np.float32)
        image.pixels.foreach_get(rgba)
        rgba = rgba.reshape(height, width, 4)
        scale = min(1.0, 512 / max(width, height))
        w, h = max(1, round(width * scale)), max(1, round(height * scale))
        ix = np.minimum(((np.arange(w) + .5) * width / w).astype(int), width - 1)
        iy = np.minimum(((np.arange(h) + .5) * height / h).astype(int), height - 1)
        rgba = rgba[iy[:, None], ix].copy()
    else:
        rgba = np.ones((32, 32, 4), dtype=np.float32)
        color = material.diffuse_color if material else (.35, .29, .23, 1)
        if material and material.node_tree:
            node = next((n for n in material.node_tree.nodes if n.type == 'BSDF_PRINCIPLED'), None)
            if node:
                color = node.inputs['Base Color'].default_value
        rgba[:] = list(color)
        if finish:
            rgba[:, :, :3] = FINISHES[finish]
    rgb = np.clip(rgba[:, :, :3], 0, 1)
    rgb = np.where(rgb <= .0031308, 12.92 * rgb, 1.055 * rgb ** (1 / 2.4) - .055)
    luma = rgb @ [.2126, .7152, .0722]
    chroma = np.ptp(rgb, axis=2, keepdims=True)
    saturation = .76 - .28 * chroma
    rgb = saturation * rgb + (1 - saturation) * luma[:, :, None]
    rgb = rgb * [.90, .85, .79] + [.035, .032, .034]
    if image is None:
        y, x = np.indices(rgb.shape[:2])
        grain = np.sin(x * 1.23 + y * .21) * .009 + np.cos(x * .22 - y * .53) * .012
        if finish == 'wood':
            grain += .035 * np.sin(.8 * y + np.sin(.29*x + .18*y))
        elif finish == 'iron':
            grain += np.where((y + x//9) % 17 == 0, .035, 0)
        rgb += grain[:, :, None]
    rgba[:, :, :3] = np.round(np.clip(rgb, 0, 1) * 31) / 31
    pixels = np.rint(np.clip(rgba, 0, 1) * 255).astype('u1')
    # Blender pixels start at the lower left. Set TGA's origin accordingly.
    h, w = pixels.shape[:2]
    return struct.pack('<BBB5xHHHHBB', 0, 0, 2, 0, 0, w, h, 32, 8) + pixels[:, :, [2, 1, 0, 3]].tobytes()


def write_model(row, cache, out):
    source = cache / row["source_file"]
    load_source(source)
    chosen = [bpy.data.objects[name] for name in row['object_names']]
    if not chosen or any(o.type != 'MESH' for o in chosen):
        raise ValueError(f"Invalid source mesh selection for {row['slot_id']}")
    fwd = Vector(row['source_forward']).normalized()
    up = Vector(row['source_up']).normalized()
    if abs(up.dot(fwd)) > .05:
        raise ValueError(f"Nonorthogonal source axes: {row['slot_id']}")
    left = up.cross(fwd).normalized()
    basis = np.array([left, fwd.cross(left), fwd])
    origin = np.array(row['grip_point_source'])
    graph = bpy.context.evaluated_depsgraph_get()
    chunks = defaultdict(list)
    skins = {}
    skin_cache = {}
    original_faces = 0
    used_objects = []
    for obj in chosen:
        evaluated = obj.evaluated_get(graph)
        mesh = evaluated.to_mesh()
        mesh.calc_loop_triangles()
        world = np.array(evaluated.matrix_world)
        orientation = basis @ world[:3, :3]
        normal_basis = np.linalg.inv(orientation).T
        positions = np.asarray([v.co[:] for v in mesh.vertices]) @ orientation.T
        positions += basis @ (world[:3, 3] - origin)
        normals = np.asarray([v.vector[:] for v in mesh.corner_normals]) @ normal_basis.T
        normals /= np.maximum(np.linalg.norm(normals, axis=1, keepdims=True), 1e-12)
        texcoords = mesh.uv_layers.active
        mirrored = np.linalg.det(orientation) < 0
        for tri in mesh.loop_triangles:
            slot = tri.material_index
            mat = obj.material_slots[slot].material if slot < len(obj.material_slots) else None
            mapping = row.get('texture_map', {})
            override = mapping.get(mat.name if mat else '', mapping.get(obj.name, mapping.get('*')))
            finishes = row.get('material_finishes', {})
            finish = finishes.get(mat.name if mat else '', finishes.get(obj.name, finishes.get('*')))
            key = (mat.name if mat else '', override, finish)
            if key not in skin_cache:
                if override and override.startswith('packed:'):
                    image = bpy.data.images[override[len('packed:'):]]
                elif override:
                    image = bpy.data.images.load(str(cache / override), check_existing=True)
                else:
                    image = base_color_image(mat)
                data = graded_skin(mat, image, finish)
                digest = hashlib.sha256(data).hexdigest()[:20]
                skin_cache[key] = 'skins/' + digest + '.tga'
                skins[skin_cache[key]] = data
            skin = skin_cache[key]
            loops = list(tri.loops)
            if mirrored:
                loops.reverse()
            triangle = []
            for loop in loops:
                v = mesh.loops[loop].vertex_index
                uv = texcoords.data[loop].uv[:] if texcoords else (positions[v, 2] * 2, positions[v, 1] * 2)
                triangle.append((*positions[v], *normals[loop], uv[0], 1 - uv[1]))
            chunks[skin].append(triangle)
        original_faces += len(mesh.loop_triangles)
        used_objects.append(obj.name)
        evaluated.to_mesh_clear()
    # Split by material and MD3 surface limits. Duplicate only seam vertices.
    result = []
    shaders = []
    for skin, corners in chunks.items():
        for start in range(0, len(corners), 1365):
            values = np.asarray(corners[start:start+1365], dtype=np.float64).reshape(-1, 8)
            verts, indices = np.unique(values, axis=0, return_inverse=True)
            result.append((verts[:, :3], verts[:, 3:6], verts[:, 6:], indices.reshape(-1, 3)))
            shaders.append(skin)
    if not result or len(result) > 32:
        raise ValueError(f"MD3 surface count {len(result)} for {row['slot_id']}")
    span = np.ptp(np.concatenate([part[0][:, 2] for part in result]))
    scale = row['target_length_m'] / span
    for pos, norm, uv, indices in result:
        pos *= scale
        if not np.isfinite(pos).all() or np.max(np.abs(pos)) >= 15.99:
            raise ValueError(f"MD3 position out of range: {row['slot_id']}")
    model_path = Path("models") / row['class'] / (row['slot_id'] + '.md3')
    (out / model_path).parent.mkdir(parents=True, exist_ok=True)
    (out / 'skins').mkdir(exist_ok=True)
    for name, data in skins.items():
        (out / name).write_bytes(data)
    md3(out / model_path, result, shaders, surface_prefix='weapon')
    return dict(slot_id=row['slot_id'], label=row['label'], **{'class':row['class']},
                model=model_path.as_posix(), source_page=row['source_page'],
                source_file=row['source_file'], source_sha256=hashlib.sha256(source.read_bytes()).hexdigest(),
                source_objects=used_objects, triangles=original_faces, surfaces=len(result),
                length_m=row['target_length_m'], skins=sorted(skins),
                md3_sha256=hashlib.sha256((out / model_path).read_bytes()).hexdigest())


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('source_cache', type=Path)
    parser.add_argument('--selection', type=Path, default=HERE / 'selection.json')
    parser.add_argument('--out', type=Path, default=HERE)
    args = parser.parse_args(sys.argv[sys.argv.index('--')+1:])
    rows = json.loads(args.selection.read_text())['slots']
    weapons = []
    for row in rows:
        print('Converting', row['slot_id'], flush=True)
        weapons.append(write_model(row, args.source_cache.resolve(), args.out.resolve()))
    (args.out / 'manifest.json').write_text(json.dumps({'weapons':weapons}, indent=2)+'\n')
