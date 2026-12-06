#!/usr/bin/env python3
"""Build Floors 5-8 Saturn/PSX multi-surface MD3 Bosses via Forma MCP.

Bosses built:
  - boss_floor_05 (Floor 5 — Flooded Chancel / Nave): Drowned Choir Behemoth
  - boss_floor_06 (Floor 6 — Astral Scriptorium / Belfry): Pendular Clockwork Archon
  - boss_floor_07 (Floor 7 — Mourning Viaduct / Catacomb): Coffin-Palanquin Ossuary Colossus
  - boss_floor_08 (Floor 8 — Inverted Reliquary / Sanctum): Grand Winged Ossuary Sovereign

Outputs:
  - prototypes/psx_boss_roster/forma_previews/boss_floor_05..08.png
  - prototypes/psx_boss_roster/models/boss_floor_05..08.md3
  - prototypes/psx_boss_roster/skins/boss_floor_05..08.tga
  - prototypes/psx_boss_roster/meta_5_8.json
  - prototypes/psx_boss_roster/manifest.json (when --merge-manifest or meta_1_4.json present)

Contract (shared with @boss-models-a & @boss-combat-runtime):
  - 6 exact MD3 surfaces (auto_split=False, each <=1365 tris, <=4096 verts, total <=4800 tris):
      torso_base, core_seal, weapon_arm, offhand_arm, head_crown, legs_lower
  - 64 frames @ 15 fps:
      rest [0,1], idle [1,12], stalk [13,12], strike_heavy [25,12] (peak 31),
      phase_enrage [37,10], stagger [47,7], sever_recoil [54,6], corpse [60,4]
  - 7 boss tags + tag_weakpoint alias at tag_core:
      tag_origin, tag_center, tag_head, tag_weapon, tag_offhand, tag_core, tag_legs, tag_weakpoint
  - MD3 coordinates: +X forward, +Y left, +Z up, 32 units/m, grounded z_min = 0.000 m.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import os
import struct
import subprocess
import sys
from pathlib import Path
from typing import Any

import numpy as np

THIS_DIR = Path(__file__).resolve().parent
PROTOTYPES_DIR = THIS_DIR.parent
REPO_ROOT = PROTOTYPES_DIR.parent
ROSTER_DIR = PROTOTYPES_DIR / "cc0_enemy_roster"
PSX_DIR = PROTOTYPES_DIR / "cc0_enemy_roster_psx"

for _p in (str(ROSTER_DIR), str(PSX_DIR)):
    if _p not in sys.path:
        sys.path.insert(0, _p)

from md3_writer import read_md3, validate_md3, write_md3  # noqa: E402
from psx_painter import ATLAS_ZONES, author_psx_atlas, quantize_rgb555_bayer  # noqa: E402

SURFACE_ORDER = (
    "torso_base",
    "core_seal",
    "weapon_arm",
    "offhand_arm",
    "head_crown",
    "legs_lower",
)

BOSS_TAGS = (
    "tag_origin",
    "tag_center",
    "tag_head",
    "tag_weapon",
    "tag_offhand",
    "tag_core",
    "tag_legs",
    "tag_weakpoint",
)

NUM_FRAMES = 64
FPS = 15
ATTACK_PEAK_FRAME = 31
MAX_TOTAL_TRIS = 4800
MAX_SURFACE_TRIS = 1365
MAX_SURFACE_VERTS = 4096

CLIPS: dict[str, dict[str, int]] = {
    "rest": {"start": 0, "count": 1},
    "idle": {"start": 1, "count": 12},
    "stalk": {"start": 13, "count": 12},
    "strike_heavy": {"start": 25, "count": 12},
    "phase_enrage": {"start": 37, "count": 10},
    "stagger": {"start": 47, "count": 7},
    "sever_recoil": {"start": 54, "count": 6},
    "corpse": {"start": 60, "count": 4},
}


# ---------------------------------------------------------------------------
# Forma MCP JSON-RPC Client (eval, inspect, tx, export)
# ---------------------------------------------------------------------------
class FormaMcpClient:
    """Drives the local `forma-mcp` server over stdio JSON-RPC."""

    def __init__(self) -> None:
        env = dict(os.environ)
        tmp_dir = REPO_ROOT / "build" / ".tmp"
        tmp_dir.mkdir(parents=True, exist_ok=True)
        env.setdefault("TMPDIR", str(tmp_dir))
        self.proc = subprocess.Popen(
            ["forma-mcp"],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            cwd=str(REPO_ROOT),
            env=env,
        )
        self._id = 0
        self._rpc(
            "initialize",
            {
                "protocolVersion": "2024-11-05",
                "capabilities": {},
                "clientInfo": {"name": "vesper-boss-builder", "version": "1.0"},
            },
        )
        self._notify("notifications/initialized", {})

    def _notify(self, method: str, params: dict[str, Any]) -> None:
        assert self.proc.stdin is not None
        msg = {"jsonrpc": "2.0", "method": method, "params": params}
        self.proc.stdin.write(json.dumps(msg) + "\n")
        self.proc.stdin.flush()

    def _rpc(self, method: str, params: dict[str, Any]) -> dict[str, Any]:
        assert self.proc.stdin is not None and self.proc.stdout is not None
        self._id += 1
        req_id = self._id
        msg = {"jsonrpc": "2.0", "id": req_id, "method": method, "params": params}
        self.proc.stdin.write(json.dumps(msg) + "\n")
        self.proc.stdin.flush()
        while True:
            line = self.proc.stdout.readline()
            if not line:
                err = self.proc.stderr.read() if self.proc.stderr else ""
                raise RuntimeError(f"forma-mcp closed unexpectedly: {err}")
            obj = json.loads(line)
            if obj.get("id") == req_id:
                if "error" in obj:
                    raise RuntimeError(f"forma-mcp error: {obj['error']}")
                return obj["result"]

    def call(self, tool_name: str, arguments: dict[str, Any]) -> str:
        res = self._rpc("tools/call", {"name": tool_name, "arguments": arguments})
        texts = [c.get("text", "") for c in res.get("content", []) if c.get("type") == "text"]
        out = "\n".join(texts)
        if res.get("isError"):
            raise RuntimeError(f"forma-mcp {tool_name} failed:\n{out}")
        return out

    def reset(self) -> str:
        return self.call("tx", {"action": "reset"})

    def eval(self, code: str, strict: bool = True) -> str:
        return self.call("eval", {"code": code, "strict": strict})

    def inspect(self) -> str:
        return self.call("inspect", {})

    def export(self, path: Path, scene: bool = True, size: int | None = None) -> str:
        path.parent.mkdir(parents=True, exist_ok=True)
        args: dict[str, Any] = {"path": str(path), "scene": scene}
        if size is not None:
            args["size"] = int(size)
        return self.call("export", args)

    def close(self) -> None:
        try:
            if self.proc.stdin:
                self.proc.stdin.close()
            self.proc.wait(timeout=5)
        except Exception:
            self.proc.kill()


# ---------------------------------------------------------------------------
# Pure Python GLB Reader (preserves Forma part names & Z-up coordinates)
# ---------------------------------------------------------------------------
def _read_accessor(gltf: dict[str, Any], blob: bytes, acc_idx: int) -> np.ndarray:
    acc = gltf["accessors"][acc_idx]
    bv = gltf["bufferViews"][acc["bufferView"]]
    off = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
    ctype = acc["componentType"]
    dtype_map = {
        5120: np.int8,
        5121: np.uint8,
        5122: np.int16,
        5123: np.uint16,
        5125: np.uint32,
        5126: np.float32,
    }
    count_map = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}
    dt = dtype_map[ctype]
    comps = count_map[acc["type"]]
    arr = np.frombuffer(blob, dtype=dt, count=acc["count"] * comps, offset=off).copy()
    if comps > 1:
        arr = arr.reshape(acc["count"], comps)
    return arr


def load_forma_glb_parts(glb_path: Path) -> list[tuple[str, np.ndarray, np.ndarray]]:
    """Read Forma GLB scene nodes and convert glTF Y-up back to Forma/MD3 Z-up.

    glTF export maps Forma (x, y, z) -> glTF (x, z, -y).
    Inverse right-handed rotation (+90 deg X): (x, y, z)_md3 = (gx, -gz, gy).
    Returns list of (node_name, positions_m [V,3], tris [T,3]).
    """
    data = glb_path.read_bytes()
    magic, version, _length = struct.unpack_from("<4sII", data, 0)
    if magic != b"glTF" or version != 2:
        raise ValueError(f"Not a GLB v2 file: {glb_path}")
    jlen, jtype = struct.unpack_from("<II", data, 12)
    if jtype != 0x4E4F534A:
        raise ValueError(f"Invalid GLB JSON chunk in {glb_path}")
    gltf = json.loads(data[20 : 20 + jlen].decode("utf-8"))
    blen, btype = struct.unpack_from("<II", data, 20 + jlen)
    if btype != 0x004E4942:
        raise ValueError(f"Invalid GLB BIN chunk in {glb_path}")
    blob = data[28 + jlen : 28 + jlen + blen]

    parts: list[tuple[str, np.ndarray, np.ndarray]] = []
    for node in gltf.get("nodes", []):
        if "mesh" not in node:
            continue
        name = node.get("name", f"mesh_{node['mesh']}")
        mesh = gltf["meshes"][node["mesh"]]
        all_pos = []
        all_tris = []
        v_base = 0
        for prim in mesh["primitives"]:
            pos_g = _read_accessor(gltf, blob, prim["attributes"]["POSITION"]).astype(np.float64)
            # Convert glTF Y-up -> Forma/MD3 Z-up (+X fwd, +Y left, +Z up)
            pos = np.empty_like(pos_g)
            pos[:, 0] = pos_g[:, 0]
            pos[:, 1] = -pos_g[:, 2]
            pos[:, 2] = pos_g[:, 1]

            if "indices" in prim:
                idx = _read_accessor(gltf, blob, prim["indices"]).astype(np.int32).reshape(-1, 3)
            else:
                idx = np.arange(len(pos), dtype=np.int32).reshape(-1, 3)
            all_pos.append(pos)
            all_tris.append(idx + v_base)
            v_base += len(pos)
        if all_pos:
            parts.append((name, np.concatenate(all_pos, axis=0), np.concatenate(all_tris, axis=0)))
    return parts


# ---------------------------------------------------------------------------
# Forma-Pipe Boss Recipes (Floors 5–8)
# Coordinate system: +X forward, +Y left (offhand), -Y right (weapon), +Z up, z0=0.000
# Part naming: <surface>__<uv_zone>__<subpart>
# Strict angular low-poly horror: flat facets, 4/6/8-sided prisms, extrude2d, loft.
# ---------------------------------------------------------------------------

FORMA_BOSS_05 = r"""
# Floor 5 — Flooded Chancel / Nave: Drowned Choir Behemoth (~2.95m tall)
# Barnacle-crusted bronze bell-mitre, heavy swinging thurible-flail, ribcage reliquary lantern.

# --- LEGS_LOWER (z = 0.00..1.04) ---
legs_lower__primary__foot_r = cone(0.28, 0.20, 0.22, segs=6, z0=0.0) | scale(1.25, 0.95, 1.0) | move(0.06, -0.34, 0.0) | mat("drowned_bronze", color=(0.22, 0.36, 0.33), metallic=0.5, roughness=0.72)
legs_lower__primary__foot_l = cone(0.28, 0.20, 0.22, segs=6, z0=0.0) | scale(1.25, 0.95, 1.0) | move(0.06, 0.34, 0.0) | mat("drowned_bronze", color=(0.22, 0.36, 0.33), metallic=0.5, roughness=0.72)
legs_lower__bone_horn__claw_r1 = box(0.24, 0.07, 0.10, z0=0.0) | move(0.28, -0.42, 0.0) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)
legs_lower__bone_horn__claw_r2 = box(0.26, 0.07, 0.10, z0=0.0) | move(0.30, -0.26, 0.0) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)
legs_lower__bone_horn__claw_l1 = box(0.24, 0.07, 0.10, z0=0.0) | move(0.28, 0.42, 0.0) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)
legs_lower__bone_horn__claw_l2 = box(0.26, 0.07, 0.10, z0=0.0) | move(0.30, 0.26, 0.0) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)

legs_lower__secondary__shin_r = cone(0.21, 0.25, 0.56, segs=6, z0=0.16) | rot(0, -6, 0) | move(0.0, -0.34, 0.0) | mat("choir_oxblood", color=(0.38, 0.18, 0.17), metallic=0.15, roughness=0.82)
legs_lower__secondary__shin_l = cone(0.21, 0.25, 0.56, segs=6, z0=0.16) | rot(0, -6, 0) | move(0.0, 0.34, 0.0) | mat("choir_oxblood", color=(0.38, 0.18, 0.17), metallic=0.15, roughness=0.82)
legs_lower__primary__thigh_r = cone(0.24, 0.28, 0.44, segs=6, z0=0.62) | rot(0, 8, 0) | move(-0.04, -0.32, 0.0) | mat("drowned_bronze", color=(0.22, 0.36, 0.33), metallic=0.5, roughness=0.72)
legs_lower__primary__thigh_l = cone(0.24, 0.28, 0.44, segs=6, z0=0.62) | rot(0, 8, 0) | move(-0.04, 0.32, 0.0) | mat("drowned_bronze", color=(0.22, 0.36, 0.33), metallic=0.5, roughness=0.72)
legs_lower__bone_horn__knee_r = cone(0.11, 0.02, 0.24, segs=4) | rot(0, 72, 0) | move(0.20, -0.34, 0.66) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)
legs_lower__bone_horn__knee_l = cone(0.11, 0.02, 0.24, segs=4) | rot(0, 72, 0) | move(0.20, 0.34, 0.66) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)

# --- TORSO_BASE (hunched choir-nave ribcage bulk + bronze pauldrons + chasuble + rib-frame) ---
torso_base__primary__pelvis = cone(0.46, 0.54, 0.38, segs=6, z0=0.90) | scale(0.85, 1.15, 1.0) | mat("drowned_bronze", color=(0.22, 0.36, 0.33), metallic=0.5, roughness=0.72)
torso_base__primary__back_hull = loft([
  (1.20, [(-0.42,-0.48),(-0.04,-0.46),(-0.04,0.46),(-0.42,0.48)]),
  (1.72, [(-0.56,-0.64),(-0.06,-0.58),(-0.06,0.58),(-0.56,0.64)]),
  (2.26, [(-0.44,-0.56),(0.16,-0.50),(0.16,0.50),(-0.44,0.56)])
], segs=8) | mat("drowned_bronze", color=(0.22, 0.36, 0.33), metallic=0.5, roughness=0.72)

# Flared choir mantle / chasuble hanging panels
torso_base__secondary__chasuble_front = extrude2d([(-0.24,0.0),(0.24,0.0),(0.14,-0.56),(-0.14,-0.56)], -0.05, 0.05) | rot(90, 0, 90) | move(0.32, 0.0, 1.20) | mat("choir_oxblood", color=(0.38, 0.18, 0.17), metallic=0.15, roughness=0.82)
torso_base__secondary__chasuble_back = extrude2d([(-0.44,0.0),(0.44,0.0),(0.32,-0.92),(-0.32,-0.92)], -0.06, 0.06) | rot(90, 0, 90) | move(-0.40, 0.0, 1.54) | mat("choir_oxblood", color=(0.38, 0.18, 0.17), metallic=0.15, roughness=0.82)

# Massive bronze shoulder-belfry pauldrons
torso_base__secondary__pauldron_r = cone(0.40, 0.24, 0.44, segs=6) | rot(24, 0, 0) | move(0.02, -0.66, 2.08) | mat("choir_oxblood", color=(0.38, 0.18, 0.17), metallic=0.15, roughness=0.82)
torso_base__secondary__pauldron_l = cone(0.40, 0.24, 0.44, segs=6) | rot(-24, 0, 0) | move(0.02, 0.66, 2.08) | mat("choir_oxblood", color=(0.38, 0.18, 0.17), metallic=0.15, roughness=0.82)

