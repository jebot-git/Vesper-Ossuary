#!/usr/bin/env python3
"""Mapperatorinator-inspired audio-conditioned beatmap generator for Vesper Ossuary.

Deterministically analyzes each WAV recording in audio/rhythm/ using pure Python + NumPy
multi-band STFT onset/energy extraction, then runs an autoregressive, phrase-structured
pattern grammar to generate consistent, musical 4-action combat charts (block, dodge,
slash, shot, plus rest) for all 5 weapon kits (blade, gun, mixed, polearm, rifle).
"""
import argparse
import hashlib
import json
import math
import wave
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
PLAYLIST_PATH = ROOT / "audio" / "rhythm" / "playlist.json"
BEATMAPS_DIR = ROOT / "audio" / "rhythm" / "beatmaps"

# STFT parameters (32 kHz native WAV -> 64 ms window, 10 ms hop, 15.625 Hz bin width)
WINDOW = 2048
HOP = 320
BANDS = {
    "sub_bass": (30.0, 140.0),     # Kick drum / heavy impact
    "mid_perc": (140.0, 2000.0),   # Snare / melee rhythm pulse
    "high_lead": (2000.0, 8000.0), # Hi-hat / vocal / melodic lead
}

DEFENSIVE = {"block", "dodge"}
OFFENSIVE = {"slash", "shot"}
DODGE_DIRS = ("left", "right", "duck", "jump")
KITS = ("blade", "gun", "mixed", "polearm", "rifle")

KIT_ACTIONS = {
    "blade": ("block", "dodge", "slash"),
    "gun": ("dodge", "shot"),
    "mixed": ("block", "dodge", "slash", "shot"),
    "polearm": ("block", "dodge", "slash", "shot"),
    "rifle": ("block", "dodge", "slash", "shot"),
}


def load_wav_mono(path: Path) -> tuple[np.ndarray, int]:
    """Load a PCM WAV file as mono float32 in [-1, 1] using pure stdlib + NumPy."""
    with wave.open(str(path), "rb") as wf:
        channels = wf.getnchannels()
        sampwidth = wf.getsampwidth()
        rate = wf.getframerate()
        nframes = wf.getnframes()
        raw = wf.readframes(nframes)
    if sampwidth == 2:
        data = np.frombuffer(raw, dtype="<i2").astype(np.float32) / 32768.0
    elif sampwidth == 1:
        data = (np.frombuffer(raw, dtype=np.uint8).astype(np.float32) - 128.0) / 128.0
    elif sampwidth == 4:
        data = np.frombuffer(raw, dtype="<i4").astype(np.float32) / 2147483648.0
    else:
        raise ValueError(f"Unsupported WAV sample width {sampwidth} in {path}")
    if channels > 1:
        data = data.reshape(-1, channels).mean(axis=1)
    if len(data) < WINDOW or not np.isfinite(data).all():
        raise ValueError(f"Invalid audio recording: {path}")
    return data, rate


def robust_unit(values: np.ndarray, lo_pct: float = 10.0, hi_pct: float = 95.0) -> np.ndarray:
    """Normalize values to [0, 1] using robust percentiles, preserving near-zero silence."""
    arr = np.asarray(values, dtype=np.float64)
    if len(arr) == 0:
        return arr
    lo, hi = np.percentile(arr, [lo_pct, hi_pct])
    if hi - lo < 1e-12:
        return np.zeros_like(arr) if hi < 1e-9 else np.full_like(arr, 0.5)
    norm = np.clip((arr - lo) / (hi - lo), 0.0, 1.0)
    # Keep true silence (very low absolute energy compared to 95th percentile) at 0.0
    if hi > 1e-9:
        norm = np.where(arr < hi * 0.03, 0.0, norm)
    return norm


