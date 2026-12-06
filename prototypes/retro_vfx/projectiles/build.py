"""Procedural Saturn/Dreamcast/PSX ranged danmaku projectiles, 5 ammo silhouettes,
and emitter wind-up tell builder for Vesper Ossuary.

Run with:
    blender --background --factory-startup --python-exit-code 1 --python prototypes/retro_vfx/projectiles/build.py
"""
import json
import math
import struct
import sys
from math import cos, sin, pi, tau
from pathlib import Path
import bmesh

HERE = Path(__file__).resolve().parent
RETRO_DIR = HERE.parent.parent / "night_study_prototypes"
for p in (str(HERE), str(RETRO_DIR)):
    if p not in sys.path:
        sys.path.insert(0, p)

import retro_kit as rk

GLB_DIR = HERE / "glb"
RENDER_DIR = HERE / "renders"
MAX_TRIS = 1500


def _fx_mats():
    """Crisp 128x128 NEAREST retro materials matching combat_fx.hpp (amber / ice / white) + ammo tints."""
    return {
        "ice":      rk.get_material("sickly_glow", tint=(0.74, 0.94, 0.98), seed=301, res=128, emissive_strength=1.55),
        "ice_rim":  rk.get_material("tarnished_silver", tint=(0.76, 0.84, 0.86), seed=302, res=128),
        "amber":    rk.get_material("sickly_glow", tint=(1.00, 0.68, 0.28), seed=303, res=128, emissive_strength=1.50),
        "amber_dk": rk.get_material("aged_brass", tint=(0.76, 0.54, 0.28), seed=304, res=128),
        "white":    rk.get_material("sickly_glow", tint=(0.95, 0.91, 0.80), seed=305, res=128, emissive_strength=1.40),
        "rune":     rk.get_material("sickly_glow", tint=(0.56, 0.96, 0.86), seed=306, res=128, emissive_strength=1.60),
        "brass":    rk.get_material("aged_brass", seed=307, res=128),
        "iron":     rk.get_material("rusted_iron", seed=308, res=128),
        "silver":   rk.get_material("tarnished_silver", seed=309, res=128),
        "copper":   rk.get_material("oxidized_copper", seed=310, res=128),
        "bile":     rk.get_material("sickly_glow", tint=(0.52, 0.94, 0.42), seed=311, res=128, emissive_strength=1.45),
        "cinder":   rk.get_material("sickly_glow", tint=(1.00, 0.42, 0.16), seed=312, res=128, emissive_strength=1.65),
        "aether":   rk.get_material("sickly_glow", tint=(0.48, 0.88, 1.00), seed=313, res=128, emissive_strength=1.65),
    }


def _sanitize(obj):
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bmesh.ops.dissolve_degenerate(bm, dist=1e-4, edges=bm.edges)
    bad = [f for f in bm.faces if f.calc_area() < 1e-8]
    if bad:
        bmesh.ops.delete(bm, geom=bad, context="FACES")
    bm.to_mesh(obj.data)
    bm.free()
    for p in obj.data.polygons:
        p.use_smooth = False
    obj.data.update()


# ---------------------------------------------------------------------------
# PROJECTILE & TELL BUILDERS (all oriented facing -Y in Blender -> +Z in glTF)
# ---------------------------------------------------------------------------

