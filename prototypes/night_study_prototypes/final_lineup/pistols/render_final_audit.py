#!/usr/bin/env python3
"""Render breech-poses.jpg (frames 1, 16, 40) and final_lineup_pistols_audit.png (4-view audit)
for all 6 final_lineup animated pistols (4->5->6->8->10->12).

Step 1 (Blender):
  blender -b --factory-startup --python-exit-code 1 -P prototypes/night_study_prototypes/final_lineup/pistols/render_final_audit.py -- --render
Step 2 (Pillow):
  uv run --with pillow python prototypes/night_study_prototypes/final_lineup/pistols/render_final_audit.py --compose
"""

from __future__ import annotations

import json
import math
import shutil
import struct
import sys
from pathlib import Path

PISTOLS_DIR = Path(__file__).resolve().parent
FRAMES_DIR = PISTOLS_DIR / "_audit_frames"

PISTOLS = [
    ("breathmark_pistol", "Breathmark Pistol", "Study 01 · Ninth Caisson", 4, 0.0145, 90),
    ("azimuth_palm", "Azimuth Palm", "Study 02 · Meridian of Needles", 5, 0.0140, 72),
    ("grafting_knuckle", "Grafting Knuckle", "Study 03 · Orchard of Second Mouth", 6, 0.0160, 60),
    ("soot_cup", "Soot Cup", "Study 04 · The Glaze Debt", 8, 0.0185, 45),
    ("napbreaker", "Napbreaker", "Study 05 · The Velvet Sleep", 10, 0.0210, 36),
    ("offset_palm", "Offset Palm", "Study 06 · The Carbon Parish", 12, 0.0225, 30),
]


def measure_glb_triangles(glb_path: Path) -> int:
    data = glb_path.read_bytes()
    chunk_len, _ = struct.unpack_from("<I4s", data, 12)
    gltf = json.loads(data[20 : 20 + chunk_len].decode("utf-8"))
    tris = 0
    for mesh in gltf.get("meshes", []):
        for prim in mesh.get("primitives", []):
            idx = prim.get("indices")
            if idx is not None:
                tris += gltf["accessors"][idx]["count"] // 3
            else:
                tris += gltf["accessors"][prim["attributes"]["POSITION"]]["count"] // 3
    return tris


def setup_scene(bpy):
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = 520
    scene.render.resolution_y = 390
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.view_settings.view_transform = "AgX"
    scene.view_settings.look = "None"
    scene.view_settings.exposure = 0.22

    world = bpy.data.worlds.new("FinalLineupWorld")
    scene.world = world
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs[0].default_value = (0.036, 0.042, 0.046, 1.0)
        bg.inputs[1].default_value = 0.72

    def add_light(name, loc, rot_deg, energy, color, size=0.6):
        ldata = bpy.data.lights.new(name, type="AREA")
        ldata.energy = energy
        ldata.color = color
        ldata.size = size
        lobj = bpy.data.objects.new(name, ldata)
        scene.collection.objects.link(lobj)
        lobj.location = loc
        lobj.rotation_euler = tuple(math.radians(a) for a in rot_deg)

    add_light("KeyWarm", (0.85, -0.55, 0.72), (52, 0, 56), 46.0, (1.0, 0.85, 0.65), 0.7)
    add_light("FillCool", (-0.95, 0.55, 0.42), (65, 0, -125), 28.0, (0.64, 0.88, 0.94), 0.85)
    add_light("RimBack", (0.1, 1.0, 0.65), (60, 0, 175), 32.0, (0.95, 0.88, 0.78), 0.55)
    add_light("RearFill", (-0.28, -1.1, 0.25), (82, 0, -18), 28.0, (0.95, 0.88, 0.76), 0.55)


def world_bounds(meshes, bpy, Vector):
    deps = bpy.context.evaluated_depsgraph_get()
    lo = Vector((1e9, 1e9, 1e9))
    hi = Vector((-1e9, -1e9, -1e9))
    for obj in meshes:
        ev = obj.evaluated_get(deps)
        me = ev.to_mesh()
        mat = ev.matrix_world
        for v in me.vertices:
            p = mat @ v.co
            for i in range(3):
                lo[i] = min(lo[i], p[i])
                hi[i] = max(hi[i], p[i])
        ev.to_mesh_clear()
    return lo, hi


