#!/usr/bin/env python3
"""Build 24 Sega Saturn / PSX angular armour piece MD3s and 7 animated Doppelganger MD3s.

Runs inside Blender 5.4:
    blender -b --factory-startup --python-exit-code 1 \
        -P prototypes/psx_props_armour/build_armour_and_doppel.py

Outputs under prototypes/psx_props_armour/:
  - skins/armour_<set_id>_<hash>.tga (256x256 RGB555 Bayer-dithered TGA)
  - skins/doppel_core_<hash>.tga     (256x256 RGB555 Bayer-dithered TGA)
  - models/armour/<set_id>/<slot>.md3 (24 standalone pieces, 1 frame rest, grounded z=0, <=350 tris)
  - meta/armour_<set_id>_<slot>.json
  - models/doppelgangers/doppelganger_<variant>.md3 (7 animated doppelgangers, 36 frames @ 15fps, <=950 tris)
  - meta/doppelganger_<variant>.json
"""
from __future__ import annotations

import hashlib
import json
import math
import sys
from pathlib import Path
from typing import Any

import bmesh
import numpy as np

THIS_DIR = Path(__file__).resolve().parent
PROTOTYPES_DIR = THIS_DIR.parent
SMOOTH_DIR = PROTOTYPES_DIR / "cc0_enemy_roster"
PSX_DIR = PROTOTYPES_DIR / "cc0_enemy_roster_psx"

for _p in (str(THIS_DIR), str(SMOOTH_DIR), str(PSX_DIR)):
    if _p not in sys.path:
        sys.path.insert(0, _p)

from armour_defs import (  # noqa: E402
    ACTIVE_SETS,
    HAND_R,
    JOINTS,
    SET_ORDER,
    SLOTS,
    STANDING_HEIGHT_M,
    build_armour_piece,
    build_doppelganger_core,
)
from md3_writer import read_md3, validate_md3, write_md3  # noqa: E402
from psx_painter import ATLAS_ZONES, author_psx_atlas, save_hashed_tga  # noqa: E402

NUM_FRAMES = 36
FPS = 15
ATTACK_PEAK_FRAME = 20
MAX_ARMOUR_PIECE_TRIS = 350
MAX_DOPPELGANGER_TRIS = 950

CLIPS = {
    "rest": {"start": 0, "count": 1},
    "idle": {"start": 1, "count": 12},
    "tell_strike": {"start": 13, "count": 12},
    "stagger": {"start": 25, "count": 11},
}

FRAME_NAMES = (
    ["rest"]
    + [f"idle_{i:02d}" for i in range(1, 13)]
    + [f"tell_{i:02d}" for i in range(1, 7)]
    + [f"strike_{i:02d}" for i in range(1, 7)]
    + [f"stagger_{i:02d}" for i in range(1, 12)]
)

BONE_PARENT: dict[str, str | None] = {
    "pelvis": None,
    "torso": "pelvis",
    "head": "torso",
    "arm_u_l": "torso",
    "arm_f_l": "arm_u_l",
    "arm_u_r": "torso",
    "arm_f_r": "arm_u_r",
    "leg_u_l": "pelvis",
    "leg_l_l": "leg_u_l",
    "leg_u_r": "pelvis",
    "leg_l_r": "leg_u_r",
}

BONE_ORDER = (
    "pelvis",
    "torso",
    "head",
    "arm_u_l",
    "arm_f_l",
    "arm_u_r",
    "arm_f_r",
    "leg_u_l",
    "leg_l_l",
    "leg_u_r",
    "leg_l_r",
)

SLOT_ATTACH_PIVOT: dict[str, tuple[float, float, float]] = {
    "head": JOINTS["head"],
    "body": JOINTS["torso"],
    "arms": (0.0, 0.0, JOINTS["arm_u_l"][2]),
    "legs": JOINTS["pelvis"],
}


# ---------------------------------------------------------------------------
# Math, Flat-Normal Unrolling & Box-Projected Zone UVs
# ---------------------------------------------------------------------------

