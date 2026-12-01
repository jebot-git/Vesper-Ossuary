"""Build all 6 bespoke, Study-faithful Saturn/PSX/Dreamcast animated pistols for final_lineup.

Imports each study's dedicated gun body module:
  - breathmark_pistol -> gun_01_breathmark.py ( 4 rounds, R=0.0250, r_ch=0.0145, 90 deg)
  - azimuth_palm      -> gun_02_azimuth.py    ( 5 rounds, R=0.0235, r_ch=0.0140, 72 deg)
  - grafting_knuckle  -> gun_03_grafting.py   ( 6 rounds, R=0.0255, r_ch=0.0160, 60 deg)
  - soot_cup          -> gun_04_soot_cup.py   ( 8 rounds, R=0.0280, r_ch=0.0185, 45 deg)
  - napbreaker        -> gun_05_napbreaker.py (10 rounds, R=0.0305, r_ch=0.0210, 36 deg)
  - offset_palm       -> gun_06_offset_palm.py(12 rounds, R=0.0320, r_ch=0.0225, 30 deg)

Preserves exact node/hierarchy & NLA names (`ReceiverFrame`, `CylinderPivot`,
`CylinderRotor`, `RevolverCylinder`, `Chamber_0..N-1`, `MovingCylinderSaddle`,
`CylinderCradle`, and NLA track `breech_open` frames 1..40) for `final_lineup/atlas.mjs`.

Run via:
  blender -b --factory-startup --python-exit-code 1 -P prototypes/night_study_prototypes/final_lineup/pistols/build.py
"""

from __future__ import annotations

import importlib
import json
import math
import struct
import sys
from pathlib import Path

import bpy
import numpy as np
from mathutils import Vector

HERE = Path(__file__).resolve().parent
NIGHT_ROOT = HERE.parents[1]
for p in (str(NIGHT_ROOT), str(HERE)):
    if p not in sys.path:
        sys.path.insert(0, p)

import retro_kit as rk

# Shared cylinder center across all 6 bespoke study gun bodies (Blender: X right, Y forward, Z up)
CYL_CENTER = (0.0, 0.088, 0.058)
CYL_LEN = 0.044  # Y in [0.066, 0.110] -> 4 mm front & rear clearance inside [0.062, 0.114]

PISTOL_SPECS: dict[str, dict] = {
    "breathmark_pistol": {
        "module": "gun_01_breathmark",
        "study": "01_the_ninth_caisson",
        "capacity": 4,
        "r_outer": 0.0250,
        "r_chamber": 0.0145,
        "drum_mat": ("oxidized_copper", None),
        "band_mat": ("aged_brass", None),
        "accent_mat": ("rusted_iron", None),
        "seed": 101,
    },
    "azimuth_palm": {
        "module": "gun_02_azimuth",
        "study": "02_meridian_of_needles",
        "capacity": 5,
        "r_outer": 0.0235,
        "r_chamber": 0.0140,
        "drum_mat": ("tarnished_silver", (0.50, 0.56, 0.62)),
        "band_mat": ("aged_brass", None),
        "accent_mat": ("rusted_iron", (0.52, 0.18, 0.20)),
        "seed": 202,
    },
    "grafting_knuckle": {
        "module": "gun_03_grafting",
        "study": "03_orchard_of_the_second_mouth",
        "capacity": 6,
        "r_outer": 0.0255,
        "r_chamber": 0.0160,
        "drum_mat": ("oxidized_copper", (0.28, 0.40, 0.24)),
        "band_mat": ("weathered_bone", None),
        "accent_mat": ("aged_brass", None),
        "seed": 303,
    },
    "soot_cup": {
        "module": "gun_04_soot_cup",
        "study": "04_the_glaze_debt",
        "capacity": 8,
        "r_outer": 0.0280,
        "r_chamber": 0.0185,
        "drum_mat": ("cracked_porcelain", (0.64, 0.58, 0.52)),
        "band_mat": ("rusted_iron", (0.22, 0.20, 0.20)),
        "accent_mat": ("aged_brass", (0.54, 0.34, 0.20)),
        "seed": 404,
    },
    "napbreaker": {
        "module": "gun_05_napbreaker",
        "study": "05_the_velvet_sleep",
        "capacity": 10,
        "r_outer": 0.0305,
        "r_chamber": 0.0210,
        "drum_mat": ("rotten_velvet", (0.42, 0.16, 0.22)),
        "band_mat": ("aged_brass", (0.72, 0.56, 0.28)),
        "accent_mat": ("tarnished_silver", None),
        "seed": 505,
    },
    "offset_palm": {
        "module": "gun_06_offset_palm",
        "study": "06_the_carbon_parish",
        "capacity": 12,
        "r_outer": 0.0320,
        "r_chamber": 0.0225,
        "drum_mat": ("rusted_iron", (0.24, 0.26, 0.30)),
        "band_mat": ("aged_brass", None),
        "accent_mat": ("oxidized_copper", (0.34, 0.28, 0.22)),
        "seed": 606,
    },
}