def build_proj_catch_diamond():
    """Hollow spinning ice-white/cyan diamond cage with open sightline + dithered wake strip."""
    m = _fx_mats()
    s = 0.16
    parts = []
    # 4 crisp angular outer diamond frame bars (hollow open center!)
    corners = [(0, 0, s), (s, 0, 0), (0, 0, -s), (-s, 0, 0)]
    for i in range(4):
        a, b = corners[i], corners[(i + 1) % 4]
        parts.append(rk.tapered_limb(f"cd_bar_{i}", [a, b], [0.014, 0.014], sides=4, mat=m["ice"]))
        # Corner iron/silver aperture brackets keeping silhouette sharp
        parts.append(rk.chiseled_prism(f"cd_cap_{i}", size=(0.032, 0.026, 0.032),
                                       loc=a, rot=(0, pi / 4, 0), sides=4, chamfer=0.004, mat=m["ice_rim"]))
    # Thin inner faceted bevel ring (still leaves wide hollow center open!)
    s2 = s * 0.78
    in_c = [(0, -0.012, s2), (s2, -0.012, 0), (0, -0.012, -s2), (-s2, -0.012, 0)]
    for i in range(4):
        parts.append(rk.tapered_limb(f"cd_in_{i}", [in_c[i], in_c[(i + 1) % 4]], [0.006, 0.006], sides=4, mat=m["white"]))
    # Trailing angular wake chevrons behind along +Y (glTF -Z)
    for idx, (dy, w) in enumerate([(0.16, 0.075), (0.28, 0.048)]):
        parts.append(rk.tapered_limb(f"cd_wake_{idx}", [(-w, dy, 0), (0, dy - 0.03, 0), (w, dy, 0)],
                                     [0.004, 0.008, 0.004], sides=4, mat=m["ice"]))
    return rk.join_objects(parts, "proj_catch_diamond", ground_to_z0=False, apply_ao=True)


def build_proj_hazard_cross():
    """Angular amber crossed razor-fins + lower inverted chevron + glowing ember tail."""
    m = _fx_mats()
    s = 0.16
    parts = []
    # Crossed razor X-fins matching combat_fx.hpp lines 55-56
    for sign in (-1.0, 1.0):
        a = (sign * s * 0.70, 0.0, -s * 0.70)
        b = (-sign * s * 0.70, 0.0, s * 0.70)
        parts.append(rk.tapered_limb(f"hc_x_{sign}", [a, (0, -0.018, 0), b],
                                     [0.006, 0.016, 0.006], sides=4, mat=m["amber"]))
    # Central dark-brass bolt core
    parts.append(rk.chiseled_prism("hc_core", size=(0.042, 0.048, 0.042),
                                   loc=(0, 0, 0), rot=(0, pi / 4, 0), sides=4, chamfer=0.005, mat=m["amber_dk"]))
    # Lower inverted chevron (clear hazard warning under-bracket)
    parts.append(rk.tapered_limb("hc_v1", [(-s * 0.78, 0.0, 0.0), (0.0, -0.012, -s * 0.85)], [0.008, 0.014], sides=4, mat=m["amber"]))
    parts.append(rk.tapered_limb("hc_v2", [(0.0, -0.012, -s * 0.85), (s * 0.78, 0.0, 0.0)], [0.014, 0.008], sides=4, mat=m["amber"]))
    # Ember tail wake spikes along +Y
    parts.append(rk.tapered_limb("hc_tail", [(0, 0.02, 0), (0, 0.18, 0), (0, 0.34, 0)],
                                 [0.016, 0.010, 0.002], sides=4, mat=m["cinder"]))
    for dy, w in [(0.14, 0.065), (0.24, 0.042)]:
        parts.append(rk.tapered_limb(f"hc_w_{dy}", [(-w, dy, 0), (w, dy, 0)], [0.005, 0.005], sides=4, mat=m["amber"]))
    return rk.join_objects(parts, "proj_hazard_cross", ground_to_z0=False, apply_ao=True)


