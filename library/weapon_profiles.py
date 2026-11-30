"""Grip-space design and combat metadata for the 65 first-person weapons."""
from functools import lru_cache
import json
from pathlib import Path
from . import polearms
from .equipment_selection import RIFLES

HERE = Path(__file__).resolve().parent

@lru_cache(maxsize=1)
def profiles():
    records = {}
    for filename in ('melee_profiles.json', 'ranged_profiles.json'):
        group = json.loads((HERE / filename).read_text())
        if group.keys() & records.keys():
            raise ValueError(f'Duplicate weapon IDs in {filename}')
        records.update(group)
    records['vesper_tollfork'] = json.loads((HERE / 'contacts/vesper_tollfork.json').read_text())
    for slug in RIFLES:
        records[slug].update(loadWindow=[.053,.056,-.112],glyphMount=[.053,.091,-.112],
                             leverGrip=[0,-.094,-.021])
    for slug in polearms.DESIGNS:
        records[slug]=polearms.profile(slug,records[slug])
    return records

# Share the exact selection with generators, art and runtime manifests.
from .equipment_selection import SWORDS as PLAYABLE_SWORDS, PISTOLS as PLAYABLE_PISTOLS
from .equipment_selection import playable_weapon as playable
