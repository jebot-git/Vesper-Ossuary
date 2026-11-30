#!/usr/bin/env python3
"""Render Vesper's positional field recordings, close foley and room loops."""
import argparse
import functools
import json
from dataclasses import dataclass
from pathlib import Path
import subprocess
import wave

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "audio/foley"
RATE = 32000
ROOM_TIME = 8.0
CUE_SOURCES = {}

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
    "yard_ir": (f"{ART}/weapon-audio-prototype/recordings/acoustics/yard.wav", 0, 1.10),
    "vault_ir": (f"{ART}/weapon-audio-prototype/recordings/acoustics/hangar.wav", 0, 1.90),
    "cage_ir": (f"{ART}/weapon-audio-prototype/recordings/acoustics/cockpit.wav", 0, .45),
    "gate_metal": (f"{ART}/weapon-audio-prototype/recordings/acoustics/gate.wav", 0, 2.3),
    "hammer": (f"{ART}/weapon-audio-prototype/recordings/reports/hammer-2.wav", 0, 1.35),
    "pane": (f"{ART}/kaiju-audio-prototype/sources/stalker/pane0.wav", 0, .76),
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


# Start and duration in the original, publicly distributed BigSoundBank WAV.
FIELD_SOURCES = {
    "effort": ("1103.wav", 5.57, .62),
    "breath": ("1103.wav", 4.16, .67),
    "plucked_string": ("0725.wav", 0, 2.58),
    "bowed_string": ("1559.wav", .10, 1.34),
}


def archive(folder, entries):
    (OUT / "sources").mkdir(parents=True, exist_ok=True)
    for key, (path, start, duration) in entries.items():
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", str(folder / path),
                        "-ss", str(start), "-t", str(duration), "-map_metadata", "-1",
                        "-ar", str(RATE), "-ac", "1", "-sample_fmt", "s16",
                        "-compression_level", "8", str(OUT / "sources" / f"{key}.flac")], check=True)


@functools.cache
def recording(key):
    src = OUT / "sources" / f"{key}.flac"
    if key=="chapel":
        src = ROOT / "audio/sources/church-bell-kgeshev.mp3"
    data = subprocess.check_output(["ffmpeg", "-v", "error", "-i", str(src),
                                    "-f", "s16le", "-ac", "1", "-ar", str(RATE), "-"])
    v = np.frombuffer(data, dtype="<i2").astype(float) / 32768
    if key=="chapel":
        v=v[round(.089*RATE):]
    if key in ("boot", "brush", "hide", "thud", "clank", "catch", "plucked_string") or key.startswith("grit"):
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


@dataclass
class Take:
    samples: np.ndarray
    sources: frozenset


def cut(key, dur, lo=48, hi=5200, speed=1., start=0., reverse=False):
    data = recording(key)
    ix = (start * RATE) + np.arange(round(dur * RATE)) * speed
    v = np.interp(ix, np.arange(len(data)), data, left=0, right=0)
    v = band(v[::-1] if reverse else v, lo, hi)
    peak = np.max(np.abs(v))
    return Take(shape(v / max(peak, .001), .002, min(.065, dur*.2)), frozenset([key]))


def mix(*layers):
    size = max(round(at*RATE)+len(take.samples) for at, gain, take in layers)
    result = np.zeros(size)
    sources = set()
    for at, gain, take in layers:
        start = round(at*RATE)
        result[start:start+len(take.samples)] += gain*take.samples
        sources.update(take.sources)
    return Take(result, frozenset(sources))


def wav(key, take, peak, loop=False):
    v = take.samples - np.mean(take.samples)
    if not loop:
        v = shape(v, .0005, .022)
    if not take.sources or not np.all(np.isfinite(v)) or np.max(np.abs(v))<.0001:
        raise ValueError(f"Empty or uncredited recording in {key}")
    CUE_SOURCES[key] = sorted(take.sources)
    pcm = np.rint(v * (peak*32767/np.max(np.abs(v)))).astype("<i2")
    with wave.open(str(OUT/f"{key}.wav"), "wb") as f:
        f.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        f.writeframes(pcm.tobytes())


