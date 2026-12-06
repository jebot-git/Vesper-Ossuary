"""Real-sample 48 kHz mono PCM16 Enemy Vocalizations, Night Studies & Horror SFX Builder.

100% real recorded CC0/MIT stems via prototypes/sfx_redesign/dsp_kit.py.
ZERO synthetic oscillator tones!

Generates in prototypes/sfx_redesign/enemies_and_horror/:
  - wav/*.wav (24 richly layered 48 kHz mono PCM16 WAVs)
  - manifest.json
  - cue-sources.json (exact stem + IR provenance per cue)
  - reel_enemies_horror.flac (curated rehearsal reel)
  - renders/enemies_spectrogram.png (waveform + STFT spectrogram QA sheet)
"""
from __future__ import annotations

import json
import shutil
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
SFX_ROOT = HERE.parent
if str(SFX_ROOT) not in sys.path:
    sys.path.insert(0, str(SFX_ROOT))

import dsp_kit as dk

WAV_DIR = HERE / "wav"
RENDER_DIR = HERE / "renders"
MANIFEST_PATH = HERE / "manifest.json"
SOURCES_PATH = HERE / "cue-sources.json"
REEL_PATH = HERE / "reel_enemies_horror.flac"

# ---------------------------------------------------------------------------
# 24 Real-Sample Cue Recipes
# (id, display_name, subgroup, description, legacy_ref, ir_name, ir_wet, layers)
# ---------------------------------------------------------------------------
CUES = [
    # --- 6 Night Studies Enemy Families (12 cues: Alert + Attack) ---
    (
        "study01_caisson_alert", "Study 01 Caisson: Alert", "study_01",
        "Flooded iron boiler groan, pressure-valve steam hiss, and heavy wet flange shift.",
        None, "vault_ir", 0.28,
        [
            {"stem": "boiler", "dur_s": 1.15, "speed": 0.68, "gain_db": -3.0, "lp_hz": 1200, "fade_in_ms": 40, "fade_out_ms": 140, "drive": 1.35},
            {"stem": "bsb_steam_hiss", "delay_s": 0.12, "dur_s": 0.95, "speed": 0.92, "gain_db": -5.5, "bp_hz": (900, 6200), "fade_in_ms": 30, "fade_out_ms": 180},
            {"stem": "gate_metal", "delay_s": 0.05, "dur_s": 0.70, "speed": 0.62, "gain_db": -4.0, "hp_hz": 120, "lp_hz": 2400, "fade_out_ms": 120},
            {"stem": "water", "delay_s": 0.25, "dur_s": 0.85, "speed": 0.85, "gain_db": -9.0, "bp_hz": (280, 2800), "fade_in_ms": 35, "fade_out_ms": 150},
        ],
    ),
    (
        "study01_caisson_attack", "Study 01 Caisson: Attack", "study_01",
        "Violent steam purge, heavy iron chain slam, and flooded flange boot stomp.",
        None, "vault_ir", 0.22,
        [
            {"stem": "bsb_steam_hiss", "dur_s": 0.45, "speed": 1.25, "gain_db": -3.5, "hp_hz": 800, "fade_in_ms": 8, "fade_out_ms": 90},
            {"stem": "cmb_boots_leather_jump_01", "delay_s": 0.06, "dur_s": 0.45, "speed": 0.72, "gain_db": 0.0, "lp_hz": 1800, "drive": 1.4},
            {"stem": "bsb_iron_chain", "delay_s": 0.08, "dur_s": 0.55, "speed": 0.88, "gain_db": -2.5, "hp_hz": 300, "fade_out_ms": 110},
            {"stem": "thud", "delay_s": 0.07, "dur_s": 0.42, "speed": 0.68, "gain_db": -1.5, "lp_hz": 650, "drive": 1.35},
        ],
    ),
    (
        "study02_meridian_alert", "Study 02 Meridian: Alert", "study_02",
        "Taut bowed wire scrape, brass compass rattle, and frost-hollow polar breath.",
        None, "cage_ir", 0.30,
        [
            {"stem": "bowed_string", "dur_s": 1.15, "speed": 1.35, "gain_db": -4.0, "bp_hz": (420, 4800), "fade_in_ms": 45, "fade_out_ms": 160},
            {"stem": "cmb_rattle1", "delay_s": 0.14, "dur_s": 0.65, "speed": 1.15, "gain_db": -4.5, "hp_hz": 1200, "fade_out_ms": 110},
            {"stem": "breath", "delay_s": 0.08, "dur_s": 0.95, "speed": 0.78, "gain_db": -5.0, "bp_hz": (350, 3600), "fade_in_ms": 50, "fade_out_ms": 150},
            {"stem": "bsb_knife_ping", "delay_s": 0.42, "dur_s": 0.55, "speed": 0.86, "gain_db": -6.0, "hp_hz": 700, "fade_out_ms": 140},
        ],
    ),
    (
        "study02_meridian_attack", "Study 02 Meridian: Attack", "study_02",
        "Razor magnetic needle-blade draw, taut wire whip, and metallic ping impact.",
        None, "cage_ir", 0.22,
        [
            {"stem": "bsb_blade_scrape", "dur_s": 0.52, "speed": 1.18, "gain_db": -1.0, "hp_hz": 500, "fade_out_ms": 80, "drive": 1.25},
            {"stem": "cmb_sweep_2", "delay_s": 0.04, "dur_s": 0.42, "speed": 1.28, "gain_db": -3.0, "bp_hz": (400, 6000)},
            {"stem": "bsb_knife_ping", "delay_s": 0.12, "dur_s": 0.48, "speed": 1.10, "gain_db": -2.5, "hp_hz": 900, "fade_out_ms": 120},
            {"stem": "cmb_snort", "delay_s": 0.02, "dur_s": 0.32, "speed": 1.12, "gain_db": -6.0, "bp_hz": (300, 3200)},
        ],
    ),
    (
        "study03_orchard_alert", "Study 03 Orchard: Alert", "study_03",
        "Wet botanical husk squelch, rustling dry orchard leaves, and guttural hiss.",
        None, "vault_ir", 0.25,
        [
            {"stem": "leaves", "dur_s": 1.05, "speed": 0.88, "gain_db": -5.0, "bp_hz": (600, 6800), "fade_in_ms": 30, "fade_out_ms": 160},
            {"stem": "bsb_mud_squelch", "delay_s": 0.10, "dur_s": 0.65, "speed": 0.82, "gain_db": -2.5, "lp_hz": 3200, "drive": 1.2},
            {"stem": "cmb_hiss0", "delay_s": 0.20, "dur_s": 0.80, "speed": 0.76, "gain_db": -3.5, "bp_hz": (450, 5200), "fade_out_ms": 140},
            {"stem": "cmb_saliva", "delay_s": 0.35, "dur_s": 0.50, "speed": 0.90, "gain_db": -4.5, "hp_hz": 400},
        ],
    ),
    (
        "study03_orchard_attack", "Study 03 Orchard: Attack", "study_03",
        "Violent second-mouth jaw snap, splintering twig/bone crunch, and wet rind split.",
        None, "vault_ir", 0.20,
        [
            {"stem": "cmb_jaw0", "dur_s": 0.42, "speed": 0.92, "gain_db": 0.0, "drive": 1.35},
            {"stem": "bsb_twig_snap", "delay_s": 0.04, "dur_s": 0.36, "speed": 0.85, "gain_db": -1.5, "hp_hz": 300, "drive": 1.3},
            {"stem": "bsb_mud_squelch", "delay_s": 0.08, "dur_s": 0.45, "speed": 1.10, "gain_db": -3.0, "lp_hz": 3800},
            {"stem": "cmb_claw0", "delay_s": 0.02, "dur_s": 0.35, "speed": 1.05, "gain_db": -4.0},
        ],
    ),
    (
        "study04_glaze_alert", "Study 04 Glaze Debt: Alert", "study_04",
        "Stress-cracking kiln porcelain, hollow glass chime, and dry ember hiss.",
        None, "vault_ir", 0.32,
        [
            {"stem": "fire", "dur_s": 1.10, "speed": 0.95, "gain_db": -5.5, "bp_hz": (500, 7200), "fade_in_ms": 35, "fade_out_ms": 160},
            {"stem": "bsb_bottle_clink", "delay_s": 0.10, "dur_s": 0.60, "speed": 0.72, "gain_db": -3.0, "hp_hz": 450, "fade_out_ms": 130},
            {"stem": "pane", "delay_s": 0.34, "dur_s": 0.55, "speed": 0.84, "gain_db": -3.5, "hp_hz": 600},
            {"stem": "bsb_steam_hiss", "delay_s": 0.22, "dur_s": 0.75, "speed": 1.15, "gain_db": -7.5, "bp_hz": (1400, 7500), "fade_out_ms": 150},
        ],
    ),
    (
        "study04_glaze_attack", "Study 04 Glaze Debt: Attack", "study_04",
        "Explosive glazed porcelain shatter, heavy kiln hammer thump, and flying shards.",
        None, "vault_ir", 0.24,
        [
            {"stem": "bsb_glass_shatter", "dur_s": 0.65, "speed": 0.88, "gain_db": -1.0, "hp_hz": 380, "fade_out_ms": 140, "drive": 1.25},
            {"stem": "cmb_hammer_1", "delay_s": 0.02, "dur_s": 0.45, "speed": 0.78, "gain_db": -1.5, "lp_hz": 1600, "drive": 1.35},
            {"stem": "bsb_bottle_clink", "delay_s": 0.14, "dur_s": 0.40, "speed": 1.18, "gain_db": -4.0, "hp_hz": 800},
        ],
    ),
    (
        "study05_velvet_alert", "Study 05 Velvet Sleep: Alert", "study_05",
        "Creaking stage timber, muffled moth-wing flutter, distant gong swell, and eerie breath.",
        None, "vault_ir", 0.36,
        [
            {"stem": "bsb_barn_creak", "dur_s": 1.15, "speed": 0.78, "gain_db": -3.5, "lp_hz": 2400, "fade_in_ms": 40, "fade_out_ms": 180},
            {"stem": "cmb_flutter_0", "delay_s": 0.16, "dur_s": 0.75, "speed": 0.82, "gain_db": -4.0, "bp_hz": (180, 2600), "fade_out_ms": 140},
            {"stem": "bsb_gong_strike", "delay_s": 0.05, "dur_s": 1.20, "speed": 0.58, "gain_db": -7.0, "lp_hz": 1600, "fade_in_ms": 80, "fade_out_ms": 240},
            {"stem": "breath", "delay_s": 0.28, "dur_s": 0.85, "speed": 0.70, "reverse": True, "gain_db": -6.0, "bp_hz": (320, 2800), "fade_in_ms": 50, "fade_out_ms": 160},
        ],
    ),
    (
        "study05_velvet_attack", "Study 05 Velvet Sleep: Attack", "study_05",
        "Sudden heavy velvet drape whip, low theatre gong impact, and muffled vocal rasp.",
        None, "vault_ir", 0.26,
        [
            {"stem": "hide", "dur_s": 0.48, "speed": 0.82, "gain_db": -1.5, "lp_hz": 2200, "drive": 1.3},
            {"stem": "cmb_sweep_1", "delay_s": 0.03, "dur_s": 0.45, "speed": 0.76, "gain_db": -2.5, "lp_hz": 2600},
            {"stem": "bsb_gong_strike", "delay_s": 0.08, "dur_s": 0.75, "speed": 0.72, "gain_db": -4.5, "lp_hz": 2200, "fade_out_ms": 200},
            {"stem": "cmb_voice_0", "delay_s": 0.05, "dur_s": 0.52, "speed": 0.66, "gain_db": -3.5, "bp_hz": (180, 2100), "drive": 1.35},
        ],
    ),
    (
        "study06_carbon_alert", "Study 06 Carbon Parish: Alert", "study_06",
        "Dry newsprint rustle, heavy iron press latch, and hollow doubled throat breath.",
        None, "cage_ir", 0.28,
        [
            {"stem": "bsb_paper_rustle", "dur_s": 1.00, "speed": 0.92, "gain_db": -4.0, "bp_hz": (700, 7500), "fade_in_ms": 25, "fade_out_ms": 140},
            {"stem": "bsb_barn_lock", "delay_s": 0.22, "dur_s": 0.55, "speed": 0.80, "gain_db": -2.5, "hp_hz": 180},
            {"stem": "cmb_throat", "delay_s": 0.12, "dur_s": 0.80, "speed": 0.74, "gain_db": -4.5, "bp_hz": (160, 2400)},
            {"stem": "cmb_throat", "delay_s": 0.20, "dur_s": 0.75, "speed": 0.84, "gain_db": -6.0, "bp_hz": (200, 2800)},
        ],
    ),
    (
        "study06_carbon_attack", "Study 06 Carbon Parish: Attack", "study_06",
        "Slamming cast-iron platen press clack, tearing folio sheets, and metallic clank.",
        None, "cage_ir", 0.22,
        [
            {"stem": "cmb_closure_0", "dur_s": 0.45, "speed": 0.78, "gain_db": 0.0, "drive": 1.4},
            {"stem": "cmb_clank1", "delay_s": 0.04, "dur_s": 0.48, "speed": 0.84, "gain_db": -2.0, "hp_hz": 220},
            {"stem": "bsb_paper_rustle", "delay_s": 0.02, "dur_s": 0.42, "speed": 1.35, "gain_db": -4.5, "hp_hz": 1200},
            {"stem": "hammer", "delay_s": 0.05, "dur_s": 0.38, "speed": 0.70, "gain_db": -2.5, "lp_hz": 1200},
        ],
    ),

    # --- Mandatory Special Enemies (6 cues: Mimic + Doppelganger) ---
    (
        "mimic_creak_lure", "Mimic: Coffer Creak Lure", "mimic",
        "Deceptive iron latch click, slow groaning coffer lid creak, and wet breathing inside.",
        None, "vault_ir", 0.30,
        [
            {"stem": "bsb_barn_lock", "dur_s": 0.40, "speed": 0.95, "gain_db": -3.0, "hp_hz": 220},
            {"stem": "bsb_barn_creak", "delay_s": 0.18, "dur_s": 1.15, "speed": 0.82, "gain_db": -1.5, "bp_hz": (160, 3800), "fade_in_ms": 20, "fade_out_ms": 140, "drive": 1.2},
            {"stem": "cmb_saliva", "delay_s": 0.55, "dur_s": 0.65, "speed": 0.78, "gain_db": -5.0, "lp_hz": 3200},
        ],
    ),
    (
        "mimic_jaw_snap", "Mimic: Violent Jaw Snap", "mimic",
        "Explosive iron-and-bone jaw clamp, splintering teeth, wet gullet squelch, and feral snort.",
        None, "vault_ir", 0.22,
        [
            {"stem": "cmb_jaw0", "dur_s": 0.48, "speed": 0.84, "gain_db": 0.5, "drive": 1.45},
            {"stem": "bsb_twig_snap", "delay_s": 0.02, "dur_s": 0.36, "speed": 0.76, "gain_db": -1.0, "drive": 1.35},
            {"stem": "cmb_closure_0", "delay_s": 0.03, "dur_s": 0.40, "speed": 0.86, "gain_db": -2.5, "lp_hz": 2200},
            {"stem": "bsb_mud_squelch", "delay_s": 0.07, "dur_s": 0.45, "speed": 0.94, "gain_db": -3.5, "lp_hz": 3400},
            {"stem": "cmb_snort", "delay_s": 0.04, "dur_s": 0.38, "speed": 0.76, "gain_db": -4.0},
        ],
    ),
    (
        "mimic_defeat", "Mimic: Coffer Defeat Collapse", "mimic",
        "Shattering iron hinges, wet collapsing gullet, and heavy wooden-iron carcass fall.",
        None, "vault_ir", 0.30,
        [
            {"stem": "bsb_iron_chain", "dur_s": 0.85, "speed": 0.74, "gain_db": -2.5, "hp_hz": 180, "fade_out_ms": 160},
            {"stem": "bsb_mud_squelch", "delay_s": 0.14, "dur_s": 0.75, "speed": 0.68, "gain_db": -2.0, "lp_hz": 2400},
            {"stem": "cmb_voice_0", "delay_s": 0.06, "dur_s": 0.90, "speed": 0.56, "gain_db": -3.0, "lp_hz": 1400, "fade_out_ms": 200, "drive": 1.35},
            {"stem": "thud", "delay_s": 0.32, "dur_s": 0.55, "speed": 0.62, "gain_db": -1.5, "lp_hz": 600, "drive": 1.3},
        ],
    ),
    (
        "doppelganger_whisper", "Doppelganger: Mirror Whisper", "doppelganger",
        "Uncanny reversed and forward layered human breath with glass harmonic resonance.",
        None, "vault_ir", 0.40,
        [
            {"stem": "breath", "dur_s": 1.25, "speed": 0.82, "reverse": True, "gain_db": -3.5, "bp_hz": (320, 4600), "fade_in_ms": 80, "fade_out_ms": 160},
            {"stem": "breath", "delay_s": 0.16, "dur_s": 1.10, "speed": 0.94, "gain_db": -4.0, "bp_hz": (400, 5200), "fade_in_ms": 60, "fade_out_ms": 180},
            {"stem": "bowed_string", "delay_s": 0.08, "dur_s": 1.15, "speed": 1.48, "gain_db": -7.5, "bp_hz": (700, 5600), "fade_in_ms": 90, "fade_out_ms": 220},
            {"stem": "cmb_voice_0", "delay_s": 0.24, "dur_s": 0.85, "speed": 1.08, "reverse": True, "gain_db": -6.5, "bp_hz": (300, 3400)},
        ],
    ),
    (
        "doppelganger_mirror_strike", "Doppelganger: Mirror Strike", "doppelganger",
        "Razor silver-blade ring, crystalline glass crack, and reversed breath slash.",
        None, "cage_ir", 0.26,
        [
            {"stem": "bsb_blade_scrape", "dur_s": 0.48, "speed": 1.26, "gain_db": -1.5, "hp_hz": 650},
            {"stem": "bsb_knife_ping", "delay_s": 0.06, "dur_s": 0.62, "speed": 1.18, "gain_db": -1.0, "hp_hz": 900, "fade_out_ms": 150},
            {"stem": "pane", "delay_s": 0.08, "dur_s": 0.48, "speed": 1.12, "gain_db": -3.0, "hp_hz": 800},
            {"stem": "breath", "delay_s": 0.0, "dur_s": 0.35, "speed": 1.45, "reverse": True, "gain_db": -6.0, "hp_hz": 600},
        ],
    ),
    (
        "doppelganger_shatter", "Doppelganger: Obsidian Shatter", "doppelganger",
        "Catastrophic mirror glass explosion, ringing metallic shards, and fading reversed gasp.",
        None, "vault_ir", 0.36,
        [
            {"stem": "bsb_glass_shatter", "dur_s": 0.95, "speed": 0.96, "gain_db": 0.0, "hp_hz": 320, "fade_out_ms": 180, "drive": 1.25},
            {"stem": "bsb_glass_shatter", "delay_s": 0.09, "dur_s": 0.85, "speed": 1.24, "gain_db": -3.5, "hp_hz": 850, "fade_out_ms": 180},
            {"stem": "bsb_knife_ping", "delay_s": 0.04, "dur_s": 0.80, "speed": 0.78, "gain_db": -4.0, "hp_hz": 600, "fade_out_ms": 200},
            {"stem": "breath", "delay_s": 0.12, "dur_s": 0.75, "speed": 0.68, "reverse": True, "gain_db": -6.5, "bp_hz": (280, 3200), "fade_out_ms": 200},
        ],
    ),

    # --- Combat Anatomy & Horror States (6 cues) ---
    (
        "enemy_tackle_scuff", "Enemy: Tackle Scuff", "anatomy",
        "Heavy gravel-stone slide, leather boot stomp, and strained vocal lunge effort.",
        None, "vault_ir", 0.20,
        [
            {"stem": "cmb_gravel_1", "dur_s": 0.55, "speed": 0.90, "gain_db": -2.0, "hp_hz": 200, "fade_out_ms": 110},
            {"stem": "cmb_boots_leather_jump_01", "delay_s": 0.04, "dur_s": 0.42, "speed": 0.84, "gain_db": -1.0, "lp_hz": 2200, "drive": 1.3},
            {"stem": "effort", "delay_s": 0.02, "dur_s": 0.40, "speed": 0.80, "gain_db": -4.0, "bp_hz": (180, 2600)},
            {"stem": "grit1", "delay_s": 0.12, "dur_s": 0.42, "speed": 1.05, "gain_db": -5.5, "hp_hz": 500},
        ],
    ),
    (
        "enemy_stagger_open", "Enemy: Stagger Guard Break", "anatomy",
        "Heavy iron-and-bone guard collapse, dull hammer thump, and ragged recoil gasp.",
        None, "vault_ir", 0.26,
        [
            {"stem": "cmb_hammer_2", "dur_s": 0.50, "speed": 0.76, "gain_db": 0.0, "lp_hz": 1800, "drive": 1.35},
            {"stem": "clank", "delay_s": 0.03, "dur_s": 0.55, "speed": 0.78, "gain_db": -2.5, "hp_hz": 260, "fade_out_ms": 140},
            {"stem": "cmb_throat", "delay_s": 0.10, "dur_s": 0.55, "speed": 0.72, "gain_db": -4.0, "bp_hz": (180, 2400)},
        ],
    ),
    (
        "arterial_rupture", "Anatomy: Arterial Rupture", "anatomy",
        "Visceral wet flesh tear, pressurized mud/ichor spray, and sharp bone-cartilage snap.",
        None, "vault_ir", 0.20,
        [
            {"stem": "bsb_mud_squelch", "dur_s": 0.58, "speed": 0.92, "gain_db": 0.0, "lp_hz": 4200, "drive": 1.35},
            {"stem": "cmb_saliva", "delay_s": 0.04, "dur_s": 0.52, "speed": 1.15, "gain_db": -2.0, "hp_hz": 350},
            {"stem": "bsb_twig_snap", "delay_s": 0.02, "dur_s": 0.30, "speed": 0.88, "gain_db": -2.5, "drive": 1.3},
            {"stem": "bsb_steam_hiss", "delay_s": 0.08, "dur_s": 0.40, "speed": 0.76, "gain_db": -7.0, "bp_hz": (600, 3800), "fade_out_ms": 120},
        ],
    ),
    (
        "bone_splinter_break", "Anatomy: Bone Splinter Break", "anatomy",
        "Layered dry twig-and-jaw fractures with deep sub-thud and crumbling grit.",
        None, "cage_ir", 0.20,
        [
            {"stem": "bsb_twig_snap", "dur_s": 0.42, "speed": 0.74, "gain_db": 0.5, "drive": 1.4},
            {"stem": "bsb_twig_snap", "delay_s": 0.045, "dur_s": 0.35, "speed": 1.16, "gain_db": -2.0, "hp_hz": 500},
            {"stem": "cmb_jaw0", "delay_s": 0.02, "dur_s": 0.38, "speed": 0.88, "gain_db": -3.0},
            {"stem": "thud", "delay_s": 0.01, "dur_s": 0.34, "speed": 0.80, "gain_db": -3.5, "lp_hz": 700},
        ],
    ),
    (
        "weakpoint_expose_pulse", "Anatomy: Weakpoint Expose Pulse", "anatomy",
        "Eerie taut bowed-string harmonic swell, reversed breath intake, and hollow chime.",
        None, "vault_ir", 0.36,
        [
            {"stem": "bowed_string", "dur_s": 0.95, "speed": 1.18, "gain_db": -2.5, "bp_hz": (320, 4400), "fade_in_ms": 70, "fade_out_ms": 180},
            {"stem": "breath", "delay_s": 0.0, "dur_s": 0.75, "speed": 0.90, "reverse": True, "gain_db": -4.5, "bp_hz": (380, 3800), "fade_in_ms": 60, "fade_out_ms": 120},
            {"stem": "church_bell_kgeshev", "delay_s": 0.14, "dur_s": 0.85, "speed": 1.65, "gain_db": -7.0, "hp_hz": 600, "fade_in_ms": 30, "fade_out_ms": 220},
        ],
    ),
    (
        "enemy_defeat_collapse", "Enemy: Defeat Carcass Collapse", "anatomy",
        "Final ragged vocal exhale, heavy body-weight floor thud, and settling iron gear.",
        None, "vault_ir", 0.30,
        [
            {"stem": "cmb_voice_0", "dur_s": 0.95, "speed": 0.62, "gain_db": -2.5, "lp_hz": 1600, "fade_out_ms": 220, "drive": 1.3},
            {"stem": "thud", "delay_s": 0.28, "dur_s": 0.58, "speed": 0.60, "gain_db": 0.0, "lp_hz": 580, "drive": 1.4},
            {"stem": "cmb_mud_steps_01", "delay_s": 0.32, "dur_s": 0.55, "speed": 0.75, "gain_db": -3.5, "lp_hz": 2200},
            {"stem": "bsb_iron_chain", "delay_s": 0.36, "dur_s": 0.68, "speed": 0.86, "gain_db": -5.5, "hp_hz": 300, "fade_out_ms": 180},
        ],
    ),
]


