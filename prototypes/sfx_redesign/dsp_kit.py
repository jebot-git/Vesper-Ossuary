"""dsp_kit.py — Pure real-sample-only 48 kHz mono PCM16 SFX & Foley DSP kit.

STRICT RULE: Zero synthetic oscillator tones (no sine/saw/square/white-noise generators).
Every output signal is crafted exclusively by editing, varispeeding, filtering, layering,
tape-saturating, and convolving real-world CC0 / MIT recordings from `sources/stems/`
and `sources/irs/`.

Dependencies: numpy, PIL, stdlib (wave, subprocess, math, json), ffmpeg.
"""

from __future__ import annotations

import json
import math
import subprocess
import tempfile
import wave
from pathlib import Path
from typing import Any, Sequence

import numpy as np
from PIL import Image, ImageDraw, ImageFont

SR = 48000
KIT_DIR = Path(__file__).resolve().parent
SOURCES_DIR = KIT_DIR / "sources"
STEMS_DIR = SOURCES_DIR / "stems"
IRS_DIR = SOURCES_DIR / "irs"

_STEM_CACHE: dict[str, np.ndarray] = {}
_IR_CACHE: dict[str, np.ndarray] = {}


# ---------------------------------------------------------------------------
# Discovery & loading
# ---------------------------------------------------------------------------
def list_stems() -> list[str]:
    """Return sorted names of all available 48 kHz real-world recorded stems."""
    if not STEMS_DIR.exists():
        return []
    return sorted(p.stem for p in STEMS_DIR.glob("*.wav"))


def list_irs() -> list[str]:
    """Return sorted names of all available measured acoustic impulse responses."""
    if not IRS_DIR.exists():
        return []
    return sorted(p.stem for p in IRS_DIR.glob("*.wav"))


def read_wav(path: str | Path) -> tuple[np.ndarray, int]:
    """Read a mono PCM16 WAV file into float64 in [-1, 1]."""
    with wave.open(str(path), "rb") as w:
        sr = w.getframerate()
        nch = w.getnchannels()
        sw = w.getsampwidth()
        raw = w.readframes(w.getnframes())
    if sw != 2:
        raise ValueError(f"Expected 16-bit PCM WAV, got {sw * 8}-bit: {path}")
    arr = np.frombuffer(raw, dtype="<i2").astype(np.float64) / 32768.0
    if nch > 1:
        arr = arr.reshape(-1, nch).mean(axis=1)
    return arr, sr


def _varispeed(sig: np.ndarray, speed: float) -> np.ndarray:
    """High-quality tape-style varispeed resampling (speed > 1 pitches up & shortens)."""
    if abs(speed - 1.0) < 1e-6 or sig.size < 2:
        return sig.copy()
    speed = max(0.15, min(6.0, float(speed)))
    n_out = max(1, int(round(len(sig) / speed)))
    pos = np.linspace(0.0, len(sig) - 1.0, n_out, dtype=np.float64)
    idx = np.floor(pos).astype(np.int64)
    frac = pos - idx

    # Catmull-Rom cubic interpolation for smooth varispeed without aliasing harshness
    i0 = np.clip(idx - 1, 0, len(sig) - 1)
    i1 = np.clip(idx, 0, len(sig) - 1)
    i2 = np.clip(idx + 1, 0, len(sig) - 1)
    i3 = np.clip(idx + 2, 0, len(sig) - 1)

    y0, y1, y2, y3 = sig[i0], sig[i1], sig[i2], sig[i3]
    a0 = -0.5 * y0 + 1.5 * y1 - 1.5 * y2 + 0.5 * y3
    a1 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3
    a2 = -0.5 * y0 + 0.5 * y2
    a3 = y1
    out = ((a0 * frac + a1) * frac + a2) * frac + a3
    if speed > 1.25:
        # Gentle anti-alias lowpass when pitching up significantly
        out = lowpass(out, min(20000.0, 22000.0 / (speed ** 0.35)), order=2)
    return out


