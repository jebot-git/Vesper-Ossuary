#!/usr/bin/env python3
"""Forma-Pipe -> Saturn/PSX 6-surface 64-frame MD3 boss builder for Floors 1-4.

Builds:
  - prototypes/psx_boss_roster/forma_previews/boss_floor_01..04.png (4-view studio previews)
  - prototypes/psx_boss_roster/forma_previews/boss_floor_01..04.forma (reproducible Forma scripts)
  - prototypes/psx_boss_roster/models/boss_floor_01..04.md3 (64-frame, 6-surface MD3 v15)
  - prototypes/psx_boss_roster/skins/boss_floor_01..04.tga (256x256 RGB555 Bayer TGA)
  - prototypes/psx_boss_roster/meta_1_4.json (manifest fragment for unified manifest.json)

Coordinate contract:
  - Forma scripts are authored Z-up, facing -Y forward, +X left, -X right, grounded at z=0
    so Forma's F/R/T/ISO 4-view renders show dead-front and 3/4 hero angles cleanly.
  - Forma GLB exports Y-up: (x_glb, y_glb, z_glb) = (x_f, z_f, -y_f).
  - Converting to MD3 (+X forward, +Y left, +Z up) is the right-handed cyclic map:
      (x_md3, y_md3, z_md3) = (z_glb, x_glb, y_glb)   (det = +1, CCW winding preserved).
"""
from __future__ import annotations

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

REPO_ROOT = Path(__file__).resolve().parents[2]
OUT_DIR = Path(__file__).resolve().parent
MODELS_DIR = OUT_DIR / "models"
SKINS_DIR = OUT_DIR / "skins"
PREVIEWS_DIR = OUT_DIR / "forma_previews"
TMP_DIR = REPO_ROOT / "build" / ".tmp"

for _p in (
    str(REPO_ROOT / "prototypes" / "cc0_enemy_roster"),
    str(REPO_ROOT / "prototypes" / "cc0_enemy_roster_psx"),
):
    if _p not in sys.path:
        sys.path.insert(0, _p)

from md3_writer import MAX_TRIS_PER_SURFACE, MAX_VERTS_PER_SURFACE, read_md3, write_md3  # noqa: E402
from psx_painter import ATLAS_ZONES, author_psx_atlas  # noqa: E402

NUM_FRAMES = 64
FPS = 15
ATTACK_PEAK_FRAME = 31
MAX_BOSS_TRIS = 4800

SURFACE_NAMES = (
    "torso_base",
    "core_seal",
    "weapon_arm",
    "offhand_arm",
    "head_crown",
    "legs_lower",
)

TAG_NAMES = (
    "tag_origin",
    "tag_center",
    "tag_head",
    "tag_weapon",
    "tag_offhand",
    "tag_core",
    "tag_legs",
    "tag_weakpoint",
)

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

FRAME_NAMES = (
    ["rest"]
    + [f"idle_{i:02d}" for i in range(1, 13)]
    + [f"stalk_{i:02d}" for i in range(1, 13)]
    + [f"strike_{i:02d}" for i in range(1, 13)]
    + [f"enrage_{i:02d}" for i in range(1, 11)]
    + [f"stagger_{i:02d}" for i in range(1, 8)]
    + [f"recoil_{i:02d}" for i in range(1, 7)]
    + [f"corpse_{i:02d}" for i in range(1, 5)]
)


# ---------------------------------------------------------------------------
# Forma-Pipe Boss Sculpting Scripts (Floors 1-4)
# Facing: -Y forward, +X left, -X right, +Z up, grounded z=0
# Naming: <surface>__<tag>__<uv_zone>  (or <surface>__<uv_zone>)
# ---------------------------------------------------------------------------

