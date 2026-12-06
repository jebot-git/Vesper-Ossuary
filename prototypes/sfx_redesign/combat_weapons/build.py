"""Stage 2 Real-Sample 48kHz Mono PCM16 Combat & Weapons SFX Builder.

100% real recorded CC0 stems + measured MIT acoustic IRs via prototypes/sfx_redesign/dsp_kit.py.
ZERO oscillator synthesis.

Run with:
    python3 prototypes/sfx_redesign/combat_weapons/build.py
"""
import json
import sys
import wave
from pathlib import Path
import numpy as np

HERE = Path(__file__).resolve().parent
SFX_ROOT = HERE.parent
REPO_ROOT = SFX_ROOT.parent.parent
if str(SFX_ROOT) not in sys.path:
    sys.path.insert(0, str(SFX_ROOT))

import dsp_kit as dk

WAV_DIR = HERE / "wav"
RENDER_DIR = HERE / "renders"

CUES = [
    # --- WEAPONS (10) ---
    {
        "id": "sword_sabre_swing",
        "name": "Sabre Swing",
        "category": "weapons",
        "legacy": "audio/combat/weapon/hourhand_rapier-swing.wav",
        "description": "Curved steel sabre air-cut with high blade shimmer and delayed leather grip settle.",
        "layers": [
            {"stem": "cmb_sweep_1", "delay_s": 0.00, "gain_db": 0.0, "speed": 1.05, "trim_db": -36, "hp_hz": 120},
            {"stem": "bsb_blade_scrape", "delay_s": 0.02, "gain_db": -9.0, "speed": 1.40, "start_s": 0.35, "dur_s": 0.32, "hp_hz": 1600, "fade_out_ms": 60},
            {"stem": "cmb_quiver_leather_squeeze_02", "delay_s": 0.14, "gain_db": -10.0, "speed": 1.15, "dur_s": 0.18, "hp_hz": 220},
        ],
        "ir": ("cage_ir", 0.16),
    },
    {
        "id": "sword_estoc_thrust",
        "name": "Estoc Thrust",
        "category": "weapons",
        "legacy": "audio/combat/weapon/hourhand_rapier-swing.wav",
        "description": "High-velocity piercing thrust with crisp steel needle whine and wrist snap.",
        "layers": [
            {"stem": "cmb_sweep_2", "delay_s": 0.00, "gain_db": 0.0, "speed": 1.48, "trim_db": -36, "hp_hz": 450},
            {"stem": "bsb_knife_ping", "delay_s": 0.015, "gain_db": -8.5, "speed": 1.32, "dur_s": 0.28, "hp_hz": 1400, "fade_out_ms": 70},
            {"stem": "cmb_draw_1", "delay_s": 0.00, "gain_db": -6.0, "speed": 1.25, "trim_db": -36},
        ],
        "ir": ("cage_ir", 0.14),
    },
    {
        "id": "polearm_sweep",
        "name": "Polearm Broad Sweep",
        "category": "weapons",
        "legacy": "audio/combat/weapon/last_processional-swing.wav",
        "description": "Heavy two-handed shaft air displacement followed by iron collar rattle.",
        "layers": [
            {"stem": "cmb_sweep_3", "delay_s": 0.00, "gain_db": 0.0, "speed": 0.72, "trim_db": -36, "lp_hz": 3200},
            {"stem": "cmb_stroke_1", "delay_s": 0.03, "gain_db": -5.0, "speed": 0.85, "dur_s": 0.45, "hp_hz": 90},
            {"stem": "bsb_iron_chain", "delay_s": 0.18, "gain_db": -11.0, "speed": 1.10, "start_s": 0.10, "dur_s": 0.26, "hp_hz": 700, "fade_out_ms": 80},
        ],
        "ir": ("vault_ir", 0.20),
    },
    {
        "id": "polearm_overhead",
        "name": "Polearm Overhead Cleave",
        "category": "weapons",
        "legacy": "audio/combat/weapon/last_processional-swing.wav",
        "description": "Weighted downward polearm arc with deep air drop and heavy steel edge bite.",
        "layers": [
            {"stem": "cmb_sweep_3", "delay_s": 0.00, "gain_db": 0.0, "speed": 0.62, "trim_db": -36, "drive": 1.25},
            {"stem": "cmb_boots_leather_jump_01", "delay_s": 0.04, "gain_db": -7.0, "speed": 0.78, "lp_hz": 650},
            {"stem": "bsb_blade_scrape", "delay_s": 0.06, "gain_db": -10.0, "speed": 0.80, "start_s": 0.50, "dur_s": 0.34, "hp_hz": 900},
        ],
        "ir": ("vault_ir", 0.22),
    },
    {
        "id": "pistol_fire",
        "name": "Pistol Report",
        "category": "weapons",
        "legacy": "audio/combat/weapon/eclipse_monocle-fire.wav",
        "description": "Hammer sear click into sharp black-powder crack, low body thump, and recoil leather settle.",
        "layers": [
            {"stem": "bsb_barn_lock", "delay_s": 0.00, "gain_db": -7.0, "speed": 1.45, "start_s": 0.12, "dur_s": 0.10, "hp_hz": 1200},
            {"stem": "cmb_range_1", "delay_s": 0.015, "gain_db": 0.0, "speed": 1.02, "trim_db": -38, "drive": 1.45},
            {"stem": "cmb_cannon_1", "delay_s": 0.018, "gain_db": -6.0, "speed": 1.10, "dur_s": 0.42, "lp_hz": 580},
            {"stem": "cmb_quiver_leather_squeeze_02", "delay_s": 0.20, "gain_db": -12.0, "speed": 1.05, "dur_s": 0.18},
        ],
        "ir": ("cage_ir", 0.22),
    },
    {
        "id": "pistol_cylinder_flick",
        "name": "Pistol Cylinder Flick",
        "category": "weapons",
        "legacy": None,
        "description": "Mechanical side-flick releasing, spinning, and latching the revolving cylinder.",
        "layers": [
            {"stem": "bsb_barn_lock", "delay_s": 0.00, "gain_db": -2.0, "speed": 1.35, "start_s": 0.10, "dur_s": 0.14, "hp_hz": 600},
            {"stem": "cmb_rattle1", "delay_s": 0.04, "gain_db": -4.0, "speed": 1.25, "dur_s": 0.18, "hp_hz": 800},
            {"stem": "cmb_clank1", "delay_s": 0.17, "gain_db": 0.0, "speed": 1.42, "trim_db": -36, "hp_hz": 900},
        ],
        "ir": ("cage_ir", 0.14),
    },
    {
        "id": "rifle_fire",
        "name": "Lever-Rifle Report",
        "category": "weapons",
        "legacy": "audio/combat/weapon/condemned_visage-fire.wav",
        "description": "Heavy iron sear drop into thunderous rifle crack, chest sub-punch, and sling rattle.",
        "layers": [
            {"stem": "bsb_barn_lock", "delay_s": 0.00, "gain_db": -8.0, "speed": 1.25, "start_s": 0.10, "dur_s": 0.08, "hp_hz": 1000},
            {"stem": "cmb_range_2", "delay_s": 0.014, "gain_db": 0.0, "speed": 0.88, "trim_db": -38, "drive": 1.55},
            {"stem": "cmb_cannon_2", "delay_s": 0.018, "gain_db": -4.0, "speed": 0.86, "dur_s": 0.55, "lp_hz": 520},
            {"stem": "bsb_iron_chain", "delay_s": 0.22, "gain_db": -14.0, "speed": 1.15, "start_s": 0.15, "dur_s": 0.22, "hp_hz": 1100},
        ],
        "ir": ("vault_ir", 0.26),
    },
    {
        "id": "rifle_lever_cycle",
        "name": "Rifle Lever Cycle",
        "category": "weapons",
        "legacy": "audio/combat/contact/rearm.wav",
        "description": "Two-stroke mechanical iron lever throw, breech slide, and crisp chamber lock.",
        "layers": [
            {"stem": "bsb_barn_lock", "delay_s": 0.00, "gain_db": -1.0, "speed": 1.15, "start_s": 0.08, "dur_s": 0.16, "hp_hz": 400},
            {"stem": "bsb_iron_chain", "delay_s": 0.09, "gain_db": -6.0, "speed": 1.35, "start_s": 0.05, "dur_s": 0.16, "hp_hz": 900},
            {"stem": "cmb_clank1", "delay_s": 0.19, "gain_db": -2.0, "speed": 1.25, "trim_db": -36},
            {"stem": "catch", "delay_s": 0.28, "gain_db": 0.0, "speed": 1.15, "trim_db": -36, "dur_s": 0.28},
        ],
        "ir": ("cage_ir", 0.15),
    },
    {
        "id": "crossbow_loose",
        "name": "Crossbow Loose",
        "category": "weapons",
        "legacy": None,
        "description": "Taut plucked string snap, feathered bolt launch, and lower secondary limb vibration.",
        "layers": [
            {"stem": "plucked_string", "delay_s": 0.00, "gain_db": 0.0, "speed": 1.18, "trim_db": -38, "dur_s": 0.32},
            {"stem": "cmb_arrow_feathers_01", "delay_s": 0.015, "gain_db": -2.0, "speed": 1.10, "trim_db": -36},
            {"stem": "plucked_string", "delay_s": 0.10, "gain_db": -7.0, "speed": 0.68, "trim_db": -38, "dur_s": 0.35, "lp_hz": 900},
        ],
        "ir": ("cage_ir", 0.16),
    },
    {
        "id": "relic_cast",
        "name": "Relic Cast",
        "category": "weapons",
        "legacy": "audio/combat/weapon/chimes_of_ice-fire.wav",
        "description": "Bowed harmonic glass tone exhaling into a pressurized steam/breath release.",
        "layers": [
            {"stem": "bsb_bottle_clink", "delay_s": 0.00, "gain_db": -3.0, "speed": 1.18, "start_s": 0.08, "dur_s": 0.35, "hp_hz": 800},
            {"stem": "bowed_string", "delay_s": 0.02, "gain_db": 0.0, "speed": 1.38, "start_s": 0.20, "dur_s": 0.55, "fade_in_ms": 20, "fade_out_ms": 140},
            {"stem": "bsb_steam_hiss", "delay_s": 0.12, "gain_db": -8.0, "speed": 1.10, "start_s": 0.30, "dur_s": 0.45, "bp_hz": (900, 4800), "fade_out_ms": 160},
        ],
        "ir": ("vault_ir", 0.32),
    },

    # --- 5 AMMO REPORTS (5) ---
    {
        "id": "ammo_ball_shot",
        "name": "Ammo: Ball Shot",
        "category": "ammo",
        "legacy": None,
        "description": "Clean standard lead-ball powder crack with crisp brass casing ring.",
        "layers": [
            {"stem": "bsb_barn_lock", "delay_s": 0.00, "gain_db": -7.0, "speed": 1.40, "start_s": 0.10, "dur_s": 0.08},
            {"stem": "cmb_range_3", "delay_s": 0.012, "gain_db": 0.0, "speed": 1.05, "trim_db": -38, "drive": 1.35},
            {"stem": "cmb_clank1", "delay_s": 0.03, "gain_db": -9.0, "speed": 1.55, "hp_hz": 1500},
        ],
        "ir": ("cage_ir", 0.20),
    },
    {
        "id": "ammo_heavy_shot",
        "name": "Ammo: Heavy Slug",
        "category": "ammo",
        "legacy": None,
        "description": "Concussive heavy iron slug boom with deep sub-recoil and vault resonance.",
        "layers": [
            {"stem": "cmb_cannon_3", "delay_s": 0.00, "gain_db": 0.0, "speed": 0.76, "trim_db": -38, "dur_s": 0.62, "drive": 1.60},
            {"stem": "cmb_range_2", "delay_s": 0.005, "gain_db": -3.0, "speed": 0.74, "trim_db": -38},
            {"stem": "thud", "delay_s": 0.01, "gain_db": -4.0, "speed": 0.80, "lp_hz": 320},
        ],
        "ir": ("vault_ir", 0.28),
    },
    {
        "id": "ammo_cinder_shot",
        "name": "Ammo: Cinder Round",
        "category": "ammo",
        "legacy": None,
        "description": "Incendiary powder report erupting into roaring fire crackle and ember hiss.",
        "layers": [
            {"stem": "cmb_range_1", "delay_s": 0.00, "gain_db": 0.0, "speed": 1.08, "trim_db": -38, "drive": 1.40},
            {"stem": "fire", "delay_s": 0.02, "gain_db": -3.0, "speed": 1.15, "start_s": 0.40, "dur_s": 0.55, "hp_hz": 350, "fade_out_ms": 180},
            {"stem": "bsb_steam_hiss", "delay_s": 0.03, "gain_db": -7.0, "speed": 1.35, "start_s": 0.20, "dur_s": 0.42, "hp_hz": 1800, "fade_out_ms": 140},
        ],
        "ir": ("cage_ir", 0.22),
    },
    {
        "id": "ammo_bile_shot",
        "name": "Ammo: Bile Ampoule",
        "category": "ammo",
        "legacy": None,
        "description": "Damped pneumatic launch rupturing a glass vial into wet corrosive squelch.",
        "layers": [
            {"stem": "cmb_range_3", "delay_s": 0.00, "gain_db": -2.0, "speed": 0.90, "trim_db": -38, "lp_hz": 1600},
            {"stem": "bsb_glass_shatter", "delay_s": 0.018, "gain_db": -5.0, "speed": 1.42, "start_s": 0.02, "dur_s": 0.30, "hp_hz": 1400},
            {"stem": "bsb_mud_squelch", "delay_s": 0.025, "gain_db": 0.0, "speed": 1.28, "start_s": 0.45, "dur_s": 0.38, "hp_hz": 240, "fade_out_ms": 90},
        ],
        "ir": ("cage_ir", 0.18),
    },
    {
        "id": "ammo_aether_shot",
        "name": "Ammo: Aether Spire",
        "category": "ammo",
        "legacy": None,
        "description": "High-harmonic crystalline report with ringing steel overtone and bowed shimmer.",
        "layers": [
            {"stem": "cmb_range_1", "delay_s": 0.00, "gain_db": -1.5, "speed": 1.28, "trim_db": -38, "hp_hz": 550},
            {"stem": "bsb_knife_ping", "delay_s": 0.01, "gain_db": -3.0, "speed": 1.58, "dur_s": 0.42, "hp_hz": 1500},
            {"stem": "bowed_string", "delay_s": 0.03, "gain_db": -5.0, "speed": 1.85, "start_s": 0.30, "dur_s": 0.50, "fade_out_ms": 180},
        ],
        "ir": ("vault_ir", 0.32),
    },

    # --- 6 COMBATFX::ACCENT CONTACTS (6) ---
    {
        "id": "contact_edge",
        "name": "Contact: Edge Cut",
        "category": "contacts",
        "legacy": "audio/combat/contact/hit.wav",
        "description": "Razor steel bite slicing wet tissue with fast air follow-through.",
        "layers": [
            {"stem": "bsb_blade_scrape", "delay_s": 0.00, "gain_db": -2.0, "speed": 1.55, "start_s": 0.25, "dur_s": 0.22, "hp_hz": 1100},
            {"stem": "bsb_mud_squelch", "delay_s": 0.015, "gain_db": 0.0, "speed": 1.35, "start_s": 0.30, "dur_s": 0.24, "hp_hz": 250},
            {"stem": "bsb_twig_snap", "delay_s": 0.01, "gain_db": -5.0, "speed": 1.25, "start_s": 0.12, "dur_s": 0.16, "hp_hz": 400},
        ],
        "ir": ("cage_ir", 0.15),
    },
    {
        "id": "contact_point_weakpoint",
        "name": "Contact: Weak-Point Rupture",
        "category": "contacts",
        "legacy": "audio/combat/contact/weakpoint.wav",
        "description": "Crystalline seal shatter and bone puncture with three falling glass confirmation tones.",
        "layers": [
            {"stem": "bsb_glass_shatter", "delay_s": 0.00, "gain_db": -1.0, "speed": 1.20, "start_s": 0.02, "dur_s": 0.32, "hp_hz": 1000},
            {"stem": "bsb_twig_snap", "delay_s": 0.005, "gain_db": -3.0, "speed": 1.10, "start_s": 0.10, "dur_s": 0.18},
            {"stem": "bsb_bottle_clink", "delay_s": 0.00, "gain_db": -3.0, "speed": 1.58, "start_s": 0.05, "dur_s": 0.22},
            {"stem": "bsb_bottle_clink", "delay_s": 0.07, "gain_db": -4.0, "speed": 1.24, "start_s": 0.05, "dur_s": 0.22},
            {"stem": "bsb_bottle_clink", "delay_s": 0.14, "gain_db": -5.0, "speed": 0.94, "start_s": 0.05, "dur_s": 0.26},
        ],
        "ir": ("vault_ir", 0.25),
    },
    {
        "id": "contact_blunt_stagger",
        "name": "Contact: Blunt / Stagger",
        "category": "contacts",
        "legacy": "audio/combat/contact/hit.wav",
        "description": "Heavy bone-crushing hammer impact with deep sub-thud and fracture snap.",
        "layers": [
            {"stem": "cmb_hammer_1", "delay_s": 0.00, "gain_db": 0.0, "speed": 0.86, "trim_db": -38, "drive": 1.45},
            {"stem": "thud", "delay_s": 0.008, "gain_db": -2.0, "speed": 0.82, "lp_hz": 280},
            {"stem": "bsb_twig_snap", "delay_s": 0.015, "gain_db": -4.0, "speed": 0.88, "start_s": 0.10, "dur_s": 0.22},
        ],
        "ir": ("vault_ir", 0.22),
    },
    {
        "id": "contact_parry_steel",
        "name": "Contact: Steel Parry",
        "category": "contacts",
        "legacy": "audio/combat/contact/guard.wav",
        "description": "High ringing steel-on-steel deflection confirming a clean tracked guard.",
        "layers": [
            {"stem": "bsb_knife_ping", "delay_s": 0.00, "gain_db": 0.0, "speed": 1.26, "trim_db": -38, "dur_s": 0.55},
            {"stem": "bsb_blade_scrape", "delay_s": 0.005, "gain_db": -5.0, "speed": 1.20, "start_s": 0.15, "dur_s": 0.24, "hp_hz": 1200},
            {"stem": "clank", "delay_s": 0.00, "gain_db": -3.0, "speed": 1.18, "trim_db": -36},
        ],
        "ir": ("cage_ir", 0.24),
    },
    {
        "id": "contact_counter_strike",
        "name": "Contact: Counter Strike",
        "category": "contacts",
        "legacy": "audio/combat/contact/counter.wav",
        "description": "Decisive counter blow crowned by a double ascending steel confirmation ring.",
        "layers": [
            {"stem": "cmb_hammer_2", "delay_s": 0.00, "gain_db": -1.0, "speed": 1.05, "trim_db": -38, "drive": 1.35},
            {"stem": "bsb_knife_ping", "delay_s": 0.00, "gain_db": -1.5, "speed": 1.32, "dur_s": 0.42},
            {"stem": "bsb_knife_ping", "delay_s": 0.065, "gain_db": 0.0, "speed": 1.68, "dur_s": 0.48},
        ],
        "ir": ("cage_ir", 0.26),
    },
    {
        "id": "contact_cast_rune",
        "name": "Contact: Cast Rune",
        "category": "contacts",
        "legacy": "audio/combat/contact/open.wav",
        "description": "Resonant bronze gong swell and bowed string harmonic locking a drawn spell rune.",
        "layers": [
            {"stem": "bsb_bottle_clink", "delay_s": 0.00, "gain_db": -3.0, "speed": 1.40, "start_s": 0.05, "dur_s": 0.28},
            {"stem": "bsb_gong_strike", "delay_s": 0.01, "gain_db": -4.0, "speed": 1.45, "start_s": 0.02, "dur_s": 0.58, "hp_hz": 260, "fade_out_ms": 200},
            {"stem": "bowed_string", "delay_s": 0.03, "gain_db": -2.0, "speed": 1.62, "start_s": 0.25, "dur_s": 0.50, "fade_out_ms": 160},
        ],
        "ir": ("vault_ir", 0.34),
    },

    # --- INTERCEPTION & CUES (5) ---
    {
        "id": "intercept_catch",
        "name": "Intercept Catch",
        "category": "cues",
        "legacy": "audio/combat/contact/intercept.wav",
        "description": "Two falling glass tones closing cleanly into a crisp steel aperture lock.",
        "layers": [
            {"stem": "bsb_bottle_clink", "delay_s": 0.00, "gain_db": -1.0, "speed": 1.68, "start_s": 0.05, "dur_s": 0.18},
            {"stem": "bsb_bottle_clink", "delay_s": 0.06, "gain_db": -2.0, "speed": 1.22, "start_s": 0.05, "dur_s": 0.22},
            {"stem": "bsb_knife_ping", "delay_s": 0.04, "gain_db": -4.0, "speed": 1.45, "dur_s": 0.30},
            {"stem": "catch", "delay_s": 0.06, "gain_db": -2.0, "speed": 1.25, "trim_db": -36, "dur_s": 0.25},
        ],
        "ir": ("cage_ir", 0.20),
    },
    {
        "id": "riposte_return",
        "name": "Riposte Return",
        "category": "cues",
        "legacy": "audio/combat/contact/riposte.wav",
        "description": "Rising dual-harmonic muzzle release launching a caught bolt back at a weak point.",
        "layers": [
            {"stem": "bsb_bottle_clink", "delay_s": 0.00, "gain_db": -2.0, "speed": 1.12, "start_s": 0.05, "dur_s": 0.16},
            {"stem": "bsb_bottle_clink", "delay_s": 0.055, "gain_db": 0.0, "speed": 1.56, "start_s": 0.05, "dur_s": 0.28},
            {"stem": "cmb_sweep_2", "delay_s": 0.02, "gain_db": -2.0, "speed": 1.52, "trim_db": -36, "hp_hz": 500},
            {"stem": "bsb_knife_ping", "delay_s": 0.05, "gain_db": -5.0, "speed": 1.62, "dur_s": 0.34},
        ],
        "ir": ("cage_ir", 0.22),
    },
    {
        "id": "cue_block_tell",
        "name": "Cue: Block Tell",
        "category": "cues",
        "legacy": None,
        "description": "Steel scrape rising into a crisp metallic lock telegraphing an incoming blockable blow.",
        "layers": [
            {"stem": "bsb_blade_scrape", "delay_s": 0.00, "gain_db": -2.0, "speed": 1.05, "start_s": 0.20, "dur_s": 0.22, "hp_hz": 900},
            {"stem": "bsb_blade_scrape", "delay_s": 0.11, "gain_db": -1.0, "speed": 1.38, "start_s": 0.20, "dur_s": 0.18, "hp_hz": 1400},
            {"stem": "cmb_clank1", "delay_s": 0.18, "gain_db": 0.0, "speed": 1.32, "trim_db": -36},
        ],
        "ir": ("cage_ir", 0.18),
    },
    {
        "id": "cue_dodge_tell",
        "name": "Cue: Dodge Tell",
        "category": "cues",
        "legacy": None,
        "description": "Sharp warning snort, gravel scuff, and low wind shear signaling a lateral dodge.",
        "layers": [
            {"stem": "cmb_snort", "delay_s": 0.00, "gain_db": -1.0, "speed": 1.05, "trim_db": -36},
            {"stem": "cmb_gravel_1", "delay_s": 0.05, "gain_db": -3.0, "speed": 1.15, "dur_s": 0.28, "hp_hz": 300},
            {"stem": "cmb_sweep_3", "delay_s": 0.08, "gain_db": -5.0, "speed": 0.82, "dur_s": 0.30, "lp_hz": 1800},
        ],
        "ir": ("vault_ir", 0.18),
    },
    {
        "id": "cue_volley_tell",
        "name": "Cue: Volley Tell",
        "category": "cues",
        "legacy": None,
        "description": "Three ascending crystalline partials over wing-flutter warning of an incoming danmaku volley.",
        "layers": [
            {"stem": "cmb_flutter_0", "delay_s": 0.00, "gain_db": -5.0, "speed": 1.10, "dur_s": 0.36, "hp_hz": 400},
            {"stem": "bsb_bottle_clink", "delay_s": 0.00, "gain_db": -3.0, "speed": 1.00, "start_s": 0.05, "dur_s": 0.18},
            {"stem": "bsb_bottle_clink", "delay_s": 0.08, "gain_db": -2.0, "speed": 1.26, "start_s": 0.05, "dur_s": 0.18},
            {"stem": "bsb_bottle_clink", "delay_s": 0.16, "gain_db": 0.0, "speed": 1.58, "start_s": 0.05, "dur_s": 0.24},
        ],
        "ir": ("vault_ir", 0.24),
    },
]


