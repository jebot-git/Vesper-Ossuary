"""curate_corpus.py — Extract local CC0/MIT audio archives & download fresh CC0 BigSoundBank recordings.

Outputs:
  - prototypes/sfx_redesign/sources/stems/*.wav  (48 kHz mono PCM16)
  - prototypes/sfx_redesign/sources/irs/*.wav    (48 kHz mono PCM16 measured acoustic IRs)
  - prototypes/sfx_redesign/sources/raw_cc0/*.mp3 (archived fresh CC0 masters)
  - prototypes/sfx_redesign/sources/CREDITS.json (provenance, license, URL, SHA-256)
"""

from __future__ import annotations

import hashlib
import json
import subprocess
import urllib.request
import wave
from pathlib import Path

import numpy as np

REPO = Path(__file__).resolve().parents[3]
SRC_DIR = Path(__file__).resolve().parent
STEMS_DIR = SRC_DIR / "stems"
IRS_DIR = SRC_DIR / "irs"
RAW_DIR = SRC_DIR / "raw_cc0"

SR = 48000

FRESH_BSB = [
    ("bsb_blade_scrape", "0833", "sharpening-knife-against-knife-s0833.html", "Joseph Sardin (BigSoundBank)", "Sharpening knife against knife", "metal_blade"),
    ("bsb_knife_ping", "2574", "knife-blade-1-s2574.html", "Joseph Sardin (BigSoundBank)", "Knife blade #1", "metal_blade"),
    ("bsb_iron_chain", "0360", "medium-chain-1-s0360.html", "Joseph Sardin (BigSoundBank)", "Medium iron chain #1", "metal_chain"),
    ("bsb_glass_shatter", "1121", "broken-christmas-ball-1-s1121.html", "Joseph Sardin (BigSoundBank)", "Broken glass ornament #1 (porcelain/glass shatter)", "glass_ceramic"),
    ("bsb_bottle_clink", "0487", "bottle-clink-s0487.html", "Joseph Sardin (BigSoundBank)", "Bottle clink (glass/ceramic tap)", "glass_ceramic"),
    ("bsb_mud_squelch", "0495", "steps-in-the-mud-s0495.html", "Joseph Sardin (BigSoundBank)", "Steps in the mud (wet flesh/squelch)", "organic_wet"),
    ("bsb_steam_hiss", "0227", "hiss-of-steam-train-1-s0227.html", "Joseph Sardin (BigSoundBank)", "Hiss of steam train #1 (pressure vent)", "steam_air"),
    ("bsb_barn_creak", "0539", "creaking-barn-door-s0539.html", "Joseph Sardin (BigSoundBank)", "Creaking barn door (wood/hinge)", "wood_door"),
    ("bsb_twig_snap", "1299", "broken-twigs-1-s1299.html", "Joseph Sardin (BigSoundBank)", "Broken twigs #1 (bone/wood fracture)", "bone_wood"),
    ("bsb_barn_lock", "1540", "barn-lock-locking-s1540.html", "Joseph Sardin (BigSoundBank)", "Barn lock locking (iron latch/mechanism)", "metal_mech"),
    ("bsb_paper_rustle", "1220", "ball-paper-1-s1220.html", "Joseph Sardin (BigSoundBank)", "Crumpled paper #1 (parchment/carbon sheet)", "paper_cloth"),
    ("bsb_gong_strike", "1483", "gong-strong-1-s1483.html", "Joseph Sardin (BigSoundBank)", "Gong strong #1 (dark bronze resonance)", "bell_gong"),
]