BOSS_SPECS: list[dict[str, Any]] = [
    {
        "id": "boss_floor_01",
        "name": "Vesper Plague Chirurgeon",
        "floor": 1,
        "floor_label": "Floor 1",
        "district": "Quarantine Close / Infirmary",
        "target_height_m": 3.05,
        "finishes": ("butcher_apron", "tarnished_brass", "bone_ivory", "sickly_glow"),
        "palette": {
            "primary": "#5c1f22",
            "primary_accent": "#2a080a",
            "secondary": "#9e7c3e",
            "secondary_accent": "#2d5c4e",
            "bone": "#d2c6a6",
            "accent": "#2ed9b2",
        },
        "weak_point": "Pulsing teal quarantine reliquary-heart caged inside its split ribcage",
        "tell_pose": "Hoists the notched bone-cleaver high over its brass pauldron while swinging its plague censer wide",
        "strike_pose": "Crushing overhead surgical cleaver slam followed by a sweeping noxious censer arc",
        "combat_behavior": "Floor 1 Infirmary Warden; heavy cleaver chops shatter cover while censer volleys force angled parries before Stage 3 exposes its ribcage reliquary.",
        "silhouette_notes": "Towering 3.05 m bell-crowned Plague Chirurgeon echoing Ward Husk & Inkbound Orderly: cracked octagonal brass bell-mitre, split chalky ribcage around a glowing teal core, giant notched bone-cleaver on right arm, swinging octagonal plague censer on left.",
        "forma_script": r"""
# Floor 1 Boss: Vesper Plague Chirurgeon (3.05m tall, facing -Y)
# Strict rule: ALWAYS rot(...) BEFORE move(...) so every joint connects cleanly!

# --- LEGS_LOWER (L = +X, R = -X, grounded at z=0) ---
_foot_l = extrude2d([(-0.18,-0.32),(0.18,-0.32),(0.21,0.18),(-0.19,0.18)], 0.0, 0.15) | move(0.32, -0.04, 0.0)
_shin_l = loft([(0.12,[(-0.15,-0.16),(0.15,-0.16),(0.16,0.16),(-0.16,0.16)]), (0.64,[(-0.13,-0.13),(0.13,-0.13),(0.15,0.15),(-0.15,0.15)]), (1.14,[(-0.18,-0.18),(0.18,-0.18),(0.18,0.18),(-0.18,0.18)])], segs=8) | move(0.32, 0.0, 0.0)
_knee_l = box(0.24, 0.14, 0.24) | rot(10, 0, 0) | move(0.32, -0.15, 0.64)
legs_lower__L__secondary = _foot_l | add(_shin_l) | add(_knee_l) | mat("brass_leg_l", color=(0.56, 0.44, 0.24), metallic=0.7, roughness=0.45)

_foot_r = extrude2d([(-0.18,-0.32),(0.18,-0.32),(0.19,0.18),(-0.21,0.18)], 0.0, 0.15) | move(-0.32, -0.04, 0.0)
_shin_r = loft([(0.12,[(-0.15,-0.16),(0.15,-0.16),(0.16,0.16),(-0.16,0.16)]), (0.64,[(-0.13,-0.13),(0.13,-0.13),(0.15,0.15),(-0.15,0.15)]), (1.14,[(-0.18,-0.18),(0.18,-0.18),(0.18,0.18),(-0.18,0.18)])], segs=8) | move(-0.32, 0.0, 0.0)
_knee_r = box(0.24, 0.14, 0.24) | rot(10, 0, 0) | move(-0.32, -0.15, 0.64)
legs_lower__R__secondary = _foot_r | add(_shin_r) | add(_knee_r) | mat("brass_leg_r", color=(0.56, 0.44, 0.24), metallic=0.7, roughness=0.45)

# Tattered oxblood coat-hem panels draping over thighs/knees
legs_lower__L__primary = loft([(0.44,[(-0.20,-0.18),(0.24,-0.16),(0.26,0.24),(-0.20,0.22)]), (1.12,[(-0.22,-0.20),(0.22,-0.20),(0.22,0.22),(-0.22,0.22)])], segs=8) | move(0.32, 0.02, 0.0) | mat("coat_hem_l", color=(0.38, 0.12, 0.14), metallic=0.05, roughness=0.8)
legs_lower__R__primary = loft([(0.44,[(-0.24,-0.16),(0.20,-0.18),(0.20,0.22),(-0.26,0.24)]), (1.12,[(-0.22,-0.20),(0.22,-0.20),(0.22,0.22),(-0.22,0.22)])], segs=8) | move(-0.32, 0.02, 0.0) | mat("coat_hem_r", color=(0.38, 0.12, 0.14), metallic=0.05, roughness=0.8)

# --- TORSO_BASE (Oxblood warden surcoat + recessed chest cavity + brass pauldrons + exposed bone ribs) ---
_pelvis = loft([(1.06,[(-0.48,-0.26),(0.48,-0.26),(0.44,0.28),(-0.44,0.28)]), (1.42,[(-0.38,-0.22),(0.38,-0.22),(0.38,0.26),(-0.38,0.26)])], segs=8)
_chest_bulk = loft([(1.38,[(-0.40,-0.24),(0.40,-0.24),(0.40,0.28),(-0.40,0.28)]), (2.18,[(-0.62,-0.30),(0.62,-0.30),(0.56,0.38),(-0.56,0.38)]), (2.34,[(-0.44,-0.22),(0.44,-0.22),(0.42,0.32),(-0.42,0.32)])], segs=8)
_cavity = box(0.46, 0.36, 0.56) | move(0.0, -0.24, 1.82)
_hunch = loft([(1.56,[(-0.34,-0.02),(0.34,-0.02),(0.30,0.24),(-0.30,0.24)]), (2.28,[(-0.40,-0.02),(0.40,-0.02),(0.28,0.42),(-0.28,0.42)]), (2.46,[(-0.26,-0.02),(0.26,-0.02),(0.18,0.26),(-0.18,0.26)])], segs=8) | move(0.0, 0.12, 0.0)
torso_base__primary = _pelvis | add(_chest_bulk) | cut(_cavity) | add(_hunch) | mat("oxblood_surcoat", color=(0.40, 0.13, 0.14), metallic=0.05, roughness=0.78)

# Tarnished brass sanctuary pauldrons, belt buckle & high collar
_pauldron_l = extrude2d([(-0.22,-0.26),(0.28,-0.24),(0.36,0.02),(0.26,0.28),(-0.22,0.26)], -0.14, 0.16) | rot(0, 22, 0) | move(0.62, 0.0, 2.14)
_pauldron_r = extrude2d([(-0.28,-0.24),(0.22,-0.26),(0.22,0.26),(-0.26,0.28),(-0.36,0.02)], -0.14, 0.16) | rot(0, -22, 0) | move(-0.62, 0.0, 2.14)
_collar = cyl(0.32, 0.22, segs=6) | cut(cyl(0.22, 0.34, segs=6)) | move(0.0, 0.02, 2.34)
_belt = box(0.92, 0.54, 0.12) | move(0.0, 0.0, 1.24)
torso_base__secondary = _pauldron_l | add(_pauldron_r) | add(_collar) | add(_belt) | mat("tarnished_brass", color=(0.64, 0.50, 0.24), metallic=0.75, roughness=0.4)

# Exposed chalky bone ribs curving cleanly over chest cavity + dorsal bone spikes
_rib_l1 = box(0.28, 0.07, 0.06) | rot(0, -14, -22) | move(0.22, -0.32, 2.00)
_rib_l2 = box(0.30, 0.07, 0.06) | rot(0, -8, -24) | move(0.23, -0.33, 1.84)
_rib_l3 = box(0.28, 0.07, 0.06) | rot(0, -4, -20) | move(0.22, -0.31, 1.68)
_rib_l4 = box(0.24, 0.06, 0.05) | rot(0, 6, -18) | move(0.20, -0.29, 1.54)
_rib_r1 = box(0.28, 0.07, 0.06) | rot(0, 14, 22) | move(-0.22, -0.32, 2.00)
_rib_r2 = box(0.30, 0.07, 0.06) | rot(0, 8, 24) | move(-0.23, -0.33, 1.84)
_rib_r3 = box(0.28, 0.07, 0.06) | rot(0, 4, 20) | move(-0.22, -0.31, 1.68)
_rib_r4 = box(0.24, 0.06, 0.05) | rot(0, -6, 18) | move(-0.20, -0.29, 1.54)
_sp1 = cone(0.07, 0.01, 0.36, segs=4) | rot(-38, 0, 0) | move(0.0, 0.44, 2.28)
_sp2 = cone(0.065, 0.01, 0.30, segs=4) | rot(-55, 0, 0) | move(0.0, 0.46, 1.98)
_sp3 = cone(0.06, 0.01, 0.26, segs=4) | rot(-68, 0, 0) | move(0.0, 0.40, 1.70)
torso_base__bone_horn = _rib_l1 | add(_rib_l2) | add(_rib_l3) | add(_rib_l4) | add(_rib_r1) | add(_rib_r2) | add(_rib_r3) | add(_rib_r4) | add(_sp1) | add(_sp2) | add(_sp3) | mat("chalky_bone", color=(0.82, 0.77, 0.64), metallic=0.0, roughness=0.72)

# --- CORE_SEAL (Glowing octagonal teal quarantine reliquary-heart inside ribcage) ---
_core_top = cone(0.17, 0.03, 0.24, segs=6, z0=0.0) | move(0.0, -0.22, 1.82)
_core_bot = cone(0.03, 0.17, 0.24, segs=6, z0=-0.24) | move(0.0, -0.22, 1.82)
_core_bar = box(0.30, 0.10, 0.10) | move(0.0, -0.24, 1.82)
core_seal__weak_accent = _core_top | add(_core_bot) | add(_core_bar) | mat("core_teal", color=(0.18, 0.88, 0.72), metallic=0.1, roughness=0.25)

# --- HEAD_CROWN (Cracked octagonal brass bell-mitre + gaunt plague-beak skull + glowing eyes) ---
_bell_outer = revolve([(0.00, 0.72), (0.04, 0.72), (0.08, 0.56), (0.20, 0.46), (0.26, 0.24), (0.34, 0.04), (0.30, 0.0), (0.22, 0.0), (0.22, 0.18), (0.14, 0.40), (0.0, 0.46)], segs=8) | move(0.0, 0.02, 2.33)
_bell_slit = box(0.20, 0.44, 0.24) | move(0.0, -0.20, 2.50)
_bell_crest = extrude2d([(-0.04,-0.08),(0.04,-0.08),(0.04,0.08),(-0.04,0.08)], 0.0, 0.14) | move(0.0, 0.02, 2.94)
head_crown__secondary = _bell_outer | cut(_bell_slit) | add(_bell_crest) | mat("bell_crown_brass", color=(0.72, 0.56, 0.26), metallic=0.82, roughness=0.35)

_skull = box(0.22, 0.22, 0.26) | move(0.0, -0.08, 2.48)
_beak = cone(0.085, 0.015, 0.30, segs=4) | rot(102, 0, 0) | move(0.0, -0.18, 2.46)
_jaw = box(0.16, 0.16, 0.10) | move(0.0, -0.10, 2.34)
head_crown__bone_horn = _skull | add(_beak) | add(_jaw) | mat("plague_skull", color=(0.85, 0.80, 0.68), metallic=0.0, roughness=0.68)

head_crown__weak_accent = (box(0.06, 0.06, 0.04) | move(-0.06, -0.20, 2.52)) | add(box(0.06, 0.06, 0.04) | move(0.06, -0.20, 2.52)) | mat("eye_slits", color=(0.20, 0.96, 0.78), metallic=0.0, roughness=0.2)

# --- WEAPON_ARM (Right arm at -X, fully connected shoulder->elbow->hand->1.55m bone-cleaver) ---
_sh_r = cyl(0.15, 0.24, segs=6, axis=x) | move(-0.66, 0.0, 2.04)
_uarm_r = box(0.22, 0.22, 0.64) | rot(10, -14, 0) | move(-0.76, -0.06, 1.76)
_elbow_r = cyl(0.13, 0.24, segs=6, axis=x) | move(-0.84, -0.14, 1.44)
_farm_r = box(0.20, 0.20, 0.58) | rot(64, -6, 0) | move(-0.88, -0.36, 1.32)
_hand_r = box(0.20, 0.22, 0.20) | move(-0.90, -0.62, 1.20)
_haft = cyl(0.055, 1.32, segs=6) | rot(26, 0, 0) | move(-0.90, -0.78, 1.54)
_guard_r = box(0.18, 0.26, 0.10) | rot(26, 0, 0) | move(-0.90, -0.84, 1.66)
_pommel = box(0.14, 0.14, 0.14) | move(-0.90, -0.50, 0.94)
weapon_arm__secondary = _sh_r | add(_uarm_r) | add(_elbow_r) | add(_farm_r) | add(_hand_r) | add(_haft) | add(_guard_r) | add(_pommel) | mat("arm_iron_r", color=(0.50, 0.40, 0.25), metallic=0.72, roughness=0.45)

# Giant notched surgical bone-cleaver blade mounted solidly along upper haft (tilted 26 deg fwd)
_cleaver_blade = extrude2d([
  (0.0, -0.05), (0.36, -0.10), (0.46, 0.22), (0.34, 0.42),
  (0.48, 0.58), (0.42, 0.94), (0.18, 1.18), (-0.04, 1.06), (-0.04, -0.05)
], -0.045, 0.045) | rot(90, 0, -90) | rot(26, 0, 0) | move(-0.90, -0.82, 1.62)
_blade_spine = box(0.09, 0.11, 1.08) | rot(26, 0, 0) | move(-0.90, -1.04, 2.10)
weapon_arm__bone_horn = _cleaver_blade | add(_blade_spine) | mat("bone_cleaver", color=(0.86, 0.80, 0.66), metallic=0.1, roughness=0.6)

# --- OFFHAND_ARM (Left arm at +X, connected shoulder->elbow->hand->staff->chain->plague censer) ---
_sh_l = cyl(0.15, 0.24, segs=6, axis=x) | move(0.66, 0.0, 2.04)
_uarm_l = box(0.20, 0.20, 0.62) | rot(10, 14, 0) | move(0.76, -0.06, 1.76)
_elbow_l = cyl(0.12, 0.22, segs=6, axis=x) | move(0.84, -0.14, 1.46)
_farm_l = box(0.18, 0.18, 0.56) | rot(72, 6, 0) | move(0.88, -0.38, 1.38)
_hand_l = box(0.18, 0.20, 0.18) | move(0.90, -0.64, 1.30)
_arm_rod = cyl(0.042, 0.66, segs=6, axis=y) | move(0.90, -0.78, 1.30)
_chain = box(0.055, 0.055, 0.46) | move(0.90, -1.04, 1.06)
_censer_cage = revolve([(0.0, 0.48), (0.14, 0.38), (0.26, 0.24), (0.22, 0.08), (0.06, 0.0), (0.0, 0.0)], segs=6) | move(0.90, -1.04, 0.44)
_censer_cut1 = box(0.60, 0.14, 0.16) | move(0.90, -1.04, 0.68)
_censer_cut2 = box(0.14, 0.60, 0.16) | move(0.90, -1.04, 0.68)
offhand_arm__secondary = _sh_l | add(_uarm_l) | add(_elbow_l) | add(_farm_l) | add(_hand_l) | add(_arm_rod) | add(_chain) | add(_censer_cage | cut(_censer_cut1) | cut(_censer_cut2)) | mat("censer_brass", color=(0.68, 0.52, 0.25), metallic=0.8, roughness=0.38)

offhand_arm__weak_accent = (cone(0.14, 0.03, 0.15, segs=6, z0=0.0) | add(cone(0.03, 0.14, 0.15, segs=6, z0=-0.15))) | move(0.90, -1.04, 0.68) | mat("censer_coal", color=(0.22, 0.94, 0.72), metallic=0.0, roughness=0.2)
""",
    },
    {
        "id": "boss_floor_02",
        "name": "Sutured Vivisection Colossus",
        "floor": 2,
        "floor_label": "Floor 2",
        "district": "Anatomical Theatre / Specimen Wing",
        "target_height_m": 3.15,
        "finishes": ("necrotic_skin", "rusted_iron", "bone_ivory", "blood_maw"),
        "palette": {
            "primary": "#735850",
            "primary_accent": "#5e1519",
            "secondary": "#55606a",
            "secondary_accent": "#6a321c",
            "bone": "#e0d4b6",
            "accent": "#e02b32",
        },
        "weak_point": "Glowing crimson glass specimen-core cylinder suspended inside its flaring surgical ribcage",
        "tell_pose": "Hunches its sutured tumour-shoulder forward and opens its twin scissor-scythe pincers wide",
        "strike_pose": "Snapping vertical surgical pincer-scythe shear followed by a raking triple-scalpel claw swipe",
        "combat_behavior": "Floor 2 Anatomical Theatre Colossus; wide scissor-shears demolish barricades while severing its arms exposes the glowing glass specimen torso core.",
        "silhouette_notes": "Hunched 3.15 m multi-ribbed Vivisection Colossus echoing Theatre Butcher, Suture Chorus & Gullet Specimen: asymmetric grafted shoulder hump, 5 pairs of flaring external ribs framing a glowing glass specimen cylinder, twin-blade surgical pincer-scythe right arm, triple-scalpel left claw, bolted dual-cranium speculum head.",
        "forma_script": r"""
# Floor 2 Boss: Sutured Vivisection Colossus (3.15m tall, facing -Y)

# --- LEGS_LOWER (Stitched cadaver legs braced in iron surgical calipers, z=0) ---
_l_foot = box(0.36, 0.50, 0.16) | move(0.38, -0.06, 0.08)
_l_calf = loft([(0.14,[(-0.16,-0.16),(0.16,-0.16),(0.16,0.18),(-0.16,0.18)]), (0.64,[(-0.19,-0.18),(0.19,-0.18),(0.20,0.20),(-0.20,0.20)]), (1.14,[(-0.22,-0.20),(0.22,-0.20),(0.22,0.22),(-0.22,0.22)])], segs=8) | move(0.38, 0.0, 0.0)
legs_lower__L__primary = _l_foot | add(_l_calf) | mat("flesh_leg_l", color=(0.48, 0.36, 0.33), metallic=0.0, roughness=0.78)

_r_foot = box(0.36, 0.50, 0.16) | move(-0.38, -0.06, 0.08)
_r_calf = loft([(0.14,[(-0.16,-0.16),(0.16,-0.16),(0.16,0.18),(-0.16,0.18)]), (0.64,[(-0.19,-0.18),(0.19,-0.18),(0.20,0.20),(-0.20,0.20)]), (1.14,[(-0.22,-0.20),(0.22,-0.20),(0.22,0.22),(-0.22,0.22)])], segs=8) | move(-0.38, 0.0, 0.0)
legs_lower__R__primary = _r_foot | add(_r_calf) | mat("flesh_leg_r", color=(0.48, 0.36, 0.33), metallic=0.0, roughness=0.78)

legs_lower__L__secondary = (box(0.08, 0.10, 0.96) | move(0.58, 0.0, 0.62)) | add(box(0.46, 0.42, 0.10) | move(0.38, 0.0, 0.62)) | add(box(0.44, 0.40, 0.09) | move(0.38, 0.0, 0.24)) | mat("caliper_l", color=(0.36, 0.40, 0.44), metallic=0.8, roughness=0.4)
legs_lower__R__secondary = (box(0.08, 0.10, 0.96) | move(-0.58, 0.0, 0.62)) | add(box(0.46, 0.42, 0.10) | move(-0.38, 0.0, 0.62)) | add(box(0.44, 0.40, 0.09) | move(-0.38, 0.0, 0.24)) | mat("caliper_r", color=(0.36, 0.40, 0.44), metallic=0.8, roughness=0.4)

# --- TORSO_BASE (Hunched cadaver torso + asymmetric tumour hump + steel specimen rack + 5 pairs flaring ribs) ---
_waist = loft([(1.10,[(-0.50,-0.28),(0.50,-0.28),(0.48,0.30),(-0.48,0.30)]), (1.50,[(-0.44,-0.28),(0.44,-0.28),(0.46,0.34),(-0.46,0.34)]), (2.28,[(-0.68,-0.30),(0.68,-0.30),(0.64,0.48),(-0.64,0.48)])], segs=8)
_vitrine_cut = box(0.54, 0.46, 0.72) | move(0.0, -0.26, 1.88)
_hump_l = loft([(2.10,[(-0.24,-0.22),(0.38,-0.22),(0.38,0.38),(-0.24,0.38)]), (2.68,[(-0.14,-0.12),(0.28,-0.12),(0.26,0.28),(-0.14,0.28)])], segs=8) | move(0.32, 0.12, 0.0)
torso_base__primary = _waist | cut(_vitrine_cut) | add(_hump_l) | mat("sutured_flesh", color=(0.49, 0.36, 0.34), metallic=0.0, roughness=0.76)

_frame_top = box(1.42, 0.14, 0.12) | move(0.0, 0.24, 2.50)
_post_l = box(0.12, 0.14, 0.90) | move(0.64, 0.24, 2.10)
_post_r = box(0.12, 0.14, 0.90) | move(-0.64, 0.24, 2.10)
_vitrine_cap_t = cyl(0.28, 0.10, segs=8, z0=0.0) | move(0.0, -0.22, 2.20)
_vitrine_cap_b = cyl(0.28, 0.10, segs=8, z0=0.0) | move(0.0, -0.22, 1.48)
torso_base__secondary = _frame_top | add(_post_l) | add(_post_r) | add(_vitrine_cap_t) | add(_vitrine_cap_b) | mat("surgical_steel", color=(0.38, 0.43, 0.48), metallic=0.85, roughness=0.35)

# 5 pairs of flaring external ribs + dorsal vertebral spikes (rot BEFORE move!)
_ribs = box(0.34, 0.07, 0.06) | rot(0, -16, -28) | move(0.36, -0.34, 2.14)
_ribs = _ribs | add(box(0.38, 0.07, 0.06) | rot(0, -10, -26) | move(0.38, -0.36, 1.98))
_ribs = _ribs | add(box(0.38, 0.07, 0.06) | rot(0, -4, -24) | move(0.38, -0.36, 1.82))
_ribs = _ribs | add(box(0.34, 0.07, 0.06) | rot(0, 4, -22) | move(0.35, -0.34, 1.66))
_ribs = _ribs | add(box(0.30, 0.07, 0.06) | rot(0, 10, -20) | move(0.31, -0.30, 1.50))
_ribs = _ribs | add(box(0.34, 0.07, 0.06) | rot(0, 16, 28) | move(-0.36, -0.34, 2.14))
_ribs = _ribs | add(box(0.38, 0.07, 0.06) | rot(0, 10, 26) | move(-0.38, -0.36, 1.98))
_ribs = _ribs | add(box(0.38, 0.07, 0.06) | rot(0, 4, 24) | move(-0.38, -0.36, 1.82))
_ribs = _ribs | add(box(0.34, 0.07, 0.06) | rot(0, -4, 22) | move(-0.35, -0.34, 1.66))
_ribs = _ribs | add(box(0.30, 0.07, 0.06) | rot(0, -10, 20) | move(-0.31, -0.30, 1.50))
_ribs = _ribs | add(cone(0.08, 0.015, 0.42, segs=4) | rot(-28, 0, 0) | move(0.0, 0.46, 2.46))
_ribs = _ribs | add(cone(0.075, 0.015, 0.36, segs=4) | rot(-45, 0, 0) | move(0.0, 0.52, 2.14))
_ribs = _ribs | add(cone(0.07, 0.015, 0.30, segs=4) | rot(-62, 0, 0) | move(0.0, 0.46, 1.80))
torso_base__bone_horn = _ribs | mat("specimen_bone", color=(0.86, 0.82, 0.70), metallic=0.0, roughness=0.65)

# --- CORE_SEAL (Octagonal glass specimen jar + pulsing crimson heart crystal inside) ---
_jar = cyl(0.22, 0.64, segs=8, z0=0.0) | move(0.0, -0.22, 1.56)
_heart_u = cone(0.17, 0.04, 0.24, segs=6, z0=0.0) | move(0.0, -0.32, 1.88)
_heart_d = cone(0.04, 0.17, 0.24, segs=6, z0=-0.24) | move(0.0, -0.32, 1.88)
core_seal__weak_accent = _jar | add(_heart_u) | add(_heart_d) | mat("specimen_core", color=(0.92, 0.18, 0.22), metallic=0.1, roughness=0.2)

# --- HEAD_CROWN (Bolted dual-cranium vivisection head + surgical speculum arch + central lamp) ---
_neck_col = cyl(0.18, 0.22, segs=6, z0=0.0) | move(0.0, 0.0, 2.24)
_speculum = (extrude2d([(-0.34,-0.18),(0.34,-0.18),(0.38,0.20),(-0.38,0.20)], 2.40, 2.94) | cut(box(0.52, 0.44, 0.34) | move(0.0, -0.10, 2.66)))
_crown_spike_l = cone(0.06, 0.01, 0.32, segs=4, z0=0.0) | move(0.24, 0.0, 2.88)
_crown_spike_r = cone(0.06, 0.01, 0.32, segs=4, z0=0.0) | move(-0.24, 0.0, 2.88)
_crown_apex = cone(0.075, 0.01, 0.38, segs=4, z0=0.0) | move(0.0, 0.02, 2.86)
head_crown__secondary = _neck_col | add(_speculum) | add(_crown_spike_l) | add(_crown_spike_r) | add(_crown_apex) | mat("head_speculum", color=(0.38, 0.44, 0.50), metallic=0.85, roughness=0.35)

# Twin fused skulls nested INSIDE the speculum frame (rot BEFORE move!)
_skull_l = box(0.20, 0.22, 0.28) | rot(0, 8, -10) | move(0.15, -0.10, 2.66)
_skull_r = box(0.20, 0.22, 0.28) | rot(0, -8, 10) | move(-0.15, -0.10, 2.66)
_jaw_wide = extrude2d([(-0.26,-0.22),(0.26,-0.22),(0.18,0.06),(-0.18,0.06)], 2.38, 2.52) | move(0.0, -0.06, 0.0)
head_crown__bone_horn = _skull_l | add(_skull_r) | add(_jaw_wide) | mat("dual_skulls", color=(0.88, 0.83, 0.72), metallic=0.0, roughness=0.65)

head_crown__weak_accent = cyl(0.095, 0.16, segs=6, axis=y) | move(0.0, -0.22, 2.74) | mat("theatre_optic", color=(0.98, 0.24, 0.22), metallic=0.0, roughness=0.18)

# --- WEAPON_ARM (Right -X connected grafted surgical truss arm + giant twin-blade scissor pincer-scythe) ---
_sh_r = cyl(0.18, 0.28, segs=6, axis=x) | move(-0.68, 0.0, 2.12)
_arm_r_up = box(0.24, 0.24, 0.68) | rot(10, -16, 0) | move(-0.82, -0.06, 1.82)
_elbow_r = cyl(0.16, 0.26, segs=6, axis=x) | move(-0.92, -0.14, 1.48)
_arm_r_lo = box(0.22, 0.22, 0.64) | rot(64, -8, 0) | move(-0.98, -0.40, 1.34)
_pivot_drum = cyl(0.18, 0.28, segs=6, axis=x) | move(-1.02, -0.70, 1.20)
weapon_arm__secondary = _sh_r | add(_arm_r_up) | add(_elbow_r) | add(_arm_r_lo) | add(_pivot_drum) | mat("truss_r", color=(0.40, 0.45, 0.50), metallic=0.8, roughness=0.4)

# Twin opposing curved surgical scythe-shear blades bolted directly into _pivot_drum!
_shear_upper = extrude2d([(0.0,-0.06),(0.72,-0.16),(1.28,-0.02),(1.08,0.18),(0.60,0.12),(0.0,0.12)], -0.04, 0.04) | rot(90, 0, -90) | rot(20, 0, 0) | move(-1.02, -0.74, 1.24)
_shear_lower = extrude2d([(0.0,-0.12),(0.68,-0.18),(1.22,0.06),(0.96,0.22),(0.52,0.08),(0.0,0.04)], -0.04, 0.04) | rot(90, 0, -90) | rot(62, 0, 0) | move(-1.02, -0.74, 1.14)
weapon_arm__bone_horn = _shear_upper | add(_shear_lower) | mat("pincer_blades", color=(0.88, 0.84, 0.74), metallic=0.35, roughness=0.45)

# --- OFFHAND_ARM (Left +X connected bloated sutured flesh arm + iron clamps + 3 splayed scalpel-claws) ---
_sh_l = box(0.32, 0.30, 0.30) | move(0.68, 0.0, 2.08)
_arm_l_up = box(0.28, 0.26, 0.68) | rot(10, 16, 0) | move(0.84, -0.06, 1.78)
_arm_l_lo = box(0.24, 0.24, 0.62) | rot(60, 8, 0) | move(0.96, -0.34, 1.34)
_hand_l = box(0.28, 0.24, 0.22) | move(1.02, -0.62, 1.18)
offhand_arm__primary = _sh_l | add(_arm_l_up) | add(_arm_l_lo) | add(_hand_l) | mat("flesh_arm_l", color=(0.50, 0.36, 0.34), metallic=0.0, roughness=0.78)

offhand_arm__secondary = (box(0.34, 0.32, 0.14) | move(0.86, -0.10, 1.62)) | add(box(0.32, 0.28, 0.14) | move(1.00, -0.50, 1.24)) | mat("arm_clamps_l", color=(0.38, 0.42, 0.48), metallic=0.82, roughness=0.38)

_claw1 = cone(0.06, 0.008, 0.66, segs=4) | rot(106, -12, 0) | move(0.90, -0.72, 1.16)
_claw2 = cone(0.068, 0.008, 0.76, segs=4) | rot(100, 0, 0) | move(1.02, -0.74, 1.18)
_claw3 = cone(0.06, 0.008, 0.66, segs=4) | rot(106, 12, 0) | move(1.14, -0.72, 1.16)
offhand_arm__bone_horn = _claw1 | add(_claw2) | add(_claw3) | mat("scalpel_claws", color=(0.88, 0.84, 0.74), metallic=0.3, roughness=0.45)
""",
    },
    {
        "id": "boss_floor_03",
        "name": "Caisson Boiler Juggernaut",
        "floor": 3,
        "floor_label": "Floor 3",
        "district": "Caisson / Boiler Furnace",
        "target_height_m": 2.90,
        "finishes": ("rusted_iron", "tarnished_brass", "rusted_iron", "charred_ember"),
        "palette": {
            "primary": "#3a383d",
            "primary_accent": "#9e3c14",
            "secondary": "#7d5e35",
            "secondary_accent": "#4a3018",
            "bone": "#8f9299",
            "accent": "#ff6a12",
        },
        "weak_point": "Incandescent molten furnace firebox blazing behind its heavy iron chest grate",
        "tell_pose": "Vents slag sparks from its twin boiler stacks while hoisting its pressurized iron piston-hammer overhead",
        "strike_pose": "Ground-cracking hydraulic pile-driver hammer smash paired with a molten slag-cannon blast",
        "combat_behavior": "Floor 3 Boiler Juggernaut; hulking iron dreadnought whose piston slams shatter cover and whose slag-cannon fires interceptable ember volleys.",
        "silhouette_notes": "Broad 2.90 m pressurized cast-iron Boiler Juggernaut echoing Furnace Glutton, Kiru Boiler-Walker & Slag-Pipe Bloater: octagonal riveted boiler chest with barred furnace-grate belly, twin asymmetric smokestacks, massive hydraulic piston-hammer right arm, hexagonal slag-cannon & shield left arm, diving-caisson furnace helm.",
        "forma_script": r"""
# Floor 3 Boss: Caisson Boiler Juggernaut (2.90m tall, ~2.60m wide, facing -Y)

# --- LEGS_LOWER (Heavy trapezoidal crusher-feet & hydraulic piston legs, z=0) ---
_crusher_l = extrude2d([(-0.26,-0.36),(0.26,-0.36),(0.30,0.24),(-0.30,0.24)], 0.0, 0.22) | move(0.46, -0.04, 0.0)
_greave_l = loft([(0.20,[(-0.24,-0.24),(0.24,-0.24),(0.24,0.24),(-0.24,0.24)]), (0.98,[(-0.26,-0.22),(0.26,-0.22),(0.26,0.26),(-0.26,0.26)])], segs=8) | move(0.46, 0.0, 0.0)
legs_lower__L__primary = _crusher_l | add(_greave_l) | mat("iron_leg_l", color=(0.26, 0.25, 0.28), metallic=0.82, roughness=0.5)

_crusher_r = extrude2d([(-0.26,-0.36),(0.26,-0.36),(0.30,0.24),(-0.30,0.24)], 0.0, 0.22) | move(-0.46, -0.04, 0.0)
_greave_r = loft([(0.20,[(-0.24,-0.24),(0.24,-0.24),(0.24,0.24),(-0.24,0.24)]), (0.98,[(-0.26,-0.22),(0.26,-0.22),(0.26,0.26),(-0.26,0.26)])], segs=8) | move(-0.46, 0.0, 0.0)
legs_lower__R__primary = _crusher_r | add(_greave_r) | mat("iron_leg_r", color=(0.26, 0.25, 0.28), metallic=0.82, roughness=0.5)

legs_lower__L__secondary = (box(0.36, 0.16, 0.30) | move(0.46, -0.26, 0.62)) | add(cyl(0.08, 0.72, segs=6, z0=0.0) | move(0.70, 0.0, 0.22)) | mat("piston_l", color=(0.56, 0.42, 0.24), metallic=0.85, roughness=0.38)
legs_lower__R__secondary = (box(0.36, 0.16, 0.30) | move(-0.46, -0.26, 0.62)) | add(cyl(0.08, 0.72, segs=6, z0=0.0) | move(-0.70, 0.0, 0.22)) | mat("piston_r", color=(0.56, 0.42, 0.24), metallic=0.85, roughness=0.38)

# --- TORSO_BASE (Pressurized octagonal cast-iron boiler hull + furnace grate mouth + CONNECTED twin slag smokestacks) ---
_hull = cyl(0.76, 1.24, segs=8, z0=0.94)
_firebox_cut = box(0.68, 0.52, 0.66) | move(0.0, -0.58, 1.56)
# Twin smokestacks built at local origin, tilted with rot(...), then moved solidly into upper rear hull!
_stack_l = (cyl(0.15, 1.02, segs=6, z0=0.0) | add(cyl(0.21, 0.10, segs=6, z0=0.88))) | rot(-14, 12, 0) | move(0.44, 0.42, 1.92)
_stack_r = (cyl(0.13, 0.84, segs=6, z0=0.0) | add(cyl(0.19, 0.10, segs=6, z0=0.70))) | rot(-16, -12, 0) | move(-0.44, 0.42, 1.92)
_manifold_l = box(0.28, 0.42, 0.28) | move(0.42, 0.36, 1.96)
_manifold_r = box(0.26, 0.42, 0.26) | move(-0.42, 0.36, 1.96)
torso_base__primary = _hull | cut(_firebox_cut) | add(_stack_l) | add(_stack_r) | add(_manifold_l) | add(_manifold_r) | mat("boiler_iron", color=(0.25, 0.24, 0.27), metallic=0.85, roughness=0.48)

# Bronze boiler bands, furnace grate bars & massive armored flange pauldrons
_band_b = cyl(0.80, 0.12, segs=8, z0=1.00) | cut(cyl(0.72, 0.24, segs=8, z0=0.94))
_band_t = cyl(0.80, 0.12, segs=8, z0=2.04) | cut(cyl(0.72, 0.24, segs=8, z0=1.98))
_pauldron_l = extrude2d([(-0.24,-0.34),(0.36,-0.30),(0.44,0.0),(0.36,0.32),(-0.24,0.34)], -0.16, 0.18) | rot(0, 20, 0) | move(0.80, 0.0, 2.02)
_pauldron_r = extrude2d([(-0.36,-0.30),(0.24,-0.34),(0.24,0.34),(-0.36,0.32),(-0.44,0.0)], -0.16, 0.18) | rot(0, -20, 0) | move(-0.80, 0.0, 2.02)
_grate_l = box(0.06, 0.06, 0.66) | move(-0.22, -0.74, 1.56)
_grate_r = box(0.06, 0.06, 0.66) | move(0.22, -0.74, 1.56)
_grate_m = box(0.68, 0.07, 0.07) | move(0.0, -0.74, 1.56)
torso_base__secondary = _band_b | add(_band_t) | add(_pauldron_l) | add(_pauldron_r) | add(_grate_l) | add(_grate_r) | add(_grate_m) | mat("boiler_bronze", color=(0.56, 0.42, 0.23), metallic=0.86, roughness=0.38)

# Glowing slag vents flush at exact top of tilted smokestacks
_slag_l = cyl(0.11, 0.08, segs=6, z0=0.96) | rot(-14, 12, 0) | move(0.44, 0.42, 1.92)
_slag_r = cyl(0.095, 0.08, segs=6, z0=0.78) | rot(-16, -12, 0) | move(-0.44, 0.42, 1.92)
torso_base__weak_accent = _slag_l | add(_slag_r) | mat("slag_glow", color=(1.0, 0.42, 0.08), metallic=0.0, roughness=0.2)

# --- CORE_SEAL (Blazing incandescent furnace firebox core inside chest grate) ---
_coals = box(0.54, 0.26, 0.52) | move(0.0, -0.52, 1.56)
_coal_c1 = cone(0.18, 0.04, 0.24, segs=4) | rot(90, 0, 0) | move(-0.12, -0.62, 1.66)
_coal_c2 = cone(0.18, 0.04, 0.24, segs=4) | rot(90, 0, 0) | move(0.12, -0.62, 1.46)
core_seal__weak_accent = _coals | add(_coal_c1) | add(_coal_c2) | mat("furnace_core", color=(1.0, 0.46, 0.08), metallic=0.0, roughness=0.18)

# --- HEAD_CROWN (Diving-caisson iron furnace helm + pressure-valve chimney crest + glowing visor grate) ---
_helm = revolve([(0.0, 0.56), (0.14, 0.54), (0.30, 0.42), (0.34, 0.14), (0.30, 0.0), (0.0, 0.0)], segs=8) | move(0.0, -0.04, 2.16)
_visor_cut = box(0.38, 0.24, 0.14) | move(0.0, -0.34, 2.40)
_crest = extrude2d([(-0.07,-0.22),(0.07,-0.22),(0.07,0.22),(-0.07,0.22)], 0.0, 0.24) | move(0.0, -0.04, 2.66)
head_crown__secondary = _helm | cut(_visor_cut) | add(_crest) | mat("caisson_helm", color=(0.56, 0.43, 0.25), metallic=0.86, roughness=0.38)

head_crown__bone_horn = (cyl(0.10, 0.22, segs=6, z0=0.0) | move(0.0, -0.04, 2.68)) | add(box(0.05, 0.06, 0.16) | move(-0.10, -0.34, 2.40)) | add(box(0.05, 0.06, 0.16) | move(0.10, -0.34, 2.40)) | mat("helm_steel", color=(0.62, 0.64, 0.68), metallic=0.9, roughness=0.3)
head_crown__weak_accent = box(0.32, 0.10, 0.12) | move(0.0, -0.30, 2.40) | mat("visor_ember", color=(1.0, 0.48, 0.10), metallic=0.0, roughness=0.18)

# --- WEAPON_ARM (Right -X connected hydraulic piston-arm + colossal pressurized anvil hammer-head) ---
_p_sh = cyl(0.20, 0.30, segs=6, axis=x) | move(-0.84, 0.0, 1.94)
_p_uarm = box(0.30, 0.30, 0.66) | rot(10, -14, 0) | move(-1.00, -0.06, 1.66)
_p_elbow = cyl(0.18, 0.32, segs=6, axis=x) | move(-1.08, -0.14, 1.32)
_hammer_head = extrude2d([(-0.28,-0.34),(0.28,-0.34),(0.36,0.0),(0.28,0.34),(-0.28,0.34),(-0.36,0.0)], -0.46, 0.46) | rot(90, 0, 90) | move(-1.14, -0.82, 1.12)
weapon_arm__primary = _p_sh | add(_p_uarm) | add(_p_elbow) | add(_hammer_head) | mat("hammer_iron", color=(0.27, 0.26, 0.30), metallic=0.85, roughness=0.45)

_p_rod = cyl(0.11, 0.72, segs=6) | rot(70, 0, 0) | move(-1.12, -0.44, 1.22)
_hammer_collar = cyl(0.24, 0.22, segs=6) | rot(70, 0, 0) | move(-1.14, -0.60, 1.18)
_anvil_spikes = (cone(0.14, 0.02, 0.28, segs=4) | rot(90, 0, 0) | move(-1.14, -1.26, 1.24)) | add(cone(0.14, 0.02, 0.28, segs=4) | rot(90, 0, 0) | move(-1.14, -1.26, 1.00))
weapon_arm__bone_horn = _p_rod | add(_hammer_collar) | add(_anvil_spikes) | mat("piston_steel", color=(0.64, 0.66, 0.70), metallic=0.9, roughness=0.28)
weapon_arm__weak_accent = box(0.40, 0.14, 0.24) | move(-1.14, -0.82, 1.12) | mat("hammer_vent", color=(1.0, 0.45, 0.08), metallic=0.0, roughness=0.2)

# --- OFFHAND_ARM (Left +X connected armored slag-cannon & angled iron blast-baffle shield) ---
_l_sh = cyl(0.20, 0.30, segs=6, axis=x) | move(0.84, 0.0, 1.94)
_l_uarm = box(0.28, 0.28, 0.64) | rot(10, 14, 0) | move(1.00, -0.06, 1.66)
_l_elbow = box(0.30, 0.34, 0.30) | move(1.08, -0.16, 1.32)
_cannon_barrel = (cyl(0.22, 0.94, segs=6, axis=y) | cut(cyl(0.14, 0.46, segs=6, axis=y) | move(0.0, -0.34, 0.0))) | move(1.10, -0.52, 1.30)
offhand_arm__primary = _l_sh | add(_l_uarm) | add(_l_elbow) | add(_cannon_barrel) | mat("slag_cannon", color=(0.26, 0.25, 0.29), metallic=0.85, roughness=0.45)

_shield = extrude2d([(-0.10,-0.34),(0.10,-0.28),(0.14,0.28),(-0.10,0.34)], 0.88, 1.84) | move(1.32, -0.38, 0.0)
_muzzle_ring = (cyl(0.26, 0.12, segs=6, axis=y) | cut(cyl(0.16, 0.20, segs=6, axis=y))) | move(1.10, -0.94, 1.30)
offhand_arm__secondary = _shield | add(_muzzle_ring) | mat("baffle_bronze", color=(0.58, 0.43, 0.24), metallic=0.85, roughness=0.38)
offhand_arm__weak_accent = cyl(0.13, 0.14, segs=6, axis=y) | move(1.10, -0.84, 1.30) | mat("muzzle_slag", color=(1.0, 0.46, 0.10), metallic=0.0, roughness=0.18)
""",
    },
    {
        "id": "boss_floor_04",
        "name": "Frost-Glass Briar Matriarch",
        "floor": 4,
        "floor_label": "Floor 4",
        "district": "Winter Conservatory / Glazed Orchard",
        "target_height_m": 3.30,
        "finishes": ("chitin_carapace", "void_shadow", "bone_ivory", "sickly_glow"),
        "palette": {
            "primary": "#38646e",
            "primary_accent": "#79c8d8",
            "secondary": "#202b27",
            "secondary_accent": "#46284d",
            "bone": "#d6e6eb",
            "accent": "#66dcff",
        },
        "weak_point": "Luminous frost-cyan conservatory prism-heart nestled inside her diamond briar rib-window",
        "tell_pose": "Draws her jagged stained-glass halberd-crest across her shoulder as her crystalline briar-claw flares",
        "strike_pose": "Sweeping 2.2 m stained-glass halberd cleave followed by a piercing frost-thorn lance thrust",
        "combat_behavior": "Floor 4 Winter Conservatory Sovereign; towering razor-sharp reach punishes greedy approaches while shattering her frost-glass limbs unlocks the prism heart.",
        "silhouette_notes": "Tall 3.30 m Frost-Glass & Bone Briar Matriarch echoing Glasshouse Mantis, Tendril Arachnid & Conservatory Wyrm: 5-spire stained-glass rose-window crown, wasp-waisted glacial-glass corset with briar ribs, 2.2 m jagged stained-glass halberd on right arm, thorny triple-prong crystal claw-buckler on left, tall gothic root-stilt skirt.",
        "forma_script": r"""
# Floor 4 Boss: Frost-Glass Briar Matriarch (3.30m tall, facing -Y)

# --- LEGS_LOWER (Tall stately gothic briar-stilt legs & angular root-skirt, z=0) ---
_l_heel = extrude2d([(-0.15,-0.26),(0.15,-0.26),(0.11,0.18),(-0.11,0.18)], 0.0, 0.15) | move(0.28, -0.02, 0.0)
_l_stilt = loft([(0.12,[(-0.10,-0.12),(0.10,-0.12),(0.10,0.12),(-0.10,0.12)]), (0.76,[(-0.14,-0.14),(0.14,-0.14),(0.14,0.14),(-0.14,0.14)]), (1.36,[(-0.18,-0.16),(0.18,-0.16),(0.18,0.18),(-0.18,0.18)])], segs=8) | move(0.28, 0.0, 0.0)
_l_thorn = cone(0.06, 0.01, 0.36, segs=4) | rot(45, 25, 0) | move(0.38, -0.10, 0.80)
legs_lower__L__secondary = _l_heel | add(_l_stilt) | add(_l_thorn) | mat("briar_leg_l", color=(0.14, 0.19, 0.18), metallic=0.25, roughness=0.65)

_r_heel = extrude2d([(-0.15,-0.26),(0.15,-0.26),(0.11,0.18),(-0.11,0.18)], 0.0, 0.15) | move(-0.28, -0.02, 0.0)
_r_stilt = loft([(0.12,[(-0.10,-0.12),(0.10,-0.12),(0.10,0.12),(-0.10,0.12)]), (0.76,[(-0.14,-0.14),(0.14,-0.14),(0.14,0.14),(-0.14,0.14)]), (1.36,[(-0.18,-0.16),(0.18,-0.16),(0.18,0.18),(-0.18,0.18)])], segs=8) | move(-0.28, 0.0, 0.0)
_r_thorn = cone(0.06, 0.01, 0.36, segs=4) | rot(45, -25, 0) | move(-0.38, -0.10, 0.80)
legs_lower__R__secondary = _r_heel | add(_r_stilt) | add(_r_thorn) | mat("briar_leg_r", color=(0.14, 0.19, 0.18), metallic=0.25, roughness=0.65)

# Flared frost-glass gothic skirt panels anchored at waist & flaring cleanly down to shins
legs_lower__L__primary = loft([(0.34,[(0.02,-0.24),(0.52,-0.18),(0.54,0.22),(0.02,0.26)]), (1.30,[(0.0,-0.20),(0.34,-0.18),(0.32,0.20),(0.0,0.22)])], segs=8) | mat("glass_skirt_l", color=(0.24, 0.44, 0.50), metallic=0.35, roughness=0.28)
legs_lower__R__primary = loft([(0.34,[(-0.52,-0.18),(-0.02,-0.24),(-0.02,0.26),(-0.54,0.22)]), (1.30,[(-0.34,-0.18),(0.0,-0.20),(0.0,0.22),(-0.32,0.20)])], segs=8) | mat("glass_skirt_r", color=(0.24, 0.44, 0.50), metallic=0.35, roughness=0.28)

# --- TORSO_BASE (Wasp-waisted frost-glass bodice + flaring stained-glass wing-pauldrons + briar-vine ribs) ---
_bodice = loft([(1.28,[(-0.34,-0.20),(0.34,-0.20),(0.32,0.22),(-0.32,0.22)]), (1.66,[(-0.22,-0.18),(0.22,-0.18),(0.22,0.20),(-0.22,0.20)]), (2.34,[(-0.50,-0.24),(0.50,-0.24),(0.44,0.28),(-0.44,0.28)])], segs=8)
_chest_win = box(0.36, 0.34, 0.48) | rot(0, 45, 0) | move(0.0, -0.20, 2.00)
_wing_l = extrude2d([(0.0,-0.08),(0.68,-0.10),(0.88,0.34),(0.42,0.52),(0.0,0.26)], -0.05, 0.05) | rot(82, 0, -16) | move(0.38, 0.06, 2.22)
_wing_r = extrude2d([(-0.68,-0.10),(0.0,-0.08),(0.0,0.26),(-0.42,0.52),(-0.88,0.34)], -0.05, 0.05) | rot(82, 0, 16) | move(-0.38, 0.06, 2.22)
torso_base__primary = _bodice | cut(_chest_win) | add(_wing_l) | add(_wing_r) | mat("frost_glass_bodice", color=(0.26, 0.48, 0.54), metallic=0.4, roughness=0.25)

# Dark briar-thorn corset ribs & sweeping dorsal tendrils (rot BEFORE move!)
_briar_ribs = box(0.30, 0.06, 0.055) | rot(0, -32, -16) | move(0.18, -0.24, 2.18)
_briar_ribs = _briar_ribs | add(box(0.30, 0.06, 0.055) | rot(0, 32, -16) | move(0.18, -0.24, 1.82))
_briar_ribs = _briar_ribs | add(box(0.30, 0.06, 0.055) | rot(0, 32, 16) | move(-0.18, -0.24, 2.18))
_briar_ribs = _briar_ribs | add(box(0.30, 0.06, 0.055) | rot(0, -32, 16) | move(-0.18, -0.24, 1.82))
_briar_ribs = _briar_ribs | add(cone(0.065, 0.01, 0.68, segs=4) | rot(-32, 22, 0) | move(0.24, 0.24, 2.34))
_briar_ribs = _briar_ribs | add(cone(0.065, 0.01, 0.68, segs=4) | rot(-32, -22, 0) | move(-0.24, 0.24, 2.34))
torso_base__secondary = _briar_ribs | mat("briar_vines", color=(0.15, 0.21, 0.19), metallic=0.2, roughness=0.68)

# --- CORE_SEAL (Prismatic frost-cyan diamond heart-crystal nested in chest window) ---
_prism_u = cone(0.17, 0.01, 0.25, segs=4, z0=0.0) | move(0.0, -0.20, 2.00)
_prism_d = cone(0.01, 0.17, 0.25, segs=4, z0=-0.25) | move(0.0, -0.20, 2.00)
core_seal__weak_accent = _prism_u | add(_prism_d) | mat("prism_heart", color=(0.40, 0.88, 1.0), metallic=0.1, roughness=0.15)

# --- HEAD_CROWN (5-spire frost-glass sunburst halberd-crown + stained-glass halo + narrow bone mask + cyan eyes) ---
_neck_f = cyl(0.10, 0.18, segs=6, z0=0.0) | move(0.0, 0.0, 2.30)
_mask = loft([(2.40,[(-0.10,-0.12),(0.10,-0.12),(0.12,0.10),(-0.12,0.10)]), (2.68,[(-0.16,-0.16),(0.16,-0.16),(0.16,0.14),(-0.16,0.14)]), (2.82,[(-0.12,-0.10),(0.12,-0.10),(0.12,0.12),(-0.12,0.12)])], segs=8)
_spire_c = cone(0.08, 0.01, 0.56, segs=4, z0=0.0) | move(0.0, 0.0, 2.74)
_spire_l1 = cone(0.065, 0.01, 0.48, segs=4, z0=0.0) | rot(0, 28, 0) | move(0.12, 0.0, 2.76)
_spire_r1 = cone(0.065, 0.01, 0.48, segs=4, z0=0.0) | rot(0, -28, 0) | move(-0.12, 0.0, 2.76)
_spire_l2 = cone(0.055, 0.01, 0.40, segs=4, z0=0.0) | rot(0, 58, 0) | move(0.16, 0.0, 2.72)
_spire_r2 = cone(0.055, 0.01, 0.40, segs=4, z0=0.0) | rot(0, -58, 0) | move(-0.16, 0.0, 2.72)
head_crown__bone_horn = _neck_f | add(_mask) | add(_spire_c) | add(_spire_l1) | add(_spire_r1) | add(_spire_l2) | add(_spire_r2) | mat("frost_crown_bone", color=(0.84, 0.90, 0.92), metallic=0.15, roughness=0.45)

# Stained-glass fan halo seated directly behind her crown
head_crown__primary = extrude2d([(-0.24,0.0),(0.24,0.0),(0.40,0.20),(0.0,0.40),(-0.40,0.20)], -0.04, 0.04) | rot(90, 0, 0) | move(0.0, 0.10, 2.70) | mat("stained_halo", color=(0.28, 0.54, 0.62), metallic=0.35, roughness=0.22)
head_crown__weak_accent = (box(0.05, 0.05, 0.035) | move(-0.06, -0.17, 2.64)) | add(box(0.05, 0.05, 0.035) | move(0.06, -0.17, 2.64)) | mat("glacial_eyes", color=(0.42, 0.92, 1.0), metallic=0.0, roughness=0.15)

# --- WEAPON_ARM (Right -X connected briar-arm wielding towering 2.2m stained-glass halberd-crest) ---
_r_sh = cyl(0.13, 0.24, segs=6, axis=x) | move(-0.54, 0.0, 2.20)
_r_uarm = box(0.17, 0.17, 0.68) | rot(10, -14, 0) | move(-0.64, -0.06, 1.92)
_r_elbow = cyl(0.11, 0.20, segs=6, axis=x) | move(-0.72, -0.14, 1.60)
_r_farm = box(0.15, 0.15, 0.62) | rot(64, -6, 0) | move(-0.77, -0.36, 1.50)
_r_hand = box(0.17, 0.20, 0.18) | move(-0.82, -0.62, 1.38)
# Build entire halberd assembly in local Z-up coordinates around grip (0,0,0), then tilt & place in hand!
_pole_local = cyl(0.044, 2.15, segs=6, z0=-0.75)
_butt_spike = cone(0.065, 0.01, 0.26, segs=4) | rot(180, 0, 0) | move(0.0, 0.0, -0.75)
_halberd_shaft = (_pole_local | add(_butt_spike)) | rot(22, 0, 0) | move(-0.82, -0.62, 1.38)
weapon_arm__secondary = _r_sh | add(_r_uarm) | add(_r_elbow) | add(_r_farm) | add(_r_hand) | add(_halberd_shaft) | mat("halberd_shaft", color=(0.15, 0.21, 0.19), metallic=0.25, roughness=0.62)

# Jagged stained-glass gothic halberd axe-crest & spearhead tip built in exact same local frame!
_axe_local = extrude2d([
  (0.0, 0.62), (0.48, 0.44), (0.64, 0.84), (0.48, 1.24),
  (0.18, 1.12), (0.0, 1.22), (-0.32, 0.96), (-0.12, 0.78)
], -0.035, 0.035) | rot(90, 0, -90)
_tip_local = cone(0.09, 0.01, 0.56, segs=4, z0=1.32)
weapon_arm__bone_horn = (_axe_local | add(_tip_local)) | rot(22, 0, 0) | move(-0.82, -0.62, 1.38) | mat("halberd_blade", color=(0.82, 0.90, 0.94), metallic=0.45, roughness=0.28)
weapon_arm__weak_accent = (box(0.09, 0.14, 0.24) | move(0.0, -0.10, 0.90)) | rot(22, 0, 0) | move(-0.82, -0.62, 1.38) | mat("halberd_gem", color=(0.45, 0.92, 1.0), metallic=0.1, roughness=0.15)

# --- OFFHAND_ARM (Left +X connected thorny crystalline briar-claw + frost-glass wing-buckler) ---
_l_sh = cyl(0.13, 0.24, segs=6, axis=x) | move(0.54, 0.0, 2.20)
_l_uarm = box(0.17, 0.17, 0.68) | rot(10, 14, 0) | move(0.64, -0.06, 1.92)
_l_elbow = cyl(0.11, 0.20, segs=6, axis=x) | move(0.72, -0.14, 1.60)
_l_farm = box(0.15, 0.15, 0.62) | rot(64, 6, 0) | move(0.77, -0.36, 1.50)
_l_hand = box(0.18, 0.20, 0.18) | move(0.82, -0.62, 1.38)
offhand_arm__secondary = _l_sh | add(_l_uarm) | add(_l_elbow) | add(_l_farm) | add(_l_hand) | mat("briar_arm_l", color=(0.15, 0.21, 0.19), metallic=0.25, roughness=0.65)

_buckler = extrude2d([(-0.04,-0.32),(0.08,-0.24),(0.14,0.0),(0.08,0.24),(-0.04,0.32)], -0.46, 0.46) | rot(18, 0, 0) | move(0.92, -0.42, 1.50)
offhand_arm__primary = _buckler | mat("frost_buckler", color=(0.28, 0.52, 0.58), metallic=0.4, roughness=0.22)

_thorn1 = cone(0.052, 0.008, 0.66, segs=4) | rot(106, -12, 0) | move(0.72, -0.70, 1.36)
_thorn2 = cone(0.058, 0.008, 0.80, segs=4) | rot(100, 0, 0) | move(0.82, -0.72, 1.38)
_thorn3 = cone(0.052, 0.008, 0.66, segs=4) | rot(106, 12, 0) | move(0.92, -0.70, 1.36)
offhand_arm__bone_horn = _thorn1 | add(_thorn2) | add(_thorn3) | mat("crystal_claws", color=(0.84, 0.92, 0.95), metallic=0.35, roughness=0.28)
""",
    },
]


