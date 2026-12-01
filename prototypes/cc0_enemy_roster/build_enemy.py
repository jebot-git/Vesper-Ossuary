#!/usr/bin/env python3
"""Blender 5.4 enemy builder producing multi-frame MD3 v15 + 512x512 TGA skins + metadata.

Run via Blender 5.4:
    blender -b --factory-startup --python-exit-code 1 \
        -P prototypes/cc0_enemy_roster/build_enemy.py -- \
        --recipe path/to/recipe.json --out-dir prototypes/cc0_enemy_roster

Or batch mode from roster.json:
    blender -b --factory-startup --python-exit-code 1 \
        -P prototypes/cc0_enemy_roster/build_enemy.py -- \
        --roster prototypes/cc0_enemy_roster/roster.json --batch 1

Supports TWO build paths with identical verified output:
  - Path A (`cc0_3d`): imports .blend/.obj/.fbx/.glb/.dae, normalizes to +X fwd / +Z up / z=0,
    decimates to <= 5,000 tris, grades source texture or authors 4-zone TGA atlas, and bakes
    36 MD3 frames (15 fps): rest (0), idle (1..12), tell_strike (13..24, peak 20), stagger (25..35).
  - Path B (`sculpt_from_2d`): articulated procedural BMesh creature builder driven by declarative
    anatomy recipes (`parts` and/or `archetype` presets) with true hierarchical FK joint animation
    across all 36 MD3 frames, clean 4-zone atlas UVs, and painterly 512x512 TGA skins.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import re
import sys
from pathlib import Path
from typing import Any

import bmesh
import bpy
from mathutils import Euler, Matrix, Vector
import numpy as np

THIS_DIR = Path(__file__).resolve().parent
if str(THIS_DIR) not in sys.path:
    sys.path.insert(0, str(THIS_DIR))

from md3_writer import (  # noqa: E402
    MAX_TOTAL_TRIS,
    compute_vertex_normals,
    validate_md3,
    write_md3,
)
from texture_painter import (  # noqa: E402
    ATLAS_ZONES,
    author_enemy_atlas,
    grade_source_texture,
    save_hashed_tga,
)

NUM_FRAMES = 36
FPS = 15
CLIPS = {
    "rest": {"start": 0, "count": 1},
    "idle": {"start": 1, "count": 12},
    "tell_strike": {"start": 13, "count": 12},
    "stagger": {"start": 25, "count": 11},
}
ATTACK_PEAK_FRAME = 20

FRAME_NAMES = (
    ["rest"]
    + [f"idle_{i:02d}" for i in range(1, 13)]
    + [f"tell_{i:02d}" for i in range(1, 7)]
    + [f"strike_{i:02d}" for i in range(1, 7)]
    + [f"stagger_{i:02d}" for i in range(1, 12)]
)


# ---------------------------------------------------------------------------
# Math & Animation Envelopes (36 frames @ 15 fps)
# ---------------------------------------------------------------------------

def _smoothstep(t: float) -> float:
    t = max(0.0, min(1.0, float(t)))
    return t * t * (3.0 - 2.0 * t)


def frame_weights(f: int) -> dict[str, float]:
    """Return canonical animation channel weights for frame f in [0..35].

    Channels:
      - `idle_s`: smooth sine in [-1, 1] over frames 1..12 (0 at frame 0)
      - `idle_c`: cosine breath in [0, 1] over frames 1..12
      - `tell`: wind-up/telegraph weight in [0, 1], peaking at frames 17..18
      - `strike`: strike peak weight in [0, 1], peaking sharply at frame 20
      - `stagger`: recoil weight in [0, 1], peaking at frames 28..29
    """
    if f == 0:
        return {"idle_s": 0.0, "idle_c": 0.0, "tell": 0.0, "strike": 0.0, "stagger": 0.0}
    if 1 <= f <= 12:
        phase = (f - 1) / 12.0 * 2.0 * math.pi
        return {
            "idle_s": math.sin(phase),
            "idle_c": 0.5 - 0.5 * math.cos(phase),
            "tell": 0.0,
            "strike": 0.0,
            "stagger": 0.0,
        }
    if 13 <= f <= 24:
        # 13..18: wind-up (tell rises 0 -> 1)
        # 19..21: strike snaps (tell drops, strike peaks 1.0 at frame 20)
        # 22..24: recovery back to rest
        if f <= 18:
            t = _smoothstep((f - 12) / 6.0)
            return {"idle_s": 0.0, "idle_c": 0.0, "tell": t, "strike": 0.0, "stagger": 0.0}
        if f == 19:
            return {"idle_s": 0.0, "idle_c": 0.0, "tell": 0.35, "strike": 0.65, "stagger": 0.0}
        if f == 20:
            return {"idle_s": 0.0, "idle_c": 0.0, "tell": 0.0, "strike": 1.0, "stagger": 0.0}
        if f == 21:
            return {"idle_s": 0.0, "idle_c": 0.0, "tell": 0.0, "strike": 0.78, "stagger": 0.0}
        rec = _smoothstep((24 - f) / 3.0)
        return {"idle_s": 0.0, "idle_c": 0.0, "tell": 0.0, "strike": 0.55 * rec, "stagger": 0.0}
    # 25..35: stagger recoil
    if f <= 28:
        st = _smoothstep((f - 24) / 4.0)
    elif f <= 30:
        st = 1.0 - 0.12 * (f - 28)
    else:
        st = 0.76 * _smoothstep((35 - f) / 5.0)
    return {"idle_s": 0.0, "idle_c": 0.0, "tell": 0.0, "strike": 0.0, "stagger": st}


def _rot_matrix_xyz(deg: tuple[float, float, float]) -> np.ndarray:
    rx, ry, rz = [math.radians(float(a)) for a in deg]
    cx, sx = math.cos(rx), math.sin(rx)
    cy, sy = math.cos(ry), math.sin(ry)
    cz, sz = math.cos(rz), math.sin(rz)
    mx = np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]], dtype=np.float64)
    my = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]], dtype=np.float64)
    mz = np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]], dtype=np.float64)
    return mz @ my @ mx


def _stable_seed(text: str) -> int:
    return int(hashlib.sha256(text.encode("utf-8")).hexdigest()[:8], 16)


def _clear_scene() -> None:
    bpy.ops.wm.read_factory_settings(use_empty=True)


# ---------------------------------------------------------------------------
# Texture / Finish Resolution Helpers
# ---------------------------------------------------------------------------

def _resolve_finishes(recipe: dict[str, Any]) -> tuple[str, str, str, str, dict[str, Any]]:
    mat = recipe.get("materials") or {}
    pal = recipe.get("palette") or {}
    if isinstance(pal, list):
        # Allow list of hex colors [primary, secondary, bone, accent]
        pal_dict: dict[str, Any] = {}
        keys = ("primary", "secondary", "bone", "accent")
        for k, v in zip(keys, pal):
            pal_dict[k] = v
        pal = pal_dict
    primary = str(mat.get("primary") or recipe.get("primary_finish") or "necrotic_skin")
    secondary = str(mat.get("secondary") or recipe.get("secondary_finish") or "butcher_apron")
    bone = str(mat.get("bone") or mat.get("bone_horn") or recipe.get("bone_finish") or "bone_ivory")
    accent = str(mat.get("accent") or mat.get("weak_accent") or recipe.get("accent_finish") or "blood_maw")
    return primary, secondary, bone, accent, pal


def _map_uv_to_zone(uv: np.ndarray, zone: str) -> np.ndarray:
    u0, u1, v0, v1 = ATLAS_ZONES.get(zone, ATLAS_ZONES["primary"])
    out = np.empty_like(uv, dtype=np.float32)
    out[:, 0] = u0 + np.clip(uv[:, 0], 0.0, 1.0) * (u1 - u0)
    out[:, 1] = v0 + np.clip(uv[:, 1], 0.0, 1.0) * (v1 - v0)
    return out


# ---------------------------------------------------------------------------
# Path A: 3D CC0 Import, Normalize, Decimate, Skin, and Animate
# ---------------------------------------------------------------------------

def _import_3d_source(src_path: Path) -> list[bpy.types.Object]:
    ext = src_path.suffix.lower()
    before = set(bpy.data.objects)
    if ext == ".obj":
        bpy.ops.wm.obj_import(filepath=str(src_path))
    elif ext == ".fbx":
        bpy.ops.import_scene.fbx(filepath=str(src_path))
    elif ext in (".glb", ".gltf"):
        bpy.ops.import_scene.gltf(filepath=str(src_path))
    elif ext == ".dae":
        bpy.ops.wm.collada_import(filepath=str(src_path))
    elif ext == ".blend":
        with bpy.data.libraries.load(str(src_path), link=False) as (data_from, data_to):
            data_to.objects = list(data_from.objects)
        for obj in data_to.objects:
            if obj is not None and obj.name not in bpy.context.scene.collection.objects:
                bpy.context.scene.collection.objects.link(obj)
    else:
        raise ValueError(f"Unsupported 3D source format: {src_path}")
    return [o for o in bpy.data.objects if o not in before]


def _filter_mesh_objects(objs: list[bpy.types.Object], recipe: dict[str, Any]) -> list[bpy.types.Object]:
    includes = recipe.get("mesh_include") or []
    excludes = recipe.get("mesh_exclude") or []
    default_skip = ("camera", "light", "lamp", "sun", "ground", "floor", "plane", "backdrop", "icosphere_light")
    selected = []
    for o in objs:
        if o.type != "MESH" or o.data is None or len(o.data.polygons) == 0:
            continue
        lname = o.name.lower()
        if includes:
            if not any(re.search(pat, o.name, re.I) for pat in includes):
                continue
        else:
            if any(k == lname or lname.startswith(k + ".") for k in default_skip):
                continue
        if excludes and any(re.search(pat, o.name, re.I) for pat in excludes):
            continue
        selected.append(o)
    if not selected:
        selected = [o for o in objs if o.type == "MESH" and o.data and len(o.data.polygons) > 0]
    return selected


def _extract_blender_image_rgba(img: bpy.types.Image) -> np.ndarray | None:
    try:
        w, h = img.size[0], img.size[1]
        if w <= 0 or h <= 0:
            return None
        px = np.array(img.pixels[:], dtype=np.float32).reshape(h, w, 4)
        # Blender images are bottom-left origin; flip vertically to top-left TGA space
        px = np.flipud(px)
        return np.rint(np.clip(px, 0.0, 1.0) * 255.0).astype(np.uint8)
    except Exception:
        return None


def _find_source_texture_rgba(
    mesh_objs: list[bpy.types.Object], recipe: dict[str, Any], source_dir: Path
) -> np.ndarray | None:
    if recipe.get("force_atlas"):
        return None
    explicit = recipe.get("source_texture")
    if explicit:
        tp = Path(explicit)
        if not tp.is_absolute():
            tp = (source_dir / tp).resolve()
        if tp.is_file():
            img = bpy.data.images.load(str(tp), check_existing=True)
            rgba = _extract_blender_image_rgba(img)
            if rgba is not None:
                return rgba
    for obj in mesh_objs:
        for slot in obj.material_slots:
            mat = slot.material
            if not mat or not mat.use_nodes or not mat.node_tree:
                continue
            for node in mat.node_tree.nodes:
                if node.type == "TEX_IMAGE" and node.image is not None:
                    rgba = _extract_blender_image_rgba(node.image)
                    if rgba is not None:
                        return rgba
    return None


def _classify_zone_from_mat(mat_name: str) -> str | None:
    ln = mat_name.lower()
    if any(k in ln for k in ("eye", "glow", "lure", "core", "mouth", "tongue", "blood", "weak", "ember", "flame")):
        return "weak_accent"
    if any(k in ln for k in ("bone", "tooth", "teeth", "horn", "tusk", "claw", "nail", "blade", "spike", "ivory", "skull")):
        return "bone_horn"
    if any(k in ln for k in ("armor", "armour", "plate", "shell", "carapace", "apron", "cloth", "belt", "iron", "metal", "boot")):
        return "secondary"
    return None


def _deform_3d_organic(
    rest_pos: np.ndarray,
    frame_idx: int,
    attack_style: str = "lunge_bite",
    floating: bool = False,
) -> tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray]:
    """Apply organic vertex-weighted animation deformation to a normalized 3D mesh.

    Returns (pos_f, head_m, weak_m, weapon_m).
    """
    p = rest_pos.astype(np.float64).copy()
    lo = rest_pos.min(axis=0)
    hi = rest_pos.max(axis=0)
    span = np.maximum(hi - lo, 1e-4)
    z0 = float(lo[2])
    height = float(span[2])
    h = np.clip((rest_pos[:, 2] - z0) / height, 0.0, 1.0)
    y_norm = rest_pos[:, 1] / max(0.5 * float(span[1]), 0.12)
    x_norm = rest_pos[:, 0] / max(0.5 * float(span[0]), 0.12)

    # Planted foot mask: vertices below 12% height stay grounded (unless floating)
    w_body = np.ones_like(h) if floating else np.clip((h - 0.10) / 0.35, 0.0, 1.0) ** 1.4
    w_upper = np.clip((h - 0.42) / 0.40, 0.0, 1.0) ** 1.2
    w_right = np.clip((-y_norm - 0.25) / 0.65, 0.0, 1.0) * np.clip((h - 0.25) / 0.45, 0.0, 1.0)
    w_left = np.clip((y_norm - 0.25) / 0.65, 0.0, 1.0) * np.clip((h - 0.25) / 0.45, 0.0, 1.0)
    w_front = np.clip((x_norm - 0.15) / 0.70, 0.0, 1.0) * w_upper

    fw = frame_weights(frame_idx)
    idle_s, idle_c = fw["idle_s"], fw["idle_c"]
    tell, strike, stagger = fw["tell"], fw["strike"], fw["stagger"]

    # Breathing & subtle idle sway
    breath = 0.025 * idle_c * w_body
    p[:, 0] += rest_pos[:, 0] * breath
    p[:, 1] += rest_pos[:, 1] * breath + 0.032 * height * idle_s * w_upper
    p[:, 2] += (0.045 * idle_s if floating else 0.014 * height * idle_c * w_body)

    # Tell (wind-up) and Strike (frame 20 peak)
    if tell > 0.0 or strike > 0.0:
        if attack_style in ("cleave_right", "double_claw"):
            # Coil torso right/back on tell, sweep forward/left on strike
            yaw = math.radians(-26.0 * tell + 34.0 * strike) * w_upper
            pitch = math.radians(-14.0 * tell + 22.0 * strike) * w_body
            # Rotate around pelvis pivot
            piv = np.array([0.0, 0.0, z0 + 0.35 * height])
            rel = p - piv
            cy, sy = np.cos(yaw), np.sin(yaw)
            rx = rel[:, 0] * cy - rel[:, 1] * sy
            ry = rel[:, 0] * sy + rel[:, 1] * cy
            rel[:, 0], rel[:, 1] = rx, ry
            cp, sp = np.cos(pitch), np.sin(pitch)
            px = rel[:, 0] * cp + rel[:, 2] * sp
            pz = -rel[:, 0] * sp + rel[:, 2] * cp
            rel[:, 0], rel[:, 2] = px, pz
            p = piv + rel
            # Raise right arm (and left if double_claw) on tell, slash down/forward on strike
            p[:, 2] += (0.28 * height * tell - 0.16 * height * strike) * w_right
            p[:, 0] += (-0.12 * height * tell + 0.30 * height * strike) * w_right
            if attack_style == "double_claw":
                p[:, 2] += (0.24 * height * tell - 0.14 * height * strike) * w_left
                p[:, 0] += (-0.10 * height * tell + 0.26 * height * strike) * w_left
        elif attack_style == "slam_heavy":
            p[:, 2] += (0.22 * height * tell - 0.20 * height * strike) * w_body
            p[:, 0] += (-0.14 * height * tell + 0.28 * height * strike) * w_upper
            p[:, 2] += (0.26 * height * tell - 0.24 * height * strike) * (w_right + w_left)
        elif attack_style in ("whip_tentacle", "float_pulse"):
            swell = 0.16 * tell - 0.08 * strike
            p[:, 0] += rest_pos[:, 0] * swell + (0.30 * height * strike - 0.14 * height * tell) * w_front
            p[:, 1] += rest_pos[:, 1] * swell + 0.14 * height * math.sin(frame_idx * 0.7) * (w_right + w_left)
            p[:, 2] += 0.12 * height * tell * w_body
        else:
            # Default: lunge_bite / charge_gore / spit_coil
            p[:, 0] += (-0.18 * height * tell + 0.34 * height * strike) * w_body
            p[:, 2] += (0.10 * height * tell - 0.10 * height * strike) * w_upper
            # Flare jaw / snout forward on strike
            p[:, 0] += 0.14 * height * strike * w_front
            p[:, 2] += (0.08 * height * tell) * w_front

    # Stagger (recoil back & hunch)
    if stagger > 0.0:
        p[:, 0] -= 0.22 * height * stagger * w_body
        p[:, 2] -= 0.09 * height * stagger * w_upper
        p[:, 1] += 0.06 * height * stagger * np.sin(h * math.pi)

    if not floating:
        # Clamp grounded vertices cleanly above floor
        p[:, 2] = np.maximum(p[:, 2], np.where(h < 0.08, 0.0, p[:, 2]))

    # Track tag anchors from deformed mesh bounds
    top_mask = h >= 0.72
    mid_mask = (h >= 0.45) & (h <= 0.75)
    head_m = p[top_mask].mean(axis=0) if np.any(top_mask) else np.array([0.0, 0.0, z0 + 0.85 * height])
    weak_m = p[mid_mask].mean(axis=0) if np.any(mid_mask) else np.array([0.05 * height, 0.0, z0 + 0.60 * height])
    front_idx = int(np.argmax(p[:, 0] - 0.25 * p[:, 1] + 0.25 * p[:, 2]))
    weapon_m = p[front_idx].copy()
    return p.astype(np.float32), head_m, weak_m, weapon_m


def build_from_cc0_3d(
    recipe: dict[str, Any], out_dir: Path, source_dir: Path
) -> tuple[dict[str, Any], Path, str]:
    """Path A: Import a 3D CC0 asset, normalize, decimate, skin, and bake 36 MD3 frames."""
    _clear_scene()
    enemy_id = str(recipe["id"])
    src_rel = recipe.get("source_path") or recipe.get("source_file")
    if not src_rel:
        raise ValueError(f"Enemy '{enemy_id}' (cc0_3d) missing 'source_path'")
    src_path = Path(src_rel)
    if not src_path.is_absolute():
        src_path = (source_dir / src_path).resolve()
    if not src_path.is_file():
        raise FileNotFoundError(f"Enemy '{enemy_id}': 3D source not found: {src_path}")

    imported = _import_3d_source(src_path)
    mesh_objs = _filter_mesh_objects(imported, recipe)
    if not mesh_objs:
        raise ValueError(f"Enemy '{enemy_id}': no mesh objects found in {src_path}")

    src_tex_rgba = _find_source_texture_rgba(mesh_objs, recipe, source_dir)
    primary, secondary, bone, accent, pal = _resolve_finishes(recipe)
    seed = _stable_seed(enemy_id)

    # Evaluate and merge all selected meshes into one clean BMesh
    depsgraph = bpy.context.evaluated_depsgraph_get()
    merged = bpy.data.meshes.new(f"{enemy_id}_merged")
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")
    zone_layer = bm.faces.layers.int.new("zone_id")
    zone_names = ("primary", "secondary", "bone_horn", "weak_accent")

    has_source_uv = False
    for obj in mesh_objs:
        eval_obj = obj.evaluated_get(depsgraph)
        me = eval_obj.to_mesh()
        if me is None or len(me.polygons) == 0:
            eval_obj.to_mesh_clear()
            continue
        me.transform(obj.matrix_world)
        src_uv = me.uv_layers.active.data if me.uv_layers.active else None
        if src_uv is not None:
            has_source_uv = True

        # Map material slot -> zone index
        slot_zones = []
        for slot in obj.material_slots:
            z = _classify_zone_from_mat(slot.material.name) if slot.material else None
            slot_zones.append(zone_names.index(z) if z in zone_names else -1)

        v_map = [bm.verts.new(v.co) for v in me.vertices]
        for poly in me.polygons:
            verts = [v_map[vi] for vi in poly.vertices]
            try:
                f = bm.faces.new(verts)
            except ValueError:
                continue
            zid = slot_zones[poly.material_index] if poly.material_index < len(slot_zones) else -1
            f[zone_layer] = zid
            if src_uv is not None:
                for loop, li in zip(f.loops, poly.loop_indices):
                    u, v = src_uv[li].uv
                    loop[uv_layer].uv = (float(u), float(v))
        eval_obj.to_mesh_clear()

    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bm.to_mesh(merged)
    bm.free()

    obj = bpy.data.objects.new(enemy_id, merged)
    bpy.context.scene.collection.objects.link(obj)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)

    # Decimate cleanly if above triangle cap
    max_tris = min(int(recipe.get("max_tris", 4800)), MAX_TOTAL_TRIS)
    for _ in range(4):
        cur_tris = len(obj.data.polygons)
        if cur_tris <= max_tris:
            break
        ratio = max(0.05, (max_tris / float(cur_tris)) * 0.94)
        mod = obj.modifiers.new("DecimateCap", "DECIMATE")
        mod.decimate_type = "COLLAPSE"
        mod.ratio = ratio
        mod.use_collapse_triangulate = True
        bpy.ops.object.modifier_apply(modifier=mod.name)

    # Extract geometry arrays
    me = obj.data
    me.calc_loop_triangles()
    verts_raw = np.array([v.co[:] for v in me.vertices], dtype=np.float64)

    # Orientation: apply explicit rotate_deg / yaw_deg / flip_forward
    rot_deg = recipe.get("rotate_deg") or [0.0, 0.0, 0.0]
    yaw_deg = float(recipe.get("yaw_deg", 0.0))
    if recipe.get("flip_forward"):
        yaw_deg += 180.0
    R = _rot_matrix_xyz((rot_deg[0], rot_deg[1], rot_deg[2] + yaw_deg))
    verts_raw = verts_raw @ R.T

    # Normalize to target_height_m and ground z = 0 (or floating_z_m)
    lo = verts_raw.min(axis=0)
    hi = verts_raw.max(axis=0)
    cur_h = max(float(hi[2] - lo[2]), 1e-4)
    target_h = float(recipe.get("target_height_m", 1.75))
    floating = bool(recipe.get("floating", False))
    floating_z = float(recipe.get("floating_z_m", 0.28)) if floating else 0.0

    scale = target_h / cur_h
    cx = 0.5 * (lo[0] + hi[0])
    cy = 0.5 * (lo[1] + hi[1])
    verts_norm = np.empty_like(verts_raw)
    verts_norm[:, 0] = (verts_raw[:, 0] - cx) * scale
    verts_norm[:, 1] = (verts_raw[:, 1] - cy) * scale
    verts_norm[:, 2] = (verts_raw[:, 2] - lo[2]) * scale + floating_z

    # Build unrolled-by-UV vertex buffer so seams stay crisp
    uv_data = me.uv_layers.active.data if me.uv_layers.active else None
    use_source_skin = (src_tex_rgba is not None) and has_source_uv and (uv_data is not None)

    bm2 = bmesh.new()
    bm2.from_mesh(me)
    z_layer = bm2.faces.layers.int.get("zone_id")
    face_zones = [f[z_layer] if z_layer is not None else -1 for f in bm2.faces]
    bm2.free()

    # Build triangle & UV lists
    n_lt = len(me.loop_triangles)
    tri_v_idx = np.empty((n_lt, 3), dtype=np.int32)
    tri_uv = np.empty((n_lt, 3, 2), dtype=np.float32)
    v_lo = verts_norm.min(axis=0)
    v_span = np.maximum(verts_norm.max(axis=0) - v_lo, 1e-4)

    for ti, lt in enumerate(me.loop_triangles):
        v_ids = lt.vertices
        tri_v_idx[ti] = v_ids
        if use_source_skin and uv_data is not None:
            for k, li in enumerate(lt.loops):
                u, v = uv_data[li].uv
                tri_uv[ti, k] = (float(u), 1.0 - float(v))
        else:
            # Smart box projection into 4-zone enemy atlas
            p0, p1, p2 = verts_norm[v_ids[0]], verts_norm[v_ids[1]], verts_norm[v_ids[2]]
            fn = np.cross(p1 - p0, p2 - p0)
            an = np.abs(fn)
            z_id = face_zones[lt.polygon_index] if lt.polygon_index < len(face_zones) else -1
            if z_id < 0:
                fc = (p0 + p1 + p2) / 3.0
                h_rel = (fc[2] - v_lo[2]) / v_span[2]
                if h_rel > 0.86 and fc[0] > 0.12 * v_span[0]:
                    z_id = 3  # weak_accent / eyes / maw
                elif abs(fc[1]) > 0.34 * v_span[1] and h_rel > 0.35:
                    z_id = 2  # bone_horn / claws / extremities
                elif 0.25 < h_rel < 0.72 and an[0] > an[2]:
                    z_id = 1  # secondary / armor / apron
                else:
                    z_id = 0  # primary
            z_name = zone_names[z_id % 4]
            for k, vi in enumerate(v_ids):
                pt = (verts_norm[vi] - v_lo) / v_span
                if an[2] >= an[0] and an[2] >= an[1]:
                    raw_uv = (pt[0], pt[1])
                elif an[0] >= an[1]:
                    raw_uv = (pt[1], 1.0 - pt[2])
                else:
                    raw_uv = (pt[0], 1.0 - pt[2])
                u0, u1, v0, v1 = ATLAS_ZONES[z_name]
                tri_uv[ti, k] = (
                    u0 + max(0.0, min(1.0, float(raw_uv[0]))) * (u1 - u0),
                    v0 + max(0.0, min(1.0, float(raw_uv[1]))) * (v1 - v0),
                )

    # Deduplicate (orig_vert_idx, quantized_uv) pairs
    v_keys: dict[tuple[int, int, int], int] = {}
    orig_v_for_new: list[int] = []
    uv_list: list[tuple[float, float]] = []
    out_tris = np.empty((n_lt, 3), dtype=np.int32)
    for ti in range(n_lt):
        for k in range(3):
            vi = int(tri_v_idx[ti, k])
            u, v = float(tri_uv[ti, k, 0]), float(tri_uv[ti, k, 1])
            key = (vi, int(round(u * 2048)), int(round(v * 2048)))
            idx = v_keys.get(key)
            if idx is None:
                idx = len(orig_v_for_new)
                v_keys[key] = idx
                orig_v_for_new.append(vi)
                uv_list.append((u, v))
            out_tris[ti, k] = idx

    orig_map = np.array(orig_v_for_new, dtype=np.int32)
    uv_arr = np.array(uv_list, dtype=np.float32)
    rest_v = verts_norm[orig_map].astype(np.float32)

    # Author or grade TGA skin
    if use_source_skin and src_tex_rgba is not None:
        skin_rgba = grade_source_texture(
            src_tex_rgba,
            finish=primary,
            palette_override=pal,
            blend=float(recipe.get("grade_blend", 0.28)),
            seed=seed,
            target_size=512,
        )
    else:
        skin_rgba = author_enemy_atlas(
            primary_finish=primary,
            secondary_finish=secondary,
            bone_finish=bone,
            accent_finish=accent,
            palette_override=pal,
            seed=seed,
            size=512,
        )
    _, shader_rel = save_hashed_tga(out_dir / "skins", skin_rgba, prefix=enemy_id[:16])

    # Bake 36 frames of organic vertex-weighted animation + tags
    attack_style = str(recipe.get("attack_style") or "lunge_bite")
    frames_pn: list[tuple[np.ndarray, np.ndarray]] = []
    eye3 = np.eye(3, dtype=np.float64)
    zero3 = np.zeros(3, dtype=np.float64)
    tag_head_f, tag_weak_f, tag_weap_f = [], [], []

    for f in range(NUM_FRAMES):
        pos_f, head_m, weak_m, weap_m = _deform_3d_organic(
            rest_v, f, attack_style=attack_style, floating=floating
        )
        norm_f = compute_vertex_normals(pos_f, out_tris)
        frames_pn.append((pos_f, norm_f))
        tag_head_f.append((head_m, eye3))
        tag_weak_f.append((weak_m, eye3))
        tag_weap_f.append((weap_m, eye3))

    tags = [
        ("tag_origin", [(zero3, eye3)] * NUM_FRAMES),
        ("tag_head", tag_head_f),
        ("tag_weakpoint", tag_weak_f),
        ("tag_weapon", tag_weap_f),
    ]
    md3_path = out_dir / "models" / f"{enemy_id}.md3"
    summary = write_md3(
        md3_path,
        surfaces=[("enemy_body", shader_rel, uv_arr, out_tris, frames_pn)],
        tags=tags,
        num_frames=NUM_FRAMES,
        frame_names=FRAME_NAMES,
        auto_split=True,
    )
    return summary, md3_path, shader_rel


# ---------------------------------------------------------------------------
# Path B: Declarative Articulated BMesh Creature Builder (`sculpt_from_2d`)
# ---------------------------------------------------------------------------

def _bmesh_swept_tube(
    points: list[list[float]],
    radii: list[float],
    sides: int = 8,
    cap_start: bool = True,
    cap_end: bool = True,
    segmented: float = 0.0,
    ridge_amp: float = 0.0,
) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    """Build a smooth tapered organic swept tube along 3D control points with cylindrical UVs."""
    pts = [np.asarray(p, dtype=np.float64) for p in points]
    n_rings = len(pts)
    if n_rings < 2:
        pts = [np.array([0.0, 0.0, 0.0]), np.array([0.0, 0.0, 0.25])]
        n_rings = 2
    if len(radii) < n_rings:
        r0 = float(radii[0]) if radii else 0.08
        r1 = float(radii[-1]) if len(radii) > 1 else r0 * 0.35
        radii = [r0 + (r1 - r0) * (i / max(n_rings - 1, 1)) for i in range(n_rings)]

    verts: list[np.ndarray] = []
    uvs: list[tuple[float, float]] = []
    tris: list[tuple[int, int, int]] = []

    # Build stable parallel-transport frames along curve
    prev_n = None
    for i in range(n_rings):
        if i == 0:
            t = pts[1] - pts[0]
        elif i == n_rings - 1:
            t = pts[-1] - pts[-2]
        else:
            t = pts[i + 1] - pts[i - 1]
        tl = np.linalg.norm(t)
        t = t / tl if tl > 1e-8 else np.array([0.0, 0.0, 1.0])

        if prev_n is None:
            ref = np.array([1.0, 0.0, 0.0]) if abs(t[0]) < 0.85 else np.array([0.0, 1.0, 0.0])
            n = np.cross(t, ref)
            n /= max(np.linalg.norm(n), 1e-8)
        else:
            n = prev_n - np.dot(prev_n, t) * t
            nl = np.linalg.norm(n)
            if nl < 1e-6:
                ref = np.array([0.0, 1.0, 0.0]) if abs(t[1]) < 0.85 else np.array([1.0, 0.0, 0.0])
                n = np.cross(t, ref)
                nl = max(np.linalg.norm(n), 1e-8)
            n /= nl
        b = np.cross(t, n)
        prev_n = n

        v_coord = i / max(n_rings - 1, 1)
        seg_mod = 1.0 + segmented * math.sin(i * math.pi) if segmented else 1.0
        r = max(float(radii[i]) * seg_mod, 0.002)

        for s in range(sides + 1):
            u_coord = s / float(sides)
            ang = u_coord * 2.0 * math.pi
            rr = r * (1.0 + ridge_amp * max(0.0, math.cos(ang)))
            offset = (math.cos(ang) * n + math.sin(ang) * b) * rr
            verts.append(pts[i] + offset)
            uvs.append((u_coord, v_coord))

    stride = sides + 1
    for i in range(n_rings - 1):
        for s in range(sides):
            a = i * stride + s
            b_idx = a + 1
            c = (i + 1) * stride + s
            d = c + 1
            tris.append((a, b_idx, d))
            tris.append((a, d, c))

    if cap_start:
        c0 = len(verts)
        verts.append(pts[0].copy())
        uvs.append((0.5, 0.0))
        for s in range(sides):
            tris.append((c0, s + 1, s))
    if cap_end:
        c1 = len(verts)
        verts.append(pts[-1].copy())
        uvs.append((0.5, 1.0))
        base = (n_rings - 1) * stride
        for s in range(sides):
            tris.append((c1, base + s, base + s + 1))

    return (
        np.array(verts, dtype=np.float64),
        np.array(uvs, dtype=np.float32),
        np.array(tris, dtype=np.int32),
    )


def _bmesh_sculpted_ellipsoid(
    radii: tuple[float, float, float],
    u_seg: int = 12,
    v_seg: int = 8,
    taper_z: float = 0.0,
    hunch_x: float = 0.0,
    flatten_bottom: float = 0.0,
    ribbed: float = 0.0,
) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    """Sculpted organic ellipsoid with optional taper, dorsal hunch, and rib ridges."""
    rx, ry, rz = [max(float(r), 0.005) for r in radii]
    verts: list[np.ndarray] = []
    uvs: list[tuple[float, float]] = []
    tris: list[tuple[int, int, int]] = []

    for j in range(v_seg + 1):
        v = j / float(v_seg)
        phi = (v - 0.5) * math.pi  # -pi/2 .. +pi/2
        cp = math.cos(phi)
        sp = math.sin(phi)
        taper = 1.0 + taper_z * sp
        rib = 1.0 + ribbed * math.sin(v * 6.0 * math.pi) * cp if ribbed else 1.0
        for i in range(u_seg + 1):
            u = i / float(u_seg)
            theta = u * 2.0 * math.pi
            x = rx * cp * math.cos(theta) * taper * rib + hunch_x * (sp * sp) * rx
            y = ry * cp * math.sin(theta) * taper * rib
            z = rz * sp
            if flatten_bottom > 0.0 and z < 0.0:
                z *= (1.0 - flatten_bottom)
            verts.append(np.array([x, y, z], dtype=np.float64))
            uvs.append((u, 1.0 - v))

    stride = u_seg + 1
    for j in range(v_seg):
        for i in range(u_seg):
            a = j * stride + i
            b = a + 1
            c = (j + 1) * stride + i
            d = c + 1
            if j > 0:
                tris.append((a, b, d))
            if j < v_seg - 1:
                tris.append((a, d, c))

    return (
        np.array(verts, dtype=np.float64),
        np.array(uvs, dtype=np.float32),
        np.array(tris, dtype=np.int32),
    )


def _bmesh_blade(
    length: float = 0.65, width: float = 0.14, thickness: float = 0.025, curve: float = 0.08
) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    """Build a beveled cleaver / scythe / bone-blade along +X with sharp edge toward -Z."""
    n = 6
    verts: list[np.ndarray] = []
    uvs: list[tuple[float, float]] = []
    tris: list[tuple[int, int, int]] = []
    # Cross section: spine top (+Z), right cheek (+Y), sharp edge (-Z), left cheek (-Y)
    for i in range(n + 1):
        t = i / float(n)
        x = t * length
        w_t = width * (0.75 + 0.45 * math.sin(t * math.pi * 0.85)) * (1.0 - 0.55 * (t ** 3))
        th_t = thickness * (1.0 - 0.65 * t)
        z_curve = -curve * (t * t)
        ring = [
            (x, 0.0, z_curve + 0.5 * w_t),
            (x, 0.5 * th_t, z_curve + 0.10 * w_t),
            (x, 0.0, z_curve - 0.5 * w_t),
            (x, -0.5 * th_t, z_curve + 0.10 * w_t),
            (x, 0.0, z_curve + 0.5 * w_t),
        ]
        for k, p in enumerate(ring):
            verts.append(np.array(p, dtype=np.float64))
            uvs.append((t, k / 4.0))

    stride = 5
    for i in range(n):
        for k in range(4):
            a = i * stride + k
            b = a + 1
            c = (i + 1) * stride + k
            d = c + 1
            tris.append((a, c, d))
            tris.append((a, d, b))

    # Tip & base caps
    tip_c = len(verts)
    verts.append(np.array([length * 1.04, 0.0, -curve - 0.10 * width]))
    uvs.append((1.0, 0.5))
    base_tip = n * stride
    for k in range(4):
        tris.append((base_tip + k, tip_c, base_tip + k + 1))

    return (
        np.array(verts, dtype=np.float64),
        np.array(uvs, dtype=np.float32),
        np.array(tris, dtype=np.int32),
    )


def _bmesh_jaw_with_teeth(
    radius_x: float = 0.18, radius_y: float = 0.15, height: float = 0.08, teeth_up: bool = True, num_teeth: int = 7
) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    """U-shaped arched jawbone with conical fangs along the bite rim."""
    # Jaw arch as a U-shaped swept tube
    pts = []
    rads = []
    n_arc = 9
    for i in range(n_arc):
        t = i / float(n_arc - 1)
        ang = (t - 0.5) * math.pi * 1.15
        pts.append([math.cos(ang) * radius_x, math.sin(ang) * radius_y, 0.0])
        rads.append(height * (0.42 + 0.18 * math.cos(ang)))
    v_all, uv_all, t_all = _bmesh_swept_tube(pts, rads, sides=6)

    # Add sharp conical teeth along the rim
    dir_z = 1.0 if teeth_up else -1.0
    v_chunks = [v_all]
    uv_chunks = [uv_all]
    t_chunks = [t_all]
    v_off = len(v_all)
    for ti in range(num_teeth):
        u = (ti + 0.5) / float(num_teeth)
        ang = (u - 0.5) * math.pi * 0.92
        bx = math.cos(ang) * radius_x * 0.96
        by = math.sin(ang) * radius_y * 0.96
        # Fangs longer near front corners
        fang = 1.45 if abs(abs(u - 0.5) - 0.25) < 0.12 else 0.95
        th = height * 0.72 * fang
        tr = height * 0.20 * fang
        tv, tuv, tt = _bmesh_swept_tube(
            [[bx, by, dir_z * height * 0.25], [bx + 0.015, by, dir_z * (height * 0.25 + th)]],
            [tr, 0.003],
            sides=5,
            cap_start=False,
            cap_end=True,
        )
        v_chunks.append(tv)
        uv_chunks.append(tuv)
        t_chunks.append(tt + v_off)
        v_off += len(tv)

    return np.vstack(v_chunks), np.vstack(uv_chunks), np.vstack(t_chunks)


def _bmesh_apron_sheet(
    width: float = 0.44, length: float = 0.68, curve_x: float = 0.10, thickness: float = 0.02
) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    """Curved organic apron/cloak/wing sheet with tattered bottom edge and thickness."""
    nx, nz = 6, 6
    front_v, front_uv = [], []
    back_v, back_uv = [], []
    for iz in range(nz + 1):
        vz = iz / float(nz)
        z = -vz * length
        # Slight flare & tatter at bottom
        w_z = width * (0.78 + 0.34 * vz)
        for ix in range(nx + 1):
            ux = ix / float(nx)
            y = (ux - 0.5) * w_z
            bow = curve_x * math.cos((ux - 0.5) * math.pi)
            tatter = -0.05 * length * (vz ** 2) * math.sin(ux * 5.0 * math.pi)
            front_v.append([bow + 0.5 * thickness, y, z + tatter])
            back_v.append([bow - 0.5 * thickness, y, z + tatter])
            front_uv.append((ux, vz))
            back_uv.append((ux, vz))

    verts = np.array(front_v + back_v, dtype=np.float64)
    uvs = np.array(front_uv + back_uv, dtype=np.float32)
    n_front = len(front_v)
    stride = nx + 1
    tris = []
    for iz in range(nz):
        for ix in range(nx):
            a = iz * stride + ix
            b = a + 1
            c = (iz + 1) * stride + ix
            d = c + 1
            tris.append((a, c, d))
            tris.append((a, d, b))
            # Back face reversed
            ba, bb, bc, bd = a + n_front, b + n_front, c + n_front, d + n_front
            tris.append((ba, bd, bc))
            tris.append((ba, bb, bd))
    return verts, uvs, np.array(tris, dtype=np.int32)


def _bmesh_hand_or_claw(
    palm_r: float = 0.075, finger_len: float = 0.16, num_digits: int = 4
) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    """Sculpted palm + splayed curved digits/claws extending along +X."""
    pv, puv, pt = _bmesh_sculpted_ellipsoid((palm_r * 1.15, palm_r, palm_r * 0.55), u_seg=8, v_seg=6)
    v_chunks, uv_chunks, t_chunks = [pv], [puv], [pt]
    v_off = len(pv)
    for i in range(num_digits):
        u = (i / max(num_digits - 1, 1)) - 0.5
        ang = u * 0.85
        sy = math.sin(ang) * palm_r * 0.9
        sx = math.cos(ang) * palm_r * 0.85
        pts = [
            [sx, sy, 0.0],
            [sx + finger_len * 0.55, sy + u * finger_len * 0.45, -finger_len * 0.08],
            [sx + finger_len, sy + u * finger_len * 0.58, -finger_len * 0.36],
        ]
        dv, duv, dt = _bmesh_swept_tube(pts, [palm_r * 0.28, palm_r * 0.20, 0.004], sides=5)
        v_chunks.append(dv)
        uv_chunks.append(duv)
        t_chunks.append(dt + v_off)
        v_off += len(dv)
    return np.vstack(v_chunks), np.vstack(uv_chunks), np.vstack(t_chunks)


def _bmesh_box_plate(size: tuple[float, float, float], bevel_amt: float = 0.15) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    """Beveled iron plate / boiler block using Blender BMesh bevel."""
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    sx, sy, sz = [max(float(s), 0.01) for s in size]
    for v in bm.verts:
        v.co.x *= sx
        v.co.y *= sy
        v.co.z *= sz
    if bevel_amt > 0.0:
        bmesh.ops.bevel(
            bm,
            geom=bm.edges[:],
            offset=min(sx, sy, sz) * bevel_amt,
            segments=2,
            affect="EDGES",
            clamp_overlap=True,
        )
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    verts = np.array([v.co[:] for v in bm.verts], dtype=np.float64)
    tris = np.array([[v.index for v in f.verts] for f in bm.faces], dtype=np.int32)
    bm.free()
    # Simple box UV
    lo = verts.min(axis=0)
    sp = np.maximum(verts.max(axis=0) - lo, 1e-4)
    uv = np.stack([(verts[:, 0] - lo[0]) / sp[0], 1.0 - (verts[:, 2] - lo[2]) / sp[2]], axis=1).astype(np.float32)
    return verts, uv, tris


def _build_part_geometry(part: dict[str, Any], rng: np.random.Generator) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    """Build local-space (verts, uv, tris) for a declarative creature part."""
    kind = str(part.get("kind", "torso")).lower()
    size = part.get("size") or part.get("radii") or [0.20, 0.18, 0.24]
    if isinstance(size, (int, float)):
        size = [float(size)] * 3
    sx, sy, sz = float(size[0]), float(size[1]), float(size[2])

    if kind in ("torso", "hunch", "gut", "pelvis", "head", "skull", "snout", "helm", "eye", "lure", "pustule", "orb", "core"):
        u_seg = int(part.get("u_seg", 12 if kind in ("torso", "hunch", "gut", "head", "skull") else 8))
        v_seg = int(part.get("v_seg", 8 if kind in ("torso", "hunch", "gut", "head", "skull") else 6))
        taper = float(part.get("taper_z", 0.18 if kind in ("torso", "hunch") else (-0.15 if kind == "gut" else 0.0)))
        hunch = float(part.get("hunch_x", 0.25 if kind == "hunch" else 0.0))
        flat = float(part.get("flatten_bottom", 0.25 if kind in ("skull", "snout") else 0.0))
        rib = float(part.get("ribbed", 0.0))
        v, uv, t = _bmesh_sculpted_ellipsoid((sx, sy, sz), u_seg, v_seg, taper, hunch, flat, rib)

    elif kind == "ribcage":
        # Spine + 4 pairs of curved ribs
        v_chunks, uv_chunks, t_chunks = [], [], []
        v_off = 0
        sv, suv, st = _bmesh_swept_tube(
            [[-sx * 0.65, 0.0, -sz], [-sx * 0.78, 0.0, 0.0], [-sx * 0.55, 0.0, sz]],
            [sx * 0.22, sx * 0.20, sx * 0.18],
            sides=6,
            segmented=0.18,
        )
        v_chunks.append(sv); uv_chunks.append(suv); t_chunks.append(st); v_off += len(sv)
        for ri in range(4):
            rz = -sz * 0.68 + ri * (sz * 1.36 / 3.0)
            rw = sy * (0.85 + 0.22 * math.sin(ri / 3.0 * math.pi))
            for side in (-1.0, 1.0):
                pts = [
                    [-sx * 0.65, side * 0.04, rz],
                    [0.0, side * rw, rz - sz * 0.06],
                    [sx * 0.78, side * rw * 0.45, rz - sz * 0.14],
                ]
                rv, ruv, rt = _bmesh_swept_tube(pts, [sx * 0.12, sx * 0.10, sx * 0.06], sides=5)
                v_chunks.append(rv); uv_chunks.append(ruv); t_chunks.append(rt + v_off); v_off += len(rv)
        v, uv, t = np.vstack(v_chunks), np.vstack(uv_chunks), np.vstack(t_chunks)

    elif kind in ("carapace", "shell"):
        v, uv, t = _bmesh_sculpted_ellipsoid((sx, sy, sz), u_seg=12, v_seg=8, taper_z=-0.20, flatten_bottom=0.55, ribbed=0.10)

    elif kind in ("jaw_upper", "jaw_lower"):
        v, uv, t = _bmesh_jaw_with_teeth(
            radius_x=sx,
            radius_y=sy,
            height=sz,
            teeth_up=(kind == "jaw_lower"),
            num_teeth=int(part.get("num_teeth", 7)),
        )

    elif kind in ("tube", "spine", "tail", "worm", "tentacle", "neck", "limb"):
        pts = part.get("points") or [[0.0, 0.0, 0.0], [sx * 0.5, 0.0, sz * 0.5], [sx, 0.0, sz]]
        rads = part.get("radii") or [float(part.get("r_start", sy)), float(part.get("r_end", sy * 0.45))]
        v, uv, t = _bmesh_swept_tube(
            pts,
            rads,
            sides=int(part.get("sides", 8)),
            segmented=float(part.get("segmented", 0.16 if kind in ("worm", "spine") else 0.0)),
            ridge_amp=float(part.get("ridge_amp", 0.18 if kind == "spine" else 0.0)),
        )

    elif kind in ("blade", "cleaver", "scythe"):
        v, uv, t = _bmesh_blade(
            length=float(part.get("length", sx)),
            width=float(part.get("width", sz)),
            thickness=float(part.get("thickness", sy)),
            curve=float(part.get("curve", 0.14 if kind == "scythe" else 0.03)),
        )

    elif kind in ("claw", "tusk", "horn", "spike", "tooth"):
        length = float(part.get("length", max(sx, sz)))
        r0 = float(part.get("r_start", sy * 0.45))
        curve = float(part.get("curve", 0.35 if kind in ("horn", "tusk", "claw") else 0.05))
        pts = [
            [0.0, 0.0, 0.0],
            [length * 0.45, 0.0, length * curve * 0.35],
            [length * 0.82, 0.0, length * curve * 0.85],
            [length, 0.0, length * curve * 1.15],
        ]
        v, uv, t = _bmesh_swept_tube(pts, [r0, r0 * 0.72, r0 * 0.35, 0.003], sides=6)

    elif kind in ("apron", "cloak", "wing", "fin", "frill"):
        v, uv, t = _bmesh_apron_sheet(
            width=sy * 2.0, length=sz * 2.0, curve_x=sx * 0.5, thickness=float(part.get("thickness", 0.018))
        )

    elif kind in ("hand", "foot", "hoof"):
        v, uv, t = _bmesh_hand_or_claw(
            palm_r=sy, finger_len=sx, num_digits=int(part.get("num_digits", 4 if kind == "hand" else 3))
        )

    elif kind in ("box_plate", "boiler", "piston"):
        if kind == "boiler":
            v, uv, t = _bmesh_swept_tube(
                [[0.0, 0.0, -sz], [0.0, 0.0, 0.0], [0.0, 0.0, sz]],
                [sx * 0.92, sx, sx * 0.92],
                sides=12,
            )
        else:
            v, uv, t = _bmesh_box_plate((sx * 2.0, sy * 2.0, sz * 2.0), bevel_amt=float(part.get("bevel", 0.14)))

    else:
        v, uv, t = _bmesh_sculpted_ellipsoid((sx, sy, sz), u_seg=10, v_seg=7)

    # Organic surface lumpiness (seeded per part)
    default_noise = 0.0 if kind in ("blade", "cleaver", "scythe", "box_plate", "boiler", "piston", "eye", "orb") else 0.014
    noise_amp = float(part.get("noise_amp", default_noise))
    if noise_amp > 0.0:
        nrm = compute_vertex_normals(v, t)
        disp = (
            np.sin(v[:, 0] * 21.0 + rng.uniform(0, 6.28))
            * np.cos(v[:, 1] * 19.0 + rng.uniform(0, 6.28))
            * np.sin(v[:, 2] * 23.0 + rng.uniform(0, 6.28))
        )
        v = v + nrm * (disp[:, None] * noise_amp)

    # Apply local scale
    sc = part.get("scale")
    if sc is not None:
        if isinstance(sc, (int, float)):
            v = v * float(sc)
        else:
            v = v * np.array(sc[:3], dtype=np.float64)

    # Map UVs into assigned 4-zone atlas quadrant
    zone = str(part.get("zone") or "primary")
    uv = _map_uv_to_zone(uv, zone)
    return v, uv, t


def _default_anim_for_role(role: str) -> dict[str, list[float]]:
    """Default expressive joint animation curves (degrees / metres) by semantic part role."""
    r = role.lower()
    if r == "pelvis":
        return {
            "idle_rot": [0, 1, 1], "tell_rot": [0, -5, -6], "strike_rot": [0, 6, 8], "stagger_rot": [0, -8, 4],
            "idle_pos": [0, 0, 0.012], "tell_pos": [-0.04, 0, 0.0], "strike_pos": [0.08, 0, -0.02], "stagger_pos": [-0.08, 0, -0.02],
        }
    if r == "torso":
        return {
            "idle_rot": [0, 3, 2], "tell_rot": [0, -14, -14], "strike_rot": [0, 18, 16], "stagger_rot": [0, -18, 8],
            "idle_pos": [0, 0, 0.015], "tell_pos": [-0.05, 0, 0.01], "strike_pos": [0.10, 0, -0.02], "stagger_pos": [-0.10, 0, -0.03],
        }
    if r == "head":
        return {
            "idle_rot": [4, 5, 8], "tell_rot": [0, -18, -6], "strike_rot": [0, 16, 4], "stagger_rot": [8, -24, -12],
        }
    if r == "jaw":
        return {
            "idle_rot": [0, 6, 0], "tell_rot": [0, 34, 0], "strike_rot": [0, 48, 0], "stagger_rot": [0, 22, 0],
        }
    if r == "arm_r":
        return {
            "idle_rot": [0, 6, 4], "tell_rot": [-22, -68, -18], "strike_rot": [14, -18, 28], "stagger_rot": [-15, -24, 15],
        }
    if r == "arm_l":
        return {
            "idle_rot": [0, -6, -4], "tell_rot": [18, -42, 16], "strike_rot": [-12, -14, -22], "stagger_rot": [12, -20, -14],
        }
    if r == "weapon":
        return {
            "idle_rot": [0, 4, 0], "tell_rot": [0, -40, -12], "strike_rot": [0, 28, 14], "stagger_rot": [0, -18, 12],
        }
    if r == "tail":
        return {
            "idle_rot": [0, 6, 18], "tell_rot": [0, 24, -28], "strike_rot": [0, -18, 34], "stagger_rot": [0, -20, -24],
        }
    if r == "tentacle":
        return {
            "idle_rot": [10, 12, 14], "tell_rot": [-18, -28, -20], "strike_rot": [16, 38, 22], "stagger_rot": [-22, -16, 18],
        }
    if r == "leg_r":
        return {
            "idle_rot": [0, 0, 0], "tell_rot": [0, -8, 0], "strike_rot": [0, 12, 0], "stagger_rot": [0, -14, 0],
        }
    if r == "leg_l":
        return {
            "idle_rot": [0, 0, 0], "tell_rot": [0, 8, 0], "strike_rot": [0, -10, 0], "stagger_rot": [0, 10, 0],
        }
    return {"idle_rot": [0, 2, 0], "tell_rot": [0, -6, 0], "strike_rot": [0, 8, 0], "stagger_rot": [0, -10, 0]}


def _archetype_parts(archetype: str, recipe: dict[str, Any]) -> list[dict[str, Any]]:
    """Generate a rich, articulated horror anatomy tree for one of 8 archetypes."""
    a = archetype.lower()
    if a == "quadruped_stalker":
        return [
            {"id": "pelvis", "kind": "torso", "role": "torso", "pos": [-0.22, 0, 0.56], "size": [0.24, 0.17, 0.17], "zone": "primary"},
            {"id": "chest", "parent": "pelvis", "kind": "hunch", "role": "torso", "pos": [0.34, 0, 0.06], "size": [0.28, 0.21, 0.22], "ribbed": 0.07, "zone": "primary"},
            {"id": "spine_ridge", "parent": "chest", "kind": "spine", "pos": [-0.08, 0, 0.18], "points": [[-0.30, 0, -0.04], [-0.08, 0, 0.05], [0.16, 0, 0.02]], "radii": [0.05, 0.07, 0.04], "zone": "bone_horn"},
            {"id": "neck", "parent": "chest", "kind": "neck", "role": "head", "pos": [0.22, 0, 0.08], "points": [[0, 0, 0], [0.16, 0, 0.08], [0.26, 0, 0.04]], "radii": [0.11, 0.09, 0.08], "zone": "primary"},
            {"id": "head", "parent": "neck", "kind": "skull", "role": "head", "pos": [0.28, 0, 0.04], "size": [0.20, 0.14, 0.13], "zone": "bone_horn"},
            {"id": "jaw_l", "parent": "head", "kind": "jaw_lower", "role": "jaw", "pos": [0.04, 0, -0.07], "size": [0.16, 0.11, 0.06], "zone": "bone_horn"},
            {"id": "tusk", "parent": "head", "kind": "tusk", "pos": [0.10, 0.10, -0.02], "length": 0.22, "r_start": 0.032, "curve": 0.55, "mirror_y": True, "zone": "bone_horn"},
            {"id": "eye", "parent": "head", "kind": "eye", "role": "weakpoint", "pos": [0.10, 0.08, 0.05], "size": [0.032, 0.032, 0.032], "mirror_y": True, "zone": "weak_accent"},
            {"id": "front_leg", "parent": "chest", "kind": "limb", "role": "arm_r", "pos": [0.10, -0.18, -0.08], "points": [[0, 0, 0], [0.06, -0.02, -0.26], [0.02, 0, -0.52]], "radii": [0.075, 0.055, 0.042], "mirror_y": True, "zone": "secondary"},
            {"id": "hind_leg", "parent": "pelvis", "kind": "limb", "role": "leg_r", "pos": [-0.08, -0.16, -0.06], "points": [[0, 0, 0], [-0.10, -0.02, -0.24], [-0.02, 0, -0.48]], "radii": [0.082, 0.055, 0.042], "mirror_y": True, "zone": "secondary"},
            {"id": "tail", "parent": "pelvis", "kind": "tail", "role": "tail", "pos": [-0.22, 0, 0.04], "points": [[0, 0, 0], [-0.24, 0, 0.08], [-0.46, 0, 0.22], [-0.60, 0, 0.14]], "radii": [0.055, 0.042, 0.028, 0.010], "zone": "primary"},
        ]

    if a == "serpent_worm":
        return [
            {"id": "base_coil", "kind": "worm", "role": "torso", "pos": [0, 0, 0.14], "points": [[-0.45, -0.22, 0.0], [-0.22, 0.24, 0.04], [0.10, 0.18, 0.12], [0.0, 0.0, 0.34]], "radii": [0.10, 0.14, 0.16, 0.17], "segmented": 0.20, "zone": "primary"},
            {"id": "mid_body", "parent": "base_coil", "kind": "worm", "role": "torso", "pos": [0.0, 0.0, 0.34], "points": [[0, 0, 0], [-0.08, 0, 0.30], [0.06, 0, 0.62]], "radii": [0.16, 0.15, 0.13], "segmented": 0.22, "zone": "primary"},
            {"id": "hood", "parent": "mid_body", "kind": "frill", "pos": [0.02, 0.0, 0.56], "rot_deg": [0, -25, 0], "size": [0.12, 0.28, 0.22], "zone": "secondary"},
            {"id": "head", "parent": "mid_body", "kind": "head", "role": "head", "pos": [0.12, 0, 0.68], "size": [0.22, 0.16, 0.15], "zone": "primary"},
            {"id": "maw", "parent": "head", "kind": "jaw_lower", "role": "jaw", "pos": [0.06, 0, -0.06], "size": [0.19, 0.14, 0.07], "zone": "bone_horn"},
            {"id": "mandible", "parent": "head", "kind": "claw", "role": "weapon", "pos": [0.14, -0.11, -0.02], "length": 0.26, "r_start": 0.038, "curve": 0.45, "mirror_y": True, "zone": "bone_horn"},
            {"id": "throat_sac", "parent": "mid_body", "kind": "orb", "role": "weakpoint", "pos": [0.14, 0, 0.44], "size": [0.11, 0.10, 0.14], "zone": "weak_accent"},
        ]

    if a == "floating_horror":
        return [
            {"id": "bell", "kind": "hunch", "role": "torso", "pos": [0, 0, 1.05], "size": [0.28, 0.26, 0.32], "ribbed": 0.08, "zone": "primary"},
            {"id": "crown", "parent": "bell", "kind": "carapace", "pos": [-0.02, 0, 0.20], "size": [0.30, 0.28, 0.16], "zone": "secondary"},
            {"id": "head", "parent": "bell", "kind": "skull", "role": "head", "pos": [0.18, 0, -0.04], "size": [0.19, 0.16, 0.18], "zone": "bone_horn"},
            {"id": "jaw", "parent": "head", "kind": "jaw_lower", "role": "jaw", "pos": [0.04, 0, -0.10], "size": [0.16, 0.13, 0.07], "zone": "bone_horn"},
            {"id": "lure_stalk", "parent": "bell", "kind": "tentacle", "role": "weapon", "pos": [0.10, 0, 0.26], "points": [[0, 0, 0], [0.18, 0, 0.22], [0.42, 0, 0.12]], "radii": [0.032, 0.022, 0.016], "zone": "secondary"},
            {"id": "lure_orb", "parent": "lure_stalk", "kind": "lure", "role": "weakpoint", "pos": [0.44, 0, 0.10], "size": [0.085, 0.085, 0.085], "zone": "weak_accent"},
            {"id": "tent_front", "parent": "bell", "kind": "tentacle", "role": "tentacle", "pos": [0.08, -0.16, -0.22], "points": [[0, 0, 0], [0.14, -0.06, -0.28], [0.24, -0.10, -0.58]], "radii": [0.055, 0.036, 0.012], "mirror_y": True, "zone": "primary"},
            {"id": "tent_rear", "parent": "bell", "kind": "tentacle", "role": "tail", "pos": [-0.14, -0.12, -0.20], "points": [[0, 0, 0], [-0.14, -0.06, -0.28], [-0.22, -0.04, -0.62]], "radii": [0.050, 0.032, 0.010], "mirror_y": True, "zone": "primary"},
        ]

    if a == "arachnid_carapace":
        return [
            {"id": "abdomen", "kind": "carapace", "role": "torso", "pos": [-0.30, 0, 0.44], "size": [0.34, 0.28, 0.24], "zone": "secondary"},
            {"id": "thorax", "parent": "abdomen", "kind": "carapace", "role": "torso", "pos": [0.36, 0, -0.04], "size": [0.24, 0.22, 0.18], "zone": "primary"},
            {"id": "head", "parent": "thorax", "kind": "skull", "role": "head", "pos": [0.22, 0, -0.02], "size": [0.15, 0.16, 0.12], "zone": "secondary"},
            {"id": "pincer", "parent": "head", "kind": "claw", "role": "weapon", "pos": [0.10, -0.14, -0.02], "length": 0.34, "r_start": 0.052, "curve": 0.38, "mirror_y": True, "zone": "bone_horn"},
            {"id": "eye_cluster", "parent": "head", "kind": "eye", "role": "weakpoint", "pos": [0.13, 0.06, 0.05], "size": [0.038, 0.038, 0.038], "mirror_y": True, "zone": "weak_accent"},
            {"id": "leg_f", "parent": "thorax", "kind": "limb", "role": "arm_r", "pos": [0.12, -0.20, -0.02], "points": [[0, 0, 0], [0.18, -0.22, 0.16], [0.28, -0.34, -0.38]], "radii": [0.048, 0.036, 0.014], "mirror_y": True, "zone": "secondary"},
            {"id": "leg_m", "parent": "thorax", "kind": "limb", "role": "leg_r", "pos": [-0.02, -0.22, -0.02], "points": [[0, 0, 0], [0.0, -0.28, 0.18], [0.0, -0.40, -0.38]], "radii": [0.048, 0.036, 0.014], "mirror_y": True, "zone": "secondary"},
            {"id": "leg_r", "parent": "abdomen", "kind": "limb", "role": "leg_l", "pos": [-0.08, -0.24, -0.04], "points": [[0, 0, 0], [-0.18, -0.24, 0.16], [-0.26, -0.36, -0.38]], "radii": [0.052, 0.038, 0.016], "mirror_y": True, "zone": "secondary"},
        ]

    if a == "construct_bot":
        return [
            {"id": "pelvis", "kind": "box_plate", "role": "pelvis", "pos": [0, 0, 0.72], "size": [0.16, 0.22, 0.10], "zone": "secondary"},
            {"id": "boiler", "parent": "pelvis", "kind": "boiler", "role": "torso", "pos": [0.02, 0, 0.34], "size": [0.26, 0.26, 0.26], "zone": "primary"},
            {"id": "furnace_core", "parent": "boiler", "kind": "core", "role": "weakpoint", "pos": [0.22, 0, 0.02], "size": [0.11, 0.12, 0.12], "zone": "weak_accent"},
            {"id": "pauldron", "parent": "boiler", "kind": "box_plate", "pos": [0.0, -0.30, 0.18], "size": [0.16, 0.12, 0.12], "mirror_y": True, "zone": "secondary"},
            {"id": "head", "parent": "boiler", "kind": "box_plate", "role": "head", "pos": [0.04, 0, 0.36], "size": [0.14, 0.14, 0.14], "zone": "secondary"},
            {"id": "optic", "parent": "head", "kind": "eye", "pos": [0.14, 0, 0.02], "size": [0.05, 0.05, 0.05], "zone": "weak_accent"},
            {"id": "arm_r", "parent": "boiler", "kind": "limb", "role": "arm_r", "pos": [0.02, -0.32, 0.12], "points": [[0, 0, 0], [0.08, -0.06, -0.26], [0.28, -0.04, -0.34]], "radii": [0.075, 0.062, 0.055], "zone": "secondary"},
            {"id": "blade_r", "parent": "arm_r", "kind": "cleaver", "role": "weapon", "pos": [0.28, -0.04, -0.34], "length": 0.58, "width": 0.16, "thickness": 0.028, "zone": "bone_horn"},
            {"id": "arm_l", "parent": "boiler", "kind": "limb", "role": "arm_l", "pos": [0.02, 0.32, 0.12], "points": [[0, 0, 0], [0.06, 0.06, -0.26], [0.24, 0.04, -0.34]], "radii": [0.075, 0.062, 0.055], "zone": "secondary"},
            {"id": "claw_l", "parent": "arm_l", "kind": "hand", "pos": [0.24, 0.04, -0.34], "size": [0.18, 0.08, 0.06], "zone": "bone_horn"},
            {"id": "leg", "parent": "pelvis", "kind": "limb", "role": "leg_r", "pos": [0, -0.18, -0.04], "points": [[0, 0, 0], [0.04, -0.02, -0.34], [0.02, -0.02, -0.68]], "radii": [0.085, 0.068, 0.080], "mirror_y": True, "zone": "secondary"},
        ]

    if a == "toad_bloater":
        return [
            {"id": "body", "kind": "gut", "role": "torso", "pos": [-0.04, 0, 0.38], "size": [0.42, 0.38, 0.30], "zone": "primary"},
            {"id": "throat_sac", "parent": "body", "kind": "orb", "role": "weakpoint", "pos": [0.30, 0, -0.06], "size": [0.22, 0.24, 0.18], "zone": "weak_accent"},
            {"id": "head", "parent": "body", "kind": "head", "role": "head", "pos": [0.26, 0, 0.14], "size": [0.26, 0.28, 0.15], "zone": "primary"},
            {"id": "jaw", "parent": "head", "kind": "jaw_lower", "role": "jaw", "pos": [0.08, 0, -0.08], "size": [0.22, 0.22, 0.07], "zone": "bone_horn"},
            {"id": "eye", "parent": "head", "kind": "eye", "pos": [0.12, 0.17, 0.12], "size": [0.065, 0.065, 0.065], "mirror_y": True, "zone": "weak_accent"},
            {"id": "pustule", "parent": "body", "kind": "pustule", "pos": [-0.14, 0.18, 0.24], "size": [0.09, 0.09, 0.07], "mirror_y": True, "zone": "secondary"},
            {"id": "front_arm", "parent": "body", "kind": "limb", "role": "arm_r", "pos": [0.18, -0.34, -0.08], "points": [[0, 0, 0], [0.12, -0.08, -0.14], [0.18, -0.04, -0.28]], "radii": [0.09, 0.07, 0.055], "mirror_y": True, "zone": "primary"},
            {"id": "hind_leg", "parent": "body", "kind": "limb", "role": "leg_r", "pos": [-0.22, -0.34, -0.08], "points": [[0, 0, 0], [-0.14, -0.10, -0.10], [-0.04, -0.08, -0.28]], "radii": [0.11, 0.08, 0.06], "mirror_y": True, "zone": "secondary"},
        ]

    if a == "many_headed":
        return [
            {"id": "pelvis", "kind": "torso", "role": "pelvis", "pos": [0, 0, 0.78], "size": [0.22, 0.26, 0.18], "zone": "primary"},
            {"id": "chest", "parent": "pelvis", "kind": "ribcage", "role": "torso", "pos": [0.04, 0, 0.34], "size": [0.28, 0.32, 0.28], "zone": "bone_horn"},
            {"id": "heart", "parent": "chest", "kind": "core", "role": "weakpoint", "pos": [0.12, 0, 0.02], "size": [0.12, 0.11, 0.14], "zone": "weak_accent"},
            {"id": "neck_c", "parent": "chest", "kind": "neck", "role": "head", "pos": [0.06, 0, 0.26], "points": [[0, 0, 0], [0.08, 0, 0.24], [0.18, 0, 0.42]], "radii": [0.09, 0.075, 0.065], "zone": "primary"},
            {"id": "head_c", "parent": "neck_c", "kind": "skull", "role": "head", "pos": [0.20, 0, 0.44], "size": [0.16, 0.13, 0.14], "zone": "bone_horn"},
            {"id": "jaw_c", "parent": "head_c", "kind": "jaw_lower", "role": "jaw", "pos": [0.04, 0, -0.07], "size": [0.13, 0.10, 0.05], "zone": "bone_horn"},
            {"id": "neck_s", "parent": "chest", "kind": "neck", "role": "tentacle", "pos": [0.02, -0.22, 0.20], "points": [[0, 0, 0], [0.06, -0.14, 0.20], [0.20, -0.20, 0.32]], "radii": [0.075, 0.06, 0.05], "mirror_y": True, "zone": "primary"},
            {"id": "head_s", "parent": "neck_s", "kind": "skull", "role": "head", "pos": [0.22, -0.20, 0.34], "size": [0.13, 0.11, 0.11], "mirror_y": True, "zone": "bone_horn"},
            {"id": "arm_r", "parent": "chest", "kind": "limb", "role": "arm_r", "pos": [0.02, -0.34, 0.14], "points": [[0, 0, 0], [0.08, -0.10, -0.28], [0.26, -0.08, -0.44]], "radii": [0.08, 0.065, 0.055], "zone": "primary"},
            {"id": "hand_r", "parent": "arm_r", "kind": "hand", "role": "weapon", "pos": [0.26, -0.08, -0.44], "size": [0.26, 0.10, 0.07], "num_digits": 5, "zone": "bone_horn"},
            {"id": "arm_l", "parent": "chest", "kind": "limb", "role": "arm_l", "pos": [0.02, 0.34, 0.14], "points": [[0, 0, 0], [0.06, 0.08, -0.28], [0.22, 0.06, -0.40]], "radii": [0.08, 0.065, 0.055], "zone": "primary"},
            {"id": "blade_l", "parent": "arm_l", "kind": "scythe", "pos": [0.22, 0.06, -0.40], "length": 0.56, "width": 0.14, "thickness": 0.024, "zone": "bone_horn"},
            {"id": "leg", "parent": "pelvis", "kind": "limb", "role": "leg_r", "pos": [0, -0.16, -0.06], "points": [[0, 0, 0], [0.04, -0.04, -0.36], [0.0, -0.04, -0.72]], "radii": [0.10, 0.075, 0.065], "mirror_y": True, "zone": "secondary"},
        ]

    # Default: biped_brute (hunched butcher / infirmary warden / husk)
    return [
        {"id": "pelvis", "kind": "torso", "role": "pelvis", "pos": [0, 0, 0.78], "size": [0.20, 0.24, 0.16], "zone": "secondary"},
        {"id": "torso", "parent": "pelvis", "kind": "hunch", "role": "torso", "pos": [0.04, 0, 0.32], "size": [0.26, 0.30, 0.30], "ribbed": 0.06, "zone": "primary"},
        {"id": "apron", "parent": "torso", "kind": "apron", "pos": [0.18, 0, 0.10], "size": [0.16, 0.24, 0.36], "zone": "secondary"},
        {"id": "head", "parent": "torso", "kind": "skull", "role": "head", "pos": [0.14, 0, 0.34], "size": [0.17, 0.14, 0.16], "zone": "bone_horn"},
        {"id": "jaw", "parent": "head", "kind": "jaw_lower", "role": "jaw", "pos": [0.04, 0, -0.08], "size": [0.14, 0.11, 0.06], "zone": "bone_horn"},
        {"id": "eye", "parent": "head", "kind": "eye", "role": "weakpoint", "pos": [0.13, 0.06, 0.03], "size": [0.032, 0.032, 0.032], "mirror_y": True, "zone": "weak_accent"},
        {"id": "horn", "parent": "head", "kind": "horn", "pos": [0.02, 0.09, 0.12], "length": 0.20, "r_start": 0.030, "curve": 0.45, "mirror_y": True, "zone": "bone_horn"},
        {"id": "arm_r", "parent": "torso", "kind": "limb", "role": "arm_r", "pos": [0.02, -0.32, 0.16], "points": [[0, 0, 0], [0.08, -0.06, -0.28], [0.24, -0.04, -0.40]], "radii": [0.085, 0.068, 0.056], "zone": "primary"},
        {"id": "cleaver", "parent": "arm_r", "kind": "cleaver", "role": "weapon", "pos": [0.24, -0.04, -0.40], "length": 0.62, "width": 0.18, "thickness": 0.026, "zone": "bone_horn"},
        {"id": "arm_l", "parent": "torso", "kind": "limb", "role": "arm_l", "pos": [0.02, 0.32, 0.16], "points": [[0, 0, 0], [0.06, 0.06, -0.26], [0.20, 0.04, -0.38]], "radii": [0.082, 0.065, 0.052], "zone": "primary"},
        {"id": "claw_l", "parent": "arm_l", "kind": "hand", "pos": [0.20, 0.04, -0.38], "size": [0.18, 0.08, 0.06], "zone": "bone_horn"},
        {"id": "leg", "parent": "pelvis", "kind": "limb", "role": "leg_r", "pos": [0, -0.15, -0.06], "points": [[0, 0, 0], [0.04, -0.02, -0.36], [0.02, -0.02, -0.72]], "radii": [0.095, 0.072, 0.062], "mirror_y": True, "zone": "secondary"},
    ]


def _expand_mirrored_parts(raw_parts: list[dict[str, Any]]) -> list[dict[str, Any]]:
    """Expand any part with `mirror_y: true` into `<id>_R` and `<id>_L` twins."""
    expanded: list[dict[str, Any]] = []
    mirrored_ids: set[str] = set()
    for p in raw_parts:
        pid = str(p["id"])
        if p.get("mirror_y"):
            mirrored_ids.add(pid)
            for side_tag, sign in (("R", -1.0), ("L", 1.0)):
                cp = json.loads(json.dumps(p))
                cp["id"] = f"{pid}_{side_tag}"
                cp["mirror_y"] = False
                if cp.get("parent") in mirrored_ids:
                    cp["parent"] = f"{cp['parent']}_{side_tag}"
                pos = list(cp.get("pos", [0, 0, 0]))
                pos[1] = abs(float(pos[1])) * sign
                cp["pos"] = pos
                if "points" in cp:
                    cp["points"] = [[pt[0], abs(float(pt[1])) * sign if pt[1] != 0 else 0.0, pt[2]] for pt in cp["points"]]
                rot = list(cp.get("rot_deg", [0, 0, 0]))
                rot[0] = float(rot[0]) * (-sign)
                rot[2] = float(rot[2]) * (-sign)
                cp["rot_deg"] = rot
                role = str(cp.get("role", ""))
                if role.endswith("_r") and side_tag == "L":
                    cp["role"] = role[:-2] + "_l"
                elif role.endswith("_l") and side_tag == "R":
                    cp["role"] = role[:-2] + "_r"
                expanded.append(cp)
        else:
            expanded.append(json.loads(json.dumps(p)))
    return expanded


def _eval_part_transform(part: dict[str, Any], frame_idx: int) -> tuple[np.ndarray, np.ndarray]:
    """Compute local (R_3x3, t_3) for a part at frame_idx."""
    base_pos = np.array(part.get("pos", [0.0, 0.0, 0.0]), dtype=np.float64)
    base_rot = np.array(part.get("rot_deg", [0.0, 0.0, 0.0]), dtype=np.float64)
    anim = part.get("anim") or _default_anim_for_role(str(part.get("role", "")))

    fw = frame_weights(frame_idx)
    d_rot = np.zeros(3, dtype=np.float64)
    d_pos = np.zeros(3, dtype=np.float64)
    for k, w in (("idle", fw["idle_s"]), ("tell", fw["tell"]), ("strike", fw["strike"]), ("stagger", fw["stagger"])):
        if f"{k}_rot" in anim:
            d_rot += np.array(anim[f"{k}_rot"], dtype=np.float64) * w
        if f"{k}_pos" in anim:
            d_pos += np.array(anim[f"{k}_pos"], dtype=np.float64) * w

    R = _rot_matrix_xyz(tuple(base_rot + d_rot))
    t = base_pos + d_pos
    return R, t


def build_from_sculpt_2d(
    recipe: dict[str, Any], out_dir: Path
) -> tuple[dict[str, Any], Path, str]:
    """Path B: Articulated declarative BMesh creature builder -> 36-frame MD3 + TGA."""
    _clear_scene()
    enemy_id = str(recipe["id"])
    seed = _stable_seed(enemy_id)
    rng = np.random.default_rng(seed)

    # Assemble part tree: explicit `parts`, or `archetype` + optional `extra_parts`
    if recipe.get("parts"):
        raw_parts = list(recipe["parts"])
    else:
        arch = str(recipe.get("archetype") or "biped_brute")
        raw_parts = _archetype_parts(arch, recipe)
    if recipe.get("extra_parts"):
        raw_parts.extend(recipe["extra_parts"])

    parts = _expand_mirrored_parts(raw_parts)
    part_by_id = {p["id"]: p for p in parts}

    # Build local geometry for every part
    part_meshes: list[tuple[dict[str, Any], np.ndarray, np.ndarray, np.ndarray]] = []
    uv_chunks = []
    tri_chunks = []
    v_offset = 0
    for p in parts:
        v_loc, uv_loc, t_loc = _build_part_geometry(p, rng)
        part_meshes.append((p, v_loc, uv_loc, t_loc))
        uv_chunks.append(uv_loc)
        tri_chunks.append(t_loc + v_offset)
        v_offset += len(v_loc)

    uv_all = np.vstack(uv_chunks).astype(np.float32)
    tris_all = np.vstack(tri_chunks).astype(np.int32)

    # Hierarchical FK world transform evaluator for a given frame
    def eval_world_transforms(f_idx: int) -> dict[str, tuple[np.ndarray, np.ndarray]]:
        cache: dict[str, tuple[np.ndarray, np.ndarray]] = {}

        def get_xform(pid: str) -> tuple[np.ndarray, np.ndarray]:
            if pid in cache:
                return cache[pid]
            p = part_by_id[pid]
            Rl, tl = _eval_part_transform(p, f_idx)
            parent_id = p.get("parent")
            if parent_id and parent_id in part_by_id:
                Rp, tp = get_xform(parent_id)
                Rw = Rp @ Rl
                tw = Rp @ tl + tp
            else:
                Rw, tw = Rl, tl
            cache[pid] = (Rw, tw)
            return Rw, tw

        for p in parts:
            get_xform(p["id"])
        return cache

    # Evaluate rest frame (f=0) to compute uniform scale to target_height_m and floor grounding
    xf0 = eval_world_transforms(0)
    rest_chunks = []
    for p, v_loc, _, _ in part_meshes:
        Rw, tw = xf0[p["id"]]
        rest_chunks.append(v_loc @ Rw.T + tw)
    rest_all = np.vstack(rest_chunks)
    lo = rest_all.min(axis=0)
    hi = rest_all.max(axis=0)
    cur_h = max(float(hi[2] - lo[2]), 1e-4)
    target_h = float(recipe.get("target_height_m", 1.75))
    floating = bool(recipe.get("floating", str(recipe.get("archetype", "")).lower() == "floating_horror"))
    floating_z = float(recipe.get("floating_z_m", 0.28)) if floating else 0.0

    scale = target_h / cur_h
    cx = 0.5 * (lo[0] + hi[0])
    cy = 0.5 * (lo[1] + hi[1])
    z_floor = float(lo[2])

    # Identify tag-driving part IDs
    head_id = next((p["id"] for p in parts if str(p.get("role", "")).lower() == "head" or "head" in p["id"].lower()), parts[0]["id"])
    weak_id = next((p["id"] for p in parts if str(p.get("role", "")).lower() == "weakpoint" or p.get("zone") == "weak_accent"), head_id)
    weap_id = next((p["id"] for p in parts if str(p.get("role", "")).lower() == "weapon" or "blade" in p["id"].lower() or "cleaver" in p["id"].lower() or "claw" in p["id"].lower()), head_id)

    # Bake all 36 articulated frames
    frames_pn: list[tuple[np.ndarray, np.ndarray]] = []
    eye3 = np.eye(3, dtype=np.float64)
    zero3 = np.zeros(3, dtype=np.float64)
    tag_head_f, tag_weak_f, tag_weap_f = [], [], []

    for f in range(NUM_FRAMES):
        xff = eval_world_transforms(f)
        f_chunks = []
        for p, v_loc, _, _ in part_meshes:
            Rw, tw = xff[p["id"]]
            vw = v_loc @ Rw.T + tw
            # Apply uniform normalization & floor grounding
            vw_n = np.empty_like(vw)
            vw_n[:, 0] = (vw[:, 0] - cx) * scale
            vw_n[:, 1] = (vw[:, 1] - cy) * scale
            vw_n[:, 2] = (vw[:, 2] - z_floor) * scale + floating_z
            f_chunks.append(vw_n)
        pos_f = np.vstack(f_chunks).astype(np.float32)
        if not floating and f == 0:
            # Exact z=0 grounding at rest
            pos_f[:, 2] -= float(pos_f[:, 2].min())
        norm_f = compute_vertex_normals(pos_f, tris_all)
        frames_pn.append((pos_f, norm_f))

        for tid, bag in ((head_id, tag_head_f), (weak_id, tag_weak_f), (weap_id, tag_weap_f)):
            Rw, tw = xff[tid]
            orig = np.array([(tw[0] - cx) * scale, (tw[1] - cy) * scale, (tw[2] - z_floor) * scale + floating_z], dtype=np.float64)
            bag.append((orig, Rw))

    # Enforce <= 5,000 tris cap (if a huge custom recipe exceeds it, error clearly or warn)
    if len(tris_all) > MAX_TOTAL_TRIS:
        raise ValueError(
            f"Enemy '{enemy_id}' sculpt_from_2d generated {len(tris_all)} tris > {MAX_TOTAL_TRIS} cap; reduce u_seg/v_seg/sides"
        )

    # Author 512x512 painterly TGA skin
    primary, secondary, bone, accent, pal = _resolve_finishes(recipe)
    skin_rgba = author_enemy_atlas(
        primary_finish=primary,
        secondary_finish=secondary,
        bone_finish=bone,
        accent_finish=accent,
        palette_override=pal,
        seed=seed,
        size=512,
    )
    _, shader_rel = save_hashed_tga(out_dir / "skins", skin_rgba, prefix=enemy_id[:16])

    tags = [
        ("tag_origin", [(zero3, eye3)] * NUM_FRAMES),
        ("tag_head", tag_head_f),
        ("tag_weakpoint", tag_weak_f),
        ("tag_weapon", tag_weap_f),
    ]
    md3_path = out_dir / "models" / f"{enemy_id}.md3"
    summary = write_md3(
        md3_path,
        surfaces=[("enemy_body", shader_rel, uv_all, tris_all, frames_pn)],
        tags=tags,
        num_frames=NUM_FRAMES,
        frame_names=FRAME_NAMES,
        auto_split=True,
    )
    return summary, md3_path, shader_rel


# ---------------------------------------------------------------------------
# Entrypoint & Metadata Writer
# ---------------------------------------------------------------------------

def build_enemy(recipe: dict[str, Any], out_dir: Path, source_dir: Path) -> dict[str, Any]:
    enemy_id = str(recipe["id"])
    path_kind = str(recipe.get("build_path") or recipe.get("path") or "sculpt_from_2d").lower()
    floating = bool(recipe.get("floating", str(recipe.get("archetype", "")).lower() == "floating_horror"))

    if path_kind == "cc0_3d":
        summary, md3_path, shader_rel = build_from_cc0_3d(recipe, out_dir, source_dir)
    elif path_kind == "sculpt_from_2d":
        summary, md3_path, shader_rel = build_from_sculpt_2d(recipe, out_dir)
    else:
        raise ValueError(f"Enemy '{enemy_id}': unknown build_path '{path_kind}' (expected 'cc0_3d' or 'sculpt_from_2d')")

    validation = validate_md3(md3_path, base_dir=out_dir, floating=floating, max_total_tris=MAX_TOTAL_TRIS)

    entry = {
        "id": enemy_id,
        "name": recipe.get("name", enemy_id.replace("_", " ").title()),
        "floor": recipe.get("floor", "Roamer"),
        "batch": recipe.get("batch", 1),
        "build_path": path_kind,
        "archetype": recipe.get("archetype"),
        "floating": floating,
        "target_height_m": float(recipe.get("target_height_m", 1.75)),
        "model": f"models/{enemy_id}.md3",
        "skin": shader_rel,
        "frames": NUM_FRAMES,
        "fps": FPS,
        "attack_peak_frame": ATTACK_PEAK_FRAME,
        "clips": CLIPS,
        "tags": summary["tags"],
        "surfaces": summary["surfaces"],
        "triangles": summary["triangles"],
        "vertices": summary["vertices"],
        "bounds_rest_m": summary["bounds_rest_m"],
        "byte_size": summary["byte_size"],
        "validation": validation,
        "weak_point": recipe.get("weak_point", ""),
        "tell_pose": recipe.get("tell_pose", ""),
        "strike_pose": recipe.get("strike_pose", ""),
        "combat_behavior": recipe.get("combat_behavior", ""),
        "silhouette_notes": recipe.get("silhouette_notes", ""),
        "source": recipe.get("source") or {
            "source_id": recipe.get("source_id", ""),
            "title": recipe.get("source_title", ""),
            "author": recipe.get("source_author", ""),
            "url": recipe.get("source_url", ""),
            "license": recipe.get("license", "CC0 1.0"),
            "source_path": recipe.get("source_path", ""),
        },
    }

    meta_dir = out_dir / "meta"
    meta_dir.mkdir(parents=True, exist_ok=True)
    meta_path = meta_dir / f"{enemy_id}.json"
    meta_path.write_text(json.dumps(entry, indent=2) + "\n", encoding="utf-8")
    print(
        f"[build_enemy] OK {enemy_id} ({path_kind}): "
        f"{summary['triangles']} tris, {summary['surfaces']} surf, "
        f"h={validation['height_m']:.2f}m, z_min={validation['z_min_m']:.3f}m -> {md3_path.name}"
    )
    return entry


def parse_args(argv: list[str]) -> argparse.Namespace:
    if "--" in argv:
        argv = argv[argv.index("--") + 1 :]
    else:
        argv = []
    ap = argparse.ArgumentParser(description="Build multi-frame CC0 enemy MD3s in Blender 5.4")
    ap.add_argument("--recipe", type=str, help="Single enemy recipe JSON path")
    ap.add_argument("--roster", type=str, help="Roster JSON path containing 'enemies' list")
    ap.add_argument("--enemy-id", type=str, help="Filter to a single enemy id from --roster")
    ap.add_argument("--batch", type=int, help="Filter to batch number (1, 2, or 3) from --roster")
    ap.add_argument("--out-dir", type=str, default=str(THIS_DIR), help="Output root directory")
    ap.add_argument("--source-dir", type=str, default=str(THIS_DIR), help="Base dir for relative source_path")
    ap.add_argument("--merge-manifest", action="store_true", help="Merge meta/*.json into manifest.json after build")
    return ap.parse_args(argv)


def main() -> None:
    args = parse_args(sys.argv)
    out_dir = Path(args.out_dir).resolve()
    source_dir = Path(args.source_dir).resolve()

    recipes: list[dict[str, Any]] = []
    if args.recipe:
        doc = json.loads(Path(args.recipe).read_text(encoding="utf-8"))
        if "enemies" in doc and isinstance(doc["enemies"], list):
            recipes = doc["enemies"]
        else:
            recipes = [doc]
    elif args.roster:
        doc = json.loads(Path(args.roster).read_text(encoding="utf-8"))
        recipes = list(doc.get("enemies") or [])
    else:
        raise SystemExit("Provide --recipe <file.json> or --roster <roster.json>")

    if args.enemy_id:
        recipes = [r for r in recipes if str(r.get("id")) == args.enemy_id]
    if args.batch is not None:
        recipes = [r for r in recipes if int(r.get("batch", 0)) == args.batch]

    if not recipes:
        raise SystemExit("No matching enemies found to build")

    for rec in recipes:
        build_enemy(rec, out_dir=out_dir, source_dir=source_dir)

    if args.merge_manifest:
        meta_dir = out_dir / "meta"
        entries = []
        if meta_dir.is_dir():
            for mp in sorted(meta_dir.glob("*.json")):
                entries.append(json.loads(mp.read_text(encoding="utf-8")))
        manifest = {
            "title": "Vesper Ossuary — CC0 Enemy Roster (MD3 v15)",
            "frames": NUM_FRAMES,
            "fps": FPS,
            "clips": CLIPS,
            "count": len(entries),
            "enemies": entries,
        }
        (out_dir / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
        print(f"[build_enemy] Merged {len(entries)} entries -> {out_dir / 'manifest.json'}")


if __name__ == "__main__":
    main()