def find_cylinder_center(scene, bpy, Vector, fallback):
    deps = bpy.context.evaluated_depsgraph_get()
    for name in ("RevolverCylinder", "CylinderRotor", "CylinderPivot"):
        obj = scene.objects.get(name)
        if obj is not None:
            ev = obj.evaluated_get(deps)
            if obj.type == "MESH" and ev.bound_box:
                pts = [ev.matrix_world @ Vector(c) for c in ev.bound_box]
                return sum(pts, Vector((0, 0, 0))) / len(pts)
            return ev.matrix_world.translation.copy()
    return fallback


def render_all():
    import bpy
    from mathutils import Vector

    FRAMES_DIR.mkdir(parents=True, exist_ok=True)
    aspect = 520.0 / 390.0

    for slug, _, _, _, _, _ in PISTOLS:
        glb = PISTOLS_DIR / f"{slug}.glb"
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.gltf(filepath=str(glb))
        setup_scene(bpy)

        scene = bpy.context.scene
        meshes = [o for o in scene.objects if o.type == "MESH"]

        # Activate breech_open NLA track on all animated objects if muted
        for obj in scene.objects:
            ad = obj.animation_data
            if ad and ad.nla_tracks:
                for tr in ad.nla_tracks:
                    tr.mute = ("breech_open" not in tr.name.lower()) if len(ad.nla_tracks) > 1 else False

        cam_data = bpy.data.cameras.new("AuditCam")
        cam_data.type = "ORTHO"
        cam_data.clip_start = 0.001
        cam_data.clip_end = 20.0
        cam_obj = bpy.data.objects.new("AuditCam", cam_data)
        scene.collection.objects.link(cam_obj)
        scene.camera = cam_obj

        def shoot(out_file: Path, target, direction, ortho_scale: float):
            d = direction.normalized()
            cam_obj.location = target + d * 1.4
            cam_obj.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler()
            cam_data.ortho_scale = ortho_scale
            scene.render.filepath = str(out_file)
            bpy.ops.render.render(write_still=True)

        # Frame 1 (Closed rest)
        scene.frame_set(1)
        bpy.context.view_layer.update()
        lo1, hi1 = world_bounds(meshes, bpy, Vector)
        c1 = (lo1 + hi1) * 0.5
        s1 = hi1 - lo1
        side_scale = max(s1.y, s1.z * aspect) * 1.18
        rear_scale = max(s1.x, s1.z * aspect) * 1.32
        pose_scale = max(math.hypot(s1.x, s1.y) * 0.96, s1.z * aspect) * 1.24

        # Audit views (1: Side Profile, 2: Rear Sightline)
        shoot(FRAMES_DIR / f"{slug}_01_side.png", c1, Vector((1.0, -0.02, 0.02)), side_scale)
        shoot(FRAMES_DIR / f"{slug}_02_rear.png", c1, Vector((0.0, -1.0, 0.02)), rear_scale)
        # Breech-poses frame 1 (rear-left 3/4)
        shoot(FRAMES_DIR / f"{slug}_f01.png", c1, Vector((-0.62, -0.82, 0.22)), pose_scale)

        # Frame 16 (Open breech swing-out)
        scene.frame_set(16)
        bpy.context.view_layer.update()
        lo16, hi16 = world_bounds(meshes, bpy, Vector)
        c16 = (lo16 + hi16) * 0.5
        s16 = hi16 - lo16
        open_scale = max(math.hypot(s16.x, s16.y) * 0.94, s16.z * aspect) * 1.18

        shoot(FRAMES_DIR / f"{slug}_03_open.png", c16, Vector((-0.62, -0.82, 0.22)), open_scale)
        shoot(FRAMES_DIR / f"{slug}_f16.png", c16, Vector((-0.62, -0.82, 0.22)), open_scale)

        # Audit view 4: Tight Cylinder Close-Up at Frame 16
        cyl_pt = find_cylinder_center(scene, bpy, Vector, c16)
        shoot(FRAMES_DIR / f"{slug}_04_close.png", cyl_pt, Vector((-0.34, -0.94, 0.14)), 0.115)

        # Frame 40 (Indexed & Returned closed)
        scene.frame_set(40)
        bpy.context.view_layer.update()
        shoot(FRAMES_DIR / f"{slug}_f40.png", c1, Vector((-0.62, -0.82, 0.22)), pose_scale)

    print(f"Rendered 42 frames into {FRAMES_DIR}")