# ---------------------------------------------------------------------------
# Forma Invocation & GLB Reader
# ---------------------------------------------------------------------------

def run_forma(boss_id: str, script: str, out_glb: Path, out_png: Path) -> dict[str, Any]:
    """Run Forma CLI with --strict --scene, exporting GLB + 4-view 1024px studio PNG."""
    TMP_DIR.mkdir(parents=True, exist_ok=True)
    PREVIEWS_DIR.mkdir(parents=True, exist_ok=True)
    script_path = PREVIEWS_DIR / f"{boss_id}.forma"
    script_path.write_text(script.strip() + "\n", encoding="utf-8")

    env = os.environ.copy()
    env["TMPDIR"] = str(TMP_DIR)
    cmd = [
        "forma",
        "eval",
        "--strict",
        "--scene",
        "--json",
        "--out",
        str(out_glb),
        "--render",
        str(out_png),
        "--size",
        "1024",
        "--view",
        "quad",
        str(script_path),
    ]
    proc = subprocess.run(cmd, env=env, capture_output=True, text=True, check=False)
    if proc.returncode != 0:
        raise RuntimeError(
            f"Forma failed for {boss_id} (rc={proc.returncode}):\nSTDOUT:\n{proc.stdout}\nSTDERR:\n{proc.stderr}"
        )
    report = json.loads(proc.stdout)
    if not report.get("ok"):
        raise RuntimeError(f"Forma report not ok for {boss_id}: {report}")
    for pname, pinfo in report.get("parts", {}).items():
        if not pinfo.get("watertight") or pinfo.get("non_manifold_edges", 0) != 0 or pinfo.get("nan_verts", 0) != 0:
            raise RuntimeError(f"Forma part {boss_id}/{pname} failed manifold check: {pinfo}")
    return report


