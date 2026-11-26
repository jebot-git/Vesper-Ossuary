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
    foley(23.0, 'gate')
    foley(24.4, 'lift_start')
    foley(26.5, 'lift_dock')
    foley(27.6, 'thunder')
    mix *= .87 / max(1., np.abs(mix).max())
    pcm = (mix * 32767).round().astype('<i2')
    subprocess.run(['ffmpeg', '-hide_banner', '-loglevel', 'error', '-y', '-f', 's16le',
                    '-ar', str(RATE), '-ac', '1', '-i', 'pipe:0', '-c:a', 'flac',
                    str(ROOT / 'review/dungeon-sfx.flac')], input=pcm.tobytes(), check=True)


if __name__ == '__main__':
    render()
