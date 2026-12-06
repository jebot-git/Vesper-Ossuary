"""Stage 2 Real-Sample SFX Redesign — Environments, Six Night Studies Beds & Dungeon Fixtures.

Owns: prototypes/sfx_redesign/environments_and_studies/
STRICT RULE: 100% real recorded CC0/MIT stems & measured acoustic IRs via dsp_kit.py.
ZERO oscillator synthesis.

Generates:
  - 18 mono 48 kHz PCM16 WAVs in wav/
    * 6 seamless 8.0 s Study atmospheric beds (peak -13.8 dBFS, click-free loops)
    * 6 distant Study architectural one-shots (convolved with vault_ir / yard_ir)
    * 6 core dungeon fixtures (gate, lift start/dock, thunder, ward bell, descent chime)
  - manifest.json + cue-sources.json (verified against sources/CREDITS.json)
  - reel_environments.flac (curated showcase reel)
  - renders/environments_spectrogram.png (copied to brain artifact dir)
"""

from __future__ import annotations

import json
import math
import shutil
import sys
import wave
from pathlib import Path

import numpy as np

SCRIPT_DIR = Path(__file__).resolve().parent
ROOT_SFX = SCRIPT_DIR.parent
if str(ROOT_SFX) not in sys.path:
    sys.path.insert(0, str(ROOT_SFX))

import dsp_kit as dk

WAV_DIR = SCRIPT_DIR / "wav"
RENDER_DIR = SCRIPT_DIR / "renders"
CREDITS_PATH = ROOT_SFX / "sources" / "CREDITS.json"
BRAIN_SHOT = Path("/home/blux/.gemini/antigravity-cli/brain/e59b3097-4f5e-42cc-b7a6-d5d6b7af5e19/sfx_environments_sheet.png")


def _tile_for_bed(layers: list[dict], dur_s: float = 8.0, xfade_ms: float = 800.0,
                  post_ir: str | None = None, post_ir_wet: float = 0.0) -> tuple[np.ndarray, list[str]]:
    """Layer real ambient stems to length dur_s + 1.2s, optionally convolve with a real IR,
    and fold into a click-free equal-power seamless loop of exact length dur_s."""
    mix, sources = dk.layer_stems(layers, total_dur_s=dur_s + 1.4)
    if post_ir and post_ir_wet > 0.0:
        mix = dk.convolve_ir(mix, ir_name=post_ir, wet=post_ir_wet, tail_s=0.9)
        sources = sorted(set(sources) | {post_ir})
    # Trim initial IR ramp-in (first 0.35 s) so steady-state ambience loops seamlessly
    skip = int(round(0.35 * dk.SR))
    steady = mix[skip:] if len(mix) > skip + int(dur_s * dk.SR) else mix
    looped = dk.make_seamless_loop(steady, dur_s=dur_s, xfade_ms=xfade_ms)
    return looped, sources


# ============================================================================
# 1. SIX SEAMLESS 8-SECOND STUDY ATMOSPHERIC BEDS (peak -13.8 dBFS)
# ============================================================================

def build_bed_01_caisson():
    """Study 01 — The Ninth Caisson: drowned Victorian pressure works."""
    return _tile_for_bed([
        {"stem": "boiler", "start_s": 0.4, "dur_s": 9.4, "speed": 0.72, "lp_hz": 420, "hp_hz": 32, "gain_db": -1.5, "drive": 1.15},
        {"stem": "water", "start_s": 0.2, "dur_s": 9.4, "speed": 0.92, "bp_hz": (85, 1650), "gain_db": -5.5},
        {"stem": "drips", "start_s": 0.5, "dur_s": 9.2, "speed": 0.96, "hp_hz": 380, "lp_hz": 6800, "gain_db": -7.5, "ir": "vault_ir", "ir_wet": 0.42},
        {"stem": "bsb_steam_hiss", "start_s": 0.1, "dur_s": 4.1, "delay_s": 0.5, "speed": 0.62, "bp_hz": (320, 2200), "gain_db": -14.5, "fade_in_ms": 400, "fade_out_ms": 500},
        {"stem": "bsb_steam_hiss", "start_s": 0.3, "dur_s": 4.0, "delay_s": 4.4, "speed": 0.58, "bp_hz": (280, 1950), "gain_db": -15.5, "fade_in_ms": 450, "fade_out_ms": 500},
    ], dur_s=8.0, xfade_ms=800.0)