LOCAL_FOLEY_META = {
    "boiler": ("Joseph Sardin (BigSoundBank s2751)", "CC0", "https://bigsoundbank.com/boiler-at-the-geofon-s2751.html", "ambience_machinery"),
    "boot": ("Jan Schupke / Vehicle (Tinysized SFX)", "CC0", "https://opengameart.org/content/fantasy-sound-effects-tinysized-sfx", "footstep_leather"),
    "bowed_string": ("Joseph Sardin (BigSoundBank s1559)", "CC0", "https://bigsoundbank.com/violin-4-string-beginner-1-s1559.html", "acoustic_string"),
    "breath": ("BigSoundBank s1103", "CC0", "https://bigsoundbank.com/breathless-man-s1103.html", "vocal_breath"),
    "brush": ("Jan Schupke / Vehicle (Tinysized SFX)", "CC0", "https://opengameart.org/content/fantasy-sound-effects-tinysized-sfx", "cloth_air"),
    "catch": ("Joseph Sardin (BigSoundBank s1824)", "CC0", "https://bigsoundbank.com/ratchet-tensioner-s1824.html", "metal_mech"),
    "clank": ("Brian MacIntosh (Mechanical Sounds)", "CC0", "https://opengameart.org/content/mechanical-sounds", "metal_impact"),
    "drips": ("hoshisato (Freesound 853565)", "CC0", "https://freesound.org/people/hoshisato/sounds/853565/", "water"),
    "effort": ("BigSoundBank s1103", "CC0", "https://bigsoundbank.com/breathless-man-s1103.html", "vocal_breath"),
    "fire": ("Joseph Sardin (BigSoundBank s2855)", "CC0", "https://bigsoundbank.com/fireplace-3-s2855.html", "fire"),
    "flue": ("Joseph Sardin (BigSoundBank s1161)", "CC0", "https://bigsoundbank.com/chimney-of-smoke-that-cools-s1161.html", "ambience_machinery"),
    "gate_metal": ("Joseph Sardin (BigSoundBank s2359)", "CC0", "https://bigsoundbank.com/grinding-metal-barrier-closure-2-s2359.html", "metal_scrape"),
    "grit1": ("Joseph Sardin (BigSoundBank s0510)", "CC0", "https://bigsoundbank.com/steps-on-gravels-s0510.html", "footstep_gravel"),
    "grit2": ("Joseph Sardin (BigSoundBank s0510)", "CC0", "https://bigsoundbank.com/steps-on-gravels-s0510.html", "footstep_gravel"),
    "grit3": ("Joseph Sardin (BigSoundBank s0510)", "CC0", "https://bigsoundbank.com/steps-on-gravels-s0510.html", "footstep_gravel"),
    "hammer": ("Jan Schupke / Vehicle (Tinysized SFX)", "CC0", "https://opengameart.org/content/fantasy-sound-effects-tinysized-sfx", "metal_impact"),
    "hide": ("Jan Schupke / Vehicle (Tinysized SFX)", "CC0", "https://opengameart.org/content/fantasy-sound-effects-tinysized-sfx", "leather"),
    "leaves": ("Anya_Media (Freesound 523389)", "CC0", "https://freesound.org/people/Anya_Media/sounds/523389/", "nature_cloth"),
    "pane": ("Joseph Sardin (BigSoundBank s0618)", "CC0", "https://bigsoundbank.com/toc-toc-on-car-window-s0618.html", "glass_ceramic"),
    "plucked_string": ("faeli83 (BigSoundBank s0725)", "CC0", "https://bigsoundbank.com/instrument-string-s0725.html", "acoustic_string"),
    "rain": ("SignatureSoundsOrg (Freesound 869851)", "CC0", "https://freesound.org/people/SignatureSoundsOrg/sounds/869851/", "water"),
    "thud": ("Brian MacIntosh (Metal Impact Sounds)", "CC0", "https://opengameart.org/content/metal-impact-sounds", "impact_blunt"),
    "thunder": ("Joseph Sardin & Axeline T. (BigSoundBank s3113)", "CC0", "https://bigsoundbank.com/thunder-2-s3113.html", "thunder_rumble"),
    "water": ("Salome Lubczanski (Freesound 733812)", "CC0", "https://freesound.org/people/Salom%C3%A9_Lubczanski/sounds/733812/", "water"),
    "wind": ("Joseph Sardin (BigSoundBank s0155)", "CC0", "https://bigsoundbank.com/whistling-of-the-wind-2-s0155.html", "wind"),
}


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def ffmpeg_to_wav48(src: Path, dst: Path, max_dur_s: float | None = None) -> float:
    dst.parent.mkdir(parents=True, exist_ok=True)
    cmd = ["ffmpeg", "-y", "-hide_banner", "-loglevel", "error", "-i", str(src)]
    if max_dur_s is not None:
        cmd += ["-t", f"{max_dur_s:.3f}"]
    cmd += ["-ac", "1", "-ar", str(SR), "-c:a", "pcm_s16le", str(dst)]
    subprocess.run(cmd, check=True)
    with wave.open(str(dst), "rb") as w:
        return round(w.getnframes() / float(w.getframerate()), 3)