def _read_glb_accessor(g: dict[str, Any], bin_blob: bytes, acc_idx: int) -> np.ndarray:
    acc = g["accessors"][acc_idx]
    bv = g["bufferViews"][acc["bufferView"]]
    comp_map = {5120: "<i1", 5121: "<u1", 5122: "<i2", 5123: "<u2", 5125: "<u4", 5126: "<f4"}
    count_map = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}
    dtype = np.dtype(comp_map[acc["componentType"]])
    ncomp = count_map[acc["type"]]
    count = int(acc["count"])
    offset = int(bv.get("byteOffset", 0)) + int(acc.get("byteOffset", 0))
    stride = bv.get("byteStride")
    if stride and stride != dtype.itemsize * ncomp:
        out = np.empty((count, ncomp), dtype=dtype)
        for i in range(count):
            row_off = offset + i * stride
            out[i] = np.frombuffer(bin_blob, dtype=dtype, count=ncomp, offset=row_off)
        return out
    arr = np.frombuffer(bin_blob, dtype=dtype, count=count * ncomp, offset=offset)
    return arr.reshape((count, ncomp)).copy() if ncomp > 1 else arr.copy()


def load_forma_glb_parts(glb_path: Path) -> list[tuple[str, np.ndarray, np.ndarray]]:
    """Read all named mesh nodes from a Forma GLB and convert to MD3 coordinates (+X fwd, +Y left, +Z up)."""
    data = glb_path.read_bytes()
    magic, ver, _ = struct.unpack_from("<4sII", data, 0)
    if magic != b"glTF" or ver != 2:
        raise ValueError(f"Invalid GLB header in {glb_path}")
    json_len, json_type = struct.unpack_from("<II", data, 12)
    if json_type != 0x4E4F534A:
        raise ValueError(f"Expected JSON chunk in {glb_path}")
    g = json.loads(data[20 : 20 + json_len].decode("utf-8"))
    bin_hdr_off = 20 + json_len
    bin_len, bin_type = struct.unpack_from("<II", data, bin_hdr_off)
    if bin_type != 0x004E4942:
        raise ValueError(f"Expected BIN chunk in {glb_path}")
    bin_blob = data[bin_hdr_off + 8 : bin_hdr_off + 8 + bin_len]

    parts: list[tuple[str, np.ndarray, np.ndarray]] = []
    for node in g.get("nodes", []):
        if "mesh" not in node:
            continue
        mesh = g["meshes"][node["mesh"]]
        node_name = node.get("name") or mesh.get("name") or f"part_{node['mesh']}"
        pos_list: list[np.ndarray] = []
        tri_list: list[np.ndarray] = []
        v_off = 0
        for prim in mesh.get("primitives", []):
            pos_glb = _read_glb_accessor(g, bin_blob, prim["attributes"]["POSITION"]).astype(np.float64)
            # Apply optional node TRS if ever present
            if "scale" in node:
                pos_glb = pos_glb * np.asarray(node["scale"], dtype=np.float64)
            if "translation" in node:
                pos_glb = pos_glb + np.asarray(node["translation"], dtype=np.float64)
            # Cyclic map GLB Y-up (x_f, z_f, -y_f) -> MD3 Z-up (+X fwd=-y_f, +Y left=+x_f, +Z up=+z_f)
            pos_md3 = np.stack([pos_glb[:, 2], pos_glb[:, 0], pos_glb[:, 1]], axis=1)
            if "indices" in prim:
                idx = _read_glb_accessor(g, bin_blob, prim["indices"]).astype(np.int32).reshape(-1, 3)
            else:
                idx = np.arange(len(pos_md3), dtype=np.int32).reshape(-1, 3)
            pos_list.append(pos_md3)
            tri_list.append(idx + v_off)
            v_off += len(pos_md3)
        if pos_list:
            parts.append((node_name, np.concatenate(pos_list, axis=0), np.concatenate(tri_list, axis=0)))
    return parts