def build_bed_02_meridian():
    """Study 02 — Meridian of Needles: polar magnetic observatory."""
    return _tile_for_bed([
        {"stem": "wind", "start_s": 0.3, "dur_s": 9.4, "speed": 0.88, "bp_hz": (110, 3400), "gain_db": -1.0},
        {"stem": "bowed_string", "start_s": 0.05, "dur_s": 1.25, "delay_s": 0.2, "speed": 0.44, "lp_hz": 920, "hp_hz": 70, "gain_db": -10.5, "fade_in_ms": 380, "fade_out_ms": 480, "ir": "yard_ir", "ir_wet": 0.48},
        {"stem": "bowed_string", "start_s": 0.08, "dur_s": 1.22, "delay_s": 4.1, "speed": 0.40, "lp_hz": 820, "hp_hz": 65, "gain_db": -11.5, "fade_in_ms": 420, "fade_out_ms": 520, "ir": "yard_ir", "ir_wet": 0.48},
        {"stem": "flue", "start_s": 0.4, "dur_s": 9.2, "speed": 1.04, "hp_hz": 480, "lp_hz": 5800, "gain_db": -8.5, "ir": "yard_ir", "ir_wet": 0.28},
    ], dur_s=8.0, xfade_ms=800.0)


def build_bed_03_orchard():
    """Study 03 — Orchard of the Second Mouth: walled Victorian citrus glasshouse."""
    return _tile_for_bed([
        {"stem": "rain", "start_s": 0.3, "dur_s": 9.4, "speed": 0.96, "hp_hz": 140, "lp_hz": 8500, "gain_db": -2.0},
        {"stem": "leaves", "start_s": 0.2, "dur_s": 9.4, "speed": 0.92, "bp_hz": (260, 5200), "gain_db": -4.5},
        {"stem": "drips", "start_s": 0.8, "dur_s": 9.0, "speed": 1.02, "hp_hz": 420, "gain_db": -9.0, "ir": "yard_ir", "ir_wet": 0.35},
        {"stem": "bsb_mud_squelch", "start_s": 0.5, "dur_s": 8.8, "speed": 0.78, "lp_hz": 720, "hp_hz": 90, "gain_db": -15.0},
    ], dur_s=8.0, xfade_ms=800.0)


def build_bed_04_glaze():
    """Study 04 — The Glaze Debt: nocturnal saint-firing kiln."""
    return _tile_for_bed([
        {"stem": "fire", "start_s": 0.2, "dur_s": 9.4, "speed": 0.96, "hp_hz": 140, "lp_hz": 9200, "gain_db": -1.5, "drive": 1.18},
        {"stem": "boiler", "start_s": 0.5, "dur_s": 9.2, "speed": 0.82, "lp_hz": 310, "hp_hz": 34, "gain_db": -2.5, "drive": 1.15},
        {"stem": "flue", "start_s": 0.3, "dur_s": 9.3, "speed": 0.94, "bp_hz": (220, 4800), "gain_db": -5.5, "ir": "vault_ir", "ir_wet": 0.36},
    ], dur_s=8.0, xfade_ms=800.0)


def build_bed_05_velvet():
    """Study 05 — The Velvet Sleep: Edwardian sleep theatre."""
    return _tile_for_bed([
        {"stem": "wind", "start_s": 0.5, "dur_s": 9.2, "speed": 0.68, "lp_hz": 640, "hp_hz": 40, "gain_db": -2.5},
        {"stem": "bowed_string", "start_s": 0.05, "dur_s": 1.25, "delay_s": 0.1, "speed": 0.36, "bp_hz": (85, 1050), "gain_db": -9.5, "fade_in_ms": 450, "fade_out_ms": 550, "ir": "vault_ir", "ir_wet": 0.55},
        {"stem": "bowed_string", "start_s": 0.06, "dur_s": 1.24, "delay_s": 4.3, "speed": 0.33, "bp_hz": (80, 960), "gain_db": -10.5, "fade_in_ms": 450, "fade_out_ms": 550, "ir": "vault_ir", "ir_wet": 0.55},
        {"stem": "leaves", "start_s": 0.6, "dur_s": 9.0, "speed": 0.72, "bp_hz": (180, 2400), "gain_db": -10.5},
        {"stem": "brush", "start_s": 0.0, "dur_s": 0.52, "delay_s": 2.4, "speed": 0.55, "lp_hz": 1800, "gain_db": -13.0, "fade_in_ms": 120, "fade_out_ms": 180, "ir": "vault_ir", "ir_wet": 0.45},
    ], dur_s=8.0, xfade_ms=800.0)


