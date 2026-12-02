#!/usr/bin/env python3
# /// script
# requires-python = ">=3.10"
# dependencies = [
#   "numpy",
#   "scipy",
# ]
# ///
"""Offline reproducible DSP & rhythm-combat remix pipeline for Vesper Ossuary.

Reads verified CC0 OpenGameArt.org recordings from ``--sources`` (default
``/tmp/vesper_oga_cc0``) plus local archived impulse responses / stems in
``audio/foley/sources/``, and renders:
  - 9 improved melee cues (swings, thrusts, sweeps, edge/weakpoint/blunt/parry/counter)
  - 9 improved gunshot, firearm-action, and 5-ammo report cues
  - 6 new rhythm-combat remixed cues engineered for unmistakable audible
    separation between on-beat hit, off-beat hit, and clear miss
  - Updated ``prototypes/sfx_redesign/combat_weapons/manifest.json``,
    ``cue-sources.json``, and ``prototypes/sfx_redesign/sources/CREDITS.json``
  - 48 kHz mono listening showcase reel ``review/weapon-rhythm-sfx.flac``

All other existing cues in ``prototypes/sfx_redesign/combat_weapons/wav/`` are
preserved untouched.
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
BANK_DIR = ROOT / "prototypes/sfx_redesign/combat_weapons"
WAV_DIR = BANK_DIR / "wav"
MANIFEST_PATH = BANK_DIR / "manifest.json"
CUE_SOURCES_PATH = BANK_DIR / "cue-sources.json"
CREDITS_PATH = ROOT / "prototypes/sfx_redesign/sources/CREDITS.json"
LOCAL_FOLEY_DIR = ROOT / "audio/foley/sources"
REVIEW_REEL_PATH = ROOT / "review/weapon-rhythm-sfx.flac"

SR = 48000
CHANNELS = 1

# Verified OpenGameArt CC0 source registry (relative to --sources root).
# Every entry maps a stable stem ID to its relative path in /tmp/vesper_oga_cc0/
# and its pack slug in CATALOG.json.
OGA_STEMS: dict[str, dict[str, str]] = {
    # Melee swings & swishes
    "oga_rpg_swing1": {
        "rel": "rpg_sound_pack/extracted/RPG Sound Pack/battle/swing.wav",
        "pack": "rpg_sound_pack",
        "category": "melee_swing",
    },
    "oga_rpg_swing2": {
        "rel": "rpg_sound_pack/extracted/RPG Sound Pack/battle/swing2.wav",
        "pack": "rpg_sound_pack",
        "category": "melee_swing",
    },
    "oga_rpg_swing3": {
        "rel": "rpg_sound_pack/extracted/RPG Sound Pack/battle/swing3.wav",
        "pack": "rpg_sound_pack",
        "category": "melee_swing",
    },
    "oga_rpg_unsheathe2": {
        "rel": "rpg_sound_pack/extracted/RPG Sound Pack/battle/sword-unsheathe2.wav",
        "pack": "rpg_sound_pack",
        "category": "melee_blade_ring",
    },
    "oga_rpg_metal_ringing": {
        "rel": "rpg_sound_pack/extracted/RPG Sound Pack/inventory/metal-ringing.wav",
        "pack": "rpg_sound_pack",
        "category": "melee_parry_clang",
    },
    "oga_swish_1": {
        "rel": "swishes_sound_pack/extracted/swishes/swish-1.wav",
        "pack": "swishes_sound_pack",
        "category": "melee_swing",
    },
    "oga_swish_5": {
        "rel": "swishes_sound_pack/extracted/swishes/swish-5.wav",
        "pack": "swishes_sound_pack",
        "category": "melee_swing",
    },
    "oga_swish_10": {
        "rel": "swishes_sound_pack/extracted/swishes/swish-10.wav",
        "pack": "swishes_sound_pack",
        "category": "melee_whiff",
    },
    "oga_swish_12": {
        "rel": "swishes_sound_pack/extracted/swishes/swish-12.wav",
        "pack": "swishes_sound_pack",
        "category": "melee_whiff",
    },
    "oga_sn_sword1": {
        "rel": "20_sword_sound_effects/extracted/sword - StarNinjas/sword.1.ogg",
        "pack": "20_sword_sound_effects",
        "category": "melee_slash",
    },
    "oga_sn_sword3": {
        "rel": "20_sword_sound_effects/extracted/sword - StarNinjas/sword.3.ogg",
        "pack": "20_sword_sound_effects",
        "category": "melee_slash",
    },
    "oga_sn_sword5": {
        "rel": "20_sword_sound_effects/extracted/sword - StarNinjas/sword.5.ogg",
        "pack": "20_sword_sound_effects",
        "category": "melee_slash",
    },
    "oga_sn_sword8": {
        "rel": "20_sword_sound_effects/extracted/sword - StarNinjas/sword.8.ogg",
        "pack": "20_sword_sound_effects",
        "category": "melee_slash",
    },
    "oga_sn_clash3": {
        "rel": "20_sword_sound_effects/extracted/sword_clash.3.ogg",
        "pack": "20_sword_sound_effects",
        "category": "melee_parry_clang",
    },
    "oga_sn_clash7": {
        "rel": "20_sword_sound_effects/extracted/sword_clash.7.ogg",
        "pack": "20_sword_sound_effects",
        "category": "melee_parry_clang",
    },
    # Melee impacts & breaks
    "oga_remaxim_sword": {
        "rel": "3_melee_sounds/extracted/melee sounds/sword sound.wav",
        "pack": "3_melee_sounds",
        "category": "melee_slash",
    },
    "oga_remaxim_melee": {
        "rel": "3_melee_sounds/extracted/melee sounds/melee sound.wav",
        "pack": "3_melee_sounds",
        "category": "melee_impact_blunt",
    },
    "oga_remaxim_animal": {
        "rel": "3_melee_sounds/extracted/melee sounds/animal melee sound.wav",
        "pack": "3_melee_sounds",
        "category": "melee_impact_visceral",
    },
    "oga_sn_impact3": {
        "rel": "10_impact_shield_blocks/extracted/impact.3.ogg",
        "pack": "10_impact_shield_blocks",
        "category": "melee_impact_blunt",
    },
    "oga_sn_impact5": {
        "rel": "10_impact_shield_blocks/extracted/impact.5.ogg",
        "pack": "10_impact_shield_blocks",
        "category": "melee_impact_blunt",
    },
    "oga_sn_impact8": {
        "rel": "10_impact_shield_blocks/extracted/impact.8.ogg",
        "pack": "10_impact_shield_blocks",
        "category": "melee_glancing_dull",
    },
    "oga_bfh_breaking1": {
        "rel": "75_cc0_breaking_falling_hit/extracted/bfh1_breaking_01.ogg",
        "pack": "75_cc0_breaking_falling_hit",
        "category": "melee_impact_bone",
    },
    "oga_bfh_breaking2": {
        "rel": "75_cc0_breaking_falling_hit/extracted/bfh1_breaking_02.ogg",
        "pack": "75_cc0_breaking_falling_hit",
        "category": "melee_impact_bone",
    },
    "oga_bfh_wood_break1": {
        "rel": "75_cc0_breaking_falling_hit/extracted/bfh1_wood_breaking_01.ogg",
        "pack": "75_cc0_breaking_falling_hit",
        "category": "melee_impact_bone",
    },
    "oga_bfh_wood_break3": {
        "rel": "75_cc0_breaking_falling_hit/extracted/bfh1_wood_breaking_03.ogg",
        "pack": "75_cc0_breaking_falling_hit",
        "category": "melee_impact_bone",
    },
    "oga_bfh_metal_hit1": {
        "rel": "75_cc0_breaking_falling_hit/extracted/bfh1_metal_hit_01.ogg",
        "pack": "75_cc0_breaking_falling_hit",
        "category": "melee_parry_clang",
    },
    "oga_bfh_hit10": {
        "rel": "75_cc0_breaking_falling_hit/extracted/bfh1_hit_10.ogg",
        "pack": "75_cc0_breaking_falling_hit",
        "category": "melee_glancing_dull",
    },
    "oga_bfh_wood_hit2": {
        "rel": "75_cc0_breaking_falling_hit/extracted/bfh1_wood_hit_02.ogg",
        "pack": "75_cc0_breaking_falling_hit",
        "category": "melee_glancing_dull",
    },
    "oga_bfh_rock_hit1": {
        "rel": "75_cc0_breaking_falling_hit/extracted/bfh1_rock_hit_01.ogg",
        "pack": "75_cc0_breaking_falling_hit",
        "category": "melee_impact_blunt",
    },
    "oga_rpg80_blade1": {
        "rel": "80_cc0_rpg_sfx/extracted/blade_01.ogg",
        "pack": "80_cc0_rpg_sfx",
        "category": "melee_blade_ring",
    },
    "oga_rpg80_metal1": {
        "rel": "80_cc0_rpg_sfx/extracted/metal_01.ogg",
        "pack": "80_cc0_rpg_sfx",
        "category": "rhythm_on_beat_metal",
    },
    "oga_rpg80_lock1": {
        "rel": "80_cc0_rpg_sfx/extracted/lock_01.ogg",
        "pack": "80_cc0_rpg_sfx",
        "category": "rhythm_miss_click",
    },
    # Firearms & mechanical actions
    "oga_kurt_black_powder": {
        "rel": "gunshots_kurt/Black_Powder.wav",
        "pack": "gunshots_kurt",
        "category": "firearm_black_powder",
    },
    "oga_kurt_22_pistol": {
        "rel": "gunshots_kurt/22_Pistol.wav",
        "pack": "gunshots_kurt",
        "category": "firearm_pistol",
    },
    "oga_kurt_22_magnum": {
        "rel": "gunshots_kurt/22_Magnum.wav",
        "pack": "gunshots_kurt",
        "category": "firearm_pistol",
    },
    "oga_kurt_unknown": {
        "rel": "gunshots_kurt/Unkown.wav",
        "pack": "gunshots_kurt",
        "category": "firearm_rifle",
    },
    "oga_tabasco_cz": {
        "rel": "gunshot_sounds_tabasco/extracted/sounds/cz.wav",
        "pack": "gunshot_sounds_tabasco",
        "category": "firearm_pistol",
    },
    "oga_tabasco_mosin": {
        "rel": "gunshot_sounds_tabasco/extracted/sounds/mosin.wav",
        "pack": "gunshot_sounds_tabasco",
        "category": "firearm_rifle",
    },
    "oga_tabasco_shotty": {
        "rel": "gunshot_sounds_tabasco/extracted/sounds/shotty.wav",
        "pack": "gunshot_sounds_tabasco",
        "category": "firearm_shotgun",
    },
    "oga_tabasco_sks": {
        "rel": "gunshot_sounds_tabasco/extracted/sounds/sks.wav",
        "pack": "gunshot_sounds_tabasco",
        "category": "firearm_rifle",
    },
    "oga_bang_shot2": {
        "rel": "25_cc0_bang_firework/extracted/shot_02.ogg",
        "pack": "25_cc0_bang_firework",
        "category": "firearm_shot_layer",
    },
    "oga_bang_shot3": {
        "rel": "25_cc0_bang_firework/extracted/shot_03.ogg",
        "pack": "25_cc0_bang_firework",
        "category": "firearm_shot_layer",
    },
    "oga_bang_cannon1": {
        "rel": "25_cc0_bang_firework/extracted/cannon_01.ogg",
        "pack": "25_cc0_bang_firework",
        "category": "firearm_heavy_ammo",
    },
    "oga_bang_bang5": {
        "rel": "25_cc0_bang_firework/extracted/bang_05.ogg",
        "pack": "25_cc0_bang_firework",
        "category": "firearm_shot_layer",
    },
    "oga_springy_cock": {
        "rel": "gun_reload_springyspringo/shotguncock_0.wav",
        "pack": "gun_reload_springyspringo",
        "category": "firearm_mech_cock",
    },
    "oga_bmac_clipload1": {
        "rel": "gun_reload_bmaczero/clipload1.wav",
        "pack": "gun_reload_bmaczero",
        "category": "firearm_mech_click",
    },
    "oga_bmac_clipload2": {
        "rel": "gun_reload_bmaczero/clipload2.wav",
        "pack": "gun_reload_bmaczero",
        "category": "firearm_mech_click",
    },
    "oga_bmac_singlebullet1": {
        "rel": "gun_reload_bmaczero/singlebullet1.wav",
        "pack": "gun_reload_bmaczero",
        "category": "firearm_mech_click",
    },
    "oga_zer0_rack": {
        "rel": "shotgun_reload_zer0sol/extracted/ShotgunSounds/Rack.mp3",
        "pack": "shotgun_reload_zer0sol",
        "category": "firearm_mech_cock",
    },
    "oga_pauliuw_dryfire": {
        "rel": "gun_reload_lock_click/gun_reload_lock_or_click_sound.mp3",
        "pack": "gun_reload_lock_click",
        "category": "firearm_dry_fire",
    },
    # Rhythm-combat remix ingredients
    "oga_pwl_bell2": {
        "rel": "bell_dings_chimes/bell_ding2.wav",
        "pack": "bell_dings_chimes",
        "category": "rhythm_on_beat_chime",
    },
    "oga_sfx100_bell1": {
        "rel": "100_cc0_sfx/extracted/bell_01.ogg",
        "pack": "100_cc0_sfx",
        "category": "rhythm_on_beat_chime",
    },
    "oga_sfx100_bell2": {
        "rel": "100_cc0_sfx/extracted/bell_02.ogg",
        "pack": "100_cc0_sfx",
        "category": "rhythm_on_beat_chime",
    },
    "oga_sfx100_slam1": {
        "rel": "100_cc0_sfx/extracted/slam_01.ogg",
        "pack": "100_cc0_sfx",
        "category": "rhythm_impact_body",
    },
    "oga_sfx100v2_air2": {
        "rel": "100_cc0_sfx_2/extracted/sfx100v2_air_02.ogg",
        "pack": "100_cc0_sfx_2",
        "category": "rhythm_miss_whiff",
    },
    "oga_sfx100v2_metal_hit2": {
        "rel": "100_cc0_sfx_2/extracted/sfx100v2_metal_hit_02.ogg",
        "pack": "100_cc0_sfx_2",
        "category": "rhythm_on_beat_metal",
    },
    "oga_sfx100v2_wood_hit1": {
        "rel": "100_cc0_sfx_2/extracted/sfx100v2_wood_hit_01.ogg",
        "pack": "100_cc0_sfx_2",
        "category": "rhythm_off_beat_dull",
    },
    "oga_ogrebane_metal1": {
        "rel": "wood_and_metal_vol2/extracted/wood_and_metal_vol.2/metal1.aif",
        "pack": "wood_and_metal_vol2",
        "category": "rhythm_on_beat_metal",
    },
    "oga_ogrebane_metal3": {
        "rel": "wood_and_metal_vol2/extracted/wood_and_metal_vol.2/metal3.aif",
        "pack": "wood_and_metal_vol2",
        "category": "rhythm_on_beat_metal",
    },
    "oga_dawith_zipclick": {
        "rel": "zippo_click/zipclick.flac",
        "pack": "zippo_click",
        "category": "rhythm_miss_click",
    },
}


# ---------------------------------------------------------------------------
# Audio I/O & DSP primitives
# ---------------------------------------------------------------------------


def decode_mono_48k(path: Path) -> np.ndarray:
    """Decode any audio file to 48 kHz mono float64 via FFmpeg."""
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
    """Extract a time window, optionally trimming leading silence before onset."""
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
    """Pitch-shift / time-scale by resampling (rate > 1 = higher & shorter)."""
    if abs(rate - 1.0) < 1e-6 or x.size < 4:
        return x.copy()
    new_len = max(4, int(round(x.size / rate)))
    return signal.resample_poly(x, new_len, x.size) if new_len < 160000 and x.size < 160000 else np.interp(
        np.linspace(0, x.size - 1, new_len), np.arange(x.size), x
    )


def butter_filter(
    x: np.ndarray,
    btype: str,
    cutoff_hz: float | tuple[float, float],
    order: int = 4,
) -> np.ndarray:
    """Zero-phase or causal Butterworth filter (using sosfilt for natural transient phase)."""
    nyq = 0.5 * SR
    if isinstance(cutoff_hz, tuple):
        wn = [max(10.0, cutoff_hz[0]) / nyq, min(nyq * 0.98, cutoff_hz[1]) / nyq]
    else:
        wn = min(0.98, max(10.0 / nyq, cutoff_hz / nyq))
    sos = signal.butter(order, wn, btype=btype, output="sos")
    return signal.sosfilt(sos, x)


def high_shelf(x: np.ndarray, freq_hz: float, gain_db: float) -> np.ndarray:
    """Simple 2-band high-shelf boost/cut."""
    if abs(gain_db) < 1e-3:
        return x.copy()
    hi = butter_filter(x, "highpass", freq_hz, order=2)
    lo = x - hi
    g = 10.0 ** (gain_db / 20.0)
    return lo + hi * g


def low_shelf(x: np.ndarray, freq_hz: float, gain_db: float) -> np.ndarray:
    """Simple 2-band low-shelf boost/cut."""
    if abs(gain_db) < 1e-3:
        return x.copy()
    lo = butter_filter(x, "lowpass", freq_hz, order=2)
    hi = x - lo
    g = 10.0 ** (gain_db / 20.0)
    return lo * g + hi


def apply_envelope(
    x: np.ndarray,
    attack_ms: float = 1.0,
    decay_tau_s: float | None = None,
    fade_out_ms: float = 18.0,
) -> np.ndarray:
    """Shape onset attack, optional exponential decay tail, and clean fade-out."""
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
    """Normalize peak amplitude to target_dbfs."""
    pk = float(np.max(np.abs(x)))
    if pk <= 1e-12:
        return x.copy()
    target = 10.0 ** (target_dbfs / 20.0)
    return x * (target / pk)


def soft_drive(x: np.ndarray, drive: float = 1.4) -> np.ndarray:
    """Gentle tanh saturation for punch without harsh clipping."""
    if drive <= 1.0:
        return x.copy()
    pk = float(np.max(np.abs(x)))
    if pk <= 1e-12:
        return x.copy()
    norm = x / pk
    return np.tanh(norm * drive) / math.tanh(drive) * pk


def punch_limit(x: np.ndarray, ceiling_ratio: float = 0.55, drive: float = 2.5) -> np.ndarray:
    """Tame ultra-spiky single-sample transients (e.g. real gunshot recordings) to bring up punchy body."""
    pk = float(np.max(np.abs(x)))
    if pk <= 1e-12:
        return x.copy()
    y = x / pk
    # Smooth envelope follower (2ms attack, 35ms release) for musical gain reduction
    n = y.size
    a_att = math.exp(-1.0 / (0.002 * SR))
    a_rel = math.exp(-1.0 / (0.035 * SR))
    abs_y = np.abs(y)
    # Fast vectorized approximation via max-pooled envelope smoothed with causal IIR
    b_rel = [1.0 - a_rel]
    a_rel_c = [1.0, -a_rel]
    env = signal.lfilter(b_rel, a_rel_c, abs_y)
    env = np.maximum(env, abs_y * 0.65)
    gain = np.where(env > ceiling_ratio, (ceiling_ratio + (env - ceiling_ratio) * 0.25) / (env + 1e-12), 1.0)
    y = y * gain
    if drive > 1.0:
        y = np.tanh(y * drive) / math.tanh(drive)
    return y * pk


def convolve_ir(
    x: np.ndarray,
    ir: np.ndarray,
    wet: float = 0.12,
    max_tail_s: float = 0.35,
    extra_tail_s: float = 0.14,
) -> np.ndarray:
    """Blend subtle architectural impulse response."""
    if wet <= 0.0 or ir.size == 0:
        return x.copy()
    ir_len = min(ir.size, int(round(max_tail_s * SR)))
    ir_trim = ir[:ir_len].copy()
    ir_trim = apply_envelope(ir_trim, attack_ms=0.5, fade_out_ms=30.0)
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
    """Mix (signal, gain_linear, delay_s) tuples into a single mono buffer."""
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
    attack_ms: float = 0.8,
    fade_out_ms: float = 18.0,
    drive: float = 1.0,
) -> np.ndarray:
    """Final DC removal, sub-rumble high-pass, micro-fades, optional gentle drive, and peak normalization."""
    y = x.astype(np.float64)
    y -= float(np.mean(y))
    if hp_hz > 0.0:
        y = butter_filter(y, "highpass", hp_hz, order=2)
    y -= float(np.mean(y))
    if drive > 1.0:
        y = soft_drive(y, drive=drive)
    y = apply_envelope(y, attack_ms=attack_ms, fade_out_ms=fade_out_ms)
    y = peak_normalize(y, target_dbfs=peak_dbfs)
    # Final DC check after fades
    y -= float(np.mean(y))
    # Ensure strict peak ceiling <= peak_dbfs
    pk = float(np.max(np.abs(y)))
    lim = 10.0 ** (peak_dbfs / 20.0)
    if pk > lim:
        y *= lim / pk
    return y


def write_pcm16_wav(path: Path, x: np.ndarray) -> None:
    """Write strictly 48 kHz mono 16-bit signed PCM WAV."""
    path.parent.mkdir(parents=True, exist_ok=True)
    pcm = np.clip(np.rint(x * 32767.0), -32768, 32767).astype("<i2")
    with wave.open(str(path), "wb") as wf:
        wf.setnchannels(CHANNELS)
        wf.setsampwidth(2)
        wf.setframerate(SR)
        wf.writeframes(pcm.tobytes())


def read_pcm16_wav(path: Path) -> np.ndarray:
    """Read a PCM16 mono WAV as float64 in [-1, 1]."""
    with wave.open(str(path), "rb") as wf:
        assert wf.getnchannels() == 1, f"{path} is not mono"
        assert wf.getframerate() == SR, f"{path} is not {SR} Hz"
        assert wf.getsampwidth() == 2, f"{path} is not PCM16"
        raw = wf.readframes(wf.getnframes())
    return np.frombuffer(raw, dtype="<i2").astype(np.float64) / 32768.0


def measure_cue(x: np.ndarray) -> dict[str, float]:
    """Compute objective acoustic metrics for a mono 48 kHz cue."""
    dur_s = x.size / SR
    peak = float(np.max(np.abs(x))) if x.size else 0.0
    rms = float(np.sqrt(np.mean(x ** 2))) if x.size else 0.0
    dc = float(np.mean(x)) if x.size else 0.0
    peak_dbfs = 20.0 * math.log10(max(peak, 1e-12))
    rms_dbfs = 20.0 * math.log10(max(rms, 1e-12))

    # Spectral centroid & >2.5 kHz energy ratio over the active energy window
    win = np.hanning(x.size) if x.size >= 32 else np.ones(x.size)
    spec = np.abs(np.fft.rfft(x * win))
    power = spec ** 2
    freqs = np.fft.rfftfreq(x.size, 1.0 / SR)
    total_pow = float(np.sum(power)) + 1e-18
    centroid_hz = float(np.sum(freqs * spec) / (np.sum(spec) + 1e-18))
    hi_ratio = float(np.sum(power[freqs >= 2500.0]) / total_pow)

    return {
        "duration_s": round(dur_s, 3),
        "peak_dbfs": round(peak_dbfs, 2),
        "rms_dbfs": round(rms_dbfs, 2),
        "dc_offset": round(dc, 6),
        "spectral_centroid_hz": round(centroid_hz, 1),
        "energy_gt_2500hz_pct": round(hi_ratio * 100.0, 1),
    }


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


# ---------------------------------------------------------------------------
# Cue recipe definitions
# ---------------------------------------------------------------------------


class StemLoader:
    def __init__(self, oga_root: Path):
        self.oga_root = oga_root
        self._cache: dict[str, np.ndarray] = {}
        self.used_oga: set[str] = set()
        self.used_local: set[str] = set()

    def oga(self, stem_id: str) -> np.ndarray:
        if stem_id not in self._cache:
            rel = OGA_STEMS[stem_id]["rel"]
            self._cache[stem_id] = decode_mono_48k(self.oga_root / rel)
        self.used_oga.add(stem_id)
        return self._cache[stem_id]

    def local(self, name: str) -> np.ndarray:
        key = f"local:{name}"
        if key not in self._cache:
            self._cache[key] = decode_mono_48k(LOCAL_FOLEY_DIR / f"{name}.flac")
        self.used_local.add(name)
        return self._cache[key]


def build_all_cues(loader: StemLoader) -> list[dict[str, Any]]:
    """Render all 18 improved weapon/contact/ammo cues + 6 new rhythm cues."""
    cage_ir = loader.local("cage_ir")
    vault_ir = loader.local("vault_ir")

    specs: list[dict[str, Any]] = []

    def add(
        cue_id: str,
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
                "id": cue_id,
                "name": name,
                "category": category,
                "legacy_path": legacy_path,
                "description": description,
                "stems": sorted(set(stems)),
                "irs": sorted(set(irs)),
                "audio": audio,
            }
        )

    # =======================================================================
    # GROUP A: 9 IMPROVED MELEE CUES
    # =======================================================================

    # 1. sword_sabre_swing
    s1 = peak_normalize(slice_window(loader.oga("oga_swish_1"), dur_s=0.22, trim_onset_thresh=0.05), -2.0)
    s2 = peak_normalize(slice_window(loader.oga("oga_rpg_swing1"), dur_s=0.28, trim_onset_thresh=0.05), -2.0)
    s3 = butter_filter(
        peak_normalize(slice_window(loader.oga("oga_sn_sword3"), dur_s=0.45, trim_onset_thresh=0.06), -2.0),
        "highpass",
        1800.0,
        order=2,
    )
    y = mix_layers([(s1, 0.85, 0.0), (s2, 0.65, 0.015), (s3, 0.42, 0.02)], total_dur_s=0.48)
    y = convolve_ir(y, cage_ir, wet=0.10, max_tail_s=0.25)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=1.5, fade_out_ms=25.0, drive=1.15)
    add(
        "sword_sabre_swing",
        "Sabre Swing",
        "weapons",
        "audio/combat/weapon/hourhand_rapier-swing.wav",
        "Curved steel sabre air-cut layered from real CC0 blade swishes with high steel edge shimmer.",
        ["oga_swish_1", "oga_rpg_swing1", "oga_sn_sword3"],
        ["cage_ir"],
        y,
    )

    # 2. sword_estoc_thrust
    s1 = peak_normalize(slice_window(loader.oga("oga_sn_sword8"), dur_s=0.42, trim_onset_thresh=0.06), -2.0)
    s2 = peak_normalize(slice_window(loader.oga("oga_swish_12"), dur_s=0.16, trim_onset_thresh=0.05), -2.0)
    s3 = butter_filter(
        peak_normalize(slice_window(loader.oga("oga_rpg_unsheathe2"), dur_s=0.35, trim_onset_thresh=0.05), -2.0),
        "highpass",
        2400.0,
        order=2,
    )
    y = mix_layers([(s2, 0.90, 0.0), (s1, 0.72, 0.01), (s3, 0.45, 0.015)], total_dur_s=0.44)
    y = convolve_ir(y, cage_ir, wet=0.10, max_tail_s=0.22)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=1.0, fade_out_ms=22.0, drive=1.15)
    add(
        "sword_estoc_thrust",
        "Estoc Thrust",
        "weapons",
        "audio/combat/weapon/hourhand_rapier-swing.wav",
        "High-velocity piercing thrust with crisp steel needle glint and fast air dart.",
        ["oga_sn_sword8", "oga_swish_12", "oga_rpg_unsheathe2"],
        ["cage_ir"],
        y,
    )

    # 3. polearm_sweep
    s1 = resample_pitch(
        peak_normalize(slice_window(loader.oga("oga_swish_5"), dur_s=0.25, trim_onset_thresh=0.04), -2.0),
        0.78,
    )
    s2 = resample_pitch(
        peak_normalize(slice_window(loader.oga("oga_rpg_swing2"), dur_s=0.25, trim_onset_thresh=0.04), -2.0),
        0.82,
    )
    s3 = butter_filter(
        peak_normalize(slice_window(loader.oga("oga_sn_sword5"), dur_s=0.58, trim_onset_thresh=0.05), -2.0),
        "bandpass",
        (600.0, 5500.0),
        order=2,
    )
    y = mix_layers([(s1, 0.95, 0.0), (s2, 0.75, 0.03), (s3, 0.45, 0.04)], total_dur_s=0.64)
    y = low_shelf(y, 320.0, 3.5)
    y = convolve_ir(y, vault_ir, wet=0.12, max_tail_s=0.28)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=2.0, fade_out_ms=30.0, drive=1.15)
    add(
        "polearm_sweep",
        "Polearm Broad Sweep",
        "weapons",
        "audio/combat/weapon/last_processional-swing.wav",
        "Heavy two-handed polearm shaft air displacement with low-mid weight and broad steel arc.",
        ["oga_swish_5", "oga_rpg_swing2", "oga_sn_sword5"],
        ["vault_ir"],
        y,
    )

    # 4. polearm_overhead
    s1 = resample_pitch(
        peak_normalize(slice_window(loader.oga("oga_rpg_swing3"), dur_s=0.26, trim_onset_thresh=0.04), -2.0),
        0.76,
    )
    s2 = resample_pitch(
        peak_normalize(slice_window(loader.oga("oga_sn_sword1"), dur_s=0.58, trim_onset_thresh=0.05), -2.0),
        0.86,
    )
    s3 = butter_filter(
        peak_normalize(slice_window(loader.oga("oga_bfh_rock_hit1"), dur_s=0.16, trim_onset_thresh=0.05), -2.0),
        "lowpass",
        900.0,
        order=2,
    )
    y = mix_layers([(s1, 1.0, 0.0), (s2, 0.65, 0.025), (s3, 0.35, 0.14)], total_dur_s=0.72)
    y = low_shelf(y, 280.0, 4.0)
    y = convolve_ir(y, vault_ir, wet=0.14, max_tail_s=0.30)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=2.0, fade_out_ms=32.0, drive=1.2)
    add(
        "polearm_overhead",
        "Polearm Overhead Cleave",
        "weapons",
        "audio/combat/weapon/last_processional-swing.wav",
        "Weighted downward polearm arc with deep air drop and heavy cleaving momentum.",
        ["oga_rpg_swing3", "oga_sn_sword1", "oga_bfh_rock_hit1"],
        ["vault_ir"],
        y,
    )

    # 5. contact_edge
    s1 = peak_normalize(slice_window(loader.oga("oga_remaxim_sword"), dur_s=0.45, trim_onset_thresh=0.05), -2.0)
    s2 = peak_normalize(slice_window(loader.oga("oga_rpg80_blade1"), dur_s=0.30, trim_onset_thresh=0.05), -2.0)
    s3 = peak_normalize(slice_window(loader.oga("oga_remaxim_animal"), dur_s=0.38, trim_onset_thresh=0.06), -2.0)
    y = mix_layers([(s1, 0.90, 0.0), (s2, 0.68, 0.0), (s3, 0.42, 0.012)], total_dur_s=0.48)
    y = high_shelf(y, 2800.0, 2.5)
    y = convolve_ir(y, cage_ir, wet=0.10, max_tail_s=0.22)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=0.6, fade_out_ms=22.0, drive=1.25)
    add(
        "contact_edge",
        "Contact: Edge Cut",
        "contacts",
        "audio/combat/contact/hit.wav",
        "Razor steel bite slicing into tissue with metallic edge snap and visceral follow-through.",
        ["oga_remaxim_sword", "oga_rpg80_blade1", "oga_remaxim_animal"],
        ["cage_ir"],
        y,
    )

    # 6. contact_point_weakpoint
    s1 = peak_normalize(slice_window(loader.oga("oga_bfh_wood_break1"), dur_s=0.30, trim_onset_thresh=0.05), -2.0)
    s2 = peak_normalize(slice_window(loader.oga("oga_bfh_breaking2"), dur_s=0.48, trim_onset_thresh=0.05), -2.0)
    s3 = butter_filter(
        peak_normalize(slice_window(loader.oga("oga_rpg_metal_ringing"), dur_s=0.48, trim_onset_thresh=0.04), -2.0),
        "highpass",
        1800.0,
        order=2,
    )
    y = mix_layers([(s1, 0.95, 0.0), (s2, 0.72, 0.01), (s3, 0.55, 0.015)], total_dur_s=0.62)
    y = high_shelf(y, 3000.0, 3.0)
    y = convolve_ir(y, vault_ir, wet=0.14, max_tail_s=0.28)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=0.5, fade_out_ms=25.0, drive=1.25)
    add(
        "contact_point_weakpoint",
        "Contact: Weak-Point Rupture",
        "contacts",
        "audio/combat/contact/weakpoint.wav",
        "Crisp bone/seal fracture puncture crowned with a bright metallic weak-point confirmation ring.",
        ["oga_bfh_wood_break1", "oga_bfh_breaking2", "oga_rpg_metal_ringing"],
        ["vault_ir"],
        y,
    )

    # 7. contact_blunt_stagger
    s1 = peak_normalize(slice_window(loader.oga("oga_remaxim_melee"), dur_s=0.52, trim_onset_thresh=0.05), -2.0)
    s2 = peak_normalize(slice_window(loader.oga("oga_sn_impact5"), dur_s=0.55, trim_onset_thresh=0.06), -2.0)
    s3 = peak_normalize(slice_window(loader.oga("oga_bfh_wood_break3"), dur_s=0.42, trim_onset_thresh=0.05), -2.0)
    y = mix_layers([(s1, 0.95, 0.0), (s2, 0.85, 0.005), (s3, 0.55, 0.01)], total_dur_s=0.72)
    y = low_shelf(y, 220.0, 4.5)
    y = convolve_ir(y, vault_ir, wet=0.15, max_tail_s=0.30)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=0.6, fade_out_ms=28.0, drive=1.35)
    add(
        "contact_blunt_stagger",
        "Contact: Blunt / Stagger",
        "contacts",
        "audio/combat/contact/hit.wav",
        "Heavy bone-crushing blunt impact with deep low-end stagger punch and fracture snap.",
        ["oga_remaxim_melee", "oga_sn_impact5", "oga_bfh_wood_break3"],
        ["vault_ir"],
        y,
    )

    # 8. contact_parry_steel
    s1 = peak_normalize(slice_window(loader.oga("oga_sn_clash3"), dur_s=0.68, trim_onset_thresh=0.05), -2.0)
    s2 = peak_normalize(slice_window(loader.oga("oga_bfh_metal_hit1"), dur_s=0.24, trim_onset_thresh=0.05), -2.0)
    s3 = peak_normalize(slice_window(loader.oga("oga_rpg_metal_ringing"), dur_s=0.50, trim_onset_thresh=0.04), -2.0)
    y = mix_layers([(s2, 0.92, 0.0), (s1, 0.85, 0.004), (s3, 0.52, 0.015)], total_dur_s=0.72)
    y = high_shelf(y, 2600.0, 2.5)
    y = convolve_ir(y, cage_ir, wet=0.12, max_tail_s=0.25)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=0.5, fade_out_ms=28.0, drive=1.2)
    add(
        "contact_parry_steel",
        "Contact: Steel Parry",
        "contacts",
        "audio/combat/contact/guard.wav",
        "Bright ringing steel-on-steel deflection confirming a clean tracked guard.",
        ["oga_sn_clash3", "oga_bfh_metal_hit1", "oga_rpg_metal_ringing"],
        ["cage_ir"],
        y,
    )

    # 9. contact_counter_strike
    s1 = peak_normalize(slice_window(loader.oga("oga_sn_clash7"), dur_s=0.72, trim_onset_thresh=0.05), -2.0)
    s2 = peak_normalize(slice_window(loader.oga("oga_sn_impact3"), dur_s=0.48, trim_onset_thresh=0.06), -2.0)
    s3 = peak_normalize(slice_window(loader.oga("oga_rpg80_metal1"), dur_s=0.45, trim_onset_thresh=0.05), -2.0)
    y = mix_layers([(s2, 0.90, 0.0), (s1, 0.85, 0.005), (s3, 0.58, 0.035)], total_dur_s=0.76)
    y = high_shelf(y, 2400.0, 2.5)
    y = convolve_ir(y, cage_ir, wet=0.12, max_tail_s=0.26)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=0.5, fade_out_ms=28.0, drive=1.3)
    add(
        "contact_counter_strike",
        "Contact: Counter Strike",
        "contacts",
        "audio/combat/contact/counter.wav",
        "Decisive counter-strike blow crowned by an authoritative steel clash and bright follow-up ring.",
        ["oga_sn_clash7", "oga_sn_impact3", "oga_rpg80_metal1"],
        ["cage_ir"],
        y,
    )

    # =======================================================================
    # GROUP B: 9 IMPROVED GUNSHOT, FIREARM ACTION & 5-AMMO CUES
    # =======================================================================

    # 10. pistol_fire
    sear = peak_normalize(slice_window(loader.oga("oga_bmac_clipload2"), dur_s=0.09, trim_onset_thresh=0.10, preroll_ms=2.0), -6.0)
    mag = peak_normalize(punch_limit(slice_window(loader.oga("oga_kurt_22_magnum"), start_s=0.20, dur_s=0.65, trim_onset_thresh=0.08, preroll_ms=2.0), 0.35, 3.0), -1.5)
    bp = peak_normalize(punch_limit(slice_window(loader.oga("oga_kurt_black_powder"), start_s=0.80, dur_s=0.68, trim_onset_thresh=0.08, preroll_ms=2.0), 0.35, 3.0), -1.5)
    crack = peak_normalize(slice_window(loader.oga("oga_bang_shot2"), dur_s=0.35, trim_onset_thresh=0.08, preroll_ms=2.0), -1.5)
    y = mix_layers([(sear, 0.32, 0.0), (mag, 0.92, 0.016), (bp, 0.78, 0.018), (crack, 0.65, 0.016)], total_dur_s=0.74)
    y = low_shelf(y, 240.0, 3.5)
    y = convolve_ir(y, cage_ir, wet=0.12, max_tail_s=0.25, extra_tail_s=0.08)
    y = punch_limit(y, 0.45, 2.2)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=0.5, fade_out_ms=30.0, drive=1.4)
    add(
        "pistol_fire",
        "Pistol Report",
        "weapons",
        "audio/combat/weapon/eclipse_monocle-fire.wav",
        "Crisp hammer sear into real magnum and black-powder pistol crack with punchy chamber body.",
        ["oga_bmac_clipload2", "oga_kurt_22_magnum", "oga_kurt_black_powder", "oga_bang_shot2"],
        ["cage_ir"],
        y,
    )

    # 11. pistol_cylinder_flick
    c1 = peak_normalize(slice_window(loader.oga("oga_bmac_singlebullet1"), dur_s=0.24, trim_onset_thresh=0.08, preroll_ms=3.0), -2.0)
    c2 = peak_normalize(slice_window(loader.oga("oga_dawith_zipclick"), dur_s=0.28, trim_onset_thresh=0.08, preroll_ms=3.0), -2.0)
    c3 = peak_normalize(slice_window(loader.oga("oga_bmac_clipload1"), dur_s=0.22, trim_onset_thresh=0.08, preroll_ms=3.0), -2.0)
    y = mix_layers([(c2, 0.85, 0.0), (c1, 0.75, 0.14), (c3, 0.95, 0.30)], total_dur_s=0.62)
    y = high_shelf(y, 2500.0, 2.0)
    y = convolve_ir(y, cage_ir, wet=0.08, max_tail_s=0.18)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=0.6, fade_out_ms=22.0, drive=1.15)
    add(
        "pistol_cylinder_flick",
        "Pistol Cylinder Flick",
        "weapons",
        None,
        "Mechanical revolver side-flick releasing, indexing, and crisply latching the brass cylinder.",
        ["oga_bmac_singlebullet1", "oga_dawith_zipclick", "oga_bmac_clipload1"],
        ["cage_ir"],
        y,
    )

    # 12. rifle_fire
    sear = peak_normalize(slice_window(loader.oga("oga_bmac_clipload1"), dur_s=0.08, trim_onset_thresh=0.10, preroll_ms=2.0), -6.0)
    mosin = peak_normalize(slice_window(loader.oga("oga_tabasco_mosin"), start_s=0.38, dur_s=0.88, trim_onset_thresh=0.08, preroll_ms=2.0), -1.5)
    sks = peak_normalize(slice_window(loader.oga("oga_tabasco_sks"), start_s=0.30, dur_s=0.82, trim_onset_thresh=0.08, preroll_ms=2.0), -1.5)
    y = mix_layers([(sear, 0.32, 0.0), (mosin, 1.0, 0.015), (sks, 0.72, 0.015)], total_dur_s=0.90)
    y = low_shelf(y, 200.0, 4.0)
    y = high_shelf(y, 3200.0, 2.0)
    y = convolve_ir(y, vault_ir, wet=0.15, max_tail_s=0.32)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=0.5, fade_out_ms=35.0, drive=1.5)
    add(
        "rifle_fire",
        "Lever-Rifle Report",
        "weapons",
        "audio/combat/weapon/condemned_visage-fire.wav",
        "Heavy sear drop into thunderous real bolt-rifle boom and sharp supersonic crack.",
        ["oga_bmac_clipload1", "oga_tabasco_mosin", "oga_tabasco_sks"],
        ["vault_ir"],
        y,
    )

    # 13. rifle_lever_cycle
    cock = peak_normalize(slice_window(loader.oga("oga_springy_cock"), dur_s=0.45, trim_onset_thresh=0.05, preroll_ms=4.0), -2.0)
    rack = peak_normalize(slice_window(loader.oga("oga_zer0_rack"), start_s=0.55, dur_s=0.52, trim_onset_thresh=0.06, preroll_ms=4.0), -2.0)
    lock = peak_normalize(slice_window(loader.oga("oga_bmac_clipload2"), dur_s=0.18, trim_onset_thresh=0.08, preroll_ms=2.0), -2.0)
    y = mix_layers([(cock, 0.90, 0.0), (rack, 0.70, 0.14), (lock, 0.80, 0.44)], total_dur_s=0.72)
    y = convolve_ir(y, cage_ir, wet=0.10, max_tail_s=0.20)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=0.8, fade_out_ms=22.0, drive=1.2)
    add(
        "rifle_lever_cycle",
        "Rifle Lever Cycle",
        "weapons",
        "audio/combat/contact/rearm.wav",
        "Two-stroke iron lever throw, breech rack, and crisp chamber lock.",
        ["oga_springy_cock", "oga_zer0_rack", "oga_bmac_clipload2"],
        ["cage_ir"],
        y,
    )

    # 14. ammo_ball_shot
    cz = peak_normalize(slice_window(loader.oga("oga_tabasco_cz"), start_s=0.22, dur_s=0.72, trim_onset_thresh=0.08, preroll_ms=2.0), -1.5)
    p22 = peak_normalize(slice_window(loader.oga("oga_kurt_22_pistol"), start_s=1.34, dur_s=0.68, trim_onset_thresh=0.08, preroll_ms=2.0), -1.5)
    brass = butter_filter(
        peak_normalize(slice_window(loader.oga("oga_ogrebane_metal3"), dur_s=0.35, trim_onset_thresh=0.06), -2.0),
        "highpass",
        2400.0,
        order=2,
    )
    y = mix_layers([(cz, 0.92, 0.0), (p22, 0.68, 0.0), (brass, 0.24, 0.14)], total_dur_s=0.76)
    y = convolve_ir(y, cage_ir, wet=0.12, max_tail_s=0.25)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=0.5, fade_out_ms=28.0, drive=1.4)
    add(
        "ammo_ball_shot",
        "Ammo: Ball Shot",
        "ammo",
        None,
        "Clean standard lead-ball gunshot crack with crisp brass casing ping.",
        ["oga_tabasco_cz", "oga_kurt_22_pistol", "oga_ogrebane_metal3"],
        ["cage_ir"],
        y,
    )

    # 15. ammo_heavy_shot
    shotty = peak_normalize(slice_window(loader.oga("oga_tabasco_shotty"), dur_s=0.68, trim_onset_thresh=0.06, preroll_ms=2.0), -1.5)
    cannon = peak_normalize(slice_window(loader.oga("oga_bang_cannon1"), dur_s=0.95, trim_onset_thresh=0.06, preroll_ms=2.0), -1.5)
    bp = peak_normalize(slice_window(loader.oga("oga_kurt_black_powder"), start_s=0.80, dur_s=0.68, trim_onset_thresh=0.08, preroll_ms=2.0), -1.5)
    y = mix_layers([(shotty, 0.95, 0.0), (cannon, 0.90, 0.006), (bp, 0.55, 0.0)], total_dur_s=1.02)
    y = low_shelf(y, 180.0, 5.5)
    y = convolve_ir(y, vault_ir, wet=0.18, max_tail_s=0.35)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=0.5, fade_out_ms=40.0, drive=1.55)
    add(
        "ammo_heavy_shot",
        "Ammo: Heavy Slug",
        "ammo",
        None,
        "Concussive heavy iron slug shotgun/cannon blast with deep sub-recoil and vault resonance.",
        ["oga_tabasco_shotty", "oga_bang_cannon1", "oga_kurt_black_powder"],
        ["vault_ir"],
        y,
    )

    # 16. ammo_cinder_shot
    bp = peak_normalize(punch_limit(slice_window(loader.oga("oga_kurt_black_powder"), start_s=0.80, dur_s=0.68, trim_onset_thresh=0.08, preroll_ms=2.0), 0.35, 3.0), -1.5)
    bang5 = peak_normalize(slice_window(loader.oga("oga_bang_bang5"), dur_s=0.78, trim_onset_thresh=0.06, preroll_ms=2.0), -1.5)
    fire_tail = apply_envelope(
        butter_filter(
            peak_normalize(slice_window(loader.local("fire"), start_s=1.2, dur_s=0.78), -2.0),
            "highpass",
            900.0,
            order=2,
        ),
        attack_ms=15.0,
        decay_tau_s=0.32,
        fade_out_ms=40.0,
    )
    y = mix_layers([(bp, 0.92, 0.0), (bang5, 0.80, 0.008), (fire_tail, 0.60, 0.04)], total_dur_s=0.88)
    y = convolve_ir(y, cage_ir, wet=0.12, max_tail_s=0.25, extra_tail_s=0.08)
    y = punch_limit(y, 0.45, 2.2)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=0.5, fade_out_ms=35.0, drive=1.4)
    add(
        "ammo_cinder_shot",
        "Ammo: Cinder Round",
        "ammo",
        None,
        "Incendiary black-powder report erupting into roaring fire crackle and ember hiss.",
        ["oga_kurt_black_powder", "oga_bang_bang5", "fire"],
        ["cage_ir"],
        y,
    )

    # 17. ammo_bile_shot
    pop = butter_filter(
        peak_normalize(slice_window(loader.oga("oga_bang_shot3"), dur_s=0.26, trim_onset_thresh=0.06, preroll_ms=2.0), -1.5),
        "lowpass",
        2200.0,
        order=2,
    )
    brk = peak_normalize(slice_window(loader.oga("oga_bfh_breaking1"), dur_s=0.45, trim_onset_thresh=0.06, preroll_ms=2.0), -2.0)
    wet = peak_normalize(slice_window(loader.oga("oga_remaxim_animal"), dur_s=0.48, trim_onset_thresh=0.06, preroll_ms=2.0), -2.0)
    y = mix_layers([(pop, 0.90, 0.0), (brk, 0.65, 0.015), (wet, 0.78, 0.025)], total_dur_s=0.68)
    y = convolve_ir(y, cage_ir, wet=0.10, max_tail_s=0.22)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=0.6, fade_out_ms=28.0, drive=1.3)
    add(
        "ammo_bile_shot",
        "Ammo: Bile Ampoule",
        "ammo",
        None,
        "Damped pneumatic launch rupturing a glass vial into wet corrosive splatter.",
        ["oga_bang_shot3", "oga_bfh_breaking1", "oga_remaxim_animal"],
        ["cage_ir"],
        y,
    )

    # 18. ammo_aether_shot
    unk = peak_normalize(slice_window(loader.oga("oga_kurt_unknown"), start_s=0.22, dur_s=0.78, trim_onset_thresh=0.08, preroll_ms=2.0), -1.5)
    bell1 = apply_envelope(
        butter_filter(
            peak_normalize(slice_window(loader.oga("oga_sfx100_bell1"), dur_s=0.72, trim_onset_thresh=0.05, preroll_ms=2.0), -2.0),
            "highpass",
            1200.0,
            order=2,
        ),
        attack_ms=1.0,
        decay_tau_s=0.28,
        fade_out_ms=35.0,
    )
    bow = apply_envelope(
        butter_filter(
            peak_normalize(slice_window(loader.local("bowed_string"), start_s=0.15, dur_s=0.65), -2.0),
            "highpass",
            1600.0,
            order=2,
        ),
        attack_ms=25.0,
        decay_tau_s=0.30,
        fade_out_ms=45.0,
    )
    y = mix_layers([(unk, 0.92, 0.0), (bell1, 0.65, 0.008), (bow, 0.42, 0.03)], total_dur_s=0.84)
    y = high_shelf(y, 3200.0, 2.5)
    y = convolve_ir(y, vault_ir, wet=0.16, max_tail_s=0.30)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=0.5, fade_out_ms=35.0, drive=1.35)
    add(
        "ammo_aether_shot",
        "Ammo: Aether Spire",
        "ammo",
        None,
        "High-harmonic crystalline firearm report with ringing metallic overtone and bowed shimmer.",
        ["oga_kurt_unknown", "oga_sfx100_bell1", "bowed_string"],
        ["vault_ir"],
        y,
    )

    # =======================================================================
    # GROUP C: 6 NEW RHYTHM-COMBAT REMIXED CUES
    # Engineered for UNMISTAKABLE immediate audible separation:
    #   on-beat  -> peak -1.5 dBFS, bright full-spectrum punch + harmonic lock-in bloom
    #   off-beat -> peak -4.5 dBFS, heavily band-limited dull/choked thud (low centroid)
    #   miss     -> peak -7.5/-8.0 dBFS, ZERO meaty impact body / boom (airy whiff or dry click)
    # =======================================================================

    # 19. rhythm_melee_on_beat
    m_slash = peak_normalize(slice_window(loader.oga("oga_remaxim_sword"), dur_s=0.34, trim_onset_thresh=0.06, preroll_ms=1.5), -1.5)
    m_slam = peak_normalize(slice_window(loader.oga("oga_sfx100_slam1"), dur_s=0.28, trim_onset_thresh=0.08, preroll_ms=1.5), -1.5)
    m_clash = butter_filter(
        peak_normalize(slice_window(loader.oga("oga_sn_clash3"), dur_s=0.36, trim_onset_thresh=0.06, preroll_ms=1.5), -1.5),
        "highpass",
        1600.0,
        order=2,
    )
    m_snap = butter_filter(
        peak_normalize(slice_window(loader.oga("oga_sfx100v2_metal_hit2"), dur_s=0.16, trim_onset_thresh=0.06, preroll_ms=1.0), -1.5),
        "highpass",
        2200.0,
        order=2,
    )
    # Tight resonant harmonic lock-in bloom (high-passed bell ding with controlled musical decay)
    m_bloom = apply_envelope(
        butter_filter(
            peak_normalize(slice_window(loader.oga("oga_pwl_bell2"), dur_s=0.40, trim_onset_thresh=0.05, preroll_ms=1.5), -1.5),
            "highpass",
            1400.0,
            order=2,
        ),
        attack_ms=1.0,
        decay_tau_s=0.17,
        fade_out_ms=28.0,
    )
    y = mix_layers(
        [(m_slam, 0.90, 0.0), (m_slash, 0.78, 0.0), (m_snap, 0.75, 0.0), (m_clash, 0.68, 0.004), (m_bloom, 0.72, 0.006)],
        total_dur_s=0.42,
    )
    y = high_shelf(y, 2500.0, 4.5)
    y = low_shelf(y, 200.0, 3.0)
    y = convolve_ir(y, cage_ir, wet=0.10, max_tail_s=0.18, extra_tail_s=0.0)
    y = punch_limit(y, 0.35, 3.2)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=0.5, fade_out_ms=24.0, drive=1.5)
    add(
        "rhythm_melee_on_beat",
        "Rhythm: Melee On-Beat Hit",
        "rhythm",
        None,
        "Full-spectrum, punchy blade and impact strike layered with a tight resonant metallic harmonic lock-in bloom.",
        ["oga_remaxim_sword", "oga_sfx100_slam1", "oga_sn_clash3", "oga_sfx100v2_metal_hit2", "oga_pwl_bell2"],
        ["cage_ir"],
        y,
    )

    # 20. rhythm_melee_off_beat
    o_wood1 = peak_normalize(slice_window(loader.oga("oga_sfx100v2_wood_hit1"), dur_s=0.22, trim_onset_thresh=0.06, preroll_ms=2.0), -2.0)
    o_wood2 = peak_normalize(slice_window(loader.oga("oga_bfh_wood_hit2"), dur_s=0.22, trim_onset_thresh=0.06, preroll_ms=2.0), -2.0)
    o_dull = peak_normalize(slice_window(loader.oga("oga_sn_impact8"), dur_s=0.24, trim_onset_thresh=0.08, preroll_ms=2.0), -2.0)
    y = mix_layers([(o_wood1, 0.90, 0.0), (o_wood2, 0.75, 0.004), (o_dull, 0.55, 0.006)], total_dur_s=0.25)
    # Heavily damped, choked, low-passed dull clunk with softened attack
    y = butter_filter(y, "lowpass", 1050.0, order=4)
    y = apply_envelope(y, attack_ms=8.5, decay_tau_s=0.068, fade_out_ms=22.0)
    y = finalize_cue(y, peak_dbfs=-5.2, hp_hz=45.0, attack_ms=4.0, fade_out_ms=20.0, drive=1.0)
    add(
        "rhythm_melee_off_beat",
        "Rhythm: Melee Off-Beat Hit",
        "rhythm",
        None,
        "Damped, choked, low-passed dull thud and wood clunk with softened attack and short decay for off-beat melee contact.",
        ["oga_sfx100v2_wood_hit1", "oga_bfh_wood_hit2", "oga_sn_impact8"],
        [],
        y,
    )

    # 21. rhythm_melee_miss
    w_swish = peak_normalize(slice_window(loader.oga("oga_swish_10"), dur_s=0.18, trim_onset_thresh=0.05, preroll_ms=2.0), -2.0)
    w_air = apply_envelope(
        peak_normalize(slice_window(loader.oga("oga_sfx100v2_air2"), start_s=0.14, dur_s=0.22), -2.0),
        attack_ms=10.0,
        decay_tau_s=0.08,
        fade_out_ms=25.0,
    )
    w_glance = butter_filter(
        peak_normalize(slice_window(loader.oga("oga_rpg80_lock1"), dur_s=0.12, trim_onset_thresh=0.08, preroll_ms=2.0), -2.0),
        "highpass",
        3600.0,
        order=3,
    )
    y = mix_layers([(w_swish, 0.88, 0.0), (w_air, 0.75, 0.01), (w_glance, 0.16, 0.03)], total_dur_s=0.24)
    # ZERO meaty impact body (strip all <950 Hz) and ZERO harmonic ring
    y = butter_filter(y, "bandpass", (950.0, 5200.0), order=3)
    y = apply_envelope(y, attack_ms=12.0, decay_tau_s=0.085, fade_out_ms=28.0)
    y = finalize_cue(y, peak_dbfs=-8.5, hp_hz=900.0, attack_ms=6.0, fade_out_ms=24.0, drive=1.0)
    add(
        "rhythm_melee_miss",
        "Rhythm: Melee Clear Miss",
        "rhythm",
        None,
        "Hollow band-limited air-whiff and faint dry glance with zero impact body and zero harmonic ring.",
        ["oga_swish_10", "oga_sfx100v2_air2", "oga_rpg80_lock1"],
        [],
        y,
    )

    # 22. rhythm_gunshot_on_beat
    g_mag = peak_normalize(punch_limit(slice_window(loader.oga("oga_kurt_22_magnum"), start_s=0.20, dur_s=0.42, trim_onset_thresh=0.08, preroll_ms=1.5), 0.30, 3.4), -1.5)
    g_crack = peak_normalize(slice_window(loader.oga("oga_bang_shot2"), dur_s=0.34, trim_onset_thresh=0.08, preroll_ms=1.5), -1.5)
    g_snap = butter_filter(
        peak_normalize(slice_window(loader.oga("oga_ogrebane_metal1"), dur_s=0.26, trim_onset_thresh=0.06, preroll_ms=1.0), -1.5),
        "highpass",
        2400.0,
        order=2,
    )
    g_bell = apply_envelope(
        butter_filter(
            peak_normalize(slice_window(loader.oga("oga_sfx100_bell2"), dur_s=0.38, trim_onset_thresh=0.05, preroll_ms=1.5), -1.5),
            "highpass",
            1800.0,
            order=2,
        ),
        attack_ms=1.0,
        decay_tau_s=0.14,
        fade_out_ms=26.0,
    )
    y = mix_layers([(g_mag, 0.95, 0.0), (g_crack, 0.85, 0.0), (g_snap, 0.65, 0.0), (g_bell, 0.62, 0.005)], total_dur_s=0.44)
    y = high_shelf(y, 2600.0, 4.0)
    y = low_shelf(y, 220.0, 3.5)
    y = convolve_ir(y, cage_ir, wet=0.10, max_tail_s=0.18, extra_tail_s=0.0)
    y = punch_limit(y, 0.35, 3.2)
    y = finalize_cue(y, peak_dbfs=-1.5, attack_ms=0.4, fade_out_ms=24.0, drive=1.55)
    add(
        "rhythm_gunshot_on_beat",
        "Rhythm: Gunshot On-Beat Hit",
        "rhythm",
        None,
        "Punchy, full-spectrum gunshot crack layered with a crisp metallic harmonic lock-in snap.",
        ["oga_kurt_22_magnum", "oga_bang_shot2", "oga_ogrebane_metal1", "oga_sfx100_bell2"],
        ["cage_ir"],
        y,
    )

    # 23. rhythm_gunshot_off_beat
    go_pop = peak_normalize(slice_window(loader.oga("oga_bang_shot3"), dur_s=0.24, trim_onset_thresh=0.06, preroll_ms=2.0), -2.0)
    go_thud = peak_normalize(slice_window(loader.oga("oga_bfh_hit10"), dur_s=0.22, trim_onset_thresh=0.06, preroll_ms=2.0), -2.0)
    y = mix_layers([(go_pop, 0.92, 0.0), (go_thud, 0.65, 0.005)], total_dur_s=0.26)
    # Muffled, band-limited, dry pop/thump with dulled transient & choked tail
    y = butter_filter(y, "lowpass", 1000.0, order=4)
    y = apply_envelope(y, attack_ms=7.0, decay_tau_s=0.065, fade_out_ms=22.0)
    y = finalize_cue(y, peak_dbfs=-5.2, hp_hz=45.0, attack_ms=3.5, fade_out_ms=20.0, drive=1.0)
    add(
        "rhythm_gunshot_off_beat",
        "Rhythm: Gunshot Off-Beat Hit",
        "rhythm",
        None,
        "Muffled, band-limited, dry pop and thump with dulled transient and choked tail for off-beat shots.",
        ["oga_bang_shot3", "oga_bfh_hit10"],
        [],
        y,
    )

    # 24. rhythm_gunshot_miss
    gm_dry = peak_normalize(slice_window(loader.oga("oga_pauliuw_dryfire"), dur_s=0.22, trim_onset_thresh=0.06, preroll_ms=1.5), -2.0)
    gm_zip = peak_normalize(slice_window(loader.oga("oga_dawith_zipclick"), dur_s=0.16, trim_onset_thresh=0.08, preroll_ms=1.5), -2.0)
    gm_air = apply_envelope(
        peak_normalize(slice_window(loader.oga("oga_sfx100v2_air2"), start_s=0.14, dur_s=0.22), -2.0),
        attack_ms=8.0,
        decay_tau_s=0.07,
        fade_out_ms=22.0,
    )
    y = mix_layers([(gm_dry, 0.92, 0.0), (gm_zip, 0.65, 0.004), (gm_air, 0.42, 0.025)], total_dur_s=0.26)
    # ZERO meaty gunshot body boom: high-pass cleanly at 1300 Hz
    y = butter_filter(y, "highpass", 1300.0, order=3)
    y = apply_envelope(y, attack_ms=0.6, decay_tau_s=0.095, fade_out_ms=22.0)
    y = finalize_cue(y, peak_dbfs=-8.0, hp_hz=1200.0, attack_ms=0.5, fade_out_ms=20.0, drive=1.0)
    add(
        "rhythm_gunshot_miss",
        "Rhythm: Gunshot Clear Miss",
        "rhythm",
        None,
        "Dry-fire hammer lock click and hollow air-whiz with zero gunshot boom for a clear miss.",
        ["oga_pauliuw_dryfire", "oga_dawith_zipclick", "oga_sfx100v2_air2"],
        [],
        y,
    )

    return specs


# ---------------------------------------------------------------------------
# Manifest, cue-sources, and CREDITS.json updaters
# ---------------------------------------------------------------------------


def update_manifest_and_provenance(
    built_specs: list[dict[str, Any]],
    oga_root: Path,
    used_oga_ids: set[str],
) -> None:
    manifest = json.loads(MANIFEST_PATH.read_text(encoding="utf-8"))
    cue_sources = json.loads(CUE_SOURCES_PATH.read_text(encoding="utf-8"))
    credits = json.loads(CREDITS_PATH.read_text(encoding="utf-8"))
    catalog = json.loads((oga_root / "CATALOG.json").read_text(encoding="utf-8"))

    # Index existing cues by ID preserving order
    existing_by_id = {c["id"]: c for c in manifest["cues"]}
    ordered_ids = [c["id"] for c in manifest["cues"]]

    for spec in built_specs:
        cid = spec["id"]
        wav_rel = f"wav/{cid}.wav"
        wav_path = BANK_DIR / wav_rel
        m = spec["metrics"]
        all_sources = sorted(set(spec["stems"] + spec["irs"]))
        entry = {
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
        existing_by_id[cid] = entry
        if cid not in ordered_ids:
            ordered_ids.append(cid)

        cue_sources[cid] = {
            "wav": wav_rel,
            "stems": spec["stems"],
            "irs": spec["irs"],
            "all_sources": all_sources,
        }

    manifest["cues"] = [existing_by_id[cid] for cid in ordered_ids]
    manifest["cue_count"] = len(manifest["cues"])

    MANIFEST_PATH.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    CUE_SOURCES_PATH.write_text(json.dumps(cue_sources, indent=2) + "\n", encoding="utf-8")

    # Update CREDITS.json with full CC0 provenance for every OpenGameArt file used
    packs_by_slug = {p["slug"]: p for p in catalog["packs"]}
    cands_by_path = {c["local_path"]: c for c in catalog["candidates"]}

    # Keep all non-oga_ entries, replace/refresh oga_ entries cleanly
    kept_stems = [s for s in credits["stems"] if not s["name"].startswith("oga_")]
    new_oga_entries = []
    for stem_id in sorted(used_oga_ids):
        info = OGA_STEMS[stem_id]
        pack = packs_by_slug[info["pack"]]
        abs_path = str(oga_root / info["rel"])
        cand = cands_by_path.get(abs_path)
        file_sha = cand["sha256"] if cand else sha256_file(Path(abs_path))
        dur_s = round(cand["ffprobe"]["duration_s"], 3) if cand else round(decode_mono_48k(Path(abs_path)).size / SR, 3)

        # Match the specific download URL if multi-file pack, else primary pack download
        dl_url = pack["downloads"][0]["download_url"]
        raw_sha = pack["downloads"][0]["sha256"]
        for dl in pack["downloads"]:
            if dl["local_path"] == abs_path:
                dl_url = dl["download_url"]
                raw_sha = dl["sha256"]
                break
            if "extracted_dir" in dl and abs_path.startswith(dl["extracted_dir"]):
                # For multi-zip packs like 20_sword_sound_effects
                if "clash" in abs_path and "clash" in dl["download_url"]:
                    dl_url = dl["download_url"]
                    raw_sha = dl["sha256"]
                    break
                if "clash" not in abs_path and "clash" not in dl["download_url"]:
                    dl_url = dl["download_url"]
                    raw_sha = dl["sha256"]
                    break

        new_oga_entries.append(
            {
                "name": stem_id,
                "file": f"opengameart_cc0/{info['rel']}",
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

    credits["stems"] = kept_stems + new_oga_entries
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


# ---------------------------------------------------------------------------
# Listening showcase reel (48 kHz mono FLAC)
# ---------------------------------------------------------------------------


def make_beat_click(accent: bool = False) -> np.ndarray:
    """Subtle 120 BPM woodblock-like pulse for the rhythm A/B showcase section."""
    n = int(0.032 * SR)
    t = np.arange(n) / SR
    f = 1320.0 if accent else 880.0
    click = np.sin(2.0 * np.pi * f * t) * np.exp(-t / 0.0055)
    click = apply_envelope(click, attack_ms=0.5, fade_out_ms=6.0)
    return click * (0.14 if accent else 0.09)


def render_review_reel() -> dict[str, float]:
    """Render review/weapon-rhythm-sfx.flac demonstrating melee, gunshots, and 120 BPM rhythm A/B."""
    events: list[tuple[np.ndarray, float, float]] = []
    t = 0.25

    def place_cue(cid: str, dt: float, gain: float = 1.0) -> None:
        nonlocal t
        wav = read_pcm16_wav(WAV_DIR / f"{cid}.wav")
        events.append((wav, gain, t))
        t += dt

    # Section 1: Melee showcase (swings & contacts)
    for cid, dt in [
        ("sword_sabre_swing", 0.65),
        ("contact_edge", 0.70),
        ("sword_estoc_thrust", 0.60),
        ("contact_point_weakpoint", 0.80),
        ("polearm_sweep", 0.78),
        ("contact_blunt_stagger", 0.85),
        ("polearm_overhead", 0.85),
        ("contact_parry_steel", 0.85),
        ("contact_counter_strike", 1.05),
    ]:
        place_cue(cid, dt)

    t += 0.55

    # Section 2: Gunshot, actions & 5-ammo showcase
    for cid, dt in [
        ("pistol_fire", 0.90),
        ("pistol_cylinder_flick", 0.80),
        ("rifle_fire", 1.05),
        ("rifle_lever_cycle", 0.90),
        ("ammo_ball_shot", 0.90),
        ("ammo_heavy_shot", 1.15),
        ("ammo_cinder_shot", 1.00),
        ("ammo_bile_shot", 0.85),
        ("ammo_aether_shot", 1.05),
    ]:
        place_cue(cid, dt)

    t += 0.75

    # Section 3: 120 BPM Rhythm-Combat A/B Comparison
    # Beat period = 0.500s (120 BPM)
    beat = 0.500
    rhythm_start = t
    # 4-beat count-in + 16 beats melee A/B + 2-beat gap + 16 beats gunshot A/B = 38 beats
    total_beats = 38
    for b in range(total_beats):
        events.append((make_beat_click(accent=(b % 4 == 0)), 1.0, rhythm_start + b * beat))

    # Melee rhythm A/B (starts at beat 4):
    #   Beats 4,5: on-beat, on-beat
    #   Beats 6,7: off-beat (+140ms late), off-beat (+140ms late)
    #   Beats 8,9: miss, miss
    #   Beats 10..15: alternating on-beat -> off-beat -> miss -> on-beat -> on-beat -> miss
    melee_seq = [
        (4, 0.0, "rhythm_melee_on_beat"),
        (5, 0.0, "rhythm_melee_on_beat"),
        (6, 0.14, "rhythm_melee_off_beat"),
        (7, 0.14, "rhythm_melee_off_beat"),
        (8, 0.0, "rhythm_melee_miss"),
        (9, 0.0, "rhythm_melee_miss"),
        (11, 0.0, "rhythm_melee_on_beat"),
        (12, 0.14, "rhythm_melee_off_beat"),
        (13, 0.0, "rhythm_melee_miss"),
        (14, 0.0, "rhythm_melee_on_beat"),
        (15, 0.0, "rhythm_melee_on_beat"),
        (16, 0.14, "rhythm_melee_off_beat"),
        (17, 0.0, "rhythm_melee_miss"),
    ]
    for b_idx, offset_s, cid in melee_seq:
        wav = read_pcm16_wav(WAV_DIR / f"{cid}.wav")
        events.append((wav, 1.0, rhythm_start + b_idx * beat + offset_s))

    # Gunshot rhythm A/B (starts at beat 20):
    gun_seq = [
        (20, 0.0, "rhythm_gunshot_on_beat"),
        (21, 0.0, "rhythm_gunshot_on_beat"),
        (22, 0.14, "rhythm_gunshot_off_beat"),
        (23, 0.14, "rhythm_gunshot_off_beat"),
        (24, 0.0, "rhythm_gunshot_miss"),
        (25, 0.0, "rhythm_gunshot_miss"),
        (27, 0.0, "rhythm_gunshot_on_beat"),
        (28, 0.14, "rhythm_gunshot_off_beat"),
        (29, 0.0, "rhythm_gunshot_miss"),
        (30, 0.0, "rhythm_gunshot_on_beat"),
        (31, 0.0, "rhythm_gunshot_on_beat"),
        (32, 0.14, "rhythm_gunshot_off_beat"),
        (33, 0.0, "rhythm_gunshot_miss"),
        (35, 0.0, "rhythm_gunshot_on_beat"),
    ]
    for b_idx, offset_s, cid in gun_seq:
        wav = read_pcm16_wav(WAV_DIR / f"{cid}.wav")
        events.append((wav, 1.0, rhythm_start + b_idx * beat + offset_s))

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


# ---------------------------------------------------------------------------
# CLI entry point
# ---------------------------------------------------------------------------


def main() -> int:
    parser = argparse.ArgumentParser(description="Build 48 kHz CC0 combat weapon & rhythm SFX.")
    parser.add_argument(
        "--sources",
        type=Path,
        default=Path("/tmp/vesper_oga_cc0"),
        help="Path to verified OpenGameArt CC0 catalog root (default: /tmp/vesper_oga_cc0).",
    )
    parser.add_argument(
        "--no-reel",
        action="store_true",
        help="Skip rendering review/weapon-rhythm-sfx.flac.",
    )
    args = parser.parse_args()

    if not (args.sources / "CATALOG.json").is_file():
        print(f"ERROR: Missing CATALOG.json under {args.sources}", file=sys.stderr)
        return 1

    loader = StemLoader(args.sources)
    built_specs = build_all_cues(loader)

    for spec in built_specs:
        out_path = WAV_DIR / f"{spec['id']}.wav"
        write_pcm16_wav(out_path, spec["audio"])
        # Re-read the exact PCM16 WAV to measure true shipped metrics
        shipped = read_pcm16_wav(out_path)
        spec["metrics"] = measure_cue(shipped)

    update_manifest_and_provenance(built_specs, args.sources, loader.used_oga)

    print(f"Built {len(built_specs)} cues into {WAV_DIR} using {len(loader.used_oga)} OpenGameArt CC0 stems.\n")
    print(f"{'Cue ID':26s} | {'Dur(s)':>6s} | {'Peak':>6s} | {'RMS':>6s} | {'DC':>8s} | {'Cent(Hz)':>8s} | {'>2.5kHz':>7s}")
    print("-" * 86)
    for spec in built_specs:
        m = spec["metrics"]
        print(
            f"{spec['id']:26s} | {m['duration_s']:6.3f} | {m['peak_dbfs']:6.2f} | "
            f"{m['rms_dbfs']:6.2f} | {m['dc_offset']:+8.5f} | {m['spectral_centroid_hz']:8.1f} | "
            f"{m['energy_gt_2500hz_pct']:6.1f}%"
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