# Open front ribcage bars framing the reliquary lantern cavity
torso_base__bone_horn__rib_r1 = box(0.46, 0.075, 0.075) | rot(0, 10, 26) | move(0.16, -0.34, 1.44) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)
torso_base__bone_horn__rib_r2 = box(0.50, 0.075, 0.075) | rot(0, 6, 24) | move(0.18, -0.38, 1.66) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)
torso_base__bone_horn__rib_r3 = box(0.48, 0.075, 0.075) | rot(0, -4, 22) | move(0.16, -0.36, 1.88) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)
torso_base__bone_horn__rib_l1 = box(0.46, 0.075, 0.075) | rot(0, 10, -26) | move(0.16, 0.34, 1.44) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)
torso_base__bone_horn__rib_l2 = box(0.50, 0.075, 0.075) | rot(0, 6, -24) | move(0.18, 0.38, 1.66) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)
torso_base__bone_horn__rib_l3 = box(0.48, 0.075, 0.075) | rot(0, -4, -22) | move(0.16, 0.36, 1.88) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)

# Dorsal barnacle spires along hunched back
torso_base__bone_horn__barnacle_1 = cone(0.15, 0.04, 0.38, segs=5) | rot(0, -48, 0) | move(-0.52, 0.0, 2.02) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)
torso_base__bone_horn__barnacle_2 = cone(0.12, 0.03, 0.32, segs=5) | rot(18, -42, 0) | move(-0.46, -0.26, 2.18) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)
torso_base__bone_horn__barnacle_3 = cone(0.12, 0.03, 0.32, segs=5) | rot(-18, -42, 0) | move(-0.46, 0.26, 2.18) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)

# --- CORE_SEAL (Ribcage Reliquary Lantern nested in chest cavity) ---
core_seal__weak_accent__lantern_top = cone(0.22, 0.03, 0.28, segs=6, z0=1.64) | move(0.18, 0.0, 0.0) | mat("abyssal_glow", color=(0.22, 0.95, 0.78), metallic=0.0, roughness=0.2)
core_seal__weak_accent__lantern_bot = cone(0.03, 0.22, 0.26, segs=6, z0=1.38) | move(0.18, 0.0, 0.0) | mat("abyssal_glow", color=(0.22, 0.95, 0.78), metallic=0.0, roughness=0.2)
core_seal__bone_horn__cage_ring = box(0.08, 0.44, 0.06, at=(0.24, 0.0, 1.64)) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)
core_seal__bone_horn__cage_bar = box(0.08, 0.06, 0.52, at=(0.24, 0.0, 1.64)) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)

# --- WEAPON_ARM (-Y right: connected brute arm + swinging bronze thurible-flail) ---
weapon_arm__primary__upper = cone(0.19, 0.23, 0.62, segs=6) | rot(16, 10, 0) | move(0.06, -0.74, 1.72) | mat("drowned_bronze", color=(0.22, 0.36, 0.33), metallic=0.5, roughness=0.72)
weapon_arm__primary__elbow = cyl(0.20, 0.22, segs=6, axis=y, at=(0.12, -0.82, 1.44)) | mat("drowned_bronze", color=(0.22, 0.36, 0.33), metallic=0.5, roughness=0.72)
weapon_arm__secondary__forearm = cone(0.20, 0.17, 0.56, segs=6) | rot(6, 72, 0) | move(0.36, -0.84, 1.40) | mat("choir_oxblood", color=(0.38, 0.18, 0.17), metallic=0.15, roughness=0.82)
# Heavy flail haft firmly gripped in forearm
weapon_arm__bone_horn__haft = cyl(0.055, 0.98, segs=6) | rot(0, 74, 0) | move(0.70, -0.84, 1.42) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)
# Overlapping chain links drooping from haft tip
weapon_arm__bone_horn__chain_1 = box(0.09, 0.09, 0.26, at=(1.12, -0.84, 1.38)) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)
weapon_arm__bone_horn__chain_2 = box(0.09, 0.09, 0.26, at=(1.14, -0.84, 1.16)) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)
# Massive octagonal spiked bronze thurible-censer head
weapon_arm__primary__censer_top = cone(0.31, 0.10, 0.28, segs=6, z0=0.82) | move(1.14, -0.84, 0.0) | mat("drowned_bronze", color=(0.22, 0.36, 0.33), metallic=0.5, roughness=0.72)
weapon_arm__primary__censer_bot = cone(0.08, 0.31, 0.30, segs=6, z0=0.52) | move(1.14, -0.84, 0.0) | mat("drowned_bronze", color=(0.22, 0.36, 0.33), metallic=0.5, roughness=0.72)
weapon_arm__weak_accent__censer_slit = cyl(0.28, 0.11, segs=6, at=(1.14, -0.84, 0.82)) | mat("abyssal_glow", color=(0.22, 0.95, 0.78), metallic=0.0, roughness=0.2)
weapon_arm__bone_horn__spike_1 = cone(0.06, 0.01, 0.24, segs=4) | rot(0, 90, 0) | move(1.44, -0.84, 0.82) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)
weapon_arm__bone_horn__spike_2 = cone(0.06, 0.01, 0.24, segs=4) | rot(90, 0, 0) | move(1.14, -1.14, 0.82) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)
weapon_arm__bone_horn__spike_3 = cone(0.06, 0.01, 0.24, segs=4) | rot(-90, 0, 0) | move(1.14, -0.54, 0.82) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)
weapon_arm__bone_horn__spike_4 = cone(0.07, 0.01, 0.24, segs=4) | rot(180, 0, 0) | move(1.14, -0.84, 0.44) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)

# --- OFFHAND_ARM (+Y left: connected brute claw arm + chancel-gate anchor-claw buckler) ---
offhand_arm__primary__upper = cone(0.19, 0.23, 0.62, segs=6) | rot(-16, 10, 0) | move(0.06, 0.74, 1.72) | mat("drowned_bronze", color=(0.22, 0.36, 0.33), metallic=0.5, roughness=0.72)
offhand_arm__primary__elbow = cyl(0.20, 0.22, segs=6, axis=y, at=(0.12, 0.82, 1.44)) | mat("drowned_bronze", color=(0.22, 0.36, 0.33), metallic=0.5, roughness=0.72)
offhand_arm__secondary__forearm = cone(0.20, 0.17, 0.56, segs=6) | rot(-6, 68, 0) | move(0.36, 0.84, 1.40) | mat("choir_oxblood", color=(0.38, 0.18, 0.17), metallic=0.15, roughness=0.82)
offhand_arm__secondary__buckler = extrude2d([(-0.28,-0.48),(0.28,-0.48),(0.36,0.12),(0.0,0.56),(-0.36,0.12)], -0.055, 0.055) | rot(90, 0, 62) | move(0.62, 0.86, 1.28) | mat("choir_oxblood", color=(0.38, 0.18, 0.17), metallic=0.15, roughness=0.82)
offhand_arm__bone_horn__anchor_1 = cone(0.07, 0.01, 0.44, segs=4) | rot(0, 74, -18) | move(0.84, 0.96, 1.18) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)
offhand_arm__bone_horn__anchor_2 = cone(0.07, 0.01, 0.48, segs=4) | rot(0, 82, 0) | move(0.88, 0.80, 1.22) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)
offhand_arm__bone_horn__anchor_3 = cone(0.07, 0.01, 0.42, segs=4) | rot(0, 74, 18) | move(0.82, 0.66, 1.18) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)

# --- HEAD_CROWN (Barnacle-crusted bronze bell-mitre + angler lure stalk, z=2.14..2.95) ---
head_crown__primary__bell_rim = cone(0.48, 0.36, 0.18, segs=6, z0=2.12) | move(0.14, 0.0, 0.0) | mat("drowned_bronze", color=(0.22, 0.36, 0.33), metallic=0.5, roughness=0.72)
head_crown__primary__bell_skirt = cone(0.38, 0.28, 0.28, segs=6, z0=2.26) | move(0.14, 0.0, 0.0) | mat("drowned_bronze", color=(0.22, 0.36, 0.33), metallic=0.5, roughness=0.72)
head_crown__secondary__mitre_dome = cone(0.28, 0.11, 0.44, segs=6, z0=2.50) | move(0.12, 0.0, 0.0) | mat("choir_oxblood", color=(0.38, 0.18, 0.17), metallic=0.15, roughness=0.82)
head_crown__bone_horn__mitre_spire_l = cone(0.10, 0.02, 0.34, segs=4) | rot(-16, 0, 0) | move(0.12, 0.18, 2.78) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)
head_crown__bone_horn__mitre_spire_r = cone(0.10, 0.02, 0.34, segs=4) | rot(16, 0, 0) | move(0.12, -0.18, 2.78) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)
head_crown__bone_horn__bell_barnacle = cone(0.11, 0.03, 0.24, segs=5) | rot(26, 20, 0) | move(0.24, -0.26, 2.48) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)
head_crown__weak_accent__visor_slit = box(0.16, 0.38, 0.08, at=(0.40, 0.0, 2.34)) | mat("abyssal_glow", color=(0.22, 0.95, 0.78), metallic=0.0, roughness=0.2)
head_crown__bone_horn__lure_stalk = box(0.46, 0.05, 0.05) | rot(0, 22, 0) | move(0.44, 0.0, 2.66) | mat("sea_bone", color=(0.76, 0.72, 0.59), metallic=0.0, roughness=0.8)
head_crown__weak_accent__lure_bulb = cone(0.11, 0.02, 0.18, segs=6) | rot(180, 0, 0) | move(0.66, 0.0, 2.50) | mat("abyssal_glow", color=(0.22, 0.95, 0.78), metallic=0.0, roughness=0.2)
"""


FORMA_BOSS_06 = r"""
# Floor 6 — Astral Scriptorium / Belfry: Pendular Clockwork Archon (~3.15m tall)
# Hollow octagonal spiked brass astrolabe halo, pendulum-glaive arm, wide suspended scroll-wing mantles.

# --- LEGS_LOWER (Tall stilt-strider brass belfry legs, z = 0.00..1.18) ---
legs_lower__primary__foot_r = extrude2d([(-0.22,-0.12),(0.26,-0.16),(0.36,0.0),(0.26,0.16),(-0.22,0.12)], 0.0, 0.14) | move(0.04, -0.32, 0.0) | mat("belfry_brass", color=(0.68, 0.52, 0.24), metallic=0.85, roughness=0.35)
legs_lower__primary__foot_l = extrude2d([(-0.22,-0.12),(0.26,-0.16),(0.36,0.0),(0.26,0.16),(-0.22,0.12)], 0.0, 0.14) | move(0.04, 0.32, 0.0) | mat("belfry_brass", color=(0.68, 0.52, 0.24), metallic=0.85, roughness=0.35)
legs_lower__bone_horn__stilt_r = cone(0.10, 0.13, 0.68, segs=6, z0=0.12) | rot(0, -8, 0) | move(-0.02, -0.32, 0.0) | mat("clock_steel", color=(0.76, 0.75, 0.70), metallic=0.8, roughness=0.3)
legs_lower__bone_horn__stilt_l = cone(0.10, 0.13, 0.68, segs=6, z0=0.12) | rot(0, -8, 0) | move(-0.02, 0.32, 0.0) | mat("clock_steel", color=(0.76, 0.75, 0.70), metallic=0.8, roughness=0.3)
legs_lower__primary__knee_r = cyl(0.15, 0.20, segs=6, axis=y, at=(0.04, -0.32, 0.76)) | mat("belfry_brass", color=(0.68, 0.52, 0.24), metallic=0.85, roughness=0.35)
legs_lower__primary__knee_l = cyl(0.15, 0.20, segs=6, axis=y, at=(0.04, 0.32, 0.76)) | mat("belfry_brass", color=(0.68, 0.52, 0.24), metallic=0.85, roughness=0.35)
legs_lower__primary__thigh_r = cone(0.14, 0.19, 0.48, segs=6, z0=0.74) | rot(0, 10, 0) | move(0.0, -0.30, 0.0) | mat("belfry_brass", color=(0.68, 0.52, 0.24), metallic=0.85, roughness=0.35)
legs_lower__primary__thigh_l = cone(0.14, 0.19, 0.48, segs=6, z0=0.74) | rot(0, 10, 0) | move(0.0, 0.30, 0.0) | mat("belfry_brass", color=(0.68, 0.52, 0.24), metallic=0.85, roughness=0.35)

# --- TORSO_BASE (Hexagonal belfry clockwork chassis + escapement wheel + symmetrical scroll-wing mantles) ---
torso_base__primary__pelvis = cone(0.32, 0.24, 0.36, segs=6, z0=1.12) | mat("belfry_brass", color=(0.68, 0.52, 0.24), metallic=0.85, roughness=0.35)
torso_base__primary__spine = box(0.28, 0.52, 0.90, z0=1.40) | move(-0.14, 0.0, 0.0) | mat("belfry_brass", color=(0.68, 0.52, 0.24), metallic=0.85, roughness=0.35)
torso_base__primary__shoulder_yoke = box(0.38, 1.24, 0.24, at=(0.0, 0.0, 2.22)) | mat("belfry_brass", color=(0.68, 0.52, 0.24), metallic=0.85, roughness=0.35)

# Open octagonal chest dial-frame framing core_seal
torso_base__bone_horn__dial_ring = extrude2d(
  [(-0.32,-0.14),(-0.14,-0.32),(0.14,-0.32),(0.32,-0.14),(0.32,0.14),(0.14,0.32),(-0.14,0.32),(-0.32,0.14)],
  -0.05, 0.05,
  holes=[[(-0.22,-0.09),(-0.09,-0.22),(0.09,-0.22),(0.22,-0.09),(0.22,0.09),(0.09,0.22),(-0.09,0.22),(-0.22,0.09)]]
) | rot(0, 90, 0) | move(0.16, 0.0, 1.79) | mat("clock_steel", color=(0.76, 0.75, 0.70), metallic=0.8, roughness=0.3)

# Dorsal clockwork escapement wheel & axle struts
torso_base__bone_horn__back_gear = cyl(0.46, 0.09, segs=8, axis=x, at=(-0.34, 0.0, 1.88)) | mat("clock_steel", color=(0.76, 0.75, 0.70), metallic=0.8, roughness=0.3)
torso_base__primary__gear_tooth_1 = box(0.10, 0.10, 1.12, at=(-0.34, 0.0, 1.88)) | mat("belfry_brass", color=(0.68, 0.52, 0.24), metallic=0.85, roughness=0.35)
torso_base__primary__gear_tooth_2 = box(0.10, 1.12, 0.10, at=(-0.34, 0.0, 1.88)) | mat("belfry_brass", color=(0.68, 0.52, 0.24), metallic=0.85, roughness=0.35)

# Symmetrical suspended scroll-wing mantles fanning WIDE out behind the shoulders (in Y-Z plane swept back!)
torso_base__primary__wing_strut_r = box(0.08, 0.96, 0.08) | rot(-18, 0, -24) | move(-0.38, -0.74, 2.26) | mat("belfry_brass", color=(0.68, 0.52, 0.24), metallic=0.85, roughness=0.35)
torso_base__primary__wing_strut_l = box(0.08, 0.96, 0.08) | rot(18, 0, 24) | move(-0.38, 0.74, 2.26) | mat("belfry_brass", color=(0.68, 0.52, 0.24), metallic=0.85, roughness=0.35)
torso_base__secondary__scroll_r1 = box(0.05, 0.42, 0.86) | rot(-12, 0, -24) | move(-0.42, -0.78, 1.94) | mat("script_vellum", color=(0.66, 0.56, 0.42), metallic=0.0, roughness=0.85)
torso_base__secondary__scroll_r2 = box(0.05, 0.34, 0.98) | rot(-18, 0, -24) | move(-0.56, -1.14, 2.02) | mat("script_vellum", color=(0.66, 0.56, 0.42), metallic=0.0, roughness=0.85)
torso_base__secondary__scroll_l1 = box(0.05, 0.42, 0.86) | rot(12, 0, 24) | move(-0.42, 0.78, 1.94) | mat("script_vellum", color=(0.66, 0.56, 0.42), metallic=0.0, roughness=0.85)
torso_base__secondary__scroll_l2 = box(0.05, 0.34, 0.98) | rot(18, 0, 24) | move(-0.56, 1.14, 2.02) | mat("script_vellum", color=(0.66, 0.56, 0.42), metallic=0.0, roughness=0.85)
torso_base__secondary__stole_front = extrude2d([(-0.16,0.0),(0.16,0.0),(0.10,-0.78),(-0.10,-0.78)], -0.025, 0.025) | rot(90, 0, 90) | move(0.24, 0.0, 1.44) | mat("script_vellum", color=(0.66, 0.56, 0.42), metallic=0.0, roughness=0.85)