def load_stem(
    name: str,
    start_s: float = 0.0,
    dur_s: float | None = None,
    speed: float = 1.0,
    reverse: bool = False,
) -> np.ndarray:
    """Load a real recorded stem from sources/stems/<name>.wav with slice & varispeed."""
    key = Path(name).stem
    if key not in _STEM_CACHE:
        p = STEMS_DIR / f"{key}.wav"
        if not p.exists():
            raise FileNotFoundError(f"Real stem '{key}' not found in {STEMS_DIR}. Available: {len(list_stems())} stems")
        sig, sr = read_wav(p)
        if sr != SR:
            sig = _varispeed(sig, sr / float(SR))
        _STEM_CACHE[key] = sig

    src = _STEM_CACHE[key]
    i0 = max(0, min(len(src), int(round(start_s * SR))))
    if dur_s is not None:
        # Read enough source samples to yield dur_s after varispeed
        need = int(round(dur_s * SR * max(speed, 0.15))) + 16
        seg = src[i0 : min(len(src), i0 + need)].copy()
    else:
        seg = src[i0:].copy()

    if reverse:
        seg = seg[::-1].copy()
    seg = _varispeed(seg, speed)
    if dur_s is not None:
        n_target = max(1, int(round(dur_s * SR)))
        seg = seg[:n_target]
    return seg - np.mean(seg) if seg.size else seg


def load_ir(name: str = "vault_ir") -> np.ndarray:
    """Load a measured acoustic impulse response from sources/irs/<name>.wav."""
    key = Path(name).stem
    if key not in _IR_CACHE:
        p = IRS_DIR / f"{key}.wav"
        if not p.exists():
            raise FileNotFoundError(f"IR '{key}' not found in {IRS_DIR}. Available: {list_irs()}")
        ir, sr = read_wav(p)
        if sr != SR:
            ir = _varispeed(ir, sr / float(SR))
        # Energy-normalize IR so wet mix is predictable across rooms
        energy = math.sqrt(float(np.sum(ir * ir)) + 1e-12)
        _IR_CACHE[key] = ir / energy
    return _IR_CACHE[key]


# ---------------------------------------------------------------------------
# Editing, Filtering, Convolution & Tape Grit
# ---------------------------------------------------------------------------
def trim_preroll(sig: np.ndarray, thresh_db: float = -38.0, pad_ms: float = 2.0) -> np.ndarray:
    """Trim leading silence below thresh_db relative to peak, keeping pad_ms pre-attack."""
    if sig.size == 0:
        return sig
    peak = float(np.max(np.abs(sig)))
    if peak < 1e-9:
        return sig
    thresh = peak * (10.0 ** (thresh_db / 20.0))
    hits = np.flatnonzero(np.abs(sig) >= thresh)
    if hits.size == 0:
        return sig
    pad = int(round(pad_ms * 0.001 * SR))
    start = max(0, int(hits[0]) - pad)
    return sig[start:].copy()


def fade(sig: np.ndarray, in_ms: float = 4.0, out_ms: float = 15.0) -> np.ndarray:
    """Apply smooth raised-cosine fade-in and fade-out to eliminate clicks."""
    out = sig.astype(np.float64, copy=True)
    n = len(out)
    if n == 0:
        return out
    n_in = min(n, max(0, int(round(in_ms * 0.001 * SR))))
    n_out = min(n, max(0, int(round(out_ms * 0.001 * SR))))
    if n_in > 1:
        ramp = 0.5 - 0.5 * np.cos(np.linspace(0.0, math.pi, n_in))
        out[:n_in] *= ramp
    if n_out > 1:
        ramp = 0.5 + 0.5 * np.cos(np.linspace(0.0, math.pi, n_out))
        out[-n_out:] *= ramp
    return out


def _fft_filter(sig: np.ndarray, gain_fn) -> np.ndarray:
    if sig.size < 4:
        return sig.copy()
    n = len(sig)
    nfft = 1 << int(math.ceil(math.log2(n * 2)))
    spec = np.fft.rfft(sig, n=nfft)
    freqs = np.fft.rfftfreq(nfft, d=1.0 / SR)
    gains = gain_fn(freqs)
    y = np.fft.irfft(spec * gains, n=nfft)[:n]
    return y


def lowpass(sig: np.ndarray, hz: float, order: int = 2) -> np.ndarray:
    hz = max(20.0, min(SR * 0.49, float(hz)))
    return _fft_filter(sig, lambda f: 1.0 / np.sqrt(1.0 + (f / hz) ** (2 * order)))


def highpass(sig: np.ndarray, hz: float, order: int = 2) -> np.ndarray:
    hz = max(10.0, min(SR * 0.48, float(hz)))
    return _fft_filter(sig, lambda f: 1.0 / np.sqrt(1.0 + (hz / np.maximum(f, 1e-3)) ** (2 * order)))


def bandpass(sig: np.ndarray, lo_hz: float, hi_hz: float, order: int = 2) -> np.ndarray:
    return lowpass(highpass(sig, lo_hz, order=order), hi_hz, order=order)


