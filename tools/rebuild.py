"""Rebuild the complete library from editable inputs. Run with Python 3."""
from pathlib import Path
import subprocess
import sys

ROOT=Path(__file__).resolve().parents[1]
subprocess.run([sys.executable,'tools/build_textures.py'],cwd=ROOT,check=True)
subprocess.run([sys.executable,'tools/build_skin.py'],cwd=ROOT,check=True)
subprocess.run([sys.executable,'tools/build_effects.py'],cwd=ROOT,check=True)
subprocess.run([sys.executable,'tools/build_player_effects.py'],cwd=ROOT,check=True)
(ROOT/'assets').mkdir(exist_ok=True)
for build in ['build_props','build_font','build_gallery_bay','build_warden','build_ammunition','build_library','build_hands']:
    subprocess.run(['blender','-b','--factory-startup','-t','4','--python-exit-code','1',
                    '-P',f'tools/{build}.py'],cwd=ROOT,check=True)
for build in ['build_injury_motion','build_armour','build_trail_sack',
              'fit_original_ornaments','fit_equipment_ornaments','original_surface',
              'build_attacks','build_player_attacks','build_balance','audit',
              'build_dungeon_textures','cook_dungeon_motion','cook_injury_anatomy','cook_avatar',
              'cook_controls','cook_weapon_motion','cook_retro_vfx','build_combat_sfx','build_dungeon_foley',
              'cook_soundstage','check_armour']:
    subprocess.run([sys.executable,f'tools/{build}.py'],cwd=ROOT,check=True)