def build_bed_06_carbon():
    """Study 06 — The Carbon Parish: nocturnal iron printing parish."""
    return _tile_for_bed([
        {"stem": "boiler", "start_s": 0.2, "dur_s": 9.4, "speed": 0.92, "bp_hz": (55, 680), "gain_db": -2.0, "drive": 1.20},
        {"stem": "flue", "start_s": 0.6, "dur_s": 9.0, "speed": 1.06, "hp_hz": 340, "lp_hz": 6200, "gain_db": -6.0, "ir": "cage_ir", "ir_wet": 0.35},
        {"stem": "bsb_paper_rustle", "start_s": 0.05, "dur_s": 2.1, "delay_s": 0.6, "speed": 0.86, "bp_hz": (550, 5600), "gain_db": -12.0, "fade_in_ms": 160, "fade_out_ms": 220, "ir": "cage_ir", "ir_wet": 0.35},
        {"stem": "bsb_paper_rustle", "start_s": 0.1, "dur_s": 2.0, "delay_s": 4.6, "speed": 0.80, "bp_hz": (500, 5200), "gain_db": -12.5, "fade_in_ms": 180, "fade_out_ms": 240, "ir": "cage_ir", "ir_wet": 0.35},
    ], dur_s=8.0, xfade_ms=800.0)


# ============================================================================
# 2. SIX STUDY ARCHITECTURAL DISTANT ONE-SHOTS (vault_ir / yard_ir depth)
# ============================================================================

def build_arch_01_caisson_valve():
    """Distant pressure relief valve turn & steam purge in flooded vault."""
    sig, src = dk.layer_stems([
        {"stem": "bsb_barn_lock", "delay_s": 0.0, "dur_s": 0.85, "speed": 0.82, "trim_db": -36, "lp_hz": 3200, "gain_db": -3.0},
        {"stem": "bsb_steam_hiss", "delay_s": 0.18, "dur_s": 2.1, "speed": 0.85, "bp_hz": (220, 4800), "gain_db": -1.5, "fade_in_ms": 45, "fade_out_ms": 380},
        {"stem": "clank", "delay_s": 0.12, "dur_s": 0.65, "speed": 0.76, "lp_hz": 2800, "gain_db": -5.5},
    ], total_dur_s=2.65)
    sig = dk.convolve_ir(sig, ir_name="vault_ir", wet=0.45, predelay_ms=14.0, tail_s=1.1)
    sig = dk.fade(sig, in_ms=6.0, out_ms=140.0)
    return sig, sorted(set(src) | {"vault_ir"})


def build_arch_02_meridian_cable():
    """Distant polar guy-wire magnetic tension groan & cold snap."""
    sig, src = dk.layer_stems([
        {"stem": "bowed_string", "delay_s": 0.0, "dur_s": 1.32, "speed": 0.52, "bp_hz": (110, 2600), "gain_db": -2.0, "fade_in_ms": 120, "fade_out_ms": 260},
        {"stem": "gate_metal", "delay_s": 0.25, "dur_s": 0.68, "speed": 0.58, "bp_hz": (180, 3200), "gain_db": -3.5, "fade_in_ms": 60, "fade_out_ms": 180},
        {"stem": "bsb_knife_ping", "delay_s": 0.92, "dur_s": 0.95, "speed": 0.88, "trim_db": -38, "hp_hz": 450, "gain_db": -4.5},
    ], total_dur_s=2.4)
    sig = dk.convolve_ir(sig, ir_name="yard_ir", wet=0.48, predelay_ms=18.0, tail_s=0.95)
    sig = dk.fade(sig, in_ms=8.0, out_ms=140.0)
    return sig, sorted(set(src) | {"yard_ir"})


def build_arch_03_orchard_glass():
    """Distant conservatory glazing stress fracture & settling shards."""
    sig, src = dk.layer_stems([
        {"stem": "pane", "delay_s": 0.0, "speed": 0.92, "trim_db": -36, "gain_db": -4.0},
        {"stem": "bsb_glass_shatter", "delay_s": 0.14, "dur_s": 1.35, "speed": 0.92, "trim_db": -38, "hp_hz": 320, "gain_db": -1.5},
        {"stem": "bsb_bottle_clink", "start_s": 0.4, "delay_s": 0.55, "dur_s": 0.85, "speed": 1.08, "hp_hz": 500, "gain_db": -6.5},
        {"stem": "leaves", "start_s": 1.2, "delay_s": 0.05, "dur_s": 1.6, "bp_hz": (400, 5000), "gain_db": -11.0, "fade_in_ms": 80, "fade_out_ms": 260},
    ], total_dur_s=2.1)
    sig = dk.convolve_ir(sig, ir_name="yard_ir", wet=0.42, predelay_ms=12.0, tail_s=0.90)
    sig = dk.fade(sig, in_ms=5.0, out_ms=120.0)
    return sig, sorted(set(src) | {"yard_ir"})