def audit_wav(path: Path):
    with wave.open(str(path), "rb") as w:
        sr = w.getframerate()
        ch = w.getnchannels()
        sw = w.getsampwidth()
        n = w.getnframes()
        raw = w.readframes(n)
    samples = np.frombuffer(raw, dtype=np.int16).astype(np.float64) / 32768.0
    peak = float(np.max(np.abs(samples))) if len(samples) else 0.0
    rms = float(np.sqrt(np.mean(samples ** 2))) if len(samples) else 0.0
    dc = float(np.mean(samples)) if len(samples) else 0.0
    peak_db = 20.0 * np.log10(max(peak, 1e-12))
    rms_db = 20.0 * np.log10(max(rms, 1e-12))
    ok = (sr == 48000 and ch == 1 and sw == 2 and n > 0
          and peak_db <= -0.5 and rms_db > -45.0 and abs(dc) < 0.005)
    return ok, {
        "sample_rate": sr, "channels": ch, "sampwidth": sw,
        "duration_s": round(n / sr, 3), "peak_dbfs": round(peak_db, 2),
        "rms_dbfs": round(rms_db, 2), "dc_offset": round(dc, 6),
    }


def main():
    WAV_DIR.mkdir(parents=True, exist_ok=True)
    RENDER_DIR.mkdir(parents=True, exist_ok=True)

    credits_data = json.loads((SFX_ROOT / "sources/CREDITS.json").read_text())
    valid_stems = set(dk.list_stems()) | set(dk.list_irs())

    manifest_cues = []
    cue_sources = {}
    sheet_entries = []
    reel_clips = []
    failures = []

    for spec in CUES:
        sig, used_stems = dk.layer_stems(spec["layers"])
        ir_name, ir_wet = spec["ir"]
        sig = dk.convolve_ir(sig, ir_name=ir_name, wet=ir_wet, tail_s=0.38)
        sig = dk.highpass(sig, 35.0)
        sig = dk.fade(sig, in_ms=2.0, out_ms=25.0)
        sources_list = sorted(set(used_stems) | {ir_name})
        for s in sources_list:
            assert s in valid_stems, f"Unknown stem/IR: {s}"

        wav_path = WAV_DIR / f"{spec['id']}.wav"
        dk.export_wav48(sig, wav_path, sources_used=sources_list, target_dbfs=-1.5)
        ok, stats = audit_wav(wav_path)
        print(f"[{'OK' if ok else 'FAIL':4s}] {spec['id']:26s} | {stats['duration_s']:5.2f}s | "
              f"peak={stats['peak_dbfs']:6.2f} dBFS | rms={stats['rms_dbfs']:6.2f} dBFS | "
              f"dc={stats['dc_offset']:+.5f} | stems={len(sources_list)}")
        if not ok:
            failures.append((spec["id"], stats))

        legacy_rel = spec["legacy"] if (spec["legacy"] and (REPO_ROOT / spec["legacy"]).exists()) else None
        manifest_cues.append({
            "id": spec["id"],
            "name": spec["name"],
            "category": spec["category"],
            "wav": f"wav/{spec['id']}.wav",
            "duration_s": stats["duration_s"],
            "sample_rate": stats["sample_rate"],
            "channels": stats["channels"],
            "peak_dbfs": stats["peak_dbfs"],
            "rms_dbfs": stats["rms_dbfs"],
            "legacy_path": legacy_rel,
            "sources": sources_list,
            "description": spec["description"],
        })
        cue_sources[spec["id"]] = {
            "wav": f"wav/{spec['id']}.wav",
            "stems": [s for s in sources_list if s in dk.list_stems()],
            "irs": [s for s in sources_list if s in dk.list_irs()],
            "all_sources": sources_list,
        }
        sheet_entries.append((spec["name"], f"wav/{spec['id']}.wav", wav_path))

        # Curated combat rehearsal phrase order (all 26 cues spaced cleanly)
        reel_clips.append((dk.read_wav(wav_path)[0], 0.32))

    if failures:
        print("AUDIO AUDIT FAILURES:", failures)
        sys.exit(2)

    # Export curated rehearsal reel FLAC
    reel_path = HERE / "reel_weapons_combat.flac"
    dk.export_reel_flac(reel_clips, reel_path)
    print(f"Exported rehearsal reel: {reel_path} ({reel_path.stat().st_size / 1024:.1f} KB)")

    # Render dark-theme waveform + STFT spectrogram sheet
    sheet_path = RENDER_DIR / "weapons_spectrogram.png"
    dk.render_waveform_sheet(
        [(name, str(p)) for name, _, p in sheet_entries],
        sheet_path,
        title="VESPER OSSUARY - 48KHZ REAL-SAMPLE COMBAT & WEAPONS SFX (26 CUES)",
        cols=4,
        cell_size=(400, 145),
    )

    manifest = {
        "bank_id": "combat_weapons",
        "title": "Combat Weapons, Contacts, Interceptions & 5-Ammo Reports",
        "sample_rate": 48000,
        "channels": 1,
        "format": "PCM16",
        "cue_count": len(manifest_cues),
        "reel": "reel_weapons_combat.flac",
        "spectrogram_sheet": "renders/weapons_spectrogram.png",
        "cue_sources": "cue-sources.json",
        "cues": manifest_cues,
    }
    (HERE / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    (HERE / "cue-sources.json").write_text(json.dumps(cue_sources, indent=2) + "\n")
    print(f"SUCCESS: Built {len(manifest_cues)} 48kHz real-sample WAVs + FLAC reel + manifest.json + cue-sources.json + spectrogram sheet.")


if __name__ == "__main__":
    main()
