#!/usr/bin/env python3
"""Render close-up preview sheet `grimoire_parchment_sheet.jpg` directly from the
exported MD3 binaries and 256x256 RGB555 Bayer TGA skins.

Shows:
  Row 1: grimoire.md3 (f0 closed, f11 mid-open fanned pages, f23 wide open, f23 back/spine)
  Row 2: trail_sack.md3 + grimoire.md3 + parchment_map.md3 side-by-side,
         parchment_map.md3 f0 quarter-folded, f16 mid-unfold, f23 full 1:1 square

Run in Blender 5.4:
    TMPDIR="$PWD/build/.tmp" blender -b --factory-startup --python-exit-code 1 \
        -P prototypes/psx_backpack_pickups/render_grimoire_parchment_sheet.py
"""
from __future__ import annotations

import math
import subprocess
import sys
from pathlib import Path

import numpy as np

THIS_DIR = Path(__file__).resolve().parent
PROTOTYPES_DIR = THIS_DIR.parent
ROSTER_DIR = PROTOTYPES_DIR / "cc0_enemy_roster"
if str(ROSTER_DIR) not in sys.path:
    sys.path.insert(0, str(ROSTER_DIR))

PANEL_SIZE = 320
HEADER_H = 26
SUBLABEL_H = 20
GUTTER = 12
TITLE_H = 44

PANELS = [
    ("grim_f0", "GRIMOIRE f0 CLOSED (Front 3/4)"),
    ("grim_f11", "GRIMOIRE f11 OPENING (Fanned Leaves)"),
    ("grim_f23", "GRIMOIRE f23 WIDE OPEN (2-Page Spread)"),
    ("grim_back", "GRIMOIRE f23 BACK & RIBBED SPINE"),
    ("side_by_side", "TRAIL SACK + GRIMOIRE + PARCHMENT (1:1 Scale)"),
    ("map_f0", "PARCHMENT MAP f0 QUARTER-FOLDED (0.15x0.15m)"),
    ("map_f16", "PARCHMENT MAP f16 MID-UNFOLD (Hinge Crease)"),
    ("map_f23", "PARCHMENT MAP f23 UNFOLDED (0.30x0.30m Clean)"),
]


def stitch_sheet(tmp_dir: Path, out_jpg: Path) -> None:
    from PIL import Image, ImageDraw, ImageFont

    cols, rows = 4, 2
    card_w = PANEL_SIZE
    card_h = PANEL_SIZE + SUBLABEL_H
    sheet_w = GUTTER + cols * (card_w + GUTTER)
    sheet_h = TITLE_H + GUTTER + rows * (card_h + GUTTER)

    sheet = Image.new("RGB", (sheet_w, sheet_h), (18, 17, 22))
    draw = ImageDraw.Draw(sheet)
    font = ImageFont.load_default_imagefont()

    draw.rectangle([0, 0, sheet_w, TITLE_H], fill=(28, 24, 34))
    draw.text(
        (16, 15),
        "VESPER OSSUARY - SEGA SATURN / PSX GRIMOIRE.MD3 (24f) & FOLDING 1:1 SQUARE PARCHMENT_MAP.MD3 (24f) + TRAIL_SACK.MD3",
        fill=(242, 224, 190),
        font=font,
    )

    for idx, (pid, label) in enumerate(PANELS):
        r = idx // cols
        c = idx % cols
        x = GUTTER + c * (card_w + GUTTER)
        y = TITLE_H + GUTTER + r * (card_h + GUTTER)
        bmp_path = tmp_dir / f"{pid}.bmp"
        with Image.open(bmp_path) as im:
            sheet.paste(im.convert("RGB"), (x, y))
        draw.rectangle([x, y + PANEL_SIZE, x + card_w, y + card_h], fill=(26, 23, 31))
        draw.text((x + 6, y + PANEL_SIZE + 4), label, fill=(235, 222, 196), font=font)
        draw.rectangle([x, y, x + card_w - 1, y + card_h - 1], outline=(86, 76, 98))

    out_jpg.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(out_jpg, quality=94, subsampling=0)
    print(f"[OK] Saved {out_jpg} ({sheet_w}x{sheet_h})")