# --- CORE_SEAL (Sapphire astral pendulum-lens core inside chest dial) ---
core_seal__weak_accent__lens_a = cone(0.20, 0.02, 0.24, segs=6, z0=1.79) | move(0.14, 0.0, 0.0) | mat("astral_sapphire", color=(0.24, 0.68, 1.0), metallic=0.1, roughness=0.15)
core_seal__weak_accent__lens_b = cone(0.02, 0.20, 0.24, segs=6, z0=1.55) | move(0.14, 0.0, 0.0) | mat("astral_sapphire", color=(0.24, 0.68, 1.0), metallic=0.1, roughness=0.15)
core_seal__primary__gimbal = cyl(0.22, 0.06, segs=6, axis=x, at=(0.14, 0.0, 1.79)) | mat("belfry_brass", color=(0.68, 0.52, 0.24), metallic=0.85, roughness=0.35)

# --- WEAPON_ARM (-Y right: solidly connected brass arm + massive Pendulum-Glaive) ---
weapon_arm__primary__shoulder = cone(0.23, 0.14, 0.28, segs=6) | rot(26, 0, 0) | move(0.02, -0.68, 2.20) | mat("belfry_brass", color=(0.68, 0.52, 0.24), metallic=0.85, roughness=0.35)
weapon_arm__primary__upper = cyl(0.10, 0.62, segs=6) | rot(10, 14, 0) | move(0.10, -0.74, 1.88) | mat("belfry_brass", color=(0.68, 0.52, 0.24), metallic=0.85, roughness=0.35)
weapon_arm__primary__elbow = cyl(0.13, 0.18, segs=6, axis=y, at=(0.18, -0.78, 1.58)) | mat("belfry_brass", color=(0.68, 0.52, 0.24), metallic=0.85, roughness=0.35)
weapon_arm__secondary__forearm = cyl(0.09, 0.54, segs=6) | rot(0, 82, 0) | move(0.42, -0.80, 1.56) | mat("script_vellum", color=(0.66, 0.56, 0.42), metallic=0.0, roughness=0.85)
# Long pendulum-glaive shaft gripped cleanly at forearm wrist (0.68, -0.82, 1.56)
weapon_arm__primary__glaive_shaft = cyl(0.048, 2.15, segs=6) | rot(0, 76, 0) | move(0.70, -0.82, 1.58) | mat("belfry_brass", color=(0.68, 0.52, 0.24), metallic=0.85, roughness=0.35)
weapon_arm__primary__pendulum_bob = cyl(0.17, 0.09, segs=6, axis=y, at=(-0.34, -0.82, 1.32)) | mat("belfry_brass", color=(0.68, 0.52, 0.24), metallic=0.85, roughness=0.35)
weapon_arm__bone_horn__glaive_blade = extrude2d([
  (0.0, 0.05), (0.64, 0.28), (0.90, -0.10), (0.60, -0.60), (0.14, -0.74), (0.28, -0.26), (-0.06, -0.12)
], -0.028, 0.028) | rot(90, 0, 0) | move(1.18, -0.82, 1.80) | mat("clock_steel", color=(0.76, 0.75, 0.70), metallic=0.8, roughness=0.3)
weapon_arm__weak_accent__blade_eye = cyl(0.085, 0.075, segs=6, axis=y, at=(1.52, -0.82, 1.62)) | mat("astral_sapphire", color=(0.24, 0.68, 1.0), metallic=0.1, roughness=0.15)

# --- OFFHAND_ARM (+Y left: solidly connected brass arm + spiked tuning-fork scroll-staff) ---
offhand_arm__primary__shoulder = cone(0.23, 0.14, 0.28, segs=6) | rot(-26, 0, 0) | move(0.02, 0.68, 2.20) | mat("belfry_brass", color=(0.68, 0.52, 0.24), metallic=0.85, roughness=0.35)
offhand_arm__primary__upper = cyl(0.10, 0.62, segs=6) | rot(-10, 14, 0) | move(0.10, 0.74, 1.88) | mat("belfry_brass", color=(0.68, 0.52, 0.24), metallic=0.85, roughness=0.35)
offhand_arm__primary__elbow = cyl(0.13, 0.18, segs=6, axis=y, at=(0.18, 0.78, 1.58)) | mat("belfry_brass", color=(0.68, 0.52, 0.24), metallic=0.85, roughness=0.35)
offhand_arm__secondary__forearm = cyl(0.09, 0.54, segs=6) | rot(0, 82, 0) | move(0.42, 0.80, 1.56) | mat("script_vellum", color=(0.66, 0.56, 0.42), metallic=0.0, roughness=0.85)
offhand_arm__primary__staff = cyl(0.045, 1.70, segs=6) | rot(0, 14, 0) | move(0.68, 0.80, 1.62) | mat("belfry_brass", color=(0.68, 0.52, 0.24), metallic=0.85, roughness=0.35)
offhand_arm__primary__fork_base = box(0.08, 0.34, 0.08, at=(0.82, 0.80, 2.34)) | mat("belfry_brass", color=(0.68, 0.52, 0.24), metallic=0.85, roughness=0.35)
offhand_arm__bone_horn__fork_l = box(0.055, 0.055, 0.48) | rot(-12, 14, 0) | move(0.86, 0.96, 2.54) | mat("clock_steel", color=(0.76, 0.75, 0.70), metallic=0.8, roughness=0.3)
offhand_arm__bone_horn__fork_r = box(0.055, 0.055, 0.48) | rot(12, 14, 0) | move(0.86, 0.64, 2.54) | mat("clock_steel", color=(0.76, 0.75, 0.70), metallic=0.8, roughness=0.3)
offhand_arm__weak_accent__fork_orb = cone(0.09, 0.02, 0.18, segs=6) | move(0.86, 0.80, 2.52) | mat("astral_sapphire", color=(0.24, 0.68, 1.0), metallic=0.1, roughness=0.15)
offhand_arm__secondary__banner = extrude2d([(-0.12,0.0),(0.12,0.0),(0.08,-0.54),(-0.08,-0.54)], -0.02, 0.02) | rot(90, 0, 90) | move(0.74, 0.80, 2.12) | mat("script_vellum", color=(0.66, 0.56, 0.42), metallic=0.0, roughness=0.85)

# --- HEAD_CROWN (Inquisitor clockwork head + true hollow octagonal Spiked Brass Astrolabe Halo, z=2.26..3.15) ---
head_crown__primary__head_core = cone(0.21, 0.13, 0.46, segs=6, z0=2.26) | move(0.08, 0.0, 0.0) | mat("belfry_brass", color=(0.68, 0.52, 0.24), metallic=0.85, roughness=0.35)
head_crown__weak_accent__optic_eye = cyl(0.11, 0.15, segs=6, axis=x, at=(0.24, 0.0, 2.50)) | mat("astral_sapphire", color=(0.24, 0.68, 1.0), metallic=0.1, roughness=0.15)
head_crown__primary__halo_ring = extrude2d(
  [(-0.44,-0.18),(-0.18,-0.44),(0.18,-0.44),(0.44,-0.18),(0.44,0.18),(0.18,0.44),(-0.18,0.44),(-0.44,0.18)],
  -0.035, 0.035,
  holes=[[(-0.34,-0.14),(-0.14,-0.34),(0.14,-0.34),(0.34,-0.14),(0.34,0.14),(0.14,0.34),(-0.14,0.34),(-0.34,0.14)]]
) | rot(0, 90, 0) | move(-0.04, 0.0, 2.58) | mat("belfry_brass", color=(0.68, 0.52, 0.24), metallic=0.85, roughness=0.35)
# Meridian bridge connecting head cleanly into astrolabe halo
head_crown__primary__halo_bridge = box(0.24, 0.08, 0.08, at=(0.02, 0.0, 2.58)) | mat("belfry_brass", color=(0.68, 0.52, 0.24), metallic=0.85, roughness=0.35)
# 7 radiating astrolabe sun-spikes seated into the octagonal halo rim (top reaches z=3.24)
head_crown__bone_horn__spike_top = cone(0.055, 0.01, 0.28, segs=4, z0=2.96) | move(-0.04, 0.0, 0.0) | mat("clock_steel", color=(0.76, 0.75, 0.70), metallic=0.8, roughness=0.3)
head_crown__bone_horn__spike_tl = cone(0.05, 0.01, 0.26, segs=4) | rot(-45, 0, 0) | move(-0.04, 0.36, 2.94) | mat("clock_steel", color=(0.76, 0.75, 0.70), metallic=0.8, roughness=0.3)
head_crown__bone_horn__spike_tr = cone(0.05, 0.01, 0.26, segs=4) | rot(45, 0, 0) | move(-0.04, -0.36, 2.94) | mat("clock_steel", color=(0.76, 0.75, 0.70), metallic=0.8, roughness=0.3)
head_crown__bone_horn__spike_l = cone(0.05, 0.01, 0.26, segs=4) | rot(-90, 0, 0) | move(-0.04, 0.50, 2.58) | mat("clock_steel", color=(0.76, 0.75, 0.70), metallic=0.8, roughness=0.3)
head_crown__bone_horn__spike_r = cone(0.05, 0.01, 0.26, segs=4) | rot(90, 0, 0) | move(-0.04, -0.50, 2.58) | mat("clock_steel", color=(0.76, 0.75, 0.70), metallic=0.8, roughness=0.3)
head_crown__bone_horn__spike_bl = cone(0.045, 0.01, 0.22, segs=4) | rot(-135, 0, 0) | move(-0.04, 0.35, 2.23) | mat("clock_steel", color=(0.76, 0.75, 0.70), metallic=0.8, roughness=0.3)
head_crown__bone_horn__spike_br = cone(0.045, 0.01, 0.22, segs=4) | rot(135, 0, 0) | move(-0.04, -0.35, 2.23) | mat("clock_steel", color=(0.76, 0.75, 0.70), metallic=0.8, roughness=0.3)
"""


FORMA_BOSS_07 = r"""
# Floor 7 — Mourning Viaduct / Catacomb: Coffin-Palanquin Ossuary Colossus (~3.20m tall)
# Carved hexagonal stone sarcophagus shoulders, dual barbed bone-pikes, crowned skull-lantern crest.

# --- LEGS_LOWER (Sculpted buttressed stone-pillar colossus legs with gothic knee-flanges, z = 0.00..1.08) ---
legs_lower__primary__plinth_r = extrude2d([(-0.26,-0.20),(0.28,-0.22),(0.38,0.0),(0.28,0.22),(-0.26,0.20)], 0.0, 0.18) | move(0.04, -0.38, 0.0) | mat("viaduct_stone", color=(0.38, 0.40, 0.44), metallic=0.05, roughness=0.9)
legs_lower__primary__plinth_l = extrude2d([(-0.26,-0.20),(0.28,-0.22),(0.38,0.0),(0.28,0.22),(-0.26,0.20)], 0.0, 0.18) | move(0.04, 0.38, 0.0) | mat("viaduct_stone", color=(0.38, 0.40, 0.44), metallic=0.05, roughness=0.9)
legs_lower__primary__pillar_r = cone(0.24, 0.27, 0.90, segs=6, z0=0.16) | move(0.0, -0.38, 0.0) | mat("viaduct_stone", color=(0.38, 0.40, 0.44), metallic=0.05, roughness=0.9)
legs_lower__primary__pillar_l = cone(0.24, 0.27, 0.90, segs=6, z0=0.16) | move(0.0, 0.38, 0.0) | mat("viaduct_stone", color=(0.38, 0.40, 0.44), metallic=0.05, roughness=0.9)
legs_lower__secondary__band_r = cone(0.29, 0.27, 0.14, segs=6, z0=0.52) | move(0.0, -0.38, 0.0) | mat("mourning_iron", color=(0.24, 0.16, 0.18), metallic=0.65, roughness=0.6)
legs_lower__secondary__band_l = cone(0.29, 0.27, 0.14, segs=6, z0=0.52) | move(0.0, 0.38, 0.0) | mat("mourning_iron", color=(0.24, 0.16, 0.18), metallic=0.65, roughness=0.6)
legs_lower__bone_horn__knee_r = cone(0.11, 0.02, 0.28, segs=4) | rot(0, 62, 0) | move(0.26, -0.38, 0.62) | mat("catacomb_bone", color=(0.84, 0.80, 0.69), metallic=0.0, roughness=0.8)
legs_lower__bone_horn__knee_l = cone(0.11, 0.02, 0.28, segs=4) | rot(0, 62, 0) | move(0.26, 0.38, 0.62) | mat("catacomb_bone", color=(0.84, 0.80, 0.69), metallic=0.0, roughness=0.8)

# --- TORSO_BASE (Monolithic coffin-palanquin hull + carved stone sarcophagus shoulder-coffins) ---
torso_base__primary__pelvis = cone(0.54, 0.48, 0.38, segs=6, z0=0.98) | scale(0.75, 1.15, 1.0) | mat("viaduct_stone", color=(0.38, 0.40, 0.44), metallic=0.05, roughness=0.9)
torso_base__primary__monolith = loft([
  (1.26, [(-0.46,-0.52),(-0.04,-0.50),(-0.04,0.50),(-0.46,0.52)]),
  (1.88, [(-0.56,-0.68),(-0.04,-0.62),(-0.04,0.62),(-0.56,0.68)]),
  (2.44, [(-0.44,-0.58),(0.08,-0.52),(0.08,0.52),(-0.44,0.58)])
], segs=8) | mat("viaduct_stone", color=(0.38, 0.40, 0.44), metallic=0.05, roughness=0.9)

# Split front tomb-door pillars framing the glowing soul-hearth
torso_base__primary__door_r = box(0.32, 0.24, 0.98, z0=1.34) | move(0.14, -0.40, 0.0) | mat("viaduct_stone", color=(0.38, 0.40, 0.44), metallic=0.05, roughness=0.9)
torso_base__primary__door_l = box(0.32, 0.24, 0.98, z0=1.34) | move(0.14, 0.40, 0.0) | mat("viaduct_stone", color=(0.38, 0.40, 0.44), metallic=0.05, roughness=0.9)
torso_base__secondary__lintel = box(0.44, 1.18, 0.18, at=(0.12, 0.0, 2.34)) | mat("mourning_iron", color=(0.24, 0.16, 0.18), metallic=0.65, roughness=0.6)

# Towering hexagonal Stone Sarcophagus Shoulders with carved iron cross-bindings
torso_base__primary__coffin_r = extrude2d([(-0.22,-0.52),(0.22,-0.52),(0.36,0.12),(0.20,0.64),(-0.20,0.64),(-0.36,0.12)], -0.22, 0.22) | rot(90, 0, 90) | rot(14, 0, 0) | move(-0.04, -0.84, 2.34) | mat("viaduct_stone", color=(0.38, 0.40, 0.44), metallic=0.05, roughness=0.9)
torso_base__primary__coffin_l = extrude2d([(-0.22,-0.52),(0.22,-0.52),(0.36,0.12),(0.20,0.64),(-0.20,0.64),(-0.36,0.12)], -0.22, 0.22) | rot(90, 0, 90) | rot(-14, 0, 0) | move(-0.04, 0.84, 2.34) | mat("viaduct_stone", color=(0.38, 0.40, 0.44), metallic=0.05, roughness=0.9)
torso_base__secondary__coffin_cross_r = box(0.50, 0.08, 0.88) | rot(14, 0, 0) | move(-0.04, -0.84, 2.36) | mat("mourning_iron", color=(0.24, 0.16, 0.18), metallic=0.65, roughness=0.6)
torso_base__secondary__coffin_cross_l = box(0.50, 0.08, 0.88) | rot(-14, 0, 0) | move(-0.04, 0.84, 2.36) | mat("mourning_iron", color=(0.24, 0.16, 0.18), metallic=0.65, roughness=0.6)

# Palanquin iron carrying poles + hanging shroud
torso_base__secondary__pole_r = box(1.56, 0.09, 0.09, at=(0.04, -0.78, 1.96)) | mat("mourning_iron", color=(0.24, 0.16, 0.18), metallic=0.65, roughness=0.6)
torso_base__secondary__pole_l = box(1.56, 0.09, 0.09, at=(0.04, 0.78, 1.96)) | mat("mourning_iron", color=(0.24, 0.16, 0.18), metallic=0.65, roughness=0.6)
torso_base__secondary__shroud_front = extrude2d([(-0.24,0.0),(0.24,0.0),(0.14,-0.76),(-0.14,-0.76)], -0.03, 0.03) | rot(90, 0, 90) | move(0.32, 0.0, 1.30) | mat("mourning_iron", color=(0.24, 0.16, 0.18), metallic=0.65, roughness=0.6)
torso_base__bone_horn__coffin_crest_r = cone(0.11, 0.02, 0.36, segs=4) | rot(14, 0, 0) | move(-0.04, -0.96, 3.00) | mat("catacomb_bone", color=(0.84, 0.80, 0.69), metallic=0.0, roughness=0.8)
torso_base__bone_horn__coffin_crest_l = cone(0.11, 0.02, 0.36, segs=4) | rot(-14, 0, 0) | move(-0.04, 0.96, 3.00) | mat("catacomb_bone", color=(0.84, 0.80, 0.69), metallic=0.0, roughness=0.8)

