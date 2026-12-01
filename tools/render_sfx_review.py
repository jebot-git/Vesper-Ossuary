"""Assemble a mono listening reel from shipped cues. The OpenXR host supplies binaural placement."""
from pathlib import Path
import json
import subprocess
import wave

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
RATE = 32000


def render():
    bank = json.loads((ROOT / 'audio/combat/index.json').read_text())
    mix = np.zeros(33 * RATE, dtype=np.float64)

    def place(start, path, gain, duration=None):
        with wave.open(str(ROOT / path), 'rb') as clip:
            assert (clip.getnchannels(), clip.getframerate(), clip.getsampwidth()) == (1, RATE, 2)
            count = clip.getnframes() if duration is None else round(duration * RATE)
            samples = np.frombuffer(clip.readframes(count), dtype='<i2').astype(float) / 32768
        edge = min(len(samples) // 2, 1600 if duration else 65)
        samples[-edge:] *= np.linspace(1, 0, edge)
        offset = round(start * RATE)
        mix[offset:offset + len(samples)] += samples * gain

    def foley(t, key, gain=1, duration=None):
        place(t, 'audio/foley/' + key + '.wav', gain, duration)

    def combat(t, group, actor, cue, gain=1):
        place(t, bank[group][actor][cue], gain)

    foley(0, 'district_0', .48, 6.8)
    foley(.1, 'architecture_0', .42)
    for t, cue in [(0.6, 'step_stone_1'), (1.2, 'step_stone_2'), (1.8, 'pack_open'),
                   (2.6, 'item_mercy_phial_pickup'), (3.4, 'salt_on'), (4.3, 'pack_close'),
                   (5.2, 'holster_draw')]:
        foley(t, cue)
    for t, cue in [(7.0, 'alert'), (8.0, 'step'), (8.5, 'step'), (9.1, 'tell'), (10.3, 'attack')]:
        combat(t, 'enemies', 'bridle_hound', cue)
    for t, cue in [(10.7, 'guard'), (11.7, 'swing'), (12.1, 'hit'), (13.4, 'counter')]:
        combat(t, 'weapons', 'sainted_sabre', cue)
    combat(14.2, 'enemies', 'bridle_hound', 'stagger')
    combat(16.0, 'enemies', 'widows_oculus', 'tell')
    combat(17.0, 'enemies', 'widows_oculus', 'attack')
    for t, cue in [(17.8, 'intercept'), (18.7, 'riposte'), (19.1, 'weakpoint'),
                   (20.4, 'fire'), (21.0, 'rearm')]:
        combat(t, 'weapons', 'baroness_glass', cue)
    foley(22.4, 'district_3', .64, 7.8)
    foley(22.55, 'architecture_3', .52)
    foley(23.0, 'gate')
    foley(24.4, 'lift_start')
    foley(26.5, 'lift_dock')
    foley(27.6, 'thunder')
    write_reel(mix, 'dungeon-sfx.flac')

    # Six seconds per district. Accelerate the scheduling for the gallery but
    # retain the mixer's real balance between local air and reflected detail.
    mix = np.zeros(48 * RATE, dtype=np.float64)
    for district in range(8):
        start = district * 6
        foley(start, f'district_{district}', .65, 6)
        foley(start+1.3, f'architecture_{district}', .65*.68)
        segment = mix[start*RATE:(start+6)*RATE]
        fade = np.linspace(0, 1, int(.12*RATE))
        segment[:len(fade)] *= fade
        segment[-len(fade):] *= fade[::-1]
    write_reel(mix, 'district-soundscapes.flac')


def write_reel(mix, filename):
    mix *= .87 / max(1., np.abs(mix).max())
    pcm = (mix * 32767).round().astype('<i2')
    subprocess.run(['ffmpeg', '-hide_banner', '-loglevel', 'error', '-y', '-f', 's16le',
                    '-ar', str(RATE), '-ac', '1', '-i', 'pipe:0', '-c:a', 'flac',
                    str(ROOT / 'review' / filename)], input=pcm.tobytes(), check=True)


if __name__ == '__main__':
    render()
