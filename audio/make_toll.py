"""Rebuild the dry ward bell as a mono, 48 kHz PCM one-shot."""
from array import array
from math import exp, pi, sin
from pathlib import Path
from random import Random
import sys
import wave

RATE = 48_000
SECONDS = 4.0
# Close bronze modes decay at different rates, producing a slight beating tail.
# Each row gives a frequency in Hz, relative amplitude and amplitude decay in s.
MODES = (
    (231.0, 0.13, 0.67),
    (457.6, 0.32, 0.73),
    (461.1, 0.20, 0.61),
    (574.0, 0.23, 0.51),
    (933.8, 0.16, 0.36),
    (1173.3, 0.08, 0.22),
    (1764.9, 0.045, 0.15),
    (2651.7, 0.035, 0.09),
)


def render(path):
    random = Random(8024)
    mixed = []
    for index in range(round(SECONDS * RATE)):
        t = index / RATE
        resonances = sum(
            level * exp(-t / decay) * sin(2 * pi * frequency * t)
            for frequency, level, decay in MODES
        )
        clapper = random.uniform(-0.1, 0.1) * exp(-t / 0.004)
        strike = 1.0 - exp(-t / 0.0015)
        smooth_tail = min(1.0, (SECONDS - t) / 0.08)
        mixed.append((resonances + clapper) * strike * smooth_tail)
    gain = 0.65 * 32767 / max(abs(sample) for sample in mixed)
    pcm = array('h', (round(sample * gain) for sample in mixed))
    if sys.byteorder == 'big':
        pcm.byteswap()
    with wave.open(str(path), 'wb') as output:
        output.setparams((1, 2, RATE, len(pcm), 'NONE', 'not compressed'))
        output.writeframes(pcm.tobytes())


if __name__ == '__main__':
    render(Path(__file__).with_name('ward_bell.wav'))