def extract_beat_features(wav_path: Path, beats: list[float]) -> dict[str, np.ndarray]:
    """Compute beat-synchronized multi-band STFT onset flux, RMS energy, and section energy."""
    samples, rate = load_wav_mono(wav_path)
    frames = np.lib.stride_tricks.sliding_window_view(samples, WINDOW)[::HOP]
    freqs = np.fft.rfftfreq(WINDOW, 1.0 / rate)
    hann = np.hanning(WINDOW).astype(np.float32)

    band_masks = {
        name: (freqs >= low) & (freqs < high)
        for name, (low, high) in BANDS.items()
    }

    band_chunks = {name: [] for name in BANDS}
    prev_spec = None
    batch = 2048
    for begin in range(0, len(frames), batch):
        spec = np.log1p(np.abs(np.fft.rfft(frames[begin : begin + batch] * hann, axis=1)))
        if prev_spec is not None:
            spec = np.vstack((prev_spec, spec))
        delta = np.maximum(np.diff(spec, axis=0), 0.0)
        for name, mask in band_masks.items():
            band_chunks[name].append(delta[:, mask].mean(axis=1))
        prev_spec = spec[-1:]

    band_flux = {}
    for name in BANDS:
        raw_flux = np.concatenate(band_chunks[name])
        p90 = max(float(np.percentile(raw_flux, 90)), 1e-9)
        band_flux[name] = np.clip(raw_flux / p90, 0.0, 4.0)

    n_flux = len(band_flux["sub_bass"])
    # Frame k of diff compares STFT frames k and k+1 -> timestamp at frame k+1's center.
    flux_time = (np.arange(n_flux) * HOP + HOP + WINDOW / 2.0) / rate

    n_beats = len(beats)
    rms = np.zeros(n_beats, dtype=np.float64)
    sub_bass = np.zeros(n_beats, dtype=np.float64)
    mid_perc = np.zeros(n_beats, dtype=np.float64)
    high_lead = np.zeros(n_beats, dtype=np.float64)

    for i, beat in enumerate(beats):
        before = (beat - beats[i - 1]) if i > 0 else (beats[1] - beat if n_beats > 1 else 0.5)
        after = (beats[i + 1] - beat) if i + 1 < n_beats else before
        lo = max(0, int((beat - before * 0.25) * rate))
        hi = min(len(samples), int((beat + after * 0.75) * rate))
        seg = samples[lo:hi]
        rms[i] = float(np.sqrt(np.mean(seg * seg))) if len(seg) > 0 else 0.0

        left = int(np.searchsorted(flux_time, beat - 0.045))
        right = int(np.searchsorted(flux_time, beat + 0.045, side="right"))
        if right > left:
            sub_bass[i] = float(np.max(band_flux["sub_bass"][left:right]))
            mid_perc[i] = float(np.max(band_flux["mid_perc"][left:right]))
            high_lead[i] = float(np.max(band_flux["high_lead"][left:right]))

    rms_norm = robust_unit(rms, 10.0, 95.0)
    sub_norm = robust_unit(sub_bass, 10.0, 95.0)
    mid_norm = robust_unit(mid_perc, 10.0, 95.0)
    high_norm = robust_unit(high_lead, 10.0, 95.0)
    accent = np.clip(0.40 * sub_norm + 0.35 * mid_norm + 0.25 * high_norm, 0.0, 1.0)

    # 8-beat moving average for musical section energy (quiet intro / verse / kiai)
    section_energy = np.zeros(n_beats, dtype=np.float64)
    for i in range(n_beats):
        w_lo = max(0, i - 3)
        w_hi = min(n_beats, i + 5)
        section_energy[i] = float(np.mean(rms_norm[w_lo:w_hi]))

    return {
        "rms_energy": rms_norm,
        "section_energy": section_energy,
        "sub_bass_flux": sub_norm,
        "mid_perc_flux": mid_norm,
        "high_lead_flux": high_norm,
        "accent": accent,
    }


