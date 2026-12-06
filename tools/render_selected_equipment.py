"""Render the six selected canonical wearable sets for art review."""
from pathlib import Path
import sys,json,tempfile,subprocess
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT/'tools'));sys.path.insert(0,str(ROOT))
from library.equipment_selection import ARMOUR
from render_armour import render_set
if __name__=='__main__':
 catalog=json.loads((ROOT/'armour/catalog.json').read_text())['sets']; dest=ROOT/'review/selected-armour';dest.mkdir(parents=True,exist_ok=True)
 for slug in sorted(ARMOUR):render_set(slug,catalog[slug],dest)
 print('Rendered selected canonical armour to',dest)
