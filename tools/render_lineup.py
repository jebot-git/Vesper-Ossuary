"""Render a full weapon or denizen sheet at a shared physical scale."""
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from render_review import icon

role=sys.argv[sys.argv.index('--')+1]
if role not in ('melee','ranged','denizen'):
    raise ValueError('Pass -- melee, ranged or denizen')
catalog=json.loads((ROOT/'review/catalog.json').read_text())
cards=[]
for slug,row in catalog.items():
    if row['role'] not in (('denizen','beast','apparition') if role=='denizen' else (role,)):
        continue
    model=Path(row['file']).relative_to('assets').with_suffix('').as_posix()
    metrics=icon(model,role)
    cards.append({**metrics,**row})
with TemporaryDirectory() as tmp:
    data=Path(tmp)/'cards.json'
    data.write_text(json.dumps(cards))
    subprocess.run(['python3',str(ROOT/'tools/lineup_sheet.py'),str(data),role],check=True)