# ---------------------------------------------------------------------------
# Flat-Facet Unrolling, Box UV Projection & Hierarchical 64-Frame Rigging
# ---------------------------------------------------------------------------

def _parse_part_name(name: str) -> tuple[str, str, str]:
    """Parse '<surface>__<zone>' or '<surface>__<L|R>__<zone>'."""
    tokens = name.split("__")
    surf = tokens[0]
    if surf not in SURFACE_NAMES:
        raise ValueError(f"Unknown boss surface prefix '{surf}' in Forma node '{name}'")
    if len(tokens) == 2:
        return surf, "C", tokens[1]
    if len(tokens) == 3:
        return surf, tokens[1], tokens[2]
    raise ValueError(f"Unexpected Forma node name format: '{name}'")


def _box_project_unroll(verts: np.ndarray, tris: np.ndarray, zone: str) -> tuple[np.ndarray, np.ndarray]:
    """Unroll triangles into flat-shaded (3*T, 3) positions and (3*T, 2) atlas-zone UVs."""
    lo = verts.min(axis=0)
    span = np.maximum(verts.max(axis=0) - lo, 1e-4)
    u0, u1, v0, v1 = ATLAS_ZONES.get(zone, ATLAS_ZONES["primary"])

    p0 = verts[tris[:, 0]]
    p1 = verts[tris[:, 1]]
    p2 = verts[tris[:, 2]]
    fn = np.cross(p1 - p0, p2 - p0)
    an = np.abs(fn)

    v_out = np.empty((len(tris) * 3, 3), dtype=np.float64)
    v_out[0::3] = p0
    v_out[1::3] = p1
    v_out[2::3] = p2

    uv_out = np.empty((len(tris) * 3, 2), dtype=np.float32)
    norm_p = (v_out - lo) / span
    an_rep = np.repeat(an, 3, axis=0)

    top_mask = (an_rep[:, 2] >= an_rep[:, 0]) & (an_rep[:, 2] >= an_rep[:, 1])
    x_mask = (~top_mask) & (an_rep[:, 0] >= an_rep[:, 1])
    y_mask = (~top_mask) & (~x_mask)

    u_raw = np.empty(len(v_out), dtype=np.float64)
    v_raw = np.empty(len(v_out), dtype=np.float64)
    u_raw[top_mask] = norm_p[top_mask, 0]
    v_raw[top_mask] = norm_p[top_mask, 1]
    u_raw[x_mask] = norm_p[x_mask, 1]
    v_raw[x_mask] = 1.0 - norm_p[x_mask, 2]
    u_raw[y_mask] = norm_p[y_mask, 0]
    v_raw[y_mask] = 1.0 - norm_p[y_mask, 2]

    uv_out[:, 0] = (u0 + np.clip(u_raw, 0.0, 1.0) * (u1 - u0)).astype(np.float32)
    uv_out[:, 1] = (v0 + np.clip(v_raw, 0.0, 1.0) * (v1 - v0)).astype(np.float32)
    return v_out, uv_out