# --- CORE_SEAL (Catacomb Soul-Brazier Hearth inside split tomb-doors) ---
core_seal__weak_accent__hearth_top = cone(0.24, 0.04, 0.32, segs=6, z0=1.74) | move(0.18, 0.0, 0.0) | mat("brazier_ember", color=(1.0, 0.52, 0.14), metallic=0.0, roughness=0.2)
core_seal__weak_accent__hearth_bot = cone(0.04, 0.24, 0.28, segs=6, z0=1.46) | move(0.18, 0.0, 0.0) | mat("brazier_ember", color=(1.0, 0.52, 0.14), metallic=0.0, roughness=0.2)
core_seal__secondary__hearth_grate = box(0.06, 0.44, 0.06, at=(0.28, 0.0, 1.74)) | mat("mourning_iron", color=(0.24, 0.16, 0.18), metallic=0.65, roughness=0.6)

# --- WEAPON_ARM (-Y right: Colossus Arm + Towering Barbed Bone-Pike #1) ---
weapon_arm__primary__upper = cone(0.18, 0.22, 0.62, segs=6) | rot(14, 12, 0) | move(0.04, -0.84, 1.66) | mat("viaduct_stone", color=(0.38, 0.40, 0.44), metallic=0.05, roughness=0.9)
weapon_arm__secondary__forearm = cone(0.20, 0.16, 0.54, segs=6) | rot(6, 58, 0) | move(0.30, -0.90, 1.34) | mat("mourning_iron", color=(0.24, 0.16, 0.18), metallic=0.65, roughness=0.6)
weapon_arm__bone_horn__pike_shaft = cyl(0.055, 2.40, segs=6) | rot(0, 62, 0) | move(0.76, -0.94, 1.46) | mat("catacomb_bone", color=(0.84, 0.80, 0.69), metallic=0.0, roughness=0.8)
weapon_arm__bone_horn__pike_head = cone(0.14, 0.015, 0.66, segs=4) | rot(0, 62, 0) | move(1.78, -0.94, 2.00) | mat("catacomb_bone", color=(0.84, 0.80, 0.69), metallic=0.0, roughness=0.8)
weapon_arm__bone_horn__pike_barb = cone(0.07, 0.015, 0.34, segs=4) | rot(0, 132, 0) | move(1.56, -0.94, 1.74) | mat("catacomb_bone", color=(0.84, 0.80, 0.69), metallic=0.0, roughness=0.8)
weapon_arm__secondary__pike_guard = box(0.10, 0.44, 0.10) | rot(0, 62, 0) | move(1.48, -0.94, 1.84) | mat("mourning_iron", color=(0.24, 0.16, 0.18), metallic=0.65, roughness=0.6)

# --- OFFHAND_ARM (+Y left: Colossus Arm + Dual Barbed Bone-Pike #2) ---
offhand_arm__primary__upper = cone(0.18, 0.22, 0.62, segs=6) | rot(-14, 12, 0) | move(0.04, 0.84, 1.66) | mat("viaduct_stone", color=(0.38, 0.40, 0.44), metallic=0.05, roughness=0.9)
offhand_arm__secondary__forearm = cone(0.20, 0.16, 0.54, segs=6) | rot(-6, 58, 0) | move(0.30, 0.90, 1.34) | mat("mourning_iron", color=(0.24, 0.16, 0.18), metallic=0.65, roughness=0.6)
offhand_arm__bone_horn__pike_shaft = cyl(0.055, 2.20, segs=6) | rot(0, 48, 0) | move(0.72, 0.94, 1.56) | mat("catacomb_bone", color=(0.84, 0.80, 0.69), metallic=0.0, roughness=0.8)
offhand_arm__bone_horn__pike_head = cone(0.14, 0.015, 0.62, segs=4) | rot(0, 48, 0) | move(1.52, 0.94, 2.30) | mat("catacomb_bone", color=(0.84, 0.80, 0.69), metallic=0.0, roughness=0.8)
offhand_arm__bone_horn__pike_barb = cone(0.07, 0.015, 0.34, segs=4) | rot(0, 118, 0) | move(1.36, 0.94, 1.98) | mat("catacomb_bone", color=(0.84, 0.80, 0.69), metallic=0.0, roughness=0.8)
offhand_arm__secondary__pike_guard = box(0.10, 0.40, 0.10) | rot(0, 48, 0) | move(1.28, 0.94, 2.08) | mat("mourning_iron", color=(0.24, 0.16, 0.18), metallic=0.65, roughness=0.6)

# --- HEAD_CROWN (Crowned Skull-Lantern Crest + viaduct tusks, z=2.38..3.20) ---
head_crown__bone_horn__skull = cone(0.24, 0.29, 0.38, segs=6, z0=2.38) | move(0.14, 0.0, 0.0) | mat("catacomb_bone", color=(0.84, 0.80, 0.69), metallic=0.0, roughness=0.8)
head_crown__bone_horn__jaw = box(0.22, 0.24, 0.14, at=(0.24, 0.0, 2.40)) | mat("catacomb_bone", color=(0.84, 0.80, 0.69), metallic=0.0, roughness=0.8)
head_crown__weak_accent__eye_l = box(0.12, 0.09, 0.09, at=(0.36, 0.10, 2.60)) | mat("brazier_ember", color=(1.0, 0.52, 0.14), metallic=0.0, roughness=0.2)
head_crown__weak_accent__eye_r = box(0.12, 0.09, 0.09, at=(0.36, -0.10, 2.60)) | mat("brazier_ember", color=(1.0, 0.52, 0.14), metallic=0.0, roughness=0.2)
head_crown__bone_horn__tusk_l = cone(0.075, 0.015, 0.46, segs=4) | rot(-32, 34, 0) | move(0.36, 0.24, 2.52) | mat("catacomb_bone", color=(0.84, 0.80, 0.69), metallic=0.0, roughness=0.8)
head_crown__bone_horn__tusk_r = cone(0.075, 0.015, 0.46, segs=4) | rot(32, 34, 0) | move(0.36, -0.24, 2.52) | mat("catacomb_bone", color=(0.84, 0.80, 0.69), metallic=0.0, roughness=0.8)
head_crown__secondary__crown_band = cyl(0.30, 0.12, segs=6, z0=2.72) | move(0.14, 0.0, 0.0) | mat("mourning_iron", color=(0.24, 0.16, 0.18), metallic=0.65, roughness=0.6)
head_crown__secondary__spire_c = cone(0.07, 0.015, 0.44, segs=4, z0=2.78) | move(0.14, 0.0, 0.0) | mat("mourning_iron", color=(0.24, 0.16, 0.18), metallic=0.65, roughness=0.6)
head_crown__secondary__spire_l = cone(0.06, 0.015, 0.36, segs=4) | rot(-18, 0, 0) | move(0.14, 0.24, 2.94) | mat("mourning_iron", color=(0.24, 0.16, 0.18), metallic=0.65, roughness=0.6)
head_crown__secondary__spire_r = cone(0.06, 0.015, 0.36, segs=4) | rot(18, 0, 0) | move(0.14, -0.24, 2.94) | mat("mourning_iron", color=(0.24, 0.16, 0.18), metallic=0.65, roughness=0.6)
head_crown__weak_accent__crest_flame = cone(0.10, 0.02, 0.26, segs=4, z0=2.84) | move(0.14, 0.0, 0.0) | mat("brazier_ember", color=(1.0, 0.52, 0.14), metallic=0.0, roughness=0.2)
"""


FORMA_BOSS_08 = r"""
# Floor 8 — Inverted Reliquary / Sanctum: Grand Winged Ossuary Sovereign (~3.38m tall, ~2.80m wingspan)
# Solidly joined Skeletal Cathedral-Buttress Wings, twin ceremonial reliquary blades, radiant crown-core.

# --- LEGS_LOWER (Tall regal armored greaves + gothic knee-finials, z = 0.00..1.18) ---
legs_lower__primary__sabaton_r = extrude2d([(-0.22,-0.14),(0.36,-0.14),(0.46,0.0),(0.36,0.14),(-0.22,0.14)], 0.0, 0.16) | move(0.04, -0.32, 0.0) | mat("sanctum_crimson", color=(0.44, 0.11, 0.14), metallic=0.35, roughness=0.55)
legs_lower__primary__sabaton_l = extrude2d([(-0.22,-0.14),(0.36,-0.14),(0.46,0.0),(0.36,0.14),(-0.22,0.14)], 0.0, 0.16) | move(0.04, 0.32, 0.0) | mat("sanctum_crimson", color=(0.44, 0.11, 0.14), metallic=0.35, roughness=0.55)
legs_lower__secondary__greave_r = cone(0.14, 0.18, 0.64, segs=6, z0=0.14) | move(0.0, -0.32, 0.0) | mat("reliquary_gold", color=(0.82, 0.64, 0.24), metallic=0.88, roughness=0.28)
legs_lower__secondary__greave_l = cone(0.14, 0.18, 0.64, segs=6, z0=0.14) | move(0.0, 0.32, 0.0) | mat("reliquary_gold", color=(0.82, 0.64, 0.24), metallic=0.88, roughness=0.28)
legs_lower__primary__thigh_r = cone(0.18, 0.22, 0.48, segs=6, z0=0.72) | move(0.0, -0.30, 0.0) | mat("sanctum_crimson", color=(0.44, 0.11, 0.14), metallic=0.35, roughness=0.55)
legs_lower__primary__thigh_l = cone(0.18, 0.22, 0.48, segs=6, z0=0.72) | move(0.0, 0.30, 0.0) | mat("sanctum_crimson", color=(0.44, 0.11, 0.14), metallic=0.35, roughness=0.55)
legs_lower__bone_horn__knee_r = cone(0.09, 0.015, 0.26, segs=4) | rot(0, 58, 0) | move(0.20, -0.32, 0.78) | mat("sanctum_bone", color=(0.88, 0.85, 0.76), metallic=0.0, roughness=0.75)
legs_lower__bone_horn__knee_l = cone(0.09, 0.015, 0.26, segs=4) | rot(0, 58, 0) | move(0.20, 0.32, 0.78) | mat("sanctum_bone", color=(0.88, 0.85, 0.76), metallic=0.0, roughness=0.75)

# --- TORSO_BASE (Regal sovereign armor + golden gorget + connected Skeletal Cathedral-Buttress Wings!) ---
torso_base__primary__pelvis = cone(0.38, 0.28, 0.36, segs=6, z0=1.12) | mat("sanctum_crimson", color=(0.44, 0.11, 0.14), metallic=0.35, roughness=0.55)
torso_base__primary__torso_back = loft([
  (1.42, [(-0.34,-0.34),(-0.04,-0.32),(-0.04,0.32),(-0.34,0.34)]),
  (1.94, [(-0.42,-0.52),(-0.04,-0.46),(-0.04,0.46),(-0.42,0.52)]),
  (2.44, [(-0.36,-0.58),(0.10,-0.50),(0.10,0.50),(-0.36,0.58)])
], segs=8) | mat("sanctum_crimson", color=(0.44, 0.11, 0.14), metallic=0.35, roughness=0.55)

torso_base__secondary__gorget = cone(0.46, 0.56, 0.22, segs=6, z0=2.28) | scale(0.82, 1.18, 1.0) | mat("reliquary_gold", color=(0.82, 0.64, 0.24), metallic=0.88, roughness=0.28)
torso_base__secondary__pauldron_r = cone(0.34, 0.12, 0.42, segs=4) | rot(26, 0, 0) | move(0.0, -0.64, 2.34) | mat("reliquary_gold", color=(0.82, 0.64, 0.24), metallic=0.88, roughness=0.28)
torso_base__secondary__pauldron_l = cone(0.34, 0.12, 0.42, segs=4) | rot(-26, 0, 0) | move(0.0, 0.64, 2.34) | mat("reliquary_gold", color=(0.82, 0.64, 0.24), metallic=0.88, roughness=0.28)
torso_base__primary__tasset_front = extrude2d([(-0.18,0.0),(0.18,0.0),(0.10,-0.82),(-0.10,-0.82)], -0.03, 0.03) | rot(90, 0, 90) | move(0.28, 0.0, 1.40) | mat("sanctum_crimson", color=(0.44, 0.11, 0.14), metallic=0.35, roughness=0.55)

# Open front gothic sternum ribs framing ruby heart-core
torso_base__bone_horn__rib_r1 = box(0.36, 0.06, 0.06) | rot(0, 8, 28) | move(0.14, -0.28, 1.72) | mat("sanctum_bone", color=(0.88, 0.85, 0.76), metallic=0.0, roughness=0.75)
torso_base__bone_horn__rib_r2 = box(0.40, 0.06, 0.06) | rot(0, -6, 26) | move(0.16, -0.32, 1.98) | mat("sanctum_bone", color=(0.88, 0.85, 0.76), metallic=0.0, roughness=0.75)
torso_base__bone_horn__rib_l1 = box(0.36, 0.06, 0.06) | rot(0, 8, -28) | move(0.14, 0.28, 1.72) | mat("sanctum_bone", color=(0.88, 0.85, 0.76), metallic=0.0, roughness=0.75)
torso_base__bone_horn__rib_l2 = box(0.40, 0.06, 0.06) | rot(0, -6, -26) | move(0.16, 0.32, 1.98) | mat("sanctum_bone", color=(0.88, 0.85, 0.76), metallic=0.0, roughness=0.75)

# Grand Skeletal Cathedral-Buttress Wings — EVERY spar, flying-buttress arch & spire solidly overlapping!
# Right Wing (-Y): +rotX tilts +Z outward toward -Y!
torso_base__bone_horn__wing_r_spar1 = box(0.10, 1.26, 0.12) | rot(-24, 0, -16) | move(-0.36, -0.78, 2.54) | mat("sanctum_bone", color=(0.88, 0.85, 0.76), metallic=0.0, roughness=0.75)
torso_base__bone_horn__wing_r_spar2 = box(0.08, 1.14, 0.10) | rot(-6, 0, -16) | move(-0.38, -0.82, 2.18) | mat("sanctum_bone", color=(0.88, 0.85, 0.76), metallic=0.0, roughness=0.75)
torso_base__bone_horn__wing_r_spar3 = box(0.08, 0.92, 0.09) | rot(14, 0, -16) | move(-0.36, -0.70, 1.82) | mat("sanctum_bone", color=(0.88, 0.85, 0.76), metallic=0.0, roughness=0.75)
torso_base__secondary__wing_r_pillar1 = box(0.09, 0.09, 1.06) | rot(10, 0, 0) | move(-0.42, -0.94, 2.46) | mat("reliquary_gold", color=(0.82, 0.64, 0.24), metallic=0.88, roughness=0.28)
torso_base__secondary__wing_r_pillar2 = box(0.09, 0.09, 1.14) | rot(16, 0, 0) | move(-0.50, -1.24, 2.60) | mat("reliquary_gold", color=(0.82, 0.64, 0.24), metallic=0.88, roughness=0.28)
# Spires seated DIRECTLY onto pillar tops (center + (0, -h/2*sin(a), +h/2*cos(a)))
torso_base__bone_horn__wing_r_spire1 = cone(0.075, 0.015, 0.36, segs=4) | rot(10, 0, 0) | move(-0.42, -1.04, 3.04) | mat("sanctum_bone", color=(0.88, 0.85, 0.76), metallic=0.0, roughness=0.75)
torso_base__bone_horn__wing_r_spire2 = cone(0.075, 0.015, 0.40, segs=4) | rot(16, 0, 0) | move(-0.50, -1.42, 3.22) | mat("sanctum_bone", color=(0.88, 0.85, 0.76), metallic=0.0, roughness=0.75)
torso_base__primary__wing_r_web = box(0.04, 0.56, 0.72) | rot(12, 0, -16) | move(-0.44, -0.96, 2.28) | mat("sanctum_crimson", color=(0.44, 0.11, 0.14), metallic=0.35, roughness=0.55)

