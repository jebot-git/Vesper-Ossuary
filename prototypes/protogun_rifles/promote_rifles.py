#!/usr/bin/env python3
"""Promote the 6 approved Protogun lever-action revolving rifles into set_01_infirmary_relic.

Replaces the 6 legacy rifle MD3s in:
  prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic/models/rifle/<slot_id>.md3
and installs their RGB555 + 4x4 Bayer TGA skins to:
  prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic/skins/<slot_id>.tga

Deletes all orphaned legacy rifle skins, updates set_01_infirmary_relic/manifest.json,
and prints full native handoff coordinates for every admitted rifle.
"""

from __future__ import annotations

import hashlib
import json
import struct
from pathlib import Path
from shutil import copy2

REPO_ROOT = Path(__file__).resolve().parents[2]
PROTO_DIR = REPO_ROOT / "prototypes" / "protogun_rifles"
RELIC_DIR = REPO_ROOT / "prototypes" / "cc0_weapon_studies" / "sets" / "set_01_infirmary_relic"

EXPECTED_MAP = {
    "abbey_positive": ("rifle_01_rif", 10, 1),
    "rook_of_frost": ("rifle_02_blapp", 12, 6),
    "triune_obelisk": ("rifle_03_blund", 8, 1),
    "chimes_of_ice": ("rifle_04_bar", 6, 1),
    "dolmen_oracle": ("rifle_05_lee", 5, 1),
    "comet_brood": ("rifle_06_shotty", 4, 2),
}


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def patch_md3_shaders(src_md3: Path, dst_md3: Path, slot_id: str, new_shader: str) -> list[str]:
    """Copy an MD3 v15 binary while updating model name and every surface shader string."""
    raw = bytearray(src_md3.read_bytes())
    magic, ver, _, _, n_frames, n_tags, n_surfs, _, _, _, ofs_surfs, _ = struct.unpack_from("<4si64s9i", raw, 0)
    if magic != b"IDP3" or ver != 15 or n_surfs < 1:
        raise ValueError(f"Invalid MD3 v15 header: {src_md3}")

    name_bytes = slot_id.encode("utf-8")[:63].ljust(64, b"\x00")
    raw[8:72] = name_bytes

    shader_bytes = new_shader.encode("utf-8")[:63].ljust(64, b"\x00")
    surf_names: list[str] = []
    pos = ofs_surfs
    for _ in range(n_surfs):
        smagic, sname_b, _, _, n_shaders, _, _, _, ofs_shaders, _, _, ofs_end = struct.unpack_from(
            "<4s64s10i", raw, pos
        )
        if smagic != b"IDP3" or n_shaders < 1:
            raise ValueError(f"Invalid MD3 surface at {pos} in {src_md3}")
        surf_names.append(sname_b.split(b"\x00", 1)[0].decode("utf-8"))
        for si in range(n_shaders):
            sh_off = pos + ofs_shaders + si * 68
            raw[sh_off : sh_off + 64] = shader_bytes
        pos += ofs_end

    dst_md3.parent.mkdir(parents=True, exist_ok=True)
    dst_md3.write_bytes(bytes(raw))
    return surf_names


def read_md3_tags_native(md3_path: Path, frame_idx: int) -> dict[str, list[float]]:
    data = md3_path.read_bytes()
    _, _, _, _, n_frames, n_tags, _, _, _, ofs_tags, _, _ = struct.unpack_from("<4si64s9i", data, 0)
    assert 0 <= frame_idx < n_frames
    off = ofs_tags + frame_idx * n_tags * 112
    out: dict[str, list[float]] = {}
    for ti in range(n_tags):
        raw = struct.unpack_from("<64s12f", data, off + ti * 112)
        tname = raw[0].split(b"\x00", 1)[0].decode("utf-8")
        mx, my, mz = raw[1] / 32.0, raw[2] / 32.0, raw[3] / 32.0
        # MD3 (+X fwd, +Y left, +Z up) -> Native (+X right, +Y up, -Z fwd)
        out[tname] = [round(-my, 5), round(mz, 5), round(-mx, 5)]
    return out


