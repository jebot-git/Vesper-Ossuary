#!/usr/bin/env python3
"""Render Vesper's positional field recordings, close foley and room loops."""
import argparse
import functools
from pathlib import Path
import subprocess
import wave

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "audio/foley"
RATE = 32000
ROOM_TIME = 8.0
TAU = 2 * np.pi

# The inputs are short excerpts of the CC0 masters already archived by Mecha.
ART = "art/mecha"
MOTION = f"{ART}/kaiju-audio-prototype/sources/motion"
MECH = f"{ART}/weapon-audio-prototype/recordings/mechanisms"
BIOME = f"{ART}/environment-audio/biomes/sources"
WEATHER = f"{ART}/environment-audio/weather/sources"
IMPACT = f"{ART}/combat-foley"
# Relative source path, start and duration within Mecha's archived excerpt.
SOURCES = {
    "hide": (f"{MOTION}/quiver-leather-squeeze-02.wav", 0, 1.4),
    "boot": (f"{MOTION}/boots-leather-jump-01.wav", 0, .55),
    "brush": (f"{MOTION}/arrow-feathers-01.wav", 0, .58),
    **{f"grit{i}": (f"{MOTION}/gravel-{i}.wav", 0, .75) for i in (1, 2, 3)},
    "catch": (f"{MECH}/ratchet.wav", .2, 2.7),
    "clank": (f"{IMPACT}/clank1.wav", 0, 1.2),
    "thud": (f"{IMPACT}/thud2.wav", 0, 1.0),
    "wind": (f"{BIOME}/chimney-wind.flac", 1, 9.8),
    "flue": (f"{BIOME}/cooling-flue.flac", 0, 9.8),
    "boiler": (f"{BIOME}/contact-boiler.flac", .5, 9.8),
    "fire": (f"{BIOME}/embers.flac", 1, 9.8),
    "leaves": (f"{WEATHER}/leaf-gust.flac", .5, 9.8),
    "rain": (f"{WEATHER}/window-rain.flac", 2, 9.8),
    "water": (f"{WEATHER}/current.flac", 0, 9.8),
    "drips": (f"{WEATHER}/canopy-drips.flac", 1.2, 9.8),
    "thunder": (f"{WEATHER}/thunder-a.flac", 0, 5.03),
}


def archive(mecha):
    (OUT / "sources").mkdir(parents=True, exist_ok=True)
    for key, (path, start, duration) in SOURCES.items():
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", str(mecha / path),
                        "-ss", str(start), "-t", str(duration), "-map_metadata", "-1",
                        "-ar", str(RATE), "-ac", "1", "-sample_fmt", "s16",
                        "-compression_level", "8", str(OUT / "sources" / f"{key}.flac")], check=True)


@functools.cache
def recording(key):
    src = OUT / "sources" / f"{key}.flac"
    data = subprocess.check_output(["ffmpeg", "-v", "error", "-i", str(src),
                                    "-f", "s16le", "-ac", "1", "-ar", str(RATE), "-"])
    v = np.frombuffer(data, dtype="<i2").astype(float) / 32768
    if key in ("boot", "brush", "hide", "thud", "clank", "catch") or key.startswith("grit"):
        sounding = np.flatnonzero(np.abs(v) > .035 * np.max(np.abs(v)))
        v = v[max(0, sounding[0] - int(.004 * RATE)):]
    return v


def shape(v, attack=.003, release=.025):
    v = v.copy()
    a, r = min(len(v), round(attack * RATE)), min(len(v), round(release * RATE))
    if a:
        v[:a] *= np.sin(np.linspace(0, np.pi / 2, a)) ** 2
    if r:
        v[-r:] *= np.cos(np.linspace(0, np.pi / 2, r)) ** 2
    return v


def band(v, low, high):
    # Smooth slopes retain the recorded transient without narrow brickwall ringing.
    freqs = np.fft.rfftfreq(len(v), 1 / RATE)
    hipass = 1 / np.sqrt(1 + (low / np.maximum(freqs, .001)) ** 4)
    lopass = 1 / np.sqrt(1 + (freqs / high) ** 6)
    return np.fft.irfft(np.fft.rfft(v) * hipass * lopass, n=len(v))


def cut(key, dur, lo=48, hi=5200, speed=1., start=0., reverse=False):
    data = recording(key)
    ix = (start * RATE) + np.arange(round(dur * RATE)) * speed
    v = np.interp(ix, np.arange(len(data)), data, left=0, right=0)
    v = band(v[::-1] if reverse else v, lo, hi)
    peak = np.max(np.abs(v))
    return shape(v / max(peak, .001), .002, min(.065, dur * .2))


def modes(freqs, dur, decay=.18, fall=0.):
    t = np.arange(round(dur * RATE)) / RATE
    out = np.zeros(len(t))
    for i, freq in enumerate(freqs):
        phase = TAU * freq * (t + fall * .03 * (1 - np.exp(-t/.03)))
        out += np.sin(phase) * np.exp(-t * (1 + i * .62) / decay) / (1 + i)
    return shape(out, .0018)