def inventory():
    hide = cut("hide", .42, 140, 4700, .89)
    canvas = cut("brush", .29, 380, 5800, .82)
    buckle = cut("catch", .14, 410, 6300, 1.13)
    sole = cut("boot", .19, 52, 1580, .88)
    catch = cut("clank", .21, 240, 5400, 1.16)
    wav("pack_open", mix((0,.78,buckle),(.079,1,hide),(.166,.46,canvas)), .56)
    wav("pack_close", mix((0,.78,canvas),(.118,.48,sole),(.183,.87,buckle)), .54)
    wav("stash", mix((0,.60,canvas),(.049,.63,hide),(.124,.82,sole)), .46)
    wav("holster_draw", mix((0,.65,buckle),(.032,1,hide),(.113,.30,catch)), .61)
    wav("holster_seat", mix((0,.64,hide),(.122,.78,sole),(.162,.74,buckle)), .62)
    wav("armour_equip", mix((0,.57,catch),(.062,.71,hide),(.155,.63,buckle),(.239,.26,catch)), .64)
    wav("inventory_full", mix((0,.78,sole),(.10,.73,sole),(.113,.30,hide)), .53)
    wav("item_pickup", mix((0,.64,canvas),(.045,.43,hide)), .42)
    wav("item_drop", mix((0,.82,sole),(.018,.38,buckle),(.106,.19,sole)), .55)

    # Body, loose fitting, playback rate and time to second contact on stone.
    props = {
        "mercy_phial": ("pane","catch",1.36,.081),
        "mourning_coin": ("clank","catch",1.52,.052),
        "wake_register": ("boot","brush",.78,.100),
        "incense_cone": ("grit2","fire",1.11,.042),
        "pilgrim_lantern": ("clank","pane",.83,.123),
        "salt_purse": ("grit1","hide",.89,.042),
        "suture_spool": ("brush","catch",1.22,.108),
        "wax_pass": ("hide","brush",1.15,.046),
        "lancet_key": ("catch","clank",1.39,.072),
        "sharpening_stone": ("thud","grit3",.94,.061),
        "armour_patchwork": ("hide","brush",.74,.090),
    }
    for key,(body,loose,speed,bounce) in props.items():
        strike = cut(body,.22,75,6300,speed)
        fittings = cut(loose,.20,340,5400,.93*speed)
        wav(f"item_{key}_pickup",mix((0,.42,canvas),(.019,.60,fittings),(.068,.32,strike)),.42)
        wav(f"item_{key}_drop",mix((0,1,strike),(.018,.31,fittings),(bounce,.35,strike),
                                    (bounce*1.81,.18,fittings)),.58)
    for name,source,speed in [("watch","catch",.78),("tallow","fire",.94),("salt","grit3",1.21)]:
        opening=cut(source,.28,560,5800,speed)
        closing=cut(source,.21,360,3800,speed,reverse=True)
        on=mix((0,.53,buckle),(.029,.81,opening),(.083,.24,catch))
        off=mix((0,.44,closing),(.088,.51,sole),(.109,.66,buckle))
        wav(name+"_on",on,.54); wav(name+"_off",off,.47)
        if name=="watch":
            wav("lamp_on",on,.54); wav("lamp_off",off,.47)


def player():
    for i,speed in enumerate((.91,1.05,.98),1):
        heel=cut("boot",.23,55,1700,speed)
        toe=cut(f"grit{i}",.23,210,3600,speed)
        for material,source,rate in [("stone","thud",.91),("iron","gate_metal",1.14),("wood","hammer",.76)]:
            support=cut(source,.31,70,2700,rate*speed)
            wav(f"step_{material}_{i}",mix((0,.81,heel),(.013,.53,support),(.071+i*.008,.42,toe),
                                           (.144,.16,cut(source,.16,135,1300,.68*speed))),.49)
    wav("land",mix((0,.79,cut("thud",.29,45,1050)),(.021,.69,cut("boot",.25)),
                   (.089,.37,cut("grit2",.22)),(.126,.26,cut("hide",.23))),.70)
    wav("jump",mix((0,.77,cut("boot",.15,95,2280)),(.071,.59,cut("brush",.22,435,4300))),.41)
    wav("climb",mix((0,.42,cut("grit2",.16)),(.027,.81,cut("hide",.28,120,3570)),
                    (.131,.23,cut("boot",.13))),.45)
    wav("hurt",mix((0,.68,cut("thud",.12,65,1350)),(.019,1,cut("effort",.52,85,6200,.92))),.61)
    wav("exert",mix((0,.28,cut("hide",.14,150,2240)),(.008,1,cut("breath",.46,110,4900,1.03))),.41)


