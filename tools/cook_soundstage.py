#!/usr/bin/env python3
"""Arrange the archived CC0 music and room recordings for the native dungeon."""

import hashlib
import json
from dataclasses import dataclass
from pathlib import Path
import struct
import subprocess

import numpy as np
from scipy import signal


ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "audio/soundstage"
REEL = ROOT / "review/dungeon-soundstages.opus"
RATE = 48_000
PACKET_FRAMES = 960
BITRATE = 64_000


@dataclass(frozen=True)
class RoomTone:
    source: str
    time: float
    speed: float
    low: int
    high: int
    pan: float
    rms_db: float


@dataclass(frozen=True)
class Arrangement:
    track: str
    start: float
    duration: float
    low: int
    high: int
    width: float
    rms_db: float
    room_tones: tuple[RoomTone, ...] = ()
    loop_overlap: float = 2.4


FLOORS = {
    # Low sources and narrower stereo preserve the location of diegetic sounds.
    "floor-01": Arrangement("horror-atmosphere", 227, 26, 95, 3350, .54, -26, (
        RoomTone("flue", 5.5, .61, 180, 850, -.25, -36),
        RoomTone("pane", 17.4, .44, 230, 1200, .26, -39),
    ), loop_overlap=3.0),
    "floor-02": Arrangement("the-creep", 48, 24, 125, 3600, .62, -25, (
        RoomTone("bowed_string", 5.9, -.66, 190, 1700, -.26, -37),
        RoomTone("bowed_string", 16.8, .47, 150, 1240, .29, -35),
    )),
    "floor-03": Arrangement("bleak-terminal", 53, 26, 65, 2800, .58, -24, (
        RoomTone("boiler", 4.5, .76, 80, 510, -.23, -35),
        RoomTone("clank", 15.4, -.54, 95, 640, .36, -36),
    ), loop_overlap=1.5),
    "floor-04": Arrangement("when-the-shadows-gather", 29.5, 28, 145, 7100, .90, -26, (
        RoomTone("pane", 8.5, .74, 490, 3800, .47, -38),
        RoomTone("leaves", 19.7, .77, 470, 2250, -.63, -41),
    ), loop_overlap=3.0),
    "floor-05": Arrangement("dark-cavern-ambient", 45.4, 27, 55, 1800, .48, -25, (
        RoomTone("water", 4.6, .69, 105, 520, .32, -40),
        RoomTone("plucked_string", 15.5, .52, 130, 780, -.34, -35),
    ), loop_overlap=2.8),
    "floor-06": Arrangement("fuhuiyolo", 91.2, 24, 115, 5800, .85, -26, (
        RoomTone("plucked_string", 2.8, 1.28, 330, 3500, -.38, -37),
        RoomTone("plucked_string", 14.0, -1.21, 290, 3300, .36, -38),
    ), loop_overlap=3.0),
    "floor-07": Arrangement("emptycity-background-music", 56, 27, 128, 5800, .88, -25, (
        RoomTone("wind", 6.0, .85, 360, 1850, -.61, -36),
        RoomTone("wind", 17.2, .64, 245, 1600, .62, -37),
    ), loop_overlap=3.0),
    "floor-08": Arrangement("ambient-horror-track-01", 20.5, 24, 61, 3450, .58, -24, (
        RoomTone("gate_metal", 4.7, -.52, 116, 860, -.4, -35),
        RoomTone("bowed_string", 16.0, -.57, 110, 1500, .44, -35),
    ), loop_overlap=2.5),
}

CONTEXTS = {
    "outdoors": Arrangement("night-of-the-streets-horrorsuspense", 68.5, 22, 185, 7200, .92, -25, (
        RoomTone("leaves", 6.0, .86, 460, 3100, .52, -38),
        RoomTone("wind", 14.3, .92, 250, 1610, -.49, -37),
    ), loop_overlap=3.0),
    "safe": Arrangement("safe-space-0", 64.8, 21.6, 90, 7200, .75, -24.5, loop_overlap=2.4),
    "combat": Arrangement("doom-in-the-morning", 77.4, 18, 83, 3700, .68, -22, loop_overlap=1.5),
    "ambush": Arrangement("horror-loop", 158.7, 2.8, 151, 4700, .81, -20.5, (
        RoomTone("gate_metal", .035, .73, 198, 1870, .29, -25),
    ), loop_overlap=0),
    "wounded": Arrangement("a-lurking-evil-horror-ambience", 47.15, 13, 36, 710, .32, -25, (
        RoomTone("breath", 3.4, .76, 130, 870, -.15, -34),
        RoomTone("breath", 9.9, .63, 117, 820, .16, -35),
    ), loop_overlap=1.5),
    "gravity": Arrangement("menacing-otherworld", 104.5, 17, 58, 2400, .88, -23.5, (
        RoomTone("gate_metal", 4.2, -.51, 125, 1220, .43, -36),
        RoomTone("bowed_string", 11.6, -.48, 100, 1450, -.33, -35),
    ), loop_overlap=2.0),
    "trap": Arrangement("paranoid-truth", 87.6, 1.8, 161, 3090, .52, -23, (
        RoomTone("catch", .04, 1.32, 235, 3150, -.10, -26),
        RoomTone("plucked_string", .31, .87, 255, 2150, .14, -30),
    ), loop_overlap=0),
}