def main():
    WAV_DIR.mkdir(parents=True, exist_ok=True)
    RENDER_DIR.mkdir(parents=True, exist_ok=True)

    manifest_cues = []
    cue_sources = {}
    reel_clips = []
    sheet_entries = []

    for cid, name, subgroup, desc, legacy_ref, ir_name, ir_wet, layers in CUES:
        sig, stems_used = dk.layer_stems(layers)
        if ir_name and ir_wet > 0:
            sig = dk.convolve_ir(sig, ir_name=ir_name, wet=ir_wet, tail_s=0.55)
            stems_used = sorted(set(stems_used + [ir_name]))
        sig = dk.highpass(sig, 28.0, order=2)
        sig = dk.fade(sig, in_ms=3.0, out_ms=25.0)

        wav_path = WAV_DIR / f"{cid}.wav"
        meta = dk.export_wav48(sig, wav_path, sources_used=stems_used, target_dbfs=-1.5)
        print(f"[sfx-enemies] {cid:28s} | {meta['duration_s']:5.2f}s | pk {meta['peak_dbfs']:5.1f} dB | rms {meta['rms_dbfs']:5.1f} dB | stems={len(stems_used)}")

        manifest_cues.append({
            "id": cid,
            "name": name,
            "bank": "enemies_and_horror",
            "subgroup": subgroup,
            "wav": f"wav/{cid}.wav",
            "duration_s": meta["duration_s"],
            "sample_rate": meta["sample_rate"],
            "channels": meta["channels"],
            "peak_dbfs": meta["peak_dbfs"],
            "rms_dbfs": meta["rms_dbfs"],
            "loop": False,
            "legacy_wav": legacy_ref,
            "sources": stems_used,
            "description": desc,
        })
        cue_sources[cid] = {
            "wav": f"wav/{cid}.wav",
            "stems": stems_used,
            "ir": ir_name,
            "description": desc,
        }
        reel_clips.append((wav_path, 0.35))
        sheet_entries.append((cid, wav_path))

    # Export curated 48 kHz mono FLAC rehearsal reel
    dk.export_reel_flac(reel_clips, REEL_PATH)
    print(f"[sfx-enemies] Exported rehearsal reel: {REEL_PATH}")

    # Render dark-theme waveform + STFT spectrogram QA sheet (4 cols x 6 rows = 24 cues)
    spec_path = RENDER_DIR / "enemies_spectrogram.png"
    dk.render_waveform_sheet(
        sheet_entries,
        spec_path,
        title="VESPER OSSUARY 48KHZ REAL-SAMPLE SFX - ENEMIES, NIGHT STUDIES & HORROR (24 CUES)",
        cols=4,
        cell_size=(400, 145),
    )
    print(f"[sfx-enemies] Rendered spectrogram sheet: {spec_path}")

    brain_out = Path("/home/blux/.gemini/antigravity-cli/brain/3498f3f9-a569-45d9-8cfe-48b0faa94c4e/sfx_enemies_sheet.png")
    brain_out.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(spec_path, brain_out)
    print(f"[sfx-enemies] Copied spectrogram sheet to {brain_out}")

    manifest = {
        "bank_id": "enemies_and_horror",
        "title": "Enemies, Night Studies & Horror States (48 kHz Real-Sample)",
        "sample_rate": dk.SR,
        "channels": 1,
        "reel": "reel_enemies_horror.flac",
        "spectrogram": "renders/enemies_spectrogram.png",
        "cue_sources": "cue-sources.json",
        "cues": manifest_cues,
    }
    MANIFEST_PATH.write_text(json.dumps(manifest, indent=2) + "\n")
    SOURCES_PATH.write_text(json.dumps(cue_sources, indent=2) + "\n")
    print(f"[sfx-enemies] Wrote {MANIFEST_PATH} and {SOURCES_PATH} ({len(manifest_cues)} cues)")


if __name__ == "__main__":
    main()