def distant_architecture():
    # Two real gestures per landmark. High frequencies fall away at each return.
    details = [
        ("chapel",.75,"wind",.76,.17),       # muffled bell beyond the oriel
        ("catch",.67,"gate_metal",.73,.07), # theatre trolley
        ("boiler",.88,"fire",.93,.10),      # steam chest
        ("leaves",.87,"pane",1.16,.06),     # branches against glazed panes
        ("drips",.81,"water",.88,.23),      # cistern
        ("catch",.57,"brush",.84,.09),      # orrery
        ("wind",.81,"gate_metal",.49,.31),  # viaduct cables
        ("flue",.62,"chapel",.53,.22),     # suspended iron vault
    ]
    spaces = ("yard_ir","cage_ir","vault_ir","yard_ir","vault_ir","cage_ir","yard_ir","vault_ir")
    for i,(source,speed,material,rate,predelay) in enumerate(details):
        body=cut(source,2.1,70,2850,speed)
        contact=cut(material,1.47,110,2100,rate)
        excitation=mix((0,.81,body),(.098,.36,contact))
        # Retain late arrivals from the measured space and leave the original
        # direct sound at the event. Baking the return costs no runtime voices.
        space=spaces[i]
        impulse=recording(space)
        onset=np.flatnonzero(abs(impulse)>.035*np.max(abs(impulse)))[0]
        impulse=shape(band(impulse[onset+round(.006*RATE):],90,2200), .008,.04)
        size=len(impulse)+len(excitation.samples)-1
        fft_size=1<<(size-1).bit_length()
        wet=np.fft.irfft(np.fft.rfft(excitation.samples,fft_size)*np.fft.rfft(impulse,fft_size),fft_size)[:size]
        wet *= np.max(abs(excitation.samples))/max(np.max(abs(wet)),1e-7)
        reflection=Take(wet,excitation.sources|{space})
        wav(f"architecture_{i}",mix((0,.80,excitation),(predelay,.33,reflection)),.30)


def environment():
    latch=cut("catch",.24,240,4800,.90)
    door=cut("gate_metal",1.2,70,3300,.78)
    wav("gate",mix((0,.79,latch),(.104,.87,door),(.47,.30,cut("thud",.25))),.65)
    chain=cut("catch",.20,270,5200,.87)
    brake=cut("thud",.43,55,1400,.61)
    wav("lift_start",mix((0,.77,brake),(.13,.73,chain),(.22,.58,chain),(.29,.44,chain),
                         (.34,.47,cut("boiler",.70,55,780,.79))),.68)
    wav("lift_dock",mix((0,.59,chain),(.086,.63,chain),(.207,.94,brake),(.23,.50,door)),.72)
    wav("thunder",mix((0,1,cut("thunder",4.94,43,6800)),(.159,.24,cut("thunder",3.42,47,790,.84))),.84)
    wav("descent_complete",mix((0,.62,cut("chapel",2.10,80,4300,.83)),
                               (.38,.47,cut("chapel",1.91,90,5200,1.03)),
                               (.87,.39,cut("chapel",1.77,110,6400,1.28))),.68)
    # Shared-duration overlaps cross from the outgoing head to the incoming tail
    # at the start of each pass. Its first sample follows the final one in source time.
    beds = [
        [("wind", .79, 95, 1430), ("rain", .33, 680, 4400)],
        [("flue", .71, 195, 3580), ("wind", .25, 85, 620)],
        [("boiler", .88, 85, 1550), ("fire", .39, 420, 3990)],
        [("rain", .82, 350, 5800), ("leaves", .49, 165, 2600)],
        [("water", .73, 70, 1300), ("drips", .65, 460, 4800)],
        [("leaves", .58, 610, 3170), ("flue", .63, 410, 2050)],
        [("wind", .85, 66, 3550), ("water", .35, 75, 740)],
        [("boiler", .72, 60, 510), ("wind", .37, 310, 1650)],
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
        # Limit incidental spikes while preserving the distinct room floors.
        loop = np.tanh(loop * .43)
        wav(f"district_{index}", Take(loop, frozenset(key for key,*_ in layers)), .205, loop=True)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--import-sources", metavar="MECHA_REPO", type=Path,
                   help="refresh the archived excerpts from the original Mecha checkout")
    p.add_argument("--import-field", metavar="BWF_FOLDER", type=Path,
                   help="refresh independent recording excerpts from their numbered original WAV files")
    args = p.parse_args()
    if args.import_sources:
        archive(args.import_sources, SOURCES)
    if args.import_field:
        archive(args.import_field, FIELD_SOURCES)
    inventory()
    player()
    environment()
    distant_architecture()
    (OUT/"cue-sources.json").write_text(json.dumps(CUE_SOURCES,indent=2,sort_keys=True)+"\n")
    print(f"{len(list(OUT.glob('*.wav')))} mono {RATE} Hz foley cues")


if __name__ == "__main__":
    main()
