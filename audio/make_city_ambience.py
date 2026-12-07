"""Synthesize the gothic City Streets ambient soundscape from archived CC0 field recordings.

Outputs (48 kHz mono 16-bit PCM WAV):
  - audio/foley/bed_city_streets.wav : 8.0 s seamless nocturnal city street bed
    (low wind threading wet stone alleys, hollow masonry flue draft, distant
    cathedral-belfry bronze undertones, faint wrought-iron lamp/sign creak,
    subtle damp cobblestone gutter atmosphere).
  - audio/foley/arch_city_belfry.wav : ~3.9 s periodic distant architectural
    detail (muffled distant belfry resonance + wrought-iron lamp bracket creak
    in yard_ir / vault_ir), paired with bed_city_streets.wav in DungeonMixer.
"""
from __future__ import annotations

import math
import subprocess
import wave
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parent
FOLEY_SOURCES = ROOT / "foley" / "sources"
BELL_SOURCES = ROOT / "sources"
OUT_DIR = ROOT / "foley"
RATE = 48000


def load_mono(path: Path, speed: float = 1.0, start_s: float = 0.0) -> np.ndarray:
    """Decode an archived recording to 48 kHz mono float64 with optional varispeed."""
    filters = [f"atrim=start={start_s:.4f}", f"aresample={RATE}"]
    if abs(speed - 1.0) > 1e-4:
        filters.append(f"asetrate={round(RATE * speed)}")
        filters.append(f"aresample={RATE}")
    raw = subprocess.check_output([
        "ffmpeg", "-v", "error", "-i", str(path),
        "-af", ",".join(filters),
        "-ac", "1", "-ar", str(RATE), "-f", "f32le", "-",
    ])
    return np.frombuffer(raw, dtype="<f4").astype(np.float64)


def _fft_filter(x: np.ndarray, lo: float | None, hi: float | None, order: int = 3) -> np.ndarray:
    """Smooth zero-phase Butterworth-magnitude frequency-domain filter (pure NumPy)."""
    n = len(x)
    nfft = 1 << (n - 1).bit_length()
    spec = np.fft.rfft(x, n=nfft)
    freqs = np.fft.rfftfreq(nfft, 1.0 / RATE)
    gain = np.ones_like(freqs)
    if lo is not None and lo > 0.0:
        ratio = np.where(freqs > 1e-6, lo / np.maximum(freqs, 1e-6), 1e6)
        gain /= np.sqrt(1.0 + ratio ** (2 * order))
        gain[0] = 0.0
    if hi is not None and hi > 0.0:
        ratio = freqs / hi
        gain /= np.sqrt(1.0 + ratio ** (2 * order))
    return np.fft.irfft(spec * gain, n=nfft)[:n]


def bandpass(x: np.ndarray, lo: float, hi: float, order: int = 3) -> np.ndarray:
    return _fft_filter(x, lo, hi, order)


def lowpass(x: np.ndarray, hi: float, order: int = 3) -> np.ndarray:
    return _fft_filter(x, None, hi, order)


def highpass(x: np.ndarray, lo: float, order: int = 2) -> np.ndarray:
    return _fft_filter(x, lo, None, order)


def norm_rms(x: np.ndarray, eps: float = 1e-12) -> np.ndarray:
    x = x - np.mean(x)
    return x / max(eps, float(np.sqrt(np.mean(x * x))))


def convolve_ir(x: np.ndarray, ir: np.ndarray, wet: float = 0.65) -> np.ndarray:
    ir_n = ir / max(1e-9, float(np.sqrt(np.sum(ir * ir))))
    nfft = 1 << (len(x) + len(ir_n) - 2).bit_length()
    wet_sig = np.fft.irfft(np.fft.rfft(x, n=nfft) * np.fft.rfft(ir_n, n=nfft), n=nfft)[: len(x)]
    return (1.0 - wet) * x + wet * wet_sig


def make_seamless_loop(x: np.ndarray, target_frames: int, crossfade_s: float = 2.0) -> np.ndarray:
    """Fold a longer buffer into an exact-length equal-power seamless circular loop."""
    fade = round(crossfade_s * RATE)
    if len(x) < target_frames + fade:
        reps = math.ceil((target_frames + fade) / max(1, len(x))) + 1
        x = np.tile(x, reps)
    body = x[:target_frames].copy()
    tail = x[target_frames : target_frames + fade]
    t = np.linspace(0.0, math.pi * 0.5, fade, endpoint=False)
    fade_in = np.sin(t)
    fade_out = np.cos(t)
    body[:fade] = body[:fade] * fade_in + tail * fade_out
    # Remove any residual DC offset and gently polish the single wrap boundary.
    body -= np.mean(body)
    return body