def build_arch_04_glaze_kiln_crack():
    """Distant cooling sagger porcelain craze fracture & kiln-brick shift."""
    sig, src = dk.layer_stems([
        {"stem": "bsb_twig_snap", "start_s": 0.2, "delay_s": 0.0, "dur_s": 0.85, "speed": 1.15, "trim_db": -34, "hp_hz": 300, "gain_db": -2.0},
        {"stem": "bsb_glass_shatter", "delay_s": 0.06, "dur_s": 0.95, "speed": 1.18, "trim_db": -38, "bp_hz": (900, 8800), "gain_db": -3.5},
        {"stem": "thud", "delay_s": 0.08, "speed": 0.72, "trim_db": -36, "lp_hz": 520, "gain_db": -4.0},
        {"stem": "flue", "start_s": 2.0, "delay_s": 0.12, "dur_s": 1.8, "bp_hz": (380, 4600), "gain_db": -7.5, "fade_in_ms": 40, "fade_out_ms": 300},
    ], total_dur_s=2.2)
    sig = dk.convolve_ir(sig, ir_name="vault_ir", wet=0.46, predelay_ms=15.0, tail_s=1.05)
    sig = dk.fade(sig, in_ms=4.0, out_ms=140.0)
    return sig, sorted(set(src) | {"vault_ir"})


def build_arch_05_velvet_pulley():
    """Distant theatre fly-rigging wooden pulley groan & counterweight ratchet."""
    sig, src = dk.layer_stems([
        {"stem": "bsb_barn_creak", "start_s": 0.4, "delay_s": 0.0, "dur_s": 1.85, "speed": 0.84, "trim_db": -36, "bp_hz": (140, 3600), "gain_db": -1.5, "fade_in_ms": 40, "fade_out_ms": 220},
        {"stem": "catch", "start_s": 0.1, "delay_s": 0.55, "dur_s": 1.1, "speed": 0.82, "hp_hz": 280, "lp_hz": 4400, "gain_db": -5.5},
        {"stem": "brush", "delay_s": 0.25, "speed": 0.65, "lp_hz": 2200, "gain_db": -9.0, "fade_in_ms": 80, "fade_out_ms": 180},
    ], total_dur_s=2.3)
    sig = dk.convolve_ir(sig, ir_name="vault_ir", wet=0.44, predelay_ms=16.0, tail_s=1.0)
    sig = dk.fade(sig, in_ms=6.0, out_ms=140.0)
    return sig, sorted(set(src) | {"vault_ir"})


def build_arch_06_carbon_press():
    """Distant iron platen press impact, chase lock & crisp folio slap."""
    sig, src = dk.layer_stems([
        {"stem": "thud", "delay_s": 0.0, "speed": 0.78, "trim_db": -36, "lp_hz": 750, "gain_db": -1.0, "drive": 1.25},
        {"stem": "clank", "delay_s": 0.03, "speed": 0.90, "trim_db": -36, "bp_hz": (240, 5200), "gain_db": -2.5},
        {"stem": "bsb_paper_rustle", "start_s": 0.05, "delay_s": 0.18, "dur_s": 0.75, "speed": 1.12, "hp_hz": 550, "gain_db": -5.5},
        {"stem": "bsb_iron_chain", "delay_s": 0.28, "dur_s": 1.15, "speed": 0.94, "trim_db": -38, "lp_hz": 4800, "gain_db": -6.5},
    ], total_dur_s=2.0)
    sig = dk.convolve_ir(sig, ir_name="vault_ir", wet=0.42, predelay_ms=14.0, tail_s=0.95)
    sig = dk.fade(sig, in_ms=4.0, out_ms=130.0)
    return sig, sorted(set(src) | {"vault_ir"})


# ============================================================================
# 3. SIX CORE DUNGEON FIXTURES (peak -1.5 dBFS)
# ============================================================================

def build_gate_heavy_iron():
    """Threshold heavy iron gate: drawbolt release -> dark hinge scrape -> chain settle."""
    sig, src = dk.layer_stems([
        {"stem": "bsb_barn_lock", "delay_s": 0.0, "dur_s": 0.55, "speed": 0.96, "trim_db": -36, "gain_db": -1.5},
        {"stem": "gate_metal", "delay_s": 0.26, "dur_s": 0.70, "speed": 0.78, "bp_hz": (110, 4800), "gain_db": -0.5, "drive": 1.2},
        {"stem": "bsb_iron_chain", "delay_s": 0.42, "dur_s": 1.05, "speed": 0.88, "trim_db": -36, "gain_db": -4.5},
        {"stem": "thud", "delay_s": 1.08, "speed": 0.82, "trim_db": -36, "lp_hz": 680, "gain_db": -2.0},
    ], total_dur_s=1.85)
    sig = dk.convolve_ir(sig, ir_name="vault_ir", wet=0.28, predelay_ms=8.0, tail_s=0.75)
    sig = dk.fade(sig, in_ms=3.0, out_ms=90.0)
    return sig, sorted(set(src) | {"vault_ir"})


