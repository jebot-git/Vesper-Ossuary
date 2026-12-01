#!/usr/bin/env python3
"""Create a local rhythm playlist from ordered audio files using onset analysis.

Beat times are estimates and should be reviewed against the recordings.
The output WAVs are stereo 32 kHz PCM for the native SDL mixer.
"""
import argparse
import hashlib
import json
import subprocess
from pathlib import Path

import numpy as np

from annotate_rhythm import annotate

ROOT = Path(__file__).resolve().parents[1]
RATE = 22050
HOP = 256
WINDOW = 1024


def beats(path):
    raw = subprocess.check_output(['ffmpeg', '-nostdin', '-v', 'error', '-i', str(path),
                                   '-ac', '1', '-ar', str(RATE), '-f', 'f32le', '-'])
    samples = np.frombuffer(raw, dtype='<f4')
    if len(samples) < RATE * 4 or not np.isfinite(samples).all():
        raise ValueError(f'Audio too short or invalid: {path}')
    count = 1 + (len(samples) - WINDOW) // HOP
    frames = np.lib.stride_tricks.sliding_window_view(samples, WINDOW)[::HOP][:count]
    # Positive spectral flux emphasizes attacks rather than sustained loudness.
    window = np.hanning(WINDOW)
    parts = []
    previous = None
    for start in range(0, count, 2048):
        spectrum = np.log1p(np.abs(np.fft.rfft(frames[start:start+2048] * window, axis=1)))
        if previous is not None:
            spectrum = np.concatenate((previous[None, :], spectrum), axis=0)
        parts.append(np.maximum(np.diff(spectrum, axis=0), 0).mean(axis=1))
        previous = spectrum[-1]
    flux = np.concatenate(parts)
    flux -= np.mean(flux)
    low = int(round(60 * RATE / (180 * HOP)))
    high = int(round(60 * RATE / (60 * HOP)))
    corr = np.array([np.dot(flux[:-lag], flux[lag:]) / (len(flux)-lag)
                     for lag in range(low, high + 1)])
    period = low + int(np.argmax(corr))
    # Choose the phase that best explains onsets across the entire recording.
    phase = max(range(period), key=lambda p: flux[p::period].sum())
    nominal = np.arange(phase, len(flux), period)
    radius = max(1, round(period * .12))
    picked = [max(range(max(0, i-radius), min(len(flux), i+radius+1)),
                  key=lambda j: flux[j]) for i in nominal]
    return [round((i + 1) * HOP / RATE, 6) for i in picked], len(samples) / RATE


def duration_seconds(path):
    value = subprocess.check_output(['ffprobe', '-v', 'error', '-select_streams', 'a:0',
                                     '-show_entries', 'stream=duration', '-of',
                                     'default=noprint_wrappers=1:nokey=1', str(path)], text=True)
    duration = float(value.strip())
    if not np.isfinite(duration) or duration <= 0:
        raise ValueError(f'Invalid audio duration: {path}')
    return duration


def file_sha256(path):
    digest = hashlib.sha256()
    with path.open('rb') as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b''):
            digest.update(block)
    return digest.hexdigest()