def frames(seconds):
    return round(seconds * RATE)


def decode(path, channels=2):
    data = subprocess.run(
        ["ffmpeg", "-nostdin", "-v", "error", "-i", str(path), "-vn", "-f", "f32le",
         "-ar", str(RATE), "-ac", str(channels), "-"],
        check=True, stdout=subprocess.PIPE,
    ).stdout
    return np.frombuffer(data, dtype="<f4").astype(float).reshape(-1, channels)


def rms(samples):
    return np.sqrt(np.mean(np.square(samples)))


def db(amplitude):
    return float(20 * np.log10(max(amplitude, 1e-12)))


def level(samples, rms_db, peak_db):
    samples = samples - np.mean(samples, axis=0)
    samples *= 10 ** (rms_db / 20) / max(rms(samples), 1e-9)
    # A linked soft knee catches occasional peaks without lowering the full edit.
    ceiling = 10 ** (peak_db / 20)
    knee = .56 * ceiling
    span = ceiling - knee
    peak = np.max(np.abs(samples), axis=1)
    above = peak > knee
    compressed = knee + span * np.tanh((peak[above] - knee) / span)
    samples[above] *= (compressed / peak[above])[:, None]
    return samples


def band(samples, low, high):
    sos = signal.butter(2, (low, high), btype="bandpass", fs=RATE, output="sos")
    return signal.sosfiltfilt(sos, samples, axis=0)


def taper(samples, attack, release):
    # A sine-squared taper has zero slope at both ends.
    samples[:frames(attack)] *= np.sin(np.linspace(0, np.pi / 2, frames(attack)))[:, None] ** 2
    samples[-frames(release):] *= np.sin(np.linspace(np.pi / 2, 0, frames(release)))[:, None] ** 2


def excerpt(track, start, duration):
    count = frames(duration)
    if len(track) < count:
        raise ValueError(f"{len(track) / RATE:.2f} s source is too short for a {duration:.2f} s edit")
    first = min(frames(start), len(track) - count)
    return track[first:first + count], first / RATE


def add_room_tone(result, tone):
    source = ROOT / "audio/foley/sources" / f"{tone.source}.flac"
    raw = decode(source, 1)
    if tone.speed < 0:
        raw = raw[::-1]
    count = min(frames(3.2), int(len(raw) / abs(tone.speed)), len(result) - frames(tone.time))
    indices = np.arange(count) * abs(tone.speed)
    raw = np.interp(indices, np.arange(len(raw)), raw[:, 0]).reshape(-1, 1)
    processed = band(raw, tone.low, tone.high)
    taper(processed, min(.22, count / RATE / 4), min(.70, count / RATE / 2))
    angle = (tone.pan + 1) * np.pi / 4
    first = frames(tone.time)
    result[first:first + count] += level(processed, tone.rms_db, -16) * np.array(
        [np.cos(angle), np.sin(angle)]
    )


def arrange(idea):
    path = OUT / "sources" / f"{idea.track}.opus"
    raw, start = excerpt(decode(path), idea.start, idea.duration + idea.loop_overlap)
    edited = band(raw, idea.low, idea.high)
    centre = edited.mean(axis=1, keepdims=True)
    edited = centre + idea.width * (edited - centre)
    count = frames(idea.duration)
    overlap = frames(idea.loop_overlap)
    if overlap:
        # Start inside the edit. The last sample blends into the source
        # immediately before the first sample, so the join is continuous.
        angle = np.linspace(0, np.pi / 2, overlap)[:, None]
        blend = edited[count:] * np.cos(angle) + edited[:overlap] * np.sin(angle)
        edited = np.concatenate((edited[overlap:count], blend))
    else:
        taper(edited, .024, .62)
    edited = level(edited, idea.rms_db, -9 if overlap else -6)
    for tone in idea.room_tones:
        add_room_tone(edited, tone)
    if overlap:
        # Keep the compressed packet join quiet. The independently playing
        # environment bed fills this short taper in the score.
        guard = frames(.005)
        edited[:guard] = 0
        edited[-guard:] = 0
        taper(edited[guard:-guard], .020, .020)
    else:
        # Leave the stinger sample endpoints silent even after adding details.
        taper(edited, .004, .028)
    if np.max(np.abs(edited)) >= .65 or not np.isfinite(edited).all():
        raise ValueError(f"Unusable peak or samples in {idea.track}")
    return edited, start, path