def build_lift_ratchet_start():
    """Pump cage departure: accelerating ratchet teeth + chain pull + boiler engage."""
    sig, src = dk.layer_stems([
        {"stem": "catch", "start_s": 0.0, "delay_s": 0.0, "dur_s": 0.65, "speed": 0.85, "trim_db": -36, "gain_db": -2.0},
        {"stem": "catch", "start_s": 0.3, "delay_s": 0.48, "dur_s": 0.65, "speed": 1.06, "gain_db": -1.5},
        {"stem": "catch", "start_s": 0.6, "delay_s": 0.92, "dur_s": 0.75, "speed": 1.28, "gain_db": -1.0},
        {"stem": "bsb_iron_chain", "delay_s": 0.15, "dur_s": 1.45, "speed": 0.92, "trim_db": -38, "gain_db": -5.5},
        {"stem": "boiler", "start_s": 1.0, "delay_s": 0.25, "dur_s": 1.65, "speed": 0.85, "lp_hz": 380, "gain_db": -5.0, "fade_in_ms": 220, "fade_out_ms": 260},
    ], total_dur_s=2.0)
    sig = dk.convolve_ir(sig, ir_name="cage_ir", wet=0.30, predelay_ms=4.0, tail_s=0.45)
    sig = dk.fade(sig, in_ms=4.0, out_ms=100.0)
    return sig, sorted(set(src) | {"cage_ir"})


def build_lift_cage_dock():
    """Pump cage landing stop: three slowing contacts resolving into heavy lock seat."""
    sig, src = dk.layer_stems([
        {"stem": "clank", "delay_s": 0.0, "dur_s": 0.30, "speed": 1.12, "trim_db": -36, "gain_db": -4.0},
        {"stem": "clank", "delay_s": 0.24, "dur_s": 0.34, "speed": 0.96, "trim_db": -36, "gain_db": -2.5},
        {"stem": "clank", "delay_s": 0.56, "dur_s": 0.42, "speed": 0.80, "trim_db": -36, "gain_db": -1.5},
        {"stem": "thud", "delay_s": 0.88, "speed": 0.76, "trim_db": -36, "lp_hz": 640, "gain_db": 0.0, "drive": 1.25},
        {"stem": "bsb_barn_lock", "delay_s": 0.92, "dur_s": 0.65, "speed": 0.92, "trim_db": -36, "gain_db": -2.5},
    ], total_dur_s=1.85)
    sig = dk.convolve_ir(sig, ir_name="cage_ir", wet=0.32, predelay_ms=5.0, tail_s=0.45)
    sig = dk.fade(sig, in_ms=3.0, out_ms=100.0)
    return sig, sorted(set(src) | {"cage_ir"})


def build_storm_thunder_crack():
    """Storm flash thunder: distant air developing into 0.57 s crack + sub weight."""
    sig, src = dk.layer_stems([
        {"stem": "thunder", "start_s": 0.0, "delay_s": 0.0, "dur_s": 4.9, "speed": 1.0, "hp_hz": 28, "gain_db": 0.0, "drive": 1.12},
        {"stem": "cmb_cannon_1", "delay_s": 0.55, "speed": 0.62, "trim_db": -36, "lp_hz": 260, "hp_hz": 30, "gain_db": -5.5},
    ], total_dur_s=5.0)
    sig = dk.convolve_ir(sig, ir_name="yard_ir", wet=0.35, predelay_ms=10.0, tail_s=1.05)
    sig = dk.fade(sig, in_ms=15.0, out_ms=260.0)
    return sig, sorted(set(src) | {"yard_ir"})


def build_ward_bell_toll():
    """Last Round ward bell: single close church bell strike + deep bronze undertone."""
    sig, src = dk.layer_stems([
        {"stem": "church_bell_kgeshev", "start_s": 0.0, "delay_s": 0.0, "dur_s": 4.2, "speed": 1.0, "trim_db": -40, "gain_db": 0.0},
        {"stem": "bsb_gong_strike", "start_s": 0.0, "delay_s": 0.02, "dur_s": 4.1, "speed": 0.78, "trim_db": -40, "lp_hz": 980, "gain_db": -10.5},
    ], total_dur_s=4.3)
    sig = dk.convolve_ir(sig, ir_name="vault_ir", wet=0.22, predelay_ms=10.0, tail_s=1.1)
    sig = dk.fade(sig, in_ms=2.0, out_ms=220.0)
    return sig, sorted(set(src) | {"vault_ir"})