def _stable_seed(text: str) -> int:
    return int(hashlib.sha256(text.encode("utf-8")).hexdigest()[:8], 16)


def _sha256_file(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def _smoothstep(t: float) -> float:
    t = max(0.0, min(1.0, float(t)))
    return t * t * (3.0 - 2.0 * t)


def _rot_xyz(deg: tuple[float, float, float]) -> np.ndarray:
    rx, ry, rz = [math.radians(float(a)) for a in deg]
    cx, sx = math.cos(rx), math.sin(rx)
    cy, sy = math.cos(ry), math.sin(ry)
    cz, sz = math.cos(rz), math.sin(rz)
    mx = np.array([[1.0, 0.0, 0.0], [0.0, cx, -sx], [0.0, sx, cx]], dtype=np.float64)
    my = np.array([[cy, 0.0, sy], [0.0, 1.0, 0.0], [-sy, 0.0, cy]], dtype=np.float64)
    mz = np.array([[cz, -sz, 0.0], [sz, cz, 0.0], [0.0, 0.0, 1.0]], dtype=np.float64)
    return mz @ my @ mx


def _compute_flat_normals_unrolled(pos: np.ndarray) -> np.ndarray:
    """Exact per-triangle flat normals for unrolled (3*T, 3) vertices."""
    p = pos.reshape(-1, 3, 3).astype(np.float64)
    fn = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
    lens = np.linalg.norm(fn, axis=1, keepdims=True)
    safe = np.where(lens > 1e-10, lens, 1.0)
    fn = np.where(lens > 1e-10, fn / safe, np.array([0.0, 0.0, 1.0]))
    return np.repeat(fn, 3, axis=0).astype(np.float32)


def _extract_parts_to_surface(
    parts: list[dict[str, Any]],
) -> tuple[np.ndarray, np.ndarray, np.ndarray, list[str]]:
    """Triangulate & unroll BMesh parts into flat-faceted (verts, uv, tris, vert_bones).

    Frees each part's BMesh after extraction.
    """
    v_chunks: list[np.ndarray] = []
    uv_chunks: list[np.ndarray] = []
    bone_chunks: list[str] = []

    for part in parts:
        bm: bmesh.types.BMesh = part["bm"]
        bone: str = part["bone"]
        zone: str = part["zone"]
        try:
            bmesh.ops.triangulate(bm, faces=bm.faces[:])
            if not bm.faces:
                continue
            all_co = np.array([[v.co.x, v.co.y, v.co.z] for v in bm.verts], dtype=np.float64)
            lo = all_co.min(axis=0)
            span = np.maximum(all_co.max(axis=0) - lo, 1e-4)
            u0, u1, v0, v1 = ATLAS_ZONES.get(zone, ATLAS_ZONES["primary"])

            n_f = len(bm.faces)
            fv = np.empty((n_f * 3, 3), dtype=np.float64)
            fuv = np.empty((n_f * 3, 2), dtype=np.float32)
            for fi, face in enumerate(bm.faces):
                pts = [np.array([v.co.x, v.co.y, v.co.z], dtype=np.float64) for v in face.verts[:3]]
                fn = np.cross(pts[1] - pts[0], pts[2] - pts[0])
                ax = int(np.argmax(np.abs(fn)))
                for k, pt in enumerate(pts):
                    fv[fi * 3 + k] = pt
                    if ax == 0:  # X-facing -> project (Y, Z)
                        lu = (pt[1] - lo[1]) / span[1]
                        lv = 1.0 - (pt[2] - lo[2]) / span[2]
                    elif ax == 1:  # Y-facing -> project (X, Z)
                        lu = (pt[0] - lo[0]) / span[0]
                        lv = 1.0 - (pt[2] - lo[2]) / span[2]
                    else:  # Z-facing -> project (X, Y)
                        lu = (pt[0] - lo[0]) / span[0]
                        lv = (pt[1] - lo[1]) / span[1]
                    fuv[fi * 3 + k, 0] = u0 + np.clip(lu, 0.0, 1.0) * (u1 - u0)
                    fuv[fi * 3 + k, 1] = v0 + np.clip(lv, 0.0, 1.0) * (v1 - v0)
            v_chunks.append(fv)
            uv_chunks.append(fuv)
            bone_chunks.extend([bone] * (n_f * 3))
        finally:
            bm.free()

    verts = np.concatenate(v_chunks, axis=0)
    uv = np.concatenate(uv_chunks, axis=0)
    n_verts = len(verts)
    tris = np.arange(n_verts, dtype=np.int32).reshape(-1, 3)
    return verts, uv, tris, bone_chunks


# ---------------------------------------------------------------------------
# Hierarchical 36-Frame Doppelganger Animation (@ 15 fps)
# ---------------------------------------------------------------------------

def _frame_weights(f: int) -> dict[str, float]:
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
        if f <= 18:
            t = _smoothstep((f - 12) / 6.0)
            return {"idle_s": 0.0, "idle_c": 0.0, "tell": t, "strike": 0.0, "stagger": 0.0}
        if f == 19:
            return {"idle_s": 0.0, "idle_c": 0.0, "tell": 0.30, "strike": 0.70, "stagger": 0.0}
        if f == 20:
            return {"idle_s": 0.0, "idle_c": 0.0, "tell": 0.0, "strike": 1.0, "stagger": 0.0}
        if f == 21:
            return {"idle_s": 0.0, "idle_c": 0.0, "tell": 0.0, "strike": 0.76, "stagger": 0.0}
        rec = _smoothstep((24 - f) / 3.0)
        return {"idle_s": 0.0, "idle_c": 0.0, "tell": 0.0, "strike": 0.50 * rec, "stagger": 0.0}
    if f <= 28:
        st = _smoothstep((f - 24) / 4.0)
    elif f <= 30:
        st = 1.0 - 0.12 * (f - 28)
    else:
        st = 0.76 * _smoothstep((35 - f) / 5.0)
    return {"idle_s": 0.0, "idle_c": 0.0, "tell": 0.0, "strike": 0.0, "stagger": st}


def _doppel_pose_at_frame(f: int) -> tuple[np.ndarray, dict[str, tuple[float, float, float]]]:
    """Return `(root_offset_m, bone_local_euler_deg)` for frame `f`."""
    w = _frame_weights(f)
    idle_s = w["idle_s"]
    idle_c = w["idle_c"]
    tell = w["tell"]
    strike = w["strike"]
    stagger = w["stagger"]

    root_off = np.array(
        [
            -0.09 * tell + 0.24 * strike - 0.16 * stagger,
            0.03 * idle_s - 0.04 * tell + 0.05 * strike,
            -0.025 * idle_c - 0.04 * tell - 0.06 * strike - 0.03 * stagger,
        ],
        dtype=np.float64,
    )

    rot: dict[str, tuple[float, float, float]] = {
        "pelvis": (
            2.5 * idle_s,
            3.0 * idle_c - 6.0 * tell + 12.0 * strike - 10.0 * stagger,
            4.0 * idle_s - 18.0 * tell + 24.0 * strike - 10.0 * stagger,
        ),
        "torso": (
            2.0 * idle_s - 6.0 * tell + 8.0 * strike,
            4.0 * idle_c - 10.0 * tell + 20.0 * strike - 22.0 * stagger,
            5.0 * idle_s - 26.0 * tell + 34.0 * strike - 12.0 * stagger,
        ),
        "head": (
            -4.0 * idle_s + 5.0 * tell - 6.0 * strike + 8.0 * stagger,
            -3.0 * idle_c + 12.0 * tell - 14.0 * strike - 20.0 * stagger,
            -6.0 * idle_s + 30.0 * tell - 34.0 * strike + 14.0 * stagger,
        ),
        # Right arm (weapon/mirror-blade arm): coils high & back on tell, sweeps forward & across on strike
        # Note: arm hangs along -Z, so -Y rotation swings arm FORWARD (+X), +Y swings arm BACKWARD (-X).
        "arm_u_r": (
            -8.0 * idle_c - 32.0 * tell + 18.0 * strike - 32.0 * stagger,
            -10.0 * idle_c + 48.0 * tell - 86.0 * strike + 36.0 * stagger,
            -6.0 * idle_s - 28.0 * tell + 42.0 * strike - 18.0 * stagger,
        ),
        "arm_f_r": (
            0.0,
            -16.0 - 44.0 * tell - 18.0 * strike - 24.0 * stagger,
            10.0 * tell + 24.0 * strike,
        ),
        # Left arm: mirrored guard balance
        "arm_u_l": (
            8.0 * idle_c + 16.0 * tell - 14.0 * strike + 36.0 * stagger,
            -8.0 * idle_c - 28.0 * tell + 38.0 * strike + 30.0 * stagger,
            6.0 * idle_s + 18.0 * tell - 22.0 * strike + 16.0 * stagger,
        ),
        "arm_f_l": (
            0.0,
            -14.0 - 26.0 * tell - 18.0 * strike - 22.0 * stagger,
            -8.0 * tell - 12.0 * strike,
        ),
        # Legs: subtle combat stance & lunge stride
        "leg_u_l": (
            0.0,
            -6.0 * idle_c - 12.0 * tell - 28.0 * strike + 14.0 * stagger,
            0.0,
        ),
        "leg_l_l": (
            0.0,
            12.0 * idle_c + 18.0 * tell + 32.0 * strike + 12.0 * stagger,
            0.0,
        ),
        "leg_u_r": (
            0.0,
            -6.0 * idle_c + 14.0 * tell + 22.0 * strike - 18.0 * stagger,
            0.0,
        ),
        "leg_l_r": (
            0.0,
            12.0 * idle_c + 14.0 * tell + 18.0 * strike + 26.0 * stagger,
            0.0,
        ),
    }
    return root_off, rot


def _compute_world_bone_xforms(f: int) -> dict[str, tuple[np.ndarray, np.ndarray]]:
    """Compute world-space `(R_3x3, t_3)` for each bone at frame `f`."""
    root_off, local_rot = _doppel_pose_at_frame(f)
    world: dict[str, tuple[np.ndarray, np.ndarray]] = {}
    for b in BONE_ORDER:
        p = np.array(JOINTS[b], dtype=np.float64)
        rloc = _rot_xyz(local_rot[b])
        parent = BONE_PARENT[b]
        if parent is None:
            rw = rloc
            tw = p + root_off - rw @ p
        else:
            rp, tp = world[parent]
            p_world = rp @ p + tp
            rw = rp @ rloc
            tw = p_world - rw @ p
        world[b] = (rw, tw)
    return world


def _transform_surface_frame(
    rest_verts: np.ndarray,
    vert_bones: list[str],
    world_xforms: dict[str, tuple[np.ndarray, np.ndarray]],
) -> np.ndarray:
    """Rigidly transform vertices by their assigned bone transforms."""
    out = np.empty_like(rest_verts, dtype=np.float64)
    bone_arr = np.array(vert_bones)
    for b in BONE_ORDER:
        mask = bone_arr == b
        if not np.any(mask):
            continue
        rw, tw = world_xforms[b]
        out[mask] = rest_verts[mask] @ rw.T + tw
    return out


# ---------------------------------------------------------------------------
# Skin Generation
# ---------------------------------------------------------------------------

def _generate_skins(skins_dir: Path) -> tuple[dict[str, str], str]:
    """Generate 256x256 RGB555 Bayer TGA skins for all 6 armour sets + doppelganger core."""
    set_skins: dict[str, str] = {}
    for set_id in SET_ORDER:
        spec = ACTIVE_SETS[set_id]
        mat = spec["materials"]
        atlas = author_psx_atlas(
            primary_finish=mat["primary"],
            secondary_finish=mat["secondary"],
            bone_finish=mat["bone"],
            accent_finish=mat["accent"],
            palette_override=spec["palette"],
            seed=_stable_seed(f"armour_{set_id}"),
            size=256,
        )
        _, rel = save_hashed_tga(skins_dir, atlas, prefix=f"armour_{set_id}")
        set_skins[set_id] = rel

    core_atlas = author_psx_atlas(
        primary_finish="void_shadow",
        secondary_finish="rusted_iron",
        bone_finish="rusted_iron",
        accent_finish="sickly_glow",
        palette_override={
            "primary": "#1A1E28",
            "primary_accent": "#384660",
            "secondary": "#323A46",
            "bone": "#B8C8D8",
            "accent": "#6AF0E0",
        },
        seed=_stable_seed("doppelganger_shadow_core"),
        size=256,
    )
    _, core_rel = save_hashed_tga(skins_dir, core_atlas, prefix="doppel_core")
    return set_skins, core_rel


# ---------------------------------------------------------------------------
# Standalone Armour Piece Exporter (24 MD3s)
# ---------------------------------------------------------------------------

def _export_standalone_armour(out_dir: Path, set_skins: dict[str, str]) -> list[dict[str, Any]]:
    meta_dir = out_dir / "meta"
    meta_dir.mkdir(parents=True, exist_ok=True)
    records: list[dict[str, Any]] = []

    for set_id in SET_ORDER:
        spec = ACTIVE_SETS[set_id]
        skin_rel = set_skins[set_id]
        for slot in SLOTS:
            parts = build_armour_piece(set_id, slot)
            verts, uv, tris, _ = _extract_parts_to_surface(parts)
            n_tris = len(tris)
            if n_tris > MAX_ARMOUR_PIECE_TRIS:
                raise ValueError(
                    f"Armour piece {set_id}/{slot} has {n_tris} tris > {MAX_ARMOUR_PIECE_TRIS}"
                )

            # Ground piece at local z = 0.000 m for standalone inventory/display
            z_min = float(verts[:, 2].min())
            pos = verts.copy()
            pos[:, 2] -= z_min
            norms = _compute_flat_normals_unrolled(pos)

            attach = np.array(SLOT_ATTACH_PIVOT[slot], dtype=np.float64)
            attach[2] -= z_min
            ident = np.eye(3, dtype=np.float64)
            tags = [
                ("tag_origin", [(np.zeros(3, dtype=np.float64), ident)]),
                ("tag_attach", [(attach, ident)]),
            ]

            md3_rel = f"models/armour/{set_id}/{slot}.md3"
            md3_path = out_dir / md3_rel
            stats = write_md3(
                md3_path,
                surfaces=[(f"{set_id}_{slot}", skin_rel, uv, tris, [(pos, norms)])],
                tags=tags,
                num_frames=1,
                frame_names=["rest"],
            )

            # Strict readback validation
            doc = read_md3(md3_path, frame=0)
            s0 = doc["surfaces"][0]
            rz_min = float(s0["points_m"][:, 2].min())
            if abs(rz_min) > 0.01:
                raise ValueError(f"{md3_rel}: not grounded (z_min={rz_min:.4f}m)")
            if "tag_attach" not in doc["tags"]:
                raise ValueError(f"{md3_rel}: missing tag_attach")
            if not (out_dir / s0["shader"]).is_file():
                raise ValueError(f"{md3_rel}: missing skin {s0['shader']}")

            meta = {
                "id": f"armour_{set_id}_{slot}",
                "set_id": set_id,
                "set_name": spec["name"],
                "slot": slot,
                "weight_class": spec["weight_class"],
                "style": "saturn_psx_angular",
                "model": md3_rel,
                "skin": skin_rel,
                "tex_size": 256,
                "frames": 1,
                "tags": sorted(doc["tags"].keys()),
                "surfaces": stats["surfaces"],
                "triangles": stats["triangles"],
                "vertices": stats["vertices"],
                "wear_z_offset_m": round(z_min, 4),
                "bounds_rest_m": stats["bounds_rest_m"],
                "byte_size": stats["byte_size"],
                "md3_sha256": _sha256_file(md3_path),
            }
            (meta_dir / f"armour_{set_id}_{slot}.json").write_text(
                json.dumps(meta, indent=2) + "\n", encoding="utf-8"
            )
            records.append(meta)
            print(
                f"  [armour] {set_id:18s} {slot:4s}  tris={stats['triangles']:3d}  "
                f"size={stats['bounds_rest_m']['size']}  z_off={z_min:.3f}m"
            )
    return records


# ---------------------------------------------------------------------------
# Animated Doppelganger Exporter (7 MD3s: 6 full sets + 1 patchwork)
# ---------------------------------------------------------------------------

def _export_doppelgangers(
    out_dir: Path,
    set_skins: dict[str, str],
    core_skin_rel: str,
) -> list[dict[str, Any]]:
    meta_dir = out_dir / "meta"
    meta_dir.mkdir(parents=True, exist_ok=True)
    records: list[dict[str, Any]] = []

    variants: list[tuple[str, str, dict[str, str]]] = [
        (set_id, f"Doppelganger ({ACTIVE_SETS[set_id]['name']})", {s: set_id for s in SLOTS})
        for set_id in SET_ORDER
    ]
    variants.append(
        (
            "patchwork",
            "Doppelganger (Patchwork)",
            {
                "head": "moon_paladin",
                "body": "reliquary_escort",
                "arms": "gate_custodian",
                "legs": "blind_suturer",
            },
        )
    )

    for variant_id, display_name, loadout in variants:
        # Surface 0: shadow-mannequin core
        core_parts = build_doppelganger_core()
        core_v, core_uv, core_t, core_bones = _extract_parts_to_surface(core_parts)
        raw_surfaces: list[tuple[str, str, np.ndarray, np.ndarray, np.ndarray, list[str]]] = [
            ("doppel_core", core_skin_rel, core_v, core_uv, core_t, core_bones)
        ]

        # Mount the exact armour_defs.py geometry grouped by set_id (1 surface for full sets, 4 for patchwork)
        by_set: dict[str, list[dict[str, Any]]] = {}
        for slot in SLOTS:
            sid = loadout[slot]
            by_set.setdefault(sid, []).extend(build_armour_piece(sid, slot))
        for sid, parts in by_set.items():
            av, auv, at, abones = _extract_parts_to_surface(parts)
            raw_surfaces.append((f"armour_{sid}", set_skins[sid], av, auv, at, abones))

        total_tris = sum(len(s[4]) for s in raw_surfaces)
        if total_tris > MAX_DOPPELGANGER_TRIS:
            raise ValueError(
                f"doppelganger_{variant_id} has {total_tris} tris > {MAX_DOPPELGANGER_TRIS}"
            )

        # Bake 36 animated frames with per-frame grounding (lowest foot vertex at z = 0.000)
        surf_frames: list[list[tuple[np.ndarray, np.ndarray]]] = [[] for _ in raw_surfaces]
        tag_origin_f: list[tuple[np.ndarray, np.ndarray]] = []
        tag_head_f: list[tuple[np.ndarray, np.ndarray]] = []
        tag_weak_f: list[tuple[np.ndarray, np.ndarray]] = []
        tag_weap_f: list[tuple[np.ndarray, np.ndarray]] = []

        ident = np.eye(3, dtype=np.float64)
        head_rest = np.array([0.0, 0.0, 1.66], dtype=np.float64)
        weak_rest = np.array([0.14, 0.0, 1.30], dtype=np.float64)
        weap_rest = np.array([HAND_R[0] + 0.12, HAND_R[1], HAND_R[2]], dtype=np.float64)

        for f in range(NUM_FRAMES):
            xforms = _compute_world_bone_xforms(f)
            frame_pos_list = [
                _transform_surface_frame(s[2], s[5], xforms) for s in raw_surfaces
            ]
            # Ground each frame cleanly on z = 0.000 m
            z_floor = min(float(p[:, 2].min()) for p in frame_pos_list)
            for si, pos in enumerate(frame_pos_list):
                pos_g = pos.copy()
                pos_g[:, 2] -= z_floor
                norms = _compute_flat_normals_unrolled(pos_g)
                surf_frames[si].append((pos_g, norms))

            # Animated tags
            tag_origin_f.append((np.zeros(3, dtype=np.float64), ident))

            rh, th = xforms["head"]
            hp = rh @ head_rest + th
            hp[2] -= z_floor
            tag_head_f.append((hp, rh))

            rt, tt = xforms["torso"]
            wp = rt @ weak_rest + tt
            wp[2] -= z_floor
            tag_weak_f.append((wp, rt))

            rw, tw = xforms["arm_f_r"]
            wep = rw @ weap_rest + tw
            wep[2] -= z_floor
            tag_weap_f.append((wep, rw))

        md3_surfaces = [
            (s[0], s[1], s[3], s[4], surf_frames[si])
            for si, s in enumerate(raw_surfaces)
        ]
        md3_tags = [
            ("tag_origin", tag_origin_f),
            ("tag_head", tag_head_f),
            ("tag_weakpoint", tag_weak_f),
            ("tag_weapon", tag_weap_f),
        ]

        md3_rel = f"models/doppelgangers/doppelganger_{variant_id}.md3"
        md3_path = out_dir / md3_rel
        stats = write_md3(
            md3_path,
            surfaces=md3_surfaces,
            tags=md3_tags,
            num_frames=NUM_FRAMES,
            frame_names=FRAME_NAMES,
        )
        val = validate_md3(
            md3_path,
            base_dir=out_dir,
            floating=False,
            max_total_tris=MAX_DOPPELGANGER_TRIS,
        )

        meta = {
            "id": f"doppelganger_{variant_id}",
            "variant": variant_id,
            "name": display_name,
            "style": "saturn_psx_angular",
            "target_height_m": STANDING_HEIGHT_M,
            "model": md3_rel,
            "core_skin": core_skin_rel,
            "armour_loadout": loadout,
            "skins": sorted({s[1] for s in raw_surfaces}),
            "tex_size": 256,
            "frames": NUM_FRAMES,
            "fps": FPS,
            "attack_peak_frame": ATTACK_PEAK_FRAME,
            "clips": CLIPS,
            "tags": stats["tags"],
            "surfaces": stats["surfaces"],
            "triangles": stats["triangles"],
            "vertices": stats["vertices"],
            "bounds_rest_m": stats["bounds_rest_m"],
            "byte_size": stats["byte_size"],
            "validation": val,
            "md3_sha256": _sha256_file(md3_path),
        }
        (meta_dir / f"doppelganger_{variant_id}.json").write_text(
            json.dumps(meta, indent=2) + "\n", encoding="utf-8"
        )
        records.append(meta)
        print(
            f"  [doppel] {variant_id:18s}  tris={stats['triangles']:3d}  "
            f"surfs={stats['surfaces']}  h={val['height_m']:.3f}m  z_min={val['z_min_m']:.4f}m"
        )
    return records


def main() -> int:
    out_dir = THIS_DIR
    skins_dir = out_dir / "skins"
    print("Generating 256x256 RGB555 Bayer TGA skins...")
    set_skins, core_skin_rel = _generate_skins(skins_dir)

    print("Building 24 standalone Saturn/PSX armour piece MD3s...")
    armour_records = _export_standalone_armour(out_dir, set_skins)

    print("Building 7 animated Saturn/PSX Doppelganger MD3s...")
    doppel_records = _export_doppelgangers(out_dir, set_skins, core_skin_rel)

    print(
        f"Done! Built {len(armour_records)} armour piece MD3s and "
        f"{len(doppel_records)} Doppelganger MD3s in {out_dir}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
