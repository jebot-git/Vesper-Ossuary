"""Render the mixed-loadout encounter and sample its soundtrack at the native playhead."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile
import wave

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]


def write_soundtrack(rows, audio):
    song = rows[0][1]
    if not song or any(row[1] != song for row in rows):
        raise ValueError("Preview requires the opening track")
    playback = np.array([[int(i) / 60, float(p), float(g)] for i, _, p, g in rows])
    with wave.open(str(ROOT / song), "rb") as reader:
        rate = reader.getframerate()
        if reader.getnchannels() != 2 or reader.getsampwidth() != 2:
            raise ValueError("Expected stereo PCM16 runtime music")
        samples = np.frombuffer(reader.readframes(int(rate*playback[-1, 1])+2),
                                dtype="<i2").reshape(-1, 2)
    length = round(playback[-1, 0]*rate)
    real = np.arange(length)/rate
    cursor = np.interp(real, playback[:, 0], playback[:, 1])*rate
    gain = np.interp(real, playback[:, 0], playback[:, 2])
    pcm = np.stack([gain*np.interp(cursor, np.arange(len(samples)), channel)
                    for channel in samples.T], axis=1).astype("<i2")
    with wave.open(str(audio), "wb") as writer:
        writer.setparams((2, 2, rate, 0, "NONE", "not compressed"))
        writer.writeframes(pcm.tobytes())


def render(executable, output):
    with tempfile.TemporaryDirectory() as tmp:
        frames = Path(tmp)
        subprocess.run([executable, "--root", ROOT, "--asset-mode", "standard",
                        "--preview-combat", "rhythm", "--preview", frames], check=True,
                       env={**os.environ, "SDL_VIDEODRIVER": "offscreen"})
        rows = [line.split("\t") for line in (frames / "transport.tsv").read_text().splitlines()]
        audio = frames / "soundtrack.wav"
        write_soundtrack(rows, audio)
        for i in range(0, int(rows[-1][0]), 3):
            (frames / f"video-{i//3:04d}.png").symlink_to(frames / f"{i}.png")
        width, height = 640, 480
        sheet = Image.new("RGB", (3*width+8, height), "#181719")
        for column, tick in enumerate((192, 210, 300)):
            with Image.open(frames / f"{tick}.png") as source:
                sheet.paste(source.resize((width, height), Image.Resampling.LANCZOS),
                            (column*(width+4), 0))
        sheet.save(output.with_suffix(".jpg"), quality=92)
        subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-framerate", "20", "-i",
                        frames / "video-%04d.png", "-i", audio, "-c:v", "libx264", "-crf", "20",
                        "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "160k", "-shortest",
                        "-movflags", "+faststart", output], check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--executable", type=Path, default=ROOT/"build/dungeon_xr")
    parser.add_argument("--output", type=Path, default=ROOT/"review/rhythm-combat.mp4")
    args = parser.parse_args()
    render(args.executable.resolve(), args.output)