def convolve_ir(
    sig: np.ndarray,
    ir_name: str = "vault_ir",
    wet: float = 0.25,
    predelay_ms: float = 0.0,
    tail_s: float | None = 0.65,
) -> np.ndarray:
    """Convolve signal with a real measured acoustic IR (cage_ir, vault_ir, yard_ir)."""
    if sig.size == 0 or wet <= 0.0:
        return sig.copy()
    ir = load_ir(ir_name)
    if tail_s is not None:
        ir = ir[: min(len(ir), int(round(tail_s * SR)))]
    n_conv = len(sig) + len(ir) - 1
    nfft = 1 << int(math.ceil(math.log2(max(2, n_conv))))
    wet_sig = np.fft.irfft(np.fft.rfft(sig, n=nfft) * np.fft.rfft(ir, n=nfft), n=nfft)[:n_conv]

    pd = max(0, int(round(predelay_ms * 0.001 * SR)))
    out_len = max(len(sig), len(wet_sig) + pd)
    out = np.zeros(out_len, dtype=np.float64)
    dry_gain = math.sqrt(max(0.0, 1.0 - wet))
    wet_gain = math.sqrt(max(0.0, min(1.0, wet)))
    out[: len(sig)] += sig * dry_gain
    out[pd : pd + len(wet_sig)] += wet_sig * wet_gain
    return out


def tape_saturate(sig: np.ndarray, drive: float = 1.2) -> np.ndarray:
    """Analog tape soft-clip saturation for gritty Saturn/PSX/Silent Hill warmth."""
    if sig.size == 0 or drive <= 1.0:
        return sig.copy()
    peak = float(np.max(np.abs(sig)))
    if peak < 1e-9:
        return sig.copy()
    norm = sig / peak
    sat = np.tanh(norm * drive) / math.tanh(drive)
    return sat * peak


def layer_stems(
    layers: Sequence[dict[str, Any]],
    total_dur_s: float | None = None,
) -> tuple[np.ndarray, list[str]]:
    """Composite multiple real-sample layers with offset, speed, filtering, IR, and gain.

    Each layer dict supports:
      stem (str, required), delay_s (0.0), gain_db (0.0), speed (1.0), start_s (0.0),
      dur_s (None), trim_db (None), hp_hz (None), lp_hz (None), bp_hz ((lo, hi) or None),
      fade_in_ms (3.0), fade_out_ms (15.0), reverse (False), ir (None), ir_wet (0.0),
      drive (1.0).

    Returns: (mixed_float64_array, sorted_unique_source_names)
    """
    rendered: list[tuple[int, np.ndarray]] = []
    sources: set[str] = set()
    max_end = 1

    for spec in layers:
        stem_name = spec["stem"]
        sources.add(Path(stem_name).stem)
        seg = load_stem(
            stem_name,
            start_s=float(spec.get("start_s", 0.0)),
            dur_s=spec.get("dur_s", None),
            speed=float(spec.get("speed", 1.0)),
            reverse=bool(spec.get("reverse", False)),
        )
        if spec.get("trim_db") is not None:
            seg = trim_preroll(seg, thresh_db=float(spec["trim_db"]))
        if spec.get("bp_hz") is not None:
            lo, hi = spec["bp_hz"]
            seg = bandpass(seg, lo, hi)
        else:
            if spec.get("hp_hz") is not None:
                seg = highpass(seg, float(spec["hp_hz"]))
            if spec.get("lp_hz") is not None:
                seg = lowpass(seg, float(spec["lp_hz"]))
        if float(spec.get("drive", 1.0)) > 1.0:
            seg = tape_saturate(seg, drive=float(spec["drive"]))
        if spec.get("ir") and float(spec.get("ir_wet", 0.0)) > 0.0:
            ir_name = str(spec["ir"])
            sources.add(ir_name)
            seg = convolve_ir(seg, ir_name=ir_name, wet=float(spec["ir_wet"]))

        seg = fade(seg, in_ms=float(spec.get("fade_in_ms", 3.0)), out_ms=float(spec.get("fade_out_ms", 15.0)))
        gain = 10.0 ** (float(spec.get("gain_db", 0.0)) / 20.0)
        seg = seg * gain

        offset = max(0, int(round(float(spec.get("delay_s", 0.0)) * SR)))
        max_end = max(max_end, offset + len(seg))
        rendered.append((offset, seg))

    out_len = int(round(total_dur_s * SR)) if total_dur_s is not None else max_end
    mix = np.zeros(max(1, out_len), dtype=np.float64)
    for offset, seg in rendered:
        end = min(len(mix), offset + len(seg))
        if end > offset:
            mix[offset:end] += seg[: end - offset]
    return mix, sorted(sources)


