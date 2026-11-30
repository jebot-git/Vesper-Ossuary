"""Edit the archived field recording into the three Last Round bell cues."""
from io import BytesIO
from pathlib import Path
import subprocess
import wave

import numpy as np

ROOT = Path(__file__).resolve().parent
STRIKE = ROOT / 'sources' / 'church-bell-kgeshev.mp3'
PEAL = ROOT / 'sources' / 'church-bell-sardin.flac'
RATE = 48000


def recording(source, speed):
    # Changing playback speed moves the recorded attack and natural decay together.
    # Preserve the quiet leading edge, removing the field recorder's silent leader.
    start = .089 if source == STRIKE else 0.
    filters = (f'atrim=start={start},aresample={RATE},asetrate={round(RATE * speed)},'
               f'aresample={RATE},highpass=f=42')
    raw = subprocess.check_output([
        'ffmpeg', '-v', 'error', '-i', str(source), '-af', filters, '-ac', '1',
        '-ar', str(RATE), '-f', 'f32le', '-',
    ])
    return np.frombuffer(raw, dtype='<f4')


def phrase(source, events, seconds):
    mix = np.zeros(round(seconds * RATE), dtype=np.float64)
    for onset, speed, gain in events:
        offset = round(onset * RATE)
        take = recording(source, speed)[:len(mix) - offset]
        mix[offset:offset + len(take)] += take * gain
    fade = round(.18 * RATE)
    attack = round(.003 * RATE)
    mix[:attack] *= np.linspace(0., 1., attack)
    mix[-fade:] *= np.linspace(1., 0., fade)
    peak = np.max(np.abs(mix))
    if peak < .001:
        raise ValueError('Bell recording is silent')
    return np.rint(mix * (.65 * 32767 / peak)).astype('<i2')


def write(name, pcm):
    stream = BytesIO()
    with wave.open(stream, 'wb') as out:
        out.setparams((1, 2, RATE, 0, 'NONE', 'not compressed'))
        out.writeframes(pcm.tobytes())
    path = ROOT / name
    if path.suffix == '.wav':
        path.write_bytes(stream.getvalue())
    else:
        subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', 'pipe:0',
                        '-map_metadata', '-1', '-fflags', '+bitexact', '-flags:a', '+bitexact',
                        '-c:a', 'libvorbis', '-q:a', '4', str(path)],
                       input=stream.getvalue(), check=True)


if __name__ == '__main__':
    write('ward_bell.wav', phrase(STRIKE, [(0, 1., 1.)], 4.))
    write('ward_clock.ogg', phrase(PEAL, [(0, 1., 1.)], 11.7))
    write('warden_warning.ogg', phrase(STRIKE, [(0, 1.06, .85), (.84, 1.06, 1.)], 4.9))
