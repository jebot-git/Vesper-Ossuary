"""Stage the cooked dungeon, shared by the three native OpenXR hosts."""
import argparse
import json
from pathlib import Path
from shutil import copy2

ROOT = Path(__file__).resolve().parents[1]
ASSETS = {
    "player": "rig.json arm-skins.bin controls-models.bin weapon-motion.bin field-manual.pdf",
    "dungeon": "denizen-motion.bin",
    "combat": "anatomy.json attacks.json balance.json player-weapons.json",
    "armour": "catalog.json",
    "review": "catalog.json",
    "effects": "combat.json player.json retro-vfx.bin retro-flipbooks.png",
    "textures": "ward_detail.png armour_detail.png player_skin.png player_skin_orm.png trail_sack_detail.png trail_sack_orm.png ward_orm.png dungeon_detail.png dungeon_emission.png pistol_detail.png pistol_orm.png",
    "audio": "ward_bell.wav README.md",
    "audio/combat": "index.json cue-sources.json README.md",
    "audio/foley": "cue-sources.json README.md",
    "audio/foley/sources": "README.md LICENSE-Conner.txt",
}


def stage(destination, engine, include_hd=False):
    assets=dict(ASSETS)
    if include_hd:
        assets.update({"hd":"manifest.json", "hd/player":"controls-models.bin weapon-motion.bin",
                       "hd/dungeon":"denizen-motion.bin"})
    for directory, names in assets.items():
        for name in names.split():
            source = ROOT / directory / name
            target = destination / directory / name
            target.parent.mkdir(parents=True, exist_ok=True)
            copy2(source, target)
    for folder in ("combat", "foley"):
        for source in (ROOT / "audio" / folder).rglob("*.wav"):
            target = destination / source.relative_to(ROOT)
            target.parent.mkdir(parents=True, exist_ok=True)
            copy2(source, target)
    redesign = Path("prototypes/sfx_redesign")
    credits = redesign / "sources/CREDITS.json"
    (destination / credits.parent).mkdir(parents=True, exist_ok=True)
    copy2(ROOT / credits, destination / credits)
    for bank in ("combat_weapons", "enemies_and_horror", "foley_and_items", "environments_and_studies"):
        folder = redesign / bank
        manifest = json.loads((ROOT / folder / "manifest.json").read_text())
        (destination / folder / "wav").mkdir(parents=True, exist_ok=True)
        for name in ("manifest.json", "cue-sources.json"):
            copy2(ROOT / folder / name, destination / folder / name)
        for cue in manifest["cues"]:
            wav = Path(cue["wav"])
            if wav.parent != Path("wav") or wav.suffix != ".wav":
                raise ValueError(f"Invalid sound effect path in {bank}: {wav}")
            copy2(ROOT / folder / wav, destination / folder / wav)
    # Source recordings are kept separately; ship only the playlist and its
    # explicitly named runtime WAVs, never private source/download metadata.
    playlist = ROOT / "audio/rhythm/playlist.json"
    if playlist.is_file():
        data = json.loads(playlist.read_text())
        for relative in ["audio/rhythm/playlist.json", *(track["audio"] for track in data["tracks"] if track.get("audio_present", True))]:
            source = (ROOT / relative).resolve()
            if not source.is_relative_to((ROOT / "audio/rhythm").resolve()) or not source.is_file():
                raise ValueError(f"Invalid rhythm asset: {relative}")
            target = destination / source.relative_to(ROOT)
            target.parent.mkdir(parents=True, exist_ok=True)
            copy2(source, target)
    licenses = destination / "licenses"
    licenses.mkdir(exist_ok=True)
    for name in ("jplspatial", "libmysofa", "zlib", "json"):
        copy2(engine / "licenses" / (name + ".txt"), licenses)
    copy2(engine / "data/hrtf/LICENSE.txt", licenses / "hrtf.txt")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path)
    parser.add_argument("--engine", type=Path, default=ROOT.parent / "Mecha-Hack-XR")
    parser.add_argument("--include-hd", action="store_true", help="Include the optional HD graphics pack")
    args = parser.parse_args()
    stage(args.destination.resolve(), args.engine.resolve(), args.include_hd)
