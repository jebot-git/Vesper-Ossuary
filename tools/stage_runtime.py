"""Stage the cooked dungeon, shared by the three native OpenXR hosts."""
import argparse
import json
from pathlib import Path
from shutil import copy2

ROOT = Path(__file__).resolve().parents[1]
ASSETS = {
    "player": "rig.json arm-skins.bin psx-arm-skins.bin psx-doppel-parts.json controls-models.bin weapon-motion.bin",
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

# Legacy foley/combat WAVs completely superseded by prototypes/sfx_redesign/
RETIRED_FOLEY_STEMS = {
    "armour_equip", "climb", "descent_complete", "exert", "gate",
    "holster_draw", "holster_seat", "hurt", "inventory_full", "jump",
    "land", "lift_dock", "lift_start", "pack_close", "pack_open",
    "stash", "tallow_on", "thunder", "watch_off", "watch_on",
    "item_mercy_phial_pickup", "item_mercy_phial_drop", "item_salt_purse_drop",
}
RETIRED_COMBAT_CONTACT_STEMS = {
    "counter", "guard", "hit", "intercept", "open", "riposte", "weakpoint",
}


def _retired_legacy_wav(relative: Path) -> bool:
    parts = relative.parts
    stem = relative.stem
    if len(parts) >= 3 and parts[0] == "audio" and parts[1] == "foley":
        if stem in RETIRED_FOLEY_STEMS:
            return True
        if stem.startswith(("district_", "architecture_", "step_")):
            return True
    if len(parts) >= 4 and parts[0] == "audio" and parts[1] == "combat":
        sub = parts[2]
        if sub == "weapon":
            return True
        if sub == "contact" and stem in RETIRED_COMBAT_CONTACT_STEMS:
            return True
        if sub == "enemy" and (
            stem.endswith("-alert") or stem.endswith("-death") or stem.startswith("attack-")
        ):
            return True
    return False


def stage(destination, engine):
    assets=dict(ASSETS)
    for directory, names in assets.items():
        for name in names.split():
            source = ROOT / directory / name
            target = destination / directory / name
            target.parent.mkdir(parents=True, exist_ok=True)
            copy2(source, target)
    for folder in ("combat", "foley"):
        for source in (ROOT / "audio" / folder).rglob("*.wav"):
            rel = source.relative_to(ROOT)
            if _retired_legacy_wav(rel):
                continue
            target = destination / rel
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
    # The native relic weapon loader uses the same package-relative paths in
    # development, Linux/Windows releases and Quest's extracted asset tree.
    relic = Path("prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic")
    manifest_path = ROOT / relic / "manifest.json"
    weapons = json.loads(manifest_path.read_text())["weapons"]
    if len(weapons) != 24 or len({w["slot_id"] for w in weapons}) != 24:
        raise ValueError("Invalid Infirmary Relic roster")
    files = {Path("manifest.json")}
    for weapon in weapons:
        files.add(Path(weapon["model"]))
        files.update(Path(skin) for skin in weapon["skins"])
    for relative in sorted(files):
        if relative.is_absolute() or ".." in relative.parts:
            raise ValueError(f"Invalid Infirmary Relic path: {relative}")
        source = (ROOT / relic / relative).resolve()
        if not source.is_relative_to((ROOT / relic).resolve()) or not source.is_file():
            raise ValueError(f"Invalid Infirmary Relic asset: {relative}")
        target = destination / relic / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        copy2(source, target)
    # PSX dungeon enemies and equipment use the same validated MD3/TGA loader.
    pickup_pack = Path("prototypes/psx_backpack_pickups")
    for package, key in ((Path("prototypes/cc0_enemy_roster_psx"), "enemies"),
                         (pickup_pack, "entries"),
                         (Path("prototypes/psx_props_armour"), "entries")):
        data = json.loads((ROOT / package / "manifest.json").read_text())
        files = {Path("manifest.json")}
        if package == pickup_pack:
            # Keep migrated pickup IDs out of the shipped catalogue if an older
            # source manifest is used for a local build.
            retired = set(json.loads("[" + (ROOT / "combat/retired-pickups.inc").read_text() + "]"))
            entries = [e for e in data[key] if e["id"] not in retired]
            by_id = {e["id"]: e for e in entries}
            for required_id in ("trail_sack", "bullet_pouch", "grimoire", "parchment_map"):
                if required_id not in by_id:
                    raise ValueError(f"Missing required PSX backpack asset in manifest: {required_id}")
            counts = {name: sum(e["category"] == name for e in entries)
                      for name in ("backpack", "pickup", "casket", "round")}
            counts.update(total=len(entries), unique_skins=len({e["skin"] for e in entries}),
                          unique_md3_sha256=len({e["md3_sha256"] for e in entries}))
            data = {k: v for k, v in data.items() if k != "sheets"}
            data.update(entries=entries, counts=counts)
            target_manifest = destination / package / "manifest.json"
            target_manifest.parent.mkdir(parents=True, exist_ok=True)
            target_manifest.write_text(json.dumps(data, indent=2) + "\n")
            files.clear()
        for entry in data[key]:
            files.add(Path(entry["model"]))
            skins = entry.get("skins", [entry["skin"]] if "skin" in entry else [])
            if not skins: raise ValueError(f"Missing PSX skin: {entry['model']}")
            files.update(Path(skin) for skin in skins)
        for relative in files:
            source = (ROOT / package / relative).resolve()
            if relative.is_absolute() or not source.is_relative_to((ROOT / package).resolve()) or not source.is_file():
                raise ValueError(f"Invalid PSX asset: {relative}")
            target = destination / package / relative
            target.parent.mkdir(parents=True, exist_ok=True)
            copy2(source, target)
    # Stage the 16 destructible Saturn/PSX floor decorations (manifest + MD3s + TGA skins).
    decor_pack = Path("prototypes/psx_decorations")
    decor_manifest = ROOT / decor_pack / "manifest.json"
    if not decor_manifest.is_file():
        raise ValueError(f"Missing PSX decorations manifest: {decor_manifest}")
    decor_data = json.loads(decor_manifest.read_text())
    decor_entries = decor_data.get("decorations", decor_data.get("entries", []))
    if len(decor_entries) != 16:
        raise ValueError(f"Expected 16 PSX decorations, found {len(decor_entries)}")
    decor_files = {Path("manifest.json")}
    for entry in decor_entries:
        decor_files.add(Path(entry["model"]))
        skins = entry.get("skins", [entry["skin"]] if "skin" in entry else [])
        if not skins:
            raise ValueError(f"Missing PSX decoration skin: {entry['model']}")
        decor_files.update(Path(skin) for skin in skins)
    for relative in sorted(decor_files):
        source = (ROOT / decor_pack / relative).resolve()
        if relative.is_absolute() or not source.is_relative_to((ROOT / decor_pack).resolve()) or not source.is_file():
            raise ValueError(f"Invalid PSX decoration asset: {relative}")
        target = destination / decor_pack / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        copy2(source, target)
    # Stage the 8 multi-surface Saturn/PSX floor bosses (manifest + 8 MD3s + 8 TGA skins).
    boss_pack = Path("prototypes/psx_boss_roster")
    boss_manifest = ROOT / boss_pack / "manifest.json"
    if not boss_manifest.is_file():
        raise ValueError(f"Missing PSX boss roster manifest: {boss_manifest}")
    boss_data = json.loads(boss_manifest.read_text())
    boss_entries = boss_data.get("bosses", [])
    if len(boss_entries) != 8 or len({b["id"] for b in boss_entries}) != 8:
        raise ValueError(f"Expected 8 unique PSX floor bosses, found {len(boss_entries)}")
    boss_files = {Path("manifest.json")}
    for entry in boss_entries:
        boss_files.add(Path(entry["model"]))
        skins = entry.get("skins", [entry["skin"]] if "skin" in entry else [])
        if not skins:
            raise ValueError(f"Missing PSX boss skin: {entry['model']}")
        boss_files.update(Path(skin) for skin in skins)
    for relative in sorted(boss_files):
        source = (ROOT / boss_pack / relative).resolve()
        if relative.is_absolute() or not source.is_relative_to((ROOT / boss_pack).resolve()) or not source.is_file():
            raise ValueError(f"Invalid PSX boss asset: {relative}")
        target = destination / boss_pack / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        copy2(source, target)
    # Stage the 12 Saturn/PSX gothic city-street MD3 decorations when present.
    city_decor_pack = Path("prototypes/psx_city_decor")
    city_decor_manifest = ROOT / city_decor_pack / "manifest.json"
    if city_decor_manifest.is_file():
        city_data = json.loads(city_decor_manifest.read_text())
        city_entries = city_data.get("entries", city_data.get("decorations", []))
        city_files = {Path("manifest.json")}
        for entry in city_entries:
            city_files.add(Path(entry["model"]))
            skins = entry.get("skins", [entry["skin"]] if "skin" in entry else [])
            if not skins:
                raise ValueError(f"Missing PSX city decoration skin: {entry['model']}")
            city_files.update(Path(skin) for skin in skins)
        for relative in sorted(city_files):
            source = (ROOT / city_decor_pack / relative).resolve()
            if relative.is_absolute() or not source.is_relative_to((ROOT / city_decor_pack).resolve()) or not source.is_file():
                raise ValueError(f"Invalid PSX city decoration asset: {relative}")
            target = destination / city_decor_pack / relative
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
