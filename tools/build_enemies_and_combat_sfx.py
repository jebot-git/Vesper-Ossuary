#!/usr/bin/env python3
# /// script
# requires-python = ">=3.10"
# dependencies = [
#   "numpy",
#   "scipy",
# ]
# ///
"""Offline reproducible DSP pipeline for Vesper Ossuary enemy & remaining combat SFX.

Reads verified CC0 OpenGameArt.org recordings from:
  - ``--enemy-sources`` (default ``/tmp/vesper_oga_cc0_enemies``)
  - ``--weapon-sources`` (default ``/tmp/vesper_oga_cc0``)
plus local archived impulse responses / stems in ``audio/foley/sources/``, and renders:
  - All 24 enemy & horror cues in ``prototypes/sfx_redesign/enemies_and_horror/wav/``
  - The 8 remaining combat cues in ``prototypes/sfx_redesign/combat_weapons/wav/``
    (``crossbow_loose``, ``relic_cast``, ``contact_cast_rune``, ``intercept_catch``,
    ``riposte_return``, ``cue_block_tell``, ``cue_dodge_tell``, ``cue_volley_tell``)
    while leaving the 24 weapon/rhythm cues from ``build_combat_weapons_sfx.py`` untouched
  - Updated ``enemies_and_horror/{manifest.json,cue-sources.json}``,
    ``combat_weapons/{manifest.json,cue-sources.json}``, and
    ``prototypes/sfx_redesign/sources/CREDITS.json``
  - 48 kHz mono listening showcase reel ``review/enemy-combat-sfx.flac``
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import subprocess
import sys
import wave
from pathlib import Path
from typing import Any

import numpy as np
from scipy import signal

ROOT = Path(__file__).resolve().parents[1]
ENEMY_BANK_DIR = ROOT / "prototypes/sfx_redesign/enemies_and_horror"
ENEMY_WAV_DIR = ENEMY_BANK_DIR / "wav"
ENEMY_MANIFEST_PATH = ENEMY_BANK_DIR / "manifest.json"
ENEMY_CUE_SOURCES_PATH = ENEMY_BANK_DIR / "cue-sources.json"

COMBAT_BANK_DIR = ROOT / "prototypes/sfx_redesign/combat_weapons"
COMBAT_WAV_DIR = COMBAT_BANK_DIR / "wav"
COMBAT_MANIFEST_PATH = COMBAT_BANK_DIR / "manifest.json"
COMBAT_CUE_SOURCES_PATH = COMBAT_BANK_DIR / "cue-sources.json"

CREDITS_PATH = ROOT / "prototypes/sfx_redesign/sources/CREDITS.json"
LOCAL_FOLEY_DIR = ROOT / "audio/foley/sources"
REVIEW_REEL_PATH = ROOT / "review/enemy-combat-sfx.flac"

SR = 48000
CHANNELS = 1

# Verified OpenGameArt CC0 source registry.
# "root" is either "enemy" (/tmp/vesper_oga_cc0_enemies) or "weapon" (/tmp/vesper_oga_cc0).
OGA_STEMS: dict[str, dict[str, str]] = {
    # --- Enemy catalog (/tmp/vesper_oga_cc0_enemies) ---
    "oga_cre_roar2": {
        "root": "enemy",
        "pack": "80_cc0_creature_sfx",
        "rel": "80_cc0_creature_sfx/extracted/roar_02.ogg",
        "category": "enemy_roar_growl",
    },
    "oga_cre_monster1": {
        "root": "enemy",
        "pack": "80_cc0_creature_sfx",
        "rel": "80_cc0_creature_sfx/extracted/monster_01.ogg",
        "category": "enemy_roar_growl",
    },
    "oga_cre_grunt1": {
        "root": "enemy",
        "pack": "80_cc0_creature_sfx",
        "rel": "80_cc0_creature_sfx/extracted/grunt_01.ogg",
        "category": "enemy_hurt_stagger",
    },
    "oga_cre_hurt1": {
        "root": "enemy",
        "pack": "80_cc0_creature_sfx",
        "rel": "80_cc0_creature_sfx/extracted/hurt_01.ogg",
        "category": "enemy_hurt_stagger",
    },
    "oga_cre_scream1": {
        "root": "enemy",
        "pack": "80_cc0_creature_sfx",
        "rel": "80_cc0_creature_sfx/extracted/scream_01.ogg",
        "category": "enemy_shriek_hiss",
    },
    "oga_cre_spit1": {
        "root": "enemy",
        "pack": "80_cc0_creature_sfx",
        "rel": "80_cc0_creature_sfx/extracted/spit_01.ogg",
        "category": "enemy_wet_slime",
    },
    "oga_cre2_attack1": {
        "root": "enemy",
        "pack": "80_cc0_creature_sfx_2",
        "rel": "80_cc0_creature_sfx_2/extracted/attack_01.ogg",
        "category": "enemy_attack_vocal",
    },
    "oga_cre2_attack3": {
        "root": "enemy",
        "pack": "80_cc0_creature_sfx_2",
        "rel": "80_cc0_creature_sfx_2/extracted/attack_03.ogg",
        "category": "enemy_attack_vocal",
    },
    "oga_cre2_die2": {
        "root": "enemy",
        "pack": "80_cc0_creature_sfx_2",
        "rel": "80_cc0_creature_sfx_2/extracted/die_02.ogg",
        "category": "enemy_death_collapse",
    },
    "oga_cre2_die4": {
        "root": "enemy",
        "pack": "80_cc0_creature_sfx_2",
        "rel": "80_cc0_creature_sfx_2/extracted/die_04.ogg",
        "category": "enemy_death_collapse",
    },
    "oga_cre2_stomp1": {
        "root": "enemy",
        "pack": "80_cc0_creature_sfx_2",
        "rel": "80_cc0_creature_sfx_2/extracted/stomp_01.ogg",
        "category": "enemy_stomp_scuff",
    },
    "oga_ogre_monster8": {
        "root": "enemy",
        "pack": "monster_sound_effects_pack",
        "rel": "monster_sound_effects_pack/extracted/monster_sfx_pack/monster-8.wav",
        "category": "enemy_hurt_stagger",
    },
    "oga_wolf_monster6": {
        "root": "enemy",
        "pack": "wolf_monster_sound",
        "rel": "wolf_monster_sound/wolf_monster_6.mp3",
        "category": "enemy_canine",
    },
    "oga_insect0": {
        "root": "enemy",
        "pack": "insect_sounds",
        "rel": "insect_sounds/extracted/insect0.ogg",
        "category": "enemy_insect_chitter",
    },
    "oga_zombie16": {
        "root": "enemy",
        "pack": "zombies_sound_pack",
        "rel": "zombies_sound_pack/extracted/zombies/zombie-16.wav",
        "category": "enemy_death_collapse",
    },
    "oga_ghost_breath": {
        "root": "enemy",
        "pack": "ghost_breath",
        "rel": "ghost_breath/ghostbreath.flac",
        "category": "enemy_undead_whisper",
    },
    "oga_fupi_ghost": {
        "root": "enemy",
        "pack": "scary_high_pitched_ghost",
        "rel": "scary_high_pitched_ghost/scaryhighpitchedghost.wav",
        "category": "enemy_undead_whisper",
    },
    "oga_bones_rattle0": {
        "root": "enemy",
        "pack": "bones_rattle",
        "rel": "bones_rattle/extracted/0.ogg",
        "category": "enemy_bone_rattle",
    },
    "oga_bones_rattle3": {
        "root": "enemy",
        "pack": "bones_rattle",
        "rel": "bones_rattle/extracted/3.ogg",
        "category": "enemy_bone_rattle",
    },
    "oga_skeleton2": {
        "root": "enemy",
        "pack": "skeleton_sfx_short",
        "rel": "skeleton_sfx_short/skeleton2sfx_0.wav",
        "category": "enemy_bone_rattle",
    },
    "oga_wet_break1": {
        "root": "enemy",
        "pack": "fleshy_bone_break",
        "rel": "fleshy_bone_break/extracted/Wet Break 1.wav",
        "category": "anatomy_bone_break",
    },
    "oga_deep_break1": {
        "root": "enemy",
        "pack": "deep_bone_crack",
        "rel": "deep_bone_crack/extracted/Deep Break 1.wav",
        "category": "anatomy_bone_break",
    },
    "oga_deep_break4": {
        "root": "enemy",
        "pack": "deep_bone_crack",
        "rel": "deep_bone_crack/extracted/Deep Break 4.wav",
        "category": "anatomy_bone_break",
    },
    "oga_deep_break8": {
        "root": "enemy",
        "pack": "deep_bone_crack",
        "rel": "deep_bone_crack/extracted/Deep Break 8.wav",
        "category": "anatomy_bone_break",
    },
    "oga_ripping_meat": {
        "root": "enemy",
        "pack": "ripping_into_meat",
        "rel": "ripping_into_meat/rippingintomeat_0.mp3",
        "category": "anatomy_flesh_rupture",
    },
    "oga_slime1": {
        "root": "enemy",
        "pack": "40_cc0_water_splash_slime",
        "rel": "40_cc0_water_splash_slime/extracted/slime_01.ogg",
        "category": "enemy_wet_slime",
    },
    "oga_slime10": {
        "root": "enemy",
        "pack": "40_cc0_water_splash_slime",
        "rel": "40_cc0_water_splash_slime/extracted/slime_10.ogg",
        "category": "anatomy_flesh_rupture",
    },
    "oga_splash2": {
        "root": "enemy",
        "pack": "40_cc0_water_splash_slime",
        "rel": "40_cc0_water_splash_slime/extracted/splash_02.ogg",
        "category": "anatomy_flesh_rupture",
    },
    "oga_crunch4": {
        "root": "enemy",
        "pack": "7_eating_crunches",
        "rel": "7_eating_crunches/extracted/crunch.4.ogg",
        "category": "enemy_jaw_snap",
    },
    "oga_crunch6": {
        "root": "enemy",
        "pack": "7_eating_crunches",
        "rel": "7_eating_crunches/extracted/crunch.6.ogg",
        "category": "enemy_jaw_snap",
    },
    "oga_steam1": {
        "root": "enemy",
        "pack": "steam_release_sounds",
        "rel": "steam_release_sounds/extracted/steam hisses - Marker #1.wav",
        "category": "industrial_steam",
    },
    "oga_steam3": {
        "root": "enemy",
        "pack": "steam_release_sounds",
        "rel": "steam_release_sounds/extracted/steam hisses - Marker #3.wav",
        "category": "industrial_steam",
    },
    "oga_steam5": {
        "root": "enemy",
        "pack": "steam_release_sounds",
        "rel": "steam_release_sounds/extracted/steam hisses - Marker #5.wav",
        "category": "industrial_steam",
    },
    "oga_winch2": {
        "root": "enemy",
        "pack": "chain_winch_sounds",
        "rel": "chain_winch_sounds/extracted/winch - Marker #2.wav",
        "category": "industrial_chain",
    },
    "oga_winch5": {
        "root": "enemy",
        "pack": "chain_winch_sounds",
        "rel": "chain_winch_sounds/extracted/winch - Marker #5.wav",
        "category": "industrial_chain",
    },
    "oga_clock_single": {
        "root": "enemy",
        "pack": "clock_wind_sounds",
        "rel": "clock_wind_sounds/singlewind1.wav",
        "category": "industrial_clockwork",
    },
    "oga_clock_multi": {
        "root": "enemy",
        "pack": "clock_wind_sounds",
        "rel": "clock_wind_sounds/multiwind1.wav",
        "category": "industrial_clockwork",
    },
    "oga_clock_tick": {
        "root": "enemy",
        "pack": "clock_wind_sounds",
        "rel": "clock_wind_sounds/tickloop-amp.wav",
        "category": "industrial_clockwork",
    },
    "oga_mech_clank1": {
        "root": "enemy",
        "pack": "mechanical_sounds",
        "rel": "mechanical_sounds/clank1.wav",
        "category": "industrial_mechanical",
    },
    "oga_mech_mech1": {
        "root": "enemy",
        "pack": "mechanical_sounds",
        "rel": "mechanical_sounds/mechanical1.wav",
        "category": "industrial_mechanical",
    },
    "oga_mech_rattle1": {
        "root": "enemy",
        "pack": "mechanical_sounds",
        "rel": "mechanical_sounds/rattle1.wav",
        "category": "industrial_mechanical",
    },
    "oga_tree_creak": {
        "root": "enemy",
        "pack": "tree_creaking",
        "rel": "tree_creaking/tree_creak.flac",
        "category": "foley_creak",
    },
    "oga_ice_shatter1": {
        "root": "enemy",
        "pack": "ice_breaking_shattering",
        "rel": "ice_breaking_shattering/extracted/IceShatters/LedasLuzta.ogg",
        "category": "foley_shatter",
    },
    "oga_ice_shatter2": {
        "root": "enemy",
        "pack": "ice_breaking_shattering",
        "rel": "ice_breaking_shattering/extracted/IceShatters/LedasLuzta2.ogg",
        "category": "foley_shatter",
    },
    "oga_ice_shatter4": {
        "root": "enemy",
        "pack": "ice_breaking_shattering",
        "rel": "ice_breaking_shattering/extracted/IceShatters/LedasLuzta4.ogg",
        "category": "foley_shatter",
    },
    "oga_step_gravel": {
        "root": "enemy",
        "pack": "steps_wood_stone_gravel_mud",
        "rel": "steps_wood_stone_gravel_mud/extracted/gravel.ogg",
        "category": "enemy_stomp_scuff",
    },
    "oga_step_mud2": {
        "root": "enemy",
        "pack": "steps_wood_stone_gravel_mud",
        "rel": "steps_wood_stone_gravel_mud/extracted/mud02.ogg",
        "category": "enemy_wet_slime",
    },
    "oga_step_leaves1": {
        "root": "enemy",
        "pack": "steps_wood_stone_gravel_mud",
        "rel": "steps_wood_stone_gravel_mud/extracted/leaves01.ogg",
        "category": "enemy_stomp_scuff",
    },
    "oga_scrape1": {
        "root": "enemy",
        "pack": "scrapes",
        "rel": "scrapes/extracted/scrape-1.wav",
        "category": "combat_scrape_tell",
    },
    "oga_scrape3": {
        "root": "enemy",
        "pack": "scrapes",
        "rel": "scrapes/extracted/scrape-3.wav",
        "category": "combat_scrape_tell",
    },
    "oga_magic1": {
        "root": "enemy",
        "pack": "magic_spell_sfx",
        "rel": "magic_spell_sfx/magical_1_0.ogg",
        "category": "combat_arcane_cast",
    },
    "oga_magic3": {
        "root": "enemy",
        "pack": "magic_spell_sfx",
        "rel": "magic_spell_sfx/magical_3.ogg",
        "category": "combat_arcane_cast",
    },
    "oga_magic5": {
        "root": "enemy",
        "pack": "magic_spell_sfx",
        "rel": "magic_spell_sfx/magical_5.ogg",
        "category": "combat_arcane_cast",
    },
    "oga_magic7": {
        "root": "enemy",
        "pack": "magic_spell_sfx",
        "rel": "magic_spell_sfx/magical_7_0.ogg",
        "category": "combat_arcane_cast",
    },
    "oga_kenney_draw1": {
        "root": "enemy",
        "pack": "50_rpg_sound_effects",
        "rel": "50_rpg_sound_effects/extracted/OGG/drawKnife1.ogg",
        "category": "combat_steel_catch",
    },
    "oga_kenney_draw2": {
        "root": "enemy",
        "pack": "50_rpg_sound_effects",
        "rel": "50_rpg_sound_effects/extracted/OGG/drawKnife2.ogg",
        "category": "combat_steel_catch",
    },
    "oga_kenney_slice": {
        "root": "enemy",
        "pack": "50_rpg_sound_effects",
        "rel": "50_rpg_sound_effects/extracted/OGG/knifeSlice.ogg",
        "category": "combat_steel_catch",
    },
    "oga_kenney_mclick": {
        "root": "enemy",
        "pack": "50_rpg_sound_effects",
        "rel": "50_rpg_sound_effects/extracted/OGG/metalClick.ogg",
        "category": "combat_crossbow_latch",
    },
    "oga_kenney_mlatch": {
        "root": "enemy",
        "pack": "50_rpg_sound_effects",
        "rel": "50_rpg_sound_effects/extracted/OGG/metalLatch.ogg",
        "category": "combat_crossbow_latch",
    },
    "oga_kenney_creak1": {
        "root": "enemy",
        "pack": "50_rpg_sound_effects",
        "rel": "50_rpg_sound_effects/extracted/OGG/creak1.ogg",
        "category": "foley_creak",
    },
    "oga_kenney_book1": {
        "root": "enemy",
        "pack": "50_rpg_sound_effects",
        "rel": "50_rpg_sound_effects/extracted/OGG/bookFlip1.ogg",
        "category": "foley_paper_cloth",
    },
    "oga_kenney_cloth1": {
        "root": "enemy",
        "pack": "50_rpg_sound_effects",
        "rel": "50_rpg_sound_effects/extracted/OGG/cloth1.ogg",
        "category": "foley_paper_cloth",
    },
    "oga_kenney_step4": {
        "root": "enemy",
        "pack": "50_rpg_sound_effects",
        "rel": "50_rpg_sound_effects/extracted/OGG/footstep04.ogg",
        "category": "enemy_stomp_scuff",
    },
    # --- Reusable stems from weapon catalog (/tmp/vesper_oga_cc0) ---
    "oga_sfx100_bell1": {
        "root": "weapon",
        "pack": "100_cc0_sfx",
        "rel": "100_cc0_sfx/extracted/bell_01.ogg",
        "category": "rhythm_on_beat_chime",
    },
    "oga_sfx100_bell2": {
        "root": "weapon",
        "pack": "100_cc0_sfx",
        "rel": "100_cc0_sfx/extracted/bell_02.ogg",
        "category": "rhythm_on_beat_chime",
    },
    "oga_sfx100_gong1": {
        "root": "weapon",
        "pack": "100_cc0_sfx",
        "rel": "100_cc0_sfx/extracted/gong_01.ogg",
        "category": "rhythm_on_beat_chime",
    },
    "oga_pwl_bell1": {
        "root": "weapon",
        "pack": "bell_dings_chimes",
        "rel": "bell_dings_chimes/bell_ding1.wav",
        "category": "rhythm_on_beat_chime",
    },
    "oga_pwl_bell2": {
        "root": "weapon",
        "pack": "bell_dings_chimes",
        "rel": "bell_dings_chimes/bell_ding2.wav",
        "category": "rhythm_on_beat_chime",
    },
    "oga_pwl_bell3": {
        "root": "weapon",
        "pack": "bell_dings_chimes",
        "rel": "bell_dings_chimes/bell_ding3.wav",
        "category": "rhythm_on_beat_chime",
    },
    "oga_swish_1": {
        "root": "weapon",
        "pack": "swishes_sound_pack",
        "rel": "swishes_sound_pack/extracted/swishes/swish-1.wav",
        "category": "melee_swing",
    },
    "oga_swish_5": {
        "root": "weapon",
        "pack": "swishes_sound_pack",
        "rel": "swishes_sound_pack/extracted/swishes/swish-5.wav",
        "category": "melee_swing",
    },
    "oga_swish_12": {
        "root": "weapon",
        "pack": "swishes_sound_pack",
        "rel": "swishes_sound_pack/extracted/swishes/swish-12.wav",
        "category": "melee_whiff",
    },
    "oga_sn_clash3": {
        "root": "weapon",
        "pack": "20_sword_sound_effects",
        "rel": "20_sword_sound_effects/extracted/sword_clash.3.ogg",
        "category": "melee_parry_clang",
    },
    "oga_sn_impact5": {
        "root": "weapon",
        "pack": "10_impact_shield_blocks",
        "rel": "10_impact_shield_blocks/extracted/impact.5.ogg",
        "category": "melee_impact_blunt",
    },
    "oga_bfh_breaking1": {
        "root": "weapon",
        "pack": "75_cc0_breaking_falling_hit",
        "rel": "75_cc0_breaking_falling_hit/extracted/bfh1_breaking_01.ogg",
        "category": "melee_impact_bone",
    },
    "oga_bfh_wood_break3": {
        "root": "weapon",
        "pack": "75_cc0_breaking_falling_hit",
        "rel": "75_cc0_breaking_falling_hit/extracted/bfh1_wood_breaking_03.ogg",
        "category": "melee_impact_bone",
    },
    "oga_rpg80_lock1": {
        "root": "weapon",
        "pack": "80_cc0_rpg_sfx",
        "rel": "80_cc0_rpg_sfx/extracted/lock_01.ogg",
        "category": "rhythm_miss_click",
    },
}


# ---------------------------------------------------------------------------
# Audio I/O & DSP primitives
# ---------------------------------------------------------------------------


def decode_mono_48k(path: Path) -> np.ndarray:
    if not path.is_file():
        raise FileNotFoundError(f"Missing audio source: {path}")
    raw = subprocess.check_output(
        [
            "ffmpeg",
            "-nostdin",
            "-v",
            "error",
            "-i",
            str(path),
            "-ar",
            str(SR),
            "-ac",
            "1",
            "-f",
            "f32le",
            "-",
        ]
    )
    arr = np.frombuffer(raw, dtype="<f4").astype(np.float64)
    if arr.size == 0:
        raise ValueError(f"Decoded empty audio: {path}")
    return arr - float(np.mean(arr))


def slice_window(
    x: np.ndarray,
    start_s: float = 0.0,
    dur_s: float | None = None,
    trim_onset_thresh: float | None = None,
    preroll_ms: float = 4.0,
) -> np.ndarray:
    i0 = max(0, int(round(start_s * SR)))
    seg = x[i0:] if dur_s is None else x[i0 : i0 + int(round(dur_s * SR))]
    if trim_onset_thresh is not None and seg.size > 0:
        pk = float(np.max(np.abs(seg)))
        if pk > 0.0:
            nz = np.flatnonzero(np.abs(seg) >= pk * trim_onset_thresh)
            if nz.size > 0:
                lead = max(0, int(nz[0]) - int(round(preroll_ms * 1e-3 * SR)))
                seg = seg[lead:]
    if dur_s is not None:
        n_target = int(round(dur_s * SR))
        if seg.size > n_target:
            seg = seg[:n_target]
    return seg.copy()


def resample_pitch(x: np.ndarray, rate: float) -> np.ndarray:
    if abs(rate - 1.0) < 1e-6 or x.size < 4:
        return x.copy()
    new_len = max(4, int(round(x.size / rate)))
    return (
        signal.resample_poly(x, new_len, x.size)
        if new_len < 160000 and x.size < 160000
        else np.interp(np.linspace(0, x.size - 1, new_len), np.arange(x.size), x)
    )


def butter_filter(
    x: np.ndarray,
    btype: str,
    cutoff_hz: float | tuple[float, float],
    order: int = 4,
) -> np.ndarray:
    nyq = 0.5 * SR
    if isinstance(cutoff_hz, tuple):
        wn = [max(10.0, cutoff_hz[0]) / nyq, min(nyq * 0.98, cutoff_hz[1]) / nyq]
    else:
        wn = min(0.98, max(10.0 / nyq, cutoff_hz / nyq))
    sos = signal.butter(order, wn, btype=btype, output="sos")
    return signal.sosfilt(sos, x)


def high_shelf(x: np.ndarray, freq_hz: float, gain_db: float) -> np.ndarray:
    if abs(gain_db) < 1e-3:
        return x.copy()
    hi = butter_filter(x, "highpass", freq_hz, order=2)
    return (x - hi) + hi * (10.0 ** (gain_db / 20.0))


def low_shelf(x: np.ndarray, freq_hz: float, gain_db: float) -> np.ndarray:
    if abs(gain_db) < 1e-3:
        return x.copy()
    lo = butter_filter(x, "lowpass", freq_hz, order=2)
    return lo * (10.0 ** (gain_db / 20.0)) + (x - lo)


def apply_envelope(
    x: np.ndarray,
    attack_ms: float = 2.0,
    decay_tau_s: float | None = None,
    fade_out_ms: float = 22.0,
) -> np.ndarray:
    y = x.copy()
    n = y.size
    if n == 0:
        return y
    na = min(n, max(1, int(round(attack_ms * 1e-3 * SR))))
    if na > 1:
        y[:na] *= 0.5 * (1.0 - np.cos(np.pi * np.arange(na) / na))
    if decay_tau_s is not None and decay_tau_s > 0.0:
        t = np.arange(n) / SR
        y *= np.exp(-t / decay_tau_s)
    nf = min(n, max(1, int(round(fade_out_ms * 1e-3 * SR))))
    if nf > 1:
        y[-nf:] *= 0.5 * (1.0 + np.cos(np.pi * np.arange(nf) / nf))
    return y


def peak_normalize(x: np.ndarray, target_dbfs: float = -1.5) -> np.ndarray:
    pk = float(np.max(np.abs(x)))
    if pk <= 1e-12:
        return x.copy()
    return x * ((10.0 ** (target_dbfs / 20.0)) / pk)


def punch_limit(x: np.ndarray, ceiling_ratio: float = 0.45, drive: float = 2.2) -> np.ndarray:
    pk = float(np.max(np.abs(x)))
    if pk <= 1e-12:
        return x.copy()
    y = x / pk
    a_rel = math.exp(-1.0 / (0.040 * SR))
    abs_y = np.abs(y)
    env = signal.lfilter([1.0 - a_rel], [1.0, -a_rel], abs_y)
    env = np.maximum(env, abs_y * 0.65)
    gain = np.where(env > ceiling_ratio, (ceiling_ratio + (env - ceiling_ratio) * 0.25) / (env + 1e-12), 1.0)
    y = y * gain
    if drive > 1.0:
        y = np.tanh(y * drive) / math.tanh(drive)
    return y * pk


def convolve_ir(
    x: np.ndarray,
    ir: np.ndarray,
    wet: float = 0.14,
    max_tail_s: float = 0.35,
    extra_tail_s: float = 0.12,
) -> np.ndarray:
    if wet <= 0.0 or ir.size == 0:
        return x.copy()
    ir_len = min(ir.size, int(round(max_tail_s * SR)))
    ir_trim = apply_envelope(ir[:ir_len].copy(), attack_ms=0.5, fade_out_ms=30.0)
    ir_energy = float(np.sqrt(np.sum(ir_trim ** 2)))
    if ir_energy > 1e-12:
        ir_trim /= ir_energy
    conv = signal.fftconvolve(x, ir_trim, mode="full")
    out_len = min(conv.size, x.size + int(round(extra_tail_s * SR)))
    out = np.zeros(out_len, dtype=np.float64)
    out[: x.size] += x * (1.0 - wet * 0.35)
    out[:out_len] += conv[:out_len] * wet
    return out


def mix_layers(layers: list[tuple[np.ndarray, float, float]], total_dur_s: float | None = None) -> np.ndarray:
    max_n = 0
    for sig, _, delay_s in layers:
        end_n = int(round(delay_s * SR)) + sig.size
        if end_n > max_n:
            max_n = end_n
    if total_dur_s is not None:
        max_n = int(round(total_dur_s * SR))
    out = np.zeros(max(1, max_n), dtype=np.float64)
    for sig, gain, delay_s in layers:
        i0 = max(0, int(round(delay_s * SR)))
        if i0 >= out.size:
            continue
        n = min(sig.size, out.size - i0)
        out[i0 : i0 + n] += sig[:n] * gain
    return out


def finalize_cue(
    x: np.ndarray,
    peak_dbfs: float = -1.5,
    hp_hz: float = 28.0,
    attack_ms: float = 1.0,
    fade_out_ms: float = 25.0,
    limit_ceiling: float | None = None,
    drive: float = 1.2,
) -> np.ndarray:
    y = x.astype(np.float64)
    y -= float(np.mean(y))
    if hp_hz > 0.0:
        y = butter_filter(y, "highpass", hp_hz, order=2)
    y -= float(np.mean(y))
    if limit_ceiling is not None:
        y = punch_limit(y, ceiling_ratio=limit_ceiling, drive=drive)
    elif drive > 1.0:
        pk = float(np.max(np.abs(y)))
        if pk > 1e-12:
            y = np.tanh((y / pk) * drive) / math.tanh(drive) * pk
    y = apply_envelope(y, attack_ms=attack_ms, fade_out_ms=fade_out_ms)
    y = peak_normalize(y, target_dbfs=peak_dbfs)
    y -= float(np.mean(y))
    pk = float(np.max(np.abs(y)))
    lim = 10.0 ** (peak_dbfs / 20.0)
    if pk > lim:
        y *= lim / pk
    return y


def write_pcm16_wav(path: Path, x: np.ndarray) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    pcm = np.clip(np.rint(x * 32767.0), -32768, 32767).astype("<i2")
    with wave.open(str(path), "wb") as wf:
        wf.setnchannels(CHANNELS)
        wf.setsampwidth(2)
        wf.setframerate(SR)
        wf.writeframes(pcm.tobytes())


def read_pcm16_wav(path: Path) -> np.ndarray:
    with wave.open(str(path), "rb") as wf:
        assert wf.getnchannels() == 1, f"{path} is not mono"
        assert wf.getframerate() == SR, f"{path} is not {SR} Hz"
        assert wf.getsampwidth() == 2, f"{path} is not PCM16"
        raw = wf.readframes(wf.getnframes())
    return np.frombuffer(raw, dtype="<i2").astype(np.float64) / 32768.0


def measure_cue(x: np.ndarray) -> dict[str, float]:
    dur_s = x.size / SR
    peak = float(np.max(np.abs(x))) if x.size else 0.0
    rms = float(np.sqrt(np.mean(x ** 2))) if x.size else 0.0
    dc = float(np.mean(x)) if x.size else 0.0
    peak_dbfs = 20.0 * math.log10(max(peak, 1e-12))
    rms_dbfs = 20.0 * math.log10(max(rms, 1e-12))
    win = np.hanning(x.size) if x.size >= 32 else np.ones(x.size)
    spec = np.abs(np.fft.rfft(x * win))
    freqs = np.fft.rfftfreq(x.size, 1.0 / SR)
    centroid_hz = float(np.sum(freqs * spec) / (np.sum(spec) + 1e-18))
    return {
        "duration_s": round(dur_s, 3),
        "peak_dbfs": round(peak_dbfs, 2),
        "rms_dbfs": round(rms_dbfs, 2),
        "dc_offset": round(dc, 6),
        "spectral_centroid_hz": round(centroid_hz, 1),
    }


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


class StemLoader:
    def __init__(self, enemy_root: Path, weapon_root: Path):
        self.roots = {"enemy": enemy_root, "weapon": weapon_root}
        self._cache: dict[str, np.ndarray] = {}
        self.used_oga: set[str] = set()
        self.used_local: set[str] = set()

    def oga_path(self, stem_id: str) -> Path:
        info = OGA_STEMS[stem_id]
        return self.roots[info["root"]] / info["rel"]

    def oga(self, stem_id: str) -> np.ndarray:
        if stem_id not in self._cache:
            self._cache[stem_id] = decode_mono_48k(self.oga_path(stem_id))
        self.used_oga.add(stem_id)
        return self._cache[stem_id]

    def local(self, name: str) -> np.ndarray:
        key = f"local:{name}"
        if key not in self._cache:
            self._cache[key] = decode_mono_48k(LOCAL_FOLEY_DIR / f"{name}.flac")
        self.used_local.add(name)
        return self._cache[key]


# ---------------------------------------------------------------------------
# Build all 24 enemy/horror cues + 8 remaining combat cues
# ---------------------------------------------------------------------------


def build_enemy_cues(loader: StemLoader) -> list[dict[str, Any]]:
    cage_ir = loader.local("cage_ir")
    vault_ir = loader.local("vault_ir")
    specs: list[dict[str, Any]] = []

    def add(
        cid: str,
        name: str,
        subgroup: str,
        description: str,
        stems: list[str],
        ir_name: str,
        audio: np.ndarray,
    ) -> None:
        specs.append(
            {
                "id": cid,
                "name": name,
                "subgroup": subgroup,
                "description": description,
                "stems": sorted(set(stems)),
                "ir": ir_name,
                "audio": audio,
            }
        )

    # ---- Study 01: Caisson (steam / iron chains / flooded boiler / heavy stomp) ----
    # study01_caisson_alert
    s_stm = apply_envelope(peak_normalize(slice_window(loader.oga("oga_steam1"), dur_s=1.45, trim_onset_thresh=0.05), -2.0), 12.0, None, 60.0)
    s_win = peak_normalize(slice_window(loader.oga("oga_winch2"), dur_s=1.40, trim_onset_thresh=0.05), -2.0)
    s_roar = resample_pitch(peak_normalize(slice_window(loader.oga("oga_cre_roar2"), dur_s=0.90, trim_onset_thresh=0.06), -2.0), 0.72)
    y = mix_layers([(s_win, 0.78, 0.0), (s_stm, 0.72, 0.08), (s_roar, 0.85, 0.16)], total_dur_s=1.52)
    y = low_shelf(y, 240.0, 4.0)
    y = convolve_ir(y, vault_ir, wet=0.18, max_tail_s=0.40, extra_tail_s=0.14)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=4.0, fade_out_ms=45.0, limit_ceiling=0.45, drive=1.8)
    add(
        "study01_caisson_alert",
        "Study 01 Caisson: Alert",
        "study_01",
        "Flooded iron chain winch groan, pressurized steam purge, and sub-heavy caisson bellow.",
        ["oga_steam1", "oga_winch2", "oga_cre_roar2"],
        "vault_ir",
        y,
    )

    # study01_caisson_attack
    s_stomp = peak_normalize(slice_window(loader.oga("oga_cre2_stomp1"), dur_s=0.45, trim_onset_thresh=0.06), -1.5)
    s_chain = peak_normalize(slice_window(loader.oga("oga_winch5"), dur_s=0.90, trim_onset_thresh=0.06), -2.0)
    s_stm5 = apply_envelope(peak_normalize(slice_window(loader.oga("oga_steam5"), dur_s=0.85, trim_onset_thresh=0.06), -2.0), 3.0, 0.35, 40.0)
    s_imp = peak_normalize(slice_window(loader.oga("oga_sn_impact5"), dur_s=0.65, trim_onset_thresh=0.06), -1.5)
    y = mix_layers([(s_stm5, 0.65, 0.0), (s_stomp, 0.95, 0.04), (s_imp, 0.85, 0.05), (s_chain, 0.68, 0.08)], total_dur_s=1.08)
    y = low_shelf(y, 200.0, 4.5)
    y = convolve_ir(y, vault_ir, wet=0.16, max_tail_s=0.35, extra_tail_s=0.12)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=1.0, fade_out_ms=35.0, limit_ceiling=0.45, drive=2.0)
    add(
        "study01_caisson_attack",
        "Study 01 Caisson: Attack",
        "study_01",
        "Violent steam burst, heavy iron chain slam, and concussive caisson stomp.",
        ["oga_cre2_stomp1", "oga_winch5", "oga_steam5", "oga_sn_impact5"],
        "vault_ir",
        y,
    )

    # ---- Study 02: Meridian (bowed wire tension / blade scrape / brass rattle) ----
    # study02_meridian_alert
    s_bow = apply_envelope(
        butter_filter(peak_normalize(slice_window(loader.local("bowed_string"), start_s=0.05, dur_s=1.20), -2.0), "bandpass", (550.0, 6500.0), 2),
        15.0,
        None,
        50.0,
    )
    s_scr = peak_normalize(slice_window(loader.oga("oga_scrape1"), dur_s=1.05, trim_onset_thresh=0.05), -2.0)
    s_rat = peak_normalize(slice_window(loader.oga("oga_mech_rattle1"), dur_s=0.75, trim_onset_thresh=0.05), -2.0)
    y = mix_layers([(s_scr, 0.78, 0.0), (s_bow, 0.75, 0.05), (s_rat, 0.65, 0.22)], total_dur_s=1.32)
    y = high_shelf(y, 2800.0, 2.5)
    y = convolve_ir(y, cage_ir, wet=0.14, max_tail_s=0.28, extra_tail_s=0.10)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=3.0, fade_out_ms=38.0, limit_ceiling=0.50, drive=1.5)
    add(
        "study02_meridian_alert",
        "Study 02 Meridian: Alert",
        "study_02",
        "Taut bowed wire tension, metallic needle-blade scrape, and brass surveyor rattle.",
        ["bowed_string", "oga_scrape1", "oga_mech_rattle1"],
        "cage_ir",
        y,
    )

    # study02_meridian_attack
    s_draw = peak_normalize(slice_window(loader.oga("oga_kenney_draw1"), dur_s=0.40, trim_onset_thresh=0.05), -1.5)
    s_slice = peak_normalize(slice_window(loader.oga("oga_kenney_slice"), dur_s=0.55, trim_onset_thresh=0.05), -1.5)
    s_scr3 = butter_filter(peak_normalize(slice_window(loader.oga("oga_scrape3"), dur_s=0.75, trim_onset_thresh=0.05), -2.0), "highpass", 1500.0, 2)
    s_sw1 = peak_normalize(slice_window(loader.oga("oga_swish_1"), dur_s=0.22, trim_onset_thresh=0.05), -2.0)
    y = mix_layers([(s_draw, 0.85, 0.0), (s_sw1, 0.72, 0.04), (s_slice, 0.92, 0.06), (s_scr3, 0.55, 0.08)], total_dur_s=0.92)
    y = high_shelf(y, 3000.0, 3.0)
    y = convolve_ir(y, cage_ir, wet=0.12, max_tail_s=0.25, extra_tail_s=0.10)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=0.8, fade_out_ms=30.0, limit_ceiling=0.45, drive=1.8)
    add(
        "study02_meridian_attack",
        "Study 02 Meridian: Attack",
        "study_02",
        "Razor magnetic needle-blade draw, taut wire whip, and high steel slice.",
        ["oga_kenney_draw1", "oga_kenney_slice", "oga_scrape3", "oga_swish_1"],
        "cage_ir",
        y,
    )

    # ---- Study 03: Orchard (wet organic / slime / leaves / insect hiss / jaw crunch) ----
    # study03_orchard_alert
    s_slm = peak_normalize(slice_window(loader.oga("oga_slime1"), dur_s=0.48, trim_onset_thresh=0.05), -2.0)
    s_lf = peak_normalize(slice_window(loader.oga("oga_step_leaves1"), dur_s=0.40, trim_onset_thresh=0.05), -2.0)
    s_ins = peak_normalize(slice_window(loader.oga("oga_insect0"), dur_s=0.75, trim_onset_thresh=0.05), -2.0)
    s_spit = peak_normalize(slice_window(loader.oga("oga_cre_spit1"), dur_s=0.50, trim_onset_thresh=0.05), -2.0)
    y = mix_layers([(s_lf, 0.65, 0.0), (s_slm, 0.85, 0.08), (s_ins, 0.80, 0.16), (s_spit, 0.82, 0.42)], total_dur_s=1.36)
    y = convolve_ir(y, vault_ir, wet=0.14, max_tail_s=0.32, extra_tail_s=0.12)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=3.0, fade_out_ms=40.0, limit_ceiling=0.48, drive=1.6)
    add(
        "study03_orchard_alert",
        "Study 03 Orchard: Alert",
        "study_03",
        "Wet botanical husk squelch, rustling orchard foliage, insectoid chitter, and guttural spit.",
        ["oga_slime1", "oga_step_leaves1", "oga_insect0", "oga_cre_spit1"],
        "vault_ir",
        y,
    )

    # study03_orchard_attack
    s_cr4 = peak_normalize(slice_window(loader.oga("oga_crunch4"), dur_s=0.62, trim_onset_thresh=0.05), -1.5)
    s_db1 = peak_normalize(slice_window(loader.oga("oga_deep_break1"), dur_s=0.75, trim_onset_thresh=0.05), -1.5)
    s_mud = peak_normalize(slice_window(loader.oga("oga_step_mud2"), dur_s=0.28, trim_onset_thresh=0.05), -2.0)
    s_att = peak_normalize(slice_window(loader.oga("oga_cre2_attack3"), dur_s=0.50, trim_onset_thresh=0.05), -2.0)
    y = mix_layers([(s_att, 0.80, 0.0), (s_cr4, 0.92, 0.04), (s_db1, 0.85, 0.06), (s_mud, 0.65, 0.12)], total_dur_s=0.98)
    y = convolve_ir(y, vault_ir, wet=0.14, max_tail_s=0.30, extra_tail_s=0.10)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=0.8, fade_out_ms=32.0, limit_ceiling=0.45, drive=1.8)
    add(
        "study03_orchard_attack",
        "Study 03 Orchard: Attack",
        "study_03",
        "Violent botanical jaw snap, deep bone/rind fracture, and wet organic splatter.",
        ["oga_crunch4", "oga_deep_break1", "oga_step_mud2", "oga_cre2_attack3"],
        "vault_ir",
        y,
    )

    # ---- Study 04: Glaze (glass / kiln steam / crystalline shatter) ----
    # study04_glaze_alert
    s_stm3 = apply_envelope(peak_normalize(slice_window(loader.oga("oga_steam3"), dur_s=1.25, trim_onset_thresh=0.05), -2.0), 10.0, None, 50.0)
    s_ice1 = peak_normalize(slice_window(loader.oga("oga_ice_shatter1"), dur_s=0.58, trim_onset_thresh=0.05), -2.0)
    s_bel1 = apply_envelope(
        butter_filter(peak_normalize(slice_window(loader.oga("oga_sfx100_bell1"), dur_s=1.10, trim_onset_thresh=0.05), -2.0), "highpass", 1400.0, 2),
        2.0,
        0.42,
        45.0,
    )
    y = mix_layers([(s_stm3, 0.72, 0.0), (s_ice1, 0.65, 0.12), (s_bel1, 0.85, 0.18)], total_dur_s=1.42)
    y = high_shelf(y, 2800.0, 2.5)
    y = convolve_ir(y, vault_ir, wet=0.18, max_tail_s=0.38, extra_tail_s=0.14)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=3.0, fade_out_ms=42.0, limit_ceiling=0.48, drive=1.5)
    add(
        "study04_glaze_alert",
        "Study 04 Glaze: Alert",
        "study_04",
        "Kiln steam vent, cracking vitreous glaze, and resonant crystalline chime.",
        ["oga_steam3", "oga_ice_shatter1", "oga_sfx100_bell1"],
        "vault_ir",
        y,
    )

    # study04_glaze_attack
    s_ice4 = peak_normalize(slice_window(loader.oga("oga_ice_shatter4"), dur_s=0.95, trim_onset_thresh=0.05), -1.5)
    s_brk1 = peak_normalize(slice_window(loader.oga("oga_bfh_breaking1"), dur_s=0.80, trim_onset_thresh=0.05), -1.5)
    s_ice2 = peak_normalize(slice_window(loader.oga("oga_ice_shatter2"), dur_s=0.40, trim_onset_thresh=0.05), -1.5)
    y = mix_layers([(s_ice2, 0.85, 0.0), (s_ice4, 0.95, 0.03), (s_brk1, 0.78, 0.05)], total_dur_s=1.08)
    y = high_shelf(y, 3200.0, 3.0)
    y = convolve_ir(y, vault_ir, wet=0.16, max_tail_s=0.34, extra_tail_s=0.12)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=0.6, fade_out_ms=35.0, limit_ceiling=0.45, drive=1.7)
    add(
        "study04_glaze_attack",
        "Study 04 Glaze: Attack",
        "study_04",
        "Explosive porcelain and glass glaze shatter with sharp vitrified shard impact.",
        ["oga_ice_shatter4", "oga_bfh_breaking1", "oga_ice_shatter2"],
        "vault_ir",
        y,
    )

    # ---- Study 05: Velvet (creak / deep bronze gong / ghostly beast / shroud cloth) ----
    # study05_velvet_alert
    s_crk = apply_envelope(peak_normalize(slice_window(loader.oga("oga_tree_creak"), start_s=0.95, dur_s=1.35), -2.0), 15.0, None, 55.0)
    s_gng = apply_envelope(peak_normalize(slice_window(loader.oga("oga_sfx100_gong1"), dur_s=1.35, trim_onset_thresh=0.05), -2.0), 4.0, 0.55, 55.0)
    s_ghb = apply_envelope(peak_normalize(slice_window(loader.oga("oga_ghost_breath"), dur_s=1.30, trim_onset_thresh=0.05), -2.0), 20.0, None, 60.0)
    y = mix_layers([(s_crk, 0.68, 0.0), (s_gng, 0.85, 0.08), (s_ghb, 0.72, 0.16)], total_dur_s=1.58)
    y = low_shelf(y, 220.0, 3.0)
    y = convolve_ir(y, vault_ir, wet=0.20, max_tail_s=0.42, extra_tail_s=0.14)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=5.0, fade_out_ms=50.0, limit_ceiling=0.48, drive=1.5)
    add(
        "study05_velvet_alert",
        "Study 05 Velvet: Alert",
        "study_05",
        "Groaning timber frame, dark bronze gong swell, and hollow ghostly exhale.",
        ["oga_tree_creak", "oga_sfx100_gong1", "oga_ghost_breath"],
        "vault_ir",
        y,
    )

    # study05_velvet_attack
    s_wlf = peak_normalize(slice_window(loader.oga("oga_wolf_monster6"), dur_s=1.05, trim_onset_thresh=0.05), -1.5)
    s_clt = peak_normalize(slice_window(loader.oga("oga_kenney_cloth1"), dur_s=0.60, trim_onset_thresh=0.05), -2.0)
    s_gng2 = apply_envelope(resample_pitch(peak_normalize(slice_window(loader.oga("oga_sfx100_gong1"), dur_s=1.0, trim_onset_thresh=0.05), -2.0), 0.85), 2.0, 0.42, 45.0)
    y = mix_layers([(s_clt, 0.72, 0.0), (s_wlf, 0.92, 0.03), (s_gng2, 0.70, 0.05)], total_dur_s=1.22)
    y = convolve_ir(y, vault_ir, wet=0.18, max_tail_s=0.36, extra_tail_s=0.12)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=1.0, fade_out_ms=38.0, limit_ceiling=0.45, drive=1.8)
    add(
        "study05_velvet_attack",
        "Study 05 Velvet: Attack",
        "study_05",
        "Billowing velvet shroud whip, feral beast lunge, and heavy bronze funeral toll.",
        ["oga_wolf_monster6", "oga_kenney_cloth1", "oga_sfx100_gong1"],
        "vault_ir",
        y,
    )

    # ---- Study 06: Carbon (clockwork / ledger paper / mechanical lock / clank) ----
    # study06_carbon_alert
    s_cw = peak_normalize(slice_window(loader.oga("oga_clock_multi"), dur_s=0.95, trim_onset_thresh=0.05), -2.0)
    s_tk = apply_envelope(peak_normalize(slice_window(loader.oga("oga_clock_tick"), dur_s=1.15), -2.0), 8.0, None, 40.0)
    s_bk = peak_normalize(slice_window(loader.oga("oga_kenney_book1"), dur_s=0.65, trim_onset_thresh=0.05), -2.0)
    s_lk = peak_normalize(slice_window(loader.oga("oga_rpg80_lock1"), dur_s=0.38, trim_onset_thresh=0.05), -2.0)
    y = mix_layers([(s_bk, 0.65, 0.0), (s_cw, 0.85, 0.08), (s_tk, 0.62, 0.14), (s_lk, 0.80, 0.82)], total_dur_s=1.32)
    y = convolve_ir(y, cage_ir, wet=0.12, max_tail_s=0.25, extra_tail_s=0.10)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=2.0, fade_out_ms=32.0, limit_ceiling=0.48, drive=1.5)
    add(
        "study06_carbon_alert",
        "Study 06 Carbon: Alert",
        "study_06",
        "Carbon ledger flutter, ratcheting clockwork wind-up, ticking escapement, and iron lock snap.",
        ["oga_clock_multi", "oga_clock_tick", "oga_kenney_book1", "oga_rpg80_lock1"],
        "cage_ir",
        y,
    )

    # study06_carbon_attack
    s_clk = peak_normalize(slice_window(loader.oga("oga_mech_clank1"), dur_s=0.62, trim_onset_thresh=0.05), -1.5)
    s_m1 = peak_normalize(slice_window(loader.oga("oga_mech_mech1"), dur_s=0.78, trim_onset_thresh=0.05), -1.5)
    s_sw = peak_normalize(slice_window(loader.oga("oga_clock_single"), dur_s=0.16, trim_onset_thresh=0.05), -2.0)
    y = mix_layers([(s_sw, 0.80, 0.0), (s_clk, 0.95, 0.03), (s_m1, 0.82, 0.08)], total_dur_s=0.92)
    y = convolve_ir(y, cage_ir, wet=0.12, max_tail_s=0.25, extra_tail_s=0.10)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=0.6, fade_out_ms=28.0, limit_ceiling=0.45, drive=1.8)
    add(
        "study06_carbon_attack",
        "Study 06 Carbon: Attack",
        "study_06",
        "Clockwork escapement release driving a heavy iron press clank and ratchet lock.",
        ["oga_mech_clank1", "oga_mech_mech1", "oga_clock_single"],
        "cage_ir",
        y,
    )

    # ---- Mimic (3 cues) ----
    # mimic_creak_lure
    s_kc = peak_normalize(slice_window(loader.oga("oga_kenney_creak1"), dur_s=0.65, trim_onset_thresh=0.05), -2.0)
    s_tc = apply_envelope(peak_normalize(slice_window(loader.oga("oga_tree_creak"), start_s=1.4, dur_s=1.45), -2.0), 12.0, None, 55.0)
    s_mn = resample_pitch(peak_normalize(slice_window(loader.oga("oga_cre_monster1"), dur_s=0.95, trim_onset_thresh=0.05), -2.0), 0.78)
    y = mix_layers([(s_kc, 0.82, 0.0), (s_tc, 0.78, 0.14), (s_mn, 0.62, 0.42)], total_dur_s=1.62)
    y = convolve_ir(y, vault_ir, wet=0.16, max_tail_s=0.35, extra_tail_s=0.12)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=4.0, fade_out_ms=45.0, limit_ceiling=0.48, drive=1.5)
    add(
        "mimic_creak_lure",
        "Mimic: Creak Lure",
        "mimic",
        "Deceptive wooden reliquary lid creak hiding a low predatory chest growl.",
        ["oga_kenney_creak1", "oga_tree_creak", "oga_cre_monster1"],
        "vault_ir",
        y,
    )

    # mimic_jaw_snap
    s_cr6 = peak_normalize(slice_window(loader.oga("oga_crunch6"), dur_s=0.72, trim_onset_thresh=0.05), -1.5)
    s_db4 = peak_normalize(slice_window(loader.oga("oga_deep_break4"), dur_s=0.82, trim_onset_thresh=0.05), -1.5)
    s_at3 = peak_normalize(slice_window(loader.oga("oga_cre2_attack3"), dur_s=0.50, trim_onset_thresh=0.05), -1.5)
    y = mix_layers([(s_at3, 0.80, 0.0), (s_cr6, 0.95, 0.025), (s_db4, 0.88, 0.04)], total_dur_s=0.96)
    y = low_shelf(y, 220.0, 3.5)
    y = convolve_ir(y, vault_ir, wet=0.14, max_tail_s=0.30, extra_tail_s=0.10)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=0.6, fade_out_ms=30.0, limit_ceiling=0.42, drive=2.0)
    add(
        "mimic_jaw_snap",
        "Mimic: Jaw Snap",
        "mimic",
        "Sudden predatory lunge and splintering heavy timber-and-bone jaw clamp.",
        ["oga_crunch6", "oga_deep_break4", "oga_cre2_attack3"],
        "vault_ir",
        y,
    )

    # mimic_defeat
    s_d4 = peak_normalize(slice_window(loader.oga("oga_cre2_die4"), dur_s=0.78, trim_onset_thresh=0.05), -1.5)
    s_wb3 = peak_normalize(slice_window(loader.oga("oga_bfh_wood_break3"), dur_s=0.48, trim_onset_thresh=0.05), -1.5)
    s_br0 = peak_normalize(slice_window(loader.oga("oga_bones_rattle0"), dur_s=0.14, trim_onset_thresh=0.05), -2.0)
    s_imp = peak_normalize(slice_window(loader.oga("oga_sn_impact5"), dur_s=0.70, trim_onset_thresh=0.06), -2.0)
    y = mix_layers([(s_wb3, 0.88, 0.0), (s_d4, 0.90, 0.06), (s_imp, 0.72, 0.36), (s_br0, 0.65, 0.62)], total_dur_s=1.28)
    y = convolve_ir(y, vault_ir, wet=0.16, max_tail_s=0.34, extra_tail_s=0.12)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=1.0, fade_out_ms=38.0, limit_ceiling=0.45, drive=1.8)
    add(
        "mimic_defeat",
        "Mimic: Defeat",
        "mimic",
        "Splintering chest collapse, guttural dying groan, and scattered bone clatter.",
        ["oga_cre2_die4", "oga_bfh_wood_break3", "oga_bones_rattle0", "oga_sn_impact5"],
        "vault_ir",
        y,
    )

    # ---- Doppelganger (3 cues) ----
    # doppelganger_whisper
    s_gb = apply_envelope(peak_normalize(slice_window(loader.oga("oga_ghost_breath"), dur_s=1.40, trim_onset_thresh=0.05), -2.0), 18.0, None, 55.0)
    s_fg = apply_envelope(
        butter_filter(peak_normalize(slice_window(loader.oga("oga_fupi_ghost"), start_s=11.4, dur_s=1.35), -2.0), "bandpass", (800.0, 7500.0), 2),
        22.0,
        None,
        65.0,
    )
    y = mix_layers([(s_gb, 0.88, 0.0), (s_fg, 0.72, 0.08)], total_dur_s=1.48)
    y = convolve_ir(y, vault_ir, wet=0.20, max_tail_s=0.40, extra_tail_s=0.14)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=6.0, fade_out_ms=50.0, limit_ceiling=0.50, drive=1.4)
    add(
        "doppelganger_whisper",
        "Doppelganger: Whisper",
        "doppelganger",
        "Spectral mirror-breath layered with an eerie high-register phantom wail.",
        ["oga_ghost_breath", "oga_fupi_ghost"],
        "vault_ir",
        y,
    )

    # doppelganger_mirror_strike
    s_i2 = peak_normalize(slice_window(loader.oga("oga_ice_shatter2"), dur_s=0.40, trim_onset_thresh=0.05), -1.5)
    s_sl = peak_normalize(slice_window(loader.oga("oga_kenney_slice"), dur_s=0.55, trim_onset_thresh=0.05), -1.5)
    s_sc = butter_filter(peak_normalize(slice_window(loader.oga("oga_cre_scream1"), dur_s=0.82, trim_onset_thresh=0.05), -2.0), "highpass", 700.0, 2)
    y = mix_layers([(s_sl, 0.85, 0.0), (s_i2, 0.92, 0.02), (s_sc, 0.72, 0.05)], total_dur_s=1.02)
    y = high_shelf(y, 2800.0, 2.5)
    y = convolve_ir(y, vault_ir, wet=0.16, max_tail_s=0.32, extra_tail_s=0.10)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=0.6, fade_out_ms=32.0, limit_ceiling=0.45, drive=1.8)
    add(
        "doppelganger_mirror_strike",
        "Doppelganger: Mirror Strike",
        "doppelganger",
        "Sharp mirrored blade lash fracturing glass with a piercing spectral shriek.",
        ["oga_ice_shatter2", "oga_kenney_slice", "oga_cre_scream1"],
        "vault_ir",
        y,
    )

    # doppelganger_shatter
    s_i4 = peak_normalize(slice_window(loader.oga("oga_ice_shatter4"), dur_s=1.02, trim_onset_thresh=0.05), -1.5)
    s_i1 = peak_normalize(slice_window(loader.oga("oga_ice_shatter1"), dur_s=0.58, trim_onset_thresh=0.05), -1.5)
    s_z16 = apply_envelope(peak_normalize(slice_window(loader.oga("oga_zombie16"), dur_s=1.25, trim_onset_thresh=0.05), -2.0), 4.0, 0.45, 50.0)
    y = mix_layers([(s_i1, 0.88, 0.0), (s_i4, 0.95, 0.04), (s_z16, 0.72, 0.10)], total_dur_s=1.38)
    y = convolve_ir(y, vault_ir, wet=0.18, max_tail_s=0.38, extra_tail_s=0.14)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=0.8, fade_out_ms=42.0, limit_ceiling=0.45, drive=1.7)
    add(
        "doppelganger_shatter",
        "Doppelganger: Shatter",
        "doppelganger",
        "Full silvered-mirror collapse into cascading shards and a fading spectral death groan.",
        ["oga_ice_shatter4", "oga_ice_shatter1", "oga_zombie16"],
        "vault_ir",
        y,
    )

    # ---- Shared Enemy & Anatomy States (6 cues) ----
    # enemy_tackle_scuff
    s_grv = peak_normalize(slice_window(loader.oga("oga_step_gravel"), dur_s=0.68, trim_onset_thresh=0.05), -1.5)
    s_stp = peak_normalize(slice_window(loader.oga("oga_cre2_stomp1"), dur_s=0.44, trim_onset_thresh=0.05), -1.5)
    s_ft4 = peak_normalize(slice_window(loader.oga("oga_kenney_step4"), dur_s=0.32, trim_onset_thresh=0.05), -2.0)
    y = mix_layers([(s_ft4, 0.75, 0.0), (s_grv, 0.88, 0.04), (s_stp, 0.92, 0.16)], total_dur_s=0.92)
    y = low_shelf(y, 240.0, 3.0)
    y = convolve_ir(y, cage_ir, wet=0.12, max_tail_s=0.25, extra_tail_s=0.10)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=1.0, fade_out_ms=30.0, limit_ceiling=0.48, drive=1.6)
    add(
        "enemy_tackle_scuff",
        "Enemy: Tackle Scuff",
        "shared",
        "Heavy lunging footwork scraping stone gravel into a weighted charge stomp.",
        ["oga_step_gravel", "oga_cre2_stomp1", "oga_kenney_step4"],
        "cage_ir",
        y,
    )

    # enemy_stagger_open
    s_h1 = peak_normalize(slice_window(loader.oga("oga_cre_hurt1"), dur_s=0.48, trim_onset_thresh=0.05), -1.5)
    s_m8 = peak_normalize(slice_window(loader.oga("oga_ogre_monster8"), dur_s=0.88, trim_onset_thresh=0.05), -1.5)
    s_g1 = peak_normalize(slice_window(loader.oga("oga_cre_grunt1"), dur_s=0.75, trim_onset_thresh=0.05), -2.0)
    y = mix_layers([(s_h1, 0.85, 0.0), (s_m8, 0.92, 0.04), (s_g1, 0.65, 0.12)], total_dur_s=1.04)
    y = convolve_ir(y, vault_ir, wet=0.14, max_tail_s=0.30, extra_tail_s=0.10)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=1.0, fade_out_ms=35.0, limit_ceiling=0.45, drive=1.7)
    add(
        "enemy_stagger_open",
        "Enemy: Stagger Open",
        "shared",
        "Reeling creature pain cry and heavy chest grunt exposing a stagger window.",
        ["oga_cre_hurt1", "oga_ogre_monster8", "oga_cre_grunt1"],
        "vault_ir",
        y,
    )

    # arterial_rupture
    s_rip = apply_envelope(peak_normalize(slice_window(loader.oga("oga_ripping_meat"), start_s=23.6, dur_s=0.95), -1.5), 2.0, 0.40, 35.0)
    s_spl = peak_normalize(slice_window(loader.oga("oga_splash2"), dur_s=0.68, trim_onset_thresh=0.05), -1.5)
    s_s10 = peak_normalize(slice_window(loader.oga("oga_slime10"), dur_s=0.58, trim_onset_thresh=0.05), -1.5)
    y = mix_layers([(s_rip, 0.92, 0.0), (s_s10, 0.80, 0.03), (s_spl, 0.82, 0.08)], total_dur_s=1.02)
    y = convolve_ir(y, cage_ir, wet=0.12, max_tail_s=0.25, extra_tail_s=0.10)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=0.8, fade_out_ms=32.0, limit_ceiling=0.45, drive=1.8)
    add(
        "arterial_rupture",
        "Anatomy: Arterial Rupture",
        "shared",
        "Visceral flesh tear bursting into wet arterial spray and pressurized splatter.",
        ["oga_ripping_meat", "oga_splash2", "oga_slime10"],
        "cage_ir",
        y,
    )

    # bone_splinter_break
    s_wb1 = peak_normalize(slice_window(loader.oga("oga_wet_break1"), dur_s=0.78, trim_onset_thresh=0.05), -1.5)
    s_db8 = peak_normalize(slice_window(loader.oga("oga_deep_break8"), dur_s=0.78, trim_onset_thresh=0.05), -1.5)
    s_br3 = peak_normalize(slice_window(loader.oga("oga_bones_rattle3"), dur_s=0.12, trim_onset_thresh=0.05), -2.0)
    y = mix_layers([(s_db8, 0.95, 0.0), (s_wb1, 0.88, 0.02), (s_br3, 0.60, 0.22)], total_dur_s=0.84)
    y = convolve_ir(y, cage_ir, wet=0.12, max_tail_s=0.24, extra_tail_s=0.08)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=0.5, fade_out_ms=28.0, limit_ceiling=0.42, drive=1.9)
    add(
        "bone_splinter_break",
        "Anatomy: Bone Splinter Break",
        "shared",
        "Deep structural bone snap with wet fleshy fracture and dry splinter clatter.",
        ["oga_wet_break1", "oga_deep_break8", "oga_bones_rattle3"],
        "cage_ir",
        y,
    )

    # weakpoint_expose_pulse
    s_mg5 = apply_envelope(peak_normalize(slice_window(loader.oga("oga_magic5"), dur_s=1.25, trim_onset_thresh=0.05), -2.0), 8.0, None, 50.0)
    s_b1 = apply_envelope(
        butter_filter(peak_normalize(slice_window(loader.oga("oga_sfx100_bell1"), dur_s=1.15, trim_onset_thresh=0.05), -2.0), "highpass", 1500.0, 2),
        2.0,
        0.42,
        45.0,
    )
    s_b3 = apply_envelope(
        butter_filter(peak_normalize(slice_window(loader.oga("oga_pwl_bell3"), dur_s=1.20, trim_onset_thresh=0.05), -2.0), "highpass", 1000.0, 2),
        4.0,
        0.48,
        50.0,
    )
    y = mix_layers([(s_mg5, 0.82, 0.0), (s_b1, 0.78, 0.04), (s_b3, 0.72, 0.14)], total_dur_s=1.36)
    y = high_shelf(y, 2600.0, 2.5)
    y = convolve_ir(y, vault_ir, wet=0.18, max_tail_s=0.36, extra_tail_s=0.12)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=2.0, fade_out_ms=45.0, limit_ceiling=0.48, drive=1.5)
    add(
        "weakpoint_expose_pulse",
        "Anatomy: Weak-Point Expose Pulse",
        "shared",
        "Harmonic arcane pulse and resonant twin-bell overtone signaling an exposed weak point.",
        ["oga_magic5", "oga_sfx100_bell1", "oga_pwl_bell3"],
        "vault_ir",
        y,
    )

    # enemy_defeat_collapse
    s_d2 = peak_normalize(slice_window(loader.oga("oga_cre2_die2"), dur_s=0.65, trim_onset_thresh=0.05), -1.5)
    s_z16 = peak_normalize(slice_window(loader.oga("oga_zombie16"), dur_s=1.25, trim_onset_thresh=0.05), -1.5)
    s_sk2 = apply_envelope(peak_normalize(slice_window(loader.oga("oga_skeleton2"), dur_s=1.10, trim_onset_thresh=0.05), -2.0), 4.0, 0.45, 45.0)
    s_imp = peak_normalize(slice_window(loader.oga("oga_sn_impact5"), dur_s=0.70, trim_onset_thresh=0.06), -1.5)
    y = mix_layers([(s_d2, 0.88, 0.0), (s_z16, 0.78, 0.08), (s_imp, 0.88, 0.34), (s_sk2, 0.65, 0.42)], total_dur_s=1.45)
    y = low_shelf(y, 200.0, 3.5)
    y = convolve_ir(y, vault_ir, wet=0.16, max_tail_s=0.36, extra_tail_s=0.14)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=1.0, fade_out_ms=45.0, limit_ceiling=0.45, drive=1.8)
    add(
        "enemy_defeat_collapse",
        "Enemy: Defeat Collapse",
        "shared",
        "Final dying groan, heavy body fall impact, and settling ossuary bone clatter.",
        ["oga_cre2_die2", "oga_zombie16", "oga_skeleton2", "oga_sn_impact5"],
        "vault_ir",
        y,
    )

    return specs


def build_remaining_combat_cues(loader: StemLoader) -> list[dict[str, Any]]:
    """Build ONLY the 8 remaining combat_weapons cues (preserving the other 24 untouched)."""
    cage_ir = loader.local("cage_ir")
    vault_ir = loader.local("vault_ir")
    specs: list[dict[str, Any]] = []

    def add(
        cid: str,
        name: str,
        category: str,
        legacy_path: str | None,
        description: str,
        stems: list[str],
        irs: list[str],
        audio: np.ndarray,
    ) -> None:
        specs.append(
            {
                "id": cid,
                "name": name,
                "category": category,
                "legacy_path": legacy_path,
                "description": description,
                "stems": sorted(set(stems)),
                "irs": sorted(set(irs)),
                "audio": audio,
            }
        )

    # 1. crossbow_loose
    c_lat = peak_normalize(slice_window(loader.oga("oga_kenney_mlatch"), dur_s=0.22, trim_onset_thresh=0.06, preroll_ms=2.0), -1.5)
    c_str = apply_envelope(
        peak_normalize(slice_window(loader.local("plucked_string"), dur_s=0.62, trim_onset_thresh=0.05, preroll_ms=2.0), -1.5),
        1.0,
        0.24,
        30.0,
    )
    c_whp = peak_normalize(slice_window(loader.oga("oga_swish_12"), dur_s=0.16, trim_onset_thresh=0.05, preroll_ms=2.0), -1.5)
    y = mix_layers([(c_lat, 0.90, 0.0), (c_str, 0.92, 0.012), (c_whp, 0.78, 0.020)], total_dur_s=0.68)
    y = convolve_ir(y, cage_ir, wet=0.10, max_tail_s=0.22, extra_tail_s=0.08)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=0.6, fade_out_ms=28.0, limit_ceiling=0.45, drive=1.6)
    add(
        "crossbow_loose",
        "Crossbow Loose",
        "weapons",
        None,
        "Crisp iron sear release, taut plucked bowstring snap, and fast feathered bolt launch.",
        ["oga_kenney_mlatch", "plucked_string", "oga_swish_12"],
        ["cage_ir"],
        y,
    )

    # 2. relic_cast
    r_mg1 = apply_envelope(peak_normalize(slice_window(loader.oga("oga_magic1"), dur_s=0.92, trim_onset_thresh=0.05), -1.5), 6.0, 0.42, 40.0)
    r_bow = apply_envelope(
        butter_filter(peak_normalize(slice_window(loader.local("bowed_string"), start_s=0.1, dur_s=0.80), -2.0), "highpass", 1200.0, 2),
        12.0,
        0.35,
        40.0,
    )
    r_stm = apply_envelope(
        butter_filter(peak_normalize(slice_window(loader.oga("oga_steam1"), dur_s=0.60, trim_onset_thresh=0.05), -2.0), "highpass", 1500.0, 2),
        10.0,
        0.22,
        35.0,
    )
    y = mix_layers([(r_mg1, 0.92, 0.0), (r_bow, 0.65, 0.03), (r_stm, 0.48, 0.06)], total_dur_s=0.92)
    y = convolve_ir(y, vault_ir, wet=0.16, max_tail_s=0.32, extra_tail_s=0.10)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=2.0, fade_out_ms=38.0, limit_ceiling=0.48, drive=1.5)
    add(
        "relic_cast",
        "Relic Cast",
        "weapons",
        "audio/combat/weapon/chimes_of_ice-fire.wav",
        "Arcane relic chime swell layered with bowed harmonic shimmer and pressurized breath release.",
        ["oga_magic1", "bowed_string", "oga_steam1"],
        ["vault_ir"],
        y,
    )

    # 3. contact_cast_rune
    rn_mg3 = apply_envelope(peak_normalize(slice_window(loader.oga("oga_magic3"), dur_s=0.90, trim_onset_thresh=0.05), -1.5), 4.0, 0.40, 40.0)
    rn_gng = apply_envelope(peak_normalize(slice_window(loader.oga("oga_sfx100_gong1"), dur_s=0.92, trim_onset_thresh=0.05), -1.5), 2.0, 0.36, 40.0)
    rn_b1 = apply_envelope(
        butter_filter(peak_normalize(slice_window(loader.oga("oga_pwl_bell1"), dur_s=0.85, trim_onset_thresh=0.05), -2.0), "highpass", 1200.0, 2),
        1.5,
        0.30,
        35.0,
    )
    y = mix_layers([(rn_gng, 0.85, 0.0), (rn_mg3, 0.88, 0.015), (rn_b1, 0.68, 0.03)], total_dur_s=0.94)
    y = convolve_ir(y, vault_ir, wet=0.16, max_tail_s=0.32, extra_tail_s=0.10)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=1.0, fade_out_ms=38.0, limit_ceiling=0.46, drive=1.6)
    add(
        "contact_cast_rune",
        "Contact: Cast Rune",
        "contacts",
        "audio/combat/contact/open.wav",
        "Resonant bronze gong and crystalline arcane chord locking a drawn spell rune.",
        ["oga_magic3", "oga_sfx100_gong1", "oga_pwl_bell1"],
        ["vault_ir"],
        y,
    )

    # 4. intercept_catch
    ic_clk = peak_normalize(slice_window(loader.oga("oga_kenney_mclick"), dur_s=0.35, trim_onset_thresh=0.05, preroll_ms=2.0), -1.5)
    ic_drw = peak_normalize(slice_window(loader.oga("oga_kenney_draw1"), dur_s=0.36, trim_onset_thresh=0.05, preroll_ms=2.0), -1.5)
    ic_b2_hi = apply_envelope(
        resample_pitch(
            butter_filter(peak_normalize(slice_window(loader.oga("oga_pwl_bell2"), dur_s=0.35, trim_onset_thresh=0.05), -1.5), "highpass", 1500.0, 2),
            1.18,
        ),
        1.0,
        0.14,
        24.0,
    )
    ic_b2_lo = apply_envelope(
        butter_filter(peak_normalize(slice_window(loader.oga("oga_pwl_bell2"), dur_s=0.45, trim_onset_thresh=0.05), -1.5), "highpass", 1200.0, 2),
        1.0,
        0.18,
        28.0,
    )
    y = mix_layers([(ic_b2_hi, 0.72, 0.0), (ic_b2_lo, 0.78, 0.055), (ic_drw, 0.72, 0.06), (ic_clk, 0.95, 0.09)], total_dur_s=0.64)
    y = high_shelf(y, 2600.0, 2.5)
    y = convolve_ir(y, cage_ir, wet=0.10, max_tail_s=0.22, extra_tail_s=0.08)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=0.5, fade_out_ms=26.0, limit_ceiling=0.45, drive=1.6)
    add(
        "intercept_catch",
        "Intercept Catch",
        "cues",
        "audio/combat/contact/intercept.wav",
        "Two falling resonant chimes closing cleanly into a crisp steel aperture lock.",
        ["oga_kenney_mclick", "oga_kenney_draw1", "oga_pwl_bell2"],
        ["cage_ir"],
        y,
    )

    # 5. riposte_return
    rp_drw = peak_normalize(slice_window(loader.oga("oga_kenney_draw2"), dur_s=0.40, trim_onset_thresh=0.05, preroll_ms=2.0), -1.5)
    rp_sw1 = peak_normalize(slice_window(loader.oga("oga_swish_1"), dur_s=0.22, trim_onset_thresh=0.05, preroll_ms=2.0), -1.5)
    rp_b2_a = apply_envelope(
        butter_filter(peak_normalize(slice_window(loader.oga("oga_sfx100_bell2"), dur_s=0.42, trim_onset_thresh=0.05), -1.5), "highpass", 1600.0, 2),
        1.0,
        0.16,
        26.0,
    )
    rp_b2_b = apply_envelope(
        resample_pitch(
            butter_filter(peak_normalize(slice_window(loader.oga("oga_sfx100_bell2"), dur_s=0.42, trim_onset_thresh=0.05), -1.5), "highpass", 1800.0, 2),
            1.25,
        ),
        1.0,
        0.20,
        28.0,
    )
    y = mix_layers([(rp_sw1, 0.85, 0.0), (rp_drw, 0.82, 0.01), (rp_b2_a, 0.72, 0.02), (rp_b2_b, 0.88, 0.085)], total_dur_s=0.68)
    y = high_shelf(y, 2800.0, 3.0)
    y = convolve_ir(y, cage_ir, wet=0.10, max_tail_s=0.22, extra_tail_s=0.08)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=0.5, fade_out_ms=26.0, limit_ceiling=0.44, drive=1.7)
    add(
        "riposte_return",
        "Riposte Return",
        "cues",
        "audio/combat/contact/riposte.wav",
        "Rising dual-harmonic steel release launching a caught bolt back at a weak point.",
        ["oga_kenney_draw2", "oga_swish_1", "oga_sfx100_bell2"],
        ["cage_ir"],
        y,
    )

    # 6. cue_block_tell (distinct metallic rising scrape + crisp iron clank + steel ping)
    bt_scr = apply_envelope(
        butter_filter(peak_normalize(slice_window(loader.oga("oga_scrape3"), dur_s=0.58, trim_onset_thresh=0.05), -1.5), "highpass", 1400.0, 2),
        8.0,
        None,
        24.0,
    )
    bt_clk = peak_normalize(slice_window(loader.oga("oga_mech_clank1"), dur_s=0.52, trim_onset_thresh=0.05, preroll_ms=2.0), -1.5)
    bt_cls = apply_envelope(
        butter_filter(peak_normalize(slice_window(loader.oga("oga_sn_clash3"), dur_s=0.45, trim_onset_thresh=0.05), -1.5), "highpass", 2200.0, 2),
        1.0,
        0.18,
        28.0,
    )
    y = mix_layers([(bt_scr, 0.82, 0.0), (bt_clk, 0.92, 0.16), (bt_cls, 0.78, 0.18)], total_dur_s=0.86)
    y = high_shelf(y, 2600.0, 3.0)
    y = convolve_ir(y, cage_ir, wet=0.10, max_tail_s=0.22, extra_tail_s=0.08)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=1.5, fade_out_ms=30.0, limit_ceiling=0.45, drive=1.7)
    add(
        "cue_block_tell",
        "Cue: Block Tell",
        "cues",
        None,
        "Sharp metallic blade scrape into a crisp iron clank telegraphing an incoming blockable blow.",
        ["oga_scrape3", "oga_mech_clank1", "oga_sn_clash3"],
        ["cage_ir"],
        y,
    )

    # 7. cue_dodge_tell (distinct low-mid gritty gravel scuff + warning bark + fast wind shear)
    dt_att = peak_normalize(slice_window(loader.oga("oga_cre2_attack1"), dur_s=0.19, trim_onset_thresh=0.05, preroll_ms=2.0), -1.5)
    dt_grv = peak_normalize(slice_window(loader.oga("oga_step_gravel"), dur_s=0.62, trim_onset_thresh=0.05, preroll_ms=2.0), -1.5)
    dt_sw5 = resample_pitch(peak_normalize(slice_window(loader.oga("oga_swish_5"), dur_s=0.25, trim_onset_thresh=0.04), -1.5), 0.78)
    y = mix_layers([(dt_att, 0.88, 0.0), (dt_grv, 0.88, 0.04), (dt_sw5, 0.95, 0.12)], total_dur_s=0.82)
    y = low_shelf(y, 350.0, 3.5)
    y = convolve_ir(y, vault_ir, wet=0.12, max_tail_s=0.26, extra_tail_s=0.08)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=1.0, fade_out_ms=30.0, limit_ceiling=0.45, drive=1.8)
    add(
        "cue_dodge_tell",
        "Cue: Dodge Tell",
        "cues",
        None,
        "Urgent predatory snort, gritty gravel scuff, and sweeping low wind shear signaling a lateral dodge.",
        ["oga_cre2_attack1", "oga_step_gravel", "oga_swish_5"],
        ["vault_ir"],
        y,
    )

    # 8. cue_volley_tell (3 rapid ascending crystalline pings + wing/cloth flutter + arcane shimmer)
    vt_clt = peak_normalize(slice_window(loader.oga("oga_kenney_cloth1"), dur_s=0.58, trim_onset_thresh=0.05), -2.0)
    vt_mg7 = apply_envelope(
        butter_filter(peak_normalize(slice_window(loader.oga("oga_magic7"), dur_s=0.65, trim_onset_thresh=0.05), -2.0), "highpass", 1800.0, 2),
        4.0,
        0.24,
        30.0,
    )
    b_base = butter_filter(peak_normalize(slice_window(loader.oga("oga_pwl_bell2"), dur_s=0.26, trim_onset_thresh=0.05), -1.5), "highpass", 1800.0, 2)
    p1 = apply_envelope(resample_pitch(b_base, 1.00), 0.8, 0.09, 18.0)
    p2 = apply_envelope(resample_pitch(b_base, 1.19), 0.8, 0.09, 18.0)
    p3 = apply_envelope(resample_pitch(b_base, 1.41), 0.8, 0.14, 24.0)
    y = mix_layers([(vt_clt, 0.65, 0.0), (vt_mg7, 0.58, 0.02), (p1, 0.80, 0.02), (p2, 0.85, 0.14), (p3, 0.95, 0.26)], total_dur_s=0.72)
    y = high_shelf(y, 3000.0, 3.0)
    y = convolve_ir(y, vault_ir, wet=0.14, max_tail_s=0.28, extra_tail_s=0.08)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=0.8, fade_out_ms=28.0, limit_ceiling=0.45, drive=1.6)
    add(
        "cue_volley_tell",
        "Cue: Volley Tell",
        "cues",
        None,
        "Three rapid ascending crystalline chimes over cloth flutter warning of an incoming projectile volley.",
        ["oga_kenney_cloth1", "oga_magic7", "oga_pwl_bell2"],
        ["vault_ir"],
        y,
    )

    return specs


# ---------------------------------------------------------------------------
# Manifest, cue-sources, and CREDITS.json updaters
# ---------------------------------------------------------------------------


def update_manifests_and_credits(
    enemy_specs: list[dict[str, Any]],
    combat_specs: list[dict[str, Any]],
    enemy_root: Path,
    weapon_root: Path,
    used_oga_ids: set[str],
) -> tuple[int, int]:
    # 1. Update enemies_and_horror/manifest.json & cue-sources.json (exact existing schema)
    e_manifest = json.loads(ENEMY_MANIFEST_PATH.read_text(encoding="utf-8"))
    e_sources = json.loads(ENEMY_CUE_SOURCES_PATH.read_text(encoding="utf-8"))
    e_by_id = {c["id"]: c for c in e_manifest["cues"]}
    e_order = [c["id"] for c in e_manifest["cues"]]

    for spec in enemy_specs:
        cid = spec["id"]
        wav_rel = f"wav/{cid}.wav"
        m = spec["metrics"]
        all_sources = sorted(set(spec["stems"] + [spec["ir"]]))
        prev = e_by_id.get(cid, {})
        e_by_id[cid] = {
            "id": cid,
            "name": spec["name"],
            "bank": "enemies_and_horror",
            "subgroup": spec["subgroup"],
            "wav": wav_rel,
            "duration_s": m["duration_s"],
            "sample_rate": SR,
            "channels": CHANNELS,
            "peak_dbfs": m["peak_dbfs"],
            "rms_dbfs": m["rms_dbfs"],
            "loop": bool(prev.get("loop", False)),
            "legacy_wav": prev.get("legacy_wav", None),
            "sources": all_sources,
            "description": spec["description"],
        }
        if cid not in e_order:
            e_order.append(cid)
        e_sources[cid] = {
            "wav": wav_rel,
            "stems": all_sources,
            "ir": spec["ir"],
            "description": spec["description"],
        }

    e_manifest["cues"] = [e_by_id[cid] for cid in e_order]
    ENEMY_MANIFEST_PATH.write_text(json.dumps(e_manifest, indent=2) + "\n", encoding="utf-8")
    ENEMY_CUE_SOURCES_PATH.write_text(json.dumps(e_sources, indent=2) + "\n", encoding="utf-8")

    # 2. Update ONLY the 8 upgraded cues in combat_weapons/manifest.json & cue-sources.json
    c_manifest = json.loads(COMBAT_MANIFEST_PATH.read_text(encoding="utf-8"))
    c_sources = json.loads(COMBAT_CUE_SOURCES_PATH.read_text(encoding="utf-8"))
    c_by_id = {c["id"]: c for c in c_manifest["cues"]}
    c_order = [c["id"] for c in c_manifest["cues"]]

    for spec in combat_specs:
        cid = spec["id"]
        wav_rel = f"wav/{cid}.wav"
        m = spec["metrics"]
        all_sources = sorted(set(spec["stems"] + spec["irs"]))
        c_by_id[cid] = {
            "id": cid,
            "name": spec["name"],
            "category": spec["category"],
            "wav": wav_rel,
            "duration_s": m["duration_s"],
            "sample_rate": SR,
            "channels": CHANNELS,
            "peak_dbfs": m["peak_dbfs"],
            "rms_dbfs": m["rms_dbfs"],
            "legacy_path": spec["legacy_path"],
            "sources": all_sources,
            "description": spec["description"],
        }
        c_sources[cid] = {
            "wav": wav_rel,
            "stems": spec["stems"],
            "irs": spec["irs"],
            "all_sources": all_sources,
        }

    c_manifest["cues"] = [c_by_id[cid] for cid in c_order]
    c_manifest["cue_count"] = len(c_manifest["cues"])
    COMBAT_MANIFEST_PATH.write_text(json.dumps(c_manifest, indent=2) + "\n", encoding="utf-8")
    COMBAT_CUE_SOURCES_PATH.write_text(json.dumps(c_sources, indent=2) + "\n", encoding="utf-8")

    # 3. Append newly used OGA stems into CREDITS.json (preserving all existing entries)
    credits = json.loads(CREDITS_PATH.read_text(encoding="utf-8"))
    e_cat = json.loads((enemy_root / "CATALOG.json").read_text(encoding="utf-8"))
    w_cat = json.loads((weapon_root / "CATALOG.json").read_text(encoding="utf-8"))

    packs_by_key: dict[tuple[str, str], dict[str, Any]] = {}
    for p in e_cat["packs"]:
        packs_by_key[("enemy", p["slug"])] = p
    for p in w_cat["packs"]:
        packs_by_key[("weapon", p["slug"])] = p

    cands_by_path: dict[str, dict[str, Any]] = {}
    for c in e_cat["candidates"] + w_cat["candidates"]:
        cands_by_path[c["local_path"]] = c

    existing_names = {s["name"] for s in credits["stems"]}
    added_count = 0

    for stem_id in sorted(used_oga_ids):
        if stem_id in existing_names:
            continue
        info = OGA_STEMS[stem_id]
        root_dir = enemy_root if info["root"] == "enemy" else weapon_root
        pack = packs_by_key[(info["root"], info["pack"])]
        abs_path = str(root_dir / info["rel"])
        cand = cands_by_path.get(abs_path)
        file_sha = cand["sha256"] if cand else sha256_file(Path(abs_path))
        dur_s = round(cand["ffprobe"]["duration_s"], 3) if cand else round(decode_mono_48k(Path(abs_path)).size / SR, 3)

        dl_url = pack["downloads"][0]["download_url"]
        raw_sha = pack["downloads"][0]["sha256"]
        for dl in pack["downloads"]:
            if dl["local_path"] == abs_path:
                dl_url = dl["download_url"]
                raw_sha = dl["sha256"]
                break
            if "extracted_dir" in dl and abs_path.startswith(dl["extracted_dir"]):
                dl_url = dl["download_url"]
                raw_sha = dl["sha256"]
                break

        prefix = "opengameart_cc0_enemies" if info["root"] == "enemy" else "opengameart_cc0"
        credits["stems"].append(
            {
                "name": stem_id,
                "file": f"{prefix}/{info['rel']}",
                "origin": "opengameart_cc0",
                "title": f"{pack['title']} — {Path(info['rel']).name}",
                "author": pack["author"],
                "license": "CC0-1.0",
                "url": pack["page_url"],
                "download_url": dl_url,
                "raw_sha256": raw_sha,
                "category": info["category"],
                "duration_s": dur_s,
                "sha256": file_sha,
            }
        )
        existing_names.add(stem_id)
        added_count += 1

    local_count = sum(1 for s in credits["stems"] if s.get("origin", "").startswith("local_"))
    dl_count = sum(1 for s in credits["stems"] if s.get("origin") == "downloaded_cc0")
    oga_count = sum(1 for s in credits["stems"] if s.get("origin") == "opengameart_cc0")
    credits["summary"] = {
        "total_stems": len(credits["stems"]),
        "local_stems": local_count,
        "downloaded_cc0_stems": dl_count,
        "opengameart_cc0_stems": oga_count,
        "impulse_responses": len(credits.get("impulse_responses", [])),
    }
    CREDITS_PATH.write_text(json.dumps(credits, indent=2) + "\n", encoding="utf-8")
    return added_count, oga_count


# ---------------------------------------------------------------------------
# Listening showcase reel (48 kHz mono FLAC)
# ---------------------------------------------------------------------------


def render_review_reel() -> dict[str, float]:
    """Render review/enemy-combat-sfx.flac showcasing all 24 enemy/horror + 8 combat cues."""
    events: list[tuple[np.ndarray, float, float]] = []
    t = 0.25

    def place(wav_dir: Path, cid: str, gap_s: float = 0.28) -> None:
        nonlocal t
        wav = read_pcm16_wav(wav_dir / f"{cid}.wav")
        events.append((wav, 1.0, t))
        t += (wav.size / SR) + gap_s

    # Section 1: 6 Night Studies (Alert -> Attack pairs)
    for study in [
        "study01_caisson",
        "study02_meridian",
        "study03_orchard",
        "study04_glaze",
        "study05_velvet",
        "study06_carbon",
    ]:
        place(ENEMY_WAV_DIR, f"{study}_alert", 0.18)
        place(ENEMY_WAV_DIR, f"{study}_attack", 0.45)

    t += 0.40

    # Section 2: Mimic & Doppelganger
    for cid in [
        "mimic_creak_lure",
        "mimic_jaw_snap",
        "mimic_defeat",
        "doppelganger_whisper",
        "doppelganger_mirror_strike",
        "doppelganger_shatter",
    ]:
        place(ENEMY_WAV_DIR, cid, 0.30)

    t += 0.40

    # Section 3: Shared Enemy & Anatomy States
    for cid in [
        "enemy_tackle_scuff",
        "enemy_stagger_open",
        "arterial_rupture",
        "bone_splinter_break",
        "weakpoint_expose_pulse",
        "enemy_defeat_collapse",
    ]:
        place(ENEMY_WAV_DIR, cid, 0.28)

    t += 0.50

    # Section 4: 8 Remaining Combat & Tactical Cues
    for cid in [
        "crossbow_loose",
        "relic_cast",
        "contact_cast_rune",
        "intercept_catch",
        "riposte_return",
        "cue_block_tell",
        "cue_dodge_tell",
        "cue_volley_tell",
    ]:
        place(COMBAT_WAV_DIR, cid, 0.30)

    reel = mix_layers(events)
    reel = finalize_cue(reel, peak_dbfs=-1.5, hp_hz=25.0, attack_ms=2.0, fade_out_ms=60.0, drive=1.0)
    pcm = np.clip(np.rint(reel * 32767.0), -32768, 32767).astype("<i2")

    REVIEW_REEL_PATH.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(
        [
            "ffmpeg",
            "-nostdin",
            "-y",
            "-v",
            "error",
            "-f",
            "s16le",
            "-ar",
            str(SR),
            "-ac",
            "1",
            "-i",
            "-",
            "-c:a",
            "flac",
            "-compression_level",
            "8",
            str(REVIEW_REEL_PATH),
        ],
        input=pcm.tobytes(),
        check=True,
    )
    return measure_cue(reel)


def main() -> int:
    parser = argparse.ArgumentParser(description="Build 48 kHz CC0 enemy & remaining combat SFX.")
    parser.add_argument(
        "--enemy-sources",
        type=Path,
        default=Path("/tmp/vesper_oga_cc0_enemies"),
        help="Path to OpenGameArt CC0 enemy catalog root (default: /tmp/vesper_oga_cc0_enemies).",
    )
    parser.add_argument(
        "--weapon-sources",
        type=Path,
        default=Path("/tmp/vesper_oga_cc0"),
        help="Path to OpenGameArt CC0 weapon catalog root (default: /tmp/vesper_oga_cc0).",
    )
    parser.add_argument("--no-reel", action="store_true", help="Skip rendering review/enemy-combat-sfx.flac.")
    args = parser.parse_args()

    for label, p in [("enemy-sources", args.enemy_sources), ("weapon-sources", args.weapon_sources)]:
        if not (p / "CATALOG.json").is_file():
            print(f"ERROR: Missing CATALOG.json under --{label} ({p})", file=sys.stderr)
            return 1

    loader = StemLoader(args.enemy_sources, args.weapon_sources)
    enemy_specs = build_enemy_cues(loader)
    combat_specs = build_remaining_combat_cues(loader)

    for spec in enemy_specs:
        out_path = ENEMY_WAV_DIR / f"{spec['id']}.wav"
        write_pcm16_wav(out_path, spec["audio"])
        spec["metrics"] = measure_cue(read_pcm16_wav(out_path))

    for spec in combat_specs:
        out_path = COMBAT_WAV_DIR / f"{spec['id']}.wav"
        write_pcm16_wav(out_path, spec["audio"])
        spec["metrics"] = measure_cue(read_pcm16_wav(out_path))

    added_oga, total_oga = update_manifests_and_credits(
        enemy_specs, combat_specs, args.enemy_sources, args.weapon_sources, loader.used_oga
    )

    print(
        f"Built {len(enemy_specs)} enemy cues + {len(combat_specs)} combat cues = "
        f"{len(enemy_specs) + len(combat_specs)} cues ({len(loader.used_oga)} OGA stems used; "
        f"{added_oga} newly appended to CREDITS.json, {total_oga} total OGA CC0 stems).\n"
    )
    print(f"{'Bank':7s} | {'Cue ID':26s} | {'Dur(s)':>6s} | {'Peak':>6s} | {'RMS':>6s} | {'DC':>8s} | {'Cent(Hz)':>8s}")
    print("-" * 82)
    for bank_tag, group in [("enemy", enemy_specs), ("combat", combat_specs)]:
        for spec in group:
            m = spec["metrics"]
            print(
                f"{bank_tag:7s} | {spec['id']:26s} | {m['duration_s']:6.3f} | {m['peak_dbfs']:6.2f} | "
                f"{m['rms_dbfs']:6.2f} | {m['dc_offset']:+8.5f} | {m['spectral_centroid_hz']:8.1f}"
            )

    if not args.no_reel:
        rm = render_review_reel()
        print(
            f"\nRendered review reel: {REVIEW_REEL_PATH} "
            f"({rm['duration_s']:.2f}s, peak {rm['peak_dbfs']:.2f} dBFS, RMS {rm['rms_dbfs']:.2f} dBFS)"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
