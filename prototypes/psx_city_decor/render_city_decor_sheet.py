#!/usr/bin/env python3
"""Render a high-resolution 12-panel labeled contact sheet directly from the
exported gothic city-street MD3 binaries and 256x256 RGB555 Bayer TGA skins.

Output:
    prototypes/psx_city_decor/city_decor_sheet.jpg

Run in Blender 5.4:
    TMPDIR="$PWD/build/.tmp" blender -b --factory-startup --python-exit-code 1 \
        -P prototypes/psx_city_decor/render_city_decor_sheet.py
"""
from __future__ import annotations

import json
import math
import os
import subprocess
import sys
import tempfile
from pathlib import Path

THIS_DIR = Path(__file__).resolve().parent
PROTOTYPES_DIR = THIS_DIR.parent
ROSTER_DIR = PROTOTYPES_DIR / "cc0_enemy_roster"
if str(ROSTER_DIR) not in sys.path:
    sys.path.insert(0, str(ROSTER_DIR))

PANEL_SIZE = 420
HEADER_H = 30
SUBLABEL_H = 26
GUTTER = 16
TITLE_H = 54
COLS = 4
ROWS = 3

# Per-prop camera azimuth/elevation overrides so each silhouette & front emblem reads best
CAM_ANGLES: dict[str, tuple[float, float]] = {
    "iron_streetlamp": (-36.0, 14.0),
    "hanging_apothecary_sign": (-58.0, 14.0),  # face the painted guild signboard
    "oxblood_street_banner": (-26.0, 12.0),
    "plague_handcart": (-38.0, 22.0),
    "gothic_stone_fountain": (-32.0, 26.0),
    "street_reliquary_shrine": (-28.0, 16.0),
    "cobbled_stone_bollard": (-24.0, 22.0),
    "rain_barrel_cluster": (-38.0, 24.0),
    "iron_arch_gate": (-22.0, 14.0),
    "chimney_gargoyle_plinth": (-32.0, 16.0),
    "market_canvas_stall": (-30.0, 16.0),
    "iron_drain_grate": (-34.0, 34.0),
}