def write_wav(path: Path, samples: np.ndarray, peak_dbfs: float) -> dict[str, float]:
    samples = samples - np.mean(samples)
    peak = float(np.max(np.abs(samples)))
    if peak < 1e-6:
        raise ValueError(f"Generated cue {path.name} is silent")
    target_peak = 10.0 ** (peak_dbfs / 20.0)
    scaled = samples * (target_peak / peak)
    pcm = np.clip(np.rint(scaled * 32767.0), -32768, 32767).astype("<i2")
    with wave.open(str(path), "wb") as out:
        out.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        out.writeframes(pcm.tobytes())
    xf = pcm.astype(np.float64) / 32768.0
    return {
        "duration_s": len(xf) / RATE,
        "peak_dbfs": 20.0 * math.log10(max(1e-12, float(np.max(np.abs(xf))))),
        "rms_dbfs": 20.0 * math.log10(max(1e-12, float(np.sqrt(np.mean(xf * xf))))),
        "dc_offset": float(np.mean(xf)),
        "loop_boundary_delta": float(abs(xf[-1] - xf[0])),
    }


def build_city_bed(yard_ir: np.ndarray, vault_ir: np.ndarray) -> np.ndarray:
    """8.0 s seamless gothic city streets ambient bed."""
    dur_s = 8.0
    target = round(dur_s * RATE)
    work = target + round(3.0 * RATE)  # extra tail for equal-power loop fold

    # 1. Low nocturnal wind threading through wet stone alleys.
    wind_raw = load_mono(FOLEY_SOURCES / "wind.flac", speed=0.84)
    wind = np.resize(wind_raw, work)
    wind_low = norm_rms(bandpass(wind, 38.0, 260.0, order=3))
    wind_alley = norm_rms(bandpass(wind, 170.0, 520.0, order=3))
    # Slow organic gust modulation (exact integer cycles over 8.0 s for seamlessness).
    t_work = np.arange(work, dtype=np.float64) / RATE
    gust = 0.78 + 0.22 * np.sin(2.0 * math.pi * t_work / dur_s + 0.4) * np.cos(
        2.0 * math.pi * t_work / dur_s - 0.8
    )
    wind_layer = convolve_ir((wind_low * 0.78 + wind_alley * 0.26) * gust, yard_ir, wet=0.58)

    # 2. Hollow masonry archway / stone-street air draft from flue recording.
    flue_raw = load_mono(FOLEY_SOURCES / "flue.flac", speed=0.72)
    flue = np.resize(flue_raw, work)
    flue_layer = norm_rms(bandpass(flue, 55.0, 340.0, order=3))
    flue_layer = convolve_ir(flue_layer, vault_ir, wet=0.62)

    # 3. Distant hollow cathedral-belfry bronze undertones (diffused, non-intrusive).
    bell_raw = load_mono(BELL_SOURCES / "church-bell-sardin.flac", speed=0.52, start_s=0.35)
    bell_buf = np.zeros(work, dtype=np.float64)
    # Place two softly enveloped, overlapping distant bronze swells.
    for onset_s, gain in ((0.6, 0.75), (4.7, 0.60)):
        idx = round(onset_s * RATE)
        seg = bell_raw[: min(len(bell_raw), work - idx)].copy()
        fade_in = min(len(seg) // 4, round(0.9 * RATE))
        fade_out = min(len(seg) // 3, round(1.4 * RATE))
        seg[:fade_in] *= np.linspace(0.0, 1.0, fade_in) ** 2
        seg[-fade_out:] *= np.linspace(1.0, 0.0, fade_out) ** 2
        bell_buf[idx : idx + len(seg)] += seg * gain
    bell_layer = norm_rms(bandpass(bell_buf, 68.0, 360.0, order=3))
    bell_layer = convolve_ir(bell_layer, vault_ir, wet=0.88)

    # 4. Subtle dark nocturnal harmonic air from deeply slowed bowed string.
    bow_raw = load_mono(FOLEY_SOURCES / "bowed_string.flac", speed=0.34)
    bow_buf = np.zeros(work, dtype=np.float64)
    for onset_s, gain in ((1.8, 0.65), (6.0, 0.55)):
        idx = round(onset_s * RATE)
        seg = bow_raw[: min(len(bow_raw), work - idx)].copy()
        win = np.hanning(len(seg))
        bow_buf[idx : idx + len(seg)] += seg * win * gain
    bow_layer = norm_rms(bandpass(bow_buf, 95.0, 420.0, order=3))
    bow_layer = convolve_ir(bow_layer, yard_ir, wet=0.82)

    # 5. Subtle creaking wrought-iron lamp / sign bracket resonance.
    iron_raw = load_mono(FOLEY_SOURCES / "gate_metal.flac", speed=0.44)
    iron_buf = np.zeros(work, dtype=np.float64)
    for onset_s, gain in ((2.9, 0.70), (6.6, 0.50)):
        idx = round(onset_s * RATE)
        seg = iron_raw[: min(len(iron_raw), work - idx)].copy()
        win = np.hanning(len(seg))
        iron_buf[idx : idx + len(seg)] += seg * win * gain
    iron_layer = norm_rms(bandpass(iron_buf, 190.0, 880.0, order=3))
    iron_layer = convolve_ir(iron_layer, yard_ir, wet=0.78)

    # 6. Faint damp stone street gutter / cobblestone atmosphere.
    drips_raw = load_mono(FOLEY_SOURCES / "drips.flac", speed=0.92)
    drips = np.resize(drips_raw, work)
    drips_layer = norm_rms(bandpass(drips, 240.0, 1550.0, order=3))
    drips_layer = convolve_ir(drips_layer, yard_ir, wet=0.74)

    mix = (
        0.48 * wind_layer
        + 0.30 * flue_layer
        + 0.14 * bell_layer
        + 0.08 * bow_layer
        + 0.06 * iron_layer
        + 0.07 * drips_layer
    )
    # Match the warm, dark-gothic spectral profile of bed_01..bed_06 (zero harsh highs).
    mix = highpass(mix, 36.0, order=2)
    mix = lowpass(mix, 1850.0, order=3)
    return make_seamless_loop(mix, target, crossfade_s=2.2)


def build_city_arch(yard_ir: np.ndarray, vault_ir: np.ndarray) -> np.ndarray:
    """~3.9 s periodic distant cathedral belfry + wrought-iron streetlamp creak."""
    dur_s = 3.9
    n = round(dur_s * RATE)
    mix = np.zeros(n, dtype=np.float64)

    # Distant muffled bronze belfry undertone (slowed & low-passed).
    bell_raw = load_mono(BELL_SOURCES / "church-bell-kgeshev.mp3", speed=0.68, start_s=0.089)
    seg_bell = bell_raw[: min(len(bell_raw), n - round(0.18 * RATE))].copy()
    seg_bell = bandpass(seg_bell, 78.0, 740.0, order=3)
    seg_bell = convolve_ir(seg_bell, vault_ir, wet=0.84)
    mix[round(0.18 * RATE) : round(0.18 * RATE) + len(seg_bell)] += norm_rms(seg_bell) * 0.62

    # Wrought-iron hanging streetlamp / sign bracket wind creak in wet courtyard.
    iron_raw = load_mono(FOLEY_SOURCES / "gate_metal.flac", speed=0.62)
    seg_iron = iron_raw[: min(len(iron_raw), n - round(0.85 * RATE))].copy()
    seg_iron = bandpass(seg_iron, 210.0, 1450.0, order=3)
    seg_iron = convolve_ir(seg_iron, yard_ir, wet=0.72)
    mix[round(0.85 * RATE) : round(0.85 * RATE) + len(seg_iron)] += norm_rms(seg_iron) * 0.42

    # Subtle trailing stone-gutter drip echo.
    drip_raw = load_mono(FOLEY_SOURCES / "drips.flac", speed=0.95, start_s=0.4)
    seg_drip = drip_raw[: min(len(drip_raw), round(1.2 * RATE))].copy()
    seg_drip *= np.hanning(len(seg_drip))
    seg_drip = bandpass(seg_drip, 320.0, 1800.0, order=3)
    seg_drip = convolve_ir(seg_drip, yard_ir, wet=0.75)
    mix[round(2.1 * RATE) : round(2.1 * RATE) + len(seg_drip)] += norm_rms(seg_drip) * 0.14

    # Smooth attack and release envelope so there are zero edge transients.
    att = round(0.12 * RATE)
    rel = round(0.55 * RATE)
    mix[:att] *= np.linspace(0.0, 1.0, att) ** 2
    mix[-rel:] *= np.linspace(1.0, 0.0, rel) ** 2
    mix = highpass(mix, 42.0, order=2)
    mix = lowpass(mix, 2400.0, order=3)
    return mix


def main() -> None:
    yard_ir = load_mono(FOLEY_SOURCES / "yard_ir.flac")
    vault_ir = load_mono(FOLEY_SOURCES / "vault_ir.flac")
    bed_stats = write_wav(OUT_DIR / "bed_city_streets.wav", build_city_bed(yard_ir, vault_ir), peak_dbfs=-13.8)
    arch_stats = write_wav(OUT_DIR / "arch_city_belfry.wav", build_city_arch(yard_ir, vault_ir), peak_dbfs=-3.2)
    print("bed_city_streets.wav:", bed_stats)
    print("arch_city_belfry.wav:", arch_stats)


if __name__ == "__main__":
    main()
