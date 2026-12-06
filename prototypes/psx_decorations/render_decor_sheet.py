#!/usr/bin/env python3
"""Render contact sheet prototypes/psx_decorations/decor_sheet.jpg directly from
the exported MD3 binaries and 256x256 RGB555 Bayer TGA skins at frames:
  - f0  (intact)
  - f7  (mid-shatter)
  - f19 (settled rubble)

Run in Blender 5.4:
    blender -b --factory-startup --python-exit-code 1 -P prototypes/psx_decorations/render_decor_sheet.py
"""
from __future__ import annotations

import json
import math
import subprocess
import sys
import tempfile
from pathlib import Path

THIS_DIR = Path(__file__).resolve().parent
PROTOTYPES_DIR = THIS_DIR.parent
ROSTER_DIR = PROTOTYPES_DIR / "cc0_enemy_roster"
if str(ROSTER_DIR) not in sys.path:
    sys.path.insert(0, str(ROSTER_DIR))

PANEL_SIZE = 240
HEADER_H = 26
SUBLABEL_H = 18
GUTTER = 14
TITLE_H = 44
FRAMES_TO_SHOW = (
    (0, "f0 INTACT"),
    (7, "f7 SHATTER"),
    (19, "f19 RUBBLE"),
)


def stitch_sheet(tmp_dir: Path) -> None:
    """Stitch the 48 rendered PNGs into prototypes/psx_decorations/decor_sheet.jpg using system PIL."""
    from PIL import Image, ImageDraw, ImageFont

    manifest = json.loads((THIS_DIR / "manifest.json").read_text())
    entries = manifest["entries"]
    assert len(entries) == 16

    card_w = PANEL_SIZE * 3
    card_h = HEADER_H + PANEL_SIZE + SUBLABEL_H
    sheet_w = GUTTER + card_w + GUTTER + card_w + GUTTER
    sheet_h = TITLE_H + 8 * (card_h + GUTTER) + GUTTER

    sheet = Image.new("RGB", (sheet_w, sheet_h), (18, 17, 22))
    draw = ImageDraw.Draw(sheet)
    font = ImageFont.load_default_imagefont()

    draw.rectangle([0, 0, sheet_w, TITLE_H], fill=(28, 24, 34))
    draw.text(
        (16, 15),
        "VESPER OSSUARY - 16 DESTRUCTIBLE SEGA SATURN / PSX FLOOR DECORATION MD3s  (f0 INTACT | f7 MID-SHATTER | f19 RUBBLE <30% H)",
        fill=(242, 224, 190),
        font=font,
    )

    for idx, entry in enumerate(entries):
        row = idx // 2
        col = idx % 2
        cx = GUTTER + col * (card_w + GUTTER)
        cy = TITLE_H + GUTTER + row * (card_h + GUTTER)
        intact_h = float(entry["height_m"])

        draw.rectangle([cx, cy, cx + card_w, cy + HEADER_H], fill=(36, 31, 42))
        hdr_txt = (
            f"F{entry['floor']} {entry['id']}  |  {entry['name']}  |  "
            f"{entry['tris']} tris  |  {intact_h:.2f}m -> {entry['rubble_height_m']:.2f}m "
            f"({entry['rubble_height_ratio']*100:.0f}%)"
        )
        draw.text((cx + 8, cy + 7), hdr_txt, fill=(244, 224, 184), font=font)

        for pi, (f_idx, flabel) in enumerate(FRAMES_TO_SHOW):
            png_path = tmp_dir / f"{entry['id']}_f{f_idx}.bmp"
            with Image.open(png_path) as im:
                sheet.paste(im.convert("RGB"), (cx + pi * PANEL_SIZE, cy + HEADER_H))

            draw.rectangle(
                [cx + pi * PANEL_SIZE, cy + HEADER_H + PANEL_SIZE, cx + (pi + 1) * PANEL_SIZE, cy + card_h],
                fill=(24, 22, 29),
            )
            draw.text(
                (cx + pi * PANEL_SIZE + 8, cy + HEADER_H + PANEL_SIZE + 3),
                flabel,
                fill=(196, 188, 174),
                font=font,
            )
            draw.rectangle(
                [cx + pi * PANEL_SIZE, cy + HEADER_H, cx + (pi + 1) * PANEL_SIZE - 1, cy + card_h - 1],
                outline=(58, 52, 66),
            )

        draw.rectangle([cx, cy, cx + card_w - 1, cy + card_h - 1], outline=(94, 82, 102))

    out_jpg = THIS_DIR / "decor_sheet.jpg"
    sheet.save(out_jpg, quality=92, subsampling=0)
    print(f"Saved {out_jpg} ({sheet_w}x{sheet_h})")


