"""Recover authored part bindings from the PSX MD3 sources for the tracked avatar.

Run with blender -b --factory-startup --python-exit-code 1 -P tools/cook_psx_wearables.py.
The shipped MD3 vertices and UVs are authoritative. Blender supplies part membership.
"""
import json
import struct
import sys
from pathlib import Path

import numpy as np
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[1]
PACK = ROOT / "prototypes/psx_props_armour"
sys.path.insert(0, str(PACK))
sys.path.insert(0, str(ROOT / "prototypes/cc0_enemy_roster"))
from armour_defs import (JOINTS, WRIST_L, WRIST_R, SET_ORDER,
                         build_armour_piece, build_doppelganger_core)
from md3_writer import read_md3
from build_armour_and_doppel import _compute_world_bone_xforms


def native(point):
    forward, left, up = point
    return Vector((-left, up, -forward))


def pack_name(name):
    value = name.encode()
    return struct.pack("<H", len(value)) + value


def part_groups(parts, mesh, offset, transforms=None):
    cursor = 0
    for part in parts:
        bm = part["bm"]
        count = sum(len(f.verts) - 2 for f in bm.faces)
        tri = mesh["tris"][cursor:cursor + count]
        indices = np.unique(tri)
        vertices = mesh["points_m"][indices] + [0, 0, offset]
        source = np.array([v.co[:] for v in bm.verts])
        if transforms:
            rotation, translation = transforms[part["bone"]]
            source = source @ rotation.T + translation
        bm.free()
        # The exporter preserves part order and unrolls triangles. Check the
        # actual vertices so a reordered export cannot silently misbind a limb.
        distances = np.linalg.norm(vertices[:, None, :] - source[None, :, :], axis=2)
        if max(distances.min(axis=0).max(), distances.min(axis=1).max()) > .001:
            raise ValueError(f"MD3 diverged from author part {part['bone']} at triangle {cursor}")
        yield part["bone"], cursor, count, indices, vertices
        cursor += count
    if cursor != len(mesh["tris"]):
        raise ValueError("Incomplete authored part map")


def cook_sleeve(row, rig):
    model = read_md3(PACK / row["model"])["surfaces"][0]
    set_id = row["set_id"]
    suffixes = ("L", "R")
    names = [j + "." + s for s in suffixes for j in ("UpperArm", "Forearm", "Palm")]
    joints = {k: Vector(v["position"]) for k, v in rig["joints"].items()}
    output = [None] * len(model["uv"])
    for bone, _, _, indices, points in part_groups(build_armour_piece(set_id, "arms"), model,
                                                   row["wear_z_offset_m"]):
        side = bone[-1]
        suffix = "." + side.upper()
        wrist = WRIST_L if side == "l" else WRIST_R
        # The hand plates were rigid to the animated forearm in the preview.
        # Every complete part centred beyond the wrist belongs to the VR palm.
        hand = points[:, 2].mean() < wrist[2]
        if hand:
            joint, tip = "Palm", "MiddleProximal"
            start = native(wrist)
            end = native((wrist[0], wrist[1], wrist[2] - .080))
            dest_start = joints["Wrist" + suffix]
        else:
            upper = bone.startswith("arm_u")
            joint, tip = ("UpperArm", "Forearm") if upper else ("Forearm", "Wrist")
            start = native(JOINTS[bone])
            end = native(JOINTS["arm_f_" + side] if upper else wrist)
            dest_start = joints[joint + suffix]
        src = end - start
        dst = joints[tip + suffix] - dest_start
        orient = src.rotation_difference(dst)
        axis = src.normalized()
        for ix, xyz in zip(indices, points):
            v = native(xyz) - start
            axial = axis * v.dot(axis)
            # Four-sided sleeves have their flats toward the skin. Allow cloth
            # thickness around the legacy arm; flatten the hand plate dorsally.
            if hand:
                fitted = dest_start + orient @ (axial * (dst.length / src.length) + v - axial)
                fitted.y = joints["Palm" + suffix].y + .012 + (fitted.y - dest_start.y) * .67
            else:
                thickness = 1.60 if upper else 1.36
                fitted = dest_start + orient @ (axial * (dst.length / src.length) + (v - axial) * thickness)
            binding = names.index(joint + suffix)
            output[ix] = struct.pack("<8f4B4f", *fitted, 1, 1, 1, *model["uv"][ix],
                                     binding, 0, 0, 0, 1, 0, 0, 0)
    # Native MD3 loader restores the exporter's clockwise file triangles to CCW.
    tris = np.ascontiguousarray(model["tris"][:, ::-1], dtype="<u4")
    return (pack_name(f"psx/armour/assets/{set_id}/arms.glb")
            + struct.pack("<3I", len(names), len(output), tris.size)
            + b"".join(map(pack_name, names)) + b"".join(output) + tris.tobytes())


def main():
    rows = json.loads((PACK / "manifest.json").read_text())["entries"]
    rig = json.loads((ROOT / "player/rig.json").read_text())
    records = [cook_sleeve(r, rig) for r in rows if r.get("slot") == "arms"]
    data = b"VSK1" + struct.pack("<I", len(records)) + b"".join(records)
    (ROOT / "player/psx-arm-skins.bin").write_bytes(data)
    # Keep the animated shadow torso, face and legs. The tracked player supplies
    # the arms and actual held weapons, independently of mixed armour loadouts.
    core = read_md3(PACK / "models/doppelgangers/doppelganger_candle_novice.md3")["surfaces"][0]
    ranges = []
    for bone, start, count, _, _ in part_groups(build_doppelganger_core(), core, 0, _compute_world_bone_xforms(0)):
        if bone.startswith("arm_"):
            continue
        if ranges and sum(ranges[-1]) == start:
            ranges[-1][1] += count
        else:
            ranges.append([start, count])
    slots = {sid: {} for sid in SET_ORDER}
    for sid, slots_for_set in slots.items():
        first = 0
        for slot in ("head", "body", "arms", "legs"):
            row = next(r for r in rows if r.get("set_id") == sid and r["slot"] == slot)
            slots_for_set[slot] = [first, row["triangles"]]
            first += row["triangles"]
    (ROOT / "player/psx-doppel-parts.json").write_text(json.dumps({"core": ranges, "sets": slots},
                                                                  indent=2) + "\n")


if __name__ == "__main__":
    main()