def build_descent_complete_chime():
    """Final arch completion: three spaced ascending bronze bell pitches over gong shimmer."""
    sig, src = dk.layer_stems([
        {"stem": "church_bell_sardin", "start_s": 0.0, "delay_s": 0.0, "dur_s": 2.4, "speed": 0.84, "trim_db": -38, "gain_db": -2.0},
        {"stem": "church_bell_kgeshev", "start_s": 0.0, "delay_s": 0.58, "dur_s": 2.6, "speed": 1.00, "trim_db": -38, "gain_db": -1.5},
        {"stem": "church_bell_kgeshev", "start_s": 0.0, "delay_s": 1.18, "dur_s": 3.0, "speed": 1.19, "trim_db": -38, "gain_db": 0.0},
        {"stem": "bsb_gong_strike", "start_s": 0.0, "delay_s": 0.05, "dur_s": 3.8, "speed": 0.92, "trim_db": -40, "bp_hz": (160, 1800), "gain_db": -13.0},
    ], total_dur_s=4.4)
    sig = dk.convolve_ir(sig, ir_name="vault_ir", wet=0.38, predelay_ms=12.0, tail_s=1.2)
    sig = dk.fade(sig, in_ms=4.0, out_ms=280.0)
    return sig, sorted(set(src) | {"vault_ir"})


