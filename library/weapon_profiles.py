"""Grip-space design and combat metadata for the 65 first-person weapons."""
from functools import lru_cache
import json
from pathlib import Path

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
    return records
