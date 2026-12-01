#!/usr/bin/env python3
"""Annotate playlist beats with reproducible recording-derived phrase guidance.

No beat timestamps or provider analyses are changed. Scores describe relative
energy and onset strength inside each song; they are not hand-authored charts.
"""
import argparse
import hashlib
import json
import subprocess
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
RATE = 16000
HOP = 160
WINDOW = 1024


def unit(values):
    lo, hi = np.percentile(values, [10, 95])
    if hi - lo < 1e-12:
        return np.full(len(values), .5)
    return np.clip((values - lo) / (hi - lo), 0, 1)


def analyse(path, beats):
    raw = subprocess.check_output(['ffmpeg', '-nostdin', '-v', 'error', '-i', str(path),
                                   '-ac', '1', '-ar', str(RATE), '-f', 'f32le', '-'])
    samples = np.frombuffer(raw, dtype='<f4')
    if len(samples) < WINDOW or not np.isfinite(samples).all():
        raise ValueError(f'Invalid recording: {path}')
    frames = np.lib.stride_tricks.sliding_window_view(samples, WINDOW)[::HOP]
    frequencies = np.fft.rfftfreq(WINDOW, 1 / RATE)
    bands = [(45, 250), (250, 2000), (2000, 7000)]
    window = np.hanning(WINDOW)
    parts = []
    previous = None
    for begin in range(0, len(frames), 2048):
        spectrum = np.log1p(np.abs(np.fft.rfft(frames[begin:begin+2048] * window, axis=1)))
        if previous is not None:
            spectrum = np.vstack((previous, spectrum))
        delta = np.maximum(np.diff(spectrum, axis=0), 0)
        parts.append(np.stack([delta[:, (frequencies >= low) & (frequencies < high)].mean(axis=1)
                               for low, high in bands], axis=1))
        previous = spectrum[-1:]
    flux = np.vstack(parts)
    flux /= np.maximum(np.percentile(flux, 90, axis=0), 1e-9)
    flux = np.clip(flux, 0, 4).mean(axis=1)
    # Frame 0 of flux compares FFT frames 0 and 1; timestamp it at frame 1's centre.
    flux_time = (np.arange(len(flux)) * HOP + HOP + WINDOW / 2) / RATE
    rms, onset = [], []
    for i, beat in enumerate(beats):
        before = (beat - beats[i-1]) if i else (beats[1] - beat)
        after = (beats[i+1] - beat) if i+1 < len(beats) else before
        lo = max(0, int((beat - before*.25) * RATE))
        hi = min(len(samples), int((beat + after*.75) * RATE))
        segment = samples[lo:hi]
        rms.append(float(np.sqrt(np.mean(segment * segment))) if len(segment) else 0.)
        left = np.searchsorted(flux_time, beat - .04)
        right = np.searchsorted(flux_time, beat + .04, side='right')
        onset.append(float(np.max(flux[left:right])) if right > left else 0.)
    return unit(np.array(rms)), unit(np.array(onset))


def annotate(track):
    beats = track['beats']
    path = ROOT / track['audio']
    digest = hashlib.sha256(path.read_bytes()).hexdigest()
    if track.get('audio_sha256') and digest != track['audio_sha256']:
        raise ValueError(f'Audio hash mismatch: {path}')
    energy, accent = analyse(path, beats)
    # The provider sections are estimated. Snap to nearest beat and subdivide
    # long sections into eight-beat phrases, with a minimum four-beat span.
    starts = {0}
    for section in track.get('sections', []):
        at = section.get('start_s')
        if isinstance(at, (int, float)) and 0 < at < track['duration']:
            index = int(np.argmin(np.abs(np.asarray(beats) - at)))
            if index >= 4 and len(beats)-index >= 4:
                starts.add(index)
    merged = []
    for index in sorted(starts):
        if not merged or index - merged[-1] >= 4:
            merged.append(index)
    expanded = []
    for i, start in enumerate(merged):
        stop = merged[i+1] if i+1 < len(merged) else len(beats)
        expanded.extend(range(start, stop, 8))
    expanded = set(expanded)
    phrase = -1
    output = []
    for i, (e, a) in enumerate(zip(energy, accent)):
        beginning = i in expanded
        if beginning:
            phrase += 1
        # Suggest recovery on either of the last two quiet, weakly accented
        # beats; consumers retain authority over paired physical exchanges.
        rest = (i+1 in expanded or i+2 in expanded) and e < .35 and a < .45
        output.append({'energy': round(float(e), 4), 'accent': round(float(a), 4),
                       'phrase': phrase, 'phrase_start': beginning, 'rest': bool(rest)})
    return output


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--playlist', type=Path, default=ROOT/'audio/rhythm/playlist.json')
    args = parser.parse_args()
    manifest = json.loads(args.playlist.read_text())
    for track in manifest['tracks']:
        track['performance'] = annotate(track)
        track['performance_analysis'] = 'rms_multiband_flux_phrase_v1'
        print(f"{track['title']}: {len(track['performance'])} beats, "
              f"{sum(b['rest'] for b in track['performance'])} suggested rests")
    temp = args.playlist.with_suffix('.json.tmp')
    temp.write_text(json.dumps(manifest, indent=2)+'\n')
    temp.replace(args.playlist)


if __name__ == '__main__':
    main()
