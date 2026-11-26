"""Generate one roster group or the whole library in background Blender."""
import sys
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from importlib import import_module
from library.bake import export

def main():
    args=sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else []
    groups=args or ['beasts','denizens','visitor','oculus','armory','wards']
    for group in groups:
        module=import_module('library.'+group)
        for name in sorted(module.ROSTER):
            if group=='armory':
                category='weapons'
                cap=2000
            elif group=='wards':
                category='items' if name in module.PICKUPS else 'dungeon'
                cap=1200
            else:
                category='enemies'
                cap=5000
            export(module,name,ROOT/'assets'/category/(name+'.glb'),cap)
if __name__=='__main__': main()
