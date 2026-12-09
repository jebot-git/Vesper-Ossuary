"""Stage the cooked dungeon, shared by the three native OpenXR hosts."""
import argparse
import json
import struct
import zlib
from pathlib import Path
from shutil import copy2

ROOT = Path(__file__).resolve().parents[1]
ASSETS = {
    "player": "rig.json psx-arm-skins.bin psx-doppel-parts.json",
    "combat": "anatomy.json attacks.json balance.json player-weapons.json",
    "armour": "catalog.json",
    "review": "catalog.json",
    "effects": "combat.json player.json retro-vfx.bin retro-flipbooks.png",
    "textures": "ward_detail.png player_skin.png player_skin_orm.png trail_sack_detail.png trail_sack_orm.png ward_orm.png dungeon_detail.png dungeon_emission.png",
    "audio": "ward_bell.wav README.md",
    "audio/combat": "index.json cue-sources.json README.md",
    "audio/foley": "cue-sources.json README.md",
    "audio/foley/sources": "README.md LICENSE-Conner.txt",
    "audio/soundstage": "README.md mixes.json",
    "audio/soundstage/sources": "sources.json",
    "audio/soundstage/score": " ".join(
        [f"floor-{floor:02d}.mop" for floor in range(1, 9)]
        + [f"{state}.mop" for state in ("outdoors", "safe", "combat", "gravity", "wounded", "ambush", "trap")]
    ),
}

# Dead legacy GLB texture atlases (superseded by PSX/Saturn MD3 TGA skins, still opened by ControlsGL).
# Staged as tiny valid 8x8 RGBA PNG placeholders (~90 B each) instead of 4.84 MB of dead legacy art.
LEGACY_PLACEHOLDER_TEXTURES = {
    "textures/pistol_detail.png": (255, 255, 255, 255),
    "textures/pistol_orm.png": (255, 200, 0, 255),
    "textures/armour_detail.png": (255, 255, 255, 255),
}