def make_seamless_loop(sig: np.ndarray, dur_s: float = 8.0, xfade_ms: float = 800.0) -> np.ndarray:
    """Create a click-free equal-power seamless loop of exact length dur_s."""
    target_n = max(SR // 4, int(round(dur_s * SR)))
    xf_n = min(target_n // 3, max(64, int(round(xfade_ms * 0.001 * SR))))

    # Tile source if shorter than target_n + xf_n
    need = target_n + xf_n
    if len(sig) < need:
        reps = int(math.ceil(need / float(max(1, len(sig))))) + 1
        # Mirror-tile alternating segments for organic ambience continuity
        chunks = [sig if (i % 2 == 0) else sig[::-1] for i in range(reps)]
        work = np.concatenate(chunks)[:need]
    else:
        work = sig[:need].copy()

    body = work[:target_n].copy()
    tail = work[target_n : target_n + xf_n]
    t = np.linspace(0.0, math.pi * 0.5, xf_n)
    w_in = np.sin(t)
    w_out = np.cos(t)
    body[:xf_n] = body[:xf_n] * w_in + tail * w_out
    return body - np.mean(body)


def normalize_peak(sig: np.ndarray, target_dbfs: float = -1.5) -> np.ndarray:
    """Remove DC offset and scale peak to target_dbfs."""
    if sig.size == 0:
        return sig.copy()
    out = sig - np.mean(sig)
    peak = float(np.max(np.abs(out)))
    if peak < 1e-9:
        return out
    target = 10.0 ** (target_dbfs / 20.0)
    return out * (target / peak)


def measure_levels(sig: np.ndarray) -> tuple[float, float]:
    if sig.size == 0:
        return -120.0, -120.0
    peak = float(np.max(np.abs(sig)))
    rms = float(np.sqrt(np.mean(sig * sig)))
    peak_db = 20.0 * math.log10(max(peak, 1e-9))
    rms_db = 20.0 * math.log10(max(rms, 1e-9))
    return round(peak_db, 2), round(rms_db, 2)


# ---------------------------------------------------------------------------
# Export & Visual Inspection
# ---------------------------------------------------------------------------
def export_wav48(
    sig: np.ndarray,
    path: str | Path,
    sources_used: Sequence[str] | None = None,
    target_dbfs: float = -1.5,
) -> dict[str, Any]:
    """Normalize, remove DC offset, verify zero clipping, and write 48 kHz mono PCM16 WAV."""
    out_path = Path(path)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    clean = normalize_peak(sig, target_dbfs=target_dbfs)
    peak_db, rms_db = measure_levels(clean)
    assert peak_db <= -0.05, f"Clipping detected ({peak_db} dBFS) in {out_path}"

    pcm = np.clip(np.round(clean * 32767.0), -32768, 32767).astype("<i2")
    with wave.open(str(out_path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(pcm.tobytes())

    return {
        "path": str(out_path),
        "duration_s": round(len(pcm) / float(SR), 3),
        "sample_rate": SR,
        "channels": 1,
        "peak_dbfs": peak_db,
        "rms_dbfs": rms_db,
        "sources": sorted(set(sources_used or [])),
    }


def export_reel_flac(
    clips_with_gaps: Sequence[tuple[np.ndarray | str | Path, float]],
    path: str | Path,
) -> Path:
    """Concatenate clips (float array or WAV path) with silence gaps and encode 48 kHz mono FLAC."""
    out_path = Path(path)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    parts: list[np.ndarray] = []
    for item, gap_s in clips_with_gaps:
        if isinstance(item, (str, Path)):
            arr, sr = read_wav(item)
            if sr != SR:
                arr = _varispeed(arr, sr / float(SR))
        else:
            arr = np.asarray(item, dtype=np.float64)
        parts.append(arr)
        if gap_s > 0.0:
            parts.append(np.zeros(int(round(gap_s * SR)), dtype=np.float64))

    reel = np.concatenate(parts) if parts else np.zeros(SR // 10, dtype=np.float64)
    reel = normalize_peak(reel, target_dbfs=-1.0)
    with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as tf:
        tmp_wav = Path(tf.name)
    try:
        export_wav48(reel, tmp_wav, target_dbfs=-1.0)
        subprocess.run(
            ["ffmpeg", "-y", "-hide_banner", "-loglevel", "error", "-i", str(tmp_wav), "-ac", "1", "-ar", str(SR), str(out_path)],
            check=True,
        )
    finally:
        if tmp_wav.exists():
            tmp_wav.unlink()
    return out_path


def _load_font(size: int = 12):
    for p in (
        "/usr/share/fonts/adwaita-mono-fonts/AdwaitaMono-Regular.ttf",
        "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf",
        "/usr/share/fonts/google-droid-sans-fonts/DroidSans.ttf",
    ):
        if Path(p).exists():
            try:
                return ImageFont.truetype(p, size)
            except Exception:
                pass
    return ImageFont.load_default_imagefont()


def render_waveform_sheet(
    wav_entries: Sequence[tuple[str, str | Path]],
    out_png: str | Path,
    title: str = "REAL-SAMPLE SFX WAVEFORM & SPECTROGRAM SHEET",
    cols: int = 3,
    cell_size: tuple[int, int] = (420, 150),
) -> Path:
    """Render dark-theme waveform + STFT spectrogram grid PNG for visual SFX QA."""
    assert wav_entries, "render_waveform_sheet requires at least one entry"
    cw, ch = cell_size
    rows = int(math.ceil(len(wav_entries) / float(cols)))
    pad, header_h, label_h = 10, 44, 24
    total_w = pad + cols * (cw + pad)
    total_h = header_h + rows * (ch + label_h + pad) + pad

    font_title = _load_font(15)
    font_label = _load_font(11)

    canvas = Image.new("RGB", (total_w, total_h), (11, 13, 15))
    draw = ImageDraw.Draw(canvas)
    draw.text((pad + 4, 12), title.upper(), fill=(218, 198, 162), font=font_title)

    spec_h = int(ch * 0.54)
    wave_h = ch - spec_h

    for idx, (label, wav_path) in enumerate(wav_entries):
        sig, sr = read_wav(wav_path)
        dur = len(sig) / float(sr)
        pk, rms = measure_levels(sig)

        r, c = divmod(idx, cols)
        x0 = pad + c * (cw + pad)
        y0 = header_h + r * (ch + label_h + pad)

        # 1. Top: Waveform envelope
        draw.rectangle([x0, y0, x0 + cw - 1, y0 + wave_h - 1], fill=(16, 20, 22))
        mid_y = y0 + wave_h // 2
        draw.line([(x0, mid_y), (x0 + cw - 1, mid_y)], fill=(42, 54, 52))
        if sig.size > 0:
            bins = np.array_split(sig, cw)
            for px, chunk in enumerate(bins):
                if chunk.size == 0:
                    continue
                lo = float(np.min(chunk))
                hi = float(np.max(chunk))
                ya = int(mid_y - hi * (wave_h * 0.44))
                yb = int(mid_y - lo * (wave_h * 0.44))
                draw.line([(x0 + px, ya), (x0 + px, yb)], fill=(212, 162, 92))

        # 2. Bottom: STFT Spectrogram (512-pt Hann window)
        nfft = 512
        win = np.hanning(nfft)
        spec_img = np.zeros((spec_h, cw, 3), dtype=np.uint8)
        if sig.size >= 32:
            padded = np.pad(sig, (0, max(0, nfft - len(sig))))
            starts = np.linspace(0, max(0, len(padded) - nfft), cw, dtype=np.int64)
            frames = np.stack([padded[s : s + nfft] * win for s in starts], axis=0)
            mag = np.abs(np.fft.rfft(frames, axis=1))
            db = 20.0 * np.log10(mag + 1e-6)
            norm = np.clip((db + 72.0) / 68.0, 0.0, 1.0)  # shape: (cw, 257)
            # Log-ish frequency mapping to spec_h rows (low freq at bottom)
            f_idx = np.clip(np.geomspace(1, norm.shape[1] - 1, spec_h).astype(np.int64), 0, norm.shape[1] - 1)[::-1]
            grid = norm[:, f_idx].T  # (spec_h, cw)
            # Gothic ember-teal colormap
            spec_img[..., 0] = np.clip(grid * 240.0 + (grid ** 2) * 40.0, 0, 255).astype(np.uint8)
            spec_img[..., 1] = np.clip((grid ** 1.3) * 175.0 + 18.0 * (grid > 0.05), 0, 255).astype(np.uint8)
            spec_img[..., 2] = np.clip(55.0 * grid * (1.0 - grid) * 4.0 + 20.0, 0, 255).astype(np.uint8)

        canvas.paste(Image.fromarray(spec_img, mode="RGB"), (x0, y0 + wave_h))
        draw.rectangle([x0, y0, x0 + cw - 1, y0 + ch - 1], outline=(52, 64, 62), width=1)
        draw.text((x0 + 4, y0 + ch + 4), f"{label}  ({dur:.2f}s | pk {pk:.1f} dB | rms {rms:.1f} dB)", fill=(192, 184, 162), font=font_label)

    out = Path(out_png)
    out.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(out, format="PNG")
    return out