def ogg_packets(data):
    """Read the single Ogg logical stream generated by FFmpeg."""
    offset = 0
    packet = bytearray()
    while offset < len(data):
        if data[offset:offset + 5] != b"OggS\0" or offset + 27 > len(data):
            raise ValueError("Invalid Ogg page")
        segments = data[offset + 26]
        table = data[offset + 27:offset + 27 + segments]
        offset += 27 + segments
        if len(table) != segments or offset + sum(table) > len(data):
            raise ValueError("Truncated Ogg page")
        for size in table:
            packet.extend(data[offset:offset + size])
            offset += size
            if size < 255:
                yield bytes(packet)
                packet.clear()
    if packet:
        raise ValueError("Truncated Ogg packet")


def pack_score(samples, repeat):
    # The cyclic neighbourhood keeps the Opus start and end filters from
    # pulling a loop's boundary towards zero. The decoder trims it on playback.
    before = frames(.010) if repeat else 0
    pcm = np.concatenate((samples[-before:], samples, samples[:before])) if before else samples
    ogg = subprocess.run(
        ["ffmpeg", "-nostdin", "-v", "error", "-f", "f32le", "-ar", str(RATE), "-ac", "2",
         "-i", "-", "-c:a", "libopus", "-application", "audio", "-b:a", str(BITRATE),
         "-vbr", "on", "-frame_duration", "20", "-fflags", "+bitexact", "-f", "ogg", "-"],
        input=pcm.astype("<f4").tobytes(), stdout=subprocess.PIPE, check=True,
    ).stdout
    header, tags, *packets = ogg_packets(ogg)
    if header[:10] != b"OpusHead\x01\x02" or not tags.startswith(b"OpusTags"):
        raise ValueError("Expected stereo Ogg Opus headers")
    preskip = struct.unpack_from("<H", header, 10)[0] + before
    timed = len(samples) + preskip
    needed = (timed + PACKET_FRAMES - 1) // PACKET_FRAMES
    if preskip >= PACKET_FRAMES or len(packets) < needed:
        raise ValueError("MOP1 frame count does not match the Opus packets")
    result = bytearray(struct.pack("<4sII", b"MOP1", len(samples), preskip))
    for packet in packets[:needed]:
        if not 0 < len(packet) <= 1275:
            raise ValueError("Invalid Opus packet length")
        result.extend(struct.pack("<H", len(packet)))
        result.extend(packet)

    raw = subprocess.run(
        ["ffmpeg", "-nostdin", "-v", "error", "-c:a", "libopus", "-f", "ogg", "-i", "-",
         "-f", "f32le", "-"],
        input=ogg, stdout=subprocess.PIPE, check=True,
    ).stdout
    decoded = np.frombuffer(raw, dtype="<f4").reshape(-1, 2)
    if len(decoded) != len(pcm):
        raise ValueError("Opus round-trip sample count does not match input")
    return result, preskip, decoded[before:before + len(samples)]


def tile(samples, count):
    reps = (count + len(samples) - 1) // len(samples)
    return np.tile(samples, (reps, 1))[:count]


def automation(length, start, end, fade_in, fade_out):
    clock = np.arange(length) / RATE
    fade = np.minimum((clock - start) / fade_in, (end - clock) / fade_out)
    return np.sin(np.clip(fade, 0, 1) * np.pi / 2)[:, None] ** 2


# The reel demonstrates the stage blend. These timings do not drive gameplay.
DEMO = (
    (("safe", 0, 5.3),),
    (("trap", 4, 5.8), ("combat", 5.8, 11)),
    (("combat", 3.9, 10.1),),
    (("outdoors", 3.5, 12), ("ambush", 7.4, 10.2), ("combat", 8.3, 12)),
    (("wounded", 3.2, 8.4), ("safe", 8.2, 12)),
    (("gravity", 4.9, 11),),
    (("outdoors", 3.1, 12), ("wounded", 7.1, 11.7)),
    (("gravity", 2.5, 8.5), ("trap", 7.7, 9.5), ("combat", 8.5, 12)),
)


# Environment beds used by the native dungeon in floor order.
DEMO_STUDIES = ("05_velvet", "04_glaze", "04_glaze", "03_orchard",
                "01_caisson", "02_meridian", "02_meridian", "06_carbon")