def stitch_sheet(tmp_dir: Path) -> None:
    """Stitch the 12 rendered panels into prototypes/psx_city_decor/city_decor_sheet.jpg."""
    from PIL import Image, ImageDraw, ImageFont

    manifest = json.loads((THIS_DIR / "manifest.json").read_text())
    entries = manifest["entries"]
    assert len(entries) == 12

    card_w = PANEL_SIZE
    card_h = HEADER_H + PANEL_SIZE + SUBLABEL_H
    sheet_w = GUTTER + COLS * (card_w + GUTTER)
    sheet_h = TITLE_H + GUTTER + ROWS * (card_h + GUTTER)

    sheet = Image.new("RGB", (sheet_w, sheet_h), (16, 16, 21))
    draw = ImageDraw.Draw(sheet)
    font_title = ImageFont.load_default_imagefont()
    font_hdr = font_title
    font_sub = font_title

    draw.rectangle([0, 0, sheet_w, TITLE_H], fill=(26, 23, 33))
    draw.line([(0, TITLE_H - 1), (sheet_w, TITLE_H - 1)], fill=(120, 62, 66), width=2)
    draw.text(
        (18, 16),
        "VESPER OSSUARY  |  12 SEGA SATURN / PSX GOTHIC CITY-STREET MD3 DECORATIONS  (RGB555 BAYER TGA · FLAT POLYHEDRA)",
        fill=(244, 228, 198),
        font=font_title,
    )

    role_colors = {
        "curb": (204, 152, 92),
        "facade": (196, 118, 110),
        "alley": (132, 168, 178),
        "plaza": (140, 192, 166),
        "gate": (182, 154, 208),
    }

    for idx, entry in enumerate(entries):
        row = idx // COLS
        col = idx % COLS
        cx = GUTTER + col * (card_w + GUTTER)
        cy = TITLE_H + GUTTER + row * (card_h + GUTTER)
        role = entry["placement_role"]
        rc = role_colors.get(role, (220, 210, 190))

        draw.rectangle([cx, cy, cx + card_w, cy + HEADER_H], fill=(32, 29, 39))
        draw.text(
            (cx + 9, cy + 7),
            f"{idx + 1:02d}. {entry['id']}",
            fill=(246, 232, 204),
            font=font_hdr,
        )
        badge = f"[{role.upper()}]"
        draw.text((cx + card_w - 76, cy + 7), badge, fill=rc, font=font_hdr)

        img_path = tmp_dir / f"{entry['id']}.bmp"
        with Image.open(img_path) as im:
            sheet.paste(im.convert("RGB"), (cx, cy + HEADER_H))

        draw.rectangle(
            [cx, cy + HEADER_H + PANEL_SIZE, cx + card_w, cy + card_h],
            fill=(23, 22, 29),
        )
        anim_txt = f"{entry['frames']}f@{entry['fps']}fps" if entry["animated"] else "static"
        sub_txt = (
            f"{entry['tris']} tris · {anim_txt} · "
            f"H={entry['height_m']:.2f}m · R={entry['footprint_radius_m']:.2f}m"
        )
        draw.text((cx + 9, cy + HEADER_H + PANEL_SIZE + 6), sub_txt, fill=(202, 196, 186), font=font_sub)
        draw.rectangle([cx, cy, cx + card_w - 1, cy + card_h - 1], outline=(86, 76, 98))

    out_jpg = THIS_DIR / "city_decor_sheet.jpg"
    sheet.save(out_jpg, quality=93, subsampling=0)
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

        world = bpy.data.worlds.new("CityDecorWorld")
        scene.world = world
        world.use_nodes = True
        bg = world.node_tree.nodes.get("Background")
        if bg:
            bg.inputs[0].default_value = (0.042, 0.048, 0.064, 1.0)
            bg.inputs[1].default_value = 0.85

        bpy.ops.mesh.primitive_plane_add(size=10.0, location=(0.0, 0.0, -0.001))
        ground = bpy.context.active_object
        ground.name = "CobbleStudioGround"
        gmat = bpy.data.materials.new("GroundMat")
        gmat.use_nodes = True
        nt = gmat.node_tree
        bsdf = nt.nodes.get("Principled BSDF")
        tex_coord = nt.nodes.new("ShaderNodeTexCoord")
        checker = nt.nodes.new("ShaderNodeTexChecker")
        checker.inputs["Scale"].default_value = 20.0
        checker.inputs["Color1"].default_value = (0.088, 0.086, 0.100, 1.0)
        checker.inputs["Color2"].default_value = (0.056, 0.056, 0.068, 1.0)
        nt.links.new(tex_coord.outputs["Object"], checker.inputs["Vector"])
        nt.links.new(checker.outputs["Color"], bsdf.inputs["Base Color"])
        bsdf.inputs["Roughness"].default_value = 0.88
        ground.data.materials.append(gmat)

        # Warm gas-lamp key light
        key_data = bpy.data.lights.new("KeyLight", type="AREA")
        key_data.energy = 260.0
        key_data.size = 2.2
        key_data.color = (1.0, 0.92, 0.80)
        key_obj = bpy.data.objects.new("KeyLight", key_data)
        scene.collection.objects.link(key_obj)
        key_obj.location = (2.8, -2.5, 3.2)
        key_obj.rotation_euler = (Vector((0, 0, 0.8)) - key_obj.location).to_track_quat("-Z", "Y").to_euler()

        # Cool moonlight rim light for crisp Saturn facet separation
        rim_data = bpy.data.lights.new("RimLight", type="AREA")
        rim_data.energy = 170.0
        rim_data.size = 2.6
        rim_data.color = (0.68, 0.84, 1.0)
        rim_obj = bpy.data.objects.new("RimLight", rim_data)
        scene.collection.objects.link(rim_obj)
        rim_obj.location = (-2.6, 2.4, 2.8)
        rim_obj.rotation_euler = (Vector((0, 0, 0.8)) - rim_obj.location).to_track_quat("-Z", "Y").to_euler()

        # Soft front-fill light
        fill_data = bpy.data.lights.new("FillLight", type="POINT")
        fill_data.energy = 75.0
        fill_data.color = (0.92, 0.94, 1.0)
        fill_obj = bpy.data.objects.new("FillLight", fill_data)
        scene.collection.objects.link(fill_obj)
        fill_obj.location = (2.1, 1.8, 1.6)

        cam_data = bpy.data.cameras.new("PreviewCam")
        cam_data.lens = 48.0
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
        bsdf.inputs["Roughness"].default_value = 0.76
        if "Specular IOR Level" in bsdf.inputs:
            bsdf.inputs["Specular IOR Level"].default_value = 0.30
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

    def _aim_camera(cam_obj: bpy.types.Object, target: Vector, dist: float, elev_deg: float, az_deg: float) -> None:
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

    tmp_root = Path(os.environ.get("TMPDIR", str(THIS_DIR)))
    tmp_root.mkdir(parents=True, exist_ok=True)

    with tempfile.TemporaryDirectory(prefix="city_decor_sheet_", dir=tmp_root) as tmp:
        tmp_dir = Path(tmp)
        for entry in entries:
            prop_id = entry["id"]
            md3_path = THIS_DIR / entry["model"]
            tga_path = THIS_DIR / entry["skin"]
            mat = _make_psx_material(f"mat_{prop_id}", tga_path)

            # Render frame 4 for animated props so gentle sway/billow is visible; frame 0 for static
            f_idx = 4 if entry["animated"] else 0
            obj = _build_md3_frame_object(md3_path, f_idx, mat)

            b = entry["bounds_rest_m"]
            lo = Vector(b["min"])
            hi = Vector(b["max"])
            center = 0.5 * (lo + hi)
            span = hi - lo
            radius = max(span.x, span.y, span.z) * 0.54
            dist = max(radius * 3.15, 0.95)
            az_deg, elev_deg = CAM_ANGLES.get(prop_id, (-34.0, 18.0))
            _aim_camera(cam_obj, center, dist, elev_deg=elev_deg, az_deg=az_deg)

            scene.render.filepath = str(tmp_dir / f"{prop_id}.bmp")
            bpy.ops.render.render(write_still=True)

            mesh_data = obj.data
            bpy.data.objects.remove(obj, do_unlink=True)
            bpy.data.meshes.remove(mesh_data, do_unlink=True)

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