def _compute_flat_normals(pos: np.ndarray) -> np.ndarray:
    p = pos.reshape(-1, 3, 3)
    fn = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
    lens = np.linalg.norm(fn, axis=1, keepdims=True)
    safe = np.where(lens > 1e-10, lens, 1.0)
    fn = np.where(lens > 1e-10, fn / safe, np.array([1.0, 0.0, 0.0]))
    return np.repeat(fn, 3, axis=0).astype(np.float32)


def _rot_xyz(deg_x: float, deg_y: float, deg_z: float) -> np.ndarray:
    rx, ry, rz = math.radians(deg_x), math.radians(deg_y), math.radians(deg_z)
    cx, sx = math.cos(rx), math.sin(rx)
    cy, sy = math.cos(ry), math.sin(ry)
    cz, sz = math.cos(rz), math.sin(rz)
    mx = np.array([[1.0, 0.0, 0.0], [0.0, cx, -sx], [0.0, sx, cx]])
    my = np.array([[cy, 0.0, sy], [0.0, 1.0, 0.0], [-sy, 0.0, cy]])
    mz = np.array([[cz, -sz, 0.0], [sz, cz, 0.0], [0.0, 0.0, 1.0]])
    return mz @ my @ mx


def _smoothstep(t: float) -> float:
    t = max(0.0, min(1.0, float(t)))
    return t * t * (3.0 - 2.0 * t)


def _apply_rigid(pts: np.ndarray, pivot: np.ndarray, rot: np.ndarray, trans: np.ndarray) -> np.ndarray:
    return ((pts - pivot) @ rot.T) + pivot + trans


def _compose_transform(
    p_rot: np.ndarray,
    p_pivot: np.ndarray,
    p_trans: np.ndarray,
    c_rot: np.ndarray,
    c_pivot: np.ndarray,
    c_trans: np.ndarray,
) -> tuple[np.ndarray, np.ndarray]:
    """Compose child rigid transform under parent rigid transform: x' = R_total @ x + t_total."""
    # Child: x1 = c_rot @ (x - c_pivot) + c_pivot + c_trans
    # Parent: x2 = p_rot @ (x1 - p_pivot) + p_pivot + p_trans
    r_tot = p_rot @ c_rot
    t_child = c_pivot + c_trans - c_rot @ c_pivot
    t_tot = p_rot @ (t_child - p_pivot) + p_pivot + p_trans
    return r_tot, t_tot


