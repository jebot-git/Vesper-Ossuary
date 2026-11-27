"""Stage the cooked dungeon, shared by the three native OpenXR hosts."""
import argparse
from pathlib import Path
from shutil import copy2

ROOT = Path(__file__).resolve().parents[1]
ASSETS = {
    "player": "rig.json arm-skins.bin controls-models.bin",
    "dungeon": "denizen-motion.bin",
    "combat": "anatomy.json attacks.json balance.json player-weapons.json",
    "armour": "catalog.json",
    "review": "catalog.json",
    "effects": "combat.json player.json combat-atlas.png player-atlas.png combat-emission.png player-emission.png",
    "textures": "ward_detail.png armour_detail.png player_skin.png trail_sack_detail.png ward_orm.png dungeon_detail.png",
    "audio": "ward_bell.wav",
    "audio/combat": "index.json README.md",
    "audio/foley/sources": "README.md",
}


def stage(destination, engine):
    for directory, names in ASSETS.items():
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
    licenses = destination / "licenses"
    licenses.mkdir(exist_ok=True)
    for name in ("jplspatial", "libmysofa", "zlib", "json"):
        copy2(engine / "licenses" / (name + ".txt"), licenses)
    copy2(engine / "data/hrtf/LICENSE.txt", licenses / "hrtf.txt")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path)
    parser.add_argument("--engine", type=Path, default=ROOT.parent / "Mecha-Hack-XR")
    args = parser.parse_args()
    stage(args.destination.resolve(), args.engine.resolve())