# Left Wing (+Y): -rotX tilts +Z outward toward +Y!
torso_base__bone_horn__wing_l_spar1 = box(0.10, 1.26, 0.12) | rot(24, 0, 16) | move(-0.36, 0.78, 2.54) | mat("sanctum_bone", color=(0.88, 0.85, 0.76), metallic=0.0, roughness=0.75)
torso_base__bone_horn__wing_l_spar2 = box(0.08, 1.14, 0.10) | rot(6, 0, 16) | move(-0.38, 0.82, 2.18) | mat("sanctum_bone", color=(0.88, 0.85, 0.76), metallic=0.0, roughness=0.75)
torso_base__bone_horn__wing_l_spar3 = box(0.08, 0.92, 0.09) | rot(-14, 0, 16) | move(-0.36, 0.70, 1.82) | mat("sanctum_bone", color=(0.88, 0.85, 0.76), metallic=0.0, roughness=0.75)
torso_base__secondary__wing_l_pillar1 = box(0.09, 0.09, 1.06) | rot(-10, 0, 0) | move(-0.42, 0.94, 2.46) | mat("reliquary_gold", color=(0.82, 0.64, 0.24), metallic=0.88, roughness=0.28)
torso_base__secondary__wing_l_pillar2 = box(0.09, 0.09, 1.14) | rot(-16, 0, 0) | move(-0.50, 1.24, 2.60) | mat("reliquary_gold", color=(0.82, 0.64, 0.24), metallic=0.88, roughness=0.28)
torso_base__bone_horn__wing_l_spire1 = cone(0.075, 0.015, 0.36, segs=4) | rot(-10, 0, 0) | move(-0.42, 1.04, 3.04) | mat("sanctum_bone", color=(0.88, 0.85, 0.76), metallic=0.0, roughness=0.75)
torso_base__bone_horn__wing_l_spire2 = cone(0.075, 0.015, 0.40, segs=4) | rot(-16, 0, 0) | move(-0.50, 1.42, 3.22) | mat("sanctum_bone", color=(0.88, 0.85, 0.76), metallic=0.0, roughness=0.75)
torso_base__primary__wing_l_web = box(0.04, 0.56, 0.72) | rot(-12, 0, 16) | move(-0.44, 0.96, 2.28) | mat("sanctum_crimson", color=(0.44, 0.11, 0.14), metallic=0.35, roughness=0.55)

# --- CORE_SEAL (Radiant Ruby Reliquary Heart-Core inside gilded starburst) ---
core_seal__weak_accent__heart_top = cone(0.22, 0.02, 0.28, segs=6, z0=1.88) | move(0.16, 0.0, 0.0) | mat("ruby_radiance", color=(1.0, 0.16, 0.28), metallic=0.1, roughness=0.15)
core_seal__weak_accent__heart_bot = cone(0.02, 0.22, 0.28, segs=6, z0=1.60) | move(0.16, 0.0, 0.0) | mat("ruby_radiance", color=(1.0, 0.16, 0.28), metallic=0.1, roughness=0.15)
core_seal__secondary__starburst_h = box(0.06, 0.50, 0.06, at=(0.20, 0.0, 1.88)) | mat("reliquary_gold", color=(0.82, 0.64, 0.24), metallic=0.88, roughness=0.28)
core_seal__secondary__starburst_v = box(0.06, 0.06, 0.56, at=(0.20, 0.0, 1.88)) | mat("reliquary_gold", color=(0.82, 0.64, 0.24), metallic=0.88, roughness=0.28)

# --- WEAPON_ARM (-Y right: Sovereign Arm + Ceremonial Reliquary Blade #1) ---
weapon_arm__primary__upper = cone(0.16, 0.20, 0.60, segs=6) | rot(14, 12, 0) | move(0.04, -0.72, 1.94) | mat("sanctum_crimson", color=(0.44, 0.11, 0.14), metallic=0.35, roughness=0.55)
weapon_arm__secondary__elbow = cyl(0.14, 0.18, segs=6, axis=y, at=(0.14, -0.78, 1.66)) | mat("reliquary_gold", color=(0.82, 0.64, 0.24), metallic=0.88, roughness=0.28)
weapon_arm__secondary__forearm = cone(0.16, 0.13, 0.56, segs=6) | rot(0, 74, 0) | move(0.38, -0.80, 1.60) | mat("reliquary_gold", color=(0.82, 0.64, 0.24), metallic=0.88, roughness=0.28)
weapon_arm__secondary__crossguard = extrude2d([(-0.08,-0.28),(0.10,-0.36),(0.14,0.0),(0.10,0.36),(-0.08,0.28)], -0.055, 0.055) | rot(90, 0, 0) | move(0.66, -0.80, 1.54) | mat("reliquary_gold", color=(0.82, 0.64, 0.24), metallic=0.88, roughness=0.28)
weapon_arm__bone_horn__blade = extrude2d([
  (0.0, -0.11), (1.02, -0.15), (1.50, 0.04), (0.98, 0.17), (0.0, 0.11)
], -0.028, 0.028) | rot(90, 14, 0) | move(0.70, -0.80, 1.54) | mat("sanctum_bone", color=(0.88, 0.85, 0.76), metallic=0.0, roughness=0.75)
weapon_arm__weak_accent__blade_core = box(0.56, 0.065, 0.055) | rot(0, 14, 0) | move(1.12, -0.80, 1.44) | mat("ruby_radiance", color=(1.0, 0.16, 0.28), metallic=0.1, roughness=0.15)

# --- OFFHAND_ARM (+Y left: Sovereign Arm + Twin Ceremonial Reliquary Blade #2) ---
offhand_arm__primary__upper = cone(0.16, 0.20, 0.60, segs=6) | rot(-14, 12, 0) | move(0.04, 0.72, 1.94) | mat("sanctum_crimson", color=(0.44, 0.11, 0.14), metallic=0.35, roughness=0.55)
offhand_arm__secondary__elbow = cyl(0.14, 0.18, segs=6, axis=y, at=(0.14, 0.78, 1.66)) | mat("reliquary_gold", color=(0.82, 0.64, 0.24), metallic=0.88, roughness=0.28)
offhand_arm__secondary__forearm = cone(0.16, 0.13, 0.56, segs=6) | rot(0, 74, 0) | move(0.38, 0.80, 1.60) | mat("reliquary_gold", color=(0.82, 0.64, 0.24), metallic=0.88, roughness=0.28)
offhand_arm__secondary__crossguard = extrude2d([(-0.08,-0.28),(0.10,-0.36),(0.14,0.0),(0.10,0.36),(-0.08,0.28)], -0.055, 0.055) | rot(90, 0, 0) | move(0.66, 0.80, 1.54) | mat("reliquary_gold", color=(0.82, 0.64, 0.24), metallic=0.88, roughness=0.28)
offhand_arm__bone_horn__blade = extrude2d([
  (0.0, -0.11), (1.02, -0.15), (1.50, 0.04), (0.98, 0.17), (0.0, 0.11)
], -0.028, 0.028) | rot(90, -16, 0) | move(0.70, 0.80, 1.54) | mat("sanctum_bone", color=(0.88, 0.85, 0.76), metallic=0.0, roughness=0.75)
offhand_arm__weak_accent__blade_core = box(0.56, 0.065, 0.055) | rot(0, -16, 0) | move(1.12, 0.80, 1.66) | mat("ruby_radiance", color=(1.0, 0.16, 0.28), metallic=0.1, roughness=0.15)