CUE_SPECS = [
    # 6 Seamless 8-second Study Atmospheric Beds
    {"id": "bed_01_caisson", "group": "study_bed", "study": "01_the_ninth_caisson", "loop": True, "target_dbfs": -13.8,
     "legacy": "audio/foley/district_4.wav", "desc": "Study 01 Ninth Caisson 8s seamless bed: deep boiler, submerged current, vault drips, pressure seam.", "fn": build_bed_01_caisson},
    {"id": "bed_02_meridian", "group": "study_bed", "study": "02_meridian_of_needles", "loop": True, "target_dbfs": -13.8,
     "legacy": "audio/foley/district_6.wav", "desc": "Study 02 Meridian of Needles 8s seamless bed: polar wind, slowed magnetic bowed resonance, cold flue ticks.", "fn": build_bed_02_meridian},
    {"id": "bed_03_orchard", "group": "study_bed", "study": "03_orchard_of_the_second_mouth", "loop": True, "target_dbfs": -13.8,
     "legacy": "audio/foley/district_3.wav", "desc": "Study 03 Orchard of Second Mouth 8s seamless bed: glasshouse rain, rustling leaves, yard drips, wet soil.", "fn": build_bed_03_orchard},
    {"id": "bed_04_glaze", "group": "study_bed", "study": "04_the_glaze_debt", "loop": True, "target_dbfs": -13.8,
     "legacy": "audio/foley/district_2.wav", "desc": "Study 04 Glaze Debt 8s seamless bed: kiln fire embers, furnace boiler hum, contracting ceramic flue.", "fn": build_bed_04_glaze},
    {"id": "bed_05_velvet", "group": "study_bed", "study": "05_the_velvet_sleep", "loop": True, "target_dbfs": -13.8,
     "legacy": "audio/foley/district_7.wav", "desc": "Study 05 Velvet Sleep 8s seamless bed: muffled curtain draft, distant bowed rigging tension, velvet brush.", "fn": build_bed_05_velvet},
    {"id": "bed_06_carbon", "group": "study_bed", "study": "06_the_carbon_parish", "loop": True, "target_dbfs": -13.8,
     "legacy": "audio/foley/district_5.wav", "desc": "Study 06 Carbon Parish 8s seamless bed: press-room boiler drone, dry carbon-paper rustle, iron flue ticks.", "fn": build_bed_06_carbon},

    # 6 Study Architectural Distant One-Shots
    {"id": "arch_01_caisson_valve", "group": "study_architecture", "study": "01_the_ninth_caisson", "loop": False, "target_dbfs": -2.5,
     "legacy": "audio/foley/architecture_4.wav", "desc": "Distant caisson pressure valve turn, steam purge, and bulkhead ring in vault_ir.", "fn": build_arch_01_caisson_valve},
    {"id": "arch_02_meridian_cable", "group": "study_architecture", "study": "02_meridian_of_needles", "loop": False, "target_dbfs": -2.5,
     "legacy": "audio/foley/architecture_6.wav", "desc": "Distant polar guy-wire magnetic tension groan and cold metallic snap in yard_ir.", "fn": build_arch_02_meridian_cable},
    {"id": "arch_03_orchard_glass", "group": "study_architecture", "study": "03_orchard_of_the_second_mouth", "loop": False, "target_dbfs": -2.5,
     "legacy": "audio/foley/architecture_3.wav", "desc": "Distant conservatory glasshouse pane stress crack and settling shards in yard_ir.", "fn": build_arch_03_orchard_glass},
    {"id": "arch_04_glaze_kiln_crack", "group": "study_architecture", "study": "04_the_glaze_debt", "loop": False, "target_dbfs": -2.5,
     "legacy": "audio/foley/architecture_2.wav", "desc": "Distant cooling sagger porcelain thermal craze crack and kiln-brick shift in vault_ir.", "fn": build_arch_04_glaze_kiln_crack},
    {"id": "arch_05_velvet_pulley", "group": "study_architecture", "study": "05_the_velvet_sleep", "loop": False, "target_dbfs": -2.5,
     "legacy": "audio/foley/architecture_7.wav", "desc": "Distant theatre fly-rigging wooden pulley groan, ratchet catch, and curtain drag in vault_ir.", "fn": build_arch_05_velvet_pulley},
    {"id": "arch_06_carbon_press", "group": "study_architecture", "study": "06_the_carbon_parish", "loop": False, "target_dbfs": -2.5,
     "legacy": "audio/foley/architecture_5.wav", "desc": "Distant cast-iron platen press drop, chase lock, folio slap, and chain settle in vault_ir.", "fn": build_arch_06_carbon_press},

    # 6 Core Dungeon Fixtures
    {"id": "gate_heavy_iron", "group": "dungeon_fixture", "study": "core_dungeon", "loop": False, "target_dbfs": -1.5,
     "legacy": "audio/foley/gate.wav", "desc": "Threshold heavy iron gate: drawbolt release, dark grinding hinge scrape, chain weight, and seat.", "fn": build_gate_heavy_iron},
    {"id": "lift_ratchet_start", "group": "dungeon_fixture", "study": "core_dungeon", "loop": False, "target_dbfs": -1.5,
     "legacy": "audio/foley/lift_start.wav", "desc": "Pump cage departure: accelerating ratchet teeth, chain pull, and boiler engage in cage_ir.", "fn": build_lift_ratchet_start},
    {"id": "lift_cage_dock", "group": "dungeon_fixture", "study": "core_dungeon", "loop": False, "target_dbfs": -1.5,
     "legacy": "audio/foley/lift_dock.wav", "desc": "Pump cage landing stop: three slowing iron contacts resolving into heavy bolt seat in cage_ir.", "fn": build_lift_cage_dock},
    {"id": "storm_thunder_crack", "group": "dungeon_fixture", "study": "core_dungeon", "loop": False, "target_dbfs": -1.5,
     "legacy": "audio/foley/thunder.wav", "desc": "Window lightning thunder: distant rolling air building into crisp 0.57 s crack in yard_ir.", "fn": build_storm_thunder_crack},
    {"id": "ward_bell_toll", "group": "dungeon_fixture", "study": "core_dungeon", "loop": False, "target_dbfs": -1.5,
     "legacy": "audio/ward_bell.wav", "desc": "Last Round ward bell: close recorded church bell strike with deep bronze gong undertone in vault_ir.", "fn": build_ward_bell_toll},
    {"id": "descent_complete_chime", "group": "dungeon_fixture", "study": "core_dungeon", "loop": False, "target_dbfs": -1.5,
     "legacy": "audio/foley/descent_complete.wav", "desc": "Final arch completion: three spaced ascending bronze bell strikes over gong shimmer in vault_ir.", "fn": build_descent_complete_chime},
]


def verify_wav_strict(wav_path: Path, is_loop: bool) -> dict:
    """Strict 48 kHz mono PCM16, zero-clipping, non-silent, DC offset, and loop-boundary check."""
    with wave.open(str(wav_path), "rb") as w:
        assert w.getframerate() == 48000, f"Bad SR in {wav_path}"
        assert w.getnchannels() == 1, f"Not mono: {wav_path}"
        assert w.getsampwidth() == 2, f"Not PCM16: {wav_path}"
    sig, sr = dk.read_wav(wav_path)
    assert sig.size > 0
    pk, rms = dk.measure_levels(sig)
    dc = abs(float(np.mean(sig)))
    assert pk <= -0.5, f"Clipping/too hot ({pk} dBFS) in {wav_path}"
    assert rms > -45.0, f"Too quiet ({rms} dBFS) in {wav_path}"
    assert dc < 0.005, f"DC offset too high ({dc}) in {wav_path}"

    boundary_jump = abs(float(sig[-1] - sig[0]))
    if is_loop:
        assert boundary_jump < 0.02, f"Loop boundary click ({boundary_jump:.5f}) in {wav_path}"
    return {
        "peak_dbfs": pk,
        "rms_dbfs": rms,
        "dc_offset": round(dc, 6),
        "loop_boundary_delta": round(boundary_jump, 6),
    }


