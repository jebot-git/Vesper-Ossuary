#!/usr/bin/env python3
"""Render a 6-panel (3x2) studio preview sheet directly from the exported MD3s and TGA skins:
  Row 1: PSX Player Arms (Left+Right Open, Hand Close-Up Dorsal/Palmar, Left+Right Gripping Fist)
  Row 2: City Storage Vault Chest Closed (f0), Open 108 deg (f23), and Side-by-Side vs chest_floor_01.

Output:
    prototypes/psx_player_arms/player_arms_sheet.jpg

Run in Blender 5.4:
    TMPDIR="$PWD/build/.tmp" blender -b --factory-startup --python-exit-code 1 \
        -P prototypes/psx_player_arms/render_player_arms_sheet.py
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

PANEL_W = 520
PANEL_H = 420
HEADER_H = 30
SUBLABEL_H = 26
GUTTER = 16
TITLE_H = 54
COLS = 3
ROWS = 2

PANELS = [
    ("01_arms_open", "01. PSX PLAYER ARMS (LEFT & RIGHT - OPEN BIND f0)", "1,152 tris/arm | 19 bone surfaces | rig.json bind pivots"),
    ("02_hand_closeup", "02. RIGHT HAND CLOSE-UP (CUFF, BUCKLE, KNUCKLES, NAILS)", "5-sided fingers + bevel overlap caps | RGB555 Bayer TGA"),
    ("03_arms_grip", "03. PSX PLAYER ARMS (CLOSED GRIP-FIST POSE f15)", "100.6 mm fingertip curl | zero hollow joint cracks"),
    ("04_vault_closed", "04. CITY STORAGE VAULT CHEST (CLOSED f0)", "518 tris | 0.92x0.57x0.56 m | brass skull/cross lock hasp"),
    ("05_vault_open", "05. CITY STORAGE VAULT CHEST (OPEN 108 DEG f23)", "Lid behind rear hinge | unobstructed 4x5 spatial tray"),
    ("06_chest_family", "06. CHEST FAMILY COMPARISON (VAULT vs CHEST_FLOOR_01)", "Unified Saturn/PSX iron bands, oak slats & gothic lid"),
]


def stitch_sheet(tmp_dir: Path) -> None:
    from PIL import Image, ImageDraw, ImageFont

    card_w = PANEL_W
    card_h = HEADER_H + PANEL_H + SUBLABEL_H
    sheet_w = GUTTER + COLS * (card_w + GUTTER)
    sheet_h = TITLE_H + GUTTER + ROWS * (card_h + GUTTER)

    sheet = Image.new("RGB", (sheet_w, sheet_h), (16, 16, 21))
    draw = ImageDraw.Draw(sheet)
    font = ImageFont.load_default_imagefont()

    draw.rectangle([0, 0, sheet_w, TITLE_H], fill=(26, 23, 33))
    draw.line([(0, TITLE_H - 1), (sheet_w, TITLE_H - 1)], fill=(138, 66, 68), width=2)
    draw.text(
        (18, 18),
        "VESPER OSSUARY  |  SATURN / PSX MD3 PLAYER ARMS & CITY STORAGE VAULT CHEST  (FLAT POLYHEDRA | 256x256 RGB555 BAYER TGA)",
        fill=(244, 228, 198),
        font=font,
    )

    for idx, (slug, title, sub) in enumerate(PANELS):
        row = idx // COLS
        col = idx % COLS
        cx = GUTTER + col * (card_w + GUTTER)
        cy = TITLE_H + GUTTER + row * (card_h + GUTTER)

        draw.rectangle([cx, cy, cx + card_w, cy + HEADER_H], fill=(32, 29, 39))
        draw.text((cx + 10, cy + 8), title, fill=(246, 232, 204), font=font)

        with Image.open(tmp_dir / f"{slug}.bmp") as im:
            sheet.paste(im.convert("RGB"), (cx, cy + HEADER_H))

        draw.rectangle([cx, cy + HEADER_H + PANEL_H, cx + card_w, cy + card_h], fill=(23, 22, 29))
        draw.text((cx + 10, cy + HEADER_H + PANEL_H + 6), sub, fill=(202, 196, 186), font=font)
        draw.rectangle([cx, cy, cx + card_w - 1, cy + card_h - 1], outline=(92, 82, 106))

    out_jpg = THIS_DIR / "player_arms_sheet.jpg"
    sheet.save(out_jpg, quality=94, subsampling=0)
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
        scene.render.resolution_x = PANEL_W
        scene.render.resolution_y = PANEL_H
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
            bg.inputs[0].default_value = (0.048, 0.052, 0.068, 1.0)
            bg.inputs[1].default_value = 0.90

        # Ground plane (toggled visible for chest panels, hidden for floating arm close-ups)
        bpy.ops.mesh.primitive_plane_add(size=10.0, location=(0.0, 0.0, -0.001))
        ground = bpy.context.active_object
        ground.name = "StudioGround"
        gmat = bpy.data.materials.new("GroundMat")
        gmat.use_nodes = True
        nt = gmat.node_tree
        bsdf = nt.nodes.get("Principled BSDF")
        tc = nt.nodes.new("ShaderNodeTexCoord")
        chk = nt.nodes.new("ShaderNodeTexChecker")
        chk.inputs["Scale"].default_value = 24.0
        chk.inputs["Color1"].default_value = (0.095, 0.090, 0.105, 1.0)
        chk.inputs["Color2"].default_value = (0.058, 0.058, 0.070, 1.0)
        nt.links.new(tc.outputs["Object"], chk.inputs["Vector"])
        nt.links.new(chk.outputs["Color"], bsdf.inputs["Base Color"])
        bsdf.inputs["Roughness"].default_value = 0.88
        ground.data.materials.append(gmat)

        # Warm infirmary candlelight key + cool moonlight rim + front fill
        for lname, ltype, energy, color, loc, tgt in (
            ("KeyLight", "AREA", 240.0, (1.0, 0.91, 0.78), (2.4, -2.2, 2.8), (0.0, 0.0, 0.5)),
            ("RimLight", "AREA", 160.0, (0.68, 0.84, 1.0), (-2.2, 2.2, 2.4), (0.0, 0.0, 0.5)),
            ("FillLight", "POINT", 85.0, (0.94, 0.95, 1.0), (1.8, 1.5, 1.5), None),
        ):
            ld = bpy.data.lights.new(lname, type=ltype)
            ld.energy = energy
            ld.color = color
            if ltype == "AREA":
                ld.size = 2.0
            lo = bpy.data.objects.new(lname, ld)
            scene.collection.objects.link(lo)
            lo.location = loc
            if tgt is not None:
                lo.rotation_euler = (Vector(tgt) - lo.location).to_track_quat("-Z", "Y").to_euler()

        cam_data = bpy.data.cameras.new("Cam")
        cam_data.lens = 50.0
        cam_obj = bpy.data.objects.new("Cam", cam_data)
        scene.collection.objects.link(cam_obj)
        scene.camera = cam_obj
        return cam_obj

    def _make_psx_mat(name: str, tga_path: Path) -> bpy.types.Material:
        mat = bpy.data.materials.new(name)
        mat.use_nodes = True
        nt = mat.node_tree
        bsdf = nt.nodes.get("Principled BSDF")
        tex = nt.nodes.new("ShaderNodeTexImage")
        tex.image = bpy.data.images.load(str(tga_path), check_existing=True)
        tex.interpolation = "Closest"
        nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
        bsdf.inputs["Roughness"].default_value = 0.78
        if "Specular IOR Level" in bsdf.inputs:
            bsdf.inputs["Specular IOR Level"].default_value = 0.28
        return mat

    def _load_md3_obj(
        md3_path: Path,
        frame_idx: int,
        mat: bpy.types.Material,
        offset: tuple[float, float, float] = (0.0, 0.0, 0.0),
    ) -> tuple[bpy.types.Object, Vector, Vector]:
        doc = read_md3(md3_path, frame=frame_idx)
        all_pts = []
        all_tris = []
        all_uv = []
        v_off = 0
        for surf in doc["surfaces"]:
            pts = surf["points_m"]
            tris = surf["tris"][:, ::-1] + v_off
            uv = surf["uv"]
            all_pts.append(pts)
            all_tris.append(tris)
            all_uv.append(uv)
            v_off += len(pts)
        import numpy as np
        pts_cat = np.concatenate(all_pts, axis=0)
        tris_cat = np.concatenate(all_tris, axis=0)
        uv_cat = np.concatenate(all_uv, axis=0)

        mesh = bpy.data.meshes.new(f"m_{md3_path.stem}_f{frame_idx}")
        mesh.from_pydata(pts_cat.tolist(), [], tris_cat.tolist())
        uv_layer = mesh.uv_layers.new(name="UVMap")
        for poly in mesh.polygons:
            poly.use_smooth = False
            for li in poly.loop_indices:
                vi = mesh.loops[li].vertex_index
                uv_layer.data[li].uv = (float(uv_cat[vi, 0]), 1.0 - float(uv_cat[vi, 1]))
        mesh.materials.append(mat)
        mesh.update()

        obj = bpy.data.objects.new(f"o_{md3_path.stem}_f{frame_idx}", mesh)
        obj.location = Vector(offset)
        bpy.context.scene.collection.objects.link(obj)
        lo = Vector(pts_cat.min(axis=0).tolist()) + obj.location
        hi = Vector(pts_cat.max(axis=0).tolist()) + obj.location
        return obj, lo, hi

    def _clear_objs(objs: list[bpy.types.Object]) -> None:
        for obj in objs:
            md = obj.data
            bpy.data.objects.remove(obj, do_unlink=True)
            bpy.data.meshes.remove(md, do_unlink=True)

    def _aim(cam_obj: bpy.types.Object, target: Vector, dist: float, elev_deg: float, az_deg: float) -> None:
        el, az = math.radians(elev_deg), math.radians(az_deg)
        off = Vector((dist * math.cos(el) * math.cos(az), dist * math.cos(el) * math.sin(az), dist * math.sin(el)))
        cam_obj.location = target + off
        cam_obj.rotation_euler = (target - cam_obj.location).to_track_quat("-Z", "Y").to_euler()

    cam_obj = _setup_scene()
    scene = bpy.context.scene
    ground = bpy.data.objects["StudioGround"]

    arm_l_path = THIS_DIR / "models/player_arm_left.md3"
    arm_r_path = THIS_DIR / "models/player_arm_right.md3"
    arm_mat = _make_psx_mat("ArmMat", THIS_DIR / "skins/player_arms.tga")

    vault_dir = PROTOTYPES_DIR / "psx_city_decor"
    vault_path = vault_dir / "models/city_storage_chest.md3"
    vault_mat = _make_psx_mat("VaultMat", vault_dir / "skins/city_storage_chest.tga")

    props_dir = PROTOTYPES_DIR / "psx_props_armour"
    props_manifest = json.loads((props_dir / "manifest.json").read_text())
    c01_entry = next(e for e in props_manifest["entries"] if e["id"] == "chest_floor_01")
    c01_path = props_dir / c01_entry["model"]
    c01_mat = _make_psx_mat("Chest01Mat", props_dir / c01_entry["skin"])

    tmp_root = Path(os.environ.get("TMPDIR", str(THIS_DIR)))
    tmp_root.mkdir(parents=True, exist_ok=True)

    with tempfile.TemporaryDirectory(prefix="psx_arms_sheet_", dir=tmp_root) as tmp:
        tmp_dir = Path(tmp)

        # --- Panel 1: Both PSX Arms Open (f0) at true anatomical shoulder spacing ---
        ground.hide_render = True
        ol, lo_l, hi_l = _load_md3_obj(arm_l_path, 0, arm_mat, offset=(0.0, 0.0, -1.22))
        or_, lo_r, hi_r = _load_md3_obj(arm_r_path, 0, arm_mat, offset=(0.0, 0.0, -1.22))
        center = Vector((0.18, 0.0, 0.00))
        _aim(cam_obj, center, dist=1.72, elev_deg=24.0, az_deg=-10.0)
        scene.render.filepath = str(tmp_dir / "01_arms_open.bmp")
        bpy.ops.render.render(write_still=True)
        _clear_objs([ol, or_])

        # --- Panel 2: Right PSX Hand Close-Up (f0) showing wrist cuff, brass buckle, knuckles, nails ---
        or_, lo_r, hi_r = _load_md3_obj(arm_r_path, 0, arm_mat, offset=(-0.23, 0.51, -1.05))
        _aim(cam_obj, Vector((0.02, 0.0, 0.0)), dist=0.40, elev_deg=32.0, az_deg=-38.0)
        scene.render.filepath = str(tmp_dir / "02_hand_closeup.bmp")
        bpy.ops.render.render(write_still=True)
        _clear_objs([or_])

        # --- Panel 3: Both PSX Hands Closed Grip-Fist (f15) close-up ---
        ol, _, _ = _load_md3_obj(arm_l_path, 15, arm_mat, offset=(-0.24, -0.30, -1.05))
        or_, _, _ = _load_md3_obj(arm_r_path, 15, arm_mat, offset=(-0.24, +0.30, -1.05))
        _aim(cam_obj, Vector((0.02, 0.0, -0.02)), dist=0.72, elev_deg=22.0, az_deg=-12.0)
        scene.render.filepath = str(tmp_dir / "03_arms_grip.bmp")
        bpy.ops.render.render(write_still=True)
        _clear_objs([ol, or_])

        # --- Panel 4: City Storage Vault Chest Closed (f0) ---
        ground.hide_render = False
        ov, lo_v, hi_v = _load_md3_obj(vault_path, 0, vault_mat)
        _aim(cam_obj, 0.5 * (lo_v + hi_v), dist=1.45, elev_deg=22.0, az_deg=-32.0)
        scene.render.filepath = str(tmp_dir / "04_vault_closed.bmp")
        bpy.ops.render.render(write_still=True)
        _clear_objs([ov])

        # --- Panel 5: City Storage Vault Chest Open 108 deg (f23) ---
        ov, lo_v, hi_v = _load_md3_obj(vault_path, 23, vault_mat)
        _aim(cam_obj, Vector((-0.05, 0.0, 0.36)), dist=1.62, elev_deg=28.0, az_deg=-36.0)
        scene.render.filepath = str(tmp_dir / "05_vault_open.bmp")
        bpy.ops.render.render(write_still=True)
        _clear_objs([ov])

        # --- Panel 6: Side-by-Side Comparison (city_storage_chest left vs chest_floor_01 right) ---
        ov, _, _ = _load_md3_obj(vault_path, 0, vault_mat, offset=(0.0, +0.54, 0.0))
        o1, _, _ = _load_md3_obj(c01_path, 0, c01_mat, offset=(0.0, -0.54, 0.0))
        _aim(cam_obj, Vector((0.0, 0.0, 0.28)), dist=2.35, elev_deg=22.0, az_deg=-24.0)
        scene.render.filepath = str(tmp_dir / "06_chest_family.bmp")
        bpy.ops.render.render(write_still=True)
        _clear_objs([ov, o1])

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