# --- HEAD_CROWN (Imperial Horned Skull-Helm + 5-Spire Radiant Crown-Core, z=2.44..3.38) ---
head_crown__bone_horn__skull_helm = cone(0.20, 0.22, 0.40, segs=6, z0=2.44) | move(0.10, 0.0, 0.0) | mat("sanctum_bone", color=(0.88, 0.85, 0.76), metallic=0.0, roughness=0.75)
head_crown__secondary__crown_base = cyl(0.27, 0.14, segs=6, z0=2.76) | move(0.10, 0.0, 0.0) | mat("reliquary_gold", color=(0.82, 0.64, 0.24), metallic=0.88, roughness=0.28)
head_crown__secondary__spire_c = cone(0.065, 0.012, 0.50, segs=4, z0=2.88) | move(0.10, 0.0, 0.0) | mat("reliquary_gold", color=(0.82, 0.64, 0.24), metallic=0.88, roughness=0.28)
head_crown__secondary__spire_l1 = cone(0.055, 0.012, 0.44, segs=4) | rot(-20, 0, 0) | move(0.10, 0.22, 3.04) | mat("reliquary_gold", color=(0.82, 0.64, 0.24), metallic=0.88, roughness=0.28)
head_crown__secondary__spire_r1 = cone(0.055, 0.012, 0.44, segs=4) | rot(20, 0, 0) | move(0.10, -0.22, 3.04) | mat("reliquary_gold", color=(0.82, 0.64, 0.24), metallic=0.88, roughness=0.28)
head_crown__bone_horn__horn_l = cone(0.06, 0.012, 0.42, segs=4) | rot(-48, 0, 0) | move(0.06, 0.34, 2.86) | mat("sanctum_bone", color=(0.88, 0.85, 0.76), metallic=0.0, roughness=0.75)
head_crown__bone_horn__horn_r = cone(0.06, 0.012, 0.42, segs=4) | rot(48, 0, 0) | move(0.06, -0.34, 2.86) | mat("sanctum_bone", color=(0.88, 0.85, 0.76), metallic=0.0, roughness=0.75)
head_crown__weak_accent__visor_glow = box(0.14, 0.30, 0.07, at=(0.28, 0.0, 2.64)) | mat("ruby_radiance", color=(1.0, 0.16, 0.28), metallic=0.1, roughness=0.15)
head_crown__weak_accent__crown_gem_top = cone(0.10, 0.02, 0.18, segs=6, z0=3.02) | move(0.10, 0.0, 0.0) | mat("ruby_radiance", color=(1.0, 0.16, 0.28), metallic=0.1, roughness=0.15)
head_crown__weak_accent__crown_gem_bot = cone(0.02, 0.10, 0.16, segs=6, z0=2.86) | move(0.10, 0.0, 0.0) | mat("ruby_radiance", color=(1.0, 0.16, 0.28), metallic=0.1, roughness=0.15)
"""


BOSS_SPECS: list[dict[str, Any]] = [
    {
        "id": "boss_floor_05",
        "name": "Drowned Choir Behemoth",
        "floor": 5,
        "floor_label": "Floor 5",
        "district": "Flooded Chancel / Nave",
        "target_height_m": 2.95,
        "forma_code": FORMA_BOSS_05,
        "pivots": {
            "pelvis": (0.0, 0.0, 1.05),
            "torso": (0.0, 0.0, 1.50),
            "head": (0.12, 0.0, 2.18),
            "weapon": (0.04, -0.72, 1.96),
            "offhand": (0.04, 0.72, 1.96),
            "core": (0.18, 0.0, 1.64),
            "legs": (0.0, 0.0, 0.96),
        },
        "tag_offsets": {
            "tag_center": (0.0, 0.0, 1.52),
            "tag_head": (0.18, 0.0, 2.48),
            "tag_weapon": (1.14, -0.86, 0.84),
            "tag_offhand": (0.76, 0.84, 1.18),
            "tag_core": (0.20, 0.0, 1.64),
            "tag_legs": (0.0, 0.0, 0.52),
        },
        "skin_spec": {
            "primary_finish": "chitin_carapace",
            "secondary_finish": "stained_apron",
            "bone_finish": "bone_ivory",
            "accent_finish": "sickly_glow",
            "palette": {
                "primary": "#2d524c",
                "primary_accent": "#7a5e2d",
                "secondary": "#542624",
                "secondary_accent": "#2c4640",
                "bone": "#c4bc9e",
                "accent": "#34f0c4",
            },
            "seed": 505,
        },
        "weak_point": "Bioluminescent ribcage reliquary lantern nested behind cracked bronze ribs",
        "tell_pose": "Hunches deep over flooded flagstones and swings its spiked bronze thurible-flail high behind its right pauldron",
        "strike_pose": "Crushing wide diagonal thurible-flail cleave paired with an anchor-claw slam",
        "combat_behavior": "Floor 5 Flooded Chancel boss echoing the Abyssal Angler and Bilge Croaker; severing the thurible-arm forces desperate anchor charges while Stage 3 exposes its blazing ribcage lantern.",
        "silhouette_notes": "2.95 m hunched drowned choir behemoth crowned with a barnacle-crusted bronze bell-mitre, dangling forehead angler-lure, swinging octagonal thurible-flail, and open ribcage lantern.",
    },
    {
        "id": "boss_floor_06",
        "name": "Pendular Clockwork Archon",
        "floor": 6,
        "floor_label": "Floor 6",
        "district": "Astral Scriptorium / Belfry",
        "target_height_m": 3.15,
        "forma_code": FORMA_BOSS_06,
        "pivots": {
            "pelvis": (0.0, 0.0, 1.20),
            "torso": (0.0, 0.0, 1.68),
            "head": (0.04, 0.0, 2.30),
            "weapon": (0.02, -0.68, 2.18),
            "offhand": (0.02, 0.68, 2.18),
            "core": (0.14, 0.0, 1.79),
            "legs": (0.0, 0.0, 1.14),
        },
        "tag_offsets": {
            "tag_center": (0.0, 0.0, 1.70),
            "tag_head": (0.08, 0.0, 2.58),
            "tag_weapon": (1.42, -0.82, 1.62),
            "tag_offhand": (0.82, 0.80, 2.48),
            "tag_core": (0.16, 0.0, 1.79),
            "tag_legs": (0.0, 0.0, 0.60),
        },
        "skin_spec": {
            "primary_finish": "tarnished_brass",
            "secondary_finish": "butcher_apron",
            "bone_finish": "rusted_iron",
            "accent_finish": "sickly_glow",
            "palette": {
                "primary": "#967436",
                "primary_accent": "#2c4c48",
                "secondary": "#9a8868",
                "secondary_accent": "#5c1f26",
                "bone": "#cbc8be",
                "accent": "#40aaff",
            },
            "seed": 606,
        },
        "weak_point": "Spinning sapphire astral pendulum-lens seated inside the chest dial-ring",
        "tell_pose": "Cocks its spiked astrolabe halo forward and sweeps the counterweight pendulum-glaive wide overhead",
        "strike_pose": "Metronomic crescent pendulum-glaive arc followed by a tuning-fork astral discharge",
        "combat_behavior": "Floor 6 Astral Scriptorium boss echoing the Armillary Kiru and Scriptorium Reaper; disciplined rhythm combos mutate into erratic clockwork lunges once limbs or astrolabe halo are severed.",
        "silhouette_notes": "3.15 m stilt-strider brass automaton framed by a huge spiked astrolabe halo, sweeping suspended scroll-wing mantles, and a counterweighted crescent pendulum-glaive.",
    },
    {
        "id": "boss_floor_07",
        "name": "Coffin-Palanquin Ossuary Colossus",
        "floor": 7,
        "floor_label": "Floor 7",
        "district": "Mourning Viaduct / Catacomb",
        "target_height_m": 3.20,
        "forma_code": FORMA_BOSS_07,
        "pivots": {
            "pelvis": (0.0, 0.0, 1.08),
            "torso": (0.0, 0.0, 1.66),
            "head": (0.14, 0.0, 2.40),
            "weapon": (0.04, -0.84, 1.94),
            "offhand": (0.04, 0.84, 1.94),
            "core": (0.18, 0.0, 1.74),
            "legs": (0.0, 0.0, 1.02),
        },
        "tag_offsets": {
            "tag_center": (0.0, 0.0, 1.66),
            "tag_head": (0.18, 0.0, 2.66),
            "tag_weapon": (1.64, -0.94, 1.90),
            "tag_offhand": (1.42, 0.94, 2.16),
            "tag_core": (0.22, 0.0, 1.74),
            "tag_legs": (0.0, 0.0, 0.54),
        },
        "skin_spec": {
            "primary_finish": "rusted_iron",
            "secondary_finish": "void_shadow",
            "bone_finish": "bone_ivory",
            "accent_finish": "charred_ember",
            "palette": {
                "primary": "#5a6068",
                "primary_accent": "#343940",
                "secondary": "#382428",
                "secondary_accent": "#62221c",
                "bone": "#d6ccb4",
                "accent": "#ff8826",
            },
            "seed": 707,
        },
        "weak_point": "Blazing catacomb soul-brazier hearth recessed behind split sarcophagus doors",
        "tell_pose": "Plants its stone plinth feet and draws both towering bone-pikes back beside its sarcophagus shoulders",
        "strike_pose": "Twin crushing bone-pike impalement thrust capable of shattering arena stone cover",
        "combat_behavior": "Floor 7 Mourning Viaduct boss echoing the Viaduct Tusk-Brute and Viaduct Harvester; heavy cover-smashing polearm thrusts transition into enraged hearth-flares when shoulder arms are dismembered.",
        "silhouette_notes": "3.20 m monolithic funeral colossus carrying towering hexagonal stone sarcophagus shoulders on iron palanquin poles, dual serrated bone-pikes, and a tusked crowned skull-lantern crest.",
    },
    {
        "id": "boss_floor_08",
        "name": "Grand Winged Ossuary Sovereign",
        "floor": 8,
        "floor_label": "Floor 8",
        "district": "Inverted Reliquary / Sanctum",
        "target_height_m": 3.38,
        "forma_code": FORMA_BOSS_08,
        "pivots": {
            "pelvis": (0.0, 0.0, 1.22),
            "torso": (0.0, 0.0, 1.80),
            "head": (0.10, 0.0, 2.46),
            "weapon": (0.04, -0.72, 2.20),
            "offhand": (0.04, 0.72, 2.20),
            "core": (0.16, 0.0, 1.88),
            "legs": (0.0, 0.0, 1.16),
        },
        "tag_offsets": {
            "tag_center": (0.0, 0.0, 1.80),
            "tag_head": (0.14, 0.0, 2.74),
            "tag_weapon": (1.68, -0.82, 1.48),
            "tag_offhand": (1.68, 0.82, 1.68),
            "tag_core": (0.20, 0.0, 1.88),
            "tag_legs": (0.0, 0.0, 0.60),
        },
        "skin_spec": {
            "primary_finish": "chitin_carapace",
            "secondary_finish": "tarnished_brass",
            "bone_finish": "bone_ivory",
            "accent_finish": "blood_maw",
            "palette": {
                "primary": "#64181e",
                "primary_accent": "#a6782a",
                "secondary": "#c89e38",
                "secondary_accent": "#762020",
                "bone": "#e0dac6",
                "accent": "#ff2442",
            },
            "seed": 808,
        },
        "weak_point": "Radiant ruby reliquary heart-core blazing inside a gilded starburst chest cage",
        "tell_pose": "Flares its cathedral-buttress wings wide and crosses both ceremonial reliquary blades before its ruby core",
        "strike_pose": "Scissoring twin ceremonial blade cross-cleave followed by a diving sanctum lunge",
        "combat_behavior": "Floor 8 Inverted Reliquary final boss echoing the Sovereign Blade-Lord and Inverted Frill-Wraith; escalates across three lethal stages as wings, blades, and radiant crown fracture to bare its ruby reliquary heart.",
        "silhouette_notes": "3.38 m grand final sovereign spanning 2.8 m across stepped skeletal cathedral-buttress wings, wielding twin ceremonial reliquary blades beneath a 5-spire radiant crown-core.",
    },
]


# ---------------------------------------------------------------------------
# Rigid / Articulated Geometry & PSX Texture Helpers
# ---------------------------------------------------------------------------
def _rot_matrix(rx_deg: float, ry_deg: float, rz_deg: float) -> np.ndarray:
    rx, ry, rz = math.radians(rx_deg), math.radians(ry_deg), math.radians(rz_deg)
    cx, sx = math.cos(rx), math.sin(rx)
    cy, sy = math.cos(ry), math.sin(ry)
    cz, sz = math.cos(rz), math.sin(rz)
    mx = np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]], dtype=np.float64)
    my = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]], dtype=np.float64)
    mz = np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]], dtype=np.float64)
    return mz @ my @ mx


def _transform_pts(
    pts: np.ndarray,
    pivot: np.ndarray,
    rot_m: np.ndarray,
    translate: np.ndarray,
    scale_xyz: tuple[float, float, float] = (1.0, 1.0, 1.0),
) -> np.ndarray:
    rel = (pts - pivot) * np.asarray(scale_xyz, dtype=np.float64)
    return (rel @ rot_m.T) + pivot + translate


def _flat_unroll_surface(
    parts: list[tuple[str, np.ndarray, np.ndarray]],
    uv_scale: float = 0.85,
) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    """Flatten sub-parts into unshared crisp flat-shaded triangles with zone-mapped UVs.

    Returns (pos_m [V,3], uv [V,2], tris [T,3]) where V = 3*T.
    """
    pos_chunks: list[np.ndarray] = []
    uv_chunks: list[np.ndarray] = []
    for zone, pts, tris in parts:
        u0, u1, v0, v1 = ATLAS_ZONES.get(zone, ATLAS_ZONES["primary"])
        du = u1 - u0
        dv = v1 - v0
        tri_pts = pts[tris]  # (T, 3, 3)
        e1 = tri_pts[:, 1] - tri_pts[:, 0]
        e2 = tri_pts[:, 2] - tri_pts[:, 0]
        fn = np.cross(e1, e2)
        areas = np.linalg.norm(fn, axis=1)
        keep = areas > 1e-10
        tri_pts = tri_pts[keep]
        fn = fn[keep]
        if len(tri_pts) == 0:
            continue
        dom = np.argmax(np.abs(fn), axis=1)  # (T,)
        t_uv = np.empty((len(tri_pts), 3, 2), dtype=np.float32)
        for ax in (0, 1, 2):
            m = dom == ax
            if not np.any(m):
                continue
            p = tri_pts[m]
            if ax == 0:
                su = (p[..., 1] * uv_scale + 0.5) % 1.0
                sv = (p[..., 2] * uv_scale + 0.5) % 1.0
            elif ax == 1:
                su = (p[..., 0] * uv_scale + 0.5) % 1.0
                sv = (p[..., 2] * uv_scale + 0.5) % 1.0
            else:
                su = (p[..., 0] * uv_scale + 0.5) % 1.0
                sv = (p[..., 1] * uv_scale + 0.5) % 1.0
            t_uv[m, :, 0] = u0 + su * du
            t_uv[m, :, 1] = v0 + (1.0 - sv) * dv
        pos_chunks.append(tri_pts.reshape(-1, 3))
        uv_chunks.append(t_uv.reshape(-1, 2))

    if not pos_chunks:
        raise ValueError("Empty boss surface after unroll")
    pos_all = np.concatenate(pos_chunks, axis=0)
    uv_all = np.concatenate(uv_chunks, axis=0)
    n_tris = len(pos_all) // 3
    tris_all = np.arange(n_tris * 3, dtype=np.int32).reshape(n_tris, 3)
    return pos_all, uv_all, tris_all


def _flat_normals(pos: np.ndarray) -> np.ndarray:
    """Compute per-triangle flat unit normals for unshared vertex array (3*T, 3)."""
    p = pos.reshape(-1, 3, 3)
    fn = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
    lens = np.linalg.norm(fn, axis=1, keepdims=True)
    safe = np.where(lens > 1e-10, lens, 1.0)
    fn = np.where(lens > 1e-10, fn / safe, np.array([0.0, 0.0, 1.0]))
    return np.repeat(fn, 3, axis=0).astype(np.float32)


def _save_tga_exact(path: Path, rgba_u8: np.ndarray) -> None:
    """Write uncompressed 32-bit top-left TGA at exact filename."""
    h, w, _ = rgba_u8.shape
    bgra = rgba_u8[..., [2, 1, 0, 3]]
    header = struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, w, h, 32, 0x28)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(header + bgra.tobytes())


def build_boss_tga(spec: dict[str, Any], out_path: Path) -> None:
    """Author crisp 256x256 RGB555 + 4x4 Bayer ordered-dither TGA boss skin."""
    sk = spec["skin_spec"]
    atlas = author_psx_atlas(
        primary_finish=sk["primary_finish"],
        secondary_finish=sk["secondary_finish"],
        bone_finish=sk["bone_finish"],
        accent_finish=sk["accent_finish"],
        palette_override=sk["palette"],
        seed=int(sk["seed"]),
        size=256,
    )
    # Add extra crisp Saturn/PSX specular core highlight ring inside weak_accent quadrant
    rgb = atlas[..., :3].astype(np.float32) / 255.0
    yy, xx = np.mgrid[0:128, 0:128].astype(np.float32)
    u = (xx / 128.0) - 0.5
    v = (yy / 128.0) - 0.5
    d = np.abs(u) + np.abs(v)
    hot = (d < 0.24).astype(np.float32)[..., None]
    mid = ((d >= 0.24) & (d < 0.42)).astype(np.float32)[..., None]
    quad = rgb[128:256, 128:256]
    quad = np.clip(quad * (1.0 + 0.35 * mid) + hot * 0.42, 0.0, 1.0)
    rgb[128:256, 128:256] = quantize_rgb555_bayer(quad, dither_amt=0.068)
    atlas[..., :3] = np.rint(rgb * 255.0).astype(np.uint8)
    _save_tga_exact(out_path, atlas)


# ---------------------------------------------------------------------------
# 64-Frame Multi-Surface Boss Animation Solver
# ---------------------------------------------------------------------------
def _pose_params(frame: int, floor_num: int) -> dict[str, Any]:
    """Compute hierarchical joint rotations/offsets for frame 0..63."""
    # Slight floor personality offset so each boss moves with distinct cadence
    weight = 1.0 + 0.06 * (floor_num - 5)

    # Defaults (rest frame 0)
    root_t = np.zeros(3, dtype=np.float64)
    root_r = (0.0, 0.0, 0.0)
    torso_r = (0.0, 0.0, 0.0)
    head_r = (0.0, 0.0, 0.0)
    weap_r = (0.0, 0.0, 0.0)
    off_r = (0.0, 0.0, 0.0)
    core_s = 1.0
    core_fwd = 0.0
    leg_l_pitch = 0.0
    leg_r_pitch = 0.0
    leg_l_lift = 0.0
    leg_r_lift = 0.0

    if frame == 0:
        pass
    elif 1 <= frame <= 12:
        # idle [1, 12]: rhythmic ominous breathing + weapon sway + core pulse
        t = (frame - 1) / 12.0 * 2.0 * math.pi
        breath = math.sin(t)
        sway = math.sin(t * 1.0 + 0.7)
        root_t[2] = 0.025 * breath
        torso_r = (0.0, 2.5 * breath, 3.0 * sway)
        head_r = (0.0, -3.0 * breath, -6.0 * sway)
        weap_r = (4.0 * sway, -6.0 * breath, 3.0 * sway)
        off_r = (-3.5 * sway, 5.0 * breath, -3.0 * sway)
        core_s = 1.0 + 0.07 * (0.5 + 0.5 * math.sin(t * 2.0))
    elif 13 <= frame <= 24:
        # stalk [13, 12]: heavy predatory march cycle
        t = (frame - 13) / 12.0 * 2.0 * math.pi
        stride = math.sin(t)
        bob = abs(math.cos(t))
        root_t[2] = 0.045 * bob
        root_t[0] = 0.05 * math.sin(t * 2.0)
        torso_r = (4.5 * stride, 7.0 + 3.0 * bob, -7.5 * stride)
        head_r = (-3.0 * stride, -5.0, 5.5 * stride)
        weap_r = (6.0 * stride, -14.0 * stride - 6.0, 6.0 * stride)
        off_r = (-6.0 * stride, 14.0 * stride - 4.0, -6.0 * stride)
        leg_l_pitch = 22.0 * stride
        leg_r_pitch = -22.0 * stride
        leg_l_lift = max(0.0, stride) * 0.14
        leg_r_lift = max(0.0, -stride) * 0.14
        core_s = 1.0 + 0.05 * bob
    elif 25 <= frame <= 36:
        # strike_heavy [25, 12], peak at frame 31!
        u = (frame - 25) / 11.0  # 0..1; peak frame 31 -> u = 6/11 = 0.545
        if frame <= 29:
            # Wind-up telegraph (25..29)
            w = (frame - 25) / 4.0
            ease = math.sin(w * math.pi * 0.5)
            root_t[0] = -0.14 * ease
            root_t[2] = 0.05 * ease
            torso_r = (0.0, -14.0 * ease, -24.0 * ease)
            head_r = (0.0, 8.0 * ease, 16.0 * ease)
            weap_r = (-18.0 * ease, -56.0 * ease * weight, -22.0 * ease)
            off_r = (14.0 * ease, 18.0 * ease, 18.0 * ease)
            core_s = 1.0 + 0.08 * ease
        elif frame <= 32:
            # Explosive downward cleave through peak frame 31!
            s = (frame - 29) / 2.0  # f30=0.5, f31=1.0 (PEAK), f32=1.5->clamp
            hit = min(1.0, s)
            over = max(0.0, s - 1.0)
            root_t[0] = -0.14 + 0.42 * hit - 0.04 * over
            root_t[2] = 0.05 - 0.11 * hit
            torso_r = (0.0, -14.0 + 34.0 * hit, -24.0 + 52.0 * hit)
            head_r = (0.0, 8.0 - 16.0 * hit, 16.0 - 24.0 * hit)
            weap_r = (-18.0 + 34.0 * hit, -56.0 * weight + 104.0 * hit, -22.0 + 48.0 * hit)
            off_r = (14.0 - 20.0 * hit, 18.0 - 30.0 * hit, 18.0 - 24.0 * hit)
            core_s = 1.08 + 0.10 * hit
        else:
            # Recovery (33..36)
            r = (frame - 32) / 4.0
            ease = 1.0 - r
            root_t[0] = 0.24 * ease
            root_t[2] = -0.06 * ease
            torso_r = (0.0, 20.0 * ease, 28.0 * ease)
            head_r = (0.0, -8.0 * ease, -8.0 * ease)
            weap_r = (16.0 * ease, 44.0 * ease, 26.0 * ease)
            off_r = (-6.0 * ease, -12.0 * ease, -6.0 * ease)
            core_s = 1.0 + 0.14 * ease
    elif 37 <= frame <= 46:
        # phase_enrage [37, 10]: Stage 2->3 roar, flinging arms wide & exposing core_seal!
        u = (frame - 37) / 9.0
        env = math.sin(u * math.pi)
        tremor = math.sin((frame - 37) * 2.4) * 3.5 * env
        root_t[2] = 0.07 * env
        torso_r = (0.0, -18.0 * env, tremor)
        head_r = (0.0, -24.0 * env, -tremor * 1.4)
        weap_r = (48.0 * env, -34.0 * env, -36.0 * env)
        off_r = (-48.0 * env, -34.0 * env, 36.0 * env)
        core_s = 1.0 + 0.26 * env
        core_fwd = 0.10 * env
    elif 47 <= frame <= 53:
        # stagger [47, 7]: parry/guard-break heavy backward recoil
        u = (frame - 47) / 6.0
        env = math.sin(u * math.pi)
        root_t[0] = -0.24 * env
        root_t[2] = -0.09 * env
        torso_r = (-8.0 * env, -22.0 * env, -14.0 * env)
        head_r = (10.0 * env, -26.0 * env, 18.0 * env)
        weap_r = (36.0 * env, -44.0 * env, -28.0 * env)
        off_r = (-28.0 * env, -24.0 * env, 22.0 * env)
        core_s = 1.0 + 0.14 * env
    elif 54 <= frame <= 59:
        # sever_recoil [54, 6]: violent limb-sever spasm
        u = (frame - 54) / 5.0
        env = math.sin(u * math.pi)
        snap = math.sin(u * math.pi * 2.0)
        root_t[0] = -0.18 * env
        root_t[2] = -0.06 * env
        torso_r = (16.0 * snap, -14.0 * env, 24.0 * snap)
        head_r = (-18.0 * snap, -20.0 * env, -22.0 * snap)
        weap_r = (42.0 * env, -28.0 * env, -34.0 * env)
        off_r = (-42.0 * env, -28.0 * env, 34.0 * env)
        core_s = 1.0 + 0.20 * env
    else:
        # corpse [60, 4]: collapsing cleanly flat onto back on arena floor (low silhouette <= 1.25 m)
        u = (frame - 60) / 3.0  # 0.0, 0.33, 0.67, 1.0
        fall = min(1.0, u * 1.15)
        pitch = -88.0 * fall
        root_r = (0.0, pitch, 0.0)
        root_t[0] = -0.35 * fall
        root_t[2] = -0.25 * fall
        torso_r = (0.0, -4.0 * fall, 0.0)
        # Rotate arms down into horizontal floor plane so long pikes/glaives/blades lie flat!
        weap_r = (24.0 * fall, 86.0 * fall, -28.0 * fall)
        off_r = (-24.0 * fall, 86.0 * fall, 28.0 * fall)
        head_r = (0.0, 14.0 * fall, 12.0 * fall)
        core_s = max(0.50, 1.0 - 0.45 * fall)

    return {
        "root_t": root_t,
        "root_r": root_r,
        "torso_r": torso_r,
        "head_r": head_r,
        "weap_r": weap_r,
        "off_r": off_r,
        "core_s": core_s,
        "core_fwd": core_fwd,
        "leg_l_pitch": leg_l_pitch,
        "leg_r_pitch": leg_r_pitch,
        "leg_l_lift": leg_l_lift,
        "leg_r_lift": leg_r_lift,
    }


def animate_boss_frames(
    rest_surfaces: dict[str, np.ndarray],
    spec: dict[str, Any],
) -> tuple[dict[str, list[tuple[np.ndarray, np.ndarray]]], list[tuple[str, list[tuple[np.ndarray, np.ndarray]]]]]:
    """Generate 64 frames of positions, flat normals, and synchronized MD3 tags."""
    piv = {k: np.asarray(v, dtype=np.float64) for k, v in spec["pivots"].items()}
    tag_rest = {k: np.asarray(v, dtype=np.float64) for k, v in spec["tag_offsets"].items()}
    floor_num = int(spec["floor"])

    surf_frames: dict[str, list[tuple[np.ndarray, np.ndarray]]] = {s: [] for s in SURFACE_ORDER}
    tag_frames: dict[str, list[tuple[np.ndarray, np.ndarray]]] = {t: [] for t in BOSS_TAGS}
    eye3 = np.eye(3, dtype=np.float64)

    for f in range(NUM_FRAMES):
        p = _pose_params(f, floor_num)
        root_rot = _rot_matrix(*p["root_r"])
        root_t = p["root_t"]
        torso_rot = _rot_matrix(*p["torso_r"])
        head_rot = _rot_matrix(*p["head_r"])
        weap_rot = _rot_matrix(*p["weap_r"])
        off_rot = _rot_matrix(*p["off_r"])
        pelvis_piv = piv["pelvis"]
        torso_piv = piv["torso"]

        # Helper: apply torso transform then root transform
        def apply_torso(pts: np.ndarray) -> np.ndarray:
            q = _transform_pts(pts, torso_piv, torso_rot, np.zeros(3))
            return _transform_pts(q, pelvis_piv, root_rot, root_t)

        # 1. torso_base
        pos_torso = apply_torso(rest_surfaces["torso_base"])

        # 2. core_seal (pulses & thrusts forward on enrage)
        c_pts = _transform_pts(
            rest_surfaces["core_seal"],
            piv["core"],
            eye3,
            np.array([p["core_fwd"], 0.0, 0.0]),
            (p["core_s"], p["core_s"], p["core_s"]),
        )
        pos_core = apply_torso(c_pts)

        # 3. weapon_arm
        w_pts = _transform_pts(rest_surfaces["weapon_arm"], piv["weapon"], weap_rot, np.zeros(3))
        pos_weap = apply_torso(w_pts)

        # 4. offhand_arm
        o_pts = _transform_pts(rest_surfaces["offhand_arm"], piv["offhand"], off_rot, np.zeros(3))
        pos_off = apply_torso(o_pts)

        # 5. head_crown
        h_pts = _transform_pts(rest_surfaces["head_crown"], piv["head"], head_rot, np.zeros(3))
        pos_head = apply_torso(h_pts)

        # 6. legs_lower (left/right alternating stride for stalk, root-aligned otherwise)
        legs_rest = rest_surfaces["legs_lower"]
        if f >= 13 and f <= 24:
            pos_legs = legs_rest.copy()
            hip_z = float(piv["legs"][2])
            left_m = legs_rest[:, 1] >= 0.0
            right_m = ~left_m
            if np.any(left_m):
                rl = _rot_matrix(0.0, p["leg_l_pitch"], 0.0)
                lpiv = np.array([0.0, 0.32, hip_z])
                pos_legs[left_m] = _transform_pts(
                    legs_rest[left_m], lpiv, rl, np.array([0.0, 0.0, p["leg_l_lift"]])
                )
            if np.any(right_m):
                rr = _rot_matrix(0.0, p["leg_r_pitch"], 0.0)
                rpiv = np.array([0.0, -0.32, hip_z])
                pos_legs[right_m] = _transform_pts(
                    legs_rest[right_m], rpiv, rr, np.array([0.0, 0.0, p["leg_r_lift"]])
                )
            pos_legs[:, 2] = np.maximum(pos_legs[:, 2], 0.0)
        else:
            pos_legs = _transform_pts(legs_rest, pelvis_piv, root_rot, root_t)

        frame_map = {
            "torso_base": pos_torso,
            "core_seal": pos_core,
            "weapon_arm": pos_weap,
            "offhand_arm": pos_off,
            "head_crown": pos_head,
            "legs_lower": pos_legs,
        }

        # Ground clamping on corpse collapse and rest frame so mesh never sinks below z=0
        z_floor_shift = 0.0
        if f == 0:
            z_min = min(float(arr[:, 2].min()) for arr in frame_map.values())
            z_floor_shift = -z_min
        elif f >= 60:
            z_min = min(float(arr[:, 2].min()) for arr in frame_map.values())
            if z_min < 0.0:
                z_floor_shift = -z_min
        else:
            z_min = min(float(arr[:, 2].min()) for arr in frame_map.values())
            if z_min < -0.01:
                z_floor_shift = -z_min

        if abs(z_floor_shift) > 1e-7:
            for k in frame_map:
                frame_map[k] = frame_map[k].copy()
                frame_map[k][:, 2] += z_floor_shift

        for s in SURFACE_ORDER:
            pts_f = frame_map[s]
            surf_frames[s].append((pts_f, _flat_normals(pts_f)))

        # Compute exact transformed tags for this frame
        def xform_tag(pt: np.ndarray, local_piv: np.ndarray | None = None, local_rot: np.ndarray = eye3, extra_t: np.ndarray | None = None) -> tuple[np.ndarray, np.ndarray]:
            q = pt.reshape(1, 3)
            ax = eye3
            if local_piv is not None:
                q = _transform_pts(q, local_piv, local_rot, extra_t if extra_t is not None else np.zeros(3))
                ax = local_rot
            q = apply_torso(q)[0]
            q[2] += z_floor_shift
            return q, root_rot @ torso_rot @ ax

        t_orig = np.array([0.0, 0.0, 0.0], dtype=np.float64)
        t_center, ax_center = xform_tag(tag_rest["tag_center"])
        t_head, ax_head = xform_tag(tag_rest["tag_head"], piv["head"], head_rot)
        t_weap, ax_weap = xform_tag(tag_rest["tag_weapon"], piv["weapon"], weap_rot)
        t_off, ax_off = xform_tag(tag_rest["tag_offhand"], piv["offhand"], off_rot)
        t_core, ax_core = xform_tag(tag_rest["tag_core"], piv["core"], eye3, np.array([p["core_fwd"], 0.0, 0.0]))
        t_legs_pt = _transform_pts(tag_rest["tag_legs"].reshape(1, 3), pelvis_piv, root_rot, root_t)[0]
        t_legs_pt[2] += z_floor_shift

        tag_frames["tag_origin"].append((t_orig, eye3))
        tag_frames["tag_center"].append((t_center, ax_center))
        tag_frames["tag_head"].append((t_head, ax_head))
        tag_frames["tag_weapon"].append((t_weap, ax_weap))
        tag_frames["tag_offhand"].append((t_off, ax_off))
        tag_frames["tag_core"].append((t_core, ax_core))
        tag_frames["tag_legs"].append((t_legs_pt, root_rot))
        tag_frames["tag_weakpoint"].append((t_core, ax_core))

    tags_list = [(tname, tag_frames[tname]) for tname in BOSS_TAGS]
    return surf_frames, tags_list


# ---------------------------------------------------------------------------
# Strict Boss MD3 Validation
# ---------------------------------------------------------------------------
def validate_boss_md3(md3_path: Path, expected_skin: str, target_h: float) -> dict[str, Any]:
    val = validate_md3(md3_path, base_dir=THIS_DIR, floating=False, max_total_tris=MAX_TOTAL_TRIS)
    doc0 = read_md3(md3_path, frame=0)
    if doc0["num_frames"] != NUM_FRAMES:
        raise ValueError(f"{md3_path.name}: expected {NUM_FRAMES} frames, got {doc0['num_frames']}")
    surf_names = [s["name"] for s in doc0["surfaces"]]
    if tuple(surf_names) != SURFACE_ORDER:
        raise ValueError(f"{md3_path.name}: surface mismatch {surf_names} != {list(SURFACE_ORDER)}")
    per_surface: dict[str, dict[str, int]] = {}
    for s in doc0["surfaces"]:
        if s["shader"] != expected_skin:
            raise ValueError(f"{md3_path.name}: surface '{s['name']}' shader '{s['shader']}' != '{expected_skin}'")
        nt, nv = len(s["tris"]), len(s["points_m"])
        if nt > MAX_SURFACE_TRIS or nv > MAX_SURFACE_VERTS:
            raise ValueError(f"{md3_path.name}: surface '{s['name']}' over limit ({nt} tris, {nv} verts)")
        per_surface[s["name"]] = {"triangles": nt, "vertices": nv}
    missing_tags = [t for t in BOSS_TAGS if t not in doc0["tags"]]
    if missing_tags:
        raise ValueError(f"{md3_path.name}: missing boss tags {missing_tags}")
    # Verify key animation frames have finite vertices & normals and collapse lowers corpse
    for f_check in (0, 13, 31, 41, 50, 56, 63):
        df = read_md3(md3_path, frame=f_check)
        for s in df["surfaces"]:
            if not np.isfinite(s["points_m"]).all() or not np.isfinite(s["normals"]).all():
                raise ValueError(f"{md3_path.name}: NaN/Inf at frame {f_check} surface {s['name']}")
    doc_corpse = read_md3(md3_path, frame=63)
    corpse_h = max(float(s["points_m"][:, 2].max()) for s in doc_corpse["surfaces"])
    rest_h = float(val["height_m"])
    if not (2.65 <= rest_h <= 3.45):
        raise ValueError(f"{md3_path.name}: rest height {rest_h:.3f}m out of [2.65, 3.45]m")
    val["surface_names"] = surf_names
    val["per_surface"] = per_surface
    val["corpse_height_m"] = round(corpse_h, 4)
    val["target_height_m"] = target_h
    return val


# ---------------------------------------------------------------------------
# Unified 8-Boss Manifest Merger
# ---------------------------------------------------------------------------
def merge_unified_manifest(meta_1_4_path: Path, meta_5_8_path: Path, out_manifest: Path) -> dict[str, Any]:
    d14 = json.loads(meta_1_4_path.read_text())
    d58 = json.loads(meta_5_8_path.read_text())
    b14 = d14["bosses"] if isinstance(d14, dict) and "bosses" in d14 else d14
    b58 = d58["bosses"] if isinstance(d58, dict) and "bosses" in d58 else d58
    bosses = sorted(list(b14) + list(b58), key=lambda r: int(r["floor"]))
    if len(bosses) != 8:
        raise ValueError(f"Expected 8 bosses in unified manifest, got {len(bosses)}")
    ids = [b["id"] for b in bosses]
    expected_ids = [f"boss_floor_{i:02d}" for i in range(1, 9)]
    if ids != expected_ids:
        raise ValueError(f"Boss ID mismatch: {ids} != {expected_ids}")
    # Normalize every row so both skin and skins[] exist and clips are dict{start,count}
    for b in bosses:
        if "skin" not in b and "skins" in b and b["skins"]:
            b["skin"] = b["skins"][0]
        if "skins" not in b and "skin" in b:
            b["skins"] = [b["skin"]]
        if "floor_label" not in b:
            b["floor_label"] = f"Floor {int(b['floor'])}"
    manifest = {
        "title": "Vesper Ossuary — Saturn / PSX Large-Scale Multi-Surface Floor Bosses (MD3 v15)",
        "style": "saturn_psx_angular_boss",
        "frames": NUM_FRAMES,
        "fps": FPS,
        "attack_peak_frame": ATTACK_PEAK_FRAME,
        "surface_names": list(SURFACE_ORDER),
        "tags": list(BOSS_TAGS[:7]),
        "clips": CLIPS,
        "count": len(bosses),
        "bosses": bosses,
    }
    out_manifest.write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"Wrote unified 8-boss manifest: {out_manifest} ({len(bosses)} bosses)")
    return manifest


# ---------------------------------------------------------------------------
# Main Build Pipeline
# ---------------------------------------------------------------------------
def build_bosses(forma_only: bool = False) -> list[dict[str, Any]]:
    previews_dir = THIS_DIR / "forma_previews"
    models_dir = THIS_DIR / "models"
    skins_dir = THIS_DIR / "skins"
    cages_dir = REPO_ROOT / "build" / ".tmp" / "forma_cages"
    for d in (previews_dir, models_dir, skins_dir, cages_dir):
        d.mkdir(parents=True, exist_ok=True)

    client = FormaMcpClient()
    entries: list[dict[str, Any]] = []
    try:
        for spec in BOSS_SPECS:
            bid = spec["id"]
            print(f"\n=== [{bid}] {spec['name']} (Floor {spec['floor']}) ===")
            client.reset()
            eval_out = client.eval(spec["forma_code"], strict=True)
            inspect_out = client.inspect()
            if "WT=ok" not in eval_out or "NM=0" not in eval_out:
                raise RuntimeError(f"Forma strict watertight check failed for {bid}:\n{eval_out}")
            print(f"  Forma eval: {eval_out.splitlines()[0]}")
            print(f"  Forma inspect lines: {len(inspect_out.splitlines())}")

            preview_png = previews_dir / f"{bid}.png"
            cage_glb = cages_dir / f"{bid}.glb"
            client.export(preview_png, scene=True, size=1024)
            client.export(cage_glb, scene=True)
            print(f"  Exported preview={preview_png.relative_to(REPO_ROOT)} cage={cage_glb.relative_to(REPO_ROOT)}")

            if forma_only:
                continue

            # Parse Forma GLB parts into the exact 6 named surfaces
            raw_parts = load_forma_glb_parts(cage_glb)
            grouped: dict[str, list[tuple[str, np.ndarray, np.ndarray]]] = {s: [] for s in SURFACE_ORDER}
            for node_name, pos_m, tris in raw_parts:
                tokens = node_name.split("__")
                surf = tokens[0]
                zone = tokens[1] if len(tokens) >= 2 else "primary"
                if surf not in grouped:
                    raise ValueError(f"{bid}: unexpected Forma part name '{node_name}' (surface '{surf}')")
                grouped[surf].append((zone, pos_m, tris))

            # Unroll each surface with flat shading & zone-mapped UVs
            rest_pos: dict[str, np.ndarray] = {}
            surf_uv: dict[str, np.ndarray] = {}
            surf_tris: dict[str, np.ndarray] = {}
            for s in SURFACE_ORDER:
                pos_s, uv_s, tri_s = _flat_unroll_surface(grouped[s], uv_scale=0.85)
                rest_pos[s] = pos_s
                surf_uv[s] = uv_s
                surf_tris[s] = tri_s

            # Normalize exact height to target_height_m and ground at z_min = 0.000 m
            all_z_min = min(float(p[:, 2].min()) for p in rest_pos.values())
            all_z_max = max(float(p[:, 2].max()) for p in rest_pos.values())
            cur_h = all_z_max - all_z_min
            h_scale = float(spec["target_height_m"]) / max(cur_h, 1e-6)
            for s in SURFACE_ORDER:
                p = rest_pos[s].copy()
                p[:, 2] -= all_z_min
                p *= h_scale
                rest_pos[s] = p
            # Scale pivots and tags proportionally so articulation stays exact
            scaled_spec = dict(spec)
            scaled_spec["pivots"] = {
                k: (v[0] * h_scale, v[1] * h_scale, (v[2] - all_z_min) * h_scale)
                for k, v in spec["pivots"].items()
            }
            scaled_spec["tag_offsets"] = {
                k: (v[0] * h_scale, v[1] * h_scale, (v[2] - all_z_min) * h_scale)
                for k, v in spec["tag_offsets"].items()
            }

            # Paint 256x256 RGB555 Bayer TGA skin
            skin_rel = f"skins/{bid}.tga"
            skin_path = THIS_DIR / skin_rel
            build_boss_tga(spec, skin_path)

            # Generate 64 animation frames & tags
            surf_frames, tags_list = animate_boss_frames(rest_pos, scaled_spec)
            md3_surfaces = [
                (s, skin_rel, surf_uv[s], surf_tris[s], surf_frames[s])
                for s in SURFACE_ORDER
            ]
            frame_names = [f"f{i:02d}" for i in range(NUM_FRAMES)]
            md3_rel = f"models/{bid}.md3"
            md3_path = THIS_DIR / md3_rel
            md3_meta = write_md3(
                md3_path,
                surfaces=md3_surfaces,
                tags=tags_list,
                num_frames=NUM_FRAMES,
                frame_names=frame_names,
                auto_split=False,
            )
            val = validate_boss_md3(md3_path, expected_skin=skin_rel, target_h=float(spec["target_height_m"]))
            sha256 = hashlib.sha256(md3_path.read_bytes()).hexdigest()

            print(
                f"  MD3 OK: {val['triangles']} tris, {val['vertices']} verts, "
                f"h={val['height_m']:.3f}m (corpse={val['corpse_height_m']:.3f}m), "
                f"z_min={val['z_min_m']:.4f}m, surfaces={val['surface_names']}"
            )
            for sname, scounts in val["per_surface"].items():
                print(f"    - {sname:12s}: {scounts['triangles']:4d} tris / {scounts['vertices']:4d} verts")

            entries.append(
                {
                    "id": bid,
                    "name": spec["name"],
                    "floor": int(spec["floor"]),
                    "floor_label": spec["floor_label"],
                    "district": spec["district"],
                    "style": "saturn_psx_angular_boss",
                    "build_path": "forma_mcp_md3",
                    "floating": False,
                    "target_height_m": float(spec["target_height_m"]),
                    "model": md3_rel,
                    "skin": skin_rel,
                    "skins": [skin_rel],
                    "forma_preview": f"forma_previews/{bid}.png",
                    "tex_size": 256,
                    "frames": NUM_FRAMES,
                    "fps": FPS,
                    "attack_peak_frame": ATTACK_PEAK_FRAME,
                    "clips": CLIPS,
                    "surfaces": len(SURFACE_ORDER),
                    "surface_names": list(SURFACE_ORDER),
                    "tags": list(BOSS_TAGS),
                    "triangles": int(md3_meta["triangles"]),
                    "vertices": int(md3_meta["vertices"]),
                    "bounds_rest_m": md3_meta["bounds_rest_m"],
                    "bounds_all_m": md3_meta["bounds_all_m"],
                    "byte_size": int(md3_meta["byte_size"]),
                    "md3_sha256": sha256,
                    "weak_point": spec["weak_point"],
                    "tell_pose": spec["tell_pose"],
                    "strike_pose": spec["strike_pose"],
                    "combat_behavior": spec["combat_behavior"],
                    "silhouette_notes": spec["silhouette_notes"],
                    "validation": val,
                }
            )
    finally:
        client.close()

    if not forma_only:
        meta_5_8 = THIS_DIR / "meta_5_8.json"
        meta_5_8.write_text(json.dumps({"bosses": entries}, indent=2) + "\n")
        print(f"\nWrote {meta_5_8.relative_to(REPO_ROOT)} ({len(entries)} bosses)")
        meta_1_4 = THIS_DIR / "meta_1_4.json"
        if meta_1_4.is_file():
            merge_unified_manifest(meta_1_4, meta_5_8, THIS_DIR / "manifest.json")
    return entries


# ---------------------------------------------------------------------------
# 8-Boss Labeled Contact Sheet Renderer (Blender EEVEE -> boss_roster_sheet.jpg)
# ---------------------------------------------------------------------------
SHEET_PANEL_SIZE = 280
SHEET_HEADER_H = 28
SHEET_SUBLABEL_H = 20
SHEET_GUTTER = 14
SHEET_TITLE_H = 48
SHEET_VIEWS = (
    (0, None, "f0 INTACT (3/4 FRONT)"),
    (31, None, "f31 STRIKE HEAVY"),
    (41, "weapon_arm", "f41 ENRAGE (ARM SEVERED)"),
)


def stitch_boss_roster_sheet(tmp_dir: Path) -> None:
    """Stitch the 24 rendered MD3 panels into prototypes/psx_boss_roster/boss_roster_sheet.jpg."""
    from PIL import Image, ImageDraw, ImageFont

    manifest = json.loads((THIS_DIR / "manifest.json").read_text())
    bosses = sorted(manifest["bosses"], key=lambda b: int(b["floor"]))
    assert len(bosses) == 8, f"Expected 8 bosses, got {len(bosses)}"

    card_w = SHEET_PANEL_SIZE * 3
    card_h = SHEET_HEADER_H + SHEET_PANEL_SIZE + SHEET_SUBLABEL_H
    sheet_w = SHEET_GUTTER + card_w + SHEET_GUTTER + card_w + SHEET_GUTTER
    sheet_h = SHEET_TITLE_H + 4 * (card_h + SHEET_GUTTER) + SHEET_GUTTER

    sheet = Image.new("RGB", (sheet_w, sheet_h), (16, 15, 20))
    draw = ImageDraw.Draw(sheet)
    font = ImageFont.load_default_imagefont()

    draw.rectangle([0, 0, sheet_w, SHEET_TITLE_H], fill=(28, 22, 32))
    draw.text(
        (18, 17),
        "VESPER OSSUARY - 8 LARGE-SCALE SATURN / PSX FLOOR BOSS MD3s (FORMA MCP -> 6-SURFACE DISMEMBERMENT | 64f @ 15fps | 256x256 RGB555 TGA)",
        fill=(244, 222, 184),
        font=font,
    )

    for idx, entry in enumerate(bosses):
        row = idx // 2
        col = idx % 2
        cx = SHEET_GUTTER + col * (card_w + SHEET_GUTTER)
        cy = SHEET_TITLE_H + SHEET_GUTTER + row * (card_h + SHEET_GUTTER)
        h_m = float(entry.get("validation", {}).get("height_m", entry.get("target_height_m", 0.0)))
        tris = int(entry.get("triangles", 0))
        surfs = int(entry.get("surfaces", 6))

        draw.rectangle([cx, cy, cx + card_w, cy + SHEET_HEADER_H], fill=(38, 30, 42))
        hdr = (
            f"FLOOR {int(entry['floor'])}  |  {entry['id']}  -  {entry['name']}  |  "
            f"{h_m:.2f}m  |  {tris} tris  |  {surfs} surfaces"
        ).encode("latin-1", "replace").decode("latin-1")
        draw.text((cx + 8, cy + 8), hdr, fill=(246, 226, 188), font=font)

        for pi, (f_idx, hide_surf, flabel) in enumerate(SHEET_VIEWS):
            tag = f"f{f_idx}_{'sev' if hide_surf else 'full'}"
            bmp_path = tmp_dir / f"{entry['id']}_{tag}.bmp"
            with Image.open(bmp_path) as im:
                sheet.paste(im.convert("RGB"), (cx + pi * SHEET_PANEL_SIZE, cy + SHEET_HEADER_H))
            px0 = cx + pi * SHEET_PANEL_SIZE
            py0 = cy + SHEET_HEADER_H
            draw.rectangle([px0, py0 + SHEET_PANEL_SIZE, px0 + SHEET_PANEL_SIZE, cy + card_h], fill=(24, 20, 28))
            draw.text((px0 + 8, py0 + SHEET_PANEL_SIZE + 4), flabel, fill=(202, 192, 176), font=font)
            draw.rectangle([px0, py0, px0 + SHEET_PANEL_SIZE - 1, cy + card_h - 1], outline=(62, 54, 70))

        draw.rectangle([cx, cy, cx + card_w - 1, cy + card_h - 1], outline=(104, 88, 112))

    out_jpg = THIS_DIR / "boss_roster_sheet.jpg"
    sheet.save(out_jpg, quality=93, subsampling=0)
    print(f"Saved {out_jpg} ({sheet_w}x{sheet_h})")


def render_boss_roster_sheet_in_blender() -> None:
    """Render all 8 exported Boss MD3s + RGB555 TGA skins in Blender EEVEE."""
    import tempfile
    import bpy
    from mathutils import Vector

    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)

    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = SHEET_PANEL_SIZE
    scene.render.resolution_y = SHEET_PANEL_SIZE
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "BMP"
    scene.render.image_settings.color_mode = "RGB"
    scene.render.film_transparent = False
    if hasattr(scene, "eevee") and hasattr(scene.eevee, "taa_render_samples"):
        scene.eevee.taa_render_samples = 16

    world = bpy.data.worlds.new("BossSheetWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs[0].default_value = (0.045, 0.040, 0.056, 1.0)
        bg.inputs[1].default_value = 0.78

    bpy.ops.mesh.primitive_plane_add(size=14.0, location=(0.0, 0.0, -0.002))
    ground = bpy.context.active_object
    gmat = bpy.data.materials.new("GroundMat")
    gmat.use_nodes = True
    nt = gmat.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    tc = nt.nodes.new("ShaderNodeTexCoord")
    chk = nt.nodes.new("ShaderNodeTexChecker")
    chk.inputs["Scale"].default_value = 14.0
    chk.inputs["Color1"].default_value = (0.088, 0.082, 0.098, 1.0)
    chk.inputs["Color2"].default_value = (0.050, 0.048, 0.058, 1.0)
    nt.links.new(tc.outputs["Object"], chk.inputs["Vector"])
    nt.links.new(chk.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = 0.90
    ground.data.materials.append(gmat)

    def _add_area(name: str, loc: tuple[float, float, float], energy: float, color: tuple[float, float, float], size: float) -> None:
        ld = bpy.data.lights.new(name, type="AREA")
        ld.energy = energy
        ld.size = size
        ld.color = color
        lo = bpy.data.objects.new(name, ld)
        scene.collection.objects.link(lo)
        lo.location = loc
        lo.rotation_euler = (Vector((0, 0, 1.5)) - lo.location).to_track_quat("-Z", "Y").to_euler()

    _add_area("KeyLight", (4.5, -3.6, 5.2), 620.0, (1.0, 0.92, 0.80), 2.8)
    _add_area("RimLight", (-4.2, 3.8, 4.6), 420.0, (0.68, 0.84, 1.0), 3.2)
    _add_area("FillLight", (4.0, 2.8, 2.4), 220.0, (0.94, 0.92, 0.98), 2.4)

    cam_data = bpy.data.cameras.new("BossCam")
    cam_data.lens = 42.0
    cam_obj = bpy.data.objects.new("BossCam", cam_data)
    scene.collection.objects.link(cam_obj)
    scene.camera = cam_obj

    def _make_psx_mat(name: str, tga_path: Path) -> bpy.types.Material:
        mat = bpy.data.materials.new(name)
        mat.use_nodes = True
        mnt = mat.node_tree
        mbsdf = mnt.nodes.get("Principled BSDF")
        tex = mnt.nodes.new("ShaderNodeTexImage")
        tex.image = bpy.data.images.load(str(tga_path), check_existing=True)
        tex.interpolation = "Closest"
        mnt.links.new(tex.outputs["Color"], mbsdf.inputs["Base Color"])
        mbsdf.inputs["Roughness"].default_value = 0.76
        if "Specular IOR Level" in mbsdf.inputs:
            mbsdf.inputs["Specular IOR Level"].default_value = 0.25
        return mat

    manifest = json.loads((THIS_DIR / "manifest.json").read_text())
    bosses = sorted(manifest["bosses"], key=lambda b: int(b["floor"]))

    tmp_root = REPO_ROOT / "build" / ".tmp"
    tmp_root.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="boss_sheet_", dir=tmp_root) as tmp:
        tmp_dir = Path(tmp)
        for entry in bosses:
            md3_path = THIS_DIR / entry["model"]
            skin_rel = entry.get("skin") or entry["skins"][0]
            tga_path = THIS_DIR / skin_rel
            mat = _make_psx_mat(f"mat_{entry['id']}", tga_path)

            b_rest = entry["bounds_rest_m"]
            h_m = float(b_rest["size"][2])
            xy_span = max(float(b_rest["size"][0]), float(b_rest["size"][1]))
            radius = max(h_m * 0.54, xy_span * 0.46, 1.35)
            dist = radius * 3.15
            target = Vector((0.0, 0.0, h_m * 0.48))

            for f_idx, hide_surf, _ in SHEET_VIEWS:
                doc = read_md3(md3_path, frame=f_idx)
                created: list[bpy.types.Object] = []
                for surf in doc["surfaces"]:
                    if hide_surf and surf["name"] == hide_surf:
                        continue
                    pts = surf["points_m"]
                    tris = surf["tris"][:, ::-1]
                    uv = surf["uv"]
                    mesh = bpy.data.meshes.new(f"m_{entry['id']}_{surf['name']}_f{f_idx}")
                    mesh.from_pydata(pts.tolist(), [], tris.tolist())
                    uv_layer = mesh.uv_layers.new(name="UVMap")
                    for poly in mesh.polygons:
                        poly.use_smooth = False
                        for li in poly.loop_indices:
                            vi = mesh.loops[li].vertex_index
                            uv_layer.data[li].uv = (float(uv[vi, 0]), 1.0 - float(uv[vi, 1]))
                    mesh.materials.append(mat)
                    mesh.update()
                    obj = bpy.data.objects.new(f"o_{entry['id']}_{surf['name']}_f{f_idx}", mesh)
                    scene.collection.objects.link(obj)
                    created.append(obj)

                az_deg = -32.0 if hide_surf is None else -22.0
                el_deg = 14.0 if f_idx == 0 else 17.0
                el, az = math.radians(el_deg), math.radians(az_deg)
                cam_obj.location = target + Vector((
                    dist * math.cos(el) * math.cos(az),
                    dist * math.cos(el) * math.sin(az),
                    dist * math.sin(el),
                ))
                cam_obj.rotation_euler = (target - cam_obj.location).to_track_quat("-Z", "Y").to_euler()

                tag = f"f{f_idx}_{'sev' if hide_surf else 'full'}"
                scene.render.filepath = str(tmp_dir / f"{entry['id']}_{tag}.bmp")
                bpy.ops.render.render(write_still=True)

                for obj in created:
                    mdata = obj.data
                    bpy.data.objects.remove(obj, do_unlink=True)
                    bpy.data.meshes.remove(mdata, do_unlink=True)

        clean_env = {
            k: v for k, v in os.environ.items()
            if not k.startswith("PYTHON") and k != "LD_LIBRARY_PATH"
        }
        subprocess.run(
            ["/usr/bin/python3", str(Path(__file__).resolve()), "--stitch-sheet", str(tmp_dir)],
            env=clean_env,
            check=True,
        )


def main() -> None:
    if "--render-sheet-blender" in sys.argv:
        render_boss_roster_sheet_in_blender()
        return
    if "--stitch-sheet" in sys.argv:
        idx = sys.argv.index("--stitch-sheet")
        stitch_boss_roster_sheet(Path(sys.argv[idx + 1]))
        return
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--forma-only", action="store_true", help="Only run Forma MCP eval/inspect/export previews")
    ap.add_argument("--merge-manifest", action="store_true", help="Merge meta_1_4.json + meta_5_8.json into manifest.json")
    ap.add_argument("--render-sheet", action="store_true", help="Launch Blender to render 8-boss boss_roster_sheet.jpg")
    args = ap.parse_args()
    if args.merge_manifest:
        merge_unified_manifest(THIS_DIR / "meta_1_4.json", THIS_DIR / "meta_5_8.json", THIS_DIR / "manifest.json")
        return
    if args.render_sheet:
        env = dict(os.environ)
        tmp_dir = REPO_ROOT / "build" / ".tmp"
        tmp_dir.mkdir(parents=True, exist_ok=True)
        env["TMPDIR"] = str(tmp_dir)
        subprocess.run(
            [
                "blender", "-b", "--factory-startup", "--python-exit-code", "1",
                "-P", str(Path(__file__).resolve()), "--", "--render-sheet-blender",
            ],
            env=env,
            check=True,
        )
        return
    build_bosses(forma_only=args.forma_only)


if __name__ == "__main__":
    main()