def promote() -> None:
    proto_manifest = json.loads((PROTO_DIR / "manifest.json").read_text(encoding="utf-8"))
    proto_by_slot = {w["balance_slot"]: w for w in proto_manifest["weapons"]}

    if set(proto_by_slot) != set(EXPECTED_MAP):
        raise ValueError(f"Mismatch between protogun manifest slots and expected map: {set(proto_by_slot)}")

    relic_manifest_path = RELIC_DIR / "manifest.json"
    relic_manifest = json.loads(relic_manifest_path.read_text(encoding="utf-8"))

    new_weapons = []
    handoff_rows = []
    for row in relic_manifest["weapons"]:
        if row["class"] != "rifle":
            new_weapons.append(row)
            continue

        slot_id = row["slot_id"]
        exp_proto_id, exp_cap, exp_bores = EXPECTED_MAP[slot_id]
        pw = proto_by_slot[slot_id]
        assert pw["id"] == exp_proto_id, f"{slot_id}: expected {exp_proto_id}, got {pw['id']}"
        assert int(pw["capacity"]) == exp_cap, f"{slot_id}: expected cap {exp_cap}, got {pw['capacity']}"
        assert int(pw["bore_count"]) == exp_bores, f"{slot_id}: expected {exp_bores} bores, got {pw['bore_count']}"

        src_md3 = PROTO_DIR / pw["model"]
        src_skin = PROTO_DIR / pw["skins"][0]
        dst_md3_rel = f"models/rifle/{slot_id}.md3"
        dst_skin_rel = f"skins/{slot_id}.tga"
        dst_md3 = RELIC_DIR / dst_md3_rel
        dst_skin = RELIC_DIR / dst_skin_rel

        if dst_md3.exists():
            dst_md3.unlink()
        surf_names = patch_md3_shaders(src_md3, dst_md3, slot_id, dst_skin_rel)
        assert surf_names == [
            "weapon_body",
            "weapon_cylinder",
            "weapon_cradle",
            "weapon_lever",
            "weapon_hammer",
            "weapon_trigger",
        ], f"Unexpected surface list in {dst_md3}: {surf_names}"

        copy2(src_skin, dst_skin)

        legacy_label = row.get("legacy_label", row.get("label", slot_id))
        promoted_row = {
            "slot_id": slot_id,
            "label": pw["label"],
            "legacy_label": legacy_label,
            "protogun_id": pw["id"],
            "class": "rifle",
            "model": dst_md3_rel,
            "frames": int(pw["frames"]),
            "fps": int(pw["fps"]),
            "clips": pw["clips"],
            "tags": pw["tags"],
            "capacity": int(pw["capacity"]),
            "bore_count": int(pw["bore_count"]),
            "bore_centers_m": pw["bore_centers_m"],
            "muzzle_bore": pw["muzzle_bore"],
            "primer_offset_m": pw["primer_offset_m"],
            "chamber_ring_radius_m": pw["chamber_ring_radius_m"],
            "buttstock_z_m": pw["buttstock_z_m"],
            "tag_butt_md3": pw["tag_butt_md3"],
            "tag_butt_native": pw["tag_butt_native"],
            "mechanism": pw["mechanism"],
            "texture_style": "sega_saturn_psx_rgb555_bayer4x4",
            "source_file": pw["source_file"],
            "source_sha256": pw["source_sha256"],
            "vertices": int(pw["vertices"]),
            "triangles": int(pw["triangles"]),
            "surfaces": len(surf_names),
            "surface_names": surf_names,
            "length_m": pw["length_m"],
            "skins": [dst_skin_rel],
            "md3_sha256": sha256_file(dst_md3),
            "skin_sha256": sha256_file(dst_skin),
        }
        new_weapons.append(promoted_row)

        tags0_nat = read_md3_tags_native(dst_md3, 0)
        tags20_nat = read_md3_tags_native(dst_md3, 20)
        handoff_rows.append(
            {
                "slot_id": slot_id,
                "protogun_id": pw["id"],
                "source_file": pw["source_file"],
                "capacity": int(pw["capacity"]),
                "bore_count": int(pw["bore_count"]),
                "triangles": int(pw["triangles"]),
                "length_m": pw["length_m"],
                "buttstock_z_m": pw["buttstock_z_m"],
                "tag_butt_native": tags0_nat["tag_butt"],
                "tag_support_native": tags0_nat["tag_support"],
                "tag_lever_native": tags0_nat["tag_lever"],
                "tag_muzzle_native": tags0_nat["tag_muzzle"],
                "tag_cylinder_rest_native": tags0_nat["tag_cylinder"],
                "tag_cylinder_open_native": tags20_nat["tag_cylinder"],
                "primer_offset_m": pw["primer_offset_m"],
                "chamber_ring_radius_m": pw["chamber_ring_radius_m"],
                "drum_radius_m": pw["mechanism"]["drum_radius_m"],
                "drum_length_m": pw["mechanism"]["drum_length_m"],
            }
        )

    relic_manifest["weapons"] = new_weapons
    relic_manifest_path.write_text(json.dumps(relic_manifest, indent=2) + "\n", encoding="utf-8")

    # Delete ALL orphaned skins not referenced by any of the 24 active weapons
    active_skins = {skin for w in new_weapons for skin in w["skins"]}
    deleted_skins: list[str] = []
    for tga in sorted((RELIC_DIR / "skins").glob("*.tga")):
        rel = f"skins/{tga.name}"
        if rel not in active_skins:
            tga.unlink()
            deleted_skins.append(rel)

    remaining_on_disk = {f"skins/{p.name}" for p in (RELIC_DIR / "skins").glob("*.tga")}
    missing = active_skins - remaining_on_disk
    orphans = remaining_on_disk - active_skins
    assert not missing, f"Missing active skins: {missing}"
    assert not orphans, f"Orphaned skins remain: {orphans}"

    # Verify exact 6 active rifle MD3 files on disk (no extras)
    active_rifle_md3s = {Path(w["model"]).name for w in new_weapons if w["class"] == "rifle"}
    disk_rifle_md3s = {p.name for p in (RELIC_DIR / "models" / "rifle").glob("*.md3")}
    assert active_rifle_md3s == disk_rifle_md3s, f"Rifle MD3 mismatch: {disk_rifle_md3s} != {active_rifle_md3s}"

    print(f"Promoted 6 revolving lever rifles into {RELIC_DIR}")
    print(f"Deleted {len(deleted_skins)} orphaned legacy rifle skins: {deleted_skins}")
    print(f"Active skins on disk: {len(remaining_on_disk)} (0 orphaned, 0 missing)")
    print("\n--- HANDOFF SPECS (native engine space: +X right, +Y up, -Z forward, +Z rear buttstock) ---")
    for r in handoff_rows:
        print(json.dumps(r))


if __name__ == "__main__":
    promote()
