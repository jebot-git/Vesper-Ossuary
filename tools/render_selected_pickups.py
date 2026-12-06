"""Render actual canonical pickup assets as review cutouts."""
from pathlib import Path
import sys
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT/'tools'))
from render_review import icon
for slug in ('armour_patchwork','sharpening_stone','suture_spool','incense_cone','salt_purse','pilgrim_lantern'):icon('items/'+slug)
icon('mercy_phial')