def render_in_blender(tmp_dir: Path) -> None:
    import bpy
    from mathutils import Vector
    from md3_writer import read_md3

    def _clear_scene() -> None:
        bpy.ops.object.select_all(action="SELECT")
        bpy.ops.object.delete(use_global=False)
        for m in list(bpy.data.meshes):
            bpy.data.meshes.remove(m)
        for mat in list(bpy.data.materials):
            bpy.data.materials.remove(mat)

    def _setup_studio() -> bpy.types.Object:
        _clear_scene()
        scene = bpy.context.scene
        scene.render.engine = "BLENDER_EEVEE"
        scene.render.resolution_x = PANEL_SIZE
        scene.render.resolution_y = PANEL_SIZE
        scene.render.resolution_percentage = 100
        scene.render.image_settings.file_format = "BMP"
        scene.render.image_settings.color_mode = "RGB"
        scene.render.film_transparent = False
        if hasattr(scene, "eevee") and hasattr(scene.eevee, "taa_render_samples"):
            scene.eevee.taa_render_samples = 16

        world = bpy.data.worlds.new("StudioWorld")
        scene.world = world
        world.use_nodes = True
        bg = world.node_tree.nodes.get("Background")
        if bg:
            bg.inputs[0].default_value = (0.055, 0.050, 0.068, 1.0)
            bg.inputs[1].default_value = 0.85

        # Warm front-right key light (camera looks from -Y toward +Y)
        key_data = bpy.data.lights.new("KeyLight", type="AREA")
        key_data.energy = 85.0
        key_data.size = 1.2
        key_data.color = (1.0, 0.94, 0.84)
        key_obj = bpy.data.objects.new("KeyLight", key_data)
        scene.collection.objects.link(key_obj)
        key_obj.location = (0.9, -1.4, 1.1)
        key_obj.rotation_euler = (Vector((0, 0, 0)) - key_obj.location).to_track_quat("-Z", "Y").to_euler()

        # Cool rim light from back-left for crisp Saturn flat-facet separation
        rim_data = bpy.data.lights.new("RimLight", type="AREA")
        rim_data.energy = 60.0
        rim_data.size = 1.4
        rim_data.color = (0.72, 0.86, 1.0)
        rim_obj = bpy.data.objects.new("RimLight", rim_data)
        scene.collection.objects.link(rim_obj)
        rim_obj.location = (-1.1, 1.2, 0.9)
        rim_obj.rotation_euler = (Vector((0, 0, 0)) - rim_obj.location).to_track_quat("-Z", "Y").to_euler()

        # Soft front fill
        fill_data = bpy.data.lights.new("FillLight", type="POINT")
        fill_data.energy = 24.0
        fill_data.color = (0.95, 0.93, 0.90)
        fill_obj = bpy.data.objects.new("FillLight", fill_data)
        scene.collection.objects.link(fill_obj)
        fill_obj.location = (-0.7, -1.2, 0.3)

        cam_data = bpy.data.cameras.new("PreviewCam")
        cam_data.lens = 50.0
        cam_data.clip_start = 0.01
        cam_obj = bpy.data.objects.new("PreviewCam", cam_data)
        scene.collection.objects.link(cam_obj)
        scene.camera = cam_obj
        return cam_obj

    def _load_md3_object(
        md3_path: Path,
        frame: int,
        name: str,
        mode: str = "native",
        offset: tuple[float, float, float] = (0.0, 0.0, 0.0),
    ) -> bpy.types.Object:
        """Load an MD3 frame into Blender with exact native->Blender axis conversion.

        mode == 'native': MD3 authored with NATIVE_TO_MD3 (grimoire, parchment_map).
          native (nx, ny, nz) = (-my, +mz, -mx)
          Blender (bx, by, bz) = (nx, -nz, ny) = (-my, +mx, +mz)
        mode == 'sack': trail_sack (controls_scene applies Y-rot pi after md3.cpp).
          native pack (nx, ny, nz) = (+my, +mz, +mx)
          Blender (bx, by, bz) = (+my, -mx, +mz)
        """
        doc = read_md3(md3_path, frame=frame)
        surf = doc["surfaces"][0]
        pts_md3 = np.asarray(surf["points_m"], dtype=np.float64)
        tris = np.asarray(surf["tris"], dtype=np.int32)[:, ::-1]
        uvs = np.asarray(surf["uv"], dtype=np.float32)
        shader_rel = surf["shaders"][0] if "shaders" in surf else surf["shader"]

        if mode == "native":
            pts_bl = np.stack([-pts_md3[:, 1], pts_md3[:, 0], pts_md3[:, 2]], axis=1)
        else:
            pts_bl = np.stack([pts_md3[:, 1], -pts_md3[:, 0], pts_md3[:, 2]], axis=1)
        pts_bl = pts_bl + np.array(offset, dtype=np.float64)

        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata([tuple(p) for p in pts_bl], [], [tuple(t) for t in tris])
        uv_layer = mesh.uv_layers.new(name="UVMap")
        for poly in mesh.polygons:
            for li in poly.loop_indices:
                vi = mesh.loops[li].vertex_index
                # MD3 top-down v -> Blender bottom-up (1 - v)
                uv_layer.data[li].uv = (float(uvs[vi, 0]), 1.0 - float(uvs[vi, 1]))
        mesh.update()

        mat = bpy.data.materials.new(name + "_mat")
        mat.use_nodes = True
        nt = mat.node_tree
        bsdf = nt.nodes.get("Principled BSDF")
        bsdf.inputs["Roughness"].default_value = 0.78
        if "Specular IOR Level" in bsdf.inputs:
            bsdf.inputs["Specular IOR Level"].default_value = 0.25
        tex_node = nt.nodes.new("ShaderNodeTexImage")
        tex_node.interpolation = "Closest"  # Crisp nearest-neighbor Saturn/PSX texels!
        img_path = THIS_DIR / shader_rel
        img = bpy.data.images.load(str(img_path), check_existing=True)
        tex_node.image = img
        nt.links.new(tex_node.outputs["Color"], bsdf.inputs["Base Color"])
        mesh.materials.append(mat)

        obj = bpy.data.objects.new(name, mesh)
        bpy.context.scene.collection.objects.link(obj)
        return obj

    def _aim_and_render(cam: bpy.types.Object, eye: tuple[float, float, float], target: tuple[float, float, float], out_name: str) -> None:
        cam.location = Vector(eye)
        cam.rotation_euler = (Vector(target) - Vector(eye)).to_track_quat("-Z", "Y").to_euler()
        bpy.context.scene.render.filepath = str(tmp_dir / f"{out_name}.bmp")
        bpy.ops.render.render(write_still=True)

    grim_md3 = THIS_DIR / "models" / "grimoire.md3"
    map_md3 = THIS_DIR / "models" / "parchment_map.md3"
    sack_md3 = THIS_DIR / "models" / "trail_sack.md3"

    # 1. Grimoire f0 closed (front 3/4)
    cam = _setup_studio()
    _load_md3_object(grim_md3, 0, "grim_f0", mode="native")
    _aim_and_render(cam, (0.14, -0.32, 0.08), (0.0, 0.0, 0.0), "grim_f0")

    # 2. Grimoire f11 mid-open (fanned pages!)
    cam = _setup_studio()
    _load_md3_object(grim_md3, 11, "grim_f11", mode="native")
    _aim_and_render(cam, (0.16, -0.40, 0.16), (0.0, 0.0, 0.0), "grim_f11")

    # 3. Grimoire f23 wide open (front readable 2-page spread)
    cam = _setup_studio()
    _load_md3_object(grim_md3, 23, "grim_f23", mode="native")
    _aim_and_render(cam, (0.04, -0.46, 0.07), (0.0, 0.0, 0.0), "grim_f23")

    # 4. Grimoire f23 back/spine 3/4
    cam = _setup_studio()
    _load_md3_object(grim_md3, 23, "grim_back", mode="native")
    _aim_and_render(cam, (-0.18, 0.42, 0.12), (0.0, 0.0, 0.0), "grim_back")

    # 5. Side-by-side: trail_sack (f12) + parchment_map (f23 mounted on collar) + grimoire (f0 docked below & f23 beside!)
    cam = _setup_studio()
    _load_md3_object(sack_md3, 12, "sack", mode="sack", offset=(-0.10, 0.0, 0.0))
    _load_md3_object(map_md3, 23, "map_mounted", mode="native", offset=(-0.10, -0.012, 0.193))
    _load_md3_object(grim_md3, 0, "grim_docked", mode="native", offset=(-0.10, -0.040, -0.330))
    _load_md3_object(grim_md3, 23, "grim_beside", mode="native", offset=(0.24, -0.02, -0.08))
    _aim_and_render(cam, (0.28, -1.35, 0.18), (0.05, 0.0, 0.04), "side_by_side")

    # 6. Parchment map f0 quarter-folded (3/4 view showing 4 crisp stacked layers!)
    cam = _setup_studio()
    _load_md3_object(map_md3, 0, "map_f0", mode="native")
    _aim_and_render(cam, (0.14, -0.30, 0.14), (0.0, 0.0, 0.075), "map_f0")

    # 7. Parchment map f16 mid-unfold (dramatic 3D fold crease!)
    cam = _setup_studio()
    _load_md3_object(map_md3, 16, "map_f16", mode="native")
    _aim_and_render(cam, (0.26, -0.46, 0.24), (0.0, -0.03, 0.12), "map_f16")

    # 8. Parchment map f23 full unfolded 1:1 square
    cam = _setup_studio()
    _load_md3_object(map_md3, 23, "map_f23", mode="native")
    _aim_and_render(cam, (0.04, -0.56, 0.17), (0.0, 0.0, 0.15), "map_f23")


def main() -> None:
    tmp_dir = THIS_DIR.parents[1] / "build" / ".tmp" / "grimoire_sheet"
    tmp_dir.mkdir(parents=True, exist_ok=True)
    out_jpg = THIS_DIR / "grimoire_parchment_sheet.jpg"

    if "--stitch-only" in sys.argv:
        stitch_sheet(tmp_dir, out_jpg)
        return

    render_in_blender(tmp_dir)
    subprocess.run(
        ["python3", str(Path(__file__).resolve()), "--stitch-only"],
        check=True,
    )


if __name__ == "__main__":
    main()