def build_proj_return_chevron():
    """Double forward riposte chevrons with high-velocity faceted wake."""
    m = _fx_mats()
    s = 0.16
    parts = []
    # Twin forward-swept chevrons matching combat_fx.hpp lines 48-49 (nose toward -Y -> glTF +Z)
    for idx, dy in enumerate([-0.045, 0.055]):
        mat_c = m["white"] if idx == 0 else m["ice"]
        for sx in (-1.0, 1.0):
            p_wing = (sx * s * 0.78, dy + 0.06, -s * 0.38)
            p_nose = (0.0, dy - 0.06, s * 0.42)
            parts.append(rk.tapered_limb(f"rc_c_{idx}_{sx}", [p_wing, p_nose], [0.008, 0.016], sides=4, mat=mat_c))
        # Cross-brace fin
        parts.append(rk.tapered_limb(f"rc_b_{idx}", [(-s * 0.50, dy + 0.03, -s * 0.15), (s * 0.50, dy + 0.03, -s * 0.15)],
                                     [0.006, 0.006], sides=4, mat=m["ice_rim"]))
    # High-velocity faceted spear-wake along +Y
    parts.append(rk.beveled_blade("rc_wake", length=0.32, width=0.055, thickness=0.016,
                                  loc=(0, 0.02, 0.04), rot=(-pi / 2, 0, pi / 2), segments=4, mat=m["ice"]))
    return rk.join_objects(parts, "proj_return_chevron", ground_to_z0=False, apply_ao=True)


def build_proj_shot_bolt():
    """Player firearm dart (extension=1.45) — diamond arrowhead, cross-stabilizer, tracer shaft."""
    m = _fx_mats()
    parts = [
        rk.beveled_blade("sb_head", length=0.22, width=0.068, thickness=0.022,
                         loc=(0, -0.02, 0), rot=(pi / 2, 0, 0), segments=4, mat=m["white"]),
        rk.tapered_limb("sb_shaft", [(0, -0.02, 0), (0, 0.24, 0)], [0.012, 0.004], sides=5, mat=m["amber"]),
        rk.tapered_limb("sb_vfin", [(0, 0.02, -0.065), (0, 0.02, 0.065)], [0.006, 0.006], sides=4, mat=m["amber_dk"]),
        rk.chiseled_prism("sb_collar", size=(0.036, 0.024, 0.036), loc=(0, 0.01, 0), sides=6, chamfer=0.004, mat=m["brass"]),
    ]
    return rk.join_objects(parts, "proj_shot_bolt", ground_to_z0=False, apply_ao=True)


def build_proj_rune_lance():
    """Extended eldritch rune spearhead (extension=2.5) with twin sigil-barbs & wake rings."""
    m = _fx_mats()
    parts = [
        rk.beveled_blade("rl_tip", length=0.34, width=0.072, thickness=0.020,
                         loc=(0, -0.04, 0), rot=(pi / 2, 0, 0), segments=5, mat=m["rune"]),
        rk.tapered_limb("rl_shaft", [(0, -0.04, 0), (0, 0.48, 0)], [0.014, 0.003], sides=5, mat=m["ice"]),
    ]
    # Twin angled sigil-barbs + vertical arcane vane
    for sx in (-1.0, 1.0):
        parts.append(rk.tapered_limb(f"rl_barb_{sx}", [(0, -0.10, 0), (sx * 0.095, 0.08, 0), (sx * 0.045, 0.16, 0)],
                                     [0.010, 0.008, 0.003], sides=4, mat=m["white"]))
    parts.append(rk.tapered_limb("rl_vane", [(0, 0.04, -0.095), (0, -0.06, 0), (0, 0.04, 0.095)],
                                 [0.005, 0.010, 0.005], sides=4, mat=m["rune"]))
    # Two hollow hexagonal wake rings along trailing shaft
    for idx, (dy, r) in enumerate([(0.16, 0.062), (0.30, 0.044)]):
        rpts = [(r * cos(tau * k / 6.0), dy, r * sin(tau * k / 6.0)) for k in range(7)]
        parts.append(rk.tapered_limb(f"rl_ring_{idx}", rpts, [0.005] * 7, sides=4, mat=m["ice"]))
    return rk.join_objects(parts, "proj_rune_lance", ground_to_z0=False, apply_ao=True)


# ---------------------------------------------------------------------------
# 5 DISTINCT AMMO SILHOUETTES (standing upright along +Z, ~0.08m tall)
# ---------------------------------------------------------------------------

