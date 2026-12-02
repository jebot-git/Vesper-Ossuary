#!/usr/bin/env python3
"""Headless Blender 5.2.1 PSX/Saturn contact-sheet renderer & armature import verifier.

Usage:
  /home/blux/blender-5.2.1-linux-x64/blender --background \
    --python prototypes/enemy_rosters/shared/blender_psx_pass.py -- \
    <models_dir> <out_png>
"""

from __future__ import annotations

import json
import math
import sys
from pathlib import Path

import bpy
from mathutils import Vector


def parse_args() -> tuple[Path, Path]:
    if "--" not in sys.argv:
        raise SystemExit("Usage: blender --background --python blender_psx_pass.py -- <models_dir> <out_png>")
    rest = sys.argv[sys.argv.index("--") + 1 :]
    if len(rest) < 2:
        raise SystemExit("Expected <models_dir> <out_png> after --")
    return Path(rest[0]).resolve(), Path(rest[1]).resolve()


def setup_scene(out_png: Path, width: int = 1280, height: int = 512) -> None:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene

    # Configure EEVEE (Blender 5.x uses BLENDER_EEVEE)
    for eng in ("BLENDER_EEVEE", "BLENDER_EEVEE_NEXT", "CYCLES"):
        try:
            scene.render.engine = eng
            break
        except Exception:
            continue

    scene.render.resolution_x = width
    scene.render.resolution_y = height
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.filepath = str(out_png)

    scene.view_settings.view_transform = "Standard"
    scene.view_settings.exposure = -0.15
    scene.view_settings.gamma = 1.0

    # Dim infirmary ambient world
    world = bpy.data.worlds.new("VesperPSXWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg is not None:
        bg.inputs["Color"].default_value = (0.025, 0.036, 0.042, 1.0)
        bg.inputs["Strength"].default_value = 0.55


def add_light(name: str, ltype: str, loc: tuple[float, float, float], rot_deg: tuple[float, float, float], color: tuple[float, float, float], energy: float, size: float = 1.5) -> None:
    data = bpy.data.lights.new(name, type=ltype)
    data.color = color
    data.energy = energy
    if ltype == "AREA":
        data.size = size
    obj = bpy.data.objects.new(name, data)
    obj.location = loc
    obj.rotation_euler = tuple(math.radians(a) for a in rot_deg)
    bpy.context.scene.collection.objects.link(obj)


def add_floor(span_x: float) -> None:
    bpy.ops.mesh.primitive_plane_add(size=1.0, location=(0.0, 0.0, 0.0))
    floor = bpy.context.active_object
    floor.name = "InfirmaryPlinth"
    floor.scale = (max(8.0, span_x + 4.0), 6.0, 1.0)
    mat = bpy.data.materials.new("PlinthMat")
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf is not None:
        bsdf.inputs["Base Color"].default_value = (0.07, 0.075, 0.08, 1.0)
        bsdf.inputs["Roughness"].default_value = 0.92
    floor.data.materials.append(mat)


def import_and_stage(glb_files: list[Path]) -> list[dict]:
    count = len(glb_files)
    spacing = 1.95
    start_x = -0.5 * (count - 1) * spacing
    report = []

    for idx, glb_path in enumerate(glb_files):
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=str(glb_path))
        new_objs = [o for o in bpy.data.objects if o not in before]

        armatures = [o for o in new_objs if o.type == "ARMATURE"]
        meshes = [o for o in new_objs if o.type == "MESH"]
        roots = [o for o in new_objs if o.parent is None]

        # Enforce NEAREST texture interpolation in Blender material nodes for crisp PSX look
        for m in meshes:
            for mat in m.data.materials:
                if mat and mat.use_nodes:
                    for node in mat.node_tree.nodes:
                        if node.type == "TEX_IMAGE":
                            node.interpolation = "Closest"

        # Stage along X with slight 3/4 turn toward camera
        x_pos = start_x + idx * spacing
        for r in roots:
            r.location.x += x_pos
            r.rotation_euler.z += math.radians(14.0)

        bone_count = len(armatures[0].data.bones) if armatures else 0
        tri_count = sum(len(m.data.polygons) for m in meshes)
        report.append({
            "file": glb_path.name,
            "armatures": len(armatures),
            "bones": bone_count,
            "meshes": len(meshes),
            "polygons": tri_count,
            "ok": len(armatures) >= 1 and len(meshes) >= 1 and bone_count >= 10,
        })
    return report


def setup_camera(count: int, width: int = 1280, height: int = 512) -> None:
    span_x = max(2.8, count * 2.15 + 0.6)
    aspect = width / float(height)
    # Guarantee at least 2.85 m vertical framing so tall 2.3 m bosses + crowns never crop
    ortho_scale = max(span_x * 1.06, 2.85 * aspect)
    cam_data = bpy.data.cameras.new("ContactCam")
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = ortho_scale
    cam_data.clip_start = 0.1
    cam_data.clip_end = 100.0
    cam = bpy.data.objects.new("ContactCam", cam_data)
    # glTF +Z forward imports into Blender as -Y forward (Z up)
    cam.location = (0.0, -7.8, 1.38)
    direction = Vector((0.0, 0.0, 1.15)) - cam.location
    cam.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    bpy.context.scene.collection.objects.link(cam)
    bpy.context.scene.camera = cam


def main() -> int:
    models_dir, out_png = parse_args()
    glb_files = sorted(models_dir.glob("*.glb"))
    if not glb_files:
        print(json.dumps({"ok": False, "error": f"No .glb files in {models_dir}"}))
        return 1

    out_png.parent.mkdir(parents=True, exist_ok=True)
    setup_scene(out_png)
    report = import_and_stage(glb_files)
    span_x = max(2.8, len(glb_files) * 2.15)
    add_floor(span_x)

    # Candlelit warm key + cool infirmary teal rim + subtle front fill
    add_light("CandleKey", "AREA", (span_x * 0.45, -4.4, 3.4), (58, 0, 28), (1.0, 0.68, 0.38), 620.0, size=2.4)
    add_light("TealRim", "AREA", (-span_x * 0.55, 3.2, 3.0), (118, 0, -30), (0.36, 0.78, 0.84), 680.0, size=2.8)
    add_light("FrontFill", "AREA", (0.0, -5.2, 1.8), (78, 0, 0), (0.78, 0.82, 0.88), 120.0, size=4.0)

    setup_camera(len(glb_files))
    bpy.ops.render.render(write_still=True)

    all_ok = all(r["ok"] for r in report) and out_png.exists()
    print(json.dumps({"ok": all_ok, "out_png": str(out_png), "models": report}, indent=2))
    return 0 if all_ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
