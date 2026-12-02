#!/usr/bin/env python3
# /// script
# requires-python = ">=3.10"
# dependencies = [
#   "numpy",
#   "scipy",
# ]
# ///
"""Offline reproducible DSP pipeline for ALL 110 Vesper Ossuary enemy & horror SFX.

Uses EXCLUSIVELY the 7 verified pure-CC0 OpenGameArt.org packs in ``--sources``
(default ``/tmp/vesper_oga_cc0_curated``) plus pure NumPy/SciPy algorithmic DSP
(zero other OGA packs, zero local foley/BigSoundBank stems, zero external IRs):
  1. monster-snarls (Darsycho, CC0-1.0)
  2. monster-sound-effects-2 (Ogrebane, CC0-1.0)
  3. monster-sound-effects-pack (Ogrebane, CC0-1.0)
  4. ghost (Ogrebane, CC0-1.0)
  5. monster-sound-pack-volume-1 (Ogrebane, CC0-1.0)
  6. ghost-monster-voice-moaning-growling (qubodup, CC0-1.0)
  7. monster-or-beast-sounds (pauliuw, CC0-1.0)
(Note: ``guttural-vocals`` was explicitly excluded because it is CC-BY/GPL, not CC0.)

Renders:
  - 68 per-PSX-enemy cues (``psx_<id>_alert``, ``psx_<id>_attack``) for all 34 PSX enemies
  - 18 PSX archetype state cues (``psx_arch_<arch>_{death,stagger}``) for all 9 archetypes
  - 24 Night Study, Mimic, Doppelganger, and shared enemy/anatomy cues
  - Updated ``prototypes/sfx_redesign/enemies_and_horror/{manifest.json,cue-sources.json}`` (110 cues)
  - Updated ``prototypes/sfx_redesign/sources/CREDITS.json`` (appending all used curated CC0 stems
    and pruning any orphaned ``oga_*`` stems no longer referenced by any of the 4 redesign banks)
  - 48 kHz mono showcase reels ``review/psx-enemy-roster-sfx.flac`` and ``review/enemy-combat-sfx.flac``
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
PSX_ROSTER_PATH = ROOT / "prototypes/cc0_enemy_roster_psx/manifest.json"
REDESIGN_DIR = ROOT / "prototypes/sfx_redesign"
ENEMY_BANK_DIR = REDESIGN_DIR / "enemies_and_horror"
ENEMY_WAV_DIR = ENEMY_BANK_DIR / "wav"
ENEMY_MANIFEST_PATH = ENEMY_BANK_DIR / "manifest.json"
ENEMY_CUE_SOURCES_PATH = ENEMY_BANK_DIR / "cue-sources.json"
COMBAT_WAV_DIR = REDESIGN_DIR / "combat_weapons/wav"
CREDITS_PATH = REDESIGN_DIR / "sources/CREDITS.json"
PSX_REEL_PATH = ROOT / "review/psx-enemy-roster-sfx.flac"
ENEMY_COMBAT_REEL_PATH = ROOT / "review/enemy-combat-sfx.flac"

SR = 48000
CHANNELS = 1

# Curated 7-pack CC0 registry (relative to --sources /tmp/vesper_oga_cc0_curated).
# Every stem ID starts with "oga_cur_".
CURATED_STEMS: dict[str, dict[str, str]] = {
    # 1. monster_snarls (Darsycho)
    "oga_cur_snarl5": {"pack": "monster_snarls", "rel": "monster_snarls/monster-snarl-5.ogg", "cat": "curated_snarl"},
    "oga_cur_snarl_atk": {"pack": "monster_snarls", "rel": "monster_snarls/monster-snarl-attack.ogg", "cat": "curated_snarl"},
    "oga_cur_snarls2": {"pack": "monster_snarls", "rel": "monster_snarls/monster-snarls-2_0.ogg", "cat": "curated_snarl"},
    "oga_cur_snarls0": {"pack": "monster_snarls", "rel": "monster_snarls/monster-snarls_0.ogg", "cat": "curated_snarl"},
    "oga_cur_snarls3": {"pack": "monster_snarls", "rel": "monster_snarls/monsters-snarls-3_0.ogg", "cat": "curated_snarl"},
    # 2. monster_sound_effects_2 (Ogrebane)
    **{
        f"oga_cur_m2_{i}": {
            "pack": "monster_sound_effects_2",
            "rel": f"monster_sound_effects_2/extracted/monster_sfx_pack_2/monster-{i}.wav",
            "cat": "curated_monster_sfx2",
        }
        for i in range(1, 18)
    },
    # 3. monster_sound_effects_pack (Ogrebane)
    **{
        f"oga_cur_mp_{i}": {
            "pack": "monster_sound_effects_pack",
            "rel": f"monster_sound_effects_pack/extracted/monster_sfx_pack/monster-{i}.wav",
            "cat": "curated_monster_pack",
        }
        for i in range(1, 11)
    },
    # 4. ghost (Ogrebane)
    "oga_cur_ghost": {"pack": "ghost", "rel": "ghost/ghost.wav", "cat": "curated_ghost"},
    # 5. monster_sound_pack_volume_1 (Ogrebane)
    **{
        f"oga_cur_mv1_{i}": {
            "pack": "monster_sound_pack_volume_1",
            "rel": f"monster_sound_pack_volume_1/extracted/Monster-Sounds-Volume-2/{'Monster' if i <= 8 else 'monster'}-{i}.wav",
            "cat": "curated_monster_vol1",
        }
        for i in range(1, 19)
    },
    # 6. ghost_monster_voice_moaning_growling (qubodup) — WAVs only
    **{
        f"oga_cur_gmoan{i}": {
            "pack": "ghost_monster_voice_moaning_growling",
            "rel": f"ghost_monster_voice_moaning_growling/extracted/qubodup-GhostMoans/wav/qubodup-GhostMoan0{i}.wav",
            "cat": "curated_ghost_moan",
        }
        for i in range(1, 6)
    },
    # 7. monster_or_beast_sounds (pauliuw)
    "oga_cur_bgrowl0": {"pack": "monster_or_beast_sounds", "rel": "monster_or_beast_sounds/extracted/Monsters or Beasts/Beast Growl.wav", "cat": "curated_beast"},
    "oga_cur_bgrowl1": {"pack": "monster_or_beast_sounds", "rel": "monster_or_beast_sounds/extracted/Monsters or Beasts/Beast Growl 1.wav", "cat": "curated_beast"},
    "oga_cur_bgrowl2": {"pack": "monster_or_beast_sounds", "rel": "monster_or_beast_sounds/extracted/Monsters or Beasts/Beast Growl 2.wav", "cat": "curated_beast"},
    "oga_cur_bgrowl3": {"pack": "monster_or_beast_sounds", "rel": "monster_or_beast_sounds/extracted/Monsters or Beasts/Beast Growl 3.wav", "cat": "curated_beast"},
    "oga_cur_bgrowl4": {"pack": "monster_or_beast_sounds", "rel": "monster_or_beast_sounds/extracted/Monsters or Beasts/Beast Growl 4.wav", "cat": "curated_beast"},
    "oga_cur_bgrowl5": {"pack": "monster_or_beast_sounds", "rel": "monster_or_beast_sounds/extracted/Monsters or Beasts/Beast Growl 5.wav", "cat": "curated_beast"},
    "oga_cur_child_spirit": {"pack": "monster_or_beast_sounds", "rel": "monster_or_beast_sounds/extracted/Monsters or Beasts/Children Spirit Sounds.wav", "cat": "curated_spirit"},
    "oga_cur_demon_call1": {"pack": "monster_or_beast_sounds", "rel": "monster_or_beast_sounds/extracted/Monsters or Beasts/Demon Call One Voice.wav", "cat": "curated_demon"},
    "oga_cur_demon_call": {"pack": "monster_or_beast_sounds", "rel": "monster_or_beast_sounds/extracted/Monsters or Beasts/Demon Call.wav", "cat": "curated_demon"},
    "oga_cur_demon_growl": {"pack": "monster_or_beast_sounds", "rel": "monster_or_beast_sounds/extracted/Monsters or Beasts/Demon Growl.wav", "cat": "curated_demon"},
    "oga_cur_die_beast": {"pack": "monster_or_beast_sounds", "rel": "monster_or_beast_sounds/extracted/Monsters or Beasts/Dieing Beast.wav", "cat": "curated_death"},
    "oga_cur_die_pixie": {"pack": "monster_or_beast_sounds", "rel": "monster_or_beast_sounds/extracted/Monsters or Beasts/Dieing pixie.wav", "cat": "curated_death"},
    "oga_cur_pixie": {"pack": "monster_or_beast_sounds", "rel": "monster_or_beast_sounds/extracted/Monsters or Beasts/Pixie.wav", "cat": "curated_spirit"},
    "oga_cur_spirit_shout": {"pack": "monster_or_beast_sounds", "rel": "monster_or_beast_sounds/extracted/Monsters or Beasts/Spirit Shout.wav", "cat": "curated_spirit"},
    "oga_cur_yucky0": {"pack": "monster_or_beast_sounds", "rel": "monster_or_beast_sounds/extracted/Monsters or Beasts/Yucky Beast.wav", "cat": "curated_yucky"},
    **{
        f"oga_cur_yucky{i}": {
            "pack": "monster_or_beast_sounds",
            "rel": f"monster_or_beast_sounds/extracted/Monsters or Beasts/Yucky Beast {i}.wav",
            "cat": "curated_yucky",
        }
        for i in range(1, 7)
    },
}


# ---------------------------------------------------------------------------
# Pure algorithmic DSP & I/O primitives (zero external IRs)
# ---------------------------------------------------------------------------


def decode_mono_48k(path: Path) -> np.ndarray:
    if not path.is_file():
        raise FileNotFoundError(f"Missing audio source: {path}")
    raw = subprocess.check_output(
        ["ffmpeg", "-nostdin", "-v", "error", "-i", str(path), "-ar", str(SR), "-ac", "1", "-f", "f32le", "-"]
    )
    arr = np.frombuffer(raw, dtype="<f4").astype(np.float64)
    if arr.size == 0:
        raise ValueError(f"Decoded empty audio: {path}")
    return arr - float(np.mean(arr))


def slice_window(x: np.ndarray, start_s: float = 0.0, dur_s: float = 0.9, trim_onset: bool = True) -> np.ndarray:
    i0 = max(0, int(round(start_s * SR)))
    seg = x[i0 : i0 + int(round((dur_s + 0.5) * SR))]
    if seg.size < 16:
        seg = x[: int(round(dur_s * SR))]
    if trim_onset and start_s == 0.0 and seg.size > 0:
        pk = float(np.max(np.abs(seg)))
        if pk > 0.0:
            nz = np.flatnonzero(np.abs(seg) >= pk * 0.05)
            if nz.size > 0:
                lead = max(0, int(nz[0]) - int(round(0.004 * SR)))
                seg = seg[lead:]
    n_target = int(round(dur_s * SR))
    return seg[:n_target].copy()


def resample_pitch(x: np.ndarray, rate: float) -> np.ndarray:
    if abs(rate - 1.0) < 1e-4 or x.size < 8:
        return x.copy()
    new_len = max(8, int(round(x.size / rate)))
    return np.interp(np.linspace(0, x.size - 1, new_len), np.arange(x.size), x)


def butter_filter(x: np.ndarray, btype: str, cutoff_hz: float | tuple[float, float], order: int = 2) -> np.ndarray:
    nyq = 0.5 * SR
    if isinstance(cutoff_hz, tuple):
        wn = [max(25.0, cutoff_hz[0]) / nyq, min(nyq * 0.95, cutoff_hz[1]) / nyq]
    else:
        wn = min(0.95, max(25.0 / nyq, cutoff_hz / nyq))
    sos = signal.butter(order, wn, btype=btype, output="sos")
    return signal.sosfilt(sos, x)


def apply_envelope(x: np.ndarray, attack_ms: float = 2.0, decay_tau_s: float | None = None, fade_out_ms: float = 24.0) -> np.ndarray:
    y = x.copy()
    n = y.size
    if n == 0:
        return y
    na = min(n, max(1, int(round(attack_ms * 1e-3 * SR))))
    if na > 1:
        y[:na] *= 0.5 * (1.0 - np.cos(np.pi * np.arange(na) / na))
    if decay_tau_s is not None and decay_tau_s > 0.0:
        y *= np.exp(-(np.arange(n) / SR) / decay_tau_s)
    nf = min(n, max(1, int(round(fade_out_ms * 1e-3 * SR))))
    if nf > 1:
        y[-nf:] *= 0.5 * (1.0 + np.cos(np.pi * np.arange(nf) / nf))
    return y


def peak_normalize(x: np.ndarray, target_dbfs: float = -1.5) -> np.ndarray:
    pk = float(np.max(np.abs(x)))
    if pk <= 1e-12:
        return x.copy()
    return x * ((10.0 ** (target_dbfs / 20.0)) / pk)


def punch_limit(x: np.ndarray, ceiling_ratio: float = 0.45, drive: float = 1.8) -> np.ndarray:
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


# --- Algorithmic Creative DSP Transforms ---


def fx_metallic(x: np.ndarray, comb_hz: float = 280.0, ring_hz: float = 180.0, mix: float = 0.65) -> np.ndarray:
    """Metallic comb-resonator + ring-modulation for constructs & iron/brass machines."""
    delay = max(8, int(round(SR / comb_hz)))
    # Resonant feedback comb filter
    b = np.array([1.0])
    a = np.zeros(delay + 1)
    a[0] = 1.0
    a[delay] = -0.76
    combed = signal.lfilter(b, a, x)
    t = np.arange(x.size) / SR
    ringed = x * (0.45 + 0.55 * np.sin(2.0 * np.pi * ring_hz * t))
    wet = butter_filter(0.55 * combed + 0.45 * ringed, "highpass", 180.0, 2)
    return (1.0 - mix) * x + mix * peak_normalize(wet, -3.0) * (float(np.max(np.abs(x))) + 1e-9)


def fx_shimmer(x: np.ndarray, up_rate: float = 1.5, mix: float = 0.48) -> np.ndarray:
    """Ethereal harmonic shimmer (pitch-up fifth/octave tail) for ghosts & seraphs."""
    hi = butter_filter(x, "highpass", 900.0, 2)
    up = resample_pitch(hi, up_rate)
    out = x.copy()
    n = min(out.size, up.size)
    out[:n] += up[:n] * mix
    return out


def fx_wet_gurgle(x: np.ndarray, mod_hz: float = 22.0, lp_hz: float = 1800.0) -> np.ndarray:
    """Wet bubble-tremolo + dark resonant formant for toads, slugs, and visceral ooze."""
    t = np.arange(x.size) / SR
    lfo = 0.58 + 0.42 * np.sin(2.0 * np.pi * mod_hz * t)
    y = butter_filter(x * lfo, "lowpass", lp_hz, 2)
    return y


def fx_chitin(x: np.ndarray, bp_lo: float = 1200.0, bp_hi: float = 6800.0) -> np.ndarray:
    """Crisp chitinous/bone/glass crunch via high-mid focus, drive, and tight micro-echoes."""
    y = butter_filter(x, "bandpass", (bp_lo, bp_hi), 2)
    y = np.tanh(y * 2.4)
    out = y.copy()
    for ms, g in [(14.0, 0.48), (29.0, 0.30), (47.0, 0.18)]:
        d = int(round(ms * 1e-3 * SR))
        if d < out.size:
            out[d:] += y[:-d] * g
    return out


def fx_chorus(x: np.ndarray, rates: tuple[float, ...] = (0.93, 1.07, 1.15)) -> np.ndarray:
    """Multi-voice detuned & offset chorus for many-headed / herald horrors."""
    out = x.copy()
    for idx, r in enumerate(rates):
        v = resample_pitch(x, r)
        d = int(round((0.022 * (idx + 1)) * SR))
        n = min(v.size, max(0, out.size - d))
        if n > 0:
            out[d : d + n] += v[:n] * 0.58
    return out


def fx_pyre(x: np.ndarray) -> np.ndarray:
    """Fiery roar + high-frequency ember crackle modulation for furnace/wisp enemies."""
    t = np.arange(x.size) / SR
    # Deterministic crackle AM using sum of inharmonic sines
    crackle = 0.5 + 0.5 * np.clip(np.sin(2 * np.pi * 37.3 * t) * np.sin(2 * np.pi * 83.7 * t) * 2.5, -1.0, 1.0)
    hi = butter_filter(x, "highpass", 1800.0, 2) * crackle
    lo = butter_filter(x, "lowpass", 650.0, 2)
    return 0.85 * x + 0.65 * hi + 0.45 * np.tanh(lo * 2.2)


# Deterministic algorithmic reverb IRs (pure NumPy, zero external files)
def make_algo_ir(kind: str) -> np.ndarray:
    rng = np.random.default_rng(20260401 if kind == "vault" else 20260402)
    dur_s = 0.36 if kind == "vault" else 0.18
    tau_s = 0.12 if kind == "vault" else 0.055
    n = int(round(dur_s * SR))
    t = np.arange(n) / SR
    ir = rng.standard_normal(n) * np.exp(-t / tau_s)
    # Early stone/iron reflection taps
    taps = [(0.011, 0.55), (0.019, 0.42), (0.031, 0.35), (0.047, 0.28)] if kind == "vault" else [(0.006, 0.50), (0.013, 0.36), (0.021, 0.24)]
    for ms_s, amp in taps:
        idx = int(round(ms_s * SR))
        if idx < n:
            ir[idx] += amp
    ir = butter_filter(ir, "lowpass", 4200.0 if kind == "vault" else 6200.0, 2)
    ir = apply_envelope(ir, attack_ms=0.5, fade_out_ms=25.0)
    ir /= float(np.sqrt(np.sum(ir ** 2))) + 1e-12
    return ir


ALGO_IRS = {"vault": make_algo_ir("vault"), "cage": make_algo_ir("cage")}


def apply_algo_reverb(x: np.ndarray, space: str = "vault", wet: float = 0.15) -> np.ndarray:
    ir = ALGO_IRS[space]
    conv = signal.fftconvolve(x, ir, mode="full")
    extra = int(round((0.12 if space == "vault" else 0.07) * SR))
    out_len = min(conv.size, x.size + extra)
    out = np.zeros(out_len, dtype=np.float64)
    out[: x.size] += x * (1.0 - wet * 0.35)
    out[:out_len] += conv[:out_len] * wet
    return out


def finalize_cue(x: np.ndarray, peak_dbfs: float = -1.5, attack_ms: float = 1.5, fade_out_ms: float = 30.0, drive: float = 1.75) -> np.ndarray:
    y = x.astype(np.float64)
    y -= float(np.mean(y))
    y = butter_filter(y, "highpass", 28.0, order=2)
    y -= float(np.mean(y))
    y = punch_limit(y, ceiling_ratio=0.45, drive=drive)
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
        assert wf.getnchannels() == 1 and wf.getframerate() == SR and wf.getsampwidth() == 2
        raw = wf.readframes(wf.getnframes())
    return np.frombuffer(raw, dtype="<i2").astype(np.float64) / 32768.0


def measure_cue(x: np.ndarray) -> dict[str, float]:
    dur_s = x.size / SR
    peak = float(np.max(np.abs(x))) if x.size else 0.0
    rms = float(np.sqrt(np.mean(x ** 2))) if x.size else 0.0
    dc = float(np.mean(x)) if x.size else 0.0
    win = np.hanning(x.size) if x.size >= 32 else np.ones(x.size)
    spec = np.abs(np.fft.rfft(x * win))
    freqs = np.fft.rfftfreq(x.size, 1.0 / SR)
    return {
        "duration_s": round(dur_s, 3),
        "peak_dbfs": round(20.0 * math.log10(max(peak, 1e-12)), 2),
        "rms_dbfs": round(20.0 * math.log10(max(rms, 1e-12)), 2),
        "dc_offset": round(dc, 6),
        "spectral_centroid_hz": round(float(np.sum(freqs * spec) / (np.sum(spec) + 1e-18)), 1),
    }


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


class CuratedLoader:
    def __init__(self, root: Path):
        self.root = root
        self._cache: dict[str, np.ndarray] = {}
        self.used: set[str] = set()

    def load(self, stem_id: str) -> np.ndarray:
        if stem_id not in self._cache:
            self._cache[stem_id] = decode_mono_48k(self.root / CURATED_STEMS[stem_id]["rel"])
        self.used.add(stem_id)
        return self._cache[stem_id]


# Layer: (stem_id, gain, delay_s, pitch, start_s, dur_s, fx_tag)
# fx_tag: None | "metal" | "brass" | "shimmer" | "gurgle" | "chitin" | "chorus" | "pyre" | "hp" | "lp"
Layer = tuple[str, float, float, float, float, float, str | None]


def render_layers(
    loader: CuratedLoader,
    layers: list[Layer],
    total_dur_s: float,
    space: str = "vault",
    wet: float = 0.15,
    attack_ms: float = 1.5,
    drive: float = 1.75,
) -> tuple[np.ndarray, list[str]]:
    out = np.zeros(int(round(total_dur_s * SR)), dtype=np.float64)
    stems_used: list[str] = []
    for stem_id, gain, delay_s, pitch, start_s, dur_s, fx in layers:
        stems_used.append(stem_id)
        seg = slice_window(loader.load(stem_id), start_s=start_s, dur_s=dur_s, trim_onset=(start_s == 0.0))
        seg = resample_pitch(seg, pitch)
        if fx == "metal":
            seg = fx_metallic(seg, comb_hz=310.0, ring_hz=195.0, mix=0.72)
        elif fx == "brass":
            seg = fx_metallic(seg, comb_hz=440.0, ring_hz=260.0, mix=0.68)
        elif fx == "shimmer":
            seg = fx_shimmer(seg, up_rate=1.5, mix=0.52)
        elif fx == "gurgle":
            seg = fx_wet_gurgle(seg, mod_hz=21.0, lp_hz=1750.0)
        elif fx == "chitin":
            seg = fx_chitin(seg, bp_lo=1300.0, bp_hi=6800.0)
        elif fx == "chorus":
            seg = fx_chorus(seg)
        elif fx == "pyre":
            seg = fx_pyre(seg)
        elif fx == "hp":
            seg = butter_filter(seg, "highpass", 1100.0, 2)
        elif fx == "lp":
            seg = butter_filter(seg, "lowpass", 1600.0, 2)
        seg = apply_envelope(peak_normalize(seg, -2.0), attack_ms=2.0, fade_out_ms=24.0)
        i0 = max(0, int(round(delay_s * SR)))
        if i0 < out.size:
            n = min(seg.size, out.size - i0)
            out[i0 : i0 + n] += seg[:n] * gain
    out = apply_algo_reverb(out, space=space, wet=wet)
    out = finalize_cue(out, peak_dbfs=-1.5, attack_ms=attack_ms, fade_out_ms=30.0, drive=drive)
    return out, sorted(set(stems_used))


# ---------------------------------------------------------------------------
# 1. All 34 PSX Enemies (68 alert + attack cues)
# ---------------------------------------------------------------------------

PSX_ENEMY_RECIPES: dict[str, dict[str, Any]] = {
    # Floor 1
    "ward_husk": {
        "space": "vault",
        "alert_desc": "Split-rib quarantine shambler hollow undead moan and raspy growl.",
        "alert": [("oga_cur_gmoan1", 0.85, 0.0, 0.88, 0.0, 1.05, "lp"), ("oga_cur_m2_1", 0.78, 0.08, 0.86, 0.0, 0.92, None)],
        "alert_dur": 1.12,
        "attack_desc": "Shambling split-rib lunge with guttural undead snap.",
        "attack": [("oga_cur_m2_10", 0.90, 0.0, 0.85, 0.0, 0.40, None), ("oga_cur_bgrowl0", 0.85, 0.03, 0.90, 0.0, 0.72, None)],
        "attack_dur": 0.86,
    },
    "gutter_crawler": {
        "space": "cage",
        "alert_desc": "Low ankle-biter gutter malform rapid high-pitched snarl.",
        "alert": [("oga_cur_snarls2", 0.92, 0.0, 1.24, 0.43, 0.80, None), ("oga_cur_yucky0", 0.65, 0.08, 1.18, 0.0, 0.42, None)],
        "alert_dur": 0.86,
        "attack_desc": "Ferocious low ankle-snap lunge with wet yucky bite.",
        "attack": [("oga_cur_snarl_atk", 0.95, 0.0, 1.22, 0.16, 0.68, None), ("oga_cur_m2_8", 0.82, 0.02, 1.16, 0.0, 0.34, "chitin")],
        "attack_dur": 0.78,
    },
    "kennel_hindring": {
        "space": "cage",
        "alert_desc": "Scarred kennel bull-hound deep chest snarl and predatory growl.",
        "alert": [("oga_cur_snarl5", 0.92, 0.0, 0.86, 0.53, 0.98, None), ("oga_cur_bgrowl1", 0.82, 0.10, 0.92, 0.0, 0.92, None)],
        "alert_dur": 1.10,
        "attack_desc": "Bull-hound throat lunge and heavy snapping bite.",
        "attack": [("oga_cur_snarl_atk", 0.95, 0.0, 0.90, 2.12, 0.78, None), ("oga_cur_mp_4", 0.85, 0.03, 0.88, 0.0, 0.44, None)],
        "attack_dur": 0.86,
    },
    "ink_orderly": {
        "space": "vault",
        "alert_desc": "Gaunt long-arm inkbound orderly hollow ghost sigh and dark demon whisper.",
        "alert": [("oga_cur_ghost", 0.88, 0.0, 0.86, 0.0, 1.18, "shimmer"), ("oga_cur_demon_call1", 0.75, 0.08, 0.90, 1.33, 1.12, "lp")],
        "alert_dur": 1.26,
        "attack_desc": "Long-arm inkbound lash with razor spirit shriek and wet splatter.",
        "attack": [("oga_cur_spirit_shout", 0.92, 0.0, 0.92, 0.0, 0.86, None), ("oga_cur_yucky2", 0.78, 0.04, 1.05, 0.0, 0.58, "gurgle")],
        "attack_dur": 0.92,
    },
    # Floor 2
    "theatre_butcher": {
        "space": "vault",
        "alert_desc": "Ossuary carver heavy meat-cleaver beast growl and iron resonance.",
        "alert": [("oga_cur_bgrowl2", 0.95, 0.0, 0.82, 0.0, 1.08, None), ("oga_cur_mp_1", 0.72, 0.10, 0.80, 0.0, 0.65, "metal")],
        "alert_dur": 1.14,
        "attack_desc": "Heavy theatre cleaver chop and deep guttural butcher bark.",
        "attack": [("oga_cur_mv1_1", 0.92, 0.0, 0.82, 0.0, 0.72, None), ("oga_cur_snarl_atk", 0.82, 0.03, 0.78, 3.44, 0.80, "chitin")],
        "attack_dur": 0.92,
    },
    "dorsal_flayed": {
        "space": "cage",
        "alert_desc": "Eyeless vertebral specimen raspy bone-chitter and shrill flayed shriek.",
        "alert": [("oga_cur_m2_4", 0.88, 0.0, 1.14, 0.0, 0.58, "chitin"), ("oga_cur_snarls0", 0.85, 0.08, 1.12, 0.88, 0.92, None)],
        "alert_dur": 1.06,
        "attack_desc": "Whip-fast spine-spur thrust with sharp snapping shriek.",
        "attack": [("oga_cur_m2_17", 0.92, 0.0, 1.18, 0.0, 0.36, "chitin"), ("oga_cur_mv1_8", 0.88, 0.02, 1.12, 0.0, 0.32, None), ("oga_cur_yucky1", 0.68, 0.05, 1.10, 0.0, 0.52, None)],
        "attack_dur": 0.84,
    },
    "chorus_graft": {
        "space": "vault",
        "alert_desc": "Four-skull suture chorus detuned multi-voice demon call and overlapping moans.",
        "alert": [("oga_cur_demon_call", 0.92, 0.0, 1.0, 1.53, 1.28, "chorus"), ("oga_cur_child_spirit", 0.68, 0.10, 1.08, 0.27, 1.18, "hp")],
        "alert_dur": 1.38,
        "attack_desc": "Four-skull dissonant spirit shriek chorus blast.",
        "attack": [("oga_cur_spirit_shout", 0.92, 0.0, 1.04, 0.0, 0.90, "chorus"), ("oga_cur_snarls3", 0.72, 0.03, 1.15, 0.65, 0.82, None)],
        "attack_dur": 0.98,
    },
    "gullet_specimen": {
        "space": "vault",
        "alert_desc": "Spider-legged theatre maw-stalker chitinous rattle and wet gullet growl.",
        "alert": [("oga_cur_yucky3", 0.88, 0.0, 0.84, 0.0, 0.78, "gurgle"), ("oga_cur_mv1_2", 0.82, 0.08, 0.92, 0.0, 0.86, "chitin")],
        "alert_dur": 1.16,
        "attack_desc": "Vertical spider-maw crushing snap and wet gullet gulp.",
        "attack": [("oga_cur_snarl_atk", 0.92, 0.0, 0.84, 5.36, 0.82, "chitin"), ("oga_cur_yucky4", 0.88, 0.04, 0.88, 0.0, 0.68, "gurgle")],
        "attack_dur": 0.92,
    },
    # Floor 3
    "kiru_sentinel": {
        "space": "cage",
        "alert_desc": "Iron needle-stilt boiler-walker metallic comb-resonator growl and ring-mod servo whine.",
        "alert": [("oga_cur_m2_2", 0.88, 0.0, 1.05, 0.0, 0.44, "metal"), ("oga_cur_demon_growl", 0.85, 0.08, 1.08, 0.46, 0.98, "metal")],
        "alert_dur": 1.16,
        "attack_desc": "Needle-stilt hydraulic piston thrust and sharp metallic snap.",
        "attack": [("oga_cur_mp_2", 0.92, 0.0, 1.18, 0.0, 0.40, "metal"), ("oga_cur_mv1_4", 0.88, 0.02, 1.12, 0.0, 0.40, "metal"), ("oga_cur_m2_6", 0.72, 0.06, 1.20, 0.0, 0.38, "chitin")],
        "attack_dur": 0.86,
    },
    "slag_toad": {
        "space": "vault",
        "alert_desc": "Cinder-pipe bloater deep resonant toad croak and simmering ember gurgle.",
        "alert": [("oga_cur_yucky5", 0.95, 0.0, 0.72, 0.0, 0.86, "gurgle"), ("oga_cur_bgrowl3", 0.75, 0.08, 0.74, 0.0, 1.05, "pyre")],
        "alert_dur": 1.18,
        "attack_desc": "Slag-pipe pressurized cinder belch and eruptive wet blast.",
        "attack": [("oga_cur_yucky6", 0.95, 0.0, 0.76, 0.0, 0.88, "gurgle"), ("oga_cur_mp_3", 0.85, 0.03, 0.82, 0.0, 0.42, "pyre")],
        "attack_dur": 0.92,
    },
    "cinder_wisp": {
        "space": "vault",
        "alert_desc": "Ember-hook flame wraith crackling pyre roar and high ghostly shimmer.",
        "alert": [("oga_cur_ghost", 0.88, 0.0, 1.18, 0.0, 1.15, "pyre"), ("oga_cur_gmoan5", 0.82, 0.06, 1.22, 0.0, 1.12, "shimmer")],
        "alert_dur": 1.24,
        "attack_desc": "Searing ember-hook flame lash and phantom hiss.",
        "attack": [("oga_cur_spirit_shout", 0.90, 0.0, 1.16, 0.0, 0.86, "pyre"), ("oga_cur_pixie", 0.70, 0.03, 1.15, 0.0, 0.78, "shimmer")],
        "attack_dur": 0.94,
    },
    "furnace_glutton": {
        "space": "vault",
        "alert_desc": "Bloated furnace demon cavernous fire-roar and deep molten belly bellow.",
        "alert": [("oga_cur_demon_growl", 0.95, 0.0, 0.72, 1.90, 1.32, "pyre"), ("oga_cur_bgrowl4", 0.85, 0.10, 0.70, 0.0, 1.25, "lp")],
        "alert_dur": 1.42,
        "attack_desc": "Belly-maw furnace detonation with massive flame roar and heavy slam.",
        "attack": [("oga_cur_mp_6", 0.95, 0.0, 0.74, 0.0, 0.98, "pyre"), ("oga_cur_mv1_3", 0.88, 0.04, 0.76, 0.0, 0.75, "pyre")],
        "attack_dur": 1.08,
    },
    # Floor 4
    "flytrap_mantis": {
        "space": "vault",
        "alert_desc": "Toothed botanical mantis wet snapping hiss and sharp insectoid snarl.",
        "alert": [("oga_cur_snarls0", 0.88, 0.0, 1.10, 2.62, 0.92, "chitin"), ("oga_cur_yucky1", 0.72, 0.10, 1.05, 0.0, 0.56, "gurgle")],
        "alert_dur": 1.02,
        "attack_desc": "Razor scythe-arm botanical slash and toothed flytrap snap.",
        "attack": [("oga_cur_mv1_5", 0.92, 0.0, 1.12, 0.0, 0.48, "chitin"), ("oga_cur_snarl_atk", 0.85, 0.03, 1.14, 7.00, 0.74, None)],
        "attack_dur": 0.86,
    },
    "oculus_scarab": {
        "space": "cage",
        "alert_desc": "Giant-eye chitin beetle high-frequency carapace clicks and shrill chirp.",
        "alert": [("oga_cur_pixie", 0.88, 0.0, 1.25, 0.0, 0.82, "chitin"), ("oga_cur_m2_7", 0.82, 0.08, 1.28, 0.0, 0.46, "chitin")],
        "alert_dur": 0.96,
        "attack_desc": "Darting chitin ram with sharp carapace crack and shrill screech.",
        "attack": [("oga_cur_m2_8", 0.95, 0.0, 1.30, 0.0, 0.34, "chitin"), ("oga_cur_mv1_10", 0.85, 0.03, 1.26, 0.0, 0.34, "chitin")],
        "attack_dur": 0.82,
    },
    "briar_crawler": {
        "space": "vault",
        "alert_desc": "Tendril crab-spider rapid thorny skitter and raspy snarl.",
        "alert": [("oga_cur_snarls3", 0.88, 0.0, 1.18, 3.05, 0.92, "chitin"), ("oga_cur_m2_3", 0.78, 0.12, 1.16, 0.0, 0.52, None)],
        "alert_dur": 1.02,
        "attack_desc": "Briar tendril whip lash and thorny mandible snap.",
        "attack": [("oga_cur_mv1_7", 0.92, 0.0, 1.22, 0.0, 0.40, "chitin"), ("oga_cur_yucky2", 0.78, 0.04, 1.15, 0.0, 0.56, None)],
        "attack_dur": 0.82,
    },
    "venom_wyrm": {
        "space": "vault",
        "alert_desc": "Venomous conservatory fang-maw serpent prolonged sibilant hiss and wet coil.",
        "alert": [("oga_cur_snarl5", 0.92, 0.0, 1.05, 2.14, 1.12, "hp"), ("oga_cur_yucky4", 0.78, 0.10, 0.86, 0.0, 0.72, "gurgle")],
        "alert_dur": 1.24,
        "attack_desc": "Coiled serpent fang strike with venomous hiss and corrosive spit.",
        "attack": [("oga_cur_snarl_atk", 0.95, 0.0, 1.12, 8.97, 0.80, "hp"), ("oga_cur_yucky3", 0.88, 0.04, 1.05, 0.0, 0.72, "gurgle")],
        "attack_dur": 0.92,
    },
    # Floor 5
    "lure_drifter": {
        "space": "vault",
        "alert_desc": "Bobbing needle-tooth chancel drifter eerie underwater moan and spectral shimmer.",
        "alert": [("oga_cur_gmoan2", 0.90, 0.0, 1.08, 0.0, 1.18, "shimmer"), ("oga_cur_yucky0", 0.62, 0.16, 0.92, 0.0, 0.44, "gurgle")],
        "alert_dur": 1.26,
        "attack_desc": "Sudden needle-tooth aquatic snap and haunting shriek.",
        "attack": [("oga_cur_m2_5", 0.90, 0.0, 1.22, 0.0, 0.44, "chitin"), ("oga_cur_yucky5", 0.80, 0.03, 1.12, 0.0, 0.68, "gurgle")],
        "attack_dur": 0.88,
    },
    "mire_toad": {
        "space": "vault",
        "alert_desc": "Bilge-spitting mire croaker deep wet croak and bubbling throat swell.",
        "alert": [("oga_cur_yucky6", 0.95, 0.0, 0.82, 0.0, 0.95, "gurgle"), ("oga_cur_yucky1", 0.78, 0.18, 0.76, 0.0, 0.58, "gurgle")],
        "alert_dur": 1.20,
        "attack_desc": "Pressurized bilge-acid spit with wet croak and caustic splash.",
        "attack": [("oga_cur_yucky3", 0.95, 0.0, 0.92, 0.0, 0.78, "gurgle"), ("oga_cur_mp_5", 0.80, 0.03, 0.84, 0.0, 0.42, "gurgle")],
        "attack_dur": 0.90,
    },
    "silt_slug": {
        "space": "vault",
        "alert_desc": "Gelatinous melting silt-slug slow wet oozing gurgle and dark suction.",
        "alert": [("oga_cur_yucky4", 0.95, 0.0, 0.70, 0.0, 0.85, "gurgle"), ("oga_cur_gmoan3", 0.75, 0.06, 0.74, 0.0, 1.12, "gurgle")],
        "alert_dur": 1.22,
        "attack_desc": "Corrosive gelatinous lunge bursting into heavy wet ooze.",
        "attack": [("oga_cur_yucky5", 0.95, 0.0, 0.78, 0.0, 0.78, "gurgle"), ("oga_cur_m2_11", 0.78, 0.04, 0.76, 0.0, 0.54, "gurgle")],
        "attack_dur": 0.88,
    },
    "abyssal_angler": {
        "space": "vault",
        "alert_desc": "Deep-sea abyssal angler-man sub-aquatic monster bellow and cavernous gurgle.",
        "alert": [("oga_cur_bgrowl5", 0.95, 0.0, 0.68, 0.0, 1.28, "lp"), ("oga_cur_yucky6", 0.78, 0.12, 0.68, 0.0, 0.95, "gurgle")],
        "alert_dur": 1.38,
        "attack_desc": "Abyssal lantern-jaw crushing lunge with heavy dark-water slam.",
        "attack": [("oga_cur_mp_8", 0.95, 0.0, 0.72, 0.0, 0.94, "lp"), ("oga_cur_snarl_atk", 0.85, 0.03, 0.74, 10.90, 0.85, "gurgle")],
        "attack_dur": 1.02,
    },
    # Floor 6
    "crest_stalker": {
        "space": "cage",
        "alert_desc": "Xeno-gothic crested hound-biped razor hiss and predatory stalker snarl.",
        "alert": [("oga_cur_snarl5", 0.92, 0.0, 1.08, 4.75, 1.02, None), ("oga_cur_mv1_6", 0.78, 0.10, 1.10, 0.0, 0.48, "chitin")],
        "alert_dur": 1.12,
        "attack_desc": "Crested stalker rending claw swipe and sharp predatory snap.",
        "attack": [("oga_cur_snarl_atk", 0.95, 0.0, 1.06, 13.20, 0.80, None), ("oga_cur_mv1_11", 0.85, 0.03, 1.08, 0.0, 0.56, "chitin")],
        "attack_dur": 0.86,
    },
    "coral_archivist": {
        "space": "vault",
        "alert_desc": "Flayed coral-starburst seraph eerie choral demon call and crystalline shimmer.",
        "alert": [("oga_cur_demon_call1", 0.88, 0.0, 1.14, 3.19, 1.22, "shimmer"), ("oga_cur_child_spirit", 0.75, 0.08, 1.12, 0.27, 1.15, "shimmer")],
        "alert_dur": 1.32,
        "attack_desc": "Starburst coral-shard seraphic shriek and crystalline lash.",
        "attack": [("oga_cur_spirit_shout", 0.92, 0.0, 1.18, 0.0, 0.88, "shimmer"), ("oga_cur_m2_9", 0.78, 0.02, 1.24, 0.0, 0.52, "chitin")],
        "attack_dur": 0.96,
    },
    "brass_kiru": {
        "space": "cage",
        "alert_desc": "Brass armillary stilt-automaton bright brass comb-resonance and mechanical growl.",
        "alert": [("oga_cur_mv1_12", 0.88, 0.0, 1.12, 0.0, 0.52, "brass"), ("oga_cur_demon_growl", 0.82, 0.08, 1.16, 3.10, 1.08, "brass")],
        "alert_dur": 1.22,
        "attack_desc": "Armillary brass piston slam and ringing metallic blade strike.",
        "attack": [("oga_cur_mp_7", 0.92, 0.0, 1.20, 0.0, 0.45, "brass"), ("oga_cur_mv1_13", 0.85, 0.03, 1.18, 0.0, 0.50, "brass")],
        "attack_dur": 0.88,
    },
    "scythe_warden": {
        "space": "vault",
        "alert_desc": "Twin-scythe scriptorium executioner metallic blade resonance and solemn beast growl.",
        "alert": [("oga_cur_bgrowl3", 0.92, 0.0, 0.82, 0.0, 1.25, "metal"), ("oga_cur_demon_call1", 0.75, 0.12, 0.84, 5.68, 1.18, None)],
        "alert_dur": 1.38,
        "attack_desc": "Sweeping twin-scythe execution cleave with ringing iron resonance.",
        "attack": [("oga_cur_mv1_14", 0.95, 0.0, 0.84, 0.0, 0.64, "metal"), ("oga_cur_mp_10", 0.88, 0.04, 0.82, 0.0, 0.66, "metal")],
        "attack_dur": 0.98,
    },
    # Floor 7
    "viaduct_harvester": {
        "space": "vault",
        "alert_desc": "Muscular two-hand viaduct hunter deep war-growl and heavy snarl.",
        "alert": [("oga_cur_m2_13", 0.92, 0.0, 0.82, 0.0, 0.56, None), ("oga_cur_snarl5", 0.88, 0.08, 0.80, 6.78, 1.08, None)],
        "alert_dur": 1.24,
        "attack_desc": "Two-handed harvesting overhead slam with crushing brute roar.",
        "attack": [("oga_cur_m2_14", 0.95, 0.0, 0.82, 0.0, 0.60, None), ("oga_cur_bgrowl1", 0.85, 0.04, 0.80, 0.0, 0.85, "lp")],
        "attack_dur": 0.96,
    },
    "parapet_husk": {
        "space": "vault",
        "alert_desc": "Storm-bitten parapet spine-stalker wind-whipped hollow moan and dry rasp.",
        "alert": [("oga_cur_gmoan4", 0.90, 0.0, 0.92, 0.0, 1.08, "hp"), ("oga_cur_snarls0", 0.78, 0.10, 0.90, 4.95, 0.98, None)],
        "alert_dur": 1.18,
        "attack_desc": "Wind-driven bone-spine slash with hollow howl.",
        "attack": [("oga_cur_m2_12", 0.92, 0.0, 0.94, 0.0, 0.52, "chitin"), ("oga_cur_mv1_15", 0.85, 0.04, 0.92, 0.0, 0.56, None)],
        "attack_dur": 0.88,
    },
    "gale_hound": {
        "space": "vault",
        "alert_desc": "Scarred parapet red-hound piercing wind-swept snarl and sharp hound bark.",
        "alert": [("oga_cur_snarls3", 0.92, 0.0, 1.08, 6.33, 0.98, None), ("oga_cur_m2_16", 0.80, 0.16, 1.12, 0.0, 0.54, None)],
        "alert_dur": 1.08,
        "attack_desc": "Gale-speed leaping hound bite and tearing feral snarl.",
        "attack": [("oga_cur_snarls2", 0.95, 0.0, 1.12, 2.93, 0.78, None), ("oga_cur_mv1_16", 0.85, 0.03, 1.10, 0.0, 0.48, None)],
        "attack_dur": 0.88,
    },
    "tusk_colossus": {
        "space": "vault",
        "alert_desc": "Massive 2.45m tusked juggernaut earth-shaking colossal beast bellow.",
        "alert": [("oga_cur_bgrowl4", 0.95, 0.0, 0.66, 0.0, 1.35, "lp"), ("oga_cur_demon_growl", 0.88, 0.10, 0.64, 0.46, 1.25, "lp")],
        "alert_dur": 1.44,
        "attack_desc": "Colossal tusk gore and seismic viaduct impact roar.",
        "attack": [("oga_cur_mp_6", 0.95, 0.0, 0.68, 0.0, 1.02, "lp"), ("oga_cur_m2_1", 0.90, 0.04, 0.68, 0.0, 1.02, None)],
        "attack_dur": 1.12,
    },
    # Floor 8
    "reliquary_seraph": {
        "space": "vault",
        "alert_desc": "Crimson-gold bone-frill wraith cathedral chorus, ethereal moan, and shimmering resonance.",
        "alert": [("oga_cur_demon_call", 0.88, 0.0, 1.08, 5.71, 1.32, "shimmer"), ("oga_cur_ghost", 0.82, 0.08, 1.10, 0.0, 1.25, "shimmer")],
        "alert_dur": 1.40,
        "attack_desc": "Reliquary seraphic smite combining shimmering spirit shout and resonant brass ring.",
        "attack": [("oga_cur_spirit_shout", 0.95, 0.0, 1.08, 0.0, 0.92, "shimmer"), ("oga_cur_mv1_17", 0.80, 0.03, 1.16, 0.0, 0.48, "brass")],
        "attack_dur": 1.02,
    },
    "pyre_morph": {
        "space": "vault",
        "alert_desc": "Ember-cored morphing fiend roaring pyre flames and shifting ghostly wail.",
        "alert": [("oga_cur_gmoan2", 0.88, 0.0, 0.94, 0.0, 1.22, "pyre"), ("oga_cur_snarl5", 0.82, 0.08, 0.96, 8.96, 1.15, "pyre")],
        "alert_dur": 1.32,
        "attack_desc": "Eruptive pyre-hand flame detonation and searing shriek.",
        "attack": [("oga_cur_spirit_shout", 0.92, 0.0, 0.96, 0.0, 0.92, "pyre"), ("oga_cur_mp_9", 0.88, 0.03, 0.98, 0.0, 0.52, "pyre")],
        "attack_dur": 1.02,
    },
    "chasm_crawler": {
        "space": "vault",
        "alert_desc": "Multi-armed digitigrade horror rapid clawing snarl and abyssal growl.",
        "alert": [("oga_cur_snarls3", 0.92, 0.0, 0.88, 9.94, 1.16, "chitin"), ("oga_cur_bgrowl2", 0.85, 0.10, 0.86, 0.0, 1.08, None)],
        "alert_dur": 1.26,
        "attack_desc": "Flurry of multi-armed rending strikes and deep predatory snap.",
        "attack": [("oga_cur_mv1_18", 0.92, 0.0, 0.92, 0.0, 0.42, "chitin"), ("oga_cur_m2_15", 0.88, 0.08, 0.90, 0.0, 0.52, None), ("oga_cur_mv1_9", 0.82, 0.16, 0.94, 0.0, 0.36, "chitin")],
        "attack_dur": 0.96,
    },
    "ossuary_sovereign": {
        "space": "vault",
        "alert_desc": "Final Boss gilded-bone blade-lord: dark choral majesty, metallic resonance, and sovereign roar.",
        "alert": [("oga_cur_demon_call", 0.92, 0.0, 0.82, 7.91, 1.48, "chorus"), ("oga_cur_demon_growl", 0.90, 0.12, 0.72, 1.90, 1.40, "brass"), ("oga_cur_ghost", 0.65, 0.18, 0.90, 0.0, 1.32, "shimmer")],
        "alert_dur": 1.62,
        "attack_desc": "Sovereign gilded blade-lord judgment cleave with ringing royal resonance and dark chorus.",
        "attack": [("oga_cur_mp_10", 0.95, 0.0, 0.78, 0.0, 0.72, "brass"), ("oga_cur_spirit_shout", 0.88, 0.03, 0.82, 0.0, 0.96, "chorus"), ("oga_cur_bgrowl5", 0.88, 0.05, 0.76, 0.0, 1.05, None)],
        "attack_dur": 1.18,
    },
    # Roamers (2)
    "roamer_scout": {
        "space": "cage",
        "alert_desc": "Iridescent beetle-eye roamer scout high-pitched chitin chirp and alert ping.",
        "alert": [("oga_cur_pixie", 0.92, 0.0, 1.32, 0.0, 0.78, "chitin"), ("oga_cur_m2_6", 0.82, 0.08, 1.35, 0.0, 0.38, "brass")],
        "alert_dur": 0.90,
        "attack_desc": "Darting scout sting with sharp chitin snap and shrill chirp.",
        "attack": [("oga_cur_m2_8", 0.95, 0.0, 1.34, 0.0, 0.34, "chitin"), ("oga_cur_pixie", 0.82, 0.03, 1.28, 0.0, 0.62, "chitin")],
        "attack_dur": 0.78,
    },
    "roamer_caller": {
        "space": "vault",
        "alert_desc": "Fourfold screaming herald piercing multi-voice spirit call and echoing ritual chorus.",
        "alert": [("oga_cur_spirit_shout", 0.95, 0.0, 1.12, 0.0, 1.15, "chorus"), ("oga_cur_demon_call", 0.82, 0.10, 1.08, 10.68, 1.22, "shimmer")],
        "alert_dur": 1.38,
        "attack_desc": "Herald sonic scream wave layered with frantic multi-skull shriek.",
        "attack": [("oga_cur_spirit_shout", 0.95, 0.0, 1.20, 0.0, 0.94, "chorus"), ("oga_cur_child_spirit", 0.78, 0.03, 1.16, 0.27, 0.92, "hp")],
        "attack_dur": 1.02,
    },
}

# ---------------------------------------------------------------------------
# 2. All 9 PSX Archetypes (18 death + stagger cues)
# ---------------------------------------------------------------------------

PSX_ARCHETYPE_RECIPES: dict[str, dict[str, Any]] = {
    "biped_brute": {
        "space": "vault",
        "death_desc": "Heavy biped brute dying beast groan and weighted collapse.",
        "death": [("oga_cur_die_beast", 0.95, 0.0, 0.84, 0.0, 1.28, None), ("oga_cur_m2_15", 0.80, 0.10, 0.80, 0.0, 0.56, "lp")],
        "death_dur": 1.34,
        "stagger_desc": "Biped brute reeling pain grunt and staggered snarl.",
        "stagger": [("oga_cur_mp_8", 0.92, 0.0, 0.88, 0.0, 0.86, None), ("oga_cur_m2_11", 0.78, 0.05, 0.86, 0.0, 0.52, None)],
        "stagger_dur": 0.94,
    },
    "quadruped_stalker": {
        "space": "cage",
        "death_desc": "Quadruped hound-stalker dying yelp and collapsing snarl.",
        "death": [("oga_cur_die_beast", 0.92, 0.0, 1.14, 0.0, 1.05, None), ("oga_cur_snarls2", 0.72, 0.08, 0.92, 4.99, 0.88, None)],
        "death_dur": 1.12,
        "stagger_desc": "Quadruped stalker sharp startled yelp and recoil snap.",
        "stagger": [("oga_cur_m2_17", 0.92, 0.0, 1.16, 0.0, 0.38, None), ("oga_cur_snarls0", 0.78, 0.04, 1.12, 6.57, 0.76, None)],
        "stagger_dur": 0.84,
    },
    "arachnid_carapace": {
        "space": "cage",
        "death_desc": "Arachnid carapace shattering chitin collapse and dying shrill hiss.",
        "death": [("oga_cur_die_pixie", 0.92, 0.0, 0.96, 0.0, 1.10, "chitin"), ("oga_cur_mv1_9", 0.82, 0.06, 1.12, 0.0, 0.42, "chitin")],
        "death_dur": 1.18,
        "stagger_desc": "Arachnid carapace sharp shell crack and startled chitinous chirp.",
        "stagger": [("oga_cur_mv1_8", 0.92, 0.0, 1.22, 0.0, 0.34, "chitin"), ("oga_cur_pixie", 0.78, 0.03, 1.18, 0.0, 0.68, "chitin")],
        "stagger_dur": 0.80,
    },
    "floating_horror": {
        "space": "vault",
        "death_desc": "Floating horror dissolving spectral wail fading into ethereal shimmer.",
        "death": [("oga_cur_gmoan1", 0.92, 0.0, 0.82, 0.0, 1.38, "shimmer"), ("oga_cur_ghost", 0.78, 0.08, 0.86, 0.0, 1.30, "shimmer")],
        "death_dur": 1.45,
        "stagger_desc": "Floating horror jarring ethereal recoil moan and fractured shimmer.",
        "stagger": [("oga_cur_gmoan5", 0.92, 0.0, 1.14, 0.0, 0.92, "shimmer"), ("oga_cur_die_pixie", 0.62, 0.03, 1.18, 0.0, 0.78, "hp")],
        "stagger_dur": 0.98,
    },
    "construct_bot": {
        "space": "cage",
        "death_desc": "Construct automaton winding down metallic power-off groan and iron collapse.",
        "death": [("oga_cur_die_beast", 0.92, 0.0, 0.76, 0.0, 1.38, "metal"), ("oga_cur_mp_6", 0.82, 0.14, 0.78, 0.0, 0.98, "brass")],
        "death_dur": 1.48,
        "stagger_desc": "Construct automaton jammed metallic grind and sharp stagger clang.",
        "stagger": [("oga_cur_mp_7", 0.92, 0.0, 1.12, 0.0, 0.46, "metal"), ("oga_cur_mv1_12", 0.82, 0.04, 1.05, 0.0, 0.54, "brass")],
        "stagger_dur": 0.90,
    },
    "toad_bloater": {
        "space": "vault",
        "death_desc": "Toad bloater wet gastric rupture, dying croak deflation, and heavy splash.",
        "death": [("oga_cur_yucky6", 0.95, 0.0, 0.72, 0.0, 1.08, "gurgle"), ("oga_cur_die_beast", 0.82, 0.08, 0.78, 0.0, 1.18, "gurgle")],
        "death_dur": 1.30,
        "stagger_desc": "Toad bloater stunned hollow croak and wet slime slosh.",
        "stagger": [("oga_cur_yucky2", 0.92, 0.0, 0.84, 0.0, 0.64, "gurgle"), ("oga_cur_yucky0", 0.78, 0.05, 0.88, 0.0, 0.44, "gurgle")],
        "stagger_dur": 0.88,
    },
    "serpent_worm": {
        "space": "vault",
        "death_desc": "Serpent worm deflating venomous hiss and wet collapsing slither.",
        "death": [("oga_cur_snarl5", 0.88, 0.0, 0.76, 11.11, 1.18, "hp"), ("oga_cur_yucky4", 0.85, 0.08, 0.78, 0.0, 0.82, "gurgle")],
        "death_dur": 1.24,
        "stagger_desc": "Serpent worm recoiling hiss and wet scale slap.",
        "stagger": [("oga_cur_snarls0", 0.92, 0.0, 1.05, 10.04, 0.78, "hp"), ("oga_cur_yucky1", 0.78, 0.04, 0.95, 0.0, 0.56, "gurgle")],
        "stagger_dur": 0.84,
    },
    "many_headed": {
        "space": "vault",
        "death_desc": "Many-headed chorus dying dissonant multi-voice collapse and fading shriek.",
        "death": [("oga_cur_demon_call", 0.90, 0.0, 0.78, 12.61, 1.35, "chorus"), ("oga_cur_die_pixie", 0.82, 0.08, 0.84, 0.0, 1.18, "chorus")],
        "death_dur": 1.42,
        "stagger_desc": "Many-headed chorus staggered overlapping gasps and disrupted call.",
        "stagger": [("oga_cur_spirit_shout", 0.88, 0.0, 0.92, 0.0, 0.86, "chorus"), ("oga_cur_mv1_15", 0.75, 0.04, 1.08, 0.0, 0.54, None)],
        "stagger_dur": 0.96,
    },
    "cc0_3d": {
        "space": "vault",
        "death_desc": "Landmark horror massive dying bellow and vault-shaking collapse.",
        "death": [("oga_cur_die_beast", 0.95, 0.0, 0.70, 0.0, 1.42, "lp"), ("oga_cur_demon_growl", 0.85, 0.08, 0.68, 3.10, 1.32, "lp")],
        "death_dur": 1.50,
        "stagger_desc": "Landmark horror deep resonant stagger roar.",
        "stagger": [("oga_cur_mp_8", 0.95, 0.0, 0.76, 0.0, 0.98, "lp"), ("oga_cur_bgrowl2", 0.80, 0.06, 0.78, 0.0, 0.95, None)],
        "stagger_dur": 1.06,
    },
}

# ---------------------------------------------------------------------------
# 3. All 24 Existing Night Study, Mimic, Doppelganger & Shared Anatomy Cues
#    (rebuilt strictly from the 7 curated CC0 packs)
# ---------------------------------------------------------------------------

LEGACY_24_RECIPES: list[dict[str, Any]] = [
    {"id": "study01_caisson_alert", "name": "Study 01 Caisson: Alert", "subgroup": "study_01", "space": "vault", "dur": 1.52,
     "desc": "Flooded iron caisson metallic comb-groan and deep sub-heavy bellow.",
     "layers": [("oga_cur_demon_growl", 0.90, 0.0, 0.74, 0.46, 1.42, "metal"), ("oga_cur_bgrowl4", 0.82, 0.12, 0.72, 0.0, 1.32, "lp")]},
    {"id": "study01_caisson_attack", "name": "Study 01 Caisson: Attack", "subgroup": "study_01", "space": "vault", "dur": 1.08,
     "desc": "Heavy iron caisson slam and violent pressurized metallic surge.",
     "layers": [("oga_cur_mp_6", 0.92, 0.0, 0.76, 0.0, 0.98, "metal"), ("oga_cur_mv1_1", 0.85, 0.04, 0.80, 0.0, 0.74, "metal")]},
    {"id": "study02_meridian_alert", "name": "Study 02 Meridian: Alert", "subgroup": "study_02", "space": "cage", "dur": 1.32,
     "desc": "Taut meridian wire-like metallic resonance and hollow polar sigh.",
     "layers": [("oga_cur_ghost", 0.85, 0.0, 1.12, 0.0, 1.24, "brass"), ("oga_cur_snarl5", 0.78, 0.08, 1.15, 13.13, 1.10, "metal")]},
    {"id": "study02_meridian_attack", "name": "Study 02 Meridian: Attack", "subgroup": "study_02", "space": "cage", "dur": 0.92,
     "desc": "Razor magnetic needle-blade metallic snap and high wire whip.",
     "layers": [("oga_cur_mp_2", 0.92, 0.0, 1.24, 0.0, 0.42, "brass"), ("oga_cur_mv1_4", 0.85, 0.03, 1.20, 0.0, 0.44, "metal")]},
    {"id": "study03_orchard_alert", "name": "Study 03 Orchard: Alert", "subgroup": "study_03", "space": "vault", "dur": 1.36,
     "desc": "Wet botanical husk squelch and guttural orchard gurgle.",
     "layers": [("oga_cur_yucky5", 0.92, 0.0, 0.82, 0.0, 0.86, "gurgle"), ("oga_cur_snarls3", 0.80, 0.14, 0.92, 12.33, 1.12, "gurgle")]},
    {"id": "study03_orchard_attack", "name": "Study 03 Orchard: Attack", "subgroup": "study_03", "space": "vault", "dur": 0.98,
     "desc": "Violent botanical jaw snap and wet organic rind split.",
     "layers": [("oga_cur_yucky3", 0.92, 0.0, 0.90, 0.0, 0.80, "gurgle"), ("oga_cur_m2_13", 0.85, 0.03, 0.95, 0.0, 0.56, "chitin")]},
    {"id": "study04_glaze_alert", "name": "Study 04 Glaze: Alert", "subgroup": "study_04", "space": "vault", "dur": 1.42,
     "desc": "Kiln heat hiss, cracking vitreous glaze, and shimmering high chime.",
     "layers": [("oga_cur_ghost", 0.85, 0.0, 1.26, 0.0, 1.30, "shimmer"), ("oga_cur_pixie", 0.78, 0.10, 1.22, 0.0, 0.92, "chitin")]},
    {"id": "study04_glaze_attack", "name": "Study 04 Glaze: Attack", "subgroup": "study_04", "space": "vault", "dur": 1.06,
     "desc": "Explosive vitrified glaze shard burst and sharp crystalline crunch.",
     "layers": [("oga_cur_m2_9", 0.92, 0.0, 1.26, 0.0, 0.54, "chitin"), ("oga_cur_spirit_shout", 0.82, 0.03, 1.20, 0.0, 0.92, "shimmer")]},
    {"id": "study05_velvet_alert", "name": "Study 05 Velvet: Alert", "subgroup": "study_05", "space": "vault", "dur": 1.56,
     "desc": "Dark velvet funeral moan, heavy resonance, and hollow ghostly exhale.",
     "layers": [("oga_cur_gmoan3", 0.92, 0.0, 0.84, 0.0, 1.46, "lp"), ("oga_cur_demon_call1", 0.78, 0.12, 0.82, 7.06, 1.32, "shimmer")]},
    {"id": "study05_velvet_attack", "name": "Study 05 Velvet: Attack", "subgroup": "study_05", "space": "vault", "dur": 1.20,
     "desc": "Feral velvet shroud lunge and deep predatory beast strike.",
     "layers": [("oga_cur_bgrowl3", 0.92, 0.0, 0.86, 0.0, 1.08, None), ("oga_cur_snarl_atk", 0.85, 0.04, 0.88, 0.16, 0.92, None)]},
    {"id": "study06_carbon_alert", "name": "Study 06 Carbon: Alert", "subgroup": "study_06", "space": "cage", "dur": 1.30,
     "desc": "Carbon ledger mechanical ratchet resonance and dry clockwork rasp.",
     "layers": [("oga_cur_snarls0", 0.85, 0.0, 1.15, 11.42, 1.18, "metal"), ("oga_cur_m2_4", 0.82, 0.14, 1.18, 0.0, 0.58, "brass")]},
    {"id": "study06_carbon_attack", "name": "Study 06 Carbon: Attack", "subgroup": "study_06", "space": "cage", "dur": 0.92,
     "desc": "Clockwork escapement release driving a sharp iron press strike.",
     "layers": [("oga_cur_mp_4", 0.92, 0.0, 1.14, 0.0, 0.45, "metal"), ("oga_cur_mv1_10", 0.85, 0.04, 1.22, 0.0, 0.34, "brass")]},
    {"id": "mimic_creak_lure", "name": "Mimic: Creak Lure", "subgroup": "mimic", "space": "vault", "dur": 1.60,
     "desc": "Deceptive creaking timber-like vocal rasp hiding a low predatory growl.",
     "layers": [("oga_cur_gmoan4", 0.82, 0.0, 0.80, 0.0, 1.48, "chitin"), ("oga_cur_bgrowl1", 0.85, 0.28, 0.78, 0.0, 1.18, "lp")]},
    {"id": "mimic_jaw_snap", "name": "Mimic: Jaw Snap", "subgroup": "mimic", "space": "vault", "dur": 0.96,
     "desc": "Sudden predatory lunge and splintering heavy jaw clamp.",
     "layers": [("oga_cur_mv1_2", 0.92, 0.0, 0.86, 0.0, 0.88, "chitin"), ("oga_cur_snarl_atk", 0.88, 0.02, 0.88, 5.36, 0.82, None)]},
    {"id": "mimic_defeat", "name": "Mimic: Defeat", "subgroup": "mimic", "space": "vault", "dur": 1.28,
     "desc": "Splintering chest collapse and guttural dying beast groan.",
     "layers": [("oga_cur_die_beast", 0.92, 0.0, 0.86, 0.0, 1.20, None), ("oga_cur_m2_12", 0.82, 0.08, 0.88, 0.0, 0.54, "chitin")]},
    {"id": "doppelganger_whisper", "name": "Doppelganger: Whisper", "subgroup": "doppelganger", "space": "vault", "dur": 1.48,
     "desc": "Spectral mirror-breath layered with an eerie high-register phantom moan.",
     "layers": [("oga_cur_ghost", 0.90, 0.0, 1.04, 0.0, 1.38, "shimmer"), ("oga_cur_child_spirit", 0.78, 0.10, 1.06, 0.27, 1.28, "shimmer")]},
    {"id": "doppelganger_mirror_strike", "name": "Doppelganger: Mirror Strike", "subgroup": "doppelganger", "space": "vault", "dur": 1.02,
     "desc": "Sharp mirrored lash fracturing glass with a piercing spectral shriek.",
     "layers": [("oga_cur_spirit_shout", 0.92, 0.0, 1.14, 0.0, 0.92, "shimmer"), ("oga_cur_m2_8", 0.85, 0.02, 1.28, 0.0, 0.36, "chitin")]},
    {"id": "doppelganger_shatter", "name": "Doppelganger: Shatter", "subgroup": "doppelganger", "space": "vault", "dur": 1.38,
     "desc": "Full silvered-mirror collapse into cascading crystalline shards and fading death wail.",
     "layers": [("oga_cur_die_pixie", 0.92, 0.0, 1.08, 0.0, 1.28, "shimmer"), ("oga_cur_mv1_7", 0.85, 0.04, 1.24, 0.0, 0.42, "chitin")]},
    {"id": "enemy_tackle_scuff", "name": "Enemy: Tackle Scuff", "subgroup": "shared", "space": "cage", "dur": 0.92,
     "desc": "Heavy lunging charge snarl and weighted tackle rush.",
     "layers": [("oga_cur_snarl5", 0.90, 0.0, 0.94, 15.86, 0.84, "lp"), ("oga_cur_m2_10", 0.82, 0.08, 0.90, 0.0, 0.38, None)]},
    {"id": "enemy_stagger_open", "name": "Enemy: Stagger Open", "subgroup": "shared", "space": "vault", "dur": 1.04,
     "desc": "Reeling creature pain cry and heavy chest grunt exposing a stagger window.",
     "layers": [("oga_cur_mp_8", 0.92, 0.0, 0.90, 0.0, 0.94, None), ("oga_cur_m2_14", 0.78, 0.06, 0.88, 0.0, 0.60, None)]},
    {"id": "arterial_rupture", "name": "Anatomy: Arterial Rupture", "subgroup": "shared", "space": "cage", "dur": 1.02,
     "desc": "Visceral wet rupture bursting into pressurized organic splatter.",
     "layers": [("oga_cur_yucky4", 0.95, 0.0, 0.96, 0.0, 0.82, "gurgle"), ("oga_cur_yucky2", 0.88, 0.04, 1.08, 0.0, 0.62, "gurgle")]},
    {"id": "bone_splinter_break", "name": "Anatomy: Bone Splinter Break", "subgroup": "shared", "space": "cage", "dur": 0.84,
     "desc": "Deep structural bone snap with sharp dry splinter crunch.",
     "layers": [("oga_cur_mv1_4", 0.92, 0.0, 1.12, 0.0, 0.42, "chitin"), ("oga_cur_m2_5", 0.88, 0.03, 1.08, 0.0, 0.44, "chitin")]},
    {"id": "weakpoint_expose_pulse", "name": "Anatomy: Weak-Point Expose Pulse", "subgroup": "shared", "space": "vault", "dur": 1.36,
     "desc": "Harmonic spectral pulse and resonant shimmering overtone signaling an exposed weak point.",
     "layers": [("oga_cur_ghost", 0.88, 0.0, 1.24, 0.0, 1.26, "shimmer"), ("oga_cur_pixie", 0.78, 0.06, 1.18, 0.0, 0.96, "shimmer")]},
    {"id": "enemy_defeat_collapse", "name": "Enemy: Defeat Collapse", "subgroup": "shared", "space": "vault", "dur": 1.44,
     "desc": "Final dying beast groan and heavy weighted body collapse.",
     "layers": [("oga_cur_die_beast", 0.95, 0.0, 0.82, 0.0, 1.34, None), ("oga_cur_bgrowl0", 0.78, 0.14, 0.76, 0.0, 0.82, "lp")]},
]


# ---------------------------------------------------------------------------
# Manifest, cue-sources & CREDITS.json updater (with orphan pruning!)
# ---------------------------------------------------------------------------


def update_manifests_and_credits(
    built_specs: list[dict[str, Any]],
    sources_root: Path,
    used_curated_ids: set[str],
) -> tuple[int, int, int]:
    manifest = json.loads(ENEMY_MANIFEST_PATH.read_text(encoding="utf-8"))
    old_by_id = {c["id"]: c for c in manifest.get("cues", [])}
    new_cues: list[dict[str, Any]] = []
    new_sources: dict[str, Any] = {}

    for spec in built_specs:
        cid = spec["id"]
        wav_rel = f"wav/{cid}.wav"
        m = spec["metrics"]
        prev = old_by_id.get(cid, {})
        stems = spec["stems"]
        new_cues.append(
            {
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
                "sources": stems,
                "description": spec["description"],
            }
        )
        new_sources[cid] = {
            "wav": wav_rel,
            "stems": stems,
            "ir": None,
            "description": spec["description"],
        }

    manifest["cues"] = new_cues
    ENEMY_MANIFEST_PATH.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    ENEMY_CUE_SOURCES_PATH.write_text(json.dumps(new_sources, indent=2) + "\n", encoding="utf-8")

    # Collect all stem names referenced across ALL 4 redesign banks so we prune unused oga_* cleanly
    referenced_stems: set[str] = set()
    for bank_name in ["combat_weapons", "enemies_and_horror", "foley_and_items", "environments_and_studies"]:
        cs_path = REDESIGN_DIR / bank_name / "cue-sources.json"
        if not cs_path.is_file():
            continue
        cs = json.loads(cs_path.read_text(encoding="utf-8"))
        for entry in cs.values():
            for k in ("stems", "all_sources"):
                if isinstance(entry.get(k), list):
                    referenced_stems.update(entry[k])

    # Load curated catalog metadata
    cat = json.loads((sources_root / "CATALOG.json").read_text(encoding="utf-8"))
    packs_by_slug = {p["slug"]: p for p in cat["verified_cc0_packs"]}
    files_by_path: dict[str, dict[str, Any]] = {}
    for p in cat["verified_cc0_packs"]:
        for f in p["audio_files"]:
            files_by_path[f["local_path"]] = f

    credits = json.loads(CREDITS_PATH.read_text(encoding="utf-8"))
    # Keep all non-oga_ stems AND any oga_ stem still referenced by one of the 4 banks (not oga_cur_, which we rebuild fresh)
    kept_stems = [
        s
        for s in credits["stems"]
        if (not s["name"].startswith("oga_"))
        or (not s["name"].startswith("oga_cur_") and s["name"] in referenced_stems)
    ]

    curated_entries = []
    for stem_id in sorted(used_curated_ids):
        info = CURATED_STEMS[stem_id]
        pack = packs_by_slug[info["pack"]]
        abs_path = str(sources_root / info["rel"])
        fmeta = files_by_path.get(abs_path)
        file_sha = fmeta["sha256"] if fmeta else sha256_file(Path(abs_path))
        dur_s = round(fmeta["ffprobe"]["duration_s"], 3) if fmeta else round(decode_mono_48k(Path(abs_path)).size / SR, 3)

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

        curated_entries.append(
            {
                "name": stem_id,
                "file": f"opengameart_cc0_curated/{info['rel']}",
                "origin": "opengameart_cc0",
                "title": f"{pack['title']} — {Path(info['rel']).name}",
                "author": pack["author"],
                "license": "CC0-1.0",
                "url": pack["page_url"],
                "download_url": dl_url,
                "raw_sha256": raw_sha,
                "category": info["cat"],
                "duration_s": dur_s,
                "sha256": file_sha,
            }
        )

    credits["stems"] = kept_stems + curated_entries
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
    return len(new_cues), len(curated_entries), oga_count


# ---------------------------------------------------------------------------
# Listening showcase reels (48 kHz mono FLAC)
# ---------------------------------------------------------------------------


def encode_flac_reel(events: list[tuple[np.ndarray, float, float]], out_path: Path) -> dict[str, float]:
    max_n = max(int(round(d * SR)) + w.size for w, _, d in events)
    reel = np.zeros(max_n, dtype=np.float64)
    for w, g, d in events:
        i0 = int(round(d * SR))
        reel[i0 : i0 + w.size] += w * g
    reel = finalize_cue(reel, peak_dbfs=-1.5, attack_ms=2.0, fade_out_ms=60.0, drive=1.0)
    pcm = np.clip(np.rint(reel * 32767.0), -32768, 32767).astype("<i2")
    out_path.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(
        [
            "ffmpeg", "-nostdin", "-y", "-v", "error",
            "-f", "s16le", "-ar", str(SR), "-ac", "1", "-i", "-",
            "-c:a", "flac", "-compression_level", "8", str(out_path),
        ],
        input=pcm.tobytes(),
        check=True,
    )
    return measure_cue(reel)


def render_psx_reel(roster_enemies: list[dict[str, Any]]) -> dict[str, float]:
    events: list[tuple[np.ndarray, float, float]] = []
    t = 0.25

    def place(cid: str, gap_s: float = 0.20) -> None:
        nonlocal t
        wav = read_pcm16_wav(ENEMY_WAV_DIR / f"{cid}.wav")
        events.append((wav, 1.0, t))
        t += (wav.size / SR) + gap_s

    by_floor: dict[str, list[dict[str, Any]]] = {}
    for e in roster_enemies:
        by_floor.setdefault(str(e.get("floor", "Roamer")), []).append(e)

    for floor_key in ["Floor 1", "Floor 2", "Floor 3", "Floor 4", "Floor 5", "Floor 6", "Floor 7", "Floor 8", "Roamer"]:
        group = by_floor.get(floor_key, [])
        picks = group if floor_key == "Roamer" else ([group[1], group[3]] if len(group) >= 4 else group)
        for e in picks:
            place(f"psx_{e['id']}_alert", 0.14)
            place(f"psx_{e['id']}_attack", 0.30)
        t += 0.22

    t += 0.35
    for arch in PSX_ARCHETYPE_RECIPES:
        place(f"psx_arch_{arch}_stagger", 0.14)
        place(f"psx_arch_{arch}_death", 0.28)

    return encode_flac_reel(events, PSX_REEL_PATH)


def render_enemy_combat_reel() -> dict[str, float]:
    events: list[tuple[np.ndarray, float, float]] = []
    t = 0.25

    def place(wav_dir: Path, cid: str, gap_s: float = 0.25) -> None:
        nonlocal t
        wav = read_pcm16_wav(wav_dir / f"{cid}.wav")
        events.append((wav, 1.0, t))
        t += (wav.size / SR) + gap_s

    for rec in LEGACY_24_RECIPES:
        place(ENEMY_WAV_DIR, rec["id"], 0.24)
    t += 0.45
    for cid in [
        "crossbow_loose", "relic_cast", "contact_cast_rune",
        "intercept_catch", "riposte_return",
        "cue_block_tell", "cue_dodge_tell", "cue_volley_tell",
    ]:
        place(COMBAT_WAV_DIR, cid, 0.28)

    return encode_flac_reel(events, ENEMY_COMBAT_REEL_PATH)


def main() -> int:
    parser = argparse.ArgumentParser(description="Build ALL 110 enemy & horror SFX strictly from the 7 curated CC0 packs.")
    parser.add_argument("--sources", type=Path, default=Path("/tmp/vesper_oga_cc0_curated"))
    parser.add_argument("--no-reels", action="store_true")
    args = parser.parse_args()

    if not (args.sources / "CATALOG.json").is_file():
        print(f"ERROR: Missing CATALOG.json under {args.sources}", file=sys.stderr)
        return 1

    roster = json.loads(PSX_ROSTER_PATH.read_text(encoding="utf-8"))
    enemies = roster["enemies"]
    assert len(enemies) == 34

    loader = CuratedLoader(args.sources)
    built: list[dict[str, Any]] = []

    # 1. Build 24 Night Study / Mimic / Doppelganger / Shared Anatomy cues
    for rec in LEGACY_24_RECIPES:
        cid = rec["id"]
        audio, stems = render_layers(
            loader, rec["layers"], rec["dur"], space=rec["space"], wet=0.16, attack_ms=1.5, drive=1.75
        )
        out_path = ENEMY_WAV_DIR / f"{cid}.wav"
        write_pcm16_wav(out_path, audio)
        built.append(
            {
                "id": cid,
                "name": rec["name"],
                "subgroup": rec["subgroup"],
                "description": rec["desc"],
                "stems": stems,
                "metrics": measure_cue(read_pcm16_wav(out_path)),
            }
        )

    # 2. Build 68 per-PSX-enemy cues
    for e in enemies:
        eid = e["id"]
        ename = e["name"]
        floor_tag = str(e.get("floor", "Roamer")).lower().replace(" ", "_")
        rec = PSX_ENEMY_RECIPES[eid]
        for kind, atk_ms, drv in [("alert", 2.0, 1.65), ("attack", 0.8, 1.85)]:
            cid = f"psx_{eid}_{kind}"
            audio, stems = render_layers(
                loader, rec[kind], rec[f"{kind}_dur"], space=rec["space"], wet=0.15, attack_ms=atk_ms, drive=drv
            )
            out_path = ENEMY_WAV_DIR / f"{cid}.wav"
            write_pcm16_wav(out_path, audio)
            built.append(
                {
                    "id": cid,
                    "name": f"PSX {ename}: {kind.title()}",
                    "subgroup": f"psx_{floor_tag}",
                    "description": rec[f"{kind}_desc"],
                    "stems": stems,
                    "metrics": measure_cue(read_pcm16_wav(out_path)),
                }
            )

    # 3. Build 18 archetype state cues
    for arch, rec in PSX_ARCHETYPE_RECIPES.items():
        for kind, atk_ms, drv in [("stagger", 1.0, 1.75), ("death", 1.0, 1.85)]:
            cid = f"psx_arch_{arch}_{kind}"
            audio, stems = render_layers(
                loader, rec[kind], rec[f"{kind}_dur"], space=rec["space"], wet=0.16, attack_ms=atk_ms, drive=drv
            )
            out_path = ENEMY_WAV_DIR / f"{cid}.wav"
            write_pcm16_wav(out_path, audio)
            built.append(
                {
                    "id": cid,
                    "name": f"PSX Archetype ({arch}): {kind.title()}",
                    "subgroup": "psx_archetypes",
                    "description": rec[f"{kind}_desc"],
                    "stems": stems,
                    "metrics": measure_cue(read_pcm16_wav(out_path)),
                }
            )

    total_cues, curated_count, total_oga = update_manifests_and_credits(built, args.sources, loader.used)

    peaks = [b["metrics"]["peak_dbfs"] for b in built]
    rmss = [b["metrics"]["rms_dbfs"] for b in built]
    dcs = [abs(b["metrics"]["dc_offset"]) for b in built]
    print(
        f"Built ALL {len(built)} enemy cues (24 study/horror + 68 per-PSX-enemy + 18 archetype) strictly from the 7 curated CC0 packs.\n"
        f"Curated CC0 stems used: {curated_count} | Total OGA CC0 stems in CREDITS.json (after orphan pruning): {total_oga}.\n"
        f"Peak range: [{min(peaks):.2f}, {max(peaks):.2f}] dBFS | RMS range: [{min(rmss):.2f}, {max(rmss):.2f}] dBFS | Max |DC|: {max(dcs):.6f}"
    )

    if not args.no_reels:
        r1 = render_psx_reel(enemies)
        r2 = render_enemy_combat_reel()
        print(f"Rendered {PSX_REEL_PATH}: {r1['duration_s']:.2f}s, peak {r1['peak_dbfs']:.2f} dBFS, RMS {r1['rms_dbfs']:.2f} dBFS")
        print(f"Rendered {ENEMY_COMBAT_REEL_PATH}: {r2['duration_s']:.2f}s, peak {r2['peak_dbfs']:.2f} dBFS, RMS {r2['rms_dbfs']:.2f} dBFS")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