DEMO_AMBIENCE = ROOT / "prototypes/sfx_redesign/environments_and_studies/wav"
DEMO_GAINS = {
    # DungeonMixer targets before per-frame foreground ducking.
    "outdoors": (.42, .66),
    "safe": (.23, .60),
    "combat": (.30, .80),
    "gravity": (.36, .70),
}


def stage_demo(mixes):
    previews = []
    for floor, name in enumerate(FLOORS):
        length = frames(12)
        study = DEMO_STUDIES[floor]
        background = tile(decode(DEMO_AMBIENCE / f"bed_{study}.wav", 1), length) * .36
        (accent,) = DEMO_AMBIENCE.glob(f"arch_{study}_*.wav")
        architecture = decode(accent, 1)
        accent_start = frames(4)
        architecture = architecture[:length - accent_start]
        background[accent_start:accent_start + len(architecture)] += architecture * .24
        dry_score = tile(mixes[name], length)
        score_gain = np.full((length, 1), .70)
        ducking = np.ones_like(score_gain)
        stages = np.zeros_like(dry_score)
        accents = np.zeros_like(dry_score)
        for stage, start, end in DEMO[floor]:
            sound = mixes[stage]
            if not CONTEXTS[stage].loop_overlap:
                offset = frames(start)
                count = min(len(sound), length - offset)
                accents[offset:offset + count] += sound[:count] * .80
                continue
            rise = .4 if stage == "combat" else 1.2
            amount = automation(length, start, end, rise, 1.2)
            playing = np.roll(tile(sound, 2 * length), frames(start), axis=0)[:length]
            if stage == "wounded":
                ducking -= amount * .25
                accents += playing * amount * .62
                continue
            floor_gain, stage_gain = DEMO_GAINS[stage]
            score_gain += (floor_gain - score_gain) * amount
            stages = stages * (1 - amount) + playing * amount * stage_gain
        edit = (dry_score * score_gain + stages) * ducking + accents + background
        taper(edit, .18, .28)
        previews.append(edit)
    # Review gain a fixed +4 dB over the rendered balance for A/B listening.
    return np.concatenate(previews) * 10 ** (4 / 20)


def write_review(samples):
    subprocess.run(
        ["ffmpeg", "-nostdin", "-v", "error", "-y", "-f", "f32le", "-ar", str(RATE),
         "-ac", "2", "-i", "-", "-c:a", "libopus", "-b:a", "112k", "-fflags", "+bitexact",
         "-metadata", "title=Vesper Ossuary dungeon soundstages", str(REEL)],
        input=samples.astype("<f4").tobytes(), check=True,
    )


def main():
    (OUT / "score").mkdir(parents=True, exist_ok=True)
    rendered = {}
    manifest = {}
    for key, idea in (FLOORS | CONTEXTS).items():
        samples, start, source = arrange(idea)
        repeat = bool(idea.loop_overlap)
        packed, preskip, decoded = pack_score(samples, repeat)
        seam = np.max(np.abs(decoded[-1] - decoded[0]))
        if repeat and seam > min(.001, np.quantile(np.abs(np.diff(decoded, axis=0)), .999)):
            raise ValueError(f"Discontinuous decoded loop seam in {key}")
        if not np.isfinite(decoded).all() or np.max(np.abs(decoded)) >= 1:
            raise ValueError(f"Invalid decoded samples in {key}")
        target = OUT / "score" / f"{key}.mop"
        target.write_bytes(packed)
        rendered[key] = decoded
        manifest[key] = {
            "music_source": source.relative_to(OUT).as_posix(),
            "music_start_seconds": round(start, 5),
            "room_tones": sorted({
                f"audio/foley/sources/{tone.source}.flac" for tone in idea.room_tones
            }),
            "file": target.relative_to(OUT).as_posix(),
            "loop": repeat,
            "loop_overlap_seconds": idea.loop_overlap,
            "duration_seconds": idea.duration,
            "decoded_frames": len(decoded),
            "preskip_frames": preskip,
            "rms_dbfs": round(db(rms(decoded)), 2),
            "peak_dbfs": round(db(np.max(np.abs(decoded))), 2),
            "compression_residual_dbfs": round(db(rms(samples - decoded)), 2),
            "decoded_join_step_dbfs": round(db(seam), 2) if repeat else None,
            "sha256": hashlib.sha256(packed).hexdigest(),
        }
    document = {
        "sample_rate": RATE, "channels": 2, "format": "MOP1",
        "codec": "Opus", "packet_frames": PACKET_FRAMES, "target_bitrate": BITRATE, "cues": manifest,
    }
    (OUT / "mixes.json").write_text(json.dumps(document, indent=2) + "\n")
    write_review(stage_demo(rendered))


if __name__ == "__main__":
    main()