def build_ammo_ball():
    """Ball round — faceted octahedral silver-lead ball seated in a flanged brass cup-casing."""
    m = _fx_mats()
    parts = [
        rk.faceted_vessel("ab_case", [(0.0, 0.018), (0.006, 0.018), (0.008, 0.015), (0.042, 0.015)],
                          sides=7, mat=m["brass"]),
        rk.faceted_vessel("ab_ball", [(0.040, 0.012), (0.052, 0.018), (0.064, 0.014), (0.072, 0.004)],
                          sides=7, mat=m["silver"]),
    ]
    return rk.join_objects(parts, "ammo_ball", ground_to_z0=True, apply_ao=True)


def build_ammo_heavy():
    """Heavy round — thick flat-nosed chiseled iron slug with driving-band grooves."""
    m = _fx_mats()
    parts = [
        rk.faceted_vessel("ah_case", [(0.0, 0.022), (0.008, 0.022), (0.010, 0.019), (0.046, 0.019)],
                          sides=6, mat=m["brass"]),
        rk.faceted_vessel("ah_slug", [(0.046, 0.018), (0.054, 0.020), (0.060, 0.016), (0.068, 0.020), (0.084, 0.015)],
                          sides=6, mat=m["iron"]),
        rk.chiseled_prism("ah_cap", size=(0.030, 0.030, 0.012), loc=(0, 0, 0.088), sides=6, chamfer=0.003, mat=m["silver"]),
    ]
    return rk.join_objects(parts, "ammo_heavy", ground_to_z0=True, apply_ao=True)


def build_ammo_cinder():
    """Cinder round — vented incendiary brass cage around glowing ember core + finned arrowhead."""
    m = _fx_mats()
    parts = [
        rk.faceted_vessel("ac_case", [(0.0, 0.018), (0.006, 0.018), (0.008, 0.015), (0.034, 0.015)],
                          sides=6, mat=m["iron"]),
        rk.faceted_vessel("ac_core", [(0.034, 0.011), (0.052, 0.014), (0.072, 0.009)], sides=6, mat=m["cinder"]),
        rk.beveled_blade("ac_tip", length=0.032, width=0.024, thickness=0.016, loc=(0, 0, 0.068), segments=3, mat=m["amber"]),
    ]
    for k in range(4):
        a = tau * k / 4.0
        parts.append(rk.tapered_limb(f"ac_fin_{k}", [(0.015*cos(a), 0.015*sin(a), 0.034), (0.018*cos(a), 0.018*sin(a), 0.066)],
                                     [0.0035, 0.003], sides=4, mat=m["brass"]))
    return rk.join_objects(parts, "ammo_cinder", ground_to_z0=True, apply_ao=True)


def build_ammo_bile():
    """Bile round — barbed copper-and-glass syringe ampoule filled with sickly-green corrosive bile."""
    m = _fx_mats()
    parts = [
        rk.faceted_vessel("abi_base", [(0.0, 0.018), (0.010, 0.016), (0.026, 0.016)], sides=6, mat=m["copper"]),
        rk.faceted_vessel("abi_vial", [(0.026, 0.014), (0.044, 0.017), (0.062, 0.012)], sides=6, mat=m["bile"]),
        rk.tapered_limb("abi_needle", [(0, 0, 0.062), (0, 0, 0.096)], [0.007, 0.0015], sides=4, mat=m["silver"]),
    ]
    for k in range(3):
        a = tau * k / 3.0
        parts.append(rk.tapered_limb(f"abi_barb_{k}", [(0.010*cos(a), 0.010*sin(a), 0.072), (0.020*cos(a), 0.020*sin(a), 0.056)],
                                     [0.0035, 0.002], sides=4, mat=m["copper"]))
    return rk.join_objects(parts, "ammo_bile", ground_to_z0=True, apply_ao=True)