def render_panels_in_blender() -> None:
    import bpy
    from mathutils import Vector
    from md3_writer import read_md3

    def _setup_scene() -> bpy.types.Object:
        bpy.ops.object.select_all(action="SELECT")
        bpy.ops.object.delete(use_global=False)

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

        world = bpy.data.worlds.new("DecorWorld")
        scene.world = world
        world.use_nodes = True
        bg = world.node_tree.nodes.get("Background")
        if bg:
            bg.inputs[0].default_value = (0.048, 0.045, 0.060, 1.0)
            bg.inputs[1].default_value = 0.72

        bpy.ops.mesh.primitive_plane_add(size=8.0, location=(0.0, 0.0, -0.001))
        ground = bpy.context.active_object
        ground.name = "StudioGround"
        gmat = bpy.data.materials.new("GroundMat")
        gmat.use_nodes = True
        nt = gmat.node_tree
        bsdf = nt.nodes.get("Principled BSDF")
        tex_coord = nt.nodes.new("ShaderNodeTexCoord")
        checker = nt.nodes.new("ShaderNodeTexChecker")
        checker.inputs["Scale"].default_value = 16.0
        checker.inputs["Color1"].default_value = (0.085, 0.080, 0.095, 1.0)
        checker.inputs["Color2"].default_value = (0.052, 0.050, 0.060, 1.0)
        nt.links.new(tex_coord.outputs["Object"], checker.inputs["Vector"])
        nt.links.new(checker.outputs["Color"], bsdf.inputs["Base Color"])
        bsdf.inputs["Roughness"].default_value = 0.92
        ground.data.materials.append(gmat)

        # Warm key light
        key_data = bpy.data.lights.new("KeyLight", type="AREA")
        key_data.energy = 140.0
        key_data.size = 1.6
        key_data.color = (1.0, 0.93, 0.82)
        key_obj = bpy.data.objects.new("KeyLight", key_data)
        scene.collection.objects.link(key_obj)
        key_obj.location = (2.1, -1.8, 2.5)
        key_obj.rotation_euler = (Vector((0, 0, 0.5)) - key_obj.location).to_track_quat("-Z", "Y").to_euler()

        # Cool rim light for crisp Saturn flat-facet separation
        rim_data = bpy.data.lights.new("RimLight", type="AREA")
        rim_data.energy = 90.0
        rim_data.size = 2.0
        rim_data.color = (0.70, 0.85, 1.0)
        rim_obj = bpy.data.objects.new("RimLight", rim_data)
        scene.collection.objects.link(rim_obj)
        rim_obj.location = (-1.9, 1.8, 2.1)
        rim_obj.rotation_euler = (Vector((0, 0, 0.5)) - rim_obj.location).to_track_quat("-Z", "Y").to_euler()

        # Front fill
        fill_data = bpy.data.lights.new("FillLight", type="POINT")
        fill_data.energy = 38.0
        fill_data.color = (0.90, 0.92, 0.98)
        fill_obj = bpy.data.objects.new("FillLight", fill_data)
        scene.collection.objects.link(fill_obj)
        fill_obj.location = (1.6, 1.4, 1.1)

        cam_data = bpy.data.cameras.new("PreviewCam")
        cam_data.lens = 45.0
        cam_obj = bpy.data.objects.new("PreviewCam", cam_data)
        scene.collection.objects.link(cam_obj)
        scene.camera = cam_obj
        return cam_obj

    def _make_psx_material(name: str, tga_path: Path) -> bpy.types.Material:
        mat = bpy.data.materials.new(name)
        mat.use_nodes = True
        nt = mat.node_tree
        bsdf = nt.nodes.get("Principled BSDF")
        tex = nt.nodes.new("ShaderNodeTexImage")
        img = bpy.data.images.load(str(tga_path), check_existing=True)
        tex.image = img
        tex.interpolation = "Closest"
        nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
        bsdf.inputs["Roughness"].default_value = 0.78
        if "Specular IOR Level" in bsdf.inputs:
            bsdf.inputs["Specular IOR Level"].default_value = 0.28
        return mat

    def _build_md3_frame_object(md3_path: Path, frame_idx: int, mat: bpy.types.Material) -> bpy.types.Object:
        doc = read_md3(md3_path, frame=frame_idx)
        surf = doc["surfaces"][0]
        pts = surf["points_m"]
        tris = surf["tris"][:, ::-1]
        uv = surf["uv"]

        mesh = bpy.data.meshes.new(f"md3_{md3_path.stem}_f{frame_idx}")
        mesh.from_pydata(pts.tolist(), [], tris.tolist())
        uv_layer = mesh.uv_layers.new(name="UVMap")
        for poly in mesh.polygons:
            poly.use_smooth = False
            for li in poly.loop_indices:
                vi = mesh.loops[li].vertex_index
                uv_layer.data[li].uv = (float(uv[vi, 0]), 1.0 - float(uv[vi, 1]))
        mesh.materials.append(mat)
        mesh.update()

        obj = bpy.data.objects.new(f"obj_{md3_path.stem}_f{frame_idx}", mesh)
        bpy.context.scene.collection.objects.link(obj)
        return obj

    def _aim_camera(cam_obj: bpy.types.Object, target: Vector, dist: float, elev_deg: float, az_deg: float = -34.0) -> None:
        el = math.radians(elev_deg)
        az = math.radians(az_deg)
        offset = Vector((
            dist * math.cos(el) * math.cos(az),
            dist * math.cos(el) * math.sin(az),
            dist * math.sin(el),
        ))
        cam_obj.location = target + offset
        cam_obj.rotation_euler = (target - cam_obj.location).to_track_quat("-Z", "Y").to_euler()

    manifest = json.loads((THIS_DIR / "manifest.json").read_text())
    entries = manifest["entries"]
    cam_obj = _setup_scene()
    scene = bpy.context.scene

    with tempfile.TemporaryDirectory(prefix=".tmp_sheet_", dir=THIS_DIR) as tmp:
        tmp_dir = Path(tmp)
        for entry in entries:
            md3_path = THIS_DIR / entry["model"]
            tga_path = THIS_DIR / entry["skin"]
            mat = _make_psx_material(f"mat_{entry['id']}", tga_path)

            b_all = entry["bounds_all_m"]
            b_rest = entry["bounds_rest_m"]
            intact_h = float(entry["height_m"])
            xy_span = max(
                float(b_all["max"][0]) - float(b_all["min"][0]),
                float(b_all["max"][1]) - float(b_all["min"][1]),
                float(b_rest["size"][0]),
                float(b_rest["size"][1]),
            )
            radius = max(intact_h * 0.58, xy_span * 0.48, 0.48)
            dist = radius * 3.10
            target = Vector((0.0, 0.0, intact_h * 0.40))

            for f_idx, _ in FRAMES_TO_SHOW:
                obj = _build_md3_frame_object(md3_path, f_idx, mat)
                elev = 21.0 if f_idx == 0 else (26.0 if f_idx == 7 else 30.0)
                _aim_camera(cam_obj, target, dist, elev_deg=elev, az_deg=-34.0)
                scene.render.filepath = str(tmp_dir / f"{entry['id']}_f{f_idx}.bmp")
                bpy.ops.render.render(write_still=True)

                mesh_data = obj.data
                bpy.data.objects.remove(obj, do_unlink=True)
                bpy.data.meshes.remove(mesh_data, do_unlink=True)

        # Call system python3 with PIL to stitch & annotate decor_sheet.jpg
        import os
        clean_env = {
            k: v for k, v in os.environ.items()
            if not k.startswith("PYTHON") and k != "LD_LIBRARY_PATH"
        }
        subprocess.run(
            ["/usr/bin/python3", str(Path(__file__).resolve()), "--stitch-only", str(tmp_dir)],
            env=clean_env,
            check=True,
        )


if __name__ == "__main__":
    if len(sys.argv) >= 3 and sys.argv[1] == "--stitch-only":
        stitch_sheet(Path(sys.argv[2]))
    else:
        render_panels_in_blender()