def main():
    WAV_DIR.mkdir(parents=True, exist_ok=True)
    RENDER_DIR.mkdir(parents=True, exist_ok=True)

    credits = json.loads(CREDITS_PATH.read_text(encoding="utf-8"))
    valid_ids = {s["name"] for s in credits["stems"]} | {s["name"] for s in credits["impulse_responses"]}

    manifest_cues = []
    cue_sources = {}
    sheet_entries = []
    reel_clips = []

    for spec in CUE_SPECS:
        sig, sources = spec["fn"]()
        assert len(sources) >= 1, f"No real sources recorded for {spec['id']}"
        for s in sources:
            assert s in valid_ids, f"Unknown source '{s}' not in CREDITS.json"

        wav_rel = f"wav/{spec['id']}.wav"
        wav_path = SCRIPT_DIR / wav_rel
        meta = dk.export_wav48(sig, wav_path, sources_used=sources, target_dbfs=spec["target_dbfs"])
        chk = verify_wav_strict(wav_path, is_loop=spec["loop"])

        print(
            f"[WAV48] {spec['id']:25s} | {spec['group']:18s} | {meta['duration_s']:5.2f}s | "
            f"pk={chk['peak_dbfs']:6.2f} dB | rms={chk['rms_dbfs']:6.2f} dB | "
            f"jump={chk['loop_boundary_delta']:.5f} | srcs={len(sources)}"
        )

        manifest_cues.append({
            "id": spec["id"],
            "group": spec["group"],
            "study": spec["study"],
            "wav": wav_rel,
            "loop": spec["loop"],
            "duration_s": meta["duration_s"],
            "sample_rate": 48000,
            "channels": 1,
            "peak_dbfs": chk["peak_dbfs"],
            "rms_dbfs": chk["rms_dbfs"],
            "dc_offset": chk["dc_offset"],
            "loop_boundary_delta": chk["loop_boundary_delta"],
            "legacy_counterpart": spec["legacy"],
            "sources": meta["sources"],
            "description": spec["desc"],
        })
        cue_sources[spec["id"]] = {
            "wav": wav_rel,
            "loop": spec["loop"],
            "sources": meta["sources"],
            "description": spec["desc"],
        }
        sheet_entries.append((spec["id"], wav_path))

        # Curated reel: 3.5 s excerpt for 8s beds (with gentle fade), full clip for one-shots
        if spec["loop"]:
            arr, _ = dk.read_wav(wav_path)
            excerpt = dk.fade(arr[: int(3.5 * dk.SR)], in_ms=120.0, out_ms=260.0)
            # Lift bed slightly in reel so beds are comfortably audible next to one-shots
            reel_clips.append((excerpt * 2.2, 0.35))
        else:
            reel_clips.append((wav_path, 0.45))

    # Write manifest.json & cue-sources.json
    manifest = {
        "bank_id": "environments_and_studies",
        "title": "Environments, Six Night Studies Beds & Dungeon Fixtures",
        "sample_rate": 48000,
        "channels": 1,
        "format": "PCM16 WAV",
        "reel": "reel_environments.flac",
        "spectrogram_sheet": "renders/environments_spectrogram.png",
        "cue_sources": "cue-sources.json",
        "cues": manifest_cues,
    }
    (SCRIPT_DIR / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    (SCRIPT_DIR / "cue-sources.json").write_text(json.dumps(cue_sources, indent=2) + "\n", encoding="utf-8")

    # Export curated FLAC showcase reel
    reel_path = SCRIPT_DIR / "reel_environments.flac"
    dk.export_reel_flac(reel_clips, reel_path)
    print(f"[REEL] {reel_path} ({reel_path.stat().st_size / 1024:.1f} KB)")

    # Render waveform + spectrogram sheet (3 cols x 6 rows = 18 cues)
    sheet_path = RENDER_DIR / "environments_spectrogram.png"
    dk.render_waveform_sheet(
        sheet_entries,
        sheet_path,
        title="VESPER OSSUARY 48KHZ REAL-SAMPLE SFX - SIX NIGHT STUDIES BEDS, ARCHITECTURE & FIXTURES (18 CUES)",
        cols=3,
        cell_size=(440, 148),
    )
    BRAIN_SHOT.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(sheet_path, BRAIN_SHOT)
    print(f"[SHEET] {sheet_path} -> {BRAIN_SHOT}")


if __name__ == "__main__":
    main()