def build_ammo_aether():
    """Aether round — elongated crystalline hexagonal spire bound in brass filigree rings."""
    m = _fx_mats()
    parts = [
        rk.faceted_vessel("aa_base", [(0.0, 0.018), (0.008, 0.016), (0.030, 0.015)], sides=6, mat=m["brass"]),
        rk.faceted_vessel("aa_spire", [(0.030, 0.015), (0.058, 0.014), (0.088, 0.007), (0.102, 0.002)],
                          sides=6, mat=m["aether"]),
        rk.chiseled_prism("aa_ring1", size=(0.036, 0.036, 0.007), loc=(0, 0, 0.038), sides=6, chamfer=0.002, mat=m["brass"]),
        rk.chiseled_prism("aa_ring2", size=(0.032, 0.032, 0.007), loc=(0, 0, 0.062), sides=6, chamfer=0.002, mat=m["silver"]),
    ]
    return rk.join_objects(parts, "ammo_aether", ground_to_z0=True, apply_ao=True)


# ---------------------------------------------------------------------------
# EMITTER WIND-UP TELL RING (2-beat enemy charge aperture, facing -Y -> glTF +Z)
# ---------------------------------------------------------------------------

def build_emitter_tell_ring():
    """Angular 2-beat enemy emitter charge aperture with octagonal shutters & lane warning arrow."""
    m = _fx_mats()
    parts = []
    r_out = 0.24
    # Outer octagonal brass/iron aperture ring
    rpts = [(r_out * cos(tau * k / 8.0), 0.0, r_out * sin(tau * k / 8.0)) for k in range(9)]
    parts.append(rk.tapered_limb("et_outer", rpts, [0.016] * 9, sides=4, mat=m["amber_dk"]))
    # 8 angled shutter blades pointing inward toward the charge hollow
    for k in range(8):
        a = tau * k / 8.0 + pi / 8.0
        p0 = (r_out * 0.95 * cos(a), 0.0, r_out * 0.95 * sin(a))
        p1 = (r_out * 0.52 * cos(a + 0.18), -0.02, r_out * 0.52 * sin(a + 0.18))
        parts.append(rk.tapered_limb(f"et_sh_{k}", [p0, p1], [0.014, 0.004], sides=4, mat=m["amber"]))
    # Inner glowing hollow charge diamond
    s = 0.105
    dc = [(0, -0.028, s), (s, -0.028, 0), (0, -0.028, -s), (-s, -0.028, 0)]
    for i in range(4):
        parts.append(rk.tapered_limb(f"et_in_{i}", [dc[i], dc[(i + 1) % 4]], [0.008, 0.008], sides=4, mat=m["white"]))
    # Forward lane-warning arrow projecting toward -Y (glTF +Z)
    parts.append(rk.tapered_limb("et_arr1", [(-0.075, -0.08, 0), (0, -0.18, 0)], [0.007, 0.012], sides=4, mat=m["amber"]))
    parts.append(rk.tapered_limb("et_arr2", [( 0.075, -0.08, 0), (0, -0.18, 0)], [0.007, 0.012], sides=4, mat=m["amber"]))
    return rk.join_objects(parts, "emitter_tell_ring", ground_to_z0=False, apply_ao=True)