def _eval_boss_pose(f: int, floor_idx: int) -> dict[str, Any]:
    """Compute articulated 64-frame boss joint angles (degrees) and root/core offsets."""
    # Subtle per-floor cadence personality (e.g. heavy boiler vs agile matriarch)
    heaviness = {1: 1.0, 2: 1.08, 3: 1.18, 4: 0.90}[floor_idx]

    pose: dict[str, Any] = {
        "root_z": 0.0,
        "root_x": 0.0,
        "torso_rot": (0.0, 0.0, 0.0),      # (roll X, pitch Y [+fwd], yaw Z [+left])
        "head_rot": (0.0, 0.0, 0.0),
        "wep_rot": (0.0, 0.0, 0.0),
        "off_rot": (0.0, 0.0, 0.0),
        "leg_l_pitch": 0.0,
        "leg_r_pitch": 0.0,
        "core_push_x": 0.0,
        "core_scale": 1.0,
        "corpse_t": 0.0,
    }

    if f == 0:
        return pose

    if 1 <= f <= 12:
        # Menacing boss idle: slow breathing heave, scanning crown, poised weapon/offhand sway
        ph = (f - 1) / 12.0 * 2.0 * math.pi
        s = math.sin(ph)
        c = 0.5 - 0.5 * math.cos(ph)
        pose["root_z"] = 0.035 * c
        pose["torso_rot"] = (2.2 * s, 3.0 * c, 3.5 * s)
        pose["head_rot"] = (-2.0 * s, -3.5 * c, -8.5 * s)
        pose["wep_rot"] = (4.0 * s, -6.0 * c - 4.0 * s, -5.0 * s)
        pose["off_rot"] = (-5.0 * s, 5.5 * s, 6.0 * c)
        pose["core_push_x"] = 0.015 * c
        pose["core_scale"] = 1.0 + 0.04 * c
        return pose

    if 13 <= f <= 24:
        # Heavy boss arena stalk: alternating leg stride, weighty torso roll, weapon poised forward
        ph = (f - 13) / 12.0 * 2.0 * math.pi
        s = math.sin(ph)
        bounce = abs(math.sin(ph))
        pose["root_z"] = 0.055 * bounce
        pose["root_x"] = 0.04 * math.cos(ph)
        pose["torso_rot"] = (5.5 * s, 7.5 + 3.0 * bounce, -9.0 * s)
        pose["head_rot"] = (-3.0 * s, -6.0, 7.0 * s)
        pose["wep_rot"] = (6.0 * s, -12.0 + 10.0 * s, -10.0 * s)
        pose["off_rot"] = (-6.0 * s, -10.0 * s, 10.0 * s)
        pose["leg_l_pitch"] = 20.0 * s / heaviness
        pose["leg_r_pitch"] = -20.0 * s / heaviness
        return pose

    if 25 <= f <= 36:
        # Telegraphed 2-beat heavy strike (peak frame 31!)
        # 25..29: massive wind-up; 30..32: crushing cleave/slam (31 peak); 33..36: heavy recovery
        if f <= 29:
            w = _smoothstep((f - 24) / 5.0)
            pose["root_z"] = 0.06 * w
            pose["root_x"] = -0.14 * w
            pose["torso_rot"] = (-7.0 * w, -14.0 * w, -24.0 * w)
            pose["head_rot"] = (4.0 * w, 8.0 * w, 16.0 * w)
            pose["wep_rot"] = (-16.0 * w, -68.0 * w, -22.0 * w)
            pose["off_rot"] = (10.0 * w, 14.0 * w, 26.0 * w)
            pose["leg_r_pitch"] = -12.0 * w
            pose["leg_l_pitch"] = 8.0 * w
        elif f <= 32:
            t = _smoothstep((f - 29) / 2.0)  # f=30 -> 0.5, f=31 -> 1.0, f=32 -> 1.0
            slam = 1.0 if f == 31 else (0.72 if f == 30 else 0.88)
            pose["root_z"] = -0.09 * slam
            pose["root_x"] = 0.24 * slam
            pose["torso_rot"] = (10.0 * slam, 24.0 * slam, 26.0 * slam)
            pose["head_rot"] = (-6.0 * slam, -10.0 * slam, -14.0 * slam)
            pose["wep_rot"] = (18.0 * slam, 56.0 * slam, 34.0 * slam)
            pose["off_rot"] = (-14.0 * slam, -18.0 * slam, -24.0 * slam)
            pose["leg_l_pitch"] = -14.0 * slam
            pose["leg_r_pitch"] = 14.0 * slam
        else:
            rec = _smoothstep((36 - f) / 4.0)
            pose["root_z"] = -0.08 * rec
            pose["root_x"] = 0.20 * rec
            pose["torso_rot"] = (8.0 * rec, 18.0 * rec, 18.0 * rec)
            pose["head_rot"] = (-4.0 * rec, -8.0 * rec, -10.0 * rec)
            pose["wep_rot"] = (12.0 * rec, 42.0 * rec, 24.0 * rec)
            pose["off_rot"] = (-10.0 * rec, -12.0 * rec, -16.0 * rec)
            pose["leg_l_pitch"] = -10.0 * rec
            pose["leg_r_pitch"] = 10.0 * rec
        return pose

    if 37 <= f <= 46:
        # Phase Enrage roar: torso arches back, arms flare wide, core_seal pulses & surges forward!
        u = (f - 37) / 9.0
        if u <= 0.35:
            e = _smoothstep(u / 0.35)
        elif u <= 0.72:
            e = 1.0
        else:
            e = _smoothstep((1.0 - u) / 0.28)
        tremor = math.sin((f - 37) * 2.1) * 0.14 * e
        pose["root_z"] = 0.08 * e
        pose["root_x"] = -0.10 * e
        pose["torso_rot"] = (4.0 * tremor, -18.0 * e, 6.0 * tremor)
        pose["head_rot"] = (5.0 * tremor, -28.0 * e, 8.0 * tremor)
        pose["wep_rot"] = (-32.0 * e, -42.0 * e, -38.0 * e)
        pose["off_rot"] = (32.0 * e, -38.0 * e, 38.0 * e)
        pose["core_push_x"] = 0.10 * e + 0.025 * math.sin((f - 37) * 2.4) * e
        pose["core_scale"] = 1.0 + 0.22 * e + 0.06 * math.sin((f - 37) * 2.4) * e
        return pose

    if 47 <= f <= 53:
        # Stagger: violent knockback, guard thrown open, head whips back
        u = (f - 47) / 6.0
        st = _smoothstep(u / 0.35) if u <= 0.35 else _smoothstep((1.0 - u) / 0.65)
        pose["root_z"] = -0.06 * st
        pose["root_x"] = -0.22 * st
        pose["torso_rot"] = (-14.0 * st, -22.0 * st, 18.0 * st)
        pose["head_rot"] = (16.0 * st, -24.0 * st, -20.0 * st)
        pose["wep_rot"] = (-22.0 * st, 18.0 * st, -34.0 * st)
        pose["off_rot"] = (20.0 * st, -24.0 * st, 30.0 * st)
        pose["leg_l_pitch"] = 12.0 * st
        pose["leg_r_pitch"] = -8.0 * st
        return pose

    if 54 <= f <= 59:
        # Sever recoil: sharp anatomical spasm & jolt on limb detachment
        u = (f - 54) / 5.0
        sp = math.sin(u * math.pi)
        jolt = math.sin(u * 3.0 * math.pi) * 0.35
        pose["root_z"] = -0.14 * sp
        pose["root_x"] = -0.16 * sp
        pose["torso_rot"] = (18.0 * sp + 8.0 * jolt, 14.0 * sp, -28.0 * sp)
        pose["head_rot"] = (-18.0 * sp, 18.0 * sp, 22.0 * sp)
        pose["wep_rot"] = (24.0 * sp, 30.0 * sp, -20.0 * sp)
        pose["off_rot"] = (-24.0 * sp, 26.0 * sp, 24.0 * sp)
        pose["leg_l_pitch"] = -16.0 * sp
        pose["leg_r_pitch"] = -14.0 * sp
        return pose

    # 60..63: Corpse collapse (progresses from crashing fall at 60 to settled flat corpse at 62-63)
    ct = _smoothstep((f - 59) / 3.0)
    pose["corpse_t"] = ct
    return pose


def save_tga_exact(path: Path, rgba_u8: np.ndarray) -> str:
    """Write uncompressed 32-bit top-left TGA at exact `path` and return 'skins/<name>.tga'."""
    arr = np.asarray(rgba_u8, dtype=np.uint8)
    h, w, _ = arr.shape
    bgra = arr[..., [2, 1, 0, 3]]
    header = struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, w, h, 32, 0x28)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(header + bgra.tobytes())
    return f"skins/{path.name}"