def mix(*layers, duration=None):
    n = max(round(at * RATE) + len(v) for at, gain, v in layers) if duration is None else round(duration * RATE)
    out = np.zeros(n)
    for at, gain, v in layers:
        i = round(at * RATE)
        count = min(len(v), max(0, n - i))
        out[i:i + count] += gain * v[:count]
    return out


def wav(key, v, peak, loop=False):
    v = v - np.mean(v)
    if not loop:
        v = shape(v, .0005, .022)
    if not len(v) or not np.all(np.isfinite(v)) or np.max(np.abs(v)) < .0001:
        raise ValueError(key)
    v *= peak / np.max(np.abs(v))
    pcm = np.rint(v * 32767).astype("<i2")
    with wave.open(str(OUT / f"{key}.wav"), "wb") as f:
        f.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        f.writeframes(pcm.tobytes())


def inventory():
    leather = cut("hide", .35, 220, 4800)
    cloth = cut("brush", .25, 400, 5400)
    brass = cut("catch", .09, 420, 5800)
    iron = cut("clank", .20, 220, 5300, 1.18)
    soft = cut("boot", .16, 65, 1600)
    loose = mix((0, .6, brass), (.046, .4, modes([655, 1048], .12, .04)))
    wav("pack_open", mix((0, .7, loose), (.078, 1, leather), (.17, .42, cloth)), .56)
    wav("pack_close", mix((0, .7, cloth[::-1]), (.11, .64, soft), (.16, .8, brass)), .54)
    wav("stash", mix((0, .6, cloth), (.055, .35, leather), (.11, .9, soft)), .46)
    wav("holster_draw", mix((0, .6, brass), (.04, 1., leather), (.09, .22, iron)), .61)
    wav("holster_seat", mix((0, .6, leather[::-1]), (.13, .75, soft), (.147, .7, loose)), .62)
    wav("armour_equip", mix((0, .65, iron), (.061, .5, leather), (.14, .6, loose), (.25, .27, brass)), .64)
    wav("inventory_full", mix((0, .8, soft), (.091, .8, soft), (.095, .4, modes([120,197], .17, .055))), .53)
    wav("item_pickup", mix((0, .65, cloth), (.04, .38, leather)), .42)
    wav("item_drop", mix((0, .8, soft), (.015, .3, brass), (.101, .2, soft)), .55)
    # Material, resonances, relative decay and rebound interval of each catalog prop.
    props = {
        "mercy_phial": ("clank", [1580, 2495, 3320], .23, .089),
        "mourning_coin": ("catch", [2110, 2810, 4050], .11, .047),
        "wake_register": ("brush", [135, 203], .037, .092),
        "incense_cone": ("grit2", [404, 597], .034, .038),
        "pilgrim_lantern": ("clank", [529, 848, 1401], .15, .118),
        "salt_purse": ("grit1", [185, 355], .032, .045),
        "suture_spool": ("brush", [718, 1050], .067, .105),
        "wax_pass": ("hide", [338, 530], .033, .04),
        "lancet_key": ("catch", [1150, 1820, 2910], .12, .073),
    }
    for key, (src, freqs, decay, bounce) in props.items():
        body = modes(freqs, min(.7, decay * 4), decay)
        strike = mix((0, .7, cut(src, .13)), (0, .65, body))
        wav(f"item_{key}_pickup", mix((0, .55, cloth), (.028, .35, strike)), .42)
        wav(f"item_{key}_drop", mix((0, .9, strike), (bounce, .37, strike), (bounce*1.61, .12, strike)), .58)
    for name, voice, ring in [("watch", loose, [887, 1621]), ("tallow", cut("fire", .18, 920, 4900), [721, 1370]),
                              ("salt", cut("grit3", .23, 900, 7700, 1.15), [1252, 1871, 3120])]:
        onset = mix((0, .55, brass), (.014, .7, voice), (.025, .18, modes(ring, .32, .09)))
        close = mix((0, .45, shape(voice[::-1], .032)), (.082, .71, soft), (.087, .42, brass))
        wav(f"{name}_on", onset, .54)
        wav(f"{name}_off", close, .47)
        if name == "watch":
            wav("lamp_on", onset, .54)
            wav("lamp_off", close, .47)