def compute_phrases(beats: list[float], duration: float, sections: list[dict] | None,
                    existing_perf: list[dict] | None) -> tuple[list[int], list[bool], list[int]]:
    """Return (phrase_ids, phrase_starts, phrase_positions) aligned with beats."""
    n = len(beats)
    if existing_perf and len(existing_perf) == n:
        phrases = [int(p.get("phrase", i // 8)) for i, p in enumerate(existing_perf)]
        starts = [bool(p.get("phrase_start", i % 8 == 0)) for i, p in enumerate(existing_perf)]
    else:
        start_set = {0}
        for sec in sections or []:
            at = sec.get("start_s")
            if isinstance(at, (int, float)) and 0 < at < duration:
                idx = int(np.argmin(np.abs(np.asarray(beats) - at)))
                if idx >= 4 and n - idx >= 4:
                    start_set.add(idx)
        merged = []
        for idx in sorted(start_set):
            if not merged or idx - merged[-1] >= 4:
                merged.append(idx)
        expanded = set()
        for i, st in enumerate(merged):
            stop = merged[i + 1] if i + 1 < len(merged) else n
            expanded.update(range(st, stop, 8))
        phrases, starts = [], []
        phrase_idx = -1
        for i in range(n):
            beg = i in expanded
            if beg:
                phrase_idx += 1
            phrases.append(phrase_idx)
            starts.append(beg)

    phrase_pos = []
    pos = 0
    for i in range(n):
        if starts[i]:
            pos = 0
        else:
            pos += 1
        phrase_pos.append(pos)
    return phrases, starts, phrase_pos


def det_jitter(seed: int, track_hash: int, kit_idx: int, beat: int, salt: int) -> float:
    """Small deterministic tie-breaker in [-0.03, +0.03] to keep identical features musical."""
    h = (seed * 2654435761 ^ track_hash ^ (kit_idx * 374761393) ^ (beat * 668265263) ^ (salt * 1274126177)) & 0xFFFFFFFF
    h ^= (h >> 15)
    h = (h * 2246822519) & 0xFFFFFFFF
    h ^= (h >> 13)
    return ((h / 0xFFFFFFFF) - 0.5) * 0.06


def generate_kit_sequence(
    kit: str,
    features: dict[str, np.ndarray],
    phrase_pos: list[int],
    phrases: list[int],
    seed: int,
    track_hash: int,
) -> list[dict]:
    """Autoregressive Mapperatorinator-inspired beatmap sequence generator for one weapon kit."""
    n = len(phrase_pos)
    kit_idx = KITS.index(kit)
    allowed = KIT_ACTIONS[kit]
    is_heavy = kit in ("polearm", "rifle")

    rms = features["rms_energy"]
    sec_e = features["section_energy"]
    kick = features["sub_bass_flux"]
    snare = features["mid_perc_flux"]
    lead = features["high_lead_flux"]
    acc = features["accent"]

    # Autoregressive state
    prev1 = "rest"
    prev2 = "rest"
    consec_def = 0
    last_side = 0 if (seed + kit_idx) % 2 == 0 else 1  # 0=left, 1=right
    last_dodge_dir = -1
    last_slash_dir = ""
    last_flank_measure = -99
    last_flank_side = 0

    out: list[dict] = []

    for i in range(n):
        # Odd beats are recovery/telegraph beats matching native/rhythm_game.hpp cadence
        if i % 2 == 1:
            out.append({"action": "rest"})
            continue

        e = float(rms[i])
        se = float(sec_e[i])
        k = float(kick[i])
        s = float(snare[i])
        l = float(lead[i])
        a = float(acc[i])
        ppos = phrase_pos[i] % 8
        in_quiet = se < 0.28
        in_kiai = se >= 0.65

        # Determine if this beat should be a musical rest
        should_rest = False
        if in_quiet:
            # Quiet atmospheric intros / breakdowns: sparse, breathing cues, zero spam!
            if e < 0.14 and a < 0.30 and prev1 not in DEFENSIVE:
                should_rest = True
            elif prev1 in DEFENSIVE:
                # Always resolve an active defensive cue cleanly (unless total silence)
                should_rest = (e < 0.04 and a < 0.10)
            else:
                # In quiet sections, play on phrase starts with presence or clear musical accents
                if ppos == 0 and (e >= 0.16 or a >= 0.32):
                    should_rest = False
                elif ppos in (2, 4) and (a >= 0.48 or e >= 0.26):
                    should_rest = False
                else:
                    should_rest = True
        elif not in_kiai:
            # Mid-energy verse (0.28 - 0.65): steady 2-beat / 4-beat call-and-response
            # Clean phrase-boundary breathing rest on beat 6 when not resolving a defense
            if ppos == 6 and prev1 not in DEFENSIVE and a < 0.52 and e < 0.62:
                should_rest = True
            elif is_heavy and ppos in (2, 6) and prev1 in OFFENSIVE and a < 0.45:
                # Heavy 2H weapons get extra recovery space after strikes on softer beats
                should_rest = True
            elif e < 0.10 and a < 0.22 and prev1 not in DEFENSIVE:
                should_rest = True
        else:
            # High-energy kiai / chorus (>= 0.65): dense, punchy 4-beat and 8-beat combat phrases
            if is_heavy and ppos == 6 and prev1 in OFFENSIVE and a < 0.38:
                should_rest = True
            elif ppos == 6 and prev1 not in DEFENSIVE and a < 0.25 and e < 0.45:
                should_rest = True

        if should_rest:
            out.append({"action": "rest"})
            continue

        # Score each allowed action autoregressively conditioned on audio + history
        scores: dict[str, float] = {}
        for act in allowed:
            # Hard invariant: NEVER more than 2 consecutive defensive cues
            if act in DEFENSIVE and consec_def >= 2:
                continue

            sc = 0.0
            # 1. Balanced multi-band audio conditioning (~1.35 total band weight per action)
            if act == "block":
                sc += 0.85 * k + 0.35 * s + 0.15 * (1.0 - l)
                if kit in ("blade", "polearm"):
                    sc += 0.22
                elif kit == "mixed":
                    sc += 0.08
                elif kit == "rifle":
                    sc -= 0.18
            elif act == "dodge":
                sc += 0.55 * k + 0.20 * s + 0.60 * l
                if kit == "gun":
                    sc += 0.15
                elif kit == "rifle":
                    sc += 0.12
            elif act == "slash":
                sc += 0.45 * k + 0.75 * s + 0.15 * l
                if kit in ("blade", "polearm"):
                    sc += 0.24
                elif kit == "mixed":
                    sc += 0.08
                elif kit == "rifle":
                    sc -= 0.25
            elif act == "shot":
                sc += 0.15 * k + 0.45 * s + 0.75 * l
                if kit in ("gun", "rifle"):
                    sc += 0.25
                elif kit == "polearm":
                    sc -= 0.38

            # 2. Autoregressive sequence coherence (call-and-response grammar)
            if prev1 in DEFENSIVE:
                if act in OFFENSIVE:
                    # Strong call-and-response resolution: Block -> Slash, Dodge -> Shot/Slash
                    sc += 1.25
                    if prev1 == "block" and act == "slash":
                        sc += 0.55
                    elif prev1 == "dodge" and act == "shot":
                        sc += 0.40
                    elif prev1 == "dodge" and act == "slash":
                        sc += 0.25
                else:
                    # Discourage 2 consecutive defenses unless kick is overwhelmingly dominant
                    sc -= 1.05
                    if k > 0.78 and k > s + 0.20 and in_kiai and ppos in (0, 4):
                        sc += 0.45
            elif prev1 in OFFENSIVE:
                if prev2 in OFFENSIVE:
                    # After 2 offensive beats (e.g. Dodge -> Shot -> Shot), return to defense
                    if act in DEFENSIVE:
                        sc += 0.90
                    else:
                        sc -= 0.80
                else:
                    if act in DEFENSIVE:
                        # Set up next call-and-response pair on downbeats/mid-phrase
                        if ppos in (0, 4):
                            sc += 0.78
                        elif ppos == 2:
                            sc += 0.35
                        else:
                            # Avoid ending an 8-beat phrase on an unresolved defense unless kiai carries over
                            sc -= 0.30 if not in_kiai else 0.10
                    else:
                        # Double-offense combo (e.g., Dodge -> Shot -> Shot, or Block -> Slash -> Shot)
                        sc += 0.35 if in_kiai else 0.15
                        if act == "shot" and prev1 == "slash":
                            sc += 0.22
                        elif act == "shot" and prev1 == "shot" and kit in ("gun", "rifle"):
                            sc += 0.22
            else:
                # Coming out of a rest (e.g., phrase start): favor crisp defensive setup or accented strike
                if ppos == 0 and act in DEFENSIVE:
                    sc += 0.50
                elif ppos == 0 and act in OFFENSIVE and a >= 0.65:
                    sc += 0.35

            # 3. Phrase-position grammar & motif contrast
            if ppos == 0 and act in DEFENSIVE:
                sc += 0.25
            elif ppos == 6 and act in OFFENSIVE:
                sc += 0.30
            elif ppos == 4 and prev1 in OFFENSIVE and act in DEFENSIVE:
                # Contrast the two halves of an 8-beat phrase (Block.. -> Dodge.. or vice versa)
                if prev2 == "block" and act == "dodge":
                    sc += 0.32
                elif prev2 == "dodge" and act == "block":
                    sc += 0.32

            # Deterministic micro tie-breaker
            sc += det_jitter(seed, track_hash, kit_idx, i, len(act))
            scores[act] = sc

        chosen = max(scores, key=scores.__getitem__)

        # Build note payload with smooth alternating directional flow
        entry: dict = {"action": chosen}

        if chosen == "block":
            # Alternate guard side cleanly
            side = 1 - last_side if a < 0.90 else last_side
            entry["direction"] = "up_left" if side == 0 else "up_right"
            last_side = side

        elif chosen == "dodge":
            # Choose dodge direction from audio band while preventing awkward repeats
            if k >= max(s, l) + 0.15 and k >= 0.55:
                preferred = 3 if (i // 4) % 2 == 0 else 2  # jump or duck on heavy low impact
            elif l >= max(k, s) + 0.15 and l >= 0.55:
                preferred = 2  # duck under high/lead sweep
            else:
                preferred = 1 - last_side  # left=0, right=1
            if preferred == last_dodge_dir and a < 0.85:
                preferred = (preferred + 1) % 4
            entry["direction"] = DODGE_DIRS[preferred]
            last_dodge_dir = preferred
            if preferred in (0, 1):
                last_side = preferred

        elif chosen == "slash":
            # If resolving a block, return across the body for a natural wrist path
            if prev1 == "block":
                side = 1 - last_side
            else:
                side = 1 - last_side if a < 0.85 else last_side
            if in_kiai and a >= 0.70:
                direction = "down_left" if side == 0 else "down_right"
            else:
                direction = "left" if side == 0 else "right"
            if prev1 == "slash" and direction == last_slash_dir and a < 0.85:
                side = 1 - side
                direction = "left" if side == 0 else "right"
            entry["direction"] = direction
            entry["target"] = "left_limb" if side == 0 else "right_limb"
            if s >= 0.72 and a >= 0.75:
                entry["target"] = "torso"
            last_side = side
            last_slash_dir = direction

        elif chosen == "shot":
            if l >= 0.60 or (in_kiai and a >= 0.72):
                entry["target"] = "head"
            elif s >= 0.50:
                entry["target"] = "torso"
            else:
                side = 1 - last_side
                entry["target"] = "left_limb" if side == 0 else "right_limb"
                last_side = side

        # Flank takeover cue: only on offensive beats during kiai / strong high-lead accents,
        # at most once per 4-beat measure, never on rest or defensive beats.
        measure = i // 4
        if (
            chosen in OFFENSIVE
            and prev1 not in DEFENSIVE
            and measure > last_flank_measure
            and ((in_kiai and (l >= 0.42 or a >= 0.55)) or (se >= 0.45 and e + 0.55 * a >= 0.82 and l >= 0.48))
        ):
            flank_side = 1 - last_flank_side
            entry["flank"] = "right" if flank_side else "left"
            last_flank_measure = measure
            last_flank_side = flank_side

        # Update autoregressive state
        if chosen in DEFENSIVE:
            consec_def += 1
        else:
            consec_def = 0
        prev2 = prev1
        prev1 = chosen

        out.append(entry)

    return out


def compute_track_metrics(notes: list[dict], features: dict[str, np.ndarray]) -> dict:
    """Compute quality metrics and verify hard invariants across all 5 kits."""
    sec_e = features["section_energy"]
    n = len(notes)
    quiet_indices = [i for i in range(n) if sec_e[i] < 0.28]
    kiai_even_indices = [i for i in range(n) if sec_e[i] >= 0.65 and i % 2 == 0]

    max_consec_def = 0
    total_def = 0
    total_resolved_pairs = 0
    quiet_rests = 0
    quiet_total = 0
    kiai_active = 0
    kiai_total = 0
    flank_count = 0
    valid_actions = {"rest", "block", "dodge", "slash", "shot"}

    for kit in KITS:
        consec = 0
        prev_active = "rest"
        for i, row in enumerate(notes):
            act = row[kit]["action"]
            if act not in valid_actions:
                raise AssertionError(f"Invalid action {act!r} in kit {kit} beat {i}")
            if kit == "gun" and act not in ("rest", "dodge", "shot"):
                raise AssertionError(f"Gun kit emitted invalid action {act!r} at beat {i}")
            if "flank" in row[kit]:
                if act not in OFFENSIVE:
                    raise AssertionError(f"Flank on non-offensive action {act!r} at beat {i}")
                flank_count += 1
            if i in quiet_indices:
                quiet_total += 1
                if act == "rest":
                    quiet_rests += 1
            if sec_e[i] >= 0.65 and i % 2 == 0:
                kiai_total += 1
                if act != "rest":
                    kiai_active += 1
            if act == "rest":
                continue
            if act in DEFENSIVE:
                consec += 1
                total_def += 1
                if consec > max_consec_def:
                    max_consec_def = consec
            else:
                if prev_active in DEFENSIVE:
                    total_resolved_pairs += 1
                consec = 0
            prev_active = act

    if max_consec_def > 2:
        raise AssertionError(f"Hard invariant violated: max consecutive defensive = {max_consec_def} > 2")

    return {
        "beats": n,
        "quiet_beats": len(quiet_indices),
        "quiet_rest_ratio": (quiet_rests / quiet_total) if quiet_total else 1.0,
        "kiai_even_beats": len(kiai_even_indices),
        "kiai_density": (kiai_active / kiai_total) if kiai_total else 0.0,
        "call_response_rate": (total_resolved_pairs / total_def) if total_def else 1.0,
        "max_consec_def": max_consec_def,
        "flank_cues": flank_count,
    }


def generate_track_chart(
    track_id: str,
    title: str,
    audio_rel: str,
    beats: list[float],
    duration: float,
    sections: list[dict] | None,
    existing_perf: list[dict] | None,
    seed: int,
) -> tuple[dict, dict]:
    wav_path = ROOT / audio_rel
    if not wav_path.exists():
        raise FileNotFoundError(f"Missing WAV recording: {wav_path}")

    features = extract_beat_features(wav_path, beats)
    phrases, starts, phrase_pos = compute_phrases(beats, duration, sections, existing_perf)
    track_hash = int(hashlib.sha256(track_id.encode("utf-8")).hexdigest()[:8], 16)

    kit_notes = {
        kit: generate_kit_sequence(kit, features, phrase_pos, phrases, seed, track_hash)
        for kit in KITS
    }

    notes = []
    for i, t in enumerate(beats):
        row = {
            "accent": round(float(features["accent"][i]), 4),
            "beat": i,
            "blade": kit_notes["blade"][i],
            "energy": round(float(features["rms_energy"][i]), 4),
            "gun": kit_notes["gun"][i],
            "mixed": kit_notes["mixed"][i],
            "phrase": phrases[i],
            "phrase_start": starts[i],
            "polearm": kit_notes["polearm"][i],
            "rifle": kit_notes["rifle"][i],
            "section_energy": round(float(features["section_energy"][i]), 4),
            "time_s": round(float(t), 5),
        }
        notes.append(row)

    chart = {
        "audio": audio_rel,
        "generator": "mapperator_v1",
        "notes": notes,
        "seed": seed,
        "title": title,
    }
    metrics = compute_track_metrics(notes, features)
    return chart, metrics


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--playlist", type=Path, default=PLAYLIST_PATH)
    parser.add_argument("--output-dir", type=Path, default=BEATMAPS_DIR)
    parser.add_argument("--seed", type=int, default=137)
    args = parser.parse_args()

    manifest = json.loads(args.playlist.read_text())
    args.output_dir.mkdir(parents=True, exist_ok=True)

    processed_ids: set[str] = set()
    all_metrics: list[tuple[str, dict]] = []

    print(
        f"{'Track':<30} {'Beats':>5} {'QuietRest':>9} {'KiaiDens':>9} "
        f"{'CallResp':>9} {'MaxDef':>6} {'Flanks':>6}"
    )
    print("-" * 82)

    for track in manifest["tracks"]:
        tid = track["id"]
        processed_ids.add(tid)
        chart, metrics = generate_track_chart(
            track_id=tid,
            title=track["title"],
            audio_rel=track["audio"],
            beats=track["beats"],
            duration=float(track["duration"]),
            sections=track.get("sections"),
            existing_perf=track.get("performance"),
            seed=args.seed,
        )
        out_path = args.output_dir / f"{tid}.json"
        out_path.write_text(json.dumps(chart, indent=1, sort_keys=True) + "\n")
        all_metrics.append((track["title"], metrics))
        print(
            f"{track['title']:<30} {metrics['beats']:>5d} "
            f"{metrics['quiet_rest_ratio']*100:>8.1f}% "
            f"{metrics['kiai_density']*100:>8.1f}% "
            f"{metrics['call_response_rate']*100:>8.1f}% "
            f"{metrics['max_consec_def']:>6d} {metrics['flank_cues']:>6d}"
        )

    # Also regenerate any reserved/extra beatmaps in audio/rhythm/beatmaps/*.json (e.g. boss track)
    for existing in sorted(args.output_dir.glob("*.json")):
        tid = existing.stem
        if tid in processed_ids:
            continue
        prev = json.loads(existing.read_text())
        audio_rel = prev["audio"]
        if not (ROOT / audio_rel).exists():
            continue
        beats = [float(n["time_s"]) for n in prev["notes"]]
        duration = beats[-1] + 0.5 if beats else 0.0
        existing_perf = [
            {"phrase": n.get("phrase", i // 8), "phrase_start": n.get("phrase_start", i % 8 == 0)}
            for i, n in enumerate(prev["notes"])
        ]
        chart, metrics = generate_track_chart(
            track_id=tid,
            title=prev["title"],
            audio_rel=audio_rel,
            beats=beats,
            duration=duration,
            sections=None,
            existing_perf=existing_perf,
            seed=args.seed,
        )
        existing.write_text(json.dumps(chart, indent=1, sort_keys=True) + "\n")
        all_metrics.append((prev["title"], metrics))
        print(
            f"{prev['title']:<30} {metrics['beats']:>5d} "
            f"{metrics['quiet_rest_ratio']*100:>8.1f}% "
            f"{metrics['kiai_density']*100:>8.1f}% "
            f"{metrics['call_response_rate']*100:>8.1f}% "
            f"{metrics['max_consec_def']:>6d} {metrics['flank_cues']:>6d}"
        )

    print("-" * 82)
    avg_quiet = np.mean([m["quiet_rest_ratio"] for _, m in all_metrics]) * 100.0
    kiai_tracks = [m["kiai_density"] for _, m in all_metrics if m["kiai_even_beats"] > 0]
    avg_kiai = np.mean(kiai_tracks) * 100.0 if kiai_tracks else 0.0
    avg_cr = np.mean([m["call_response_rate"] for _, m in all_metrics]) * 100.0
    worst_def = max(m["max_consec_def"] for _, m in all_metrics)
    total_flanks = sum(m["flank_cues"] for _, m in all_metrics)
    print(
        f"Generated {len(all_metrics)} beatmaps | Avg quiet rest: {avg_quiet:.1f}% | "
        f"Avg kiai density: {avg_kiai:.1f}% | Call-response: {avg_cr:.1f}% | "
        f"Max consec def: {worst_def} (<=2) | Total flanks: {total_flanks}"
    )


if __name__ == "__main__":
    main()