def compose_sheets():
    from PIL import Image, ImageDraw, ImageFont

    bitmap = ImageFont.load_default_imagefont()
    def load_font(size: int, bold: bool = False):
        return size

    class BitmapDraw:
        def __init__(self, image):
            self.image = image
            self.draw = ImageDraw.Draw(image)
        def __getattr__(self, name):
            return getattr(self.draw, name)
        def text(self, position, text, *, fill, font):
            text = text.replace('·', '-').replace('–', '-').replace('…', '...').replace('→', '>')
            bounds = bitmap.getbbox(text)
            tile = Image.new('RGBA', (bounds[2]-bounds[0]+2, bounds[3]-bounds[1]+2))
            ImageDraw.Draw(tile).text((1-bounds[0],1-bounds[1]),text,font=bitmap,fill=fill)
            scale = max(1, round(font/10))
            if text.startswith('Study '):
                scale = min(scale, max(1, 305 // tile.width))
            tile = tile.resize((tile.width*scale,tile.height*scale),Image.Resampling.NEAREST)
            self.image.paste(tile,tuple(map(int,position)),tile)

    f_title = load_font(29, bold=True)
    f_sub = load_font(16, bold=False)
    f_col = load_font(16, bold=True)
    f_name = load_font(21, bold=True)
    f_cap = load_font(24, bold=True)
    f_meta = load_font(15, bold=False)

    cell_w, cell_h = 520, 390
    label_w = 340
    pad = 14
    header_h = 94
    col_head_h = 36

    # --- Sheet 1: 4-View Audit Sheet (final_lineup_pistols_audit.png) ---
    w4 = pad * 6 + label_w + cell_w * 4
    h4 = header_h + col_head_h + pad * (len(PISTOLS) + 2) + cell_h * len(PISTOLS)
    c4 = Image.new("RGB", (w4, h4), (9, 12, 13))
    d4 = BitmapDraw(c4)
    d4.rectangle([0, 0, w4, header_h], fill=(15, 19, 21))
    d4.line([(0, header_h), (w4, header_h)], fill=(64, 72, 70), width=2)
    d4.text((pad, 15), "VESPER OSSUARY · FINAL LINEUP PISTOLS CLEANUP & 4–12 PROGRESSION AUDIT", fill=(238, 230, 213), font=f_title)
    d4.text((pad, 56), "Slimmed Saturn/PSX/DC silhouettes · Ergonomic grips & triggers · 100% unobstructed sightlines · 4 → 5 → 6 → 8 → 10 → 12 animated cylinders", fill=(178, 180, 170), font=f_sub)

    cols4 = [
        "1. SIDE PROFILE (SLIMMED & ALIGNED)",
        "2. REAR SIGHTLINE (UNOBSTRUCTED)",
        "3. OPEN BREECH (FRAME 16)",
        "4. CYLINDER / CHAMBER CLOSE-UP",
    ]
    d4.text((pad + 10, header_h + 12), "PISTOL & PROGRESSION", fill=(210, 178, 122), font=f_col)
    for ci, ct in enumerate(cols4):
        d4.text((pad * 2 + label_w + ci * (cell_w + pad) + 8, header_h + 12), ct, fill=(210, 178, 122), font=f_col)

    for ri, (slug, name, study, cap, rad, deg) in enumerate(PISTOLS):
        tris = measure_glb_triangles(PISTOLS_DIR / f"{slug}.glb")
        y0 = header_h + col_head_h + pad + ri * (cell_h + pad)
        d4.rectangle([pad, y0, pad + label_w, y0 + cell_h], fill=(18, 23, 25), outline=(52, 60, 62), width=2)
        d4.rectangle([pad, y0, pad + 6, y0 + cell_h], fill=(204, 158, 96))
        d4.text((pad + 18, y0 + 22), name, fill=(242, 234, 218), font=f_name)
        d4.text((pad + 18, y0 + 54), study, fill=(160, 166, 158), font=f_meta)
        d4.rectangle([pad + 18, y0 + 94, pad + label_w - 18, y0 + 144], fill=(36, 28, 20), outline=(186, 146, 86), width=2)
        d4.text((pad + 30, y0 + 104), f"{cap} ROUNDS · {deg}° STEP", fill=(246, 220, 168), font=f_cap)
        d4.text((pad + 18, y0 + 170), f"chamberRadius: {rad:.4f} m", fill=(212, 206, 194), font=f_meta)
        d4.text((pad + 18, y0 + 200), f"Triangles: {tris:,}", fill=(142, 204, 164), font=f_meta)
        d4.text((pad + 18, y0 + 230), f"Clip: breech_open (1..40)", fill=(162, 168, 160), font=f_meta)

        for ci, suf in enumerate(("01_side", "02_rear", "03_open", "04_close")):
            cx = pad * 2 + label_w + ci * (cell_w + pad)
            d4.rectangle([cx, y0, cx + cell_w, y0 + cell_h], fill=(10, 13, 14), outline=(48, 56, 58), width=2)
            im = Image.open(FRAMES_DIR / f"{slug}_{suf}.png").convert("RGB").resize((cell_w - 4, cell_h - 4), Image.Resampling.LANCZOS)
            c4.paste(im, (cx + 2, y0 + 2))

    out4 = PISTOLS_DIR / "final_lineup_pistols_audit.png"
    c4.save(out4, optimize=True)
    print(f"Wrote {out4} ({w4}x{h4})")

    # --- Sheet 2: Breech Poses (breech-poses.jpg: frames 1, 16, 40) ---
    w3 = pad * 5 + label_w + cell_w * 3
    h3 = h4
    c3 = Image.new("RGB", (w3, h3), (9, 12, 13))
    d3 = BitmapDraw(c3)
    d3.rectangle([0, 0, w3, header_h], fill=(15, 19, 21))
    d3.line([(0, header_h), (w3, header_h)], fill=(64, 72, 70), width=2)
    d3.text((pad, 15), "VESPER OSSUARY · FINAL LINEUP BREECH-OPEN POSES (FRAMES 1 · 16 · 40)", fill=(238, 230, 213), font=f_title)
    d3.text((pad, 56), "Lateral swing-out clearance & exact single-chamber index step (90° / 72° / 60° / 45° / 36° / 30°) across 4 → 5 → 6 → 8 → 10 → 12 rounds", fill=(178, 180, 170), font=f_sub)

    cols3 = ["FRAME 1 · CLOSED REST", "FRAME 16 · SWUNG OPEN", "FRAME 40 · INDEXED & RETURNED"]
    d3.text((pad + 10, header_h + 12), "PISTOL & INDEX STEP", fill=(210, 178, 122), font=f_col)
    for ci, ct in enumerate(cols3):
        d3.text((pad * 2 + label_w + ci * (cell_w + pad) + 8, header_h + 12), ct, fill=(210, 178, 122), font=f_col)

    for ri, (slug, name, study, cap, rad, deg) in enumerate(PISTOLS):
        tris = measure_glb_triangles(PISTOLS_DIR / f"{slug}.glb")
        y0 = header_h + col_head_h + pad + ri * (cell_h + pad)
        d3.rectangle([pad, y0, pad + label_w, y0 + cell_h], fill=(18, 23, 25), outline=(52, 60, 62), width=2)
        d3.rectangle([pad, y0, pad + 6, y0 + cell_h], fill=(204, 158, 96))
        d3.text((pad + 18, y0 + 22), name, fill=(242, 234, 218), font=f_name)
        d3.text((pad + 18, y0 + 54), study, fill=(160, 166, 158), font=f_meta)
        d3.rectangle([pad + 18, y0 + 94, pad + label_w - 18, y0 + 144], fill=(36, 28, 20), outline=(186, 146, 86), width=2)
        d3.text((pad + 30, y0 + 104), f"{cap} ROUNDS · {deg}° STEP", fill=(246, 220, 168), font=f_cap)
        d3.text((pad + 18, y0 + 170), f"Triangles: {tris:,}", fill=(142, 204, 164), font=f_meta)

        for ci, suf in enumerate(("f01", "f16", "f40")):
            cx = pad * 2 + label_w + ci * (cell_w + pad)
            d3.rectangle([cx, y0, cx + cell_w, y0 + cell_h], fill=(10, 13, 14), outline=(48, 56, 58), width=2)
            im = Image.open(FRAMES_DIR / f"{slug}_{suf}.png").convert("RGB").resize((cell_w - 4, cell_h - 4), Image.Resampling.LANCZOS)
            c3.paste(im, (cx + 2, y0 + 2))

    out3 = PISTOLS_DIR / "breech-poses.jpg"
    c3.save(out3, quality=92, optimize=True)
    shutil.rmtree(FRAMES_DIR, ignore_errors=True)
    print(f"Wrote {out3} ({w3}x{h3})")


if __name__ == "__main__":
    if "--compose" in sys.argv:
        compose_sheets()
    else:
        render_all()