def build_one_boss(spec: dict[str, Any]) -> dict[str, Any]:
    boss_id = spec["id"]
    floor_idx = int(spec["floor"])
    target_h = float(spec["target_height_m"])

    tmp_glb = TMP_DIR / f"{boss_id}.glb"
    preview_png = PREVIEWS_DIR / f"{boss_id}.png"
    forma_report = run_forma(boss_id, spec["forma_script"], tmp_glb, preview_png)
    raw_parts = load_forma_glb_parts(tmp_glb)
    tmp_glb.unlink(missing_ok=True)

    # Normalize scale to exact target_height_m and ground strictly at z_min = 0.0000 m
    all_pts = np.concatenate([p[1] for p in raw_parts], axis=0)
    z_lo = float(all_pts[:, 2].min())
    z_hi = float(all_pts[:, 2].max())
    raw_h = max(z_hi - z_lo, 1e-4)
    scale = target_h / raw_h

    # Bucket unrolled sub-parts into the 6 canonical surfaces
    surf_buckets: dict[str, list[tuple[str, np.ndarray, np.ndarray]]] = {s: [] for s in SURFACE_NAMES}
    for node_name, verts, tris in raw_parts:
        surf, side, zone = _parse_part_name(node_name)
        v_norm = verts.copy()
        v_norm[:, 2] -= z_lo
        v_norm *= scale
        # Also re-center X/Y lightly? Keep authored forward offset, only ground Z=0!
        pos_u, uv_u = _box_project_unroll(v_norm, tris, zone)
        surf_buckets[surf].append((side, pos_u, uv_u))

    for sname in SURFACE_NAMES:
        if not surf_buckets[sname]:
            raise RuntimeError(f"{boss_id}: missing required surface '{sname}'")

    # Assemble rest-frame concatenated buffers + per-vertex side mask for legs_lower
    rest_pos: dict[str, np.ndarray] = {}
    rest_uv: dict[str, np.ndarray] = {}
    rest_tris: dict[str, np.ndarray] = {}
    legs_side_mask: np.ndarray | None = None

    total_tris = 0
    per_surface_tris: dict[str, int] = {}
    for sname in SURFACE_NAMES:
        pos_cat = np.concatenate([b[1] for b in surf_buckets[sname]], axis=0)
        uv_cat = np.concatenate([b[2] for b in surf_buckets[sname]], axis=0)
        n_verts = len(pos_cat)
        n_tris = n_verts // 3
        if n_tris > MAX_TRIS_PER_SURFACE or n_verts > MAX_VERTS_PER_SURFACE:
            raise RuntimeError(
                f"{boss_id}/{sname} exceeds single-surface MD3 cap: tris={n_tris} (max {MAX_TRIS_PER_SURFACE}), verts={n_verts} (max {MAX_VERTS_PER_SURFACE})"
            )
        rest_pos[sname] = pos_cat
        rest_uv[sname] = uv_cat
        rest_tris[sname] = np.arange(n_verts, dtype=np.int32).reshape(n_tris, 3)
        per_surface_tris[sname] = n_tris
        total_tris += n_tris
        if sname == "legs_lower":
            masks = [np.full(len(b[1]), 1 if b[0] == "L" else -1, dtype=np.int8) for b in surf_buckets[sname]]
            legs_side_mask = np.concatenate(masks, axis=0)

    if total_tris > MAX_BOSS_TRIS:
        raise RuntimeError(f"{boss_id}: total triangles {total_tris} > {MAX_BOSS_TRIS}")

    # Compute exact anatomical joint pivots from rest-frame surface bounds (MD3 +X fwd, +Y left, +Z up)
    t_pts = rest_pos["torso_base"]
    c_pts = rest_pos["core_seal"]
    w_pts = rest_pos["weapon_arm"]
    o_pts = rest_pos["offhand_arm"]
    h_pts = rest_pos["head_crown"]
    l_pts = rest_pos["legs_lower"]

    pelvis_z = float(t_pts[:, 2].min())
    torso_center = 0.5 * (t_pts.min(axis=0) + t_pts.max(axis=0))
    pelvis_pivot = np.array([0.0, 0.0, pelvis_z], dtype=np.float64)
    neck_pivot = np.array([0.0, 0.0, float(h_pts[:, 2].min())], dtype=np.float64)
    shoulder_z = float(t_pts[:, 2].min() + 0.72 * (t_pts[:, 2].max() - t_pts[:, 2].min()))
    shoulder_r = np.array([0.0, float(t_pts[:, 1].min()) * 0.85, shoulder_z], dtype=np.float64)
    shoulder_l = np.array([0.0, float(t_pts[:, 1].max()) * 0.85, shoulder_z], dtype=np.float64)
    hip_z = float(l_pts[:, 2].max()) * 0.96
    hip_l = np.array([0.0, float(l_pts[:, 1].max()) * 0.55, hip_z], dtype=np.float64)
    hip_r = np.array([0.0, float(l_pts[:, 1].min()) * 0.55, hip_z], dtype=np.float64)

    core_rest_center = 0.5 * (c_pts.min(axis=0) + c_pts.max(axis=0))
    head_rest_tag = np.array([float(h_pts[:, 0].mean()), float(h_pts[:, 1].mean()), float(h_pts[:, 2].mean())], dtype=np.float64)
    # Weapon & offhand tag origins at distal/mid business end for gib bursts & combat sockets
    wep_rest_tag = np.array(
        [float(w_pts[:, 0].max()) * 0.65, float(w_pts[:, 1].mean()), float(w_pts[:, 2].mean())],
        dtype=np.float64,
    )
    off_rest_tag = np.array(
        [float(o_pts[:, 0].max()) * 0.65, float(o_pts[:, 1].mean()), float(o_pts[:, 2].mean())],
        dtype=np.float64,
    )
    legs_rest_tag = np.array([0.0, 0.0, float(l_pts[:, 2].mean())], dtype=np.float64)

    # Generate 64 animated frames for all 6 surfaces + all 8 tags
    surf_frames: dict[str, list[tuple[np.ndarray, np.ndarray]]] = {s: [] for s in SURFACE_NAMES}
    tag_frames: dict[str, list[tuple[np.ndarray, np.ndarray]]] = {t: [] for t in TAG_NAMES}
    eye3 = np.eye(3, dtype=np.float64)

    for f in range(NUM_FRAMES):
        p = _eval_boss_pose(f, floor_idx)
        ct = float(p["corpse_t"])

        if ct > 0.0:
            # Dramatic forward boss collapse flat onto arena floor (limbs splay horizontally, never prop body up!)
            fall_r = _rot_xyz(4.0 * ct, 88.0 * ct, 10.0 * ct)
            fall_pivot = np.array([0.0, 0.0, 0.35], dtype=np.float64)
            fall_trans = np.array([0.28 * ct, 0.0, -0.20 * ct], dtype=np.float64)

            r_torso, t_torso = fall_r, fall_pivot + fall_trans - fall_r @ fall_pivot
            r_core, t_core = r_torso, t_torso
            r_head, t_head = _compose_transform(fall_r, fall_pivot, fall_trans, _rot_xyz(8.0 * ct, -18.0 * ct, -14.0 * ct), neck_pivot, np.zeros(3))
            r_wep, t_wep = _compose_transform(fall_r, fall_pivot, fall_trans, _rot_xyz(-24.0 * ct, -72.0 * ct, -42.0 * ct), shoulder_r, np.zeros(3))
            r_off, t_off = _compose_transform(fall_r, fall_pivot, fall_trans, _rot_xyz(24.0 * ct, -72.0 * ct, 42.0 * ct), shoulder_l, np.zeros(3))
            r_leg_l, t_leg_l = _compose_transform(fall_r, fall_pivot, fall_trans, _rot_xyz(0.0, -10.0 * ct, 12.0 * ct), hip_l, np.zeros(3))
            r_leg_r, t_leg_r = _compose_transform(fall_r, fall_pivot, fall_trans, _rot_xyz(0.0, -8.0 * ct, -12.0 * ct), hip_r, np.zeros(3))
        else:
            t_rot = _rot_xyz(*p["torso_rot"])
            t_shift = np.array([p["root_x"], 0.0, p["root_z"]], dtype=np.float64)
            r_torso = t_rot
            t_torso = pelvis_pivot + t_shift - t_rot @ pelvis_pivot

            r_core = r_torso
            t_core = t_torso

            r_head, t_head = _compose_transform(t_rot, pelvis_pivot, t_shift, _rot_xyz(*p["head_rot"]), neck_pivot, np.zeros(3))
            r_wep, t_wep = _compose_transform(t_rot, pelvis_pivot, t_shift, _rot_xyz(*p["wep_rot"]), shoulder_r, np.zeros(3))
            r_off, t_off = _compose_transform(t_rot, pelvis_pivot, t_shift, _rot_xyz(*p["off_rot"]), shoulder_l, np.zeros(3))

            rl_rot = _rot_xyz(0.0, p["leg_l_pitch"], 0.0)
            rr_rot = _rot_xyz(0.0, p["leg_r_pitch"], 0.0)
            leg_shift = np.array([p["root_x"] * 0.5, 0.0, 0.0], dtype=np.float64)
            r_leg_l, t_leg_l = rl_rot, hip_l + leg_shift - rl_rot @ hip_l
            r_leg_r, t_leg_r = rr_rot, hip_r + leg_shift - rr_rot @ hip_r

        # Evaluate posed vertices per surface
        posed: dict[str, np.ndarray] = {}
        posed["torso_base"] = rest_pos["torso_base"] @ r_torso.T + t_torso

        # Core seal with optional pulse/push during phase_enrage
        c_local = (rest_pos["core_seal"] - core_rest_center) * float(p["core_scale"]) + core_rest_center
        c_local = c_local + np.array([float(p["core_push_x"]), 0.0, 0.0])
        posed["core_seal"] = c_local @ r_core.T + t_core

        posed["weapon_arm"] = rest_pos["weapon_arm"] @ r_wep.T + t_wep
        posed["offhand_arm"] = rest_pos["offhand_arm"] @ r_off.T + t_off
        posed["head_crown"] = rest_pos["head_crown"] @ r_head.T + t_head

        assert legs_side_mask is not None
        l_posed = np.empty_like(rest_pos["legs_lower"])
        l_mask = legs_side_mask > 0
        r_mask = ~l_mask
        l_posed[l_mask] = rest_pos["legs_lower"][l_mask] @ r_leg_l.T + t_leg_l
        l_posed[r_mask] = rest_pos["legs_lower"][r_mask] @ r_leg_r.T + t_leg_r
        posed["legs_lower"] = l_posed

        # Keep every frame solidly grounded on/above z=0 (exact z_min=0 on rest & corpse)
        frame_z_min = min(float(arr[:, 2].min()) for arr in posed.values())
        z_lift = 0.0
        if f == 0 or ct > 0.0 or frame_z_min < 0.0:
            z_lift = -frame_z_min
            for sname in SURFACE_NAMES:
                posed[sname][:, 2] += z_lift

        # Settle collapsed corpse low & flat on the arena floor so open descent gate behind is clearly visible
        z_flatten = 1.0 - 0.34 * ct if ct > 0.0 else 1.0
        if z_flatten < 1.0:
            for sname in SURFACE_NAMES:
                posed[sname][:, 2] *= z_flatten

        for sname in SURFACE_NAMES:
            pts = posed[sname]
            nrm = _compute_flat_normals(pts)
            surf_frames[sname].append((pts.astype(np.float32), nrm))

        # Per-frame tags (exact hierarchical transforms + z_lift + corpse settle)
        lift_v = np.array([0.0, 0.0, z_lift], dtype=np.float64)
        def _tag_pos(v: np.ndarray) -> np.ndarray:
            out = v + lift_v
            if z_flatten < 1.0:
                out = out.copy()
                out[2] *= z_flatten
            return out

        c_tag_pos = _tag_pos((core_rest_center + np.array([float(p["core_push_x"]), 0.0, 0.0])) @ r_core.T + t_core)
        tag_frames["tag_origin"].append((np.zeros(3, dtype=np.float64), eye3))
        tag_frames["tag_center"].append((_tag_pos(torso_center @ r_torso.T + t_torso), r_torso))
        tag_frames["tag_head"].append((_tag_pos(head_rest_tag @ r_head.T + t_head), r_head))
        tag_frames["tag_weapon"].append((_tag_pos(wep_rest_tag @ r_wep.T + t_wep), r_wep))
        tag_frames["tag_offhand"].append((_tag_pos(off_rest_tag @ r_off.T + t_off), r_off))
        tag_frames["tag_core"].append((c_tag_pos, r_core))
        tag_frames["tag_weakpoint"].append((c_tag_pos, r_core))
        tag_frames["tag_legs"].append((_tag_pos(legs_rest_tag @ r_leg_l.T + t_leg_l), r_leg_l))

    # Paint uncompressed 256x256 RGB555 Bayer TGA skin
    fin_p, fin_s, fin_b, fin_a = spec["finishes"]
    seed = int(hashlib.sha256(boss_id.encode("utf-8")).hexdigest()[:8], 16)
    atlas_rgba = author_psx_atlas(
        primary_finish=fin_p,
        secondary_finish=fin_s,
        bone_finish=fin_b,
        accent_finish=fin_a,
        palette_override=spec["palette"],
        seed=seed,
        size=256,
    )
    skin_path = SKINS_DIR / f"{boss_id}.tga"
    shader_rel = save_tga_exact(skin_path, atlas_rgba)

    # Write 6-surface, 64-frame MD3 with auto_split=False
    md3_surfaces = [
        (sname, shader_rel, rest_uv[sname], rest_tris[sname], surf_frames[sname])
        for sname in SURFACE_NAMES
    ]
    md3_tags = [(tname, tag_frames[tname]) for tname in TAG_NAMES]
    md3_path = MODELS_DIR / f"{boss_id}.md3"
    write_info = write_md3(
        md3_path,
        surfaces=md3_surfaces,
        tags=md3_tags,
        num_frames=NUM_FRAMES,
        frame_names=FRAME_NAMES,
        auto_split=False,
    )

    # Full 64-frame read-back validation
    validation = validate_boss_md3(md3_path, OUT_DIR, expected_shader=shader_rel)
    md3_sha = hashlib.sha256(md3_path.read_bytes()).hexdigest()

    entry = {
        "id": boss_id,
        "name": spec["name"],
        "floor": floor_idx,
        "floor_label": spec["floor_label"],
        "district": spec["district"],
        "style": "saturn_psx_angular_boss",
        "build_path": "forma_polyhedral_cage",
        "floating": False,
        "target_height_m": target_h,
        "model": f"models/{boss_id}.md3",
        "skin": shader_rel,
        "skins": [shader_rel],
        "tex_size": 256,
        "frames": NUM_FRAMES,
        "fps": FPS,
        "attack_peak_frame": ATTACK_PEAK_FRAME,
        "clips": CLIPS,
        "surfaces": len(SURFACE_NAMES),
        "surface_names": list(SURFACE_NAMES),
        "surface_triangles": per_surface_tris,
        "tags": list(TAG_NAMES),
        "triangles": write_info["triangles"],
        "vertices": write_info["vertices"],
        "bounds_rest_m": write_info["bounds_rest_m"],
        "bounds_all_m": write_info["bounds_all_m"],
        "byte_size": write_info["byte_size"],
        "forma_preview": f"forma_previews/{boss_id}.png",
        "forma_parts_watertight": len(forma_report.get("parts", {})),
        "weak_point": spec["weak_point"],
        "tell_pose": spec["tell_pose"],
        "strike_pose": spec["strike_pose"],
        "combat_behavior": spec["combat_behavior"],
        "silhouette_notes": spec["silhouette_notes"],
        "validation": validation,
        "md3_sha256": md3_sha,
    }
    print(
        f"[OK] {boss_id} ({spec['name']}): "
        f"{entry['triangles']} tris, {entry['vertices']} verts, "
        f"h={validation['height_m']:.3f}m (z_min={validation['z_min_m']:.4f}m), "
        f"size={write_info['bounds_rest_m']['size']}, "
        f"per_surf={per_surface_tris}"
    )
    return entry


def validate_boss_md3(md3_path: Path, base_dir: Path, expected_shader: str) -> dict[str, Any]:
    """Strict 64-frame validator for multi-surface boss MD3s."""
    doc0 = read_md3(md3_path, frame=0)
    if doc0["num_frames"] != NUM_FRAMES:
        raise ValueError(f"{md3_path}: expected {NUM_FRAMES} frames, got {doc0['num_frames']}")
    surf_names = [s["name"] for s in doc0["surfaces"]]
    if tuple(surf_names) != SURFACE_NAMES:
        raise ValueError(f"{md3_path}: surface names {surf_names} != {list(SURFACE_NAMES)}")
    missing_tags = [t for t in TAG_NAMES if t not in doc0["tags"]]
    if missing_tags:
        raise ValueError(f"{md3_path}: missing tags {missing_tags}")

    total_tris = 0
    total_verts = 0
    z_min = float("inf")
    z_max = float("-inf")
    for s in doc0["surfaces"]:
        if s["shader"] != expected_shader:
            raise ValueError(f"{md3_path}/{s['name']}: shader '{s['shader']}' != '{expected_shader}'")
        if not (base_dir / s["shader"]).is_file():
            raise ValueError(f"{md3_path}: missing TGA skin {s['shader']}")
        nt = len(s["tris"])
        nv = len(s["points_m"])
        if nt > MAX_TRIS_PER_SURFACE or nv > MAX_VERTS_PER_SURFACE:
            raise ValueError(f"{md3_path}/{s['name']}: chunk overflow tris={nt}, verts={nv}")
        total_tris += nt
        total_verts += nv
        z_min = min(z_min, float(s["points_m"][:, 2].min()))
        z_max = max(z_max, float(s["points_m"][:, 2].max()))

    if total_tris > MAX_BOSS_TRIS:
        raise ValueError(f"{md3_path}: total tris {total_tris} > {MAX_BOSS_TRIS}")
    if abs(z_min) > 0.005:
        raise ValueError(f"{md3_path}: rest frame not floor-grounded (z_min={z_min:.4f}m)")

    # Validate every frame 0..63 for finite positions, valid unit normals, finite tags
    for f in range(NUM_FRAMES):
        doc = read_md3(md3_path, frame=f)
        for s in doc["surfaces"]:
            pts = s["points_m"]
            nrm = s["normals"]
            if not np.isfinite(pts).all() or not np.isfinite(nrm).all():
                raise ValueError(f"{md3_path}: NaN/Inf at frame {f} surface {s['name']}")
            nlens = np.linalg.norm(nrm, axis=1)
            if float(nlens.min()) < 0.90 or float(nlens.max()) > 1.10:
                raise ValueError(f"{md3_path}: bad normal length at frame {f} surface {s['name']}")
        for tname, (orig, ax) in doc["tags"].items():
            if not np.isfinite(orig).all() or not np.isfinite(ax).all():
                raise ValueError(f"{md3_path}: NaN/Inf in tag {tname} at frame {f}")

    return {
        "valid": True,
        "frames": doc0["num_frames"],
        "surfaces": doc0["num_surfaces"],
        "surface_names": surf_names,
        "triangles": total_tris,
        "vertices": total_verts,
        "height_m": round(z_max - z_min, 4),
        "z_min_m": round(z_min, 4),
        "z_max_m": round(z_max, 4),
        "tags": sorted(doc0["tags"].keys()),
        "all_64_frames_verified": True,
    }


def main() -> int:
    MODELS_DIR.mkdir(parents=True, exist_ok=True)
    SKINS_DIR.mkdir(parents=True, exist_ok=True)
    PREVIEWS_DIR.mkdir(parents=True, exist_ok=True)
    TMP_DIR.mkdir(parents=True, exist_ok=True)

    entries = [build_one_boss(spec) for spec in BOSS_SPECS]
    meta = {
        "title": "Vesper Ossuary — Floors 1-4 Saturn/PSX Angular Bosses (MD3 v15)",
        "style": "saturn_psx_angular_boss",
        "frames": NUM_FRAMES,
        "fps": FPS,
        "clips": CLIPS,
        "surface_names": list(SURFACE_NAMES),
        "tags": list(TAG_NAMES),
        "count": len(entries),
        "bosses": entries,
    }
    meta_path = OUT_DIR / "meta_1_4.json"
    meta_path.write_text(json.dumps(meta, indent=2) + "\n", encoding="utf-8")
    print(f"[OK] Wrote {meta_path} ({len(entries)} bosses)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
