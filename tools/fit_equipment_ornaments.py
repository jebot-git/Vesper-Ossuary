#!/usr/bin/env python3
"""Append small joint-bound paid-inspired details to three canonical meshes."""
import hashlib,sys
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT));sys.path.insert(0,str(ROOT/'tools'))
from library import equipment_ornaments
from fit_original_ornaments import fit_file
ENTRIES={'sainted_sabre':('assets/weapons/sainted_sabre.glb',2800),
         'condemned_visage':('assets/weapons/condemned_visage.glb',2800),
         'candle_novice__body':('armour/assets/candle_novice/body.glb',1600)}
if __name__ == "__main__":
    stamp=hashlib.sha256(Path(equipment_ornaments.__file__).read_bytes()).hexdigest()
    for slug,(path,cap) in ENTRIES.items():
        fit_file(ROOT/path,stamp,lambda pivots,s=slug:equipment_ornaments.build(s,pivots),cap)