def _write_png_rgba(target: Path, width: int, height: int, rgba: tuple[int, int, int, int]) -> None:
    def chunk(tag: bytes, payload: bytes) -> bytes:
        return struct.pack(">I", len(payload)) + tag + payload + struct.pack(">I", zlib.crc32(tag + payload) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    row = b"\x00" + bytes(rgba) * width
    raw = row * height
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(png)


def _stage_bare_arm_skins(source: Path, target: Path) -> None:
    """Keep ONLY bare avatar hands (player/arms.glb); strip all 32 legacy pre-PSX armour sleeve GLBs."""
    raw = source.read_bytes()
    if raw[:4] != b"VSK1":
        raise ValueError(f"Unsupported arm skin archive: {source}")
    count = struct.unpack_from("<I", raw, 4)[0]
    pos = 8
    kept = None
    for _ in range(count):
        rec_start = pos
        nlen = struct.unpack_from("<H", raw, pos)[0]
        pos += 2
        name = raw[pos:pos + nlen].decode("utf-8")
        pos += nlen
        nb, nv, ni = struct.unpack_from("<III", raw, pos)
        pos += 12
        for _ in range(nb):
            blen = struct.unpack_from("<H", raw, pos)[0]
            pos += 2 + blen
        pos += nv * 52 + ni * 4
        if name == "player/arms.glb":
            kept = raw[rec_start:pos]
    if kept is None:
        raise ValueError("Missing bare player/arms.glb in player/arm-skins.bin")
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(b"VSK1" + struct.pack("<I", 1) + kept)


def _stage_bounds_only_controls_models(source: Path, target: Path) -> None:
    """Purge all 292 legacy pre-PSX GLB meshes from controls-models.bin.

    Writes tiny 2-vertex bounds-only VCR2 stubs ONLY for DungeonRun::refreshBody() enemy
    asset height/footprint queries (zero weapon/armour/pickup GLBs, zero real triangles).
    """
    raw = source.read_bytes()
    tag = raw[:4]
    if tag not in (b"VCR1", b"VCR2"):
        raise ValueError(f"Unsupported controls models archive: {source}")
    vsz = 24 if tag == b"VCR2" else 23
    count = struct.unpack_from("<I", raw, 4)[0]
    pos = 8
    stubs: list[bytes] = []
    for _ in range(count):
        nlen = struct.unpack_from("<H", raw, pos)[0]
        pos += 2
        name = raw[pos:pos + nlen].decode("utf-8")
        pos += nlen
        nv, ni = struct.unpack_from("<II", raw, pos)
        pos += 8
        v_start = pos
        pos += nv * vsz + ni * 2
        if name != "assets/warden.glb" and not name.startswith("assets/enemies/"):
            continue
        lo = [1e9, 1e9, 1e9]
        hi = [-1e9, -1e9, -1e9]
        for v in range(nv):
            x, y, z = struct.unpack_from("<fff", raw, v_start + v * vsz)
            if x < lo[0]: lo[0] = x
            if y < lo[1]: lo[1] = y
            if z < lo[2]: lo[2] = z
            if x > hi[0]: hi[0] = x
            if y > hi[1]: hi[1] = y
            if z > hi[2]: hi[2] = z
        enc = name.encode("utf-8")
        stubs.append(
            struct.pack("<H", len(enc)) + enc +
            struct.pack("<II", 2, 3) +
            struct.pack("<5f4B", lo[0], lo[1], lo[2], 0.0, 0.0, 0, 0, 0, 0) +
            struct.pack("<5f4B", hi[0], hi[1], hi[2], 0.0, 0.0, 0, 0, 0, 0) +
            struct.pack("<3H", 0, 1, 0)
        )
    if not stubs:
        raise ValueError("No enemy bounds stubs extracted from controls-models.bin")
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(b"VCR2" + struct.pack("<I", len(stubs)) + b"".join(stubs))


def _stage_empty_weapon_motion(target: Path) -> None:
    """Purge all legacy pre-PSX GLB weapon rigs (all 24 live weapons use Relic MD3 clips)."""
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(b"VWM1" + struct.pack("<I", 0))


def _stage_stub_denizen_motion(target: Path) -> None:
    """Purge all legacy pre-PSX GLB enemy animation rigs (all live enemies use PSX MD3)."""
    ident = struct.pack("<12f", 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0)
    key = b"__psx_stub__"
    out = bytearray(b"VDM4")
    out += struct.pack("<I", 1)                 # actor count = 1
    out += struct.pack("<H", len(key)) + key    # actor key
    out += struct.pack("<II", 3, 1)             # corners=3, joints=1
    out += bytes((0, 0, 0))                     # jointAtCorner
    out += struct.pack("<B", 2)                 # numSockets = 2
    for sock in (b"weapon", b"weakpoint"):
        out += struct.pack("<B", len(sock)) + sock + struct.pack("<B3f", 0, 0.0, 1.0, 0.0)
    for _ in range(9):                          # 9 clips x 2 frames x 1 joint
        out += struct.pack("<I", 2) + ident + ident
    out += struct.pack("<BB", 0, 0)             # removable=0, support groups=0
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(bytes(out))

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


# Retired old 1H melee, pistol, rifle & polearm skins replaced by the promoted Protogun weapons.
RETIRED_INFIRMARY_RELIC_SKINS = {
    "skins/00db2b7506c98b13eec3.tga",
    "skins/0e413a427a2a3985f04c.tga",
    "skins/1130f2aac493dcd05e40.tga",
    "skins/188ae463be9a51185697.tga",
    "skins/1e0acdc63cfab9f7f530.tga",
    "skins/292ab1aa8a537ce87ce4.tga",
    "skins/2f9fd0751722409af1da.tga",
    "skins/33a80fa7a01379c605e6.tga",
    "skins/439ffc5338cfa9fcf8a1.tga",
    "skins/505089dbffc5850a18f6.tga",
    "skins/61110d997d7b8601b400.tga",
    "skins/a0badc8b64ade35c7d02.tga",
    "skins/aba55f8651e7894e7ebc.tga",
    "skins/c4f1cb3730ce10a3ee1a.tga",
    "skins/d219648097568bdc20d7.tga",
    "skins/d89a3d3420fa32c662bb.tga",
    "skins/d8c6fa4a3f2fb1b78668.tga",
    "skins/d9d766697b13f1ae15e9.tga",
    "skins/dc3b8b0a48d694d0d095.tga",
    "skins/e141a67a065d5980bc1d.tga",
}


def _md3_surface_shaders(path: Path) -> list[str]:
    """Read embedded shader paths from an MD3 v15 binary for staging validation."""
    raw = path.read_bytes()
    if len(raw) < 108 or raw[:4] != b"IDP3":
        raise ValueError(f"Invalid MD3 header: {path}")
    _, ver, _, _, _, _, nsurfs, _, _, _, osurfs, _ = struct.unpack_from("<4si64s9i", raw, 0)
    if ver != 15 or nsurfs < 1:
        raise ValueError(f"Unsupported MD3 version/surfaces in {path}")
    shaders: list[str] = []
    pos = osurfs
    for _ in range(nsurfs):
        smagic, _, _, _, nsh, _, _, _, osh, _, _, oend = struct.unpack_from("<4s64s10i", raw, pos)
        if smagic != b"IDP3" or nsh < 1:
            raise ValueError(f"Invalid MD3 surface in {path}")
        sh = struct.unpack_from("<64s", raw, pos + osh)[0].split(b"\0", 1)[0].decode("utf-8")
        shaders.append(sh)
        pos += oend
    return shaders


def stage(destination, engine):
    assets=dict(ASSETS)
    for directory, names in assets.items():
        for name in names.split():
            source = ROOT / directory / name
            target = destination / directory / name
            target.parent.mkdir(parents=True, exist_ok=True)
            copy2(source, target)
    # Restaging a prior installation should retire the PCM edition of these
    # same cues, including when a packager reuses its output directory.
    for name in assets["audio/soundstage/score"].split():
        (destination / "audio/soundstage/wav" / Path(name).with_suffix(".wav")).unlink(missing_ok=True)
    _stage_bare_arm_skins(ROOT / "player/arm-skins.bin", destination / "player/arm-skins.bin")
    _stage_bounds_only_controls_models(ROOT / "player/controls-models.bin", destination / "player/controls-models.bin")
    _stage_empty_weapon_motion(destination / "player/weapon-motion.bin")
    _stage_stub_denizen_motion(destination / "dungeon/denizen-motion.bin")
    for rel_png, rgba in LEGACY_PLACEHOLDER_TEXTURES.items():
        _write_png_rgba(destination / rel_png, 8, 8, rgba)
    for folder in ("combat", "foley"):
        for source in (ROOT / "audio" / folder).rglob("*.wav"):
            rel = source.relative_to(ROOT)
            if _retired_legacy_wav(rel):
                continue
            target = destination / rel
            target.parent.mkdir(parents=True, exist_ok=True)
            copy2(source, target)
    for required_city_wav in (
        Path("audio/foley/bed_city_streets.wav"),
        Path("audio/foley/arch_city_belfry.wav"),
    ):
        if not (destination / required_city_wav).is_file():
            raise ValueError(f"Missing required City Hub ambient audio asset: {required_city_wav}")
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
    # Stages ONLY the 24 active weapons & skins listed in set_01_infirmary_relic/manifest.json
    # (never prototypes/protogun_weapons/, prototypes/protogun_rifles/, or prototypes/protogun_polearms/ duplicates or retired skins).
    relic = Path("prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic")
    manifest_path = ROOT / relic / "manifest.json"
    weapons = json.loads(manifest_path.read_text())["weapons"]
    if len(weapons) != 24 or len({w["slot_id"] for w in weapons}) != 24:
        raise ValueError("Invalid Infirmary Relic roster")
    class_counts = {c: sum(w["class"] == c for w in weapons) for c in ("sword", "polearm", "pistol", "rifle")}
    if class_counts != {"sword": 6, "polearm": 6, "pistol": 6, "rifle": 6}:
        raise ValueError(f"Invalid Infirmary Relic class counts: {class_counts}")
    pistol_caps = sorted(int(w["capacity"]) for w in weapons if w["class"] == "pistol")
    if pistol_caps != [4, 5, 6, 8, 10, 12]:
        raise ValueError(f"Invalid Infirmary Relic pistol capacities: {pistol_caps}")
    rifle_caps = sorted(int(w["capacity"]) for w in weapons if w["class"] == "rifle")
    if rifle_caps != [4, 5, 6, 8, 10, 12]:
        raise ValueError(f"Invalid Infirmary Relic rifle capacities: {rifle_caps}")
    files = {Path("manifest.json")}
    for weapon in weapons:
        model_rel = Path(weapon["model"])
        expected_rel = Path("models") / weapon["class"] / f"{weapon['slot_id']}.md3"
        if model_rel != expected_rel:
            raise ValueError(f"Unexpected Infirmary Relic model path: {model_rel} != {expected_rel}")
        files.add(model_rel)
        skin_set = set(weapon["skins"])
        retired_hit = skin_set & RETIRED_INFIRMARY_RELIC_SKINS
        if retired_hit:
            raise ValueError(f"Retired Infirmary Relic skin referenced by {weapon['slot_id']}: {sorted(retired_hit)}")
        embedded = _md3_surface_shaders(ROOT / relic / model_rel)
        for sh in embedded:
            if sh not in skin_set:
                raise ValueError(f"Embedded MD3 shader {sh!r} not listed in manifest skins for {weapon['slot_id']}")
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
    # Prune any stale/retired skins or models left behind when re-staging into an existing directory.
    staged_relic = destination / relic
    for subdir, pattern in (("skins", "*.tga"), ("models", "*.md3")):
        sub_path = staged_relic / subdir
        if not sub_path.is_dir():
            continue
        for existing in sub_path.rglob(pattern):
            rel = existing.relative_to(staged_relic)
            if rel not in files:
                existing.unlink()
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
            for required_id in ("trail_sack", "bullet_pouch", "grimoire", "parchment_map", "paper_doll"):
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
    # Stage the 13 Saturn/PSX gothic city-street MD3 decorations (12 street props + city_storage_chest).
    city_decor_pack = Path("prototypes/psx_city_decor")
    city_decor_manifest = ROOT / city_decor_pack / "manifest.json"
    if not city_decor_manifest.is_file():
        raise ValueError(f"Missing PSX city decorations manifest: {city_decor_manifest}")
    city_data = json.loads(city_decor_manifest.read_text())
    city_entries = city_data.get("entries", city_data.get("decorations", []))
    if len(city_entries) != 13 or "city_storage_chest" not in {e["id"] for e in city_entries}:
        raise ValueError(f"Expected 13 PSX city decorations (including city_storage_chest), found {len(city_entries)}")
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
    # Stage Saturn/PSX articulated player arms (manifest + player_arm_{left,right}.md3 + skins/player_arms.tga).
    arms_pack = Path("prototypes/psx_player_arms")
    arms_manifest = ROOT / arms_pack / "manifest.json"
    if not arms_manifest.is_file():
        raise ValueError(f"Missing PSX player arms manifest: {arms_manifest}")
    arms_data = json.loads(arms_manifest.read_text())
    arms_entries = arms_data.get("entries", [])
    if {e["id"] for e in arms_entries} != {"player_arm_left", "player_arm_right"}:
        raise ValueError(f"Expected player_arm_left and player_arm_right in {arms_manifest}")
    arms_files = {Path("manifest.json")}
    for entry in arms_entries:
        arms_files.add(Path(entry["model"]))
        skins = entry.get("skins", [entry["skin"]] if "skin" in entry else [])
        if not skins:
            raise ValueError(f"Missing PSX player arm skin: {entry['model']}")
        arms_files.update(Path(skin) for skin in skins)
    for relative in sorted(arms_files):
        source = (ROOT / arms_pack / relative).resolve()
        if relative.is_absolute() or not source.is_relative_to((ROOT / arms_pack).resolve()) or not source.is_file():
            raise ValueError(f"Invalid PSX player arm asset: {relative}")
        target = destination / arms_pack / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        copy2(source, target)
    # Stage Saturn/PSX player holsters (manifest + 4 MD3s + 4 uncompressed RGB555 TGA skins; never renders/ or generators).
    holsters_pack = Path("prototypes/psx_holsters")
    holsters_manifest = ROOT / holsters_pack / "manifest.json"
    if not holsters_manifest.is_file():
        raise ValueError(f"Missing PSX holsters manifest: {holsters_manifest}")
    holsters_data = json.loads(holsters_manifest.read_text())
    holsters_entries = holsters_data.get("entries", [])
    expected_holsters = {"holster_pistol", "holster_sword", "holster_longarm", "holster_lantern"}
    if {e["id"] for e in holsters_entries} != expected_holsters:
        raise ValueError(f"Expected {sorted(expected_holsters)} in {holsters_manifest}")
    holsters_files = {Path("manifest.json")}
    for entry in holsters_entries:
        model_rel = Path(entry["model"])
        holsters_files.add(model_rel)
        skins = entry.get("skins", [entry["skin"]] if "skin" in entry else [])
        if not skins:
            raise ValueError(f"Missing PSX holster skin: {entry['model']}")
        embedded = _md3_surface_shaders(ROOT / holsters_pack / model_rel)
        for sh in embedded:
            if sh not in skins:
                raise ValueError(f"Embedded MD3 shader {sh!r} not listed in manifest skins for {entry['id']}")
        holsters_files.update(Path(skin) for skin in skins)
    for relative in sorted(holsters_files):
        if relative.is_absolute() or ".." in relative.parts:
            raise ValueError(f"Invalid PSX holster path: {relative}")
        source = (ROOT / holsters_pack / relative).resolve()
        if not source.is_relative_to((ROOT / holsters_pack).resolve()) or not source.is_file():
            raise ValueError(f"Invalid PSX holster asset: {relative}")
        target = destination / holsters_pack / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        copy2(source, target)
    staged_holsters = destination / holsters_pack
    for subdir, pattern in (("skins", "*.tga"), ("models", "*.md3")):
        sub_path = staged_holsters / subdir
        if not sub_path.is_dir():
            continue
        for existing in sub_path.rglob(pattern):
            rel = existing.relative_to(staged_holsters)
            if rel not in holsters_files:
                existing.unlink()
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