def write_wav48_from_float(sig: np.ndarray, dst: Path) -> float:
    dst.parent.mkdir(parents=True, exist_ok=True)
    sig = np.asarray(sig, dtype=np.float64)
    sig = sig - np.mean(sig)
    peak = float(np.max(np.abs(sig))) if sig.size else 0.0
    if peak > 0.99:
        sig = sig * (0.98 / peak)
    pcm = np.clip(np.round(sig * 32767.0), -32768, 32767).astype("<i2")
    with wave.open(str(dst), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(pcm.tobytes())
    return round(len(pcm) / float(SR), 3)


def resample_linear(sig: np.ndarray, src_sr: int, dst_sr: int) -> np.ndarray:
    if src_sr == dst_sr:
        return sig.astype(np.float64)
    n_out = max(1, int(round(len(sig) * dst_sr / float(src_sr))))
    x_old = np.linspace(0.0, 1.0, len(sig), endpoint=False)
    x_new = np.linspace(0.0, 1.0, n_out, endpoint=False)
    return np.interp(x_new, x_old, sig.astype(np.float64))


def main() -> None:
    STEMS_DIR.mkdir(parents=True, exist_ok=True)
    IRS_DIR.mkdir(parents=True, exist_ok=True)
    RAW_DIR.mkdir(parents=True, exist_ok=True)

    credits = {
        "sample_rate_hz": SR,
        "channels": 1,
        "format": "PCM16 WAV",
        "stems": [],
        "impulse_responses": [],
    }

    # 1. Local foley FLACs & IRs
    foley_dir = REPO / "audio/foley/sources"
    for name, (author, lic, url, cat) in sorted(LOCAL_FOLEY_META.items()):
        src = foley_dir / f"{name}.flac"
        if not src.exists():
            continue
        dst = STEMS_DIR / f"{name}.wav"
        dur = ffmpeg_to_wav48(src, dst)
        credits["stems"].append(
            {
                "name": name,
                "file": f"stems/{name}.wav",
                "origin": "local_archive",
                "source_file": str(src.relative_to(REPO)),
                "author": author,
                "license": lic,
                "url": url,
                "category": cat,
                "duration_s": dur,
                "sha256": sha256_file(dst),
            }
        )

    for ir_name in ("yard_ir", "vault_ir", "cage_ir"):
        src = foley_dir / f"{ir_name}.flac"
        if not src.exists():
            continue
        dst = IRS_DIR / f"{ir_name}.wav"
        dur = ffmpeg_to_wav48(src, dst)
        credits["impulse_responses"].append(
            {
                "name": ir_name,
                "file": f"irs/{ir_name}.wav",
                "origin": "local_archive",
                "source_file": str(src.relative_to(REPO)),
                "author": "Conner (Pinned IR Library)",
                "license": "MIT",
                "url": "https://github.com/johnmatter/ir-library/tree/07cbb6f8779a4a448d02355c355f0cef8916b78d",
                "duration_s": dur,
                "sha256": sha256_file(dst),
            }
        )

    # 2. Local church bells
    for name, fname, author, url in (
        ("church_bell_kgeshev", "church-bell-kgeshev.mp3", "kgeshev (Freesound)", "audio/sources/church-bell-kgeshev.mp3"),
        ("church_bell_sardin", "church-bell-sardin.flac", "Joseph Sardin (BigSoundBank)", "audio/sources/church-bell-sardin.flac"),
    ):
        src = REPO / "audio/sources" / fname
        if src.exists():
            dst = STEMS_DIR / f"{name}.wav"
            dur = ffmpeg_to_wav48(src, dst, max_dur_s=8.0)
            credits["stems"].append(
                {
                    "name": name,
                    "file": f"stems/{name}.wav",
                    "origin": "local_archive",
                    "source_file": str(src.relative_to(REPO)),
                    "author": author,
                    "license": "CC0",
                    "url": url,
                    "category": "bell_gong",
                    "duration_s": dur,
                    "sha256": sha256_file(dst),
                }
            )

    # 3. Local combat foley.npz (32 kHz mono PCM -> 48 kHz mono WAV)
    npz_path = REPO / "audio/combat/foley.npz"
    if npz_path.exists():
        data = np.load(npz_path)
        for key in sorted(data.files):
            clean = "cmb_" + key.replace("-", "_")
            arr = data[key]
            sig = arr.astype(np.float64) / 32768.0 if np.issubdtype(arr.dtype, np.integer) else arr.astype(np.float64)
            sig48 = resample_linear(sig, 32000, SR)
            dst = STEMS_DIR / f"{clean}.wav"
            dur = write_wav48_from_float(sig48, dst)
            credits["stems"].append(
                {
                    "name": clean,
                    "file": f"stems/{clean}.wav",
                    "origin": "local_foley_npz",
                    "source_file": f"audio/combat/foley.npz:{key}",
                    "author": "Vesper / Mecha CC0 archive (see audio/combat/README.md)",
                    "license": "CC0",
                    "url": "audio/combat/README.md",
                    "category": "combat_foley",
                    "duration_s": dur,
                    "sha256": sha256_file(dst),
                }
            )

    # 4. Fresh CC0 downloads from BigSoundBank (48 kHz real recordings)
    downloaded_ok = 0
    for stem_name, sid, slug, author, title, cat in FRESH_BSB:
        mp3_url = f"https://bigsoundbank.com/UPLOAD/mp3/{sid}.mp3"
        page_url = f"https://bigsoundbank.com/{slug}"
        raw_path = RAW_DIR / f"{stem_name}_{sid}.mp3"
        try:
            if not raw_path.exists():
                req = urllib.request.Request(mp3_url, headers={"User-Agent": "Mozilla/5.0"})
                blob = urllib.request.urlopen(req, timeout=15).read()
                if len(blob) < 1024:
                    raise ValueError(f"Too small ({len(blob)} bytes)")
                raw_path.write_bytes(blob)
            # Verify via ffprobe & transcode to 48 kHz mono WAV (cap at 12s to keep repo lean)
            dst = STEMS_DIR / f"{stem_name}.wav"
            dur = ffmpeg_to_wav48(raw_path, dst, max_dur_s=12.0)
            downloaded_ok += 1
            credits["stems"].append(
                {
                    "name": stem_name,
                    "file": f"stems/{stem_name}.wav",
                    "origin": "downloaded_cc0",
                    "title": title,
                    "author": author,
                    "license": "CC0",
                    "url": page_url,
                    "download_url": mp3_url,
                    "raw_sha256": sha256_file(raw_path),
                    "category": cat,
                    "duration_s": dur,
                    "sha256": sha256_file(dst),
                }
            )
            print(f"  [CC0 OK] {stem_name} (s{sid}, {dur:.2f}s)")
        except Exception as e:
            print(f"  [CC0 SKIP] {stem_name} (s{sid}): {e}")

    credits["summary"] = {
        "total_stems": len(credits["stems"]),
        "local_stems": sum(1 for s in credits["stems"] if s["origin"] != "downloaded_cc0"),
        "downloaded_cc0_stems": downloaded_ok,
        "impulse_responses": len(credits["impulse_responses"]),
    }
    (SRC_DIR / "CREDITS.json").write_text(json.dumps(credits, indent=2) + "\n", encoding="utf-8")
    print("=== CORPUS CURATION COMPLETE ===", json.dumps(credits["summary"]))


if __name__ == "__main__":
    main()
