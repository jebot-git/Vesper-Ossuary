"""Export named hammer/trigger components without changing lineup source GLBs.

Run: blender -b --python tools/export_final_pistol_controls.py
"""
from pathlib import Path
import sys
root = Path(__file__).resolve().parents[1]
source = root / 'prototypes/night_study_prototypes/final_lineup/pistols'
sys.path.insert(0,str(source))
import build
output = source / 'runtime-parts'
output.mkdir(parents=True,exist_ok=True)
for slug,spec in build.PISTOL_SPECS.items():
    print('EXPORT', slug, flush=True)
    build.build_pistol(slug,spec,separate_controls=True,output_dir=output)