ASSETS = [
    {"id": "proj_catch_diamond", "name": "Catch Diamond", "kind": "catch", "combat_id": "projectile_catch",
     "builder": build_proj_catch_diamond, "az": 24, "el": 14, "dist": 2.40,
     "description": "Hollow spinning ice-white/cyan diamond cage with open central sightline and dithered wake."},
    {"id": "proj_hazard_cross", "name": "Hazard Cross", "kind": "hazard", "combat_id": "projectile_hazard",
     "builder": build_proj_hazard_cross, "az": 24, "el": 14, "dist": 2.40,
     "description": "Angular amber crossed razor-fins, lower warning chevron, and ember wake leaving adjacent lanes clear."},
    {"id": "proj_return_chevron", "name": "Return Chevron", "kind": "return", "combat_id": "projectile_return",
     "builder": build_proj_return_chevron, "az": 32, "el": 16, "dist": 2.40,
     "description": "Double forward ice-white riposte chevrons with high-velocity faceted wake aimed at exposed weak points."},
    {"id": "proj_shot_bolt", "name": "Shot Bolt", "kind": "shot", "combat_id": "player_shot",
     "builder": build_proj_shot_bolt, "az": 44, "el": 16, "dist": 2.45,
     "description": "Player firearm dart with sharp diamond arrowhead, vertical stabilizer, and brass tracer shaft."},
    {"id": "proj_rune_lance", "name": "Rune Lance", "kind": "rune", "combat_id": "player_cast",
     "builder": build_proj_rune_lance, "az": 48, "el": 16, "dist": 2.65,
     "description": "Extended 2.5x eldritch rune spearhead with twin sigil-barbs and hollow hexagonal wake rings."},
    {"id": "emitter_tell_ring", "name": "Emitter Tell Ring", "kind": "tell", "combat_id": "ranged_tell",
     "builder": build_emitter_tell_ring, "az": 26, "el": 14, "dist": 2.40,
     "description": "Two-beat enemy emitter charge aperture with octagonal amber shutters, hollow diamond core, and lane arrow."},
    {"id": "ammo_ball", "name": "Ammo: Ball", "kind": "ammo", "combat_id": "ammo_ball",
     "builder": build_ammo_ball, "az": 32, "el": 20, "dist": 2.35,
     "description": "Standard faceted octahedral lead-silver ball seated in a flanged brass cup-casing."},
    {"id": "ammo_heavy", "name": "Ammo: Heavy", "kind": "ammo", "combat_id": "ammo_heavy",
     "builder": build_ammo_heavy, "az": 32, "el": 20, "dist": 2.35,
     "description": "Thick flat-nosed chiseled iron slug with deep driving-band grooves for stagger pressure."},
    {"id": "ammo_cinder", "name": "Ammo: Cinder", "kind": "ammo", "combat_id": "ammo_cinder",
     "builder": build_ammo_cinder, "az": 32, "el": 20, "dist": 2.35,
     "description": "Vented incendiary brass cage housing a glowing ember core behind a finned arrowhead."},
    {"id": "ammo_bile", "name": "Ammo: Bile", "kind": "ammo", "combat_id": "ammo_bile",
     "builder": build_ammo_bile, "az": 32, "el": 20, "dist": 2.35,
     "description": "Barbed copper-and-glass syringe ampoule filled with sickly-green corrosive bile."},
    {"id": "ammo_aether", "name": "Ammo: Aether", "kind": "ammo", "combat_id": "ammo_aether",
     "builder": build_ammo_aether, "az": 32, "el": 20, "dist": 2.35,
     "description": "Elongated crystalline hexagonal aether spire bound in brass and tarnished-silver filigree rings."},
]


def _read_indices(acc, bv, bin_data):
    fmt = {5121: "B", 5123: "H", 5125: "I"}[acc["componentType"]]
    start = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
    return struct.unpack_from(f"<{acc['count']}{fmt}", bin_data, start)