def _mat(spec_tuple, seed: int, name: str):
    preset, tint = spec_tuple
    return rk.get_material(preset, tint=tint, seed=seed, res=256, name=name)


def build_pistol(slug: str, spec: dict, *, separate_controls=False, output_dir=None) -> dict:
    rk.reset_scene()
    cap = spec["capacity"]
    r_out = spec["r_outer"]
    r_ch = spec["r_chamber"]
    seed = spec["seed"]
    cx0, cy, cz = CYL_CENTER
    center = Vector(CYL_CENTER)
    bore_z = cz + r_ch

    # 1. Build bespoke Study-faithful gun body via its dedicated module
    mod = importlib.import_module(spec["module"])
    body_objs = mod.build_body(spec)
    assert body_objs, f"{slug}: {spec['module']}.build_body returned empty list"
    controls = [o for o in body_objs if separate_controls and
                ("hammer" in o.name.lower() or
                 ("trigger" in o.name.lower() and "guard" not in o.name.lower()))]
    receiver = rk.join_objects([o for o in body_objs if o not in controls], "ReceiverFrame", ground_to_z0=False, apply_ao=True)

    # 2. Build sculpted per-capacity fluted RevolverCylinder + Chamber_0..N-1
    m_drum = _mat(spec["drum_mat"], seed + 11, f"{slug}_drum")
    m_band = _mat(spec["band_mat"], seed + 12, f"{slug}_band")
    m_accent = _mat(spec["accent_mat"], seed + 13, f"{slug}_cyl_accent")
    m_dark = rk.get_material("petrol_rubber", tint=(0.05, 0.04, 0.05), seed=seed + 14, res=128, name=f"{slug}_bore")

    pivot = bpy.data.objects.new("CylinderPivot", None)
    bpy.context.scene.collection.objects.link(pivot)
    pivot.location = center

    rotor = bpy.data.objects.new("CylinderRotor", None)
    bpy.context.scene.collection.objects.link(rotor)
    rotor.parent = pivot
    bpy.context.view_layer.update()

    y0 = cy - CYL_LEN * 0.5  # 0.066
    y1 = cy + CYL_LEN * 0.5  # 0.110
    cyl_parts: list[bpy.types.Object] = []

    r_core = max(0.0085, r_ch - 0.0032)
    cyl_parts.append(
        rk.tapered_limb(
            "cyl_core",
            points=[Vector((0, y0, cz)), Vector((0, y1, cz))],
            radii=[r_core, r_core],
            sides=max(8, cap),
            mat=m_drum,
            uv_scale=4.0,
        )
    )
    # Rear ratchet star hub + central ejector pin
    cyl_parts.append(
        rk.tapered_limb(
            "cyl_ratchet",
            points=[Vector((0, y0 - 0.0022, cz)), Vector((0, y0 + 0.0018, cz))],
            radii=[min(0.0075, r_core * 0.85), min(0.0075, r_core * 0.85)],
            sides=max(6, cap),
            mat=m_band,
            uv_scale=6.0,
        )
    )
    cyl_parts.append(
        rk.tapered_limb(
            "cyl_ejector_rod",
            points=[Vector((0, y0 - 0.0035, cz)), Vector((0, y1 + 0.003, cz))],
            radii=[0.0032, 0.0032],
            sides=6,
            mat=m_accent,
            uv_scale=6.0,
        )
    )
    # N exterior chamber lobes forming crisp angular flutes between chambers (index 0 at 12 o'clock!)
    lobe_r = min(0.0092, max(0.0055, r_out - r_ch))
    lobe_sides = 5 if cap >= 8 else 6
    for i in range(cap):
        ang = i * math.tau / cap
        cx = r_ch * math.sin(ang)
        cz_i = cz + r_ch * math.cos(ang)
        cyl_parts.append(
            rk.tapered_limb(
                f"cyl_lobe_{i}",
                points=[Vector((cx, y0, cz_i)), Vector((cx, y1, cz_i))],
                radii=[lobe_r, lobe_r],
                sides=lobe_sides,
                mat=m_drum,
                uv_scale=4.5,
            )
        )
    # Front & rear chamfered retention bands
    band_r = r_ch + lobe_r * 0.78
    for st in (y0 + 0.0025, y1 - 0.0055):
        cyl_parts.append(
            rk.tapered_limb(
                f"cyl_band_{st:.3f}",
                points=[Vector((0, st, cz)), Vector((0, st + 0.003, cz))],
                radii=[band_r, band_r],
                sides=max(8, cap),
                mat=m_band,
                uv_scale=5.0,
            )
        )

    drum = rk.join_objects(cyl_parts, "RevolverCylinder", ground_to_z0=False, apply_ao=True)
    w = drum.matrix_world.copy()
    drum.parent = rotor
    drum.matrix_world = w

    # N dark recessed rear chamber bore collars (`Chamber_0..N-1`)
    bore_r = lobe_r * 0.62
    chamber_objs: list[bpy.types.Object] = []
    for i in range(cap):
        ang = i * math.tau / cap
        cx = r_ch * math.sin(ang)
        cz_i = cz + r_ch * math.cos(ang)
        ch = rk.tapered_limb(
            f"Chamber_{i}",
            points=[Vector((cx, y0 - 0.0010, cz_i)), Vector((cx, y0 + 0.0014, cz_i))],
            radii=[bore_r, bore_r],
            sides=6,
            mat=m_dark,
            uv_scale=6.0,
        )
        rk.bake_gouraud_ao(ch)
        w = ch.matrix_world.copy()
        ch.parent = rotor
        ch.matrix_world = w
        chamber_objs.append(ch)

    # 3. Cleanly connected under-frame crane arm & yoke (ZERO floating saddle!)
    # Connects cylinder front axle (y1+0.002, cz) cleanly down to under-frame hinge rail
    # and bridges back toward the receiver under-rail when swung open.
    crane_z = cz - r_out - 0.0025
    opened = r_out * 1.85 + 0.016
    saddle_parts = [
        # Vertical front yoke arm from axle down to under-drum hinge block
        rk.tapered_limb(
            "yoke_arm",
            points=[Vector((0.0, y1 + 0.0015, cz)), Vector((0.0, y1 + 0.0015, crane_z))],
            radii=[(0.0045, 0.0030), (0.0055, 0.0040)],
            sides=4,
            mat=m_band,
            uv_scale=5.0,
        ),
        # Lower yoke hub block directly under the front of the drum
        rk.chiseled_prism(
            "yoke_hub",
            size=(0.012, 0.022, 0.0075),
            loc=(0.0, cy + 0.012, crane_z),
            sides=4,
            chamfer=0.001,
            mat=m_band,
            uv_scale=5.0,
        ),
    ]
    saddle = rk.join_objects(saddle_parts, "MovingCylinderSaddle", ground_to_z0=False, apply_ao=True)
    w = saddle.matrix_world.copy()
    saddle.parent = pivot
    saddle.matrix_world = w

    # The visible lever follows the underside of the drum, from the rear
    # receiver to the moving yoke. Keep its tail below the chamber mouths.
    rear_y = y0 - 0.016
    rear_z = cz - 0.015
    collar_span = 0.008
    cradle = rk.tapered_limb(
        "CylinderCradle",
        points=[Vector((collar_span, rear_y, rear_z)),
                Vector((collar_span, y0 - 0.005, crane_z)),
                Vector((0.004, cy + 0.014, crane_z))],
        radii=[0.0030, 0.0024, 0.0030],
        sides=6,
        mat=m_band,
        uv_scale=5.0,
    )
    rk.bake_gouraud_ao(cradle)
    w = cradle.matrix_world.copy()
    cradle.parent = pivot
    cradle.matrix_world = w

    # A short guide stays inside the rear receiver at rest. Its root stays
    # fixed as its outer end follows the lever when the cylinder slides out.
    guide = rk.tapered_limb(
        "CradleGuide",
        points=[Vector((0, 0, 0)), Vector((collar_span, 0, 0))],
        radii=[0.0022, 0.0022], sides=6, mat=m_accent, uv_scale=5.0,
    )
    guide.location = (0, rear_y, rear_z)
    rk.bake_gouraud_ao(guide)

    # 4. NLA `breech_open` Animation (frames 1..40, exact tau/capacity rotation)
    step_turn = math.tau / cap
    keys = (
        (1, 0.0, 0.0),
        (9, opened, 0.0),
        (16, opened, 0.0),
        (23, opened, step_turn),
        (31, opened, step_turn),
        (40, 0.0, step_turn),
    )
    for frame, slide, turn in keys:
        pivot.location = (slide, cy, cz)
        rotor.rotation_euler = (0.0, turn, 0.0)
        guide.scale.x = 1.0 + slide / collar_span
        guide.keyframe_insert(data_path="scale", frame=frame)
        pivot.keyframe_insert(data_path="location", frame=frame)
        rotor.keyframe_insert(data_path="rotation_euler", frame=frame)

    for anim_obj in (pivot, rotor, guide):
        action = anim_obj.animation_data.action
        anim_obj.animation_data.action = None
        track = anim_obj.animation_data.nla_tracks.new()
        track.name = "breech_open"
        track.strips.new("breech_open", 1, action)

    bpy.context.scene.frame_set(1)
    bpy.context.view_layer.update()

    # 5. Export GLB
    out_glb = (output_dir or HERE) / f"{slug}.glb"
    export_objs = [receiver, *controls, pivot, rotor, drum, saddle, cradle, guide, *chamber_objs]
    bpy.ops.object.select_all(action="DESELECT")
    for o in export_objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = receiver
    bpy.ops.export_scene.gltf(
        filepath=str(out_glb),
        export_format="GLB",
        use_selection=True,
        export_animations=True,
        export_animation_mode="NLA_TRACKS",
        export_texcoords=True,
        export_normals=True,
        export_materials="EXPORT",
        export_image_format="AUTO",
    )

    # 6. Strict Post-Export Verification (0 NaNs, 0 degen, 0 clips, NEAREST, COLOR_0, breech_open)
    raw = out_glb.read_bytes()
    clen, _ = struct.unpack_from("<II", raw, 12)
    gltf = json.loads(raw[20 : 20 + clen].decode("utf-8"))
    bin_data = raw[20 + clen + 8 :]

    total_tris = 0
    nans = 0
    degen = 0
    attrs_all = set()
    for m in gltf.get("meshes", []):
        for prim in m.get("primitives", []):
            attrs_all.update(prim.get("attributes", {}).keys())
            pa = gltf["accessors"][prim["attributes"]["POSITION"]]
            pv = gltf["bufferViews"][pa["bufferView"]]
            verts = np.frombuffer(bin_data, dtype=np.float32, count=pa["count"] * 3, offset=pv.get("byteOffset", 0) + pa.get("byteOffset", 0)).reshape(-1, 3)
            nans += int(np.isnan(verts).sum() + np.isinf(verts).sum())
            ia = gltf["accessors"][prim["indices"]]
            iv = gltf["bufferViews"][ia["bufferView"]]
            dt = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32}[ia["componentType"]]
            idx = np.frombuffer(bin_data, dtype=dt, count=ia["count"], offset=iv.get("byteOffset", 0) + ia.get("byteOffset", 0)).reshape(-1, 3)
            total_tris += len(idx)
            v0, v1, v2 = verts[idx[:, 0]], verts[idx[:, 1]], verts[idx[:, 2]]
            degen += int((np.linalg.norm(np.cross(v1 - v0, v2 - v0), axis=1) <= 1e-12).sum())

    samplers = [s.get("magFilter") for s in gltf.get("samplers", [])]
    anims = [a.get("name") for a in gltf.get("animations", [])]

    rec_pts = np.asarray([receiver.matrix_world @ v.co for v in receiver.data.vertices])
    in_y = rec_pts[(rec_pts[:, 1] >= y0 - 0.0005) & (rec_pts[:, 1] <= y1 + 0.0005)]
    worst_clip = 0
    for f in (1, 5, 9, 16, 23, 31, 40):
        bpy.context.scene.frame_set(f)
        bpy.context.view_layer.update()
        px = pivot.location.x
        rn = np.hypot(in_y[:, 0] - px, in_y[:, 2] - cz)
        worst_clip = max(worst_clip, int((rn < r_out - 0.0005).sum()))

    assert nans == 0, f"{slug}: {nans} NaN verts"
    assert degen == 0, f"{slug}: {degen} degenerate tris"
    assert worst_clip == 0, f"{slug}: {worst_clip} frame-vs-cylinder clip verts"
    assert 9728 in samplers, f"{slug}: missing NEAREST magFilter=9728"
    assert "COLOR_0" in attrs_all, f"{slug}: missing COLOR_0"
    assert "breech_open" in anims, f"{slug}: missing breech_open NLA clip"

    return {
        "slug": slug,
        "study": spec["study"],
        "module": spec["module"],
        "capacity": cap,
        "r_outer_m": r_out,
        "r_chamber_m": r_ch,
        "bore_z_m": round(bore_z, 4),
        "index_deg": round(360.0 / cap, 1),
        "tris": total_tris,
        "size_kb": round(out_glb.stat().st_size / 1024.0, 1),
        "clips": anims,
        "magFilters": samplers,
        "frame_cylinder_clips": worst_clip,
    }


def main() -> None:
    results = []
    for slug, spec in PISTOL_SPECS.items():
        res = build_pistol(slug, spec)
        results.append(res)
        print(
            f"PASS {slug:18s} ({spec['module']}) | cap={res['capacity']:2d} ({res['index_deg']:4.1f} deg) "
            f"| tris={res['tris']:4d} | {res['size_kb']:6.1f} KB | bore_z={res['bore_z_m']:.4f}m "
            f"| clips=0 | NEAREST+COLOR_0+breech_open"
        )
    (HERE / "manifest.json").write_text(json.dumps({"pistols": results}, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