def player():
    for i in (1, 2, 3):
        speed = (.94, 1.08, 1.)[i - 1]
        heel = cut("boot", .17, 65, 1550, speed)
        toe = cut(f"grit{i}", .19, 200, 4100, speed)
        for material, freqs, decay in [("stone", [100, 285, 445], .044),
                                        ("iron", [154, 389, 672, 1332], .145),
                                        ("wood", [111, 217, 316], .075)]:
            ring = modes(np.array(freqs) * speed, .48, decay, .13)
            wav(f"step_{material}_{i}", mix((0, .84, heel), (.01, .75, ring),
                (.065 + i * .008, .45 if material == "stone" else .22, toe)), .49)
    wav("land", mix((0, .77, cut("thud", .28, 45, 880)), (.018, .67, cut("boot", .27)),
                    (.085, .35, cut("grit2", .21)), (.108, .33, cut("hide", .23))), .70)
    wav("jump", mix((0, .8, cut("boot", .14, 95, 2380)), (.066, .55, cut("brush", .21, 495, 4100))), .41)
    wav("climb", mix((0, .45, cut("grit2", .14)), (.032, .75, cut("hide", .26, 115, 3450)),
                     (.124, .23, cut("boot", .11))), .45)
    # Bilabial transient, airy throat and low descending formants make brief
    # nonverbal efforts. Their placement at the chest keeps the mix intimate.
    for key, dur, pitch, hit in [("hurt", .52, 162., True), ("exert", .38, 123., False)]:
        t = np.arange(round(dur * RATE)) / RATE
        freq = pitch * (1 - .34 * t / dur) + 5 * np.sin(11*TAU*t)
        phase = TAU * np.cumsum(freq) / RATE
        voice = np.zeros(len(t))
        for h in range(1, 30):
            f = h * freq
            formants = np.exp(-((f-560)/170)**2) + .65*np.exp(-((f-1230)/220)**2) + .18*np.exp(-((f-2650)/300)**2)
            voice += np.sin(h*phase) * formants / h**.4
        voice = shape(voice*np.exp(-3.2*t/dur), .018, .09)
        air = cut("wind", dur, 670, 4300, 1.1, .65) * np.sin(np.pi*t/dur)**1.5
        wav(key, mix((0, .38 if hit else .1, cut("thud", .11, 90, 1100)),
                     (.009, .49, voice), (.018, .84, air)), .61 if hit else .41)


def environment():
    wav("gate", mix((0, .65, cut("catch", .20)), (.12, .85, cut("hide", .58, 100, 2350, .65)),
                    (.28, .42, cut("clank", .32, 95, 1850, .52))), .65)
    chain = cut("catch", .19, 280, 5200)
    brake = cut("thud", .42, 55, 1400, .66)
    wav("lift_start", mix((0, .8, brake), (.11, .75, chain), (.20, .6, chain), (.267, .46, chain),
                         (.33, .35, cut("boiler", .62, 40, 650, .77))), .68)
    wav("lift_dock", mix((0, .6, chain), (.085, .64, chain), (.215, .95, brake),
                        (.223, .4, modes([96, 278, 455], .65, .17))), .72)
    wav("thunder", mix((0, 1, cut("thunder", 4.98, 43, 6100)),
                     (.12, .23, cut("thunder", 3.28, 45, 720, .88))), .84)
    wav("descent_complete", mix((0, .7, modes([223, 526, 737, 1053], 1.8, .45)),
                     (.32, .6, modes([334, 887, 1229], 1.8, .52)),
                     (.72, .5, modes([501, 1180, 1761], 2.2, .61))), .68)
    # Shared-duration overlaps cross from the outgoing head to the incoming tail
    # at the start of each pass. Its first sample follows the final one in source time.
    beds = [
        [("wind", .75, 120, 1600), ("rain", .40, 590, 4000)],
        [("flue", .78, 175, 3980), ("wind", .18, 80, 545)],
        [("boiler", .85, 65, 1400), ("fire", .52, 380, 4990)],
        [("rain", .78, 420, 6500), ("leaves", .46, 175, 2300)],
        [("water", .80, 80, 1400), ("drips", .57, 560, 4100)],
        [("leaves", .45, 725, 3050), ("flue", .65, 480, 1700)],
        [("wind", .94, 52, 4100), ("water", .3, 60, 690)],
        [("boiler", .63, 45, 460), ("wind", .40, 360, 1380)],
    ]
    n = round(ROOM_TIME * RATE)
    overlap = round(.72 * RATE)
    wt = np.linspace(0, np.pi/2, overlap)
    for index, layers in enumerate(beds):
        sound = np.zeros(n + overlap)
        for key, weight, lo, hi in layers:
            v = band(recording(key)[:n + overlap], lo, hi)
            sound += weight * v / max(np.std(v), .0001)
        loop = sound[:n].copy()
        loop[:overlap] = sound[n:n + overlap]*np.cos(wt) + sound[:overlap]*np.sin(wt)
        if index in (1, 5, 7):
            # Each clockwork/structure motif is internal to the loop.
            pitches = {1: [382, 663, 992], 5: [1190, 2300], 7: [149, 349, 520]}[index]
            for at, gain in [(2.17, .58), (5.62, .39)]:
                tick = modes(pitches, .82, .14 if index != 7 else .28)
                off = round(RATE * at)
                loop[off:off+len(tick)] += tick * gain
        # Limit incidental spikes while preserving the distinct room floors.
        loop = np.tanh(loop * .50)
        wav(f"district_{index}", loop, .205, loop=True)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--import-sources", metavar="MECHA_REPO", type=Path,
                   help="refresh the archived excerpts from the original Mecha checkout")
    args = p.parse_args()
    if args.import_sources:
        archive(args.import_sources)
    inventory()
    player()
    environment()
    print(f"{len(list(OUT.glob('*.wav')))} mono {RATE} Hz foley cues")


if __name__ == "__main__":
    main()