def audit_glb(path):
    raw = Path(path).read_bytes()
    magic, version, _ = struct.unpack_from("<4sII", raw, 0)
    assert magic == b"glTF" and version == 2
    json_len, json_type = struct.unpack_from("<I4s", raw, 12)
    assert json_type == b"JSON"
    doc = json.loads(raw[20 : 20 + json_len].decode("utf-8"))
    bin_off = 20 + json_len
    bin_len, bin_type = struct.unpack_from("<I4s", raw, bin_off)
    assert bin_type == b"BIN\x00"
    bin_data = raw[bin_off + 8 : bin_off + 8 + bin_len]

    samplers = doc.get("samplers", [])
    nearest_ok = bool(samplers) and all(s.get("magFilter") == 9728 for s in samplers)
    accessors, bvs = doc.get("accessors", []), doc.get("bufferViews", [])
    tris = nans = degen = 0
    has_color0 = False
    for mesh in doc.get("meshes", []):
        for prim in mesh.get("primitives", []):
            attrs = prim.get("attributes", {})
            if "COLOR_0" in attrs:
                has_color0 = True
            pacc = accessors[attrs["POSITION"]]
            pbv = bvs[pacc["bufferView"]]
            pstart = pbv.get("byteOffset", 0) + pacc.get("byteOffset", 0)
            pstride = pbv.get("byteStride", 12)
            verts = []
            for i in range(pacc["count"]):
                x, y, z = struct.unpack_from("<fff", bin_data, pstart + i * pstride)
                verts.append((x, y, z))
                if not (math.isfinite(x) and math.isfinite(y) and math.isfinite(z)):
                    nans += 1
            indices = _read_indices(accessors[prim["indices"]], bvs[accessors[prim["indices"]]["bufferView"]], bin_data) if "indices" in prim else tuple(range(len(verts)))
            tris += len(indices) // 3
            for i in range(0, len(indices), 3):
                a, b, c = verts[indices[i]], verts[indices[i + 1]], verts[indices[i + 2]]
                ux, uy, uz = b[0]-a[0], b[1]-a[1], b[2]-a[2]
                vx, vy, vz = c[0]-a[0], c[1]-a[1], c[2]-a[2]
                cx, cy, cz = uy*vz-uz*vy, uz*vx-ux*vz, ux*vy-uy*vx
                if cx*cx + cy*cy + cz*cz <= 1e-18:
                    degen += 1
    return {
        "tris": tris, "nans": nans, "degen": degen,
        "images": len(doc.get("images", [])), "textures": len(doc.get("textures", [])),
        "nearest_ok": nearest_ok, "has_color0": has_color0,
    }


def main():
    GLB_DIR.mkdir(parents=True, exist_ok=True)
    RENDER_DIR.mkdir(parents=True, exist_ok=True)
    results = []
    cells = []
    fails = []

    for spec in ASSETS:
        rk.reset_scene()
        obj = spec["builder"]()
        _sanitize(obj)
        glb_path = GLB_DIR / f"{spec['id']}.glb"
        rk.export_glb(obj, glb_path)
        aud = audit_glb(glb_path)
        ok = (0 < aud["tris"] <= MAX_TRIS and aud["nans"] == 0 and aud["degen"] == 0
              and aud["images"] > 0 and aud["textures"] > 0 and aud["nearest_ok"] and aud["has_color0"])
        print(f"[{'OK' if ok else 'FAIL':4s}] {spec['id']:22s} | tris={aud['tris']:4d} | imgs={aud['images']:2d} | nearest={aud['nearest_ok']} | color0={aud['has_color0']} | nan={aud['nans']} deg={aud['degen']}")
        if not ok:
            fails.append((spec["id"], aud))
        im = rk.render_retro_single(obj, azimuth_deg=spec["az"], elev_deg=spec["el"],
                                    dist_mult=spec["dist"], res=(420, 420), dither=True)
        cells.append((spec["name"].upper(), f"{spec['kind'].upper()} | {spec['combat_id']} | {aud['tris']} TRIS", im))
        results.append({
            "id": spec["id"],
            "name": spec["name"],
            "kind": spec["kind"],
            "combat_id": spec["combat_id"],
            "glb": f"glb/{spec['id']}.glb",
            "triangles": aud["tris"],
            "description": spec["description"],
        })

    if fails:
        print("AUDIT FAILURES:", fails)
        sys.exit(2)

    rk.compose_retro_grid(cells, RENDER_DIR / "projectiles_sheet.png",
                          title="VESPER OSSUARY - SATURN / DREAMCAST / PSX DANMAKU PROJECTILES, AMMO & TELL", cols=4)

    manifest = {
        "module_id": "projectiles",
        "title": "Ranged Danmaku Projectiles, Ammo Silhouettes & Emitter Tell",
        "max_triangles": MAX_TRIS,
        "js_module": "projectiles.mjs",
        "sheet": "renders/projectiles_sheet.png",
        "assets": results,
    }
    (HERE / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"SUCCESS: Exported {len(results)} projectile/ammo GLBs + manifest.json + renders/projectiles_sheet.png")


if __name__ == "__main__":
    main()
