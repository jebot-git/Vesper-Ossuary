#!/usr/bin/env python3
"""Promote the 6 approved Protogun Saturn/PSX polearms into set_01_infirmary_relic.

Replaces the 6 legacy polearm MD3s in:
  prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic/models/polearm/<slot_id>.md3
and installs their 256x256 RGB555 + 4x4 Bayer TGA skins to:
  prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic/skins/<slot_id>.tga

Deletes all orphaned legacy polearm skins (checking all 24 active weapons first),
updates set_01_infirmary_relic/manifest.json with exact native blade/edge/tip metadata,
and prints full native handoff coordinates for every admitted polearm.
"""

from __future__ import annotations

import hashlib
import json
import struct
from pathlib import Path
from shutil import copy2

REPO_ROOT = Path(__file__).resolve().parents[2]
PROTO_DIR = REPO_ROOT / "prototypes" / "protogun_polearms"
RELIC_DIR = REPO_ROOT / "prototypes" / "cc0_weapon_studies" / "sets" / "set_01_infirmary_relic"

EXPECTED_MAP = {
    "merchant_scales": ("polearm_01_scythe", "scythe", False, "hooked_scythe"),
    "sunken_abbot": ("polearm_02_halb", "halberd", True, "halberd_axe_spear"),
    "tithe_chisel": ("polearm_03_axe", "halberd", False, "bearded_bardiche"),
    "bone_ladder": ("polearm_04_lanc", "halberd", True, "winged_lance"),
    "requiem_crook": ("polearm_05_yagi", "scythe", False, "curved_naginata"),
    "mourning_oar": ("polearm_06_flam", "scythe", False, "curved_glaive"),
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
        nx = 0.0 if abs(-my) < 1e-9 else round(-my, 5)
        ny = 0.0 if abs(mz) < 1e-9 else round(mz, 5)
        nz = 0.0 if abs(-mx) < 1e-9 else round(-mx, 5)
        out[tname] = [nx, ny, nz]
    return out


def verify_rigid_grip_tags(md3_path: Path) -> None:
    data = md3_path.read_bytes()
    _, _, _, _, n_frames, _, _, _, _, _, _, _ = struct.unpack_from("<4si64s9i", data, 0)
    base = read_md3_tags_native(md3_path, 0)
    for required in (
        "tag_origin",
        "tag_grip",
        "tag_support",
        "tag_support_grip",
        "tag_guard",
        "tag_head",
        "tag_tip",
        "tag_muzzle",
    ):
        assert required in base, f"{md3_path.name} missing required tag {required}"
    assert base["tag_support"] == base["tag_support_grip"], (
        f"{md3_path.name} tag_support != tag_support_grip"
    )
    for f in range(1, n_frames):
        tf = read_md3_tags_native(md3_path, f)
        for fixed in ("tag_origin", "tag_grip", "tag_support", "tag_support_grip"):
            for k in range(3):
                assert abs(tf[fixed][k] - base[fixed][k]) < 1e-5, (
                    f"{md3_path.name} {fixed} drifted at frame {f}: {tf[fixed]} vs {base[fixed]}"
                )


def promote() -> None:
    proto_manifest = json.loads((PROTO_DIR / "manifest.json").read_text(encoding="utf-8"))
    proto_by_slot = {w["balance_slot"]: w for w in proto_manifest["weapons"]}

    if set(proto_by_slot) != set(EXPECTED_MAP):
        raise ValueError(f"Mismatch between protogun polearms manifest slots and expected map: {set(proto_by_slot)}")

    relic_manifest_path = RELIC_DIR / "manifest.json"
    relic_manifest = json.loads(relic_manifest_path.read_text(encoding="utf-8"))

    new_weapons = []
    handoff_rows = []
    for row in relic_manifest["weapons"]:
        if row["class"] != "polearm":
            new_weapons.append(row)
            continue

        slot_id = row["slot_id"]
        exp_proto_id, exp_family, exp_double, exp_shape = EXPECTED_MAP[slot_id]
        pw = proto_by_slot[slot_id]
        assert pw["id"] == exp_proto_id, f"{slot_id}: expected {exp_proto_id}, got {pw['id']}"
        assert pw["balance_family"] == exp_family, f"{slot_id}: expected family {exp_family}, got {pw['balance_family']}"
        assert bool(pw["double_edged"]) == exp_double, f"{slot_id}: double_edged mismatch"
        assert pw["blade_shape"] == exp_shape, f"{slot_id}: blade_shape mismatch"
        assert int(pw["triangles"]) <= 2800, f"{slot_id}: triangles {pw['triangles']} > 2800"

        src_md3 = PROTO_DIR / pw["model"]
        src_skin = PROTO_DIR / pw["skins"][0]
        dst_md3_rel = f"models/polearm/{slot_id}.md3"
        dst_skin_rel = f"skins/{slot_id}.tga"
        dst_md3 = RELIC_DIR / dst_md3_rel
        dst_skin = RELIC_DIR / dst_skin_rel

        if dst_md3.exists():
            dst_md3.unlink()
        surf_names = patch_md3_shaders(src_md3, dst_md3, slot_id, dst_skin_rel)
        assert len(surf_names) == 1, f"Expected 1 surface in {dst_md3}, got {surf_names}"
        verify_rigid_grip_tags(dst_md3)

        copy2(src_skin, dst_skin)
        tags0_nat = read_md3_tags_native(dst_md3, 0)

        legacy_label = row.get("legacy_label", row.get("label", slot_id))
        promoted_row = {
            "slot_id": slot_id,
            "label": pw["label"],
            "legacy_label": legacy_label,
            "protogun_id": pw["id"],
            "archetype": pw["archetype"],
            "class": "polearm",
            "balance_family": pw["balance_family"],
            "model": dst_md3_rel,
            "frames": int(pw["frames"]),
            "fps": int(pw["fps"]),
            "clips": pw["clips"],
            "tags": pw["tags"],
            "mechanism": None,
            "texture_style": "sega_saturn_psx_rgb555_bayer4x4",
            "source_file": pw["source_file"],
            "source_sha256": pw["source_sha256"],
            "vertices": int(pw["vertices"]),
            "triangles": int(pw["triangles"]),
            "surfaces": len(surf_names),
            "length_m": pw["length_m"],
            "total_length_m": pw["total_length_m"],
            "hilt_span_m": pw["hilt_span_m"],
            "flex_start_m": pw["flex_start_m"],
            "support_x_m": pw["support_x_m"],
            "head_x_m": pw["head_x_m"],
            "distal_length_m": pw["distal_length_m"],
            "reach_m": pw["reach_m"],
            "tip_pos_m": pw["tip_pos_m"],
            "muzzle_pos_m": pw["muzzle_pos_m"],
            "blade_shape": pw["blade_shape"],
            "double_edged": bool(pw["double_edged"]),
            "blade_start_native": tags0_nat["tag_head"],
            "blade_tip_native": tags0_nat["tag_tip"],
            "tag_support_native": tags0_nat["tag_support"],
            "tag_head_native": tags0_nat["tag_head"],
            "tag_tip_native": tags0_nat["tag_tip"],
            "edge_dir": pw["edge_dir_native"],
            "edge_dir_native": pw["edge_dir_native"],
            "tip_dir": pw["tip_stab_dir_native"],
            "tip_dir_native": pw["tip_stab_dir_native"],
            "tip_stab_dir_native": pw["tip_stab_dir_native"],
            "blade_flat_normal": pw["blade_flat_normal"],
            "edge_dir_md3": pw["edge_dir_md3"],
            "tip_dir_md3": pw["tip_stab_dir_md3"],
            "tip_stab_dir_md3": pw["tip_stab_dir_md3"],
            "blade_flex": pw["blade_flex"],
            "skins": [dst_skin_rel],
            "md3_sha256": sha256_file(dst_md3),
            "skin_sha256": sha256_file(dst_skin),
        }
        new_weapons.append(promoted_row)

        handoff_rows.append(
            {
                "code": pw["code"],
                "slot_id": slot_id,
                "family": pw["balance_family"],
                "source_file": pw["source_file"],
                "triangles": int(pw["triangles"]),
                "length_m": pw["length_m"],
                "tag_support": tags0_nat["tag_support"],
                "tag_head": tags0_nat["tag_head"],
                "tag_tip": tags0_nat["tag_tip"],
                "edge_dir": pw["edge_dir_native"],
                "double_edged": bool(pw["double_edged"]),
                "blade_shape": pw["blade_shape"],
                "tip_stab_dir": pw["tip_stab_dir_native"],
                "hilt_span_m": pw["hilt_span_m"],
                "flex_start_m": pw["flex_start_m"],
            }
        )

    relic_manifest["weapons"] = new_weapons
    relic_manifest_path.write_text(json.dumps(relic_manifest, indent=2) + "\n", encoding="utf-8")

    # Delete ONLY orphaned skins not referenced by ANY of the 24 active weapons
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
    assert len(remaining_on_disk) == 24, f"Expected 24 active skins, found {len(remaining_on_disk)}"

    # Verify exact 6 active polearm MD3 files on disk (no extras)
    active_pole_md3s = {Path(w["model"]).name for w in new_weapons if w["class"] == "polearm"}
    disk_pole_md3s = {p.name for p in (RELIC_DIR / "models" / "polearm").glob("*.md3")}
    assert active_pole_md3s == disk_pole_md3s, f"Polearm MD3 mismatch: {disk_pole_md3s} != {active_pole_md3s}"

    print(f"Promoted 6 Saturn/PSX polearms into {RELIC_DIR}")
    print(f"Deleted {len(deleted_skins)} orphaned legacy polearm skins: {deleted_skins}")
    print(f"Active skins on disk: {len(remaining_on_disk)} (0 orphaned, 0 missing)")
    print("\n--- HANDOFF SPECS (native engine space: +X right, +Y up, -Z forward) ---")
    for r in handoff_rows:
        print(json.dumps(r))


if __name__ == "__main__":
    promote()