def reusable_performance(previous, track):
    """Keep verified annotations only for identical chart and recording."""
    if not previous or not track.get('audio_sha256'):
        return False
    if any(previous.get(key) != track.get(key)
           for key in ('id', 'beats', 'sections', 'duration', 'audio_sha256')):
        return False
    values = previous.get('performance')
    if not isinstance(values, list) or len(values) != len(track['beats']):
        return False
    prior_phrase = -1
    for row in values:
        if not isinstance(row, dict):
            return False
        if any(isinstance(row.get(key), bool) or not isinstance(row.get(key), (int, float))
               or not np.isfinite(row[key]) or not 0 <= row[key] <= 1
               for key in ('energy', 'accent')):
            return False
        if (isinstance(row.get('phrase'), bool) or not isinstance(row.get('phrase'), int)
                or row['phrase'] < 0 or not isinstance(row.get('phrase_start'), bool)
                or not isinstance(row.get('rest'), bool)):
            return False
        phrase = row['phrase']
        if phrase not in (prior_phrase, prior_phrase + 1) or row['phrase_start'] != (phrase == prior_phrase + 1):
            return False
        prior_phrase = phrase
    return isinstance(previous.get('performance_analysis'), str) and bool(previous['performance_analysis'])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('audio', nargs='*', type=Path, help='Source files, in playlist order')
    parser.add_argument('--order', type=Path, help='JSON array of Suno id and title records')
    parser.add_argument('--analysis-dir', type=Path, help='Optional provider beat analyses named <id>.json')
    parser.add_argument('--chart-only', action='store_true', help='Write provider charts without downloading or converting audio')
    parser.add_argument('--output', type=Path, default=ROOT / 'audio/rhythm')
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    previous_path = args.output / 'playlist.json'
    if previous_path.is_file():
        previous_doc = json.loads(previous_path.read_text())
        previous_tracks = {row['id']: row for row in previous_doc.get('tracks', []) if 'id' in row}
    else:
        previous_tracks = {}
    tracks = []
    if args.order:
        if args.audio:
            parser.error('Use either --order or positional audio files')
        entries = json.loads(args.order.read_text())
        sources = [(args.output / 'source' / (row['id'] + '.wav'), row['id'], row['title']) for row in entries]
    else:
        sources = [(path, None, path.stem) for path in args.audio]
    if not sources:
        parser.error('Provide --order or audio files')
    for index, (source, track_id, title) in enumerate(sources, 1):
        source = source.resolve()
        digest = file_sha256(source) if source.is_file() else None
        if not digest and not args.chart_only:
            raise ValueError(f'Missing source audio: {source}')
        identity = track_id or f'{index:02d}-{digest[:12]}'
        output = args.output / f'{identity}.wav'
        timestamps, duration = (([], duration_seconds(source)) if digest and args.analysis_dir
                                else beats(source) if digest else ([], 0))
        analysis = 'spectral_flux_global_tempo_v1_estimate'
        data = {}
        bar_positions = []
        if args.analysis_dir:
            provider = args.analysis_dir / (identity + '.json')
            data = json.loads(provider.read_text())
            if data.get('audio_id') != identity:
                raise ValueError(f'Wrong analysis identity: {provider}')
            if not duration:
                duration = float(data.get('duration_s', data.get('duration', 0)))
                if not duration:
                    duration = next(float(row['duration']) for row in entries if row['id'] == identity)
            valid_beats = [beat for beat in data['beats']
                           if np.isfinite(float(beat['time_s'])) and 0 <= float(beat['time_s']) < duration]
            timestamps = [float(beat['time_s']) for beat in valid_beats]
            bar_positions = [beat.get('bar_position') for beat in valid_beats]
            if not timestamps or any(a >= b for a, b in zip(timestamps, timestamps[1:])):
                raise ValueError(f'Invalid provider beat times: {provider}')
            analysis = 'suno_beat_analysis'
        if not args.chart_only:
            subprocess.run(['ffmpeg', '-nostdin', '-v', 'error', '-y', '-i', str(source),
                            '-ac', '2', '-ar', '32000', '-c:a', 'pcm_s16le', str(output)], check=True)
            duration = duration_seconds(output)
            retained = [(time, bar) for time, bar in zip(timestamps, bar_positions) if time < duration] if bar_positions else None
            if retained is not None:
                timestamps = [time for time, _ in retained]
                bar_positions = [bar for _, bar in retained]
            else:
                timestamps = [time for time in timestamps if time < duration]
            if len(timestamps) < 2:
                raise ValueError(f'Not enough beats inside runtime audio: {source}')
        try:
            relative = output.resolve().relative_to(ROOT).as_posix()
        except ValueError as exc:
            raise ValueError('Output must be inside project for game-relative paths') from exc
        track = {'id': identity, 'title': title, 'audio': relative,
                 'duration': duration, 'beats': timestamps,
                 'source_sha256': digest, 'audio_sha256': file_sha256(output) if output.is_file() else None,
                 'analysis': analysis,
                 'audio_present': output.is_file(),
                 'bpm': data.get('bpm'), 'sections': data.get('sections', []),
                 'bar_positions': bar_positions}
        previous = previous_tracks.get(identity)
        if reusable_performance(previous, track):
            track['performance'] = previous['performance']
            track['performance_analysis'] = previous['performance_analysis']
        elif track['audio_present']:
            track['performance'] = annotate(track)
            track['performance_analysis'] = 'rms_multiband_flux_phrase_v1'
        # Chart-only runs without a recording remain valid but cannot claim
        # recording-derived energy or accent measurements.
        tracks.append(track)
    path = args.output / 'playlist.json'
    temporary = path.with_suffix('.json.tmp')
    temporary.write_text(json.dumps({'version': 1, 'tracks': tracks}, indent=2) + '\n')
    temporary.replace(path)
    if not args.chart_only:
        lines = ['#EXTM3U']
        for track in tracks:
            lines.extend([f"#EXTINF:{track['duration']:.3f},{track['title']}",
                          Path(track['audio']).name])
        (args.output / 'Vesper.m3u8').write_text('\n'.join(lines) + '\n')
    print(path)


if __name__ == '__main__':
    main()
